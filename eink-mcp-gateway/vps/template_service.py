"""Persistence and recomputation for template bindings and semantic slot values."""

from datetime import date, time as wall_time, timedelta
import json
import logging

from content import digest
from storage import encode
from templates import (CANVASES, LEGACY, PRESETS, TemplateError, compatible, default_binding,
                       png, render, resolved_values, source_values, validate_template, validate_values)


class TemplateService:
    def templates(self, db):
        items = [json.loads(row[0]) for row in db.execute('SELECT body FROM template_definition ORDER BY id')]
        return [*PRESETS.values(), *items]

    def template(self, db, ident):
        if ident in PRESETS or ident in LEGACY:
            return PRESETS.get(ident) or LEGACY[ident]
        row = db.execute('SELECT body FROM template_definition WHERE id=?', (ident,)).fetchone()
        if not row:
            raise TemplateError('template_id: unknown template')
        return json.loads(row[0])

    def create_template(self, body):
        template = validate_template(body)
        with self.storage.transaction(write=True) as db:
            if db.execute('SELECT 1 FROM template_definition WHERE id=?', (template['id'],)).fetchone():
                raise TemplateError('id: template already exists')
            db.execute('INSERT INTO template_definition VALUES (?, ?)', (template['id'], encode(template)))
        return {'ok': True, 'id': template['id'], 'version': template['version']}

    def binding(self, db, display_id, info):
        row = db.execute('SELECT body FROM display_template WHERE id=?', (display_id,)).fetchone()
        if row:
            return json.loads(row[0])
        return {'template_id': default_binding(display_id, info), 'values': {}, 'overlay': None}

    def template_state(self, db, display_id, info):
        binding = self.binding(db, display_id, info)
        return {'template_id': binding['template_id'], 'values': binding['values'],
                'overlay_expires_at': binding['overlay']['expires_at'] if binding['overlay'] else None}

    @staticmethod
    def save_binding(db, display_id, binding):
        db.execute('INSERT OR REPLACE INTO display_template VALUES (?, ?)', (display_id, encode(binding)))

    def template_panel(self, db, display_id, info):
        # Do not change registration or the legacy image transport geometry.
        if (info['width'], info['height']) in ((212, 104), (250, 122)) and info.get('clock_capable') is not False:
            physical = self.clock_record(db, display_id).get('reported_canvas')
            if physical:
                return info | {'width': physical['w'], 'height': physical['h']}
        return info

    def preview_template(self, ident, body, gateway=None):
        if set(body) - {'display_id', 'values', 'canvas'}:
            raise TemplateError('preview: unexpected field')
        display_id = body.get('display_id')
        if display_id is not None and not isinstance(display_id, str):
            raise TemplateError('display_id: expected a string')
        now = self.local()
        with self.storage.transaction() as db:
            template = self.template(db, ident)
            supplied = body.get('values', {})
            if not isinstance(supplied, dict):
                raise TemplateError('values: expected an object')
            cleared = {name for name, value in supplied.items() if value is None}
            if not cleared <= {slot['name'] for slot in template['slots']}:
                raise TemplateError('values: null only clears a slot in the selected layout')
            values = validate_values(template, {name: value for name, value in supplied.items() if name not in cleared})
            if display_id:
                info = self.display(display_id, gateway)
                info = self.template_panel(db, display_id, info)
                site = self.display_site(info)
                day, plan, weather = self.template_inputs(db, site, now)
                binding = self.binding(db, display_id, info)
                if binding['template_id'] == ident:
                    values = {name: value for name, value in binding['values'].items() if name not in cleared} | values
            else:
                day, plan, weather, site = now.date(), {}, {}, 'home'
                canvas = body.get('canvas', template['canvas'])
                if not isinstance(canvas, dict):
                    raise TemplateError('canvas: expected an object')
                info = {'width': canvas.get('w', 400), 'height': canvas.get('h', 300),
                        'colors': canvas.get('colors', 'bwr')}
                if (info['width'], info['height']) not in CANVASES or info['colors'] != 'bwr':
                    raise TemplateError('canvas: expected 212×104, 250×122 or 400×300 bwr')
            if not compatible(template, info):
                raise TemplateError('template_id: incompatible display canvas')
            validate_values(template, values, required=True)
            sources = source_values(day, now, plan, weather, site)
            values = resolved_values(template, sources, values)
            layers, _ = render(template, info, values, day=day, now=now, warning=sources['warning'], sources=sources)
        return png(layers)

    def template_inputs(self, db, site, now):
        day = now.date() + timedelta(days=now.time() >= wall_time(23, 58))
        plan = self.storage.plan(db, site, day.isoformat()) or {}
        weather = self.storage.muse_weather(db, site, day.isoformat())
        if not weather and day == now.date():
            weather = self.storage.weather(db, site)
        return day, plan, weather

    def bind_template(self, display_id, ident, gateway=None):
        if not isinstance(ident, str):
            raise TemplateError('template_id: expected a string')
        if ident == 'notice':
            raise TemplateError('template_id: notice is an overlay; send its slots and expires_at to set_content')
        info = self.display(display_id, gateway)
        with self.storage.transaction(write=True) as db:
            template = self.template(db, ident)
            info = self.template_panel(db, display_id, info)
            if not compatible(template, info):
                raise TemplateError('template_id: incompatible display canvas')
            binding = self.binding(db, display_id, info)
            if ident != binding['template_id']:
                past = {**binding.get('past_values', {}), binding['template_id']: binding['values']}
                binding = {'template_id': ident, 'values': past.pop(ident, {}), 'overlay': None, 'past_values': past}
            self.save_binding(db, display_id, binding)
            result = self.recompute_template(db, display_id, info, binding, bypass=True)
        return result | {'template_id': ident}

    def recompute_overdue(self, display_id=None, gateway=None):
        # Also handle reads after expiry if the periodic worker was delayed or restarted.
        now = self.now()
        with self.storage.transaction() as db:
            rows = db.execute('SELECT id, body FROM display_template').fetchall()
        for ident, data in rows:
            if display_id is not None and ident != display_id:
                continue
            info = self.displays.get(ident)
            if not info or gateway is not None and info['gateway_id'] != gateway:
                continue
            overlay = json.loads(data).get('overlay')
            if not overlay or overlay['expires_at'] > now:
                continue
            with self.storage.transaction(write=True) as db:
                binding = self.binding(db, ident, info)
                overlay = binding.get('overlay')
                if overlay and overlay['expires_at'] <= self.now():
                    self.recompute_template(db, ident, info, binding, bypass=True)

    def set_content(self, body, gateway=None, *, legacy=False):
        allowed = {'display_id', 'values', 'expires_at', 'idempotency_key'}
        if not legacy and (set(body) - allowed or not isinstance(body.get('values'), dict)):
            raise TemplateError('content: expected display_id, values and optional expires_at or idempotency_key')
        display_id = body.get('display_id')
        if not isinstance(display_id, str):
            raise TemplateError('display_id: expected a string')
        expiry = body.get('expires_at')
        if 'expires_at' in body and (type(expiry) not in (int, float) or abs(expiry) > 32_503_680_000):
            raise TemplateError('expires_at: expected a Unix timestamp')
        key = body.get('idempotency_key', '')
        if not isinstance(key, str) or len(key) > 128:
            raise TemplateError('idempotency_key: expected up to 128 characters')
        info = self.display(display_id, gateway)
        now = self.now()
        with self.storage.transaction(write=True) as db:
            if key:
                previous = db.execute('SELECT response FROM idempotency WHERE display_id=? AND key=? AND expires>?',
                                      (display_id, key, now)).fetchone()
                if previous:
                    return dict(json.loads(previous[0]), changed=False, deduped=True)
            latest = self.storage.latest(db, display_id)
            if latest and latest['source'] == 'template' and latest.get('user_at', 0)+self.write_interval > now and body.get('priority') != 'urgent':
                from service import APIError
                raise APIError(429, 'display write coalesced; retry in 5 seconds')
            binding = self.binding(db, display_id, info)
            values = body.get('fields', {}) if legacy else body['values']
            ident = body.get('template') if legacy else binding['template_id']
            if ident not in LEGACY:
                info = self.template_panel(db, display_id, info)
            if legacy and ident != 'notice' and expiry is None and ident != binding['template_id']:
                past = {**binding.get('past_values', {}), binding['template_id']: binding['values']}
                binding = {'template_id': ident, 'values': past.pop(ident, {}), 'overlay': None, 'past_values': past}
            template = self.template(db, ident)
            if not compatible(template, info):
                raise TemplateError('template_id: incompatible display canvas')
            if legacy and ident == 'notice':
                values = {k: v for k, v in values.items() if k in ('note_line', 'note_line2', 'next_line', 'task_line')}
                if 'note_line2' not in values:
                    values['note_line2'] = values.get('next_line') or values.get('task_line', '')
                values = {k: v for k, v in values.items() if k in ('note_line', 'note_line2')}
            remove = {name for name, value in values.items() if value is None and not legacy}
            if remove:
                if expiry is not None or not remove <= {slot['name'] for slot in template['slots']}:
                    raise TemplateError('values: null only clears existing slots in the bound layout')
                values = {name: value for name, value in values.items() if name not in remove}
            is_notice = (legacy and ident == 'notice') or (expiry is not None and bool(values) and
                                             set(values) <= {'note_line', 'note_line2'})
            validate_values(PRESETS['notice'] if is_notice else template, values)
            if expiry is not None and not is_notice and ident != binding['template_id']:
                raise TemplateError('template_id: bind the layout before setting an expiring slot overlay')
            if is_notice or expiry is not None:
                expiry = now + 120 if expiry is None else expiry
                # Keep the prior overlay if a client sends an already expired update.
                if expiry > now:
                    binding['overlay'] = {'template_id': 'notice' if is_notice else ident,
                                          'values': values, 'expires_at': expiry}
            else:
                for name in remove:
                    binding['values'].pop(name, None)
                binding['values'].update(values)
                if legacy and 'red_fields' in body:
                    binding['red_fields'] = body['red_fields']
            self.save_binding(db, display_id, binding)
            result = self.recompute_template(db, display_id, info, binding, bypass=True, user_at=now,
                                             priority=body.get('priority', 'normal'))
            if key:
                db.execute('DELETE FROM idempotency WHERE expires<=?', (now,))
                db.execute('INSERT OR REPLACE INTO idempotency VALUES (?, ?, ?, ?)',
                           (display_id, key, now + 7*86400, encode(result)))
        return result

    def recompute_template(self, db, display_id, info, binding, *, bypass=False, user_at=None, priority=None):
        ident = binding['template_id']
        template = self.template(db, ident)
        if ident not in LEGACY:
            info = self.template_panel(db, display_id, info)
        now = self.local()
        site = self.display_site(info)
        day, plan, weather = self.template_inputs(db, site, now)
        overlay = binding.get('overlay')
        expired = bool(overlay and overlay['expires_at'] <= now.timestamp())
        if expired:
            binding['overlay'] = overlay = None
            self.save_binding(db, display_id, binding)
        before = self.storage.latest(db, display_id)
        target = None
        evaluation = now
        if not overlay and not bypass and not expired and ident not in LEGACY and ident not in ('m3_clock', 'notice', 'blank'):
            boundary = self.next_calendar_boundary(plan if ident == 'calendar_schedule' else {'schedule': []}, now)
            if boundary and (boundary-now).total_seconds() <= 120:
                target = boundary.timestamp()
                evaluation = boundary
                day, plan, weather = self.template_inputs(db, site, evaluation)
        sources = source_values(day, evaluation, plan, weather, site)
        # A single fixed minute is used for the server snapshot of an on-tag clock.
        # The existing M3 asset channel drives the actual minute ticks.
        if info.get('local_clock') and ident == 'm3_clock':
            sources['minute'] = 0
        if overlay and overlay['template_id'] == 'notice':
            effective = PRESETS['notice']
            values = resolved_values(effective, sources, overlay['values'])
        else:
            effective = template
            values = resolved_values(effective, sources, binding['values'], overlay['values'] if overlay else None)
        if ident in LEGACY:
            from core import RED_FIELDS_BY_TEMPLATE
            red_fields = set(binding.get('red_fields', RED_FIELDS_BY_TEMPLATE.get(ident, ())))
        else:
            red_fields = None
        if effective['id'] == 'notice' and info.get('local_clock') and ident == 'm3_clock':
            values = values | {'note_line': '\n'.join(filter(None, (values.get('note_line'), values.get('note_line2'))))}
        priority = priority or ((before or {}).get('priority', 'normal') if overlay else 'normal')
        payload = dict(display_id=display_id, template=effective['id'], fields=values,
                       priority=priority, expires_at=overlay['expires_at'] if overlay else None)
        study_start = any(item.get('kind') == 'study' and not item.get('done') and
                          item['start'] == evaluation.strftime('%H:%M') for item in plan.get('schedule', []))
        signature = digest(encode((ident, effective['id'], effective['version'], values, target,
                                   sources['warning'], degree_of_day(day, evaluation, ident), payload['expires_at'],
                                   sorted(red_fields) if red_fields is not None else None,
                                   info['width'], info['height'])).encode())
        if (before and display_id in self.checked_calendar_layouts and before.get('template_signature') == signature and
                not bypass):
            return self.response(before, changed=False)
        layers, fields = render(effective, info, values, day=day, now=evaluation, warning=sources['warning'],
                                red_fields=red_fields, sources=sources)
        payload['fields'] = fields
        result = self.write(payload, db=db, source='template', study_start=study_start, target_at=target,
                            rendered=layers, binding_id=ident, signature=signature, user_at=user_at,
                            ignore_interval=True)
        self.checked_calendar_layouts.add(display_id)
        if result['changed']:
            if target is not None and evaluation.time() == wall_time(23, 58):
                self.set_wake_until(db, info['gateway_id'], target + 120)
            logging.getLogger('eink.audit').info(encode({'scope': 'rules', 'event': 'content_write',
                'display_id': display_id, 'version': result['version'], 'refresh_mode': result['refresh_mode']}))
        return result


def degree_of_day(day, now, ident):
    if ident in ('calendar_schedule', 'home_minimal') or ident not in PRESETS and ident not in LEGACY:
        return (day.isoformat(), now.strftime('%H:%M'))
    if ident == 'countdown_board':
        return day.isoformat()
    return None

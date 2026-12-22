from datetime import datetime, time as wall_time, timedelta
import json
import logging
import time

from content import asset_pack, calendar_fields, digest, frame_bytes, m3_notice, planes
from core import RED_FIELDS_BY_TEMPLATE
from storage import Storage, encode
import local_snapshot
from template_service import TemplateService
from clock_service import ClockService, PANELS
from templates import TemplateError


class APIError(Exception):
    def __init__(self, code, message):
        self.code = code
        super().__init__(message)


class Service(ClockService, TemplateService):
    def __init__(self, config, db_path, *, now=time.time, write_interval=5):
        from zoneinfo import ZoneInfo
        self.tz = ZoneInfo(config.get('timezone', 'Asia/Hong_Kong'))
        self.gateways = config['gateways']
        self.static_displays = config['displays']
        self.displays = self.static_displays
        self.sites = {gateway['site'] for gateway in self.gateways.values()}
        self.storage = Storage(db_path, self.displays)
        self.now = now
        self.write_interval = write_interval
        self.pack_cache = {}
        self.checked_calendar_layouts = set()

    def load_gateway_displays(self):
        with self.storage.transaction() as db:
            dynamic = self.storage.gateway_displays(db)
        self.displays = dynamic | self.static_displays

    def register_gateway_display(self, display_id, kind, gateway, *, tag_clock=False):
        # A gateway can add a passive display in its own scope. Server-configured
        # displays and any existing gateway's ownership are immutable here.
        with self.storage.transaction(write=True) as db:
            dynamic = self.storage.gateway_displays(db)
            owned = dynamic | self.static_displays
            info = owned.get(display_id)
            width, height = (250, 122) if kind == 'm3' else (400, 300)
            if info:
                if info['gateway_id'] != gateway:
                    raise APIError(403, 'display belongs to another gateway')
                allowed_sizes = ((212, 104), (250, 122)) if kind == 'm3' else ((width, height),)
                if (info['width'], info['height']) not in allowed_sizes:
                    raise APIError(409, 'display already uses another panel type')
                if (tag_clock and display_id in dynamic and not info.get('local_clock') and
                        not db.execute('SELECT 1 FROM display_template WHERE id=?', (display_id,)).fetchone()):
                    info = info | {'local_clock': True}
                    db.execute('UPDATE gateway_display SET body=? WHERE id=?', (encode(info), display_id))
            else:
                if sum(item['gateway_id'] == gateway for item in owned.values()) >= 16:
                    raise APIError(409, 'gateway display limit reached')
                info = {'gateway_id': gateway, 'model': '2.13 inch' if kind == 'm3' else '4.2 inch',
                        'width': width, 'height': height, 'colors': 'bwr', 'max_partials_before_full': 20}
                if tag_clock:
                    info['local_clock'] = True
                db.execute('INSERT INTO gateway_display VALUES (?, ?)', (display_id, encode(info)))
                self.storage.ensure_display(db, display_id)
        return {'ok': True, 'display_id': display_id, 'local_clock': bool(info.get('local_clock'))}

    def rename_gateway_display(self, old, new, gateway, *, field_only=False):
        with self.storage.transaction(write=True) as db:
            dynamic = self.storage.gateway_displays(db)
            if not field_only:
                if old in self.static_displays:
                    raise APIError(409, 'static display is configured on the server')
                if old not in dynamic or dynamic[old]['gateway_id'] != gateway:
                    raise APIError(403, 'unknown or unowned display')
                if (new in self.static_displays or new in dynamic or
                        db.execute('SELECT 1 FROM display WHERE id=?', (new,)).fetchone()):
                    raise APIError(409, 'display ID in use')
            elif old in self.static_displays or dynamic.get(old, {}).get('gateway_id') == gateway:
                raise APIError(409, 'registered display requires a complete rename')
            if db.execute('SELECT 1 FROM field_target WHERE gateway=? AND display=?', (gateway, new)).fetchone():
                raise APIError(409, 'field subscription already exists')
            db.execute('UPDATE field_target SET display=? WHERE gateway=? AND display=?', (new, gateway, old))
            if not field_only:
                # Old heartbeats must not reattach a previous name's pixels.
                db.execute('DELETE FROM local_snapshot WHERE gateway=? AND display IN (?,?)',(gateway,old,new))
                for table in ('gateway_display', 'display', 'clock_state', 'display_template'):
                    db.execute(f'UPDATE {table} SET id=? WHERE id=?', (new, old))
                db.execute('UPDATE idempotency SET display_id=? WHERE display_id=?', (new, old))
                frames = db.execute('SELECT version,state FROM frame WHERE display_id=?', (old,)).fetchall()
                for version, data in frames:
                    state = json.loads(data)
                    state['display_id'] = new
                    db.execute('UPDATE frame SET display_id=?,state=? WHERE display_id=? AND version=?',
                               (new, encode(state), old, version))
        self.pack_cache.pop(gateway, None)
        self.load_gateway_displays()
        return {'ok': True, 'display_id': new}

    def gateway_heartbeat(self, gateway, health):
        now = self.now()
        with self.storage.transaction(write=True) as db:
            db.execute('INSERT OR REPLACE INTO gateway_health VALUES (?, ?, ?)', (gateway, now, encode(health)))
            entry = db.execute('SELECT until FROM gateway_wake WHERE gateway=?', (gateway,)).fetchone()
            missing = local_snapshot.reconcile(db, gateway, health.get('displays', {}))
        return {'ok': True, 'server_time': now, 'wake_until': entry[0] if entry and entry[0] > now else 0,
                'need_snapshots': missing}

    def wake_gateway(self, gateway, seconds):
        if gateway not in self.gateways:
            raise APIError(404, 'unknown gateway')
        with self.storage.transaction(write=True) as db:
            until = self.set_wake_until(db, gateway, self.now() + seconds)
        return {'ok': True, 'gateway_id': gateway, 'wake_until': until}

    @staticmethod
    def set_wake_until(db, gateway, until):
        db.execute('INSERT INTO gateway_wake VALUES (?, ?) '
                   'ON CONFLICT(gateway) DO UPDATE SET until=max(until, excluded.until)', (gateway, until))
        return db.execute('SELECT until FROM gateway_wake WHERE gateway=?', (gateway,)).fetchone()[0]

    def gateway_status(self, db):
        health = {gateway: (seen, json.loads(body)) for gateway, seen, body in
                  db.execute('SELECT gateway, seen, body FROM gateway_health')}
        wake = dict(db.execute('SELECT gateway, until FROM gateway_wake'))
        return [{'gateway_id': gateway, 'site': info['site'],
                 'last_seen': health.get(gateway, (None, {}))[0],
                 'health': health.get(gateway, (None, {}))[1],
                 'wake_until': wake[gateway] if wake.get(gateway, 0) > self.now() else 0}
                for gateway, info in self.gateways.items()]

    def local(self, timestamp=None):
        return datetime.fromtimestamp(self.now() if timestamp is None else timestamp, self.tz)

    @staticmethod
    def matches_screen(filters, gateway, site):
        return filters.get('gateway_id',gateway)==gateway and filters.get('site',site)==site

    def display_site(self, info):
        return info.get('site') or self.gateways[info['gateway_id']]['site']

    def display(self, display_id, gateway=None):
        display = self.displays.get(display_id)
        if display is None:
            raise APIError(404, 'unknown display')
        if gateway is not None and display['gateway_id'] != gateway:
            raise APIError(403, 'display belongs to another gateway')
        return display

    def state(self, db, display_id):
        info = self.display(display_id)
        display = self.storage.display(db, display_id)
        desired = self.storage.latest(db, display_id)
        in_sync = bool(desired and display['applied_version'] == desired['version'] and not display['applied_local'])
        if desired and info.get('local_clock') and display['applied_local'] and desired['template'] in ('notice', 'm3_clock'):
            active = desired['expires_at'] is None or desired['expires_at'] > self.now()
            in_sync = (active and display['applied_version'] == desired['version'] and
                       (desired['template'] == 'm3_clock' or display['applied_hash'] == desired['hash']))
        if not desired:
            in_sync = display['applied_local']
        public_display = {k: v for k, v in display.items() if k not in ('last_render_id', 'applied_local')}
        public_display.update({k: info[k] for k in ('model', 'width', 'height', 'colors', 'gateway_id')})
        public_display.update(display_id=display_id, desired_version=desired['version'] if desired else 0,
                              in_sync=in_sync)
        configured = info['width'], info['height']
        reported = None
        if configured in PANELS and info.get('clock_capable') is not False:
            public_display['clock'] = self.clock_state(db, display_id, info)
            reported = public_display['clock'].get('reported_canvas')
        # The legacy image transport may still use a 250 x 122 source on a low-res panel.
        panel = (reported['w'], reported['h']) if reported else configured
        public_display['panel'] = {
            'size_in': '2.13' if panel in PANELS else '4.2' if panel == (400, 300) else None,
            'width': panel[0], 'height': panel[1], 'resolution': {
                (212, 104): 'low', (250, 122): 'high'}.get(panel),
            'source': 'clock' if reported else 'configured'
        }
        if desired:
            desired = {k: v for k, v in desired.items() if k not in ('created_at', 'source')}
        return {'ok': True, 'display': public_display, 'desired': desired, 'in_sync': in_sync,
                'binding': self.template_state(db, display_id, info)}

    def write(self, body, *, db=None, source='muse', study_start=False, target_at=None, rendered=None,
              binding_id=None, signature=None, user_at=None, ignore_interval=False):
        if db is None:
            with self.storage.transaction(write=True) as db:
                return self.write(body, db=db, source=source, study_start=study_start, target_at=target_at,
                                  rendered=rendered, binding_id=binding_id, signature=signature, user_at=user_at,
                                  ignore_interval=ignore_interval)
        display_id, template = body['display_id'], body['template']
        info = self.display(display_id)
        fields, priority = body.get('fields', {}), body.get('priority', 'normal')
        now = self.now()
        key = body.get('idempotency_key', '')
        current = self.storage.latest(db, display_id)
        if key:
            record = db.execute('SELECT response FROM idempotency WHERE display_id=? AND key=? AND expires>?',
                                (display_id, key, now)).fetchone()
            if record:
                return dict(json.loads(record[0]), changed=False, deduped=True)
        red_fields = set(body.get('red_fields', RED_FIELDS_BY_TEMPLATE.get(template, ())))
        bw, red = (frame_bytes(plane) for plane in (
            rendered if rendered is not None else planes(info, template, fields, red_fields)))
        image = bw + red
        red_hash, bw_hash, image_hash = digest(red), digest(bw), digest(image)
        status = self.storage.display(db, display_id)
        reason = self.refresh_reason(info, status, current, red_hash, priority, now)
        switch = bool(current and binding_id and current.get('binding_id', current['template']) != binding_id)
        if switch:
            reason = 'template_switch'
        if current and current['hash'] == image_hash and not switch:
            result = self.response(current, changed=False)
            # An expired snapshot may be made deliverable again without repainting an already-applied version.
            if (current['expires_at'] != body.get('expires_at') or current['priority'] != priority or
                    signature is not None and current.get('template_signature') != signature or
                    user_at is not None and current.get('user_at') != user_at):
                current.update(expires_at=body.get('expires_at'), priority=priority)
                if binding_id:
                    current.update(template_signature=signature, binding_id=binding_id, fields=fields, template=template,
                                   source=source, user_at=user_at if user_at is not None else current.get('user_at', 0))
                db.execute('UPDATE frame SET state=? WHERE display_id=? AND version=?',
                           (encode(current), display_id, current['version']))
        else:
            # The limit is for successful Muse writes. The next scheduled render retries on the rule worker.
            if not ignore_interval and current and now - current['created_at'] < self.write_interval and priority != 'urgent':
                raise APIError(429, 'display write coalesced; retry in 5 seconds')
            version = current['version'] + 1 if current else 1
            desired = dict(display_id=display_id, template=template, fields=fields, version=version,
                           hash=image_hash, bw_hash=bw_hash, red_hash=red_hash, priority=priority,
                           refresh_mode='partial_bw' if reason == 'bw_only_change' else 'full',
                           refresh_reason=reason, expires_at=body.get('expires_at'), created_at=now, source=source)
            if binding_id:
                desired.update(binding_id=binding_id, template_signature=signature,
                               user_at=user_at if user_at is not None else (current or {}).get('user_at', 0))
            if target_at is not None:
                desired['target_at'] = target_at
            if info.get('automatic_calendar'):
                quiet = not wall_time(7) <= self.local(target_at or now).time() < wall_time(23, 58)
                bottom = fields.get('bottom')
                warning = bottom.get('warning') if isinstance(bottom, dict) else None
                old_bottom = current['fields'].get('bottom') if current and isinstance(current.get('fields'), dict) else None
                old_warning = old_bottom.get('warning') if isinstance(old_bottom, dict) else None
                desired['led_blink'] = (
                    0 if desired['refresh_mode'] == 'partial_bw' else
                    3 if warning and warning != old_warning else
                    0 if quiet else 3 if template == 'notice' else 2 if study_start else 1
                )
            db.execute('INSERT INTO frame VALUES (?, ?, ?, ?)', (display_id, version, encode(desired), image))
            db.execute('UPDATE frame SET image=NULL WHERE display_id=? AND version<? AND image IS NOT NULL',
                       (display_id, version))
            db.execute('DELETE FROM frame WHERE display_id=? AND version<?', (display_id, version - 32))
            result = self.response(desired, changed=True)
        if key:
            db.execute('DELETE FROM idempotency WHERE expires<=?', (now,))
            db.execute('INSERT OR REPLACE INTO idempotency VALUES (?, ?, ?, ?)',
                       (display_id, key, now + 7 * 86400, encode(result)))
        return result

    @staticmethod
    def response(frame, *, changed):
        return {'ok': True, 'changed': changed, 'deduped': False,
                **{key: frame[key] for key in ('version', 'hash', 'refresh_mode', 'refresh_reason')}}

    def refresh_reason(self, info, status, current, red_hash, priority, now):
        if current is None:
            return 'first_paint'
        if current['red_hash'] != red_hash:
            return 'red_changed_urgent' if priority == 'urgent' else 'red_changed'
        if status['partial_count_since_full'] >= info.get('max_partials_before_full', 20):
            return 'partial_limit_ghosting'
        local_now = self.local(now)
        last_full = status['last_full_refresh_at']
        if not info.get('automatic_calendar') and local_now.hour >= 7 and (
                last_full is None or self.local(last_full).date() < local_now.date()):
            return 'daily_full'
        return 'bw_only_change'

    def poll(self, body, gateway):
        if body.get('gateway_id', gateway) != gateway:
            raise APIError(403, 'gateway_id does not match token')
        versions = body.get('known_versions', {})
        for display_id in versions:
            self.display(display_id, gateway)
        asset_only = set(body.get('asset_only_displays', ()))
        selected = body.get('selected_displays')
        if selected is not None:
            selected = set(selected)
            for display_id in selected:
                self.display(display_id, gateway)
        for display_id in asset_only:
            if not self.display(display_id, gateway).get('local_clock'):
                raise APIError(400, 'asset_only_displays requires a local clock display')
        updates = []
        now = self.now()
        with self.storage.transaction() as db:
            for display_id, display in self.displays.items():
                if (display['gateway_id'] != gateway or
                        (selected is not None and display_id not in selected)):
                    continue
                state = self.storage.latest(db, display_id)
                if not state or state['version'] <= versions.get(display_id, 0):
                    continue
                if display_id in asset_only and state.get('binding_id', 'm3_clock') == 'm3_clock':
                    continue
                if state['expires_at'] is not None and state['expires_at'] <= now:
                    continue
                update = {**{k: v for k, v in state.items() if k not in ('created_at', 'source')},
                                **{k: display[k] for k in ('width', 'height', 'colors')},
                                'image_url': f"/v1/images/{display_id}/{state['version']}"}
                if display.get('automatic_calendar'):
                    applied = self.storage.display(db, display_id)
                    previous = self.storage.frame(db, display_id, versions.get(display_id, 0))
                    if previous and previous.get('binding_id', previous['template']) != state.get('binding_id', state['template']):
                        update.update(refresh_mode='full', refresh_reason='template_switch')
                    elif update['refresh_mode'] == 'partial_bw' and (
                            not previous or previous['red_hash'] != state['red_hash'] or
                            applied['partial_count_since_full'] >= display.get('max_partials_before_full', 20)):
                        update.update(refresh_mode='full', refresh_reason='baseline_or_partial_limit')
                    quiet = not wall_time(7) <= self.local(max(now, state.get('target_at', now))).time() < wall_time(23, 58)
                    bottom = state.get('fields', {}).get('bottom') if isinstance(state.get('fields'), dict) else None
                    alert = bottom.get('warning') if isinstance(bottom, dict) else None
                    blink = state.get('led_blink', 0)
                    if blink == 2 and now - state.get('target_at', state['created_at']) > 120:
                        blink = 1
                    update['led_blink'] = (0 if update['refresh_mode'] == 'partial_bw' or
                                           (quiet and not (alert and blink == 3)) else blink)
                updates.append(update)
        return {'ok': True, 'gateway_id': gateway, 'updates': updates, 'server_time': now}

    def ack(self, body, gateway):
        display_id, version = body['display_id'], body['applied_version']
        info = self.display(display_id, gateway)
        if body.get('gateway_id', gateway) != gateway:
            raise APIError(403, 'gateway_id does not match token')
        render_id = body.get('render_id')
        local_frame = bool(render_id and body.get('local_frame'))
        if local_frame and not info.get('local_clock'):
            raise APIError(400, 'local frame not allowed')
        if bool(body.get('local_frame')) and not render_id:
            raise APIError(400, 'local frame requires render_id')
        now = self.now()
        with self.storage.transaction(write=True) as db:
            display = self.storage.display(db, display_id)
            latest = self.storage.latest(db, display_id)
            if version > (latest['version'] if latest else 0):
                raise APIError(400, 'unknown applied version')
            if version < display['applied_version']:
                return {'ok': True, 'display_id': display_id, **{k: display[k] for k in
                        ('applied_version', 'partial_count_since_full')}}
            reported = body.get('applied_hash', '')
            mode = body.get('refresh_mode_used')
            if not local_frame and version:
                row = db.execute('SELECT state FROM frame WHERE display_id=? AND version=?', (display_id, version)).fetchone()
                if not row:
                    raise APIError(400, 'unknown applied version')
                expected = json.loads(row[0])['hash']
                if reported and reported != expected:
                    raise APIError(400, 'applied_hash does not match version')
                reported = expected
            new_render = (version > display['applied_version'] or
                          (render_id is not None and (display['last_render_id'] is None or
                                                      render_id > display['last_render_id'])))
            if new_render:
                display.update(applied_version=version, applied_hash=reported, applied_local=local_frame)
                if render_id is not None:
                    display['last_render_id'] = render_id
                if mode == 'full':
                    display.update(partial_count_since_full=0, last_full_refresh_at=now)
                elif mode == 'partial_bw':
                    display['partial_count_since_full'] += 1
            display['last_seen'] = now
            for key in ('battery_mv', 'battery_pct'):
                if key in body:
                    display[key] = body[key]
            db.execute('UPDATE display SET state=? WHERE id=?', (encode(display), display_id))
            return {'ok': True, 'display_id': display_id, **{k: display[k] for k in
                    ('applied_version', 'partial_count_since_full')}}

    def set_plan(self, body, validate, *, patch=False):
        site = body.get('site', 'office')
        if not isinstance(site, str) or site not in self.sites:
            raise APIError(400, 'unknown site')
        day = body.get('plan_date', self.local().date().isoformat() if patch else None)
        if not isinstance(day, str):
            raise APIError(400, 'plan_date is required')
        with self.storage.transaction(write=True) as db:
            if patch:
                before = self.storage.plan(db, site, day)
                if before is None:
                    raise APIError(400, 'no dayplan to patch')
                merged = {**before, **body}
                if isinstance(body.get('xl3_bottom'), dict):
                    merged['xl3_bottom'] = {**before.get('xl3_bottom', {}), **body['xl3_bottom']}
                    progress = body['xl3_bottom'].get('week_progress')
                    if isinstance(progress, dict):
                        merged['xl3_bottom']['week_progress'] = {
                            **before.get('xl3_bottom', {}).get('week_progress', {}), **progress}
                body = merged
            body = {**body, 'site': site}
            validate(body)
            if any(item['end'] <= item['start'] for item in body['schedule']):
                raise APIError(400, 'schedule end must be after start')
            db.execute('INSERT OR REPLACE INTO dayplan VALUES (?, ?, ?)', (site, day, encode(body)))
        # Content writes are visible immediately. The periodic worker handles time and overlay expiry.
        self.refresh_calendars(site, preserve_legacy=True)
        return {'ok': True, 'site': site, 'plan_date': day}

    def set_weather(self, body):
        site, day = body['site'], body['date']
        if site not in self.sites:
            raise APIError(400, 'unknown site')
        low, high = body['temp_min_c'], body['temp_max_c']
        if low > high:
            raise APIError(400, 'temp_min_c must not exceed temp_max_c')
        condition = body['condition'].strip()
        if not condition:
            raise APIError(400, 'condition must not be blank')
        weather = {'condition': condition, 'range': f'{low}~{high}°', 'wind': body.get('wind', '').strip(),
                   'warning': body.get('warning', '').strip()}
        with self.storage.transaction(write=True) as db:
            changed = weather != self.storage.muse_weather(db, site, day)
            if changed:
                db.execute('INSERT OR REPLACE INTO muse_weather VALUES (?, ?, ?)', (site, day, encode(weather)))
        return {'ok': True, 'site': site, 'date': day, 'changed': changed}

    def assets(self, gateway):
        site = self.gateways[gateway]['site']
        clock_sites = {self.display_site(info) for info in self.displays.values()
                       if info['gateway_id'] == gateway and info.get('local_clock')}
        if len(clock_sites) == 1:
            site = next(iter(clock_sites))
        start = self.local().date()
        with self.storage.transaction() as db:
            rows = db.execute('SELECT day, body FROM dayplan WHERE site=? AND day BETWEEN ? AND ?',
                              (site, start.isoformat(), (start + timedelta(days=2)).isoformat())).fetchall()
            weather = self.storage.muse_weather(db, site, start.isoformat()) or self.storage.weather(db, site)
            notices = {}
            clock_versions = {}
            clock_settings = {}
            static_displays = []
            for display_id, info in self.displays.items():
                if info['gateway_id'] != gateway or not info.get('local_clock'):
                    continue
                frame = self.storage.latest(db, display_id)
                binding = self.binding(db, display_id, info)
                if binding['template_id'] != 'm3_clock':
                    static_displays.append(display_id)
                    continue
                if frame and frame['template'] == 'm3_clock':
                    clock_versions[display_id] = frame['version']
                    settings = {key: frame['fields'][key] for key in (
                        'date_line', 'weather_condition', 'temp_range', 'weather_extra', 'next_line', 'task_line')
                        if key in binding['values']}
                    if binding['values'].get('note_line'):
                        settings['task_line'] = frame['fields']['note_line']
                    clock_settings[display_id] = settings
                if frame and frame['template'] == 'notice' and (
                        frame['expires_at'] is None or frame['expires_at'] > self.now()):
                    notices[display_id] = frame
        key = (site, start, tuple(rows), encode(weather), encode(notices), encode(clock_versions),
               encode(clock_settings), tuple(static_displays))
        cached = self.pack_cache.get(gateway)
        if cached and cached[0] == key:
            return cached[1:]
        result = asset_pack(site, start, {day: json.loads(plan) for day, plan in rows}, weather)
        if notices:
            result['m3_notices'] = {display_id: m3_notice(frame) for display_id, frame in notices.items()}
        if clock_versions:
            result['m3_clock_versions'] = clock_versions
        if any(clock_settings.values()):
            from content import strip
            result['m3_slot_strips'] = {
                ident: {key: strip(value, 200 if key in ('date_line', 'next_line', 'task_line') else 62,
                                   15, 14) for key, value in settings.items()}
                for ident, settings in clock_settings.items() if settings
            }
        if static_displays:
            result['m3_static_displays'] = static_displays
        payload = encode(result)
        tag = digest(payload.encode())
        self.pack_cache[gateway] = (key, payload, tag)
        return payload, tag

    def refresh_calendars(self, site_filter=None, *, preserve_legacy=False):
        self.load_gateway_displays()
        for display_id, info in self.displays.items():
            site = self.display_site(info)
            if site_filter is not None and site != site_filter:
                continue
            try:
                with self.storage.transaction(write=True) as db:
                    binding = self.binding(db, display_id, info)
                    before = self.storage.latest(db, display_id)
                    if preserve_legacy and (binding['template_id'] in ('clock_calendar', 'weather', 'study_timer') or
                                            before is None and not self.storage.plan(
                                                db, site, self.local().date().isoformat())):
                        continue
                    # Unbound passive screens stay idle until content is first assigned.
                    if before is None and binding['template_id'] == 'blank':
                        continue
                    if (before is None and binding['template_id'] == 'calendar_schedule' and
                            not self.storage.plan(db, site, self.local().date().isoformat()) and
                            not self.storage.plan(db, site, (self.local().date()+timedelta(days=1)).isoformat()) and
                            not db.execute('SELECT 1 FROM display_template WHERE id=?', (display_id,)).fetchone()):
                        continue
                    self.recompute_template(db, display_id, info, binding)
            except TemplateError as error:
                logging.getLogger('eink.audit').warning('template render %s: %s', display_id, error)

    @staticmethod
    def next_calendar_boundary(plan, now):
        boundaries = {wall_time(23, 58)}
        if now.time() < wall_time(23, 58):
            boundaries.update(wall_time.fromisoformat(row[key])
                              for row in plan['schedule'] if not row.get('done') for key in ('start', 'end'))
        return next((datetime.combine(now.date(), point, now.tzinfo)
                     for point in sorted(boundaries) if now.time() < point <= wall_time(23, 58)), None)

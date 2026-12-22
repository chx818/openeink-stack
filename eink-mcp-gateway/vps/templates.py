"""Template definitions, validation and server-side rendering."""

from calendar import monthcalendar
from datetime import date
from io import BytesIO
import math
import re

from PIL import Image, ImageDraw

from content import calendar_fields, planes
from renderer import _font, _preview, _configured_fonts

ID = re.compile(r'[a-z0-9][a-z0-9_-]{0,63}\Z')
TYPES = {'text', 'number', 'bool', 'date', 'list', 'progress'}
LOW, SMALL, LARGE = (212, 104), (250, 122), (400, 300)
CANVASES = (LOW, SMALL, LARGE)
WEEKDAYS = '一二三四五六日'
TEXT_SCALE = 3


class TemplateError(ValueError):
    pass


def slot(name, kind='text', *, source=None, max_len=120, layer='bw', default=None):
    result = dict(name=name, type=kind, max_len=max_len, layer=layer, required=False)
    if source:
        result['source'] = source
    if default is not None:
        result['default'] = default
    return result


def builtin(ident, name, size, *slots):
    canvas = dict(w=size[0], h=size[1], colors='bwr') if size else {'any': True}
    return dict(id=ident, name=name, version=1, canvas=canvas, slots=list(slots), layout={'renderer': ident})


def automatic(name, kind='text', **kwargs):
    return slot(name, kind, source='dayplan', **kwargs)


BASE_SLOTS = (
    automatic('date_line'), automatic('weather_condition'), automatic('temp_range'),
    automatic('weather_extra'), automatic('next_line'), automatic('task_line'),
)
CALENDAR_SLOTS = (
    automatic('date', 'date'), automatic('schedule', 'list', max_len=16),
    automatic('countdowns', 'list', max_len=4, layer='red'), automatic('xl3_bottom', 'progress'),
)
PRESETS = {
    item['id']: item for item in (
        builtin('m3_clock', '2.13 寸经典时钟', SMALL, *BASE_SLOTS, slot('note_line'),
                slot('hour', 'number'), slot('minute', 'number')),
        builtin('calendar_schedule', '月历与日程', LARGE, *CALENDAR_SLOTS),
        builtin('home_minimal', '家中极简', LARGE, automatic('date_line'),
                automatic('countdown_short', layer='red'), automatic('line1'), automatic('line2'),
                automatic('notes', 'list', max_len=3)),
        builtin('note_board', '速记大字', LARGE, automatic('notes', 'list', max_len=3),
                automatic('task_line')),
        builtin('countdown_board', '倒计时大字', LARGE, automatic('countdowns', 'list', max_len=4, layer='red')),
        builtin('weather_focus', '天气大字', LARGE, *BASE_SLOTS[1:4], automatic('task_line')),
        builtin('notice', '通知覆盖', None, slot('note_line', layer='red'), slot('note_line2')),
        builtin('blank', '全白清屏', None),
    )
}
PRESETS['m3_clock']['canvases'] = [dict(w=w, h=h, colors='bwr') for w, h in (LOW, SMALL)]
# Retain the old full-frame semantic writers without adding extra presets to the library.
LEGACY = {name: builtin(name, name, None, *(slot(key) for key in (
    'date_line', 'weekday', 'weather_line', 'countdown_line', 'next_line', 'note_line', 'task_line')))
    for name in ('clock_calendar', 'study_timer', 'weather')}
DEFAULTS = {'text': '', 'number': 0, 'bool': False, 'date': '', 'list': [], 'progress': {}}


def default_binding(display_id, info):
    if info.get('local_clock'):
        return 'm3_clock'
    if display_id == 'home-xl3n':
        return 'home_minimal'
    return 'calendar_schedule' if info.get('automatic_calendar') else 'blank'


def compatible(template, info):
    canvas = template['canvas']
    if template['id']=='m3_clock' and (info['width'],info['height'])==LOW:
        return info['colors']=='bwr'
    return canvas.get('any', False) or (canvas['w'], canvas['h'], canvas['colors']) == (
        info['width'], info['height'], info['colors'])


def _int(value, low, high, field):
    if type(value) is not int or not low <= value <= high:
        raise TemplateError(f'{field}: expected integer between {low} and {high}')
    return value


def _object(value, field):
    if not isinstance(value, dict):
        raise TemplateError(f'{field}: expected an object')
    return value


def _validate_value(definition, value, field):
    kind = definition['type']
    maximum = definition['max_len']
    if kind == 'text' and isinstance(value, str):
        if len(value) > maximum:
            raise TemplateError(f'{field}: text exceeds {maximum} characters')
        return value
    if kind == 'number' and type(value) in (float, int) and abs(value) <= 1_000_000_000 and math.isfinite(value):
        return value
    if kind == 'bool' and type(value) is bool:
        return value
    if kind == 'date' and isinstance(value, str):
        try:
            if date.fromisoformat(value).isoformat() == value:
                return value
        except ValueError:
            pass
    if kind == 'list' and isinstance(value, list) and len(value) <= maximum:
        if all(isinstance(item, (dict, str)) for item in value):
            return value
    if kind == 'progress' and isinstance(value, dict):
        keys = {'done', 'total', 'streak', 'minimum_task', 'retest_list', 'milestones', 'week_progress'}
        if set(value) <= keys and all(k not in value or type(value[k]) is int and 0 <= value[k] <= 100000
                                      for k in ('done', 'total', 'streak')):
            return value
    raise TemplateError(f'{field}: invalid {kind} value (limit {maximum})')


def validate_values(template, values, *, required=False):
    values = _object(values, 'values')
    definitions = {item['name']: item for item in template['slots']}
    unknown = [key for key in values if key not in definitions]
    if unknown:
        raise TemplateError(f'values.{unknown[0]}: unknown slot')
    for key, value in values.items():
        _validate_value(definitions[key], value, f'values.{key}')
    for item in definitions.values():
        if required and item.get('required') and not item.get('source') and (
                item['name'] not in values and 'default' not in item):
            raise TemplateError(f"values.{item['name']}: required slot")
    if template['id'] == 'm3_clock':
        for key, high in (('hour', 23), ('minute', 59)):
            if key in values:
                _int(values[key], 0, high, f'values.{key}')
    if template['id'] in ('home_minimal', 'note_board') and 'notes' in values:
        for i, note in enumerate(values['notes']):
            if not isinstance(note, dict) or set(note) != {'title', 'body'} or any(
                    not isinstance(note[k], str) or not 1 <= len(note[k]) <= limit
                    for k, limit in [('title', 24), ('body', 180)]):
                raise TemplateError(f'values.notes[{i}]: expected title (≤24) and body (≤180)')
    for i, element in enumerate(template['layout'].get('elements', [])):
        if element['type'] != 'text' or element.get('shrink_to_fit') or element.get('slot') not in values:
            continue
        font = _font(element['font_size'], element.get('weight') == 'bold')
        if font.getlength(' '.join(str(values[element['slot']]).split())) > element['max_width']:
            raise TemplateError(f"layout.elements[{i}].slot ({element['slot']}): text exceeds max_width")
    return values


def validate_template(body):
    body = _object(body, 'template')
    ident, name = body.get('id'), body.get('name')
    if not isinstance(ident, str) or not ID.fullmatch(ident) or ident in PRESETS or ident in LEGACY:
        raise TemplateError('id: invalid or reserved template ID')
    if not isinstance(name, str) or not 1 <= len(name.strip()) <= 80:
        raise TemplateError('name: expected 1–80 characters')
    canvas = _object(body.get('canvas'), 'canvas')
    w = _int(canvas.get('w'), 8, 400, 'canvas.w')
    h = _int(canvas.get('h'), 8, 300, 'canvas.h')
    if (w, h) not in CANVASES or canvas.get('colors') != 'bwr':
        raise TemplateError('canvas: supported sizes are 212×104, 250×122 and 400×300, colors bwr')
    slots = body.get('slots', [])
    if not isinstance(slots, list) or len(slots) > 64:
        raise TemplateError('slots: expected a list with at most 64 entries')
    definitions = {}
    for i, definition in enumerate(slots):
        path = f'slots[{i}]'
        definition = _object(definition, path)
        key = definition.get('name')
        if not isinstance(key, str) or not ID.fullmatch(key) or key in definitions:
            raise TemplateError(f'{path}.name: invalid or duplicate slot')
        kind = definition.get('type')
        if not isinstance(kind, str) or kind not in TYPES:
            raise TemplateError(f'{path}.type: unknown slot type')
        n = _int(definition.get('max_len', 120 if kind == 'text' else 16), 1, 512, f'{path}.max_len')
        layer, required = definition.get('layer', 'bw'), definition.get('required', False)
        source = definition.get('source')
        if layer not in ('bw', 'red') or type(required) is not bool or source not in (None, 'dayplan'):
            raise TemplateError(f'{path}: invalid layer, required or source')
        clean = dict(name=key, type=kind, max_len=n, layer=layer, required=required)
        if source:
            clean['source'] = source
        if 'default' in definition:
            clean['default'] = _validate_value(clean, definition['default'], f'{path}.default')
        definitions[key] = clean
    layout = body.get('layout')
    elements = layout.get('elements') if isinstance(layout, dict) else layout
    if not isinstance(elements, list) or len(elements) > 64:
        raise TemplateError('layout.elements: expected at most 64 elements')
    clean_elements = []
    for i, element in enumerate(elements):
        path = f'layout.elements[{i}]'
        e = _object(element, path).copy()
        kind = e.get('type')
        layer = e.setdefault('layer', definitions.get(e.get('slot'), {}).get('layer', 'bw')
                             if isinstance(e.get('slot'), str) else 'bw')
        if layer not in ('bw', 'red'):
            raise TemplateError(f'{path}.layer: expected bw or red')

        def coord(key, low, high):
            return _int(e.get(key), low, high, f'{path}.{key}')

        def ref(key, allowed):
            field = e.get(key)
            if not isinstance(field, str) or field not in definitions or definitions[field]['type'] not in allowed:
                raise TemplateError(f'{path}.{key}: missing or incompatible slot')

        if kind == 'line':
            for key, high in [('x1', w), ('x2', w), ('y1', h), ('y2', h)]:
                coord(key, 0, high-1)
            e.setdefault('width', 1)
            width = coord('width', 1, 8)
            if width > 1 and (min(e['x1'], e['x2'], e['y1'], e['y2']) < width//2 or
                              max(e['x1'], e['x2']) + width//2 >= w or max(e['y1'], e['y2']) + width//2 >= h):
                raise TemplateError(f'{path}.width: stroke leaves canvas')
        else:
            x, y = coord('x', 0, w-1), coord('y', 0, h-1)
            if kind == 'text':
                size = coord('font_size', 9, 64)
                e.setdefault('max_width', w-x)
                coord('max_width', 1, w-x)
                if y+size > h:
                    raise TemplateError(f'{path}.font_size: text leaves canvas')
                if e.get('align', 'left') not in ('left', 'center', 'right') or e.get('weight', 'regular') not in ('regular', 'bold'):
                    raise TemplateError(f'{path}: invalid alignment or weight')
                if type(e.get('shrink_to_fit', False)) is not bool or ('slot' in e) == ('static' in e):
                    raise TemplateError(f'{path}: declare one slot or static string and a boolean shrink_to_fit')
                if 'slot' in e:
                    ref('slot', {'text', 'number', 'bool', 'date'})
                elif not isinstance(e['static'], str) or len(e['static']) > 512:
                    raise TemplateError(f'{path}.static: expected text up to 512 characters')
            elif kind in ('rect', 'progress_bar'):
                coord('w', 1, w-x)
                coord('h', 1, h-y)
                if kind == 'progress_bar':
                    ref('done_slot', {'number'})
                    ref('total_slot', {'number'})
                elif type(e.get('fill', not e.get('outline', False))) is not bool or type(e.get('outline', False)) is not bool:
                    raise TemplateError(f'{path}: fill and outline must be boolean')
            elif kind == 'calendar_grid':
                coord('cell_w', 10, (w-x)//7)
                coord('cell_h', 10, (h-y)//6)
                ref('date_slot', {'date'})
                if e.get('today_ring_layer', 'red') not in ('red', 'bw'):
                    raise TemplateError(f'{path}.today_ring_layer: expected red or bw')
            elif kind == 'timeline':
                coord('w', 20, w-x)
                step = coord('row_h', 10, h-y)
                ref('schedule_slot', {'list'})
                coord('max_rows', 1, (h-y)//step) if 'max_rows' in e else None
            else:
                raise TemplateError(f'{path}.type: unsupported element')
        clean_elements.append(e)
    result = dict(id=ident, name=name.strip(), version=1, canvas=dict(w=w, h=h, colors='bwr'),
                  slots=list(definitions.values()), layout={'elements': clean_elements})
    defaults = {s['name']: s['default'] for s in definitions.values() if 'default' in s}
    validate_values(result, defaults)
    render(result, dict(width=w, height=h, colors='bwr'), defaults)
    return result


def source_values(day, now, plan, weather, site):
    bottom = plan.get('xl3_bottom', {})
    schedule = []
    for item in plan.get('schedule', []):
        if not isinstance(item, dict):
            continue
        if all(isinstance(item.get(key), str) for key in ('start', 'end', 'label')):
            schedule.append(item)
    schedule.sort(key=lambda item: item['start'])
    wall = now.strftime('%H:%M') if now.date() == day else '00:00'
    next_item = next((item for item in schedule if item['end'] > wall and not item.get('done')), {})
    evening = [item for item in schedule if item['start'] >= '18:00' and item['end'] > wall and not item.get('done')]
    deadlines = []
    for entry in plan.get('countdowns', []):
        if not entry.get('target_date'):
            continue
        days = (date.fromisoformat(entry['target_date']) - day).days
        if days >= 0:
            deadlines.append({'label': entry['label'], 'days': days, 'target_date': entry['target_date']})
    deadlines.sort(key=lambda item: item['days'])
    soon = deadlines[0] if deadlines else None
    condition = weather.get('condition', plan.get('weather_condition', ''))
    return {
        'date': day.isoformat(), 'date_line': f'{day.month}月{day.day}日 星期{WEEKDAYS[day.weekday()]}',
        'weather_condition': condition, 'temp_range': weather.get('range', plan.get('temp_range', '')),
        'weather_extra': weather.get('wind', ''), 'warning': weather.get('warning', ''),
        'next_line': (f"{next_item['start']} {next_item['label']}" if next_item else ''),
        'task_line': bottom.get('minimum_task', ''), 'line1': bottom.get('minimum_task', ''),
        'line2': ' · '.join(f"{item['start']} {item['label']}" for item in evening[:3]),
        'notes': plan.get('daily_note', []) if site == 'home' else [],
        'daily_note': plan.get('daily_note', []) if site == 'home' else [],
        'countdown_short': f"{soon['label']} {soon['days']}天" if soon else '',
        'countdowns': plan.get('countdowns', []), 'deadlines': deadlines,
        'schedule': schedule, 'xl3_bottom': bottom,
        'hour': now.hour, 'minute': now.minute,
    }


def resolved_values(template, sources, stored, overlay=None):
    values = {}
    for item in template['slots']:
        key = item['name']
        if key in sources and (item.get('source') or template['id'] == 'm3_clock' and key in ('hour', 'minute')):
            try:
                values[key] = _validate_value(item, sources[key], f'values.{key}')
            except TemplateError:
                pass
        if key not in values:
            values[key] = item.get('default', DEFAULTS[item['type']])
    return values | stored | (overlay or {})


def _fit_line(draw, message, size, width, *, bold=False, shrink=False):
    message = ' '.join(str(message).split())
    font = _font(size, bold)
    if shrink:
        while size > 9 and draw.textlength(message, font=font) > width:
            size -= 1
            font = _font(size, bold)
    if draw.textlength(message, font=font) > width:
        while message and draw.textlength(message + '…', font=font) > width:
            message = message[:-1]
        message += '…'
    return message, font


def _wrapped(draw, text, size, width, *, count=2):
    text = ' '.join(str(text).split())
    font = _font(size)
    rows = []
    for _ in range(count-1):
        cut = len(text)
        while cut > 0 and draw.textlength(text[:cut], font=font) > width:
            cut -= 1
        if cut == 0:
            break
        rows.append(text[:cut].rstrip())
        text = text[cut:].lstrip()
    if text:
        rows.append(_fit_line(draw, text, size, width)[0])
    return rows


def calendar_plan(values, day, now, warning):
    plan = {'schedule': values.get('schedule', []), 'countdowns': values.get('countdowns', []),
            'xl3_bottom': values.get('xl3_bottom', {})}
    try:
        return calendar_fields(plan, day, now, warning)
    except (KeyError, ValueError, TypeError, AttributeError) as error:
        raise TemplateError(f'values: invalid calendar schedule, countdown or progress ({error})') from error


def _home_pixel(drawers, values):
    """Use whole pixel cells, reserving two rows per note and a fixed red divider."""
    def put(value, x, y, size, width, *, red=False, right=False):
        msg, _ = _fit_line(drawers['bw'], value, size, width, bold=True)
        font = _font(size, True, heavy_han=True)
        length = round(font.getlength(msg))
        if msg:
            drawers['red' if red else 'bw'].text(
                (x+width-length if right else x, y), msg, font=font, fill=0, anchor='lt')
        return length

    date_line = values.get('date_line', '')
    countdown = values.get('countdown_short', '')
    for size in (24, 16):
        if _font(size, True).getlength(date_line + countdown) <= 372:
            break
    date_width = min(202 if countdown else 382, math.ceil(_font(size, True).getlength(date_line)))
    put(date_line, 9, 6, size, date_width)
    if countdown:
        start = 19+date_width if date_line else 9
        put(countdown, start, 6, size, 391-start, red=True, right=True)
    if values.get('line1'):
        task = '保底：' + values['line1']
        size = next((n for n in (29, 24) if _font(n, True).getlength(task) <= 382), 16)
        put(task, 9, 36, size, 382)
    face = _font(16, True)
    schedule = ' '.join(values.get('line2', '').split())
    separator = ' · '
    events = schedule.split(separator)
    rows = [schedule]
    if face.getlength(schedule) > 382:
        for i in range(1, len(events)):
            rows = [separator.join(events[:i]), separator.join(events[i:])]
            if all(face.getlength(row) <= 382 for row in rows):
                break
        else:
            rows = _wrapped(drawers['bw'], schedule, 16, 382)
    for i, row in enumerate(rows):
        put(row, 9, 70+21*i, 16, 382)

    drawers['red'].line((9, 113, 391, 113), fill=0, width=2)
    if values.get('notes'):
        put('每日速记', 9, 120, 24, 382)
    for i, note in enumerate(values.get('notes', [])[:3]):
        y = 150+49*i
        size = 24 if _font(24, True).getlength(note['title']) <= 185 else 16
        x = 19 + put(note['title'], 9, y, size, 185, red=True)
        body = ' '.join(note['body'].split())
        cut = len(body)
        while cut and face.getlength(body[:cut]) > 391-x:
            cut -= 1
        if cut < len(body):
            # Prefer a natural break if the remaining text fits the full second row.
            for sep in (separator, '：', '，'):
                pos = body.find(sep)
                if 2 <= pos and pos+len(sep) <= cut and face.getlength(body[pos+len(sep):]) <= 382:
                    cut = pos+len(sep)
                    break
            else:
                while cut and body[cut] in '，：。·、！？':
                    cut -= 1
                if cut > 4 and body[cut+1:cut+2] == '：':
                    cut -= 4
        first = body[:cut]
        if first.endswith(separator):
            first = first[:-len(separator)]
        put(first, x, y+(4 if size == 24 else 0), 16, 391-x)
        put(body[cut:], 9, y+26, 16, 382)


def render(template, info, values, *, day=None, now=None, warning='', red_fields=None, sources=None):
    w, h = info['width'], info['height']
    ident = template['id']
    if ident in LEGACY:
        return planes(info, ident, values, red_fields), values
    if ident == 'm3_clock':
        data = values | {'next_line': values.get('next_line', ''),
                         'note_line': values.get('note_line') or values.get('task_line', '')}
        return planes(info, ident, data, {'hour'}), data
    if ident == 'calendar_schedule':
        try:
            day = date.fromisoformat(values.get('date') or day.isoformat())
        except (ValueError, AttributeError) as error:
            raise TemplateError('values.date: expected an ISO date') from error
        from datetime import datetime, time
        data = calendar_plan(values, day, now or datetime.combine(day, time.min), warning)
        return planes(info, ident, data, set()), data

    bw, red = (Image.new('1', (w, h), 1) for _ in range(2))
    drawers = {'bw': ImageDraw.Draw(bw), 'red': ImageDraw.Draw(red)}

    def text(value, x, y, size, width, *, layer='bw', bold=False, align='left', shrink=False, strict=None):
        draw = drawers[layer]
        if strict:
            normalized = ' '.join(str(value).split())
            if draw.textlength(normalized, font=_font(size, bold)) > width and not shrink:
                raise TemplateError(f'{strict}: text exceeds max_width')
        message, font = _fit_line(draw, value, size, width, bold=bold, shrink=shrink)
        if not message:
            return
        actual = draw.textlength(message, font=font)
        offset = (width-actual)//2 if align == 'center' else width-actual if align == 'right' else 0
        if strict and draw.textbbox((0, y), message, font=font, anchor='lt')[3] > h:
            raise TemplateError(f'{strict}: text leaves canvas vertically')
        scale = 6 if ident == 'home_minimal' else TEXT_SCALE
        threshold = 132 if ident == 'home_minimal' and font.size <= 16 else 120
        high_font = _font(font.size, bold, scale=scale, heavy_han=(w, h) == LARGE)
        left, top, right, bottom = high_font.getbbox(message, anchor='lt')
        ink_w = math.ceil((right-min(0, left)) / scale)
        ink_h = math.ceil((bottom-top) / scale)
        if ink_w and ink_h:
            mask = Image.new('L', (ink_w*scale, ink_h*scale))
            ImageDraw.Draw(mask).text((-min(0, left), -top), message, font=high_font, fill=255, anchor='lt')
            coverage = mask.resize((ink_w, ink_h), Image.Resampling.BOX)
            draw.bitmap((round(x+offset), y), coverage.point(lambda value: 255 if value >= threshold else 0, mode='1'), fill=0)

    def paragraph(value, x, y, size, width, count=2):
        for i, line in enumerate(_wrapped(drawers['bw'], value, size, width, count=count)):
            text(line, x, y+i*(size+5), size, width)

    if ident == 'blank':
        return (bw, red), values
    if ident == 'notice':
        text(values.get('note_line', ''), 12, 23, 27 if h > 200 else 20, w-24, layer='red', bold=True, shrink=True)
        paragraph(values.get('note_line2', ''), 12, h//2, 20 if h > 200 else 14, w-24)
        return (bw, red), values
    if ident == 'home_minimal':
        if 'pixel12' in _configured_fonts():
            _home_pixel(drawers, values)
            return (bw, red), values
        text(values.get('date_line', ''), 14, 13, 15, 210)
        text(values.get('countdown_short', ''), 230, 13, 15, 156, layer='red', align='right')
        text('保底：'+values.get('line1', '') if values.get('line1') else '', 14, 43, 29, 372, bold=True, shrink=True)
        schedule = ' '.join(values.get('line2', '').split())
        if _font(16, True).getlength(schedule) <= 372:
            text(schedule, 14, 85, 19, 372, bold=True, shrink=True)
        else:
            # Keep whole events together when possible, without moving the divider.
            separator = ' · '
            events = schedule.split(separator)
            splits = [(separator.join(events[:i]), separator.join(events[i:]))
                      for i in range(1, len(events))]
            for size in (16, 15, 14):
                face = _font(size, True)
                rows = next((pair for pair in splits if all(face.getlength(row) <= 372 for row in pair)), None)
                if rows:
                    break
            if not rows:
                rows = _wrapped(drawers['bw'], schedule, size, 372)
            for i, row in enumerate(rows):
                text(row, 14, 76+19*i, size, 372, bold=True)
        drawers['red'].line((14, 116, 386, 116), fill=0, width=3)
        if values.get('notes'):
            text('每日速记', 14, 132, 16, 190)
        for i, note in enumerate(values.get('notes', [])[:3]):
            y = 154+46*i
            title_width = min(139, math.ceil(_font(22, True).getlength(note['title'])))
            body_x = 14+title_width+12
            text(note['title'], 14, y, 22, title_width, layer='red', bold=True, shrink=True)
            paragraph(note['body'], body_x, y+2, 14, 386-body_x)
    elif ident == 'note_board':
        notes = values.get('notes', [])
        if notes:
            text(notes[0]['title'], 16, 28, 52, 368, layer='red', bold=True, shrink=True)
            paragraph(notes[0]['body'], 16, 105, 25, 368, count=4)
        text(values.get('task_line', ''), 16, 264, 18, 368, shrink=True)
    elif ident == 'countdown_board':
        deadlines = sources.get('deadlines', []) if sources else []
        if values.get('countdowns'):
            deadlines = []
            for entry in values['countdowns']:
                if not isinstance(entry, dict) or not isinstance(entry.get('label'), str):
                    raise TemplateError('values.countdowns: expected countdown objects with a label')
                try:
                    days = entry.get('days')
                    if days is None and entry.get('target_date') and day:
                        days = (date.fromisoformat(entry['target_date'])-day).days
                    if days is not None and (type(days) is not int or abs(days) > 1_000_000):
                        raise ValueError('invalid days')
                except (TypeError, ValueError) as error:
                    raise TemplateError('values.countdowns: invalid days or target_date') from error
                if days is not None and days >= 0:
                    deadlines.append({'label': entry['label'], 'days': days})
            deadlines.sort(key=lambda item: item['days'])
        if deadlines:
            text(deadlines[0]['label'], 14, 34, 30, 372, bold=True)
            text(f"{deadlines[0]['days']} 天", 14, 103, 64, 372, layer='red', bold=True)
        if len(deadlines) > 1:
            text(f"{deadlines[1]['label']}  {deadlines[1]['days']} 天", 14, 238, 27, 372, shrink=True)
    elif ident == 'weather_focus':
        text(values.get('weather_condition', ''), 14, 35, 42, 372, bold=True)
        text(values.get('temp_range', ''), 14, 105, 58, 372, layer='red', bold=True)
        text(values.get('weather_extra', ''), 14, 200, 22, 372)
        text(values.get('task_line', ''), 14, 255, 20, 372, shrink=True)
    else:
        for i, e in enumerate(template['layout']['elements']):
            kind, layer = e['type'], e['layer']
            draw = drawers[layer]
            if kind == 'line':
                draw.line((e['x1'], e['y1'], e['x2'], e['y2']), fill=0, width=e['width'])
                continue
            x, y = e['x'], e['y']
            if kind == 'text':
                value = values.get(e['slot'], '') if 'slot' in e else e['static']
                text(value, x, y, e['font_size'], e['max_width'], layer=layer,
                     bold=e.get('weight') == 'bold', align=e.get('align', 'left'),
                     shrink=e.get('shrink_to_fit', False), strict=f'layout.elements[{i}]')
            elif kind in ('rect', 'progress_bar'):
                ew, eh = e['w'], e['h']
                bbox = (x, y, x+ew-1, y+eh-1)
                if kind == 'rect':
                    draw.rectangle(bbox, fill=0 if e.get('fill', not e.get('outline', False)) else None,
                                   outline=0 if e.get('outline', not e.get('fill', True)) else None)
                else:
                    draw.rectangle(bbox, outline=0)
                    done, total = values.get(e['done_slot'], 0), values.get(e['total_slot'], 0)
                    fill = int(max(0, min(done/total, 1))*(ew-2)) if total > 0 else 0
                    if fill and eh > 2:
                        draw.rectangle((x+1, y+1, x+fill, y+eh-2), fill=0)
            elif kind == 'calendar_grid':
                selected = values.get(e['date_slot'])
                if selected:
                    selected = date.fromisoformat(selected)
                    cw, ch = e['cell_w'], e['cell_h']
                    for row, week in enumerate(monthcalendar(selected.year, selected.month)):
                        for col, number in enumerate(week):
                            if number:
                                px, py = x+col*cw, y+row*ch
                                if number == selected.day:
                                    drawers[e.get('today_ring_layer', 'red')].ellipse((px, py, px+cw-1, py+ch-1), outline=0)
                                text(number, px, py, min(ch, 14), cw, layer=layer, align='center')
            elif kind == 'timeline':
                entries = values.get(e['schedule_slot'], [])
                clock = now.strftime('%H:%M') if now else '00:00'
                selected_next = False
                limit = e.get('max_rows', (h-y)//e['row_h'])
                if any(not isinstance(item, dict) or any(not isinstance(item.get(k), str)
                        for k in ('start', 'end', 'label')) for item in entries):
                    raise TemplateError(f'layout.elements[{i}].schedule_slot: expected schedule items with start, end and label')
                for row, item in enumerate(sorted(entries, key=lambda item: item['start'])[:limit]):
                    py = y+row*e['row_h']
                    if item.get('done') or item['end'] <= clock:
                        prefix = '✓ '
                    elif item['start'] <= clock:
                        prefix = '▶ '
                    elif not selected_next:
                        prefix, selected_next = '› ', True
                    else:
                        prefix = ''
                    text(f"{prefix}{item['start']} {item['label']}", x, py, min(e['row_h'], 16), e['w'], layer=layer)
    return (bw, red), values


def png(layers):
    output = BytesIO()
    _preview(*layers).save(output, format='PNG')
    return output.getvalue()

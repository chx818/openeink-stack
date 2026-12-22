"""Frame rendering and compact, cacheable M3 assets for the gateway."""

import base64
import hashlib
from datetime import date, time, timedelta

from PIL import Image, ImageDraw

from assetpack import render_strip
from core import RED_FIELDS_BY_TEMPLATE
from renderer import _configured_fonts, _fit, _font, render_clock_calendar_bwr, render_m3_clock_v4, render_xl3_office, xl3_retest_lines


def digest(data):
    return hashlib.sha256(data).hexdigest()[:16]


def planes(display, template, fields, red_fields):
    width, height = display['width'], display['height']
    visible = {key: str(value) for key, value in fields.items()}
    if template == 'm3_clock' and (width, height) == (212, 104):
        # The clock and date are illustrative. Slot pixels use the wire card.
        from clock_service import card
        raster = base64.b64decode(card(fields, (width, height))['data_b64'])
        black, red = (Image.new('1', (width, height), 1) for _ in range(2))
        d = ImageDraw.Draw(black)
        d.text((6, 2), visible.get('date_line', ''), font=_font(12), fill=0, anchor='lt')
        stamp = f"{int(fields.get('hour',0)):02d}:{int(fields.get('minute',0)):02d}"
        d.text((7, 20), stamp, font=_fit(d,stamp,38,132), fill=0, anchor='lt')
        ImageDraw.Draw(red).rectangle((6,62,205,63),fill=0)
        for box, start, end, origin in [((64,45),0,360,(144,16)),((200,36),360,1260,(6,67))]:
            mask = Image.frombytes('1',box,raster[start:end])
            black.paste(0, (*origin,origin[0]+box[0],origin[1]+box[1]), mask)
        return black, red
    if template == 'm3_clock':
        return render_m3_clock_v4(int(fields.get('hour', 0)), int(fields.get('minute', 0)),
                                  visible.get('date_line', ''),
                                  tuple(visible.get(k, '') for k in ('weather_condition', 'temp_range', 'weather_extra')),
                                  (visible.get('next_line', ''), 'next_line' in red_fields),
                                  (visible.get('note_line', ''), 'note_line' in red_fields))[:2]
    if template == 'calendar_schedule' and 'calendar_day' in fields:
        day = date.fromisoformat(fields['calendar_day'])
        return render_xl3_office(day.year, day.month, day.day, fields['timeline'],
                                 fields['bottom'], fields['milestones'], preview=False)
    if template in ('blank', 'notice', 'weather', 'study_timer') or red_fields != RED_FIELDS_BY_TEMPLATE.get(template, set()):
        bw, red = (Image.new('1', (width, height), 1) for _ in range(2))
        draws = {False: ImageDraw.Draw(bw), True: ImageDraw.Draw(red)}
        y = 8
        keys = ('date_line', 'weekday', 'weather_line', 'countdown_line', 'next_line', 'note_line', 'task_line')
        for key in (*keys, *sorted(visible.keys() - set(keys))):
            for line in visible.get(key, '').splitlines():
                if not line.strip():
                    continue
                if y + 15 > height:
                    break
                draw = draws[key in red_fields]
                draw.text((8, y), line, font=_fit(draw, line, 22, width - 16, heavy_han=(width, height) == (400, 300)), fill=0, anchor='lt')
                y += 27
        return bw, red
    return render_clock_calendar_bwr(visible, width, height, red_fields)[:2]


def calendar_fields(plan, day, now, warning):
    wall = now.strftime('%H:%M') if day == now.date() else '00:00'
    schedule = sorted(plan['schedule'], key=lambda row: row['start'])
    timeline = []
    next_found = False
    for row in schedule:
        if row.get('done') or row['end'] <= wall:
            state = 'done'
        elif row['start'] <= wall:
            state = 'running'
        else:
            state = 'future' if next_found else 'next'
            next_found = True
        timeline.append([row['start'], row['label'], state])
    countdowns = []
    for entry in plan.get('countdowns', []):
        if target := entry.get('target_date'):
            countdowns.append(f"{entry['label']} {(date.fromisoformat(target) - day).days}天")
        elif display := entry.get('display'):
            countdowns.append(display)
    bottom = plan.get('xl3_bottom', {})
    progress = bottom.get('week_progress', {})
    items = [' '.join(item.split()) for item in bottom.get('retest_list', []) if item.strip()]
    retest_lines = xl3_retest_lines(day.year, day.month, items)
    milestones = sorted({marker.day for item in bottom.get('milestones', [])
                         if (marker := date.fromisoformat(item['date'])).strftime('%Y-%m') == day.strftime('%Y-%m')})
    return {
        'calendar_day': day.isoformat(), 'timeline': timeline, 'milestones': milestones,
        'layout_revision': 6,
        'bottom': {'mode': 'day', 'countdown_line': ' · '.join(countdowns[:2]),
                   'countdowns': countdowns[:2],
                   'progress': [progress.get('done', 0), progress.get('total', 0)],
                   'streak': progress.get('streak', 0), 'retest_line': retest_lines[0],
                   'retest_lines': retest_lines,
                   'warning': warning},
    }


def strip(text, width, height, size):
    canvas = Image.new('1', (width, height), 1)
    draw = ImageDraw.Draw(canvas)
    while True:
        font = _font(size)
        bbox = draw.textbbox((0, 0), text, font=font, anchor='lt')
        if size <= 6 or (bbox[3] <= height and bbox[2] <= width):
            break
        size -= 1
    draw.text((0, 0), text, font=font, anchor='lt', fill=0)
    return packed(canvas)


def packed(image):
    width, height = image.size
    data = bytearray(image.tobytes())
    if width % 8:
        padding = (1 << (8 - width % 8)) - 1
        stride = (width + 7) // 8
        for row in range(height):
            data[(row + 1) * stride - 1] |= padding
    return {'w': width, 'h': height, 'data_b64': base64.b64encode(data).decode('ascii')}


def m3_notice(frame):
    fields = frame['fields']
    rows = []
    for key in ('note_line', 'next_line', 'task_line'):
        for line in str(fields.get(key, '')).splitlines():
            if line.strip() and len(rows) < 2:
                rows.append(strip(line.strip(), 200, 15, 15))
    # An empty notice clears the previous one and uses the regular day plan.
    return {**{key: frame[key] for key in ('version', 'hash', 'expires_at')}, 'rows': rows}


def asset_pack(site, start_day, plans, weather):
    today = plans.get(start_day.isoformat(), {})
    def first_line(day):
        return f'{day.year}年{day.month}月{day.day}日 星期{"一二三四五六日"[day.weekday()]}'

    def date_strip(day):
        image = Image.new('1', (204, 15), 1)
        ImageDraw.Draw(image).text((0, 0), first_line(day), font=_font(15 if "pixel12" in _configured_fonts() else 14, bold=True), anchor='lt', fill=0)
        return packed(image)

    strips = {'date_strip': date_strip(start_day),
              'label:剩余': packed(render_strip('剩余')),
              'unit:minutes_later': packed(render_strip('分钟后')),
              'unit:running': packed(render_strip('进行中'))}
    for offset in range(7):
        day = start_day + timedelta(days=offset)
        key = day.isoformat()
        strips[f'date:{key}'] = date_strip(day)
        plan = plans.get(key, {})
        task = plan.get('xl3_bottom', {}).get('minimum_task', '')
        if task:
            strips[f'task:{key}'] = strip(task, 200, 15, 15)
        for entry in plan.get('schedule', []):
            label = entry['label']
            if f'label:{label}' not in strips:
                strips[f'label:{label}'] = strip(label, 139, 15, 15)
    for key, value, height, size in (
        ('weather_condition', weather.get('condition', today.get('weather_condition', '')), 15, 15),
        ('weather_temp', weather.get('range', today.get('temp_range', '')), 16, 14),
        ('weather_extra', weather.get('wind', ''), 13, 12),
    ):
        if value:
            strips[key] = strip(value, 62, height, size)
    return {'ok': True, 'site': site, 'strips': strips, 'weather_date': start_day.isoformat(),
            'schedule': today.get('schedule', []),
            'schedules': {key: plan['schedule'] for key, plan in plans.items()}}


def frame_bytes(image):
    return base64.b64decode(packed(image)['data_b64'])

"""Standalone M3 policy, telemetry and compact black-ink cards."""

import base64
from datetime import datetime
import json
import math
import re
import struct
import zlib

from PIL import Image, ImageDraw

from content import digest
from renderer import _font
from storage import encode
from templates import PRESETS, TemplateError, resolved_values, source_values


DEFAULT_POLICY = dict(autonomous_enabled=True, night_enabled=False, temp_guard=True,
                      interval_minutes=1, full_interval_minutes=60, max_partials=59,
                      night_start_hour=23, night_end_hour=7, night_interval_minutes=60,
                      min_temp=10, max_temp=45)
DEFAULT_CONFIG = dict(sync_interval_seconds=21600, telemetry_interval_seconds=1800)
PANELS = {(212, 104): (64, 15, 12, 200, 18, 1264),
          (250, 122): (80, 17, 16, 232, 21, 1728)}
TELEMETRY_KEYS = {'sampled_at', 'local_seconds', 'battery_mv', 'temperature_c',
                  'last_refresh_mode', 'partial_count', 'successful_refresh_count',
                  'card_crc32', 'policy_revision', 'time_known'}


def integer(value, low, high, name):
    if type(value) is not int or not low <= value <= high:
        raise TemplateError(f'{name}: expected integer between {low} and {high}')
    return value


def object_keys(value, allowed, name):
    if not isinstance(value, dict) or set(value) - allowed:
        raise TemplateError(f'{name}: unexpected field or invalid object')


def validate_config(patch, current):
    object_keys(patch, {*DEFAULT_CONFIG, 'policy'}, 'config')
    result = {**current, 'policy': dict(current['policy'])}
    for key in DEFAULT_CONFIG:
        if key in patch:
            result[key] = integer(patch[key], 60, 604800, key)
    if 'policy' in patch:
        policy = patch['policy']
        object_keys(policy, set(DEFAULT_POLICY), 'policy')
        for key in ('autonomous_enabled', 'night_enabled', 'temp_guard'):
            if key in policy and type(policy[key]) is not bool:
                raise TemplateError(f'{key}: expected a boolean')
        for keys, low, high in ((('interval_minutes', 'night_interval_minutes'), 1, 60),
                                (('full_interval_minutes',), 1, 1440),
                                (('max_partials',), 0, 1440),
                                (('night_start_hour', 'night_end_hour'), 0, 23),
                                (('min_temp', 'max_temp'), -40, 85)):
            for key in keys:
                if key in policy:
                    integer(policy[key], low, high, key)
        result['policy'].update(policy)
        if result['policy']['min_temp'] >= result['policy']['max_temp']:
            raise TemplateError('policy: min_temp must be below max_temp')
    return result


def policy_bytes(policy):
    flags = (int(policy['autonomous_enabled']) | int(policy['night_enabled']) << 1 |
             int(policy['temp_guard']) << 2)
    return struct.pack('<BBBHHBBBbb', 1, flags, policy['interval_minutes'],
                       policy['full_interval_minutes'], policy['max_partials'],
                       policy['night_start_hour'], policy['night_end_hour'],
                       policy['night_interval_minutes'], policy['min_temp'], policy['max_temp'])


def public_config(config):
    return config | {'policy_b64': base64.b64encode(policy_bytes(config['policy'])).decode('ascii')}


def validate_telemetry(body):
    object_keys(body, TELEMETRY_KEYS, 'telemetry')
    if set(body) != TELEMETRY_KEYS:
        raise TemplateError('telemetry: all fields are required')
    sampled = body['sampled_at']
    if type(sampled) not in (int, float) or not math.isfinite(sampled) or not 0 <= sampled <= 32503680000:
        raise TemplateError('sampled_at: expected a Unix timestamp')
    for key in ('local_seconds', 'successful_refresh_count', 'card_crc32'):
        integer(body[key], 0, 2**32 - 1, key)
    for key in ('policy_revision', 'partial_count'):
        integer(body[key], 0, 65535, key)
    battery = body['battery_mv']
    if battery is not None:
        integer(battery, 0, 65535, 'battery_mv')
    temperature = body['temperature_c']
    if temperature is not None and (type(temperature) not in (int, float) or
                                     not math.isfinite(temperature) or not -128 <= temperature <= 127):
        raise TemplateError('temperature_c: expected a temperature or null')
    if body['last_refresh_mode'] not in ('unknown', 'full', 'partial_bw'):
        raise TemplateError('last_refresh_mode: invalid mode')
    if type(body['time_known']) is not bool:
        raise TemplateError('time_known: expected a boolean')
    return body


def ink_row(text, width, height, size):
    """Pack row-major pixels, MSB first, with black equal to one."""
    image = Image.new('1', (width, height), 0)
    text = ' '.join(str(text).split())
    draw = ImageDraw.Draw(image)
    font = _font(size)
    if draw.textlength(text, font=font) > width:
        while text and draw.textlength(text + '…', font=font) > width:
            text = text[:-1]
        text += '…'
    draw.text((0, 0), text, font=font, fill=1, anchor='lt')
    return image.tobytes()


def card(values, panel, expires_at=None, notice=None):
    weather_width, weather_height, weather_size, bottom_width, bottom_height, total = PANELS[panel]
    top = b''.join(ink_row(values.get(key, ''), weather_width, weather_height, weather_size)
                   for key in ('weather_condition', 'temp_range', 'weather_extra'))
    bottom = (values.get('next_line', ''), values.get('note_line') or values.get('task_line', ''))
    if notice is not None:
        lines = []
        for key in ('note_line', 'note_line2'):
            lines.extend(str(notice.get(key, '')).splitlines())
        bottom = (lines + ['', ''])[:2]
    data = top + b''.join(ink_row(line, bottom_width, bottom_height, 16) for line in bottom)
    data += bytes(total - len(data))
    return dict(data_b64=base64.b64encode(data).decode('ascii'), crc32=zlib.crc32(data),
                hash=digest(data), expires_at=expires_at)


class ClockService:
    def clock_display(self, display_id, gateway=None):
        from service import APIError
        if not isinstance(display_id, str) or not re.fullmatch(r'[a-z0-9][a-z0-9-]{0,63}', display_id):
            raise TemplateError('display_id: invalid display ID')
        info = self.display(display_id, gateway)
        if (info['width'], info['height']) not in PANELS or info.get('clock_capable') is False:
            raise APIError(400, 'standalone clock requires a compatible 2.13 inch display')
        return info

    @staticmethod
    def clock_record(db, display_id):
        row = db.execute('SELECT body FROM clock_state WHERE id=?', (display_id,)).fetchone()
        record = json.loads(row[0]) if row else {}
        record.setdefault('config', DEFAULT_CONFIG | {'policy': dict(DEFAULT_POLICY)})
        record.setdefault('config_updated_at', None)
        record.setdefault('telemetry', None)
        record.setdefault('telemetry_received_at', None)
        return record

    @staticmethod
    def save_clock_record(db, display_id, record):
        db.execute('INSERT OR REPLACE INTO clock_state VALUES (?, ?)', (display_id, encode(record)))

    def clock_state(self, db, display_id, info=None):
        info = info or self.clock_display(display_id)
        record = self.clock_record(db, display_id)
        binding = self.binding(db, display_id, info)
        supported = binding['template_id'] == 'm3_clock'
        return dict(ok=True, display_id=display_id, server_time=self.now(),
                    **(record | {'config': public_config(record['config'])}),
                    layout={'supported': supported, 'template_id': binding['template_id'],
                            'reason': None if supported else 'standalone clock requires the m3_clock template'})

    def set_clock_config(self, body):
        if set(body) != {'display_id', 'config'}:
            raise TemplateError('expected display_id and config')
        display_id = body['display_id']
        info = self.clock_display(display_id)
        with self.storage.transaction(write=True) as db:
            record = self.clock_record(db, display_id)
            record['config'] = validate_config(body['config'], record['config'])
            record['config_updated_at'] = self.now()
            self.save_clock_record(db, display_id, record)
            return self.clock_state(db, display_id, info)

    def gateway_clock(self, body, gateway):
        from service import APIError
        object_keys(body, {'display_id', 'width', 'height', 'telemetry', 'config', 'telemetry_only'}, 'clock')
        only = body.get('telemetry_only', False)
        if type(only) is not bool or (only and ('telemetry' not in body or 'config' in body)):
            raise TemplateError('clock: telemetry_only requires a sample and no config')
        info = self.clock_display(body.get('display_id'), gateway)
        width, height = body.get('width'), body.get('height')
        if type(width) is not int or type(height) is not int or (width, height) not in PANELS:
            raise TemplateError('clock: expected 212×104 or 250×122 panel')
        telemetry = validate_telemetry(body['telemetry']) if 'telemetry' in body else None
        with self.storage.transaction(write=True) as db:
            display_id = body['display_id']
            binding = None if only else self.binding(db, display_id, info)
            if not only and binding['template_id'] != 'm3_clock':
                raise APIError(409, 'standalone clock requires the m3_clock template')
            record = self.clock_record(db, display_id)
            record['reported_canvas'] = {'w': width, 'h': height}
            if 'config' in body:
                record['config'] = validate_config(body['config'], record['config'])
                record['config_updated_at'] = self.now()
            if telemetry is not None:
                previous = record['telemetry']
                if previous is None or telemetry['sampled_at'] >= previous['sampled_at']:
                    record.update(telemetry=telemetry, telemetry_received_at=self.now())
            self.save_clock_record(db, display_id, record)
            if only:
                return dict(ok=True, telemetry_only=True)
            local = self.local()
            day, plan, weather = self.template_inputs(db, self.display_site(info), local)
            sources = source_values(day, local, plan, weather, self.display_site(info))
            values = resolved_values(PRESETS['m3_clock'], sources, binding['values'])
            overlay = binding.get('overlay')
            if overlay and overlay['expires_at'] <= self.now():
                overlay = None
            fallback = card(values, (width, height))
            current = fallback
            if overlay:
                if overlay['template_id'] == 'notice':
                    current = card(values, (width, height), overlay['expires_at'], overlay['values'])
                elif overlay['template_id'] == 'm3_clock':
                    current = card(values | overlay['values'], (width, height), overlay['expires_at'])
                else:
                    raise APIError(409, 'standalone clock overlay requires m3_clock or notice')
            local_seconds = int((local.replace(tzinfo=None) - datetime(2000, 1, 1)).total_seconds())
            result = dict(ok=True, server_time=self.now(), local_seconds=local_seconds,
                          config=public_config(record['config']), card=current,
                          telemetry=record['telemetry'], telemetry_received_at=record['telemetry_received_at'])
            if overlay:
                result['fallback_card'] = fallback
            return result

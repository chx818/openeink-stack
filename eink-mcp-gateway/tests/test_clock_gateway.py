"""Standalone clock endpoints, persistence and compact card contracts."""

import base64
from datetime import datetime
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib
from zoneinfo import ZoneInfo

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vps'))

from clock_service import card, ink_row
from production import create_app
from service import Service


class ClockGatewayTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        root = Path(temporary.name)
        self.db = root / 'clock.sqlite3'
        self.auth = root / 'auth.json'
        self.tokens = {name: letter * 43 for name, letter in
                       [('muse', 'm'), ('office', 'o'), ('home', 'h'), ('monitor', 'r')]}
        hashed = lambda name: hashlib.sha256(self.tokens[name].encode()).hexdigest()
        self.auth.write_text(json.dumps({'muse': [hashed('muse')],
            'gateways': {'gw-office': [hashed('office')], 'gw-home': [hashed('home')]},
            'monitors': {'gw-office': [hashed('monitor')]}}))
        self.config = json.loads((ROOT / 'deploy/config.json').read_text())
        self.config['gateways']['gw-home'] = {'site': 'home'}
        self.config['displays']['home-m3'] = dict(self.config['displays']['stellar-m3'], gateway_id='gw-home')
        self.time = datetime(2026, 12, 18, 12, tzinfo=ZoneInfo('Asia/Hong_Kong')).timestamp()
        self.restart()

    def restart(self):
        self.client = create_app(self.config, db_path=self.db, auth_path=self.auth,
                                 now=lambda: self.time, write_interval=0).test_client()

    def call(self, method, path, body=None, token='muse', code=200):
        response = self.client.open(path, method=method, json=body,
            headers={'Authorization': 'Bearer ' + self.tokens.get(token, token)})
        self.assertEqual(response.status_code, code, response.get_data(as_text=True))
        return response.json

    def sync(self, **more):
        return self.call('POST', '/v1/gateway/clock',
                         dict(display_id='stellar-m3', width=212, height=104, **more), token='office')

    def telemetry(self, **more):
        return dict(sampled_at=self.time, local_seconds=850000000, battery_mv=2950,
                    temperature_c=22, last_refresh_mode='partial_bw', partial_count=5,
                    successful_refresh_count=300, card_crc32=0xFFFFFFFF, policy_revision=512,
                    time_known=True, **more)

    def set_values(self, values, **more):
        return self.call('POST', '/v1/displays/set_content',
                         dict(display_id='stellar-m3', values=values, **more))

    def test_authentication_scope_ownership_and_panel_validation(self):
        route = '/v1/gateway/clock'
        body = dict(display_id='stellar-m3', width=212, height=104)
        self.call('POST', route, body, token='x' * 43, code=401)
        for scope in ('muse', 'monitor', 'home'):
            self.call('POST', route, body, token=scope, code=403)
        for changed in ({'width': 400}, {'height': 122}, {'width': True}, {'extra': 0},
                        {'display_id': 'stellar-xl3'}, {'display_id': 'missing'}):
            self.call('POST', route, body | changed, token='office',
                      code=404 if changed.get('display_id') == 'missing' else 400)
        self.call('GET', '/v1/clock/stellar-m3', token='office', code=403)
        self.call('GET', '/v1/clock/home-m3', token='monitor', code=403)
        self.call('POST', '/v1/clock/config', {'display_id': 'stellar-m3', 'config': {}}, token='monitor', code=403)
        self.assertIsNone(self.call('GET', '/v1/clock/stellar-m3', token='monitor')['telemetry'])

    def test_default_policy_config_merges_and_persists(self):
        state = self.call('GET', '/v1/clock/stellar-m3')
        self.assertIsNone(state['config_updated_at'])
        self.assertEqual(base64.b64decode(state['config']['policy_b64']), bytes([1, 5, 1, 60, 0, 59, 0, 23, 7, 60, 10, 45]))
        first = {'sync_interval_seconds': 7200, 'policy': {'night_enabled': True, 'min_temp': -10}}
        self.call('POST', '/v1/clock/config', {'display_id': 'stellar-m3', 'config': first})
        self.sync(config={'telemetry_interval_seconds': 60, 'policy': {'max_partials': 0}})
        self.restart()
        stored = self.call('GET', '/v1/clock/stellar-m3')
        self.assertEqual(stored['config_updated_at'], self.time)
        config = stored['config']
        self.assertEqual((config['sync_interval_seconds'], config['telemetry_interval_seconds']), (7200, 60))
        self.assertEqual((config['policy']['max_partials'], config['policy']['min_temp']), (0, -10))
        self.assertTrue(config['policy']['night_enabled'])
        self.assertEqual(self.sync()['config'], config)
        state = self.call('POST', '/v1/displays/get_state', {'display_id': 'stellar-m3'})
        self.assertEqual(state['display']['clock']['config'], config)

    def test_strict_config_and_telemetry_validation_is_atomic(self):
        invalid = [{'unexpected': 1}, {'sync_interval_seconds': True}, {'sync_interval_seconds': 59},
                   {'telemetry_interval_seconds': 604801}, {'policy': []}, {'policy': {'extra': 1}},
                   {'policy': {'night_enabled': 1}}, {'policy': {'interval_minutes': 0}},
                   {'policy': {'night_interval_minutes': 61}}, {'policy': {'full_interval_minutes': 1441}},
                   {'policy': {'max_partials': -1}}, {'policy': {'night_start_hour': 24}},
                   {'policy': {'min_temp': 45}}, {'policy': {'max_temp': 10}}, {'policy': {'min_temp': -41}}]
        for config in invalid:
            with self.subTest(config=config):
                self.call('POST', '/v1/clock/config', {'display_id': 'stellar-m3', 'config': config}, code=400)
        telemetry = self.telemetry()
        bad_values = {'sampled_at': float('nan'), 'local_seconds': -1, 'battery_mv': '3000',
                      'temperature_c': True, 'last_refresh_mode': 'partial', 'partial_count': 65536,
                      'successful_refresh_count': 2**32, 'card_crc32': -1, 'policy_revision': 65536,
                      'time_known': 1, 'unexpected': 0}
        for key, value in bad_values.items():
            with self.subTest(key=key):
                self.call('POST', '/v1/gateway/clock', dict(display_id='stellar-m3', width=212, height=104,
                    config={'sync_interval_seconds': 3600}, telemetry=telemetry | {key: value}), token='office', code=400)
        self.call('POST', '/v1/gateway/clock', dict(display_id='stellar-m3', width=212, height=104,
                  telemetry={}), token='office', code=400)
        self.assertIsNone(self.call('GET', '/v1/clock/stellar-m3')['config_updated_at'])

    def test_local_renderer_only_uploads_telemetry(self):
        sample = self.telemetry()
        body = dict(display_id='stellar-m3', width=212, height=104, telemetry_only=True, telemetry=sample)
        self.assertEqual(self.call('POST','/v1/gateway/clock', body, token='office'), dict(ok=True,telemetry_only=True))
        self.assertEqual(self.call('GET','/v1/clock/stellar-m3',token='monitor')['telemetry'],sample)
        self.call('POST','/v1/gateway/clock', body | dict(config={}), token='office', code=400)

    def test_telemetry_keeps_latest_sample_and_survives_restart_without_ack(self):
        telemetry = self.telemetry()
        self.assertEqual(self.sync(telemetry=telemetry)['telemetry'], telemetry)
        self.time += 30
        self.sync(telemetry=telemetry | {'sampled_at': telemetry['sampled_at'] - 1, 'partial_count': 1})
        self.restart()
        state = self.call('GET', '/v1/clock/stellar-m3', token='monitor')
        self.assertEqual(state['telemetry'], telemetry)
        self.assertEqual(state['telemetry_received_at'], telemetry['sampled_at'])
        display = self.call('POST', '/v1/displays/get_state', {'display_id': 'stellar-m3'})['display']
        self.assertEqual(display['applied_version'], 0)
        self.assertIsNone(display['last_seen'])
        self.assertEqual(display['partial_count_since_full'], 0)

    def test_exact_card_regions_padding_hash_and_black_bit_packing(self):
        self.assertEqual(ink_row('', 200, 18, 16), bytes(450))
        for panel, region, bottom_offset, size in [((212, 104), (64, 15), 360, 1264),
                                                  ((250, 122), (80, 17), 510, 1728)]:
            result = self.call('POST', '/v1/gateway/clock',
                dict(display_id='stellar-m3', width=panel[0], height=panel[1]), token='office')
            self.assertEqual(len(base64.b64decode(result['card']['data_b64'])), size)
            self.assertEqual(result['local_seconds'], int((datetime(2026, 12, 18, 12) - datetime(2000, 1, 1)).total_seconds()))
            values = {'weather_condition': 'Sunny', 'temp_range': '10~20', 'weather_extra': 'Wind',
                      'next_line': 'Next', 'task_line': 'Task'}
            self.set_values(values)
            result = self.call('POST', '/v1/gateway/clock',
                dict(display_id='stellar-m3', width=panel[0], height=panel[1]), token='office')['card']
            raw = base64.b64decode(result['data_b64'])
            self.assertEqual(result['crc32'], zlib.crc32(raw))
            self.assertEqual(result['hash'], hashlib.sha256(raw).hexdigest()[:16])
            self.assertEqual(raw[:bottom_offset], b''.join(ink_row(values[k], *region, 12 if panel[0] == 212 else 16)
                for k in ('weather_condition', 'temp_range', 'weather_extra')))
            decoded = Image.frombytes('1', region, raw[:region[0] // 8 * region[1]])
            self.assertIsNotNone(decoded.getbbox())
            self.assertEqual(raw[-4:], bytes(4))
        with patch('clock_service.ink_row', side_effect=lambda text, w, h, size: bytes([128]) + bytes(w // 8 * h - 1)):
            raw = base64.b64decode(card({}, (212, 104))['data_b64'])
        self.assertEqual([raw[offset] for offset in (0, 120, 240, 360, 810)], [128] * 5)

    def test_current_inputs_configured_slots_notice_expiry_and_stale_desired(self):
        plan = {'site': 'office', 'plan_date': '2026-12-18', 'schedule': [],
                'xl3_bottom': {'minimum_task': 'Current task'}}
        self.call('POST', '/v1/dayplan', plan)
        first = self.sync()['card']
        weather = {'site': 'office', 'date': '2026-12-18', 'condition': 'Rain', 'temp_min_c': 10, 'temp_max_c': 20}
        self.call('POST', '/v1/weather', weather)
        current = self.sync()['card']
        self.assertNotEqual(first['hash'], current['hash'])
        worker = Service(self.config, self.db, now=lambda: self.time, write_interval=0)
        worker.write({'display_id': 'stellar-m3', 'template': 'm3_clock',
                      'fields': {'weather_condition': 'Stale', 'next_line': 'Stale', 'note_line': 'Stale'}})
        self.assertEqual(self.sync()['card']['hash'], current['hash'])
        self.set_values({'next_line': 'Muse next', 'task_line': 'Muse task'})
        base = self.sync()['card']
        self.assertNotEqual(base['hash'], current['hash'])
        self.set_values({'note_line': 'Alert', 'note_line2': 'Message'}, expires_at=self.time + 120)
        notice = self.sync()
        self.assertEqual(notice['fallback_card'], base)
        self.assertEqual(notice['card']['expires_at'], self.time + 120)
        self.assertNotEqual(notice['card']['hash'], base['hash'])
        self.time += 120
        expired = self.sync()
        self.assertEqual(expired['card'], base)
        self.assertNotIn('fallback_card', expired)

    def test_explicit_layout_is_reported_and_preserved_during_registration(self):
        self.call('PUT', '/v1/displays/stellar-m3/template', {'template_id': 'blank'})
        state = self.call('GET', '/v1/clock/stellar-m3')
        self.assertFalse(state['layout']['supported'])
        self.call('POST', '/v1/gateway/clock', dict(display_id='stellar-m3', width=212, height=104), token='office', code=409)
        route = '/v1/gateway/displays'
        self.call('POST', route, {'display_id': 'new-m3', 'kind': 'm3'}, token='office')
        self.call('PUT', '/v1/displays/new-m3/template', {'template_id': 'blank'})
        result = self.call('POST', route, {'display_id': 'new-m3', 'kind': 'm3', 'tag_clock': True}, token='office')
        self.assertFalse(result['local_clock'])
        self.assertEqual(self.call('GET', '/v1/clock/new-m3')['layout']['template_id'], 'blank')
        self.call('POST', route, {'display_id': 'clock-m3', 'kind': 'm3', 'tag_clock': True}, token='office')
        self.assertTrue(self.call('GET', '/v1/clock/clock-m3')['layout']['supported'])
        self.call('POST', route, {'display_id': 'old-m3', 'kind': 'm3'}, token='office')
        self.call('POST', route, {'display_id': 'old-m3', 'kind': 'm3', 'tag_clock': True}, token='office')
        self.assertTrue(self.call('GET', '/v1/clock/old-m3')['layout']['supported'])
        self.call('POST', route, {'display_id': 'bad-xl3', 'kind': 'xl3', 'tag_clock': True}, token='office', code=400)


    def test_independent_panel_geometry_and_compatibility(self):
        from io import BytesIO
        self.config['displays']['home-m3']['model']='Other vendor'
        self.restart()
        for w,h in [(212,104),(250,122)]:
            data=dict(display_id='home-m3',width=w,height=h)
            self.call('POST','/v1/gateway/clock',data,token='home')
            self.restart()
            displays=self.call('GET','/v1/displays')['displays']
            item=next(d for d in displays if d['display_id']=='home-m3')
            self.assertEqual(item['width'],250)  # Legacy frame transport
            self.assertEqual(item['panel'],dict(size_in='2.13',width=w,height=h,
                             resolution='low' if w==212 else 'high',source='clock'))
            preview=self.client.post('/v1/templates/m3_clock/preview',json={'display_id':'home-m3'},
                        headers={'Authorization':'Bearer '+self.tokens['muse']})
            self.assertEqual(preview.status_code,200)
            self.assertEqual(Image.open(BytesIO(preview.data)).size,(w,h))
        large=next(d for d in displays if d['display_id']=='stellar-xl3')
        self.assertEqual(large['panel']['size_in'],'4.2')
        self.assertNotIn('clock',large)

    def test_custom_low_and_high_canvases(self):
        from io import BytesIO
        for w,h in [(212,104),(250,122),(400,300)]:
            tpl=dict(id='custom-'+str(w),name='board',canvas=dict(w=w,h=h,colors='bwr'),
                     slots=[],layout=[dict(type='text',x=5,y=5,static='测试',font_size=16)])
            self.call('POST','/v1/templates',tpl)
            preview=self.client.post('/v1/templates/'+tpl['id']+'/preview',json={},
                        headers={'Authorization':'Bearer '+self.tokens['muse']})
            self.assertEqual(preview.status_code,200)
            self.assertEqual(Image.open(BytesIO(preview.data)).size,(w,h))


if __name__ == '__main__':
    unittest.main()

import hashlib
import io
import json
import sys
import tempfile
import unittest
from datetime import datetime
from pathlib import Path

from PIL import Image
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vps'))

from production import create_app
from service import Service


class TemplateFlow(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.config = json.loads((ROOT / 'deploy/config.json').read_text())
        self.config['gateways']['gw-home'] = {'site': 'home'}
        self.config['displays']['home-xl3n'] = dict(self.config['displays']['stellar-xl3'],
                                                  gateway_id='gw-home', automatic_calendar=False)
        self.tz = ZoneInfo('Asia/Hong_Kong')
        self.clock(15, 12)
        self.db = root / 'db'
        auth = root / 'tokens.json'
        auth.write_text(json.dumps({'muse': [hashlib.sha256(b'm' * 43).hexdigest()], 'gateways': {}}))
        app = create_app(self.config, db_path=self.db, auth_path=auth, now=lambda: self.now, write_interval=0)
        self.client = app.test_client()
        self.worker = Service(self.config, self.db, now=lambda: self.now, write_interval=0)

    def clock(self, day, hour, minute=0, second=0):
        self.now = datetime(2026, 12, day, hour, minute, second, tzinfo=self.tz).timestamp()

    def call(self, method, path, data=None, code=200):
        result = self.client.open(path, method=method, json=data, headers={'Authorization': 'Bearer ' + 'm' * 43})
        self.assertEqual(result.status_code, code, result.get_data(as_text=True) if result.is_json else path)
        return result.json if result.is_json else result.data

    def bind(self, ident, display='home-xl3n'):
        return self.call('PUT', f'/v1/displays/{display}/template', {'template_id': ident})

    def desired(self, display='home-xl3n'):
        return self.call('POST', '/v1/displays/get_state', {'display_id': display})

    def content(self, values, **more):
        return self.call('POST', '/v1/displays/set_content', {'display_id': 'home-xl3n', 'values': values, **more})

    def plan(self, site, day, task, notes=()):
        return {'site': site, 'plan_date': f'2026-12-{day}', 'schedule': [],
                'xl3_bottom': {'minimum_task': task, 'retest_list': [task]}, 'daily_note': list(notes)}

    def test_default_both_sites_patch_and_midnight_recompute(self):
        self.call('POST', '/v1/dayplan', self.plan('home', 15, 'Today home'))
        self.call('POST', '/v1/dayplan', self.plan('office', 15, 'Today office'))
        before = [self.desired(d)['desired']['version'] for d in ('home-xl3n', 'stellar-xl3')]
        for site in ('home', 'office'):
            self.call('POST', '/v1/dayplan/patch', self.plan(site, 15, 'Updated ' + site))
        after = [self.desired(d)['desired']['version'] for d in ('home-xl3n', 'stellar-xl3')]
        self.assertTrue(all(a > b for a, b in zip(after, before)))
        note = {'title': 'Tomorrow title', 'body': 'Tomorrow body'}
        self.call('POST', '/v1/dayplan', self.plan('home', 16, 'Tomorrow task', [note]))
        self.clock(15, 23, 57)
        self.worker.refresh_calendars()
        pending = self.desired()['desired']
        self.assertEqual(pending['target_at'], self.now + 60)
        self.assertEqual(pending['fields']['line1'], 'Tomorrow task')
        self.assertEqual(pending['fields']['notes'], [note])
        with self.worker.storage.transaction() as db:
            status = {item['gateway_id']: item for item in self.worker.gateway_status(db)}
        self.assertEqual(status['gw-home']['wake_until'], pending['target_at'] + 120)
        self.clock(15, 23, 58)
        self.worker.refresh_calendars()
        self.assertEqual(self.desired()['desired']['version'], pending['version'])

    def test_notice_expiry_same_layout_and_layout_switch(self):
        self.call('POST', '/v1/dayplan', self.plan('home', 15, 'Initial task'))
        rejected = self.call('PUT', '/v1/displays/home-xl3n/template', {'template_id': 'notice'}, code=400)
        self.assertIn('overlay', rejected['error'])
        base = self.desired()['desired']
        self.worker.ack({'display_id': 'home-xl3n', 'applied_version': base['version'],
                         'refresh_mode_used': 'full'}, 'gw-home')
        self.content({'line1': 'New task'})
        updated = self.desired()['desired']
        self.assertEqual(updated['red_hash'], base['red_hash'])
        self.assertEqual(updated['refresh_mode'], 'partial_bw')
        self.content({'notes': [{'title': 'New red heading', 'body': 'Body'}]})
        self.assertEqual(self.desired()['desired']['refresh_mode'], 'full')
        self.call('POST', '/v1/displays/set_desired_content', {
            'display_id': 'home-xl3n', 'template': 'notice', 'fields': {'note_line': 'Temporary'},
            'expires_at': self.now + 60})
        active = self.desired()
        self.assertEqual(active['binding']['template_id'], 'home_minimal')
        self.assertEqual(active['desired']['template'], 'notice')
        self.now += 60
        self.worker.refresh_calendars()
        restored = self.desired()['desired']
        self.assertEqual(restored['template'], 'home_minimal')
        self.assertEqual(restored['fields']['line1'], 'New task')
        self.assertGreater(restored['version'], active['desired']['version'])
        for template in ('calendar_schedule', 'home_minimal', 'note_board', 'home_minimal'):
            result = self.bind(template)
            self.assertEqual((result['refresh_mode'], result['refresh_reason']), ('full', 'template_switch'))
        self.assertEqual(self.bind('home_minimal', 'stellar-xl3')['template_id'], 'home_minimal')

    def test_eight_previews_custom_validation_and_binding(self):
        templates = self.call('GET', '/v1/templates')['templates']
        self.assertEqual(len(templates), 8)
        for template in templates:
            ident = template['id']
            frame = self.call('POST', f'/v1/templates/{ident}/preview', {'values': {}})
            with Image.open(io.BytesIO(frame)) as image:
                self.assertEqual(image.format, 'PNG')
                self.assertEqual(image.size, (250, 122) if ident == 'm3_clock' else (400, 300))
        custom = {'id': 'two-lines', 'name': 'Two lines', 'canvas': {'w': 400, 'h': 300, 'colors': 'bwr'},
                  'slots': [{'name': 'a', 'type': 'text', 'max_len': 5},
                            {'name': 'done', 'type': 'number'}, {'name': 'total', 'type': 'number'}],
                  'layout': {'elements': [
                      {'type': 'text', 'slot': 'a', 'x': 10, 'y': 10, 'font_size': 22, 'max_width': 210},
                      {'type': 'text', 'static': 'Second line', 'x': 10, 'y': 50, 'font_size': 14, 'max_width': 200},
                      {'type': 'progress_bar', 'done_slot': 'done', 'total_slot': 'total', 'x': 10, 'y': 90, 'w': 200, 'h': 18}]}}
        for field, value in [('x', 399), ('font_size', 65)]:
            invalid = json.loads(json.dumps(custom))
            invalid['layout']['elements'][0][field] = value
            error = self.call('POST', '/v1/templates', invalid, code=400)
            self.assertIn(f'layout.elements[0].{"max_width" if field == "x" else field}', error['error'])
        self.call('POST', '/v1/templates', custom)
        ident = 'two-lines'
        values = {'a': 'Hello', 'done': 2, 'total': 3}
        error = self.call('POST', f'/v1/templates/{ident}/preview', {'values': values | {'a': 'Too long'}}, code=400)
        self.assertIn('values.a', error['error'])
        frame = self.call('POST', f'/v1/templates/{ident}/preview', {'values': values})
        self.bind(ident)
        result = self.content(values)
        self.assertTrue(result['changed'])
        picture = self.call('POST', f'/v1/templates/{ident}/preview', {'display_id': 'home-xl3n'})
        self.assertEqual(frame, picture)
        rejected = self.call('PUT', '/v1/displays/stellar-m3/template', {'template_id': ident}, code=400)
        self.assertIn('canvas', rejected['error'])

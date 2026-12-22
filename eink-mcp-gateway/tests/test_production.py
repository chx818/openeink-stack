"""Production-only contracts the original prototype tests do not cover."""

import hashlib
import json
from datetime import date, datetime, timedelta
from zoneinfo import ZoneInfo
from pathlib import Path
import secrets
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vps'))
from production import create_app


class ProductionTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        root = Path(scratch.name)
        self.config = json.loads((ROOT / 'deploy/config.json').read_text())
        self.config['gateways']['gw-home'] = {'site': 'home'}
        self.config['displays']['home-m3'] = dict(self.config['displays']['stellar-m3'], gateway_id='gw-home')
        self.muse, self.office, self.home = [secrets.token_urlsafe(32) for _ in range(3)]
        sha = lambda token: hashlib.sha256(token.encode()).hexdigest()
        self.auth = root / 'tokens.json'
        self.auth.write_text(json.dumps({'muse': [sha(self.muse)], 'gateways': {
            'gw-office': [sha(self.office)], 'gw-home': [sha(self.home)]}}))
        self.db = root / 'state.sqlite3'
        self.time = 1797217200
        self.restart()

    def restart(self):
        self.client = create_app(self.config, db_path=self.db, auth_path=self.auth,
                                 now=lambda: self.time).test_client()

    def request(self, method, path, token, body=None, **headers):
        return self.client.open(path, method=method, json=body,
                                headers={'Authorization': f'Bearer {token}', **headers})

    def content(self, **fields):
        return self.request('POST', '/v1/displays/set_desired_content', self.muse,
            {'display_id': 'stellar-m3', 'template': 'clock_calendar', 'fields': fields})

    def state(self):
        return self.request('POST', '/v1/displays/get_state', self.muse, {'display_id': 'stellar-m3'}).json

    def ack(self, **body):
        return self.request('POST', '/v1/gateway/ack', self.office, {'display_id': 'stellar-m3', **body})

    def test_restart_retains_exact_image_and_partial_count(self):
        first = self.content(weather_line='Sunny', countdown_line='Countdown').json
        self.ack(applied_version=first['version'], refresh_mode_used='full')
        self.time += 6
        version = self.content(weather_line='Rain', countdown_line='Countdown').json['version']
        image_path = f'/v1/images/stellar-m3/{version}'
        original = self.request('GET', image_path, self.office)
        self.assertEqual(len(original.data), 7808)
        self.assertEqual(original.headers['X-Image-Hash'], hashlib.sha256(original.data).hexdigest()[:16])
        ack = {'applied_version': version, 'applied_hash': original.headers['X-Image-Hash'],
               'refresh_mode_used': 'partial_bw'}
        self.assertEqual(self.ack(**ack).json['partial_count_since_full'], 1)
        self.restart()
        self.assertEqual(self.ack(**ack).json['partial_count_since_full'], 1)
        self.assertTrue(self.state()['in_sync'])
        self.assertEqual(self.request('GET', image_path, self.office).data, original.data)
        self.assertEqual(self.request('GET', image_path, self.office, Range='bytes=-10').data, original.data[-10:])

    def test_gateway_binding_and_site_assets(self):
        version = self.content(weather_line='Sunny').json['version']
        self.assertEqual(self.request('GET', f'/v1/images/stellar-m3/{version}', self.home).status_code, 403)
        self.assertEqual(self.request('POST', '/v1/gateway/poll', self.home,
                                     {'known_versions': {'stellar-m3': 0}}).status_code, 403)
        self.assertEqual(self.ack(gateway_id='gw-home', applied_version=0).status_code, 403)
        office = self.request('GET', '/v1/gateway/assetpack', self.office)
        self.assertEqual(office.json['site'], 'office')
        self.assertEqual(self.request('GET', '/v1/gateway/assetpack', self.home).json['site'], 'home')
        self.assertEqual(self.request('GET', '/v1/gateway/assetpack', self.office,
                                      **{'If-None-Match': office.headers['ETag']}).status_code, 304)

    def test_rename_keeps_display_state(self):
        import sqlite3
        from contextlib import closing
        path = '/v1/gateway/displays'
        for name in ('living', 'occupied'):
            self.assertEqual(self.request('POST', path, self.home, {'display_id': name, 'kind': 'm3'}).status_code, 200)
        with closing(sqlite3.connect(self.db)) as db, db:
            db.execute("INSERT INTO field_target VALUES ('gw-home','living',212,'[]',1,123)")
            db.execute("INSERT INTO clock_state VALUES ('living','{}')")
            db.execute("INSERT INTO display_template VALUES ('living','{}')")
            db.execute("INSERT INTO frame VALUES ('living',7,?,?)", (json.dumps(dict(display_id='living')), b'frame'))
        def rename(old, new, token=self.home, **extra):
            return self.request('POST', path+'/rename', token, dict(previous_id=old, display_id=new, **extra)).status_code
        self.assertEqual(rename('living','room',self.office),403)
        self.assertEqual(rename('living','occupied'),409)
        self.assertEqual(rename('living','home-m3'),409)
        self.assertEqual(rename('home-m3','room'),409)
        self.assertEqual(rename('living','living'),400)
        self.assertEqual(rename('living','room',field_only=True),409)
        self.assertEqual(rename('living','room'),200)
        self.restart()
        with closing(sqlite3.connect(self.db)) as db, db:
            for table in ('gateway_display','display','clock_state','display_template'):
                self.assertEqual(db.execute(f"SELECT id FROM {table} WHERE id IN ('living','room')").fetchall(), [('room',)])
            self.assertEqual(db.execute("SELECT display,pending,confirmed FROM field_target").fetchone(), ('room',1,123))
            state, image = db.execute("SELECT state,image FROM frame WHERE display_id='room' AND version=7").fetchone()
            self.assertEqual((json.loads(state)['display_id'],image), ('room',b'frame'))

    def test_gateway_registration_and_selected_poll_are_scoped(self):
        route = '/v1/gateway/displays'
        body = {'display_id': 'desk-xl3', 'kind': 'xl3'}
        self.assertEqual(self.request('POST', route, self.muse, body).status_code, 403)
        self.assertEqual(self.request('POST', route, self.office, body).status_code, 200)
        self.assertEqual(self.request('POST', route, self.office, body).status_code, 200)
        self.assertEqual(self.request('POST', route, self.home, body).status_code, 403)
        self.assertEqual(self.request('POST', route, self.office, dict(body, kind='m3')).status_code, 409)
        self.restart()
        listed = self.request('GET', '/v1/displays', self.muse).json['displays']
        self.assertTrue(any(d['display_id'] == 'desk-xl3' and d['width'] == 400 for d in listed))
        frame = self.request('POST', '/v1/displays/set_desired_content', self.muse,
                             {'display_id': 'desk-xl3', 'template': 'notice', 'fields': {'note_line': 'Test'}}).json
        endpoint = '/v1/gateway/poll'
        self.assertEqual(self.request('POST', endpoint, self.office,
                                      {'known_versions': {}, 'selected_displays': []}).json['updates'], [])
        polled = self.request('POST', endpoint, self.office,
                              {'known_versions': {}, 'selected_displays': ['desk-xl3']}).json
        self.assertEqual([d['version'] for d in polled['updates']], [frame['version']])
        ack = {'display_id': 'desk-xl3', 'applied_version': frame['version'],
               'applied_hash': frame['hash'], 'transfer_path': 'tag_flash', 'refresh_mode_used': 'full'}
        self.assertEqual(self.request('POST', '/v1/gateway/ack', self.office, ack).status_code, 200)

    def test_home_assistant_monitor_is_read_only_and_gateway_scoped(self):
        monitor = secrets.token_urlsafe(32)
        auth = json.loads(self.auth.read_text())
        auth['monitors'] = {'gw-home': [hashlib.sha256(monitor.encode()).hexdigest()]}
        self.auth.write_text(json.dumps(auth))
        self.restart()
        endpoint = '/v1/monitor/status'
        response = self.request('GET', endpoint, monitor)
        self.assertEqual(response.status_code, 200)
        self.assertEqual(response.json['site'], 'home')
        self.assertEqual(set(response.json['displays']), {'home-m3'})
        self.assertFalse(response.json['online'])
        self.assertEqual(self.request('GET', endpoint, self.home).status_code, 403)
        self.assertEqual(self.request('POST', '/v1/gateway/wake', monitor,
                                     {'gateway_id': 'gw-home'}).status_code, 403)

    def test_gateway_wake_and_heartbeat_are_distinct_from_screen_ack(self):
        wake_route = '/v1/gateway/wake'
        heartbeat_route = '/v1/gateway/heartbeat'
        command = {'gateway_id': 'gw-office', 'duration_s': 60}
        self.assertEqual(self.request('POST', wake_route, self.office, command).status_code, 403)
        self.assertEqual(self.request('POST', wake_route, self.muse, dict(command, duration_s=59)).status_code, 400)
        until = self.request('POST', wake_route, self.muse, command).json['wake_until']
        health = {'uptime_s': 30, 'heap_free': 200000, 'psram_free': 8000000, 'wifi_rssi': -55,
                  'reset_reason': 'power_on', 'night_mode': 'hourly', 'failed_polls': 0,
                  'displays': {'stellar-m3': {'ble_rssi': None, 'last_error': ''}}}
        self.assertEqual(self.request('POST', heartbeat_route, self.home, health).status_code, 403)
        self.restart()
        result = self.request('POST', heartbeat_route, self.office, health)
        self.assertEqual(result.json['wake_until'], until)
        status = self.request('GET', '/v1/gateway/status', self.muse).json
        office = next(g for g in status['gateways'] if g['gateway_id'] == 'gw-office')
        self.assertEqual(office['last_seen'], self.time)
        self.assertEqual(office['health'], health)
        self.assertIsNone(self.state()['display']['last_seen'])
        self.time = until
        self.assertEqual(self.request('POST', heartbeat_route, self.office, health).json['wake_until'], 0)

    def test_ble_signal_time_source_and_gateway_scope(self):
        monitor = secrets.token_urlsafe(32)
        auth = json.loads(self.auth.read_text())
        auth['monitors'] = {'gw-office': [hashlib.sha256(monitor.encode()).hexdigest()]}
        self.auth.write_text(json.dumps(auth))
        self.restart()
        t = self.time
        item = {'renderer': 'local', 'ble_rssi': -65, 'ble_rssi_at': t, 'ble_rssi_source': 'scan', 'last_error': ''}
        health = {'uptime_s': 120, 'heap_free': 200000, 'psram_free': 8000000, 'wifi_rssi': -44,
                  'reset_reason': 'power_on', 'night_mode': 'normal', 'failed_polls': 0,
                  'displays': {'stellar-m3': item, 'stellar-xl3': {'ble_rssi': -72, 'last_error': ''}}}
        def send():
            return self.request('POST','/v1/gateway/heartbeat',self.office,health).status_code
        def rows(path):
            return {d['display_id']:d for d in self.request('GET',path,self.muse).json['displays']}
        self.assertIsNone(self.state()['display']['ble_rssi'])
        self.assertEqual(send(),200)
        for path in ('/v1/displays','/v1/gateway/status'):
            view = rows(path)
            self.assertTrue(view['stellar-m3']['gateway_online'])
            self.assertEqual(view['stellar-m3']['renderer'],'local')
            self.assertEqual(view['stellar-m3']['ble_rssi_source'],'scan')
            self.assertEqual(view['stellar-xl3']['ble_rssi'],-72)
            self.assertIsNone(view['stellar-xl3']['ble_rssi_at'])
            self.assertIsNone(view['home-m3']['ble_rssi'])
        self.assertEqual(self.state()['display']['ble_rssi'],-65)
        self.assertIsNone(self.state()['display']['last_seen'])
        self.time += 601
        self.assertIsNone(self.state()['display']['ble_rssi'])
        self.assertFalse(self.state()['display']['gateway_online'])
        self.assertEqual(send(),200)
        scoped = self.request('GET','/v1/monitor/status',monitor).json['displays']
        self.assertNotIn('home-m3',scoped)
        self.assertEqual(scoped['stellar-m3']['ble_rssi_at'],t)
        item.update(ble_rssi=-78,ble_rssi_source='connection',ble_rssi_at=self.time)
        self.assertEqual(send(),200)
        self.assertEqual(self.state()['display']['ble_rssi_source'],'connection')
        for key,value in [('ble_rssi_at',True),('ble_rssi_at',self.time+400),('ble_rssi_source','wifi'),('renderer','unexpected'),('ble_rssi',True)]:
            health['displays']['stellar-m3']=dict(item,**{key:value})
            self.assertEqual(send(),400)
        self.assertEqual(self.state()['display']['ble_rssi'],-78)

    def test_local_frames_count_once_and_write_limit_is_enabled(self):
        self.assertEqual(self.content(weather_line='Sunny').status_code, 200)
        self.assertEqual(self.content(weather_line='Rain').status_code, 429)
        ack = {'applied_version': 0, 'applied_hash': '0123456789abcdef',
               'refresh_mode_used': 'partial_bw', 'local_frame': True, 'render_id': self.time}
        self.assertEqual(self.ack(**ack).json['partial_count_since_full'], 1)
        self.assertEqual(self.ack(**ack).json['partial_count_since_full'], 1)
        self.assertEqual(self.ack(**dict(ack, render_id=self.time+1)).json['partial_count_since_full'], 2)
        self.assertFalse(self.state()['in_sync'])
        self.assertEqual(self.ack(applied_version=999).status_code, 400)

    def test_expiry_and_idempotency_survive_restart(self):
        body = {'display_id': 'stellar-m3', 'template': 'notice', 'fields': {'note_line': 'First'},
                'expires_at': self.time+5, 'idempotency_key': 'once'}
        call = lambda: self.request('POST', '/v1/displays/set_desired_content', self.muse, body).json
        version = call()['version']
        self.time += 6
        self.restart()
        retried = call()
        self.assertEqual(retried['version'], version)
        self.assertTrue(retried['deduped'])
        poll = self.request('POST', '/v1/gateway/poll', self.office, {'known_versions': {}})
        self.assertTrue(all(update['version'] != version for update in poll.json['updates']))
        self.assertEqual(self.request('GET', f'/v1/images/stellar-m3/{version}', self.office).status_code, 404)

    def test_m3_notice_is_a_scoped_clock_asset_and_expires(self):
        body = {'display_id': 'stellar-m3', 'template': 'notice',
                'fields': {'note_line': 'First\nSecond', 'task_line': 'Unused'},
                'expires_at': self.time+90}
        notice = self.request('POST', '/v1/displays/set_desired_content', self.muse, body).json
        pack = self.request('GET', '/v1/gateway/assetpack', self.office)
        overlay = pack.json['m3_notices']['stellar-m3']
        self.assertEqual((overlay['version'], overlay['hash']), (notice['version'], notice['hash']))
        self.assertEqual(len(overlay['rows']), 2)
        self.assertIn('date_strip', pack.json['strips'])
        self.assertNotIn('m3_notices', self.request('GET', '/v1/gateway/assetpack', self.home).json)
        poll = self.request('POST', '/v1/gateway/poll', self.office,
                            {'known_versions': {}, 'asset_only_displays': ['stellar-m3']}).json
        self.assertEqual(poll['updates'], [])
        self.ack(applied_version=notice['version'], applied_hash=notice['hash'],
                 local_frame=True, render_id=self.time, refresh_mode_used='partial_bw')
        self.assertTrue(self.state()['in_sync'])
        self.time += 90
        expired = self.request('GET', '/v1/gateway/assetpack', self.office,
                               **{'If-None-Match': pack.headers['ETag']})
        self.assertEqual(expired.status_code, 200)
        self.assertNotIn('m3_notices', expired.json)
        self.assertFalse(self.state()['in_sync'])

    def test_muse_weather_is_dated_scoped_and_persistent(self):
        route = '/v1/weather'
        asset_route = '/v1/gateway/assetpack'
        before = self.request('GET', asset_route, self.office)
        day = date.fromisoformat(next(key[5:] for key in before.json['strips'] if key.startswith('date:')))
        body = {'site': 'office', 'date': day.isoformat(), 'condition': '多云',
                'temp_min_c': 12, 'temp_max_c': 19, 'wind': '微风'}
        self.assertEqual(self.request('POST', route, self.office, body).status_code, 403)
        self.assertEqual(self.request('POST', route, self.muse, dict(body, temp_min_c=20)).status_code, 400)
        self.assertEqual(self.request('POST', route, self.muse, dict(body, date='2026-02-30')).status_code, 400)
        tomorrow = dict(body, date=(day + timedelta(days=1)).isoformat(), condition='晴')
        self.assertTrue(self.request('POST', route, self.muse, tomorrow).json['changed'])
        self.assertEqual(self.request('GET', asset_route, self.office,
                                      **{'If-None-Match': before.headers['ETag']}).status_code, 304)
        self.assertTrue(self.request('POST', route, self.muse, body).json['changed'])
        self.assertFalse(self.request('POST', route, self.muse, body).json['changed'])
        self.restart()
        office = self.request('GET', asset_route, self.office)
        self.assertNotEqual(office.headers['ETag'], before.headers['ETag'])
        self.assertEqual(office.json['weather_date'], day.isoformat())
        self.assertTrue({'weather_condition', 'weather_temp', 'weather_extra'} <= office.json['strips'].keys())
        self.assertNotIn('weather_condition', self.request('GET', asset_route, self.home).json['strips'])
        self.time += 86400
        next_day = self.request('GET', asset_route, self.office)
        self.assertNotEqual(office.json['strips']['weather_condition'], next_day.json['strips']['weather_condition'])

    def test_xl3_server_flow(self):
        from service import Service

        def clock(day, hour, minute):
            self.time = datetime(2026, 12, day, hour, minute, tzinfo=ZoneInfo('Asia/Hong_Kong')).timestamp()

        def render():
            Service(self.config, self.db, now=lambda: self.time, write_interval=0).refresh_calendars()
            return self.request('POST', '/v1/displays/get_state', self.muse, {'display_id': 'stellar-xl3'}).json['desired']

        clock(13, 16, 0)
        route = '/v1/dayplan'
        plan = {'site': 'office', 'plan_date': '2026-12-13',
                'schedule': [{'start': '17:30', 'end': '18:00', 'label': 'Study', 'kind': 'study'}],
                'countdowns': [{'label': 'Exam', 'target_date': '2026-12-20'},
                               {'label': 'Other', 'target_date': None, 'display': 'Other March'}],
                'xl3_bottom': {'week_progress': {'done': 1, 'total': 5, 'streak': 2},
                               'milestones': [{'date': '2026-12-18', 'label': 'Event'}], 'retest_list': ['Review']}}
        self.assertEqual(self.request('POST', route, self.muse, plan).status_code, 200)
        self.assertEqual(self.request('POST', route, self.muse, dict(plan, plan_date='2026-12-14')).status_code, 200)
        first = render()
        self.assertEqual(first['fields']['bottom']['countdown_line'], 'Exam 7天 · Other March')
        self.assertEqual(first['fields']['milestones'], [18])
        image = f"/v1/images/stellar-xl3/{first['version']}"
        one = self.request('GET', image, self.office, Range='bytes=0-4095')
        two = self.request('GET', image, self.office, Range='bytes=4096-')
        self.assertEqual((one.status_code, two.status_code), (206, 206))
        self.assertEqual(two.headers['Content-Range'], 'bytes 4096-29999/30000')
        self.assertEqual(hashlib.sha256(one.data + two.data).hexdigest()[:16], first['hash'])
        ack = {'display_id': 'stellar-xl3', 'applied_version': first['version'], 'refresh_mode_used': 'full',
               'battery_mv': None, 'battery_pct': None, 'transfer_path': 'panel_ram', 'partial_count_since_full': 0}
        self.assertEqual(self.request('POST', '/v1/gateway/ack', self.office, ack).status_code, 200)
        clock(13, 16, 5)
        patch = {'site': 'office', 'plan_date': '2026-12-13', 'xl3_bottom': {'week_progress': {'done': 2}}}
        self.assertEqual(self.request('POST', route+'/patch', self.muse, patch).status_code, 200)
        progress = render()
        self.assertEqual((progress['refresh_mode'], progress['led_blink']), ('partial_bw', 0))
        self.assertEqual(progress['red_hash'], first['red_hash'])
        self.assertEqual(progress['fields']['bottom']['progress'], [2, 5])
        clock(13, 17, 29)
        running = render()
        self.assertEqual((running['refresh_mode'], running['led_blink']), ('full', 2))
        self.assertEqual(running['target_at'], self.time+60)
        clock(13, 22, 0)
        weather = {'site': 'office', 'date': '2026-12-13', 'condition': 'Rain',
                   'temp_min_c': 12, 'temp_max_c': 19, 'warning': 'Heavy rain'}
        self.assertEqual(self.request('POST', '/v1/weather', self.muse, weather).status_code, 200)
        warning = render()
        self.assertEqual(warning['led_blink'], 3)
        self.assertEqual(self.request('POST', '/v1/weather', self.muse, dict(weather, warning='')).status_code, 200)
        self.assertNotEqual(render()['red_hash'], warning['red_hash'])
        clock(13, 23, 55)
        self.assertEqual(render()['fields']['calendar_day'], '2026-12-13')
        clock(13, 23, 57)
        rollover = render()
        self.assertEqual(rollover['fields']['calendar_day'], '2026-12-14')
        self.assertEqual((rollover['target_at'], rollover['led_blink']), (self.time+60, 0))
        clock(14, 7, 0)
        self.assertEqual(render()['version'], rollover['version'])
        version = rollover['version']
        self.assertEqual(self.request('POST', '/v1/gateway/ack', self.office,
                                     dict(ack, applied_version=version)).status_code, 200)
        for index in range(21):
            self.time += 6
            patch.update(plan_date='2026-12-14', xl3_bottom={'week_progress': {'done': 3 + index}})
            self.assertEqual(self.request('POST', route+'/patch', self.muse, patch).status_code, 200)
            frame = render()
            expected = 'partial_bw' if index < 20 else 'full'
            self.assertEqual(frame['refresh_mode'], expected)
            self.assertEqual(self.request('POST', '/v1/gateway/ack', self.office, dict(
                ack, applied_version=frame['version'], refresh_mode_used=expected)).status_code, 200)

    def test_xl3_retest_rows_and_red_layer(self):
        from content import calendar_fields, frame_bytes, planes
        from renderer import xl3_retest_lines

        items = ['一点两地', '百千万', '1310', '绿美广东', '一核一带一区']
        first, second = xl3_retest_lines(2026, 12, items)
        self.assertEqual(first.removeprefix('待重测：').split('  ·  ') + second.split('  ·  '), items)
        queue = items + ['继续复习第' + str(i) + '章' for i in range(7)]
        for year, month, rows in [(2026, 12, 2), (2027, 5, 1), (2027, 8, 1)]:
            lines = [line for line in xl3_retest_lines(year, month, queue) if line]
            self.assertEqual(len(lines), rows)
            visible, count = lines[-1].rsplit(' +', 1)
            lines[-1] = visible
            visible = '  ·  '.join(lines).removeprefix('待重测：').split('  ·  ')
            self.assertEqual(visible, queue[:len(visible)])
            self.assertEqual(int(count), len(queue) - len(visible))
        self.assertEqual(xl3_retest_lines(2026, 12, []), ['', ''])

        now = datetime(2026, 12, 14, 12)
        info = self.config['displays']['stellar-xl3']

        def render(items, warning=''):
            plan = {'schedule': [], 'xl3_bottom': {'retest_list': items}}
            fields = calendar_fields(plan, now.date(), now, warning)
            self.assertEqual(fields['layout_revision'], 6)
            self.assertEqual(fields['bottom']['retest_line'], fields['bottom']['retest_lines'][0])
            return tuple(frame_bytes(layer) for layer in planes(info, 'calendar_schedule', fields, set()))

        bw, red = render(items)
        empty_bw, empty_red = render([])
        warning_bw, warning_red = render(items, '暴雨橙色预警' * 4)
        self.assertNotEqual(bw, empty_bw)
        self.assertEqual(red, empty_red)
        self.assertEqual(warning_bw, render([], '暴雨橙色预警' * 4)[0])
        self.assertNotEqual(warning_red, red)
        self.assertEqual(render(items, ''), (bw, red))

    def test_calendar_checks_raster_after_renderer_restart(self):
        from PIL import Image
        from service import Service

        self.time = datetime(2026, 12, 14, 12, tzinfo=ZoneInfo('Asia/Hong_Kong')).timestamp()
        body = {'site': 'office', 'plan_date': '2026-12-14', 'schedule': []}
        self.assertEqual(self.request('POST', '/v1/dayplan', self.muse, body).status_code, 200)

        def worker():
            return Service(self.config, self.db, now=lambda: self.time, write_interval=0)

        def desired():
            return self.request('POST', '/v1/displays/get_state', self.muse, {'display_id': 'stellar-xl3'}).json['desired']

        worker().refresh_calendars()
        first = desired()
        bw = Image.new('1', (400, 300), 1)
        bw.putpixel((0, 0), 0)
        red = Image.new('1', (400, 300), 1)
        from templates import render as render_template

        def changed_renderer(template, *args, **kwargs):
            if template['id'] == 'calendar_schedule':
                return (bw, red), first['fields']
            return render_template(template, *args, **kwargs)

        with patch('template_service.render', side_effect=changed_renderer) as render:
            restarted = worker()
            restarted.refresh_calendars()
            restarted.refresh_calendars()
        self.assertEqual(sum(call.args[0]['id'] == 'calendar_schedule' for call in render.call_args_list), 1)
        self.assertEqual(desired()['fields'], first['fields'])
        self.assertEqual(desired()['version'], first['version'] + 1)


if __name__ == '__main__':
    unittest.main()

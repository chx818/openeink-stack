"""P3 read-only display preview endpoints: never fake missing frames or mutate state."""
from io import BytesIO
import unittest
from PIL import Image
import test_production as production


class PreviewAPITests(unittest.TestCase):
    setUp = production.ProductionTests.setUp
    restart = production.ProductionTests.restart
    request = production.ProductionTests.request

    def test_reported_canvas_survives_edits_expiry_and_restart(self):
        display='stellar-m3'
        path='/v1/gateways/gw-office/displays/'+display+'/preview'
        def bind(key):
            result=self.request('PUT','/v1/displays/'+display+'/template',self.muse,dict(template_id=key))
            self.assertEqual(result.status_code,200,result.json)
        def update(text,**kw):
            self.time+=10
            result=self.request('POST','/v1/displays/set_content',self.muse,
                                dict(display_id=display,values={'msg':text},**kw))
            self.assertEqual(result.status_code,200,result.json)
        def frame():
            r=self.request('GET',path+'.png',self.muse)
            self.assertEqual(r.status_code,200,r.json)
            self.assertEqual(Image.open(BytesIO(r.data)).size,(w,h))
            return r.data
        for w,h in ((212,104),(250,122)):
            self.assertEqual(self.request('POST','/v1/gateway/clock',self.office,
                dict(display_id=display,width=w,height=h)).status_code,200)
            ident=f'board-{w}'
            layout=dict(id=ident,name='test',canvas=dict(w=w,h=h,colors='bwr'),
                        slots=[dict(name='msg',type='text',max_len=10,layer='bw')],
                        layout=[dict(type='text',slot='msg',x=2,y=2,font_size=16,max_width=156)])
            self.assertEqual(self.request('POST','/v1/templates',self.muse,layout).status_code,200)
            self.assertEqual(self.request('POST',path,self.muse,dict(template_id=ident)).status_code,200)
            bind(ident)
            update('base')
            original=frame()
            update('notice',expires_at=self.time+30)
            self.assertNotEqual(frame(),original)
            self.time+=60
            self.restart()
            production.ProductionTests.state(self)
            self.assertEqual(frame(),original)
            bind('m3_clock')
            self.time+=10

    def test_preview_separates_gateway_tag_and_remote_history(self):
        path='/v1/gateways/gw-office/displays/stellar-xl3/preview.png'
        def beat(items):
            result=self.request('POST','/v1/gateway/heartbeat',self.office,dict(
                uptime_s=1,heap_free=1,psram_free=1,failed_polls=0,reset_reason='ok',
                night_mode='off',wifi_rssi=-52,displays=items))
            self.assertEqual(result.status_code,200)
        self.assertEqual(self.request('PUT','/v1/displays/stellar-xl3/template',self.muse,
                                      dict(template_id='home_minimal')).status_code,200)
        beat({})
        original=self.request('GET',path,self.muse)
        self.assertEqual(original.headers['X-Display-Online'],'false')
        self.assertEqual(original.headers['X-Gateway-Online'],'true')
        self.assertEqual(original.headers['X-Last-Seen'],'')
        for source in ('local','protected'):
            beat({'stellar-xl3':dict(renderer=source,last_error='',ble_rssi=-65,
                 ble_rssi_at=self.time,ble_rssi_source='connection')})
            self.assertEqual(self.request('GET',path,self.muse).status_code,409)
            historical=self.request('GET',path.replace('preview.png','vps-frame.png'),self.muse)
            self.assertEqual(historical.data,original.data)
            self.assertEqual(historical.headers['X-Display-Online'],'true')
            self.assertEqual(historical.headers['X-Renderer'],source)
            self.assertEqual(historical.headers['X-In-Sync'],'false')
            self.time+=100
            self.assertEqual(self.request('GET',path,self.muse).status_code,409)
            self.assertEqual(self.request('GET',path.replace('preview.png','vps-frame.png'),self.muse).headers['X-Display-Online'],'false')
        self.assertEqual(self.request('GET',path+'?source=invalid',self.muse).status_code,400)

    def test_auth_scope_and_missing_frame_returns_409(self):
        path = '/v1/gateways/gw-office/displays/stellar-xl3/preview.png'
        self.assertEqual(self.client.get(path).status_code, 401)
        self.assertEqual(self.request('GET', path, self.office).status_code, 403)
        self.assertIn(self.request('GET', '/v1/gateways/gw-home/displays/stellar-xl3/preview.png', self.muse).status_code, (403, 404))
        missing = self.request('GET', path, self.muse)
        self.assertEqual(missing.status_code, 409)
        self.assertEqual(missing.json['ok'], False)
        self.assertIn('no server-rendered frame', missing.json['error'])

    def test_preview_png_matches_stored_frame_and_sync_headers(self):
        bind = self.request('PUT', '/v1/displays/stellar-xl3/template', self.muse, {'template_id': 'home_minimal'})
        self.assertEqual(bind.status_code, 200, bind.json)
        write = self.request('POST', '/v1/displays/set_content', self.muse, {
            'display_id': 'stellar-xl3',
            'values': {'line1': '预览测试', 'line2': '仅只读回放'},
        })
        self.assertEqual(write.status_code, 200, write.json)
        ver = write.json['version']
        path = '/v1/gateways/gw-office/displays/stellar-xl3/preview.png'
        res = self.request('GET', path, self.muse)
        self.assertEqual(res.status_code, 200)
        self.assertEqual(res.mimetype, 'image/png')
        self.assertEqual(res.headers['X-Preview-Source'], 'vps_frame')
        self.assertEqual(res.headers['X-Frame-Version'], str(ver))
        self.assertEqual(res.headers['X-Applied-Version'], '0')
        self.assertEqual(res.headers['X-In-Sync'], 'false')
        img = Image.open(BytesIO(res.data))
        self.assertEqual(img.size, (400, 300))
        self.assertEqual(img.mode, 'RGB')
        # Acknowledge frame and confirm sync metadata flips without changing pixels.
        ack = self.request('POST', '/v1/gateway/ack', self.office, {
            'gateway_id': 'gw-office',
            'display_id': 'stellar-xl3',
            'applied_version': ver,
            'applied_hash': write.json['hash'],
            'refresh_mode_used': 'full',
        })
        self.assertEqual(ack.status_code, 200, ack.json)
        synced = self.request('GET', path, self.muse)
        self.assertEqual(synced.status_code, 200)
        self.assertEqual(synced.headers['X-In-Sync'], 'true')
        self.assertEqual(synced.headers['X-Applied-Version'], str(ver))
        self.assertEqual(synced.data, res.data)

    def test_dry_run_preview_is_read_only_and_validates_inputs(self):
        before = self.request('POST', '/v1/displays/get_state', self.muse, {'display_id': 'stellar-xl3'}).json
        path = '/v1/gateways/gw-office/displays/stellar-xl3/preview'
        bad = self.request('POST', path, self.muse, {'unexpected': 1})
        self.assertEqual(bad.status_code, 400)
        wrong_gw = self.request('POST', '/v1/gateways/gw-home/displays/stellar-xl3/preview', self.muse, {
            'template_id': 'home_minimal', 'values': {},
        })
        self.assertIn(wrong_gw.status_code, (403, 404))
        ok = self.request('POST', path, self.muse, {
            'template_id': 'home_minimal',
            'values': {'line1': '试排不写屏'},
        })
        self.assertEqual(ok.status_code, 200)
        self.assertEqual(ok.mimetype, 'image/png')
        self.assertEqual(ok.headers['X-Preview-Source'], 'dry_run')
        self.assertEqual(ok.headers['X-Template-Id'], 'home_minimal')
        img = Image.open(BytesIO(ok.data))
        self.assertEqual(img.size, (400, 300))
        after = self.request('POST', '/v1/displays/get_state', self.muse, {'display_id': 'stellar-xl3'}).json
        self.assertEqual(after['display']['desired_version'], before['display']['desired_version'])
        # Confirm dry-run did not create a stored server frame.
        self.assertEqual(self.request('GET', path + '.png', self.muse).status_code, 409)

    def test_preview_png_handles_m3_panel_and_non_dict_bottom_slot(self):
        # Non-dict slot named 'bottom' must not crash write() or /v1/gateway/poll with 500.
        tpl = {
            'id': 'custom-bottom-text', 'name': '底部文字测试', 'version': 1,
            'canvas': {'w': 400, 'h': 300, 'colors': 'bwr'},
            'slots': [{'name': 'bottom', 'type': 'text', 'max_len': 20, 'layer': 'bw'}],
            'layout': {'elements': [{'type': 'text', 'slot': 'bottom', 'x': 12, 'y': 20, 'font_size': 24, 'max_width': 360}]},
        }
        self.assertEqual(self.request('POST', '/v1/templates', self.muse, tpl).status_code, 200)
        self.assertEqual(self.request('PUT', '/v1/displays/stellar-xl3/template', self.muse, {'template_id': 'custom-bottom-text'}).status_code, 200)
        wr = self.request('POST', '/v1/displays/set_content', self.muse, {'display_id': 'stellar-xl3', 'values': {'bottom': '纯文字'}})
        self.assertEqual(wr.status_code, 200, wr.json)
        poll = self.request('POST', '/v1/gateway/poll', self.office, {'known_versions': {'stellar-xl3': 0}})
        self.assertEqual(poll.status_code, 200, poll.json)
        # M3 display (250x122) preview.png decodes cleanly.
        m3 = self.request('POST', '/v1/displays/set_content', self.muse, {
            'display_id': 'stellar-m3',
            'values': {'weather_condition': 'Sunny', 'temp_range': '16~23°C'},
        })
        self.assertEqual(m3.status_code, 200, m3.json)
        res = self.request('GET', '/v1/gateways/gw-office/displays/stellar-m3/preview.png', self.muse)
        self.assertEqual(res.status_code, 200)
        self.assertEqual(Image.open(BytesIO(res.data)).size, (250, 122))


if __name__ == '__main__':
    unittest.main()

"""Real SQLite and Flask checks for local and remote QWeather configuration."""
import unittest
from unittest.mock import patch
import test_production as production


class WeatherAdminTest(unittest.TestCase):
    request = production.ProductionTests.request
    restart = production.ProductionTests.restart

    def setUp(self):
        production.ProductionTests.setUp(self)
        self.path = '/v1/admin/qweather'
        self.sync = '/v1/gateway/qweather'
        self.report = dict(revision=0, mode='off', result='idle', ready=False, stale=False,
                           observed=0, display='', targets=['home-m3'], codes=[])
        self.config_key = dict(id='home-m3',mode='key',host='test.a.qweatherapi.com',
                               lat=2254,lon=11406,secret='SYNTHETIC_TEST_ONLY',revision=0)
        self.jwt = dict(mode='jwt',iss='Q123456789',sub='EXAMPLE002',kid='EXAMPLE001')

    def read_home(self):
        return next(d for d in self.request('GET', self.path, self.muse).json['gateways']
                    if d['gateway'] == 'gw-home')

    def test_gateway_feed_without_displays(self):
        path = self.path+'/gw-home'
        plan = dict(current=60,daily=360,alerts=30,start=1380,end=420,mode='pause',floor=180)
        info = dict(self.report, scope='gateway', schedule=plan, plan_revision=0, ticket=0,
                    manual='idle', manual_at=0, idle_hours=True)
        del info['targets'], info['display']
        def sync(**extra):
            return self.request('POST',self.sync,self.home,info | extra)
        self.assertEqual(sync().status_code,200)
        for extra in [dict(targets=[]), dict(display=''),dict(scope='other'),dict(secret='x')]:
            self.assertEqual(sync(**extra).status_code,400)
        key = self.config_key.copy()
        del key['id']
        self.assertEqual(self.request('PUT',path,self.muse,key).status_code,200)
        self.assertEqual(sync().json['settings'],dict({k:v for k,v in key.items() if k!='revision'},gateway='gw-home'))
        self.assertNotIn('secret',self.read_home()['config'])
        self.assertEqual(self.request('PUT',path,self.muse,dict(key,revision=1,secret='',id='stale')).status_code,200)
        self.assertNotIn('id',sync().json['settings'])
        self.assertEqual(sync().json['settings']['secret'],key['secret'])
        info.update(revision=2,mode='key',result='saved')
        self.assertIsNone(sync().json['settings'])
        self.assertEqual(self.request('POST',path+'/refresh',self.muse,{}).status_code,200)
        self.assertIn('refresh',sync().json)

    def test_schedule_and_refresh_without_cloud_key(self):
        path=self.path+'/gw-home/'
        plan=dict(current=60,daily=360,alerts=30,start=1380,end=420,mode='slow',floor=180)
        info=dict(mode='key',result='local',display='home-m3',schedule=plan,plan_revision=0,
                  ticket=0,manual='idle',manual_at=0,idle_hours=True)
        def save(**changes):
            return self.request('PUT',path+'schedule',self.muse,dict(plan_revision=0,schedule=plan|changes))
        def refresh():
            return self.request('POST',path+'refresh',self.muse,{})
        self.post()
        self.assertEqual(save().status_code,409)
        self.assertEqual(refresh().status_code,409)
        self.assertEqual(self.post(**info).status_code,200)
        self.assertEqual(self.request('POST',path+'refresh',self.home,{}).status_code,403)
        for bad in [dict(floor=True),dict(current=0),dict(daily=1441),dict(mode='test'),
                    dict(start=420),dict(end=1440),dict(secret='test')]:
            self.assertEqual(save(**bad).status_code,400)
        self.assertEqual(save(mode='pause').status_code,200)
        self.assertEqual(save().status_code,409)
        self.restart()
        self.assertTrue(self.read_home()['plan_pending'])
        message=self.post(**info).json
        self.assertIsNone(message['settings'])
        self.assertEqual(message['schedule']['mode'],'pause')
        self.assertEqual(message['revision'],0)
        info.update(plan_revision=1,schedule=message['schedule'])
        self.assertNotIn('schedule',self.post(**info).json)
        self.assertFalse(self.read_home()['plan_pending'])
        ticket=refresh().json['ticket']
        self.time+=1
        self.assertEqual(refresh().json['ticket'],ticket)
        self.assertTrue(self.read_home()['refresh_pending'])
        self.assertNotIn('refresh',self.request('POST',self.sync,self.office,self.report|{'targets':[]}).json)
        self.assertEqual(self.post(**info).json['refresh'],ticket)
        info.update(ticket=ticket,manual='success',manual_at=self.time)
        self.assertNotIn('refresh',self.post(**info).json)
        self.assertFalse(self.read_home()['refresh_pending'])
        self.assertEqual(self.read_home()['config'],{})
        self.assertGreater(refresh().json['ticket'],ticket)
        self.time+=301
        self.assertEqual(refresh().status_code,409)
        self.assertTrue(self.read_home()['refresh_expired'])
        self.assertNotIn('refresh',self.post(**info).json)

    def submit(self, **updates):
        return self.request('PUT', self.path+'/gw-home', self.muse, self.config_key | updates)

    def post(self, **updates):
        return self.request('POST', self.sync, self.home, self.report | updates)

    def test_scope_and_mask(self):
        self.assertEqual(self.client.get('/manage').status_code,200)
        self.assertEqual(self.request('GET',self.path,self.home).status_code,403)
        self.assertEqual(self.request('POST',self.sync,self.muse,self.report).status_code,403)
        self.assertEqual(self.request('PUT',self.path+'/gw-home',self.office,self.config_key).status_code,403)
        self.assertFalse(self.read_home()['supported'])
        self.assertEqual(self.submit().status_code,409)
        self.assertEqual(self.post(secret='private').status_code,400)
        self.assertEqual(self.post(targets=['stellar-m3']).status_code,403)
        self.assertEqual(self.post().status_code,200)
        self.assertEqual(self.submit(id='stellar-m3').status_code,400)
        with patch('production.AUDIT.info') as log:
            self.assertEqual(self.submit().status_code,200)
            self.assertNotIn('SYNTHETIC',str(log.call_args_list))
        self.assertNotIn('SYNTHETIC',str(self.read_home()))
        self.assertNotIn('secret',self.read_home()['config'])
        self.assertEqual(self.read_home()['config']['credential'],'••••••••')
        self.assertIsNone(self.request('POST',self.sync,self.office,self.report|{'targets':[]}).json['settings'])

    def test_restart_ack_local_and_blank(self):
        self.post()
        self.assertEqual(self.submit().status_code,200)
        self.assertEqual(self.submit().status_code,409)
        self.restart()
        self.assertTrue(self.read_home()['pending'])
        self.assertEqual(self.post().json['settings']['secret'],self.config_key['secret'])
        self.assertIsNone(self.post(revision=1,result='saved').json['settings'])
        self.assertFalse(self.read_home()['pending'])
        self.assertIsNone(self.post(revision=1,result='local').json['settings'])
        self.assertEqual(self.submit(revision=1,secret='',lat=-12).status_code,200)
        self.assertEqual(self.post(revision=1).json['settings']['secret'],self.config_key['secret'])
        self.assertEqual(self.post(revision=1).json['settings']['lat'],-12)
        self.assertEqual(self.submit(revision=2,mode='off').status_code,200)
        self.assertEqual(self.post(revision=2).json['settings'],{'gateway':'gw-home','mode':'off'})
        self.assertNotIn('credential',self.read_home()['config'])
        self.assertEqual(self.submit(revision=3,secret='').status_code,400)

    def test_jwt_rotation_and_bad_input(self):
        self.post()
        for bad in (dict(secret=''),dict(host='fake.qweatherapi.com.example'),dict(lat=True),
                    dict(lon=18001),dict(revision=True),dict(host='http://a.qweatherapi.com')):
            self.assertGreaterEqual(self.submit(**bad).status_code,400)
        self.submit()
        self.assertEqual(self.submit(revision=1,secret='',host='new.qweatherapi.com').status_code,400)
        self.assertEqual(self.submit(revision=1,secret='',**self.jwt).status_code,400)
        self.assertEqual(self.submit(revision=1,secret='ab'*32,**self.jwt).status_code,200)
        self.assertEqual(self.post().json['settings']['secret'],'ab'*32)
        self.assertNotIn('ab'*32,str(self.read_home()))
        self.assertEqual(self.submit(revision=2,secret='',**self.jwt).status_code,200)
        self.assertEqual(self.submit(revision=3,secret='').status_code,400)
        self.assertIsNone(self.post(revision=3,result='rejected').json['settings'])
        self.assertEqual(self.read_home()['status']['result'],'rejected')

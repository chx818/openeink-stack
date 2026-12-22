"""P2 field subscriptions, independent of display rendering and BLE."""
from unittest.mock import patch
import unittest
import test_production as production
from field_service import sha, advances, METRICS


class FieldTests(unittest.TestCase):
    setUp=production.ProductionTests.setUp
    restart=production.ProductionTests.restart
    request=production.ProductionTests.request

    def define(self,key,**extra):
        r=self.request('PUT','/v1/fields/'+key,self.muse,dict(purpose=key,max_chars=24,**extra))
        self.assertEqual(r.status_code,200,r.json)
        return r.json['field']

    def catalog(self):
        result=self.request('GET','/v1/fields',self.muse)
        self.assertEqual(result.status_code,200)
        return {f['field_id']:f for f in result.json['fields']}

    def write(self,values,caps=None):
        return self.request('PATCH','/v1/fields',self.muse,dict(values=values,capabilities=caps or {}))

    def slot(self,field,line=1,part=1,limit=96,size=16,value=''):
        return dict(field=field,line=line,part=part,limit=limit,size=size,max_chars=20,hash=sha(value))

    def sync(self,screen,slots,width=None,token=None):
        return self.request('POST','/v1/gateway/fields',token or (self.home if screen in ('home-m3','independent') else self.office),
            dict(display_id=screen,width=width or (400 if screen=='stellar-xl3' else 212),slots=slots))

    def test_capacity_dry_run(self):
        self.define('note',value='A')
        url='/v1/fields/note/capacity'
        def get():return self.request('GET',url,self.muse).json
        def fit(value):return self.request('POST',url,self.muse,dict(value=value))
        self.assertFalse(get()['subscribed'])
        self.assertEqual(get()['han_capacity'],24)
        self.sync('home-m3',[self.slot('note',limit=64,value='A')])
        self.sync('stellar-xl3',[self.slot('note',limit=192,value='A')])
        info=get()
        self.assertEqual((info['han_capacity'],info['effective_max_chars']),(4,8))
        self.assertEqual(sorted(s['han_capacity'] for s in info['slots']),[4,12])
        self.assertNotIn('value',info)
        self.assertTrue(fit('今天12点').json['fits'])
        bad=fit('今天下午好').json
        self.assertFalse(bad['fits'])
        self.assertEqual(bad['errors'][0]['overflow_px'],16)
        self.assertEqual(bad['errors'][0]['display_id'],'home-m3')
        self.assertEqual(fit(None).status_code,400)
        self.assertEqual(self.catalog()['note']['value'],'A')
        self.assertEqual(get()['version'],info['version'])
        self.assertEqual(self.request('GET',url,self.home).status_code,403)

    def test_same_name_rebind_does_not_inherit_confirmation(self):
        self.define('first',value='A')
        self.define('second',value='B')
        def send(token,slots):
            r=self.request('POST','/v1/gateway/fields',token,
                           dict(display_id='desk',width=250,slots=slots,field_only=True))
            self.assertEqual(r.status_code,200)
            return r.json['values']
        def surface(gateway):
            return self.request('GET',f'/v1/gateways/{gateway}/displays/desk/surface',self.muse).json
        for token in (self.home,self.office):
            self.assertEqual(send(token,[self.slot('first',value='A')]),{})
        self.assertEqual(send(self.home,[self.slot('second')]),{'second':'B'})
        self.restart()
        self.assertTrue(surface('gw-home')['pending'])
        self.assertIsNone(surface('gw-home')['confirmed_at'])
        self.assertFalse(surface('gw-office')['pending'])
        self.assertEqual(surface('gw-office')['confirmed_at'],self.time)
        self.assertEqual(self.write({'first':'C'}).json['queued'],1)
        self.assertEqual(send(self.home,[]),{})
        self.assertEqual(send(self.office,[self.slot('first',value='A')]),{'first':'C'})

    def test_expired_overlay_pending_before_next_gateway_poll(self):
        self.define('status',value='base')
        self.overlay({'status':'short'},ttl=10)
        self.sync('home-m3',[self.slot('status',value='short')])
        self.time+=10
        self.restart()
        url='/v1/gateways/gw-home/displays/home-m3/surface'
        self.assertTrue(self.request('GET',url,self.muse).json['pending'])
        self.assertTrue(self.request('GET','/v1/fields/manage',self.muse).json['targets'][0]['pending'])
        self.assertEqual(self.sync('home-m3',[self.slot('status',value='short')]).json['values'],{'status':'base'})
        self.sync('home-m3',[self.slot('status',value='base')])
        self.assertFalse(self.request('GET',url,self.muse).json['pending'])

    def test_optional_base_version_prevents_stale_batch(self):
        old=self.define('note',value='old')
        self.define('other',value='keep')
        def update(v,**extra):
            return self.request('PATCH','/v1/fields',self.muse,dict(
                values={'note':'mine','other':'edit'},if_versions={'note':v},**extra))
        self.assertEqual(update(True).status_code,400)
        self.assertEqual(update(1,ttl_seconds=5).status_code,400)
        self.write({'note':'new'})
        self.restart()
        stale=update(old['version'])
        self.assertEqual(stale.status_code,409)
        self.assertEqual(stale.json['versions'],{'note':2})
        self.assertEqual(self.catalog()['other']['value'],'keep')
        self.assertEqual(update(2).json['versions'],{'note':3,'other':2})

    def test_screen_field_planning_view_is_read_only(self):
        self.define('plan',value='天气')
        self.assertEqual(self.sync('home-m3',[self.slot('plan',line=2)]).status_code,200)
        r=self.request('GET','/v1/fields/screens',self.muse)
        self.assertEqual(r.status_code,200)
        row=next(x for x in r.json['screens'] if x['display_id']=='home-m3')
        self.assertEqual(row['fields'],['plan'])
        self.assertEqual(row['slots'][0]['limit'],96)
        self.assertNotIn('value',row['slots'][0])
        self.assertEqual(self.request('GET','/v1/fields/screens',self.home).status_code,403)

    def test_brief_and_single_display(self):
        self.define('task',value='M')
        self.sync('home-m3',[self.slot('task')])
        for path,key in [('/v1/gateway/status','displays'),('/v1/displays','displays'),('/v1/fields/screens','screens')]:
            r=self.request('GET',path+'?brief=true&site=home&gateway_id=gw-home',self.muse)
            self.assertEqual(r.json,{'ok':True,key:[dict(site='home',gateway_id='gw-home',display_id='home-m3')]})
            self.assertEqual(self.request('GET',path+'?brief=nope',self.muse).status_code,400)
        path='/v1/gateways/gw-home/displays/home-m3'
        r=self.request('GET',path,self.muse)
        self.assertEqual(r.json['fields'],['task'])
        self.assertTrue(r.json['pending'])
        self.assertIn('panel',r.json['display'])
        self.assertEqual(self.request('GET',path,self.home).status_code,403)
        other=path.replace('gw-home','gw-office')
        self.assertEqual(self.request('GET',other,self.muse).status_code,404)
        self.request('POST','/v1/gateway/fields',self.office,dict(field_only=True,display_id='home-m3',
                     width=212,slots=[self.slot('task',value='M')]))
        r=self.request('GET',other,self.muse).json
        self.assertTrue(r['display']['field_only'])
        self.assertNotIn('clock',r['display'])
        self.assertFalse(r['pending'])

    def test_screen_filters(self):
        self.define('task')
        for display in ('stellar-xl3','home-m3'):
            self.sync(display,[self.slot('task')])
        for path,key in [('/v1/gateway/status','displays'),('/v1/displays','displays'),('/v1/fields/screens','screens')]:
            for query in ('site=home','gateway_id=gw-home','site=home&gateway_id=gw-home'):
                r=self.request('GET',path+'?'+query,self.muse)
                self.assertEqual(r.status_code,200,r.json)
                self.assertTrue(r.json[key])
                for row in r.json[key]+r.json.get('gateways',[]):
                    self.assertEqual((row['gateway_id'],row['site']),('gw-home','home'))
            for query in ('site=home&gateway_id=gw-office','site=missing'):
                self.assertEqual(self.request('GET',path+'?'+query,self.muse).json[key],[])
            for query in ('site=','gateway_id=gw-home&gateway_id=gw-office','token=bad'):
                self.assertEqual(self.request('GET',path+'?'+query,self.muse).status_code,400)
        self.assertEqual(self.request('GET','/v1/fields?site=home',self.muse).status_code,400)

    def test_late_element_positions_preserve_subscription_limit(self):
        self.define('late',value='one')
        slots=[self.slot('late',line=n) for n in (64,65,128)]
        self.assertEqual(self.sync('stellar-xl3',slots).json['values'],{'late':'one'})
        self.assertEqual(self.write({'late':'two'}).json['queued'],1)
        self.assertEqual(self.sync('stellar-xl3',slots).json['values'],{'late':'two'})
        self.assertEqual(self.sync('stellar-xl3',[self.slot('late',line=129)]).status_code,400)
        self.assertEqual(self.sync('stellar-xl3',[self.slot('late',line=i+1) for i in range(65)]).status_code,400)
        self.assertEqual([x['line'] for x in self.catalog()['late']['slots']],[64,65,128])

    def test_A_to_D_coalesce_reconnect_rebind(self):
        for key in ['study_next','home_note','school_note','detail']:
            self.define(key,value='',group_id='study')
        a=[self.slot('study_next'),self.slot('school_note',2)]
        b=[self.slot('study_next',limit=80),self.slot('home_note',part=2)]
        c=[self.slot('study_next',limit=192,size=24),self.slot('detail',part=2,limit=160,size=24)]
        self.config['displays']['independent']=self.config['displays']['home-m3'].copy()
        self.restart()
        for device,slots in zip(['stellar-m3','home-m3','stellar-xl3','independent'],[a,b,c,[]]):
            self.assertEqual(self.sync(device,slots).status_code,200)
        f=self.catalog()['study_next']
        self.assertEqual(f['han_capacity'],5)
        self.assertEqual(f['effective_max_chars'],10)
        values={'study_next':'复习数学','home_note':'带伞'}
        with patch('PIL.Image.Image.save',side_effect=AssertionError('no image generation')):
            self.assertEqual(self.write(values,{'study_next':f['capability']}).json['queued'],3)
            self.assertEqual(self.write(values).json['queued'],0)
            self.assertEqual(self.write({'study_next':'最新'}).json['queued'],3)
        self.restart()
        self.assertEqual(self.catalog()['study_next']['capability'],f['capability'])
        self.assertEqual(self.sync('home-m3',b).json['values'],dict(study_next='最新',home_note='带伞'))
        self.assertEqual(self.sync('stellar-xl3',c).json['values'],dict(study_next='最新'))
        self.assertEqual(self.sync('home-m3',[self.slot('home_note',value='带伞')]).json['values'],{})
        self.assertEqual(self.write({'study_next':'别复活'},{'study_next':f['capability']}).status_code,409)
        self.assertEqual(self.write({'study_next':'改绑后'}).json['queued'],2)
        self.assertEqual(self.sync('home-m3',[self.slot('home_note',value='带伞')]).json['values'],{})
        status=self.request('GET','/v1/fields/manage',self.muse).json
        self.assertEqual(len(status['targets']),3)
        self.assertEqual(sum(t['pending'] for t in status['targets']),2)
        self.assertEqual(self.request('GET','/v1/gateways/gw-home/displays/independent/surface',self.muse).json['slots'],[])
        self.assertEqual(self.sync('home-m3',[]).json['values'],{})
        self.assertEqual(self.catalog()['home_note']['slots'],[])

    def test_all_errors_atomic_and_scope(self):
        for key in ('a','b','ok'):
            self.define(key,value='旧')
        a=self.slot('a',limit=32)
        b=self.slot('b',part=2,limit=42)
        self.assertEqual(self.sync('home-m3',[a,b],250).status_code,200)
        r=self.write({'a':'超出一','b':'123456','ok':'新'})
        self.assertEqual(r.status_code,422)
        self.assertEqual({e['field_id']:e['overflow_px'] for e in r.json['errors']},{'a':16,'b':6})
        self.assertEqual(self.catalog()['ok']['value'],'旧')
        self.assertEqual(self.write({'a':'🧩'}).status_code,422)
        self.assertEqual(self.write({'a':'','b':'12字'}).status_code,200)
        self.assertEqual(self.sync('home-m3',[a,b],250,token=self.office).status_code,403)
        self.assertEqual(self.sync('home-m3',[a,a]).status_code,400)
        self.assertEqual(self.sync('home-m3',[a|dict(limit=180),b]).status_code,400)
        self.assertEqual(self.sync('home-m3',[self.slot('ok',limit=15)]).status_code,422)
        self.assertEqual(self.sync('home-m3',[self.slot('missing')]).status_code,404)
        self.assertEqual(self.request('GET','/v1/fields',self.home).status_code,403)
        cap=self.catalog()['a']['capability']
        self.assertEqual(self.define('a',group_id='new_group')['capability'],cap)
        self.define('a',writable=False)
        self.assertNotIn('a',self.catalog())
        self.assertEqual(self.write({'a':'1','ok':'变'}).status_code,403)
        self.assertEqual(self.catalog()['ok']['value'],'旧')

    def test_gateway_directory_and_field_only(self):
        def call(op,**extra):
            return self.request('POST','/v1/gateway/field-admin',self.home,dict(op=op,**extra))
        self.assertEqual(call('list').status_code,403)
        self.config['gateways']['gw-home']['field_admin']=True
        self.restart()
        self.assertEqual(self.request('POST','/v1/gateway/field-admin',self.office,dict(op='list')).status_code,403)
        for i in range(5):
            self.assertEqual(call('create',field_id='lesson'+str(i),purpose='课表',max_chars=8,value='物理').status_code,200)
        self.assertEqual(call('create',field_id='lesson0',purpose='冲突',max_chars=5).status_code,409)
        page=call('list').json
        self.assertEqual(page['next'],4)
        self.assertEqual(len(call('list',offset=4).json['fields']),1)
        self.assertEqual(self.catalog()['lesson0']['purpose'],'课表')
        def bind(slots):
            return self.request('POST','/v1/gateway/fields',self.home,
                dict(field_only=True,display_id='standalone',width=212,slots=slots))
        self.assertEqual(bind([self.slot('lesson0',limit=32)]).json['values'],{'lesson0':'物理'})
        self.assertEqual(self.sync('standalone',[],token=self.home).status_code,404)
        self.assertEqual(call('update',field_id='lesson0',value='新课',capability=page['fields'][0]['capability']).status_code,409)
        cap=call('list').json['fields'][0]['capability']
        self.assertEqual(call('update',field_id='lesson0',value='新课程',capability=cap).status_code,422)
        self.assertEqual(call('update',field_id='lesson0',value='英语',capability=cap).json['queued'],1)
        self.assertEqual(self.catalog()['lesson0']['value'],'英语')
        # field_only target is readable via /surface and accepts line index up to 128.
        self.assertEqual(self.request('GET','/v1/gateways/gw-home/displays/standalone/surface',self.muse).status_code,200)
        self.assertEqual(bind([self.slot('lesson0',line=128,limit=32)]).status_code,200)
        # create_many returns 422 with errors[] on length overflow; purpose rejects read-only fields.
        bad_create=call('create_many',fields=[dict(field_id='too_long',purpose='测试',max_chars=2,value='超长文本')])
        self.assertEqual(bad_create.status_code,422)
        self.assertTrue(bad_create.json['errors'])
        self.define('ro_field',value='只读',writable=False)
        ro_cap=next(f['capability'] for f in call('list',offset=4).json['fields'] if f['field_id']=='ro_field')
        self.assertEqual(call('purpose',field_id='ro_field',capability=ro_cap,purpose='改写').status_code,403)
        self.assertEqual(bind([]).status_code,200)

    def test_inline_batch_and_purpose(self):
        self.config['gateways']['gw-home']['field_admin']=True
        self.restart()
        def post(**body):
            return self.request('POST','/v1/gateway/field-admin',self.home,body)
        a=dict(field_id='course',purpose='今日科目',max_chars=5,value='数学')
        b=a | dict(field_id='room')
        self.assertEqual(post(op='create_many',fields=[a,a]).status_code,409)
        self.assertEqual(self.catalog(),{})
        self.assertEqual(post(op='create_many',fields=[a]).status_code,200)
        self.assertEqual(post(op='create_many',fields=[b,a]).json['conflicts'],['course'])
        self.assertNotIn('room',self.catalog())
        cap=self.catalog()['course']['capability']
        self.assertEqual(post(op='purpose',field_id='course',capability=cap,purpose='第一节课').status_code,200)
        detail=self.request('GET','/v1/fields/course',self.muse).json['field']
        self.assertEqual(detail,self.catalog()['course'])
        self.assertEqual(detail['purpose'],'第一节课')
        self.assertEqual(detail['value'],'数学')
        self.assertEqual(self.request('GET','/v1/fields/room',self.muse).status_code,404)
        self.assertEqual(self.request('GET','/v1/fields/course',self.office).status_code,403)

    def test_exact_advances(self):
        self.assertEqual(advances('上课13:30',12),(54,''))
        self.assertEqual(advances('19:30复习数学',16),(104,''))
        self.assertEqual(advances('中文A',24),(60,''))
        self.assertEqual(advances('中文A',48),(120,''))
        self.assertEqual(len(METRICS),131072)

    def test_metrics_match_both_gateway_fonts(self):
        import sys
        from pathlib import Path
        import zlib
        sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'gateway'))
        try:
            from make_field_metrics import metrics
            self.assertEqual(METRICS,zlib.decompress(metrics()))
        finally:
            sys.path.pop(0)

    def test_nfc_control_chars_and_purpose_normalization(self):
        self.assertEqual(advances('e\u0301',16),(8,''))
        r=self.request('PUT','/v1/fields/accent',self.muse,dict(purpose='  e\u0301备注  ',max_chars=24,value='e\u0301'))
        self.assertEqual(r.status_code,200,r.json)
        f=r.json['field']
        self.assertEqual(f['purpose'],'\u00e9备注')
        self.assertEqual(f['value'],'\u00e9')
        self.assertEqual(self.write({'accent':'e\u0301'}).json['changed'],[])
        self.assertEqual(self.request('PUT','/v1/fields/bad_p',self.muse,dict(purpose='a\u2028b',max_chars=8)).status_code,400)
        for bad in ('a\nb','a\rb','a\tb','a\u2028b','a\u2029b','a\x85b',123):
            self.assertEqual(self.write({'accent':bad}).status_code,422,repr(bad))
        self.assertEqual(self.write({'accent':'ok'},{'accent':123}).status_code,409)
        self.assertEqual(self.catalog()['accent']['value'],'\u00e9')

    def test_confirmed_timestamp_preserved_and_safe_delete(self):
        self.define('note',value='初始')
        self.assertEqual(self.sync('home-m3',[self.slot('note',value='初始')]).status_code,200)
        first=self.request('GET','/v1/gateways/gw-home/displays/home-m3/surface',self.muse).json
        self.assertFalse(first['pending'])
        self.assertIsInstance(first['confirmed_at'],int)
        self.assertEqual(self.write({'note':'变更'}).json['queued'],1)
        self.assertEqual(self.sync('home-m3',[self.slot('note',value='初始')]).json['values'],{'note':'变更'})
        pending=self.request('GET','/v1/gateways/gw-home/displays/home-m3/surface',self.muse).json
        self.assertTrue(pending['pending'])
        self.assertEqual(pending['confirmed_at'],first['confirmed_at'])
        self.assertEqual(self.request('DELETE','/v1/fields/note',self.home).status_code,403)
        self.assertEqual(self.request('DELETE','/v1/fields/missing',self.muse).status_code,404)
        blocked=self.request('DELETE','/v1/fields/note',self.muse)
        self.assertEqual(blocked.status_code,409)
        self.assertEqual(blocked.json['subscriptions'],1)
        self.assertIn('note',self.catalog())
        self.assertEqual(self.sync('home-m3',[]).status_code,200)
        self.assertEqual(self.request('DELETE','/v1/fields/note',self.muse).status_code,200)
        self.assertEqual(self.request('GET','/v1/fields/note',self.muse).status_code,404)

    def overlay(self,values,ttl=90):
        return self.request('PATCH','/v1/fields',self.muse,dict(values=values,ttl_seconds=ttl))

    def test_overlay_reconnect_latest_base_and_expiry(self):
        self.define('news',value='底稿')
        for display in ('home-m3','stellar-xl3'):
            self.sync(display,[self.slot('news',value='底稿')])
        old=self.catalog()['news']
        r=self.overlay({'news':'临时'})
        self.assertEqual(r.json['queued'],2)
        self.assertEqual(r.json['expires_at'],self.time+90)
        self.assertEqual(self.overlay({'news':'临时'}).json['changed'],[])
        self.assertEqual(self.sync('home-m3',[self.slot('news')]).json['values'],{'news':'临时'})
        self.assertEqual(self.write({'news':'最新'}).json['queued'],0)
        self.restart()
        f=self.catalog()['news']
        self.assertEqual(f['value'],'最新')
        self.assertEqual(f['version'],old['version']+1)
        self.assertEqual(f['capability'],old['capability'])
        self.assertEqual(f['overlay']['value'],'临时')
        self.time+=89
        self.assertEqual(self.sync('home-m3',[self.slot('news',value='临时')]).json['values'],{})
        self.time+=1
        self.assertNotIn('overlay',self.catalog()['news'])
        for display in ('home-m3','stellar-xl3'):
            self.assertEqual(self.sync(display,[self.slot('news',value='临时')]).json['values'],{'news':'最新'})
            self.assertEqual(self.sync(display,[self.slot('news',value='最新')]).json['values'],{})

    def test_overlay_limits_permissions_and_removal(self):
        self.define('news',value='ok')
        self.define('other',value='ok')
        self.sync('home-m3',[self.slot('news',limit=32)])
        for ttl in (None,True,0,1.2,604801):
            self.assertEqual(self.overlay({'news':'X'},ttl).status_code,400)
        self.assertEqual(self.overlay({'news':'字太多','other':'new'}).status_code,422)
        self.assertNotIn('overlay',self.catalog()['other'])
        self.assertEqual(self.overlay({'news':'通知'}).json['queued'],1)
        self.assertEqual(self.sync('stellar-xl3',[self.slot('news',limit=16)]).status_code,422)
        self.assertEqual(self.write({'news':'字太多'}).status_code,422)
        self.assertEqual(self.request('PUT','/v1/fields/news',self.muse,dict(purpose='n',max_chars=1)).status_code,422)
        url='/v1/fields/news/overlay'
        self.assertEqual(self.request('DELETE',url,self.home).status_code,403)
        self.assertEqual(self.request('DELETE',url,self.muse).json['queued'],1)
        self.assertFalse(self.request('DELETE',url,self.muse).json['cleared'])
        self.assertNotIn('overlay',self.catalog()['news'])
        self.overlay({'other':'hidden'})
        self.request('DELETE','/v1/fields/other',self.muse)
        self.assertNotIn('overlay',self.define('other',value='new'))

    def test_overlay_cannot_hide_unfit_base_on_new_binding(self):
        self.define('msg',value='较长底稿')
        self.overlay({'msg':'短'})
        self.assertEqual(self.sync('home-m3',[self.slot('msg',limit=16)]).status_code,422)
        self.assertFalse(self.catalog()['msg']['slots'])

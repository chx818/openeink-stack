"""P4 client grants, independent of the two simulated gateway tokens."""
import hashlib
import json
import secrets
import unittest
import test_fields as fields


def digest(token):
    return hashlib.sha256(token.encode()).hexdigest()


class ClientTests(unittest.TestCase):
    setUp=fields.FieldTests.setUp
    restart=fields.FieldTests.restart
    request=fields.FieldTests.request
    define=fields.FieldTests.define
    sync=fields.FieldTests.sync
    slot=fields.FieldTests.slot

    def grant(self,*tokens,read=(),write=(),preview=()):
        state=json.loads(self.auth.read_text())
        state['clients']={'desk':dict(hashes=list(map(digest,tokens)),read=read,write=write,preview=preview)}
        tmp=self.auth.with_suffix('.next')
        tmp.write_text(json.dumps(state))
        tmp.replace(self.auth)

    def test_scope_and_shared_field_atomicity(self):
        token=secrets.token_urlsafe(32)
        for key in ('public','readonly','private'):
            self.define(key,value='A')
        self.sync('home-m3',[self.slot('public'),self.slot('private',line=2)])
        self.sync('stellar-xl3',[self.slot('private')])
        self.grant(token,read=['readonly'],write=['public'])
        def call(method,suffix='',body=None):
            return self.request(method,'/v1/fields'+suffix,token,body)
        self.assertEqual([f['field_id'] for f in call('GET').json['fields']],['public'])
        self.assertFalse(call('GET','/readonly').json['field']['writable'])
        self.assertEqual(call('GET','/private').status_code,403)
        self.assertEqual(call('GET','/private/capacity').status_code,403)
        self.assertFalse(call('GET','/readonly/capacity').json['writable'])
        self.assertTrue(call('POST','/public/capacity',{'value':'A'}).json['fits'])
        screens=call('GET','/screens').json['screens']
        self.assertEqual(len(screens),1)
        self.assertEqual(screens[0]['fields'],['public'])
        surface='/v1/gateways/gw-home/displays/home-m3/surface'
        self.assertEqual([s['field'] for s in self.request('GET',surface,token).json['slots']],['public'])
        for op,path in [('GET','/manage'),('PUT','/public'),('DELETE','/public'),('DELETE','/readonly/overlay')]:
            self.assertEqual(call(op,path,{}).status_code,403)
        for key in ('readonly','private','unknown'):
            r=call('PATCH',body={'values':{'public':'B',key:'C'}})
            self.assertEqual(r.status_code,403)
            self.assertEqual(call('GET','/public').json['field']['value'],'A')
        self.assertEqual(call('PATCH',body={'values':{'public':'B'}}).json['queued'],1)
        self.assertEqual(call('PATCH',body={'values':{'public':'C'},'ttl_seconds':50}).status_code,200)
        self.assertTrue(call('DELETE','/public/overlay').json['cleared'])
        self.assertEqual(self.request('GET','/v1/gateway/status',token).status_code,403)
        self.assertEqual(self.request('GET',surface.replace('surface','preview.png'),token).status_code,403)
        self.define('public',writable=False)
        self.assertEqual(call('PATCH',body={'values':{'public':'C'}}).status_code,403)

    def test_preview_only_exact_target(self):
        token=secrets.token_urlsafe(32)
        self.grant(token,preview=['gw-office/stellar-xl3'])
        path='/v1/gateways/gw-office/displays/stellar-xl3/preview.png'
        self.assertEqual(self.request('PUT','/v1/displays/stellar-xl3/template',self.muse,
                                      {'template_id':'home_minimal'}).status_code,200)
        r=self.request('GET',path,token)
        self.assertEqual(r.status_code,200)
        self.assertEqual(r.mimetype,'image/png')
        for other in ('stellar-m3','home-m3'):
            self.assertEqual(self.request('GET',path.replace('stellar-xl3',other),token).status_code,403)
        self.assertEqual(self.request('GET',path.replace('gw-office','gw-home'),token).status_code,403)
        self.assertEqual(self.request('GET',path.replace('preview.png','vps-frame.png'),token).status_code,403)
        self.assertEqual(self.request('POST',path[:-4],token,{}).status_code,403)
        self.assertEqual(self.request('GET','/v1/fields/screens',token).json['screens'],[])

    def test_live_rotation_revocation_and_invalid_config(self):
        old,new=[secrets.token_urlsafe(32) for _ in range(2)]
        def status(token):
            return self.request('GET','/v1/fields',token).status_code
        self.grant(old,write=['note'])
        self.assertEqual(status(old),200)
        self.grant(new,old,write=['note'])
        self.assertEqual((status(old),status(new)),(200,200))
        self.grant(new,write=['note'])
        self.assertEqual((status(old),status(new)),(401,200))
        self.grant(read=['note'])
        self.assertEqual((status(new),status(self.muse)),(401,200))
        self.grant(self.muse,write=['note'])
        self.assertEqual(status(self.muse),503)
        self.grant(new,preview=['unknown/screen'])
        self.assertEqual(status(new),503)
        self.grant(new,read=['note'])
        self.assertEqual(status(new),200)

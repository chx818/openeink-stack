import hashlib
import json
import unittest
import test_production as production


class SharedTests(unittest.TestCase):
    setUp=production.ProductionTests.setUp
    request=production.ProductionTests.request
    restart=production.ProductionTests.restart

    def send(self,token,op,**kw):
        return self.request('POST','/v1/gateway/shared-layouts',token,dict(op=op,width=250,**kw))

    def test_exchange(self):
        self.assertEqual(self.send(self.home,'list').status_code,403)
        self.assertEqual(self.send(self.muse,'list').status_code,403)
        for gw in self.config['gateways'].values():
            gw['share_layouts']=True
        self.restart()
        self.assertEqual(self.send(self.office,'list').json['items'],[])
        cfg=dict(width=250,rows=[0,1,2,[dict(text='private sample',field='eink_clock_note',gap=0,limit=232,max_chars=12)],None])
        data=dict(config=cfg,id='clock',base=0)
        a=self.send(self.home,'publish',**data)
        self.assertEqual(a.status_code,200,a.json)
        self.assertEqual(self.send(self.home,'publish',**data).json,a.json)
        self.assertEqual(self.send(self.office,'list').json['items'][0]['sha256'],a.json['sha256'])
        get=lambda n:self.send(self.office,'get',id='clock',revision=n)
        r=get(1).json
        self.assertNotIn('private sample',r['source'])
        self.assertEqual(hashlib.sha256(r['source'].encode()).hexdigest(),a.json['sha256'])
        cfg['rows'][4]=[dict(text='fixed',gap=0,limit=0)]
        data['base']=1
        self.assertEqual(self.send(self.office,'publish',**data).json['revision'],2)
        cfg['rows'][4][0]['text']='local edit'
        self.assertEqual(self.send(self.home,'publish',**data).status_code,409)
        self.restart()
        self.assertEqual(get(1).json,r)
        self.assertIn('fixed',get(2).json['source'])
        self.assertEqual(self.request('GET','/v1/fields/manage',self.muse).json['targets'],[])
        self.assertEqual(self.send(self.home,'publish',id='bad',base=0,config=dict(cfg,token='x')).status_code,400)
        for i in range(20):
            self.assertEqual(self.send(self.home,'publish',id='k'+str(i),base=0,config=cfg).status_code,200)
        page=self.send(self.office,'list').json
        self.assertEqual(len(page['items']),20)
        self.assertEqual(len(self.send(self.office,'list',before=page['before']).json['items']),2)

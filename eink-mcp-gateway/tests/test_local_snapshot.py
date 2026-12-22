"""Local canvas shares use disposable credentials, a temporary DB and no BLE."""
import json
import sqlite3
import unittest
import zlib
from contextlib import closing
from io import BytesIO

from PIL import Image
import test_production as production


class LocalSnapshotTests(unittest.TestCase):
    setUp = production.ProductionTests.setUp
    restart = production.ProductionTests.restart
    request = production.ProductionTests.request
    name = 'home-m3'

    def beat(self, meta=None, *, enabled=True, renderer='local'):
        row = dict(last_error='', renderer=renderer)
        if enabled:
            row['snapshot'] = meta
        return self.request('POST','/v1/gateway/heartbeat',self.home,dict(
            uptime_s=5,heap_free=100000,psram_free=8000000,failed_polls=0,reset_reason='ok',
            night_mode='off',wifi_rssi=-45,displays={self.name:row}))

    def upload(self, raw, token=None):
        return self.client.post('/v1/gateway/displays/'+self.name+'/snapshot',data=raw,
            content_type='application/octet-stream',
            headers={'Authorization':'Bearer '+(token or self.home)})

    def view(self, path='preview.png', token=None):
        return self.request('GET','/v1/gateways/gw-home/displays/'+self.name+'/'+path,token or self.muse)

    def data(self, w=212, generation=3, blank=False):
        h={212:104,250:122,400:300}[w]
        if w==400:
            image=bytearray([255])*30000
            if not blank:
                image[0]=127
                image[-1]=254
        else:
            stride=(h+7)//8
            image=bytearray(5664 if w==212 else 8144)
            if not blank:
                image[0]=128
                image[w*stride+(w-1)*stride+(h-1)//8]=128>>((h-1)%8)
        return dict(width=w,generation=generation,confirmed_at=self.time,crc32=zlib.crc32(image)),bytes(image)

    def test_geometry_dedup_and_clear(self):
        for width,height in [(212,104),(250,122),(400,300)]:
            self.name='home-m3' if width!=400 else 'local-xl3'
            if width==400:
                self.request('POST','/v1/gateway/displays',self.home,dict(display_id=self.name,kind='xl3'))
            meta,raw=self.data(width)
            self.assertEqual(self.beat(meta).json['need_snapshots'],[self.name])
            self.assertEqual(self.upload(raw).status_code,200)
            self.assertEqual(self.view().headers['X-Preview-Source'],'gateway_snapshot')
            self.assertEqual(self.beat(meta).json['need_snapshots'],[])
            self.restart()
            result=self.view()
            self.assertEqual(result.status_code,200)
            self.assertEqual(result.headers['X-Preview-Source'],'gateway_snapshot')
            self.assertEqual(int(result.headers['X-Canvas-CRC32']),meta['crc32'])
            self.assertEqual(int(result.headers['X-Confirmed-At']),self.time)
            img=Image.open(BytesIO(result.data))
            self.assertEqual(img.size,(width,height))
            self.assertEqual(img.getpixel((0,0)),(0,0,0))
            self.assertEqual(img.getpixel((width-1,height-1)),(200,0,0))
            self.assertEqual(img.getpixel((0,1)),(255,255,255))
            self.assertEqual(self.view('vps-frame.png').status_code,409)
            self.time+=120
            stale=self.view()
            self.assertEqual(stale.data,result.data)
            self.assertEqual(stale.headers['X-Gateway-Online'],'false')
            self.beat(enabled=False)
            self.assertEqual(self.view().status_code,409)
            with closing(sqlite3.connect(self.db)) as db:
                self.assertEqual(db.execute('SELECT count(*) FROM local_snapshot').fetchone()[0],0)

    def test_live_simulation_does_not_advance_confirmation(self):
        for kind in ('classic','widgets'):
            for w in (212,250):
                meta,base=self.data(w,blank=True)
                if kind=='classic':
                    raw=bytes(1264 if w==212 else 1728)
                else:
                    raw=bytearray(base)
                    raw[-144:-136]=bytes([1,0,0,2,0,0,0,0])
                    raw=bytes(raw)
                meta.update(kind=kind,sampled_at=self.time,temperature_c=-7,
                            local_seconds=852076799,crc32=zlib.crc32(raw))
                self.assertEqual(self.beat(meta).json['need_snapshots'],[self.name])
                self.assertEqual(self.upload(raw).status_code,200)
                first=self.view()
                self.assertEqual(first.headers['X-Preview-Source'],'gateway_simulation')
                self.assertEqual(first.headers['X-In-Sync'],'unknown')
                self.assertEqual(first.headers['X-Simulated-Local-Time'],'2026-12-31T23:59')
                self.time+=1
                after=self.view()
                self.assertEqual(after.headers['X-Simulated-Local-Time'],'2027-01-01T00:00')
                self.assertNotEqual(first.data,after.data)
                self.assertEqual(first.headers['X-Confirmed-At'],after.headers['X-Confirmed-At'])
                self.assertEqual(first.headers['X-Sampled-At'],after.headers['X-Sampled-At'])
                self.assertEqual(self.beat(dict(meta,temperature_c=1)).json['need_snapshots'],[])
                self.assertEqual(self.beat(enabled=False).status_code,200)
                self.assertEqual(self.view().status_code,409)

    def test_offline_only_latest_accepted_with_cross_screen_isolation(self):
        original,raw=self.data()
        self.beat(original)
        self.upload(raw)
        self.time+=180
        self.assertEqual(self.view().headers['X-Gateway-Online'],'false')
        self.assertEqual(self.upload(raw).status_code,409)
        self.restart()
        latest,final=self.data(generation=6,blank=True)
        self.beat(latest)
        self.assertEqual(self.upload(raw).status_code,409)
        self.assertEqual(self.upload(final).status_code,200)
        self.assertEqual(self.view().headers['X-Canvas-Generation'],'6')
        self.assertEqual(self.beat(enabled=False,renderer='protected').status_code,200)
        self.assertEqual(self.view().status_code,409)

    def test_simulation_rejects_incomplete_metadata_and_bad_widgets(self):
        meta,raw=self.data(blank=True)
        meta.update(kind='widgets',sampled_at=self.time,local_seconds=70,temperature_c=None)
        for key,v in [('local_seconds',-1),('local_seconds',True),('temperature_c',100),
                      ('sampled_at',self.time+500),('kind','other'),('width',400)]:
            self.assertEqual(self.beat(dict(meta,**{key:v})).status_code,400)
        for rec in [(1,0,0,0,0,0,0,0),(9,0,0,1,0,20,33,0),(11,0,0,1,1,55,4,0),
                    (0,0,0,1,0,0,0,0),(12,0,0,1,0,0,0,0),(10,0,0,1,0,255,255,0)]:
            image=bytearray(raw)
            image[-144:-136]=bytes(rec)
            self.assertEqual(self.beat(dict(meta,crc32=zlib.crc32(image))).status_code,200)
            self.assertEqual(self.upload(bytes(image)).status_code,400)
        self.assertEqual(self.view().status_code,409)

    def test_sixteen_displays_no_cross_write(self):
        members={}
        frames={}
        self.config['displays']={name:info for name,info in self.config['displays'].items()
                                 if info['gateway_id']!='gw-home'}
        self.restart()
        for i in range(16):
            name=f'test-{i}'
            w=(212,250,400)[i%3]
            registered=self.request('POST','/v1/gateway/displays',self.home,
                                    dict(display_id=name,kind='xl3' if w==400 else 'm3'))
            self.assertEqual(registered.status_code,200)
            meta,empty=self.data(w,blank=True)
            raw=bytearray(empty)
            raw[i]^=128
            meta['crc32']=zlib.crc32(raw)
            frames[name]=bytes(raw)
            members[name]=dict(last_error='',renderer='local',snapshot=meta)
        def sync():
            reply=self.request('POST','/v1/gateway/heartbeat',self.home,dict(
                uptime_s=3,heap_free=100000,psram_free=8000000,failed_polls=0,
                reset_reason='ok',night_mode='off',wifi_rssi=-45,displays=members))
            self.assertEqual(reply.status_code,200)
            return set(reply.json['need_snapshots'])
        self.assertEqual(sync(),set(members))
        for name in reversed(frames):
            self.name=name
            self.assertEqual(self.upload(frames[name]).status_code,200)
        self.restart()
        self.assertEqual(sync(),set())
        for name,row in members.items():
            self.name=name
            r=self.view()
            self.assertEqual(int(r.headers['X-Canvas-CRC32']),row['snapshot']['crc32'])
            self.assertEqual(Image.open(BytesIO(r.data)).size[0],row['snapshot']['width'])
        members['test-3']['snapshot']['generation']+=1
        self.assertEqual(sync(),{'test-3'})
        self.name='test-3'
        self.assertEqual(self.upload(frames['test-0']).status_code,409)
        self.assertEqual(self.upload(frames[self.name]).status_code,200)
        self.assertEqual(sync(),set())

    def test_only_current_opted_in_confirmed_bytes(self):
        meta,raw=self.data()
        self.assertEqual(self.upload(raw).status_code,409)
        self.assertEqual(self.beat(meta,renderer='vps').status_code,400)
        for bad in [dict(meta,width=300),dict(meta,generation=-1),dict(meta,confirmed_at=self.time+999),
                    dict(meta,crc32=True),dict(meta,extra=0)]:
            self.assertEqual(self.beat(bad).status_code,400)
        self.beat(meta)
        self.assertEqual(self.upload(raw,self.office).status_code,403)
        self.assertEqual(self.upload(raw,self.muse).status_code,403)
        self.assertEqual(self.view(token=self.home).status_code,403)
        self.assertEqual(self.upload(raw[:-1]).status_code,400)
        self.assertEqual(self.upload(bytes(len(raw))).status_code,409)
        self.assertEqual(self.upload(raw).status_code,200)
        self.beat(None)
        self.assertEqual(self.view().status_code,409)
        self.assertEqual(self.upload(raw).status_code,409)
        self.assertEqual(self.beat(meta).json['need_snapshots'],[])
        new,other=self.data(generation=4,blank=True)
        self.beat(new)
        self.assertEqual(self.view().status_code,409)
        self.assertEqual(self.upload(raw).status_code,409)
        self.assertEqual(self.upload(other).status_code,200)
        self.assertEqual(Image.open(BytesIO(self.view().data)).getpixel((0,0)),(255,255,255))
        widgets=bytearray(raw)
        widgets[5520]=8
        self.beat(dict(meta,crc32=zlib.crc32(widgets)))
        self.assertEqual(self.upload(bytes(widgets)).status_code,400)
        self.beat(enabled=False)
        self.assertEqual(self.upload(raw).status_code,409)

"""Use real C++ fonts, row mapping and plane serializer without BLE hardware."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zlib
from browser_m3_lines import board_pixels,blob
from test_m3_lines import BASE,part,GATEWAY

CPP=r'''
#include <cstdio>
#include "field_layout.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(){
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    JsonDocument doc;
    char line[16384]{};
    if(!fgets(line,sizeof line,stdin)||deserializeJson(doc,line))return 2;
    if(doc["role"]==true){
        printf("%d",int(screen::timeUse(doc.as<JsonObjectConst>())));
        return 0;
    }
    if(doc["layout"].is<JsonObject>()){
        auto layout=doc["layout"].as<JsonObject>();
        JsonDocument report;
        bool changed=false,failed=false;
        if(!fields::fits(layout) || !fields::describe(layout,report["slots"].to<JsonArray>(),
            [](const uint8_t *data,size_t n,char out[17]){
                snprintf(out,17,"%016x",n?unsigned(data[0]):0u);
            }))return 0;
        auto values=doc["values"].as<JsonObjectConst>();
        if(!fields::fill(layout,values,[&](const char*){return doc["ready"]==true;},
            [&](const char *key){return std::string(values[key]|"");},changed,failed))return 0;
        report["changed"]=changed;
        report["failed"]=failed;
        report["layout"]=layout;
        std::string out;
        serializeJson(report,out);
        fwrite(out.data(),1,out.size(),stdout);
        return 0;
    }
    auto cfg=doc.as<JsonObjectConst>();
    uint8_t pixels[30000];
    if(!cfg["elements"].isNull()){
        unsigned w=cfg["width"];
        if(screen::frame(cfg,pixels,w))fwrite(pixels,1,w==400?30000:w==212?5664:8144,stdout);
        return 0;
    }
    int8_t sources[5];
    const auto &c=cfg["width"]==250?screen::high:screen::low;
    if(!screen::clock(c,cfg,c.initial,pixels,sources))return 0;
    uint8_t weather[510]{};
    for(int i=0;i<3;i++)memset(weather+c.offset(i),0x10+i,c.offset(i+1)-c.offset(i));
    screen::weather(c,sources,weather,pixels);
    fwrite(pixels,1,c.bytes,stdout);
}
'''

class LayoutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory()
        folder=Path(cls.temp.name)
        (folder/'screen.cpp').write_text(CPP,encoding='utf8')
        cls.exe=folder/'screen.exe'
        subprocess.run([shutil.which('g++'),'-std=c++17','-Wall','-Wextra','-Werror',
            '-I',GATEWAY/'include','-I',GATEWAY/'.pio/libdeps/esp32s3_home/ArduinoJson/src',
            folder/'screen.cpp','-o',cls.exe],check=True)
    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()
    def draw(self,width,**kwargs):
        return subprocess.run([self.exe],input=json.dumps(dict(width=width,**kwargs),ensure_ascii=False).encode(),
                              check=True,stdout=subprocess.PIPE).stdout
    def test_time_use(self):
        for width in (212,250):
            fixed=[dict(parts=[dict(text="12:34",field="weather.nowcast")])]
            def check(expected,*ops):
                items=fixed+[dict(widget=[op,0,0,1,0,0,0,0]) for op in ops]
                self.assertEqual(self.draw(width,role=True,elements=items),str(expected).encode())
            check(0)
            check(0,8)
            for op in (4,5,6,7,9,10):check(1,8,op)
            for op in (1,2,3,11):check(2,9,op,8,7)

    def test_three_sources_can_move_or_disappear(self):
        high=blob('panel_assets.h','Initial250')
        self.assertEqual(zlib.crc32(high),0x3f6a0acd)
        for w,base,side,sw,bw in [(212,BASE,120,8,25),(250,high,170,10,29)]:
            self.assertEqual(self.draw(w,rows=[None]*5),base)
            img=self.draw(w,rows=[[part('上课'),part('A',2)],0,[],2,1])
            self.assertEqual(len(img),len(base))
            self.assertTrue(any(img[:side]))
            self.assertEqual(img[side:2*side],bytes([16])*side)
            self.assertFalse(any(img[side*2:side*3]))
            for j,src in enumerate((18,17)):
                off=3*side+bw*((1 if w==212 else 2)+j*(18 if w==212 else 21))
                self.assertEqual(img[off:off+sw],bytes([src])*sw)
                self.assertFalse(any(img[off+sw:off+bw]))
            self.assertEqual(self.draw(w,rows=[[]]*5),bytes(len(base)))
            self.assertEqual(self.draw(w,rows=[0,1,3,None,None]),b'')
            self.assertEqual(self.draw(w,rows=[0,1,2,None]),b'')
            self.assertEqual(self.draw(w,rows=[[part('12345678901')],None,None,None,None]),b'')
            self.assertEqual(self.draw(w,rows=[True,None,None,None,None]),b'')
    def test_cal_and_bar_shapes_and_auto_update(self):
        bar = dict(x=10, y=10, w=100, size=8, red=False, shape='bar', r=2, pct=20, field='progress.year')
        cal = dict(x=8, y=40, w=224, size=174, red=False, shape='cal', cw=32, rh=29, date='2026-12-20', rules=1, lunar=0)
        cal_l = dict(x=8, y=40, w=364, size=220, red=False, shape='cal', cw=52, rh=32, date='2026-11-15', rules=1, lunar=1)
        self.assertEqual(len(self.draw(400, height=300, elements=[bar, cal])), 30000)
        self.assertEqual(len(self.draw(400, height=300, elements=[cal_l])), 30000)
        # Reject bad date, bad pct, bad field on bar
        self.assertEqual(self.draw(400, height=300, elements=[dict(cal, date='2026-02-29')]), b'')
        self.assertEqual(self.draw(400, height=300, elements=[dict(bar, pct=101)]), b'')
        self.assertEqual(self.draw(400, height=300, elements=[dict(bar, field='weather.temp')]), b'')
        # 0% bar draws zero ink pixels (all 0xFF white on 400x300)
        empty = self.draw(400, height=300, elements=[dict(bar, pct=0)])
        self.assertEqual(empty, b'\xff' * 30000)
        # fields::fill updates cal date and bar pct automatically
        res = json.loads(self.draw(400, layout=dict(width=400, height=300, elements=[bar, cal]),
                                   values={'date.ymd': '2026-12-21', 'progress.year': '98%'}, ready=True))
        self.assertTrue(res['changed'])
        self.assertFalse(res['failed'])
        self.assertEqual(res['layout']['elements'][0]['pct'], 98)
        self.assertEqual(res['layout']['elements'][1]['date'], '2026-12-21')
        # Remote fields may not use display fonts (din/round) because VPS metrics only cover bitmap glyphs.
        bad_remote = dict(width=400, height=300, elements=[
            dict(x=10, y=10, w=80, size=16, red=False, parts=[dict(text='12', gap=0, limit=80, field='remote_num', max_chars=4, font='din')])
        ])
        self.assertEqual(self.draw(400, layout=bad_remote, values={}, ready=True), b'')
        ok_local = dict(width=400, height=300, elements=[
            dict(x=10, y=10, w=80, size=16, red=False, parts=[dict(text='12', gap=0, limit=80, field='weather.temp', max_chars=5, font='din')])
        ])
        self.assertTrue(json.loads(self.draw(400, layout=ok_local, values={'weather.temp': '23°C'}, ready=True))['changed'])

    def test_board_matches_independent_reference_and_never_double_inks(self):
        def box(y,size,text,red=False):
            return dict(x=16,y=y,w=368,size=size,red=red,parts=[part(text)])
        a=box(16,32,'今日安排',True)
        b=box(76,24,'19:30')
        b['parts'].append(part('复习数学',12))
        items=[a,b,box(122,24,'整理错题，记得带伞'),box(250,16,'明天  08:10  英语听力',True)]
        img=self.draw(400,height=300,elements=items)
        self.assertEqual(img,board_pixels())
        changed=self.draw(400,height=300,elements=[a,b,box(122,24,'英语'),items[3]])
        self.assertEqual(img[15000:],changed[15000:])
        self.assertNotEqual(img[:15000],changed[:15000])
        same=self.draw(400,height=300,elements=[a,a|dict(red=False)])
        self.assertEqual(same[15000:],b'\xff'*15000)
        for patch in (dict(x=33),dict(y=290),dict(size=17),dict(red=1),dict(parts=[]),dict(parts=[part('A',369)])):
            self.assertEqual(self.draw(400,height=300,elements=[a|patch]),b'')
        self.assertEqual(self.draw(400,height=300,elements=[a]*129),b'')

    def test_live_widgets_and_rectangles(self):
        for w,h,n,stride in [(212,104,5664,13),(250,122,8144,16)]:
            def render(*items):
                return self.draw(w,height=h,elements=items)
            rect=dict(x=0,y=0,w=w,size=h,shape='rect',red=True)
            live=dict(widget=[1,0,0,1,0,0,0,0])
            raw=render(live,rect)
            self.assertEqual(len(raw),n)
            self.assertEqual(raw[-144:-136],bytes(live['widget']))
            self.assertFalse(any(raw[:w*stride]))
            self.assertEqual(raw[w*stride],0)
            self.assertEqual(raw[w*stride+70*stride],255)
            self.assertEqual(raw,render(rect,live))
            self.assertEqual(render(live,live),b'')
            self.assertEqual(render(dict(widget=[1,0,0,1,1,0,0,0])),b'')
            self.assertEqual(render(dict(widget=[7,w-1,0,1,1,0,0,0])),b'')
            self.assertEqual(render(rect|dict(size=h+1)),b'')
            self.assertEqual(render(*[dict(widget=[11,i,0,1,0,1,1,0]) for i in range(19)]),b'')
            self.assertEqual(self.draw(400,height=300,elements=[live]),b'')

    def test_subscribe_and_repaint(self):
        def segment(key,text,limit):
            return dict(field=key,text=text,gap=0,limit=limit,max_chars=limit//8)
        parts=[part('课'),segment('study_next','A',64),segment('weather.alert','大风',64),segment('note','B',48)]
        def update(layout,ready=True,**values):
            return json.loads(self.draw(212,layout=layout,ready=ready,values=values))
        for w,h in [(212,104),(250,122),(400,300)]:
            cfg=dict(width=w,height=h,elements=[dict(x=0,y=0,w=192,size=16,parts=parts,red=False)])
            data=update(cfg,study_next='复习语文',note='带伞')
            self.assertTrue(data['changed'])
            self.assertFalse(data['failed'])
            self.assertEqual([s['field'] for s in data['slots']],['study_next','note'])
            self.assertEqual([s['hash'] for s in data['slots']],['0000000000000041','0000000000000042'])
            self.assertEqual([s['part'] for s in data['slots']],[2,4])
            new=data['layout']
            self.assertEqual([s['text'] for s in new['elements'][0]['parts']],['课','复习语文','','带伞'])
            self.assertTrue(self.draw(**new))
            self.assertNotEqual(self.draw(**new),self.draw(**cfg))
            self.assertFalse(update(new,study_next='复习语文')['changed'])
            self.assertFalse(update(cfg,ready=False)['changed'])
            full=update(cfg,**{'weather.alert':'天气预警超宽','note':'新'})
            self.assertTrue(full['failed'] and full['changed'])
            self.assertEqual(full['layout']['elements'][0]['parts'][2]['text'],'大风')
            self.assertFalse(self.draw(**update(cfg,note='测试超限')['layout']))
            self.assertFalse(self.draw(**update(cfg,note='🙂')['layout']))
            auto=dict(segment('a','1',192),auto=True)
            cfg['elements'][0]['parts']=[auto]
            self.assertTrue(self.draw(**cfg))
            auto['limit']=184
            self.assertFalse(self.draw(**cfg))
            if w!=400:
                classic=dict(width=w,rows=[[segment('side','A',48)],0,1,parts,None])
                result=update(classic,ready=False,side='好')
                self.assertEqual(result['slots'][0]['size'],12 if w==212 else 16)
                self.assertEqual(result['slots'][-1]['line'],4)
                self.assertTrue(self.draw(**result['layout']))
        overflow=dict(width=400,height=300,elements=[dict(parts=[dict(segment('a','',400),max_chars=80)])]*39)
        # Reserve the full UTF-8 expansion, including room for dense 4.2-inch dashboards.
        packed=lambda:len(json.dumps(overflow,separators=(',',':')).encode())+240*len(overflow['elements'])
        self.assertTrue(10240<packed()<=12288)
        self.assertTrue(self.draw(400,layout=overflow))
        overflow['elements'].append(overflow['elements'][0])
        self.assertGreater(packed(),12288)
        self.assertFalse(self.draw(400,layout=overflow))

    def test_design_primitives_bold_and_display_fonts(self):
        for w,h in [(212,104),(250,122),(400,300)]:
            bg=dict(x=0,y=0,w=w,size=h,red=False,shape='rect',dither=1)
            card=dict(x=4,y=4,w=w-8,size=h-8,red=False,shape='rect',inv=True,r=6)
            border=dict(x=4,y=4,w=w-8,size=h-8,red=True,shape='rect',r=6,stroke=2)
            bar=dict(x=10,y=10,w=w-20,size=24,red=False,shape='rect',r=4)
            inv_txt=dict(x=16,y=14,w=120,size=16,red=False,inv=True,parts=[dict(text='天气',gap=0,limit=0,bold=2)])
            din_txt=dict(x=12,y=40,w=w-24,size=32,red=False,parts=[dict(text='-24°C',gap=0,limit=0,font='din')])
            rnd_txt=dict(x=12,y=74 if h<200 else 80,w=w-24,size=24,red=True,parts=[dict(text='18:39',gap=0,limit=0,font='round')])
            raw=self.draw(w,height=h,elements=[bg,card,border,bar,inv_txt,din_txt,rnd_txt])
            self.assertEqual(len(raw),30000 if w==400 else (5664 if w==212 else 8144))
            # Compare bold=1 vs normal on same glyph (must differ in ink pixels)
            norm=self.draw(w,height=h,elements=[dict(x=10,y=10,w=80,size=16,red=False,parts=[dict(text='多云',gap=0,limit=0)])])
            b1=self.draw(w,height=h,elements=[dict(x=10,y=10,w=80,size=16,red=False,parts=[dict(text='多云',gap=0,limit=0,bold=1)])])
            b2=self.draw(w,height=h,elements=[dict(x=10,y=10,w=80,size=16,red=False,parts=[dict(text='多云',gap=0,limit=0,bold=2)])])
            self.assertNotEqual(norm,b1)
            self.assertNotEqual(b1,b2)
            # Weather icon line style (bold=1) vs classic (omitted) must both render and differ
            ic_old=dict(x=10,y=10,w=32,size=32,red=False,parts=[dict(text='S',gap=0,limit=32,field='weather.icon',max_chars=1)])
            ic_new=dict(x=10,y=10,w=32,size=32,red=False,parts=[dict(text='S',gap=0,limit=32,field='weather.icon',max_chars=1,bold=1)])
            self.assertNotEqual(self.draw(w,height=h,elements=[ic_old]),self.draw(w,height=h,elements=[ic_new]))
            # Strict rejections
            self.assertEqual(self.draw(w,height=h,elements=[dict(card,dither=3)]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(card,r=65)]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(card,stroke=17)]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(inv_txt,r=4)]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(inv_txt,parts=[dict(text='A',gap=0,limit=0,bold=3)])]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(inv_txt,parts=[dict(text='A',gap=0,limit=0,bold=0)])]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(inv_txt,parts=[dict(text='A',gap=0,limit=0,font='comic')])]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(inv_txt,parts=[dict(text='A',gap=0,limit=0,font=None)])]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(x=10,y=10,w=32,size=32,red=False,parts=[dict(text='S',gap=0,limit=32,field='weather.icon',max_chars=1,bold=2)])]),b'')
            self.assertEqual(self.draw(w,height=h,elements=[dict(x=10,y=10,w=32,size=32,red=False,parts=[dict(text='S',gap=0,limit=32,field='weather.icon',max_chars=1,font='din')])]),b'')
        # fields::fill must measure DIN weather.temp accurately without falsely failing
        wx_din=dict(width=400,height=300,elements=[dict(x=10,y=10,w=160,size=48,red=False,parts=[dict(text='23°C',gap=0,limit=160,field='weather.temp',max_chars=6,font='din')])])
        res=json.loads(self.draw(400,layout=wx_din,ready=True,values={'weather.temp':'-24°C'}))
        self.assertTrue(res['changed'] and not res['failed'])
        self.assertEqual(res['layout']['elements'][0]['parts'][0]['text'],'-24°C')
        # Oversized DIN weather.temp must be rejected cleanly by fields::fill
        tight=dict(width=400,height=300,elements=[dict(x=10,y=10,w=120,size=48,red=False,parts=[dict(text='23°C',gap=0,limit=120,field='weather.temp',max_chars=6,font='din')])])
        res2=json.loads(self.draw(400,layout=tight,ready=True,values={'weather.temp':'-24°C'}))
        self.assertTrue(res2['failed'])
        self.assertEqual(res2['layout']['elements'][0]['parts'][0]['text'],'23°C')

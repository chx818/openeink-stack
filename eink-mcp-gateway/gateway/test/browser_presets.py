"""Exercise each starter layout against the firmware's pixel encoder."""
import base64
import json
import sys
import tempfile
import zlib
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_screen_layout import LayoutTests
from make_layout_demo import page as html


def check(t, out):
    failures = []
    t.on('pageerror', lambda e: failures.append(str(e)))
    t.on('dialog', lambda dialog: dialog.accept())
    js = t.evaluate
    for w in (212, 250, 400):
        t.select_option('#screen', str(w))
        # Verify BOTH new classic (pro) showcase tab and original minimalist (cards) tab!
        js('openLibrary()')
        pro_names = js("Array.from(line('pro').children,b=>b.dataset.preset)")
        assert len(pro_names) >= 6, (w, pro_names)
        print(w, 'pro', len(pro_names), flush=True)
        for name in pro_names:
            js('(n)=>{openLibrary();setLibTab("pro");line("pro").querySelector("[data-preset="+n+"]").click()}', name)
            cfg = js('editor.config')
            errors = js("Array.from(document.querySelectorAll('#line-rows small.bad'),n=>n.textContent)")
            if not js('editor.valid'):
                failures.append([w, name, js("line('result').textContent"), errors])
                continue
            if name in ('classic','api_clock'):
                assert w!=400 and cfg['rows'][:3]==[0,1,2]
                if name=='classic':
                    assert cfg['rows'][3:]==[None,None]
                else:
                    assert [x[0]['field'] for x in cfg['rows'][3:]]==['eink_clock_plan','eink_clock_note']
                assert LayoutTests().draw(**cfg)
                continue
            if name=='api_tasks':
                keys=[s['field'] for r in cfg['elements'] for s in r.get('parts',[]) if 'field' in s]
                assert keys==['eink_task_'+str(n+1) for n in range(4 if w==400 else 3)]
            buf = LayoutTests().draw(**cfg)
            if not buf or zlib.crc32(buf) != js('editor.crc'):
                failures.append([w, name, 'crc_mismatch', len(buf), js('editor.crc'), zlib.crc32(buf) if buf else 0])
                continue
            if out:
                png = js("line('preview').querySelector('canvas').toDataURL().split(',')[1]")
                (out / f'{w}-{name}.png').write_bytes(base64.b64decode(png))
                (out / f'{w}-{name}.json').write_text(json.dumps(cfg, ensure_ascii=False, separators=(',', ':')), encoding='utf8')
            if name == 'pro_cal_lunar_hub':
                assert js("""()=>{const demo=proPreset('pro_cal_lunar_hub',editor.c,true);
                    const before=line('pro').querySelector('[data-preset=pro_cal_lunar_hub] canvas').toDataURL();
                    importLayout(demo);
                    return before===line('preview').querySelector('canvas').toDataURL();
                }"""), 'gallery and editor disagree on calendar or progress bars'
            if name in ('pro_forecast', 'pro_forecast_side', 'pro_classic', 'pro_hub_master', 'pro_hub_desk', 'pro_hub_daily', 'pro_hub_week', 'pro_hub_live', 'pro_hub_board', 'pro_almanac_12h', 'pro_cockpit_4col', 'pro_cal_scores', 'pro_cal_lunar_hub'):
                weather = js('Object.fromEntries(Object.entries(weatherSources).map(([k,v])=>[k,v[1]]))')
                for key in weather:
                    tail = key.split('.')[-1]
                    if tail == 'icon': weather[key] = 'N'
                    if tail in ['condition', 'range', 'rain']:
                        weather[key] = {'condition': '大暴雨转晴', 'range': '-32~-15°C', 'rain': '100%'}[tail]
                weather.update({'weather.chance': '白天降水概率100%', 'weather.nowcast': '预计23:55前无雨', 'weather.aqi': '500', 'weather.temp': '-24°C',
                                'weather.alert': '暴雨红预警', 'weather.alert_or_wind': '暴雨红预警',
                                'weather.humidity': '100%', 'weather.wind': '东北风12级', 'weather.feels': '-34°C', 'weather.uv': '15'})
                data = LayoutTests().draw(w, layout=cfg, values=weather, ready=True)
                if not data or json.loads(data)['failed']:
                    failures.append([w, name, 'extreme', len(json.dumps(cfg, ensure_ascii=False, separators=(',', ':')).encode()), json.loads(data) if data else None])
            js('(c)=>importLayout(c)', cfg)
            if not js('editor.valid') or js('editor.crc') != zlib.crc32(buf):
                failures.append([w, name, 'reimport'])
        js('openLibrary();setLibTab("lite")')
        names = js("Array.from(line('cards').children,b=>b.dataset.preset)")
        assert len(names) >= 12
        print(w, 'lite', len(names), flush=True)
        for name in names:
            js('(n)=>{openLibrary();setLibTab("lite");line("cards").querySelector("[data-preset="+n+"]").click()}', name)
            cfg = js('editor.config')
            errors = js("Array.from(document.querySelectorAll('#line-rows small.bad'),n=>n.textContent)")
            if not js('editor.valid'):
                failures.append([w, name, js("line('result').textContent"), errors])
                continue
            if name=='classic':
                assert w!=400 and cfg==dict(width=w,rows=[0,1,2,None,None])
                assert LayoutTests().draw(**cfg)
                if out:
                    png=js("line('preview').querySelector('canvas').toDataURL().split(',')[1]")
                    (out/f'{w}-{name}.png').write_bytes(base64.b64decode(png))
                    (out/f'{w}-{name}.json').write_text(json.dumps(cfg),encoding='utf8')
                continue
            if not cfg.get('elements'):
                failures.append([w,name,'missing'])
                continue
            if name=='forecast':
                assert not any('widget' in r for r in cfg['elements'])
                items={p.get('field'):r for r in cfg['elements'] for p in r.get('parts',[])}
                assert {'weather.chance','weather.nowcast','weather.aqi'}<=items.keys()
                divider=next(r for r in cfg['elements'] if r.get('shape')=='rect' and r['red'])
                assert .32 <= (w-divider['x']-divider['w'])/w <= .37
                if w==400:
                    assert items['weather.aqi']['y']>items['weather.wind']['y']
                    assert items['weather.alert']['red']
                else:
                    assert items['weather.aqi']['y']==items['weather.condition']['y']
                    assert items['weather.humidity'] is items['weather.alert_or_wind']
                assert sum('date' in p.get('field','') for row in cfg['elements'] for p in row.get('parts',[]))==(4 if w==400 else 2)
            overlaps=js("editor.items.flatMap((r,i)=>editor.items.slice(0,i).flatMap((s,j)=>overlaps(metric(r),metric(s))?[[i,j]]:[]))")
            if overlaps:failures.append([w,name,'overlap',overlaps])
            if name=='forecast':
                for glyph in 'SPCORTNFWM?':
                    js("(g)=>{for(const r of editor.items)for(const p of r.parts||[])if(isSymbol(p.field))p.text=g;drawLines()}",glyph)
                    changed=LayoutTests().draw(**js('editor.config'))
                    assert changed and zlib.crc32(changed)==js('editor.crc'),(w,name,glyph)
                js('(c)=>importLayout(c)',cfg)
            buf=LayoutTests().draw(**cfg)
            assert buf and zlib.crc32(buf)==js('editor.crc'),(w,name)
            if out:
                png=js("line('preview').querySelector('canvas').toDataURL().split(',')[1]")
                (out/f'{w}-{name}.png').write_bytes(base64.b64decode(png))
                (out/f'{w}-{name}.json').write_text(json.dumps(cfg,ensure_ascii=False,separators=(',',':')),encoding='utf8')
            if name in ('forecast','rain','now','desk'):
                weather = js('Object.fromEntries(Object.entries(weatherSources).map(([k,v])=>[k,v[1]]))')
                for key in weather:
                    tail=key.split('.')[-1]
                    if tail=='icon':weather[key]='N'
                    if tail in ['condition','range','rain']:
                        weather[key]={'condition':'大暴雨转晴','range':'-32~-15°C','rain':'100%'}[tail]
                weather.update({'weather.chance':'白天降水概率100%','weather.nowcast':'预计23:55前无雨','weather.aqi':'500','weather.temp':'-24°C','weather.alert':'暴雨红预警','weather.alert_or_wind':'暴雨红预警',
                                'weather.humidity':'100%','weather.wind':'东北风12级','weather.feels':'-34°C','weather.uv':'15'})
                data=LayoutTests().draw(w,layout=cfg,values=weather,ready=True)
                if not data or json.loads(data)['failed']:
                    failures.append([w,name,'extreme',len(json.dumps(cfg,ensure_ascii=False,separators=(',',':')).encode())])
                else:
                    filled=json.loads(data)
                    assert not filled['slots'] and LayoutTests().draw(**filled['layout'])
            js('(c)=>importLayout(c)',cfg)
            assert js('editor.valid') and js('editor.crc')==zlib.crc32(buf)
        js('openLibrary()')
        assert js('document.documentElement.scrollWidth<=innerWidth')
    assert not failures,failures


if __name__=='__main__':
    out=Path(sys.argv[1]) if len(sys.argv)>1 else None
    if out:out.mkdir(exist_ok=True,parents=True)
    LayoutTests.setUpClass()
    try:
        with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
            path=(out or Path(tmp))/'preview.html'
            path.write_text(html(),encoding='utf8')
            with pw.chromium.launch(channel='chrome') as browser:
                tab=browser.new_page(viewport={'width':390,'height':960})
                tab.goto(path.resolve().as_uri())
                check(tab,out)
        print('PASS presets, firmware CRC, reimport, weather extremes')
    finally:
        LayoutTests.tearDownClass()

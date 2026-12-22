"""Chrome pointer, layer, export and pixel checks on the offline designer."""
import argparse
import base64
import io
import json
import tempfile
import zlib
from pathlib import Path
from PIL import Image
from playwright.sync_api import sync_playwright
from test_screen_layout import LayoutTests
from make_layout_demo import page as html


def run(browser, folder, output):
    path=folder/'studio.html'
    path.write_text(html(),encoding='utf8')
    t=browser.new_page(viewport={'width':1000,'height':1120},has_touch=True)
    errors=[]
    t.on('pageerror',lambda err:errors.append(str(err)))
    t.on('dialog',lambda dlg:dlg.accept())
    t.goto(path.as_uri())
    js=t.evaluate
    def click(id):
        t.locator('#line-'+id).click()
    def check_preview():
        cfg=js('editor.config')
        assert js('editor.valid'),js("line('result').textContent")
        buf=LayoutTests().draw(**cfg)
        assert buf and zlib.crc32(buf)==js('editor.crc'),(cfg,zlib.crc32(buf),js('editor.crc'))
        assert not errors,errors
        return cfg
    def drag(selector,x,y):
        box=t.locator(selector).bounding_box()
        canvas=t.locator('#line-paper').bounding_box()
        cx=box['x']+box['width']/2
        cy=box['y']+box['height']/2
        t.mouse.move(cx,cy)
        t.mouse.down()
        t.mouse.move(cx+x*canvas['width']/width,cy+y*canvas['height']/height,steps=6)
        t.mouse.up()
    for width,height in [(212,104),(250,122),(400,300)]:
        t.select_option('#screen',str(width))
        click('current')
        check_preview()
        if output:
            for vw in (390,1000):
                t.set_viewport_size({'width':vw,'height':1120})
                assert js('document.documentElement.scrollWidth<=innerWidth')
                t.locator('#lines').screenshot(path=output/f'layout-{width}-{vw}.png')
        t.set_viewport_size({'width':390,'height':1050})
        t.locator('#line-paper').scroll_into_view_if_needed()
        paper=t.locator('#line-paper').bounding_box()
        if width!=400:
            cdp=t.context.new_cdp_session(t)
            px=paper['x']+paper['width']*.33
            py=paper['y']+paper['height']*((54 if width==212 else 68)+1)/height
            def touch(phase,dy):
                cdp.send('Input.dispatchTouchEvent',dict(type=phase,touchPoints=[] if phase=='touchEnd' else [dict(x=px,y=py+dy)]))
            touch('touchStart',0)
            touch('touchMove',12)
            touch('touchEnd',12)
            assert js('editor.sel===3&&editor.items[3].y')>(54 if width==212 else 68),js('editor.items')
            click('undo')
            check_preview()
            cdp.detach()
        t.set_viewport_size({'width':1000,'height':1120})
        if width!=400:
            click('mode')
            assert not js('editor.board')
            click('mode')
            assert js('editor.board')
            assert js("line('rows').children[0].querySelector('select').disabled")
            with t.expect_download() as download: click('native')
            native=json.loads(download.value.path().read_bytes())
            assert native['format']=='M3-canvas-1' and native['fields'][0][0]==1
            img=Image.open(io.BytesIO(base64.b64decode(native['background'].split(',')[1])))
            assert img.size==(width,height)
            assert img.crop((8,6,135,45)).convert('RGB').getextrema()==((255,255),)*3
        click('blank')
        assert not js('editor.items.length')
        t.select_option('#line-kind','rect')
        t.locator('#line-add').drag_to(t.locator('#line-paper'))
        assert js('editor.items.length')==1,errors
        js("Object.assign(editor.items[0],{x:35,y:27,w:80,size:36});lineFields()")
        drag('#line-halo',9,7)
        assert js('editor.items[0].x===44&&editor.items[0].y===34'),js('editor.items')
        t.keyboard.press('ArrowRight')
        assert js('editor.items[0].x')==45
        for k in ('n','s','e','w','nw','ne','sw','se'):
            prev=check_preview()
            drag('[data-dir='+k+']',4 if 'e' in k else -4,3 if 's' in k else -3)
            after=check_preview()
            item=after['elements'][0]
            assert item['w']==80+(0 if k in ('n','s') else 4) and item['size']==36+(0 if k in ('w','e') else 3),(k,item)
            click('undo')
            assert check_preview()==prev
            click('redo')
            assert check_preview()==after
            click('undo')
        t.locator('.position select:visible').select_option('true')
        assert check_preview()['elements'][0]['red']
        click('copy')
        click('down')
        assert js('editor.sel')==0
        click('up')
        t.select_option('#line-kind','0')
        click('add')
        t.locator('.line-seg input:visible').first.fill('文字')
        t.locator('select[data-prop=size]:visible').select_option('24')
        click('fit')
        cfg=check_preview()
        assert cfg['elements'][-1]['w']==48
        click('grid')
        with t.expect_download() as download: t.locator('#download').click()
        png=Image.open(download.value.path())
        assert png.size==(width,height) and len(png.getcolors())<=3
        with t.expect_download() as download: click('export')
        file=folder/f'{width}.json'
        download.value.save_as(file)
        click('blank')
        t.set_input_files('#line-file',file)
        t.locator('#line-rows > div').nth(2).wait_for(state='attached',timeout=2500)
        assert check_preview()==cfg
        js("selectLayer(2)")
        t.locator('.source select:visible').select_option('cloud')
        t.locator('.field-name input:visible').fill('study_next')
        check_preview()
        assert js('editor.items[2].parts[0].max_chars')==4
        drag('[data-dir=e]',48,0)
        check_preview()
        assert js('editor.items[2].parts[0].max_chars')==8
        assert '4 汉字 / 8 半角' in t.locator('.capacity:visible').inner_text()
        t.locator('.line-title button:visible').last.click()
        assert t.locator('.source select:visible').last.locator('option').all_text_contents()==['固定文字','远程字段','天气','历法与进度']
        t.locator('.source select:visible').last.select_option('weather')
        t.locator('.source-detail select:visible').last.select_option('weather.temp')
        t.locator('input[data-prop=w]:visible').fill('140')
        mixed=check_preview()
        assert [s['limit'] for s in mixed['elements'][2]['parts']]==[68,68]
        assert js('editor.items[2].parts[1].text')=='23°C'
        t.locator('.auto input:visible').first.uncheck()
        t.locator('.line-seg:visible').first.locator('input').nth(2).fill('110')
        assert not js('editor.valid')
        js('cfg=>importLayout(cfg)',mixed)
        assert check_preview()==mixed
        if output:
            js('selectLayer(2)')
            t.locator('#lines').screenshot(path=output/f'field-{width}.png')
        if width!=400:
            js("freeDraft([{widget:[1,0,0,1,0,0,0,0]},{widget:[2,2,2,1,0,0,0,0]}])")
            assert not js("editor.valid") and t.is_disabled('#download')
        print('PASS',width,'pointer drag, 8 handles, keyboard, layers, undo/redo, PNG, import and firmware CRC')
    assert not errors,errors
    t.close()


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--screenshot',type=Path)
    output=parser.parse_args().screenshot
    if output:output.mkdir(exist_ok=True,parents=True)
    LayoutTests.setUpClass()
    try:
        with tempfile.TemporaryDirectory() as tmp, sync_playwright() as p:
            with p.chromium.launch(channel='chrome') as browser:
                run(browser,Path(tmp),output)
    finally:
        LayoutTests.tearDownClass()

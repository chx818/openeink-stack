"""Exercise the real management page with synthetic BLE states and no network."""
from browser_s3_clock import PAGE, MOCK
from playwright.sync_api import sync_playwright

with sync_playwright() as p:
    browser=p.chromium.launch(channel="chrome")
    page=browser.new_page(viewport={"width":390,"height":900})
    errors=[]
    page.on("pageerror",lambda e: errors.append(str(e)))
    page.set_content(PAGE.replace("<script>","<script>"+MOCK+"</script><script>",1))
    page.evaluate("""async()=>{
      allow=true;
      const fake=fetch;
      window.uploads=[];
      window.fetch=async(url,opts)=>{
        if(url==='/api/action'){
          calls.push(JSON.parse(opts.body));return {ok:true,json:async()=>({operation_id:7})};
        }
        if(url==='/api/pictures/upload'){
          uploads.push(opts.body.get('frame').size);
          return {ok:true};
        }
        if(url==='/api/pictures'&&!opts?.method)return {ok:true,json:async()=>({items:[]})};
        return fake(url,opts);
      };
      state.displays=['album','single'].map((id,i)=>({id,address:id,kind:'xl3',enabled:true,local_only:true,
        layout_version:'abc',gallery_checked:true,gallery_capacity:i?0:4,gallery_mask:i?0:5}));
      await refresh();location.hash='pictures';galleryUI.update();
    }""")
    page.wait_for_selector('#pic-grid button')
    assert page.locator('#pic-grid button').count()==4
    assert page.locator('#pic-send').inner_text().endswith('2')
    assert page.locator('#pic-play').is_enabled()
    assert page.locator('#pic-import').is_hidden()
    image=page.locator('#pic-paper').screenshot()
    page.locator('#pic-file').set_input_files(dict(name='sample.png',mimeType='image/png',buffer=image))
    page.wait_for_function("!by('pic-send').disabled")
    page.click('#pic-send')
    page.wait_for_function("calls.length===1")
    assert page.evaluate("uploads")==[30000]
    assert page.evaluate("calls[0].config")==dict(op='push',slot=1,mask=5,minutes=0)
    assert page.evaluate("calls[0].id")=='album'
    page.evaluate("galleryUI.update({operation_id:7,operation:'done',busy:false})")
    page.select_option('#pic-target','single')
    assert page.locator('#pic-player').is_hidden() and page.locator('#pic-send').is_hidden()
    page.click('#pic-apply')
    page.wait_for_function("calls.length===2")
    assert page.evaluate("calls[1].action==='picture'&&calls[1].id==='single'")
    page.evaluate("galleryUI.update({operation_id:7,operation:'done',busy:false})")
    page.select_option('#pic-target','album')
    page.evaluate("lineDevices[0].gallery_minutes=30;galleryUI.update()")
    assert page.locator('#pic-stop').is_enabled()
    assert all(page.locator('#pic-'+k).is_disabled() for k in ('play','send','remove','apply'))
    assert not errors,errors
    browser.close()
    print("PASS screen slots, photo conversion, PSRAM upload and BLE request")

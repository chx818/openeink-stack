"""Exercise S3 template UI without any live network access."""
import argparse
import base64
import json
import re
import shutil
import subprocess
import tempfile
import zlib
from pathlib import Path
from browser_s3_clock import PAGE, MOCK
from test_m3_lines import FONT,BASE,SAMPLE,expected

import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from make_layout_demo import page as offline_page,blob

SCRIPT=r"""
(async()=>{
  const result=document.createElement('samp');document.body.append(result);
  const check=(pass,name)=>{if(!pass)throw Error(name)};
  try{
    const fake=window.fetch;
    const f16='@FONT@',f12='@FONT12@';
    let downloads=0;
    Object.assign(clock,{layout_crc:@CRC@,weather_local_base:true,clock_cloud:false,layout_version:'v1',
                        panel_width:212,panel_height:104,weather_classic:true,local_only:true});
    state.vps_enabled=false;state.vps_configured=false;
    window.fetch=async(url,opts)=>{
      if(url==='/api/layout?id=desk')return {ok:true,json:async()=>({rows:[null,null],base:'@BASE@',width:212,version:clock.layout_version})};
      if(url.startsWith('/clock-font-')){
        downloads++;return {ok:true,arrayBuffer:async()=>Uint8Array.from(atob(url.includes('63ba')?f12:f16),ch=>ch.charCodeAt(0)).buffer};
      }
      if(url.startsWith('/api/templates'))return {ok:true,json:async()=>({names:[]})};
      if(url==='/api/local-fields')return {ok:true,json:async()=>({})};
      return fake(url,opts);
    };
    await refresh();check(!downloads&&!calls.length,'lazy');
    latestWeatherSchedule={mode:'normal',hourly:0,minutely:0,air:0};
    const needs=(...keys)=>neededWeatherFeeds([{parts:keys.map(field=>({field}))}],true).join(',');
    check(!needs('weather.humidity','weather.high','weather.low'),'base feeds require no additional request');
    check(needs('weather.h0.time','weather.h5.rain','weather.chance','weather.aqi','weather.nowcast')==='hourly,air,minutely','optional feeds');
    latestWeatherSchedule={mode:'manual',hourly:120,minutely:30,air:240};
    check(needs('weather.h5.time','weather.aqi')==='hourly,air','manual mode helper');
    latestWeatherSchedule=null;
    await openLines(clock);
    check(!line('body').hidden&&editor.crc===@CRC@&&editor.items.length===5,'verified snapshot '+line('hint').textContent);
    check(line('library').open,'library first');
    openLibrary();check(line('pro').firstChild.dataset.preset==='classic','default clock');
    line('current').click();check(line('save').disabled,'unchanged');
    const box=i=>line('rows').children[i];
    const select=(i,v)=>{const s=box(i).querySelector('select');s.value=v;s.onchange()};
    const fill=(i,j,text,gap,limit)=>{
      const inputs=box(i).querySelectorAll('.line-seg')[j].querySelectorAll('input');
      [text,gap,limit].forEach((v,n)=>{inputs[n].value=v;inputs[n].oninput()});
    };
    const add=i=>box(i).querySelector('.line-title button').click();
    select(0,'edit');fill(0,0,'上课',0,24);add(0);fill(0,1,'13:30',4,30);
    check(box(0).textContent.includes('还可分配 6 px'),'side budget');
    select(0,'weather');
    select(3,'edit');fill(3,0,'19:30',0,40);add(3);fill(3,1,'复习数学',4,80);
    check(box(3).textContent.includes('还可分配 76 px')&&box(3).textContent.includes('起点 44'),'width');
    select(4,'edit');fill(4,0,'记得带伞',4,0);add(4);fill(4,1,'A B',8,0);
    check(box(4).textContent.includes('␣'),'space');
    check(editor.crc===@SAMPLECRC@,'reference CRC');
    check(!calls.length&&!line('save').disabled,'no network writes');
    check(by('lines').scrollWidth<=by('lines').clientWidth,'horizontal overflow');
    fill(3,1,'复习数学',4,157);
    check(line('save').disabled&&box(3).textContent.includes('超出 1 px'),'budget rejection');
    fill(3,1,'🧩',4,157);
    check(line('save').disabled&&box(3).textContent.includes('缺字'),'glyph rejection');
    select(3,'blank');check(editor.items[3]?.length===0,'blank');
    select(3,'base');check(editor.items[3]===null,'preserve');
    select(3,'edit');fill(3,1,'复习数学',4,80);
    await refresh();check(editor.crc===@SAMPLECRC@&&!calls.length,'preserve draft');
    clock.layout_version='v2';await refresh();
    check(line('save').disabled&&line('result').textContent.includes('状态已改变'),'stale');
    clock.layout_version='v1';await refresh();
    await line('save').onclick();check(!calls.length,'cancel');
    allow=true;await line('save').onclick();
    check(calls.length===1&&calls[0].action==='layout'&&calls[0].line_crc===@SAMPLECRC@&&
      calls[0].line_version==='v1'&&calls[0].id==='desk','request');
    check(line('save').disabled,'pending');
    clock.layout_version='v3';clock.layout_crc=@SAMPLECRC@;await refresh();
    check(!editor.pending&&!editor.dirty&&line('result').textContent.includes('回执'),'receipt');
    clock.layout_version='v4';clock.layout_crc=@CRC@;clock.weather_local_base=false;clock.clock_cloud=true;
    await refresh();await openLines(clock);
    check(downloads===2&&!line('save').hidden,'VPS visible');
    openLibrary();line('pro').firstChild.click();
    check(!line('save').disabled&&!line('library').open,'apply default');
    select(0,'blank');allow=false;await line('save').onclick();
    check(calls.length===1,'no remote write without approval');
    allow=true;await line('save').onclick();
    const sent=calls.pop();check(sent.take_local&&sent.action==='layout','explicit take');
    editor.pending=false;
    clock.layout_crc=0;await openLines(clock);
    check(!editor&&line('body').hidden,'invalid card');
    check(!line('draft').hidden,'offer library on CRC mismatch');
    await line('draft').firstChild.onclick();
    check(editor.device.design&&line('save').disabled,'no unverified apply');
    const offline={id:'test',kind:'m3',tag_clock:true,enabled:true,clock_width:250,clock_height:122,status:'clock_failed'};
    const paused={id:'paused',kind:'xl3',enabled:false};
    const unknown={id:'unknown',tag_clock:true,kind:'m3',enabled:true};
    state.displays=[offline,paused,unknown];await refresh();
    check(by('template-target').options.length===6,'all screens listed');
    await [...by('screens').querySelectorAll('button')].find(b=>b.textContent==='模板编辑').onclick();
    check(editor.c.w===250&&editor.device.target&&line('library').open,'offline high resolution');
    const prior=editor, count=calls.length;
    line('current').click();select(3,'edit');fill(3,0,'上课',0,64);
    offline.layout_version='new';await refresh();
    check(editor===prior&&editor.dirty&&!line('reload').hidden&&line('save').disabled,'preserve draft on reconnect');
    const realFetch=window.fetch;let saved=null;
    window.prompt=()=>'draft';
    window.fetch=async(url,opts)=>{
      if(url==='/api/templates?width=250'&&opts?.method==='POST')saved=JSON.parse(opts.body);
      return realFetch(url,opts);
    };
    await line('store').onclick();window.fetch=realFetch;
    check(saved?.config.width===250&&saved.config.rows[3][0].text==='上课'&&calls.length===count,'save only to local gateway');
    window.fetch=async(url,opts)=>url.startsWith('/api/canvas-draft?')?
      {ok:true,json:async()=>({config:{width:250,height:122,elements:starter(geometries[250])}})}:realFetch(url,opts);
    await loadCopies(editor,offline);
    check(line('copies').children.length===2,'saved and pending copies');
    await line('copies').firstChild.onclick();window.fetch=realFetch;
    check(editor.board&&editor.valid&&line('save').disabled&&calls.length===count,'edit recovered copy without writing');
    await openLines(paused);check(editor.c.w===400&&editor.valid&&line('save').disabled,'paused board');
    await openLines(unknown);check(!editor&&line('draft').children.length===2,'unknown resolution');
    await line('draft').firstChild.onclick();check(editor.c.w===212&&line('save').disabled,'explicit low resolution');
    const big={id:'large',layout_version:'x',kind:'xl3',enabled:true,local_only:false};
    const high={id:'high',layout_version:'y',kind:'m3',enabled:true,weather_local_base:true,layout_crc:@HIGHCRC@};
    state.displays=[big,high];await refresh();
    showLayout(high,{width:250,base:'@HIGH@',version:'y',rows:[null,null]});
    select(0,'edit');fill(0,0,'高分辨率屏',0,80);
    check(editor.valid&&box(0).textContent.includes('还可分配 0 px'),'high');
    select(3,'weather');const wx=box(3).querySelectorAll('select')[1];wx.value='2';wx.onchange();check(editor.config.rows[3]===2,'move alert');
    showLayout(big,{width:400,version:'x'});
    check(!line('save').hidden&&editor.valid&&editor.crc===@BOARDCRC@,'board CRC '+editor.crc);
    check(by('lines').scrollWidth<=by('lines').clientWidth,'board overflow');
    const old=JSON.stringify(editor.config);
    let rejected=false;
    try{importLayout({width:212,rows:[0,1,2,null,null]})}catch{rejected=true}
    check(rejected&&old===JSON.stringify(editor.config),'wrong canvas kept original');
    importLayout(JSON.parse(old));check(editor.crc===@BOARDCRC@,'import');
    big.local_only=true;showLayout(big,{width:400,version:'x'});
    check(!line('save').disabled,'local example can be applied');
    line('add').click();check(!editor.valid&&editor.items.length===5,'new element');
    fill(4,0,'晚安',0,48);check(editor.valid,'extra element');
    const x=box(4).querySelector('.position input');x.value=390;x.oninput();check(!editor.valid,'bounds');
    check(calls.length===1,'unexpected action');
    high.canvas_capable=true;
    const source={width:250,base:'@HIGH@',version:'y',rows:[null,null]};
    showLayout(high,source);line('mode').click();
    check(editor.board&&editor.valid&&!line('save').disabled,'native mode');
    const native=JSON.parse(JSON.stringify(editor.config)),resultCrc=editor.crc;
    await line('save').onclick();
    check(calls.length===2&&calls[1].action==='canvas'&&calls[1].line_crc===resultCrc,'native request');
    editor.started-=12000;
    state.operation='another operation';state.operation_id=7;editor.operation=6;
    await refresh();
    check(editor.pending,'unrelated result after 12 seconds');
    state.operation_id=6;state.busy=true;state.operation='蓝牙传图 90%';
    editor.started=Date.now()-182000;editor.deadline=Date.now()-2000;
    await refresh();
    check(editor.pending&&editor.deadline>Date.now()+160000,'real progress after long queue');
    const renewed=editor.deadline;
    await new Promise(r=>setTimeout(r,10));await refresh();
    check(editor.deadline===renewed,'identical poll cannot extend timeout');
    state.operation_id=7;state.operation='other';await refresh();
    check(editor.deadline===renewed,'other operation cannot extend timeout');
    state.busy=false;
    high.clock_confirming=true;state.operation_id=6;await refresh();
    check(editor.pending,'wait for read-only recovery');
    Object.assign(high,{clock_confirming:false,canvas_local:true,weather_local_base:false,layout_version:'z',layout_crc:resultCrc});
    await refresh();
    check(!editor.pending&&!editor.dirty&&line('mode').hidden,'native receipt');
    showLayout(high,{...native,version:'z'});
    check(editor.saved&&!editor.dirty&&editor.visibleCrc===resultCrc,'native reload');
    const model=preset('forecast',geometries[250],true);
    const incoming=clone(model);
    const item=fieldList(incoming.elements,true).find(p=>p.field==='weather.aqi');
    item.text='25';
    const cacheFetch=window.fetch;
    window.fetch=async(url,opts)=>url==='/api/layout?id=high'?{ok:true,json:async()=>({...incoming,version:high.layout_version})}:cacheFetch(url,opts);
    importLayout(model);
    editor.original=JSON.stringify(editor.config);
    const divider=editor.items.find(v=>v.shape==='rect');
    const originalW=divider.w;
    divider.w--;drawLines();
    high.layout_version='newweather';
    await mergeFreshFields(editor,high);
    check(editor.version==='newweather'&&editor.dirty&&divider.w===originalW-1&&fieldList(editor.items,true).find(p=>p.field==='weather.aqi').text==='25','retain draft on weather change');
    incoming.elements[0].x++;
    high.layout_version='othereditor';
    await mergeFreshFields(editor,high);
    check(editor.version==='newweather'&&editor.dirty,'different template never merged');
    high.layout_version='z';window.fetch=cacheFetch;
    showLayout(high,{...native,version:'z'});
    high.canvas_missing=true;
    await refresh();check(line('save').disabled,'interrupted write guard');
    high.canvas_local=high.canvas_missing=false;high.clock_cloud=true;high.layout_crc=@HIGHCRC@;
    showLayout(high,source);line('mode').click();
    check(!line('save').hidden&&line('save').disabled,'native stale guard');
    high.layout_version='y';await refresh();await line('save').onclick();
    check(calls.at(-1).action==='canvas'&&calls.at(-1).take_local,'explicit canvas switch');
    high.canvas_local=true;high.clock_cloud=false;high.layout_version='z';high.layout_crc=resultCrc;
    showLayout(high,{...native,base:'@HIGH@',version:'z'});
    openLibrary();line('pro').firstChild.click();await line('save').onclick();
    check(calls.at(-1).action==='layout'&&calls.at(-1).restore_classic,'return to default clock');
    showLayout(big,{width:400,version:'x'});big.local_only=false;showLayout(big,{width:400,version:'x'});
    importLayout({width:400,height:300,elements:[]});await line('save').onclick();
    check(calls.at(-1).take_local&&calls.at(-1).id==='large','board switch');
    editor.pending=false;
    openLibrary();
    const full=Array.from(line('pro').children,card=>card.querySelector('canvas').toDataURL());
    const savedFonts=new Map(fonts);
    fonts.clear();sparseFonts=true;editor=null;
    const oldFetch=window.fetch;
    window.fetch=async(url,opts)=>{
      if(url!=='/api/glyphs')return oldFetch(url,opts);
      const codes=opts.body.match(/.{4}/g);check(codes.length<=256,'bounded glyph request');
      const bits=[];
      for(const code of codes)for(const px of [12,16]){
        const cp=parseInt(code,16),g=savedFonts.get(px).get(cp);
        if(g)bits.push(cp>>8,cp&255,...g);else bits.push(...new Uint8Array(3+2*px));
      }
      return {ok:true,arrayBuffer:async()=>new Uint8Array(bits).buffer};
    };
    await prepareEditor({width:400});
    showLayout(big,{width:400,version:'x'});openLibrary();
    const sparse=Array.from(line('pro').children,card=>card.querySelector('canvas').toDataURL());
    check(full.length>0&&JSON.stringify(sparse)===JSON.stringify(full),'sparse pro thumbnails match full fonts '+full.length+'/'+sparse.length+' '+Array.from(line('pro').children,(c,i)=>full[i]===sparse[i]?'':c.dataset.preset).filter(Boolean).join(','));
    window.fetch=oldFetch;sparseFonts=false;for(const [k,v] of savedFonts)fonts.set(k,v);
    Object.assign(high,{address:'00:11:22:33:44:55',canvas_local:false,local_only:true,canvas_capable:true,
      clock_width:250,canvas_match_version:'old',canvas_restore_available:true,canvas_tag_crc:123});
    delete high.layout_version;
    await refresh();await openDesign(high,geometries[250]);importLayout(native);lineStatus();
    check(line('save').disabled&&!line('force').hidden&&!line('force').disabled,'external force available');
    const beforeForce=calls.length;
    allow=false;await line('force').onclick();check(calls.length===beforeForce,'force cancel');
    allow=true;high.canvas_tag_crc=124;await refresh();await line('force').onclick();
    check(line('force').disabled&&calls.length===beforeForce,'changed target blocks force');
    high.canvas_tag_crc=123;await refresh();await line('force').onclick();
    const forced=calls.at(-1);
    check(forced.force_template&&forced.expected_canvas_crc===123&&forced.line_version==='old'&&
      forced.action==='canvas'&&!forced.take_local&&forced.address===high.address,'explicit force');
    Object.assign(high,{canvas_local:true,canvas_restore_available:false,layout_version:'new',layout_crc:editor.visibleCrc,
      clock_painted:true,clock_confirming:false,canvas_tag_crc:editor.crc});
    await refresh();check(!editor.pending&&!editor.device.design&&!editor.dirty,'force confirmed');
    await line('force').onclick();check(calls.at(-1).line_version==='new','force unchanged');
    result.textContent='PASS';
  }catch(err){result.textContent='FAIL '+err.message+' '+err.stack}
})();
"""

def board_pixels():
    font=blob('panel_assets.h','Font12')
    import struct
    from test_m3_lines import GLYPHS
    small={chr(cp):(w,rows) for cp,w,*rows in struct.iter_unpack('>HB12H',font)}
    out=bytearray([255]*30000)
    for x,y,size,text,red in [(16,16,32,'今日安排',True),(16,76,24,'19:30',False),(88,76,24,'复习数学',False),
                              (16,122,24,'整理错题，记得带伞',False),(16,250,16,'明天  08:10  英语听力',True)]:
        scale=1 if size==16 else 2
        for ch in text:
            w,rows=(small if size==24 else GLYPHS)[ch]
            for dy in range(len(rows)*scale):
                for dx in range(w*scale):
                    if rows[dy//scale]&(32768>>(dx//scale)):
                        out[15000*red+50*(y+dy)+(x+dx)//8]&=255^(128>>((x+dx)%8))
            x+=scale*w
    return out

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--screenshot',type=Path)
    args=parser.parse_args()
    chrome=shutil.which('google-chrome') or 'C:/Program Files/Google/Chrome/Application/chrome.exe'
    high=blob('panel_assets.h','Initial250')
    script=SCRIPT
    for k,v in dict(BASE=BASE,FONT=FONT,FONT12=blob('panel_assets.h','Font12'),HIGH=high).items():
        script=script.replace('@'+k+'@',base64.b64encode(v).decode())
    for k,v in dict(CRC=BASE,SAMPLECRC=expected(SAMPLE),BOARDCRC=board_pixels(),HIGHCRC=high).items():
        script=script.replace('@'+k+'@',str(zlib.crc32(v)))
    page=PAGE.replace('<script>','<script>'+MOCK+'</script><script>',1)+'<script>'+script+'</script>'
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        path=Path(folder)/'lines.html'
        cmd=[chrome,'--headless','--disable-gpu','--no-first-run','--user-data-dir='+str(Path(folder)/'profile')]
        for width in (390,1000):
            path.write_text(page.replace('</style>',f'body{{max-width:{width}px}}</style>'),encoding='utf8')
            size='--window-size='+str(width)+(','+str(1650 if width<500 else 1200))
            html=subprocess.check_output(cmd+[size,'--dump-dom',path.as_uri()],stderr=subprocess.DEVNULL,timeout=30).decode('utf8')
            markers=re.findall(r'<samp>(.*?)</samp>',html,re.S)
            if markers!=['PASS']:
                raise AssertionError(str(markers or 'No result')[:500])
            print(width,'px: S3 line editor PASS')
            demo=offline_page().replace('</style>',f'body{{max-width:{width}px}}</style>')
            for panel in (212,250,400):
                run="by('screen').value='"+str(panel)+"';reset();if(editor.valid&&editor.c.w==="+str(panel)+")document.body.dataset.result='pass';"
                path.write_text(demo.replace('</script>',run+'</script>'),encoding='utf8')
                dom=subprocess.check_output(cmd+[size,'--dump-dom',path.as_uri()],stderr=subprocess.DEVNULL,timeout=30)
                assert b'data-result="pass"' in dom, panel
                if args.screenshot:
                    args.screenshot.mkdir(parents=True,exist_ok=True)
                    output=args.screenshot.resolve()/('layout-%d-%d.png'%(panel,width))
                    subprocess.run(cmd+[size,'--screenshot='+str(output),path.as_uri()],check=True,stderr=subprocess.DEVNULL,timeout=30)

if __name__=='__main__':
    main()

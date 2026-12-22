"""Exercise clock settings and display selection with a mocked API in Chrome."""

from pathlib import Path
import re
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
PAGE = (ROOT / 'vps/templates_admin.html').read_text(encoding='utf-8')
MOCK = r"""
const samples = new Map();
let rejectClock = false;
let weatherSave=null;
let frequency=null,manual=false;
const weather={gateway:'gw-home',supported:true,online:true,revision:1,config:{mode:'key',credential:'••••••••',id:'clock-b',host:'fixture.qweatherapi.com',lat:2234,lon:11222},status:{mode:'key',result:'saved',revision:1,targets:['clock-b'],codes:[200,200,200]}};
const policy = {autonomous_enabled:true, night_enabled:false, temp_guard:true,
  interval_minutes:1, full_interval_minutes:60, max_partials:59,
  night_start_hour:23, night_end_hour:7, night_interval_minutes:60, min_temp:10, max_temp:45};
for (const id of ['clock-a','clock-b']) samples.set(id, {
  sync_interval_seconds:id==='clock-a'?21600:43200, telemetry_interval_seconds:1800,
  policy:{...policy}});
window.fetch = async (url, options={}) => {
  const body=options.body?JSON.parse(options.body):undefined;
  const reply=value=>({ok:true,headers:new Headers({'Content-Type':'application/json'}),json:async()=>value});
  if(url==='/v1/templates')return reply({templates:[{id:'m3_clock',name:'时钟',canvas:{any:true},slots:[]}]});
  if(url==='/v1/admin/qweather')return reply({gateways:[{gateway:'gw-office',supported:false},weather]});
  if(url==='/v1/admin/qweather/gw-home'){weatherSave=body;return reply({revision:2})}
  if(url==='/v1/admin/qweather/gw-home/schedule'){frequency=body;return reply({ok:true})}
  if(url==='/v1/admin/qweather/gw-home/refresh'){manual=true;return reply({ok:true})}
  if(url==='/v1/displays')return reply({displays:[
    {display_id:'clock-a',gateway_id:'gw-office',gateway_online:false,width:250,height:122,colors:'bwr'},
    {display_id:'clock-b',gateway_id:'gw-home',gateway_online:true,ble_rssi:-74,ble_rssi_source:'scan',ble_rssi_at:Math.floor(Date.now()/1000)-601,width:212,height:104,colors:'bwr'},
    {display_id:'large',gateway_id:'gw-home',gateway_online:true,width:400,height:300,colors:'bwr'}]});
  if(url==='/v1/displays/get_state')return reply({binding:{template_id:'m3_clock',values:{}}});
  if(url==='/v1/clock/config'){
    samples.set(body.display_id,structuredClone(body.config));
    return reply({ok:true});
  }
  if(url.startsWith('/v1/clock/')){
    if(rejectClock)throw Error('模拟网络断开');
    return reply({config:samples.get(url.split('/').pop()),telemetry:null,
      telemetry_received_at:null,layout:{supported:true,reason:null}});
  }
  throw Error('Unexpected API '+url);
};
"""
CHECKS = r"""
(async()=>{
  const check=(condition,message)=>{if(!condition)throw Error(message)};
  const field=id=>document.getElementById(id);
  field('token').value='test-only';
  await field('load').onclick();
  await field('ble-read').onclick();
  for(const label of ['蓝牙 -74 dBm','广播','旧读数','暂无网关心跳','暂无读数','gw-home'])
    check(field('ble-list').textContent.includes(label),'missing '+label);
  check(field('qw-gateway').value==='gw-home'&&field('qw-id').value==='clock-b','weather target');
  check(field('qw-lat').value==='22.34'&&field('qw-secret').value==='','masked saved values');
  field('qw-lon').value='111.1';
  await field('qw-form').onsubmit(new Event('submit',{cancelable:true}));
  check(weatherSave.lon===11110&&weatherSave.secret===''&&weatherSave.revision===1,'edit without key');
  field('qw-mode').value='jwt';field('qw-mode').onchange();
  check(!field('qw-iss').disabled&&field('qw-secret').value==='','JWT change');
  field('qw-iss').value='Q123456789';field('qw-kid').value='EXAMPLE001';field('qw-sub').value='EXAMPLE002';
  field('qw-secret').value='ab'.repeat(32);
  await field('qw-form').onsubmit(new Event('submit',{cancelable:true}));
  check(weatherSave.mode==='jwt'&&weatherSave.secret.length===64&&!field('qw-secret').value,'JWT submission');
  delete weather.status.targets;weather.status.scope='gateway';
  await field('qw-read').onclick();
  check(field('qw-screen').hidden&&field('qw-id').disabled,'no screen required');
  await field('qw-form').onsubmit(new Event('submit',{cancelable:true}));
  check(weatherSave.mode==='key'&&!('id' in weatherSave),'gateway settings');
  weather.plan_revision=2;
  weather.schedule=weather.status.schedule={mode:'slow',current:60,daily:360,alerts:30,start:1380,end:420,floor:180};
  await field('qw-read').onclick();
  check(field('qw-budget').textContent.includes('57'),'estimate');
  field('qw-policy').value='manual';updateBudget();
  check(field('qw-budget').textContent.includes('不自动'),'manual estimate');
  await field('qw-plan').onsubmit(new Event('submit',{cancelable:true}));
  check(frequency.plan_revision===2&&frequency.schedule.mode==='manual'&&!frequency.secret,'schedule without key');
  await field('qw-refresh').onclick();
  check(manual,'refresh');
  weather.refresh_pending=true;await field('qw-read').onclick();
  check(field('qw-refresh').disabled,'manual pending');
  field('qw-gateway').value='gw-office';field('qw-gateway').onchange();
  check(field('qw-editor').hidden,'legacy gateway');
  check(!field('clock-settings').hidden,'M3 form absent');
  check(field('clock-sync').value==='21600','initial config');
  field('clock-sync').value='86400';field('clock-night').value='true';
  const event=new Event('submit',{cancelable:true});
  await field('clock-form').onsubmit(event);
  check(event.defaultPrevented,'form navigates during save');
  check(samples.get('clock-a').sync_interval_seconds===86400,'save target A');
  check(samples.get('clock-a').policy.night_enabled===true,'night toggle save');
  field('display').value='clock-b';await field('display').onchange();
  check(field('clock-sync').value==='43200','B reused A values');
  check(field('clock-night').value==='false','B reused A flag');
  field('clock-interval').value='5';
  await field('clock-form').onsubmit(new Event('submit',{cancelable:true}));
  check(samples.get('clock-b').policy.interval_minutes===5,'save target B');
  check(samples.get('clock-a').policy.interval_minutes===1,'B changed A');
  field('display').value='clock-a';await field('display').onchange();
  check(field('clock-sync').value==='86400','reopen lost saved values');
  field('display').value='large';await field('display').onchange();
  check(field('clock-settings').hidden,'XL3 shows clock controls');
  rejectClock=true;field('display').value='clock-b';await field('display').onchange();
  check(field('clock-settings').hidden&&field('clock-save').disabled,'failure retains editable stale target');
  check(field('status').textContent==='模拟网络断开','failure missing');
  rejectClock=false;await field('display').onchange();
  check(!field('clock-settings').hidden&&field('clock-interval').value==='5','retry failed');
  const result=document.createElement('samp');result.textContent='PASS';document.body.append(result);
})().catch(error=>{
  const result=document.createElement('samp');result.textContent='FAIL '+error.message;document.body.append(result);
});
"""


def main():
    chrome = shutil.which('google-chrome') or 'C:/Program Files/Google/Chrome/Application/chrome.exe'
    if not Path(chrome).exists():
        raise SystemExit('Chrome is required for this browser check')
    page = PAGE.replace('<script>', '<script>' + MOCK + '</script><script>', 1)
    page += '<script>' + CHECKS + '</script>'
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as directory:
        root = Path(directory)
        path = root / 'clock-admin.html'
        path.write_text(page, encoding='utf-8')
        result = subprocess.check_output([
            chrome, '--headless', '--disable-gpu', '--no-first-run',
            '--user-data-dir=' + str(root / 'profile'), '--dump-dom', path.as_uri(),
        ], stderr=subprocess.DEVNULL, timeout=40)
    markers = re.findall(rb'<samp>(.*?)</samp>', result, re.S)
    if markers != [b'PASS']:
        raise AssertionError(markers or result[-500:])
    print('Clock management browser check passed')


if __name__ == '__main__':
    main()

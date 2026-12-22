"""Check the S3 clock controls in a temporary local Chrome profile, with no hardware."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

PAGE = (Path(__file__).resolve().parents[1]/'include/management_page.h').read_text(encoding='utf8')
PAGE = PAGE.split('R"eink(')[1].split(')eink"')[0]
MOCK = r"""
const calls=[];
let allow=false;
window.confirm=()=>allow;
window.setInterval=()=>0;
const clock={id:'desk',kind:'m3',tag_clock:true,enabled:true,address:'test',clock_view:0,
             clock_width:212,weather_classic:true,clock_example:1,clock_snapshot:'baseline',clock_config:{policy:{}}};
const state={gateway:'offline',csrf:'fixture',displays:[clock],psram_free:0,heap:0};
window.fetch=async (url,opts)=>{
  if(url==='/api/state')return {ok:true,json:async()=>state};
  if(url==='/api/action'&&opts.headers['X-Eink-CSRF']==='fixture'){
    calls.push(JSON.parse(opts.body));return {ok:true,json:async()=>({ok:true})};
  }
  throw Error('No live connections allowed');
};
"""
TEST = r"""
(async()=>{
  const result=document.createElement('samp');document.body.append(result);
  const buttonNamed=name=>Array.from(document.querySelectorAll('#screens button')).find(b=>b.textContent===name);
  const check=(pass,label)=>{if(!pass)throw Error(label)};
  const none=()=>!['模拟预警','模拟天气','启用 VPS 整卡','恢复测试前三行'].some(buttonNamed);
  try{
    await refresh();
    check(by('form').elements.tag_clock.value==='true','default multifunction');
    clock.snapshot_ready=true;clock.snapshot_dynamic=true;
    await refresh();allow=true;
    await buttonNamed('共享动态模拟图').onclick();
    const preview=calls.pop();
    check(preview.action==='share_preview'&&preview.dynamic_preview&&preview.id==='desk','dynamic preview opt in');
    clock.snapshot_shared=true;clock.snapshot_mismatch=true;await refresh();
    check(buttonNamed('共享动态模拟图')&&buttonNamed('关闭预览共享'),'static grant does not switch to dynamic automatically');
    allow=false;clock.snapshot_shared=false;clock.snapshot_ready=false;clock.snapshot_mismatch=false;
    const form=by('form');
    clock.address='01:02:03:04:05:06';clock.remote_managed=true;clock.local_only=true;
    await refresh();buttonNamed('编辑').click();
    form.elements.id.value='living-room';allow=true;
    await form.onsubmit({preventDefault(){},target:form});
    const change=calls.pop();
    check(change.previous_id==='desk'&&change.id==='living-room'&&change.address===clock.address,'rename edit identity');
    by('cancel-edit').click();allow=false;clock.local_only=false;clock.address='test';delete clock.remote_managed;
    window.prompt=()=> '25';
    await buttonNamed('刷新间隔').onclick();
    let sent=calls.pop();check(sent.action==='content_period'&&sent.config.minutes===25&&sent.id==='desk','period');
    window.prompt=()=> '1441';window.alert=()=>{};
    buttonNamed('刷新间隔').click();buttonNamed('手动全刷').click();check(!calls.length,'invalid or cancel');
    allow=true;await buttonNamed('手动全刷').onclick();allow=false;
    sent=calls.pop();check(sent.action==='manual_full'&&sent.id==='desk','redraw');
    check(buttonNamed('模拟天气')&&buttonNamed('模拟预警')&&!buttonNamed('恢复测试前三行'),'initial');
    check(by('screens').textContent.includes('蓝牙 · 暂无读数'),'missing empty signal');
    Object.assign(clock,{ble_rssi:-66,ble_rssi_at:Math.floor(Date.now()/1000),ble_rssi_source:'connection'});
    await refresh();
    check(by('screens').textContent.includes('蓝牙 -66 dBm · 良好 · 连接'),'connection');
    Object.assign(clock,{ble_rssi:-91,ble_rssi_at:1,ble_rssi_source:'scan'});
    await refresh();
    check(by('screens').textContent.includes('蓝牙 -91 dBm · 弱 · 广播 · 旧读数'),'old scan');
    buttonNamed('模拟预警').click();
    check(!calls.length,'cancel');
    allow=true;
    buttonNamed('模拟天气').click();
    check(calls.length===1&&calls[0].id==='desk'&&calls[0].clock_snapshot==='baseline'&&calls[0].action==='clock_demo','demo payload');
    clock.clock_example=3;await refresh();
    check(buttonNamed('解除测试预警')&&buttonNamed('恢复测试前三行')&&!buttonNamed('模拟预警'),'warning');
    clock.clock_cloud=true;await refresh();
    check(none()&&buttonNamed('暂停整卡下发')&&!by('clock-section').hidden,'cloud');
    clock.clock_confirming=true;clock.status='clock_protected';
    await refresh();
    check(!buttonNamed('暂停整卡下发')&&!buttonNamed('立即校时')&&by('screens').textContent.includes('等待确认上次刷新'),'verify pending');
    clock.clock_confirming=false;clock.status='tag_clock';
    clock.local_weather=true;
    state.qweather={mode:'key',display:'desk',self_test:true,ready:true,stale:true,feeds:[{code:429}]};
    await refresh();
    check(by('weather').textContent.includes('使用缓存')&&by('weather').textContent.includes('请求超限'),'weather cache');
    state.qweather.mode='jwt';state.qweather.stale=false;await refresh();
    check(by('weather').textContent.includes('JWT')&&by('weather').textContent.includes('天气已就绪'),'weather jwt');
    check(buttonNamed('检查天气副本'),'low resolution check');
    clock.clock_width=250;await refresh();
    buttonNamed('检查天气副本').click();
    clock.clock_width=212;
    check(calls.length===2&&calls[1].action==='clock_check','read-only cache check');
    clock.clock_cloud=false;
    for (const v of [1,2,3,255]){
      clock.clock_view=v;await refresh();
      check(none()&&by('clock-section').hidden,'layout '+v);
    }
    Object.assign(clock,{clock_view:2,canvas_external:true,canvas_match_version:'test'});
    await refresh();
    check(buttonNamed('导入匹配副本'),'matched import available');
    delete clock.canvas_match_version;await refresh();
    check(!buttonNamed('导入匹配副本'),'no digest import without evidence');
    delete clock.canvas_external;
    Object.assign(clock,{clock_view:2,canvas_local:true,clock_role:'none',layout_version:'rev-3'});
    await refresh();
    check(by('clock-section').hidden&&!by('clock-empty').hidden&&buttonNamed('立即校时')&&buttonNamed('读取传感器'),'weather');
    clock.clock_role='clock';await refresh();
    check(!by('clock-section').hidden&&by('clock-empty').hidden&&by('clock-list').textContent.includes('本机时钟'),'native time');
    check(!by('clock-settings').elements.interval_minutes.disabled,'policy enabled');
    clock.clock_role='calendar';await refresh();
    check(by('clock-list').textContent.includes('日期与日历'),'calendar');
    clock.clock_role='unknown';await refresh();
    check(by('clock-section').hidden,'unverified');
    Object.assign(clock,{clock_role:'clock',clock_view:0,canvas_local:false,weather_local_base:true});await refresh();
    check(!by('clock-section').hidden&&!by('clock-settings').elements.interval_minutes.disabled,'classic restored');
    delete clock.clock_role;clock.weather_local_base=false;
    clock.clock_view=0;clock.clock_example=0;await refresh();
    check(none()&&buttonNamed('读取传感器'),'unknown');
    clock.clock_example=1;clock.clock_busy=true;await refresh();
    check(none(),'busy');
    clock.clock_busy=false;clock.enabled=false;await refresh();
    check(none(),'paused');
    state.displays=[{id:'big',kind:'xl3',enabled:true}];await refresh();
    check(none()&&!buttonNamed('读取传感器'),'large screen');
    check(calls.length===2,'unexpected write');
    clock.enabled=true;state.displays=[];state.qweather.mode='off';await refresh();
    qw('host').value='fixture.qweatherapi.com';qw('lat').value='22.54';qw('lon').value='114.06';
    qw('secret').value='SYNTHETIC_TEST';
    await qw('form').onsubmit(new Event('submit',{cancelable:true}));
    check(calls[2].action==='qweather'&&calls[2].config.lat===2254&&!('id' in calls[2].config),'local weather');
    check(!qw('secret').value,'clear local field');
    state.qweather={mode:'key',host:'fixture.qweatherapi.com',display:'desk',lat:2254,lon:11406,credential:'masked'};
    await refresh();qw('lon').value='121.25';
    await qw('form').onsubmit(new Event('submit',{cancelable:true}));
    check(calls[3].config.keep&&calls[3].config.secret===''&&calls[3].config.lon===12125,'keep key');
    state.qweather.schedule={mode:'slow',current:60,daily:360,alerts:30,start:1380,end:420,floor:180};
    await refresh();
    check(qw('budget').textContent.includes('57'),'estimate');
    check(qw('hourly').value==='0'&&qw('minutely').value==='0','opt in');
    check(qw('air').value==='0'&&qw('est-air').textContent==='仅手动','air opt-in');
    qw('air').value='60';updateBudget();
    check(qw('budget').textContent.includes('76'),'air estimate');
    await qw('once-air').onclick();
    check(calls.pop().config.feed==='air','only air');
    qw('air').value='0';
    qw('hourly').value='60';qw('minutely').value='4';updateBudget();
    check(!qw('plan').checkValidity(),'minimum 5min');
    qw('minutely').value='15';updateBudget();
    check(qw('budget').textContent.includes('143'),'extra feeds');
    qw('hourly').value='0';qw('minutely').value='0';
    qw('policy').value='pause';updateBudget();
    check(qw('budget').textContent.includes('51'),'pause estimate');
    qw('end').value='23:00';updateBudget();
    check(!qw('plan').checkValidity(),'same start/end');
    qw('end').value='08:00';updateBudget();
    await refresh();
    await qw('plan').onsubmit(new Event('submit',{cancelable:true}));
    check(calls[4].action==='qw_schedule'&&calls[4].config.end===480&&!calls[4].config.secret,'schedule only');
    await qw('refresh').onclick();
    check(calls[5].action==='qw_refresh','manual');
    await qw('once-hourly').onclick();
    check(calls.at(-1).action==='qw_refresh'&&calls.at(-1).config.feed==='hourly','only hourly');
    await qw('once-minutely').onclick();
    check(calls.at(-1).config.feed==='minutely','only minutely');
    calls.splice(6);
    state.qweather.manual='queued';await refresh();
    check(qw('refresh').disabled,'coalesce');
    state.displays=[clock];state.vps_configured=state.vps_enabled=false;
    Object.assign(clock,{clock_cloud:false,weather_local_base:true,weather_classic:true,local_only:true});
    clock.clock_config.sync_interval_seconds=7200;
    await refresh();
    check(by('remote').hidden&&by('sync').hidden&&!by('clock-section').hidden,'local clock settings');
    const syncInterval=by('clock-settings').elements.sync_interval_seconds;
    check(syncInterval.value==='7200','load local interval');
    syncInterval.value='3600';await refresh();
    check(syncInterval.value==='3600','preserve unsaved interval');
    const added={...clock,id:'m3-weather-livingroom',clock_view:255,clock_role:'unknown',clock_config:null,weather_local_base:false};
    state.displays.push(added);await refresh();
    check(!by('clock-pending').hidden&&by('clock-pending').textContent.includes(added.id),'first read pending');
    added.status='clock_failed';await refresh();
    check(by('clock-pending').textContent.includes('重试'),'failed read');
    Object.assign(added,{status:'tag_clock',clock_role:'clock',clock_view:0,weather_local_base:true,
      clock_config:{policy:{},sync_interval_seconds:21600}});
    await refresh();
    check(by('clock-pending').hidden&&by('clock-list').children.length===2&&syncInterval.value==='3600','new clock visible');
    by('clock-list').children[1].click();await refresh();
    check(by('clock-display').value===added.id&&syncInterval.value==='21600','select new clock');
    check(by('clock-settings').querySelector('button').textContent.includes(added.id),'target visible');
    by('clock-list').children[0].click();
    Array.from(by('screens').children[1].querySelectorAll('button')).find(b=>b.textContent==='时钟设置').click();
    check(by('clock-display').value===added.id&&location.hash==='#clock','direct link');
    Object.assign(added,{clock_role:'none',clock_view:2,weather_local_base:false});await refresh();
    check(by('clock-list').children.length===1&&by('clock-display').value==='desk','weather leaves list');
    state.displays.pop();await refresh();
    check(!buttonNamed('启用 VPS 整卡')&&buttonNamed('检查天气副本'),'no remote dependency');
    form.elements.id.value='second';form.elements.address.value='AA:BB:CC:DD:EE:FF';
    form.dispatchEvent(new Event('submit',{cancelable:true}));
    check(calls[6].local_only&&calls[6].tag_clock&&calls[6].kind==='m3','local registration');
    state.vps_configured=state.vps_enabled=true;
    clock.local_only=false;
    await refresh();
    check(buttonNamed('启用 VPS 整卡')&&!by('remote').hidden,'add optional remote');
    check(form.elements.scope.value==='local','field templates remain the default after resume');
    clock.weather_local_base=false;clock.clock_cloud=true;
    clock.clock_config.sync_interval_seconds=14400;
    await refresh();
    check(syncInterval.value==='14400','same screen reloaded its VPS policy');
    clock.clock_cloud=false;
    clock.clock_view=2;clock.weather_classic=false;clock.weather_local_base=false;
    await refresh();
    check(!buttonNamed('启用本地独立运行')&&by('clock-section').hidden,'external canvas stays protected');
    Object.assign(clock,{clock_view:0,weather_classic:true,weather_local_base:true,weather_rows:false});
    await refresh();
    buttonNamed('启用经典天气行').click();
    check(calls.at(-1).action==='weather_rows'&&calls.at(-1).enabled&&calls.at(-1).id==='desk','explicit weather rows');
    await refresh();
    state.displays=[{id:'board',kind:'xl3',local_only:true,enabled:true}];
    state.qweather={mode:'off'};await refresh();
    check(!qw('id'),'weather does not target a display');
    form.elements.id.value='board-new';form.elements.kind.value='xl3';form.elements.scope.value='linked';
    form.elements.scope.onchange();
    form.dispatchEvent(new Event('submit',{cancelable:true}));
    check(calls.at(-1).remote_managed&&calls.at(-1).local_only&&!calls.at(-1).tag_clock,'registered local board');
    result.textContent='PASS';
  }catch(error){result.textContent='FAIL '+error.message}
})();
"""


def main():
    chrome=shutil.which('google-chrome') or 'C:/Program Files/Google/Chrome/Application/chrome.exe'
    page=PAGE.replace('<script>','<script>'+MOCK+'</script><script>',1) + '<script>'+TEST+'</script>'
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        path=Path(folder)/'admin.html'
        path.write_text(page,encoding='utf8')
        html=subprocess.check_output([chrome,'--headless','--disable-gpu','--no-first-run',
             '--user-data-dir='+str(Path(folder)/'profile'),'--dump-dom',path.as_uri()],
             stderr=subprocess.DEVNULL,timeout=30).decode('utf8')
        markers=re.findall(r'<samp>(.*?)</samp>',html,re.S)
        if markers!=['PASS']:
            raise AssertionError(markers or 'Missing test result')
    print('S3 clock controls: PASS')


if __name__=='__main__':
    main()

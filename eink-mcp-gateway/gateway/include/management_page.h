#pragma once
#include <Arduino.h>

constexpr char ManagementPage[] PROGMEM = R"eink(
<!doctype html><html lang="zh-CN"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>墨水屏网关</title>
<style>
:root{color-scheme:light;--paper:#f5f2eb;--ink:#1d2523;--muted:#575f57;--line:#dedbd1;--green:#225d4d}
*{box-sizing:border-box}body{margin:0;background:var(--paper);color:var(--ink);font:15px/1.5 system-ui,sans-serif}main{max-width:1000px;margin:auto;padding:32px 20px 55px}header{border-bottom:2px solid var(--ink);display:flex;justify-content:space-between;gap:20px;align-items:center}h1{font-size:clamp(26px,5vw,44px);margin:0 0 16px;letter-spacing:.02em}h2{font-size:18px;margin:0 0 12px}section{margin-top:24px}p{margin:6px 0;color:var(--muted)}button,input,select{font:inherit}button{cursor:pointer;border:1px solid #aaa99e;background:#fffdf8;color:var(--ink);border-radius:6px;padding:7px 11px}button:disabled{opacity:.55;cursor:wait}.primary{background:var(--green);border-color:var(--green);color:white}.system,.card,form{background:#fffdf8;border:1px solid var(--line);border-radius:10px;padding:15px}.system{display:flex;flex-wrap:wrap;gap:10px 28px}.system span{white-space:nowrap}.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,280px),1fr));gap:12px}.card strong{font-size:17px;overflow-wrap:anywhere}.card .buttons{display:flex;flex-wrap:wrap;gap:7px;margin-top:12px}.card.paused{opacity:.7}.tag{color:var(--muted);font-size:13px}.notice{min-height:1.5em;color:var(--green)}form{display:flex;flex-wrap:wrap;align-items:end;gap:12px}label{display:grid;gap:5px;flex:1 1 140px}input,select{width:100%;min-width:0;padding:6px 8px;border:1px solid #bdbcb2;border-radius:4px;background:white;color:var(--ink)}button:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid var(--green);outline-offset:2px}@media(max-width:480px){main{padding:22px 12px}header{gap:8px}}
[hidden]{display:none!important}
#qw-plan{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));align-items:center;gap:12px}
.qw-row{grid-column:1/-1;display:grid;grid-template-columns:1fr 125px 110px 94px;gap:16px;align-items:center;border-bottom:1px solid var(--line);padding-bottom:12px}
.qw-row strong{font-size:16px}.qw-row code{font-size:12px;color:var(--muted);margin-left:10px;overflow-wrap:anywhere}
.qw-row p,.qw-row label{margin:3px 0;font-size:14px}.qw-row small{color:var(--muted)}
.qw-row output,#qw-budget{color:var(--green);font-variant-numeric:tabular-nums}
#qw-budget{grid-column:1/-2;font-weight:600}#qw-outlook{color:var(--green)}
@media(max-width:760px){#qw-plan{grid-template-columns:repeat(2,minmax(0,1fr));padding:12px}.qw-row{grid-template-columns:minmax(96px,1fr) auto auto;gap:8px}.qw-row div{grid-column:1/-1}.qw-row output{font-size:13px}.qw-row button{padding:7px}.qw-row code{display:block;margin:0}#qw-budget,#qw-apply{grid-column:1/-1}}
#lines{border-top:2px solid var(--green);padding-top:16px}
#lines h2{margin:0}.line-head,.line-actions,.line-title{display:flex;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap}
.line-head small,.line-actions small{color:var(--muted)}
#line-preview{margin:14px 0;padding:14px;background:#e4e7df;border:1px solid #ccd2c7;border-radius:10px}
#line-preview canvas{width:100%;max-width:800px;image-rendering:pixelated;display:block;margin:0 auto;background:white}
#line-preview small{display:block;margin:8px auto 0;max-width:800px;color:var(--muted);font-size:12px}
.line-row{padding:14px;background:#fffdf8;border-radius:10px;border:1px solid var(--line);margin-bottom:10px}
.line-title select{width:auto}.line-title strong{margin-right:auto}
.line-row .segments{display:grid;gap:10px;padding-top:10px}
.line-seg{display:grid;align-items:end;grid-template-columns:minmax(100px,1fr) 112px 112px 60px;gap:10px}
.line-seg label{min-width:0;font-size:13px}.line-seg input{font-size:16px}
.line-seg .chars{grid-column:1/-1;display:flex;align-items:center;flex-wrap:wrap;gap:4px;color:var(--muted);font-size:12px}
.chars span{display:inline-flex;align-items:center;gap:6px;padding:2px 6px;border:1px solid #dddcd4;border-radius:4px;background:#f6f5ef;color:var(--ink);font-size:14px}
.chars b{font-size:11px;font-weight:500;color:var(--muted);font-variant-numeric:tabular-nums}
.position{display:grid;grid-template-columns:repeat(auto-fit,minmax(78px,1fr));gap:8px;margin-top:10px}.position label,.position input,.position select{min-width:0;width:100%}#lines .bad{color:#a33b25}#lines .chars .bad{border-color:#c47768}
.line-meter{height:5px;background:#ecebe4;border-radius:4px;overflow:hidden;margin:12px 0 4px}
.line-meter div{height:100%;background:var(--green)}.line-meter div.bad{background:#b74b32}
.line-row small{font-variant-numeric:tabular-nums}.line-actions{margin-top:14px}#lines button:disabled{cursor:not-allowed}
@media(max-width:600px){.line-seg{grid-template-columns:1fr 1fr auto;gap:8px}.line-seg label:first-child{grid-column:1/-1}.line-row{padding:12px}#line-preview{padding:8px}}
#lines{--accent:#176451;--hair:#d2dbd6;--tone:#edf4f0;--red:#b53228;background:#fff;border:1px solid var(--hair);border-radius:14px;overflow:hidden;padding:0;box-shadow:0 8px 30px #233c3010}
#line-body{padding:0}#lines .line-head{padding:15px 18px 8px}#line-hint{font-size:13px;margin:0;padding:0 18px 14px}
#lines button,#lines select{font-size:13px;border-color:var(--hair);background:white;border-radius:7px;min-height:34px}
#lines button:hover:enabled{background:var(--tone);border-color:#8da99c}#lines button.primary{background:#176451;color:white}#lines button.primary:hover{background:#0e493b}
#lines button:disabled{opacity:.45}#lines :is(input,select){font-size:14px}
#line-tools,#line-freeTools,.studio-actions,#line-layers{display:flex;align-items:center;gap:6px;flex-wrap:wrap}
#line-tools{border-block:1px solid var(--hair);padding:10px 14px;background:#fafbf9}#line-tools select{width:auto}
#line-tools .right{margin-left:auto;display:flex;gap:6px;flex-wrap:wrap}
#studio{display:grid;grid-template-columns:minmax(0,1fr) minmax(296px,33%);min-width:0}
#studio>*{min-width:0}
#studio-stage{background:radial-gradient(#cbd6ce 0.7px,transparent .9px) 0 0/14px 14px,#edf1ed;display:flex;flex-direction:column;justify-content:center;min-height:370px;padding:20px 22px;gap:18px}
#line-preview{background:transparent;margin:auto 0;padding:0;border:none;min-width:0}
#line-paper{position:relative;width:100%;max-width:800px;margin:auto;isolation:isolate;outline:none;box-shadow:0 1px 4px #273d3122,0 10px 28px #263e3212;touch-action:none;user-select:none}
#line-paper canvas{max-width:none!important;width:100%;height:auto;display:block;image-rendering:pixelated}
#line-guide{position:absolute;inset:0;pointer-events:none}
#lines #line-paper.grid #line-guide{background:linear-gradient(90deg,#3d765327 1px,transparent 1px),linear-gradient(#3d765327 1px,transparent 1px);background-size:var(--sx) var(--sy)}
#line-halo{position:absolute;outline:1.5px solid #148168;background:#1d9a6b0a;cursor:grab;touch-action:none}
#line-halo.active{cursor:grabbing}
#line-halo i{position:absolute;width:12px;height:12px;transform:translate(-50%,-50%);border:2px solid #176451;border-radius:3px;background:white;box-shadow:0 1px 3px #193a3025}
#line-halo i:after{position:absolute;inset:-5px;content:""}
#line-halo.locked{cursor:pointer}#line-halo.locked i{display:none}
#studio-aside{border-left:1px solid var(--hair);background:white;min-height:0;max-height:620px;overflow:auto}
#line-layers{padding:12px;border-bottom:1px solid var(--hair);max-height:145px;overflow:auto}
#line-layers button{max-width:100%;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;padding:4px 9px}
#lines button[aria-pressed=true]{color:#0e5846;background:#e4f4ec;border-color:#75ad98}
#lines .line-row{margin:0;border:none;border-radius:0;background:white;padding:14px}
#lines .position{grid-template-columns:repeat(3,minmax(0,1fr));font-size:12px;gap:9px}
#lines .position label{min-width:0}#lines .position input,#lines .position select{height:35px}
#lines .line-title{font-size:14px}#lines .line-title select{width:100%}
#lines .line-seg{grid-template-columns:minmax(0,1fr) minmax(0,1fr) auto;gap:6px}
#lines .line-seg label:first-child{grid-column:1/-1}
#lines .line-seg .chars{max-height:76px;overflow:auto}#lines .chars strong{width:100%;font-weight:500}
#lines .studio-actions{padding:0 14px 14px}#lines .studio-actions button{padding:5px 8px}
#lines .line-actions{padding:12px 16px;margin:0;border-top:1px solid var(--hair);font-size:13px}
#line-result{flex:1 1 160px}#line-dims,#line-tip{font-size:12px;color:#476051;letter-spacing:.03em}#line-tip{margin:0}
#line-dims{display:flex;align-items:center;justify-content:space-between;gap:5px;flex-wrap:wrap;font-variant-numeric:tabular-nums}
#line-tip a{color:#385c50}#lines .bad{color:#ac291d}#line-empty{padding:16px;font-size:14px}
@media(max-width:800px){#studio{grid-template-columns:minmax(0,1fr)}#studio-stage{min-height:0;padding:14px 16px;gap:13px}#studio-aside{border-left:0;border-top:1px solid var(--hair);max-height:none}#line-tools .right{margin-left:0}#lines .line-head{padding:12px}#line-hint{padding:0 12px 12px}#line-tools{padding:9px 10px}#line-layers{max-height:110px}#line-halo i{width:14px;height:14px}#lines .line-actions{padding:10px}#line-tip{font-size:11px}#lines .line-head h2{font-size:16px}#lines button{padding:6px 9px}}
#line-halo.thin i[data-dir*=n],#line-halo.thin i[data-dir*=s]{margin-top:-7px}
#line-halo.thin i[data-dir*=s]{margin-top:7px}
#line-halo.narrow i[data-dir*=w]{margin-left:-7px}#line-halo.narrow i[data-dir*=e]{margin-left:7px}
#line-paper:focus-visible{outline:2px solid #579686;outline-offset:6px}
#line-paper.drop{outline:3px dashed var(--accent);outline-offset:6px}
#lines .line-seg .source,#lines .line-seg .field-help{grid-column:1/-1}
#lines .line-seg .field-name{grid-column:1/3}
#lines .line-seg .field-help{color:#486256;overflow-wrap:anywhere}
#lines .line-seg+.line-seg{border-top:1px solid var(--hair);padding-top:10px}
#lines .line-seg .capacity,#lines .line-seg .auto{grid-column:1/-1}
#lines .line-seg .auto{display:flex;align-items:center;gap:6px}
#lines .auto input{width:16px;height:16px;accent-color:#176451}
#lines .capacity{padding:5px 7px;background:#edf4f0;color:#175843;border-radius:5px;font-size:12px}
#lines input:disabled{background:#f0f2ee;color:#466457}
#line-library{margin:10px 0;background:#fffdf8;border:1px solid var(--line);padding:10px 13px;border-radius:8px}
#line-library summary{font-weight:bold;color:var(--green);cursor:pointer}
#lib-tabs{display:flex;gap:6px;flex-wrap:wrap;margin:10px 0}
#lib-tabs button{padding:7px 14px;border-radius:999px;font-size:13px}
#lines #lib-tabs button[aria-pressed=true],#lines #lib-tabs button[aria-pressed=true]:hover:enabled{background:var(--green);border-color:var(--green);color:white}
#lib-subtabs{display:flex;gap:5px;flex-wrap:wrap;margin:0 0 10px}
#lib-subtabs button{padding:4px 10px;border-radius:999px;font-size:12px;min-height:28px}
#lines #lib-subtabs button[aria-pressed=true],#lines #lib-subtabs button[aria-pressed=true]:hover:enabled{background:#1d3b32;border-color:#1d3b32;color:white}
#line-cards,.lib-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,202px),1fr));gap:10px;margin:12px 0}
#line-cards button,.lib-grid button{text-align:left;display:grid;grid-template-columns:1fr auto;align-items:center;gap:6px;padding:8px;min-width:0;overflow:hidden}
#line-cards button:hover,.lib-grid button:hover{border-color:var(--green);background:#f0f6ef}
#line-cards canvas,.lib-grid canvas{grid-column:1/-1;width:100%;image-rendering:pixelated;display:block;border:1px solid #eee}
#line-cards small,.lib-grid small{color:var(--muted);font-size:12px}
#line-cards strong,.lib-grid strong{font-size:14px}
.style-box,.seg-style{grid-column:1/-1;margin-top:4px;border:1px dashed var(--line);border-radius:6px;padding:6px 8px;background:#faf9f4}
.style-box summary,.seg-style summary{cursor:pointer;font-size:12px;color:var(--green);font-weight:bold}
.style-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:6px;margin-top:6px}
.style-grid label{display:grid;gap:2px;font-size:12px}
.line-seg .source-detail,.line-seg .field-purpose,.line-seg .field-name{grid-column:1/-1;min-width:0}.line-seg select{max-width:100%}
#line-library[open]~*{display:none!important}
#line-library{border:0;margin:0;padding:10px 16px 16px}
#line-library summary{padding:4px 0}
#line-library p,#line-library small{font-size:13px;color:var(--muted)}
#line-library .lib-row,.mine-row{display:flex;align-items:center;flex-wrap:wrap;gap:8px;margin:8px 0}
.mine-row button:first-child{flex:1;text-align:left;overflow-wrap:anywhere}
#line-cards button{overflow:hidden}#line-cards canvas{display:block;border:1px solid #eee}
#line-cards strong{font-size:14px}#line-cards small{font-size:12px}
#line-result{margin:0}#line-new{width:100%}#line-tools #line-blank{color:#a4352c}
#pages{display:flex;gap:5px;flex-wrap:wrap;margin:14px 0}
#pages a{text-decoration:none;font-size:14px;padding:8px 12px;color:var(--green);border-radius:7px}
#pages a[aria-current]{background:var(--green);color:white}
.off-page{display:none!important}
#clock-list{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,235px),1fr));gap:10px;margin:10px 0 14px}
#clock-list button{display:grid;text-align:left;gap:4px;padding:12px;overflow-wrap:anywhere;min-width:0}
#clock-list button[aria-pressed=true]{border-color:var(--green);background:#edf4f0;box-shadow:inset 3px 0 var(--green)}
#clock-list small{color:#486256}
#clock-use,#clock-pending,#clock-settings button{overflow-wrap:anywhere;min-width:0}
#clock-use{margin:0 0 12px}
#template-home select{max-width:100%;width:auto}
#template-home .buttons{display:flex;align-items:center;flex-wrap:wrap;gap:8px}
#fields-page .card{margin-top:10px;overflow-wrap:anywhere}
@media(max-width:560px){#line-cards,.lib-grid{grid-template-columns:repeat(2,minmax(0,1fr))}#line-cards button,.lib-grid button{grid-template-columns:1fr}#line-cards small,.lib-grid small{display:none}#pages a{padding:7px 9px}#line-result{flex-basis:100%}}
#pictures{--edge:#cfd6cd}.pic-head{display:flex;align-items:center;gap:9px;flex-wrap:wrap;margin:9px 0}.pic-head h2,.pic-head strong{margin:0 auto 0 0}.pic-head select{flex:1;min-width:156px}.pic-head button{font-size:14px}
#pic-grid{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px;margin:16px 0}
.pic-editor{display:grid;grid-template-columns:minmax(0,1.55fr) minmax(250px,1fr);gap:22px;margin-bottom:16px}
#pic-drop{position:relative;background:#ebece5;border:1px dashed #a8b6aa;display:grid;place-items:center;overflow:hidden;border-radius:6px}
#pic-paper{display:block;touch-action:none;width:100%;height:auto;image-rendering:pixelated;cursor:grab}
#pic-paper:active{cursor:grabbing}#pic-pick{position:absolute;background:#fff}
.pic-settings{display:grid;gap:10px;align-content:start;min-width:0}.pic-settings label{font-size:14px;min-width:0;display:block}.pic-settings output{color:var(--green);float:right;font-variant-numeric:tabular-nums}.pic-settings input[type=range]{display:block;accent-color:var(--green);padding:0;margin:7px 0}
.pic-pair{display:grid;grid-template-columns:1fr 1fr;gap:10px}
#pic-msg{position:sticky;bottom:8px;background:var(--paper);font-weight:600;white-space:pre-wrap}
#pic-msg:not(:empty){border:1px solid var(--edge);border-radius:8px;padding:10px;background:white}
@media(max-width:730px){.pic-editor{grid-template-columns:100%;gap:5px;padding:12px}#pic-grid{grid-template-columns:repeat(2,minmax(0,1fr))}#pictures button{font-size:13px}#pic-grid .mini button{font-size:12px}}
footer.site-credit{margin:24px 0 0;padding-top:12px;border-top:1px solid rgba(0,0,0,.1);font-size:12px;color:#596866;text-align:center}footer.site-credit a{color:inherit;text-decoration:underline;text-underline-offset:2px}
</style></head><body><main>
<header><h1>墨水屏网关</h1><button id="sync" type="button">立即同步</button></header>
<nav id="pages" aria-label="网关功能"><a href="#devices">屏幕</a><a href="#templates">模板管理</a><a href="#pictures">图片管理</a><a href="#fields">字段管理</a><a href="#weather">本地天气</a><a href="#clock">时钟</a><a href="#system-page">网关设置</a></nav>
<section><div class="system" id="system" aria-live="polite">正在读取网关状态</div><p class="notice" id="message" role="status"></p></section>
<details id="diagnostics" hidden><summary>本次启动后的运行统计</summary>
<div id="run-stats"></div>
<small>响应流量只统计实际读到的和风 HTTP 200 正文。整卡用时从提交计至网关确认，重连时包含等待时间。重启后统计清零。</small></details>
<section><h2>屏幕</h2><div id="screens" class="cards"></div>
<button type="button" id="measure">扫描蓝牙信号</button>
<small>每次连接及空闲时约每 5 分钟采样。读数越接近 0，信号越强。扫描不会刷屏。</small></section>
<section id="fields-page"><h2>字段管理</h2>
<p>本机字段由这台网关保存。全局字段可供多台网关和 Muse 共用，创建时由 VPS 检查重名。固定文字、天气和两种字段可放在同一行。</p>
<form id="field-edit">
<label>来源<select id="field-scope"><option value="local">本机字段</option><option value="global">全局字段</option></select></label>
<label>字段 ID<input required id="field-key" maxlength="58" pattern="[a-z0-9][a-z0-9_\-]*" placeholder="study_next"></label>
<label>用途备注<input required id="field-purpose" maxlength="120" placeholder="下一节课"></label>
<label>上限（字符）<input type="number" id="field-max" required min="1" max="80" value="24"></label>
<label>内容<input id="field-text" maxlength="80"></label>
<button class="primary" id="field-submit">创建字段</button><button type="button" id="field-reset">重置</button></form>
<p id="field-result" role="status"></p>
<h3>本机字段</h3><div id="field-local"></div>
<h3>全局字段</h3><button id="field-read">读取全局字段</button><div id="field-global"></div>
</section>
<section id="pictures">
<div class="pic-head"><h2>屏幕相册</h2><select id="pic-target" aria-label="选择屏幕"></select><button id="pic-detect">读取屏幕相册</button></div>
<p id="pic-device"></p>
<div id="pic-player" class="card" hidden>
 <div class="pic-head"><strong id="pic-count"></strong><span id="pic-slots"></span></div>
 <div id="pic-grid"></div>
 <p class="tag">点选编号写入或替换。图片保存在屏幕 Flash 中，按编号离线轮播。此协议只能读取占用状态，不能回读缩略图。</p>
 <div class="pic-head"><label>间隔（分钟）<input id="pic-min" type="number" min="1" max="1440" value="30"></label>
 <button id="pic-play">开始轮播</button><button id="pic-stop">停止轮播</button><button id="pic-remove">删除选中图片</button></div>
 <p class="tag">红色变化会触发三色全刷，建议间隔至少 30 分钟。</p>
</div>
<p role="status" class="notice" id="pic-msg"></p>
<details id="pic-import" hidden><summary>导入升级前的图片</summary><p>选择旧点阵可下载 PNG、直接显示或另存到屏幕。原文件保持不变。</p><div id="pic-old" class="pic-head"></div></details>
<div class="card pic-editor">
 <div>
  <div class="pic-head"><strong id="pic-title">添加图片</strong><button id="pic-reset">重置裁切</button></div>
  <div id="pic-drop">
   <canvas id="pic-paper" width="400" height="300" aria-label="图片预览，拖动调整裁切位置" tabindex="0"></canvas>
   <button id="pic-pick">选择或拖入图片</button>
  </div>
  <div class="pic-head"><button id="pic-browse">选择图片</button><button id="pic-turn">顺时针旋转</button><button id="pic-view">查看原图</button><button id="pic-download">下载 PNG</button></div>
  <input id="pic-file" type="file" accept="image/jpeg,image/png,image/webp,image/bmp" hidden>
  <p id="pic-info" class="tag">支持 JPG、PNG、WebP、BMP</p>
 </div>
 <div class="pic-settings">
  <input id="pic-name" type="hidden">
  <div class="pic-pair">
  <label>构图<select id="pic-fit"><option value="cover">铺满裁切</option><option value="contain">完整留白</option></select></label>
  <label>颜色<select id="pic-mode"><option value="bwr">黑白红</option><option value="bw">黑白</option></select></label>
  </div>
  <label>色彩抖动<select id="pic-dither"><option value="fs">误差扩散 · 照片</option><option value="bayer">有序抖动 · 插画</option><option value="none">无抖动 · 文字与线稿</option></select></label>
  <label>缩放 <output id="val-zoom"></output><input type="range" id="pic-zoom" min="100" max="500" value="100"></label>
  <label>亮度 <output id="val-light"></output><input type="range" id="pic-light" min="-100" max="100" value="0"></label>
  <label>对比度 <output id="val-contrast"></output><input type="range" id="pic-contrast" min="40" max="240" value="100"></label>
  <label>红色灵敏度 <output id="val-red"></output><input type="range" id="pic-red" min="0" max="100" value="50"></label>
  <div class="pic-head"><button class="primary" id="pic-send">写入屏幕相册</button><button id="pic-apply">直接显示单图</button></div>
  <p class="tag">裁切与抖动在浏览器内完成。直接显示会替换当前模板，不占相册位置。</p>
 </div>
</div>
</section>
<section id="template-home"><h2>模板管理</h2>
<div class="buttons"><select id="template-target" aria-label="选择屏幕或分辨率"></select><button id="template-open" type="button">打开模板列表</button></div>
<p>选屏幕可直接应用。也可以按分辨率设计，保存到这台网关的模板库。</p></section>
<section id="lines" hidden>
<div class="line-head"><h2 id="line-title">模板编辑器</h2><button type="button" id="line-close">关闭</button></div>
<p id="line-hint"></p><div class="buttons" id="line-draft" hidden></div>
<div id="line-body" hidden>
<p id="line-time" style="margin:0 18px 12px;font-size:13px" hidden></p>
<details id="line-library"><summary>模板列表</summary>
<div class="lib-row" id="line-copies" hidden></div>
<div class="lib-row"><button id="line-current">继续编辑当前画面</button><small id="line-share"></small></div>
<div id="lib-tabs" role="tablist" aria-label="模板分类"><button type="button" data-tab="pro" aria-pressed="true">经典模板</button><button type="button" data-tab="lite" aria-pressed="false">精简模板</button><button type="button" data-tab="mine" aria-pressed="false">自定义模板</button></div>
<div id="lib-subtabs" role="group" aria-label="经典模板子分类"></div>
<p id="lib-note">选择模板后可编辑和预览。缩略图使用示例数据，保存到模板库不会刷屏。</p>
<div id="line-pro" class="lib-grid"></div>
<div id="line-cards" class="lib-grid" hidden></div>
<div id="line-mine" hidden></div>
<div id="line-exchange" hidden>
<div class="lib-row"><button id="line-browse">浏览共享版本</button><button id="line-publish">发布当前草稿</button></div>
<small id="line-exchange-note">仅共享布局、固定文字和字段 ID。下载只打开草稿。</small>
<div id="line-versions"></div></div>
<button id="line-new" class="primary">＋ 自定义模板</button>
</details>
<div class="line-actions"><p role="status" id="line-result"></p><button type="button" id="line-fix-weather" hidden>开启所需天气接口</button><button type="button" id="line-reload">重新读取</button><button id="line-store">保存为模板</button><button type="button" id="line-force" hidden>强制应用模板</button><button id="line-save" class="primary" type="button">应用到此屏</button></div>
<div id="line-tools">
<button type="button" id="line-mode">自由画布</button>
<div id="line-freeTools"><select id="line-kind" aria-label="组件类型"></select>
<button type="button" id="line-add" class="primary">＋ 添加</button>
<button id="line-undo" title="撤销 Ctrl+Z">↶ 撤销</button><button id="line-redo" title="重做 Ctrl+Y">↷ 重做</button></div>
<div class="right"><button id="line-blank">清空当前画布</button><button id="line-import">导入</button><button id="line-export">导出模板</button><button id="line-native">导出到全功能标签</button></div>
<input type="file" accept=".json,application/json" hidden id="line-file"></div>
<div id="studio">
<div id="studio-stage">
<div id="line-dims"><strong id="line-size"></strong><span id="line-xy"></span><button id="line-grid" aria-pressed="false">网格</button></div>
<div id="line-preview"><div id="line-paper" tabindex="0" role="group" aria-label="墨水屏画布，方向键移动所选组件"><canvas width="212" height="104" aria-label="模板点阵预览"></canvas><div id="line-guide"></div><div id="line-halo" hidden></div></div></div>
<div id="line-tip"><div id="line-help"></div><a href="/clock-font-license12" target="_blank" rel="noopener">缝合像素 12</a> · <a href="/clock-font-license" target="_blank" rel="noopener">正格点黑 16</a> · <span>DIN / Round 几何数字</span></div>
</div>
<div id="studio-aside">
<div id="line-layers" aria-label="画布组件"></div>
<p id="line-empty" hidden>选择画布上的组件，或从上方添加新组件。</p>
<div id="line-rows"></div>
<div class="studio-actions" id="line-ops"><button id="line-copy">复制</button><button id="line-up">上移一层</button><button id="line-down">下移一层</button><button id="line-fit">贴合文字</button></div>
</div></div>

</div></section>
<section id="weather" hidden><h2>本地天气</h2>
<p id="weather-summary"></p>
<div id="qw-controls" hidden>
<h3>天气更新频率</h3>
<form id="qw-plan" class="grid">
<div class="qw-row"><div><strong>天气实况</strong><code>/weather/v1/current</code>
<p>当前气温、天气现象与图标、体感、湿度、紫外线指数、风向和风力。</p><small id="qw-state-current"></small></div>
<label>间隔（分钟）<input type="number" id="qw-current" aria-label="天气实况间隔（分钟）" required min="1" max="1440"></label>
<output id="qw-est-current"></output><button type="button" id="qw-once-current" aria-label="只查天气实况">单次查询</button></div>
<div class="qw-row"><div><strong>五日预报</strong><code>/weather/v1/daily</code>
<p>今天至第 5 天的日期、最高与最低气温、白天天气、图标、白天降水概率和日出日落时间。用于天气板右栏、左栏降水概率和仪表盘日出日落。</p><small id="qw-state-daily"></small></div>
<label>间隔（分钟）<input type="number" id="qw-daily" aria-label="五日预报间隔（分钟）" required min="1" max="1440"></label>
<output id="qw-est-daily"></output><button type="button" id="qw-once-daily" aria-label="只查五日预报">单次查询</button></div>
<div class="qw-row"><div><strong>气象预警</strong><code>/weatheralert/v1/current</code>
<p>当前优先级最高的预警名称及颜色等级。无预警时可留空或改显风况。</p><small id="qw-state-alerts"></small></div>
<label>间隔（分钟）<input type="number" id="qw-alerts" aria-label="气象预警间隔（分钟）" required min="1" max="1440"></label>
<output id="qw-est-alerts"></output><button type="button" id="qw-once-alerts" aria-label="只查气象预警">单次查询</button></div>
<div class="qw-row"><div><strong>逐小时降水概率</strong><code>/weather/v1/hourly</code>
<p>一次取 12 小时，提供最近 6 个时段的时间和降水概率。天气板左栏优先显示首个有效时段。可填 60 分钟，填 0 仅手动。</p><small id="qw-state-hourly"></small></div>
<label>间隔（分钟）<input type="number" id="qw-hourly" aria-label="逐小时降水概率间隔（分钟）" required min="0" max="1440"></label>
<output id="qw-est-hourly"></output><button type="button" id="qw-once-hourly" aria-label="只查逐小时降水概率">单次查询</button></div>
<div class="qw-row"><div><strong>临近降水</strong><code>/v7/minutely/5m</code>
<p>中国地区未来 2 小时，每 5 分钟一格。根据降水量估算雨雪开始或停止的时间。可填 15 分钟，填 0 仅手动。</p><small id="qw-state-minutely"></small></div>
<label>间隔（分钟）<input type="number" id="qw-minutely" aria-label="临近降水间隔（分钟）" required min="0" max="1440"></label>
<output id="qw-est-minutely"></output><button type="button" id="qw-once-minutely" aria-label="只查临近降水">单次查询</button></div>
<div class="qw-row"><div><strong>空气质量</strong><code>/airquality/v1/current</code>
<p>中国标准空气质量指数（AQI）。天气板小屏在天气旁、大屏在底行显示。可填 60 分钟，填 0 仅手动。</p><small id="qw-state-air"></small></div>
<label>间隔（分钟）<input type="number" id="qw-air" aria-label="空气质量间隔（分钟）" required min="0" max="1440"></label>
<output id="qw-est-air"></output><button type="button" id="qw-once-air" aria-label="只查空气质量">单次查询</button></div>
<label>自动更新<select id="qw-policy"><option value="normal">全天照常</option><option value="slow">闲时降频</option><option value="pause">闲时暂停</option><option value="manual">仅手动</option></select></label>
<label>闲时开始<input type="time" id="qw-start" required></label>
<label>闲时结束<input type="time" id="qw-end" required></label>
<label>闲时最短间隔（分钟）<input type="number" id="qw-floor" min="1" max="1440" required></label>
<p id="qw-budget" aria-live="polite"></p><button type="submit" id="qw-apply" class="primary strong">保存频率</button>
</form>
<small>每个接口一次查询，所有屏幕共享。逐小时、临近降水和空气质量默认仅手动。按网关当地时间，可跨午夜。闲时策略也影响预警。手动、重试和数据到期另计。保存频率不会改动凭据。</small>
<p><button type="button" id="qw-refresh">更新实况、五日预报和预警</button> <span id="qw-progress" role="status"></span></p>
<p id="qw-outlook"></p>
<p id="qw-result" role="status"></p>
</div>
<details><summary>编辑和风天气配置</summary>
<p>当前为局域网 HTTP，凭据会明文传输。请在可信网络下使用。S3 直接请求和风天气，本机填写的密钥不会上传。启用远程管理时，VPS 新下发的配置可覆盖本地设置。</p>
<form id="qw-form" autocomplete="off">
<label>认证方式<select id="qw-mode"><option value="key">API Key</option><option value="jwt">JWT · Ed25519</option><option value="off">停用并删除配置</option></select></label>
<label>专属 API Host<input id="qw-host" placeholder="控制台分配的域名" spellcheck="false"></label>
<label>纬度（北纬为正）<input id="qw-lat" type="number" min="-90" max="90" step="any" placeholder="例如 22.54"></label>
<label>经度（东经为正）<input id="qw-lon" type="number" min="-180" max="180" step="any" placeholder="例如 114.06"></label>
<label>开发者 ID<input id="qw-iss" placeholder="Q 开头的 10 位 ID"></label>
<label>项目 ID<input id="qw-sub"></label>
<label>JWT 凭据 ID<input id="qw-kid"></label>
<label><span id="qw-label">API Key</span><input id="qw-secret" type="password" autocomplete="new-password" spellcheck="false"></label>
<label>或选择 Ed25519 私钥文件（未加密的 PKCS#8 PEM）<input id="qw-pem" type="file" accept=".pem,.key"></label>
<button id="qw-save" type="submit" class="primary strong">保存天气配置</button>
</form>
<small>整台网关共用一份天气。即使没有屏幕，也按上方频率更新。经典时钟可在屏幕卡片启用三行天气，模板可单独选用天气字段。</small>
<p id="qw-feedback" role="status"></p>
</details>
</section>
<section id="remote" hidden><h2>VPS 附加服务</h2>
<button id="vps-toggle" type="button"></button>
<a id="template-manager" target="_blank" rel="noopener noreferrer">模板、槽位和预览</a>
<p>暂停连接会停止集中管理、心跳和远程内容更新。本地天气与独立时钟继续运行。</p></section>
<section id="clock-pending" hidden></section>
<section id="clock-empty" hidden><h2>暂无使用本机时间的屏幕</h2>
<p>选择默认时钟，或在自由画布中添加时间、日期、月历等组件。应用成功后，屏幕会自动出现在这里。</p>
<p>纯天气板保留原来的时钟设置。手动校时、温度和电压仍在屏幕页。</p>
<a href="#templates">选择模板</a> · <a href="#devices">查看屏幕</a></section>
<section id="clock-section" hidden><h2>时钟与日历</h2>
<div id="clock-list" role="group" aria-label="选择时钟"></div>
<p id="clock-use"></p><form id="clock-settings">
<input type="hidden" name="display_id" id="clock-display">
<label>校时间隔（秒）<input name="sync_interval_seconds" type="number" min="60" max="604800" required></label>
<label>传感器采样间隔（秒）<input name="telemetry_interval_seconds" type="number" min="60" max="604800" required></label>
<label>自主刷新<select name="autonomous_enabled"><option value="true">启用</option><option value="false">暂停</option></select></label>
<label>刷新间隔（分钟）<input name="interval_minutes" type="number" min="1" max="60" required></label>
<label>全刷间隔（分钟）<input name="full_interval_minutes" type="number" min="1" max="1440" required></label>
<label>最多连续局刷次数<input name="max_partials" type="number" min="0" max="1440" required></label>
<label>夜间计划<select name="night_enabled"><option value="false">关闭</option><option value="true">启用</option></select></label>
<label>夜间开始（时）<input name="night_start_hour" type="number" min="0" max="23" required></label>
<label>夜间结束（时）<input name="night_end_hour" type="number" min="0" max="23" required></label>
<label>夜间间隔（分钟）<input name="night_interval_minutes" type="number" min="1" max="60" required></label>
<label>温度保护<select name="temp_guard"><option value="true">启用</option><option value="false">关闭</option></select></label>
<label>局刷最低温度（°C）<input name="min_temp" type="number" min="-40" max="84" required></label>
<label>局刷最高温度（°C）<input name="max_temp" type="number" min="-39" max="85" required></label>
<button class="primary" type="submit">保存时钟设置</button>
</form></section>
<section id="remote-settings"><h2>远程画面刷新设置</h2><form id="settings">
<label>23:00–07:00<select name="night"><option value="hourly">只在整点刷屏</option><option value="normal">照常刷新</option></select></label>
<label>内容轮询间隔（秒）<input name="seconds" type="number" min="15" max="60" required value="30"></label>
<label>4.2 寸提示灯<select name="led"><option value="on">按 VPS 指令</option><option value="off">关闭</option></select></label>
<button class="primary" type="submit">保存设置</button>
</form></section>
<section><h2>附近设备</h2><button id="scan" type="button">扫描蓝牙</button><div id="nearby" class="cards"></div></section>
<section><h2>网关固件</h2><form id="ota">
<label>ESP32-S3 镜像<input type="file" name="firmware" accept=".bin" required></label>
<button type="submit">上传并重启</button></form></section>
<section><h2>板载灯测试</h2><div id="led-tests"></div></section>
<section><h2>添加或修改屏幕</h2><form id="form">
<label>屏幕 ID（名称）<input name="id" required pattern="[a-z0-9][a-z0-9\-]{0,63}" placeholder="desk-xl3" maxlength="64"></label>
<label>蓝牙地址<input name="address" required pattern="([A-Fa-f0-9]{2}:){5}[A-Fa-f0-9]{2}" placeholder="AA:BB:CC:DD:EE:FF" maxlength="17"></label>
<label>屏幕尺寸<select name="kind"><option value="m3">2.13 寸 · 低分 / 高分</option><option value="xl3">4.2 寸 · 400×300</option></select></label>
<label>2.13 寸固件<select name="tag_clock"><option value="true">全功能固件 · 自动识别分辨率</option><option value="false">旧版整帧 · 212×104</option></select></label>
<label>画面来源<select name="scope"><option value="local">按模板字段更新</option><option value="linked">按模板字段更新并上报设备</option><option value="remote">兼容模式 · 接收 VPS 整图</option></select></label>
<label>4.2 寸传输<select name="path"><option value="auto">自动选择</option><option value="ram">直写屏幕 RAM</option></select></label>
<button class="primary" type="submit">保存屏幕</button>
<button id="cancel-edit" type="button" hidden>取消编辑</button>
<small id="edit-info" role="status"></small>
</form></section>
<footer class="site-credit">© 2026 chx818 · <a href="https://github.com/chx818/openeink-stack" target="_blank" rel="noopener noreferrer">OpenEink Stack</a> · GPL-3.0-or-later</footer>
</main>
<dialog id="om-dialog" style="max-width:min(92vw,410px);border:1px solid #a8b8ba;border-radius:14px;padding:20px">
<form id="om-form"><h2 id="om-title">局刷策略</h2>
<label>智控 OM6626 · 本屏所有模板<select id="om-choice"><option value="0">原局刷 · 约 0.53 秒，易叠影</option>
<option value="1">C1 多阶段 · 约 1.97 秒（实验）</option>
<option value="2">C2 多阶段 · 约 2.33 秒（实验）</option>
<option value="3">仅三色全刷 · 约 25–33 秒</option>
<option value="4" disabled hidden>INV_PASS · ⚠ 可能加速屏幕老化、缩短寿命</option>
</select></label>
<small id="om42-note" hidden>大屏 C2 单次实测残影较轻。自定义波形未经长期寿命验证。时间为提交到回执，不含传图。</small>
<small>仅修改此屏的刷新方式，切换模板后继续生效。红色变化仍需全刷。仅全刷适合低频内容。</small>
<p id="om-warning" hidden style="color:#a32b18">⚠ INV_PASS 会额外翻转像素，可能加速屏幕老化、缩短寿命，也可能留下灰影。旧固件仅在经典时钟执行反相，其他模板按 C1 运行。</p>
<div class="buttons"><button type="button" id="om-cancel">取消</button><button class="primary" type="submit">应用到本屏</button></div>
</form></dialog><script>
const by=id=>document.getElementById(id);
const el=(tag,text)=>{const n=document.createElement(tag);n.textContent=text;return n};
let token='', sending=false, settingsLoaded=false, clockRows=[], clockLoaded='',remoteEnabled=true,remoteConfigured=true;
const detail={waiting:'等待画面',applied:'已提交',refresh_failed:'刷新失败',download_failed:'下载失败',clock:'时钟',downloading:'下载中',refreshing:'刷新中',tag_clock:'标签运行正常',clock_syncing:'正在读取时钟',clock_failed:'时钟连接或刷新失败'};
detail.clock_protected='时钟内容已变化，已停止写入';
function clockProtection(card,d){
  if(d.clock_confirming){card.append(el('p','提交回执尚未确认，网关将自动重新读取状态。请先等待核对完成。'));return}
  const view=['经典时钟','月历','自定义画布','日历时钟'][d.clock_view]||'尚未确认布局';
  const sample=['',d.clock_pinned?'测试前的卡片':'固件初始卡片','模拟天气','模拟天气与测试预警'][d.clock_example];
  const mode=d.clock_busy?'标签正在接收数据':d.canvas_local?'本地独立运行 · 自由画布':d.weather_local_base?'本地独立运行 · 按模板更新':d.clock_cloud?(!remoteEnabled?'远程连接已暂停 · 保留本地副本':d.local_weather?'S3 管理天气，VPS 管理底部两行和策略':'VPS 管理整卡和策略'):
    sample?'本地保护 · '+sample:d.clock_resume?'已暂停 VPS 下发':'只读保护 · 未匹配可写卡片';
  card.append(el('p',view+' · '+mode));
  if(!d.enabled||!d.clock_snapshot||d.clock_busy||d.clock_view!==0)return;
  const actions=el('div','');actions.className='buttons';
  const add=(label,op,description)=>actions.append(button(label,()=>{
    if(confirm(d.id+' · '+description))action({action:op,id:d.id,clock_snapshot:d.clock_snapshot});
  }));
  if(d.weather_classic&&!d.weather_local_base&&(sample||d.clock_cloud||d.clock_recheck||d.local_only))
    add('启用本地独立运行','clock_weather','核对当前画面后可独立管理各区域内容和时钟策略。');
  if(d.weather_classic&&(d.clock_cloud||d.weather_local_base))actions.append(button('检查天气副本',()=>
    action({action:'clock_check',id:d.id,clock_snapshot:d.clock_snapshot})));
  if(!d.line_edited&&d.weather_classic&&(d.clock_cloud||d.weather_local_base))actions.append(button(d.weather_rows?'暂停经典天气行':'启用经典天气行',()=>{
    if(confirm(d.id+' · '+(d.weather_rows?'暂停经典天气行，VPS 整卡可能恢复原内容。':'使用本机天气更新经典模板中的天气行。')+'自定义天气字段不受影响。'))
      action({action:'weather_rows',id:d.id,enabled:!d.weather_rows,clock_snapshot:d.clock_snapshot});
  }));
  if(d.clock_cloud)add('暂停整卡下发','clock_local','暂停 VPS 卡片和标签策略更新。匹配的经典卡片会在网关保存一份用于恢复。');
  else {
    if(sample&&!d.weather_local_base&&d.clock_width===212){
      card.append(el('p','模拟数据只改右侧三行。提交后会全刷，底部两行保留。'));
      if(d.clock_example!==2)add(d.clock_example===3?'解除测试预警':'模拟天气','clock_demo','全刷模拟天气，多云 23°C、16~23°C、东北风3级。');
      if(d.clock_example!==3)add('模拟预警','clock_warn','全刷模拟天气，第三行显示“测试预警”。');
      if(d.clock_example!==1)add('恢复测试前三行','clock_restore','全刷恢复测试前的三行，底部两行不动。');
    }
    if(remoteEnabled&&!d.local_only){
      if(sample||d.clock_resume||d.weather_local_base)add('启用 VPS 整卡','clock_cloud','允许 VPS 替换卡片和标签刷新策略。本地天气启用时保留右侧天气。');
      else if(d.clock_recheck)add('核对并恢复天气同步','clock_cloud','仅在完整天气卡片与本机副本匹配时，恢复天气、底部两行和策略更新。');
    }
  }
  card.append(actions);
}
const clockKind=d=>d.clock_role||(d.clock_view===0&&(d.weather_local_base||d.clock_cloud)?'clock':'unknown');
const clockTitle=d=>clockKind(d)==='calendar'?'日期与日历':'本机时钟';
const clockWritable=d=>!d.clock_busy&&!d.clock_confirming&&(d.om_clock_settings||d.weather_local_base||d.canvas_local&&!d.canvas_missing||remoteEnabled&&d.clock_cloud);
const clockKey=d=>[d.id,clockKind(d),!!d.canvas_local,!!d.weather_local_base,!!clockWritable(d)].join('|');
function selectClock(id){
  const d=clockRows.find(r=>r.id===id);
  if(!d)return;
  by('clock-display').value=id;
  for(const b of by('clock-list').children)b.setAttribute('aria-pressed',String(b.dataset.id===id));
  if(clockLoaded!==clockKey(d))fillClock();

}
function renderClocks(displays){
  const waiting=displays.filter(d=>d.tag_clock&&d.enabled&&d.clock_view===255);
  const pending=by('clock-pending');
  pending.hidden=!waiting.length;
  pending.replaceChildren(...waiting.map(d=>el('p',d.id+(d.status==='clock_failed'?' · 未能读取标签，请在屏幕页重试':' · 正在通过蓝牙识别模板…'))));
  clockRows=displays.filter(d=>d.tag_clock&&d.enabled&&['clock','calendar'].includes(clockKind(d))&&d.clock_config?.policy);
  by('clock-section').hidden=!clockRows.length;
  by('clock-empty').hidden=!!(clockRows.length||waiting.length);
  const selected=by('clock-display').value,list=by('clock-list');
  const rows=clockRows.map(d=>[d.id,clockTitle(d)+' · '+(clockWritable(d)?d.clock_cloud?'VPS 策略':'本地策略':'只读'),
    [d.clock_width&&d.clock_height?d.clock_width+' × '+d.clock_height:'',d.address?.slice(-5),'校时 '+time(d.clock_last_sync)].filter(Boolean).join(' · ')]);
  const key=JSON.stringify(rows);
  if(list.dataset.key!==key){
    list.dataset.key=key;
    list.replaceChildren(...rows.map(([id,title,info])=>{
      const b=button('',()=>selectClock(id));b.dataset.id=id;
      b.append(el('strong',id),el('small',title),el('small',info));return b;
    }));
  }
  if(!clockRows.length){clockLoaded='';by('clock-display').value='';return}
  selectClock(clockRows.some(d=>d.id===selected)?selected:clockRows[0].id);
}
function fillClock(){const id=by('clock-display').value,d=clockRows.find(d=>d.id===id);if(!d?.clock_config?.policy)return;
  const f=by('clock-settings').elements,c=d.clock_config,p=c.policy;
  Object.entries({...p,sync_interval_seconds:c.sync_interval_seconds||21600,telemetry_interval_seconds:c.telemetry_interval_seconds||1800}).forEach(([k,v])=>{if(f[k])f[k].value=String(v)});
  const writable=clockWritable(d);
  for(const control of f)if(control!==by('clock-display'))control.disabled=!writable;
  by('clock-settings').querySelector('button').textContent=writable?'保存设置 · '+d.id:'只读 · '+d.id;
  by('clock-use').textContent=(clockKind(d)==='calendar'?'日期组件由标签按本机日期更新。':'标签自行走时，无需网关逐分钟下发。')+
    (writable?(d.clock_cloud?'当前沿用 VPS 时钟策略。':'设置保存在网关，切换到纯天气模板后保留。'):'当前只读，请在屏幕页核对连接和管理状态。');
  clockLoaded=clockKey(d);
}
function button(text,fn){const b=el('button',text);b.type='button';b.onclick=fn;return b}
function time(ts){return ts?new Date(ts*1000).toLocaleTimeString():'—'}
function bleLabel(d){
  const r=d.ble_rssi;
  if(!Number.isInteger(r)||r>=0||r< -127)return '蓝牙 · 暂无读数';
  const at=d.ble_rssi_at;
  const age=Date.now()/1000-at;
  const source={scan:'广播',connection:'连接'}[d.ble_rssi_source];
  const quality=r>=-60?'强':r>=-75?'良好':r>=-85?'偏弱':'弱';
  const when=!at?'采样时间未知':(age>=600?'旧读数 · ':'')+new Date(at*1000).toLocaleString();
  return ['蓝牙 '+r+' dBm',quality,source,when].filter(Boolean).join(' · ');
}
async function action(data,receipt){
  if(sending||!token)return;
  sending=true;
  try{
    const r=await fetch('/api/action',{method:'POST',headers:{'Content-Type':'application/json','X-Eink-CSRF':token},body:JSON.stringify(data)});
    const j=await r.json();
    if(receipt&&r.ok)receipt.operation=j.operation_id;
    by('message').textContent=r.ok?'已提交，网关会在当前操作完成后处理':j.error;
    return r.ok;
  }catch{by('message').textContent='连接失败'}finally{sending=false}
}
// Render the same templates in the local portal and the offline preview.
const line=k=>by('line-'+k);
let editor=null,lineDevices=[],lineRequest=0;
const fonts=new Map(),geometries={
  212:{w:212,h:104,n:1264,side:[144,16,64,15,12],lower:[6,67,200,18,16]},
  250:{w:250,h:122,n:1728,side:[164,20,80,17,16],lower:[9,77,232,21,16]},
  400:{w:400,h:300,n:30000}
};
const entry=(text='',gap=0,limit=0)=>({text,gap,limit});
const textBox=(x=12,y=14,w=376,size=24,text='',red=false)=>({x,y,w,size,red,parts:[entry(text)]});
const exampleBoard=()=>[textBox(16,16,138,32,'今日安排',true),
  {...textBox(16,76,180,24,'19:30'),parts:[entry('19:30'),entry('复习数学',12)]},
  textBox(16,122,230,24,'整理错题，记得带伞'),
  textBox(16,250,210,16,'明天  08:10  英语听力',true)];
async function loadFont(px){
  if(fonts.has(px))return;
  const r=await fetch(px===12?'/clock-font-63ba4739.bin':'/clock-font-cc56bf7f.bin');
  if(!r.ok)throw Error('字库下载失败，请重新打开');
  const b=new Uint8Array(await r.arrayBuffer());
  if(b.length!==(px===12?966762:475265))throw Error('字库不完整，请重新打开');
  const glyphs=new Map(),step=px*2+3;
  for(let p=0;p<b.length;p+=step)glyphs.set(b[p]*256+b[p+1],b.subarray(p+2,p+step));
  fonts.set(px,glyphs);
}
let sparseFonts=false,glyphTimer;
async function loadGlyphs(text){
  const codes=[...new Set([...text].map(ch=>ch.codePointAt(0)).filter(cp=>cp<65536&&!fonts.get(12).has(cp)))];
  for(let i=0;i<codes.length;i+=256){
    const group=codes.slice(i,i+256);
    const r=await fetch('/api/glyphs',{method:'POST',headers:{'Content-Type':'text/plain'},body:group.map(n=>n.toString(16).padStart(4,'0')).join('')});
    if(!r.ok)throw Error('字形读取失败，请重试');
    const b=new Uint8Array(await r.arrayBuffer());
    if(b.length!==group.length*62)throw Error('字形数据不完整');
    let p=0;
    for(const cp of group)for(const px of [12,16]){
      const end=p+px*2+3;
      const code=b[p]*256+b[p+1];
      if(code&&code!==cp)throw Error('字形编码不一致');
      fonts.get(px).set(cp,code?b.subarray(p+2,end):null);
      p=end;
    }
  }
}
const calGlyphPool='一二三四五六七八九十廿三初正冬腊闰年月周第天今日元旦春节元宵端午七夕中秋重阳腊八妇女劳动儿童国庆圣诞除夕春分清明谷雨立夏小满芒种夏至小暑大暑立秋处暑白露秋分寒露霜降立冬小雪大雪冬至小寒大寒立春雨水惊蛰鼠牛虎兔龙蛇马羊猴鸡狗猪甲乙丙丁戊己庚辛壬癸子丑寅卯辰巳午未申酉戌亥新峨上盈满亏下残凸弦眉%0123456789:- ';
async function prepareEditor(data){
  await readLocal();
  if(!sparseFonts){await loadFont(16);await loadFont(12);return}
  for(const n of [12,16])if(!fonts.has(n))fonts.set(n,new Map());
  const c=geometries[data.width];
  const samples=library.filter(([id,,group])=>c.w===400?group!=='时钟':!['week','shop'].includes(id)).map(([id])=>preset(id,c,true));
  for(const [id] of proEntriesFor(c))samples.push(proPreset(id,c,true));
  const texts=JSON.stringify([data.elements,data.rows,latestWeather,latestSysFields,myFields,samples,exampleBoard(),c.w===400?[]:starter(c)],(k,v)=>k==='base'||k==='weather'?undefined:v);
  await loadGlyphs(calGlyphPool+'°晴 23°C16~23°C东北风3级19:30  复习数学记得带伞'+texts);
}
function requestMissingGlyphs(e){
  if(!sparseFonts||e.pending)return;
  const hasCal=e.board&&e.items.some(r=>r?.shape==='cal');
  const value=JSON.stringify(e.items)+(hasCal?calGlyphPool:'');
  if(![...value].some(ch=>ch.codePointAt(0)<65536&&!fonts.get(12).has(ch.codePointAt(0))))return;
  e.valid=false;lineMessage('正在读取新字形…');
  clearTimeout(glyphTimer);
  glyphTimer=setTimeout(async()=>{
    try{await loadGlyphs(value);if(editor===e&&!e.pending)drawLines()}
    catch(err){if(editor===e)lineMessage(err.message,true)}
  },120);
}
function bottomCrc(bytes){
  let crc=-1;
  for(const b of bytes){crc^=b;for(let j=0;j<8;j++)crc=(crc>>>1)^((crc&1)?0xedb88320:0)}
  return (~crc)>>>0;
}
function lineMessage(text,error=false){
  line('result').textContent=text;line('result').className=error?'bad':'';
}
function currentLine(){return editor&&lineDevices.find(d=>d.id===editor.id)}
function lineStatus(){
  if(!editor)return;
  const d=currentLine(),e=editor;
  const stale=!e.device.design&&(d?.layout_version!==e.version||!!d?.canvas_missing!==!!e.device.canvas_missing);
  const rescue=e.device.rescue;
  const force=line('force');
  force.hidden=!(e.device.address&&!e.device.demo&&(!e.device.design||rescue)&&
    (rescue||e.device.canvas_local||e.device.weather_local_base||(e.c.w===400&&e.device.local_only)));
  force.disabled=!!(force.hidden||!d||d.address!==e.device.address||stale||!e.valid||e.pending||e.storing||
    (e.board&&e.c.w!==400&&!d.canvas_capable)||(!e.board&&e.device.noBase)||d.clock_confirming||d.status==='refreshing'||d.gallery_minutes||
    d.canvas_tag_crc!==e.device.canvas_tag_crc||
    (rescue&&(!d.canvas_restore_available||d.canvas_match_version!==e.version)));
  if(e.pending){
    if((stale||e.sameConfirmed||rescue)&&d?.layout_version&&d.clock_painted!==false&&!d.clock_confirming&&!d.canvas_missing&&(e.c.w===400?d.local_only:d.canvas_local||d.weather_local_base)&&d.layout_crc===e.visibleCrc&&(e.c.w===400||!!d.canvas_local===e.board)){
      e.device=d;e.local=true;e.input={...clone(e.config),version:d.layout_version};e.saved=true;e.pending=e.dirty=false;e.version=d.layout_version;e.original=JSON.stringify(e.config);
      if(e.base)e.input={...e.input,base:btoa(String.fromCharCode(...e.base)),weather:e.weather?btoa(String.fromCharCode(...e.weather)):null,version:e.version};
      initStudio(e);studioUpdate();lineMessage('已核对标签回执，模板与预览一致。');
    }else if(stale&&d?.layout_version&&!d.clock_confirming&&d.clock_painted!==false&&!d.line_pending&&d.status!=='refreshing'){
      e.pending=false;lineMessage('标签版本已变化，请重新读取后核对内容。',true);
    }else if(d?.canvas_missing&&!d.clock_confirming&&d.status!=='refreshing'&&!sending&&e.operation!=null){
      e.pending=false;lineMessage('标签没有可核对的完整画布，已保留草稿。请先导出，再重新读取。',true);
    }else if(Date.now()>e.deadline){
      e.pending=false;lineMessage('尚未确认上屏，请查看操作消息并重新读取。',true);
    }
  }else if(stale)lineMessage('屏幕状态已改变，草稿仍在。请重新读取后再应用。',true);
  const locked=!!(e.pending||e.storing);
  by('studio').inert=line('library').inert=line('tools').inert=locked;
  const capable=e.c.w===400||!e.board||d?.canvas_capable;
  const allowed=e.local||d?.clock_cloud||d?.canvas_local||e.c.w===400;
  line('store').disabled=!e.valid||locked;
  line('save').disabled=!!(e.device.design||!allowed||!capable||stale||!e.valid||(!e.dirty&&e.local)||locked||d?.clock_confirming);
  line('save').textContent=e.pending?'等待上屏确认':e.device.design?(e.device.target?'仅设计 · 未载入实屏':'请先选择屏幕'):!capable?'需全功能固件':!e.dirty&&e.local?'已应用':'应用到此屏';
  line('reload').hidden=!!e.device.design&&!(e.device.target&&d?.layout_version);
  line('reload').textContent=e.device.target?'读取已核对的模板':'重新读取';
  line('save').disabled=!!(line('save').disabled||d?.status==='refreshing');
  line('add').disabled=!!e.pending||e.items.length>=128;
  line('close').disabled=line('reload').disabled=line('import').disabled=locked;
  line('export').disabled=!e.valid;
}
function region(c,i){
  const [x,y,w,h,size]=i<3?c.side:c.lower;
  return {x,y:y+(i<3?i:i-3)*h,w,h,size,off:i<3?i*h*w/8:3*c.side[2]*c.side[3]/8+(i-3)*w*h/8};
}
const weatherSources={
 'weather.chance':['降水概率 · 逐小时优先，缺失用白天','15时降水概率75%',11],
 'weather.nowcast':['临近降水 · 预计起止','预计15:35下雨',10],
 'weather.icon':['实况图标','P',1],
 'weather.feels':['体感温度','25°C',5],
 'weather.aqi':['空气质量指数 · 中国 AQI','48',3],
 'weather.humidity':['相对湿度','68%',4],
 'weather.uv':['紫外线指数','4',2],
 'weather.sunrise':['日出时间','07:32',5],
 'weather.sunset':['日落时间','16:52',5],
 'weather.condition':['天气现象','多云',5],
 'weather.temp':['当前气温','23°C',5],
 'weather.range':['今日温度范围','16~23°C',9],
 'weather.low':['最低温','16°C',5],
 'weather.high':['最高温','23°C',5],
 'weather.direction':['风向','东北风',3],
 'weather.scale':['风力','3级',3],
 'weather.wind':['风况','东北风3级',6],
 'weather.alert':['预警（无预警时留空）','',5],
 'weather.alert_or_wind':['预警优先，否则风况','东北风3级',6]
};
for(let i=0;i<6;i++){
  weatherSources['weather.h'+i+'.time']=['逐小时 '+(i+1)+' · 时间',(14+i)+':00',5];
  weatherSources['weather.h'+i+'.rain']=['逐小时 '+(i+1)+' · 降水概率',[10,40,80,60,20,5][i]+'%',4];
}
['今天','明天','后天','第 4 天','第 5 天'].forEach((name,i)=>{
  const key='weather.d'+i+'.';
  weatherSources[key+'icon']=[name+'白天图标',['P','R','S','O','T'][i],1];
  weatherSources[key+'date']=[name+'日期','12/'+(16+i),5];
  weatherSources[key+'condition']=[name+'白天天气',['多云','小雨','晴','阴','阵雨'][i],5];
  weatherSources[key+'range']=[name+'气温范围',['16~23°C','14~20°C','13~22°C','15~24°C','16~21°C'][i],9];
  weatherSources[key+'rain']=[name+'白天降水概率',['20%','75%','5%','25%','60%'][i],4];
});
const sysSources={
 'date.ymd':['公历日期 YYYY-MM-DD','2026-12-20',10],
 'date.md':['公历月日','12月20日',6],
 'date.ym':['公历年月','2026年12月',8],
 'date.year':['年份','2026',4],
 'date.day':['日（两位）','20',2],
 'date.weekday':['星期','周日',2],
 'date.week':['当年第几周','第51周',4],
 'date.weeknum':['周数（两位）','51',2],
 'lunar.short':['农历月日','冬月十二',6],
 'lunar.ganzhi':['干支生肖年','丙午马年',4],
 'lunar.day':['农历日','十二',2],
 'term.next':['下一节气','冬至',2],
 'term.next_in':['节气倒数','冬至2天',5],
 'moon.label':['月相名称','盈凸月',3],
 'moon.pct':['月面照亮%','84%',4],
 'progress.day':['今日进度%','50%',4],
 'progress.week':['本周进度%','92%',4],
 'progress.month':['本月进度%','64%',4],
 'progress.year':['今年进度%','96%',4],
 'countdown.newyear':['距元旦天数','12',3],
 'countdown.spring':['距春节天数','48',3]
};
let myFields={},globalFields=[],directoryLoaded=false;
const namedLocal=k=>typeof k==='string'&&/^local[.][a-z0-9][a-z0-9_-]{0,57}$/.test(k);
const localKey=k=>Object.hasOwn(weatherSources,k)||Object.hasOwn(sysSources,k)||namedLocal(k);
const iconNames={S:'晴',P:'晴间多云',C:'多云',O:'阴',R:'雨',T:'雷雨',N:'雪',F:'雾霾',W:'风',M:'雨夹雪','?':'暂无'};
let latestWeather={},latestSysFields={},latestSysDate='',latestWeatherSchedule=null;
const sysFallback=k=>typeof lunarAstro==='object'?lunarAstro.field(k,new Date()):sysSources[k]?.[1]||'--';
const localValue=k=>myFields[k]?.value??(Object.hasOwn(sysSources,k)?(latestSysFields[k]??sysFallback(k)):latestWeather[k])??(k.endsWith('.icon')?'?':'--');
const validKey=k=>typeof k==='string'&&(/^[a-z0-9][a-z0-9_-]{0,63}$/.test(k)||localKey(k));
function allocateParts(parts,width,size){
  if(!Array.isArray(parts))return;
  const auto=parts.filter(p=>p.auto===true);
  if(!auto.length||!Number.isInteger(width))return;
  let remaining=width;
  for(const p of parts){
    remaining-=Number.isInteger(p.gap)?p.gap:0;
    if(!p.auto)remaining-=p.limit||paintParts([{...p,gap:0}],400,size,()=>{}).used;
  }
  remaining=Math.max(0,remaining);
  auto.forEach((p,i)=>{
    p.limit=Math.floor(remaining/auto.length)+(i<remaining%auto.length?1:0);
    p.max_chars=Math.min(80,Math.floor(p.limit*2/size));
  });
}
function segmentSource(block,seg,specs,index){
  const picker=el('select','');
  picker.setAttribute('aria-label','第 '+(index+1)+' 段来源');
  for(const [id,title] of [['fixed','固定文字'],['cloud','远程字段'],['weather','天气'],['sys','历法与进度']])picker.add(new Option(title,id));
  const draft=editor.definitions.has(seg);
  const bound=seg.field!==undefined,local=bound&&!draft&&localKey(seg.field),weather=!draft&&Object.hasOwn(weatherSources,seg.field),sys=!draft&&Object.hasOwn(sysSources,seg.field);
  picker.value=weather?'weather':sys?'sys':!bound||local?'fixed':'cloud';
  const source=el('label','内容来源');source.className='source';source.append(picker);block.append(source);
  const e=editor;
  function setSource(k){
    checkpoint();
    e.definitions.delete(seg);
    if(isSymbol(seg.field))seg.text=iconNames[seg.text]||'暂无';
    if(k==='fixed'){
      if(seg.auto)seg.limit=0;
      delete seg.field;delete seg.max_chars;delete seg.auto;
    }else{
      const selected=globalFields.find(f=>'@'+f.field_id===k);
      const cloud=k==='cloud'||!!selected;
      seg.field=cloud?selected?.field_id||'':k;seg.auto=true;
      if(selected)seg.text=selected.value;
      else if(cloud)e.definitions.set(seg,'');
      else if(!cloud)seg.text=e.device.demo&&(weatherSources[k]||sysSources[k])?(weatherSources[k]||sysSources[k])[1]:localValue(k);
      const px=specs.size,count=cloud?Math.max(1,Math.floor(specs.w/px)):myFields[k]?.max_chars||weatherSources[k]?.[2]||sysSources[k]?.[2]||8;
      seg.max_chars=cloud?Math.min(80,Math.max(count,[...seg.text].length)):count;
      seg.limit=Math.max(1,specs.w-seg.gap);
    }
    lineFields();
  }
  picker.onchange=()=>{
    setSource(picker.value==='weather'?'weather.condition':picker.value==='sys'?'date.ymd':picker.value);
    if(picker.value==='cloud'&&!e.device.demo&&!directoryLoaded)fetchChoices(e);
  };
  const choice=el('select','');
  choice.setAttribute('aria-label','第 '+(index+1)+' 段具体来源');
  const custom=bound&&!local&&(!seg.field||draft);
  let title='';
  if(weather){
    title='天气数据';
    for(const [id,[name]] of Object.entries(weatherSources))choice.add(new Option(name,id));
    choice.value=seg.field;
  }else if(sys){
    title='历法与进度';
    for(const [id,[name]] of Object.entries(sysSources))choice.add(new Option(name,id));
    choice.value=seg.field;
  }else if(bound&&!local){
    title='远程字段';
    choice.updateChoices=()=>{
    choice.replaceChildren(new Option('自定义字段 · 保存时新建','cloud'));
    for(const f of globalFields)choice.add(new Option(f.field_id+' · '+f.purpose,'@'+f.field_id));
    if(!custom&&!globalFields.some(f=>f.field_id===seg.field))choice.add(new Option(seg.field+' · 已绑定','@'+seg.field));
    choice.value=custom?'cloud':'@'+seg.field;
    };
    choice.updateChoices();
  }else if(Object.keys(myFields).length||bound){
    title='固定文字来源';
    choice.add(new Option('直接输入','fixed'));
    for(const [id,f] of Object.entries(myFields))choice.add(new Option('本机 · '+f.purpose+' · '+id.slice(6),id));
    if(bound&&!myFields[seg.field])choice.add(new Option('未找到 '+seg.field,seg.field));
    choice.value=bound?seg.field:'fixed';
  }
  if(title){
    const label=el('label',title);label.className='source-detail';label.append(choice);block.append(label);
    choice.onchange=()=>setSource(choice.value);
    if(bound&&!local&&!e.device.demo)block.append(button('刷新字段列表',()=>fetchChoices(e,true)));
  }
  if(!custom&&isSymbol(seg.field)){
    const label=block.querySelector('label');
    label.replaceChildren('预览图案');
    const picker=el('select','');
    for(const [code,title] of Object.entries(iconNames))picker.add(new Option(title,code));
    picker.value=seg.text;picker.disabled=!editor.device.demo;
    picker.onchange=()=>{checkpoint();seg.text=picker.value;drawLines()};
    label.append(picker);
  }
  const info=el('small','');info.className='capacity';block.append(info);
  if(!bound)return;
  const toggle=el('input','');toggle.type='checkbox';toggle.checked=seg.auto===true;
  const mode=el('label','自动分配宽度与字符上限');mode.className='auto';mode.prepend(toggle);block.append(mode);
  toggle.onchange=()=>{checkpoint();if(toggle.checked)seg.auto=true;else delete seg.auto;lineFields()};
  block.querySelector('input[data-key=limit]').disabled=!!seg.auto;
  if(custom){
    const key=el('input','');key.placeholder='study_next';key.maxLength=64;key.value=seg.field;
    key.autocapitalize='none';key.spellcheck=false;
    const remark=el('input','');remark.placeholder='例如，下一节课的科目';remark.maxLength=120;
    remark.value=e.definitions.get(seg)||'';
    key.oninput=()=>{
      checkpoint();seg.field=key.value.trim().toLowerCase();
      e.definitions.set(seg,remark.value.trim());drawLines();
    };
    key.onchange=()=>key.value=seg.field;
    remark.oninput=()=>{e.definitions.set(seg,remark.value.trim());drawLines()};
    const label=el('label','新字段 ID');label.className='field-name';label.append(key);block.append(label);
    const desc=el('label','用途备注');desc.className='field-purpose';desc.append(remark);block.append(desc);
  }
  const max=el('input','');max.type='number';max.className='max-chars';max.disabled=!!seg.auto;max.min=1;max.max=80;max.value=seg.max_chars;
  max.oninput=()=>{checkpoint();seg.max_chars=max.valueAsNumber;drawLines()};
  const label=el('label','最多字符');label.append(max);block.append(label);
  const help=el('small',local?(editor.device.demo?'离线示例 · ':'本机缓存 · ')+seg.field:
     e.device.demo?'离线设计仅保留字段 ID，导入网关后再绑定。':custom?'保存模板或应用时创建，以预览文字作为初始值。':globalFields.find(f=>f.field_id===seg.field)?.purpose||'离线时保留最近的内容。');
  help.className='field-help';block.append(help);
}
function fieldList(items,board){
  return items.flatMap(r=>{const p=board?r.parts:r;return Array.isArray(p)?p.filter(v=>v.field!==undefined):[]});
}
// BEGIN generated display fonts
const displayFontB64='AgYZEBggJDBAADAAMQAyADMANAA1ADYANwA4ADkAOgAuAC0AKwB+ACUAsABDAC8AIABBAFEASQBOAE8AAAAAIgAAADQAAABWAAAAeAAAAJoAAAC8AAAA3gAAAAABAAAiAQAARAEAAFYBAABoAQAAegEAAJwBAAC+AQAA4AEAAPIBAAAUAgAAJgIAADgCAABaAgAAfAIAAI4CAACwAgAA0gIAAAQDAAA2AwAAaAMAAJoDAADMAwAA/gMAADAEAABiBAAAlAQAAMYEAADgBAAA+gQAACwFAABeBQAAkAUAANoFAAD0BQAAJgYAAFgGAAByBgAApAYAANYGAADwBgAAIgcAAFQHAAC2BwAA+AcAAFoIAAC8CAAAHgkAAIAJAADiCQAARAoAAKYKAAAICwAAKgsAAEwLAACOCwAA8AsAAFIMAAC0DAAA9gwAAFgNAACaDQAA3A0AAD4OAACgDgAAwg4AACQPAACGDwAA9A8AAD4QAACsEAAAGhEAAIgRAAD2EQAAZBIAANISAABAEwAArhMAAPgTAABCFAAAjBQAAPoUAABoFQAA+hUAAEQWAACyFgAA/BYAAEYXAAC0FwAAIhgAAGwYAADaGAAASBkAAAoaAACcGgAAXhsAACAcAADiHAAApB0AAGYeAAAoHwAA6h8AAKwgAAAOIQAAcCEAAAIiAADEIgAAhiMAAHgkAADaJAAAnCUAAC4mAACQJgAAUicAABQoAAB2KAAAOCkAAPopAAA8KwAA/isAAEAtAACCLgAABDAAAEYxAACIMgAAyjMAAAw1AABONgAA0DYAAFI3AABUOAAAljkAANg6AABaPAAAHD0AAF4+AABgPwAAIkAAAKRBAAAmQwAA6EMAAGpFAADsRgAADkcAACBHAABCRwAAZEcAAIZHAACoRwAAykcAAOxHAAAOSAAAMEgAAEJIAABUSAAAZkgAAIhIAACqSAAAzEgAAN5IAAAASQAAEkkAACRJAABGSQAAaEkAAHpJAACcSQAAvkkAAPBJAAAiSgAAVEoAAIZKAAC4SgAA6koAABxLAABOSwAAgEsAALJLAADMSwAA5ksAABhMAABKTAAAfEwAAMZMAADgTAAAEk0AAERNAABeTQAAkE0AAMJNAADcTQAADk4AAEBOAACiTgAA5E4AAEZPAACoTwAAClAAAGxQAADOUAAAMFEAAJJRAAD0UQAAFlIAADhSAAB6UgAA3FIAAD5TAACgUwAA4lMAAERUAACGVAAAyFQAACpVAACMVQAArlUAABBWAAByVgAA4FYAACpXAACYVwAABlgAAHRYAADiWAAAUFkAAL5ZAAAsWgAAmloAAORaAAAuWwAAeFsAAOZbAABUXAAA5lwAADBdAACeXQAA6F0AADJeAACgXgAADl8AAFhfAADGXwAANGAAAPZgAACIYQAASmIAAAxjAADOYwAAkGQAAFJlAAAUZgAA1mYAAJhnAAD6ZwAAXGgAAO5oAACwaQAAcmoAAGRrAADGawAAiGwAABptAAB8bQAAPm4AAABvAABibwAAJHAAAOZwAAAocgAA6nIAACx0AABudQAA8HYAADJ4AAB0eQAAtnoAAPh7AAA6fQAAvH0AAD5+AABAfwAAgoAAAMSBAABGgwAACIQAAEqFAABMhgAADocAAJCIAAASigAA1IoAAFaMAAAKAn+A/8DAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMD/wH+ABgEYePjYGBgYGBgYGBgYGBgYCgJ/gP/AwMDAwMDAAMABwAPAB8APgB8APgB8APgA/8D/wAoCf4D/wADAAMAAwADAAMAHwAfAAMAAwADAAMAAwP/Af4AKAgcADwAPAB8AHwA/ADsAcwBzAP/A/8D/wAMAAwADAAMACgL/wP/AwADAAMAAwAD/gP/AAMAAwADAAMDAwMDA/8B/gAoCf4D/wMAAwADAAMAA/4D/wP/AwMDAwMDAwMDAwP/Af4AJAv+A/4ADgAOAAwAHAAYABgAOAAwADAAcABgAGAA4ADAACgI/AH+AYYBhgGGAYYBhgH+A/8DAwMDAwMDAwMDA/8B/gAoCf4D/wMDAwMDAwMDAwMD/wP/AP8AAwADAAMAAwP/Af4AEAQAAAABgYAAAAABgYAAAAAAEAQAAAAAAAAAAAAAAAAAAYGAHAQAAAAAAAAB8fAAAAAAAAAAJAgAAAAAAAAAAHAAcABwAfwB/ABwAHAAcAAAAAAAAAAAACQIAAAAAAAAAAAAAAAAAAHkAfwAGAAAAAAAAAAAAAAAAAAwCcADYIIhgyMBxwAGAAwAHAAYADAAYABjgMTBhEGGwAOAFAXD4+HgwAAAAAAAAAAAAAAAKAn+A/8DAwMDAwMDAAMAAwADAAMAAwADAwMDAwMD/wH+ABgEMDBwYGBg4MDAwcGBgYODABAEAAAAAAAAAAAAAAAAAAAAACgIMAA4AHgAeAB4AHwA7ADMAMwAzgH+Af4BhgGGA4cDAwAsCf8D/4MBgwGDAYMBgwGDAYMBgwmDGYMNgweDB4P/gf8AEAWBgYGBgYGBgYGBgYGBgYGALAuBg4GDwYPBg+GD4YNxg3mDOYMdgx2DD4MHgweDA4MDgCgJ/gP/AwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDA/8B/gA8CP/h//P/+4A7gDuAO4A7gDuAO4A7gDuAO4A7gDuAO4A7gDuAO4A7gDuAO//5//D/4CQIHAA8APwB/AHcA5wCHAAcABwAHAAcABwAHAAcABwAHAAcABwAHAAcABwAHAAcABwAOAj/wf/j//OAc4BzgHOAcABwAHAA8AHwA/AD8AfgD8AfgD8AfgD8AfgD8AP/8//z//A4CP/B/+P/8ABwAHAAcABwAHAAcABwB/AP8A/wB/AAcABwAHAAcABwAHAAc//x/+D/wDwIB8AHwA/AD8AfwB/AP8A/wH3AecD5wfHB8cPhw//7//v/+AHAAcABwAHAAcABwAHAOAv/4//j/+OAA4ADgAOAA4ADgAP/w//j//AAcABwAHAAcABwAHAAc4BzgHP/8f/g/8A8CP/h//P/+4ADgAOAA4ADgAOAA4AD//P/+//7gDuAO4A7gDuAO4A7gDuAO//5//D/4DgL//P/8//wAPAA4AHgAeABwAPAA8ADgAeABwAPAA8ADgAeABwAHAA8ADgAOAB4AHAAPAh/wP/h//HAccBxwHHAccBxwHHAcf/x//H/8//7gDuAO4A7gDuAO4A7gDv/+f/w/+A8CP/h//P/+4A7gDuAO4A7gDuAO4A7gDv/+//4//gAOAA4ADgAOAA4ADgAO//5//D/4BgEAAAAAAAB4eHgAAAAAAAA4eHgwAAAAAAAGAQAAAAAAAAAAAAAAAAAAAAAAAAAAAHh4eAsCAAAAAAAAAAAAAAAAAAAAAAAAAAB/wH/Af8B/wAAAAAAAAAAAAAAAAAAAAAAAAAAADQIAAAAAAAAAAAAAAAAHAAcABwAHAH/wf/B/8H/wBwAHAAcABwAAAAAAAAAAAAAAAAANAgAAAAAAAAAAAAAAAAAAAAAAAAAADgA+cHPwY8AAAAAAAAAAAAAAAAAAAAAAAAAAABEDPAAAfgMAxgMAwwcAww4A5gwAfhgAGDgAADAAAGAAAOAAAMAAAYAAA4AAAwAABgAADgwADD8AGDOAOGGAcGGAYDGAYD8AAB4ABwE4fObG7nw4AAAAAAAAAAAAAAAAAAAAAAAOAj/wf/j//OAc4BzgHOAc4ADgAOAA4ADgAOAA4ADgAOAA4ADgHOAc4BzgHP/8f/g/8AoCAMABwAGAAYADgAMAAwAHAAYABgAOAAwADAAcABgAGAA4ADAAMABwAGAAYADgAMAABwEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPAgOAA8AHwAfAB8AH4A/gD+AO4A7wHnAccBxwHHg8eD/4P/g/+Hg8cBxwHHAc8B7gDhACP/x//v//4AfgB+AH4AfgB+AH4AfgB+AH4AfgB+BH4cfg5+B34D/gH+Af//9//z/8BgF4eHh4eHh4eHh4eHh4eHh4eHh4eHh4eHgQAvAH8Af4B/gH/Af8B/4H/wf/B++H74fnx+PH4+fh9+D34P/gf+B/4D/gH+Af4A/gDw8CP/h//P/+4A7gDuAO4A7gDuAO4A7gDuAO4A7gDuAO4A7gDuAO4A7gDuAO//5//D/4FAMf/4A//8B//+D///D///D4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD///D///B//+A//8Af/4AMAgPgB+AP4D/gf+D/4Pvg8+Dj4IPgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+ATAx//AD//gH//wP//4P//4PgD4PgD4PgD4PgD4PgD4AAD4AAD4AAH4AAP4AAf4AA/4AB/4AB/wAD/gAH/AAP+AAf8AA/8AB/4AD/wAH/gAP/AAP//4P//4P//4P//4P//4BMDH/8AP/+Af//A///g///gAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAH/gAP/gAP/gAP/AAP/gAH/gAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPg///g///gf//AP/+AH/8AFAMAf4AAf4AA/4AA/4AB/4AB/4AD/4AD/4AH/4AH/4AP/4AP/4Af74Af74A/z4A/z4B/j4B/j4D/D4D///D///D///D///D///AAD4AAD4AAD4AAD4AAD4AAD4AAD4AAD4ATA///wP//wP//wP//wP//wPgAAPgAAPgAAPgAAPgAAPgAAPgAAP//AP//gP//wP//4P//4AAD4AAD4AAD4AAD4AAD4AAD4AAD4AAD4PgD4PgD4P//4P//4H//wD//gB//ABQDH/+AP//Af//g///w///w+AAA+AAA+AAA+AAA+AAA+AAA+AAA+AAA///A///w///w///w///w+AHw+AHw+AHw+AHw+AHw+AHw+AHw+AHw+AHw///w///wf//gP//AH/+AEwP//+D//+D//+D//+D//+AAB+AAD+AAD8AAD8AAH4AAH4AAPwAAPwAAPwAAfgAAfgAA/AAA/AAA/AAB+AAB+AAD8AAD8AAD8AAH4AAH4AAHwAAPwAAPgAAfgAAfgAAfAAAUAw//AB//gD//wH//4H//4HwD4HwD4HwD4HwD4HwD4HwD4HwD4HwD4H//4H//4H//4H//4P//8P//8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8P//8P//8H//4D//wB//gBQDH/+AP//Af//g///w///w+AHw+AHw+AHw+AHw+AHw+AHw+AHw+AHw+AHw///w///w///w///wD//wAAHwAAHwAAHwAAHwAAHwAAHwAAHwAAHw///w///wf//gP//AH/+ACAEAAAAAAAAAPH5+fn4+AAAAAAAAAD5+fn5+PAAAAAAAAAgBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAfn5+fn4OAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf/h/+H/4f/h/+H/4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAASAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAHgAAPwAAPwAAPwAAPwAAPwAH//gH//gH//gH//gH//gH//gAPwAAPwAAPwAAPwAAPwAAHgAAAAAAAAAAAAAAAAAAAAAAAAAAAAABIDAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQAAB8EAH8eAf+/A//+AeP8AYPwAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFwMeAAg/gB5/wB7zwD7hwHzhwPjzwPB/wfB/g+A/A8AAB8AAD4AADwAAHwAAPgAAfAAAfAAA+AAB8AAB4AAD4AAHwAAHgfgPg/wfB/weB54+Bw58Bw74B57wB/zwA/ggAPAKAh4APwB/gH/A88B7wH+AP4AfAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAATAx//AD//gH//wP//4P//4PgD4PgD4PgD4PgD4PgD4PgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgD4PgD4PgD4PgD4PgD4P//4P//4H//wD//gB//AA0CADgAeAB4AHgA8ADwAPAB4AHgAeADwAPAA8AHgAeAB4APAA8ADwAeAB4AHgA8ADwAPAB4AHgAeADwAPAA8ADgAAkCAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABQDAfgAAfgAAfgAAfwAA/wAA/wAA/wAA/wAB/4AB/4AB/4AB/4AB/8AD98AD58AD58AD5+AH4+AHw+AHw+AH/+AP//AP//AP//AP//AfgfgfgPgfAPgfAPgfAPg/APw+AHwFQMf/8A//+B///D///j///j4APj4APj4APj4APj4APj4APj4APj4APj4APj4APj4APj4APj4APj4APj4GPj4PPj4fvj4P/j4H/j4D/j4B/j4A/j///j///h///g///Af/+AIAX5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+FQP8APj8APj+APj+APj/APj/APj/gPj/gPj/wPj/wPj/4Pj/4Pj/8Pj/+Pj/+Pj7/Pj5/Pj5/vj4/vj4//j4f/j4P/j4P/j4H/j4H/j4D/j4B/j4B/j4A/j4A/j4Afj4AfgUAx//gD//wH//4P//8P//8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8P//8P//8H//4D//wB//gBYDD//AP//wf//4f//4///8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8///8f//4f//4P//wD//ADgIA+AP4B/gP+B/4P/h++Hj4cPhg+ED4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgWAw//wD//8H//+H//+P///PgAfPgAfPgAfPgAfPgAfPgAfAAAfAAAfAAAfAAA/AAB/AAP/AAP/AAP/AAf+AA/8AB/4AD/wAH/gAP/AAf+AA/8AB/4AD/wAH/gAP/gAP///P///P///P///P///BYDD//AP//wf//4f//4///8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AD/8AD/8AD/4AD/4AD/8AD/8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8///8f//4f//4P//wD//AFwMAH+AAP+AAP+AAf+AAf+AA/+AA/+AB/+AB/+AD/+AD/+AH/+AH++AP8+AP8+Af4+Af4+A/w+A/w+B/g+B/g+D///7///7///7///7///7///4AA+AAA+AAA+AAA+AAA+AAA+AAA+AAA+AAA+AWA///+P//+P//+P//+P//+PgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAP//gP//4P//8P//+P///H///AAAfAAAfAAAfAAAfAAAfAAAfAAAfAAAfAAAfPgAfPgAfPgAfP///H//+H//+D//8A//wBYDD//AP//wf//4f//4///8+AAA+AAA+AAA+AAA+AAA+AAA+AAA+AAA+AAA+AAA///4///8///8///8///8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8///8f//4f//4P//wD//AFQP///j///j///j///j///gAAfgAA/gAA/AAA/AAB+AAB+AAB+AAD8AAD8AAH4AAH4AAH4AAPwAAPwAAPgAAfgAAfgAA/AAA/AAA+AAB+AAB+AAB8AAD8AAD8AAH4AAH4AAHwAAPwAAPwAAPgAAWAwf/gB//4D//8D//8H//+HwA+HwA+HwA+HwA+HwA+HwA+HwA+HwA+HwA+HwA+H//+H//+H//+H//+P///P///PgAfPgAfPgAfPgAfPgAfPgAfPgAfPgAfPgAfPgAfP///H//+H//+D//8A//wBYDD//AP//wf//4f//4///8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8+AB8///8///8///8///8D//8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8AAB8///8f//4f//4P//wD//ACQIAAAAAAAAAAAAAAAAAAAAAPgA+AD4APgA+AD4AAAAAAAAAAAAAAAAAAAAAAAAAPgA+AD4APgA+AAAAAAAAAAAAAAAAAAAAAAAJAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPgA+AD4APgA+ABACAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf/5//n/+f/5//n/+AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFAMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA8AAB+AAB+AAB+AAB+AAB+AAB+AB//+B//+B//+B//+B//+B//+AB+AAB+AAB+AAB+AAB+AAB+AAA8AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAUAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAGAAAfgQB/h4H/34P7/4Hh/gGB+AAAYAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABoEHwABAD/AA8B/4APA+eAHwPDwD4Dg8B8A4PAeAPDwPgB/4HwAf8B4AD+A+AAPAfAAAAHgAAAD4AAAB8AAAA+AAAAPAAAAHwAAAD4AAAA8AAAAfAAAAPgAAAHwAAAB4AAAA+A8AAfAfwAHgP+AD4H/gB8Dw8AeA8HAPgPBwHwDw8D4AefA8AH/gPAA/wAgAD4ACwIfAD+Af8B/wPHg8eB74H/AP4AfAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAWAw//wD//8H//+H//+P///PgAfPgAfPgAfPgAfPgAfPgAfPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAfPgAfPgAfPgAfPgAfPgAfP///H//+H//+D//8A//wA4CABwAPAA8ADwAeAB4AHgA8ADwAPAB8AHgAeAD4APAA8AHwAeAB4APgA8ADwAfAB4AHgA+ADwAPAA8AHgAeAB4APAA8ADwAOAACgIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAXAwB8AAB+AAD+AAD+AAD+AAD/AAH/AAH/AAH/AAH/gAP/gAP/gAPvgAPvwAfnwAfHwAfHwAfH4A/H4A+D4A+D4A+D8B//8B//8B//8B//8D//+D8A+D4A+D4A+H4A/HwAfHwAfHwAfPwAfvgAPhgDD//wP//8f//+f//+/////AA/+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AAf+AQf+A4f+B8f+B+f+A/f+Aff+AP/+AH/+AD//AD/////f///f///P//+D//8CQI+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgAYA/wAH/wAH/4AH/4AH/8AH/8AH/+AH/+AH//AH//gH//gH//wH//wH//4H/v4H/v8H/n+H/n+H/j/H/h/H/h/n/g/n/gf3/gf3/gP//gP//gH//gD//gD//gB//gB//gA//gAf/gAf/gAP/gAPxcDD//gP//4f//8f//8///++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA++AA+///+f//8f//8P//4D//gHgQD//8AD///wD////A////wf///+H////j////8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P////x////4f///+D////A////wD///wAP//wASAwA/gAD/gAH/gAP/gAf/gA//gB//gD//gH+/gH8/gHw/gHg/gHA/gGA/gEA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gAA/gB0EB///AB///8A////gf///8H////D////4////+P4AA/j+AAP4/gAD+P4AA/j+AAP4/gAD+P4AA/gAAAP4AAAD+AAAA/gAAAP4AAAH+AAAD/gAAB/4AAD/+AAA//gAAP/4AAH/+AAB//AAA//gAAf/wAAP/4AAH/8AAD/+AAB//AAA//gAAf/4AAP/8AAH/+AAD//AAB//gAA//wAAf/4AAP/8AAD////4////+P////j////4////+P////j////4HQQH//8AH///wD///+B////wf///8P////j////4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAH//gAD//4AA//8AAP//AAD//wAA//8AAP//gAB//4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+P////j////4f///8H////A////gH///wAf//wAfBAAB/8AAA//AAAP/wAAH/8AAB//AAA//wAAP/8AAH//AAB//wAA//8AAP//AAH//wAD//8AA///AAf//wAH//8AD///AA/+/wAf/v8AH/z/AD/8/wA/+P8Af/D/AH/w/wD/4P8A/+D/Af/A/wH/wP8D/4D/A/////v////7////+/////v////7////+/////gAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wB0E////4P///+D////g////4P///+D////g////4P4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA////AP///8D////g////8P////D////4////+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+P4AA/j+AAP4/gAD+P4AA/j////4////+H////B////wP///4B///8AH//8AHgQD//8AD///wD////A////wf///+H////j////8/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP////D////8/////P////z////8/////P////z+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P////x////4f///+D////A////wD///wAP//wAcBP////D////w////8P////D////w////8P////AAAA/wAAAf8AAAH+AAAD/gAAA/wAAAP8AAAH/AAAB/gAAAf4AAAP8AAAD/AAAB/wAAAf4AAAH+AAAD/AAAA/wAAAP8AAAH+AAAB/gAAA/wAAAP8AAAD/AAAB/gAAAf4AAAH8AAAD/AAAA/wAAAf4AAAH+AAAB/gAAA/wAAAP8AAAD+AAAB/gAAAf4AAAP8AAAD/AAAA/gAAAf4AAAH+AAAB/AAAB4EAf/+AAf//4Af///gH///4D////A////wf///+H8AA/h/AAP4fwAD+H8AA/h/AAP4fwAD+H8AA/h/AAP4fwAD+H8AA/h/AAP4fwAD+H8AA/h////4f///+D////A////wf///+H////j////8/////P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz////8f///+H////g////wP///8A///8AD//8AHgQD//8AD///wD////A////wf///+H////j////8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz+AAH8/gAB/P4AAfz////8/////P////z////8/////P////wD///8AAAB/AAAAfwAAAH8AAAB/AAAAfwAAAH8AAAB/AAAAfwAAAH8AAAB/AAAAfwAAAH8AAAB/P////x////4f///+D////A////wD///wAP//wAMAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAfgD/AP8A/wD/AP8A/wB/AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB+AP8A/wD/AP8A/wD/AH8AAAAAAAAAAAAAAAAAAAAAAAAAAAAwCAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD/AP8A/wD/AP8A/wD/AFQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB///B///B///B///B///B///B///B///AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAbBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAf///wH///8B////Af///wH///8B////Af///wH///8AAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABsEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABAAAABwAAAB/gGAB/8HwB//H8B////g////4H+f/4B+H/4AeA/4ACAB4AAAAYAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAIwUHwAABgB/wAAPgP/gAA+B//AAH4H/+AA/g+D4AD8D4PgAfgPgeAD+A+B4AfwD4PgB+AH5+APwAf/wB/AA/+AP4AB/wA/AAD+AH8AAAAA/gAAAAD8AAAAAfgAAAAD+AAAAAfwAAAAB+AAAAAP4AAAAB/AAAAAH4AAAAA/AAAAAH8AAAAA/gAAAAD8AAAAAfwAAAAD+AAAAAPwAAAAB+AAAAAP4AAAAB/AD+AAH4Af8AA/gD/4AH8Af/wAfgD8/AD8APg+AfwA8D4D+ADwPgPwAPg+B+AA+D4P4AD//A/AAH/8D4AAP/gPgAAf8AMAAAfAAOAgfAH+A/8H/4f/z8/Ph8+Hz8/H/4f/g/8B/gB4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB0EB///AB///8A////gf///8H////D////4////+P4AA/j+AAP4/gAD+P4AA/j+AAP4/gAD+P4AA/j+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AAAD+AAAA/gAAAP4AA/j+AAP4/gAD+P4AA/j+AAP4/gAD+P4AA/j////4////+H////B////wP///4B///8AH//8AEwMAAeAAAeAAA+AAA+AAA+AAB+AAB8AAB8AAD8AAD4AAD4AAH4AAHwAAHwAAPgAAPgAAfgAAfAAAfAAA/AAA+AAA+AAB+AAB8AAB8AAD8AAD4AAD4AAH4AAHwAAHwAAPwAAPgAAPgAAfAAAfAAA/AAA+AAA+AAB+AAB8AAB8AAD8AAD4AAD4AAD4AADwAADwAAANAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB8EAA/gAAAP8AAAH/AAAB/wAAAf8AAAH/gAAD/4AAA/+AAAP/gAAD/8AAB//AAAf/wAAH/8AAB//gAA//4AAP/+AAD+/gAA/v8AAf5/AAH8fwAB/H8AAfx/gAP8P4AD+D+AA/g/gAP4P8AH+D/AB/AfwAfwH8AH8B/gD///4A///+AP///gD///4B////Af///wH///8B/AB/A/wAf4P4AD+D+AA/g/gAP4f4AD/H8AAfx/AAH8fwAB/P8AAf7+AAD+IAQD///AD///8B////g////8f////n////7//////wAA//4AAH/+AAB//gAAf/4AAH/+AAB//gAAf/4AAH/+AAB//gAAf/4AAH/+AAB//gAAf/4AAH/+AAB//gAAf/4AAH/+AAB//gAAf/4AAH/+AAB//gAgf/4A4H/+AfB//gP4f/4B/H/+AP5//gD/f/4Af//+AD///gAf//4AD//+AAf//wAD//////9////+f////z////8f////D////gP//8wMAj/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wCAE/wAAf/8AAH//gAB//4AAf//AAH//wAB//+AAf//gAH//8AB///gAf//4AH///AB///wAf//+AH///gB///8Af///AH///4B////Af///wH/+/+B//n/gf/5/8H/+P/B//h/4f/4f+H/+D/x//g/+f/4H/n/+A/9//gP/f/4B///+Af///gD///4Af//+AH///gA///4AP//+AB///gAP//4AD//+AAf//gAH//4AA//+AAH//gAB//4AAP/+AAD/HwQD//+AD///4B////A////4f////H////z////+/wAB/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/gAA/v4AAP7+AAD+/wAB/v////5////8f////D////gf///wD///4AP//4AoBQD///8AB////+AP////8B/////4P/////x//////n/////+f/////7////////AAAP//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB///AAAP///////9//////n/////+f/////4//////B/////4D/////AH////4AD///8AGAMAA/4AB/4AH/4AP/4Af/4A//4B//4D//4H//4P//4f+/4/8/4/4/4/g/4/A/4+A/48A/44A/4wA/4gA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4mBQH///4AB////4AP////wB/////gP/////B/////+H/////4//////z//////P/AAA/8/4AAB/z/gAAH/P+AAAf8/4AAB/z/gAAH/P+AAAf8/4AAB/z/gAAH/P+AAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAA/8AAAAH/wAAAAf/AAAAD/8AAAH//wAAAf//AAAB//8AAAH//wAAAf//AAAD//4AAAf//AAAD//4AAAf//AAAD//4AAAf//AAAD//4AAAf//AAAD//8AAAP//gAAB//8AAAP//gAAB//8AAAP//gAAB//8AAAP//gAAB//8AAAP//wAAB//+AAAP//wAAB//+AAAP//wAAA//////z//////P/////8//////z//////P/////8//////z//////P/////8JgUB///+AAf///+AD////8Af////4D/////wf/////h/////+P/////8//////wAAAAP/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAH///AAA///8AAD///gAAP//+AAA///4AAD///AAAP//+AAA///4AAD///wAAH///AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAP/P/////8//////x/////+H/////4P/////Af////4A/////AB////4AB///+ACkGAAAP/8AAAAAf/8AAAAAf/8AAAAA//8AAAAA//8AAAAB//8AAAAB//8AAAAD//8AAAAD//8AAAAH//8AAAAH//8AAAAP//8AAAAf//8AAAAf//8AAAA///8AAAA///8AAAB///8AAAB///8AAAD///8AAAD///8AAAH///8AAAH/+/8AAAP/+/8AAAP/8/8AAAf/8/8AAAf/4/8AAA//4/8AAA//w/8AAB//g/8AAB//g/8AAD//A/8AAD//A/8AAH/+A/8AAP/+A/8AAP/8A/8AAf/8A/8AAf/4A/8AA//4A/8AA//////+A//////+A//////+A//////+A//////+A//////+A//////+A//////+A//////+AAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAAAAA/8AAJgX/////8P/////w//////D/////8P/////w//////D/////8P/////w//////D/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD////8AP////8A/////8D/////4P/////w//////j/////+P/////4//////wAAAAP/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8/4AAB/z/gAAH/P+AAAf8/4AAB/z/wAAP/P/////8//////x/////+H/////4P/////Af////4A/////AB////4AB///+ACgFAP///wAH////4A/////wH/////g//////H/////+f/////5//////v///////4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA//////j//////////////////////////////////////////////////////8AAA///gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//8AAA////////3/////+f/////5//////j/////8H/////gP////8Af////gAP///wAlBf/////4//////j/////+P/////4//////j/////+P/////4//////j/////+AAAAD/4AAAAP/gAAAB/8AAAAH/wAAAAf+AAAAD/4AAAAP/gAAAA/8AAAAH/wAAAAf+AAAAD/4AAAAP/gAAAA/8AAAAH/wAAAAf/AAAAB/4AAAAP/gAAAA/8AAAAD/wAAAAf/AAAAB/4AAAAP/gAAAA/8AAAAD/wAAAAf/AAAAB/4AAAAH/gAAAA/8AAAAD/wAAAAP/AAAAB/4AAAAH/gAAAA/8AAAAD/wAAAAP/AAAAB/4AAAAH/gAAAAf+AAAAD/wAAAAP/AAAAB/4AAAAH/gAAAAf+AAAAD/wAAAAP/AAAAA/4AAAAH/gAAAAf+AAAAB/wAAAAP/AAAAA/4AAAAH/gAAAAf+AAAAB/wAAAAP/AAAAKAUAf//+AAP////AB////+AP////8B/////4P/////w//////D/////8f/////5/4AAH/n/AAAP+f8AAA/5/wAAD/n/AAAP+f8AAA/5/wAAD/n/AAAP+f8AAA/5/wAAD/n/AAAP+f8AAA/5/wAAD/n/AAAP+f8AAA/5/wAAD/n/AAAP+f8AAA/5//////n/////+P/////w//////D/////8P/////x//////n/////+//////////////+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//wAAD////////f/////5//////n/////+P/////wf////+A/////wB////+AA////ACgFAP///wAH////4A/////wH/////g//////H/////+f/////5//////v///////8AAA///gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//4AAAf//gAAB//+AAAH//8AAA///////////////////////////////////////////////////////Af////8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf8AAAAB/wAAAAH/AAAAAf///////3/////+f/////5//////j/////8H/////gP////8Af////gAP///wAPAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB/wH/Af8B/wH/Af8B/wH/Af8B/wAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf8B/wH/Af8B/wH/Af8B/wH/AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADwIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB/wH/Af8B/wH/Af8B/wH/Af8BwEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf///4H///+B////gf///4H///+B////gf///4H///+B////gf///4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACQFAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAP8AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAf////+B/////4H/////gf////+B/////4H/////gf////+B/////4H/////gf////+AAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAP8AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAkBQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAMAAAAAH4AAwAB/+APAAf/4D+AH//g/4B///P/wf/////D/////8P/5///Af+H//wB/gf/8AD4A//AAOAAfwAAAAA8AAAAADAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAALgYB+AAAAHAH/gAAAPwf/4AAAPw//8AAAfw//+AAA/x//+AAB/x/D/AAB/j+A/AAD/j8A/AAH/D8A/AAH+D8A/AAP+D8A/AAf8D+A/AA/4B+B/AA/wB//+AB/wA//+AD/gA//8AD/AAf/4AH/AAP/wAP+AAD/AAP8AAAAAAf4AAAAAA/4AAAAAB/wAAAAAB/gAAAAAD/gAAAAAH/AAAAAAH+AAAAAAP+AAAAAAf8AAAAAA/4AAAAAA/wAAAAAB/wAAAAAD/gAAAAAD/AAAAAAH/AAAAAAP+AAAAAAf8AAAAAAf4AAAAAA/4AAAAAB/wAAAAAB/gAAAAAD/gAAAAAH/AAAAAAH+AAAAAAP8AA/wAAf8AD/8AA/4AH/+AA/wAP//AB/wAf//AD/gAf//gD/AA/gfgH/AA/AfwP+AA/APwf8AA/APwf4AA/APw/4AA/APx/wAA/Afx/gAA/w/j/gAAf//j/AAAf//D+AAAP//D8AAAH/+D8AAAB/4A4AAAAfgATAwH4AAf+AB//AD//gD//wH//wH+f4P4P4P4H4P4H4P4P4P4P4H//wH//wD//gB//gA//AAf8AAHwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACYFAf///gAH////gA/////AH////+A/////8H/////4f/////j//////P/////8/8AAD/z/gAAH/P+AAAf8/4AAB/z/gAAH/P+AAAf8/4AAB/z/gAAH/P+AAAf8/4AAB/z/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAAAD/gAAAAP+AAAAA/4AAB/z/gAAH/P+AAAf8/4AAB/z/gAAH/P+AAAf8/4AAB/z/gAAH/P+AAAf8/8AAD/z//////P/////8f/////h/////+D/////wH////+AP////wAf///+AAf///gAaBAAAB8AAAAfAAAAPwAAAD8AAAA/AAAAfwAAAH8AAAB/AAAA/wAAAP4AAAH+AAAB/AAAAfwAAAP8AAAD+AAAA/gAAAf4AAAH8AAAD/AAAA/wAAAP4AAAH+AAAB/AAAAfwAAAP8AAAD+AAAB/gAAAf4AAAH8AAAD/AAAA/gAAAP4AAAH+AAAB/AAAA/wAAAP8AAAD+AAAB/gAAAfwAAAH8AAAD/AAAA/gAAAf4AAAH+AAAB/AAAA/wAAAP4AAAD+AAAB/gAAAfwAAAH8AAAD/AAAA/gAAAf4AAAH8AAAB/AAAA/wAAAP4AAAD+AAAA/gAAAPwAAAD8AAAA+AAAAPgAAAASAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACkGAAD/gAAAAAD/wAAAAAH/wAAAAAH/wAAAAAH/wAAAAAH/4AAAAAP/4AAAAAP/4AAAAAP/4AAAAAP/8AAAAAf/8AAAAAf/8AAAAAf/8AAAAAf/+AAAAA//+AAAAA//+AAAAA//+AAAAA///AAAAB///AAAAB///AAAAB/3/AAAAB/3/gAAAD/z/gAAAD/j/gAAAD/j/gAAAD/j/wAAAH/h/wAAAH/B/wAAAH/B/wAAAH/B/4AAAP/A/4AAAP+A/4AAAP+A/4AAAP+A/8AAAf+A/8AAAf8Af8AAAf8Af8AAAf8Af+AAA/8Af+AAA////+AAA////+AAA/////AAB/////AAB/////AAB/////AAB/////AAD/////gAD/////gAD/////gAD/gAD/gAH/gAD/wAH/AAB/wAH/AAB/wAH/AAB/wAP/AAB/4AP+AAA/4AP+AAA/4AP+AAA/4Af+AAA/8Af8AAAf8Af8AAAf8Af8AAAf8A/8AAAf+A/4AAAP+AKgYA////wAAD////8AAH////+AAP/////AAf/////gA//////wB//////4B//////4D//////8D/wAAA/8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAAAf8D/gAOAf8D/gAfAf8D/gA/gf8D/gB/wf8D/gB/wf8D/gB/4f8D/gA/8f8D/gAf+f8D/gAP/f8D/gAH//8D/gAD//8D/gAD//8D/gAB//8D/gAA//8D/gAAf/8D/gAAP/8D/wAAH/8D//////8B//////4B//////4A//////8Af/////8AP/////8AH/////8AD/////8AA////zwARAw/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4AA/4ACoG/8AAAH/A/8AAAH/A/+AAAH/A/+AAAH/A//AAAH/A//AAAH/A//gAAH/A//gAAH/A//wAAH/A//wAAH/A//4AAH/A//8AAH/A//8AAH/A//+AAH/A//+AAH/A///AAH/A///AAH/A///gAH/A///gAH/A///wAH/A///4AH/A///4AH/A///8AH/A///8AH/A///+AH/A/7/+AH/A/7//AH/A/5//AH/A/4//gH/A/4//wH/A/4f/wH/A/4f/4H/A/4P/4H/A/4H/8H/A/4H/8H/A/4D/+H/A/4D/+H/A/4B//H/A/4A//n/A/4A//n/A/4Af/3/A/4Af/3/A/4AP///A/4AH///A/4AH///A/4AD///A/4AD///A/4AB///A/4AA///A/4AA///A/4AAf//A/4AAf//A/4AAP//A/4AAP//A/4AAH//A/4AAD//A/4AAD//A/4AAB//A/4AAB//A/4AAA//A/4AAAf/A/4AAAf/A/4AAAP/A/4AAAP/AKQYA////gAAD////4AAP////+AAf/////AA//////gA//////gB//////wB//////wD//////4D/wAAB/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/gAAA/4D/wAAB/4D//////4B//////wB//////wA//////gA//////gAf/////AAP////+AAD////4AAA////gAAKAj8Af4D/wOHA4cDhwOHA4cDhwOHA4cDhwOHA/8B/gD8ABgHw+Ph4eHh4eHh4eHh4eHgwCgI/AH+A/8DhwOHAAcADwAfAD8AfgD8AfgD8AP/A/8D/wAoCPwB/gP/AAcABwAHAB8APwA+AB8ABwAHAAcD/wH+APwAKAg+AD4AfgB+AP4A/gH+Af4D7gP/A/8D/wP/AA4ADgAOACgL/gP+A/4DgAOAA4AD/AP+A/8ABwAHAAcBhwP/Af4A/AAoCPwB/gP/A4ADgAOAA/4D/wP/A/8DhwOHA4cD/wH+APwAJAv+A/4D/gAeABwAPAA8ADgAeAB4AHAA8ADgAOAB4AHAACgIeAD8Af4BzgHOAc4B/gH+Af4D/wOHA4cDhwP/Af4A/AAoCPwB/gP/A4cDhwOHA/8D/wP/ADcABwAHAAcD/wH+APwAEAQAAAABg8GAAAABg8GAAAAAEAQAAAAAAAAAAAAAAAABg8GAHAQAAAAAAAHx8fHwAAAAAAAAJAgAAAAAAAAAAHAAcAH8AfwB/AH8AHAAcAAAAAAAAAAAACQIAAAAAAAAAAAAAAAA5gH+A/wDOAAQAAAAAAAAAAAAAAAwCcDD4cPhg+MBxwAGAAwAHAA4ADAAYADjgMfBh8OHwwOAFAXD4+HgwAAAAAAAAAAAAAAAKAj8Af4D/wOHA4cDgAOAA4ADgAOAA4ADhwOHA/8B/gD8ABgEMHBwYGDg4MDBwcGBg4ODABAEAAAAAAAAAAAAAAAAAAAAACgIeAB4AHgAeAD8APwA/AD8AP4B/gH+Af4B/gPPA88DhwAsCHwB/wH/A8eDg4ODg4ODg4OTg7uDv4Ofg8+B/4H/gH+AEAfDw8PDw8PDw8PDw8PDw8PALAvDg8OD44Pjg/OD84P7g/uD/4O/g7+Dn4OPg4+Dh4OHgCgI/AH+A/8DhwOHA4cDhwOHA4cDhwOHA4cDhwP/Af4A/AA8CD+A/+H/8f/z4PvAe8B7wHvAe8B7wHvAe8B7wHvAe8B7wHvAe8B74Pn/8f/w/+A/gCQJ8APwA/gB+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+AD4APgA+ABwAHAAOAg/AP/B/+H/4+HzwPPA8ADwAPAB8APwA/AH8A/gH8A/gH8A/wH+A/wD//P/8//z//A4CD8A/8H/4f/gAfAA8ADwAPAA8AHwD/AP4A/gD+AB8ADwAPAA8ADwAfH/4f/g/8A/ADwIB+AP4A/gH+Af4D/gP+B/4H/g/+D94f3h+eP54//7//v/+//4AeAB4AHgAeAB4AHgOAv/4//j/+P/48ADwAPAA8ADwAP/A//D/+P/4AHwAPAA8ADwAPAA8+Hx/+H/4P/APwA8CD+A/+H/8f/zwAPAA8ADwAPAA8AD//P/+//7//vg+8B7wHvAe8B74Pn/8f/w/+A/gDgL//P/8//z//AB8AHgA+AD4AfAB8AHgA+AD4APAB8AHgA+AD4APAB8AHgAeAD4APAAPAgfAH/A/+D/4fHx4PHg8eDx4PHx8f/w/+H/8f/z4PvAe8B7wHvAe+D5//H/8P/gP4A8CD+A/+H/8f/z4PvAe8B7wHvAe+D7//v/+//4P/gAeAB4AHgAeAB4AHn/8f/w/+A/gBgEAAAAAAAA4eHgwAAAAAAAweHh4AAAAAAAGAQAAAAAAAAAAAAAAAAAAAAAAAAAAOHh4MAsCAAAAAAAAAAAAAAAAAAAAAAAAAAB/wH/Af8B/wAAAAAAAAAAAAAAAAAAAAAAAAAAADQIAAAAAAAAAAAAAAAAPgA+AD4APgH/wf/B/8H/wD4APgA+AD4AAAAAAAAAAAAAAAAANAgAAAAAAAAAAAAAAAAAAAAAEAA4YHjh/eP/w8+DDwAEAAAAAAAAAAAAAAAAAAAAAABEDPAOAfgOA/geA5wcA5w8A/h4AfhwAGDgAAHgAAHAAAOAAAeAAA8AAA4AAB4AADwAADgwAHj8APD+AOHOAeHOA8D+A4D8A4B4ABwE4fP7+/nw4AAAAAAAAAAAAAAAAAAAAAAAOAg/AP/B/+H/4+HzwPPA88ADwAPAA8ADwAPAA8ADwAPAA8ADwPPA8+Hx/+H/4P/APwAoCAcABwAHAA8ADgAOAB4AHAAcADwAOAA4AHgAcABwAPAA4ADgAeABwAHAA8ADgAOAABwEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPAgfAB8AHwAfgD+AP4A/gD+AP8B/wHvAe8B74Png+eD/4P/h//H/8eDx4PHg++D7wHhACD/Af+D/8f/78P/gf8A/wD/AP8A/wD/AP8A/xj/HP8e/x//D/+H/8P3/+P/8f/w/3BgF4eHh4eHh4eHh4eHh4eHh4eHh4eHh4eHgQAvgP+A/8D/wP/g/+D/8P/w//j/+P/8//z/fv8//z//H/8f/w//B/8H/wP/A/8B/wHw8CD+A/+H/8f/z4PvAe8B7wHvAe8B7wHvAe8B7wHvAe8B7wHvAe8B74Pn/8f/w/+A/gFAMD/AAP/wAf/4A//8B//+B+B+D8A/D4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD4AfD8A/B+B+B//+A//8Af/4AP/wAD/AAMAn4A/wD/gP+Af4AfgB+AH4AfgB+AH4AfgB+AH4AfgB+AH4AfgB+AH4AfgB+AH4AfgB+AH4AfgB+AH4AfgA8ABgATAwf8AB//AD//gH//wH//wP4P4PwH4PgD4PgD4PgD4AAD4AAD4AAH4AAP4AAf4AA/4AB/4AB/wAD/gAH/AAP+AAf8AA/8AB/4AD/wAH/gAP/AAP//4P//4P//4P//4P//4BMDB/wAH/8AP/+Af//Af//AAA/gAAfgAAPgAAPgAAPgAAPgAAPgAAfgAH/AAP/AAP+AAP+AAP/AAH/AAAfgAAPgAAPgAAPgAAPgAAPgAAfgAA/gf//Af//AP/+AH/8AB/wAFAMAf4AAf4AA/4AA/4AB/4AB/4AD/4AD/4AH/4AH/4AP/4AP/4Af74Af74A/z4A/z4B/j4B/j4D/D4D///D///D///D///D///AAD4AAD4AAD4AAD4AAD4AAD4AAD4AAD4ATA///wP//wP//wP//wP//wPgAAPgAAPgAAPgAAPgAAPgAAPgAAPv4AP/+AP//gP//gH//wAAPwAAH4AAD4AAD4AAD4AAD4AAD4AAD4PwH4H4PwH//wD//gD//gA/+AAP4ABQDA/wAD/8AH/+AP//Af//geAAA+AAA+AAA+AAA+AAA+AAA+AAA+AAA///A///w///w///w///w/w/w/APw+AHw+AHw+AHw+AHw+AHw/APwfgfgf//gP//AH/+AD/8AA/wAEwP//+D//+D//+D//+D//+AAB+AAD+AAD8AAD8AAH4AAH4AAPwAAPwAAPwAAfgAAfgAA/AAA/AAA/AAB+AAB+AAD8AAD8AAD8AAH4AAH4AAHwAAPwAAPgAAfgAAfgAAfAAAUAwP8AA//AB//gD//wD//wH8P4H4H4HwD4HwD4HwD4HwD4HwD4H4H4D//wD//wB//gD//wH//4H//4PwD8PgB8PgB8PgB8PgB8PgB8PwD8P4H8H//4H//4D//wB//gAf+ABQDA/wAD/8AH/+AP//Af//gfgfg/APw+AHw+AHw+AHw+AHw+AHw/APw/w/w///w///w///w///wAfnwAAHwAAHwAAHwAAHwAAHwAAHwAAHwAAHgf//gP//AH/+AD/8AA/wACAEAAAAAAAAACDw+fjwYAAAAAAAAABg8fj48CAAAAAAAAAgBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPD5+PhwOAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf/h/+H/4f/h/+H/4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAASAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAHgAAPwAAPwAAPwAAPwAAPwAH//gH//gH//gH//gH//gH//gAPwAAPwAAPwAAPwAAPwAAHgAAAAAAAAAAAAAAAAAAAAAAAAAAAAABIDAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAcAAB8HAH8fAf+/A//+A+P8A4PwAAPAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFwMeAA4/gB5/wB7zwD7hwHzhwPjzwPB/wfB/g+A/A8AAB8AAD4AADwAAHwAAPgAAfAAAfAAA+AAB8AAB4AAD4AAHwAAHgfgPg/wfB/weB54+Bw58Bw74B57wB/zwA/jgAPAKAh4APwB/gH/A88B7wH+AP4AfAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAATAwP4AA/+AD//gD//gH//wH4PwPwH4PgD4PgD4PgD4PgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgAAPgD4PgD4PgD4PwH4H4PwH//wD//gD//gA/+AAP4AA0CADgAeAB4AHgA8ADwAPAB4AHgAeADwAPAA8AHgAeAB4APAA8ADwAeAB4AHgA8ADwAPAB4AHgAeADwAPAA8ADgAAkCAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABQDAfgAAfgAAfgAAfwAA/wAA/wAA/wAA/wAB/4AB/4AB/4AB/4AB/8AD98AD58AD58AD5+AH4+AHw+AHw+AH/+AP//AP//AP//AP//AfgfgfgPgfAPgfAPgfAPg/APw+AHwFQMD/gAP/4Af/8A//+B///B+A/D8Afj4APj4APj4APj4APj4APj4APj4APj4APj4APj4APj4APj4cPj4ePj4fPj4fvj4P/j4H/j4D/j8B/h+B/B///A///gf//gP//gD/jgIAX5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+fn5+FQP8APj8APj+APj+APj/APj/APj/gPj/gPj/wPj/wPj/4Pj/4Pj/8Pj/+Pj/+Pj7/Pj5/Pj5/vj4/vj4//j4f/j4P/j4P/j4H/j4H/j4D/j4B/j4B/j4A/j4A/j4Afj4AfgUAwP8AA//AB//gD//wH//4H4H4PwD8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PgB8PwD8H4H4H//4D//wB//gA//AAP8ABYDAf4AD//AH//gP//wf//4f//4fwP4/gH8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/AD8/gH8fwP4f//4f//4P//wH//gD//AAf4ADgJ/gP/A/8D/wP/Af8APwA/AD8APwA/AD8APwA/AD8APwA/AD8APwA/AD8APwA/AD8APwA/AD8APwA/AD8APwA/AD8APwA/AB4AWAwP/AA//wB//4D//8H//+H//+P8D/P4B/PwA/PwA/PwA/AAA/AAA/AAA/AAB/AAH/AAH/AAP/AAf/AA/+AB/8AD/4AH/wAP/gAf/AA//AB/+AD/8AH/4AP/wAP///P///P///P///P///P///BYDA/8AD//AH//gP//wf//4f//4AAP8AAH8AAD8AAD8AAD8AAD8AAD8AAD8AAH8AH/4AH/4AH/wAH/wAH/4AH/4AAP8AAH8AAD8AAD8AAD8AAD8AAD8AAH8AAP8f//4f//4P//wH//gD//AA/8AFwMAH/AAP/AAP/AAf/AAf/AA//AA//AB//AB//AD//AD//AH//AH//AP//AP+/Af+/Af8/A/4/A/4/B/w/B/w/D///7///7///7///7///7///7///4AA/AAA/AAA/AAA/AAA/AAA/AAA/AAA/AWA///+P//+P//+P//+P//+P//+PwAAPwAAPwAAPwAAPwAAPwAAPwAAPz8AP//gP//wP//4P//8H//+H//+AAB/AAA/AAA/AAA/AAA/AAA/AAA/AAA/P4B/H8D+H//+H//+D//8B//4A//wAH+ABYDAf4AD//AH//gP//wf//4f//4fAAA/AAA/AAA/AAA/AAA/AAA/AAA/AAA/AAA///w///8///8///8///8///8/wP8/gH8/AD8/AD8/AD8/AD8/AD8/gH8fwP4f//4f//4P//wH//gD//AAf4AFQP///j///j///j///j///j///gAA/gAB/gAB/AAD/AAD+AAD+AAH+AAH8AAH8AAP4AAP4AAf4AAfwAAfwAA/gAA/gAA/AAB/AAB/AAD+AAD+AAD8AAH8AAH8AAH4AAP4AAPwAAfwAAfwAAfgAAWAwH+AAf/gA//wB//4D//8D//8H+H+H8D+H4B+H4B+H4B+H4B+H4B+H4B+H8D+D//8D//8B//4D//8H//+H//+P8D/P4B/PwA/PwA/PwA/PwA/PwA/P4B/P8D/H//+H//+D//8B//4A//wAP/ABYDAf4AD//AH//gP//wf//4f//4fwP4/gH8/AD8/AD8/AD8/AD8/AD8/gH8/wP8///8///8///8///8///8Af78AAD8AAD8AAD8AAD8AAD8AAD8AAD8AAD8AAD4f//4f//4P//wH//gD//AAf4ACQIAAAAAAAAAAAAAAAAAAAAACAA+AD8AfwA/AD4AHAAAAAAAAAAAAAAAAAAAAAAAHAA+AD8AfwA+AB4AAAAAAAAAAAAAAAAAAAAJAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB4APgB/AD8APgAcABACAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf/5//n/+f/5//n/+AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFAMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB+AAB+AAB+AAB+AAB+AAB+AAB+AB//+B//+B//+B//+B//+B//+AB+AAB+AAB+AAB+AAB+AAB+AAB+AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAUAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAHgAAPwcA/w8B/z8H//8P//4P7/wPh/AOB+AAB4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABoEHwABwD/AA8B/4AfA/+APwPHwD4Dw8B+A8PA/APnwPgB/4HwAf8D8AD+B+AAPAfAAAAPwAAAH4AAAB8AAAA/AAAAfgAAAHwAAAD4AAAB+AAAA/AAAAPgAAAH4AAAD8AAAA+A8AAfgfwAPwP+AD4H/gB8D58A/A8PAfgPDwHwD48D8Af/A+AH/gPAA/wDgAD4ACwIfAD+Af8B/wP/g/+B/4H/AP4AfAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAWAwH+AA//wB//4D//8H//+H//+H8D+P4B/PwA/PwA/PwA/PwAAPwAAPwAAPwAAPwAAPwAAPwAAPwAAPwAAPwAAPwAAPwAAPwAAPwAAPwA/PwA/PwA/P4B/H8D+H//+H//+D//8B//4A//wAH+AA4CADwAPAA8AHwAfAB8APgA+AD4AfAB8AHwA+AD4APgB8AHwAfAD4APgA+AHwAfAB8APgA+AD4APAB8AHwAeAD4APgA8ADwAPAACgIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAXAwD+AAD+AAD+AAD/AAH/AAH/AAH/AAH/AAP/gAP/gAP/gAP/gAP/wAf/wAfvwAfvwAfv4A/n4A/H4A/H4A/H4B/D8B//8B//8B//8D//+D//+D//+D8B+H8B/H8A/H4A/H4A/H4A/P4A/vwAfhgDAf+AB//gD//wH//4P//8f//+f4H+/gB//gB//AA//AA//AA//AA//AA//AA//AA//AA//AA//AA//AA//Dw//D4//H8//D+//B+//B///A///gf//gP/f4H+f//+P//+H///D///B///Af+PCQJ/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwB/AH8AfwAYA/4AP/4AP/8AP/8AP/+AP/+AP//AP//AP//gP//gP//wP//wP//4P//8P//8P//+P//+P/3/P/3/P/z/v/x/v/x///w///w///wf//wP//wP//wH//wH//wD//wD//wB//wA//wA//wAf/wAfxcDAf8AB//AH//wP//4P//4f//8fwH8/gD+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/AB+/gD+fwH8f//8P//4P//4H//wB//AAf8AHgQAP/AAAf/+AAf//4AP///AH///4D////A////wf///+H/gH/h/wA/4/4AH/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/4AH/H/AD/h/4B/4f///+D////A////wH///4A///8AH//+AAf/+AAA/8AASAz/gAH/wAP/4AP/4AP/4AP/4AH/4AD/4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAf4AAPwAAHgAB0EAH/wAAP//gAH//8AD///gB///8A////gf///8H////B/wB/w/4AP+P8AB/j/AAf4/wAH+P8AB/gAAAf4AAAH+AAAB/gAAAf4AAAP+AAAH/gAAH/4AAB/+AAA//gAAf/4AAP/+AAD//AAB//gAA//wAAf/4AAP/8AAH//AAD//gAB//wAA//4AAf/8AAP/+AAH//AAD//gAB//4AA//8AAP////j////4////+P////j////4////+P////j////4HQQAf/AAA//+AAf//wAP//+AH///wD///+B////wf///8AAAH/AAAA/4AAAH+AAAB/gAAAf4AAAH+AAAB/gAAAf4AAAH+AAAB/gAAA/4AAAf+AAP//AAD//wAA//4AAP/8AAD//AAA//4AAP//AAD//wAAAf8AAAD/gAAAf4AAAH+AAAB/gAAAf4AAAH+AAAB/gAAAf4AAAH+AAAD/gAAB/wf///8H////A////gH///wA///4AH//8AA//+AAB/8AAfBAAD/+AAA//gAAf/4AAH/+AAD//gAA//4AAf/+AAH//gAD//4AA//+AAf//gAH//4AD//+AA///gAf//4AH//+AD///gA///4Af//+AH/7/gD/+/4A//P+Af/z/gH/4/4D/+P+A//D/gf/w/4H/4P+D/+D/g/////v////7////+/////v////7////+/////v////4AAD/gAAA/4AAAP+AAAD/gAAA/4AAAP+AAAD/gAAA/4AAAP+AAAD/gAAA/4B0E////4P///+D////g////4P///+D////g////4P///+D/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/3/wAP///AD///8A////gP///8D////gf///4H////AAAD/wAAAP+AAAD/gAAAf4AAAH+AAAB/gAAAf4AAAH+AAAB/gAAAf4AAAH+H8AD/j/gA/4f+A/8H////A////gP///4B///8AP//+AB///AAH//AAAf/AAHgQAP/AAAf/+AAf//4AP///AH///4D////A////wf///+H8AAAB/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP////D////8/////P////z////8/////P////z////8/+Af/P/AD/z/gAf8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/4AH/H/AD/h/4B/4f///+D////A////wH///4A///8AH//+AAf/+AAA/8AAcBP////D////w////8P////D////w////8P////D////wAAA/8AAAP/AAAH/gAAB/4AAAf8AAAP/AAAD/wAAA/4AAAf+AAAH/AAAD/wAAA/8AAAP+AAAH/gAAB/wAAAf8AAAP+AAAD/gAAB/4AAAf8AAAH/AAAD/gAAA/4AAAP+AAAH/AAAB/wAAA/4AAAP+AAAD/gAAB/wAAAf8AAAH+AAAD/gAAA/4AAAf8AAAH/AAAB/gAAA/4AAAP+AAAD/AAAB4EAD/wAAH//gAD//8AB///gA///8Af///gP///8D////A/4B/wf8AP+H+AB/h/gAf4f4AH+H+AB/h/gAf4f4AH+H+AB/h/gAf4f8AP+H/gH/g////wP///8B///+Af///gH///4D////B////4f///+H/AD/j/gAf8/wAD/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P8AA/z/gAf8f8AP+H////h////4P///8B///+AP///AB///gAP//wAAf/gAHgQAP/AAAf/+AAf//4AP///AH///4D////A////wf///+H/gH/h/wA/4/4AH/P8AA/z/AAP8/wAD/P8AA/z/AAP8/wAD/P+AB/z/wA/8/+Af/P////z////8/////P////z////8/////P////wAP/P8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/gAAAP4f///+D////A////wH///4A///8AH//+AAf/+AAA/8AAMAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAACAB+AH8A/wD/AP8A/wB+ABgAAAAAAAAAAAAAAAAAAAAAAAAAAAAIAH4AfwD/AP8A/wD/AH4AGAAAAAAAAAAAAAAAAAAAAAAAAAAwCAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPAB+AP8A/wD/AP8AfgA8AFQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB///B///B///B///B///B///B///B///AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAbBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD+AAAB/wAAAf8AAAH/AAAB/wAAAf8AAAH/AAAB/wAAAf8AAf///wH///8B////Af///wH///8B////Af///wH///8AAf8AAAH/AAAB/wAAAf8AAAH/AAAB/wAAAf8AAAH/AAAA/gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABsEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAHAAAAH4AQAD/AOAD/wPgD/8P4D//v+D////g////4P+f/4D+H/4A+B/8APAf8ADAD8AAAAeAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAIwUHwAAB4B/wAAPgP/gAB+B//AAH4H/+AA/g/H4AH8D4PgA/wPg+AD+A+D4AfwD8fgD/AH/+AP4Af/wB/AA/+AP4AB/wB/gAD+AH8AAAAA/gAAAAH+AAAAA/wAAAAD+AAAAAfwAAAAD/AAAAAP4AAAAB/AAAAAP8AAAAB/gAAAAH8AAAAA/gAAAAH+AAAAAfwAAAAD+AAAAAf4AAAAD/AAAAAP4AAAAB/AD+AAP8Af8AA/gD/4AH8Af/wA/wD//AH+APx+AfwA+D4D+AD4Pgf4APg+B/AA/H4P4AD//A/gAH/8D8AAP/gPgAAf8A8AAAfAAOAgfAH+A/8H/4f/z//Pz8/Pz//H/4f/g/8B/gB4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB0EAH/wAAH//AAH//8AD///gB///8A////gP///4H////B/4D/w/4AP+P+AD/j/AAf4/wAH+P8AB/j/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AAAD/AAAA/wAAAP8AB/j/AAf4/wAH+P+AD/j/gA/4f+A/8H////A////gP///4B///8AP//+AB///AAH//AAAf/AAEwMAAeAAA+AAA+AAA+AAB+AAB+AAB+AAD+AAD8AAD8AAH4AAH4AAH4AAPwAAPwAAfwAAfgAAfgAA/gAA/AAA/AAB/AAB+AAB+AAD+AAD8AAD8AAH8AAH4AAH4AAPwAAPwAAPwAAfgAAfgAA/gAA/AAA/AAB/AAB+AAB+AAD+AAD8AAD8AAD8AAD4AAD4AADwAAANAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB8EAB/wAAAf8AAAH/AAAB/4AAA/+AAAP/gAAD/4AAA//AAAf/wAAH/8AAB//AAAf/wAAP/+AAD//gAA//4AAP/+AAD//wAB//8AAf7/AAH+/wAB/v+AA/5/gAP8f4AD/H+AA/x/wAf8P8AH+D/AB/g/wAf4P8AP+D/gD///4A///+AP///gH///8B////Af///wH///8D////g/4Af4P8AH+D/AB/g/wAf8f8AH/H+AA/x/gAP8f4AD/P+AA/7/AAH+IAQAP/wAAP//AAP//8AH///gD///8B////g////8P////H/wD/5/wAP+/4AB//+AAf//AAD//wAA//8AAP//AAD//wAA//8AAP//AAD//wAA//8AAP//AAD//wAA//8AAP//AAD//wAA//8AgP//A+D//wfw//8H8P//B/j//wf8//8D/v//Af///wD///8A////gH///4A//3/AH/5/8A/+P////D////4f////D////wf///8D////AP//PwA//B8MAj/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wD/AP8A/wCAE/4AA//+AAP//wAD//8AA///gAP//4AD///AA///wAP//+AD///gA///8AP///AD///4A////AP///wD///+A////gP///8D////A////4P///+D////w//9/8P//f/j//z/8//8//P//H/7//w/+//8P////B////wf///8D////Af///wH///8A////AP///wB///8AP///AD///wAf//8AH///AA///wAP//8AB///AAP//wAD//8AAf//AAH/HwQAP/gAAf//AAP//4AH///AD///4B////A////4f////H/gD/x/wAf8/4AD/v8AAf7/AAH+/wAB/v8AAf7/AAH+/wAB/v8AAf7/AAH+/wAB/v8AAf7/AAH+/wAB/v8AAf7/AAH+/wAB/v8AAf7/AAH+/wAB/v8AAf7/AAH+/wAB/v8AAf7/AAH+/wAB/v8AAf7/AAH+/4AD/n/AB/x/4A/8f////D////gf///wD///4Af//8AD//+AAf//AAA/+AAoBQAH/+AAAD///AAAf//+AAH///+AA////8AH////4A/////wH/////gf////+D/////8f/4Af/5/+AAf/n/wAA/+/+AAB///4AAH///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//+AAB///4AAH/3/wAA/+f/gAH/5//gB//j/////8H/////gf////+A/////wB////+AD////wAH///+AAH///gAAP//8AAAH/+AAGAMf/AB//wB//wD//4D//4D//4D//4B//4B//4Af/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AB/4AA/wAA/wAAPAAmBQAP/8AAAH//+AAB///+AAP///8AB////4AP////wB/////gP/////A/////8H/////4f/wA//h/8AA/+P/gAB/8/+AAH/z/wAAP/P/AAA/8/8AAD/z/wAAP/P/AAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAf/AAAAB/8AAAAP/wAAAB//AAAA//8AAAD//wAAAP//AAAA//8AAAH//wAAA///AAAH//4AAA///AAAH//4AAA///AAAH//4AAA///gAAH//8AAA///gAAH//8AAA///gAAD//8AAAf//gAAD//+AAAf//wAAD//+AAAf//wAAD//+AAAf//wAAD//+AAAf//4AAD///AAAP/////8//////z//////P/////8//////z//////P/////8//////z//////P/////8JgUAD//AAAB///gAAf///gAD////AAf///+AD////8Af////4D/////wP/////B/////+AAAAP/4AAAAP/gAAAAf/AAAAB/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAH/wAAAAf/AAAAD/4AAAAf/gAAP//+AAA///wAAD///AAAP//4AAA///AAAD//8AAAP//4AAA///wAAD///AAAP//+AAAAP/4AAAAP/gAAAAf/AAAAB/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAH/wAAAAf/AAAAD/4AAAA//h/////+D/////wP/////Af////4A/////AB////4AD////AAH///4AAH//+AAAD//AACkGAAAf/+AAAAAf/+AAAAA//+AAAAA//+AAAAB//+AAAAB//+AAAAD//+AAAAD//+AAAAH//+AAAAH//+AAAAP//+AAAAP//+AAAAf//+AAAAf//+AAAA///+AAAA///+AAAB///+AAAB///+AAAD///+AAAD///+AAAH///+AAAH///+AAAP///+AAAP/+/+AAAf/+/+AAAf/8/+AAA//8/+AAB//4/+AAB//4/+AAD//w/+AAD//w/+AAH//g/+AAH//g/+AAP//A/+AAP//A/+AAf/+A/+AAf/+A/+AA//8A/+AA//////+A//////+A//////+A//////+A//////+A//////+A//////+A//////+A//////+A//////+AAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAAAAA/+AAJgX/////8P/////w//////D/////8P/////w//////D/////8P/////w//////D/////8P/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/w/8AAP////AA/////AD////+AP////8A/////4D/////wP/////gP/////A/////8AAAAf/4AAAAf/gAAAA/+AAAAB/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8/+AAH/x/8AA/+H/4AH/4f/wA//g/////8D/////wH////+Af////4A/////AB////4AD////AAD///wAAD//8AAAB/+AACgFAAf/4AAAP//8AAB///4AAf///4AD////wAf////gD/////Af////+B/////4P/////x/wAAAAH/AAAAAf8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA//////j//////////////////////////////////////////////////////////////AA////4AB////AAD///4AAH///gAAf//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///4AAH///gAAf/f/AAD/5/+AAf/n/+AH/+P/////wf////+B/////4D/////AH////4AP////AAf///4AAf//+AAA///wAAAf/4AAlBf/////4//////j/////+P/////4//////j/////+P/////4//////j/////+P/////4AAAAf/gAAAD/+AAAAP/wAAAA//AAAAH/4AAAAf/gAAAB/+AAAAP/wAAAA//AAAAD/4AAAAf/gAAAB/+AAAAP/wAAAA//AAAAD/4AAAAf/gAAAB/+AAAAH/wAAAA//AAAAD/4AAAAf/gAAAB/+AAAAH/wAAAA//AAAAD/4AAAAP/gAAAB/+AAAAH/wAAAA//AAAAD/8AAAAP/gAAAB/+AAAAH/wAAAAf/AAAAD/8AAAAP/gAAAB/+AAAAH/wAAAAf/AAAAD/8AAAAP/gAAAA/+AAAAH/wAAAAf/AAAAD/8AAAAP/gAAAA/+AAAAH/wAAAAf/AAAAB/8AAAAP/gAAAA/+AAAAH/wAAAAf/AAAAKAUAB//gAAA///wAAP///wAB////gAP////AB////+AP////8B/////4H/////g//////D/+AH/8P/gAH/x/8AAP/n/wAA/+f+AAB/5/4AAH/n/gAAf+f+AAB/5/4AAH/n/gAAf+f+AAB/5/4AAH/n/gAAf+f/AAD/5/8AAP/j/4AB/8P/wAP/w//////B/////4H/////gP////8Af////gD/////Af////+D/////8P/////x//////n/8AD/+f/AAD/7/4AAH///gAAf//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//+AAB///4AAH/3/wAA/+f/wAP/5//////j/////8P/////wf////+A/////wB////+AD////wAH///+AAH///gAAD//wACgFAAf/4AAAP//8AAB///4AAf///4AD////wAf////gD/////Af////+B/////4P/////x//gB//n/4AB/+f/AAD/7/4AAH///gAAf//8AAA///wAAD///AAAP//8AAA///wAAD///AAAP//8AAA///4AAH///gAAf///AAD///+AAf///8AD//////////////////////////////////////////////////////////////AAf/4/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/4AAAAD/gAAAAP+P/////wf////+B/////4D/////AH////4AP////AAf///4AAf//+AAA///wAAAf/4AAPAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAOAD+Af8B/wH/g/+B/4H/AP8AfgAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAHwA/gH/Af+D/4P/gf8B/wD+AHwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADwIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAHwA/gH/Af+D/4P/gf8B/wD+AHwBwEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf///4H///+B////gf///4H///+B////gf///4H///+B////gf///4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACQFAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAf////+B/////4H/////gf////+B/////4H/////gf////+B/////4H/////gf////+AAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAB/4AAAAH/gAAAAf+AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAkBQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAMAAAAAD8AAAAA/4AHAAP/gB8AD/+AfwA//4H/AP//x/8D///P/w//////D/////8P/7///A/+H//wD/gf/8AP4B//gA+AH/4ADgAP+AAAAA/gAAAAB4AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAALgYB+AAAAHwH/gAAAPwf/4AAAfw//8AAAfw//+AAA/x//+AAB/x///AAB/z/B/AAD/j+B/AAH/D+A/AAP/D+A/AAP+D+B/AAf8D+B/AA/4B/n/AA/4B//+AB/wA//+AD/gA//8AH/gAf/4AH/AAP/wAP+AAD/AAf8AAAAAAf8AAAAAA/4AAAAAB/wAAAAAB/wAAAAAD/gAAAAAH/AAAAAAP+AAAAAAP+AAAAAAf8AAAAAA/4AAAAAA/4AAAAAB/wAAAAAD/gAAAAAH/gAAAAAH/AAAAAAP+AAAAAAf8AAAAAAf8AAAAAA/4AAAAAB/wAAAAAD/wAAAAAD/gAAAAAH/AAAAAAP+AAAAAAP+AA/wAAf8AD/8AA/4AH/+AA/4AP//AB/wAf//AD/gAf//gH/AA/5/gH/AA/gfwP+AA/gfwf8AA/Afwf8AA/Afw/4AA/gfx/wAA/g/z/wAA///j/gAAf//j/AAAf//D+AAAP//D+AAAH/+D8AAAB/4D4AAAAfgATAwH4AAf+AB//AD//gD//wH//wH//4P8f4P8P4P4P4P8P4P+/4H//wH//wD//gB//gA//AAf8AAHwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACYFAAf/gAAAP//wAAD///wAA////wAH////gA/////AH////+Af////4D/////wP/////B//AD/+H/4AH/4f/AAP/j/4AAf/P/AAA/8/8AAD/z/wAAP/P/AAA/8/8AAD/z/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAAAD/wAAAAP/AAAAA/8AAD/z/wAAP/P/AAA/8/8AAD/z/wAAP/P/gAB/8f/AAP/h/+AB/+H/8AP/4P/////A/////8B/////gH////+AP////wAf///+AA////wAA///8AAA///AAAAf/gAAaBAAAB8AAAA/AAAAPwAAAD8AAAB/AAAAfwAAAP8AAAD/AAAA/wAAAf4AAAH+AAAB/gAAA/wAAAP8AAAH/AAAB/gAAAf4AAAP+AAAD/AAAA/wAAAf4AAAH+AAAD/gAAA/wAAAP8AAAH/AAAB/gAAAf4AAAP8AAAD/AAAB/wAAAf4AAAH+AAAD/gAAA/wAAAP8AAAH+AAAB/gAAA/4AAAP8AAAD/AAAB/wAAAf4AAAH+AAAD/AAAA/wAAAf8AAAH+AAAB/gAAA/4AAAP8AAAD/AAAB/gAAAf4AAAH+AAAD/AAAA/wAAAP8AAAD+AAAA/gAAAPwAAAD8AAAA/AAAAPgAAAASAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACkGAAH/wAAAAAH/wAAAAAH/wAAAAAH/4AAAAAP/4AAAAAP/4AAAAAP/4AAAAAP/8AAAAAf/8AAAAAf/8AAAAAf/8AAAAAf/+AAAAA//+AAAAA//+AAAAA//+AAAAA//+AAAAB///AAAAB///AAAAB///AAAAB///AAAAB///gAAAD///gAAAD/3/gAAAD/3/gAAAD/3/wAAAH/j/wAAAH/j/wAAAH/j/wAAAH/j/4AAAP/h/4AAAP/B/4AAAP/B/4AAAP/B/8AAAf/A/8AAAf+A/8AAAf+A/8AAAf+A/8AAA/+Af+AAA/8Af+AAA////+AAA////+AAB/////AAB/////AAB/////AAB/////AAD/////gAD/////gAD/////gAD/////gAH/////wAH/gAD/wAH/gAD/wAH/gAD/wAP/gAD/4AP/gAB/4AP/AAB/4AP/AAB/4AP/AAB/8Af/AAB/8Af+AAA/8Af+AAA/8Af+AAA/8A/+AAA/+A/8AAAf+AKgYAA//wAAAAH//+AAAAf///gAAA////wAAD////8AAH////+AAP/////AAP/////AAf/////gA//////wA//wA//wB//AAP/4B/8AAD/4B/8AAD/4D/4AAB/8D/4AAB/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wAAA/8D/wA4A/8D/wD8A/8D/wH+A/8D/wH/A/8D/wH/g/8D/wH/g/8D/wH/w/8D/wD/4/8D/wB/8/8D/wA/+/8D/wAf//8D/wAf//8D/wAP//8D/4AH//8D/4AD//8B/8AB//4B/8AA//4B//AAf/4A//wA//wA//////wAf/////wAP/////4AP/////8AH/////8AD/////8AA/////8AAf///v8AAH//+H8AAA//wD8ARAx/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8AB/8ACoG/+AAAP/A/+AAAP/A//AAAP/A//AAAP/A//gAAP/A//gAAP/A//wAAP/A//wAAP/A//4AAP/A//4AAP/A//8AAP/A//8AAP/A//+AAP/A///AAP/A///AAP/A///gAP/A///gAP/A///wAP/A///wAP/A///4AP/A///4AP/A///8AP/A///8AP/A///+AP/A///+AP/A////AP/A////gP/A////gP/A/9//wP/A/9//wP/A/8//4P/A/8f/4P/A/8f/8P/A/8P/8P/A/8P/+P/A/8H/+P/A/8D//P/A/8D//v/A/8B//v/A/8B////A/8A////A/8A////A/8Af///A/8AP///A/8AP///A/8AH///A/8AH///A/8AD///A/8AB///A/8AB///A/8AA///A/8AA///A/8AAf//A/8AAP//A/8AAP//A/8AAH//A/8AAH//A/8AAD//A/8AAB//A/8AAB//A/8AAA//A/8AAA//A/8AAAf/A/8AAAf/AKQYAA//gAAAAH//8AAAAf///AAAB////wAAD////4AAH////8AAP////+AAf/////AAf/////AA//////gA//gA//gB//AAf/wB/8AAH/wB/8AAH/wD/4AAD/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/wAAB/4D/4AAD/4B/8AAH/wB/8AAH/wB//AAf/wA//gA//gA//////gAf/////AAf/////AAP////+AAH////8AAD////4AAB////wAAAf///AAAAH//8AAAAA//gAAA=';
// END generated display fonts
// BEGIN generated weather symbols
const weatherMasks={
 'S':[0x00000000,0x00018000,0x00018000,0x00018000,0x00018000,0x06018060,0x070000e0,0x038001c0,0x0183e180,0x000ff800,0x001ffc00,0x003ffe00,0x007fff00,0x007fff00,0x00ffff80,0x7cffffbe,0x7cffffbe,0x00ffff80,0x00ffff80,0x007fff00,0x007fff00,0x003ffe00,0x001ffc00,0x018ff980,0x0383e1c0,0x070000e0,0x06018060,0x00018000,0x00018000,0x00018000,0x00018000,0x00000000],
 'P':[0x00600000,0x00600000,0x3060c000,0x3861c000,0x1c038000,0x0c030000,0x00700000,0x01f00000,0x01c00000,0xf387c000,0xf31ff000,0x023ff800,0x00783c00,0x00f01e00,0x08e00e00,0x19c007c0,0x21c007f0,0x07c007f8,0x0fc0047c,0x1fc0001c,0x3c00001e,0x7800000e,0x7000000e,0x7000000e,0x7000001e,0x7800001c,0x3c00007c,0x1ffffff8,0x0ffffff0,0x07ffffc0,0x00000000,0x00000000],
 'C':[0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0007c000,0x001ff000,0x003ff800,0x00783c00,0x00f01e00,0x00e00e00,0x01c007c0,0x01c007f0,0x07c007f8,0x0fc0047c,0x1fc0001c,0x3c00001e,0x7800000e,0x7000000e,0x7000000e,0x7000001e,0x7800001c,0x3c00007c,0x1ffffff8,0x0ffffff0,0x07ffffc0,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000],
 'O':[0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0007c000,0x001ff000,0x003ff800,0x007ffc00,0x00fffe00,0x00fffe00,0x01ffffc0,0x01fffff0,0x07fffff8,0x0ffffffc,0x1ffffffc,0x3ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffc,0x3ffffffc,0x1ffffff8,0x0ffffff0,0x07ffffc0,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000],
 'R':[0x0007c000,0x001ff000,0x003ff800,0x007ffc00,0x00fffe00,0x00fffe00,0x01ffffc0,0x01fffff0,0x07fffff8,0x0ffffffc,0x1ffffffc,0x3ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffc,0x3ffffffc,0x1ffffff8,0x0ffffff0,0x07ffffc0,0x00000000,0x00000000,0x01e0f078,0x01c0e070,0x03c1e0f0,0x0381c0e0,0x0783c1e0,0x070381c0,0x0f0783c0,0x00000000,0x00000000],
 'T':[0x0007c000,0x001ff000,0x003ff800,0x007ffc00,0x00fffe00,0x00fffe00,0x01ffffc0,0x01fffff0,0x07fffff8,0x0ffffffc,0x1ffffffc,0x3ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffc,0x3ffffffc,0x1ffffff8,0x0ffffff0,0x07ffffc0,0x0001fc00,0x0003f800,0x0007f000,0x0007e000,0x000ff800,0x001fe000,0x0007c000,0x000f0000,0x000c0000,0x00180000,0x00200000],
 'N':[0x00000000,0x00000000,0x00400000,0x00e66380,0x01e66700,0x00fc3700,0x00fc3e00,0x007c3e00,0x047c1c20,0x07fc1fe8,0x101e381c,0x381f3838,0x1c0f7070,0x0e07f0e0,0x0707e1c0,0xfffffffe,0xfffffffe,0xfffffffe,0x0707f0e0,0x0e0ff070,0x1c0f781c,0x081e7808,0x07fe3fe0,0x043c1e20,0x007c3e00,0x00fc3f00,0x00fc3f00,0x01e66780,0x00e66700,0x00400200,0x00000000,0x00000000],
 'F':[0x0007c000,0x001ff000,0x003ff800,0x00783c00,0x00f01e00,0x00e00e00,0x01c007c0,0x01c007f0,0x07c007f8,0x0fc0047c,0x1fc0001c,0x3c00001e,0x7800000e,0x7000000e,0x7000000e,0x7000001e,0x7800001c,0x3c00007c,0x1ffffff8,0x0ffffff0,0x07ffffc0,0x00000000,0x00000000,0x3fffffc0,0x3fffffc0,0x3fffffc0,0x00000000,0x00000000,0x01fffffe,0x01fffffe,0x01fffffe,0x00000000],
 'W':[0x00000000,0x00000000,0x0003e000,0x0007f000,0x000ff800,0x001e3c00,0x001c1c00,0x001c1c00,0x00001df0,0x00003ff8,0x7ffffffc,0x7fffff1e,0x7fffee0e,0x00000e0e,0x0000000e,0x0000001e,0x1ffffffc,0x1ffffff8,0x1ffffff0,0x00000000,0x00000000,0x00000000,0x7fffe000,0x7ffff000,0x7ffff800,0x00003c00,0x00001c00,0x000e1c00,0x000f3c00,0x0007f800,0x0003f000,0x0001e000],
 'M':[0x0007c000,0x001ff000,0x003ff800,0x007ffc00,0x00fffe00,0x00fffe00,0x01ffffc0,0x01fffff0,0x07fffff8,0x0ffffffc,0x1ffffffc,0x3ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffe,0x7ffffffc,0x3ffffffc,0x1ffffff8,0x0ffffff0,0x07ffffc0,0x00000000,0x0000c000,0x01e0c078,0x01c0c070,0x03c0c0f0,0x038ffce0,0x078ffde0,0x0700c1c0,0x0f00c3c0,0x0000c000,0x0000c000],
 '?':[0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x07fc3fe0,0x07fc3fe0,0x07fc3fe0,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000],
};
const weatherMasksLine={
 'S':[0x00000000,0x00000000,0x00000000,0x00018000,0x00018000,0x00018000,0x01018000,0x03800080,0x01c001c0,0x0083e380,0x000ff900,0x001ffc00,0x003c1e00,0x00380e00,0x00700700,0x1e700700,0x1e70073c,0x0070073c,0x00700700,0x00380e00,0x003c1e00,0x001ffc00,0x004ff800,0x00e3e080,0x01c001c0,0x008000e0,0x0000c040,0x0000c000,0x0000c000,0x0000c000,0x00000000,0x00000000],
 'P':[0x00000600,0x00000600,0x00010600,0x00038608,0x0001c01c,0x00008038,0x00000710,0x00001fc0,0x000007c0,0x0007e0e0,0x000ff0e7,0x003ffce7,0x003c3c40,0x00781e00,0x00f00f00,0x00e007c0,0x03e007f0,0x07e007f8,0x0fe0043c,0x1e30081c,0x3c18100e,0x3800000e,0x3800000e,0x3800000e,0x3c00001c,0x1e00003c,0x0ffffff8,0x07fffff0,0x03ffffc0,0x00000000,0x00000000,0x00000000],
 'C':[0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0007e000,0x000ff000,0x003ffc00,0x003c3c00,0x00781e00,0x00f00f00,0x00e007c0,0x03e007f0,0x07e007f8,0x0fe0043c,0x1e30081c,0x3c18100e,0x3800000e,0x3800000e,0x3800000e,0x3c00001c,0x1e00003c,0x0ffffff8,0x07fffff0,0x03ffffc0,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000],
 'O':[0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0007e000,0x000ff000,0x003ffc00,0x003c3c00,0x00781e00,0x00f00f00,0x00e007c0,0x03e007f0,0x07e007f8,0x0fe0043c,0x1e30081c,0x3c18100e,0x3800000e,0x3800000e,0x3800000e,0x3c3ffc1c,0x1e3ffc3c,0x0ffffff8,0x07fffff0,0x03ffffc0,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000],
 'R':[0x00000000,0x0007e000,0x000ff000,0x003ffc00,0x003c3c00,0x00781e00,0x00f00f00,0x00e007c0,0x03e007f0,0x07e007f8,0x0fe0043c,0x1e30081c,0x3c18100e,0x3800000e,0x3800000e,0x3800000e,0x3c00001c,0x1e00003c,0x0ffffff8,0x07fffff0,0x03ffffc0,0x00000000,0x0060c180,0x0060c180,0x00c18300,0x00c18300,0x00c18300,0x00c18300,0x01830600,0x01830600,0x00000000,0x00000000],
 'T':[0x00000000,0x0007e000,0x000ff000,0x003ffc00,0x003c3c00,0x00781e00,0x00f00f00,0x00e007c0,0x03e007f0,0x07e007f8,0x0fe0043c,0x1e30081c,0x3c18100e,0x3800000e,0x3800000e,0x3800000e,0x3c00001c,0x1e00003c,0x0ffffff8,0x07fffff0,0x03ffffc0,0x0001f800,0x0003f000,0x0003f000,0x0007e000,0x000ff800,0x001fe000,0x0007c000,0x00070000,0x000e0000,0x00080000,0x00100000],
 'N':[0x00000000,0x00000000,0x00000000,0x00000000,0x00400000,0x00e00600,0x00700e00,0x00700c00,0x00381c00,0x00381800,0x001c3800,0x000e7000,0x000e6000,0x0007e000,0x0003c008,0x0ffffff8,0x0ffffff8,0x0ffffff8,0x0007e000,0x000f7000,0x000e7000,0x001e3800,0x003c1c00,0x003c1c00,0x00780e00,0x00780e00,0x00f00700,0x00400200,0x00000000,0x00000000,0x00000000,0x00000000],
 'F':[0x0007e000,0x000ff000,0x003ffc00,0x003c3c00,0x00781e00,0x00f00f00,0x00e007c0,0x03e007f0,0x07e007f8,0x0fe0043c,0x1e30081c,0x3c18100e,0x3800000e,0x3800000e,0x3800000e,0x3c00001c,0x1e00003c,0x0ffffff8,0x07fffff0,0x03ffffc0,0x00000000,0x00000000,0x00000000,0x0fffff80,0x0fffff80,0x00000000,0x00000000,0x00000000,0x00fffff8,0x00fffff8,0x00000000,0x00000000],
 'W':[0x00000000,0x00000000,0x0001f000,0x0003f800,0x00071c00,0x000e0e00,0x000c0600,0x000c0600,0x00000600,0x00000ff0,0x3ffffff8,0x3fffff1c,0x00007e0e,0x00000c06,0x00000c06,0x00000006,0x0000000e,0x0ffffffc,0x0ffffff8,0x00000070,0x00000000,0x00000000,0x00007000,0x00007800,0x3ffffc00,0x3fffe600,0x00000600,0x000c0600,0x000c0600,0x00071c00,0x0003f800,0x0001f000],
 'M':[0x00000000,0x0007e000,0x000ff000,0x003ffc00,0x003c3c00,0x00781e00,0x00f00f00,0x00e007c0,0x03e007f0,0x07e007f8,0x0fe0043c,0x1e30081c,0x3c18100e,0x3800000e,0x3800000e,0x3800000e,0x3c00001c,0x1e00003c,0x0ffffff8,0x07fffff0,0x03ffffc0,0x00000000,0x0060c180,0x0060c180,0x00c1c300,0x00c1c300,0x00cffb00,0x00cffb00,0x0183c600,0x0183c600,0x0000c000,0x00000000],
 '?':[0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x07fc3fe0,0x07fc3fe0,0x07fc3fe0,0x07fc3fe0,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000],
};
// END generated weather symbols
const isSymbol=field=>Object.hasOwn(weatherSources,field)&&field.endsWith('.icon');
let displayFontData=null;
function loadDisplayFonts(){
  if(displayFontData||!displayFontB64)return displayFontData;
  const raw=Uint8Array.from(atob(displayFontB64),c=>c.charCodeAt(0));
  const ns=raw[0],nh=raw[1],nc=raw[2],heights=[];
  for(let i=0;i<nh;i++)heights.push(raw[3+i]);
  const chars=new Map(),cStart=3+nh;
  for(let i=0;i<nc;i++)chars.set((raw[cStart+2*i]<<8)|raw[cStart+2*i+1],i);
  const oStart=cStart+2*nc,dStart=oStart+4*ns*nh*nc;
  displayFontData={raw,ns,nh,nc,heights,chars,oStart,dStart};
  return displayFontData;
}
function lookupDisplay(style,size,cp){
  const df=loadDisplayFonts();if(!df)return null;
  const si=style==='din'?0:style==='round'?1:-1;if(si<0)return null;
  const hi=df.heights.indexOf(size);if(hi<0)return null;
  const ci=df.chars.get(cp);if(ci===undefined)return null;
  const o=df.oStart+4*((si*df.nh+hi)*df.nc+ci),r=df.raw;
  const off=r[o]|(r[o+1]<<8)|(r[o+2]<<16)|(r[o+3]<<24);
  const rec=df.dStart+off;
  return {w:r[rec],h:size,rb:r[rec+1],off:rec+2,raw:r,gap:Math.max(2,Math.floor(size/14))};
}
function inRRect(dx,dy,w,h,rad){
  if(dx<0||dy<0||dx>=w||dy>=h)return false;
  const r=Math.max(0,Math.min(rad,Math.floor(Math.min(w,h)/2)));
  if(r<=1)return true;
  const cx=dx<r?r-1-dx:dx>=w-r?dx-(w-r):0;
  const cy=dy<r?r-1-dy:dy>=h-r?dy-(h-r):0;
  if(!cx||!cy)return true;
  return (2*cx+1)*(2*cx+1)+(2*cy+1)*(2*cy+1)<=4*r*r;
}
function drawRectItem(buf,W,item){
  const {x,y,w,size,red,inv}=item,r=item.r||0,st=item.stroke||0,dt=item.dither||0;
  const hollow=st>0&&w>2*st&&size>2*st,ir=r>st?r-st:0,val=inv?0:red?2:1;
  for(let j=0;j<size;j++)for(let i=0;i<w;i++){
    if(r>1&&!inRRect(i,j,w,size,r))continue;
    if(hollow&&inRRect(i-st,j-st,w-2*st,size-2*st,ir))continue;
    const ax=x+i,ay=y+j;
    if(dt===1&&(ax%3||ay%3))continue;
    if(dt===2&&((ax+ay)&1))continue;
    buf[ay*W+ax]=val;
  }
}
function drawBarItem(buf,W,item){
  const {x,y,w,size,red,inv}=item,r=item.r||0,dt=item.dither||0,pct=Math.max(0,Math.min(100,item.pct||0));
  const fw=Math.floor((w*pct)/100),val=inv?0:red?2:1;
  for(let j=0;j<size;j++)for(let i=0;i<fw;i++){
    if(r>1&&!inRRect(i,j,fw,size,r))continue;
    const ax=x+i,ay=y+j;
    if(dt===1&&(ax%3||ay%3))continue;
    if(dt===2&&((ax+ay)&1))continue;
    buf[ay*W+ax]=val;
  }
}
function drawCalItem(buf,W,H,item){
  const parsed=lunarAstro.parseYmd(item.date);if(!parsed)return;
  const [yr,mo,curDay]=parsed,ox=item.x,oy=item.y,cw=item.cw,rh=item.rh,rules=item.rules||0,showLunar=item.lunar||0;
  const plot=(ax,ay,red,inv)=>{if(ax>=0&&ay>=0&&ax<W&&ay<H)buf[ay*W+ax]=inv?0:red?2:1};
  const drawBox=(bx,by,bw,bh,rad,red,inv)=>{for(let j=0;j<bh;j++)for(let i=0;i<bw;i++)if(rad<=1||inRRect(i,j,bw,bh,rad))plot(bx+i,by+j,red,inv)};
  const textW=(s,px)=>{const f=fonts.get(px);let tw=0;for(const ch of s){const g=f?.get(ch.codePointAt(0));if(g)tw+=g[0]}return tw};
  const drawStr=(sx,sy,s,px,bold,red,inv)=>{
    const f=fonts.get(px);let cx=sx;
    for(const ch of s){
      const g=f?.get(ch.codePointAt(0));if(!g)continue;
      const sw=g[0],orig=(tx,ty)=>(((g[1+2*ty]<<8)|g[2+2*ty])&(0x8000>>tx))!==0;
      for(let ty=0;ty<px;ty++)for(let tx=0;tx<sw;tx++){
        if(orig(tx,ty)||(bold&&tx>0&&orig(tx-1,ty)&&(tx+1>=sw||!orig(tx+1,ty))))plot(cx+tx,sy+ty,red,inv);
      }
      cx+=sw;
    }
  };
  const hw=18;
  drawBox(ox,oy,5*cw-1,hw,3,false,false);
  drawBox(ox+5*cw+1,oy,2*cw-1,hw,3,true,false);
  ['一','二','三','四','五','六','日'].forEach((s,c)=>drawStr(ox+c*cw+Math.floor((cw-textW(s,12))/2),oy+3,s,12,true,false,true));
  const firstCol=(new Date(yr,mo-1,1).getDay()+6)%7;
  const dim=new Date(yr,mo,0).getDate();
  const rowCount=Math.floor((firstCol+dim+6)/7);
  const avail=item.size-hw-4;
  const step=rowCount*rh<=avail?rh:Math.floor(avail/rowCount);
  if(rules)for(let ri=1;ri<rowCount;ri++){const ry=oy+hw+4+ri*step-1;if(ry>oy+hw)drawBox(ox+2,ry,7*cw-4,1,0,false,false)}
  const tm=showLunar?lunarAstro.monthTerms(yr,mo):null;
  for(let d=1;d<=dim;d++){
    const idx=firstCol+d-1,col=idx%7,ri=Math.floor(idx/7);
    const cx=ox+col*cw,cy=oy+hw+4+ri*step,isToday=d===curDay,isWe=col>=5,ds=String(d);
    if(showLunar){
      const dayPx=step>=32?16:12,dayY=cy+(step>=32?1:0),subY=cy+(step>=32?18:12);
      if(isToday)drawBox(cx+2,cy+1,cw-4,step-3,4,true,false);
      drawStr(cx+Math.floor((cw-textW(ds,dayPx))/2),dayY,ds,dayPx,true,isWe&&!isToday,isToday);
      const lab=lunarAstro.label(yr,mo,d,tm);
      const stw=textW(lab.text,12);
      if(stw<=cw)drawStr(cx+Math.floor((cw-stw)/2),subY,lab.text,12,false,(lab.hi||isWe)&&!isToday,isToday);
    }else{
      const boxH=Math.min(step-2,22),boxY=cy+Math.floor((step-boxH)/2);
      if(isToday)drawBox(cx+3,boxY,cw-6,boxH,4,true,false);
      drawStr(cx+Math.floor((cw-textW(ds,16))/2),cy+Math.floor((step-16)/2),ds,16,true,isWe&&!isToday,isToday);
    }
  }
}
function paintParts(parts,w,size,pixel){
  let used=0,reserved=0;const issues=[],segments=[];
  const px=size%16?12:16,scale=size/px,font=fonts.get(px);
  const fits=v=>Number.isInteger(v)&&v>=0&&v<=w;
  parts.forEach(({text,gap,limit,field,max_chars,bold,font:dfont},j)=>{
    const bad=msg=>issues.push('第 '+(j+1)+' 段'+msg);
    if(!fits(gap)||!fits(limit))bad('请填 0 到 '+w+' 的整数');
    if(bold!==undefined&&bold!==1&&bold!==2)bad('字重无效');
    if(dfont!==undefined&&dfont!=='din'&&dfont!=='round')bad('字体无效');
    const space=fits(gap)?gap:0;
    const bound=field!==undefined;
    if(bound){
      if(!validKey(field))bad('字段 ID 需以字母或数字开头，支持小写、数字、_ 和 -');
      if(!Number.isInteger(max_chars)||max_chars<1||max_chars>80)bad('请设置 1 至 80 个字符');
      if([...text].length>max_chars)bad('超出 '+([...text].length-max_chars)+' 个字符');
      if(!limit)bad('需设置像素上限');
    }
    if(text||!bound)used+=space;
    const seg={start:used,chars:[]};segments.push(seg);
    if(!text&&!bound)bad('文字为空');
    if(new TextEncoder().encode(text).length>256)bad('文字超过 256 字节');
    if(isSymbol(field)){
      if(dfont!==undefined||bold===2)bad('图标不支持此样式');
      if(text.length!==1||!Object.hasOwn(weatherMasks,text))bad('请选天气图标');
      const table=bold===1&&typeof weatherMasksLine==='object'?weatherMasksLine:weatherMasks;
      const mask=table[text]||table['?'];
      if(used+size<=w)for(let y=0;y<size;y++)for(let x=0;x<size;x++)
        if(mask[Math.floor((2*y+1)*16/size)] & (0x80000000>>>Math.floor((2*x+1)*16/size)))pixel(used+x,y);
      seg.chars.push({ch:'图',width:size});used+=size;
    }else{
      let prevDisp=false,prevGap=0;
      for(const ch of text){
        const cp=ch.codePointAt(0);
        const dg=dfont?lookupDisplay(dfont,size,cp):null;
        if(dg){
          const pad=prevDisp?prevGap:0;
          seg.chars.push({ch,width:dg.w+pad});
          used+=pad;
          if(used+dg.w<=w)for(let y=0;y<dg.h;y++){
            const off=dg.off+y*dg.rb;
            for(let k=0;k<dg.w;k++)if(dg.raw[off+(k>>3)]&(128>>(k&7)))pixel(used+k,y);
          }
          used+=dg.w;prevDisp=true;prevGap=dg.gap;continue;
        }
        prevDisp=false;prevGap=0;
        const g=font.get(cp);
        const gw=g?g[0]*scale:0;
        seg.chars.push({ch,width:gw});
        if(!g){bad('缺字「'+ch+'」');continue}
        if(used+gw<=w){
          const sw=gw,sh=px*scale,wt=bold||0;
          const orig=(tx,ty)=>{const ry=Math.floor(ty/scale),rx=Math.floor(tx/scale);return (g[1+2*ry]*256+g[2+2*ry])&(32768>>rx)};
          const mid=(tx,ty)=>orig(tx,ty)||(wt>=1&&tx>0&&orig(tx-1,ty)&&(tx+1>=sw||!orig(tx+1,ty)));
          for(let ty=0;ty<sh;ty++)for(let tx=0;tx<sw;tx++){
            if(mid(tx,ty)||(wt===2&&ty>0&&mid(tx,ty-1)&&(ty+1>=sh||!mid(tx,ty+1))))pixel(used+tx,ty);
          }
        }
        used+=gw;
      }
    }
    seg.width=used-seg.start;
    if(limit>0&&seg.width>limit)bad('超出上限 '+(seg.width-limit)+' px');
    reserved+=space+(limit>0?limit:seg.width);
  });
  if(Math.max(used,reserved)>w)issues.push('全行超出 '+(Math.max(used,reserved)-w)+' px');
  return {issues,segments,used,reserved};
}
const sizes=[12,16,24,32,36,48,64],widgetNames=['文字','时间','小时','分钟','年份','月份','日期','星期','温度','月历','倒计日','当天进度'];
const clamp=(v,lo,hi)=>Math.max(lo,Math.min(hi,v)),clone=v=>JSON.parse(JSON.stringify(v));
const overlaps=(p,q)=>p.x<q.x+q.w&&p.y<q.y+q.size&&q.x<p.x+p.w&&q.y<p.y+p.size;
const darkOnly=op=>[1,3,8,11].includes(op);
function metric(item,c=editor.c){
  if(!item.widget)return item;
  const [op,x,y,s,ink,a,b]=item.widget,big=c.w===250,u=big?10:9;
  let w=s*(op===7?(big?16:14):u*([1,8,10].includes(op)?5:op===4?4:2)),size=s*(big?18:14);
  if(op===9){w=7*a;size=6*b+(big?16:13)}
  if(op===11){w=a;size=b}
  return {x,y,w,size,red:!!ink};
}
function widgetOK(t,c){
  if(!Array.isArray(t)||t.length!==8||!t.every(n=>Number.isInteger(n)&&n>=0&&n<=255))return false;
  const [op,x,y,s,ink,a,b,pad]=t,big=c.w===250;
  return c.w!==400&&op>0&&op<=11&&s>=1&&s<=8&&ink<=1&&!pad&&!(darkOnly(op)&&ink)&&
    (op!==9||s===1&&a>=(big?20:18)&&b>=(big?16:13))&&(op!==11||s===1&&a&&b)&&(op!==10||a+256*b<36525);
}
function widgetPreview(ctx,t,c){
  const [op,x,y,s,ink,a,b]=t,big=c.w===250,w=big?10:9,px=big?16:12;
  const d=new Date(),yr=d.getFullYear(),mo=d.getMonth()+1,dd=d.getDate();
  const day=Date.UTC(yr,mo-1,dd)/86400000-10957;
  const black='#101412',red='#be2728';
  ctx.fillStyle=ink?red:black;
  const glyph=(ch,left,top,k)=>{
    const g=fonts.get(px).get(ch.codePointAt(0)),cell=ch.charCodeAt(0)<256?w:big?16:14;
    if(!g)return;
    const dx=Math.floor((cell-g[0])/2);
    for(let j=0;j<(big?15:12);j++){
      const bits=256*g[1+j*2]+g[2+j*2];
      for(let i=0;i<g[0];i++)if(bits&(32768>>i))ctx.fillRect(left+(dx+i)*k,top+(1+j)*k,k,k);
    }
  };
  function num(n,left=x,top=y,digits=2,k=s){
    [...String(n).padStart(digits,'0')].forEach((ch,i)=>glyph(ch,left+i*w*k,top,k));
  }
  if(op===1){
    num(d.getHours());num(d.getMinutes(),x+3*w*s);
    for(const v of [4,big?10:8])ctx.fillRect(x+(2*w+3)*s,y+v*s,2*s,2*s);
  }else if(op<=6)num([0,0,d.getHours(),d.getMinutes(),yr,mo,dd][op],x,y,op===4?4:2);
  else if(op===7)glyph('日一二三四五六'[d.getDay()],x,y,s);
  else if(op===8){num(23,x+w*s);glyph('°',x+3*w*s,y,s);glyph('C',x+4*w*s,y,s)}
  else if(op===9){
    const first=(new Date(yr,mo-1,1).getDay()+6)%7;
    [...'一二三四五六日'].forEach((ch,i)=>{ctx.fillStyle=i<5?black:red;glyph(ch,x+i*a+Math.floor((a-(big?16:14))/2),y,1)});
    for(let i=1;i<=new Date(yr,mo,0).getDate();i++){
      const pos=first+i-1,X=x+pos%7*a,Y=y+(1+Math.floor(pos/7))*b,n=i>=10?2:1;
      ctx.fillStyle=i===dd?red:black;num(i,X+Math.floor((a-n*w)/2),Y,n,1);
      if(i===dd)ctx.fillRect(X+1,Y+(big?15:12),a-2,1);
    }
  }else if(op===10)num(Math.max(0,a+256*b-day),x,y,5);
  else if(op===11)ctx.fillRect(x,y,Math.floor((d.getHours()*60+d.getMinutes())*a/1440),b);
}
function payload(c,buf,items){
  if(c.w===400)return buf;
  const stride=c.w===250?16:13,plane=stride*c.w,base=c.w===250?8000:5520,out=new Uint8Array(base+144);
  let n=0;
  for(const item of items)if(item.widget){
    if(n<18)out.set(item.widget,base+8*n++);
    const {x,y,w,size}=metric(item);
    if(x>=0&&y>=0&&x+w<=c.w&&y+size<=c.h)for(let j=y;j<y+size;j++)buf.fill(0,j*c.w+x,j*c.w+x+w);
  }
  buf.forEach((v,i)=>{
    if(v){const y=Math.floor(i/c.w);out[(v===2?plane:0)+(i%c.w)*stride+(y>>3)]|=128>>(y%8)}
  });
  return out;
}
function paintBoard(ctx,e){
  const {items,c,buf}=e;
  for(let i=0;i<buf.length;i++)if(buf[i]){
    ctx.fillStyle=buf[i]===1?'#101412':'#be2728';ctx.fillRect(i%c.w,Math.floor(i/c.w),1,1);
  }
  if(c.w!==400){
    e.background=ctx.canvas.toDataURL();
    for(const row of items)if(row.widget&&widgetOK(row.widget,c))widgetPreview(ctx,row.widget,c);
  }
}
function studioName(r,i){
  if(!editor.board)return (i<3?'右侧 '+(i+1):'底部 '+(i-2));
  if(r.parts?.some(p=>p.field))return r.parts.map(p=>p.field?(weatherSources[p.field]?.[0]||sysSources[p.field]?.[0]||p.field):p.text).join(' · ');
  return r.widget?'◷ '+widgetNames[r.widget[0]]:r.shape==='cal'?'动态月历':r.shape==='bar'?'进度条'+(r.field?' · '+(sysSources[r.field]?.[0]||r.field):''):r.shape?'矩形':r.parts.map(p=>p.text).join(' ').slice(0,12)||'新文字';
}
function studioUpdate(rebuild=false){
  const e=editor,{items,c,board,sel}=e,r=items[sel],b=sel>=0&&sel<items.length?(board?metric(r):region(c,sel)):null;
  const halo=line('halo'),layers=line('layers'),paper=line('paper');
  paper.style.setProperty('--sx',800/c.w+'%');paper.style.setProperty('--sy',800/c.h+'%');
  if(rebuild){
    layers.replaceChildren(...items.map((v,i)=>button(studioName(v,i),()=>selectLayer(i))));
  }
  items.forEach((v,i)=>{
    const tab=layers.children[i];if(!tab)return;
    tab.textContent=studioName(v,i);tab.setAttribute('aria-pressed',String(i===sel));
    tab.classList.toggle('bad',!!line('rows').children[i]?.querySelector('small.bad'));
    line('rows').children[i].hidden=i!==sel;
  });
  line('empty').hidden=!!b;
  line('ops').hidden=!board||!items.length;
  line('freeTools').hidden=!board;
  line('native').hidden=!board||c.w===400;
  line('native').disabled=!e.valid;
  line('mode').hidden=c.w===400||!!e.device?.canvas_local;
  line('mode').textContent=board?'经典五行':'切换到自由画布';
  line('undo').disabled=!e.past.length;line('redo').disabled=!e.future.length;
  line('up').disabled=!b||sel===items.length-1;line('down').disabled=!b||!sel;
  line('copy').disabled=!b||items.length>=128;
  line('fit').hidden=!r?.parts;
  line('xy').textContent=b?[b.x,b.y].join(', ')+'  ·  '+b.w+' × '+(b.size&&board?b.size:b.h)+' px':'未选中';
  if(b&&r?.parts)line('xy').textContent+=' · 整框 '+Math.floor(b.w/b.size)+' 汉字 / '+Math.floor(b.w*2/b.size)+' 半角';
  halo.hidden=!b||![b.x,b.y,b.w,b.size].every(Number.isFinite)||b.w<1||b.size<1||b.x<0||b.y<0||b.x+b.w>c.w||b.y+(board?b.size:b.h)>c.h;
  halo.classList.toggle('locked',!board);
  if(!halo.hidden){
    halo.classList.toggle('thin',b.size<8);
    halo.classList.toggle('narrow',b.w<8);
    Object.assign(halo.style,{left:100*b.x/c.w+'%',top:100*b.y/c.h+'%',width:100*b.w/c.w+'%',height:100*(board?b.size:b.h)/c.h+'%'});
  }
  line('help').textContent=board?'可将「＋ 添加」拖入画布。拖动手柄缩放，方向键微调，Shift 加速。'+(c.w===400?'':' 时间取本机，温度以 23°C 示意。'):'点选区域修改来源。要移动、缩放或换色，请切换到自由画布。';
}
function selectLayer(i){
  editor.sel=i;studioUpdate();by('studio-aside').scrollTop=0;
}
function snapshot(){
  const defs=fieldList(editor.items,editor.board).map(p=>editor.definitions.get(p));
  return {items:clone(editor.items),sel:editor.sel,defs};
}
function checkpoint(state=snapshot()){
  const e=editor;if(!e.board)return;
  if(e.past.length>=50)e.past.shift();
  e.past.push(state);e.future=[];
}
function restoreDraft(s){
  const e=editor;
  e.config.elements=e.items=s.items;e.sel=s.sel;
  e.definitions.clear();
  fieldList(e.items,true).forEach((p,i)=>{if(s.defs?.[i]!==undefined)e.definitions.set(p,s.defs[i])});
  lineFields();
}
function historyStep(back){
  const e=editor;if(!e?.board||e.pending||e.storing)return;
  const [a,b]=back?[e.past,e.future]:[e.future,e.past];
  if(!a.length)return;b.push(snapshot());restoreDraft(a.pop());
}
function selectedMove(r,x,y){
  const b=metric(r),c=editor.c;
  x=clamp(x,0,c.w-b.w);y=clamp(y,0,c.h-b.size);
  if(r.widget){r.widget[1]=x;r.widget[2]=y}else{r.x=x;r.y=y}
}
function insertLayer(r,at){
  const e=editor;if(!e.board||e.items.length>=128||e.pending)return;
  let best=null,score=Infinity;
  const b=metric(r);
  if(at)best={x:Math.round(at[0]-b.w/2),y:Math.round(at[1]-b.size/2)};
  else for(let y=4;y<=e.c.h-b.size;y+=4)for(let x=4;x<=e.c.w-b.w;x+=4){
    const box={...b,x,y};
    if(e.items.some(o=>overlaps(box,metric(o))))continue;
    const distance=Math.abs(x-b.x)+Math.abs(y-b.y);
    if(distance<score){best=box;score=distance}
  }
  checkpoint();selectedMove(r,best?.x??b.x,best?.y??b.y);
  e.sel=e.items.push(r)-1;lineFields();
}
function deleteLayer(i){
  const e=editor;if(!e.board||e.pending||!e.items[i])return;
  checkpoint();e.items.splice(i,1);e.sel=Math.min(i,e.items.length-1);lineFields();
}
function reorder(dir){
  const e=editor,i=e.sel,j=i+dir;
  if(!e.items[i]||!e.items[j]||e.pending)return;
  checkpoint();[e.items[i],e.items[j]]=[e.items[j],e.items[i]];e.sel=j;lineFields();
}
line('grid').onclick=()=>line('grid').setAttribute('aria-pressed',String(line('paper').classList.toggle('grid')));
line('up').onclick=()=>reorder(1);line('down').onclick=()=>reorder(-1);
line('undo').onclick=()=>historyStep(true);line('redo').onclick=()=>historyStep(false);
line('copy').onclick=()=>{const r=clone(editor.items[editor.sel]),b=metric(r);selectedMove(r,b.x+8,b.y+b.size+4);insertLayer(r)};
line('blank').onclick=()=>{
  const e=editor;if(!e||e.pending||!confirm(e.board?'清空当前画布？可以撤销，应用前不会改屏。':'切换到空白自由画布？当前草稿会被替换，应用前不会改屏。'))return;
  if(!e.board)return freeDraft([]);
  checkpoint();restoreDraft({items:[],sel:-1});
};
line('fit').onclick=()=>{
  const r=editor.items[editor.sel];checkpoint();
  const t=paintParts(r.parts,editor.c.w,r.size,()=>{});
  r.w=clamp(r.parts.some(p=>p.auto)?t.used:Math.max(t.reserved,t.used),1,editor.c.w-r.x);lineFields();
};

function fitLargerText(r,maxW){
  const t=paintParts(r.parts,editor.c.w,r.size,()=>{});
  r.w=Math.min(maxW,Math.max(r.w,t.used,t.reserved));
}
function resizeLayer(r,base,dir,dx,dy){
  const c=editor.c,b=metric(base),left=dir.includes('w'),top=dir.includes('n');
  const maxW=left?b.x+b.w:c.w-b.x,maxH=top?b.y+b.size:c.h-b.y;
  const w=clamp(b.w+(left?-dx:dir.includes('e')?dx:0),1,maxW);
  const h=clamp(b.size+(top?-dy:dir.includes('s')?dy:0),1,maxH);
  const t=r.widget,big=c.w===250;
  if(!t){
    r.w=w;
    r.size=r.shape?h:sizes.filter(v=>v<=maxH).reduce((a,n)=>Math.abs(n-h)<Math.abs(a-h)?n:a,b.size);
    if(r.parts&&b.size!==r.size&&!r.parts.some(p=>p.auto))fitLargerText(r,maxW);
  }else if(t[0]===11){t[5]=w;t[6]=h}
  else if(t[0]===9){
    t[5]=clamp(Math.round(w/7),big?20:18,Math.floor(maxW/7));
    t[6]=clamp(Math.round((h-(big?16:13))/6),big?16:13,Math.floor((maxH-(big?16:13))/6));
  }else{
    const ratio=Math.abs(w/b.w-1)>Math.abs(h/b.size-1)?w/b.w:h/b.size;
    t[3]=clamp(Math.round(base.widget[3]*ratio),1,Math.min(8,Math.floor(maxW*base.widget[3]/b.w),Math.floor(maxH*base.widget[3]/b.size)));
  }
  const after=metric(r);selectedMove(r,left?b.x+b.w-after.w:b.x,top?b.y+b.size-after.size:b.y);
}
const paper=line('paper'),halo=line('halo');
for(const [dir,x,y] of [['nw',0,0],['n',50,0],['ne',100,0],['e',100,50],['se',100,100],['s',50,100],['sw',0,100],['w',0,50]]){
  const n=el('i','');n.dataset.dir=dir;
  Object.assign(n.style,{left:x+'%',top:y+'%',cursor:dir+'-resize'});halo.append(n);
}
function pagePt(ev){
  const rect=paper.getBoundingClientRect();
  return [(ev.clientX-rect.left)*editor.c.w/rect.width,(ev.clientY-rect.top)*editor.c.h/rect.height];
}
let gesture=null;
paper.onpointerdown=ev=>{
  const e=editor;
  if(!e||e.pending||gesture||ev.button!==0)return;
  const [x,y]=pagePt(ev),dir=ev.target.dataset.dir;
  let i=dir?e.sel:-1;
  if(!dir&&ev.target===halo)i=e.sel;
  if(!dir&&i<0)for(let j=e.items.length-1;j>=0;j--){
    const b=e.board?metric(e.items[j]):region(e.c,j);
    if(x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+(e.board?b.size:b.h)){i=j;break}
  }
  if(i<0&&!e.board)return;
  ev.preventDefault();paper.focus({preventScroll:true});selectLayer(i);
  if(!e.board||i<0)return;
  gesture={id:ev.pointerId,x,y,i,dir,before:snapshot(),owner:e};
  paper.setPointerCapture(ev.pointerId);halo.classList.add('active');
};
paper.onpointermove=ev=>{
  const g=gesture,e=editor;
  if(!g||g.id!==ev.pointerId||g.owner!==e||e.pending)return;
  const [x,y]=pagePt(ev),dx=Math.round(x-g.x),dy=Math.round(y-g.y);
  const r=e.items[g.i],base=g.before.items[g.i],b=metric(base);
  if(g.dir)resizeLayer(r,base,g.dir,dx,dy);
  else selectedMove(r,b.x+dx,b.y+dy);
  const box=line('rows').children[g.i],pos=metric(r);
  for(const input of box.querySelectorAll('[data-prop]')){
    const key=input.dataset.prop;
    input.value=key==='scale'?r.widget[3]:pos[key];
  }
  drawLines();
};
function finishPointer(ev,cancel){
  const g=gesture; if(!g||g.id!==ev.pointerId)return;
  gesture=null;halo.classList.remove('active');
  if(g.owner!==editor)return;
  if(cancel)restoreDraft(g.before);
  else if(JSON.stringify(editor.items)!==JSON.stringify(g.before.items)){checkpoint(g.before);lineFields()}
}
paper.onpointerup=ev=>finishPointer(ev,false);
paper.onlostpointercapture=ev=>finishPointer(ev,false);
paper.onpointercancel=ev=>finishPointer(ev,true);
by('lines').onkeydown=ev=>{
  const e=editor;if(!e?.board||e.pending||gesture||/INPUT|SELECT|TEXTAREA/.test(ev.target.tagName))return;
  if((ev.ctrlKey||ev.metaKey)&&['z','y'].includes(ev.key.toLowerCase())){
    ev.preventDefault();historyStep(ev.key.toLowerCase()==='z'&&!ev.shiftKey);return;
  }
  const r=e.items[e.sel];if(!r||ev.target!==paper)return;
  if(ev.key==='Delete'||ev.key==='Backspace'){ev.preventDefault();deleteLayer(e.sel);return}
  const step=ev.shiftKey?8:1,b=metric(r);
  const delta={ArrowLeft:[-step,0],ArrowRight:[step,0],ArrowUp:[0,-step],ArrowDown:[0,step]}[ev.key];
  if(delta){ev.preventDefault();checkpoint();selectedMove(r,b.x+delta[0],b.y+delta[1]);lineFields()}
};
function componentProperties(box,header,r,i){
  const pos=el('div','');pos.className='position';box.append(pos);
  const t=r.widget,op=t?.[0],b=metric(r),c=editor.c;
  let props=[['x','横坐标'],['y','纵坐标']];
  if(!t||op===11||op===9)props.push(['w','宽度'],['size',r.parts?'字号':'高度']);
  else props.push(['scale','倍率']);
  if(op!==9)props.push(['red','颜色']);
  if(op===10)props.push(['target','目标日期']);
  for(const [key,label] of props){
    const field=el('label',label),pick=key==='red'||(key==='size'&&r.parts),input=el(pick?'select':'input','');
    if(key==='red'){
      input.add(new Option('● 黑色','false'));input.add(new Option('● 红色','true'));input.disabled=darkOnly(op);
      input.style.color=b.red?'#b43028':'#131915';
    }else if(pick)for(const n of sizes)input.add(new Option(n+' px',n));
    else if(key==='target'){input.type='date';field.style.gridColumn='1/-1';input.min='2000-01-01';input.max='2099-12-31'}
    else{input.type='number';input.min=['x','y'].includes(key)?0:1;input.max=key==='scale'?8:key==='y'?c.h-1:key==='x'?c.w-1:key==='size'?c.h:c.w}
    if(key!=='red'&&key!=='target')input.dataset.prop=key;
    input.value=key==='target'?new Date((10957+t[5]+256*t[6])*86400000).toISOString().slice(0,10):key==='scale'?t[3]:b[key];
    input.oninput=()=>{
      checkpoint();
      const n=key==='red'?input.value==='true':pick?Number(input.value):input.valueAsNumber;
      if(!t){
        r[key]=n;
        if(key==='size'&&r.parts&&!r.parts.some(p=>p.auto)){
          fitLargerText(r,c.w-r.x);pos.querySelector('[data-prop=w]').value=r.w;
        }
      }
      else if(key==='target'){
        const days=n/86400000-10957;t[5]=days&255;t[6]=days>=0&&days<36525?days>>8:-1;
      }else if(key==='w'||key==='size'){
        const m=metric(r);resizeLayer(r,clone(r),key==='w'?'e':'s',n-m.w,n-m.size);
      }else t[{x:1,y:2,red:4,scale:3}[key]]=Number(n);
      if(key==='red')input.style.color=n?'#b43028':'#131915';
      drawLines();
    };
    if(op===9||op===11)input.onchange=()=>{if(['w','size'].includes(key))input.value=metric(r)[key]};
    field.append(input);pos.append(field);
  }
  header.append(button('删除',()=>deleteLayer(i)));
  if(darkOnly(op))box.append(el('p','标签局刷要求该组件使用黑色。'));
  if(op===9)box.append(el('p','月历自动标红周末表头和今天，宽高按整格调整。'));
  if(!t){
    const det=el('details','');det.className='style-box';
    det.append(el('summary','外观样式'));
    const sg=el('div','');sg.className='style-grid';det.append(sg);
    if(r.shape==='rect'||r.shape==='bar'){
      const rl=el('label','圆角 px'),ri=el('input','');ri.type='number';ri.min=0;ri.max=64;ri.value=r.r||0;
      ri.oninput=()=>{checkpoint();const v=Math.max(0,Math.min(64,Math.round(ri.valueAsNumber||0)));if(v)r.r=v;else delete r.r;drawLines()};
      rl.append(ri);sg.append(rl);
      if(r.shape==='rect'){
        const sl=el('label','描边 px（0 实心）'),si=el('input','');si.type='number';si.min=0;si.max=16;si.value=r.stroke||0;
        si.oninput=()=>{checkpoint();const v=Math.max(0,Math.min(16,Math.round(si.valueAsNumber||0)));if(v)r.stroke=v;else delete r.stroke;drawLines()};
        sl.append(si);sg.append(sl);
      }
      const dl=el('label','底纹'),ds=el('select','');
      [['0','无底纹'],['1','细点阵'],['2','棋盘格']].forEach(([v,n])=>ds.add(new Option(n,v)));
      ds.value=String(r.dither||0);
      ds.onchange=()=>{checkpoint();const v=Number(ds.value);if(v)r.dither=v;else delete r.dither;drawLines()};
      dl.append(ds);sg.append(dl);
    }
    if(r.shape==='bar'){
      const pl=el('label','百分比'),pi=el('input','');pi.type='number';pi.min=0;pi.max=100;pi.value=r.pct||0;
      pi.oninput=()=>{checkpoint();r.pct=Math.max(0,Math.min(100,Math.round(pi.valueAsNumber||0)));drawLines()};
      pl.append(pi);sg.append(pl);
      const fl=el('label','自动来源'),fs=el('select','');
      [['','固定百分比'],['progress.day','今日进度'],['progress.week','本周进度'],['progress.month','本月进度'],['progress.year','今年进度'],['moon.pct','月面照亮']].forEach(([v,n])=>fs.add(new Option(n,v)));
      fs.value=r.field||'';
      fs.onchange=()=>{checkpoint();if(fs.value){r.field=fs.value;const val=parseInt(sysFallback(fs.value),10);if(!Number.isNaN(val))r.pct=Math.max(0,Math.min(100,val))}else delete r.field;drawLines()};
      fl.append(fs);sg.append(fl);
    }
    if(r.shape==='cal'){
      const cwl=el('label','列宽 px'),cwi=el('input','');cwi.type='number';cwi.min=20;cwi.max=60;cwi.value=r.cw;
      cwi.oninput=()=>{checkpoint();r.cw=Math.max(20,Math.min(60,Math.round(cwi.valueAsNumber||32)));drawLines()};
      cwl.append(cwi);sg.append(cwl);
      const rhl=el('label','行高 px'),rhi=el('input','');rhi.type='number';rhi.min=22;rhi.max=50;rhi.value=r.rh;
      rhi.oninput=()=>{checkpoint();r.rh=Math.max(22,Math.min(50,Math.round(rhi.valueAsNumber||29)));drawLines()};
      rhl.append(rhi);sg.append(rhl);
      const ll=el('label','显示农历/节气'),ls=el('select','');
      [['0','仅公历'],['1','农历+节气+节日']].forEach(([v,n])=>ls.add(new Option(n,v)));
      ls.value=String(r.lunar||0);
      ls.onchange=()=>{checkpoint();r.lunar=Number(ls.value);drawLines()};
      ll.append(ls);sg.append(ll);
      const rl2=el('label','行分隔线'),rs=el('select','');
      [['0','无'],['1','显示']].forEach(([v,n])=>rs.add(new Option(n,v)));
      rs.value=String(r.rules||0);
      rs.onchange=()=>{checkpoint();r.rules=Number(rs.value);drawLines()};
      rl2.append(rs);sg.append(rl2);
    }
    if(r.shape!=='cal'){
      const il=el('label','反色白字 / 白遮罩'),is=el('select','');
      [['0','关闭'],['1','白色覆盖']].forEach(([v,n])=>is.add(new Option(n,v)));
      is.value=r.inv?'1':'0';
      is.onchange=()=>{checkpoint();if(is.value==='1')r.inv=true;else delete r.inv;drawLines()};
      il.append(is);sg.append(il);
    }
    box.append(det);
  }
}
// Pure astronomical lunar calendar + 24 solar terms + fixed holidays (UTC+8, no lookup tables).
const lunarAstro=(()=>{
  const rad=Math.PI/180,mod360=x=>((x%360)+360)%360;
  const termNames=['春分','清明','谷雨','立夏','小满','芒种','夏至','小暑','大暑','立秋','处暑','白露','秋分','寒露','霜降','立冬','小雪','大雪','冬至','小寒','大寒','立春','雨水','惊蛰'];
  const termMo=[3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,1,1,2,2,3];
  const mNames=['','正月','二月','三月','四月','五月','六月','七月','八月','九月','十月','冬月','腊月'];
  const dNames=['','初一','初二','初三','初四','初五','初六','初七','初八','初九','初十','十一','十二','十三','十四','十五','十六','十七','十八','十九','二十','廿一','廿二','廿三','廿四','廿五','廿六','廿七','廿八','廿九','三十'];
  const sFest={'1-1':'元旦','3-8':'妇女','5-1':'劳动','6-1':'儿童','10-1':'国庆','12-25':'圣诞'};
  const lFest={'1-1':'春节','1-15':'元宵','5-5':'端午','7-7':'七夕','8-15':'中秋','9-9':'重阳','12-8':'腊八'};
  const jdOf=(y,m,d)=>{if(m<=2){y--;m+=12}const a=Math.floor(y/100),b=2-a+Math.floor(a/4);return Math.floor(365.25*(y+4716))+Math.floor(30.6001*(m+1))+d+b-1524.5};
  const cstDay=jd=>Math.floor(jd+8/24+0.5);
  const dateOf=dn=>{let z=dn,a=z;if(z>=2299161){const q=Math.floor((z-1867216.25)/36524.25);a=z+1+q-Math.floor(q/4)}const b=a+1524,c=Math.floor((b-122.1)/365.25),dd=Math.floor(365.25*c),e=Math.floor((b-dd)/30.6001),day=b-dd-Math.floor(30.6001*e),mo=e<14?e-1:e-13;return [mo>2?c-4716:c-4715,mo,day]};
  const sunLon=jd=>{const t=(jd-2451545)/36525,l0=mod360(280.46646+36000.76983*t+0.0003032*t*t),m=mod360(357.52911+35999.05029*t-0.0001537*t*t)*rad,c=(1.914602-0.004817*t-0.000014*t*t)*Math.sin(m)+(0.019993-0.000101*t)*Math.sin(2*m)+0.000289*Math.sin(3*m),om=(125.04-1934.136*t)*rad;return mod360(l0+c-0.00569-0.00478*Math.sin(om))};
  const termJd=(y,m,deg)=>{let jd=jdOf(y,m,15);for(let i=0;i<8;i++){const df=mod360(deg-sunLon(jd)+180)-180;jd+=df/0.98564736}return jd};
  const nmJd=k=>{const t=k/1236.85,t2=t*t,t3=t2*t,t4=t3*t,jde=2451550.09766+29.530588861*k+0.00015437*t2-1.5e-7*t3+7.3e-10*t4,m=mod360(2.5534+29.10535670*k-1.4e-6*t2-1.1e-7*t3)*rad,mp=mod360(201.5643+385.81693528*k+0.0107582*t2+1.238e-5*t3-5.8e-8*t4)*rad,f=mod360(160.7108+390.67050284*k-0.0016118*t2-2.27e-6*t3+1.1e-8*t4)*rad,e=1-0.002516*t-7.4e-6*t2;return jde-0.40720*Math.sin(mp)+0.17241*e*Math.sin(m)+0.01608*Math.sin(2*mp)+0.01039*Math.sin(2*f)+0.00739*e*Math.sin(mp-m)-0.00514*e*Math.sin(mp+m)+0.00208*e*e*Math.sin(2*m)-0.00111*Math.sin(mp-2*f)-0.00057*Math.sin(mp+2*f)+0.00056*e*Math.sin(2*mp+m)-0.00042*Math.sin(3*mp)+0.00042*e*Math.sin(m+2*f)+0.00038*e*Math.sin(m-2*f)-0.00024*e*Math.sin(2*mp-m)};
  const nmLe=dn=>{let k=Math.floor((dn-2451550.5)/29.530588861);while(cstDay(nmJd(k+1))<=dn)k++;while(cstDay(nmJd(k))>dn)k--;return k};
  const mIdx=dn=>Math.floor(sunLon(dn-0.5-8/24)/30);
  const m11k=y=>nmLe(cstDay(termJd(y,12,270)));
  const lunar=(y,m,d)=>{
    const dn=cstDay(jdOf(y,m,d)),k=nmLe(dn),a11=m11k(y);
    const prev11=k<a11?m11k(y-1):a11,next11=k<a11?a11:m11k(y+1);
    let lp=-1;
    if(next11-prev11===13){let pi=mIdx(cstDay(nmJd(prev11)));for(let i=1;i<14;i++){const ci=mIdx(cstDay(nmJd(prev11+i)));if(ci===pi){lp=i-1;break}pi=ci}}
    const off=k-prev11,isLeap=lp>0&&off===lp,lm=(lp>0&&off>=lp?(off+9):(off+10))%12+1;
    const sy=k>=a11?y:y-1,ly=lm>=11&&off<3?sy:sy+(off>=2&&!(lp===1&&off===2)?1:0);
    return {ly,lm,ld:dn-cstDay(nmJd(k))+1,leap:isLeap,nextDn:cstDay(nmJd(k+1)),dn};
  };
  const terms=y=>termNames.map((name,i)=>({name,dn:cstDay(termJd(y,termMo[i],i*15))})).sort((a,b)=>a.dn-b.dn);
  const monthTerms=(y,m)=>{const out={};for(const t of terms(y)){const [ty,tm,td]=dateOf(t.dn);if(ty===y&&tm===m)out[td]=t.name}return out};
  const label=(y,m,d,tm)=>{
    const lu=lunar(y,m,d);
    if(!lu.leap&&lu.lm===12&&lu.nextDn-lu.dn===1)return {text:'除夕',hi:true,lu};
    const lf=!lu.leap&&lFest[lu.lm+'-'+lu.ld];if(lf)return {text:lf,hi:true,lu};
    const sf=sFest[m+'-'+d];if(sf)return {text:sf,hi:true,lu};
    const t=(tm||monthTerms(y,m))[d];if(t)return {text:t,hi:true,lu};
    if(lu.ld===1)return {text:(lu.leap?'闰':'')+mNames[lu.lm],hi:false,lu};
    return {text:dNames[lu.ld],hi:false,lu};
  };
  const monthStr=lu=>(lu.leap?'闰':'')+mNames[lu.lm]+dNames[lu.ld];
  const nextTerm=(y,m,d)=>{const dn=cstDay(jdOf(y,m,d));for(const yy of [y,y+1])for(const t of terms(yy))if(t.dn>=dn)return {name:t.name,days:t.dn-dn};return {name:'',days:0}};
  const stems=['甲','乙','丙','丁','戊','己','庚','辛','壬','癸'];
  const branches=['子','丑','寅','卯','辰','巳','午','未','申','酉','戌','亥'];
  const zodiac=['鼠','牛','虎','兔','龙','蛇','马','羊','猴','鸡','狗','猪'];
  const wdNames=['周日','周一','周二','周三','周四','周五','周六'];
  const isLeapYear=y=>(y%4===0&&y%100!==0)||y%400===0;
  const daysInMonth=(y,m)=>new Date(y,m,0).getDate();
  const parseYmd=s=>{if(typeof s!=='string'||!/^\d{4}-\d{2}-\d{2}$/.test(s))return null;const [y,m,d]=s.split('-').map(Number);if(y<1970||y>2099||m<1||m>12||d<1||d>daysInMonth(y,m))return null;return [y,m,d]};
  const isoWeek=(y,m,d)=>{const dn=cstDay(jdOf(y,m,d)),wd=(dn+7)%7,thu=dn+3-wd,[ty]=dateOf(thu);return Math.floor((thu-cstDay(jdOf(ty,1,1)))/7)+1};
  const ganzhiYear=ly=>{const s=((ly-4)%10+10)%10,b=((ly-4)%12+12)%12;return stems[s]+branches[b]+zodiac[b]+'年'};
  const moon=(y,m,d,hr=12)=>{
    const jd=jdOf(y,m,d)+(hr-8)/24,dn=cstDay(jdOf(y,m,d)),k=nmLe(dn),prev=nmJd(k),span=nmJd(k+1)-prev;
    let age=(jd-prev)/(span>0?span:29.530588861);age-=Math.floor(age);
    const pct=Math.max(0,Math.min(100,Math.round(50*(1-Math.cos(2*Math.PI*age)))));
    const label=age<0.035||age>=0.965?'新月':age<0.215?'峨眉月':age<0.285?'上弦月':age<0.465?'盈凸月':age<0.535?'满月':age<0.715?'亏凸月':age<0.785?'下弦月':'残月';
    return {pct,label};
  };
  const daysUntilSolar=(y,m,d,tm,td)=>{const nowDn=cstDay(jdOf(y,m,d));let t=cstDay(jdOf(y,tm,td));if(t<nowDn)t=cstDay(jdOf(y+1,tm,td));return t-nowDn};
  const daysUntilSpring=(y,m,d)=>{
    const nowDn=cstDay(jdOf(y,m,d));
    for(const yy of [y,y+1]){
      const a11=m11k(yy-1),b11=m11k(yy);let lp=-1;
      if(b11-a11===13){let pi=mIdx(cstDay(nmJd(a11)));for(let i=1;i<14;i++){const ci=mIdx(cstDay(nmJd(a11+i)));if(ci===pi){lp=i-1;break}pi=ci}}
      const cny=cstDay(nmJd(a11+(lp>0&&lp<=2?3:2)));
      if(cny>=nowDn)return cny-nowDn;
    }
    return 0;
  };
  const field=(key,now)=>{
    const y=now.getFullYear(),m=now.getMonth()+1,d=now.getDate(),hr=now.getHours(),mn=now.getMinutes(),wd=now.getDay(),pad=n=>String(n).padStart(2,'0');
    if(key==='date.ymd')return y+'-'+pad(m)+'-'+pad(d);
    if(key==='date.md')return m+'月'+d+'日';
    if(key==='date.ym')return y+'年'+m+'月';
    if(key==='date.year')return String(y);
    if(key==='date.day')return pad(d);
    if(key==='date.weekday')return wdNames[wd];
    if(key==='date.week')return '第'+isoWeek(y,m,d)+'周';
    if(key==='date.weeknum')return pad(isoWeek(y,m,d));
    const lu=lunar(y,m,d);
    if(key==='lunar.short')return monthStr(lu);
    if(key==='lunar.ganzhi')return ganzhiYear(lu.ly);
    if(key==='lunar.day')return dNames[lu.ld];
    if(key==='term.next')return nextTerm(y,m,d).name;
    if(key==='term.next_in'){const nt=nextTerm(y,m,d);return nt.days?nt.name+nt.days+'天':'今日'+nt.name}
    if(key==='moon.label')return moon(y,m,d,hr).label;
    if(key==='moon.pct')return moon(y,m,d,hr).pct+'%';
    if(key==='progress.day')return Math.floor((hr*60+mn)*100/1440)+'%';
    if(key==='progress.week')return Math.floor((((wd+6)%7)*1440+hr*60+mn)*100/(7*1440))+'%';
    if(key==='progress.month')return Math.floor(d*100/daysInMonth(y,m))+'%';
    if(key==='progress.year'){const doy=Math.floor((Date.UTC(y,m-1,d)-Date.UTC(y,0,0))/86400000);return Math.floor(doy*100/(isLeapYear(y)?366:365))+'%'}
    if(key==='countdown.newyear')return String(daysUntilSolar(y,m,d,1,1));
    if(key==='countdown.spring')return String(daysUntilSpring(y,m,d));
    return '';
  };
  return {lunar,monthTerms,label,monthStr,nextTerm,jdOf,cstDay,parseYmd,isoWeek,ganzhiYear,moon,daysUntilSolar,daysUntilSpring,field};
})();
// Pro showcase presets: multi-tag categories, mixed display digits, bolding, inverse pills, rounded Bento cards.
const proSubCats=['全部','远程字段','日历','时钟','日程','课程表','备忘录','天气','其他'];
const proLibrary=[
 ['classic','经典五行时钟',['时钟','天气']],
 ['api_clock','五行时钟 · 远程安排',['远程字段','时钟','天气','日程']],
 ['api_tasks','今日清单 · 远程待办',['远程字段','日程','备忘录']],
 ['pro_hub_master','全能中枢 · 6区总览',['日历','天气','日程','备忘录']],
 ['pro_hub_desk','书桌总控 · 课表+天气',['课程表','天气','日程','日历']],
 ['pro_hub_daily','每日杂志 · 日历+天气+清单',['日历','天气','日程','备忘录']],
 ['pro_hub_week','一周指挥台 · 周历+预报',['日历','课程表','天气','备忘录','日程']],
 ['pro_almanac_12h','现代黄历 · 十二时辰',['日历','天气','日程']],
 ['pro_cockpit_4col','四柱仪盘 · 天文+天气+倒数',['日历','天气','日程']],
 ['pro_cal_scores','月历评分 · 四维状态',['日历','日程','天气']],
 ['pro_hub_live','三合一中枢 · 时钟+天气+日历',['时钟','天气','日历','日程']],
 ['pro_hub_board','四分区看板 · 时钟+天气+课表',['时钟','天气','课程表','备忘录','日程']],
 ['pro_forecast','天气预报 · 瑞士海报',['天气']],
 ['pro_forecast_side','天气预报 · 侧栏卡片',['天气']],
 ['pro_study','日历 + 分段自习',['日历','日程','课程表']],
 ['pro_quote','每日一句 · 刊物',['其他']],
 ['pro_tasks','今日清单 · 卡片',['日程','备忘录']],
 ['pro_clock','桌面时钟 · 撕页日历',['时钟','日历']],
 ['pro_classic','经典时钟 · 升级版',['时钟','天气','日程']],
 ['pro_cal_time','日历 + 时间 · 双栏',['日历','时钟']],
 ['pro_cal_card','月历卡片 · 三色年历',['日历']],
 ['pro_cal_lunar','大格万年历 · 农历节气',['日历']],
 ['pro_cal_lunar_hub','增强万年历 · 日历+天气+进度',['日历','天气','日程','备忘录']],
 ['pro_cal_bento','月历仪表 · 倒数进度',['日历','日程']],
 ['pro_cal_day','大字日历 · 撕页海报',['日历','日程']],
 ['pro_cal_list','月历日程 · 倒计时',['日历','日程']],
 ['pro_cal_perpetual','万年历 · 大日卡',['日历']],
 ['pro_memo','手账备忘 · 折角信纸',['备忘录','日程']],
 ['pro_memo_small','便携便签 · 折角框',['备忘录','日程']],
 ['pro_timetable','课程周表 · 格线版',['课程表','日程']],
 ['pro_schedule_today','今日课表 · 时间轴',['课程表','日程']],
 ['pro_focus','专注番茄 · 仪表',['时钟','日程']],
 ['pro_door','门口提醒 · 卡片',['备忘录','其他']],
 ['pro_wifi','访客网络 · 铭牌',['其他']]
];
function proPreset(id,c,sample=false){
  if(id==='classic')return {width:c.w,rows:[0,1,2,null,null]};
  const remote=(field,text,limit,max_chars)=>({field,text:sample||editor.device.demo?text:globalFields.find(f=>f.field_id===field)?.value??'',gap:0,limit,max_chars});
  if(id==='api_clock')return {width:c.w,rows:[0,1,2,
    [remote('eink_clock_plan','19:30 复习数学',c.lower[2],12)],
    [remote('eink_clock_note','记得带伞',c.lower[2],12)]]};
  const remoteTasks=id==='api_tasks';
  if(remoteTasks)id='pro_tasks';
  const W=c.w,H=c.h,L=W===400,B=W===250,a=[];
  const value=field=>sample||editor.device.demo?weatherSources[field][1]:localValue(field);
  const sNow=()=>sample?new Date(2026,11,20,12,0):new Date();
  const sYmd=sample?'2026-12-20':(latestSysDate||lunarAstro.field('date.ymd',new Date()));
  const sval=field=>sample||editor.device.demo?sysSources[field][1]:localValue(field);
  const rc=(x,y,w,size,red=false,opt={})=>a.push({x,y,w,size,red,shape:'rect',...opt});
  const pBar=(x,y,w,size,red,field,r=2)=>{const v=parseInt(sval(field),10);a.push({x,y,w,size,red,shape:'bar',r,pct:Number.isNaN(v)?0:Math.max(0,Math.min(100,v)),field})};
  const calBox=(ox,oy,cw,rh,h,rules=0,lunar=0)=>a.push({x:ox,y:oy,w:7*cw,size:h,red:false,shape:'cal',cw,rh,date:sYmd,rules,lunar});
  const txt=(x,y,w,size,str,red=false,opt={},pOpt={})=>{
    const p=entry(str);if(pOpt.bold)p.bold=pOpt.bold;if(pOpt.font)p.font=pOpt.font;
    a.push({x,y,w,size,red,parts:[p],...opt});
  };
  const sysLive=(x,y,w,size,field,red=false,opt={},pOpt={},prefix='',suffix='')=>{
    const parts=prefix?[Object.assign(entry(prefix),pOpt.bold?{bold:pOpt.bold}:{})]:[];
    const gap=prefix?Math.max(2,Math.floor(size/4)):0;
    const tailW=suffix?[...suffix].length*size+2:0;
    const limit=w-(prefix?[...prefix].length*size+gap:0)-tailW;
    const p={...entry(sval(field),gap,limit),field,max_chars:sysSources[field][2]};
    if(pOpt.bold)p.bold=pOpt.bold;if(pOpt.font)p.font=pOpt.font;
    parts.push(p);
    if(suffix)parts.push(Object.assign(entry(suffix,2),pOpt.bold?{bold:pOpt.bold}:{}));
    a.push({x,y,w,size,red,parts,...opt});
  };
  const live=(x,y,w,size,key,red=false,opt={},pOpt={},prefix='')=>{
    const field='weather.'+key,parts=prefix?[Object.assign(entry(prefix),pOpt.bold?{bold:pOpt.bold}:{})]:[];
    const gap=prefix?Math.max(2,Math.floor(size/4)):0;
    const limit=w-(prefix?[...prefix].length*size+gap:0);
    const p={...entry(value(field),gap,limit),field,max_chars:weatherSources[field][2]};
    if(pOpt.bold)p.bold=pOpt.bold;if(pOpt.font)p.font=pOpt.font;
    parts.push(p);a.push({x,y,w,size,red,parts,...opt});
  };
  const widget=(op,x,y,k=1,red=0,u=0,v=0)=>a.push({widget:[op,x,y,k,red,u,v,0]});
  const calBlock=(ox,oy,cw,rh,today=20,rules=true,boldDay=1)=>{
    const hw=18,wd=['一','二','三','四','五'],we=['六','日'];
    const twOf=(str,sz)=>[...str].reduce((s,ch)=>s+(ch.charCodeAt(0)<128?sz/2:sz),0);
    const mkHdr=(labels)=>{
      const parts=[];let firstX=0,prevEnd=0;
      labels.forEach(([col,str])=>{
        const tw=twOf(str,12),cx=ox+col*cw+Math.floor((cw-tw)/2);
        if(!parts.length){firstX=cx;prevEnd=cx;}
        parts.push(Object.assign(entry(str,Math.max(0,cx-prevEnd)),{bold:1}));prevEnd=cx+tw;
      });
      a.push({x:firstX,y:oy+3,w:Math.min(W-firstX,ox+7*cw-firstX+2),size:12,red:false,inv:true,parts});
    };
    const packRow=(cells,cols,rowY,red)=>{
      let first=-1,last=-1;
      for(const c of cols)if(cells[c]!==null){if(first<0)first=c;last=c;}
      if(first<0)return;
      let str='';
      for(let c=first;c<=last;c++){
        const d=cells[c];
        const cell=d===null?'    ':(d.length===1?' '+d+'  ':d+'  ');
        str+=c===last?cell.trimEnd():cell;
      }
      const x=ox+first*cw+4;
      const p=entry(str);if(boldDay)p.bold=boldDay;
      a.push({x,y:rowY,w:Math.min(W-x,str.length*8+2),size:16,red,parts:[p]});
    };
    rc(ox,oy,5*cw-1,hw,false,{r:3});
    rc(ox+5*cw+1,oy,2*cw-1,hw,true,{r:3});
    mkHdr(wd.map((t,i)=>[i,t]));
    mkHdr(we.map((t,i)=>[5+i,t]));
    const weeks=[[null,'1','2','3','4','5','6'],['7','8','9','10','11','12','13'],['14','15','16','17','18','19','20'],['21','22','23','24','25','26','27'],['28','29','30','31',null,null,null]];
    weeks.forEach((wk,ri)=>{
      const ry=oy+hw+4+ri*rh,dy=ry+Math.floor((rh-20)/2);
      if(rules&&ri>0)rc(ox+2,ry-3,7*cw-4,1,false);
      const filtered=wk.map(d=>d&&Number(d)===today?null:d);
      packRow(filtered,[0,1,2,3,4],dy,false);
      packRow(filtered,[5,6],dy,true);
      const ti=wk.findIndex(d=>d&&Number(d)===today);
      if(ti>=0){
        const d=wk[ti],tw=d.length*8,tx=ox+ti*cw+Math.floor((cw-tw)/2);
        rc(ox+ti*cw+1,ry-1,cw-2,rh-4,true,{r:3});
        txt(tx,dy,tw+2,16,d,false,{inv:true},{bold:1});
      }
    });
  };
  if(id==='pro_forecast'&&L){
    rc(10,10,380,26,false,{r:4});
    a.push({x:20,y:15,w:360,size:16,red:false,inv:true,parts:[
      Object.assign(entry('实时天气'),{bold:2}),
      {...entry(value('weather.d0.date'),224,72),field:'weather.d0.date',max_chars:6}
    ]});
    rc(10,44,248,120,false,{r:8,stroke:2});
    live(20,60,48,48,'icon',false,{},{bold:1});
    live(72,54,180,48,'temp',false,{},{font:'din'});
    live(20,114,124,24,'condition',false,{},{bold:1});
    live(20,142,96,12,'range');
    a.push({x:122,y:142,w:128,size:12,red:false,parts:[
      entry('体感'),{...entry(value('weather.feels'),2,30),field:'weather.feels',max_chars:5},
      {...entry(value('weather.wind'),4,62),field:'weather.wind',max_chars:6}
    ]});
    rc(266,44,124,36,false,{r:6,stroke:2});
    a.push({x:276,y:50,w:106,size:24,red:false,parts:[
      Object.assign(entry('AQI'),{font:'din'}),
      {...entry(value('weather.aqi'),6,48),field:'weather.aqi',max_chars:3,font:'din'}
    ]});
    rc(266,86,124,78,false,{r:6,stroke:2});
    live(274,102,108,12,'chance',true);
    rc(274,125,108,1,false);
    live(274,136,108,12,'nowcast',true);
    rc(10,172,380,26,true,{r:4});
    live(20,177,360,16,'alert_or_wind',false,{inv:true},{bold:2});
    for(let i=0;i<4;i++){
      const cx=10+i*97,cy=206,k='d'+(i+1)+'.';
      rc(cx,cy,89,84,i===3,{r:6,stroke:2});
      rc(cx+2,cy+19,85,1,i===3);
      live(cx+10,cy+4,68,12,k+'date',i===3);
      live(cx+6,cy+25,36,36,k+'icon',false,{},{bold:1});
      live(cx+45,cy+35,38,16,k+'rain',i===3);
      live(cx+6,cy+65,78,12,k+'range');
    }
  }else if(id==='pro_forecast_side'&&L){
    rc(8,8,244,284,false,{r:8,stroke:2});
    rc(8,8,244,28,false,{r:6});
    a.push({x:18,y:14,w:224,size:16,red:false,inv:true,parts:[
      Object.assign(entry('实时天气'),{bold:2}),
      {...entry(value('weather.d0.date'),96,64),field:'weather.d0.date',max_chars:6,bold:1}
    ]});
    live(18,50,48,48,'icon',false,{},{bold:1});
    live(70,50,176,48,'temp',false,{},{font:'din'});
    live(18,108,224,24,'condition',false,{},{bold:1});
    live(18,138,224,16,'range',false,{},{bold:1},'今日');
    live(18,162,224,16,'feels',false,{},{bold:1},'体感');
    live(18,186,224,16,'humidity',false,{},{bold:1},'湿度');
    live(18,210,224,16,'wind',false,{},{bold:1});
    live(18,234,224,16,'chance',false,{},{bold:1});
    live(18,258,224,16,'nowcast',true,{},{bold:1});
    for(let i=0;i<4;i++){
      const cy=8+i*72,k='d'+(i+1)+'.';
      rc(260,cy,132,66,i===3,{r:6,stroke:2});
      live(266,cy+9,48,48,k+'icon',false,{},{bold:1});
      live(318,cy+8,68,16,k+'date',false,{},{bold:1});
      live(318,cy+27,64,12,k+'rain',i===3,{},{bold:1});
      live(318,cy+44,68,12,k+'range',false,{},{bold:1});
    }
  }else if(id==='pro_study'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(16,16,142,162,false,{r:10});
    rc(12,12,142,162,false,{inv:true,r:10});rc(12,12,142,162,false,{r:10,stroke:2});
    rc(12,12,142,34,true,{r:8});rc(12,32,142,14,true);
    txt(24,21,120,16,'2026 · 12月',false,{inv:true},{bold:2});
    txt(38,56,96,64,'19',false,{},{font:'din'});
    txt(32,140,104,12,'星期六 · 晴 23°',false,{},{bold:1});
    rc(12,184,142,104,false,{inv:true,r:10});rc(12,184,142,104,false,{r:10,stroke:2});
    rc(22,194,62,20,false,{r:3});txt(28,198,52,12,'今日进度',false,{inv:true},{bold:1});
    txt(22,222,118,32,'75%',true,{},{font:'din'});
    rc(22,266,122,10,false,{r:4,stroke:2});rc(25,269,86,4,false,{r:2});
    rc(166,12,222,276,false,{inv:true,r:10});rc(166,12,222,276,false,{r:10,stroke:2});
    txt(182,22,112,24,'分段自习',false,{},{bold:2});
    rc(310,24,60,22,true,{r:4});txt(321,29,40,12,'4 项',false,{inv:true},{bold:1});
    rc(182,54,190,2,false);
    [['18:30','英语听力',0],['19:10','数学练习',1],['20:00','整理笔记',2],['21:00','复盘错题',2]].forEach(([t,n,s],i)=>{
      const y=68+i*54;
      if(s===1){
        rc(178,y,198,44,false,{r:7});
        rc(186,y+12,52,20,true,{r:4});
        txt(194,y+16,38,12,t,false,{inv:true},{bold:1});
        txt(248,y+14,120,16,n,false,{inv:true},{bold:2});
      }else{
        rc(178,y,198,44,false,{r:7,stroke:s===2?2:1});
        rc(188,y+14,16,16,false,{r:3,stroke:2});
        if(s===0)rc(192,y+18,8,8,true,{r:2});
        txt(212,y+16,42,12,t,false,{},{bold:1});
        txt(256,y+14,112,16,n,false,{},{bold:1});
      }
    });
  }else if(id==='pro_quote'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(20,20,366,266,false,{r:4});
    rc(14,14,366,266,false,{inv:true,r:4});
    rc(14,14,366,266,false,{r:4,stroke:3});
    rc(21,21,352,252,false,{r:2,stroke:1});
    rc(34,34,88,26,true,{r:2});txt(46,39,68,16,'每日一句',false,{inv:true},{bold:2});
    txt(258,34,100,24,'NO.353',false,{},{font:'din'});
    rc(34,72,326,2,false);
    rc(36,94,8,8,true,{r:1});rc(48,94,8,8,true,{r:1});
    txt(36,118,320,32,'把今天做好，',false,{},{bold:2});
    txt(36,162,320,32,'明天自会明朗。',false,{},{bold:2});
    rc(34,224,326,2,false);
    txt(34,238,240,16,'2026年12月19日 · 星期六',false,{},{bold:1});
    rc(292,235,68,22,false,{r:2});txt(306,240,42,12,'阅读',false,{inv:true},{bold:1});
  }else if(id==='pro_tasks'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(14,14,372,272,false,{inv:true,r:10});rc(14,14,372,272,false,{r:10,stroke:2});
    rc(14,14,372,42,false,{r:8});rc(14,42,372,14,false);
    txt(30,24,180,24,'今日清单',false,{inv:true},{bold:2});
    rc(304,24,66,22,true,{r:4});txt(315,29,48,12,'TOP 4',false,{inv:true},{bold:1});
    ['整理书桌','复习错题','准备明天的书本','睡前阅读 30 分钟'].forEach((n,i)=>{
      const y=72+i*52;
      rc(28,y,344,42,false,{r:6,stroke:2});
      rc(38,y+9,34,24,i===0,{r:4});
      txt(47,y+13,20,16,'0'+(i+1),false,{inv:true},{bold:1});
      txt(84,y+13,276,16,n,false,{},{bold:2});
      if(remoteTasks){
        const box=a.at(-1);
        Object.assign(box.parts[0],remote('eink_task_'+(i+1),n,box.w,i===3?17:10));
      }
    });
  }else if(id==='pro_forecast'){
    const split=B?158:132,tw=B?102:90,th=B?36:32,ix=B?8:6;
    rc(3,3,split-2,H-6,false,{r:6,stroke:2});
    live(ix,B?8:6,th,th,'icon',false,{},{bold:1});
    live(ix+th+(B?4:2),B?9:7,tw,th,'temp',false,{},{font:'din'});
    rc(ix,B?50:42,B?44:40,B?18:16,false,{r:3});
    txt(ix+4,B?53:44,B?36:34,12,'AQI',false,{inv:true},{bold:1});
    live(ix+(B?48:43),B?52:44,32,12,'aqi',false,{},{bold:1});
    live(ix+(B?80:72),B?52:44,B?66:54,12,'range',false,{},{bold:1});
    rc(ix,B?73:62,split-(B?14:10),B?18:16,true,{r:3});
    live(ix+4,B?76:64,split-(B?22:18),12,'nowcast',false,{inv:true},{bold:1});
    live(ix,B?97:83,split-(B?14:10),12,'alert_or_wind',false,{},{bold:1});
    for(let i=0;i<2;i++){
      const cw=W-split-7,ch=Math.floor((H-10)/2),cy=3+i*(ch+4),cx=split+4,k='d'+(i+1)+'.';
      rc(cx,cy,cw,ch,false,{r:5,stroke:2});
      rc(cx,cy,cw,B?16:14,false,{r:4});rc(cx,cy+10,cw,5,false);
      live(cx+6,cy+2,cw-12,12,k+'date',false,{inv:true},{bold:1});
      live(cx+5,cy+(B?18:16),B?24:16,B?24:16,k+'icon',false,{},{bold:1});
      live(cx+(B?34:26),cy+(B?24:18),cw-(B?38:30),12,k+'rain',i===1,{},{bold:1});
      live(cx+(B?10:6),cy+(B?42:33),cw-(B?14:10),12,k+'range',false,{},{bold:1});
    }
  }else if(id==='pro_classic'){
    if(B){
      rc(3,2,155,76,false,{r:5,stroke:2});
      widget(4,7,4,1,0);txt(47,4,8,16,'-',false,{},{bold:1});
      widget(5,55,4,1,0);txt(75,4,8,16,'-',false,{},{bold:1});
      widget(6,83,4,1,0);
      txt(116,4,16,16,'周',false,{},{bold:1});widget(7,134,4,1,1);
      widget(2,5,22,3,1);
      rc(77,35,6,6,false,{r:1});rc(77,53,6,6,false,{r:1});
      widget(3,95,22,3,0);
      rc(161,2,86,76,false,{r:5,stroke:2});
      live(166,8,16,16,'icon',false,{},{bold:1});
      live(184,8,58,16,'temp',false,{},{font:'din'});
      rc(166,26,76,1,false);
      live(166,29,76,12,'condition',false,{},{bold:1});
      live(166,44,76,12,'range');
      live(166,59,76,12,'alert_or_wind',true,{},{bold:1});
      rc(3,79,244,2,true);
      rc(3,82,244,38,false,{r:5,stroke:2});
      rc(9,85,46,16,false,{r:3});txt(16,87,34,12,'19:30',false,{inv:true},{bold:1});
      txt(62,85,176,16,'复习数学',false,{},{bold:1});
      txt(10,104,228,12,'记得带伞 · 出门留意降雨',true,{},{bold:1});
    }else{
      rc(2,2,139,62,false,{r:5,stroke:2});
      widget(4,6,4,1,0);txt(42,5,6,12,'-',false,{},{bold:1});
      widget(5,48,4,1,0);txt(66,5,6,12,'-',false,{},{bold:1});
      widget(6,72,4,1,0);
      txt(106,5,14,12,'周',false,{},{bold:1});widget(7,120,4,1,1);
      widget(2,4,19,3,1);
      rc(69,29,6,6,false,{r:1});rc(69,43,6,6,false,{r:1});
      widget(3,85,19,3,0);
      rc(143,2,67,62,false,{r:5,stroke:2});
      live(146,5,16,16,'icon',false,{},{bold:1});
      live(163,5,44,16,'temp',false,{},{bold:1});
      rc(146,22,61,1,false);
      live(146,24,61,12,'condition',false,{},{bold:1});
      live(146,36,61,12,'range');
      live(146,49,61,12,'alert_or_wind',true,{},{bold:1});
      rc(2,66,208,2,true);
      rc(2,70,208,32,false,{r:5,stroke:2});
      rc(7,73,40,13,false,{r:3});txt(12,74,32,12,'19:30',false,{inv:true},{bold:1});
      txt(52,74,150,12,'复习数学',false,{},{bold:1});
      txt(8,87,194,12,'记得带伞 · 出门留意降雨',true,{},{bold:1});
    }
  }else if(id==='pro_cal_time'){
    if(B){
      rc(2,2,64,118,false,{r:6,stroke:2});
      widget(2,14,7,2,1);
      rc(16,45,36,2,false,{r:1});
      widget(3,14,49,2,0);
      rc(8,88,52,1,false);
      widget(4,14,93,1,0);
      rc(69,2,179,118,false,{r:6,stroke:2});
      widget(9,74,5,1,0,24,16);
    }else{
      rc(2,1,55,102,false,{r:5,stroke:2});
      widget(2,11,6,2,1);
      rc(13,37,30,2,false,{r:1});
      widget(3,11,42,2,0);
      rc(8,74,40,1,false);
      widget(4,11,78,1,0);
      rc(59,1,151,102,false,{r:5,stroke:2});
      widget(9,61,4,1,0,21,14);
    }
  }else if(id==='pro_cal_card'){
    if(B){
      rc(2,2,177,118,false,{r:6,stroke:2});
      widget(9,7,5,1,0,24,16);
      rc(182,2,66,118,false,{r:6,stroke:2});
      rc(182,2,66,22,true,{r:4});rc(182,16,66,8,true);
      txt(198,5,36,16,'年历',false,{inv:true},{bold:1});
      widget(4,195,28,1,0);
      rc(188,50,54,1,false);
      widget(5,191,56,1,1);txt(214,57,18,16,'月',true,{},{bold:1});
      rc(188,78,54,1,false);
      widget(6,191,83,1,0);txt(214,84,18,16,'日',false,{},{bold:1});
      rc(188,103,54,1,false);
      txt(202,105,28,12,'周日',true);
    }else{
      rc(2,1,150,102,false,{r:5,stroke:2});
      widget(9,4,4,1,0,21,14);
      rc(155,1,55,102,false,{r:5,stroke:2});
      rc(155,1,55,18,true,{r:4});rc(155,13,55,6,true);
      txt(170,4,28,12,'年历',false,{inv:true},{bold:1});
      widget(4,164,23,1,0);
      rc(160,41,45,1,false);
      widget(5,162,46,1,1);txt(183,47,16,12,'月',true,{},{bold:1});
      rc(160,64,45,1,false);
      widget(6,162,69,1,0);txt(183,70,16,12,'日',false,{},{bold:1});
      txt(166,87,14,12,'周',false,{},{bold:1});widget(7,183,86,1,1);
    }
  }else if(id==='pro_cal_bento'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(8,8,384,24,false,{r:5});
    a.push({x:18,y:12,w:364,size:16,red:false,inv:true,parts:[entry('2026-12-20 · 星期日'),entry('第 51 周',148)]});
    rc(6,38,228,222,false,{inv:true,r:7});rc(6,38,228,222,false,{r:7,stroke:2});
    calBlock(8,47,32,37,20,false,1);
    rc(240,38,152,74,false,{inv:true,r:7});rc(240,38,152,74,false,{r:7,stroke:2});
    [['日',55,false],['月',65,false],['年',96,true]].forEach(([lbl,pct,isRed],i)=>{
      const y=47+i*22;
      rc(248,y,24,14,isRed,{r:3});txt(254,y+1,14,12,lbl,false,{inv:true});
      rc(278,y+2,106,10,false,{r:3,stroke:2});
      rc(280,y+4,Math.round(102*pct/100),6,isRed);
    });
    rc(240,118,152,74,false,{inv:true,r:7});rc(240,118,152,74,false,{r:7,stroke:2});
    rc(248,126,56,16,false,{r:3});txt(252,128,48,12,'每日一句',false,{inv:true});
    txt(334,128,50,12,'354/365',true);
    txt(248,148,136,12,'把每一天过成值得回看',false,{},{bold:1});
    txt(248,167,136,12,'的日子，不必急着赶路',false,{},{bold:1});
    rc(240,198,152,62,false,{inv:true,r:7});rc(240,198,152,62,false,{r:7,stroke:2});
    rc(248,205,24,48,false,{r:4});
    txt(252,209,16,16,'元',false,{inv:true},{bold:1});txt(252,231,16,16,'旦',false,{inv:true},{bold:1});
    txt(277,205,84,48,'012',true,{},{font:'din'});
    txt(364,235,20,16,'天',false,{},{bold:2});
    rc(8,266,384,26,false,{inv:true,r:5});rc(8,266,384,26,false,{r:5,stroke:2});
    a.push({x:18,y:271,w:364,size:16,red:false,parts:[Object.assign(entry('冬月十二 · 冬季'),{bold:1}),Object.assign(entry('2 天后 · 冬至',130),{bold:1})]});
  }else if(id==='pro_cal_day'&&L){
    rc(8,8,384,284,false,{r:8,stroke:2});
    rc(16,16,368,26,false,{r:4});
    txt(26,21,230,16,'2026-12-20 · 星期日',false,{inv:true},{bold:1});
    txt(318,21,60,16,'第51周',false,{inv:true},{bold:1});
    rc(18,54,90,18,true,{r:3});txt(28,57,72,12,'本月进度',false,{inv:true},{bold:1});
    txt(20,78,86,12,'第 20 / 31 天',false,{},{bold:1});
    rc(18,96,90,8,false,{r:3,stroke:2});rc(20,98,55,4,true,{r:1});
    rc(18,116,90,18,false,{r:3});txt(28,119,72,12,'年度进度',false,{inv:true},{bold:1});
    txt(20,140,88,12,'第 354 / 365',false,{},{bold:1});
    txt(138,52,124,12,'DEC · 十二月',false,{},{bold:1});
    txt(144,68,116,64,'20',true,{},{font:'din'});
    txt(148,142,112,16,'冬月十二 · 冬',false,{},{bold:2});
    rc(292,54,90,18,true,{r:3});txt(302,57,72,12,'下个节气',false,{inv:true},{bold:1});
    txt(296,79,84,16,'冬至 · 2天',false,{},{bold:2});
    rc(292,116,90,18,false,{r:3});txt(302,119,72,12,'今日聚焦',false,{inv:true},{bold:1});
    txt(296,141,84,12,'整理下周计划',false,{},{bold:1});
    rc(16,174,368,26,true,{r:4});
    txt(24,179,352,16,'冬月十二 · 距元旦 12 天 · 距冬至 2 天',false,{inv:true},{bold:1});
    rc(18,212,24,24,false,{r:4});txt(22,216,16,16,'宜',false,{inv:true},{bold:2});
    txt(52,216,320,16,'整理桌面 · 复盘本周 · 早睡 · 阅读',false,{},{bold:1});
    rc(18,243,364,1,false);
    rc(18,252,24,24,true,{r:4});txt(22,256,16,16,'忌',false,{inv:true},{bold:2});
    txt(52,256,320,16,'熬夜刷屏 · 堆满待办 · 久坐不动',false,{},{bold:1});
  }else if(id==='pro_cal_list'&&L){
    rc(10,10,380,24,false,{r:5});
    txt(20,14,226,16,'2026 年 12 月 · 第 51 周',false,{inv:true},{bold:1});
    txt(338,14,44,16,'冬季',false,{inv:true},{bold:1});
    rc(8,42,230,246,false,{r:7,stroke:2});
    calBlock(11,50,32,41,20,true,1);
    rc(244,42,146,102,false,{r:7,stroke:2});
    txt(280,49,78,12,'· 距元旦 ·',false,{},{bold:1});
    txt(272,66,68,48,'12',true,{},{font:'din'});
    txt(344,94,24,16,'天',false,{},{bold:2});
    rc(256,118,122,1,false);
    txt(278,123,82,12,'2027-01-01',false,{},{bold:1});
    rc(244,152,146,136,false,{r:7,stroke:2});
    [['1. 冬至','2天',true],['2. 平安夜','4天',false],['3. 元旦','12天',false],['4. 期末周','24天',false],['5. 寒假','30天',false]].forEach(([n,d,hi],i)=>{
      const y=161+i*25;
      if(i>0)rc(252,y-4,130,1,false);
      txt(254,y,88,12,n,hi,{},{bold:1});
      txt(342,y,40,12,d,hi,{},{bold:1});
    });
  }else if(id==='pro_cal_perpetual'&&L){
    txt(14,9,170,24,'2026 年 12 月',false,{},{bold:2});
    rc(182,12,30,20,true,{r:3});txt(189,14,18,16,'冬',false,{inv:true},{bold:1});
    txt(322,13,68,16,'万年历',false,{},{bold:1});
    rc(10,40,242,188,false,{r:6,stroke:2});
    calBlock(19,46,32,30,20,false,1);
    rc(260,40,130,188,false,{r:6,stroke:2});
    txt(294,50,68,16,'星期日',true,{},{bold:2});
    txt(284,78,86,64,'20',false,{},{font:'round'});
    rc(274,150,102,1,false);
    txt(286,158,86,16,'冬月十二',false,{},{bold:2});
    txt(274,182,106,12,'2026 · 第 51 周',false,{},{bold:1});
    txt(286,202,86,12,'冬季 · 大雪',true,{},{bold:1});
    rc(10,236,380,24,true,{r:4});
    txt(22,240,356,16,'当前大雪  |  冬至 12 月 22 日 · 2 天后',false,{inv:true},{bold:1});
    rc(10,267,22,22,true,{r:3});txt(13,270,16,16,'宜',false,{inv:true},{bold:1});
    txt(38,270,154,16,'整理 · 复盘 · 阅读',false,{},{bold:1});
    rc(204,267,22,22,false,{r:3});txt(207,270,16,16,'忌',false,{inv:true},{bold:1});
    txt(232,270,158,16,'拖延 · 熬夜 · 久坐',false,{},{bold:1});
  }else if(id==='pro_memo'&&L){
    txt(30,14,116,24,'备忘录',true,{},{bold:2});
    rc(118,26,256,2,true);
    rc(18,64,14,200,true,{r:2});
    rc(40,48,312,232,true,{r:2,stroke:2});
    ['时间  12月20日 周日 上午 10:00','主题  本周进度整理与复盘','1. 核对桌面时钟与天气排版','2. 整理下周学习与运动安排','3. 准备冬至前家务与采购','4. 晚间留出 30 分钟阅读'].forEach((line,i)=>{
      const y=66+i*31;
      txt(54,y,282,16,line,false,{},{bold:1});
      rc(54,y+23,282,1,false);
      rc(362,y+2,16,16,false,{r:2,stroke:2});
    });
    txt(272,254,50,16,'NOTES',true,{},{bold:1});
    rc(328,256,24,24,true);rc(330,258,20,20,false,{inv:true});
    rc(330,258,18,3,true);rc(330,261,14,3,true);rc(330,264,10,3,true);rc(330,267,6,3,true);
  }else if(id==='pro_timetable'&&L){
    rc(10,8,380,22,false,{r:4});
    txt(18,11,236,16,'2026-12-20 · 第 51 周课表',false,{inv:true},{bold:1});
    txt(318,11,64,16,'冬季学期',false,{inv:true},{bold:1});
    rc(10,36,278,22,false,{r:3});rc(290,36,100,22,true,{r:3});
    a.push({x:18,y:40,w:262,size:12,red:false,inv:true,parts:[entry('节次',0),entry('一',26),entry('二',34),entry('三',34),entry('四',34),entry('五',34)].map(p=>Object.assign(p,{bold:1}))});
    a.push({x:302,y:40,w:76,size:12,red:false,inv:true,parts:[entry('六',0),entry('日',34)].map(p=>Object.assign(p,{bold:1}))});
    rc(10,60,380,204,false,{r:4,stroke:2});
    const rows=[
      ['08:00','数学','语文','英语','物理','化学','',''],
      ['08:50','语文','语文','数学','英语','语文','自习',''],
      ['09:50','英语','数学','语文','数学','英语','',''],
      ['10:40','物理','英语','物理','化学','生物','',''],
      ['14:20','化学','物理','化学','语文','数学','','阅读'],
      ['15:10','生物','化学','生物','历史','地理','',''],
      ['16:00','体育','信息','班会','体育','复盘','','']
    ];
    rows.forEach((r,i)=>{
      const y=67+i*27+(i>=4?8:0);
      if(i===4)rc(12,172,376,6,false,{dither:2});
      if(i>0&&i!==4)rc(14,y-5,372,1,false);
      const parts=[Object.assign(entry(r[0],0),{bold:1})];
      let prev=50;
      for(let d=1;d<=7;d++){
        const val=r[d]||'·',cx=16+44+(d-1)*46+(val==='·'?10:0);
        parts.push(entry(val,Math.max(2,cx-prev)));
        prev=cx+(val==='·'?6:24);
      }
      a.push({x:18,y,w:366,size:12,red:false,parts});
    });
    rc(10,270,380,22,false,{r:4,stroke:2});
    txt(18,274,228,12,'重点：数学错题 · 物理实验复盘',false,{},{bold:1});
    txt(308,274,76,12,'5 天后圣诞',true,{},{bold:1});
  }else if(id==='pro_hub_master'&&L){
    rc(6,6,388,22,false,{r:4});
    a.push({x:14,y:9,w:372,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      {...entry(sval('date.weekday'),6,34),field:'date.weekday',max_chars:2},
      entry('·',6),
      {...entry(sval('lunar.short'),6,96),field:'lunar.short',max_chars:6},
      {...entry(sval('term.next_in'),36,80),field:'term.next_in',max_chars:5}
    ]});
    rc(6,34,228,74,false,{r:6,stroke:2});
    live(12,48,36,36,'icon',false,{},{bold:1});
    live(52,42,130,36,'temp',false,{},{font:'din'});
    live(184,46,42,16,'aqi',false,{},{bold:1},'');
    txt(186,66,38,12,'AQI',true,{},{bold:1});
    live(14,88,64,12,'condition',false,{},{bold:1});
    live(80,88,60,12,'range');
    live(146,88,82,12,'alert_or_wind',true,{},{bold:1});
    rc(6,114,228,180,false,{r:6,stroke:2});
    calBox(8,118,32,29,172,0,0);
    rc(240,34,154,94,false,{r:6,stroke:2});
    [['月','progress.month',false],['年','progress.year',true]].forEach(([lbl,fk,r],i)=>{
      const y=42+i*18;
      txt(248,y,16,12,lbl,r,{},{bold:1});
      rc(266,y+1,118,9,false,{r:3,stroke:2});pBar(268,y+3,114,5,r,fk,2);
    });
    rc(248,80,32,40,false,{r:4});txt(256,83,16,16,'元',false,{inv:true},{bold:1});txt(256,101,16,16,'旦',false,{inv:true},{bold:1});
    sysLive(285,82,82,36,'countdown.newyear',true,{},{font:'din'});txt(369,100,18,16,'天',false,{},{bold:1});
    rc(240,134,154,106,false,{r:6,stroke:2});
    rc(248,141,62,16,true,{r:3});txt(255,143,48,12,'今日安排',false,{inv:true},{bold:1});
    [['09:50 数学错题',true],['14:20 物理整理',false],['19:30 睡前阅读',false]].forEach(([t,hi],i)=>{
      const y=166+i*23;
      rc(248,y+1,10,10,hi,{r:2,stroke:hi?0:2});
      txt(264,y,122,12,t,hi,{},{bold:1});
    });
    rc(240,246,154,48,false,{r:6,stroke:2});
    a.push({x:248,y:253,w:138,size:12,red:false,parts:[Object.assign(entry('日出'),{bold:1}),{...entry(value('weather.sunrise'),3,31),field:'weather.sunrise',max_chars:5,bold:1},Object.assign(entry('落',8),{bold:1}),{...entry(value('weather.sunset'),3,31),field:'weather.sunset',max_chars:5,bold:1}]});
    txt(248,272,138,12,'备忘：带伞 · 早睡复盘',true,{},{bold:1});
  }else if(id==='pro_hub_desk'&&L){
    rc(6,6,388,24,false,{r:4});
    a.push({x:14,y:10,w:296,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      {...entry(sval('date.weekday'),8,34),field:'date.weekday',max_chars:2},
      entry('·',6),
      {...entry(sval('lunar.short'),6,96),field:'lunar.short',max_chars:6}
    ]});
    live(318,10,68,16,'temp',false,{inv:true},{font:'din'});
    rc(6,36,220,198,false,{r:6,stroke:2});
    rc(14,43,72,16,false,{r:3});txt(24,45,52,12,'今日课表',false,{inv:true},{bold:1});
    sysLive(156,45,62,12,'date.week',true,{},{bold:1});
    [['08:00','英语听力','书房',false],['09:50','数学错题','当前',true],['14:20','物理实验','书桌',false],['19:30','晚间阅读','客厅',false]].forEach(([tm,n,tag,hi],i)=>{
      const y=67+i*40;
      rc(14,y,204,34,hi,{r:5,stroke:hi?0:2});
      rc(20,y+7,44,20,false,hi?{inv:true,r:3}:{r:3});
      txt(27,y+11,32,12,tm,hi,!hi?{inv:true}:{},{bold:1});
      txt(70,y+9,102,16,n,false,hi?{inv:true}:{},{bold:1});
      txt(176,y+11,36,12,tag,false,hi?{inv:true}:{},{bold:1});
    });
    rc(232,36,162,92,false,{r:6,stroke:2});
    live(240,42,36,36,'icon',false,{},{bold:1});
    live(282,42,104,16,'condition',false,{},{bold:1});
    live(282,62,104,12,'range');
    a.push({x:240,y:86,w:146,size:12,red:false,parts:[entry('体感'),{...entry(value('weather.feels'),2,30),field:'weather.feels',max_chars:5},{...entry(value('weather.wind'),4,62),field:'weather.wind',max_chars:6}]});
    live(240,104,146,12,'alert_or_wind',true,{},{bold:1});
    rc(232,134,162,50,false,{r:6,stroke:2});
    txt(240,141,56,12,'距元旦',false,{},{bold:1});
    sysLive(240,159,56,12,'progress.year',true,{},{bold:1},'年');
    sysLive(302,140,66,36,'countdown.newyear',true,{},{font:'din'});txt(370,156,18,16,'天',false,{},{bold:1});
    rc(232,190,162,44,false,{r:6,stroke:2});
    rc(240,196,36,14,true,{r:3});txt(246,197,24,12,'备忘',false,{inv:true},{bold:1});
    txt(282,197,104,12,'带伞·门卡·钥匙',false,{},{bold:1});
    a.push({x:240,y:215,w:146,size:12,red:false,parts:[Object.assign(entry('日出'),{bold:1}),{...entry(value('weather.sunrise'),3,31),field:'weather.sunrise',max_chars:5,bold:1},Object.assign(entry('落',8),{bold:1}),{...entry(value('weather.sunset'),3,31),field:'weather.sunset',max_chars:5,bold:1}]});
    for(let i=0;i<3;i++){
      const cx=6+i*131,k='d'+(i+1)+'.';
      rc(cx,240,125,54,i===2,{r:6,stroke:2});
      live(cx+8,246,42,12,k+'date',i===2,{},{bold:1});
      live(cx+8,262,24,24,k+'icon',false,{},{bold:1});
      live(cx+38,262,42,12,k+'rain',i===2,{},{bold:1});
      live(cx+38,277,78,12,k+'range');
    }
  }else if(id==='pro_hub_daily'&&L){
    const mNames=['','一月','二月','三月','四月','五月','六月','七月','八月','九月','十月','十一月','十二月'];
    const mAbbr=['','JAN','FEB','MAR','APR','MAY','JUN','JUL','AUG','SEP','OCT','NOV','DEC'];
    const mo=sNow().getMonth()+1;
    rc(6,6,388,24,false,{r:4});
    a.push({x:14,y:10,w:280,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      {...entry(sval('date.weekday'),8,34),field:'date.weekday',max_chars:2},
      entry('·',6),
      {...entry(sval('date.week'),6,68),field:'date.week',max_chars:4}
    ]});
    a.push({x:304,y:10,w:80,size:16,red:false,inv:true,parts:[entry('AQI'),{...entry(value('weather.aqi'),4,30),field:'weather.aqi',max_chars:3}]});
    rc(6,36,124,218,false,{r:6,stroke:2});
    txt(22,46,94,12,mAbbr[mo]+' · '+mNames[mo],false,{},{bold:1});
    sysLive(24,66,88,64,'date.day',true,{},{font:'round'});
    sysLive(24,138,96,16,'lunar.short',false,{},{bold:2});
    rc(16,160,104,1,false);
    sysLive(22,168,94,12,'term.next_in',true,{},{bold:1});
    rc(16,188,20,18,false,{r:3});txt(20,191,14,12,'宜',false,{inv:true});txt(42,191,80,12,'复盘 · 阅读',false,{},{bold:1});
    rc(16,214,20,18,true,{r:3});txt(20,217,14,12,'忌',false,{inv:true});txt(42,217,80,12,'熬夜 · 拖延',false,{},{bold:1});
    rc(136,36,132,218,false,{r:6,stroke:2});
    live(144,50,24,24,'icon',false,{},{bold:1});
    live(170,48,94,32,'temp',false,{},{font:'din'});
    live(144,86,116,16,'condition',false,{},{bold:1});
    live(144,106,116,12,'range');
    live(144,122,116,12,'nowcast',true);
    rc(144,139,116,1,false);
    for(let i=0;i<2;i++){
      const y=148+i*50,k='d'+(i+1)+'.';
      live(144,y,42,12,k+'date',i===1,{},{bold:1});
      live(214,y,42,12,k+'rain',i===1,{},{bold:1});
      live(144,y+16,24,24,k+'icon',false,{},{bold:1});
      live(172,y+22,88,12,k+'range');
    }
    rc(274,36,120,218,false,{r:6,stroke:2});
    rc(282,44,58,16,false,{r:3});txt(288,46,48,12,'今日清单',false,{inv:true});
    [['整理书桌',true],['复习错题',false],['早睡阅读',false]].forEach(([t,hi],i)=>{
      const y=68+i*24;
      rc(282,y+1,10,10,hi,{r:2,stroke:hi?0:2});txt(296,y,90,12,t,hi,{},{bold:1});
    });
    rc(282,144,104,1,false);
    rc(282,152,36,14,true,{r:3});txt(288,153,24,12,'备忘',false,{inv:true});
    live(282,172,104,12,'sunrise',false,{},{bold:1},'日出');
    live(282,188,104,12,'sunset',false,{},{bold:1},'日落');
    rc(282,210,104,1,false);
    a.push({x:282,y:217,w:104,size:12,red:true,parts:[
      Object.assign(entry('年'),{bold:1}),
      {...entry(sval('progress.year'),1,24),field:'progress.year',max_chars:4,bold:1},
      Object.assign(entry('元旦',4),{bold:1}),
      {...entry(sval('countdown.newyear'),1,18),field:'countdown.newyear',max_chars:3,bold:1},
      Object.assign(entry('天',1),{bold:1})
    ]});
    rc(282,235,104,8,false,{r:3,stroke:2});pBar(284,237,100,4,true,'progress.year',2);
    rc(6,260,388,32,true,{r:5});
    txt(20,268,360,16,'每日一句 · 把今天做好，明天自会明朗',false,{inv:true},{bold:1});
  }else if(id==='pro_hub_week'&&L){
    rc(6,6,388,24,false,{r:4});
    a.push({x:14,y:10,w:236,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ym'),0,98),field:'date.ym',max_chars:8},
      entry('·',6),
      {...entry(sval('date.week'),6,68),field:'date.week',max_chars:4}
    ]});
    live(256,10,64,16,'temp',false,{inv:true},{font:'din'});
    live(324,12,62,12,'range',false,{inv:true});
    rc(6,36,222,258,false,{r:6,stroke:2});
    [['一','英语听力 · 错题复盘',false],['二','语文阅读 · 运动30分',false],['三','数学套卷 · 整理笔记',false],['四','物理实验 · 提前预习',false],['五','周测复盘 · 书桌整理',false],['六','图书馆自习 · 采买',true],['日','冬至筹备 · 计划下周',true]].forEach(([d,p,hi],i)=>{
      const y=44+i*35;
      if(i>0)rc(14,y-3,206,1,false);
      rc(14,y+2,24,24,hi,{r:4});txt(20,y+6,16,16,d,false,{inv:true},{bold:1});
      txt(46,y+6,174,16,p,i===6,{},{bold:1});
    });
    rc(234,36,160,148,false,{r:6,stroke:2});
    rc(242,43,66,14,false,{r:3});txt(248,44,54,12,'未来 4 天',false,{inv:true});
    for(let i=0;i<4;i++){
      const y=62+i*30,k='d'+(i+1)+'.';
      if(i>0)rc(242,y-2,144,1,false);
      live(242,y+5,36,12,k+'date',i===3,{},{bold:1});
      live(280,y+2,16,16,k+'icon',false,{},{bold:1});
      live(300,y+5,32,12,k+'rain',i===3,{},{bold:1});
      live(334,y+5,54,12,k+'range');
    }
    rc(234,190,160,104,false,{r:6,stroke:2});
    rc(242,197,36,14,true,{r:3});txt(248,198,24,12,'备忘',false,{inv:true});
    sysLive(286,198,100,12,'countdown.newyear',true,{},{bold:1},'元旦 ','天');
    txt(242,219,144,12,'☐ 带伞与钥匙 · 复盘本',false,{},{bold:1});
    txt(242,238,144,12,'☐ 早睡 · 晚间阅读30分',false,{},{bold:1});
    rc(242,258,144,1,false);
    a.push({x:242,y:265,w:144,size:12,red:false,parts:[Object.assign(entry('日出'),{bold:1}),{...entry(value('weather.sunrise'),3,31),field:'weather.sunrise',max_chars:5,bold:1},Object.assign(entry('落',8),{bold:1}),{...entry(value('weather.sunset'),3,31),field:'weather.sunset',max_chars:5,bold:1}]});
  }else if(id==='pro_almanac_12h'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(6,6,388,288,false,{inv:true,r:8});rc(6,6,388,288,false,{r:8,stroke:2});
    rc(14,14,372,24,false,{r:4});
    a.push({x:22,y:18,w:234,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      entry('·',6),
      {...entry(sval('date.weekday'),6,36),field:'date.weekday',max_chars:2}
    ]});
    live(262,18,62,16,'temp',false,{inv:true},{font:'din'});
    a.push({x:328,y:20,w:54,size:12,red:false,inv:true,parts:[entry('AQI'),{...entry(value('weather.aqi'),2,24),field:'weather.aqi',max_chars:3}]});
    // Left flank: 2 stacked inverted pill sections
    rc(16,46,96,18,true,{r:3});txt(24,49,80,12,'节气月相',false,{inv:true},{bold:1});
    sysLive(18,70,92,12,'term.next_in',false,{},{bold:1});
    a.push({x:18,y:88,w:92,size:12,red:false,parts:[{...entry(sval('moon.label'),0,38),field:'moon.label',max_chars:3,bold:1},{...entry(sval('moon.pct'),6,26),field:'moon.pct',max_chars:4,bold:1}]});
    rc(16,112,96,18,false,{r:3});txt(24,115,80,12,'本周概览',false,{inv:true},{bold:1});
    sysLive(18,136,92,12,'date.week',false,{},{bold:1});
    sysLive(18,154,92,12,'progress.year',true,{},{bold:1},'年进度');
    // Center hero day framed with decorative corner brackets
    rc(124,46,152,126,false,{r:6,stroke:2});
    rc(130,52,140,114,true,{r:4,stroke:1});
    rc(138,58,124,14,false,{r:2});
    a.push({x:138,y:59,w:124,size:12,red:false,inv:true,parts:[
      {...entry(sval('date.ym'),0,60),field:'date.ym',max_chars:8,bold:1},
      {...entry(sval('lunar.short'),4,60),field:'lunar.short',max_chars:6,bold:1}
    ]});
    sysLive(154,78,96,64,'date.day',true,{},{font:'din'});
    sysLive(142,146,118,12,'lunar.ganzhi',false,{},{bold:1});
    // Right flank: Live weather + focus
    rc(288,46,96,18,true,{r:3});txt(296,49,80,12,'实时天气',false,{inv:true},{bold:1});
    live(290,70,16,16,'icon',false,{},{bold:1});live(310,72,72,12,'condition',false,{},{bold:1});
    live(290,91,92,12,'range');
    rc(288,112,96,18,false,{r:3});txt(296,115,80,12,'今日聚焦',false,{inv:true},{bold:1});
    txt(290,136,92,12,'09:50 数学错题',false,{},{bold:1});
    txt(290,154,92,12,'14:20 物理整理',false,{},{bold:1});
    // 4-badge status strip
    [0,1,2,3].forEach(i=>{
      const x=16+i*94,r=(i===1||i===3);
      rc(x,180,86,18,r,{r:3,stroke:r?0:2});
      if(i===0)sysLive(x+16,183,56,12,'lunar.ganzhi',false,{},{bold:1});
      else if(i===1)sysLive(x+26,183,38,12,'term.next',false,{inv:true},{bold:1});
      else if(i===2)sysLive(x+22,183,44,12,'moon.label',false,{},{bold:1});
      else sysLive(x+18,183,52,12,'date.week',false,{inv:true},{bold:1});
    });
    // Dual Yi / Ji rows + Alert/Wind side box
    rc(16,204,22,20,false,{r:3});txt(19,206,16,16,'宜',false,{inv:true},{bold:1});
    txt(44,208,216,12,'复盘本周 · 整理桌面 · 早睡阅读',false,{},{bold:1});
    rc(16,228,22,20,true,{r:3});txt(19,230,16,16,'忌',false,{inv:true},{bold:1});
    txt(44,232,216,12,'熬夜刷屏 · 堆满待办 · 久坐不动',false,{},{bold:1});
    rc(268,204,116,44,false,{r:4,stroke:2});
    live(276,210,100,12,'alert_or_wind',true,{},{bold:1});
    a.push({x:276,y:228,w:100,size:12,red:false,parts:[{...entry(value('weather.sunrise'),0,31),field:'weather.sunrise',max_chars:5,bold:1},Object.assign(entry('/',4),{bold:1}),{...entry(value('weather.sunset'),4,31),field:'weather.sunset',max_chars:5,bold:1}]});
    // Bottom 12-slot earthly-branch rhythm bar
    const branches=['子','丑','寅','卯','辰','巳','午','未','申','酉','戌','亥'];
    const states=['休','休','休','醒','专','专','午','专','动','休','读','休'];
    branches.forEach((b,i)=>{
      const x=16+i*31,hi=i===5;
      rc(x,254,28,32,hi,{r:3,stroke:hi?0:1});
      txt(x+8,257,14,12,b,false,hi?{inv:true}:{},{bold:1});
      txt(x+8,271,14,12,states[i],!hi&&(i===8||i===10),hi?{inv:true}:{});
    });
  }else if(id==='pro_cockpit_4col'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(6,6,388,288,false,{inv:true,r:8});rc(6,6,388,288,false,{r:8,stroke:2});
    rc(14,14,372,22,false,{r:4});
    a.push({x:22,y:17,w:240,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      {...entry(sval('date.weekday'),6,34),field:'date.weekday',max_chars:2},
      entry('·',4),
      {...entry(sval('lunar.short'),4,96),field:'lunar.short',max_chars:6}
    ]});
    live(269,17,53,16,'temp',false,{inv:true},{font:'din'});
    live(326,19,56,12,'range',false,{inv:true});
    // Left column: astronomy & live environment stats
    rc(14,44,104,132,false,{r:5,stroke:2});
    rc(20,50,92,16,false,{r:3});txt(30,52,72,12,'日照与环境',false,{inv:true},{bold:1});
    live(22,74,88,12,'sunrise',false,{},{bold:1},'日出');
    live(22,94,88,12,'sunset',false,{},{bold:1},'日落');
    rc(22,114,88,1,false);
    a.push({x:22,y:122,w:88,size:12,red:false,parts:[entry('湿度'),{...entry(value('weather.humidity'),4,36),field:'weather.humidity',max_chars:4}]});
    a.push({x:22,y:140,w:88,size:12,red:false,parts:[entry('紫外'),{...entry(value('weather.uv'),4,30),field:'weather.uv',max_chars:3}]});
    a.push({x:22,y:158,w:88,size:12,red:true,parts:[entry('AQI'),{...entry(value('weather.aqi'),6,30),field:'weather.aqi',max_chars:3}]});
    // Center: 4 vertical pillars + 4 framed tags
    rc(124,44,160,132,false,{r:5,stroke:2});
    [['今日','progress.day','24h',false],['本周','progress.week','W',false],['本月','progress.month','月',true],['全年','progress.year','年',true]].forEach(([t,fk,sub,r],i)=>{
      const x=130+i*38;
      txt(x+6,54,28,12,t,false,{},{bold:1});
      if(i===1)sysLive(x+4,76,32,12,'date.weeknum',false,{},{},'W');
      else txt(x+8,76,26,12,sub,false);
      rc(x+2,98,32,22,r,{r:3});
      sysLive(x+5,103,26,12,fk,false,{inv:true},{bold:1});
    });
    rc(130,130,148,1,false);
    [['date.weekday',false,128,35,5],['term.next',true,165,35,5],['moon.label',false,202,40,2],['moon.pct',false,244,35,8]].forEach(([fk,r,bx,bw,pad])=>{
      rc(bx,140,bw,26,false,{r:3,stroke:r?2:1});
      sysLive(bx+pad,147,bw-pad,12,fk,r,{},{bold:1});
    });
    // Right column: Live weather + Yi/Ji
    rc(290,44,96,132,false,{r:5,stroke:2});
    rc(296,50,84,16,true,{r:3});txt(306,52,64,12,'当前天气',false,{inv:true},{bold:1});
    live(298,72,24,24,'icon',false,{},{bold:1});
    live(324,78,60,12,'condition',false,{},{bold:1});
    live(298,101,80,12,'wind');
    live(293,118,90,12,'nowcast',true);
    rc(298,136,80,1,false);
    txt(298,142,80,12,'宜：整理复盘',false,{},{bold:1});
    txt(298,158,80,12,'忌：熬夜拖延',true,{},{bold:1});
    // Bottom left: quote + 2 progress bars
    rc(14,184,218,102,false,{r:5,stroke:2});
    rc(22,192,60,16,false,{r:3});txt(28,194,48,12,'每日一句',false,{inv:true},{bold:1});
    sysLive(162,194,62,12,'countdown.spring',true,{},{bold:1},'春节','天');
    txt(22,216,200,12,'把每一天过成值得回看的日子，',false,{},{bold:1});
    txt(22,232,200,12,'不必急着赶路，稳步向前即可。',false,{},{bold:1});
    txt(22,254,36,12,'月进度',false,{},{bold:1});rc(64,255,156,9,false,{r:3,stroke:2});pBar(66,257,152,5,false,'progress.month',2);
    txt(22,270,36,12,'年进度',true,{},{bold:1});rc(64,271,156,9,false,{r:3,stroke:2});pBar(66,273,152,5,true,'progress.year',2);
    // Bottom right: Hero countdown + next solar term
    rc(238,184,148,102,false,{r:5,stroke:2});
    rc(244,192,26,52,false,{r:4});
    txt(249,198,16,16,'元',false,{inv:true},{bold:1});txt(249,220,16,16,'旦',false,{inv:true},{bold:1});
    sysLive(275,194,85,48,'countdown.newyear',true,{},{font:'din'});
    txt(363,224,20,16,'天',false,{},{bold:2});
    rc(246,252,132,1,false);
    sysLive(246,262,134,12,'term.next_in',true,{},{bold:1},'节气：');
  }else if(id==='pro_cal_scores'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(6,6,388,288,false,{inv:true,r:8});rc(6,6,388,288,false,{r:8,stroke:2});
    rc(14,14,372,22,false,{r:4});
    a.push({x:22,y:17,w:238,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      {...entry(sval('date.weekday'),6,34),field:'date.weekday',max_chars:2},
      entry('·',4),
      {...entry(sval('lunar.short'),4,96),field:'lunar.short',max_chars:6}
    ]});
    live(266,17,50,16,'temp',false,{inv:true},{font:'din'});
    live(320,19,62,12,'condition',false,{inv:true});
    // Left: Dynamic monthly calendar framed cleanly
    rc(14,44,228,212,false,{r:6,stroke:2});
    calBox(16,52,32,34,196,1,0);
    // Right: 4 stacked scored habit/status cards
    rc(248,44,138,212,false,{r:6,stroke:2});
    rc(254,50,62,16,false,{r:3});txt(260,52,50,12,'今日状态',false,{inv:true},{bold:1});
    a.push({x:322,y:52,w:58,size:12,red:true,parts:[Object.assign(entry('AQI'),{bold:1}),{...entry(value('weather.aqi'),4,26),field:'weather.aqi',max_chars:3,bold:1}]});
    [['专注 (92)','先完成最难的一项任务',true],['运动 (80)','傍晚快走或拉伸 30 分',false],['阅读 (85)','睡前离线阅读 20 页',true],['睡眠 (78)','23:00 前放下手机休息',false]].forEach(([tag,note,r],i)=>{
      const y=72+i*45;
      if(i>0)rc(256,y-3,122,1,false);
      rc(256,y+1,62,15,r,{r:3});
      txt(261,y+2,54,12,tag,false,{inv:true},{bold:1});
      txt(256,y+22,124,12,note,false,{},{bold:1});
    });
    // Bottom full-width motto bar
    rc(14,262,372,24,false,{r:4,stroke:2});
    txt(28,268,344,12,'把每一天过成值得回看的日期，不必急着赶路，稳步向前。',false,{},{bold:1});
  }else if(id==='pro_hub_live'){
    if(B){
      rc(2,2,126,118,false,{r:6,stroke:2});
      widget(4,6,5,1,0);txt(46,5,8,16,'-');widget(5,54,5,1,0);txt(74,5,8,16,'-');widget(6,82,5,1,0);widget(7,108,5,1,1);
      widget(2,10,28,2,1);rc(58,38,5,5,false,{r:1});rc(58,51,5,5,false,{r:1});widget(3,72,28,2,0);
      txt(7,70,26,12,'今日',false,{},{bold:1});rc(34,71,89,10,false,{r:2,stroke:2});widget(11,36,73,1,0,85,6);
      a.push({x:7,y:91,w:116,size:12,red:true,parts:[
        {...entry(sval('lunar.short'),0,60),field:'lunar.short',max_chars:5,bold:1},
        {...entry(sval('term.next_in'),6,48),field:'term.next_in',max_chars:5,bold:1}
      ]});
      rc(131,2,117,64,false,{r:6,stroke:2});
      live(136,8,16,16,'icon',false,{},{bold:1});live(155,8,86,16,'temp',false,{},{font:'din'});
      live(136,28,62,12,'condition',false,{},{bold:1});
      live(136,44,58,12,'range');
      live(194,44,48,12,'humidity',true);
      rc(131,69,117,51,false,{r:6,stroke:2});
      rc(136,74,30,13,true,{r:3});txt(140,75,24,12,'备忘',false,{inv:true});
      txt(170,75,74,12,'19:30复习',false,{},{bold:1});
      a.push({x:136,y:93,w:109,size:12,red:false,parts:[Object.assign(entry('日出'),{bold:1}),{...entry(value('weather.sunrise'),2,31),field:'weather.sunrise',max_chars:5,bold:1},Object.assign(entry('落',4),{bold:1}),{...entry(value('weather.sunset'),2,31),field:'weather.sunset',max_chars:5,bold:1}]});
    }else{
      rc(2,2,108,100,false,{r:5,stroke:2});
      widget(5,6,4,1,0);txt(25,5,6,12,'-');widget(6,31,4,1,0);txt(74,5,14,12,'周');widget(7,89,4,1,1);
      widget(2,8,23,2,1);rc(50,30,4,4,false,{r:1});rc(50,40,4,4,false,{r:1});widget(3,61,23,2,0);
      txt(6,59,26,12,'今日',false,{},{bold:1});rc(31,60,74,9,false,{r:2,stroke:2});widget(11,33,62,1,0,70,5);
      a.push({x:6,y:79,w:98,size:12,red:true,parts:[
        {...entry(sval('lunar.short'),0,60),field:'lunar.short',max_chars:5,bold:1},
        Object.assign(entry('·',1),{bold:1}),
        {...entry(sval('term.next'),1,24),field:'term.next',max_chars:2,bold:1}
      ]});
      rc(113,2,97,56,false,{r:5,stroke:2});
      live(118,6,16,16,'icon',false,{},{bold:1});live(136,6,68,16,'temp',false,{},{bold:1});
      live(118,24,86,12,'condition',false,{},{bold:1});
      live(118,39,86,12,'range');
      rc(113,61,97,41,false,{r:5,stroke:2});
      rc(118,66,28,12,true,{r:3});txt(120,66,24,12,'备忘',false,{inv:true});
      txt(150,66,56,12,'19:30复习',false,{},{bold:1});
      txt(118,83,88,12,'带伞 · 复盘',false,{},{bold:1});
    }
  }else if(id==='pro_hub_board'){
    if(B){
      rc(2,2,122,50,false,{r:5,stroke:2});
      widget(2,6,9,2,1);rc(50,18,4,4,false,{r:1});rc(50,30,4,4,false,{r:1});widget(3,58,9,2,0);widget(7,104,17,1,1);
      rc(127,2,121,50,false,{r:5,stroke:2});
      live(132,7,16,16,'icon',false,{},{bold:1});live(151,7,90,16,'temp',false,{},{font:'din'});
      live(130,29,61,12,'condition',false,{},{bold:1});live(191,29,55,12,'range');
      rc(2,55,122,65,false,{r:5,stroke:2});
      rc(7,60,54,14,false,{r:3});txt(10,61,48,12,'今日课表',false,{inv:true});
      rc(7,78,112,17,true,{r:3});txt(12,80,104,12,'09:50 数学错题',false,{inv:true},{bold:1});
      txt(12,100,104,12,'14:20 物理整理',false,{},{bold:1});
      rc(127,55,121,65,false,{r:5,stroke:2});
      rc(132,60,30,14,true,{r:3});txt(135,61,24,12,'清单',false,{inv:true});
      a.push({x:174,y:61,w:66,size:12,red:true,parts:[Object.assign(entry('元旦'),{bold:1}),{...entry(sval('countdown.newyear'),2,20),field:'countdown.newyear',max_chars:3,bold:1},Object.assign(entry('天',2),{bold:1})]});
      txt(132,80,108,12,'☐ 带伞与钥匙',false,{},{bold:1});
      txt(132,100,108,12,'☐ 睡前阅读30分',false,{},{bold:1});
    }else{
      rc(2,2,106,42,false,{r:5,stroke:2});
      widget(2,6,8,2,1);rc(44,15,4,4,false,{r:1});rc(44,25,4,4,false,{r:1});widget(3,51,8,2,0);widget(7,91,15,1,1);
      rc(111,2,99,42,false,{r:5,stroke:2});
      live(116,6,16,16,'icon',false,{},{bold:1});live(134,6,70,16,'temp',false,{},{bold:1});
      live(116,25,88,12,'condition',false,{},{bold:1});
      rc(2,47,106,55,false,{r:5,stroke:2});
      rc(7,52,30,12,false,{r:3});txt(9,52,26,12,'课表',false,{inv:true});
      rc(7,68,96,15,true,{r:3});txt(10,69,90,12,'09:50 数学',false,{inv:true},{bold:1});
      txt(10,86,90,12,'14:20 物理',false,{},{bold:1});
      rc(111,47,99,55,false,{r:5,stroke:2});
      rc(116,52,30,12,true,{r:3});txt(118,52,26,12,'清单',false,{inv:true});
      a.push({x:150,y:52,w:56,size:12,red:true,parts:[Object.assign(entry('元旦'),{bold:1}),{...entry(sval('countdown.newyear'),1,18),field:'countdown.newyear',max_chars:3,bold:1},Object.assign(entry('天',1),{bold:1})]});
      txt(116,69,88,12,'☐ 带伞钥匙',false,{},{bold:1});
      txt(116,86,88,12,'☐ 睡前阅读',false,{},{bold:1});
    }
  }else if(id==='pro_cal_lunar'&&L){
    rc(8,6,384,22,false,{r:4});
    a.push({x:18,y:9,w:364,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      {...entry(sval('date.weekday'),10,34),field:'date.weekday',max_chars:2},
      {...entry(sval('lunar.ganzhi'),60,68),field:'lunar.ganzhi',max_chars:4},
      {...entry(sval('lunar.short'),12,96),field:'lunar.short',max_chars:6}
    ]});
    calBox(4,32,56,48,262,1,1);
  }else if(id==='pro_cal_lunar_hub'&&L){
    rc(6,5,388,22,false,{r:4});
    a.push({x:14,y:8,w:372,size:16,red:false,inv:true,parts:[
      {...entry(sval('date.ymd'),0,84),field:'date.ymd',max_chars:10},
      {...entry(sval('date.weekday'),6,34),field:'date.weekday',max_chars:2},
      {...entry(sval('lunar.ganzhi'),12,68),field:'lunar.ganzhi',max_chars:4},
      {...entry(sval('lunar.short'),8,80),field:'lunar.short',max_chars:5},
      {...entry(sval('date.week'),12,64),field:'date.week',max_chars:4}
    ]});
    calBox(6,32,40,38,212,1,1);
    rc(290,32,104,86,false,{r:6,stroke:2});
    live(295,38,24,24,'icon',false,{},{bold:1});
    live(321,42,67,16,'temp',false,{},{font:'din'});
    live(296,65,92,12,'condition',false,{},{bold:1});
    live(296,81,92,12,'range');
    live(296,97,92,12,'alert_or_wind',true,{},{bold:1});
    rc(290,123,104,60,false,{r:6,stroke:2});
    a.push({x:296,y:130,w:92,size:12,red:false,parts:[
      {...entry(sval('moon.label'),0,38),field:'moon.label',max_chars:3,bold:1},
      {...entry(sval('moon.pct'),6,26),field:'moon.pct',max_chars:4,bold:1}
    ]});
    live(296,148,92,12,'sunrise',false,{},{bold:1},'日出');
    live(296,165,92,12,'sunset',false,{},{bold:1},'日落');
    rc(290,188,104,56,false,{r:6,stroke:2});
    rc(296,194,92,16,true,{r:3});
    sysLive(316,196,64,12,'term.next_in',false,{inv:true},{bold:1});
    txt(296,220,26,12,'元旦',false,{},{bold:1});
    sysLive(324,214,48,24,'countdown.newyear',true,{},{font:'din'});
    txt(374,220,14,12,'天',false,{},{bold:1});
    rc(6,250,222,44,false,{r:6,stroke:2});
    rc(12,256,34,14,false,{r:3});txt(17,257,26,12,'日程',false,{inv:true},{bold:1});
    txt(50,257,172,12,'09:50 数学错题 · 14:20 物理',false,{},{bold:1});
    rc(12,275,34,14,true,{r:3});txt(17,276,26,12,'备忘',false,{inv:true},{bold:1});
    txt(50,276,172,12,'带伞与门卡 · 睡前阅读 30 分',false,{},{bold:1});
    rc(234,250,160,44,false,{r:6,stroke:2});
    [['周','progress.week',false],['月','progress.month',false],['年','progress.year',true]].forEach(([lbl,fk,r],i)=>{
      const y=254+i*12;
      txt(240,y,14,12,lbl,r,{},{bold:1});
      rc(256,y+3,98,7,false,{r:2,stroke:1});
      pBar(258,y+5,94,3,r,fk,1);
      sysLive(358,y,30,12,fk,r,{},{bold:1});
    });
  }else if(id==='pro_memo_small'){
    rc(4,5,6,H-10,true,{r:2});
    rc(14,4,W-18,H-8,true,{r:3,stroke:2});
    txt(22,B?10:8,64,B?16:12,'备忘录',true,{},{bold:B?2:1});
    rc(B?82:70,B?18:14,W-(B?94:82),1,true);
    const items=B?['1. 核对今日学习任务','2. 傍晚出门记得带伞','3. 睡前阅读 30 分钟']:['1. 核对今日任务','2. 记得带伞与钥匙','3. 睡前阅读半小时'];
    items.forEach((s,i)=>{
      const y=(B?32:26)+i*(B?28:24);
      txt(22,y,W-54,12,s,false,{},{bold:1});
      rc(22,y+(B?16:14),W-56,1,false);
      rc(W-28,y,12,12,false,{r:2,stroke:2});
    });
    rc(W-16,H-16,12,12,true);rc(W-15,H-15,10,10,false,{inv:true});
    rc(W-15,H-15,7,2,true);rc(W-15,H-13,5,2,true);rc(W-15,H-11,3,2,true);
  }else if(id==='pro_schedule_today'&&L){
    rc(10,10,380,26,false,{r:5});
    a.push({x:20,y:15,w:360,size:16,red:false,inv:true,parts:[entry('今日课表 · 时间轴'),entry('星期日 · 4 项',116)]});
    const list=[
      ['08:00','英语听力','书房',false],
      ['09:50','数学错题复盘','进行中',true],
      ['14:20','物理实验整理','书桌',false],
      ['19:30','阅读 30 分钟','客厅',false]
    ];
    list.forEach(([tm,name,tag,now],i)=>{
      const y=52+i*56;
      rc(10,y,380,46,now,{r:6,stroke:2});
      rc(20,y+10,64,26,now,{r:4});
      txt(28,y+15,48,16,tm,false,{inv:true},{bold:1});
      txt(98,y+15,180,16,name,now,{},{bold:2});
      rc(298,y+12,80,22,now,{r:4,stroke:now?0:2});
      txt(314,y+16,52,12,tag,false,now?{inv:true}:{},{bold:1});
    });
    rc(10,276,380,16,false,{dither:1});
  }else if(id==='pro_schedule_today'){
    rc(4,4,W-8,B?22:18,false,{r:4});
    a.push({x:12,y:B?7:6,w:W-24,size:12,red:false,inv:true,parts:[entry('今日课表'),entry(B?'进行中 09:50':'09:50',B?100:104)]});
    const list=[['08:00','英语听力',false],['09:50','数学错题',true],['14:20','物理整理',false]];
    list.forEach(([tm,name,now],i)=>{
      const y=(B?34:28)+i*(B?28:24);
      rc(4,y,W-8,B?24:20,now,{r:4,stroke:now?0:2});
      rc(9,y+(B?4:3),B?48:42,B?16:14,now,{r:3});
      txt(B?15:13,y+(B?6:4),36,12,tm,false,{inv:true},{bold:1});
      txt(B?66:58,y+(B?6:4),W-(B?118:100),12,name,false,now?{inv:true}:{},{bold:1});
      if(now){rc(W-(B?50:42),y+(B?4:3),B?42:34,B?16:14,false,{inv:true,r:3});txt(W-(B?45:37),y+(B?6:4),28,12,'当前',true,{},{bold:1});}
    });
  }else if(id==='pro_clock'){
    const cardW=B?168:142,dateX=cardW+9,dateW=W-dateX-4;
    rc(4,4,cardW,H-8,false,{r:8,stroke:2});
    widget(1,B?14:8,B?18:14,3,0);
    txt(B?14:10,B?78:64,B?96:84,12,'今日进度',false,{},{bold:1});
    rc(B?14:10,B?95:80,B?148:122,B?12:10,false,{r:3,stroke:2});
    widget(11,B?17:13,B?98:83,1,0,B?142:116,B?6:4);
    rc(dateX,4,dateW,H-8,false,{r:8,stroke:2});
    rc(dateX,4,dateW,B?9:7,true,{r:3});
    widget(5,dateX+(B?10:8),B?16:13,1,1);
    txt(dateX+(B?34:28),B?18:14,20,16,'月',true,{},{bold:1});
    rc(dateX+8,B?36:31,dateW-16,2,false);
    widget(6,dateX+(B?14:10),B?42:35,2,0);
    rc(dateX+8,B?84:69,dateW-16,B?24:22,false,{r:4,stroke:2});
    txt(dateX+(B?14:11),B?89:73,20,12,'周',false,{},{bold:1});
    widget(7,dateX+(B?33:27),B?87:73,1,1);
  }else if(id==='pro_focus'){
    rc(0,0,W,H,false);
    rc(5,5,W-10,H-10,false,{inv:true,r:7});
    rc(12,12,B?66:58,B?20:18,true,{r:3});
    txt(18,B?16:15,B?56:48,12,'专注中',false,{inv:true},{bold:1});
    txt(B?90:78,B?16:15,B?100:88,12,'第 2 / 4 轮',false,{},{bold:1});
    txt(14,B?40:34,B?112:98,B?36:32,'25:00',false,{},{font:'round'});
    txt(B?132:118,B?48:41,B?104:82,16,'数学错题',false,{},{bold:2});
    rc(12,H-22,W-24,9,false,{r:4,stroke:2});rc(15,H-19,Math.floor((W-30)*0.65),3,true,{r:1});
  }else if(id==='pro_door'){
    rc(4,4,W-8,H-8,false,{r:6,stroke:2});
    rc(12,12,68,20,true,{r:3});txt(19,16,56,12,'门口提醒',false,{inv:true},{bold:1});
    txt(88,16,W-104,12,'出门必带清单',false,{},{bold:1});
    txt(14,B?46:40,W-28,16,'钥匙 · 门卡 · 雨伞',false,{},{bold:2});
    rc(14,B?72:64,W-28,2,false);
    txt(14,B?84:72,W-28,16,'下午有雨，别忘关窗',true,{},{bold:2});
  }else if(id==='pro_wifi'&&L){
    rc(0,0,400,300,false,{dither:1});
    rc(22,22,360,260,false,{r:10});
    rc(18,18,360,260,false,{inv:true,r:10});rc(18,18,360,260,false,{r:10,stroke:2});
    rc(18,18,360,46,false,{r:8});rc(18,50,360,14,false);
    txt(34,29,240,24,'访客网络',false,{inv:true},{bold:2});
    rc(292,29,70,24,true,{r:4});txt(307,33,46,16,'5 GHz',false,{inv:true},{bold:1});
    txt(34,82,136,16,'网络名称 / SSID',true,{},{bold:1});
    rc(34,104,328,42,false,{r:6,stroke:2});
    txt(48,113,300,24,'Home-Guest-5G',false,{},{bold:2});
    txt(34,160,136,16,'连接密码 / PASS',true,{},{bold:1});
    rc(34,182,328,42,false,{r:6});
    txt(48,191,300,24,'welcome-2026',false,{inv:true},{bold:1});
    rc(34,240,328,1,false);
    txt(34,250,256,12,'仅限访客使用 · 密码可在编辑器修改',false,{},{bold:1});
    rc(298,247,64,18,false,{r:3,stroke:2});txt(312,250,42,12,'WPA2/3',false,{},{bold:1});
  }else if(id==='pro_wifi'){
    rc(7,7,W-11,H-11,false,{r:4});
    rc(4,4,W-11,H-11,false,{inv:true,r:4});rc(4,4,W-11,H-11,false,{r:4,stroke:2});
    rc(4,4,W-11,B?28:24,false,{r:3});rc(4,B?24:20,W-11,8,false);
    txt(14,B?10:8,W-30,16,'GUEST WI-FI · 访客网络',false,{inv:true},{bold:2});
    txt(14,B?44:37,38,12,'名称',true,{},{bold:1});
    txt(50,B?42:35,W-66,16,'Home-Guest-5G',false,{},{bold:2});
    rc(14,B?66:58,W-32,1,false);
    txt(14,B?79:70,38,12,'密码',true,{},{bold:1});
    rc(50,B?73:64,W-66,B?26:24,false,{r:4});
    txt(58,B?78:69,W-82,16,'welcome-2026',false,{inv:true},{bold:1});
  }else if(id==='pro_tasks'){
    rc(4,4,W-8,H-8,false,{r:6,stroke:2});
    rc(4,4,W-8,B?24:21,false,{r:5});rc(4,B?20:17,W-8,8,false);
    txt(12,B?8:6,W-70,12,'今日清单',false,{inv:true},{bold:1});
    rc(W-52,B?8:6,40,B?16:14,true,{r:3});txt(W-45,B?10:7,30,12,'3 项',false,{inv:true},{bold:1});
    ['整理书桌','复习错题','睡前阅读'].forEach((n,i)=>{
      const y=(B?36:31)+i*(B?27:23);
      rc(12,y+2,12,12,false,{r:2,stroke:2});
      if(i===0)rc(15,y+5,6,6,true,{r:1});
      txt(30,y,W-42,16,n,false,{},{bold:i===0?1:2});
      if(remoteTasks){
        const box=a.at(-1);
        Object.assign(box.parts[0],remote('eink_task_'+(i+1),n,box.w,i===3?17:10));
      }
    });
  }
  return {width:W,height:H,elements:a};
}
// Presets are editable layouts. Only field IDs and ordinary canvas elements
// are stored on the device. Thumbnail rendering lives in the browser.
const library=[
 ['forecast','天气预报','天气'],['now','出门看天气','天气'],['rain','降水概率','天气'],
 ['tasks','今日清单','计划'],['study','分段自习','计划'],['class','上课安排','计划'],
 ['focus','专注提醒','日常'],['door','门口留言','日常'],['wifi','访客网络','日常'],
 ['box','收纳标签','日常'],['book','正在阅读','日常'],['quote','每日一句','日常'],
 ['clock','大字时钟','时钟'],['cal','本月日历','时钟'],['step','今日进度','时钟'],['desk','桌面时钟','时钟'],
 ['week','一周计划','计划'],['shop','采购清单','日常']
];
function preset(id,c,sample=false){
  const W=c.w,H=c.h,L=W===400,B=W===250,m=L?14:B?9:6,inner=W-2*m;
  const a=[],txt=(x,y,w,size,str,red=false)=>a.push(textBox(x,y,w,size,str,red));
  const bar=(x,y,w,size=1,red=false)=>a.push({x,y,w,size,red,shape:'rect'});
  const widget=(op,x,y,k=1,red=0,u=0,v=0)=>a.push({widget:[op,x,y,k,red,u,v,0]});
  const value=field=>sample||editor.device.demo?weatherSources[field][1]:localValue(field);
  function live(x,y,w,size,key,red=false,prefix=''){
    const field='weather.'+key;
    const text=value(field);
    const parts=prefix?[entry(prefix)]:[];
    const gap=prefix?Math.floor(size/2):0;
    const limit=w-(prefix?[...prefix].length*size+gap:0);
    parts.push({...entry(text,gap,limit),field,max_chars:weatherSources[field][2]});
    a.push({x,y,w,size,red,parts});
  }
  if(id==='forecast'){
    function aqi(x,y,size){
      const half=size/2;
      a.push({x,y,w:6*half,size,red:false,parts:[entry('AQI'),
        {...entry(value('weather.aqi'),0,3*half),field:'weather.aqi',max_chars:3}]});
    }
    if(L){
      live(12,10,64,64,'icon');live(90,10,162,64,'temp');
      live(14,77,238,36,'condition');
      live(14,116,238,24,'range',false,'今日');
      live(14,145,122,24,'feels',false,'体感');
      live(144,145,110,24,'humidity',false,'湿度');
      live(14,174,238,24,'wind');
      live(14,203,238,24,'chance');
      live(14,232,238,24,'nowcast');
      aqi(14,264,32);live(126,268,128,24,'alert',true);
      bar(262,8,2,284,true);
      for(let i=1;i<4;i++)bar(272,74*i,120);
      for(let i=1;i<=4;i++){
        const y=1+(i-1)*74,k='d'+i+'.';
        live(270,y,48,48,k+'icon');
        live(326,y+2,64,24,k+'date');
        live(326,y+27,60,16,k+'rain');
        live(277,y+48,114,24,k+'range');
      }
    }else{
      const split=B?162:134;
      live(2,2,32,32,'icon');
      live(B?54:44,0,B?88:78,24,'temp');
      live(B?34:36,24,B?128:96,B?16:12,'chance');
      live(B?m:3,B?43:37,80,16,'condition');
      aqi(B?104:84,B?43:37,16);
      live(m,B?63:54,split-m-3,16,'range',false,'今');
      live(m,B?83:71,split-m-3,16,'nowcast');
      a.push({x:m,y:B?103:88,w:split-m-3,size:16,red:false,parts:[
        {...entry(value('weather.alert_or_wind'),0,80),field:'weather.alert_or_wind',max_chars:6},
        {...entry(value('weather.humidity'),B?16:10,32),field:'weather.humidity',max_chars:4}
      ]});
      bar(split,4,2,H-8,true);
      for(let i=1;i<=2;i++){
        const y=(B?3:1)+(i-1)*H/2,k='d'+i+'.',x=split+(B?6:3);
        live(x,y,B?36:32,B?36:32,k+'icon');
        live(x+(B?39:33),y+(B?10:8),40,16,k+'date');
        live(x+(B?4:0),y+(B?37:32),72,16,k+'range');
      }
      bar(split+5,H/2-1,W-split-9);
    }
  }else if(id==='now'){
    live(m,L?12:4,L?64:B?36:24,L?64:B?36:24,'icon');
    live(L?88:B?51:36,L?15:4,L?96:B?60:68,L?36:B?24:24,'temp');
    live(L?190:B?117:110,L?24:B?10:7,L?198:B?128:94,L?36:B?24:16,'condition');
    bar(m,L?88:B?45:35,inner,L?4:2,true);
    for(const [i,key,title] of [[0,'feels','体感'],[1,'humidity','湿度'],[2,'range','今日'],[3,'uv','紫外线']]){
      const w=Math.floor(inner/2),size=L?24:B?16:12;
      live(m+i%2*w,(L?104:B?54:42)+Math.floor(i/2)*(L?46:B?23:20),w,size,key,false,title);
    }
    live(m,L?212:B?101:83,inner,L?36:16,'alert_or_wind');
  }else if(id==='rain'){
    txt(m,L?12:4,inner,L?32:B?16:12,'白天降水概率',true);
    const n=L?5:3,step=L?48:B?31:27,y0=L?55:B?28:22;
    for(let i=0;i<n;i++){
      const y=y0+i*step,k='d'+i+'.',sz=L?24:16;
      live(m,y,L?70:44,sz,k+'date');
      live(L?108:B?77:62,y,L?142:82,sz,k+'condition');
      live(L?302:B?186:154,y,L?84:B?54:52,L?32:B?24:16,k+'rain');
      if(i<n-1)bar(m,y+step-(L?8:5),inner);
    }
  }else if(['tasks','study','class'].includes(id)){
    const rows={
      tasks:[['01','整理书桌'],['02','复习错题'],['03','准备明天的书本'],['04','睡前读书']],
      study:[['18:30','英语听力'],['19:10','数学练习'],['20:00','整理笔记'],['21:00','复盘']],
      class:[['08:00','语文'],['09:00','数学'],['10:00','英语'],['11:00','体育']]
    }[id];
    const base=L?72:B?34:28,step=L?54:B?22:19;
    txt(m,3+(L?10:0),inner,L?36:B?24:16,library.find(r=>r[0]===id)[1],true);
    bar(m,base-(L?14:6),inner,L?3:1);
    rows.forEach(([left,right],i)=>{
      const y=base+i*step,x=id==='tasks'?(L?80:40):(L?127:63),s=L?24:16;
      txt(m,y,x-m-2,s,left,id==='tasks');txt(x,y,id==='class'&&L?158:W-m-x,s,right);
      if(id==='class'&&L)bar(300,y+12,82);
    });
  }else if(id==='focus'||id==='door'||id==='quote'){
    const [label,headline,note]={
      focus:['专注中','请勿打扰','有事请留言'],
      door:['外出','稍后回来','快递请放门口'],
      quote:['今日摘录','行则将至','道阻且长，行则将至。']
    }[id];
    const s=L?64:B?48:36;
    if(id==='quote')bar(m,m,4,H-2*m,true);
    txt(m+10,L?16:4,inner-10,L?24:16,label,true);
    txt(Math.floor((W-4*s)/2),L?100:B?34:31,4*s,s,headline);
    if(id!=='quote')bar(m,H-(L?80:30),inner,L?3:1,true);
    const n=L?32:16;
    txt(Math.floor((W-n*note.length)/2),H-(L?57:23),n*note.length,n,note);
  }else if(id==='wifi'||id==='book'||id==='box'){
    const [left,title,caption,note]={
      wifi:['访客网络','Guest Wi-Fi','连接密码','请填写密码'],
      book:['正在阅读','小王子','阅读进度','第 12 章'],
      box:['A / 03','电子配件','收纳明细','数据线、转接头、电池']
    }[id];
    if(id==='box')bar(0,0,L?10:4,H,true);
    const x=m+6,w=inner-6;
    txt(x,L?18:4,w,L?24:16,left,true);
    txt(x,L?68:B?30:27,w,L?48:B?36:32,title);
    bar(x,L?155:B?78:65,w,L?3:1);
    txt(x,L?183:B?84:70,w,L?24:12,caption,true);
    txt(x,L?225:B?101:86,w,L?32:16,note);
  }else if(id==='clock'||id==='desk'||id==='step'){
    const k=id==='clock'?4:3,x=Math.floor((W-k*(B?50:45))/2);
    widget(1,x,id==='clock'?6:5,k);
    const y=id==='clock'?(B?88:75):(B?71:58);
    if(id==='step'){
      widget(11,m,y,1,0,inner,8);
      txt(m,y+16,inner,16,'今天也在向前',true);
    }else if(id==='desk'){
      bar(m,y-7,inner,2,true);
      live(m,y+4,B?110:86,16,'condition');
      live(B?143:108,y+4,96,16,'temp');
      live(m,y+25,inner,16,'alert_or_wind');
    }else{
      bar(m,y-6,inner,2,true);
      widget(5,m,y+3);txt(m+24,y+3,16,16,'月');
      widget(6,m+44,y+3);txt(m+68,y+3,16,16,'日');
      txt(W-m-60,y+3,36,16,'星期');widget(7,W-m-20,y+3,1,1);
    }
  }else if(id==='cal'){
    widget(9,3,2,1,0,B?22:19,B?17:14);
    const x=B?170:145;
    widget(5,x,10,2);txt(x+40,20,16,16,'月',true);
    widget(6,x,B?63:54,2);txt(x+40,B?73:64,16,16,'日');
  }else if(id==='week'){
    const days=['周一','周二','周三','周四','周五','周六','周日'];
    days.forEach((day,i)=>{
      const y=10+i*41;
      txt(14,y,60,24,day,i>=5);txt(92,y,290,24,['晨跑','整理笔记','游泳','阅读','复盘','买菜','休息'][i]);
      if(i<6)bar(14,y+32,372);
    });
  }else if(id==='shop'){
    txt(14,10,372,36,'采购清单',true);bar(14,60,372,2);
    ['鲜奶','苹果','鸡蛋','青菜','面包','纸巾','大米','咖啡'].forEach((v,i)=>{
      const x=14+(i%2)*195,y=83+Math.floor(i/2)*54;
      txt(x,y,52,24,'[ ]',true);txt(x+55,y,125,24,v);
    });
  }
  return {width:W,height:H,elements:a};
}
const unsaved=()=>editor?.dirty&&editor.clean!==JSON.stringify(editor.config);
function editDraft(){
  line('library').open=false;
  by('lines').scrollIntoView({block:'start'});
}
const feedLabels={hourly:'逐小时降水',minutely:'临近降水',air:'空气质量'};
const feedDefaults={hourly:60,minutely:15,air:60};
function neededWeatherFeeds(items,board){
  const need=new Set(),sc=latestWeatherSchedule;
  if(!sc)return [];
  for(const seg of fieldList(items,board)){
    const f=seg.field;
    if(!f||!Object.hasOwn(weatherSources,f))continue;
    const feed=f==='weather.nowcast'?'minutely':f==='weather.aqi'?'air':
      f==='weather.chance'||/^weather\.h[0-5]\.(time|rain)$/.test(f)?'hourly':null;
    if(feed&&(sc.mode==='manual'||!sc[feed]))need.add(feed);
  }
  return [...need];
}
line('fix-weather').onclick=async()=>{
  const e=editor,sc=latestWeatherSchedule;
  if(!e||!sc)return;
  const need=neededWeatherFeeds(e.items,e.board);
  if(!need.length)return;
  const wasManual=sc.mode==='manual';
  const desc=need.map(k=>feedLabels[k]+' '+(sc[k]||feedDefaults[k])+' 分钟').join('、');
  if(!confirm('当前模板绑定了尚未开启自动查询的天气项。\n将开启：'+desc+(wasManual?'，并将「仅手动」切换为「闲时降频」，所有已设频率的接口都会自动请求':'')+'（保留其他频率设置）。\n确认保存？'))return;
  const next={...sc};
  if(wasManual)next.mode='slow';
  for(const k of need)if(!next[k])next[k]=feedDefaults[k];
  if(await action({action:'qw_schedule',config:next})){
    lineMessage('已提交天气设置，等待网关确认。');
  }
};
function chooseDraft(e,cfg,name=''){
  if(e!==editor||e.pending||e.storing||unsaved()&&!confirm('替换当前未保存的草稿？'))return;
  const useDate=latestSysDate||sysFallback('date.ymd');
  if(!e.device.demo){
    for(const item of cfg.elements||[]){
      if(item?.shape==='cal')item.date=useDate;
      if(item?.shape==='bar'&&item.field){const v=parseInt(localValue(item.field),10);if(!Number.isNaN(v))item.pct=Math.max(0,Math.min(100,v))}
    }
    for(const seg of fieldList(cfg.elements||cfg.rows,!!cfg.elements))
      if(Object.hasOwn(weatherSources,seg.field)||Object.hasOwn(sysSources,seg.field)||myFields[seg.field])seg.text=localValue(seg.field);
  }
  importLayout(cfg);e.definitions.clear();
  e.shared=null;
  e.name=name;e.clean=JSON.stringify(e.config);editDraft();return true;
}
line('current').onclick=editDraft;
line('new').onclick=()=>{const c=editor.c;chooseDraft(editor,{width:c.w,height:c.h,elements:[]})};
async function templateRequest(e,payload=null,name=''){
  const w=e.c.w;
  if(e.device.demo){
    const key='eink.templates.'+w;
    const data=new Map(JSON.parse(localStorage.getItem(key)||'[]'));
    if(!payload)return name?data.get(name):{names:[...data.keys()]};
    if(payload.action==='delete')data.delete(payload.name);
    else{
      if(data.has(payload.name)&&!payload.overwrite)return {conflict:true};
      data.set(payload.name,payload.config);
    }
    localStorage.setItem(key,JSON.stringify([...data]));return {ok:true};
  }
  const r=await fetch('/api/templates?width='+w+(name?'&name='+encodeURIComponent(name):''),
    payload?{method:'POST',headers:{'Content-Type':'application/json','X-Eink-CSRF':token},body:JSON.stringify(payload)}:{cache:'no-store'});
  const data=await r.json();
  if(r.status===409)return {conflict:true};
  if(!r.ok)throw Error(data.error||'模板操作失败');
  return data;
}
line('store').onclick=async()=>{
  const e=editor;if(!e?.valid||e.pending||e.storing)return;
  const name=prompt('模板名称 · '+e.c.w+' × '+e.c.h+(e.device.demo?' · 保存到本浏览器':' · 同网关同分辨率共享'),e.name||'')?.trim();
  if(!name)return;
  if(new TextEncoder().encode(name).length>72||name.includes('/')||name.includes(String.fromCharCode(92)))return lineMessage('名称限 72 字节，不能含斜杠。',true);
  const data={action:'save',name,config:clone(e.config)};
  e.storing=true;lineStatus();
  try{
    if(!e.device.demo){
      const index=await templateRequest(e);
      if(index.names.includes(name)){
        if(editor!==e||!confirm('覆盖同尺寸模板「'+name+'」？已应用的画面不变。'))return;
        data.overwrite=true;
      }
      await createDraftFields(e);
    }
    const r=await templateRequest(e,data);
    if(r.conflict){
      if(editor!==e||!confirm('覆盖同尺寸模板「'+name+'」？已应用的画面不变。'))return;
      await templateRequest(e,{...data,overwrite:true});
    }
    if(editor!==e)return;
    e.name=name;e.clean=JSON.stringify(data.config);
    lineMessage('已保存「'+name+'」 · '+(e.device.demo?'本浏览器可用':'同网关同分辨率共享')+' · 未刷屏');
    if(line('library').open)loadMine(e);
  }catch(err){if(editor===e)lineMessage(err.message,true)}finally{e.storing=false;if(editor===e)lineStatus()}
};
async function loadMine(e){
  const root=line('mine'),request=e.libraryRequest=(e.libraryRequest||0)+1;
  const current=()=>editor===e&&request===e.libraryRequest&&line('library').open;
  root.replaceChildren(el('small','正在读取我的模板…'));
  try{
    const {names}=await templateRequest(e);if(!current())return;
    root.replaceChildren();
    if(!names.length)return;
    root.append(el('strong','我的模板'));
    for(const name of names.sort((a,b)=>a.localeCompare(b,'zh'))){
      const row=el('div','');row.className='mine-row';
      row.append(button(name,async()=>{
        try{const cfg=await templateRequest(e,null,name);if(current())chooseDraft(e,cfg,name)}
        catch(err){if(current())alert(err.message)}
      }),button('删除',async()=>{
        if(!confirm('删除共享模板「'+name+'」？已应用的画面不变。'))return;
        try{await templateRequest(e,{action:'delete',name});if(current())loadMine(e)}
        catch(err){if(current())alert(err.message)}
      }));root.append(row);
    }
  }catch(err){if(current())root.replaceChildren(el('small','读取失败 · '+err.message))}
}
function renderThumbGrid(host,list,c,builder,allowClassic=false){
  host.replaceChildren();
  for(const [id,title,group] of list){
    const classic=allowClassic&&(id==='classic'||id==='api_clock');
    const cfg=builder(id,c,true);
    const card=button('',()=>{
      const e=editor;
      if(!chooseDraft(e,builder(id,c)))return;
      if(id.startsWith('api_')&&!e.device.demo&&!line('library').open){
        const draft=e.items;
        lineMessage('远程字段 · '+fieldList(e.items,e.board).map(p=>p.field).join('、')+'。同 ID 的屏幕共享内容。');
        fetchChoices(e).then(()=>{
          if(editor!==e||e.items!==draft||e.storing||e.pending||!directoryLoaded)return;
          const pristine=e.clean===JSON.stringify(e.config);
          for(const p of fieldList(e.items,e.board)){
            const f=globalFields.find(f=>f.field_id===p.field);
            if(f&&!e.definitions.has(p))p.text=f.overlay?.value??f.value;
          }
          lineFields();
          if(pristine)e.clean=JSON.stringify(e.config);
        });
      }
    });
    card.dataset.preset=id;
    const cvs=document.createElement('canvas');cvs.width=c.w;cvs.height=c.h;
    const ctx=cvs.getContext('2d');ctx.fillStyle='white';ctx.fillRect(0,0,c.w,c.h);
    if(classic){
      classicBackground(ctx,c);
      ctx.fillStyle='#101412';
      ['晴 23°C','16~23°C','东北风3级','19:30  复习数学','记得带伞'].forEach((s,i)=>{
        const b=region(c,i);
        paintParts([entry(s)],b.w,b.size,(x,y)=>ctx.fillRect(b.x+x,b.y+y,1,1));
      });
    }else{
      const buf=new Uint8Array(c.w*c.h);
      for(const item of cfg.elements||[]){
        const {x,y,w,size,red,inv,parts,widget}=item;
        if(widget)continue;
        if(parts)paintParts(parts,w,size,(i,j)=>{buf[(y+j)*c.w+x+i]=inv?0:red?2:1});
        else if(item.shape==='cal')drawCalItem(buf,c.w,c.h,item);
        else if(item.shape==='bar')drawBarItem(buf,c.w,item);
        else drawRectItem(buf,c.w,item);
      }
      for(let i=0;i<buf.length;i++)if(buf[i]){
        ctx.fillStyle=buf[i]===1?'#101412':'#be2728';ctx.fillRect(i%c.w,Math.floor(i/c.w),1,1);
      }
      for(const item of cfg.elements||[])if(item.widget)widgetPreview(ctx,item.widget,c);
    }
    const name=id==='forecast'||id==='pro_forecast'||id==='pro_forecast_side'?title+' · 今天 + '+(c.w===400?4:2)+' 天':title;
    const isTags=Array.isArray(group),badge=id==='classic'?'经典五行':isTags?group.join(' · '):group==='天气'||id==='desk'?'网关天气':group==='时钟'?'标签走时':'可改文字';
    card.append(cvs,el('strong',name),el('small',badge));
    if(isTags)card.dataset.tags=group.join(',');
    host.append(card);
  }
}
function renderSubTabs(entries){
  const e=editor,host=by('lib-subtabs');if(!e||!host)return;
  const cur=e.proSubTab&&proSubCats.includes(e.proSubTab)?e.proSubTab:'全部';
  e.proSubTab=cur;
  host.replaceChildren();
  for(const cat of proSubCats){
    const n=cat==='全部'?entries.length:entries.filter(x=>x[2].includes(cat)).length;
    const b=button(cat+' ('+n+')',()=>setProSubTab(cat));
    b.dataset.sub=cat;b.setAttribute('aria-pressed',String(cat===cur));
    host.append(b);
  }
}
function setProSubTab(cat){
  const e=editor;if(!e)return;
  e.proSubTab=cat;
  for(const b of by('lib-subtabs').querySelectorAll('button'))b.setAttribute('aria-pressed',String(b.dataset.sub===cat));
  for(const card of line('pro').children){
    const tags=(card.dataset.tags||'').split(',');
    card.hidden=cat!=='全部'&&!tags.includes(cat);
  }
}
function setLibTab(tab){
  const e=editor;if(!e)return;
  e.libTab=tab;
  for(const btn of by('lib-tabs').querySelectorAll('button'))btn.setAttribute('aria-pressed',String(btn.dataset.tab===tab));
  by('lib-subtabs').hidden=tab!=='pro';
  line('pro').hidden=tab!=='pro';
  line('cards').hidden=tab!=='lite';
  line('mine').hidden=tab!=='mine';
  line('exchange').hidden=tab!=='mine'||e.device.demo||!remoteEnabled;
  by('lib-note').hidden=tab==='mine';
  if(tab==='mine')loadMine(e);
}
for(const btn of by('lib-tabs').querySelectorAll('button'))btn.onclick=()=>setLibTab(btn.dataset.tab);
function proEntriesFor(c){
  const proLargeOnly=['pro_hub_master','pro_hub_desk','pro_hub_daily','pro_hub_week','pro_almanac_12h','pro_cockpit_4col','pro_cal_scores','pro_forecast_side','pro_study','pro_quote','pro_cal_lunar','pro_cal_lunar_hub','pro_cal_bento','pro_cal_day','pro_cal_list','pro_cal_perpetual','pro_memo','pro_timetable'];
  const proSmallOnly=['classic','api_clock','pro_hub_live','pro_hub_board','pro_clock','pro_classic','pro_cal_time','pro_cal_card','pro_memo_small','pro_focus','pro_door'];
  return proLibrary.filter(([id])=>c.w===400?!proSmallOnly.includes(id):!proLargeOnly.includes(id));
}
function openLibrary(){
  const e=editor;if(!e||e.pending)return;
  const c=e.c;
  line('share').textContent=c.w+' × '+c.h+' · '+(e.device.demo?'我的模板保存在本浏览器':'同网关同分辨率共享');
  line('current').textContent=e.dirty?'继续编辑草稿':e.device.demo||e.device.design||!e.saved?'编辑示例':'编辑当前模板';
  loadMine(e);
  const proEntries=proEntriesFor(c);
  renderThumbGrid(line('pro'),proEntries,c,proPreset,true);
  renderSubTabs(proEntries);
  setProSubTab(e.proSubTab||'全部');
  const liteEntries=library.filter(([id,_,group])=>c.w===400?group!=='时钟':!['week','shop'].includes(id));
  renderThumbGrid(line('cards'),liteEntries,c,preset,true);
  setLibTab(e.libTab||'pro');
}
line('library').ontoggle=()=>{if(line('library').open)openLibrary()};
function starter(c){
  const big=c.w===250;
  return [{widget:[1,8,6,3,0,0,0,0]},
    textBox(big?174:150,12,big?32:26,big?16:12,'星期',true),
    {widget:[7,big?206:176,12,1,1,0,0,0]},
    {x:8,y:big?68:54,w:c.w-16,size:2,shape:'rect',red:true},
    textBox(8,big?83:69,104,16,'今天也要加油')];
}
function freeDraft(items){
  const e=editor,c=e.c;
  e.board=true;e.config={width:c.w,height:c.h,elements:items};e.items=items;e.sel=items.length?0:-1;
  e.past=[];e.future=[];
  e.saved=!!e.device?.canvas_local&&!e.device.canvas_missing;
  initStudio(e);lineFields();
}
function initStudio(e){
  const {c,board,device:d}=e;
  line('library').open=false;
  line('copies').hidden=!d.target;
  line('versions').replaceChildren();
  const size=c.w===400?'4.2 寸':c.w===212?'2.13 寸低分':'2.13 寸高分';
  line('title').textContent=(e.id==='试排'?'':e.id+' · ')+size+' · '+(board?'自由画布':'经典时钟');
  const demo=!!d.demo||!!d.design;
  e.local=!demo&&(c.w===400?d.local_only:board?(d.canvas_local||d.weather_local_base)&&d.canvas_capable:d.weather_local_base);
  line('hint').textContent=(d.canvas_missing?'原画布无法回读，示例仅供重新设计。':d.design?(d.reason||'按尺寸设计，只保存模板。'):demo?'离线试排。':e.local?'内容按字段来源更新。':d.canvas_local?'应用后恢复经典时钟。':d.weather_local_base?'标签未报告画布能力。':'当前接收 VPS 整图。应用后按字段来源更新。')+
    (board?(c.w===400?'应用时替换整幅画面。':'动态组件由标签绘制。经典五行暂停，可在文字段中选择本机天气。'):'各区域可独立选取来源，灰色时间为示意。');
  const kind=line('kind');kind.replaceChildren(new Option('文字','0'),new Option('矩形 / 线条','rect'));
  if(c.w===400){kind.add(new Option('动态月历','cal'));kind.add(new Option('动态进度条','bar'))}
  if(c.w!==400)widgetNames.slice(1).forEach((n,i)=>kind.add(new Option(n,String(i+1))));
  if(board&&c.w!==400&&!d.canvas_local)e.saved=false;
}
line('mode').onclick=()=>{
  const e=editor;if(!e||e.pending)return;
  if(unsaved()&&!confirm('切换模式将舍弃当前草稿。需要保留时请先导出模板。'))return;
  if(e.board)showLayout(e.device,e.input);else freeDraft(starter(e.c));
};
line('native').onclick=()=>{
  const e=editor;if(!e.valid||!e.board||e.c.w===400)return;
  if(fieldList(e.items,true).length&&!confirm('离线文件只保留字段当前的文字快照。继续导出？'))return;
  exportFile({format:'M3-canvas-1',width:e.c.w,fields:e.items.filter(r=>r.widget).map(r=>r.widget),background:e.background},'clock-canvas-'+e.c.w+'.json');
};
function exportFile(obj,name){
  const a=el('a',''),url=URL.createObjectURL(new Blob([JSON.stringify(obj,null,2)],{type:'application/json'}));
  a.download=name;a.href=url;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
}

function classicBackground(ctx,c){
    ctx.fillStyle='#eef0e9';ctx.fillRect(0,0,c.w,c.lower[1]-3);
    ctx.fillStyle='#62766f';ctx.font='bold 32px monospace';ctx.fillText('12:34',9,c.side[1]+34);
    ctx.fillStyle='#ab302d';ctx.fillRect(c.lower[0],c.lower[1]-5,c.lower[2],2);
    ctx.fillStyle='white';ctx.fillRect(...c.side.slice(0,3),c.side[3]*3);
}
function drawLines(){
  const e=editor,{c,board,items,weather}=e,buf=board?new Uint8Array(c.w*c.h):e.base.slice();
  const live=[];
  const canvas=line('preview').querySelector('canvas');
  canvas.width=c.w;canvas.height=c.h;
  canvas.style.maxWidth=c.w*(board?2:3)+'px';
  const ctx=canvas.getContext('2d');
  ctx.fillStyle='white';ctx.fillRect(0,0,c.w,c.h);
  if(!board){
    classicBackground(ctx,c);
  }
  e.valid=true;
  items.forEach((item,i)=>{
    const box=line('rows').children[i],b=board?metric(item):region(c,i);
    const {w,size,x,y,h,off}=b,parts=board?item.parts:item;
    const invalid=board&&(![x,y,w,size].every(Number.isInteger)||x<0||y<0||w<1||size<1||x+w>c.w||y+size>c.h);
    if(!board&&Array.isArray(parts))buf.fill(0,off,off+w*h/8);
    allocateParts(parts,w,size);
    const stats=paintParts(Array.isArray(parts)?parts:[],w,size,(dx,dy)=>{
      if(invalid)return;
      if(board){
        buf[(y+dy)*c.w+x+dx]=item.inv?0:b.red?2:1;
      }else buf[off+(dy+Math.floor((h-size)/2))*w/8+(dx>>3)]|=128>>(dx%8);
    });
    const {issues,segments,used,reserved}=stats;
    if(invalid)issues.push('位置或尺寸超出画布');
    if(board&&item.widget){
      if(!widgetOK(item.widget,c))issues.push('组件参数无效');
      if(live.length>=18)issues.push('动态组件最多 18 个');
      if(live.some(prev=>overlaps(prev,b)))issues.push('动态组件不能重叠');
      live.push(b);
    }
    if(board&&item.shape==='rect'&&!invalid)drawRectItem(buf,c.w,item);
    if(board&&item.shape==='bar'){
      if(!Number.isInteger(item.pct)||item.pct<0||item.pct>100)issues.push('进度百分比需为 0 至 100');
      else if(!invalid)drawBarItem(buf,c.w,item);
    }
    if(board&&item.shape==='cal'){
      if(!Number.isInteger(item.cw)||item.cw<20||item.cw>60||!Number.isInteger(item.rh)||item.rh<22||item.rh>50||item.w<7*item.cw||item.size<132||!lunarAstro.parseYmd(item.date))issues.push('月历参数或尺寸无效');
      else if(!invalid)drawCalItem(buf,c.w,c.h,item);
    }
    if(issues.length)e.valid=false;
    const meter=box.querySelector('.line-meter'),note=box.querySelector(':scope > small');
    note.className=issues.length?'bad':'';
    meter.hidden=!Array.isArray(parts);
    meter.firstChild.style.width=Math.min(100,Math.max(used,reserved)/w*100)+'%';
    meter.firstChild.className=note.className;
    note.textContent=issues.length?issues.join(' · '):board&&!parts?(item.widget?'标签自动更新，组件下方留白':item.shape==='cal'?'网关每日自动翻页重绘月历':item.shape==='bar'?'进度条，可绑定本地进度自动更新':'实心色块，可拉成分隔线'):parts===null?'取本地编辑前的原图':Number.isInteger(parts)?
      (weather?'跟随本机天气':'无可用天气，沿用底图'):'已用 '+used+' px · 上限合计 '+reserved+' px · 还可分配 '+(w-reserved)+' px';
    box.querySelectorAll('.chars').forEach((node,j)=>{
      const s=segments[j],p=parts[j],block=node.parentElement;
      const limitInput=block.querySelector('input[data-key=limit]');
      if(p.auto){
        limitInput.value=p.limit;
        block.querySelector('.max-chars').value=p.max_chars;
      }
      const n=p.limit||Math.max(0,w-reserved+s.width);
      const cap=p.max_chars??80;
      block.querySelector('.capacity').textContent=isSymbol(p.field)?size+' × '+size+' px · 跟随天气':n+' px · 最多 '+Math.min(cap,Math.floor(n/size))+' 汉字 / '+Math.min(cap,Math.floor(2*n/size))+' 半角';
      block.querySelector('input[data-key=gap]').max=limitInput.max=w;
      node.replaceChildren(el('strong','起点 '+s.start+' · 宽 '+s.width+' px'));
      for(const g of s.chars){
        const n=el('span',g.ch===' '?'␣':g.ch);n.append(el('b',String(g.width||'缺字')));
        if(!g.width)n.className='bad';node.append(n);
      }
    });
  });
  if(board){
    e.buf=buf;
    if(c.w===400){
      const out=new Uint8Array(30000).fill(255);
      buf.forEach((v,i)=>{if(v)out[15000*(v-1)+(i>>3)]&=~(128>>(i%8))});
      e.crc=bottomCrc(out);
    }else e.crc=bottomCrc(payload(c,buf,items));
    paintBoard(ctx,e);
  }else{
    e.crc=bottomCrc(buf);
    ctx.fillStyle='#101412';
    items.forEach((row,i)=>{
      const {off,x,y,w,h}=region(c,i);
      if(weather&&Number.isInteger(row)){
        const src=region(c,row);
        buf.fill(0,off,off+w*h/8);
        for(let k=0;k<src.h;k++){
          const start=src.off+k*src.w/8;
          buf.set(weather.subarray(start,start+src.w/8),off+(k+Math.floor((h-src.h)/2))*w/8);
        }
      }
      for(let j=0;j<w*h;j++)if(buf[off+(j>>3)]&(128>>(j%8)))ctx.fillRect(x+j%w,y+Math.floor(j/w),1,1);
    });
  }
  const ops=items.map(r=>r?.widget?.[0]);
  line('time').hidden=c.w===400;
  line('time').textContent=!board||ops.some(op=>[1,2,3,11].includes(op))?'应用后列入时钟页 · 本机时钟':
    ops.some(op=>[4,5,6,7,9,10].includes(op))?'应用后列入时钟页 · 日期与日历':'无本机时间组件 · 应用后不列入时钟页，保留原设置';
  e.visibleCrc=board?e.crc:bottomCrc(buf);
  const json=JSON.stringify(e.config);
  e.dirty=json!==e.original||(board&&!e.saved&&e.local);
  const links=fieldList(items,board),encoder=new TextEncoder();
  const drafts=links.filter(p=>e.definitions.has(p));
  const invalid=drafts.some(p=>!validKey(p.field)||localKey(p.field));
  const duplicate=drafts.find(p=>p.field&&(globalFields.some(f=>f.field_id===p.field)||links.some(q=>q!==p&&q.field===p.field)));
  const badRemoteFont=links.find(p=>!localKey(p.field)&&(p.font==='din'||p.font==='round'));
  if(invalid||duplicate||badRemoteFont)e.valid=false;
  const bytes=encoder.encode(json).length+links.reduce((sum,p)=>sum+3*p.max_chars-encoder.encode(JSON.stringify(p.text)).length+2,0)+(board?items.filter(r=>r?.shape==='bar'&&r.field).length*2:0);
  if(links.length>64)e.valid=false;
  if(bytes>12288)e.valid=false;
  lineMessage(invalid?'新字段 ID 只能用字母、数字、下划线和横杠，以字母或数字开头。':duplicate?'字段 '+duplicate.field+' 已存在，请从下拉列表选择或更换 ID。':badRemoteFont?'远程字段暂不支持 DIN/Round 展示字体，请改回默认点阵字体。':links.length>64?'动态文字段最多 64 个':bytes>12288?'按最大字数计算，模板超过本机存储上限 '+(bytes-12288)+' 字节':!e.valid?'请先修改标红的内容。':
    e.dirty?'草稿 · 尚未应用':board&&!e.saved?'整屏示例 · 不代表当前画面':board?'上次保存的本地模板':'当前模板',!e.valid);
  updateFeedHelper(e);
  if(typeof requestMissingGlyphs==="function")requestMissingGlyphs(e);
  studioUpdate();lineStatus();
}
function updateFeedHelper(e){
  const missBtn=line('fix-weather');
  if(missBtn){
    const need=neededWeatherFeeds(e.items,e.board);
    missBtn.hidden=!(!e.device.demo&&latestWeatherSchedule&&need.length);
    if(!missBtn.hidden)missBtn.textContent='开启所需天气接口（'+need.map(k=>feedLabels[k]).join('、')+'）';
  }
}
function lineFields(){
  const root=line('rows');root.replaceChildren();
  const e=editor,{items,c,board,remember}=editor;
  items.forEach((row,i)=>{
    const box=el('div','');box.className='line-row';root.append(box);
    const header=el('div','');header.className='line-title';box.append(header);
    const specs=board?metric(row):region(c,i),parts=board?row.parts:row;
    header.append(el('strong',board?(row.widget?widgetNames[row.widget[0]]:row.shape==='cal'?'动态月历':row.shape==='bar'?'进度条':row.shape?'矩形':'文字框')+' '+(i+1):(i<3?'右侧 '+(i+1):'底部 '+(i-2))+' · '+specs.w+'×'+specs.h));
    if(!board){
      const mode=el('select','');mode.setAttribute('aria-label','区域 '+(i+1)+' 来源');
      for(const [k,label] of [['base','保留底图'],['edit','自定义内容'],['weather','经典天气'],['blank','清空']])mode.add(new Option(label,k));
      mode.value=row===null?'base':Number.isInteger(row)?'weather':row.length?'edit':'blank';
      mode.onchange=()=>{
        if(row?.length)remember[i]=row;
        items[i]=mode.value==='edit'?remember[i]||[entry()]:mode.value==='blank'?[]:mode.value==='base'?null:i%3;
        lineFields();
      };
      header.append(mode);
      if(Number.isInteger(row)){
        const data=el('select','');data.setAttribute('aria-label','区域 '+(i+1)+' 经典天气');
        ['天气实况','温度范围','预警或风况'].forEach((name,j)=>data.add(new Option(name,String(j))));
        data.value=String(row);data.onchange=()=>{items[i]=Number(data.value);lineFields()};
        header.append(data);
      }
    }else{
      componentProperties(box,header,row,i);
    }
    if(parts?.length&&parts.length<16)header.append(button('＋ 添加一段',()=>{
      checkpoint();parts.push(entry('',4));lineFields();line('rows').children[i].querySelector('.line-seg:last-child input').focus();
    }));
    const segments=el('div','');segments.className='segments';box.append(segments);
    if(Array.isArray(parts))parts.forEach((seg,j)=>{
      const block=el('div','');block.className='line-seg';segments.append(block);
      for(const [key,label] of [['text',seg.field===undefined?'文字 '+(j+1):'本地值 / 预览文字'],['gap','前间隔 · px'],['limit','上限 · px']]){
        const field=el('label',label),input=el('input','');
        input.dataset.key=key;input.type=key==='text'?'text':'number';input.value=seg[key];
        if(key==='text'){
          input.maxLength=80;input.placeholder='输入文字';
          if(seg.field&&!localKey(seg.field)&&!e.definitions.has(seg)&&!e.device.demo){
            input.readOnly=true;input.placeholder='由远程字段提供';
          }
        }
        else{input.min=0;input.max=specs.w;input.step=1}
        input.oninput=()=>{checkpoint();seg[key]=key==='text'?input.value.normalize('NFC'):input.valueAsNumber;drawLines()};
        field.append(input);block.append(field);
      }
      const remove=button('移除',()=>{checkpoint();parts.splice(j,1);lineFields()});
      remove.disabled=parts.length===1;block.append(remove);
      segmentSource(block,seg,specs,j);
      const sdet=el('details','');sdet.className='seg-style';
      sdet.append(el('summary',isSymbol(seg.field)?'图标风格':'字体与字重'));
      const sg=el('div','');sg.className='style-grid';sdet.append(sg);
      if(isSymbol(seg.field)){
        const il=el('label','风格'),is=el('select','');
        [['0','经典实心'],['1','利落描边']].forEach(([v,n])=>is.add(new Option(n,v)));
        is.value=String(seg.bold||0);
        is.onchange=()=>{checkpoint();if(is.value==='1')seg.bold=1;else delete seg.bold;drawLines()};
        il.append(is);sg.append(il);
      }else{
        const fl=el('label','字体'),fs=el('select','');
        [['','默认点阵'],['din','几何粗黑 DIN'],['round','圆角仪表 Round']].forEach(([v,n])=>fs.add(new Option(n,v)));
        fs.value=seg.font||'';
        fs.onchange=()=>{checkpoint();if(fs.value)seg.font=fs.value;else delete seg.font;drawLines()};
        fl.append(fs);sg.append(fl);
        const wl=el('label','字重'),ws=el('select','');
        [['0','常规 1px'],['1','格内加粗'],['2','双向加粗']].forEach(([v,n])=>ws.add(new Option(n,v)));
        ws.value=String(seg.bold||0);
        ws.onchange=()=>{checkpoint();const v=Number(ws.value);if(v)seg.bold=v;else delete seg.bold;drawLines()};
        wl.append(ws);sg.append(wl);
      }
      block.append(sdet);
      const chars=el('div','');chars.className='chars';block.append(chars);
    });
    const meter=el('div','');meter.className='line-meter';meter.append(el('div',''));
    box.append(meter,el('small',''));
  });
  drawLines();studioUpdate(true);
}
const decodeRaster=s=>Uint8Array.from(atob(s),v=>v.charCodeAt(0));
function importLayout(data){
  const e=editor,c=e.c;
  const check=(ok)=>{if(!ok)throw Error('模板与画布不匹配，或内容格式错误')};
  check(data?.width===c.w&&JSON.stringify(data).length<=12288);
  const parts=a=>{
    check(Array.isArray(a)&&a.length<=16);
    return a.map(p=>{
      check(typeof p?.text==='string'&&Number.isInteger(p.gap)&&Number.isInteger(p.limit));
      const seg=entry(p.text,p.gap,p.limit);
      if(p.bold!==undefined){check(p.bold===1||p.bold===2);seg.bold=p.bold}
      if(p.font!==undefined){check(p.font==='din'||p.font==='round');seg.font=p.font}
      if(p.field!==undefined){
        check(validKey(p.field)&&Number.isInteger(p.max_chars));
        Object.assign(seg,{field:p.field,max_chars:p.max_chars});if(p.auto===true)seg.auto=true;
      }
      return seg;
    });
  };
  let next;
  if(data.elements){
    check(data.height===c.h&&Array.isArray(data.elements)&&data.elements.length<=128);
    next=data.elements.map(b=>{
      if(b?.widget){check(widgetOK(b.widget,c));return {widget:b.widget.slice()}}
      if(b?.shape==='rect'||b?.shape==='bar'||b?.shape==='cal'){
        const {x,y,w,size,red,shape,inv,r,stroke,dither,pct,field,cw,rh,date,rules,lunar}=b;
        check([x,y,w,size].every(Number.isInteger)&&typeof red==='boolean');
        const out={x,y,w,size,red,shape};
        if(shape==='rect'||shape==='bar'){
          if(inv!==undefined){check(typeof inv==='boolean');out.inv=inv}
          if(r!==undefined){check(Number.isInteger(r)&&r>=0&&r<=64);out.r=r}
          if(dither!==undefined){check(Number.isInteger(dither)&&dither>=0&&dither<=2);out.dither=dither}
        }
        if(shape==='rect'&&stroke!==undefined){check(Number.isInteger(stroke)&&stroke>=0&&stroke<=16);out.stroke=stroke}
        if(shape==='bar'){
          check(Number.isInteger(pct)&&pct>=0&&pct<=100);out.pct=pct;
          if(field!==undefined){check(Object.hasOwn(sysSources,field));out.field=field}
        }
        if(shape==='cal'){
          check(Number.isInteger(cw)&&cw>=20&&cw<=60&&Number.isInteger(rh)&&rh>=22&&rh<=50&&!!lunarAstro.parseYmd(date));
          out.cw=cw;out.rh=rh;out.date=date;
          if(rules!==undefined){check(rules===0||rules===1);out.rules=rules}
          if(lunar!==undefined){check(lunar===0||lunar===1);out.lunar=lunar}
        }
        return out;
      }
      check([b?.x,b?.y,b?.w].every(Number.isInteger)&&typeof b.red==='boolean'&&
        [12,16,24,32,36,48,64].includes(b.size)&&b.parts?.length);
      const tbox={...textBox(b.x,b.y,b.w,b.size,'',b.red),parts:parts(b.parts)};
      if(b.inv!==undefined){check(typeof b.inv==='boolean');tbox.inv=b.inv}
      return tbox;
    });
    if(!e.board)return freeDraft(next);
    checkpoint();return restoreDraft({items:next,sel:next.length?0:-1});
  }else{
    check(c.w!==400&&data.rows?.length===5&&Array.isArray(data.rows));
    next=data.rows.map(r=>[null,0,1,2].includes(r)?r:parts(r));
    e.board=false;e.config={width:c.w,rows:next};e.items=next;e.sel=0;e.remember=[];e.past=[];e.future=[];
    e.base=e.input.base?decodeRaster(e.input.base):new Uint8Array(c.n);
    if(e.base.length!==c.n)throw Error('经典时钟底图不完整');
    initStudio(e);lineFields();return;
  }

}
line('import').onclick=()=>line('file').click();
line('file').onchange=async ev=>{
  const f=ev.target.files[0],e=editor;ev.target.value='';
  if(!f||!e||e.pending)return;
  try{
    if(f.size>32768)throw Error('文件过大');
    const data=JSON.parse(await f.text());
    if(editor===e&&!e.pending&&(!unsaved()||confirm('导入会替换草稿，继续吗？'))){
      if(!e.device.demo){
        const useDate=latestSysDate||sysFallback('date.ymd');
        for(const item of data.elements||[]){
          if(item?.shape==='cal')item.date=useDate;
          if(item?.shape==='bar'&&item.field){const v=parseInt(localValue(item.field),10);if(!Number.isNaN(v))item.pct=Math.max(0,Math.min(100,v))}
        }
        for(const seg of fieldList(data.elements||data.rows||[],!!data.elements))
          if(Object.hasOwn(weatherSources,seg.field)||Object.hasOwn(sysSources,seg.field)||myFields[seg.field])seg.text=localValue(seg.field);
      }
      importLayout(data);
    }
  }catch(err){lineMessage(err.message,true)}
};
line('export').onclick=()=>{
  if(!editor?.valid)return;
  exportFile(editor.config,'layout-'+editor.c.w+'.json');
};
function showLayout(d,source){
  const data=clone(source),c=geometries[data.width],board=c.w===400||!!d.canvas_local;
  const base=data.base?decodeRaster(data.base):board?null:new Uint8Array(0);
  const weather=data.weather?decodeRaster(data.weather):null;
  if(!board&&(base.length!==c.n||weather&&weather.length!==region(c,3).off))throw Error('模板位图长度不符');
  const items=board?data.elements||(c.w===400?exampleBoard():starter(c)):data.rows.length===2?[...(d.weather_rows===false?[null,null,null]:[0,1,2]),...data.rows]:data.rows;
  const config=board?{width:c.w,height:c.h,elements:items}:{width:c.w,rows:items};
  editor={id:d.id,definitions:new Map(),c,board,base,weather,items,config,version:data.version,remember:[],device:d,input:source,
    sel:items.length?0:-1,past:[],future:[],saved:!board||!!data.elements,original:JSON.stringify(config)};
  initStudio(editor);
  line('size').textContent=c.w+' × '+c.h+' 像素';
  line('body').hidden=false;by('lines').hidden=false;
  lineFields();
  if(!editor.valid||!d.demo&&!d.design&&editor.saved&&editor.visibleCrc!==d.layout_crc)throw Error('预览校验未通过，请重新读取');
}
async function openLines(d){
  if(editor?.pending||editor?.storing)return;
  if(unsaved()&&!confirm('重新读取会放弃未保存的草稿，继续吗？'))return;
  if(!d.layout_version)return openDesign(d,designSize(d),designReason(d));
  if(location.hash!=='#templates')location.hash='templates';
  line('draft').hidden=true;
  by('template-target').value='d:'+d.id;
  const request=++lineRequest;
  editor=null;by('lines').hidden=false;line('body').hidden=true;
  line('title').textContent=d.id+' · 模板编辑器';
  line('hint').textContent='正在从网关加载模板和字库…';
  by('lines').scrollIntoView({block:'start'});
  try{
    const r=await fetch('/api/layout?id='+encodeURIComponent(d.id),{cache:'no-store'});
    const data=await r.json();
    if(!r.ok)throw Error(data.error||'读取失败');
    await prepareEditor(data);
    if(request!==lineRequest)return;
    if(data.version!==d.layout_version)throw Error('状态已变化，请重新打开');
    showLayout(d,data);if(d.gallery_hold)line('hint').textContent='相册模式已暂停模板更新。停止轮播后可以重新应用模板。';if(d.picture_active)line('hint').textContent='当前显示单图。下面是新模板草稿，应用后会替换图片。';if(line('library').open)openLibrary();else line('library').open=true;
    if(location.hash==='#templates')by('lines').scrollIntoView({block:'start'});
    if(fieldList(editor.items,editor.board).some(p=>!localKey(p.field)))fetchChoices(editor);
  }catch(e){if(request===lineRequest){editor=null;line('body').hidden=true;line('hint').textContent=e.message;
    const box=line('draft');box.hidden=false;
    box.replaceChildren(button('打开本地模板库',()=>openDesign(d,designSize(d),'当前模板读取失败。')));
  }}
}
line('close').onclick=()=>{
  if(unsaved()&&!confirm('关闭会放弃未保存的草稿，继续吗？'))return;
  ++lineRequest;editor=null;by('lines').hidden=true;
};
line('reload').onclick=()=>{const d=currentLine();if(d?.layout_version)openLines(d);else lineMessage('正在等待可核对的模板',true)};
line('add').onclick=()=>addComponent();
line('add').draggable=true;
line('add').ondragstart=ev=>ev.dataTransfer.setData('application/x-eink',line('kind').value);
paper.ondragover=ev=>{
  if(!editor?.board||editor.pending||!ev.dataTransfer.types.includes('application/x-eink'))return;
  ev.preventDefault();paper.classList.add('drop');
};
paper.ondragleave=()=>paper.classList.remove('drop');
paper.ondrop=ev=>{
  paper.classList.remove('drop');
  if(!ev.dataTransfer.types.includes('application/x-eink'))return;
  ev.preventDefault();addComponent(pagePt(ev));
};
function addComponent(at){
  const e=editor;if(!e?.board||e.items.length>=128||e.pending)return;
  const key=line('kind').value,op=Number(key),big=e.c.w===250;
  if(key==='rect')insertLayer({x:12,y:12,w:80,size:8,red:false,shape:'rect'},at);
  else if(key==='bar')insertLayer({x:12,y:12,w:120,size:8,red:false,shape:'bar',r:2,pct:parseInt(sysFallback('progress.year'),10)||50,field:'progress.year'},at);
  else if(key==='cal')insertLayer({x:8,y:40,w:224,size:174,red:false,shape:'cal',cw:32,rh:29,date:latestSysDate||sysFallback('date.ymd'),rules:0,lunar:0},at);
  else if(!op){
    insertLayer(textBox(12,12,e.c.w===400?180:96,e.c.w===400?24:16),at);
    line('rows').lastChild.querySelector('.line-seg input').focus();
  }else{
    const days=Math.floor(Date.now()/86400000)-10957+30;
    const [a,b]=op===9?[big?20:18,big?16:13]:op===10?[days&255,days>>8]:op===11?[90,4]:[0,0];
    insertLayer({widget:[op,8,4,1,0,a,b,0]},at);
  }
};
line('save').onclick=()=>submitTemplate(false);
line('force').onclick=()=>submitTemplate(true);
async function submitTemplate(force){
  lineStatus();if(!editor||line(force?'force':'save').disabled)return;
  const e=editor;
  const native=e.board&&e.c.w!==400;
  const blank=e.items.flatMap((r,i)=>r?.length===0?[i+1]:[]);
  const links=fieldList(e.items,e.board);
  const remote=links.filter(v=>!localKey(v.field));
  const restore=!e.board&&!!(e.device.canvas_local||e.device.rescue);
  const take=!force&&!e.local&&!restore;
  if(links.some(p=>namedLocal(p.field)&&!Object.hasOwn(myFields,p.field))&&!confirm('部分本机字段尚未创建，暂时保留模板内文字。继续吗？'))return;
  if(links.some(p=>Object.hasOwn(weatherSources,p.field)&&(!Object.hasOwn(latestWeather,p.field)||latestWeather[p.field]==='--'))&&
     !confirm('部分天气数据暂缺，将显示占位符。逐小时、临近降水和空气质量可在本地天气中开启。确认继续？'))return;
  const sourceNote=remote.length?'本地模板将向 VPS 订阅 '+[...new Set(remote.map(p=>p.field))].join('、')+'，发送字段 ID、排版限制和内容摘要。':'';
  if(!confirm(e.id+' · '+(force?'强制应用将覆盖当前画面和模板，即使画面相同也会刷新。':'')+(take?'应用后停止接收 VPS 整图，保留登记和所选全局字段。':restore?'恢复经典时钟，再应用五行设置。':'')+sourceNote+(native?'会覆盖标签唯一的自由画布，暂停经典五行天气。请先导出需要保留的画布。':'')+(e.board?(e.items.length?'将替换整幅画面。':'将清空整块屏幕。'):blank.length?'将清空区域 '+blank.join('、')+'。':'')+'确认应用到此屏？'))return;
  e.storing=true;lineStatus();
  try{
    await createDraftFields(e);
    if(remote.some(p=>/^eink_(clock_(plan|note)|task_[1-4])$/.test(p.field))){
      if(!remoteEnabled&&remote.some(p=>!p.text))throw Error('远程字段尚未填充，请连接 VPS 获取内容后再应用。');
      if(remoteEnabled){
      if(readingChoices)await readingChoices;
      if(!directoryLoaded)await readGlobal();
      for(const p of remote){
        const f=globalFields.find(f=>f.field_id===p.field);
        if(f)p.text=f.overlay?.value??f.value;
        else if(/^eink_(clock_(plan|note)|task_[1-4])$/.test(p.field))throw Error('请先在 VPS 创建预置字段 '+p.field);
      }
      await prepareEditor(e.config);lineFields();
      }
    }
  }catch(err){lineMessage(err.message,true);return}
  finally{e.storing=false;if(editor===e)lineStatus()}
  if(editor!==e||!e.valid||e.pending||(force?line('force').disabled:currentLine()?.layout_version!==e.version))return;
  const data={action:native?'canvas':'layout',id:e.id,line_version:e.version,line_crc:e.crc,config:e.config};
  if(force)Object.assign(data,{force_template:true,address:e.device.address,expected_canvas_crc:e.device.canvas_tag_crc??0});
  if(take)data.take_local=true;
  if(restore)data.restore_classic=true;
  e.pending=true;e.started=Date.now();e.deadline=e.started+180000;lineStatus();lineMessage('正在提交…');
  e.operation=null;e.sameConfirmed=false;e.lastProgress=null;
  const sent=await action(data,e);
  if(editor!==e||!e.pending)return;
  if(sent===undefined&&by('message').textContent==='连接失败'){
    lineMessage('网页连接中断，正在核对标签，请勿重复提交。');return;
  }
  if(!sent){e.pending=false;lineStatus();lineMessage(by('message').textContent||'请稍后再试',true);return}
  lineMessage('已提交，等待网关与标签核对。');
};
const qw=k=>document.getElementById('qw-'+k);
const feedKeys=['current','daily','alerts','hourly','minutely','air'];
const minuteText=n=>[Math.floor(n/60),n%60].map(x=>String(x).padStart(2,'0')).join(':');
function readPlan(){
  const mode=qw('policy').value;
  const plan={mode};
  for(const k of [...feedKeys,'floor'])plan[k]=qw(k).valueAsNumber;
  for(const k of ['start','end'])plan[k]=qw(k).valueAsNumber/60000;
  return plan;
}
function updateBudget(){
  let p=readPlan();const timed=['slow','pause'].includes(p.mode);
  for(const k of ['start','end','floor',...feedKeys]){
    const disabled=k==='floor'?p.mode!=='slow':feedKeys.includes(k)?p.mode==='manual':!timed;
    qw(k).disabled=disabled;
    if(disabled&&(!qw(k).value||!qw(k).validity.valid||(k==='minutely'&&qw(k).valueAsNumber>0&&qw(k).valueAsNumber<5)))qw(k).value=qw(k).defaultValue;
  }
  p=readPlan();
  for(const k of feedKeys)qw('est-'+k).textContent='—';
  qw('minutely').setCustomValidity(p.mode!=='manual'&&p.minutely>0&&p.minutely<5?'请填 0 或至少 5 分钟':'');
  qw('end').setCustomValidity(timed&&p.end===p.start?'闲时起止时间不能相同':'');
  if(!qw('plan').checkValidity()){qw('budget').textContent='请检查时间和间隔';return}
  const idle=timed?(p.end-p.start+1440)%1440:0;
  let count=0;
  for(const k of feedKeys){
    const freq=p.mode==='manual'||!p[k]?0:(1440-idle)/p[k]+(p.mode==='slow'?idle/Math.max(p.floor,p[k]):0);
    qw('est-'+k).textContent=freq?'约 '+Number(freq.toFixed(1))+' 次/天':'仅手动';
    count+=freq;
  }
  qw('budget').textContent=p.mode==='manual'?'不自动请求天气，预警也需手动更新':'启用后预计每天约 '+Math.round(count)+' 次和风请求';
}
qw('plan').oninput=updateBudget;
function showPlan(s,d,reset){
  const p=d?.schedule||s.schedule;
  qw('controls').hidden=!p;
  if(!p)return;
  if(reset){
    for(const k of [...feedKeys,'floor','start','end']){
      qw(k).defaultValue=qw(k).value=['start','end'].includes(k)?minuteText(p[k]):(p[k]??0);
    }
    qw('policy').value=p.mode;
    qw('result').textContent='';
    updateBudget();
  }
  const running=['queued','running'].includes(s.manual);
  qw('refresh').disabled=!['key','jwt'].includes(s.mode)||running||!!(d&&(!d.online||d.pending||d.refresh_pending));
  for(const k of feedKeys)qw('once-'+k).disabled=qw('refresh').disabled;
  const result={queued:'等待更新',running:'正在更新',success:'本次更新成功',failed:'更新未完成，请查看各项状态',blocked:'暂不可更新，请检查限流、凭据或重试时间',unknown:'重启前的更新结果未知'}[s.manual];
  const policy=d?.plan_pending?'频率等待同步':s.schedule?.mode==='manual'?'仅手动':s.idle_hours?(s.schedule.mode==='slow'?'闲时降频中':'闲时暂停中'):'正常时段';
  const progress=d?.refresh_pending?'已提交，等待网关接收':d?.refresh_expired?'更新请求已过期':result;
  qw('progress').textContent=[policy,progress,!d?.refresh_pending&&!d?.refresh_expired&&s.manual_at?new Date(s.manual_at*1000).toLocaleString():''].filter(Boolean).join(' · ');
}
qw('plan').onsubmit=async e=>{
  e.preventDefault();
  if(await action({action:'qw_schedule',config:readPlan()}))qw('result').textContent='已提交频率设置，请查看顶部回执。';
};
qw('refresh').onclick=async()=>{
  if(await action({action:'qw_refresh'}))qw('result').textContent='已提交本次更新，请查看上方各项结果。';
};
for(const feed of feedKeys)qw('once-'+feed).onclick=async()=>{
  if(await action({action:'qw_refresh',config:{feed}}))qw('result').textContent='已提交单次查询，不改变更新频率。';
};
let planStamp='';
let savedWeather={};
function weatherMode(){
  const mode=qw('mode').value;
  for(const id of ['host','lat','lon','iss','sub','kid','secret','pem']){
    const jwtOnly=['iss','sub','kid','pem'].includes(id);
    const show=mode!=='off'&&(!jwtOnly||mode==='jwt');
    qw(id).parentElement.hidden=!show;
    qw(id).disabled=!show;
    qw(id).required=show&&!['secret','pem'].includes(id);
  }
  qw('label').textContent=mode==='jwt'?'Ed25519 私钥（64 位十六进制种子）':'API Key';
  qw('secret').placeholder=mode===savedWeather.mode&&savedWeather.credential?'••••••••  留空沿用':'请输入新凭据';
  qw('secret').value=qw('pem').value='';
  qw('save').textContent=mode==='off'?'停用并删除配置':'保存天气配置';
}
qw('mode').onchange=weatherMode;
function showWeather(config){
  savedWeather=config||{};
  qw('mode').value=savedWeather.mode==='jwt'?'jwt':'key';
  for(const k of ['host','iss','sub','kid'])qw(k).value=savedWeather[k]||'';
  for(const k of ['lat','lon'])qw(k).value=Number.isInteger(savedWeather[k])?savedWeather[k]/100:'';
  weatherMode();
}
async function weatherInput(){
  const mode=qw('mode').value;
  if(mode==='off'){
    if(!confirm('删除天气配置？独立时钟保留当前画面，受 VPS 管理的时钟恢复远程内容。'))return null;
    return {mode};
  }
  const data={mode,host:qw('host').value.trim().toLowerCase().replace(/^https:\/\//,'').replace(/\/$/,'')};
  if(data.host.length>120||!/^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+qweatherapi\.com$/.test(data.host))throw Error('请核对和风专属 API Host');
  for(const k of ['lat','lon']){
    const n=qw(k).valueAsNumber;
    if(!Number.isFinite(n)||Math.abs(n)>(k==='lat'?90:180))throw Error('请核对经纬度');
    data[k]=Math.round(n*100);
  }
  data.secret=qw('secret').value.trim();
  if(mode==='jwt'){
    for(const k of ['iss','sub','kid'])data[k]=qw(k).value.trim();
    if(!/^Q[A-Za-z0-9]{9}$/.test(data.iss)||![data.kid,data.sub].every(v=>/^[\w-]{1,32}$/.test(v)))throw Error('请检查开发者、项目和凭据 ID');
    const file=qw('pem').files[0];
    if(file){
      if(data.secret)throw Error('请在文件和手动输入之间任选一种');
      try{
        if(file.size>4096)throw Error();
        const raw=(await file.text()).replace(/-----(BEGIN|END) PRIVATE KEY-----|\s/g,'');
        const der=Array.from(atob(raw),c=>c.charCodeAt(0).toString(16).padStart(2,'0')).join('');
        if(!/^302e020100300506032b657004220420[0-9a-f]{64}$/.test(der))throw Error();
        data.secret=der.slice(-64);
      }catch{throw Error('请使用未加密的 Ed25519 PKCS#8 PEM 私钥')}
    }
  }
  if(!data.secret){
    if(savedWeather.mode!==mode||!savedWeather.credential||savedWeather.host!==data.host)throw Error('首次配置、切换认证或更换 Host 请填写凭据');
    data.keep=true;
  }else if(!(mode==='jwt'?/^[0-9a-f]{64}$/i:/^[\w-]{8,128}$/).test(data.secret))throw Error('凭据格式无效');
  return data;
}
let weatherLoaded='';
qw('form').onsubmit=async e=>{
  e.preventDefault();
  try{
    const config=await weatherInput();if(!config)return;
    if(await action({action:'qweather',config})){
      qw('secret').value=qw('pem').value='';
      weatherLoaded='';
      qw('feedback').textContent='已提交，请查看页面顶部的网关回执。';
    }else qw('feedback').textContent='未提交，请稍后重试。';
  }catch(e){qw('feedback').textContent=e.message}
};
// A field refresh can advance the tag generation while a draft is open.
// Only merge dynamic text if every element and binding still matches.
async function mergeFreshFields(e,d){
  if(!e?.board||!d?.canvas_local||!e.device.canvas_local||e.pending||e.storing||
     e.merging||!d.layout_version||d.layout_version===e.version||d.clock_confirming||
     d.canvas_missing||d.status==='refreshing'||e.checkedVersion===d.layout_version)return;
  e.merging=true;
  try{
    const r=await fetch('/api/layout?id='+encodeURIComponent(d.id),{cache:'no-store'});
    if(!r.ok)return;
    const data=await r.json();
    if(editor!==e||e.pending||e.storing||data.version!==currentLine()?.layout_version||
       data.version!==d.layout_version||!Array.isArray(data.elements))return;
    const shape=items=>JSON.stringify(items,function(k,v){
      if(k==='text'&&this.field)return '';
      if(k==='date'&&this.shape==='cal')return '';
      if(k==='pct'&&this.shape==='bar'&&this.field)return 0;
      if(v&&typeof v==='object'&&!Array.isArray(v))return Object.fromEntries(Object.entries(v).sort(([a],[b])=>a.localeCompare(b)));
      return v;
    });
    const prev=JSON.parse(e.original);
    e.checkedVersion=data.version;
    if(!prev.elements||shape(prev.elements)!==shape(data.elements))return;
    const values=new Map(fieldList(data.elements,true).map(p=>[p.field,p.text]));
    const update=items=>{
      for(const p of fieldList(items,true))if(values.has(p.field))p.text=values.get(p.field);
      items.forEach((item,i)=>{
        const fresh=data.elements[i];
        if(item?.shape==='cal'&&fresh?.shape==='cal')item.date=fresh.date;
        if(item?.shape==='bar'&&item.field&&fresh?.shape==='bar')item.pct=fresh.pct;
      });
    };
    update(prev.elements);
    update(e.items);
    e.original=JSON.stringify(prev);e.input=data;e.device=d;e.version=data.version;
    drawLines();
    if(e.valid)lineMessage(e.dirty?'字段已更新，已保留你的编辑。请核对预览后应用。':'已同步最新字段。');
  }catch{}finally{e.merging=false}
}
function editOmProfile(d){
  const choice=by('om-choice'),dialog=by('om-dialog');
  by('om-title').textContent=d.id+' · 局刷策略';
  if(!choice.dataset.small)choice.dataset.small=JSON.stringify(Array.from(choice.options,o=>o.text));
  const labels=d.om42?['原局刷 · 约 0.8 秒，残影重','C1 · 较短多阶段（实验）','C2 · 约 2 秒（默认）','仅三色全刷 · 约 23 秒']:JSON.parse(choice.dataset.small);
  labels.forEach((text,i)=>choice.options[i].text=text);
  by('om42-note').hidden=!d.om42;
  choice.options[4].hidden=choice.options[4].disabled=!!d.om42||!d.om_inv_pass;
  choice.value=String(d.om_profile_active);
  choice.onchange=()=>{by('om-warning').hidden=choice.value!=='4'};
  choice.onchange();
  by('om-cancel').onclick=()=>dialog.close();
  by('om-form').onsubmit=async e=>{
    e.preventDefault();
    if(await action({action:'om_profile',id:d.id,address:d.address,config:{profile:Number(choice.value)}}))dialog.close();
  };
  dialog.showModal();
}
let refreshSeq=0,shownSeq=0;
async function refresh(){
  const seq=++refreshSeq;
  try{
    const r=await fetch('/api/state',{cache:'no-store'});if(!r.ok)throw Error();
    const s=await r.json();if(!s.csrf||seq<shownSeq)return;shownSeq=seq;token=s.csrf;
    sparseFonts=!!s.glyphs;latestWeather=s.weather_fields||{};latestSysFields=s.sys_fields||{};latestSysDate=s.sys_date||'';latestWeatherSchedule=s.qweather?.schedule||null;lineDevices=s.displays||[];updateTargets();
    galleryUI.update(s);
    if(editor)updateFeedHelper(editor);
    if(editor?.pending&&!sending){
      const e=editor,d=currentLine(),ours=e.operation!=null&&s.operation_id===e.operation;
      if(ours&&s.busy){
        // Time spent behind other screens must not consume the transfer budget.
        // Repeated identical polls cannot keep a stuck operation alive.
        if(s.operation&&s.operation!==e.lastProgress){
          e.lastProgress=s.operation;
          e.deadline=Date.now()+180000;
        }
        lineMessage(s.operation+' · '+Math.floor((Date.now()-e.started)/1000)+' 秒');
      }
      else if(d?.clock_confirming)lineMessage('正在只读核对回执，请勿重复提交。');
      else if(ours&&!s.busy&&(d?.layout_version===e.version||e.device.rescue&&!d?.layout_version)&&!d.line_pending&&d.status!=='refreshing'){
        if(['已保存模板，画面相同，跳过传图','已全刷当前画面，内容未修改','整幅模板已全刷'].includes(s.operation))e.sameConfirmed=true;
        else {e.pending=false;lineMessage(s.operation||'请核对当前模板。',true)}
      }
    }
    lineStatus();
    if(editor&&!editor.pending)mergeFreshFields(editor,currentLine());
    const wasRemote=remoteEnabled;
    remoteEnabled=s.vps_enabled!==false;
    if(editor)line('exchange').hidden=editor.libTab!=='mine'||editor.device.demo||!remoteEnabled;
    remoteConfigured=s.vps_configured!==false;
    by('remote').hidden=!remoteConfigured;
    by('remote-settings').hidden=by('sync').hidden=by('template-manager').hidden=!remoteEnabled;
    by('vps-toggle').textContent=remoteEnabled?'暂停 VPS 连接':'恢复 VPS 连接';
    const scope=by('form').elements.scope;
    if(!wasRemote&&remoteEnabled)scope.value='local';
    if(!remoteEnabled&&scope.value!=='local'){
      scope.value='local';scope.onchange();
    }
    scope.disabled=!remoteEnabled;
    const w=s.qweather;
    by('diagnostics').hidden=!s.min_heap;
    if(s.min_heap){
      const stats=[el('p','最大连续内存 '+Math.floor((s.internal_block||0)/1024)+' KiB · 最低空闲堆 '+Math.floor(s.min_heap/1024)+' KiB · 最低空闲 PSRAM '+(s.min_psram/1048576).toFixed(2)+' MiB')];
      if(w)stats.push(el('p','和风请求尝试 '+w.http_attempts+' 次 · 正文 '+w.body_bytes+' B · 缓存写入 '+w.cache_writes+' 次'));
      for(const d of lineDevices.filter(d=>d.tag_clock))stats.push(el('p',d.id+' · 整卡提交 '+d.clock_commit_attempts+
        ' 次 · 已确认 '+d.clock_confirmed_commits+' 次'+(d.clock_confirm_ms!=null?' · 上次确认 '+(d.clock_confirm_ms/1000).toFixed(1)+' 秒'+(d.clock_confirm_reconnected?'（含重连）':''):'')));
      by('run-stats').replaceChildren(...stats);
    }
    by('weather').hidden=!w;
    if(w){
      const nextPlan=JSON.stringify(w.schedule);
      showPlan(w,null,nextPlan!==planStamp);
      planStamp=nextPlan;
      const stamp=JSON.stringify([w.revision,w.result,w.mode,w.lat,w.lon,w.host]);
      if(!s.busy&&weatherLoaded!==stamp){
        showWeather(w);
        weatherLoaded=stamp;
      }
      const label={key:'API Key',jwt:'JWT',off:'未启用',invalid:'配置损坏'}[w.mode];
      const messages=[label,w.self_test?'认证与解压自检通过':'自检失败'];
      if(['key','jwt'].includes(w.mode)){
        messages.push('全网关共享',!w.ready?'等待完整天气':w.stale?'使用缓存，数据可能过期':'天气已就绪');
        if(w.observed)messages.push('观测于 '+new Date(w.observed*1000).toLocaleString());
        if(w.hold_until>Date.now()/1000)messages.push('暂停至 '+time(w.hold_until));
        if(w.cache_error)messages.push('保存缓存失败');
      }
      by('weather-summary').textContent=messages.join(' · ');
      const hours=Array.from({length:6},(_,i)=>'weather.h'+i+'.')
        .filter(k=>latestWeather[k+'time']&&latestWeather[k+'time']!=='--')
        .map(k=>latestWeather[k+'time']+' '+latestWeather[k+'rain']);
      const rain=latestWeather['weather.nowcast'];
      const aqi=latestWeather['weather.aqi'];
      qw('outlook').textContent=[aqi&&aqi!=='--'?'和风天气 · 中国 AQI '+aqi:'',rain&&rain!=='--'?'和风天气 · 临近降水 '+rain:'',hours.length?'和风天气 · 逐小时降水概率 '+hours.join(' · '):''].filter(Boolean).join('  /  ');
      feedKeys.forEach((key,i)=>{
        const f=w.feeds?.[i];
        const row=qw('state-'+key);
        if(!f){row.textContent='';return}
        const reason={'-101':'数据校验失败','-102':'签名失败','-103':'内存不足','-104':'观测时间无效','-105':'观测时间超出范围','-106':'温度无效','-107':'天气名称不适配','-108':'风级无效',401:'凭据无效',403:'无权访问',429:'请求超限'}[f.code];
        const status=reason||(f.code<0?'连接失败':f.code?'HTTP '+f.code:f.ok_at?'已读缓存':'尚未查询');
        row.textContent=[status,f.ok_at?'上次成功 '+time(f.ok_at):'',f.retry_at>Date.now()/1000?'可重试 '+time(f.retry_at):''].filter(Boolean).join(' · ');
      });
    }
    by('system').replaceChildren(...[
      s.gateway, 'IP '+s.ip, 'Wi-Fi '+s.wifi_rssi+' dBm', 'PSRAM '+(s.psram_free/1048576).toFixed(1)+' MB 空闲',
      '空闲堆 '+Math.round(s.heap/1024)+' KB', ...(remoteEnabled?['上次同步 '+time(s.last_poll),
      '上次心跳 '+time(s.last_heartbeat)]:['本地独立运行']), ...(remoteEnabled&&s.wake_until>Date.now()/1000?['临时唤醒至 '+time(s.wake_until)]:[])
    ].map(t=>el('span',t)));
    if(!settingsLoaded&&s.poll_seconds){const f=by('settings').elements;
      f.night.value=s.hourly_night?'hourly':'normal';f.seconds.value=s.poll_seconds;
      f.led.value=s.led?'on':'off';settingsLoaded=true}
    if(s.template_manager)by('template-manager').href=s.template_manager;
    renderClocks(s.displays||[]);
    if(!sending)by('message').textContent=s.operation||'';
    if(screenReceipt&&screenReceipt.operation===s.operation_id&&!s.busy){
      if(['屏幕已保存','屏幕 ID 已更新，原模板和设置保留','屏幕已改名，等待重建字段订阅'].includes(s.operation))resetScreen();
      screenReceipt=null;by('edit-info').textContent=s.operation;
    }
    by('sync').disabled=s.busy;
    by('scan').disabled=s.busy;
    by('measure').disabled=s.busy;
    by('nearby').replaceChildren(...(s.nearby||[]).map(d=>{
      const n=el('div','');n.className='card';
      n.append(el('strong',d.name||'墨水屏'),el('p',d.address+' · '+d.rssi+' dBm'));
      n.append(button('填入地址',()=>{resetScreen();const f=by('form').elements;f.address.value=d.address;
        f.id.focus()}));return n;
    }));
    const cards=(s.displays||[]).map(d=>{
      const card=el('article','');card.className='card'+(d.enabled?'':' paused');
      card.append(el('strong',d.id),el('p',(d.kind==='xl3'?'4.2 寸 · 400×300':'2.13 寸 · '+(d.tag_clock?(d.panel_width===250?'高分 250×122':d.panel_width===212?'低分 212×104':'等待识别'):'低分 212×104'))+' · '+d.address),el('p',bleLabel(d)));
      card.append(el('p',!d.enabled?'已暂停':d.clock_confirming?'等待确认上次刷新':detail[d.status]||d.status));
      const info=el('p',d.kind==='xl3'&&d.local_only?(d.gallery_hold?(d.gallery_minutes?'标签离线轮播 · 每 '+d.gallery_minutes+' 分钟':d.gallery_checked?'轮播已停止 · 保留末帧':'相册模式 · 请读取标签状态'):d.layout_saved?(d.picture_active?'单图显示 · ':'本地模板 · ')+time(d.updated):'本地模式 · 等待应用模板'):d.tag_clock?'全功能固件 · '+(d.clock_width||'?')+'×'+(d.clock_height||'?')+' · 上次校时 '+time(d.clock_last_sync):
        '已应用 '+d.version+(d.desired?' / 目标 '+d.desired:'')+' · '+time(d.updated)+
        (d.path?' · '+(d.path==='tag_flash'?'标签 Flash':'屏幕 RAM'):''));
      info.className='tag';card.append(info);
      if(d.canvas_ms)card.append(el('small','最近画布操作 '+(d.canvas_ms/1000).toFixed(1)+' 秒'+(d.canvas_interval_ms?' · 蓝牙间隔 '+d.canvas_interval_ms+' ms':'')));
      if(d.tag_clock){const t=d.clock_telemetry||{};
        clockProtection(card,d);
        card.append(el('p','电池 '+(t.battery_mv??'—')+' mV · 温度 '+(t.temperature_c??'—')+' °C'));
        card.append(el('p','已成功刷新 '+(t.successful_refresh_count??'—')+' 次 · 连续局刷 '+(t.partial_count??'—')+' 次'));
        card.append(el('p','上次模式 '+({full:'全刷',partial_bw:'黑白局刷',unknown:'未知'}[t.last_refresh_mode]||'—')+' · 采样 '+time(t.sampled_at)));
      }
      const buttons=el('div','');buttons.className='buttons';
      if(d.kind==='xl3' && !Number.isInteger(d.om_profile_active)){
        const probe=button('读取刷新能力',()=>action({action:'om42_read',id:d.id,address:d.address}));
        probe.disabled=!d.enabled||s.busy;
        buttons.append(probe);
      }
      if(Number.isInteger(d.om_profile_active)){
        const label=['原局刷','C1','C2','仅三色全刷','INV_PASS ⚠ 可能缩短寿命'][d.om_profile_active];
        card.append(el('p','本屏所有模板 · 局刷策略 '+label));
        const edit=button('局刷策略',()=>editOmProfile(d));
        edit.disabled=!d.enabled||s.busy||d.clock_busy||d.clock_confirming;
        buttons.append(edit);
      }
      const mins=d.content_minutes||0;
      card.append(el('p','内容更新 · '+(mins?'最短间隔 '+mins+' 分钟':'随变化')+
        (d.content_mode?' · 上次'+(d.content_mode==='full'?'全刷':'黑白局刷'):'')+
        (d.content_at?' · '+time(d.content_at):'')));
      if(d.tag_clock&&d.content_partial===false&&d.clock_width)card.append(el('p','旧版标签更新内容需要全刷，升级后支持黑白局刷。'));
      buttons.append(button('刷新间隔',()=>{
        const raw=prompt(d.id+' 内容最短刷新间隔（分钟）\n0 随变化，1–1440 分钟。内容相同不刷。\n不影响走时、校时、传感器或天气接口。',String(mins));
        if(raw===null)return;
        if(!/^\d+$/.test(raw.trim())||Number(raw)>1440){alert('请输入 0 至 1440 的整数');return}
        return action({action:'content_period',id:d.id,config:{minutes:Number(raw)}});
      }));
      if(d.enabled&&!d.clock_confirming)buttons.append(button('手动全刷',()=>{
        if(confirm('全刷 '+d.id+' 当前画面以消除残影？屏幕会闪烁，无需重新查询天气。'))
          return action({action:'manual_full',id:d.id});
      }));
      if(d.canvas_local&&d.layout_version)buttons.append(button('恢复经典五行',()=>{
        if(confirm('恢复之前的经典时钟和五行配置？请先导出自由画布。'))action({action:'classic',id:d.id,line_version:d.layout_version});
      }));
      if(d.canvas_external)card.append(el('p',d.canvas_match_version?
        '当前画布缺少匹配的模板。可按原屏幕 ID 找回，或导入原始 JSON。核对一致后恢复字段更新。':
        '画布尚未核对，已暂停字段下发。请先校时并读取传感器。'));
      const match=async config=>{
        if(config?.width!==d.panel_width||config.height!==d.panel_height||!Array.isArray(config.elements))
          throw Error('请选择同尺寸的网关画布 JSON');
        const keys=[...new Set(fieldList(config.elements,true).map(x=>x.field))];
        if(!confirm(d.id+' · 重新核对实屏，只有一致才绑定。'+
          (keys.length?'恢复更新的字段有 '+keys.join('、')+'。':'')+
          (d.snapshot_shared?'匹配后沿用此前的预览授权。':'')+'继续吗？'))return;
        await action({action:'match_canvas',id:d.id,address:d.address,line_version:d.canvas_match_version,
          line_crc:d.canvas_tag_crc,config});
      };
      if(d.canvas_match_version)buttons.append(button('按原 ID 找回模板',async()=>{
        const old=prompt('输入这块屏之前使用的 ID。只查当前蓝牙地址的本地副本。')?.trim();
        if(!old)return;
        try{
          for(const staged of [0,1]){
            const r=await fetch('/api/canvas-draft?id='+encodeURIComponent(d.id)+'&previous_id='+encodeURIComponent(old)+'&staged='+staged,{cache:'no-store'});
            if(r.status===404)continue;
            if(!r.ok)throw Error('副本读取失败，请稍后重试');
            const copy=await r.json();
            if(copy.crc===d.canvas_tag_crc)return await match(copy.config);
          }
          throw Error('没有与此屏画面一致的副本。可以导入备份或恢复经典五行。');
        }catch(error){by('message').textContent=error.message}
      }));
      if(d.canvas_restore_available)buttons.append(button('切回经典五行',()=>{
        if(confirm(d.id+' · 将切换到标签原有的经典卡片并全刷。当前画布没有匹配副本，请先确认无需保留。'))
          action({action:'classic',id:d.id,address:d.address,line_version:d.canvas_match_version,line_crc:d.canvas_tag_crc,take_local:true});
      }));
      if(d.canvas_match_version)buttons.append(button('导入匹配副本',()=>{
        const file=document.createElement('input');file.type='file';file.accept='.json,application/json';
        file.onchange=async()=>{
          const f=file.files[0];if(!f)return;
          try{
            if(f.size>32768)throw Error('文件过大');
            await match(JSON.parse(await f.text()));
          }catch(error){by('message').textContent=error.message}
        };
        file.click();
      }));
      if(d.canvas_local)card.append(el('small',d.canvas_digest_supported?'标签画布校验值已匹配':'旧版标签 · 依据版本、样式与网关副本核对'));
      if(d.canvas_missing)card.append(el('p','无法核对先前的画布。请导入已导出的模板重新应用，或恢复经典五行。'));
      if(d.renderer)card.append(el('p','画面 · '+({local:'按模板字段更新',vps:'VPS 整图兼容模式',protected:'标签原画面受保护'}[d.renderer])+' · '+(!d.remote_managed?'不上报整屏状态':remoteEnabled?'VPS 已登记':'VPS 连接已暂停')));
      if(d.snapshot_shared||d.snapshot_ready){
        const shared=!!d.snapshot_shared,dynamic=!!d.snapshot_dynamic;
        const label=!shared?'关闭':!remoteEnabled?'已暂停 VPS 连接':!d.snapshot_ready?'等待核对画面':
          d.snapshot_mismatch?'类型已更改，暂停共享':d.snapshot_published?'已同步 · '+time(d.snapshot_confirmed_at):'等待网关同步';
        card.append(el('p','远程预览 · '+label));
        if(dynamic)card.append(el('small','时钟模拟图按标签时间推算，温度沿用最后采样。'));
        const toggle=(title,on)=>{
          const b=button(title,()=>{
            const reason=!on?'停止上传，下次成功心跳后清除 VPS 上的本地快照。':
              (dynamic?'上传已确认的时钟底图、组件、时间和温度采样，供 VPS 生成模拟图。后续动态模板沿用此选择。':
              '上传已确认的静态画面，后续静态模板沿用此选择。')+'持有 Muse 凭据的客户端可看图。不会上传草稿或触发刷屏。';
            if(confirm(d.id+' · '+reason))return action({action:'share_preview',id:d.id,address:d.address,enabled:on,dynamic_preview:dynamic});
          });
          b.disabled=s.busy||(on&&!remoteEnabled);
          buttons.append(b);
        };
        if(shared)toggle('关闭预览共享',false);
        if(!shared||d.snapshot_mismatch)toggle(dynamic?'共享动态模拟图':'共享静态预览',true);
      }
      if(d.field_ids?.length)card.append(el('p','模板字段 · '+d.field_ids.join('、')));
      if(d.field_status)card.append(el('p','字段 · '+d.field_status));
      if(clockRows.some(r=>r.id===d.id))buttons.append(button('时钟设置',()=>{selectClock(d.id);location.hash='clock'}));
      buttons.append(button('模板编辑',()=>openLines(d)));
      if(!d.layout_version)card.append(el('small',designReason(d)+'可编辑并保存本地模板。'));
      if(d.line_pending)card.append(el('p','排版已保存，等待核对标签卡片'));
      if(remoteEnabled||d.local_only&&!d.remote_managed)buttons.append(button('编辑',()=>{const f=by('form').elements;editingScreen={...d};by('cancel-edit').hidden=false;by('edit-info').textContent='编辑 '+d.id+' · 修改 ID 即可改名，保留模板和设置。';f.id.value=d.id;f.address.value=d.address;f.kind.value=d.kind;f.tag_clock.value=String(!!d.tag_clock);f.scope.value=d.local_only?(d.remote_managed?'linked':'local'):'remote';f.path.value=d.prefer_flash?'auto':'ram';f.scope.onchange();f.id.focus();f.id.select()}));
      if(d.tag_clock&&!d.clock_confirming){buttons.append(button('立即校时',()=>action({action:'clock_sync',id:d.id})));buttons.append(button('读取传感器',()=>action({action:'clock_inspect',id:d.id})));}
      buttons.append(button(d.enabled?'暂停':'启用',()=>action({action:'enable',id:d.id,enabled:!d.enabled})));
      buttons.append(button('重试',()=>action({action:'retry',id:d.id})));
      buttons.append(button('移出网关',()=>{if(confirm('从此网关移出 '+d.id+'？'))action({action:'remove',id:d.id})}));
      card.append(buttons);return card;
    });
    by('screens').replaceChildren(...(cards.length?cards:[el('p','尚未添加屏幕')]));
  }catch{by('message').textContent='暂时无法读取网关状态'}
}
const fieldEl=id=>by('field-'+id);
let fieldEdit=null,fieldBusy=false;
function editField(f=null,local=true,publish=false){
  fieldEdit=publish?null:f;
  fieldEl('scope').value=local?'local':'global';
  fieldEl('key').value=f?.field_id||'';
  fieldEl('max').value=f?.max_chars||24;
  fieldEl('purpose').value=f?.purpose||'';
  fieldEl('text').value=f?.value||'';
  fieldEl('key').disabled=fieldEl('scope').disabled=!!fieldEdit;
  fieldEl('max').disabled=fieldEl('purpose').disabled=!!fieldEdit&&!local;
  fieldEl('submit').textContent=publish?'创建全局副本':fieldEdit?'保存修改':'创建字段';
  fieldEl('key').maxLength=local?58:64;
  if(f)fieldEl('edit').scrollIntoView({block:'nearest'});
}
function renderDirectory(local){
  const root=fieldEl(local?'local':'global');
  const entries=local?Object.entries(myFields).map(([id,f])=>({...f,field_id:id.slice(6)})):globalFields;
  root.replaceChildren();
  if(!entries.length)root.append(el('p',local?'暂无本机字段':'暂无全局字段'));
  for(const f of entries){
    const row=el('div','');row.className='card';
    row.append(el('strong',f.field_id+' · '+f.purpose),el('p',f.value||'（空）'),
      el('small','上限 '+f.max_chars+' 字符'+(local?'':' · '+f.subscriptions+' 处订阅 · 最多 '+f.han_capacity+' 汉字')));
    const buttons=el('div','');buttons.className='buttons';
    if(local||f.writable)buttons.append(button(local?'编辑':'修改内容',()=>editField(f,local)));
    else buttons.append(el('small','只读'));
    if(!local)buttons.append(button('用途备注',()=>fieldTask(async()=>{
      const purpose=prompt('字段作用备注 · '+f.field_id,f.purpose)?.trim();
      if(!purpose||purpose===f.purpose)return;
      await directoryRequest({op:'purpose',field_id:f.field_id,capability:f.capability,purpose});
      await readGlobal();
    })));
    if(local){
      buttons.append(button('复制到全局',()=>editField(f,false,true)),button('删除',()=>fieldTask(async()=>{
        if(!confirm('删除本机字段 '+f.field_id+'？已使用它的模板会保留最后的文字。'))return;
        await localDirectory({action:'delete',id:'local.'+f.field_id});editField();
      })));
    }
    row.append(buttons);root.append(row);
  }
  if(editor&&!editor.pending){
    if(local)lineFields();
    else{
      for(const choice of line('rows').querySelectorAll('.source-detail select'))choice.updateChoices?.();
      drawLines();
    }
  }
}
async function localDirectory(body){
  const r=await fetch('/api/local-fields',body?{method:'POST',headers:{'Content-Type':'application/json','X-Eink-CSRF':token},body:JSON.stringify(body)}:{cache:'no-store'});
  const data=await r.json();if(!r.ok)throw Error(data.error);
  myFields=data;renderDirectory(true);
}
async function readLocal(){
  try{await localDirectory()}catch(err){fieldEl('result').textContent='本机字段读取失败 · '+err.message}
}
async function directoryRequest(config,kind='fields'){
  if(!remoteEnabled)throw Error('VPS 连接暂停，本机字段仍可用。');
  const id='f'+Date.now().toString(36)+Math.random().toString(36).slice(2);
  for(let attempt=0;;attempt++){
    if(!sending&&await action({action:kind,id,config}))break;
    const reason=by('message').textContent;
    if(config.op!=='list'||attempt>=10||(!sending&&reason!=='网关正在执行上一项操作'))
      throw Error(reason||'网关忙，请稍后再试');
    await new Promise(resolve=>setTimeout(resolve,1000));
  }
  for(let i=0;i<90;i++){
    await new Promise(resolve=>setTimeout(resolve,500));
    const r=await fetch('/api/field-result?id='+id,{cache:'no-store'});
    if(r.status===202)continue;
    const data=await r.json();
    if(data.conflicts)throw Error('字段已存在 · '+data.conflicts.join('、')+'，请刷新列表并选择已有字段，或更换 ID。');
    if(!r.ok||!data.ok)throw Error(data.error||'无法核对全局字段');
    return data;
  }
  throw Error('等待网关超时，请先重新读取核对');
}
function portableLayout(config){
  const cfg=clone(config);
  for(const p of fieldList(cfg.elements||cfg.rows,!!cfg.elements))p.text='';
  for(const b of cfg.elements||[]){
    if(b.shape==='cal')b.date='2000-01-01';
    if(b.shape==='bar'&&b.field)b.pct=0;
  }
  return cfg;
}
async function sharedRequest(e,params){
  if(!e||e.storing||e.pending||e.device.demo)return;
  e.storing=true;lineStatus();
  try{
    const r=await directoryRequest({...params,width:e.c.w},'shared_layout');
    return editor===e?r:null;
  }catch(err){if(editor===e)line('exchange-note').textContent=err.message}
  finally{e.storing=false;if(editor===e)lineStatus()}
}
line('publish').onclick=async()=>{
  const e=editor;if(!e?.valid||e.pending||e.storing)return;
  const id=prompt('共享模板 ID · 小写字母、数字、横杠、下划线。改 ID 可另存。',e.shared?.id||'')?.trim();
  if(!id)return;
  if(!/^[a-z0-9][a-z0-9_-]{0,63}$/.test(id))return alert('请检查 ID，首字符须为字母或数字。');
  const config=portableLayout(e.config);
  const fixed=(config.elements||config.rows).flatMap(r=>Array.isArray(r)?r:r?.parts||[]).filter(p=>!p.field&&p.text).map(p=>p.text);
  const base=id===e.shared?.id?e.shared.revision:0;
  if(!confirm('向已开启共享的网关发布 '+id+'？含字段 ID 和以下固定文字，请检查隐私。\n'+(fixed.join(' / ')||'无固定文字')))return;
  const r=await sharedRequest(e,{op:'publish',id,base,config});
  if(r){e.shared={id,revision:r.revision};line('exchange-note').textContent='已发布 '+id+' v'+r.revision+'，未写屏'}
};
async function browseShared(before){
  const e=editor,host=line('versions');
  const r=await sharedRequest(e,{op:'list',before});
  if(!r)return;
  host.replaceChildren();
  line('exchange-note').textContent=r.items.length?'选择版本作为草稿。保存和应用须手动操作。':'当前尺寸还没有共享版本。';
  for(const {id,revision,author,sha256} of r.items){
    host.append(button(id+' v'+revision+' · '+author,async()=>{
      if(editor!==e)return;
      const data=await sharedRequest(e,{op:'get',id,revision});
      if(!data)return;
      try{
        if(data.id!==id||data.revision!==revision||data.sha256!==sha256)throw Error('版本不符');
        const cfg=JSON.parse(data.source);
        await prepareEditor(cfg);
        if(editor!==e||e.storing||e.pending)return;
        if(chooseDraft(e,cfg,id)){
          e.shared={id,revision};e.clean=null;
          lineMessage('已打开共享草稿 '+id+' v'+revision+'，请检查字段引用后再保存或应用。');
        }
      }catch(err){line('exchange-note').textContent=err.message}
    }));
  }
  if(r.before)host.append(button('更早版本',()=>browseShared(r.before)));
}
line('browse').onclick=()=>browseShared();
async function readGlobal(){
  let offset=0,items=[];
  do{
    const page=await directoryRequest({op:'list',offset});
    items.push(...page.fields);offset=page.next;
  }while(offset!=null);
  globalFields=items;directoryLoaded=true;renderDirectory(false);
}
let readingChoices=null;
async function fetchChoices(e,force=false){
  if(e.device.demo||!remoteEnabled||!force&&directoryLoaded)return;
  try{
    if(!readingChoices)readingChoices=readGlobal().finally(()=>readingChoices=null);
    await readingChoices;
  }catch(err){if(e===editor)lineMessage(err.message,true)}
}
async function createDraftFields(e){
  if(e.device.demo)return;
  const entries=new Map();
  for(const p of fieldList(e.items,e.board)){
    if(!e.definitions.has(p))continue;
    if(!validKey(p.field)||localKey(p.field))throw Error('远程字段 ID 格式不正确');
    const purpose=e.definitions.get(p)||p.field;
    if(entries.has(p.field))throw Error('重复定义 '+p.field+'，请先建一次，再选择已有字段。');
    entries.set(p.field,{field_id:p.field,purpose,max_chars:p.max_chars,value:p.text});
  }
  if(!entries.size)return;
  const config={op:'create_many',fields:[...entries.values()]};
  if(new TextEncoder().encode(JSON.stringify(config)).length>5120)throw Error('本次新字段过多，请分批创建。');
  if(readingChoices)await readingChoices;
  if(e!==editor||!e.valid)throw Error('字段已变化，请重新检查后保存');
  lineMessage('正在核对并创建全局字段…');
  await directoryRequest(config);
  for(const [key,data] of entries){
    for(const p of e.definitions.keys())if(p.field===key)e.definitions.delete(p);
    globalFields.push({...data,writable:true});
  }
  directoryLoaded=false;
  for(const state of [...(e.past||[]),...(e.future||[])])
    fieldList(state.items,true).forEach((p,i)=>{if(entries.has(p.field)&&state.defs)state.defs[i]=undefined});
  if(e===editor)lineFields();
}
async function fieldTask(fn){
  if(fieldBusy)return;
  fieldBusy=true;fieldEl('edit').inert=fieldEl('read').disabled=true;
  fieldEl('result').textContent='正在处理…';
  try{await fn();fieldEl('result').textContent='字段列表已更新'}
  catch(err){fieldEl('result').textContent=err.message}
  finally{fieldBusy=false;fieldEl('edit').inert=fieldEl('read').disabled=false}
}
fieldEl('scope').onchange=()=>{fieldEl('key').maxLength=fieldEl('scope').value==='local'?58:64};
fieldEl('read').onclick=()=>fieldTask(readGlobal);
fieldEl('reset').onclick=()=>editField();
fieldEl('edit').onsubmit=ev=>{
  ev.preventDefault();
  fieldTask(async()=>{
    const key=fieldEl('key').value.trim(),value=fieldEl('text').value;
    const attrs={purpose:fieldEl('purpose').value.trim(),max_chars:Number(fieldEl('max').value),value};
    if(!attrs.purpose||[...value].length>attrs.max_chars)throw Error('请填用途并检查内容长度');
    if(fieldEl('scope').value==='local')await localDirectory({id:'local.'+key,action:fieldEdit?'update':'create',...attrs});
    else{
      if(fieldEdit&&!confirm('更新全局字段 '+key+'，所有订阅屏幕都将收到修改。继续吗？'))return;
      await directoryRequest(fieldEdit?{op:'update',field_id:key,value,capability:fieldEdit.capability}:{op:'create',field_id:key,...attrs});
      await readGlobal();
    }
    editField();
  });
};
// Browser-side image pipeline. Only two packed ink planes leave this page.
const galleryUI=(()=>{
  const g=k=>by('pic-'+k),paper=g('paper'),ctx=paper.getContext('2d',{willReadFrequently:true});
  const W=400,H=300,N=15000,rgb=[[255,255,255],[0,0,0],[195,15,30]];
  const bayer=[0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5];
  let loaded=false,selected=null,photo=null,frame=null,task=null,locked=false,preview=false;
  let dx=0,dy=0,angle=0,drag=null,loadId=0,drawId=0,readId=0;
  function say(msg,bad=false){g('msg').textContent=msg;g('msg').style.color=bad?'#a53323':''}
  function convert(data,mode,dither,light,contrast,sensitivity){
    const raw=new Uint8Array(2*N).fill(255),err=new Float32Array((W+2)*6);
    const mono=mode==='bw',fs=dither==='fs',ordered=dither==='bayer';
    const palette=mono?[[255,255,255],[0,0,0]]:[[255,255,255],[0,0,0],[205,20,34]];
    for(let y=0;y<H;y++){
      const dir=(y&1)?-1:1,base=(y&1)*(W+2)*3,next=(1-(y&1))*(W+2)*3;
      err.fill(0,next,next+(W+2)*3);
      for(let j=0;j<W;j++){
        const x=dir>0?j:W-1-j,i=y*W+x,k=i*4,p=base+3*(x+1),q=next+3*(x+1);
        const bias=ordered?(bayer[(y&3)*4+(x&3)]-7.5)*13:0;
        let r=(data[k]-128)*contrast+128+light,green=(data[k+1]-128)*contrast+128+light,b=(data[k+2]-128)*contrast+128+light;
        const redOK=!mono&&r-Math.max(green,b)>100-sensitivity*.98&&r>50;
        if(mono||!redOK)r=green=b=.299*r+.587*green+.114*b;
        r=clamp(r+err[p]+bias,0,255);green=clamp(green+err[p+1]+bias,0,255);b=clamp(b+err[p+2]+bias,0,255);
        const mid=.299*r+.587*green+.114*b;
        let color=mid>=128?0:1;
        if(redOK){
          const v=color?0:255;
          if((r-205)**2+(green-20)**2+(b-34)**2<(r-v)**2+(green-v)**2+(b-v)**2)color=2;
        }
        if(color)raw[(color-1)*N+(i>>3)]&=~(128>>(i&7));
        if(fs)for(let c=0;c<3;c++){
          const e=((c===0?r:c===1?green:b)-palette[color][c])/16;
          err[p+dir*3+c]+=7*e;err[q-dir*3+c]+=3*e;err[q+c]+=5*e;err[q+dir*3+c]+=e;
        }
      }
    }
    return raw;
  }
  function show(c,raw){
    const context=c.getContext('2d'),im=context.createImageData(W,H);
    for(let i=0;i<W*H;i++){
      const mask=128>>(i&7),j=i>>3,u=!(raw[N+j]&mask)?2:!(raw[j]&mask)?1:0;
      im.data[4*i]=rgb[u][0];im.data[4*i+1]=rgb[u][1];im.data[4*i+2]=rgb[u][2];im.data[4*i+3]=255;
    }
    context.putImageData(im,0,0);
  }
  function draw(){
    for(const key of ['zoom','light','contrast','red'])by('val-'+key).value=g(key).value+(key==='light'?'':'%');
    if(!photo)return;
    ctx.save();ctx.fillStyle='white';ctx.fillRect(0,0,W,H);
    const w=angle%180?photo.height:photo.width,h=angle%180?photo.width:photo.height;
    const scale=(g('fit').value==='cover'?Math.max:Math.min)(W/w,H/h)*g('zoom').valueAsNumber/100;
    const mx=Math.abs(w*scale-W)/2,my=Math.abs(h*scale-H)/2;
    dx=clamp(dx,-mx,mx);dy=clamp(dy,-my,my);
    ctx.translate(W/2+dx,H/2+dy);ctx.rotate(angle*Math.PI/180);
    ctx.imageSmoothingQuality='high';
    ctx.drawImage(photo,-photo.width*scale/2,-photo.height*scale/2,photo.width*scale,photo.height*scale);
    ctx.restore();
    frame=convert(ctx.getImageData(0,0,W,H).data,g('mode').value,g('dither').value,
      +g('light').value,g('contrast').value/100,+g('red').value);
    if(!preview)show(paper,frame);
    g('info').textContent=photo.width+' × '+photo.height+' → 400 × 300 · 拖动画面调整位置 · '+(preview?'原图':'点阵预览');
    g('view').textContent=preview?'查看点阵':'查看原图';
  }
  function schedule(){cancelAnimationFrame(drawId);drawId=requestAnimationFrame(draw)}
  const target=()=>lineDevices.find(x=>x.id===g('target').value&&x.kind==='xl3'&&x.enabled&&x.local_only);
  function controls(){
    const d=target(),cap=d?.gallery_checked?d.gallery_capacity:0,mask=d?.gallery_mask||0;
    const playing=!!d?.gallery_minutes,busy=locked||!!task||!d||d.status==='refreshing';
    g('pick').hidden=!!(photo||frame);
    for(const k of ['fit','turn','reset','view','zoom','light','contrast','red','mode','dither'])
      g(k).disabled=locked||!photo||(k==='red'&&g('mode').value==='bw');
    g('browse').disabled=locked;
    g('download').disabled=!frame;
    g('target').disabled=locked||!!task;
    g('apply').disabled=busy||!frame||playing;
    g('detect').disabled=busy;
    g('player').hidden=g('send').hidden=!cap;
    const grid=g('grid'),sig=JSON.stringify([d?.address,cap,mask]);
    if(grid.dataset.sig!==sig){
      grid.dataset.sig=sig;grid.replaceChildren();selected=null;
      for(let i=0;i<cap;i++){
        const used=!!(mask&(1<<i));
        if(selected===null&&!used)selected=i;
        grid.append(button((i+1)+' · '+(used?'已存图片':'空位'),()=>{selected=i;controls()}));
      }
      if(selected===null&&cap)selected=0;
    }
    Array.from(grid.children).forEach((b,i)=>{
      b.disabled=busy;b.classList.toggle('primary',i===selected);b.setAttribute('aria-pressed',String(i===selected));
    });
    const used=Array.from(grid.children).filter((_,i)=>mask&(1<<i)).length;
    const exists=selected!==null&&!!(mask&(1<<selected));
    g('send').disabled=busy||!frame||playing||selected===null;
    g('send').textContent=cap?(exists?'替换':'写入')+'屏内图片 '+(selected+1):'写入屏幕相册';
    g('remove').disabled=busy||!exists||playing;
    g('remove').textContent=exists?'删除屏内图片 '+(selected+1):'删除选中图片';
    g('play').disabled=busy||used<2||playing;
    g('stop').disabled=busy||!playing;
    g('count').textContent='屏内已存 '+used+' / '+cap+' 张';
    g('slots').textContent=playing?'每 '+d.gallery_minutes+' 分钟轮播':used<2?'至少两张可轮播':'未轮播';
    g('device').textContent=!d?'请先在屏幕页添加本地管理的 4.2 寸屏。':
      (cap?'相册属于 '+d.id+'，断开网关也可轮播。':d.gallery_checked?'当前固件只支持直接显示单图。':'请读取所选屏幕的相册能力，或直接显示单图。')+
      (d.snapshot_shared?' 此屏已开启远程预览，直接显示的单图会同步至 VPS。':'');
  }
  function reset(){dx=dy=angle=0;g('zoom').value=100;preview=false;draw()}
  async function open(file){
    if(!file||locked)return;
    const id=++loadId;
    try{
      if(!['image/jpeg','image/png','image/webp','image/bmp'].includes(file.type))throw Error('请选择 JPG、PNG、WebP 或 BMP 图片');
      const url=URL.createObjectURL(file),img=new Image();
      try{img.src=url;await img.decode()}finally{URL.revokeObjectURL(url)}
      if(id!==loadId)return;
      photo=img;g('name').value=Array.from(file.name.replace(/\.[^.]+$/,'')).slice(0,20).join('');
      g('title').textContent='裁切与转换';reset();controls();say('原图只在此浏览器中处理。');
    }catch(e){say(e.message||'无法读取图片',true)}
  }
  g('pick').onclick=g('browse').onclick=()=>g('file').click();
  g('file').onchange=e=>{open(e.target.files[0]);e.target.value=''};
  g('drop').ondragover=e=>e.preventDefault();
  g('drop').ondrop=e=>{e.preventDefault();open(e.dataTransfer.files[0])};
  g('turn').onclick=()=>{angle=(angle+90)%360;dx=dy=0;draw()};
  g('reset').onclick=reset;
  g('view').onclick=()=>{preview=!preview;draw()};
  for(const k of ['zoom','light','contrast','red','mode','dither','fit'])g(k).oninput=()=>{preview=false;controls();schedule()};
  paper.onpointerdown=e=>{if(photo&&!locked){paper.setPointerCapture(e.pointerId);drag=[e.clientX,e.clientY,dx,dy]}};
  paper.onpointermove=e=>{if(!drag)return;dx=drag[2]+(e.clientX-drag[0])*W/paper.clientWidth;dy=drag[3]+(e.clientY-drag[1])*H/paper.clientHeight;schedule()};
  paper.onpointerup=paper.onpointercancel=paper.onlostpointercapture=()=>{drag=null};
  paper.onkeydown=e=>{if(!photo||!e.key.startsWith('Arrow'))return;e.preventDefault();dx+=(e.key==='ArrowRight')-(e.key==='ArrowLeft');dy+=(e.key==='ArrowDown')-(e.key==='ArrowUp');schedule()};
  g('download').onclick=()=>{if(photo)draw();if(!frame)return;const c=document.createElement('canvas');c.width=W;c.height=H;show(c,frame);
    const a=document.createElement('a');a.href=c.toDataURL();a.download=(g('name').value||'eink')+'.png';a.click()};

  async function api(path='',body){
    const opts={cache:'no-store'};
    if(body){
      opts.method='POST';opts.headers={'X-Eink-CSRF':token};
      if(body instanceof FormData)opts.body=body;
      else{opts.headers['Content-Type']='application/json';opts.body=JSON.stringify(body)}
    }
    const r=await fetch('/api/pictures'+path,opts);
    if(!r.ok)throw Error((await r.json()).error||'图片传输失败');
    return r;
  }
  async function run(fn){
    if(locked)return;
    locked=true;controls();
    try{await fn()}catch(e){say(e.message,true)}
    finally{locked=false;controls()}
  }
  async function list(){
    const res=await (await api()).json();
    loaded=true;
    g('old').replaceChildren();
    for(const item of res.items.filter(i=>!i.error)){
      g('old').append(button(item.name,()=>run(async()=>{
        const bytes=new Uint8Array(await (await api('?slot='+item.slot)).arrayBuffer());
        if(bytes.length!==30000||bottomCrc(bytes)!==item.crc)throw Error('旧图片校验失败');
        loadId++;photo=null;preview=false;frame=bytes;show(paper,frame);
        g('name').value=g('title').textContent=item.name;
        g('info').textContent='400 × 300 · 已导入点阵';
      })));
    }
    g('import').hidden=!g('old').childElementCount;
  }
  g('target').onchange=()=>{say('');controls()};
  async function send(op){
    const d=target(),slot=selected,mask=d?.gallery_mask||0;
    if(!d||task||sending||locked)return;
    const upload=op==='show'||op==='push';
    if(upload&&!frame)return;
    const minutes=g('min').valueAsNumber;
    if(op==='play'&&(!Number.isInteger(minutes)||minutes<1||minutes>1440))return say('切换间隔为 1 至 1440 分钟',true);
    const msg={delete:'删除屏内图片 '+(slot+1)+'。',show:'直接显示将替换当前模板并停止其字段更新。'+(d.snapshot_shared?'此屏已开启 VPS 预览共享。':''),
      push:(mask&(1<<slot)?'覆盖':'写入')+'屏内图片 '+(slot+1)+'，不改变当前画面。',play:'开始屏幕离线轮播，暂停当前模板更新及远程快照。',stop:'停止轮播并保留最后一张画面。'}[op];
    if(msg&&!confirm(d.id+' · '+msg+'继续吗？'))return;
    await run(async()=>{
      let crc=0;
      if(upload){
        if(photo)draw();
        const form=new FormData();
        crc=bottomCrc(frame);
        form.append('frame',new Blob([frame],{type:'application/octet-stream'}),'frame.bin');
        say('正在传输点阵…');await api('/upload',form);
      }
      task={id:d.id};
      if(!await action({action:op==='show'?'picture':'gallery',id:d.id,address:d.address,line_version:d.layout_version,line_crc:crc,
        config:{op,slot:slot??0,mask,minutes:op==='play'?minutes:0}},task)){
        task=null;throw Error(by('message').textContent||'提交失败，请稍后重试');
      }
      say('等待网关执行，请勿重复提交…');
    });
  }
  for(const [key,op] of Object.entries({apply:'show',detect:'info',send:'push',play:'play',stop:'stop',remove:'delete'}))
    g(key).onclick=()=>send(op);
  function update(s){
    const opts=lineDevices.filter(x=>x.kind==='xl3'&&x.enabled&&x.local_only&&x.layout_version);
    const signature=JSON.stringify(opts.map(x=>x.id)),sel=g('target');
    if(sel.dataset.items!==signature){
      const old=sel.value;sel.dataset.items=signature;
      sel.replaceChildren(...opts.map(x=>new Option(x.id,x.id)));
      if(opts.some(x=>x.id===old))sel.value=old;
    }
    if(task?.operation!=null&&s){
      if(task.operation===s.operation_id){say(s.operation);if(!s.busy)task=null}
      else if(!sending){task=null;say('操作状态已变化，请重新核对屏幕')}
    }
    controls();
    if(location.hash==='#pictures'&&token&&!loaded&&!locked)run(()=>list());
  }
  draw();controls();
  return {update,convert};
})();

const pageGroups={
  pictures:['pictures'],
  devices:['screens','nearby','form'],templates:['template-home','lines'],fields:['fields-page'],
  weather:['weather'],clock:['clock-section','clock-empty','clock-pending'],'system-page':['diagnostics','remote','remote-settings','ota','led-tests']
};
function showPage(){
  const hash=location.hash.slice(1),page=Object.hasOwn(pageGroups,hash)?hash:'devices';
  for(const [name,ids] of Object.entries(pageGroups))
    for(const id of ids)by(id).closest('section,details#diagnostics').classList.toggle('off-page',name!==page);
  for(const a of by('pages').children){
    if(a.hash==='#'+page)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');
  }
  if(page==='templates'&&!editor&&by('lines').hidden&&token)openTarget();
  if(page==='fields'&&token)readLocal();
  if(page==='pictures')galleryUI.update();
  window.scrollTo(0,0);
}
window.addEventListener('hashchange',showPage);
function updateTargets(){
  const target=by('template-target'),was=target.value;
  const choices=lineDevices.map(d=>{
    const c=designSize(d);
    return [d.id+' · '+(c?c.w+' × '+c.h:'请选择尺寸')+(d.layout_version?'':' · 仅设计'),'d:'+d.id];
  });
  for(const c of Object.values(geometries))choices.push(['仅设计 · '+c.w+' × '+c.h,'w:'+c.w]);
  const signature=JSON.stringify(choices);
  if(target.dataset.options===signature)return;
  target.dataset.options=signature;target.replaceChildren(...choices.map(([label,id])=>new Option(label,id)));
  if(choices.some(([,id])=>id===was))target.value=was;
  if(location.hash==='#templates'&&!editor&&by('lines').hidden)openTarget();
  if(location.hash==='#fields'&&!was)readLocal();
}
async function openTarget(){
  if(editor?.pending||editor?.storing)return;
  const value=by('template-target').value;
  if(value.startsWith('d:')){
    const d=lineDevices.find(v=>v.id===value.slice(2));
    if(d)return openLines(d);
    return;
  }
  const c=geometries[value.slice(2)];if(!c||unsaved()&&!confirm('切换画布会放弃未保存的草稿，继续吗？'))return;
  return openDesign(null,c);
}
function designSize(d){
  if(d.kind==='xl3')return geometries[400];
  if(d.kind==='m3'&&d.tag_clock===false)return geometries[212];
  return [212,250].map(w=>geometries[w]).find(c=>
    (d.panel_width===c.w&&d.panel_height===c.h)||(d.clock_width===c.w&&d.clock_height===c.h));
}
function designReason(d){
  return d.enabled===false?'屏幕已暂停。':d.canvas_external?'画布尚未匹配。':
    d.status==='clock_failed'?'最近一次通信失败。':d.tag_clock===false&&d.kind==='m3'?'当前为整图模式。':'当前画面尚未核对。';
}
async function openDesign(d,c,reason=''){
  const request=++lineRequest;
  editor=null;by('lines').hidden=false;line('body').hidden=true;
  if(d){by('template-target').value='d:'+d.id;location.hash='templates'}
  line('title').textContent=(d?d.id+' · ':'')+'本地模板库';
  const box=line('draft');box.hidden=!!c;box.replaceChildren();
  if(!c){
    line('hint').textContent=reason+'分辨率未知，请选择设计尺寸。';
    for(const w of [212,250])box.append(button(w+' × '+geometries[w].h,()=>openDesign(d,geometries[w],reason)));
    return;
  }
  line('hint').textContent='正在读取字库…';
  try{
    await prepareEditor({width:c.w});if(request!==lineRequest)return;
    const source={width:c.w,rows:[0,1,2,null,null]};
    if(c.w!==400)source.base=btoa(String.fromCharCode(...new Uint8Array(c.n)));
    const device=d?{id:d.id,design:true,target:true,reason:reason+'未载入实屏。可保存到网关模板库，核对后再读取并应用。'}:{id:'设计',design:true};
    if(d?.canvas_restore_available&&d.canvas_match_version&&c.w===d.clock_width){
      Object.assign(device,{address:d.address,canvas_tag_crc:d.canvas_tag_crc,rescue:true,
        reason:'旧画布没有匹配副本。请选择模板后强制应用，或按原 ID 找回。'});
      source.version=d.canvas_match_version;
      try{
        const r=await fetch('/api/layout?id='+encodeURIComponent(d.id),{cache:'no-store'});
        const base=await r.json();
        if(r.ok&&base.version===source.version&&base.width===c.w&&base.base){
          source.base=base.base;source.weather=base.weather;
        }else device.noBase=true;
      }catch{device.noBase=true}
      if(request!==lineRequest)return;
    }
    showLayout(device,source);line('library').open=true;
    const copies=line('copies');copies.replaceChildren();copies.hidden=true;
    if(d?.draft_key)loadCopies(editor,d);
  }catch(err){if(request===lineRequest){editor=null;line('body').hidden=true;line('hint').textContent=err.message}}
}
async function loadCopies(e,d){
  const box=line('copies');
  for(const staged of [0,1]){
    try{
      const r=await fetch('/api/canvas-draft?id='+encodeURIComponent(d.id)+'&staged='+staged,{cache:'no-store'});
      if(editor!==e)return;
      if(r.status===404)continue;
      if(!r.ok)throw Error('副本读取失败');
      const data=await r.json(),cfg=data.config;
      if(editor!==e||cfg.width!==e.c.w||cfg.height!==e.c.h)continue;
      const name=staged?'暂存画布':'上次保存的画布';
      box.hidden=false;
      box.append(button('编辑'+name,async()=>{
        try{
          await prepareEditor(cfg);
          if(editor!==e||e.pending||e.storing||unsaved()&&!confirm('替换未保存的草稿？'))return;
          importLayout(clone(cfg));e.definitions.clear();e.name='';editDraft();
          lineMessage('已读取'+name+'，未写屏。'+(e.visibleCrc===d.canvas_tag_crc?'像素摘要相同，字段绑定需另行核对。':'仅作草稿，可另存为模板。'));
        }catch(err){if(editor===e)lineMessage(err.message,true)}
      }));
    }catch(err){if(editor===e){box.hidden=false;box.append(el('small','读取网关画布副本失败，请重新打开。'))}}
  }
}
by('template-open').onclick=openTarget;
by('template-target').onchange=async()=>{
  await openTarget();
  if(editor)by('template-target').value=editor.device.design&&!editor.device.target?'w:'+editor.c.w:'d:'+editor.id;
};
showPage();
by('sync').onclick=()=>action({action:'sync'});
by('vps-toggle').onclick=()=>action({action:'vps',enabled:!remoteEnabled});
by('form').elements.scope.onchange=()=>{
  const f=by('form').elements;
  if(f.kind.value==='xl3')f.tag_clock.value='false';else if(f.scope.value!=='remote')f.tag_clock.value='true';
  f.tag_clock.parentElement.hidden=f.kind.value==='xl3';f.path.parentElement.hidden=f.kind.value!=='xl3';
};
by('form').elements.kind.onchange=()=>{const f=by('form').elements;f.tag_clock.value=String(f.kind.value==='m3');f.scope.onchange()};by('form').elements.scope.onchange();
by('scan').onclick=()=>action({action:'scan'});
by('measure').onclick=by('scan').onclick;
by('clock-settings').onsubmit=e=>{e.preventDefault();const f=new FormData(e.target),policy={};
  ['autonomous_enabled','night_enabled','temp_guard'].forEach(k=>policy[k]=f.get(k)==='true');
  ['interval_minutes','full_interval_minutes','max_partials','night_start_hour','night_end_hour','night_interval_minutes','min_temp','max_temp'].forEach(k=>policy[k]=Number(f.get(k)));

  if(policy.min_temp>=policy.max_temp){by('message').textContent='最低温度须低于最高温度';return}
  const d=clockRows.find(r=>r.id===f.get('display_id'));
  if(!d||!clockWritable(d))return;
  action({action:'clock_settings',id:d.id,line_version:d.layout_version,config:{sync_interval_seconds:Number(f.get('sync_interval_seconds')),telemetry_interval_seconds:Number(f.get('telemetry_interval_seconds')),policy}});
};
['红色常亮','红色慢闪','紫色慢闪','琥珀色双闪'].forEach((label,i)=>
  by('led-tests').append(button(label,()=>action({action:'led_test',poll_seconds:i}))));
by('ota').onsubmit=async e=>{
  e.preventDefault();if(!token||!confirm('上传后网关会重启，是否继续？'))return;
  try {
    const r=await fetch('/api/ota',{method:'POST',headers:{'X-Eink-CSRF':token},body:new FormData(e.target)});
    const j=await r.json();by('message').textContent=r.ok?'固件已上传，网关正在重启':j.error;
  }catch{by('message').textContent='上传连接中断'};
};
by('settings').onsubmit=e=>{e.preventDefault();const f=new FormData(e.target);
  action({action:'settings',enabled:f.get('night')==='hourly',poll_seconds:Number(f.get('seconds')),prefer_flash:f.get('led')==='on'});
};
let editingScreen=null,screenReceipt=null;
function resetScreen(){
  editingScreen=screenReceipt=null;
  by('form').reset();by('form').elements.scope.onchange();
  by('cancel-edit').hidden=true;by('edit-info').textContent='';
}
by('cancel-edit').onclick=resetScreen;
by('form').onsubmit=async e=>{e.preventDefault();const f=new FormData(e.target);
  const old=editingScreen,renaming=old&&old.id!==f.get('id');
  const warn=text=>by('edit-info').textContent=text;
  if(renaming){
    if(lineDevices.some(d=>d.id===f.get('id')))return warn('新屏幕 ID 已被使用，请换一个');
    if(old.address!==f.get('address').toUpperCase()||old.kind!==f.get('kind')||
      !!old.tag_clock!==(f.get('tag_clock')==='true')||!!old.local_only!==(f.get('scope')!=='remote')||
      !!old.remote_managed!==(f.get('scope')!=='local')||(old.kind==='xl3'&&!!old.prefer_flash!==(f.get('path')==='auto')))
        return warn('改名时保留原地址和设备设置，其他修改请分开保存。');
    if(!confirm('将 '+old.id+' 改为 '+f.get('id')+'？外部 API 以后请使用新 ID。'))return;
  }
  if(!old&&lineDevices.some(d=>d.id===f.get('id')))return warn('该 ID 已存在，请从对应的屏幕卡片进入编辑。');
  const previous=lineDevices.find(t=>t.id===f.get('id'));
  if(f.get('kind')==='xl3'&&previous&&!!previous.local_only!==(f.get('scope')!=='remote')&&
    !confirm(f.get('scope')!=='remote'?'切换到本地将暂停这块屏的 VPS 内容，现有画面保留至你应用模板。':'恢复 VPS 后将按服务器模板重新下发整幅画面。'))return;
  const receipt={};
  const sent=await action({action:'save',previous_id:old?.id,id:f.get('id'),address:f.get('address'),kind:f.get('kind'),tag_clock:f.get('tag_clock')==='true',local_only:!remoteEnabled||f.get('scope')!=='remote',remote_managed:remoteEnabled&&f.get('scope')!=='local',prefer_flash:f.get('path')==='auto'},receipt);
  if(sent){screenReceipt=receipt;warn('已提交，正在保存…')}
  else warn(by('message').textContent||'提交失败，请稍后重试');
};
refresh();setInterval(refresh,3500);setInterval(()=>{if(editor?.pending&&shownSeq===refreshSeq)refresh()},1000);
</script></body></html>
)eink";

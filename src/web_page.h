// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <pgmspace.h>

// The web config, one self-contained page.
static const char kWebPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Philo dashboard</title>
<style>
:root{--bg1:#cfe5f6;--bg2:#d8f0e3;--card:rgba(255,255,255,.78);--text:#1f2d3d;--dim:#55687c;
--line:#c9d9e5;--accent:#3d74ad;--accent2:#2f8a63;--bad:#b85a63;--field:#fff;
--full:#f3c7cb;--half:#f6e2b8;--quarter:#c4e7d3;--eighth:#c7ddf3}
@media (prefers-color-scheme:dark){:root{--bg1:#0e1a2b;--bg2:#13302b;--card:rgba(16,28,40,.82);
--text:#e3edf5;--dim:#9db2c4;--line:#2a3d50;--accent:#9cc7ee;--accent2:#a6dcc0;--bad:#f0a9b0;--field:#16263a;
--full:#5c3a40;--half:#5a4a2c;--quarter:#28493a;--eighth:#294259}}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;font:16px/1.45 system-ui,-apple-system,"Segoe UI",sans-serif;color:var(--text);
background:linear-gradient(160deg,var(--bg1),var(--bg2)) fixed}
main{max-width:980px;margin:0 auto;padding:20px 16px 60px}
h1{font-weight:600;margin:8px 0 18px}h2{font-size:1.15rem;margin:0 0 12px}
.card{background:var(--card);border-radius:18px;padding:18px;margin:0 0 16px;backdrop-filter:blur(8px)}
.row{display:flex;gap:10px;align-items:center;flex-wrap:wrap}
.muted{color:var(--dim)}.err{color:var(--bad)}.ok{color:var(--accent2)}
button{font:inherit;border:0;border-radius:10px;padding:9px 16px;cursor:pointer;background:var(--line);color:var(--text)}
button.primary{background:var(--accent);color:var(--field)}button.danger{color:var(--bad)}
button.small{padding:5px 10px}button:disabled{opacity:.5;cursor:default}
input,select{font:inherit;color:var(--text);background:var(--field);border:1px solid var(--line);border-radius:10px;padding:8px 10px}
input[type=range]{padding:0}
label{display:block;margin:0 0 12px}label>span{display:block;color:var(--dim);font-size:.9rem;margin-bottom:4px}
nav{display:flex;gap:6px;margin-bottom:16px;flex-wrap:wrap}
nav button{background:transparent}nav button.on{background:var(--card)}
.code{font-size:2rem;letter-spacing:.4em;width:8.5em;text-align:center}
 .pg{flex:1 1 340px;min-width:0}.pg.p{flex:0 0 200px}
.pages{display:flex;gap:18px;flex-wrap:wrap;align-items:flex-start}
.scr{display:grid;gap:4px;padding:4px;border-radius:10px;background:var(--line);margin-top:6px}
.scr>*{min-width:0;min-height:0}
.scr.l{grid-template-columns:repeat(4,1fr);grid-template-rows:repeat(2,1fr);aspect-ratio:16/9}
.scr.p{grid-template-columns:repeat(2,1fr);grid-template-rows:repeat(4,1fr);aspect-ratio:9/16}
.bgs{display:flex;gap:10px;align-items:flex-end;flex-wrap:wrap;margin:6px 0 12px}
.bgv{position:relative;overflow:hidden;border-radius:10px;background:#dcecf3;border:1px solid var(--line)}
.bgv.l{width:256px;aspect-ratio:16/9}.bgv.p{width:81px;aspect-ratio:9/16}
.bgv img{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}
.bgv span{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;text-align:center;font-size:13px;color:#52657a;padding:6px}
.slot{border-radius:6px;background:var(--field);opacity:.5}
.tile{position:relative;border-radius:7px;padding:5px 7px;font-size:.8rem;line-height:1.25;overflow:hidden;cursor:grab;
user-select:none;-webkit-user-select:none;touch-action:none;color:var(--text);display:flex;flex-direction:column}
.tile .sz{color:var(--dim);font-size:.7rem}
.tile .x{position:absolute;top:2px;right:2px;padding:0 6px;border-radius:6px;font-size:.75rem;background:transparent;color:var(--dim)}
.loose{display:flex;gap:6px;flex-wrap:wrap;align-items:center;margin-top:6px}.loose .tile{padding-right:24px}
.hint{border-radius:6px;pointer-events:none;outline:3px dashed var(--accent2);outline-offset:-3px;background:rgba(47,138,99,.18);z-index:2}
.hint.bad{outline-color:var(--bad);background:rgba(184,90,99,.18)}
.ghost{position:fixed;z-index:50;pointer-events:none;padding:8px 12px;box-shadow:0 6px 18px rgba(0,0,0,.2);opacity:.92}
.chip{display:inline-block;padding:4px 10px;border-radius:8px;background:var(--quarter);cursor:grab;touch-action:none;user-select:none;-webkit-user-select:none}
.chip.off{background:var(--line);cursor:default}
.seg button{border-radius:0}.seg button:first-child{border-radius:10px 0 0 10px}.seg button:last-child{border-radius:0 10px 10px 0}
.seg button.on{background:var(--accent);color:var(--field)}
dialog{border:0;border-radius:18px;padding:18px;background:var(--field);color:var(--text);width:min(520px,94vw)}
dialog.wide{width:min(900px,96vw)}dialog::backdrop{background:rgba(20,30,40,.4)}
dialog .opts{border:0;padding:0}
textarea{font:inherit;color:var(--text);background:var(--field);border:1px solid var(--line);border-radius:10px;padding:8px 10px;min-height:90px}
.previews{display:flex;gap:22px;flex-wrap:wrap;align-items:flex-start}
.screens{display:flex;gap:10px;flex-wrap:wrap}
.grid{display:grid;gap:3px;padding:3px;border-radius:8px;background:var(--line)}
.grid.l{grid-template-columns:repeat(4,40px);grid-template-rows:repeat(2,45px)}
.grid.p{grid-template-columns:repeat(2,45px);grid-template-rows:repeat(4,40px)}
.cell{border-radius:5px;font-size:.66rem;padding:3px;overflow:hidden;color:var(--text)}
.full{background:var(--full)}.half{background:var(--half)}.quarter{background:var(--quarter)}.eighth{background:var(--eighth)}
.list>div{display:flex;justify-content:space-between;gap:8px;align-items:center;padding:6px 0;border-bottom:1px solid var(--line)}
.hidden{display:none}
.help{font-size:.92rem}.help ol{margin:6px 0;padding-left:22px}
#calDlg .code{width:auto;margin:10px 0;font-weight:600}
#luaSrc{width:100%;min-height:360px;font:.9rem/1.4 ui-monospace,Menlo,Consolas,monospace;tab-size:2;white-space:pre}
</style></head><body><main>
<h1>Philo dashboard</h1>

<section id="pair" class="card hidden">
 <h2>Connect to this dashboard</h2>
 <p class="muted">The dashboard will show a 4-digit code. Type it here, or tap <b>Allow</b> on the dashboard.</p>
 <div class="row"><button class="primary" id="pairStart">Request access</button></div>
 <div id="pairWait" class="hidden">
  <p>Waiting for you to allow it on the dashboard, or enter the code:</p>
  <div class="row"><input id="code" class="code" inputmode="numeric" maxlength="4" autocomplete="one-time-code">
  <button class="primary" id="codeGo">Connect</button></div>
 </div>
 <p id="pairMsg"></p>
</section>

<div id="app" class="hidden">
<nav><button data-tab="layout" class="on">Layout</button><button data-tab="settings">Settings</button>
<button data-tab="wifi">Wi-Fi</button><button data-tab="backup">Backup</button><button data-tab="device">Device</button></nav>

<section data-panel="layout">
 <div class="card"><div class="row" style="justify-content:space-between">
  <h2 style="margin:0">Layout</h2>
  <div class="row"><span id="dirty" class="muted"></span>
  <span class="seg"><button id="orL">Landscape</button><button id="orP">Portrait</button></span>
  <button class="primary" id="saveLayout">Save layout</button></div></div>
  <p class="muted">Drag widgets from the list below onto a page. Drag them to move them, or off the page to take them off.
  Tap one for its size and options.</p>
  <div id="editor" class="pages"></div></div>
 <div class="card"><div class="row" style="justify-content:space-between"><h2 style="margin:0">Widgets</h2>
  <button id="luaNew">New Lua widget</button></div>
  <p class="muted">Drag a name onto a page, or tap Add. Lua widgets can be edited here; backups don't include them, so keep a copy.</p>
  <div id="types" class="list"></div><p id="typesMsg"></p></div>
 <div class="card"><div class="row" style="justify-content:space-between"><h2 style="margin:0">Calendar accounts</h2>
  <button id="calAdd">Add account</button></div>
  <p class="muted">For the Calendar widget: iCloud, Fastmail, Yahoo, Nextcloud and other CalDAV servers, Google and Microsoft.
  A public or secret iCal link needs no account. Accounts stay on the dashboard and aren't in backups.</p>
  <div id="calAccts" class="list"></div><p id="calMsg"></p></div>
 <div class="card"><div class="row" style="justify-content:space-between"><h2 style="margin:0">moshi-hook hosts</h2>
  <button id="moshiAdd">Add host</button></div>
  <p class="muted">For the moshi-hook widget: the computers running moshi-hook. Philo signs in over SSH with its own key.
  Add this line to <code>~/.ssh/authorized_keys</code> on each host (it only allows the moshi-hook gateway, no shell):</p>
  <div class="row" style="flex-wrap:nowrap"><input id="moshiKey" readonly style="flex:1;font-family:monospace">
  <button class="small" id="moshiCopy">Copy</button></div>
  <div id="moshiHosts" class="list"></div><p id="moshiMsg"></p></div>
</section>
<dialog id="calDlg"><h2 id="calTitle"></h2><div id="calBody"></div><div class="row" id="calBtns" style="justify-content:flex-end"></div></dialog>

<dialog id="moshiDlg"><h2 id="moshiTitle"></h2><div id="moshiBody"></div><div class="row" id="moshiBtns" style="justify-content:flex-end"></div></dialog>
<dialog id="optDlg"><h2 id="optTitle"></h2><div id="optBody"></div><div class="row" id="optBtns" style="justify-content:flex-end"></div></dialog>
<dialog id="codeDlg" class="wide"><h2 id="codeTitle"></h2>
 <textarea id="luaSrc" spellcheck="false" autocapitalize="off"></textarea>
 <div class="row"><button class="primary" id="luaSave">Save widget</button><button id="luaTpl">Start from template</button>
 <button id="codeClose">Close</button><span id="luaMsg"></span></div></dialog>

<section data-panel="settings" class="hidden"><div class="card">
 <label><span>Look</span><select id="theme"><option value="auto">Auto (night 8pm to 7am)</option>
  <option value="day">Day</option><option value="night">Night</option></select></label>
 <label><span>Orientation</span><select id="rotation"><option value="auto">Auto (tilt)</option>
  <option value="0">Landscape</option><option value="1">Portrait</option>
  <option value="2">Landscape, upside down</option><option value="3">Portrait, upside down</option></select></label>
 <label><span>Brightness <b id="brightV"></b>%</span><input type="range" id="brightness" min="5" max="100" style="width:100%"></label>
 <label><span>Flip pages every (seconds, 0 = never)</span><input type="number" id="cycle" min="0" max="3600"></label>
 <label><span>Time zone</span><select id="tzSel" style="width:100%"></select></label>
 <label id="tzCustom" class="hidden"><span>POSIX rule, e.g. EST5EDT,M3.2.0,M11.1.0</span><input id="tz" maxlength="64" style="width:100%"></label>
 <p id="tzHint" class="muted hidden"></p>
 <div class="row"><button class="primary" id="saveSettings">Save settings</button><span id="setMsg"></span></div>
</div>
<div class="card"><h2>Background</h2>
 <p class="muted">Your own picture, or the painted day/night scene. It's cropped to fill both orientations.
 Lower opacity fades it into the plain day or night colour, which keeps text easy to read.</p>
 <div class="bgs"><div class="bgv l" id="bgL"></div><div class="bgv p" id="bgP"></div></div>
 <label><span>Opacity <b id="bgOpV"></b>%</span><input type="range" id="bgOp" min="0" max="100" style="width:100%"></label>
 <div class="row"><button id="bgPick">Choose picture...</button><input type="file" id="bgFile" accept="image/*" class="hidden">
  <button class="primary hidden" id="bgUse">Use this picture</button><button class="hidden" id="bgCancel">Cancel</button>
  <button id="bgDefault" class="hidden">Use the painted scene</button><span id="bgMsg"></span></div>
</div></section>

<section data-panel="wifi" class="hidden"><div class="card">
 <p class="muted" id="wifiNow"></p>
 <label><span>Network</span><div class="row"><input id="ssid" style="flex:1" list="nets"><datalist id="nets"></datalist>
  <button id="scan">Scan</button></div></label>
 <label><span>Password</span><input id="pass" type="password" style="width:100%"></label>
 <p class="muted">The dashboard rejoins with these. If this browser reaches it through the dashboard's hotspot, the page will
 lose it; reconnect to your own Wi-Fi and open the address shown on the dashboard.</p>
 <div class="row"><button class="primary" id="saveWifi">Save Wi-Fi</button><span id="wifiMsg"></span></div>
</div></section>

<section data-panel="backup" class="hidden">
 <div class="card"><h2>This browser</h2>
  <p class="muted">A backup holds every setting, the layout and the Wi-Fi password: keep it somewhere safe.</p>
  <div class="row"><button id="dl">Download backup</button>
  <label style="margin:0"><input type="file" id="up" accept=".json,application/json" class="hidden">
  <button id="upBtn">Restore from a file...</button></label></div><p id="bkMsg"></p></div>
 <div class="card"><h2>SD card</h2><div class="row"><button id="sdSave">Back up to SD now</button></div>
  <div id="sdList" class="list"></div><p id="sdMsg"></p></div>
</section>

<section data-panel="device" class="hidden"><div class="card">
 <div id="status" class="list"></div><br>
 <div class="row"><button id="reboot">Restart</button><button id="logout">Sign out this browser</button></div>
</div>
<div class="card"><h2>Firmware updates</h2>
 <p class="muted">Signed releases from <a href="https://github.com/oumike/philo-dashboard/releases" target="_blank" rel="noopener">GitHub</a>. Your settings are kept.</p>
 <p id="otaNow"></p>
 <div class="row"><button id="otaCheck">Check for updates</button><button id="otaInstall" class="hidden">Install</button></div>
 <label style="margin-top:10px"><input type="checkbox" id="otaAuto" style="width:auto"> Install updates automatically</label>
 <p id="otaMsg"></p></div>
</section>
</div>
</main>
<script>
const $=s=>document.querySelector(s);
let token=localStorage.getItem('philoToken')||'',cfg=null,types=[],sizes=[],dirty=false,pairId='',pollT=0;
const ROT=['Landscape','Portrait','Landscape, upside down','Portrait, upside down'];
function msg(el,t,bad){el.textContent=t;el.className=bad?'err':'ok'}
async function api(path,opt={}){
 opt.headers=Object.assign({'Authorization':'Bearer '+token},opt.headers||{});
 if(opt.json!==undefined){opt.method=opt.method||'POST';opt.body=JSON.stringify(opt.json);opt.headers['Content-Type']='application/json'}
 const r=await fetch(path,opt);
 if(r.status===401){token='';localStorage.removeItem('philoToken');showPair();throw new Error('Not paired')}
 return r;
}
async function jsonOf(r){let d={};try{d=await r.json()}catch(e){}if(!r.ok)throw new Error(d.error||d.message||('HTTP '+r.status));return d}

// ---- pairing ----
function showPair(){$('#app').classList.add('hidden');$('#pair').classList.remove('hidden')}
$('#pairStart').onclick=async()=>{
 const r=await fetch('/api/pair/start',{method:'POST'});const d=await r.json().catch(()=>({}));
 if(!r.ok){msg($('#pairMsg'),d.error||'Try again',1);return}
 pairId=d.id;$('#pairWait').classList.remove('hidden');$('#code').focus();
 $('#code').disabled=$('#codeGo').disabled=!d.codeAllowed;
 msg($('#pairMsg'),d.codeAllowed?'Look at the dashboard.':'Too many wrong codes: tap Allow on the dashboard.',!d.codeAllowed);
 clearInterval(pollT);pollT=setInterval(poll,1500);
};
async function poll(){
 const d=await (await fetch('/api/pair/poll?id='+pairId)).json();
 if(d.state==='pending')return;
 clearInterval(pollT);
 if(d.token)paired(d.token);else msg($('#pairMsg'),d.state==='denied'?'Denied on the dashboard.':'The request ran out. Request access again.',1);
}
$('#codeGo').onclick=async()=>{
 const r=await fetch('/api/pair/code',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({id:pairId,code:$('#code').value})});
 const d=await r.json().catch(()=>({}));
 if(d.token){clearInterval(pollT);paired(d.token);return}
 msg($('#pairMsg'),(d.error||'Failed')+(d.attemptsLeft!==undefined?' ('+d.attemptsLeft+' tries left)':''),1);$('#code').value='';
};
$('#code').onkeyup=e=>{if(e.key==='Enter')$('#codeGo').click()};
function paired(t){token=t;localStorage.setItem('philoToken',t);start()}

// ---- tabs ----
document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>{
 document.querySelectorAll('nav button').forEach(x=>x.classList.toggle('on',x===b));
 document.querySelectorAll('[data-panel]').forEach(p=>p.classList.toggle('hidden',p.dataset.panel!==b.dataset.tab));
 if(b.dataset.tab==='device'){loadStatus();loadOta()}if(b.dataset.tab==='backup')loadSd();if(b.dataset.tab==='wifi')loadStatus();
});

// ---- layout ----
// Spots are WidgetCfg::at: half * 4 + row * 2 + col, the same in either
// orientation. A page is one screen; there are two for now (config.h).
const PAGES=2,SIZE_ORDER=['quarter','eighth','half','full'];
let portraitView=false,drag=null,scripts=[];
function el(tag,attrs={},...kids){const e=document.createElement(tag);for(const k in attrs){if(k.startsWith('on'))e[k]=attrs[k];else e.setAttribute(k,attrs[k])}kids.forEach(k=>e.append(k));return e}
function sel(options,value,onchange){const s=el('select',{onchange});options.forEach(([v,t])=>{const o=el('option',{value:v},t);if(v===value)o.selected=true;s.append(o)});return s}
function typeOf(id){return types.find(t=>t.id===id)}
function sizeLabel(s){return s[0].toUpperCase()+s.slice(1)}
function markDirty(){dirty=true;$('#dirty').textContent='Unsaved changes'}
function changed(){markDirty();renderEditor()}
function placed(w){return w.at!=null&&w.at>=0}
function cellsOf(size,at){return size==='full'?[0,1,2,3,4,5,6,7]:size==='half'?[at,at+1,at+2,at+3]:size==='quarter'?[at,at+1]:[at]}
function snap(size,cell){return size==='full'?0:size==='half'?cell&4:size==='quarter'?cell&6:cell}
function fits(pi,size,at,skip){const used=new Set();
 cfg.pages[pi].widgets.forEach(w=>{if(w!==skip&&placed(w))cellsOf(w.size,w.at).forEach(c=>used.add(c))});
 return cellsOf(size,at).every(c=>!used.has(c))}
function freeSpot(pi,size,skip){for(let a=0;a<8;a++)if(snap(size,a)===a&&fits(pi,size,a,skip))return a;return -1}
function sizeFor(t,pi,cell){const ok=SIZE_ORDER.filter(s=>t.sizes.includes(s));return ok.find(s=>fits(pi,s,snap(s,cell)))||ok[0]}
function area(size,at){let x,y,w,h;
 if(size==='full'){x=0;y=0;w=portraitView?2:4;h=portraitView?4:2}
 else{const hf=at>>2,r=(at>>1)&1,c=at&1;w=size==='eighth'?1:2;h=size==='half'?2:1;
  if(portraitView){x=c;y=hf*2+r}else{x=hf*2+c;y=r}}
 return `grid-column:${x+1}/span ${w};grid-row:${y+1}/span ${h}`}
function cellAt(scr,x,y){const r=scr.getBoundingClientRect(),cols=portraitView?2:4,rows=portraitView?4:2;
 const cx=Math.min(cols-1,Math.max(0,Math.floor((x-r.left)/r.width*cols))),cy=Math.min(rows-1,Math.max(0,Math.floor((y-r.top)/r.height*rows)));
 return portraitView?(cy>>1)*4+(cy&1)*2+cx:(cx>>1)*4+cy*2+(cx&1)}
function removeWidget(pi,w){const a=cfg.pages[pi].widgets,i=a.indexOf(w);if(i>=0)a.splice(i,1);changed()}

function renderEditor(){
 $('#orL').classList.toggle('on',!portraitView);$('#orP').classList.toggle('on',portraitView);
 const box=$('#editor');box.innerHTML='';
 cfg.pages.forEach((p,pi)=>{
  const scr=el('div',{class:'scr '+(portraitView?'p':'l'),'data-page':pi});
  for(let a=0;a<8;a++)scr.append(el('div',{class:'slot',style:area('eighth',a)}));
  const loose=[];
  p.widgets.forEach(w=>{if(placed(w))scr.append(tile(pi,w,area(w.size,w.at)));else loose.push(w)});
  const pg=el('div',{class:'pg'+(portraitView?' p':'')},el('b',{},'Page '+(pi+1)),scr);
  if(loose.length)pg.append(el('div',{class:'loose'},el('span',{class:'err'},"Doesn't fit:"),...loose.map(w=>tile(pi,w,''))));
  box.append(pg);
 });
}
function tile(pi,w,style){
 const t=typeOf(w.type),name=t?t.name:w.type+' (missing)';
 const d=el('div',{class:'tile '+w.size,style,title:t?t.description:'Not in this firmware'},
  el('span',{},name),el('span',{class:'sz'},sizeLabel(w.size)),
  el('button',{class:'x',title:'Take off the page',onpointerdown:e=>e.stopPropagation(),
   onclick:e=>{e.stopPropagation();removeWidget(pi,w)}},'x'));
 d.onpointerdown=e=>startDrag(e,{pi,w,size:w.size,label:name});
 return d;
}

// Pointer events rather than HTML drag and drop, so touch works too.
function startDrag(e,src){
 if(e.button>0||drag)return;
 drag={src,x0:e.clientX,y0:e.clientY,moved:false,ghost:null,hint:null,drop:null};
 addEventListener('pointermove',dragMove);addEventListener('pointerup',dragEnd);addEventListener('pointercancel',dragStop);
}
function dragMove(e){
 if(!drag)return;
 if(!drag.moved){if(Math.hypot(e.clientX-drag.x0,e.clientY-drag.y0)<6)return;
  drag.moved=true;drag.ghost=el('div',{class:'tile ghost '+drag.src.size},drag.src.label);document.body.append(drag.ghost)}
 e.preventDefault();
 drag.ghost.style.left=(e.clientX+10)+'px';drag.ghost.style.top=(e.clientY+10)+'px';
 if(drag.hint){drag.hint.remove();drag.hint=null}
 drag.drop=null;
 const hit=document.elementFromPoint(e.clientX,e.clientY),scr=hit&&hit.closest('.scr');
 if(!scr)return;
 const s=drag.src,pi=+scr.dataset.page,cell=cellAt(scr,e.clientX,e.clientY);
 const size=s.w?s.w.size:sizeFor(s.t,pi,cell),at=snap(size,cell),ok=fits(pi,size,at,s.w);
 drag.hint=el('div',{class:'hint'+(ok?'':' bad'),style:area(size,at)});scr.append(drag.hint);
 if(ok)drag.drop={pi,size,at};
}
function dragStop(){
 removeEventListener('pointermove',dragMove);removeEventListener('pointerup',dragEnd);removeEventListener('pointercancel',dragStop);
 if(drag){if(drag.ghost)drag.ghost.remove();if(drag.hint)drag.hint.remove()}
 drag=null;
}
function dragEnd(e){
 const d=drag;dragStop();if(!d)return;
 const s=d.src;
 if(!d.moved){if(s.w)openOptions(s.pi,s.w);return}
 if(d.drop){const{pi,size,at}=d.drop;
  if(!s.w)cfg.pages[pi].widgets.push({type:s.t.id,size,at});
  else{if(pi!==s.pi){const a=cfg.pages[s.pi].widgets;a.splice(a.indexOf(s.w),1);cfg.pages[pi].widgets.push(s.w)}s.w.at=at}
  changed();return}
 const hit=document.elementFromPoint(e.clientX,e.clientY);
 if(s.w&&!(hit&&hit.closest('.scr,.loose')))removeWidget(s.pi,s.w);
}

function openOptions(pi,w){
 const t=typeOf(w.type),dlg=$('#optDlg'),body=$('#optBody'),btns=$('#optBtns');
 body.innerHTML='';btns.innerHTML='';$('#optTitle').textContent=t?t.name:w.type;
 if(!t)body.append(el('p',{class:'err'},'This firmware has no "'+w.type+'" widget. Take it off the page, or save the Lua widget again.'));
 else{
  if(t.description)body.append(el('p',{class:'muted'},t.description));
  const note=el('p',{});
  body.append(el('label',{},el('span',{},'Size'),sel(t.sizes.map(s=>[s,sizeLabel(s)]),w.size,e=>{
   const n=e.target.value,at=placed(w)&&fits(pi,n,snap(n,w.at),w)?snap(n,w.at):freeSpot(pi,n,w);
   if(at<0){e.target.value=w.size;msg(note,'No room for a '+n+' widget on this page.',1);return}
   w.size=n;w.at=at;note.textContent='';changed()})),note);
  if(t.options.length)body.append(optionsForm(t,w));
 }
 if(t&&t.script)btns.append(el('button',{onclick:()=>{dlg.close();openCode(t.id)}},'Edit code'));
 btns.append(el('button',{class:'danger',onclick:()=>{dlg.close();removeWidget(pi,w)}},'Take off the page'),
  el('button',{class:'primary',onclick:()=>{dlg.close();renderEditor()}},'Done'));
 dlg.showModal();
}
// A form from the widget's own option list (see docs/WIDGETS.md).
function optionsForm(t,w){
 const box=el('div',{class:'opts'}),rows={},field=k=>t.options.find(x=>x.key===k);
 const val=k=>(w.options&&k in w.options)?w.options[k]:(field(k)||{}).default;
 const setKey=(k,v)=>{w.options=w.options||{};if(field(k)&&v===field(k).default)delete w.options[k];else w.options[k]=v;
  if(!Object.keys(w.options).length)delete w.options;markDirty()};
 let calSync=()=>{};
 const multi=!!field('sources');
 t.options.forEach(f=>{
  const cur=val(f.key),set=v=>setKey(f.key,v);
  let input;
  if(multi&&['calAccount','calCalendar','calUrl'].includes(f.ui))return;
  if(f.ui==='calSources'){box.append(calSources(f,val,setKey));return}
  if(f.ui==='calAccount'){input=sel([['','None: an iCal link'],...calAccounts.map(a=>[a.id,a.name])],cur||'',e=>{set(e.target.value);setKey('calendar','');calSync()});
   if(cur&&!calAccounts.find(a=>a.id===cur)){const o=el('option',{value:cur},'(removed account)');o.selected=true;input.append(o)}}
  else if(f.ui==='moshiHost'){input=sel([['','Pick a host'],...moshiHosts.map(h=>[h.id,h.name])],cur||'',e=>set(e.target.value));
   if(cur&&!moshiHosts.find(h=>h.id===cur)){const o=el('option',{value:cur},'(removed host)');o.selected=true;input.append(o)}
   if(!moshiHosts.length)box.append(el('p',{class:'muted'},'Add a host under moshi-hook hosts first.'))}
  else if(f.ui==='calCalendar'){input=el('select',{});input.onchange=()=>set(input.value)}
  else if(f.type==='bool'){input=el('input',{type:'checkbox'});input.checked=!!cur;input.onchange=()=>set(input.checked)}
  else if(f.type==='select'){input=sel(f.choices.map(c=>[c,c]),cur,e=>set(e.target.value))}
  else if(f.type==='number'){input=el('input',{type:'number'});if(f.min!==undefined)input.min=f.min;if(f.max!==undefined)input.max=f.max;
   input.value=cur;input.onchange=()=>set(+input.value)}
  else{input=el(f.type==='textarea'?'textarea':'input',{maxlength:f.maxLen||(f.type==='textarea'?512:64)});input.value=cur==null?'':cur;
   input.oninput=()=>set(input.value)}
  const row=el('label',{},el('span',{},f.label||f.key),input);rows[f.key]={row,input};box.append(row);
 });
 if(rows.account&&rows.calendar){
  const note=el('p',{class:'muted'});box.append(note);
  calSync=async()=>{
   const acc=val('account')||'',a=calAccounts.find(x=>x.id===acc),s=rows.calendar.input,cur=val('calendar')||'';
   if(rows.url)rows.url.row.classList.toggle('hidden',!!acc);
   rows.calendar.row.classList.toggle('hidden',!acc);note.className='muted';
   if(!acc){note.textContent='Paste the calendar\'s iCal address (https:// or webcal://, often called the secret or public address), or pick an account added under Calendar accounts.';return}
   if(!a){note.textContent='That account was removed. Pick another.';return}
   note.textContent=a.kind!=='caldav'&&!a.signedIn?'Sign in to '+a.name+' first (Calendar accounts, below the widget list).':'';
   s.innerHTML='';s.append(el('option',{value:cur},'Loading calendars...'));s.disabled=true;
   const d=await calList(acc);
   if((val('account')||'')!==acc)return;
   s.innerHTML='';s.disabled=false;
   const opts=a.kind==='caldav'?[]:[['','Main calendar']];
   (d.calendars||[]).forEach(c=>opts.push([c.id,c.name||c.id]));
   if(cur&&!opts.find(o=>o[0]===cur))opts.push([cur,'(saved calendar)']);
   if(!opts.length)opts.push(['','No calendars found']);
   opts.forEach(([v,n])=>{const o=el('option',{value:v},n);if(v===cur)o.selected=true;s.append(o)});
   if(a.kind==='caldav'&&!cur&&d.calendars&&d.calendars.length)setKey('calendar',s.value);
   if(d.error){note.textContent=d.error;note.className='err'}
  };
  calSync();
 }
 return box;
}

// The calendar widget's list of calendars: [{a:account,c:calendar,u:iCal link,k:colour}].
const SRC_COLORS=[['Blue','#3d74ad'],['Green','#2f8a63'],['Rose','#b85a63'],['Amber','#a87a22'],
 ['Lavender','#7a5fb0'],['Teal','#2a8a8f'],['Coral','#b86a3a'],['Slate','#5f6f80']],MAX_SRC=6;
function calSources(f,val,setKey){
 const box=el('div',{}),list=el('div',{}),note=el('p',{class:'muted'}),lists={};
 let src=[];
 try{src=JSON.parse(val('sources')||'[]')}catch(e){}
 if(!Array.isArray(src))src=[];
 if(!src.length&&(val('account')||val('url')))src=[{a:val('account')||'',c:val('calendar')||'',u:val('url')||'',k:0}];
 const save=()=>{
  const out=src.map(x=>{const o={k:x.k||0};if(x.a){o.a=x.a;if(x.c)o.c=x.c}else o.u=x.u||'';return o});
  const j=out.length?JSON.stringify(out):'';
  if(j.length>(f.maxLen||900)){msg(note,'Too much for one widget: use fewer or shorter links.',1);return}
  setKey('sources',j);['account','calendar','url'].forEach(k=>setKey(k,''));
  note.className='muted';note.textContent=src.length?'':'Add a calendar: an iCal link or one from an account under Calendar accounts.';
 };
 const listOf=id=>lists[id]||(lists[id]=calList(id));
 const draw=()=>{
  list.innerHTML='';
  src.forEach((x,i)=>{
   const card=el('div',{style:'border:1px solid var(--line);border-radius:10px;padding:8px 10px;margin:6px 0'});
   const dot=el('span',{style:'display:inline-block;width:14px;height:14px;border-radius:7px;vertical-align:middle;background:'+SRC_COLORS[x.k||0][1]});
   const acc=sel([['','iCal link'],...calAccounts.map(a=>[a.id,a.name]),['+','Add an account...']],x.a||'',e=>{
    if(e.target.value==='+'){e.target.value=x.a||'';editAccount(null,id=>{x.a=id;x.c='';save();draw()});return}
    x.a=e.target.value;x.c='';save();draw()});
   if(x.a&&!calAccounts.find(a=>a.id===x.a)){const o=el('option',{value:x.a},'(removed account)');o.selected=true;acc.append(o)}
   const col=sel(SRC_COLORS.map((c,j)=>[String(j),c[0]]),String(x.k||0),e=>{x.k=+e.target.value;dot.style.background=SRC_COLORS[x.k][1];save()});
   card.append(el('div',{class:'row'},dot,el('b',{},'Calendar '+(i+1)),col,
    el('button',{class:'small danger',onclick:e=>{e.preventDefault();src.splice(i,1);save();draw()}},'Remove')),
    el('label',{},el('span',{},'From'),acc));
   const sub=el('p',{class:'muted'});
   if(!x.a){
    const u=el('input',{maxlength:512,placeholder:'https:// or webcal:// address',autocomplete:'off',spellcheck:'false',autocapitalize:'off'});
    u.value=x.u||'';u.oninput=()=>{x.u=u.value.trim();save()};
    card.append(el('label',{},el('span',{},'iCal link'),u));
   }else{
    const a=calAccounts.find(y=>y.id===x.a),c=el('select',{});c.disabled=true;
    c.append(el('option',{value:x.c||''},'Loading calendars...'));
    c.onchange=()=>{x.c=c.value;save()};
    card.append(el('label',{},el('span',{},'Calendar'),c),sub);
    if(!a)sub.textContent='That account was removed. Pick another.';
    else if(a.kind!=='caldav'&&!a.signedIn)sub.textContent='Sign in to '+a.name+' first (Calendar accounts, below the widget list).';
    if(a)listOf(x.a).then(d=>{
     if(!c.isConnected)return;
     c.innerHTML='';c.disabled=false;
     const opts=a.kind==='caldav'?[]:[['','Main calendar']];
     (d.calendars||[]).forEach(k=>opts.push([k.id,k.name||k.id]));
     if(x.c&&!opts.find(o=>o[0]===x.c))opts.push([x.c,'(saved calendar)']);
     if(!opts.length)opts.push(['','No calendars found']);
     opts.forEach(([v,n])=>{const o=el('option',{value:v},n);if(v===(x.c||''))o.selected=true;c.append(o)});
     if(a.kind==='caldav'&&!x.c&&d.calendars&&d.calendars.length){x.c=c.value;save()}
     if(d.error){sub.textContent=d.error;sub.className='err';delete lists[x.a]}
    });
   }
   list.append(card);
  });
  add.disabled=src.length>=MAX_SRC;
 };
 // Accounts added or signed in meanwhile (also from this dialog): refresh.
 calOnChange=()=>{if(!box.isConnected){calOnChange=null;return}for(const k in lists)delete lists[k];draw()};
 const add=el('button',{class:'small',onclick:e=>{e.preventDefault();
  const used=src.map(x=>x.k||0),k=SRC_COLORS.findIndex((c,j)=>!used.includes(j));
  src.push({a:'',u:'',k:k<0?0:k});save();draw()}},'Add calendar');
 box.append(el('span',{class:'muted'},f.label||'Calendars'),list,el('div',{class:'row'},add),note);
 draw();
 if(!src.length)note.textContent='Add a calendar: an iCal link or one from an account under Calendar accounts.';
 return box;
}

function renderTypes(){
 const box=$('#types');box.innerHTML='';
 const rows=types.map(t=>({t,s:scripts.find(s=>s.id===t.id)}));
 scripts.filter(s=>!typeOf(s.id)).forEach(s=>rows.push({s}));
 rows.forEach(({t,s})=>{
  const name=t?t.name:(s.name||s.id),lua=!!s||!!(t&&t.script),id=t?t.id:s.id;
  const chip=el('span',{class:'chip'+(t?'':' off'),title:t?'Drag onto a page':'Fix the code to use it'},name);
  if(t)chip.onpointerdown=e=>startDrag(e,{t,label:name,size:SIZE_ORDER.find(x=>t.sizes.includes(x))});
  box.append(el('div',{},
   el('span',{},chip,' ',el('span',{class:'muted'},(t&&t.description?t.description:'')+(lua?' (Lua)':'')),
    s&&s.error?el('div',{class:'err'},s.error):''),
   el('span',{class:'row',style:'flex-wrap:nowrap'},
    t?el('button',{class:'small',onclick:()=>addType(t)},'Add'):'',
    lua?el('button',{class:'small',onclick:()=>openCode(id)},'Edit'):'',
    lua?el('button',{class:'small danger',onclick:()=>deleteLua(id,name)},'Delete'):'')));
 });
}
function addType(t){
 for(let pi=0;pi<cfg.pages.length;pi++)for(const s of SIZE_ORDER.filter(x=>t.sizes.includes(x))){
  const at=freeSpot(pi,s);
  if(at>=0){cfg.pages[pi].widgets.push({type:t.id,size:s,at});changed();msg($('#typesMsg'),'Added '+t.name+' to page '+(pi+1)+'.');return}}
 msg($('#typesMsg'),'No room left on either page.',1);
}
async function deleteLua(id,name){
 if(!confirm('Delete '+name+'? Cards using it go blank.'))return;
 try{await jsonOf(await api('/api/lua/delete',{json:{id}}));msg($('#typesMsg'),'Deleted '+id);reloadTypes()}catch(e){msg($('#typesMsg'),e.message,1)}
}
async function reloadTypes(){
 try{const w=await jsonOf(await api('/api/widgets'));types=w.types;sizes=w.sizes}catch(e){}
 try{scripts=(await jsonOf(await api('/api/lua'))).scripts}catch(e){scripts=[]}
 renderTypes();renderEditor();
}
// Gives every widget the spot the device would put it in, so dragging only
// has to deal with explicit spots. Ones the device can't fit stay without.
async function normalize(){
 cfg.pages=cfg.pages.slice(0,PAGES);while(cfg.pages.length<PAGES)cfg.pages.push({widgets:[]});
 try{const d=await jsonOf(await api('/api/preview',{json:{pages:cfg.pages}}));
  cfg.pages.forEach(p=>p.widgets.forEach(w=>delete w.at));
  d.landscape.forEach(s=>s.items.forEach(it=>{cfg.pages[s.page].widgets[it.index].at=it.at}));
 }catch(e){}
 renderEditor();
}
$('#orL').onclick=()=>{portraitView=false;renderEditor()};
$('#orP').onclick=()=>{portraitView=true;renderEditor()};
$('#saveLayout').onclick=async()=>{
 try{cfg=await jsonOf(await api('/api/config',{json:{pages:cfg.pages}}));dirty=false;$('#dirty').textContent='Saved';await normalize()}
 catch(e){$('#dirty').textContent=e.message}
};

// ---- settings ----
// IANA zone, label, POSIX rule. Generated from the tz database; the device
// only keeps the rule.
const TZS=[["Pacific/Honolulu","Honolulu (UTC-10)","HST10"],["America/Anchorage","Anchorage (UTC-9)","AKST9AKDT,M3.2.0,M11.1.0"],["America/Los_Angeles","Los Angeles (UTC-8)","PST8PDT,M3.2.0,M11.1.0"],["America/Vancouver","Vancouver (UTC-7)","MST7"],["America/Tijuana","Tijuana (UTC-8)","PST8PDT,M3.2.0,M11.1.0"],["America/Phoenix","Phoenix (UTC-7)","MST7"],["America/Denver","Denver (UTC-7)","MST7MDT,M3.2.0,M11.1.0"],["America/Edmonton","Edmonton (UTC-6)","CST6"],["America/Chicago","Chicago (UTC-6)","CST6CDT,M3.2.0,M11.1.0"],["America/Winnipeg","Winnipeg (UTC-5)","EST5"],["America/Mexico_City","Mexico City (UTC-6)","CST6"],["America/Guatemala","Guatemala (UTC-6)","CST6"],["America/New_York","New York (UTC-5)","EST5EDT,M3.2.0,M11.1.0"],["America/Toronto","Toronto (UTC-5)","EST5EDT,M3.2.0,M11.1.0"],["America/Detroit","Detroit (UTC-5)","EST5EDT,M3.2.0,M11.1.0"],["America/Bogota","Bogota (UTC-5)","<-05>5"],["America/Lima","Lima (UTC-5)","<-05>5"],["America/Havana","Havana (UTC-5)","CST5CDT,M3.2.0/0,M11.1.0/1"],["America/Panama","Panama (UTC-5)","EST5"],["America/Halifax","Halifax (UTC-4)","AST4ADT,M3.2.0,M11.1.0"],["America/Caracas","Caracas (UTC-4)","<-04>4"],["America/Santiago","Santiago (UTC-4)","<-04>4<-03>,M9.1.6/24,M4.1.6/24"],["America/Puerto_Rico","Puerto Rico (UTC-4)","AST4"],["America/St_Johns","St Johns (UTC-3:30)","NST3:30NDT,M3.2.0,M11.1.0"],["America/Sao_Paulo","Sao Paulo (UTC-3)","<-03>3"],["America/Argentina/Buenos_Aires","Buenos Aires (UTC-3)","<-03>3"],["America/Montevideo","Montevideo (UTC-3)","<-03>3"],["America/Nuuk","Nuuk (UTC-2)","<-02>2<-01>,M3.5.0/-1,M10.5.0/0"],["Europe/London","London (UTC+0)","GMT0BST,M3.5.0/1,M10.5.0"],["Europe/Dublin","Dublin (UTC+0)","GMT0IST,M3.5.0/1,M10.5.0"],["Europe/Lisbon","Lisbon (UTC+0)","WET0WEST,M3.5.0/1,M10.5.0"],["Atlantic/Reykjavik","Reykjavik (UTC+0)","GMT0"],["Atlantic/Azores","Azores (UTC-1)","<-01>1<+00>,M3.5.0/0,M10.5.0/1"],["Atlantic/Canary","Canary (UTC+0)","WET0WEST,M3.5.0/1,M10.5.0"],["Europe/Paris","Paris (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Berlin","Berlin (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Madrid","Madrid (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Rome","Rome (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Amsterdam","Amsterdam (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Brussels","Brussels (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Zurich","Zurich (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Vienna","Vienna (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Stockholm","Stockholm (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Oslo","Oslo (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Copenhagen","Copenhagen (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Warsaw","Warsaw (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Prague","Prague (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Budapest","Budapest (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Belgrade","Belgrade (UTC+1)","CET-1CEST,M3.5.0,M10.5.0/3"],["Europe/Athens","Athens (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Bucharest","Bucharest (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Chisinau","Chisinau (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Helsinki","Helsinki (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Kyiv","Kyiv (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Riga","Riga (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Vilnius","Vilnius (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Tallinn","Tallinn (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Sofia","Sofia (UTC+2)","EET-2EEST,M3.5.0/3,M10.5.0/4"],["Europe/Istanbul","Istanbul (UTC+3)","<+03>-3"],["Europe/Minsk","Minsk (UTC+3)","<+03>-3"],["Europe/Moscow","Moscow (UTC+3)","MSK-3"],["Europe/Samara","Samara (UTC+4)","<+04>-4"],["Africa/Casablanca","Casablanca (UTC+0)","<+00>0"],["Africa/Lagos","Lagos (UTC+1)","WAT-1"],["Africa/Algiers","Algiers (UTC+1)","CET-1"],["Africa/Cairo","Cairo (UTC+2)","EET-2EEST,M4.5.5/0,M10.5.4/24"],["Africa/Johannesburg","Johannesburg (UTC+2)","SAST-2"],["Africa/Nairobi","Nairobi (UTC+3)","EAT-3"],["Africa/Accra","Accra (UTC+0)","GMT0"],["Asia/Jerusalem","Jerusalem (UTC+2)","IST-2IDT,M3.4.4/26,M10.5.0"],["Asia/Beirut","Beirut (UTC+2)","EET-2EEST,M3.5.0/0,M10.5.0/0"],["Asia/Amman","Amman (UTC+3)","<+03>-3"],["Asia/Riyadh","Riyadh (UTC+3)","<+03>-3"],["Asia/Baghdad","Baghdad (UTC+3)","<+03>-3"],["Asia/Tehran","Tehran (UTC+3:30)","<+0330>-3:30"],["Asia/Dubai","Dubai (UTC+4)","<+04>-4"],["Asia/Baku","Baku (UTC+4)","<+04>-4"],["Asia/Tbilisi","Tbilisi (UTC+4)","<+04>-4"],["Asia/Yerevan","Yerevan (UTC+4)","<+04>-4"],["Asia/Kabul","Kabul (UTC+4:30)","<+0430>-4:30"],["Asia/Karachi","Karachi (UTC+5)","PKT-5"],["Asia/Tashkent","Tashkent (UTC+5)","<+05>-5"],["Asia/Yekaterinburg","Yekaterinburg (UTC+5)","<+05>-5"],["Asia/Kolkata","Kolkata (UTC+5:30)","IST-5:30"],["Asia/Kathmandu","Kathmandu (UTC+5:45)","<+0545>-5:45"],["Asia/Dhaka","Dhaka (UTC+6)","<+06>-6"],["Asia/Almaty","Almaty (UTC+5)","<+05>-5"],["Asia/Yangon","Yangon (UTC+6:30)","<+0630>-6:30"],["Asia/Bangkok","Bangkok (UTC+7)","<+07>-7"],["Asia/Jakarta","Jakarta (UTC+7)","WIB-7"],["Asia/Ho_Chi_Minh","Ho Chi Minh (UTC+7)","<+07>-7"],["Asia/Novosibirsk","Novosibirsk (UTC+7)","<+07>-7"],["Asia/Shanghai","Shanghai (UTC+8)","CST-8"],["Asia/Hong_Kong","Hong Kong (UTC+8)","HKT-8"],["Asia/Taipei","Taipei (UTC+8)","CST-8"],["Asia/Singapore","Singapore (UTC+8)","<+08>-8"],["Asia/Kuala_Lumpur","Kuala Lumpur (UTC+8)","<+08>-8"],["Asia/Manila","Manila (UTC+8)","PST-8"],["Asia/Irkutsk","Irkutsk (UTC+8)","<+08>-8"],["Asia/Seoul","Seoul (UTC+9)","KST-9"],["Asia/Tokyo","Tokyo (UTC+9)","JST-9"],["Asia/Yakutsk","Yakutsk (UTC+9)","<+09>-9"],["Asia/Vladivostok","Vladivostok (UTC+10)","<+10>-10"],["Asia/Magadan","Magadan (UTC+11)","<+11>-11"],["Australia/Perth","Perth (UTC+8)","AWST-8"],["Australia/Darwin","Darwin (UTC+9:30)","ACST-9:30"],["Australia/Adelaide","Adelaide (UTC+9:30)","ACST-9:30ACDT,M10.1.0,M4.1.0/3"],["Australia/Brisbane","Brisbane (UTC+10)","AEST-10"],["Australia/Sydney","Sydney (UTC+10)","AEST-10AEDT,M10.1.0,M4.1.0/3"],["Australia/Melbourne","Melbourne (UTC+10)","AEST-10AEDT,M10.1.0,M4.1.0/3"],["Australia/Hobart","Hobart (UTC+10)","AEST-10AEDT,M10.1.0,M4.1.0/3"],["Pacific/Guam","Guam (UTC+10)","ChST-10"],["Pacific/Noumea","Noumea (UTC+11)","<+11>-11"],["Pacific/Auckland","Auckland (UTC+12)","NZST-12NZDT,M9.5.0,M4.1.0/3"],["Pacific/Fiji","Fiji (UTC+12)","<+12>-12"],["Pacific/Tongatapu","Tongatapu (UTC+13)","<+13>-13"],["Pacific/Chatham","Chatham (UTC+12:45)","<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45"],["Pacific/Pago_Pago","Pago Pago (UTC-11)","SST11"],["Pacific/Tahiti","Tahiti (UTC-10)","<-10>10"]];
const BROWSER_TZ=(()=>{try{return Intl.DateTimeFormat().resolvedOptions().timeZone}catch(e){return ''}})();
const TZ_GROUPS={America:'Americas',Atlantic:'Atlantic',Europe:'Europe',Africa:'Africa',Asia:'Asia',Australia:'Australia',Pacific:'Pacific'};
(()=>{const s=$('#tzSel');s.append(el('option',{value:'UTC'},'UTC'));
 for(const g in TZ_GROUPS){const og=el('optgroup',{label:TZ_GROUPS[g]});
  TZS.filter(z=>z[0].startsWith(g+'/')).sort((x,y)=>x[1].localeCompare(y[1])).forEach(z=>og.append(el('option',{value:z[0]},z[1])));s.append(og)}
 s.append(el('option',{value:'custom'},'Custom POSIX rule...'));
 s.onchange=()=>{const z=TZS.find(t=>t[0]===s.value);
  if(z)$('#tz').value=z[2];else if(s.value==='UTC')$('#tz').value='UTC0';
  $('#tzCustom').classList.toggle('hidden',s.value!=='custom');tzHint()};
})();
function tzHint(){const z=TZS.find(t=>t[0]===BROWSER_TZ),h=$('#tzHint');
 const show=z&&$('#tz').value!==z[2];h.classList.toggle('hidden',!show);if(!show)return;
 h.innerHTML='';h.append('This browser is in '+z[1]+'. ',el('button',{class:'small',onclick:()=>{$('#tzSel').value=z[0];$('#tzSel').onchange()}},'Use it'))}
function selectTz(rule){
 const m=TZS.filter(t=>t[2]===rule);
 const v=rule==='UTC0'||rule==='UTC'?'UTC':m.length?(m.find(t=>t[0]===BROWSER_TZ)||m[0])[0]:'custom';
 $('#tzSel').value=v;$('#tz').value=rule;$('#tzCustom').classList.toggle('hidden',v!=='custom');tzHint()}
function fillSettings(){
 $('#theme').value=cfg.theme;$('#rotation').value=String(cfg.rotation);
 $('#brightness').value=cfg.brightness;$('#brightV').textContent=cfg.brightness;$('#cycle').value=cfg.cycle;selectTz(cfg.tz);
 $('#ssid').value=cfg.wifi.ssid;$('#pass').value='';$('#pass').placeholder=cfg.wifi.hasPass?'(unchanged)':'';
}
$('#brightness').oninput=e=>$('#brightV').textContent=e.target.value;
$('#saveSettings').onclick=async()=>{
 const r=$('#rotation').value;
 try{const c=await jsonOf(await api('/api/config',{json:{theme:$('#theme').value,rotation:r==='auto'?'auto':+r,
  brightness:+$('#brightness').value,cycle:+$('#cycle').value,tz:$('#tz').value}}));
  cfg.theme=c.theme;cfg.rotation=c.rotation;cfg.brightness=c.brightness;cfg.cycle=c.cycle;cfg.tz=c.tz;tzHint();msg($('#setMsg'),'Saved')}
 catch(e){msg($('#setMsg'),e.message,1)}
};

// ---- background ----
let bgHas=false,bgNew=null,bgUrls=[];
function bgShow(urls,note){
 bgUrls.forEach(u=>URL.revokeObjectURL(u));bgUrls=urls||[];
 [['#bgL',0],['#bgP',1]].forEach(([id,i])=>{const b=$(id);b.innerHTML='';
  b.append(bgUrls[i]?el('img',{src:bgUrls[i]}):el('span',{},i?'':note||'Painted scene'))});
 bgOpacity()}
function bgOpacity(){const v=+$('#bgOp').value;$('#bgOpV').textContent=v;
 document.querySelectorAll('.bgv img').forEach(i=>i.style.opacity=v/100)}
async function bgLoad(){
 bgNew=null;$('#bgUse').classList.add('hidden');$('#bgCancel').classList.add('hidden');
 $('#bgOp').value=cfg.bgOpacity;
 try{bgHas=(await jsonOf(await api('/api/background'))).has}catch(e){bgHas=false}
 $('#bgDefault').classList.toggle('hidden',!bgHas);
 if(!bgHas){bgShow([]);return}
 try{const u=[];for(const o of['landscape','portrait']){const r=await api('/api/background?o='+o);if(!r.ok)throw 0;u.push(URL.createObjectURL(await r.blob()))}
  bgShow(u)}catch(e){bgShow([],'Picture')}
}
function bgCrop(img,w,h,q){
 const c=document.createElement('canvas');c.width=w;c.height=h;const x=c.getContext('2d');
 const s=Math.max(w/img.naturalWidth,h/img.naturalHeight),dw=img.naturalWidth*s,dh=img.naturalHeight*s;
 x.imageSmoothingQuality='high';x.drawImage(img,(w-dw)/2,(h-dh)/2,dw,dh);
 return new Promise(r=>c.toBlob(r,'image/jpeg',q))}
$('#bgPick').onclick=()=>$('#bgFile').click();
$('#bgFile').onchange=async e=>{
 const f=e.target.files[0];e.target.value='';if(!f)return;
 const img=new Image(),u=URL.createObjectURL(f);
 try{await new Promise((ok,bad)=>{img.onload=ok;img.onerror=bad;img.src=u})}
 catch(_){msg($('#bgMsg'),"That file isn't a picture this browser can open",1);return}
 finally{URL.revokeObjectURL(u)}
 let q=.9,l,p;
 do{l=await bgCrop(img,1280,720,q);p=await bgCrop(img,720,1280,q);q-=.1}while((l.size>900e3||p.size>900e3)&&q>.4);
 bgNew={l,p};bgShow([URL.createObjectURL(l),URL.createObjectURL(p)]);
 $('#bgUse').classList.remove('hidden');$('#bgCancel').classList.remove('hidden');msg($('#bgMsg'),'Preview: not on the device yet')};
$('#bgCancel').onclick=()=>{msg($('#bgMsg'),'');bgLoad()};
$('#bgUse').onclick=async()=>{
 const fd=new FormData();fd.append('landscape',bgNew.l,'landscape.jpg');fd.append('portrait',bgNew.p,'portrait.jpg');
 $('#bgUse').disabled=true;msg($('#bgMsg'),'Uploading...');
 try{await jsonOf(await api('/api/background',{method:'POST',body:fd}));await bgLoad();msg($('#bgMsg'),'Background set')}
 catch(e){msg($('#bgMsg'),e.message,1)}
 $('#bgUse').disabled=false};
$('#bgDefault').onclick=async()=>{
 try{await jsonOf(await api('/api/background/delete',{method:'POST'}));await bgLoad();msg($('#bgMsg'),'Back to the painted scene')}
 catch(e){msg($('#bgMsg'),e.message,1)}};
$('#bgOp').oninput=bgOpacity;
$('#bgOp').onchange=async e=>{
 try{const c=await jsonOf(await api('/api/config',{json:{bgOpacity:+e.target.value}}));cfg.bgOpacity=c.bgOpacity;msg($('#bgMsg'),'Opacity saved')}
 catch(err){msg($('#bgMsg'),err.message,1)}};

// ---- wifi ----
$('#scan').onclick=async()=>{
 $('#scan').disabled=true;$('#scan').textContent='Scanning...';
 try{await api('/api/wifi/scan?start=1');let d;
  for(let i=0;i<20;i++){await new Promise(r=>setTimeout(r,1000));d=await jsonOf(await api('/api/wifi/scan'));if(!d.scanning)break}
  const dl=$('#nets');dl.innerHTML='';(d.networks||[]).forEach(n=>dl.append(el('option',{value:n.ssid},n.rssi+' dBm'+(n.secure?'':' open'))));
  msg($('#wifiMsg'),(d.networks||[]).length+' networks found. Pick one in the Network field.');
 }catch(e){msg($('#wifiMsg'),e.message,1)}
 $('#scan').disabled=false;$('#scan').textContent='Scan';
};
$('#saveWifi').onclick=async()=>{
 const w={ssid:$('#ssid').value};if($('#pass').value||!cfg.wifi.hasPass||w.ssid!==cfg.wifi.ssid)w.pass=$('#pass').value;
 try{const c=await jsonOf(await api('/api/config',{json:{wifi:w}}));cfg.wifi=c.wifi;fillSettings();msg($('#wifiMsg'),'Saved. The dashboard is joining '+w.ssid+'.')}
 catch(e){msg($('#wifiMsg'),e.message,1)}
};

// ---- backups ----
async function saveBlob(r,fallback){
 if(!r.ok){const d=await r.json().catch(()=>({}));throw new Error(d.message||d.error||'Failed')}
 const name=(/filename="([^"]+)"/.exec(r.headers.get('Content-Disposition')||'')||[])[1]||fallback;
 const a=el('a',{href:URL.createObjectURL(await r.blob()),download:name});document.body.append(a);a.click();a.remove();
}
$('#dl').onclick=async()=>{try{await saveBlob(await api('/api/backup'),'philo-backup.json');msg($('#bkMsg'),'Downloaded')}catch(e){msg($('#bkMsg'),e.message,1)}};
$('#upBtn').onclick=()=>$('#up').click();
$('#up').onchange=async e=>{
 const f=e.target.files[0];e.target.value='';if(!f)return;
 if(!confirm('Restore '+f.name+'? Its settings replace the current ones and the dashboard restarts.'))return;
 try{const d=await jsonOf(await api('/api/restore',{method:'POST',body:await f.text(),headers:{'Content-Type':'application/json'}}));msg($('#bkMsg'),d.message)}
 catch(e){msg($('#bkMsg'),e.message,1)}
};
async function loadSd(){
 const box=$('#sdList');box.innerHTML='<p class="muted">Reading the SD card...</p>';
 try{const d=await jsonOf(await api('/api/backup/sd'));box.innerHTML='';
  if(!d.ok){box.append(el('p',{class:'err'},d.message));return}
  if(!d.files.length)box.append(el('p',{class:'muted'},'No backups on the SD card.'));
  d.files.forEach(f=>box.append(el('div',{},el('span',{},f.name+' ',el('span',{class:'muted'},Math.ceil(f.size/1024)+' KB')),
   el('span',{class:'row'},
    el('button',{class:'small',onclick:async()=>{if(!confirm('Restore '+f.name+'? The dashboard restarts.'))return;
     try{msg($('#sdMsg'),(await jsonOf(await api('/api/backup/sd/restore',{json:{name:f.name}}))).message)}catch(e){msg($('#sdMsg'),e.message,1)}}},'Restore'),
    el('button',{class:'small',onclick:async()=>{try{await saveBlob(await api('/api/backup/sd/download?name='+encodeURIComponent(f.name)),f.name)}catch(e){msg($('#sdMsg'),e.message,1)}}},'Download'),
    el('button',{class:'small danger',onclick:async()=>{if(!confirm('Delete '+f.name+'?'))return;
     try{msg($('#sdMsg'),(await jsonOf(await api('/api/backup/sd/delete',{json:{name:f.name}}))).message);loadSd()}catch(e){msg($('#sdMsg'),e.message,1)}}},'Delete')))));
 }catch(e){box.innerHTML='';msg($('#sdMsg'),e.message,1)}
}
$('#sdSave').onclick=async()=>{try{msg($('#sdMsg'),(await jsonOf(await api('/api/backup/sd',{method:'POST'}))).message);loadSd()}catch(e){msg($('#sdMsg'),e.message,1)}};

// ---- Lua widgets ----
const LUA_TEMPLATE=`widget {
  id = "hello",            -- lowercase letters, digits, _ and -
  name = "Hello",
  description = "A starter widget",
  sizes = {"eighth", "quarter", "half"},
  options = {
    {key = "who", label = "Who to greet", type = "text", default = "world"},
  },
}

-- Builds the widget once; the function it returns runs every second.
function create(w)
  w.header("Hello")
  local msg = w.label("Hello, " .. w.opt.who .. "!", {font = "large", wrap = true})
  local clock = w.label("", {color = "dim"})
  return function()
    clock:text(os.date("%H:%M:%S"))
  end
end
`;
let codeSaved='';
async function openCode(id){
 const dlg=$('#codeDlg');$('#codeTitle').textContent=id?'Lua widget "'+id+'"':'New Lua widget';msg($('#luaMsg'),'');
 if(id){try{const r=await api('/api/lua/source?id='+encodeURIComponent(id));
   if(!r.ok)throw new Error((await jsonOf(r)).error);$('#luaSrc').value=await r.text()}
  catch(e){msg($('#typesMsg'),e.message,1);return}}
 else $('#luaSrc').value=LUA_TEMPLATE;
 codeSaved=id?$('#luaSrc').value:'';
 dlg.showModal();$('#luaSrc').focus();
}
function codeClose(){if($('#luaSrc').value===codeSaved||confirm('Close without saving?'))$('#codeDlg').close()}
$('#codeClose').onclick=codeClose;
$('#codeDlg').oncancel=e=>{e.preventDefault();codeClose()};
$('#luaNew').onclick=()=>openCode('');
$('#luaTpl').onclick=()=>{if(confirm('Replace the code with the template?')){$('#luaSrc').value=LUA_TEMPLATE;msg($('#luaMsg'),'')}};
$('#luaSave').onclick=async()=>{
 try{const d=await jsonOf(await api('/api/lua',{method:'POST',body:$('#luaSrc').value,headers:{'Content-Type':'text/plain'}}));
  codeSaved=$('#luaSrc').value;$('#codeTitle').textContent='Lua widget "'+d.id+'"';
  msg($('#luaMsg'),'Saved "'+d.id+'".');reloadTypes()}
 catch(e){msg($('#luaMsg'),e.message,1)}
};
$('#luaSrc').onkeydown=e=>{if(e.key==='Tab'){e.preventDefault();const t=e.target,p=t.selectionStart;t.setRangeText('  ',p,t.selectionEnd,'end')}};

// ---- device ----
async function loadStatus(){
 try{const s=await jsonOf(await api('/api/status'));const up=s.uptime;
  const w=s.wifi.connected?`${s.wifi.ssid} (${s.wifi.ip}, ${s.wifi.rssi} dBm)`:s.wifi.ssid?`${s.wifi.ssid}: ${s.wifi.error||'joining'}`:'Not set up';
  $('#wifiNow').textContent='Now: '+w;
  const rows=[['Device',s.board+' v'+s.version],['Wi-Fi',w],['Hotspot',s.ap.up?s.ap.ssid+' (on)':'off'],
   ['Orientation',ROT[s.rotation]],['Clock',s.timeSet?'set':'waiting for network time'],
   ['Up',Math.floor(up/86400)+'d '+new Date(up*1000).toISOString().substr(11,8)],
   ['Free memory',Math.round(s.heap/1024)+' KB + '+Math.round(s.psram/1024)+' KB PSRAM']];
  const box=$('#status');box.innerHTML='';rows.forEach(([k,v])=>box.append(el('div',{},el('span',{class:'muted'},k),el('span',{},v))));
 }catch(e){}
}
let otaT=0;
async function loadOta(){
 clearTimeout(otaT);
 try{const o=await jsonOf(await api('/api/ota'));
  const busy=o.state==='checking'||o.state==='installing'||o.state==='done';
  const T={idle:'Running v'+o.version+'.','up-to-date':'Running v'+o.version+', the newest release.',
   checking:'Checking...',available:'Running v'+o.version+'. '+o.latest+' is available.',
   installing:'Installing '+o.latest+(o.percent>=0?': '+o.percent+'%':'...'),
   done:'Installed '+o.latest+'. Restarting...',failed:'Running v'+o.version+'. '+(o.error||'Update failed')+'.'};
  let t=T[o.state]||o.state;
  if(!o.supported)t='Updates are not possible with this flash layout. Use the web flasher once.';
  else if(!o.online&&!busy)t+=' Not on Wi-Fi.';
  msg($('#otaNow'),t,o.state==='failed'||!o.supported);
  $('#otaCheck').disabled=busy||!o.supported||!o.online;
  $('#otaInstall').classList.toggle('hidden',o.state!=='available');
  $('#otaInstall').textContent='Install '+o.latest;
  $('#otaAuto').checked=o.autoUpdate;
  if(busy)otaT=setTimeout(loadOta,o.state==='done'?8000:1000);
 }catch(e){msg($('#otaNow'),e.message,1)}
}
$('#otaCheck').onclick=async()=>{try{await jsonOf(await api('/api/ota/check',{method:'POST'}));msg($('#otaMsg'),'');loadOta()}catch(e){msg($('#otaMsg'),e.message,1)}};
$('#otaInstall').onclick=async()=>{
 if(!confirm('Install '+$('#otaInstall').textContent.slice(8)+'? The dashboard restarts when it is done.'))return;
 try{await jsonOf(await api('/api/ota/install',{method:'POST'}));msg($('#otaMsg'),'');loadOta()}catch(e){msg($('#otaMsg'),e.message,1)}};
$('#otaAuto').onchange=async e=>{
 try{const c=await jsonOf(await api('/api/config',{json:{autoUpdate:e.target.checked}}));cfg.autoUpdate=c.autoUpdate;msg($('#otaMsg'),'Saved','')}
 catch(x){e.target.checked=!e.target.checked;msg($('#otaMsg'),x.message,1)}};
$('#reboot').onclick=async()=>{if(confirm('Restart the dashboard?'))await api('/api/reboot',{method:'POST'})};
$('#logout').onclick=async()=>{await api('/api/logout',{method:'POST'}).catch(()=>{});token='';localStorage.removeItem('philoToken');showPair()};
window.onbeforeunload=()=>dirty?'Unsaved layout':undefined;

// ---- calendar accounts ----
let calAccounts=[],calBuiltIn={},signT=0,calOnChange=null;
const GOOGLE_HELP=`Google needs your own (free) sign-in client:<ol>
<li>At <a href="https://console.cloud.google.com/" target="_blank" rel="noopener">console.cloud.google.com</a> make a project and enable the <b>Google Calendar API</b>.</li>
<li>Set up the <b>OAuth consent screen</b> (Google Auth Platform): External, and add your Google account as a test user.
Test-mode sign-ins end after 7 days, so publish it ("In production") to keep it; the "unverified app" warning is fine for your own use.</li>
<li>Under <b>Clients</b> (Credentials), create an OAuth client ID of type <b>Web application</b>. Under
<b>Authorized redirect URIs</b> add <code>https://oumike.github.io/philo-dashboard/oauth.html</code>
(it only hands the sign-in back to this dashboard), then paste the client ID and secret here.</li></ol>
A client made earlier as a <b>Desktop app</b> no longer works: make a Web application one.`;
const MS_HELP=`Microsoft needs your own (free) app registration:<ol>
<li>At <a href="https://entra.microsoft.com/" target="_blank" rel="noopener">entra.microsoft.com</a>, App registrations, New registration.
For supported accounts pick the one that includes <b>personal Microsoft accounts</b> (or only your organisation).</li>
<li>Under <b>Authentication</b>, turn on <b>Allow public client flows</b>.</li>
<li>Under <b>API permissions</b>, add Microsoft Graph, Delegated, <b>Calendars.Read</b>.</li></ol>
Paste the <b>Application (client) ID</b>. Leave the tenant as <b>common</b>; use <b>consumers</b> for only personal accounts, or your tenant ID.`;
const CAL_KINDS=[
 ['icloud','iCloud','caldav','https://caldav.icloud.com','Your Apple ID email, and an app-specific password from <a href="https://account.apple.com/" target="_blank" rel="noopener">account.apple.com</a> (Sign-In and Security).'],
 ['fastmail','Fastmail','caldav','https://caldav.fastmail.com/dav/','Your Fastmail address, and an app password with calendar (CalDAV) access from Settings, Privacy &amp; Security.'],
 ['yahoo','Yahoo','caldav','https://caldav.calendar.yahoo.com','Your Yahoo address, and an app password from Account Security.'],
 ['mailbox','mailbox.org','caldav','https://dav.mailbox.org','Your mailbox.org address and password (or an app password, Settings, Security).'],
 ['posteo','Posteo','caldav','https://posteo.de:8443','Your Posteo address and password.'],
 ['gmx','GMX','caldav','https://caldav.gmx.net','Your GMX address and password (turn on POP3/IMAP access in GMX settings first).'],
 ['nextcloud','Nextcloud','caldav','https://','Your server address ending in <b>/remote.php/dav</b>, your user name, and an app password (Settings, Security).'],
 ['caldav','Other CalDAV server','caldav','https://','The server address (often the host name is enough), user name and password.<br>Proton Calendar, Outlook shared calendars and most others offer an <b>iCal link</b> instead: no account needed, paste it straight into the widget.'],
 ['google','Google Calendar','google','',GOOGLE_HELP],
 ['microsoft','Microsoft 365 / Outlook.com','microsoft','',MS_HELP]];
async function calList(id){
 try{let d=await jsonOf(await api('/api/calendars/list',{json:{id}}));
  for(let i=0;d.busy&&i<90;i++){await new Promise(r=>setTimeout(r,1000));d=await jsonOf(await api('/api/calendars/list?id='+encodeURIComponent(id)))}
  return d.busy?{error:'No answer yet. Try again.'}:d}catch(e){return {error:e.message}}
}
async function loadCal(){
 try{const d=await jsonOf(await api('/api/calendars'));calAccounts=d.accounts;calBuiltIn=d.builtIn||{}}catch(e){return}
 if(calOnChange)calOnChange();
 const box=$('#calAccts');box.innerHTML='';
 if(!calAccounts.length)box.append(el('p',{class:'muted'},'No accounts yet.'));
 calAccounts.forEach(a=>{
  const oauth=a.kind!=='caldav',kind=a.kind==='caldav'?'CalDAV':(CAL_KINDS.find(k=>k[0]===a.kind)||[0,''])[1];
  const st=oauth?(a.signedIn?el('span',{class:'ok'},'Signed in'):el('span',{class:'err'},a.problem||'Not signed in')):el('span',{class:'muted'},a.user+' at '+a.server);
  box.append(el('div',{},el('span',{},el('b',{},a.name),' ',el('span',{class:'muted'},kind),el('div',{},st)),
   el('span',{class:'row',style:'flex-wrap:nowrap'},
    oauth?el('button',{class:'small'+(a.signedIn?'':' primary'),onclick:()=>signIn(a)},a.signedIn?'Sign in again':'Sign in'):'',
    el('button',{class:'small',onclick:()=>editAccount(a)},'Edit'),
    el('button',{class:'small danger',onclick:()=>removeAccount(a)},'Remove'))));
 });
}
async function removeAccount(a){
 if(!confirm('Remove '+a.name+'? Calendar widgets using it go blank.'))return;
 try{await jsonOf(await api('/api/calendars/delete',{json:{id:a.id}}));msg($('#calMsg'),'Removed '+a.name+'.');loadCal()}catch(e){msg($('#calMsg'),e.message,1)}
}
function calDialog(title){
 const dlg=$('#calDlg');clearTimeout(signT);dlg.onclose=()=>clearTimeout(signT);
 $('#calTitle').textContent=title;$('#calBody').innerHTML='';$('#calBtns').innerHTML='';return dlg;
}
// onSaved(id): called once the account is saved (the widget options use it).
function editAccount(a,onSaved){
 const dlg=calDialog(a?'Edit '+a.name:'Add a calendar account'),body=$('#calBody'),f={},form=el('div',{}),note=el('p',{});
 let kind=a?a.kind:'icloud',id=a?a.id:'';
 const input=(k,label,attrs={})=>{const i=el('input',Object.assign({maxlength:300,autocomplete:'off',spellcheck:'false',autocapitalize:'off',style:'width:100%'},attrs));
  f[k]=i;return el('label',{},el('span',{},label),i)};
 const draw=()=>{
  const K=CAL_KINDS.find(k=>k[0]===kind);form.innerHTML='';
  const help=el('div',{class:'help muted'});help.innerHTML=K[4];
  const own=K[2]!=='caldav'&&calBuiltIn[K[2]];
  if(!own)form.append(help);
  form.append(input('name','Name',{maxlength:40}));f.name.value=a?a.name:K[1];
  if(K[2]==='caldav'){
   form.append(input('server','Server address'),input('user','User name'),
    input('pass','Password',{type:'password',placeholder:a&&a.hasPassword?'(unchanged)':'App password'}));
   f.server.value=a?a.server:K[3];f.user.value=a?a.user:'';
  }else{
   // With Philo's own client built in, the account just signs in; a client
   // of its own is optional.
   let to=form;
   if(own){
    form.append(el('p',{},'Save, then sign in with your '+(K[2]==='google'?'Google':'Microsoft')+' account. Nothing to set up.'));
    to=el('details',{},el('summary',{class:'muted'},'Use your own sign-in client (advanced)'),help);
    if(a&&a.clientId)to.open=true;form.append(to);
   }
   to.append(input('clientId','Client ID',own?{placeholder:'Philo\'s own'}:{}));f.clientId.value=a?a.clientId:'';
   if(K[2]==='google'){to.append(input('clientSecret','Client secret',{type:'password',placeholder:a&&a.hasSecret?'(unchanged)':''}))}
   else{to.append(input('tenant','Tenant',{placeholder:'common'}));f.tenant.value=a?a.tenant:'common'}
  }
 };
 if(!a)body.append(el('label',{},el('span',{},'Service'),sel(CAL_KINDS.map(k=>[k[0],k[1]]),kind,e=>{kind=e.target.value;draw()})));
 body.append(form,note);draw();
 const save=async()=>{
  const K=CAL_KINDS.find(k=>k[0]===kind),o={kind:K[2]};if(id)o.id=id;
  for(const k in f)o[k]=f[k].value;
  try{
   const d=await jsonOf(await api('/api/calendars',{json:o}));id=d.id;await loadCal();
   if(onSaved){onSaved(id);onSaved=null}
   if(K[2]==='caldav'){
    msg(note,'Checking the server...');
    const l=await calList(id);
    if(l.error){msg(note,l.error+'. Fix it and save again.',1);return}
    dlg.close();msg($('#calMsg'),'Found '+l.calendars.length+' calendar(s) in '+o.name+'.');
   }else{
    dlg.close();const acc=calAccounts.find(x=>x.id===id);if(acc&&!acc.signedIn)signIn(acc);
   }
  }catch(e){msg(note,e.message,1)}
 };
 $('#calBtns').append(el('button',{onclick:()=>dlg.close()},'Cancel'),el('button',{class:'primary',onclick:save},'Save'));
 dlg.showModal();
}
async function signIn(a){
 const dlg=calDialog('Sign in to '+a.name),body=$('#calBody'),note=el('p',{class:'muted'},'Starting...');
 body.append(note);$('#calBtns').append(el('button',{onclick:()=>dlg.close()},'Close'));dlg.showModal();
 let d;try{d=await jsonOf(await api('/api/calendars/signin',{json:{id:a.id,origin:location.origin}}))}catch(e){msg(note,e.message,1);return}
 if(a.kind!=='google'){signWatch(a,note);return}
 note.textContent='Waiting for Google...';
 const addr=el('input',{style:'width:100%',placeholder:'https://...?state=...&code=...',autocomplete:'off',spellcheck:'false',autocapitalize:'off'});
 const done=el('button',{class:'primary'},'Finish sign-in');
 body.prepend(el('p',{},el('a',{href:d.url,target:'_blank',rel:'noopener'},'Open Google sign-in'),' in a new tab and allow Philo to see your calendars. The tab comes back to this dashboard and this window carries on by itself.'),
  el('details',{},el('summary',{},'Didn\'t come back?'),
   el('p',{class:'muted'},'If that tab ended on a page that did not load, copy the whole address from its address bar and paste it here.'),
   el('label',{},addr),el('div',{class:'row'},done)));
 signWatch(a,note);
 done.onclick=async()=>{
  try{await jsonOf(await api('/api/calendars/google',{json:{id:a.id,address:addr.value}}));msg(note,'Signing in...');clearTimeout(signT);signWatch(a,note)}
  catch(e){msg(note,e.message,1)}};
}
function signWatch(a,note){
 let shown='';
 const tick=async()=>{
  let d;try{d=await jsonOf(await api('/api/calendars/signin?id='+encodeURIComponent(a.id)))}catch(e){msg(note,e.message,1);return}
  if(d.state==='done'){msg(note,'Signed in. Pick a calendar in the widget\'s options.');loadCal();return}
  if(d.state==='failed'){msg(note,d.message||'Sign-in failed',1);loadCal();return}
  if(d.state==='waiting'&&d.code&&d.code!==shown){shown=d.code;note.className='';note.innerHTML='';
   note.append('Go to ',el('a',{href:d.url,target:'_blank',rel:'noopener'},d.url),', sign in and enter this code:',
    el('div',{class:'code'},d.code),el('span',{class:'muted'},'This carries on by itself once you are done.'))}
  signT=setTimeout(tick,2000)};
 tick();
}
$('#calAdd').onclick=()=>editAccount(null);

let moshiHosts=[];
const MOSHI_STATUS={idle:['muted','Not shown on a widget'],connecting:['muted','Connecting'],online:['ok','Online'],
 offline:['err','Offline'],hostKeyUnknown:['err','New host key: check and trust it'],hostKeyChanged:['err','Host key changed'],
 authRefused:['err','Key refused: add the line above to authorized_keys'],incompatible:['err','moshi-hook version not supported']};
async function loadMoshi(){
 let d;try{d=await jsonOf(await api('/api/moshi'))}catch(e){return}
 moshiHosts=d.hosts;$('#moshiKey').value=d.key||'';
 const box=$('#moshiHosts');box.innerHTML='';
 if(!moshiHosts.length)box.append(el('p',{class:'muted'},'No hosts yet.'));
 moshiHosts.forEach(h=>{
  const [cls,txt]=MOSHI_STATUS[h.status]||['muted',h.status],st=el('div',{},el('span',{class:cls},txt));
  if(h.detail&&h.status!=='online')st.append(' ',el('span',{class:'muted'},h.detail));
  box.append(el('div',{},el('span',{},el('b',{},h.name),' ',el('span',{class:'muted'},h.user+'@'+h.address+(h.port!==22?':'+h.port:'')),st),
   el('span',{class:'row',style:'flex-wrap:nowrap'},
    h.status==='hostKeyUnknown'&&h.seen?el('button',{class:'small primary',onclick:()=>moshiTrust(h)},'Trust key'):'',
    h.hostKey?el('button',{class:'small',onclick:()=>moshiForget(h)},'Forget key'):'',
    el('button',{class:'small',onclick:()=>editMoshi(h)},'Edit'),
    el('button',{class:'small danger',onclick:()=>removeMoshi(h)},'Remove'))));
 });
}
async function moshiPost(path,h,done){
 try{await jsonOf(await api(path,{json:{id:h.id}}));msg($('#moshiMsg'),done);loadMoshi()}catch(e){msg($('#moshiMsg'),e.message,1)}
}
function moshiTrust(h){
 if(!confirm('Trust this host key for '+h.name+'?\n\n'+h.seen+'\n\nCompare it with the output of ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub on the host.'))return;
 moshiPost('/api/moshi/trust',h,'Trusted '+h.name+'\'s key.');
}
function moshiForget(h){
 if(!confirm('Forget the saved host key for '+h.name+'? The next key it shows has to be trusted again.'))return;
 moshiPost('/api/moshi/forget',h,'Forgot '+h.name+'\'s key.');
}
function removeMoshi(h){
 if(!confirm('Remove '+h.name+'? moshi-hook widgets using it go blank.'))return;
 moshiPost('/api/moshi/delete',h,'Removed '+h.name+'.');
}
function editMoshi(h){
 const dlg=$('#moshiDlg'),body=$('#moshiBody'),f={},note=el('p',{});
 $('#moshiTitle').textContent=h?'Edit '+h.name:'Add a moshi-hook host';body.innerHTML='';$('#moshiBtns').innerHTML='';
 const input=(k,label,v,attrs={})=>{const i=el('input',Object.assign({maxlength:120,autocomplete:'off',spellcheck:'false',autocapitalize:'off',style:'width:100%'},attrs));
  i.value=v;f[k]=i;return el('label',{},el('span',{},label),i)};
 body.append(input('name','Name',h?h.name:'',{maxlength:40,placeholder:'Same as the address'}),
  input('address','Address',h?h.address:'',{placeholder:'host name or IP'}),
  input('port','SSH port',h?h.port:22,{type:'number',min:1,max:65535}),
  input('user','User name',h?h.user:'',{maxlength:64}),note);
 const save=async()=>{
  const o={name:f.name.value,address:f.address.value,port:+f.port.value,user:f.user.value};if(h)o.id=h.id;
  try{await jsonOf(await api('/api/moshi',{json:o}));dlg.close();msg($('#moshiMsg'),'Saved. Pick it in a moshi-hook widget\'s options.');loadMoshi()}
  catch(e){msg(note,e.message,1)}};
 $('#moshiBtns').append(el('button',{onclick:()=>dlg.close()},'Cancel'),el('button',{class:'primary',onclick:save},'Save'));
 dlg.showModal();
}
$('#moshiAdd').onclick=()=>editMoshi(null);
$('#moshiCopy').onclick=async()=>{const k=$('#moshiKey');
 try{await navigator.clipboard.writeText(k.value);msg($('#moshiMsg'),'Copied.')}catch(e){k.select();document.execCommand('copy');msg($('#moshiMsg'),'Copied.')}};

async function start(){
 try{const w=await jsonOf(await api('/api/widgets'));types=w.types;sizes=w.sizes;cfg=await jsonOf(await api('/api/config'))}
 catch(e){showPair();return}
 $('#pair').classList.add('hidden');$('#app').classList.remove('hidden');
 portraitView=cfg.rotation===1||cfg.rotation===3;
 fillSettings();loadStatus();await normalize();reloadTypes();bgLoad();loadCal();loadMoshi();
}
if(token)start();else showPair();
</script></body></html>)HTML";

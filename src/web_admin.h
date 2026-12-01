#pragma once
// Technician page (HTTP Basic auth: user "admin", password = PIN).
static const char ADMIN_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Hotspot - technician</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--fg:#1d2330;--mut:#6b7280;--line:#e5e7eb;--acc:#2563eb;--ok:#16a34a;--bad:#dc2626}
@media (prefers-color-scheme:dark){:root{--bg:#0f1115;--card:#181b22;--fg:#e8eaf0;--mut:#9aa1ad;--line:#2a2f3a;--acc:#5b8cff}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
main{max-width:760px;margin:0 auto;padding:16px}h1{font-size:20px;margin:4px 0 14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:16px;margin-bottom:12px}
h2{font-size:12px;text-transform:uppercase;letter-spacing:.06em;color:var(--mut);margin:0 0 10px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:4px 20px}
.kv{display:flex;justify-content:space-between;gap:10px;padding:4px 0;border-bottom:1px solid var(--line)}
.kv span:first-child{color:var(--mut)}.kv span:last-child{text-align:right;word-break:break-all}
label{display:block;font-size:13px;color:var(--mut);margin:10px 0 3px}
input,select{width:100%;padding:8px 10px;border:1px solid var(--line);border-radius:8px;background:var(--bg);color:var(--fg);font:inherit}
.chk{display:flex;gap:8px;align-items:center;color:var(--fg);margin-top:12px}.chk input{width:auto}
.f2{display:grid;grid-template-columns:1fr 1fr;gap:0 14px}
button{font:inherit;padding:8px 14px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--fg);cursor:pointer}
.primary{background:var(--acc);border-color:var(--acc);color:#fff}
.btns{display:flex;gap:8px;flex-wrap:wrap;margin-top:12px}
.msg{margin-top:8px;font-size:14px;min-height:1.2em}
pre{background:var(--bg);border:1px solid var(--line);border-radius:8px;padding:10px;font-size:12px;max-height:340px;overflow:auto;white-space:pre-wrap;margin:0}
.ok{color:var(--ok)}.bad{color:var(--bad)}
a{color:var(--acc)}
</style></head><body><main>
<h1>Hotspot - technician <span id="fw" style="color:var(--mut);font-weight:400;font-size:14px"></span></h1>

<div class="card"><h2>Status</h2><div class="grid" id="st"></div></div>

<div class="card"><h2>Settings</h2><form id="f">
<div class="f2">
<div><label>Wi-Fi name</label><input name="ssid" maxlength="32" required></div>
<div><label>Wi-Fi password (empty = keep)</label><input name="pass" type="password" maxlength="63"></div>
<div><label>APN (empty = automatic)</label><input name="apn"></div>
<div><label>Wired port</label><select name="ethMode"><option value="2">Share internet out (DHCP server)</option><option value="1">Internet in (from a router), cellular as backup</option><option value="0">Off</option></select></div>
<div><label>Owner phone (SMS commands + alerts)</label><input name="owner" placeholder="+9725..."></div>
<div><label>Helper name shown to the user</label><input name="helper" placeholder="e.g. Arnon"></div>
<div><label>User page language</label><select name="lang"><option value="he">Hebrew</option><option value="en">English</option></select></div>
<div><label>Technician PIN (empty = keep)</label><input name="pin" type="password"></div>
<div><label>Sound volume</label><select name="volume"><option value="1">Soft</option><option value="2">Medium</option><option value="3">Loud</option></select></div>
<div><label>Light brightness</label><select name="led"><option value="1">Low</option><option value="2">Medium</option><option value="3">High</option></select></div>
<div><label>Quiet hours from (hour)</label><input name="quietFrom" type="number" min="0" max="23"></div>
<div><label>Quiet hours until (hour)</label><input name="quietTo" type="number" min="0" max="23"></div>
</div>
<label class="chk"><input type="checkbox" name="sound" value="1"> Sounds on</label>
<label>Firmware update manifest URL</label><input name="otaUrl" placeholder="https://github.com/USER/REPO/releases/latest/download/manifest.json">
<label class="chk"><input type="checkbox" name="autoUpdate" value="1"> Install updates automatically at night (03:00)</label>
<div class="btns"><button class="primary">Save</button></div><div class="msg" id="m1"></div>
</form></div>

<div class="card"><h2>Actions</h2>
<div class="btns">
<button data-do="reconnect">Reconnect cellular</button><button data-do="modem">Power-cycle modem</button>
<button data-do="sound">Test sounds</button><button data-do="sms">Send test SMS</button>
<button data-do="ota">Check for update now</button><button data-do="reboot">Reboot</button>
<a href="/admin/sticker" target="_blank"><button type="button">Printable sticker</button></a>
</div><div class="msg" id="m2"></div></div>

<div class="card"><h2>Upload firmware (.bin)</h2>
<form id="up"><input type="file" name="fw" accept=".bin" required><div class="btns"><button class="primary">Upload and install</button></div></form>
<div class="msg" id="m3"></div></div>

<div class="card"><h2>SMS commands (from the owner phone)</h2>
<div>STATUS - report &middot; FIX - reconnect cellular &middot; MODEM - power-cycle modem &middot; REBOOT &middot; UPDATE - check for firmware</div></div>

<div class="card"><h2>Log</h2><pre id="log"></pre></div>
</main><script>
const $=i=>document.getElementById(i);let filled=false;
function dur(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);return d?d+'d '+h+'h':h?h+'h '+m+'m':m+'m '+(s%60)+'s'}
function kv(k,v,c){return '<div class="kv"><span>'+k+'</span><span class="'+(c||'')+'">'+String(v??'').replace(/</g,'&lt;')+'</span></div>'}
async function tick(){
 try{
  const s=await (await fetch('/admin/api/status',{cache:'no-store'})).json();
  $('fw').textContent='firmware '+s.fw;
  const c=s.cell,e=s.eth;
  $('st').innerHTML=kv('Internet',s.internet?'OK via '+s.via:'DOWN '+dur(s.offlineSec),s.internet?'ok':'bad')+
   kv('Cellular',c.state+(c.upSec?' ('+dur(c.upSec)+')':''))+kv('Operator',(c.op||'-')+' '+(c.tech||''))+
   kv('Signal (CSQ)',c.csq==99?'unknown':c.csq+'/31')+kv('Cell IP',c.ip||'-')+kv('SIM phone',c.phone||'-')+
   kv('IMEI',c.imei)+kv('ICCID',c.iccid)+
   kv('Wired port',['off','internet in','share out'][e.mode]+', cable '+(e.link?'connected':'not connected'))+kv('Wired IP',e.ip||'-')+
   kv('Wi-Fi devices',s.wifiClients)+kv('Wired devices',e.lanClients)+kv('Captive mode',s.captive?'yes':'no')+
   kv('Time',s.time||'not set')+kv('Uptime',dur(s.uptime))+kv('Free memory',Math.round(s.heap/1024)+' KB')+kv('Last update check',s.ota);
  $('log').textContent=s.log;
  if(!filled){const f=$('f'),g=s.settings;
   for(const k of ['ssid','apn','owner','helper','otaUrl','quietFrom','quietTo'])f[k].value=g[k];
   f.ethMode.value=g.ethMode;f.lang.value=g.lang;f.volume.value=g.volume;f.led.value=g.led;f.sound.checked=g.sound;f.autoUpdate.checked=g.autoUpdate;filled=true}
 }catch(e){}
}
async function post(u,body,out){out.textContent='Working...';try{const r=await fetch(u,{method:'POST',body});out.textContent=await r.text()}catch(e){out.textContent='Sent (the box may be restarting).'}}
$('f').onsubmit=e=>{e.preventDefault();const fd=new FormData($('f'));for(const k of ['sound','autoUpdate'])if(!$('f')[k].checked)fd.set(k,'0');post('/admin/api/save',new URLSearchParams(fd),$('m1'))};
document.querySelectorAll('[data-do]').forEach(b=>b.onclick=()=>{if(b.dataset.do=='reboot'&&!confirm('Reboot the box?'))return;post('/admin/api/action?do='+b.dataset.do,null,$('m2'))});
$('up').onsubmit=e=>{e.preventDefault();$('m3').textContent='Uploading... do not close this page.';post('/admin/update',new FormData($('up')),$('m3'))};
tick();setInterval(tick,3000);
</script></body></html>)HTML";

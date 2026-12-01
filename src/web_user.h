#pragma once
// The page the user sees. Large type, one sentence of status, two big buttons. Hebrew/English.
static const char USER_HTML[] PROGMEM = R"HTML(<!doctype html>
<html><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#f3f4f6">
<title>Internet</title>
<style>
:root{--bg:#f3f4f6;--card:#fff;--fg:#111827;--mut:#4b5563;--line:#d1d5db;--ok:#15803d;--wait:#b45309;--bad:#b91c1c;--upd:#1d4ed8;--btn:#1d4ed8;--btnfg:#fff}
@media (prefers-color-scheme:dark){:root{--bg:#0b0d12;--card:#161a22;--fg:#f3f4f6;--mut:#c0c6d0;--line:#2c3340;--ok:#22c55e;--wait:#f59e0b;--bad:#f87171;--upd:#60a5fa;--btn:#3b82f6}}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html{font-size:21px}
body{margin:0;background:var(--bg);color:var(--fg);font-family:system-ui,-apple-system,"Segoe UI",Arial,sans-serif;line-height:1.4}
main{max-width:560px;margin:0 auto;padding:20px 16px 40px}
.card{background:var(--card);border:1px solid var(--line);border-radius:22px;padding:22px;margin-bottom:16px}
.status{text-align:center;padding:30px 22px}
.disc{width:108px;height:108px;border-radius:50%;margin:0 auto 18px;background:var(--mut);transition:background .4s}
.disc.ok{background:var(--ok)}.disc.wait{background:var(--wait);animation:breathe 2.4s ease-in-out infinite}
.disc.bad{background:var(--bad)}.disc.upd{background:var(--upd);animation:breathe 2.4s ease-in-out infinite}
@keyframes breathe{50%{opacity:.45;transform:scale(.94)}}
@media (prefers-reduced-motion:reduce){.disc{animation:none!important}}
h1{font-size:1.75rem;margin:0 0 8px;line-height:1.2}
.sub{font-size:1.1rem;color:var(--mut);margin:0}
.facts{display:flex;flex-direction:column;gap:14px}
.fact{display:flex;justify-content:space-between;align-items:center;gap:12px;font-size:1.1rem}
.fact span:first-child{color:var(--mut)}.fact b{font-weight:700}
.bars{display:inline-flex;gap:5px;align-items:flex-end;height:26px;margin-inline-start:10px;vertical-align:middle}
.bars i{display:block;width:9px;border-radius:2px;background:var(--line)}.bars i.on{background:var(--fg)}
button{width:100%;font:inherit;font-size:1.2rem;font-weight:700;min-height:68px;border-radius:18px;border:0;cursor:pointer;padding:12px 18px}
.primary{background:var(--btn);color:var(--btnfg)}
.secondary{background:transparent;color:var(--fg);border:2px solid var(--line);margin-top:12px;font-weight:600}
.secondary.armed{border-color:var(--bad);color:var(--bad)}
button:disabled{opacity:.55;cursor:default}
.note{font-size:1rem;color:var(--mut);text-align:center;margin:12px 0 0;min-height:1.4em}
.help{text-align:center;font-size:1.1rem}
.help a{color:var(--btn);font-weight:700;text-decoration:none;display:inline-block;padding:8px}
.lang{display:block;margin:8px auto 0;background:none;border:0;color:var(--mut);font-size:.95rem;min-height:44px;width:auto;font-weight:400;text-decoration:underline}
.tech{display:block;text-align:center;color:var(--mut);font-size:.8rem;margin-top:18px;opacity:.7}
</style></head><body><main>

<section class="card status" aria-live="polite">
  <div class="disc wait" id="disc"></div>
  <h1 id="head">...</h1>
  <p class="sub" id="sub"></p>
</section>

<section class="card facts">
  <div class="fact"><span id="l_sig"></span><b><span id="sig"></span><span class="bars" id="bars"></span></b></div>
  <div class="fact"><span id="l_dev"></span><b id="dev"></b></div>
  <div class="fact" id="viaRow"><span id="l_via"></span><b id="via"></b></div>
</section>

<section class="card">
  <button class="primary" id="fix"></button>
  <button class="secondary" id="rb"></button>
  <p class="note" id="note"></p>
</section>

<section class="help" id="help" hidden></section>
<button class="lang" id="lang"></button>
<a class="tech" href="/admin" id="techLink"></a>
</main>
<script>
const T={
he:{dir:'rtl',
 online:['האינטרנט עובד','הכל תקין. אפשר לגלוש.'],
 connecting:['מתחבר לאינטרנט...','זה לוקח בערך דקה. אין צורך לעשות כלום.'],
 offline:['אין אינטרנט כרגע','הקופסה מתקנת את זה לבד. אם זה לוקח יותר מכמה דקות, לחצו על הכפתור הכחול.'],
 human_sim:['צריך עזרה','יש בעיה בכרטיס הסים. אין צורך לעשות כלום בינתיים.'],
 human_denied:['צריך עזרה','חברת הסלולר לא מאשרת את הכרטיס. אין צורך לעשות כלום בינתיים.'],
 updating:['מעדכן תוכנה','זה ייקח כמה דקות. לא לנתק מהחשמל.'],
 fixing:['מתקן את החיבור...','עוד כ-{n} שניות.'],
 lost:['אין קשר עם הקופסה','בדקו שהטלפון מחובר לרשת "{ssid}". אם הקופסה כבויה, נתקו וחברו אותה לחשמל.'],
 restarting:['הקופסה מופעלת מחדש','האינטרנט יחזור בעוד כדקה.'],
 sig:'קליטה',sigv:['אין','חלשה מאוד','חלשה','סבירה','טובה','מצוינת'],
 dev:'מכשירים מחוברים',via:'מחובר דרך',cell:'סלולר',eth:'כבל רשת',
 fix:'תקן את האינטרנט',fixing_b:'מתקן...',rb:'הפעל מחדש את הקופסה',rb2:'לחצו שוב כדי לאשר',
 offlineFor:'אין אינטרנט כבר {n} דקות',help:'צריך עזרה? התקשרו ל{name}',other:'English',tech:'הגדרות טכנאי'},
en:{dir:'ltr',
 online:['The internet is working','Everything is fine.'],
 connecting:['Connecting to the internet...','This takes about a minute. Nothing to do.'],
 offline:['No internet right now','The box is fixing it by itself. If it takes more than a few minutes, press the blue button.'],
 human_sim:['Help needed','There is a problem with the SIM card. Nothing to do for now.'],
 human_denied:['Help needed','The phone company is not accepting the SIM card. Nothing to do for now.'],
 updating:['Updating','This takes a few minutes. Please keep it plugged in.'],
 fixing:['Fixing the connection...','About {n} more seconds.'],
 lost:['Can\'t reach the box','Make sure your phone is on the "{ssid}" Wi-Fi. If the box is off, unplug it and plug it back in.'],
 restarting:['The box is restarting','The internet will be back in about a minute.'],
 sig:'Signal',sigv:['none','very weak','weak','fair','good','excellent'],
 dev:'Devices connected',via:'Connected through',cell:'cellular',eth:'network cable',
 fix:'Fix my internet',fixing_b:'Fixing...',rb:'Restart the box',rb2:'Press again to confirm',
 offlineFor:'No internet for {n} minutes',help:'Need help? Call {name}',other:'עברית',tech:'Technician settings'}};
const $=i=>document.getElementById(i);
let L=null,S=null,armed=0,restarting=0,fails=0;
try{L=localStorage.getItem('lang')}catch(e){}
function t(){return T[L||(S&&S.lang)||'he']}
function f(s,o){return s.replace(/\{(\w+)\}/g,(m,k)=>o[k]??'')}
function bars(n){let h='';for(let i=1;i<=5;i++)h+='<i class="'+(i<=n?'on':'')+'" style="height:'+(6+i*4)+'px"></i>';return h}
function render(){
 const x=t();document.documentElement.dir=x.dir;document.documentElement.lang=L||(S&&S.lang)||'he';
 $('l_sig').textContent=x.sig;$('l_dev').textContent=x.dev;$('l_via').textContent=x.via;
 $('lang').textContent=x.other;$('techLink').textContent=x.tech;
 $('rb').textContent=armed?x.rb2:x.rb;$('rb').classList.toggle('armed',!!armed);
 let key,cls='wait',o={};
 if(restarting){key='restarting';cls='wait'}
 else if(!S){key=fails>1?'lost':'connecting';cls=fails>1?'bad':'wait';o.ssid=S0.ssid}
 else{
  o.ssid=S.ssid;
  if(S.ov=='online'){key='online';cls='ok'}
  else if(S.ov=='updating'){key='updating';cls='upd'}
  else if(S.fixing>0){key='fixing';o.n=S.fixing}
  else if(S.ov=='human'){key=S.human=='denied'?'human_denied':'human_sim';cls='bad'}
  else key=S.ov;
 }
 const [h,s]=x[key];$('head').textContent=f(h,o);$('sub').textContent=f(s,o);$('disc').className='disc '+cls;
 if(S){
  $('sig').textContent=x.sigv[S.bars];$('bars').innerHTML=bars(S.bars);
  $('dev').textContent=S.devices;
  $('viaRow').hidden=S.ov!='online';
  $('via').textContent=S.via=='ethernet'?x.eth:x.cell+(S.op?' - '+S.op:'')+(S.tech?' '+S.tech:'');
  const fixing=S.fixing>0&&S.ov!='online';
  $('fix').disabled=fixing||restarting;$('fix').textContent=fixing?x.fixing_b:x.fix;
  $('note').textContent=(S.ov=='offline'&&S.offlineMin>=2&&!fixing)?f(x.offlineFor,{n:S.offlineMin}):'';
  if(S.helper&&S.helperPhone){$('help').hidden=false;$('help').innerHTML='<a href="tel:'+S.helperPhone.replace(/[^+\d]/g,'')+'"></a>';$('help').firstChild.textContent=f(x.help,{name:S.helper})}
  else $('help').hidden=true;
 }else{$('fix').textContent=x.fix}
}
let S0={ssid:''};
async function tick(){
 try{
  const r=await fetch('/api/status',{cache:'no-store'});S=await r.json();S0=S;fails=0;
  if(restarting&&S.ov)restarting=0;
 }catch(e){fails++;S=null}
 render();
}
async function post(u){try{await fetch(u,{method:'POST'})}catch(e){}}
$('fix').onclick=async()=>{$('fix').disabled=true;await post('/api/fix');tick()};
$('rb').onclick=()=>{
 if(!armed){armed=setTimeout(()=>{armed=0;render()},5000);render();return}
 clearTimeout(armed);armed=0;restarting=Date.now();post('/api/reboot');render();
};
$('lang').onclick=()=>{L=(t()===T.he)?'en':'he';try{localStorage.setItem('lang',L)}catch(e){}render()};
render();tick();setInterval(tick,2500);
</script></body></html>)HTML";

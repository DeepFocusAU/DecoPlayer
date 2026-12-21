// Upload / delete / settings page served by the player. Fully self-contained:
// a phone on the player's hotspot has no internet, so no CDNs or web fonts.
#pragma once
#include <Arduino.h>

static const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>DecoPlayer</title>
<style>
:root{--bg:#f3f6f8;--card:#fff;--fg:#14202b;--mut:#5d6b78;--line:#d8e0e7;--acc:#0a7ea4;--acc-fg:#fff;--bad:#c62828;--ok:#1f8a4c;--bar:#e3eaf0}
@media(prefers-color-scheme:dark){:root{--bg:#0d141b;--card:#16212c;--fg:#e6edf3;--mut:#9aa8b5;--line:#283543;--acc:#2bb3dc;--acc-fg:#04141c;--bad:#ff6b6b;--ok:#4cc27f;--bar:#22303d}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;padding:16px}
main{max-width:640px;margin:0 auto;display:grid;gap:16px}
h1{margin:0;font-size:1.5rem}h2{margin:0 0 10px;font-size:1.05rem}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:16px}
.mut{color:var(--mut);font-size:.88rem}
.meter{height:8px;background:var(--bar);border-radius:4px;overflow:hidden;margin-top:6px}
.meter>i{display:block;height:100%;background:var(--acc)}
#drop{border:2px dashed var(--line);border-radius:10px;padding:22px;text-align:center;cursor:pointer}
#drop.on{border-color:var(--acc);background:var(--bar)}
button,.btn{font:inherit;border:0;border-radius:8px;padding:10px 16px;background:var(--acc);color:var(--acc-fg);font-weight:600;cursor:pointer}
button.ghost{background:transparent;color:var(--fg);border:1px solid var(--line)}
button.del{background:transparent;color:var(--bad);border:1px solid var(--line);padding:6px 12px}
a{color:var(--acc)}
a.dl{text-decoration:none;border:1px solid var(--line);border-radius:8px;padding:6px 12px;font-weight:600;white-space:nowrap}
button.del.sure{background:var(--bad);color:#fff;border-color:var(--bad)}
button:disabled{opacity:.5;cursor:default}
ul{list-style:none;margin:0;padding:0}
li{display:flex;align-items:center;gap:10px;padding:9px 0;border-bottom:1px solid var(--line)}
li:last-child{border-bottom:0}
.name{flex:1;min-width:0;overflow-wrap:anywhere}
.size{color:var(--mut);font-size:.85rem;white-space:nowrap;font-variant-numeric:tabular-nums}
.q .bar{height:6px;background:var(--bar);border-radius:3px;overflow:hidden;margin-top:4px}
.q .bar i{display:block;height:100%;width:0;background:var(--acc);transition:width .2s}
.q .st{font-size:.85rem}.ok{color:var(--ok)}.err{color:var(--bad)}
label{display:block;margin-top:10px;font-size:.9rem}
input[type=text],input[type=password]{width:100%;padding:9px;border:1px solid var(--line);border-radius:8px;background:var(--bg);color:var(--fg);font:inherit}
.row{display:flex;gap:16px;flex-wrap:wrap;margin-top:6px}
.row label{display:flex;gap:6px;align-items:center;margin:0}
#msg{min-height:1.4em}
</style></head><body><main>
<header><h1>DecoPlayer</h1><div class="mut" id="usage">Reading card&hellip;</div><div class="meter"><i id="meter" style="width:0"></i></div></header>

<section class="card">
<h2>Add MP3s</h2>
<div id="drop" tabindex="0">Tap to choose MP3 files<br><span class="mut">or drag them here</span></div>
<input type="file" id="pick" accept=".mp3,audio/mpeg" multiple hidden>
<ul class="q" id="queue"></ul>
</section>

<section class="card">
<h2>On the card <span class="mut" id="count"></span></h2>
<ul id="files"><li class="mut">Loading&hellip;</li></ul>
</section>

<details class="card"><summary><b>WiFi settings</b></summary>
<form id="set">
<div class="row">
<label><input type="radio" name="mode" value="home"> Home network</label>
<label><input type="radio" name="mode" value="hotspot"> Player hotspot</label>
</div>
<label for="ssid">Home network name (SSID)<input type="text" id="ssid" name="ssid" maxlength="32" autocomplete="off"></label>
<label for="wifiPass">Home network password <span class="mut">(blank = keep current)</span><input type="password" id="wifiPass" name="wifiPass" maxlength="63"></label>
<label for="apPass">Hotspot password <span class="mut">(8+ characters; hotspot name <span id="hsName"></span>)</span><input type="text" id="apPass" name="apPass" minlength="8" maxlength="63"></label>
<p class="mut">Changes apply the next time you start WiFi transfer on the player.</p>
<button type="submit">Save settings</button> <span id="msg" class="mut"></span>
</form></details>
<p class="mut">When finished, press SELECT on the player to turn WiFi off. New files appear in its list straight away.</p>
</main>
<script>
const $=s=>document.querySelector(s);
const fmt=b=>b>=1073741824?(b/1073741824).toFixed(1)+' GB':b>=1048576?(b/1048576).toFixed(1)+' MB':Math.max(1,Math.round(b/1024))+' KB';
const esc=s=>s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
let busy=false;

async function loadFiles(){
  try{
    const r=await fetch('/api/files');const d=await r.json();
    $('#usage').textContent=fmt(d.used)+' used of '+fmt(d.total)+' · '+fmt(d.total-d.used)+' free'+(d.signal?' · WiFi '+d.signal:'')+(d.version?' · Firmware '+d.version:'');
    $('#meter').style.width=(d.total?Math.round(d.used*100/d.total):0)+'%';
    d.files.sort((a,b)=>a.name.localeCompare(b.name,undefined,{numeric:true,sensitivity:'base'}));
    $('#count').textContent='('+d.files.length+')';
    const ul=$('#files');ul.innerHTML='';
    if(!d.files.length){ul.innerHTML='<li class="mut">No files yet</li>';return;}
    for(const f of d.files){
      const li=document.createElement('li');
      li.innerHTML='<span class="name">'+esc(f.name)+'</span><span class="size">'+fmt(f.size)+'</span>';
      const a=document.createElement('a');a.className='dl';a.textContent='Download';
      a.href='/api/download?name='+encodeURIComponent(f.name);a.download=f.name;
      const b=document.createElement('button');b.className='del';b.textContent='Delete';
      b.onclick=()=>del(f.name,b);li.append(a,b);ul.append(li);
    }
  }catch(e){$('#usage').textContent='Lost connection to the player. Is WiFi transfer still on?';}
}

// Two-step delete: first tap arms the button for 4 s, second tap deletes
async function del(name,b){
  if(!b.classList.contains('sure')){b.classList.add('sure');b.textContent='Tap to confirm';
    setTimeout(()=>{b.classList.remove('sure');b.textContent='Delete';},4000);return;}
  b.disabled=true;b.textContent='Deleting…';
  const r=await fetch('/api/delete',{method:'POST',body:new URLSearchParams({name})});
  if(!r.ok){b.disabled=false;b.textContent=await r.text();return;}
  loadFiles();
}

// Uploads go one at a time: the player has a single web worker and SD card
const pending=[];
function addFiles(list){
  for(const f of list){
    const li=document.createElement('li');
    li.innerHTML='<div class="name">'+esc(f.name)+' <span class="size">'+fmt(f.size)+'</span><div class="bar"><i></i></div></div><span class="st mut">Waiting</span>';
    $('#queue').append(li);
    if(!/\.mp3$/i.test(f.name)){li.querySelector('.st').textContent='Not an MP3';li.querySelector('.st').className='st err';continue;}
    pending.push({f,li});
  }
  if(!busy)next();
}
// A weak WiFi link can stall an upload and freeze the player until the
// connection closes, so abort when no data moves for STALL_MS and retry.
const STALL_MS=15000,FINISH_MS=60000,RETRIES=2;
function next(){
  const job=pending.shift();
  if(!job){busy=false;loadFiles();return;}
  busy=true;job.tries=job.tries||0;
  const st=job.li.querySelector('.st'),bar=job.li.querySelector('.bar i');
  const fd=new FormData();fd.append('file',job.f,job.f.name);
  const x=new XMLHttpRequest();
  let last=Date.now(),sent=false,stalled=false,t0=Date.now();
  const dog=setInterval(()=>{if(Date.now()-last>(sent?FINISH_MS:STALL_MS)){stalled=true;x.abort();}},1000);
  const done=()=>clearInterval(dog);
  const retry=why=>{done();
    if(job.tries++<RETRIES){st.textContent=why+', retrying';st.className='st mut';
      setTimeout(()=>{pending.unshift(job);next();},3000);}
    else{st.textContent=why+'. Move closer to the WiFi, then try again';st.className='st err';next();}};
  x.upload.onprogress=e=>{last=Date.now();if(e.lengthComputable){const p=Math.round(e.loaded*100/e.total);
    const s=(Date.now()-t0)/1000,kb=s>1?' · '+Math.round(e.loaded/1024/s)+' KB/s':'';
    bar.style.width=p+'%';st.textContent=p+'%'+kb;if(e.loaded>=e.total){sent=true;st.textContent='Saving…';}}};
  x.onload=()=>{done();if(x.status==200){bar.style.width='100%';st.textContent='Done';st.className='st ok';next();}
    else if(x.status==0)retry('Connection lost');
    else{st.textContent=x.responseText||'Failed';st.className='st err';next();}};
  x.onerror=()=>retry('Connection lost');
  x.onabort=()=>retry(stalled?'Stalled':'Stopped');
  x.open('POST','/api/upload');x.send(fd);st.textContent='0%';
}
const drop=$('#drop'),pick=$('#pick');
drop.onclick=()=>pick.click();
drop.onkeydown=e=>{if(e.key=='Enter'||e.key==' ')pick.click();};
pick.onchange=()=>{addFiles(pick.files);pick.value='';};
['dragenter','dragover'].forEach(t=>drop.addEventListener(t,e=>{e.preventDefault();drop.classList.add('on');}));
['dragleave','drop'].forEach(t=>drop.addEventListener(t,e=>{e.preventDefault();drop.classList.remove('on');}));
drop.addEventListener('drop',e=>addFiles(e.dataTransfer.files));

async function loadSettings(){
  const d=await (await fetch('/api/settings')).json();
  document.querySelector('input[name=mode][value='+d.mode+']').checked=true;
  $('#ssid').value=d.ssid;$('#apPass').value=d.apPass;$('#hsName').textContent=d.hotspot;
}
$('#set').onsubmit=async e=>{
  e.preventDefault();
  const r=await fetch('/api/settings',{method:'POST',body:new URLSearchParams(new FormData($('#set')))});
  $('#msg').textContent=await r.text();$('#wifiPass').value='';
};
loadFiles();loadSettings().catch(()=>{});
</script></body></html>)HTML";

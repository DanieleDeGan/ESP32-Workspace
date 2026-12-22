#pragma once

// ============================================================
//  GENERATO DA www/gen_page.py - NON MODIFICARE A MANO.
//  La sorgente e' www/segnale.html: si modifica quella e si
//  rilancia  python www/gen_page.py segnale  prima di ricompilare.
//  (16461 byte di pagina, serviti su /segnale)
// ============================================================

static const char SEGNALE_PAGE[] PROGMEM = R"SEGNALEPAGE(
<!doctype html><html lang="it"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="dark"><title>MeteoHub-S3 &mdash; Segnale</title><style>
 :root{--bg:#0e0e10;--card:#1a1a1d;--bordo:#2e2e33;--txt:#ececee;--dim:#8e8e96;
  --acc:#3987e5;--ok:#3fb950;--warn:#e5a13a;--bad:#e05252;--sig:#79c0ff}
 *{box-sizing:border-box}
 [hidden]{display:none!important}
 body{font-family:system-ui,-apple-system,Segoe UI,Arial,sans-serif;background:var(--bg);
  color:var(--txt);margin:0;padding:14px}
 .wrap{max-width:1100px;margin:0 auto}
 h1{font-size:1.15rem;margin:.2rem 0 .3rem}
 h2{font-size:.95rem;margin:0 0 .6rem;font-weight:600}
 .sub{color:var(--dim);font-size:.85rem;line-height:1.5;margin-bottom:1rem}
 .card{background:var(--card);border:1px solid var(--bordo);border-radius:12px;
  padding:13px 15px;margin-bottom:10px}
 .barra{display:flex;gap:.5rem;flex-wrap:wrap;align-items:center;margin-bottom:1rem}
 select,button{background:#22222a;color:var(--txt);border:1px solid var(--bordo);
  border-radius:8px;padding:6px 10px;font-size:.85rem;font-family:inherit}
 button{cursor:pointer} button:hover{border-color:var(--acc)}
 label{color:var(--dim);font-size:.85rem;display:flex;align-items:center;gap:.35rem}
 .rec{display:flex;gap:.8rem;flex-wrap:wrap}
 .rq{flex:1 1 150px;background:#15151a;border:1px solid var(--bordo);border-radius:10px;padding:9px 11px}
 .rq .k{color:var(--dim);font-size:.72rem;text-transform:uppercase;letter-spacing:.04em}
 .rq .v{font-size:1.25rem;font-weight:650;margin-top:2px}
 .rq .d{color:var(--dim);font-size:.75rem;margin-top:1px;line-height:1.35}
 table{border-collapse:collapse;width:100%;font-size:.8rem}
 th,td{padding:4px 7px;text-align:right;border-bottom:1px solid #26262b;white-space:nowrap}
 th{color:var(--dim);font-weight:600;background:var(--card)}
 td:first-child,th:first-child{text-align:left}
 .tw{overflow-x:auto}
 .ok{color:var(--ok)} .warn{color:var(--warn)} .bad{color:var(--bad)}
 .avv{background:#3a2a1e;border:1px solid #5a4128;color:#e5a13a;border-radius:10px;
  padding:9px 12px;font-size:.82rem;line-height:1.5;margin-bottom:10px}
 .err{background:#3a1e1e;border-color:#5a2828;color:#e08a8a}
 .info{background:#1a2a33;border-color:#284a5a;color:#79c0ff}
 svg{display:block;width:100%;height:auto}
 .lg{color:var(--dim);font-size:.75rem;margin-top:.4rem;line-height:1.6}
 .lg b{color:var(--txt);font-weight:600}
 .bar{display:inline-block;height:8px;border-radius:4px;background:var(--sig);vertical-align:middle}
 nav{margin:1.6rem 0 .5rem;display:flex;flex-wrap:wrap;gap:.4rem 1rem;font-size:.85rem}
 a{color:var(--acc);text-decoration:none}
 .note{font-size:.82rem;line-height:1.65;color:var(--dim)}
 .note b{color:var(--txt)}
 .note li{margin-bottom:.35rem}
</style></head><body><div class="wrap">
<h1>Segnale <span id="fw" class="sub"></span></h1>
<p class="sub">Con che forza l&rsquo;hub sente ogni nodo, e quanto margine resta prima che i
pacchetti comincino a perdersi. I numeri vengono dall&rsquo;<b>ascolto della radio</b>
(<code>/api/nodi</code>: l&rsquo;ultimo frame e la media dall&rsquo;accensione dell&rsquo;hub) e dalla
colonna <code>rssi_dbm</code> del CSV di ogni nodo (<code>/api/nodi/serie</code> con <code>v=4</code>),
che esiste dalla <b>v105 (22 dicembre 2026)</b>: prima di allora non c&rsquo;&egrave; storia da mostrare.</p>

<div id="msg"></div>

<section class="card">
 <h2>Tutti i nodi <span class="sub" id="qTutti" style="margin:0"></span></h2>
 <div class="tw"><table id="tutti">
  <thead><tr><th>nodo</th><th>adesso</th><th>media</th><th>giudizio</th>
   <th>peggiore da ieri</th><th>margine</th><th>persi</th></tr></thead>
  <tbody><tr><td colspan="7" class="sub">lettura&hellip;</td></tr></tbody></table></div>
 <div class="lg">Il <b>margine</b> &egrave; quanti dB il momento peggiore da ieri resta sopra
  <b>&minus;90 dBm</b>, dove i pacchetti cominciano a perdersi.
  <span class="ok">Verde</span> da 20 dB in su, <span class="warn">arancione</span> fra 10 e 20,
  <span class="bad">rosso</span> sotto 10. I <b>persi</b> contano da quando l&rsquo;hub &egrave; acceso.</div>
</section>

<div class="barra">
 <label>nodo <select id="nodo"></select></label>
 <label>periodo <select id="giorni">
   <option value="2">ultimi 2 giorni</option>
   <option value="7" selected>ultimi 7 giorni</option>
   <option value="14">ultimi 14 giorni</option>
 </select></label>
 <button id="bRic">ricarica</button>
 <span class="sub" id="agg" style="margin:0"></span>
</div>

<section class="card">
 <h2>Adesso <span class="sub" id="qAdesso" style="margin:0"></span></h2>
 <div class="rec" id="adesso"><div class="sub">lettura&hellip;</div></div>
</section>

<section class="card">
 <h2>La curva del segnale <span class="sub" id="qCurva" style="margin:0"></span></h2>
 <div id="graf"><div class="sub">lettura&hellip;</div></div>
 <div class="lg" id="grafLg"></div>
</section>

<section class="card">
 <h2>Giorno per giorno <span class="sub" id="qTab" style="margin:0"></span></h2>
 <div class="tw"><table id="tab">
  <thead><tr><th>giorno</th><th>media</th><th>minimo</th><th>massimo</th>
   <th>escursione</th><th>margine</th></tr></thead>
  <tbody></tbody></table></div>
 <div class="lg">L&rsquo;<b>escursione</b> &egrave; massimo meno minimo: un nodo fermo che varia di
  20 dB nella giornata vuol dire che qualcosa si mette in mezzo a certe ore (porte, persone,
  umidit&agrave;), e il posto &egrave; meno buono di quanto dice la media.</div>
</section>

<section class="card note">
 <h2>Come leggerla</h2>
 <ul>
  <li>Il segnale si misura in <b>dBm</b>, numeri negativi: pi&ugrave; vicino a zero &egrave; pi&ugrave; forte.
   Ogni 10 dB in meno sono dieci volte meno potenza. Le soglie del giudizio sono quelle di
   <a href="/nodi">/nodi</a>: <b>ottimo</b> da &minus;60 in su, <b>buono</b> fino a &minus;70,
   <b>discreto</b> fino a &minus;80, sotto <b>debole</b>.</li>
  <li>Il <b>limite di &minus;90 dBm</b> &egrave; pratico, non da datasheet: la radio riceve ancora pi&ugrave;
   in basso, ma l&igrave; basta una persona che passa per perdere un pacchetto. Il 14/12 un nodo
   montato senza antenna, sentito a &minus;97, ne ha persi undici.</li>
  <li>L&rsquo;hub misura <b>come sente lui il nodo</b>, non come il nodo sente l&rsquo;hub. Di solito le due
   direzioni si somigliano, ed &egrave; comunque quella da cui passano i dati.</li>
  <li>Il valore nel CSV &egrave; quello dell&rsquo;ultimo frame sentito da quel nodo nei 10 secondi prima
   del dato; se la radio non l&rsquo;ha sentito in tempo il campo resta vuoto, che nel grafico &egrave;
   un buco e non un segnale nullo.</li>
 </ul>
</section>

<nav>
 <a href="/">Nodi</a><a href="/pannello">Pannello</a><a href="/analisi">Analisi</a>
 <a href="/batteria">Batteria</a><a href="/segnale">Segnale</a>
 <a href="/immagini">Immagini</a><a href="/api">API</a><a href="/pagine">Pagine</a>
 <a href="/update">Aggiornamento</a>
</nav>
</div>
<script>
// =====================================================================
//  /segnale - la portata di ogni nodo (v105, voce 50)
//
//  Stessa regola di /batteria: un numero che non c'e' si scrive con un
//  trattino, mai zero. Uno 0 dBm sarebbe un segnale fortissimo che nessuno
//  ha misurato.
// =====================================================================
const $=x=>document.getElementById(x);
const esc=x=>String(x==null?'':x).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const VUOTO='—', LIMITE=-90;
const dbm=v=>v==null||!isFinite(v)?VUOTO:Math.round(v)+' <span class="sub">dBm</span>';
const giudizio=v=>v==null||!isFinite(v)?VUOTO:v>=-60?'ottimo':v>=-70?'buono':v>=-80?'discreto':'debole';
const clsG=v=>v==null||!isFinite(v)?'':v>=-70?'ok':v>=-80?'warn':'bad';
const margine=v=>v==null||!isFinite(v)?null:Math.round(v-LIMITE);
const clsM=m=>m==null?'':m>=20?'ok':m>=10?'warn':'bad';
const txtM=m=>m==null?VUOTO:(m>=0?'+':'')+m+' dB';

let NODI=[], NODO=null, STATO=null;

async function chiedi(u){
 const r=await fetch(u,{cache:'no-store'});
 if(!r.ok) throw new Error(r.status+' '+(await r.text()).slice(0,120));
 return r.json();
}
function avviso(t,cls){ $('msg').innerHTML=t?'<div class="avv '+(cls||'')+'">'+t+'</div>':''; }
function q(id,t){ $(id).textContent=t||''; }
const rq=(k,v,d,c)=>'<div class="rq"><div class="k">'+k+'</div><div class="v'+(c?' '+c:'')+'">'+v+
 '</div>'+(d?'<div class="d">'+d+'</div>':'')+'</div>';

const oggiISO=()=>(STATO&&STATO.ora)?STATO.ora.slice(0,10):new Date().toISOString().slice(0,10);
function giornoMeno(iso,n){ const d=new Date(iso+'T12:00:00'); d.setDate(d.getDate()-n);
 return d.getFullYear()+'-'+String(d.getMonth()+1).padStart(2,'0')+'-'+String(d.getDate()).padStart(2,'0'); }
const serie=(nome,da,a,punti)=>chiedi('/api/nodi/serie?nodo='+encodeURIComponent(nome)+
 '&da='+da+'&a='+a+'&v=4&punti='+punti);
// Un cesto all'ora, raggruppati per giorno qui. Non si puo' chiedere un cesto
// per giorno: il firmware alza `punti` almeno a 10, e con sette giorni i cesti
// scavalcherebbero la mezzanotte.
async function perGiorno(nome,gg,oggi){
 const S=await serie(nome,giornoMeno(oggi,gg-1),oggi,gg*24), out=[];
 for(let k=0;k<gg;k++){
  const c=S.s.slice(k*24,k*24+24).filter(x=>x);
  out.push(c.length?[c.reduce((a,x)=>a+x[0],0)/c.length,Math.min(...c.map(x=>x[1])),Math.max(...c.map(x=>x[2]))]:null);
 }
 return out;   // indice 0 = il giorno piu' vecchio
}

async function caricaTutto(){
 avviso('');
 try{ STATO=await chiedi('/api/stato'); $('fw').textContent=STATO.fw+' · '+STATO.ora; }catch(e){}
 let d;
 try{ d=await chiedi('/api/nodi'); }
 catch(e){ avviso('Non riesco a leggere <code>/api/nodi</code>: '+esc(e.message),'err'); return; }
 NODI=d.nodi||[];
 if(!NODI.length){ avviso('Nessun nodo associato all’hub.','info');
  $('tutti').tBodies[0].innerHTML='<tr><td colspan="7">'+VUOTO+'</td></tr>'; return; }

 const sel=$('nodo'), prima=sel.value;
 sel.innerHTML=NODI.map(n=>'<option>'+esc(n.nome)+'</option>').join('');
 if(prima&&NODI.some(n=>n.nome===prima)) sel.value=prima;
 NODO=NODI.find(n=>n.nome===sel.value)||NODI[0];
 $('agg').textContent='letto alle '+new Date().toLocaleTimeString();

 renderAdesso();
 await caricaTutti();
 await caricaCurva();
 await caricaGiorni();
}

// Una riga per nodo. Il peggiore viene dalla serie di ieri e oggi in un
// cesto solo: due giorni di CSV per nodo, letti uno dopo l'altro (mai in
// parallelo: il server della scheda e' sincrono).
async function caricaTutti(){
 const oggi=oggiISO(), ieri=giornoMeno(oggi,1);
 q('qTutti','· peggiore e margine su '+ieri+' e '+oggi);
 const righe=[];
 for(const n of NODI){
  let peg=null;
  try{ const g=(await perGiorno(n.nome,2,oggi)).filter(x=>x); if(g.length) peg=Math.min(...g.map(x=>x[1])); }catch(e){}
  const m=margine(peg);
  righe.push('<tr><td>'+esc(n.nome)+'</td><td>'+dbm(n.rssi)+'</td><td>'+dbm(n.rssi_medio)+
   '</td><td class="'+clsG(n.rssi_medio)+'">'+giudizio(n.rssi_medio)+'</td><td>'+dbm(peg)+
   '</td><td class="'+clsM(m)+'">'+txtM(m)+'</td><td>'+(n.persi==null?VUOTO:n.persi)+
   ' <span class="sub">su '+(n.pacchetti==null?VUOTO:n.pacchetti)+'</span></td></tr>');
 }
 $('tutti').tBodies[0].innerHTML=righe.join('');
}

function renderAdesso(){
 const n=NODO; if(!n) return;
 q('qAdesso', n.rssi!=null ? '· ultimo frame '+(n.rssi_eta_s==null?'':n.rssi_eta_s+' s fa')
                          : '· nessun frame sentito da questo avvio dell’hub');
 const m=margine(n.rssi_medio);
 $('adesso').innerHTML=
  rq('ultimo frame', dbm(n.rssi), 'il pacchetto più recente sentito dalla radio')+
  rq('media', dbm(n.rssi_medio), (n.rssi_campioni||0)+' frame da quando l’hub è acceso')+
  rq('giudizio', giudizio(n.rssi_medio), 'sulla media, soglie di /nodi', clsG(n.rssi_medio))+
  rq('margine sulla media', txtM(m), 'sopra il limite di '+LIMITE+' dBm', clsM(m))+
  rq('pacchetti persi', n.persi==null?VUOTO:String(n.persi),
     'su '+(n.pacchetti==null?VUOTO:n.pacchetti)+' da quando l’hub è acceso', n.persi>0?'warn':'');
}

const W=920,H=260,ML=46,MR=14,MT=14,MB=28;
const px=(i,n)=>ML+(n<2?(W-ML-MR)/2:i*(W-ML-MR)/(n-1));
const py=(v,s)=>MT+(H-MT-MB)*(1-(v-s.lo)/(s.hi-s.lo));

async function caricaCurva(){
 const gg=parseInt($('giorni').value,10), oggi=oggiISO(), da=giornoMeno(oggi,gg-1);
 let S;
 try{ S=await serie(NODO.nome,da,oggi,240); }
 catch(e){ $('graf').innerHTML='<p class="lg">'+esc(e.message)+'</p>'; return; }
 const pieni=[]; S.s.forEach((c,i)=>{ if(c) pieni.push([i,c[0],c[1],c[2]]); });
 q('qCurva','· '+da+' → '+oggi);
 if(pieni.length<2){
  $('graf').innerHTML='<p class="lg">Meno di due punti con il segnale in questo periodo: la colonna '+
   '<code>rssi_dbm</code> c’è dalla v105, e si riempie da lì in avanti.</p>';
  $('grafLg').textContent=''; return;
 }
 // La scala tiene sempre dentro le soglie vicine ai dati e il limite: senza,
 // un nodo stabile a -55 sembrerebbe ballare su tutto il grafico.
 const vals=[]; pieni.forEach(p=>vals.push(p[2],p[3]));
 let lo=Math.min(...vals,LIMITE), hi=Math.max(...vals,-50);
 const s={lo:lo-3,hi:hi+3}, n=S.punti;

 let area='',linea='',giu=true;
 pieni.forEach(p=>{ area+=(area?' L':'M')+px(p[0],n).toFixed(1)+' '+py(p[3],s).toFixed(1); });
 for(let k=pieni.length-1;k>=0;k--) area+=' L'+px(pieni[k][0],n).toFixed(1)+' '+py(pieni[k][2],s).toFixed(1);
 area+=' Z';
 S.s.forEach((c,i)=>{ if(!c){giu=true;return;}
  linea+=(giu?'M':' L')+px(i,n).toFixed(1)+' '+py(c[0],s).toFixed(1); giu=false; });

 let g='';
 for(let v=Math.ceil(s.lo/10)*10; v<=s.hi; v+=10){
  const y=py(v,s);
  g+='<line x1="'+ML+'" y1="'+y.toFixed(1)+'" x2="'+(W-MR)+'" y2="'+y.toFixed(1)+'" stroke="#26262b"/>'+
     '<text x="'+(ML-6)+'" y="'+(y+3.5).toFixed(1)+'" fill="#8e8e96" font-size="10" text-anchor="end">'+v+'</text>';
 }
 [[-60,'ottimo sopra'],[-70,'buono sopra'],[-80,'discreto sopra'],[LIMITE,'limite delle perdite']].forEach(([v,t])=>{
  if(v<s.lo||v>s.hi) return; const y=py(v,s), r=v===LIMITE;
  g+='<line x1="'+ML+'" y1="'+y.toFixed(1)+'" x2="'+(W-MR)+'" y2="'+y.toFixed(1)+'" stroke="'+(r?'#e05252':'#3a3a42')+
     '" stroke-dasharray="4 4"/><text x="'+(W-MR-4)+'" y="'+(y-4).toFixed(1)+'" fill="'+(r?'#e05252':'#6e6e78')+
     '" font-size="10" text-anchor="end">'+t+' '+v+'</text>';
 });
 const passo=Math.max(1,Math.ceil(n/8));
 for(let i=0;i<n;i+=passo){
  const d=new Date((S.t0+i*S.passo)*1000);
  g+='<text x="'+px(i,n).toFixed(1)+'" y="'+(H-8)+'" fill="#8e8e96" font-size="10" text-anchor="middle">'+
     d.getDate()+'/'+(d.getMonth()+1)+' '+String(d.getHours()).padStart(2,'0')+'</text>';
 }
 $('graf').innerHTML='<svg viewBox="0 0 '+W+' '+H+'" preserveAspectRatio="none">'+g+
  '<path d="'+area+'" fill="#79c0ff" fill-opacity=".16"/>'+
  '<path d="'+linea+'" fill="none" stroke="#79c0ff" stroke-width="2"/></svg>';
 const minimo=Math.min(...pieni.map(p=>p[2]));
 $('grafLg').innerHTML='La banda chiara è <b>minimo e massimo</b> di ogni tratto, la linea la <b>media</b>. '+
  'Il momento peggiore del periodo è <b>'+Math.round(minimo)+' dBm</b>, cioè '+txtM(margine(minimo))+
  ' sopra il limite. I buchi restano buchi: dove manca il segnale nel CSV la linea si interrompe.';
}

// Giorno per giorno: cesti orari raggruppati per giorno (perGiorno).
async function caricaGiorni(){
 const gg=parseInt($('giorni').value,10), oggi=oggiISO();
 const tb=$('tab').tBodies[0];
 let G;
 try{ G=await perGiorno(NODO.nome,gg,oggi); }
 catch(e){ tb.innerHTML='<tr><td colspan="6">'+esc(e.message)+'</td></tr>'; return; }
 q('qTab','· '+NODO.nome);
 const righe=[];
 for(let i=G.length-1;i>=0;i--){
  const c=G[i], g=giornoMeno(oggi,G.length-1-i);
  if(!c){ righe.push('<tr><td>'+g+'</td><td colspan="5" class="sub">nessun segnale registrato</td></tr>'); continue; }
  const m=margine(c[1]), esc_=c[2]-c[1];
  righe.push('<tr><td>'+g+(g===oggi?' <span class="sub">(in corso)</span>':'')+'</td><td>'+Math.round(c[0])+
   '</td><td>'+Math.round(c[1])+'</td><td>'+Math.round(c[2])+'</td><td>'+
   '<span class="bar" style="width:'+Math.min(80,Math.round(esc_*3))+'px"></span> '+Math.round(esc_)+' dB</td>'+
   '<td class="'+clsM(m)+'">'+txtM(m)+'</td></tr>');
 }
 tb.innerHTML=righe.join('');
}

$('nodo').onchange=async()=>{ NODO=NODI.find(n=>n.nome===$('nodo').value)||NODO;
 renderAdesso(); await caricaCurva(); await caricaGiorni(); };
$('giorni').onchange=async()=>{ await caricaCurva(); await caricaGiorni(); };
$('bRic').onclick=()=>caricaTutto();
caricaTutto();
</script></body></html>

)SEGNALEPAGE";

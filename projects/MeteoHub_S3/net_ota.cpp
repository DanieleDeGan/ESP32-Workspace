#include "net_ota.h"
#include "net_cfg.h"     // le credenziali: in NVS da v84, non piu' in secrets.h
#include "variante.h"    // PORTALE_AP_PASS
#include "web_ui.h"      // app_evento(): il diario

#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <DNSServer.h>

// ---------------------------------------------------------------------
//  Stato interno
// ---------------------------------------------------------------------
static WebServer         server(80);
static ota_progress_cb_t s_progressCb          = nullptr;
static bool              s_webUpdateAuthorized = false;
static char              s_msg[24];

// Vero mentre un OTA (Arduino o web) sta scrivendo la partizione: il
// watchdog WiFi sotto non deve toccare la connessione in quella finestra.
static bool s_updateInProgress = false;

void net_setOtaProgressCb(ota_progress_cb_t cb) { s_progressCb = cb; }

bool    net_isConnected() { return WiFi.status() == WL_CONNECTED; }
String  net_ip()          { return WiFi.localIP().toString(); }
int     net_rssi()        { return WiFi.RSSI(); }
uint8_t net_channel()     { return WiFi.channel(); }

WebServer& net_server()   { return server; }

bool net_webAuthOk() {
  if (cfg_web_user()[0] == '\0') return true;      // auth disattivata
  return server.authenticate(cfg_web_user(), cfg_web_pass());
}
const char* net_hostname() { return cfg_host(); }

// ---------------------------------------------------------------------
//  Pagina /update (form di upload, self-contained, nessuna CDN)
// ---------------------------------------------------------------------
static const char UPDATE_PAGE[] PROGMEM = R"HTML(
<!doctype html><html lang="it"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MeteoHub &mdash; firmware</title><style>
 body{font-family:system-ui,Arial,sans-serif;background:#111;color:#eee;margin:0;padding:2rem;display:flex;justify-content:center}
 .card{max-width:420px;width:100%;background:#1c1c1c;border:1px solid #333;border-radius:12px;padding:1.5rem}
 h1{font-size:1.05rem;margin:0 0 1rem}
 input[type=file]{width:100%;margin:.5rem 0 1rem;color:#ccc}
 button{width:100%;padding:.7rem;border:0;border-radius:8px;background:#3b82f6;color:#fff;font-size:1rem;cursor:pointer}
 button:disabled{background:#555}
 progress{width:100%;height:1rem;margin-top:1rem}
 .muted{color:#8a8a8a;font-size:.8rem;margin-top:1rem;line-height:1.4}
 a{color:#3b82f6}
</style></head><body><div class="card">
 <h1>Aggiornamento firmware &mdash; hub della stazione meteo</h1>
 <form id="f"><input type="file" name="update" accept=".bin" required>
 <button type="submit" id="b">Carica e aggiorna</button>
 <progress id="p" value="0" max="100" hidden></progress></form>
 <p class="muted" id="s">Seleziona il .bin generato da Arduino IDE:
 <br>Sketch &gt; Export Compiled Binary, poi prendi il file <code>*.ino.bin</code>.
 </p>
 <h1 style="margin-top:1.6rem">Aggiornamento automatico</h1>
 <div id="ag" class="muted" style="font-size:.88rem;color:#ccc">lettura&hellip;</div>
 <label class="muted" style="display:block;margin-top:.8rem">Cosa fa quando esce una versione nuova
  <select id="modo" style="width:100%;padding:.55rem;margin-top:.3rem;background:#111;color:#eee;border:1px solid #444;border-radius:8px">
   <option value="spento">niente (spento)</option><option value="avvisa">solo avvisa</option><option value="notte">installa da solo di notte</option>
  </select></label>
 <button id="bc" type="button" style="margin-top:.8rem;background:#333">Controlla adesso</button>
 <button id="bi" type="button" style="margin-top:.5rem" disabled>Installa adesso</button>
 <p class="muted"><a href="/">nodi</a> &mdash; <a href="/pannello">pannello e messaggi</a> &mdash; <a href="/analisi">analisi</a> &mdash; <a href="/batteria">batteria</a> &mdash; <a href="/segnale">segnale</a> &mdash; <a href="/immagini">componi immagine</a> &mdash; <a href="/pagine">pagine</a> &mdash; <a href="/api">API</a> &mdash; <a href="/update">aggiornamento firmware</a></p>
<script>
const f=document.getElementById('f'),b=document.getElementById('b'),p=document.getElementById('p'),s=document.getElementById('s');
f.addEventListener('submit',e=>{e.preventDefault();const fd=new FormData(f),x=new XMLHttpRequest();
 x.open('POST','/update');p.hidden=false;b.disabled=true;
 x.upload.onprogress=ev=>{if(ev.lengthComputable){const pc=Math.round(ev.loaded/ev.total*100);p.value=pc;s.textContent='Caricamento '+pc+'%';}};
 x.onload=()=>{s.textContent=(x.status==200)?'OK! La scheda si riavvia...':('Errore: '+x.responseText);};
 x.onerror=()=>{s.textContent='Errore di rete';b.disabled=false;};
 x.send(fd);});
const A=x=>document.getElementById(x);
const escA=x=>String(x==null?'':x).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
function ag(){fetch('/api/aggiorna',{cache:'no-store'}).then(r=>r.json()).then(d=>{
 let h='Questa scheda: <b>'+escA(d.versione)+'</b> ('+escA(d.variante)+')'+(d.da_verificare?' <b style="color:#e8a33d">da confermare</b>':'')+
  '<br>'+escA(d.esito)+(d.ultimo_controllo?' <span style="color:#888">&middot; controllato '+escA(d.ultimo_controllo)+'</span>':'');
 if(d.esito_installazione) h+='<br>Ultima installazione: '+escA(d.esito_installazione);
 if(d.modo==='notte') h+='<br><span style="color:#888">di notte installa verso le '+d.ora_notte+':00; controlla ogni '+d.ogni_h+' ore</span>';
 A('ag').innerHTML=h; A('modo').value=d.modo; A('bi').disabled=!d.disponibile||d.da_verificare;
 A('bi').textContent=d.disponibile?'Installa adesso '+d.disponibile.versione:'Installa adesso';
}).catch(()=>{A('ag').textContent='stato non leggibile';});}
function post(u){return fetch(u,{method:'POST'}).then(r=>r.text().then(t=>{if(!r.ok)A('ag').innerHTML='<span style="color:#ef6464">'+escA(t)+'</span>';}));}
A('modo').onchange=()=>post('/api/aggiorna?modo='+A('modo').value).then(ag);
A('bc').onclick=()=>{A('ag').textContent='controllo in corso\u2026';post('/api/aggiorna/controlla').then(()=>setTimeout(ag,4000));};
A('bi').onclick=()=>{if(!confirm('Scaricare e installare? La scheda si riavvia da sola.'))return;
 post('/api/aggiorna/installa').then(()=>{A('ag').textContent='Scarico e installo: la scheda si riavvia da sola fra circa un minuto.';});};
ag(); setInterval(ag,10000);
</script></div></body></html>
)HTML";

// ---------------------------------------------------------------------
//  Handler web
// ---------------------------------------------------------------------
static void handleUpdatePage() {
  if (!net_webAuthOk()) { server.requestAuthentication(); return; }
  server.send_P(200, "text/html", UPDATE_PAGE);
}

// Fine dell'upload: risposta e (se ok) reboot.
static void handleUpdateDone() {
  if (!s_webUpdateAuthorized) { server.requestAuthentication(); return; }
  bool ok = !Update.hasError();
  server.sendHeader("Connection", "close");
  server.send(ok ? 200 : 500, "text/plain", ok ? "OK" : "Aggiornamento fallito");
  if (ok) { delay(300); ESP.restart(); }
}

// Ricezione del file a blocchi -> scrittura su partizione OTA.
static void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START:
      s_webUpdateAuthorized = net_webAuthOk();
      if (!s_webUpdateAuthorized) return;
      s_updateInProgress = true;
      Serial.printf("[WebOTA] Start: %s\n", up.filename.c_str());
      if (s_progressCb) s_progressCb(-1, "Web OTA...");
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
      break;

    case UPLOAD_FILE_WRITE:
      if (!s_webUpdateAuthorized) return;
      if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
      if (s_progressCb) {
        snprintf(s_msg, sizeof(s_msg), "Web OTA %uKB", (unsigned)(Update.progress() / 1024));
        s_progressCb(-1, s_msg);
      }
      break;

    case UPLOAD_FILE_END:
      if (!s_webUpdateAuthorized) return;
      if (Update.end(true)) {
        Serial.printf("[WebOTA] OK: %u byte\n", up.totalSize);
        if (s_progressCb) s_progressCb(100, "Completato");
      } else {
        Update.printError(Serial);
      }
      s_updateInProgress = false;
      break;

    case UPLOAD_FILE_ABORTED:
      // Update.abort() NON e' opzionale: senza, l'oggetto Update resta
      // "in corso" per sempre dopo un upload interrotto, e OGNI tentativo
      // successivo fallisce in silenzio - begin() torna false, le write()
      // non scrivono niente e end() da' errore, quindi la pagina risponde
      // 500 "Aggiornamento fallito" anche con un file perfettamente valido.
      // L'unico modo di uscirne sarebbe riavviare la scheda, che e'
      // esattamente cio' che via rete non si puo' fare. Trovato sul serio
      // il 2026-08-23 su MeteoNode_C3: un primo upload caduto a meta' ha
      // reso il nodo impossibile da aggiornare via rete.
      s_updateInProgress = false;
      Update.abort();
      break;

    default:
      break;
  }
}

// ---------------------------------------------------------------------
//  Setup
// ---------------------------------------------------------------------
static void wifiConnectBlocking(uint32_t timeoutMs) {
  WiFi.mode(WIFI_STA);
  // Il power-save del WiFi (modem-sleep) su alcuni router causa disconnessioni
  // a raffica con "Reason: 2 - AUTH_EXPIRE" subito dopo l'associazione: il
  // radio si riaddormenta durante lo scambio di autenticazione e l'AP lo
  // considera scaduto. Disabilitarlo e' la correzione standard per l'ESP32
  // in modalita' stazione (costa qualche mA in piu', irrilevante per un nodo
  // alimentato via USB).
  WiFi.setSleep(false);
  // Il fix del power-save da solo non e' bastato: l'AP disconnette la scheda
  // con "Reason: 2 - AUTH_EXPIRE" a intervalli fissi, che coi router alcuni
  // moduli WiFi ESP32 a piena potenza (19.5dBm) risolvono abbassando la
  // potenza TX. Se il problema e' altrove (impostazioni router), va
  // rialzata: 19.5dBm resta il default se questa riga si rimuove.
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.setHostname(cfg_host());
  WiFi.setAutoReconnect(true);
  // Senza credenziali non c'e' niente da aspettare: il portale lo apre
  // net_begin() subito dopo.
  if (!cfg_ha_wifi()) {
    Serial.println("[WiFi] Nessuna rete configurata: apro il portale.");
    return;
  }
  WiFi.begin(cfg_ssid(), cfg_pass());
  Serial.printf("[WiFi] Connessione a \"%s\"", cfg_ssid());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) {
    delay(250);
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[WiFi] Connesso. IP: %s  RSSI: %d dBm  canale: %u\n",
                  WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), (unsigned)WiFi.channel());
  } else {
    Serial.println("[WiFi] Timeout: continuo, ritento in background.");
  }
}

// ---------------------------------------------------------------------
//  Watchdog di riconnessione WiFi
//
//  WiFi.setAutoReconnect(true) copre le cadute brevi, ma su hardware reale
//  lo stack WiFi dell'ESP32 puo' restare "impantanato" dopo un'assenza
//  prolungata del router (riavvio, salto ISP) e non riprendersi da solo: e'
//  il sintomo osservato dopo l'uptime di 3 giorni di questo nodo. Watchdog
//  come rete di sicurezza in piu' sui tempi lunghi, non un sostituto.
// ---------------------------------------------------------------------
static constexpr uint32_t WIFI_RETRY_MS     = 30UL * 1000;    // giu' da 30s -> ritento
static constexpr uint32_t WIFI_HARDRESET_MS = 5UL * 60000;    // giu' da 5 min -> re-init completo
static constexpr uint32_t WIFI_REBOOT_MS    = 15UL * 60000;   // giu' da 15 min -> riavvio scheda

static uint32_t s_lastConnectedMs = 0;
static uint32_t s_lastRetryMs     = 0;

// ---------------------------------------------------------------------
//  Registro delle cadute (v83)
//
//  L'evento STA_DISCONNECTED arriva sul task degli eventi WiFi, non sul
//  loop(): li' si copiano solo numeri, sotto uno spinlock, e il racconto lo
//  scrive il loop() quando la connessione torna. Il 15/11/2026 il modem ha
//  fatto cadere tutto il 2,4 GHz alle 23:01 e l'unica traccia sul nodo a
//  muro era un contatore salito di uno: ne' ora, ne' durata, ne' motivo.
// ---------------------------------------------------------------------
static portMUX_TYPE       s_cadMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool      s_maiConnesso = true;   // falso dopo la prima connessione
static volatile bool      s_inCaduta    = false;
static NetCaduta          s_cadCorr     = {};
static NetCaduta          s_cadPronta   = {};
static volatile bool      s_cadHaPronta = false;
static volatile int8_t    s_rssiBuono   = 0;
static uint32_t           s_rssiLettoMs = 0;

static volatile uint8_t s_ultimoMotivo = 0;   // per la prova delle credenziali

static void onWifiDisconnesso(arduino_event_id_t, arduino_event_info_t info) {
  s_ultimoMotivo = info.wifi_sta_disconnected.reason;
  if (s_maiConnesso) return;   // il boot non e' una caduta
  const uint32_t ora = millis();
  portENTER_CRITICAL(&s_cadMux);
  if (!s_inCaduta) {
    s_inCaduta = true;
    s_cadCorr = {};
    s_cadCorr.inizioMs   = ora;
    s_cadCorr.motivo     = info.wifi_sta_disconnected.reason;
    s_cadCorr.rssiCaduta = info.wifi_sta_disconnected.rssi;
    s_cadCorr.rssiPrima  = s_rssiBuono;
  }
  s_cadCorr.motivoUltimo = info.wifi_sta_disconnected.reason;
  if (s_cadCorr.eventi < 0xFFFF) s_cadCorr.eventi++;
  portEXIT_CRITICAL(&s_cadMux);
}

// Dal loop(), a connessione buona: chiude una caduta in corso.
static void cadutaChiudi(uint32_t now) {
  portENTER_CRITICAL(&s_cadMux);
  if (s_inCaduta) {
    s_inCaduta = false;
    s_cadCorr.fineMs = now;
    if (s_cadHaPronta) {   // la precedente non e' ancora stata letta: si sommano
      s_cadPronta.fineMs = now;
      s_cadPronta.motivoUltimo = s_cadCorr.motivoUltimo;
      s_cadPronta.eventi += s_cadCorr.eventi;
    } else {
      s_cadPronta = s_cadCorr;
      s_cadHaPronta = true;
    }
  }
  portEXIT_CRITICAL(&s_cadMux);
}

bool net_caduta_pop(NetCaduta* out) {
  bool c = false;
  portENTER_CRITICAL(&s_cadMux);
  if (s_cadHaPronta) { *out = s_cadPronta; s_cadHaPronta = false; c = true; }
  portEXIT_CRITICAL(&s_cadMux);
  return c;
}

const char* net_motivo_nome(uint8_t reason) {
  // 209 lo manda il modem quando la sua scansione dei canali fallisce (vedi
  // il diario dal 17/11): il core 3.3.10 non lo conosce e da' "".
  if (reason == 209) return "SA_QUERY_TIMEOUT";
  return WiFi.disconnectReasonName((wifi_err_reason_t)reason);
}

// ---------------------------------------------------------------------
//  Il portale di configurazione (v84)
//
//  Una rete WiFi dell'hub stesso, "MeteoHub-XXXX" (le ultime cifre del MAC),
//  con password, e un DNS che risponde a qualunque nome con l'indirizzo
//  dell'hub: e' il "captive portal", cioe' il telefono che si collega apre
//  da solo la pagina /wifi invece di dire "nessuna connessione a internet".
//
//  Si apre: subito se non ci sono credenziali; dopo PORTALE_DOPO_MS senza
//  WiFi se ci sono (il router di casa e' cambiato, la password pure). Intanto
//  l'hub continua a provare la rete che conosce (modo AP+STA): se torna, il
//  portale si chiude da solo.
//
//  ESP-NOW non si ferma: i nodi trovano il canale dell'hub con la loro
//  ricerca, come quando il router cambia canale (Fase 9).
// ---------------------------------------------------------------------
static constexpr uint32_t PORTALE_DOPO_MS    = 3UL * 60000;   // WiFi assente -> portale
static constexpr uint32_t PORTALE_CHIUDI_MS  = 2UL * 60000;   // WiFi tornato -> chiudi dopo
static constexpr uint32_t PROVA_MS           = 40UL * 1000;   // credenziali nuove: quanto si aspetta

static DNSServer s_dns;
static bool      s_portale = false;
static char      s_apNome[24] = "";
static uint32_t  s_connessoDalMs = 0;   // per chiudere il portale con calma
static uint32_t  s_apertoFinoMs = 0;    // aperto a mano: resta aperto almeno fino a qui
static constexpr uint32_t PORTALE_MANO_MS = 10UL * 60000;

enum : uint8_t { PROVA_NESSUNA = 0, PROVA_CHIESTA, PROVA_IN_CORSO, PROVA_RIUSCITA, PROVA_FALLITA };
static uint8_t  s_prova        = PROVA_NESSUNA;
static uint32_t s_provaDa      = 0;
static char     s_provaSsid[33] = "";
static uint8_t  s_provaMotivo  = 0;     // reason dell'ultima disconnessione durante la prova

static void portaleApri(const char* perche) {
  if (s_portale) return;
  if (!s_apNome[0]) {
    uint8_t m[6]; WiFi.macAddress(m);
    snprintf(s_apNome, sizeof(s_apNome), "MeteoHub-%02X%02X", m[4], m[5]);
  }
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(s_apNome, PORTALE_AP_PASS);
  // Indirizzi e DNS DICHIARATI, non lasciati al default. Con la scheda anche
  // collegata al router (AP+STA) il DHCP del portale puo' annunciare come DNS
  // quello del router, irraggiungibile da questa rete: il telefono non
  // risolve niente, scrive "connesso senza Internet" e la pagina non si apre
  // mai -- mentre DNS e redirect dell'hub, misurati, funzionavano. Il quinto
  // argomento e' il DNS da offrire: l'hub stesso, dove risponde DNSServer.
  {
    const IPAddress ip(192, 168, 4, 1);
    WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0), IPAddress(0, 0, 0, 0), ip);
  }
  // L'indirizzo del portale annunciato dal DHCP (opzione 114, RFC 8910): e'
  // cio' che fa aprire la pagina DA SOLA ai telefoni recenti. Senza, si
  // contava solo sul DNS che risponde a tutto e sul redirect delle loro
  // richieste di prova, e provato il 2026-12-12 non bastava: la rete si
  // collegava e la pagina andava aperta a mano.
  WiFi.AP.enableDhcpCaptivePortal();
  s_dns.setErrorReplyCode(DNSReplyCode::NoError);
  s_dns.start(53, "*", WiFi.softAPIP());
  s_portale = true;
  Serial.printf("[portale] aperto (%s): rete \"%s\", http://%s/wifi\n", perche, s_apNome,
                WiFi.softAPIP().toString().c_str());
  app_evento("portale", perche);
}

static void portaleChiudi() {
  if (!s_portale) return;
  s_dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  s_portale = false;
  Serial.println("[portale] chiuso: il WiFi di casa funziona");
  app_evento("portale", "chiuso: il WiFi funziona");
}

static void portaleTick(uint32_t now) {
  if (!s_portale) { s_connessoDalMs = 0; return; }
  s_dns.processNextRequest();
  if (WiFi.status() == WL_CONNECTED && s_prova != PROVA_IN_CORSO) {
    if (!s_connessoDalMs) s_connessoDalMs = now;
    // Non subito: chi ha appena salvato deve poter leggere sul telefono che ha
    // funzionato, e con quale indirizzo ritrovare l'hub.
    // Aperto a mano (con il WiFi che funziona): la chiusura automatica
    // aspetta la scadenza, o chiuderebbe il portale prima che il telefono
    // abbia fatto in tempo a trovarlo.
    const bool aMano = s_apertoFinoMs && (int32_t)(now - s_apertoFinoMs) < 0;
    if (!aMano && now - s_connessoDalMs >= PORTALE_CHIUDI_MS && WiFi.softAPgetStationNum() == 0) {
      s_apertoFinoMs = 0;
      portaleChiudi();
    }
  } else {
    s_connessoDalMs = 0;
  }
}

// La prova delle credenziali nuove. Parte dal loop() e non dall'handler:
// chi le ha mandate dalla rete di casa deve ricevere la risposta PRIMA che
// l'hub si stacchi da quella rete.
static void provaTick(uint32_t now) {
  if (s_prova == PROVA_CHIESTA && now - s_provaDa >= 500) {
    strlcpy(s_provaSsid, cfg_ssid(), sizeof(s_provaSsid));
    s_ultimoMotivo = 0;
    WiFi.disconnect(false);
    delay(50);
    WiFi.begin(cfg_ssid(), cfg_pass());
    s_prova   = PROVA_IN_CORSO;
    s_provaDa = now;
    Serial.printf("[WiFi] provo \"%s\"\n", s_provaSsid);
    return;
  }
  if (s_prova != PROVA_IN_CORSO) return;
  if (WiFi.status() == WL_CONNECTED) {
    s_prova = PROVA_RIUSCITA;
    cfg_wifi_conferma();
    s_lastConnectedMs = now;
    char buf[80];
    snprintf(buf, sizeof(buf), "rete \"%s\" provata e confermata, IP %s", s_provaSsid,
             WiFi.localIP().toString().c_str());
    app_evento("wifi_configurato", buf);
    Serial.printf("[WiFi] %s\n", buf);
    return;
  }
  if (now - s_provaDa >= PROVA_MS) {
    s_prova = PROVA_FALLITA;
    s_provaMotivo = s_ultimoMotivo;
    cfg_wifi_annulla();
    char buf[96];
    snprintf(buf, sizeof(buf), "rete \"%s\" non funziona (%s): torno a \"%s\"", s_provaSsid,
             s_provaMotivo ? net_motivo_nome(s_provaMotivo) : "nessuna risposta", cfg_ssid());
    app_evento("wifi_configurato", buf);
    Serial.printf("[WiFi] %s\n", buf);
    WiFi.disconnect(false);
    if (cfg_ha_wifi()) WiFi.begin(cfg_ssid(), cfg_pass());
    else portaleApri("credenziali nuove non valide");
    s_lastConnectedMs = now;   // il conto del watchdog riparte da qui
  }
}

static void wifiWatchdog() {
  if (s_updateInProgress) return;   // non toccare il WiFi mentre scrive la partizione

  uint32_t now = millis();
  portaleTick(now);
  if (s_prova == PROVA_IN_CORSO) return;   // la prova ha i suoi tempi: vedi provaTick()

  if (WiFi.status() == WL_CONNECTED) {
    s_lastConnectedMs = now;
    s_maiConnesso = false;
    cadutaChiudi(now);
    if (now - s_rssiLettoMs >= 10000) { s_rssiLettoMs = now; s_rssiBuono = (int8_t)WiFi.RSSI(); }
    return;
  }

  // Senza credenziali non c'e' niente da ritentare ne' da riavviare: c'e'
  // solo il portale, che e' gia' aperto.
  if (!cfg_ha_wifi()) return;

  uint32_t down = now - s_lastConnectedMs;
  if (down > PORTALE_DOPO_MS && !s_portale) portaleApri("WiFi assente da 3 minuti");

  // Qualcuno e' collegato al portale: niente tentativi (ogni WiFi.begin() fa
  // girare la radio sui canali e la rete del portale va e viene sotto chi la
  // sta usando) e soprattutto niente riavvio a meta' configurazione.
  if (s_portale && WiFi.softAPgetStationNum() > 0) { s_lastRetryMs = now; return; }

  if (down > WIFI_REBOOT_MS) {
    Serial.println("[WiFi] Giu' da troppo tempo, riavvio la scheda.");
    delay(100);
    ESP.restart();
  }

  if (now - s_lastRetryMs < WIFI_RETRY_MS) return;   // non ritentare a ogni giro
  s_lastRetryMs = now;

  if (down > WIFI_HARDRESET_MS) {
    Serial.println("[WiFi] Giu' da troppo tempo, re-init completo dello stack.");
    WiFi.disconnect(true);
    delay(100);
    // Col portale aperto il modo e' AP+STA: tornare a STA puro spegnerebbe
    // la rete a cui e' collegato chi sta configurando.
    WiFi.mode(s_portale ? WIFI_AP_STA : WIFI_STA);
    WiFi.setSleep(false);                      // vedi nota AUTH_EXPIRE in wifiConnectBlocking()
    WiFi.setTxPower(WIFI_POWER_11dBm);         // idem: da riapplicare, non e' persistente
    WiFi.setHostname(cfg_host());
    WiFi.begin(cfg_ssid(), cfg_pass());
  } else {
    Serial.println("[WiFi] Non connesso, ritento...");
    WiFi.reconnect();
  }
}

// ---------------------------------------------------------------------
//  Pagina /wifi e le sue API (v84)
//
//  Sta nel FIRMWARE e non e' sostituibile dalla card, come /update e
//  /pagine: e' la via di rientro quando la rete non va, e una via di rientro
//  non puo' dipendere da cio' da cui si rientra.
//
//  Dal portale (rete MeteoHub-XXXX) non chiede il login: la protegge la
//  password di quella rete, e chi configura un hub nuovo un login ancora non
//  ce l'ha. Dalla rete di casa vale il login di sempre.
// ---------------------------------------------------------------------
static bool dalPortale() {
  return s_portale && server.client().localIP() == WiFi.softAPIP();
}
static bool authWifi() {
  if (dalPortale() || net_webAuthOk()) return true;
  server.requestAuthentication();
  return false;
}

static void jsonStr(String& j, const char* s) {
  j += '"';
  for (; *s; s++) {
    const char c = *s;
    if (c == '"' || c == '\\') { j += '\\'; j += c; }
    else if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); j += b; }
    else j += c;
  }
  j += '"';
}

static const char WIFI_PAGE[] PROGMEM = R"HTML(
<!doctype html><html lang="it"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>MeteoHub &mdash; WiFi</title><style>
 body{font-family:system-ui,Arial,sans-serif;background:#111;color:#eee;margin:0;padding:1.2rem;display:flex;justify-content:center}
 .card{max-width:440px;width:100%;background:#1c1c1c;border:1px solid #333;border-radius:14px;padding:1.3rem}
 h1{font-size:1.15rem;margin:0 0 .3rem} h2{font-size:.95rem;margin:1.3rem 0 .5rem;color:#bbb}
 label{display:block;font-size:.85rem;color:#aaa;margin:.7rem 0 .25rem}
 input,select{width:100%;padding:.65rem;border-radius:8px;border:1px solid #444;background:#111;color:#eee;font-size:1rem;box-sizing:border-box}
 button{width:100%;padding:.75rem;border:0;border-radius:8px;background:#3b82f6;color:#fff;font-size:1rem;cursor:pointer;margin-top:1rem}
 button.sec{background:#333}
 .stato{background:#111;border-radius:10px;padding:.8rem;font-size:.9rem;line-height:1.5}
 .ok{color:#4cc26c} .ko{color:#ef6464} .muted{color:#8a8a8a;font-size:.8rem;line-height:1.45}
 .reti div{display:flex;justify-content:space-between;padding:.55rem .6rem;border-radius:8px;cursor:pointer}
 .reti div:hover{background:#262626} a{color:#3b82f6}
 details summary{cursor:pointer;color:#aaa;font-size:.9rem;margin-top:1rem}
</style></head><body><div class="card">
<h1>WiFi dell&rsquo;hub</h1>
<div class="stato" id="st">lettura&hellip;</div>

<h2>Reti vicine</h2>
<div class="reti" id="reti"><span class="muted">ricerca&hellip;</span></div>
<button class="sec" id="cerca" type="button">Cerca di nuovo</button>

<form id="f">
 <label>Nome della rete (SSID)</label><input name="ssid" id="ssid" maxlength="32" required autocomplete="off">
 <label>Password</label><input name="pass" id="pass" type="password" maxlength="64" autocomplete="off">
 <label style="display:flex;gap:.5rem;align-items:center"><input type="checkbox" id="mostra" style="width:auto"> mostra la password</label>
 <details><summary>Altre impostazioni</summary>
  <label>Nome dell&rsquo;hub in rete</label><input name="host" id="host" maxlength="32" pattern="[a-zA-Z0-9-]+">
  <label>Utente per le pagine dell&rsquo;hub (vuoto = nessun login)</label><input name="wuser" id="wuser" maxlength="32" autocomplete="off">
  <label>Password per le pagine (vuota = lascia quella di adesso)</label><input name="wpass" type="password" maxlength="64" autocomplete="new-password">
 </details>
 <button type="submit" id="salva">Salva e prova</button>
</form>
<button class="sec" id="portale" type="button">Apri la rete di configurazione per 10 minuti</button>
<p class="muted">L&rsquo;hub prova subito la rete nuova. Se entro 40 secondi non si collega,
torna da solo a quella di prima: un errore di battitura non lo chiude fuori.
Se il telefono era collegato alla rete dell&rsquo;hub e si scollega,
di solito vuol dire che ha funzionato.</p>
<p class="muted"><a href="/">casa</a> &mdash; <a href="/analisi">analisi</a> &mdash; <a href="/batteria">batteria</a> &mdash; <a href="/segnale">segnale</a> &mdash; <a href="/pagine">pagine</a> &mdash; <a href="/api">API</a> &mdash; <a href="/update">aggiornamento firmware</a></p>
<script>
const E=x=>document.getElementById(x);
const esc=x=>String(x==null?'':x).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
let primo=true;
function stato(){
 fetch('/api/wifi/stato',{cache:'no-store'}).then(r=>{if(!r.ok)throw new Error(r.status);return r.json();}).then(d=>{
  let h=d.connesso?'<span class="ok">Collegato</span> a <b>'+esc(d.ssid)+'</b><br>indirizzo <b>'+esc(d.ip)+
     '</b> &middot; segnale '+d.rssi+' dBm<br>pagine: <a href="http://'+esc(d.ip)+'/">http://'+esc(d.ip)+'/</a>'
   :(d.ssid?'<span class="ko">Non collegato</span> a <b>'+esc(d.ssid)+'</b>':'<span class="ko">Nessuna rete configurata</span>');
  if(d.prova==='in_corso') h+='<br>Provo <b>'+esc(d.prova_ssid)+'</b>&hellip;';
  if(d.prova==='riuscita') h+='<br><span class="ok">La rete nuova funziona.</span>';
  if(d.prova==='fallita') h+='<br><span class="ko">'+esc(d.prova_ssid)+' non funziona ('+esc(d.prova_motivo)+')</span>: tornato alla rete di prima.';
  if(d.portale) h+='<br><span class="muted">Rete di configurazione aperta: '+esc(d.ap_nome)+'</span>';
  portaleAperto=d.portale;
  E('portale').textContent=d.portale?'Chiudi la rete di configurazione':'Apri la rete di configurazione per 10 minuti';
  E('st').innerHTML=h;
  if(primo){ primo=false; E('host').value=d.host; E('wuser').value=d.web_user; if(d.ssid&&!E('ssid').value) E('ssid').value=d.ssid; }
 }).catch(()=>{E('st').innerHTML='<span class="ko">hub non raggiungibile</span> (se hai appena salvato, è normale: si sta collegando)';});
}
function reti(){
 fetch('/api/wifi/reti',{cache:'no-store'}).then(r=>r.json()).then(d=>{
  if(d.in_corso){ setTimeout(reti,1500); return; }
  E('reti').innerHTML=d.reti.length?d.reti.map(r=>'<div data-s="'+esc(r.ssid)+'"><span>'+esc(r.ssid)+(r.aperta?' <span class="muted">(aperta)</span>':'')+
   '</span><span class="muted">'+r.rssi+' dBm</span></div>').join(''):'<span class="muted">nessuna rete trovata</span>';
 }).catch(()=>setTimeout(reti,3000));
}
E('reti').onclick=e=>{const d=e.target.closest('[data-s]'); if(d){E('ssid').value=d.dataset.s; E('pass').focus();}};
E('cerca').onclick=()=>{E('reti').innerHTML='<span class="muted">ricerca&hellip;</span>'; fetch('/api/wifi/reti?nuova=1').then(reti);};
E('mostra').onchange=()=>E('pass').type=E('mostra').checked?'text':'password';
E('f').onsubmit=e=>{e.preventDefault();
 const b=new URLSearchParams(new FormData(E('f')));
 E('salva').disabled=true;
 fetch('/api/wifi',{method:'POST',body:b}).then(r=>r.text().then(t=>{
  E('salva').disabled=false;
  if(!r.ok){E('st').innerHTML='<span class="ko">'+esc(t)+'</span>';return;}
  E('st').innerHTML='Salvato. Provo la rete&hellip;';
 })).catch(()=>{E('salva').disabled=false;});
};
let portaleAperto=false;
E('portale').onclick=()=>fetch('/api/wifi/portale?on='+(portaleAperto?0:1),{method:'POST'})
 .then(r=>r.text().then(t=>{ if(!r.ok) E('st').innerHTML='<span class="ko">'+esc(t)+'</span>'; stato(); }));
stato(); reti(); setInterval(stato,2500);
</script></div></body></html>
)HTML";

static void handleWifiPage() {
  if (!authWifi()) return;
  server.send_P(200, "text/html", WIFI_PAGE);
}

static void handleWifiStato() {
  if (!authWifi()) return;
  static const char* const PROVE[] = { "", "in_corso", "in_corso", "riuscita", "fallita" };
  String j = "{\"connesso\":";
  j += net_isConnected() ? "true" : "false";
  j += ",\"ssid\":"; jsonStr(j, cfg_ssid());
  j += ",\"ip\":"; jsonStr(j, WiFi.localIP().toString().c_str());
  j += ",\"rssi\":"; j += net_isConnected() ? WiFi.RSSI() : 0;
  j += ",\"canale\":"; j += WiFi.channel();
  // La chiave per mandare le credenziali ai nodi (v96): se c'e', mai il valore.
  { uint8_t k[16]; j += ",\"chiave_espnow\":"; j += cfg_espnow_key(k) ? "true" : "false"; memset(k, 0, 16); }
  j += ",\"host\":"; jsonStr(j, cfg_host());
  // L'utente si', la password mai: non esce dalla scheda per nessun motivo.
  j += ",\"web_user\":"; jsonStr(j, cfg_web_user());
  j += ",\"portale\":"; j += s_portale ? "true" : "false";
  j += ",\"ap_nome\":"; jsonStr(j, s_apNome);
  j += ",\"prova\":\""; j += PROVE[s_prova]; j += '"';
  j += ",\"prova_ssid\":"; jsonStr(j, s_provaSsid);
  j += ",\"prova_motivo\":"; jsonStr(j, s_provaMotivo ? net_motivo_nome(s_provaMotivo) : "nessuna risposta");
  j += '}';
  server.send(200, "application/json", j);
}

// La scansione e' ASINCRONA: una sincrona sono 2-3 s di loop() fermo. Anche
// cosi' la radio gira sui canali per quel tempo, e qualche DATA dei nodi puo'
// non arrivare: e' un'azione a mano, non si ripete da sola.
static String   s_retiJson;
static uint32_t s_retiMs = 0;

static void handleWifiReti() {
  if (!authWifi()) return;
  if (server.hasArg("nuova")) s_retiJson = "";
  if (s_retiJson.length() && millis() - s_retiMs < 60000) {
    server.send(200, "application/json", s_retiJson);
    return;
  }
  const int16_t n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) { server.send(200, "application/json", "{\"in_corso\":true}"); return; }
  if (n < 0) {
    WiFi.scanNetworks(true);
    server.send(200, "application/json", "{\"in_corso\":true}");
    return;
  }
  // Una rete con piu' access point compare una volta, col segnale migliore.
  String j = "{\"reti\":[";
  bool primo = true;
  for (int i = 0; i < n; i++) {
    const String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool doppia = false;
    for (int k = 0; k < i; k++) if (WiFi.SSID(k) == s && WiFi.RSSI(k) >= WiFi.RSSI(i)) { doppia = true; break; }
    for (int k = i + 1; k < n && !doppia; k++) if (WiFi.SSID(k) == s && WiFi.RSSI(k) > WiFi.RSSI(i)) doppia = true;
    if (doppia) continue;
    if (!primo) j += ',';
    primo = false;
    j += "{\"ssid\":"; jsonStr(j, s.c_str());
    j += ",\"rssi\":"; j += WiFi.RSSI(i);
    j += ",\"aperta\":"; j += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false";
    j += '}';
  }
  j += "]}";
  WiFi.scanDelete();
  s_retiJson = j;
  s_retiMs = millis();
  server.send(200, "application/json", j);
}

// POST /api/wifi  ssid, pass [, host, wuser, wpass]
static void handleWifiSalva() {
  if (!authWifi()) return;
  const String ssid = server.arg("ssid");
  const String pass = server.arg("pass");
  if (ssid.length() == 0 || ssid.length() > 32) { server.send(400, "text/plain", "nome della rete mancante o troppo lungo"); return; }
  if (pass.length() > 64 || (pass.length() > 0 && pass.length() < 8)) {
    server.send(400, "text/plain", "la password WiFi va da 8 a 64 caratteri (vuota solo per una rete aperta)");
    return;
  }
  if (s_prova == PROVA_IN_CORSO || s_prova == PROVA_CHIESTA) { server.send(409, "text/plain", "una prova e' gia' in corso"); return; }
  if (server.hasArg("host")) {
    String h = server.arg("host");
    bool buono = h.length() > 0 && h.length() <= 32;
    for (size_t i = 0; i < h.length() && buono; i++) buono = isalnum((unsigned char)h[i]) || h[i] == '-';
    if (!buono) { server.send(400, "text/plain", "il nome dell'hub vuole solo lettere, cifre e trattini"); return; }
    cfg_set_host(h.c_str());
  }
  if (server.hasArg("wuser")) cfg_set_web(server.arg("wuser").c_str(), server.arg("wpass").c_str());

  cfg_wifi_nuove(ssid.c_str(), pass.c_str());
  s_prova   = PROVA_CHIESTA;
  s_provaDa = millis();
  server.send(200, "text/plain", "OK");
}

// Fuori dal portale un indirizzo sconosciuto e' un 404. Dentro, qualunque
// nome porta a /wifi: e' cosi' che il telefono riconosce il captive portal
// (le sue richieste di prova vanno a domini come connectivitycheck.gstatic.com).
static void handleNonTrovato() {
  if (s_portale && server.hostHeader() != WiFi.softAPIP().toString()) {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/wifi", true);
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "Not found");
}

// POST /api/wifi/portale  on=1 apre la rete di configurazione per 10 minuti,
// on=0 la chiude (solo se il WiFi di casa funziona: senza, chiuderla vorrebbe
// dire lasciare l'hub irraggiungibile).
static void handleWifiPortale() {
  if (!authWifi()) return;
  if (server.arg("on") == "1") {
    s_apertoFinoMs = millis() + PORTALE_MANO_MS;
    portaleApri("aperto a mano dalla pagina /wifi");
    server.send(200, "text/plain", "OK");
  } else {
    if (!net_isConnected()) { server.send(409, "text/plain", "il WiFi di casa non funziona: il portale resta aperto"); return; }
    s_apertoFinoMs = 0;
    portaleChiudi();
    server.send(200, "text/plain", "OK");
  }
}

bool net_portale_attivo() { return s_portale; }
bool net_richiesta_dal_portale() { return dalPortale(); }

void net_begin() {
  cfg_begin();
  WiFi.onEvent(onWifiDisconnesso, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  wifiConnectBlocking(15000);
  s_lastConnectedMs = millis();   // riferimento iniziale per il watchdog, connesso o no

  if (!cfg_ha_wifi()) portaleApri("nessuna rete configurata");
  // Ripartita a meta' di una prova: la si porta a termine con lo stesso
  // criterio, cosi' credenziali sbagliate non restano per sempre.
  else if (cfg_wifi_in_prova()) {
    if (net_isConnected()) { cfg_wifi_conferma(); }
    else { strlcpy(s_provaSsid, cfg_ssid(), sizeof(s_provaSsid)); s_prova = PROVA_IN_CORSO; s_provaDa = millis() - 15000; }
  }

  // --- 1) ArduinoOTA: upload da Arduino IDE (porta di rete) ---
  ArduinoOTA.setHostname(cfg_host());
  if (cfg_ota_pass()[0]) ArduinoOTA.setPassword(cfg_ota_pass());
  ArduinoOTA.onStart([]() {
    Serial.println("[ArduinoOTA] Start");
    s_updateInProgress = true;
    if (s_progressCb) s_progressCb(0, "ArduinoOTA...");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    if (s_progressCb && total) s_progressCb((int)(progress * 100 / total), "ArduinoOTA");
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("[ArduinoOTA] Fine");
    s_updateInProgress = false;
    if (s_progressCb) s_progressCb(100, "Completato");
  });
  ArduinoOTA.onError([](ota_error_t err) {
    Serial.printf("[ArduinoOTA] Errore %u\n", err);
    s_updateInProgress = false;
  });
  ArduinoOTA.begin();   // avvia anche mDNS con OTA_HOSTNAME

  // --- 2) Web OTA: pagina /update (la "/" la registra web_ui) ---
  MDNS.addService("http", "tcp", 80);
  server.on("/update", HTTP_GET, handleUpdatePage);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.on("/wifi",           HTTP_GET,  handleWifiPage);
  server.on("/api/wifi/stato", HTTP_GET,  handleWifiStato);
  server.on("/api/wifi/reti",  HTTP_GET,  handleWifiReti);
  server.on("/api/wifi",       HTTP_POST, handleWifiSalva);
  server.on("/api/wifi/portale", HTTP_POST, handleWifiPortale);
  server.onNotFound(handleNonTrovato);
  server.begin();
  Serial.printf("[Web] http://%s.local/  (OTA: /update, WiFi: /wifi)\n", cfg_host());
}

void net_loop() {
  provaTick(millis());
  wifiWatchdog();
  ArduinoOTA.handle();
  server.handleClient();
}

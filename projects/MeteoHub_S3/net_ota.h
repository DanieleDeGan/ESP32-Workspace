#pragma once
#include <Arduino.h>
#include <WebServer.h>

// =====================================================================
//  net_ota — WiFi + OTA (boilerplate isolato, variante "server condiviso"
//  dello stesso modulo che sta negli starter C3_OLED_OTA e XIAO_S3_Camera)
//
//  Porta su:
//   1) la connessione WiFi (station),
//   2) ArduinoOTA  -> upload da Arduino IDE (Tools > Port > porta di rete),
//   3) un web server con pagina  /update  -> upload del .bin da browser.
//
//  A differenza del template C3_OLED_OTA (dove il server e' privato al
//  modulo), qui la rotta "/" NON e' registrata: la home e' la dashboard
//  (web_ui.cpp), che si aggancia allo stesso WebServer tramite
//  net_server(). Di norma questo file non si tocca.
// =====================================================================

// Callback opzionale invocata durante un aggiornamento OTA (log/UI).
// percent = 0..100, oppure -1 se sconosciuto (upload web a dimensione
// ignota). Impostala PRIMA di net_begin().
typedef void (*ota_progress_cb_t)(int percent, const char* what);
void net_setOtaProgressCb(ota_progress_cb_t cb);

// Da chiamare una volta in setup(), dopo Serial.
void net_begin();

// Da chiamare a ogni giro di loop(): gestisce ArduinoOTA + richieste web.
void net_loop();

// Stato utile alla UI / all'applicazione.
bool    net_isConnected();
String  net_ip();
int     net_rssi();
uint8_t net_channel();   // canale WiFi corrente: e' anche quello dell'ESP-NOW

// Una caduta del WiFi, raccontata quando e' finita (v83). I tempi sono
// millis(): l'ora vera la mette il chiamante, che ha l'orologio.
//  - inizioMs/fineMs: primo evento di disconnessione / ritorno a CONNECTED
//  - motivo: reason del PRIMO evento (quello che dice perche' e' caduto);
//    motivoUltimo: dell'ultimo (di solito un tentativo di riconnessione fallito)
//  - rssiPrima: ultimo RSSI letto a connessione buona (campionato ogni 10 s);
//    rssiCaduta: quello che riporta l'evento di disconnessione
//  - eventi: quanti STA_DISCONNECTED in tutto, cioe' tentativi falliti + 1
struct NetCaduta {
  uint32_t inizioMs, fineMs;
  uint8_t  motivo, motivoUltimo;
  int8_t   rssiPrima, rssiCaduta;
  uint16_t eventi;
};
// true una volta per caduta conclusa, e la copia in *out. Le cadute prima
// della PRIMA connessione (il boot) non contano. Ne tiene una sola: se ne
// finisse una seconda prima che il chiamante legga la prima, si sommano
// (l'inizio resta quello della prima) e `eventi` lo dice.
bool        net_caduta_pop(NetCaduta* out);
const char* net_motivo_nome(uint8_t reason);

// Il WebServer condiviso: web_ui.cpp ci registra sopra le proprie rotte.
// Registrarle dopo net_begin() e' lecito (WebServer consulta la lista delle
// rotte a ogni richiesta, non solo all'avvio).
WebServer& net_server();

// Basic-auth condivisa (WEB_USER/WEB_PASS di secrets.h): true se la
// richiesta e' autorizzata oppure se l'autenticazione e' disattivata.
// Chi la usa deve rispondere con server.requestAuthentication() se false.
bool net_webAuthOk();

// Il nome host in uso (dalla NVS, vedi net_cfg.h).
const char* net_hostname();

// Il portale di configurazione e' aperto? (rete MeteoHub-XXXX, pagina /wifi)
bool net_portale_attivo();

// La richiesta in corso arriva dalla rete del portale (e non da quella di casa)?
bool net_richiesta_dal_portale();

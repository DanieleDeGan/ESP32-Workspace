#include "aggiorna.h"
#include "aggiorna_chiave.h"
#include "variante.h"     // HUB_VARIANTE_ID, AGGIORNA_MODO_DEFAULT
#include "net_ota.h"      // net_server(), net_webAuthOk(), net_isConnected()
#include "web_ui.h"       // app_fw_version(), app_evento()
#include "rtc_time.h"
#include "sd_logger.h"    // sd_mounted(): i file dei nodi stanno sulla SD
#include "nodi_config.h"  // nodicfg_fw_minimo(): serve scaricare per qualcuno?

#include <SD.h>

#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_task_wdt.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <mbedtls/base64.h>

// ---------------------------------------------------------------------
//  Il firmware nuovo resta "da verificare" finche' non lo diciamo noi.
//  initArduino() (esp32-hal-misc.c) chiama questa funzione, definita weak
//  in C: con false dichiarerebbe valida l'app ancora prima di setup(), e il
//  rollback del bootloader non servirebbe a niente. Linkage C, o il linker
//  terrebbe la versione weak senza dire niente.
// ---------------------------------------------------------------------
extern "C" bool verifyRollbackLater() { return true; }

// Il pacchetto dei certificati delle CA, gia' dentro il core (libmbedtls,
// CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL): niente certificati
// incollati qui, che scadrebbero.
extern const uint8_t x509_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t x509_bundle_end[]   asm("_binary_x509_crt_bundle_end");

#ifndef AGGIORNA_URL_BASE
#define AGGIORNA_URL_BASE "https://danieledegan.github.io/meteohub-firmware/"
#endif

static constexpr uint32_t VALIDA_MS          = 120000;    // 2 min di loop vivo col WiFi
static constexpr uint32_t PRIMO_CONTROLLO_MS = 180000;    // non subito dopo il boot
static constexpr uint32_t RIPROVA_MS         = 1800000;   // manifest irraggiungibile: fra 30 min
static const char* NS = "aggiorna";

struct Voce {
  char     versione[12];
  uint32_t numero;
  char     url[220];
  uint32_t byte;
  char     sha[65];
};

static uint8_t  s_modo = 0;        // 0 spento, 1 avvisa, 2 installa di notte
static uint8_t  s_ogniH = 6;
static uint8_t  s_oraNotte = 3;
static uint32_t s_mio = 0;         // il numero di questo firmware
static uint32_t s_scartata = 0;    // la versione piu' alta che non e' partita
static bool     s_daValidare = false;
static bool     s_wifiVisto = false;
static Voce     s_disp = {};
static bool     s_haDisp = false;
static uint32_t s_dispAnnunciata = 0;
static uint32_t s_prossimoMs = PRIMO_CONTROLLO_MS;
static time_t   s_ultimoTs = 0;
static uint32_t s_durataMs = 0;
static char     s_esito[120] = "mai controllato";
static char     s_esitoInst[120] = "";
static int      s_ultimaNotte = -1;
static volatile bool s_chiestoControllo = false;
static volatile bool s_chiestoInstalla  = false;

// --- i nodi (v100) ---
static const char* const NODO_VAR[AGG_NODO_VARIANTI] = { "meteonode-xiao-c3", "meteonode-doit" };
static uint32_t s_nodoSdBin[AGG_NODO_VARIANTI] = {0};   // numero del .bin sulla SD
static uint32_t s_nodoSdMan[AGG_NODO_VARIANTI] = {0};   // numero nel manifest sulla SD
static char     s_nodoEsito[AGG_NODO_VARIANTI][80] = {};
#define AGG_DIR "/aggiorna"


// Una riga di diario che arriva prima dell'ora vera (il boot) aspetta qui:
// app_evento() la butterebbe, e "tornato alla versione di prima" e' proprio
// la riga che non si deve perdere.
static const char* s_pendTipo = nullptr;
static char        s_pendDet[120] = "";

static void ev(const char* tipo, const char* det) {
  Serial.printf("[aggiorna] %s: %s\n", tipo, det);
  if (rtctime_isSynced()) { app_evento(tipo, det); return; }
  if (!s_pendTipo) { s_pendTipo = tipo; strlcpy(s_pendDet, det, sizeof(s_pendDet)); }
}

static uint32_t numeroDi(const char* v) {
  while (*v && !isdigit((unsigned char)*v)) v++;
  return (uint32_t)strtoul(v, nullptr, 10);
}

// ---------------------------------------------------------------------
//  Rete
// ---------------------------------------------------------------------
static void preparaClient(NetworkClientSecure& c) {
  c.setCACertBundle(x509_bundle_start, x509_bundle_end - x509_bundle_start);
}

static void preparaHttp(HTTPClient& h) {
  h.setConnectTimeout(6000);
  h.setTimeout(10000);
  // I .bin stanno nelle Releases: github.com risponde con un redirect verso
  // il CDN dei file, che e' un altro host. Senza, si scaricherebbe la pagina
  // del redirect al posto del firmware -- e lo SHA-256 lo direbbe, ma tardi.
  h.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  h.setUserAgent(String("MeteoHub/") + app_fw_version() + " " + HUB_VARIANTE_ID);
}

static bool leggiUrl(const char* url, String& out, size_t massimo, String& errore) {
  NetworkClientSecure client;
  preparaClient(client);
  HTTPClient http;
  preparaHttp(http);
  if (!http.begin(client, url)) { errore = "URL non valido"; return false; }
  const int code = http.GET();
  if (code != 200) {
    errore = code < 0 ? HTTPClient::errorToString(code) : (String("HTTP ") + code);
    http.end();
    return false;
  }
  const int len = http.getSize();
  if (len > (int)massimo) { errore = "risposta troppo grande"; http.end(); return false; }
  out = http.getString();
  http.end();
  if (out.length() > massimo) { errore = "risposta troppo grande"; return false; }
  return true;
}

// ---------------------------------------------------------------------
//  Firma e manifest
// ---------------------------------------------------------------------
static bool firmaBuona(const String& manifest, const String& firmaB64) {
  String pulita;
  for (size_t i = 0; i < firmaB64.length(); i++) {
    const char c = firmaB64[i];
    if (!isspace((unsigned char)c)) pulita += c;
  }
  uint8_t firma[160];
  size_t lf = 0;
  if (mbedtls_base64_decode(firma, sizeof(firma), &lf, (const uint8_t*)pulita.c_str(), pulita.length()) != 0) return false;

  uint8_t h[32];
  if (mbedtls_sha256((const uint8_t*)manifest.c_str(), manifest.length(), h, 0) != 0) return false;

  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  // sizeof include il terminatore: mbedtls lo vuole per riconoscere il PEM.
  int r = mbedtls_pk_parse_public_key(&pk, (const uint8_t*)AGGIORNA_CHIAVE_PEM, sizeof(AGGIORNA_CHIAVE_PEM));
  if (r == 0) r = mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, h, sizeof(h), firma, lf);
  mbedtls_pk_free(&pk);
  return r == 0;
}

// Il manifest lo scrive tools/pubblica.py in una forma fissa, e la firma
// garantisce che sia proprio quello: basta un lettore minimo, senza una
// libreria JSON in piu' nel firmware.
static bool campoStr(const String& o, const char* k, char* out, size_t cap) {
  const int i = o.indexOf(String("\"") + k + "\"");
  if (i < 0) return false;
  const int a = o.indexOf('"', o.indexOf(':', i) + 1);
  const int b = o.indexOf('"', a + 1);
  if (a < 0 || b < 0) return false;
  strlcpy(out, o.substring(a + 1, b).c_str(), cap);
  return true;
}
static bool campoNum(const String& o, const char* k, uint32_t* out) {
  const int i = o.indexOf(String("\"") + k + "\"");
  if (i < 0) return false;
  int p = o.indexOf(':', i) + 1;
  while (p < (int)o.length() && isspace((unsigned char)o[p])) p++;
  if (p >= (int)o.length() || !isdigit((unsigned char)o[p])) return false;
  *out = (uint32_t)strtoul(o.c_str() + p, nullptr, 10);
  return true;
}
static bool estraiVoceDi(const String& m, const char* id, Voce& v) {
  // Con le virgolette: "hub-senza" non deve trovare "hub-senza-sdext".
  const int i = m.indexOf(String("\"") + id + "\"");
  if (i < 0) return false;
  const int a = m.indexOf('{', i);
  const int b = m.indexOf('}', a);
  if (a < 0 || b < 0) return false;
  const String o = m.substring(a, b);
  v = {};
  return campoStr(o, "versione", v.versione, sizeof(v.versione)) &&
         campoNum(o, "numero", &v.numero) &&
         campoStr(o, "url", v.url, sizeof(v.url)) &&
         campoNum(o, "byte", &v.byte) &&
         campoStr(o, "sha256", v.sha, sizeof(v.sha)) &&
         strlen(v.sha) == 64 && v.byte > 100000;
}
static bool estraiVoce(const String& m, Voce& v) { return estraiVoceDi(m, HUB_VARIANTE_ID, v); }

// ---------------------------------------------------------------------
//  I file dei nodi sulla SD (v100)
// ---------------------------------------------------------------------
static void nodoSalvaNum(const char* k, uint32_t v) {
  Preferences p;
  p.begin(NS, false);
  if (p.getUInt(k, 0xFFFFFFFF) != v) p.putUInt(k, v);
  p.end();
}

static bool scriviFileSd(const char* path, const String& dati) {
  File f = SD.open(path, FILE_WRITE);
  if (!f) return false;
  const size_t n = f.print(dati);
  f.close();
  return n == dati.length();
}

// Scarica il .bin di un nodo sulla SD, passando da un .tmp: il file vero si
// sostituisce solo se dimensione e SHA-256 tornano col manifest firmato.
static bool scaricaNodo(int i, const Voce& v) {
  char tmp[48], fin[48];
  snprintf(fin, sizeof(fin), AGG_DIR "/%s.bin", NODO_VAR[i]);
  snprintf(tmp, sizeof(tmp), AGG_DIR "/%s.tmp", NODO_VAR[i]);
  const uint32_t t0 = millis();
  NetworkClientSecure client;
  preparaClient(client);
  HTTPClient http;
  preparaHttp(http);
  if (!http.begin(client, v.url)) { snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "URL non valido"); return false; }
  const int code = http.GET();
  if (code != 200) {
    snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "download: %s",
             code < 0 ? HTTPClient::errorToString(code).c_str() : (String("HTTP ") + code).c_str());
    http.end();
    return false;
  }
  const int len = http.getSize();
  if (len != (int)v.byte) { snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "dimensione diversa dal manifest"); http.end(); return false; }
  File f = SD.open(tmp, FILE_WRITE);
  if (!f) { snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "SD: non riesco a scrivere"); http.end(); return false; }
  NetworkClient* st = http.getStreamPtr();
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts(&sha, 0);
  static uint8_t buf[4096];
  int letti = 0;
  uint32_t ultimoDato = millis();
  bool scritturaKo = false;
  while (letti < len) {
    esp_task_wdt_reset();
    const size_t av = st->available();
    if (av) {
      size_t quanti = av < sizeof(buf) ? av : sizeof(buf);
      if (quanti > (size_t)(len - letti)) quanti = len - letti;
      const int n = st->readBytes(buf, quanti);
      if (n > 0) {
        mbedtls_sha256_update(&sha, buf, n);
        if (f.write(buf, n) != (size_t)n) { scritturaKo = true; break; }
        letti += n;
        ultimoDato = millis();
      }
    } else {
      if (!http.connected()) break;
      if (millis() - ultimoDato > 20000) break;
      delay(1);
    }
  }
  http.end();
  f.close();
  uint8_t h[32];
  mbedtls_sha256_finish(&sha, h);
  mbedtls_sha256_free(&sha);
  char hex[65];
  for (int k = 0; k < 32; k++) snprintf(hex + k * 2, 3, "%02x", h[k]);
  if (scritturaKo || letti != len || strcasecmp(hex, v.sha) != 0) {
    SD.remove(tmp);
    snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "%s", scritturaKo ? "SD: scrittura fallita"
             : letti != len ? "download interrotto" : "impronta SHA-256 diversa dal manifest");
    return false;
  }
  SD.remove(fin);
  if (!SD.rename(tmp, fin)) { snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "SD: rename fallito"); return false; }
  s_nodoSdBin[i] = v.numero;
  char k[8]; snprintf(k, sizeof(k), "nb%d", i);
  nodoSalvaNum(k, v.numero);
  snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "%s pronta sulla SD (%lu s)", v.versione, (unsigned long)((millis() - t0) / 1000));
  char d[96];
  snprintf(d, sizeof(d), "%s %s scaricata per i nodi", NODO_VAR[i], v.versione);
  ev("aggiornamento_nodi", d);
  return true;
}

// Dopo un manifest con firma buona: lo copia sulla SD com'e' (i nodi ne
// verificano la firma, quindi i byte devono essere QUELLI) e scarica i .bin
// delle schede che hanno un nodo indietro.
static void nodiDopoManifest(const String& man, const String& firma) {
  if (!sd_mounted()) {
    for (int i = 0; i < AGG_NODO_VARIANTI; i++) snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "SD non montata");
    return;
  }
  if (!SD.exists(AGG_DIR)) SD.mkdir(AGG_DIR);
  for (int i = 0; i < AGG_NODO_VARIANTI; i++) {
    Voce v;
    if (!estraiVoceDi(man, NODO_VAR[i], v)) { s_nodoSdMan[i] = 0; snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "non pubblicata"); continue; }
    s_nodoSdMan[i] = v.numero;
    if (v.numero == s_nodoSdBin[i]) { snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "%s pronta sulla SD", v.versione); continue; }
    const uint32_t minimo = nodicfg_fw_minimo((uint8_t)(i + 1));
    if (minimo == 0 || minimo >= v.numero) {
      snprintf(s_nodoEsito[i], sizeof(s_nodoEsito[i]), "%s pubblicata, nessun nodo la aspetta", v.versione);
      continue;
    }
    scaricaNodo(i, v);
  }
  if (!scriviFileSd(AGG_DIR "/manifest.json", man) || !scriviFileSd(AGG_DIR "/manifest.sig", firma)) {
    for (int i = 0; i < AGG_NODO_VARIANTI; i++) s_nodoSdMan[i] = 0;
  }
  for (int i = 0; i < AGG_NODO_VARIANTI; i++) {
    char k[8]; snprintf(k, sizeof(k), "nm%d", i);
    nodoSalvaNum(k, s_nodoSdMan[i]);
  }
}

const char* aggiorna_nodo_variante_id(uint8_t variante) {
  return (variante >= 1 && variante <= AGG_NODO_VARIANTI) ? NODO_VAR[variante - 1] : nullptr;
}
uint32_t aggiorna_nodo_pronto(uint8_t variante) {
  if (variante < 1 || variante > AGG_NODO_VARIANTI || !sd_mounted()) return 0;
  const int i = variante - 1;
  return (s_nodoSdBin[i] && s_nodoSdBin[i] == s_nodoSdMan[i]) ? s_nodoSdBin[i] : 0;
}
uint8_t aggiorna_modo()      { return s_modo; }
uint8_t aggiorna_ora_notte() { return s_oraNotte; }
void    aggiorna_chiedi_controllo() { s_chiestoControllo = true; }

static void controlla() {
  const uint32_t t0 = millis();
  String man, firma, err;
  const bool ok = leggiUrl(AGGIORNA_URL_BASE "manifest.json", man, 8192, err) &&
                  leggiUrl(AGGIORNA_URL_BASE "manifest.sig", firma, 512, err);
  s_durataMs = millis() - t0;
  s_ultimoTs = time(nullptr);
  s_prossimoMs = millis() + (uint32_t)s_ogniH * 3600000UL;

  if (!ok) {
    snprintf(s_esito, sizeof(s_esito), "manifest non raggiungibile (%s)", err.c_str());
    s_prossimoMs = millis() + RIPROVA_MS;
    return;
  }
  if (!firmaBuona(man, firma)) {
    // Un manifest con la firma sbagliata non e' un guasto di rete: o qualcuno
    // ha pubblicato senza la chiave giusta, o qualcuno ci sta provando. In
    // entrambi i casi non si installa niente, e lo si dice.
    s_haDisp = false;
    snprintf(s_esito, sizeof(s_esito), "FIRMA NON VALIDA: manifest ignorato");
    ev("aggiornamento_rifiutato", "manifest con firma non valida: ignorato");
    return;
  }
  nodiDopoManifest(man, firma);   // v100: i nodi, prima della voce dell'hub
  Voce v;
  if (!estraiVoce(man, v)) {
    s_haDisp = false;
    snprintf(s_esito, sizeof(s_esito), "nessuna versione pubblicata per %s", HUB_VARIANTE_ID);
    return;
  }
  if (v.numero <= s_mio) {
    s_haDisp = false;
    snprintf(s_esito, sizeof(s_esito), "aggiornato (pubblicata %s, qui v%u)", v.versione, (unsigned)s_mio);
  } else if (v.numero <= s_scartata) {
    s_haDisp = false;
    snprintf(s_esito, sizeof(s_esito), "%s scartata in passato (non partiva): aspetto una versione nuova", v.versione);
  } else {
    s_disp = v;
    s_haDisp = true;
    snprintf(s_esito, sizeof(s_esito), "disponibile %s (%u kB)", v.versione, (unsigned)(v.byte / 1024));
    if (s_dispAnnunciata != v.numero) {
      s_dispAnnunciata = v.numero;
      char d[96];
      snprintf(d, sizeof(d), "%s pubblicata (qui v%u)", v.versione, (unsigned)s_mio);
      ev("aggiornamento_disponibile", d);
    }
  }
}

// ---------------------------------------------------------------------
//  Installazione
// ---------------------------------------------------------------------
static void fallito(const char* perche) {
  snprintf(s_esitoInst, sizeof(s_esitoInst), "%s: %s", s_disp.versione, perche);
  char d[140];
  snprintf(d, sizeof(d), "%s non installata: %s", s_disp.versione, perche);
  ev("aggiornamento_fallito", d);
}

static void installa() {
  char d[96];
  snprintf(d, sizeof(d), "scarico %s (%u kB)", s_disp.versione, (unsigned)(s_disp.byte / 1024));
  ev("aggiornamento", d);
  const uint32_t t0 = millis();

  NetworkClientSecure client;
  preparaClient(client);
  HTTPClient http;
  preparaHttp(http);
  if (!http.begin(client, s_disp.url)) { fallito("URL non valido"); return; }
  const int code = http.GET();
  if (code != 200) {
    fallito(code < 0 ? HTTPClient::errorToString(code).c_str() : (String("HTTP ") + code).c_str());
    http.end();
    return;
  }
  const int len = http.getSize();
  if (len != (int)s_disp.byte) { fallito("dimensione diversa dal manifest"); http.end(); return; }
  if (!Update.begin(len)) { fallito("spazio OTA insufficiente"); http.end(); return; }

  NetworkClient* st = http.getStreamPtr();
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts(&sha, 0);
  static uint8_t buf[4096];
  int letti = 0;
  uint32_t ultimoDato = millis();
  bool scritturaKo = false;
  while (letti < len) {
    // Il download tiene fermo il loop() per decine di secondi: il watchdog
    // (60 s) va alimentato qui, o un download lento diventerebbe un riavvio.
    esp_task_wdt_reset();
    const size_t av = st->available();
    if (av) {
      size_t quanti = av < sizeof(buf) ? av : sizeof(buf);
      if (quanti > (size_t)(len - letti)) quanti = len - letti;
      const int n = st->readBytes(buf, quanti);
      if (n > 0) {
        mbedtls_sha256_update(&sha, buf, n);
        if (Update.write(buf, n) != (size_t)n) { scritturaKo = true; break; }
        letti += n;
        ultimoDato = millis();
      }
    } else {
      if (!http.connected()) break;
      if (millis() - ultimoDato > 20000) break;
      delay(1);
    }
  }
  http.end();
  uint8_t h[32];
  mbedtls_sha256_finish(&sha, h);
  mbedtls_sha256_free(&sha);

  if (scritturaKo || letti != len) {
    // abort() NON e' opzionale: lascerebbe Update "in corso" e ogni
    // aggiornamento successivo, anche da /update, fallirebbe in silenzio
    // (CLAUDE.md alla radice, seconda regola).
    Update.abort();
    fallito(scritturaKo ? "scrittura della partizione fallita" : "download interrotto");
    return;
  }
  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", h[i]);
  if (strcasecmp(hex, s_disp.sha) != 0) {
    Update.abort();
    fallito("impronta SHA-256 diversa dal manifest: file scartato");
    return;
  }
  if (!Update.end(true)) { fallito("chiusura dell'aggiornamento fallita"); return; }

  // Da qui il bootloader partira' dalla versione nuova. Ci si segna QUALE,
  // per riconoscere al boot dopo se e' partita o se si e' tornati indietro.
  Preferences p;
  p.begin(NS, false);
  p.putUInt("attesa", s_disp.numero);
  p.end();
  snprintf(d, sizeof(d), "%s installata in %lu s: riavvio", s_disp.versione,
           (unsigned long)((millis() - t0) / 1000));
  ev("aggiornamento", d);
  delay(500);
  ESP.restart();
}

// ---------------------------------------------------------------------
//  Rotte
// ---------------------------------------------------------------------
static void jsonStr(String& j, const char* s) {
  j += '"';
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { j += '\\'; j += *s; }
    else if ((uint8_t)*s >= 0x20) j += *s;
  }
  j += '"';
}

static void handleStato() {
  WebServer& srv = net_server();
  if (!net_webAuthOk()) { srv.requestAuthentication(); return; }
  static const char* const MODI[] = { "spento", "avvisa", "notte" };
  String j = "{\"variante\":"; jsonStr(j, HUB_VARIANTE_ID);
  j += ",\"versione\":"; jsonStr(j, app_fw_version());
  j += ",\"numero\":"; j += s_mio;
  j += ",\"modo\":\""; j += MODI[s_modo % 3]; j += '"';
  j += ",\"ogni_h\":"; j += s_ogniH;
  j += ",\"ora_notte\":"; j += s_oraNotte;
  j += ",\"da_verificare\":"; j += s_daValidare ? "true" : "false";
  j += ",\"scartata\":"; j += s_scartata;
  j += ",\"esito\":"; jsonStr(j, s_esito);
  j += ",\"esito_installazione\":"; jsonStr(j, s_esitoInst);
  j += ",\"ultimo_controllo\":";
  if (s_ultimoTs > 100000) { char b[24]; rtctime_format(s_ultimoTs, "%Y-%m-%d %H:%M", b, sizeof(b)); jsonStr(j, b); }
  else j += "null";
  j += ",\"durata_ms\":"; j += s_durataMs;
  j += ",\"disponibile\":";
  if (s_haDisp) {
    j += "{\"versione\":"; jsonStr(j, s_disp.versione);
    j += ",\"byte\":"; j += s_disp.byte; j += '}';
  } else j += "null";
  j += ",\"nodi\":[";
  for (int i = 0; i < AGG_NODO_VARIANTI; i++) {
    if (i) j += ',';
    j += "{\"variante\":"; jsonStr(j, NODO_VAR[i]);
    j += ",\"pronta\":"; j += aggiorna_nodo_pronto(i + 1);
    j += ",\"sd_bin\":"; j += s_nodoSdBin[i];
    j += ",\"sd_manifest\":"; j += s_nodoSdMan[i];
    j += ",\"esito\":"; jsonStr(j, s_nodoEsito[i]);
    j += '}';
  }
  j += ']';
  j += ",\"manifest\":"; jsonStr(j, AGGIORNA_URL_BASE "manifest.json");
  j += '}';
  srv.send(200, "application/json", j);
}

// POST /api/aggiorna  modo=spento|avvisa|notte, ogni_h=1..48, ora=0..23
static void handleSet() {
  WebServer& srv = net_server();
  if (!net_webAuthOk()) { srv.requestAuthentication(); return; }
  Preferences p;
  p.begin(NS, false);
  if (srv.hasArg("modo")) {
    const String m = srv.arg("modo");
    const int v = m == "spento" ? 0 : m == "avvisa" ? 1 : m == "notte" ? 2 : -1;
    if (v < 0) { p.end(); srv.send(400, "text/plain", "modo: spento, avvisa o notte"); return; }
    s_modo = (uint8_t)v;
    if (p.getUChar("modo", 255) != s_modo) p.putUChar("modo", s_modo);
  }
  if (srv.hasArg("ogni_h")) {
    const int v = srv.arg("ogni_h").toInt();
    if (v < 1 || v > 48) { p.end(); srv.send(400, "text/plain", "ogni_h: da 1 a 48"); return; }
    s_ogniH = (uint8_t)v;
    if (p.getUChar("ogni_h", 255) != s_ogniH) p.putUChar("ogni_h", s_ogniH);
  }
  if (srv.hasArg("ora")) {
    const int v = srv.arg("ora").toInt();
    if (v < 0 || v > 23 || srv.arg("ora").length() == 0) { p.end(); srv.send(400, "text/plain", "ora: da 0 a 23"); return; }
    s_oraNotte = (uint8_t)v;
    if (p.getUChar("ora", 255) != s_oraNotte) p.putUChar("ora", s_oraNotte);
  }
  p.end();
  handleStato();
}

// Le due azioni si ACCODANO: un download dentro un handler terrebbe la
// richiesta HTTP aperta per decine di secondi, e chi l'ha mandata non
// saprebbe nemmeno se e' arrivata.
static void handleControlla() {
  WebServer& srv = net_server();
  if (!net_webAuthOk()) { srv.requestAuthentication(); return; }
  s_chiestoControllo = true;
  srv.send(200, "text/plain", "OK");
}
static void handleInstalla() {
  WebServer& srv = net_server();
  if (!net_webAuthOk()) { srv.requestAuthentication(); return; }
  if (s_daValidare) { srv.send(409, "text/plain", "il firmware attuale non e' ancora confermato: aspetta due minuti"); return; }
  if (!s_haDisp) { srv.send(409, "text/plain", "nessun aggiornamento disponibile (premi prima Controlla)"); return; }
  s_chiestoInstalla = true;
  srv.send(200, "text/plain", "OK");
}

// ---------------------------------------------------------------------

// I file per i nodi, SENZA autenticazione: sono gli stessi pubblicati su
// GitHub, e il nodo ne verifica firma e impronta. Solo questi quattro nomi.
static void serviFileNodo(const char* path, const char* tipo) {
  WebServer& srv = net_server();
  if (!sd_mounted()) { srv.send(503, "text/plain", "SD non montata"); return; }
  File f = SD.open(path, FILE_READ);
  if (!f) { srv.send(404, "text/plain", "non c'e'"); return; }
  // 1,2 MB a un nodo in LAN: qualche secondo, il budget e' largo.
  web_stream_file(f, tipo, 120000);
  f.close();
}
static void handleNodoManifest() { serviFileNodo(AGG_DIR "/manifest.json", "application/json"); }
static void handleNodoFirma()    { serviFileNodo(AGG_DIR "/manifest.sig", "text/plain"); }
static void handleNodoBinC3()    { serviFileNodo(AGG_DIR "/meteonode-xiao-c3.bin", "application/octet-stream"); }
static void handleNodoBinDoit()  { serviFileNodo(AGG_DIR "/meteonode-doit.bin", "application/octet-stream"); }

void aggiorna_begin() {
  Preferences p;
  p.begin(NS, false);
  s_modo     = p.getUChar("modo", AGGIORNA_MODO_DEFAULT);
  s_ogniH    = p.getUChar("ogni_h", 6);
  s_oraNotte = p.getUChar("ora", 3);
  s_scartata = p.getUInt("scartata", 0);
  for (int i = 0; i < AGG_NODO_VARIANTI; i++) {
    char k[8];
    snprintf(k, sizeof(k), "nb%d", i); s_nodoSdBin[i] = p.getUInt(k, 0);
    snprintf(k, sizeof(k), "nm%d", i); s_nodoSdMan[i] = p.getUInt(k, 0);
    strlcpy(s_nodoEsito[i], "mai controllato da questo avvio", sizeof(s_nodoEsito[i]));
  }
  const uint32_t attesa = p.getUInt("attesa", 0);
  s_mio = numeroDi(app_fw_version());

  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
      st == ESP_OTA_IMG_PENDING_VERIFY) {
    s_daValidare = true;
  }

  // Si era installata una versione e al boot ne gira un'altra: il bootloader
  // e' tornato indietro, cioe' la nuova non e' arrivata a confermarsi.
  if (attesa && attesa != s_mio) {
    if (attesa > s_scartata) { s_scartata = attesa; p.putUInt("scartata", s_scartata); }
    p.remove("attesa");
    char d[120];
    snprintf(d, sizeof(d), "v%u non e' partita bene: tornato alla v%u, e non la riprovo",
             (unsigned)attesa, (unsigned)s_mio);
    ev("aggiornamento_annullato", d);
  }
  p.end();

  WebServer& srv = net_server();
  srv.on("/api/aggiorna",           HTTP_GET,  handleStato);
  srv.on("/api/aggiorna",           HTTP_POST, handleSet);
  srv.on("/api/aggiorna/controlla", HTTP_POST, handleControlla);
  srv.on("/api/aggiorna/installa",  HTTP_POST, handleInstalla);
  srv.on("/aggiorna/manifest.json",         HTTP_GET, handleNodoManifest);
  srv.on("/aggiorna/manifest.sig",          HTTP_GET, handleNodoFirma);
  srv.on("/aggiorna/meteonode-xiao-c3.bin", HTTP_GET, handleNodoBinC3);
  srv.on("/aggiorna/meteonode-doit.bin",    HTTP_GET, handleNodoBinDoit);
  Serial.printf("[aggiorna] %s v%u, modo %u%s\n", HUB_VARIANTE_ID, (unsigned)s_mio, (unsigned)s_modo,
                s_daValidare ? ", DA VERIFICARE" : "");
}

void aggiorna_loop() {
  const uint32_t now = millis();
  if (net_isConnected()) s_wifiVisto = true;

  if (s_pendTipo && rtctime_isSynced()) {
    app_evento(s_pendTipo, s_pendDet);
    s_pendTipo = nullptr;
  }

#ifdef PROVA_ROLLBACK
  // Firmware guasto APPOSTA (tools/pubblica.py --guasto): riparte 30 s dopo
  // l'avvio, cioe' prima di confermarsi, ed e' esattamente cio' che il
  // bootloader deve riconoscere tornando alla versione di prima. Solo se e'
  // davvero da verificare: caricato via USB non c'e' niente a cui tornare, e
  // ripartirebbe per sempre.
  if (s_daValidare && now > 30000) {
    Serial.println("[aggiorna] PROVA_ROLLBACK: riparto prima di confermarmi");
    delay(100);
    ESP.restart();
  }
#endif

  // La conferma: due minuti di loop() vivo con il WiFi visto almeno una
  // volta. Prima, nessun aggiornamento nuovo: si installerebbe sopra una
  // versione che non si sa ancora se tornera' indietro.
  if (s_daValidare) {
    if (s_wifiVisto && now >= VALIDA_MS) {
      esp_ota_mark_app_valid_cancel_rollback();
      s_daValidare = false;
      Preferences p;
      p.begin(NS, false);
      p.remove("attesa");
      p.end();
      char d[96];
      snprintf(d, sizeof(d), "v%u gira da 2 minuti con il WiFi: confermata", (unsigned)s_mio);
      ev("firmware_confermato", d);
    }
    return;
  }
  if (!net_isConnected()) return;

  if (s_chiestoInstalla) {
    s_chiestoInstalla = false;
    controlla();                 // il manifest di adesso, non quello di ore fa
    if (s_haDisp) installa();    // se torna, e' fallita
    return;
  }
  if (s_chiestoControllo) { s_chiestoControllo = false; controlla(); return; }

  if (s_modo == 0 || !rtctime_isSynced()) return;
  if ((int32_t)(now - s_prossimoMs) >= 0) { controlla(); return; }

  if (s_modo == 2 && s_haDisp) {
    struct tm t;
    if (rtctime_nowLocal(&t) && t.tm_hour == s_oraNotte && t.tm_yday != s_ultimaNotte) {
      // Un tentativo per notte: se fallisce si riprova la notte dopo, non
      // ogni giro di loop() fino alle quattro.
      s_ultimaNotte = t.tm_yday;
      controlla();
      if (s_haDisp) installa();
    }
  }
}

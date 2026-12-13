#include "aggiorna_nodo.h"
#include "aggiorna_chiave.h"
#include "net_ota.h"        // net_isConnected()

#include <WiFi.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_task_wdt.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <mbedtls/base64.h>

// Vedi aggiorna_nodo.h: il firmware nuovo resta "da verificare" finche' non
// lo diciamo noi. Linkage C, o il linker terrebbe la versione weak del core.
extern "C" bool verifyRollbackLater() { return true; }

static const char* NS = "aggn";
static const uint32_t WIFI_ATTESA_MS = 180000;   // chiesto, ma il WiFi non sale: si rinuncia

static uint32_t s_mio = 0;
static bool     s_daVerificare = false;
static uint8_t  s_esito = AGG_NESSUNO;
static uint8_t  s_scartata = 0;
static bool     s_chiesto = false;
static uint8_t  s_ip[4] = {0};
static uint16_t s_numero = 0;
static uint32_t s_chiestoMs = 0;

static uint32_t numeroDi(const char* v) {
  while (*v && !isdigit((unsigned char)*v)) v++;
  return (uint32_t)strtoul(v, nullptr, 10);
}

static void salvaEsito(uint8_t e) {
  s_esito = e;
  Preferences p;
  if (!p.begin(NS, false)) return;
  if (p.getUChar("esito", 255) != e) p.putUChar("esito", e);
  p.end();
}

static void togliRichiesta() {
  s_chiesto = false;
  Preferences p;
  if (!p.begin(NS, false)) return;
  if (p.isKey("ip")) p.remove("ip");
  p.end();
}

void aggn_begin(const char* fwVersion) {
  s_mio = numeroDi(fwVersion);
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
      st == ESP_OTA_IMG_PENDING_VERIFY) {
    s_daVerificare = true;
  }
  Preferences p;
  if (!p.begin(NS, false)) return;
  s_esito    = p.getUChar("esito", AGG_NESSUNO);
  s_scartata = p.getUChar("scartata", 0);
  // Installata una versione, e al boot ne gira un'altra: il bootloader e'
  // tornato indietro, cioe' la nuova non e' arrivata a confermarsi.
  const uint32_t attesa = p.getUChar("attesa", 0);
  if (attesa && attesa != s_mio) {
    s_scartata = (uint8_t)attesa;
    p.putUChar("scartata", s_scartata);
    p.remove("attesa");
    s_esito = AGG_INDIETRO;
    p.putUChar("esito", s_esito);
    Serial.printf("[aggiorna] v%u non e' partita bene: tornato alla v%u\n", (unsigned)attesa, (unsigned)s_mio);
  }
  if (p.isKey("ip")) {
    const uint32_t ip = p.getULong("ip", 0);
    memcpy(s_ip, &ip, 4);
    s_numero = p.getUShort("num", 0);
    s_chiesto = ip != 0;
    s_chiestoMs = millis();
  }
  p.end();
  if (s_daVerificare) Serial.printf("[aggiorna] v%u DA VERIFICARE: si conferma al primo DATA consegnato\n", (unsigned)s_mio);
}

void aggn_chiedi(const uint8_t ip[4], uint16_t numero) {
  memcpy(s_ip, ip, 4);
  s_numero = numero;
  s_chiesto = true;
  s_chiestoMs = millis();
  uint32_t v;
  memcpy(&v, ip, 4);
  Preferences p;
  if (!p.begin(NS, false)) return;
  p.putULong("ip", v);
  p.putUShort("num", numero);
  p.end();
  Serial.printf("[aggiorna] l'hub %u.%u.%u.%u propone la v%u\n", ip[0], ip[1], ip[2], ip[3], (unsigned)numero);
}

bool    aggn_chiesto()       { return s_chiesto; }
bool    aggn_da_verificare() { return s_daVerificare; }
uint8_t aggn_esito()         { return s_esito; }
uint8_t aggn_scartata()      { return s_scartata; }

const char* aggn_esito_testo(uint8_t e) {
  switch (e) {
    case AGG_NESSUNO:   return "mai provato";
    case AGG_OK:        return "aggiornato e confermato";
    case AGG_HUB:       return "hub non raggiungibile o file mancanti";
    case AGG_FIRMA:     return "firma del manifest NON valida";
    case AGG_VOCE:      return "nessuna versione piu' nuova per questa scheda";
    case AGG_DOWNLOAD:  return "download interrotto o dimensione sbagliata";
    case AGG_SHA:       return "impronta SHA-256 diversa dal manifest";
    case AGG_SCRITTURA: return "scrittura della partizione fallita";
    case AGG_INDIETRO:  return "installato ma non partito: tornato indietro";
    case AGG_SCARTATA:  return "versione gia' scartata una volta";
    case AGG_WIFI:      return "il WiFi non e' salito";
    default:            return "?";
  }
}

void aggn_consegnato() {
  if (!s_daVerificare) return;
#ifdef PROVA_ROLLBACK
  // Firmware guasto APPOSTA (tools/pubblica.py --guasto): riparte invece di
  // confermarsi, ed e' cio' che il bootloader deve riconoscere tornando al
  // precedente. Caricato via USB non e' mai "da verificare": non scatta.
  Serial.println("[aggiorna] PROVA_ROLLBACK: riparto invece di confermarmi");
  delay(100);
  ESP.restart();
#endif
  esp_ota_mark_app_valid_cancel_rollback();
  s_daVerificare = false;
  Preferences p;
  if (p.begin(NS, false)) {
    // Confermata una versione installata dall'hub: esito OK. Una caricata a
    // mano (nessuna "attesa") non cambia l'esito dell'ultimo tentativo.
    if (p.getUChar("attesa", 0) == s_mio) { p.remove("attesa"); s_esito = AGG_OK; p.putUChar("esito", s_esito); }
    p.end();
  }
  Serial.printf("[aggiorna] v%u confermata: DATA consegnato all'hub\n", (unsigned)s_mio);
}

// ---------------------------------------------------------------------
//  HTTP minimo: una GET in HTTP/1.0 verso l'hub. HTTPClient costerebbe
//  flash che sul DOIT non c'e', e qui basta leggere codice e lunghezza.
// ---------------------------------------------------------------------
static int httpApri(NetworkClient& c, const char* path, int* lunghezza) {
  *lunghezza = -1;
  const IPAddress ip(s_ip[0], s_ip[1], s_ip[2], s_ip[3]);
  c.setTimeout(10000);
  if (!c.connect(ip, 80, 5000)) return -1;
  c.printf("GET %s HTTP/1.0\r\nHost: %u.%u.%u.%u\r\nConnection: close\r\n\r\n",
           path, s_ip[0], s_ip[1], s_ip[2], s_ip[3]);
  String riga = c.readStringUntil('\n');
  if (riga.length() < 12) return -2;
  const int codice = riga.substring(9, 12).toInt();
  for (;;) {
    riga = c.readStringUntil('\n');
    riga.trim();
    if (riga.length() == 0) break;
    if (riga.length() > 15 && riga.substring(0, 15).equalsIgnoreCase("Content-Length:"))
      *lunghezza = riga.substring(15).toInt();
  }
  return codice;
}

static bool httpTesto(const char* path, String& out, size_t massimo) {
  NetworkClient c;
  int len;
  if (httpApri(c, path, &len) != 200 || len <= 0 || (size_t)len > massimo) { c.stop(); return false; }
  out = "";
  out.reserve(len);
  const uint32_t t0 = millis();
  while ((int)out.length() < len && millis() - t0 < 10000) {
    while (c.available() && (int)out.length() < len) out += (char)c.read();
    if (!c.connected() && !c.available()) break;
    delay(1);
  }
  c.stop();
  return (int)out.length() == len;
}

// ---------------------------------------------------------------------
//  Firma e manifest: gli stessi controlli dell'hub (aggiorna.cpp)
// ---------------------------------------------------------------------
static bool firmaBuona(const String& manifest, const String& firmaB64) {
  String pulita;
  for (size_t i = 0; i < firmaB64.length(); i++)
    if (!isspace((unsigned char)firmaB64[i])) pulita += firmaB64[i];
  uint8_t firma[160];
  size_t lf = 0;
  if (mbedtls_base64_decode(firma, sizeof(firma), &lf, (const uint8_t*)pulita.c_str(), pulita.length()) != 0) return false;
  uint8_t h[32];
  if (mbedtls_sha256((const uint8_t*)manifest.c_str(), manifest.length(), h, 0) != 0) return false;
  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  int r = mbedtls_pk_parse_public_key(&pk, (const uint8_t*)AGGIORNA_CHIAVE_PEM, sizeof(AGGIORNA_CHIAVE_PEM));
  if (r == 0) r = mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, h, sizeof(h), firma, lf);
  mbedtls_pk_free(&pk);
  return r == 0;
}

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

// ---------------------------------------------------------------------
static void fallito(uint8_t esito) {
  salvaEsito(esito);
  Serial.printf("[aggiorna] fallito: %s\n", aggn_esito_testo(esito));
}

static void esegui() {
  togliRichiesta();   // prima di tutto: un tentativo che pianta il nodo non si ripete da solo
  Serial.printf("[aggiorna] provo la v%u dall'hub\n", (unsigned)s_numero);

  String man, firma;
  if (!httpTesto("/aggiorna/manifest.json", man, 8192) ||
      !httpTesto("/aggiorna/manifest.sig", firma, 512)) { fallito(AGG_HUB); return; }
  if (!firmaBuona(man, firma)) { fallito(AGG_FIRMA); return; }

  const int i = man.indexOf("\"" NODO_VARIANTE_ID "\"");
  const int a = i < 0 ? -1 : man.indexOf('{', i);
  const int b = a < 0 ? -1 : man.indexOf('}', a);
  if (b < 0) { fallito(AGG_VOCE); return; }
  const String o = man.substring(a, b);
  uint32_t numero = 0, byte = 0;
  char sha[65] = "";
  if (!campoNum(o, "numero", &numero) || !campoNum(o, "byte", &byte) ||
      !campoStr(o, "sha256", sha, sizeof(sha)) || strlen(sha) != 64 || byte < 100000) { fallito(AGG_VOCE); return; }
  if (numero <= s_mio) { fallito(AGG_VOCE); return; }
  if (numero == s_scartata) { fallito(AGG_SCARTATA); return; }

  NetworkClient c;
  int len;
  const int codice = httpApri(c, "/aggiorna/" NODO_VARIANTE_ID ".bin", &len);
  if (codice != 200 || len != (int)byte) { c.stop(); fallito(codice == 200 ? AGG_DOWNLOAD : AGG_HUB); return; }
  if (!Update.begin(len)) { c.stop(); fallito(AGG_SCRITTURA); return; }

  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  static uint8_t buf[2048];
  int letti = 0;
  uint32_t ultimoDato = millis();
  bool scritturaKo = false;
  const uint32_t t0 = millis();
  while (letti < len) {
    esp_task_wdt_reset();   // decine di secondi: il watchdog del loop va alimentato
    const int av = c.available();
    if (av > 0) {
      int quanti = av < (int)sizeof(buf) ? av : (int)sizeof(buf);
      if (quanti > len - letti) quanti = len - letti;
      const int n = c.read(buf, quanti);
      if (n > 0) {
        mbedtls_sha256_update(&ctx, buf, n);
        if (Update.write(buf, n) != (size_t)n) { scritturaKo = true; break; }
        letti += n;
        ultimoDato = millis();
      }
    } else {
      if (!c.connected()) break;
      if (millis() - ultimoDato > 15000) break;
      delay(1);
    }
  }
  c.stop();
  uint8_t h[32];
  mbedtls_sha256_finish(&ctx, h);
  mbedtls_sha256_free(&ctx);
  if (scritturaKo || letti != len) {
    Update.abort();   // non opzionale: CLAUDE.md alla radice, seconda regola
    fallito(scritturaKo ? AGG_SCRITTURA : AGG_DOWNLOAD);
    return;
  }
  char hex[65];
  for (int k = 0; k < 32; k++) snprintf(hex + k * 2, 3, "%02x", h[k]);
  if (strcasecmp(hex, sha) != 0) { Update.abort(); fallito(AGG_SHA); return; }
  if (!Update.end(true)) { fallito(AGG_SCRITTURA); return; }

  Preferences p;
  if (p.begin(NS, false)) { p.putUChar("attesa", (uint8_t)numero); p.end(); }
  Serial.printf("[aggiorna] v%u scritta in %lu s: riavvio\n", (unsigned)numero, (unsigned long)((millis() - t0) / 1000));
  delay(300);
  ESP.restart();
}

void aggn_loop() {
  if (!s_chiesto) return;
  // Mai sopra un firmware non ancora confermato: se tornasse indietro, non
  // si saprebbe piu' quale delle due versioni ha fallito.
  if (s_daVerificare) return;
  if (!net_isConnected()) {
    if (millis() - s_chiestoMs > WIFI_ATTESA_MS) { togliRichiesta(); fallito(AGG_WIFI); }
    return;
  }
  esegui();
}

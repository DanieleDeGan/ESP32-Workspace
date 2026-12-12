#include "net_cfg.h"
#include <Preferences.h>

// secrets.h e' facoltativo: senza, la scheda parte senza credenziali e apre
// il portale. Con, i suoi valori seminano la NVS al primo avvio (e basta).
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef OTA_HOSTNAME
#define OTA_HOSTNAME "meteohub"
#endif
#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""
#endif
#ifndef WEB_USER
#define WEB_USER ""
#endif
#ifndef WEB_PASS
#define WEB_PASS ""
#endif
#ifndef ESPNOW_KEY
#define ESPNOW_KEY ""
#endif

static const char* NS = "rete";

static char s_ssid[33], s_pass[65], s_ssidP[33], s_passP[65];
static char s_wuser[33], s_wpass[65], s_ota[65], s_host[33];
static bool s_inProva = false;

// Il segnaposto di secrets.h.example non e' una rete: copiato in NVS, la
// scheda proverebbe per sempre a collegarsi a "NomeDellaTuaRete" invece di
// aprire il portale.
static bool segnaposto(const char* v) {
  return strcmp(v, "NomeDellaTuaRete") == 0 || strcmp(v, "PasswordDellaTuaRete") == 0;
}

static void leggi(Preferences& p, const char* k, char* out, size_t cap) {
  String v = p.getString(k, "");
  strlcpy(out, v.c_str(), cap);
}

static void scriviSeCambia(const char* k, const char* nuovo) {
  Preferences p;
  p.begin(NS, false);
  if (p.getString(k, "") != nuovo) p.putString(k, nuovo);
  p.end();
}

// Una chiave mai scritta prende il valore compilato. Solo se non c'e':
// una chiave scritta, anche vuota, e' una scelta e resta.
static void semina(Preferences& p, const char* k, const char* compilato) {
  if (p.isKey(k)) return;
  if (segnaposto(compilato)) compilato = "";
  p.putString(k, compilato);
  Serial.printf("[cfg] '%s' seminata da secrets.h (%s)\n", k, *compilato ? "valore" : "vuota");
}

void cfg_begin() {
  Preferences p;
  p.begin(NS, false);
  semina(p, "ssid",  WIFI_SSID);
  semina(p, "pass",  WIFI_PASSWORD);
  semina(p, "wuser", WEB_USER);
  semina(p, "wpass", WEB_PASS);
  semina(p, "ota",   OTA_PASSWORD);
  semina(p, "host",  OTA_HOSTNAME);

  leggi(p, "ssid",   s_ssid,  sizeof(s_ssid));
  leggi(p, "pass",   s_pass,  sizeof(s_pass));
  leggi(p, "ssid_p", s_ssidP, sizeof(s_ssidP));
  leggi(p, "pass_p", s_passP, sizeof(s_passP));
  leggi(p, "wuser",  s_wuser, sizeof(s_wuser));
  leggi(p, "wpass",  s_wpass, sizeof(s_wpass));
  leggi(p, "ota",    s_ota,   sizeof(s_ota));
  leggi(p, "host",   s_host,  sizeof(s_host));
  p.end();

  if (!s_host[0]) strlcpy(s_host, "meteohub", sizeof(s_host));

  // Una prova rimasta a meta' (la scheda e' ripartita mentre provava le
  // credenziali nuove): non si sa se fossero buone, quindi si tengono le
  // nuove ma con la copia precedente ancora pronta. La prima connessione
  // riuscita la conferma (net_ota.cpp), un fallimento torna indietro.
  s_inProva = s_ssidP[0] != '\0';
  Serial.printf("[cfg] rete \"%s\"%s, host %s, web %s\n", s_ssid,
                s_inProva ? " (in prova)" : "", s_host, s_wuser[0] ? "con login" : "SENZA login");
}

const char* cfg_ssid()     { return s_ssid; }
const char* cfg_pass()     { return s_pass; }
const char* cfg_web_user() { return s_wuser; }
const char* cfg_web_pass() { return s_wpass; }
const char* cfg_ota_pass() { return s_ota; }
const char* cfg_host()     { return s_host; }
bool cfg_ha_wifi()         { return s_ssid[0] != '\0'; }

// La chiave delle credenziali via ESP-NOW (v96): 32 cifre esadecimali in NVS
// ("espnow_k"), seminate da ESPNOW_KEY di secrets.h. Diversa dalle altre in un
// punto: una chiave assente o vuota NON e' una scelta, quindi si semina anche
// sopra un valore vuoto -- un firmware pubblico (senza secrets.h) caricato per
// primo non deve impedire di darla dopo.
static bool hex16(const char* s, uint8_t out[16]) {
  if (strlen(s) != 32) return false;
  for (int i = 0; i < 16; i++) {
    char b[3] = { s[2 * i], s[2 * i + 1], 0 };
    char* fine = nullptr;
    const long v = strtol(b, &fine, 16);
    if (fine != b + 2) return false;
    out[i] = (uint8_t)v;
  }
  // Tutti zeri e' il segnaposto di secrets.h.example, non una chiave.
  for (int i = 0; i < 16; i++) if (out[i]) return true;
  return false;
}

bool cfg_espnow_key(uint8_t out[16]) {
  Preferences p;
  if (!p.begin(NS, false)) return false;
  String k = p.getString("espnow_k", "");
  uint8_t prova[16];
  if (!hex16(k.c_str(), prova) && hex16(ESPNOW_KEY, prova)) {
    p.putString("espnow_k", ESPNOW_KEY);
    Serial.println("[cfg] chiave ESP-NOW seminata da secrets.h");
    k = ESPNOW_KEY;
  }
  p.end();
  return hex16(k.c_str(), out);
}
bool cfg_wifi_in_prova()   { return s_inProva; }

void cfg_wifi_nuove(const char* ssid, const char* pass) {
  // Le precedenti si salvano solo se non c'e' gia' una prova in corso: due
  // salvataggi di fila (il primo sbagliato) devono poter tornare alla rete
  // che funzionava, non alla prima prova fallita.
  if (!s_inProva) {
    strlcpy(s_ssidP, s_ssid, sizeof(s_ssidP));
    strlcpy(s_passP, s_pass, sizeof(s_passP));
    scriviSeCambia("ssid_p", s_ssidP);
    scriviSeCambia("pass_p", s_passP);
  }
  strlcpy(s_ssid, ssid, sizeof(s_ssid));
  strlcpy(s_pass, pass, sizeof(s_pass));
  scriviSeCambia("ssid", s_ssid);
  scriviSeCambia("pass", s_pass);
  // Anche senza precedenti (primo avvio) e' una prova: se fallisce si torna
  // a "nessuna rete", cioe' al portale, invece di insistere con una password
  // sbagliata.
  s_inProva = true;
}

void cfg_wifi_conferma() {
  if (!s_inProva) return;
  s_inProva = false;
  s_ssidP[0] = s_passP[0] = '\0';
  Preferences p;
  p.begin(NS, false);
  p.remove("ssid_p");
  p.remove("pass_p");
  p.end();
}

void cfg_wifi_annulla() {
  if (!s_inProva) return;
  strlcpy(s_ssid, s_ssidP, sizeof(s_ssid));
  strlcpy(s_pass, s_passP, sizeof(s_pass));
  scriviSeCambia("ssid", s_ssid);
  scriviSeCambia("pass", s_pass);
  cfg_wifi_conferma();   // via la copia precedente: ora e' tornata corrente
}

void cfg_set_host(const char* host) {
  if (!host || !*host) return;
  strlcpy(s_host, host, sizeof(s_host));
  scriviSeCambia("host", s_host);
}

void cfg_set_web(const char* user, const char* pass) {
  if (!user) return;
  strlcpy(s_wuser, user, sizeof(s_wuser));
  scriviSeCambia("wuser", s_wuser);
  if (pass && *pass) {
    strlcpy(s_wpass, pass, sizeof(s_wpass));
    scriviSeCambia("wpass", s_wpass);
  }
}

#include "nodi_config.h"
#include "remote_nodes.h"   // REMOTE_MAX_NODES, remote_get(): dal nome al MAC
#include "net_ota.h"        // net_server(), net_webAuthOk()
#include "web_ui.h"         // app_evento()
#include "rtc_time.h"
#include "net_cfg.h"        // cfg_espnow_key(), le credenziali dell'hub
#include <Preferences.h>

static const char*    NS    = "nodicfg";
static const uint32_t MAGIC = 0x4E434631;   // "NCF1"

struct Voce {
  bool    usato;
  uint8_t mac[6];
  NodoCfg c;
};
static Voce s_voci[REMOTE_MAX_NODES] = {};

// Una dissociazione confermata, da eseguire dal loop(). Una sola alla volta
// basta: il nodo conferma con tre richieste a pochi ms, il loop() le prende
// tutte prima di un altro nodo.
static uint8_t s_daDimenticare[6] = {0};
static bool    s_daDimenticareOk  = false;

// Quello che va in NVS: niente revNodo ne' ultimaRichiesta, che si
// reimparano alla prima richiesta. Una struct a se' e non NodoCfg, cosi'
// aggiungere un campo di sola RAM non rende illeggibile quello salvato.
struct __attribute__((packed)) Blob {
  uint32_t magic;
  uint32_t rev;
  uint16_t intervalloS;
  uint8_t  ogni;
  uint16_t sogliaMv;
  uint8_t  sonno;
  uint16_t azioni;
};

static void chiave(const uint8_t mac[6], char out[13]) {
  snprintf(out, 13, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static Voce* trova(const uint8_t mac[6], bool crea) {
  Voce* libera = nullptr;
  for (auto& v : s_voci) {
    if (v.usato && memcmp(v.mac, mac, 6) == 0) return &v;
    if (!v.usato && !libera) libera = &v;
  }
  if (!crea || !libera) return nullptr;
  *libera = {};
  libera->usato = true;
  memcpy(libera->mac, mac, 6);
  return libera;
}

static void salva(const Voce* v) {
  Blob b = { MAGIC, v->c.rev, v->c.intervalloS, v->c.ogni, v->c.sogliaMv,
             (uint8_t)(v->c.sonno ? 1 : 0), v->c.azioni };
  char k[13];
  chiave(v->mac, k);
  Preferences p;
  if (!p.begin(NS, false)) return;
  Blob vecchio;
  // Si scrive solo se cambia: una richiesta "niente" ogni cinque minuti non
  // deve diventare una cancellazione di flash ogni cinque minuti.
  if (p.getBytes(k, &vecchio, sizeof(vecchio)) != sizeof(vecchio) || memcmp(&vecchio, &b, sizeof(b)) != 0)
    p.putBytes(k, &b, sizeof(b));
  p.end();
}

// La risposta che il task di EspNowLink mandera' alla prossima richiesta.
static void preparaRisposta(const Voce* v) {
  link_message_t r = {};
  r.seq        = v->c.rev;
  r.value[0]   = v->c.intervalloS;
  r.value[1]   = v->c.ogni;
  r.value[2]   = v->c.sogliaMv;
  r.battery_mv = (v->c.sonno ? LINK_CFG_SONNO : 0) | v->c.azioni;
  Link_Hub_SetConfigReply(v->mac, &r);
}

void nodicfg_begin() {
  // La chiave delle credenziali (v96): senza, la libreria non manda niente e
  // i nodi restano con quelle che hanno.
  uint8_t k[16];
  if (cfg_espnow_key(k)) { Link_SetKey(k); Serial.println("[nodicfg] chiave ESP-NOW presente"); }
  else Serial.println("[nodicfg] nessuna chiave ESP-NOW: le credenziali non si distribuiscono");
  memset(k, 0, sizeof(k));

  Preferences p;
  if (p.begin(NS, true)) {
    for (int i = 0; i < remote_count(); i++) {
      RemoteNode n;
      if (!remote_get(i, &n)) continue;
      char k[13];
      chiave(n.mac, k);
      Blob b;
      if (p.getBytes(k, &b, sizeof(b)) != sizeof(b) || b.magic != MAGIC) continue;
      Voce* v = trova(n.mac, true);
      if (!v) break;
      v->c.noto = true;
      v->c.rev = b.rev;
      v->c.intervalloS = b.intervalloS;
      v->c.ogni = b.ogni;
      v->c.sogliaMv = b.sogliaMv;
      v->c.sonno = b.sonno != 0;
      v->c.azioni = b.azioni;
      // La revisione del nodo non si sa finche' non chiede: la risposta si
      // prepara comunque, e la libreria la manda solo se e' diversa.
      preparaRisposta(v);
    }
    p.end();
  }
}

void nodicfg_on_req(const uint8_t mac[6], const link_message_t& req) {
  Voce* v = trova(mac, true);
  if (!v) return;
  NodoCfg& c = v->c;
  const bool primaVolta = !c.noto;
  c.ultimaRichiesta = rtctime_now();
  c.revNodo = req.seq;
  c.saDissociarsi = (req.battery_mv & LINK_CFG_SA_DISSOCIARSI) != 0;
  c.saWifi = Link_CfgReqGetExt(&req, &c.wifiImpronta, &c.fw);

  // Dissociazione confermata: il nodo ha la revisione che la chiedeva e sta
  // per dimenticare l'hub. Lo si dimentica anche qui, dal loop() (vedi
  // nodicfg_loop): se restasse nel registro, al suo HELLO la libreria gli
  // risponderebbe WELCOME anche a finestra chiusa, e saremmo da capo.
  if (c.noto && req.seq == c.rev && c.rev > 0 && (c.azioni & LINK_CFG_AZ_DISSOCIATI)) {
    memcpy(s_daDimenticare, mac, 6);
    s_daDimenticareOk = true;
    return;
  }

  const uint16_t intNodo  = (isfinite(req.value[0]) && req.value[0] > 0) ? (uint16_t)req.value[0] : 0;
  const uint8_t  ogniNodo = (isfinite(req.value[1]) && req.value[1] > 0) ? (uint8_t)req.value[1] : 1;
  const bool     sonnoNodo = (req.battery_mv & LINK_CFG_SONNO) != 0;

  if (primaVolta || req.seq >= c.rev) {
    // Niente in attesa (o l'hub e' indietro, per esempio NVS persa): l'hub
    // ADOTTA i valori del nodo. Le azioni erano della revisione appena
    // confermata: eseguite, si tolgono.
    const bool confermata = !primaVolta && c.rev > 0 && req.seq == c.rev && c.azioni;
    c.noto = true;
    c.rev = req.seq;
    if (intNodo) c.intervalloS = intNodo;
    c.ogni = ogniNodo;
    c.sonno = sonnoNodo;
    c.azioni = 0;
    salva(v);
    preparaRisposta(v);
    if (confermata) app_evento("config_nodo", "azioni eseguite dal nodo");
  }
  // Altrimenti c'e' una revisione in attesa: la risposta pronta e' gia'
  // quella giusta, e il task di EspNowLink l'ha gia' mandata.
}

bool nodicfg_get(const uint8_t mac[6], NodoCfg* out) {
  Voce* v = trova(mac, false);
  if (!v) return false;
  if (out) *out = v->c;
  return true;
}

bool nodicfg_set(const uint8_t mac[6], uint16_t intervalloS, uint8_t ogni,
                 uint16_t sogliaMv, bool sonno, uint16_t azioni, const char** errore) {
  const char* e = nullptr;
  if (intervalloS < NODICFG_INTERVALLO_MIN || intervalloS > NODICFG_INTERVALLO_MAX) e = "intervallo fuori dai limiti (2..3600 s)";
  else if (ogni < 1 || ogni > NODICFG_OGNI_MAX) e = "ogni quanti risvegli chiedere: da 1 a 24";
  else if (sogliaMv != 0 && (sogliaMv < NODICFG_SOGLIA_MIN || sogliaMv > NODICFG_SOGLIA_MAX)) e = "soglia di batteria: 0 oppure da 3000 a 4200 mV";
  Voce* v = e ? nullptr : trova(mac, false);
  if (!e && (!v || !v->c.noto)) e = "il nodo non ha mai chiesto una configurazione: firmware senza configurazione remota";
  if (e) { if (errore) *errore = e; return false; }

  NodoCfg& c = v->c;
  c.rev = (c.rev > c.revNodo ? c.rev : c.revNodo) + 1;
  c.intervalloS = intervalloS;
  c.ogni = ogni;
  c.sogliaMv = sogliaMv;
  c.sonno = sonno;
  c.azioni = azioni;
  salva(v);
  preparaRisposta(v);
  return true;
}

void nodicfg_dimentica(const uint8_t mac[6]) {
  Voce* v = trova(mac, false);
  if (v) *v = {};
  char k[13];
  chiave(mac, k);
  Preferences p;
  if (p.begin(NS, false)) {
    if (p.isKey(k)) p.remove(k);
    p.end();
  }
}

bool nodicfg_dissocia(const uint8_t mac[6], const char** errore) {
  Voce* v = trova(mac, false);
  const char* e = nullptr;
  if (!v || !v->c.noto) e = "il nodo non ha mai chiesto una configurazione";
  else if (!v->c.saDissociarsi)
    e = v->c.ultimaRichiesta ? "il firmware del nodo non sa dissociarsi (serve MeteoNode_C3 v26)"
                             : "il nodo non ha ancora chiesto da quando l'hub e' acceso: riprova fra un ciclo";
  if (e) { if (errore) *errore = e; return false; }
  const NodoCfg& c = v->c;
  return nodicfg_set(mac, c.intervalloS, c.ogni, c.sogliaMv, c.sonno,
                     c.azioni | LINK_CFG_AZ_DISSOCIATI, errore);
}

// Le credenziali che l'hub distribuisce sono quelle con cui e' collegato
// ADESSO, mai quelle in prova dal portale: a un nodo si mandano solo
// credenziali che si sa che funzionano. Si controlla ogni 10 s; la libreria
// ricalcola l'impronta solo quando cambiano.
static void wifiDaDistribuire() {
  static uint32_t ultimo = 0;
  static char ssid[33] = "", pass[65] = "";
  if (millis() - ultimo < 10000 && ultimo != 0) return;
  ultimo = millis();
  if (!net_isConnected() || cfg_wifi_in_prova() || !Link_HasKey()) return;
  if (strcmp(ssid, cfg_ssid()) == 0 && strcmp(pass, cfg_pass()) == 0 && Link_Hub_WifiImpronta()) return;
  strlcpy(ssid, cfg_ssid(), sizeof(ssid));
  strlcpy(pass, cfg_pass(), sizeof(pass));
  if (Link_Hub_SetWifi(ssid, pass))
    Serial.printf("[nodicfg] credenziali da distribuire: rete \"%s\", impronta %08lx\n", ssid,
                  (unsigned long)Link_Hub_WifiImpronta());
}

void nodicfg_loop() {
  wifiDaDistribuire();
  if (!s_daDimenticareOk) return;
  s_daDimenticareOk = false;
  uint8_t mac[6];
  memcpy(mac, s_daDimenticare, 6);
  char nome[24] = "?";
  for (int i = 0; i < remote_count(); i++) {
    RemoteNode n;
    if (remote_get(i, &n) && memcmp(n.mac, mac, 6) == 0) { snprintf(nome, sizeof(nome), "%s", n.nome); break; }
  }
  const bool ok = remote_forget(mac);
  nodicfg_dimentica(mac);
  char d[80];
  snprintf(d, sizeof(d), "%s: dissociato su sua conferma%s", nome, ok ? "" : " (non era nel registro)");
  app_evento("config_nodo", d);
}

// ---------------------------------------------------------------------
//  Rotte: GET/POST /api/nodi/config?nodo=NOME
// ---------------------------------------------------------------------
static bool macDaNome(const String& nome, uint8_t mac[6], RemoteNode* nodo) {
  for (int i = 0; i < remote_count(); i++) {
    RemoteNode n;
    if (remote_get(i, &n) && nome == n.nome) { memcpy(mac, n.mac, 6); if (nodo) *nodo = n; return true; }
  }
  return false;
}

static void jsonConfig(const RemoteNode& n, const NodoCfg* c) {
  String j = "{\"nodo\":\"";
  j += n.nome;
  j += "\",\"noto\":";
  j += (c && c->noto) ? "true" : "false";
  if (c && c->noto) {
    j += ",\"rev\":" + String(c->rev);
    j += ",\"rev_nodo\":" + String(c->revNodo);
    j += ",\"in_attesa\":"; j += (c->rev != c->revNodo) ? "true" : "false";
    j += ",\"intervallo_s\":" + String(c->intervalloS);
    j += ",\"ogni\":" + String(c->ogni);
    j += ",\"soglia_mv\":" + String(c->sogliaMv);
    j += ",\"sonno\":"; j += c->sonno ? "true" : "false";
    j += ",\"riavvia\":"; j += (c->azioni & LINK_CFG_AZ_RIAVVIA) ? "true" : "false";
    j += ",\"azzera\":"; j += (c->azioni & LINK_CFG_AZ_AZZERA) ? "true" : "false";
    j += ",\"dissocia\":"; j += (c->azioni & LINK_CFG_AZ_DISSOCIATI) ? "true" : "false";
    j += ",\"sa_dissociarsi\":"; j += c->saDissociarsi ? "true" : "false";
    // Le credenziali del WiFi (v96): allineate se l'impronta del nodo e'
    // quella dell'hub. "da_mandare" si risolve alla prossima richiesta.
    j += ",\"wifi\":\"";
    if (!c->saWifi)                         j += "non_supportato";
    else if (!Link_Hub_WifiImpronta())      j += "hub_senza_chiave_o_rete";
    else if (c->wifiImpronta == Link_Hub_WifiImpronta()) j += "allineate";
    else                                    j += "da_mandare";
    j += "\"";
    if (c->fw) j += ",\"fw\":" + String(c->fw);
    // Quanto puo' metterci al massimo un cambio ad arrivare: un nodo che
    // dorme chiede una volta ogni N risvegli. La UI lo dice prima di salvare.
    const uint32_t attesa = c->sonno ? (uint32_t)c->ogni * c->intervalloS : c->intervalloS;
    j += ",\"arriva_entro_s\":" + String(attesa);
    j += ",\"ultima_richiesta\":";
    if (c->ultimaRichiesta > 100000) {
      char b[24];
      rtctime_format(c->ultimaRichiesta, "%Y-%m-%d %H:%M:%S", b, sizeof(b));
      j += "\""; j += b; j += "\"";
    } else j += "null";
  }
  j += '}';
  net_server().send(200, "application/json", j);
}

static void handleGet() {
  WebServer& srv = net_server();
  if (!net_webAuthOk()) { srv.requestAuthentication(); return; }
  uint8_t mac[6];
  RemoteNode n;
  if (!macDaNome(srv.arg("nodo"), mac, &n)) { srv.send(404, "text/plain", "nodo sconosciuto"); return; }
  NodoCfg c;
  const bool ha = nodicfg_get(mac, &c);
  jsonConfig(n, ha ? &c : nullptr);
}

// POST: i campi assenti restano come sono. riavvia=1 aggiunge l'azione.
static void handleSet() {
  WebServer& srv = net_server();
  if (!net_webAuthOk()) { srv.requestAuthentication(); return; }
  uint8_t mac[6];
  RemoteNode n;
  if (!macDaNome(srv.arg("nodo"), mac, &n)) { srv.send(404, "text/plain", "nodo sconosciuto"); return; }
  NodoCfg c;
  if (!nodicfg_get(mac, &c) || !c.noto) {
    srv.send(409, "text/plain", "il nodo non ha mai chiesto una configurazione: firmware senza configurazione remota");
    return;
  }
  const uint16_t intervallo = srv.hasArg("intervallo") ? (uint16_t)srv.arg("intervallo").toInt() : c.intervalloS;
  const uint8_t  ogni       = srv.hasArg("ogni") ? (uint8_t)srv.arg("ogni").toInt() : c.ogni;
  const uint16_t soglia     = srv.hasArg("soglia_mv") ? (uint16_t)srv.arg("soglia_mv").toInt() : c.sogliaMv;
  const bool     sonno      = srv.hasArg("sonno") ? srv.arg("sonno").toInt() != 0 : c.sonno;
  uint16_t azioni = c.azioni;
  if (srv.arg("riavvia") == "1") azioni |= LINK_CFG_AZ_RIAVVIA;
  if (srv.arg("azzera") == "1")  azioni |= LINK_CFG_AZ_AZZERA;
  if (srv.arg("dissocia") == "1") {
    if (!c.saDissociarsi) {
      srv.send(409, "text/plain", "il nodo non sa dissociarsi (serve MeteoNode_C3 v26, e una sua richiesta da quando l'hub e' acceso)");
      return;
    }
    azioni |= LINK_CFG_AZ_DISSOCIATI;
  }
  const char* err = nullptr;
  if (!nodicfg_set(mac, intervallo, ogni, soglia, sonno, azioni, &err)) {
    srv.send(400, "text/plain", err ? err : "valori non validi");
    return;
  }
  char d[160];
  snprintf(d, sizeof(d), "%s: rev %lu, %u s, chiede ogni %u, soglia %u mV, sonno %s%s%s%s", n.nome,
           (unsigned long)(c.rev > c.revNodo ? c.rev : c.revNodo) + 1, intervallo, ogni, soglia,
           sonno ? "si" : "no", (azioni & LINK_CFG_AZ_RIAVVIA) ? ", riavvia" : "",
           (azioni & LINK_CFG_AZ_AZZERA) ? ", azzera" : "",
           (azioni & LINK_CFG_AZ_DISSOCIATI) ? ", dissociati" : "");
  app_evento("config_nodo", d);
  nodicfg_get(mac, &c);
  jsonConfig(n, &c);
}

void nodicfg_rotte() {
  net_server().on("/api/nodi/config", HTTP_GET,  handleGet);
  net_server().on("/api/nodi/config", HTTP_POST, handleSet);
}

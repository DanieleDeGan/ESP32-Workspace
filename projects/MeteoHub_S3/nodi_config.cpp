#include "nodi_config.h"
#include "remote_nodes.h"   // REMOTE_MAX_NODES, remote_get(): dal nome al MAC
#include "net_ota.h"        // net_server(), net_webAuthOk()
#include "web_ui.h"         // app_evento()
#include "rtc_time.h"
#include "net_cfg.h"        // cfg_espnow_key(), le credenziali dell'hub
#include "sd_logger.h"      // sd_node_dir_move(): lo storico segue il nome (v99)
#include "pages.h"          // le pagine DETTAGLIO portano il nome del nodo
#include "aggiorna.h"       // aggiorna_nodo_pronto(): cosa c'e' da offrire ai nodi (v100)
#include <WiFi.h>           // l'IP dell'hub, da mettere nella risposta
#include <esp_system.h>     // esp_reset_reason_t: il motivo di riavvio dei nodi (v104)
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

// La rinomina in attesa sta in una chiave a se' ("n" + MAC), fuori dal Blob:
// allargarlo vorrebbe dire scriverne la migrazione, e la chiave esiste solo
// finche' la rinomina non e' fatta.
static void chiaveNome(const uint8_t mac[6], char out[14]) {
  snprintf(out, 14, "n%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static void salvaNome(const uint8_t mac[6], const char* nome) {
  char k[14];
  chiaveNome(mac, k);
  Preferences p;
  if (!p.begin(NS, false)) return;
  if (nome && nome[0]) p.putString(k, nome);
  else if (p.isKey(k)) p.remove(k);
  p.end();
}

// --- la coda degli spostamenti di storico (v99) -------------------------
// Di solito vuota per pochi millisecondi: la rinomina sposta subito. Resta
// piena se in quel momento la SD non c'e', e allora sopravvive ai riavvii.
// In ordine: A->B poi B->C porta tutto in C.
struct __attribute__((packed)) Spostamento { char da[17]; char a[17]; };
static const int SPOST_MAX = 4;
static Spostamento s_spost[SPOST_MAX];
static int  s_spostN = 0;
static bool s_spostSegnalato = false;   // il primo fallimento va nel diario, gli altri no

static void spostSalva() {
  Preferences p;
  if (!p.begin(NS, false)) return;
  if (s_spostN) p.putBytes("spost", s_spost, s_spostN * sizeof(Spostamento));
  else if (p.isKey("spost")) p.remove("spost");
  p.end();
}

static void spostCarica() {
  Preferences p;
  if (!p.begin(NS, true)) return;
  const size_t n = p.isKey("spost") ? p.getBytes("spost", s_spost, sizeof(s_spost)) : 0;
  p.end();
  s_spostN = (int)(n / sizeof(Spostamento));
}

// Esegue la coda finche' puo'. false se resta qualcosa (SD assente o errore).
static bool spostEsegui() {
  bool cambiata = false;
  while (s_spostN > 0) {
    if (!sd_mounted()) break;
    uint16_t fusi = 0;
    const Spostamento& s = s_spost[0];
    if (!sd_node_dir_move(s.da, s.a, &fusi)) {
      if (!s_spostSegnalato) {
        s_spostSegnalato = true;
        char d[96];
        snprintf(d, sizeof(d), "%s -> %s: %s (riprovo)", s.da, s.a, sd_last_error());
        app_evento("storico_non_spostato", d);
      }
      break;
    }
    char d[96];
    if (fusi) snprintf(d, sizeof(d), "%s -> %s, %u file fusi con quelli che c'erano", s.da, s.a, (unsigned)fusi);
    else      snprintf(d, sizeof(d), "%s -> %s", s.da, s.a);
    app_evento("storico_spostato", d);
    Serial.printf("[nodicfg] storico spostato: %s\n", d);
    s_spostSegnalato = false;
    memmove(&s_spost[0], &s_spost[1], (s_spostN - 1) * sizeof(Spostamento));
    s_spostN--;
    cambiata = true;
  }
  if (cambiata) spostSalva();
  return s_spostN == 0;
}

static void spostAccoda(const char* da, const char* a) {
  if (s_spostN >= SPOST_MAX) {
    // Quattro rinomine senza SD non ci stanno: la piu' vecchia si fa
    // comunque per prima, quindi si perde l'ultima. Detto nel diario.
    app_evento("storico_non_spostato", "coda piena: rinomina non accodata");
    return;
  }
  strlcpy(s_spost[s_spostN].da, da, sizeof(s_spost[0].da));
  strlcpy(s_spost[s_spostN].a, a, sizeof(s_spost[0].a));
  s_spostN++;
  spostSalva();
}

int nodicfg_spostamenti_in_coda() { return s_spostN; }

uint32_t nodicfg_fw_minimo(uint8_t variante) {
  uint32_t m = 0;
  for (const auto& v : s_voci)
    if (v.usato && v.c.saAggiornarsi && v.c.variante == variante && v.c.fw && (m == 0 || v.c.fw < m)) m = v.c.fw;
  return m;
}

static bool nomeValido(const char* n) {
  const size_t len = n ? strlen(n) : 0;
  if (len == 0 || len > NODICFG_NOME_MAX) return false;
  for (const char* p = n; *p; p++) {
    const char c = *p;
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  }
  return true;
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
  if (v->c.nomeNuovo[0]) {
    r.battery_mv |= LINK_CFG_NOME;
    strncpy(r.name, v->c.nomeNuovo, LINK_NAME_LEN - 1);
  } else if (v->c.azioni & LINK_CFG_AZ_AGGIORNATI) {
    // IP di adesso (non quello del momento in cui si e' chiesto) e numero
    // della versione, solo informativo: il nodo legge comunque il manifest.
    const IPAddress ip = WiFi.localIP();
    const uint32_t num = aggiorna_nodo_pronto(v->c.variante);
    for (int i = 0; i < 4; i++) r.name[i] = (char)ip[i];
    r.name[4] = (char)(num & 0xFF);
    r.name[5] = (char)((num >> 8) & 0xFF);
  }
  Link_Hub_SetConfigReply(v->mac, &r);
}

// Gli esiti di MeteoNode_C3/aggiorna_nodo.h, stessi numeri.
// esp_reset_reason_t del NODO, con gli stessi nomi di app_reset_reason() di
// MeteoNode_C3: l'enum e' dell'IDF e uguale su C3 e S3.
static const char* motivoAvvioTesto(uint8_t m) {
  switch (m) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "WDT_INT";
    case ESP_RST_TASK_WDT:  return "WDT_TASK";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}

static const char* aggEsitoTesto(uint8_t e) {
  static const char* const T[] = { "mai provato", "aggiornato e confermato", "hub non raggiungibile o file mancanti",
    "firma del manifest NON valida", "nessuna versione piu' nuova", "download interrotto",
    "impronta SHA-256 diversa", "scrittura della partizione fallita", "installato ma non partito: tornato indietro",
    "versione gia' scartata", "il WiFi non e' salito" };
  return e < sizeof(T) / sizeof(T[0]) ? T[e] : "?";
}

// Un nodo noto si presenta con un nome diverso (da remote_nodes, PRIMA che il
// suo DATA venga loggato). Se e' il nome che l'hub gli ha chiesto, lo storico
// lo segue; se il nodo si e' rinominato da solo (dalla sua pagina) no: e'
// il comportamento di sempre, e potrebbe essere un nome che un altro nodo
// usa gia'. Le pagine DETTAGLIO lo seguono in entrambi i casi.
static void suRinomina(const uint8_t mac[6], const char* vecchio, const char* nuovo) {
  char da[17], a[17];
  strlcpy(da, vecchio, sizeof(da));   // vecchio punta dentro la tabella dei
  strlcpy(a, nuovo, sizeof(a));       // nodi, che sta per essere riscritta
  Voce* v = trova(mac, false);
  const bool chiesta = v && v->c.nomeNuovo[0] && strcmp(v->c.nomeNuovo, a) == 0;
  char d[96];
  if (chiesta) {
    v->c.nomeNuovo[0] = '\0';
    salvaNome(mac, "");
    preparaRisposta(v);
    spostAccoda(da, a);
    spostEsegui();
    snprintf(d, sizeof(d), "%s ora si chiama %s (chiesto dall'hub)", da, a);
  } else {
    snprintf(d, sizeof(d), "%s ora si chiama %s: rinominato dal nodo, storico non spostato", da, a);
  }
  if (pages_rinomina_nodo(da, a) > 0) pages_save();
  app_evento("nodo_rinominato", d);
}

void nodicfg_begin() {
  remote_on_rename(suRinomina);
  spostCarica();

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
      char kn[14];
      chiaveNome(n.mac, kn);
      if (p.isKey(kn)) p.getString(kn, v->c.nomeNuovo, sizeof(v->c.nomeNuovo));
      // La revisione del nodo non si sa finche' non chiede: la risposta si
      // prepara comunque, e la libreria la manda solo se e' diversa.
      preparaRisposta(v);
    }
    p.end();
  }
}

// Il nome con cui il registro conosce un MAC, per le righe del diario; se il
// nodo non c'e' (registro appena azzerato) il MAC, che e' comunque univoco.
// remote_get() copia e basta: si puo' chiamare anche da dentro remote_loop().
static void nomeDiMac(const uint8_t mac[6], char* out, size_t n) {
  for (int i = 0; i < remote_count(); i++) {
    RemoteNode r;
    if (remote_get(i, &r) && memcmp(r.mac, mac, 6) == 0) { snprintf(out, n, "%s", r.nome); return; }
  }
  snprintf(out, n, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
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
  c.saNome = (req.battery_mv & LINK_CFG_SA_NOME) != 0;
  // v100: scheda, esito dell'ultimo aggiornamento e versione scartata
  // (name[5..7], solo con l'estensione). Un esito nuovo va nel diario.
  c.saAggiornarsi = c.saWifi && (req.battery_mv & LINK_CFG_SA_AGGIORNARSI) != 0;
  if (c.saAggiornarsi) {
    const uint8_t esito = (uint8_t)req.name[6];
    if (c.variante && esito != c.aggEsito && esito != 0) {
      char nome[24], d[112];
      nomeDiMac(mac, nome, sizeof(nome));
      snprintf(d, sizeof(d), "%s: v%u %s", nome, (unsigned)c.fw, aggEsitoTesto(esito));
      app_evento("aggiornamento_nodo", d);
    }
    c.variante    = (uint8_t)req.name[5];
    c.aggEsito    = esito;
    c.aggScartata = (uint8_t)req.name[7];
    // Un nodo indietro rispetto al manifest sulla SD, ma il .bin non e' stato
    // scaricato (nessuno lo aspettava): si chiede un controllo, una volta.
    static uint8_t chiesto[REMOTE_MAX_NODES] = {0};
    const int idx = (int)(v - s_voci);
    if (c.fw && aggiorna_nodo_pronto(c.variante) == 0 && !chiesto[idx]) {
      chiesto[idx] = 1;
      aggiorna_chiedi_controllo();
    }
  }

  // v104 (voce 49): motivo e numero dell'ultimo avvio vero del nodo. Un
  // numero diverso da quello gia' visto = il nodo e' ripartito, e il diario
  // dice perche'. Il primo numero dopo un riavvio dell'hub si impara e basta:
  // non si sa se e' nuovo. Prima il motivo si leggeva solo sulla pagina del
  // nodo, che un nodo a batteria apre per 5 minuti dopo il riavvio.
  c.saRiavvio = (req.battery_mv & LINK_CFG_SA_RIAVVIO) != 0;
  if (c.saRiavvio) {
    uint32_t n;
    memcpy(&n, &req.name[9], 4);
    const uint8_t motivo = (uint8_t)req.name[8];
    if (n && c.bootN && n != c.bootN) {
      char nome[24], d[96];
      nomeDiMac(mac, nome, sizeof(nome));
      snprintf(d, sizeof(d), "%s: %s (avvio n. %lu)", nome, motivoAvvioTesto(motivo),
               (unsigned long)n);
      app_evento("riavvio_nodo", d);
    }
    if (n) { c.bootN = n; c.bootMotivo = motivo; }
  }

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
                 uint16_t sogliaMv, bool sonno, uint16_t azioni,
                 const char* nomeNuovo, const char** errore) {
  const char* e = nullptr;
  if (nomeNuovo && nomeNuovo[0] && !nomeValido(nomeNuovo))
    e = "nome non valido: da 1 a 15 caratteri fra lettere, cifre, - e _";
  if (intervalloS < NODICFG_INTERVALLO_MIN || intervalloS > NODICFG_INTERVALLO_MAX) e = "intervallo fuori dai limiti (2..3600 s)";
  else if (ogni < 1 || ogni > NODICFG_OGNI_MAX) e = "ogni quanti risvegli chiedere: da 1 a 24";
  else if (sogliaMv != 0 && (sogliaMv < NODICFG_SOGLIA_MIN || sogliaMv > NODICFG_SOGLIA_MAX)) e = "soglia di batteria: 0 oppure da 3000 a 4200 mV";
  Voce* v = e ? nullptr : trova(mac, false);
  if (!e && (!v || !v->c.noto)) e = "il nodo non ha mai chiesto una configurazione: firmware senza configurazione remota";
  if (!e && nomeNuovo && nomeNuovo[0] && ((azioni | v->c.azioni) & LINK_CFG_AZ_AGGIORNATI))
    e = "c'e' un aggiornamento del firmware in attesa: il nome dopo";
  if (!e && nomeNuovo && nomeNuovo[0]) {
    if (!v->c.saNome)
      e = v->c.ultimaRichiesta ? "il firmware del nodo non sa prendere un nome dall'hub (serve MeteoNode_C3 v28)"
                               : "il nodo non ha ancora chiesto da quando l'hub e' acceso: riprova fra un ciclo";
    // Due nodi con lo stesso nome scriverebbero nella stessa cartella. Vale
    // anche contro una rinomina in attesa su un altro nodo.
    for (int i = 0; !e && i < remote_count(); i++) {
      RemoteNode n;
      if (!remote_get(i, &n) || memcmp(n.mac, mac, 6) == 0) continue;
      if (strcmp(n.nome, nomeNuovo) == 0) e = "un altro nodo si chiama gia' cosi'";
    }
    for (const auto& o : s_voci)
      if (!e && o.usato && memcmp(o.mac, mac, 6) != 0 && strcmp(o.c.nomeNuovo, nomeNuovo) == 0)
        e = "un altro nodo sta gia' per prendere questo nome";
  }
  if (e) { if (errore) *errore = e; return false; }

  NodoCfg& c = v->c;
  c.rev = (c.rev > c.revNodo ? c.rev : c.revNodo) + 1;
  c.intervalloS = intervalloS;
  c.ogni = ogni;
  c.sogliaMv = sogliaMv;
  c.sonno = sonno;
  c.azioni = azioni;
  if (nomeNuovo && strcmp(nomeNuovo, c.nomeNuovo) != 0) {
    strlcpy(c.nomeNuovo, nomeNuovo, sizeof(c.nomeNuovo));
    salvaNome(mac, c.nomeNuovo);
  }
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
  salvaNome(mac, "");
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
                     c.azioni | LINK_CFG_AZ_DISSOCIATI, nullptr, errore);
}

// L'aggiornamento di un nodo (v100): le condizioni le controlla qui, cosi'
// valgono uguali per il pulsante e per la notte.
static const char* aggiornaPuo(const Voce* v) {
  if (!v || !v->c.noto) return "il nodo non ha mai chiesto una configurazione";
  const NodoCfg& c = v->c;
  if (!c.saAggiornarsi) return c.ultimaRichiesta ? "il firmware del nodo non sa aggiornarsi dall'hub (serve MeteoNode_C3 v29)"
                                                 : "il nodo non ha ancora chiesto da quando l'hub e' acceso: riprova fra un ciclo";
  const uint32_t pronta = aggiorna_nodo_pronto(c.variante);
  if (!pronta) return "nessun firmware per questa scheda pronto sulla SD (vedi /api/aggiorna)";
  if (pronta <= c.fw) return "il nodo ha gia' l'ultima versione";
  if (pronta == c.aggScartata) return "questa versione sul nodo e' tornata indietro: si aspetta la prossima";
  if (c.nomeNuovo[0]) return "c'e' una rinomina in attesa: prima quella";
  if (c.azioni & LINK_CFG_AZ_AGGIORNATI) return "aggiornamento gia' chiesto";
  if (!net_isConnected()) return "l'hub non e' collegato al WiFi";
  return nullptr;
}

bool nodicfg_aggiorna(const uint8_t mac[6], const char** errore) {
  Voce* v = trova(mac, false);
  const char* e = aggiornaPuo(v);
  if (e) { if (errore) *errore = e; return false; }
  const NodoCfg& c = v->c;
  return nodicfg_set(mac, c.intervalloS, c.ogni, c.sogliaMv, c.sonno,
                     c.azioni | LINK_CFG_AZ_AGGIORNATI, nullptr, errore);
}

// Di notte, un'ora dopo quella in cui si aggiorna l'hub, e solo nel modo
// "notte": un tentativo per nodo per notte. A batteria sotto 3,7 V no: un
// aggiornamento e' una veglia col WiFi, e una cella quasi scarica che si
// spegne a meta' lascerebbe il nodo col firmware vecchio, ma muto.
static void aggiornaDiNotte() {
  static uint32_t ultimo = 0;
  static int notte[REMOTE_MAX_NODES];
  static bool init = false;
  if (!init) { for (int& n : notte) n = -1; init = true; }
  if (millis() - ultimo < 60000) return;
  ultimo = millis();
  if (aggiorna_modo() != 2 || !rtctime_isSynced()) return;
  struct tm t;
  if (!rtctime_nowLocal(&t) || t.tm_hour != (aggiorna_ora_notte() + 1) % 24) return;
  for (int i = 0; i < REMOTE_MAX_NODES; i++) {
    Voce* v = &s_voci[i];
    if (!v->usato || notte[i] == t.tm_yday || aggiornaPuo(v)) continue;
    notte[i] = t.tm_yday;
    RemoteNode n;
    bool trovato = false;
    for (int k = 0; k < remote_count(); k++)
      if (remote_get(k, &n) && memcmp(n.mac, v->mac, 6) == 0) { trovato = true; break; }
    if (!trovato) continue;
    char d[96];
    if (n.batteria_mv && n.batteria_mv < 3700) {
      snprintf(d, sizeof(d), "%s: batteria a %u mV, aggiornamento rimandato", n.nome, (unsigned)n.batteria_mv);
      app_evento("aggiornamento_nodo", d);
      continue;
    }
    const char* err = nullptr;
    if (nodicfg_aggiorna(v->mac, &err)) {
      snprintf(d, sizeof(d), "%s: v%u -> v%lu chiesto (notte)", n.nome, (unsigned)v->c.fw,
               (unsigned long)aggiorna_nodo_pronto(v->c.variante));
      app_evento("aggiornamento_nodo", d);
    }
  }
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
  aggiornaDiNotte();
  // Spostamenti rimasti in coda (SD assente alla rinomina): si riprova ogni
  // 30 s, e appena la card torna il primo giro li fa.
  static uint32_t ultimoSpost = 0;
  if (s_spostN && (millis() - ultimoSpost >= 30000 || ultimoSpost == 0)) {
    ultimoSpost = millis();
    spostEsegui();
  }
  if (!s_daDimenticareOk) return;
  s_daDimenticareOk = false;
  uint8_t mac[6];
  memcpy(mac, s_daDimenticare, 6);
  char nome[24];
  nomeDiMac(mac, nome, sizeof(nome));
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
  // L'altitudine e' dell'hub (v99): c'e' per ogni nodo, anche senza
  // configurazione remota. "propria" = false vuol dire che usa la generale.
  j += ",\"altitudine_m\":" + String(remote_node_altitude_m(&n), 0);
  j += ",\"altitudine_propria\":"; j += isnan(n.altitudineM) ? "false" : "true";
  j += ",\"altitudine_generale\":" + String(remote_altitude_m(), 0);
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
    j += ",\"sa_nome\":"; j += c->saNome ? "true" : "false";
    if (c->nomeNuovo[0]) { j += ",\"nome_nuovo\":\""; j += c->nomeNuovo; j += "\""; }
    // L'aggiornamento (v100): cosa c'e' per lui, com'e' andato l'ultimo, e
    // perche' adesso non si puo' (null = si puo').
    j += ",\"sa_aggiornarsi\":"; j += c->saAggiornarsi ? "true" : "false";
    if (c->saAggiornarsi) {
      j += ",\"agg_pronta\":" + String(aggiorna_nodo_pronto(c->variante));
      j += ",\"agg_esito\":\""; j += aggEsitoTesto(c->aggEsito); j += "\"";
      j += ",\"agg_scartata\":" + String(c->aggScartata);
    }
    j += ",\"aggiorna\":"; j += (c->azioni & LINK_CFG_AZ_AGGIORNATI) ? "true" : "false";
    // L'ultimo avvio vero del nodo (v104): perche' e' ripartito l'ultima volta.
    if (c->saRiavvio && c->bootN) {
      j += ",\"avvio_n\":" + String(c->bootN);
      j += ",\"avvio_motivo\":\""; j += motivoAvvioTesto(c->bootMotivo); j += "\"";
    }
    { Voce* vv = trova(n.mac, false); const char* no = aggiornaPuo(vv);
      j += ",\"aggiorna_no\":"; if (no) { j += "\""; j += no; j += "\""; } else j += "null"; }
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
  // L'altitudine (v99) vale anche per i nodi senza configurazione remota:
  // si applica prima, e se e' l'unico campo la risposta e' gia' completa.
  // "" o "generale" = torna alla generale.
  if (srv.hasArg("altitudine")) {
    const String a = srv.arg("altitudine");
    const float m = (a.length() == 0 || a == "generale") ? NAN : a.toFloat();
    if (!remote_set_node_altitude_m(mac, m)) { srv.send(400, "text/plain", "altitudine fuori range (-400..4000 m)"); return; }
    char d[64];
    if (isnan(m)) snprintf(d, sizeof(d), "%s: altitudine generale", n.nome);
    else          snprintf(d, sizeof(d), "%s: altitudine %.0f m", n.nome, m);
    app_evento("config_nodo", d);
    macDaNome(srv.arg("nodo"), mac, &n);   // rilegge l'altitudine aggiornata
  }
  NodoCfg c;
  const bool solo_alt = srv.hasArg("altitudine") && !srv.hasArg("intervallo") && !srv.hasArg("ogni") &&
                        !srv.hasArg("soglia_mv") && !srv.hasArg("sonno") && !srv.hasArg("nome") &&
                        !srv.hasArg("riavvia") && !srv.hasArg("azzera") && !srv.hasArg("dissocia") &&
                        !srv.hasArg("aggiorna");
  if (solo_alt) { const bool ha = nodicfg_get(mac, &c); jsonConfig(n, ha ? &c : nullptr); return; }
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
  if (srv.arg("aggiorna") == "1") {
    Voce* v = trova(mac, false);
    const char* no = aggiornaPuo(v);
    if (no) { srv.send(409, "text/plain", no); return; }
    azioni |= LINK_CFG_AZ_AGGIORNATI;
  }
  if (srv.arg("dissocia") == "1") {
    if (!c.saDissociarsi) {
      srv.send(409, "text/plain", "il nodo non sa dissociarsi (serve MeteoNode_C3 v26, e una sua richiesta da quando l'hub e' acceso)");
      return;
    }
    azioni |= LINK_CFG_AZ_DISSOCIATI;
  }
  // nome: uguale a quello attuale = annulla la rinomina in attesa.
  String nome;
  const char* nomeNuovo = nullptr;
  if (srv.hasArg("nome")) {
    nome = srv.arg("nome");
    nome.trim();
    nomeNuovo = (nome == n.nome) ? "" : nome.c_str();
  }
  const char* err = nullptr;
  if (!nodicfg_set(mac, intervallo, ogni, soglia, sonno, azioni, nomeNuovo, &err)) {
    srv.send(400, "text/plain", err ? err : "valori non validi");
    return;
  }
  char d[160];
  snprintf(d, sizeof(d), "%s: rev %lu, %u s, chiede ogni %u, soglia %u mV, sonno %s%s%s%s%s", n.nome,
           (unsigned long)(c.rev > c.revNodo ? c.rev : c.revNodo) + 1, intervallo, ogni, soglia,
           sonno ? "si" : "no", (azioni & LINK_CFG_AZ_RIAVVIA) ? ", riavvia" : "",
           (azioni & LINK_CFG_AZ_AZZERA) ? ", azzera" : "",
           (azioni & LINK_CFG_AZ_DISSOCIATI) ? ", dissociati" : "",
           (azioni & LINK_CFG_AZ_AGGIORNATI) ? ", aggiornati" : "");
  app_evento("config_nodo", d);
  if (nomeNuovo && nomeNuovo[0]) {
    snprintf(d, sizeof(d), "%s: rinomina in %s chiesta", n.nome, nomeNuovo);
    app_evento("config_nodo", d);
  }
  nodicfg_get(mac, &c);
  jsonConfig(n, &c);
}

void nodicfg_rotte() {
  net_server().on("/api/nodi/config", HTTP_GET,  handleGet);
  net_server().on("/api/nodi/config", HTTP_POST, handleSet);
}

#include "hub_link.h"
#include "net_ota.h"
#include <ESP32_NOW.h>   // ESP_NOW.end(): solo per hub_prova_rompi()
#include <esp_wifi.h>

#include <WiFi.h>
#include <string.h>

static bool     s_ready   = false;
static bool     s_paired  = false;
static uint8_t  s_channel = 0;

// ESP-NOW e' partito SENZA access point, quindi su un canale supposto (quello
// fisso della libreria, o l'ultimo imparato). Finche' resta vero, la prima
// connessione WiFi deve riallineare i peer: vedi hub_loop().
static bool     s_natoSenzaAp = false;
static uint32_t s_ok      = 0;
static uint32_t s_fail    = 0;
static char     s_hubMac[18] = "-";
static uint8_t  s_hubMacBytes[6] = {0};
static bool     s_hubMacOk = false;

// --- l'autoriparazione (v22) -------------------------------------------------
//
// Il 2026-11-30, dopo un blackout di mezz'ora, il nodo a muro e' rimasto DODICI
// ORE "in cerca dell'hub": radio e hub sul canale giusto, hub che lo conosceva,
// invii falliti a zero, e solo staccargli la corrente l'ha fatto rientrare.
// La causa non e' stata trovata. Quello che si sa e' la differenza col nodo a
// batteria, che nella stessa notte e' rientrato da solo: lui ESP-NOW lo smonta
// e lo rimonta ad ogni risveglio, il nodo sempre acceso una volta sola al boot.
// Quindi qui si fa lo stesso, a gradini, senza bisogno di sapere cosa si e'
// rotto:
//   1. rifare ESP-NOW (Link_Node_Restart), che non costa niente: dopo un
//      re-init del WiFi, dopo 10 min senza associazione, dopo 3 DATA di fila
//      non consegnati;
//   2. se dopo 30 min non e' ancora associato, riavviare la scheda — e' il
//      power-cycle che ha funzionato, a meno dell'alimentazione. Al massimo
//      RIAVVII_MUTI_MAX volte di fila: con l'hub spento per ore ogni riavvio
//      butterebbe lo storico 24 h in RAM senza riparare niente.
static const uint32_t RIPARTI_DOPO_MS    = 10UL * 60000;
static const uint32_t RIAVVIA_DOPO_MS    = 30UL * 60000;
static const uint8_t  RIAVVII_MUTI_MAX   = 3;
static const uint8_t  DATA_KO_DI_FILA    = 3;

static uint32_t s_nonAssociatoDaMs = 0;   // 0 = associato (o mai partito)
static uint32_t s_ultimaRipartenzaMs = 0;
static uint32_t s_ripartenze = 0;         // Link_Node_Restart() da questo boot
static uint32_t s_wifiReinitVisto = 0;
static uint8_t  s_dataKoDiFila = 0;
static char     s_motivo[48] = "-";

// Sopravvive a ESP.restart() (non al power-cycle): e' il solo modo di contare
// i riavvii fatti di fila da questa logica senza scrivere in NVS ogni volta.
// Il magic distingue il valore vero dalla spazzatura dell'accensione.
static const uint32_t RTC_MUTI_MAGIC = 0x4D555449;   // "MUTI"
RTC_NOINIT_ATTR static uint32_t s_rtcMutiMagic;
RTC_NOINIT_ATTR static uint32_t s_rtcMuti;

static uint32_t mutiLeggi() {
  return (s_rtcMutiMagic == RTC_MUTI_MAGIC) ? s_rtcMuti : 0;
}
static void mutiScrivi(uint32_t n) {
  s_rtcMuti = n;
  s_rtcMutiMagic = RTC_MUTI_MAGIC;
}

static void riparti(const char* perche) {
  const bool ok = Link_Node_Restart();
  s_ripartenze++;
  s_ultimaRipartenzaMs = millis();
  s_dataKoDiFila = 0;
  snprintf(s_motivo, sizeof(s_motivo), "%s%s", perche, ok ? "" : " (begin fallita)");
  Serial.printf("[ESP-NOW] rifatto da capo: %s\n", s_motivo);
}

// Chiamata dal task del driver WiFi: deve restare cortissima. Qui copia
// sei byte e alza un flag, niente di piu' — la stessa regola dei callback
// LVGL e di quelli ESP-NOW sull'hub.
static void onLinkMessage(const uint8_t mac[6], const link_message_t *msg) {
  if (msg == nullptr || msg->msg_type != LINK_MSG_WELCOME) return;
  snprintf(s_hubMac, sizeof(s_hubMac), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  memcpy(s_hubMacBytes, mac, 6);
  s_hubMacOk = true;
}

bool hub_begin(const char* node_name) {
  return hub_begin_ex(node_name, 0);
}

bool hub_begin_ex(const char* node_name, uint8_t canale_scelto) {
  const char* nome = (node_name && node_name[0]) ? node_name : "MeteoNode";

  // Connessi all'AP: il canale lo detta il router, quindi non si tocca
  // (vedi la nota in hub_link.h). Senza AP si usa il canale fisso della
  // libreria, che e' anche la strada che servira' col deep sleep.
  const bool suWifi = (WiFi.status() == WL_CONNECTED);
  uint8_t canale = suWifi ? ESPNOW_LINK_CHANNEL_CURRENT : ESPNOW_LINK_CHANNEL;
  if (canale_scelto != 0) canale = canale_scelto;   // risveglio: lo sa il chiamante

  Link_OnMessage(onLinkMessage);
  s_ready = Link_InitEx(LINK_NODE_SENSOR_TEMPERATURE, nome, canale);
  if (!s_ready) {
    Serial.println(F("[ESP-NOW] init fallita: il nodo continua senza trasmettere."));
    return false;
  }

  // Senza AP il canale usato e' una SUPPOSIZIONE (il fisso della libreria, o
  // quello imparato prima di dormire): va rifatto il conto quando l'access
  // point arriva. Lo fa hub_loop(), leggendo questo flag.
  s_natoSenzaAp = !suWifi;

  // Il canale VERO, non quello richiesto: con ESPNOW_LINK_CHANNEL_CURRENT
  // il numero lo conosce solo lo stack WiFi, ed e' quello che deve
  // combaciare con l'hub. Stamparlo qui e' meta' della diagnostica di un
  // pairing che non parte.
  s_channel = (canale != ESPNOW_LINK_CHANNEL_CURRENT) ? canale : WiFi.channel();
  Serial.printf("[ESP-NOW] nodo \"%s\" attivo sul canale %u (%s)\n",
                nome, s_channel,
                canale_scelto ? "imparato prima di dormire"
                              : (suWifi ? "quello dell'AP" : "fisso, nessun AP"));
  return true;
}

// I gradini dell'autoriparazione: vedi la nota in testa al file. Gira solo
// con l'AP connesso — senza, il canale e' una supposizione, e rifare ESP-NOW
// o riavviare non saprebbe dove parlare meglio di adesso. Il nodo a batteria
// non ci arriva mai: in sonno hub_loop() gira per pochi secondi a risveglio.
static void autoripara() {
  if (net_updating()) return;               // mai sotto un OTA
  const uint32_t now = millis();
  const bool connesso = (WiFi.status() == WL_CONNECTED);

  // Il watchdog del WiFi ha fermato e riavviato la radio (esp_wifi_stop): il
  // wrapper ESP-NOW del core non se ne accorge e si crede ancora avviato.
  if (net_wifi_reinit() != s_wifiReinitVisto && connesso) {
    s_wifiReinitVisto = net_wifi_reinit();
    riparti("dopo il re-init del WiFi");
    return;
  }

  if (Link_Node_IsPaired()) {
    s_nonAssociatoDaMs = 0;
    if (mutiLeggi() != 0) mutiScrivi(0);    // e' rientrato: la serie si chiude
    if (s_dataKoDiFila >= DATA_KO_DI_FILA && connesso) {
      riparti("DATA non consegnati di fila");
    }
    return;
  }

  if (s_nonAssociatoDaMs == 0) s_nonAssociatoDaMs = now ? now : 1;
  if (!connesso) return;

  const uint32_t muto = now - s_nonAssociatoDaMs;
  if (muto >= RIAVVIA_DOPO_MS && mutiLeggi() < RIAVVII_MUTI_MAX) {
    mutiScrivi(mutiLeggi() + 1);
    Serial.printf("[ESP-NOW] non associato da %lu min: riavvio la scheda "
                  "(%lu di fila)\n", (unsigned long)(muto / 60000),
                  (unsigned long)mutiLeggi());
    delay(100);
    ESP.restart();
  }
  const uint32_t riferimento = (s_ultimaRipartenzaMs &&
      (int32_t)(s_ultimaRipartenzaMs - s_nonAssociatoDaMs) > 0)
      ? s_ultimaRipartenzaMs : s_nonAssociatoDaMs;
  if (now - riferimento >= RIPARTI_DOPO_MS) {
    riparti("non associato da 10 min");
  }
}

void hub_loop() {
  if (!s_ready) return;

  // --- l'access point e' arrivato DOPO l'init di ESP-NOW -------------------
  //
  // Succede ad ogni interruzione di corrente: la scheda si riaccende insieme
  // al router, net_begin() rinuncia dopo 15 s, ed ESP-NOW parte sul canale
  // fisso. Quando il WiFi si connette la radio va sul canale dell'AP, ma i
  // peer restano registrati su quello di ripiego: da li' in poi il nodo non
  // parla piu' con nessuno.
  //
  // Il guasto e' cattivo perche' NON SI VEDE: la scheda risponde in rete, i
  // sensori leggono, la sua pagina mostra il canale della radio -- che e'
  // quello giusto -- e i contatori degli invii falliti restano a zero, perche'
  // senza associazione i DATA non partono nemmeno. Osservato il 2026-09-01 sul
  // nodo a muro: dodici minuti muto dopo un blackout, e nemmeno la finestra di
  // associazione aperta sull'hub lo recuperava. Serviva staccare la corrente.
  //
  // Qui i peer si riallineano alla radio senza toccarla (Link_SetChannel()
  // invece la sposterebbe, ed e' vietato su una STA connessa).
  if (s_natoSenzaAp && WiFi.status() == WL_CONNECTED) {
    s_natoSenzaAp = false;              // una volta sola, comunque vada
    if (Link_SyncPeersToRadio()) {
      s_channel = WiFi.channel();
      Serial.printf("[ESP-NOW] l'access point e' arrivato dopo: peer "
                    "riallineati al canale %u\n", s_channel);
    } else {
      Serial.println(F("[ESP-NOW] riallineamento dei peer non riuscito: "
                       "il canale della radio non si legge."));
    }
  }

  autoripara();

  Link_Node_Poll();   // HELLO in broadcast finche' non associato

  const bool ora = Link_Node_IsPaired();
  if (ora && !s_paired) {
    Serial.printf("[ESP-NOW] associato all'hub %s\n", s_hubMac);
  } else if (!ora && s_paired) {
    Serial.println(F("[ESP-NOW] associazione persa."));
  }
  s_paired = ora;
}

// Fabbrica il guasto per provare l'autoriparazione: spegne ESP-NOW sotto i
// piedi della libreria (esp_now_deinit) lasciandole credere di essere ancora
// associata. Da qui i DATA falliscono, e dopo DATA_KO_DI_FILA di fila
// autoripara() deve rifare tutto da capo e farsi riadottare dall'hub.
bool hub_prova_rompi() {
  if (!s_ready || !Link_Node_IsPaired()) return false;
  return ESP_NOW.end();
}

uint32_t    hub_ripartenze()     { return s_ripartenze; }
const char* hub_ripartenza_motivo() { return s_motivo; }
uint32_t    hub_riavvii_muti()   { return mutiLeggi(); }
uint32_t    hub_muto_da_s() {
  return (s_nonAssociatoDaMs == 0) ? 0 : (millis() - s_nonAssociatoDaMs) / 1000;
}
void hub_hello_stats(uint32_t* ok, uint32_t* ko) { Link_Node_HelloStats(ok, ko); }

bool hub_ready()  { return s_ready; }
bool hub_paired() { return s_ready && Link_Node_IsPaired(); }
// Il canale si chiede ALLA RADIO ad ogni giro, non si ricorda quello scelto
// all'avvio. Un nodo connesso all'AP segue il router quando questo si sposta,
// e lo fa da solo riassociandosi: s_channel resterebbe quello dell'init, cioe'
// una diagnostica che mente proprio nel caso in cui la si va a leggere - il
// 2026-08-29 la pagina del nodo a muro diceva "canale 1" mentre tutta la rete
// era passata al 13, e la trasmissione funzionava benissimo. s_channel resta
// come ripiego per quando la radio non c'e' (init fallita, o WiFi gia' spento
// prima del deep sleep, dove il valore serve ancora per la RTC memory).
uint8_t hub_channel() {
  if (s_ready) {
    uint8_t primario = 0;
    wifi_second_chan_t secondario;
    if (esp_wifi_get_channel(&primario, &secondario) == ESP_OK && primario != 0)
      return primario;
  }
  return s_channel;
}
uint8_t hub_channel_peer() { return Link_GetChannel(); }

bool hub_prova_riallineo(uint8_t canale_falso) {
  if (!s_ready) return false;

  // Il registro dei peer lo tocca la libreria, non questo file: qui si sa che
  // esiste un hub e un canale, non come il driver tiene i suoi peer. E' la
  // stessa separazione per cui remote_nodes non conosce la microSD.
  const int quanti = Link_TestMisalignPeers(canale_falso);
  if (quanti <= 0) return false;

  s_natoSenzaAp = true;     // e' il flag che fa scattare il riallineamento
  Serial.printf("[ESP-NOW] prova: %d peer spostati sul canale %u (sbagliato). "
                "Il prossimo hub_loop() deve rimetterli a posto.\n",
                quanti, canale_falso);
  return true;
}

const char* hub_hub_mac() { return s_hubMac; }

bool hub_send_measure(float tempC, float humPct, float pressHpa, uint16_t battery_mv) {
  if (!s_ready || !Link_Node_IsPaired()) return false;

  link_message_t msg = {};
  // protocol_version/msg_type/node_type/name/seq li timbra la libreria: qui
  // si riempiono solo batteria e valori.
  msg.battery_mv = battery_mv;
  msg.value[0] = tempC;
  msg.value[1] = humPct;
  // Pressione GREZZA della stazione, non riportata al livello del mare: la
  // correzione dipende dall'altitudine, che su questo nodo e' ancora il
  // default da 40 m mai calibrato. Trasmettendo il valore corretto si
  // scriverebbe un errore sistematico dentro lo storico dell'hub, per
  // sempre; trasmettendo la misura, l'hub puo' applicare la quota giusta il
  // giorno che la si conosce. Il trend barometrico — cioe' la previsione —
  // non cambia in nessuno dei due casi: e' un offset costante.
  msg.value[2] = pressHpa;

  const bool ok = Link_Node_SendData(&msg);
  if (ok) { s_ok++; s_dataKoDiFila = 0; }
  else    { s_fail++; if (s_dataKoDiFila < 255) s_dataKoDiFila++; }
  return ok;
}

bool hub_hub_mac_bytes(uint8_t out[6]) {
  if (!s_hubMacOk || out == nullptr) return false;
  memcpy(out, s_hubMacBytes, 6);
  return true;
}

bool hub_resume(const char* node_name, uint8_t canale, const uint8_t hub_mac[6]) {
  if (!hub_begin_ex(node_name, canale)) return false;
  if (hub_mac == nullptr) return false;
  if (!Link_Node_ResumeWithHub(hub_mac)) return false;

  memcpy(s_hubMacBytes, hub_mac, 6);
  s_hubMacOk = true;
  snprintf(s_hubMac, sizeof(s_hubMac), "%02X:%02X:%02X:%02X:%02X:%02X",
           hub_mac[0], hub_mac[1], hub_mac[2], hub_mac[3], hub_mac[4], hub_mac[5]);
  s_paired = true;
  Serial.printf("[ESP-NOW] ripreso con l'hub %s senza rifare il pairing\n", s_hubMac);
  return true;
}

void     hub_seq_set(uint32_t seq) { Link_Node_SetSeq(seq); }
uint32_t hub_seq_get()             { return Link_Node_GetSeq(); }

// --- configurazione dall'hub, passo 1: la misura della latenza ------------
// In RTC memory (v26): la richiesta riporta la latenza della PRECEDENTE, e in
// RAM quella si perdeva a ogni risveglio -- il nodo a batteria mandava sempre
// "0 = mai", cioe' proprio la latenza in sonno, quella che conta, dall'hub
// non si vedeva. Cosi' anche i contatori proseguono attraverso il sonno.
// Ripartono da zero solo col power-cycle (o con "azzera" dall'hub).
RTC_DATA_ATTR static uint32_t s_cfgRichieste = 0, s_cfgRisposte = 0, s_cfgTimeout = 0, s_cfgLatMax = 0;
RTC_DATA_ATTR static int32_t  s_cfgLat = 0;

int hub_chiedi_config(link_message_t* stato, link_message_t* risposta, uint32_t timeout_ms) {
  if (!s_ready || !Link_Node_IsPaired() || stato == nullptr) return -1;
  stato->value[2] = (float)s_cfgLat;    // la latenza della risposta PRECEDENTE
  uint32_t lat = 0;
  const int r = Link_Node_RequestConfig(stato, risposta, timeout_ms, &lat);
  if (r < 0) return r;
  s_cfgRichieste++;
  if (r == 1) {
    s_cfgRisposte++;
    s_cfgLat = (int32_t)(lat ? lat : 1);   // 0 vuol dire "mai": un 0 vero diventa 1
    if (lat > s_cfgLatMax) s_cfgLatMax = lat;
  } else {
    s_cfgTimeout++;
    s_cfgLat = -1;
  }
  return r;
}
uint32_t hub_cfg_richieste()      { return s_cfgRichieste; }
uint32_t hub_cfg_risposte()       { return s_cfgRisposte; }
uint32_t hub_cfg_timeout()        { return s_cfgTimeout; }
int32_t  hub_cfg_latenza_ms()     { return s_cfgLat; }
uint32_t hub_cfg_latenza_max_ms() { return s_cfgLatMax; }

// L'azione "azzera contatori" dall'hub (v26): solo i contatori, mai lo stato
// del collegamento (associazione, canale, sequenza).
void hub_azzera_contatori() {
  s_ok = s_fail = 0;
  s_ripartenze = 0;
  s_cfgRichieste = s_cfgRisposte = s_cfgTimeout = s_cfgLatMax = 0;
  s_cfgLat = 0;
}

uint32_t hub_sent_ok()   { return s_ok; }
uint32_t hub_sent_fail() { return s_fail; }

// I tre non sovrapposti per primi: e' dove sta la quasi totalita' dei router
// domestici, quindi nel caso normale la ricerca finisce in un colpo o due. Gli
// altri dieci restano in coda perche' un AP puo' comunque finirci, e provarli
// costa solo quando i primi tre hanno gia' fallito.
static const uint8_t CANALI_PROVA[] = {1, 6, 11, 2, 3, 4, 5, 7, 8, 9, 10, 12, 13};

// Timeout per tentativo. L'ACK di ESP-NOW e' di livello radio: se il peer e'
// su quel canale risponde in millisecondi, se non c'e' non risponde affatto.
// 200 ms sono larghi per il primo caso e corti abbastanza da tenere il caso
// peggiore (13 canali, hub spento) sotto i tre secondi.
static const uint32_t SCAN_ACK_MS = 200;

uint8_t hub_scan_channels() {
  if (!s_ready || !Link_Node_IsPaired()) return 0;

  // Il canale da cui si parte, per poterci tornare. Con
  // ESPNOW_LINK_CHANNEL_CURRENT (0) il numero non lo sa la libreria: lo si
  // chiede alla radio, o al ripristino si passerebbe uno zero non valido.
  uint8_t partenza = Link_GetChannel();
  if (partenza == 0) {
    uint8_t primario = 0;
    wifi_second_chan_t secondario;
    if (esp_wifi_get_channel(&primario, &secondario) == ESP_OK) partenza = primario;
  }

  for (size_t i = 0; i < sizeof(CANALI_PROVA); i++) {
    const uint8_t c = CANALI_PROVA[i];
    if (c == partenza) continue;              // gia' provato: e' quello fallito
    if (!Link_SetChannel(c)) continue;

    // Lo STESSO messaggio, non uno nuovo: Link_Node_SendData incrementerebbe
    // il seq ad ogni tentativo e l'hub leggerebbe quei salti come pacchetti
    // persi sulla tratta radio.
    if (Link_Node_ResendLast(1, SCAN_ACK_MS)) {
      s_channel = c;
      s_ok++;
      Serial.printf("[canale] hub ritrovato sul canale %u (era %u)\n", c, partenza);
      return c;
    }
  }

  // Nessuno risponde: l'hub non e' altrove, e' giu'. Si torna da dove si era
  // partiti, o il prossimo risveglio comincerebbe dall'ultimo canale provato -
  // scelto a caso, e per giunta quello meno probabile visto che ha appena
  // fallito.
  if (partenza >= 1 && partenza <= 13) {
    Link_SetChannel(partenza);
    s_channel = partenza;
  }
  Serial.println(F("[canale] nessun canale risponde: l'hub sembra giu'"));
  return 0;
}

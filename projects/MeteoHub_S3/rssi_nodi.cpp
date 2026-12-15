#include "rssi_nodi.h"
#include "remote_nodes.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <string.h>

// Quanti MAC si seguono: come il registro dei nodi della libreria.
static const int RSSI_MAX = 8;

struct Voce {
  uint8_t  mac[6];
  bool     usata;
  int8_t   ultimo;
  int16_t  medio16;     // media mobile a peso 1/8, in sedicesimi di dBm
  uint32_t ms;          // millis() dell'ultimo frame
  uint32_t campioni;
};

// Scritta dal task del driver WiFi (callback promiscua), letta da loop():
// tutto dentro la sezione critica, che copre pochi byte.
static Voce        s_voci[RSSI_MAX];
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static bool        s_acceso = false;
static uint32_t    s_ultimoControlloMs = 0;

// Gira sul task del driver WiFi: corta, niente log, niente allocazioni.
//
// Si prende QUALUNQUE frame di gestione il cui mittente (addr2) e' un nodo
// del registro, non solo gli action frame di ESP-NOW verso l'hub: l'RSSI
// misura la tratta nodo -> hub, e quella e' la stessa a prescindere da chi
// sia il destinatario. Cosi' non serve nemmeno interpretare il corpo, che con
// la cifratura di ESP-NOW non sarebbe in chiaro.
static void IRAM_ATTR cbPromiscua(void* buf, wifi_promiscuous_pkt_type_t tipo) {
  if (tipo != WIFI_PKT_MGMT) return;
  const wifi_promiscuous_pkt_t* p = (const wifi_promiscuous_pkt_t*)buf;
  if (p->rx_ctrl.sig_len < 24) return;
  const uint8_t* src = p->payload + 10;   // addr2: il trasmettitore
  const int8_t rssi = (int8_t)p->rx_ctrl.rssi;

  portENTER_CRITICAL_ISR(&s_mux);
  for (int i = 0; i < RSSI_MAX; i++) {
    Voce& v = s_voci[i];
    if (!v.usata || memcmp(v.mac, src, 6) != 0) continue;
    v.ultimo  = rssi;
    v.medio16 = (v.campioni == 0) ? (int16_t)(rssi * 16)
                                  : (int16_t)((v.medio16 * 7 + rssi * 16) / 8);
    v.ms = millis();
    v.campioni++;
    break;
  }
  portEXIT_CRITICAL_ISR(&s_mux);
}

// Allinea l'elenco dei MAC al registro dei nodi. Una voce di un nodo che resta
// nel registro conserva i suoi numeri; quella di un nodo dimenticato si libera.
static void allineaElenco() {
  uint8_t macs[RSSI_MAX][6];
  int n = 0;
  for (int i = 0; i < remote_count() && n < RSSI_MAX; i++) {
    RemoteNode r;
    if (remote_get(i, &r)) memcpy(macs[n++], r.mac, 6);
  }

  portENTER_CRITICAL(&s_mux);
  // via chi non c'e' piu'
  for (int i = 0; i < RSSI_MAX; i++) {
    if (!s_voci[i].usata) continue;
    bool resta = false;
    for (int k = 0; k < n; k++) if (memcmp(s_voci[i].mac, macs[k], 6) == 0) { resta = true; break; }
    if (!resta) s_voci[i].usata = false;
  }
  // dentro chi manca
  for (int k = 0; k < n; k++) {
    bool c = false;
    for (int i = 0; i < RSSI_MAX; i++)
      if (s_voci[i].usata && memcmp(s_voci[i].mac, macs[k], 6) == 0) { c = true; break; }
    if (c) continue;
    for (int i = 0; i < RSSI_MAX; i++) {
      if (s_voci[i].usata) continue;
      memset(&s_voci[i], 0, sizeof(Voce));
      memcpy(s_voci[i].mac, macs[k], 6);
      s_voci[i].usata = true;
      break;
    }
  }
  portEXIT_CRITICAL(&s_mux);
}

void rssi_loop() {
  const uint32_t ora = millis();
  if (s_ultimoControlloMs != 0 && ora - s_ultimoControlloMs < 5000) return;
  s_ultimoControlloMs = ora ? ora : 1;

  allineaElenco();

  // Il driver deve essere partito; una riconnessione o un re-init del WiFi
  // spengono la modalita' promiscua senza dirlo, quindi si ricontrolla
  // sempre invece di fidarsi di s_acceso.
  wifi_mode_t modo;
  if (esp_wifi_get_mode(&modo) != ESP_OK || modo == WIFI_MODE_NULL) { s_acceso = false; return; }
  bool attiva = false;
  if (esp_wifi_get_promiscuous(&attiva) == ESP_OK && attiva) { s_acceso = true; return; }

  wifi_promiscuous_filter_t f = {};
  f.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;   // solo gestione: niente traffico dati
  esp_wifi_set_promiscuous_filter(&f);
  esp_wifi_set_promiscuous_rx_cb(&cbPromiscua);
  s_acceso = (esp_wifi_set_promiscuous(true) == ESP_OK);
}

bool rssi_get(const uint8_t mac[6], int8_t* ultimo, int8_t* medio,
              uint32_t* etaS, uint32_t* campioni) {
  bool trovato = false;
  Voce v = {};
  portENTER_CRITICAL(&s_mux);
  for (int i = 0; i < RSSI_MAX; i++) {
    if (s_voci[i].usata && memcmp(s_voci[i].mac, mac, 6) == 0) { v = s_voci[i]; trovato = true; break; }
  }
  portEXIT_CRITICAL(&s_mux);
  if (!trovato || v.campioni == 0) return false;
  if (ultimo)   *ultimo   = v.ultimo;
  if (medio)    *medio    = (int8_t)((v.medio16 - 8) / 16);   // arrotondato
  if (etaS)     *etaS     = (millis() - v.ms) / 1000;
  if (campioni) *campioni = v.campioni;
  return true;
}

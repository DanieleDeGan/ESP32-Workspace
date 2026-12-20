/*
 * MeteoNode_C3 - nodo sensore della stazione meteo e-ink (Seeed XIAO ESP32-C3)
 * ---------------------------------------------------------------------------
 * STATO: nodo completo e in funzione a batteria - sensore, WiFi + pagina web
 * + OTA per poterlo seguire SENZA cavo USB, invio ESP-NOW all'hub e deep sleep
 * fra una misura e l'altra (Fase 4). Il partitore della batteria e' CABLATO
 * dal 2026-09-09 sulla XIAO C3, quindi battery_mv e' un dato vero; il cutoff
 * di fine scarica invece ancora non c'e'.
 *
 * Il bring-up da cui nasce e' rimasto tutto dentro, e serve ancora: sono le
 * quattro cose che questo sketch dimostra prima che ci si costruisca sopra,
 * esattamente come MeteoHub_S3 ha fatto col pannello:
 *
 *   1. che le saldature tengono (scansione I2C, non "il sensore non va");
 *   2. che i due chip sul modulo sono quelli che crediamo (legge il chip ID
 *      del BMP280: i cloni a volte sono BME280, che ha anche l'umidita' e un
 *      ID diverso, e la libreria Adafruit rifiuterebbe di partire);
 *   3. che le misure sono plausibili (le DUE temperature, una per chip, si
 *      devono somigliare: se divergono c'e' autoriscaldamento o un guasto);
 *   4. che l'alimentazione commutata da GPIO funziona davvero, con il
 *      power-cycle gia' scritto come lo vorra' il deep sleep di Fase 4.
 *
 * Il piano completo del progetto sta in docs/Stazione-Meteo.md (Fase 1).
 *
 * CABLAGGIO (modulo combinato AHT20 + BMP280, 4 fili):
 *
 *   modulo      XIAO C3      GPIO   nota
 *   ---------   ----------   ----   --------------------------------------
 *   SCL         D2             4    RTC-capable, non e' pin di strapping
 *   VCC/VIN     D3             5    alimentazione COMMUTATA, non il 3V3
 *   SDA         D4             6    il default della variante e' D4/D5: qui
 *   GND         GND            -    SCL e' spostato su D2, quindi Wire.begin()
 *                                   vuole i pin espliciti
 *
 * NON collegare VCC al pad 5V: e' alimentato solo dalla USB, a batteria e'
 * morto, e molti di questi moduli combo non hanno regolatore a bordo.
 * D1/GPIO3 porta la presa centrale del partitore della batteria (vedi
 * BATTERY_ADC_ENABLED sotto: acceso sulla XIAO, spento sul nodo a muro).
 *
 * ATTENZIONE, la trappola di questo cablaggio: il sensore e' SPENTO finche'
 * il firmware non alza D3/GPIO5. Uno scanner I2C generico, o qualunque altro
 * sketch che non lo sa, non trova niente anche a saldature perfette.
 *
 * COME SI PROVA
 *   - via rete:   http://<OTA_HOSTNAME>.local/  (default meteonode-c3.local)
 *                 pagina di stato che si aggiorna da sola ogni 2 s, con gli
 *                 stessi comandi del monitor seriale. E' il modo previsto per
 *                 il test a batteria, dove la Serial non c'e' piu'.
 *                 Aggiornamento firmware: /update  oppure ArduinoOTA.
 *   - via USB:    monitor seriale a 115200, comandi:
 *                   s   ri-scansiona il bus I2C
 *                   r   power-cycle del sensore + re-init (il risveglio)
 *                   p   accende/spegne il sensore, per vedere che il GPIO
 *                       comanda davvero
 *                   h   questo elenco
 *
 * CREDENZIALI: copiare secrets.h.example in secrets.h e riempirlo. secrets.h
 * e' gitignorato (il repo e' pubblico). Senza WiFi lo sketch funziona lo
 * stesso: net_begin() rinuncia dopo 15 s e ritenta in background, il sensore
 * e la Serial non aspettano la rete.
 *
 * IMPOSTAZIONI Arduino IDE (Tools):
 *   Board:            XIAO_ESP32C3   (non "ESP32C3 Dev Module")
 *   USB CDC On Boot:  Enabled        (e' gia' il default di questa board)
 *   Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA)   <- serve l'OTA
 *
 * Da riga di comando, dalla radice del repo (niente --libraries: finche' non
 * c'e' l'ESP-NOW questo sketch non usa nulla di libraries/):
 *   arduino-cli compile --fqbn "esp32:esp32:XIAO_ESP32C3:PartitionScheme=min_spiffs" projects/MeteoNode_C3
 *
 * ATTENZIONE al CDC, come sulla XIAO S3 e al contrario delle altre schede del
 * repo: qui CDCOnBoot e' gia' Enabled di default e nel FQBN "CDCOnBoot=cdc"
 * significa DISABLED. Non va messo nulla, o la Serial finisce sui pin UART0 e
 * sulla USB si vede solo il log di boot della ROM.
 *
 * Dipendenze (Library Manager): Adafruit AHTX0, Adafruit BMP280 Library
 * (entrambe tirano dentro Adafruit Unified Sensor e Adafruit BusIO).
 * Il resto - WiFi, WebServer, ArduinoOTA, ESPmDNS - e' core ESP32.
 */

#include <Wire.h>
#include <Preferences.h>
#include <esp_system.h>   // esp_reset_reason(): perche' la scheda e' ripartita
#include <esp_mac.h>      // esp_read_mac(): il nome del nodo deriva dal MAC
#include <esp_sleep.h>    // deep sleep fra una misura e l'altra
#include <WiFi.h>         // idem: la radio si spegne da qui prima del sonno
#include <esp_wifi.h>     // esp_wifi_stop()/deinit() prima di dormire, vedi vaiADormire()
#include <esp_now.h>      // esp_now_deinit(): idem, va smontato prima del sonno
#include <driver/gpio.h>  // gpio_hold_en(): tiene giu' il VDD del sensore nel sonno
#include <esp_task_wdt.h> // il watchdog: qui un blocco costa la batteria, vedi wdtArma()
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>

#include "net_ota.h"
#include "web_ui.h"
#include "rtc_time.h"
#include "forecast.h"
#include "hub_link.h"
#include "aggiorna_nodo.h"   // v29: aggiornamento dall'hub, voce 48

// Da incrementare a ogni firmware caricato: la pagina lo mostra, ed e' l'unico
// modo per sapere da remoto quale versione sta davvero girando.
//   v32 2026-12-13  identica alla v30, pulita: sostituisce nel manifest la v31
//                   guasta (la XIAO C3 l'ha scartata tornando alla v30)
//   v31 2026-12-13  pubblicata SOLO GUASTA (-DPROVA_ROLLBACK, XIAO C3): prova
//                   del ritorno indietro del bootloader sul C3
//   v30 2026-12-13  identica alla v29: la prima pubblicata, per provare
//                   l'aggiornamento dall'hub (una versione piu' alta serve)
//   v29 2026-12-13  si AGGIORNA DALL'HUB (voce 48, aggiorna_nodo.*): azione
//                   LINK_CFG_AZ_AGGIORNATI con l'IP dell'hub; scarica in LAN
//                   manifest firmato e .bin, verifica firma e SHA-256, e
//                   conferma il firmware al primo DATA consegnato (rollback
//                   del bootloader altrimenti). secrets.h facoltativo, utente
//                   e password di pagina e OTA in NVS: si puo' pubblicare
//   v28 2026-12-13  prende il NOME dall'hub (LINK_CFG_NOME nella risposta,
//                   dichiarato con LINK_CFG_SA_NOME): l'hub sposta lo
//                   storico sulla SD quando vede il primo DATA col nome
//                   nuovo. Sveglio, il nome cambia subito (Link_SetSelfName)
//   v27 2026-12-12  le credenziali del WiFi stanno in NVS (seminate da
//                   secrets.h, con la copia precedente come riserva) e
//                   l'hub le puo' mandare via ESP-NOW, cifrate: la
//                   richiesta porta l'impronta di quelle che il nodo ha
//   v26 2026-12-12  due azioni nuove dall'hub: AZZERA i contatori
//                   diagnostici (risvegli, consegne, scansioni, letture,
//                   richieste), e DISSOCIATI: conferma all'hub, dimentica
//                   l'hub e si riavvia, cosi' torna a cercarne uno e resta
//                   raggiungibile 5 minuti. La richiesta dichiara di saperlo
//                   fare (LINK_CFG_SA_DISSOCIARSI): a un nodo v24/v25 l'hub
//                   non la manda, perche' la ignorerebbe e verrebbe
//                   dimenticato restando convinto di essere associato
//                   E la latenza della richiesta precedente sta in RTC
//                   memory: in sonno arrivava sempre "0 = mai"
//   v25 2026-12-12  in sonno chiede la configurazione a OGNI risveglio (N=1)
//                   e aspetta 30 ms invece di 100. Il 12 di prima veniva da
//                   una stima di 30 ms d'attesa; misurati 3-8 ms, chiedere
//                   sempre costa ~+0,4 % di carica e un cambio arriva in un
//                   ciclo invece che in un'ora. Sveglio non cambia niente
//   v24 2026-12-12  applica la configurazione dall'hub (Fase 7 passi 3-4):
//                   intervallo, N, sonno, soglia di batteria, riavvia
//   v23 2026-12-12  chiede la configurazione dopo ogni DATA, solo da
//                   sveglio, e misura la latenza (Fase 7 passo 1)
//   v22 2026-12-02  ESP-NOW si ripara da solo sul nodo sempre acceso. Il
//                   30/11, dopo un blackout, il nodo a muro e' rimasto 12 h
//                   "in cerca dell'hub" sul canale giusto, e solo un
//                   power-cycle l'ha fatto rientrare; quello a batteria, che
//                   smonta la radio ad ogni sonno, e' rientrato da solo. Ora
//                   ESP-NOW si rifa' da capo (Link_Node_Restart) dopo un
//                   re-init del WiFi, dopo 10 min senza associazione e dopo
//                   3 DATA di fila non consegnati; dopo 30 min la scheda si
//                   riavvia, al massimo 3 volte di fila. Contatori in
//                   /api/stato: espnow_ripartenze, espnow_riavvii_muti,
//                   espnow_muto_da_s, hello_ok/hello_ko
//   v21 2026-11-07  nel sonno SDA e SCL stanno BASSI e inchiodati come il VCC
//                   del modulo: tutti i fili del sensore a 0 V, quindi nessuna
//                   corrente puo' passare qualunque cosa ci sia sulla basetta.
//                   Prima restavano ingressi senza hold, e il GPIO6 non e' un
//                   pin RTC: nessuno garantiva in che stato dormisse. E prima
//                   di dormire non si aspettano piu' i 300 ms di scarica dei
//                   condensatori, che nel sonno si scaricano da soli.
//   v17 2026-09-03  `wdt_armato`/`wdt_timeout_s` in pagina, e la maschera
//                   degli idle task LETTA dal core invece che scritta a mano.
//                   Due correzioni alla v16, fatte prima che finisse sul nodo
//                   a batteria (che costa un power-cycle a mano):
//                   - `idle_core_mask = 0` era giusto sulla XIAO C3 e SBAGLIATO
//                     sull'ESP32 classico, dove il core iscrive l'idle di CPU0:
//                     lo avrebbe DISISCRITTO, togliendo in silenzio una
//                     protezione che c'era. Ora si deriva dalle macro di
//                     sdkconfig, e segue il chip qualunque sia;
//                   - senza `wdt_armato` un watchdog rotto e uno giusto sono
//                     identici da fuori, e qui il log di boot si legge solo
//                     con un adattatore sui pin.
//   v16 2026-09-03  il watchdog e' armato. Qui vale piu' che sull'hub: un hub
//                   bloccato perde dati, un nodo bloccato NON SI RIADDORMENTA
//                   e svuota una cella da 1500 mAh in ~21 ore (WiFi acceso,
//                   ~70 mA) contro i mesi che dovrebbe durare -- e la rete di
//                   sicurezza non aiuta, perche' sta dentro il percorso del
//                   sonno e si esegue solo se il codice sta girando. Due
//                   timeout: 60 s nella finestra di veglia (con l'OTA che lo
//                   alimenta invece di sospenderlo), 20 s nel ciclo di
//                   risveglio, disarmato prima di esp_deep_sleep_start().
//                   NB: 20 e non i 10 previsti dal documento -- il caso
//                   peggiore legittimo di un risveglio e' ~9 s (4 s di
//                   pairing + 2,6 s di ricerca del canale + misura e invio),
//                   e dieci ci passerebbero dentro.
//   v13 2026-08-29  il canale ESP-NOW mostrato in pagina si chiede alla
//                   radio invece di ricordare quello dell'avvio: su un nodo
//                   connesso all'AP il router si sposta e il nodo lo segue
//                   da solo, quindi /api/stato diceva "canale 1" mentre
//                   tutta la rete era passata al 13. Lo stesso valore
//                   finisce in RTC memory prima di dormire
//   v12 2026-08-27  ricerca del canale: se il DATA non viene consegnato il
//                   nodo riprova sugli altri canali (1, 6, 11 per primi)
//                   rimandando lo STESSO messaggio, e salva quello buono in
//                   RTC memory e in NVS. Prima l'unica reazione era la rete
//                   di sicurezza: cinque risvegli muti e 5 minuti di WiFi
//   v11 2026-08-24  il nome del nodo lo deriva dal MAC (Meteo-XXXXXX) se non
//                   ne e' stato impostato uno dalla pagina: due schede
//                   flashate con lo stesso firmware non possono piu'
//                   collidere per una dimenticanza, e il nome e' anche la
//                   cartella in cui l'hub scrive il CSV di questo nodo
//   v10 2026-08-24  tiene il VDD del sensore inchiodato basso durante il
//                   sonno (gpio_hold_en): senza, il pin tornava flottante e
//                   il modulo restava mezzo alimentato dai diodi di
//                   protezione. Invisibile nei dati, si paga in autonomia.
//                   Cadenza di default riportata a 300 s
//   v9  2026-08-23  porta il seq ESP-NOW attraverso il sonno. Senza, ogni
//                   risveglio ripartiva da seq=0 e l'hub scartava i DATA
//                   come doppioni: 19 risvegli, 19 invii confermati dal
//                   nodo, UNO solo visto dall'hub
//   v8  2026-08-23  ferma la radio prima di dormire: senza, il nodo faceva
//                   UN solo risveglio e poi non si svegliava piu'
//   v7  2026-08-23  il risveglio riprende con l'hub gia' noto invece di
//                   rifare il pairing, e dopo cinque risvegli muti di fila
//                   il nodo smette di dormire e torna raggiungibile
//   v6  2026-08-23  deep sleep fra una misura e l'altra (spento di
//                   default, si accende dalla pagina). Al risveglio niente
//                   WiFi ne' web: solo sensore, ESP-NOW e via
//   v5  2026-08-23  diagnostica del riavvio: causa dell'ultimo boot,
//                   contatore dei boot in NVS e contatori delle cadute WiFi,
//                   tutti in /api/stato. Senza, un riavvio era invisibile da
//                   remoto: i contatori in RAM ripartono da zero e da fuori
//                   sembra solo che il nodo abbia "letto poco"
//   v4  2026-08-23  stesso sketch anche su ESP32 "classico" (DOIT DevKit
//                   v1): pin, nome nodo e guardia della Serial scelti a
//                   compile-time dal tipo di chip
//   v3  2026-08-23  invio ESP-NOW all'hub ad ogni ciclo di misura
//                   (hub_link.*). Da qui in poi lo sketch usa
//                   libraries/EspNowLink: compilare con --libraries libraries
//   v2  2026-08-22  storico 24 h in RAM + grafici, previsione dal trend
//                   barometrico a 3 ore, intervallo e altitudine da pagina web
//   v1  2026-08-22  bring-up del sensore, web UI, OTA
//   v33 2026-12-14  BMP280 con la TEMPERATURA GUASTA (registro sempre a 0,
//                   trovato su un modulo nuovo): la pressione si compensa
//                   con la temperatura dell'AHT20 della stessa basetta.
//                   Provato: 1019,5 hPa contro 1019,6 del nodo accanto.
//                   Sui moduli sani non cambia niente. bmp_t_guasta in
//                   /api/stato.
//   v34 2026-12-16  EspNowLink: gli HELLO hanno un contatore loro e non
//                   consumano piu' il seq dei DATA. Un nodo rimasto a cercare
//                   l'hub ricompariva con centinaia di "persi" mai esistiti
//                   (794 su un nodo il 14/12). Nient'altro cambia.
//   v35 2026-12-20  la richiesta di configurazione porta motivo e numero
//                   dell'ultimo avvio vero (LINK_CFG_SA_RIAVVIO, voce 49):
//                   l'hub scrive nel diario perche' il nodo e' ripartito.
static const char FW_VERSION[] = "v35";

// ---------------------------------------------------------------------
//  Nome del nodo
// ---------------------------------------------------------------------
// Massimo 16 caratteri (li tronca EspNowLink). Non e' un'etichetta
// decorativa: l'hub ci fa la CARTELLA su microSD in cui scrive il CSV di
// questo nodo, quindi due schede con lo stesso nome finiscono a scrivere
// nello stesso file, mescolando le letture di due posti diversi. Restano
// distinguibili solo dalla colonna mac, ma grafici, trend e download le
// vedrebbero mischiate.
//
// Tre livelli, dal piu' forte al piu' debole:
//   1. quello impostato dalla pagina web, persistito in NVS;
//   2. NODE_NAME_FISSO, se non e' vuoto;
//   3. derivato dal MAC: "Meteo-XXXXXX".
//
// Il terzo livello e' il motivo di tutto questo: due schede identiche
// flashate con lo stesso firmware non possono piu' collidere per una
// dimenticanza. Il MAC e' bruciato nel chip, quindi il nome e' stabile fra
// un riavvio e l'altro e attraverso il deep sleep, e si legge con
// esp_read_mac() dall'eFuse - senza bisogno che il WiFi sia acceso, cosa
// che al risveglio non e' mai vera.
//
// NODE_NAME_FISSO resta valorizzato solo dove serve la continuita' con una
// scheda gia' in funzione, che ha il suo storico in una cartella con quel
// nome sull'hub. Per l'ESP32 "classico" (un esemplare solo, gia' installato)
// vale la pena; per la XIAO C3, che e' la board che si replica, no.
#if defined(CONFIG_IDF_TARGET_ESP32)
static const char NODE_NAME_FISSO[] = "MeteoEsp32";
#else
static const char NODE_NAME_FISSO[] = "";
#endif

static char s_nome[17] = "";

static const char* nodeName() {
  if (s_nome[0]) return s_nome;

  if (NODE_NAME_FISSO[0]) {
    strncpy(s_nome, NODE_NAME_FISSO, sizeof(s_nome) - 1);
    s_nome[sizeof(s_nome) - 1] = '\0';
    return s_nome;
  }

  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(s_nome, sizeof(s_nome), "Meteo-%02X%02X%02X", mac[3], mac[4], mac[5]);
  return s_nome;
}

// Un nome valido e' 1..16 caratteri fra lettere, cifre, '-' e '_': niente
// spazi, niente accenti, niente '/' o '.'. Non e' pignoleria - questo nome
// diventa un percorso sulla microSD dell'hub, e l'hub lo sanifica gia' per
// conto suo (sd_node_dir_name), ma un nome che li' viene riscritto a meta'
// e' un nome che poi non si ritrova.
static bool nomeValido(const char* n) {
  if (n == nullptr) return false;
  const size_t len = strlen(n);
  if (len == 0 || len > 16) return false;
  for (const char* p = n; *p; p++) {
    const char c = *p;
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_';
    if (!ok) return false;
  }
  return true;
}

// Trieste. Costante di compilazione e non impostazione, come in
// Timelapse_XIAO: questa scheda non viaggia.
static const char TZ_POSIX[] = "CET-1CEST,M3.5.0,M10.5.0/3";

// ---------------------------------------------------------------------------
// Pin e costanti
// ---------------------------------------------------------------------------
// Numeri GPIO, non le etichette D2/D3/D4: cosi' lo sketch compila anche con la
// board generica "ESP32C3 Dev Module", che non definisce i D*.
//
// I pin dipendono dal chip, non dalla scheda: le due varianti supportate hanno
// pinout incompatibili, e sceglierli a compile-time e' l'unico modo di tenere
// UN solo firmware invece di due copie destinate a divergere al primo bugfix.
//
// Vincoli comuni a entrambe: il pin che alimenta il sensore deve essere
// RTC-capable (serve a gpio_hold_en() quando arrivera' il deep sleep, o
// durante il sonno tornerebbe flottante) e non deve essere di strapping.
#if defined(CONFIG_IDF_TARGET_ESP32)
// ESP32 "classico" (DOIT ESP32 DevKit v1 e simili).
//
// ATTENZIONE: i GPIO6-11 sono la FLASH SPI e non si toccano - cioe' proprio il
// GPIO6 che sulla XIAO C3 fa da SDA. E' la ragione per cui questo blocco
// esiste: gli stessi numeri, sull'altro chip, non sono liberi ma fatali.
// Fuori uso anche GPIO0/2/12/15 (strapping) e GPIO34-39 (solo ingresso).
static const uint8_t PIN_SCL        = 22;  // I2C di default sull'ESP32 classico
static const uint8_t PIN_SENSOR_PWR = 26;  // RTC-capable, non strapping, libero
static const uint8_t PIN_SDA        = 21;  // I2C di default
#else
// XIAO ESP32-C3 - cablaggio saldato il 2026-08-22.
static const uint8_t PIN_SCL        = 4;   // D2
static const uint8_t PIN_SENSOR_PWR = 5;   // D3
static const uint8_t PIN_SDA        = 6;   // D4
#endif

// Partitore della batteria: 2x1 MOhm fra + cella e GND, presa centrale su
// D1/GPIO3, piu' 100 nF X7R verso massa. CABLATO IL 2026-09-09 sulla XIAO C3,
// su una millefori che il cavo della batteria attraversa (ingresso e uscita
// sulla stessa piazzola): cosi' non c'e' nessuna giunzione volante da isolare
// e i pad della scheda non si toccano -- quello di BAT+ ha gia' il suo filo, e
// riscaldarlo una seconda volta e' il modo classico per sollevare la piazzola.
//
// L'INTERRUTTORE E' PER BOARD, e non globale, perche' questo sketch gira su DUE
// schede: la XIAO C3 a batteria (partitore cablato) e l'ESP32 classico del nodo
// a muro, che sta attaccato alla rete e il partitore non ce l'ha. Un define
// unico messo a 1 farebbe leggere all'altro nodo un pin FLOTTANTE, cioe'
// spedire all'hub una tensione inventata -- che finirebbe nei CSV e nella riga
// della fiducia del pannello con l'aria di un dato vero. Un "non disponibile"
// onesto vale molto di piu'.
#if defined(CONFIG_IDF_TARGET_ESP32)
#define BATTERY_ADC_ENABLED 0      // nodo a muro: alimentato dalla rete
#else
#define BATTERY_ADC_ENABLED 1      // XIAO C3 a batteria: partitore cablato
#endif
#if defined(CONFIG_IDF_TARGET_ESP32)
// Sull'ESP32 classico l'ADC1 e' sui GPIO32-39; il 35 e' solo ingresso, che per
// un partitore va benissimo. NON usare il GPIO3, che li' e' la RX della UART0.
static const uint8_t PIN_BATTERY = 35;
#else
static const uint8_t PIN_BATTERY = 3;      // D1, ADC1: usabile col WiFi acceso
#endif

static const uint8_t ADDR_AHT20    = 0x38;
static const uint8_t ADDR_BMP_LOW  = 0x76;  // il piu' comune sui moduli combo
static const uint8_t ADDR_BMP_HIGH = 0x77;  // BMP280_ADDRESS di Adafruit

// 100 kHz invece dei 400: in bring-up si lavora su fili volanti, e un bus
// lento perdona lunghezze e pull-up che a 400 kHz darebbero errori casuali,
// scambiabili per una saldatura fredda.
static const uint32_t I2C_HZ = 100000;

static const uint32_t SENSOR_BOOT_MS  = 100;   // l'AHT20 lo chiede da datasheet
static const uint32_t SENSOR_OFF_MS   = 300;   // scarica dei condensatori
static const uint8_t  MAX_FAIL_STREAK = 3;     // poi power-cycle e re-init

// ---------------------------------------------------------------------------
// Stato
// ---------------------------------------------------------------------------
static Adafruit_AHTX0  aht;
static Adafruit_BMP280 bmp;

static bool     s_powered     = false;
static bool     s_ahtOk       = false;
static bool     s_bmpOk       = false;
static uint8_t  s_bmpAddr     = 0;
static uint8_t  s_bmpChipId   = 0;
// v33: coefficienti di calibrazione del BMP280, letti a mano (Adafruit li
// tiene privati), per compensare la pressione con una temperatura data da
// fuori quando quella del chip e' guasta. s_bmpTGuasta resta vero fino al
// riavvio: un chip con quel registro rotto non guarisce.
static uint16_t s_bmpT1 = 0, s_bmpP1 = 0;
static int16_t  s_bmpT2 = 0, s_bmpT3 = 0, s_bmpP2 = 0, s_bmpP3 = 0, s_bmpP4 = 0,
                s_bmpP5 = 0, s_bmpP6 = 0, s_bmpP7 = 0, s_bmpP8 = 0, s_bmpP9 = 0;
static bool     s_bmpCalOk    = false;
static bool     s_bmpTGuasta  = false;
static uint8_t  s_failStreak  = 0;
static uint32_t s_reads       = 0;
static uint32_t s_readErrors  = 0;
static uint32_t s_powerCycles = 0;
static uint32_t s_lastReadMs  = 0;

// Diagnostica del boot. Tutti gli altri contatori vivono in RAM e ripartono da
// zero ad ogni riavvio: e' proprio quello che rende un riavvio invisibile da
// remoto, perche' da fuori si vede solo un nodo che "ha letto poco". Queste due
// cose dicono invece che un riavvio c'e' stato, e perche'.
static esp_reset_reason_t s_resetReason = ESP_RST_UNKNOWN;
static uint32_t           s_bootCount   = 0;
// Motivo e numero dell'ultimo avvio VERO (v35, voce 49). In RTC perche'
// devono attraversare il sonno: a un risveglio s_resetReason dice DEEPSLEEP
// e s_bootCount resta 0 (la NVS non si rilegge apposta). Viaggiano nella
// CONFIG_REQ, e l'hub scrive una riga nel diario quando il numero cambia:
// prima il motivo di un riavvio del nodo a batteria si vedeva solo nei 5
// minuti di veglia che lo seguono, e il 20/12 NodoOscar2 e' ripartito senza
// che nessuno potesse piu' sapere perche'.
RTC_DATA_ATTR static uint8_t  s_rtcBootMotivo = 0;
RTC_DATA_ATTR static uint32_t s_rtcBootN      = 0;

// ---------------------------------------------------------------------------
// Deep sleep: lo stato che deve attraversare il sonno
// ---------------------------------------------------------------------------
// La RAM normale si azzera ad ogni risveglio, la RTC memory no (la perde solo
// chi toglie corrente). Ci va il minimo indispensabile: i contatori che la
// pagina mostra - altrimenti ripartirebbero da zero ogni pochi minuti e non
// direbbero piu' niente - e due cose senza le quali ogni risveglio dovrebbe
// riaccendere il WiFi, che e' proprio cio' che il deep sleep serve a evitare:
//
//  - il CANALE ESP-NOW, imparato dall'AP mentre il nodo era sveglio. Senza, al
//    risveglio si potrebbe solo tirare a indovinare col canale fisso della
//    libreria: se il router ne usasse un altro il nodo diventerebbe muto in
//    silenzio (vedi la nota in hub_link.h).
//  - il fatto che l'orario fosse GIA' sincronizzato. L'RTC interno continua a
//    contare durante il sonno, quindi l'ora resta buona; ma rtctime_isSynced()
//    vive in RAM, e senza questo flag ogni risveglio riseminerebbe l'orologio
//    da build-time - buttando via l'ora vera per rimetterci quella di
//    compilazione, cioe' esattamente il difetto appena corretto sull'hub.
static const uint32_t RTC_MAGIC = 0x5A11EE06;
RTC_DATA_ATTR static uint32_t s_rtcMagic   = 0;
RTC_DATA_ATTR static uint32_t s_rtcReads   = 0;
RTC_DATA_ATTR static uint32_t s_rtcErrors  = 0;
RTC_DATA_ATTR static uint32_t s_rtcSent    = 0;
RTC_DATA_ATTR static uint32_t s_rtcFail    = 0;
RTC_DATA_ATTR static uint8_t  s_rtcChannel = 0;

// Ultimo canale su cui l'hub ha davvero risposto, e quante volte la ricerca
// l'ha ritrovato altrove. Vivono in NVS e non in RTC memory di proposito: la
// RTC memory la cancella il power-cycle, cioe' proprio l'operazione con cui si
// recupera un nodo che non torna - la prova sparirebbe quando serve. E' la
// stessa ragione per cui ci stanno i contatori dei risvegli.
static uint8_t  s_canaleNoto = 0;
static uint32_t s_scanOk     = 0;

// Prova della ricerca del canale: quando e' attivo, al momento di dormire si
// scrive in RTC memory un canale VOLUTAMENTE sbagliato. Al risveglio il nodo
// si trova muto per davvero e deve ritrovare l'hub da solo — che e' l'unico
// modo di verificare la Fase 9 senza aspettare che l'access point si sposti,
// cosa che fa ogni tanto e mai quando si sta guardando. Si consuma da se':
// vale per UN risveglio, poi torna tutto normale.
RTC_DATA_ATTR static bool s_rtcProvaCanale = false;
RTC_DATA_ATTR static bool     s_rtcTimeOk  = false;

// Il MAC dell'hub, imparato dal WELCOME la prima volta. Averlo qui e' cio' che
// permette di saltare il pairing ad ogni risveglio: due secondi buoni fra un
// HELLO e il successivo, piu' l'attesa del WELCOME, erano la parte piu' lunga e
// piu' incerta del ciclo - tutta a radio accesa.
RTC_DATA_ATTR static uint8_t  s_rtcHubMac[6] = {0};
RTC_DATA_ATTR static bool     s_rtcHubMacOk  = false;

// Il contatore di sequenza ESP-NOW. Deve attraversare il sonno, altrimenti
// ogni risveglio manda seq=0 e l'hub - che scarta i DATA con seq uguale
// all'ultimo visto - ne accetta uno e ignora tutti i successivi. Il guasto e'
// silenzioso da entrambe le parti: il nodo conta i propri invii come riusciti
// (l'ACK di ESP-NOW e' di livello radio e arriva comunque) e l'hub non mostra
// niente. Costato una serata il 2026-08-23, con 19 risvegli perfetti che
// sembravano un deep sleep rotto.
RTC_DATA_ATTR static uint32_t s_rtcSeq = 0;

// Quanti risvegli ci sono stati e quanti hanno davvero consegnato. Senza questi
// due numeri un nodo che non si sveglia e uno che si sveglia senza farsi
// sentire sono indistinguibili: da fuori sono tutti e due semplicemente muti.
//
// Stanno in NVS e NON in RTC memory, che invece sarebbe il posto naturale: la
// RTC memory la cancella il power-cycle, cioe' proprio l'operazione con cui si
// riprende un nodo che non torna piu'. La prova sparirebbe esattamente quando
// serve. Successo davvero il 2026-08-23: dopo aver staccato la corrente per
// recuperare il nodo, "risvegli" diceva 0 e non c'era modo di sapere se si
// fosse mai svegliato.
//
// Si scrive con parsimonia - un risveglio su NVS_OGNI, piu' sempre il primo
// fallimento di una serie - perche' scrivere ad ogni risveglio sarebbe una
// scrittura ogni pochi minuti sulla stessa chiave, per anni.
static uint32_t s_wakeTot = 0;
static uint32_t s_wakeOk  = 0;
static const uint32_t NVS_OGNI = 10;

// Fallimenti di fila: serve solo entro una sessione di sonno, quindi la RTC
// memory basta e avanza.
RTC_DATA_ATTR static uint32_t s_rtcFailRun = 0;

// Dopo quanti risvegli muti di fila il nodo rinuncia a dormire e torna sveglio
// con WiFi e OTA. E' la rete di sicurezza che mancava al primo tentativo:
// senza, un nodo che si sveglia ma non riesce a farsi sentire resta
// irraggiungibile finche' qualcuno non gli toglie corrente di persona.
static const uint32_t RISVEGLI_MUTI_MAX = 5;

// Acceso dalla pagina e persistito in NVS. Di default SPENTO: un firmware
// nuovo si comporta come prima finche' non glielo si chiede esplicitamente.
static bool     s_sleepOn = false;

// --- la configurazione dall'hub (v23 passo 1, v24 passo 2) -----------------
// Il contratto dei campi e' in EspNowLink.h. Il nodo chiede, l'hub risponde
// sempre (dal task della libreria: 3 ms misurati anche col loop() dell'hub
// bloccato), e una revisione PIU' ALTA di quella applicata si applica.
//
// Quanto si aspetta la risposta. Sveglio la radio e' accesa comunque; in
// sonno ogni millisecondo e' carica: misurati 3-8 ms (12/12, nodo a muro),
// 30 ms sono quasi quattro volte il massimo visto. E' anche il costo del
// caso peggiore, hub spento: ~+2,5 % su quel ciclo, poi il backoff lo dirada.
static const uint32_t CONFIG_TIMEOUT_MS       = 500;
static const uint32_t CONFIG_TIMEOUT_SONNO_MS = 30;
// Ogni quanti risvegli un nodo che dorme chiede. E' il ritardo massimo con
// cui un cambio arriva. Default 1 (v25): con 3-8 ms di risposta chiedere a
// ogni ciclo costa ~+0,4 % di carica (~5 ms a ~70 mA su ~84 mAs per ciclo),
// e un "svegliati" arriva in 5 minuti invece che in un'ora. Era 12, scelto
// su una stima di 30 ms d'attesa dal loop() dell'hub, superata dalla v93.
// Tetto stretto: sbagliarlo si paga N cicli prima di poterlo correggere.
static const uint8_t  CFG_OGNI_DEFAULT = 1;
static const uint8_t  CFG_OGNI_MAX     = 24;
static const uint16_t CFG_SOGLIA_MIN   = 3000;
static const uint16_t CFG_SOGLIA_MAX   = 4200;
static uint32_t s_cfgRev      = 0;                  // revisione applicata (NVS)
static uint8_t  s_cfgOgni     = CFG_OGNI_DEFAULT;   // NVS
static uint16_t s_cfgSogliaMv = 0;                  // 0 = nessuna (NVS)
// "Azzera contatori" (v26) non si esegue dentro configApplica(): li' si e'
// a meta' ciclo, e azzerare le consegne prima che cicloRisveglio() chieda
// "ho consegnato?" farebbe partire una scansione dei canali per niente. Si
// segna e si esegue a fine giro (azzeraSeChiesto()).
static bool     s_azzeraChiesto = false;
// Attraverso il sonno: quanti risvegli dall'ultima richiesta, e il
// moltiplicatore che la allontana quando l'hub non risponde (backoff: un hub
// spento non deve costare una richiesta a ogni ciclo). Partono a zero solo
// con il power-cycle, quindi il primo risveglio dopo un'accensione chiede.
RTC_DATA_ATTR static uint16_t s_rtcCfgConta = 0;
RTC_DATA_ATTR static uint8_t  s_rtcCfgPasso = 1;

// Quanto resta sveglio dopo un'accensione vera prima di cominciare a dormire.
// E' LA VIA DI RIENTRO: un nodo che dorme non risponde all'OTA, quindi deve
// esistere un modo sicuro per riprenderlo, e togliere e rimettere corrente e'
// l'unico che funziona sempre. In questa finestra la pagina risponde, e da li'
// si spegne il sonno.
static const uint32_t VEGLIA_MS = 5UL * 60000;

// Quanto si aspetta il WELCOME dell'hub al risveglio prima di rinunciare e
// tornare a dormire. Senza tetto, un hub spento terrebbe il nodo sveglio a
// consumare finche' la batteria non finisce.
static const uint32_t PAIRING_MS = 4000;

// Ultimo segno di vita di un OTA: non si va a dormire mentre sta scrivendo la
// partizione, o l'aggiornamento muore a meta'.
static uint32_t s_otaLastMs = 0;

// Ultima lettura valida, quella che la pagina web mostra fra un campione e il
// successivo. Tenuta a parte dalle variabili locali di readAndPrint() apposta:
// la web UI puo' chiedere lo stato in qualunque istante, anche mentre il
// sensore e' spento o non risponde, e deve poter dire "l'ultima buona era
// questa" invece di lampeggiare a vuoto.
static bool     s_hasReading = false;
static uint32_t s_lastGoodMs = 0;   // millis() dell'ultima lettura riuscita
static float s_tempAht = NAN, s_hum = NAN, s_tempBmp = NAN;
static float s_press = NAN, s_dewpoint = NAN;

// Estremi dall'ultimo avvio (RAM, azzerati a ogni boot).
static float s_tMin = NAN, s_tMax = NAN;
static float s_hMin = NAN, s_hMax = NAN;
static float s_pMin = NAN, s_pMax = NAN;

static void trackMinMax(float v, float &mn, float &mx) {
  if (isnan(v)) return;
  if (isnan(mn) || v < mn) mn = v;
  if (isnan(mx) || v > mx) mx = v;
}

// ---------------------------------------------------------------------------
// Impostazioni persistite in NVS
// ---------------------------------------------------------------------------
// Stesso pattern di settings.cpp di EnvNode_C3: si apre la NVS, si legge o si
// scrive, si chiude subito. Mai tenuta aperta, e soprattutto mai scritta a
// ogni giro - la flash ha un numero finito di cicli di cancellazione, e qui si
// scrive solo quando l'utente cambia davvero un valore dalla pagina.
static const uint32_t INTERVALLO_MIN_S     = 2;
static const uint32_t INTERVALLO_MAX_S     = 3600;
// 300 s e' la cadenza di progetto (docs/Stazione-Meteo.md): con un nodo che
// dorme, l'intervallo E' anche la durata del sonno, quindi questo numero da
// solo decide l'autonomia. I 60 s con cui e' girata la prima notte erano un
// valore da banco di prova, tenuto per vedere subito se i pacchetti
// arrivavano. NB: e' solo il DEFAULT - un nodo gia' in funzione ha il suo
// valore in NVS e continua a usare quello finche' non lo si cambia dalla
// pagina.
static const uint32_t INTERVALLO_DEFAULT_S = 300;

// Trieste. E' una STIMA da calibrare, non un dato: conta circa 1 hPa ogni 8 m,
// quindi sbagliarla di 50 m sposta la pressione di 6 hPa e rende il confronto
// con i bollettini senza senso. Dalla pagina si calibra in un minuto inserendo
// la pressione al livello del mare letta da un bollettino locale.
static const float ALTITUDINE_DEFAULT_M = 40.0f;
static const float ALTITUDINE_MIN_M     = -400.0f;   // Mar Morto, per dire
static const float ALTITUDINE_MAX_M     = 4000.0f;

static uint32_t s_intervalloS = INTERVALLO_DEFAULT_S;
static float    s_altitudineM = ALTITUDINE_DEFAULT_M;

static void settingsLoad() {
  Preferences p;
  // In sola lettura begin() torna false se il namespace non esiste ancora:
  // e' il primo avvio, e i default sono gia' a posto.
  if (!p.begin("meteonode", true)) return;
  s_intervalloS = p.getULong("intervallo", INTERVALLO_DEFAULT_S);
  s_altitudineM = p.getFloat("altitudine", ALTITUDINE_DEFAULT_M);
  s_sleepOn     = p.getBool("sleep", false);
  s_wakeTot     = p.getULong("w_tot", 0);
  s_wakeOk      = p.getULong("w_ok", 0);
  s_canaleNoto  = (uint8_t)p.getULong("canale", 0);
  s_scanOk      = p.getULong("ch_scan", 0);
  s_cfgRev      = p.getULong("cfg_rev", 0);
  s_cfgOgni     = p.getUChar("cfg_ogni", CFG_OGNI_DEFAULT);
  s_cfgSogliaMv = p.getUShort("cfg_soglia", 0);
  if (s_cfgOgni < 1 || s_cfgOgni > CFG_OGNI_MAX) s_cfgOgni = CFG_OGNI_DEFAULT;
  if (s_cfgSogliaMv && (s_cfgSogliaMv < CFG_SOGLIA_MIN || s_cfgSogliaMv > CFG_SOGLIA_MAX)) s_cfgSogliaMv = 0;

  // Il nome impostato a mano vince su tutto. Se la chiave non c'e' o il
  // valore non e' valido, s_nome resta vuoto e nodeName() ricade sul fisso
  // o sul MAC.
  char nome[17] = "";
  p.getString("nome", nome, sizeof(nome));
  if (nomeValido(nome)) {
    strncpy(s_nome, nome, sizeof(s_nome) - 1);
    s_nome[sizeof(s_nome) - 1] = '\0';
  }
  p.end();

  if (s_intervalloS < INTERVALLO_MIN_S || s_intervalloS > INTERVALLO_MAX_S) {
    s_intervalloS = INTERVALLO_DEFAULT_S;
  }
  if (isnan(s_altitudineM) ||
      s_altitudineM < ALTITUDINE_MIN_M || s_altitudineM > ALTITUDINE_MAX_M) {
    s_altitudineM = ALTITUDINE_DEFAULT_M;
  }
}

// ---------------------------------------------------------------------------
// Storico in RAM per i grafici
// ---------------------------------------------------------------------------
// A differenza di EnvNode_C3, qui NON c'e' una microSD: lo storico vive solo
// in RAM e si azzera a ogni riavvio o stacco della batteria. E' un limite
// accettato, non una dimenticanza - il nodo serve a leggere l'ambiente adesso,
// e i dati storici veri li terra' l'hub quando ci sara' l'ESP-NOW.
//
// Griglia FISSA da 2 minuti, indipendente dall'intervallo di misura che
// l'utente puo' cambiare: 720 slot = 24 ore in circa 4,3 kB. Ogni slot tiene
// la MEDIA delle misure cadute in quella finestra, il che smorza il rumore e
// rende il grafico leggibile. Se l'intervallo di misura e' piu' lungo di due
// minuti alcuni slot restano vuoti, ed e' giusto che si veda: un buco nella
// linea e' un'informazione, una linea che tira dritto sopra un buco e' una
// bugia.
static const uint16_t HIST_SLOT      = 720;
static const uint32_t HIST_PERIODO_S = 120;
static const uint16_t HIST_SLOT_3H   = (uint16_t)(10800UL / HIST_PERIODO_S);  // 90

// Tolleranza sulla finestra del trend, in slot. NON e' un vezzo: lo slot a
// esattamente tre ore puo' essere VUOTO PER COSTRUZIONE, e con l'intervallo di
// misura di serie lo e' SEMPRE. Con misure ogni 300 s e slot da 120 s i pieni
// cadono sulle fasi {0, 2} modulo 5; lo slot cercato sta 91 posizioni indietro
// rispetto a quello in cui si sta misurando (90 dall'ultimo CHIUSO), e
// 91 modulo 5 = 1, quindi le fasi cercate sono {4, 1} — disgiunte da {0, 2}.
// Nessuna coincidenza possibile: misurato sullo storico vero del nodo a muro,
// 199 misure su 199 trovavano il vuoto, e la pagina diceva per sempre "servono
// tre ore di storico" mentre lo storico era pieno. Il difetto era invisibile
// perche' il trend che conta si calcola sull'hub, e li' funziona: gli slot da
// 10 minuti dell'hub ricevono due campioni l'uno e sono tutti pieni.
//
// Tre slot sono +/- 6 minuti su 180, cioe' il 3,3% della finestra: sotto le
// soglie di forecast.h (0,5 hPa) vale 0,017 hPa, quindi il delta NON si
// normalizza — si guadagnerebbe una cifra che non cambia mai una
// classificazione, al prezzo di un conto in piu' da spiegare. La tolleranza
// resta stretta apposta: allargandola si finirebbe per calcolare un trend su
// una finestra molto piu' corta, cioe' a INVENTARE la previsione che il codice
// qui sotto si rifiuta di dare.
static const uint16_t HIST_3H_TOLL   = 3;

// Valori a interi scalati invece che float: dimezza la RAM e vale la pena,
// perche' la risoluzione che serve a un grafico e' molto minore di quella di
// un float. INT16_MIN fa da sentinella di "slot senza dati".
static const int16_t HIST_VUOTO = INT16_MIN;

static int16_t  s_hT[HIST_SLOT];   // gradi C  x100
static int16_t  s_hH[HIST_SLOT];   // %RH      x100
static int16_t  s_hP[HIST_SLOT];   // (hPa x10) - 10000, cioe' 672..1327 hPa
static uint16_t s_hCount = 0;      // slot occupati
static uint16_t s_hIdx   = 0;      // prossima posizione da scrivere

static uint32_t s_slotAcc     = 0;      // indice di slot in accumulo
static bool     s_slotAvviato = false;
static uint32_t s_slotUltimo  = 0;      // indice dell'ultimo slot memorizzato
// Un accumulatore per canale, con il suo contatore: i due chip possono
// fallire in modo indipendente, e se cade il BMP280 non c'e' motivo di
// buttare via anche la temperatura dell'AHT20 di quella finestra.
static double   s_accT = 0, s_accH = 0, s_accP = 0;
static uint16_t s_accNT = 0, s_accNH = 0, s_accNP = 0;

static int16_t histScalaT(float v) { return (int16_t)lroundf(v * 100.0f); }
static int16_t histScalaH(float v) { return (int16_t)lroundf(v * 100.0f); }
static int16_t histScalaP(float v) { return (int16_t)lroundf(v * 10.0f - 10000.0f); }

static void histPush(int16_t t, int16_t h, int16_t p) {
  s_hT[s_hIdx] = t;
  s_hH[s_hIdx] = h;
  s_hP[s_hIdx] = p;
  s_hIdx = (uint16_t)((s_hIdx + 1) % HIST_SLOT);
  if (s_hCount < HIST_SLOT) s_hCount++;
}

static void histPushVuoto() { histPush(HIST_VUOTO, HIST_VUOTO, HIST_VUOTO); }

// Legge lo slot "back" posizioni indietro rispetto al piu' recente
// (back = 0 e' il piu' recente). Torna false se non c'e' o se e' vuoto.
static bool histAt(uint16_t back, float* t, float* h, float* p) {
  if (back >= s_hCount) return false;
  const uint16_t pos = (uint16_t)((s_hIdx + HIST_SLOT - 1 - back) % HIST_SLOT);
  if (s_hT[pos] == HIST_VUOTO && s_hP[pos] == HIST_VUOTO) return false;
  if (t) *t = (s_hT[pos] == HIST_VUOTO) ? NAN : s_hT[pos] / 100.0f;
  if (h) *h = (s_hH[pos] == HIST_VUOTO) ? NAN : s_hH[pos] / 100.0f;
  if (p) *p = (s_hP[pos] == HIST_VUOTO) ? NAN : (s_hP[pos] + 10000.0f) / 10.0f;
  return true;
}

// Come histAt, ma se lo slot chiesto e' vuoto accetta il pieno piu' vicino
// entro "toll" posizioni. Torna anche QUALE slot ha usato, cosi' chi chiama
// puo' dire su che finestra ha davvero fatto il conto invece di dichiarare
// tre ore che non sono tre ore.
static bool histVicino(uint16_t back, uint16_t toll, float* p, uint16_t* backUsato) {
  for (uint16_t d = 0; d <= toll; d++) {
    // A parita' di distanza si prova prima il piu' VECCHIO: la finestra resta
    // lunga almeno quanto quella chiesta, e un trend calcolato su un tratto
    // piu' corto e' piu' sensibile al rumore del sensore.
    const uint16_t cand[2] = { (uint16_t)(back + d), (uint16_t)(back - d) };
    for (uint8_t k = 0; k < 2; k++) {
      if (d == 0 && k == 1) continue;             // stesso slot, gia' provato
      if (cand[k] > (uint16_t)(back + toll)) continue;  // back - d e' andato sotto zero
      float v = NAN;
      if (histAt(cand[k], nullptr, nullptr, &v) && !isnan(v)) {
        if (p) *p = v;
        if (backUsato) *backUsato = cand[k];
        return true;
      }
    }
  }
  return false;
}

// Chiude lo slot in accumulo e apre quello nuovo, riempiendo di vuoti gli
// slot eventualmente saltati in mezzo (nodo fermo, sensore spento, ora
// spostata dal primo sync NTP).
static void histChiudiSlot(uint32_t slotNuovo) {
  histPush(s_accNT ? histScalaT((float)(s_accT / s_accNT)) : HIST_VUOTO,
           s_accNH ? histScalaH((float)(s_accH / s_accNH)) : HIST_VUOTO,
           s_accNP ? histScalaP((float)(s_accP / s_accNP)) : HIST_VUOTO);
  s_slotUltimo = s_slotAcc;

  // I buchi. Il tetto e' HIST_SLOT: dopo un giorno di assenza il buffer e'
  // comunque tutto da buttare, e senza il tetto un salto dell'orologio di
  // mesi bloccherebbe loop() in un ciclo lunghissimo.
  uint32_t mancanti = (slotNuovo > s_slotAcc + 1) ? (slotNuovo - s_slotAcc - 1) : 0;
  if (mancanti > HIST_SLOT) mancanti = HIST_SLOT;
  for (uint32_t i = 0; i < mancanti; i++) histPushVuoto();
  if (mancanti) s_slotUltimo = slotNuovo - 1;

  s_slotAcc = slotNuovo;
  s_accT = s_accH = s_accP = 0;
  s_accNT = s_accNH = s_accNP = 0;
}

static void histFeed(float t, float h, float p) {
  const uint32_t slot = (uint32_t)(rtctime_now() / (time_t)HIST_PERIODO_S);

  if (!s_slotAvviato) {
    s_slotAcc = slot;
    s_slotUltimo = slot;
    s_slotAvviato = true;
  } else if (slot != s_slotAcc) {
    histChiudiSlot(slot);
  }

  if (!isnan(t)) { s_accT += t; s_accNT++; }
  if (!isnan(h)) { s_accH += h; s_accNH++; }
  if (!isnan(p)) { s_accP += p; s_accNP++; }
}

// Istante dello slot piu' recente memorizzato: la pagina ricostruisce l'asse
// dei tempi da qui e dal passo, senza che si debbano mandare 720 timestamp.
static time_t histUltimoTs() {
  return (time_t)s_slotUltimo * (time_t)HIST_PERIODO_S;
}

// ---------------------------------------------------------------------------
// Trend barometrico
// ---------------------------------------------------------------------------
// La previsione di un barometro di casa e' tutta qui: quanto e' cambiata la
// pressione nelle ultime tre ore. Il valore di tre ore fa si legge dallo
// storico, che e' anche il motivo per cui lo storico non e' solo un vezzo
// grafico. Finche' non ci sono tre ore di dati il trend resta IGNOTO, e la
// pagina lo dice invece di mostrare una previsione inventata.
static forecast_trend_t s_trend   = TREND_IGNOTO;
static float            s_delta3h = NAN;
// Su quanti secondi il delta e' stato calcolato davvero. Esposto in
// /api/stato: senza, il giorno che la tolleranza non bastasse piu' si
// tornerebbe a "non ancora noto" in silenzio, cioe' allo stesso guasto muto
// che questa correzione ha tolto.
static uint32_t         s_delta3hFinestraS = 0;

static void aggiornaTrend() {
  float p3h = NAN;
  uint16_t backUsato = 0;
  if (isnan(s_press) ||
      !histVicino(HIST_SLOT_3H, HIST_3H_TOLL, &p3h, &backUsato) || isnan(p3h)) {
    s_trend = TREND_IGNOTO;
    s_delta3h = NAN;
    s_delta3hFinestraS = 0;
    return;
  }
  // +1 perche' back = 0 e' lo slot gia' CHIUSO, quindi vecchio di un periodo.
  s_delta3hFinestraS = (uint32_t)(backUsato + 1) * HIST_PERIODO_S;
  // Il confronto si fa su valori riportati al livello del mare. Con la stessa
  // altitudine per entrambi il fattore e' costante e la differenza cambia di
  // pochissimo, ma tenerlo esplicito evita di dover ricordare perche' era
  // lecito ometterlo il giorno che l'altitudine diventasse variabile.
  s_delta3h = forecast_sea_level_hpa(s_press, s_altitudineM)
            - forecast_sea_level_hpa(p3h,     s_altitudineM);
  s_trend = forecast_classify_hyst(s_delta3h, s_trend);
}

// ---------------------------------------------------------------------------
// Alimentazione del sensore
// ---------------------------------------------------------------------------
// Spegnendo, SDA e SCL vanno messi a ingresso SENZA pull-up prima di togliere
// il VCC. I pull-up dell'I2C stanno sulla basetta e si spengono con lei: un
// pin dell'ESP32 lasciato alto spingerebbe corrente nei piedini di un chip non
// alimentato e, attraverso i diodi di protezione, ne alimenterebbe in parte il
// VDD. Il sensore resterebbe "mezzo acceso", consumando e senza resettarsi
// pulito. Qui non cambia niente di visibile, ma e' la sequenza che servira'
// tale e quale al deep sleep di Fase 4: meglio averla giusta da subito.
//
// `attendi` = false solo prima del deep sleep: lassu' i condensatori del
// modulo hanno 300 s per scaricarsi da soli, e aspettarli da svegli costava
// 300 ms di CPU accesa su una veglia da ~680.
static void sensorPower(bool on, bool attendi = true) {
  if (on) {
    // Se veniamo da un deep sleep questo pin e' ancora INCHIODATO basso
    // dall'hold messo in vaiADormire(). Finche' non lo si rilascia,
    // pinMode()/digitalWrite() non hanno alcun effetto: il sensore non si
    // accende, l'I2C non risponde e sembra un guasto di saldatura. Va fatto
    // qui e non nel setup(), perche' il percorso di risveglio (cicloRisveglio())
    // il setup() non lo esegue.
    gpio_hold_dis((gpio_num_t)PIN_SENSOR_PWR);
#if BATTERY_ADC_ENABLED
    // Stessa storia per il pin del partitore, inchiodato prima di dormire per
    // spegnerne il buffer d'ingresso: se non si rilascia, analogRead legge un
    // pin bloccato -- una tensione ferma, che su una batteria e' la bugia piu'
    // credibile di tutte.
    gpio_hold_dis((gpio_num_t)PIN_BATTERY);
#endif
    // E per SDA e SCL, inchiodati bassi anche loro da v21: con l'hold ancora
    // su, Wire.begin() non li riconfigura e il bus resta a zero -- nessun
    // sensore risponde, e di nuovo sembra una saldatura.
    gpio_hold_dis((gpio_num_t)PIN_SDA);
    gpio_hold_dis((gpio_num_t)PIN_SCL);
    gpio_deep_sleep_hold_dis();
    pinMode(PIN_SENSOR_PWR, OUTPUT);
    digitalWrite(PIN_SENSOR_PWR, HIGH);
    delay(SENSOR_BOOT_MS);
    Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
    // Timeout corto: il default e' 50 ms, e su un indirizzo vuoto si paga
    // tutto. A 100 kHz una transazione vera dura meno di un millisecondo,
    // quindi 10 ms sono gia' larghissimi e la scansione completa costa
    // frazioni di secondo invece di secondi.
    Wire.setTimeOut(10);
  } else {
    Wire.end();
    pinMode(PIN_SDA, INPUT);
    pinMode(PIN_SCL, INPUT);
    pinMode(PIN_SENSOR_PWR, OUTPUT);
    digitalWrite(PIN_SENSOR_PWR, LOW);
    if (attendi) delay(SENSOR_OFF_MS);
  }
  s_powered = on;
}

// ---------------------------------------------------------------------------
// Diagnostica I2C
// ---------------------------------------------------------------------------
static bool i2cPresente(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

// Scansione completa: 112 indirizzi. Serve a capire un cablaggio sbagliato
// ("c'e' qualcosa, ma non dove me lo aspetto"), quindi si fa SU RICHIESTA -
// comando 's' o pulsante nella pagina - e non dentro sensorsBegin(), che ha
// solo bisogno di sapere se i tre indirizzi noti rispondono. Con il timeout
// di Wire abbassato a 10 ms l'intera scansione costa comunque poco: misurata
// il 2026-08-22, non si vede nemmeno come buco fra due letture.
static uint8_t i2cScan() {
  Serial.println(F("  scansione bus I2C 0x08-0x77..."));
  uint8_t found = 0;
  for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() != 0) continue;
    found++;
    Serial.printf("    0x%02X  ", addr);
    if (addr == ADDR_AHT20) {
      Serial.print(F("<- AHT20 (temperatura + umidita')"));
    } else if (addr == ADDR_BMP_LOW || addr == ADDR_BMP_HIGH) {
      Serial.print(F("<- BMP280 (pressione)"));
    } else {
      Serial.print(F("<- sconosciuto"));
    }
    Serial.println();
  }
  if (found == 0) {
    Serial.println(F("    NESSUN dispositivo."));
    Serial.println(F("    Controlla, in quest'ordine: GND in comune; VCC sul pad D3;"));
    Serial.println(F("    SDA su D4 e SCL su D2 non invertiti; stagno freddo sui 4 fili."));
  }
  return found;
}

// Il registro 0xD0 e' l'ID del chip, allo stesso indirizzo su BMP280 e BME280.
// Serve a distinguere il modulo atteso dal clone: se qui esce 0x60 il chip e'
// un BME280 e Adafruit_BMP280::begin() fallisce, ma il modulo non e' rotto -
// basta cambiare libreria (Adafruit BME280) e si guadagna una seconda umidita'.
// Legge i 24 byte di calibrazione (0x88-0x9F, little endian).
static bool bmpLeggiCalibrazione(uint8_t addr) {
  uint8_t c[24];
  Wire.beginTransmission(addr);
  Wire.write(0x88);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, (uint8_t)24) != 24) return false;
  for (uint8_t i = 0; i < 24; i++) c[i] = Wire.read();
  auto u16 = [&](uint8_t i) { return (uint16_t)(c[i] | (c[i + 1] << 8)); };
  s_bmpT1 = u16(0);  s_bmpT2 = (int16_t)u16(2);  s_bmpT3 = (int16_t)u16(4);
  s_bmpP1 = u16(6);  s_bmpP2 = (int16_t)u16(8);  s_bmpP3 = (int16_t)u16(10);
  s_bmpP4 = (int16_t)u16(12); s_bmpP5 = (int16_t)u16(14); s_bmpP6 = (int16_t)u16(16);
  s_bmpP7 = (int16_t)u16(18); s_bmpP8 = (int16_t)u16(20); s_bmpP9 = (int16_t)u16(22);
  return s_bmpP1 != 0;   // P1 = 0 farebbe dividere per zero: calibrazione inutile
}

// Pressione in hPa dal registro grezzo, compensata con una temperatura data
// da fuori (t_fine = T * 5120, l'inverso di T = t_fine / 5120 del datasheet).
// Formula a 64 bit del datasheet BMP280, par. 3.11.3. NAN se non si puo'.
static float bmpPressioneConT(float tC) {
  if (!s_bmpCalOk || isnan(tC)) return NAN;
  uint8_t d[3];
  Wire.beginTransmission(s_bmpAddr);
  Wire.write(0xF7);
  if (Wire.endTransmission(false) != 0) return NAN;
  if (Wire.requestFrom(s_bmpAddr, (uint8_t)3) != 3) return NAN;
  for (uint8_t i = 0; i < 3; i++) d[i] = Wire.read();
  const int32_t adcP = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
  if (adcP == 0x80000) return NAN;   // misura saltata
  const int32_t tFine = (int32_t)lroundf(tC * 5120.0f);
  int64_t v1 = (int64_t)tFine - 128000;
  int64_t v2 = v1 * v1 * (int64_t)s_bmpP6;
  v2 = v2 + ((v1 * (int64_t)s_bmpP5) << 17);
  v2 = v2 + (((int64_t)s_bmpP4) << 35);
  v1 = ((v1 * v1 * (int64_t)s_bmpP3) >> 8) + ((v1 * (int64_t)s_bmpP2) << 12);
  v1 = ((((int64_t)1) << 47) + v1) * ((int64_t)s_bmpP1) >> 33;
  if (v1 == 0) return NAN;
  int64_t p = 1048576 - adcP;
  p = (((p << 31) - v2) * 3125) / v1;
  v1 = (((int64_t)s_bmpP9) * (p >> 13) * (p >> 13)) >> 25;
  v2 = (((int64_t)s_bmpP8) * p) >> 19;
  p = ((p + v1 + v2) >> 8) + (((int64_t)s_bmpP7) << 4);
  return (float)(p / 256.0 / 100.0);
}

static uint8_t readChipId(uint8_t addr) {
  Wire.beginTransmission(addr);
  Wire.write(0xD0);
  if (Wire.endTransmission() != 0) return 0;
  if (Wire.requestFrom(addr, (uint8_t)1) != 1) return 0;

  const uint8_t id = Wire.read();
  Serial.printf("  chip ID a 0x%02X: 0x%02X  ", addr, id);
  switch (id) {
    case 0x58:
      Serial.println(F("= BMP280, quello atteso"));
      break;
    case 0x60:
      Serial.println(F("= BME280! ha anche l'umidita': serve Adafruit BME280, non BMP280"));
      break;
    case 0x56:
    case 0x57:
      Serial.println(F("= BMP280 campione di preproduzione, va bene lo stesso"));
      break;
    default:
      Serial.println(F("= sconosciuto"));
      break;
  }
  return id;
}

// ---------------------------------------------------------------------------
// Init dei due chip
// ---------------------------------------------------------------------------
// Chiamata sia al boot sia dopo ogni power-cycle: e' il punto in cui, quando
// arrivera' il deep sleep, si aggancera' anche il risveglio. Il sensore va
// reinizializzato OGNI volta che riceve corrente, non solo al primo avvio.
static void sensorsBegin() {
  s_ahtOk = false;
  s_bmpOk = false;
  s_bmpAddr = 0;
  s_bmpChipId = 0;

  const uint32_t tInizio = millis();
  Serial.println(F("--- init sensore ---"));
  sensorPower(true);

  // Solo i tre indirizzi che ci interessano, non tutto il bus: init corto
  // (vedi la nota su i2cScan()). Se qui non risponde nessuno, il comando 's'
  // fa la scansione completa e dice se c'e' qualcosa altrove.
  Serial.printf("  presenti: 0x38 %s, 0x76 %s, 0x77 %s\n",
                i2cPresente(ADDR_AHT20)    ? "si" : "no",
                i2cPresente(ADDR_BMP_LOW)  ? "si" : "no",
                i2cPresente(ADDR_BMP_HIGH) ? "si" : "no");

  s_ahtOk = aht.begin(&Wire);
  Serial.print(F("  AHT20  : "));
  Serial.println(s_ahtOk ? F("ok") : F("NON risponde"));

  for (uint8_t i = 0; i < 2 && !s_bmpOk; i++) {
    const uint8_t addr = (i == 0) ? ADDR_BMP_LOW : ADDR_BMP_HIGH;
    const uint8_t id = readChipId(addr);
    if (id == 0) continue;               // niente a questo indirizzo
    s_bmpChipId = id;
    if (bmp.begin(addr)) {
      s_bmpOk = true;
      s_bmpAddr = addr;
      s_bmpCalOk = bmpLeggiCalibrazione(addr);
    }
  }
  Serial.print(F("  BMP280 : "));
  if (s_bmpOk) {
    Serial.printf("ok a 0x%02X\n", s_bmpAddr);
    // MODE_NORMAL va bene per un banco sempre alimentato. In Fase 4, a
    // batteria, questo diventera' MODE_FORCED: una conversione su richiesta e
    // poi il chip torna a dormire da solo.
    bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                    Adafruit_BMP280::SAMPLING_X2,    // temperatura
                    Adafruit_BMP280::SAMPLING_X16,   // pressione
                    Adafruit_BMP280::FILTER_X16,
                    Adafruit_BMP280::STANDBY_MS_500);
  } else {
    Serial.println(F("NON risponde"));
  }

  s_failStreak = 0;
  // Quanto e' durato: e' il tempo in cui loop() non gira, quindi il tempo in
  // cui il web server non risponde. Se un giorno risalisse sopra il secondo,
  // e' qui che si e' rotto qualcosa.
  Serial.printf("  init completato in %lu ms\n", (unsigned long)(millis() - tInizio));
  Serial.println(F("--------------------"));
}

static void sensorsRestart(const __FlashStringHelper *perche) {
  Serial.print(F("\n[power-cycle] "));
  Serial.println(perche);
  s_powerCycles++;
  sensorPower(false);
  sensorsBegin();
}

// ---------------------------------------------------------------------------
// Lettura
// ---------------------------------------------------------------------------
// Punto di rugiada con la formula di Magnus. Qui serve solo a dire "il numero
// e' plausibile".
//
// IL "QUANDO APRIRE LE FINESTRE" NON SI FA QUI, e questo commento diceva il
// contrario: prevedeva un ventilation.h header-only su questo nodo, come
// comfort.h di EnvNode_C3. Sulla grandezza aveva ragione -- si ragiona di
// umidita' ASSOLUTA, non di sola temperatura, ed e' la stessa conclusione a
// cui e' arrivato poi meteo_calc.h sull'hub. Sul posto no: il verdetto e' un
// CONFRONTO FRA DUE NODI (dentro contro fuori), e un nodo vede solo se'
// stesso -- quello esterno non sa che esiste un salotto.
//
// Va quindi sull'hub, che e' l'unico posto dove i due numeri si incontrano.
// E' esattamente la ragione per cui ci e' finito anche il trend barometrico
// (vedi remote_nodes.h): non e' una scelta di comodo, e' l'unico posto dove il
// calcolo ha gli ingredienti.
static float dewPointC(float tempC, float rhPct) {
  const float a = 17.62f, b = 243.12f;
  const float g = (a * tempC) / (b + tempC) + logf(rhPct / 100.0f);
  return (b * g) / (a - g);
}

// Il rapporto del partitore, MISURATO col multimetro sui resistori veri e non
// dato per buono: (R1+R2)/R2. Al 5% di tolleranza l'errore arriverebbe a
// +-200 mV su una cella LiPo, cioe' la differenza fra "carica a meta'" e
// "quasi scarica".
//
// Misurati il 2026-09-09 sulla millefori: R1 (BAT+ -> presa) = 0,982 MOhm,
// R2 (presa -> GND) = 0,986 MOhm, quindi 1,968 / 0,986 = 1,996. Lo scarto da
// 2,000 vale 8 mV su una cella carica: si mette perche' non costa niente, ma
// il limite vero della misura non e' qui -- e' la calibrazione di fabbrica
// dell'ADC (+-3% tipici, ~60 mV), e quella si corregge solo confrontando la
// prima lettura automatica col multimetro.
//
// I due resistori si annullano quasi del tutto perche' sono dello STESSO
// valore nominale: e' il motivo per cui un partitore si fa cosi' e non con un
// resistore di precisione.
#define BATTERY_PARTITORE 1.996f

static float readBatteryV() {
#if BATTERY_ADC_ENABLED
  // Attenuazione dichiarata e non lasciata al default: sul C3 gli 11 dB
  // portano il fondo scala a ~2,5 V, e con il partitore che dimezza una cella
  // a 4,2 V arriva al pin come 2,1 V -- dentro, ma non di tanto. Con
  // l'attenuazione sbagliata la lettura satura e si legge una batteria
  // perfettamente carica mentre si sta scaricando.
  analogSetPinAttenuation(PIN_BATTERY, ADC_11db);

  // La PRIMA lettura si butta. Il multiplexer dell'ADC ha appena cambiato
  // canale e il condensatore di campionamento porta ancora la carica di
  // prima: con 500 kOhm di impedenza della sorgente (i due resistori in
  // parallelo) quella carica si smaltisce in millisecondi, non in
  // microsecondi.
  (void)analogReadMilliVolts(PIN_BATTERY);

  // La media di otto: l'ADC di questi chip ha qualche mV di rumore, e otto
  // letture costano meno di un millisecondo.
  uint32_t mv = 0;
  for (uint8_t i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BATTERY);
  return (mv / 8.0f) * BATTERY_PARTITORE / 1000.0f;
#else
  return NAN;
#endif
}

static void readAndPrint() {
  float tAht = NAN, rh = NAN, tBmp = NAN, hPa = NAN;
  bool ahtRead = false, bmpRead = false;

  if (s_ahtOk) {
    sensors_event_t evHum, evTemp;
    if (aht.getEvent(&evHum, &evTemp)) {
      tAht = evTemp.temperature;
      rh = evHum.relative_humidity;
      ahtRead = !isnan(tAht) && !isnan(rh);
    }
  }
  if (s_bmpOk) {
    tBmp = bmp.readTemperature();
    // v33: una temperatura impossibile vuol dire registro guasto (visto su un
    // modulo nuovo: sempre 0, cioe' -146,7 C), e la pressione che la libreria
    // ne ricava e' sbagliata di 240 hPa. Si ricompensa con quella dell'AHT20,
    // che sta a pochi millimetri; senza AHT20 la pressione non si dichiara.
    if (isnan(tBmp) || tBmp < -40.0f || tBmp > 85.0f) {
      if (!s_bmpTGuasta) Serial.println(F("  BMP280: temperatura guasta, pressione compensata con l'AHT20"));
      s_bmpTGuasta = true;
      tBmp = NAN;
      hPa = ahtRead ? bmpPressioneConT(tAht) : NAN;
      bmpRead = !isnan(hPa) && hPa > 300.0f && hPa < 1200.0f;
    } else {
      hPa = bmp.readPressure() / 100.0f;
      bmpRead = !isnan(hPa) && hPa > 300.0f && hPa < 1200.0f;
    }
  }

  Serial.printf("[%7.1f s] ", millis() / 1000.0f);

  if (ahtRead) {
    Serial.printf("AHT20 %6.2f C %5.1f %%RH  |  ", tAht, rh);
  } else {
    Serial.print(F("AHT20   --.-- C  --.- %RH  |  "));
  }

  if (bmpRead) {
    Serial.printf("BMP280 %6.2f C %8.2f hPa", tBmp, hPa);
  } else {
    Serial.print(F("BMP280   --.-- C   ---.-- hPa"));
  }

  if (ahtRead) {
    Serial.printf("  |  rugiada %5.1f C", dewPointC(tAht, rh));
  }
  Serial.println();

  // Le due temperature vengono da chip diversi sulla stessa basetta: devono
  // somigliarsi. Uno scarto grosso e' il primo sintomo di un chip che scalda,
  // di una lettura sballata o di un modulo montato male - roba che a un
  // controllo distratto sembrerebbe comunque una misura buona.
  if (ahtRead && bmpRead && fabsf(tAht - tBmp) > 2.0f) {
    Serial.printf("            ! le due temperature differiscono di %.2f C: da guardare\n",
                  fabsf(tAht - tBmp));
  }

  // Aggiorna lo stato che legge la web UI. Solo con dati validi: un campione
  // fallito non deve cancellare l'ultima lettura buona.
  if (ahtRead) {
    s_tempAht = tAht;
    s_hum = rh;
    s_dewpoint = dewPointC(tAht, rh);
    trackMinMax(tAht, s_tMin, s_tMax);
    trackMinMax(rh, s_hMin, s_hMax);
  }
  if (bmpRead) {
    s_tempBmp = tBmp;
    s_press = hPa;
    trackMinMax(hPa, s_pMin, s_pMax);
  }

  // Nello storico va SOLO quello che e' stato letto davvero: passare il valore
  // di una lettura scartata (una pressione fuori range, per dire) sporcherebbe
  // la media dello slot con un dato che abbiamo gia' deciso di non credere.
  histFeed(ahtRead ? tAht : NAN, ahtRead ? rh : NAN, bmpRead ? hPa : NAN);
  aggiornaTrend();

  if (ahtRead || bmpRead) {
    s_hasReading = true;
    s_lastGoodMs = millis();
    s_reads++;
    s_failStreak = 0;
  } else {
    s_readErrors++;
    if (++s_failStreak >= MAX_FAIL_STREAK) {
      sensorsRestart(F("troppe letture fallite di fila"));
    }
  }

  // Trasmissione all'hub. Si manda ANCHE una lettura fallita, con NAN sui
  // canali mancanti: "sono vivo ma il sensore non risponde" e' una
  // informazione, il silenzio no - da fuori sarebbe indistinguibile da un
  // nodo morto, che e' proprio cio' che l'hub sta cercando di riconoscere.
  // Non fa niente finche' non si e' associati, quindi niente da proteggere
  // con un if. Attenzione: puo' trattenere loop() fino a ~1 s quando l'hub
  // non risponde (ritentativi di EspNowLink), accettabile a questa cadenza.
  const float battV = readBatteryV();
  const bool consegnato =
    hub_send_measure(ahtRead ? tAht : NAN,
                     ahtRead ? rh   : NAN,
                     bmpRead ? hPa  : NAN,
                     isnan(battV) ? 0 : (uint16_t)(battV * 1000.0f));

  // La soglia di batteria (v24): un nodo lasciato SVEGLIO col WiFi consuma
  // ~70 mA e svuota una cella in meno di un giorno. Nessun limite di tempo,
  // ma uno di carica: sotto la soglia torna a dormire da solo. Solo dove la
  // batteria si misura davvero (BATTERY_ADC_ENABLED); il nodo a muro legge NAN.
  if (!s_sleepOn && s_cfgSogliaMv && !isnan(battV) && battV * 1000.0f < s_cfgSogliaMv) {
    Serial.printf("[config] batteria %.0f mV sotto la soglia di %u: torno a dormire\n",
                  battV * 1000.0f, s_cfgSogliaMv);
    s_sleepOn = true;
    Preferences p;
    if (p.begin("meteonode", false)) { p.putBool("sleep", true); p.end(); }
  }

  if (consegnato) {
    aggn_consegnato();   // v29: il primo DATA consegnato conferma un firmware nuovo
    configChiedi();
  }
}

// La richiesta di configurazione (v24): sveglio dopo ogni DATA, in sonno
// una volta ogni N risvegli (piu' di rado se l'hub non ha risposto).
static void configChiedi() {
  uint32_t timeout = CONFIG_TIMEOUT_MS;
  if (s_sleepOn) {
    const uint16_t ogni = (uint16_t)s_cfgOgni * s_rtcCfgPasso;
    if (s_rtcCfgConta++ % ogni) return;
    timeout = CONFIG_TIMEOUT_SONNO_MS;
  }
  link_message_t stato;
  configStato(stato);
  link_message_t risposta = {};
  const int esito = hub_chiedi_config(&stato, &risposta, timeout);
  configCredenziali();   // arrivano PRIMA della risposta, se arrivano
  if (esito == 1) {
    s_rtcCfgPasso = 1;
    // Solo una revisione PIU' ALTA: "niente" ha la stessa, e una risposta
    // ripetuta o vecchia non deve rieseguire le azioni.
    if (risposta.seq > s_cfgRev) configApplica(risposta);
  } else if (esito == 0 && s_rtcCfgPasso < 8) {
    s_rtcCfgPasso *= 2;
  }
}

// La richiesta porta i valori IN VIGORE (contratto in EspNowLink.h) e le
// capacita': da v26 il nodo sa dissociarsi.
static void configStato(link_message_t& stato) {
  stato = {};
  stato.seq        = s_cfgRev;
  stato.value[0]   = (float)s_intervalloS;
  stato.value[1]   = (float)s_cfgOgni;
  stato.battery_mv = (s_sleepOn ? LINK_CFG_SONNO : 0) | LINK_CFG_SA_DISSOCIARSI | LINK_CFG_SA_NOME;
  // v27: l'impronta delle credenziali WiFi e il numero di versione, nel name
  // della richiesta (contratto in EspNowLink.h). Accende LINK_CFG_SA_WIFI.
  Link_CfgReqSetExt(&stato, wcfg_impronta(), (uint8_t)atoi(FW_VERSION + 1));
  // v29: la scheda, l'esito dell'ultimo aggiornamento e la versione scartata
  // (contratto in EspNowLink.h). DOPO SetExt, che azzera il campo.
  stato.name[5] = (char)NODO_VARIANTE_NUM;
  stato.name[6] = (char)aggn_esito();
  stato.name[7] = (char)aggn_scartata();
  stato.battery_mv |= LINK_CFG_SA_AGGIORNARSI;
  // v35: motivo e numero dell'ultimo avvio vero (contratto in EspNowLink.h).
  // 0 = NVS non leggibile a quell'avvio: allora non si dice niente.
  if (s_rtcBootN) {
    stato.name[8] = (char)s_rtcBootMotivo;
    memcpy(&stato.name[9], &s_rtcBootN, 4);   // little endian, come il resto
    stato.battery_mv |= LINK_CFG_SA_RIAVVIO;
  }
}

// Credenziali arrivate dall'hub insieme alla risposta (v27): il tag GCM e'
// gia' verificato. Si salvano e basta: il nodo a batteria le usera' alla
// prossima veglia con WiFi, quello sveglio alla prossima riconnessione --
// provarle subito costerebbe una connessione a ogni cambio, e se fossero
// sbagliate restano le precedenti (net_ota.cpp).
static void configCredenziali() {
  char ssid[LINK_WIFI_SSID_LEN], pass[LINK_WIFI_PASS_LEN];
  if (!Link_Node_TakeWifi(ssid, pass)) return;
  const bool nuove = wcfg_nuove(ssid, pass);
  memset(pass, 0, sizeof(pass));
  Serial.printf("[config] credenziali WiFi dall'hub: rete \"%s\"%s\n", ssid,
                nuove ? ", salvate" : ", uguali a quelle che ho");
}

// Azzera i contatori diagnostici, chiesto dall'hub (v26). Non tocca niente
// che serva a funzionare: associazione, canale, sequenza, risvegli muti di
// fila (s_rtcFailRun, che decide l'uscita di sicurezza), boot_count.
static void azzeraSeChiesto() {
  if (!s_azzeraChiesto) return;
  s_azzeraChiesto = false;
  s_wakeTot = s_wakeOk = s_scanOk = 0;
  s_reads = s_readErrors = 0;
  s_rtcReads = s_rtcErrors = s_rtcSent = s_rtcFail = 0;
  hub_azzera_contatori();
  Preferences p;
  if (p.begin("meteonode", false)) {
    p.putULong("w_tot", 0);
    p.putULong("w_ok", 0);
    p.putULong("ch_scan", 0);
    p.end();
  }
  Serial.println(F("[config] contatori azzerati dall'hub"));
}

// Applica una configurazione dall'hub. Non ci si fida dei numeri: ognuno
// torna dentro i limiti del nodo. In NVS si scrive solo cio' che cambia.
static void configApplica(const link_message_t& r) {
  uint32_t interv = isfinite(r.value[0]) ? (uint32_t)r.value[0] : s_intervalloS;
  if (interv < INTERVALLO_MIN_S) interv = INTERVALLO_MIN_S;
  if (interv > INTERVALLO_MAX_S) interv = INTERVALLO_MAX_S;
  uint32_t ogni = isfinite(r.value[1]) ? (uint32_t)r.value[1] : s_cfgOgni;
  if (ogni < 1) ogni = 1;
  if (ogni > CFG_OGNI_MAX) ogni = CFG_OGNI_MAX;
  uint32_t soglia = isfinite(r.value[2]) ? (uint32_t)r.value[2] : 0;
  if (soglia && (soglia < CFG_SOGLIA_MIN || soglia > CFG_SOGLIA_MAX)) soglia = s_cfgSogliaMv;
  const bool sonno = (r.battery_mv & LINK_CFG_SONNO) != 0;

  // Il nome (v28) PRIMA della revisione: se il nodo si riavviasse fra le due
  // scritture, la revisione gia' applicata non lo riproporrebbe piu'. Un nome
  // che non passa nomeValido() si ignora: l'hub vedra' arrivare il vecchio e
  // la rinomina restera' "in attesa" sulla sua pagina, che e' la verita'.
  if (r.battery_mv & LINK_CFG_NOME) {
    char nome[LINK_NAME_LEN + 1] = {0};
    memcpy(nome, r.name, LINK_NAME_LEN);
    if (app_set_nome(nome)) {
      Link_SetSelfName(nodeName());
      Serial.printf("[config] nome dall'hub: \"%s\"\n", nodeName());
    } else {
      Serial.printf("[config] nome dall'hub NON valido, ignorato: \"%s\"\n", nome);
    }
  }

  Preferences p;
  if (p.begin("meteonode", false)) {
    if (interv != s_intervalloS)  { s_intervalloS = interv; p.putULong("intervallo", interv); }
    if (ogni != s_cfgOgni)        { s_cfgOgni = (uint8_t)ogni; p.putUChar("cfg_ogni", s_cfgOgni); }
    if (soglia != s_cfgSogliaMv)  { s_cfgSogliaMv = (uint16_t)soglia; p.putUShort("cfg_soglia", s_cfgSogliaMv); }
    if (sonno != s_sleepOn)       { s_sleepOn = sonno; p.putBool("sleep", sonno); }
    // La revisione PER ULTIMA e sempre: e' cio' che impedisce di rieseguire
    // le azioni, quindi deve essere scritta prima di un eventuale riavvio.
    s_cfgRev = r.seq;
    p.putULong("cfg_rev", r.seq);
    p.end();
  }
  s_rtcCfgConta = 1;   // la prossima richiesta fra N risvegli: confermera' la revisione
  Serial.printf("[config] applicata rev %lu: %lu s, chiede ogni %lu, soglia %lu mV, sonno %s\n",
                (unsigned long)r.seq, (unsigned long)interv, (unsigned long)ogni,
                (unsigned long)soglia, sonno ? "si" : "no");

  if (r.battery_mv & LINK_CFG_AZ_AZZERA) s_azzeraChiesto = true;

  // Aggiornati (v29): IP dell'hub e numero della versione nel name, mai
  // insieme a un nome nuovo. Si annota in NVS; il nodo che dorme si riavvia
  // nella veglia col WiFi (come per "riavvia"), quello sveglio aggiorna dal
  // loop(). La revisione e' gia' scritta: niente secondo riavvio.
  if ((r.battery_mv & LINK_CFG_AZ_AGGIORNATI) && !(r.battery_mv & LINK_CFG_NOME)) {
    const uint8_t ip[4] = { (uint8_t)r.name[0], (uint8_t)r.name[1], (uint8_t)r.name[2], (uint8_t)r.name[3] };
    const uint16_t numero = (uint8_t)r.name[4] | ((uint16_t)(uint8_t)r.name[5] << 8);
    aggn_chiedi(ip, numero);
    if (s_sleepOn) {
      Serial.println(F("[config] aggiornamento chiesto dall'hub: riparto con il WiFi"));
      s_rtcMagic = 0;
      delay(100);
      ESP.restart();
    }
  }

  // Dissociati (v26). L'hub dimentica questo nodo solo quando vede la
  // revisione confermata, quindi PRIMA si conferma -- con una richiesta che
  // porta gia' la revisione nuova, ripetuta finche' l'hub non risponde (una
  // risposta vuol dire che la richiesta e' arrivata) -- e POI si dimentica
  // l'hub. Al contrario, l'hub resterebbe con un nodo che non gli parla piu'.
  // Il riavvio fa ripartire ESP-NOW da capo: HELLO, che l'hub non accetta
  // piu' finche' non si apre la finestra di associazione. Per il nodo a
  // batteria sono anche 5 minuti di WiFi: raggiungibile proprio quando non
  // e' piu' di nessuno.
  if (r.battery_mv & LINK_CFG_AZ_DISSOCIATI) {
    link_message_t stato, risposta;
    bool confermato = false;
    for (int i = 0; i < 3 && !confermato; i++) {
      configStato(stato);
      confermato = hub_chiedi_config(&stato, &risposta, CONFIG_TIMEOUT_MS) == 1;
    }
    Serial.printf("[config] dissociazione chiesta dall'hub (conferma %s): dimentico l'hub e riparto\n",
                  confermato ? "arrivata" : "NON arrivata");
    s_rtcHubMacOk = false;
    memset(s_rtcHubMac, 0, sizeof(s_rtcHubMac));
    s_rtcMagic = 0;
    delay(100);
    ESP.restart();
  }

  // Riavvia: un riavvio VERO, cioe' per il nodo a batteria anche i 5 minuti
  // di veglia con WiFi e OTA -- e' cosi' che da lontano lo si rende
  // aggiornabile. Il magic azzerato fa prendere al boot la strada normale.
  if (r.battery_mv & LINK_CFG_AZ_RIAVVIA) {
    Serial.println(F("[config] riavvio chiesto dall'hub"));
    s_rtcMagic = 0;
    delay(100);
    ESP.restart();
  }
}

// ---------------------------------------------------------------------------
// Ganci per la web UI (dichiarati in web_ui.h)
// ---------------------------------------------------------------------------
void app_get_snapshot(app_snapshot_t &out) {
  out.powered     = s_powered;
  out.aht_ok      = s_ahtOk;
  out.bmp_ok      = s_bmpOk;
  out.bmp_addr    = s_bmpAddr;
  out.bmp_chip_id = s_bmpChipId;
  out.bmp_t_guasta = s_bmpTGuasta;

  out.has_reading = s_hasReading;
  out.temp_aht    = s_tempAht;
  out.hum         = s_hum;
  out.temp_bmp    = s_tempBmp;
  out.press_hpa   = s_press;
  out.dewpoint    = s_dewpoint;

  out.temp_min  = s_tMin;  out.temp_max  = s_tMax;
  out.hum_min   = s_hMin;  out.hum_max   = s_hMax;
  out.press_min = s_pMin;  out.press_max = s_pMax;

  out.press_sea = isnan(s_press) ? NAN
                                 : forecast_sea_level_hpa(s_press, s_altitudineM);
  out.delta_3h  = s_delta3h;
  out.delta_3h_finestra_s = s_delta3hFinestraS;
  out.trend     = (uint8_t)s_trend;

  out.reads        = s_reads;
  out.read_errors  = s_readErrors;
  out.power_cycles = s_powerCycles;
  out.battery_v    = readBatteryV();

  out.intervallo_s = s_intervalloS;
  out.altitudine_m = s_altitudineM;

  out.espnow_ok      = hub_ready();
  out.espnow_paired  = hub_paired();
  out.espnow_channel = hub_channel();
  out.espnow_peer_channel = hub_channel_peer();
  out.espnow_sent    = hub_sent_ok();
  out.espnow_failed  = hub_sent_fail();
  out.espnow_hub_mac = hub_hub_mac();
  out.espnow_ripartenze        = hub_ripartenze();
  out.espnow_ripartenza_motivo = hub_ripartenza_motivo();
  out.espnow_riavvii_muti      = hub_riavvii_muti();
  out.espnow_muto_da_s         = hub_muto_da_s();
  hub_hello_stats(&out.hello_ok, &out.hello_ko);
  out.cfg_richieste   = hub_cfg_richieste();
  out.cfg_risposte    = hub_cfg_risposte();
  out.cfg_timeout     = hub_cfg_timeout();
  out.cfg_latenza_ms  = hub_cfg_latenza_ms();
  out.cfg_latenza_max = hub_cfg_latenza_max_ms();
  out.cfg_rev         = s_cfgRev;
  out.cfg_ogni        = s_cfgOgni;
  out.cfg_soglia_mv   = s_cfgSogliaMv;
}

// ---------------------------------------------------------------------------
// Configurazione dalla pagina
// ---------------------------------------------------------------------------
bool app_set_intervallo_s(uint32_t secondi) {
  if (secondi < INTERVALLO_MIN_S || secondi > INTERVALLO_MAX_S) return false;
  s_intervalloS = secondi;
  Preferences p;
  if (p.begin("meteonode", false)) {
    p.putULong("intervallo", secondi);
    p.end();
  }
  Serial.printf("[config] intervallo di misura: %lu s\n", (unsigned long)secondi);
  return true;
}

bool app_set_altitudine_m(float metri) {
  if (isnan(metri) || metri < ALTITUDINE_MIN_M || metri > ALTITUDINE_MAX_M) return false;
  s_altitudineM = metri;
  Preferences p;
  if (p.begin("meteonode", false)) {
    p.putFloat("altitudine", metri);
    p.end();
  }
  Serial.printf("[config] altitudine: %.1f m\n", metri);
  return true;
}

bool app_calibra_altitudine(float pressioneLivelloMareHpa) {
  // Serve una pressione misurata adesso: senza, non c'e' niente da cui
  // ricavare la differenza di quota.
  if (isnan(s_press)) return false;
  const float m = forecast_altitude_from_sea_level(s_press, pressioneLivelloMareHpa);
  if (isnan(m)) return false;
  Serial.printf("[config] calibrazione: misurati %.2f hPa, bollettino %.2f hPa -> %.0f m\n",
                s_press, pressioneLivelloMareHpa, m);
  return app_set_altitudine_m(m);
}

// ---------------------------------------------------------------------------
// Accesso allo storico per la web UI
// ---------------------------------------------------------------------------
uint16_t app_hist_count()    { return s_hCount; }
uint32_t app_hist_period_s() { return HIST_PERIODO_S; }
time_t   app_hist_last_ts()  { return histUltimoTs(); }

bool app_hist_at(uint16_t back, float* tempC, float* humPct, float* pressHpa) {
  return histAt(back, tempC, humPct, pressHpa);
}

const char* app_fw_version() { return FW_VERSION; }

// ---------------------------------------------------------------------------
// Diagnostica del boot
// ---------------------------------------------------------------------------
// Il contatore va in NVS perche' e' l'unica cosa che deve sopravvivere al
// riavvio che sta contando.
//
// Una scrittura per boot e' accettabile finche' i boot sono rari - una manciata
// al giorno anche in una giornata storta. Con il deep sleep NON lo sarebbe piu':
// un risveglio al minuto farebbe 1440 scritture al giorno sulla stessa chiave,
// che e' esattamente il modo di consumare la NVS che il resto del repo evita
// con cura. Per questo i risvegli sono esclusi dal conteggio - e non e' solo
// prudenza, e' anche la lettura giusta del numero: un risveglio programmato non
// e' un riavvio, e' lo stesso boot che continua.
static void bootDiagBegin() {
  s_resetReason = esp_reset_reason();
  if (s_resetReason == ESP_RST_DEEPSLEEP) return;

  Preferences p;
  if (p.begin("meteonode", false)) {
    s_bootCount = p.getULong("boot_n", 0) + 1;
    p.putULong("boot_n", s_bootCount);
    p.end();
  }
  s_rtcBootMotivo = (uint8_t)s_resetReason;
  s_rtcBootN      = s_bootCount;
}

// La causa in chiaro. Le tre che contano davvero qui: SW e' ESP.restart(),
// cioe' un OTA riuscito oppure il watchdog WiFi di net_ota; PANIC e' un crash
// del firmware; BROWNOUT e' l'alimentazione scesa sotto soglia - il sospetto
// numero uno quando il nodo passera' a batteria.
const char* app_reset_reason() {
  switch (s_resetReason) {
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

uint32_t app_boot_count() { return s_bootCount; }

// ---------------------------------------------------------------------------
// Watchdog
// ---------------------------------------------------------------------------
// app_reset_reason() qui sopra traduce WDT_TASK, WDT_INT e WDT, ma non c'era
// una sola chiamata a esp_task_wdt_add(): tre stringhe che non potevano
// comparire.
//
// SU UN NODO A BATTERIA UN BLOCCO NON E' UNA PERDITA DI DATI, E' LA CARICA.
// Un hub bloccato smette di registrare e prima o poi qualcuno se ne accorge;
// un nodo bloccato NON SI RIADDORMENTA:
//
//   dove si blocca                    corrente     una cella da 1500 mAh dura
//   finestra di veglia, WiFi acceso   ~70 mA       ~21 ore
//   ciclo di risveglio, solo ESP-NOW  ~30-70 mA    1-2 giorni
//   funzionamento normale             ~0,27 mA     mesi
//
// E la rete di sicurezza non aiuta: sta DENTRO il percorso del sonno
// (RISVEGLI_MUTI_MAX), quindi si esegue solo se il codice sta girando, che e'
// precisamente cio' che in questo caso non succede.
//
// DUE TIMEOUT, e il piu' corto non e' quello che avevo previsto. Il documento
// proponeva 10 s per il ciclo di risveglio, contando la veglia misurata di
// 0,68 s; ma il caso peggiore LEGITTIMO e' ~9 s (4 s di PAIRING_MS + ~2,6 s di
// ricerca del canale su tredici canali + misura e invio con i ritentativi), e
// dieci secondi ci passerebbero dentro. Venti danno il margine senza rinunciare
// a niente: contro un blocco vero, 20 s e 10 s si equivalgono.
static const uint32_t WDT_RISVEGLIO_MS = 20000;
static const uint32_t WDT_VEGLIA_MS    = 60000;

// Il watchdog e' davvero armato? Un watchdog configurato male e uno giusto
// sono INDISTINGUIBILI da fuori finche' non serve, e allora e' tardi. Su
// questo nodo il log di boot si legge solo con un adattatore attaccato ai
// pin, cioe' quasi mai: senza questo campo il "[wdt] armato" sulla seriale
// non lo vedrebbe nessuno.
static bool     s_wdtArmato    = false;
static uint32_t s_wdtTimeoutMs = 0;

bool     app_wdt_armato()    { return s_wdtArmato; }
uint32_t app_wdt_timeout_s() { return s_wdtTimeoutMs / 1000; }

// La maschera degli idle task NON si indovina: si legge da come il core e'
// configurato. Il timeout del TWDT e' uno solo per tutti gli iscritti, quindi
// allungarlo per il loop allunga anche la sorveglianza degli idle -- ma
// passare una maschera sbagliata li DISISCRIVEREBBE, togliendo una protezione
// che c'era, in silenzio.
//
// E le due schede su cui gira questo sketch sono configurate DIVERSAMENTE:
// sulla XIAO C3 nessun idle task e' iscritto, sull'ESP32 classico (dual core)
// c'e' quello di CPU0. Scritto a mano sarebbe stato giusto su una e sbagliato
// sull'altra -- e chi se ne accorge? Con le macro di sdkconfig la maschera
// segue il core qualunque chip ci sia sotto.
static uint32_t wdtIdleMask()
{
  uint32_t m = 0;
#ifdef CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0
  m |= (1 << 0);
#endif
#ifdef CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
  m |= (1 << 1);
#endif
  return m;
}

static void wdtArma(uint32_t timeout_ms)
{
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms     = timeout_ms;
  cfg.idle_core_mask = wdtIdleMask();
  cfg.trigger_panic  = true; // riavvia, cosi' reset_reason lo dice

  esp_err_t e = esp_task_wdt_init(&cfg);
  if (e == ESP_ERR_INVALID_STATE) e = esp_task_wdt_reconfigure(&cfg);
  if (e != ESP_OK) {
    Serial.printf("[wdt] non configurato (%d)\n", (int)e);
    return;
  }
  if (esp_task_wdt_add(NULL) != ESP_OK) {
    Serial.println(F("[wdt] il task loop non si e' iscritto"));
    return;
  }
  s_wdtArmato    = true;
  s_wdtTimeoutMs = timeout_ms;
  Serial.printf("[wdt] armato, timeout %lu s\n", (unsigned long)(timeout_ms / 1000));
}

// Da chiamare PRIMA di esp_deep_sleep_start(): quella non torna, e un watchdog
// ancora iscritto a un task che non esiste piu' sarebbe un riavvio a caso.
static void wdtDisarma()
{
  esp_task_wdt_delete(NULL);
}

bool     app_sleep_enabled() { return s_sleepOn; }

const char* app_node_name() { return nodeName(); }

// Rinominare un nodo GIA' associato non lo fa sparire dall'hub: l'identita'
// li' e' il MAC, e l'anagrafica viene aggiornata al primo messaggio col nome
// nuovo. Cambia pero' la cartella in cui l'hub scrive il CSV, quindi lo
// storico prosegue in un'altra cartella e quello vecchio resta dov'e'.
bool app_set_nome(const char* nome) {
  if (!nomeValido(nome)) return false;
  if (strcmp(nome, nodeName()) == 0) return true;   // niente da scrivere

  strncpy(s_nome, nome, sizeof(s_nome) - 1);
  s_nome[sizeof(s_nome) - 1] = '\0';

  Preferences p;
  if (p.begin("meteonode", false)) {
    p.putString("nome", s_nome);
    p.end();
  }
  Serial.printf("[nodo] ora mi chiamo \"%s\"\n", s_nome);
  return true;
}

uint8_t  app_canale_noto()   { return s_canaleNoto; }
uint32_t app_scan_ok_count() { return s_scanOk; }
uint32_t app_wake_count()    { return s_wakeTot; }
uint32_t app_wake_ok_count() { return s_wakeOk; }

// Interruttore del deep sleep. A differenza degli altri comandi questo NON si
// accoda: e' la via di fuga, e deve avere effetto prima che la finestra di
// veglia scada. Una putBool in NVS costa pochi millisecondi, non il quasi
// secondo di una scansione I2C, quindi non c'e' il rischio che la nota in
// web_ui.h descrive (richieste che si accavallano finche' una va in timeout).
void app_cmd_prova_canale() {
  s_rtcProvaCanale = true;
  Serial.println(F("[canale] prova armata: al prossimo sonno il canale sara' sbagliato"));
}

// Non si accoda, come l'interruttore del sonno: e' immediata e costa
// microsecondi (una manciata di esp_now_mod_peer), quindi non c'e' il rischio
// di richieste che si accavallano descritto in web_ui.h.
bool app_cmd_prova_riallineo() {
  return hub_prova_riallineo(1);   // 1: un canale plausibile ma sbagliato
}

// Stessa disciplina: l'autoriparazione della v22 scatta dopo un blackout, cioe'
// mai sotto osservazione. Immediata come la precedente (un esp_now_deinit).
bool app_cmd_prova_autoripara() {
  return hub_prova_rompi();
}

void app_cmd_toggle_sleep() {
  s_sleepOn = !s_sleepOn;
  Preferences p;
  if (p.begin("meteonode", false)) {
    p.putBool("sleep", s_sleepOn);
    p.end();
  }
  Serial.printf("[sleep] ora e' %s\n", s_sleepOn ? "acceso" : "spento");
}

uint32_t app_eta_ultima_lettura_s() {
  if (!s_hasReading) return 0;
  return (millis() - s_lastGoodMs) / 1000UL;
}

// ---------------------------------------------------------------------------
// Comandi: esecuzione e coda
// ---------------------------------------------------------------------------
// Le tre azioni vere. Da seriale si chiamano dritte, perche' non c'e' nessuno
// che aspetta una risposta.
static void doScan() {
  if (s_powered) {
    i2cScan();
  } else {
    Serial.println(F("  sensore spento: riaccendilo prima di scansionare"));
  }
}

static void doTogglePower() {
  if (s_powered) {
    s_powerCycles++;
    sensorPower(false);
    s_ahtOk = false;
    s_bmpOk = false;
    Serial.println(F("\n[alimentazione] sensore SPENTO."));
  } else {
    sensorsBegin();
  }
}

// Dalla pagina web invece si ACCODA soltanto: l'handler HTTP deve rispondere
// e liberare il server sincrono, non tenerlo fermo mezzo secondo (il perche'
// esteso e' in testa a web_ui.h). Non serve nessuna protezione fra task: chi
// scrive la bandiera e' l'handler HTTP, che gira anche lui dentro loop() via
// net_loop(). Qui il problema non e' la concorrenza, e' la latenza.
enum : uint8_t { CMD_NESSUNO = 0, CMD_SCAN, CMD_RIAVVIA, CMD_ALIMENTAZIONE };
static uint8_t s_pendingCmd = CMD_NESSUNO;

void app_cmd_scan()           { s_pendingCmd = CMD_SCAN; }
void app_cmd_restart_sensor() { s_pendingCmd = CMD_RIAVVIA; }
void app_cmd_toggle_power()   { s_pendingCmd = CMD_ALIMENTAZIONE; }

static void runPendingCmd() {
  const uint8_t c = s_pendingCmd;
  if (c == CMD_NESSUNO) return;
  s_pendingCmd = CMD_NESSUNO;
  switch (c) {
    case CMD_SCAN:          doScan(); break;
    case CMD_RIAVVIA:       sensorsRestart(F("richiesto dalla pagina web")); break;
    case CMD_ALIMENTAZIONE: doTogglePower(); break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// Comandi da seriale
// ---------------------------------------------------------------------------
static void printHelp() {
  Serial.println(F("\ncomandi:  s = scansione I2C   r = power-cycle + re-init"
                   "   p = accendi/spegni sensore   h = aiuto\n"));
}

static void handleSerial() {
  while (Serial.available()) {
    switch (Serial.read()) {
      case 's':
        doScan();
        break;
      case 'r':
        sensorsRestart(F("richiesto da seriale"));
        break;
      case 'p':
        doTogglePower();
        if (!s_powered) {
          Serial.println(F("                Le letture devono sparire; se continuano,"));
          Serial.println(F("                VCC non e' su D3/GPIO5."));
        }
        break;
      case 'h':
        printHelp();
        break;
      default:
        break;   // \r, \n e battiture a caso
    }
  }
}

// ---------------------------------------------------------------------------
// OTA: eco del progresso sulla Serial
// ---------------------------------------------------------------------------
static void onOtaProgress(int percent, const char* what) {
  s_otaLastMs = millis();   // vedi la guardia in loop(): non dormire adesso
  // Il watchdog si alimenta qui invece di sospenderlo: cosi' resta armato, e
  // un aggiornamento che si pianta davvero viene comunque ripreso.
  esp_task_wdt_reset();
  static int last = -1;
  if (percent == last) return;
  last = percent;
  if (percent < 0) Serial.printf("[OTA] %s: in corso...\n", what);
  else             Serial.printf("[OTA] %s: %d%%\n", what, percent);
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Deep sleep
// ---------------------------------------------------------------------------
// Il ciclo e': sveglia -> misura -> un pacchetto ESP-NOW -> dormi. Al risveglio
// NON si accende il WiFi: ESP-NOW non ha bisogno di essere associati a un
// access point, gli basta stare sul canale giusto - ed e' il canale che il
// nodo si e' salvato in RTC memory mentre era sveglio. Riaccendere il WiFi
// costerebbe qualche secondo di radio a piena potenza ad ogni risveglio, cioe'
// piu' corrente di tutto il resto del ciclo messo insieme.
//
// Il prezzo: mentre dorme il nodo NON risponde - niente pagina, niente OTA. Si
// riprende togliendo e rimettendo corrente, che apre la finestra di veglia di
// VEGLIA_MS in cui si puo' spegnere il sonno dalla pagina.
static void vaiADormire() {
  // Salvato ORA, perche' dopo esp_deep_sleep_start() non si torna qui.
  s_rtcMagic  = RTC_MAGIC;
  s_rtcReads  = s_reads;
  s_rtcErrors = s_readErrors;
  s_rtcSent   = s_rtcSent + hub_sent_ok();
  s_rtcFail   = s_rtcFail + hub_sent_fail();
  if (hub_channel() != 0) {
    s_rtcChannel = hub_channel();
    // In NVS solo quando cambia davvero: il canale di casa cambia qualche
    // volta all'anno, e una scrittura per risveglio sarebbe un'erase ogni
    // cinque minuti per niente.
    if (s_rtcChannel != s_canaleNoto) canaleSalva(s_rtcChannel);
  }

  // Prova richiesta dalla pagina: si va a dormire con un canale sbagliato, per
  // vedere se al risveglio il nodo sa ritrovarsi. Dopo il salvataggio di
  // quello buono, cosi' il canale vero resta comunque in NVS e la prova non
  // puo' perderlo.
  if (s_rtcProvaCanale) {
    s_rtcProvaCanale = false;
    const uint8_t sbagliato = (s_rtcChannel == 11) ? 6 : 11;
    Serial.printf("[canale] PROVA: dormo sul canale %u invece di %u\n",
                  sbagliato, s_rtcChannel);
    s_rtcChannel = sbagliato;
  }
  if (rtctime_isSynced()) s_rtcTimeOk  = true;

  s_rtcSeq = hub_seq_get();   // la sequenza deve proseguire dopo il sonno

  uint8_t mac[6];
  if (hub_hub_mac_bytes(mac)) {   // da qui in poi i risvegli saltano il pairing
    memcpy(s_rtcHubMac, mac, 6);
    s_rtcHubMacOk = true;
  }

  const uint32_t secondi = s_intervalloS;
  Serial.printf("[sleep] dormo %lu s (risvegli: %lu, consegnati: %lu, canale %u)\n",
                (unsigned long)secondi, (unsigned long)s_wakeTot,
                (unsigned long)s_wakeOk, (unsigned)s_rtcChannel);
  Serial.flush();   // con la CDC il log si butta se nessuno legge: qui si aspetta

  sensorPower(false, false);   // giu' il VDD del sensore prima di spegnere tutto

  // Poi anche SDA e SCL a zero, e solo DOPO il VCC: con il modulo ancora
  // acceso, un pin basso tirerebbe corrente dai suoi pull-up. Lasciati come
  // ingressi (fino a v20) il loro stato nel sonno non lo garantiva nessuno --
  // il GPIO6 non e' un pin RTC -- e un pull-up interno che si riattiva spinge
  // corrente nei pull-up della basetta e da li' nel VCC del modulo, che e' a
  // 0 V. Con tutti e tre i fili bassi non c'e' differenza di potenziale da
  // nessuna parte, qualunque cosa ci sia sulla basetta.
  pinMode(PIN_SDA, OUTPUT);
  digitalWrite(PIN_SDA, LOW);
  pinMode(PIN_SCL, OUTPUT);
  digitalWrite(PIN_SCL, LOW);

  // ...e ora inchiodalo li'. Entrando nel deep sleep un GPIO perde il suo
  // stato di uscita e torna flottante: il modulo del sensore resta "mezzo
  // acceso" attraverso i diodi di protezione dei suoi piedini, ed e' la
  // stessa alimentazione parassita che sensorPower(false) evita gia' per SDA
  // e SCL. Senza questo si perde buona parte del risparmio del sonno.
  //
  // Il guasto NON si vede nei dati: le misure restano giuste, i pacchetti
  // arrivano tutti, il nodo sembra perfetto. Si vede solo con un amperometro
  // in serie, o come autonomia piu' corta del previsto - ed e' per questo che
  // e' rimasto invisibile per una notte intera di funzionamento senza un
  // pacchetto perso (20,4 h, 1212 DATA, zero buchi: 2026-08-24).
  //
  // Il pin e' stato scelto RTC-capable apposta (GPIO5 sulla XIAO C3, GPIO26
  // sull'ESP32 classico): l'hold di un RTC GPIO lo tiene il dominio RTC, che
  // nel deep sleep resta alimentato. gpio_deep_sleep_hold_en() e' la
  // controparte per i pin digitali normali, e da v21 serve davvero: SDA e'
  // il GPIO6, che RTC non e'. Il rilascio di tutti e tre sta in
  // sensorPower(true).
  gpio_hold_en((gpio_num_t)PIN_SENSOR_PWR);
  gpio_hold_en((gpio_num_t)PIN_SDA);
  gpio_hold_en((gpio_num_t)PIN_SCL);
  gpio_deep_sleep_hold_en();

  // La radio va SMONTATA esplicitamente, non lasciata accesa a
  // esp_deep_sleep_start(), e in tre passi: deinit di ESP-NOW, stop del WiFi,
  // deinit del WiFi. Fermarlo e basta non era abbastanza.
  //
  // Il sintomo, osservato due volte di fila il 2026-08-23: il nodo faceva
  // esattamente UN risveglio - misura giusta, DATA consegnato all'hub - e poi
  // non si svegliava mai piu'. Non un problema di radio ne' di pairing: il
  // DATA arrivava. Semplicemente il secondo timer non ripartiva.
  //
  // Come si riconosce che il nodo NON esegue piu' codice, invece di eseguirlo
  // male: c'e' un'uscita di sicurezza che dopo cinque risvegli senza consegna
  // lo riporta sveglio e raggiungibile. Non e' mai scattata. Un nodo che non
  // torna nemmeno quando e' programmato per tornare non sta sbagliando
  // qualcosa - non sta girando.
  //
  // Differenza fra il primo sonno e i successivi: il primo parte da loop(),
  // con lo stack WiFi portato su da net_begin() e una connessione vera; i
  // successivi partono dal percorso di risveglio, dove il WiFi e' stato
  // acceso solo da ESP_NOW.begin(). Fermarlo prima di dormire mette i due
  // casi nello stesso stato, che e' comunque la sequenza corretta: la
  // documentazione ESP-IDF chiede esp_wifi_stop() prima del deep sleep.
  // Questa e' la sequenza di uno sketch di prova gia' validato su hardware
  // (Documents/Arduino/SistemaTemperaturaTrasmittenteRicevente/
  // TrasmettitoreDirect), che dorme e si risveglia in modo affidabile da mesi.
  // Vale piu' di qualunque ragionamento: lo stesso chip, lo stesso ESP-NOW,
  // lo stesso deep sleep a timer, e funziona.
  esp_now_deinit();
  esp_wifi_stop();
  esp_wifi_deinit();
  delay(100);

  // Il watchdog si disarma per ULTIMO, appena prima di dormire: fino a qui la
  // sequenza di spegnimento e' ancora codice che puo' piantarsi, ed e' meglio
  // che sia sorvegliata. esp_deep_sleep_start() non torna, quindi da questo
  // punto in poi non c'e' piu' nessun task da sorvegliare.
  wdtDisarma();

  // Il pin del partitore si ISOLA prima di dormire. Non e' flottante -- il
  // partitore lo tiene a meta' cella -- ed e' proprio quello il problema: ~2,0 V
  // su un rail da 3,3 cadono nella zona proibita di un ingresso digitale (VIL
  // ~0,8, VIH ~2,5). Se il buffer d'ingresso restasse acceso nel sonno, i due
  // transistor condurrebbero insieme e brucerebbero decine di uA -- su un nodo
  // che in deep sleep ne consuma ~45, sarebbe un raddoppio travestito da
  // "la cella dura meno del previsto".
  //
  // Sul C3 GPIO3 e' un pin RTC e in teoria il buffer e' gia' spento; questa
  // riga c'e' perche' quel "in teoria" NON E' MISURABILE con gli strumenti che
  // ci sono: il contributo del pin varrebbe ~0,7 mAh al giorno contro i ~16 dei
  // risvegli, cioe' 0,2 mV al giorno su una lettura che ha 10 mV di
  // risoluzione. Quando il rimedio costa una riga e la diagnosi non e' alla
  // portata, si mette la riga.
  //
  // Non serve disfarla al risveglio: il deep sleep finisce con un reset vero, e
  // analogSetPinAttenuation()/analogReadMilliVolts() riconfigurano comunque il
  // pin prima di leggerlo.
#if BATTERY_ADC_ENABLED
  // Si spegne il BUFFER del pin (GPIO_MODE_DISABLE) e si inchioda con l'hold,
  // che e' lo stesso meccanismo gia' usato per il VDD del sensore qui sotto --
  // `rtc_gpio_isolate()` sul C3 non esiste, e' dei chip con RTC IO completo.
  // Il rilascio sta in cicloRisveglio(), accanto a quello del sensore: senza,
  // il pin resta inchiodato e l'ADC leggerebbe un valore fermo, cioe' una
  // batteria che non si scarica mai.
  gpio_set_direction((gpio_num_t)PIN_BATTERY, GPIO_MODE_DISABLE);
  gpio_hold_en((gpio_num_t)PIN_BATTERY);
#endif

  esp_sleep_enable_timer_wakeup((uint64_t)secondi * 1000000ULL);
  esp_deep_sleep_start();
}

// Percorso corto del risveglio: solo cio' che serve a produrre un dato e
// consegnarlo. Non ritorna mai - finisce dentro vaiADormire().
// Salva canale e contatore delle ricerche riuscite. Chiamata solo quando il
// canale cambia davvero o quando la ricerca ha funzionato: sono eventi rari,
// non c'e' motivo di consumare cicli di erase ad ogni risveglio.
static void canaleSalva(uint8_t canale) {
  Preferences p;
  if (!p.begin("meteonode", false)) return;
  p.putULong("canale", canale);
  p.putULong("ch_scan", s_scanOk);
  p.end();
  s_canaleNoto = canale;
}

static void cicloRisveglio() {
  s_reads      = s_rtcReads;      // i contatori proseguono da prima del sonno
  s_readErrors = s_rtcErrors;

  settingsLoad();                 // carica anche s_wakeTot / s_wakeOk da NVS
  s_wakeTot++;

  rtctime_begin(TZ_POSIX);
  // NON riseminare da build-time se l'ora era gia' buona: l'RTC ha continuato
  // a contare durante il sonno, e riseminare qui butterebbe via l'ora vera per
  // rimetterci quella di compilazione.
  if (!s_rtcTimeOk) rtctime_seedFromBuild();

  sensorsBegin();

  // Prima strada: riprendere con l'hub che gia' conosciamo, senza HELLO ne'
  // attesa del WELCOME. Si passa dritti al DATA.
  bool pronto = false;
  if (s_rtcHubMacOk) {
    pronto = hub_resume(nodeName(), s_rtcChannel, s_rtcHubMac);
  }

  // Seconda strada: il pairing classico. Serve la primissima volta, e ogni
  // volta che la ripresa non va (hub sostituito, canale cambiato). L'hub
  // risponde col WELCOME anche a finestra di pairing CHIUSA, perche'
  // LinkPeer::onReceive() gestisce apposta il peer noto che ha perso il
  // proprio stato - senza quello, un nodo che dorme non rientrerebbe mai.
  if (!pronto) {
    hub_begin_ex(nodeName(), s_rtcChannel);
    const uint32_t t0 = millis();
    while (!hub_paired() && millis() - t0 < PAIRING_MS) {
      esp_task_wdt_reset();   // 4 s stanno dentro i 20 del timeout, ma questa
      hub_loop();             // e' l'unica attesa lunga del ciclo: meglio
      delay(10);              // esplicita che implicita
    }
  }

  // La sequenza riprende da dove era rimasta prima di dormire: se ripartisse
  // da zero l'hub scarterebbe questo DATA come doppione del precedente.
  hub_seq_set(s_rtcSeq);

  readAndPrint();   // legge, aggiorna lo stato e trasmette il DATA

  // Ha consegnato davvero? E' l'unica domanda che conta, e la risposta va
  // messa da parte: alla prossima veglia sara' l'unico modo di sapere cosa
  // e' successo stanotte.
  bool consegnato = (hub_sent_ok() > 0);

  // Non consegnato non vuol dire per forza "hub giu'": molto piu' spesso
  // l'access point ha cambiato canale e questo nodo, che dormiva, e' rimasto
  // sull'altro. Prima di rassegnarsi alla rete di sicurezza - cinque risvegli
  // muti, poi riavvio e cinque minuti di WiFi, ~7 mAh e 25 minuti di dati
  // persi - si prova a cercarlo altrove: costa ~1 s di radio e recupera
  // dentro questo stesso risveglio, senza perdere il campione.
  if (!consegnato) {
    const uint8_t trovato = hub_scan_channels();
    if (trovato != 0) {
      consegnato   = true;
      s_rtcChannel = trovato;        // il prossimo risveglio parte da qui
      s_scanOk++;
      canaleSalva(trovato);          // e sopravvive anche a un power-cycle
    }
  }

  const bool primoKO    = (!consegnato && s_rtcFailRun == 0);
  if (consegnato) {
    s_wakeOk++;
    s_rtcFailRun = 0;
  } else {
    s_rtcFailRun++;
    Serial.printf("[sleep] risveglio muto (%lu di fila)\n", (unsigned long)s_rtcFailRun);
  }

  // Scrittura parsimoniosa, ma il PRIMO fallimento di una serie si salva
  // sempre: e' l'unico che dice che qualcosa ha smesso di funzionare, e
  // aspettare il decimo risveglio per registrarlo vorrebbe dire perderlo se
  // nel frattempo qualcuno stacca la corrente.
  if (primoKO || (s_wakeTot % NVS_OGNI) == 0) {
    Preferences p;
    if (p.begin("meteonode", false)) {
      p.putULong("w_tot", s_wakeTot);
      p.putULong("w_ok",  s_wakeOk);
      p.end();
    }
  }

  // Troppi risvegli muti di fila: continuare a dormire vorrebbe dire restare
  // irraggiungibili proprio mentre qualcosa non va. Meglio smettere,
  // riaccendere tutto e farsi trovare - azzerando il magic, cosi' il boot che
  // segue prende la strada normale con WiFi, pagina e OTA.
  if (s_rtcFailRun >= RISVEGLI_MUTI_MAX) {
    Serial.println(F("[sleep] troppi risvegli senza consegna: torno sveglio."));
    Preferences p;                 // i contatori devono sopravvivere al restart
    if (p.begin("meteonode", false)) {
      p.putULong("w_tot", s_wakeTot);
      p.putULong("w_ok",  s_wakeOk);
      p.end();
    }
    s_rtcFailRun = 0;
    s_rtcMagic   = 0;
    delay(50);
    ESP.restart();
  }

  // Dopo i contatori di questo risveglio, cosi' l'azzeramento li prende tutti.
  azzeraSeChiesto();

  // L'hub ha spento il deep sleep (v24, "svegliati"): invece di riaddormentarsi
  // si riparte dalla strada normale, con WiFi, pagina e OTA. Il magic azzerato
  // e' cio' che fa prendere al boot quella strada.
  if (!s_sleepOn) {
    Serial.println(F("[config] l'hub mi vuole sveglio: riparto con il WiFi"));
    s_rtcMagic = 0;
    delay(50);
    ESP.restart();
  }

  vaiADormire();
}

void setup() {
  Serial.begin(115200);

  // Su questa board Serial e' la USB CDC nativa del C3, non una UART. Se un
  // monitor si collega e poi se ne va - o se il cavo non c'e' proprio, che e'
  // la condizione NORMALE di un nodo a batteria - le Serial.print() restano
  // bloccate ad aspettare che l'host svuoti il buffer, fino a un timeout
  // interno. E finche' bloccano, loop() non gira: niente web server, niente
  // OTA, niente letture. Con timeout a zero le scritture si buttano via
  // invece di aspettare, e il nodo continua a vivere anche senza nessuno che
  // legga la Serial.
  //
  // Trovato in prova il 2026-08-22, e vale la pena raccontarlo perche' il
  // sintomo non somiglia alla causa: da rete la pagina moriva subito dopo
  // ogni comando che stampa molte righe insieme (riaccensione, scansione),
  // mentre da monitor seriale collegato le stesse identiche operazioni
  // erano istantanee e pulite. Sembrava un problema di web server; era la
  // Serial che, senza un lettore, si portava dietro tutto il resto.
  // Solo sulle board con USB nativa: li' Serial e' la CDC del chip e senza un
  // host che svuoti il buffer le print() bloccano. Sull'ESP32 "classico" la
  // Serial e' una UART vera, che quel metodo non ce l'ha proprio - senza
  // questa guardia lo sketch non compilerebbe nemmeno per la DOIT.
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);
#endif

  // Prima di ogni altra cosa: la causa del boot decide quale strada prendere.
  // Al risveglio non si paga nemmeno l'attesa del monitor qui sotto - tre
  // secondi sono piu' di quanto duri tutto il ciclo di un risveglio.
  bootDiagBegin();
  aggn_begin(FW_VERSION);   // v29: tornato indietro? da verificare? (anche al risveglio)
  // Le credenziali (v27) prima di scegliere la strada: anche il risveglio ne
  // ha bisogno, per l'impronta nella richiesta di configurazione.
  wcfg_begin();
  if (s_resetReason == ESP_RST_DEEPSLEEP && s_rtcMagic == RTC_MAGIC) {
    // Il ciclo di risveglio dura 0,68 s misurati, e nel caso peggiore ~9 s
    // (4 s di pairing + 2,6 s di ricerca del canale + misura e invio).
    // Vent secondi sono il doppio abbondante di quel peggio.
    wdtArma(WDT_RISVEGLIO_MS);
    cicloRisveglio();   // non ritorna: finisce in deep sleep
  }

  // Percorso normale: 5 minuti di veglia con WiFi e OTA. Timeout lungo come
  // sull'hub, per la stessa ragione -- un aggiornamento in corso non deve
  // diventare un riavvio a meta'.
  wdtArma(WDT_VEGLIA_MS);

  const uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) delay(10);   // CDC: aspetta il monitor

  Serial.println(F("\n\n============================================"));
  Serial.println(F("MeteoNode_C3 - bring-up sensore AHT20+BMP280"));
  Serial.println(F("============================================"));
  Serial.printf("firmware: %s\n", FW_VERSION);

  Serial.printf("boot n. %lu, causa dell'ultimo riavvio: %s\n",
                (unsigned long)s_bootCount, app_reset_reason());
  Serial.printf("pin: VCC=D3/GPIO%u (commutato)  SDA=D4/GPIO%u  SCL=D2/GPIO%u\n",
                PIN_SENSOR_PWR, PIN_SDA, PIN_SCL);

  settingsLoad();
  Serial.printf("config: misura ogni %lu s, altitudine %.0f m\n",
                (unsigned long)s_intervalloS, s_altitudineM);

  // Orario PRIMA della rete, nell'ordine obbligato che vale in tutto il repo:
  // rtctime_begin() -> seedFromBuild() -> (WiFi) -> onWifiConnected(). Senza
  // il seme da build-time l'orologio ripartirebbe dal 1970, e lo storico si
  // ritroverebbe tutti i campioni in un unico slot preistorico.
  rtctime_begin(TZ_POSIX);
  rtctime_seedFromBuild();

  // Il sensore PRIMA della rete: se il WiFi non c'e', net_begin() ci mette
  // 15 s a rinunciare, e in quei 15 s vogliamo gia' sapere se il modulo
  // risponde. Sono anche due guasti indipendenti, e conviene poterli leggere
  // separati invece che come un unico "non funziona".
  sensorsBegin();

  net_setOtaProgressCb(onOtaProgress);
  net_begin();
  web_ui_begin();

  if (net_isConnected()) {
    rtctime_onWifiConnected();
    Serial.printf("pagina di stato: http://%s/\n", net_ip().c_str());
  } else {
    Serial.println(F("WiFi non connesso: ritento in background, il sensore intanto lavora."));
  }

  // ESP-NOW dopo net_begin(): il canale dipende dall'essere connessi o meno
  // all'AP (vedi hub_link.h). Non blocca e non e' fatale se fallisce.
  // Con l'AP connesso il canale lo detta lui (0 = "quello corrente"); senza
  // AP, invece del canale fisso della libreria si riparte dall'ultimo su cui
  // l'hub ha davvero risposto. E' molto piu' probabile di un default, e se
  // sbaglia c'e' comunque la ricerca al primo invio fallito.
  hub_begin_ex(nodeName(), (WiFi.status() == WL_CONNECTED) ? 0 : s_canaleNoto);

  printHelp();
}

void loop() {
  esp_task_wdt_reset();   // il giro e' vivo
  net_loop();          // ArduinoOTA + richieste web: a OGNI giro, o l'OTA muore
  runPendingCmd();     // dopo net_loop(): la risposta HTTP e' gia' partita
  aggn_loop();         // v29: aggiornamento chiesto dall'hub (se c'e', blocca e riavvia)
  handleSerial();
  hub_loop();          // ESP-NOW: HELLO finche' non associato all'hub

  // NTP a OGNI riconnessione, non solo alla prima: un nodo che riprende la
  // rete dopo ore altrimenti resterebbe con l'orologio alla deriva, e con lui
  // tutto l'asse dei tempi dello storico. Il net_ota di EnvNode_C3 non espone
  // un flag di riconnessione (quello di Timelapse_XIAO si'), quindi il
  // fronte lo rileviamo qui.
  static bool eraConnesso = false;
  const bool oraConnesso = net_isConnected();
  if (oraConnesso && !eraConnesso) rtctime_onWifiConnected();
  eraConnesso = oraConnesso;

  // La prima lettura si fa SUBITO, senza aspettare un intervallo intero:
  // altrimenti con l'intervallo a un'ora il nodo resterebbe senza dati per
  // un'ora dopo ogni riavvio, e chi apre la pagina lo crederebbe rotto.
  static bool primaLettura = true;
  if (primaLettura || millis() - s_lastReadMs >= s_intervalloS * 1000UL) {
    primaLettura = false;
    s_lastReadMs = millis();
    if (s_powered && (s_ahtOk || s_bmpOk)) {
      readAndPrint();
      azzeraSeChiesto();   // v26: a giro finito, mai a meta'
    } else if (s_powered && s_reads == 0) {
      // Nessuno dei due ha risposto all'init: riprova ogni tanto invece di
      // restare muto, cosi' si puo' ritoccare una saldatura a scheda accesa e
      // vedere il momento in cui il contatto tiene.
      sensorsRestart(F("nessun chip al boot, riprovo"));
    }
  }

  // Finestra di veglia finita: da qui in poi il nodo vive a risvegli.
  //
  // Mai mentre un OTA sta scrivendo la partizione: addormentarsi li' in mezzo
  // lascerebbe l'aggiornamento a meta' e il firmware vecchio al suo posto -
  // con il nodo che torna a dormire, cioe' fuori portata per altri cinque
  // minuti. Trenta secondi dall'ultimo segno di vita bastano: onOtaProgress()
  // viene chiamata di continuo durante l'upload.
  if (s_sleepOn && millis() >= VEGLIA_MS &&
      (s_otaLastMs == 0 || millis() - s_otaLastMs > 30000)) {
    Serial.println(F("[sleep] finestra di veglia finita, passo ai risvegli."));
    vaiADormire();
  }
}

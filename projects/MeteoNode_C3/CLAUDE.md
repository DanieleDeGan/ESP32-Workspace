# MeteoNode_C3 — nodo meteo a batteria (progetto reale)

Guida di progetto: si carica quando si lavora sui file di questa cartella. Per
l'architettura del workspace, i comandi di build e le regole valide su tutte le
schede vedi `CLAUDE.md` alla radice; per le trappole hardware gia' pagate (USB
CDC, deep sleep, OTA, scritture su SD, default NVS) `docs/Trappole-Hardware.md`.

## I file di questa cartella

| File | Ruolo |
|---|---|
| `MeteoNode_C3.ino` | misura, previsione, ciclo di sonno e risveglio — qui va la logica applicativa |
| `forecast.h` | trend barometrico a 3 ore con isteresi, header-only e puro |
| `hub_link.h/.cpp` | nodo ESP-NOW sopra `EspNowLink`: canale, ripresa dell'hub dopo il sonno, invio delle misure |
| `rtc_time.h/.cpp` | copia di quello di `EnvNode_C3`: stima da build-time, poi NTP |
| `net_ota.h/.cpp` | WiFi + ArduinoOTA + `/update`, con watchdog di riconnessione — di norma non si tocca |
| `web_ui.h/.cpp` | pagina di stato con grafici SVG, comandi e interruttore del deep sleep |
| `aggiorna_nodo.h/.cpp` | **l'aggiornamento dall'hub** (`v29`): download in LAN, verifica di firma e SHA-256, conferma al primo DATA |
| `aggiorna_chiave.h` | la chiave pubblica del manifest: **copia identica** di quella dell'hub |


Nodo della stazione meteo: **AHT20 + BMP280** su I2C, pagina web con tre grafici
SVG disegnati a mano, previsione dal trend barometrico a 3 ore (`forecast.h`),
OTA, e da `v9` **deep sleep** fra una misura e l'altra. Lo stesso sketch gira su
**XIAO ESP32-C3** e su un **ESP32 "classico"** (DOIT DevKit v1): pin, nome del
nodo e guardia della `Serial` si scelgono a compile-time dal tipo di chip.

**Vincoli e scelte da conoscere**:
- **Pin (XIAO C3)**: SCL su **D2/GPIO4** (non il D5 di default), VCC del sensore
  **commutato** su D3/GPIO5, SDA su D4/GPIO6; D1/GPIO3 lasciato libero per il
  partitore della batteria, **non ancora cablato**. Il BMP280 risponde a
  **0x77**, non a 0x76.
- **Il partitore, quando arriva** (componenti ordinati, consegna **10/09/2026**).
  Schema: **2×1 MΩ** fra `BAT+` e GND, presa centrale su **D1/GPIO3**, più
  **100 nF ceramico X7R** fra la presa e massa, vicino al pin.
  - **Il condensatore non è opzionale**: con 500 kΩ di impedenza equivalente
    l'ADC non riesce a caricare il proprio condensatore di campionamento, e le
    letture ballano di decine di mV. E deve essere **ceramico**: un
    elettrolitico o un tantalio hanno una corrente di perdita dell'ordine dei
    microampere, cioè *la stessa* dei 2,1 µA che scorrono nel partitore — si
    sommerebbe in parallelo a R2 e falserebbe la misura in modo permanente e
    credibile. Niente Y5V/Z5U: perdono l'80% della capacità agli estremi di
    temperatura, e questo nodo sta fuori.
  - **Il pin**: sulla XIAO C3 `D1/GPIO3` è ADC1, leggibile con il WiFi acceso.
    **Non** `D3/GPIO5`, che è ADC2 e con il WiFi non si legge. Sull'ESP32
    classico è il GPIO35 (solo ingresso, perfetto per un partitore).
  - **Il positivo si prende da `BAT+`**, mai dal pad 5V: quello è alimentato
    solo dall'USB e a batteria è morto.
  - **Misurare i due resistori e correggere `BATTERY_PARTITORE`** (`2.0f` di
    default): al 5% di tolleranza l'errore arriva a ±200 mV, cioè la differenza
    fra «carica a metà» e «quasi scarica».
  - Da `v19` il ramo acceso fa tre cose in più: dichiara l'attenuazione
    (`ADC_11db`, fondo scala ~2,5 V — con quella sbagliata la lettura satura e
    si legge una cella carica mentre si scarica), **butta la prima lettura**
    (il multiplexer ha appena cambiato canale e il condensatore porta ancora la
    carica di prima) e media otto campioni. **Compila anche con la macro a 1**,
    su C3 e su ESP32 classico: provato, così il giorno del cablaggio non si
    scopre un refuso.

- **La lettura della batteria è scritta ma spenta** (`BATTERY_ADC_ENABLED 0`):
  il partitore previsto è 2×1 MΩ fra + cella e GND con la presa centrale su
  D1/GPIO3 (sull'ESP32 classico è il **GPIO35**, perché lì il 3 è la RX di
  UART0), più 100 nF verso massa. Finché quel partitore non c'è, `readBatteryV()`
  torna NAN: **leggere un pin flottante darebbe una tensione inventata**, molto
  peggio di un "non disponibile" onesto. Il giorno che si cabla, si mette quella
  macro a 1 e basta — e da lì `battery_mv` smette di arrivare a zero, che oggi è
  il motivo per cui il nodo muto si riconosce solo dal silenzio.
- **Il VCC del sensore passa da un GPIO** apposta: permette un power-cycle vero
  del modulo quando smette di rispondere (`sensorPower()`), ed è la stessa
  sequenza che serve al deep sleep — si spegne il sensore prima di dormire.
  - **Spegnere il VCC non basta: anche SDA e SCL vanno a 0 V.** Fino alla
    `v20` le linee I²C restavano alte nel sonno e il modulo si alimentava da
    lì, attraverso i suoi pull-up: **1,00–1,07 mA misurati** nel sonno contro i
    44 µA attesi, e una cella durava ~2 mesi invece di ~6. Dalla `v21`
    (2026-11-07) SDA e SCL sono **bassi e in hold** come il VCC, e il sonno
    misura **0,12 mA**. GPIO6 non è un pin RTC, quindi qui
    `gpio_deep_sleep_hold_en()` è obbligatorio, e al risveglio
    `sensorPower(true)` rilascia gli hold prima di `Wire.begin`. Il sintomo non
    si vede nei dati: il modulo così alimentato scalda troppo poco per
    spostare la temperatura, e si legge solo dalla batteria che dura poco.
    Misura e montaggio in `docs/Stazione-Meteo.md`, voce del 2026-11-07.
- **Niente microSD**: lo storico 24 h (720 slot da 2 min, ~4,3 kB) vive in RAM e
  si azzera ad ogni riavvio. I grafici storici veri stanno sull'hub, che riceve
  i DATA e li scrive su card — oggi è `projects/MeteoHub_S3/` (fino al
  2026-08-27 era `EnvNode_C3`, da cui l'hub ha ereditato i moduli).
- **Il trend del nodo legge una griglia che puo' essere sistematicamente
  disallineata**, e per una settimana lo e' stata: lo storico ha slot da
  **120 s**, il trend cerca quello a **tre ore**, e con l'intervallo a 300 s si
  riempiono solo le fasi {0, 2} modulo 5. `aggiornaTrend()` gira **mentre si
  misura**, dove `back = 0` e' l'ultimo slot gia' chiuso: lo slot cercato sta
  quindi **91** posizioni indietro, `91 % 5 = 1`, e le fasi cercate {4, 1} sono
  **disgiunte** da quelle piene. Risultato: `delta_3h` non compariva **mai** —
  199 misure su 199 — mentre la pagina diceva "servono tre ore di storico" con
  lo storico pieno. Corretto in `v18` (2026-09-04) con `histVicino()`, che
  accetta il pieno piu' vicino entro **+/- 3 slot** ed espone la finestra
  davvero usata in `delta_3h_finestra_s`.
  - **Il difetto era invisibile per tre motivi che vale la pena riconoscere**:
    il trend autorevole si calcola **sull'hub** (che ha slot da 10 min, tutti
    pieni, e infatti funziona); il messaggio d'errore era **plausibile**, cioe'
    identico a quello di un nodo appena acceso; ed e' nato il 26/08 quando
    l'intervallo e' passato da 60 a 300 s **da solo**, per la trappola del
    default NVS (`docs/Trappole-Hardware.md`) — a 60 s ogni slot era pieno e funzionava. **Una
    modifica non voluta di un parametro ne ha rotto un altro, altrove.**
  - **La regola generale**: una griglia a passo fisso letta a offset fisso non
    sbaglia ogni tanto, **non funziona mai**. Il campanello e' il rapporto non
    intero fra passo della griglia e cadenza di chi la riempie (300/120 = 2,5).
    Dove le due cose sono **configurabili separatamente**, la coincidenza va
    verificata, non data per buona.
- **La pressione si trasmette GREZZA**, non riportata al livello del mare: la
  correzione dipende dall'altitudine, che su questo nodo è ancora un default mai
  calibrato. Trasmettendo il valore corretto si scriverebbe un errore
  sistematico dentro lo storico dell'hub, per sempre; trasmettendo la misura,
  l'hub può applicare la quota giusta il giorno che la si conosce. Il trend —
  cioè la previsione — non cambia in nessuno dei due casi: è un offset costante.
- **Si trasmette anche una lettura fallita**, con NAN sui canali mancanti: "sono
  vivo ma il sensore non risponde" è un'informazione, il silenzio no — da fuori
  sarebbe indistinguibile da un nodo morto, che è proprio ciò che l'hub sta
  cercando di riconoscere.
- **Diagnostica del riavvio** (da `v5`): `reset_reason` (`SW` = OTA o watchdog
  WiFi, `PANIC`, `BROWNOUT`…), `boot_count` in NVS, e i contatori delle cadute
  WiFi. Serve perché tutti gli altri contatori vivono in RAM e ripartono da
  zero: da fuori un nodo appena riavviato e uno che legge male si somigliano
  molto. Nata dopo tre riavvii inspiegati in quattro ore, ricostruiti solo dai
  salti di `seq` nel log dell'hub.
- **Deep sleep** (da `v9`), spento di default e acceso dalla pagina: il nodo si
  sveglia a timer, misura, manda un DATA e ridorme **senza mai accendere il
  WiFi** — a ESP-NOW basta il canale, non l'associazione all'AP. Canale e MAC
  dell'hub stanno in RTC memory, così il risveglio non deve riaccendere la rete
  per sapere dove parlare. Le quattro trappole del sonno stanno in
  [`docs/Trappole-Hardware.md`](../../docs/Trappole-Hardware.md): leggerle
  **prima** di metterci le mani, a partire dal `seq`.
  - **Finestra di veglia di 5 minuti ad ogni accensione vera**, con WiFi e OTA:
    è la via di rientro, perché un nodo che dorme non risponde. Togliere e
    rimettere corrente deve bastare a riprenderlo.
  - **Uscita di sicurezza dopo cinque risvegli senza consegna**: riaccende tutto
    e torna raggiungibile da solo. Vale anche come strumento di diagnosi — se
    non scatta mai, il nodo non sta eseguendo codice, e si smette di cercare il
    guasto nella radio.
  - La durata del sonno **è l'intervallo di misura** già configurabile dalla
    pagina: un parametro solo, già persistito, invece di due che possono andare
    fuori sincrono.

## Aggiungere un nodo nuovo alla rete

Copia la cartella, rinomina il `.ino`, `secrets.h` con un `OTA_HOSTNAME`
diverso, carica via USB, **apri la finestra di associazione sull'hub** (pagina
`/nodi` o dashboard: l'hub accetta un MAC sconosciuto solo mentre è aperta, e
si apre da sola solo al suo avvio), accendi. Il resto è automatico: canale,
CSV, cadenza appresa, trend, rilevamento del nodo muto, persistenza in NVS.

**Il nome non va più inventato a mano** (da `v11`, 2026-08-24): se
`NODE_NAME_FISSO` è vuoto — ed è vuoto sulla XIAO C3, la board che si replica —
il nodo si chiama `Meteo-XXXXXX`, dalle ultime tre coppie del MAC letto
dall'eFuse con `esp_read_mac()` (non da `WiFi.macAddress()`: al risveglio dal
deep sleep il WiFi non è acceso). Dalla pagina si può dare un nome parlante,
che finisce in NVS e vince sul derivato.

**Perché conta più di un'etichetta**: sull'hub il nome è la **cartella** in cui
finisce il CSV di quel nodo (`sd_node_dir_name`), quindi due schede omonime
scrivono nello stesso file, mescolando letture di posti diversi. Restano
separabili solo dalla colonna `mac`, ma grafici, trend e download le vedono
mischiate. Il default dal MAC rende quella collisione impossibile per
dimenticanza.

**Limiti da conoscere**: massimo **8 nodi** (`REMOTE_MAX_NODES`), e il CSV
dell'hub ha colonne fisse `temp_c,hum_pct,press_hpa` — il contratto dei tre
float è quello del nodo meteo, un sensore di altro tipo richiede lavoro
sull'hub. E **rinominare un nodo già associato** non lo fa sparire (per l'hub
l'identità è il MAC, e l'anagrafica si aggiorna al primo messaggio), ma da lì
in poi il suo storico prosegue in una cartella nuova.

## La ricerca del canale (da `v12`, 2026-08-27)

L'access point cambia canale da solo, per scansare le reti dei vicini. Chi e'
connesso lo segue riassociandosi; **un nodo che dorme no**: si porta il canale
in RTC memory e diventa muto senza accorgersene, perche' l'unico sintomo e'
l'ACK che non arriva. Prima l'unica reazione era la piu' cara: cinque risvegli
muti, poi riavvio e cinque minuti di WiFi acceso.

Ora, se il DATA non viene consegnato, `hub_scan_channels()` prova gli altri
canali — **1, 6, 11 per primi**, poi gli altri dieci — con **un solo tentativo
per canale** e 200 ms di timeout, rimandando lo STESSO messaggio
(`Link_Node_ResendLast`, vedi
[`libraries/EspNowLink/CLAUDE.md`](../../libraries/EspNowLink/CLAUDE.md): il `seq` non deve avanzare). Al primo che
risponde salva il canale in RTC memory **e in NVS**, e torna a dormire.

| | rete di sicurezza | ricerca del canale |
|---|---|---|
| radio accesa | 5 min di WiFi | ~1 s (peggio: ~2,6 s) |
| carica spesa | ~7 mAh | ~0,03 mAh |
| dati persi | 25 minuti | nessuno, recupera nello stesso risveglio |

**Non sostituisce la rete di sicurezza**, che resta sotto: la ricerca risolve
il canale cambiato, non l'hub spento. Se nessun canale risponde si torna a
quello di partenza — non all'ultimo provato, che e' scelto a caso e per giunta
ha appena fallito.

**Il canale sta anche in NVS**, non solo in RTC memory: quella la cancella il
power-cycle, cioe' proprio l'operazione con cui si recupera un nodo che non
torna. Al boot senza AP si riparte dall'ultimo canale su cui l'hub ha davvero
risposto, invece che dal canale fisso della libreria.

**Come si prova senza aspettare l'AP**: `GET /api/comando?c=prova-canale` arma
**un** risveglio con un canale volutamente sbagliato. Serve perche' altrimenti
la funzione resta non verificata per settimane, e il momento in cui si scopre
che non va sarebbe esattamente quello in cui serviva. Il contatore
`scansioni_ok` (in NVS, visibile su `/api/stato` e in pagina) dice quante volte
l'hub e' stato ritrovato altrove: **zero non e' un guasto**, vuol dire che
l'access point non si e' mai spostato.

**Verificata sul campo il 2026-08-28**, e non da una prova armata: nelle 23,7 h
successive l'AP è passato **dal canale 1 al 13** per conto suo e il nodo a
batteria non ha perso un pacchetto — 285 campioni su 285, gap fra 299 e 302 s,
zero salti di `seq`, **zero interventi della rete di sicurezza** (nei tre giorni
prima erano cinque, uno ogni ~14 h). Il 13 **non** è fra i tre canali provati
per primi, quindi la scansione è arrivata agli altri dieci restando dentro lo
stesso risveglio: il caso peggiore della tabella qui sopra è reale, non teorico.

**La conferma si legge sui CSV dell'hub, non sul nodo.** `scansioni_ok` direbbe
quante volte la ricerca è servita, ma sta dentro una scheda che dorme e non ha
IP: si legge solo nei 5 minuti di veglia dopo un power-cycle — cioè dopo aver
azzerato in RTC memory proprio lo stato che si voleva guardare (il contatore in
NVS sopravvive). La prova che conta è l'assenza di buchi in
`/api/nodi/scarica`, che non richiede di toccare il nodo.

## L'autoriparazione di ESP-NOW sul nodo a muro (da `v22`, 2026-12-02)

Dopo il blackout del 2026-11-30 il nodo a muro è rimasto **12 ore senza
riassociarsi** all'hub: canale giusto, hub che lo conosceva, WiFi connesso, ed
è tornato solo col power-cycle. **La causa non è stata trovata.** L'ipotesi del
watchdog di `net_ota.cpp` (che fa `WiFi.disconnect(true)` → `esp_wifi_stop()`
sotto il wrapper ESP-NOW del core) non regge da sola: il 23/08 lo stesso
watchdog era scattato ed ESP-NOW consegnava lo stesso. Per questo la
correzione **non dipende dalla causa**: fa al nodo sempre acceso quello che il
nodo a batteria fa già a ogni risveglio, cioè ripartire da zero.

`autoripara()` in `hub_link.cpp`, chiamata da `hub_loop()`, a gradini:

1. **`Link_Node_Restart()`** (ESP-NOW rifatto da capo, `seq` conservato) se il
   watchdog ha appena fatto il re-init completo del WiFi
   (`net_wifi_reinit()`), dopo **3 DATA falliti di fila** da associato, o ogni
   **10 minuti** di mancata associazione con l'AP connesso.
2. **`ESP.restart()`** dopo **30 minuti** senza associazione: è il power-cycle
   che ha funzionato il 01/12. **Al massimo 3 di fila**, contati in
   `RTC_NOINIT_ATTR` (sopravvivono al riavvio software, non al power-cycle) e
   azzerati alla prima associazione: con l'hub spento davvero, ogni riavvio
   butterebbe lo storico in RAM senza riparare niente.
3. Niente di tutto questo durante un OTA (`net_updating()`).

Diagnostica in `/api/stato`: `espnow_ripartenze`, `espnow_ripartenza_motivo`,
`espnow_riavvii_muti`, `espnow_muto_da_s`, `hello_ok`/`hello_ko` (esito di
`sendMessage` degli HELLO: se gli HELLO partono ma il WELCOME non torna, è
l'altro lato). In pagina c'è la riga «ESP-NOW rifatto da solo».

**Come si prova**: `GET /api/comando?c=prova-autoripara` spegne ESP-NOW
(`ESP_NOW.end()`) lasciando la libreria convinta di essere associata — un nodo
che non parla e non lo sa. Dopo tre DATA falliti (~15 min, cioè ~3 campioni
persi sull'hub) deve ripartire da solo e riassociarsi; `espnow_ripartenze` sale
a 1 con motivo «DATA non consegnati di fila». Risponde 409 se il nodo non è
associato.

**Provata il 2026-12-10 sul nodo a muro, riuscita.** Guasto fabbricato alle
22:35:52; DATA falliti alle ~22:40, ~22:45 e ~22:50; al terzo
`espnow_ripartenze` 0 → 1, `hello_ok` 1 → 2, di nuovo associato — tutto
**senza riavvio** (`boot_count` fermo a 95, `espnow_riavvii_muti` 0) e senza
toccare il WiFi. Primo DATA consegnato alle 22:55:06. Bastato il gradino 1: il
2 (`ESP.restart()`) resta non provato su hardware.

**Un perso in più per ogni ripartenza, ed è contabilità, non un dato
mancato.** L'hub è passato da `persi` 0 a 4 per 3 campioni mancati davvero: il
quarto è l'HELLO mandato dopo `Link_Node_Restart()`, perché anche gli HELLO
consumano un `seq` (`hello.seq = s_seq++` in `link_node.cpp`) e l'hub conta il
buco. Lasciato così di proposito: correggerlo vuol dire toccare il protocollo
di `EspNowLink` e ricaricare tutti i lati, per un contatore che sbaglia di uno
in un evento raro. Dopo un'autoriparazione, i campioni mancati davvero sono
`persi` meno `espnow_ripartenze`.

**Il nodo a batteria non ne ha bisogno** e resta a `v21`: smonta la radio a
ogni sonno e ha già l'uscita di sicurezza dopo 5 risvegli muti. Il codice
compila anche per lui ma lì non scatta: le soglie (10 minuti, 3 DATA di fila,
tutto in RAM) non si raggiungono dentro un risveglio di pochi secondi.

## La configurazione dall'hub, passo 1: si misura (da `v23`, 2026-12-12)

Dopo ogni DATA consegnato, **solo da sveglio** (`!s_sleepOn`, cioè il nodo a
muro), `hub_chiedi_config()` manda una `CONFIG_REQ` e aspetta la risposta
dell'hub fino a `CONFIG_TIMEOUT_MS` (3000: largo apposta, qui si misura e la
radio è accesa comunque). Nella richiesta successiva riporta in `value[2]` la
latenza della precedente (ms, `-1` = non arrivata, `0` = prima), così la si
legge anche dall'hub. In `/api/stato`: `config_richieste`, `config_risposte`,
`config_timeout`, `config_latenza_ms`, `config_latenza_max_ms`.
- **Il nodo a batteria non chiede**: in sonno ogni millisecondo d'attesa è
  carica, e quanto concederne si decide coi numeri che escono da qui. È ancora
  `v21` e non va aggiornato per questo.
- **Il `seq` dei DATA non si tocca**: la richiesta porta la revisione di
  configurazione (oggi 0), non un numero di sequenza.
- Primo dato, appena caricata: risposta in **4 ms** dal nodo, **1 ms**
  d'attesa sull'hub.

## La configurazione dall'hub, passi 3-4: si applica (da `v24`, 2026-12-12)

`configChiedi()` dopo ogni DATA consegnato: **sveglio** a ogni invio (timeout
`CONFIG_TIMEOUT_MS` = 500), **in sonno** una volta ogni `s_cfgOgni` risvegli
(default 1 dalla `v25`, era 12; tetto 24; timeout `CONFIG_TIMEOUT_SONNO_MS`
= 30, era 100). Con 3-8 ms misurati chiedere a ogni ciclo costa ~+0,4 % di
carica: il conto è nella Fase 7 di `docs/Stazione-Meteo.md`. **Trappola del
default NVS**: `cfg_ogni` si scrive solo quando l'hub manda un valore
diverso, quindi i nodi che non l'hanno mai ricevuto seguono il default del
firmware caricato. Contatore e
backoff (`s_rtcCfgConta`, `s_rtcCfgPasso`: ×2 a ogni timeout, fino a ×8) sono
`RTC_DATA_ATTR`, quindi il primo risveglio dopo un power-cycle chiede sempre.
La richiesta porta i valori in vigore (contratto in `EspNowLink.h`).
- **`configApplica()`** solo se `risposta.seq > s_cfgRev`: clamp di ogni
  valore, NVS solo per ciò che cambia (`intervallo`, `cfg_ogni`, `cfg_soglia`,
  `sleep`), e **`cfg_rev` per ultima**, prima di un eventuale `ESP.restart()`:
  è ciò che impedisce di riavviarsi due volte con la stessa risposta.
- **Sonno spento dall'hub**: `cicloRisveglio()` non si riaddormenta, azzera
  il magic e riparte dalla strada normale (WiFi, pagina, OTA).
- **Soglia di batteria** (`cfg_soglia`, 0 = nessuna): da sveglio, se la
  batteria misurata scende sotto, rimette `sleep` a vero da solo. Sul nodo a
  muro non scatta mai (legge NAN).
- In `/api/stato`: `config_rev`, `config_ogni`, `config_soglia_mv`.
- **Provato sul nodo a muro** (v24 dalle 18:58): 300 → 120 → 300 s dall'hub,
  applicati e confermati, risposte in 3-8 ms. Il nodo a batteria è ancora
  `v21`: la parte in sonno non è ancora stata vista su hardware.

**Azioni dalla `v26`**: la richiesta dichiara `LINK_CFG_SA_DISSOCIARSI`.
- **`LINK_CFG_AZ_AZZERA`**: `configApplica()` alza solo `s_azzeraChiesto`;
  l'azzeramento lo fa `azzeraSeChiesto()` **a fine giro** (in `loop()` dopo
  `readAndPrint()`, in `cicloRisveglio()` prima del controllo del sonno),
  perché a metà ciclo azzererebbe `hub_sent_ok()` prima che il ciclo chieda
  «ho consegnato?» e partirebbe una scansione dei canali per niente. Azzera
  `w_tot`, `w_ok`, `ch_scan` (anche in NVS), letture, `s_rtc*` dei contatori e
  `hub_azzera_contatori()`; non tocca associazione, canale, sequenza,
  `s_rtcFailRun`, `boot_count`.
- **`LINK_CFG_AZ_DISSOCIATI`**: prima la conferma (richiesta con la revisione
  nuova, fino a tre volte finché l'hub risponde), poi `s_rtcHubMacOk = false`,
  magic azzerato e `ESP.restart()`: si riparte con HELLO e, sul nodo a
  batteria, con 5 minuti di WiFi. L'ordine conta, vedi la Fase 7.
- **Latenza e statistiche delle richieste in RTC memory** (`hub_link.cpp`):
  in RAM la latenza della richiesta precedente si perdeva a ogni risveglio e
  il nodo a batteria mandava sempre «0 = mai».

**Il nome dall'hub (`v28`, 2026-12-13)**: la richiesta dichiara anche
`LINK_CFG_SA_NOME`; una risposta con `LINK_CFG_NOME` porta il nome nel campo
`name`. `configApplica()` lo passa ad `app_set_nome()` (stessa validazione
della pagina) **prima** di scrivere la revisione, poi `Link_SetSelfName()`:
sveglio, il DATA successivo ha già il nome nuovo. È l'hub a spostare lo
storico sulla sua SD, al primo DATA col nome nuovo.

## L'aggiornamento dall'hub (da `v29`, 2026-12-13, voce 48)

- **`secrets.h` è facoltativo** (`__has_include`): il firmware pubblicato si
  compila senza. Utente e password di pagina e OTA stanno in NVS (`rete/
  w_user`, `w_pass`, `ota_pass`), seminati da `secrets.h` **solo se c'è**:
  senza, la NVS non si tocca e dove manca valgono `admin`/`admin`. **Il primo
  firmware di una scheda va quindi compilato col suo `secrets.h`**.
- **`verifyRollbackLater()` torna true**: ogni firmware nuovo, anche da
  `/update`, resta da verificare finché `aggn_consegnato()` — chiamata da
  `readAndPrint()` al primo DATA consegnato — non lo conferma. Un reset prima
  (deep sleep compreso) torna al precedente; `aggn_begin()`, chiamata in
  `setup()` su tutte le strade, se ne accorge e segna la versione scartata.
- **L'azione** `LINK_CFG_AZ_AGGIORNATI` (IP dell'hub nel `name`): in sonno
  riavvio nella veglia col WiFi, da sveglio subito dal `loop()`
  (`aggn_loop()`, bloccante: decine di secondi). Esito, scheda e versione
  scartata viaggiano in `name[5..7]` della richiesta; in `/api/stato`:
  `agg_variante`, `agg_esito`, `agg_scartata`, `agg_da_verificare`.
- **`-DPROVA_ROLLBACK`** (`pubblica.py --guasto`): al posto di confermarsi si
  riavvia. Provato sulla XIAO C3 il 13/12 (v31): tornata alla v30 da sola.

## Le credenziali del WiFi in NVS, e dall'hub (da `v27`, 2026-12-12)

**Il nodo non legge più `WIFI_SSID`/`WIFI_PASSWORD` direttamente**: stanno in
NVS (namespace `rete`: `ssid`, `pass`, `ssid_p`, `pass_p`, `cur_ok`,
`espnow_k`), seminate da `secrets.h` solo al primo avvio — poi vince la NVS,
quindi **cambiare `secrets.h` e ricaricare non cambia la rete di un nodo che
le ha già**. Le funzioni `wcfg_*` stanno in `net_ota.cpp`, e `wcfg_begin()` va
chiamata in `setup()` **prima** di scegliere fra risveglio e boot normale: il
risveglio ne ha bisogno per l'impronta.
- **Le riceve dall'hub**: la richiesta di configurazione porta l'impronta
  (`Link_CfgReqSetExt`, insieme al numero di versione da `FW_VERSION`), e se
  è diversa da quella dell'hub arriva `LINK_MSG_WIFI` prima della risposta.
  `configCredenziali()` le salva (`wcfg_nuove`) **senza provarle**: il nodo a
  batteria non accende il WiFi nel ciclo normale.
- **La riserva**: la connessione prova le correnti, poi le precedenti; il
  watchdog WiFi le alterna a ogni re-init. Le correnti diventano precedenti
  solo se hanno funzionato (`cur_ok`).
- **`ESPNOW_KEY` in `secrets.h`** (32 cifre esadecimali) deve essere la stessa
  dell'hub; tutti zeri vuol dire nessuna chiave.
- **Prova**: `/api/comando?c=prova-wifi` rende sbagliata la password corrente
  in NVS tenendo la buona come riserva, senza riconnettere: alla richiesta
  successiva l'hub deve rimandare quelle vere. In `/api/stato`: `wifi_ssid`,
  `wifi_impronta`, `wifi_prec`, `wifi_usa_prec` (mai la password).
  **Provato sul nodo a muro il 2026-12-12**, vedi la Fase 7.

**Dove scrivere la logica**: nel `.ino` (misura, previsione, ciclo di sonno).
`forecast.h`, `hub_link.*`, `rtc_time.*`, `net_ota.*`, `web_ui.*` sono
boilerplate per compito.


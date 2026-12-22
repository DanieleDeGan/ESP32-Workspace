# MeteoHub_S3 — hub della stazione meteo (progetto reale)

Guida di progetto: si carica quando si lavora sui file di questa cartella. Per
l'architettura del workspace, i comandi di build e le regole valide su tutte le
schede vedi `CLAUDE.md` alla radice; per le trappole hardware gia' pagate (USB
CDC, deep sleep, OTA, scritture su SD, default NVS) `docs/Trappole-Hardware.md`.

## I file di questa cartella

| File | Ruolo |
|---|---|
| `MeteoHub_S3.ino` | pagine del pannello, tasto BOOT a due gesti, hub ESP-NOW, logging dei nodi, riepiloghi — qui va la logica applicativa |
| `pages.h/.cpp` | il modello delle pagine del pannello: elenco, rotazione, ore di silenzio, in NVS — non conosce il display |
| `messages.h/.cpp` | il messaggio sul pannello: attivo in NVS, archivio su SD |
| `remote_nodes.h/.cpp` | copia da `EnvNode_C3`: registro nodi, cadenza appresa, nodo muto, trend, NVS |
| `sd_logger.h/.cpp` | copia da `EnvNode_C3` adattata alla microSD **SPI della Sense** (CS 21, bus condiviso con l'e-ink); più immagini, riepiloghi, diario e registro dei refresh |
| `rtc_time.h/.cpp` | copia da `EnvNode_C3`: stima da build-time, poi NTP |
| `forecast.h` | copia dal nodo: trend barometrico a 3 h con isteresi, header-only e puro. Il calcolo autorevole sta **qui**, non sul nodo |
| `daily.h` | aggregati di una giornata (min/max/media di T, RH, pressione, rugiada, più completezza e cadenza dedotta), header-only e puro |
| `meteo_calc.h` | quello che si ricava da T e RH: rugiada, umidità assoluta, humidex. Header-only e puro come `forecast.h` — sta **sull'hub** perché sono grandezze derivate, e un errore di formula spedito dal nodo finirebbe nello storico per sempre |
| `cielo.h/.cpp` | **la previsione vera**: Open-Meteo in HTTP semplice, ridotta a sette classi di cielo. Esiste perché questa stazione non ha niente che guardi il cielo, e il barometro non sa che tempo farà |
| `icone.h` | le icone 1 bit del pannello, **generate** da `tools/icone.py` — non si modificano a mano |
| `net_ota.h/.cpp` | WiFi + ArduinoOTA + `/update`, variante con `net_server()` condiviso |
| `web_ui.h/.cpp` | pagine servite dalla scheda, tabella delle rotte e API — gli stessi endpoint di `EnvNode_C3`, più quelli del pannello |
| `variante.h` | **quale hub si compila**: `HUB_SENZA_PANNELLO` (0 = con e-ink, 1 = solo web UI) e `HUB_PIN_SD_CS` (21 = Sense, 43 = XIAO semplice con modulo SD su D6). Incluso da `.ino`, `web_ui.cpp` e `sd_logger.cpp` |
| `net_cfg.h/.cpp` | **le credenziali in NVS** (da `v84`, namespace `rete`): WiFi con la copia precedente per la prova, login web, password OTA, nome host. `secrets.h` le **semina** solo al primo avvio, poi vince la NVS. Da `v96` anche la **chiave ESP-NOW** (`espnow_k`, `cfg_espnow_key()`), seminata da `ESPNOW_KEY` anche sopra un valore vuoto |
| `aggiorna.h/.cpp` | **l'hub si aggiorna da solo** (`v88`): manifest firmato su GitHub Pages, download HTTPS con verifica SHA-256, conferma del firmware nuovo dopo 2 minuti sani (altrimenti il bootloader torna indietro e la versione resta scartata). Rotte `/api/aggiorna*`, interfaccia in fondo a `/update`. **Da `v100` anche per i nodi**: copia manifest e firma su SD, scarica i `.bin` delle schede con un nodo indietro, li serve **senza auth** su `/aggiorna/` |
| `rssi_nodi.h/.cpp` | **il segnale dei nodi associati** (`v102`): il wrapper Arduino di ESP-NOW butta l'RSSI prima di `onReceive()`, quindi qui si ascolta la radio in **modalita' promiscua, solo frame di gestione**, e si tiene ultimo valore, media mobile (peso 1/8) ed eta' per i MAC del registro. Il percorso dei DATA non si tocca: se questo modulo sbaglia si perde un numero, non i dati. `rssi_loop()` ogni 5 s riallinea i MAC e riaccende l'ascolto se una riconnessione WiFi l'ha spento. In `/api/nodi`: `rssi`, `rssi_medio`, `rssi_eta_s`, `rssi_campioni` (`null` finche' il nodo non si e' sentito); lo mostrano `/nodi`, `casa.html` e la tabella di `dashboard.html`. Misurato all'OTA: `loop_giri_s` 983 -> 971 |
| `nodi_config.h/.cpp` | **la configurazione dei nodi decisa dall'hub** (`v94`, Fase 7 passi 3-4): revisione, intervallo, N, soglia di batteria, sonno e azioni per nodo, in NVS (`nodicfg`), risposta pronta consegnata al task di `EspNowLink`. Rotte `GET/POST /api/nodi/config` |
| `aggiorna_chiave.h` | la chiave **pubblica** ECDSA P-256 con cui si verifica il manifest (impronta `60545b61a0efb348`). La privata non entra mai nel repo |
| `tools/pubblica.py` | compila senza `secrets.h`, cerca i segreti nei `.bin`, carica la Release e **poi** il manifest firmato su `DanieleDeGan/meteohub-firmware`. `--prova` non pubblica niente; `--guasto` produce un firmware che riparte prima di confermarsi, per provare il rollback |
| `secrets.h.example` | credenziali: si copia in `secrets.h`, **gitignorato**. Da `v84` **facoltativo**: senza, la scheda apre il portale e il `.bin` non contiene segreti |
| `www/dashboard.html` | dashboard personalizzata dell'hub: confronto fra nodi, storico dai CSV, pressione/trend, salute della rete. **Non compilata**: si carica sulla card da `/pagine` (o dal vecchio `/dashboard-upload`) |
| `www/casa.html` | **la home dell'hub senza pannello** (2026-12-12): fuori (Open-Meteo), i nodi a schede, previsione 12 h + 3 giorni, storico 24 h / 7 g (da `/api/nodi/serie`) e 30 g / 1 anno (da `/api/nodi/riepilogo`), pressione riportata al mare con lo scarto di `/api/nodi`, e in fondo il riquadro **Aggiornamenti** (da `/api/aggiorna`: una frase per chi non sa cos'è un manifest, «Controlla aggiornamenti», «Installa» con attesa del riavvio e rilevamento del ritorno indietro). ECharts dal CDN con riserva SVG. Si carica sulla card come `dashboard`; `/pannello` e `/immagini` li aggiunge al piede solo se `/api/stato` dice `pannello: true`, ed è per questo che `controlla_piedi.py` non la controlla |
| `www/batteria.html` | pagina della batteria dei nodi: adesso, giornata in corso, autonomia, curva SVG (**senza CDN**) e tabella dei giorni. **Sorgente unica**, da cui `batteria_page.h` si rigenera con `python www/gen_page.py batteria` |
| `www/segnale.html` | **la portata del segnale di ogni nodo** (`v105`, voce 50): tabella di tutti i nodi (adesso, media, giudizio, peggiore da ieri, margine sopra −90 dBm, persi), curva SVG con banda min–max e soglie, giorno per giorno. Legge la colonna `rssi_dbm` del CSV (in fondo, da `v105`) via `/api/nodi/serie?v=4`; i giorni si fanno con cesti orari raggruppati nel browser, perché il firmware alza `punti` almeno a 10. Sorgente unica, `segnale_page.h` da `python www/gen_page.py segnale`; sostituibile dalla card |
| `www/analisi.html` | pagina di analisi dei riepiloghi: sei viste, grafici **ECharts** dal CDN con la riserva SVG scritta a mano. **Sorgente unica**, da cui `analisi_page.h` si rigenera con `python www/gen_page.py analisi` |
| `analisi_page.h` | generato dalla precedente, servito su `/analisi` — non si modifica a mano |
| `www/dither.html` | ritaglio + dithering nel browser: produce i `.bin` da 15.000 byte e li manda all'hub. Da `v8` è anche **servita dalla scheda** su `/immagini` |
| `dither_page.h` | generato dalla precedente, servito su `/immagini` — non si modifica a mano |
| `www/gen_page.py` | rigenera `analisi_page.h`/`dither_page.h` dal loro `.html`: `python www/gen_page.py analisi\|dither`. Un hook di Claude Code lo lancia da solo quando quei due file cambiano; a mano va rilanciato **prima** di ricompilare |
| `tools/controlla_piedi.py` | verifica che ogni pagina porti il piede di navigazione completo. Con `--host <ip>` controlla quelle che la **scheda** serve davvero e confronta `fw_caricata` col firmware che gira |
| `tools/larghezza_testo.py` | quanto è largo un testo sul pannello **prima** di disegnarlo: somma gli `xAdvance` dei glifi nei `.h` veri dei font |
| `tools/pannello_png.py` | scarica `/api/pannello/anteprima` e ne fa un PNG, senza dipendenze: il pannello si guarda da riga di comando |
| `tools/pannello_mock.py` | **Adafruit_GFX rifatto in Python**: disegna una pagina del pannello senza la scheda, con i font e le icone veri. `--valida <ip>` e `--valida-dettaglio <ip>` lo confrontano col vetro pixel per pixel. **Quattro regole in cima al file** (cast nello stesso posto, divisione che tronca verso lo zero, aritmetica in `float`, e una riga nuova sul pannello va aggiunta anche qui **il giorno stesso**): ognuna e stata una differenza da un pixel, tranne l'ultima che e' stata il 12 % |
| `tools/icone.py` | disegna le icone e le mostra a schermo per giudicarle; con `--c` genera `icone.h` |
| `tools/refresh_simula.py` | quanti refresh farebbe il pannello, rigiocando i CSV veri dei nodi |
| `tools/analisi.py` | cosa dicono davvero i CSV dei nodi: le analisi che a bordo non si possono fare |
| `tools/previsione_verifica.py` | **la previsione azzecca?** Confronta il trend a 3 h con quello che la pressione ha poi fatto, contro le due previsioni che non costano niente. `--marea` misura il ciclo giornaliero |
| `tools/marea_simula.py` | **la taratura della marea rifatta fuori dalla scheda**, con gli algoritmi della `v75` e della `v76`, sui CSV scaricati. `--confronta <ip>` legge `marea_tab` e dice se la scheda coincide col modello: è la verifica dopo ogni OTA che tocchi la marea |
| `tools/giro_simula.py` | **il giro delle immagini della notte, rifatto fuori dalla scheda**: nove prove sui nomi veri (`--host <ip>` li prende dalla card) — giro completo senza ripetizioni, ordine diverso ogni giro, niente ripetizioni a cavallo, immagine aggiunta/cancellata, una sola immagine, una scrittura NVS per notte. Su hardware la stessa verifica costerebbe diciassette notti |
| `tools/cambio_ora.py` | **le due notti all'anno in cui l'orologio salta**: rifà in Python il controllo del firmware e ci fa girare sopra cinque anni di calendario, perché il caso vero capita due volte l'anno e aspettarlo per provarlo vorrebbe dire scoprirlo tardi. Non parla con la scheda |


Cresciuto dal bring-up del pannello e-ink, oggi è l'hub vero della stazione:

```
nodi ESP-NOW -> hub S3 -> pannello e-ink 4.2" + CSV su microSD + web UI/OTA
```

Il pannello ha **sei tipi di pagina** (`pages.h`): `PT_NODI` — quella per cui
l'hub esiste —, `PT_MESSAGGIO`, `PT_BIANCA` (pannello a riposo), `PT_IMMAGINE`
(un `.bin` da `/images`), `PT_GRAFICO` (24 ore di temperatura) e
`PT_DETTAGLIO` (tutto su un nodo solo). Le cinque pagine di prova del bring-up
sono state tolte in `v4`: servivano a distinguere un guasto del pannello da uno
della radio, e quel compito lo fa ora la pagina messaggio, che si vede o non si
vede allo stesso modo — e in più dice qualcosa di utile quando funziona.

**Vincoli e scelte da conoscere**:

- **Dalla `v93` le risposte le dà il task della libreria**
  (`Link_Hub_StartAutoReply()` in `remote_begin()`), non il `loop()`: con il
  `loop()` bloccato apposta per 20 s il nodo ha avuto la risposta in 3 ms.
  `remote_loop()` preleva ancora le richieste ma solo per registrarle;
  l'attesa la conta la libreria (`Link_Hub_AutoReplyStats`), letta nel giro sui
  nodi. Se il task non parte si torna alla risposta dal `loop()`
  (`config.auto_risposta` in `/api/nodi` dice quale). **`/api/prova/blocco`
  con meno di 60 s** non è più una prova del watchdog fallita: il diario
  scrive «blocco breve» (dalla `v94`).
- **La configurazione dei nodi** (`v94`, 2026-12-12, `nodi_config.*`):
  `remote_loop()` passa ogni richiesta a `nodicfg_on_req()`, che **adotta** i
  valori del nodo se la sua revisione è ≥ di quella dell'hub e altrimenti
  lascia la risposta in attesa; `nodicfg_set()` (da `POST /api/nodi/config`)
  alza la revisione oltre il massimo fra la sua e quella del nodo. Le azioni
  (riavvia) valgono una volta sola perché il nodo applica solo revisioni più
  alte. `nodicfg_begin()` va **dopo** `remote_begin()`: le risposte pronte si
  agganciano ai peer del registro. In NVS si scrive solo se il blob cambia, e
  il blob ha una struct sua (`Blob`, con magic) separata da `NodoCfg`.
- **Le credenziali WiFi ai nodi** (`v96`): `nodicfg_begin()` passa la chiave a
  `Link_SetKey()`; `nodicfg_loop()` ogni 10 s dichiara alla libreria le
  credenziali con cui l'hub è **collegato** (`Link_Hub_SetWifi`), mai quelle
  in prova (`cfg_wifi_in_prova()`). Le manda il task di `EspNowLink`; qui si
  registra solo l'impronta e la versione dichiarate dal nodo, e
  `/api/nodi/config` dice `wifi: allineate | da_mandare | non_supportato |
  hub_senza_chiave_o_rete` e `fw`. `/api/wifi/stato` dice `chiave_espnow`
  (mai il valore). La chiave deve essere la stessa nel `secrets.h` dei nodi:
  un nodo che resta `da_mandare` per sempre ha quasi certamente un'altra
  chiave.
- **La finestra «Impostazioni» sta nella pagina `/nodi` del firmware** (`v97`,
  `HUB_PAGE` in `web_ui.cpp`), non solo in `www/casa.html`: la pagina nel
  firmware c'è su tutti gli hub e si aggiorna con l'OTA. **Ma su `/` esce solo
  se sulla card non c'è una dashboard**, ed è così sull'hub di casa: la v97
  caricata non mostrava niente. Dalla `v98` la stessa pagina sta **sempre** su
  **`/nodi`** (`handleNodiFirmware()`, non sostituibile, come `/update` e
  `/pagine`); il suo piede porta `home` e `nodi`. Il pulsante compare
  sui nodi con `config` non nullo in `/api/nodi`; il `<dialog>` sta **fuori**
  da `#lista`, che si ridisegna ogni 2 s e porterebbe via la finestra mentre
  la si compila. Le due copie (questa e quella di `casa.html`) parlano la
  stessa API: un campo nuovo va aggiunto a entrambe.
- **Dimentica = dissociazione** (`v95`): `POST /api/nodi/dimentica` per un nodo
  che dichiara `LINK_CFG_SA_DISSOCIARSI` (MeteoNode_C3 `v26`) accoda
  `LINK_CFG_AZ_DISSOCIATI` e risponde 202; il nodo conferma e
  `nodicfg_loop()`, dal `loop()` dopo `remote_loop()`, fa `remote_forget()` e
  `nodicfg_dimentica()`. Mai `remote_forget()` da dentro `nodicfg_on_req()`:
  gira dentro `remote_loop()`, che tiene un puntatore alla tabella dei nodi.
  `subito=1` toglie senza aspettare. La capacità sta solo in RAM: dopo un
  riavvio dell'hub la si reimpara alla prima richiesta del nodo, e prima di
  quella la dissociazione è rifiutata (409) e il Dimentica toglie subito.
  `POST /api/nodi/config` accetta anche `azzera=1` e `dissocia=1`.
- **I nodi si aggiornano dall'hub** (`v100`, 2026-12-13, voce 48):
  `nodiDopoManifest()` in `aggiorna.cpp` a ogni manifest con firma buona
  (file in `/aggiorna/` sulla SD, numeri in NVS `aggiorna/nb0..1`, `nm0..1`;
  `aggiorna_nodo_pronto()` offre solo se `.bin` e manifest sulla SD
  coincidono). In `nodi_config.cpp`: `aggiornaPuo()` (le condizioni, uguali
  per pulsante e notte), `nodicfg_aggiorna()`, `aggiornaDiNotte()` (modo
  «notte», ora dell'hub + 1, batteria ≥ 3,7 V), e la risposta porta IP +
  numero nel `name` (mai insieme al nome nuovo). `POST /api/nodi/config?
  aggiorna=1`; in `/api/nodi/config`: `sa_aggiornarsi`, `agg_pronta`,
  `agg_esito`, `agg_scartata`, `aggiorna`, `aggiorna_no`. Diario:
  `aggiornamento_nodi` (download), `aggiornamento_nodo` (esito dal nodo).
  `web_stream_file()` espone `streamFileLimitato()` con un budget scelto.
  **Pubblicare i nodi**: `tools/pubblica.py --varianti "" --nodi tutti`
  (release `nodo-vNN`, versione da `MeteoNode_C3.ino`).
- **Rinomina e altitudine per nodo** (`v99`, 2026-12-13, Fase 7 passo 5):
  `POST /api/nodi/config?nome=` (1-15 caratteri `[A-Za-z0-9_-]`, solo a un
  nodo con `sa_nome`; il nome attuale annulla) mette il nome in
  `NodoCfg.nomeNuovo` (NVS `nodicfg/n<MAC>`) e nella risposta
  (`LINK_CFG_NOME`). Lo storico si sposta in `suRinomina()`, registrata con
  `remote_on_rename()`: `remote_nodes` la chiama quando un MAC noto si
  presenta con un nome diverso, **prima** di passare il DATA a
  `onDatoNodo()` — così la prima riga col nome nuovo va già nella cartella
  nuova. Solo se il nome è quello chiesto (`sd_node_dir_move()`: rename della
  cartella, o fusione a due vie per `ts_unix` se la destinazione esiste);
  le pagine DETTAGLIO seguono sempre (`pages_rinomina_nodo()`). Con la SD
  assente lo spostamento resta in coda (`nodicfg/spost`, 4 posti, riprova
  ogni 30 s). Eventi nel diario: `nodo_rinominato`, `storico_spostato`,
  `storico_non_spostato`. **Altitudine**: `RemoteNode.altitudineM` (NAN = la
  generale), chiave `envnodi/a<MAC>`, `remote_set_node_altitude_m()`; dalla
  UI con `altitudine=` sulla stessa rotta, che per questo campo accetta
  anche i nodi senza configurazione remota (vuoto = generale). La finestra
  «Impostazioni» di `/nodi` e di `casa.html` c'è ora per **ogni** nodo.
- **Le richieste di configurazione dei nodi** (`v92`, 2026-12-12, passo 1
  della Fase 7): `remote_loop()`, subito dopo `Link_Hub_Poll()`, preleva una
  `CONFIG_REQ` per giro e risponde con un COMMAND «niente» (stessa revisione),
  **un tentativo solo**. Per nodo misura l'attesa sull'hub (arrivo →
  risposta) e la latenza che il nodo riporta, in `/api/nodi` → `config`
  (`null` se il nodo non ha mai chiesto). Serve a scegliere ogni quanti
  risvegli un nodo a batteria può permettersi di chiedere: il `loop()` resta
  fermo fino a 2,6 s nei refresh dell'e-ink e ~1,2 s nel controllo degli
  aggiornamenti, ed è quella coda che interessa.

- **Aggiornamento automatico** (`v88`, 2026-12-12, `aggiorna.*`, voce 47 del
  backlog). Ogni `ogni_h` ore (default 6, il primo controllo 3 minuti dopo il
  boot) l'hub legge `manifest.json` e `manifest.sig` da
  `https://danieledegan.github.io/meteohub-firmware/`.
  - **La firma copre i byte esatti** del manifest (ECDSA P-256 su SHA-256):
    niente canonicalizzazione JSON da sbagliare. Per questo il repo dei
    firmware ha `* -text` in `.gitattributes`.
  - **Una voce per variante** (`HUB_VARIANTE_ID` in `variante.h`, derivata dai
    flag: `hub-pannello`, `hub-senza`, `-sdext`): un hub legge solo la sua.
  - **Si installa solo un numero più alto** del proprio e mai una versione
    `scartata`: un manifest vecchio ma firmato non fa tornare indietro.
  - **Il .bin si verifica con lo SHA-256 mentre si scrive**, e `Update.end()`
    si chiama solo se coincide; altrimenti `Update.abort()` (la seconda
    regola del `CLAUDE.md` alla radice vale anche qui).
  - **Modo** (`/update` o `POST /api/aggiorna`): `spento`, `avvisa`, `notte`
    (installa verso le `ora_notte`, default 3, un tentativo per notte).
    Default `AGGIORNA_MODO_DEFAULT` = notte, ed è un default NVS.
  - **IL RITORNO AUTOMATICO.** Il bootloader del core 3.3.10 ha il rollback
    (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`), ma `initArduino()` dichiara
    valida l'app **prima di `setup()`** se `verifyRollbackLater()` (weak, in C)
    torna false. Qui torna true (`extern "C"`, verificato nell'ELF che il
    simbolo collegato è il nostro), e `aggiorna_loop()` conferma con
    `esp_ota_mark_app_valid_cancel_rollback()` dopo **2 minuti di loop vivo col
    WiFi visto**. Un firmware che riparte prima — crash, watchdog, riavvio —
    al boot dopo torna al precedente; la versione installata era segnata in
    NVS (`attesa`), quindi al boot si capisce che è tornato indietro, la si
    segna `scartata` e il diario scrive `aggiornamento_annullato`. **Vale anche
    per gli OTA a mano da `/update`.**
  - **Il download blocca il `loop()`** (decine di secondi): si fa di notte o a
    mano, col watchdog alimentato. Il manifest costa ~1-2 s ogni qualche ora,
    nella fase `aggiorna` di `loop_max_dove`. Il DNS resta senza timeout,
    come in `cielo.cpp`: un'interruzione di rete può costare qualche secondo
    in più a quel controllo.
  - **Quanti hub hanno scaricato una versione** lo dice il contatore dei
    download degli asset della Release (`gh api repos/DanieleDeGan/meteohub-firmware/releases`):
    GitHub Pages non tiene log, quindi lo `User-Agent` con versione e
    variante non lo legge nessuno.
  - **Si pubblica con `python tools/pubblica.py`** dopo aver alzato
    `FW_VERSION`; senza `secrets.h` nel `.bin`, verificato dallo script.
    Sorgenti e build stanno in cartelle **fisse** (`~/.meteohub/sorgenti`,
    `~/.meteohub/build/<variante>`): in una cartella nuova arduino-cli
    ricompila anche core e librerie, ~9 minuti misurati. Il push del
    manifest passa le credenziali di `gh` solo a quel comando
    (`-c credential.helper=!gh auth git-credential`): il git del PC non ne ha
    per HTTPS, e la prima pubblicazione si era fermata lì.
  - **PROVATO su hardware il 2026-12-12**, hub di casa:
    1. v88 pubblicata (senza credenziali) caricata a mano da `/update` →
       collegata con la NVS, `firmware_confermato` dopo 2 minuti; il controllo
       del manifest con verifica della firma sulla scheda: **1177 ms**;
    2. v89 installata **da GitHub** con `/api/aggiorna/installa`: download
       e scrittura **21 s**, 35 s dal comando alla scheda di nuovo su,
       confermata;
    3. v90 pubblicata con `--guasto` (riparte 30 s dopo l'avvio): installata,
       ripartita a +52 s, **il bootloader ha rimesso la v89** a +62 s;
       `aggiornamento_annullato` nel diario, `scartata: 90`, e al controllo
       dopo «v90 scartata in passato: aspetto una versione nuova».
    La Release v90 resta su GitHub, dichiarata guasta nelle note: gli hub
    che l'hanno scartata non la riprendono, e il manifest punta ormai alla
    v91.

- **Credenziali in NVS e portale di configurazione** (`v84`, 2026-12-12,
  `net_cfg.*` + `net_ota.cpp`). Nato per l'hub da regalare: lontano, va
  riconfigurato senza ricompilare.
  - **`secrets.h` semina, la NVS comanda.** Al primo avvio una chiave che in
    NVS non c'è prende il valore compilato (il segnaposto di
    `secrets.h.example` no: diventa vuoto). Poi **cambiare `secrets.h` non
    cambia niente** su quella scheda: si va su `/wifi`. È voluto, ed è la
    regola dei default NVS nel verso giusto: un `.bin` pubblico, compilato
    senza `secrets.h`, caricato sopra una scheda configurata non le deve
    cancellare la rete.
  - **Il portale**: rete `MeteoHub-XXXX` (ultime cifre del MAC), password
    `PORTALE_AP_PASS` in `variante.h` (default `meteohub`), DNS che risponde a
    tutto con l'hub → il telefono apre `/wifi` da solo. Si apre **subito**
    senza credenziali, **dopo 3 minuti** senza WiFi con le credenziali (modo
    AP+STA: intanto si riprova la rete nota), si chiude **2 minuti** dopo che
    il WiFi è tornato e nessuno è più collegato. Con qualcuno collegato al
    portale niente tentativi STA (fanno girare la radio sui canali sotto chi
    configura) e **niente riavvio** del watchdog dei 15 minuti.
  - **La prova**: credenziali nuove salvate → l'hub si stacca e prova (dal
    `loop()`, dopo aver risposto, o chi le manda dalla LAN non saprebbe mai se
    sono arrivate). Collegato entro 40 s → confermate; no → **torna alle
    precedenti**, e il diario scrive `wifi_configurato` con il motivo. Se la
    scheda riparte a metà prova, la prova riprende al boot con lo stesso
    criterio.
  - **Si apre anche a mano** (`v85`): pulsante su `/wifi`, `POST
    /api/wifi/portale?on=1`, resta aperto **10 minuti** anche col WiFi che
    funziona (senza la scadenza la chiusura automatica lo spegnerebbe prima
    che il telefono lo trovi). Chiuderlo a mano è rifiutato (409) se il WiFi
    di casa non va.
  - **Provato su hardware il 2026-12-12** (hub di casa, `v84`): primo avvio con
    la NVS seminata da `secrets.h` → stesso IP, canale, impostazioni del
    pannello identiche; password sbagliata da `/wifi` → `AUTH_FAIL`, ritorno
    alla rete di prima a +47 s, diario con `wifi_configurato` e
    `wifi_caduto`, nessun dato perso.
  - **Il DNS che risponde a tutto NON basta a far aprire la pagina da sola**
    (provato il 12/12 con la `v85`: rete collegata, reti elencate, ma la
    pagina andava aperta a mano su `192.168.4.1/wifi`). Dalla `v86` il DHCP
    annuncia anche l'URL del portale (`WiFi.AP.enableDhcpCaptivePortal()`,
    opzione 114, RFC 8910), che è ciò che guardano i telefoni recenti; quell'URL
    è la radice, quindi `handleRoot()` rimanda a `/wifi` le richieste che
    arrivano dalla rete del portale.
  - **E nemmeno così si apre da sola, su un Samsung** (`v86` e `v87`,
    12/12): il telefono resta su «Connesso senza Internet». La `v87` dichiara
    anche IP e DNS del portale con `softAPConfig()` (ipotesi: in AP+STA il
    DHCP annunciava il DNS del router): è rimasta perché più corretta del
    default, ma **non ha risolto**. Dall'hub tutto risponde giusto — misurato
    dalla LAN: DNS che dà 192.168.4.1 a qualunque nome, `generate_204` con
    `Host` falso → 302 a `/wifi` in 16 ms. **Deciso con l'utente di fermarsi
    qui**: si arriva alla pagina toccando **«Gestisci router»** nei dettagli
    della rete (apre il gateway, cioè l'hub) o aprendo `192.168.4.1`, ed è
    ciò che va scritto sul biglietto. Se un giorno si riprende: controllare il
    «DNS privato» del telefono, poi far annotare all'hub le richieste che
    arrivano dal portale per vedere se le verifiche del telefono ci arrivano.
  - **La ricerca delle reti falsava `canale_cambiato`**: durante la scansione
    `WiFi.channel()` riporta il canale del momento, e il diario ha scritto
    «da 13 a 1» e «da 1 a 13» in 5 s. Dalla `v86` `diarioCanale()` salta il
    controllo mentre `WiFi.scanComplete() == WIFI_SCAN_RUNNING`.
  - **Chiusura automatica provata** (`v85`): aperto a mano alle 08:47:35,
    chiuso da solo alle 08:57:35, alla scadenza dei 10 minuti.
  - **`/wifi` sta nel firmware e non è sostituibile**, come `/update` e
    `/pagine`. Dal portale non chiede login (la protegge la password della
    rete, e su un hub nuovo un login non c'è ancora); dalla LAN sì. La
    password web non esce mai da `/api/wifi/stato`.
  - **La scansione delle reti è asincrona**, ma la radio gira comunque sui
    canali per 2-3 s: qualche DATA dei nodi può andare perso. È un'azione a
    mano.

- **Esiste una variante SENZA PANNELLO** (`variante.h`, 2026-12-12), nata per
  un secondo impianto da regalare: stesso sketch, solo web UI.
  - **Non basta staccare il pannello**: con BUSY flottante GxEPD2 aspetta il
    suo timeout ad ogni refresh, il `loop()` resta fermo per secondi e il
    driver ESP-NOW, che tiene **un solo DATA per nodo**, perde le misure. Col
    flag il pannello non viene mai inizializzato (`setup()` apre l'SPI solo
    per la card) e il `loop()` **esce subito dopo il blocco del pairing**:
    tutto quello che viene dopo decide quando ridisegnare il vetro.
    `telaSulPannello()` e `pannelloDorme()` sono comunque innocue, come rete
    per un disegno aggiunto un domani fuori da quei rami.
  - **Le rotte del pannello non si registrano** (`rottaDelPannello()` in
    `web_ui.cpp`, per prefisso: `/pannello`, `/immagini`, `/api/pannello`,
    `/api/immagini`, `/api/messaggio`, `/api/epd`) e quindi spariscono anche da
    `/api/elenco` e da `/pagine`: la documentazione resta vera perché nasce
    dalla stessa tabella. `/api/stato` porta `"pannello": true|false`, che la
    dashboard deve leggere per non offrire link a pagine inesistenti.
  - **Restano** CSV, riepiloghi, marea, previsione, diario, OTA, watchdog e il
    tasto BOOT **lungo** (apre/chiude l'associazione); il BOOT breve non fa
    niente. Tutto il codice di disegno resta compilato (è morto, non tolto):
    una seconda copia dello sketch divergerebbe al primo ritocco.
  - **La home di questa variante è `www/casa.html`** (passo 2, 2026-12-12),
    da caricare sulla card come `dashboard`. Le altre pagine nel firmware
    hanno ancora nel piede i link a `/pannello` e `/immagini`, che qui danno
    404: si raggiungono solo da chi le cerca, ma vanno sistemate prima della
    consegna.
  - **Provata senza toccare la card** con un proxy locale che serve il file
    dal repo e inoltra le GET `/api/*` all'hub vero, più Edge headless per gli
    screenshot (`--host-resolver-rules="MAP cdn.jsdelivr.net 127.0.0.1:9"`
    per vedere la riserva SVG). Il grafico si sceglie dall'indirizzo:
    `/#v=2&p=30` (v: 0 T, 1 RH, 2 P; p: 1, 7, 30, 365 giorni).
  - Compilazione senza toccare il file:
    `--build-property "compiler.cpp.extra_flags=-DHUB_SENZA_PANNELLO=1"`
    (con pannello 1.593.526 byte, senza 1.512.422).

- **Il pannello e la microSD condividono il bus SPI** (SCK GPIO7/D8, MOSI
  GPIO9/D10; l'e-ink non usa MISO, gli basta un CS separato). Due conseguenze:
  il CS della card (**GPIO21**) va pilotato **ALTO prima di toccare il bus**,
  anche quando la card non si monta, e `sd_begin()` qui **non chiama
  `SPI.begin()`** — lo fa il `.ino` per il display, sugli stessi pin.
  Verificato su hardware il 2026-08-27: card montata (14,9 GB) e pannello che
  disegna, insieme, senza arbitraggio. Regge perché tutto gira in `loop()`:
  **se un giorno qualcosa passasse su un task proprio, quel bus andrebbe
  protetto**.
- **Il canale ESP-NOW è `ESPNOW_LINK_CHANNEL_CURRENT` (0), mai un numero.**
  Da quando c'è il WiFi la scheda sta su un AP e il canale lo impone il router:
  forzarlo chiamerebbe `esp_wifi_set_channel()` su una STA connessa. Prima
  della Fase 3 qui c'era un numero fisso, perché senza WiFi non c'era nessuno
  a imporlo. `remote_begin()` va chiamata **dopo** `net_begin()`.
- **La finestra di associazione NON si apre da sola all'avvio**, al contrario
  di `EnvNode_C3`: `remote_begin()` la apre e il `setup()` la richiude subito.
  Un nodo tiene un hub solo e lo adotta il primo che risponde al suo HELLO, e
  i nodi veri fanno HELLO ad ogni power-cycle. I nodi già noti stanno in NVS e
  rientrano comunque. Si apre da `/` o tenendo premuto **BOOT** (1,2 s) per 2
  minuti; BOOT breve cambia pagina.
- **La dashboard personalizzata su SD c'è anche qui** (da `v3`, 2026-08-28),
  identica a quella di `EnvNode_C3`: `/` serve `/www/dashboard.html` dalla card
  se esiste, `/dashboard-upload` la carica, `/dashboard-ripristina` torna al
  default. Le funzioni `sd_*_dashboard()` erano già in `sd_logger.cpp` (che è
  una copia di quello del C3) e stavano lì inutilizzate: è costato solo
  l'aggancio. **La pagina di upload sta sempre in PROGMEM**, mai sulla card che
  può sostituire — altrimenti una dashboard rotta chiuderebbe fuori proprio chi
  deve rimpiazzarla, e qui il rientro sarebbe andare a staccare la microSD.
  Vale la stessa avvertenza del C3: il file nel repo è **solo un sorgente**, la
  scheda serve la copia sulla card e ricompilare il firmware non la cambia.
- **La diagnostica sta sul pannello, non sulla seriale.** Il piede della pagina
  NODI porta IP e spazio libero della card, e in negativo `SD NON MONTATA`.
  Serve perché il log di boot di questa scheda **non è osservabile via USB**:
  ogni cattura si ferma a 256 byte (il buffer TX della CDC), l'host finisce di
  enumerare la porta un paio di secondi dopo il reset e `setTxTimeoutMs(0)`
  butta il resto. Da fuori sembra un `setup()` che si interrompe a metà.
- **Un DATA che arriva prima del primo sync NTP non si registra**
  (`orario_registrabile()`, finestra di grazia 5 minuti): il CSV di un nodo
  remoto è l'unico posto dove quella lettura esiste, e una riga datata con
  l'ora di compilazione — identica ad ogni riavvio — non è un dato salvato ma
  un dato falsificato. Il buco si vede comunque dal salto di `seq`.
- **Lo storico del trend si ricostruisce dai CSV** al primo sync NTP
  (`seedForecastDaSD()`), leggendo solo la **coda** dei file: senza, ogni
  riavvio — e ogni OTA — costerebbe tre ore di previsione "non ancora nota".
- **Le pagine sono un elenco, non un enum** (da `v4`, 2026-08-28, `pages.*`).
  Ogni slot ha tipo, `attiva`, `durata_s` e un parametro; la configurazione sta
  in NVS (namespace `hubpag`, un blob solo con un magic, come il registro dei
  nodi). Da qui discendono senza meccanismi propri le tre cose che si chiedono
  a un pannello: **«fissa una pagina» è "tutte le altre disattivate"**, «cambio
  automatico» è la rotazione, e la rotazione si ferma da sola quando resta una
  pagina attiva sola — lì non c'è nessun posto dove andare, e un refresh
  completo per tornare sulla stessa pagina sarebbe 2,2 s di lampeggio per
  niente. Se fossero tre stati separati potrebbero andare fuori sincrono fra
  loro; così no, perché sono lo stesso elenco letto in tre modi.
  - `pages.cpp` **non conosce il display**: dice quale pagina tocca, il `.ino`
    la disegna. È la stessa regola per cui `remote_nodes` non conosce la SD.
  - **La rotazione è spenta di default**, ed è una scelta d'uso, non una
    dimenticanza: un pannello che ruota fra sei pagine diventa un salvaschermo
    che nessuno legge, mentre il valore dell'e-ink è che l'informazione *sta
    lì* e la si guarda passando.
  - **Una pagina non si aggiunge due volte** (da `v20`): il grafico è unico, e
    la stessa immagine non entra in elenco due volte. Non era così — si poteva
    accumulare lo stesso grafico all'infinito. Sul pannello un doppione non si
    vede come un errore: si vede come una **rotazione che si inceppa**, perché
    mostra la stessa cosa due volte di fila pagando due refresh completi da
    2,2 s. Il rifiuto sta nel server (409) *e* nel pulsante, che si spegne: un
    pulsante premibile che non fa niente è il difetto tolto dal `postJson()`.
  - **Lo slot 0 è la pagina dei nodi e non si può togliere**: un elenco vuoto
    lascerebbe il pannello senza niente da mostrare e senza modo di rimediare
    dal tasto BOOT, che è l'unico comando quando la rete non c'è. Per lo stesso motivo,
    da `v12`, **non si può nemmeno spostare**: è il posto fisso da cui riparte
    il tasto.
  - **`PAGES_MAX` è 16 da `v12`, e alzarlo ancora richiede una migrazione.**
    `sizeof(PagBlob)` entra nel confronto che valida il blob NVS, quindi un
    numero diverso rende **irriconoscibile la configurazione salvata**: le
    pagine sparirebbero durante un OTA, in silenzio, con le immagini ancora
    sulla card. Il magic è passato da `PAG1` a `PAG2` e `pages_begin()` legge
    entrambi, convertendo una volta sola. **Guardare qui prima di toccare
    quella costante.**
  - **La fascia di silenzio si muove a quarti d'ora da `v43`** (2026-09-02),
    e i quarti stanno in **due chiavi NVS separate** (`silq_da`/`silq_a`), non
    nel blob: nel blob resta l'**ora piena**. È la regola generale da riusare
    quando si aggiunge risoluzione a un campo già persistito — cambiare la
    struttura ne cambia `sizeof`, e un ritorno al firmware precedente
    troverebbe un blob irriconoscibile, cioè **tutte le pagine sparite**.
    Così invece il firmware vecchio rilegge la stessa fascia arrotondata
    all'ora e non si accorge di niente. Stessa scelta già fatta per `silpag`.
    - **Le funzioni hanno un nome nuovo** (`pages_silenzio_da_q()`,
      `pages_set_silenzio_q()`): l'unità è cambiata sotto lo stesso tipo
      (`uint8_t`), quindi un chiamante rimasto indietro deve **smettere di
      compilare** invece di scambiare un `21` (le nove di sera) per un `21`
      (le cinque e un quarto del mattino).
    - Verso la rete si parla in `"HH:MM"` (`/api/pannello` lo emette così, e
      il POST lo accetta): un intero mentirebbe su tre valori su quattro. Un
      intero senza `:` resta l'**ora piena**, così i comandi già scritti a mano
      valgono ancora.
  - **L'immagine della notte può venire da TUTTA la card** (`v43`,
    `sil_pagina=253`), non solo dalle pagine in elenco, e **non consuma uno
    slot**: di notte non serve una pagina ma un file, e `screenImmagine()`
    disegna già per nome. Una pagina dedicata starebbe in elenco, dove la si
    può attivare nella rotazione, spostare o togliere da una schermata che
    della notte non parla — e i sedici slot si sono già esauriti una volta.
    - **Il nome sorteggiato va ESPOSTO** (`silenzio_immagine` in
      `/api/pannello`, e l'intestazione di `/pannello`): mentre quel file è a
      schermo, `corrente` descrive il modello delle pagine, che il file non lo
      conosce — sarebbe una risposta vera e fuorviante insieme. Per lo stesso
      motivo la badge «A SCHERMO» sparisce dall'elenco finché dura la notte.
    - **E c'è la via di ritorno** (`v61`): `POST /api/pannello/silenzio/rientra`,
      col pulsante «Rimetti l'immagine della notte» in `/pannello`, che compare
      **solo dentro la fascia** (fuori la rotta risponde **409**, perché un
      pulsante premibile che non fa niente è il difetto che `postJson()` serve a
      evitare). Serve perché qualunque pagina guardata di notte si prende il
      vetro fino al mattino — giusto così, chi l'ha chiesta la voleva — ma senza
      ritorno diventa «ho sbirciato i nodi alle 23 e mi sono perso la foto per
      tutta la notte». Fino alla `v60` l'unico modo era cambiare la tendina
      della pagina del silenzio e rimetterla: **due scritture in NVS per
      un'azione che non è un'impostazione**.
      - **Non disegna niente**: azzera `s_inSilenzio` e lascia che il `loop()`
        rientri dalla porta di sempre — stessa condizione, stesso sorteggio,
        stesso conteggio dei refresh. Due strade per la stessa cosa, e la
        seconda invecchia.
      - Siccome il sorteggio evita l'ultima immagine, il pulsante serve anche a
        **cambiarla** se quella di stanotte non piace: prima non c'era modo.
    - **Al mattino si ridisegna solo se sul vetro c'è ancora l'immagine**:
      `showPage()` incrementa un contatore e il risveglio lo confronta. Se
      durante la notte si è premuto BOOT o chiesta una pagina dal web, quella
      è la pagina voluta, e riprendersela sarebbe un refresh in più per
      togliere all'utente quello che ha scelto.
    - **Card vuota o assente: non si disegna niente** e ci si ferma com'era.
      Un «immagine non disponibile» spegnerebbe la pagina dei nodi per tutta
      la notte in cambio di un messaggio che nessuno sta guardando.
    - **LE IMMAGINI ESCONO A GIRO** (`v79`, 2026-10-07): ognuna una volta
      sola, e quando sono finite si ricomincia con un ordine nuovo. Fino alla
      `v78` si sorteggiava fra tutte evitando solo quella di ieri, e **le
      ripetizioni si vedevano**: con diciassette immagini la probabilità di
      ripescare una delle ultime cinque è ~27 % ogni notte, e in due settimane
      qualcuna esce tre volte mentre altre non escono mai. È il paradosso del
      compleanno, non un generatore rotto — ma un pannello che rifà la foto di
      tre giorni fa somiglia a un sorteggio guasto, ed è stato segnalato
      guardandolo.
      - **Il giro è un SEME, non un elenco di «già viste»**: l'ordine è quello
        delle chiavi `hash(nome, seme)` (FNV-1a a 32 bit), e come stato si
        tiene **solo il nome dell'ultima uscita**. La prossima è il suo
        SUCCESSORE in quell'ordine — **una** passata sulla directory (prima
        erano due), nessuna lista, niente che cresca col numero di immagini.
        Quando un successore non c'è più il giro è finito: seme nuovo, ordine
        nuovo. È la stessa regola per cui `sd_img_page()` lavora a pagine:
        quante immagini ci siano lo decide la card, non una costante qui.
      - **Un elenco delle viste sarebbe stato peggio di così**, non solo più
        grosso: l'ordine di ogni giro sarebbe stato lo stesso (si pesca a caso
        fra le rimaste, ma l'insieme di partenza è sempre quello), mentre col
        seme ogni giro ha una sequenza sua.
      - **Il seme e l'ultima uscita stanno in NVS** (namespace `silgiro`,
        magic `GIR1`): un giro dura diciassette notti e un OTA ci cade dentro
        quasi sempre — in RAM, ogni aggiornamento avrebbe rimesso il difetto.
        Una scrittura per notte, come `boot_n`.
      - **Un'immagine caricata a giro iniziato entra subito** se la sua chiave
        cade dopo quella dell'ultima uscita, altrimenti al giro dopo; una
        **cancellata** esce da sé, perché il successore si cerca fra i file
        che ci sono adesso. Nessun azzeramento e nessun caso speciale.
      - **A pareggio di chiave decide il nome**: due nomi con lo stesso hash
        sono improbabili (32 bit su diciassette nomi) ma senza un criterio
        stabile una delle due immagini resterebbe fuori dal giro **per
        sempre, in silenzio**.
      - **La stessa non esce due notti di fila nemmeno a cavallo di due
        giri**: se il giro nuovo ripartirebbe da quella di ieri si cambia
        seme e si rifà (capita una volta su N). Su un pannello «non è
        cambiato» e «è fermo» si somigliano troppo.
      - **`silenzio_giro_resta` in `/api/pannello`**, e in testa a `/pannello`
        «nel giro ne restano N» (-1 = nessuna immagine a schermo, cioè di
        giorno): una notte sola non distingue un giro da un sorteggio
        fortunato, e un numero che scende di uno a notte — per poi tornare al
        totale — lo dice al primo sguardo. È la stessa ragione per cui esiste
        `marea_tab`.
      - **...ma quei due campi vivono solo finché l'immagine è a schermo**, e
        alle sette si azzerano: di giorno non c'era modo di sapere cosa aveva
        mostrato la notte né a che punto fosse il giro, che sta in NVS e
        nessuno espone. Da `v80` l'ingresso in fascia lascia una riga nel
        **diario** (`silenzio_immagine`, `<nome>: nel giro ne restano N su T`),
        che è l'unica traccia leggibile a distanza di settimane — il posto
        giusto, perché il diario esiste per dire **quando**. Una riga a notte,
        più una per ogni rientro chiesto a mano, col tetto per tipo di
        `app_evento()`. **Il totale accanto al numero non è un di più**: «ne
        restano 12» riletto fra un mese non dice niente se nel frattempo le
        immagini sulla card sono diventate quaranta.
      - **Perché `immagineDelGiro()` ha due `int*` invece di una struct di
        esito**, che sarebbe più pulita: Arduino **genera i prototipi delle
        funzioni del `.ino` e li mette in cima al file**, quindi un tipo
        definito accanto alla funzione non esiste ancora quando il prototipo lo
        nomina — `'GiroEsito' has not been declared`, su una riga che non si è
        scritta. Una struct andrebbe dichiarata in testa al file o in un
        header, cioè lontano da dove serve. Vale per qualunque funzione nuova
        di questo sketch che prenda o torni un tipo proprio.
      - **Provato fuori dalla scheda** con `python tools/giro_simula.py
        [--host <ip>]`, che rifà l'algoritmo riga per riga e verifica le nove
        proprietà sui nomi veri: il giro completo senza ripetizioni, l'ordine
        diverso ad ogni giro, nessuna ripetizione a cavallo, l'immagine
        aggiunta, quella cancellata, il caso di una sola immagine sulla card e
        la scrittura NVS una per notte. **Su hardware "non si ripete" si
        verifica in diciassette notti**, e un difetto si vedrebbe come «mi
        sembra che si ripeta» — cioè come il difetto di prima.
  - **BOOT breve scorre anche le pagine escluse dalla rotazione.** Il tasto è
    la via di governo quando la rete è giù: non deve dipendere da come è
    configurata la rotazione.
- **Le pagine di prova del bring-up (geometria, formato, contatore, foto in
  flash) sono state tolte** in `v4`, con `foto_prova.h`. Servivano a distinguere
  un guasto del pannello da uno della radio; quella funzione la copre ora la
  pagina messaggio, che si vede o non si vede allo stesso modo — e in più dice
  qualcosa di utile quando funziona.
- **Il messaggio sta in due posti con due ruoli diversi** (`messages.*`), e non
  è la stessa informazione duplicata: in **NVS** il messaggio *attivo adesso*
  (~200 byte), perché è quello che sta sul pannello e deve tornare identico
  dopo un riavvio **anche con la card tolta**; su **SD**
  (`/messaggi/archivio.csv`) l'*archivio*, per riusare i messaggi ricorrenti
  senza consumare cicli di erase della NVS per tenere uno storico.
  - **Il testo va disegnato con `U8g2_for_Adafruit_GFX`** (dipendenza nuova da
    `v4`): i font Adafruit GFX sono ASCII puro e in italiano "perché"
    diventerebbe "perch?". U8g2 disegna UTF-8 sullo stesso canvas di GxEPD2,
    quindi le due strade convivono — font Adafruit per i numeroni della pagina
    nodi, U8g2 dove serve l'accento.
  - **Il corpo si sceglie da solo** provando 24/18/14/12/10 pt e tenendo il
    primo che entra nell'area, a capo compresi: un messaggio corto deve
    leggersi da lontano, uno lungo deve starci, e non c'è un corpo che faccia
    tutte e due le cose.
  - **Solo un messaggio `urgente` scavalca la pagina corrente.** Uno normale si
    vede alla prossima rotazione o andandoci a mano: se ogni bigliettino
    togliesse dallo schermo la pagina dei nodi, il pannello smetterebbe di
    essere quello per cui l'hub esiste.
  - Il pulsante **"manda al pannello" è esplicito apposta**: aggiornare mentre
    si scrive costerebbe un refresh da 2,2 s per carattere.
- **Un errore che il server gestisce non è un errore che l'utente vede**: in
  mezzo c'è un client che può ingoiarlo. Su `/pannello` il pulsante "Aggiungi"
  faceva `.then(r => r.json())` senza guardare `r.ok`, quindi il `507 non c'è
  più posto nell'elenco` — perfettamente corretto lato scheda — mandava la
  promise in eccezione e **il pulsante non faceva niente, in silenzio**. Con
  gli slot esauriti (erano 8 su 8) il sintomo era "la pagina è difficile da
  usare", che punta lontanissimo dalla causa. Da `v12` c'è `postJson()`, che
  mostra il testo della risposta. Vale per ogni `fetch` di questo repo: se non
  si guarda `r.ok`, il messaggio d'errore scritto con cura non arriva a
  nessuno.

- **Un byte che non è UTF-8 rende non parsabile l'INTERA risposta JSON**, ed è
  la stessa trappola del `NAN` emesso come `"nan"` su `EnvNode_C3`: la pagina
  resta vuota per colpa di un solo campo, e il guasto non somiglia alla causa.
  Trovato il 2026-08-28 mandando un messaggio da un client che parlava CP1252:
  un `0xF9` (la `ù`) è finito nell'archivio sulla card e `/api/messaggio` non
  si è più parsato — con dentro anche il messaggio *attivo*, che era sano.
  - **Si para in due punti, e servono entrambi.** All'ingresso
    (`handleApiMessaggioSet`) un testo non UTF-8 valido viene rifiutato con
    400, così non entra in NVS né nell'archivio, dove resterebbe per sempre.
    In uscita `appendJsonString()` sostituisce con `?` ogni sequenza malformata:
    è la rete per quello che è **già** stato scritto, e per i nomi dei nodi, che
    arrivano dalla radio e nessuno ha validato.
  - Il fatto che a corrompersi sia stato l'archivio e non il messaggio attivo è
    la parte istruttiva: **un dato vecchio e sbagliato in un elenco può togliere
    dallo schermo un dato nuovo e giusto**, perché il JSON è una risposta sola.
- **Le pagine immagine leggono `/images/<nome>.bin` dalla card** (da `v6`,
  2026-08-28), con il formato che `www/dither.html` produce dal 2026-08-21:
  400×300 a 1 bit, 50 byte per riga, **15.000 byte esatti**, bit a 1 = bianco.
  A bordo non si converte niente — nessun decoder JPEG/PNG, nessun dithering:
  quello lo ha fatto il browser, ed è tutto il motivo per cui la catena è fatta
  così.
  - **La lunghezza si controlla quando si carica, non quando si disegna.** Un
    file di dimensione diversa viene rifiutato con 400 **e cancellato dalla
    card**: scoperto al momento di disegnarlo si vedrebbe come una pagina
    sbilenca, che somiglia a un guasto del pannello invece che a un upload
    sbagliato. Provato il 2026-08-28 con un file da 9000 byte.
  - **Il buffer da 15 kB si prende e si rilascia ad ogni disegno** invece di
    tenerlo sempre: una pagina immagine può non esserci mai, e 15 kB fissi
    sarebbero il 6% della RAM tolti a chi lavora sempre.
  - **Se l'immagine manca, il pannello lo scrive.** Il percorso d'errore
    disegna "immagine non disponibile" con il path e, se il file c'è ma è
    storto, quanti byte ha: una pagina che resta com'era somiglia a un display
    rotto, e il log di boot di questa scheda non è leggibile via USB.
  - **Eliminare un'immagine NON toglie le pagine che la usano**, di proposito:
    l'utente può ricaricare lo stesso nome un minuto dopo, e ritrovarsi la
    pagina sparita senza averlo chiesto sarebbe peggio di vedere l'avviso.
  - **L'anteprima nel browser è 1:1 per costruzione**: la pagina `/pannello`
    scarica gli **stessi** 15.000 byte da `/api/immagini/scarica` e li
    ridisegna su canvas con lo stesso `unpack()` di `dither.html`. Non è una
    simulazione del pannello, è il suo contenuto. (L'anteprima di quello che
    l'hub sta disegnando *adesso* è un'altra cosa, e da `v22` si fa: è
    `GET /api/pannello/anteprima`, più sotto.)
  - **Nella galleria le anteprime sono miniature da 600 byte**
    (`GET /api/immagini/mini`, 80×60, la stessa immagine sottocampionata 5×):
    dodici anteprime piene sarebbero 180 kB su un web server **sincrono**, cioè
    altrettanto tempo in cui l'hub non preleva i DATA dei nodi dal driver, che
    ne tiene uno solo. Con le miniature sono 7,2 kB.
    - **Si calcolano ad ogni richiesta invece di tenerle sulla card**: sono
      pochi ms di lettura, mentre una miniatura salvata sarebbe un secondo file
      da creare, cancellare e tenere allineato all'originale — tre modi in più
      di andare fuori sincrono per risparmiare una cosa che non costa.
- **`www/dither.html` manda direttamente alla scheda** (pulsante "Manda
  all'hub"): POST su `/api/immagini`. La pagina gira come **file locale**, quindi
  quel POST è cross-origin e l'hub monta il `CorsMiddleware` come `EnvNode_C3`
  — con `collectAllHeaders()`, senza il quale il middleware non vedrebbe mai
  l'header `Origin` e il preflight OPTIONS finirebbe sul 404 di default.
  L'autenticazione va nell'header `Authorization` scritto a mano: con origin
  `*` il browser non può usare le credenziali salvate.
- **`/immagini` e' `www/dither.html` servita dalla scheda** (da `v8`,
  2026-08-28): ritaglio, zoom, rotazione, luminosita', gamma e quattro
  algoritmi di dithering (Floyd-Steinberg, Atkinson, Bayer 8x8, soglia secca),
  con l'anteprima di come verra' davvero e il pulsante che manda il `.bin`
  all'hub. Il lavoro pesante resta nel browser: la scheda riceve 15.000 byte
  gia' impacchettati e non converte niente.
  - **La pagina NON e' una seconda copia**: `dither_page.h` (~31 kB in PROGMEM)
    si **rigenera** da `www/dither.html` con `python www/gen_page.py`, da
    rilanciare dopo ogni modifica e prima di ricompilare. Due copie a mano
    divergerebbero al primo ritocco, e la differenza si vedrebbe solo
    confrontando la pagina della scheda con quella aperta sul PC — cioe' quasi
    mai. Il file generato e' versionato apposta: chi clona compila senza
    eseguire niente.
  - **La stessa pagina vive in due modi** e cambia solo come manda il file:
    servita dalla scheda usa una richiesta **relativa e same-origin** (le
    credenziali le rimette il browser, quindi la riga con host e password si
    nasconde da sola); aperta da `file://` fa una richiesta **cross-origin**
    verso l'IP dell'hub con `Authorization` scritto a mano, perche' con origin
    `*` il browser non manda le credenziali salvate. E' `SERVITA_DA_SCHEDA`,
    una riga di JavaScript.
- **Le pagine dell'interfaccia si sostituiscono dalla card** (da `v18`): `/`,
  `/pannello`, `/immagini`, `/api` e — da `v52` — `/analisi` servono il file
  `/www/<nome>.html` se c'è, altrimenti quello nel firmware. Sono le cinque voci
  di `PAGINE_SOST` in `web_ui.cpp`. Si gestisce da **`/pagine`**.
  - **Il motivo non è lo spazio**: le cinque pagine pesano 74 kB su una
    partizione che alla `v18` era piena al 41 %, e toglierle l'avrebbe portata
    al 39 % (alla `v58` si sta al **44 %**: 1.499.550 byte su 3.342.336, RAM
    globale 23 %). Il motivo è
    **iterare senza OTA** — il 2026-08-30 sono serviti *cinque* aggiornamenti
    per dettagli grafici, e ogni riavvio si porta dietro il suo corredo (il
    pannello torna alla pagina dei nodi, i contatori si azzerano).
  - **Il fallback nel firmware resta sempre**, e per questo non si libera
    flash: è il prezzo, ed è quello giusto. Con tutto solo sulla card, una
    microSD che non monta significherebbe **nessuna interfaccia** e l'unico
    rientro sarebbe andare fisicamente alla scheda.
  - **`/pagine`, `/update` e gli upload NON sono sostituibili**, ed è la stessa
    regola della dashboard: una via di rientro che dipende da ciò da cui si
    sta rientrando non è una via di rientro.
  - **Il nome non arriva mai dalla rete come pezzo di path**: si cerca in una
    whitelist (`PAGINE_SOST`) e si usa la voce trovata. Niente path traversal
    da parare, e sulla card non finiscono file che nessuno serve.
  - **L'upload registra con quale firmware** la pagina è stata caricata
    (`/www/caricate.csv`), e `/pagine` avvisa quando quella versione non è più
    quella che gira. È il rischio nuovo che ci si prende spostando le pagine:
    prima firmware e pagine erano la stessa cosa e non potevano divergere.

- **La tabella delle rotte è una sola, e viene usata due volte** (da `v18`):
  da lì si registrano gli handler **e** si genera `/api/elenco`, che documenta
  l'interfaccia a chi si scrive le proprie pagine (impaginato su `/api`).
  - È ciò che permette alla pagina `/api` di stare sulla card **senza
    diventare bugiarda**: sulla card c'è solo l'impaginazione, i fatti li
    chiede al firmware ad ogni caricamento. Una rotta nuova compare nella
    documentazione perché è stata **registrata**, non perché qualcuno si è
    ricordato di scriverla.
  - È la stessa disciplina di `drawOra()` sul pannello: una funzione sola,
    perché due disegni dello stesso dato finirebbero per differire.
  - Le rotte con upload multipart vogliono due callback e non entrano nella
    forma della tabella: stanno lì con `handler == nullptr`, documentate, e si
    registrano a mano subito sotto.

- **Tutte le pagine portano lo STESSO piede di navigazione**: `/` &middot;
  `/pannello` &middot; `/analisi` &middot; `/immagini` &middot; `/pagine` &middot;
  `/api` &middot;
  `/update` (`/analisi` aggiunta in `v52`; aggiornato in `v19`; prima c'era `/dashboard-upload`, che resta
  funzionante ma non è più la via consigliata — `/pagine` fa la stessa cosa per
  tutte le pagine). Vale anche per la dashboard sulla card e per la pagina
  `/update`, che sta in `net_ota.cpp`: sono **nove** pagine da toccare insieme —
  cinque in PROGMEM dentro `web_ui.cpp`, una in `net_ota.cpp` e le tre in
  `www/` — ed è il prezzo di non avere un template condiviso. Il conto lo fa
  `python tools/controlla_piedi.py`, che le elenca una per una. Non e' pignoleria
  estetica: `/` puo' essere sostituita da una dashboard personalizzata sulla
  card, e se quella non mette i link — o e' rotta — le altre pagine
  resterebbero raggiungibili solo digitando l'URL a memoria. Con il piede
  uniforme si continua a girare partendo da una qualunque.
- **La pagina GRAFICO** (da `v14`): la temperatura dei nodi nelle ultime 24 h,
  a piena pagina. E' un tipo di pagina come gli altri — si aggiunge, si toglie,
  entra nella rotazione.
  - **A piena pagina, e da `v59` ANCHE dentro il blocco del nodo.** Fino alla
    `v58` qui c'era un divieto: «una sparkline da 180x18 accanto ai numeri
    sarebbe un ornamento». Il divieto e' caduto, e vale la pena sapere perche',
    perche' non e' un cambio di gusto: **tolti il piede e la barra del giorno,
    alla curva del blocco restano 340x40 px** — 7 px per ogni mezz'ora, cioe'
    la stessa risoluzione orizzontale della pagina intera, che di px ne ha 344.
    A 180x18 il divieto era giusto; a 340x40 la stessa regola dice il
    contrario.
  - **Le due pagine non sono doppioni**: quella intera sovrappone fino a tre
    nodi sulla STESSA scala (per confrontarli fra loro), quella del blocco da a
    ogni nodo la SUA (per vedere la sua giornata). Una giornata di mezzo grado,
    sulla scala condivisa con un nodo che ne fa dieci, e' una riga piatta.
  - **Anello separato da quello del trend**: 48 slot da 30 minuti (24 h) contro
    20 slot da 10 minuti (3 h). Tenere la risoluzione fine per un giorno intero
    costerebbe dodici volte la memoria per una curva che a 344 px non potrebbe
    comunque mostrarla. **Niente timestamp per slot**: l'indice E' il tempo
    (`ts / 1800 % 48`), il che costa 101 byte per nodo invece di 288 — ma
    obbliga a **svuotare le celle scavalcate** quando si cambia slot, o dopo un
    giro dell'anello si leggerebbero i valori di ieri come se fossero di oggi.
  - **Lo storico si ricostruisce dai CSV** insieme a quello del trend, con la
    coda alzata da 64 a 128 kB: verificato sull'hardware il 2026-08-30, subito
    dopo l'OTA **48/48 mezz'ore per entrambi i nodi**, cioe' il grafico e' pieno
    al riavvio invece di impiegare un giorno a formarsi.
  - **Un buco non si attraversa con una retta**: un segmento sopra un'ora senza
    dati direbbe che la temperatura e' passata di li', che nessuno ha misurato.
    La linea si interrompe.
  - **Le curve si distinguono per tratto** (piena, tratteggiata, punteggiata),
    non per colore: su 1 bit e' l'unica differenza che sopravvive. Oltre tre
    nodi non si disegna: il bianco e nero non ha altri tratti leggibili.
  - **L'asse dei tempi porta l'ORA vera**, non "-24h/-12h/ora": un istante resta
    vero anche quando il pannello non si ridisegna da un pezzo. Stessa ragione
    per cui la pagina nodi mostra l'ora dell'ultimo pacchetto.
  - Si ridisegna **ogni mezz'ora**, cioe' quando entra un campione nuovo:
    ridisegnare piu' spesso mostrerebbe la stessa curva al prezzo di un refresh
    completo. Serve perche' con il grafico come unica pagina attiva la rotazione
    non scatta mai. Misurato: **2567 ms** (2,2 s di refresh completo piu' ~370
    ms di curve).
  - **`temp_campioni` in `/api/nodi`** dice quanti dei 48 slot hanno un
    campione. Senza, "la pagina e' comparsa" e "la pagina mostra qualcosa"
    sarebbero indistinguibili da remoto: il pannello non si puo' guardare da
    fuori.
  - **`delta_t_1h`, `delta_t_2h`, `delta_t_3h`** (da `v58`): le variazioni della
    temperatura che il pannello scrive nel blocco del nodo, dalla stessa
    `remote_temp_delta()` — se un giorno i numeri sul vetro e quelli nel browser
    non coincidessero, sarebbe un guasto vero e non una formula diversa nei due
    posti. Sono **`null` e non zero** quando un capo della finestra manca: uno
    zero direbbe "non e' cambiata", che e' un'altra cosa. La dashboard li mostra
    nella card del nodo (`variazioniTemp()` in `www/dashboard.html`).

- **La pagina DETTAGLIO** (`PT_DETTAGLIO`, da `v23`): tutto quello che si sa di
  **un** nodo, una riga per valore, etichetta a sinistra e numero incolonnato a
  destra. Si aggiunge con `POST /api/pannello/aggiungi?tipo=dettaglio&param=NODO`.
  - **Nasce da un difetto della pagina nodi**: i valori derivati (rugiada,
    min/max, percepiti, acqua nell'aria) erano finiti tutti nel blocco comodo,
    e **otto numeri in 116 px non si leggono da tre metri** — si decifrano da
    vicino, uno per volta. In `v24` quella riga è stata tolta e i valori sono passati qui,
    dove ci sono 300 px per incolonnarli. È la regola già scritta per la fascia
    del messaggio e per il grafico: su e-ink il tempo è la dimensione in più.
  - **Rifatta in `v60` (2026-09-07), e la domanda era una sola**: *che cosa può
    dire di un nodo, che la pagina nodi non può dire?* Fino alla `v59` era un
    elenco di righe etichetta/valore — una tabella, non una pagina — e da quando
    la pagina nodi ha il grafico mostrava **meno** cose di quella principale.
    Le tre risposte sono le tre fasce del layout nuovo:
    1. **la fiducia** (riga in alto): ora dell'ultimo pacchetto, cadenza
       appresa, persi, batteria, riavvii. Dalla `v59`, tolto il piede, sul
       vetro non c'era **un solo numero** che dicesse se un nodo sta bene — e
       l'ora dell'ultimo pacchetto è ciò che distingue una curva ferma perché
       fa caldo da una ferma perché il nodo tace. **Uno zero non si scrive**:
       se non ci sono persi, quella voce non esiste.
    2. **il significato** (riga sotto i numeri): rugiada, percepiti, acqua
       nell'aria, su UNA riga e non tre — in colonna erano la tabella di prima.
       Sotto i 20 gradi l'humidex non esiste e il suo posto lo prende l'acqua.
    3. **la giornata**: la stessa curva della pagina nodi ma alta **98 px
       invece di 40**, con il **cerchietto vuoto** sul minimo e sul massimo e
       la loro **ora** sotto l'asse. È l'informazione che una curva alta può
       portare e una bassa no: non solo quanto ha fatto, ma quando. Il
       cerchietto è vuoto perché quello pieno è «adesso»: due segni uguali per
       due cose diverse si leggono male.
    - **In fondo, la frase della previsione**, che sul pannello non compariva
      da nessuna parte: la pagina nodi ha la freccia e il numero, che dicono
      quanto si muove il barometro, non che tempo farà. Accanto, il trend a
      parole.
    - **Se il nodo tace, lì non va la previsione ma da quanto tace**: una
      previsione calcolata su numeri di tre ore fa non è una previsione.
    - I numeri grandi stanno **negli stessi posti della pagina nodi** (stessa
      icona, stesso allineamento, solo più grandi): chi passa da una pagina
      all'altra deve ritrovarli, non cercarli.
    - Le variazioni a 1-2-3 h **non ci sono più**: le dice la pagina nodi, e qui
      la curva le mostra per esteso.
  - **Il nodo si indica per NOME, non per indice**: gli indici si spostano
    quando un nodo viene dimenticato, e la pagina mostrerebbe un altro nodo
    senza dirlo. Stessa ragione per cui i timer del ritardo si tengono per MAC.
  - **Le grandezze derivate stanno in `meteo_calc.h`** — rugiada
    (Magnus-Tetens), umidità assoluta in g/m³, humidex — header-only e puro come
    `forecast.h`. **Si calcolano sull'hub e non sul nodo** perché si ricavano da
    T e RH, che il nodo trasmette già: calcolarle a bordo vorrebbe dire spedire
    numeri derivati al posto delle misure, e un errore di formula finirebbe
    dentro lo storico su card **per sempre**, mentre così bastano i CSV di ieri
    per rifare i conti. È la stessa ragione per cui la pressione viaggia grezza.
  - **In `/api/nodi` il campo si chiama `humidex`, non `percepiti`** (rinominato
    in `v74`, 2026-09-10). Il nome vecchio era già preso nella dashboard, dove
    «percepiti» è la `apparent_temperature` di Open-Meteo (`cielo.cpp`): un
    altro indice, per di più riferito all'aria di **fuori**. Il 2026-09-10 i due
    numeri erano 32,1 e 22,2 nella stessa pagina, e il sospetto ragionevole è
    stato «il dato dei nodi è vecchio» — non lo era: ricalcolato dà 32,05, e a
    cinque minuti si muoveva col DATA nuovo. **L'humidex non è una
    temperatura**: è la scala canadese del disagio, e a 25,3 °C con il 68 % vale
    davvero 32. Sul pannello il problema non c'era mai stato, perché lì la voce
    si chiama «si sentono». Il rename tocca anche `tools/pannello_mock.py`, che
    legge quel campo per riprodurre la pagina dettaglio: cambiarli separati fa
    fallire il confronto pixel per pixel senza che ci sia un guasto.
  - **Una riga che non c'è dice qualcosa**: sotto i 20 gradi l'humidex non
    esiste e la riga **non compare affatto**, invece di mostrare un numero senza
    significato. Un valore non finito si disegna `--`, mai zero.
  - **L'unità viaggia separata dal valore**: va in corpo più piccolo e, quando
    sono gradi, con il cerchietto disegnato (`drawGrado()`) al posto della
    lettera — i font Adafruit GFX sono ASCII puro e il grado non ce l'hanno.
    Scriverlo come `" C"` era l'unico punto in cui un'unità non somigliava a sé
    stessa.
  - **`drawFila()` mette in fila i pezzi che ci stanno e si ferma al primo che
    non entra**, e **l'ordine dell'array È la priorità**: quello che si perde è
    l'ultimo, mai il contrario. Serve perché il numero di voci cambia da solo —
    l'humidex sparisce sotto i 20 gradi, il delta a 3 ore manca finché lo
    storico non è pieno, un nodo senza pressione non ne ha affatto. Una riga
    scritta a lunghezza fissa era destinata a sovrapporsi in qualche
    combinazione, ed è successo davvero: `3h +1,percepiti 32`.
  - **Le icone** (`icone.h`, da `v24`) sono generate da `tools/icone.py`, che le
    **mostra a schermo prima di generarle**: a 14-20 px e 1 bit si vede la
    silhouette, non il dettaglio, quindi quelle che funzionano sono pochissime e
    l'unico modo di accorgersene è guardarle — non immaginarsele.

- **Il mock ha imparato la riga del cielo con un mese di ritardo** (2026-10-05).
  La riga esiste dalla `v68`; `tools/pannello_mock.py` non la conosceva, quindi
  calcolava i blocchi **24 px piu' alti** e `--valida` dava **12 % di pixel
  diversi**. Non un'etichetta fuori posto: un layout sfalsato sbaglia tutto, e
  nel diff ogni elemento appare **sdoppiato in verticale** — e' quello il
  segnale che dice "altezza", non "disegno". Nel frattempo il file era stato
  toccato due volte (`v72`, `v74`) senza che nessuno rilanciasse `--valida`:
  **lo strumento era fermo mentre sembrava vivo**, ed e' il modo peggiore in
  cui un verificatore si rompe.
  - **Una riga nuova sul pannello va aggiunta ANCHE al mock, il giorno stesso.**
    E' la quarta regola in cima a quel file, e l'unica costata piu' di un pixel.
  - **Resta fuori una cifra, per costruzione**: `/api/nodi` espone due decimali
    ma quella che il pannello mostra la decide la **terza**. La scheda formatta
    un `float` vero; il mock riparte da `"23.55"`, che come float32 vale
    23,549999 — se il valore della scheda era 23,5505 lei scrive `23,6` e lui
    `23,5`. Sono ~160 pixel, capita a ogni paio di validazioni, e **nessuno dei
    due ha sbagliato**. `valida()` non lo tollera in silenzio — maschererebbe un
    difetto vero proprio li' — ma lo **prova**: rende di nuovo la scena con
    l'altra resa possibile e, se torna a zero, dichiara quale valore era al
    limite. Se non torna a zero, il conto resta quello che era: provato
    introducendo apposta uno spostamento da **un pixel**, che infatti continua a
    essere segnalato (uscita 1).
  - Tre casi di prova nuovi (`cielo`, `cielo_cambia`, `cielo_pieno`) coprono i
    due rami della riga — una icona, e due con la freccia quando il tempo cambia
    entro tre ore — piu' il peggiore per la larghezza: `SD NON MONTATA` accanto
    a due icone e alla parola `temporale`.

- **La previsione VERA, e perché non la fa il barometro** (`cielo.*`, `v67`-`v68`,
  2026-09-09). Sul pannello e nella dashboard c'è un'icona del cielo — sole,
  nuvole, pioggia, temporale — e **non è dedotta dalla pressione**: la porta
  Open-Meteo.
  - **Il motivo è misurato, non estetico**: questa stazione misura tre numeri e
    non ha nessun sensore che guardi il cielo. La previsione di `forecast.h` è
    il trend del barometro, e l'8-9 settembre 2026 su 819 casi **non batte la
    persistenza**: azzecca il segno di come si muove la pressione, non che
    tempo farà. Un'icona con la pioggia mentre fuori c'è il sole è l'errore più
    visibile che un pannello possa fare, ed è quello da cui non si riprende.
  - **HTTP semplice, nessuna chiave, ~1,5 kB**: misurato **137 ms** dalla
    scheda. La posizione si manda con **due decimali** (~1 km): al meteo basta,
    e la richiesta viaggia in chiaro.
  - **Sette classi e non 28 codici WMO**: a 1 bit e 20 px si vede la
    silhouette, e «pioviggine leggera» contro «pioggia moderata» sarebbe la
    stessa macchia nera. Sul web invece il codice grezzo c'è tutto — ridurre è
    una scelta del pannello, non del dato.
  - **La regola della dipendenza esterna, applicata**: il dato **scade a 90
    minuti** e allora l'icona sparisce e il web dice perché. Mai mostrare il
    cielo di un'ora fa come se fosse quello di adesso. Un tentativo fallito non
    spegne un dato ancora fresco: a spegnerlo è la scadenza, che è l'unica cosa
    capace di distinguere «vecchio» da «andato male una volta».
  - **Non si tenta a rete giù né senza posizione**: sarebbero errori ad ogni
    giro, e il contatore delle fallite direbbe che non va il *servizio*. Visto
    subito: appena accesa la scheda diceva già «1 fallita».
  - **Il timeout è 2,5 s ed è la cosa delicata**: il `loop()` è sincrono, e
    mentre si aspetta il server i DATA dei nodi non vengono prelevati dal
    driver, che ne tiene **uno solo**. La richiesta ha una **fase sua**
    (`loop_max_dove="cielo"`) e la durata dell'ultima sta in `/api/cielo`: un
    servizio diventato lento si deve vedere, non nascondere.
  - **E quel tetto non copriva il DNS, che è l'unico pezzo senza** (`v77`,
    2026-09-19). `setConnectTimeout()`/`setTimeout()` valgono per connessione e
    lettura; la risoluzione del nome passa da `getaddrinfo()` di lwIP, che
    **riprova da sé** e non prende timeout. Misurato con la rete di casa giù la
    sera del 18/09: `loop_max_ms` **9503** in fase `cielo`, quasi il doppio dei
    5 s che questo file credeva di poter costare al massimo.
    - **L'indirizzo si risolve UNA VOLTA e si tiene** (`s_ip`): dal secondo
      tentativo in poi si connette per IP e il DNS esce dal giro del `loop()`.
      Si butta quando il connect fallisce o quando `GET` torna un codice
      **negativo** (errore di trasporto, non una risposta): un CDN cambia IP, e
      restare appesi a quello di ieri sarebbe un guasto permanente che si
      ripara solo riavviando. Un 4xx/5xx invece è una risposta vera e l'IP
      resta buono.
    - **L'host si dichiara per NOME anche connettendosi per IP**, e non è un
      dettaglio: provato il 19/09 contro il server vero, `Host: 94.130.142.35`
      risponde **404 nginx**, `Host: api.open-meteo.com` risponde 200. Funziona
      perché `HTTPClient::connect()` trova il client già connesso e lo usa
      com'è (`HTTPClient.cpp:1074`), quindi il nome serve solo all'intestazione.
    - **La durata si scrive anche quando il tentativo FALLISCE.** Fino alla
      `v76` `ultimaDurataMs` si aggiornava solo in fondo al percorso riuscito:
      `/api/cielo` mostrava per sempre l'ultimo tempo **buono** mentre il loop
      restava fermo, e l'episodio si vedeva solo di rimbalzo in `loop_max_ms`,
      che però non dice **quante volte** è successo. La richiesta che si pianta
      è esattamente quella la cui durata interessa.
    - **Dopo tre errori di fila l'attesa raddoppia** (5 → 10 → 20 minuti, e
      torna a 5 al primo successo): un'interruzione di rete dura ore, e
      insistere ogni 5 minuti vuol dire un timeout di connessione — cioè un
      buco nel prelievo dei DATA — dodici volte l'ora per tutta la durata del
      guasto. Il tetto sta **sotto** i 90 minuti di scadenza del dato, così
      quando la rete torna l'icona si riprende prima di sparire dal pannello.
  - **Sul pannello: due icone quando il tempo cambia entro tre ore**, una sola
    quando non cambia — ed è la seconda a valere i 24 px che la riga costa. Un
    pannello che dice «sereno» mentre fra due ore piove non serve a decidere se
    uscire, che è la cosa per cui lo si guarda. **Tre ore come il trend del
    barometro**, apposta: le due previsioni parlano dello stesso futuro.
    - **La riga la divide con la pillola d'allarme** invece di prendersene una
      sua: due strisce da 24 px porterebbero i blocchi sotto `NODI_H_GRAFICO`,
      cioè farebbero sparire la curva delle 24 h per un avviso che quasi mai
      c'è.
    - **Sì, rimette 24 px di quelli che la `v59` aveva tolto col piede.** La
      differenza è cosa c'è scritto: il piede diceva IP e spazio libero, che
      non cambiano mai; qui c'è l'unica cosa sul pannello che il barometro di
      casa non sa dire.
    - **La classe entra in `firmaStato()`**, non fra i valori: quando cambia,
      cambia anche l'altezza dei blocchi. Ci va la **classe** e non il codice
      WMO — due codici che disegnano la stessa icona sarebbero refresh da 2,2 s
      per niente.
  - **E il confronto si registra** (`/cielo/AAAA-MM.csv`, `GET
    /api/cielo/registro`): una riga l'ora con la nostra previsione, quella del
    servizio e **che tempo faceva in quel momento**. È la parte interessante
    della voce 7 del backlog: mostrare un'icona presa da internet non insegna
    niente, affiancarla alla propria previsione trasforma «la mia regola vale
    qualcosa?» in una domanda con una risposta numerica. Il file va cominciato
    adesso proprio perché la risposta arriverà fra settimane.
    - **Si allinea all'ora tonda**, non a un timer da 3600 s: dopo un OTA un
      timer ripartirebbe da lì e le righe non starebbero più sulla stessa
      griglia — cioè la colonna «cosa è successo tre ore dopo» andrebbe cercata
      a tolleranza invece che per costruzione.
    - **Un fallimento di scrittura NON entra nelle `scritture_fallite` di
      `/api/salute`**: là il conto che regge è `pacchetti == righe + scartati +
      fallite`, e una riga che non viene da un pacchetto lo sbilancerebbe.
  - **Nella dashboard c'è la sezione «Previsione»**: cielo adesso e fra tre
    ore, striscia delle 12 ore, tre giorni, vento/raffiche/umidità, stato del
    servizio (prese, fallite, ms, byte) e i campi per la posizione. Le icone
    sono **SVG inline**, non emoji: le emoji cambiano faccia su ogni sistema,
    mentre qui servono le stesse sette silhouette del pannello.
    - Accanto c'è **la nostra previsione barometrica**, apposta: non dicono la
      stessa cosa, e vederle vicine è il modo di non confonderle mai più.

- **`GET /api/salute` fa i controlli incrociati da sola** (da `v13`). Il
  controllo che vale e' **`pacchetti ricevuti == righe scritte + scartati per
  orario + scritture fallite`**, e regge perche' `remote_nodes` incrementa
  `pacchetti` e chiama la callback nello **stesso punto**: ad ogni pacchetto
  contato corrisponde esattamente un tentativo di scrittura, che finisce in uno
  dei tre contatori. Sono numeri tenuti da moduli che non si conoscono fra loro
  — `remote_nodes`, `sd_logger` e lo sketch — quindi **se non tornano, il guasto
  sta fra la radio e la card**, il tratto che nessun altro contatore guarda.
  - Perche' esiste: quella verifica si faceva a mano leggendo `/api/stato` e
    `/api/nodi` e sommando a occhio. Una diagnosi che serve davvero e che
    richiede una persona non viene fatta quasi mai.
  - **I contatori degli scarti sono la parte necessaria**, non un di piu': senza
    di loro "pacchetti diversi da righe" non distingue una perdita reale da uno
    scarto voluto (i DATA arrivati prima del primo sync NTP), e un controllo che
    si allarma da solo non lo guarda piu' nessuno.

- **Un invio troncato si racconta, e non allarma da solo** (da `v74`,
  2026-09-10). `streamFileLimitato()` taglia un invio quando il client smette di
  prendere i dati (vedi `docs/Trappole-Hardware.md`): fin qui il fatto finiva in
  un contatore da avvio, e bastava **uno** per tenere `/api/salute` in
  `attenzione` fino al riavvio successivo.
  - **Il caso che l'ha mostrato**: il 2026-09-10 alle 12:00:31 un solo taglio —
    `loop_max_ms` 20792 su `web`, cioè `INVIO_BUDGET_MS` più il resto del giro.
    Danno reale nessuno (393 pacchetti = 393 righe, `seq` consecutivi a cavallo,
    CSV senza buchi), ma per stabilirlo sono serviti quattro endpoint e il
    sorgente, perché il messaggio non diceva **né quando né quale file**.
  - **Adesso**: `invio_troncato` nel diario con il file, il perché e `inviati di
    totale` byte — che è il numero che dice se il client si è fermato subito o
    quasi in fondo — più `invii_ultima_ora`, `invio_ultimo_ora` e
    `invio_ultimo_cosa` in `/api/salute`.
  - **L'attenzione si alza sul RIPETERSI, non sul primo**: tre nella stessa ora
    (`INVII_SOGLIA_ORA`, finestra `INVIO_FINESTRA_MS`). Un telefono che si
    addormenta mentre scarica i 66 kB della dashboard produce un taglio isolato,
    e un allarme che non lo distingue da un client rotto che ritenta insegna a
    ignorare l'unico posto che dovrebbe dire se le cose vanno.
  - **La riga passa da `app_evento()`, non da `sd_log_evento()`**: così prende
    il tetto per tipo (dieci l'ora). Un client rotto ritenta quanto vuole, e
    scrivere dritto sulla card vorrebbe dire lasciargli riempire il diario.
  - **Nella dashboard il dettaglio sta sotto la tile «invii interrotti»** della
    card Hub (`dettaglioInvii()` in `www/dashboard.html`), non nella card «Da
    guardare»: quella compare solo quando c'è qualcosa da guardare, e un taglio
    isolato non lo è. Il contatore secco viene da `/api/stato`, i dettagli da
    `/api/salute` — che la pagina rilegge **un giro su tre**, quindi finché non
    è arrivata resta il sottotitolo generico invece di una riga vuota.
    Attenzione: quella pagina la scheda la serve **dalla card**, quindi va
    ricaricata da `/pagine` dopo ogni modifica al file nel repo — un OTA non
    basta e non serve.

- **`reset_reason` e `boot_count` anche sull'hub** (da `v13`, gia' su
  `MeteoNode_C3` da `v5`). Tutti gli altri contatori vivono in RAM e ripartono
  da zero: e' proprio questo che rende un riavvio **invisibile da remoto**,
  perche' da fuori si vede solo un hub che "ha registrato poco". Il 2026-08-30
  un `uptime` di 0,7 h ha richiesto di incrociare l'ora corrente, quella
  dell'ultimo OTA e i CSV dei nodi per concludere che non era successo niente:
  con questi due campi sarebbe stata una riga. `boot_count` sta in **NVS**,
  perche' deve sopravvivere proprio all'evento che misura.

- **Il tempo di giro si misura anche qui** (da `v45`): `loop_max_ms`,
  `loop_max_dove`, `loop_max_ora`, `loop_lenti` in `/api/stato`, trapiantati da
  `EnvNode_C3`. Serve a distinguere **«si è riavviata»** da **«è rimasta ferma
  dentro una chiamata»**, che nei CSV hanno lo stesso identico aspetto — un
  buco — e che `reset_reason`/`boot_count` da soli non separano.
  - **Il pannello NON entra nel massimo**, ed è deliberato: 2,6 s lì sono
    normali e coprirebbero per sempre tutto il resto. Si misurano le quattro
    fasi che vengono **prima di qualunque disegno** (`web`, `nodi`, `seed`,
    `bottone`), che sono anche tutto ciò che nel `loop()` può bloccare senza
    doverlo; il disegno ha già `epd_ultimo_ms` e il registro dei refresh.
  - La fase `web` **non si misura durante un OTA**: sono decine di secondi
    legittimi. Serve la callback di progresso, che è anche quella che alimenta
    il watchdog.
  - Primo dato reale, 25 s dopo l'accensione: `loop_max_ms 1325`, `dove seed` —
    cioè `seedForecastDaSD()`, la ricostruzione dello storico dai CSV. Una
    volta per accensione, e non è un guasto: adesso però è un numero.

- **Il watchdog del loop è armato** (hub da `v45`, nodo da `v16`). Fino a lì
  `app_reset_reason()` traduceva `WDT_TASK`, `WDT_INT` e `WDT` **senza che
  nessuno potesse produrli**: una diagnosi scritta per un meccanismo che non
  esisteva. Un `loop()` piantato lasciava un pannello e-ink bistabile, nitido e
  non più vero, con tutta la diagnostica irraggiungibile insieme all'hub.
  - **Il baratto va conosciuto**: il core inizializza già il TWDT a 5 s con
    l'idle task di CPU0 iscritto, e il timeout è **uno solo** per tutto il
    TWDT. Portarlo a 60 s allunga anche quella protezione — si accetta, perché
    copre uno scenario in cui la radio è comunque morta, mentre si guadagna la
    protezione del `loop()`. L'idle di CPU0 resta **iscritto**
    (`idle_core_mask`): si allunga, non si spegne.
  - **60 s e non meno**: il caso legittimo più lungo è il budget di invio di un
    file (20 s) più una `write()` bloccata dentro il core (~10 s). Un timeout
    stretto trasformerebbe un download lento in un riavvio.
  - **La `idle_core_mask` si LEGGE dalle macro di `sdkconfig`, non si scrive a
    mano** (`CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0`/`_CPU1`). Passarne una
    sbagliata **disiscrive** gli idle task, togliendo in silenzio una
    protezione che c'era — e le due schede su cui gira lo stesso sketch di
    `MeteoNode_C3` sono configurate diversamente fra loro: sulla XIAO C3
    nessun idle è iscritto, sull'ESP32 classico c'è quello di CPU0. Un numero
    fisso sarebbe stato giusto su una e sbagliato sull'altra, senza nessun
    sintomo fino al giorno in cui serviva.
  - **Durante l'OTA si ALIMENTA, non si sospende** (dalla callback di
    progresso): così resta armato anche lì, e un aggiornamento che si pianta
    davvero viene comunque ripreso.
  - **Sul nodo vale di più**: un hub bloccato perde dati, un nodo bloccato non
    si riaddormenta e svuota una cella da 1500 mAh in **~21 ore** contro i mesi
    che dovrebbe durare — e la rete di sicurezza non aiuta, perché sta *dentro*
    il percorso del sonno. Lì i timeout sono 60 s in veglia e **20 s** nel ciclo
    di risveglio (non 10: il peggio legittimo è ~9 s, fra `PAIRING_MS` e ricerca
    del canale), **disarmato prima di `esp_deep_sleep_start()`**, che non torna.
  - **`wdt_armato` in `/api/stato`**, con avviso in `/api/salute` se è falso:
    un watchdog configurato male e uno giusto sono indistinguibili da fuori
    finché non serve, e il log di boot di questa scheda non è leggibile via USB.
    Prova che il task è **iscritto**, che è la metà che si sbaglia in silenzio.
  - **E l'altra metà si prova fabbricando il guasto**: `POST /api/prova/blocco`
    (da `v49`) blocca il `loop()` apposta senza alimentare il watchdog. Il
    comando si **accoda**, non si esegue nell'handler HTTP, o la risposta non
    partirebbe e il client resterebbe appeso senza sapere se è arrivato. Il
    tetto di 120 s serve al caso in cui la prova **fallisce**: senza, un numero
    sbagliato terrebbe ferma la scheda per ore.
    - **Eseguita il 2026-09-03, e riuscita**: blocco chiesto 90 s, watchdog
      scattato a **~60** (l'ha interrotto), 14 s di boot, **75 s** dal comando
      al ritorno in rete. `reset_reason` **WDT_TASK** e `boot_count` 54 → 55 —
      la prima volta che quella stringa compare da quando esiste il progetto.
      Tutto ciò che sta in NVS è sopravvissuto: registro nodi, pagine,
      impostazioni.
    - Il diario ha registrato **la prova e il suo esito** (`prova_blocco` alle
      13:02:54, `boot WDT_TASK` alle 13:04:10): le due funzioni del Blocco B si
      sono verificate a vicenda.
    - **Se il watchdog non funzionasse** il blocco durerebbe tutti i secondi
      chiesti e il codice scriverebbe `FALLITA` sulla seriale **e nel diario**:
      il risultato negativo non è un silenzio.

- **`GET /api/nodi/serie`** (da `v53`): la serie ORARIA concatenata su piu'
  giorni, **decimata a bordo** in cesti con media/min/max. E' cio' che rende
  possibile un grafico multi-giorno: sette giorni di CSV sono ~160 kB che
  uscirebbero da un server **sincrono** un chunk per volta, e in quel tempo
  l'hub non preleva i DATA dal driver (che ne tiene **uno** per nodo).
  Misurato: 4 giorni, 1015 righe, **395 ms** e **5,6 kB** invece di ~83 kB.
  Tetto di **14 giorni**, perche' ogni giorno e' una lettura dentro un handler.
  Un cesto vuoto e' `null`, mai uno zero.
  - **`v=3` e' la BATTERIA** (da `v75`, 2026-09-10), accanto a T/RH/pressione.
    E' una colonna del CSV e non uno dei tre valori del nodo, e li' **uno zero
    non e' una misura**: vuol dire «questo nodo non la legge» (il nodo a muro,
    che sta alla rete) oppure «campione anteriore al partitore» — il CSV del
    nodo a batteria ha quella colonna vuota fino al 2026-09-09. In entrambi i
    casi diventa un buco, mai zero volt. Decimare la batteria a bordo conta
    ancora piu' che per la temperatura: la cella si guarda su **settimane**, e
    settimane di campioni ogni 300 s sono centinaia di kB da far uscire da un
    server sincrono.
- **`sd_read_remote_day()` e' l'UNICO posto dove si interpreta il CSV dei
  nodi** (da `v53`), e legge **a blocchi di 512 byte**: prima `leggiRiga()`
  chiamava `File::read()` un byte alla volta, e su SPI ogni chiamata attraversa
  il driver della card. Il riepilogo di un giorno a 60 s e' passato da
  **2125 ms a 367 ms**, con `loop_lenti` da 1 a 0. Lo stesso parser era
  copiato in due punti del `.ino`: una colonna aggiunta un domani avrebbe
  dovuto essere ricordata in entrambi.
- **`[hidden]` non nasconde niente se una classe imposta `display`.** Quella
  regola la mette il foglio di stile del **browser**, che perde contro
  qualunque regola d'autore: con `.barra{display:flex}` gli elementi marcati
  `hidden` **restano visibili**. Nella pagina di analisi il sintomo era «i
  selettori non mostrano i giorni» — si vedevano, vuoti, prima che qualcuno li
  riempisse, e in JavaScript non c'era niente da trovare. Ogni pagina che usa
  `hidden` deve avere `[hidden]{display:none!important}`, e `www/gen_page.py`
  ora lo verifica.
  - **Il controllo ha sbagliato al primo colpo, ed e' istruttivo**: cercava la
    stringa `[hidden]` e la trovava **dentro il commento che spiegava il
    difetto**. Ora toglie i commenti e pretende una *regola*. Un controllo che
    legge la documentazione invece del codice non controlla niente.
- **UNA PAGINA SOSTITUITA SULLA CARD NON LA AGGIORNA L'OTA.** E' la trappola
  che ha fatto sparire il link a `/analisi` dal piede della **home** anche dopo
  aver corretto tutti i sorgenti: `/` era servita dalla `dashboard.html` sulla
  **card**, caricata ai tempi della `v44`, e il file nel repo e' **solo un
  sorgente**. Ricompilare e ricaricare il firmware non tocca la card.
  - **Dopo ogni modifica al piede** (o a qualunque cosa in una pagina
    sostituibile) vanno **ricaricate le pagine che stanno sulla card**, da
    `/pagine` o con
    `curl -F "pagina=@www/dashboard.html" ".../api/pagine/carica?nome=dashboard"`.
  - **Il campo `fw_caricata` di `/api/pagine/elenco` lo diceva gia'** — quel
    campo esiste apposta — ma nessuno lo guardava. Ora lo guarda
    `controlla_piedi.py --host`.
- **`tools/controlla_piedi.py` verifica che ogni pagina porti il piede**, e
  serve perche' il difetto **a mano non si trova**: aggiungendo `/analisi` in
  `v52` la sostituzione e' stata fatta su un formato solo (`<nav>`) mentre nel
  firmware ce n'e' un secondo (`<p class="muted">`), e sono rimaste indietro
  **due pagine su nove, fra cui la home**. Le pagine dimenticate sono sempre
  quelle che non si aprono. Esce con codice 1, quindi si puo' mettere in un hook.
  - **Ha DUE modi, e servono entrambi.** Senza argomenti controlla i
    **sorgenti**; con `--host <ip>` scarica le pagine **come le serve la
    scheda** e confronta anche `fw_caricata` con il firmware che gira. La
    lezione del 2026-09-04: sui soli sorgenti diceva "tutte e nove a posto"
    mentre la home servita non aveva il link. **Quando i due modi divergono,
    ha ragione la scheda.**
- **La pagina `/analisi`** (da `v52`, 2026-09-04) legge i riepiloghi e li
  disegna: banda min/max con la media per temperatura, pressione e umidita',
  barre della completezza, record del periodo e tabella. **Una richiesta per
  nodo** invece di una per giorno — e' tutto il punto del riepilogo.
  - **I giorni incompleti restano visibili e SEGNATI** (cerchio nel grafico,
    riga arancione in tabella, avviso in testa), con soglia scegliibile. E'
    la regola che tiene in piedi la feature: toglierli farebbe sparire anche
    l'informazione che sono mancati, cioe' rifarebbe con la grafica l'errore
    che la colonna `completezza_pct` serve a evitare.
  - **Da `v57` i grafici li fa ECharts 5.5, scaricata dal CDN DAL BROWSER**
    (non dalla scheda: l'hub serve solo HTML e dati, e il suo web server e'
    sincrono). Misurato dalla LAN di casa: 1,03 MB in 0,69 s, poi in cache.
    - **I grafici SVG scritti a mano sono rimasti come RISERVA**: se la
      libreria non arriva entro 7 s la pagina disegna come prima e lo dice.
      Il caso cattivo non e' "niente rete" (li' l'errore e' immediato) ma
      "rete che c'e' e non risponde", e senza timeout la pagina resterebbe
      muta a fissare il vuoto.
    - **`connectNulls:false` non e' un dettaglio**: ECharts di default unisce
      i punti ATTRAVERSO un buco, cioe' disegna una linea dove nessuno ha
      misurato. E' la stessa bugia che il codice SVG evitava a mano.
    - **La decimazione resta a bordo** anche se la libreria reggerebbe 20.000
      punti: quei punti sarebbero 160 kB fuori da un server sincrono.
  - **Sei viste** (`v57`): per giorno, andamento con zoom, confronto fino a
    tre giorni, confronto fra nodi, **mappa oraria** (heatmap ora x giorno) e
    distribuzione con percentili.
  - **Tre viste da `v53`**: «per giorno» (dai riepiloghi), **«andamento
    continuo»** (la serie concatenata, banda min/max + media, linea che si
    **interrompe sui buchi** e asse con l'ora vera) e **«confronto giorni»**
    (due giornate sovrapposte sulle stesse 24 h, distinte per **tratto** e non
    per colore — stessa regola del pannello e-ink; la tabella delle differenze
    esce dai riepiloghi **gia' in RAM**, senza richieste in piu').
  - **Sostituibile dalla card** come le altre (`/www/analisi.html` via
    `/pagine`), ed e' il caso d'uso per cui quel meccanismo esiste: una
    pagina di grafici si itera molte volte, e ogni giro non deve costare un
    OTA con il riavvio che si porta dietro.
  - **La sorgente e' UNA**, `www/analisi.html`; `analisi_page.h` si rigenera
    con `python www/gen_page.py analisi` — parametrico da `v52`, prima
    serviva solo dither. **Un hook di Claude Code lo fa da solo** quando il
    file viene modificato; a mano va rilanciato prima di ricompilare.
- **`/batteria` — la cella dei nodi, tutta in una pagina** (da `v75`,
  2026-09-10, `www/batteria.html`). Nasce dalla voce 41 del backlog: le tre
  colonne `b_primo_mv`/`b_ultimo_mv`/`b_min_mv` esistevano dalla `v62` ed erano
  sempre state **vuote**, perche' il partitore e' stato cablato solo il 09/09.
  - **Cinque riquadri, tre fonti**: «adesso» dall'ultimo pacchetto, «la giornata
    in corso» dalla serie di oggi (il riepilogo del giorno corrente non esiste:
    nasce a mezzanotte), «quanto dura», la curva, e la tabella dei giorni
    chiusi con **consumo** (prima − ultima) e **tuffo** (ultima − minimo, la
    caduta sotto carico: se cresce nel tempo la resistenza interna sta salendo,
    ed e' l'unico modo che abbiamo di vedere invecchiare la cella).
  - **Due stime di autonomia, apposta diverse**: la media dei consumi dei giorni
    chiusi, e la pendenza ai minimi quadrati sulla curva. Non devono coincidere
    — sul **plateau** (3,73-3,88 V) la tensione quasi non si muove e la pendenza
    proietta un'autonomia lunghissima. Mostrarne una sola sarebbe darle
    un'autorevolezza che non ha.
  - **Nessuna delle due compare finche' i giorni non bastano** (tre giornate
    piene): al posto del numero c'e' quante ne mancano. E' la stessa regola dei
    `null` nel JSON — una media su due giorni non e' una media, e dirlo vale
    piu' che mostrarla.
  - **I giorni in cui la tensione SALE restano fuori dalle medie** e si vedono
    in azzurro: e' una ricarica, non un consumo, e mediarla insieme alle altre
    abbasserebbe il consumo medio proprio nei giorni in cui la cella e' stata
    staccata.
  - **Le soglie delle tacche arrivano dall'hub** (`batteria_soglie_mv` in
    `/api/nodi`, da `app_batteria_soglie()`), non sono ricopiate nel
    JavaScript: la curva di scarica sta scritta in un posto solo, ed e' gia'
    cambiata una volta fra `v71` e `v72`.
  - **Grafico in SVG e nessun CDN**, al contrario di `/analisi`: questa pagina
    si guarda in LAN, spesso da un telefono che in quel momento non ha
    internet, e un grafico che sparisce quando manca la rete e' peggio di uno
    brutto.
  - Sorgente unica `www/batteria.html`, `batteria_page.h` da
    `python www/gen_page.py batteria` (e l'hook lo fa da solo), sostituibile
    dalla card come le altre.
  - **La sezione «Sulla curva tipica di una Li-ion»** (2026-09-14, solo pagina
    sulla card, firmware invariato). Due tabelle OCV di 18650
    (`CURVE_TIPICHE`), **allineate** ai dati. Le medie da 6 ore di
    `/api/nodi/serie?v=3` diventano carica stimata e su quella si fa la
    retta, **non sui millivolt**: una retta sulla tensione attraverserebbe
    dritta il tratto piatto e il ginocchio. Ne escono carica, ritmo, ultima
    tacca (con ±2 errori standard della pendenza) e consumo equivalente per
    1500–2200 mAh. Due viste: da quando la cella è in servizio, e fino
    all'ultima tacca.
    - **L'inizio della scarica** si prende, in quest'ordine, da una ricarica
      vista nei riepiloghi (salita di almeno `RICARICA_MV` = 30 mV), dal
      diario `DIARIO_CELLE`, o dal primo giorno col partitore (dichiarato
      «≥»). Il diario sono le letture al multimetro dal 23/08 al 09/09, che
      sulla card non ci sono: **legato al MAC**, disegnato ma fuori dalla
      retta.
    - **È l'unica percentuale della pagina**, ed è mostrata come
      forchetta fra le due curve. La nota «Come si misura» è stata aggiornata
      per dirlo, perché prima diceva «nessuna percentuale».
    - Provata come le altre: script eseguito in node contro l'hub vero, più
      Chrome headless su un'istantanea statica (nessun NaN in nessuna delle
      due viste).

- **Il riepilogo giornaliero** (da `v50`-`v51`, 2026-09-04):
  `/nodi/<NOME>/riepilogo.csv`, una riga per giorno **chiuso**, con
  `GET /api/nodi/riepilogo?nodo=X` per leggerla e
  `POST /api/nodi/riepilogo/rifai` per rifarla. Il calcolo sta in `daily.h`
  (puro), la colla nel `.ino`, il file in `sd_logger`.
  - **NON e' un timer a mezzanotte**, ed e' la scelta che lo rende affidabile:
    una riga prodotta da un timer sparisce per sempre se in quel minuto la
    scheda e' spenta, sta aggiornandosi o e' appena ripartita — e l'assenza di
    una riga non somiglia a un guasto. Il giorno si chiude **quando ci si
    accorge che ne e' cominciato uno nuovo**, recuperando quelli rimasti
    indietro: idempotente, e si rimette in pari da solo dopo ogni assenza.
  - **UN GIORNO PER GIRO**, a turno fra i nodi: un CSV sono ~23 kB dalla card,
    e farne diciotto di fila (il backfill iniziale) terrebbe fermo il `loop()`
    e con lui il prelievo dei DATA, di cui il driver tiene **uno solo** per
    nodo. Stessa regola del WELCOME uno per giro della `v44`.
  - **La cadenza si deduce DAL GIORNO STESSO** (mediana dei delta fra campioni
    consecutivi), mai da quella appresa dall'hub: quella e' la cadenza di
    adesso. Misurato qui — il nodo a muro stava a **60 s fino al 26/08** e a
    300 s dopo, quindi usare i 299 s di oggi per il 28/08 scriverebbe una
    completezza del **497 %**. Mediana e non media perche' un delta che
    scavalca un buco e' un multiplo del periodo (stessa ragione della `v44`).
  - **La completezza (`campioni/attesi`) e' la colonna che rende leggibili le
    altre**, e ha ripagato subito: il 31/08 sta al **75,4 %** e il 27/08 al
    24,6 %, giorni il cui minimo sembrava affidabile quanto tutti gli altri.
    **Sopra il 100 % ci si va e non si tappa** (la cadenza e' stimata: un
    secondo su 300 vale un campione al giorno), e `cadenza_s` sta nel CSV
    perche' altrimenti la completezza sarebbe un numero non verificabile.
  - **La marea barometrica si tara qui dentro** (da `v63`). I 24 accumulatori
    per ora locale si riempiono **nella stessa passata** che chiude la
    giornata: quella legge già ogni campione, e farne una seconda apposta
    sarebbe una rilettura della card per niente.
    - **Perché la calcola la scheda invece di una tabella scritta a mano**:
      l'ampiezza della marea cambia con la stagione (cresce d'estate) e col
      posto. Una costante incollata nel firmware sarebbe giusta a settembre e
      sbagliata a luglio **senza che niente lo dica** — il difetto già pagato
      con i default NVS. Così invece si ritara ogni notte.
    - **Solo i giorni completi e QUIETI entrano nella media**: completezza
      ≥ 90 % e |Δ24 h| ≤ 5 hPa. Un giorno con sei ore di buco sposta la media
      del giorno e con lei tutti e 24 gli scarti; una burrasca infila il
      sinottico dentro quello che deve restare astronomico. Di giorni ce n'è
      uno al giorno per sempre: si può essere schizzinosi.
    - **Prima delle medie si toglie la RETTA del giorno** (`v76`), che fino
      alla `v75` mancava. La media toglie il livello, non la pendenza: un
      giorno che scende di 4 hPa è «quieto» per il filtro, e da solo fa un
      dente di sega da ±2 hPa col gradino **sempre fra le 21 e le 22 UTC** (la
      mezzanotte locale dove i CSV si spezzano). Con qualche giorno in
      discesa di fila non si media via, si accumula: il 17/09/2026
      `marea_tab` aveva −22 alle 21 e +51 alle 22, e il Δ3h fra mezzanotte e
      le tre era spostato di −0,6…−0,8 hPa.
      - **La retta passa per il primo e l'ultimo campione, non è una
        regressione**: una marea di periodo 24 h vale lo stesso ai due capi del
        giorno, la retta ai minimi quadrati no (su una marea sintetica inventa
        −1,34 hPa/giorno). Si valuta nell'**istante medio** di ogni cesto
        orario (`mTSomma`), così un'ora con un buco resta giusta.
      - **Provato con una replica esatta**: `tools/marea_simula.py` rifà la
        taratura sui CSV veri e il 17/09 ha dato la tabella della scheda
        (`v75`) identica, 24 valori su 24. Dopo un OTA e un `rifai`,
        `--confronta <ip>` dice se la scheda coincide col modello `v76`:
        fatto il 17/09 subito dopo l'OTA, **identica**, e i riepiloghi rifatti
        uguali byte per byte a quelli di prima. Con la cura il residuo ciclico del Δ3h
        corretto scende da 0,41 a 0,12 hPa e il gradino da +0,73 a −0,07.
    - **Una data entra UNA volta sola** (`v76`, `mareaGiornoNuovo()`), dal primo
      nodo che la chiude buona, e solo se viene **dopo** l'ultima entrata
      (`data` in NVS, AAAAMMGG). Fino alla `v75` entrava una volta per nodo:
      due sensori a pochi metri non fanno due prove della stessa giornata, e
      col peso a 1/8 la tabella ricordava quattro giorni invece di otto. La
      condizione «dopo» tiene anche i giorni in ordine in un `rifai` con storici
      di lunghezza diversa; il prezzo è che i giorni più vecchi del secondo
      nodo restano fuori. Se il primo nodo ha la giornata incompleta o mossa,
      la data resta libera e la porta il secondo.
    - **Media mobile con peso da 1 a 1/8**: il primo giorno *è* la tabella, poi
      si muove piano. Un ciclo che cambia con la stagione non deve inseguire la
      giornata.
    - **Parte a zeri**, cioè col comportamento di prima: la correzione entra da
      sé man mano che i giorni si accumulano, senza salti il primo giorno.
    - **`marea_giorni`, `marea_ampiezza`, `marea_ultima` e — da `v64` — la
      tabella intera `marea_tab` in `/api/stato`**: una tabella che non si
      aggiorna più e una che non è mai partita si somigliano troppo, e questo
      è esattamente il difetto che si voleva evitare rispetto alla costante a
      mano. Sotto 0,3 hPa di ampiezza non è marea ma rumore; sopra 3 è un
      errore.
      - **Perché anche i 24 valori, e non solo l'ampiezza** (`v64`): quei tre
        numeri dicono che la taratura è viva, non che ha la **fase** giusta —
        e una marea sfasata di un'ora sposta il Δ3h dalla parte sbagliata
        senza che nessuno di loro se ne accorga. Verificato il **09/09/2026**:
        la correzione ricavata dal `delta_3h` pubblicato era **+0,69 hPa**
        sulla coppia di ore 07→04, mentre la stessa tabella ricalcolata da
        fuori sui CSV ne prevedeva **+0,44** — e senza i valori non c'era modo
        di dire se sbagliasse la scheda o la ricostruzione (sull'altro nodo,
        coppia 08→05, tornava a 0,01 hPa). `marea_tab` sono 24 interi in
        **centesimi** di hPa, indice = ora locale, `null` finché nessun giorno
        è entrato: 24 zeri sarebbero una tabella *piatta*, che è un'altra cosa
        da una mai partita. Costa ~110 byte su una risposta da 730, e
        `/api/stato` non è una pagina che si preleva a raffica.
    - **L'ora locale si prende da `tm_gmtoff`, mai per differenza fra due
      `mktime()`** (`v65`, e la `v63` sbagliava). Il conto di prima era
      `mktime(&loc) - mktime(&utc)` con `utc` uscita da `gmtime_r`: sembra
      ovvio e non lo è, perché `gmtime_r` lascia `tm_isdst = 0` e `mktime`
      legge quella `tm` come **ora locale standard**. A settembre l'ora UTC
      reinterpretata come CET invece che CEST vale un'ora in meno: l'offset
      usciva 3600 invece di 7200, ogni campione finiva nell'accumulatore
      dell'ora prima e **la tabella nasceva anticipata di un'ora** — cioè
      proprio la marea sfasata che `mareaHpa()` dichiara essere peggio di
      nessuna marea. Vive **solo durante l'ora legale**: d'inverno il conto
      sbagliato dà il numero giusto, quindi sarebbe tornato da solo a marzo.
      - **Come si è visto, e perché non prima**: nessuno dei numeri esposti
        lo diceva. `marea_giorni` saliva, `marea_ultima` si aggiornava,
        l'ampiezza era 1,62 hPa — *giusta*, perché la curva è quella vera,
        solo spostata. È saltato fuori il **09/09/2026**, minuti dopo l'OTA
        della `v64`, confrontando i 24 valori con la stessa tabella
        ricalcolata da fuori sui CSV: scarto medio 17 centesimi di hPa
        allineando le ore, **1,3 centesimi spostandone una** (massimo della
        scheda alle 09 contro le 10 della marea vera).
      - **Dopo la correzione la tabella vecchia va buttata**, non lasciata
        convergere: con 19 giorni già in media il peso è fisso a 1/8 e la
        tabella sfasata resterebbe a correggere l'ora sbagliata per una
        settimana. Si fa con `POST /api/nodi/riepilogo/rifai`, che dalla
        `v63` azzera anche la marea e riparte dai giorni sulla card.
    - **La tabella è in ora UTC, non locale** (`v66`), ed è la risposta al
      cambio dell'ora legale. La marea segue il **sole**, che l'ora legale non
      la fa: indicizzata per ora civile, la tabella si trovava sfasata di
      un'ora dalla mattina dopo il cambio, e con il peso ormai fisso a 1/8 ci
      metteva **una settimana e mezza** a rimettersi — due volte l'anno la
      correzione avrebbe lavorato sull'ora sbagliata, cioè peggio che non
      correggere. In UTC non succede niente né in taratura né in
      applicazione, e lo scarto fra ora UTC e ora solare del posto (~48 min a
      12° Est) lo assorbe la tabella, che è tarata sui dati. In più toglie di
      mezzo il fuso: `ts / 3600` non può sbagliare, mentre ricavarlo dal fuso
      è già costato un'ora di marea (vedi `v65` qui sopra).
      - **Chi guarda `marea_tab` tenga presente l'indice**: il massimo delle
        10 del mattino sta all'indice **8** d'estate e **9** d'inverno.
      - **Il magic della NVS è passato a `MAR2`**: una tabella vecchia riletta
        sarebbe la curva giusta spostata di un'ora o due, e nessun numero
        esposto la distinguerebbe da una buona. Così invece la scheda riparte
        da zeri e si ritara da sola.
      - **E a `MAR3` nella `v76`**, per la stessa ragione: la tabella di prima
        conteneva il dente di sega dei giorni in discesa. Dopo quell'OTA va
        lanciato `POST /api/nodi/riepilogo/rifai`, o la tabella ripartirebbe
        da zero e si riempirebbe un giorno per notte.
    - **Il giorno in cui l'orologio salta non entra nella taratura**
      (`giornoCambiaOra()`, `v66`). I CSV sono spezzati per giorno **locale**,
      quindi quel file copre 23 o 25 ore:
      - a **marzo** 23 ore, e un'ora UTC resta senza campioni → `daily_marea`
        lo rifiuta già da sé, senza che nessuno glielo chieda;
      - a **ottobre** 25 ore, con un'ora UTC riempita due volte a distanza di
        un giorno e la media del giorno sbilanciata su di lei. Questo **non si
        vedrebbe da nessuna parte**: entrerebbe in media un giorno storto, una
        volta l'anno, per sempre.
      Il controllo confronta l'offset da UTC a mezzogiorno ± 11 h (l'01 e le 23
      locali): se cambia, la transizione è dentro quel giorno. Verificato su
      cinque anni di calendario con `tools/cambio_ora.py`: **10 transizioni
      trovate, zero mancate, zero falsi positivi**.
    - Il tutto vale **+7 punti di previsione**, misurati: vedi
      `tools/previsione_verifica.py` e la voce 0 del backlog.
  - **La batteria non si media** (tre colonne da `v62`: `b_primo_mv`,
    `b_ultimo_mv`, `b_min_mv`). Di una cella interessano tre cose e nessuna è
    una media: com'era al mattino, com'era a sera — **la differenza fra le due
    È il consumo del giorno**, cioè l'unico numero da cui esce un'autonomia — e
    quanto è scesa nel momento peggiore, che è il tuffo sotto carico e dice se
    la cella sta invecchiando.
    - **Zero non è un valore, è una colonna vuota**: un nodo alimentato dalla
      rete non misura la batteria, e mediare i suoi zeri darebbe una cella a
      0,00 V perfettamente plausibile per chi legge il file fra sei mesi.
    - **Le colonne stanno in CODA**, non in mezzo: le righe già scritte hanno
      meno campi e un lettore che va per indice trova al posto giusto tutto
      quello che c'era prima. Il formato è comunque cambiato, quindi lo storico
      è stato ricostruito con `/api/nodi/riepilogo/rifai` — ed è la prova che
      quel comando serve: **i valori rifatti sono identici ai precedenti**,
      colonne nuove a parte.
    - **La colonna `batt_mv` era nel CSV dei nodi dalla prima versione, e
      nessuno la leggeva**: il parser di `sd_read_remote_day()` la separava e
      la buttava. Da `v62` la porta alla callback.
  - **La rugiada si media campione per campione**, non si calcola dalle medie:
    e' non lineare. La differenza misurata e' pero' solo `+0,02..0,03 C` — la
    si fa giusta perche' non costa niente, non perche' cambi una decisione.
  - **`POST /api/nodi/riepilogo/rifai` e' la via di rientro**: una riga non
    viene mai riscritta, quindi senza di essa un giorno calcolato male
    resterebbe sbagliato per sempre e si dovrebbe smontare la card. Il lavoro
    non si fa nell'handler — si cancella e si lascia ricostruire dal `loop()`.
  - **Costo misurato**: `loop_max_ms` **367 ms** in fase `riep` sul giorno a
    60 s (1440 righe), sceso da 2125 con la lettura a blocchi della `v53`.
  - **E il CONTROLLO del cambio giorno costava piu' del calcolo.** Girava ad
    ogni giro di `loop()` e chiamava `rtctime_format()` (localtime_r +
    strftime) **prima** di guardare se c'era qualcosa da fare: **132 us a
    972 giri/s = il 12,8 % della CPU del loop**, misurato sull'hardware, per
    rispondere a una domanda che cambia risposta **una volta al giorno**. Da
    `v56` l'orologio si guarda ogni **10 s** quando non c'e' niente da
    chiudere: **2 us, lo 0,2 %**, e i giri/s sono saliti da 972 a 1000.
    - **La guardia vale SOLO quando non c'e' lavoro**: appena c'e' un giorno
      da chiudere si torna a passare ad ogni giro, cosi' gli arretrati si
      smaltiscono senza attese. Nel caso peggiore una giornata si chiude 10 s
      dopo mezzanotte, su 86400 che ha per farlo.
    - **`loop_giri_s` in `/api/stato` resta**: e' il denominatore di ogni
      ragionamento sul costo di una cosa fatta "ad ogni giro", e senza non si
      sarebbe potuto dire *quanto* costava. Serve anche da sintomo — se cala
      di colpo, qualcosa nel giro ha cominciato a bloccare.
- **Il diario degli eventi** (da `v45`): `/eventi/AAAA-MM.csv` sulla card,
  `GET /api/eventi`. Esiste perché tre indagini raccontate in
  `docs/Stazione-Meteo.md` sono state la ricostruzione a mano di un diario che
  nessuno teneva: i contatori in RAM dicono **quanto**, mai **quando**.
  - **È una diagnosi, non un log**: una riga per **transizione**, mai una per
    campione. `nodo_muto` si scrive quando il nodo *diventa* muto, non finché
    lo è; la card che rifiuta scrive una riga per serie e una quando riprende.
  - **Tetto per tipo** (dieci righe l'ora) con le soppressioni **dichiarate** in
    una riga a fine finestra: mai un silenzio. È anche la ragione per cui il web
    server ci scrive tramite `app_evento()` (da `v74`, tipo `invio_troncato`) e
    non dritto sulla card: un client rotto ritenta quanto vuole.
  - **L'ora dev'essere vera** (`orario_registrabile()`). Il boot capita *prima*
    del primo sync NTP, quindi non si può datare quando succede: si tiene da
    parte e si scrive appena l'orologio è vero, portandosi dietro da quanti
    secondi la scheda è su.
  - **`canale_cambiato`** (da `v82`, 2026-11-15): il canale dell'AP che si
    sposta, `da X a Y, RSSI N dBm, WiFi caduto S s fa`. Il canale ESP-NOW è
    quello dell'AP, quindi è l'evento che il nodo a batteria deve inseguire
    con la sua ricerca — ad agosto costava cinque consegne di fila. Il
    15/11/2026 il router è passato da 13 a 6 (modifica voluta, unica sul
    WiFi) e l'unico segno era il campo `canale` diverso fra due letture di
    `/api/stato`, senza un'ora. Controllo ogni 5 s solo a WiFi connesso; il
    primo valore dopo il boot fa da riferimento e non si scrive, e se l'orario
    non è ancora registrabile il riferimento non avanza, così il cambio si
    scrive dopo invece di perdersi.
  - **`wifi_caduto`** (da `v83`, 2026-11-16): una riga quando il WiFi
    **torna**, con l'ora in cui era caduto, la durata, il `reason` del driver
    (il primo, che dice perché, e l'ultimo, di solito un tentativo fallito),
    l'RSSI prima e alla caduta e quanti eventi di disconnessione ci sono
    stati. Il registro sta in `net_ota.cpp`: l'evento `STA_DISCONNECTED`
    arriva sul task degli eventi WiFi, quindi lì si copiano solo numeri sotto
    spinlock, e la riga la scrive il `loop()`. Le cadute prima della prima
    connessione (il boot) non contano. Nasce dalla caduta di tutto il 2,4 GHz
    del modem alle 23:01 del 15/11, di cui il nodo a muro aveva solo un
    contatore salito di uno.
  - Il dettaglio è testo libero e finisce in un CSV: virgole e a capo si
    sostituiscono con spazi invece di virgolettare, perché quel file lo legge
    anche un occhio umano.

- **Gli handler HTTP che toccherebbero il display accodano e basta**
  (`app_chiedi_pagina()` / `app_chiedi_refresh()`, eseguite dal `loop()`).
  Un refresh dentro un handler terrebbe fermo il WebServer — che è sincrono —
  e con lui l'OTA e il prelievo dei DATA dal driver ESP-NOW, che tiene solo
  l'ultimo pacchetto. È la stessa regola dei callback della radio: **la
  richiesta accoda, il loop lavora.**
- **L'anteprima 1:1 del pannello c'è, da `v22`** (2026-08-31), ed è il motivo
  per cui ogni disegno passa da una **tela** `GFXcanvas1` invece che dritto sul
  display: `pannello` riceve solo la tela finita, e da lui passano soltanto
  finestre, paging e refresh. `GET /api/pannello/anteprima` restituisce quei
  15.000 byte — **lo stesso formato dei `.bin`**, quindi il browser li disegna
  con l'`unpack()` che ha già e chi verifica da fuori può confrontarli **bit a
  bit** con l'immagine attesa (provato: l'anteprima di una pagina immagine è
  identica al file sulla card).
  - **Leggere il framebuffer di GxEPD2 non era la strada**, e non solo perché
    `_buffer` è `private` (`GxEPD2_BW.h:815`): la pagina immagine scriveva
    dritta al controller con `writeImage()`, **saltando quel framebuffer**, e
    un'anteprima presa da lì non avrebbe mai visto proprio le pagine che
    l'utente compone.
  - **`drawImage()`/`writeImage()` non vanno dentro `firstPage()/nextPage()`**:
    scrivono al controller e fanno il refresh da sé, quindi darebbero due
    refresh, il secondo col buffer ancora vuoto — **pannello bianco**. La tela
    si copia con `drawPixel` dentro il paging, così finestre e refresh restano
    esattamente come erano.
  - **Costo misurato**: refresh completo 2200 → **2630 ms**, parziale su tutta
    la pagina 980 → **1040 ms**, orologio **810 → 810 ms** (invariato, perché il
    ciclo gira solo sul rettangolo chiesto). I 430 ms del completo si
    toglierebbero con `writeImage()` fuori dal paging, ma quello tocca il
    tratto tela→vetro che l'anteprima **non** può verificare: va provato da chi
    il pannello lo sta guardando.
  - **Il limite da conoscere**: l'anteprima mostra ciò che l'hub **ha
    disegnato**, non i fotoni sul vetro. Copre "il contenuto è sbagliato", non
    "il display non risponde" — per quello restano `epd_refresh` e i tempi.
- **La fascia del messaggio sulla pagina nodi** (da `v11`, 2026-08-28,
  interruttore in `/pannello`): 70 px in fondo con il messaggio attivo, e
  compare **solo se un messaggio c'è** — acceso l'interruttore ma senza
  messaggi, la pagina resta identica a prima.
  - **È un baratto, non un miglioramento**, ed è per questo che lo decide
    l'utente: il corpo dei nodi scende da 232 a 162 px, quindi con due nodi si
    passa dal blocco comodo (24pt) a quello compatto (18pt). Si guadagna il
    messaggio sempre sotto gli occhi, si perde corpo sui numeri — e il corpo è
    la distanza da cui la pagina funziona.
  - **Immagine + altro invece NON si fa**, e non è una questione di gusto: il
    `.bin` è 400×300 a 1 bit **già retinato**, quindi rimpicciolirlo a bordo
    ricampiona un pattern e produce moiré. Se serve una foto con una scritta,
    la strada giusta è comporla **dentro l'immagine nel browser**
    (`www/dither.html` lavora già su un canvas): costo zero per il firmware e
    tipografia libera.
    - **Fatto da `v12`** (2026-08-30): `dither.html` ha il pannello del testo,
      con banda, alone o testo nudo. Il divieto qui sopra riguarda il
      **ricampionamento**, non l'accostamento — comporre alla dimensione finale
      è sempre stato lecito, ed è esattamente ciò che fa il browser.
    - **Il testo NON passa dal dithering**: si disegna su un canvas a parte, si
      legge a soglia secca e si stende sopra i bit già retinati. Una lettera
      ditherata perde i tratti sottili e a 400×300 diventa illeggibile.
    - **Non sostituisce il messaggio testuale** (`messages.*`, NVS, archivio,
      scadenza, urgenza, fascia): quello resta la via veloce, e sopravvive
      anche con la card tolta. Il biglietto illustrato è un file da 15 kB sulla
      card e non ha nessuna di quelle proprietà.
  - **Su e-ink il tempo è la dimensione in più**: per "vedere tutto" c'è la
    rotazione, che alterna pagine intere e leggibili invece di comprimerne tre
    in 400×300.
  - L'impostazione sta nel **byte `riservato`** che il blob NVS di `pages.cpp`
    aveva già: nessuna migrazione, le configurazioni salvate restano leggibili.
    Vale come esempio — quando si aggiunge un flag a un blob persistito,
    guardare prima se c'è del padding da spendere.
  - Cambiare l'interruttore **fa ridisegnare il pannello subito** (la web UI
    chiama `/api/pannello/refresh` dopo il salvataggio): cambia il layout, e
    senza resterebbe quello vecchio fino al refresh di cadenza.
- **Refresh del pannello — tre cadenze, non una**:

  | refresh | quando | area |
  |---|---|---|
  | orologio | ogni 60 s | solo il suo rettangolo (132x31) |
  | pagina, parziale | dato nuovo (min 120 s) o comunque ogni 5 min | tutta |
  | pagina, completo | ogni 10 parziali **oppure ogni ora** | tutta |

  Piu' un completo obbligatorio ad ogni cambio pagina (la precedente e' ancora
  nella memoria del controller e un parziale la lascerebbe sotto), e un
  parziale immediato al **primo** pacchetto di un nodo — senza, dopo un riavvio
  il pannello direbbe "in attesa del primo dato" per due minuti pur avendo gia'
  i valori. `hibernate()` dopo ognuno.

  **Il completo a tempo (ogni ora) e' la contropartita dell'orologio**: un
  rettangolo riscritto sessanta volte l'ora accumula un alone li' e solo li',
  che e' il modo peggiore in cui un e-ink invecchia. Prima il completo
  dipendeva solo dal conteggio dei parziali, quindi in una giornata senza
  novita' poteva non arrivare mai.

  **Tempi misurati su hardware**: completo **~2,2 s** (4,8 s il primo dopo
  l'accensione, che include il power-on del controller), parziale su tutta la
  pagina **~980 ms**, parziale sul solo orologio **~810 ms**.

  **Ogni refresh lascia una riga sulla card**, in `/epd/AAAA-MM.csv`
  (`ts_iso,motivo,tipo,ms`; motivo: `stato`/`valori`/`ghosting`/`pagina`/
  `silenzio`), e `GET /api/epd/registro?m=AAAA-MM` la restituisce.
  `GET /api/epd/totale` conta quanti ne ha fatti **davvero**, leggendo le righe
  di quei file — non un totale in NVS aggiornato ad ogni refresh: la flash
  interna ha cicli di erase finiti e lì dentro vivono le pagine e il registro
  dei nodi, mentre la card no. Il costo si sposta dal consumo continuo di una
  memoria che si logora al conteggio occasionale di un file, e quella rotta la
  chiama una persona ogni tanto, non il firmware ogni cinque minuti.

  **Quel 810 contro 980 e' il numero da ricordare**: ridurre l'area a un decimo
  fa risparmiare il 17% del tempo, non il 90%. Il costo di un refresh e-ink e'
  dominato dalla sequenza di pilotaggio (power-on, waveform, attesa del BUSY,
  power-off), non dai byte mandati sull'SPI. La finestra piccola conviene lo
  stesso, ma **per il ghosting, non per la velocita'**: stressa solo i pixel che
  contiene. Conseguenza per il futuro: tre areette aggiornate al minuto
  costerebbero ~2,4 s, e converrebbe un solo parziale su tutta la pagina.

- **L'ora la disegna una funzione sola** (`drawOra()`), usata sia dal refresh
  piccolo sia da quello della pagina intera: se fossero due disegni distinti
  divergerebbero di qualche pixel, e l'ora "salterebbe" ad ogni refresh grande.

- **La firma dei valori deve descrivere CIO' CHE SI DISEGNA**, cifra per cifra
  (`firmaValori()`, corretta in `v41`). Ogni grandezza entra con i decimali con
  cui si mostra: temperatura e pressione a 1, **umidita' a 0** — sul pannello
  e' un intero, e fino a `v40` stava in firma a 0,1, quindi un 41,2 -> 41,3
  faceva un refresh che non cambiava un pixel. Era la voce che cambiava di piu':
  **601 volte su 771 pacchetti** nelle 24 h misurate il 2026-09-01.
  - **Vale anche al contrario**: la rugiada la disegna solo il blocco compatto e
    dipende dall'umidita' in modo continuo (41,2 e 41,7 sono lo stesso "41%" ma
    due rugiade diverse), quindi entra in firma **solo li'**. Min/max e delta a
    3 ore solo nel comodo. Il layout lo decide `nodiLayoutComodo()`, una
    funzione sola usata sia per disegnare sia per firmare: due condizioni
    copiate divergerebbero al primo ritocco, e **una firma che non corrisponde
    alla pagina si vede come refresh mancati, che nessun contatore segnala.**
  - **Quanto vale**: poco, ed e' misurato — 287 -> 282 refresh al giorno. Il
    motivo per farlo e' la coerenza, non il risparmio.
  - **Da `v59` in firma c'e' anche il GRAFICO**, e non basta il suo min/max: la
    curva cambia anche quando i due estremi restano gli stessi — una gobba che
    si sposta e' un disegno diverso — quindi entrano tutte e 48 le celle. Ci
    entra anche **l'ora dell'ultimo slot**, perche' ogni mezz'ora la finestra
    scorre e con lei le tacche dell'asse: senza, il pannello mostrerebbe un asse
    fermo sotto una curva che scorre. Il prezzo e' che la firma cambia due volte
    l'ora anche a valori identici — **misurato prima di scriverlo**, rigiocando
    i CSV veri con `tools/refresh_simula.py` (che ora modella anche l'anello):
    277 refresh al giorno diventano **279**, su un tetto di 288 che resta la
    cadenza dei nodi. Due al giorno, come le variazioni della `v58`.

- **Il vero limite ai refresh e' la CADENZA, non la firma** (misurato il
  2026-09-01 rigiocando i CSV veri). Con due nodi a 299 s il massimo consentito
  e' **288 refresh al giorno** e se ne fanno **287**: il confronto dei valori ne
  evita *uno*, perche' con tre grandezze a quella risoluzione qualcosa cambia
  sempre. Chi volesse davvero ridurli deve alzare la cadenza minima dei refresh
  per i soli valori, non affinare la firma.
  - **`refresh_evitati` promette piu' di quanto misuri**: conta i *check* (uno
    ogni 5 s) che non hanno prodotto un refresh, non refresh risparmiati. Fra un
    pacchetto e l'altro lo stesso "niente di nuovo" viene contato ~60 volte, e
    un rapporto tipo 974:28 sembra un'efficienza enorme che non c'e'. Il numero
    onesto e' **refresh per pacchetto**: 28 su 56, e quel 50% lo fa la cadenza
    minima assorbendo il pacchetto del secondo nodo.
  - **Attenzione a leggere `epd_refresh` diviso `uptime`**: le ore di silenzio
    (21-7) stanno dentro l'uptime ma non producono refresh, quindi il tasso
    esce diviso per dieci. Il 2026-09-01 sembrava 1,5/h contro 12,2/h; erano
    15,7/h contro 12,2/h, cioe' nessun peggioramento.

- **Layout adattivo, e da `v59` decide l'ALTEZZA, non il conteggio.** Fino a
  due nodi si usa il blocco comodo — temperatura a 18pt e il grafico delle 24 h
  —, da tre in su quello compatto, che il grafico non ce l'ha. La condizione
  non e' piu' «quanti nodi» ma `nodiAltezzaBlocco() >= NODI_H_GRAFICO` (130 px):
  a togliere spazio alla curva sono in **tre** — un nodo in piu', la fascia del
  messaggio, la pillola d'allarme — e due condizioni scritte a mano si sarebbero
  dimenticate la terza. Sotto i 130 px l'area utile della curva scende sotto i
  30, e una curva alta 20 px e' un ghirigoro che da tre metri non si legge, in
  cambio dello spazio dei numeri.
  - `nodiAltezzaBlocco()` e `nodiLayoutComodo()` sono usate **sia da chi
    disegna sia da chi firma**: due conti copiati divergerebbero, e una firma
    che non corrisponde alla pagina si vede come refresh mancati.

- **`online` e' falso in DUE casi diversi, e uno non e' un guasto** (corretto
  nella dashboard il 2026-09-10). `remote_nodes` lo calcola come
  `hasData && silenzio < soglia`: e' falso sia per un nodo che **tace**, sia per
  uno che da questo avvio dell'hub **non ha ancora trasmesso** — e dopo ogni OTA
  quella finestra dura fino a cinque minuti, perche' il nodo a batteria dorme.
  - **Il pannello la distinzione la fa da sempre** (`n.hasData && !n.online`
    prima di disegnare il badge), la dashboard no: scriveva «in attesa del primo
    pacchetto **· MUTO**», cioe' due affermazioni incompatibili nella stessa
    riga, e il pallino di stato era **rosso** su un nodo che nessuno aveva mai
    sentito. Segnalato guardando la pagina dopo il terzo OTA della giornata.
  - Ora il badge vuole `n.dati && !n.online`, e il pallino **senza classe resta
    grigio**: verde «risponde», rosso «tace», grigio «non lo so ancora». Un
    allarme che si accende da solo dopo ogni aggiornamento e' il modo piu' veloce
    per insegnare a ignorarlo — la stessa ragione della soglia sugli invii
    troncati della `v74`.
  - `/api/salute` era gia' giusta (`!nodo.online && nodo.hasData`), e nel diario
    `nodo_muto` non e' mai comparso: il firmware non aveva sbagliato niente,
    l'errore era solo in come la pagina leggeva quel campo.

- **Si mostra l'ORA dell'ultimo pacchetto, non da quanto tempo e' arrivato.** Un
  istante non invecchia: resta vero anche quando il pannello non si ridisegna
  da un pezzo, mentre un "38 s fa" diventa falso dopo trenta secondi — e su un
  e-ink che si aggiorna ogni due minuti sarebbe sbagliato quasi sempre.

- **Il trend e' una freccia disegnata, non una parola**: l'inclinazione segue i
  nove livelli di `forecast.h` (da -70 gradi per il crollo a +70 per la salita
  forte). Una parola va letta, un'inclinazione si vede da tre metri. Quando lo
  storico non basta si disegnano due trattini: "non lo so ancora" non deve
  somigliare a "stabile".
  - Da `v38` accanto alla freccia c'e' il **numero** (`+1,2/3h`) e non piu' la
    parola: dicevano la stessa cosa, e la parola costava una riga intera. Sta
    ancora nella pagina dettaglio e nella web UI, dove c'e' spazio per
    leggerla.

- **Il grafico delle 24 ore dentro il blocco** (`drawGrafico24h()`, da `v59`,
  2026-09-06). Ha preso il posto della **barra del giorno** (`v38`-`v58`), che
  di quelle 24 ore mostrava solo min, max e un cursore: la curva dice le stesse
  tre cose **e** come ci si e' arrivati, nello stesso spazio piu' i 28 px del
  piede.
  - **Le due etichette (min e max) stanno all'ALTEZZA a cui stanno i valori**,
    quindi sono anche l'asse verticale e non costano una riga.
    - **Finche' c'e' posto** (`v78`, 2026-10-05). Sotto i 2 gradi di escursione
      lo `span` resta fisso a 24 decimi, quindi i valori veri occupano solo la
      parte centrale e le due baseline distano `escursione/24 * altezza`: con
      0,6 gradi su 36 px fanno **nove pixel**, mentre `24,0` ne misura
      **sedici** (da baseline-12 a baseline+4, la virgola scende sotto). Il
      minimo finiva scritto **dentro** al massimo. Sotto gli **0,8 gradi** di
      escursione si toccano, e in casa l'escursione sta sotto quella soglia da
      ottobre a marzo: un difetto che d'estate non esiste.
    - Quando non ci stanno **si allontanano dal punto medio fino alla distanza
      minima e non oltre**, col tetto a `y0` (sopra c'e' la riga delle
      variazioni) e il fondo a `y1 + 5`. E' la deviazione piu' piccola che
      risolve il caso: restano nell'ordine giusto e si perde solo la
      corrispondenza esatta fra la quota dell'etichetta e quella del punto, che
      a nove pixel non era leggibile comunque.
    - **La distanza minima si MISURA** con `getTextBounds()` sulle due stringhe
      vere (fondo di quella sopra contro cima di quella sotto, piu' un pixel),
      non e' una costante: con un font diverso si aggiorna da se'.
    - **A giornata esattamente piatta se ne scrive UNA**: due volte lo stesso
      numero non e' un asse. Stessa regola dello zero sui persi.
    - Trovato il **2026-10-05 sull'anteprima**, non sul vetro, e il caso di
      prova `fermo` di `tools/pannello_mock.py` ora lo fabbrica: tutte le altre
      serie di prova fanno due gradi, cioe' stavano **esattamente** sopra la
      soglia. Gli altri sei casi dopo la correzione sono identici bit per bit.
  - **La scala verticale e' propria del nodo**, con almeno 2 gradi di respiro
    piu' un margine: senza il minimo, una giornata ferma diventerebbe una linea
    che ondeggia di dieci pixel per due decimi di grado.
  - **L'asse dei tempi porta le ore TONDE** (18, 00, 06, 12), calcolate
    dall'orologio **locale** dell'ultimo campione e non dall'epoch diviso 21600:
    il fuso e l'ora legale sposterebbero le tacche di un'ora o due, e un asse
    che sbaglia l'ora e' peggio di un asse assente. Senza le ore, il minimo
    della notte sembra «a meta' pagina» invece che alle sei.
  - **Un buco non si attraversa**, come nella pagina intera: la linea si
    interrompe. E se i campioni sono meno di due si scrive "in raccolta" — una
    linea orizzontale direbbe «giornata piatta», che e' falso.
  - **La curva e' a due linee** (una sotto l'altra), come il filetto e la
    freccia: su e-ink un tratto da un pixel, a tre metri, non c'e'.
  - Nessuna memoria nuova: e' lo stesso anello da 48 mezz'ore.

- **Le variazioni della temperatura** (`drawNodoComodo()`, riga 4, da `v58`,
  2026-09-06): `°C  1h +0,2  2h +0,5  3h +0,9`, cioè di quanto è cambiata la
  temperatura rispetto a un'ora, due e tre ore fa.
  - **Nasce da un equivoco vero**: sul pannello l'unico numero col segno era
    `+1,3/3h` accanto alla freccia, ed è quello della **pressione** — ma sta
    sulla stessa riga della barra delle 24 h, che parla di temperatura, e letto
    di sfuggita sembrava proprio la variazione dei gradi. Il numero giusto per
    la domanda sbagliata. Ora la temperatura ha il suo, e l'unità scritta
    davanti (`°C`) è ciò che distingue le due righe.
  - **Tre finestre e non una**: una direbbe che sta salendo, tre dicono anche
    *come*. `+0,2 / +0,5 / +0,9` è una salita che rallenta; `+0,9 / +0,9 / +0,9`
    è una salita che si è fermata un'ora fa. Sono `TEMP_DELTA_SLOT` nel `.ino`
    — 2, 4 e 6 slot da mezz'ora — e per aggiungerne o toglierne una si tocca
    solo quell'array: la riga si ridisegna da sé, perché passa da `drawFila()`.
  - **Nessuna memoria nuova**: è lo stesso anello da 48 mezz'ore della pagina
    grafico e della barra del giorno.
  - **La sottrazione sta in `remote_temp_delta()`** (`remote_nodes.cpp`), non
    in chi disegna, perché la chiedono in tre: questa riga, la pagina dettaglio
    e `/api/nodi`. Tre copie divergerebbero al primo ritocco, e due numeri
    diversi per la stessa domanda — sul vetro e nel browser — sono peggio di
    nessun numero. Dentro ci sono le due regole che contano: il capo vecchio si
    prende a **distanza fissa**, e se una delle due celle è vuota il risultato è
    NAN — **un delta che attraversa un buco non è un periodo**, la stessa regola
    della cadenza appresa.
  - **Il nome del nodo è sceso da 12pt a 9pt** per fare posto: da 26 px di
    testata a 21, che sommati ai 6 guadagnati risalendo le righe sopra fanno la
    quarta riga. Un nome si legge una volta e poi si sa a memoria; i numeri si
    guardano ogni volta. `Meteo-7EAE0C` passa da 172 px a 129.
  - **Costo in refresh: due al giorno.** Le tre voci entrano in `firmaValori()`
    perché sono disegnate, e il conto è stato fatto **prima**, rigiocando i CSV
    veri del 4-6 settembre con `tools/refresh_simula.py`: 277 → 279, su un
    tetto di 288 che è la cadenza dei nodi. Le voci cambiano spesso (161-174
    volte su 576 pacchetti) ma non spostano niente, perché la pressione da sola
    ne muoveva già 265.
  - **Da `v59` la riga c'è in ENTRAMBI i layout** (`drawDeltaTemp()`, una
    funzione sola): nel compatto ha preso il posto della rugiada, che era il
    derivato meno urgente e vive nella pagina dettaglio. Quindi ora sta sempre
    in firma — e la rugiada ne è uscita, perché una voce in firma che nessuno
    disegna è l'errore speculare a una disegnata che manca: refresh completi da
    2,2 s per un numero che non si vede.

- **Il piede non c'e' piu', gli allarmi si' (`v59`).** IP, ora dell'ultimo
  aggiornamento e spazio libero sulla card occupavano 28 px **sempre**, per dire
  cose che non cambiano mai. Ora quello spazio e' del grafico, e di quel piede
  resta solo cio' che era un avviso: `allarmeCorrente()` produce una stringa
  vuota quando va tutto bene, e allora **la pillola non esiste**; quando c'e'
  qualcosa da dire compare in negativo in basso a sinistra e i blocchi si
  stringono di 24 px.
  - **L'ordine e' quello dell'urgenza**, lo stesso del vecchio piede:
    associazione aperta, ESP-NOW non attivo, card non montata, WiFi assente,
    nodi non mostrati.
  - **`SD NON MONTATA` e' il motivo per cui la pillola esiste**: e' il guasto
    piu' silenzioso di questa scheda, perche' tutto continua a funzionare
    mentre nessuno registra i dati.
  - **L'allarme entra in `firmaStato()`, non fra i valori**: e' «quello che deve
    comparire subito». Aspettare la cadenza dei valori vorrebbe dire annunciare
    quel guasto con cinque minuti di ritardo.
  - **Cosa si e' perso davvero: l'IP.** Era l'unico modo di sapere dove sta la
    scheda senza interrogare il router — il log di boot via USB non e'
    leggibile. Resta `WIFI ASSENTE`, che e' il caso in cui l'IP non servirebbe
    comunque. Se un domani servisse di nuovo, il posto giusto e' una pagina
    dedicata, non 28 px tolti a tutte le altre.
  - La pillola **si dimensiona sul testo misurato** invece di prendere tutta la
    riga: un avviso a piena larghezza sarebbe il 5% della pagina di nero fisso,
    e il nero fisso e' cio' che imprime il vetro.

- **La carica della cella in testata, cinque tacche e nessun numero** (`v71`,
  2026-09-09, appena il partitore del nodo a batteria e' stato cablato).
  - **Perché non una percentuale**: la tensione di una Li-ion non è una
    percentuale. Fra 3,9 e 3,7 V la curva di scarica è quasi piatta, quindi lo
    stesso «78 %» può durare ore o minuti — un numero credibile e in buona
    parte inventato. Le tacche dicono ciò che si sa davvero (piena / a metà /
    da cambiare); la tensione esatta sta nella **pagina dettaglio**, dove c'è
    spazio per leggerla.
  - **Le soglie seguono la curva vera, quindi NON sono equidistanti** (`v72`):
    4,05 / 3,88 / 3,73 / 3,58 / 3,35 V. I 150 mV fra 3,73 e 3,88 coprono un
    quinto della capacità — è il **plateau**, dove la cella passa la maggior
    parte della sua vita, ed è anche la ragione per cui una percentuale lì
    sarebbe una bugia. Sotto l'ultima tacca restano ancora 3,35 → ~3,0 V prima
    del cutoff di protezione: è il margine per accorgersene e andarci, che su
    un nodo appeso a un muro è tutto il punto.
  - **L'ISTERESI di 30 mV è la parte che serve al pannello, non alla misura.**
    L'ADC ha ±10 mV di rumore e la cella scende di frazioni di mV all'ora:
    senza isteresi, nelle ore in cui la tensione sta appoggiata a una soglia il
    livello oscillerebbe ad ogni pacchetto, e **ogni oscillazione è un refresh
    completo da 2,2 s** per ridisegnare una tacca. In firma entra il livello,
    mai i millivolt: è la stessa regola dell'umidità a zero decimali.
  - **Disegnata con le primitive, non in `icone.h`**: il riempimento cambia, e
    cinque bitmap sarebbero cinque volte lo spazio per la stessa forma. È anche
    l'unico simbolo del pannello che non ha bisogno della prova «si riconosce a
    occhi socchiusi»: una batteria è un rettangolo con un polo.
  - **È l'ultima della fila degli avvisi**: cede il posto al badge `MUTO` e al
    `!` del ritardo, che sono problemi di adesso mentre la cella può aspettare
    il prossimo pacchetto. E con `batteria_mv == 0` (rete o partitore non
    cablato) **non si disegna niente**: una batteria piena sarebbe una bugia,
    una vuota un allarme falso.
  - **Il livello lo calcola il FIRMWARE anche per il web** (`batteria_livello`
    in `/api/nodi`, `v73`): la dashboard disegna le stesse cinque tacche senza
    avere una sua copia delle soglie. Erano già in due posti (firmware e mock);
    una terza in JavaScript sarebbe divergere in silenzio il giorno che si
    ritoccano. `null` dove la batteria non c'è — e nella tile del nodo, dove lo
    spazio non manca, **accanto all'icona c'è anche la tensione**, che sul
    vetro invece non ci sta.
  - **La marea si guarda dalla dashboard** (`v73`): card con la curva dei 24
    valori, ampiezza, giorni e data dell'ultimo aggiornamento. I valori sono
    in ora **UTC** e la pagina li riporta all'ora del posto, perché chi guarda
    vuole sapere a che ora della *sua* giornata la pressione tocca il massimo.
    Sotto la curva c'è la verifica della **fase**, che il 09/09 è costata due
    script e che i tre numeri da soli non davano.
    - **I riferimenti «massimo alle 10, minimo alle 17» sono in ORA SOLARE del
      posto, non in ora civile** — corretto il 2026-09-10, dopo una segnalazione
      da chi guardava la pagina. Fino a lì erano due numeri **fissi** confrontati
      con orari mostrati in ora civile, e da fine marzo a fine ottobre la riga
      invitava a sospettare uno sfasamento inesistente: cioè a **riazzerare una
      tabella sana** (`/api/nodi/riepilogo/rifai`), che è il danno peggiore che
      quella riga potesse fare.
    - **Due cose separano l'orologio dal sole**, e vanno sommate: l'**ora
      legale** (+1 h da fine marzo) e la **longitudine** (a 13,78° Est il sole
      è 55 minuti avanti su UTC). Oggi fanno **+1 h 05**, ed è tutto il motivo
      per cui il massimo cade alle 11 e non alle 10. Verificato sulla tabella
      vera: massimo all'indice **9 UTC** = 09:55 ora solare, minimo al **16
      UTC** = 16:55 — cioè le 10 e le 17 di manuale.
    - Ora la riga calcola gli orari attesi (serve la **longitudine**, che arriva
      da `/api/cielo`: senza, lo dice invece di indovinare), dà il **verdetto**
      «in fase» / «sfasata» con **un'ora di tolleranza** — la conca del minimo è
      larga, le ore intorno differiscono di pochi centesimi di hPa — e quando è
      sfasata scrive **come si riparte**. Provata con la data simulata a
      settembre e a gennaio: la stessa tabella risulta in fase in entrambe, con
      gli orari attesi che si spostano da 11/18 a 10/17.
  - `tools/pannello_mock.py` la disegna anche lui, con le stesse soglie: se
    divergessero, il mock smetterebbe di essere un giudice e diventerebbe una
    seconda implementazione con opinioni proprie.
- **Il segnale in testata, quattro barrette, sempre** (`v106`, 2026-12-22,
  voce 51): `segLivello()`/`drawSegnale()` nel `.ino`, a `W - 72`, cioe' a
  sinistra della batteria e nello **stesso punto** anche senza batteria, cosi'
  le barrette dei nodi stanno in colonna. Soglie -60/-70/-80/-90 dBm sulla
  **media** di `rssi_nodi` (peso 1/8) con isteresi di 3 dB; in `firmaValori()`
  entra il livello, mai i dBm, per la stessa ragione delle tacche. Le spente
  restano in contorno: a zero barrette il simbolo deve restare riconoscibile.
  Le toglie solo il badge `MUTO`, che occupa quell'angolo. `segnale_livello`
  in `/api/nodi` (con l'isteresi del vetro) e' cio' che legge il mock.
- **La testata del nodo e' nome + filetto, non piu' una barra nera piena**
  (da `v38`). Il nero pieno e' cio' che si vede da piu' lontano, ma e' anche
  cio' che **imprime il vetro**: le due barre da sole facevano meta'
  dell'inchiostro della pagina (22,2% di nero, misurato sull'anteprima; ora
  8,7%). Il nero risparmiato va all'unica cosa che deve gridare — il badge
  `MUTO` in negativo, che essendo rimasto il solo nero pieno si vede molto piu'
  di prima.
  - **E quel badge era rotto da `v38` a `v58`, senza che nessuno lo vedesse**:
    il riquadro era largo 54 px e la scritta 55, quindi la O finiva **fuori dal
    nero**, disegnata in bianco su bianco. Sul pannello si leggeva `MUT`. Non e'
    stato trovato guardando il vetro — il badge compare solo quando un nodo
    tace, e il caso raro e' anche quello che nessuno guarda mentre disegna — ma
    **rendendo la pagina con `tools/pannello_mock.py`, che il caso raro lo sa
    fabbricare**. Da `v59` il riquadro e' 71, e la prova sta in
    `larghezza_testo.py --testata`.

- **Un testo si MISURA prima di disegnarlo**, e da `v38` c'e' lo strumento
  (`--riga4` e `--testata` da `v58`, per la riga delle variazioni e per il nome
  del nodo accanto al badge `MUTO`):
  `python tools/larghezza_testo.py --riga3` somma gli `xAdvance` dei glifi nei
  `.h` veri dei font — lo stesso conto di `getTextBounds()` — e dice se una
  stringa invade quella accanto. **Il caso che sfugge non e' quello di oggi ma
  quello di gennaio**: `-10,5` sono 41 px dove `21,4` ne era 28, e con le
  coordinate stimate a occhio il minimo finiva sopra la barra alla prima gelata.
  Tre posizioni su quattro erano sbagliate e sono state corrette **prima**
  dell'OTA. Vale anche al contrario: `+12,3 hPa/3h` non ci sta (108 px, invade
  la freccia), ed e' il motivo per cui sul pannello si legge `+12,3/3h` —
  la controprova e' dentro lo script, o fra sei mesi qualcuno rimetterebbe
  l'unita' "che ci sta benissimo".
- **Testo centrato**: usare `drawCenter()`, che misura con `getTextBounds()`.
  Allineare a destra con un offset stimato a occhio taglia le stringhe larghe
  sul bordo sinistro, dove il cursore va a coordinate negative e Adafruit_GFX
  non protesta — successo davvero, e sul pannello si leggeva "ESSUN NODO".
- **Compilazione**: serve `--libraries libraries` (usa `EspNowLink`) e il FQBN
  della XIAO S3 **senza** `CDCOnBoot`, che su questa board è invertito.

**Dove scrivere la logica**: nel `.ino` (pagine, tasto, colla fra i moduli).
`remote_nodes.*`, `forecast.h`, `rtc_time.*`, `sd_logger.*`, `net_ota.*`,
`web_ui.*` sono boilerplate per compito — e i primi quattro sono **copie** di
`EnvNode_C3`, da tenere allineate a mano.


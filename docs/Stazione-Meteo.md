# Stazione meteo e-ink — piano di lavoro

## Aggiornamento del 2026-11-07 — misurato il sonno: 1 mA, non 44 µA, e la `v21` lo porta a 0,12

**Cosa è successo dal 17/09.** La cella 1 è arrivata in fondo: tolta il
23/10 alle 14:35 a **3266 mV** al partitore, dopo circa **61 giorni** dal
23/08. Al suo posto, alle 14:40, è stata montata la **cella 2**, già carica
(4219 mV). Sono due 18650 **fisicamente diverse** dello stesso acquisto
(«3000 mAh» nominali). Il nodo non ha visto nessuna carica: le celle si
cambiano, non si ricaricano a bordo, quindi dalle tensioni non si ricava
la capacità. A parità di giorni in servizio la cella 2 sta 25–35 mV sotto la
cella 1: le due scariche vanno allineate sui giorni dalla messa in servizio,
non sulle date. Nello stesso periodo sono cambiati gli IP: l'hub è a
`192.168.1.72`, il nodo a muro a `.73`.

**Il conto non tornava.** La stima del consumo era 6,5 mAh/giorno, con 44 µA
nel sonno. 61 giorni con una cella vera da 3000 mAh vorrebbero dire
~45 mAh/giorno; con una 1850 rietichettata (lo dicono diverse recensioni
della cella) ~25–36. In ogni caso da 3 a 7 volte la stima: il sospetto era
il sonno.

**La misura.** Col KAIWEETS (KM100, portata 20 mA DC, risoluzione 0,01 mA,
±50 µA sul fondo) in serie sul positivo:

- **prolunga** fatta con due JST SM-2 di scorta, uno per tipo: cella e nodo
  restano intatti. Neri saldati fra loro, rossi nelle file 10 e 20 di una
  breadboard;
- **ponticello Dupont** fra le due file: si toglie solo per i 5–10 s della
  lettura, a nodo addormentato e subito dopo un pacchetto. I picchi della
  radio (~300 mA) brucerebbero il fusibile da 200 mA e manderebbero la scheda
  in brownout. Col ponticello inserito il tester resta attaccato senza danno:
  ci passa ~9 mA col WiFi acceso e ~0,11 mA nel sonno;
- **polarità provata** in V DC prima di innestare il nodo: i JST sciolti
  possono avere i colori invertiti.

Lo schema è nella pagina «Misura del sonno»
(<https://claude.ai/artifact/PPgVheEoUY4EFDNqSkeWAq>).

| Firmware | Sonno misurato | Consumo stimato | Durata con 1850 mAh |
|---|---|---|---|
| `v20` | **1,00 e 1,07 mA** | ~30 mAh/giorno | ~2 mesi (la cella 1) |
| `v21` | **0,12 e 0,12 mA** | ~8 mAh/giorno | ~6 mesi |

**La causa.** Nella `v20` il VCC del modulo AHT20+BMP280 si spegneva (D3 basso
e in hold), ma **SDA e SCL restavano alti**: il modulo si alimentava dalle
linee I²C attraverso i suoi pull-up e i diodi di protezione dei chip. Circa
1 mA per tutto il sonno, cioè circa l'80% del consumo del nodo. Questo
corregge il 17/09, dove «sensori accesi nel sonno» era stato escluso
guardando il ΔT col nodo a muro: 1 mA a 3,3 V sono 3 mW, troppo pochi per
scaldare la scheda in modo visibile. Il carico costante da ~0,6 mA ipotizzato
allora come seconda lettura c'era davvero, ed era ancora più grande.

**La `v21`** porta SDA (GPIO6) e SCL (GPIO4) **bassi e in hold** nel sonno,
come il VCC del modulo. Ora `gpio_deep_sleep_hold_en()` serve davvero: GPIO6
non è un pin RTC. Al risveglio gli hold si rilasciano in `sensorPower(true)`
prima di `Wire.begin`. Prima di dormire non si aspettano più i 300 ms di
scarica dei condensatori: nel sonno si scaricano da soli. Caricata via OTA
alle 18:33 nella finestra dopo un reinnesto. Dopo il caricamento: `fw` =
`v21`, sonno acceso, intervallo 300 s, AHT e BMP presenti. Primo risveglio
alle 18:43:58 con valori nuovi, nessun riavvio, nessun pacchetto perso. La
`v20` resta in `firmware/MeteoNode_C3/` per un eventuale ritorno indietro.

**Cosa resta.**

- **0,12 mA sono ancora ~3 volte i 44 µA** della XIAO da sola. Sui 20 mA il
  margine è ±50 µA, quindi il valore vero sta fra ~70 e ~170 µA. Per sapere
  dove vanno serve lo shunt da 100 Ω letto sui mV, o un tester con la
  portata µA.
- **Per un anno servono ≤ 4 mAh/giorno.** Con il sonno a ~3 mAh/giorno, il
  peso maggiore sono ormai i risvegli. Le leve: intervallo più lungo, veglia
  più corta, il backoff della voce 44 del backlog.
- **La capacità delle celle resta ignota.** La cella 1, ricaricata con un
  tester USB dei mAh, la direbbe in un colpo solo. Il consumo reale ora è noto,
  quindi dalla scarica della cella 2 con la `v21` si potrà ricavare anche la
  capacità: deve durare **~3–4 volte** la cella 1.
- Durante la misura la cella segnava 3949–3954 mV contro i 4004 di prima:
  i contatti della breadboard. Dopo la misura la cella è tornata innestata
  direttamente nel nodo.

## Aggiornamento del 2026-09-17 — la marea aveva un gradino a mezzanotte (hub `v76`), e la cella rallenta

**La tabella della marea conteneva un falso.** `daily_marea()` toglieva a ogni
ora la media del giorno, ma non la **pendenza** del giorno. Un giorno in cui
la pressione scende di 4 hPa passa il filtro dei giorni quieti (≤ 5 hPa), e
le sue prime ore escono «alte» e le ultime «basse»: un dente di sega col
gradino sempre fra le 21 e le 22 UTC, cioè alla mezzanotte locale dove i CSV
si spezzano. Sulla scheda: `marea_tab` −22 alle 21, **+51 alle 22**. Fra
mezzanotte e le tre la correzione del Δ3h valeva −0,6…−0,8 hPa, oltre la
soglia di 0,5 della «lieve discesa».

- **Come si è visto**: guardando i 24 valori, che è il motivo per cui la `v64`
  li espone. Un gradino da 0,73 hPa in un'ora non è un fenomeno fisico.
- **Replica esatta prima di correggere**: `tools/marea_simula.py` rifà il
  firmware passo per passo (ordine dei nodi, filtri, `float`, aritmetica
  intera) sui CSV veri dal 27/08 dà la tabella della scheda **identica**, 24
  valori su 24, 33 giorni, 1,76 hPa. Solo dopo lo si è usato per provare la
  cura.
- **La cura (`v76`)**: prima delle medie orarie si toglie la **retta fra il
  primo e l'ultimo campione**. Non una regressione: una marea di periodo 24 h
  vale lo stesso ai due capi del giorno, mentre la retta ai minimi quadrati se
  ne mangia un pezzo (su una marea sintetica pura inventa −1,34 hPa/giorno di
  pendenza; gli estremi −0,04).
- **Secondo difetto, trovato leggendo il codice**: ogni data entrava **una
  volta per nodo**. Due sensori a pochi metri non sono due prove della stessa
  giornata: col peso a 1/8 la tabella ricordava quattro giorni invece di otto.
  Ora una data entra una volta sola, dal primo nodo che la chiude buona, e solo
  se viene dopo l'ultima entrata.
- **Risultato sui dati**: gradino da +0,73 a −0,07 hPa; ricompare il secondo
  massimo delle 23 locali (la S2 da manuale, già vista a mano l'8/09); residuo
  ciclico del Δ3h corretto da **0,41 a 0,12 hPa**; previsione, calcolata
  giorno per giorno con la tabella che la scheda avrebbe avuto, **+1,6 punti**
  sul nodo a muro e **+2,1** su quello a batteria (dal 01/09, ~4500 casi
  ciascuno). Poco, ma nello stesso verso su entrambi.
- **Il magic NVS passa a `MAR3`**: la tabella vecchia non si distingue da una
  buona se non guardando i valori uno per uno, quindi si butta. Dopo l'OTA va
  lanciato `POST /api/nodi/riepilogo/rifai`, che la ricostruisce dai giorni
  sulla card. **Tabella attesa dal simulatore** (18 giorni, 1,73 hPa, ultimo
  16/09): `1 -8 -25 -32 -26 9 23 53 83 88 58 27 -4 -37 -61 -76 -85 -69 -25 10
  23 27 20 13`. Se la scheda dà altro, il C e il modello non coincidono.
- **Provato sulla scheda lo stesso giorno**: OTA alle 07:58 (9 s), `rifai`
  finito in meno di 20 s, e `marea_simula.py --confronta` ha detto
  **IDENTICA** contro il modello `v76`, 24 valori su 24. I riepiloghi rifatti
  sono identici byte per byte a quelli di prima: la retta tocca solo la marea.

**La cella del nodo a batteria rallenta.** Dal 14/09 verso le 20 la tensione
scendeva di **−12,9 mV/giorno** contro i −1,5 dei cinque giorni prima; dal
16/09 mattina **−6,1**, e −5,8 nelle ultime 12 ore (3978 mV, livello 4/5, il
17/09 alle 07). Escluse come cause, sui campioni grezzi: risvegli in più
(nessun salto di `seq`), veglia più lunga (il periodo misurato dall'hub, che è
veglia + 300 s, non si è mosso di più di 30 ms), sensori accesi nel sonno (ΔT
col nodo a muro fermo a −0,07…−0,10 °C), temperatura e umidità. Restavano due
letture: la cella che attraversa un tratto più ripido della sua curva, o un
carico nuovo da ~0,6 mA sulla millefori. Un carico continuo darebbe una
**retta**; una pendenza che si dimezza da sola è ciò che prevedeva la prima.
Sono solo 24 ore, e i blocchi da 12 h oscillano molto: da ricontrollare il
18-19/09 prima di chiudere la questione.

## Aggiornamento del 2026-09-14 — la cella sopra la curva tipica, e una frase sbagliata

**`/batteria` ha una sezione nuova, «Sulla curva tipica di una Li-ion»**
(solo pagina sulla card, nessun OTA: l'hub resta `v75`). La curva della cella
del nodo a batteria è disegnata sopra **due** curve di scarica tipiche delle
18650 (tensione a riposo contro carica residua): una col tratto piatto a metà,
una quasi lineare. Sono due apposta, perché fra loro differiscono più di quanto
i nostri dati sappiano distinguere.

- **Come si allineano**: ogni media da 6 ore del partitore diventa una carica
  stimata su ciascuna curva, e su quella si fa una retta. Ne escono **dove sta
  la cella oggi** e **a che ritmo scende**, e la curva si prolunga fino
  all'ultima tacca. La retta si fa sulla carica e non sui millivolt: una retta
  sulla tensione proietterebbe il tratto di adesso dritto attraverso il piatto
  e il ginocchio, cioè proprio quello che la curva tipica sa e noi no.
- **Primo risultato, 14/09** (19 medie, 4,5 giorni di partitore): cella in
  servizio da **21,5 giorni** (dal 23/08 alle 21:12 a 4,18 V, mai ricaricata),
  carica stimata **83–84 %**, ritmo **0,17–0,18 % al giorno ±0,03**, ultima
  tacca (3,35 V) fra **13 e 18 mesi**. Con 1500–2200 mAh reali sono
  2,6–3,9 mAh al giorno, cioè 0,11–0,16 mA medi, **meno** dei ~6,5 mAh stimati
  a tavolino il 24/08. Scarto medio delle curve dai dati: 0,6 mV.
- **Il ritmo di oggi non spiega l'inizio**. Riportate indietro al 23/08, le
  curve fanno partire la cella da ~4,045 V, mentre il multimetro diceva 4,18.
  Il resto l'hanno consumato la prima settimana (cadenza a 60 s, riavvii di
  sicurezza) e l'assestamento di una cella appena carica.
- **Le letture al multimetro sono scritte nella pagina** (`DIARIO_CELLE`,
  legate al MAC): sulla card non ci sono. Si disegnano ma non entrano nella
  retta, perché lo strumento è un altro e la risoluzione è 10 mV. Una
  **ricarica** (salita di almeno 30 mV fra un giorno e l'altro o dentro un
  giorno) fa ripartire la scarica e mette da parte il diario.
- **Quello che la renderebbe una misura** è la capacità vera della cella: si
  può ricavare alla prima ricarica, contando i mAh con un tester USB (il
  caricatore della XIAO è lineare, quindi la corrente in ingresso è circa
  quella che entra nella cella).

**CORREZIONE**: qui sotto è scritto due volte (30/08 e 01/09) che il dato utile
arriverà «sotto i 3,9 V, dove la curva torna a pendere». Sulle curve tipiche
di queste celle vale il contrario: il tratto **piatto** sta fra circa 3,87 e
3,74 V, dove la tensione dice meno che mai, e la discesa ripida arriva solo
sotto ~3,7 V. La zona 4,1–3,95 V in cui sta la cella oggi vale 8–12 mV per
punto di carica, quindi è **più** informativa dei prossimi mesi. La pagina
`/batteria` e le soglie del firmware lo dicevano già giusto: il testo sbagliato
era solo in questo diario.

## Aggiornamento del 2026-09-04 (7) — `v57`: la pagina di analisi con ECharts, e la riserva che resta

Sei viste al posto di tre, grafici interattivi, e una libreria vera al posto
dei path SVG scritti a mano.

### La libreria la scarica il BROWSER, non la scheda

`/analisi` carica **ECharts 5.5** da `cdn.jsdelivr.net`. L'hub continua a
servire solo HTML e dati: il milione di byte della libreria non passa mai dal
suo web server (che è **sincrono**, e mentre serve non raccoglie i pacchetti
dei nodi). Verificato dalla LAN di casa: **1,03 MB in 0,69 s**, e poi resta
nella cache del browser.

**Il prezzo è una dipendenza da internet lato client**, ed è per questo che i
grafici SVG di prima **sono rimasti nel file** come riserva: se la libreria non
arriva entro 7 secondi, la pagina disegna come faceva prima e lo scrive in
chiaro. Il caso cattivo non è "niente rete" — lì l'errore arriva subito — ma
"rete che c'è e non risponde": senza timeout la pagina resterebbe a fissare il
vuoto senza spiegare niente.

### Le sei viste

| vista | cosa risponde |
|---|---|
| **Per giorno** | com'è andata giorno per giorno: banda min/max, completezza, pressione con la variazione a 24 h, umidità e rugiada |
| **Andamento** | la serie continua su più giornate, con **zoom e pan** |
| **Confronto giorni** | fino a **tre** giornate sovrapposte sulle stesse 24 h |
| **Confronto nodi** | tutti i nodi nella stessa finestra, più la tabella degli scarti medi |
| **Mappa oraria** | heatmap ora × giorno: le colonne mostrano il ciclo giorno/notte, le righe come cambia da un giorno all'altro |
| **Distribuzione** | quante ore a ciascun valore, con mediana, media, scarto tipico e 10°/90° percentile |

La **mappa oraria** è quella che dice cose che le altre non dicono: il ciclo
giornaliero si legge in verticale e le anomalie saltano fuori come macchie.

### Cosa NON è cambiato, di proposito

- **I giorni incompleti restano segnati** anche con la libreria nuova: nella
  vista per giorno i punti dei giorni sotto soglia hanno un simbolo, e la barra
  della completezza resta un grafico a sé. Era la regola della `v52` e vale
  ancora: nascondere un buco è la strada comoda.
- **Un cesto senza dati resta `null`** e la linea **si interrompe**
  (`connectNulls:false`). ECharts di default unirebbe i punti attraverso il
  buco, che è esattamente la bugia da evitare.
- **La decimazione resta a bordo**: la libreria disegnerebbe anche 20.000
  punti, ma sarebbero 160 kB fuori da un server sincrono.

### Provata senza browser, in entrambi i modi

Un finto ECharts che **cattura le opzioni** invece di disegnarle: tutte e sei
le viste costruiscono serie con il numero di punti giusto, **senza `NaN` né
`undefined`**. Poi lo stesso giro con la libreria assente, per provare la
riserva: nessuna vista resta vuota. Rifatto infine sulla pagina **scaricata
dalla scheda**.


## Aggiornamento del 2026-09-04 (6) — `v55`-`v56`: il controllo costava piu' del lavoro

Due cose trovate **spiegando** il riepilogo giornaliero, non usandolo.

### `"riepilogo"` compariva fra i giorni scaricabili (`v55`)

`sd_list_remote_days()` consegnava qualunque `.csv` nella cartella del nodo, e
da `v50` lì dentro vive anche `riepilogo.csv`: finiva nell'elenco delle date
come se fosse il giorno *"riepilogo"* — un pulsante che promette una giornata e
scarica un'altra cosa. Ora passa solo ciò che è davvero una data
(`sd_name_is_safe`, la stessa guardia usata quando una data arriva dalla rete).

### Il controllo del cambio giorno costava il 12,8 % della CPU (`v56`)

Domanda dell'utente: *«non è tanto fare il controllo ad ogni giro di loop?»*.
Era una buona domanda, e la risposta era **sì**.

`riepilogoTick()` girava ad ogni giro e chiamava `rtctime_format()` —
`localtime_r` + `strftime` — **prima** di guardare se ci fosse qualcosa da
fare. Misurato sull'hardware aggiungendo un contatore di giri:

| | prima | dopo |
|---|---|---|
| µs per chiamata | **132** | **2** |
| % di CPU del loop | **12,83 %** | **0,20 %** |
| giri di loop al secondo | 972 | **1000** |

Il 12,8 % della CPU per rispondere a una domanda che cambia risposta **una
volta al giorno**. Ora l'orologio si guarda ogni **10 s** quando non c'è niente
da chiudere; la guardia vale **solo** in quel caso, quindi appena c'è un giorno
da fare si torna a passare ad ogni giro e gli arretrati non aspettano. Nel caso
peggiore una giornata si chiude 10 s dopo mezzanotte, su 86400 che ha per farlo.

**I giri/s saliti da 972 a 1000 sono la conferma indipendente**: il loop gira
più veloce perché non spreca più quel tempo. E `loop_giri_s` resta esposto,
perché è il **denominatore** di ogni ragionamento sul costo di una cosa fatta
"ad ogni giro" — senza, non si sarebbe potuto dire *quanto* costava, solo che
"sembrava tanto".

**La lezione, che vale oltre questo caso**: in un `loop()` cooperativo, il costo
di una funzione non è quello che fa quando lavora, ma quello che fa **quando
non ha niente da fare** — moltiplicato per mille volte al secondo. E il modo di
saperlo è misurare, non guardare il codice.


## Aggiornamento del 2026-09-04 (5) — `v54`: i selettori vuoti, e un controllo che si autoassolveva

Sintomo riferito: *«i selettori del range delle date non mostrano i giorni
disponibili»*. In JavaScript non c'era niente da trovare — riprodotto il
caricamento con un DOM finto, i select **si riempivano**.

### La causa era nel CSS, e non somiglia al sintomo

`[hidden]{display:none}` lo mette il **foglio di stile del browser**, che ha
priorità **minore** di qualunque regola d'autore. Con `.barra{display:flex}` le
due barre marcate `hidden` **non si nascondevano mai**: si vedevano da subito,
con i select vuoti perché `mostraVista()` non era ancora stata chiamata. Da
fuori è identico a "i selettori non si popolano", ma il difetto non è nel
codice che li popola — è che non dovevano essere lì.

Corretto con `[hidden]{display:none!important}`. Sistemato anche un caso di
gara vero: i riepiloghi arrivano da due richieste in fila, e chi cambiava scheda
nel frattempo restava con i select vuoti **per sempre**, perché `carica()`
terminava chiamando `disegna()` (la vista iniziale) invece della vista attiva.

E un elenco vuoto ora **dice quale delle due cause è**: riepiloghi non ancora
arrivati, oppure quel nodo non ha giorni chiusi. Due select vuoti si
somigliano e non spiegano niente.

### Il controllo che si autoassolveva

`www/gen_page.py` ora avvisa quando una pagina usa `hidden` senza una regola per
`[hidden]` mentre delle classi impostano `display`. Alla prima prova **non ha
avvisato**: cercava la stringa `[hidden]` e la trovava **dentro il commento che
spiegava il difetto**.

*Un controllo che legge la documentazione invece del codice non controlla
niente.* Ora toglie i commenti prima di cercare e pretende una **regola**
(`[hidden]` seguito da una graffa), non una stringa. Provato in entrambi i
versi — tace con la regola, avvisa senza — perché un controllo che non si è
visto scattare è un controllo di cui non si sa niente. È la stessa disciplina
di `prova-canale` e `POST /api/prova/blocco`.


## Aggiornamento del 2026-09-04 (4) — `v53`: andamento continuo, confronto giorni, e i piedi che mancavano

### Prima: i due piedi dimenticati, e perché non si trovavano a mano

Aggiungendo `/analisi` in `v52` avevo sostituito il piede **in un formato solo**
(`<nav>`), e nel firmware ce n'è un secondo (`<p class="muted">`). Sono rimaste
indietro **due pagine su nove — fra cui la home**. Il difetto è invisibile per
costruzione: le pagine dimenticate sono proprio quelle che non si aprono.

Ora c'è **`tools/controlla_piedi.py`**, che estrae ogni blocco HTML in PROGMEM
più i tre `.html` e verifica che tutti portino le sei voci. Esce con codice 1 se
manca qualcosa, quindi si può mettere in un hook. Nove pagine, zero mancanti.

**E non bastava.** Con i sorgenti a posto e il firmware caricato, nella home il
link **continuava a non esserci** — perché `/` è servita dalla `dashboard.html`
sulla **card**, caricata ai tempi della `v44`, e il file nel repo è *solo un
sorgente*: l'OTA non la tocca. Il campo `fw_caricata` di `/api/pagine/elenco` lo
diceva già (`v44` contro `v53`), ma nessuno lo guardava.

Da qui il secondo modo dello script: **`--host <ip>`** scarica le pagine **come
le serve la scheda**, elencandole da `/api/pagine/elenco` — quindi vede anche
quelle sostituite dalla card — e segnala quelle caricate con un firmware
diverso da quello che gira. **Quando i due modi divergono, ha ragione la
scheda.**

### La lettura dei CSV era il collo di bottiglia, e si vedeva

`leggiRiga()` chiamava `File::read()` **un byte alla volta**, e su SPI ogni
chiamata attraversa il driver della card. Ora c'è **`sd_read_remote_day()`** in
`sd_logger`: legge a blocchi di 512 byte e restituisce le righe **già parsate**.

| | prima | dopo |
|---|---|---|
| riepilogo di un giorno a 60 s | **2125 ms** | **367 ms** |
| `loop_lenti` | 1 | 0 |

**È anche l'unico posto dove ora si interpreta quel formato**: lo stesso parser
stava copiato in `seedNodoDaCsv()` e in `riepilogoDaCsv()`, e una colonna
aggiunta un domani avrebbe dovuto essere ricordata in due punti. La prova che
il refactor non ha cambiato niente: rifacendo i riepiloghi, **gli stessi
identici valori** di prima.

### `GET /api/nodi/serie` — la decimazione si fa a bordo

Il riepilogo risponde a *«che mese è stato»*; questa risponde a *«come sono
andate queste settantadue ore»*, che vuole i dati **orari**.

**Perché non si scaricano i CSV e basta**: sette giorni sono ~160 kB che
uscirebbero da un WebServer **sincrono** un chunk per volta, e per tutto quel
tempo l'hub non preleva i DATA dal driver ESP-NOW, che ne tiene **uno solo** per
nodo. Aggregando a bordo escono ~12 kB — e su un grafico da 900 px i 2016 punti
di una settimana non sarebbero comunque distinguibili: è banda spesa per pixel
che non esistono.

**Misurato**: 4 giorni, 1015 righe lette dalla card, **395 ms** in tutto
(rete compresa) e **5,6 kB** scaricati invece di ~83 kB.

Ogni cesto porta **media, minimo e massimo**: la media da sola nasconderebbe
proprio i picchi, cioè la ragione per cui si guarda un grafico. Un cesto senza
dati è `null` e **mai uno zero** — stessa regola dei campi vuoti nel CSV.

Tetto di **14 giorni**, e non è prudenza generica: ogni giorno è una lettura di
CSV dentro un handler HTTP, e il `loop()` sta fermo per tutto il tempo.

### Le due viste nuove

- **Andamento continuo**: la serie concatenata su più giornate, banda min/max
  più la media. La linea **si interrompe sui buchi** invece di tirare dritto —
  un segmento sopra un'ora senza dati direbbe che la temperatura è passata di
  lì, che nessuno ha misurato. L'asse porta **l'ora vera**, non «-3 g».
- **Confronto giorni**: due giornate sovrapposte sulle stesse 24 ore, con la
  tabella delle differenze presa dai riepiloghi **già in RAM** (nessuna
  richiesta in più). L'asse è l'**ora del giorno**, perché la domanda è se le
  due giornate si somigliano come *forma*. Si distinguono per **tratto** —
  pieno e tratteggiato — non per colore: la stessa regola del pannello e-ink,
  e resta leggibile stampata o daltonica.

Provate come la `v52`: la pagina **scaricata dalla scheda** eseguita in node
contro le risposte vere. Niente `NaN`, niente `undefined`, la linea spezzata sui
36 cesti vuoti e la legenda che li dichiara.


## Aggiornamento del 2026-09-04 (3) — `v52`: la pagina di analisi

I riepiloghi esistevano da un'ora e si leggevano come CSV. `/analisi` li
disegna: banda min/max con la media per temperatura, pressione e umidità,
barre della completezza, i record del periodo e la tabella completa, con
selettore del nodo e del periodo. **Una richiesta per nodo** invece di una per
giorno — che è tutto il motivo per cui il riepilogo esiste.

### La regola che tiene in piedi la pagina

**I giorni incompleti restano visibili e segnati**: cerchio nel grafico, riga
arancione in tabella, avviso in testa con l'elenco. Nasconderli o "aggiustarli"
sarebbe rifare con la grafica esattamente l'errore che la colonna
`completezza_pct` serve a evitare — e sarebbe la strada comoda, perché un
grafico senza buchi è più bello. Toglierli farebbe sparire anche l'informazione
che sono mancati.

Sui dati veri se ne vedono subito due: il **27/08 al 24,6 %** (giorno della
migrazione all'hub) e il **31/08 al 75,4 %**.

### Scelte tecniche

- **Grafici SVG scritti a mano, nessuna libreria**: la scheda non ha internet e
  la pagina dev'essere un file solo. Stessa scelta dei grafici di `MeteoNode_C3`.
- **Sostituibile dalla card** (`/www/analisi.html` via `/pagine`), ed è il caso
  d'uso per cui quel meccanismo è nato: una pagina di grafici si itera molte
  volte, e ogni giro non deve costare un OTA — che si porta dietro il riavvio,
  il pannello che torna alla pagina dei nodi e i contatori azzerati.
- **La sorgente è una sola.** `www/gen_page.py` è diventato **parametrico**
  (prima serviva solo `dither`) e l'hook di Claude Code rigenera l'header da
  sé: due copie a mano divergerebbero al primo ritocco, e la differenza si
  vedrebbe solo confrontando la pagina della scheda con quella sul PC.

### Provata senza browser, sui dati veri

La pagina **scaricata dalla scheda** (non il sorgente locale) è stata eseguita
in node contro il CSV vero dell'hub:

- 8 giorni interpretati correttamente;
- **zero campi vuoti letti come zero** — restano `null`, quindi buchi e non
  misure che nessuno ha fatto;
- SVG **senza NaN né `undefined`**;
- **due cerchi**, cioè esattamente i due giorni parziali;
- record corretti: più caldo 28,1 °C il 03/09 alle 20:42, più freddo 24,8 °C il
  31/08 alle 07:18.

È la verifica che conta più di un'occhiata nel browser: prova il parsing e la
generazione dei path, che è ciò che può rompersi in silenzio.

### Il piede di navigazione ha una voce in più

`/analisi` va aggiunta in **tutti** i posti che portano il piede — `web_ui.cpp`
(tre `<nav>`), `net_ota.cpp`, `www/dashboard.html` e `www/dither.html` (che
rigenera `dither_page.h`). È il prezzo, già documentato, di non avere un
template condiviso: se una pagina resta indietro, da lì non si raggiungono più
le altre se non digitando l'URL a memoria.


## Aggiornamento del 2026-09-04 (2) — `v50`-`v51`: il riepilogo giornaliero

La voce 3 del backlog, chiesta perché «di notte il pannello non si aggiorna e
c'è tempo per fare i conti». La premessa era in parte sbagliata e non importa:
i **nodi** trasmettono di notte esattamente come di giorno, quindi il loro
carico non cambia; è l'**hub** ad avere le mani libere. E il costo non era
comunque il problema — il motivo per farlo a fine giornata è che **a mezzanotte
il dato è completo**, non che ci sia tempo.

### Non è un timer a mezzanotte, ed è la scelta che lo rende affidabile

Una riga prodotta da un timer **sparisce per sempre** se in quel minuto la
scheda è spenta, sta aggiornandosi o è appena ripartita — e l'assenza di una
riga non somiglia a un guasto, quindi nessuno se ne accorgerebbe mai. Il giorno
si chiude invece **quando ci si accorge che ne è cominciato uno nuovo**, e si
recuperano tutti quelli rimasti indietro. Idempotente per costruzione: dopo
qualunque assenza l'hub rimette in pari lo storico da solo.

**Un giorno per giro**, a turno fra i nodi: leggere e aggregare un CSV sono
~23 kB dalla card, e farne diciotto di fila (il backfill iniziale) terrebbe
fermo il `loop()` — e con lui il WebServer, l'OTA e il prelievo dei DATA dal
driver ESP-NOW, che ne tiene **uno solo** per nodo. È la stessa regola del
WELCOME uno per giro della `v44`.

### I due difetti trovati dai dati veri, non dal ragionamento

**1. La cadenza di oggi non vale per i giorni di ieri.** La prima versione usava
la cadenza appresa dall'hub. Sbagliato, e i dati lo hanno gridato: il nodo a
muro stava a **60 s fino al 26/08** e a 300 s dopo, quindi i giorni di fine
agosto hanno ~1440 campioni e quelli di settembre ~288. Usare i 299 s di oggi
per il 28/08 avrebbe scritto una completezza del **497 %**, una volta sola,
dentro una riga che nessuno riscrive più. La cadenza si deduce ora **dal giorno
stesso**, come **mediana** dei delta fra campioni consecutivi — mediana e non
media per lo stesso motivo della `v44`: un delta che scavalca un buco è un
multiplo del periodo.

**2. La rugiada media non è la rugiada delle medie**, ed è vero — ma la
differenza **misurata** sui giorni veri è `+0,020..+0,031 °C`, sempre dello
stesso segno (è Jensen, non rumore). Sono tre centesimi di grado: la si fa
giusta perché non costa niente farla giusta, non perché quel numero cambi una
decisione. Il commento nel codice ora porta il numero invece dell'aggettivo.

### Il numero che giustifica tutta la feature

| giorno | campioni | cadenza dedotta | completezza |
|---|---|---|---|
| 27/08 | 354 | 60 s | **24,6 %** |
| 28/08 | 1437 | 60 s | 99,8 % |
| **31/08** | **1086** | **60 s** | **75,4 %** |
| 02/09 | 289 | 300 s | 100,3 % |

Il 31/08 mancava **un quarto dei dati**, e il 27/08 tre quarti (è il giorno
della migrazione all'hub). Senza quella colonna il minimo di quei giorni
avrebbe avuto lo stesso identico aspetto di quello di una giornata piena — che
è esattamente ciò che la voce 28 del backlog chiamava *«prerequisito di tutte
le statistiche»*.

**Sopra il 100 % ci si va, e non si tappa**: la cadenza è stimata, quindi un
secondo di errore su 300 vale già un campione al giorno. Cappare a 100
nasconderebbe proprio il caso in cui la stima si è spostata — e una completezza
che non supera mai il 100 % non è più una misura, è una rassicurazione. Per lo
stesso motivo la colonna **`cadenza_s` sta nel CSV**: senza, la completezza
sarebbe un numero di cui non si può verificare la base.

### La via di rientro, che serve più di quanto sembri

`POST /api/nodi/riepilogo/rifai` cancella il riepilogo e lo fa ricostruire.
Una riga di riepilogo **non viene mai riscritta**, quindi senza questo un
giorno calcolato male — formato cambiato, difetto corretto dopo — resterebbe
sbagliato per sempre e l'unico rimedio sarebbe smontare la card. È servito
subito: le righe della `v50` avevano `attesi` a zero, e la `v51` le ha rifatte
tutte in una ventina di secondi.

Il lavoro **non** si fa nell'handler: si cancella e si lascia ricostruire dal
`loop()`, un giorno per giro. Rifare nove giorni dentro una richiesta HTTP
terrebbe fermo il server.

### Costo misurato

`loop_max_ms` **2125 ms**, fase `riep`: è il giorno a 60 s, 1440 righe e ~115 kB
letti dalla card. Sta sotto il watchdog (60 s) e sotto un refresh completo del
pannello (2630 ms), che è già accettato come normale — ma è **più di quanto
stimato** (~500 ms), e vale la pena saperlo. A regime si chiude **un giorno al
giorno** e con la cadenza attuale sono ~0,4 s. Se un domani desse fastidio, il
punto da guardare è `leggiRiga()`, che legge un byte per volta dall'SPI.


## Aggiornamento del 2026-09-04 — `v18` del nodo: il trend che non poteva esistere

Trovato durante un controllo di routine di hub e nodi, che era tutto verde:
conto incrociato esatto (474 pacchetti = 474 righe), zero persi, watchdog
armato, pannello che disegna. L'unica stonatura era un campo della pagina del
nodo a muro: `delta_3h: null` e «raccolgo dati: servono tre ore di storico»
**dopo 16,5 ore di uptime e 199 letture**.

### Non era «non ho ancora abbastanza dati», era una fase disgiunta

Lo storico del nodo è un anello di slot da **120 s**; il trend legge lo slot a
**tre ore**. Con l'intervallo di misura a **300 s** solo due slot su cinque si
riempiono, e i pieni cadono sulle fasi **{0, 2} modulo 5**.

Il conto che spiega tutto sta in una riga: `aggiornaTrend()` gira subito dopo
`histFeed()`, cioè **mentre si sta misurando**, e lì `back = 0` è l'ultimo slot
già *chiuso* — quindi lo slot cercato non è 90 posizioni indietro rispetto a
quello corrente, ma **91**. E `91 modulo 5 = 1`, quindi le fasi cercate sono
**{4, 1}**: **disgiunte da {0, 2}**. Non è che capitasse spesso di trovare il
vuoto — **non poteva capitare mai**.

Verificato sullo storico vero scaricato dal nodo, non dedotto: **199 misure su
199** trovavano lo slot vuoto, zero eccezioni.

### Perché è rimasto invisibile per più di una settimana

Tre cose l'hanno coperto, e sono la parte che vale la pena ricordare:

1. **Il trend che conta si calcola sull'hub** (`v11`, 24/08), e lì funziona
   perché i suoi slot da 10 minuti ricevono due campioni l'uno e sono tutti
   pieni. La pagina del nodo era l'unico posto dove il difetto si vedeva, ed è
   la pagina che si guarda di meno.
2. **Il messaggio d'errore era plausibile.** «Servono tre ore di storico» è
   esattamente quello che si legge su un nodo appena acceso: un guasto
   permanente indossava la faccia di uno stato transitorio normale.
3. **Ha una data di nascita precisa, e non è quella del codice**: il 26/08 il
   nodo a muro è passato da 60 a 300 s di intervallo — per la trappola del
   default NVS raccontata più sotto, quindi *senza che nessuno lo chiedesse*.
   A 60 s ogni slot da 120 s è pieno e il trend funzionava. **Una modifica non
   voluta di un parametro ne ha rotto un altro, altrove, in silenzio.**

### La correzione, e perché la tolleranza è stretta

`histVicino()` accetta il pieno più vicino entro **±3 slot** (±6 minuti su 180,
il 3,3 %) e dice **quale** ha usato. Il delta **non** si normalizza: sulle
soglie di `forecast.h` (0,5 hPa) quel 3,3 % vale 0,017 hPa, cioè non cambia mai
una classificazione, e sarebbe un conto in più da spiegare per una cifra che non
si muove.

La tolleranza resta stretta **apposta**: allargandola si finirebbe per calcolare
il trend su una finestra molto più corta, cioè a **inventare** la previsione che
quel codice si rifiuta di dare quando non sa. A parità di distanza si prende il
campione **più vecchio**, così la finestra non si accorcia mai sotto le tre ore.

**E la finestra reale si espone** (`delta_3h_finestra_s` in `/api/stato`): senza,
il giorno che la tolleranza non bastasse più si tornerebbe a «non ancora noto»
in silenzio — cioè esattamente al guasto muto appena tolto.

### Provata sui dati veri prima di caricarla

Rigiocando la nuova logica sullo storico scaricato dal nodo:

| | prima | dopo |
|---|---|---|
| trend calcolato | **0 / 199** | **164 / 199** |
| ancora ignoto | 199 | 35, **contigui e tutti nelle prime 2,83 h** |

I 35 sono il comportamento **giusto**, non un residuo del difetto: sono le prime
tre ore, in cui lo storico davvero non basta. La finestra usata è 3,000 h (82
volte) o 3,067 h (81): lo scarto reale è **±240 s**, mai i ±360 concessi.

### La lezione, che non è di questo progetto

**Una griglia a passo fisso, letta a un offset fisso, può essere
sistematicamente disallineata** — e allora non sbaglia ogni tanto: non funziona
mai. Il campanello è che il periodo di scrittura e quello di lettura non siano
in rapporto intero: 300 su 120 fa 2,5, e quel mezzo slot è tutto il guasto.
Quando il passo di una griglia e la cadenza di chi la riempie sono
**configurabili separatamente**, la coincidenza va cercata, non data per buona.

## Aggiornamento del 2026-09-03 (2) — il Blocco B: solo occhi, e il primo che ha già visto qualcosa

Le quattro voci del Blocco B di `docs/Proposte-2026-09-02.md`. Non cambiano il
comportamento di niente: **aggiungono solo occhi**, e per questo erano il blocco
con il rapporto valore/rischio migliore. Hub a `v45`, poi `v46`; nodo a `v16`.

### Il tempo di giro, e cosa ha misurato al primo colpo

`loop_max_ms`, `loop_max_dove`, `loop_max_ora`, `loop_lenti` in `/api/stato`,
trapiantati da `EnvNode_C3` — che è spenta dal 31/08, quindi la misura stava
sulla scheda che bloccava di meno e non su questa, che di mestiere si ferma.

**Il pannello non entra nel massimo**, ed è deliberato: 2,6 s lì sono normali e
coprirebbero per sempre tutto il resto, che è la parte interessante. Si misurano
le quattro fasi che vengono **prima di qualunque disegno** — `web`, `nodi`,
`seed`, `bottone` — che sono anche tutto ciò che nel `loop()` può bloccare senza
doverlo. Il tempo del disegno ha già due posti suoi, `epd_ultimo_ms` e il
registro dei refresh sulla card.

Venticinque secondi dopo l'accensione aveva già il suo primo dato:

```
loop_max_ms=1325  dove='seed'  ora=2026-09-03 08:04:44  lenti=1
```

Cioè `seedForecastDaSD()`, la ricostruzione dello storico dai CSV al boot:
**1325 ms**, una volta per accensione. Non è un guasto ed è tempo speso bene —
è la funzione che dopo un riavvio evita tre ore di «non ancora noto» — ma
adesso è un numero invece che un'ipotesi. La soglia dei «lenti» è a 500 ms,
circa metà del refresh parziale più corto.

### Il watchdog, e il baratto che comporta

Fino a `v44` `app_reset_reason()` traduceva `WDT_TASK`, `WDT_INT` e `WDT`, e in
tutto lo sketch non c'era una sola chiamata a `esp_task_wdt_add()`: **tre
stringhe che non potevano comparire**, una diagnosi scritta per un meccanismo
che non esisteva.

**Il baratto va conosciuto.** Il core inizializza già il TWDT a 5 s con l'idle
task di CPU0 iscritto, e il timeout è **uno solo** per tutto il TWDT: portarlo a
60 s allunga anche quella protezione. Si accetta, perché copre uno scenario in
cui la radio è comunque morta e cambia solo quanto in fretta si riavvia, mentre
si guadagna la protezione del `loop()`, che non aveva niente ed è dove sta il
rischio vero. L'idle di CPU0 resta **iscritto**: si allunga, non si spegne.

Sessanta secondi e non meno perché il caso legittimo più lungo è il budget di
invio di un file (20 s) più una `write()` bloccata dentro il core (~10 s). Un
timeout stretto trasformerebbe un download lento in un riavvio.

**Durante l'OTA il watchdog si alimenta invece di sospenderlo**, dalla callback
di progresso: così resta armato anche lì, e un aggiornamento che si pianta
davvero viene comunque ripreso.

**Sul nodo vale di più che sull'hub**, e il conto lo dice: un hub bloccato perde
dati, un nodo bloccato **non si riaddormenta** e svuota una cella da 1500 mAh in
**~21 ore** (WiFi acceso, ~70 mA) contro i mesi che dovrebbe durare. E la rete
di sicurezza non aiuta, perché sta *dentro* il percorso del sonno e si esegue
solo se il codice sta girando — che è precisamente ciò che non succede.

Lì i timeout sono due: 60 s nella finestra di veglia, **20 s** nel ciclo di
risveglio, disarmato prima di `esp_deep_sleep_start()` (quella non torna, e un
watchdog iscritto a un task che non esiste più sarebbe un riavvio a caso).

**Venti e non dieci, come avevo scritto.** Il documento proponeva 10 s contando
la veglia misurata di 0,68 s; ma il caso peggiore *legittimo* di un risveglio è
~9 s — 4 s di `PAIRING_MS`, ~2,6 s di ricerca del canale su tredici canali,
più misura e invio con i ritentativi — e dieci secondi ci passerebbero dentro,
producendo riavvii falsi proprio nei risvegli difficili. Contro un blocco vero,
20 s e 10 s si equivalgono.

### `wdt_armato`, cioè la ragione della `v46`

`v45` era già in servizio da due minuti quando è arrivata `v46`, per una riga
che vale il giro in più: **un watchdog configurato male e uno giusto sono
indistinguibili da fuori finché non serve**, e quando serve è tardi. Il log di
boot di questa scheda non è leggibile via USB (si ferma a 256 byte), quindi il
`[wdt] armato` sulla seriale non lo vedrebbe nessuno.

`/api/stato` riporta ora `wdt_armato` e `wdt_timeout_s`, e `/api/salute` alza un
avviso se è falso. Non prova che il riavvio funzioni — per quello serve un
blocco vero — ma prova che il task `loop` **è iscritto**, che è la metà che si
può sbagliare in silenzio. Sulla scheda: `armato=True, timeout=60 s`.

### Il diario degli eventi

`/eventi/AAAA-MM.csv` sulla card, `GET /api/eventi?m=AAAA-MM` (senza `m` è il
mese corrente). Una riga per **transizione**: boot, primo sync NTP, un nodo che
tace, un nodo che torna, la card che rifiuta righe, un OTA, la finestra di
associazione.

Esiste perché almeno tre indagini raccontate in questo documento sono state, in
sostanza, la ricostruzione a mano di un diario che nessuno teneva: il buco di
456 s del 24/08, l'uptime di 0,7 h del 30/08, i dodici minuti muti dell'01/09.
Tutte e tre hanno la stessa forma — l'evento è passato e l'unica traccia che ha
lasciato è indiretta. I contatori in RAM dicono **quanto**, mai **quando**.

Tre scelte che lo tengono leggibile:

- **una riga per cambio di stato, mai una per campione.** `nodo_muto` si scrive
  quando il nodo *diventa* muto, non finché lo è. La card che rifiuta scrive una
  riga sola per serie, e una quando riprende.
- **un tetto per tipo** (dieci righe l'ora) e le soppressioni **dichiarate**:
  alla fine della finestra esce una riga che dice quante ne mancano. Mai un
  silenzio.
- **l'ora dev'essere vera.** Il boot capita *prima* del primo sync NTP, quindi
  non si può datare quando succede: si tiene da parte e si scrive appena
  l'orologio è vero, portandosi dietro quanti secondi erano passati. Una riga
  datata con l'ora di compilazione — identica ad ogni riavvio — non è un dato
  salvato, è un dato falsificato.

Le prime due righe scritte, che sono anche la prova che il meccanismo funziona:

```
2026-09-03T08:04:43,ntp,orario sincronizzato dopo 10 s di accensione
2026-09-03T08:04:43,boot,SW n.50 fw=v45  ripartita 10 s fa  ora NTP
```

### L'ascolto durante l'associazione

`GET /api/pairing/ascolto`: i MAC sconosciuti sentiti di recente, con **RSSI**,
da quanto, quante volte, e **perché non sono diventati un nodo**.

L'informazione c'era già e veniva buttata via **due volte**, in
`hub_on_new_peer()`: un `return` silenzioso fuori dalla finestra di pairing, e un
altro quando il payload non si parsa. E l'RSSI arriva in `info->rx_ctrl` — il
commento in `EspNowLink.h` diceva che non è disponibile, ed è vero del *wrapper*
Arduino, non di questo callback.

Adesso si annota **sempre, anche fuori dalla finestra**: contare non è adottare.
L'hub resta sordo — quella scelta non cambia — ma smette di essere anche
ignaro, e diventa possibile la frase che prima non si poteva dire: *«un nodo
sconosciuto sta cercando un hub, RSSI −62, otto secondi fa: apri
l'associazione»*.

Gli esiti distinguono la **lunghezza** dalla **versione** guardandole
separatamente, perché `link_parse_message()` torna `false` per entrambe e «non è
il nostro protocollo» e «è il nostro, di un'altra versione» mandano a cercare in
due posti diversi. C'è anche `LINK_UNK_PIENO`: con il registro pieno, un nono
nodo sparirebbe in silenzio.

**Il limite è nella risposta**, non lasciato dedurre: un elenco vuoto significa
che nessun nodo sta *cercando* un hub, non che non ce ne siano di accesi — uno
già associato altrove non manda HELLO, e i suoi DATA vanno in unicast a un
altro MAC, quindi questa scheda non li riceve nemmeno a livello radio.

### Il watchdog provato per davvero (`v49`, stessa giornata)

`wdt_armato` diceva che il task è iscritto, non che il riavvio funzioni: la
metà verificabile a costo zero, che resta metà. Per l'altra serve fabbricare il
guasto, ed è quello che fa `POST /api/prova/blocco`.

**Due scelte di disegno che valgono più del comando.** Si **accoda**, non si
esegue nell'handler HTTP — bloccando lì la risposta non partirebbe e chi ha dato
il comando resterebbe appeso senza sapere se è arrivato, che è la stessa regola
di `app_chiedi_pagina()`. E ha un **tetto di 120 s**, che serve al caso in cui la
prova *fallisce*: se il watchdog non scatta, il blocco dura tutti i secondi
chiesti, e senza limite un numero sbagliato terrebbe ferma la scheda per ore.

Eseguita alle 13:02:54 con 90 s:

```
13:02:54  prova_blocco  loop bloccato apposta per provare il watchdog
13:04:10  boot          WDT_TASK n.55 fw=v49  ripartita 14 s fa
```

| | |
|---|---|
| blocco chiesto | 90 s |
| watchdog scattato a | **~60 s** — l'ha interrotto |
| boot fino a NTP | 14 s |
| dal comando al ritorno in rete | **75 s** |

`reset_reason` **WDT_TASK**, `boot_count` 54 → 55. È la prima volta che quella
stringa compare da quando esiste il progetto: fino alla `v45`
`app_reset_reason()` sapeva tradurla e nessun meccanismo poteva produrla.

Tutto ciò che sta in NVS è sopravvissuto — registro nodi, pagine, impostazioni —
e il diario ha registrato **la prova e il suo esito**, quindi le due voci del
Blocco B si sono verificate a vicenda.

**Se il watchdog non avesse funzionato** il blocco sarebbe durato 90 s e il
codice avrebbe scritto `FALLITA` sulla seriale *e nel diario*: il risultato
negativo non è un silenzio, ed è la parte che rende la prova una prova.

### Cosa resta scoperto

- **Il watchdog del NODO non è provato allo stesso modo.** Lì ha due timeout
  diversi e va disarmato prima del deep sleep: stesso codice e stesso
  ragionamento, ma è inferenza, non misura. Servirebbe un comando analogo, e il
  nodo a batteria non è raggiungibile mentre dorme.
- **Il nodo è a `v16` nel repo ma non sulle schede.** Il nodo a muro si
  aggiorna via OTA; quello a batteria dorme e non ha IP, quindi richiede un
  power-cycle e i cinque minuti di veglia.
- Il blocco degli otto secondi corretto ieri con il Blocco A **ora lascerebbe
  traccia** in `loop_max_dove: nodi`. Prima non la lasciava, ed è il motivo per
  cui non si saprà mai quante volte fosse già successo.

## Aggiornamento del 2026-09-03 — leggere il codice invece delle idee, e sei difetti

Una lettura sistematica di `MeteoHub_S3` (`v43`), `MeteoNode_C3` (`v15`) e
`EspNowLink` partendo dai **sorgenti** invece che dalle idee. Il taccuino delle
feature era già curato e non serviva un'altra lista di cose belle da fare:
serviva sapere cosa il codice fa oggi e non fa bene. Il risultato è in
`docs/Proposte-2026-09-02.md` (commit `bd259a4`), riassunto una riga per voce nel
backlog (17-40); qui il racconto e i numeri.

Ne sono usciti **sei difetti**, e tre falsavano numeri su cui si sarebbero
appoggiate le statistiche future — cioè il tipo di errore che si eredita in
silenzio. Sono stati corretti tutti in `v44` (commit `96dd404`), che è in
servizio dalle 06:39 del 03/09.

### Il difetto che spostava tutto il resto

`aggiornaDaLibreria()` imparava la cadenza di un nodo da **qualunque** DATA con
`seq` crescente. Il commento sopra quel codice diceva la cosa giusta —
*«la cadenza si impara solo dai messaggi in sequenza»* — ma la guardia che
c'era (`dato.seq > r->seq`) esclude i **riavvii**, cioè il caso di cui parla il
commento, e **non i buchi**.

Con un pacchetto perso il delta è due periodi, e la media mobile a peso ¼ se lo
porta dentro:

| pacchetti persi di fila | delta misurato | cadenza appresa |
|---|---|---|
| 0 | 300 s | 300 s |
| 1 | 600 s | **375 s** |
| 2 | 900 s | **450 s** |

e da 375 si torna a 300 in **otto pacchetti**, cioè quaranta minuti. Nel
frattempo si sposta tutto ciò che dalla cadenza dipende: `sogliaMuto`
(2,5 × intervallo, quindi un nodo davvero morto dichiarato muto a 967 s invece
che a 780 — **tre minuti buoni di ritardo**, per un pacchetto perso solo),
`nodoInRitardo()` e `cadenzaNodiMs()`, che decide ogni quanto si ridisegna il
pannello.

**Un delta misurato a cavallo di un buco non è un periodo rumoroso da mediare:
è il periodo di un'altra grandezza.** La correzione è una condizione
(`salto == 0`), e accanto c'è `intervallo_campioni`: se sta fermo mentre `persi`
sale, la cadenza mostrata è l'ultima buona e non una stima presa dai buchi.
Senza quel campo la differenza fra «vecchia» e «sbagliata» non si vedrebbe.

### Gli altri cinque

| | cosa succedeva | dove |
|---|---|---|
| `seq` senza tetto | un contatore sporco letto dalla RTC memory poteva iniettare **milioni** di «pacchetti persi» permanenti in `persi`, e nessuno può azzerarli. Ora i salti fuori scala vanno in `seq_assurdi`, che compare in `/api/salute` | `remote_nodes.cpp` |
| timer per posizione | `remote_forget()` **compatta** il registro e i suoi array paralleli, ma quello nello sketch nessuno lo compattava. Ora si indicizza per MAC | `MeteoHub_S3.ino` |
| WELCOME tutti insieme | fino a **8 s di `loop()` fermo** dopo un blackout, proprio mentre tutti i nodi ritrasmettono. Ora uno per giro, a turno | `EspNowLink` |
| antighosting invisibile | `epd_parziali_da_full` e `epd_ultimo_full` in `/api/stato`: il ghosting è l'unica cosa che l'anteprima del pannello non può mostrare | `web_ui.cpp` |
| errore ingoiato | la dashboard mostrava `404 Not Found` invece di «file inesistente». È la lezione di `postJson()` applicata a metà | `www/dashboard.html` |

Più una riga di commento in `MeteoNode_C3.ino`: prevedeva un `ventilation.h`
**sul nodo** per il «quando aprire le finestre». Sulla grandezza aveva ragione
(umidità **assoluta**), sul posto no — il verdetto è un confronto **fra due
nodi**, e un nodo vede solo sé stesso. Va sull'hub, per la stessa ragione per
cui ci è finito il trend barometrico. Solo commento: il nodo resta `v15` e non
è stato riflashato.

### Due volte la correzione ovvia era sbagliata

È la parte che vale la pena ricordare, perché in entrambi i casi la versione
sbagliata sembrava a posto.

**Il `break` che affama.** Per i WELCOME avevo scritto «una riga: `break` invece
di continuare il ciclo». Non basta, e **introduce un guasto peggiore**: il flag
`welcomePending` si pulisce solo se l'invio riesce — di proposito — quindi
ripartendo sempre dall'indice 0 un nodo spento a metà associazione si prende
**l'unico invio di ogni giro** e gli altri non ricevono mai il loro WELCOME. Da
un blocco di otto secondi si sarebbe passati a un'associazione che non funziona
più, in silenzio. Serve un **turno**: si riparte da dove ci si era fermati.

**Lo stimatore che dava un numero credibile e sbagliato.** Fra le analisi c'è la
costante di tempo termica della casa: di notte, a impianto fermo, la differenza
dentro-fuori decade e il τ che ne esce descrive l'involucro. Il metodo naturale
— adattare un'esponenziale a `ln(ΔT)` — su dati costruiti **con τ = 20,0 h**
restituisce **37 h**, notte dopo notte, con un R² di 0,7. Plausibile, stabile,
sbagliato dell'87 %.

La causa: quel modello presuppone che l'**esterna sia costante**, e di notte
scende anche lei, quindi la differenza cala più lentamente di quanto la casa si
raffreddi. Adattando l'equazione vera — `dT_in/dt = (T_out − T_in)/τ`, dove
l'esterna compare esplicitamente — lo stimatore ritrova **19,8-21,1 h** su otto
notti.

**Il punto non è τ**, che è la voce meno importante del documento: è che
quell'errore era **invisibile**. Senza un valore vero da confrontare sarebbe
finito nei documenti come una misura della casa, e ci sarebbe rimasto.

### `tools/analisi.py`, e perché ha un'autoprova

Lo strumento che risponde con i CSV veri alle domande di taratura delle
proposte: completezza delle giornate, cadenza con e senza la correzione, la
tendenza a 3 h contro la **persistenza**, sensore fermo, soglia del verdetto
finestre, riepilogo giornaliero e gradi giorno, profilo orario (il sole sul
sensore), arieggiamenti, costante di tempo. Solo libreria standard, come gli
altri script del repo.

Ha già cambiato una proposta prima ancora di girare sui dati veri: **la soglia
del verdetto va applicata con isteresi, non come banda secca.**

| soglia | cambi/giorno, **isteresi** | cambi/giorno, banda secca |
|---|---|---|
| 0,0 g/m³ | 10,9 | 10,9 |
| 0,3 g/m³ | **2,9** | 26,4 |
| 0,5 g/m³ | **1,7** | 22,3 |

Con la banda, attraversare la zona neutra fa cambiare il verdetto **due volte**
(asciuga → indifferente → bagna): allargare la soglia per calmare la striscia la
rende **più** irrequieta, cioè l'opposto dell'intenzione. È la stessa scelta che
`forecast.h` ha già fatto per il trend, e la regola generale è: **quando una
soglia serve a calmare qualcosa, la forma giusta è quasi sempre l'isteresi.**

E per la ragione detta sopra c'è `python tools/analisi.py --autoprova`, che
genera dati con verità **note** e verifica che gli stimatori le ritrovino
(4 prove su 4). Vale la disciplina di `prova-canale` e `prova-riallineo`: una
verifica che non gira mai non si sa se funziona.

### Verificato sull'hardware

OTA di 1,44 MB in **8,3 s**, riavvio pulito (`SW`, `boot_count` 48 → 49),
impostazioni NVS intatte (altitudine 29 m, fascia 21:00 → 07:00), i due nodi
ripristinati dal registro.

Dopo mezz'ora: `pacchetti=6 / intervallo_campioni=5` e `pacchetti=5 / 4`. È
**l'invariante `camp = pacch − 1`**, che regge quando non ci sono buchi: ogni
delta fra due pacchetti consecutivi ha contribuito e nessun buco ha inquinato.
`persi` e `seq_assurdi` a zero, `/api/salute` **ok** su tutti i giri, il conto
che torna ad ogni passo (6 = 6+0+0).

I due contatori nuovi si sono confermati a vicenda con i tempi, all'uscita dalla
fascia notturna:

```
06:59  in_silenzio=True   refresh=2  parziali_da_full=0  ultimo_full=06:39:24
07:00  in_silenzio=False  refresh=3  parziali_da_full=0  ultimo_full=07:00:02  2645 ms
07:02  in_silenzio=False  refresh=4  parziali_da_full=1  ultimo_full=07:00:02  1053 ms
```

Alle 07:00:02 un **completo**: `ultimo_full` si sposta, `parziali_da_full` resta
0, e 2645 ms sono i ~2630 misurati il 31/08. Alle 07:02 un **parziale**:
`parziali_da_full` va a 1, `ultimo_full` non si muove, e 1053 ms sono i ~1040
documentati. Il contatore dice «parziale» e il cronometro conferma «parziale».

### `v43`, che non aveva un'annotazione qui

Ricostruita dal codice e dalle note, non raccontata: era già in servizio dal
02/09 ma non committata, ed è uscita insieme a `v44` nello stesso commit —
separarle avrebbe prodotto un commit intermedio ricostruito a mano e mai
compilato, cioè una storia più ordinata e falsa.

- **La fascia di silenzio si imposta a quarti d'ora** (0..95 dalla mezzanotte).
  I quarti stanno in **due chiavi NVS separate** (`silq_da`/`silq_a`) e nel blob
  resta l'**ora piena**: cambiare `PagBlob` ne cambierebbe il `sizeof`, e un
  ritorno al firmware precedente farebbe sparire **tutte** le pagine. È la
  regola generale da riusare quando si aggiunge risoluzione a un campo già
  persistito. Le funzioni hanno un nome nuovo (`pages_silenzio_da_q()`,
  `pages_set_silenzio_q()`) apposta: l'unità è cambiata sotto lo stesso
  `uint8_t`, quindi un chiamante rimasto indietro deve **smettere di compilare**
  invece di scambiare le 21:00 per le 05:15.
- **`sil_pagina=253`**: l'immagine della notte si sorteggia fra **tutte** quelle
  sulla card e **non consuma uno slot** — di notte serve un file, non una
  pagina. Il nome finisce in `silenzio_immagine`, perché mentre è a schermo
  `corrente` descrive il modello delle pagine e non il vetro.

Verificata di passaggio durante l'OTA: alle 06:39 l'hub era dentro la fascia e ha
sorteggiato `Together`, `in_silenzio: true`, `sospeso: true` — quindi
`epd_refresh` è restato fermo fino alle 07:00, e non era un guasto.

### Cosa resta scoperto

- **Non esiste un binario `v43`**: il rollback da `v44` è `v42`, e passa per la
  perdita temporanea della fascia a quarti d'ora finché non si ricompila.
- **`analisi.py` non ha ancora girato sui CSV veri.** Le soglie che propone
  vengono da dati sintetici: sono ragionevoli, non misurate.
- Il **Blocco B** del documento — il tempo di giro dell'hub, il watchdog, il
  diario degli eventi, l'ascolto durante l'associazione — è quello con il
  rapporto valore/rischio migliore, perché non cambia il comportamento di
  niente: aggiunge solo occhi. E serve a questo giro: **il blocco degli otto
  secondi corretto oggi non lascia traccia in nessun contatore attuale**, quindi
  non c'è modo di sapere quante volte era successo prima.
- Sul **nodo** il watchdog vale ancora di più che sull'hub: un hub bloccato
  perde dati, un nodo bloccato non si riaddormenta e svuota una cella da
  1500 mAh in **~21 ore** contro i mesi che dovrebbe durare.

## Aggiornamento del 2026-09-01 (4) — il blackout, e il nodo che sembrava sano

È saltata la corrente. Verifica a caldo dei tre dispositivi:

| | esito |
|---|---|
| hub | `POWERON`, ripartito in un minuto, IP e canale invariati, NTP, SD montata, `/api/salute: ok` |
| nodo a **batteria** | non se n'è accorto: `seq` continuo, zero persi, consegne regolari |
| nodo a **muro** | vivo, in rete, sensori ok — e **muto su ESP-NOW da dodici minuti** |

**Lo storico si è ricostruito dai CSV**: `storico_slot: 20` e `temp_campioni: 48`
subito dopo il riavvio, quindi trend e barra del giorno erano pieni invece di
richiedere ore. È la funzione scritta per gli OTA che ha pagato al primo
blackout vero.

### Il guasto che non somiglia a un guasto

Il nodo a muro rispondeva in rete, leggeva i sensori, e la sua pagina mostrava
**canale 13** — quello giusto. `espnow_falliti: 0`. Eppure l'hub non riceveva
niente, e **nemmeno aprendo la finestra di associazione** rientrava: è quel
dettaglio a spostare la diagnosi, perché se non rientra nemmeno in pairing il
problema non è l'adozione, è che i due non si sentono proprio.

La catena, letta nel codice:

1. la scheda si riaccende **insieme al router**;
2. `net_begin()` aspetta il WiFi **15 secondi** e rinuncia (poi ritenta in
   background);
3. `hub_begin_ex()`, vedendo il WiFi assente, ripiega sul canale fisso della
   libreria — **6**;
4. il WiFi arriva, la radio va sul canale dell'AP (**13**)… ma i peer restano
   registrati sul 6, e `hub_begin_ex()` si chiama **solo** in `setup()`.

Da lì in poi i pacchetti escono verso un canale su cui non c'è nessuno. E la
diagnostica sembrava a posto **proprio dove stava il guasto**: `hub_channel()`
legge il canale della *radio* — scelta giusta, fatta il 29/08 per un altro
motivo — ma il canale dei *peer* non lo mostrava nessuno.

### La correzione (`v14`-`v15` del nodo)

- **`Link_SyncPeersToRadio()`** (libreria): riallinea i peer al canale su cui la
  radio si trova già, **senza toccarla**. È il rovescio di `Link_SetChannel()`,
  che la sposta e per questo è vietata su una STA connessa. I peer finiscono su
  «canale corrente», quindi da lì in avanti seguono la radio da soli.
- **`hub_loop()`** la chiama alla prima connessione WiFi, se ESP-NOW era partito
  senza AP. Una volta sola, comunque vada.
- **`espnow_peer_canale`** in `/api/stato`, e in pagina `PEER SUL CANALE x,
  RADIO SUL y` quando divergono. Senza, il guasto resta invisibile: il campo del
  canale radio mente per omissione — dice la verità su una cosa che non è quella
  rotta.
- **`prova-riallineo`**: fabbrica il guasto (`Link_TestMisalignPeers()`) per
  provare la riparazione senza aspettare il prossimo blackout. Stessa disciplina
  di `prova-canale`, e stessa ragione: una funzione che si attiva una volta
  all'anno, mai sotto osservazione, è una funzione che non si sa se esiste.

**Verificata sull'hardware**: comando dato, `espnow_peer_canale` tornato a **0**
entro il giro di polling successivo, nodo rimasto associato. Il WiFi non viene
toccato dalla prova, quindi la scheda resta raggiungibile anche se la
riparazione fallisse — condizione senza la quale la prova non si sarebbe potuta
fare da remoto.

**Cosa resta scoperto**: il nodo a batteria non è esposto a questo (si porta il
canale in NVS e ha la ricerca automatica), ma **ogni scheda alimentata dalla
rete lo era**, e lo sarebbe stata ad ogni blackout finché qualcuno non se ne
accorgeva. Il buco nei dati di oggi va dalle 13:46:22 alle 14:07:02.

## Aggiornamento del 2026-09-01 (3) — quanto lavora davvero il pannello

Domanda semplice: da quando c'è il meccanismo che evita i refresh inutili,
quanti se ne fanno? La risposta ha ribaltato l'idea che me n'ero fatto.

**Misurato sull'hardware**: `v40`, 28 refresh in 2,29 h = **12,2 all'ora**.

**Il primo confronto era un artefatto, e vale come avvertenza.** Il dato `v37`
del mattino diceva 17 refresh su 11,09 h di uptime, cioè 1,5/h: sembrava che il
ridisegno fosse ottuplicato. Ma dentro quelle 11 ore ci sono le **ore di
silenzio** (21→7), in cui il pannello è sospeso e non fa refresh: la veglia
effettiva era di ~65 minuti, quindi **15,7/h**. Non un peggioramento — semmai
il contrario. *`epd_refresh / uptime` non è il tasso di refresh, e sbaglia di
un fattore dieci.*

### Rigiocare i CSV per rispondere davvero

Le voci aggiunte in `v38` alla firma (min/max 24 h, Δ3h) potevano aver
aumentato i refresh. Ho ricalcolato `firmaValori()` sui CSV veri delle ultime
24 h, con la stessa regola del firmware (firma cambiata **e** almeno 299 s
dall'ultimo refresh):

| firma | refresh in 24 h |
|---|---|
| `v37` — temperatura, umidità, pressione, trend | 286 |
| `v38`-`v40` — + min/max 24 h + Δ3h | **287** |
| `v41` — umidità arrotondata **come si mostra** | **282** |

Il modello prevede ~12 refresh/h e l'hub ne misura 12,2: i conti reggono.
Le voci nuove costano **un refresh al giorno** — `min24` e `max24` cambiano 11
e 22 volte su 771 pacchetti, e il Δ3h cambia quasi sempre insieme alla
pressione, che era già in firma.

### Il risultato che non mi aspettavo

**Il meccanismo delle firme, oggi, non evita quasi nulla.** La cadenza dei nodi
(299 s) consente al massimo **288 refresh al giorno**, e con le firme se ne
fanno **287**: ne evita *uno*. Con due nodi che mandano tre grandezze a 0,1 di
risoluzione, qualcosa cambia sempre. **Il limite è la cadenza, non il confronto
dei valori** — chi volesse ridurre i refresh deve alzare il minimo per i cambi
di valore, non affinare la firma.

**E `refresh_evitati` promette più di quanto misuri**: conta i *check* (uno ogni
5 s) che non hanno prodotto un refresh, non refresh risparmiati. Fra un
pacchetto e l'altro lo stesso «niente di nuovo» viene contato una sessantina di
volte, e un rapporto come 974:28 suggerisce un'efficienza che non c'è. Il numero
onesto è **refresh per pacchetto**: 28 su 56 — e quel 50% lo fa la cadenza
minima, assorbendo il pacchetto del secondo nodo che arriva sfasato.

**Costo effettivo**: ~288 refresh al giorno × 1,05 s ≈ cinque minuti di
ridisegno, più una ventina di completi da 2,6 s. Per l'usura è irrilevante
(~105.000 refresh l'anno contro il milione tipico di un e-ink); l'unico effetto
percepibile è un lampeggio ogni cinque minuti.

### `v41`: la firma dice cifra per cifra cosa c'è sul vetro

L'umidità sul pannello è un **intero**, ma in firma stava a 0,1: un 41,2 → 41,3
faceva un refresh completo che non cambiava un pixel, ed era la voce che
cambiava di più — **601 volte su 771 pacchetti**. Ora ogni grandezza entra con
i decimali con cui si mostra.

**Vale anche al contrario, ed è la parte delicata**: la rugiada la disegna solo
il blocco compatto e dipende dall'umidità in modo continuo (41,2 e 41,7 sono lo
stesso «41%» ma due rugiade diverse), quindi entra in firma **solo lì**; min/max
e Δ3h solo nel comodo. Il layout lo decide `nodiLayoutComodo()`, **una funzione
sola** usata sia per disegnare sia per firmare: due condizioni copiate
divergerebbero al primo ritocco, e una firma che non corrisponde alla pagina si
vede come **refresh mancati**, che nessun contatore segnala.

Guadagno: 287 → 282 refresh al giorno. **Il motivo per farlo è la coerenza, non
il risparmio** — e la cadenza è rimasta invariata di proposito.

Sui conteggi si vede bene dove finisce il guadagno: l'umidità passa da **601 a
179** cambi su 771 pacchetti, ma i refresh scendono appena, perché a decidere
sono ormai la pressione (308) e il Δ3h (313), che si muovono insieme.

**E la `v41` sul vetro ha mostrato un difetto di formattazione**: `-0,0/3h`.
`String(v, 1)` di −0,04 dà `-0,0`, cioè *«negativo ma nullo»* — che non
significa niente e si legge come un guasto. Da `v42` un valore che **arrotonda**
a zero si scrive senza segno: si guarda il numero arrotondato, non quello vero,
perché è il primo quello che finisce sotto gli occhi.

## Aggiornamento del 2026-09-01 (2) — `v38`-`v40`: la pagina nodi ridisegnata

Nasce da una ricerca su come impaginano i cruscotti e-ink che funzionano
(TRMNL, InkyPi, MagInkDash, le convenzioni raccolte in un thread di Hacker
News). Tre regole tornavano ovunque, e due erano disattese qui: **numero grande
più un indicatore che ne dia il senso**, e **il nero pieno è ciò che imprime il
vetro**.

**Cosa c'era.** Ogni nodo si apriva con una barra nera a piena larghezza, e la
terza riga portava la freccia del trend seguita dalla sua parola. Sull'anteprima
del pannello: **22,2% di nero**, quasi tutto nelle due barre.

**Cosa c'è ora** (`v38`, poi `v39`-`v40` per il piede):

| | prima | ora |
|---|---|---|
| testata del nodo | barra nera piena, 26 px | nome in grassetto + filetto |
| terza riga | freccia + «in lieve salita» | barra min/max 24 h + freccia + `+1,2/3h` |
| nero sulla pagina | 22,2% | **11,5%** con due nodi |

**La barra del giorno è il pezzo che vale.** Minimo e massimo delle 24 ore con
un cursore dove sta la temperatura di adesso: *26,5 gradi con minimo 12 e con
minimo 24 sono due giornate diverse, e il pannello le mostrava identiche*. Non
costa memoria — legge l'anello dei 48 slot che la pagina grafico usa già
(`statTemp()`, che esisteva dalla `v24`).

**Non contraddice la regola contro le sparkline**: lì si vieta di comprimere una
*curva* in un francobollo, e resta valido. Qui non si disegna un andamento ma
**una posizione dentro un intervallo** — due tacche e un cursore, che a tre
metri si leggono. Quando lo storico non basta si scrive «in raccolta», per la
stessa ragione per cui il trend ignoto sono due trattini: *non lo so ancora* non
deve somigliare a *escursione nulla*.

### Le misure dei font, prima dell'OTA

`tools/larghezza_testo.py` somma gli `xAdvance` dei glifi nei `.h` veri dei font
— lo stesso conto di `getTextBounds()` — e dice se una stringa invade quella
accanto. **Tre coordinate su quattro erano sbagliate**, e non per i valori di
oggi: `-10,5` è **41 px** dove `21,4` ne è 28, quindi il minimo sarebbe finito
sopra la barra **alla prima gelata**, e lo si sarebbe scoperto a gennaio
guardando il vetro. Vale anche al contrario: `+12,3 hPa/3h` è 108 px e invade la
freccia, ed è il motivo per cui sul pannello si legge `+12,3/3h`. La controprova
è dentro lo script, o fra sei mesi qualcuno rimetterebbe l'unità «che ci sta
benissimo».

### Il piede, e un difetto che era lì da prima

L'anteprima dopo l'OTA ha mostrato `agg. ~11:09SD 14,6 GB`, attaccati. Il perché
è istruttivo: la riga di sinistra si regolava su una **riserva fissa di 96 px**,
che è la larghezza *esatta* di `SD 14,6 GB` — zero margine. E gli altri tre casi
stavano molto peggio: **`SD NON MONTATA` è 163 px**, quindi l'avviso più
importante che questo pannello sappia dare finiva **sotto** il piede, di 65 px.
Il guasto più silenzioso della scheda, annunciato da una scritta illeggibile.

Da `v39` la riserva non è più un numero: si misura la stringa di destra e la
sinistra si accorcia finché ci sta, scendendo per gradini — ora, poi IP, poi il
totale dei nodi, e per ultimo resta **solo l'allarme** («2 muto»), che è ciò che
conta quando lo spazio finisce. Il riquadro in negativo si dimensiona sul testo
misurato, non su un 118 fisso.

**Ed è sparito un allarme falso**: il piede contava come muto anche un nodo che
non aveva *ancora* parlato, quindi dopo ogni riavvio dell'hub si leggeva «2
muto» mentre il corpo della pagina diceva correttamente «in attesa del primo
dato» — la stessa pagina si contraddiceva, e l'unico allarme che questa rete ha
suonava a vuoto per qualche minuto ad ogni OTA.

**Il conteggio dei nodi ora si scrive solo quando dice qualcosa** (muti, o nodi
non mostrati). Con due nodi in elenco e due blocchi disegnati sopra, «2 nodi» è
la stessa ridondanza per cui in `v36` è sparita l'intestazione «STAZIONE
METEO» — e i 44 px risparmiati sono esattamente quelli che servivano all'ora
dell'ultimo aggiornamento.

**Verificato sull'hardware**: `v38` caricata alle 10:05 e guardata con
`tools/pannello_png.py` con un nodo, poi con due; `v40` alle 11:09. L'anteprima
1:1 (`v22`) è ciò che ha reso possibile giudicare il layout **senza andare a
guardare il pannello** — ed è anche ciò che ha fatto trovare il difetto del
piede, che nessuno stava cercando.

## Aggiornamento del 2026-09-01 — la lettura ferma a 4,06 V esclude la pendenza pessimistica

Lettura al multimetro alle **07:17: 4,06 V** — la stessa del 30/08 alle 07:00 e
della rilettura delle 20:04. Sembra il terzo punto uguale di fila, e invece è
quello che sposta la conclusione: **sono passate 48,3 ore senza che la cifra si
muova**, quindi la pendenza attuale sta sotto **10 mV / 48,3 h = 0,21 mV/h**.

| vincolo superiore sulla pendenza | ricavato da |
|---|---|
| −0,76 mV/h | la rilettura del 30/08, 13,1 h dopo |
| **−0,21 mV/h** | oggi, 48,3 h dopo |

Il numero che se ne va è quello che faceva paura: con i **−0,85 mV/h** del
segmento 3 la cella oggi leggerebbe **~4,02 V**, due cifre più in basso, e non
è successo. La forbice «8 giorni contro 39» fino a 3,9 V si chiude quindi **dal
basso**: al ritmo massimo ancora compatibile mancano **32 giorni**, a quello del
segmento 4 (−0,17 mV/h) ne mancano 39. Resta vero che sul plateau la tensione
non è una misura di carica — ma un **limite superiore** vale più di un punto in
più, perché non dipende dalla differenza fra due letture da 10 mV di
risoluzione: dipende solo dal fatto che una cifra **non** si è mossa.

Totale della curva, sempre senza ricariche dal 23/08: **4,18 → 4,06 V in 8,4
giorni**.

**Il tratto è pulito, e stavolta si dimostra senza multimetro.** Il `seq` del
nodo a batteria è **759** e cresce di uno ogni 299 s senza un solo ritorno a
zero dal power-cycle del 29/08 alle 15:55: **63 ore senza riavvii**, cioè zero
interventi della rete di sicurezza (~6,7 mAh l'uno, più di un giorno di
funzionamento regolare).

**I quattro buchi nei CSV sono dell'hub, non del nodo** — e a dirlo è proprio il
`seq`: 30/08 22:03 con `dt=900 s` e seq **+3**, poi 31/08 09:18, 15:38 e 19:09
con `dt=601 s` e seq **+2**. Il nodo ha trasmesso tutti i campioni; l'hub non
era lì a prenderli, ed è la giornata degli OTA da `v19` a `v27`. È la lettura
che il campo `seq` esiste per permettere: un pacchetto perso in radio e un hub
riavviato lasciano lo stesso identico buco nel file, e solo la numerazione li
separa. Senza, questa scarica sembrerebbe sporca.

**Come sono state prese TUTTE le letture di questa serie** (chiarito il
2026-09-01, e nei documenti c'era scritto male): multimetro **sui pad BAT della
scheda, con la cella collegata** e il nodo in deep sleep — non "a riposo,
scollegata", che è ciò che dicevano le tabelle. La serie resta omogenea, perché
il metodo non è mai cambiato: cambia solo la sua descrizione.

**E il metodo è quello giusto, non un ripiego.** In deep sleep il nodo assorbe
decine di µA, quindi la caduta sulla resistenza interna della cella sta ordini
di grandezza sotto la cifra meno significativa del multimetro: sui pad si legge
la tensione a vuoto entro l'errore dello strumento. Scollegare avrebbe invece un
costo vero — è un **power-cycle**, quindi azzera la RTC memory del nodo: `seq`,
canale e MAC dell'hub. Ogni misura sarebbe costata un buco nella numerazione e
un rientro in pairing, cioè avrebbe **sporcato proprio i dati con cui si giudica
se il segmento è pulito**.

**Il `seq` lo conferma da solo**: 759 senza ritorni a zero dal 29/08 dimostra
che la cella non è mai stata staccata in queste 63 ore, letture comprese. La
descrizione sbagliata nei documenti era già smentita dai dati dell'hub —
bastava incrociarli.

**L'unico caso in cui la lettura sarebbe diversa** è beccare il burst di
trasmissione: ~0,68 s ogni 299 s, cioè lo **0,23 % del tempo**, dove il picco
della radio vale qualche cifra in meno. Si riconoscerebbe come una lettura
isolata più bassa delle vicine, e nella serie non ce n'è: i valori scendono in
modo monotono.

**Quando rimisurare**: a 0,21 mV/h servono ancora ~48 h per muovere una cifra,
quindi più spesso di così si producono righe uguali. Il punto che conterà
davvero resta **sotto i 3,9 V**, dove la curva torna a pendere.

## Aggiornamento del 2026-08-30 (5) — `v18`: le pagine si sostituiscono dalla card

Nasce da una domanda: *perché non portarle tutte su SD?* La misura ha spostato
la risposta. Le cinque pagine pesano **74 kB** su una partizione piena al
**41 %**: toglierle porterebbe al 39 %, cioè lo spazio **non è un argomento**.

Il motivo vero è un altro ed è buono: **iterare senza OTA**. Oggi sono serviti
cinque aggiornamenti per dettagli grafici, e ogni riavvio si porta dietro il
suo corredo — il pannello torna alla pagina dei nodi, i contatori si azzerano,
la legenda resta muta finché non arriva un pacchetto.

**Ma "tutte su SD" no.** Con tutto sulla card, una microSD che non monta
significa nessuna interfaccia: niente pannello da governare, niente `/update`,
e l'unico rientro sarebbe andare fisicamente alla scheda. Quindi il modello è
quello che `/` già usava: **card se c'è, firmware sempre come rete**. Non
libera flash — ed è il prezzo giusto, visto che lo spazio non serviva.

Sostituibili: `/`, `/pannello`, `/immagini`, `/api`. **Non** sostituibili:
`/pagine`, `/update` e gli upload. Una via di rientro che dipende da ciò da cui
si sta rientrando non è una via di rientro.

**La pagina delle API non è scritta a mano, ed è la parte che mi convince di
più.** Una documentazione statica su card sarebbe il primo file a mentire: il
firmware cambia una rotta e lei resta indietro. Invece la **tabella delle rotte
è una sola e viene usata due volte** — da lì si registrano gli handler e si
genera `/api/elenco`. Una rotta compare nella documentazione perché è stata
*registrata*, non perché qualcuno se n'è ricordato. La pagina `/api` contiene
solo l'impaginazione (696 byte di JavaScript) e i fatti li chiede al firmware:
per questo può stare sulla card senza poter diventare falsa. È la stessa
disciplina di `drawOra()`, una funzione sola perché due disegni dello stesso
dato finirebbero per differire.

**Il rischio nuovo, e come si vede**: prima firmware e pagine erano la stessa
cosa e non potevano divergere. Ora una pagina sulla card può chiamare rotte che
un OTA ha tolto. L'upload registra quindi **con quale firmware** è stata
caricata (`/www/caricate.csv`), e `/pagine` lo dice: *«caricata con v14, adesso
gira v18»*. Un avviso, non un blocco.

**Verificato sulla scheda**: 32 rotte in `/api/elenco`, upload di una pagina di
prova servita dalla card, ripristino che fa tornare quella del firmware, e la
whitelist che rifiuta con 400 sia un nome inventato sia `../../etc` — il nome
non arriva mai dalla rete come pezzo di path, si cerca in tabella.

## Aggiornamento del 2026-08-30 (4) — `v14`: il grafico a 24 ore, e la salute in dashboard

**La dashboard su card mostra `/api/salute`** (nessuna modifica al firmware,
solo `www/dashboard.html` ricaricata): una pill sempre visibile e una card con
i problemi in chiaro, che **compare solo quando ce n'e' almeno uno** — come la
fascia del messaggio sul pannello. Una dashboard che cambia aspetto per dire
"va tutto bene" insegna a ignorare quell'area. Quando il conto non torna,
sotto l'elenco compaiono i numeri: e' li' che si legge dove guardare.

**La pagina GRAFICO sul pannello**: temperatura dei nodi nelle ultime 24 ore, a
piena pagina, come tipo di pagina fra gli altri.

Le scelte che contano, tutte gia' implicite in regole scritte prima:

- **piena pagina, non una sparkline dentro la pagina nodi**: su e-ink il tempo
  e' la dimensione in piu', e la rotazione alterna pagine intere e leggibili
  invece di comprimerne tre in 400x300;
- **anello separato** da quello del trend (48 slot da 30 min contro 20 da 10),
  perche' le due cose hanno finestre e scopi diversi. Senza timestamp per slot:
  l'indice e' il tempo, 101 byte per nodo invece di 288 — al prezzo di dover
  **svuotare le celle scavalcate**, o dopo un giro si legge ieri come oggi;
- **i buchi non si attraversano**: una retta sopra un'ora senza dati direbbe che
  la temperatura e' passata di li', cosa che nessuno ha misurato;
- **le curve si distinguono per tratto**, non per colore.

**Verificato sull'hardware** subito dopo l'OTA: **48/48 mezz'ore per entrambi i
nodi**, cioe' il seeding dai CSV riempie il grafico al riavvio invece di
lasciarlo formare in un giorno. Refresh misurato **2567 ms**. `temp_campioni`
su `/api/nodi` esiste apposta per poterlo verificare da remoto: il pannello da
fuori non si vede, e senza quel numero "la pagina e' comparsa" e "la pagina
mostra qualcosa" sarebbero la stessa cosa.

## Aggiornamento del 2026-08-30 (3) — `v13`: ispezione del repo, e la scheda che si controlla da sola

Passata completa su tutto il repository: compilazione dei **13 sketch**,
confronto delle copie dei moduli gemelli, caccia ai difetti noti e non ancora
corretti. Quello che ne e' uscito.

**Tre difetti veri, corretti:**

1. **`streamFile()` grezza in `Timelapse_XIAO` e `XIAO_S3_Camera`.** Era gia'
   documentato in CLAUDE.md come "dove NON e' ancora corretto", con la nota che
   li' e' **peggio**: una foto da 300 kB sono 220 chunk e la galleria ne carica
   decine. Ora hanno lo stesso `streamFileLimitato()` di `EnvNode_C3`, e
   `invii_interrotti` su `/api/stato` — senza quel contatore il taglio sarebbe
   invisibile.
2. **Le scritture su microSD non erano verificate.** `File::write()` non alza il
   writeError del core: una `print()` su card piena o sfilata torna 0 senza
   lanciare niente, e `sd_log_sample()` / `sd_log_remote()` rispondevano `true`
   lo stesso. **Il contatore saliva e il file non cresceva** — e su questo hub
   quel contatore e' proprio quello del controllo incrociato. Il pattern giusto
   era gia' nel repo, in `sd_save_photo()` del timelapse, che confronta i byte
   scritti e **cancella il file troncato**: una copia aveva ragione e le altre
   non lo sapevano.
3. **Due punti di robustezza in `EspNowLink`**: una finestra di race nel
   registro dei peer (controllo e inserimento in due sezioni critiche separate,
   con scrittura oltre l'array se il registro e' pieno) e il nome ricevuto dalla
   radio che non era garantito terminato.

**Piu' la guardia `Serial.setTxTimeoutMs(0)` nei sei `examples/` e nello
starter AMOLED**, dove mancava: sono i piu' esposti proprio perche' si usano
col monitor aperto, e il caso cattivo non e' "non c'e' mai stato un monitor" ma
"c'e' stato e se n'e' andato".

**Due aggiunte all'hub, entrambe nate da qualcosa successo oggi:**

- **`GET /api/salute`**: i controlli incrociati fatti dalla scheda invece che a
  mano. Il principale e' *pacchetti == righe + scartati + fallite*, che regge
  perche' ad ogni pacchetto contato corrisponde esattamente un tentativo di
  scrittura. Insieme arrivano i contatori degli scarti, senza i quali il
  confronto si allarmerebbe per motivi legittimi — e un controllo che grida al
  lupo non lo guarda piu' nessuno.
- **`reset_reason` e `boot_count`**, che il nodo ha da `v5` e l'hub no. Oggi un
  `uptime` di 0,7 h ha richiesto di incrociare tre fonti per concludere che era
  semplicemente l'OTA di poco prima.

**Un dato migliore del previsto**: l'OTA delle 08:51 **non e' costato un solo
pacchetto** al nodo a muro — 574 righe consecutive, nessun buco oltre i 90 s.
La stima di "un pacchetto perso per riavvio", scritta il 29/08, era pessimista.

Tutti e 13 gli sketch compilano dopo le modifiche.

## Aggiornamento del 2026-08-30 (2) — `v12`: il testo sopra le foto, e un elenco solo

Due richieste dell'utente, e una terza cosa trovata mentre si guardava.

**Il biglietto si compone nel browser** (`www/dither.html`, quindi anche
`/immagini` sulla scheda). Nuovo pannello con testo, quattro caratteri, corpo,
altezza, e tre modi di staccarlo dallo sfondo: banda piena, alone attorno alle
lettere, o nudo sulla foto.

Il punto tecnico e' che **il testo non passa dal dithering**: si disegna su un
canvas a parte, si legge a soglia secca e si stende sopra i bit gia' retinati.
Una lettera ditherata perde i tratti sottili, e a 400x300 su un pannello a 1 bit
diventa illeggibile — e' lo stesso motivo per cui non si rimpicciolisce a bordo
un `.bin` gia' retinato, visto dall'altro lato.

**Cosi' la regola "immagine + altro non si fa" resta vera dov'e' vera.** Il
divieto in CLAUDE.md riguarda il RICAMPIONAMENTO, non l'accostamento: comporre
alla dimensione finale, dove il ricampionamento non esiste, e' sempre stato
lecito. Il firmware infatti non ha imparato niente di nuovo — un biglietto e'
un'immagine come le altre e passa da `/api/immagini`.

**Il messaggio testuale NON e' stato toccato** (`messages.*` non e' nemmeno fra
i file modificati): restano NVS, archivio, scadenza, urgenza e la fascia sulla
pagina nodi. Sono due strade con due mestieri — il bigliettino scritto in dieci
secondi che sopravvive senza card, e il biglietto illustrato preparato con calma.

**`/pannello` ha un elenco solo.** Prima ogni immagine compariva due volte: in
cima come slot (solo testo) e in fondo nella galleria (con l'anteprima) — e
quella che mostrava la figura era proprio quella da cui non si governava la
pagina. Ora l'anteprima sta nell'elenco, e sotto restano solo le immagini della
card **non ancora** in uso. In piu': riordino con le frecce (lo slot 0 resta
ancorato, ed e' il posto fisso da cui riparte il tasto BOOT) e il conteggio dei
posti liberi.

**Il difetto trovato per caso, ed e' quello che rendeva la pagina "difficile da
usare"**: gli slot erano **8 su 8** e il pulsante "Aggiungi" rispondeva 507
correttamente, ma il JavaScript faceva `.then(r => r.json())` senza guardare
`r.ok`. Su una risposta d'errore in `text/plain` la promise andava in eccezione
e **il pulsante non faceva niente, in silenzio**. Lo schema era su tutti i
pulsanti della pagina: ora c'e' `postJson()`, che mostra il testo del server.
Da ricordare come forma: *un errore gestito dal server non e' un errore
mostrato all'utente* — in mezzo c'e' un client che puo' ingoiarlo.

**`PAGES_MAX` da 8 a 16, con migrazione `PAG1` -> `PAG2`.** La validita' del
blob NVS si controlla anche sulla lunghezza, quindi allungare l'elenco lo
avrebbe reso irriconoscibile: le cinque pagine immagine sarebbero sparite
durante l'OTA, in silenzio, con le immagini ancora sulla card. Il blob vecchio
viene riconosciuto, copiato nei primi otto slot e riscritto nel formato nuovo
una volta sola.

**Caricato e verificato sull'hardware** (OTA, 1,38 MB in **8,1 s**):

| verifica | esito |
|---|---|
| migrazione NVS | 8 pagine su 8 **identiche** (tipo, param, attiva, durata), rotazione/silenzio/fascia invariati |
| slot | 8 su **16**, 8 liberi |
| riordino su/giu' | funziona nei due versi, configurazione riportata identica |
| slot 0 | rifiutato con **409** e un messaggio leggibile, come previsto |
| nodi dopo il riavvio | tutti e due consegnano entro un minuto, `persi: 0` |
| `righe_scritte` | 2, cioe' la somma dei pacchetti dei due nodi |

**Quello che NON e' stato verificato**: la resa visiva. L'estensione Chrome non
era connessa, quindi la tipografia del biglietto (interlinea, margini della
banda, scelta dei caratteri) e' ragionata e provata **solo** con nove controlli
in node sui bit — banda, alone, inversione, testo vuoto, blocco ai bordi, testo
lunghissimo — non guardata a occhio.

## Aggiornamento del 2026-08-30 — il quarto segmento di scarica, il primo pulito

Verifica di salute di hub e nodi, e una lettura al multimetro. **La cella non è
mai stata ricaricata dal 23/08**, quindi i quattro segmenti sono una curva sola:

| | seg. 1 (`v9`) | seg. 2 (`v10`) | seg. 3 (`v10`) | **seg. 4 (`v13`)** |
|---|---|---|---|---|
| cadenza | 60 s | 300 s | 300 s | **300 s** |
| finestra | 20,41 h | 24,93 h | 23,43 h | **~59 h** |
| interventi della rete di sicurezza | 0 | 1 | 2 | **0** |
| batteria (multimetro sui pad BAT, cella collegata) | 4,18 → 4,12 V | 4,12 → 4,10 V | 4,10 → 4,08 V | **4,07 → 4,06 V** |
| caduta oraria | −2,94 mV/h | −0,80 mV/h | −0,85 mV/h | **−0,17 mV/h** |

In totale **4,18 → 4,06 V in 6,4 giorni**. Il segmento 4 è il primo dopo la
Fase 9, cioè il primo **senza un solo riavvio**: la pendenza cala di cinque
volte, che è il verso giusto e quantifica quanto pesavano quegli episodi
(~6,7 mAh l'uno, più di un giorno di funzionamento regolare). Vale però la
stessa avvertenza di sempre, anzi più forte: **10 mV sono UNA cifra sul
multimetro**, quindi è un indizio concorde, non una misura.

**L'estrapolazione non si può fare, e conviene vedere di quanto sbaglierebbe.**
Da 4,06 V a 3,9 V mancano 160 mV, che valgono **8 giorni** con la pendenza del
segmento 3 e **39 giorni** con quella del segmento 4: un fattore cinque fra due
letture entrambe difendibili. Sul plateau della LiPo la tensione non è una
misura di carica, e nessun altro punto preso quassù lo cambierà — il dato utile
arriverà **sotto i 3,9 V**, dove la curva torna a pendere. Fino ad allora
l'unico strumento vero resta il partitore su D1/GPIO3 (`BATTERY_ADC_ENABLED 0`,
componenti non ancora arrivati).

**Il resto della rete, alle 07:00**: hub `v11` con uptime 32,6 h (nessun riavvio
dal 28/08 22:26), AP tornato sul **canale 1** dopo essere stato sul 13, card
14,9 GB, heap 222 kB, `invii_interrotti: 0`. Nodo a muro `v13`: `errors: 0` su
1260 letture, **0 invii ESP-NOW falliti**, `espnow_canale: 1` — cioè il campo
corretto il 29/08 ora segue davvero la radio. Nodo a batteria: 390 pacchetti,
`persi: 0`.

CSV del 29-30/08: gap **299-301 s** per il nodo a batteria e **59-61 s** per
quello a muro, zero campi vuoti, zero righe con `fonte_ora != NTP`. I due soli
reset di `seq` sono voluti (OTA del nodo a muro il 29/08 alle 10:02, power-cycle
del nodo a batteria alle 15:55). **Nessuna traccia della rete di sicurezza**
nemmeno con l'AP che si è spostato di nuovo: la Fase 9 regge alla seconda prova
sul campo.

Un controllo incrociato che vale la pena rifare ad ogni verifica:
`righe_scritte` dell'hub (2346) è **esattamente** la somma dei `pacchetti` dei
due nodi (1956 + 390). Sono contatori tenuti da moduli diversi — se un giorno
non tornassero, il guasto starebbe fra la radio e la scrittura su card.

## Aggiornamento del 2026-08-28 — la Fase 9 regge 24 ore, e l'AP si è spostato davvero

Prima finestra lunga dopo la Fase 9, letta dai CSV dell'hub
(`/api/nodi/scarica`), **2026-08-27 19:08 → 2026-08-28 18:49, 23,7 ore**:

| | prima (24-27 ago) | questa finestra |
|---|---|---|
| episodi della rete di sicurezza | 5 in 3 giorni (~1,6 attesi in 24 h) | **0** |
| salti di `seq` / riavvii | ricorrenti, `seq` che ripartiva da 1 | **0** |
| campioni consegnati | con buchi da 25 minuti | **285 su 285** |

Distribuzione dei gap fra un DATA e il successivo: 299 s ×5, 300 s ×213,
301 s ×65, 302 s ×1. **Niente fuori da ±2 s.**

**La prova non è passiva: il caso è arrivato da solo.** Il 27/08 l'hub stava
sul **canale 1**; oggi `/api/stato` dell'hub dice **canale 13**. L'access point
si è spostato dentro la finestra, e il nodo a muro lo conferma da un'altra
angolazione (`wifi_drops: 2`, cadute da 5 s — cioè riassociazioni, non
disconnessioni vere). È **esattamente** lo scenario che il 25/08 aveva
ammutolito il nodo per 25 minuti, e stavolta è passato senza perdere un
campione.

Da notare: **13 non è fra i tre canali provati per primi** (1, 6, 11). La
scansione ha dovuto arrivare agli altri dieci e ce l'ha fatta comunque dentro
lo stesso risveglio — il caso peggiore della tabella qui sotto (~2,6 s di
radio) non è teorico, è successo.

**Quindi la diagnosi era giusta**: il guasto era il canale in RTC memory contro
un AP che se lo sposta. Non la batteria (la cella misurava 4,07 V, già escluso
il 27/08), non la portata, non l'hub. Una causa in meno, verificata invece che
supposta.

**Cosa resta non misurato**: `scansioni_ok`, cioè **quante volte** la ricerca è
servita in queste 24 ore. Il contatore c'è ed è in NVS, ma sta dentro un nodo
che dorme e non ha IP — si legge solo nei 5 minuti di veglia dopo un
power-cycle. I CSV dicono già la cosa che conta (nessun buco), quindi non vale
un power-cycle apposta: si leggerà alla prossima occasione in cui il nodo è
sveglio comunque.

**Il nodo a muro** (`MeteoEsp32`, `v11`) nella stessa finestra: 1487 campioni a
60 s, **un solo salto di `seq`** (41 → 44, il 27/08 alle 18:16:44, nei minuti
della migrazione di hub), poi 25 ore filate. `espnow_falliti: 9` su 1510 invii,
tutti recuperati dai ritentativi di `sendReliable()` — lato hub `persi: 0`.

**L'hub** (`v2`): uptime 23,2 h, RSSI −45 dBm (l'antenna esterna si sente),
1666 righe scritte su card, `invii_interrotti: 0`, heap 228 kB, 1378 refresh
del pannello.

**Conseguenza per la misura di scarica**: cade la riserva annotata il
2026-08-26 (*«finché il canale non è risolto, una misura di scarica misura
anche i riavvii»*). Da questa finestra in poi un segmento di scarica è pulito —
un riavvio della rete di sicurezza costava ~6,7 mAh contro i ~6,5 mAh/giorno
del funzionamento regolare, cioè più di un giorno intero ciascuno, e non se ne
vedeva traccia sul multimetro.

## Aggiornamento del 2026-08-27 (4) - Fase 9 fatta: il nodo cerca il canale

Scritta, compilata su tutti e sei gli sketch che usano `EspNowLink`, e caricata
sul nodo a batteria via OTA (`v10` -> `v12`, 1,2 MB in 7,4 s, impostazioni
sopravvissute: `sleep` true, intervallo 300 s, altitudine 29 m).

**Nella libreria condivisa**: `Link_SetChannel(ch)` sposta la radio e riallinea
i peer gia' registrati, iterando il registro del driver invece dei peer dei due
ruoli - cosi' non deve sapere se gira su un hub o su un nodo, e prende anche il
peer broadcast. Ed e' documentata come **vietata a chi e' connesso a un AP**.

**`Link_Node_ResendLast()` e' l'aggiunta che non era nel piano**, ed e' quella
che ha cambiato il disegno: `Link_Node_SendData()` incrementa il `seq` ad ogni
chiamata, quindi riprovare lo stesso campione su tre canali avrebbe prodotto
tre numeri di sequenza. L'hub li avrebbe letti come pacchetti persi sulla
tratta radio: **buchi inventati dentro il registro che serve a contare i buchi
veri**, e per giunta proprio nei momenti in cui si sta indagando su una
perdita. Il rinvio manda lo stesso identico messaggio.

**Nel nodo**: `hub_scan_channels()` prova 1, 6, 11 e poi gli altri dieci, un
tentativo per canale, 200 ms di timeout. Al primo che risponde salva il canale
in RTC memory e in NVS. Se nessuno risponde si torna al canale di partenza -
non all'ultimo provato, che e' scelto a caso e ha appena fallito. La rete di
sicurezza dei cinque risvegli muti resta sotto: la ricerca risolve il canale
cambiato, non l'hub spento.

**Il canale ora sta anche in NVS**: la RTC memory la cancella il power-cycle,
cioe' l'operazione con cui si recupera un nodo che non torna. Al boot senza AP
si riparte dall'ultimo canale buono invece che dal canale fisso della libreria.

**E' stato aggiunto un modo di provarla**: `GET /api/comando?c=prova-canale`
arma UN risveglio con il canale volutamente sbagliato. Senza, la Fase 9 sarebbe
rimasta non verificata finche' l'access point non si fosse spostato da solo -
giorni o settimane - e il momento della scoperta sarebbe stato esattamente
quello in cui serviva funzionante. Resta come strumento diagnostico.

**Contatore `scansioni_ok`** (NVS, su `/api/stato` e in pagina, riga "Hub
ritrovato su altro canale"): misura quanto spesso l'AP si sposta sotto il naso
di un nodo che dorme. **Zero non e' un guasto.**

### Provata sul campo, e funziona (2026-08-27, 19:08)

Prova armata dalla pagina, nodo addormentato **sul canale 11** con l'hub sul
**canale 1**. Al risveglio delle 19:07 il DATA e' arrivato lo stesso:

```
19:08:03  pacchetti 6 -> 7, seq 2
/nodi/Meteo-7EAE0C/2026-08-27.csv  ->  NTP, 27.49 C, 58.78 %, 1014.00 hPa
```

Con il firmware di prima quel pacchetto sarebbe andato perso, e con lui altri
quattro prima che la rete di sicurezza riavviasse la scheda: 25 minuti di buco
e ~7 mAh. Qui il campione **non e' stato perso**, ed e' stato recuperato dentro
lo stesso risveglio.

**Riserva, per onesta'**: e' la prova del risultato (il DATA e' arrivato dove
non doveva arrivare), non la lettura del contatore. `scansioni_ok` dovrebbe
essere a 1 e `canale_noto` a 1, ma stanno dentro un nodo che dorme. Si leggono
al prossimo power-cycle. Il sabotaggio e' codice deterministico e il flag vive
in RTC memory, che il deep sleep conserva, quindi "non e' stato sabotato
affatto" e' molto improbabile - ma finche' quel numero non si legge resta
un'inferenza, non una misura.

### Effetto collaterale dell'aggiornamento: il nodo si e' rinominato

Passando da `v10` a `v12` il nodo a batteria e' diventato **`Meteo-7EAE0C`**
invece di `MeteoNode`. E' la trappola gia' documentata in CLAUDE.md - **un
default nuovo vince su una chiave NVS mai scritta**: quel nome era il default
del firmware, non una scelta salvata, e da `v11` il default e' "derivato dal
MAC".

Sull'hub il nodo **non si e' sdoppiato** (l'identita' e' il MAC), ma i suoi CSV
proseguono in `/nodi/Meteo-7EAE0C/` mentre lo storico fino a oggi resta in
`/nodi/MeteoNode/`. Decisione presa: **si lascia cosi' fino alla messa in
servizio**, quando i nodi prenderanno nomi parlanti - e quei nomi andranno
**scritti dalla pagina**, perche' solo cosi' finiscono in NVS e nessun
aggiornamento futuro potra' piu' cambiarli da sotto.

## Aggiornamento del 2026-08-27 (3) - migrare un nodo: prima si dimentica

Trovato spostando il nodo a batteria dall'hub C3 a quello S3, e non e' ovvio:
**un hub che ha gia' il nodo in registro risponde al suo HELLO anche a finestra
di associazione CHIUSA.** Sta in `link_peer.cpp`, ed e' deliberato:

```cpp
} else if (msg.msg_type == LINK_MSG_HELLO) {
    // Un peer gia' noto che manda di nuovo HELLO ha perso il proprio stato
    // di pairing (es. riavvio) ... rimandagli il WELCOME
    welcomePending = true;
}
```

Serve a non lasciare bloccato un nodo che si e' riavviato. Ma a un HELLO in
broadcast rispondono quindi TUTTI gli hub che quel nodo lo conoscono, e vince
chi arriva primo: al primo tentativo ha vinto EnvNode_C3, che lo aveva in NVS
dal 23 agosto. Il nodo e' tornato da lui, mentre l'hub S3 - che era in pairing -
se lo era messo in elenco senza ricevere un solo DATA (vanno in unicast
all'altro). **Dai due lati la cosa si legge in modo opposto**, ed e' il solito
guasto silenzioso: l'S3 mostra un nodo, il nodo dice di essere associato, e
nessuno dei due dice che parlano con qualcun altro.

**Ordine giusto per migrare un nodo**: 1) dimenticarlo sul vecchio hub, 2)
aprire la finestra sul nuovo, 3) power-cycle del nodo. Il power-cycle serve
comunque: il MAC dell'hub sta in RTC memory, e senza toglierlo di li' il nodo
non rifa' HELLO.

**Nota sulla batteria** (misurata sui pad BAT con la cella collegata e il nodo in deep sleep: 4,07 V). Dopo i tre
segmenti di scarica (4,18 / 4,12 / 4,10 / 4,08) la cella e' ancora intorno al
75-80%: **la pista "tensione che cede sul picco della radio" per i cinque
risvegli muti si sgonfia**, e resta in piedi quella del canale in RTC memory
contro un AP che se lo cambia - coerente col fatto che il riavvio dell'uscita
di sicurezza risolve, visto che riaccende il WiFi e riassocia. Il che vuol dire
anche che **cambiare hub non lo curera'**: la cura e' la Fase 9.

Contatori letti dal nodo mentre era sveglio: risvegli 31, consegnati 20,
boot_count 24, fw v10, sleep attivo, intervallo 300 s.

**Esito, al secondo tentativo con l'ordine giusto**: nodo dimenticato su
EnvNode_C3, finestra aperta sull'S3, power-cycle. Il nodo si e' associato
all'hub nuovo (`espnow_hub: E0:72:A1:F9:A2:B0`, boot_count 25, POWERON), e il
primo DATA e' finito in `/nodi/MeteoNode/2026-08-27.csv` con `fonte_ora=NTP` e
`seq 1`. Finestra di associazione richiusa subito dopo.

**La stazione e' ora tutta su `MeteoHub_S3`**: due nodi, entrambi online,
registrati su microSD, con web UI e OTA. `EnvNode_C3` e' tornato a fare solo il
nodo ambientale (`nodi: 0`) e non risponde piu' agli HELLO, non avendo piu'
nessuno in registro: **il rischio di riprendersi un nodo per sbaglio si e'
chiuso da se'**.

**Lo storico dei due nodi resta diviso in due**: fino al 27 agosto sulla card di
`EnvNode_C3` (`/nodi/MeteoEsp32/`, `/nodi/MeteoNode/`), da qui in poi su quella
dell'S3. Non e' stato unito: servirebbe un lettore di schede, e le due cartelle
si leggono benissimo separate. Chi guardera' quei grafici fra un mese deve pero'
saperlo.

**Il trend riparte da zero** su entrambi i nodi (tre ore prima di dire qualcosa
di sensato): `seedForecastDaSD()` ricostruisce dai CSV di QUESTA card, che oggi
comincia adesso.

## Aggiornamento del 2026-08-27 (2) — Fase 3 chiusa: SD, NTP, web UI, OTA

Tutto provato su hardware nella stessa sessione, con la scheda ancora al cavo.

**La microSD e l'e-ink convivono sul bus SPI.** Era il rischio rimasto in
sospeso dal bring-up (fatto senza la scheda Sense, quindi con il bus tutto del
pannello). Con la Sense montata: card montata, 14.901 MB liberi su 14.902, e il
pannello continua a disegnare. Due accortezze, entrambe nel codice: il CS della
card (GPIO21) alzato **prima** di toccare il bus, e `sd_begin()` che **non**
chiama `SPI.begin()` — lo ha già fatto il `.ino` per il display, sugli stessi
pin. Regge perché tutto gira in `loop()`; con un task proprio quel bus andrebbe
protetto.

**Quello che ora funziona**, misurato: WiFi (192.168.1.73, canale 1, RSSI -78),
NTP, pagina di stato con i nodi, `/update`, CSV dei nodi su card. Il primo DATA
del DOIT è finito in `/nodi/MeteoEsp32/2026-08-27.csv` con `fonte_ora=NTP`,
seq 32, e i valori giusti. **Lo storico del DOIT, interrotto stamattina con la
migrazione, riprende da qui.**

**L'OTA funziona su questa scheda**: 1.263.312 byte in **6,5 s** (193 kB/s),
risposta `OK`, riavvio, e dopo il riavvio SD montata, NTP sincronizzato e il
nodo rientrato **da solo** dal registro in NVS, a finestra di associazione
chiusa. Da adesso l'hub si aggiorna via rete.

**Canale ESP-NOW: si torna a `ESPNOW_LINK_CHANNEL_CURRENT` (0).** Prima della
Fase 3 qui c'era il numero fisso 1, perché senza WiFi nessuno imponeva il
canale; ora la scheda sta su un AP e forzarlo chiamerebbe
`esp_wifi_set_channel()` su una STA connessa. `remote_begin()` va dopo
`net_begin()`.

**La finestra di associazione resta chiusa all'avvio**, al contrario di
`EnvNode_C3`, e la pagina lo dice: i nodi noti stanno in NVS e rientrano
comunque, mentre un hub in ascolto si porterebbe via il primo nodo che si
riavvia in casa.

**Refresh del pannello, misurati**: completo ~2,2 s (4,8 s il primo dopo
l'accensione, che include il power-on del controller), parziale ~1 s.

**Cosa resta**: `ventilation.h` e il confronto dentro/fuori (serve un secondo
nodo posizionato fuori), le pagine immagine (Fase 5) e le pagine extra
(Fase 6). E il nodo a batteria è ancora su `EnvNode_C3`: ha senso spostarlo
qui adesso che questo hub registra e si aggiorna da solo, ma va fatto con un
power-cycle e la finestra aperta — e chiude anche il doppio hub acceso.

## Aggiornamento del 2026-08-27 — l'hub S3 riceve, e il DOIT ci si e' trasferito

**`MeteoHub_S3` non e' piu' solo il bring-up del pannello: e' un hub.** Trapiantati
da `projects/EnvNode_C3/` senza modifiche `remote_nodes.*`, `forecast.h` e
`rtc_time.*` (unica aggiunta: un overload `remote_begin(nome, canale)`, perche'
questa scheda non sta ancora su un AP e il canale deve sceglierselo). Sopra ci
sono la **pagina 1/6 NODI** — nome, temperatura in grande, umidita', pressione,
eta' del dato, trend, badge MUTO in negativo — e due cose nuove:

- **Il tasto BOOT fa due gesti**: breve cambia pagina, lungo (1,2 s) apre o
  chiude la finestra di associazione per 2 minuti. Finche' non c'e' la Fase 3
  quel tasto e' l'unica interfaccia dell'hub.
- **La finestra NON si apre da sola all'avvio**, al contrario di `EnvNode_C3`.
  Un nodo tiene un hub solo e lo adotta il primo che risponde al suo HELLO; il
  nodo a batteria fa HELLO ad ogni power-cycle e si riavvia da solo circa una
  volta ogni 14 ore, mentre `EnvNode_C3` ha la finestra normalmente chiusa. Un
  hub di sviluppo lasciato in pairing sul canale di casa se lo porterebbe via
  insieme al log su SD, che qui ancora non esiste.

**Il DOIT (`MeteoEsp32`) e' passato all'hub S3.** Power-cycle con la finestra
aperta: `boot_count` 10 → 11, `reset_reason` POWERON, `espnow_hub` da
`AC:A7:04:BF:11:48` (EnvNode_C3) a `E0:72:A1:F9:A2:B0` (la XIAO S3), primo DATA
`inviati: 1, falliti: 0`.

**Cade il limite noto dell'unicast hub-S3 ↔ nodo classico** (issue
arduino-esp32 #10895): rifatta esattamente quella combinazione, il pairing e'
stato immediato. Con il core 3.3.10 non si ripresenta. Aggiornato anche
CLAUDE.md, dove la raccomandazione diceva il contrario.

**Il log di boot di questa scheda non e' osservabile via USB.** Ogni cattura si
ferma a **256 byte esatti** — il buffer TX della CDC. All'apertura del monitor
la scheda si resetta, l'host completa l'enumerazione un paio di secondi dopo, e
con `Serial.setTxTimeoutMs(0)` tutto quello che eccede il buffer viene buttato:
le righe dell'hub, stampate subito dopo quelle del display, non arrivano mai.
Sembra un setup che si interrompe a meta'. E' la stessa forma delle altre
trappole di questo progetto — lo strumento con cui si vorrebbe guardare e' cio'
che impedisce di vedere — e il rimedio e' lo stesso: **la diagnostica sta sul
pannello**, non sulla seriale. Il piede della pagina NODI dice "canale 1" se la
radio e' su e "ESP-NOW NON ATTIVO" se l'init e' fallita, cosi' le due cose non
sono piu' la stessa pagina vuota.

**Quello che questo aggiornamento costa, e va chiuso presto**: da adesso i dati
del DOIT arrivano a una scheda che **non li salva** — niente microSD montata,
niente orario NTP, niente web UI ne' OTA. Il suo storico in
`/nodi/MeteoEsp32/*.csv` si ferma qui. La **Fase 3 diventa la priorita'**, e
finche' non e' fatta il nodo a batteria resta dov'e', su `EnvNode_C3`, che
continua a loggarlo.

Da fare subito dopo: **dimenticare `MeteoEsp32` su `EnvNode_C3`**
(`POST /api/nodi/dimentica?mac=70:4B:CA:82:9E:70`), o restera' in elenco come
nodo muto per sempre, cioe' un allarme falso permanente.

## Aggiornamento del 2026-08-26 — il terzo segmento, due riavvii in più, e la co-locazione finita

**Segmento 3 della misura di scarica, chiuso.** Stessa cella, `v10`, cadenza
300 s, letture al multimetro alle ~21:00 del 25 e alle ~20:30 del 26:

| | segmento 1 (`v9`) | segmento 2 (`v10`) | segmento 3 (`v10`) |
|---|---|---|---|
| cadenza | 60 s | 300 s | 300 s |
| hold sul VCC del sensore | no | sì | sì |
| finestra | 20,41 h | 24,93 h | **23,43 h** |
| pacchetti attesi / scritti | 1212 / 1212 | 294 / 294 | **282 / 272** |
| batteria (multimetro sui pad BAT, cella collegata) | 4,18 → 4,12 V | 4,12 → 4,10 V | **4,10 → 4,08 V** |
| caduta oraria | −2,94 mV/h | −0,80 mV/h | **−0,85 mV/h** |

La pendenza ripete quella del segmento 2, ma vale ancora l'avvertenza del 25 —
20 mV sono due cifre sul multimetro, quindi i due segmenti sono
**indistinguibili, non confermati**. Il fatto nuovo è un altro: il segmento 3
**non è pulito**.

**La rete di sicurezza dei cinque risvegli muti è scattata altre due volte.**
Letto dai CSV dell'hub (`/nodi/MeteoNode/`), la firma è identica ogni volta:
1508 s di silenzio (5 cicli da 300 s), `seq` che riparte da 1, poi altri ~10
minuti prima del primo DATA.

| silenzio da | riavvio (`seq` → 1) | dati persi |
|---|---|---|
| 2026-08-25 00:13 | 00:38 | 25,1 min (già annotato il 25) |
| 2026-08-25 21:14 | 21:39 | 25,1 min — **nuovo** |
| 2026-08-26 00:14 | 00:39 | 25,1 min — **nuovo** |

In totale, nel segmento 3: 4 buchi, 8 cicli persi, 70 minuti di dati mancanti su
23,43 h. **Il gemello a muro non ha un buco in nessuna delle tre finestre**,
quindi l'hub riceveva ed era il nodo a non essere sentito: stessa diagnosi del
25 (il canale in RTC memory contro un AP che se lo cambia da solo), ora su tre
occorrenze in due giorni. Non è un caso raro da manuale, è la normalità di
questa rete — la **Fase 9** smette di essere un'idea di comodo.

**Quanto costa un riavvio, in corrente.** Il funzionamento regolare a 300 s sta
sui ~6,5 mAh/giorno (44 µA dormendo = 1,06 mAh, più 288 risvegli da 0,68 s a
~100 mA = 5,4 mAh). Un intervento della rete di sicurezza accende WiFi e OTA per
la finestra di veglia da 5 minuti: a ~80 mA sono **~6,7 mAh**, cioè **più di un
giorno intero di funzionamento normale in un colpo solo**. I due eventi dentro
il segmento 3 valgono ~13 mAh contro i ~6,3 mAh consumati dal ciclo vero: **il
grosso della scarica osservata potrebbe non essere il deep sleep, ma i
riavvii.** Le correnti sono stime da datasheet mai misurate su questa scheda e
la capacità reale della cella è ignota, quindi il numero è buono entro un
fattore due — ma l'ordine di grandezza regge, e ribalta la lettura della
tabella qui sopra.

**Perché non si vede nel multimetro**: 20 mAh su una cella economica (1500 mAh
reali) sono l'1,3 % della capacità, cioè ~15-18 mV nel tratto alto della curva —
esattamente i 20 mV misurati, ma anche esattamente la risoluzione dello
strumento. **L'evento si vede nei dati (il buco, il `seq` che riparte) e non
nella tensione**: è la stessa asimmetria dell'`gpio_hold_en()`, al contrario.
Chi guardasse solo il multimetro concluderebbe che il segmento 3 conferma il 2.

**Il nodo a muro è stato spostato** (2026-08-26, staccato dalla presa USB verso
le 10:51, ora in camera): il buco di 3,2 min in `/nodi/MeteoEsp32/2026-08-26.csv`
è quello, non un guasto. Da lì in poi le sue letture di temperatura e umidità
sono di **un'altra stanza** — il delta con il nodo a batteria passa da −0,00 a
−0,37 °C alle 11:00 in punto, ed è una differenza fra ambienti, non fra sensori.
Chi guarderà i grafici fra sei mesi vedrà uno scalino senza spiegazione: è qui.

**La co-locazione è finita, ma i dati per la calibrazione erano già stati
raccolti.** È il confronto che il backlog aspettava da giorni. 225 campioni
appaiati (25 agosto 06:00-20:00 e 26 agosto fino alle 10:51, abbinati per
timestamp entro 60 s):

| | media (muro − batteria) | sd | min .. max |
|---|---|---|---|
| temperatura | **+0,016 °C** | 0,031 | −0,10 .. +0,08 |
| umidità | **+0,11 %** | 0,15 | −0,3 .. +0,7 |
| pressione | **−1,265 hPa** | 0,034 | −1,43 .. −1,17 |

Cosa se ne ricava:

- **I due AHT20 non hanno bisogno di alcun offset**: concordano entro il rumore
  di quantizzazione, temperatura e umidità insieme. `offset_temp`/`offset_rh`
  per nodo in NVS, previsti come lavoro da fare, **non servono** — ed è una
  decisione da prendere adesso che il numero c'è, non un lavoro da fare per
  scrupolo. La soglia che ci si era dati era 0,2 °C: siamo a un decimo di
  quella.
- **Risponde anche alla domanda lasciata aperta il 23**: la co-locazione non era
  "pulita", perché `MeteoNode` dorme e `MeteoEsp32` sta sveglio col WiFi acceso
  su un DevKit v1 che ha regolatore e USB-seriale sempre alimentati. Ci si
  aspettava quindi di misurare soprattutto l'**autoriscaldamento**, che era
  stato stimato valere gradi interi. Su 225 campioni **non si vede**: +0,016 °C
  con sd 0,031, senza deriva nelle ore dopo l'addormentamento. Il montaggio del
  sensore su cavo, lontano dalla scheda, evidentemente basta.
- **La pressione resta non calibrata fra nodi**, come deciso il 2026-08-22: la
  previsione usa il **trend**, e un offset costante sparisce nella differenza.
  Il numero ora però è misurato bene — **1,265 hPa, sd 0,034**, stabile su due
  giorni e **invariato dopo lo spostamento** (−1,20 contro −1,25, dentro la
  dispersione), come dev'essere visto che la pressione è la stessa in tutta la
  casa. Se un giorno si vorranno confrontare i valori assoluti di due nodi —
  oggi la dashboard li mostra affiancati — il numero è questo, e non serve
  rifare la co-locazione. Quale dei due sia *giusto* non lo dice: per quello
  serve un riferimento esterno (il QNH di una stazione vicina riportato alla
  quota di casa).
- La differenza di temperatura annotata il 23 (27,7 contro 27,2 °C) era
  **transitoria** — equilibrio termico non ancora raggiunto, o una delle due
  schede appena accesa. Quella di pressione (~1,4 hPa) era reale ed è ancora lì,
  ora quantificata a 1,265.

Per un altro punto di calibrazione i due nodi vanno rimessi insieme: da oggi il
confronto misura le stanze, non i sensori.

**Il nodo a muro è passato da `v5` a `v11`** (OTA su 192.168.1.72, 1,16 MB in
10,8 s, `reset_reason=SW`): era rimasto indietro di sei versioni. Il firmware
compilato per la DOIT DevKit v1 occupa ora l'**88 %** della partizione
(1 158 460 su 1 310 720 byte), e su questa board la tabella è fissa — il
margine per crescere è quello, e va tenuto d'occhio ad ogni aggiunta.

**E qui è saltata fuori una trappola che non è di questo progetto**, quindi sta
in `CLAUDE.md` ("Aggiornare un nodo: un default nuovo vince su una chiave NVS
mai scritta") e non qui: dopo il riavvio l'intervallo di misura era **300 s
invece di 60**, senza che nessuno l'avesse cambiato — `settingsLoad()` legge da
NVS con i default del **firmware nuovo**, e fra `v5` e `v10`
`INTERVALLO_DEFAULT_S` è passato da 60 a 300 (la cadenza del nodo a batteria).
La chiave su quel nodo non era mai stata scritta; l'altitudine, che invece lo
era, è sopravvissuta. Rimesso a 60 s con `GET /api/config?intervallo=60`, che
ora lo **scrive**. Da ricordare qui: **dopo ogni OTA su un nodo della stazione,
ricontrollare intervallo, altitudine e `sleep`** — sono i tre parametri il cui
default può cambiare, e `sleep` è quello che farebbe il danno peggiore.

---

## Aggiornamento del 2026-08-25 — il secondo segmento di scarica, e un guasto dell'hub

**Segmento 2 della misura di scarica, chiuso.** Stessa cella, `v10`, cadenza
300 s, con l'`gpio_hold_en()` sul VCC del sensore:

| | segmento 1 (`v9`) | segmento 2 (`v10`) |
|---|---|---|
| cadenza | 60 s | 300 s |
| hold sul VCC del sensore | no | sì |
| finestra | 20,41 h | **24,93 h** |
| pacchetti attesi / scritti | 1212 / 1212 | 294 / 294 |
| batteria (multimetro sui pad BAT, cella collegata) | 4,18 → 4,12 V | **4,12 → 4,10 V** |
| caduta oraria | −2,94 mV/h | **−0,80 mV/h** |

È un **indizio concorde, non una misura**: 20 mV sono due cifre sul
multimetro; il segmento 2 sta più in basso sulla curva del litio, dove scende
più piano di suo; e fra i due segmenti sono cambiate **due** cose insieme
(60→300 s e l'hold), quindi i due contributi non sono separabili. Serve sempre
il partitore.

**Il nodo si è riavviato alle 00:38 del 25**, e per la prima volta è scattata
la rete di sicurezza: `seq` da 75 a 1 (RTC memory persa = `ESP.restart()`, non
un risveglio) preceduto da 1508 s di silenzio, cioè **cinque cicli da 300 s** —
la firma esatta di `RISVEGLI_MUTI_MAX`. Nella stessa finestra il gemello a muro
ha consegnato senza un buco, quindi l'hub riceveva: era il nodo a non essere
sentito. **Il canale ESP-NOW oggi è 1, non il 6 delle prime prove**: l'AP l'ha
cambiato per conto suo. Un nodo sveglio lo segue riassociandosi, uno che dorme
resta sul canale in RTC memory e diventa sordo finché non si riavvia. È
esattamente il caso per cui il piano dice **di fissare il canale 2,4 GHz nel
router** — e che finora non era mai stato osservato dal vivo. La rete di
sicurezza ha funzionato, ma costa 25 minuti di dati e un riavvio.

**L'hub è rimasto fermo 456 s il 24 alle 21:00**, senza riavviarsi (lo esclude
`uptime`). Causa trovata e corretta in `EnvNode_C3` `v12`: `streamFile()` del
core non controlla se il client accetta i dati e ogni write può attendere 10 s,
quindi un client andato via a metà scaricamento tiene `loop()` dentro
l'handler. **Il danno non resta sull'hub**: senza `remote_loop()` i DATA dei
nodi arrivavano alla radio e nessuno li prelevava dal driver, che tiene solo
l'ultimo — nei log sembravano perdite radio. Meccanismo completo, e le due
schede dove il difetto **resta**, in `CLAUDE.md`. Da `v12` `/api/stato` riporta
anche `loop_max_ms`/`loop_max_dove`/`loop_lenti`/`invii_interrotti`: la
prossima volta la risposta è lì invece che in un'indagine sui CSV.

Censimento su 23 giorni di log dell'hub (33 184 righe): sette buchi sopra i
150 s in tutto, di cui uno da 47,8 min il 2026-08-02 (sviluppo) e gli altri fra
2,5 e 7,6 min. È un evento raro, non un difetto continuo — ma ogni occorrenza
si porta via anche i dati dei nodi.

---

## Aggiornamento del 2026-08-23 — il nodo è morto di notte, e cosa ne è seguito

Il nodo lasciato a batteria la notte fra il 22 e il 23 è stato trovato spento:
cella a **3,04 V** al multimetro, tutto di nuovo operativo con una carica. Non
torna il conto — una 18650 anche solo da 1500 mAh reali, col C3 in WiFi,
dovrebbe stare in piedi 25-35 ore, non una notte. Le ipotesi, in ordine di
probabilità: **non è morta la cella ma la scheda** (3,04 V non è protezione
intervenuta, che stacca a ~2,5 V, ma è coerente con l'LDO della XIAO che va in
dropout e manda il C3 in brownout loop — se è così, la parte di 18650 sotto
~3,3-3,4 V non è utilizzabile e va tolta dal calcolo dell'autonomia); oppure la
cella non era carica davvero; oppure un consumo parassita (il LED del modulo
sensore).

**Il partitore della batteria non si può ancora cablare**: i componenti non ci
sono. Conseguenze accettate, da non dimenticare:

- il nodo **non torna a batteria** finché non c'è. Tutto lo sviluppo del deep
  sleep si fa su USB, dove per giunta la Serial resta viva;
- senza tensione di cella non c'è cutoff, quindi nemmeno protezione dalla
  scarica profonda: la cella va ricaricata subito e non lasciata a 3,04 V;
- **l'unica diagnostica che resta è "il nodo ha smesso di parlare"**, e per
  questo il rilevamento del nodo muto è stato scritto subito, insieme alla
  ricezione, invece che in un secondo giro;
- non serve esattamente 2×1 MΩ: va bene qualunque coppia di resistenze uguali
  fra ~100 kΩ e 1 MΩ (a 100 k sono ~16 µA, meno dei ~44 µA di deep sleep). Il
  100 nF aiuta l'assestamento dell'ADC ma non è indispensabile.

**Ordine di lavoro deciso** (conta, perché quando il nodo dorme si perde lo
strumento con cui lo si debuggherebbe): ricezione sull'hub → invio dal nodo
ancora sveglio e su USB → deep sleep per ultimo.

**Fatto il 2026-08-23, e provato su hardware vero**: `EnvNode_C3` `v4` (hub
ESP-NOW) e `MeteoNode_C3` `v3` (invio ESP-NOW). **La catena nodo → hub
funziona.** Entrambi caricati via `/update` senza toccare nessun cavo. Vedi
"EnvNode_C3 come hub provvisorio" e "Fase 1 bis" più sotto.

Misure della prima prova, dall'hub:

| | |
|---|---|
| associazione | **19 s** dal riavvio del nodo |
| canale | **6**, ricavato da solo dall'AP da entrambi i lati |
| primo DATA | 27,09 °C / 42,53 %RH / 1015,78 hPa |
| cadenza appresa | dal **secondo** DATA: 60 s, soglia del muto scesa da 900 a 180 s |
| pacchetti persi | **0 su 4** |

**Trappola trovata strada facendo, e vale per tutto il repo**: il gestore
dell'upload OTA non chiamava `Update.abort()` sul caso `UPLOAD_FILE_ABORTED`,
quindi **un solo upload caduto a metà rendeva la scheda non più aggiornabile
via rete, per sempre**. È la spiegazione retroattiva del "su `MeteoNode_C3`
l'OTA non è mai riuscito" annotato qui sopra il 2026-08-22. Dettagli e
correzione in `CLAUDE.md`.

---

Stato al **2026-08-22**. Il pannello e-ink è arrivato il 2026-08-21 e
`projects/MeteoHub_S3/` — bring-up del solo pannello — è committato e
**funzionante su hardware**. Il primo sensore è stato saldato e cablato al nodo
il 2026-08-22: `projects/MeteoNode_C3/` per ora contiene **solo il bring-up del
sensore, con pagina web e OTA** — provato su hardware e funzionante — ma
niente ESP-NOW, né batteria, né deep sleep.

**OTA — usare la pagina `/update`, non `arduino-cli upload -p <ip>`.** Provate
entrambe il 2026-08-22 su `EnvNode_C3`: la POST multipart del `.bin` su
`/update` (campo del form `update`, basic-auth) ha funzionato, 1,2 MB in 29 s,
`HTTP 200 OK`, nodo ripartito e regolare. La strada `arduino-cli` invece
supera l'autenticazione e poi muore con `No response from device`: nel
protocollo ArduinoOTA è la **scheda** a ricollegarsi al PC per scaricare il
firmware, quindi serve una connessione in ingresso che il firewall di Windows
blocca. Da confermare, ma la pagina web risolve senza toccare il firewall.
Su `MeteoNode_C3` la stessa `arduino-cli` falliva ancora prima, in
autenticazione — quello resta inspiegato, e lì il `.bin` non è mai stato
caricato per davvero.

## Obiettivo

Misurare temperatura/umidità/pressione **dentro e fuori casa** e mostrare il
differenziale su un pannello e-ink, per sapere quando conviene aprire le
finestre per rinfrescare. Il pannello ospita anche altre pagine, la prima delle
quali è una galleria di immagini caricate via web.

```
nodi C3 (AHT20+BMP280, a batteria)  --ESP-NOW-->  hub S3 Sense
                                                    |-- pannello e-ink 4.2"
                                                    |-- microSD (log CSV)
                                                    +-- web UI + OTA
```

## Hardware

| Pezzo | Quantità | Stato |
|---|---|---|
| WeAct e-ink 4.2" 400×300 **bianco/nero** | 1 | arrivato il 2026-08-21 |
| XIAO ESP32-C3 (nodi sensore) | ≥ 2 | disponibili |
| XIAO ESP32-S3 Sense (hub) | 1 | disponibile — **la stessa che servirebbe a `projects/Timelapse_XIAO/`** |
| AHT20 + BMP280 (modulo combinato I2C) | ≥ 2 | in casa; il primo **saldato e cablato** al nodo il 2026-08-22 |
| 18650 3,7 V 3000 mAh nominali, con JST SM-2 | — | arrivate il 2026-08-19 |
| Connettori JST SM-2 maschio/femmina | — | disponibili |

I 3000 mAh delle celle economiche sono quasi sempre 1500–2200 reali:
dimensionare l'autonomia su quelli.

## Decisioni prese (con il perché)

1. **L'hub sta sempre su USB**, la 18650 è solo un UPS. Per ricevere ESP-NOW e
   servire la web UI la radio deve restare accesa: 60–100 mA continui, cioè
   20–30 ore a batteria. Il deep sleep va sui nodi, non sull'hub. Nota
   gradevole: l'e-ink è bistabile, quindi durante un blackout **il pannello
   continua a mostrare l'ultimo frame** anche a scheda spenta.
2. **Il dithering si fa nel browser**, non sull'ESP32. A bordo servirebbero
   decoder JPEG e PNG, ricampionamento a dimensione arbitraria, crop e
   Floyd–Steinberg su immagini da telefono di 12 megapixel. Nel browser sono
   poche decine di righe di canvas, l'anteprima è esatta, e il firmware si
   riduce a "ricevi 15.000 byte, scrivili su SD".
3. **Pannello solo bianco/nero.** La variante con il rosso raddoppia il buffer,
   non fa refresh parziale e ci mette ~15 s ad aggiornarsi.
4. **Il "quando aprire" non si decide sul solo delta di temperatura** ma
   confrontando l'**umidità assoluta** (g/m³) o il punto di rugiada tra dentro e
   fuori: se fuori è più fresco ma molto più umido, aprire peggiora le cose.
   Modulo `ventilation.h` header-only e puro, sullo stampo di
   `projects/EnvNode_C3/comfort.h`. **Serve isteresi**, o l'etichetta sfarfalla
   tra APRI e CHIUDI tutto il pomeriggio.
5. Il BMP280 regala gratis il **trend barometrico a 3 ore**, che è la vera
   previsione del tempo casalinga.

## Formato delle immagini — il contratto tra browser e firmware

```
400 x 300, 1 bit per pixel, NESSUN header: il file E' il framebuffer
riga  = 50 byte (400/8), righe = 300, totale = 15.000 byte esatti
MSB-first: il bit 7 del primo byte di ogni riga e' il pixel x = 0
1 = bianco, 0 = nero        (formato nativo della RAM del pannello)
percorso su SD: /images/<nome>.bin
nome: [A-Za-z0-9_-], max 24 caratteri
```

È il formato che `GxEPD2::writeImage()` spinge senza conversioni. Se al primo
test i colori risultassero scambiati si corregge con il flag `invert`, non
rifacendo nulla.

Conseguenza da ricordare: **non servono miniature**. La galleria web rilegge lo
stesso `.bin` e lo ridisegna su un canvas — niente seconda codifica, niente file
extra sulla card. 15 KB per immagine: il limite pratico non esiste.

## Fatto finora

`projects/MeteoHub_S3/www/dither.html` — pagina di ritaglio + dithering che gira
nel browser, senza dipendenze esterne. Ritaglio con pan/zoom nel riquadro
400×300, mipmap a dimezzamenti successivi per non aliasare le riduzioni forti,
luminosità/contrasto/gamma via LUT a 256 voci, Floyd–Steinberg (con serpentina)
/ Atkinson / Bayer 8×8 / soglia secca, inversione, anteprima 1:1 con simulazione
della resa e-ink, export del `.bin` e rilettura di un `.bin` per verifica.
Render completo misurato **13,4 ms**.

Verificato eseguendola davvero: 15.000 byte esatti, bianco `0xFF` / nero `0x00`,
MSB-first, giro `pack`/`unpack` identico, i quattro algoritmi funzionanti e
distinti, rotazione, inversione, sanificazione del nome file.
**Non provati**: il click su Scarica, il drag&drop, una foto vera con
orientamento EXIF.

`projects/MeteoHub_S3/MeteoHub_S3.ino` — **bring-up del pannello e-ink**,
scritto e **provato sull'hardware vero il 2026-08-21**: il pannello disegna, la
classe è quella giusta, il refresh parziale funziona. 431 KB di flash (12% della
partizione app), 38 KB di RAM globale. Girato sulla XIAO S3 **senza la scheda di
espansione Sense**, quindi il bus SPI era tutto dell'e-ink: la convivenza con la
microSD resta da provare. Non c'è
nulla della stazione meteo: né ESP-NOW, né SD, né web UI, né OTA. Fa quattro
cose in fila e cronometra tutto su Serial:

1. stampa quello che il driver dichiara di sé (dimensioni dopo la rotazione,
   `hasFastPartialUpdate`, tempi nominali);
2. schermata Adafruit_GFX: cornice, quattro tacche **diverse** agli angoli
   (così una rotazione o uno specchio non possono sembrare giusti), diagonale,
   tre corpi di testo, barre di retino 100/50/25/6%;
3. schermata costruita a mano **nel formato del progetto** — 15.000 byte, 1 bpp,
   MSB-first, 1 = bianco — e spinta con `drawImage()`. Verifica il contratto con
   `dither.html` prima che esista una riga di web UI: se i bit fossero
   impacchettati al contrario il righello a passo 8 px scivola, se il passo riga
   non fosse 50 byte la diagonale si spezza;
4. cinque refresh parziali cronometrati; poi a regime un contatore ogni 20 s,
   con un refresh completo ogni 10 — la politica antighosting del piano,
   accelerata per vederla lavorare in pochi minuti.

**Verifica visiva fatta sul pannello** (foto delle pagine, 2026-08-21):

- **orientamento giusto, nessuno specchio**: le quattro tacche d'angolo sono
  ognuna al suo posto (pieno in alto a sinistra, vuoto in alto a destra,
  barretta in basso a sinistra, cerchio in basso a destra) e la diagonale va da
  angolo ad angolo senza scalini;
- **il contratto del formato immagine e' confermato sul vetro**: righello a
  passo 8 px attaccato alla cornice sinistra (quindi MSB-first: il bit 7 e'
  davvero il pixel x = 0), diagonale continua su tutta la larghezza (quindi il
  passo riga e' 50 byte), scacchiera a 1 px che rende grigio uniforme e
  scacchiera a 2 px nettamente piu' grossa, nero pieno e bianco pieno
  affiancati con buon contrasto. `dither.html` puo' produrre `.bin` senza
  correzioni: niente `invert`, niente `mirror_y`;
- **le quattro densita' di retino si distinguono tutte** (100/50/25/6%), quindi
  il dithering delle pagine immagine ha senso su questo pannello;
- i font Adafruit GFX sono leggibili fino al corpo piccolo (`FreeMonoBold9pt`);
  `U8g2_for_Adafruit_GFX` continua a non servire.

**Misure vere, dal log della scheda** (contano piu' dei tempi nominali del
driver, che dichiara 1200/400 ms):

| Operazione | Tempo |
|---|---|
| refresh completo del pannello | **2197 ms** |
| refresh parziale | **562 ms** |
| pagina immagine intera: 15.000 byte + refresh (`drawImage`) | **737 ms** |
| aggiornamento del riquadro contatore, con `hibernate()` | **827 ms** |

Da cui due cose che cambiano il disegno delle pagine:

- **il parziale costa uguale qualunque sia la finestra** (l'SSD1683 fa comunque
  una passata su tutto il pannello): aggiornare un numerino costa quanto
  aggiornare mezza pagina. Non ha senso spezzettare la pagina in tante
  finestrelle per risparmiare — conviene un solo parziale che riscrive tutta la
  zona dei valori;
- **una pagina immagine costa 737 ms**, cioe' meno di un refresh completo: il
  formato del progetto passa senza conversioni, come previsto.

**Trappola trovata sull'hardware — la `Serial` che blocca.** Con il cavo USB
staccato (o collegato ma senza nessuno che legga la porta) il buffer del CDC si
riempie e ogni `printf` aspetta il proprio timeout: un aggiornamento da 827 ms
e' diventato **10.639 ms**, quasi tutti passati dentro le diagnostiche interne
di GxEPD2 (`_Update_Full`, `_PowerOff`, abilitate dal primo parametro di
`display.init()`). Rimedio, in cima a `setup()`:

```cpp
Serial.setTxTimeoutMs(0);   // se nessuno ascolta, il log si butta
```

**Riguarda anche gli altri progetti del repo**: `EnvNode_C3` e `Timelapse_XIAO`
stanno accesi per settimane senza cavo USB e nessuno dei due lo fa — da
verificare se ne soffrono (li' non c'e' GxEPD2, ma il meccanismo e' lo stesso).

**Tasto BOOT** (GPIO0): avanza di una pagina. Le pagine sono cinque — geometria,
formato-progetto, contatore, foto, bianca — e dopo l'ultima si ricomincia, cosi'
smettere di premere lascia sempre il pannello pulito. L'elenco di pagine con la
loro funzione di disegno e' in piccolo l'astrazione di Fase 6; il cambio pagina
e' sempre un refresh completo.

**Catena `dither.html` → pannello chiusa** (2026-08-21): una foto vera passata
dalla pagina (ritaglio, rotazione, Floyd-Steinberg a serpentina), esportata col
pulsante **Scarica — che ha prodotto 15.000 byte esatti** — e incollata da uno
script in `foto_prova.h`, si vede sul pannello **senza toccare un byte**: nessun
`invert`, nessun `mirror_y`, nessuna riga di conversione nel firmware. Il
percorso e' identico a quello finale, cambia solo da dove arrivano i byte (oggi
la flash, domani `/images/<nome>.bin` sulla SD). L'header **e' solo per la
prova**: 15 KB di flash per immagine non e' una strada percorribile, sparisce
quando ci sara' la microSD.

**Risultato sul vetro** (seconda passata, verificata in foto): la scena si legge
— testo, struttura e mezzitoni distinguibili — e l'**orientamento e' giusto**,
confermato guardando il pannello. Resta un pulviscolo sul fondo chiaro invece di
bianco pulito: si toglie alzando ancora (bri 30, gamma 1,35 → ~18-20% di nero),
al prezzo dei dettagli piu' tenui. Scelta di gusto per soggetto: conviene con
molto cielo o molto muro, non sui ritratti.

**Taratura del dithering — la lezione della prima prova.** A impostazioni
neutre la foto e' uscita col **52% di pixel neri** e sul pannello era una
poltiglia grigia: il fondo chiaro della scena diventava un retino a meta'
densita' invece che carta bianca. L'e-ink comprime la scala (il bianco e' un
grigio chiaro, il nero un carbone), quindi una conversione *fedele* rende
piatta. Rifatta con **luminosita' +20, contrasto +12, gamma 1,22 → 27,9% di
nero**. Regola pratica da cui partire: per una scena in prevalenza chiara si
punta al **25-30% di nero**, e si guarda quel numero, non l'anteprima a
schermo — il monitor mente sul contrasto, il conteggio no.

**Gotcha di `dither.html` da ricordare** quando la si integrera' nella web UI
dell'hub (Fase 5): `render()` si coalescia su `requestAnimationFrame` e alza un
flag `pending` che solo il frame successivo riabbassa. In un tab **non visibile**
quel frame non arriva, quindi il flag resta alzato e ogni render successivo esce
subito: la pagina sembra viva (i cursori si muovono, le etichette cambiano) ma
non ricalcola piu' niente, e un export fatto in quello stato salva l'**ultimo
render riuscito**, non quello che si crede. Con un utente vero davanti si
ricompone da solo appena il tab torna in primo piano, quindi non e' urgente, ma
va saputo: **il numero di nero e' l'unico modo di accorgersene**.

Restano non provati di `dither.html`: il **drag&drop** (l'immagine e' stata
passata all'`<input type=file>`, che e' lo stesso gestore ma non la stessa
strada) e una foto con **orientamento EXIF** non normalizzato — quella usata
veniva da WhatsApp, che l'EXIF lo appiattisce.

**Effetto collaterale di `setTxTimeoutMs(0)`, da sapere**: il log seriale ora
esce solo se dall'altra parte c'e' un terminale vero che asserisce DTR. Un
lettore passivo della porta (uno script che apre la COM e legge senza alzare
DTR) non riceve niente — verificato, una cattura di 5 minuti e' tornata vuota.
Non e' un difetto: e' il prezzo di non far mai aspettare il firmware. Per
leggere il log si usa il monitor seriale dell'IDE.

Nient'altro esiste ancora: nessun altro sketch, nessun commit. Libreria **GxEPD2 1.6.9** installata via Library Manager il
2026-08-21; `U8g2_for_Adafruit_GFX` per ora non serve, i font `FreeSansBold*`
di Adafruit GFX bastano.

## Da fare

### Fase 1 — nodo `projects/MeteoNode_C3/`, su USB, senza deep sleep

Legge AHT20+BMP280 e manda un DATA ESP-NOW. Serve solo a validare sensore e
collegamento prima di aggiungere batteria e sleep.

**Fatto il 2026-08-22 — bring-up del sensore, con web UI.** Come per l'hub,
prima il bring-up e poi il resto: `MeteoNode_C3.ino` oggi accende il sensore,
legge il chip ID del BMP280, stampa le misure ogni 2 s e offre i comandi
`s`/`r`/`p` (scan I2C, power-cycle, spegni-accendi) **sia da seriale sia da
una pagina web** (`net_ota.*` + `web_ui.*` ripresi da `EnvNode_C3`), perche' a
batteria la Serial non c'e' e il test sarebbe cieco. Niente ESP-NOW, niente
deep sleep, partitore batteria non ancora cablato (`BATTERY_ADC_ENABLED 0`).
Serve a distinguere una saldatura fredda da un errore di firmware **prima**
che ci sia firmware da sbagliare.

**Provato su hardware il 2026-08-22**, tutto verificato: AHT20 a 0x38, BMP280
a **0x77** (non 0x76: il fallback nel codice serve), chip ID 0x58 quindi
BMP280 vero e non un BME280 travestito; misure plausibili e stabili
(~28 °C, ~50 %RH, ~1011 hPa) e coerenti con `EnvNode_C3` interrogato in
parallelo; alimentazione da GPIO confermata dalla pagina web (spegnendo, le
letture si congelano); WiFi a −39/−48 dBm sul **canale 6**, che e' gia' il
canale di default di `EspNowLink` — comodo, ma da fissare nel router come
dice la Fase 4.

**Aggiunto lo stesso giorno (firmware `v2`), provato su hardware a batteria**:

- **Previsione dal trend barometrico a 3 ore** (`forecast.h`, header-only e
  puro come `comfort.h`): pressione riportata al livello del mare, trend
  classificato con le soglie convenzionali (0,5 / 1,6 / 3,5 / 6,0 hPa) e
  isteresi per non far sfarfallare l'etichetta, testo di previsione che
  combina trend e valore assoluto. Finché non ci sono tre ore di storico dice
  "raccolgo dati" invece di inventare.
- **Intervallo di misurazione impostabile da pagina** (2–3600 s, default 60),
  persistito in NVS. La prima lettura si fa subito all'avvio e non dopo un
  intervallo, o con l'intervallo a un'ora il nodo sembrerebbe rotto per
  un'ora dopo ogni riavvio.
- **Storico 24 h in RAM e tre grafici SVG** disegnati a mano nella pagina,
  senza librerie esterne. Griglia fissa da 2 minuti, 720 slot, ~4,3 kB; ogni
  slot è la media delle misure cadute nella finestra, gli slot senza dati
  restano buchi visibili nella linea invece di essere interpolati.
  `/api/storico` è servito **a blocchi**, non come una String unica da 10 kB.
  **Differenza da `EnvNode_C3` da tenere a mente**: là i grafici vengono dai
  CSV sulla microSD, qui non c'è microSD e lo storico si azzera a ogni
  riavvio. I dati storici veri li terrà l'hub, quando ci sarà l'ESP-NOW.
- **Altitudine impostabile e calibrabile**: si inserisce la pressione al
  livello del mare letta da un bollettino e il firmware ricava la quota dalla
  pressione che sta misurando. Serve solo a rendere il numero confrontabile
  coi bollettini — il trend, e quindi la previsione, non dipende
  dall'altitudine. Default 40 m per Trieste: **è una stima, va calibrata**.
  Il partitore della batteria non è ancora cablato.

Due cose imparate, che valgono per tutto il repo:

- **`Serial.setTxTimeoutMs(0)` e' obbligatorio sulle board con USB nativa**
  (XIAO C3/S3). `Serial` non e' una UART: e' la CDC, e senza un host che
  svuoti il buffer le `print()` BLOCCANO fino a un timeout interno,
  fermando `loop()` — quindi web server, OTA e letture. Il sintomo non
  somiglia alla causa: da rete la pagina moriva dopo ogni comando che stampa
  molte righe, mentre col monitor seriale collegato le stesse operazioni
  erano istantanee. **Vale anche per `Timelapse_XIAO`, `XIAO_S3_Camera` e
  `MeteoHub_S3`**, che stanno accesi per giorni senza cavo: da verificare.
- **La scansione I2C non va nell'init** ma solo su richiesta, e `Wire`
  vuole `setTimeOut(10)` (il default e' 50 ms per indirizzo vuoto).
  Init misurato: 251 ms.

- `value[0]` = °C, `value[1]` = %RH, `value[2]` = hPa — i tre float di
  `link_message_t` bastano esatti. `battery_mv` valorizzato.
- Valutare un `link_node_type_t` nuovo **in coda** all'enum (aggiungere in fondo
  è retrocompatibile), oppure riusare `LINK_NODE_SENSOR_TEMPERATURE`.
- **Pin (XIAO ESP32-C3)** — cablaggio reale, saldato il 2026-08-22:

  | Filo del modulo | Pin | GPIO |
  |---|---|---|
  | SCL | D2 | 4 |
  | VCC (**commutato**, vedi Fase 4) | D3 | 5 |
  | SDA | D4 | 6 |
  | GND | GND | — |

  SCL sta su **D2 e non sul D5/GPIO7 di default**: sull'ESP32-C3 l'I2C passa
  dalla GPIO matrix, quindi i pin si scelgono dove conviene e `Wire.begin()` li
  vuole espliciti. D2/GPIO4 non è di strapping (lo sono GPIO2/8/9) ed è
  RTC-capable come serve alla Fase 4. Resta libero D5/GPIO7. Il VCC **non** va
  al pad 5V: è alimentato solo dalla USB e a batteria è morto.
- Partitore batteria su **D1/GPIO3**, tenuto libero apposta; mai su GPIO2/8/9
  (strapping) e mai su ADC2 (inutilizzabile con il WiFi acceso): 2×1 MΩ + 100 nF.
- **Collegare l'antenna esterna** del C3. Senza, da fuori attraverso un muro non
  arriva niente.
- **Dissaldare il LED di alimentazione** del modulo sensore se ce l'ha: 2 mA
  sempre accesi svuotano la 18650 in tre settimane.
- Compilazione. Finché è solo il bring-up è self-contained, **niente**
  `--libraries`; quando arriverà l'ESP-NOW lo vorrà, a differenza di
  `EnvNode_C3`, perché userà `EspNowLink`:
  ```
  arduino-cli compile --fqbn "esp32:esp32:XIAO_ESP32C3:PartitionScheme=min_spiffs" projects/MeteoNode_C3
  ```
  **Attenzione al CDC**: la board è `XIAO_ESP32C3`, non `esp32c3` generica, e
  come sulla XIAO S3 ha `CDCOnBoot` già Enabled di default — nel FQBN
  `CDCOnBoot=cdc` significherebbe *Disabled*. Qui non va messo nulla.
- Librerie esterne: **Adafruit AHTX0** + **Adafruit BMP280 Library** (+ Adafruit
  Unified Sensor, Adafruit BusIO). Installate il 2026-08-22.
- **Se il chip ID esce 0x60** il modulo monta un BME280, non un BMP280: ha anche
  l'umidità e vuole la libreria Adafruit BME280. Il bring-up lo dice a schermo.

### `EnvNode_C3` come hub provvisorio (fatto il 2026-08-23, `v4`)

`MeteoHub_S3` non esiste ancora come hub — è solo il bring-up del pannello — ma
il nodo ha bisogno di qualcuno che lo ascolti *prima* di poter dormire. Il
posto naturale è `projects/EnvNode_C3/`: è l'unica scheda di casa sempre accesa,
in funzione da oltre dieci giorni, con orologio NTP, microSD e web UI.

Non è solo comodità. **Il deep sleep uccide lo storico del nodo**: i 720 slot in
RAM e la previsione a 3 ore di `forecast.h` si azzererebbero ad ogni risveglio,
cioè ogni cinque minuti. Quella serie *deve* stare su una scheda sempre accesa
con un orologio vero. Ed è anche il banco di prova del lato hub di `EspNowLink`,
finora esercitato solo dalle demo: le modifiche che servono qui sono le stesse
che vorrà `MeteoHub_S3`.

**Cosa c'è** (`remote_nodes.h/.cpp`, ~230 righe, più tre rotte in `web_ui.cpp`):
ricezione dei DATA, tabella dei nodi in RAM con valori/cadenza/pacchetti persi/
riavvii, rilevamento del nodo muto, pagina `/nodi` con pairing e stato,
`/api/nodi` e `/api/pairing`. Costo: **+25 KB di flash** (63% → 64% della
partizione) e +1,1 KB di RAM globale.

**Scelte da conoscere**:

- **Canale `ESPNOW_LINK_CHANNEL_CURRENT` (0), non un numero esplicito.** È il
  motivo per cui l'ESP-NOW funziona senza toccare il router: questa scheda è su
  un AP, il canale lo detta lui, e `esp_wifi_set_channel()` su una STA connessa
  non serve o fa danni. Con lo 0 i peer sono registrati sul "canale corrente" e
  seguono l'AP da soli, anche se il WiFi si connette *dopo* `remote_begin()`.
  Resta vero che tutti i nodi devono stare sul canale dell'AP: `/api/nodi` lo
  riporta apposta, perché un nodo che dorme senza WiFi dovrà impostarlo a mano.
- **La soglia del "muto" è osservata, non configurata.** Il nodo decide la
  propria cadenza dalla sua pagina (2-3600 s): duplicare quel numero sull'hub
  sarebbe solo un modo per andare fuori sincrono. Si misura l'intervallo fra un
  DATA e il successivo e si dichiara muto dopo ~2,5 intervalli, con clamp a
  [90 s, 2 h]. I delta a cavallo di un riavvio del nodo, o più lunghi di 6 ore,
  non entrano nella media: senza quel filtro una notte di silenzio alzerebbe la
  soglia a giorni e il muto non scatterebbe mai più.
- **Il registro dei nodi è persistito in NVS** (fatto il 2026-08-23, `v7`), che
  era il prerequisito della Fase 4. Si salvano **solo MAC, tipo e nome**: il
  MAC è l'identità vera, bruciata nel chip e stabile ai riflash. Al boot i nodi
  tornano nel driver con `Link_Hub_AddPeer()`, quindi i loro DATA arrivano
  **anche a finestra di pairing chiusa** — che è ciò che serviva al deep sleep,
  dove un nodo può svegliarsi molto dopo i 5 minuti di finestra.
  **I valori non si salvano**, di proposito: dopo un riavvio l'hub mostrerebbe
  come "attuale" una lettura vecchia di giorni, cioè il guasto che il
  rilevamento del nodo muto serve a evitare. Verificato sull'hardware: al primo
  affaccio dopo il riavvio il nodo c'è con `pacchetti: 0`, `dati: false`,
  `valori: null`, e si riempie al primo pacchetto vero.
- **"Dimentica nodo"** (`POST /api/nodi/dimentica?mac=…`, pulsante su `/nodi` e
  in dashboard): toglie il nodo da libreria, RAM e NVS. Serve perché l'identità
  è il MAC — sostituendo una scheda, quella vecchia resterebbe in elenco per
  sempre come nodo muto, cioè un allarme falso permanente. Rovescio della
  medaglia: se il nodo dimenticato è ancora acceso e si crede associato non
  manda più HELLO, quindi per riprenderlo serve una finestra di pairing aperta
  o un suo riavvio.
- **La finestra di pairing si riapre da sola per 5 minuti ad ogni avvio**, ora
  solo per i nodi non ancora in elenco.
- **In pairing l'hub adotta anche un DATA unicast da un nodo sconosciuto**
  (correzione a `libraries/EspNowLink`, 2026-08-23). Senza, dopo un riavvio
  dell'hub il nodo — che si crede ancora associato e quindi **non manda più
  HELLO** — restava invisibile per sempre, e in modo **silenzioso da entrambe
  le parti**: l'ACK di ESP-NOW è di livello radio e arriva comunque, quindi il
  nodo contava i propri invii come riusciti (visti 15 su 15, zero falliti,
  pagina del nodo tutta verde) mentre l'hub non mostrava niente. Verificato dal
  vivo: caricato l'hub corretto **senza toccare il nodo**, che era proprio in
  quello stato, è stato riadottato alla trasmissione successiva (61 s) con
  dentro già i valori di quel pacchetto.
- **Due interfacce, di proposito.** `/nodi` è una pagina a sé **in PROGMEM**,
  quindi raggiungibile anche con una `dashboard.html` vecchia o rotta sulla SD:
  è la via di recupero, come `/dashboard-upload`. La dashboard personalizzata ha
  in più la card "Nodi remoti" (caricata sulla SD il 2026-08-23), che rilegge
  `/api/nodi` **un giro su tre** (15 s) invece che ad ogni tick: il WebServer è
  sincrono, e raddoppiare le richieste per una lista che cambia ogni minuto
  sarebbe tempo tolto a campionamento, SD e OTA. Quando serve reagire subito ci
  pensano i contatori `nodi`/`nodi_online`/`pairing` che `/api/stato` porta
  già, e che forzano un rilettura immediata quando cambiano.
- **Il nome del nodo arriva dalla radio**, quindi nella dashboard va scritto
  come testo e mai come markup: sedici caratteri scelti da chiunque sia a tiro
  d'antenna non sono un posto dove fidarsi.
- **Compilare ora vuole `--libraries libraries`**, che per `EnvNode_C3` prima
  non serviva.

**Fatto anche il log su SD dei valori remoti** (`v9`), in
`/nodi/<NOME>/AAAA-MM-GG.csv` — cartella separata da `/logs`, che ha una
scansione che si aspetta solo file, e che resta "quello che questa scheda
misura" contro "quello che le viene raccontato". Colonne
`ts_iso,ts_unix,fonte_ora,mac,seq,temp_c,hum_pct,press_hpa,batt_mv`: il MAC in
ogni riga perché il nome di un nodo può cambiare mentre il MAC no, `seq` perché
i pacchetti persi si vedano, e campo **vuoto** invece di zero per un valore che
il nodo non ha potuto misurare. Elenco e download da `/nodi`, caricati solo su
richiesta per non scansionare la card ad ogni polling.

**Da fare qui, quando si torna sopra**: spostamento di `forecast.h` dal nodo
all'hub, e i grafici dei nodi remoti nella dashboard (oggi c'è il download del
CSV, non ancora una curva).

### Fase 1 bis — invio ESP-NOW dal nodo (fatto il 2026-08-23, `v3`)

`projects/MeteoNode_C3/hub_link.h/.cpp`, gemello di quello del nodo camera ma
senza comandi. Il nodo manda un DATA ad ogni ciclo di misura (60 s di default,
è lo stesso intervallo già impostabile da pagina).

- **Canale**: `ESPNOW_LINK_CHANNEL_CURRENT` finché è connesso all'AP, canale
  fisso 6 come ripiego se l'AP non c'è. Quest'ultimo ramo oggi è solo una rete
  di sicurezza ma **diventerà la strada normale col deep sleep**, quando il
  nodo non si connetterà più al WiFi.
- **`value[0..2]` = °C, %RH, hPa**, con `LINK_NODE_SENSOR_TEMPERATURE` riusato
  invece di aggiungere un tipo nuovo in coda all'enum: finché i tipi di nodo
  sono due, cambiare la libreria condivisa non porta niente. Rimandabile.
- **La pressione si trasmette GREZZA**, non riportata al livello del mare: la
  correzione dipende dall'altitudine, che su questo nodo è ancora il default da
  40 m mai calibrato, e trasmettere il valore corretto scriverebbe un errore
  sistematico dentro lo storico dell'hub per sempre. Il trend — cioè la
  previsione — non cambia in nessuno dei due casi, è un offset costante.
- **Si trasmette anche una lettura fallita**, con NAN sui canali mancanti: "sono
  vivo ma il sensore non risponde" è una informazione, il silenzio no — da fuori
  sarebbe indistinguibile da un nodo morto, che è esattamente ciò che l'hub sta
  cercando di riconoscere. L'hub li serve come `null` (vedi la trappola del
  `String(NAN)` in `CLAUDE.md`).
- La pagina del nodo mostra stato di associazione, canale reale e contatori
  inviati/falliti: sono l'unico modo di accorgersi che la radio ha smesso di
  consegnare mentre il resto della pagina sembra a posto.
- **Compilare ora vuole `--libraries libraries`** anche per questo sketch:
  ```
  arduino-cli compile --fqbn "esp32:esp32:XIAO_ESP32C3:PartitionScheme=min_spiffs" --libraries libraries projects/MeteoNode_C3
  ```

**Da fare qui**: `battery_mv` resta 0 finché non c'è il partitore, e il
`forecast.h` andrà spostato sull'hub quando il nodo dormirà (la sua RAM si
azzera ad ogni risveglio).

### Secondo nodo su ESP32 "classico" (2026-08-23, `v4`)

Stesso sketch `projects/MeteoNode_C3/`, **una sola copia**, con pin, nome nodo,
hostname OTA e guardia della Serial scelti a compile-time da
`#if defined(CONFIG_IDF_TARGET_ESP32)`. Due cartelle gemelle sarebbero
divergute al primo bugfix; il prezzo è che il nome della cartella dice `_C3` ma
ci gira anche un ESP32 classico.

**Cablaggio sulla DOIT ESP32 DevKit v1** (provato e funzionante):

| Filo del modulo | Pin | GPIO |
|---|---|---|
| SDA | D21 | 21 |
| SCL | D22 | 22 |
| VCC (**commutato**) | D26 | 26 |
| GND | GND | — |

GPIO26 perché è RTC-capable (servirà a `gpio_hold_en()` col deep sleep), non è
di strapping ed è libero.

**Il motivo per cui i pin non potevano restare quelli della XIAO**: sull'ESP32
classico i **GPIO6-11 sono la flash SPI**, cioè proprio il GPIO6 che sulla XIAO
fa da SDA. Gli stessi numeri, sull'altro chip, non sono liberi ma fatali. Fuori
uso anche GPIO0/2/12/15 (strapping) e GPIO34-39 (solo ingresso). Il partitore
della batteria, quando ci sarà, va su GPIO35 (ADC1): **non** sul GPIO3, che lì
è la RX della UART0.

**`Serial.setTxTimeoutMs(0)` non compilava**: sull'ESP32 classico la `Serial` è
una UART vera, non la CDC USB, e quel metodo non esiste. Ora è dietro
`#if ARDUINO_USB_CDC_ON_BOOT`, che era già la regola scritta in `CLAUDE.md` ma
non applicata in questo sketch.

**Compilazione** (la board DOIT non espone l'opzione `PartitionScheme`: è fissa
a `default`, 1280 kB per app, con OTA):

```
arduino-cli compile --fqbn "esp32:esp32:esp32doit-devkit-v1" --libraries libraries projects/MeteoNode_C3
```

Occupazione: **87% della partizione app** (1.141.972 byte su 1.310.720). Ci sta,
ma è stretto: se questo sketch cresce ancora, su questa board servirà una
tabella delle partizioni su misura.

**Risultati**: sensore riconosciuto subito (AHT20 a 0x38, BMP280 a **0x77**,
chip ID 0x58), letture coerenti con l'altro nodo a pochi centimetri, ESP-NOW
associato all'hub **immediatamente**, zero pacchetti persi. Vedi anche
l'aggiornamento al "Limite noto" in `CLAUDE.md`: **il problema documentato
riguardava l'hub S3, non l'ESP32 classico come nodo.**

**Bug trovato grazie a questa prova** (`libraries/EspNowLink`): l'hub
**non aggiornava mai nome e tipo di un peer dopo il primo messaggio**. La
scheda aveva addosso `Link_Node_Demo` e si era associata come "TempTest"; dopo
averla riprogrammata come nodo meteo, l'hub ha continuato a chiamarla TempTest
**mostrando temperatura, umidità e pressione vere** — il modo peggiore di
sbagliare, perché tutto sembra funzionare. Il tipo conta anche più del nome:
la UI ci sceglie le unità di misura. Ora si aggiornano ad ogni messaggio, e
quando cambiano viene riscritta anche la NVS.

### Fase 2 — hub `projects/MeteoHub_S3/`, pannello e-ink

Valori a schermo, niente SD/web ancora. Valida GxEPD2 e il refresh parziale.

- Libreria **GxEPD2** + Adafruit GFX; **U8g2_for_Adafruit_GFX** se servono font
  grandi decenti per i numeroni.
- **Pannello identificato** (2026-08-21, etichetta sul flat): è l'**E042A87**,
  controller **SSD1683** — confermato dal repo WeAct, che per il 4.2" B/N tiene
  `Doc/4.2 Inch Black&Write/英瑞达E042A87（BW）.pdf` +
  `4D2_BW_400X300_1683_UT From MCU.c` e il `Doc/SSD1683_Datasheet.PDF`. **Il
  refresh parziale c'è**, come il piano dava per scontato.
- **Classe GxEPD2: `GxEPD2_420_GDEY042T81`** (400x300, SSD1683). È quella usata
  dall'esempio ufficiale WeAct per questo modulo
  ([`Example/EpaperModuleTest_Arduino_ESP32S3`](https://github.com/WeActStudio/WeActStudio.EpaperModule)),
  quindi è provata sull'hardware vero, ed è il default da cui partire.
  L'alternativa è `GxEPD2_420_GYE042A87`, che in GxEPD2 corrisponde alla sigla
  del pannello alla lettera (`GYE042A87 … SSD1683 (HINK-E042-A07-FPC-A1)`):
  stesso controller, cambiano init e LUT del parziale. Terzo ripiego, se fosse
  un lotto vecchio: `GxEPD2_420` (GDEW042T2, UC8176, solo refresh completo).
  **Tenere la scelta dietro un `#define`** in cima allo sketch: cambiarla è una
  riga, e non si perde tempo se il ghosting del parziale non convince.
- L'esempio WeAct chiama `display.init(115200, true, 50, false)`: il **50** è la
  durata dell'impulso di reset in ms (il default di GxEPD2 è più corto). Se
  all'accensione il pannello sembrasse morto, è il primo parametro da guardare.
  Il flag `hasFastPartialUpdate` va interrogato a runtime, come fa l'esempio,
  invece di darlo per buono.
- 15.000 byte stanno in RAM interi: modalità full-buffer, niente paginazione.
- **Refresh**: parziale ogni 5–10 min, **completo ogni ora o al cambio pagina**,
  o il ghosting si accumula. `hibernate()` dopo ogni refresh.
- **Pin — l'e-ink condivide il bus SPI con la microSD della Sense** (l'e-ink non
  usa MISO, gli basta un CS separato):

  | Segnale | GPIO | Nota |
  |---|---|---|
  | SCK / CLK | 7 (D8) | condiviso con la SD |
  | MOSI / DIN | 9 (D10) | condiviso con la SD |
  | CS | 2 (D1) | dedicato |
  | DC | 3 (D2) | dedicato |
  | RST | 4 (D3) | dedicato — serve a `hibernate()` |
  | BUSY | 1 (D0) | dedicato |

  Restano liberi D4/D5 (GPIO5/6) per l'I2C e il **tasto BOOT (GPIO0)** per
  cambiare pagina: nessun bottone da aggiungere.
  **Se la condivisione SPI desse problemi**, ripiego: bus dedicato all'e-ink su
  D0–D5, rinunciando al sensore I2C locale sull'hub; GPIO43/44 (D6/D7) sono
  ulteriore margine, visto che la `Serial` passa dall'USB CDC.
- **Attenzione al CDC**: su XIAO S3 `CDCOnBoot` è già Enabled di default e nel
  FQBN `CDCOnBoot=cdc` significa *Disabled*. Qui non va messo nulla:
  ```
  arduino-cli compile --fqbn "esp32:esp32:XIAO_ESP32S3:PSRAM=opi,PartitionScheme=default_8MB" --libraries libraries projects/MeteoHub_S3
  ```

### Fase 3 — SD, orario, web UI, OTA

Riuso quasi verbatim da `projects/EnvNode_C3/`: `sd_logger.*` (CSV con rotazione
giornaliera), `rtc_time.*`, `net_ota.*` (variante con `net_server()` condiviso),
`web_ui.*`. Più `ventilation.h` nuovo.

- Vale l'ordine obbligato di `EnvNode_C3`: `rtctime_begin(tz)` →
  `rtctime_seedFromBuild()` → (WiFi) → `rtctime_onWifiConnected()`, quest'ultima
  **a ogni riconnessione**, non solo la prima.
- Con 2–3 nodi ogni 5 minuti si fanno ~864 righe al giorno: qui diventa
  rilevante il backlog già annotato per la dashboard di `EnvNode_C3` (rollup
  giornaliero + decimazione lato server).
- Aggiungere il **watchdog di riconnessione WiFi** come in `EnvNode_C3` e
  `Timelapse_XIAO`: questa scheda sta accesa per settimane.

### Fase 4 — deep sleep e batteria sui nodi

**Stato al 2026-08-23 sera — il ciclo di sonno FUNZIONA su hardware, a
batteria** (`MeteoNode_C3` `v9`). Fatto:

- ~~MAC dell'hub + canale nella RTC memory, e DATA diretto al risveglio~~ —
  fatto, ed è servito `Link_Node_ResumeWithHub()` nella libreria condivisa. Il
  fallback su HELLO resta, per la prima volta e per quando l'hub cambia.
- Finestra di veglia di 5 minuti ad ogni accensione vera (WiFi + OTA): senza,
  un nodo che dorme non si può più aggiornare né spegnere da remoto.
- Uscita di sicurezza dopo cinque risvegli senza consegna, che riaccende tutto.
- Contatori dei risvegli in **NVS** e non in RTC memory, che il power-cycle
  cancella — cioè proprio l'operazione con cui si recupera il nodo.

**La cosa che il piano non aveva previsto, ed è costata la serata**: il `seq` di
`EspNowLink` vive in RAM, quindi ogni risveglio ripartiva da zero e l'hub —
che scarta i DATA con `seq` uguale all'ultimo visto — ne accettava **uno** e
buttava tutti gli altri. Diciannove risvegli, diciannove invii confermati dal
nodo, uno solo arrivato. Risolto con `Link_Node_SetSeq()`/`GetSeq()` e il seq
conservato in RTC memory. Le trappole complete stanno in `CLAUDE.md`, sezione
"Deep sleep".

**La prima notte a batteria, misurata (2026-08-24)** — `v9`, cadenza 60 s,
senza `gpio_hold_en()`. Letta dai CSV dell'hub (`/nodi/MeteoNode/`):

| | |
|---|---|
| finestra continua | 2026-08-23 21:11:51 → 2026-08-24 17:36:34 |
| durata | **20,41 h** |
| pacchetti attesi / scritti | 1212 / **1212** — zero buchi, zero salti di `seq`, zero riavvii |
| ciclo reale | **60,68 s** su 60 s di sonno → veglia completa **~0,68 s**, duty cycle 1,1 % |
| batteria (multimetro sui pad BAT, cella collegata) | **4,18 V → 4,12 V**, cioè −60 mV in 20,41 h |

I 60 mV sono l'unico dato di consumo che esiste, ed è **un solo segmento della
curva**, per giunta nel tratto alto dove un litio scende in fretta: non basta a
stimare l'autonomia, e non va spacciato per una misura di capacità. Serve una
serie di punti — o il partitore, che è il modo giusto.

**Ancora da fare su questa fase**:

- ~~**`gpio_hold_en(D3/GPIO5)` + `gpio_deep_sleep_hold_en()` NON sono ancora nel
  codice**~~ — **fatto il 2026-08-24 in `MeteoNode_C3` `v10`**, insieme al
  rilascio dell'hold in `sensorPower(true)` (senza, al risveglio il pin resta
  inchiodato basso e il sensore non si riaccende più). La cadenza di default è
  tornata a 300 s nello stesso firmware. Quanto valga davvero in corrente resta
  **da misurare**: nei dati non si vede nulla, né prima né dopo.
- **Il partitore della batteria non è cablato** (`BATTERY_ADC_ENABLED 0`, D1 /
  GPIO3 libero): niente cutoff di sottotensione e `battery_mv` resta 0. Finché
  è così, un nodo a batteria va guardato a vista.
- **L'autonomia non è ancora misurata davvero.** La stima di 6-12 mesi qui
  sotto vale con il GPIO tenuto basso e a intervallo di 5 minuti — cioè la
  configurazione che esiste solo da `v10`. Quello che si sa è la tabella qui
  sopra: 60 mV in 20,4 h nella configurazione *sbagliata*. Il confronto utile
  è ripetere la stessa misura, stessa durata e stessa batteria, con `v10` a
  300 s: due segmenti confrontabili valgono più di una stima.
  - **Aggiornamento del 2026-08-26**: i segmenti a `v10` sono ora due
    (24,93 h e 23,43 h, −20 mV ciascuno), ma **nessuno dei due è pulito** —
    contengono uno e due interventi della rete di sicurezza, e una finestra di
    veglia da 5 minuti costa da sola più di un giorno di funzionamento
    regolare. Finché il canale non è risolto (Fase 9), una misura di scarica
    misura anche i riavvii. Numeri e conti nell'aggiornamento in testa al file.
  - **Aggiornamento del 2026-08-28**: la riserva qui sopra **cade**. Con la
    Fase 9 caricata, 23,7 ore di funzionamento non hanno avuto nemmeno un
    intervento della rete di sicurezza (285 campioni su 285, zero riavvii),
    e nel frattempo l’AP è passato dal canale 1 al 13 senza che il nodo
    perdesse un pacchetto. **Da qui in poi un segmento di scarica misura
    la scarica e basta**: il prossimo è finalmente confrontabile con i due
    precedenti, che erano sporchi.
- Spostare `forecast.h` sull'hub: la RAM del nodo si azzera ad ogni risveglio,
  quindi lo storico a 3 ore per il trend non può stare su di lui.

Sveglia ogni ~5 min, legge, manda, si riaddormenta. Con ~44 µA dormendo e ~0,5 s
di radio a risveglio l'ordine di grandezza è **6–12 mesi** su una 18650 reale.

**Modifiche necessarie a `libraries/EspNowLink`** (retrocompatibili: la libreria
è condivisa col nodo camera e con le demo):

- il **nodo** deve memorizzare MAC dell'hub + canale nella **RTC memory**, che
  sopravvive al deep sleep, e mandare DATA diretto al risveglio, ricadendo su
  HELLO solo dopo N fallimenti. Oggi ripartirebbe da HELLO in broadcast ad ogni
  risveglio, con l'hub costretto a stare sempre in pairing mode;
- ~~l'**hub** deve persistere il registro peer in **NVS**~~ — **fatto il
  2026-08-23** su `EnvNode_C3` `v7` (vedi la sezione dell'hub provvisorio).
  Restano da riportare su `MeteoHub_S3` quando esisterà: `remote_nodes.*` è già
  scritto per essere copiato, e le due funzioni che gli servono
  (`Link_Hub_AddPeer()` / `Link_Hub_ForgetPeer()`) stanno nella libreria
  condivisa, non nello sketch.

**Canale ESP-NOW**: l'hub sta sul WiFi del router, quindi il canale glielo impone
l'AP e tutti devono usare quello (`Link_InitEx` con il canale dell'AP, non
`Link_Init`). ~~**Fissare il canale 2,4 GHz nel router**~~ — **valutato e
scartato il 2026-08-25**, dopo che il caso si è presentato davvero: toglierebbe
all'AP la scelta automatica per risolvere il problema di un solo dispositivo.
La strada scelta è farlo cercare al nodo, vedi **Fase 9**. Resta vero il
perché: altrimenti un giorno
cambia da solo e i nodi diventano muti.

**Alimentare il sensore da un GPIO** — **deciso e saldato il 2026-08-22: VCC su
D3/GPIO5**, non al 3V3 fisso. L'LDO della basetta piu' l'eventuale LED piu' il
riposo dei sensori stanno sulle decine di µA, cioe' lo stesso ordine dei ~43 µA
di deep sleep della XIAO: spegnere il modulo fra una lettura e l'altra puo'
quasi dimezzare il consumo a riposo. AHT20 + BMP280 assorbono qualche centinaio
di µA con picchi sotto i 2 mA, quindi un GPIO basta e non serve un MOSFET.
I tre vincoli, e come sono stati risolti:

- **il pin dev'essere RTC-capable** (sul C3 sono GPIO0-5), altrimenti
  `gpio_hold_en()` + `gpio_deep_sleep_hold_en()` non lo possono tenere basso
  durante il sonno e i GPIO tornano flottanti. Scelto **D3/GPIO5** — non
  D1/GPIO3, riservato al partitore della batteria;
- **prima di dormire, SDA e SCL vanno messi a ingresso senza pull-up interno**:
  i pull-up dell'I2C stanno sulla basetta e si spengono con lei, quindi un pin
  dell'ESP32 che resta alto spinge corrente nei piedini di un chip non
  alimentato e, attraverso i diodi di protezione, ne alimenta parzialmente il
  VDD. Il sensore resta "mezzo acceso", consuma e non si resetta pulito. Da
  fuori sembra solo che il deep sleep consumi piu' del previsto. Il bring-up
  di Fase 1 lo fa gia' cosi' in `sensorPower(false)`;
- **il sensore va reinizializzato ad ogni risveglio**, non solo al primo boot:
  accensione, ~100 ms di attesa (l'AHT20 lo chiede da datasheet), `Wire.begin()`,
  lettura. Se non e' scritto cosi' fin dall'inizio, il giorno che si aggiunge il
  deep sleep sembrera' che il sensore si sia rotto. Nel bring-up e' gia' la
  coppia `sensorPower(true)` + `sensorsBegin()`, esercitata dal comando `r`:
  quando arrivera' il deep sleep basta agganciarla al risveglio.

Il partitore della batteria invece conviene lasciarlo fisso: 2x1 MΩ sono ~1,7 µA,
non valgono la complicazione di commutarli.

**OTA "pull": il nodo che si aggiorna da solo.** Va fatto *insieme* al deep
sleep, non dopo, perché è il deep sleep a renderlo necessario: un nodo che
dorme è irraggiungibile per il 99% del tempo, quindi non gli si può più
**spingere** un firmware come si fa oggi con `/update`. Deve essere lui a
chiedere, al risveglio. Le due cose condividono anche la logica del risveglio,
quindi conviene scriverle insieme.

Meccanica, tutta già nel core ESP32 (classe `HTTPUpdate`): il nodo scarica un
manifest di poche centinaia di byte con versione e URL del `.bin`, lo confronta
con la propria, e se serve scarica e riavvia. `HTTPUpdate` sa anche mandare la
versione corrente in un header e ricevere un **304 Not Modified**, che rende il
controllo di routine quasi gratuito.

- **Dove sta il firmware: sull'hub.** `MeteoHub_S3` è sempre alimentato, ha la
  microSD e già serve una web UI: è il punto di distribuzione naturale. Si
  carica il `.bin` una volta lì e i nodi se lo prendono quando si svegliano.
  Niente NAS, niente servizi esterni. GitHub Releases vorrebbe HTTPS, quindi
  certificati e più flash: su una LAN fidata non ripaga.
- **Frequenza**: una volta al giorno, a un'ora fissa. Non a ogni risveglio — la
  radio accesa è la voce di consumo dominante, e un controllo inutile costa più
  dell'aggiornamento.
- **Mai aggiornare sotto soglia di batteria.** Un brownout a metà scrittura
  trasforma un nodo in giardino in un oggetto da recuperare col cacciavite.
  **Finché il partitore su D1/GPIO3 non è cablato il nodo non sa quanta
  batteria ha**, quindi non può prendere questa decisione: è un motivo in più
  per saldarlo prima di mettere i nodi a dormire.
- **Rollback.** Il caso da cui proteggersi non è il download fallito — quello è
  già gestito, il firmware nuovo semplicemente non viene attivato. È il caso
  cattivo: firmware che si installa, parte, e **non si connette al WiFi**. Vivo
  ma irraggiungibile, e nessun OTA lo salva più. Contromisura: contatore al
  boot, se dopo N tentativi la rete non c'è si torna alla partizione
  precedente.
- **Serve uno schema di versione confrontabile.** Oggi `FW_VERSION` è la
  stringa `"v2"`: va bene per un umano che legge la pagina, ma un confronto
  automatico direbbe che `"v10"` è minore di `"v9"`. Serve un intero monotono o
  una data tipo `2026082201`.

**Sicurezza delle celle**:

- **verificare la polarità del JST col tester** prima di collegarlo ai pad B+/B−
  del XIAO: le celle prewired arrivano cablate in entrambi i versi e
  l'inversione fa fuori la scheda;
- usare celle **protette** o un modulo di protezione in linea (DW01+8205A): il
  caricabatterie a bordo del XIAO protegge dalla sovraccarica, non dalla scarica
  profonda;
- **cutoff firmware**: sotto ~3,3 V, deep sleep permanente;
- non caricare una cella sotto 0 °C. Il nodo esterno non viene caricato in loco:
  con il JST staccabile si porta dentro la cella e si carica a parte.

**Nodo esterno**: in ombra, in un contenitore ventilato (una schermatura tipo
Stevenson, o almeno sotto una gronda esposta a nord). Al sole la lettura non
significa niente. Attenzione alla condensa; il freddo riduce la capacità della
cella.

### Fase 5 — pagine immagine

Le scelte di interfaccia (modello delle pagine, impostazioni, messaggi,
anteprima) stanno nella sezione **Web UI dell'hub** piu' sotto, che e' una bozza
aperta: leggerla prima di implementare.

- endpoint di upload che accetta esattamente 15.000 byte e scrive
  `/images/<nome>.bin`, con la stessa regola difensiva di `sd_name_is_safe()`;
- galleria web che rilegge i `.bin` e li ridisegna su canvas (il codice
  `unpack()`/`paint()` è già in `dither.html`);
- integrare `dither.html` nella web UI dell'hub, sostituendo il download del
  file con un POST diretto alla scheda;
- pagina "immagine" sul pannello ed eventuale slideshow. **Non ogni pochi
  secondi**: il refresh completo lampeggia e consuma. Ordine dei minuti.

### Fase 6 — pagine extra

Qui si realizza il modello delle pagine descritto in **Web UI dell'hub**: elenco
di pagine con tipo/layout/attiva/durata, e i tre comandi dell'interfaccia
(rotazione, durata, fissa una pagina) che ne discendono senza meccanismi propri.

Astrazione "pagina" (elenco + callback di disegno), cambio con il tasto BOOT
oppure da web. Il cambio pagina è sempre un refresh completo.

### Fase 7 — configurare i nodi dall'hub (idea del 2026-08-24, rivista il 2026-10-11)

> **Rivista il 2026-10-11, prima di scrivere una riga di codice**: il testo
> che segue è il progetto di agosto, lasciato com'è perché i conti
> sull'energia e le trappole valgono ancora. **Il meccanismo però è cambiato**
> — il nodo non ascolta più una finestra fissa sperando che arrivi qualcosa,
> ma *chiede* e l'hub risponde sempre — e l'elenco di cosa si configura è
> deciso. Tutto nella sezione *«Revisione del 2026-10-11»* in fondo alla
> fase. Dove i due testi non coincidono, vale la revisione.

**L'idea**: l'utente apre la UI dell'hub, imposta la cadenza di un nodo (o delle
fasce orarie con cadenze diverse), e il nodo la riceve **al suo prossimo
risveglio**, senza toccarlo. Oggi per cambiare quel numero bisogna staccare la
batteria, aspettare la finestra di veglia e usare la pagina del nodo — cioè
l'unica cosa che il deep sleep rende difficile è proprio configurarlo.

**Rimandata di proposito a dopo `MeteoHub_S3`**: la UI dove vivono queste
impostazioni è quella dell'hub vero, e costruirla ora su `EnvNode_C3` — che fa
da hub *provvisorio* — vorrebbe dire scriverla due volte.

**L'ACK di ESP-NOW NON può portare i settings.** È di livello MAC: lo genera il
driver, e ciò che arriva all'applicazione (`onSent()`) è solo consegnato/non
consegnato. Serve un COMMAND separato, con il nodo che resta in ascolto una
finestra dopo aver mandato il DATA. Per l'utente è identico; per il nodo no,
perché quella finestra è radio in RX.

**Il protocollo non va toccato**, ed è la ragione per cui la cosa è fattibile a
poco prezzo: in un COMMAND i tre `value[]` sono liberi (servono a
temperatura/umidità/pressione solo nei DATA), quindi `value[0]` = secondi di
sonno e ne restano due. Importante che basti: `link_peer.cpp:28` valida con
`len != sizeof(link_message_t)`, quindi allargare la struct farebbe scartare i
pacchetti da ogni firmware non aggiornato — il nodo camera compreso.

**Cosa manca davvero** (poco):

1. `hub_link.cpp:19` sul nodo scarta tutto ciò che non è WELCOME: va accettato
   anche COMMAND (copiare e basta — quel callback gira sul task del driver WiFi).
2. `cicloRisveglio()` va a `vaiADormire()` subito dopo l'invio
   (`MeteoNode_C3.ino:1264`): la finestra di ascolto va in mezzo.
3. Lato hub, una coda "comando pendente per questo MAC" svuotata da
   `remote_loop()` — **mai** dal callback di ricezione (stessa regola del
   WELCOME, vedi `CLAUDE.md`).

`Link_Hub_SendCommand()` (`link_hub.cpp:288`) esiste già e funziona.

**Il costo è energetico, e decide il disegno.** Ordini di grandezza per ciclo,
con la veglia **misurata** (0,68 s il 2026-08-24) e le correnti **stimate, mai
misurate** (~70 mA in veglia/RX, ~44 µA dormendo), cadenza 300 s:

| | carica per ciclo | sul totale |
|---|---|---|
| veglia attuale (0,68 s) | ~47,6 mAs | 78 % |
| sonno (300 s) | ~13,2 mAs | 22 % |
| **finestra RX di 300 ms, ogni ciclo** | **+21 mAs** | **+34 %** → autonomia −26 % |
| finestra RX 1 ciclo su 12 (~1 h) | +1,75 mAs | +2,9 % |
| finestra RX 1 ciclo su 288 (~1 giorno) | +0,07 mAs | +0,12 % |

Da leggere così: **ascoltare ad ogni ciclo è insostenibile**, ma già una volta
all'ora recupera il 97 % del risparmio possibile. Passare da un'ora a un giorno
recupera l'ultimo 3 % **pagandolo 24 volte in attesa**. Quindi la scelta
ragionevole è **raro e lungo** — una finestra generosa, presa di rado — con
default intorno all'ora, non al giorno. L'urgenza ha già la sua strada: il
power-cycle, che apre 5 minuti di veglia con WiFi e OTA.

**Nessuno dei due lati deve sincronizzarsi**, ed è la parte elegante: l'hub
tiene il comando in coda e lo rispedisce ad ogni DATA finché non risulta
applicato; quasi tutti quei tentativi cadono nel vuoto perché il nodo dorme già,
ma **il costo di provare sta tutto dalla parte alimentata a muro**. Attenzione a
usare l'invio semplice e non `sendReliable()` per questi tentativi: 3 ritentativi
x 300 ms sono fino a 900 ms bloccanti nel `loop()` di un hub che ha il
WebServer sincrono.

**Le fasce orarie stanno TUTTE sull'hub**, e il nodo non deve sapere che ora è:
l'hub, che ha NTP, calcola "quanto devi dormire adesso" e manda un numero.
Niente fuso, niente ora legale, nessuna tabella da portare attraverso il sonno
in RTC memory — tutte cose fragili su un nodo il cui orologio è una stima che il
power-cycle azzera. Conseguenza pratica: **la Fase 7 si può fare in due passi**,
e il secondo non tocca il firmware del nodo. Prima il comando one-shot "cambia
cadenza"; poi le fasce, che sono solo logica sull'hub.

**Le trappole da mettere in conto**:

- **Chi comanda?** Oggi la cadenza si imposta anche dalla pagina del nodo. Con
  due padroni si va fuori sincrono di sicuro: o l'hub è la fonte di verità e la
  pagina del nodo diventa di sola lettura, o il nodo ha un flag "segui l'hub"
  visibile da entrambe le parti.
- **NVS**: il valore ricevuto si scrive **solo se cambia**, o si scrive la flash
  ad ogni ciclo. Il valore attivo sta in RTC memory, che è dove il risveglio lo
  legge.
- **Una cadenza lunga è un semi-brick**: se l'hub dice 3600 s, per correggere si
  aspetta un'ora. Il clamp c'è già (`INTERVALLO_MIN_S`/`MAX_S`, 2..3600) e la
  via di rientro pure, ma la UI deve dire chiaramente che si sta scegliendo
  anche quanto ci vorrà a cambiare idea. Vale doppio per il "1 ciclo su N": se
  N arriva a sua volta per comando, sbagliarlo si paga N cicli.
- **Hub assente o sostituito**: il nodo conserva l'ultimo valore e continua. Non
  deve esistere uno stato "aspetto istruzioni".
- **Conferma**: l'hub misura già la cadenza reale dei nodi (media mobile,
  `remote_nodes.cpp:218`), quindi vede da sé quando un nodo cambia passo — ma ci
  mette ~4 cicli. Finché non c'è un ack esplicito, la UI deve mostrare "in
  attesa di conferma" e non fingere che il comando sia immediato.

**Nota sui termini**: sul nodo **non esiste un tempo di veglia da configurare**.
La veglia dura quanto serve (0,68 s misurati) e finisce da sola; l'unico
parametro è il periodo. L'unica veglia configurabile è quella dei 5 minuti con
WiFi/OTA dopo un'accensione vera (`VEGLIA_MS`), che è la via di recupero e
conviene lasciare com'è.

#### Revisione del 2026-10-11 — il nodo chiede, l'hub risponde sempre

Rivista sul codice di oggi (nodo `v19`, hub `v80`, `EspNowLink` come sta). **Non
è ancora implementata**: si parte quando lo decide l'utente.

**Perché il progetto di agosto non va bene così com'è.** Prevedeva che l'hub
rispedisse il comando dopo ogni DATA, e che il nodo restasse in ascolto una
finestra fissa ogni N risvegli. Tre difetti:

- la finestra va dimensionata **a priori** (300 ms nel conto di sopra) e si
  paga intera anche quando non c'è niente da ricevere, cioè quasi sempre;
- l'hub **spara alla cieca**: quasi tutti quei tentativi cadono su un nodo che
  dorme già, e ognuno è tempo di `loop()` dell'hub;
- la conferma è **indiretta** — l'hub se ne accorge dalla cadenza osservata,
  dopo ~4 cicli.

**Il meccanismo nuovo.** Nei risvegli in cui tocca (uno ogni N), il nodo, dopo
il DATA consegnato, manda una **richiesta**: *«ho la radio accesa, hai qualcosa
per me?»*. L'hub **risponde sempre** — con la configurazione, o con
*«niente»* — e il nodo va a dormire **appena riceve la risposta**. La finestra
dura quanto l'hub ci mette a rispondere, non un timeout: il timeout resta solo
per l'hub occupato. Nessun tentativo a vuoto dall'hub, e la conferma è
esplicita: la richiesta successiva porta la revisione applicata.

| | carica per ciclo (70 mA in RX, **stima**) |
|---|---|
| finestra fissa di 300 ms (progetto di agosto) | +21 mAs (+34 %) |
| richiesta + risposta in ~30 ms | ~+2 mAs (~+3,4 %) |
| richiesta ogni 3 cicli | ~+1 % |

**Il «~30 ms» non è misurato**, ed è il numero da cui dipende tutto: è la
latenza di `remote_loop()` sull'hub, il cui `loop()` sta fermo a volte per
secondi (refresh e-ink, download, DNS). Per questo il **primo passo è la
misura**: il nodo riporta nella richiesta la latenza della risposta precedente,
così la si legge nei dati senza amperometro — come il periodo misurato, che fa
già da amperometro gratuito per la veglia.

**Nel protocollo, senza toccare la struct** (`link_parse_message()` scarta
ogni lunghezza diversa da `sizeof(link_message_t)`: allargarla isolerebbe ogni
firmware non aggiornato, nodo camera compreso):

- **richiesta nodo → hub**: tipo nuovo in coda all'enum,
  `LINK_MSG_CONFIG_REQ = 4`. Un hub vecchio lo riceve, non è né DATA né HELLO,
  e lo ignora: il nodo va in timeout e prosegue. Campi:
  - `seq` = revisione di configurazione **applicata**;
  - `value[0]` = intervallo di sonno in vigore, `value[1]` = N in vigore,
    `value[2]` = latenza dell'ultima risposta in ms;
  - `name` e `node_type` **veri**, riempiti dalla libreria come nei DATA:
    `LinkPeer::onReceive()` aggiorna nome e tipo del peer **ad ogni
    messaggio** (`link_peer.cpp:115`), quindi un nome vuoto qui rinominerebbe
    il nodo sull'hub;
  - `battery_mv` = batteria, come nei DATA.
- **risposta hub → nodo**: `LINK_MSG_COMMAND`, che esiste già. Tutta la
  configurazione in un colpo:

  | campo | contenuto |
  |---|---|
  | `seq` | revisione (monotona) |
  | `value[0]` | durata del sonno, secondi (interi esatti in un float fino a 2²⁴) |
  | `value[1]` | N, ogni quanti risvegli il nodo chiede |
  | `value[2]` | soglia di batteria, mV, sotto cui un nodo sveglio torna a dormire da solo |
  | `name` | nome |
  | `battery_mv` | **16 bit di flag**: in un COMMAND il campo è libero |

  Con revisione uguale a quella applicata, la risposta vale *«niente»*.

**Un nodo che manda richieste dichiara da sé di saperle gestire.** L'hub
mostra il pannello di configurazione solo per i nodi che ne hanno mandata
almeno una; per il nodo camera o per un firmware vecchio scrive *«firmware
senza configurazione remota»*, invece di accodare comandi che nessuno leggerà.

**Cosa si configura** (deciso il 2026-10-11):

| | tipo | note |
|---|---|---|
| durata del sonno | stato | clamp sul nodo, sempre (`INTERVALLO_MIN_S`/`MAX_S`) |
| ogni quanti risvegli chiedere (N) | stato | tetto stretto: sbagliarlo si paga N cicli prima di poterlo correggere |
| **sveglio / in deep sleep** | stato | è `s_sleepOn`, che **esiste già** in NVS (la modalità del nodo a muro). *Svegliati* = `sleep=false`, *torna a dormire* = `sleep=true` |
| nome | stato | sposta anche gli storici su SD, vedi sotto |
| riavvia | azione | via d'uscita da uno stato strano senza andarci di persona |
| azzera contatori diagnostici | azione | risvegli, consegne, scansioni del canale: dopo un esperimento, senza power-cycle |
| dissociati | azione | chiude la voce 36 del backlog: oggi *Dimentica* lascia il nodo convinto di essere associato |

Gli **stati** viaggiano sempre tutti insieme, quindi rimandarli non fa danni. Le
**azioni** valgono una volta per revisione: un comando ripetuto non riavvia il
nodo due volte.

**Sveglio senza il limite dei 5 minuti — con una rete di sicurezza.** Da
sveglio il nodo chiede a ogni DATA a costo zero (la radio è accesa comunque),
quindi *torna a dormire* arriva entro un intervallo. Ma sveglio col WiFi sono
~70 mA: la cella da 1500 mAh dura **~21 ore**, e dimenticarselo acceso un
pomeriggio costa una fetta grossa di carica. Quindi **nessun limite di tempo,
ma uno di carica**: sotto la soglia di `value[2]` il nodo torna a dormire da
solo (solo dove c'è il partitore, `BATTERY_ADC_ENABLED`), e la pagina dell'hub
mostra *«sveglio da 3 h 20 min, ~230 mAh consumati»*.

**L'altitudine è stata tolta dall'elenco, e il motivo è nel codice.** Il nodo
manda la pressione **alla stazione** (`hub_link.cpp:168`); la riduzione al
livello del mare la fa l'hub con **una sola altitudine per tutti**
(`remote_nodes.cpp:189`). Quella del nodo serve solo alla sua pagina, cioè al
trend a 3 ore che a sonno acceso resta vuoto comunque (voce 37 del backlog).
Quella che manca davvero è **un'altitudine per nodo sull'hub** — il commento in
`remote_nodes.cpp:308` la prevede già — ed è un'impostazione dell'hub, non un
comando: funziona anche coi nodi che non verranno mai aggiornati.

**Rinomina con lo spostamento degli storici** (era la voce 13, ferma per due
casi che con il rinomina *partito dall'hub* diventano gestibili):

- **quando**: l'hub sa quale nome ha chiesto e a quale MAC, quindi sposta la
  cartella **all'arrivo del primo DATA di quel MAC col nome nuovo, prima di
  loggarlo**. Nessuna riga finisce nella cartella sbagliata, neanche per un
  giro (l'ordine nel risveglio è DATA → richiesta → COMMAND: il nome nuovo si
  vede solo dal risveglio dopo);
- **destinazione già esistente** (nome riciclato): si fondono i file giorno per
  giorno, senza sovrascrivere;
- **SD assente** in quel momento: lo spostamento resta in coda in NVS e si fa
  al prossimo montaggio;
- **le pagine del pannello legate al nome** (voce 35) si aggiornano nello
  stesso istante, o il pannello scrive «NODO NON IN ELENCO».

**Aggiunta del 2026-12-12: le credenziali del WiFi** (decisa con l'utente). Nasce
dal secondo impianto da regalare (hub senza pannello, `variante.h`): l'hub sta
in una casa lontana, il WiFi lo si configura sull'hub dal portale, e i nodi
devono poterlo ricevere da lui, perché senza credenziali un nodo **non si può
più aggiornare da remoto**. I dati arrivano lo stesso (ESP-NOW vuole solo il
canale), l'OTA no.

- **Non entrano in un COMMAND.** La struct è di 37 byte e in un COMMAND i campi
  liberi sono `name` (16) e `value[]` (12): SSID fino a 32 byte e password fino
  a 63 non ci stanno, e spezzarle in cinque COMMAND vorrebbe dire riassemblare
  frammenti su un nodo che può addormentarsi a metà. **Serve un messaggio suo**
  (`LINK_MSG_WIFI`, struct propria sotto i 250 byte di ESP-NOW): il parser della
  libreria accetta quella lunghezza **solo per quel tipo**, e un firmware vecchio
  la scarta per lunghezza — che è esattamente il comportamento giusto, perché
  non saprebbe cosa farne. Il controllo `len != sizeof(link_message_t)` resta
  com'è per tutti gli altri tipi.
- **Non viaggiano in chiaro.** Oggi ESP-NOW non è cifrato, e una password del
  WiFi trasmessa così la legge chiunque ascolti sul canale. Cifrare i peer
  (PMK/LMK del driver) cambierebbe **tutto** il traffico di quel peer e
  sposterebbe il problema sulla distribuzione della chiave, che al pairing
  passerebbe in chiaro. Più semplice e sufficiente: **solo quel messaggio**
  cifrato a livello applicazione (AES-GCM di mbedtls, già nel core) con una
  **chiave condivisa in `secrets.h`** di hub e nodi — si compilano tutti qui —
  e un nonce casuale per messaggio. Il tag GCM fa anche da controllo
  d'integrità: credenziali storpiate non vanno mai in NVS.
- **Stato, non azione**, ma con una **revisione sua**: si mandano solo quando
  la revisione delle credenziali sul nodo è indietro (la richiesta la porta),
  non a ogni risposta.
- **Il nodo le prova prima di adottarle?** No, e va detto: il nodo a batteria
  non accende mai il WiFi nel ciclo normale, quindi provarle costerebbe una
  connessione (~secondi a 70 mA) a ogni cambio. Le salva in NVS e le usa alla
  prossima veglia con WiFi. **Le vecchie non si buttano**: se con le nuove la
  connessione fallisce, la veglia riprova con le precedenti — un errore di
  battitura nel portale non deve chiudere fuori il nodo per sempre.
- **E' il pezzo che rende l'OTA remoto completo**, insieme a *sveglio / in deep
  sleep* già in elenco: dall'hub si sveglia il nodo, il nodo accende il WiFi
  con le credenziali ricevute, si aggiorna, e si rimette a dormire.
- **Fuori da questo progetto, ma necessario**: da casa dell'utente la LAN del
  padre **non si raggiunge**. La web UI dell'hub resta in LAN (HTTP con basic
  auth: mai aprirla con un port forward). Serve una VPN verso quella rete —
  un dispositivo sempre acceso con Tailscale come subnet router, o la VPN del
  router se ce l'ha.

**Passo 1 FATTO il 2026-12-12** (`EspNowLink` + hub `v92` + nodo `v23`):
`CONFIG_REQ` nella libreria, l'hub risponde «niente» e misura, il nodo a muro
chiede dopo ogni DATA e riporta la latenza. Primo dato: **4 ms** di andata e
ritorno visti dal nodo, **1 ms** d'attesa sull'hub. Resta da raccogliere la
coda (refresh e-ink, HTTPS) prima di scegliere N per il nodo a batteria.
**Superato dalla `v93`**: le risposte le dà un task della libreria
(`Link_Hub_StartAutoReply`) e non il `loop()`, quindi la coda non c'è più —
provato bloccando il `loop()` 20 s: risposta in 3 ms. Il timeout del nodo a
batteria può stare sui ~100 ms.

**Passi 3 e 4 FATTI il 2026-12-12** (hub `v94` + nodo `v24`, caricati alle
18:57 sull'hub e sul nodo a muro): la configurazione vera.
- **Il contratto dei campi** sta in `EspNowLink.h` («IL CONTRATTO DELLA
  CONFIGURAZIONE»), perché hub e nodi lo leggano uguale. Richiesta: `seq` =
  revisione applicata, `value[0]` intervallo, `value[1]` N, `value[2]` latenza
  precedente, `battery_mv` = flag di stato (`LINK_CFG_SONNO`). Risposta: stessi
  campi, `value[2]` = soglia di batteria, e in `battery_mv` anche le azioni
  (`LINK_CFG_AZ_RIAVVIA`).
- **Hub** (`nodi_config.*`): per nodo revisione, intervallo, N, soglia, sonno,
  azioni; in NVS (namespace `nodicfg`, una chiave per MAC) solo se cambia. La
  risposta pronta la manda il task della libreria (`Link_Hub_SetConfigReply`).
  Regola 6 applicata così: se la richiesta porta una revisione **≥** di quella
  dell'hub, l'hub adotta i valori del nodo (e le azioni, se c'erano, risultano
  eseguite); se è più bassa c'è qualcosa in attesa e vince l'hub. API:
  `GET/POST /api/nodi/config?nodo=NOME`, 409 se il nodo non ha mai chiesto.
- **Nodo**: sveglio chiede dopo ogni DATA (timeout 500 ms); in sonno ogni N
  risvegli (tetto 24), con backoff ×2 fino a ×8 se l'hub non risponde. **Dalla
  `v25` N = 1 di default e timeout 30 ms** (erano 12 e 100 ms). Rifatto il
  conto coi numeri veri (veglia 0,68 s a ~70 mA stimati ≈ 48 mAs, sonno
  300 s a 0,12 mA ≈ 36 mAs, totale ~84 mAs per ciclo): una richiesta da
  ~5 ms costa ~0,35 mAs, **+0,4 %** a ogni ciclo contro +0,03 % una volta
  l'ora. La differenza vera è il ritardo di un cambio, 5 minuti contro
  un'ora. Caso peggiore, hub spento: 30 ms = ~+2,5 % sul ciclo, diradato dal
  backoff a uno ogni 8 (~+0,3 %). Applica solo una revisione **più
  alta**, riporta ogni numero nei suoi limiti, scrive la revisione in NVS per
  ultima e prima di un eventuale riavvio. Se l'hub gli spegne il sonno riparte
  con WiFi e OTA; da sveglio, sotto la soglia di batteria, torna a dormire.
- **Interfaccia**: finestra «Impostazioni» per nodo in `www/casa.html` (la
  home dell'hub senza pannello). Le scelte di N si leggono in tempo («una
  volta l'ora»), e oltre 30 minuti di ritardo possibile chiede conferma.
- **Provato sul nodo a muro**: alla prima richiesta l'hub ha adottato 300 s,
  rev 0; impostati 120 s (rev 1) applicati al DATA successivo e confermati a
  quello dopo, poi rimessi 300 s (rev 2), confermati alle 19:12. Risposte in
  3-8 ms, nessun timeout. Da sveglio la conferma arriva quindi fino a **due**
  intervalli dopo il salvataggio: il nodo applica a un invio e lo dichiara al
  successivo (la UI oggi promette uno solo: da ritoccare).
- **Non ancora provati**: la richiesta ogni N risvegli in sonno, il riavvio
  chiesto dall'hub e la soglia di batteria — servono il nodo a batteria in
  `v24`. Nome e azzera/dissociati restano al passo 5 e oltre.
- **In sonno PROVATO la sera stessa** (nodo a batteria `v25`, OTA alle 19:41):
  richiesta alle 19:51:32 in pieno deep sleep, risposta senza timeout. Ma la
  latenza dal nodo arrivava sempre «0 = mai»: il valore della richiesta
  precedente stava in RAM e il risveglio lo azzerava. Dalla `v26` è in RTC
  memory, insieme ai contatori delle richieste.
  **Verificato alle 20:21:43** (nodo a batteria `v26`, primo risveglio dopo
  la veglia): l'hub legge **3 ms** di latenza vista dal nodo in sonno, 0-1 ms
  d'attesa propria, nessun timeout su 7 richieste.

**Azzera contatori e dissociati FATTI il 2026-12-12** (hub `v95`, nodo
`v26`). Due azioni nuove nel byte alto dei flag (`LINK_CFG_AZ_AZZERA`,
`LINK_CFG_AZ_DISSOCIATI`).
- **Azzera**: risvegli, consegne, scansioni, letture, statistiche delle
  richieste e ripartenze ESP-NOW. Non si esegue dentro `configApplica()` ma a
  fine giro: lì si è a metà ciclo, e azzerare le consegne prima che
  `cicloRisveglio()` chieda «ho consegnato?» farebbe partire una scansione
  dei canali. Non tocca associazione, canale, sequenza, `s_rtcFailRun`,
  `boot_count`; `hello_ok/ko` li tiene `EspNowLink` e restano. **Provato sul
  nodo a muro**: applicata alle 20:00, confermata alle 20:05.
- **Dissociati** chiude la voce 36. Il «Dimentica» dell'hub, per un nodo che
  sa dissociarsi, **accoda l'ordine** (202 con `entro_s`) invece di togliere
  subito il nodo. Il nodo lo applica, **conferma** con una richiesta che porta
  già la revisione nuova (fino a tre volte, finché l'hub risponde), dimentica
  l'hub e si riavvia; l'hub lo toglie dal registro quando vede la conferma —
  dal `loop()` (`nodicfg_loop`), non da dentro `remote_loop()`, che tiene un
  puntatore alla tabella che `remote_forget()` compatta. L'ordine conta: se
  l'hub dimenticasse per primo, il nodo continuerebbe a trasmettere nel vuoto
  con l'ACK radio che gli dice che va tutto bene; se restasse nel registro, al
  suo HELLO la libreria risponderebbe WELCOME anche a finestra chiusa.
- **La capacità va dichiarata**: un nodo che non conosce un'azione la ignora
  e conferma la revisione. Per *dissociati* sarebbe il guaio di prima, quindi
  la richiesta porta `LINK_CFG_SA_DISSOCIARSI` (byte basso) e l'hub non manda
  l'ordine a chi non lo dichiara — `subito=1` toglie senza aspettare, per un
  nodo che non chiederà più.
- **Dissociati PROVATO la sera stessa sul nodo a muro**: Dimentica alle
  20:45:51 (202, rev 4); alla richiesta delle 20:50 il nodo ha confermato,
  l'hub l'ha tolto dal registro (20:50:29) e ha cancellato la sua
  configurazione, il nodo è ripartito senza hub (20:50:33) e l'hub lo
  sentiva bussare (9 HELLO validi, «cerca un hub») senza riprenderlo a
  finestra chiusa. Finestra aperta da `/api/pairing`: riassociato alle
  20:51:03, e alla prima richiesta l'hub ha adottato la rev 4 del nodo. Nessun
  dato perso. Si perdono, ed è atteso, lo storico in RAM del nodo sull'hub (il
  trend a 3 ore riparte) e la posizione nell'elenco (rientra in fondo).
- **`casa.html`**: lo stato «in attesa» ora dice i due tempi — il nodo riceve
  entro un contatto, qui risulta applicata quando lo conferma, al contatto
  dopo (fino al doppio).

**Le credenziali del WiFi FATTE il 2026-12-12** (hub `v96`, nodo `v27`,
`EspNowLink` con `link_wifi.cpp`). Tre scostamenti dall'«Aggiunta» qui sopra,
decisi con l'utente prima di scrivere:
- **La chiave sta in NVS, seminata da `ESPNOW_KEY` di `secrets.h`** e non solo
  nel firmware: l'hub si aggiorna da solo con binari pubblicati senza
  `secrets.h`, e una chiave solo compilata sparirebbe al primo aggiornamento.
  Come le credenziali dell'hub dalla `v84`, ma con una differenza: una chiave
  vuota non è una scelta, quindi si semina anche sopra un valore vuoto; tutti
  zeri (il segnaposto degli `example`) è rifiutata.
- **Un'impronta e non una revisione**: 4 byte di HMAC-SHA256(chiave, ssid 0x00
  password). Un contatore partirebbe da 0 su entrambi i lati anche con
  credenziali diverse; l'impronta funziona da subito con quelle seminate, e
  senza chiave non permette di provare password.
- **L'impronta viaggia nel `name` della richiesta**, inutile lì (l'hub
  riconosce il nodo dal MAC), insieme al numero di versione del firmware
  (`name[4]`, per la voce 48). Il bit `LINK_CFG_SA_WIFI` dice all'hub di
  leggerlo; per lo stesso motivo una `CONFIG_REQ` non aggiorna più il nome del
  peer sull'hub, e `Link_Node_RequestConfig()` non sovrascrive `name` quando
  il bit c'è.
Il resto come progettato: messaggio proprio (`LINK_MSG_WIFI`, 129 byte,
AES-128-GCM, nonce casuale, AAD = intestazione), scartato per lunghezza dai
firmware vecchi; il task dell'auto-risposta lo manda **prima** del COMMAND,
così quando il nodo ha la risposta le credenziali sono già arrivate; l'hub
distribuisce **solo quelle con cui è collegato**, mai quelle in prova dal
portale. Sul nodo stanno in NVS (namespace `rete`) con la copia precedente:
la connessione prova le correnti e poi le precedenti, il watchdog WiFi le
alterna a ogni re-init, e le correnti diventano «precedenti» solo se hanno
funzionato almeno una volta — due invii di fila non buttano via le ultime
buone.
- **Provato sul nodo a muro**: alla prima richiesta della `v27` già
  `allineate` (stessa impronta, niente inviato). Poi `prova-wifi` (credenziali
  correnti rese sbagliate in NVS, nodo ancora collegato) alle 21:11:56: alla
  richiesta delle 21:16:44 l'hub ha visto `da_mandare` e nello stesso istante
  il nodo è tornato all'impronta giusta; alle 21:21:46 `allineate`. Zero
  cadute WiFi, zero timeout. La richiesta con le credenziali ha impiegato
  **10 ms** contro i 4 soliti: dentro i 30 del timeout in sonno.
- **Per l'impianto da regalare**: la chiave deve essere la **stessa** nel
  `secrets.h` dell'hub e di ogni nodo che gli si associa, al primo
  caricamento via USB. Un nodo con un'altra chiave riceve il messaggio, il tag
  non torna, e lo scarta: resta con le sue credenziali, e l'hub lo mostra
  `da_mandare` per sempre — il segnale da riconoscere.

**`riavvia` provato la sera stessa sul nodo a batteria**: accodato alle
20:10:27, il nodo l'ha ricevuto al risveglio, si è riavviato con WiFi e OTA,
e alle 20:11:56 girava la `v26` caricata dal PC — **niente più power-cycle**
per aggiornare un nodo che sa ricevere la configurazione.

**Aggiunta del 2026-12-12: come si aggiornano i nodi da soli** (progetto, non
fatto; voce 48 del backlog). L'aggiornamento automatico dell'hub (voce 47)
copre solo l'hub. Per l'impianto da regalare i nodi devono seguirlo, e il
disegno tiene insieme la decisione della voce 46 (il nodo scarica **dall'hub
in LAN**) e una nuova (la firma la verifica **il nodo**):
- il manifest firmato ha una voce per scheda di nodo (XIAO C3, DOIT);
- il nodo mette il numero della sua versione nel **byte alto dei flag della
  richiesta**, libero in quella direzione;
- l'hub scarica il `.bin` del nodo sulla SD con manifest e firma, e a un nodo
  indietro manda l'azione **«aggiornati»** (di notte, sopra una soglia di
  batteria);
- il nodo accende il WiFi, scarica da `http://<hub>/`, verifica firma ECDSA e
  SHA-256, scrive, e conferma il firmware dopo qualche minuto sano.
Niente HTTPS sul nodo (il DOIT è all'89 % della flash), niente fiducia nella
LAN, niente password OTA dei nodi sull'hub. Da decidere come il nodo trova
l'hub (mDNS o IP in una risposta) e da verificare il rollback sul C3. Viene
**dopo** le credenziali WiFi via ESP-NOW — fatte la sera stessa, hub `v96` e
nodo `v27` — senza le quali un nodo che cambia rete non scarica niente. Il
numero di versione del nodo viaggia già nella richiesta (`name[4]`).

**Passo 5 FATTO il 2026-12-13** (hub `v99`, nodo `v28`, `EspNowLink` con
`Link_SetSelfName()`): rinomina dall'hub con lo storico che segue, e
altitudine per nodo.
- **Il nome viaggia nella risposta**: nel `name` del COMMAND, segnalato da
  `LINK_CFG_NOME`; il nodo dichiara di saperlo prendere con
  `LINK_CFG_SA_NOME`, e la UI offre il campo solo a lui. **Quindici
  caratteri, non sedici**: la libreria ne timbra `LINK_NAME_LEN - 1` nei DATA,
  e un sedicesimo farebbe arrivare un nome diverso da quello chiesto — la
  rinomina resterebbe «in attesa» per sempre. Il nodo scrive il nome in NVS
  **prima** della revisione, e da sveglio lo usa subito.
- **La cartella si sposta nel momento previsto dalla revisione**: quando un MAC
  noto si presenta col nome che l'hub gli ha chiesto (`remote_on_rename()`,
  chiamata da `remote_nodes` prima di passare il DATA al log). Se il nodo si
  rinomina da solo, dalla sua pagina, lo storico **non** si sposta (potrebbe
  essere il nome di un altro nodo): resta una riga nel diario. Le pagine
  DETTAGLIO del pannello (voce 35) seguono il nome in entrambi i casi.
- **Destinazione già esistente**: si fonde file per file. Un giorno da una
  parte sola si sposta; uno da entrambe si riscrive con una fusione a due vie
  per `ts_unix` (i file sono già ordinati: memoria costante), passando da un
  `.tmp` — gli originali si toccano solo a file nuovo scritto. Nel
  riepilogo, a parità di giorno vince la riga della cartella vecchia.
- **SD assente**: lo spostamento resta in una coda in NVS (`nodicfg/spost`,
  quattro posti) e si riprova ogni 30 s; A→B poi B→C porta tutto in C.
- **Rifiutato** un nome usato da un altro nodo, o che un altro nodo sta per
  prendere: scriverebbero nella stessa cartella.
- **Altitudine per nodo**: una chiave NVS per nodo (`envnodi/a<MAC>`), fuori
  dal blob del registro (niente migrazione). Vuota = la generale. Si imposta
  con `POST /api/nodi/config?nodo=…&altitudine=…`, che per questo campo vale
  anche per i nodi senza configurazione remota, e la pressione al mare in
  pagina cambia subito. Si presta anche a tarare lo scarto di 1,265 hPa fra i
  due BMP280 (8 m = 1 hPa).
- **Provato la mattina stessa sul nodo a muro**: rinomina chiesta alle
  07:44:40, ricevuta alla richiesta delle 07:49, e alle 07:54:00 il DATA col
  nome `MuroProva` ha spostato `/nodi/MeteoEsp32` (109 giorni, un rename della
  cartella) **prima** di essere scritto. Ritorno a `MeteoEsp32` alle 08:04:00,
  identico. Il file del giorno ha le righe 07:44-08:04 di fila, `seq` 1-5,
  0 persi. Il nome del nodo a batteria è stato rifiutato («un altro nodo si
  chiama già così»). Altitudine 37 m al nodo a muro: pressione al mare da
  1019,61 a 1020,57 hPa (+0,96, il conto dice +0,95), poi tolta.
- **Nodo a batteria a `v28`** con `riavvia` + OTA alle 08:12; alle 08:22 di
  nuovo in deep sleep con la richiesta in sonno regolare.
- **Non provati**: la fusione (destinazione esistente) e la coda a SD assente.
  Il codice c'è; servirebbe una card di prova.

**L'aggiornamento dei nodi dall'hub FATTO il 2026-12-13** (voce 48; hub
`v100`, nodo `v29`, `pubblica.py --nodi`). Come nell'«Aggiunta» qui sopra,
con queste scelte:
- **Il nodo trova l'hub perché l'hub glielo dice**: l'azione
  `LINK_CFG_AZ_AGGIORNATI` porta l'IPv4 dell'hub in `name[0..3]` (e il numero
  della versione, informativo, in `name[4..5]`). Niente mDNS. Lo stesso campo
  serve alla rinomina: le due cose non convivono, l'hub ne accetta una alla
  volta.
- **La richiesta dice tutto quello che serve**: `LINK_CFG_SA_AGGIORNARSI`, e
  nell'estensione `name[5]` = scheda (1 XIAO C3, 2 DOIT), `name[6]` = esito
  dell'ultimo tentativo, `name[7]` = versione scartata. L'hub li tiene in RAM
  e li reimpara alla prima richiesta.
- **Sull'hub** (`aggiorna.cpp`): a ogni controllo del manifest con firma buona
  ne copia i byte esatti sulla SD (`/aggiorna/manifest.json` e `.sig`) e
  scarica il `.bin` di una scheda **solo se un nodo di quella scheda è
  indietro** (via `.tmp`, sostituito solo con SHA-256 giusto). Offre una
  versione solo se il `.bin` sulla SD è quello del manifest sulla SD. Serve i
  quattro file **senza autenticazione**: sono gli stessi pubblici di GitHub, e
  la verifica la fa il nodo. Con `streamFileLimitato()` e un budget di 120 s.
- **Quando**: nel modo «notte», **un'ora dopo** quella dell'hub, un tentativo
  per nodo per notte; a batteria sotto 3,7 V no (riga nel diario). Oppure la
  casella «Aggiorna il firmware» nelle Impostazioni.
- **Sul nodo** (`aggiorna_nodo.cpp`): il nodo che dorme si riavvia nella
  veglia col WiFi (come `riavvia`), quello sveglio aggiorna dal `loop()`. HTTP
  1.0 scritto a mano su `NetworkClient` (`HTTPClient` costerebbe flash che sul
  DOIT non c'è), firma ECDSA con la **stessa chiave pubblica dell'hub**
  (`aggiorna_chiave.h`, copia controllata da `pubblica.py`), SHA-256 mentre
  scrive. La richiesta si toglie dalla NVS **prima** di provarci: un tentativo
  che pianta il nodo non si ripete da solo.
- **La conferma è il primo DATA consegnato**, non due minuti: è l'unica cosa
  che il nodo deve saper fare, e il nodo a batteria ha cinque minuti di
  veglia. Fino ad allora qualunque reset — anche il deep sleep, il cui
  risveglio passa dal bootloader — riporta alla versione di prima, che si
  ricorda come scartata. Vale anche per gli OTA dal PC.
- **Il prerequisito che mancava: niente di casa nel `.bin` del nodo.** Utente e
  password della pagina e dell'OTA erano compilati da `secrets.h`; ora stanno
  in NVS (`rete/w_user`, `w_pass`, `ota_pass`) come il WiFi, `secrets.h` è
  facoltativo e **senza la NVS non si semina mai**. Conseguenza da ricordare
  per l'impianto da regalare: **il primo firmware di ogni nodo si carica dal
  PC col suo `secrets.h`**, poi può arrivare quello pubblico.
- **Provato la mattina stessa**: nodi a `v29` dal PC (09:08 e 09:12, entrambi
  confermati al primo DATA), poi `v30` pubblicata (release `nodo-v30`, nessun
  segreto negli 8 controllati). L'hub ha scaricato i due `.bin` in 9 s l'uno e
  li serve in 4,6 s. Nodo a muro: chiesto alle 09:15:52, `v30` confermata alle
  09:18:31. Nodo a batteria: chiesto alle 09:18:42, ricevuto al risveglio,
  riavvio, download, riavvio, `v30` confermata alle 09:23:05; alle 09:29 di
  nuovo in deep sleep. 0 persi.
- **Il rollback sul C3**, prima cosa da verificare del progetto: `v31` guasta
  apposta (`--guasto`: si riavvia invece di confermarsi) solo per la XIAO C3.
  Installata dalle 10:08:48, alle 10:13:20 il nodo girava di nuovo la `v30`,
  con «tornato indietro» e la `v31` scartata; l'hub non la ripropone. Poi `v32`
  pulita al suo posto, pronta sulla SD alle 10:15 e lasciata alla regola della
  notte.

**Le regole del progetto di agosto che restano**, più due nuove:

1. **Il nodo non si fida del numero che riceve**: clamp sempre, lato nodo.
2. **Revisione monotona in NVS sul nodo**: un COMMAND con revisione minore o
   uguale all'ultima applicata si scarta (voce 36, Proposte 4.5).
3. **NVS si scrive solo se cambia**: il *«niente»* non costa cicli di
   cancellazione.
4. **Le fasce orarie restano tutte sull'hub**, che ha l'ora vera, e sono un
   secondo passo che non tocca il firmware del nodo.
5. **Hub assente**: il nodo tiene l'ultima configurazione e continua. *(nuova)*
   Una richiesta andata in timeout allunga l'attesa prima della successiva
   (backoff), così un hub bloccato non costa batteria a ogni ciclo.
6. **Chi comanda** *(nuova)*: la richiesta porta i valori **in vigore** sul
   nodo. Se sull'hub non c'è niente in coda, l'hub li **adotta** — anche quelli
   cambiati dalla pagina del nodo durante una veglia; se c'è qualcosa in coda,
   vince l'hub. Due padroni senza conflitto: ultima scrittura vince.
7. **Callback cortissimi da entrambe le parti.** Sul nodo, `hub_link.cpp:25`
   oggi scarta tutto ciò che non è WELCOME: va accettato anche il COMMAND,
   copiandolo e basta. Sull'hub la richiesta **non può** arrivare per
   callback: `remote_nodes.cpp` non registra `Link_OnMessage()`, *polla* —
   quindi la libreria deve tenerla per peer, come fa col `welcomePending`, e
   lo sketch prelevarla da `remote_loop()`. La risposta parte da lì, **mai** dal
   callback, e con **un tentativo solo**: i 3 di `sendReliable()` sono fino a
   900 ms bloccanti col WebServer sincrono, e se il nodo non sente la risposta
   richiederà comunque al giro dopo.

**Comandi valutati e lasciati fuori:**

- **altitudine sul nodo**: vedi sopra, è un'impostazione dell'hub;
- **correzione (offset) per nodo**: utile — i due BMP280 differiscono di
  1,265 hPa, misurato il 26/08 — ma **sull'hub**, dove i dati arrivano, così
  vale anche per lo storico;
- **risparmio automatico** (sotto una tensione, intervallo più lungo): utile,
  ma è l'hub che decide e manda un comando normale. Nessun firmware nuovo;
- **credenziali WiFi via ESP-NOW**: viaggerebbero in chiaro. Per cambiare WiFi
  si passa da *svegliati* + pagina/OTA, come oggi;
- **canale radio**: il nodo lo trova da solo (`hub_scan_channels()`, Fase 9);
  imporglielo aggiungerebbe solo un modo nuovo di perderlo;
- **«rispondi subito»**: un nodo che dorme non si raggiunge. L'urgenza resta il
  power-cycle, o un N piccolo deciso prima.

**Rapporto con la voce 24 del backlog** (`LINK_MSG_STATUS`): la richiesta ne
porta già una parte (intervallo, N, revisione, batteria), ma non firmware,
`boot_count` e contatori — tre float non bastano. La voce 24 resta separata.

**Ordine di lavoro:**

1. `EspNowLink`: `LINK_MSG_CONFIG_REQ`, `Link_Node_RequestConfig()`, la
   richiesta tenuta per peer sull'hub e un modo di prelevarla; risposta con
   tentativo singolo. Ricompilare anche `starters/XIAO_S3_Camera/` per
   verificare che per lui non cambi niente.
2. Nodo: richiesta + attesa con uscita alla risposta, **N = 1 e nessuna
   configurazione applicata**: solo la misura della latenza, qualche giorno di
   dati per sapere cosa costa davvero.
3. Hub: coda per MAC, risposta, adozione dei valori del nodo, sezione nella
   pagina del nodo con lo stato vero (*«in coda — il nodo chiede fra ~12
   minuti»*, poi *«applicata alle 14:32»*).
4. Nodo: applicazione dei valori, revisione in NVS, sveglio/sonno con la soglia
   di batteria, le tre azioni.
5. Hub: rinomina con spostamento degli storici, altitudine per nodo. **FATTO
   il 2026-12-13** (hub `v99`, nodo `v28`).
6. Più avanti, se servono: fasce orarie e risparmio automatico, solo sull'hub.

### Fase 8 — l'orologio senza internet (idea del 2026-08-25, nulla di fatto)

Nata da una domanda giusta: *internet serve solo a sincronizzare l'ora?* Sì.
Dashboard, OTA, ESP-NOW e log su SD vivono tutti sulla **rete locale**, e
funzionerebbero identici col router scollegato da internet. Le due dipendenze
vanno tenute separate perché si tolgono in modi diversi: **internet** lo si
toglie in tre modi, il **router** solo diventando SoftAP.

**Il punto che decide tutto**: l'ora impostata a mano **non sopravvive a un
distacco di corrente**, perché non c'è RTC tamponato (scelta confermata, niente
DS3231). Al riavvio si torna alla stima da build-time. Quindi l'orario manuale
non toglie una dipendenza: la sposta da internet **a una persona**, che deve
essere lì dopo ogni blackout e accorgersene. È il motivo per cui NTP c'è.

Le tre strade che tolgono internet *senza* metterci una persona:

1. **Il router come server NTP.** Molti router lo fanno. Una riga in
   `rtc_time.cpp`: il gateway come primo server in `configTzTime()`, i due
   pubblici come fallback. Automatico, e se il router non risponde il
   comportamento è quello di oggi. **Da provare per prima**: costa quasi nulla
   e potrebbe chiudere la questione da sola.
2. **L'ora la manda il browser**: la pagina, ad ogni caricamento, fa una POST
   con il proprio orologio — chi apre la dashboard semina l'hub senza saperlo.
   Copre anche il caso "router senza NTP". **Il JS va messo anche nelle pagine
   in PROGMEM** (`/nodi`, `/dashboard-upload`), non solo nella dashboard sulla
   SD, che è vecchia finché non la si ricarica a mano e quindi non si può
   assumere aggiornata.
3. **Impostazione manuale esplicita** nelle settings: utile come ultima risorsa
   e per correggere, ma è quella che invecchia peggio ed è l'unica che richiede
   che qualcuno se ne ricordi. La 2 costa quasi uguale ed è più furba.

**Cosa tocca, se si fa**: `settimeofday()`, un endpoint, e un **terzo valore per
`fonte_ora`** accanto a `NTP`/`STIMA`. Il progetto è già predisposto — quella
colonna esiste apposta per dire quanto fidarsi di un timestamp, e
`orario_registrabile()` è già il punto unico dove si decide se un dato è
databile. Vale per `rtc_time.*`, quindi si propaga per copia a `MeteoHub_S3` e
`Timelapse_XIAO`.

**Due numeri da non dare per buoni**:

- **la deriva senza sync** è quella del cristallo del C3, dell'ordine di
  qualche secondo al giorno. Per campioni al minuto è irrilevante per
  settimane, ma **va misurata**, non stimata;
- si può **salvare l'ultimo orario noto in NVS** ogni tanto: dopo un blackout
  la stima riparte dall'ultimo istante vissuto invece che dalla data di
  compilazione. Resta indietro della durata del guasto — quindi resta `STIMA` —
  ma toglie la patologia peggiore, cioè che la stima da build-time sia
  **identica ad ogni riavvio** (è ciò che il 2026-08-23 ha lasciato dieci righe
  con lo stesso timestamp `10:48:06`).

**Se invece l'obiettivo fosse l'indipendenza dal ROUTER**, l'architettura è
un'altra: hub in **SoftAP**, il telefono si collega direttamente a lui, ESP-NOW
su canale fisso con `Link_Init()` invece di seguire l'AP. Effetto collaterale
notevole: sparisce il problema del **canale che cambia da solo**, che il
2026-08-25 ha fatto riavviare il nodo a batteria. Prezzo: niente NTP (serve la
2) e il telefono esce dalla rete di casa per parlare con l'hub. Ha senso per
`MeteoHub_S3` se finirà dove non arriva il WiFi di casa; non per `EnvNode_C3`,
che sta in casa.

### Fase 9 — il nodo che cerca il canale da solo (FATTA il 2026-08-27, confermata sul campo il 2026-08-28)

> **Fatta.** Quello che segue è il ragionamento con cui è stata decisa, tenuto
> com’era per il perché delle scelte; **cosa è stato scritto davvero** sta
> nell’aggiornamento del 2026-08-27 (4) in testa al file, e **come si è
> comportata sul campo** in quello del 2026-08-28. La tabella dei costi qui
> sotto ha retto: il caso reale (AP passato da 1 a 13) è costato ~2,6 s di
> radio invece di 5 minuti di WiFi, e zero campioni.

Nasce dal guasto del 2026-08-25: l'AP ha cambiato canale da solo (da 6 a 1) e
il nodo a batteria, che tiene il canale in RTC memory, è diventato sordo finché
la rete di sicurezza non l'ha riavviato — 25 minuti di dati persi.

**Fissare il canale nel router è stato valutato e scartato** (2026-08-25):
toglie all'AP la scelta automatica, che serve a scansare le reti dei vicini, e
in un condominio denso peggiorerebbe il WiFi di casa per risolvere il problema
di **un solo** dispositivo. L'hub e il nodo a muro seguono l'AP da soli
riassociandosi; il sordo è solo chi dorme.

**L'idea**: il nodo sa già quando non è stato consegnato — è lo stesso segnale
che alimenta il contatore dei risvegli muti (`hub_sent_ok()`, cioè l'ACK di
livello radio, che è esattamente il segnale giusto per "sono sul canale
sbagliato"). Oggi quella conoscenza porta a un'unica reazione, la più cara:
dopo cinque risvegli muti si riavvia e resta sveglio 5 minuti con il WiFi.
Invece, al risveglio, se il DATA non viene consegnato: cambiare canale e
ritentare — prima 1, 6, 11 (i non sovrapposti, dove sta la quasi totalità dei
router domestici), poi eventualmente tutti. Al primo che risponde, salvarlo in
RTC memory **e in NVS** e tornare a dormire.

| | ripristino di oggi | scansione dei canali |
|---|---|---|
| radio accesa | 5 min di WiFi | ~1,5 s |
| carica spesa | ~7 mAh | ~0,03 mAh |
| in risvegli normali equivalenti | **~450** (≈1,6 giorni di budget) | **~2** |
| dati persi | **25 minuti** | nessuno |
| quando si paga | ad ogni cambio di canale | solo se il primo invio fallisce |

~200x più economico, e recupera **dentro lo stesso risveglio**. **Non**
sostituisce la rete di sicurezza: resta sotto, per quando l'hub è davvero giù e
nessun canale risponde.

**Cosa costa, in onestà**:

- serve una funzione in più in `libraries/EspNowLink` per cambiare canale a
  caldo (`esp_wifi_set_channel()` più l'aggiornamento del peer): oggi il canale
  si sceglie **solo** a `Link_InitEx()`. Una ventina di righe, ma è la libreria
  **condivisa** — la usano anche l'hub e il nodo camera, quindi va fatta
  retrocompatibile e va ricompilato tutto;
- risolve il canale che cambia, **non** l'hub che cambia MAC (scheda
  sostituita): per quello resta il fallback su HELLO, che c'è già;
- la scansione va **limitata**: un tentativo per canale con timeout corto, o il
  costo del caso peggiore mangia il vantaggio.

**Alternativa che chiude lo stesso problema da un'altra parte**: l'hub in
SoftAP con canale fisso (vedi Fase 8) — lì il canale non cambia mai, per
costruzione.

## Web UI dell'hub — specifica in lavorazione

> **Work in progress.** Questa sezione è una bozza aperta, scritta il 2026-08-21
> discutendone a voce: niente qui è deciso in via definitiva e ci si tornerà
> sopra. Serve a fissare le scelte mentre sono fresche e a far vedere quali
> conseguenze hanno sul firmware, non a chiudere il discorso.

**Dipende tutto dalla Fase 3**: oggi l'hub non ha né WiFi, né web server, né SD
montata. `www/dither.html` è una pagina a sé che gira nel browser e produce un
`.bin`; non è ancora "la web UI". Nessuna delle funzioni qui sotto può esistere
prima che l'hub stia in rete e sappia leggere e scrivere la card.

### Il modello delle pagine è la spina dorsale

Tutto quello che si vuole dall'interfaccia — scegliere layout, ruotare le
pagine, fissarne una, mostrare messaggi — è **la stessa struttura**: un elenco
di pagine, ognuna con

| campo | significato |
|---|---|
| `tipo` | valori / grafico / nodi / immagine / messaggi |
| `layout` | quale disposizione, fra le poche previste per quel tipo |
| `attiva` | partecipa alla rotazione sì/no |
| `durata_s` | per quanto resta a schermo quando ruota |
| `parametri` | dipendono dal tipo (quale immagine, quale nodo, ecc.) |

Conseguenza da non perdere di vista: **«fissa una singola pagina» non è una
funzione a sé**, è "tutte le altre disattivate". Stessa cosa per «cambio pagina
automatico»: è la rotazione che si ferma quando resta una sola pagina attiva.
Una struttura sola, tre comandi nell'interfaccia — non tre meccanismi nel
firmware.

### Layout: pochi e fissi, nessun editor

Per ogni tipo di pagina si prevedono **3-4 disposizioni fisse**, scelte da un
menu. Per i valori, per esempio: "un numerone", "dentro/fuori a due colonne",
"con grafico in basso".

Un editor visuale (trascina i riquadri, ridimensiona) è mesi di lavoro per una
cosa che si usa tre volte e poi non si tocca più. Se un giorno servisse davvero
una disposizione fuori standard, la strada corta esiste già ed è un'altra: si
compone l'immagine nel browser e la si manda come pagina immagine.

### Rotazione: i vincoli vengono dalle misure, non dai gusti

- Ogni cambio pagina è un **refresh completo: 2197 ms misurati**, e lampeggia.
  Sotto il minuto non ha senso. Default proposto: **5-10 minuti**.
- **Ore di silenzio**: niente rotazione di notte. Nessuno guarda, e ogni refresh
  risparmiato è consumo e usura in meno.
- **Pulsante "refresh completo adesso"** nella web UI, per togliere il ghosting
  quando si accumula senza aspettare il ciclo.
- Il **tasto BOOT continua a cambiare pagina**: se la rete cade, il pannello
  deve restare governabile a mano. Vale come principio generale — la web UI è un
  telecomando comodo, non l'unico modo di usare l'oggetto.

### La striscia del verdetto su ogni pagina

Proposta: la riga "conviene aprire le finestre / no" con dentro e fuori sta
**su tutte le pagine**, foto e messaggi compresi.

Costa zero, e la ragione è una misura: **il refresh parziale costa uguale
qualunque sia la finestra** (562 ms, l'SSD1683 fa comunque una passata su tutto
il pannello). Non c'è nessun risparmio nel tenere la striscia fuori dalle
pagine, e c'è un guadagno evidente nel non far sparire mai l'unica informazione
per cui il progetto esiste.

### Pagina messaggi

Il bigliettino sul frigo, scritto dal telefono. Modello di un messaggio:

```
testo       max ~200 caratteri, UTF-8
creato      timestamp
scadenza    quando sparisce da solo (o "mai")
priorita'   normale | urgente
```

Un messaggio **urgente** porta il pannello su quella pagina subito, scavalcando
la rotazione: è la differenza fra una lavagnetta e un modo per lasciare un
avviso a chi torna a casa.

Tre dettagli che si scoprirebbero solo implementando:

- **Gli accenti.** I font Adafruit GFX sono ASCII puro: "perché" diventa
  "perch?". Serve **`U8g2_for_Adafruit_GFX`**, che gestisce UTF-8 — la libreria
  che fino a ieri avevo escluso perché per i numeri non serviva. Con l'italiano
  serve.
- **Corpo automatico**: messaggio corto → font grande, lungo → font piccolo con
  a capo automatico. Si fa provando 24/18/12/9 pt con `getTextBounds()` e
  tenendo il più grande che ci sta.
- **Un pulsante "manda al pannello" esplicito**, non aggiornamento mentre si
  scrive: ogni carattere costerebbe un refresh da 2,2 s.

### Anteprima 1:1 di quello che c'è sul pannello

L'hub espone i suoi 15.000 byte su un endpoint, il browser li ridisegna su un
canvas — il codice `unpack()`/`paint()` **esiste già** in `dither.html`.

Costa pochissimo ed è la funzione che rende tutto il resto usabile: comporre una
pagina, controllare un messaggio o verificare un layout da un'altra stanza,
senza andare a guardare il pannello. Dopo i messaggi, è la cosa che
consiglierei di fare per prima.

### Pagine che consiglio di prevedere fin dall'inizio

- **Stato dei nodi**: chi è vivo, ultimo contatto, batteria. Con nodi a batteria
  sparsi per casa, *accorgersi* che uno è morto è metà del progetto: senza,
  guardi un numero fermo da tre giorni credendolo vero. Vale sia come pagina sul
  pannello sia come schermata web.
- **Grafico**: temperatura delle ultime 24 h e trend barometrico a 3 ore del
  BMP280. È la previsione del tempo casalinga, e su e-ink si legge benissimo.

### Dove vivono le cose

| cosa | dove | perché |
|---|---|---|
| impostazioni (rotazione, durate, ore di silenzio, layout scelti) | **NVS** | poche decine di byte, devono sopravvivere al riavvio anche senza card |
| elenco delle pagine e loro parametri | **NVS** | idem; è configurazione, non dati |
| immagini `.bin` | **SD**, `/images/<nome>.bin` | 15 KB l'una, non stanno in flash |
| messaggi | **SD**, più l'ultimo attivo in NVS | così un messaggio urgente si rivede anche se la card viene tolta |
| storico per i grafici | **SD**, CSV giornaliero | come `EnvNode_C3` |

Attenzione ai **cicli di scrittura della NVS**: vale la lezione di
`EnvNode_C3` — mai scrivere ad ogni cambio, solo quando l'utente conferma
un'impostazione.

### Vincolo che condiziona il codice: il WebServer è sincrono

Come sul nodo camera (`starters/XIAO_S3_Camera/`): finché si serve una
richiesta, la scheda non fa altro. Quindi handler **corti**, nessun lavoro lungo
dentro — un refresh del pannello da 2,2 s non si fa dentro un handler HTTP, si
mette in coda e lo esegue il `loop()`. È la stessa regola dei callback ESP-NOW e
di quelli LVGL sull'altra scheda: **la richiesta accoda, il loop lavora.**

Per fortuna qui non c'è niente di tempo reale: un pannello che risponde mezzo
secondo dopo va benissimo.

### L'opinione di fondo

Il rischio di questo elenco di funzioni non è tecnico, è d'uso: **un pannello
che ruota fra sei pagine diventa un salvaschermo che nessuno legge**. Il valore
dell'e-ink è che l'informazione *sta lì* e la si guarda passando.

Quindi: **rotazione spenta di default**, una pagina primaria quasi sempre a
schermo (il verdetto con dentro/fuori), le altre come scelta deliberata. La
rotazione automatica resta disponibile, ma come opzione, non come modo normale
di funzionare.

### Da decidere, quando ci si torna sopra

1. I messaggi si disegnano **come testo a bordo** (leggeri, aggiornabili,
   ricercabili) o **come immagine composta nel browser** (tipografia libera, ma
   15 KB l'uno e non modificabili dalla scheda)? La proposta è testo, con
   l'immagine come strada già disponibile per i casi speciali.
2. Quante pagine immagine si tengono sulla card e con quale politica quando si
   riempie — la stessa scelta già fatta in `Timelapse_XIAO` (stop o ring).
3. Serve un'autenticazione sulla web UI oltre alla basic-auth di `/update`?
   Vale la stessa premessa degli altri sketch: **LAN fidata**, non Internet.
4. La rotazione deve tornare da sola alla pagina primaria dopo un po' che
   nessuno tocca niente (tipo "screensaver al contrario")?

## Domande aperte

1. ~~**Gli AHT20+BMP280 sono già in casa?**~~ Sì: il primo è saldato e cablato
   dal 2026-08-22, la Fase 1 è partita dal bring-up del sensore.
2. Quanti nodi in totale, ogni quanto trasmettono, che autonomia si vuole.
3. Dove viene montato l'hub, e se gli si attacca un AHT20/BMP280 sull'I2C per
   fare **anche** da sensore interno, risparmiando un nodo. In quel caso il
   sensore va su ~20 cm di cavo, lontano dalla scheda: la S3 in WiFi si
   autoriscalda di qualche grado e falserebbe la lettura.
4. Conferma dei nomi delle cartelle `MeteoHub_S3` / `MeteoNode_C3`.
5. La XIAO S3 Sense è la stessa che serve a `projects/Timelapse_XIAO/`: se quel
   progetto deve restare montabile, ne serve una seconda.

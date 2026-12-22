# Feature — il taccuino delle cose da fare

Il posto unico da cui attingere quando c'è voglia di aggiungere qualcosa. Prima
di questo documento le idee stavano sparse fra `docs/Stazione-Meteo.md` (le
"Fasi"), i commenti nel codice ("se un giorno la si volesse…") e le note di
lavoro: trovarle richiedeva ricordarsele, che è il modo migliore per riscoprire
tre volte la stessa cosa e per rifare un lavoro già scartato con buone ragioni.

**Come si usa**

- Si pesca da **Da fare**, si fa, si sposta la voce in **Fatte** con la data e
  il commit. Il racconto lungo di *come* è andata resta in
  `docs/Stazione-Meteo.md`: qui basta una riga.
- Un'idea nuova si scrive qui **anche se non si farà mai**. Costa tre righe e
  vale come promemoria del ragionamento.
- Quando una cosa si scarta, **non si cancella**: si sposta in **Valutate e
  scartate** con il perché. È la sezione più utile del documento — impedisce di
  riproporre a settembre quello che si è escluso ad agosto, e se le premesse
  cambiano si vede subito quale premessa era.
- Le stime di costo sono grossolane e servono solo a ordinare: **basso** = una
  sera, **medio** = un fine settimana, **alto** = più di così o tocca l'hardware.

**Stato dell'hardware al 2026-08-30** (per sapere quanto spazio c'è):
hub `MeteoHub_S3` a `v14`, flash app **41 %** usata (~1,9 MB liberi), heap
libero **220 kB**, microSD 14,9 GB liberi su 14,9.

---

## Riferimenti tecnici verificati

Numeri misurati davvero il **2026-08-30**, non stimati. Da rifare se passa
molto tempo: i servizi cambiano.

| servizio | protocollo | chiave | risposta | latenza |
|---|---|---|---|---|
| Open-Meteo previsioni (`api.open-meteo.com/v1/forecast`) | **HTTP**, niente TLS | **nessuna** | 450 B | 172 ms |
| Open-Meteo alba/tramonto (stesso endpoint, `daily=sunrise,sunset`) | HTTP | nessuna | 346 B | 172 ms |
| Open-Meteo qualità aria (`air-quality-api.open-meteo.com`) | HTTP | nessuna | 349 B | — |
| ntfy.sh (notifiche push) | risponde in HTTP (302 sulla root) | nessuna | — | **invio non ancora verificato** |

**Perché contano questi numeri**: niente TLS significa nessun handshake da
~40 kB di RAM, nessun certificato che scade e nessuna libreria in più; niente
chiave significa nessun segreto da tenere fuori dal repo pubblico; 450 byte si
parsano a mano cercando le sottostringhe, senza tirarsi dentro ArduinoJson.

Una previsione a 3 giorni costa quindi, su questo hardware, quanto una
richiesta HTTP qualsiasi — cioè quasi niente. È il motivo per cui le voci 7-9
sono classificate "costo medio" e non "alto".

---

## Da fare

### 51. Il segnale sul pannello, in barrette (2026-12-22) — FATTA (hub `v106`, in servizio dal 22/12 11:31, validata col mock)
**Cosa**: quattro barrette nella testata di ogni nodo, **sempre** (scelto
dall'utente, contro la proposta di mostrarle solo col segnale debole), a
sinistra della batteria e nello stesso punto anche sul nodo a muro, cosi' i
nodi si confrontano in colonna. Valgono per la pagina nodi e per il dettaglio,
che condividono la testata. Soglie -60/-70/-80/-90 dBm, sulla media mobile,
isteresi 3 dB; in firma il **livello**, mai i dBm. Le toglie solo il badge
MUTO. `segnale_livello` in `/api/nodi`, e `tools/pannello_mock.py` le disegna
uguali.

### 50. La portata del segnale di ogni nodo, come la batteria (2026-12-22) — FATTA (hub `v105`, in servizio dal 22/12 10:29)
**Il fatto**: dalla `v102` l'hub misura con che forza sente ogni nodo, ma ne
tiene solo l'ultimo valore e una media, in RAM: dopo un riavvio si riparte da
zero e non si può dire com'era ieri. Serve a scegliere dove mettere i nodi
(l'impianto per il padre, voce 46): un posto buono solo a certe ore non si
vede da un numero istantaneo.
**Cosa** (hub `v105`): una colonna `rssi_dbm` in fondo al CSV di ogni nodo, il
segnale del pacchetto appena ricevuto (vuota se la radio non l'ha sentito nei
10 s prima); `/api/nodi/serie?v=4` la decima come le altre; una pagina
`/segnale` sul modello di `/batteria`, per **tutti** i nodi: segnale adesso e
giudizio (le soglie di `/nodi`), curva con la fascia min–max, giorno per
giorno, e il **margine** del momento peggiore sopra −90 dBm, dove i pacchetti
cominciano a perdersi (NodoOscar senza antenna, sentito a −97, ne ha persi
11 il 14/12), accanto ai pacchetti persi.
**Limite**: l'hub misura come sente lui il nodo, non come il nodo sente
l'hub. **Costo**: medio.

### 49. Il nodo a batteria si riavvia e non dice perché (2026-12-20) — FATTA (hub `v104`, nodo `v35`, in servizio dal 21/12)
**Il fatto**: NodoOscar2 il 20/12 è ripartito alle 10:45:55, 31 s dopo un
DATA regolare (`seq` 944 → 0), con la cella a 4084 mV prima e dopo e nessuno
che l'abbia toccato. L'hub se n'è accorto solo come `riavvii` +1; il motivo
(`POWERON`? `BROWNOUT`? `PANIC`?) il nodo lo sapeva, ma lo tiene in RAM e lo
mostra solo sulla sua pagina, cioè nei 5 minuti di veglia dopo il riavvio: a
cercarlo dopo, è perso — e farlo ripartire per guardare lo sovrascrive.
**Cosa**: il nodo mette nella CONFIG_REQ, che parte a ogni risveglio (il HELLO
no: un nodo che conosce l'hub riprende senza), il motivo dell'**ultimo avvio
vero** e il suo numero (`boot_n`, già in NVS), tenuti in RTC perché
attraversino il sonno. Stanno in `name[8..12]`, liberi, dietro un bit di
capacità nuovo (`LINK_CFG_SA_RIAVVIO`): un nodo vecchio non lo accende e
l'hub non legge il campo. L'hub, quando il numero cambia, scrive
`riavvio_nodo,<nome>: <MOTIVO> (avvio n. N)` nel diario e lo mostra in
`/api/nodi/config`. Il primo numero visto dopo un riavvio dell'hub si impara
senza riga: non si sa se è nuovo.
**Costo**: basso; nodo e hub insieme, la libreria cambia solo nel contratto.

### 46. Il secondo impianto, da regalare: il piano (2026-12-12)
**Cosa**: una copia della stazione per una casa lontana — hub **senza
pannello** (solo web UI) e nodi XIAO C3 — che si deve poter seguire e
aggiornare **senza andarci**. Quattro passi, nell'ordine confermato
dall'utente:
1. **Flag `HUB_SENZA_PANNELLO`** — **FATTO il 2026-12-12**
   (`projects/MeteoHub_S3/variante.h`, vedi il `CLAUDE.md` del progetto).
   Compilato in entrambe le varianti, mai caricato.
2. **Dashboard sulla card pensata per l'hub senza pannello** — **FATTA il
   2026-12-12**: `projects/MeteoHub_S3/www/casa.html`, provata con i dati veri
   dell'hub di casa tramite un proxy locale (card non toccata). Resta da
   togliere `/pannello` e `/immagini` dal piede delle pagine nel firmware
   quando gira la variante senza pannello.
3. **Portale di configurazione del WiFi**, e con lui **tutti i segreti in NVS**
   invece che in `secrets.h`: WiFi, password della web UI, chiave ESP-NOW.
   È il prerequisito del passo 4 — un `.bin` senza segreti si può pubblicare.
   **FATTO il 2026-12-12, in funzione sull'hub di casa (`v87`)**: `net_cfg.*`
   + portale in `net_ota.cpp`, dettagli nel `CLAUDE.md` del progetto. Provati
   su hardware la semina da `secrets.h`, il ritorno alle credenziali di prima
   dopo una password sbagliata (+47 s), il portale aperto a mano e la sua
   chiusura automatica. **La pagina non si apre da sola** sul Samsung
   dell'utente: si raggiunge con «Gestisci router» o `192.168.4.1`, e così
   resta (deciso). Il `.bin` compilato senza `secrets.h` non contiene SSID né
   password.
   La chiave ESP-NOW arriverà col passo 5, che è dove serve.
4. **L'hub si aggiorna da solo da un indirizzo pubblico** (voce 47) —
   **FATTO il 2026-12-12**, poi
5. **Configurazione dei nodi dall'hub** (voce 11) con dentro le credenziali
   del WiFi e il comando «aggiornati»: il nodo scarica il firmware **dall'hub
   in LAN**, che l'ha preso da internet per lui. Progetto dell'aggiornamento
   nella **voce 48**. **FATTO il 2026-12-13**: configurazione, credenziali,
   nome, altitudine e aggiornamento dei nodi (hub `v100`, nodi `v29`-`v32`).
   Manca solo la parte fuori dal firmware: pubblicare l'hub `v100` per la
   variante senza pannello e preparare le schede di quell'impianto.
**Fuori dal firmware**: per guardare la dashboard da casa serve comunque una
VPN verso quella rete (Tailscale come subnet router, o la VPN del router).
Per gli aggiornamenti, col passo 4, no.

### 48. I nodi si aggiornano dal manifest dell'hub (progettata il 2026-12-12) — FATTA (hub `v100`, nodo `v29`, 2026-12-13)
**Cosa**: quando il manifest firmato su `meteohub-firmware` ha una versione
più nuova del firmware di un nodo, quel nodo si aggiorna **senza PC e senza
power-cycle**. Oggi l'aggiornamento automatico (voce 47) copre solo l'hub;
i nodi si aggiornano dal PC con `riavvia` + OTA su `/update`.
**Perché**: è l'ultimo pezzo che manca all'impianto da regalare (voce 46,
passo 5): lì nessun PC raggiunge la rete dei nodi.
**Il disegno — l'hub decide quando e serve il file, il nodo verifica**:
1. **Il manifest elenca anche i nodi**, una voce per scheda (XIAO C3, DOIT):
   versione, dimensione, SHA-256, firmati come quella dell'hub. Era già
   previsto dalla voce 47 («una voce per variante, ... nodo»).
   `tools/pubblica.py` compila e pubblica anche i nodi, senza segreti nel
   `.bin` (servono le credenziali in NVS anche sul nodo).
2. **Il nodo dice che versione ha**: il numero (26 per `v26`) nel **byte alto
   dei flag della richiesta**, oggi libero (nelle risposte è delle azioni, in
   richiesta no). Costo zero sul filo.
3. **L'hub scarica il `.bin` del nodo** da GitHub (HTTPS, come per sé) **sulla
   microSD** insieme a manifest e firma, e li serve in LAN.
4. **L'hub manda l'azione «aggiornati»** a un nodo indietro, con le stesse
   regole dell'hub: di notte o su comando, e per il nodo a batteria solo sopra
   una soglia di tensione.
5. **Il nodo accende il WiFi, scarica da `http://<hub>/`** manifest, firma e
   `.bin`, **verifica lui la firma ECDSA e lo SHA-256** (non si fida della
   LAN), scrive con `Update`, riavvia e conferma il firmware dopo qualche
   minuto sano — altrimenti il bootloader torna indietro, come sull'hub (v90).
**Perché così e non altrimenti**:
- **Dall'hub e non da GitHub**: il nodo non ha bisogno di HTTPS (la pila TLS
  costa flash, e il nodo a muro DOIT è già all'**89 %**), il download in LAN è
  più breve (meno carica sul nodo a batteria), e un nodo senza internet si
  aggiorna lo stesso.
- **La firma la verifica il nodo**: verificare ECDSA è un calcolo (mbedtls,
  già nel core), non una connessione; così il nodo non deve fidarsi né
  dell'hub né della rete di casa.
- **Il nodo scarica, l'hub non spinge**: all'hub non servono IP e password
  OTA del nodo, e un hub lento non tiene appeso un upload.
**Costo per il nodo a batteria**: ~1,2 MB in LAN, pochi secondi di WiFi —
meno di una finestra di veglia, una volta per versione.
**Da decidere / verificare prima**:
- **come il nodo trova l'hub in WiFi**: mDNS dal nodo (`MDNS.queryHost`, che
  sull'ESP32 funziona anche se dal PC Windows `.local` no) o l'IP passato
  dall'hub in una risposta — da scegliere;
- **rollback sul C3** col bootloader del core Arduino: sull'S3 provato (v90),
  sul C3 da verificare con una versione guasta apposta;
- **flash del DOIT** (89 %): la verifica ECDSA e il client HTTP devono starci;
- **prerequisito**: le credenziali WiFi dall'hub (voce 11, `LINK_MSG_WIFI`),
  o un nodo che cambia rete non scarica niente — **fatte il 2026-12-12** (hub
  `v96`, nodo `v27`), e il numero di versione del nodo viaggia già nella
  richiesta (`name[4]`).
**Costo**: medio-alto — manifest e `pubblica.py`, hub (download e file sulla
SD), nodo (download, verifica, conferma), un bit di versione nella richiesta.
**FATTA il 2026-12-13** come disegnato; le due cose da decidere: **l'IP
dell'hub viaggia nella risposta** (niente mDNS), e **il rollback sul C3
funziona** (provato con una `v31` guasta apposta). Il DOIT resta al 90 %
(+7 kB: HTTP a mano, niente `HTTPClient`). Diario e scelte nella Fase 7 di
`docs/Stazione-Meteo.md`. **Da verificare**: il primo aggiornamento notturno
(nodo a batteria v30 → v32, alle 4 del 14/12).

### 47. Aggiornamento automatico dell'hub da un indirizzo pubblico (2026-12-12) — FATTA (`v88`-`v91`)
**FATTA il 2026-12-12** e provata sull'hub di casa: installazione da GitHub
(v89) e ritorno automatico al firmware precedente con una versione guasta
apposta (v90, scartata). Codice in `aggiorna.*`, pubblicazione con
`tools/pubblica.py`, repo `DanieleDeGan/meteohub-firmware`; dettagli e numeri
nel `CLAUDE.md` del progetto. Quello che segue è il progetto com'era.

**Cosa**: ogni N ore (configurabile) l'hub legge un `manifest.json` pubblico —
per variante: versione, URL del `.bin`, dimensione, SHA-256, firma — e se c'è
una versione più nuova la scarica in HTTPS e la scrive con `Update`.
**Perché**: è l'hub che chiama fuori, quindi non serve aprire niente sul
router di una casa lontana. È la via degli aggiornamenti; la VPN resta per
guardare.
**Decisioni prese**:
- **Hosting**: GitHub Pages per il manifest, GitHub Releases per i `.bin`.
  Gratis, HTTPS, nessun server da tenere vivo. Possibile **solo dopo il passo 3
  della voce 46**: oggi un `.bin` contiene il WiFi in chiaro (regola del repo
  pubblico).
- **Firma, non solo HTTPS**: il manifest è firmato con una chiave privata che
  sta sul PC; nel firmware c'è la pubblica. HTTPS protegge il trasporto, non
  dice chi ha pubblicato.
- **Una voce per variante** (hub con pannello, senza pannello, XIAO semplice,
  nodo): ogni scheda legge solo la sua, un binario sbagliato non si installa.
- **Si installa di notte o su comando**, non appena trovato: 1,5 MB sono decine
  di secondi di `loop()` fermo, cioè DATA dei nodi non prelevati. Watchdog
  alimentato dalla callback di progresso, come nell'OTA di oggi.
- **L'hub manda la sua versione nella richiesta del manifest**: da lontano non
  si può rileggere `/api/stato` dopo un OTA (regola dei default NVS nel
  `CLAUDE.md` alla radice), e così almeno si sa chi gira con cosa.
**Rollback: verificato il 2026-12-12 che c'è**, con una correzione da fare.
Il core 3.3.10 per l'S3 ha `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` (sdkconfig
di `esp32s3-libs`), **ma** `initArduino()` dichiara valida l'app appena parte,
prima di `setup()` (`esp32-hal-misc.c:315`), a meno che lo sketch non
ridefinisca `verifyRollbackLater()` (weak) facendogli tornare `true`. Quindi:
ridefinirla, e chiamare `esp_ota_mark_app_valid_cancel_rollback()` solo dopo un
controllo di salute (WiFi su, card montata, qualche minuto di `loop()` vivo).
Così un firmware che si pianta — anche col watchdog — al riavvio torna da solo
al precedente. Senza questo, un firmware rotto su una scheda a 300 km la
fermerebbe finché qualcuno non ci va col cavo.

### 42. Le due previsioni a confronto: la UI e il giudizio
**Cosa**: leggere `/cielo/AAAA-MM.csv` (`GET /api/cielo/registro`) e
rispondere con un numero a *«la mia regola empirica vale qualcosa?»*: per ogni
riga c'è la nostra previsione barometrica, quella del servizio, e — riletta
tre ore dopo — che tempo ha poi fatto. Serve un tool tipo
`previsione_verifica.py` e, quando i dati bastano, una vista.
**Perché qui**: è la ragione per cui il registro esiste (voce 7), e l'unica
parte davvero interessante dell'aver preso la previsione da fuori. Mostrare
un'icona presa da internet non insegna niente.
**Perché non è già fatta**: il file ha tre righe. Ne servono un paio di
settimane, e soprattutto **il primo peggioramento vero**.
**Attenzione quando si scrive il tool**: le due righe del 09/09 fra le 10:25 e
le 10:32 sono un doppione dell'ora 10, scritto prima che la `v69` leggesse
l'ultima ora dalla card. Tenere l'ultima riga di ciascuna ora.

### 43. Il cutoff di fine scarica sul nodo a batteria
**Cosa**: fermare il nodo (o allungare il sonno) sotto una tensione di
sicurezza, invece di scaricare la cella fino all'intervento della sua
protezione.
**Perché qui**: la 18650 è **nuda** — il caricatore della XIAO gestisce la
carica, ma la protezione da sovrascarica dipende dalla cella, non dalla
scheda. E una Li-ion portata sotto i 2,5 V non torna più quella di prima.
**Perché non è già fatta**: la soglia va scelta sui dati, non su un manuale.
Con qualche settimana di letture si vedrà a che tensione il nodo comincia a
perdere consegne — cosa che era già stata sospettata durante il guasto di fine
agosto e che allora **non era misurabile**, perché `battery_mv` era 0.
**Costo**: basso nel firmware; la parte difficile è il numero.

### 44. Backoff della rete di sicurezza sul nodo a batteria
**Cosa**: dopo il primo rientro di sicurezza (5 risvegli muti → riavvio → 5
minuti di WiFi acceso), **raddoppiare la soglia** dei risvegli muti — 5, 10,
20, 40 (tetto) — e tornare a 5 alla prima consegna riuscita. In più:
**chiudere la finestra di veglia dopo ~60 s se l'AP non si associa**, perché
senza rete nessuno potrà aprire la pagina e quei cinque minuti sono radio
accesa per niente.
**Perché qui**: con l'hub irraggiungibile il nodo rifà il rientro ogni ~30
minuti per sempre. Sono **48 vegliate al giorno × ~7 mAh = ~336 mAh/giorno**
contro i ~17 del funzionamento normale: **venti volte il consumo**, cioè una
cella che da sei settimane passa a **tre giorni**. E il sintomo non somiglia
alla causa — si torna a casa, si trova il nodo morto e la batteria a zero, e
si sospetta la cella mentre era sana: la colpa era dell'hub spento.
**Nota**: la rete di sicurezza in sé **serve** e non va toccata (un nodo che
dorme non risponde all'OTA, quindi deve esistere un modo di farsi trovare):
quello che manca è solo il «ho già provato dieci volte». Il precedente interno
è `cielo.cpp`, che per Open-Meteo raddoppia già l'attesa 5→10→20 min dopo tre
errori di fila, con la stessa motivazione scritta lì: *un'interruzione vera
dura ore, non minuti*.
**Serve anche un contatore esposto** (quante vegliate di sicurezza) in
`/api/stato`: oggi il fenomeno si vedrebbe solo come `boot_count` che sale e
batteria che scende, cioè come due sintomi che nessuno collega.
**Si prova** spegnendo l'hub, o con `GET /api/comando?c=prova-canale` che
fabbrica già il caso del canale sbagliato.
**Costo**: basso (~40 righe in `MeteoNode_C3.ino`, più la riga in `/api/stato`).

### 45. L'ora senza internet — e con lei la registrazione (RTC, NVS, browser)
**Cosa**: dare all'hub una fonte d'ora che non sia NTP. Tre pezzi indipendenti,
in ordine di costo: **(a)** l'ora salvata in NVS ogni ~10 min, per non
ripartire dal build-time dopo un OTA o un riavvio; **(b)** `POST /api/ora` con
l'**epoch UTC**, che la dashboard manda da sé quando `ora_fonte != NTP` (il
telefono ha l'ora giusta dalla rete cellulare anche se casa è senza linea),
più due campi manuali in `/pannello` visibili **solo** in quel caso;
**(c)** un **DS3231** su I2C — `D4/D5` (GPIO5/6) sono liberi e il `.ino` lo
dichiara già —, ~3 €, deriva ~1 min/anno, batteria tampone per anni.
**Perché qui**: la comunicazione nodi↔hub è già indipendente da internet
(ESP-NOW è radio diretta, niente router e niente IP), ma **la registrazione
no**. Senza NTP l'hub non si ferma: dopo la finestra di grazia di 5 minuti
scrive comunque, con l'ora stimata dal **build-time** — cioè dati veri in un
file datato il giorno in cui è stato compilato il firmware, e un salto
dell'orologio quando l'NTP arriva. E restano spenti **riepiloghi giornalieri**
(quindi tara della marea e pagina analisi) e **ore di silenzio** del pannello,
che chiedono tutti `rtctime_isSynced()`. Caso cattivo reale: blackout, torna
la corrente ma non la linea.
**Le tre cose da non sbagliare**: l'ora viaggia come **epoch UTC** e mai come
stringa locale (il fuso qui è già costato la marea anticipata di un'ora, `v65`);
serve una **gerarchia delle fonti** — `NTP > RTC > MANUALE/BROWSER > STIMA` —
dove una fonte **non sovrascrive mai una migliore** (un telefono con l'ora
sbagliata non deve spostare un orologio sincronizzato), l'ora manuale **si
scrive nell'RTC** o al riavvio si perde proprio ciò per cui l'RTC esiste, e al
ritorno dell'NTP si **ritara l'RTC** se differisce di oltre un paio di secondi;
**validare l'epoch** rifiutando qualunque valore anteriore al build-time o
oltre ~10 anni avanti, o un POST sbagliato porta la scheda nel 1970 e i CSV si
chiamano `1970-01-01.csv`.
**Da aggiungere**: i valori `RTC` e `BROWSER` alla colonna `fonte_ora` (che
esiste già e vale `NTP`/`STIMA`), lo sblocco dei riepiloghi quando l'ora è
*attendibile* e non solo *NTP*, e una riga nel diario ad ogni salto
dell'orologio — un salto è precisamente ciò che rende incomprensibili i dati a
posteriori.
**Da decidere a parte**: che fare delle righe già scritte con ora `STIMA`. Oggi
restano dove sono, marcate; l'alternativa più pulita (mandarle in quarantena
invece di scriverle nel giorno sbagliato) è un cambiamento più profondo.
**Costo**: basso per (a) e (b), che si possono fare **subito e senza
hardware**; medio per (c) — tocca l'hardware, ma è l'unico pezzo che non ha
bisogno né di internet né di una persona.

### 0. Togliere la marea barometrica dalla previsione — FATTA (`v63`-`v66`)

**Fatta il 2026-09-08/09, e non come era scritto qui sotto**: la tabella non è
una costante incollata nel firmware ma la **tara la scheda** ogni notte, sui
soli giorni completi e quieti, ed è indicizzata in **ora UTC** perché la marea
segue il sole e l'ora legale la sfaserebbe di un'ora due volte l'anno. Per
strada sono usciti due difetti che nessun numero esposto mostrava — l'offset
del fuso ricavato da `mktime` (`v65`) e il giorno del cambio ora (`v66`) — e la
cura per entrambi è stata **esporre i 24 valori** (`v64`), non ragionarci
sopra. Il giudizio sul guadagno resta da rifare a fine settembre.

**Terzo difetto, `v76` (2026-09-17)**: la taratura toglieva la media del
giorno ma non la **pendenza**, e i giorni in discesa lasciavano nella tabella
un gradino a mezzanotte locale (+0,73 hPa fra le 21 e le 22 UTC); in più ogni
data entrava una volta per nodo. Ora si toglie la retta fra primo e ultimo
campione e una data entra una volta sola. Visto, anche questo, **solo dai 24
valori**; provato prima con `tools/marea_simula.py`, che rifà la taratura sui
CSV e aveva dato la tabella della scheda identica. Residuo ciclico del Δ3h da
0,41 a 0,12 hPa, previsione +1,6/+2,1 punti sulle due settimane di dati.

Il testo originale, per il perché lungo:

**Misurato l'8 settembre 2026 con `tools/previsione_verifica.py`: la previsione
non ha praticamente potere predittivo.** Azzecca il segno di cio' che la
pressione fa nelle 6 ore dopo il 31,5% delle volte, contro il 28,3% di «dico
sempre stabile»: +3 punti. E le medie condizionate sono **mescolate** — quando
dice «discesa» la pressione sale di +0,25 hPa, quando dice «salita lenta» scende
di −0,18. Le frasi non stanno distinguendo niente.

La causa non e' l'algoritmo ma il segnale: la **marea barometrica**, cioe' il
ciclo giornaliero della pressione, che e' astronomico e non meteorologico. Qui
misura **1,51 hPa da picco a picco** (massimi alle 10 e alle 23, minimi alle
17-18 e alle 5: la S2 da manuale). Le soglie di `forecast.h` partono da
0,5 hPa/3h, quindi **la marea da sola le attraversa due volte al giorno**.

**La correzione**: sottrarre il ciclo giornaliero prima di calcolare il delta a
3 ore. Sono ~10 righe in `forecast.h`, che resta header-only e puro, piu' una
tabella di 24 valori che `previsione_verifica.py --marea` stampa gia' pronta.
Misurato a parita' di bersaglio, il guadagno sulla base passa da **+3,1 a +10,4
punti**: il potere predittivo triplica.

**Perche' non e' gia' fatta**: la tabella e' una costante di TARATURA, non una
legge fisica. La fase e' astronomica e non si sposta, ma l'ampiezza dipende
dalla stagione, e 13 giorni di settembre quieto sono un campione magro — dentro
c'e' ancora rumore sinottico. **Si tara su un mese di dati, cioe' dal
2026-09-27** (la registrazione parte dal 27/08), e meglio ancora dopo il primo
peggioramento vero, che nel campione di oggi manca del tutto.

Due accorgimenti quando si fa, perche' una costante che invecchia in silenzio e'
il difetto gia' pagato con i default NVS:
- **la data della taratura va esposta** (in `/api/stato`), o fra sei mesi
  nessuno sapra' se vale ancora;
- si **ricalcola con un comando**, non a mente: `--marea` e' li'.

**Scartato per strada, misurato**: passare a Zambretti. La sua banda morta di
+-1,6 hPa/3h sembrava scavalcare la marea per costruzione; invece peggiora
(-0,2 punti contro i +3,2 della nostra a +-0,5), e peggiora **anche sulla
pressione de-mareata**, dove la marea non c'e' piu'. Non stava scavalcando il
disturbo: stava cancellando il segnale. Vedi `--bande`.

### 1. Min/max del giorno per nodo### 1. Min/max del giorno per nodo — FATTA IN PARTE il 2026-08-31 (`v23`-`v25`)
**Fatto**: minimo e massimo di temperatura **delle ultime 24 ore** (non dalla
mezzanotte) sul pannello, nella pagina dettaglio, letti dall'anello di 48
mezz'ore che già serviva al grafico — quindi a costo zero di memoria.
**Resta da fare**: la finestra *dalla mezzanotte locale*, che è un'altra cosa e
ha l'avvertenza qui sotto; l'umidità; e gli stessi valori in dashboard.

**Cosa** (testo originale): minimo e massimo di temperatura (e umidità) dalla
mezzanotte, per ogni nodo, sul pannello e in dashboard.
**Perché qui**: l'hub riceve ogni lettura e la scrive, ma *"quanto ha fatto
oggi"* non esiste da nessuna parte — per saperlo bisogna scaricare un CSV. È il
dato che si guarda più spesso e l'unico che non c'è.
**Costo**: basso. Due campi in `RemoteNode`, azzerati al cambio di giorno.
**Dipendenze**: nessuna.
**Attenzione**: azzerare a mezzanotte **locale**, non UTC, e solo quando
l'orario è sincronizzato — altrimenti al primo boot senza NTP si registra un
minimo dell'anno 1970.

### 2. Riconoscere un sensore bloccato
**Cosa**: se un nodo manda lo stesso valore identico per N letture consecutive,
segnalarlo come **fermo** — stato diverso da *muto*.
**Perché qui**: oggi un nodo è considerato vivo se trasmette. Ma un AHT20 che
si inchioda continua a trasmettere quel valore per sempre, e da fuori sembra
perfettamente sano: è un guasto reale che **nessuna diagnostica attuale vede**.
La rete sa già dire "non parla"; non sa dire "parla ma non misura".
**Costo**: basso. Il confronto sta dove i valori arrivano già (`remote_nodes`).
**Dipendenze**: nessuna.
**Attenzione**: la soglia va scelta sul rumore vero del sensore. Un AHT20 in
una stanza chiusa di notte può davvero dare lo stesso decimo per parecchie
letture: guardare i CSV prima di fissare N, o si crea un allarme falso
ricorrente — che è peggio di nessun allarme.

### 3. Aggregati giornalieri su card — FATTA (hub `v50`-`v51`, 2026-09-04)
**Cosa**: `/nodi/<NOME>/riepilogo.csv`, una riga per giorno: min, max, media,
numero di campioni, buchi.
**Perché qui**: oggi ogni vista storica deve leggere i CSV interi. È il motivo
per cui il seeding legge solo la coda e il grafico si ferma a 24 h. Con gli
aggregati diventano possibili "l'ultimo mese" e "l'anno" a costo quasi zero.
**Costo**: medio. Sblocca le feature storiche future ed è il prerequisito
naturale della 8.
**Dipendenze**: nessuna.
**Attenzione**: la riga del giorno si chiude **alla rotazione del CSV**, non a
mezzanotte in punto — un riavvio a cavallo della mezzanotte non deve lasciare
un giorno senza riga né una riga scritta due volte.
**Nota**: è la stessa idea del "rollup giornaliero" già concordato per
`EnvNode_C3` il 2026-08-09 e mai fatto (vedi voce 12): se si fa qui, conviene
farla lì con lo stesso formato.

**Fatta il 2026-09-04**, con due scoperte che il piano non prevedeva: la
cadenza va dedotta **dal giorno stesso** (il nodo a muro è passato da 60 a
300 s il 26/08, e usare quella di oggi darebbe completezze del 497 %), e la
colonna della completezza ha ripagato subito — il 31/08 sta al **75,4 %** e il
27/08 al 24,6 %, giorni il cui minimo sembrava affidabile quanto gli altri.
Chiude anche la voce 28. Il racconto sta in `docs/Stazione-Meteo.md`.

### 4. Backup e ripristino della configurazione
**Cosa**: un JSON scaricabile con pagine, registro nodi, messaggio attivo e
altitudine; e la strada inversa per ricaricarlo.
**Perché qui**: tutta la configurazione vive in NVS. Se si azzera — o la scheda
si guasta e va sostituita — quel lavoro è perso e va rifatto a mano voce per
voce. Oggi non esiste **nessun** modo di portarlo via.
**Costo**: basso.
**Dipendenze**: nessuna.
**Attenzione**: il ripristino deve rifiutare un file di una versione di blob
diversa invece di scriverlo a caso; e i MAC dei nodi vanno rimessi anche nel
driver (`Link_Hub_AddPeer`), non solo nel registro.

### 5. Alba e tramonto calcolati a bordo
**Cosa**: l'ora di alba e tramonto sul pannello, calcolata con la formula NOAA.
**Perché qui**: su un display che si guarda passando, "quanta luce resta" è
l'informazione giusta. E **non serve rete**: bastano latitudine, longitudine e
la data che l'hub ha già.
**Costo**: basso. ~50 righe, header-only e puro come `forecast.h`.
**Dipendenze**: nessuna. Una latitudine/longitudine da mettere in NVS accanto
all'altitudine, che è già lì.
**In più**: la stessa formula permetterebbe di legare le "ore di silenzio" del
pannello al buio vero invece che a un orario fisso.

### 6. QR code sul pannello per la dashboard
**Cosa**: un QR nell'angolo di una pagina, che apre la dashboard dell'hub.
**Perché qui**: gli IP sono DHCP e si spostano, `.local` **non risolve** dal PC
Windows di casa (annotato da tempo), e ogni volta si finisce a cercare
l'indirizzo. Il pannello è già in bianco e nero: un QR è esattamente ciò che sa
disegnare meglio.
**Costo**: medio-basso. Serve la libreria `QRCode` di ricmoo (~10 kB di flash,
è nel Library Manager e non dipende da nessun display: produce la matrice, il
disegno lo fa il nostro codice come per le icone).
**Dipendenze**: nessuna.
**Attenzione**: va rigenerato quando l'IP cambia, non solo al boot.

**Misure fatte il 2026-08-31** — servono a decidere *dove* può stare, ed è la
parte che rende la voce pronta da pescare:

- `http://192.168.1.73/` sono 20 byte → QR **versione 2, 25×25 moduli**. Sotto
  non si scende: togliendo `http://` molti telefoni non aprono più il browser.
- il pannello è 400 px su ~85 mm, cioè **4,7 px/mm**. Quindi:

  | px per modulo | lato del QR | modulo fisico | si legge |
  |---|---|---|---|
  | 2 | 58 px | 0,42 mm | al limite, da ~10 cm |
  | 3 | 87 px | 0,64 mm | comodo, da 20-30 cm |
  | 5 | 137 px | 1,06 mm | da mezzo metro |

- **nella pagina nodi non ci sta comodo**: con due nodi ogni blocco è alto 114
  px e ne usa 90, quindi restano 24 px sotto il trend e una fascia libera alta
  44 nella metà destra. Ci entra solo la versione da 58 px, che è quella al
  limite; per una da 87 bisogna togliere spazio ai dati.

**Le tre strade, valutate il 2026-08-31 e non scelte** (l'utente ha preferito
rimandare):

1. **pagina INFO dedicata** — QR da 137 px più IP, nome e versione. Non toglie
   un pixel ai dati, si aggiunge e ruota come le altre pagine, e il QR si legge
   da mezzo metro. È la strada coerente con la regola già scritta altrove: su
   e-ink il tempo è la dimensione in più.
2. **piccolo nel piede della pagina nodi** — il piede cresce da 30 a ~64 px e i
   nodi perdono 34 px di altezza. Sempre presente, ma da inquadrare da vicino.
3. **in fondo alla pagina dettaglio** — lì lo spazio per un QR da 87 px c'è già,
   ma si vede solo quando quella pagina è in mostra.

### 7. La previsione vera accanto alla tua — FATTA A METÀ (`v67`-`v69`)

**C'è la previsione** (Open-Meteo in HTTP, icona sul pannello e sezione nella
dashboard) **e c'è il registro** che mette le due fianco a fianco
(`/cielo/AAAA-MM.csv`). Manca la parte per cui la voce esisteva: il
**giudizio**, cioè leggere quel registro e dire con un numero quanto vale la
regola di casa. È la voce 42, e aspetta qualche settimana di righe.

Il testo originale:
**Cosa**: previsione a 3 giorni da Open-Meteo su una pagina del pannello.
**Perché qui**: la parte interessante **non** è mostrarla. È che questo progetto
ha già una previsione — quella barometrica di `forecast.h` — e nessuno sa
quanto ci prenda. Registrando le due e confrontandole con quello che è poi
successo, *"la mia regola empirica vale qualcosa?"* diventa una domanda con una
risposta numerica. È la feature più interessante dell'elenco, ed è l'unica che
produce un dato che oggi non esiste.
**Costo**: medio.
**Dipendenze**: Open-Meteo (HTTP, nessuna chiave, 450 B).
**Attenzione**: leggi la nota sulle dipendenze esterne in fondo. La pagina deve
dire "non raggiungibile" invece di mostrare dati vecchi come se fossero freschi.

### 8. Notifica push quando qualcosa non va
**Cosa**: l'hub manda una riga al telefono (ntfy.sh) quando un nodo tace, la
card rifiuta righe, o `/api/salute` passa a *guasto*.
**Perché qui**: `/api/salute` sa già dire tutto — ma **solo a chi va a
guardare**. Il buco di dati del 24/08 è stato trovato giorni dopo, a mano. Una
diagnostica che richiede una persona non scatta quasi mai.
**Costo**: basso.
**Dipendenze**: ntfy.sh (nessun account). **Da verificare che l'invio funzioni
in HTTP semplice**: sulla root risponde 302, il che potrebbe voler dire
redirect a HTTPS.
**Attenzione**: mettere un tetto agli invii (uno per evento, non uno per giro
di `loop()`), o un nodo muto genera una notifica ogni cinque secondi.

### 9. Qualità dell'aria della zona
**Cosa**: PM2.5 e PM10 come pagina del pannello.
**Perché qui**: d'inverno in pianura è un dato che si guarda davvero.
**Costo**: basso **una volta fatta la 7** — stesso codice, altro URL.
**Dipendenze**: Open-Meteo air quality (HTTP, nessuna chiave, 349 B).

### 10. Pubblicare i dati su MQTT / Home Assistant
**Cosa**: l'hub pubblica le letture dei nodi su un broker MQTT, con discovery
per Home Assistant.
**Perché qui**: è la voce che **cambia di più cosa può fare la stazione**. I
nodi diventano entità della casa: storico lungo, automazioni, allarmi, grafici,
senza scrivere altro firmware. L'hub resta la fonte, HA diventa il posto dove i
dati vivono a lungo.
**Costo**: medio.
**Dipendenze**: un broker in casa (Mosquitto o quello di HA) e una libreria
MQTT — sarebbe la **prima dipendenza esterna del repo** oltre a quelle dei
sensori, contro la convenzione "tutto core o bundled".
**Attenzione**: MQTT non deve poter bloccare `loop()`. E resta vero che senza
broker la stazione deve funzionare identica: è un'uscita in più, non un pezzo
del percorso principale.

---

## Da fare — dall'analisi del codice del 2026-09-02

Una lettura sistematica di `MeteoHub_S3` `v43`, `MeteoNode_C3` `v15` e
`EspNowLink`, partendo dal codice invece che dalle idee. Il ragionamento esteso,
con i conti, le prove e le avvertenze, sta in **`docs/Proposte-2026-09-02.md`**:
qui, come da regola di questo taccuino, resta una riga per voce.

**Sei difetti trovati nel codice** (Parte 1 del documento). Non sono feature,
e tre di loro falsano numeri su cui poggerebbero le voci statistiche:

### 17. La cadenza appresa si inquina con i pacchetti persi — FATTA (`v44`)
`aggiornaDaLibreria()` impara l'intervallo da qualunque DATA con `seq`
crescente, buchi compresi: un pacchetto perso porta la cadenza da 300 a 375 s e
ci vogliono ~8 pacchetti per rientrare. Trascina con sé `sogliaMuto` (+3 min sul
rilevamento di un nodo morto), `nodoInRitardo()` e la cadenza dei refresh.
**Costo**: bassissimo. **Da fare prima di qualunque statistica.**

### 18. L'hub non misura il proprio tempo di giro — FATTA (`v45`)
`loop_max_ms`/`loop_max_dove`/`loop_lenti` esistono su `EnvNode_C3` (spenta) e
non sull'hub, che è la scheda che blocca davvero (2630 ms per refresh, 20 s di
budget d'invio, decine di secondi di OTA). Oggi sa dire *che è ripartito*, non
*che è rimasto fermo*. **Costo**: basso, il codice si copia.

### 19. Il watchdog non è armato — FATTA (hub `v45`-`v46`, nodo `v16`)
`app_reset_reason()` traduce tre cause di watchdog, ma né hub né nodo chiamano
`esp_task_wdt_add()`. Un `loop()` piantato lascia un pannello e-ink perfetto e
bistabile con dei numeri non più veri, e toglie insieme a sé tutta la
diagnostica. **Costo**: bassissimo. Timeout proposto 60 s (sopra i 2,6 s del
refresh e i ~30 s del caso peggiore di invio), watchdog sospeso durante l'OTA.

### 20. Il driver tiene UN dato per nodo: un `loop()` fermo perde letture
E le **addebita alla radio**, perché il buco nel `seq` finisce in `persi`. È lo
stesso guasto del 2026-08-24 su `EnvNode_C3` (456 s fermo, sette pacchetti
persi). Serve una coda FIFO in `EspNowLink` (12 slot = 564 byte) più un
contatore di traboccamento — *una coda che trabocca in silenzio è peggio del
difetto che risolve*. **Costo**: medio, tocca la libreria condivisa.

### 21. Due indicizzazioni fragili — FATTA (`v44`)
`s_ritardoDa[]` nello sketch è indicizzato per posizione e non viene compattato
da `remote_forget()` (il modulo compatta i suoi array paralleli, questo no); e
`r->persi += (seq - prec - 1)` non ha tetto, quindi un `seq` sporco dalla RTC
memory può inventare milioni di pacchetti persi in modo permanente.
**Costo**: bassissimo per entrambi.

### 40. Dopo un blackout l'hub puo' sparire per secondi mandando i WELCOME — FATTA (`v44`)
*(e' il sesto difetto del gruppo 17-21: il numero e' in coda perche' e' stato
trovato dopo, rileggendo `link_hub.cpp` per intero.)*
`Link_Hub_Poll()` manda un WELCOME **per ogni** peer in attesa nello stesso giro,
e `sendReliable()` blocca fino a ~1 s l'uno: con otto nodi che si riavviano
insieme — cioe' esattamente cosa succede a un blackout — il `loop()` puo'
restare fermo **otto secondi**, proprio mentre tutti i nodi trasmettono. E un
nodo irraggiungibile fa pagare quel secondo **ad ogni giro**, finche' non torna.
**Correzione**: un WELCOME per giro **e a turno**. Il solo `break` non basta e
peggiora le cose — il flag si pulisce solo se l'invio riesce, quindi ripartendo
sempre da zero un nodo spento a meta' associazione si prenderebbe l'unico invio
di ogni giro e **affamerebbe tutti gli altri**. Con il turno non ritarda niente:
i nodi ripetono l'HELLO ogni 2 s e il loop gira migliaia di volte in quel tempo.
**Costo**: una riga. Oggi il blocco **non e' osservabile**: non lascia traccia
in nessun contatore (serve la voce 18).

---

**Le proposte vere**, in ordine di valore (22-36 riguardano l'hub, **37-39 il
nodo**). Dettaglio, conti e prove nel documento; qui il titolo e il perché in
una riga.

### 22. La striscia del verdetto — progettata il 2026-08-21 e mai fatta
«Conviene aprire le finestre?» sul pannello, dal confronto fra **umidità
assoluta** dentro e fuori — la funzione è già in `meteo_calc.h`, scritta per
questo. Manca solo un attributo per nodo (dentro/fuori) da mettere in **due
chiavi NVS separate**, mai allargando il blob del registro (trappola di
`PAGES_MAX`). **Costo**: basso. È la funzione che il piano chiamava *«l'unica
informazione per cui il progetto esiste»* e che non è mai stata costruita.
**La soglia va applicata con ISTERESI, non come banda secca**: misurato con
`tools/analisi.py`, con la banda allargarla da 0 a 0,3 g/m³ porta i cambi da
10,9 a **26,4 al giorno** (attraversare la zona neutra ne costa due), con
l'isteresi a **2,9**. Stessa scelta già fatta in `forecast.h`.

### 23. Il diario degli eventi su card — FATTA (`v45`)
`/eventi/AAAA-MM.csv`: boot, sync NTP, nodo muto, nodo che torna, errori card,
OTA, pairing. Una riga **per transizione**, mai per campione. Tre indagini
raccontate in `docs/Stazione-Meteo.md` sono state, in sostanza, la ricostruzione
a mano di questo diario. **Costo**: basso, `sd_log_refresh()` si copia.

### 24. `LINK_MSG_STATUS`: il nodo si racconta senza essere toccato
Oggi un nodo che dorme è ispezionabile solo con un power-cycle, che **azzera in
RTC memory proprio lo stato che si voleva guardare**. Un messaggio di stato ogni
12 risvegli (fw, `boot_count`, risvegli, `scan_ok`, canale, intervallo, errori)
costa **+0,5 %** di carica. Compatibile per costruzione: `link_parse_message()`
rifiuta le lunghezze diverse, quindi i firmware vecchi lo ignorano.

### 25. L'ascolto durante l'associazione — FATTA (`v45`)
Oggi, se un nodo non si associa, l'hub non mostra **nulla**. `hub_on_new_peer()`
riceve già `esp_now_recv_info_t` — **con l'RSSI** — e scarta in silenzio due
volte. Un anello di sei voci (MAC, RSSI, motivo dello scarto) permette di dire
*«un nodo sconosciuto sta cercando un hub, RSSI −62, 8 s fa: apri
l'associazione»*. **Costo**: basso.

### 26. `/api/rev`: il polling smette di rifare lavoro che non è cambiato
La dashboard chiede ~1,6 kB ogni 5 s (~1,15 MB/h) mentre il contenuto vero
cambia 24 volte l'ora. Un endpoint da ~90 byte con dei contatori di revisione
taglia circa un decimo dei byte e della CPU. È `firmaValori()` applicata al lato
web. **Costo**: basso. Con fallback per la dashboard vecchia sulla card.

### 27. Il pannello sa più cose della dashboard
Min/max 24 h, rugiada, umidità assoluta e humidex sono disegnati sul vetro e non
escono da `/api/nodi`; `remote_temp_history()` (48 mezz'ore, 96 byte in RAM) non
ha nessun endpoint, e per lo stesso grafico la dashboard scarica il CSV intero.
**Costo**: basso. Chiude la parte «resta da fare» della voce 1.

### 28. La completezza del dato, accanto a ogni aggregato — FATTA (con la voce 3)
`campioni / attesi`. Un minimo calcolato sul 40 % dei campioni ha lo stesso
aspetto di un minimo vero. Dipende dalla voce 17, o la completezza esce sopra il
100 %. **Costo**: basso. **Prerequisito di tutte le statistiche.**

### 29. Gradi giorno (HDD/CDD)
Due colonne nel riepilogo giornaliero (voce 3) e una card in dashboard.
Rispondono all'unica domanda energetica che ci si pone in casa e che oggi non ha
risposta. Base 18 °C (internazionale) o 20 °C (DPR 412/93): **una sola, e
dichiarata**. **Costo**: bassissimo dopo la voce 3.

### 30. Dare un voto alla propria previsione, senza internet
Confrontare la tendenza a 3 h con la **persistenza** («fra tre ore sarà come
adesso»), che è il riferimento con cui si giudica ogni previsione. Risponde alla
stessa domanda della voce 7 — *«la mia regola empirica vale qualcosa?»* — senza
la dipendenza esterna, e può dare la risposta scomoda, che sarebbe un ottimo
risultato. **Si può provare sui CSV già raccolti prima di scrivere una riga.**

### 31. «Il giorno prima, in una pagina» + i record della stazione
Una pagina del pannello che si disegna **una volta al giorno** all'uscita dalle
ore di silenzio (un refresh su 287, cioè lo 0,3 %) — l'uso più adatto che
esista per un display bistabile — e il confronto con lo storico: *«il 2
settembre più caldo da quando misuro»*. Entrambe gratis dopo la voce 3. I record
si **ricalcolano** dal riepilogo, mai accumulati in NVS.

### 32. Il sensore fermo si riconosce meglio guardando le tre grandezze insieme
Variante della voce 2: che T, RH **e** P restino identiche contemporaneamente
non è meteorologia — sono due sensori diversi sullo stesso bus I2C. Quasi nessun
falso positivo, e il caso «lettura fallita» è già distinto perché il nodo
trasmette NAN.

### 33. `tools/analisi.py` — FATTA il 2026-09-02
Zero rischio, zero firmware, e **risponde alle tarature** delle voci 22, 30 e
32 prima di costruirle (è ciò che ha già fatto `refresh_simula.py`). Con i dati
già sulla card si ricavano: la **costante di tempo termica della casa**, se il
**sole batte sul sensore esterno** (tutte le massime estive sarebbero sbagliate,
e nessuna diagnostica attuale lo vedrebbe), il **conteggio degli arieggiamenti**
(che è anche la controprova della voce 22) e **gli orari del riscaldamento**.
**Resta da fare**: girarlo sui CSV veri dell'hub — finora ha girato solo su dati
sintetici. Ha già prodotto due risultati: l'isteresi della voce 22, e la scoperta
che il metodo ovvio per la costante di tempo sbaglia dell'**87 %** in modo
silenzioso (37 h dove il vero era 20). Per quello ha un'**autoprova**
(`--autoprova`) che genera dati con verità note e verifica che gli stimatori le
ritrovino: *una verifica che non gira mai non si sa se funziona.*

### 34. Il piede di navigazione va generato dalla tabella delle rotte
Sette copie da tenere allineate a mano, dichiarate come debito in `CLAUDE.md`.
Un `/nav.js` generato da `ROTTE[]` fa comparire una pagina nel menu **perché è
stata registrata** — la stessa disciplina di `/api/elenco`. Il piede statico
resta come rete, o si sposterebbe il punto di rottura invece di toglierlo.

### 35. Le pagine dettaglio si legano al nome del nodo, che può cambiare — FATTA (hub `v99`)
Rinominare un nodo fa scrivere al pannello «NODO NON IN ELENCO» con una
spiegazione falsa. `param` è `char[24]`: un MAC testuale (17+1) **ci sta**, il
blob NVS non va toccato. In alternativa una `remote_on_rename()`, che serve
comunque alla voce 13. **Dal 2026-10-11** il rinomina dall'hub (voce 11) deve
aggiornare queste pagine nello stesso istante in cui sposta la cartella.
**FATTA il 2026-12-13** con `remote_on_rename()` → `pages_rinomina_nodo()`,
per qualunque rinomina, anche quella fatta dalla pagina del nodo.

### 36. Prima dei COMMAND, la numerazione anti-doppione
Nota da fissare *prima* di scrivere la voce 11: un comando accettato senza
autenticazione può mettere a dormire un nodo per un'ora, e la via di recupero è
andarci di persona. Un contatore monotono in NVS sul nodo copre il caso facile
(rigiocare un comando) a un centesimo del costo della cifratura — che comunque
non protegge l'HELLO, perché il broadcast ESP-NOW non si può cifrare. E
«dimentica nodo» dovrebbe accodare una **dissociazione**, o il nodo resta
convinto di essere associato (oggi serve un power-cycle).
**Dal 2026-10-11 entrambe le cose sono dentro la voce 11**: la revisione è il
`seq` del COMMAND, salvata in NVS sul nodo, e *dissociati* è uno dei flag.
**FATTA il 2026-12-12** (hub `v95`, nodo `v26`): il Dimentica accoda la
dissociazione e toglie il nodo solo quando conferma (Fase 7).

### 37. La pagina del nodo promette uno storico che a sonno acceso non arriva
Con il deep sleep la RAM si azzera 288 volte al giorno, quindi i tre grafici a
24 h del nodo restano vuoti per costruzione e il trend resta `TREND_IGNOTO` per
sempre — ma la pagina scrive *«raccolgo dati: servono tre ore di storico»*, che
è una promessa falsa, e la nota sotto i grafici elenca «riavvio o stacco della
batteria» dimenticando il risveglio, che è il caso **normale**. Stessa cosa per
i min/max, che a sonno acceso valgono quanto la lettura corrente e hanno
l'aspetto di una giornata senza escursione. La previsione vera **c'è già e sta
sull'hub**: la pagina deve dirlo. **Costo**: bassissimo. Il ragionamento era già
scritto per intero in `remote_nodes.h` — è stato applicato all'hub e non alla
pagina del nodo.

### 38. Il watchdog sul nodo vale più che sull'hub — FATTA (`v16`)
Un hub bloccato perde dati; un nodo bloccato **non si riaddormenta** e svuota
una cella da 1500 mAh in **~21 ore** (WiFi acceso, ~70 mA) contro i mesi che
dovrebbe durare. E la rete di sicurezza non aiuta, perché sta *dentro* il
percorso del sonno: si esegue solo se il codice sta girando, che è proprio ciò
che non succede. Due timeout diversi: 60 s nella finestra di veglia (con l'OTA che lo
**alimenta** invece di sospenderlo, cosi' resta armato anche li') e **20 s** nel
ciclo di risveglio — non i 10 previsti: il caso peggiore legittimo di un
risveglio e' ~9 s (4 s di pairing + 2,6 s di ricerca del canale + misura e
invio), e dieci ci passerebbero dentro. **Da
disarmare prima di `esp_deep_sleep_start()`.** È la voce col miglior rapporto
valore/costo dell'analisi.

### 39. Il verdetto delle finestre non si fa sul nodo — FATTA (solo commento)
`MeteoNode_C3.ino` prevede un `ventilation.h` **sul nodo** che ragioni di
umidità assoluta. La grandezza è quella giusta, il posto no: il verdetto è un
confronto **fra due nodi**, e un nodo vede solo sé stesso. Stessa ragione per
cui il trend barometrico è finito sull'hub. Correggere il commento, o qualcuno
ripartirà dalla parte sbagliata. **Costo**: zero.

---

## Da fare — idee più vecchie, raccolte da altri documenti

### 11. Configurare i nodi dall'hub (era "Fase 7" del piano, 2026-08-24)
**Cosa**: si imposta la cadenza di un nodo dalla UI dell'hub, e il nodo la
riceve **al suo prossimo risveglio**.
**Perché qui**: oggi per cambiare quel numero bisogna staccare la batteria,
aspettare la finestra di veglia e usare la pagina del nodo — cioè l'unica cosa
che il deep sleep rende difficile è proprio configurarlo.
**Stato**: **in corso dal 2026-12-12.** Passi 1-4 fatti (hub `v94`, nodo a
muro `v24`): l'hub tiene la configurazione per nodo, il nodo la chiede e la
applica — intervallo, N, sonno, soglia di batteria, riavvia; dalla sera
stessa (hub `v95`, nodo `v26`) anche **azzera contatori** e **dissociati**.
Provati sul nodo a muro; in sonno provata la richiesta sul nodo a batteria
(`v25`); dissociati provato sul nodo a muro. **Credenziali WiFi fatte**
(hub `v96`, nodo `v27`): cifrate, provate sul nodo a muro. **Nome e
altitudine per nodo fatti il 2026-12-13** (hub `v99`, nodo `v28`, passo 5).
Manca l'aggiornamento dei nodi dal manifest (voce 48). Progetto e diario in
`docs/Stazione-Meteo.md`, Fase 7.
**Il meccanismo**: niente finestra fissa. Ogni N risvegli il nodo, dopo il DATA,
manda una **richiesta** (`LINK_MSG_CONFIG_REQ`, tipo nuovo, struct invariata);
l'hub **risponde sempre** con un COMMAND — la configurazione, o *«niente»* — e il
nodo dorme appena l'ha ricevuto. Si paga la latenza dell'hub (~30 ms stimati,
**da misurare per primo**: ~+3 % di carica a richiesta ogni ciclo, ~+1 % ogni
tre) invece dei 300 ms fissi del progetto di agosto (+34 %).
**Cosa si configura**: durata del sonno, N, sveglio/deep sleep (è `s_sleepOn`,
esiste già; sveglio senza limite di tempo ma con una **soglia di batteria** che
lo rimanda a dormire), nome (con spostamento degli storici: voce 13), e le
azioni riavvia, azzera contatori, dissociati (voce 36). **Dal 2026-12-12 anche
le credenziali del WiFi** (per l'impianto da regalare, lontano: senza, un nodo
non si aggiorna più da remoto): messaggio proprio `LINK_MSG_WIFI` perché in un
COMMAND non ci stanno, cifrato AES-GCM con chiave condivisa in `secrets.h`, e
il nodo tiene anche le vecchie per riprovare se le nuove falliscono — dettagli
nella Fase 7, *«Aggiunta del 2026-12-12»*. **Non** l'altitudine:
il nodo manda la pressione alla stazione e la riduzione la fa l'hub, quindi
serve un'altitudine per nodo **sull'hub**, che è un'altra cosa.
**Attenzione**: l'ACK di ESP-NOW **non** può portare la configurazione — è di
livello MAC e dice solo consegnato/non consegnato. E l'hub non può rispondere
dal callback di ricezione: la richiesta va tenuta per peer nella libreria e
prelevata da `remote_loop()`, con un tentativo solo.
**Costo**: medio-alto. Tocca `EspNowLink` (condivisa con tutti i nodi), il
firmware del nodo e la UI dell'hub; sei passi, elencati nella revisione.

### 12. Rollup e decimazione per la web UI di `EnvNode_C3` (2026-08-09)
**Cosa**: (a) una riga per giorno con min/media/max, così lo storico
multi-giorno non fa una lettura di CSV per giorno; (b) `/api/giorno?max=N` che
salta righe lato server, perché su un canvas da 500 px i 1440 punti di una
giornata non si distinguono.
**Stato**: concordate e mai fatte. Oggi quella scheda è **spenta**, quindi la
voce vale solo se torna in servizio — o come formato da riusare per la voce 3.
**Attenzione**: se si fanno, la dashboard va adeguata **con fallback**, perché
deve continuare a funzionare su un nodo che non espone ancora le rotte nuove.

### 13. Spostare la cartella su SD quando un nodo cambia nome — FATTA (hub `v99`, 2026-12-13)
**Cosa**: oggi rinominare un nodo crea una cartella nuova e lo storico vecchio
resta in quella vecchia — visibile solo digitando l'URL a mano.
**Stato**: scelta consapevole, non svista (le cartelle vecchie restano come
archivio). Il codice per farlo sarebbe una callback `remote_on_rename()`
agganciata a `SD.rename()` nel `.ino`.
**Attenzione**: due casi da gestire, ed è il motivo per cui non è stata fatta —
la cartella di destinazione che **esiste già** (nome riciclato: i due storici
andrebbero fusi, non sovrascritti) e la **SD assente** proprio in quel momento,
che lascerebbe il rinominare a metà.
**Aggiornamento 2026-10-11**: diventa parte della voce 11. Con il rinomina
partito dall'hub entrambi i casi hanno una risposta — fusione giorno per giorno,
spostamento in coda in NVS fino al prossimo montaggio — e il momento giusto è
noto: all'arrivo del primo DATA di quel MAC col nome nuovo, **prima** di
loggarlo. Dettagli nella revisione della Fase 7.
**FATTA il 2026-12-13** come scritto qui sopra, solo per le rinomine chieste
dall'hub; provata sul nodo a muro (andata e ritorno). Fusione e coda scritte ma
non ancora provate su hardware.

### 14. Il partitore della batteria (hardware) — FATTA (2026-09-09, nodo `v19`)

**Cablato il 09/09**: 2×1 MΩ + 100 nF su una millefori **in serie al cavo**
della batteria (nessuna giunzione volante da isolare, e il pad BAT+ della XIAO
non si tocca). Rapporto misurato **1,996**; verifica contro il multimetro: nodo
4,03 V, multimetro 4,04 — 10 mV di scarto, nessuna correzione dell'ADC. La
trappola: **con la USB collegata si legge il caricatore, non la cella**.

Il testo originale:
**Cosa**: due resistenze da 1 MΩ su D1/GPIO3 del nodo a batteria, e
`battery_mv` smette di essere 0.
**Perché qui**: è l'unico modo di misurare l'autonomia davvero. Oggi la curva
di scarica si costruisce a mano col multimetro, e sul plateau della LiPo la
tensione non dice quasi niente — da 4,06 V a 3,9 V mancano fra 32 e 39 giorni a
seconda di quale pendenza si usa (la forbice era 8-39 fino al 2026-09-01, quando
48,3 h di lettura ferma a 4,06 V hanno escluso la pendenza del segmento 3: un
limite superiore vale più di un punto in più, perché non dipende dalla
differenza fra due letture da 10 mV di risoluzione).
**Stato**: fermo perché **i componenti non ci sono**. Costo ~1,7 µA, quindi
conviene lasciarlo fisso.

### 15. Anteprima 1:1 del pannello nel browser
**Cosa**: vedere sul telefono esattamente ciò che il pannello sta mostrando.
**Perché non è banale**: in GxEPD2 1.6.9 `_buffer` è `private` e non esiste
`getBuffer()`. Servirebbe disegnare su un `GFXcanvas1` nostro (15 kB di RAM, ci
sono) e spingerlo con `drawImage()` — cioè far passare **tutte** le funzioni di
disegno per un `Adafruit_GFX&` invece che per il `display` globale.
**Stato**: **FATTA il 2026-08-31** (`v22`, commit `b3db893`). Il refactor è
stato quello previsto — ogni disegno passa da una tela `GFXcanvas1` — più due
cose che si sono scoperte solo facendolo: la pagina immagine scriveva **dritta
al controller** con `writeImage()`, saltando il framebuffer di GxEPD2 (quindi
leggerlo non sarebbe bastato comunque), e `drawImage()` dentro il paging
avrebbe dato **due refresh**, il secondo col buffer vuoto: pannello bianco.
Costo misurato: refresh completo 2200 → 2630 ms, orologio invariato.
**Nota**: è tornato utile saperlo il 2026-08-30, quando il grafico è stato
caricato e non c'era modo di verificarne l'aspetto da remoto — il motivo per cui
esiste `temp_campioni`, che dice se i dati ci sono ma non se la curva è bella.

### 16. Grafico anche della pressione (o dell'umidità)
**Cosa**: la pagina grafico oggi mostra solo la temperatura. Il tipo di pagina
ha già un campo `param` inutilizzato: basterebbe usarlo per scegliere la
grandezza.
**Costo**: basso — l'anello della pressione a 3 h esiste già, ma per 24 h ne
servirebbe uno come quello della temperatura.
**Attenzione**: ogni anello in più sono ~100 byte per nodo. Con 8 nodi e tre
grandezze si arriva a 2,4 kB: ancora poco, ma non più trascurabile.

---

## Valutate e scartate

Non si cancellano: se un giorno le premesse cambiano, si vede subito **quale**
premessa era.

| idea | quando | perché no |
|---|---|---|
| **Server web asincrono** (ESPAsyncWebServer) su `EnvNode_C3` | 2026-08-09 | Non risolve il collo di bottiglia: la lentezza è lettura SPI dalla SD più serializzazione, che l'async non accorcia. In più gli handler con I/O andrebbero riscritti, `/update` usa l'API del server sincrono, e sarebbe una dipendenza esterna su una scheda in produzione. |
| **Task FreeRTOS propri** sui C3 | 2026-08-26 | Sui C3 il loop cooperativo resta la scelta giusta. Misurare il tempo di giro **prima** di toccare qualcosa. |
| **Fissare il canale 2,4 GHz nel router** | 2026-08-25 | Toglierebbe all'AP la scelta automatica per risolvere il problema di un solo dispositivo. La strada scelta è stata farlo cercare al nodo (Fase 9), e ha funzionato. |
| **Orologio manuale al posto di NTP** (era "Fase 8") | 2026-08-25 | Senza RTC tamponato l'ora impostata a mano non sopravvive a un distacco di corrente: non toglie una dipendenza, la sposta da internet **a una persona**, che deve essere lì dopo ogni blackout e accorgersene. |
| **Immagine + testo composti a bordo** | 2026-08-28 | Il `.bin` è già retinato: rimpicciolirlo a bordo ricampiona un pattern e produce moiré. La strada giusta è comporre nel browser alla dimensione finale — **fatto** poi in `v12`. |
| **OTA automatico da GitHub** | 2026-08-30 | Una scheda che si aggiorna da sola, senza che tu possa raggiungerla fisicamente se va storta, è un rischio che non vale la comodità. |
| **Ritenzione, decimazione o compressione dei CSV su card** | 2026-09-02 | Conto fatto sul formato vero: 82 byte a riga, 23 kB al giorno per nodo, **66 MB all'anno con otto nodi** su 14,9 GB liberi, cioè **232 anni**. Non c'è nessun problema da risolvere, e una politica di cancellazione aggiungerebbe solo un modo nuovo di perdere dati. Se un giorno servisse decimare sarebbe per **velocità di lettura**, che è un problema diverso con una soluzione diversa (il riepilogo giornaliero). |
| **Server-Sent Events / long polling / WebSocket** per la dashboard | 2026-09-02 | Il `WebServer` del core è **sincrono**: una connessione tenuta aperta dentro un handler blocca `handleClient()`, e con lui OTA, prelievo dei DATA dalla radio e disegno del pannello. Sarebbe il difetto di `streamFile()` reso permanente e per progetto. `/api/rev` (voce 26) ottiene quasi lo stesso risparmio restando su richieste corte. |
| **Un task FreeRTOS per il disegno del pannello**, per non fermare il `loop()` 2,6 s | 2026-09-02 | Pannello e microSD **condividono il bus SPI**, e `CLAUDE.md` avverte già: *«regge perché tutto gira in `loop()`»*. Si comprerebbe un blocco più corto al prezzo di una classe di guasti (corruzione sul bus condiviso) oggi impossibile per costruzione. Il watchdog (voce 19) e la coda dei DATA (voce 20) tolgono le conseguenze **senza** creare il rischio. |
| **Calcolare le grandezze derivate sul nodo** | 2026-09-02 | Contraddice la scelta già motivata in `meteo_calc.h`: il nodo trasmette **misure**, e un errore di formula finirebbe nello storico su card per sempre. Sull'hub si ricalcola ad ogni disegno, e i CSV di ieri bastano a rifare i conti. |
| **Alzare `NODI_VISIBILI` oltre 4** sul pannello | 2026-09-02 | Il limite non è il numero ma il corpo del carattere: da tre nodi in su si passa già al blocco compatto, e a cinque il pannello smetterebbe di leggersi da tre metri — che è la distanza a cui la pagina funziona. Per più nodi ci sono già la pagina dettaglio e la rotazione. |
| **Cifrare ESP-NOW adesso** (PMK + LMK) | 2026-09-02 | Fattibile — una LMK condivisa sta dentro il limite di sei del chip — ma il **broadcast non si può cifrare**, quindi l'HELLO resta in chiaro e la fase scoperta resta scoperta. Ha senso solo insieme ai COMMAND, e anche allora **dopo** la numerazione anti-doppione (voce 36), che copre il caso facile a un centesimo del costo. In più una chiave finita per sbaglio in un commit va cambiata su tutti i nodi: un OTA ciascuno più un power-cycle per quelli a batteria. |
| **Nodo in ascolto a finestra fissa**, con l'hub che rimanda il comando dopo ogni DATA (progetto di agosto della voce 11) | 2026-10-11 | La finestra si paga intera anche quando non c'è niente (quasi sempre), l'hub trasmette a vuoto su nodi che dormono già, e la conferma arriva solo dalla cadenza osservata. Sostituito da *richiesta del nodo + risposta sempre*, che costa la latenza dell'hub invece di un timeout. |
| **Configurare l'altitudine sul nodo** dall'hub | 2026-10-11 | Il nodo manda la pressione alla stazione; il livello del mare lo calcola l'hub con la propria altitudine. Quella del nodo serve solo alla sua pagina. Serve invece un'**altitudine per nodo sull'hub**, che vale anche per i nodi mai aggiornati. |
| **Credenziali WiFi via ESP-NOW** | 2026-10-11 | Viaggerebbero in chiaro (ESP-NOW non è cifrato, voce 36). Per cambiare WiFi: *svegliati* dall'hub, poi pagina del nodo/OTA. |
| **Imporre il canale radio a un nodo** | 2026-10-11 | Lo trova già da solo (`hub_scan_channels()`, Fase 9). Un canale imposto aggiunge solo un modo nuovo di perderlo. |
| **Offset di calibrazione e risparmio automatico come comandi al nodo** | 2026-10-11 | Utili, ma **sull'hub**: l'offset dove arrivano i dati (vale anche per lo storico), il risparmio come decisione dell'hub tradotta in un normale cambio di intervallo. Nessun firmware nuovo. |

---

## Fatte

Solo la riga essenziale: il racconto sta in `docs/Stazione-Meteo.md`.

| feature | quando | dove |
|---|---|---|
| **`/batteria`**: la cella dei nodi in una pagina — adesso, giornata in corso, consumo giorno per giorno, tuffo sotto carico, curva SVG e due stime di autonomia (voce 41) | 2026-09-10 | `MeteoHub_S3` `v75` |
| `/api/nodi/serie` decima anche la **batteria** (`v=3`), e `/api/nodi` esporta le soglie delle tacche | 2026-09-10 | `v75` |
| «percepiti» dei nodi rinominato `humidex`, con il perche' nel codice (voce 44) | 2026-09-10 | `MeteoHub_S3` `v74` |
| Un invio troncato si racconta (file, ora, byte inviati) e allarma solo se si ripete: tre nella stessa ora (voce 45) | 2026-09-10 | `v74` |
| Partitore della batteria cablato e letto (voce 14) | 2026-09-09 | `MeteoNode_C3` `v19` |
| Carica della cella sul pannello, cinque tacche | 2026-09-09 | `MeteoHub_S3` `v71`-`v72` |
| Previsione vera da Open-Meteo, icona e registro del confronto (voce 7, parte 1) | 2026-09-09 | `v67`-`v69` |
| Marea barometrica tarata dalla scheda, in UTC (voce 0) | 2026-09-08/09 | `v63`-`v66` |
| Carica e marea anche nella web UI | 2026-09-09 | `v73` |
| Ricerca automatica del canale ESP-NOW (Fase 9) | 2026-08-27, confermata sul campo il 28 | `MeteoNode_C3` `v12` |
| Pagine del pannello configurabili, messaggi, immagini | 2026-08-28 | `MeteoHub_S3` `v4`-`v11` |
| Testo sopra le foto composto nel browser | 2026-08-30 | `v12`, commit `89698c6` |
| `/pannello` con elenco unico, 16 slot, errori visibili | 2026-08-30 | `v12` |
| `/api/salute` + `reset_reason`/`boot_count` | 2026-08-30 | `v13`, commit `4fb85a1` |
| Pagina grafico 24 h + salute in dashboard | 2026-08-30 | `v14`, commit `2030697` |
| Tre correzioni al grafico viste solo sul pannello | 2026-08-30 | `v15`-`v17` |
| **Pagine dell'interfaccia sostituibili dalla card + `/api` autogenerata** | 2026-08-30 | `v18` |
| Compositore immagini: più font, corpo regolabile, emoji retinate | 2026-08-31 | `v21`, commit `3d82072` |
| **Anteprima 1:1 del pannello** (era la voce 15) + `tools/pannello_png.py` | 2026-08-31 | `v22`, commit `b3db893` |
| Rugiada, humidex, acqua nell'aria, min/max 24 h, Δ3h | 2026-08-31 | `v23`-`v24` |
| Icone sul pannello (con due scartate perché ambigue) | 2026-08-31 | `v24`, commit `07480ee` |
| Pagina **dettaglio** per nodo, e pagina nodi alleggerita | 2026-08-31 | `v25`, commit `c2ba72d` |
| Galleria immagini: pagine, ricerca, miniature, tabella | 2026-08-31 | `v26`-`v27` |
| **Pagina nodi ridisegnata**: barra min/max 24 h, testata leggera, delta al posto della parola | 2026-09-01 | `v38` |
| Piede che si misura invece di stimare, e il falso «muto» dopo ogni riavvio | 2026-09-01 | `v39`-`v40` |
| `tools/larghezza_testo.py`: quanto e' largo un testo prima di disegnarlo | 2026-09-01 | — |
| **Nodo muto dopo un blackout**: peer riallineati alla radio + `espnow_peer_canale` + `prova-riallineo` | 2026-09-01 | `MeteoNode_C3` `v15`, `EspNowLink` |
| `tools/analisi.py` + le sue tarature (isteresi del verdetto, bias del tau) | 2026-09-02 | — |
| **Blocco A**: cadenza dai soli DATA consecutivi, tetto al salto di `seq`, timer per MAC, un WELCOME per giro a turno, stato dell'antighosting in `/api/stato`, testo dell'errore in dashboard | 2026-09-03 | `MeteoHub_S3` `v44`, `EspNowLink` |
| **Blocco B**: tempo di giro dell'hub, watchdog armato su entrambe le schede, diario degli eventi su card, ascolto durante l'associazione con RSSI | 2026-09-03 | `MeteoHub_S3` `v45`-`v46`, `MeteoNode_C3` `v16`, `EspNowLink` |
| Il primo delta dopo un **riavvio** di un nodo non e' un periodo: residuo della voce 17, misurato in servizio (671 s invece di 300) e provato riavviando apposta un nodo | 2026-09-03 | `MeteoHub_S3` `v48` |
| **`prova-blocco`, e il watchdog provato per davvero**: `reset_reason` **WDT_TASK** per la prima volta nella storia del progetto (blocco 90 s, scattato a 60, tornata in 75) | 2026-09-03 | `MeteoHub_S3` `v49` |

---

## La tensione da decidere una volta sola

Le voci **7, 8, 9, 10** rompono una scelta esplicita del progetto: ESP-NOW è
stato scelto **perché non serve infrastruttura**, e finora la stazione funziona
identica con internet giù. Aggiungere servizi esterni significa che qualche
pagina resterà vuota quando il collegamento manca, e che si dipende da qualcosa
che può cambiare o sparire.

Non è un motivo per non farle. È un motivo per farle in modo che **il guasto
resti visibile e circoscritto**:

- ogni dato che viene da fuori sta su una **pagina sua**, mai dentro la pagina
  dei nodi, che deve continuare a funzionare da sola;
- quando il servizio non risponde, la pagina lo **dice** — non mostra l'ultimo
  dato ricevuto facendolo passare per fresco. È la stessa regola per cui il
  pannello scrive l'**ora** dell'ultimo pacchetto invece di "38 s fa": un dato
  vecchio spacciato per nuovo è peggio di un dato mancante;
- nessuna chiamata di rete dentro un handler HTTP o in un punto che blocca
  `loop()`: si accoda e la fa il ciclo, come già si fa per i refresh del
  pannello.

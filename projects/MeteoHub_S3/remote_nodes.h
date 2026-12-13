#pragma once
#include <Arduino.h>
#include <time.h>

// =====================================================================
//  remote_nodes — nodi ESP-NOW ricevuti da questa scheda
//
//  EnvNode_C3 nasce come nodo a se' stante, ma e' l'unica scheda di casa
//  sempre accesa, con orologio NTP, microSD e una web UI: finche' non
//  esiste MeteoHub_S3 fa anche da HUB per i nodi a batteria, che dormono e
//  si svegliano solo per trasmettere. Il loro storico non puo' stare su di
//  loro (il deep sleep azzera la RAM a ogni risveglio): serve qualcuno di
//  sempre acceso, ed e' questo.
//
//  Questo modulo e' solo la RICEZIONE e lo stato in RAM. Niente log su SD
//  (ancora), niente disegno: web_ui.cpp legge da qui, come gia' fa con
//  sd_logger/rtc_time/settings.
//
//  ---------------------------------------------------------------------
//  CANALE: si usa ESPNOW_LINK_CHANNEL_CURRENT (0), MAI un numero esplicito
//  ---------------------------------------------------------------------
//  Questa scheda e' connessa a un access point, quindi il canale glielo
//  impone il router e la radio e' una sola. Passare un numero esplicito a
//  Link_InitEx() farebbe chiamare esp_wifi_set_channel() su una STA
//  connessa: nel migliore dei casi non serve a niente, nel peggiore fa
//  cadere la connessione. Con lo 0 la libreria non tocca il canale e
//  registra i peer con channel 0 ("quello corrente"), quindi l'ESP-NOW
//  segue da solo l'AP — anche se il WiFi si connette DOPO remote_begin(),
//  o si riconnette su un canale diverso.
//
//  Il prezzo: tutti i partecipanti devono trovarsi sul canale dell'AP.
//  Finche' anche i nodi stanno sul WiFi va da se'. Quando un nodo passera'
//  al deep sleep senza WiFi dovra' impostare quel canale esplicitamente:
//  per questo /api/nodi lo riporta (net_channel()), cosi' si legge da
//  pagina invece di indovinarlo.
//
//  ---------------------------------------------------------------------
//  "NODO MUTO": e' l'unica diagnostica che abbiamo
//  ---------------------------------------------------------------------
//  Finche' i nodi non hanno il partitore per misurare la batteria,
//  battery_mv arriva 0 e non c'e' modo di sapere che una cella si sta
//  scaricando. L'unico segnale che resta e' "ha smesso di parlare" — ed e'
//  anche il piu' importante: senza, si guarda per giorni un numero fermo
//  credendolo vero.
//
//  La soglia non e' configurabile ma OSSERVATA: il nodo decide da solo la
//  propria cadenza (2..3600 s, impostabile dalla sua pagina), e una
//  configurazione duplicata qui sarebbe solo un modo per andare fuori
//  sincrono. Si misura l'intervallo fra un DATA e il successivo (media
//  mobile) e si dichiara muto dopo ~2,5 intervalli persi.
// =====================================================================

#define REMOTE_MAX_NODES 8

struct RemoteNode {
  uint8_t  mac[6];
  char     nome[17];        // LINK_NAME_LEN (16) + terminatore
  uint8_t  tipo;            // link_node_type_t del mittente

  bool     hasData;         // false finche' non e' arrivato il primo DATA
  float    value[3];        // significato per tipo: meteo = C, %RH, hPa
  uint16_t batteria_mv;     // 0 = alimentazione fissa o partitore non cablato

  uint32_t seq;             // ultimo seq visto
  uint32_t pacchetti;       // DATA ricevuti da quando questa scheda e' accesa
  uint32_t persi;           // buchi nel seq: perdita reale sulla tratta radio
  uint32_t riavvii;         // volte che il seq e' tornato indietro

  // Salti di seq talmente grandi da non essere pacchetti persi ma un
  // contatore sporco (il seq attraversa il deep sleep dalla RTC memory).
  // Contati a parte invece di finire in `persi`, che altrimenti resterebbe
  // avvelenato per sempre da un pacchetto solo, senza modo di azzerarlo.
  uint32_t seqAssurdi;

  // Quanti delta CONSECUTIVI hanno contribuito a intervalloS. Serve a
  // distinguere "cadenza vecchia" da "cadenza sbagliata": se questo numero
  // sta fermo mentre `persi` sale, l'intervallo mostrato e' l'ultimo buono,
  // non una stima presa dai buchi.
  uint16_t intervalloCampioni;

  // Il PRIMO delta dopo un riavvio del nodo non e' un periodo, anche se il
  // seq e' consecutivo: in mezzo c'e' il boot, e su un nodo a batteria pure
  // la finestra di veglia da 5 minuti. Misurato il 2026-09-03: 671 s invece
  // di 300, che nella media mobile a peso 1/4 diventano 393 s di cadenza
  // appresa e 1012 s di soglia del muto invece di 780.
  bool     saltaDelta;

  time_t   ultimoTs;        // ora a muro dell'ultimo DATA (0 = mai)
  uint32_t ultimoMs;        // millis() dell'ultimo DATA
  uint32_t intervalloS;     // cadenza osservata (0 = non ancora nota)
  uint32_t sogliaMutoS;     // oltre questo silenzio il nodo e' dichiarato muto
  uint32_t silenzioS;       // da quanto non parla
  bool     online;          // false = muto

  // --- previsione dal trend barometrico (solo nodi che mandano pressione) ---
  // Il calcolo sta QUI e non sul nodo perche' un nodo in deep sleep perde la
  // RAM ad ogni risveglio: le tre ore di storico che servono al trend non
  // possono stare su di lui. Vedi la nota "Il trend si calcola sull'hub" in
  // fondo a questo file.
  float    pressSeaHpa;     // pressione riportata al livello del mare (NAN = n/d)
  float    delta3h;         // variazione a 3 h in hPa (NAN = storico insufficiente)
  uint8_t  trend;           // forecast_trend_t, TREND_IGNOTO finche' non si sa
  uint8_t  storicoSlot;     // slot di storico pieni: dice QUANTO manca al trend

  // --- la configurazione dall'hub, passo 1: si MISURA (2026-12-12) -------
  // Il nodo chiede (CONFIG_REQ) e l'hub risponde sempre. Prima di decidere
  // ogni quanti risvegli un nodo a batteria possa permettersi di chiedere,
  // serve sapere quanto ci mette l'hub a rispondere: il suo loop() a volte
  // resta fermo per secondi (refresh e-ink, HTTPS). Due numeri, da due lati:
  //  - attesa sull'hub: dall'arrivo della richiesta alla risposta (questa
  //    scheda la misura da se');
  //  - latenza vista dal nodo: dalla sua spedizione all'arrivo della risposta,
  //    che il nodo riporta nella richiesta SUCCESSIVA (value[2]: ms, -1 = la
  //    risposta non e' arrivata in tempo, 0 = prima richiesta).
  uint32_t cfgRichieste;
  uint32_t cfgRisposteKo;     // risposta non consegnata (un solo tentativo)
  uint32_t cfgAttesaMs;       // l'ultima attesa sull'hub
  uint32_t cfgAttesaMaxMs;
  int32_t  cfgLatenzaNodoMs;  // l'ultima riportata dal nodo (vedi sopra)
  int32_t  cfgLatenzaNodoMaxMs;
  uint32_t cfgTimeoutNodo;    // quante volte il nodo ha riportato -1

  // Altitudine di QUESTO nodo (Fase 7 passo 5, v99), NAN = quella generale.
  // Per i nodi a quote diverse, e anche come taratura: 8 m valgono 1 hPa, e i
  // due BMP280 di casa differiscono di 1,265 hPa (misurato il 2026-08-26).
  float    altitudineM;
};

// Da chiamare in setup(), DOPO net_begin(): non perche' serva la
// connessione (Link_InitEx sta su col solo driver WiFi avviato), ma perche'
// net_begin() e' gia' il punto in cui lo stack WiFi viene configurato, e
// tenere insieme le due cose evita di doversi chiedere chi comanda sulla
// radio. Ritorna false se l'init ESP-NOW fallisce: lo sketch deve
// continuare a funzionare lo stesso, come fa gia' senza microSD.
bool remote_begin(const char* selfName);

// Variante con canale esplicito, per un hub che NON sta su un access point.
// EnvNode_C3 usa la forma senza canale perche' e' connesso al WiFi e il canale
// glielo impone il router; questa scheda, finche' non ha la sua rete (Fase 3),
// non ha nessuno che glielo imponga e deve mettersi da sola sul canale dove
// trasmettono i nodi. Passare ESPNOW_LINK_CHANNEL_CURRENT (0) qui equivale
// alla forma corta.
bool remote_begin(const char* selfName, uint8_t channel);

// true se remote_begin() e' andata a buon fine.
bool remote_ready();

// Le richieste di configurazione dei nodi le serve il task della libreria
// (Link_Hub_StartAutoReply) e non il loop()? (v93)
bool remote_auto_risposta();

// Da chiamare a ogni giro di loop(): manda i WELCOME accodati, rilegge il
// registro peer della libreria e aggiorna lo stato "muto". Non blocca,
// tranne per l'invio di un WELCOME durante una finestra di pairing.
void remote_loop();

// Notifica di un DATA NUOVO (seq cambiata), invocata da remote_loop() e
// quindi nel contesto di loop(): puo' fare lavoro lento, per esempio una
// scrittura su microSD. Il puntatore vale solo per la durata della chiamata.
//
// E' una callback e non una chiamata diretta a sd_logger di proposito:
// questo modulo e' scritto per essere copiato su MeteoHub_S3, che avra' un
// modulo di storage diverso. Legarlo qui alla SD di EnvNode_C3 vorrebbe dire
// doverlo scucire al momento del trapianto.
typedef void (*remote_data_cb_t)(const RemoteNode* nodo);
void remote_on_data(remote_data_cb_t cb);

// ---------------------------------------------------------------------
//  Pairing: finestra a tempo, non un interruttore
// ---------------------------------------------------------------------
// Fuori dalla finestra un HELLO da un MAC sconosciuto viene ignorato. La
// finestra si apre da sola all'avvio (vedi REMOTE_PAIRING_BOOT_S in
// remote_nodes.cpp) perche' il registro peer vive solo in RAM: dopo un
// riavvio della scheda i nodi gia' associati devono poter rientrare senza
// che qualcuno prema un pulsante. Scade da sola per non lasciare la porta
// aperta per sempre.
void     remote_pairing_open(uint32_t seconds);
void     remote_pairing_close();
bool     remote_pairing_active();
uint32_t remote_pairing_remaining_s();

// ---------------------------------------------------------------------
//  Lettura dello stato (per web_ui / OLED)
// ---------------------------------------------------------------------
int  remote_count();
int  remote_count_online();
bool remote_get(int index, RemoteNode* out);   // false se index non valido

// ---------------------------------------------------------------------
//  Persistenza (NVS) e "dimentica nodo"
// ---------------------------------------------------------------------
// Del registro si salvano SOLO identita' e anagrafica: MAC (che e'
// l'identita' vera, bruciata nel chip e stabile ai riflash), tipo e nome.
//
// NON si salvano i valori: dopo un riavvio l'hub mostrerebbe come "attuale"
// una temperatura vecchia di giorni, che e' esattamente il guasto che il
// rilevamento del nodo muto serve a evitare. Un nodo ripristinato riparte
// da "in attesa del primo DATA" e si riempie al primo pacchetto.
//
// NON si salvano nemmeno i contatori (pacchetti/persi/riavvii): sono "da
// quando questa scheda e' accesa", ed e' giusto che ripartano da zero.
// Persisterli vorrebbe anche dire scrivere in NVS ad ogni pacchetto, e la
// NVS si consuma - stessa regola dei contatori di sd_logger.
//
// Si scrive in NVS solo quando il registro CAMBIA (nodo nuovo o dimenticato):
// nella vita di questo hub saranno una manciata di scritture in tutto.

// Dimentica un nodo: lo toglie dal registro della libreria, dalla tabella in
// RAM e dalla NVS. Serve quando una scheda viene sostituita, perche'
// l'identita' e' il MAC: quella vecchia resterebbe in elenco per sempre come
// nodo muto, cioe' un allarme falso permanente.
//
// Se il nodo e' ancora vivo e si crede associato non manda piu' HELLO: per
// riprenderlo serve una finestra di pairing aperta (o un suo riavvio).
bool remote_forget(const uint8_t mac[6]);

// Converte "AA:BB:CC:DD:EE:FF" (anche con '-' o senza separatori) in sei
// byte. false se la stringa non e' un MAC valido.
bool remote_parse_mac(const char* testo, uint8_t out[6]);

// Nome leggibile di un link_node_type_t, per la UI.
const char* remote_tipo_nome(uint8_t tipo);

// ---------------------------------------------------------------------
//  Il trend barometrico si calcola QUI, non sul nodo
// ---------------------------------------------------------------------
// La previsione di forecast.h vuole la pressione di tre ore fa. Un nodo a
// batteria non ce l'ha e non potra' mai averla: il deep sleep gli azzera la
// RAM ad ogni risveglio, quindi la sua pagina resterebbe per sempre su
// "raccolgo dati: servono tre ore di storico". L'hub invece e' sempre acceso
// ed e' gia' il posto dove quei dati vengono raccolti.
//
// Lo storico e' un anello di slot da 10 minuti: al trend non serve la
// risoluzione dei due minuti che il nodo teneva per i suoi grafici, e cosi'
// tre ore costano ~160 byte per nodo invece di 4,3 kB.
//
// Si calcola solo per i nodi che mandano una pressione PLAUSIBILE in
// value[2] (800..1100 hPa): il campo ha significati diversi per tipo di
// nodo, e senza quel controllo il value[2] di un attuatore diventerebbe una
// previsione del tempo.

// La pressione arriva GREZZA dai nodi (scelta del nodo: la correzione
// dipende da un'altitudine che li' non e' mai stata calibrata, e applicarla
// scriverebbe un errore sistematico dentro lo storico dell'hub, per sempre).
// Riportarla al livello del mare tocca quindi a chi la mostra, ed e' l'unico
// motivo per cui questo modulo ha bisogno di un'altitudine.
//
// E' UN VALORE SOLO per tutti i nodi, non uno per nodo: i nodi di una casa
// stanno entro pochi metri l'uno dall'altro e 8 m valgono 1 hPa. Se un
// giorno ci fossero nodi a quote davvero diverse, questo e' il punto da
// spaccare in un campo per nodo — e allora andra' nel blob NVS del registro,
// con la migrazione di formato che ne consegue.
//
// NB: il TREND non dipende dall'altitudine (e' una differenza, l'offset si
// cancella). L'altitudine serve solo al valore assoluto, che forecast_text()
// usa per distinguere "bel tempo stabile" da "perturbato che non si sblocca".
float remote_altitude_m();
bool  remote_set_altitude_m(float m);   // false se fuori range (-400..4000)

// AGGIORNAMENTO del 2026-12-13 (v99, Fase 7 passo 5): il giorno dei "nodi a
// quote diverse" e' arrivato con l'impianto da regalare, e il campo per nodo
// c'e'. NON sta nel blob del registro (niente migrazione): una chiave NVS per
// nodo, "a" + MAC. Il valore generale resta il default di chi non ne ha una.
// m = NAN toglie quella del nodo. false se il MAC non c'e' o fuori range.
bool  remote_set_node_altitude_m(const uint8_t mac[6], float m);
// Quella che vale per il nodo: la sua se ce l'ha, altrimenti la generale.
float remote_node_altitude_m(const RemoteNode* n);

// Chiamata quando un nodo GIA' NOTO si presenta con un nome diverso, PRIMA che
// il suo DATA arrivi a remote_on_data(): chi sposta lo storico sulla SD
// (nodi_config) lo fa qui, e la prima riga col nome nuovo finisce gia' nella
// cartella giusta. Contesto di loop(): una scrittura su card e' lecita.
typedef void (*remote_rename_cb_t)(const uint8_t mac[6], const char* vecchio, const char* nuovo);
void remote_on_rename(remote_rename_cb_t cb);

// Azzera lo storico di un nodo, da chiamare PRIMA di una serie di
// remote_seed_pressure().
//
// Serve perche' i DATA veri possono arrivare prima che il seeding parta (il
// seeding aspetta il primo sync NTP, i nodi no): lo storico conterrebbe gia'
// un campione recente, e ogni campione letto dal CSV — piu' vecchio — verrebbe
// rifiutato come fuori ordine. Il risultato sarebbe un seeding che gira,
// non da' errori e non semina niente.
void remote_seed_begin(const uint8_t mac[6]);

// Inserisce nello storico un campione di pressione LETTO ALTROVE, tipicamente
// dai CSV su SD subito dopo un riavvio dell'hub.
//
// Senza questo, ogni riavvio (e ogni OTA) costerebbe tre ore di "non ancora
// noto" — cioe' lo stesso guasto che si sta togliendo al nodo, spostato
// sull'hub. I campioni vanno passati in ordine cronologico; quelli piu'
// vecchi dell'ultimo gia' noto vengono ignorati.
//
// Sta qui e non dentro il modulo perche' remote_nodes non conosce la SD, per
// la stessa ragione per cui non conosce sd_logger: l'incollatura e' nel .ino.
void remote_seed_pressure(const uint8_t mac[6], time_t ts, float pressHpa);

// Come sopra, per la temperatura: riempie lo storico a 24 h da cui si disegna
// il grafico. Stessa regola, stesso posto da cui si chiama (il .ino, che e'
// l'unico a conoscere la SD).
void remote_seed_temp(const uint8_t mac[6], time_t ts, float tempC);

// ---------------------------------------------------------------------
//  Storico della temperatura, per il grafico a 24 h del pannello
// ---------------------------------------------------------------------
// Mezz'ora per campione, 48 campioni: la finestra e' esattamente un giorno, e
// a 376 px di larghezza ogni campione ha ~8 px — piu' risoluzione non si
// vedrebbe. Sono ~100 byte per nodo.
#define REMOTE_TEMP_SLOTS   48
#define REMOTE_TEMP_SLOT_S  1800
#define REMOTE_TEMP_VUOTO   INT16_MIN

// Copia in out[] i campioni in ordine cronologico (il piu' vecchio per primo),
// in DECIMI di grado, con REMOTE_TEMP_VUOTO dove non c'e' niente. Torna il
// numero di celle scritte (0 se il nodo non ha ancora storico).
//
// I decimi di grado e non i float: e' quello che c'e' in memoria, e chi
// disegna lavora comunque su interi. tsUltimo riceve l'ora dell'ultimo slot,
// che serve a etichettare l'asse dei tempi — senza, il grafico non saprebbe
// dire "da quando a quando".
int remote_temp_history(int index, int16_t* out, int maxOut, time_t* tsUltimo);

// Quanti dei 48 slot hanno davvero un campione. Serve a sapere DA REMOTO se il
// grafico ha di che disegnare: il pannello non si puo' guardare da fuori, e
// senza questo numero "la pagina e' comparsa" e "la pagina mostra qualcosa"
// sarebbero indistinguibili.
int remote_temp_campioni(int index);

// Di quanto e' cambiata la temperatura fra l'ultimo campione e quello di
// `slotIndietro` mezz'ore prima (2 = un'ora, 4 = due, 6 = tre). NAN se uno dei
// due capi non c'e'.
//
// Sta QUI e non in chi disegna perche' lo chiedono in tre: la pagina nodi del
// pannello, la pagina dettaglio e /api/nodi. Tre copie della stessa sottrazione
// divergerebbero al primo ritocco, e due numeri diversi per la stessa domanda
// -- sul vetro e nel browser -- sono peggio di nessun numero.
//
// Due regole dentro, che sono il motivo per cui non e' una sottrazione e basta:
//  - il capo vecchio si prende a DISTANZA FISSA da quello nuovo, non "il piu'
//    vecchio che c'e'": e' la distanza a dare il nome al delta, e un numero
//    misurato su due ore chiamato "3h" e' un'etichetta sbagliata;
//  - se una delle due celle e' vuota -- il nodo taceva -- torna NAN invece di
//    saltare al campione buono piu' vicino, che allungherebbe la finestra in
//    silenzio. E' la stessa regola gia' scritta per la cadenza appresa: un
//    delta che attraversa un buco non e' un periodo.
float remote_temp_delta(int index, int slotIndietro);

// Minimo e massimo della temperatura nelle 24 h dell'anello. Torna quanti
// campioni ci sono (0 = niente, e min/max restano NAN).
//
// Sta qui per la stessa ragione del delta: li disegna il pannello, li legge
// /api/nodi e con quelli si verifica il mock (tools/pannello_mock.py) contro
// il vetro. Il confronto pixel per pixel vuole ESATTAMENTE i numeri che ha
// usato il pannello: quelli ricalcolati dai CSV sono un'altra cosa -- l'anello
// tiene un campione per mezz'ora, il CSV tutti.
int remote_temp_minmax(int index, float* minC, float* maxC);

// La correzione della marea barometrica: 24 scarti orari in CENTESIMI di hPa,
// indicizzati per ORA UTC (da v66; prima erano ora locale). Si sottraggono ai
// due capi del delta a 3 ore prima di classificare il trend.
//
// UTC perche' la marea segue il sole, che non fa l'ora legale: indicizzata per
// ora civile, la tabella si trovava sfasata di un'ora dalla mattina dopo il
// cambio, e con il peso a 1/8 ci metteva una settimana e mezza a rimettersi.
//
// PERCHE'. Il ciclo giornaliero della pressione e' astronomico, non
// meteorologico: qui misura ~1,5 hPa da picco a picco, e le soglie del trend
// partono da 0,5 hPa/3h — la marea da sola le attraversa due volte al giorno.
// Misurato l'8 settembre 2026 su 833 casi: senza correzione la previsione
// azzecca il 31,5% contro il 28,3% di "dico sempre stabile"; togliendo la
// marea il guadagno passa da +3,1 a +10,4 punti.
//
// `tab` a nullptr (o mai chiamata) = nessuna correzione, cioe' il
// comportamento di prima. E' anche lo stato in cui la scheda parte, finche'
// non ha abbastanza giorni per dire qualcosa.
void remote_set_marea(const int8_t tab[24]);

// Etichetta e testo della previsione, per la UI. Incapsulati qui cosi' chi
// disegna non deve includere forecast.h ne' sapere come e' fatto il trend.
const char* remote_trend_label(uint8_t trend);
const char* remote_forecast_text(const RemoteNode* n);

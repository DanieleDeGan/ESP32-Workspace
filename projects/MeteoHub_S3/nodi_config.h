#pragma once
#include <Arduino.h>
#include <EspNowLink.h>

// =====================================================================
//  nodi_config — la configurazione dei nodi decisa dall'hub (Fase 7, passo 2)
//
//  Per ogni nodo che ha mai mandato una CONFIG_REQ l'hub tiene: revisione,
//  intervallo/durata del sonno, ogni quanti risvegli chiedere (N), soglia
//  di batteria, deep sleep acceso o no, azioni in coda. Il contratto dei
//  campi sul filo e' in EspNowLink.h ("IL CONTRATTO DELLA CONFIGURAZIONE").
//
//  CHI COMANDA (regola 6 della revisione dell'11/10): la richiesta del nodo
//  porta i valori IN VIGORE. Se sull'hub non c'e' niente in attesa, l'hub li
//  ADOTTA -- anche quelli cambiati dalla pagina del nodo durante una veglia.
//  Se c'e' qualcosa in attesa vince l'hub. Due padroni senza conflitto.
//
//  La risposta la manda il task di EspNowLink (Link_Hub_SetConfigReply):
//  qui si tiene solo la "risposta pronta" aggiornata. La libreria la manda
//  se la sua revisione e' diversa da quella del nodo, e il nodo la applica
//  solo se e' PIU' ALTA della sua: un'azione non si esegue mai due volte.
//
//  In NVS (namespace "nodicfg", una chiave per MAC) solo quando cambia.
// =====================================================================

struct NodoCfg {
  bool     noto;             // il nodo ha mai chiesto: senza, la UI non offre niente
  uint32_t rev;              // revisione dell'hub
  uint32_t revNodo;          // l'ultima che il nodo ha dichiarato di avere
  uint16_t intervalloS;
  uint8_t  ogni;             // N
  uint16_t sogliaMv;         // 0 = nessuna
  bool     sonno;
  uint16_t azioni;           // LINK_CFG_AZ_*, in attesa di conferma
  time_t   ultimaRichiesta;  // 0 = mai da questo avvio
  bool     saDissociarsi;    // l'ultima richiesta lo dichiarava (RAM: si
                             // reimpara alla prima richiesta dopo un riavvio)
  bool     saWifi;           // sa ricevere le credenziali (v96)
  uint32_t wifiImpronta;     // delle credenziali che dichiara di avere
  uint8_t  fw;               // numero di versione dichiarato (0 = non detto)
  bool     saNome;           // sa prendere un nome dalla risposta (nodo v28)
  char     nomeNuovo[17];    // rinomina chiesta e non ancora vista ("" = nessuna)
  // L'aggiornamento dall'hub (v100, voce 48). Tutto dalla richiesta: RAM.
  bool     saAggiornarsi;
  uint8_t  variante;         // 1 = XIAO C3, 2 = DOIT (aggiorna.h), 0 = non detto
  uint8_t  aggEsito;         // AggEsito del nodo (MeteoNode_C3/aggiorna_nodo.h)
  uint8_t  aggScartata;      // versione che sul nodo e' tornata indietro
  // L'ultimo avvio vero del nodo (v104, voce 49; nodo v35). RAM: dopo un
  // riavvio dell'hub il primo numero visto si impara senza riga nel diario.
  bool     saRiavvio;
  uint32_t bootN;            // 0 = non ancora detto
  uint8_t  bootMotivo;       // esp_reset_reason_t del nodo
};

// Dopo remote_begin(): rilegge la NVS e rimette le risposte pronte.
void nodicfg_begin();

// Registra GET/POST /api/nodi/config sul WebServer condiviso.
void nodicfg_rotte();

// Da remote_loop(), per ogni richiesta prelevata: adozione o conferma.
void nodicfg_on_req(const uint8_t mac[6], const link_message_t& req);

bool nodicfg_get(const uint8_t mac[6], NodoCfg* out);

// Dal loop(): esegue le dissociazioni confermate (remote_forget). Non dentro
// nodicfg_on_req(), che gira dentro remote_loop() mentre quello tiene in mano
// un puntatore alla tabella dei nodi che remote_forget() compatta.
void nodicfg_loop();

// "Dimentica" per un nodo che sa dissociarsi: accoda l'azione invece di
// dimenticarlo subito. false (con errore) se il nodo non la sa fare, o non
// ha ancora chiesto da quando l'hub e' acceso.
bool nodicfg_dissocia(const uint8_t mac[6], const char** errore);

// Toglie la voce di un nodo (RAM e NVS): dopo un remote_forget().
void nodicfg_dimentica(const uint8_t mac[6]);

// Una configurazione nuova dalla UI: alza la revisione, salva, prepara la
// risposta. I valori fuori dai limiti tornano false (e non si scrive niente).
// nomeNuovo: nullptr = invariato; "" = annulla la rinomina in attesa; un nome
// = chiedilo al nodo (v99). Lo storico sulla SD si sposta quando il nodo si
// presenta col nome nuovo, non prima: nessuna riga nella cartella sbagliata.
bool nodicfg_set(const uint8_t mac[6], uint16_t intervalloS, uint8_t ogni,
                 uint16_t sogliaMv, bool sonno, uint16_t azioni,
                 const char* nomeNuovo, const char** errore);

// Chiede al nodo di aggiornarsi dall'hub (azione LINK_CFG_AZ_AGGIORNATI).
// false (con errore) se non lo sa fare, non c'e' niente di piu' nuovo, c'e'
// una rinomina in attesa (stesso campo nella risposta) o l'hub non ha IP.
bool nodicfg_aggiorna(const uint8_t mac[6], const char** errore);

// Per aggiorna.cpp: la versione piu' vecchia fra i nodi di quella scheda che
// sanno aggiornarsi (0 = nessuno). Decide se vale la pena scaricare il .bin.
uint32_t nodicfg_fw_minimo(uint8_t variante);

// Spostamenti di storico in coda (SD assente al momento della rinomina):
// quanti ne restano.
int nodicfg_spostamenti_in_coda();

// I limiti, gli stessi che il nodo applica comunque per conto suo.
static const uint16_t NODICFG_INTERVALLO_MIN = 2;
static const uint16_t NODICFG_INTERVALLO_MAX = 3600;
static const uint8_t  NODICFG_OGNI_MAX       = 24;
static const uint16_t NODICFG_SOGLIA_MIN     = 3000;
static const uint16_t NODICFG_SOGLIA_MAX     = 4200;
// Un nome di nodo: 1..15 caratteri fra lettere, cifre, '-' e '_'. Quindici e
// non i sedici del nodo: EspNowLink ne timbra LINK_NAME_LEN - 1 nei DATA, e un
// sedicesimo carattere farebbe arrivare un nome diverso da quello chiesto.
static const size_t   NODICFG_NOME_MAX       = 15;

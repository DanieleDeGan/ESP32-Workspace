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
};

// Dopo remote_begin(): rilegge la NVS e rimette le risposte pronte.
void nodicfg_begin();

// Registra GET/POST /api/nodi/config sul WebServer condiviso.
void nodicfg_rotte();

// Da remote_loop(), per ogni richiesta prelevata: adozione o conferma.
void nodicfg_on_req(const uint8_t mac[6], const link_message_t& req);

bool nodicfg_get(const uint8_t mac[6], NodoCfg* out);

// Una configurazione nuova dalla UI: alza la revisione, salva, prepara la
// risposta. I valori fuori dai limiti tornano false (e non si scrive niente).
bool nodicfg_set(const uint8_t mac[6], uint16_t intervalloS, uint8_t ogni,
                 uint16_t sogliaMv, bool sonno, uint16_t azioni, const char** errore);

// I limiti, gli stessi che il nodo applica comunque per conto suo.
static const uint16_t NODICFG_INTERVALLO_MIN = 2;
static const uint16_t NODICFG_INTERVALLO_MAX = 3600;
static const uint8_t  NODICFG_OGNI_MAX       = 24;
static const uint16_t NODICFG_SOGLIA_MIN     = 3000;
static const uint16_t NODICFG_SOGLIA_MAX     = 4200;

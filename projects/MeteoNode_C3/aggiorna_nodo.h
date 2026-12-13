#pragma once
#include <Arduino.h>

// =====================================================================
//  aggiorna_nodo — il nodo si aggiorna dall'hub (v29, voce 48 del backlog)
//
//  L'hub scarica da GitHub il manifest firmato e il .bin di questa scheda,
//  li tiene sulla sua microSD e li serve in LAN, SENZA autenticazione (sono
//  file pubblici): http://<hub>/aggiorna/manifest.json, manifest.sig e
//  <variante>.bin. Quando decide che e' ora (di notte, o su comando) manda
//  l'azione LINK_CFG_AZ_AGGIORNATI col suo IP e il numero della versione.
//
//  Il nodo NON si fida ne' dell'hub ne' della rete: verifica lui la firma
//  ECDSA del manifest (aggiorna_chiave.h, la stessa chiave dell'hub) e lo
//  SHA-256 del .bin mentre lo scrive. Plain HTTP basta, proprio per questo,
//  e non serve la pila TLS (il DOIT e' al 90 % della flash).
//
//  IL RITORNO AUTOMATICO, come sull'hub (v90): verifyRollbackLater() torna
//  true, quindi un firmware nuovo -- anche caricato a mano da /update --
//  resta "da verificare" finche' non consegna il suo primo DATA all'hub.
//  Qualunque reset prima di allora, deep sleep compreso (il risveglio passa
//  dal bootloader), lo fa tornare al precedente; la versione si ricorda come
//  SCARTATA e non si riprova.
//
//  Cosa racconta all'hub: nella richiesta di configurazione name[5] =
//  variante, name[6] = esito dell'ultimo tentativo, name[7] = versione
//  scartata (contratto in EspNowLink.h).
// =====================================================================

#if defined(CONFIG_IDF_TARGET_ESP32)
#define NODO_VARIANTE_ID  "meteonode-doit"
#define NODO_VARIANTE_NUM 2
#else
#define NODO_VARIANTE_ID  "meteonode-xiao-c3"
#define NODO_VARIANTE_NUM 1
#endif

// Gli stessi numeri li legge l'hub (nodi_config.cpp): si aggiungono in fondo.
enum AggEsito : uint8_t {
  AGG_NESSUNO   = 0,   // mai provato
  AGG_OK        = 1,   // installato e confermato
  AGG_HUB       = 2,   // hub non raggiungibile o file mancanti
  AGG_FIRMA     = 3,   // manifest con firma non valida
  AGG_VOCE      = 4,   // nessuna versione piu' nuova per questa scheda
  AGG_DOWNLOAD  = 5,   // .bin interrotto o di dimensione sbagliata
  AGG_SHA       = 6,   // impronta diversa dal manifest
  AGG_SCRITTURA = 7,   // partizione OTA
  AGG_INDIETRO  = 8,   // installato ma non e' partito: tornato al precedente
  AGG_SCARTATA  = 9,   // e' la versione gia' tornata indietro una volta
  AGG_WIFI      = 10,  // il WiFi non e' salito
};

// In setup(), su TUTTE le strade (anche il risveglio): guarda se si e' appena
// tornati indietro e se il firmware e' da verificare.
void aggn_begin(const char* fwVersion);

// Dalla risposta dell'hub: si annota in NVS. Il nodo che dorme poi si
// riavvia (veglia col WiFi); quello sveglio lo fa al prossimo giro.
void aggn_chiedi(const uint8_t ip[4], uint16_t numero);
bool aggn_chiesto();

// Dal loop() della veglia / del nodo sveglio. Se c'e' una richiesta e il
// WiFi e' su, aggiorna: blocca decine di secondi e, se riesce, riavvia.
void aggn_loop();

// Un DATA consegnato all'hub: se il firmware e' da verificare, e' confermato.
void aggn_consegnato();

bool        aggn_da_verificare();
uint8_t     aggn_esito();
uint8_t     aggn_scartata();
const char* aggn_esito_testo(uint8_t esito);

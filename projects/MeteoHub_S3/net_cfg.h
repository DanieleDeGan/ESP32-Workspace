#pragma once
#include <Arduino.h>

// =====================================================================
//  net_cfg — le credenziali della scheda, in NVS (dal 2026-12-12, v84)
//
//  Prima stavano tutte in secrets.h, cioe' DENTRO il firmware: ogni .bin
//  portava il WiFi in chiaro, e per cambiare rete bisognava ricompilare.
//  Ora vivono nella NVS (namespace "rete") e si cambiano dalla pagina /wifi
//  o dal portale. Due conseguenze, entrambe volute:
//
//   - un .bin compilato SENZA secrets.h non contiene segreti, quindi si puo'
//     pubblicare (e' il prerequisito dell'aggiornamento automatico, voce 47
//     del backlog);
//   - secrets.h diventa FACOLTATIVO e serve solo a SEMINARE la NVS: al primo
//     avvio, una chiave che in NVS non c'e' viene copiata dal valore
//     compilato. Da li' in poi VINCE LA NVS. Cambiare secrets.h e
//     ricaricare il firmware NON cambia le credenziali di una scheda che le
//     ha gia': si cambiano da /wifi. E' la regola dei default NVS di
//     CLAUDE.md applicata apposta, nel verso che serve qui: un firmware
//     pubblico (vuoto) caricato sopra una scheda configurata non deve
//     cancellarle niente.
//
//  Il WiFi ha anche una copia PRECEDENTE: quando si salvano credenziali
//  nuove, le vecchie restano finche' le nuove non si sono collegate davvero.
//  Se non si collegano, si torna indietro (vedi net_ota.cpp, la "prova").
// =====================================================================

// Da chiamare una volta, prima di net_begin().
void cfg_begin();

const char* cfg_ssid();
const char* cfg_pass();
const char* cfg_web_user();    // "" = web UI senza autenticazione
const char* cfg_web_pass();
const char* cfg_ota_pass();    // "" = ArduinoOTA senza password
const char* cfg_host();        // nome host (mDNS, DHCP); mai vuoto

bool cfg_ha_wifi();            // c'e' un SSID da provare?

// La chiave AES-128 con cui viaggiano le credenziali del WiFi verso i nodi
// (v96, EspNowLink). In NVS, seminata da ESPNOW_KEY di secrets.h (32 cifre
// esadecimali, la STESSA dei nodi). false se non c'e'.
bool cfg_espnow_key(uint8_t out[16]);

// Credenziali WiFi nuove: diventano quelle correnti (anche in NVS) e le
// correnti diventano le precedenti. Da confermare o annullare dopo la prova.
void cfg_wifi_nuove(const char* ssid, const char* pass);
void cfg_wifi_conferma();      // la prova e' riuscita: la copia precedente non serve piu'
void cfg_wifi_annulla();       // la prova e' fallita: si torna alle precedenti
bool cfg_wifi_in_prova();

// Le altre: si scrivono solo se cambiano. Una stringa vuota per l'utente
// web toglie l'autenticazione; per la password web significa "lascia com'e'".
void cfg_set_host(const char* host);
void cfg_set_web(const char* user, const char* pass);

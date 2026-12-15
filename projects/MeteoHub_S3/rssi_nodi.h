#pragma once
// RSSI dei nodi associati, misurato dall'hub (v102).
//
// Il wrapper Arduino di ESP-NOW (ESP32_NOW.cpp) butta `esp_now_recv_info_t`
// prima di chiamare onReceive() dei peer gia' noti, quindi la libreria
// l'RSSI dei nodi associati non lo vede mai. Invece di riscrivere lo
// smistamento dei pacchetti -- il percorso da cui passano TUTTI i dati -- qui
// si ascolta la radio in modalita' promiscua, solo frame di gestione (ESP-NOW
// viaggia su action frame), e si prende l'RSSI dei frame il cui mittente e' un
// nodo del registro. Se questo modulo si guasta si perde un numero, non i dati.
#include <stdint.h>

// Da chiamare a ogni giro di loop(): accende l'ascolto quando il WiFi e' su,
// lo riaccende se una riconnessione l'ha spento, e tiene allineato l'elenco
// dei MAC da seguire col registro dei nodi.
void rssi_loop();

// false se da quel MAC non e' ancora arrivato niente. ultimo/medio in dBm,
// etaS = secondi dall'ultimo frame, campioni = frame contati dall'accensione.
bool rssi_get(const uint8_t mac[6], int8_t* ultimo, int8_t* medio,
              uint32_t* etaS, uint32_t* campioni);

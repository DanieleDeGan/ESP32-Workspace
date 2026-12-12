#pragma once
#include <Arduino.h>

// =====================================================================
//  aggiorna — l'hub si aggiorna da solo (v88, voce 47 del backlog)
//
//  Ogni N ore legge https://<utente>.github.io/meteohub-firmware/manifest.json
//  e manifest.sig (firma ECDSA P-256 dei byte ESATTI del manifest). Se la
//  firma e' buona e per la SUA variante (HUB_VARIANTE_ID, variante.h) c'e' un
//  numero di versione piu' alto del proprio, l'aggiornamento e' "disponibile".
//  A seconda del modo lo si segnala soltanto, o lo si installa di notte; a
//  mano lo si installa quando si vuole.
//
//  Installare = scaricare il .bin (HTTPS, redirect di GitHub seguiti),
//  scriverlo con Update mentre se ne calcola lo SHA-256, e attivarlo SOLO se
//  l'impronta coincide con quella del manifest firmato.
//
//  IL RITORNO AUTOMATICO. Il bootloader del core 3.3.10 ha il rollback
//  attivo, ma initArduino() dichiara valida l'app appena parte, prima di
//  setup(). Qui verifyRollbackLater() torna true, quindi un firmware nuovo
//  resta "da verificare" finche' aggiorna_loop() non lo conferma: dopo
//  AGGIORNA_VALIDA_MS di loop() vivo con il WiFi collegato. Se prima si
//  pianta, riparte o il watchdog lo ferma, al boot dopo il bootloader torna
//  al precedente -- e quella versione viene ricordata come SCARTATA, cosi'
//  non la si reinstalla ogni notte. Vale anche per gli OTA fatti a mano da
//  /update: un firmware caricato a mano che non parte torna indietro da se'.
//
//  Il lavoro lento (manifest, download) blocca il loop(): il manifest ogni
//  qualche ora (~1-2 s), il download solo quando si installa (decine di
//  secondi, per questo di notte o a mano). Il watchdog si alimenta.
// =====================================================================

// Dopo net_begin(): registra le rotte e guarda com'e' andato l'ultimo
// aggiornamento (confermato, da verificare, tornato indietro).
void aggiorna_begin();

// Ad ogni giro di loop(). Quasi sempre non fa niente.
void aggiorna_loop();

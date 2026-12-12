#pragma once
// ---------------------------------------------------------------------------
// variante.h -- QUALE hub si sta compilando. Unico posto da toccare.
// ---------------------------------------------------------------------------
// Lo stesso sketch produce due hub:
//
//   HUB_SENZA_PANNELLO 0  -> l'hub di casa: e-ink WeAct 4.2" + web UI
//   HUB_SENZA_PANNELLO 1  -> hub "headless": solo web UI. Niente pannello,
//                            niente pagine/immagini/messaggi, niente tela.
//
// Perche' un flag e non "basta staccare il pannello": senza pannello il pin
// BUSY resta flottante e GxEPD2, ad ogni refresh, aspetta il suo timeout. Sono
// secondi di loop() fermo, e in quel buco il driver ESP-NOW tiene UN SOLO
// DATA per nodo: le misure si perderebbero. Con il flag il pannello non viene
// mai inizializzato ne' toccato, e il loop() non entra mai nei rami di disegno.
//
// Il valore si puo' anche passare da riga di comando senza toccare il file:
//   arduino-cli compile ... --build-property "compiler.cpp.extra_flags=-DHUB_SENZA_PANNELLO=1"
// (vale per TUTTI i file dello sketch, ed e' il motivo per cui sta in un
// header incluso sia dal .ino sia da web_ui.cpp: le due parti devono essere
// d'accordo, o la web UI offrirebbe pagine che il firmware non disegna).
#ifndef HUB_SENZA_PANNELLO
#define HUB_SENZA_PANNELLO 0
#endif

// Password della rete del portale di configurazione ("MeteoHub-XXXX"), che
// l'hub apre da solo quando non ha credenziali o resta senza WiFi per tre
// minuti. Almeno 8 caratteri (WPA2). Va scritta sul biglietto che accompagna
// l'hub: e' l'unica cosa da sapere per riconfigurarlo.
#ifndef PORTALE_AP_PASS
#define PORTALE_AP_PASS "meteohub"
#endif

// L'aggiornamento automatico (aggiorna.h): che cosa fa un hub che non ha
// mai salvato una scelta. 0 = spento, 1 = controlla e avvisa soltanto,
// 2 = installa da solo di notte. E' un default NVS: vale finche' qualcuno non
// sceglie da /update, poi vince la scelta salvata (CLAUDE.md, regola dei
// default NVS).
#ifndef AGGIORNA_MODO_DEFAULT
#define AGGIORNA_MODO_DEFAULT 2
#endif

// CS della microSD.
//   21 -> XIAO ESP32-S3 SENSE: la card e' sulla scheda di espansione (il
//         pin buono e' il 21, non il 3 dello schematico Seeed).
//   43 -> XIAO ESP32-S3 semplice + modulo SD esterno sullo stesso SPI
//         (SCK D8, MISO D9, MOSI D10) con CS su D6. Sulla XIAO semplice il
//         GPIO21 e' il LED arancione: lasciato a 21 non si rompe niente, ma
//         la card non si monta.
#ifndef HUB_PIN_SD_CS
#define HUB_PIN_SD_CS 21
#endif

// L'identita' della variante nel manifest degli aggiornamenti: un hub legge
// SOLO la sua voce, cosi' un binario senza pannello non finisce mai su un
// hub col pannello (o con la card su un altro pin). Deriva dai due flag
// sopra, quindi non si puo' dimenticare di cambiarla: tools/pubblica.py
// compila ogni variante con gli stessi flag e la stessa regola.
#if HUB_SENZA_PANNELLO
  #define HUB_VARIANTE_BASE "hub-senza"
#else
  #define HUB_VARIANTE_BASE "hub-pannello"
#endif
#if HUB_PIN_SD_CS == 21
  #define HUB_VARIANTE_ID HUB_VARIANTE_BASE
#else
  #define HUB_VARIANTE_ID HUB_VARIANTE_BASE "-sdext"
#endif

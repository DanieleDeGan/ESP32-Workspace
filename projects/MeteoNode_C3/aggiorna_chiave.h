#pragma once
// COPIA IDENTICA di projects/MeteoHub_S3/aggiorna_chiave.h (tools/pubblica.py
// controlla che lo sia). La chiave PUBBLICA con cui il nodo verifica la firma del manifest degli
// aggiornamenti (ECDSA P-256). Pubblica davvero: sta nel repo apposta.
// La privata e' sul PC (~/.meteohub/firma_privata.pem, sul PC di chi pubblica) e non
// entra MAI qui: chi ha quella pubblica aggiornamenti che ogni hub accetta.
//
// Impronta (SHA-256 del DER, primi 16 caratteri): 60545b61a0efb348.
// Cambiarla vuol dire che gli hub col firmware vecchio rifiuteranno tutto
// cio' che e' firmato con la chiave nuova: si cambia solo con un firmware
// caricato via USB o firmato ancora con la vecchia.
static const char AGGIORNA_CHIAVE_PEM[] =
  "-----BEGIN PUBLIC KEY-----\n"
  "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEzE2s8cqZVTUGxBislMy6NaKU52pu\n"
  "Ae7JuexPMnAC3S3w0HJwE93ZHria2/E1RSzcXurOGjbSlnuTEOLFQiRLWQ==\n"
  "-----END PUBLIC KEY-----\n";

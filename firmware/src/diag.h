// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Diagnostic à distance : derniers échanges sur les bus, informations système, dernier plantage,
// et écriture de tout cela dans l'archive ZIP téléchargée depuis la console web.
#include <Arduino.h>

class ZipStream;

void diag_init();   // compteur de démarrages, cause du redémarrage

// Historique récent (mémoire tournante)
void diag_record0183(int input, const char* line, bool valid);   // input : 1 ou 2
void diag_recordFrame(uint32_t id, uint8_t len, const uint8_t* data);
void diag_recordOwnship(const char* sentence);
void diag_canDropped();                  // trame CAN perdue (file de réception pleine), appelable en ISR
uint32_t diag_canDrops();

const char* diag_resetReasonText();
String diag_systemJson();

// Contenu complet de l'archive de diagnostic.
// hideOwn : retire l'identité et les positions de notre bateau (voir README : limites).
// service() est appelée régulièrement pendant l'écriture pour ne pas laisser déborder les entrées.
void diag_writeZip(ZipStream& z, bool hideOwn, void (*service)());

// Données de position de notre bateau (retirées si hideOwn)
bool diag_isOwnPositionSentence(const char* line);
bool diag_isOwnPositionPgn(uint32_t pgn);
uint32_t diag_pgnFromId(uint32_t canId);

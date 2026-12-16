// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Journal en RAM pour l'export de diagnostic :
//   - 32 Ko tournants depuis le démarrage (lignes LOG et messages ESP-IDF) ;
//   - les 2 derniers Ko du démarrage précédent, gardés en mémoire RTC : ils survivent à un plantage,
//     au chien de garde ou à un redémarrage logiciel (pas à une coupure d'alimentation).
#include <Arduino.h>

void logbuf_init();   // le plus tôt possible dans setup()

// Copie le journal : f(ctx, morceau, taille), dans l'ordre chronologique
typedef bool (*LogChunkFn)(void* ctx, const char* data, size_t len);
void logbuf_dump(LogChunkFn f, void* ctx);
void logbuf_dumpPrevious(LogChunkFn f, void* ctx);
size_t logbuf_previousSize();

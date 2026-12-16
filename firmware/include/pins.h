// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Broches et capacités de la carte, choisies par un drapeau de compilation (platformio.ini).
// Aucune broche en dur ailleurs : une fonction absente d'une carte est désactivée par sa capacité BOARD_*
// (testée par un simple if, pas par #ifdef) et sa broche vaut PIN_NONE.

#define PIN_NONE (-1)

// Une seule carte aujourd'hui (D10) ; une future révision du Waveshare aurait son propre fichier ici.
#if defined(BOARD_WAVESHARE_8DI8DO)
#include "pins_waveshare8di8do.h"
#else
#error "Carte non choisie : compiler avec -DBOARD_WAVESHARE_8DI8DO"
#endif

static_assert(BOARD_0183_INPUTS >= 1 && BOARD_0183_INPUTS <= 2, "1 ou 2 entrées NMEA 0183");
static_assert(!BOARD_HAS_0183_OUT || BOARD_0183_INPUTS == 2, "sorties 0183 = TX des UART des deux entrées");

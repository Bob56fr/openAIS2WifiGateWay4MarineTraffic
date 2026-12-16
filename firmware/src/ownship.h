// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Notre bateau chez MarineTraffic et les autres agrégateurs.
// Au large, aucune station côtière ne capte notre VHF : la passerelle, qui a internet (Starlink…),
// envoie elle-même notre position. Deux sources possibles, selon g_cfg.ownShipMode :
//   - les !AIVDO de notre transpondeur, relayés en !AIVDM ;
//   - des trames classe B (types 18 et 24) générées à partir du GPS du bord et de la configuration
//     (MMSI, nom, indicatif, type, dimensions), voir lib/ais/src/AisOwnShip.h.
#include <Arduino.h>
#include <N2kMsg.h>

void ownship_init();   // relit g_cfg
void ownship_loop();

void ownship_feed0183(const char* line, bool simulated);
void ownship_feedN2k(const tN2kMsg& msg);

void ownship_onTransponder();      // un !AIVDO vient d'arriver
bool ownship_relayTransponder();   // faut-il relayer ce !AIVDO aux agrégateurs ?

// Pour la console web
const char* ownship_stateText();
uint32_t ownship_sent();             // phrases générées envoyées aux agrégateurs
const char* ownship_lastSentence();  // dernière phrase générée ("" si aucune)
uint32_t ownship_lastAt();           // millis() de la dernière phrase générée

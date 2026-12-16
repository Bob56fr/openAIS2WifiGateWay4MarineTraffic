// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once

// NMEA 2000 via le contrôleur CAN intégré (nouveau pilote ESP-IDF esp_twai), 250 kbit/s,
// bibliothèque NMEA2000 (ttlappalainen) pour le réassemblage fast-packet et le décodage des PGN.
//
// Mode actuel : ÉCOUTE SEULE (n'émet rien, n'acquitte rien : aucun impact sur le bus).
// Les PGN AIS sont convertis en !AIVDM / !AIVDO (lib/ais) et injectés dans le hub (Source::N2K).
// TODO :
//  - mode nœud (address claim) pour le routage vers le N2K, option de configuration ;
//  - conversion N2K -> 0183 des autres données (cap, vent, profondeur…) selon les filtres ;
//  - sortie brute au format Actisense / YD RAW (2e port COM USB, port TCP dédié).
void n2k_init();
void n2k_loop();

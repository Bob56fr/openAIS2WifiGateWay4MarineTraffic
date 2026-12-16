// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once

// Écran OLED optionnel (DFR0650 / SSD1306 par défaut, SH1106 en option) : voir docs §3.6
//  - détection automatique au démarrage puis toutes les 5 s (branchement à chaud) ;
//  - premier démarrage : affiche les identifiants du point d'accès ;
//  - veille après 2 min, réveil par le bouton ou par une nouvelle erreur.
// TODO : QR code WiFi sur la page point d'accès.
void display_init();
void display_loop();
void display_onButton();   // appui court : réveil ou page suivante

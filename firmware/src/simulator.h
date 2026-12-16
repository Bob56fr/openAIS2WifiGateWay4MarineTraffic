// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once

// Simulateur : injecte des phrases AIS et GPS de test toutes les 2 s (option de la page web).
// Permet de tester WiFi, TCP, UDP, USB et écran sans bus NMEA.
// Les phrases simulées ne sont JAMAIS envoyées aux agrégateurs (voir hub.cpp).
void sim_loop();

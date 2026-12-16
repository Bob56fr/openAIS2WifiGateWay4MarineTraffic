// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once

// Réseau : Ethernet W5500 prioritaire, WiFi client en secours ; point d'accès seulement à l'installation
// (passerelle non réglée), en secours (aucun réseau depuis 2 min) ou à la demande (bouton BOOT, 15 min).
// Serveur TCP NMEA, diffusion UDP locale, envoi UDP aux agrégateurs AIS.
void net_init();
void net_loop();
void net_startApButton();   // appui de 3 s sur BOOT
bool net_online();          // WiFi client ou Ethernet avec une adresse IP

void net_sendLocal(const char* line);         // clients TCP + broadcast UDP (AP et STA)
void net_sendAggregators(const char* line);   // MarineTraffic & co (UDP unicast)

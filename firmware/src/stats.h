// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <Arduino.h>
#include "config.h"

struct PortStats {
  uint32_t count = 0;      // phrases (0183) ou trames (N2K)
  uint32_t errors = 0;     // somme de contrôle fausse, ligne trop longue…
  uint32_t lastRx = 0;     // millis() de la dernière réception
  float rate = 0;          // par seconde
  uint32_t prevCount = 0;
  char last[40] = "";      // début de la dernière phrase (écran)
};

struct DestStats {
  uint32_t sent = 0;
  uint32_t errors = 0;
  bool resolved = false;
};

struct Stats {
  PortStats in1, in2, n2k, sim;

  uint32_t aisTotal = 0;
  uint32_t aisDuplicates = 0;
  uint32_t aisN2kSkipped = 0;    // AIS N2K non envoyé aux agrégateurs car l'AIS 0183 est actif
  uint32_t aisLast = 0;

  bool n2kStarted = false;
  uint32_t n2kBusErrors = 0;
  uint8_t n2kDevices = 0;
  const char* n2kState = "arrete";
  uint32_t n2kMsgs = 0;          // messages N2K complets (fast-packets réassemblés)
  uint32_t n2kAis = 0;           // phrases AIS produites depuis le N2K
  uint32_t n2kAisFailed = 0;     // PGN AIS non convertibles
  char n2kLastAis[40] = "";

  DestStats dest[MAX_DEST];

  bool usbConnected = false;
  uint32_t usbBytes = 0;

  uint8_t tcpClients = 0;
  uint8_t apClients = 0;

  bool staConnected = false;
  String staSsid;
  int8_t rssi = 0;
  uint8_t staLastReason = 0;   // code wifi_err_reason_t de la dernière déconnexion
  bool internetOk = false;

  bool ethLink = false;        // câble Ethernet branché
  bool ethUp = false;          // Ethernet avec une adresse IP
  bool apActive = false;       // point d'accès de la passerelle allumé
  const char* apReason = "";   // installation, secours, bouton
};

extern Stats g_stats;

void stats_tick();   // calcule les débits une fois par seconde
const char* stats_wifiReasonText(uint8_t reason);

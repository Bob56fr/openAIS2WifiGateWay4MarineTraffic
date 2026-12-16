// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "usb_out.h"
#include <Arduino.h>
#include "provision.h"
#include "stats.h"

void usb_init() {
  Serial.setTxTimeoutMs(0);   // ne jamais bloquer la boucle si le PC ne lit pas
  Serial.begin();
}

void usb_loop() {
  g_stats.usbConnected = (bool)Serial;
  // Commandes de réglage (#AISGW) ; TODO : phrases envoyées par le PC (ex. route OpenCPN) -> hub, avec filtres
  int budget = 256;
  while (budget-- > 0 && Serial.available()) prov_feed((char)Serial.read());
  prov_loop();
}

void usb_send(const char* line) {
  if (!Serial || prov_active()) return;   // pas de NMEA au milieu d'un échange de réglage
  size_t n = strlen(line);
  if (Serial.availableForWrite() < (int)(n + 2)) return;   // PC trop lent : on perd la phrase
  Serial.write((const uint8_t*)line, n);
  Serial.write((const uint8_t*)"\r\n", 2);
  g_stats.usbBytes += n + 2;
}

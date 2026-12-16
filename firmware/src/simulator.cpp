// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "simulator.h"
#include <Arduino.h>
#include "config.h"
#include "hub.h"
#include "nmea_util.h"
#include "stats.h"

// Corps sans somme de contrôle : elle est recalculée à l'envoi
static const char* const SAMPLES[] = {
    "!AIVDM,1,1,,B,177KQJ5000G?tO`K>RA1wUbN0TKH,0",
    "!AIVDM,1,1,,A,13u?etPv2;0n:dDPwUM1U1Cb069D,0",
    "!AIVDM,1,1,,B,15M67FC000G?ufbE`FepT@3n00Sa,0",
    "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W",
};

void sim_loop() {
  if (!g_cfg.simulator) return;
  static uint32_t last = 0;
  static size_t idx = 0;
  if (millis() - last < 2000) return;
  last = millis();

  char line[100];
  nmea_finalize(SAMPLES[idx], line, sizeof(line));
  idx = (idx + 1) % (sizeof(SAMPLES) / sizeof(SAMPLES[0]));

  g_stats.sim.count++;
  g_stats.sim.lastRx = millis();
  hub_publish0183(Source::Sim, line);
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "stats.h"
#include "notify.h"

Stats g_stats;

static void updateRate(PortStats& p, float dt) {
  p.rate = (p.count - p.prevCount) / dt;
  p.prevCount = p.count;
}

void stats_tick() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < 1000) return;
  float dt = (now - last) / 1000.0f;
  last = now;
  updateRate(g_stats.in1, dt);
  updateRate(g_stats.in2, dt);
  updateRate(g_stats.n2k, dt);
  updateRate(g_stats.sim, dt);

  // AIS muet depuis 5 min alors qu'il fonctionnait : récepteur éteint, câble débranché ?
  static bool silent = false;
  bool nowSilent = g_stats.aisTotal > 0 && now - g_stats.aisLast > 300000;
  if (nowSilent && !silent)
    notify(NotifyLevel::Warning, "ais:silence", "Plus aucune trame AIS depuis 5 minutes : recepteur AIS eteint ?");
  silent = nowSilent;
}

const char* stats_wifiReasonText(uint8_t reason) {
  switch (reason) {
    case 0: return "-";
    case 2: case 15: case 202: case 204: return "mot de passe refuse";
    case 201: return "reseau introuvable";
    case 8: return "deconnecte";
    case 200: return "signal perdu";
    case 203: return "association refusee";
    default: return "erreur";
  }
}

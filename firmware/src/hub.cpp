// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "hub.h"
#include "config.h"
#include "net.h"
#include "nmea_util.h"
#include "ownship.h"
#include "stats.h"
#include "usb_out.h"

// --- Dédoublonnage AIS -------------------------------------------------------
// Une même phrase peut arriver par le 0183 et par le N2K (même récepteur sur les deux bus).
// On mémorise l'empreinte des dernières phrases AIS pendant DEDUP_WINDOW_MS.
// L'empreinte ignore le talker (!AI / !AB / !BS…) : on hache à partir de "VDM,".
static constexpr int DEDUP_SLOTS = 64;
static constexpr uint32_t DEDUP_WINDOW_MS = 3000;
static uint32_t s_hash[DEDUP_SLOTS];
static uint32_t s_time[DEDUP_SLOTS];
static int s_next = 0;

static uint32_t fnv1a(const char* s) {
  uint32_t h = 2166136261u;
  for (; *s && *s != '*'; s++) h = (h ^ (uint8_t)*s) * 16777619u;
  return h;
}

static bool dedupSeen(const char* line) {
  uint32_t h = fnv1a(line + 3);
  uint32_t now = millis();
  for (int i = 0; i < DEDUP_SLOTS; i++) {
    if (s_hash[i] == h && now - s_time[i] < DEDUP_WINDOW_MS) return true;
  }
  s_hash[s_next] = h;
  s_time[s_next] = now;
  s_next = (s_next + 1) % DEDUP_SLOTS;
  return false;
}

// --- Choix de la source AIS pour les agrégateurs ------------------------------------
// L'AIS converti depuis le N2K n'est pas identique bit à bit à l'original (état radio perdu) :
// le dédoublonnage par empreinte ne reconnaît pas les doublons 0183 / N2K. On préfère donc l'AIS brut
// du 0183 tant qu'il arrive, et on ne prend l'AIS du N2K que si le 0183 est muet depuis AIS_0183_TIMEOUT_MS.
static constexpr uint32_t AIS_0183_TIMEOUT_MS = 30000;
static uint32_t s_lastAis0183 = 0;

// --- Routage -----------------------------------------------------------------
void hub_publish0183(Source src, const char* line) {
  bool ais = nmea_isAis(line);
  if (ais) {
    g_stats.aisTotal++;
    g_stats.aisLast = millis();
    if (src == Source::In1 || src == Source::In2) s_lastAis0183 = millis();
  }

  // Destination 2 : diffusion locale (WiFi TCP/UDP, USB) — tout le trafic
  net_sendLocal(line);
  usb_send(line);

  // TODO routage inter-bus : sorties 0183 (out0183_write) et N2K selon les filtres configurés,
  //      avec anti-boucle (ne jamais renvoyer une phrase vers le bus d'où elle vient).

  // Position, cap et vitesse de notre bateau, pour les trames générées
  if (!ais) {
    ownship_feed0183(line, src == Source::Sim);
    return;
  }

  // Destination 1 : agrégateurs AIS (MarineTraffic…) — AIS réel uniquement
  if (src == Source::Sim) return;                         // jamais de trames de test chez MarineTraffic
  char rewritten[100];
  if (nmea_isOwnShip(line)) {
    ownship_onTransponder();
    if (!ownship_relayTransponder()) return;   // confidentialité, ou trames générées à la place
    // !AIVDO -> !AIVDM : pour l'agrégateur, c'est une réception comme une autre
    size_t n = strlen(line);
    if (n >= sizeof(rewritten)) return;
    memcpy(rewritten, line, n + 1);
    rewritten[5] = 'M';
    char* star = strrchr(rewritten, '*');
    if (!star) return;
    *star = 0;
    char body[100];
    memcpy(body, rewritten, strlen(rewritten) + 1);
    nmea_finalize(body, rewritten, sizeof(rewritten));
    line = rewritten;
  }
  if (src == Source::N2K && s_lastAis0183 && millis() - s_lastAis0183 < AIS_0183_TIMEOUT_MS) {
    g_stats.aisN2kSkipped++;
    return;
  }
  if (dedupSeen(line)) {
    g_stats.aisDuplicates++;
    return;
  }
  net_sendAggregators(line);
}

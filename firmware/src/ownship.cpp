// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "ownship.h"
#include <AisOwnShip.h>
#include <sys/time.h>
#include "capture.h"
#include "config.h"
#include "diag.h"
#include "log.h"
#include "net.h"
#include "notify.h"
#include "rtc.h"

static constexpr uint32_t TRANSPONDER_TIMEOUT_MS = 120000;   // mode auto : transpondeur considéré muet
static constexpr uint32_t NOFIX_NOTIFY_MS = 120000;          // délai avant d'alerter "pas de GPS"

static ais::OwnShipReporter s_rep;
static uint32_t s_lastVdo = 0;
static bool s_vdoSeen = false;
static uint32_t s_sent = 0;
static char s_last[90] = "";
static uint32_t s_lastAt = 0;
static uint32_t s_noFixSince = 0;
static bool s_noFixNotified = false;
static bool s_generating = false;

static bool transponderActive() { return s_vdoSeen && millis() - s_lastVdo < TRANSPONDER_TIMEOUT_MS; }

static bool generateNow() {
  switch (g_cfg.ownShipMode) {
    case OS_GPS: return true;
    case OS_AUTO: return !transponderActive();
    default: return false;
  }
}

void ownship_init() {
  ais::OwnShipConfig c;
  c.mmsi = g_cfg.osMmsi;
  strlcpy(c.name, g_cfg.osName.c_str(), sizeof(c.name));
  strlcpy(c.callsign, g_cfg.osCallsign.c_str(), sizeof(c.callsign));
  c.shipType = g_cfg.osType;
  c.length = g_cfg.osLength;
  c.beam = g_cfg.osBeam;
  c.antennaFromBow = g_cfg.osAntBow;
  c.antennaFromPort = g_cfg.osAntPort;
  s_rep.configure(c);
  s_noFixSince = millis();

  if (g_cfg.ownShipMode == OS_GPS || g_cfg.ownShipMode == OS_AUTO) {
    if (!ais::OwnShipReporter::validMmsi(c.mmsi))
      notify(NotifyLevel::Warning, "own:mmsi", "Notre bateau : MMSI %lu invalide, aucune trame generee",
             (unsigned long)c.mmsi);
    else
      LOG("Notre bateau : MMSI %lu, trames générées depuis le GPS", (unsigned long)c.mmsi);
  }
}

void ownship_feed0183(const char* line, bool simulated) { s_rep.feed0183(line, millis(), simulated); }
void ownship_feedN2k(const tN2kMsg& msg) { s_rep.feedN2k(msg, millis()); }

void ownship_onTransponder() {
  s_lastVdo = millis();
  s_vdoSeen = true;
}

bool ownship_relayTransponder() {
  return g_cfg.ownShipMode == OS_TRANSPONDER || g_cfg.ownShipMode == OS_AUTO;
}

static void onSentence(const char* s, void*) {
  strlcpy(s_last, s, sizeof(s_last));
  s_lastAt = millis();
  diag_recordOwnship(s);
  capture_ownship(s);
  if (s_rep.simulatedFix()) return;   // position du simulateur : affichée, jamais envoyée
  net_sendAggregators(s);
  s_sent++;
}

// Horloge de la passerelle réglée sur l'heure UTC du GPS (journal, archives de diagnostic)
static void syncClock() {
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck < 10000) return;
  lastCheck = millis();
  int64_t gps;
  if (!s_rep.utcEpoch(millis(), gps)) return;
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  if (llabs((long long)(tv.tv_sec - gps)) <= 2) return;
  bool first = tv.tv_sec < 1700000000;
  tv.tv_sec = (time_t)gps;
  tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
  rtc_set(tv.tv_sec);   // la RTC garde l'heure pour le prochain démarrage sans GPS
  if (first) LOG("Horloge reglee sur l'heure UTC du GPS");
}

void ownship_loop() {
  syncClock();
  bool gen = generateNow();
  if (gen != s_generating) {
    s_generating = gen;
    if (g_cfg.ownShipMode == OS_AUTO)
      LOG("Notre bateau : %s", gen ? "transpondeur muet, trames générées depuis le GPS" : "relais du transpondeur");
    if (gen) s_rep.forceAll();
  }
  if (!gen) return;

  uint32_t now = millis();
  // Pas de position GPS depuis 2 min : on prévient une fois (rien n'est envoyé à MarineTraffic)
  if (s_rep.hasFix(now)) {
    s_noFixSince = now;
    s_noFixNotified = false;
  } else if (!s_noFixNotified && now - s_noFixSince > NOFIX_NOTIFY_MS &&
             ais::OwnShipReporter::validMmsi(s_rep.config().mmsi)) {
    s_noFixNotified = true;
    notify(NotifyLevel::Warning, "own:gps",
           "Notre bateau : aucune position GPS valide (0183 RMC/GGA ou N2K 129029/129025), position non transmise");
  }
  s_rep.poll(now, onSentence, nullptr);
}

const char* ownship_stateText() {
  uint32_t now = millis();
  switch (g_cfg.ownShipMode) {
    case OS_OFF: return "non transmis";
    case OS_TRANSPONDER: return transponderActive() ? "relais du transpondeur" : "transpondeur muet";
    default: break;
  }
  if (!s_generating) return "relais du transpondeur";
  switch (s_rep.state(now)) {
    case ais::OwnShipReporter::State::BadMmsi: return "MMSI invalide";
    case ais::OwnShipReporter::State::NoFix: return "pas de position GPS";
    default: return s_rep.simulatedFix() ? "position du simulateur (non envoyee)" : "trames generees";
  }
}

uint32_t ownship_sent() { return s_sent; }
const char* ownship_lastSentence() { return s_last; }
uint32_t ownship_lastAt() { return s_lastAt; }

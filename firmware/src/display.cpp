// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "display.h"
#include <U8g2lib.h>
#include <WiFi.h>
#include <Wire.h>
#include "i2c_bus.h"
#include "config.h"
#include "log.h"
#include "notify.h"
#include "pins.h"
#include "stats.h"

static constexpr uint32_t PROBE_PERIOD_MS = 5000;
static constexpr uint32_t SLEEP_AFTER_MS = 120000;
static constexpr uint32_t REFRESH_MS = 500;
static constexpr uint32_t NO_AIS_ALERT_MS = 300000;

enum Page : uint8_t { P_STATUS, P_NOTIF, P_WIFI, P_INTERNET, P_AP, P_0183, P_N2K, P_USB, P_COUNT };

static U8G2* s_d = nullptr;
static bool s_present = false;
static uint8_t s_addr = 0;
static uint8_t s_page = P_STATUS;
static bool s_sleeping = false;
static uint32_t s_lastActivity = 0, s_lastProbe = 0, s_lastDraw = 0;
static uint32_t s_errMask = 0;
static int s_lastUnacked = 0;

// Adresse de la console web : réseau du bord si connecté, sinon point d'accès de la passerelle
static String consoleUrl() {
  return "http://" + (g_stats.staConnected ? WiFi.localIP() : WiFi.softAPIP()).toString();
}

static bool probe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

static void wake() {
  s_lastActivity = millis();
  if (s_sleeping && s_present) s_d->setPowerSave(0);
  s_sleeping = false;
}

static void attachIfPresent() {
  uint8_t addr = probe(0x3C) ? 0x3C : (probe(0x3D) ? 0x3D : 0);
  if (!addr) return;
  if (!s_d) {
    if (g_cfg.displaySh1106) s_d = new U8G2_SH1106_128X64_NONAME_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);
    else s_d = new U8G2_SSD1306_128X64_NONAME_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);
  }
  s_d->setI2CAddress(addr << 1);
  s_d->begin();   // ré-initialisation complète : l'écran vient peut-être d'être branché
  s_present = true;
  s_addr = addr;
  s_sleeping = false;
  s_lastActivity = millis();
  LOG("Écran détecté en 0x%02X (%s)", addr, g_cfg.displaySh1106 ? "SH1106" : "SSD1306");
}

void display_init() {   // Wire est initialisé par main (bus partagé avec la RTC et le TCA9554)
  if (!BOARD_HAS_I2C) return;
  I2cLock lock;
  if (!lock.ok()) return;
  attachIfPresent();
  s_lastProbe = millis();
  if (!g_cfg.configured) s_page = P_AP;
}

void display_onButton() {
  if (!s_present) return;
  I2cLock lock;
  if (!lock.ok()) return;
  if (s_sleeping) wake();
  else {
    s_page = (s_page + 1) % P_COUNT;
    s_lastActivity = millis();
  }
  s_lastDraw = 0;   // redessiner tout de suite
}

// Erreurs qui réveillent l'écran (bits)
static uint32_t computeErrors() {
  uint32_t e = 0;
  bool staWanted = false;
  for (auto& c : g_cfg.sta) staWanted |= !c.ssid.isEmpty();
  if (staWanted && !g_stats.staConnected) e |= 1;
  if (g_stats.staConnected && !g_stats.internetOk) e |= 2;
  if (millis() > NO_AIS_ALERT_MS && millis() - g_stats.aisLast > NO_AIS_ALERT_MS) e |= 4;
  return e;
}

static void line(int row, const char* fmt, ...) {
  char buf[32];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  s_d->drawStr(0, 9 + row * 10, buf);
}

static void draw() {
  s_d->clearBuffer();
  s_d->setFont(u8g2_font_6x10_tf);   // 21 caractères x 6 lignes
  char title[24];
  static const char* names[P_COUNT] = {"ETAT", "NOTIFICATIONS", "WIFI", "INTERNET", "POINT D'ACCES", "NMEA 0183", "NMEA 2000", "USB"};
  snprintf(title, sizeof(title), "%s %d/%d", names[s_page], s_page + 1, P_COUNT);
  s_d->drawStr(0, 9, title);
  s_d->drawHLine(0, 11, 128);

  switch (s_page) {
    case P_STATUS:
      line(1, "WiFi  %s", g_stats.staConnected ? "OK" : "--");
      line(2, "Net   %s", g_stats.internetOk ? "OK" : "--");
      line(3, "AIS   %lu", (unsigned long)g_stats.aisTotal);
      line(4, "0183 %.0f/s N2K %.0f/s", g_stats.in1.rate + g_stats.in2.rate, g_stats.n2k.rate);
      if (notify_unacked() > 0) line(5, "! %d notification(s)", notify_unacked());
      else line(5, "Up %lu min", (unsigned long)(millis() / 60000));
      break;
    case P_NOTIF: {
      int n = notify_unacked();
      const Notification* last = notify_latestUnacked();
      if (!n || !last) {
        line(1, "Aucune nouvelle");
        line(2, "notification");
        break;
      }
      line(1, "%d non lue(s) [%s]", n, notify_levelText(last->level));
      line(2, "%.21s", last->text);
      if (strlen(last->text) > 21) line(3, "%.21s", last->text + 21);
      line(4, "Details : console web");
      line(5, "%.21s", consoleUrl().c_str());
      break;
    }
    case P_WIFI:
      if (g_stats.staConnected) {
        line(1, "%.21s", g_stats.staSsid.c_str());
        line(2, "%s", WiFi.localIP().toString().c_str());
        line(3, "Signal %d dBm", g_stats.rssi);
      } else {
        line(1, "Non connecte");
        line(2, "%s", stats_wifiReasonText(g_stats.staLastReason));
      }
      break;
    case P_INTERNET:
      line(1, "Internet %s", g_stats.internetOk ? "OK" : "KO");
      for (int i = 0, r = 2; i < MAX_DEST && r < 6; i++) {
        if (!g_cfg.dest[i].enabled) continue;
        line(r++, "%.10s %lu%s", g_cfg.dest[i].name.c_str(), (unsigned long)g_stats.dest[i].sent,
             g_stats.dest[i].resolved ? "" : " ?");
      }
      break;
    case P_AP:
      line(1, "%.21s", g_cfg.apSsid.c_str());
      line(2, "Mdp %s", g_cfg.apPass.c_str());
      line(3, "http://%s", WiFi.softAPIP().toString().c_str());
      line(4, "Clients %u", g_stats.apClients);
      if (!g_cfg.configured) line(5, "A CONFIGURER");
      break;
    case P_0183:
      line(1, "IN1 %.1f/s err %lu", g_stats.in1.rate, (unsigned long)g_stats.in1.errors);
      line(2, "%.21s", g_stats.in1.last);
      if (BOARD_0183_INPUTS >= 2) {
        line(3, "IN2 %.1f/s err %lu", g_stats.in2.rate, (unsigned long)g_stats.in2.errors);
        line(4, "%.21s", g_stats.in2.last);
      }
      if (g_cfg.simulator) line(5, "SIMULATEUR ACTIF");
      break;
    case P_N2K:
      line(1, "Etat %s", g_stats.n2kState);
      line(2, "%.0f trames/s", g_stats.n2k.rate);
      line(3, "%u equipements", g_stats.n2kDevices);
      line(4, "AIS %lu err %lu", (unsigned long)g_stats.n2kAis, (unsigned long)g_stats.n2kAisFailed);
      line(5, "Err bus %lu", (unsigned long)g_stats.n2kBusErrors);
      break;
    case P_USB:
      line(1, "Port COM %s", g_stats.usbConnected ? "ouvert" : "ferme");
      line(2, "%lu octets", (unsigned long)g_stats.usbBytes);
      line(3, "TCP clients %u", g_stats.tcpClients);
      break;
  }
  s_d->sendBuffer();
}

void display_loop() {
  if (!BOARD_HAS_I2C) return;
  I2cLock lock(50);   // bus pris par les sorties : on dessinera au prochain tour
  if (!lock.ok()) return;
  uint32_t now = millis();

  // Détection / perte de l'écran
  if (now - s_lastProbe > PROBE_PERIOD_MS) {
    s_lastProbe = now;
    if (!s_present) attachIfPresent();
    else if (!probe(s_addr)) {
      s_present = false;
      LOG("Écran débranché");
    }
  }
  if (!s_present) return;

  // Nouvelle erreur : réveil sur la page d'état
  // Nouvelle notification : réveil sur la page Notifications
  int unacked = notify_unacked();
  if (unacked > s_lastUnacked) {
    wake();
    s_page = P_NOTIF;
    s_lastDraw = 0;
  }
  s_lastUnacked = unacked;

  uint32_t err = computeErrors();
  if (err & ~s_errMask) {
    wake();
    s_page = P_STATUS;
  }
  s_errMask = err;

  // Veille (jamais avant la première configuration)
  if (!s_sleeping && g_cfg.configured && now - s_lastActivity > SLEEP_AFTER_MS) {
    s_d->setPowerSave(1);
    s_sleeping = true;
  }
  if (s_sleeping) return;

  if (now - s_lastDraw >= REFRESH_MS) {
    s_lastDraw = now;
    draw();
  }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "provision.h"
#include <Arduino.h>
#include <ETH.h>
#include <WiFi.h>
#include "auth.h"
#include "config.h"
#include "log.h"
#include "pins.h"
#include "stats.h"
#include "version.h"

static constexpr uint32_t SESSION_MS = 60000;
static constexpr uint32_t UNCONFIGURED_REMINDER_MS = 10000;
static constexpr size_t PROV_LINE_MAX = 300;

static char s_line[PROV_LINE_MAX + 1];
static size_t s_len = 0;
static bool s_overflow = false;
static uint32_t s_lastCmd = 0;
static uint32_t s_lastReminder = 0;
static uint32_t s_restartAt = 0;

// Réglages reçus, appliqués seulement par APPLY
struct Pending {
  bool has[MAX_STA * 2 + 2] = {};
  String sta[MAX_STA][2];   // ssid, mot de passe
  String apPass;
  String adminPass;
};
static Pending* s_p = nullptr;

static String pctEncode(const String& s) {
  static const char* H = "0123456789ABCDEF";
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = (uint8_t)s[i];
    if (c <= 0x20 || c >= 0x7F || c == '%' || c == '=') {
      o += '%';
      o += H[c >> 4];
      o += H[c & 15];
    } else {
      o += (char)c;
    }
  }
  return o;
}

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static bool pctDecode(const char* s, String& out) {
  out = "";
  for (; *s; s++) {
    if (*s != '%') {
      out += *s;
      continue;
    }
    int h = hexVal(s[1]), l = h < 0 ? -1 : hexVal(s[2]);
    if (l < 0) return false;
    out += (char)(h * 16 + l);
    s += 2;
  }
  return true;
}

static void reply(const String& s) {
  Serial.print("#AISGW ");
  Serial.print(s);
  Serial.print("\r\n");
}

static void sendInfo() {
  reply("INFO fw=" + String(FW_VERSION) + " configured=" + (g_cfg.configured ? "1" : "0") +
        " admin=" + (auth_hasPassword() ? "1" : "0") + " ap=" + pctEncode(g_cfg.apSsid));
}

void prov_printNet() {
  if (!Serial) return;
  String wifi = g_stats.staConnected ? pctEncode(g_stats.staSsid) : String("-");
  String ip = g_stats.staConnected ? WiFi.localIP().toString() : String("-");
  String eth = g_stats.ethUp ? ETH.localIP().toString() : String("-");
  String why = g_stats.staLastReason ? pctEncode(stats_wifiReasonText(g_stats.staLastReason)) : String("-");
  reply("NET wifi=" + wifi + " ip=" + ip + " eth=" + eth + " last_wifi_error=" + why + " url=http://passerelle.local");
}

static String validate() {
  bool adminAfter = auth_hasPassword() || s_p->has[MAX_STA * 2 + 1];
  if (!adminAfter) return "admin_required";
  if (s_p->has[MAX_STA * 2 + 1] && s_p->adminPass.length() < AUTH_MIN_LEN) return "admin_too_short";
  if (s_p->has[MAX_STA * 2] && (s_p->apPass.length() < 8 || s_p->apPass.length() > 63)) return "ap_pass_length";
  for (int i = 0; i < MAX_STA; i++) {
    if (s_p->has[i * 2] && s_p->sta[i][0].length() > 32) return "ssid_too_long";
    if (s_p->has[i * 2 + 1]) {
      size_t n = s_p->sta[i][1].length();
      if (n && (n < 8 || n > 63)) return "wifi_pass_length";
    }
  }
  return "";
}

static void apply() {
  if (!s_p) {
    s_p = new Pending();
  }
  String err = validate();
  if (!err.isEmpty()) {
    reply("ERR " + err);
    return;
  }
  for (int i = 0; i < MAX_STA; i++) {
    if (s_p->has[i * 2]) {
      g_cfg.sta[i].ssid = s_p->sta[i][0];
      if (g_cfg.sta[i].ssid.isEmpty()) g_cfg.sta[i].pass = "";
    }
    if (s_p->has[i * 2 + 1] && !g_cfg.sta[i].ssid.isEmpty()) g_cfg.sta[i].pass = s_p->sta[i][1];
  }
  if (s_p->has[MAX_STA * 2]) g_cfg.apPass = s_p->apPass;
  if (s_p->has[MAX_STA * 2 + 1]) auth_setPassword(s_p->adminPass);
  g_cfg.configured = true;
  config_save();
  delete s_p;
  s_p = nullptr;
  LOG("Réglages reçus par l'USB, redémarrage");
  reply("OK restart");
  Serial.flush();
  s_restartAt = millis() + 500;
}

static void set(const char* arg) {
  const char* eq = strchr(arg, '=');
  if (!eq) {
    reply("ERR syntax");
    return;
  }
  String key(arg, eq - arg), val;
  if (!pctDecode(eq + 1, val)) {
    reply("ERR encoding");
    return;
  }
  if (!s_p) s_p = new Pending();
  int idx = -1;
  for (int i = 0; i < MAX_STA; i++) {
    if (key == "sta" + String(i + 1) + "_ssid") idx = i * 2;
    if (key == "sta" + String(i + 1) + "_pass") idx = i * 2 + 1;
  }
  if (idx >= 0) s_p->sta[idx / 2][idx % 2] = val;
  else if (key == "ap_pass") {
    idx = MAX_STA * 2;
    s_p->apPass = val;
  } else if (key == "admin_pass") {
    idx = MAX_STA * 2 + 1;
    s_p->adminPass = val;
  } else {
    reply("ERR unknown_key");
    return;
  }
  s_p->has[idx] = true;
  reply("OK " + key);
}

static void handleLine() {
  s_line[s_len] = 0;
  if (strncmp(s_line, "#AISGW ", 7) != 0) return;   // phrase NMEA du PC ou bruit : ignorée pour l'instant
  const char* cmd = s_line + 7;
  s_lastCmd = millis();
  if (!strcmp(cmd, "HELLO")) sendInfo();
  else if (!strcmp(cmd, "GET")) {
    sendInfo();
    reply("AP ssid=" + pctEncode(g_cfg.apSsid) + " pass=" + pctEncode(g_cfg.apPass));
    prov_printNet();
  } else if (!strncmp(cmd, "SET ", 4)) set(cmd + 4);
  else if (!strcmp(cmd, "APPLY")) apply();
  else reply("ERR unknown_command");
}

void prov_feed(char c) {
  if (c == '\r') return;
  if (c == '\n') {
    if (!s_overflow) handleLine();
    s_len = 0;
    s_overflow = false;
    return;
  }
  if (s_len < PROV_LINE_MAX) s_line[s_len++] = c;
  else s_overflow = true;
}

void prov_loop() {
  if (s_restartAt && (int32_t)(millis() - s_restartAt) >= 0) ESP.restart();
  if (!g_cfg.configured && Serial && millis() - s_lastReminder > UNCONFIGURED_REMINDER_MS) {
    s_lastReminder = millis();
    reply("UNCONFIGURED ap=" + pctEncode(g_cfg.apSsid) + " pass=" + pctEncode(g_cfg.apPass) +
          " url=http://192.168.4.1");
  }
  if (s_p && !prov_active()) {   // échange abandonné : on oublie les réglages reçus
    delete s_p;
    s_p = nullptr;
  }
}

bool prov_active() { return s_lastCmd && millis() - s_lastCmd < SESSION_MS; }

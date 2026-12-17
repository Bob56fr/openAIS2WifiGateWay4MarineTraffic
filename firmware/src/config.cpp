// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "config.h"
#include <Preferences.h>
#include "log.h"

Config g_cfg;

static Preferences prefs;
static const char* NS = "gw";

static String randomPassword() {
  // sans caractères ambigus (0/O, 1/l/I) : il sera recopié depuis l'écran
  static const char charset[] = "abcdefghjkmnpqrstuvwxyz23456789";
  String p;
  for (int i = 0; i < 8; i++) p += charset[esp_random() % (sizeof(charset) - 1)];
  return p;
}

static String defaultApSsid() {
  uint64_t mac = ESP.getEfuseMac();
  char buf[20];
  snprintf(buf, sizeof(buf), "AIS-GW-%02X%02X", (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  return String(buf);
}

void config_load() {
  prefs.begin(NS, true);
  g_cfg.configured = prefs.getBool("configured", false);
  g_cfg.apSsid = prefs.getString("apSsid", "");
  g_cfg.apPass = prefs.getString("apPass", "");
  g_cfg.admSalt = prefs.getString("admSalt", "");
  g_cfg.admHash = prefs.getString("admHash", "");
  for (int i = 0; i < MAX_STA; i++) {
    g_cfg.sta[i].ssid = prefs.getString(("s" + String(i) + "id").c_str(), "");
    g_cfg.sta[i].pass = prefs.getString(("s" + String(i) + "pw").c_str(), "");
  }
  for (int i = 0; i < MAX_DEST; i++) {
    String k = "d" + String(i);
    g_cfg.dest[i].name = prefs.getString((k + "nm").c_str(), i == 0 ? "MarineTraffic" : "");
    g_cfg.dest[i].host = prefs.getString((k + "h").c_str(), "");
    g_cfg.dest[i].port = prefs.getUShort((k + "p").c_str(), 0);
    g_cfg.dest[i].enabled = prefs.getBool((k + "en").c_str(), false);
  }
  g_cfg.in1Baud = prefs.getULong("in1Baud", 38400);
  g_cfg.in2Baud = prefs.getULong("in2Baud", 4800);
  g_cfg.in1Invert = prefs.getBool("in1Inv", false);
  g_cfg.in2Invert = prefs.getBool("in2Inv", false);
  // "ownShip" (v0.1, case à cocher !AIVDO) -> mode transpondeur
  g_cfg.ownShipMode = prefs.getUChar("osMode", prefs.getBool("ownShip", false) ? OS_TRANSPONDER : OS_OFF);
  g_cfg.osMmsi = prefs.getULong("osMmsi", 0);
  g_cfg.osName = prefs.getString("osName", "");
  g_cfg.osCallsign = prefs.getString("osCall", "");
  g_cfg.osType = prefs.getUChar("osType", 37);
  g_cfg.osLength = prefs.getUShort("osLen", 0);
  g_cfg.osBeam = prefs.getUShort("osBeam", 0);
  g_cfg.osAntBow = prefs.getUShort("osAntB", 0);
  g_cfg.osAntPort = prefs.getUShort("osAntP", 0);
  g_cfg.udpBroadcast = prefs.getBool("udpBc", true);
  g_cfg.udpPort = prefs.getUShort("udpPort", 10110);
  g_cfg.tcpPort = prefs.getUShort("tcpPort", 10110);
  g_cfg.displaySh1106 = prefs.getBool("sh1106", false);
  g_cfg.simulator = prefs.getBool("sim", false);
  // Entrées : blocs de taille fixe ; taille différente (autre version du firmware) = réglages par défaut
  g_cfg.io = IoConfig();
  if (prefs.getBytesLength("ioIn") == sizeof(g_cfg.io.in)) prefs.getBytes("ioIn", g_cfg.io.in, sizeof(g_cfg.io.in));
  if (prefs.getBytesLength("ioName") == sizeof(g_cfg.io.name))
    prefs.getBytes("ioName", g_cfg.io.name, sizeof(g_cfg.io.name));
  for (auto& n : g_cfg.io.name) n[IO_NAME_LEN - 1] = 0;
  g_cfg.io.reminderMin = prefs.getUShort("ioRem", 10);
  g_cfg.ioArmed = prefs.getBool("ioArm", false);
  prefs.end();

  // Premier démarrage : identifiants du point d'accès générés et mémorisés
  if (g_cfg.apSsid.isEmpty() || g_cfg.apPass.length() < 8) {
    g_cfg.apSsid = defaultApSsid();
    g_cfg.apPass = randomPassword();
    config_save();
    LOG("Premier démarrage : AP %s / %s", g_cfg.apSsid.c_str(), g_cfg.apPass.c_str());
  }
}

void config_save() {
  prefs.begin(NS, false);
  prefs.putBool("configured", g_cfg.configured);
  prefs.putString("apSsid", g_cfg.apSsid);
  prefs.putString("apPass", g_cfg.apPass);
  prefs.putString("admSalt", g_cfg.admSalt);
  prefs.putString("admHash", g_cfg.admHash);
  for (int i = 0; i < MAX_STA; i++) {
    prefs.putString(("s" + String(i) + "id").c_str(), g_cfg.sta[i].ssid);
    prefs.putString(("s" + String(i) + "pw").c_str(), g_cfg.sta[i].pass);
  }
  for (int i = 0; i < MAX_DEST; i++) {
    String k = "d" + String(i);
    prefs.putString((k + "nm").c_str(), g_cfg.dest[i].name);
    prefs.putString((k + "h").c_str(), g_cfg.dest[i].host);
    prefs.putUShort((k + "p").c_str(), g_cfg.dest[i].port);
    prefs.putBool((k + "en").c_str(), g_cfg.dest[i].enabled);
  }
  prefs.putULong("in1Baud", g_cfg.in1Baud);
  prefs.putULong("in2Baud", g_cfg.in2Baud);
  prefs.putBool("in1Inv", g_cfg.in1Invert);
  prefs.putBool("in2Inv", g_cfg.in2Invert);
  prefs.remove("ownShip");
  prefs.putUChar("osMode", g_cfg.ownShipMode);
  prefs.putULong("osMmsi", g_cfg.osMmsi);
  prefs.putString("osName", g_cfg.osName);
  prefs.putString("osCall", g_cfg.osCallsign);
  prefs.putUChar("osType", g_cfg.osType);
  prefs.putUShort("osLen", g_cfg.osLength);
  prefs.putUShort("osBeam", g_cfg.osBeam);
  prefs.putUShort("osAntB", g_cfg.osAntBow);
  prefs.putUShort("osAntP", g_cfg.osAntPort);
  prefs.putBool("udpBc", g_cfg.udpBroadcast);
  prefs.putUShort("udpPort", g_cfg.udpPort);
  prefs.putUShort("tcpPort", g_cfg.tcpPort);
  prefs.putBool("sh1106", g_cfg.displaySh1106);
  prefs.putBool("sim", g_cfg.simulator);
  prefs.putBytes("ioIn", g_cfg.io.in, sizeof(g_cfg.io.in));
  prefs.putBytes("ioName", g_cfg.io.name, sizeof(g_cfg.io.name));
  prefs.putUShort("ioRem", g_cfg.io.reminderMin);
  prefs.putBool("ioArm", g_cfg.ioArmed);
  prefs.end();
}

void config_saveArmed() {
  prefs.begin(NS, false);
  prefs.putBool("ioArm", g_cfg.ioArmed);
  prefs.end();
}

static String tq(const String& s) {   // chaîne TOML entre guillemets
  String o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t)c >= 0x20) o += c;
  }
  return o + "\"";
}

static const char* yes(bool b) { return b ? "true" : "false"; }

String config_toml(bool hideOwn) {
  static const char* modes[] = {"off", "transponder", "gps", "auto"};
  String t;
  t.reserve(1500);
  t += "# Passerelle AIS - configuration (mots de passe masques)\n\n[boat]\n";
  if (hideOwn) {
    t += "# identite masquee a l'export\n";
  } else {
    t += "mmsi = " + String(g_cfg.osMmsi) + "\nname = " + tq(g_cfg.osName) + "\ncallsign = " + tq(g_cfg.osCallsign) + "\n";
  }
  t += "type = " + String(g_cfg.osType) + "\nlength_m = " + String(g_cfg.osLength) + "\nbeam_m = " +
       String(g_cfg.osBeam) + "\ngps_antenna = { from_bow_m = " + String(g_cfg.osAntBow) +
       ", from_port_m = " + String(g_cfg.osAntPort) + " }\nreport_mode = \"" +
       modes[g_cfg.ownShipMode <= OS_AUTO ? g_cfg.ownShipMode : 0] + "\"\n\n[wifi]\nnetworks = [\n";
  for (int i = 0; i < MAX_STA; i++) {
    if (g_cfg.sta[i].ssid.isEmpty()) continue;
    t += "  { ssid = " + tq(g_cfg.sta[i].ssid) + ", password = \"***\" },\n";
  }
  t += "]\naccess_point = { ssid = " + tq(g_cfg.apSsid) + ", password = \"***\" }\n";
  t += String("\n[console]\nadmin_password = ") + (g_cfg.admHash.isEmpty() ? "\"\"   # pas encore choisi" : "\"***\"") +
       "\n";
  for (int i = 0; i < MAX_DEST; i++) {
    const AisDest& d = g_cfg.dest[i];
    if (d.host.isEmpty() && !d.enabled) continue;
    t += "\n[[aggregator]]\nname = " + tq(d.name) + "\nhost = " + tq(d.host) + "\nport = " + String(d.port) +
         "\nenabled = " + yes(d.enabled) + "\n";
  }
  t += "\n[nmea0183]\nin1 = { baud = " + String(g_cfg.in1Baud) + ", invert = " + yes(g_cfg.in1Invert) +
       " }\nin2 = { baud = " + String(g_cfg.in2Baud) + ", invert = " + yes(g_cfg.in2Invert) + " }\n";
  t += "\n[local]\ntcp_port = " + String(g_cfg.tcpPort) + "\nudp_broadcast = " + yes(g_cfg.udpBroadcast) +
       "\nudp_port = " + String(g_cfg.udpPort) + "\n";
  static const char* roles[] = {"off", "alarm", "armed", "counter", "ack_button"};
  t += "\n[alarms]\nreminder_min = " + String(g_cfg.io.reminderMin) + "\narmed = " + yes(g_cfg.ioArmed) + "\n";
  for (int i = 0; i < IO_INPUTS; i++) {
    const alarms::InputConfig& c = g_cfg.io.in[i];
    if (c.role == 0 && !g_cfg.io.name[i][0]) continue;
    String outs;
    for (int b = 0; b < 8; b++)
      if (c.outputs & (1 << b)) {
        if (!outs.isEmpty()) outs += ", ";
        outs += String(b + 1);
      }
    t += "\n[[input]]\nnumber = " + String(i + 1) + "\nname = " + tq(g_cfg.io.name[i]) + "\nrole = \"" +
         roles[c.role < alarms::ROLE_COUNT ? c.role : 0] + "\"\ncontact = \"" + (c.normallyClosed ? "nc" : "no") +
         "\"\ndelay_s = " + String(c.delayS) + "\npriority = \"" + (c.priority ? "warning" : "urgent") +
         "\"\noutputs = [" + outs + "]\n";
    if (c.role == (uint8_t)alarms::Role::Counter) t += "max_per_hour = " + String(c.maxPerHour) + "\n";
  }
  t += "\n[misc]\ndisplay_sh1106 = " + String(yes(g_cfg.displaySh1106)) + "\nsimulator = " + yes(g_cfg.simulator) + "\n";
  return t;
}

void config_factoryReset() {
  prefs.begin(NS, false);
  prefs.clear();
  prefs.end();
  LOG("Configuration usine restaurée");
}

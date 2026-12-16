// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "net.h"
#include <ESPmDNS.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include "config.h"
#include "log.h"
#include "notify.h"
#include "stats.h"

static constexpr int MAX_TCP_CLIENTS = 4;
static constexpr uint32_t STA_ATTEMPT_MS = 15000;       // durée d'une tentative par réseau
static constexpr uint32_t RESOLVE_PERIOD_MS = 600000;   // nouvelle résolution DNS des agrégateurs

static WiFiServer s_tcp;
static WiFiClient s_clients[MAX_TCP_CLIENTS];
static WiFiUDP s_udp;

static IPAddress s_destIp[MAX_DEST];
static int s_staIdx = -1;
static uint32_t s_staAttemptAt = 0;
static bool s_wasConnected = false;
static uint32_t s_lastResolve = 0;
static volatile bool s_authFailPending = false;
static volatile char s_authFailSsid[33];

// --- Utilitaires -------------------------------------------------------------
static IPAddress broadcastOf(IPAddress ip, IPAddress mask) {
  return IPAddress(ip[0] | (uint8_t)~mask[0], ip[1] | (uint8_t)~mask[1], ip[2] | (uint8_t)~mask[2],
                   ip[3] | (uint8_t)~mask[3]);
}

static bool anyStaConfigured() {
  for (auto& c : g_cfg.sta)
    if (!c.ssid.isEmpty()) return true;
  return false;
}

// Résolution DNS des agrégateurs. Sert aussi de test "internet OK".
// TODO : la résolution bloque quelques secondes en cas de panne -> la déplacer dans une tâche FreeRTOS.
static void resolveDestinations() {
  s_lastResolve = millis();
  bool anyOk = false, anyDest = false;
  for (int i = 0; i < MAX_DEST; i++) {
    auto& d = g_cfg.dest[i];
    g_stats.dest[i].resolved = false;
    if (!d.enabled || d.host.isEmpty() || d.port == 0) continue;
    anyDest = true;
    if (WiFi.hostByName(d.host.c_str(), s_destIp[i]) == 1) {
      g_stats.dest[i].resolved = true;
      anyOk = true;
      LOG("Destination %s : %s -> %s:%u", d.name.c_str(), d.host.c_str(), s_destIp[i].toString().c_str(), d.port);
    } else {
      LOG("Destination %s : résolution de %s impossible", d.name.c_str(), d.host.c_str());
      char key[24];
      snprintf(key, sizeof(key), "dest:%d", i);
      notify(NotifyLevel::Warning, key, "Destination %s : adresse %s introuvable (DNS)", d.name.c_str(),
             d.host.c_str());
    }
  }
  if (!anyDest) {
    IPAddress tmp;
    anyOk = WiFi.hostByName("pool.ntp.org", tmp) == 1;
  }
  g_stats.internetOk = anyOk;
}

// --- WiFi ----------------------------------------------------------------------
static void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    uint8_t r = info.wifi_sta_disconnected.reason;
    g_stats.staLastReason = r;
    if (r == 2 || r == 15 || r == 202 || r == 204) {   // échec d'authentification
      char ssid[33];
      size_t n = info.wifi_sta_disconnected.ssid_len < 32 ? info.wifi_sta_disconnected.ssid_len : 32;
      memcpy(ssid, info.wifi_sta_disconnected.ssid, n);
      ssid[n] = 0;
      // Callback exécuté dans la tâche d'événements WiFi : la notification est émise par la boucle principale
      memcpy((char*)s_authFailSsid, ssid, n + 1);
      s_authFailPending = true;
    }
  }
}

static void tryNextSta() {
  for (int k = 0; k < MAX_STA; k++) {
    s_staIdx = (s_staIdx + 1) % MAX_STA;
    auto& c = g_cfg.sta[s_staIdx];
    if (c.ssid.isEmpty()) continue;
    LOG("WiFi : tentative sur \"%s\"", c.ssid.c_str());
    WiFi.begin(c.ssid.c_str(), c.pass.c_str());
    s_staAttemptAt = millis();
    return;
  }
}

void net_init() {
  WiFi.persistent(false);   // la configuration est gérée par config.cpp
  WiFi.onEvent(onWifiEvent);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setHostname("ais-gateway");
  WiFi.softAP(g_cfg.apSsid.c_str(), g_cfg.apPass.c_str());
  WiFi.setAutoReconnect(false);   // c'est net_loop qui choisit le réseau
  LOG("AP \"%s\" actif sur %s", g_cfg.apSsid.c_str(), WiFi.softAPIP().toString().c_str());

  if (MDNS.begin("ais-gateway")) {
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("nmea-0183", "tcp", g_cfg.tcpPort);
  }

  s_tcp.begin(g_cfg.tcpPort);
  s_tcp.setNoDelay(true);
  LOG("Serveur TCP NMEA sur le port %u", g_cfg.tcpPort);

  if (anyStaConfigured()) tryNextSta();
}

static void wifiLoop() {
  if (s_authFailPending) {
    s_authFailPending = false;
    notify(NotifyLevel::Warning, "wifi:auth", "WiFi \"%s\" : mot de passe refuse", (const char*)s_authFailSsid);
  }
  bool connected = WiFi.status() == WL_CONNECTED;
  g_stats.staConnected = connected;
  g_stats.apClients = WiFi.softAPgetStationNum();

  if (connected) {
    g_stats.rssi = WiFi.RSSI();
    g_stats.staSsid = WiFi.SSID();
    if (!s_wasConnected) {
      LOG("WiFi connecté à \"%s\", IP %s", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
      resolveDestinations();
    } else if (millis() - s_lastResolve > RESOLVE_PERIOD_MS) {
      resolveDestinations();
    }
  } else {
    g_stats.internetOk = false;
    if (s_wasConnected) LOG("WiFi perdu (%s)", stats_wifiReasonText(g_stats.staLastReason));
    if (anyStaConfigured() && millis() - s_staAttemptAt > STA_ATTEMPT_MS) tryNextSta();
  }
  s_wasConnected = connected;
}

// --- TCP -----------------------------------------------------------------------
static void tcpLoop() {
  WiFiClient c = s_tcp.accept();
  if (c) {
    bool placed = false;
    for (auto& slot : s_clients) {
      if (!slot.connected()) {
        slot = c;
        slot.setNoDelay(true);
        placed = true;
        LOG("Client TCP %s connecté", c.remoteIP().toString().c_str());
        break;
      }
    }
    if (!placed) c.stop();   // trop de clients
  }
  uint8_t n = 0;
  for (auto& cl : s_clients) {
    if (!cl.connected()) continue;
    n++;
    // TODO : phrases envoyées par les clients (ex. pilote) -> hub, avec filtres de sécurité
    while (cl.available()) cl.read();
  }
  g_stats.tcpClients = n;
}

void net_loop() {
  wifiLoop();
  tcpLoop();
}

// --- Envoi -----------------------------------------------------------------------
static void udpSend(IPAddress ip, uint16_t port, const char* line, size_t n) {
  s_udp.beginPacket(ip, port);
  s_udp.write((const uint8_t*)line, n);
  s_udp.write((const uint8_t*)"\r\n", 2);
  s_udp.endPacket();
}

void net_sendLocal(const char* line) {
  size_t n = strlen(line);
  for (auto& cl : s_clients) {
    if (!cl.connected()) continue;
    // TODO : write() peut bloquer si un client ne lit plus -> file d'envoi par client
    cl.write((const uint8_t*)line, n);
    cl.write((const uint8_t*)"\r\n", 2);
  }
  if (!g_cfg.udpBroadcast) return;
  if (g_stats.apClients > 0) udpSend(broadcastOf(WiFi.softAPIP(), WiFi.softAPSubnetMask()), g_cfg.udpPort, line, n);
  if (g_stats.staConnected) udpSend(broadcastOf(WiFi.localIP(), WiFi.subnetMask()), g_cfg.udpPort, line, n);
}

void net_sendAggregators(const char* line) {
  if (!g_stats.staConnected) return;   // pas d'internet : rien à faire (pas de mise en mémoire)
  size_t n = strlen(line);
  for (int i = 0; i < MAX_DEST; i++) {
    if (!g_cfg.dest[i].enabled || !g_stats.dest[i].resolved) continue;
    s_udp.beginPacket(s_destIp[i], g_cfg.dest[i].port);
    s_udp.write((const uint8_t*)line, n);
    s_udp.write((const uint8_t*)"\r\n", 2);
    if (s_udp.endPacket()) g_stats.dest[i].sent++;
    else g_stats.dest[i].errors++;
  }
}

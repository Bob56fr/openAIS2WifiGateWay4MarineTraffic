// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "net.h"
#include <ESPmDNS.h>
#include <ETH.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include "config.h"
#include "log.h"
#include "notify.h"
#include "pins.h"
#include "provision.h"
#include "stats.h"

static constexpr int MAX_TCP_CLIENTS = 4;
static constexpr uint32_t STA_ATTEMPT_MS = 15000;       // durée d'une tentative par réseau
static constexpr uint32_t RESOLVE_PERIOD_MS = 600000;   // nouvelle résolution DNS des agrégateurs
static constexpr uint32_t FALLBACK_AFTER_MS = 120000;   // sans réseau depuis 2 min : point d'accès de secours
static constexpr uint32_t BUTTON_AP_MS = 15 * 60000;    // point d'accès du bouton : 15 min sans client
static constexpr const char* HOSTNAME = "passerelle";    // http://passerelle.local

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

enum class ApReason : uint8_t { None, Unconfigured, Fallback, Button };
static ApReason s_ap = ApReason::None;
static uint32_t s_apLastClient = 0;
static uint32_t s_offlineSince = 0;
static bool s_ethStarted = false;
static bool s_ethWasUp = false;
static bool s_wasOnline = false;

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
    if (r == 8) return;   // ASSOC_LEAVE : c'est nous qui abandonnons la tentative (tryNextSta), on garde la vraie cause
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
    // arduino-esp32 4.0.0 : begin() échoue (ESP_ERR_WIFI_STATE) si la tentative précédente est encore en cours,
    // et la carte ne se reconnectait plus jamais (constaté le 2026-12-17) : on l'interrompt d'abord
    WiFi.disconnectAsync();
    WiFi.begin(c.ssid.c_str(), c.pass.c_str());
    s_staAttemptAt = millis();
    return;
  }
}

// --- Point d'accès ---------------------------------------------------------------
static const char* apReasonText(ApReason r) {
  switch (r) {
    case ApReason::Unconfigured: return "installation";
    case ApReason::Fallback: return "secours";
    case ApReason::Button: return "bouton";
    default: return "";
  }
}

static void apStart(ApReason r) {
  if (s_ap == ApReason::None) {
    WiFi.softAP(g_cfg.apSsid.c_str(), g_cfg.apPass.c_str());
    LOG("Point d'accès \"%s\" allumé (%s) sur %s", g_cfg.apSsid.c_str(), apReasonText(r),
        WiFi.softAPIP().toString().c_str());
  }
  s_ap = r;
  s_apLastClient = millis();
}

static void apStop() {
  if (s_ap == ApReason::None) return;
  WiFi.softAPdisconnect(true);
  LOG("Point d'accès éteint");
  s_ap = ApReason::None;
}

void net_startApButton() { apStart(ApReason::Button); }

static void apLoop(bool online) {
  uint32_t now = millis();
  if (g_stats.apClients > 0) s_apLastClient = now;
  if (!g_cfg.configured) {   // installation : point d'accès permanent
    if (s_ap == ApReason::None) apStart(ApReason::Unconfigured);
  } else {
    if (online) s_offlineSince = 0;
    else if (!s_offlineSince) s_offlineSince = now | 1;
    switch (s_ap) {
      case ApReason::None:
        if (s_offlineSince && now - s_offlineSince > FALLBACK_AFTER_MS) apStart(ApReason::Fallback);
        break;
      case ApReason::Fallback:
        if (online && g_stats.apClients == 0) apStop();
        break;
      case ApReason::Button:
        if (g_stats.apClients == 0 && now - s_apLastClient > BUTTON_AP_MS) apStop();
        break;
      case ApReason::Unconfigured:
        apStop();
        break;
    }
  }
  g_stats.apActive = s_ap != ApReason::None;
  g_stats.apReason = apReasonText(s_ap);
}

// --- Ethernet --------------------------------------------------------------------
static void ethInit() {
  if (!BOARD_HAS_ETH_W5500) return;
  SPI.begin(PIN_ETH_SCK, PIN_ETH_MISO, PIN_ETH_MOSI);
  s_ethStarted = ETH.begin(ETH_PHY_W5500, 1, PIN_ETH_CS, PIN_ETH_INT, PIN_ETH_RST, SPI);
  if (s_ethStarted) ETH.setHostname(HOSTNAME);
  else LOG("Ethernet : W5500 introuvable");
}

static void ethLoop(bool staConnected) {
  g_stats.ethLink = s_ethStarted && ETH.linkUp();
  bool up = g_stats.ethLink && ETH.hasIP();
  g_stats.ethUp = up;
  if (up && !s_ethWasUp) {
    ETH.setDefault();   // Ethernet prioritaire pour sortir sur internet
    LOG("Ethernet connecté, IP %s", ETH.localIP().toString().c_str());
    prov_printNet();
  } else if (!up && s_ethWasUp) {
    LOG("Ethernet perdu");
    if (staConnected) WiFi.STA.setDefault();
  }
  s_ethWasUp = up;
}

bool net_online() { return g_stats.staConnected || g_stats.ethUp; }

void net_init() {
  WiFi.persistent(false);   // la configuration est gérée par config.cpp
  WiFi.onEvent(onWifiEvent);
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);   // c'est net_loop qui choisit le réseau
  if (!g_cfg.configured) apStart(ApReason::Unconfigured);
  ethInit();

  if (MDNS.begin(HOSTNAME)) {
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
  g_stats.apClients = s_ap != ApReason::None ? WiFi.softAPgetStationNum() : 0;

  if (connected) {
    g_stats.rssi = WiFi.RSSI();
    g_stats.staSsid = WiFi.SSID();
    if (!s_wasConnected) {
      LOG("WiFi connecté à \"%s\", IP %s", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
      if (g_stats.ethUp) ETH.setDefault();   // l'Ethernet reste prioritaire
      prov_printNet();
    }
  } else {
    if (s_wasConnected) LOG("WiFi perdu (%s)", stats_wifiReasonText(g_stats.staLastReason));
    // Un téléphone connecté au point d'accès : pas de nouvelle tentative, elle ferait changer le canal
    bool apInUse = s_ap != ApReason::None && g_stats.apClients > 0;
    if (anyStaConfigured() && !apInUse && millis() - s_staAttemptAt > STA_ATTEMPT_MS) tryNextSta();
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
  ethLoop(g_stats.staConnected);
  bool online = net_online();
  if (online && (!s_wasOnline || millis() - s_lastResolve > RESOLVE_PERIOD_MS)) resolveDestinations();
  if (!online) g_stats.internetOk = false;
  s_wasOnline = online;
  apLoop(online);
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
  if (g_stats.ethUp) udpSend(ETH.broadcastIP(), g_cfg.udpPort, line, n);
}

void net_sendAggregators(const char* line) {
  if (!net_online()) return;   // pas d'internet : rien à faire (pas de mise en mémoire)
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

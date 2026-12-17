// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "webui.h"
#include <ETH.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ZipStream.h>
#include <sys/time.h>
#include "auth.h"
#include "buzzer.h"
#include "capture.h"
#include "config.h"
#include "diag.h"
#include "io.h"
#include "log.h"
#include "net.h"
#include "notify.h"
#include "ownship.h"
#include "pgn_db.h"
#include "pgn_inventory.h"
#include "pins.h"
#include "rtc.h"
#include "sdcard.h"
#include "stats.h"
#include "version.h"

static constexpr const char* SOURCE_URL = "https://github.com/Bob56fr/openAIS2WifiGateWay4MarineTraffic";

static WebServer s_web(80);
static uint32_t s_restartAt = 0;

static void appendNotifications(String& h);
static void appendInventory(String& h);

static String esc(const String& s) {
  String o;
  o.reserve(s.length());
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      default: o += c;
    }
  }
  return o;
}

static String input(const char* label, const String& name, const String& value, const char* type = "text") {
  return "<label>" + String(label) + "<input type='" + type + "' name='" + name + "' value='" + esc(value) +
         "'></label>";
}

static String checkbox(const char* label, const String& name, bool checked) {
  return "<label class='cb'><input type='checkbox' name='" + name + "'" + (checked ? " checked" : "") + "> " +
         label + "</label>";
}

static String select(const char* label, const char* name, int value, const int* vals, const char* const* texts,
                     int n) {
  String o = "<label>" + String(label) + "<select name='" + name + "'>";
  for (int i = 0; i < n; i++)
    o += "<option value='" + String(vals[i]) + "'" + (vals[i] == value ? " selected" : "") + ">" + texts[i] +
         "</option>";
  return o + "</select></label>";
}

static String ago(uint32_t ms);

// Pied de page : version et code source (AGPL-3.0 § 13 : les utilisateurs de la console y ont droit)
static String footer(bool logout) {
  String f = "<hr><p><small>Passerelle v" FW_VERSION " — logiciel libre AGPL-3.0, <a href='";
  f += SOURCE_URL;
  f += "'>code source</a>";
  if (logout) f += " — <form method='post' action='/logout' style='display:inline'><button>Se déconnecter</button></form>";
  return f + "</small></p>";
}

static String smallPage(const char* title, const String& body) {
  return String(F("<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>"
                  "<meta name='viewport' content='width=device-width,initial-scale=1'><title>")) +
         title +
         F("</title><style>body{font-family:sans-serif;max-width:480px;margin:auto;padding:8px}"
           "label{display:block;margin:8px 0}input{width:100%;box-sizing:border-box}button{min-height:40px}"
           ".erreur{background:#f8d7da;padding:4px}</style></head><body><h1>") +
         title + "</h1>" + body + footer(false) + "</body></html>";
}

// --- Connexion à la console ------------------------------------------------------------------
static bool viaAccessPoint() { return g_stats.apActive && s_web.client().localIP() == WiFi.softAPIP(); }

static void redirect(const char* to) {
  s_web.sendHeader("Location", to);
  s_web.send(303);
}

// true : la requête peut être servie ; sinon la réponse (redirection) est déjà envoyée
static bool guard() {
  if (!auth_hasPassword()) {
    redirect("/setup");
    return false;
  }
  if (auth_sessionValid(s_web.header("Cookie"))) return true;
  redirect("/login");
  return false;
}

static void startSession() {
  s_web.sendHeader("Set-Cookie", "sid=" + auth_newSession() + "; Path=/; HttpOnly; SameSite=Strict");
}

static void handleLoginPage(const char* msg = nullptr) {
  if (!auth_hasPassword()) return redirect("/setup");
  String b;
  if (msg) b += String("<p class='erreur'>") + msg + "</p>";
  b += F("<form method='post' action='/login'><label>Mot de passe de la console"
         "<input type='password' name='pw' autofocus autocomplete='current-password'></label>"
         "<button>Se connecter</button></form>"
         "<p><small>Mot de passe oublié : appui de 10 s sur le bouton BOOT (retour usine), puis nouvelle "
         "installation par l'USB.</small></p>");
  s_web.send(200, "text/html; charset=utf-8", smallPage("Passerelle : connexion", b));
}

static void handleLogin() {
  uint32_t locked = auth_lockedForMs();
  if (locked) {
    String m = "Trop d'essais : réessayer dans " + String(locked / 1000 + 1) + " s.";
    return handleLoginPage(m.c_str());
  }
  if (!auth_check(s_web.arg("pw"))) return handleLoginPage("Mot de passe faux.");
  startSession();
  redirect("/");
}

static void handleLogout() {
  auth_endSession(s_web.header("Cookie"));
  s_web.sendHeader("Set-Cookie", "sid=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
  redirect("/login");
}

// Premier mot de passe : seulement s'il n'existe pas, et seulement depuis le point d'accès de la passerelle
// (protégé par son propre mot de passe), jamais depuis le WiFi du bord.
static void handleSetup() {
  if (auth_hasPassword()) return redirect("/");
  if (!viaAccessPoint()) {
    s_web.send(403, "text/html; charset=utf-8",
               smallPage("Passerelle : mot de passe à choisir",
                         F("<p>Le mot de passe de la console n'est pas encore choisi. Le choisir avec la page "
                           "d'installation (câble USB), ou en se connectant au point d'accès de la passerelle "
                           "(appui de 3 s sur le bouton BOOT).</p>")));
    return;
  }
  String err;
  if (s_web.method() == HTTP_POST) {
    String a = s_web.arg("pw1"), b = s_web.arg("pw2");
    if (a.length() < AUTH_MIN_LEN) err = "8 caractères au minimum.";
    else if (a != b) err = "Les deux saisies sont différentes.";
    else {
      auth_setPassword(a);
      config_save();
      startSession();
      return redirect("/");
    }
  }
  String body;
  if (!err.isEmpty()) body += "<p class='erreur'>" + err + "</p>";
  body += F("<p>Choisissez le mot de passe de la console (8 caractères au minimum). Il sera demandé à chaque "
            "connexion.</p><form method='post' action='/setup'>"
            "<label>Mot de passe<input type='password' name='pw1' autocomplete='new-password'></label>"
            "<label>Encore une fois<input type='password' name='pw2' autocomplete='new-password'></label>"
            "<button>Enregistrer</button></form>");
  s_web.send(200, "text/html; charset=utf-8", smallPage("Passerelle : mot de passe", body));
}

static String sizeText(uint64_t b) {
  if (b >= (1ULL << 30)) return String((double)b / (1ULL << 30), 1) + " Go";
  return String((unsigned long)(b >> 20)) + " Mo";
}

static void handleRoot() {
  String h;
  h.reserve(16000);
  h += F("<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'><title>Passerelle AIS</title><style>"
         "body{font-family:sans-serif;max-width:640px;margin:auto;padding:8px}"
         "fieldset{margin:12px 0}label{display:block;margin:6px 0}input[type=text],input[type=password],"
         "input[type=number],select{width:100%;box-sizing:border-box}.cb input{width:auto}"
         "table{border-collapse:collapse}td,th{padding:2px 8px;text-align:left}"
         ".alerte{background:#fff3cd}.erreur{background:#f8d7da}.lu{color:#888}"
         ".badge{background:#d9534f;color:#fff;border-radius:8px;padding:0 8px;font-size:.7em}"
         "code{font-size:.85em}</style></head><body><h1>Passerelle AIS</h1>");
  {
    IoSnapshot io;
    io_snapshot(io);
    if (io.sounding) {
      h += "<p class='erreur'><b>ALARME</b> :";
      for (int i = 0; i < IO_ALARMS; i++)
        if (io.state[i] == alarms::State::Alarm || io.state[i] == alarms::State::Cleared)
          h += " " + esc(io_alarmName(i)) + ",";
      h += F(" <a href='/io'>détails</a></p><form method='post' action='/io/ack'><button>Acquitter les alarmes</button></form>");
    }
  }
  if (notify_unacked())
    h += "<p class='alerte'><a href='#notif'>" + String(notify_unacked()) + " notification(s) non lue(s)</a></p>";

  // --- État -------------------------------------------------------------------
  h += "<h2>État</h2><table>";
  h += "<tr><td>WiFi client</td><td>" +
       (g_stats.staConnected ? esc(g_stats.staSsid) + " (" + String(g_stats.rssi) + " dBm), " +
                                   WiFi.localIP().toString()
                             : String("non connecté : ") + stats_wifiReasonText(g_stats.staLastReason)) +
       "</td></tr>";
  if (BOARD_HAS_ETH_W5500)
    h += "<tr><td>Ethernet</td><td>" +
         String(g_stats.ethUp ? "connecté, " + ETH.localIP().toString()
                              : (g_stats.ethLink ? String("câble branché, pas d'adresse") : String("câble débranché"))) +
         "</td></tr>";
  h += "<tr><td>Internet</td><td>" + String(g_stats.internetOk ? "OK" : "non") + "</td></tr>";
  h += "<tr><td>Point d'accès</td><td>" +
       (g_stats.apActive ? "allumé (" + String(g_stats.apReason) + "), " + String(g_stats.apClients) + " client(s)"
                         : String("éteint")) +
       "</td></tr>";
  for (int i = 0; i < MAX_DEST; i++) {
    if (!g_cfg.dest[i].enabled) continue;
    h += "<tr><td>" + esc(g_cfg.dest[i].name) + "</td><td>" + String(g_stats.dest[i].sent) + " envoyées, " +
         String(g_stats.dest[i].errors) + " erreurs" + (g_stats.dest[i].resolved ? "" : " (adresse non résolue)") +
         "</td></tr>";
  }
  h += "<tr><td>AIS</td><td>" + String(g_stats.aisTotal) + " phrases, " + String(g_stats.aisDuplicates) +
       " doublons, " + String(g_stats.aisN2kSkipped) + " AIS N2K écartés (0183 prioritaire)</td></tr>";
  h += "<tr><td>Notre bateau</td><td>" + String(ownship_stateText());
  if (ownship_lastAt())
    h += ", " + String(ownship_sent()) + " phrases envoyées, dernière il y a " + ago(ownship_lastAt()) +
         "<br><code>" + esc(ownship_lastSentence()) + "</code>";
  h += "</td></tr>";
  h += "<tr><td>0183 IN #1</td><td>" + String(g_stats.in1.rate, 1) + " /s, " + String(g_stats.in1.errors) +
       " erreurs</td></tr>";
  if (BOARD_0183_INPUTS >= 2)
    h += "<tr><td>0183 IN #2</td><td>" + String(g_stats.in2.rate, 1) + " /s, " + String(g_stats.in2.errors) +
         " erreurs</td></tr>";
  h += "<tr><td>NMEA 2000</td><td>" + String(g_stats.n2kState) + ", " + String(g_stats.n2k.rate, 0) +
       " trames/s, " + String(g_stats.n2kDevices) + " équipements, " + String(g_stats.n2kAis) +
       " phrases AIS converties (" + String(g_stats.n2kAisFailed) + " échecs)</td></tr>";
  h += "<tr><td>Clients</td><td>" + String(g_stats.tcpClients) + " TCP, " + String(g_stats.apClients) +
       " sur l'AP, USB " + (g_stats.usbConnected ? "ouvert" : "fermé") + "</td></tr>";
  if (BOARD_HAS_SD)
    h += "<tr><td>Carte SD</td><td>" +
         (sd_mounted() ? String(sd_typeText()) + ", " + sizeText(sd_usedBytes()) + " utilisés sur " +
                             sizeText(sd_totalBytes())
                       : String("absente ou illisible")) +
         "</td></tr>";
  if (BOARD_HAS_RTC) h += "<tr><td>Horloge (RTC)</td><td>" + String(rtc_present() ? rtc_stateText() : "absente") + "</td></tr>";
  if (BOARD_HAS_DI || BOARD_HAS_DO) {
    IoSnapshot io;
    io_snapshot(io);
    h += "<tr><td>Entrées et sorties</td><td><a href='/io'>" + String(io.sounding ? "ALARME" : "pas d'alarme") +
         "</a>, surveillance " + (io.armed ? "armée" : "désarmée") + ", sorties " +
         (io.outputsOk ? "OK" : "EN DÉFAUT") + "</td></tr>";
  }
  h += "<tr><td>Fonctionnement</td><td>" + String(millis() / 60000) + " min</td></tr></table>";
  if (BOARD_HAS_BUZZER || BOARD_HAS_SD) {
    h += "<p>";
    if (BOARD_HAS_BUZZER) h += F("<form method='post' action='/buzzer' style='display:inline'><button>Tester le buzzer (1 s)</button></form> ");
    if (BOARD_HAS_SD) h += F("<form method='post' action='/sd/mount' style='display:inline'><button>Relire la carte SD</button></form>");
    h += "</p>";
  }

  // --- Configuration ------------------------------------------------------------
  appendNotifications(h);
  appendInventory(h);

  h += F("<h2>Diagnostic</h2><form method='get' action='/diag.zip'>"
         "<label class='cb'><input type='checkbox' name='hide'> Masquer l'identite et la position de notre bateau</label>"
         "<button>Telecharger l'archive de diagnostic (.zip)</button></form>"
         "<p><a href='/capture'>Capture du trafic</a> (AIS, position, PGN inconnus...) pour le concepteur</p>");

  h += F("<h2>Configuration</h2><form method='post' action='/save'>");

  h += "<fieldset><legend>Réseaux WiFi avec internet (téléphone, Starlink…)</legend>";
  for (int i = 0; i < MAX_STA; i++) {
    h += input(("Réseau " + String(i + 1) + " : nom").c_str(), "s" + String(i) + "id", g_cfg.sta[i].ssid);
    h += input("Mot de passe (vide = inchangé)", "s" + String(i) + "pw", "", "password");
  }
  h += "</fieldset>";

  h += "<fieldset><legend>Destinations AIS (UDP)</legend>";
  for (int i = 0; i < MAX_DEST; i++) {
    String k = "d" + String(i);
    h += checkbox(("Destination " + String(i + 1) + " active").c_str(), k + "en", g_cfg.dest[i].enabled);
    h += input("Nom", k + "nm", g_cfg.dest[i].name);
    h += input("Adresse IP ou nom d'hôte", k + "h", g_cfg.dest[i].host);
    h += input("Port", k + "p", g_cfg.dest[i].port ? String(g_cfg.dest[i].port) : "", "number");
  }
  h += "</fieldset>";

  h += "<fieldset><legend>Notre bateau chez MarineTraffic</legend>"
       "<p>Au large, aucune station côtière ne capte notre VHF : la passerelle peut envoyer elle-même notre "
       "position par internet. Les trames générées sont de classe B (types 18 et 24) : position toutes les 30 s "
       "en route, 3 min à l'arrêt ; nom et dimensions toutes les 6 min.</p>";
  {
    static const int modes[] = {OS_OFF, OS_TRANSPONDER, OS_GPS, OS_AUTO};
    static const char* const modeTxt[] = {"Ne pas transmettre", "Relayer notre transpondeur AIS (!AIVDO)",
                                          "Générer nos trames depuis le GPS",
                                          "Automatique : transpondeur s'il émet, sinon GPS"};
    h += select("Transmission", "osMode", g_cfg.ownShipMode, modes, modeTxt, 4);
    static const int types[] = {37, 36, 30, 0};
    static const char* const typeTxt[] = {"Plaisance (moteur)", "Voilier", "Pêche", "Non précisé"};
    h += input("MMSI (9 chiffres)", "osMmsi", g_cfg.osMmsi ? String(g_cfg.osMmsi) : "", "number");
    h += input("Nom du navire (20 caractères)", "osName", g_cfg.osName);
    h += input("Indicatif d'appel (7 caractères)", "osCall", g_cfg.osCallsign);
    h += select("Type", "osType", g_cfg.osType, types, typeTxt, 4);
    h += input("Longueur (m)", "osLen", g_cfg.osLength ? String(g_cfg.osLength) : "", "number");
    h += input("Largeur (m)", "osBeam", g_cfg.osBeam ? String(g_cfg.osBeam) : "", "number");
    h += input("Antenne GPS : distance depuis l'étrave (m, vide = milieu)", "osAntB",
               g_cfg.osAntBow ? String(g_cfg.osAntBow) : "", "number");
    h += input("Antenne GPS : distance depuis bâbord (m, vide = milieu)", "osAntP",
               g_cfg.osAntPort ? String(g_cfg.osAntPort) : "", "number");
  }
  h += "</fieldset>";

  h += "<fieldset><legend>Entrées NMEA 0183</legend>";
  h += input("IN #1 : vitesse (bauds)", "in1Baud", String(g_cfg.in1Baud), "number");
  h += checkbox("IN #1 : inverser le signal", "in1Inv", g_cfg.in1Invert);
  if (BOARD_0183_INPUTS >= 2) {
    h += input("IN #2 : vitesse (bauds)", "in2Baud", String(g_cfg.in2Baud), "number");
    h += checkbox("IN #2 : inverser le signal", "in2Inv", g_cfg.in2Invert);
  }
  h += "</fieldset>";

  h += "<fieldset><legend>Diffusion locale</legend>";
  h += input("Port TCP", "tcpPort", String(g_cfg.tcpPort), "number");
  h += checkbox("Diffusion UDP", "udpBc", g_cfg.udpBroadcast);
  h += input("Port UDP", "udpPort", String(g_cfg.udpPort), "number");
  h += "</fieldset>";

  h += "<fieldset><legend>Point d'accès de la passerelle (installation et secours)</legend>";
  h += input("Nom", "apSsid", g_cfg.apSsid);
  h += input("Mot de passe (8 caractères minimum, vide = inchangé)", "apPass", "", "password");
  h += "</fieldset>";

  h += "<fieldset><legend>Mot de passe de la console</legend>";
  h += input("Nouveau mot de passe (vide = inchangé)", "admNew", "", "password");
  h += input("Nouveau mot de passe, encore une fois", "admNew2", "", "password");
  h += "</fieldset>";

  h += "<fieldset><legend>Divers</legend>";
  h += checkbox("Écran à contrôleur SH1106 (sinon SSD1306)", "sh1106", g_cfg.displaySh1106);
  h += checkbox("Simulateur de trames (test, jamais envoyé aux agrégateurs)", "sim", g_cfg.simulator);
  h += "</fieldset>";

  h += F("<button type='submit'>Enregistrer et redémarrer</button></form>");
  h += footer(true) + "</body></html>";
  s_web.send(200, "text/html; charset=utf-8", h);
}

static String ago(uint32_t ms) {
  uint32_t s = (millis() - ms) / 1000;
  if (s < 60) return String(s) + " s";
  if (s < 3600) return String(s / 60) + " min";
  return String(s / 3600) + " h " + String((s / 60) % 60) + " min";
}

static String hex(const uint8_t* d, int n) {
  static const char* H = "0123456789ABCDEF";
  String o;
  for (int i = 0; i < n; i++) {
    if (i) o += ' ';
    o += H[d[i] >> 4];
    o += H[d[i] & 15];
  }
  return o;
}

static String jsonEsc(const char* s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

// --- Sections Notifications et inventaire des PGN de la page principale ---------------------
static void appendNotifications(String& h) {
  int unacked = notify_unacked();
  h += "<h2 id='notif'>Notifications";
  if (unacked) h += " <span class='badge'>" + String(unacked) + " non lue(s)</span>";
  h += "</h2>";
  if (!notify_get(0)) {
    h += "<p>Aucune notification.</p>";
    return;
  }
  h += "<table><tr><th>Niveau</th><th>Il y a</th><th>Message</th><th>Nb</th></tr>";
  for (int i = 0; i < NOTIFY_MAX; i++) {
    const Notification* n = notify_get(i);
    if (!n) break;
    h += String("<tr class='") + (n->acked ? "lu" : notify_levelText(n->level)) + "'><td>" +
         notify_levelText(n->level) + "</td><td>" + ago(n->lastMs) + "</td><td>" + esc(n->text) + "</td><td>" +
         String(n->count) + "</td></tr>";
  }
  h += "</table>";
  if (unacked) h += "<form method='post' action='/notif/ack'><button>Tout marquer comme lu</button></form>";
}

static void appendInventory(String& h) {
  h += "<h2 id='pgn'>PGN vus sur le bus NMEA 2000 (" + String(inv_count()) + ")</h2>";
  if (!inv_count()) {
    h += "<p>Aucun message NMEA 2000 reçu.</p>";
    return;
  }
  h += "<p><a href='/api/pgns'>Exporter l'inventaire (JSON)</a> — à joindre à une demande de prise en charge "
       "d'un PGN inconnu ou propriétaire.</p>";
  h += "<table><tr><th>PGN</th><th>Nom</th><th>Statut</th><th>Source</th><th>Nb</th><th>Vu il y a</th>"
       "<th>Derniers octets</th></tr>";
  for (int i = 0; i < inv_count(); i++) {
    const PgnEntry* e = inv_get(i);
    const char* name = pgn_name(e->pgn);
    String label = name ? String(name) : String("-");
    if (e->status == PgnStatus::Proprietary) {
      const char* m = mfr_name(e->mfrCode);
      label = String("Propriétaire ") + (m ? m : "?") + " (" + String(e->mfrCode) + ")";
    }
    h += String("<tr class='") + (e->status == PgnStatus::Unknown ? "alerte" : "") + "'><td>" + String(e->pgn) +
         "</td><td>" + esc(label) + "</td><td>" + inv_statusText(e->status) + "</td><td>" +
         String(inv_firstSource(*e)) + "</td><td>" + String(e->count) + "</td><td>" + ago(e->lastMs) +
         "</td><td><code>" + hex(e->lastData, e->lastLen < 16 ? e->lastLen : 16) + "</code></td></tr>";
  }
  h += "</table>";
}

static void handleAck() {
  notify_ackAll();
  s_web.sendHeader("Location", "/#notif");
  s_web.send(303);
}

String webui_notificationsJson() {
  String j = "{\"unacked\":" + String(notify_unacked()) + ",\"uptime_s\":" + String(millis() / 1000) +
             ",\"notifications\":[";
  for (int i = 0; i < NOTIFY_MAX; i++) {
    const Notification* n = notify_get(i);
    if (!n) break;
    if (i) j += ',';
    j += "{\"id\":" + String(n->id) + ",\"level\":\"" + notify_levelText(n->level) + "\",\"key\":\"" +
         jsonEsc(n->key) + "\",\"text\":\"" + jsonEsc(n->text) + "\",\"count\":" + String(n->count) +
         ",\"first_s\":" + String(n->firstMs / 1000) + ",\"last_s\":" + String(n->lastMs / 1000) +
         ",\"acked\":" + (n->acked ? "true" : "false") + "}";
  }
  j += "]}";
  return j;
}

static void handleApiNotifications() { s_web.send(200, "application/json", webui_notificationsJson()); }

String webui_pgnsJson() {
  String j = "{\"uptime_s\":" + String(millis() / 1000) + ",\"pgns\":[";
  for (int i = 0; i < inv_count(); i++) {
    const PgnEntry* e = inv_get(i);
    if (i) j += ',';
    const char* name = pgn_name(e->pgn);
    j += "{\"pgn\":" + String(e->pgn) + ",\"name\":\"" + jsonEsc(name ? name : "") + "\",\"status\":\"" +
         inv_statusText(e->status) + "\",\"count\":" + String(e->count) + ",\"first_s\":" +
         String(e->firstMs / 1000) + ",\"last_s\":" + String(e->lastMs / 1000) + ",\"sources\":[";
    bool first = true;
    for (int a = 0; a < 256; a++) {
      if (!(e->sources[a >> 5] & (1u << (a & 31)))) continue;
      if (!first) j += ',';
      j += String(a);
      first = false;
    }
    j += "]";
    if (e->status == PgnStatus::Proprietary) j += ",\"manufacturer\":" + String(e->mfrCode);
    j += ",\"len\":" + String(e->lastLen) + ",\"data\":\"" + hex(e->lastData, e->lastLen < 16 ? e->lastLen : 16) +
         "\"}";
  }
  j += "]}";
  return j;
}

static void handleApiPgns() {
  s_web.sendHeader("Content-Disposition", "attachment; filename=pgns.json");
  s_web.send(200, "application/json", webui_pgnsJson());
}

static bool argOn(const char* name) { return s_web.hasArg(name); }

static void handleSave() {
  String admNew = s_web.arg("admNew");
  if (!admNew.isEmpty() && (admNew.length() < AUTH_MIN_LEN || admNew != s_web.arg("admNew2"))) {
    s_web.send(400, "text/html; charset=utf-8",
               smallPage("Configuration non enregistrée",
                         F("<p class='erreur'>Nouveau mot de passe de la console : 8 caractères au minimum, et "
                           "les deux saisies identiques. Rien n'a été modifié.</p><p><a href='/'>Retour</a></p>")));
    return;
  }
  if (!admNew.isEmpty()) auth_setPassword(admNew);
  for (int i = 0; i < MAX_STA; i++) {
    String k = "s" + String(i);
    g_cfg.sta[i].ssid = s_web.arg(k + "id");
    String pw = s_web.arg(k + "pw");
    if (g_cfg.sta[i].ssid.isEmpty()) g_cfg.sta[i].pass = "";
    else if (!pw.isEmpty()) g_cfg.sta[i].pass = pw;
  }
  for (int i = 0; i < MAX_DEST; i++) {
    String k = "d" + String(i);
    g_cfg.dest[i].enabled = s_web.hasArg(k + "en");
    g_cfg.dest[i].name = s_web.arg(k + "nm");
    g_cfg.dest[i].host = s_web.arg(k + "h");
    g_cfg.dest[i].port = (uint16_t)s_web.arg(k + "p").toInt();
  }
  g_cfg.ownShipMode = (uint8_t)s_web.arg("osMode").toInt();
  if (g_cfg.ownShipMode > OS_AUTO) g_cfg.ownShipMode = OS_OFF;
  g_cfg.osMmsi = strtoul(s_web.arg("osMmsi").c_str(), nullptr, 10);
  g_cfg.osName = s_web.arg("osName").substring(0, 20);
  g_cfg.osCallsign = s_web.arg("osCall").substring(0, 7);
  g_cfg.osType = (uint8_t)s_web.arg("osType").toInt();
  g_cfg.osLength = (uint16_t)constrain(s_web.arg("osLen").toInt(), 0, 511);
  g_cfg.osBeam = (uint16_t)constrain(s_web.arg("osBeam").toInt(), 0, 126);
  g_cfg.osAntBow = (uint16_t)constrain(s_web.arg("osAntB").toInt(), 0, 511);
  g_cfg.osAntPort = (uint16_t)constrain(s_web.arg("osAntP").toInt(), 0, 63);
  g_cfg.in1Baud = s_web.arg("in1Baud").toInt() ?: 38400;
  g_cfg.in1Invert = argOn("in1Inv");
  if (BOARD_0183_INPUTS >= 2) {   // champs absents de la page sinon : garder les valeurs enregistrées
    g_cfg.in2Baud = s_web.arg("in2Baud").toInt() ?: 4800;
    g_cfg.in2Invert = argOn("in2Inv");
  }
  g_cfg.tcpPort = s_web.arg("tcpPort").toInt() ?: 10110;
  g_cfg.udpBroadcast = argOn("udpBc");
  g_cfg.udpPort = s_web.arg("udpPort").toInt() ?: 10110;
  if (!s_web.arg("apSsid").isEmpty()) g_cfg.apSsid = s_web.arg("apSsid");
  if (s_web.arg("apPass").length() >= 8 && s_web.arg("apPass").length() <= 63) g_cfg.apPass = s_web.arg("apPass");
  g_cfg.displaySh1106 = argOn("sh1106");
  g_cfg.simulator = argOn("sim");
  g_cfg.configured = true;
  config_save();
  LOG("Configuration enregistrée, redémarrage");

  s_web.send(200, "text/html; charset=utf-8",
             "<meta charset='utf-8'><p>Configuration enregistrée. Redémarrage…</p>"
             "<p>La console sera de nouveau à l'adresse <b>http://passerelle.local</b> (ou par le point d'accès <b>" +
                 esc(g_cfg.apSsid) + "</b> s'il est allumé).</p>");
  s_restartAt = millis() + 1500;
}

String webui_statusJson() {
  char buf[512];
  snprintf(buf, sizeof(buf),
           "{\"uptime_s\":%lu,\"sta\":%s,\"rssi\":%d,\"internet\":%s,\"ais\":%lu,\"ais_dup\":%lu,"
           "\"in1_rate\":%.1f,\"in1_err\":%lu,\"in2_rate\":%.1f,\"in2_err\":%lu,"
           "\"n2k_state\":\"%s\",\"n2k_rate\":%.0f,\"n2k_devices\":%u,\"n2k_ais\":%lu,"
           "\"dest_sent\":[%lu,%lu,%lu],\"tcp_clients\":%u,\"ap_clients\":%u,\"usb\":%s}",
           (unsigned long)(millis() / 1000), g_stats.staConnected ? "true" : "false", g_stats.rssi,
           g_stats.internetOk ? "true" : "false", (unsigned long)g_stats.aisTotal,
           (unsigned long)g_stats.aisDuplicates, g_stats.in1.rate, (unsigned long)g_stats.in1.errors,
           g_stats.in2.rate, (unsigned long)g_stats.in2.errors, g_stats.n2kState, g_stats.n2k.rate,
           g_stats.n2kDevices, (unsigned long)g_stats.n2kAis, (unsigned long)g_stats.dest[0].sent, (unsigned long)g_stats.dest[1].sent,
           (unsigned long)g_stats.dest[2].sent, g_stats.tcpClients, g_stats.apClients,
           g_stats.usbConnected ? "true" : "false");
  return String(buf);
}

static void handleStatusJson() { s_web.send(200, "application/json", webui_statusJson()); }

// --- Entrées, sorties et alarmes (lot 2) --------------------------------------------------------------
static const char* const ROLE_TEXT[alarms::ROLE_COUNT] = {
    "Désactivée", "Alarme permanente", "Alarme si la surveillance est armée (intrusion)",
    "Compteur de cycles (pompe de cale)", "Bouton d'acquittement"};

static String ioStatusHtml() {
  IoSnapshot s;
  io_snapshot(s);
  String h;
  h.reserve(3000);
  h += "<p>Surveillance (intrusion) : <b>" + String(s.armed ? "armée" : "désarmée") + "</b>";
  if (s.sounding) h += " — <b class='erreur'>" + String(s.sounding) + " alarme(s) en cours</b>";
  h += "</p><table><tr><th>Entrée</th><th>Contact</th><th>Rôle</th><th>État</th></tr>";
  for (int i = 0; i < IO_INPUTS; i++) {
    const alarms::InputConfig& c = g_cfg.io.in[i];
    bool snd = s.state[i] == alarms::State::Alarm || s.state[i] == alarms::State::Cleared;
    h += String("<tr class='") + (snd ? "erreur" : (s.state[i] != alarms::State::Normal ? "alerte" : "")) +
         "'><td>" + esc(io_alarmName(i)) + "</td><td>" + ((s.closed >> i) & 1 ? "fermé" : "ouvert") +
         ((s.active >> i) & 1 && c.role ? " (défaut)" : "") + "</td><td>" +
         ROLE_TEXT[c.role < alarms::ROLE_COUNT ? c.role : 0] + "</td><td>" + alarms::stateText(s.state[i]);
    if (c.role == (uint8_t)alarms::Role::Counter)
      h += ", " + String(s.cycles[i]) + " cycle(s) dans l'heure (max " + String(c.maxPerHour) + ")";
    h += "</td></tr>";
  }
  h += "<tr><td>" + io_alarmName(IO_FAULT_INDEX) + "</td><td colspan='2'>" +
       (s.outputsOk ? String("TCA9554 OK") : String("TCA9554 muet")) + ", " + String(s.outputErrors) +
       " erreur(s)</td><td>" + alarms::stateText(s.state[IO_FAULT_INDEX]) + "</td></tr></table>";
  h += "<p>Sorties : ";
  for (int i = 0; i < 8; i++) h += "DO" + String(i + 1) + ((s.outputs >> i) & 1 ? " <b>active</b>" : " repos") + (i < 7 ? ", " : "");
  return h + "</p>";
}

static void handleIoStatus() { s_web.send(200, "text/html; charset=utf-8", ioStatusHtml()); }

static void handleIoPage() {
  String h;
  h.reserve(14000);
  h += F("<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'><title>Entrées et sorties</title><style>"
         "body{font-family:sans-serif;max-width:640px;margin:auto;padding:8px}"
         "fieldset{margin:12px 0}label{display:block;margin:6px 0}input[type=text],input[type=number],"
         "select{width:100%;box-sizing:border-box}.cb input{width:auto}.cb{display:inline-block;margin-right:10px}"
         "table{border-collapse:collapse}td,th{padding:2px 8px;text-align:left}"
         ".alerte{background:#fff3cd}.erreur{background:#f8d7da}button{min-height:36px}</style></head><body>"
         "<p><a href='/'>&larr; Console</a></p><h1>Entrées, sorties et alarmes</h1><div id='etat'>");
  h += ioStatusHtml();
  h += F("</div><p><form method='post' action='/io/ack' style='display:inline'><button>Acquitter les alarmes</button></form> ");
  h += String("<form method='post' action='/io/arm' style='display:inline'><input type='hidden' name='on' value='") +
       (g_cfg.ioArmed ? "0'><button>Désarmer la surveillance" : "1'><button>Armer la surveillance") +
       "</button></form></p>";
  h += F("<p>Le bouton BOOT de la carte (appui court) acquitte aussi les alarmes. Une alarme sonne jusqu'à "
         "l'acquittement, même si le défaut disparaît.</p>"
         "<h2>Tester une sortie (2 s)</h2><form method='post' action='/io/test'>");
  for (int i = 0; i < 8; i++) h += "<button name='n' value='" + String(i) + "'>DO" + String(i + 1) + "</button> ";
  h += F("</form><p>Avant de brancher une sirène : vérifier avec une LED et une résistance de 1 kΩ (entre le +12 V et "
         "la sortie) que la sortie s'allume au test et reste éteinte au démarrage de la carte.</p>");

  h += F("<h2>Réglages</h2><form method='post' action='/io/save'>"
         "<p>Contact <b>normalement fermé</b> conseillé pour les alarmes importantes : un fil coupé déclenche "
         "l'alarme au lieu de la masquer. Suggestions : DI1 niveau haut de cale (NF, 5 s), DI2 pompe de cale "
         "(compteur, 4 par heure), DI3 fumée ou gaz (NF, immédiate), DI5 descente (intrusion, NF, 10 s), "
         "DI8 bouton d'acquittement.</p>");
  static const int prios[] = {0, 1};
  static const char* const prioTxt[] = {"Urgente (buzzer continu)", "Avertissement (3 bips toutes les 30 s)"};
  static const int roles[] = {0, 1, 2, 3, 4};
  for (int i = 0; i < IO_INPUTS; i++) {
    const alarms::InputConfig& c = g_cfg.io.in[i];
    String k = String(i);
    h += "<fieldset><legend>DI" + String(i + 1) + "</legend>";
    h += input("Nom (23 caractères)", "nm" + k, g_cfg.io.name[i]);
    h += select("Rôle", ("ro" + k).c_str(), c.role, roles, ROLE_TEXT, alarms::ROLE_COUNT);
    h += checkbox("Contact normalement fermé (le défaut est le contact ouvert)", "nc" + k, c.normallyClosed);
    h += input("Temporisation (s)", "de" + k, String(c.delayS), "number");
    h += select("Priorité", ("pr" + k).c_str(), c.priority, prios, prioTxt, 2);
    h += input("Compteur : nombre maximal de cycles par heure", "mx" + k, String(c.maxPerHour), "number");
    h += "<p>Sorties activées pendant l'alarme : ";
    for (int b = 0; b < 8; b++)
      h += checkbox(("DO" + String(b + 1)).c_str(), "o" + k + "_" + String(b), (c.outputs >> b) & 1);
    h += "</p></fieldset>";
  }
  h += "<fieldset><legend>Toutes les alarmes</legend>" +
       input("Rappel après un acquittement si le défaut dure (min, 0 = jamais)", "rem",
             String(g_cfg.io.reminderMin), "number") +
       "</fieldset>";
  h += F("<button type='submit'>Enregistrer (sans redémarrer)</button></form>"
         "<script>setInterval(()=>fetch('/io/status').then(r=>{if(r.redirected)location.reload();else return r.text()})"
         ".then(t=>{if(t)document.getElementById('etat').innerHTML=t}).catch(()=>{}),2000)</script>");
  h += footer(true) + "</body></html>";
  s_web.send(200, "text/html; charset=utf-8", h);
}

static void handleIoSave() {
  for (int i = 0; i < IO_INPUTS; i++) {
    String k = String(i);
    alarms::InputConfig& c = g_cfg.io.in[i];
    String name;
    for (char ch : s_web.arg("nm" + k))
      if ((uint8_t)ch >= 0x20) name += ch;
    strlcpy(g_cfg.io.name[i], name.c_str(), IO_NAME_LEN);   // coupe au besoin (UTF-8 : au pire un caractère abîmé)
    long role = s_web.arg("ro" + k).toInt();
    c.role = (uint8_t)(role >= 0 && role < alarms::ROLE_COUNT ? role : 0);
    c.normallyClosed = s_web.hasArg("nc" + k);
    c.delayS = (uint16_t)constrain(s_web.arg("de" + k).toInt(), 0, 3600);
    c.priority = s_web.arg("pr" + k).toInt() == 1 ? 1 : 0;
    c.maxPerHour = (uint8_t)constrain(s_web.arg("mx" + k).toInt(), 1, 60);
    c.outputs = 0;
    for (int b = 0; b < 8; b++)
      if (s_web.hasArg("o" + k + "_" + String(b))) c.outputs |= 1 << b;
  }
  g_cfg.io.reminderMin = (uint16_t)constrain(s_web.arg("rem").toInt(), 0, 1440);
  config_save();
  io_applyConfig();
  LOG("Réglages des entrées enregistrés");
  redirect("/io");
}

// --- Diagnostic : archive ZIP envoyée au fil de l'eau ---------------------------------------------
void main_serviceIo();

struct WebZipOut {
  uint8_t buf[1400];
  size_t n = 0;
};
static WebZipOut* s_zo = nullptr;

static bool webZipFlush() {
  if (s_zo->n) {
    s_web.sendContent((const char*)s_zo->buf, s_zo->n);
    s_zo->n = 0;
  }
  main_serviceIo();   // les entrées 0183 / CAN continuent d'être lues pendant le téléchargement
  return s_web.client().connected();
}

static bool webZipWrite(const uint8_t* d, size_t n, void*) {
  while (n) {
    size_t k = sizeof(s_zo->buf) - s_zo->n;
    if (k > n) k = n;
    memcpy(s_zo->buf + s_zo->n, d, k);
    s_zo->n += k;
    d += k;
    n -= k;
    if (s_zo->n == sizeof(s_zo->buf) && !webZipFlush()) return false;
  }
  return true;
}

static void handleDiagZip() {
  bool hide = s_web.hasArg("hide");
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  struct tm t = {};
  bool utc = tv.tv_sec > 1700000000;
  if (utc) gmtime_r(&tv.tv_sec, &t);
  char name[80];
  if (utc)
    snprintf(name, sizeof(name), "aisgw-debug-%s-%04d%02d%02d-%02d%02d.zip", g_cfg.apSsid.c_str(), t.tm_year + 1900,
             t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
  else
    snprintf(name, sizeof(name), "aisgw-debug-%s-up%lus.zip", g_cfg.apSsid.c_str(), (unsigned long)(millis() / 1000));
  s_web.sendHeader("Content-Disposition", String("attachment; filename=") + name);
  s_web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  s_web.send(200, "application/zip", "");
  s_zo = new WebZipOut();
  ZipStream* z = new ZipStream(webZipWrite, nullptr);
  if (utc) z->setTime(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
  diag_writeZip(*z, hide, main_serviceIo);
  z->finish();
  webZipFlush();
  s_web.sendContent("");   // fin de la réponse "chunked"
  LOG("Diagnostic exporte : %lu octets%s", (unsigned long)z->bytes(), z->ok() ? "" : " (interrompu)");
  delete z;
  delete s_zo;
  s_zo = nullptr;
}

// --- Capture du trafic ----------------------------------------------------------------------------
static void handleCapturePage() {
  String h;
  h.reserve(6000);
  bool run = capture_running();
  h += F("<!DOCTYPE html><html lang='fr'><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'><title>Capture du trafic</title>");
  if (run) h += F("<meta http-equiv='refresh' content='2'>");
  h += F("<style>body{font-family:sans-serif;max-width:640px;margin:auto;padding:8px}label{display:block;margin:6px 0}"
         "input[type=number],input[type=text],select{width:100%;box-sizing:border-box}.cb input{width:auto}"
         "pre{background:#f4f6f8;padding:8px;overflow-x:auto;font-size:.8em}button{min-height:40px;margin:4px 0}"
         "</style></head><body><p><a href='/'>Console</a></p><h1>Capture du trafic</h1>");
  if (run) {
    h += "<p><b>Capture en cours</b> (profil " + String(capture_profileText(capture_config().profile)) + ")</p>";
    h += F("<form method='post' action='/capture/stop?dl=1'><button>Arreter et telecharger</button></form>"
           "<form method='post' action='/capture/stop'><button>Arreter</button></form>");
    h += "<pre>" + esc(capture_summaryText()) + "</pre>";
  } else {
    if (capture_hasData()) {
      h += "<h2>Derniere capture</h2><pre>" + esc(capture_summaryText()) + "</pre>";
      h += F("<p><a href='/diag.zip'>Telecharger (archive de diagnostic)</a></p>"
             "<form method='post' action='/capture/erase'><button>Effacer la capture</button></form>");
    }
    const CapConfig& c = capture_config();
    h += F("<h2>Nouvelle capture</h2><form method='post' action='/capture/start'>");
    static const int vals[] = {0, 1, 2, 3, 4};
    static const char* const txt[] = {"AIS (recommande)", "Position de notre bateau", "PGN inconnus et proprietaires",
                                      "Tout le trafic (volume eleve)", "Personnalise (liste de PGN)"};
    h += select("Profil", "prof", (int)c.profile, vals, txt, 5);
    h += input("PGN du profil personnalise (separes par des espaces)", "pgns", "");
    h += checkbox("Entree 0183 IN #1", "in1", c.in1);
    if (BOARD_0183_INPUTS >= 2) h += checkbox("Entree 0183 IN #2", "in2", c.in2);
    h += checkbox("Garder les lignes 0183 en erreur", "bad", c.badLines);
    h += checkbox("Contexte : un message de chaque autre type toutes les 60 s", "ctx", c.context);
    h += F("<h3>Arret au premier seuil atteint</h3>");
    h += input("Taille maximale (Mo)", "mb", String(c.maxBytes / 1000000 ? c.maxBytes / 1000000 : 3), "number");
    h += input("Messages AIS (0 = sans limite)", "ais", String(c.maxAis), "number");
    h += input("Navires distincts (0 = sans limite)", "mmsi", String(c.maxMmsi), "number");
    h += input("Duree maximale en minutes (0 = sans limite)", "min", String(c.maxMinutes), "number");
    h += checkbox("Arreter 30 s apres la prochaine notification (incident)", "inc", c.untilIncident);
    h += F("<button>Demarrer la capture</button></form>"
           "<p>L'archive peut etre telechargee a tout moment, meme pendant la capture.</p>");
  }
  h += footer(true) + "</body></html>";
  s_web.send(200, "text/html; charset=utf-8", h);
}

static void handleCaptureStart() {
  CapConfig c;
  int p = s_web.arg("prof").toInt();
  c.profile = (CapProfile)(p >= 0 && p <= 4 ? p : 0);
  c.in1 = s_web.hasArg("in1");
  c.in2 = s_web.hasArg("in2");
  c.badLines = s_web.hasArg("bad");
  c.context = s_web.hasArg("ctx");
  long mb = s_web.arg("mb").toInt();
  c.maxBytes = (uint32_t)(mb > 0 && mb < 50 ? mb : 3) * 1000000UL;
  long ais = s_web.arg("ais").toInt();
  c.maxAis = (uint32_t)(ais > 0 ? ais : 0);
  c.maxMmsi = (uint16_t)constrain(s_web.arg("mmsi").toInt(), 0, 60000);
  c.maxMinutes = (uint16_t)constrain(s_web.arg("min").toInt(), 0, 60000);
  c.untilIncident = s_web.hasArg("inc");
  String list = s_web.arg("pgns");
  list.replace(',', ' ');
  const char* q = list.c_str();
  while (*q && c.nPgns < 16) {
    char* end;
    unsigned long v = strtoul(q, &end, 10);
    if (end == q) {
      q++;
      continue;
    }
    if (v) c.pgns[c.nPgns++] = v;
    q = end;
  }
  String err;
  if (!capture_start(c, err)) {
    s_web.send(500, "text/plain; charset=utf-8", "Capture impossible : " + err);
    return;
  }
  s_web.sendHeader("Location", "/capture");
  s_web.send(303);
}

static void handleCaptureStop() {
  capture_stop("arret manuel");
  s_web.sendHeader("Location", s_web.hasArg("dl") ? "/diag.zip" : "/capture");
  s_web.send(303);
}

static void handleCaptureErase() {
  capture_erase();
  s_web.sendHeader("Location", "/capture");
  s_web.send(303);
}

// Page protégée par le mot de passe de la console
static void onAuth(const char* uri, HTTPMethod m, void (*fn)()) {
  s_web.on(uri, m, [fn] {
    if (guard()) fn();
  });
}

void webui_init() {
  static const char* headers[] = {"Cookie", "Referer"};
  s_web.collectHeaders(headers, 2);
  s_web.on("/login", HTTP_GET, [] { handleLoginPage(); });
  s_web.on("/login", HTTP_POST, handleLogin);
  s_web.on("/logout", HTTP_POST, handleLogout);
  s_web.on("/setup", HTTP_ANY, handleSetup);
  onAuth("/", HTTP_GET, handleRoot);
  onAuth("/save", HTTP_POST, handleSave);
  onAuth("/status.json", HTTP_GET, handleStatusJson);
  onAuth("/notif/ack", HTTP_POST, handleAck);
  onAuth("/api/notifications", HTTP_GET, handleApiNotifications);
  onAuth("/api/pgns", HTTP_GET, handleApiPgns);
  onAuth("/diag.zip", HTTP_GET, handleDiagZip);
  onAuth("/capture", HTTP_GET, handleCapturePage);
  onAuth("/capture/start", HTTP_POST, handleCaptureStart);
  onAuth("/capture/stop", HTTP_POST, handleCaptureStop);
  onAuth("/capture/erase", HTTP_POST, handleCaptureErase);
  onAuth("/api/capture", HTTP_GET, [] { s_web.send(200, "application/json", capture_statusJson()); });
  onAuth("/buzzer", HTTP_POST, [] {
    buzzer_beep(1000);
    redirect("/");
  });
  onAuth("/io", HTTP_GET, handleIoPage);
  onAuth("/io/status", HTTP_GET, handleIoStatus);
  onAuth("/io/save", HTTP_POST, handleIoSave);
  onAuth("/api/io", HTTP_GET, [] { s_web.send(200, "application/json", io_statusJson()); });
  onAuth("/io/ack", HTTP_POST, [] {
    LOG("Console : alarmes acquittées");
    io_ackAll();
    redirect(s_web.header("Referer").endsWith("/io") ? "/io" : "/");
  });
  onAuth("/io/arm", HTTP_POST, [] {
    io_setArmed(s_web.arg("on") == "1");
    redirect("/io");
  });
  onAuth("/io/test", HTTP_POST, [] {
    if (s_web.hasArg("n")) io_testOutput(s_web.arg("n").toInt(), 2000);
    redirect("/io");
  });
  onAuth("/sd/mount", HTTP_POST, [] {
    sd_mount();
    redirect("/");
  });
  s_web.onNotFound([] {   // tout le reste renvoie vers la page principale
    s_web.sendHeader("Location", "/");
    s_web.send(302);
  });
  s_web.begin();
  // TODO : mise à jour du firmware par OTA (page /update), portail captif (DNS)
}

void webui_loop() {
  s_web.handleClient();
  if (s_restartAt && millis() > s_restartAt) ESP.restart();
}

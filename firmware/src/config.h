// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <Arduino.h>
#include <AlarmLogic.h>

constexpr int MAX_STA = 3;    // réseaux WiFi clients mémorisés (téléphone, Starlink, marina…)
constexpr int MAX_DEST = 3;

// Notre bateau chez les agrégateurs
enum OwnShipMode : uint8_t {
  OS_OFF = 0,          // jamais (confidentialité)
  OS_TRANSPONDER = 1,  // relayer les !AIVDO de notre transpondeur (réécrits en !AIVDM)
  OS_GPS = 2,          // générer nos trames à partir du GPS et de la configuration
  OS_AUTO = 3,         // transpondeur s'il émet, sinon trames générées
};   // destinations UDP AIS (MarineTraffic, AISHub, VesselFinder…)

struct WifiCred {
  String ssid;
  String pass;
};

struct AisDest {
  String name;
  String host;      // IP ou nom d'hôte fourni par l'agrégateur
  uint16_t port = 0;
  bool enabled = false;
};

// Entrées sur contacts secs et alarmes (lot 2, voir io.h). Structure simple (sans String) : copiée telle
// quelle vers la tâche des alarmes, et enregistrée en NVS comme un bloc.
constexpr int IO_INPUTS = 8;
constexpr int IO_NAME_LEN = 24;

struct IoConfig {
  char name[IO_INPUTS][IO_NAME_LEN] = {};      // vide = "DI1"…
  alarms::InputConfig in[IO_INPUTS];           // par défaut : entrée désactivée
  uint16_t reminderMin = 10;                   // rappel après acquittement si le défaut dure (0 = jamais)
};

struct Config {
  bool configured = false;     // false = premier démarrage

  String apSsid;               // point d'accès de la passerelle (installation et secours)
  String apPass;               // généré au premier démarrage, 8 caractères

  // Mot de passe de la console : seulement son empreinte PBKDF2-HMAC-SHA256 (voir auth.h)
  String admSalt;              // sel aléatoire, hexadécimal
  String admHash;              // empreinte, hexadécimal ; vide = mot de passe pas encore choisi

  WifiCred sta[MAX_STA];
  AisDest dest[MAX_DEST];

  uint32_t in1Baud = 38400;    // 0183 IN #1 (AIS)
  uint32_t in2Baud = 4800;     // 0183 IN #2 (instruments)
  bool in1Invert = false;
  bool in2Invert = false;

  // Notre bateau chez les agrégateurs (voir ownship.h)
  uint8_t ownShipMode = 0;     // OwnShipMode
  uint32_t osMmsi = 0;
  String osName;
  String osCallsign;
  uint8_t osType = 37;         // 37 plaisance, 36 voilier
  uint16_t osLength = 0;       // mètres
  uint16_t osBeam = 0;
  uint16_t osAntBow = 0;       // antenne GPS depuis l'étrave (0 = milieu)
  uint16_t osAntPort = 0;      // antenne GPS depuis bâbord (0 = milieu)
  bool udpBroadcast = true;    // diffusion locale UDP
  uint16_t udpPort = 10110;
  uint16_t tcpPort = 10110;

  bool displaySh1106 = false;  // false = SSD1306 (DFR0650)
  bool simulator = false;      // injecte des trames de test (jamais envoyées aux agrégateurs)

  IoConfig io;
  bool ioArmed = false;         // surveillance (intrusion) armée ; gardée au redémarrage
};

extern Config g_cfg;

void config_load();
void config_save();
void config_saveArmed();     // armement seul (écriture courte)
void config_factoryReset();

// Configuration au format TOML (boat.toml) ; mots de passe toujours masqués ("***").
// hideOwn : retire aussi l'identité de notre bateau (MMSI, nom, indicatif).
String config_toml(bool hideOwn);

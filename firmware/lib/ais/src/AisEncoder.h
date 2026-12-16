// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Encodage de messages AIS (ITU-R M.1371) en phrases NMEA 0183 !AIVDM / !AIVDO.
// C++ portable, sans dépendance Arduino : testable sur PC (voir firmware/test/host).

#include <stddef.h>
#include <stdint.h>

namespace ais {

// Valeurs "non disponible" au sens AIS
constexpr int32_t LON_NA = 108600000;   // 181°
constexpr int32_t LAT_NA = 54600000;    // 91°
constexpr uint16_t SOG_NA = 1023;
constexpr uint16_t COG_NA = 3600;
constexpr uint16_t HDG_NA = 511;
constexpr int8_t ROT_NA = -128;
constexpr uint8_t SEC_NA = 60;

// --- Écriture de bits ----------------------------------------------------------
class BitWriter {
 public:
  static constexpr size_t MAX_BITS = 1024;   // type 14 : jusqu'à 1008 bits
  void put(uint32_t value, unsigned nbits);   // non signé, MSB d'abord
  void putSigned(int32_t value, unsigned nbits);
  void putText(const char* s, unsigned nchars);   // texte AIS 6 bits, complété par '@'
  size_t bits() const { return nbits_; }
  bool overflow() const { return overflow_; }
  // Payload "armé" (6 bits -> caractère) ; renvoie le nombre de bits de remplissage
  unsigned armor(char* out, size_t outLen) const;

 private:
  uint8_t buf_[MAX_BITS / 8] = {0};
  size_t nbits_ = 0;
  bool overflow_ = false;
  unsigned get6(size_t bitPos) const;
};

// --- Champs communs ----------------------------------------------------------------
struct Header {
  uint8_t type = 0;
  uint8_t repeat = 0;
  uint32_t mmsi = 0;
};

// Types 1, 2, 3 : position classe A
struct PositionA {
  Header h;
  uint8_t navStatus = 15;
  int8_t rot = ROT_NA;          // déjà au format AIS (voir rotFromDegPerMin)
  uint16_t sog = SOG_NA;        // 0,1 nœud
  bool accuracy = false;
  int32_t lon = LON_NA;         // 1/10000 minute
  int32_t lat = LAT_NA;
  uint16_t cog = COG_NA;        // 0,1°
  uint16_t heading = HDG_NA;    // degrés
  uint8_t second = SEC_NA;
  uint8_t maneuver = 0;
  bool raim = false;
  uint32_t radio = 0;           // 19 bits
};

// Type 18 : position classe B
struct PositionB {
  Header h;
  uint16_t sog = SOG_NA;
  bool accuracy = false;
  int32_t lon = LON_NA;
  int32_t lat = LAT_NA;
  uint16_t cog = COG_NA;
  uint16_t heading = HDG_NA;
  uint8_t second = SEC_NA;
  bool csUnit = true;
  bool display = false;
  bool dsc = false;
  bool band = false;
  bool msg22 = false;
  bool assigned = false;
  bool raim = false;
  uint32_t radio = 0;           // 20 bits (sélecteur + état de communication)
};

struct Dimensions {
  uint16_t toBow = 0;           // 9 bits
  uint16_t toStern = 0;         // 9 bits
  uint8_t toPort = 0;           // 6 bits
  uint8_t toStarboard = 0;      // 6 bits
};

// Type 5 : données statiques et de voyage classe A
struct StaticA {
  Header h;
  uint8_t aisVersion = 0;
  uint32_t imo = 0;
  char callsign[8] = "";
  char name[21] = "";
  uint8_t shipType = 0;
  Dimensions dim;
  uint8_t epfd = 0;
  uint8_t etaMonth = 0, etaDay = 0, etaHour = 24, etaMinute = 60;
  uint8_t draught = 0;          // 0,1 m
  char destination[21] = "";
  bool dte = true;              // true = DTE non prêt (valeur par défaut AIS = 1)
};

// Type 24 partie A
struct StaticB_A {
  Header h;
  char name[21] = "";
};

// Type 24 partie B
struct StaticB_B {
  Header h;
  uint8_t shipType = 0;
  char vendor[8] = "";          // identifiant fabricant + modèle + numéro de série (7 caractères AIS)
  char callsign[8] = "";
  Dimensions dim;
  uint32_t mothership = 0;      // si navire auxiliaire (MMSI 98xxxxxxx) : remplace les dimensions
  uint8_t epfd = 0;
};

// Type 21 : aide à la navigation
struct AtoN {
  Header h;
  uint8_t aidType = 0;
  char name[35] = "";           // 20 caractères + 14 en extension
  bool accuracy = false;
  int32_t lon = LON_NA;
  int32_t lat = LAT_NA;
  Dimensions dim;
  uint8_t epfd = 0;
  uint8_t second = SEC_NA;
  bool offPosition = false;
  uint8_t regional = 0;
  bool raim = false;
  bool virtualAid = false;
  bool assigned = false;
};

// Type 19 : position étendue classe B
struct ExtendedB {
  Header h;
  uint16_t sog = SOG_NA;
  bool accuracy = false;
  int32_t lon = LON_NA;
  int32_t lat = LAT_NA;
  uint16_t cog = COG_NA;
  uint16_t heading = HDG_NA;
  uint8_t second = SEC_NA;
  uint8_t regional = 0;         // 4 bits
  char name[21] = "";
  uint8_t shipType = 0;
  Dimensions dim;
  uint8_t epfd = 0;
  bool raim = false;
  bool dte = true;
  bool assigned = false;
};

// Type 4 (station de base) ou 11 (réponse UTC/date)
struct BaseStation {
  Header h;
  uint16_t year = 0;            // 0 = non disponible
  uint8_t month = 0, day = 0, hour = 24, minute = 60, second = 60;
  bool accuracy = false;
  int32_t lon = LON_NA;
  int32_t lat = LAT_NA;
  uint8_t epfd = 0;
  bool raim = false;
  uint32_t radio = 0;           // 19 bits
};

// Type 9 : position d'aéronef SAR
struct SarAircraft {
  Header h;
  uint16_t altitude = 4095;     // mètres ; 4095 = non disponible, 4094 = 4094 m ou plus
  uint16_t sog = SOG_NA;        // ATTENTION : nœuds entiers (pas 0,1 nœud) ; 1022 = 1022 nœuds ou plus
  bool accuracy = false;
  int32_t lon = LON_NA;
  int32_t lat = LAT_NA;
  uint16_t cog = COG_NA;
  uint8_t second = SEC_NA;
  uint8_t regional = 0;         // 8 bits
  bool dte = true;
  bool assigned = false;
  bool raim = false;
  uint32_t radio = 0;           // 20 bits (sélecteur + état de communication)
};

// Type 14 : message de sécurité diffusé
struct SafetyBroadcast {
  Header h;
  char text[162] = "";          // 161 caractères AIS au maximum
};

// --- Conversions d'unités (valeurs physiques -> champs AIS) ----------------------------
int32_t lonFromDeg(double deg);          // hors plage / NaN -> LON_NA
int32_t latFromDeg(double deg);
uint16_t sogFromKnots(double kn);        // <0 -> SOG_NA ; >102,2 -> 1022
uint16_t cogFromDeg(double deg);         // <0 -> COG_NA
uint16_t headingFromDeg(double deg);     // <0 -> HDG_NA
int8_t rotFromDegPerMin(double degPerMin, bool available);
void sixbitSanitize(const char* in, char* out, size_t outLen);   // majuscules, caractères AIS valides

// --- Encodage -----------------------------------------------------------------------
bool encode(const PositionA& m, BitWriter& w);
bool encode(const PositionB& m, BitWriter& w);
bool encode(const StaticA& m, BitWriter& w);
bool encode(const StaticB_A& m, BitWriter& w);
bool encode(const StaticB_B& m, BitWriter& w);
bool encode(const AtoN& m, BitWriter& w);
bool encode(const ExtendedB& m, BitWriter& w);
bool encode(const BaseStation& m, BitWriter& w);
bool encode(const SarAircraft& m, BitWriter& w);
bool encode(const SafetyBroadcast& m, BitWriter& w);

// --- Lecture ---------------------------------------------------------------------------
// Premier fragment d'une phrase !xxVDM / !xxVDO : type de message, MMSI et, pour le type 24, la partie
// (0 = A, 1 = B ; 255 sinon). Faux si ce n'est pas un premier fragment AIS lisible.
bool peekHeader(const char* sentence, uint8_t& type, uint32_t& mmsi, uint8_t& part);

// --- Mise en phrases ------------------------------------------------------------------
// Appelée pour chaque phrase produite (sans CR/LF, somme de contrôle incluse)
typedef void (*SentenceSink)(const char* sentence, void* ctx);

class SentenceBuilder {
 public:
  static constexpr size_t MAX_PAYLOAD_PER_SENTENCE = 60;   // phrase <= 82 caractères
  // channel : 'A', 'B' ou 0 (vide) ; ownShip : !AIVDO au lieu de !AIVDM
  // Renvoie le nombre de phrases émises (0 si erreur)
  int build(const BitWriter& w, char channel, bool ownShip, SentenceSink sink, void* ctx);

 private:
  uint8_t nextSeqId_ = 0;   // identifiant de séquence 0..9 pour les messages en plusieurs phrases
};

}  // namespace ais

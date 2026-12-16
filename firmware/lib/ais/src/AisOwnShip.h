// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Génération des messages AIS de NOTRE bateau, à partir du GPS du bord et de la configuration.
// But : apparaître chez MarineTraffic (et autres agrégateurs) quand aucune station côtière ne capte
// notre VHF, typiquement au large, la passerelle ayant internet (Starlink, satellite…).
//
// Messages produits (classe B "CS", comme un transpondeur de plaisance) :
//   type 18  : position, toutes les 30 s en route (> 2 nœuds), toutes les 3 min sinon
//   type 24A : nom du navire        } toutes les 6 min (cadence d'un transpondeur classe B)
//   type 24B : type, indicatif, dimensions }
// Les phrases sont des !AIVDM : pour l'agrégateur, c'est une réception comme une autre.
//
// Sources de position acceptées (la plus récente l'emporte) :
//   0183 : RMC, GGA, VTG, HDT, HDG, THS (quel que soit le talker)
//   N2K  : 129025, 129026, 129029, 127250
// Aucune trame n'est produite sans position valide reçue depuis moins de FIX_TIMEOUT_MS.
// C++ portable (pas d'Arduino) : le temps est passé en paramètre, testable sur PC.

#include <N2kMsg.h>
#include <stdint.h>

#include "AisEncoder.h"

namespace ais {

struct OwnShipConfig {
  uint32_t mmsi = 0;
  char name[21] = "";
  char callsign[8] = "";
  uint8_t shipType = 37;        // 37 plaisance, 36 voilier
  uint16_t length = 0;          // mètres (0 = inconnu)
  uint16_t beam = 0;            // mètres
  uint16_t antennaFromBow = 0;  // position de l'antenne GPS ; 0 = milieu du bateau
  uint16_t antennaFromPort = 0;
};

class OwnShipReporter {
 public:
  static constexpr uint32_t FIX_TIMEOUT_MS = 10000;      // position plus vieille : on n'émet pas
  static constexpr uint32_t MOVING_PERIOD_MS = 30000;
  static constexpr uint32_t STOPPED_PERIOD_MS = 180000;
  static constexpr uint32_t STATIC_PERIOD_MS = 360000;
  static constexpr double MOVING_KN = 2.0;

  enum class State : uint8_t { BadMmsi, NoFix, Ok };

  // MMSI de navire : 9 chiffres, MID (3 premiers chiffres) entre 201 et 775
  static bool validMmsi(uint32_t mmsi);
  static void dimensions(const OwnShipConfig& c, Dimensions& d);

  void configure(const OwnShipConfig& c);
  const OwnShipConfig& config() const { return cfg_; }

  // simulated : donnée issue du simulateur (la position est marquée, voir simulatedFix())
  void feed0183(const char* line, uint32_t now, bool simulated = false);
  void feedN2k(const tN2kMsg& msg, uint32_t now);

  void setPosition(double lat, double lon, bool dgps, uint32_t now, bool simulated = false);
  void setCogSog(double cogDeg, double sogKn, uint32_t now);   // NaN = non disponible
  void setHeading(double trueDeg, uint32_t now);
  void setUtcSecond(int second, uint32_t now);
  void setUtc(int32_t daysSince1970, double secondsOfDay, uint32_t now);   // date et heure complètes

  // Heure UTC du GPS, extrapolée avec le temps de fonctionnement (pour régler l'horloge de la passerelle)
  bool utcEpoch(uint32_t now, int64_t& epochSeconds) const;
  static int32_t daysFromCivil(int y, unsigned m, unsigned d);

  // Produit les messages dus à l'instant now ; renvoie le nombre de messages AIS (pas de phrases)
  int poll(uint32_t now, SentenceSink sink, void* ctx);
  void forceAll() { forcePos_ = forceStatic_ = true; }   // tout émettre au prochain poll

  State state(uint32_t now) const;
  bool simulatedFix() const { return posSim_; }
  bool hasFix(uint32_t now) const { return posOk_ && now - posAt_ < FIX_TIMEOUT_MS; }
  double lat() const { return lat_; }
  double lon() const { return lon_; }
  double sog(uint32_t now) const;   // NaN si inconnu
  double cog(uint32_t now) const;
  double heading(uint32_t now) const;
  uint32_t sent() const { return sent_; }

 private:
  OwnShipConfig cfg_;
  SentenceBuilder builder_;
  bool channelB_ = false;
  bool forcePos_ = true, forceStatic_ = true;
  uint32_t lastPos_ = 0, lastStatic_ = 0;
  uint32_t sent_ = 0;

  // Chaque donnée : valeur, instant de réception, présente ou non
  double lat_ = 0, lon_ = 0;
  bool dgps_ = false, posSim_ = false, posOk_ = false;
  uint32_t posAt_ = 0;
  double sog_ = 0, cog_ = 0, hdg_ = 0;
  uint32_t sogAt_ = 0, cogAt_ = 0, hdgAt_ = 0;
  bool sogOk_ = false, cogOk_ = false, hdgOk_ = false;
  int utcSec_ = 60;
  uint32_t utcAt_ = 0;
  bool utcOk_ = false;
  int32_t utcDays_ = 0;
  double utcSod_ = 0;
  uint32_t utcFullAt_ = 0;
  bool utcFullOk_ = false;

  bool emit(const BitWriter& w, SentenceSink sink, void* ctx);
};

}  // namespace ais

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Inventaire des PGN vus sur le bus NMEA 2000 et détection des PGN inconnus.
//
// Chaque PGN reçu est classé :
//   Exploité      : la passerelle en fait quelque chose (aujourd'hui : les PGN AIS)
//   Connu         : présent dans la base CANboat, ignoré par la passerelle
//   Propriétaire  : plage réservée aux fabricants (le code fabricant est extrait du message)
//   Inconnu       : absent de la base -> notification
//
// Notifications émises (une fois par PGN et par démarrage) :
//   - PGN inconnu (alerte) ;
//   - PGN propriétaire (info) ;
//   - nouveau PGN apparu après la période d'apprentissage (info : un équipement a été ajouté ou rallumé) ;
//   - échec de conversion d'un PGN AIS (alerte).

#include <Arduino.h>

struct tN2kMsg;

enum class PgnStatus : uint8_t { Handled, Known, Proprietary, Unknown };

struct PgnEntry {
  uint32_t pgn = 0;
  PgnStatus status = PgnStatus::Unknown;
  uint32_t count = 0;
  uint32_t firstMs = 0;
  uint32_t lastMs = 0;
  uint32_t sources[8] = {0};   // bitmap des adresses sources
  uint16_t mfrCode = 0xFFFF;   // PGN propriétaire : code fabricant
  uint8_t lastLen = 0;         // taille réelle du dernier message
  uint8_t lastData[16] = {0};  // 16 premiers octets du dernier message (pour analyse)
};

constexpr int PGN_INV_MAX = 96;

void inv_record(const tN2kMsg& msg, bool handled);
void inv_aisFailed(uint32_t pgn, uint8_t source, int len);
int inv_count();
const PgnEntry* inv_get(int i);
const char* inv_statusText(PgnStatus s);
uint8_t inv_firstSource(const PgnEntry& e);

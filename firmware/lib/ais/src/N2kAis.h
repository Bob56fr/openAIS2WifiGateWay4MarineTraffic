// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Conversion des PGN AIS NMEA 2000 en phrases !AIVDM / !AIVDO.
// Dépend de la bibliothèque NMEA2000 (ttlappalainen) pour le décodage des PGN.
//
// PGN pris en charge :
//   129038 -> type 1/2/3 (position classe A)
//   129039 -> type 18    (position classe B)
//   129794 -> type 5     (statique et voyage classe A, 2 phrases)
//   129809 -> type 24A   (nom classe B)
//   129810 -> type 24B   (type, indicatif, dimensions classe B)
//   129041 -> type 21    (aide à la navigation)
//   129802 -> type 14    (message de sécurité)
//   129040 -> type 19    (position étendue classe B)      } décodés ici d'après la disposition des champs
//   129793 -> type 4/11  (station de base, UTC et date)   } de canboat (docs/canboat.json) : pas de
//   129798 -> type 9     (aéronef SAR)                    } décodeur dans la bibliothèque NMEA2000
//
// L'état de communication radio (19 bits), que la bibliothèque ignore pour 129038 / 129039, est relu
// directement dans les octets du message (bits 144 à 162, même position dans tous ces PGN).

#include <N2kMsg.h>

#include "AisEncoder.h"

class N2kAisConverter {
 public:
  N2kAisConverter(ais::SentenceSink sink, void* ctx) : sink_(sink), ctx_(ctx) {}

  static bool isAisPgn(unsigned long pgn);

  // Renvoie le nombre de phrases émises (0 si PGN non AIS ou non décodable)
  int handle(const tN2kMsg& msg);

  uint32_t converted() const { return converted_; }
  uint32_t failed() const { return failed_; }

 private:
  ais::SentenceSink sink_;
  void* ctx_;
  ais::SentenceBuilder builder_;
  uint32_t converted_ = 0;
  uint32_t failed_ = 0;

  int emit(const ais::BitWriter& w, bool ok, uint8_t transceiverInfo);
  int pgn129038(const tN2kMsg& m);
  int pgn129039(const tN2kMsg& m);
  int pgn129794(const tN2kMsg& m);
  int pgn129809(const tN2kMsg& m);
  int pgn129810(const tN2kMsg& m);
  int pgn129041(const tN2kMsg& m);
  int pgn129802(const tN2kMsg& m);
  int pgn129040(const tN2kMsg& m);
  int pgn129793(const tN2kMsg& m);
  int pgn129798(const tN2kMsg& m);
};

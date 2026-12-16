// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "pgn_db.h"

const char* pgn_name(uint32_t pgn) {
  size_t lo = 0, hi = PGN_NAMES_COUNT;
  while (lo < hi) {   // table triée : recherche dichotomique
    size_t mid = (lo + hi) / 2;
    if (PGN_NAMES[mid].pgn < pgn) lo = mid + 1;
    else hi = mid;
  }
  return (lo < PGN_NAMES_COUNT && PGN_NAMES[lo].pgn == pgn) ? PGN_NAMES[lo].name : nullptr;
}

const char* mfr_name(uint16_t code) {
  size_t lo = 0, hi = MFR_NAMES_COUNT;
  while (lo < hi) {
    size_t mid = (lo + hi) / 2;
    if (MFR_NAMES[mid].code < code) lo = mid + 1;
    else hi = mid;
  }
  return (lo < MFR_NAMES_COUNT && MFR_NAMES[lo].code == code) ? MFR_NAMES[lo].name : nullptr;
}

#pragma once
// Base des noms de PGN NMEA 2000 et des codes fabricants (générée depuis CANboat, voir tools/gen_pgn_db.py)

#include <stddef.h>
#include <stdint.h>

struct PgnName {
  uint32_t pgn;
  const char* name;
};

struct MfrName {
  uint16_t code;
  const char* name;
};

extern const PgnName PGN_NAMES[];
extern const size_t PGN_NAMES_COUNT;
extern const MfrName MFR_NAMES[];
extern const size_t MFR_NAMES_COUNT;

// PGN réservés aux messages propriétaires (contenu défini par chaque fabricant)
inline bool pgn_isProprietary(uint32_t pgn) {
  return pgn == 61184 || (pgn >= 65280 && pgn <= 65535) || pgn == 126720 || (pgn >= 130816 && pgn <= 131071);
}

const char* pgn_name(uint32_t pgn);   // nullptr si absent de la base
const char* mfr_name(uint16_t code);  // nullptr si inconnu

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <Arduino.h>

// Somme de contrôle NMEA : XOR des caractères entre '$'/'!' et '*' (exclus)
inline uint8_t nmea_checksum(const char* line) {
  uint8_t cs = 0;
  for (const char* p = line + 1; *p && *p != '*'; p++) cs ^= (uint8_t)*p;
  return cs;
}

inline int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

// Ligne sans CR/LF. Vrai si commence par $ ou ! et se termine par *hh correct.
inline bool nmea_validate(const char* line) {
  if (line[0] != '$' && line[0] != '!') return false;
  const char* star = strrchr(line, '*');
  if (!star || strlen(star) < 3) return false;
  int h = hexVal(star[1]), l = hexVal(star[2]);
  if (h < 0 || l < 0) return false;
  return nmea_checksum(line) == (uint8_t)(h * 16 + l);
}

// Phrase AIS : !xxVDM (autres navires) ou !xxVDO (notre bateau), quel que soit le talker
inline bool nmea_isAis(const char* line) {
  return line[0] == '!' && strlen(line) > 6 && line[3] == 'V' && line[4] == 'D' &&
         (line[5] == 'M' || line[5] == 'O');
}

inline bool nmea_isOwnShip(const char* line) { return nmea_isAis(line) && line[5] == 'O'; }

// Complète "corps" (commençant par $ ou !) avec *hh dans out
inline void nmea_finalize(const char* body, char* out, size_t outLen) {
  snprintf(out, outLen, "%s*%02X", body, nmea_checksum(body));
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "AisEncoder.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace ais {

// ===================================================================================
// BitWriter
// ===================================================================================
void BitWriter::put(uint32_t value, unsigned nbits) {
  if (nbits_ + nbits > MAX_BITS) {
    overflow_ = true;
    return;
  }
  for (int i = (int)nbits - 1; i >= 0; i--) {
    if ((value >> i) & 1u) buf_[nbits_ >> 3] |= (uint8_t)(0x80u >> (nbits_ & 7));
    nbits_++;
  }
}

void BitWriter::putSigned(int32_t value, unsigned nbits) {
  uint32_t mask = (nbits >= 32) ? 0xFFFFFFFFu : ((1u << nbits) - 1u);
  put((uint32_t)value & mask, nbits);
}

// Table AIS 6 bits : '@'..'_' -> 0..31, ' '..'?' -> 32..63
static uint8_t sixbitOf(char c) {
  uint8_t u = (uint8_t)c;
  if (u >= 'a' && u <= 'z') u = (uint8_t)(u - 'a' + 'A');
  if (u >= 0x40 && u <= 0x5F) return (uint8_t)(u - 0x40);
  if (u >= 0x20 && u <= 0x3F) return u;
  return 0x3F & ('?');   // caractère non représentable
}

void BitWriter::putText(const char* s, unsigned nchars) {
  size_t len = s ? strlen(s) : 0;
  for (unsigned i = 0; i < nchars; i++) put(i < len ? sixbitOf(s[i]) : 0 /* '@' */, 6);
}

unsigned BitWriter::get6(size_t bitPos) const {
  unsigned v = 0;
  for (int i = 0; i < 6; i++) {
    size_t p = bitPos + i;
    unsigned bit = (p < nbits_) ? ((buf_[p >> 3] >> (7 - (p & 7))) & 1u) : 0;
    v = (v << 1) | bit;
  }
  return v;
}

unsigned BitWriter::armor(char* out, size_t outLen) const {
  size_t nchars = (nbits_ + 5) / 6;
  if (outLen < nchars + 1) {
    if (outLen) out[0] = 0;
    return 0;
  }
  for (size_t i = 0; i < nchars; i++) {
    unsigned v = get6(i * 6);
    out[i] = (char)(v < 40 ? v + 48 : v + 56);
  }
  out[nchars] = 0;
  return (unsigned)(nchars * 6 - nbits_);
}

// ===================================================================================
// Conversions
// ===================================================================================
static bool bad(double v) { return isnan(v) || isinf(v); }

int32_t lonFromDeg(double deg) {
  if (bad(deg) || deg < -180.0 || deg > 180.0) return LON_NA;
  return (int32_t)lround(deg * 600000.0);
}

int32_t latFromDeg(double deg) {
  if (bad(deg) || deg < -90.0 || deg > 90.0) return LAT_NA;
  return (int32_t)lround(deg * 600000.0);
}

uint16_t sogFromKnots(double kn) {
  if (bad(kn) || kn < 0) return SOG_NA;
  long v = lround(kn * 10.0);
  return (uint16_t)(v > 1022 ? 1022 : v);
}

uint16_t cogFromDeg(double deg) {
  if (bad(deg) || deg < 0) return COG_NA;
  long v = lround(deg * 10.0) % 3600;
  return (uint16_t)v;
}

uint16_t headingFromDeg(double deg) {
  if (bad(deg) || deg < 0) return HDG_NA;
  return (uint16_t)(lround(deg) % 360);
}

// ROT_AIS = 4,733 * sqrt(ROT en °/min), signe conservé, borné à ±126
// (±127 = "virage > 5°/30 s sans indicateur de taux", information absente du NMEA 2000)
int8_t rotFromDegPerMin(double degPerMin, bool available) {
  if (!available || bad(degPerMin)) return ROT_NA;
  double r = 4.733 * sqrt(fabs(degPerMin));
  long v = lround(r);
  if (v > 126) v = 126;
  return (int8_t)(degPerMin < 0 ? -v : v);
}

bool peekHeader(const char* s, uint8_t& type, uint32_t& mmsi, uint8_t& part) {
  if (!s || s[0] != '!' || strlen(s) < 7 || s[3] != 'V' || s[4] != 'D' || (s[5] != 'M' && s[5] != 'O'))
    return false;
  // !AIVDM,<nb fragments>,<numéro>,<séquence>,<voie>,<payload>,<remplissage>*hh
  const char* f[7];
  int k = 0;
  for (const char* p = s; *p && k < 7; p++)
    if (*p == ',') f[k++] = p + 1;
  if (k < 6 || f[1][0] != '1' || f[1][1] != ',') return false;   // pas le premier fragment
  const char* pl = f[4];
  uint64_t bits = 0;
  int n = 0;
  for (; n < 7 && pl[n] && pl[n] != ','; n++) {   // 7 caractères = 42 bits
    int v = (uint8_t)pl[n] - 48;
    if (v > 40) v -= 8;
    if (v < 0 || v > 63) return false;
    bits = (bits << 6) | (uint64_t)v;
  }
  if (n < 7) return false;
  type = (uint8_t)(bits >> 36);
  mmsi = (uint32_t)((bits >> 4) & 0x3FFFFFFF);
  part = type == 24 ? (uint8_t)((bits >> 2) & 3) : 255;
  return type >= 1 && type <= 27;
}

void sixbitSanitize(const char* in, char* out, size_t outLen) {
  if (!outLen) return;
  size_t n = 0;
  for (; in && *in && n + 1 < outLen; in++) {
    char c = *in;
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if ((uint8_t)c < 0x20 || (uint8_t)c > 0x5F) c = ' ';
    out[n++] = c;
  }
  // supprime le bourrage final ('@' ou espaces)
  while (n > 0 && (out[n - 1] == '@' || out[n - 1] == ' ')) n--;
  out[n] = 0;
}

// ===================================================================================
// Messages
// ===================================================================================
static void putHeader(BitWriter& w, const Header& h, uint8_t defaultType) {
  w.put(h.type ? h.type : defaultType, 6);
  w.put(h.repeat & 3, 2);
  w.put(h.mmsi, 30);
}

static void putDimensions(BitWriter& w, const Dimensions& d) {
  w.put(d.toBow > 511 ? 511 : d.toBow, 9);
  w.put(d.toStern > 511 ? 511 : d.toStern, 9);
  w.put(d.toPort > 63 ? 63 : d.toPort, 6);
  w.put(d.toStarboard > 63 ? 63 : d.toStarboard, 6);
}

bool encode(const PositionA& m, BitWriter& w) {
  uint8_t t = (m.h.type >= 1 && m.h.type <= 3) ? m.h.type : 1;
  w.put(t, 6);
  w.put(m.h.repeat & 3, 2);
  w.put(m.h.mmsi, 30);
  w.put(m.navStatus & 0x0F, 4);
  w.putSigned(m.rot, 8);
  w.put(m.sog, 10);
  w.put(m.accuracy, 1);
  w.putSigned(m.lon, 28);
  w.putSigned(m.lat, 27);
  w.put(m.cog, 12);
  w.put(m.heading, 9);
  w.put(m.second > 63 ? SEC_NA : m.second, 6);
  w.put(m.maneuver & 3, 2);
  w.put(0, 3);   // spare
  w.put(m.raim, 1);
  w.put(m.radio & 0x7FFFF, 19);
  return !w.overflow() && w.bits() == 168;
}

bool encode(const PositionB& m, BitWriter& w) {
  putHeader(w, m.h, 18);
  w.put(0, 8);   // réservé
  w.put(m.sog, 10);
  w.put(m.accuracy, 1);
  w.putSigned(m.lon, 28);
  w.putSigned(m.lat, 27);
  w.put(m.cog, 12);
  w.put(m.heading, 9);
  w.put(m.second > 63 ? SEC_NA : m.second, 6);
  w.put(0, 2);   // réservé
  w.put(m.csUnit, 1);
  w.put(m.display, 1);
  w.put(m.dsc, 1);
  w.put(m.band, 1);
  w.put(m.msg22, 1);
  w.put(m.assigned, 1);
  w.put(m.raim, 1);
  w.put(m.radio & 0xFFFFF, 20);
  return !w.overflow() && w.bits() == 168;
}

bool encode(const StaticA& m, BitWriter& w) {
  putHeader(w, m.h, 5);
  w.put(m.aisVersion & 3, 2);
  w.put(m.imo, 30);
  w.putText(m.callsign, 7);
  w.putText(m.name, 20);
  w.put(m.shipType, 8);
  putDimensions(w, m.dim);
  w.put(m.epfd & 0x0F, 4);
  w.put(m.etaMonth & 0x0F, 4);
  w.put(m.etaDay & 0x1F, 5);
  w.put(m.etaHour & 0x1F, 5);
  w.put(m.etaMinute & 0x3F, 6);
  w.put(m.draught, 8);
  w.putText(m.destination, 20);
  w.put(m.dte, 1);
  w.put(0, 1);   // spare
  return !w.overflow() && w.bits() == 424;
}

bool encode(const StaticB_A& m, BitWriter& w) {
  putHeader(w, m.h, 24);
  w.put(0, 2);   // partie A
  w.putText(m.name, 20);
  return !w.overflow() && w.bits() == 160;
}

bool encode(const StaticB_B& m, BitWriter& w) {
  putHeader(w, m.h, 24);
  w.put(1, 2);   // partie B
  w.put(m.shipType, 8);
  w.putText(m.vendor, 7);
  w.putText(m.callsign, 7);
  bool auxiliary = (m.h.mmsi / 10000000u) == 98u;
  if (auxiliary) w.put(m.mothership, 30);
  else putDimensions(w, m.dim);
  w.put(m.epfd & 0x0F, 4);
  w.put(0, 2);   // spare
  return !w.overflow() && w.bits() == 168;
}

bool encode(const AtoN& m, BitWriter& w) {
  putHeader(w, m.h, 21);
  w.put(m.aidType & 0x1F, 5);
  w.putText(m.name, 20);
  w.put(m.accuracy, 1);
  w.putSigned(m.lon, 28);
  w.putSigned(m.lat, 27);
  putDimensions(w, m.dim);
  w.put(m.epfd & 0x0F, 4);
  w.put(m.second > 63 ? SEC_NA : m.second, 6);
  w.put(m.offPosition, 1);
  w.put(m.regional, 8);
  w.put(m.raim, 1);
  w.put(m.virtualAid, 1);
  w.put(m.assigned, 1);
  w.put(0, 1);   // spare
  // Extension du nom (caractères 21 à 34), puis bourrage jusqu'à un multiple de 8 bits
  size_t len = strlen(m.name);
  if (len > 20) w.putText(m.name + 20, (unsigned)(len - 20 > 14 ? 14 : len - 20));
  if (w.bits() % 8) w.put(0, 8 - (unsigned)(w.bits() % 8));
  return !w.overflow() && w.bits() >= 272;
}

bool encode(const ExtendedB& m, BitWriter& w) {
  putHeader(w, m.h, 19);
  w.put(0, 8);   // réservé
  w.put(m.sog, 10);
  w.put(m.accuracy, 1);
  w.putSigned(m.lon, 28);
  w.putSigned(m.lat, 27);
  w.put(m.cog, 12);
  w.put(m.heading, 9);
  w.put(m.second > 63 ? SEC_NA : m.second, 6);
  w.put(m.regional & 0x0F, 4);
  w.putText(m.name, 20);
  w.put(m.shipType, 8);
  putDimensions(w, m.dim);
  w.put(m.epfd & 0x0F, 4);
  w.put(m.raim, 1);
  w.put(m.dte, 1);
  w.put(m.assigned, 1);
  w.put(0, 4);   // spare
  return !w.overflow() && w.bits() == 312;
}

bool encode(const BaseStation& m, BitWriter& w) {
  putHeader(w, m.h, 4);
  w.put(m.year > 9999 ? 0 : m.year, 14);
  w.put(m.month & 0x0F, 4);
  w.put(m.day & 0x1F, 5);
  w.put(m.hour & 0x1F, 5);
  w.put(m.minute & 0x3F, 6);
  w.put(m.second & 0x3F, 6);
  w.put(m.accuracy, 1);
  w.putSigned(m.lon, 28);
  w.putSigned(m.lat, 27);
  w.put(m.epfd & 0x0F, 4);
  w.put(0, 10);   // spare
  w.put(m.raim, 1);
  w.put(m.radio & 0x7FFFF, 19);
  return !w.overflow() && w.bits() == 168;
}

bool encode(const SarAircraft& m, BitWriter& w) {
  putHeader(w, m.h, 9);
  w.put(m.altitude > 4095 ? 4095 : m.altitude, 12);
  w.put(m.sog, 10);
  w.put(m.accuracy, 1);
  w.putSigned(m.lon, 28);
  w.putSigned(m.lat, 27);
  w.put(m.cog, 12);
  w.put(m.second > 63 ? SEC_NA : m.second, 6);
  w.put(m.regional, 8);
  w.put(m.dte, 1);
  w.put(0, 3);   // spare
  w.put(m.assigned, 1);
  w.put(m.raim, 1);
  w.put(m.radio & 0xFFFFF, 20);
  return !w.overflow() && w.bits() == 168;
}

bool encode(const SafetyBroadcast& m, BitWriter& w) {
  putHeader(w, m.h, 14);
  w.put(0, 2);   // spare
  size_t len = strlen(m.text);
  if (len > 161) len = 161;
  w.putText(m.text, (unsigned)len);
  return !w.overflow();
}

// ===================================================================================
// Phrases NMEA
// ===================================================================================
int SentenceBuilder::build(const BitWriter& w, char channel, bool ownShip, SentenceSink sink, void* ctx) {
  char payload[BitWriter::MAX_BITS / 6 + 2];
  unsigned fill = w.armor(payload, sizeof(payload));
  size_t len = strlen(payload);
  if (len == 0 || w.overflow()) return 0;

  int total = (int)((len + MAX_PAYLOAD_PER_SENTENCE - 1) / MAX_PAYLOAD_PER_SENTENCE);
  if (total > 9) return 0;

  char seq[2] = {0, 0};
  if (total > 1) {
    seq[0] = (char)('0' + nextSeqId_);
    nextSeqId_ = (uint8_t)((nextSeqId_ + 1) % 10);
  }
  char chan[2] = {channel, 0};

  for (int i = 0; i < total; i++) {
    size_t off = (size_t)i * MAX_PAYLOAD_PER_SENTENCE;
    size_t n = len - off < MAX_PAYLOAD_PER_SENTENCE ? len - off : MAX_PAYLOAD_PER_SENTENCE;
    char part[MAX_PAYLOAD_PER_SENTENCE + 1];
    memcpy(part, payload + off, n);
    part[n] = 0;

    char body[100];
    snprintf(body, sizeof(body), "!AIVD%c,%d,%d,%s,%s,%s,%u", ownShip ? 'O' : 'M', total, i + 1, seq, chan, part,
             i == total - 1 ? fill : 0u);
    uint8_t cs = 0;
    for (const char* p = body + 1; *p; p++) cs ^= (uint8_t)*p;
    char sentence[104];
    snprintf(sentence, sizeof(sentence), "%s*%02X", body, cs);
    sink(sentence, ctx);
  }
  return total;
}

}  // namespace ais

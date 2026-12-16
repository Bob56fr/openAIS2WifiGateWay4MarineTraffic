// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "AisOwnShip.h"

#include <N2kMessages.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace ais {

static constexpr double RAD2DEG = 180.0 / 3.14159265358979323846;
static constexpr double MS2KN = 3600.0 / 1852.0;
// Classe B "CS" : sélecteur ITDMA (1) + état de communication fixe 1100000000000000110 (ITU-R M.1371)
static constexpr uint32_t CS_RADIO = (1u << 19) | 393222u;

// --- Configuration ---------------------------------------------------------------------
bool OwnShipReporter::validMmsi(uint32_t mmsi) {
  if (mmsi < 100000000u || mmsi > 999999999u) return false;
  uint32_t mid = mmsi / 1000000u;
  return mid >= 201 && mid <= 775;
}

static uint16_t clampU(long v, long max) { return (uint16_t)(v < 0 ? 0 : (v > max ? max : v)); }

void OwnShipReporter::dimensions(const OwnShipConfig& c, Dimensions& d) {
  d = Dimensions();
  if (c.length) {
    long bow = c.antennaFromBow && c.antennaFromBow < c.length ? c.antennaFromBow : (c.length + 1) / 2;
    d.toBow = clampU(bow, 511);
    d.toStern = clampU((long)c.length - bow, 511);
  }
  if (c.beam) {
    long port = c.antennaFromPort && c.antennaFromPort < c.beam ? c.antennaFromPort : (c.beam + 1) / 2;
    d.toPort = (uint8_t)clampU(port, 63);
    d.toStarboard = (uint8_t)clampU((long)c.beam - port, 63);
  }
}

void OwnShipReporter::configure(const OwnShipConfig& c) {
  cfg_ = c;
  forceAll();
}

// --- Entrées ------------------------------------------------------------------------------
void OwnShipReporter::setPosition(double lat, double lon, bool dgps, uint32_t now, bool simulated) {
  if (isnan(lat) || isnan(lon) || fabs(lat) > 90 || fabs(lon) > 180) return;
  if (lat == 0 && lon == 0) return;   // valeur typique d'un GPS sans fix
  lat_ = lat;
  lon_ = lon;
  dgps_ = dgps;
  posSim_ = simulated;
  posAt_ = now;
  posOk_ = true;
}

void OwnShipReporter::setCogSog(double cogDeg, double sogKn, uint32_t now) {
  if (!isnan(sogKn) && sogKn >= 0) {
    sog_ = sogKn;
    sogAt_ = now;
    sogOk_ = true;
  }
  if (!isnan(cogDeg) && cogDeg >= 0) {
    cog_ = fmod(cogDeg, 360.0);
    cogAt_ = now;
    cogOk_ = true;
  }
}

void OwnShipReporter::setHeading(double trueDeg, uint32_t now) {
  if (isnan(trueDeg)) return;
  trueDeg = fmod(trueDeg, 360.0);
  if (trueDeg < 0) trueDeg += 360.0;
  hdg_ = trueDeg;
  hdgAt_ = now;
  hdgOk_ = true;
}

void OwnShipReporter::setUtcSecond(int second, uint32_t now) {
  if (second < 0 || second > 59) return;
  utcSec_ = second;
  utcAt_ = now;
  utcOk_ = true;
}

int32_t OwnShipReporter::daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

void OwnShipReporter::setUtc(int32_t days, double sod, uint32_t now) {
  if (days < 19000 || days > 40000 || sod < 0 || sod >= 86401) return;   // 2022..2079
  utcDays_ = days;
  utcSod_ = sod;
  utcFullAt_ = now;
  utcFullOk_ = true;
}

bool OwnShipReporter::utcEpoch(uint32_t now, int64_t& epoch) const {
  if (!utcFullOk_) return false;
  epoch = (int64_t)utcDays_ * 86400 + (int64_t)utcSod_ + (int64_t)((now - utcFullAt_) / 1000);
  return true;
}

double OwnShipReporter::sog(uint32_t now) const {
  return sogOk_ && now - sogAt_ < FIX_TIMEOUT_MS ? sog_ : NAN;
}
double OwnShipReporter::cog(uint32_t now) const {
  return cogOk_ && now - cogAt_ < FIX_TIMEOUT_MS ? cog_ : NAN;
}
double OwnShipReporter::heading(uint32_t now) const {
  return hdgOk_ && now - hdgAt_ < FIX_TIMEOUT_MS ? hdg_ : NAN;
}

// --- NMEA 0183 -------------------------------------------------------------------------------
// Découpe "$GPRMC,a,b*hh" en champs (le champ 0 est l'adresse). Renvoie le nombre de champs.
static int split(const char* line, char* buf, size_t bufLen, const char** f, int maxF) {
  size_t n = 0;
  while (line[n] && line[n] != '*' && n + 1 < bufLen) {
    buf[n] = line[n];
    n++;
  }
  buf[n] = 0;
  int k = 0;
  f[k++] = buf;
  for (size_t i = 0; i < n && k < maxF; i++) {
    if (buf[i] == ',') {
      buf[i] = 0;
      f[k++] = buf + i + 1;
    }
  }
  return k;
}

static double num(const char* s) { return *s ? atof(s) : NAN; }

// ddmm.mmmm + hémisphère -> degrés décimaux
static double angle(const char* v, const char* hemi) {
  if (!*v || !*hemi) return NAN;
  double x = atof(v);
  double deg = floor(x / 100.0);
  double r = deg + (x - deg * 100.0) / 60.0;
  return (*hemi == 'S' || *hemi == 'W') ? -r : r;
}

static int utcSecond(const char* hhmmss) {
  if (strlen(hhmmss) < 6) return -1;
  return (hhmmss[4] - '0') * 10 + (hhmmss[5] - '0');
}

void OwnShipReporter::feed0183(const char* line, uint32_t now, bool simulated) {
  if (line[0] != '$' || strlen(line) < 7) return;
  char buf[100];
  const char* f[24];
  int n = split(line, buf, sizeof(buf), f, 24);
  const char* id = f[0] + 3;   // ignore le talker (GP, GN, II…)
  auto fld = [&](int i) -> const char* { return i < n ? f[i] : ""; };

  if (!strcmp(id, "RMC")) {
    // 1 heure, 2 état A/V, 3-4 lat, 5-6 lon, 7 SOG, 8 COG, 9 date, 10-11 déclinaison, 12 mode
    if (fld(2)[0] != 'A') return;
    char mode = fld(12)[0];
    if (mode == 'N' || mode == 'E' || mode == 'M' || mode == 'S') return;   // pas de vrai fix
    setUtcSecond(utcSecond(fld(1)), now);
    const char* t = fld(1);
    const char* d = fld(9);   // ddmmyy
    if (!simulated && strlen(t) >= 6 && strlen(d) == 6) {
      int dd = (d[0] - '0') * 10 + (d[1] - '0'), mm = (d[2] - '0') * 10 + (d[3] - '0');
      int yy = 2000 + (d[4] - '0') * 10 + (d[5] - '0');
      double sod = ((t[0] - '0') * 10 + (t[1] - '0')) * 3600.0 + ((t[2] - '0') * 10 + (t[3] - '0')) * 60.0 + atof(t + 4);
      if (mm >= 1 && mm <= 12 && dd >= 1 && dd <= 31) setUtc(daysFromCivil(yy, mm, dd), sod, now);
    }
    setPosition(angle(fld(3), fld(4)), angle(fld(5), fld(6)), mode == 'D', now, simulated);
    setCogSog(num(fld(8)), num(fld(7)), now);
  } else if (!strcmp(id, "GGA")) {
    // 1 heure, 2-3 lat, 4-5 lon, 6 qualité (0 invalide, 1 GPS, 2 DGPS, 4/5 RTK, 6 estimé)
    int q = atoi(fld(6));
    if (q < 1 || q > 5) return;
    setUtcSecond(utcSecond(fld(1)), now);
    setPosition(angle(fld(2), fld(3)), angle(fld(4), fld(5)), q != 1, now, simulated);
  } else if (!strcmp(id, "VTG")) {
    // 1 COG vrai, 5 SOG nœuds, 9 mode
    char mode = fld(9)[0];
    if (mode == 'N' || mode == 'E') return;
    setCogSog(num(fld(1)), num(fld(5)), now);
  } else if (!strcmp(id, "HDT")) {
    setHeading(num(fld(1)), now);
  } else if (!strcmp(id, "THS")) {
    if (fld(2)[0] == 'A') setHeading(num(fld(1)), now);
  } else if (!strcmp(id, "HDG")) {
    // cap magnétique + déviation + déclinaison ; sans déclinaison, le cap vrai est inconnu
    double mag = num(fld(1)), dev = num(fld(2)), var = num(fld(4));
    if (isnan(mag) || isnan(var)) return;
    if (isnan(dev)) dev = 0;
    if (fld(3)[0] == 'W') dev = -dev;
    if (fld(5)[0] == 'W') var = -var;
    setHeading(mag + dev + var, now);
  }
}

// --- NMEA 2000 -------------------------------------------------------------------------------
void OwnShipReporter::feedN2k(const tN2kMsg& msg, uint32_t now) {
  switch (msg.PGN) {
    case 129025: {
      double lat, lon;
      if (ParseN2kPGN129025(msg, lat, lon) && !N2kIsNA(lat) && !N2kIsNA(lon)) setPosition(lat, lon, false, now);
      break;
    }
    case 129026: {
      unsigned char sid;
      tN2kHeadingReference ref;
      double cog, sog;
      if (!ParseN2kPGN129026(msg, sid, ref, cog, sog)) break;
      double c = (ref == N2khr_true && !N2kIsNA(cog)) ? cog * RAD2DEG : NAN;
      double s = N2kIsNA(sog) ? NAN : sog * MS2KN;
      setCogSog(c, s, now);
      break;
    }
    case 129029: {
      unsigned char sid, nSat, nRef;
      uint16_t days, refId;
      double secs, lat, lon, alt, hdop, pdop, geo, age;
      tN2kGNSStype type, refType;
      tN2kGNSSmethod method;
      if (!ParseN2kPGN129029(msg, sid, days, secs, lat, lon, alt, type, method, nSat, hdop, pdop, geo, nRef,
                             refType, refId, age))
        break;
      if (method < N2kGNSSm_GNSSfix || method > N2kGNSSm_RTKFloat) break;   // pas de fix, estimé, simulé…
      if (N2kIsNA(lat) || N2kIsNA(lon)) break;
      if (!N2kIsNA(secs)) {
        setUtcSecond((int)fmod(secs, 60.0), now);
        if (days != 0xFFFF) setUtc(days, secs, now);
      }
      setPosition(lat, lon, method != N2kGNSSm_GNSSfix, now);
      break;
    }
    case 127250: {
      unsigned char sid;
      double hdg, dev, var;
      tN2kHeadingReference ref;
      if (!ParseN2kPGN127250(msg, sid, hdg, dev, var, ref) || N2kIsNA(hdg)) break;
      if (ref == N2khr_true) {
        setHeading(hdg * RAD2DEG, now);
      } else if (ref == N2khr_magnetic && !N2kIsNA(var)) {
        setHeading((hdg + (N2kIsNA(dev) ? 0 : dev) + var) * RAD2DEG, now);
      }
      break;
    }
    default: break;
  }
}

// --- Émission -----------------------------------------------------------------------------------
OwnShipReporter::State OwnShipReporter::state(uint32_t now) const {
  if (!validMmsi(cfg_.mmsi)) return State::BadMmsi;
  if (!hasFix(now)) return State::NoFix;
  return State::Ok;
}

bool OwnShipReporter::emit(const BitWriter& w, SentenceSink sink, void* ctx) {
  if (w.overflow()) return false;
  char ch = channelB_ ? 'B' : 'A';   // alternance des voies, comme un transpondeur
  channelB_ = !channelB_;
  if (!builder_.build(w, ch, false, sink, ctx)) return false;
  sent_++;
  return true;
}

int OwnShipReporter::poll(uint32_t now, SentenceSink sink, void* ctx) {
  if (state(now) != State::Ok) return 0;
  int count = 0;

  double s = sog(now);
  uint32_t period = (!isnan(s) && s > MOVING_KN) ? MOVING_PERIOD_MS : STOPPED_PERIOD_MS;
  if (forcePos_ || now - lastPos_ >= period) {
    PositionB p;
    p.h.type = 18;
    p.h.mmsi = cfg_.mmsi;
    p.sog = sogFromKnots(s);
    p.accuracy = dgps_;
    p.lon = lonFromDeg(lon_);
    p.lat = latFromDeg(lat_);
    p.cog = cogFromDeg(cog(now));
    p.heading = headingFromDeg(heading(now));
    p.second = (utcOk_ && now - utcAt_ < FIX_TIMEOUT_MS) ? (uint8_t)utcSec_ : SEC_NA;
    p.csUnit = true;
    p.radio = CS_RADIO;
    BitWriter w;
    if (encode(p, w) && emit(w, sink, ctx)) count++;
    lastPos_ = now;
    forcePos_ = false;
  }

  if (forceStatic_ || now - lastStatic_ >= STATIC_PERIOD_MS) {
    StaticB_A a;
    a.h.type = 24;
    a.h.mmsi = cfg_.mmsi;
    sixbitSanitize(cfg_.name, a.name, sizeof(a.name));
    BitWriter wa;
    if (encode(a, wa) && emit(wa, sink, ctx)) count++;

    StaticB_B b;
    b.h.type = 24;
    b.h.mmsi = cfg_.mmsi;
    b.shipType = cfg_.shipType;
    sixbitSanitize(cfg_.callsign, b.callsign, sizeof(b.callsign));
    dimensions(cfg_, b.dim);
    b.epfd = 1;   // GPS
    BitWriter wb;
    if (encode(b, wb) && emit(wb, sink, ctx)) count++;
    lastStatic_ = now;
    forceStatic_ = false;
  }
  return count;
}

}  // namespace ais

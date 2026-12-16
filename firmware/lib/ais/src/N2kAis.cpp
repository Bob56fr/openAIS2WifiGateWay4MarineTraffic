// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "N2kAis.h"

#include <N2kMessages.h>
#include <math.h>
#include <string.h>

using namespace ais;

namespace {

constexpr double RAD2DEG = 57.29577951308232;
constexpr double MS2KN = 1.9438444924406046;

bool na(double v) { return v == N2kDoubleNA || v < -1e8 || isnan(v); }

double degOrNa(double rad) { return na(rad) ? -1.0 : rad * RAD2DEG; }
double knOrNa(double ms) { return na(ms) ? -1.0 : ms * MS2KN; }
double latOrNa(double d) { return na(d) ? 1000.0 : d; }   // hors plage -> "non disponible"

// Dimensions AIS à partir de la longueur, largeur et position de l'antenne (mètres)
Dimensions dims(double length, double beam, double fromStbd, double fromBow) {
  Dimensions d;
  if (!na(length) && !na(fromBow) && length >= fromBow) {
    d.toBow = (uint16_t)lround(fromBow);
    d.toStern = (uint16_t)lround(length - fromBow);
  }
  if (!na(beam) && !na(fromStbd) && beam >= fromStbd) {
    d.toStarboard = (uint8_t)(lround(fromStbd) > 63 ? 63 : lround(fromStbd));
    long port = lround(beam - fromStbd);
    d.toPort = (uint8_t)(port > 63 ? 63 : port);
  }
  return d;
}

// Jours depuis 1970 -> année / mois / jour (algorithme "civil from days", H. Hinnant)
void civilFromDays(long z, int& year, int& month, int& day) {
  z += 719468;
  long era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  unsigned mp = (5 * doy + 2) / 153;
  day = (int)(doy - (153 * mp + 2) / 5 + 1);
  month = (int)(mp < 10 ? mp + 3 : mp - 9);
  year = (int)((long)yoe + era * 400 + (month <= 2 ? 1 : 0));
}

// --- Lecture directe des champs N2K (bits rangés octet de poids faible d'abord) -----------
bool has(const tN2kMsg& m, int off, int len) { return (off + len + 7) / 8 <= m.DataLen; }

uint32_t bits(const tN2kMsg& m, int off, int len) {
  uint32_t v = 0;
  for (int i = 0; i < len; i++) {
    int b = off + i;
    if ((m.Data[b >> 3] >> (b & 7)) & 1) v |= 1u << i;
  }
  return v;
}

// Entier signé 32 bits * résolution ; 0x7FFFFFFF = non disponible
double sdouble32(const tN2kMsg& m, int off, double res) {
  uint32_t v = bits(m, off, 32);
  return v == 0x7FFFFFFFu ? N2kDoubleNA : (int32_t)v * res;
}

// Entier non signé 16 bits * résolution ; 0xFFFD..0xFFFF = non disponible / réservé
double udouble16(const tN2kMsg& m, int off, double res) {
  uint32_t v = bits(m, off, 16);
  return v >= 0xFFFDu ? N2kDoubleNA : v * res;
}

// Chaîne de longueur fixe (bourrage '@', espace, 0 ou 0xFF)
void fixedStr(const tN2kMsg& m, int byteOff, int len, char* out, size_t outLen) {
  char tmp[64];
  int n = 0;
  for (int i = 0; i < len && n < (int)sizeof(tmp) - 1; i++) {
    uint8_t c = m.Data[byteOff + i];
    if (c == 0 || c == 0xFF) break;
    tmp[n++] = (char)c;
  }
  tmp[n] = 0;
  sixbitSanitize(tmp, out, outLen);
}

// État de communication radio : bits 144..162 dans 129038, 129039, 129793, 129798.
// Tous les bits à 1 (0x7FFFF) = "non disponible" en N2K (c'est ce qu'écrit la bibliothèque NMEA2000) -> 0.
uint32_t commState(const tN2kMsg& m) {
  if (!has(m, 144, 19)) return 0;
  uint32_t v = bits(m, 144, 19);
  return v == 0x7FFFFu ? 0 : v;
}

char channelOf(uint8_t info) {
  switch (info) {
    case N2kaischannel_A_VDL_reception:
    case N2kaischannel_A_VDL_transmission: return 'A';
    case N2kaischannel_B_VDL_reception:
    case N2kaischannel_B_VDL_transmission: return 'B';
    default: return 0;
  }
}

// Émis par notre propre transpondeur -> !AIVDO
bool ownShipOf(uint8_t info) {
  return info == N2kaischannel_A_VDL_transmission || info == N2kaischannel_B_VDL_transmission ||
         info == N2kaisown_information_not_broadcast;
}

}  // namespace

bool N2kAisConverter::isAisPgn(unsigned long pgn) {
  switch (pgn) {
    case 129038: case 129039: case 129794: case 129809: case 129810: case 129041: case 129802: case 129040: case 129793: case 129798: return true;
    default: return false;
  }
}

int N2kAisConverter::handle(const tN2kMsg& msg) {
  switch (msg.PGN) {
    case 129038: return pgn129038(msg);
    case 129039: return pgn129039(msg);
    case 129794: return pgn129794(msg);
    case 129809: return pgn129809(msg);
    case 129810: return pgn129810(msg);
    case 129041: return pgn129041(msg);
    case 129802: return pgn129802(msg);
    case 129040: return pgn129040(msg);
    case 129793: return pgn129793(msg);
    case 129798: return pgn129798(msg);
    default: return 0;
  }
}

int N2kAisConverter::emit(const BitWriter& w, bool ok, uint8_t info) {
  if (!ok) {
    failed_++;
    return 0;
  }
  int n = builder_.build(w, channelOf(info), ownShipOf(info), sink_, ctx_);
  if (n > 0) converted_++;
  else failed_++;
  return n;
}

int N2kAisConverter::pgn129038(const tN2kMsg& m) {
  uint8_t msgId, seconds, sid;
  tN2kAISRepeat repeat;
  uint32_t mmsi;
  double lat, lon, cog, sog, heading, rot;
  bool accuracy, raim;
  tN2kAISNavStatus nav;
  tN2kAISTransceiverInformation info;
  if (!ParseN2kPGN129038(m, msgId, repeat, mmsi, lat, lon, accuracy, raim, seconds, cog, sog, heading, rot, nav,
                         info, sid)) {
    failed_++;
    return 0;
  }
  PositionA p;
  p.h.type = msgId;
  p.h.repeat = (uint8_t)repeat;
  p.h.mmsi = mmsi;
  p.navStatus = (uint8_t)nav;
  p.rot = rotFromDegPerMin(na(rot) ? 0 : rot * RAD2DEG * 60.0, !na(rot));
  p.sog = sogFromKnots(knOrNa(sog));
  p.accuracy = accuracy;
  p.lon = lonFromDeg(latOrNa(lon));
  p.lat = latFromDeg(latOrNa(lat));
  p.cog = cogFromDeg(degOrNa(cog));
  p.heading = headingFromDeg(degOrNa(heading));
  p.second = seconds;
  p.raim = raim;
  p.radio = commState(m);
  BitWriter w;
  return emit(w, encode(p, w), (uint8_t)info);
}

int N2kAisConverter::pgn129039(const tN2kMsg& m) {
  uint8_t msgId, seconds, sid;
  tN2kAISRepeat repeat;
  uint32_t mmsi;
  double lat, lon, cog, sog, heading;
  bool accuracy, raim, display, dsc, band, msg22, state;
  tN2kAISTransceiverInformation info;
  tN2kAISUnit unit;
  tN2kAISMode mode;
  if (!ParseN2kPGN129039(m, msgId, repeat, mmsi, lat, lon, accuracy, raim, seconds, cog, sog, info, heading, unit,
                         display, dsc, band, msg22, mode, state, sid)) {
    failed_++;
    return 0;
  }
  PositionB p;
  p.h.type = 18;
  p.h.repeat = (uint8_t)repeat;
  p.h.mmsi = mmsi;
  p.sog = sogFromKnots(knOrNa(sog));
  p.accuracy = accuracy;
  p.lon = lonFromDeg(latOrNa(lon));
  p.lat = latFromDeg(latOrNa(lat));
  p.cog = cogFromDeg(degOrNa(cog));
  p.heading = headingFromDeg(degOrNa(heading));
  p.second = seconds;
  p.csUnit = unit == N2kaisunit_ClassB_CS;
  p.display = display;
  p.dsc = dsc;
  p.band = band;
  p.msg22 = msg22;
  p.assigned = mode == N2kaismode_Assigned;
  p.raim = raim;
  p.radio = (state ? (1u << 19) : 0) | commState(m);   // sélecteur (0 = SOTDMA, 1 = ITDMA) + état
  BitWriter w;
  return emit(w, encode(p, w), (uint8_t)info);
}

int N2kAisConverter::pgn129794(const tN2kMsg& m) {
  uint8_t msgId, vesselType, sid;
  tN2kAISRepeat repeat;
  uint32_t mmsi, imo;
  char callsign[8], name[21], dest[21];
  double length, beam, stbd, bow, etaTime, draught;
  uint16_t etaDate;
  tN2kAISVersion version;
  tN2kGNSStype gnss;
  tN2kAISDTE dte;
  tN2kAISTransceiverInformation info;
  if (!ParseN2kPGN129794(m, msgId, repeat, mmsi, imo, callsign, sizeof(callsign), name, sizeof(name), vesselType,
                         length, beam, stbd, bow, etaDate, etaTime, draught, dest, sizeof(dest), version, gnss, dte,
                         info, sid)) {
    failed_++;
    return 0;
  }
  StaticA s;
  s.h.type = 5;
  s.h.repeat = (uint8_t)repeat;
  s.h.mmsi = mmsi;
  s.aisVersion = (uint8_t)version;
  s.imo = (imo == N2kUInt32NA) ? 0 : imo;
  sixbitSanitize(callsign, s.callsign, sizeof(s.callsign));
  sixbitSanitize(name, s.name, sizeof(s.name));
  sixbitSanitize(dest, s.destination, sizeof(s.destination));
  s.shipType = vesselType;
  s.dim = dims(length, beam, stbd, bow);
  // Le champ "GNSS type" du PGN 129794 utilise directement le codage AIS du type d'EPFD
  s.epfd = (uint8_t)gnss & 0x0F;
  if (etaDate != N2kUInt16NA && etaDate != 0) {
    int month, day;
    int year;
    civilFromDays(etaDate, year, month, day);
    s.etaMonth = (uint8_t)month;
    s.etaDay = (uint8_t)day;
  }
  if (!na(etaTime) && etaTime >= 0 && etaTime < 86400) {
    long minutes = (long)(etaTime / 60.0);
    s.etaHour = (uint8_t)(minutes / 60);
    s.etaMinute = (uint8_t)(minutes % 60);
  }
  if (!na(draught) && draught > 0) {
    long d = lround(draught * 10.0);
    s.draught = (uint8_t)(d > 255 ? 255 : d);
  }
  s.dte = dte == N2kaisdte_NotReady;
  BitWriter w;
  return emit(w, encode(s, w), (uint8_t)info);
}

int N2kAisConverter::pgn129809(const tN2kMsg& m) {
  uint8_t msgId, sid;
  tN2kAISRepeat repeat;
  uint32_t mmsi;
  char name[21];
  tN2kAISTransceiverInformation info;
  if (!ParseN2kPGN129809(m, msgId, repeat, mmsi, name, sizeof(name), info, sid)) {
    failed_++;
    return 0;
  }
  StaticB_A s;
  s.h.type = 24;
  s.h.repeat = (uint8_t)repeat;
  s.h.mmsi = mmsi;
  sixbitSanitize(name, s.name, sizeof(s.name));
  BitWriter w;
  return emit(w, encode(s, w), (uint8_t)info);
}

int N2kAisConverter::pgn129810(const tN2kMsg& m) {
  uint8_t msgId, vesselType, sid;
  tN2kAISRepeat repeat;
  uint32_t mmsi, mothership;
  char vendor[8], callsign[8];
  double length, beam, stbd, bow;
  tN2kAISTransceiverInformation info;
  if (!ParseN2kPGN129810(m, msgId, repeat, mmsi, vesselType, vendor, sizeof(vendor), callsign, sizeof(callsign),
                         length, beam, stbd, bow, mothership, info, sid)) {
    failed_++;
    return 0;
  }
  StaticB_B s;
  s.h.type = 24;
  s.h.repeat = (uint8_t)repeat;
  s.h.mmsi = mmsi;
  s.shipType = vesselType;
  sixbitSanitize(vendor, s.vendor, sizeof(s.vendor));
  sixbitSanitize(callsign, s.callsign, sizeof(s.callsign));
  s.dim = dims(length, beam, stbd, bow);
  s.mothership = (mothership == N2kUInt32NA) ? 0 : mothership;
  BitWriter w;
  return emit(w, encode(s, w), (uint8_t)info);
}

int N2kAisConverter::pgn129041(const tN2kMsg& m) {
  tN2kAISAtoNReportData d;
  if (!ParseN2kPGN129041(m, d)) {
    failed_++;
    return 0;
  }
  AtoN a;
  a.h.type = 21;
  a.h.repeat = (uint8_t)d.Repeat;
  a.h.mmsi = d.UserID;
  a.aidType = (uint8_t)d.AtoNType;
  sixbitSanitize(d.AtoNName, a.name, sizeof(a.name));
  a.accuracy = d.Accuracy;
  a.lon = lonFromDeg(latOrNa(d.Longitude));
  a.lat = latFromDeg(latOrNa(d.Latitude));
  // Pour une aide à la navigation, la référence "avant" est le côté nord vrai
  a.dim = dims(d.Length, d.Beam, d.PositionReferenceStarboard, d.PositionReferenceTrueNorth);
  a.epfd = (uint8_t)d.GNSSType & 0x0F;
  a.second = d.Seconds;
  a.offPosition = d.OffPositionIndicator;
  a.regional = d.AtoNStatus;
  a.raim = d.RAIM;
  a.virtualAid = d.VirtualAtoNFlag;
  a.assigned = d.AssignedModeFlag;
  BitWriter w;
  return emit(w, encode(a, w), (uint8_t)d.AISTransceiverInformation);
}

int N2kAisConverter::pgn129802(const tN2kMsg& m) {
  uint8_t msgId;
  tN2kAISRepeat repeat;
  uint32_t mmsi;
  tN2kAISTransceiverInformation info;
  char text[200];
  size_t textSize = sizeof(text);
  if (!ParseN2kPGN129802(m, msgId, repeat, mmsi, info, text, textSize)) {
    failed_++;
    return 0;
  }
  SafetyBroadcast b;
  b.h.type = 14;
  b.h.repeat = (uint8_t)repeat;
  b.h.mmsi = mmsi;
  sixbitSanitize(text, b.text, sizeof(b.text));
  BitWriter w;
  return emit(w, encode(b, w), (uint8_t)info);
}

int N2kAisConverter::pgn129040(const tN2kMsg& m) {
  if (!has(m, 0, 432)) {   // 54 octets
    failed_++;
    return 0;
  }
  ExtendedB e;
  e.h.type = 19;
  e.h.repeat = (uint8_t)bits(m, 6, 2);
  e.h.mmsi = bits(m, 8, 32);
  e.lon = lonFromDeg(latOrNa(sdouble32(m, 40, 1e-7)));
  e.lat = latFromDeg(latOrNa(sdouble32(m, 72, 1e-7)));
  e.accuracy = bits(m, 104, 1);
  e.raim = bits(m, 105, 1);
  e.second = (uint8_t)bits(m, 106, 6);
  e.cog = cogFromDeg(degOrNa(udouble16(m, 112, 1e-4)));
  e.sog = sogFromKnots(knOrNa(udouble16(m, 128, 0.01)));
  e.regional = (uint8_t)bits(m, 152, 4);
  e.shipType = (uint8_t)bits(m, 160, 8);
  e.heading = headingFromDeg(degOrNa(udouble16(m, 168, 1e-4)));
  e.epfd = (uint8_t)bits(m, 188, 4);
  e.dim = dims(udouble16(m, 192, 0.1), udouble16(m, 208, 0.1), udouble16(m, 224, 0.1), udouble16(m, 240, 0.1));
  fixedStr(m, 32, 20, e.name, sizeof(e.name));
  e.dte = bits(m, 416, 1);
  e.assigned = bits(m, 417, 1);
  BitWriter w;
  return emit(w, encode(e, w), (uint8_t)bits(m, 422, 5));
}

int N2kAisConverter::pgn129793(const tN2kMsg& m) {
  if (!has(m, 0, 192)) {   // jusqu'au type GNSS
    failed_++;
    return 0;
  }
  BaseStation b;
  uint8_t id = (uint8_t)bits(m, 0, 6);
  b.h.type = (id == 11) ? 11 : 4;
  b.h.repeat = (uint8_t)bits(m, 6, 2);
  b.h.mmsi = bits(m, 8, 32);
  b.lon = lonFromDeg(latOrNa(sdouble32(m, 40, 1e-7)));
  b.lat = latFromDeg(latOrNa(sdouble32(m, 72, 1e-7)));
  b.accuracy = bits(m, 104, 1);
  b.raim = bits(m, 105, 1);
  uint32_t t = bits(m, 112, 32);   // 0,0001 s depuis minuit
  if (t != 0xFFFFFFFFu && t < 864000000u) {
    uint32_t sec = t / 10000u;
    b.hour = (uint8_t)(sec / 3600);
    b.minute = (uint8_t)((sec / 60) % 60);
    b.second = (uint8_t)(sec % 60);
  }
  b.radio = commState(m);
  uint32_t date = bits(m, 168, 16);   // jours depuis 1970
  if (date < 0xFFFDu) {
    int year, month, day;
    civilFromDays((long)date, year, month, day);
    b.year = (uint16_t)year;
    b.month = (uint8_t)month;
    b.day = (uint8_t)day;
  }
  b.epfd = (uint8_t)bits(m, 188, 4);
  BitWriter w;
  return emit(w, encode(b, w), (uint8_t)bits(m, 163, 5));
}

int N2kAisConverter::pgn129798(const tN2kMsg& m) {
  if (!has(m, 0, 209)) {   // jusqu'au DTE
    failed_++;
    return 0;
  }
  SarAircraft a;
  a.h.type = 9;
  a.h.repeat = (uint8_t)bits(m, 6, 2);
  a.h.mmsi = bits(m, 8, 32);
  a.lon = lonFromDeg(latOrNa(sdouble32(m, 40, 1e-7)));
  a.lat = latFromDeg(latOrNa(sdouble32(m, 72, 1e-7)));
  a.accuracy = bits(m, 104, 1);
  a.raim = bits(m, 105, 1);
  a.second = (uint8_t)bits(m, 106, 6);
  a.cog = cogFromDeg(degOrNa(udouble16(m, 112, 1e-4)));
  double sog = udouble16(m, 128, 0.1);   // m/s, résolution 0,1 pour ce PGN
  if (!na(sog)) {
    long kn = lround(sog * MS2KN);   // le type 9 code la vitesse en nœuds entiers
    a.sog = (uint16_t)(kn > 1022 ? 1022 : kn);
  }
  a.radio = commState(m);
  double alt = sdouble32(m, 168, 0.01);
  if (!na(alt)) {
    long meters = lround(alt);
    a.altitude = (uint16_t)(meters < 0 ? 0 : (meters > 4094 ? 4094 : meters));
  }
  a.regional = (uint8_t)bits(m, 200, 8);
  a.dte = bits(m, 208, 1);
  BitWriter w;
  return emit(w, encode(a, w), (uint8_t)bits(m, 163, 5));
}

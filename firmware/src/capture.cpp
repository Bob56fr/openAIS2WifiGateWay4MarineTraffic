// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "capture.h"

#include <AisEncoder.h>
#include <LittleFS.h>
#include <N2kAis.h>
#include <N2kMsg.h>
#include <ZipStream.h>
#include <sys/time.h>

#include "diag.h"
#include "log.h"
#include "notify.h"
#include "pgn_db.h"
#include "version.h"

static constexpr const char* F_N2K = "/capture-n2k.log";
static constexpr const char* F_0183 = "/capture-0183.log";
static constexpr const char* F_EV = "/capture-events.log";
static constexpr const char* F_SUM = "/capture-summary.txt";
static constexpr const char* F_MAN = "/capture-manifest.json";
static constexpr uint32_t CONTEXT_MS = 60000;
static constexpr uint32_t INCIDENT_TAIL_MS = 30000;
static constexpr uint32_t MATCH_MS = 5000;
static constexpr uint32_t FS_MARGIN = 65536;   // place laissée libre dans la flash

static bool s_fsOk = false;
static bool s_running = false;
static bool s_hasData = false;
static CapConfig s_cfg;
static String s_stopReason;
static uint32_t s_startMs = 0, s_endMs = 0;
static int64_t s_startUtc = 0;
static uint32_t s_startNotif = 0, s_incidentAt = 0;
static uint32_t s_lastFlush = 0;

struct Counters {
  uint32_t framesSeen, framesRec;
  uint32_t n2kMsgs, n2kAis, convOk, convFail, convSentences, ctx;
  uint32_t lines0183, linesRec, ais0183, badLines;
  uint32_t aisBoth, own;
  uint32_t bytes, drops, canDrops0;
  uint32_t typesMask;
  bool t24a, t24b;
  uint16_t mmsiCount;
};
static Counters s_c;

// --- Tampons d'écriture --------------------------------------------------------------------------
struct Buf {
  const char* path;
  File f;
  char d[2048];
  size_t n;
};
static Buf s_bufs[3] = {{F_N2K, File(), {0}, 0}, {F_0183, File(), {0}, 0}, {F_EV, File(), {0}, 0}};
enum { B_N2K = 0, B_0183 = 1, B_EV = 2 };

static void flushBuf(Buf& b) {
  if (!b.n || !b.f) {
    b.n = 0;
    return;
  }
  size_t w = b.f.write((const uint8_t*)b.d, b.n);
  if (w != b.n) s_c.drops++;
  b.n = 0;
}

static void flushAll() {
  for (auto& b : s_bufs) {
    flushBuf(b);
    if (b.f) b.f.flush();
  }
  s_lastFlush = millis();
}

static void append(int which, const char* s, size_t n) {
  if (!s_running) return;
  Buf& b = s_bufs[which];
  if (b.n + n > sizeof(b.d)) flushBuf(b);
  if (n > sizeof(b.d)) return;
  memcpy(b.d + b.n, s, n);
  b.n += n;
  s_c.bytes += n;
}

static int stampTo(char* out, size_t n) {
  uint32_t ms = millis();
  return snprintf(out, n, "(%lu.%03lu) ", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
}

// --- Limitation de débit (contexte, profil position) -----------------------------------------------
struct Rate {
  uint32_t key, ms;
};
static Rate s_rate[128];
static int s_rateN = 0;

static bool rateOk(uint32_t key, uint32_t period) {
  uint32_t now = millis();
  for (int i = 0; i < s_rateN; i++) {
    if (s_rate[i].key != key) continue;
    if (now - s_rate[i].ms < period) return false;
    s_rate[i].ms = now;
    return true;
  }
  if (s_rateN < (int)(sizeof(s_rate) / sizeof(s_rate[0]))) s_rate[s_rateN++] = {key, now};
  return true;
}

// --- Navires distincts et correspondances 0183 / N2K ----------------------------------------------
static uint32_t* s_mmsi = nullptr;   // ensemble de MMSI (adressage ouvert)
static constexpr int MMSI_SLOTS = 512;

static void addMmsi(uint32_t m) {
  if (!s_mmsi || !m) return;
  uint32_t h = (m * 2654435761u) % MMSI_SLOTS;
  for (int k = 0; k < MMSI_SLOTS; k++) {
    uint32_t& slot = s_mmsi[(h + k) % MMSI_SLOTS];
    if (slot == m) return;
    if (slot == 0) {
      slot = m;
      s_c.mmsiCount++;
      return;
    }
  }
}

static void addType(uint8_t type, uint8_t part) {
  if (type >= 1 && type <= 27) s_c.typesMask |= 1u << type;
  if (type == 24 && part == 0) s_c.t24a = true;
  if (type == 24 && part == 1) s_c.t24b = true;
}

struct Seen {
  uint32_t key, ms;
  bool matched;
};
static Seen s_recentN2k[64], s_recent0183[64];
static int s_rN2k = 0, s_r0183 = 0;

// Même message (type + partie + MMSI) reçu par les deux bus à moins de MATCH_MS d'écart
static void matchAis(Seen* mine, int& myNext, Seen* other, uint32_t key) {
  uint32_t now = millis();
  bool found = false;
  for (int i = 0; i < 64; i++) {
    Seen& s = other[i];
    if (!s.matched && s.key == key && s.ms && now - s.ms < MATCH_MS) {
      s.matched = true;
      found = true;
      s_c.aisBoth++;
      break;
    }
  }
  mine[myNext] = {key, now, found};
  myNext = (myNext + 1) % 64;
}

static uint32_t aisKey(uint8_t type, uint8_t part, uint32_t mmsi) {
  return (mmsi * 31u) ^ ((uint32_t)type << 24) ^ ((uint32_t)part << 30);
}

// --- Classement -----------------------------------------------------------------------------------
static bool isProprietary(uint32_t pgn) {
  return pgn == 61184 || (pgn >= 65280 && pgn <= 65535) || pgn == 126720 || (pgn >= 130816 && pgn <= 131071);
}

static bool isPositionPgn(uint32_t p) {
  return p == 129025 || p == 129026 || p == 129029 || p == 127250 || p == 126992 || p == 127258;
}

static bool isPositionSentence(const char* l) {
  if (strlen(l) < 7 || l[0] != '$') return false;
  static const char* ids[] = {"RMC", "GGA", "GLL", "GNS", "VTG", "HDT", "HDG", "THS", "ZDA"};
  for (const char* id : ids)
    if (!strncmp(l + 3, id, 3)) return true;
  return false;
}

static bool inCustom(uint32_t pgn) {
  for (int i = 0; i < s_cfg.nPgns; i++)
    if (s_cfg.pgns[i] == pgn) return true;
  return false;
}

// --- Démarrage / arrêt -------------------------------------------------------------------------------
void capture_init() {
  s_fsOk = LittleFS.begin(true, "/littlefs", 10, "spiffs");
  if (!s_fsOk) {
    LOG("Capture : système de fichiers indisponible");
    return;
  }
  s_hasData = LittleFS.exists(F_MAN);
  LOG("Capture : flash %lu Ko libres", (unsigned long)((LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024));
}

const char* capture_profileText(CapProfile p) {
  switch (p) {
    case CapProfile::Ais: return "AIS";
    case CapProfile::Position: return "Position de notre bateau";
    case CapProfile::Unknown: return "PGN inconnus et proprietaires";
    case CapProfile::All: return "Tout le trafic";
    default: return "Personnalise";
  }
}

void capture_erase() {
  if (s_running || !s_fsOk) return;
  for (const char* p : {F_N2K, F_0183, F_EV, F_SUM, F_MAN}) LittleFS.remove(p);
  s_hasData = false;
}

bool capture_start(const CapConfig& cfg, String& error) {
  if (!s_fsOk) {
    error = "systeme de fichiers indisponible";
    return false;
  }
  if (s_running) capture_stop("nouvelle capture");
  capture_erase();
  s_cfg = cfg;
  size_t room = LittleFS.totalBytes() - LittleFS.usedBytes();
  room = room > FS_MARGIN ? room - FS_MARGIN : 0;
  if (s_cfg.maxBytes == 0 || s_cfg.maxBytes > room) s_cfg.maxBytes = room;
  if (s_cfg.maxBytes < 16384) {
    error = "flash pleine";
    return false;
  }
  for (auto& b : s_bufs) {
    b.f = LittleFS.open(b.path, "w");
    b.n = 0;
    if (!b.f) {
      error = "creation du fichier impossible";
      for (auto& c : s_bufs) c.f.close();
      return false;
    }
  }
  if (!s_mmsi) s_mmsi = (uint32_t*)calloc(MMSI_SLOTS, sizeof(uint32_t));
  else memset(s_mmsi, 0, MMSI_SLOTS * sizeof(uint32_t));
  memset(&s_c, 0, sizeof(s_c));
  memset(s_recentN2k, 0, sizeof(s_recentN2k));
  memset(s_recent0183, 0, sizeof(s_recent0183));
  s_rateN = 0;
  s_c.canDrops0 = diag_canDrops();
  s_startMs = millis();
  s_endMs = 0;
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  s_startUtc = tv.tv_sec > 1700000000 ? tv.tv_sec : 0;
  s_startNotif = notify_lastId();
  s_incidentAt = 0;
  s_stopReason = "";
  s_running = true;
  s_hasData = true;
  LOG("Capture demarree : profil %s, %lu octets max", capture_profileText(s_cfg.profile),
      (unsigned long)s_cfg.maxBytes);
  return true;
}

static void writeSummary(Print& out);
static void writeManifest(Print& out);

void capture_stop(const char* reason) {
  if (!s_running) return;
  flushAll();
  s_running = false;
  s_endMs = millis();
  s_stopReason = reason;
  for (auto& b : s_bufs) b.f.close();
  File f = LittleFS.open(F_SUM, "w");
  if (f) {
    writeSummary(f);
    f.close();
  }
  f = LittleFS.open(F_MAN, "w");
  if (f) {
    writeManifest(f);
    f.close();
  }
  LOG("Capture arretee (%s) : %lu octets", reason, (unsigned long)s_c.bytes);
}

bool capture_running() { return s_running; }
bool capture_hasData() { return s_hasData; }
const CapConfig& capture_config() { return s_cfg; }

void capture_loop() {
  if (!s_running) return;
  uint32_t now = millis();
  if (now - s_lastFlush > 2000) flushAll();
  uint32_t ais = s_c.n2kAis + s_c.ais0183;
  if (s_c.bytes >= s_cfg.maxBytes) capture_stop("taille maximale atteinte");
  else if (s_cfg.maxAis && ais >= s_cfg.maxAis) capture_stop("nombre de messages AIS atteint");
  else if (s_cfg.maxMmsi && s_c.mmsiCount >= s_cfg.maxMmsi) capture_stop("nombre de navires atteint");
  else if (s_cfg.maxMinutes && now - s_startMs >= s_cfg.maxMinutes * 60000UL) capture_stop("duree maximale atteinte");
  else if (s_cfg.untilIncident) {
    if (!s_incidentAt && notify_lastId() != s_startNotif) s_incidentAt = now ? now : 1;
    if (s_incidentAt && now - s_incidentAt >= INCIDENT_TAIL_MS) capture_stop("incident (notification) + 30 s");
  }
}

// --- Enregistrement ----------------------------------------------------------------------------------
void capture_frame(uint32_t id, uint8_t len, const uint8_t* data) {
  if (!s_running) return;
  s_c.framesSeen++;
  uint32_t pgn = diag_pgnFromId(id);
  bool keep = false;
  switch (s_cfg.profile) {
    case CapProfile::Ais: keep = N2kAisConverter::isAisPgn(pgn); break;
    case CapProfile::Unknown: keep = isProprietary(pgn) || !pgn_name(pgn); break;
    case CapProfile::All: keep = true; break;
    case CapProfile::Custom: keep = inCustom(pgn); break;
    default: break;
  }
  if (!keep) return;
  char line[64];
  int o = stampTo(line, sizeof(line));
  o += snprintf(line + o, sizeof(line) - o, "can0 %08lX#", (unsigned long)id);
  for (int b = 0; b < len && b < 8; b++) o += snprintf(line + o, sizeof(line) - o, "%02X", data[b]);
  line[o++] = '\n';
  append(B_N2K, line, o);
  s_c.framesRec++;
}

static void eventMessage(const tN2kMsg& m) {
  char line[600];
  int o = stampTo(line, sizeof(line));
  o += snprintf(line + o, sizeof(line) - o, "n2k %lu %u %u ", (unsigned long)m.PGN, m.Source, m.DataLen);
  for (int i = 0; i < m.DataLen && o < (int)sizeof(line) - 4; i++) o += snprintf(line + o, sizeof(line) - o, "%02X", m.Data[i]);
  line[o++] = '\n';
  append(B_EV, line, o);
}

void capture_n2kMessage(const tN2kMsg& m, bool ais) {
  if (!s_running) return;
  s_c.n2kMsgs++;
  if (ais) {
    s_c.n2kAis++;
    if (m.DataLen >= 5) {   // octet 0 : type (6 bits) ; octets 1..4 : MMSI
      uint8_t type = m.Data[0] & 0x3F;
      uint32_t mmsi = m.Data[1] | (m.Data[2] << 8) | (m.Data[3] << 16) | ((uint32_t)m.Data[4] << 24);
      uint8_t part = m.PGN == 129809 ? 0 : (m.PGN == 129810 ? 1 : 255);
      addType(type, part);
      addMmsi(mmsi);
      matchAis(s_recentN2k, s_rN2k, s_recent0183, aisKey(type, part, mmsi));
    }
  }
  bool rec = false;
  switch (s_cfg.profile) {
    case CapProfile::Ais: rec = ais; break;
    case CapProfile::Position: rec = isPositionPgn(m.PGN) && rateOk(m.PGN ^ (m.Source << 20), 1000); break;
    default: break;
  }
  if (!rec && s_cfg.context && s_cfg.profile != CapProfile::All && rateOk(m.PGN, CONTEXT_MS)) {
    rec = true;
    s_c.ctx++;
  }
  if (rec) eventMessage(m);
}

void capture_aisConverted(const char* s) {
  if (!s_running) return;
  s_c.convSentences++;
  if (s_cfg.profile != CapProfile::Ais) return;
  char line[120];
  int o = stampTo(line, sizeof(line));
  o += snprintf(line + o, sizeof(line) - o, "conv %s\n", s);
  append(B_EV, line, o);
}

void capture_aisResult(bool ok) {
  if (!s_running) return;
  if (ok) s_c.convOk++;
  else {
    s_c.convFail++;
    if (s_cfg.profile == CapProfile::Ais) {
      char line[48];
      int o = stampTo(line, sizeof(line));
      o += snprintf(line + o, sizeof(line) - o, "conv-echec\n");
      append(B_EV, line, o);
    }
  }
}

void capture_0183(int input, const char* l, bool valid) {
  if (!s_running) return;
  if ((input == 1 && !s_cfg.in1) || (input == 2 && !s_cfg.in2)) return;
  s_c.lines0183++;
  bool keep = false;
  if (!valid) {
    s_c.badLines++;
    keep = s_cfg.badLines;
  } else {
    bool ais = l[0] == '!' && strlen(l) > 6 && l[3] == 'V' && l[4] == 'D';
    if (ais) {
      uint8_t type, part;
      uint32_t mmsi;
      if (ais::peekHeader(l, type, mmsi, part)) {   // premier fragment = un message
        s_c.ais0183++;
        addType(type, part);
        addMmsi(mmsi);
        matchAis(s_recent0183, s_r0183, s_recentN2k, aisKey(type, part, mmsi));
      }
    }
    uint32_t key = ((uint32_t)input << 24) | ((uint32_t)l[3] << 16) | ((uint32_t)l[4] << 8) | (uint8_t)l[5];
    switch (s_cfg.profile) {
      case CapProfile::Ais: keep = ais; break;
      case CapProfile::Position: keep = isPositionSentence(l) && rateOk(key, 1000); break;
      case CapProfile::All:
      case CapProfile::Custom: keep = true; break;
      default: break;
    }
    if (!keep && s_cfg.context && rateOk(key, CONTEXT_MS)) {
      keep = true;
      s_c.ctx++;
    }
  }
  if (!keep) return;
  char line[400];
  int o = stampTo(line, sizeof(line));
  o += snprintf(line + o, sizeof(line) - o, "in%d %s", input, valid ? "" : "ERREUR ");
  for (const char* p = l; *p && o < (int)sizeof(line) - 6; p++) {
    uint8_t c = (uint8_t)*p;
    if (c >= 0x20 && c < 0x7F) line[o++] = (char)c;
    else o += snprintf(line + o, sizeof(line) - o, "\\x%02X", c);
  }
  line[o++] = '\n';
  append(B_0183, line, o);
  s_c.linesRec++;
}

void capture_ownship(const char* s) {
  if (!s_running) return;
  if (s_cfg.profile != CapProfile::Ais && s_cfg.profile != CapProfile::Position) return;
  s_c.own++;
  char line[120];
  int o = stampTo(line, sizeof(line));
  o += snprintf(line + o, sizeof(line) - o, "own %s\n", s);
  append(B_EV, line, o);
}

// --- Résumés ----------------------------------------------------------------------------------------
static String typesText(bool seen) {
  String t;
  static const uint8_t all[] = {1, 2, 3, 4, 5, 9, 11, 14, 18, 19, 21};
  for (uint8_t ty : all) {
    bool s = s_c.typesMask & (1u << ty);
    if (s != seen) continue;
    if (t.length()) t += ", ";
    t += String(ty);
  }
  if (s_c.t24a == seen) t += t.length() ? ", 24A" : "24A";
  if (s_c.t24b == seen) t += t.length() ? ", 24B" : "24B";
  return t.length() ? t : String("-");
}

static uint32_t elapsedS() { return ((s_running ? millis() : s_endMs) - s_startMs) / 1000; }

static void writeSummary(Print& o) {
  o.printf("Capture du trafic - passerelle AIS %s\n", FW_VERSION);
  o.printf("Profil : %s\n", capture_profileText(s_cfg.profile));
  o.printf("Entrees 0183 : %s%s ; lignes en erreur : %s ; contexte 1/60 s : %s\n", s_cfg.in1 ? "IN1 " : "",
           s_cfg.in2 ? "IN2" : "", s_cfg.badLines ? "oui" : "non", s_cfg.context ? "oui" : "non");
  if (s_cfg.profile == CapProfile::Custom) {
    o.print("PGN : ");
    for (int i = 0; i < s_cfg.nPgns; i++) o.printf("%lu ", (unsigned long)s_cfg.pgns[i]);
    o.print("\n");
  }
  o.printf("Seuils : %lu octets, %lu messages AIS, %u navires, %u min, incident : %s\n",
           (unsigned long)s_cfg.maxBytes, (unsigned long)s_cfg.maxAis, s_cfg.maxMmsi, s_cfg.maxMinutes,
           s_cfg.untilIncident ? "oui" : "non");
  o.printf("Debut : %lu s apres le demarrage%s\n", (unsigned long)(s_startMs / 1000),
           s_startUtc ? "" : " (heure UTC inconnue)");
  if (s_startUtc) o.printf("Debut UTC (epoch) : %lld\n", (long long)s_startUtc);
  o.printf("Duree : %lu s ; arret : %s\n", (unsigned long)elapsedS(),
           s_running ? "capture en cours" : s_stopReason.c_str());
  o.printf("Taille : %lu octets\n\n", (unsigned long)s_c.bytes);
  o.printf("                              vus   enregistres\n");
  o.printf("Trames CAN              %10lu   %10lu\n", (unsigned long)s_c.framesSeen, (unsigned long)s_c.framesRec);
  o.printf("Messages N2K            %10lu\n", (unsigned long)s_c.n2kMsgs);
  o.printf("  dont AIS              %10lu\n", (unsigned long)s_c.n2kAis);
  o.printf("  conversions OK        %10lu   (%lu phrases)\n", (unsigned long)s_c.convOk,
           (unsigned long)s_c.convSentences);
  o.printf("  echecs de conversion  %10lu\n", (unsigned long)s_c.convFail);
  o.printf("Lignes 0183             %10lu   %10lu\n", (unsigned long)s_c.lines0183, (unsigned long)s_c.linesRec);
  o.printf("  dont AIS (messages)   %10lu\n", (unsigned long)s_c.ais0183);
  o.printf("  dont en erreur        %10lu\n", (unsigned long)s_c.badLines);
  o.printf("AIS recus par les 2 bus %10lu   (comparaison 0183 / N2K possible)\n", (unsigned long)s_c.aisBoth);
  o.printf("Messages de contexte    %10lu\n", (unsigned long)s_c.ctx);
  o.printf("Trames de notre bateau  %10lu\n", (unsigned long)s_c.own);
  o.printf("Navires distincts (MMSI)%10u\n", s_c.mmsiCount);
  o.printf("Types AIS vus           %s\n", typesText(true).c_str());
  o.printf("Types AIS jamais vus    %s\n", typesText(false).c_str());
  o.printf("Pertes                  %10lu   (ecriture flash %lu, file CAN %lu)\n",
           (unsigned long)(s_c.drops + diag_canDrops() - s_c.canDrops0), (unsigned long)s_c.drops,
           (unsigned long)(diag_canDrops() - s_c.canDrops0));
}

static void writeManifest(Print& o) {
  o.printf("{\"firmware\":\"%s\",\"profile\":\"%s\",\"in1\":%s,\"in2\":%s,\"bad_lines\":%s,\"context\":%s,\n",
           FW_VERSION, capture_profileText(s_cfg.profile), s_cfg.in1 ? "true" : "false",
           s_cfg.in2 ? "true" : "false", s_cfg.badLines ? "true" : "false", s_cfg.context ? "true" : "false");
  o.print("\"pgns\":[");
  for (int i = 0; i < s_cfg.nPgns; i++) o.printf("%s%lu", i ? "," : "", (unsigned long)s_cfg.pgns[i]);
  o.printf("],\"max_bytes\":%lu,\"max_ais\":%lu,\"max_mmsi\":%u,\"max_minutes\":%u,\"until_incident\":%s,\n",
           (unsigned long)s_cfg.maxBytes, (unsigned long)s_cfg.maxAis, s_cfg.maxMmsi, s_cfg.maxMinutes,
           s_cfg.untilIncident ? "true" : "false");
  o.printf("\"start_uptime_ms\":%lu,\"start_utc\":%lld,\"duration_s\":%lu,\"running\":%s,\"stop_reason\":\"%s\",\n",
           (unsigned long)s_startMs, (long long)s_startUtc, (unsigned long)elapsedS(), s_running ? "true" : "false",
           s_stopReason.c_str());
  o.printf("\"bytes\":%lu,\"frames_seen\":%lu,\"frames_recorded\":%lu,\"n2k_messages\":%lu,\"n2k_ais\":%lu,\n",
           (unsigned long)s_c.bytes, (unsigned long)s_c.framesSeen, (unsigned long)s_c.framesRec,
           (unsigned long)s_c.n2kMsgs, (unsigned long)s_c.n2kAis);
  o.printf("\"conv_ok\":%lu,\"conv_failed\":%lu,\"conv_sentences\":%lu,\"lines_0183\":%lu,\"lines_recorded\":%lu,\n",
           (unsigned long)s_c.convOk, (unsigned long)s_c.convFail, (unsigned long)s_c.convSentences,
           (unsigned long)s_c.lines0183, (unsigned long)s_c.linesRec);
  o.printf("\"ais_0183\":%lu,\"bad_lines\":%lu,\"ais_both_buses\":%lu,\"context\":%lu,\"own\":%lu,\"mmsi\":%u,\n",
           (unsigned long)s_c.ais0183, (unsigned long)s_c.badLines, (unsigned long)s_c.aisBoth,
           (unsigned long)s_c.ctx, (unsigned long)s_c.own, s_c.mmsiCount);
  o.printf("\"ais_types_seen\":\"%s\",\"ais_types_missing\":\"%s\",\"drops_flash\":%lu,\"drops_can\":%lu}\n",
           typesText(true).c_str(), typesText(false).c_str(), (unsigned long)s_c.drops,
           (unsigned long)(diag_canDrops() - s_c.canDrops0));
}

String capture_statusJson() {
  String j;
  if (!s_running && !s_c.bytes) {
    j = String("{\"running\":false,\"has_data\":") + (s_hasData ? "true" : "false") + "}";
    return j;
  }
  struct StrPrint : Print {
    String* s;
    size_t write(uint8_t c) override {
      *s += (char)c;
      return 1;
    }
    size_t write(const uint8_t* b, size_t n) override {
      s->concat((const char*)b, n);
      return n;
    }
  } p;
  p.s = &j;
  writeManifest(p);
  return j;
}

String capture_summaryText() {
  String j;
  struct StrPrint : Print {
    String* s;
    size_t write(uint8_t c) override {
      *s += (char)c;
      return 1;
    }
    size_t write(const uint8_t* b, size_t n) override {
      s->concat((const char*)b, n);
      return n;
    }
  } p;
  p.s = &j;
  if (s_running || s_c.bytes) {
    writeSummary(p);
  } else if (s_fsOk && LittleFS.exists(F_SUM)) {
    File f = LittleFS.open(F_SUM, "r");
    j = f.readString();
    f.close();
  }
  return j;
}

// --- Archive -----------------------------------------------------------------------------------------
struct ZipPrint : Print {
  ZipStream* z;
  size_t write(uint8_t c) override { return z->write(&c, 1) ? 1 : 0; }
  size_t write(const uint8_t* b, size_t n) override { return z->write(b, n) ? n : 0; }
};

// Recopie un fichier ligne par ligne ; filtre éventuellement les lignes de position de notre bateau
static void copyFile(ZipStream& z, const char* path, const char* name, bool hideOwn, void (*service)()) {
  File f = LittleFS.open(path, "r");
  if (!f) return;
  z.begin(name);
  char line[640];
  size_t n = 0;
  uint32_t count = 0;
  while (f.available()) {
    int c = f.read();
    if (c < 0) break;
    if (n < sizeof(line) - 1) line[n++] = (char)c;
    if (c != '\n') continue;
    line[n] = 0;
    bool skip = false;
    if (hideOwn) {
      const char* p = strchr(line, ')');   // après l'horodatage
      p = p ? p + 2 : line;
      if (!strncmp(p, "in1 ", 4) || !strncmp(p, "in2 ", 4)) skip = diag_isOwnPositionSentence(p + 4);
      else if (!strncmp(p, "can0 ", 5)) skip = diag_isOwnPositionPgn(diag_pgnFromId(strtoul(p + 5, nullptr, 16)));
      else if (!strncmp(p, "n2k ", 4)) skip = diag_isOwnPositionPgn(strtoul(p + 4, nullptr, 10));
      else if (!strncmp(p, "conv ", 5)) skip = diag_isOwnPositionSentence(p + 5);
      else if (!strncmp(p, "own ", 4)) skip = true;
    }
    if (!skip) z.write(line, n);
    n = 0;
    if ((++count & 127) == 0 && service) service();
  }
  f.close();
  z.end();
}

void capture_writeZip(ZipStream& z, bool hideOwn, void (*service)()) {
  if (!s_fsOk || !s_hasData) return;
  if (s_running) flushAll();
  copyFile(z, F_N2K, "capture-n2k.log", hideOwn, service);
  copyFile(z, F_0183, "capture-0183.log", hideOwn, service);
  copyFile(z, F_EV, "capture-events.log", hideOwn, service);
  ZipPrint zp;
  zp.z = &z;
  if (s_running || s_c.bytes) {   // capture de ce démarrage : résumé à jour
    z.begin("capture-summary.txt");
    writeSummary(zp);
    z.begin("capture-manifest.json");
    writeManifest(zp);
    z.end();
  } else {   // capture d'un démarrage précédent
    copyFile(z, F_SUM, "capture-summary.txt", false, service);
    copyFile(z, F_MAN, "capture-manifest.json", false, service);
  }
}

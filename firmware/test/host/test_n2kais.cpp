// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
// Banc de test sur PC de la conversion NMEA 2000 AIS -> !AIVDM.
// Chaque cas fabrique un message N2K avec les fonctions SetN2kPGN… de la bibliothèque NMEA2000,
// le convertit, et affiche :   CASE <nom>   puis les phrases produites.
// run_tests.py décode ces phrases avec pyais (décodeur indépendant) et vérifie les champs.

#include <N2kMessages.h>
#include <stdio.h>
#include <string.h>

#include <math.h>

#include <chrono>
#include <string>
#include <vector>

#include "AisEncoder.h"
#include "N2kAis.h"
#include "AisOwnShip.h"

// La bibliothèque NMEA2000 attend millis() hors Arduino
extern "C" uint32_t millis() {
  using namespace std::chrono;
  static auto t0 = steady_clock::now();
  return (uint32_t)duration_cast<milliseconds>(steady_clock::now() - t0).count();
}

static void printSentence(const char* s, void*) { printf("%s\n", s); }

static const double DEG = 3.14159265358979323846 / 180.0;
static const double KN = 1852.0 / 3600.0;   // nœud -> m/s

static N2kAisConverter conv(printSentence, nullptr);

// --- Génération des trames de notre bateau ------------------------------------------------
static std::vector<std::string> g_out;
static void collect(const char* s, void*) { g_out.push_back(s); }

// Une phrase par cas, dans l'ordre ; les phrases en trop vont dans le dernier cas (et le font échouer)
static void cases(std::initializer_list<const char*> names) {
  size_t i = 0;
  for (const char* n : names) {
    printf("CASE %s\n", n);
    if (i < g_out.size()) printf("%s\n", g_out[i++].c_str());
    else printf("NOOUTPUT\n");
  }
  for (; i < g_out.size(); i++) printf("%s\n", g_out[i].c_str());
  g_out.clear();
}

static std::string nmea(const char* body) {
  unsigned cs = 0;
  for (const char* p = body + 1; *p; p++) cs ^= (uint8_t)*p;
  char b[100];
  snprintf(b, sizeof(b), "%s*%02X", body, cs);
  return b;
}

static ais::OwnShipConfig ownCfg() {
  ais::OwnShipConfig c;
  c.mmsi = 227123450;
  strcpy(c.name, "Mon Bateau");
  strcpy(c.callsign, "FAB1234");
  c.shipType = 36;
  c.length = 12;
  c.beam = 4;
  c.antennaFromBow = 3;
  return c;
}

static void ownShipCases() {
  using ais::OwnShipReporter;
  // 0183 : RMC + HDT -> 18 + 24A + 24B
  OwnShipReporter r;
  r.configure(ownCfg());
  r.feed0183(nmea("$GPRMC,123519.00,A,4717.1234,N,00230.5670,W,6.5,045.0,231126,,,A").c_str(), 1000);
  r.feed0183(nmea("$HEHDT,047.0,T").c_str(), 1000);
  r.poll(1000, collect, nullptr);
  cases({"own_18", "own_24a", "own_24b"});
  // 19 s plus tard : rien (cadence 30 s en route)
  r.feed0183(nmea("$GPRMC,123538.00,A,4717.2000,N,00230.4000,W,6.5,045.0,231126,,,A").c_str(), 20000);
  r.poll(20000, collect, nullptr);
  cases({"own_wait"});
  // 30 s après la première : nouvelle position seule, voie B
  r.feed0183(nmea("$GPRMC,123550.00,A,4717.3000,N,00230.3000,W,6.5,045.0,231126,,,A").c_str(), 31500);
  r.poll(31500, collect, nullptr);
  cases({"own_next"});
  // À l'arrêt (0,5 nœud) : cadence 3 min, rien après 30 s
  r.feed0183(nmea("$GPRMC,123621.00,A,4717.3000,N,00230.3000,W,0.5,045.0,231126,,,A").c_str(), 62000);
  r.poll(62000, collect, nullptr);
  cases({"own_stopped"});

  // N2K : 129029 (DGNSS) + 129026 + 127250 magnétique avec déclinaison
  OwnShipReporter n;
  n.configure(ownCfg());
  tN2kMsg m;
  SetN2kPGN129029(m, 1, 20415, 10 * 3600 + 42.0, 43.1, 5.9, 10.0, N2kGNSSt_GPS, N2kGNSSm_DGNSS, 9, 0.9);
  n.feedN2k(m, 5000);
  SetN2kPGN129026(m, 1, N2khr_true, 90 * DEG, 7 * KN);
  n.feedN2k(m, 5000);
  SetN2kPGN127250(m, 1, 88 * DEG, N2kDoubleNA, 2 * DEG, N2khr_magnetic);
  n.feedN2k(m, 5000);
  n.poll(5000, collect, nullptr);
  cases({"own_n2k", "own_n2k_24a", "own_n2k_24b"});

  // Position trop vieille (11 s) : rien
  OwnShipReporter st;
  st.configure(ownCfg());
  st.feed0183(nmea("$GPRMC,123519.00,A,4717.1234,N,00230.5670,W,6.5,045.0,231126,,,A").c_str(), 1000);
  st.poll(12000, collect, nullptr);
  cases({"own_stale"});

  // GPS sans fix (état V) : rien
  OwnShipReporter nf;
  nf.configure(ownCfg());
  nf.feed0183(nmea("$GPRMC,123519.00,V,,,,,,,231126,,,N").c_str(), 1000);
  nf.poll(1000, collect, nullptr);
  cases({"own_nofix"});

  // Lecture de l'en-tête AIS (type, MMSI, partie du type 24) sur nos propres phrases
  {
    OwnShipReporter p;
    p.configure(ownCfg());
    p.feed0183(nmea("$GPRMC,123519.00,A,4717.1234,N,00230.5670,W,6.5,045.0,231126,,,A").c_str(), 1000);
    p.poll(1000, collect, nullptr);
    const char* names[] = {"peek_18", "peek_24a", "peek_24b"};
    for (size_t i = 0; i < g_out.size() && i < 3; i++) {
      uint8_t t = 0, part = 0;
      uint32_t mmsi = 0;
      bool ok = ais::peekHeader(g_out[i].c_str(), t, mmsi, part);
      printf("VALUE %s %d/%u/%u\n", names[i], ok ? t : 0, (unsigned)mmsi, (unsigned)part);
    }
    g_out.clear();
    uint8_t t = 0, part = 0;
    uint32_t mmsi = 0;
    printf("VALUE peek_frag2 %d\n", ais::peekHeader("!AIVDM,2,2,0,A,00000000000,2*24", t, mmsi, part) ? 1 : 0);
    // Heure UTC : RMC (date + heure) puis 129029 (jours depuis 1970 + secondes)
    int64_t e = 0;
    printf("VALUE utc_rmc %lld\n", p.utcEpoch(1000, e) ? (long long)e : -1LL);
    printf("VALUE utc_rmc_plus5 %lld\n", p.utcEpoch(6000, e) ? (long long)e : -1LL);
    OwnShipReporter q;
    tN2kMsg m2;
    SetN2kPGN129029(m2, 1, 20415, 10 * 3600 + 42.0, 43.1, 5.9, 10.0, N2kGNSSt_GPS, N2kGNSSm_GNSSfix, 9, 0.9);
    q.feedN2k(m2, 500);
    printf("VALUE utc_n2k %lld\n", q.utcEpoch(500, e) ? (long long)e : -1LL);
  }

  // MMSI invalide (MID 123) : rien
  OwnShipReporter bm;
  ais::OwnShipConfig c = ownCfg();
  c.mmsi = 123456789;
  bm.configure(c);
  bm.feed0183(nmea("$GPRMC,123519.00,A,4717.1234,N,00230.5670,W,6.5,045.0,231126,,,A").c_str(), 1000);
  bm.poll(1000, collect, nullptr);
  cases({"own_badmmsi"});
}

// Construction "à la main" d'un message N2K : bits rangés octet de poids faible d'abord (comme sur le bus)
static void begin(tN2kMsg& m, unsigned long pgn, int len) {
  m.Clear();
  m.SetPGN(pgn);
  m.Priority = 4;
  m.DataLen = len;
  memset(m.Data, 0, len);
}

static void setBits(tN2kMsg& m, int off, int len, uint32_t v) {
  for (int i = 0; i < len; i++) {
    int b = off + i;
    if ((v >> i) & 1u) m.Data[b >> 3] |= (uint8_t)(1u << (b & 7));
    else m.Data[b >> 3] &= (uint8_t) ~(1u << (b & 7));
  }
}

static void setText(tN2kMsg& m, int byteOff, int len, const char* s) {
  size_t n = strlen(s);
  for (int i = 0; i < len; i++) m.Data[byteOff + i] = (uint8_t)(i < (int)n ? s[i] : '@');
}

static void run(const char* name, tN2kMsg& m) {
  printf("CASE %s\n", name);
  int n = conv.handle(m);
  if (n == 0) printf("NOOUTPUT\n");
}

int main() {
  tN2kMsg m;

  // 1. Classe A complète
  SetN2kPGN129038(m, 1, N2kaisr_Initial, 227006760, 43.29567, 5.36978, true, false, 34, 123.4 * DEG, 12.3 * KN,
                  N2kaischannel_A_VDL_reception, 125 * DEG, 10.0 * DEG / 60.0, N2kaisns_Under_Way_Motoring);
  run("pos_a", m);

  // 2. Classe A, tout "non disponible", émis par notre propre transpondeur sur la voie B -> !AIVDO
  SetN2kPGN129038(m, 1, N2kaisr_Initial, 227000001, N2kDoubleNA, N2kDoubleNA, false, false, 60, N2kDoubleNA,
                  N2kDoubleNA, N2kaischannel_B_VDL_transmission, N2kDoubleNA, N2kDoubleNA, N2kaisns_Under_Way_Sailing);
  run("pos_a_na_own", m);

  // 3. Classe A, hémisphères sud / ouest, giration à gauche, type 3, répétition 1
  SetN2kPGN129038(m, 3, N2kaisr_First, 503123456, -33.8568, -70.6693, false, true, 5, 359.9 * DEG, 0.1 * KN,
                  N2kaischannel_B_VDL_reception, 0 * DEG, -50.0 * DEG / 60.0, N2kaisns_At_Anchor);
  run("pos_a_neg", m);

  // 4. Classe B
  SetN2kPGN129039(m, 18, N2kaisr_Initial, 316001234, -33.8568, 151.2153, true, false, 10, 270.0 * DEG, 5.5 * KN,
                  N2kaischannel_B_VDL_reception, N2kDoubleNA, N2kaisunit_ClassB_CS, false, true, true, true,
                  N2kaismode_Autonomous, true);
  run("pos_b", m);

  // 5. Statique classe A (type 5, 2 phrases)
  SetN2kPGN129794(m, 5, N2kaisr_Initial, 227006760, 9074729, "FQXX", "belle ile", 70, 120.0, 20.0, 5.0, 100.0,
                  20811 /* 24/12/2026 */, 14 * 3600 + 30 * 60, 7.4, "LE HAVRE", N2kaisv_ITU_R_M_1371_1,
                  (tN2kGNSStype)1, N2kaisdte_Ready, N2kaischannel_A_VDL_reception);
  run("static_a", m);

  // 6. Classe B partie A
  SetN2kPGN129809(m, 24, N2kaisr_Initial, 316001234, "SEA BREEZE", N2kaischannel_A_VDL_reception);
  run("static_b_a", m);

  // 7. Classe B partie B
  SetN2kPGN129810(m, 24, N2kaisr_Initial, 316001234, 37, "SRT", "VK1234", 12.0, 4.0, 2.0, 8.0, N2kUInt32NA,
                  N2kaischannel_B_VDL_reception);
  run("static_b_b", m);

  // 8. Classe B partie B, navire auxiliaire (MMSI 98…) : MMSI du navire mère au lieu des dimensions
  SetN2kPGN129810(m, 24, N2kaisr_Initial, 981234567, 37, "SRT", "AUX1", N2kDoubleNA, N2kDoubleNA, N2kDoubleNA,
                  N2kDoubleNA, 316001234, N2kaischannel_A_VDL_reception);
  run("static_b_b_aux", m);

  // 9. Aide à la navigation, nom long (extension), virtuelle
  {
    tN2kAISAtoNReportData d;
    d.MessageID = 21;
    d.Repeat = N2kaisr_Initial;
    d.UserID = 992271234;
    d.Latitude = 48.4167;
    d.Longitude = -5.1;
    d.Accuracy = true;
    d.RAIM = false;
    d.Seconds = 12;
    d.Length = 10;
    d.Beam = 10;
    d.PositionReferenceStarboard = 5;
    d.PositionReferenceTrueNorth = 5;
    d.AtoNType = (tN2kAISAtoNType)6;
    d.OffPositionIndicator = false;
    d.VirtualAtoNFlag = true;
    d.AssignedModeFlag = false;
    d.GNSSType = (tN2kGNSStype)7;
    d.AtoNStatus = 0;
    d.AISTransceiverInformation = N2kaischannel_A_VDL_reception;
    strcpy(d.AtoNName, "PHARE DE LA JUMENT ROUGE NOIR");
    SetN2kPGN129041(m, d);
    run("aton", m);
  }

  // 10. PGN non AIS : doit être ignoré
  SetN2kPGN129025(m, 43.0, 5.0);
  run("not_ais", m);

  // 11. Classe A avec état de communication radio (relu directement dans les octets 18 à 20)
  SetN2kPGN129038(m, 1, N2kaisr_Initial, 227006760, 43.29567, 5.36978, true, false, 34, 123.4 * DEG, 12.3 * KN,
                  N2kaischannel_A_VDL_reception, 125 * DEG, 10.0 * DEG / 60.0, N2kaisns_Under_Way_Motoring);
  setBits(m, 144, 19, 149208);
  run("pos_a_radio", m);

  // 12. PGN 129040 -> type 19 (construit d'après la disposition canboat)
  begin(m, 129040, 54);
  setBits(m, 0, 6, 19);
  setBits(m, 8, 32, 367123456);
  setBits(m, 40, 32, (uint32_t)(int32_t)lround(-122.4 / 1e-7));
  setBits(m, 72, 32, (uint32_t)(int32_t)lround(37.8 / 1e-7));
  setBits(m, 104, 1, 1);                              // précision
  setBits(m, 106, 6, 20);                             // seconde
  setBits(m, 112, 16, (uint32_t)lround(45 * DEG / 1e-4));
  setBits(m, 128, 16, (uint32_t)lround(6.2 * KN / 0.01));
  setBits(m, 160, 8, 36);                             // voilier
  setBits(m, 168, 16, (uint32_t)lround(44 * DEG / 1e-4));
  setBits(m, 188, 4, 1);                              // GPS
  setBits(m, 192, 16, 150);                           // longueur 15 m
  setBits(m, 208, 16, 50);                            // largeur 5 m
  setBits(m, 224, 16, 20);                            // antenne à 2 m de tribord
  setBits(m, 240, 16, 100);                           // antenne à 10 m de l'étrave
  setText(m, 32, 20, "WIND DANCER");
  setBits(m, 422, 5, N2kaischannel_B_VDL_reception);
  run("ext_b", m);

  // 13. PGN 129793 -> type 4
  begin(m, 129793, 27);
  setBits(m, 0, 6, 4);
  setBits(m, 8, 32, 2275200);
  setBits(m, 40, 32, (uint32_t)(int32_t)lround(2.35 / 1e-7));
  setBits(m, 72, 32, (uint32_t)(int32_t)lround(48.85 / 1e-7));
  setBits(m, 104, 1, 1);
  setBits(m, 112, 32, (13 * 3600 + 45 * 60 + 30) * 10000u);   // 13:45:30
  setBits(m, 144, 19, 74565);
  setBits(m, 163, 5, N2kaischannel_A_VDL_reception);
  setBits(m, 168, 16, 20780);                                 // 23/11/2026
  setBits(m, 188, 4, 7);                                      // position relevée
  run("base", m);

  // 14. PGN 129798 -> type 9
  begin(m, 129798, 27);
  setBits(m, 0, 6, 9);
  setBits(m, 8, 32, 111227001);
  setBits(m, 40, 32, (uint32_t)(int32_t)lround(-4.5 / 1e-7));
  setBits(m, 72, 32, (uint32_t)(int32_t)lround(47.3 / 1e-7));
  setBits(m, 105, 1, 1);                                      // RAIM
  setBits(m, 106, 6, 40);
  setBits(m, 112, 16, (uint32_t)lround(180 * DEG / 1e-4));
  setBits(m, 128, 16, (uint32_t)lround(120 * KN / 0.1));     // 120 nœuds, résolution 0,1 m/s
  setBits(m, 163, 5, N2kaischannel_B_VDL_reception);
  setBits(m, 168, 32, 35025);                                 // 350,25 m
  setBits(m, 208, 1, 1);                                      // DTE non prêt
  run("sar", m);

  // 15. PGN 129802 -> type 14
  SetN2kPGN129802(m, 14, N2kaisr_Initial, 227006760, N2kaischannel_A_VDL_reception,
                  "Securite: chalutier en difficulte zone nord");
  run("safety", m);

  // 16. Type 14 de longueur maximale (161 caractères -> 3 phrases)
  {
    char text[162];
    for (int i = 0; i < 161; i++) text[i] = (char)('A' + i % 26);
    text[161] = 0;
    SetN2kPGN129802(m, 14, N2kaisr_Initial, 227006760, N2kaischannel_B_VDL_reception, text);
    run("safety_long", m);
  }

  ownShipCases();

  fprintf(stderr, "converted=%u failed=%u\n", conv.converted(), conv.failed());
  return 0;
}

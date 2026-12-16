// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "diag.h"

#include <LittleFS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <ZipStream.h>
#include <esp_core_dump.h>
#include <esp_flash.h>
#include <esp_idf_version.h>
#include <esp_system.h>
#include <sys/time.h>

#include "capture.h"
#include "config.h"
#include "logbuf.h"
#include "pins.h"
#include "version.h"

// Fonctions de la console web réutilisées dans l'archive
String webui_statusJson();
String webui_notificationsJson();
String webui_pgnsJson();

// --- Historique récent ------------------------------------------------------------------------
static constexpr int LINES = 100;
static constexpr int LINE_LEN = 88;
struct LineRing {
  uint32_t ms[LINES];
  char text[LINES][LINE_LEN];
  bool bad[LINES];
  int next;
  int count;
};
struct FrameRec {
  uint32_t ms;
  uint32_t id;
  uint8_t len;
  uint8_t data[8];
};
static constexpr int FRAMES = 500;
static constexpr int OWN = 8;
static LineRing* s_in[2] = {nullptr, nullptr};
static FrameRec* s_frames = nullptr;
static int s_frameNext = 0, s_frameCount = 0;
static char s_own[OWN][90];
static uint32_t s_ownMs[OWN];
static int s_ownNext = 0, s_ownCount = 0;
static volatile uint32_t s_canDrops = 0;

static uint32_t s_boots = 0, s_abnormal = 0;
static esp_reset_reason_t s_reason = ESP_RST_UNKNOWN;

static void* bigAlloc(size_t n) {
  void* p = psramFound() ? ps_calloc(1, n) : nullptr;
  return p ? p : calloc(1, n);
}

void diag_init() {
  s_reason = esp_reset_reason();
  Preferences p;
  p.begin("diag", false);
  s_boots = p.getULong("boots", 0) + 1;
  p.putULong("boots", s_boots);
  s_abnormal = p.getULong("abnormal", 0);
  bool bad = s_reason == ESP_RST_PANIC || s_reason == ESP_RST_INT_WDT || s_reason == ESP_RST_TASK_WDT ||
             s_reason == ESP_RST_WDT || s_reason == ESP_RST_BROWNOUT;
  if (bad) p.putULong("abnormal", ++s_abnormal);
  p.end();
  s_in[0] = (LineRing*)bigAlloc(sizeof(LineRing));
  s_in[1] = (LineRing*)bigAlloc(sizeof(LineRing));
  s_frames = (FrameRec*)bigAlloc(sizeof(FrameRec) * FRAMES);
}

const char* diag_resetReasonText() {
  switch (s_reason) {
    case ESP_RST_POWERON: return "mise sous tension";
    case ESP_RST_SW: return "redemarrage logiciel";
    case ESP_RST_PANIC: return "PLANTAGE (exception)";
    case ESP_RST_INT_WDT: return "PLANTAGE (chien de garde interruptions)";
    case ESP_RST_TASK_WDT: return "PLANTAGE (chien de garde taches)";
    case ESP_RST_WDT: return "PLANTAGE (chien de garde)";
    case ESP_RST_BROWNOUT: return "BAISSE DE TENSION";
    case ESP_RST_DEEPSLEEP: return "reveil";
    case ESP_RST_EXT: return "broche reset";
    case ESP_RST_USB: return "USB";
    default: return "inconnue";
  }
}

void diag_record0183(int input, const char* line, bool valid) {
  LineRing* r = (input == 1 || input == 2) ? s_in[input - 1] : nullptr;
  if (!r) return;
  char* out = r->text[r->next];
  size_t o = 0;
  // Ligne fausse : caractères non imprimables en \xHH (mauvaise vitesse, polarité inversée…)
  for (const char* p = line; *p && o + 5 < (size_t)LINE_LEN; p++) {
    uint8_t c = (uint8_t)*p;
    if (c >= 0x20 && c < 0x7F) out[o++] = (char)c;
    else o += snprintf(out + o, LINE_LEN - o, "\\x%02X", c);
  }
  out[o] = 0;
  r->ms[r->next] = millis();
  r->bad[r->next] = !valid;
  r->next = (r->next + 1) % LINES;
  if (r->count < LINES) r->count++;
}

void diag_recordFrame(uint32_t id, uint8_t len, const uint8_t* data) {
  if (!s_frames) return;
  FrameRec& f = s_frames[s_frameNext];
  f.ms = millis();
  f.id = id;
  f.len = len > 8 ? 8 : len;
  memcpy(f.data, data, f.len);
  s_frameNext = (s_frameNext + 1) % FRAMES;
  if (s_frameCount < FRAMES) s_frameCount++;
}

void diag_recordOwnship(const char* s) {
  strlcpy(s_own[s_ownNext], s, sizeof(s_own[0]));
  s_ownMs[s_ownNext] = millis();
  s_ownNext = (s_ownNext + 1) % OWN;
  if (s_ownCount < OWN) s_ownCount++;
}

void IRAM_ATTR diag_canDropped() { s_canDrops = s_canDrops + 1; }
uint32_t diag_canDrops() { return s_canDrops; }

uint32_t diag_pgnFromId(uint32_t id) {
  uint32_t dp = (id >> 24) & 3;   // EDP + DP
  uint32_t pf = (id >> 16) & 0xFF;
  uint32_t ps = (id >> 8) & 0xFF;
  return (dp << 16) | (pf << 8) | (pf >= 240 ? ps : 0);
}

bool diag_isOwnPositionSentence(const char* l) {
  if (strlen(l) < 7) return false;
  if (l[0] == '!' && l[3] == 'V' && l[4] == 'D' && l[5] == 'O') return true;   // notre transpondeur
  const char* id = l + 3;
  return !strncmp(id, "RMC", 3) || !strncmp(id, "GGA", 3) || !strncmp(id, "GLL", 3) || !strncmp(id, "GNS", 3);
}

bool diag_isOwnPositionPgn(uint32_t pgn) { return pgn == 129025 || pgn == 129029 || pgn == 129026; }

// --- Informations système ---------------------------------------------------------------------
String diag_systemJson() {
  String j;
  j.reserve(2500);
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  char buf[480];
  snprintf(buf, sizeof(buf),
           "{\n\"firmware\":\"%s\",\"board\":\"%s\",\"build\":\"%s %s\",\"arduino\":\"%d.%d.%d\",\"idf\":\"%s\",\n"
           "\"chip\":\"%s rev %d, %d coeurs, %lu MHz\",\"flash\":%lu,\"psram\":%lu,\"psram_free\":%lu,\n",
           FW_VERSION, BOARD_NAME, __DATE__, __TIME__, ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR,
           ESP_ARDUINO_VERSION_PATCH, esp_get_idf_version(), ESP.getChipModel(), ESP.getChipRevision(),
           ESP.getChipCores(), (unsigned long)ESP.getCpuFreqMHz(), (unsigned long)ESP.getFlashChipSize(),
           (unsigned long)ESP.getPsramSize(), (unsigned long)ESP.getFreePsram());
  j += buf;
  snprintf(buf, sizeof(buf),
           "\"uptime_s\":%lu,\"utc\":%lld,\"boots\":%lu,\"abnormal_resets\":%lu,\"reset_reason\":\"%s\",\n"
           "\"heap_free\":%lu,\"heap_min_free\":%lu,\"heap_max_block\":%lu,\"can_rx_dropped\":%lu,\n",
           (unsigned long)(millis() / 1000), tv.tv_sec > 1700000000 ? (long long)tv.tv_sec : 0LL,
           (unsigned long)s_boots, (unsigned long)s_abnormal, diag_resetReasonText(), (unsigned long)ESP.getFreeHeap(),
           (unsigned long)ESP.getMinFreeHeap(), (unsigned long)ESP.getMaxAllocHeap(), (unsigned long)s_canDrops);
  j += buf;
  snprintf(buf, sizeof(buf), "\"wifi\":{\"channel\":%d,\"rssi\":%d,\"ap_ip\":\"%s\",\"sta_ip\":\"%s\"},\n",
           WiFi.channel(), WiFi.RSSI(), WiFi.softAPIP().toString().c_str(), WiFi.localIP().toString().c_str());
  j += buf;
  snprintf(buf, sizeof(buf), "\"fs_total\":%lu,\"fs_used\":%lu,\n", (unsigned long)LittleFS.totalBytes(),
           (unsigned long)LittleFS.usedBytes());
  j += buf;

  // Tâches FreeRTOS : marge de pile restante (octets) — une marge faible annonce un débordement
  j += "\"tasks\":[";
#if configUSE_TRACE_FACILITY
  UBaseType_t n = uxTaskGetNumberOfTasks();
  TaskStatus_t* ts = (TaskStatus_t*)malloc(sizeof(TaskStatus_t) * (n + 4));
  if (ts) {
    n = uxTaskGetSystemState(ts, n + 4, nullptr);
    for (UBaseType_t i = 0; i < n; i++) {
      snprintf(buf, sizeof(buf), "%s\n {\"name\":\"%s\",\"prio\":%u,\"stack_free\":%lu}", i ? "," : "",
               ts[i].pcTaskName, (unsigned)ts[i].uxCurrentPriority,
               (unsigned long)ts[i].usStackHighWaterMark * sizeof(StackType_t));
      j += buf;
    }
    free(ts);
  }
#endif
  j += "]\n}\n";
  return j;
}

// --- Dernier plantage --------------------------------------------------------------------------
static void writeCrash(ZipStream& z, void (*service)()) {
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
  size_t addr = 0, size = 0;
  if (esp_core_dump_image_get(&addr, &size) != ESP_OK || size == 0) return;
  z.begin("crash.txt");
  z.printf("Cause du dernier redemarrage : %s\nRedemarrages anormaux depuis l'installation : %lu\n\n",
           diag_resetReasonText(), (unsigned long)s_abnormal);
#if CONFIG_ESP_COREDUMP_DATA_FORMAT_ELF
  esp_core_dump_summary_t* sum = (esp_core_dump_summary_t*)malloc(sizeof(esp_core_dump_summary_t));
  if (sum && esp_core_dump_get_summary(sum) == ESP_OK) {
    z.printf("Tache en faute : %s\nPC : 0x%08lx\n", sum->exc_task, (unsigned long)sum->exc_pc);
#if CONFIG_IDF_TARGET_ARCH_XTENSA
    z.printf("Cause : %lu, adresse : 0x%08lx\n", (unsigned long)sum->ex_info.exc_cause,
             (unsigned long)sum->ex_info.exc_vaddr);
    z.print("Pile d'appels :");
    for (uint32_t i = 0; i < sum->exc_bt_info.depth; i++) z.printf(" 0x%08lx", (unsigned long)sum->exc_bt_info.bt[i]);
    z.printf("%s\n", sum->exc_bt_info.corrupted ? " (pile corrompue)" : "");
#endif
    z.print("\nDecodage : xtensa-esp32s3-elf-addr2line -pfiaC -e firmware.elf <adresses>\n"
            "ou : esp-coredump info_corefile -c coredump.elf firmware.elf\n");
  }
  free(sum);
#endif
  z.end();
  // Image complète du core dump, à analyser avec le firmware.elf de la même version
  z.begin("coredump.elf");
  uint8_t* buf = (uint8_t*)malloc(1024);
  for (size_t off = 0; buf && off < size; off += 1024) {
    size_t n = size - off < 1024 ? size - off : 1024;
    if (esp_flash_read(nullptr, buf, addr + off, n) != ESP_OK) break;
    if (!z.write(buf, n)) break;
    if (service) service();
  }
  free(buf);
  z.end();
#endif
}

// --- Archive ---------------------------------------------------------------------------------
static bool zipChunk(void* ctx, const char* d, size_t n) { return ((ZipStream*)ctx)->write(d, n); }

static void writeTime(ZipStream& z, uint32_t ms) {
  z.printf("(%lu.%03lu) ", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
}

void diag_writeZip(ZipStream& z, bool hideOwn, void (*service)()) {
  z.begin("LISEZMOI.txt");
  z.printf("Passerelle AIS %s - diagnostic\nTemps de fonctionnement a l'export : %lu s\n"
           "Horodatage des lignes : (secondes.millisecondes depuis le demarrage)\n%s\n",
           FW_VERSION, (unsigned long)(millis() / 1000),
           hideOwn ? "Identite et positions de notre bateau retirees (limites : voir README du firmware)." : "");
  z.end();

  z.begin("boat.toml");
  z.print(config_toml(hideOwn).c_str());
  z.end();
  if (service) service();

  z.begin("system.json");
  z.print(diag_systemJson().c_str());
  z.begin("status.json");
  z.print(webui_statusJson().c_str());
  z.begin("notifications.json");
  z.print(webui_notificationsJson().c_str());
  z.begin("pgns.json");
  z.print(webui_pgnsJson().c_str());
  z.end();
  if (service) service();

  z.begin("log.txt");
  if (logbuf_previousSize()) {
    z.print("=== Fin du journal du demarrage precedent ===\n");
    logbuf_dumpPrevious(zipChunk, &z);
    z.print("\n=== Ce demarrage ===\n");
  }
  logbuf_dump(zipChunk, &z);
  z.end();
  if (service) service();

  writeCrash(z, service);

  for (int in = 0; in < BOARD_0183_INPUTS; in++) {
    LineRing* r = s_in[in];
    if (!r) continue;
    z.begin(in == 0 ? "nmea0183-in1.txt" : "nmea0183-in2.txt");
    for (int k = 0; k < r->count; k++) {
      int i = (r->next - r->count + k + LINES) % LINES;
      if (hideOwn && diag_isOwnPositionSentence(r->text[i])) continue;
      writeTime(z, r->ms[i]);
      z.printf("%s%s\n", r->bad[i] ? "ERREUR " : "", r->text[i]);
    }
    z.end();
  }
  if (service) service();

  if (s_frames) {
    // Format candump (can-utils, canboat) : (temps) can0 IDENTIFIANT#DONNEES
    z.begin("n2k-frames.txt");
    for (int k = 0; k < s_frameCount; k++) {
      const FrameRec& f = s_frames[(s_frameNext - s_frameCount + k + FRAMES) % FRAMES];
      if (hideOwn && diag_isOwnPositionPgn(diag_pgnFromId(f.id))) continue;
      char line[64];
      int o = snprintf(line, sizeof(line), "(%lu.%03lu) can0 %08lX#", (unsigned long)(f.ms / 1000),
                       (unsigned long)(f.ms % 1000), (unsigned long)f.id);
      for (int b = 0; b < f.len; b++) o += snprintf(line + o, sizeof(line) - o, "%02X", f.data[b]);
      line[o++] = '\n';
      z.write(line, o);
      if ((k & 63) == 0 && service) service();
    }
    z.end();
  }

  if (!hideOwn && s_ownCount) {
    z.begin("ownship.txt");
    for (int k = 0; k < s_ownCount; k++) {
      int i = (s_ownNext - s_ownCount + k + OWN) % OWN;
      writeTime(z, s_ownMs[i]);
      z.printf("%s\n", s_own[i]);
    }
    z.end();
  }

  capture_writeZip(z, hideOwn, service);
}

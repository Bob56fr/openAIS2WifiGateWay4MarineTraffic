// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "logbuf.h"
#include <esp_attr.h>
#include <esp_log.h>
#include <stdarg.h>
#include <sys/time.h>
#include "log.h"

static constexpr size_t RING = 32768;
static constexpr size_t RTC_RING = 2048;
static constexpr uint32_t RTC_MAGIC = 0x4C4F4731;   // "LOG1"

static char* s_ring = nullptr;
static size_t s_head = 0;      // prochaine écriture
static bool s_wrapped = false;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

struct RtcLog {
  uint32_t magic;
  uint32_t head;
  uint32_t wrapped;
  char buf[RTC_RING];
};
RTC_NOINIT_ATTR static RtcLog s_rtc;
static char* s_prev = nullptr;   // copie du journal RTC du démarrage précédent
static size_t s_prevLen = 0;

static void ringWrite(const char* s, size_t n) {
  if (!s_ring) return;
  portENTER_CRITICAL(&s_mux);
  for (size_t i = 0; i < n; i++) {
    s_ring[s_head] = s[i];
    s_head = (s_head + 1) % RING;
    if (s_head == 0) s_wrapped = true;
    s_rtc.buf[s_rtc.head] = s[i];
    s_rtc.head = (s_rtc.head + 1) % RTC_RING;
    if (s_rtc.head == 0) s_rtc.wrapped = 1;
  }
  portEXIT_CRITICAL(&s_mux);
}

// Horodatage : heure UTC si l'horloge a été réglée par le GPS, sinon temps de fonctionnement
static int stamp(char* out, size_t n) {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  if (tv.tv_sec > 1700000000) {
    struct tm t;
    gmtime_r(&tv.tv_sec, &t);
    return snprintf(out, n, "%02d:%02d:%02d.%03ldZ ", t.tm_hour, t.tm_min, t.tm_sec, (long)(tv.tv_usec / 1000));
  }
  uint32_t ms = millis();
  return snprintf(out, n, "[%7lu.%03lu] ", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
}

void aisgw_log(const char* fmt, ...) {
  char line[256];
  int p = stamp(line, sizeof(line));
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(line + p, sizeof(line) - p - 1, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  size_t len = strnlen(line, sizeof(line) - 2);
  line[len++] = '\n';
  line[len] = 0;
  Serial0.write((const uint8_t*)line, len);
  ringWrite(line, len);
}

// Messages ESP-IDF (pilotes WiFi, TWAI…) : recopiés dans le journal en plus de la console
static vprintf_like_t s_idfPrev = nullptr;
static int idfVprintf(const char* fmt, va_list ap) {
  char line[200];
  va_list ap2;
  va_copy(ap2, ap);
  int n = vsnprintf(line, sizeof(line), fmt, ap2);
  va_end(ap2);
  if (n > 0) ringWrite(line, strnlen(line, sizeof(line)));
  return s_idfPrev ? s_idfPrev(fmt, ap) : n;
}

void logbuf_init() {
  // Journal du démarrage précédent, s'il est intact
  if (s_rtc.magic == RTC_MAGIC && s_rtc.head < RTC_RING) {
    s_prev = (char*)malloc(RTC_RING);
    if (s_prev) {
      if (s_rtc.wrapped) {
        size_t a = RTC_RING - s_rtc.head;
        memcpy(s_prev, s_rtc.buf + s_rtc.head, a);
        memcpy(s_prev + a, s_rtc.buf, s_rtc.head);
        s_prevLen = RTC_RING;
      } else {
        memcpy(s_prev, s_rtc.buf, s_rtc.head);
        s_prevLen = s_rtc.head;
      }
    }
  }
  s_rtc.magic = RTC_MAGIC;
  s_rtc.head = 0;
  s_rtc.wrapped = 0;
  s_ring = (char*)malloc(RING);
  s_idfPrev = esp_log_set_vprintf(idfVprintf);
}

void logbuf_dump(LogChunkFn f, void* ctx) {
  if (!s_ring) return;
  // Copie par morceaux : l'envoi réseau ne doit pas se faire sous section critique
  size_t start = s_wrapped ? s_head : 0;
  size_t total = s_wrapped ? RING : s_head;
  char chunk[512];
  for (size_t done = 0; done < total;) {
    size_t n = total - done < sizeof(chunk) ? total - done : sizeof(chunk);
    portENTER_CRITICAL(&s_mux);
    for (size_t i = 0; i < n; i++) chunk[i] = s_ring[(start + done + i) % RING];
    portEXIT_CRITICAL(&s_mux);
    if (!f(ctx, chunk, n)) return;
    done += n;
  }
}

void logbuf_dumpPrevious(LogChunkFn f, void* ctx) {
  if (s_prev && s_prevLen) f(ctx, s_prev, s_prevLen);
}

size_t logbuf_previousSize() { return s_prevLen; }

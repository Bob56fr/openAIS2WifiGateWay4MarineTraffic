// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "ZipStream.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static constexpr uint16_t FLAGS = 0x0008 | 0x0800;   // descripteur après les données, noms en UTF-8

uint32_t ZipStream::crc32(uint32_t crc, const uint8_t* p, size_t n) {
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    init = true;
  }
  crc = ~crc;
  while (n--) crc = table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void ZipStream::setTime(int y, int mo, int d, int h, int mi, int s) {
  if (y < 1980 || y > 2107) return;
  dosDate_ = (uint16_t)(((y - 1980) << 9) | (mo << 5) | d);
  dosTime_ = (uint16_t)((h << 11) | (mi << 5) | (s / 2));
}

bool ZipStream::raw(const void* data, size_t len) {
  if (!ok_) return false;
  if (len && !fn_((const uint8_t*)data, len, ctx_)) ok_ = false;
  offset_ += (uint32_t)len;
  return ok_;
}

bool ZipStream::u16(uint16_t v) {
  uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
  return raw(b, 2);
}

bool ZipStream::u32(uint32_t v) {
  uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
  return raw(b, 4);
}

bool ZipStream::begin(const char* name) {
  if (open_) end();
  if (count_ >= MAX_ENTRIES) return ok_ = false;
  Entry& e = entries_[count_];
  snprintf(e.name, sizeof(e.name), "%s", name);
  e.offset = offset_;
  uint16_t nlen = (uint16_t)strlen(e.name);
  u32(0x04034b50);
  u16(20);           // version nécessaire : 2.0
  u16(FLAGS);
  u16(0);            // méthode : stored
  u16(dosTime_);
  u16(dosDate_);
  u32(0);            // CRC, tailles : dans le descripteur
  u32(0);
  u32(0);
  u16(nlen);
  u16(0);
  raw(e.name, nlen);
  crc_ = 0;
  size_ = 0;
  open_ = true;
  return ok_;
}

bool ZipStream::write(const void* data, size_t len) {
  if (!open_) return false;
  crc_ = crc32(crc_, (const uint8_t*)data, len);
  size_ += (uint32_t)len;
  return raw(data, len);
}

bool ZipStream::print(const char* s) { return write(s, strlen(s)); }

bool ZipStream::printf(const char* fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n < 0) return false;
  return write(buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1);
}

bool ZipStream::end() {
  if (!open_) return ok_;
  Entry& e = entries_[count_++];
  e.crc = crc_;
  e.size = size_;
  open_ = false;
  u32(0x08074b50);
  u32(e.crc);
  u32(e.size);
  return u32(e.size);
}

bool ZipStream::finish() {
  end();
  uint32_t cdStart = offset_;
  for (int i = 0; i < count_; i++) {
    const Entry& e = entries_[i];
    uint16_t nlen = (uint16_t)strlen(e.name);
    u32(0x02014b50);
    u16(20);           // créé par : 2.0
    u16(20);
    u16(FLAGS);
    u16(0);
    u16(dosTime_);
    u16(dosDate_);
    u32(e.crc);
    u32(e.size);
    u32(e.size);
    u16(nlen);
    u16(0);            // extra
    u16(0);            // commentaire
    u16(0);            // disque
    u16(0);            // attributs internes
    u32(0);            // attributs externes
    u32(e.offset);
    raw(e.name, nlen);
  }
  uint32_t cdSize = offset_ - cdStart;
  u32(0x06054b50);
  u16(0);
  u16(0);
  u16((uint16_t)count_);
  u16((uint16_t)count_);
  u32(cdSize);
  u32(cdStart);
  return u16(0);
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "rtc.h"
#include <Arduino.h>
#include <Wire.h>
#include <sys/time.h>
#include "i2c_bus.h"
#include "log.h"
#include "pins.h"

// Registres du PCF85063 (démo Waveshare et fiche technique NXP) : secondes en 0x04 (bit 7 = OS, oscillateur
// arrêté : heure non fiable), puis minutes, heures (24 h), jour, jour de la semaine, mois, année (00-99 = 2000-2099).
static constexpr uint8_t REG_SECONDS = 0x04;
static constexpr uint8_t OS_FLAG = 0x80;

static bool s_present = false;
static const char* s_state = "absente";

static uint8_t bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t bin2bcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

void rtc_init() {
  if (!BOARD_HAS_RTC) return;
  I2cLock lock;
  if (!lock.ok()) return;
  Wire.beginTransmission(I2C_ADDR_PCF85063);
  Wire.write(REG_SECONDS);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom((uint8_t)I2C_ADDR_PCF85063, (uint8_t)7) != 7) {
    LOG("RTC : PCF85063 absent");
    return;
  }
  uint8_t r[7];
  for (auto& b : r) b = Wire.read();
  s_present = true;
  if (r[0] & OS_FLAG) {
    s_state = "pas a l'heure (oscillateur arrete)";
    LOG("RTC : heure non fiable, en attente du GPS");
    return;
  }
  struct tm t = {};
  t.tm_sec = bcd2bin(r[0] & 0x7F);
  t.tm_min = bcd2bin(r[1] & 0x7F);
  t.tm_hour = bcd2bin(r[2] & 0x3F);
  t.tm_mday = bcd2bin(r[3] & 0x3F);
  t.tm_mon = bcd2bin(r[5] & 0x1F) - 1;
  t.tm_year = 100 + bcd2bin(r[6]);
  // 2024 à 2040 seulement : la démo Waveshare compte les années depuis 1970 (2026 y devient "56", lu 2056 ici)
  if (t.tm_year < 124 || t.tm_year > 140 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 || t.tm_hour > 23 || t.tm_min > 59 ||
      t.tm_sec > 59) {
    s_state = "pas a l'heure";
    LOG("RTC : date invalide, en attente du GPS");
    return;
  }
  time_t utc = mktime(&t);   // pas de fuseau configuré : mktime travaille en UTC
  struct timeval tv = {utc, 0};
  settimeofday(&tv, nullptr);
  s_state = "a l'heure";
  LOG("RTC : horloge réglée sur %04d-%02d-%02d %02d:%02d:%02d UTC", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
      t.tm_hour, t.tm_min, t.tm_sec);
}

void rtc_set(time_t utc) {
  if (!s_present) return;
  struct tm t;
  gmtime_r(&utc, &t);
  if (t.tm_year < 100 || t.tm_year > 199) return;
  I2cLock lock;
  if (!lock.ok()) return;
  Wire.beginTransmission(I2C_ADDR_PCF85063);
  Wire.write(REG_SECONDS);
  Wire.write(bin2bcd(t.tm_sec));   // OS à 0
  Wire.write(bin2bcd(t.tm_min));
  Wire.write(bin2bcd(t.tm_hour));
  Wire.write(bin2bcd(t.tm_mday));
  Wire.write(bin2bcd(t.tm_wday));
  Wire.write(bin2bcd(t.tm_mon + 1));
  Wire.write(bin2bcd(t.tm_year - 100));
  if (Wire.endTransmission() == 0) s_state = "a l'heure (GPS)";
  else LOG("RTC : écriture refusée");
}

bool rtc_present() { return s_present; }
const char* rtc_stateText() { return s_state; }

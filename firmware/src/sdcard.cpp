// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "sdcard.h"
#include <SD_MMC.h>
#include "log.h"
#include "pins.h"

static bool s_mounted = false;

bool sd_mount() {
  if (!BOARD_HAS_SD) return false;
  if (s_mounted) SD_MMC.end();
  s_mounted = false;
  if (!SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0)) {
    LOG("Carte SD : broches refusées");
    return false;
  }
  // 1 bit, pas de formatage automatique (ne jamais effacer une carte du skipper)
  if (!SD_MMC.begin("/sdcard", true, false)) {
    LOG("Carte SD : absente ou illisible");
    return false;
  }
  s_mounted = SD_MMC.cardType() != CARD_NONE;
  if (s_mounted)
    LOG("Carte SD %s : %llu Mo, %llu Mo utilisés", sd_typeText(), (unsigned long long)(SD_MMC.totalBytes() >> 20),
        (unsigned long long)(SD_MMC.usedBytes() >> 20));
  return s_mounted;
}

void sd_init() { sd_mount(); }
bool sd_mounted() { return s_mounted; }
uint64_t sd_totalBytes() { return s_mounted ? SD_MMC.totalBytes() : 0; }
uint64_t sd_usedBytes() { return s_mounted ? SD_MMC.usedBytes() : 0; }

const char* sd_typeText() {
  if (!s_mounted) return "absente";
  switch (SD_MMC.cardType()) {
    case CARD_MMC: return "MMC";
    case CARD_SD: return "SD";
    case CARD_SDHC: return "SDHC/SDXC";
    default: return "inconnue";
  }
}

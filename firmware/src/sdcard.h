// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <stdint.h>

// Carte microSD (SD_MMC, 1 bit). Lot 1 : montage et état ; les journaux viennent au lot 2b.
void sd_init();
bool sd_mount();            // nouvelle tentative (console)
bool sd_mounted();
uint64_t sd_totalBytes();
uint64_t sd_usedBytes();
const char* sd_typeText();

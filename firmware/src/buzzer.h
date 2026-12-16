// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <stdint.h>

// Buzzer de la carte (PWM 1 kHz, comme la démo Waveshare). Non bloquant.
void buzzer_init();
void buzzer_beep(uint32_t ms);
void buzzer_loop();

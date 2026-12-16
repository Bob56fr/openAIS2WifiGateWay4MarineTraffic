// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "buzzer.h"
#include <Arduino.h>
#include "log.h"
#include "pins.h"

static constexpr uint32_t FREQ_HZ = 1000;
static constexpr uint8_t RESOLUTION_BITS = 8;
static constexpr uint32_t DUTY_ON = 128;   // rapport cyclique 50 %

static bool s_ready = false;
static bool s_on = false;
static uint32_t s_until = 0;

void buzzer_init() {
  if (!BOARD_HAS_BUZZER) return;
  s_ready = ledcAttach(PIN_BUZZER, FREQ_HZ, RESOLUTION_BITS);
  if (s_ready) ledcWrite(PIN_BUZZER, 0);
  else LOG("Buzzer : PWM indisponible sur GPIO%d", PIN_BUZZER);
}

void buzzer_beep(uint32_t ms) {
  if (!s_ready) return;
  ledcWrite(PIN_BUZZER, DUTY_ON);
  s_on = true;
  s_until = millis() + ms;
}

void buzzer_loop() {
  if (s_on && (int32_t)(millis() - s_until) >= 0) {
    ledcWrite(PIN_BUZZER, 0);
    s_on = false;
  }
}

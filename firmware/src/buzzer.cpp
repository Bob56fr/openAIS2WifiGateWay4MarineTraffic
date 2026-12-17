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
static volatile uint32_t s_beepMs = 0;      // demande de bip (0 = aucune), prise par buzzer_service()
static uint32_t s_beepUntil = 0;
static bool s_beeping = false;

void buzzer_init() {
  if (!BOARD_HAS_BUZZER) return;
  s_ready = ledcAttach(PIN_BUZZER, FREQ_HZ, RESOLUTION_BITS);
  if (s_ready) ledcWrite(PIN_BUZZER, 0);
  else LOG("Buzzer : PWM indisponible sur GPIO%d", PIN_BUZZER);
}

void buzzer_beep(uint32_t ms) { s_beepMs = ms ? ms : 1; }

void buzzer_service(uint32_t now, bool alarmOn) {
  if (!s_ready) return;
  uint32_t req = s_beepMs;
  if (req) {
    s_beepMs = 0;
    s_beepUntil = now + req;
    s_beeping = true;
  }
  if (s_beeping && (int32_t)(now - s_beepUntil) >= 0) s_beeping = false;
  bool on = alarmOn || s_beeping;
  if (on == s_on) return;
  s_on = on;
  ledcWrite(PIN_BUZZER, on ? DUTY_ON : 0);
}

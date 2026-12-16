// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "ui.h"
#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "log.h"
#include "pins.h"
#include "stats.h"

static constexpr uint32_t ACTIVITY_FLASH_MS = 60;
static constexpr uint32_t LONG_PRESS_MS = 10000;

void ui_init() {
  if (BOARD_HAS_LEDS)
    for (int p : {PIN_LED_WIFI, PIN_LED_0183, PIN_LED_N2K, PIN_LED_INTERNET}) {
      pinMode(p, OUTPUT);
      digitalWrite(p, LOW);
    }
  if (BOARD_HAS_BTN_CONFIG) pinMode(PIN_BTN_CONFIG, INPUT_PULLUP);
}

static void leds() {
  if (!BOARD_HAS_LEDS) return;
  uint32_t now = millis();
  // WiFi : fixe = connecté à internet par un réseau client ; clignote = point d'accès seul
  digitalWrite(PIN_LED_WIFI, g_stats.staConnected ? HIGH : ((now / 500) % 2));
  uint32_t last0183 = max(g_stats.in1.lastRx, g_stats.in2.lastRx);
  digitalWrite(PIN_LED_0183, (last0183 && now - last0183 < ACTIVITY_FLASH_MS) ? HIGH : LOW);
  digitalWrite(PIN_LED_N2K, (g_stats.n2k.lastRx && now - g_stats.n2k.lastRx < ACTIVITY_FLASH_MS) ? HIGH : LOW);
  digitalWrite(PIN_LED_INTERNET, g_stats.internetOk ? HIGH : LOW);
}

static void button() {
  if (!BOARD_HAS_BTN_CONFIG) return;
  static bool down = false;
  static uint32_t downAt = 0;
  static bool longDone = false;
  bool pressed = digitalRead(PIN_BTN_CONFIG) == LOW;
  uint32_t now = millis();

  if (pressed && !down) {
    down = true;
    downAt = now;
    longDone = false;
  } else if (pressed && down && !longDone && now - downAt > LONG_PRESS_MS) {
    longDone = true;
    LOG("Appui long : retour configuration usine");
    config_factoryReset();
    delay(200);
    ESP.restart();
  } else if (!pressed && down) {
    down = false;
    if (!longDone && now - downAt > 30) display_onButton();   // 30 ms : anti-rebond
  }
}

void ui_loop() {
  leds();
  button();
}

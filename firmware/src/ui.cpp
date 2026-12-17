// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "ui.h"
#include <Arduino.h>
#include "buzzer.h"
#include "config.h"
#include "display.h"
#include "io.h"
#include "log.h"
#include "net.h"
#include "pins.h"
#include "stats.h"

static constexpr uint32_t ACTIVITY_FLASH_MS = 60;
static constexpr uint32_t AP_PRESS_MS = 3000;      // appui de 3 s : point d'accès de secours
static constexpr uint32_t RESET_PRESS_MS = 10000;  // appui de 10 s : configuration usine
static constexpr uint32_t DEBOUNCE_MS = 30;

void ui_init() {
  if (BOARD_HAS_LEDS)
    for (int p : {PIN_LED_WIFI, PIN_LED_0183, PIN_LED_N2K, PIN_LED_INTERNET}) {
      pinMode(p, OUTPUT);
      digitalWrite(p, LOW);
    }
  if (BOARD_HAS_RGB_LED) rgbLedWriteOrdered(PIN_LED_RGB, LED_COLOR_ORDER_RGB, 0, 0, 0);
  if (BOARD_HAS_BTN_CONFIG) pinMode(PIN_BTN_CONFIG, INPUT_PULLUP);
}

static uint32_t lastBusRx() {
  return max(max(g_stats.in1.lastRx, g_stats.in2.lastRx), g_stats.n2k.lastRx);
}

// LED séparées (carte qui en a)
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

// LED RGB : couleur = état du réseau, éclair cyan (au plus 1 par seconde) = trafic sur les bus
//   bleu clignotant : point d'accès allumé (installation, secours, bouton)
//   orange clignotant : aucun réseau ; jaune : réseau sans internet ; vert : internet
//   rouge clignotant rapide : alarme qui sonne (prioritaire sur tout le reste)
static void rgbLed(uint32_t pressedMs) {
  if (!BOARD_HAS_RGB_LED) return;
  static uint32_t s_rgb = 0xFFFFFFFF, s_flashUntil = 0, s_lastFlash = 0;
  uint32_t now = millis();
  bool blink = (now / 500) % 2;
  uint32_t c;
  if (pressedMs >= RESET_PRESS_MS) c = 0x400000;            // rouge : retour usine
  else if (pressedMs >= AP_PRESS_MS) c = 0x000040;          // bleu fixe : relâcher pour le point d'accès
  else if (io_anySounding()) c = (now / 250) % 2 ? 0x400000 : 0;
  else if (g_stats.apActive) c = blink ? 0x000040 : 0;
  else if (!net_online()) c = blink ? 0x301000 : 0;
  else if (!g_stats.internetOk) c = 0x302000;
  else c = 0x003000;
  uint32_t bus = lastBusRx();
  if (bus && now - bus < ACTIVITY_FLASH_MS && now - s_lastFlash > 1000) {
    s_lastFlash = now;
    s_flashUntil = now + 50;
  }
  if ((int32_t)(s_flashUntil - now) > 0 && !pressedMs && !io_anySounding()) c = 0x003030;
  if (c == s_rgb) return;   // l'écriture prend du temps : seulement sur changement
  s_rgb = c;
  rgbLedWriteOrdered(PIN_LED_RGB, LED_COLOR_ORDER_RGB, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

// Bouton : appui court = acquitter les alarmes qui sonnent, sinon page suivante de l'écran ; 3 s = point d'accès de secours ; 10 s = configuration usine.
// Retourne la durée de l'appui en cours (0 si relâché).
static uint32_t button() {
  if (!BOARD_HAS_BTN_CONFIG) return 0;
  static bool down = false, apBeep = false, longDone = false;
  static uint32_t downAt = 0;
  bool pressed = digitalRead(PIN_BTN_CONFIG) == LOW;
  uint32_t now = millis();

  if (pressed && !down) {
    down = true;
    downAt = now;
    apBeep = longDone = false;
  } else if (pressed && down) {
    uint32_t held = now - downAt;
    if (!apBeep && held >= AP_PRESS_MS) {
      apBeep = true;
      buzzer_beep(80);
    }
    if (!longDone && held >= RESET_PRESS_MS) {
      longDone = true;
      LOG("Appui long : retour configuration usine");
      buzzer_beep(600);
      config_factoryReset();
      delay(700);
      ESP.restart();
    }
    return held;
  } else if (!pressed && down) {
    down = false;
    uint32_t held = now - downAt;
    if (held >= AP_PRESS_MS) {
      LOG("Bouton : point d'accès demandé");
      net_startApButton();
    } else if (held > DEBOUNCE_MS) {
      if (io_anySounding()) {
        LOG("Bouton : alarmes acquittées");
        io_ackAll();
      } else {
        display_onButton();
      }
    }
  }
  return 0;
}

void ui_loop() {
  uint32_t pressedMs = button();
  leds();
  rgbLed(pressedMs);
}

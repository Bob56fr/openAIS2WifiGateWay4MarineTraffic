// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
// Passerelle NMEA 0183 / NMEA 2000 -> MarineTraffic (UDP) + diffusion locale WiFi / USB
// Carte : Waveshare ESP32-S3-POE-ETH-8DI-8DO ; broches et capacités dans include/pins_waveshare8di8do.h

#include <Arduino.h>
#include <Wire.h>
#include "buzzer.h"
#include "capture.h"
#include "config.h"
#include "diag.h"
#include "i2c_bus.h"
#include "io.h"
#include "logbuf.h"
#include "display.h"
#include "log.h"
#include "n2k_can.h"
#include "net.h"
#include "nmea0183_in.h"
#include "ownship.h"
#include "pins.h"
#include "rtc.h"
#include "sdcard.h"
#include "simulator.h"
#include "stats.h"
#include "ui.h"
#include "usb_out.h"
#include "version.h"
#include "webui.h"

// Entrées sensibles aux retards : appelée aussi pendant les longues réponses web (téléchargements)
void main_serviceIo() {
  in0183_loop();
  n2k_loop();
  capture_loop();
}

void setup() {
  // Avant tout : sorties DO forcées inactives (une sirène ne doit pas rester commandée pendant le démarrage)
  i2c_busInit();
  bool outputsOk = io_earlyInit();

  Serial0.begin(115200);   // journal série sur UART0 (bornes RXD/TXD du Waveshare)
  delay(100);
  logbuf_init();
  LOG("Passerelle AIS v%s, %s", FW_VERSION, BOARD_NAME);

  config_load();
  diag_init();
  LOG("Cause du demarrage : %s", diag_resetReasonText());
  if (!outputsOk) LOG("Sorties : TCA9554 muet en 0x%02X, état des sorties inconnu", I2C_ADDR_TCA9554);
  rtc_init();
  capture_init();
  sd_init();
  buzzer_init();
  io_start();   // entrées, alarmes, sorties et buzzer : tâche temps réel du cœur 1
  ui_init();
  usb_init();
  in0183_init();
  n2k_init();
  ownship_init();
  net_init();
  webui_init();
  display_init();

  if (!g_cfg.configured) {
    LOG("Non configurée : page d'installation (USB), ou point d'accès \"%s\" (mdp %s) puis http://192.168.4.1",
        g_cfg.apSsid.c_str(), g_cfg.apPass.c_str());
  }
}

void loop() {
  in0183_loop();   // en premier : les entrées série sont les plus sensibles aux retards
  n2k_loop();
  sim_loop();
  usb_loop();
  ownship_loop();
  net_loop();
  webui_loop();
  display_loop();
  ui_loop();
  io_loop();
  stats_tick();
  capture_loop();
  delay(1);   // laisse respirer les tâches WiFi
}

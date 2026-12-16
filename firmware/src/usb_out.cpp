// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "usb_out.h"
#include <Arduino.h>
#include "hal/usb_serial_jtag_ll.h"
#include "provision.h"
#include "stats.h"

// Contournement d'un défaut d'arduino-esp32 4.0.0 (HWCDC, USB Serial/JTAG de l'ESP32-S3), constaté sur la carte
// le 2026-12-17 : un paquet reçu du PC pendant le démarrage, avant Serial.begin(), reste dans le FIFO matériel ;
// begin() efface le signal « paquet reçu » sans le lire, l'interruption ne revient plus, et le PC ne peut plus rien
// envoyer (la page d'installation envoie justement HELLO pendant le premier démarrage). On vide donc le FIFO
// nous-mêmes : après begin(), puis s'il reste plein d'une vérification à l'autre. L'interruption de l'USB est
// attachée au cœur qui a appelé begin(), celui de la boucle : la section critique l'empêche de lire en même temps.
static portMUX_TYPE s_rxMux = portMUX_INITIALIZER_UNLOCKED;
static uint32_t s_lastRxCheck;
static bool s_rxWasPending;

static void drainStuckRxFifo() {
  uint8_t buf[64];
  uint32_t n = 0;
  portENTER_CRITICAL(&s_rxMux);
  if (usb_serial_jtag_ll_rxfifo_data_available()) n = usb_serial_jtag_ll_read_rxfifo(buf, sizeof(buf));
  portEXIT_CRITICAL(&s_rxMux);
  for (uint32_t i = 0; i < n; i++) prov_feed((char)buf[i]);
}

void usb_init() {
  Serial.setTxTimeoutMs(0);   // ne jamais bloquer la boucle si le PC ne lit pas
  Serial.begin();
  drainStuckRxFifo();
}

void usb_loop() {
  g_stats.usbConnected = (bool)Serial;
  // Commandes de réglage (#AISGW) ; TODO : phrases envoyées par le PC (ex. route OpenCPN) -> hub, avec filtres
  int budget = 256;
  while (budget-- > 0 && Serial.available()) prov_feed((char)Serial.read());

  // FIFO plein à deux vérifications espacées de 200 ms : l'interruption ne le lit plus (normalement elle le vide
  // en quelques microsecondes)
  if (millis() - s_lastRxCheck >= 200) {
    s_lastRxCheck = millis();
    bool pending = usb_serial_jtag_ll_rxfifo_data_available();
    if (pending && s_rxWasPending) drainStuckRxFifo();
    s_rxWasPending = pending;
  }
  prov_loop();
}

void usb_send(const char* line) {
  if (!Serial || prov_active()) return;   // pas de NMEA au milieu d'un échange de réglage
  size_t n = strlen(line);
  if (Serial.availableForWrite() < (int)(n + 2)) return;   // PC trop lent : on perd la phrase
  Serial.write((const uint8_t*)line, n);
  Serial.write((const uint8_t*)"\r\n", 2);
  g_stats.usbBytes += n + 2;
}

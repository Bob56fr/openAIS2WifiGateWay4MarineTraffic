// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "nmea0183_in.h"
#include <Arduino.h>
#include "driver/uart.h"
#include "capture.h"
#include "config.h"
#include "diag.h"
#include "hub.h"
#include "log.h"
#include "nmea_util.h"
#include "pins.h"
#include "stats.h"

struct LineReader {
  HardwareSerial& port;
  Source src;
  PortStats& st;
  char buf[100];
  size_t len;
  bool overflow;
};

static LineReader s_in1{Serial1, Source::In1, g_stats.in1, {0}, 0, false};
static LineReader s_in2{Serial2, Source::In2, g_stats.in2, {0}, 0, false};

static void openPort(HardwareSerial& port, uart_port_t num, uint32_t baud, int rx, int tx, int de, bool invertRx) {
  port.setRxBufferSize(4096);   // ~1 s de marge à 38400 bauds si la boucle est retardée
  port.begin(baud, SERIAL_8N1, rx, tx);
  if (de != PIN_NONE) {
    // RS485 semi-duplex : l'UART pilote le sens du transceiver (réception hors émission), comme la démo Waveshare
    if (!port.setPins(-1, -1, -1, de) || !port.setMode(UART_MODE_RS485_HALF_DUPLEX))
      LOG("0183 : mode RS485 refusé par l'UART %d", (int)num);
  }
  // Inversion de l'entrée seulement (le paramètre "invert" de begin() inverserait aussi la sortie)
  uart_set_line_inverse(num, invertRx ? UART_SIGNAL_RXD_INV : UART_SIGNAL_INV_DISABLE);
}

void in0183_init() {
  openPort(Serial1, UART_NUM_1, g_cfg.in1Baud, PIN_0183_IN1_RX, PIN_0183_IN1_TX, PIN_0183_IN1_DE, g_cfg.in1Invert);
  LOG("0183 IN1 %lu bauds%s", (unsigned long)g_cfg.in1Baud, g_cfg.in1Invert ? " inv" : "");
  if (BOARD_0183_INPUTS < 2) return;
  openPort(Serial2, UART_NUM_2, g_cfg.in2Baud, PIN_0183_IN2_RX, PIN_0183_IN2_TX, PIN_NONE, g_cfg.in2Invert);
  LOG("0183 IN2 %lu bauds%s", (unsigned long)g_cfg.in2Baud, g_cfg.in2Invert ? " inv" : "");
}

static void handleLine(LineReader& r) {
  r.buf[r.len] = 0;
  if (r.len == 0) return;
  int input = r.src == Source::In1 ? 1 : 2;
  if (r.overflow || !nmea_validate(r.buf)) {
    r.st.errors++;
    diag_record0183(input, r.buf, false);
    capture_0183(input, r.buf, false);
    return;
  }
  diag_record0183(input, r.buf, true);
  capture_0183(input, r.buf, true);
  r.st.count++;
  r.st.lastRx = millis();
  strlcpy(r.st.last, r.buf, sizeof(r.st.last));
  hub_publish0183(r.src, r.buf);
}

static void poll(LineReader& r) {
  int budget = 512;   // ne pas monopoliser la boucle
  while (budget-- > 0 && r.port.available()) {
    char c = (char)r.port.read();
    if (c == '\r') continue;
    if (c == '\n') {
      handleLine(r);
      r.len = 0;
      r.overflow = false;
      continue;
    }
    if (c == '$' || c == '!') {   // début de phrase : resynchronisation
      r.len = 0;
      r.overflow = false;
    }
    if (r.len < sizeof(r.buf) - 1) r.buf[r.len++] = c;
    else r.overflow = true;
  }
}

void in0183_loop() {
  poll(s_in1);
  if (BOARD_0183_INPUTS >= 2) poll(s_in2);
}

void out0183_write(int out, const char* line) {
  if (!BOARD_HAS_0183_OUT) return;
  HardwareSerial& port = (out == 1) ? Serial2 : Serial1;
  if (port.availableForWrite() < (int)strlen(line) + 2) return;   // sortie saturée : on perd la phrase
  port.print(line);
  port.print("\r\n");
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// ESP32-S3-DevKitC-1U sur la carte porteuse v1 : voir docs/carte-porteuse-v1.md §2

#define BOARD_NAME        "DevKitC-1U / carte porteuse v1"
#define BOARD_HW_VERSION  "carte v1"   // version matérielle annoncée sur le NMEA 2000

// Capacités
#define BOARD_0183_INPUTS     2   // IN #1 (UART1) et IN #2 (UART2), optocouplées
#define BOARD_HAS_0183_OUT    1   // OUT #1 (TX de l'UART2) et OUT #2 (TX de l'UART1)
#define BOARD_HAS_LEDS        1
#define BOARD_HAS_BTN_CONFIG  1
#define BOARD_HAS_I2C         1   // écran OLED optionnel, extension

// NMEA 2000 (TWAI)
#define PIN_CAN_TX        5
#define PIN_CAN_RX        4

// NMEA 0183
#define PIN_0183_IN1_RX   18         // UART1, AIS 38400
#define PIN_0183_OUT2_TX  17         // UART1, option 38400
#define PIN_0183_IN1_TX   PIN_0183_OUT2_TX
#define PIN_0183_IN1_DE   PIN_NONE   // pas de RS485
#define PIN_0183_IN2_RX   16         // UART2, instruments 4800
#define PIN_0183_OUT1_TX  15         // UART2, 4800
#define PIN_0183_IN2_TX   PIN_0183_OUT1_TX

// IHM
#define PIN_LED_WIFI      9
#define PIN_LED_0183      10
#define PIN_LED_N2K       11
#define PIN_LED_INTERNET  12
#define PIN_BTN_CONFIG    13   // SW1 ; appui de 10 s = configuration usine

// Écran optionnel / extension I2C
#define PIN_I2C_SDA       47
#define PIN_I2C_SCL       21

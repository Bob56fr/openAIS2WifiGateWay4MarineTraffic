// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Affectation des broches : voir docs/carte-porteuse-v1.md §2

// NMEA 2000 (TWAI)
#define PIN_CAN_TX        5
#define PIN_CAN_RX        4

// NMEA 0183
#define PIN_0183_IN1_RX   18   // UART1, AIS 38400
#define PIN_0183_OUT2_TX  17   // UART1, option 38400
#define PIN_0183_IN2_RX   16   // UART2, instruments 4800
#define PIN_0183_OUT1_TX  15   // UART2, 4800

// IHM
#define PIN_LED_WIFI      9
#define PIN_LED_0183      10
#define PIN_LED_N2K       11
#define PIN_LED_INTERNET  12
#define PIN_BTN_CONFIG    13

// Écran optionnel / extension I2C
#define PIN_I2C_SDA       47
#define PIN_I2C_SCL       21

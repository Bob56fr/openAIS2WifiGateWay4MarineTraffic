// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Waveshare ESP32-S3-POE-ETH-8DI-8DO. Brochage relevé dans la démo Arduino de Waveshare (2025-06) :
// À CONFIRMER sur le schéma de la révision de la carte avant usage sur un bateau.

#define BOARD_NAME        "Waveshare ESP32-S3-POE-ETH-8DI-8DO"
#define BOARD_HW_VERSION  "Waveshare 8DI-8DO"   // version matérielle annoncée sur le NMEA 2000

// Capacités utilisées par le firmware
#define BOARD_0183_INPUTS     1   // IN #1 = RS485 isolé (semi-duplex) ; second port 0183 au lot 4 (RS422 sur RXD/TXD)
#define BOARD_HAS_0183_OUT    0   // le RS485 reste en réception
#define BOARD_HAS_LEDS        0   // seulement une LED RGB adressable (GPIO38), pas encore utilisée
#define BOARD_HAS_BTN_CONFIG  0
#define BOARD_HAS_I2C         1   // bus interne, sort aussi sur le connecteur : écran OLED optionnel

// NMEA 2000 (TWAI, transceiver isolé)
#define PIN_CAN_TX        2
#define PIN_CAN_RX        3

// NMEA 0183 : RS485 isolé sur l'UART1
#define PIN_0183_IN1_RX   18
#define PIN_0183_IN1_TX   17         // jamais utilisé en émission (BOARD_HAS_0183_OUT = 0), ligne au repos
#define PIN_0183_IN1_DE   21         // sens du transceiver, piloté par l'UART en mode RS485 : à 0 hors émission
#define PIN_0183_IN2_RX   PIN_NONE
#define PIN_0183_IN2_TX   PIN_NONE
#define PIN_0183_OUT1_TX  PIN_NONE
#define PIN_0183_OUT2_TX  PIN_NONE

// IHM
#define PIN_LED_WIFI      PIN_NONE
#define PIN_LED_0183      PIN_NONE
#define PIN_LED_N2K       PIN_NONE
#define PIN_LED_INTERNET  PIN_NONE
#define PIN_BTN_CONFIG    PIN_NONE

// I2C interne : TCA9554 (sorties DO1-DO8) en 0x20, RTC PCF85063
#define PIN_I2C_SDA       42
#define PIN_I2C_SCL       41
#define I2C_ADDR_TCA9554  0x20

// Matériel de la carte pas encore utilisé par le firmware (lots suivants)
#define PIN_DI1           4    // DI1 à DI8 optocouplées : GPIO4 à GPIO11
#define PIN_DI_COUNT      8
#define PIN_BUZZER        46
#define PIN_LED_RGB       38
#define PIN_ETH_SCK       15   // Ethernet W5500 (SPI)
#define PIN_ETH_MISO      14
#define PIN_ETH_MOSI      13
#define PIN_ETH_CS        16
#define PIN_ETH_INT       12
#define PIN_ETH_RST       39
#define PIN_SD_CLK        48   // carte SD (SD_MMC 1 bit)
#define PIN_SD_CMD        47
#define PIN_SD_D0         45
// Libres sur bornes : GPIO43/44 (RXD/TXD, UART0 : journal série pour l'instant), GPIO1, GPIO0 (démarrage :
// jamais une entrée qui peut être à 0 à la mise sous tension)

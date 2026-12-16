// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <Arduino.h>

// Les logs sortent sur UART0 = port USB-UART de la DevKitC (port "UART"), et sont gardés en RAM
// (journal tournant de 32 Ko, voir logbuf.h) pour l'export de diagnostic.
// Le port USB natif reste réservé au flux NMEA.
void aisgw_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define LOG(fmt, ...) aisgw_log(fmt, ##__VA_ARGS__)

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once

// Entrées NMEA 0183 optocouplées : IN #1 sur UART1 (AIS), IN #2 sur UART2 (instruments)
void in0183_init();
void in0183_loop();

// Sorties NMEA 0183 : OUT #1 = UART2 TX (4800), OUT #2 = UART1 TX (38400)
// TODO : appelée par le routage inter-bus une fois les filtres définis
void out0183_write(int out, const char* line);

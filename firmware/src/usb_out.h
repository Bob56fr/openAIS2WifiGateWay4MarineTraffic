// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once

// Port USB natif de l'ESP32-S3 = port COM virtuel NMEA 0183 côté PC.
// TODO : second port COM (flux N2K brut au format Actisense) -> passer en mode TinyUSB (ARDUINO_USB_MODE=0).
void usb_init();
void usb_loop();
void usb_send(const char* line);

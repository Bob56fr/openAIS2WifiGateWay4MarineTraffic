// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <Arduino.h>

// Origine d'une phrase : sert au routage, aux filtres et aux garde-fous
enum class Source : uint8_t { In1, In2, N2K, Sim, Usb, Tcp };

// Point d'entrée unique de toutes les phrases NMEA 0183 (ligne sans CR/LF, somme de contrôle validée)
void hub_publish0183(Source src, const char* line);

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <time.h>

// Horloge sauvegardée PCF85063 (I2C interne). Wire doit être initialisé avant rtc_init().
// Au démarrage, l'heure de la RTC règle l'horloge système si elle est valide ; l'heure UTC du GPS
// la recale ensuite (rtc_set, appelé par ownship).
void rtc_init();
void rtc_set(time_t utc);
bool rtc_present();
const char* rtc_stateText();

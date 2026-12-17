// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <stdint.h>

// Buzzer de la carte (PWM 1 kHz, comme la démo Waveshare). Piloté par la tâche des alarmes (io.cpp), qui
// appelle buzzer_service() toutes les 10 ms : le buzzer ne dépend jamais de la boucle principale ni du réseau.
void buzzer_init();
void buzzer_beep(uint32_t ms);                    // bip de test ou de confirmation, depuis n'importe quelle tâche
void buzzer_service(uint32_t now, bool alarmOn);  // tâche des alarmes : motif d'alarme ou bip en cours

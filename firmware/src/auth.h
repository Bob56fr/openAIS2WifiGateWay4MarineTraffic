// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
#include <Arduino.h>

// Mot de passe de la console web. Seule l'empreinte PBKDF2-HMAC-SHA256 (sel aléatoire) est gardée en NVS.
// Sessions par jeton aléatoire dans un cookie (HttpOnly, SameSite=Strict), en RAM : perdues au redémarrage.
constexpr size_t AUTH_MIN_LEN = 8;

bool auth_hasPassword();
void auth_setPassword(const String& pw);   // met à jour g_cfg ; config_save() reste à faire par l'appelant
bool auth_check(const String& pw);         // compte les échecs (voir auth_lockedForMs)
uint32_t auth_lockedForMs();               // > 0 : trop d'échecs récents, essais refusés pendant ce délai

String auth_newSession();                  // jeton à mettre dans le cookie "sid"
bool auth_sessionValid(const String& cookieHeader);
void auth_endSession(const String& cookieHeader);
void auth_endAllSessions();

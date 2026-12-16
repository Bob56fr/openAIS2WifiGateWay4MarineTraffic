// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "auth.h"
#include <PBKDF2_HMACBuilder.h>
#include <SHA2Builder.h>
#include "config.h"
#include "log.h"

static constexpr uint32_t PBKDF2_ITERATIONS = 5000;       // ~0,1 s : bloque la boucle, mais seulement à la connexion
static constexpr int MAX_SESSIONS = 4;
static constexpr uint32_t SESSION_IDLE_MS = 12UL * 3600 * 1000;
static constexpr int FAILS_BEFORE_LOCK = 5;
static constexpr uint32_t LOCK_MS = 60000;

struct Session {
  char token[33] = "";
  uint32_t lastUse = 0;
};
static Session s_sessions[MAX_SESSIONS];
static int s_fails = 0;
static uint32_t s_lockUntil = 0;

static String randomHex(size_t bytes) {
  static const char* H = "0123456789abcdef";
  String s;
  for (size_t i = 0; i < bytes; i++) {
    uint8_t b = (uint8_t)esp_random();
    s += H[b >> 4];
    s += H[b & 15];
  }
  return s;
}

static String derive(const String& pw, const String& salt) {
  SHA256Builder sha;
  PBKDF2_HMACBuilder k(&sha);
  k.setPassword(pw);
  k.setSalt(salt);
  k.setIterations(PBKDF2_ITERATIONS);
  k.calculate();
  return k.toString();
}

// Comparaison en temps constant
static bool sameText(const String& a, const String& b) {
  if (a.length() != b.length()) return false;
  uint8_t d = 0;
  for (size_t i = 0; i < a.length(); i++) d |= (uint8_t)(a[i] ^ b[i]);
  return d == 0;
}

bool auth_hasPassword() { return !g_cfg.admHash.isEmpty() && !g_cfg.admSalt.isEmpty(); }

void auth_setPassword(const String& pw) {
  g_cfg.admSalt = randomHex(16);
  g_cfg.admHash = derive(pw, g_cfg.admSalt);
  auth_endAllSessions();
  LOG("Mot de passe de la console modifié");
}

uint32_t auth_lockedForMs() {
  if (!s_lockUntil) return 0;
  int32_t left = (int32_t)(s_lockUntil - millis());
  if (left <= 0) {
    s_lockUntil = 0;
    return 0;
  }
  return (uint32_t)left;
}

bool auth_check(const String& pw) {
  if (!auth_hasPassword() || auth_lockedForMs()) return false;
  if (sameText(derive(pw, g_cfg.admSalt), g_cfg.admHash)) {
    s_fails = 0;
    return true;
  }
  if (++s_fails >= FAILS_BEFORE_LOCK) {
    s_fails = 0;
    s_lockUntil = millis() + LOCK_MS;
    LOG("Console : %d mots de passe faux, connexions refusées pendant %lu s", FAILS_BEFORE_LOCK,
        (unsigned long)(LOCK_MS / 1000));
  }
  return false;
}

String auth_newSession() {
  int slot = 0;   // place libre, sinon la session la plus ancienne
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (!s_sessions[i].token[0]) {
      slot = i;
      break;
    }
    if (s_sessions[i].lastUse < s_sessions[slot].lastUse) slot = i;
  }
  String t = randomHex(16);
  strlcpy(s_sessions[slot].token, t.c_str(), sizeof(s_sessions[slot].token));
  s_sessions[slot].lastUse = millis();
  return t;
}

static String cookieValue(const String& header, const char* name) {
  String key = String(name) + "=";
  int from = 0;
  while (from < (int)header.length()) {
    while (from < (int)header.length() && (header[from] == ' ' || header[from] == ';')) from++;
    int end = header.indexOf(';', from);
    if (end < 0) end = header.length();
    if (header.substring(from, from + key.length()) == key) return header.substring(from + key.length(), end);
    from = end + 1;
  }
  return "";
}

static Session* find(const String& cookieHeader) {
  String t = cookieValue(cookieHeader, "sid");
  if (t.length() != 32) return nullptr;
  for (auto& s : s_sessions) {
    if (!s.token[0]) continue;
    if (millis() - s.lastUse > SESSION_IDLE_MS) {
      s.token[0] = 0;
      continue;
    }
    if (sameText(t, String(s.token))) return &s;
  }
  return nullptr;
}

bool auth_sessionValid(const String& cookieHeader) {
  Session* s = find(cookieHeader);
  if (!s) return false;
  s->lastUse = millis();
  return true;
}

void auth_endSession(const String& cookieHeader) {
  Session* s = find(cookieHeader);
  if (s) s->token[0] = 0;
}

void auth_endAllSessions() {
  for (auto& s : s_sessions) s.token[0] = 0;
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "notify.h"
#include <stdarg.h>
#include "log.h"

static Notification s_list[NOTIFY_MAX];   // tampon circulaire
static int s_next = 0;
static uint32_t s_nextId = 1;

void notify(NotifyLevel level, const char* key, const char* fmt, ...) {
  char text[sizeof(Notification::text)];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);
  uint32_t now = millis();

  for (auto& n : s_list) {
    if (n.id && !n.acked && strcmp(n.key, key) == 0) {   // sujet déjà signalé et non lu
      strlcpy(n.text, text, sizeof(n.text));
      n.lastMs = now;
      if (n.count < 0xFFFF) n.count++;
      if (level > n.level) n.level = level;
      return;
    }
  }

  Notification& n = s_list[s_next];
  s_next = (s_next + 1) % NOTIFY_MAX;
  n = Notification();
  n.id = s_nextId++;
  n.level = level;
  strlcpy(n.key, key, sizeof(n.key));
  strlcpy(n.text, text, sizeof(n.text));
  n.firstMs = n.lastMs = now;
  n.count = 1;
  LOG("Notification [%s] %s", notify_levelText(level), text);
}

int notify_unacked() {
  int c = 0;
  for (auto& n : s_list) c += (n.id && !n.acked);
  return c;
}

const Notification* notify_latestUnacked() {
  const Notification* best = nullptr;
  for (auto& n : s_list)
    if (n.id && !n.acked && (!best || n.id > best->id)) best = &n;
  return best;
}

void notify_ackAll() {
  for (auto& n : s_list) n.acked = true;
}

const Notification* notify_get(int indexFromNewest) {
  if (indexFromNewest < 0 || indexFromNewest >= NOTIFY_MAX) return nullptr;
  const Notification& n = s_list[(s_next - 1 - indexFromNewest + 2 * NOTIFY_MAX) % NOTIFY_MAX];
  return n.id ? &n : nullptr;
}

const char* notify_levelText(NotifyLevel l) {
  switch (l) {
    case NotifyLevel::Error: return "erreur";
    case NotifyLevel::Warning: return "alerte";
    default: return "info";
  }
}

uint32_t notify_lastId() { return s_nextId - 1; }

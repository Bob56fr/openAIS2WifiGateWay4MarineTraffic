// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "pgn_inventory.h"

#include <N2kMsg.h>

#include "notify.h"
#include "pgn_db.h"

// Après ce délai, l'apparition d'un PGN encore jamais vu signale probablement un nouvel équipement
static constexpr uint32_t LEARNING_MS = 120000;

static PgnEntry s_inv[PGN_INV_MAX];
static int s_count = 0;
static bool s_fullNotified = false;

static PgnEntry* find(uint32_t pgn) {
  for (int i = 0; i < s_count; i++)
    if (s_inv[i].pgn == pgn) return &s_inv[i];
  return nullptr;
}

uint8_t inv_firstSource(const PgnEntry& e) {
  for (int i = 0; i < 256; i++)
    if (e.sources[i >> 5] & (1u << (i & 31))) return (uint8_t)i;
  return 0xFF;
}

static void notifyNew(const PgnEntry& e, uint8_t src) {
  char key[24];
  snprintf(key, sizeof(key), "pgn:%lu", (unsigned long)e.pgn);
  switch (e.status) {
    case PgnStatus::Unknown:
      notify(NotifyLevel::Warning, key, "PGN inconnu %lu recu de la source %u (%u octets). Voir l'inventaire.",
             (unsigned long)e.pgn, src, e.lastLen);
      break;
    case PgnStatus::Proprietary: {
      const char* m = mfr_name(e.mfrCode);
      notify(NotifyLevel::Info, key, "PGN proprietaire %lu de la source %u, fabricant %s (code %u)",
             (unsigned long)e.pgn, src, m ? m : "inconnu", e.mfrCode);
      break;
    }
    default:
      if (millis() > LEARNING_MS) {
        const char* n = pgn_name(e.pgn);
        notify(NotifyLevel::Info, key, "Nouveau PGN %lu (%s) depuis la source %u : equipement ajoute ou rallume ?",
               (unsigned long)e.pgn, n ? n : "?", src);
      }
      break;
  }
}

void inv_record(const tN2kMsg& msg, bool handled) {
  uint32_t pgn = msg.PGN;
  PgnEntry* e = find(pgn);
  bool isNew = false;
  if (!e) {
    if (s_count >= PGN_INV_MAX) {
      if (!s_fullNotified) {
        s_fullNotified = true;
        notify(NotifyLevel::Warning, "inv:full", "Inventaire PGN plein (%d) : les nouveaux PGN ne sont plus suivis",
               PGN_INV_MAX);
      }
      return;
    }
    e = &s_inv[s_count++];
    *e = PgnEntry();
    e->pgn = pgn;
    e->firstMs = millis();
    if (handled) e->status = PgnStatus::Handled;
    else if (pgn_isProprietary(pgn)) e->status = PgnStatus::Proprietary;
    else if (pgn_name(pgn)) e->status = PgnStatus::Known;
    else e->status = PgnStatus::Unknown;
    // Message propriétaire : 11 bits de code fabricant en tête du message
    if (e->status == PgnStatus::Proprietary && msg.DataLen >= 2)
      e->mfrCode = (uint16_t)((msg.Data[0] | (msg.Data[1] << 8)) & 0x7FF);
    isNew = true;
  }
  e->count++;
  e->lastMs = millis();
  e->sources[msg.Source >> 5] |= 1u << (msg.Source & 31);
  e->lastLen = (uint8_t)(msg.DataLen > 255 ? 255 : msg.DataLen);
  memcpy(e->lastData, msg.Data, msg.DataLen < 16 ? msg.DataLen : 16);
  if (isNew) notifyNew(*e, msg.Source);
}

void inv_aisFailed(uint32_t pgn, uint8_t source, int len) {
  char key[24];
  snprintf(key, sizeof(key), "ais:%lu", (unsigned long)pgn);
  notify(NotifyLevel::Warning, key, "PGN AIS %lu non convertible (source %u, %d octets)", (unsigned long)pgn,
         source, len);
}

int inv_count() { return s_count; }
const PgnEntry* inv_get(int i) { return (i >= 0 && i < s_count) ? &s_inv[i] : nullptr; }

const char* inv_statusText(PgnStatus s) {
  switch (s) {
    case PgnStatus::Handled: return "exploite";
    case PgnStatus::Known: return "connu";
    case PgnStatus::Proprietary: return "proprietaire";
    default: return "INCONNU";
  }
}

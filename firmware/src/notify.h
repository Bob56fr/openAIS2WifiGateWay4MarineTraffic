// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Notifications : événements à porter à l'attention de l'utilisateur.
// Consultables dans la console web (section Notifications, /api/notifications) ;
// l'écran, s'il est présent, se réveille et invite à ouvrir la console.
// Conservées en RAM uniquement (pas d'usure de la flash) : perdues au redémarrage.

#include <Arduino.h>

enum class NotifyLevel : uint8_t { Info, Warning, Error };

struct Notification {
  uint32_t id = 0;            // 0 = case vide
  NotifyLevel level = NotifyLevel::Info;
  char key[24] = "";          // même clé = même sujet : mise à jour au lieu d'un doublon
  char text[112] = "";
  uint32_t firstMs = 0;
  uint32_t lastMs = 0;
  uint16_t count = 0;
  bool acked = false;
};

constexpr int NOTIFY_MAX = 24;

// key : identifiant du sujet (ex. "pgn:130820", "wifi"). Si une notification non lue porte déjà cette clé,
// elle est mise à jour (texte, compteur, heure) au lieu d'en créer une nouvelle.
void notify(NotifyLevel level, const char* key, const char* fmt, ...) __attribute__((format(printf, 3, 4)));

int notify_unacked();                   // nombre de notifications non lues
const Notification* notify_latestUnacked();
void notify_ackAll();
// Parcours du plus récent au plus ancien ; renvoie nullptr à la fin
const Notification* notify_get(int indexFromNewest);
const char* notify_levelText(NotifyLevel l);
uint32_t notify_lastId();               // augmente à chaque nouvelle notification (pas aux mises à jour)

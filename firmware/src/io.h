// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Entrées DI1-DI8, sorties DO1-DO8 (TCA9554) et alarmes sur contacts secs (lot 2).
// Une tâche dédiée sur le cœur 1, plus prioritaire que la boucle principale et surveillée par le chien de garde,
// lit les entrées toutes les 10 ms, fait tourner les alarmes (lib/alarm), commande le buzzer et les sorties.
// Elle ne dépend ni du réseau, ni de la console, ni de la carte SD. La boucle principale ne fait que relayer
// ses événements (journal, notifications de la console ; téléphones aux lots 6 et 7).
#include <Arduino.h>
#include <AlarmLogic.h>
#include "config.h"

constexpr int IO_FAULT_INDEX = IO_INPUTS;    // alarme interne : défaut des sorties (TCA9554 muet)
constexpr int IO_ALARMS = IO_INPUTS + 1;

bool io_earlyInit();     // tout au début de setup() : sorties forcées inactives ; false = TCA9554 muet
void io_start();         // entrées et tâche temps réel
void io_loop();          // boucle principale : événements -> journal et notifications
void io_applyConfig();   // g_cfg.io modifiée : prise en compte sans redémarrage
void io_ackAll();        // acquittement (console, bouton BOOT)
void io_setArmed(bool armed);
void io_testOutput(int index, uint32_t ms);   // impulsion sur DO(index+1)

struct IoSnapshot {
  uint8_t closed = 0;        // contacts fermés (bit 0 = DI1), après anti-rebond
  uint8_t active = 0;        // contacts en position de défaut (après logique NO / NF)
  uint8_t outputs = 0;       // sorties commandées
  bool outputsOk = false;    // TCA9554 relu conforme
  uint32_t outputErrors = 0;
  bool armed = false;
  alarms::State state[IO_ALARMS] = {};
  uint16_t cycles[IO_INPUTS] = {};
  int sounding = 0;          // alarmes qui sonnent
};
void io_snapshot(IoSnapshot& s);
bool io_anySounding();
String io_alarmName(int index);   // nom de l'entrée ("DI3 Cale") ou de l'alarme interne
String io_statusJson();

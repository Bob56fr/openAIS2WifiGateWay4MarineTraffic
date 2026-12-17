// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
// Tests PC de la logique des alarmes (lib/alarm) : anti-rebond, logique NO/NF, temporisation,
// acquittement, rappel, compteur de cycles, armement, bouton d'acquittement, motif du buzzer.
// Affiche une ligne par vérification ; code retour 0 si tout est bon.
#include <stdio.h>

#include "AlarmLogic.h"

using namespace alarms;

static int g_ok = 0, g_fail = 0;

static void check(bool cond, const char* what) {
  if (cond) {
    g_ok++;
    printf("OK    %s\n", what);
  } else {
    g_fail++;
    printf("ECHEC %s\n", what);
  }
}

// Fait tourner une entrée par pas de 10 ms (comme la tâche du module) et renvoie le dernier événement
// différent de None
struct Bench {
  DryInput in;
  InputConfig cfg;
  uint32_t now = 1000;
  bool armed = false;
  uint32_t reminderMs = 0;
  bool ackPressed = false;
  Event last = Event::None;
  int raised = 0;
  Event run(bool closed, uint32_t ms) {
    Event seen = Event::None;
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      Event e = in.update(cfg, closed, armed, now, reminderMs, &ackPressed);
      if (e != Event::None) {
        seen = last = e;
        if (e == Event::Raised || e == Event::Reminder) raised++;
      }
    }
    return seen;
  }
  State st() const { return in.machine().state(); }
};

static void testDebounce() {
  Debouncer d(50);
  uint32_t t = 0;
  check(d.update(false, t) == false, "anti-rebond : première lecture prise telle quelle");
  // rebonds : fermé 20 ms, ouvert 20 ms, fermé 20 ms -> rien
  for (int i = 0; i < 2; i++) d.update(true, t += 10);
  for (int i = 0; i < 2; i++) d.update(false, t += 10);
  for (int i = 0; i < 2; i++) d.update(true, t += 10);
  check(d.value() == false, "anti-rebond : rebonds de 20 ms ignorés");
  for (int i = 0; i < 6; i++) d.update(true, t += 10);
  check(d.value() == true, "anti-rebond : contact stable 50 ms retenu");
}

static void testNormallyOpen() {
  Bench b;
  b.cfg.role = (uint8_t)Role::Alarm;
  b.cfg.normallyClosed = false;
  b.cfg.delayS = 5;
  b.run(false, 1000);
  check(b.st() == State::Normal, "NO : contact ouvert = normal");
  b.run(true, 3000);
  check(b.st() == State::Pending, "NO : contact fermé 3 s, temporisation de 5 s en cours");
  b.run(false, 1000);
  check(b.st() == State::Normal, "NO : défaut disparu pendant la temporisation = pas d'alarme");
  check(b.raised == 0, "NO : aucune alarme levée");
  b.run(true, 5200);
  check(b.st() == State::Alarm && b.raised == 1, "NO : contact fermé plus de 5 s = alarme");
}

static void testNormallyClosed() {
  Bench b;
  b.cfg.role = (uint8_t)Role::Alarm;
  b.cfg.normallyClosed = true;
  b.cfg.delayS = 0;
  b.run(true, 1000);
  check(b.st() == State::Normal, "NF : contact fermé = normal");
  b.run(false, 100);   // fil coupé
  check(b.st() == State::Alarm, "NF : contact ouvert (fil coupé) = alarme immédiate");
}

static void testLatchAndAck() {
  Bench b;
  b.cfg.role = (uint8_t)Role::Alarm;
  b.cfg.delayS = 0;
  b.run(false, 500);
  b.run(true, 500);
  check(b.st() == State::Alarm, "verrouillage : alarme levée");
  b.run(false, 2000);
  check(b.st() == State::Cleared && b.in.machine().sounding(),
        "verrouillage : défaut disparu, l'alarme sonne jusqu'à l'acquittement");
  check(b.in.ack(b.now) == Event::Acked && b.st() == State::Normal,
        "verrouillage : acquittement d'une alarme retombée = retour au normal");

  b.run(true, 500);
  check(b.st() == State::Alarm, "acquittement : nouvelle alarme");
  b.in.ack(b.now);
  check(b.st() == State::Acked && !b.in.machine().sounding(), "acquittement : défaut présent, silence");
  check(b.run(false, 500) == Event::BackToNormal && b.st() == State::Normal,
        "acquittement : défaut disparu = retour à la normale");
}

static void testReminder() {
  Bench b;
  b.cfg.role = (uint8_t)Role::Alarm;
  b.reminderMs = 60000;
  b.run(true, 500);
  b.in.ack(b.now);
  b.run(true, 59000);
  check(b.st() == State::Acked, "rappel : silence pendant le délai");
  check(b.run(true, 2000) == Event::Reminder && b.st() == State::Alarm,
        "rappel : le défaut dure, l'alarme sonne de nouveau");
  Bench c;
  c.cfg.role = (uint8_t)Role::Alarm;
  c.reminderMs = 0;
  c.run(true, 500);
  c.in.ack(c.now);
  c.run(true, 600000);
  check(c.st() == State::Acked, "rappel désactivé (0) : reste acquittée");
}

static void testCounter() {
  Bench b;
  b.cfg.role = (uint8_t)Role::Counter;
  b.cfg.maxPerHour = 4;
  b.run(false, 1000);
  for (int i = 0; i < 4; i++) {   // 4 cycles de pompe : 20 s en marche, 5 min à l'arrêt
    b.run(true, 20000);
    b.run(false, 300000);
  }
  check(b.in.cycles(b.now) == 4 && b.st() == State::Normal, "compteur : 4 cycles par heure = normal");
  b.run(true, 20000);
  check(b.in.cycles(b.now) == 5 && b.st() == State::Alarm, "compteur : 5e cycle dans l'heure = alarme");
  b.in.ack(b.now);
  b.run(false, 3600000);
  check(b.in.cycles(b.now) == 0 && b.st() == State::Normal, "compteur : une heure plus tard, compteur à zéro");
}

static void testArmed() {
  Bench b;
  b.cfg.role = (uint8_t)Role::Armed;
  b.cfg.normallyClosed = true;
  b.cfg.delayS = 10;
  b.armed = false;
  b.run(false, 20000);   // descente ouverte, surveillance désarmée
  check(b.st() == State::Normal, "intrusion : désarmée, porte ouverte = rien");
  b.run(true, 1000);
  b.armed = true;
  b.run(true, 5000);
  check(b.st() == State::Normal, "intrusion : armée, porte fermée = normal");
  b.run(false, 5000);
  check(b.st() == State::Pending, "intrusion : porte ouverte, délai d'entrée de 10 s");
  b.armed = false;
  b.run(false, 100);
  check(b.st() == State::Normal && b.raised == 0, "intrusion : désarmée pendant le délai = pas d'alarme");
  b.armed = true;
  b.run(false, 10100);
  check(b.st() == State::Alarm, "intrusion : armée, porte ouverte plus de 10 s = alarme");
  b.armed = false;
  check(b.run(false, 100) == Event::BackToNormal, "intrusion : désarmer arrête l'alarme");
}

static void testAckButton() {
  Bench b;
  b.cfg.role = (uint8_t)Role::AckButton;
  b.run(true, 1000);   // bouton déjà appuyé au démarrage : pas un appui
  check(!b.ackPressed, "bouton : appuyé au démarrage = ignoré");
  b.run(false, 500);
  b.run(true, 100);
  check(b.ackPressed && b.st() == State::Normal, "bouton : appui = demande d'acquittement, jamais d'alarme");
}

static void testOff() {
  Bench b;
  b.cfg.role = (uint8_t)Role::Off;
  b.run(true, 10000);
  check(b.st() == State::Normal && b.raised == 0, "entrée désactivée : jamais d'alarme");
}

static void testWrap() {
  AlarmMachine m;
  uint32_t t = 0xFFFFF000u;   // millis() proche du passage par zéro
  m.update(true, t, 10000, 0);
  m.update(true, t + 5000, 10000, 0);
  check(m.state() == State::Pending, "passage de millis() par zéro : temporisation en cours");
  check(m.update(true, t + 10000, 10000, 0) == Event::Raised, "passage de millis() par zéro : alarme à l'heure");
}

static void testBuzzer() {
  check(buzzerPattern(100, true, false) && !buzzerPattern(600, true, false), "buzzer : urgent 0,5 s sur 1 s");
  int beeps = 0;
  bool prev = false;
  for (uint32_t t = 0; t < 30000; t += 5) {
    bool on = buzzerPattern(t, false, true);
    if (on && !prev) beeps++;
    prev = on;
  }
  check(beeps == 3, "buzzer : avertissement, 3 bips toutes les 30 s");
  check(!buzzerPattern(100, false, false), "buzzer : rien à signaler = silence");
}

int main() {
  testDebounce();
  testNormallyOpen();
  testNormallyClosed();
  testLatchAndAck();
  testReminder();
  testCounter();
  testArmed();
  testAckButton();
  testOff();
  testWrap();
  testBuzzer();
  printf("\n%d/%d vérifications OK (alarmes)\n", g_ok, g_ok + g_fail);
  return g_fail ? 1 : 0;
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Logique des alarmes, sans matériel (testée sur PC : test/host/test_alarm.cpp).
// Contacts secs : anti-rebond, logique normalement ouvert / fermé, temporisation, compteur de cycles.
// Machine d'états commune à toutes les alarmes (contacts secs, défauts, plus tard mouillage) :
//   Normal -> Attente (temporisation) -> Alarme (sonne) -> Acquittée (condition encore là, silence)
//   Une alarme sonne jusqu'à l'acquittement, même si sa condition disparaît (état « Retombée »).
//   Acquittée et condition toujours là : elle sonne de nouveau après le délai de rappel.
// Les temps sont en millisecondes (millis(), qui repasse par zéro au bout de 49 jours : comparaisons par
// différence).
#include <stdint.h>

namespace alarms {

// --- Anti-rebond : une nouvelle valeur n'est retenue qu'après stableMs sans changement --------------
class Debouncer {
 public:
  explicit Debouncer(uint32_t stableMs = 50) : stableMs_(stableMs) {}
  bool update(bool raw, uint32_t now);
  bool value() const { return stable_; }

 private:
  uint32_t stableMs_;
  bool init_ = false, stable_ = false, last_ = false;
  uint32_t since_ = 0;
};

// --- Compteur d'activations sur une fenêtre glissante (pompe de cale : cycles par heure) ------------
class CycleCounter {
 public:
  static constexpr int CAPACITY = 64;
  void add(uint32_t now);
  int count(uint32_t now, uint32_t windowMs) const;
  void clear() { n_ = 0; }

 private:
  uint32_t t_[CAPACITY] = {};
  int head_ = 0, n_ = 0;
};

// --- Machine d'états d'une alarme --------------------------------------------------------------------
enum class State : uint8_t { Normal, Pending, Alarm, Cleared, Acked };
enum class Event : uint8_t { None, Raised, Reminder, ClearedUnacked, Acked, BackToNormal };
enum class Priority : uint8_t { Urgent = 0, Warning = 1 };

const char* stateText(State s);
const char* eventText(Event e);

class AlarmMachine {
 public:
  // condition : défaut présent ; delayMs : temporisation avant l'alarme ; reminderMs : rappel après un
  // acquittement si le défaut dure (0 = jamais)
  Event update(bool condition, uint32_t now, uint32_t delayMs, uint32_t reminderMs);
  Event ack(uint32_t now);
  void reset() { state_ = State::Normal; }
  State state() const { return state_; }
  bool sounding() const { return state_ == State::Alarm || state_ == State::Cleared; }
  uint32_t since() const { return since_; }   // début de l'état courant

 private:
  State state_ = State::Normal;
  uint32_t since_ = 0;
};

// --- Entrée sur contact sec ---------------------------------------------------------------------------
enum class Role : uint8_t {
  Off = 0,         // entrée ignorée
  Alarm = 1,       // alarme permanente (cale, fumée, gaz…)
  Armed = 2,       // alarme seulement quand la surveillance est armée (intrusion)
  Counter = 3,     // compteur de cycles : alarme au-delà de maxPerHour activations par heure
  AckButton = 4,   // bouton d'acquittement
};
constexpr int ROLE_COUNT = 5;

struct InputConfig {
  uint8_t role = 0;          // Role
  bool normallyClosed = false;   // true : le défaut est le contact OUVERT (fil coupé = alarme)
  uint16_t delayS = 0;       // temporisation, secondes
  uint8_t priority = 0;      // Priority
  uint8_t outputs = 0;       // sorties DO activées pendant l'alarme (bit 0 = DO1)
  uint8_t maxPerHour = 4;    // rôle Counter
};

class DryInput {
 public:
  // closed : contact fermé (lecture brute, avant anti-rebond) ; armed : surveillance armée.
  // ackPressed : mis à true sur l'appui d'un bouton d'acquittement.
  Event update(const InputConfig& c, bool closed, bool armed, uint32_t now, uint32_t reminderMs,
               bool* ackPressed);
  Event ack(uint32_t now) { return m_.ack(now); }
  bool closed() const { return deb_.value(); }
  bool active() const { return active_; }        // contact en position de défaut (après logique NO/NF)
  int cycles(uint32_t now) const { return cyc_.count(now, 3600000UL); }
  const AlarmMachine& machine() const { return m_; }

 private:
  Debouncer deb_;
  CycleCounter cyc_;
  AlarmMachine m_;
  bool active_ = false;
  bool wasActive_ = false;
  bool started_ = false;
};

// --- Signalisation ------------------------------------------------------------------------------------
// Motif du buzzer : urgent = 0,5 s sur 1 s ; avertissement = 3 bips courts toutes les 30 s
bool buzzerPattern(uint32_t now, bool urgent, bool warning);

}  // namespace alarms

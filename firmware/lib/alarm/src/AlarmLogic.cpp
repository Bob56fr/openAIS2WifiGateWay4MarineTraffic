// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "AlarmLogic.h"

namespace alarms {

bool Debouncer::update(bool raw, uint32_t now) {
  if (!init_) {   // première lecture : prise telle quelle
    init_ = true;
    stable_ = last_ = raw;
    since_ = now;
    return stable_;
  }
  if (raw != last_) {
    last_ = raw;
    since_ = now;
  } else if (raw != stable_ && now - since_ >= stableMs_) {
    stable_ = raw;
  }
  return stable_;
}

void CycleCounter::add(uint32_t now) {
  t_[head_] = now;
  head_ = (head_ + 1) % CAPACITY;
  if (n_ < CAPACITY) n_++;
}

int CycleCounter::count(uint32_t now, uint32_t windowMs) const {
  int c = 0;
  for (int i = 0; i < n_; i++) {
    int k = (head_ - 1 - i + CAPACITY) % CAPACITY;   // du plus récent au plus ancien
    if (now - t_[k] > windowMs) break;
    c++;
  }
  return c;
}

const char* stateText(State s) {
  switch (s) {
    case State::Normal: return "normal";
    case State::Pending: return "temporisation";
    case State::Alarm: return "ALARME";
    case State::Cleared: return "retombee, a acquitter";
    case State::Acked: return "acquittee";
  }
  return "?";
}

const char* eventText(Event e) {
  switch (e) {
    case Event::None: return "";
    case Event::Raised: return "alarme";
    case Event::Reminder: return "rappel";
    case Event::ClearedUnacked: return "defaut disparu, a acquitter";
    case Event::Acked: return "acquittee";
    case Event::BackToNormal: return "retour a la normale";
  }
  return "?";
}

Event AlarmMachine::update(bool cond, uint32_t now, uint32_t delayMs, uint32_t reminderMs) {
  auto go = [&](State s) {
    state_ = s;
    since_ = now;
  };
  switch (state_) {
    case State::Normal:
      if (!cond) return Event::None;
      if (delayMs == 0) {
        go(State::Alarm);
        return Event::Raised;
      }
      go(State::Pending);
      return Event::None;
    case State::Pending:
      if (!cond) {
        go(State::Normal);
        return Event::None;
      }
      if (now - since_ >= delayMs) {
        go(State::Alarm);
        return Event::Raised;
      }
      return Event::None;
    case State::Alarm:
      if (!cond) {
        go(State::Cleared);
        return Event::ClearedUnacked;
      }
      return Event::None;
    case State::Cleared:   // le défaut revient avant l'acquittement : l'alarme sonne toujours
      if (cond) go(State::Alarm);
      return Event::None;
    case State::Acked:
      if (!cond) {
        go(State::Normal);
        return Event::BackToNormal;
      }
      if (reminderMs && now - since_ >= reminderMs) {
        go(State::Alarm);
        return Event::Reminder;
      }
      return Event::None;
  }
  return Event::None;
}

Event AlarmMachine::ack(uint32_t now) {
  if (state_ == State::Alarm) {
    state_ = State::Acked;
    since_ = now;
    return Event::Acked;
  }
  if (state_ == State::Cleared) {
    state_ = State::Normal;
    since_ = now;
    return Event::Acked;
  }
  return Event::None;
}

Event DryInput::update(const InputConfig& c, bool rawClosed, bool armed, uint32_t now, uint32_t reminderMs,
                       bool* ackPressed) {
  bool closed = deb_.update(rawClosed, now);
  bool active = c.normallyClosed ? !closed : closed;
  if (!started_) {   // pas de front au démarrage : un contact déjà actif n'est pas un « appui »
    started_ = true;
    wasActive_ = active;
  }
  bool rising = active && !wasActive_;
  wasActive_ = active;
  active_ = active;

  bool cond = false;
  switch ((Role)c.role) {
    case Role::Alarm:
      cond = active;
      break;
    case Role::Armed:
      if (!armed) {   // désarmer arrête aussi une alarme d'intrusion en cours
        bool was = m_.state() != State::Normal;
        m_.reset();
        return was ? Event::BackToNormal : Event::None;
      }
      cond = active;
      break;
    case Role::Counter:
      if (rising) cyc_.add(now);
      cond = cyc_.count(now, 3600000UL) > c.maxPerHour;
      break;
    case Role::AckButton:
      if (rising && ackPressed) *ackPressed = true;
      m_.reset();
      return Event::None;
    default:   // Off ou valeur inconnue
      m_.reset();
      cyc_.clear();
      return Event::None;
  }
  return m_.update(cond, now, (uint32_t)c.delayS * 1000UL, reminderMs);
}

bool buzzerPattern(uint32_t now, bool urgent, bool warning) {
  if (urgent) return (now % 1000) < 500;
  if (warning) {
    uint32_t t = now % 30000;
    return t < 750 && (t / 125) % 2 == 0;
  }
  return false;
}

}  // namespace alarms

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "io.h"
#include <Wire.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "buzzer.h"
#include "i2c_bus.h"
#include "log.h"
#include "notify.h"
#include "pins.h"

using namespace alarms;

// TCA9554 (fiche technique TI) : 0x01 registre de sortie, 0x03 configuration (bit à 0 = broche en sortie).
// À la mise sous tension toutes ses broches sont des entrées tirées vers le haut : l'état des DO avant
// io_earlyInit() dépend du schéma de la carte (à mesurer, voir firmware/README.md).
static constexpr uint8_t TCA_OUTPUT = 0x01;
static constexpr uint8_t TCA_CONFIG = 0x03;
static constexpr uint32_t TICK_MS = 10;
static constexpr uint32_t OUTPUT_CHECK_MS = 1000;
static constexpr int OUTPUT_FAULT_AFTER = 3;   // échecs consécutifs avant l'alarme « sorties »

struct IoEvent {
  uint8_t index;
  Event event;
};

static const int s_diPins[DI_COUNT] = PIN_DI_LIST;
static_assert(DI_COUNT == IO_INPUTS && DO_COUNT == 8, "8 entrées et 8 sorties");

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static IoConfig s_pending;              // réglages envoyés par la boucle principale
static volatile bool s_pendingNew = false;
static volatile bool s_ackRequest = false;
static volatile bool s_armed = false;
static uint32_t s_testUntil[DO_COUNT];  // impulsions de test (protégées par s_mux)
static IoSnapshot s_snap;               // dernier état publié (protégé par s_mux)
static QueueHandle_t s_events = nullptr;
static TaskHandle_t s_task = nullptr;

// --- État propre à la tâche ---------------------------------------------------------------------------
static IoConfig s_cfg;
static DryInput s_in[IO_INPUTS];
static AlarmMachine s_fault;
static uint8_t s_written = 0xFF;        // dernières sorties écrites (0xFF + s_mustCheck : jamais écrites)
static bool s_outputsOk = false;
static int s_failures = 0;
static uint32_t s_errors = 0;
static uint32_t s_lastCheck = 0;

static uint8_t toBits(uint8_t outputs) { return DO_ACTIVE_BIT ? outputs : (uint8_t)~outputs; }

static bool tcaWrite(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(I2C_ADDR_TCA9554);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

static bool tcaRead(uint8_t reg, uint8_t& v) {
  Wire.beginTransmission(I2C_ADDR_TCA9554);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)I2C_ADDR_TCA9554, (uint8_t)1) != 1) return false;
  v = Wire.read();
  return true;
}

// Écrit les sorties puis les relit : un TCA9554 redémarré (parasite, chute de tension) revient en entrées,
// il est reconfiguré à la vérification suivante. Sortie d'abord, configuration ensuite : jamais d'impulsion.
static bool writeOutputs(uint8_t outputs) {
  I2cLock lock(20);
  if (!lock.ok()) return false;   // bus occupé : nouvel essai au tour suivant
  uint8_t bits = toBits(outputs), out = 0, cfg = 0xFF;
  bool ok = tcaWrite(TCA_OUTPUT, bits) && tcaWrite(TCA_CONFIG, 0x00) && tcaRead(TCA_OUTPUT, out) &&
            tcaRead(TCA_CONFIG, cfg) && out == bits && cfg == 0x00;
  return ok;
}

static void post(int index, Event e) {
  if (e == Event::None || !s_events) return;
  IoEvent ev{(uint8_t)index, e};
  xQueueSend(s_events, &ev, 0);   // file pleine : l'événement est perdu, pas l'alarme
}

static void serviceOutputs(uint32_t now, uint8_t wanted) {
  if (!BOARD_HAS_DO) return;
  if (wanted == s_written && now - s_lastCheck < OUTPUT_CHECK_MS) return;
  s_lastCheck = now;
  if (writeOutputs(wanted)) {
    s_written = wanted;
    s_outputsOk = true;
    s_failures = 0;
  } else {
    s_outputsOk = false;
    s_errors++;
    if (s_failures < 1000) s_failures++;
  }
}

static void ioTask(void*) {
  esp_task_wdt_add(nullptr);   // chien de garde : redémarrage si la tâche reste bloquée 5 s
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(TICK_MS));
    esp_task_wdt_reset();
    uint32_t now = millis();

    if (s_pendingNew) {
      portENTER_CRITICAL(&s_mux);
      s_cfg = s_pending;
      s_pendingNew = false;
      portEXIT_CRITICAL(&s_mux);
    }
    bool armed = s_armed;
    uint32_t reminderMs = (uint32_t)s_cfg.reminderMin * 60000UL;

    bool ack = false;
    for (int i = 0; i < IO_INPUTS; i++) {
      bool closed = digitalRead(s_diPins[i]) == DI_CLOSED_LEVEL;
      post(i, s_in[i].update(s_cfg.in[i], closed, armed, now, reminderMs, &ack));
    }
    post(IO_FAULT_INDEX, s_fault.update(BOARD_HAS_DO && s_failures >= OUTPUT_FAULT_AFTER, now, 0, reminderMs));

    if (s_ackRequest) {
      s_ackRequest = false;
      ack = true;
    }
    if (ack) {
      for (int i = 0; i < IO_INPUTS; i++) post(i, s_in[i].ack(now));
      post(IO_FAULT_INDEX, s_fault.ack(now));
    }

    // Sorties demandées par les alarmes qui sonnent, et signalisation
    uint8_t wanted = 0;
    bool urgent = false, warning = false;
    int sounding = 0;
    for (int i = 0; i < IO_INPUTS; i++) {
      if (!s_in[i].machine().sounding()) continue;
      sounding++;
      wanted |= s_cfg.in[i].outputs;
      if (s_cfg.in[i].priority == (uint8_t)Priority::Warning) warning = true;
      else urgent = true;
    }
    if (s_fault.sounding()) {
      sounding++;
      urgent = true;
    }
    portENTER_CRITICAL(&s_mux);
    for (int i = 0; i < DO_COUNT; i++)
      if (s_testUntil[i]) {
        if ((int32_t)(now - s_testUntil[i]) >= 0) s_testUntil[i] = 0;
        else wanted |= 1 << i;
      }
    portEXIT_CRITICAL(&s_mux);

    serviceOutputs(now, wanted);
    buzzer_service(now, buzzerPattern(now, urgent, warning));

    IoSnapshot s;
    for (int i = 0; i < IO_INPUTS; i++) {
      if (s_in[i].closed()) s.closed |= 1 << i;
      if (s_in[i].active()) s.active |= 1 << i;
      s.state[i] = s_in[i].machine().state();
      int c = s_in[i].cycles(now);
      s.cycles[i] = (uint16_t)(c > 0xFFFF ? 0xFFFF : c);
    }
    s.state[IO_FAULT_INDEX] = s_fault.state();
    s.outputs = s_written == 0xFF && !s_outputsOk ? 0 : s_written;
    s.outputsOk = s_outputsOk;
    s.outputErrors = s_errors;
    s.armed = armed;
    s.sounding = sounding;
    portENTER_CRITICAL(&s_mux);
    s_snap = s;
    portEXIT_CRITICAL(&s_mux);
  }
}

// --- Boucle principale --------------------------------------------------------------------------------
bool io_earlyInit() {   // appelée avant l'initialisation du journal : pas de LOG ici
  if (!BOARD_HAS_DO) return true;
  if (!writeOutputs(0)) return false;
  s_written = 0;
  s_outputsOk = true;
  return true;
}

void io_start() {
  for (int p : s_diPins) pinMode(p, INPUT_PULLUP);
  s_cfg = g_cfg.io;
  s_armed = g_cfg.ioArmed;
  s_events = xQueueCreate(32, sizeof(IoEvent));
  // Cœur 1 (celui de la boucle Arduino), priorité 3 > boucle (1) : une page web lente ne retarde pas l'alarme
  xTaskCreatePinnedToCore(ioTask, "alarmes", 4096, nullptr, 3, &s_task, 1);
  LOG("Alarmes : tâche démarrée (entrées toutes les %lu ms), surveillance %s", (unsigned long)TICK_MS,
      g_cfg.ioArmed ? "armée" : "désarmée");
}

String io_alarmName(int index) {
  if (index == IO_FAULT_INDEX) return "Sorties DO";
  if (index < 0 || index >= IO_INPUTS) return "?";
  String n = "DI" + String(index + 1);
  if (g_cfg.io.name[index][0]) n += String(" ") + g_cfg.io.name[index];
  return n;
}

void io_loop() {
  if (!s_events) return;
  IoEvent ev;
  while (xQueueReceive(s_events, &ev, 0) == pdTRUE) {
    String name = io_alarmName(ev.index);
    LOG("Alarme %s : %s", name.c_str(), eventText(ev.event));
    bool urgent = ev.index == IO_FAULT_INDEX || g_cfg.io.in[ev.index].priority == (uint8_t)Priority::Urgent;
    NotifyLevel level = NotifyLevel::Info;
    if (ev.event == Event::Raised || ev.event == Event::Reminder)
      level = urgent ? NotifyLevel::Error : NotifyLevel::Warning;
    char key[12];
    snprintf(key, sizeof(key), "io:%d", ev.index);
    notify(level, key, "%s : %s", name.c_str(), eventText(ev.event));
  }
}

void io_applyConfig() {
  portENTER_CRITICAL(&s_mux);
  s_pending = g_cfg.io;
  s_pendingNew = true;
  portEXIT_CRITICAL(&s_mux);
}

void io_ackAll() { s_ackRequest = true; }

void io_setArmed(bool armed) {
  s_armed = armed;
  g_cfg.ioArmed = armed;
  config_saveArmed();
  LOG("Surveillance %s", armed ? "armée" : "désarmée");
}

void io_testOutput(int index, uint32_t ms) {
  if (index < 0 || index >= DO_COUNT) return;
  portENTER_CRITICAL(&s_mux);
  s_testUntil[index] = (millis() + ms) | 1;   // jamais 0 (0 = pas de test)
  portEXIT_CRITICAL(&s_mux);
  LOG("Test de la sortie DO%d (%lu ms)", index + 1, (unsigned long)ms);
}

void io_snapshot(IoSnapshot& s) {
  portENTER_CRITICAL(&s_mux);
  s = s_snap;
  portEXIT_CRITICAL(&s_mux);
}

bool io_anySounding() {
  IoSnapshot s;
  io_snapshot(s);
  return s.sounding > 0;
}

String io_statusJson() {
  IoSnapshot s;
  io_snapshot(s);
  String j = "{\"closed\":" + String(s.closed) + ",\"active\":" + String(s.active) + ",\"outputs\":" +
             String(s.outputs) + ",\"outputs_ok\":" + (s.outputsOk ? "true" : "false") + ",\"output_errors\":" +
             String(s.outputErrors) + ",\"armed\":" + (s.armed ? "true" : "false") + ",\"sounding\":" +
             String(s.sounding) + ",\"alarms\":[";
  for (int i = 0; i < IO_ALARMS; i++) {
    if (i) j += ",";
    j += "{\"index\":" + String(i) + ",\"state\":\"" + stateText(s.state[i]) + "\"";
    if (i < IO_INPUTS) j += ",\"cycles\":" + String(s.cycles[i]);
    j += "}";
  }
  return j + "]}";
}

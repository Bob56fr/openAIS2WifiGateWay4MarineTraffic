// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#include "i2c_bus.h"
#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "pins.h"

static SemaphoreHandle_t s_mutex = nullptr;

void i2c_busInit() {
  if (!s_mutex) s_mutex = xSemaphoreCreateRecursiveMutex();
  if (!BOARD_HAS_I2C) return;
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  Wire.setTimeOut(20);
}

I2cLock::I2cLock(uint32_t timeoutMs) {
  ok_ = s_mutex && xSemaphoreTakeRecursive(s_mutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

I2cLock::~I2cLock() {
  if (ok_) xSemaphoreGiveRecursive(s_mutex);
}

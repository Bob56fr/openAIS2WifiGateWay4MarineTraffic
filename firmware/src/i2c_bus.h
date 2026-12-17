// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Bus I2C interne partagé entre tâches : TCA9554 des sorties (tâche des alarmes, cœur 1), RTC et écran
// (boucle principale). Wire ne protège qu'une transaction à la fois : la lecture d'un registre (écriture de
// l'adresse puis lecture) et la lecture du tampon de réception doivent se faire sous ce verrou.
#include <stdint.h>

void i2c_busInit();   // Wire.begin + création du verrou ; appelé tout au début de setup()

class I2cLock {
 public:
  explicit I2cLock(uint32_t timeoutMs = 1000);
  ~I2cLock();
  bool ok() const { return ok_; }   // false : bus occupé trop longtemps, ne pas y toucher

 private:
  bool ok_;
};

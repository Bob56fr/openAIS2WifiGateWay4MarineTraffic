# openAIS2WifiGateWay4MarineTraffic

**Passerelle de bord libre sur ESP32-S3** : NMEA 0183 ↔ NMEA 2000, AIS vers MarineTraffic et les autres agrégateurs,
alarme de mouillage et alarmes sur contacts secs, avec une application Android pour le skipper et son équipage.

> ⚠️ Projet en cours de développement. Le firmware (v0.6) part de la version 0.4 et se porte sur la carte Waveshare ;
> le reste est décrit dans le [cahier des charges](docs/cahier-des-charges.md).

## Matériel

Module industriel **Waveshare ESP32-S3-POE-ETH-8DI-8DO** : ESP32-S3 (16 Mo de flash, 8 Mo de PSRAM), CAN et RS485
isolés, Ethernet et PoE, 8 entrées optocouplées, 8 sorties, buzzer, RTC, carte microSD. État : le firmware compile,
portage en cours (lot 1).

## Documentation

- [Cahier des charges](docs/cahier-des-charges.md) et [décisions](docs/decisions.md)
- [Firmware : compiler, flasher, diagnostiquer](firmware/README.md)
- [Journal des étapes](docs/journal.md)

## Licence

[AGPL-3.0-or-later](LICENSE). Copyright (C) 2026 RF-DIY.COM. Composants de tiers et leurs licences :
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

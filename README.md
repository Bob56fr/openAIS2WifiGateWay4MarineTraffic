# openAIS2WifiGateWay4MarineTraffic

**Passerelle de bord libre sur ESP32-S3** : NMEA 0183 ↔ NMEA 2000, AIS vers MarineTraffic et les autres agrégateurs,
alarme de mouillage et alarmes sur contacts secs, avec une application Android pour le skipper et son équipage.

> ⚠️ Projet en cours de développement. Le firmware v0.5 fonctionne sur la carte porteuse v1 ; le reste est décrit dans
> le [cahier des charges](docs/cahier-des-charges.md).

## Cartes prises en charge

| Carte | État |
|---|---|
| ESP32-S3-DevKitC-1U sur la [carte porteuse v1](docs/carte-porteuse-v1.md) | Firmware v0.5 |
| Waveshare ESP32-S3-POE-ETH-8DI-8DO (CAN et RS485 isolés, Ethernet, PoE, 8 entrées, 8 sorties) | Compile (v0.5), portage au lot 1 |

## Documentation

- [Cahier des charges](docs/cahier-des-charges.md) et [décisions](docs/decisions.md)
- [Firmware : compiler, flasher, diagnostiquer](firmware/README.md)
- [Journal des étapes](docs/journal.md)

## Licence

[AGPL-3.0-or-later](LICENSE). Copyright (C) 2026 RF-DIY.COM. Composants de tiers et leurs licences :
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

# Composants de tiers

Le firmware et la page d'installation sont distribués sous AGPL-3.0-or-later (`LICENSE`). Ils utilisent les
composants suivants, chacun sous sa propre licence.

| Composant | Auteur | Licence | Usage |
|---|---|---|---|
| [NMEA2000](https://github.com/ttlappalainen/NMEA2000) | Timo Lappalainen, Kave Oy | MIT | Décodage des PGN NMEA 2000, gestion du bus ; liée au firmware et aux tests PC |
| [U8g2](https://github.com/olikraus/u8g2) | Oliver Kraus | BSD à 2 clauses (code) ; polices sous leurs propres licences, détaillées dans le dépôt U8g2 | Écran OLED optionnel |
| [arduino-esp32](https://github.com/espressif/arduino-esp32) | Espressif Systems | LGPL-2.1 (cœur Arduino) ; ESP-IDF et ses composants sous Apache-2.0 et autres licences libres | Cadre logiciel de l'ESP32-S3 |
| [CANboat](https://github.com/canboat/canboat) | Kees Verruijt | Apache-2.0 | Noms des PGN et des fabricants (`firmware/src/pgn_db.*`, générés par `firmware/tools/gen_pgn_db.py`) ; disposition des champs des PGN 129040, 129793 et 129798 (`firmware/lib/ais/src/N2kAis.cpp`) |
| [esptool-js](https://github.com/espressif/esptool-js) 0.7.1 | Espressif Systems | Apache-2.0 ; intègre pako (MIT et Zlib) et les programmes de chargement (stubs) d'Espressif, dont la licence est à confirmer avant la publication de la page (lot 3) | Page d'installation `firmware/tools/installer/` (copie dans `esptool-js/`, non modifiée) |

Outils utilisés pour compiler et tester, non distribués avec le firmware : PlatformIO et la plateforme pioarduino
(Apache-2.0), ziglang (MIT), pyais (MIT, tests PC de la conversion AIS).

## Texte des licences

- MIT, BSD à 2 clauses : le texte complet est en tête des fichiers sources de chaque bibliothèque et dans son dépôt.
- LGPL-2.1 : https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html
- Apache-2.0 : https://www.apache.org/licenses/LICENSE-2.0

# Journal des étapes

Une entrée numérotée par étape livrée, ajoutée à la fin. On n'en supprime jamais.

## 0. Préparation (2026-12-16)

Cahier des charges v1 (`docs/cahier-des-charges.md`), décisions D1 à D9, `CLAUDE.md`, licence AGPL-3.0-or-later,
README de la racine. Aucun code modifié. SUIVANT : lot 0 (git, dépôt public, environnement Waveshare).

## 1. Lot 0 : dépôt et seconde carte (2026-12-16) — firmware 0.5.0

- Git, premier commit « Import de l'état v0.4 » avant toute modification ; dépôt public
  `Bob56fr/openAIS2WifiGateWay4MarineTraffic`.
- En-têtes SPDX AGPL-3.0-or-later sur le code du projet (pas sur `src/pgn_db.*`, générés depuis CANboat),
  `THIRD-PARTY-NOTICES.md`, `.gitattributes` (fins de ligne LF).
- Environnement PlatformIO `waveshare8di8do` ; broches et capacités par carte dans `include/pins_devkitc1u.h` et
  `include/pins_waveshare8di8do.h`, choisies par `-DBOARD_...` dans `include/pins.h`. Sur le Waveshare : entrée 0183
  IN #1 en RS485 (réception, sens piloté par l'UART), IN #2, sorties 0183, LED et bouton désactivés par capacité,
  masqués dans la console web, l'écran et l'archive de diagnostic.
- Le NMEA 2000 annonce la vraie version du firmware et la carte (au lieu de « 0.2.0 » / « carte v1 ») ; carte dans
  `system.json` et dans le journal au démarrage.
- Tests PC 33/33 et zip OK ; les deux environnements compilent (DevKitC 1 307 700 octets, Waveshare 1 306 940).

À essayer par l'utilisateur : DevKitC sur la carte porteuse v1, non-régression (entrées 0183, N2K, console, écran,
bouton). Le Waveshare n'est pas encore à essayer (lot 1). SUIVANT : lot 1.

## 2. Waveshare seule carte, journaux et boîte noire au cahier (2026-12-16) — firmware 0.6.0

- D10 : le module industriel Waveshare ESP32-S3-POE-ETH-8DI-8DO devient la seule carte. Retrait de l'environnement
  `devkitc1u`, de `include/pins_devkitc1u.h` et de `docs/carte-porteuse-v1.md` ; `waveshare8di8do` devient
  l'environnement par défaut. Le mécanisme de capacités par carte est conservé. L'essai de non-régression de la
  DevKitC demandé à l'entrée 1 n'a plus d'objet.
- Module relu par esptool (rien d'écrit) : ESP32-S3 rev 0.2, N16R8, USB Serial/JTAG natif ; firmware d'usine
  sauvegardé (16 Mo) hors du dépôt.
- D11 : cahier des charges v1.1, section « Journal de navigation et boîte noire » : journaux longue durée filtrés
  (bateau échantillonné, AIS filtré, événements) et boîte noire de 24 h glissantes à pleine précision, figée sur
  incident ; nouveau lot 2b.
- Tests PC 33/33 et zip OK ; compilation du Waveshare OK (1 306 940 octets de flash, 23,8 % de RAM).

Points ouverts pour le lot 1 : flash 16 Mo, PSRAM et partitions ; mot de passe du point d'accès difficile à lire
au premier démarrage sans écran (journal série sur les bornes RXD/TXD) ; bouton de configuration (BOOT, GPIO0 ?).
SUIVANT : validation par l'utilisateur, puis lot 1.

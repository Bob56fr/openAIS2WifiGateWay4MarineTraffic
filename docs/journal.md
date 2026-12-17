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

## 3. Lot 1 : portage sur le Waveshare (2026-12-17) — firmware 0.7.0

- Mémoire : flash 16 Mo (QIO), PSRAM 8 Mo octale (bibliothèques `qio_opi`), table de partitions 2 × 6 Mo + 3,9 Mo
  LittleFS + core dump.
- Réseau (`net`) : Ethernet W5500 prioritaire (route par défaut), WiFi client en secours ; point d'accès seulement à
  l'installation, en secours (aucun réseau depuis 2 min) ou sur appui de 3 s sur BOOT ; pas de nouvelle tentative
  WiFi pendant qu'un téléphone est sur le point d'accès ; diffusion UDP aussi sur l'Ethernet ; nom
  `passerelle.local`.
- Installation par le navigateur (D12) : `tools/installer/index.html` (esptool-js 0.7.1 copié dans le dépôt),
  protocole de réglage `#AISGW` par l'USB (`provision`), flux NMEA suspendu pendant un échange.
- Console : mot de passe obligatoire (`auth`, PBKDF2-HMAC-SHA256, sessions par cookie, 5 essais puis 60 s
  d'attente), premier mot de passe seulement par l'USB ou par le point d'accès, changement dans la configuration,
  mot de passe du point d'accès masqué, lien vers le code source (AGPL § 13), état Ethernet / point d'accès / SD /
  RTC, test du buzzer.
- Carte SD (montage 1 bit, sans formatage automatique), RTC PCF85063 (heure au démarrage, recalée sur le GPS ;
  dates hors 2024-2040 refusées, car la démo Waveshare compte les années depuis 1970), LED RGB d'état, buzzer,
  bouton BOOT (court : écran, 3 s : point d'accès, 10 s : retour usine).
- Tests PC 33/33 et zip OK ; compilation OK (1 525 130 octets sur 6 Mo, 24,3 % de RAM) ; syntaxe du script de
  la page vérifiée par Node. Les nouveaux modules (réglage USB, connexion) n'ont pas de tests PC.

Non fait dans ce lot : sorties DO (TCA9554) et entrées DI (lot 2) ; leur état à la mise sous tension reste à
vérifier avant d'y brancher une sirène. Le diagnostic `system.json` n'indique pas encore l'Ethernet ni la SD.
SUIVANT : essais sur la carte par l'utilisateur, validation, puis lot 2.

## 4. Lot 1, correction : réception USB bloquée après l'installation (2026-12-17) — firmware 0.7.1

Premier essai de la page d'installation par l'utilisateur : firmware installé (LED bleue clignotante), mais
« la passerelle ne répond pas » à l'étape 2. Diagnostic sur la carte, depuis le PC de travail :

- la carte émettait par l'USB, mais le PC ne pouvait plus rien lui envoyer (écriture bloquée côté PC) ;
- un firmware d'essai minimal recevait bien : la plateforme fonctionne ;
- le blocage a été reproduit : effacement, flashage, puis `HELLO` envoyé pendant le premier démarrage (comme
  la page), avant `Serial.begin()`.

Cause : défaut d'arduino-esp32 4.0.0 (HWCDC). Un paquet reçu avant `begin()` reste dans le FIFO matériel, et
`begin()` efface le signal « paquet reçu » sans le lire : l'interruption ne revient plus. Un redémarrage par RTS
ne débloque rien ; seul le chargeur ROM (esptool) vide le FIFO.

Correction (`usb_out.cpp`) : le FIFO est vidé après `begin()`, puis s'il reste plein à deux vérifications
espacées de 200 ms. La lecture se fait en section critique, sur le cœur de l'interruption. Vérifié sur la carte :
réponse 1,1 s après le flashage malgré les `HELLO` envoyés pendant le démarrage, puis réception normale.

Page d'installation : le port est refermé après un échec de connexion (il restait tenu par Chrome).
Tests PC 33/33, compilation OK. Image : `passerelle-0.7.1.factory.bin`, à côté de la sauvegarde d'usine.

## 5. Lot 1, correction : plus de reconnexion WiFi après une coupure (2026-12-17) — firmware 0.7.2

Après l'installation par la page, la carte a obtenu son adresse (192.168.20.6 sur la Livebox), puis a décroché et
ne s'est plus reconnectée : `ESP_ERR_WIFI_STATE` (« sta is connecting, cannot set config ») toutes les 15 s.
Cause : dans arduino-esp32 4.0.0, `WiFi.begin()` échoue si la tentative précédente est encore en cours, et
`net.cpp` relançait `begin()` sans l'interrompre. Correction : `WiFi.disconnectAsync()` avant chaque tentative
(la déconnexion volontaire, raison 8, n'écrase plus la vraie cause). La ligne `NET` du protocole USB donne aussi
`last_wifi_error`. Vérifié sur la carte : connectée et stable pendant 70 s après le flashage (réglages conservés).

La cause de la première coupure reste inconnue (à surveiller avec `last_wifi_error` et le journal de la console).
Accès depuis le PC de travail impossible avec son VPN WireGuard actif : son blocage du trafic hors tunnel coupe
aussi le réseau local (même la Livebox ne répond pas) ; rien à voir avec la carte.
Tests PC 33/33, compilation OK.

## 6. Page d'installation : réglages effacés par une réinstallation (2026-12-17)

L'étape 1 sans « Effacer toute la mémoire » effaçait quand même le WiFi et le mot de passe de la console :
l'image complète (`firmware.factory.bin`, écrite à l'adresse 0) remplit la partition NVS (0x9000-0xE000) de 0xFF.
Constaté par l'utilisateur (carte revenue à « non réglée » après une réinstallation). La page lit maintenant la
table de partitions de l'image (0x8000) et, sans la case, n'écrit pas la zone NVS (deux morceaux : avant et après).
Vérifié avec Node sur l'image 0.7.2 (NVS trouvée en 0x9000-0xE000) ; essai dans le navigateur à faire.
Firmware inchangé (0.7.2).

## 7. Page d'installation : adresse IP affichée dès la connexion (2026-12-17)

Essai de l'utilisateur : réinstallation sans effacement réussie, réglages conservés (LED verte fixe : internet),
mais la page ne donnait l'adresse IP qu'après « Envoyer les réglages », inutile sur une carte déjà réglée.
« Se connecter à la passerelle » lit maintenant l'état réseau (`GET`, ligne `NET`) et affiche le WiFi, l'adresse
de la console et l'IP, ou la dernière erreur WiFi s'il n'y a pas encore de réseau. Syntaxe vérifiée par Node ;
essai dans le navigateur à faire. Firmware inchangé (0.7.2).

## 8. Lot 1 validé par l'utilisateur (2026-12-17) — firmware 0.7.2

Essais sur la carte faits par l'utilisateur : installation et réinstallation par la page (réglages conservés),
WiFi et console sur http://passerelle.local, mot de passe, état Ethernet / SD / RTC, buzzer, bouton BOOT.
Lot 1 validé. Décisions du jour : D5 revue (alertes par FCM sans contenu, WiFi du bord et VPS), D13 (service
bateau sur server-23 pour le moment). SUIVANT : lot 2 (entrées DI, sorties DO, alarmes).

## 9. Lot 2 : entrées, sorties et alarmes sur contacts secs (2026-12-17) — firmware 0.8.0

Cahier v1.3 (D5 revue, D14 point d'accès permanent) : plus de ntfy dans le module, le lot 2 prépare seulement la
file des alertes.

- `lib/alarm` (C++ portable) : anti-rebond 50 ms, contact normalement ouvert ou fermé, temporisation, machine
  d'états commune (normal, temporisation, alarme, retombée à acquitter, acquittée, rappel), compteur de cycles
  sur une heure glissante, rôles (désactivée, permanente, si armée, compteur, bouton d'acquittement), motifs du
  buzzer (urgente, avertissement). 36 tests PC.
- `src/io.*` : tâche « alarmes » sur le cœur 1, priorité 3, chien de garde ; entrées toutes les 10 ms ; sorties
  DO par le TCA9554, forcées au repos tout au début du démarrage, réécrites et relues chaque seconde (alarme
  interne « Sorties DO » si le TCA9554 ne répond plus) ; buzzer piloté par cette tâche ; événements relayés à la
  boucle principale par une file (journal, notifications).
- `src/i2c_bus.*` : verrou du bus I2C partagé (TCA9554, RTC, écran) ; Wire ne protège qu'une transaction.
- Console : page « Entrées et sorties » (état toutes les 2 s, réglages sans redémarrage, armement, acquittement,
  test de 2 s par sortie), bandeau d'alarme et ligne d'état sur la page principale, `/api/io`. Réglages en NVS et
  dans `boat.toml` (`[alarms]`, `[[input]]`). BOOT court : acquitte ; LED RGB rouge clignotante en alarme.
- Polarités des DI et DO non documentées par Waveshare (ni schéma ni notice en ligne) : déduites de la démo,
  isolées dans le fichier de broches, à vérifier sur la carte (procédure dans `firmware/README.md`).

Tests PC 33/33, zip OK, alarmes 36/36 ; compilation OK sans avertissement (1 545 318 octets, 25,3 % de RAM).
Image : `passerelle-0.8.0.factory.bin`, à côté de la sauvegarde d'usine. Essais sur la carte à faire.

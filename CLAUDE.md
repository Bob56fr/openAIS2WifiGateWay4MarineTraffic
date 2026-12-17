# openAIS2WifiGateWay4MarineTraffic : passerelle marine ESP32-S3

Firmware d'une passerelle de bord : NMEA 0183 <-> NMEA 2000, AIS vers MarineTraffic et autres agrégateurs, alarme de
mouillage, alarmes sur contacts secs, accès à distance par le VPS et application Android pour le skipper et son équipage.
Une seule carte (D10) : le module industriel Waveshare ESP32-S3-POE-ETH-8DI-8DO (documentation, démo et sauvegarde du
firmware d'usine dans `C:\dev\WaveShare-ESP32-S3-POE-ETH-8DI-8DO`). On ne fabrique pas de carte : la DevKitC et la
carte porteuse v1 du firmware v0.4 sont abandonnées (historique git seulement).

Langue de travail : français. Réponses concises, avis honnêtes : signale tout problème technique, de sécurité ou de
confidentialité plutôt que d'approuver par défaut. Ne remets pas en cause les décisions de `docs/decisions.md` sauf
problème réel.

## Documents

- `docs/cahier-des-charges.md` : la spécification, fait foi. Toute déviation est proposée et justifiée AVANT
  l'implémentation, puis notée dans `docs/decisions.md` (D1, D2…, avec la date et l'accord de l'utilisateur).
- `docs/journal.md` : une entrée numérotée par étape livrée, AJOUTÉE à la fin, jamais supprimée.
- `firmware/README.md` : compilation, flashage, organisation du code, diagnostic.

## Règles de travail

- Développement lot par lot (cahier, « Plan de réalisation »). Avant un lot : plan court. Après : résumé, reste à
  faire, procédure de test manuelle sur le matériel. Arrêt pour validation de l'utilisateur à la fin de chaque lot.
- Un commit par étape cohérente, message en français, puis push. `git add` seulement des fichiers de l'étape.
- Version du firmware (`firmware/src/version.h`) : +1 sur le chiffre mineur à chaque livraison, notée dans le journal.
- Ne jamais inventer une fonction ou un champ d'une bibliothèque (NMEA2000 de Timo Lappalainen, arduino-esp32,
  ESP-IDF, MapLibre…) ni un PGN : vérifier dans la documentation ou les en-têtes, signaler toute incertitude.
- Les essais sur le vrai matériel (bus du bateau, flashage USB) sont faits par l'utilisateur.
- Tableau de pilotage commun : https://claude.ai/artifact/2X4tFwm8p9AiEtrQ8B95rh (privé), outil `ArtifactData`,
  fiche `passerelle-marine`. Début de conversation : lire les `commentaires` au statut `nouveau` de cette fiche (ce
  sont des consignes), y répondre (`reponse`, `statut: "traite"`). Fin de lot : `update` de la fiche avec `if_version`.
  Jamais republier la page.

## Lot 0 : fait (journal, entrées 1 et 2)

Dépôt public, en-têtes SPDX, `THIRD-PARTY-NOTICES.md`, environnement `waveshare8di8do`. Broches et capacités dans
`include/pins_waveshare8di8do.h`, choisi par `-DBOARD_WAVESHARE_8DI8DO` dans `include/pins.h`. Aucune broche en dur
ailleurs ; une fonction absente de la carte (sorties 0183, LED, bouton…) est désactivée par une capacité déclarée dans
le fichier de broches, pas par des `#ifdef` dispersés.

## Licence et en-têtes

AGPL-3.0-or-later (fichier `LICENSE`). Tout nouveau fichier de code commence par :
`// SPDX-License-Identifier: AGPL-3.0-or-later` puis `// Copyright (C) 2026 RF-DIY.COM` (C++, JavaScript, Kotlin) ;
`#` pour Python, shell et PowerShell ; `<!-- -->` pour HTML ; `/* */` pour CSS. Pas d'en-tête dans JSON, TOML, CSV,
Markdown ni images.

## Waveshare ESP32-S3-POE-ETH-8DI-8DO : brochage relevé dans la démo Waveshare

À confirmer sur le schéma de la révision de la carte avant usage.

| Fonction | Broches |
|---|---|
| CAN isolé (TWAI) | TX GPIO2, RX GPIO3 (démo à 250 kbit/s) |
| RS485 isolé (UART1) | TX GPIO17, RX GPIO18, sens GPIO21 |
| Ethernet W5500 (SPI) | SCK 15, MISO 14, MOSI 13, CS 16, INT 12, RST 39 |
| I2C interne | SDA GPIO42, SCL GPIO41 ; TCA9554 (sorties DO1-DO8) en 0x20, RTC PCF85063 ; sort sur le connecteur et sur les bornes SDA/SCL/GND (rôle du cavalier « NC / USB-OUT » à vérifier) |
| Entrées DI1-DI8 | GPIO4 à GPIO11, optocouplées |
| Buzzer, LED RGB | GPIO46, GPIO38 |
| Carte SD (SD_MMC) | CLK 48, CMD 47, D0 45 |
| Libres sur bornes | RXD/TXD (UART0, GPIO43/44), IO0 (démarrage : jamais une entrée qui peut être à 0 à la mise sous tension), IO1 |

Module relu par esptool le 2026-12-16 : ESP32-S3 rev 0.2, N16R8 (flash 16 Mo, PSRAM 8 Mo octale : GPIO35-37 prises),
un seul USB-C = USB Serial/JTAG natif. Une seule entrée 0183 (RS485, semi-duplex) ; second port 0183 = module RS422
isolé sur RXD/TXD (lot 4). Pas d'écran ; bouton BOOT (GPIO0) lu après le démarrage : 3 s = point d'accès, 10 s = retour usine ; LED RGB d'état.

## Règles de sécurité et de confidentialité (priorité absolue)

- **L'alarme locale ne dépend jamais d'internet** : buzzer et sorties déclenchés par le module seul ; une panne du
  réseau, du VPS ou d'une tâche réseau ne retarde jamais une alarme (tâches temps réel sur le cœur 1, réseau sur le
  cœur 0, chien de garde).
- **Données des skippers** : chiffrement de bout en bout entre le module et les téléphones appairés ; le VPS ne lit
  rien ; aucun MMSI, nom de bateau, e-mail ni adresse IP comme identifiant ou en base ; une commande n'est exécutée que
  signée par un téléphone membre et dans ses droits ; le module fait foi pour la liste des membres et les dates de fin.
- **Aucun envoi vers un tiers sans réglage explicite** : notre bateau chez les agrégateurs désactivé par défaut ; trames
  du simulateur jamais envoyées ; jamais le serveur public ntfy.sh ; notifications sans position ni nom de bateau ;
  tuiles de carte par le cache du VPS ; archive de diagnostic masquée par défaut pour le support.
- Aucun secret dans le dépôt (mots de passe, clés privées, jetons) ; mots de passe toujours masqués (`***`) à l'export ;
  mot de passe unique tiré au premier démarrage, jamais de mot de passe d'usine commun.
- Mise à jour : seulement un firmware signé (Ed25519), installée sur demande depuis la console, jamais automatiquement ;
  partitions A/B et retour automatique.
- NMEA 2000 : écoute seule tant que le mode nœud (lot 4) n'est pas validé ; anti-boucle entre les bus ; ne jamais
  émettre de commande vers un pilote automatique.

## Tests

- Tests PC de la conversion AIS (`test/host`, décodeur indépendant pyais) : doivent passer avant chaque commit qui
  touche au code. Toute nouvelle conversion ou alarme a ses tests PC (fonctions pures, sans matériel).
- Les deux environnements PlatformIO compilent avant chaque commit.
- Serveur de dev (`AISGW_HOST`, par défaut `chris@192.168.1.193`, PC « tour radio ») : `remote.sh setup | test | build`.

## Pièges

Voir `firmware/README.md` : chemins longs de Windows (`PLATFORMIO_CORE_DIR=C:\pio`), compiler depuis PowerShell, cmd
ou VS Code et jamais depuis Git Bash, plateforme pioarduino à figer si une mise à jour casse la compilation.

## État actuel

Firmware v0.8.0 : lot 2 livré (journal, entrée 9) : entrées DI, sorties DO (TCA9554), alarmes sur contacts secs
dans une tâche temps réel du cœur 1. Compile, tests PC OK ; essais sur la carte à faire par l'utilisateur, dont
les polarités DI/DO (non documentées par Waveshare). SUIVANT : validation du lot 2, puis lot 2b (journaux et
boîte noire). Alertes vers les téléphones : D5 revue (WiFi du bord, réveil FCM sans contenu, VPS) et D14 (point
d'accès permanent), donc pas de ntfy depuis le module.

## Projets liés

- VPS `server-23.rf-diy.com` (dépôt privé `C:\dev\openRemoteTRX-vps`) et relais `relay.rf-diy.com`
  (`C:\dev\openRemoteTRX-relay`) : modèle du service bateau (lot 6), mêmes règles (paquets Debian, `deployer.sh`, IP
  masquées).
- `C:\dev\openRemoteTRX` : mise à jour signée Ed25519 (`trxstation/update/`), protocole du monitoring
  (`docs/protocole-monlink.md`, appairage par code), application Android Kotlin (lot 7).
- `C:\dev\openAISReceiver` : station AIS à terre ; `C:\dev\openWeatherFaxSSB` : cartes météo pour les marins.

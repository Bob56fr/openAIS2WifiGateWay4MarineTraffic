# openAIS2WifiGateWay4MarineTraffic : passerelle marine ESP32-S3

Firmware d'une passerelle de bord : NMEA 0183 <-> NMEA 2000, AIS vers MarineTraffic et autres agrégateurs, alarme de
mouillage, alarmes sur contacts secs, accès à distance par le VPS et application Android pour le skipper et son équipage.
Deux cartes : ESP32-S3-DevKitC-1U sur la carte porteuse v1 (`docs/carte-porteuse-v1.md`) et Waveshare
ESP32-S3-POE-ETH-8DI-8DO (documentation et démo dans `C:\dev\WaveShare-ESP32-S3-POE-ETH-8DI-8DO`).

Langue de travail : français. Réponses concises, avis honnêtes : signale tout problème technique, de sécurité ou de
confidentialité plutôt que d'approuver par défaut. Ne remets pas en cause les décisions de `docs/decisions.md` sauf
problème réel.

## Documents

- `docs/cahier-des-charges.md` : la spécification, fait foi. Toute déviation est proposée et justifiée AVANT
  l'implémentation, puis notée dans `docs/decisions.md` (D1, D2…, avec la date et l'accord de l'utilisateur).
- `docs/journal.md` : une entrée numérotée par étape livrée, AJOUTÉE à la fin, jamais supprimée.
- `firmware/README.md` : compilation, flashage, organisation du code, diagnostic.
- `docs/carte-porteuse-v1.md` : matériel de la carte porteuse.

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

## Lot 0 (première conversation dans ce dossier)

1. `git init -b main`, `.gitignore` de la racine (déjà écrit), premier commit « Import de l'état v0.4 » avec le code tel
   qu'il est, AVANT toute modification.
2. Dépôt GitHub PUBLIC `Bob56fr/openAIS2WifiGateWay4MarineTraffic`, créé vide par l'utilisateur ; `git remote add
   origin https://github.com/Bob56fr/openAIS2WifiGateWay4MarineTraffic.git`, push.
3. En-têtes SPDX sur les fichiers de code écrits pour ce projet (pas sur `src/pgn_db.*`, généré depuis CANboat,
   Apache-2.0 : garder sa mention d'origine), `THIRD-PARTY-NOTICES.md` (NMEA2000 de Timo Lappalainen, U8g2, CANboat,
   arduino-esp32), README de la racine relu.
4. Second environnement PlatformIO `waveshare8di8do` ; broches par carte dans `include/pins_devkitc1u.h` et
   `include/pins_waveshare8di8do.h`, choisies par un drapeau de compilation, `include/pins.h` les inclut. Aucune broche
   en dur ailleurs ; une fonction absente d'une carte (sorties 0183, LED, Ethernet…) est désactivée par une capacité
   déclarée dans le fichier de broches, pas par des `#ifdef` dispersés.
5. Les deux environnements compilent, les tests PC passent (`firmware/tools/remote/remote.sh test`).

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

Différences avec la carte porteuse v1 : une seule entrée 0183 (RS485, semi-duplex) au lieu de deux entrées optocouplées
et deux sorties ; second port 0183 = module RS422 isolé sur RXD/TXD (lot 4). Pas d'écran ni de LED dédiées.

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

Firmware v0.5 : lot 0 livré (dépôt public, SPDX, environnement `waveshare8di8do` qui compile, non essayé).
Cahier des charges v1 du 2026-12-16. SUIVANT : validation du lot 0 par l'utilisateur, puis lot 1 (portage sur le
Waveshare).

## Projets liés

- VPS `server-23.rf-diy.com` (dépôt privé `C:\dev\openRemoteTRX-vps`) et relais `relay.rf-diy.com`
  (`C:\dev\openRemoteTRX-relay`) : modèle du service bateau (lot 6), mêmes règles (paquets Debian, `deployer.sh`, IP
  masquées).
- `C:\dev\openRemoteTRX` : mise à jour signée Ed25519 (`trxstation/update/`), protocole du monitoring
  (`docs/protocole-monlink.md`, appairage par code), application Android Kotlin (lot 7).
- `C:\dev\openAISReceiver` : station AIS à terre ; `C:\dev\openWeatherFaxSSB` : cartes météo pour les marins.

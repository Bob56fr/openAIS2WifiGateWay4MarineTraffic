# Firmware passerelle AIS — v0.5

Deux cartes, un environnement PlatformIO chacune :

| Environnement | Carte | Broches |
|---|---|---|
| `devkitc1u` (par défaut) | **ESP32-S3-DevKitC-1U**, seule ou sur la carte porteuse v1 ([../docs/carte-porteuse-v1.md](../docs/carte-porteuse-v1.md)) | `include/pins_devkitc1u.h` |
| `waveshare8di8do` | **Waveshare ESP32-S3-POE-ETH-8DI-8DO** : compile, pas encore essayée (lot 1) | `include/pins_waveshare8di8do.h` |

Chaque fichier de broches déclare aussi les **capacités** de sa carte (`BOARD_0183_INPUTS`, `BOARD_HAS_0183_OUT`,
`BOARD_HAS_LEDS`, `BOARD_HAS_BTN_CONFIG`, `BOARD_HAS_I2C`) ; le code teste ces capacités par un simple `if`, sans
`#ifdef`, et une broche absente vaut `PIN_NONE`. `include/pins.h` choisit le fichier d'après `-DBOARD_DEVKITC1U` ou
`-DBOARD_WAVESHARE_8DI8DO`. Aucune broche n'est écrite ailleurs.

Waveshare, état du lot 0 : CAN sur GPIO2/3, une seule entrée 0183 (RS485 en réception, sens GPIO21 piloté par
l'UART), pas de sorties 0183, ni LED ni bouton de configuration, I2C interne (GPIO42/41) pour l'écran optionnel ;
journal série sur les bornes RXD/TXD (UART0), port USB = port COM NMEA. Ethernet, entrées DI, sorties DO, buzzer,
LED RGB et carte SD : lots 1 et 2. Brochage relevé dans la démo Waveshare, à confirmer sur le schéma.

## Compiler et flasher

Prérequis : [PlatformIO](https://platformio.org/) (extension VS Code, ou `pip install platformio`).

```sh
cd firmware
pio run                      # compiler pour la DevKitC (environnement par défaut)
pio run -e waveshare8di8do   # compiler pour le Waveshare
pio run -t upload            # flasher la DevKitC (câble sur le port USB "UART")
pio run -e waveshare8di8do -t upload   # flasher le Waveshare (port USB-C)
pio device monitor           # logs (port "UART", 115200 bauds)
```

### Pièges sous Windows

- **Chemins longs** : les paquets ESP32 contiennent des chemins de plus de 260 caractères. Sans le support des
  chemins longs de Windows, l'installation échoue (`FileNotFoundError` pendant l'extraction). Deux solutions :
  - activer les chemins longs (PowerShell administrateur, puis redémarrer) :
    `New-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' -Name 'LongPathsEnabled' -Value 1 -PropertyType DWORD -Force`
  - ou placer les paquets PlatformIO dans un dossier court : `$env:PLATFORMIO_CORE_DIR='C:\pio'` avant `pio run`.
- **Terminal** : compiler depuis PowerShell, cmd ou VS Code, **pas depuis Git Bash / MSys**, que l'installeur
  de la plateforme pioarduino refuse (compilateur `xtensa-esp32s3-elf-g++` introuvable).

Plateforme testée : pioarduino 61.4.0 (arduino-esp32 4.0.0, ESP-IDF 6.1). L'URL `stable` du `platformio.ini`
suit les nouvelles versions ; la figer si une mise à jour casse la compilation.

La DevKitC a deux ports USB-C :

| Port | Rôle dans ce firmware |
|---|---|
| **UART** (convertisseur USB-série) | Flashage et logs de debug |
| **USB** (natif ESP32-S3) | Port COM NMEA 0183 pour le PC (OpenCPN…) |

## Premier démarrage

1. Au premier démarrage, la carte crée un point d'accès `AIS-GW-xxxx` avec un mot de passe aléatoire de 8 caractères.
   Les deux s'affichent dans les logs et sur l'écran s'il est branché.
2. Se connecter à ce point d'accès, puis ouvrir `http://192.168.4.1`.
3. Renseigner le ou les réseaux WiFi avec internet (partage de connexion du téléphone, Starlink…) et
   la destination MarineTraffic (IP et port fournis par MarineTraffic après acceptation de la station).
4. Enregistrer : la carte redémarre et se connecte.

Retour à la configuration usine : appui de 10 s sur le bouton SW1 (GPIO13) de la carte porteuse. Le Waveshare n'a
pas encore de bouton de configuration.

## Tester sans bus NMEA

Cocher **Simulateur de trames** dans la page web. La carte injecte des phrases AIS et GPS toutes les 2 s :

- client TCP sur le port 10110 (OpenCPN : connexion réseau TCP, ou `nc <ip> 10110`) ;
- diffusion UDP sur le port 10110 ;
- port COM USB natif ;
- écran, page NMEA 0183.

Les phrases simulées ne sont **jamais** envoyées à MarineTraffic ni aux autres agrégateurs.

Pour tester une vraie entrée 0183 sans carte porteuse : relier le TX d'un adaptateur USB-série 3,3 V à GPIO18
(IN #1, 38400 bauds) ou GPIO16 (IN #2, 4800 bauds), masses communes, et envoyer un fichier de trames enregistrées.

## Tests de la conversion AIS (sur PC)

`test/host/test_n2kais.cpp` fabrique des messages N2K avec les fonctions `SetN2kPGN…` de la bibliothèque NMEA2000,
les convertit, et `test/host/run_tests.py` décode les phrases obtenues avec **pyais** (décodeur indépendant)
pour vérifier chaque champ, la longueur des phrases (≤ 82 caractères), la somme de contrôle, la voie A/B et
`!AIVDM` / `!AIVDO`.

Sur le serveur de dev (voir ci-dessous) : `firmware/tools/remote/remote.sh test` → `33/33 cas OK` puis `OK zip`
(16 cas de conversion N2K, 10 cas de génération des trames de notre bateau).

## Diagnostic à distance

Console web, section **Diagnostic** :

- **Archive de diagnostic** (`/diag.zip`) : construite pendant le téléchargement, rien n'est stocké.

  | Fichier | Contenu |
  |---|---|
  | `boat.toml` | Configuration, mots de passe toujours masqués (`***`) |
  | `system.json` | Version, puce, mémoire (libre, minimum, plus gros bloc), marge de pile des tâches, démarrages, redémarrages anormaux, cause du dernier redémarrage, trames CAN perdues |
  | `status.json`, `notifications.json`, `pgns.json` | Comme dans la console |
  | `log.txt` | Journal depuis le démarrage (32 Ko tournants) + fin du journal du démarrage précédent (survit à un plantage, pas à une coupure d'alimentation) |
  | `crash.txt`, `coredump.elf` | Dernier plantage : tâche, adresse, pile d'appels ; image complète à analyser avec le `firmware.elf` de la même version |
  | `nmea0183-in1.txt`, `nmea0183-in2.txt` | 100 dernières lignes de chaque entrée, lignes fausses comprises (`ERREUR`, caractères illisibles en `\xHH`) |
  | `n2k-frames.txt` | 500 dernières trames CAN au format candump (can-utils, canboat) |
  | `ownship.txt` | Dernières trames générées pour notre bateau |
  | `capture-*` | Dernière capture du trafic, si elle existe |

  Option « Masquer l'identité et la position de notre bateau » : retire le MMSI, le nom et l'indicatif de
  `boat.toml`, les phrases RMC/GGA/GLL/GNS et `!AIVDO`, les PGN 129025/129026/129029 et `ownship.txt`.
  Limite : les trames AIS N2K de notre propre transpondeur (129038/129039) restent dans les trames CAN brutes.

- **Capture du trafic** (`/capture`), enregistrée dans la flash (3,9 Mo) :
  - profils : **AIS** (défaut), position de notre bateau, PGN inconnus et propriétaires, tout le trafic,
    personnalisé (liste de PGN) ; entrées 0183 au choix ; lignes en erreur ; contexte (un message de chaque
    autre type toutes les 60 s) ;
  - arrêt au premier seuil atteint : taille (3 Mo par défaut), nombre de messages AIS (2000), nombre de
    navires, durée, 30 s après la prochaine notification ; ou à la main (« Arrêter et télécharger ») ;
  - compteurs en direct : vus / enregistrés, conversions AIS réussies ou en échec, AIS reçus par les deux bus
    (comparaison 0183 / N2K possible), navires distincts, types AIS vus et jamais vus, pertes ;
  - fichiers : `capture-n2k.log` (candump), `capture-0183.log`, `capture-events.log` (messages N2K
    réassemblés, phrases converties, nos trames), `capture-summary.txt`, `capture-manifest.json`.

Pendant un téléchargement, la passerelle continue de lire les entrées 0183 et le bus CAN entre deux
morceaux envoyés (le serveur web d'arduino-esp32 ne sait répondre qu'à un client à la fois).

L'horloge de la passerelle est réglée sur l'heure UTC du GPS (RMC, PGN 129029) : journal et archives sont
alors datés en UTC, sinon en temps de fonctionnement.

**Table de partitions** (`partitions.csv`) : 2 × 2 Mo de firmware (place pour l'OTA), 3,9 Mo de LittleFS,
64 Ko de core dump. Le premier flashage avec cette table conserve la configuration (NVS à la même adresse) ;
la zone LittleFS est formatée au premier démarrage.

## Serveur de dev

Les builds et tests peuvent tourner sur un PC plus puissant, en SSH (`AISGW_HOST`, par défaut
`chris@192.168.1.193`, Windows) :

```sh
firmware/tools/remote/remote.sh setup   # une fois : venv platformio + ziglang (compilateur C++) + pyais
firmware/tools/remote/remote.sh test    # tests PC de la conversion AIS
firmware/tools/remote/remote.sh build   # compilation des deux cartes (~15 s chacune, paquets en cache)
```

Le flashage reste à faire depuis le PC relié à la carte en USB.

## Organisation

| Fichier | Rôle |
|---|---|
| `include/pins.h` | Choix de la carte (drapeau de compilation), `PIN_NONE`, contrôles |
| `include/pins_<carte>.h` | Broches et capacités de chaque carte (DevKitC : identique à la doc matériel) |
| `src/main.cpp` | Initialisation et boucle principale |
| `src/config.*` | Configuration en mémoire flash (NVS) |
| `src/stats.*` | Compteurs et états affichés par la page web et l'écran |
| `src/nmea_util.h` | Somme de contrôle, détection des phrases AIS |
| `src/nmea0183_in.*` | Entrées 0183 (UART1/UART2), sorties 0183 (non utilisées pour l'instant) |
| `src/n2k_can.*` | NMEA 2000 : pilote CAN `esp_twai` pour la bibliothèque NMEA2000, écoute seule, statistiques |
| `lib/ais/` | Encodeur AIS (`AisEncoder`, C++ portable), conversion des PGN AIS N2K (`N2kAis`), trames de notre bateau (`AisOwnShip`) |
| `src/ownship.*` | Notre bateau chez les agrégateurs : relais du transpondeur ou trames générées depuis le GPS |
| `test/host/` | Tests sur PC de la conversion, vérifiés par le décodeur indépendant pyais |
| `tools/remote/` | Builds et tests sur le serveur de dev |
| `src/hub.*` | Routage central : diffusion locale, dédoublonnage et envoi aux agrégateurs |
| `src/net.*` | WiFi AP+STA, serveur TCP, diffusion UDP, envoi UDP vers MarineTraffic |
| `src/usb_out.*` | Port COM USB natif |
| `src/webui.*` | Page de configuration et d'état, `/status.json` |
| `src/display.*` | Écran OLED optionnel, détection automatique |
| `src/notify.*` | Notifications (RAM, regroupées par sujet) |
| `src/pgn_inventory.*` | Inventaire des PGN et détection des PGN inconnus |
| `src/pgn_db.*`, `src/pgn_lookup.cpp` | Noms des PGN et des fabricants, générés depuis CANboat (`tools/gen_pgn_db.py`, licence Apache 2.0) |
| `src/logbuf.*`, `src/log.h` | Journal (console série + RAM + fin du démarrage précédent en mémoire RTC) |
| `src/diag.*` | Archive de diagnostic, informations système, dernier plantage, historique récent des bus |
| `src/capture.*` | Capture du trafic (profils, filtres, compteurs, seuils d'arrêt) dans LittleFS |
| `lib/diag/` | `ZipStream` : archive ZIP au fil de l'eau (C++ portable, testée sur PC) |
| `src/ui.*` | LED et bouton |
| `src/simulator.*` | Trames de test |

## Ce qui fonctionne dans ce squelette

- WiFi : point d'accès permanent + connexion client à 3 réseaux mémorisés, essayés à tour de rôle.
- Entrées 0183 : lecture, contrôle de la somme de contrôle, statistiques, inversion de polarité configurable.
- Diffusion locale : TCP 10110 (4 clients), UDP broadcast 10110, port COM USB.
- Agrégateurs AIS : jusqu'à 3 destinations UDP, dédoublonnage.
- **Notre bateau chez MarineTraffic** (au large, quand aucune station côtière ne capte notre VHF) :
  4 modes : ne pas transmettre (par défaut), relayer les `!AIVDO` de notre transpondeur (réécrits en `!AIVDM`),
  générer nos trames depuis le GPS, ou automatique (transpondeur s'il a émis depuis 2 min, sinon GPS).
  Trames générées de classe B : type 18 (position, 30 s en route au-delà de 2 nœuds, 3 min à l'arrêt),
  types 24A/24B (nom, type, indicatif, dimensions, toutes les 6 min), voies A/B alternées.
  Position : 0183 RMC/GGA (+ VTG, HDT, HDG, THS) ou N2K 129029/129025 (+ 129026, 127250) ; rien n'est
  émis sans position valide de moins de 10 s, ni avec un MMSI invalide, ni depuis la position du simulateur.
- NMEA 2000 : écoute du bus, trames/s, nombre d'équipements, état du bus.
- **AIS NMEA 2000 → `!AIVDM`** : PGN 129038 (types 1/2/3), 129039 (18), 129040 (19), 129793 (4/11),
  129794 (5), 129798 (9), 129802 (14), 129809 (24A), 129810 (24B), 129041 (21). Ce qu'émet notre propre
  transpondeur devient `!AIVDO`. L'état de communication radio est relu dans les octets du message.
  129040, 129793 et 129798 sont décodés d'après la base canboat (aucun décodeur dans la bibliothèque) ;
  canboat les signale comme rarement vus : à confirmer sur de vraies trames.
  Pour les agrégateurs, l'AIS brut du 0183 est prioritaire : l'AIS du N2K n'est envoyé que si le 0183
  n'a rien reçu depuis 30 s (les phrases converties ne sont pas identiques bit à bit et échapperaient au
  dédoublonnage).
- **Notifications** (console web, `/api/notifications`, et écran qui se réveille sur la page Notifications) :
  PGN inconnu, PGN propriétaire (fabricant identifié), nouveau PGN après 2 min (équipement ajouté),
  PGN AIS non convertible, bus N2K en bus-off, mot de passe WiFi refusé, destination introuvable,
  AIS muet depuis 5 min, notre bateau sans position GPS ou avec un MMSI invalide. Conservées en RAM (24 au maximum), perdues au redémarrage.
- **Inventaire des PGN** vus sur le bus (console web, export `/api/pgns`) : nom, statut
  (exploité / connu / propriétaire / inconnu), source, compteur, 16 premiers octets du dernier message.
- Écran : détection automatique et à chaud, 7 pages, veille, réveil sur erreur.
- Page web : état + configuration ; `/status.json`.

## Reste à faire (TODO dans le code)

1. **NMEA 2000** :
   - conversion des autres données en 0183 ;
   - mode nœud (address claim), nécessaire pour émettre sur le N2K ;
   - valider 129040 / 129793 / 129798 sur de vraies trames (décodés d'après canboat uniquement).
2. **Notifications** : mise en sourdine par PGN (mémorisée), envoi vers d'autres canaux (Signal K, MQTT,
   phrase NMEA `$--TXT` vers les applis), horodatage UTC (à partir du GPS) au lieu du temps de fonctionnement.
3. **Routage inter-bus** avec filtres (types de phrases, PGN, équipements) et garde-fous (anti-boucle, pilote).
4. **Second port COM USB** (N2K brut au format Actisense) : passage en mode TinyUSB.
5. **Phrases entrantes** depuis le PC (USB) et les clients TCP.
6. **Réseau dans une tâche dédiée** : la résolution DNS et l'envoi TCP peuvent bloquer la boucle.
7. **OTA** (mise à jour par WiFi), portail captif, QR code WiFi sur l'écran.

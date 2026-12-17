# Firmware passerelle marine — v0.8

Carte : **Waveshare ESP32-S3-POE-ETH-8DI-8DO** (ESP32-S3 N16R8 : flash 16 Mo, PSRAM 8 Mo), seule carte du projet
(décision D10). Environnement PlatformIO `waveshare8di8do`. La DevKitC et la carte porteuse v1 du firmware v0.4 sont
abandonnées ; elles restent dans l'historique git.

Le fichier `include/pins_waveshare8di8do.h` déclare les broches et les **capacités** de la carte
(`BOARD_0183_INPUTS`, `BOARD_HAS_0183_OUT`, `BOARD_HAS_LEDS`, `BOARD_HAS_RGB_LED`, `BOARD_HAS_BTN_CONFIG`,
`BOARD_HAS_I2C`, `BOARD_HAS_RTC`, `BOARD_HAS_BUZZER`, `BOARD_HAS_SD`, `BOARD_HAS_ETH_W5500`, `BOARD_HAS_DI`,
`BOARD_HAS_DO`) ; le code teste
ces capacités par un simple `if`, sans `#ifdef`, et une broche absente vaut `PIN_NONE`. `include/pins.h` le choisit
d'après `-DBOARD_WAVESHARE_8DI8DO`. Aucune broche n'est écrite ailleurs.

Pris en charge (lot 1, firmware 0.7) : CAN sur GPIO2/3 (écoute seule), une entrée 0183 sur le RS485 (réception,
sens GPIO21 piloté par l'UART), Ethernet W5500 prioritaire et WiFi client en secours, carte microSD (montage et état),
horloge RTC PCF85063, LED RGB d'état, buzzer, bouton BOOT, flash 16 Mo et PSRAM 8 Mo. Pas de sorties 0183 (lot 4).
Lot 2 (firmware 0.8) : entrées DI1-DI8, sorties DO1-DO8 (TCA9554) et alarmes sur contacts secs, voir plus bas.
Brochage relevé dans la démo Waveshare, à confirmer sur le schéma.

## Compiler et flasher

Prérequis : [PlatformIO](https://platformio.org/) (extension VS Code, ou `pip install platformio`).

```sh
cd firmware
pio run                      # compiler : .pio/build/waveshare8di8do/firmware.factory.bin = image complète
pio run -t upload            # flasher par le port USB-C (USB Serial/JTAG natif de l'ESP32-S3)
```

Pour un skipper, l'installation se fait plutôt avec la **page d'installation** (ci-dessous), sans PlatformIO.

Sauvegarde du firmware d'usine Waveshare (16 Mo, relue le 2026-12-16) : à remettre avec
`esptool --port COMx write-flash 0 sauvegarde-usine-2026-12-16-16Mo.bin` (fichier gardé hors du dépôt).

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

Le Waveshare n'a qu'un port USB-C, natif de l'ESP32-S3 : flashage et port COM NMEA 0183 pour le PC (OpenCPN…).
Le journal série sort sur les bornes RXD/TXD (adaptateur USB-série 3,3 V, 115200 bauds) ; il est aussi dans la
console web et l'archive de diagnostic.

## Installation et premier démarrage

### Page d'installation (Chrome ou Edge sur un ordinateur)

`tools/installer/index.html` flashe la carte par l'USB (esptool-js) puis lui envoie les réglages par le même câble :
WiFi du bord et mot de passe de la console. Rien ne passe par internet. Au lot 3, la page sera publiée sur GitHub
Pages avec les firmwares signés ; d'ici là, la servir depuis le PC :

```sh
python firmware/tools/installer/serve.py   # depuis n'importe quel dossier ; puis http://localhost:8000 dans Chrome ou Edge
```

(`python -m http.server` convient mal : lancé depuis un autre dossier, il affiche une liste de fichiers, et sous
Windows il peut servir les `.js` en `text/plain`, que Chrome refuse de charger.)

1. **Installer le firmware** : choisir `firmware.factory.bin`, cliquer, choisir le port USB de la carte. Première
   installation sur une carte neuve (démo Waveshare) : cocher « Effacer toute la mémoire ». Sans cette case, la page
   n'écrit pas la zone des réglages (partition NVS, lue dans la table de partitions de l'image) : WiFi et mot de passe
   de la console sont conservés. Attention : `esptool write-flash 0 firmware.factory.bin` les efface, car l'image
   complète remplit cette zone de 0xFF.
2. **Régler la passerelle** : se connecter, indiquer le WiFi du bord et le mot de passe de la console (ou en faire
   proposer un), envoyer. La passerelle redémarre ; la page affiche l'adresse de la console (`http://passerelle.local`
   et son adresse IP) et le point d'accès de secours.

Protocole de réglage par l'USB : lignes `#AISGW …`, décrites dans `src/provision.h`. Il marche aussi depuis un
terminal série (115200 bauds). Pendant un échange, le flux NMEA vers l'USB est suspendu 60 s.

### Sans la page d'installation

Tant qu'elle n'est pas réglée, la passerelle allume son point d'accès `AIS-GW-xxxx` (mot de passe aléatoire de
8 caractères). Le nom et le mot de passe sont rappelés toutes les 10 s sur le port USB (`#AISGW UNCONFIGURED …`),
dans le journal série et sur l'écran s'il est branché. Se connecter au point d'accès, ouvrir `http://192.168.4.1` :
la console demande d'abord de choisir son mot de passe, puis le WiFi du bord.

### Réseau

- **Ethernet** (W5500) prioritaire s'il est branché ; **WiFi client** sur l'un des 3 réseaux mémorisés sinon.
- **Point d'accès** seulement : à l'installation ; en secours, si aucun réseau depuis 2 min (éteint dès que le
  réseau revient et qu'aucun téléphone n'y est connecté) ; sur un appui de 3 s sur BOOT (15 min sans client).
- Nom sur le réseau : `passerelle.local` (mDNS ; certains téléphones Android ne le résolvent pas : utiliser l'IP).

### Console web

Mot de passe obligatoire (empreinte PBKDF2-HMAC-SHA256 en NVS, jamais le mot de passe lui-même), session par cookie
(HttpOnly, SameSite=Strict), 5 essais faux = 60 s d'attente. Le premier mot de passe se choisit par la page
d'installation, ou dans la console mais seulement depuis le point d'accès de la passerelle. Mot de passe oublié :
retour usine. Limite : la console est en HTTP ; sur le WiFi du bord (chiffré WPA2), le mot de passe circule en clair
entre le téléphone et la passerelle.

### LED et bouton

| LED RGB | Signification |
|---|---|
| Bleu clignotant | Point d'accès allumé (installation, secours ou bouton) |
| Orange clignotant | Aucun réseau |
| Jaune | Réseau sans internet |
| Vert | Internet |
| Éclair cyan (1 par seconde au plus) | Trafic sur un bus NMEA |
| Rouge clignotant rapide | Alarme qui sonne (prioritaire) |

Bouton **BOOT** : appui court = acquitter les alarmes qui sonnent (sinon page suivante de l'écran) ; 3 s (bip, LED bleue) = point d'accès ; 10 s (LED rouge,
bip long) = retour à la configuration usine. Ne pas le tenir appuyé à la mise sous tension (la carte démarrerait
en mode téléchargement).

## Entrées, sorties et alarmes (lot 2)

Page **Entrées et sorties** de la console (`/io`, état rafraîchi toutes les 2 s ; `/api/io` en JSON).

- **Tâche temps réel** sur le cœur 1, priorité 3 (au-dessus de la boucle principale), surveillée par le chien de
  garde (5 s) : lecture des entrées toutes les 10 ms, alarmes, sorties, buzzer. Rien ne dépend du réseau, de la
  console ni de la carte SD ; la boucle principale ne fait que relayer les événements (journal, notifications).
- **Entrée** : nom, rôle (désactivée, alarme permanente, alarme si la surveillance est armée, compteur de cycles,
  bouton d'acquittement), contact normalement ouvert ou fermé, temporisation, priorité (urgente : buzzer 0,5 s sur
  1 s ; avertissement : 3 bips toutes les 30 s), sorties DO à activer. Anti-rebond de 50 ms. Toutes les entrées
  sont désactivées par défaut. Réglages pris en compte sans redémarrer.
- **Alarme** : sonne jusqu'à l'acquittement, même si le défaut disparaît ; acquittée et défaut toujours présent,
  elle sonne de nouveau après le délai de rappel (10 min par défaut). Acquittement : console, bouton BOOT (appui
  court), ou une entrée « bouton d'acquittement ». Désarmer la surveillance arrête une alarme d'intrusion.
- **Sorties** : forcées au repos tout au début du démarrage (avant le journal et le réseau), puis réécrites et
  relues toutes les secondes ; un TCA9554 qui ne répond plus déclenche l'alarme interne « Sorties DO » (buzzer).
  Bouton de test de 2 s par sortie.
- **Bus I2C partagé** (TCA9554, RTC, écran) : verrou `I2cLock` (`src/i2c_bus.*`) autour de chaque échange.

**À vérifier sur la carte avant de brancher une sirène** (polarités non documentées par Waveshare, déduites de la
démo, dans `include/pins_waveshare8di8do.h`) :

1. LED + résistance de 1 kΩ entre le +12 V et DO1. Mettre sous tension : la LED doit rester éteinte pendant tout
   le démarrage. Recommencer en tenant BOOT appuyé (le firmware ne tourne pas) : noter si elle s'allume.
2. Bouton de test DO1 : la LED s'allume 2 s. Si elle fait l'inverse (allumée au repos, éteinte au test), la
   polarité `DO_ACTIVE_BIT` est fausse : le signaler.
3. Fermer un contact entre DI1 et son commun : la page doit afficher « fermé ». Sinon, `DI_CLOSED_LEVEL` est faux.
4. Régler DI1 en alarme permanente, contact normalement ouvert, 0 s, DO1 : fermer le contact → buzzer, LED
   rouge, DO1 active, notification ; rouvrir → l'alarme continue ; BOOT court → silence.

Tests sur PC (`remote.sh test`) : `test/host/test_alarm.cpp`, 36 vérifications (anti-rebond, NO/NF,
temporisation, verrouillage, acquittement, rappel, compteur, armement, bouton, passage de `millis()` par zéro,
motifs du buzzer).

## Tester sans bus NMEA

Cocher **Simulateur de trames** dans la page web. La carte injecte des phrases AIS et GPS toutes les 2 s :

- client TCP sur le port 10110 (OpenCPN : connexion réseau TCP, ou `nc <ip> 10110`) ;
- diffusion UDP sur le port 10110 ;
- port COM USB natif ;
- écran, page NMEA 0183.

Les phrases simulées ne sont **jamais** envoyées à MarineTraffic ni aux autres agrégateurs.

Pour tester la vraie entrée 0183 : brancher un adaptateur USB-RS485 sur les bornes RS485 A/B (A vers A, B vers B,
38400 bauds par défaut) et envoyer un fichier de trames enregistrées.

## Tests de la conversion AIS (sur PC)

`test/host/test_n2kais.cpp` fabrique des messages N2K avec les fonctions `SetN2kPGN…` de la bibliothèque NMEA2000,
les convertit, et `test/host/run_tests.py` décode les phrases obtenues avec **pyais** (décodeur indépendant)
pour vérifier chaque champ, la longueur des phrases (≤ 82 caractères), la somme de contrôle, la voie A/B et
`!AIVDM` / `!AIVDO`.

Sur le serveur de dev (voir ci-dessous) : `firmware/tools/remote/remote.sh test` → `33/33 cas OK`, `OK zip`, puis
`36/36 vérifications OK (alarmes)`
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

**Table de partitions** (`partitions.csv`, flash 16 Mo) : 2 × 6 Mo de firmware (mise à jour A/B), 3,9 Mo de
LittleFS, 64 Ko de core dump. La zone LittleFS est formatée au premier démarrage si elle est illisible.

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
| `include/pins_waveshare8di8do.h` | Broches et capacités du Waveshare |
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
| `src/net.*` | Ethernet W5500 et WiFi client, point d'accès d'installation et de secours, mDNS, serveur TCP, diffusion UDP, envoi UDP vers MarineTraffic |
| `src/usb_out.*` | Port COM USB natif |
| `src/provision.*` | Réglage par l'USB (protocole `#AISGW`, page d'installation) |
| `src/auth.*` | Mot de passe et sessions de la console |
| `src/webui.*` | Console : connexion, page de configuration et d'état, `/status.json` |
| `src/display.*` | Écran OLED optionnel, détection automatique |
| `src/notify.*` | Notifications (RAM, regroupées par sujet) |
| `src/pgn_inventory.*` | Inventaire des PGN et détection des PGN inconnus |
| `src/pgn_db.*`, `src/pgn_lookup.cpp` | Noms des PGN et des fabricants, générés depuis CANboat (`tools/gen_pgn_db.py`, licence Apache 2.0) |
| `src/logbuf.*`, `src/log.h` | Journal (console série + RAM + fin du démarrage précédent en mémoire RTC) |
| `src/diag.*` | Archive de diagnostic, informations système, dernier plantage, historique récent des bus |
| `src/capture.*` | Capture du trafic (profils, filtres, compteurs, seuils d'arrêt) dans LittleFS |
| `lib/diag/` | `ZipStream` : archive ZIP au fil de l'eau (C++ portable, testée sur PC) |
| `src/ui.*` | LED RGB et bouton BOOT |
| `src/io.*` | Entrées DI, sorties DO (TCA9554), tâche temps réel des alarmes |
| `lib/alarm/` | Logique des alarmes (anti-rebond, NO/NF, temporisation, acquittement, compteur ; C++ portable, testée sur PC) |
| `src/i2c_bus.*` | Bus I2C partagé entre tâches (verrou) |
| `src/buzzer.*`, `src/rtc.*`, `src/sdcard.*` | Buzzer (piloté par la tâche des alarmes), horloge PCF85063, carte microSD |
| `tools/installer/` | Page d'installation (Chrome / Edge) et copie d'esptool-js |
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

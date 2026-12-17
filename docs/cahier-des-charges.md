# Cahier des charges : passerelle marine ESP32-S3

Version 1.3 du 2026-12-17 (v1 complétée par D10 : le Waveshare seule carte, D11 : journaux et boîte noire, D12 : installation par le navigateur ; v1.3 : D5 revue, alertes des téléphones par FCM sans contenu et par liaison locale, D14 : point d'accès permanent), issue du document de travail « Passerelle marine ESP32-S3 : architecture et câblage » (https://claude.ai/artifact/FKZbSs7TenN2PoaT1xkde5). Toute déviation est proposée, justifiée, puis notée dans `docs/decisions.md`.

**D5 revue (2026-12-17).** Le module n'envoie plus rien à ntfy. Les téléphones sont prévenus par la liaison locale (WiFi du bord ou point d'accès permanent du module) et, à distance, par le VPS : réveil par Firebase Cloud Messaging sans contenu, l'alerte chiffrée étant lue ensuite. Là où ce cahier parle de ntfy pour les téléphones, lire ces canaux ; ntfy reste l'outil d'alerte du VPS lui-même.

## Point de départ : les projets existants

Le projet ne part pas de zéro. Le firmware **openAIS2WifiGateWay4MarineTraffic v0.4** (`C:\dev\openAIS2WifiGateWay4MarineTraffic`) tourne déjà sur un ESP32-S3 et couvre une bonne partie de la passerelle. Le module industriel Waveshare ESP32-S3-POE-ETH-8DI-8DO devient la **seule plateforme matérielle** de ce firmware (D10) : on ne fabrique pas de carte, et la carte porteuse v1 est abandonnée.

| Existant | Ce qui est déjà fait | Ce qu’on en reprend |
| --- | --- | --- |
| openAIS2WifiGateWay4MarineTraffic, firmware v0.4 (ESP32-S3-DevKitC-1U, PlatformIO, pioarduino) | Écoute NMEA 2000 (bibliothèque de Timo Lappalainen), 2 entrées 0183, AIS N2K vers `!AIVDM` testé avec pyais (33 cas), notre bateau chez MarineTraffic (4 modes), 3 destinations UDP avec dédoublonnage, console web, `boat.toml`, notifications locales, archive de diagnostic, capture du trafic, partitions OTA 2 × 2 Mo | Tout le code, porté sur la carte Waveshare (environnement PlatformIO `waveshare8di8do`, broches et capacités dans `pins_waveshare8di8do.h`) |
| Carte porteuse v1 du même projet, abandonnée (D10), dans l’historique git | Entrées 0183 optocouplées, sorties THVD1450, CAN isolé ADM3053, alimentation 9-36 V isolée, aucun lien galvanique avec le bateau | Ses règles d’isolation et de protection servent de référence pour juger le Waveshare |
| VPS OVH `server-23.rf-diy.com` (dépôt privé `openRemoteTRX-vps`) | Debian 13, paquets Debian seulement, Caddy, durcissement (SSH par clé, nftables, fail2ban), `deployer.sh`, un nom DNS par service, journaux aux adresses IP masquées, alertes ntfy, sauvegardes | La passerelle bateau y devient un service de plus, avec son propre nom |
| Relais `relay.rf-diy.com` (dépôt privé `openRemoteTRX-relay`) | « Boîte aux lettres » PHP 8.4 + SQLite qui authentifie des appareils par clé Ed25519, appairage par code d’invitation, aucune adresse IP en base | Le même modèle pour relier le module et l’application |
| Mise à jour signée d’openRemoteTRX (`trxstation/update/`) | Paquets signés Ed25519, vérifiés par le code déjà installé avant toute installation | La même signature pour le firmware |
| Application Android openRemoteTRX (Kotlin, Jetpack Compose, modules `:protocol` et `:logic`, 4 langues, compte Play Console) | Chaîne de construction, publication, traductions | La même pile pour l’application du bateau |
| ntfy | Alertes de la station et du VPS | Canal d’alerte du bateau, sans service Google de plus |

Le dossier `openAIS2WifiGateWay4MarineTraffic` n’est pas un dépôt git aujourd’hui. Le mettre sous git, et sur GitHub, est la première chose à faire avant d’y ajouter la carte Waveshare.

## Synthèse

Le module ESP32-S3-POE-ETH-8DI-8DO peut porter les quatre fonctions du projet. Il s’écrit avec un firmware entièrement libre, il héberge une console web de paramétrage et il se met à jour par internet depuis un dépôt GitHub. Le code de démo Waveshare ne sert qu’à relever le brochage. Le firmware de base est celui d’openAIS2WifiGateWay4MarineTraffic, auquel on ajoute les fonctions qui manquent.

- **Programmation :** en C++ avec PlatformIO (VS Code) ou l’IDE Arduino, sur le cœur Arduino-ESP32 3.x (ESP-IDF 5.x en dessous). On a accès à tout : CAN (TWAI), UART, Ethernet W5500, WiFi, BLE, carte SD, RTC, buzzer, flash. Le premier flash se fait par l’USB-C. Les suivants passent par le réseau.
- **Liberté :** totale. Aucun verrou constructeur, aucun cloud imposé. Le seul engagement à prendre est de garder le chargeur de démarrage (bootloader) d’origine, qui gère les deux partitions de mise à jour.
- **Console web :** oui. Les pages (HTML, CSS, JS compressés) sont stockées dans la flash (LittleFS) et servies par l’ESP32, avec un rafraîchissement en direct par WebSocket. On y accède depuis le téléphone sur le WiFi du bord, ou par l’Ethernet.
- **Mises à jour depuis GitHub :** oui. GitHub Actions compile le firmware à chaque version publiée, le signe et le dépose dans les Releases. L’ESP32 vérifie s’il existe une nouvelle version, la télécharge, contrôle la signature puis redémarre dessus. Si la nouvelle version ne démarre pas correctement, il revient tout seul à l’ancienne.

Les ressources suffisent largement. L’ESP32-S3 a deux cœurs à 240 MHz. Le module embarque 16 Mo de flash et 8 Mo de PSRAM (N16R8, relu sur la carte le 2026-12-16), soit deux partitions firmware de 6 Mo et environ 3 Mo pour la console web et les journaux.

## Architecture matérielle et câblage

La carte est au centre de l’installation : les bus de navigation à droite, l’alimentation et les capteurs à gauche, internet au-dessus et l’alarme locale en dessous.

```
                 Services internet  <--internet-->  Routeur Starlink/4G  <--WiFi-->  Téléphone
                 (MarineTraffic UDP,                       ^
                  ntfy, GitHub)                            | Ethernet W5500 ou WiFi
                                                           v
 Alimentation bord --7-36 V-->  +--------------------------------+ <--CAN isolé-->  Réseau NMEA 2000
 (batterie 12/24 V,             |  ESP32-S3-POE-ETH-8DI-8DO      |                  (Micro-C + T, 250 kbit/s)
  fusible 2 A + TVS,            |  CAN isolé (TWAI), RS485 isolé |
  DC-DC isolé)                  |  Ethernet, WiFi, BLE           | <--série 0183-->  NMEA 0183 (GPS 4800,
 Contacts secs --DI1 à DI8-->   |  8 DI, 8 DO, buzzer, SD, RTC   |                  AIS 38400, RS422 ajouté)
 (cale, fumée, quai, BMS…)      +--------------------------------+
                                               | DO1 à DO8, 500 mA
                                               v
                                 Alarme locale (sirène, feu, relais)
```

Les deux bus de navigation fonctionnent dans les deux sens. Les capteurs et l’alimentation ne font qu’entrer, et l’alarme locale ne fait que sortir.

| Raccordement | Broches ou bornes | Détail |
| --- | --- | --- |
| Alimentation | Bornier 7-36 V | Via fusible 2 A, TVS et, en 24 V, un DC-DC isolé. Le PoE et l’USB-C restent disponibles pour le banc d’essai. |
| NMEA 2000 | Bornes CAN H, CAN L, masse (TWAI GPIO2/3) | Dérivation Micro-C vers un T du réseau. Terminaison de la carte désactivée si elle existe. Blindage relié d’un seul côté. |
| NMEA 0183, port 1 | Bornes RS485 A/B (GPIO17/18, sens GPIO21) | Réception d’une source, par exemple l’AIS en 38400. A vers NMEA+, B vers NMEA−. |
| NMEA 0183, port 2 | Module RS422 isolé sur les bornes à vis RXD et TXD (UART0, GPIO43/44), ou IO0 et IO1. GPIO0 sert au démarrage (bouton BOOT) : ne pas y mettre une entrée qui pourrait être à 0 à la mise sous tension | Réception et émission, par exemple vers le traceur ou le pilote. |
| Contacts secs | DI1 à DI8 et leur commun | Un contact par alarme, de préférence normalement fermé. |
| Alarme locale | DO1 à DO8 (sorties en tirage, 500 mA) | Sirène et feu entre le +12 V et la sortie. Relais externe au-delà de 500 mA. |
| Réseau | RJ45 (W5500) ou WiFi | Vers le routeur Starlink ou un switch du bord. |

Le câblage exact des entrées (commun au + ou à la masse) et la tension maximale des sorties sont à vérifier sur le schéma Waveshare avant le premier branchement.

## Architecture logicielle

Le firmware est découpé en modules indépendants qui communiquent par un modèle de données central, le « bus interne ». Chaque source (NMEA 2000, NMEA 0183, entrées) y publie des valeurs normalisées : position, cap, vitesse, cibles AIS, état des alarmes. Chaque consommateur (passerelle, alarmes, console web, notifications) s’y abonne. On peut ainsi ajouter une source ou une sortie sans toucher au reste.

| Module | Rôle | Tâche FreeRTOS / cœur | Bibliothèques |
| --- | --- | --- | --- |
| `n2k` | Lecture et émission NMEA 2000 sur le CAN, adresse auto-réclamée | Tâche haute priorité, cœur 1 | NMEA2000 + NMEA2000\_esp32xx (Timo Lappalainen) |
| `nmea0183` | Lecture et émission des phrases 0183 sur RS485 et ports ajoutés | Une tâche par port, cœur 1 | NMEA0183 (Timo Lappalainen) ou parseur maison |
| `gateway` | Conversion 2000 vers 0183 et 0183 vers 2000, filtres et règles anti-boucle | Cœur 1 | Exemples NMEA2000ToNMEA0183 et inverse |
| `ais_forward` | Envoi des trames !AIVDM en UDP vers MarineTraffic et autres collecteurs | Cœur 0 | AsyncUDP |
| `anchor` | Alarme de mouillage : position, rayon, filtrage, temporisation | Cœur 1, 1 Hz | Maison |
| `io_alarms` | Lecture des 8 entrées avec anti-rebond, règles, sorties et buzzer | Cœur 1, 20 Hz | Maison, TCA9554 pour les sorties |
| `notify` | File d’envoi vers ntfy, Pushover, Telegram, avec reprise si internet coupé | Cœur 0 | HTTPClient + TLS |
| `net` | Ethernet prioritaire, WiFi client en secours, point d’accès de secours | Cœur 0 | ETH (W5500), WiFi |
| `web` | Console de paramétrage, API REST, WebSocket temps réel | Cœur 0 | ESPAsyncWebServer, ArduinoJson |
| `ota` | Vérification et installation des versions GitHub | Cœur 0, à la demande | esp\_https\_ota, mbedTLS |
| `config` | Paramètres en JSON dans LittleFS, valeurs par défaut, sauvegarde | Partagé | LittleFS, ArduinoJson |
| `log` | Journaux longue durée, boîte noire de 24 h et événements sur carte SD, horodatés par la RTC et le GPS (voir « Journal de navigation et boîte noire ») | Cœur 0 | SD\_MMC, PCF85063 |

Les fonctions temps réel (bus, alarmes) tournent sur le cœur 1. Tout ce qui touche au réseau tourne sur le cœur 0, si bien qu’une coupure Starlink ou une page web lente ne retarde jamais une alarme. Un chien de garde matériel redémarre la carte si une tâche se bloque.

**Déjà dans le firmware v0.4 :** lecture N2K (`n2k_can`), entrées 0183 (`nmea0183_in`), envoi AIS et dédoublonnage (`hub`, `net`), notre bateau (`ownship`), console web (`webui`, serveur web synchrone d’arduino-esp32), configuration en NVS exportée en `boat.toml` (`config`), journal, diagnostic et capture (`logbuf`, `diag`, `capture`). **À ajouter :** mode nœud N2K pour émettre (address claim) et conversions vers le 0183, alarme de mouillage, entrées et sorties du Waveshare (TCA9554), Ethernet W5500, liaison avec le VPS, OTA. Le passage à un serveur web asynchrone et le réseau dans une tâche dédiée sont déjà notés dans la liste « Reste à faire » du firmware.

## Console web de paramétrage

La console est une petite application web servie par l’ESP32 lui-même, sans dépendance à internet. Elle s’ouvre à l’adresse `http://passerelle.local` (mDNS) ou à l’adresse IP fixe de la carte.

**Installation (D12).** Une page web d'installation, ouverte dans Chrome ou Edge sur un ordinateur, flashe la carte par le câble USB (Web Serial, esptool-js), puis lui envoie par le même câble le WiFi du bord et le mot de passe de la console. Elle affiche ensuite l'adresse de la console et le point d'accès de secours. Il n'y a ni point d'accès ouvert ni mot de passe d'usine : avoir le câble en main suffit pour régler le module. Ensuite, le module est client du WiFi du bord ; son point d'accès ne s'allume qu'à l'installation, en secours (aucun réseau depuis 2 min) ou sur un appui de 3 s sur le bouton BOOT. Un appui de 10 s remet la configuration d'usine.

**Bord sans routeur (D14).** Un réglage « point d'accès permanent » garde le point d'accès du module allumé en continu, avec ou sans WiFi du bord (point d'accès et client en même temps). Les téléphones s'y connectent et gardent leur 4G ou 5G pour internet ; l'application ouvre sa liaison locale sur ce WiFi. Sans réseau du bord, le module n'a pas internet : ni agrégateurs ni VPS, mais l'alarme locale et les téléphones à bord fonctionnent. Protégé par WPA2 et le mot de passe unique tiré au premier démarrage, en plus du chiffrement de bout en bout. Le Bluetooth Low Energy reste une option pour plus tard.

**Pages proposées**

- **Tableau de bord :** position, cap, vitesse, état du réseau (Ethernet, WiFi, internet), nombre de cibles AIS reçues, trames par seconde sur chaque bus, état des 8 entrées et sorties.
- **Mouillage :** bouton « Mouiller ici », rayon, carte simple avec le cercle et la trace, armement et désarmement.
- **Alarmes :** nom et logique de chaque entrée (contact normalement ouvert ou fermé), temporisation, priorité, sortie et buzzer associés, destinataires des notifications. Historique des alarmes avec acquittement.
- **Passerelle :** vitesse de chaque port 0183, sens des conversions, liste des phrases et des PGN autorisés.
- **Réseau et services :** WiFi, Ethernet, identifiants MarineTraffic (adresse et port UDP), jetons ntfy, Pushover ou Telegram.
- **Système :** version, recherche de mise à jour, sauvegarde et restauration de la configuration en JSON, redémarrage, journal.

**Choix techniques**

- Serveur : ESPAsyncWebServer, qui ne bloque pas les autres tâches. Une API REST en JSON (`/api/config`, `/api/status`, `/api/alarms`) et un WebSocket `/ws` qui pousse l’état en direct.
- Interface : une page unique en HTML et JavaScript léger (Preact ou Alpine.js), compressée en gzip, qui pèse environ 100 à 200 Ko dans LittleFS. Elle est construite par la même chaîne GitHub que le firmware.
- Sécurité : mot de passe obligatoire à la première connexion, session par jeton, modification de configuration refusée sans authentification. Pas d’exposition sur internet : pour un accès à distance, passer par un VPN (Tailscale ou WireGuard sur un routeur) plutôt que d’ouvrir un port sur la box Starlink.
- Accès de secours : si aucun réseau connu n’est joignable au démarrage, ou si l’on maintient l’entrée 8 au démarrage, la carte ouvre son propre point d’accès WiFi (`Passerelle-XXXX`) avec un portail captif vers la console.
- Configuration stockée dans `config.json` sur LittleFS, validée avant écriture, avec une copie de la version précédente pour revenir en arrière.

## Mises à jour depuis GitHub

Les mises à jour passent par les Releases GitHub, avec signature et retour automatique à l’ancienne version. Elles ne s’installent jamais seules : la carte signale qu’une version existe, et c’est toi qui la lances depuis la console. Ainsi, aucune mise à jour ne tombe pendant un mouillage ou une navigation.

**Côté GitHub**

1. Le dépôt contient le firmware (PlatformIO) et l’interface web.
2. Quand tu crées une étiquette de version (par exemple `v1.4.0`), GitHub Actions compile le firmware et l’image LittleFS de la console.
3. L’action signe les deux fichiers en Ed25519, comme la mise à jour signée d’openRemoteTRX (`trxstation/update/signing.py`), avec une clé privée stockée dans les secrets du dépôt. La clé publique est intégrée dans le firmware.
4. L’action publie une Release avec `firmware.bin`, `littlefs.bin`, leurs signatures et un `manifest.json` (version, taille, empreinte SHA-256, version minimale requise).

**Côté carte**

1. Une fois par jour, ou sur le bouton « Vérifier » de la console, la carte lit l’API `releases/latest` du dépôt en HTTPS.
2. Si la version est plus récente, la console affiche le numéro et les notes de version.
3. Sur ta validation, la carte télécharge `firmware.bin` dans la partition libre (schéma A/B), calcule l’empreinte et vérifie la signature. Une signature fausse annule tout.
4. Elle redémarre sur la nouvelle version, qui démarre en mode « à l’essai ».
5. La nouvelle version contrôle ses fonctions (CAN actif, configuration lue, réseau). Si tout va bien dans les 60 secondes, elle se valide. Sinon, le chargeur de démarrage revient automatiquement à la version précédente.
6. L’image de la console web (`littlefs.bin`) suit le même chemin, après sauvegarde de `config.json`.

**Points d’attention**

- Un dépôt **public** est le plus simple. Un dépôt privé impose de stocker un jeton GitHub en lecture seule sur la carte, ce qui est faisable mais moins sûr.
- Le téléchargement d’environ 1,5 Mo est négligeable sur Starlink. Il faut le faire au port, alimentation stable.
- Le certificat racine de GitHub est inclus dans le firmware. Il faut le maintenir à jour d’une version à l’autre.
- Le flash par USB-C reste toujours possible en cas de problème grave.
- La signature du firmware (Secure Boot) et le chiffrement de la flash existent sur l’ESP32-S3. Ils sont irréversibles une fois activés, donc à garder pour plus tard, une fois le projet stabilisé.

## Fonctions du bord

### Passerelle NMEA 0183 et NMEA 2000

La passerelle traduit les données de navigation courantes dans les deux sens, avec une règle anti-boucle : une donnée venue d’un bus n’est jamais renvoyée vers ce même bus.

| Donnée | NMEA 0183 | NMEA 2000 (PGN) |
| --- | --- | --- |
| Position, heure | RMC, GGA, GLL, ZDA | 129025, 129029, 126992 |
| Route et vitesse fond | RMC, VTG | 129026 |
| Cap | HDG, HDT | 127250 |
| Vent | MWV | 130306 |
| Profondeur | DPT, DBT | 128267 |
| Vitesse surface, loch | VHW, VLW | 128259, 128275 |
| Température eau | MTW | 130310, 130312 |
| AIS classes A et B | !AIVDM, !AIVDO | 129038, 129039, 129794, 129809, 129810 |

Le bus NMEA 2000 tourne à 250 kbit/s. La carte se déclare comme une passerelle avec son propre nom NMEA et réclame une adresse automatiquement. En 0183, chaque port a sa vitesse : 4800 bauds pour un GPS ou un sondeur classique, 38400 pour un AIS.

### Envoi AIS vers MarineTraffic

L’ESP32 renvoie en UDP chaque trame AIS brute (!AIVDM) reçue, sans la modifier. MarineTraffic fournit l’adresse et le port de réception une fois ta station déclarée sur leur site. On peut ajouter d’autres collecteurs (AISHub, VesselFinder) dans la même liste.

- Si l’AIS arrive par le NMEA 2000, la carte reconstruit les trames !AIVDM à partir des PGN.
- La position du bateau (!AIVDO) n’est pas envoyée par défaut. C’est une option à activer, à éviter si tu veux rester discret au mouillage.
- Si internet est coupé, les trames sont perdues. C’est acceptable pour MarineTraffic, qui attend du temps réel.

### Alarme de mouillage

L’alarme se déclenche quand le bateau sort du cercle choisi autour de l’ancre, de manière durable.

1. « Mouiller ici » enregistre la position actuelle. On peut corriger le point de l’ancre selon la longueur de chaîne et le cap.
2. La carte lit la position chaque seconde et calcule la distance à l’ancre.
3. Une moyenne glissante sur 10 à 20 secondes écarte les sauts du GPS.
4. L’alarme part si la distance reste au-dessus du rayon pendant 30 secondes (réglable).
5. Une alarme « perte GPS » part si aucune position valide n’arrive pendant 60 secondes.
6. Elle déclenche le buzzer, une sortie (sirène ou feu) et une notification. Elle continue de sonner jusqu’à l’acquittement.

Le point faible est l’absence d’internet. Le buzzer et la sirène locale doivent donc toujours suffire à réveiller l’équipage à bord.

### Zone de mouillage : cercle ou polygone

La zone surveillée se dessine sur la carte de l’application, et c’est le module qui fait le calcul.

- **Zone autorisée :** un cercle autour de l’ancre, ou un polygone libre qui suit la forme du mouillage (anse étroite, chenal à laisser libre).
- **Zones dangereuses :** zéro, un ou plusieurs polygones à ne jamais toucher (roches, haut-fond, plage, cercle d’évitage d’un voisin). Elles déclenchent l’alarme plus tôt, avec une marge réglable.
- **Taille du bateau prise en compte :** la position GPS est corrigée de l’emplacement de l’antenne (déjà saisi dans le firmware v0.4 pour l’AIS), et l’alarme part quand l’étrave ou la poupe approche la limite, pas seulement l’antenne.
- **Calcul sur le module :** test « point dans le polygone » et distance au bord, chaque seconde, avec la même moyenne glissante et la même temporisation que pour le cercle. Les zones sont envoyées signées par le téléphone du skipper et gardées dans la flash.
- **Limites :** 16 sommets par polygone et 8 zones dangereuses suffisent largement et restent légers pour l’ESP32.

### Alarmes de vent et de mouvement

Ces alarmes complètent la position, car elles préviennent souvent avant que le bateau ne sorte de sa zone.

| Alarme | Source | Déclenchement conseillé (réglable) |
| --- | --- | --- |
| Vent fort | Vent vrai, N2K 130306 ou 0183 MWV | Vent moyen sur 10 minutes au-dessus d’un seuil, ou rafale au-dessus d’un second seuil |
| Bascule du vent | Même source | Direction moyenne qui tourne de plus de 60° en 30 minutes : le bateau va éviter et l’ancre peut décrocher |
| Bateau qui chasse | Position, route et vitesse fond | Vitesse fond moyenne au-dessus de 0,8 nœud dans une direction constante pendant plus de 60 secondes. L’évitage normal fait des allers-retours ; le dérapage va toujours dans le même sens |
| Lacet anormal | Cap, N2K 127250 ou 0183 HDG | Variation rapide et répétée du cap, signe que l’ancre ne tient plus ou que le bateau tosse |
| Profondeur | N2K 128267 ou 0183 DPT | Profondeur sous le minimum (marée basse) ou au-dessus du maximum (bateau sorti de la zone) |
| Batterie | N2K 127508 ou mesure de tension | Tension sous un seuil, car un module éteint ne surveille plus rien |

Les seuils sont proposés selon la taille du bateau et réglables dans l’application. Chaque alarme a sa temporisation pour ne pas réveiller l’équipage sur une seule rafale.

### Centrale inertielle (IMU)

Le Waveshare n’a pas d’IMU, mais il a un bus I2C (GPIO41 et GPIO42) déjà utilisé par l’expandeur des sorties (adresse 0x20) et l’horloge RTC. Un module **BNO085** (fusion des capteurs faite dans la puce, adresses 0x4A ou 0x4B, sans conflit) peut s’y ajouter. La photo de la carte montre que ce bus sort bien, à deux endroits : broches SCL et SDA du connecteur à 2 rangées, et bornes à vis SDA, SCL, GND. Un cavalier « NC / USB-OUT » est placé juste au-dessus de ces bornes ; son rôle est à confirmer sur le schéma Waveshare avant d’y brancher l’IMU. L’I2C supporte mal les longs câbles : au-delà de 30 à 50 cm, placer l’IMU près du boîtier ou utiliser le BNO085 en liaison série.

Avant d’ajouter un capteur, le module lit d’abord l’attitude déjà présente sur le NMEA 2000 (PGN 127257, roulis et tangage), que donnent souvent le pilote ou le compas.

| Mesure de l’IMU | Ce qu’elle détecte |
| --- | --- |
| Roulis et tangage, amplitude et période | Houle ou ressac qui rentre dans le mouillage ; confort de la nuit |
| Gîte qui augmente lentement sans vent | Échouage à marée descendante |
| Choc bref et fort | Contact avec un autre bateau, un ponton ou le fond |
| Petites vibrations, bateau calme | Quelqu’un qui monte à bord, en complément de l’alarme d’intrusion sur contact sec |
| Cap magnétique | Cap de secours si aucun compas n’est sur le bus |

Le capteur se fixe solidement, près du centre du bateau et loin des masses métalliques et des câbles de forte intensité.

### Alarmes sur contacts secs

Chaque entrée a un nom, une logique (normalement ouvert ou normalement fermé), une temporisation, une priorité et une action. Le câblage en normalement fermé est à préférer pour les alarmes importantes : un fil coupé déclenche l’alarme au lieu de la masquer.

| Entrée | Exemple d’usage | Logique conseillée | Temporisation |
| --- | --- | --- | --- |
| DI1 | Niveau haut de cale | Normalement fermé | 5 s |
| DI2 | Pompe de cale en marche | Normalement ouvert | Compteur de cycles, alerte si plus de 4 par heure |
| DI3 | Détecteur de fumée ou de gaz | Normalement fermé | Immédiate |
| DI4 | Présence du courant de quai | Normalement ouvert | 30 s |
| DI5 | Ouverture de la descente (intrusion) | Normalement fermé | 10 s, active quand armée |
| DI6 | Alarme du chargeur ou du BMS | Normalement ouvert | 10 s |
| DI7 | Libre | Selon besoin | Selon besoin |
| DI8 | Acquittement par bouton, ou mode secours au démarrage | Normalement ouvert | Immédiate |

Les sorties Darlington (500 mA en tirage) commandent la sirène, un feu flash ou un relais externe pour un appareil plus puissant.

### Journal de navigation et boîte noire

Deux niveaux d’enregistrement sur la carte microSD (D11). La tâche `log` écrit depuis le cœur 0, par un tampon en PSRAM vidé toutes les 30 à 60 s : une carte lente, pleine ou absente ne retarde jamais une alarme, et une coupure d’alimentation fait perdre au plus la dernière minute. Les trames du simulateur ne sont jamais enregistrées.

**Journaux longue durée** : filtrés pour rester lisibles et légers, conservés des mois. Durée de conservation réglable ; au-delà d’un seuil d’occupation de la carte, les plus anciens sont effacés.

- **Journal du bateau** : l’état du bateau échantillonné, une ligne CSV par point : heure UTC, position, SOG, COG, cap, vitesse surface, profondeur, AWA/AWS, TWA/TWS calculés, pression, température de l’eau (seulement les données présentes sur les bus). Cadence selon l’allure : 10 s en route, 5 min au mouillage ou au port ; une ligne immédiate sur un changement net (COG de plus de 10°, SOG de plus de 1 nœud, rafale). Seuils réglables. Export GPX de la trace.
- **Journal AIS** : les phrases `!AIVDM` d’origine, horodatées par un bloc TAG NMEA (relisibles par OpenCPN et pyais). Au plus une position par navire toutes les 60 s ; données statiques une fois par jour ou quand elles changent ; filtres de distance et de type (classe A, classe B, aides à la navigation, SAR, stations de base). Un navire en approche (CPA sous un seuil) est enregistré à pleine cadence.
- **Événements** : alarmes, mouillage, démarrages, pannes, comme le journal actuel.

**Boîte noire** : 24 h glissantes à pleine précision, comme un enregistreur de vol, pour comprendre un sinistre (approche d’un navire, rafales, changements de direction, chasse au mouillage).

- Tout le trafic brut horodaté : AIS et 0183 à pleine cadence, toutes les trames NMEA 2000 (format candump), changements des entrées DI et des sorties DO. Liste réglable de PGN à exclure.
- Un fichier par heure ; les fichiers de plus de 24 h sont effacés.
- Sur incident (alarme de mouillage, contact sec, CPA faible, bouton de la console), les 24 h précédentes et l’heure qui suit sont figées dans un dossier que l’effacement automatique ne touche jamais.
- Volume estimé de 2 à 3 Go par 24 h avec un bus NMEA 2000 chargé, à mesurer sur le bateau : microSD industrielle de 32 Go.

**Confidentialité** : ces fichiers contiennent notre trace complète et l’historique de navires identifiés par leur MMSI. Ils restent sur la carte SD, ne sont jamais envoyés au VPS ni à un tiers, se téléchargent depuis la console locale, et l’archive de diagnostic les masque par défaut.

### Notifications sur mobile

Les trois services fonctionnent sur Android et iOS et se pilotent par un simple appel HTTPS depuis l’ESP32. Une file d’attente garde les messages en mémoire et les renvoie dès le retour d’internet.

| Service | Coût | Points forts | Limites |
| --- | --- | --- | --- |
| ntfy | Gratuit, serveur public ou auto-hébergé | Simple, priorité « urgente » qui sonne fort | Sujet public par défaut, à protéger par un nom long ou un jeton |
| Pushover | Achat unique d’environ 5 $ par plateforme | Priorité « urgence » qui répète jusqu’à l’acquittement, contourne le mode silencieux | Service payant tiers |
| Telegram | Gratuit | Messages à plusieurs personnes, commandes possibles (« /etat ») | Sonnerie moins insistante |

Je recommande ntfy, déjà utilisé par la station openRemoteTRX et par le VPS : priorité maximale pour l’alarme de mouillage, priorité normale pour l’information. Pushover reste une option si une alerte qui se répète jusqu’à l’acquittement devient nécessaire.

## Accès à distance et application Android

Ton VPS OVH existant (`server-23.rf-diy.com`, qui porte déjà la diffusion et le relais d’openRemoteTRX) est la bonne pièce centrale. Le module et l’application s’y connectent tous les deux en sortie, ce qui fonctionne aussi bien par Starlink que par la 4G, sans rien ouvrir sur le bateau.

Starlink et les opérateurs 4G partagent une même adresse publique entre de nombreux clients (CGNAT). On ne peut donc pas joindre le module directement depuis internet. Le module ouvre une connexion permanente vers le VPS, et l’application ne parle qu’au VPS.

```
 À bord                              VPS server-23 (nom dédié)                Téléphone Android
 ESP32-S3 (client MQTT TLS)          Caddy HTTPS 443  <--HTTPS, WebSocket-->  Application
      |                              Mosquitto (WebSocket 443)                (consultation, réglages)
 Routeur Starlink/4G --MQTT TLS-->   Service bateau (appairage, SQLite)
   (connexion sortante)              Envoi push ntfy  --push ntfy-->          Alerte plein écran
```

Les données montent du bateau vers le VPS, et les commandes de l’application redescendent par la même connexion. Les alertes partent du VPS vers le téléphone en push.

### Rôle du VPS

| Élément | Rôle | Remarque |
| --- | --- | --- |
| Nom dédié, par exemple `bord.rf-diy.com` | Adresse du service, comme `relay.rf-diy.com` pour le relais | Même machine que `server-23` ; un déménagement ne sera qu’un changement de DNS |
| Caddy (déjà en place) | Bloc de site à part avec sa directive `log` et ip\_mask, certificat automatique | Rien à ouvrir dans nftables si tout passe par le port 443 |
| Mosquitto (paquet Debian) | Broker MQTT derrière Caddy en WebSocket sur le port 443, un identifiant par module, droits limités à ses propres sujets | Le module s’y connecte en sortie depuis le bateau |
| Service bateau, sur le modèle du relais | Appairage par code d’invitation, enveloppes chiffrées en attente, relais des commandes signées, base SQLite en WAL sauvegardée chaque nuit (voir l’isolement entre skippers plus bas) | PHP 8.4-FPM comme le relais, ou Python bibliothèque standard comme orx-meta ; déployé par `deployer.sh` |
| Alertes | ntfy, déjà utilisé pour la station et le VPS | L’alerte « bateau hors ligne » part du VPS |

Le VPS actuel (2 cœurs, 3,8 Go) suffit largement. On reste fidèle à ses règles : paquets Debian seulement, code copié à un commit donné par `deployer.sh`, aucune adresse IP en base, et la vérification `sharedtodolist.rf-diy.com/health` après chaque déploiement.

### Échanges entre le module et le VPS

Le module utilise le client MQTT d’ESP-IDF (esp-mqtt), qui gère TLS, le transport WebSocket et la reconnexion automatique. Comme pour le monitoring d’openRemoteTRX, chaque module a une clé Ed25519 et s’appaire à ton compte par un code d’invitation.

| Sujet MQTT | Sens | Contenu | Fréquence |
| --- | --- | --- | --- |
| `bateau/<id>/etat` | Bateau vers VPS | Position, cap, vent, profondeur, entrées et sorties | Toutes les 10 s |
| `bateau/<id>/alarmes` | Bateau vers VPS | Déclenchement, fin, acquittement | Immédiat, livraison garantie (QoS 1) |
| `bateau/<id>/config` | Bateau vers VPS | Configuration complète | À chaque changement, conservée par le broker |
| `bateau/<id>/cmd` | VPS vers bateau | Armer ou désarmer le mouillage, rayon, réglages, acquittement | À la demande |
| `bateau/<id>/cmd/ack` | Bateau vers VPS | Résultat de chaque commande (acceptée ou refusée) | Après chaque commande |
| `bateau/<id>/en-ligne` | Broker | « hors ligne » publié automatiquement si la connexion tombe | Message de dernière volonté MQTT |

Le volume reste faible, de l’ordre de 3 Mo par jour, soit une centaine de Mo par mois en 4G. Si le bateau ne donne plus de nouvelles depuis 5 minutes, le VPS envoie lui-même une alerte « bateau hors ligne ». C’est une sécurité que le module seul ne peut pas offrir.

### Application Android

Je conseille Kotlin avec Jetpack Compose, la pile de l’application openRemoteTRX : même chaîne de construction, même organisation en modules (`:protocol`, `:logic`, `:app`), même catalogue de textes en 4 langues et même compte Play Console. Une version iOS pourra venir plus tard par Kotlin Multiplatform, en partageant `:protocol` et `:logic`.

- **Tableau de bord :** position, cap, vent, profondeur, état des entrées, avec l’heure de dernière mise à jour.
- **Mouillage :** carte OpenStreetMap avec l’ancre, le cercle et la trace. Armer, désarmer, changer le rayon.
- **Alarmes :** liste en cours, acquittement, historique, réglage de chaque entrée.
- **Réglages :** les mêmes que la console web locale.
- **Alerte (D5 revue) :** à bord, liaison locale directe avec le module (WiFi du bord ou point d'accès permanent), avec battement de cœur : sans nouvelles du module pendant la veille, le téléphone sonne lui-même (« liaison perdue ») ; bouton « je quitte le bord ». À distance, réveil par FCM en priorité haute, sans contenu. Notification sur un canal « alarme », sonore même en mode Ne pas déranger (restrictions d'Android 14 et suivants à vérifier). L'alerte est répétée jusqu'à l'acquittement, le premier acquittement l'arrête partout.

L’application peut être installée directement par fichier APK, ou diffusée en test interne sur Google Play (compte développeur à 25 $ une seule fois).

### Carte du mouillage

L’application affiche le mouillage sur un fond de carte au choix, avec le bateau, l’ancre, le cercle d’évitage, la trace et les voisins équipés d’AIS. Le moteur de carte est **MapLibre Native pour Android**, libre et sans clé, qui accepte toutes les sources ci-dessous et les superpose.

| Fond de carte | Gratuit ? | Conditions | Usage conseillé |
| --- | --- | --- | --- |
| OpenStreetMap ([règles d’usage des tuiles](https://operations.osmfoundation.org/policies/tiles/)) | Oui | Consultation normale autorisée ; téléchargement pour le hors-ligne interdit ; User-Agent propre à l’application ; cache d’au moins 7 jours ; mention « © OpenStreetMap contributors » visible | Fond par défaut, servi par notre VPS (voir plus bas) |
| OpenSeaMap ([wiki](https://wiki.openstreetmap.org/wiki/OpenSeaMap)) | Oui | Calque des marques maritimes (bouées, feux, chenaux) posé par-dessus OSM ; serveur bénévole, à ménager | Toujours activé au-dessus du fond choisi |
| Google Maps, plan ou satellite ([facturation du SDK Android](https://developers.google.com/maps/documentation/android-sdk/usage-and-billing)) | Oui pour l’affichage | Usage mobile illimité selon Google, mais clé d’API et compte de facturation obligatoires ; Google voit la zone consultée | Option, désactivée par défaut, pour la vue satellite du mouillage |
| Cartes marines du SHOM ([geoservices](https://services.data.shom.fr/support/en/node/8)) | À vérifier | Service WMTS public, mais les cartes raster officielles sont sous licence payante pour une application diffusée ([tarifs 2026](https://www.shom.fr/sites/default/files/2025-12/168_decision_Tarification_2026.pdf)) | Plus tard, après lecture de la licence ; pas dans la première version |

**Ce qui est dessiné**

- Notre bateau, orienté selon le cap, l’ancre, le cercle d’alarme (réglable en le tirant du doigt) et la trace des dernières heures.
- Les voisins AIS dans un rayon réglable (1 mille par défaut) : icône orientée selon la route, nom, longueur, vitesse, distance et âge de la dernière position. Un voisin en mouvement est coloré différemment d’un voisin à l’ancre.
- En option, une alerte « voisin qui se rapproche » quand la distance au plus proche passage descend sous un seuil.
- Les données AIS viennent du module, qui les reçoit déjà (firmware v0.4). Elles voyagent chiffrées avec le reste de l’état, une fois par minute, plus souvent en cas d’alarme.

**Confidentialité des tuiles.** Chaque tuile demandée à un serveur tiers lui révèle la zone où le skipper est mouillé. Pour respecter la règle « aucune fuite vers des tiers », les tuiles OSM et OpenSeaMap passent par un cache Caddy sur notre VPS : les serveurs d’OSM voient le VPS, jamais le skipper. C’est aussi ce que demande la règle d’usage d’OSM (cache et charge limitée). Google reste un choix explicite du skipper, avec un avertissement.

**Cache autour du mouillage.** À la création de l’alarme, l’application télécharge les tuiles dans un rayon de 3 km. La carte s’affiche alors sans réseau, et le serveur n’est plus sollicité pendant tout le mouillage. Deux réserves :

- **Pas depuis les serveurs d’OSM.** Leur règle interdit le préchargement d’une zone, même passant par notre VPS. Les tuiles doivent venir de notre propre source : des tuiles vectorielles fabriquées par nous à partir des extraits OSM (format PMTiles, servies par le VPS), avec les marques maritimes, qui sont déjà dans les données OSM (balises seamark). Plus besoin du serveur d’OpenSeaMap.
- **Volume.** En tuiles raster jusqu’au zoom 17, un disque de 3 km représente environ 900 tuiles par calque, soit une quinzaine de Mo. En vectoriel, le zoom 14 suffit (la carte s’agrandit sans perte au-delà) : une vingtaine de tuiles, moins de 1 Mo. C’est un argument de plus pour le vectoriel.

Google Maps ne permet pas ce préchargement libre ; l’option Google reste donc en ligne seulement.

La console web locale du module peut afficher la même carte avec Leaflet, pour un usage à bord sans l’application.

### Sécurité et fonctionnement dégradé

- Le module reste autonome. Les alarmes locales, le buzzer et la console web fonctionnent sans internet.
- L’application passe par l’API, jamais directement par le broker. Chaque utilisateur a un compte et un jeton.
- Le module vérifie chaque commande reçue (valeurs hors limites refusées) et répond par un accusé. Un désarmement du mouillage demande une confirmation dans l’application.
- Les commandes envoyées pendant une coupure sont périmées après 2 minutes, pour éviter qu’un vieil ordre s’applique au retour du réseau.

### Liaison 4G et Starlink

La carte n’a pas de modem 4G. Le plus simple est un routeur 4G qui sait basculer automatiquement entre Starlink et la 4G (Teltonika RUT241 ou RUTX11, par exemple). Le module voit un seul réseau, et la bascule est transparente pour lui.

Le VPS peut aussi servir de serveur VPN WireGuard. Le routeur s’y connecte, et ton téléphone avec WireGuard atteint alors la console web locale comme si tu étais à bord. C’est utile pour la maintenance, en complément de l’application.

## Plusieurs skippers : isolement des données

Le service sera partagé par de nombreux skippers sans lien entre eux. La règle de base est celle du relais d’openRemoteTRX : **le VPS est une boîte aux lettres qui ne peut pas lire ce qu’il transporte**. Les données d’un bateau sont chiffrées par le module et ne se lisent que sur les téléphones appairés à ce bateau. Même un VPS piraté, ou une erreur de droits, ne livre ni position ni réglage.

### Principes

1. **Un bateau = un espace fermé.** Le module tire au premier démarrage sa propre clé Ed25519 (signature) et X25519 (chiffrement). Son identifiant sur le VPS est une empreinte de sa clé, jamais le MMSI, le nom du bateau ou l’adresse e-mail du skipper.
2. **Appairage local et explicite.** Le premier téléphone s’appaire à bord, par un code ou un QR code affiché dans la console locale, comme le code d’invitation du monitoring. Les équipiers sont ajoutés ensuite par le skipper, avec un rôle et une durée (voir « Équipage : partager la surveillance »). Le module garde lui-même la liste des téléphones autorisés.
3. **Chiffrement de bout en bout.** État, positions, alarmes et configuration partent chiffrés (XChaCha20-Poly1305, comme le monitoring). Les commandes de l’application sont signées par le téléphone, et le module refuse toute commande d’un téléphone qu’il ne connaît pas, même si elle arrive par le VPS.
4. **Le VPS ne voit que le minimum :** identifiant, type de message, taille, heure. Aucune adresse IP en base, journaux aux adresses masquées, déjà la règle de `server-23`.
5. **Droits stricts sur le broker.** Un identifiant par module et par téléphone ; une règle Mosquitto limite chacun aux sujets de son bateau (`bateau/<id>/…`). Une demande hors de son espace est refusée et journalisée.
6. **Historique chez le skipper.** Les traces et l’historique des alarmes restent sur la carte SD du module et dans l’application. Le VPS ne garde que les messages en attente, chiffrés, quelques jours au plus.

### Fuites vers des tiers

| Point de fuite possible | Parade |
| --- | --- |
| Notifications ntfy | Serveur ntfy auto-hébergé sur le VPS (paquet Debian ou binaire unique), un sujet aléatoire et un jeton par téléphone, contrôle d’accès refusant tout par défaut. Le texte ne contient ni position ni nom de bateau, seulement « Alarme à bord, ouvrir l’application » ; les détails se lisent chiffrés dans l’application. Jamais le serveur public ntfy.sh. |
| MarineTraffic et autres agrégateurs | Envoi direct du module vers l’adresse propre à chaque skipper, jamais par le VPS. Notre bateau désactivé par défaut, comme dans le firmware v0.4. |
| Archive de diagnostic | L’option « Masquer l’identité et la position » du firmware v0.4 devient le réglage par défaut quand l’archive est envoyée au support. |
| Console locale | Mot de passe unique tiré au premier démarrage, aucun mot de passe d’usine commun à tous les modules. |
| Services tiers dans l’application | Aucun traceur, aucune statistique d’usage tierce, cartes OpenStreetMap chargées sans identifiant. |
| Mises à jour | Firmware identique pour tous, public et signé ; il ne contient aucune donnée de skipper. |

### Conséquences à accepter

- Le VPS ne peut pas déclencher lui-même une alarme de mouillage, puisqu’il ne lit pas les positions. Il sait seulement qu’un bateau ne donne plus signe de vie, et il envoie alors l’alerte « bateau hors ligne ».
- Un skipper qui perd tous ses téléphones appairés doit refaire l’appairage à bord. Personne, ni toi ni le VPS, ne peut lui rendre l’accès à distance.
- Le VPS pourra accueillir plusieurs centaines de bateaux sans peine : chaque bateau envoie quelques Mo chiffrés par jour.

### RGPD et hébergement

La position d’un bateau est une donnée personnelle de localisation. Ouvrir le service à d’autres skippers fait de toi le responsable du traitement.

- **Lieu d’hébergement :** `server-23` est au Canada. Le Canada bénéficie d’une décision d’adéquation de l’UE, mais un VPS OVH en France (Gravelines ou Roubaix) pour ce service simplifierait la conformité et rassurerait les skippers. C’est ta décision.
- **À prévoir :** page « Données envoyées » comme pour la station openRemoteTRX, politique de confidentialité, suppression du compte et purge immédiate des messages en attente, durées de conservation écrites.
- Avec le chiffrement de bout en bout, le VPS ne détient presque rien de lisible, ce qui réduit fortement le risque en cas de fuite.

### Tests d’isolement

Des tests automatiques dans le dépôt du service, sur le modèle des vecteurs de test du relais : un module ne peut ni lire ni écrire dans les sujets d’un autre bateau, un téléphone non appairé est refusé, une commande rejouée ou mal signée est rejetée, un compte supprimé ne laisse rien en base.

## Équipage : partager la surveillance

Le skipper raccorde les téléphones de ses équipiers par un QR code, pour une durée choisie, et peut retirer un accès à tout moment. Quand tout le monde est à terre, chaque équipier raccordé reçoit les alarmes et voit le bateau sur la carte.

### Rôles

| Rôle | Voir l’état et la carte | Recevoir les alarmes | Acquitter une alarme | Armer, désarmer, régler le mouillage | Réglages du module | Inviter, retirer |
| --- | --- | --- | --- | --- | --- | --- |
| Propriétaire (loueur ou armateur) | Oui | Au choix | Oui | Oui | Oui | Tous les rôles |
| Skipper | Oui | Oui | Oui | Oui | Oui, sauf réseau et mises à jour si un propriétaire existe | Équipiers et invités |
| Équipier | Oui | Oui | Oui | Au choix du skipper | Non | Non |
| Invité (famille à terre) | Oui | Au choix du skipper | Non | Non | Non | Non |

Le rôle de propriétaire n’existe que si le bateau est loué ou partagé. Pour un bateau privé, le skipper est aussi propriétaire.

### Raccorder un équipier

1. Sur son téléphone ou dans la console web locale, le skipper choisit « Ajouter un équipier », le rôle et la durée : jusqu’à une date, pour N jours, ou sans limite.
2. Un QR code s’affiche. Il contient l’identifiant du bateau, un code d’invitation à usage unique, valable 10 minutes, et la signature du skipper. Il ne donne accès à rien tout seul.
3. L’équipier scanne le QR code avec l’application et saisit son prénom. Son téléphone crée sa propre clé et envoie une demande chiffrée avec le code d’invitation, par le VPS.
4. Le skipper voit « Paul demande à rejoindre Albatros comme équipier jusqu’au 23/12 » et accepte. Cette double confirmation protège contre un QR code photographié par un tiers.
5. Le module vérifie la signature du skipper, inscrit Paul dans sa liste des membres avec son rôle et sa date de fin, puis lui transmet la clé de lecture du bateau. Le VPS crée son identifiant sur le broker et son sujet ntfy.

Un équipier déjà à bord peut aussi être raccordé sans internet, en scannant le QR code affiché par la console web locale.

### Durée de validité et charter

- **Le module fait foi.** Il garde la liste des membres et leurs dates de fin, et contrôle chaque demande. Son heure vient du GPS et de l’horloge RTC, donc l’expiration fonctionne même sans internet.
- **Le VPS suit.** À la date de fin, il supprime l’identifiant de l’équipier sur le broker et son sujet ntfy.
- **Prévenir avant.** L’équipier reçoit un rappel 24 heures avant la fin, et le skipper peut prolonger d’un geste.
- **Charter à équipage tournant :** le loueur, propriétaire, donne au skipper de la semaine un accès « skipper » du samedi au samedi. Ce skipper invite son équipage, et aucun accès qu’il crée ne peut durer plus longtemps que le sien. Au débarquement, tout l’équipage perd l’accès automatiquement, et le loueur garde le sien.

### Retirer un accès

- Depuis son téléphone, le skipper ouvre la liste de l’équipage (prénom, rôle, date de fin, dernière connexion) et touche « Retirer ». Depuis la console web locale, c’est la même liste, protégée par le mot de passe administrateur.
- Le retrait est immédiat sur le module. Il **change la clé de lecture** du bateau et la redistribue aux membres restants : un équipier retiré ne peut plus rien lire, même s’il avait gardé d’anciens messages ou une copie de sa clé.
- Un téléphone perdu ou volé se retire de la même façon.
- Le skipper ne peut pas se retirer lui-même s’il est le dernier administrateur, pour éviter de perdre la main sur le bateau.

### Surveillance à plusieurs

- Une alarme de mouillage part vers tous les membres qui ont « Recevoir les alarmes ».
- Le premier qui touche « Je m’en occupe » est affiché chez les autres : « Paul s’en occupe, 22 h 14 ». Les autres ne reçoivent plus de rappel.
- Sans prise en charge après 3 minutes, l’alarme est relancée chez tout le monde, puis toutes les 3 minutes jusqu’à l’acquittement.
- Chaque membre choisit ses heures de veille dans l’application, pour se partager la nuit sans réveiller tout l’équipage.
- Le journal du bateau garde qui a acquitté quoi et quand. Ce journal reste chiffré, visible des seuls membres.

## Matériel, étapes et risques

### Matériel complémentaire

| Élément | Rôle | Remarque |
| --- | --- | --- |
| Câble de dérivation Micro-C (M12) et T NMEA 2000 | Raccorder la carte au réseau NMEA 2000 | Ne pas alimenter la carte par le bus |
| 1 ou 2 transceivers RS422 isolés (module à base d’ADM2582E ou ISO3086) | Ports NMEA 0183 supplémentaires, réception et émission | Branchés sur GPIO43/44 ou sur le connecteur d’extension |
| Fusible 2 A + diode TVS (SMBJ33A) | Protection de l’alimentation | Au plus près du bornier d’entrée |
| Convertisseur DC-DC isolé 9-36 V vers 12 V, 10 W environ | Protection des pics en 24 V, suppression des boucles de masse | Fortement conseillé en 24 V |
| Coffret IP65 avec rail DIN et presse-étoupes | Protection contre l’humidité et le sel | Ajouter un sachet déshydratant |
| Vernis de tropicalisation | Protection de la carte | Masquer les connecteurs avant |
| Sirène ou buzzer 12 V, feu flash | Alarme locale sans internet | Branché sur une sortie Darlington |
| Câble Ethernet blindé ou adaptateur Ethernet Starlink | Liaison internet filaire | Sinon, WiFi |
| Carte microSD industrielle 32 Go | Journaux longue durée et boîte noire de 24 h | Indispensable pour la boîte noire |
| Récepteur AIS avec sortie NMEA | Source des trames AIS | Si le bord n’en a pas |

### Plan de réalisation

Le développement se fait par lots dans le dépôt public `Bob56fr/openAIS2WifiGateWay4MarineTraffic` (AGPL-3.0-or-later), avec une validation par lot.

1. **Lot 0, dépôt :** git, licence, `CLAUDE.md`, ce cahier des charges, journal ; environnement PlatformIO pour la carte Waveshare avec son fichier de broches et de capacités ; retrait de la DevKitC (D10).
2. **Lot 1, portage sur le Waveshare :** CAN sur GPIO2/3, entrée 0183 sur le RS485 (GPIO17/18, sens GPIO21), Ethernet W5500, LED RGB, buzzer, carte SD ; toutes les fonctions de la v0.4 vérifiées sur cette carte.
3. **Lot 2, entrées, sorties et alarmes :** 8 contacts secs (anti-rebond, logique, temporisation), sorties par le TCA9554, buzzer, acquittement, file d'attente des alertes (envoi aux téléphones aux lots 6 et 7, D5 revue).
4. **Lot 2b, journaux et boîte noire :** journaux longue durée filtrés, boîte noire de 24 h, figement sur incident, téléchargement et export GPX ; mesure des volumes réels sur le bateau.
5. **Lot 3, mises à jour :** GitHub Actions, Releases signées Ed25519, OTA A/B avec retour automatique, déclenchée depuis la console.
6. **Lot 4, passerelle complète :** mode nœud NMEA 2000, second port 0183 en RS422 sur les bornes RXD/TXD, conversions dans les deux sens, règles anti-boucle.
7. **Lot 5, mouillage :** cercle, polygones et zones dangereuses, alarmes de vent, de chasse et de profondeur, carte dans la console locale.
8. **Lot 6, service sur le VPS :** nom dédié, broker, appairage, chiffrement de bout en bout, réveil des téléphones par FCM sans contenu, tests d’isolement ; point d'accès permanent (D14).
9. **Lot 7, application Android :** tableau de bord, carte et cache, alarmes à plusieurs, gestion de l’équipage, liaison locale avec le module (WiFi du bord ou point d'accès permanent).
10. **Lot 8, bord :** IMU, coffret, protection d’alimentation, plusieurs semaines d’essais réels avant de compter sur l’alarme.

### Risques et parades

| Risque | Parade |
| --- | --- |
| Internet coupé la nuit, notification perdue | Buzzer et sirène locaux, file d’envoi qui reprend au retour du réseau |
| Mise à jour défaillante | Partitions A/B, retour automatique, installation seulement au port |
| Pic de tension en 24 V ou au démarrage moteur | Fusible, TVS, DC-DC isolé |
| Corrosion et humidité | Coffret IP65, vernis, embouts de câblage |
| Boucle de données entre les deux bus | Règle anti-boucle et filtres par phrase ou PGN |
| Console accessible par un tiers sur le WiFi | Mot de passe obligatoire, pas d’ouverture de port sur internet |
| Fausse alarme de mouillage | Moyenne glissante, temporisation, rayon réglé avec marge |

Les tensions maximales des entrées et des sorties et la présence d’une résistance de terminaison CAN sur la carte restent à confirmer sur le schéma Waveshare.

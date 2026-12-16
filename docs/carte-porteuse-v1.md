# Carte porteuse v1 — openAIS2WifiGateWay4MarineTraffic

Carte porteuse accueillant une **ESP32-S3-DevKitC-1U** (variante N8 ou N8R2 de préférence).

> À vérifier avant routage : le brochage ci-dessous correspond à la DevKitC-1 **v1.1** (guide utilisateur Espressif).
> Sur la v1.0, la LED RGB est sur GPIO48 ; sur la v1.1, elle est sur GPIO38. Aucune des deux n'est utilisée ici.

---

## 1. Schéma bloc

```
 ═════════════ DOMAINE PRIMAIRE (relié au négatif batterie) ═════════════

  J1 9–36 V ─► F1 PTC 1 A ─► Q1 anti-inversion ─► D1 TVS SMCJ36A ─► Filtre LC + 47 µF 50 V
                             (LM74700 + MOSFET)                              │
                                                                             ▼
                                                              ┌──────────────────────────┐
                                                              │ U1 DC-DC ISOLÉ 4:1       │
                                                              │ 9–36 V → 5 V, 5 W        │
                                     barrière ≥ 1,5 kV ······ │ (Traco TEN 5WI,          │
                                                              │  RECOM REC5 « wide in »)  │
                                                              └────────────┬─────────────┘
 ═════════════ DOMAINE FLOTTANT (GND ESP32, isolé de tout) ══════════════ │
                                                                           ▼
                                                     470 µF + 10 µF ─► D2 Schottky ─► +5V
                                                                                       │
                       ┌───────────────────────────────────────────────────────────────┴──┐
                       │                ESP32-S3-DevKitC-1U                          5V   │
                       │                                                       3V3 ─► +3V3 porteuse
  ░ isolé ░            │                                                                  │
  J2 0183 IN #1 ─► H11L1 ─► GPIO18  UART1 RX   (AIS 38400)                                │
  ░ isolé ░            │                                                                  │
  J3 0183 IN #2 ─► H11L1 ─► GPIO16  UART2 RX   (instruments 4800)                         │
                       │                                                                  │
  J4 0183 OUT #1 ◄─ THVD1450 ◄─ GPIO15  UART2 TX   (4800)                                 │
  J5 0183 OUT #2 ◄─ THVD1450 ◄─ GPIO17  UART1 TX   (38400, option)                        │
                       │                                                                  │
  ░ isolé N2K ░        │                                                                  │
  J6 M12 ─► CMC ─► NUP2105 ─► ADM3053 ◄─► GPIO5 CAN TX / GPIO4 CAN RX  (TWAI)             │
            120 Ω sur cavalier JP1 (ouvert par défaut)                                    │
                       │                                                                  │
  LED WiFi / 0183 / N2K / Internet ◄─ GPIO9 / 10 / 11 / 12      LED PWR sur +3V3          │
  SW1 config / reset usine ─► GPIO13                                                      │
  J7 écran / I2C   ◄─► GPIO47 SDA / GPIO21 SCL                                            │
                       │                                                                  │
  Antenne : u.FL ─► câble ─► SMA traversée ─► antenne WiFi 2,4 GHz extérieure             │
                       │                                                                  │
                       │  USB-C natif (GPIO19/20) ─► PC : COM NMEA0183 + COM N2K          │
                       │  USB-C UART  (GPIO43/44) ─► PC : flash / debug                   │
                       └──────────────────────────────────────────────────────────────────┘

  Option : R 1 MΩ // C 2,2 nF (classe Y) entre GND flottant et négatif primaire (voir §3.1)
```

Domaines de masse :

| Domaine | Référence | Isolé du négatif batterie ? | Isolé de la masse ESP32 ? |
|---|---|---|---|
| Primaire (entrée d'alimentation) | négatif batterie | — | Oui (DC-DC isolé) |
| ESP32 / USB / sorties 0183 / I2C | GND flottant | Oui (DC-DC isolé) | — |
| Entrées 0183 #1 et #2 | côté LED des optocoupleurs, flottant | Oui | Oui (optocoupleurs) |
| NMEA 2000 | GND_ISO (côté bus de l'ADM3053) | Oui | Oui (ADM3053, isoPower intégré) |

Conséquence : **la carte n'a aucun lien galvanique avec le bateau**. Brancher un PC sur l'USB, quelle que soit son
alimentation (batterie, adaptateur 12 V, chargeur secteur avec ou sans terre), ne crée qu'un seul lien de masse :
aucune boucle n'est possible par la carte. Les sorties 0183 sont, de fait, isolées elles aussi.

---

## 2. Affectation des broches

### Broches utilisées

| GPIO | Connecteur DevKitC | Fonction | Sens | Remarques |
|---|---|---|---|---|
| 4 | J1-4 | CAN RX (TWAI) | Entrée | ← ADM3053 RxD |
| 5 | J1-5 | CAN TX (TWAI) | Sortie | → ADM3053 TxD |
| 18 | J1-11 | UART1 RX — 0183 IN #1 (AIS, 38400) | Entrée | Sortie H11L1, rappel 4,7 kΩ au 3V3 |
| 17 | J1-10 | UART1 TX — 0183 OUT #2 (38400, option) | Sortie | → THVD1450 (U5) |
| 16 | J1-9 | UART2 RX — 0183 IN #2 (4800) | Entrée | Sortie H11L1, rappel 4,7 kΩ au 3V3 |
| 15 | J1-8 | UART2 TX — 0183 OUT #1 (4800) | Sortie | → THVD1450 (U4) |
| 9 | J1-15 | LED WiFi | Sortie | 1 kΩ série |
| 10 | J1-16 | LED activité 0183 | Sortie | 1 kΩ série |
| 11 | J1-17 | LED activité N2K | Sortie | 1 kΩ série |
| 12 | J1-18 | LED Internet / MarineTraffic | Sortie | 1 kΩ série |
| 13 | J1-19 | Bouton config / reset usine | Entrée | Rappel interne + 10 kΩ externe, 100 nF anti-rebond |
| 47 | J3-17 | I2C SDA (écran optionnel, extension) | E/S | Rappel 4,7 kΩ ; 3,3 V sur N8/N8R2 |
| 21 | J3-18 | I2C SCL (écran optionnel, extension) | Sortie | Rappel 4,7 kΩ |

### Broches réservées par la DevKitC (ne pas connecter sur la porteuse)

| GPIO | Raison |
|---|---|
| 19, 20 | USB natif (D−/D+) → ports COM NMEA vers le PC |
| 43, 44 | UART0 → convertisseur USB-UART (flash / debug) |
| 0 | Bouton BOOT, broche de configuration au démarrage |
| 3, 45, 46 | Broches de configuration au démarrage |
| 26 à 32 | Flash SPI (non sorties sur les connecteurs) |
| 35, 36, 37 | PSRAM octale sur les variantes R8 → laisser libres par précaution |
| 38 ou 48 | LED RGB embarquée (selon la révision) |
| 39 à 42 | JTAG matériel → laissés libres pour le débogage |

### Broches libres pour évolutions

GPIO 1, 2, 6, 7, 8, 14 (dont GPIO 1, 2, 6, 7 et 8 sont des entrées ADC1, utilisables avec le WiFi actif).

La mesure de la tension d'entrée prévue initialement sur GPIO1 est retirée : un diviseur relié à l'entrée 9–36 V
traverserait la barrière d'isolement (voir §3.1 pour les alternatives).

### Correspondance firmware (`pins.h`)

```c
#pragma once

// NMEA 2000 (TWAI)
#define PIN_CAN_TX        5
#define PIN_CAN_RX        4

// NMEA 0183
#define PIN_0183_IN1_RX   18   // UART1, AIS 38400
#define PIN_0183_OUT2_TX  17   // UART1, option 38400
#define PIN_0183_IN2_RX   16   // UART2, instruments 4800
#define PIN_0183_OUT1_TX  15   // UART2, 4800

// IHM
#define PIN_LED_WIFI      9
#define PIN_LED_0183      10
#define PIN_LED_N2K       11
#define PIN_LED_INTERNET  12
#define PIN_BTN_CONFIG    13

// Écran optionnel / extension I2C
#define PIN_I2C_SDA       47
#define PIN_I2C_SCL       21
```

Note : la polarité des entrées optocouplées dépend du câblage A/B et du talker. L'UART de l'ESP32-S3 sait inverser
le signal par logiciel (`uart_set_line_inverse`) : prévoir un paramètre « inverser » par entrée dans la configuration.

---

## 3. Détail des blocs

### 3.1 Alimentation 9–36 V isolée

Objectif : aucun lien galvanique entre la carte et le négatif batterie, pour qu'aucune boucle de masse ne puisse
passer par la carte quand un PC est branché en USB (voir §4).

| Repère | Composant | Rôle |
|---|---|---|
| J1 | Bornier débrochable 2 points, 5,08 mm | Entrée +/− |
| F1 | PTC 1 A (ou fusible 1 A temporisé) | Protection court-circuit |
| Q1 | LM74700-Q1 + MOSFET N 60 V (ou P-MOSFET 60 V simple) | Protection inversion de polarité, faible chute |
| D1 | SMCJ36A | Écrêtage des surtensions (systèmes 24 V jusqu'à environ 29 V en charge) |
| L/C | Filtre LC selon la note d'application du module (typ. 10 µH + 47 µF 50 V) | Parasites conduits (CEM marine, EN 60945) |
| U1 | **DC-DC isolé 4:1, entrée 9–36 V, sortie 5 V, 5 W** : Traco TEN 5WI (ex. TEN 5-2411WI) ou RECOM REC5 « wide input » | Alimentation + isolement ≥ 1,5 kV DC |
| C sortie | 470 µF 10 V (faible ESR) + 10 µF céramique | Absorbe les pointes de courant du WiFi |
| D2 | Schottky SS34 ou idéal-diode | Évite tout retour de courant entre le 5 V porteuse et le VBUS USB |
| R/C option | 1 MΩ // 2,2 nF classe Y, entre GND flottant et négatif primaire | Évacue l'électricité statique et améliore la CEM ; **empreinte prévue, non montée par défaut** |

À vérifier sur la fiche du module choisi : référence exacte, plage d'entrée réelle (9–36 V), tension d'isolement,
charge minimale éventuelle, filtre d'entrée recommandé. La plage 4:1 couvre les bateaux 12 V et 24 V avec une seule version.

**Bilan de puissance (côté 5 V)** :

| Consommateur | Courant moyen | Pointe |
|---|---|---|
| ESP32-S3 (WiFi AP+STA, via LDO de la DevKitC) | 100 à 150 mA | environ 350 mA (émission WiFi) |
| ADM3053 (isoPower, dépend de la charge du bus) | environ 50 à 100 mA | à vérifier sur la fiche |
| Optocoupleurs, THVD1450, LED | environ 30 mA | environ 50 mA |
| **Total** | **environ 0,9 à 1,4 W** | **environ 2,5 W** |

Un module de 5 W laisse une marge confortable. Un module de 3 W serait trop juste en pointe.

Rendement des DC-DC isolés : environ 80 %, soit 1,1 à 1,8 W prélevés sur la batterie, environ 0,1 A sous 12 V.

**Démarrage moteur sur un bateau 12 V** : la tension peut descendre sous 9 V pendant le démarreur, et la carte risque
de redémarrer. Ce n'est pas grave (redémarrage en quelques secondes), mais à savoir. Option si besoin : un condensateur
de maintien plus gros sur le 5 V, ou un module à plage d'entrée plus large.

**Mesure de la tension batterie** : impossible directement avec l'ADC de l'ESP32, qui est maintenant dans le domaine
flottant. Alternatives :

- lire la tension sur le bus N2K, si le bateau a un contrôleur de batterie (PGN 127508) ;
- option v2 : ADC sur le domaine primaire (ADS1115) relié par un isolateur I2C (ISO1540), alimenté par un petit LDO
  depuis l'entrée.

À vérifier sur le schéma Espressif de la DevKitC : ce qui se trouve entre VBUS (USB) et la broche 5V.
La porteuse ne doit jamais renvoyer de courant vers le PC.

### 3.2 Entrées NMEA 0183 (×2, isolées)

```
 A ──[PTC 50 mA]──[R 1 kΩ 0,25 W]──┬──► anode LED H11L1
                                    │
                         1N4148 ▲   │  (antiparallèle, protège la LED en inverse)
                                    │
 B ─────────────────────────────────┴──► cathode LED H11L1
        TVS SMAJ15CA entre A et B (bidirectionnel)

 H11L1 côté logique : VCC 3V3, sortie collecteur ouvert + 4,7 kΩ au 3V3 → GPIO RX
```

- Le H11L1 (trigger de Schmitt, 1 MHz, VCC 3 à 15 V) tient sans difficulté 38400 bauds.
- R = 1 kΩ : environ 3 mA pour un talker différentiel 5 V, environ 10 mA pour un vieux talker asymétrique 12 V.
- Compatible talkers différentiels (RS-422) et talkers asymétriques (signal + masse).

### 3.3 Sorties NMEA 0183 (×2)

- U4/U5 : THVD1450 (RS-485/422, 3,3 V), DE au 3V3 (toujours actif), RE au 3V3 (récepteur désactivé).
- TVS SMAJ6.5CA sur A/B, résistances série 10 Ω.
- Bornier 3 points : A, B, GND (le GND est optionnel côté écouteur).
- Les sorties sont **isolées du bateau** grâce à l'alimentation isolée : leur GND est le GND flottant de la carte.
  L'ADM2587E envisagé auparavant n'est plus nécessaire.
- Si plusieurs écouteurs sont reliés au GND des sorties, ils partagent cette référence entre eux. Ne raccorder la borne
  GND que si l'écouteur l'exige.

### 3.4 NMEA 2000 (isolé)

| Repère | Composant | Rôle |
|---|---|---|
| J6 | Embase M12 A-codé 5 broches mâle (Micro-C) | Connexion au bus |
| CMC | Self de mode commun ACT45B-510 (option) | Immunité CEM |
| D3 | NUP2105L | Protection ESD/surtension CANH/CANL |
| U6 | ADM3053 | Transceiver CAN isolé avec alimentation isolée intégrée (VCC 5 V, VIO 3,3 V) |
| JP1 + R 120 Ω | Cavalier, **ouvert par défaut** | Terminaison, uniquement pour un banc de test |

Brochage M12 NMEA 2000 :

| Broche | Signal | Connexion sur la carte |
|---|---|---|
| 1 | Shield | Non connecté (ou 1 nF + 1 MΩ vers GND_ISO) |
| 2 | NET-S (+12 V bus) | Non utilisé en v1 (option : mesure via domaine isolé) |
| 3 | NET-C (0 V bus) | Non connecté à GND (isolation) |
| 4 | NET-H (CAN H) | ADM3053 CANH |
| 5 | NET-L (CAN L) | ADM3053 CANL |

Variante économique : ISO1042 alimenté côté bus par NET-S via un LDO 5 V. Elle supprime le DC-DC isolé,
mais la carte consomme alors sur le bus N2K (à déclarer en LEN).

### 3.5 IHM et divers

- 4 LED pilotées + 1 LED PWR sur le 3V3.
- SW1 : appui court = info, appui de 10 s = retour à la configuration usine.
- J7 : connecteur I2C pour l'écran optionnel (voir §3.6) ou un capteur.
- Antenne : câble u.FL → SMA femelle traversée de boîtier, antenne WiFi 2,4 GHz extérieure.

### 3.6 Écran optionnel (debug et état)

**Matériel**

| Élément | Choix | Remarques |
|---|---|---|
| Écran de référence | **DFRobot DFR0650 « Fermion » OLED 0,96" 128×64**, contrôleur **SSD1306**, I2C adresse 0x3C (SPI possible, non utilisé) | 3,3 à 5 V, environ 24 mA écran allumé, −30 à 70 °C. Carte 30 × 30 mm, 4 trous Ø 2 mm à **entraxe 25 × 25 mm**. Environ 16 € (Gotronic) |
| Connecteur J7a | **JST-SH 4 points « Qwiic / STEMMA QT »** : GND, 3V3, SDA, SCL | Détrompé : impossible de le brancher à l'envers. Câbles et écrans Qwiic tout faits |
| Connecteur J7b | **Barrette femelle 2,54 mm 6 points**, placée pour que le module **s'enfiche directement sur la porteuse, sans fil** | Brochage ci-dessous. Accepte aussi les modules à 4 broches (on utilise alors les 4 premiers points) |
| Ponts JP2/JP3 | 2 ponts de soudure à 3 plots sur les broches 1 et 2 de J7b | Choix de l'ordre **VCC, GND** (défaut, DFR0650) ou **GND, VCC** (autres modules courants) |
| Fixation | **Zone de perçage libre** autour de J7b + lumières oblongues pré-découpées (voir ci-dessous), entretoises et vis nylon | Indispensable contre les vibrations : la barrette seule ne tient pas le module. La carte ne dépend d'aucun modèle d'écran précis |
| Protection | PTC 100 mA ou résistance 10 Ω sur le 3V3 de J7 | Un court-circuit dans le câble ne fait pas tomber l'ESP32 |

**Brochage de J7b** (calqué sur le DFR0650, l'écran de référence) :

| Broche | Signal (défaut) | Avec les ponts JP2/JP3 basculés |
|---|---|---|
| 1 | VCC (3V3) | GND |
| 2 | GND | VCC (3V3) |
| 3 | SCL | SCL |
| 4 | SDA | SDA |
| 5 | non connecté (D/C du DFR0650, inutile en I2C) | — |
| 6 | non connecté (CS du DFR0650, inutile en I2C) | — |

Toujours alimenter en **3V3**, jamais en 5 V : les résistances de rappel I2C du module sont reliées à son
alimentation, et les GPIO de l'ESP32 ne supportent pas le 5 V.

Broches D/C et CS en mode I2C : **elles peuvent rester non connectées**. Les exemples I2C officiels de DFRobot pour le
DFR0650 (bibliothèque `DFR0650_fermion-oled-display-module_library_V1.0`, dossier
`DFRobot_Demo/0.96 inch OLED12864-SSD1306`) n'utilisent que 4 fils et l'adresse par défaut 0x3C
(`U8G2_SSD1306_128X64_NONAME_F_HW_I2C`, sans broche D/C ni CS). Par sécurité, le firmware teste aussi 0x3D.

Code de référence pour la carte (U8g2 officielle, plus récente que la copie DFRobot de 2019) :

```cpp
#include <U8g2lib.h>
#include "pins.h"

U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE,
                                         /* clock=*/ PIN_I2C_SCL, /* data=*/ PIN_I2C_SDA);
```

**Critères pour un autre écran que le DFR0650** :

1. OLED 0,96" ou 1,3", 128×64, contrôleur **SSD1306 ou SH1106**, interface **I2C** ;
2. barrette au pas de 2,54 mm commençant par **VCC, GND, SCL, SDA** ou **GND, VCC, SCL, SDA** (régler JP2/JP3) ;
3. alimentation **3,3 V acceptée** ;
4. **trous de fixation** M2 ou M3, et une carte d'au plus 40 × 40 mm.

**Zone de fixation de l'écran** :

Les cotes de fixation varient d'un vendeur à l'autre et un modèle donné peut disparaître. La porteuse ne se cale donc
sur aucun modèle :

- **zone sans cuivre de 45 × 45 mm** autour de J7b, sur toutes les couches : ni piste, ni plan, ni via. L'utilisateur
  peut percer où il veut sans couper une piste ni abîmer une barrière d'isolement ;
- **lumières oblongues pré-découpées** (fentes de 2,2 mm de large) dans cette zone, orientées pour couvrir les
  entraxes usuels des modules 0,96" et 1,3". Dans la plupart des cas, aucun perçage n'est nécessaire ; sinon, on perce
  un trou de 2,2 mm dans la zone ;
- **sérigraphie** : contour de la zone, mention « zone de perçage libre », et repère de la broche 1 de J7b ;
- emplacement : dans le domaine flottant, **pas sous la DevKitC**, à au moins 10 mm des barrières d'isolement, et
  sous la fenêtre prévue dans le couvercle du boîtier ;
- **vis et entretoises nylon** : isolantes, elles ne posent aucun problème même près d'autres composants.

Cotes des lumières : elles doivent contenir les trous du DFR0650 (carré de 25 × 25 mm). La rangée de 6 broches est
centrée en largeur, au niveau des deux trous du haut ; la broche 1 (VCC) a une pastille carrée. La cote verticale
exacte n'est pas indiquée sur le plan DFRobot : la mesurer sur l'échantillon. Les autres positions sont à figer au routage, en relevant 1 ou 2 modules 1,3" du commerce par
rapport à leur broche 1.

**Hauteur des entretoises** : elle doit égaler la hauteur de l'empilement barrette femelle + barrette mâle du module
(environ 11 mm avec une barrette femelle standard de 8,5 mm). Le DFR0650 a des composants sur sa face arrière :
l'empilement laisse largement la place.

Les deux connecteurs sont en parallèle ; on monte l'un ou l'autre. J7b (enfichage direct) est le choix par défaut ;
J7a (Qwiic) sert quand l'écran doit être déporté, par exemple dans le couvercle.

Pourquoi pas directement sur les broches de la DevKitC : une fois enfichée sur la porteuse, ses broches pointent vers
le bas et ne sont plus accessibles. Et il n'existe pas d'écran « shield » standard pour le format DevKitC (contrairement
aux formats Wemos D1 mini ou Adafruit Feather).

L'écran est dans le domaine flottant : aucune précaution d'isolement. Pour un boîtier IP65, le placer derrière une
fenêtre transparente dans le couvercle.

**Comportement du firmware**

1. **Détection automatique** : au démarrage, le firmware interroge l'adresse I2C 0x3C (puis 0x3D). Si un écran
   répond, il est activé ; sinon tout le code d'affichage est ignoré. Aucun réglage n'est nécessaire.
2. **Branchement à chaud** : une nouvelle détection a lieu toutes les 5 s si aucun écran n'est présent. On peut donc
   brancher l'écran sur une carte en marche pour diagnostiquer une panne.
3. **Premier démarrage (aucune configuration enregistrée)** : l'écran affiche directement le nom et le mot de passe
   du point d'accès de configuration, l'adresse de la page web (`192.168.4.1`), et un **QR code WiFi** : en le
   scannant, le téléphone se connecte au point d'accès sans rien taper.
4. **Pages**, avec passage à la page suivante par un appui court sur SW1 :

   | Page | Contenu |
   |---|---|
   | État | Version du firmware, temps de fonctionnement, résumé OK / erreur de chaque lien |
   | WiFi client | SSID, état (connecté, mot de passe refusé, réseau introuvable…), IP, puissance du signal |
   | Internet / MarineTraffic | Accès internet (test DNS), paquets UDP envoyés par destination, dernière erreur |
   | Point d'accès | SSID, mot de passe, IP, nombre de clients connectés, QR code |
   | NMEA 0183 | Phrases/s par entrée, erreurs de somme de contrôle, dernière phrase reçue (tronquée) |
   | NMEA 2000 | Trames/s, nombre d'équipements vus, erreurs du bus CAN, notre adresse N2K |
   | USB | Ports COM ouverts ou non par le PC, octets émis |

5. **Mise en veille** : écran éteint après 2 minutes sans appui, rallumé par un appui sur SW1. Les OLED marquent
   (« burn-in ») si elles affichent la même image 24 h/24. **Exception : une erreur réveille l'écran
   automatiquement**, par exemple la perte du WiFi ou d'internet, ou plus aucune donnée AIS depuis 5 minutes.
6. **Contrôleur SH1106 ou SSD1306** : les deux répondent à la même adresse et ne se distinguent pas de façon
   fiable. Le firmware utilise le **SSD1306 par défaut** (DFR0650), avec un réglage dans la page web pour choisir le SH1106. Avec
   le mauvais réglage, l'image est simplement décalée de 2 pixels mais reste lisible.

Bibliothèque : U8g2 (gère SH1106 et SSD1306) ; QR code : bibliothèque `qrcode` (version 3, 29×29 modules, affiché
à 2 pixels par module sur 64 pixels de hauteur).

---

## 4. Points d'attention

1. **USB et boîtier** : les deux USB-C sont sur la DevKitC. Orienter la DevKitC pour que le port USB natif arrive
   en face de la paroi du boîtier, ou utiliser une rallonge USB-C de traversée.
2. **USB et boucles de masse** : grâce à l'alimentation isolée, la carte n'a aucun lien galvanique avec le bateau.
   Brancher un PC sur l'USB ne crée qu'un seul lien de masse, quelle que soit l'alimentation du PC :
   - batterie interne ;
   - adaptateur 12 V non isolé ;
   - chargeur secteur classe I relié à la terre du quai : la carte ne court-circuite pas l'isolateur galvanique
     du bateau, donc pas de risque de corrosion par ce chemin.

   Un isolateur USB externe (ADuM3160) n'est plus nécessaire. Il reste utile seulement si le PC est lui-même branché
   sur un autre équipement du bord non isolé et que l'on veut protéger ce PC, ce qui ne concerne plus notre carte.
3. **Vibrations** : la DevKitC n'a pas de trous de fixation. Barrettes femelles tulipe + collier ou point de colle,
   ou soudure directe sur la porteuse.
4. **Tropicalisation** : vernis sur la porteuse (hors connecteurs), boîtier IP65 ou plus, presse-étoupes.
5. **Plans de masse et barrières** : quatre domaines à séparer sur le PCB :
   - primaire (entrée 9–36 V) ;
   - flottant (ESP32) ;
   - entrées 0183 (une zone par optocoupleur) ;
   - N2K (côté bus de l'ADM3053).

   Aucune piste ni aucun plan ne doit traverser une barrière, sous U1, les H11L1 et l'ADM3053. Respecter les distances
   d'isolement des fiches techniques (au moins 2 à 3 mm entre domaines, une fente dans le PCB sous U1 si nécessaire).

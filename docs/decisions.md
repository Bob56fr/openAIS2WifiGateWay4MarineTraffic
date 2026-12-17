# Décisions

Chaque décision porte un numéro, sa date et son origine. On n'en supprime jamais ; une décision remplacée est marquée
« remplacée par Dn ».

| N° | Date | Décision | Origine |
|---|---|---|---|
| D1 | 2026-12-16 | Le projet part du firmware openAIS2WifiGateWay4MarineTraffic v0.4. Le Waveshare ESP32-S3-POE-ETH-8DI-8DO en devient une seconde carte, à côté de la carte porteuse v1. **Remplacée en partie par D10** (le Waveshare seule carte). | Utilisateur |
| D2 | 2026-12-16 | Dépôt GitHub public `Bob56fr/openAIS2WifiGateWay4MarineTraffic`, licence AGPL-3.0-or-later. | Utilisateur |
| D3 | 2026-12-16 | Le service sera utilisé par de nombreux skippers sans lien entre eux : données séparées, aucune fuite entre eux ni vers des tiers. D'où le chiffrement de bout en bout entre le module et les téléphones appairés ; le VPS est une « boîte aux lettres » sur le modèle du relais d'openRemoteTRX. | Utilisateur (exigence), proposition du cahier |
| D4 | 2026-12-16 | Accès à distance par le VPS OVH existant (modèle `relay.rf-diy.com`), nom dédié, connexion sortante du module (MQTT sur WebSocket 443), valable par Starlink et par 4G. | Utilisateur (VPS), proposition du cahier |
| D5 | 2026-12-16, revue le 2026-12-17 | Application Android avec la pile d'openRemoteTRX (Kotlin, Jetpack Compose). Alertes par plusieurs canaux en parallèle : à bord, liaison directe du module aux téléphones par le WiFi du bord (sans internet) ; à distance, réveil par Firebase Cloud Messaging en priorité haute et sans contenu, l'alerte chiffrée étant lue ensuite sur le VPS ; en secours, connexion directe au VPS pour les téléphones sans services Google. Le module répète l'alerte jusqu'à l'acquittement. L'alarme locale (buzzer, sorties) reste indépendante de tout réseau. Remplace « ntfy, pas de Firebase » : FCM réveille plus sûrement un téléphone en veille. | Utilisateur (FCM, 2026-12-17), proposition (canaux, réveil sans contenu) |
| D6 | 2026-12-16 | Mises à jour depuis les Releases GitHub, signées Ed25519, installées sur demande depuis la console, partitions A/B et retour automatique. | Utilisateur (GitHub), proposition du cahier (signature) |
| D7 | 2026-12-16 | Équipage : raccordement par QR code affiché chez le skipper, rôle et durée de validité (charter à équipage tournant), retrait depuis le téléphone du skipper ou la console web. | Utilisateur |
| D8 | 2026-12-16 | Carte Android au choix (OSM + OpenSeaMap, Google en option) avec les voisins AIS ; cache de 3 km autour du mouillage à la création de l'alarme, depuis nos propres tuiles vectorielles (la règle d'OSM interdit le préchargement). | Utilisateur, réserve du cahier |
| D9 | 2026-12-16 | Zone de mouillage en cercle ou en polygone, zones dangereuses ; alarmes de vent et de mouvements anormaux ; IMU (BNO085 sur l'I2C) en option. | Utilisateur |
| D10 | 2026-12-16 | Le module industriel Waveshare ESP32-S3-POE-ETH-8DI-8DO est la seule carte : pas de fabrication de carte, carte porteuse v1 abandonnée. Environnement `devkitc1u`, `pins_devkitc1u.h` et `docs/carte-porteuse-v1.md` retirés (restent dans l’historique git) ; le mécanisme de capacités par carte est conservé. Module relu le 2026-12-16 : N16R8 (flash 16 Mo, PSRAM 8 Mo), USB Serial/JTAG natif. | Utilisateur |
| D11 | 2026-12-16 | Enregistrement sur carte SD à deux niveaux : journaux longue durée filtrés (journal du bateau échantillonné, AIS filtré, événements) et boîte noire de 24 h glissantes à pleine précision, tout le trafic brut y compris NMEA 2000, figée sur incident. Lot 2b. | Utilisateur (exigence, 24 h), proposition du cahier (filtres, formats) |
| D12 | 2026-12-16 | Installation par une page web (Chrome ou Edge sur ordinateur, Web Serial) : flashage par esptool-js puis réglages envoyés par le câble USB (WiFi du bord, mot de passe de la console), sans point d'accès ouvert ni mot de passe d'usine. Point d'accès seulement à l'installation, en secours (aucun réseau depuis 2 min) ou sur un appui de 3 s sur BOOT ; sinon client WiFi. Bouton BOOT : 3 s point d'accès, 10 s retour usine. Mot de passe de la console dès le lot 1. Page testée en local au lot 1, publiée sur GitHub Pages au lot 3. | Utilisateur (installation par le navigateur, point d'accès limité à l'installation), proposition (protocole USB, mot de passe, bouton) |
| D13 | 2026-12-17 | Service bateau (lot 6) hébergé pour le moment sur `server-23` (Canada), à côté des services d'openRemoteTRX. Un VPS en France (RGPD) reste possible plus tard : le module et l'application ne connaissent que le nom DNS dédié. | Utilisateur |
| D14 | 2026-12-17 | Évolution de D12 : réglage « point d'accès permanent » pour un bord sans routeur. Les téléphones se connectent au WiFi du module et gardent leur 4G/5G pour internet ; liaison locale de l'application sur ce WiFi (lots 6 et 7). Bluetooth LE écarté pour l'instant. Au lot 2, ntfy est retiré du module (D5 revue) : seulement la file d'attente des alertes. | Utilisateur |

## Questions ouvertes

- Cartes du SHOM : licence à lire avant toute intégration.
- Rôle du cavalier « NC / USB-OUT » près des bornes SDA/SCL du Waveshare ; tensions maximales des entrées et des sorties ; résistance de terminaison CAN sur la carte.

# Décisions

Chaque décision porte un numéro, sa date et son origine. On n'en supprime jamais ; une décision remplacée est marquée
« remplacée par Dn ».

| N° | Date | Décision | Origine |
|---|---|---|---|
| D1 | 2026-12-16 | Le projet part du firmware openAIS2WifiGateWay4MarineTraffic v0.4. Le Waveshare ESP32-S3-POE-ETH-8DI-8DO en devient une seconde carte, à côté de la carte porteuse v1. | Utilisateur |
| D2 | 2026-12-16 | Dépôt GitHub public `Bob56fr/openAIS2WifiGateWay4MarineTraffic`, licence AGPL-3.0-or-later. | Utilisateur |
| D3 | 2026-12-16 | Le service sera utilisé par de nombreux skippers sans lien entre eux : données séparées, aucune fuite entre eux ni vers des tiers. D'où le chiffrement de bout en bout entre le module et les téléphones appairés ; le VPS est une « boîte aux lettres » sur le modèle du relais d'openRemoteTRX. | Utilisateur (exigence), proposition du cahier |
| D4 | 2026-12-16 | Accès à distance par le VPS OVH existant (modèle `relay.rf-diy.com`), nom dédié, connexion sortante du module (MQTT sur WebSocket 443), valable par Starlink et par 4G. | Utilisateur (VPS), proposition du cahier |
| D5 | 2026-12-16 | Application Android avec la pile d'openRemoteTRX (Kotlin, Jetpack Compose) ; alertes par ntfy auto-hébergé, pas de Firebase. | Proposition du cahier, à confirmer |
| D6 | 2026-12-16 | Mises à jour depuis les Releases GitHub, signées Ed25519, installées sur demande depuis la console, partitions A/B et retour automatique. | Utilisateur (GitHub), proposition du cahier (signature) |
| D7 | 2026-12-16 | Équipage : raccordement par QR code affiché chez le skipper, rôle et durée de validité (charter à équipage tournant), retrait depuis le téléphone du skipper ou la console web. | Utilisateur |
| D8 | 2026-12-16 | Carte Android au choix (OSM + OpenSeaMap, Google en option) avec les voisins AIS ; cache de 3 km autour du mouillage à la création de l'alarme, depuis nos propres tuiles vectorielles (la règle d'OSM interdit le préchargement). | Utilisateur, réserve du cahier |
| D9 | 2026-12-16 | Zone de mouillage en cercle ou en polygone, zones dangereuses ; alarmes de vent et de mouvements anormaux ; IMU (BNO085 sur l'I2C) en option. | Utilisateur |

## Questions ouvertes

- Hébergement du service bateau : `server-23` (Canada) ou un VPS OVH en France pour simplifier le RGPD.
- Cartes du SHOM : licence à lire avant toute intégration.
- Rôle du cavalier « NC / USB-OUT » près des bornes SDA/SCL du Waveshare ; tensions maximales des entrées et des sorties ; résistance de terminaison CAN sur la carte.

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once

// Réglage par le port USB (page d'installation dans Chrome / Edge, ou terminal série).
// Lignes de texte commençant par "#AISGW", ignorées par les logiciels NMEA. Valeurs encodées en pourcentage
// (comme encodeURIComponent). Quiconque a le câble USB en main est maître du module : aucune autre preuve.
//
//   -> #AISGW HELLO                       <- #AISGW INFO fw=.. configured=0|1 admin=0|1 ap=<ssid>
//   -> #AISGW GET                         <- INFO, puis #AISGW AP ssid=.. pass=.. et #AISGW NET ..
//   -> #AISGW SET <clé>=<valeur>          <- #AISGW OK <clé> | #AISGW ERR <raison>
//        clés : sta1_ssid sta1_pass sta2_ssid sta2_pass sta3_ssid sta3_pass ap_pass admin_pass
//   -> #AISGW APPLY                       <- #AISGW OK restart (enregistre et redémarre) | #AISGW ERR <raison>
//   Sans demande : #AISGW UNCONFIGURED .. toutes les 10 s tant que la passerelle n'est pas réglée,
//                  #AISGW NET .. à chaque connexion au réseau.
// Pendant un échange (60 s après la dernière commande), le flux NMEA vers l'USB est suspendu.

void prov_feed(char c);    // octets reçus du port USB
void prov_loop();
bool prov_active();
void prov_printNet();      // #AISGW NET wifi=.. ip=.. eth=.. url=..

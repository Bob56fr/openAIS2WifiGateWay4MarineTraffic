// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Capture du trafic pour le débogage à distance, enregistrée dans la flash (LittleFS) puis
// téléchargée dans l'archive de diagnostic.
//
// Profils (que garder ?) :
//   AIS (défaut) : trames CAN brutes des PGN AIS, message N2K réassemblé et phrases !AIVDM produites,
//                  phrases AIS reçues en 0183, nos trames générées.
//   Position     : position, cap, vitesse de notre bateau (0183 et N2K), 1 par seconde et par type.
//   Inconnus     : trames CAN des PGN inconnus ou propriétaires.
//   Tout         : toutes les trames CAN et toutes les lignes 0183 (volume élevé).
//   Personnalisé : liste de PGN, entrées 0183 choisies.
// Dans tous les profils : un message de chaque autre PGN et de chaque autre phrase toutes les 60 s
// (contexte), et les lignes 0183 en erreur (option).
//
// Arrêt : au premier des seuils atteint (taille, nombre de messages AIS, nombre de navires, durée,
// 30 s après une nouvelle notification), ou à la demande. Ce qui est enregistré reste téléchargeable.
//
// Fichiers (dans l'archive) :
//   capture-n2k.log    trames CAN, format candump : (temps) can0 IDENTIFIANT#DONNEES
//   capture-0183.log   (temps) in1|in2 <phrase>   (ERREUR devant une ligne invalide)
//   capture-events.log (temps) n2k <pgn> <source> <octets>  /  conv <phrase AIVDM>  /  own <phrase>
//   capture-summary.txt, capture-manifest.json : profil, filtres, durée, cause de l'arrêt, compteurs
#include <Arduino.h>

class ZipStream;
struct tN2kMsg;

enum class CapProfile : uint8_t { Ais, Position, Unknown, All, Custom };

struct CapConfig {
  CapProfile profile = CapProfile::Ais;
  bool in1 = true, in2 = true;       // entrées 0183 concernées
  bool badLines = true;              // garder les lignes 0183 en erreur
  bool context = true;               // un message de chaque autre type toutes les 60 s
  uint32_t maxBytes = 3000000;
  uint32_t maxAis = 2000;            // 0 = pas de limite
  uint16_t maxMmsi = 0;              // 0 = pas de limite
  uint16_t maxMinutes = 0;           // 0 = pas de limite
  bool untilIncident = false;        // arrêt 30 s après la prochaine notification
  uint32_t pgns[16] = {0};           // profil personnalisé
  uint8_t nPgns = 0;
};

void capture_init();   // monte LittleFS
void capture_loop();   // vidage des tampons, conditions d'arrêt

bool capture_start(const CapConfig& cfg, String& error);
void capture_stop(const char* reason);
bool capture_running();
bool capture_hasData();
void capture_erase();
const CapConfig& capture_config();
const char* capture_profileText(CapProfile p);

// Points d'enregistrement (appelés depuis la boucle principale)
void capture_frame(uint32_t id, uint8_t len, const uint8_t* data);
void capture_n2kMessage(const tN2kMsg& msg, bool ais);
void capture_aisConverted(const char* sentence);
void capture_aisResult(bool ok);
void capture_0183(int input, const char* line, bool valid);
void capture_ownship(const char* sentence);

String capture_statusJson();
String capture_summaryText();
void capture_writeZip(ZipStream& z, bool hideOwn, void (*service)());

// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
#pragma once
// Écriture d'une archive ZIP "au fil de l'eau" : chaque fichier est envoyé dès qu'il est produit,
// sans connaître sa taille à l'avance ni le garder en mémoire (méthode "stored", sans compression,
// tailles et CRC dans un descripteur placé après les données). Lisible par Windows, macOS, Linux, Android.
// C++ portable : testable sur PC (firmware/test/host).

#include <stddef.h>
#include <stdint.h>

class ZipStream {
 public:
  // Reçoit les octets de l'archive ; renvoie false si l'envoi a échoué (client déconnecté…)
  typedef bool (*WriteFn)(const uint8_t* data, size_t len, void* ctx);

  static constexpr int MAX_ENTRIES = 24;
  static constexpr int MAX_NAME = 48;

  ZipStream(WriteFn fn, void* ctx) : fn_(fn), ctx_(ctx) {}

  // Date et heure des fichiers (UTC) ; sans appel : 1er janvier 2026
  void setTime(int year, int month, int day, int hour, int minute, int second);

  bool begin(const char* name);   // ouvre un fichier dans l'archive
  bool write(const void* data, size_t len);
  bool print(const char* s);
  bool printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  bool end();                     // ferme le fichier en cours
  bool finish();                  // répertoire central : l'archive est complète

  bool ok() const { return ok_; }
  uint32_t bytes() const { return offset_; }

  static uint32_t crc32(uint32_t crc, const uint8_t* data, size_t len);

 private:
  struct Entry {
    char name[MAX_NAME];
    uint32_t crc, size, offset;
  };
  WriteFn fn_;
  void* ctx_;
  Entry entries_[MAX_ENTRIES];
  int count_ = 0;
  bool open_ = false;
  bool ok_ = true;
  uint32_t offset_ = 0;
  uint32_t crc_ = 0, size_ = 0;
  uint16_t dosDate_ = (46 << 9) | (1 << 5) | 1;   // 2026-01-01
  uint16_t dosTime_ = 0;

  bool raw(const void* data, size_t len);
  bool u16(uint16_t v);
  bool u32(uint32_t v);
};

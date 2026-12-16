// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 RF-DIY.COM
// Fabrique une archive avec ZipStream ; check_zip.py la relit avec le module zipfile de Python.
#include <stdio.h>
#include <string.h>

#include "ZipStream.h"

static bool toFile(const uint8_t* d, size_t n, void* ctx) { return fwrite(d, 1, n, (FILE*)ctx) == n; }

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  FILE* f = fopen(argv[1], "wb");
  if (!f) return 2;
  ZipStream z(toFile, f);
  z.setTime(2026, 11, 26, 14, 32, 10);
  z.begin("boat.toml");
  z.print("[boat]\nname = \"ALBATROS\"\n");
  z.end();
  z.begin("vide.txt");   // fichier vide
  z.end();
  z.begin("gros.txt");   // 300 Ko écrits par petits morceaux, comme une capture
  for (int i = 0; i < 10000; i++) z.printf("(%d.%03d) can0 09F80143#%016X\n", i / 10, i % 10 * 100, i * 2654435761u);
  z.begin("accents-é.txt");   // begin() ferme le fichier précédent
  z.print("Évènement détecté\n");
  bool ok = z.finish();
  fclose(f);
  printf("zip %s, %u octets\n", ok ? "ok" : "ECHEC", (unsigned)z.bytes());
  return ok ? 0 : 1;
}

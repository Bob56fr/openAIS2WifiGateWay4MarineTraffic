# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
"""Vérifie l'archive produite par test_zip (ZipStream) avec le module zipfile de Python."""
import sys
import zipfile

path = sys.argv[1]
errors = []
with zipfile.ZipFile(path) as z:
    bad = z.testzip()   # relit chaque fichier et contrôle son CRC
    if bad:
        errors.append(f"CRC faux : {bad}")
    names = z.namelist()
    if names != ["boat.toml", "vide.txt", "gros.txt", "accents-é.txt"]:
        errors.append(f"noms : {names}")
    if z.read("boat.toml") != b'[boat]\nname = "ALBATROS"\n':
        errors.append("contenu de boat.toml")
    if z.read("vide.txt") != b"":
        errors.append("vide.txt non vide")
    big = z.read("gros.txt").decode().splitlines()
    if len(big) != 10000 or not big[0].startswith("(0.000) can0 09F80143#"):
        errors.append(f"gros.txt : {len(big)} lignes")
    if z.read("accents-é.txt").decode() != "Évènement détecté\n":
        errors.append("accents")
    if z.getinfo("boat.toml").date_time != (2026, 11, 26, 14, 32, 10):
        errors.append(f"date : {z.getinfo('boat.toml').date_time}")
for e in errors:
    print("ECHEC zip :", e)
print("OK    zip (4 fichiers, CRC, accents, date)" if not errors else "")
sys.exit(1 if errors else 0)

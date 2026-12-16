# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
"""Génère src/pgn_db.cpp (noms des PGN NMEA 2000 et des fabricants) à partir de la base canboat.

Usage :
    curl -sSLo canboat.json https://raw.githubusercontent.com/canboat/canboat/master/docs/canboat.json
    python tools/gen_pgn_db.py canboat.json src/pgn_db.cpp

Données : CANboat (C) Kees Verruijt, licence Apache 2.0 — https://github.com/canboat/canboat
"""
import json
import sys


def c_str(s):
    s = s.encode("ascii", "replace").decode("ascii")
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def is_proprietary(pgn):
    return pgn == 61184 or 65280 <= pgn <= 65535 or pgn == 126720 or 130816 <= pgn <= 131071


def main(src, dst):
    db = json.load(open(src, encoding="utf-8"))

    names = {}
    for p in db["PGNs"]:
        pgn = p["PGN"]
        if is_proprietary(pgn):
            continue   # le nom dépend du fabricant : on n'en garde aucun
        names.setdefault(pgn, p["Description"])

    mfr = {}
    for e in db["LookupEnumerations"]:
        if e["Name"] == "MANUFACTURER_CODE":
            for v in e["EnumValues"]:
                mfr.setdefault(int(v["Value"]), v["Name"])

    out = []
    out.append("// FICHIER GÉNÉRÉ par tools/gen_pgn_db.py — ne pas modifier à la main.")
    out.append(f"// Source : CANboat {db.get('Version', '?')}, (C) Kees Verruijt, licence Apache 2.0,")
    out.append("// https://github.com/canboat/canboat")
    out.append('#include "pgn_db.h"')
    out.append("")
    out.append("const PgnName PGN_NAMES[] = {")
    for pgn in sorted(names):
        out.append(f"    {{{pgn}, {c_str(names[pgn])}}},")
    out.append("};")
    out.append("const size_t PGN_NAMES_COUNT = sizeof(PGN_NAMES) / sizeof(PGN_NAMES[0]);")
    out.append("")
    out.append("const MfrName MFR_NAMES[] = {")
    for code in sorted(mfr):
        out.append(f"    {{{code}, {c_str(mfr[code])}}},")
    out.append("};")
    out.append("const size_t MFR_NAMES_COUNT = sizeof(MFR_NAMES) / sizeof(MFR_NAMES[0]);")
    open(dst, "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
    print(f"{len(names)} PGN, {len(mfr)} fabricants -> {dst}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

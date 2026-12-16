# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
"""Vérifie la conversion NMEA 2000 -> AIS avec un décodeur indépendant (pyais).

Usage : python run_tests.py <chemin de l'exécutable test_n2kais>
Sortie : un résultat par cas, code retour 0 si tout est bon.
"""
import subprocess
import sys
from datetime import datetime, timezone

from pyais import decode

# Valeurs attendues après décodage par pyais (unités pyais : nœuds, degrés, mètres)
EXPECTED = {
    "pos_a": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=1, repeat=0, mmsi=227006760, status=0, speed=12.3, accuracy=True,
        lon=5.36978, lat=43.29567, course=123.4, heading=125, second=34, raim=False,
        turn=(10.0, 0.6),
    ),
    "pos_a_na_own": dict(
        _talker="!AIVDO", _channel="B",
        msg_type=1, mmsi=227000001, status=8, speed=102.3, lon=181.0, lat=91.0, course=360.0,
        heading=511, second=60,
    ),
    "pos_a_neg": dict(
        _talker="!AIVDM", _channel="B",
        msg_type=3, repeat=1, mmsi=503123456, status=1, speed=0.1, raim=True,
        lon=-70.6693, lat=-33.8568, course=359.9, heading=0, second=5,
        turn=(-50.0, 2.0),
    ),
    "pos_b": dict(
        _talker="!AIVDM", _channel="B",
        msg_type=18, mmsi=316001234, speed=5.5, accuracy=True, lon=151.2153, lat=-33.8568,
        course=270.0, heading=511, second=10, cs=True, display=False, dsc=True, band=True,
        msg22=True, assigned=False, radio=1 << 19,
    ),
    "static_a": dict(
        _talker="!AIVDM", _channel="A", _parts=2,
        msg_type=5, mmsi=227006760, ais_version=0, imo=9074729, callsign="FQXX",
        shipname="BELLE ILE", ship_type=70, to_bow=100, to_stern=20, to_port=15, to_starboard=5,
        epfd=1, month=12, day=24, hour=14, minute=30, draught=7.4, destination="LE HAVRE",
        dte=False,
    ),
    "static_b_a": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=24, mmsi=316001234, partno=0, shipname="SEA BREEZE",
    ),
    "static_b_b": dict(
        _talker="!AIVDM", _channel="B",
        msg_type=24, mmsi=316001234, partno=1, ship_type=37, vendorid="SRT", callsign="VK1234",
        to_bow=8, to_stern=4, to_port=2, to_starboard=2,
    ),
    "static_b_b_aux": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=24, mmsi=981234567, partno=1, ship_type=37, callsign="AUX1",
        mothership_mmsi=316001234,
    ),
    "aton": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=21, mmsi=992271234, aid_type=6, name="PHARE DE LA JUMENT R", name_ext="OUGE NOIR",
        accuracy=True, lon=-5.1, lat=48.4167, to_bow=5, to_stern=5, to_port=5, to_starboard=5,
        epfd=7, second=12, off_position=False, virtual_aid=True, assigned=False,
    ),
    "not_ais": dict(_none=True),
    "pos_a_radio": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=1, mmsi=227006760, radio=149208,
    ),
    "ext_b": dict(
        _talker="!AIVDM", _channel="B",
        msg_type=19, mmsi=367123456, speed=6.2, accuracy=True, lon=-122.4, lat=37.8,
        course=45.0, heading=44, second=20, shipname="WIND DANCER", ship_type=36,
        to_bow=10, to_stern=5, to_port=3, to_starboard=2, epfd=1, raim=False, dte=False,
        assigned=False,
    ),
    "base": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=4, mmsi=2275200, year=2026, month=11, day=23, hour=13, minute=45, second=30,
        accuracy=True, lon=2.35, lat=48.85, epfd=7, raim=False, radio=74565,
    ),
    "sar": dict(
        _talker="!AIVDM", _channel="B",
        msg_type=9, mmsi=111227001, alt=350, speed=(120.0, 0.01), accuracy=False, lon=-4.5,
        lat=47.3, course=180.0, second=40, dte=True, raim=True,
    ),
    "safety": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=14, mmsi=227006760, text="SECURITE: CHALUTIER EN DIFFICULTE ZONE NORD",
    ),
    "safety_long": dict(
        _talker="!AIVDM", _channel="B", _parts=3,
        msg_type=14, mmsi=227006760,
        text="".join(chr(ord("A") + i % 26) for i in range(161)),
    ),
    # --- Trames de notre bateau (OwnShip) ---
    "own_18": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=18, mmsi=227123450, speed=6.5, accuracy=False, lon=(-2.509450, 1e-4),
        lat=(47.285390, 1e-4), course=45.0, heading=47, second=19, cs=True, radio=917510,
    ),
    "own_24a": dict(
        _talker="!AIVDM", _channel="B",
        msg_type=24, mmsi=227123450, partno=0, shipname="MON BATEAU",
    ),
    "own_24b": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=24, mmsi=227123450, partno=1, ship_type=36, callsign="FAB1234",
        to_bow=3, to_stern=9, to_port=2, to_starboard=2,
    ),
    "own_wait": dict(_none=True),
    "own_next": dict(
        _talker="!AIVDM", _channel="B",
        msg_type=18, mmsi=227123450, lat=(47.288333, 1e-4), lon=(-2.505, 1e-4), second=50,
    ),
    "own_stopped": dict(_none=True),
    "own_n2k": dict(
        _talker="!AIVDM", _channel="A",
        msg_type=18, mmsi=227123450, speed=7.0, accuracy=True, lon=(5.9, 1e-4), lat=(43.1, 1e-4),
        course=90.0, heading=90, second=42,
    ),
    "own_stale": dict(_none=True),
    "own_nofix": dict(_none=True),
    "own_badmmsi": dict(_none=True),
}


def nmea_checksum_ok(s):
    body, _, cs = s[1:].partition("*")
    calc = 0
    for ch in body:
        calc ^= ord(ch)
    return f"{calc:02X}" == cs


def epoch(*a):
    return str(int(datetime(*a, tzinfo=timezone.utc).timestamp()))


# Valeurs simples (lignes "VALUE <nom> <valeur>")
EXPECTED_VALUES = {
    "peek_18": "18/227123450/255",
    "peek_24a": "24/227123450/0",
    "peek_24b": "24/227123450/1",
    "peek_frag2": "0",
    "utc_rmc": epoch(2026, 11, 23, 12, 35, 19),
    "utc_rmc_plus5": epoch(2026, 11, 23, 12, 35, 24),
    "utc_n2k": str(20415 * 86400 + 10 * 3600 + 42),
}


def parse_output(text):
    cases, current = {}, None
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("VALUE "):
            current = None
            continue
        if line.startswith("CASE "):
            current = line[5:]
            cases[current] = []
        elif current is not None and line:
            cases[current].append(line)
    return cases


def check_case(name, lines, exp):
    errors = []
    if exp.get("_none"):
        if lines != ["NOOUTPUT"]:
            errors.append(f"aucune phrase attendue, reçu {lines}")
        return errors, None
    if not lines or lines == ["NOOUTPUT"]:
        return ["aucune phrase produite"], None

    for s in lines:
        if len(s) > 82:
            errors.append(f"phrase trop longue ({len(s)} > 82) : {s}")
        if not nmea_checksum_ok(s):
            errors.append(f"somme de contrôle fausse : {s}")
        f = s.split(",")
        if f[0] != exp["_talker"]:
            errors.append(f"en-tête {f[0]} au lieu de {exp['_talker']}")
        if f[4] != exp["_channel"]:
            errors.append(f"voie {f[4]!r} au lieu de {exp['_channel']!r}")
    if len(lines) != exp.get("_parts", 1):
        errors.append(f"{len(lines)} phrase(s) au lieu de {exp.get('_parts', 1)}")

    msg = decode(*lines).asdict()
    for key, want in exp.items():
        if key.startswith("_"):
            continue
        if key not in msg:
            errors.append(f"champ {key} absent du décodage")
            continue
        got = msg[key]
        if isinstance(want, tuple):   # (valeur, tolérance)
            ok = got is not None and abs(float(got) - want[0]) <= want[1]
        elif isinstance(want, float):
            ok = got is not None and abs(float(got) - want) <= 1e-4
        elif isinstance(want, str):
            ok = str(got).rstrip("@ ") == want
        else:
            ok = got == want
        if not ok:
            errors.append(f"{key} = {got!r}, attendu {want!r}")
    return errors, msg


def main():
    exe = sys.argv[1]
    run = subprocess.run([exe], capture_output=True, text=True, check=True)
    cases = parse_output(run.stdout)
    failed = 0
    for name, exp in EXPECTED.items():
        lines = cases.get(name)
        if lines is None:
            print(f"ECHEC {name} : cas absent de la sortie")
            failed += 1
            continue
        errors, msg = check_case(name, lines, exp)
        if errors:
            failed += 1
            print(f"ECHEC {name}")
            for line in lines:
                print(f"    {line}")
            for e in errors:
                print(f"    - {e}")
            if msg:
                print(f"    décodé : {msg}")
        else:
            print(f"OK    {name:16s} {lines[0]}")
            for extra in lines[1:]:
                print(f"      {'':16s} {extra}")
    values = dict(l.split()[1:3] for l in run.stdout.splitlines() if l.startswith("VALUE "))
    for name, want in EXPECTED_VALUES.items():
        got = values.get(name)
        if got == want:
            print(f"OK    {name:16s} {got}")
        else:
            failed += 1
            print(f"ECHEC {name} : {got!r}, attendu {want!r}")
    print(run.stderr.strip())
    total = len(EXPECTED) + len(EXPECTED_VALUES)
    print(f"\n{total - failed}/{total} cas OK")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

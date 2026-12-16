#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
# Builds et tests sur le serveur de dev Windows (plus de CPU/RAM que le PC portable).
# Usage (depuis Git Bash, à la racine du dépôt) :
#   firmware/tools/remote/remote.sh setup   # une fois : venv avec platformio, ziglang (compilateur C++), pyais
#   firmware/tools/remote/remote.sh test    # tests PC de la conversion N2K -> AIS (vérifiés par pyais)
#   firmware/tools/remote/remote.sh build   # compilation du firmware ESP32-S3, les deux cartes
# Le firmware compilé reste sur le serveur : ~/aisgw/firmware/.pio/build/<devkitc1u|waveshare8di8do>/firmware.bin
set -euo pipefail
HOST="${AISGW_HOST:-chris@192.168.1.193}"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
quiet() { grep -av "post-quantum\|store now\|upgraded\|pq.html" || true; }

sync() {
  ssh -o BatchMode=yes "$HOST" "if not exist aisgw mkdir aisgw" 2>&1 | quiet
  (cd "$ROOT" && tar -cf - firmware/lib firmware/test firmware/src firmware/include firmware/platformio.ini firmware/partitions.csv) |
    ssh -o BatchMode=yes "$HOST" "tar -xf - -C aisgw" 2>&1 | quiet
  scp -q "$HERE"/*.ps1 "$HOST":aisgw/ 2>&1 | quiet
}
run() { ssh -o BatchMode=yes "$HOST" "powershell -NoProfile -ExecutionPolicy Bypass -File aisgw/$1" 2>&1 | quiet; }

case "${1:-}" in
  setup) sync; run setup.ps1 ;;
  test)  sync; run host_test.ps1 ;;
  build) sync; run fw_build.ps1 ;;
  *) echo "usage: $0 setup|test|build" >&2; exit 2 ;;
esac

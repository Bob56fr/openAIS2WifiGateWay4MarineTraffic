# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
$ErrorActionPreference = "Continue"
$venv = "$env:USERPROFILE\aisgw-venv"
if (-not (Test-Path $venv)) { python -m venv $venv }
& "$venv\Scripts\python.exe" -m pip install -q --upgrade pip
& "$venv\Scripts\python.exe" -m pip install -q platformio ziglang pyais
& "$venv\Scripts\pio.exe" --version
& "$venv\Scripts\python.exe" -m ziglang version
& "$venv\Scripts\python.exe" -c "import pyais; print('pyais', pyais.__version__)"
New-Item -ItemType Directory -Force C:\pio | Out-Null
New-Item -ItemType Directory -Force "$env:USERPROFILE\aisgw" | Out-Null
"OK"

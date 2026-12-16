# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
$env:PLATFORMIO_CORE_DIR = 'C:\pio'
Set-Location "$env:USERPROFILE\aisgw\firmware"
& "$env:USERPROFILE\aisgw-venv\Scripts\pio.exe" run -e devkitc1u -e waveshare8di8do 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch '^(Compiling|Archiving|Indexing|Unpacking|Downloading|\*\*\*)' }
"EXIT=$LASTEXITCODE"

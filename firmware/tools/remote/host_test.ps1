# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 RF-DIY.COM
$ErrorActionPreference = "Stop"
$root = "$env:USERPROFILE\aisgw"
$py = "$env:USERPROFILE\aisgw-venv\Scripts\python.exe"
$deps = "$root\deps"
New-Item -ItemType Directory -Force $deps | Out-Null
if (-not (Test-Path "$deps\NMEA2000")) { git clone -q --depth 1 https://github.com/ttlappalainen/NMEA2000.git "$deps\NMEA2000" }
$n2k = "$deps\NMEA2000\src"
$fw = "$root\firmware"
$out = "$root\build"
New-Item -ItemType Directory -Force $out | Out-Null
$srcs = @("$fw\test\host\test_n2kais.cpp", "$fw\lib\ais\src\AisEncoder.cpp", "$fw\lib\ais\src\N2kAis.cpp", "$fw\lib\ais\src\AisOwnShip.cpp",
          "$n2k\N2kMsg.cpp", "$n2k\N2kMessages.cpp", "$n2k\N2kTimer.cpp", "$n2k\N2kStream.cpp")
$ErrorActionPreference = "Continue"
& $py -m ziglang c++ -std=c++17 -O1 -Wall -Wno-unused-variable -I"$fw\lib\ais\src" -I"$n2k" @srcs -o "$out\test_n2kais.exe" 2>&1 | ForEach-Object { "$_" }
if ($LASTEXITCODE -ne 0) { "BUILD FAILED"; exit 1 }
& $py "$fw\test\host\run_tests.py" "$out\test_n2kais.exe"
& $py -m ziglang c++ -std=c++17 -O1 -Wall -I"$fw\lib\diag\src" "$fw\test\host\test_zip.cpp" "$fw\lib\diag\src\ZipStream.cpp" -o "$out\test_zip.exe" 2>&1 | ForEach-Object { "$_" }
if ($LASTEXITCODE -ne 0) { "BUILD FAILED (zip)"; exit 1 }
& "$out\test_zip.exe" "$out\test.zip"
& $py "$fw\test\host\check_zip.py" "$out\test.zip"
& $py -m ziglang c++ -std=c++17 -O1 -Wall -I"$fw\lib\alarm\src" "$fw\test\host\test_alarm.cpp" "$fw\lib\alarm\src\AlarmLogic.cpp" -o "$out\test_alarm.exe" 2>&1 | ForEach-Object { "$_" }
if ($LASTEXITCODE -ne 0) { "BUILD FAILED (alarmes)"; exit 1 }
& "$out\test_alarm.exe"
if ($LASTEXITCODE -ne 0) { "TESTS ALARMES EN ECHEC"; exit 1 }

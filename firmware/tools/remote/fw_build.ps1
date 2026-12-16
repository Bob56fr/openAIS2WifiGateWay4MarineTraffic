$env:PLATFORMIO_CORE_DIR = 'C:\pio'
Set-Location "$env:USERPROFILE\aisgw\firmware"
& "$env:USERPROFILE\aisgw-venv\Scripts\pio.exe" run 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch '^(Compiling|Archiving|Indexing|Unpacking|Downloading|\*\*\*)' }
"EXIT=$LASTEXITCODE"

# Writes this app's build output to the Watcher: the app into its OTA slot
# and the portrait sprite pack (build\sprites.bin) into the storage partition.
# Use this instead of "idf.py flash": that would overwrite the launcher
# (factory partition). Run after "idf.py build", in an ESP-IDF shell:
#
#   powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1 [-Port COM6]
#   ... -AppOnly       only the app (sprites unchanged)
#   ... -SpritesOnly   only the sprite pack
#
param(
    [string]$Port = "COM6",
    [string]$Slot = "ota_0",
    [int]$Baud = 2000000,
    [switch]$AppOnly,
    [switch]$SpritesOnly
)
$ErrorActionPreference = "Stop"
if (-not $env:IDF_PATH) { throw "Run ESP-IDF export.ps1 first." }

$root = Split-Path -Parent $PSScriptRoot
$parttool = Join-Path $env:IDF_PATH "components\partition_table\parttool.py"

function Write-Part([string]$name, [string]$file) {
    if (-not (Test-Path $file)) { throw "$file not found; run idf.py build first." }
    Write-Host "Writing $file to partition $name on $Port"
    python $parttool --port $Port --baud $Baud write_partition --partition-name $name --input $file
    if ($LASTEXITCODE -ne 0) { throw "parttool failed ($LASTEXITCODE)" }
}

if (-not $SpritesOnly) {
    $desc = Get-Content (Join-Path $root "build\project_description.json") -Raw | ConvertFrom-Json
    Write-Part $Slot (Join-Path $root ("build\" + $desc.app_bin))
}
if (-not $AppOnly) {
    # Not write_partition: that erases the whole storage partition, and
    # watcher-dungeon keeps its battle pictures at storage offset 0x800000.
    # write_flash erases only the sectors the pack covers.
    $file = Join-Path $root "build\sprites.bin"
    if (-not (Test-Path $file)) { throw "$file not found; run idf.py build first." }
    $info = python $parttool --port $Port --baud $Baud get_partition_info --partition-name storage --info offset
    if ($LASTEXITCODE -ne 0) { throw "parttool failed ($LASTEXITCODE)" }
    $addr = "0x{0:X}" -f [Convert]::ToInt64(($info | Select-Object -Last 1).Trim(), 16)
    Write-Host "Writing $file to storage ($addr) on $Port"
    python -m esptool --chip esp32s3 --port $Port --baud $Baud --before default_reset --after hard_reset write_flash $addr $file
    if ($LASTEXITCODE -ne 0) { throw "esptool failed ($LASTEXITCODE)" }
}

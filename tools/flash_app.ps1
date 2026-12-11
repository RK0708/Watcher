# Writes this app into its OTA slot on the Watcher. The portrait pack
# (build\sprites.bin) is not flashed: copy it to the memory card with
# tools\copy_to_card.ps1.
# Use this instead of "idf.py flash": that would overwrite the launcher
# (factory partition). Run after "idf.py build", in an ESP-IDF shell:
#
#   powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1 [-Port COM6]
#   ... -AppOnly       accepted for old habits; the same as no switch
#
param(
    [string]$Port = "COM6",
    [string]$Slot = "ota_0",
    [int]$Baud = 2000000,
    [switch]$AppOnly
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

if ($true) {
    $desc = Get-Content (Join-Path $root "build\project_description.json") -Raw | ConvertFrom-Json
    Write-Part $Slot (Join-Path $root ("build\" + $desc.app_bin))
}

# Writes this app's build output into its OTA slot on the Watcher.
# Use this instead of "idf.py flash": that would overwrite the launcher
# (factory partition). Run after "idf.py build", in an ESP-IDF shell:
#
#   powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1 [-Port COM6]
#
param(
    [string]$Port = "COM6",
    [string]$Slot = "ota_0",
    [int]$Baud = 2000000
)
$ErrorActionPreference = "Stop"
if (-not $env:IDF_PATH) { throw "Run ESP-IDF export.ps1 first." }

$root = Split-Path -Parent $PSScriptRoot
$desc = Get-Content (Join-Path $root "build\project_description.json") -Raw | ConvertFrom-Json
$bin = Join-Path $root ("build\" + $desc.app_bin)
if (-not (Test-Path $bin)) { throw "$bin not found; run idf.py build first." }

Write-Host "Writing $bin to partition $Slot on $Port"
python "$env:IDF_PATH\components\partition_table\parttool.py" --port $Port --baud $Baud write_partition --partition-name $Slot --input $bin
if ($LASTEXITCODE -ne 0) { throw "parttool failed ($LASTEXITCODE)" }
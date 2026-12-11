# Copies the picture packs to the Watcher's memory card in a card reader.
# Identical in plakoro-hp and watcher-dungeon: keep the two copies in step.
#
#   powershell -ExecutionPolicy Bypass -File tools\copy_to_card.ps1 -Drive E:
#
# Writes into <Drive>\WATCHER\ (the folder the firmware reads, sd_assets.h):
#   SPRITES.BIN  <- plakoro-hp\build\sprites.bin            (portraits; idf.py build in plakoro-hp)
#   BATTLE.BIN   <- watcher-dungeon\assets\battle_pack.bin  (battle pictures; tools\gen_battle_images.ps1)
# The two projects are looked for side by side (..\plakoro-hp, ..\watcher-dungeon);
# a pack that is not built is skipped. Only these files are touched; leftovers
# of the old flash-to-card copy (SPRITES.CRC, BATTLE.CRC) are removed.
param(
    [Parameter(Mandatory = $true)][string]$Drive,
    [switch]$SpritesOnly,
    [switch]$BattleOnly
)
$ErrorActionPreference = "Stop"
$esp = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$Drive = $Drive.TrimEnd('\', ':') + ':'
if (-not (Test-Path "$Drive\")) { throw "$Drive is not there: is the card in the reader?" }
$vol = New-Object System.IO.DriveInfo $Drive
if ($vol.DriveType -ne "Removable") { throw "$Drive is not a removable drive ($($vol.DriveType)); is it the memory card?" }
$dir = "$Drive\WATCHER"
New-Item -ItemType Directory -Force $dir | Out-Null

$packs = @()
if (-not $BattleOnly) { $packs += , @((Join-Path $esp "plakoro-hp\build\sprites.bin"), "SPRITES") }
if (-not $SpritesOnly) { $packs += , @((Join-Path $esp "watcher-dungeon\assets\battle_pack.bin"), "BATTLE") }
foreach ($p in $packs) {
    $src, $name = $p
    if (-not (Test-Path $src)) { Write-Host "skip $name : $src not built"; continue }
    $dst = "$dir\$name.BIN"
    Copy-Item $src $dst -Force
    Remove-Item "$dir\$name.CRC" -ErrorAction SilentlyContinue
    $a = (Get-FileHash $src -Algorithm SHA256).Hash
    $b = (Get-FileHash $dst -Algorithm SHA256).Hash
    if ($a -ne $b) { throw "$dst does not match $src after copying" }
    "{0,-12} {1,12:N0} bytes  <- {2}" -f "$name.BIN", (Get-Item $dst).Length, $src
}
Write-Host "Done. Eject the card safely before taking it out, then put it back in the Watcher."

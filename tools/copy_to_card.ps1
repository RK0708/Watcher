# Copies the picture packs and the battle music to the Watcher's memory card
# in a card reader.
# Identical in plakoro-hp and watcher-dungeon: keep the two copies in step.
#
#   powershell -ExecutionPolicy Bypass -File tools\copy_to_card.ps1 -Drive E:
#
# Writes into <Drive>\WATCHER\ (the folder the firmware reads, sd_assets.h):
#   SPRITES.BIN  <- plakoro-hp\build\sprites.bin            (portraits; idf.py build in plakoro-hp)
#   BATTLE.BIN   <- watcher-dungeon\assets\battle_pack.bin  (battle pictures; tools\gen_battle_images.ps1)
#   OBJECTS.BIN  <- watcher-dungeon\assets\objects_pack.bin (maze / menu pictures; tools\gen_objects.ps1)
#   FONTS.BIN    <- watcher-dungeon\assets\fonts_pack.bin   (Chinese font pixels; tools\gen_fonts.ps1)
#   TEXTURES.BIN <- watcher-dungeon\assets\textures_pack.bin (maze textures; tools\gen_textures.ps1)
#   *.WAV        <- watcher-dungeon\assets\music\*.WAV       (battle music; tools\gen_music.py)
# The two projects are looked for side by side (..\plakoro-hp, ..\watcher-dungeon);
# a pack that is not built is skipped. Only these files are touched; leftovers
# of the old flash-to-card copy (SPRITES.CRC, BATTLE.CRC) are removed.
param(
    [Parameter(Mandatory = $true)][string]$Drive,
    [switch]$SpritesOnly,
    [switch]$BattleOnly,
    [switch]$MusicOnly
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
if (-not ($BattleOnly -or $MusicOnly)) { $packs += , @((Join-Path $esp "plakoro-hp\build\sprites.bin"), "SPRITES.BIN") }
if (-not ($SpritesOnly -or $MusicOnly)) {
    # -BattleOnly: all of watcher-dungeon's packs
    $packs += , @((Join-Path $esp "watcher-dungeon\assets\battle_pack.bin"), "BATTLE.BIN")
    $packs += , @((Join-Path $esp "watcher-dungeon\assets\objects_pack.bin"), "OBJECTS.BIN")
    $packs += , @((Join-Path $esp "watcher-dungeon\assets\fonts_pack.bin"), "FONTS.BIN")
    $packs += , @((Join-Path $esp "watcher-dungeon\assets\textures_pack.bin"), "TEXTURES.BIN")
}
if (-not ($SpritesOnly -or $BattleOnly)) {
    $music = Join-Path $esp "watcher-dungeon\assets\music"
    if (Test-Path $music) { Get-ChildItem "$music\*.WAV" | ForEach-Object { $packs += , @($_.FullName, $_.Name.ToUpper()) } }
    else { Write-Host "skip music : $music not made (tools\gen_music.py)" }
}
foreach ($p in $packs) {
    $src, $name = $p
    if (-not (Test-Path $src)) { Write-Host "skip $name : $src not built"; continue }
    $dst = "$dir\$name"
    Copy-Item $src $dst -Force
    Remove-Item ("$dir\" + [IO.Path]::ChangeExtension($name, "CRC")) -ErrorAction SilentlyContinue
    $a = (Get-FileHash $src -Algorithm SHA256).Hash
    $b = (Get-FileHash $dst -Algorithm SHA256).Hash
    if ($a -ne $b) { throw "$dst does not match $src after copying" }
    "{0,-12} {1,12:N0} bytes  <- {2}" -f $name, (Get-Item $dst).Length, $src
}
Write-Host "Done. Eject the card safely before taking it out, then put it back in the Watcher."

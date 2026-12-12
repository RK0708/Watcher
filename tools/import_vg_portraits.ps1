# Rebuilds every animated portrait (assets/sprites/bin/*.spr) from the VG
# project's atlases (github.com/RK0708/VG, assets/plakoro/pokemon_portraits/
# animated/<id>_opponent.png: the front view; <id>_player.png: the back view,
# the player's side of a battle). Frame counts, columns and frame times come
# from VG's scripts/plakoro_character_portrait_catalog.gd.
#
#   powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 [-Vg ..\VG] [-Budget 400000]
#   powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 -View player
#   powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 [-View player] -Shiny
#
# -Shiny converts the shiny (異色) atlases instead (<id>_<view>_shiny.png, VG's
# SHINY_ANIMATIONS) into <id>_shiny.spr / <id>_back_shiny.spr.
#
# -View player writes <id>_back.spr (sprite id "<id>_back"), with the same
# sizes and budgets as the front views. (The pack lives on the memory card,
# so its size is no longer limited by the flash; -MaxStep, which drops frames,
# made animations visibly choppy and is best left at 1.)
#
# The VG atlases are 3D renders of up to 256 px per frame, far too big for the
# 8 MB sprite pack, so each one is shrunk: animations at 30 fps keep every
# second frame (15 fps), and the frame size starts at 160 px on the longer side
# and drops by 8 px until the .spr is at most -Budget bytes (not below 96 px;
# $BudgetFor below gives some portraits a larger budget).
param(
    [string]$Vg = "",
    [int]$Budget = 400000,
    [string]$Only = "",       # convert just this id (for testing)
    [ValidateSet("opponent", "player")]
    [string]$View = "opponent",
    [int]$MaxSize = 160,      # first frame size tried
    [int]$MinSize = 96,       # smallest frame size tried
    [int]$MaxStep = 1,        # keep every n-th of the frames at most (n = base step x this)
    [switch]$Shiny            # the shiny atlases (<id>_<view>_shiny.png)
)
$ErrorActionPreference = "Stop"
# Per-portrait budgets that override -Budget. 臭泥 has 80 slow frames; at
# 400 KB it shrank to 104 px and looked blurry next to the others.
# 噴火龍 (96 frames), 小火龍 (67) and 水箭龜 (40) shrank to 120-136 px at
# 400 KB and looked blurry; 噴火龍 is also shown 145% larger (wings), so it
# starts at 224 px.
$BudgetFor = @{ grimer = 1000000; charizard = 4000000; charmander = 1500000; blastoise = 1500000 }
# Per-portrait first frame size.
$MaxSizeFor = @{ charizard = 224 }
$suffix = if ($View -eq "player") { "_back" } else { "" }
$sheetTail = if ($Shiny) { "_shiny" } else { "" }
if ($Shiny) { $suffix += "_shiny" }
$root = Split-Path -Parent $PSScriptRoot
if (-not $Vg) { $Vg = Join-Path (Split-Path -Parent $root) "VG" }
$catalog = Join-Path $Vg "scripts\plakoro_character_portrait_catalog.gd"
$animDir = Join-Path $Vg "assets\plakoro\pokemon_portraits\animated"
$outDir = Join-Path $root "assets\sprites\bin"
$gen = Join-Path $PSScriptRoot "gen_sprite.ps1"

$re = 'animated/([a-z0-9]+)_' + $View + $sheetTail + '\.png", "frames": (\d+), "columns": (\d+), "frame_duration": ([\d.]+)'
$entries = Select-String -Path $catalog -Pattern $re | ForEach-Object {
    $m = $_.Matches[0].Groups
    [pscustomobject]@{ Id = $m[1].Value; Frames = [int]$m[2].Value; Cols = [int]$m[3].Value; Dur = [double]$m[4].Value }
}
if ($Only) { $entries = $entries | Where-Object Id -eq $Only }
if (-not $entries) { throw "no portraits found in $catalog" }

$total = 0
foreach ($e in $entries) {
    $rows = [math]::Ceiling($e.Frames / $e.Cols)
    $base = if ($e.Dur -lt 0.05) { 2 } else { 1 }
    $sheet = Join-Path $animDir "$($e.Id)_$View$sheetTail.png"
    $sid = "$($e.Id)$suffix"
    $out = Join-Path $outDir "$sid.spr"
    $limit = if ($BudgetFor.ContainsKey($e.Id)) { $BudgetFor[$e.Id] } else { $Budget }
    $done = $false
    $first = if ($MaxSizeFor.ContainsKey($e.Id)) { $MaxSizeFor[$e.Id] } else { $MaxSize }
    for ($size = $first; $size -ge $MinSize -and -not $done; $size -= 8) {
        for ($k = 1; $k -le $MaxStep -and -not $done; $k++) {
            $step = $base * $k
            $fps = [math]::Max(1, [math]::Round(1.0 / ($e.Dur * $step)))
            if ($k -gt 1 -and $fps -lt 5) { break }
            $info = & powershell -ExecutionPolicy Bypass -File $gen -Sheet $sheet -Id $sid -Cols $e.Cols -Rows $rows -Fps $fps -Step $step -MaxSize $size -OutDir $outDir |
                Select-String "frames \(" | Select-Object -Last 1
            $len = (Get-Item $out).Length
            $done = $len -le $limit
        }
    }
    $size += 8
    $total += $len
    "{0,-16} {1,3} px  {2,3} fps  {3,7:N0} bytes  {4}" -f $sid, $size, $fps, $len, $info
}
"total {0:N0} bytes ({1} portraits)" -f $total, @($entries).Count

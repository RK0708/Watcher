# Rebuilds every animated portrait (assets/sprites/bin/*.spr) from the VG
# project's atlases (github.com/RK0708/VG, assets/plakoro/pokemon_portraits/
# animated/<id>_opponent.png: the front view). Frame counts, columns and frame
# times come from VG's scripts/plakoro_character_portrait_catalog.gd.
#
#   powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 [-Vg ..\VG] [-Budget 400000]
#
# The VG atlases are 3D renders of up to 256 px per frame, far too big for the
# 8 MB sprite pack, so each one is shrunk: animations at 30 fps keep every
# second frame (15 fps), and the frame size starts at 160 px on the longer side
# and drops by 8 px until the .spr is at most -Budget bytes (not below 96 px;
# $BudgetFor below gives some portraits a larger budget).
param(
    [string]$Vg = "",
    [int]$Budget = 400000,
    [string]$Only = ""        # convert just this id (for testing)
)
$ErrorActionPreference = "Stop"
# Per-portrait budgets that override -Budget. 臭泥 has 80 slow frames; at
# 400 KB it shrank to 104 px and looked blurry next to the others.
$BudgetFor = @{ grimer = 1000000 }
$root = Split-Path -Parent $PSScriptRoot
if (-not $Vg) { $Vg = Join-Path (Split-Path -Parent $root) "VG" }
$catalog = Join-Path $Vg "scripts\plakoro_character_portrait_catalog.gd"
$animDir = Join-Path $Vg "assets\plakoro\pokemon_portraits\animated"
$outDir = Join-Path $root "assets\sprites\bin"
$gen = Join-Path $PSScriptRoot "gen_sprite.ps1"

$re = 'animated/(\w+)_opponent\.png", "frames": (\d+), "columns": (\d+), "frame_duration": ([\d.]+)'
$entries = Select-String -Path $catalog -Pattern $re | ForEach-Object {
    $m = $_.Matches[0].Groups
    [pscustomobject]@{ Id = $m[1].Value; Frames = [int]$m[2].Value; Cols = [int]$m[3].Value; Dur = [double]$m[4].Value }
}
if ($Only) { $entries = $entries | Where-Object Id -eq $Only }
if (-not $entries) { throw "no portraits found in $catalog" }

$total = 0
foreach ($e in $entries) {
    $rows = [math]::Ceiling($e.Frames / $e.Cols)
    $step = if ($e.Dur -lt 0.05) { 2 } else { 1 }
    $fps = [math]::Max(1, [math]::Round(1.0 / ($e.Dur * $step)))
    $sheet = Join-Path $animDir "$($e.Id)_opponent.png"
    $out = Join-Path $outDir "$($e.Id).spr"
    for ($size = 160; $size -ge 96; $size -= 8) {
        $info = & powershell -ExecutionPolicy Bypass -File $gen -Sheet $sheet -Id $e.Id -Cols $e.Cols -Rows $rows -Fps $fps -Step $step -MaxSize $size -OutDir $outDir |
            Select-String "frames \(" | Select-Object -Last 1
        $len = (Get-Item $out).Length
        $limit = if ($BudgetFor.ContainsKey($e.Id)) { $BudgetFor[$e.Id] } else { $Budget }
        if ($len -le $limit) { break }
    }
    $total += $len
    "{0,-11} {1,3} px  {2,3} fps  {3,7:N0} bytes  {4}" -f $e.Id, $size, $fps, $len, $info
}
"total {0:N0} bytes ({1} portraits)" -f $total, @($entries).Count

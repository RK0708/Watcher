# Builds and starts the PC simulator (sim\): the app's own code in a window,
# to check a change before flashing the Watcher. The same file in
# watcher-launcher, plakoro-hp and watcher-dungeon.
#
# It builds all three simulators (only what changed), so that the home screen
# can start the other two and they can go back to it, then starts this one.
#
#   powershell -ExecutionPolicy Bypass -File tools\sim.ps1            build + run
#   powershell -ExecutionPolicy Bypass -File tools\sim.ps1 -BuildOnly
#   powershell -ExecutionPolicy Bypass -File tools\sim.ps1 -NewSave   start without the saved data
#   ... -Play "3000 cw click 1500 shot:menu quit"   knob steps run by themselves (see sim\sim_main.c)
#   ... -Seed 42   the same dice and turn order every run
#   ... -Gym 3     (adventure) start in gym 3, on a copy of the save
#                  (<esp>\sim_save\gym_test.bin), so the real one is not touched
#   ... -EnemyHp 1 (adventure) opponents start on this HP: a quick win
#
# Needs MinGW-w64 (winget install BrechtSanders.WinLibs.POSIX.UCRT) and the
# ESP-IDF tools' cmake and ninja (already installed with ESP-IDF). The packs
# are read from watcher-dungeon\assets\ and plakoro-hp\build\sprites.bin, the
# same files tools\copy_to_card.ps1 copies to the card. The save data of all
# three is <esp>\sim_save\nvs.bin, as they share the nvs partition.
param([switch]$BuildOnly, [switch]$NewSave, [string]$Play, [string]$Seed, [int]$Gym, [int]$EnemyHp)
$ErrorActionPreference = "Stop"
$proj = Split-Path -Parent $PSScriptRoot
$esp = Split-Path -Parent $proj

$gcc = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*\mingw64\bin\gcc.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $gcc) { throw "MinGW-w64 not found: winget install BrechtSanders.WinLibs.POSIX.UCRT" }
$cmake = Get-ChildItem "$HOME\.espressif\tools\cmake\*\bin\cmake.exe" | Sort-Object FullName | Select-Object -Last 1
$ninja = Get-ChildItem "$HOME\.espressif\tools\ninja\*\ninja.exe" | Sort-Object FullName | Select-Object -Last 1
$env:PATH = "$($gcc.DirectoryName);$($cmake.DirectoryName);$($ninja.DirectoryName);" + $env:PATH

function Build-Sim([string]$dir) {
    $build = Join-Path $dir "build_sim"
    if (-not (Test-Path (Join-Path $build "build.ninja"))) {
        & $cmake.FullName -S (Join-Path $dir "sim") -B $build -G Ninja "-DCMAKE_C_COMPILER=$($gcc.FullName -replace '\\','/')" "-DCMAKE_MAKE_PROGRAM=$($ninja.FullName -replace '\\','/')" -DCMAKE_BUILD_TYPE=RelWithDebInfo | Out-Host
        if ($LASTEXITCODE) { return $false }
    }
    & $ninja.FullName -C $build | Out-Host
    return -not $LASTEXITCODE
}

$exe = $null
foreach ($p in "watcher-launcher", "plakoro-hp", "watcher-dungeon") {
    $dir = Join-Path $esp $p
    if (-not (Test-Path (Join-Path $dir "sim\CMakeLists.txt"))) { continue }
    $ok = Build-Sim $dir
    if ($dir -eq $proj) {
        if (-not $ok) { throw "build failed" }
        $exe = Get-ChildItem (Join-Path $dir "build_sim\*_sim.exe") | Select-Object -First 1
    } elseif (-not $ok) {
        Write-Warning "$p simulator did not build: it cannot be started from the home screen"
    }
}
if ($BuildOnly) { return }

if ($NewSave) {
    $save = Join-Path $esp "sim_save\nvs.bin"
    if (Test-Path $save) { Move-Item $save "$save.bak" -Force; "old save kept as $save.bak" }
}
if ($Gym -gt 0) {
    $save = Join-Path $esp "sim_save\nvs.bin"
    $test = Join-Path $esp "sim_save\gym_test.bin"
    if (Test-Path $save) { Copy-Item $save $test -Force } elseif (Test-Path $test) { Remove-Item $test }
    $env:SIM_SAVE = $test
    $env:SIM_GYM = "$Gym"
    "gym $Gym, on a copy of the save: $test"
}
if ($EnemyHp -gt 0) { $env:SIM_ENEMY_HP = "$EnemyHp" }
$simArgs = @()
if ($Play) { $simArgs += "--play", $Play }
if ($Seed) { $simArgs += "--seed", $Seed }
& $exe.FullName @simArgs

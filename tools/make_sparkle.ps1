# Builds the shiny sparkle animation (assets/sprites/bin/shiny_sparkle.spr)
# from the designer's sheet assets/effects/shiny_sparkle_sheet.png
# (Pokémon Ruby/Sapphire shiny sparkle effect, ripped by JoeyKobalt: 6 x 6
# cells of 89 x 75 px on magenta, 1 px grid lines, a caption below).
# The 35 cells are used in order (left to right, top to bottom); the 36th
# (bottom right, outside the magenta, marked with a white box) is not.
# Magenta becomes transparent; the cells are laid out again as 5 x 7 on a
# transparent sheet and converted with gen_sprite.ps1 (the firmware loops it
# over every shiny portrait):
#
#   powershell -ExecutionPolicy Bypass -File tools\make_sparkle.ps1
param([int]$Fps = 15)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName PresentationCore, WindowsBase
$root = Split-Path -Parent $PSScriptRoot
$src = Join-Path $root "assets\effects\shiny_sparkle_sheet.png"
$tmp = Join-Path $env:TEMP "shiny_sparkle_frames.png"

$CW = 89; $CH = 75; $PITCHX = 90; $PITCHY = 76; $N = 35; $OC = 5; $OR = 7

$s = [IO.File]::OpenRead($src)
$d = [Windows.Media.Imaging.BitmapDecoder]::Create($s, 'PreservePixelFormat', 'OnLoad')
$s.Close()
$c = New-Object Windows.Media.Imaging.FormatConvertedBitmap($d.Frames[0], [Windows.Media.PixelFormats]::Bgra32, $null, 0)
$W = $c.PixelWidth
$px = New-Object byte[] ($W * $c.PixelHeight * 4)
$c.CopyPixels($px, $W * 4, 0)

$OW = $CW * $OC; $OH = $CH * $OR
$out = New-Object byte[] ($OW * $OH * 4)
for ($k = 0; $k -lt $N; $k++) {
    $sx = ($k % 6) * $PITCHX; $sy = [math]::Floor($k / 6) * $PITCHY
    $dx = ($k % $OC) * $CW;   $dy = [math]::Floor($k / $OC) * $CH
    for ($y = 0; $y -lt $CH; $y++) {
        for ($x = 0; $x -lt $CW; $x++) {
            $i = (($sy + $y) * $W + $sx + $x) * 4
            $b = $px[$i]; $g = $px[$i + 1]; $r = $px[$i + 2]
            # Magenta, and the white box's white and pink edge pixels: transparent
            # (the stars are yellow and orange, blue <= 136).
            if ($r -gt 200 -and $b -gt 200) { continue }
            $o = (($dy + $y) * $OW + $dx + $x) * 4
            $out[$o] = $b; $out[$o + 1] = $g; $out[$o + 2] = $r; $out[$o + 3] = 255
        }
    }
}
$bmp = [Windows.Media.Imaging.BitmapSource]::Create($OW, $OH, 96, 96, [Windows.Media.PixelFormats]::Bgra32, $null, $out, $OW * 4)
$enc = New-Object Windows.Media.Imaging.PngBitmapEncoder
$enc.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bmp))
$fs = [IO.File]::Create($tmp); $enc.Save($fs); $fs.Close()

& powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "gen_sprite.ps1") -Sheet $tmp -Id shiny_sparkle -Cols $OC -Rows $OR -Fps $Fps
Remove-Item $tmp

# Generates the PLAKORO battle images (main/battle_images.c / .h, bimg_*).
#
#   powershell -ExecutionPolicy Bypass -File tools\gen_battle_images.ps1 [-VG ..\VG]
#
# If the VG project is found (default: ..\VG next to this project) the source
# images are first copied from VG assets/plakoro/ into assets/battle/; the
# images are then always built from assets/battle/, so the project still
# builds without VG. Output (LVGL 8, 16-bit colour with LV_COLOR_16_SWAP):
#
#   bimg_types[]       type chips 32x32, ordered like pk_type_t (battle_data.h)
#   bimg_faces[]       character die faces 40x40, ordered like pk_face_t
#   bimg_evo_success / bimg_evo_failure   evolution die faces 40x40
#   bimg_roll_success / bimg_roll_failure 擲骰「成功」「失敗」 text, 300 px wide
#   bimg_background    neon casino battlefield: centre square scaled to 412x412
#
# Pokemon portraits are not here: they come from the storage sprite pack.
param(
    [string]$VG = ""
)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$assets = Join-Path $root "assets\battle"
$mainDir = Join-Path $root "main"
if (-not $VG) { $VG = Join-Path (Split-Path -Parent $root) "VG" }

# name, source in VG assets/plakoro, file in assets/battle, width, height (0 = keep aspect), crop centre square
$types = "grass", "fire", "water", "electric", "psychic", "fighting", "dark", "steel", "dragon", "flying", "none"
$faces = "standing", "upside_down", "supine", "prone", "lying_left", "lying_right"
$images = @()
foreach ($t in $types) { $images += , @("type_$t", "types\type_$t.png", "types\type_$t.png", 32, 32, $false) }
foreach ($f in $faces) { $images += , @("face_$f", "character_die_faces\face_$f.jpg", "faces\face_$f.jpg", 40, 40, $false) }
$images += , @("evo_success", "evolution\evolution_success.png", "evolution\evolution_success.png", 40, 40, $false)
$images += , @("evo_failure", "evolution\evolution_fail.png", "evolution\evolution_fail.png", 40, 40, $false)
$images += , @("roll_success", "battle\roll_result_success.png", "roll\roll_result_success.png", 300, 0, $false)
$images += , @("roll_failure", "battle\roll_result_failure.png", "roll\roll_result_failure.png", 300, 0, $false)
$images += , @("background", "battle\casino_battle_background_neon.png", "background\casino_battle_background_neon.png", 412, 412, $true)

$vgAssets = Join-Path $VG "assets\plakoro"
if (Test-Path $vgAssets) {
    Write-Host "Copying source images from $vgAssets"
    foreach ($im in $images) {
        $dst = Join-Path $assets $im[2]
        New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
        Copy-Item (Join-Path $vgAssets $im[1]) $dst -Force
    }
} else {
    Write-Host "VG not found at $VG; using the images already in assets\battle"
}

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;

public static class BattleImg
{
    // Returns the C definition of one lv_img_dsc_t.
    public static string Convert(string path, string name, int w, int h, bool cropSquare, out bool hasAlpha, out int outW, out int outH)
    {
        using (Image src = Image.FromFile(path))
        {
            Rectangle srcRect = new Rectangle(0, 0, src.Width, src.Height);
            if (cropSquare)
            {
                int side = Math.Min(src.Width, src.Height);
                srcRect = new Rectangle((src.Width - side) / 2, (src.Height - side) / 2, side, side);
            }
            if (h <= 0) h = (int)Math.Round((double)w * srcRect.Height / srcRect.Width);
            hasAlpha = Image.IsAlphaPixelFormat(src.PixelFormat);

            using (Bitmap dst = new Bitmap(w, h, PixelFormat.Format32bppPArgb))
            {
                using (Graphics g = Graphics.FromImage(dst))
                {
                    g.Clear(Color.Transparent);
                    g.CompositingMode = CompositingMode.SourceCopy;
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    g.SmoothingMode = SmoothingMode.HighQuality;
                    using (ImageAttributes ia = new ImageAttributes())
                    {
                        ia.SetWrapMode(WrapMode.TileFlipXY);
                        g.DrawImage(src, new Rectangle(0, 0, w, h), srcRect.X, srcRect.Y, srcRect.Width, srcRect.Height, GraphicsUnit.Pixel, ia);
                    }
                }
                // Read back as straight (non-premultiplied) ARGB.
                BitmapData bd = dst.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                byte[] px = new byte[bd.Stride * h];
                Marshal.Copy(bd.Scan0, px, 0, px.Length);
                int stride = bd.Stride;
                dst.UnlockBits(bd);

                bool anyAlpha = false;
                for (int y = 0; y < h && !anyAlpha; y++)
                    for (int x = 0; x < w; x++)
                        if (px[y * stride + x * 4 + 3] != 255) { anyAlpha = true; break; }
                hasAlpha = hasAlpha && anyAlpha;

                int bpp = hasAlpha ? 3 : 2;
                StringBuilder sb = new StringBuilder();
                sb.AppendFormat("static const uint8_t {0}_map[] = {{\n", name);
                int n = 0;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++)
                    {
                        int o = y * stride + x * 4;
                        int b = px[o], gr = px[o + 1], r = px[o + 2], a = px[o + 3];
                        int c = ((r >> 3) << 11) | ((gr >> 2) << 5) | (b >> 3);
                        // LV_COLOR_16_SWAP: high byte first
                        if (n % 24 == 0) sb.Append("   ");
                        sb.AppendFormat(" 0x{0:x2}, 0x{1:x2},", (c >> 8) & 0xFF, c & 0xFF);
                        n += 2;
                        if (hasAlpha) { sb.AppendFormat(" 0x{0:x2},", a); n++; }
                        if (n % 24 >= 22 || (x == w - 1 && y == h - 1)) { sb.Append('\n'); n = 0; }
                    }
                sb.AppendLine("};");
                sb.AppendFormat("const lv_img_dsc_t {0} = {{\n", name);
                sb.AppendFormat("    .header.cf = {0},\n", hasAlpha ? "LV_IMG_CF_TRUE_COLOR_ALPHA" : "LV_IMG_CF_TRUE_COLOR");
                sb.AppendLine("    .header.always_zero = 0,");
                sb.AppendFormat("    .header.w = {0},\n", w);
                sb.AppendFormat("    .header.h = {0},\n", h);
                sb.AppendFormat("    .data_size = {0},\n", w * h * bpp);
                sb.AppendFormat("    .data = {0}_map,\n", name);
                sb.AppendLine("};");
                sb.AppendLine();
                outW = w; outH = h;
                return sb.ToString();
            }
        }
    }
}
'@

$c = New-Object Text.StringBuilder
[void]$c.AppendLine("/* Generated by tools/gen_battle_images.ps1 from assets/battle - do not edit. */")
[void]$c.AppendLine("#include `"battle_images.h`"")
[void]$c.AppendLine("")
[void]$c.AppendLine("#if LV_COLOR_DEPTH != 16 || LV_COLOR_16_SWAP != 1")
[void]$c.AppendLine("#error `"battle_images.c is generated for 16-bit colour with LV_COLOR_16_SWAP`"")
[void]$c.AppendLine("#endif")
[void]$c.AppendLine("")
$total = 0
foreach ($im in $images) {
    $path = Join-Path $assets $im[2]
    if (-not (Test-Path $path)) { throw "$path not found (copy it from VG assets/plakoro/$($im[1]))" }
    $hasA = $false; $w = 0; $h = 0
    $src = [BattleImg]::Convert($path, "bimg_" + $im[0], $im[3], $im[4], $im[5], [ref]$hasA, [ref]$w, [ref]$h)
    [void]$c.Append($src)
    $bytes = $w * $h * $(if ($hasA) { 3 } else { 2 })
    $total += $bytes
    Write-Host ("  bimg_{0,-14} {1,3}x{2,-3} {3,-5} {4,8:N0} bytes" -f $im[0], $w, $h, $(if ($hasA) { "alpha" } else { "" }), $bytes)
}
[void]$c.AppendLine("const lv_img_dsc_t *const bimg_types[PK_TYPE_COUNT] = {")
foreach ($t in $types) { [void]$c.AppendLine("    &bimg_type_$t,") }
[void]$c.AppendLine("};")
[void]$c.AppendLine("")
[void]$c.AppendLine("const lv_img_dsc_t *const bimg_faces[PK_FACE_COUNT] = {")
foreach ($f in $faces) { [void]$c.AppendLine("    &bimg_face_$f,") }
[void]$c.AppendLine("};")

$hdr = @"
/* Generated by tools/gen_battle_images.ps1 from assets/battle - do not edit. */
#pragma once

#include "lvgl.h"
#include "battle_data.h"

extern const lv_img_dsc_t *const bimg_types[PK_TYPE_COUNT];  /* by pk_type_t, 32x32 */
extern const lv_img_dsc_t *const bimg_faces[PK_FACE_COUNT];  /* by pk_face_t, 40x40 */
extern const lv_img_dsc_t bimg_evo_success;   /* evolution die success, 40x40 */
extern const lv_img_dsc_t bimg_evo_failure;   /* evolution die failure, 40x40 */
extern const lv_img_dsc_t bimg_roll_success;  /* 成功 text, 300 px wide */
extern const lv_img_dsc_t bimg_roll_failure;  /* 失敗 text, 300 px wide */
extern const lv_img_dsc_t bimg_background;    /* battlefield, 412x412 */
"@

$utf8 = New-Object Text.UTF8Encoding $false
[IO.File]::WriteAllText((Join-Path $mainDir "battle_images.h"), $hdr.Replace("`r`n", "`n") + "`n", $utf8)
[IO.File]::WriteAllText((Join-Path $mainDir "battle_images.c"), $c.ToString().Replace("`r`n", "`n"), $utf8)
Write-Host ("Wrote main\battle_images.c ({0:N0} bytes of pixel data)" -f $total)

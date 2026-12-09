# Converts a sprite sheet (PNG/WebP/GIF..., transparent background, frames laid
# out on a regular grid, left-to-right then top-to-bottom) into an animated
# portrait for the PLAKORO HP firmware: main/images/spr_<Id>.c
#
#   powershell -ExecutionPolicy Bypass -File tools\gen_sprite.ps1 -Sheet aggron.webp -Id aggron -Cols 19 -Rows 4
#
# Frames are cropped to the union of their content (so the character does not
# jump around), colours go into one shared palette (index 0 = transparent) and
# every frame is stored run-length encoded. The firmware decodes one frame at a
# time into a RAM buffer and scales it on screen.
param(
    [Parameter(Mandatory = $true)][string]$Sheet,
    [Parameter(Mandatory = $true)][string]$Id,
    [int]$Cols = 0,
    [int]$Rows = 0,
    [int]$Fps = 15,
    [int]$Step = 1,         # keep every Nth frame
    [string]$OutDir = ""
)
$ErrorActionPreference = "Stop"
if (-not $OutDir) { $OutDir = Join-Path (Split-Path -Parent $PSScriptRoot) "main\images" }

Add-Type -AssemblyName PresentationCore, WindowsBase
Add-Type -ReferencedAssemblies PresentationCore, WindowsBase, System.Xaml -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Windows.Media;
using System.Windows.Media.Imaging;

public static class SpriteGen
{
    public static int Width, Height;
    public static byte[] Px; // BGRA

    public static void Load(string path)
    {
        using (FileStream s = File.OpenRead(path))
        {
            BitmapDecoder d = BitmapDecoder.Create(s, BitmapCreateOptions.PreservePixelFormat, BitmapCacheOption.OnLoad);
            FormatConvertedBitmap c = new FormatConvertedBitmap(d.Frames[0], PixelFormats.Bgra32, null, 0);
            Width = c.PixelWidth; Height = c.PixelHeight;
            Px = new byte[Width * Height * 4];
            c.CopyPixels(Px, Width * 4, 0);
        }
    }

    static bool Ink(int x, int y) { return Px[(y * Width + x) * 4 + 3] >= 128; }

    // Finest uniform grid whose inner lines run (almost) only through empty space.
    // Returns { cols, rows }.
    public static int[] GuessGrid()
    {
        int[] colInk = new int[Width], rowInk = new int[Height];
        for (int y = 0; y < Height; y++)
            for (int x = 0; x < Width; x++)
                if (Ink(x, y)) { colInk[x]++; rowInk[y]++; }

        return new int[] { BestDivisions(colInk, Width), BestDivisions(rowInk, Height) };
    }

    // Sheets are tightly packed grids, so neighbouring sprites may touch. A true
    // cell boundary crosses far less ink than average; a wrong one cuts through
    // sprite bodies. Pick the largest division count whose boundary lines carry
    // at most 25 % of the average ink per line.
    static int BestDivisions(int[] ink, int len)
    {
        double mean = 0;
        foreach (int v in ink) mean += v;
        mean /= len;
        if (mean <= 0) return 1;

        int best = 1;
        for (int n = 2; n <= len / 16; n++)
        {
            double sum = 0;
            for (int k = 1; k < n; k++)
            {
                int p = (int)Math.Round((double)k * len / n);
                sum += Math.Min(ink[Math.Max(p - 1, 0)], Math.Min(ink[Math.Min(p, len - 1)], ink[Math.Min(p + 1, len - 1)]));
            }
            if (sum / (n - 1) <= 0.25 * mean) best = n;
        }
        return best;
    }

    public static string Convert(string id, int cols, int rows, int fps, int step, string outPath)
    {
        // 1. cells with content, and the union of their content boxes (cell-relative)
        List<int[]> cells = new List<int[]>(); // x0,y0
        int ux0 = int.MaxValue, uy0 = int.MaxValue, ux1 = -1, uy1 = -1;
        int semi = 0;
        for (int r = 0; r < rows; r++)
            for (int c = 0; c < cols; c++)
            {
                int x0 = (int)Math.Round((double)c * Width / cols), x1 = (int)Math.Round((double)(c + 1) * Width / cols);
                int y0 = (int)Math.Round((double)r * Height / rows), y1 = (int)Math.Round((double)(r + 1) * Height / rows);
                int bx0 = int.MaxValue, by0 = int.MaxValue, bx1 = -1, by1 = -1;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++)
                    {
                        byte a = Px[(y * Width + x) * 4 + 3];
                        if (a > 0 && a < 255) semi++;
                        if (a >= 128)
                        {
                            if (x < bx0) bx0 = x; if (x > bx1) bx1 = x;
                            if (y < by0) by0 = y; if (y > by1) by1 = y;
                        }
                    }
                if (bx1 < 0) continue;
                cells.Add(new int[] { x0, y0 });
                ux0 = Math.Min(ux0, bx0 - x0); ux1 = Math.Max(ux1, bx1 - x0);
                uy0 = Math.Min(uy0, by0 - y0); uy1 = Math.Max(uy1, by1 - y0);
            }
        if (cells.Count == 0) throw new Exception("no frames found");
        List<int[]> frames = new List<int[]>();
        for (int i = 0; i < cells.Count; i += Math.Max(1, step)) frames.Add(cells[i]);
        int fw = ux1 - ux0 + 1, fh = uy1 - uy0 + 1;

        // 2. palette (RGB565-quantised colours, index 0 = transparent)
        Dictionary<int, int> counts = new Dictionary<int, int>();
        foreach (int[] f in frames)
            for (int y = 0; y < fh; y++)
                for (int x = 0; x < fw; x++)
                {
                    int k = Key(f[0] + ux0 + x, f[1] + uy0 + y);
                    if (k < 0) continue;
                    int n; counts.TryGetValue(k, out n); counts[k] = n + 1;
                }
        List<KeyValuePair<int, int>> byPop = new List<KeyValuePair<int, int>>(counts);
        byPop.Sort((a, b) => b.Value.CompareTo(a.Value));
        List<int> pal = new List<int>();
        for (int i = 0; i < byPop.Count && i < 255; i++) pal.Add(byPop[i].Key);
        Dictionary<int, int> map = new Dictionary<int, int>();
        foreach (KeyValuePair<int, int> kv in counts) map[kv.Key] = Nearest(pal, kv.Key) + 1;

        // 3. frames -> indices -> RLE
        List<byte> data = new List<byte>();
        List<int> offsets = new List<int>();
        byte[] idx = new byte[fw * fh];
        foreach (int[] f in frames)
        {
            for (int y = 0; y < fh; y++)
                for (int x = 0; x < fw; x++)
                {
                    int k = Key(f[0] + ux0 + x, f[1] + uy0 + y);
                    idx[y * fw + x] = (byte)(k < 0 ? 0 : map[k]);
                }
            offsets.Add(data.Count);
            Rle(idx, data);
        }

        // 4. C source
        StringBuilder sb = new StringBuilder();
        sb.AppendFormat("/* Sprite '{0}': {1} frames, {2}x{3} px, {4} colours, {5} fps.\n", id, frames.Count, fw, fh, pal.Count, fps);
        sb.AppendLine(" * Generated by tools/gen_sprite.ps1 - do not edit. */");
        sb.AppendLine("#include \"sprite.h\"");
        sb.AppendLine();
        sb.AppendLine("static const uint8_t palette[] = {");
        sb.AppendLine("    0x00, 0x00, 0x00, /* 0: transparent */");
        foreach (int k in pal)
        {
            int r = (k >> 11) & 0x1F, g = (k >> 5) & 0x3F, b = k & 0x1F;
            sb.AppendFormat("    0x{0:x2}, 0x{1:x2}, 0x{2:x2},\n", (r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2));
        }
        sb.AppendLine("};");
        sb.AppendLine();
        sb.AppendLine("static const uint32_t frame_offsets[] = {");
        for (int i = 0; i < offsets.Count; i += 10)
        {
            sb.Append("   ");
            for (int j = i; j < Math.Min(i + 10, offsets.Count); j++) sb.AppendFormat(" {0},", offsets[j]);
            sb.AppendLine();
        }
        sb.AppendLine("};");
        sb.AppendLine();
        sb.AppendLine("static const uint8_t data[] = {");
        for (int i = 0; i < data.Count; i += 20)
        {
            sb.Append("   ");
            for (int j = i; j < Math.Min(i + 20, data.Count); j++) sb.AppendFormat(" 0x{0:x2},", data[j]);
            sb.AppendLine();
        }
        sb.AppendLine("};");
        sb.AppendLine();
        sb.AppendFormat("const pk_sprite_t spr_{0} = {{\n", id);
        sb.AppendFormat("    .w = {0}, .h = {1}, .frame_count = {2}, .fps = {3},\n", fw, fh, frames.Count, fps);
        sb.AppendFormat("    .palette_count = {0}, .palette = palette,\n", pal.Count + 1);
        sb.AppendLine("    .frame_offsets = frame_offsets, .data = data,");
        sb.AppendLine("};");
        File.WriteAllText(outPath, sb.ToString(), new UTF8Encoding(false));

        // 5. preview PNG decoded back from the RLE data (checks cropping and encoding)
        WritePreview(Path.ChangeExtension(outPath, null) + "_preview.png", data, offsets, pal, fw, fh);

        return string.Format("{0} frames (of {1} cells), {2}x{3} px, {4} colours (sheet had {5}), {6} semi-transparent px, {7:N0} bytes RLE ({8:N0} raw)",
            frames.Count, cells.Count, fw, fh, pal.Count, counts.Count, semi, data.Count, fw * fh * frames.Count);
    }

    static void WritePreview(string path, List<byte> data, List<int> offsets, List<int> pal, int fw, int fh)
    {
        const int perRow = 10, gap = 4;
        int n = offsets.Count, rowsN = (n + perRow - 1) / perRow;
        int W = perRow * (fw + gap) + gap, H = rowsN * (fh + gap) + gap;
        byte[] img = new byte[W * H * 4];
        for (int i = 0; i < W * H; i++) { img[i * 4] = 0x30; img[i * 4 + 1] = 0x30; img[i * 4 + 2] = 0x30; img[i * 4 + 3] = 255; }
        for (int f = 0; f < n; f++)
        {
            int ox = gap + (f % perRow) * (fw + gap), oy = gap + (f / perRow) * (fh + gap);
            int p = offsets[f], k = 0;
            while (k < fw * fh)
            {
                int c = data[p++];
                int cnt; bool rep = c >= 0x80;
                cnt = rep ? c - 0x80 + 2 : c + 1;
                for (int j = 0; j < cnt && k < fw * fh; j++, k++)
                {
                    int v = rep ? data[p] : data[p + j];
                    int x = ox + k % fw, y = oy + k / fw, o = (y * W + x) * 4;
                    if (v == 0) { img[o] = 0x50; img[o + 1] = 0x50; img[o + 2] = 0x50; continue; }
                    int q = pal[v - 1];
                    img[o + 2] = (byte)(((q >> 11) & 0x1F) << 3); img[o + 1] = (byte)(((q >> 5) & 0x3F) << 2); img[o] = (byte)((q & 0x1F) << 3);
                }
                p += rep ? 1 : cnt;
            }
        }
        BitmapSource bs = BitmapSource.Create(W, H, 96, 96, PixelFormats.Bgra32, null, img, W * 4);
        PngBitmapEncoder enc = new PngBitmapEncoder();
        enc.Frames.Add(BitmapFrame.Create(bs));
        using (FileStream s = File.Create(path)) enc.Save(s);
    }

    // -1 = transparent, otherwise RGB565 key
    static int Key(int x, int y)
    {
        if (x < 0 || y < 0 || x >= Width || y >= Height) return -1;
        int i = (y * Width + x) * 4;
        if (Px[i + 3] < 128) return -1;
        return ((Px[i + 2] >> 3) << 11) | ((Px[i + 1] >> 2) << 5) | (Px[i] >> 3);
    }

    static int Nearest(List<int> pal, int k)
    {
        int r = (k >> 11) << 3, g = ((k >> 5) & 0x3F) << 2, b = (k & 0x1F) << 3;
        int best = 0, bd = int.MaxValue;
        for (int i = 0; i < pal.Count; i++)
        {
            int p = pal[i];
            int dr = ((p >> 11) << 3) - r, dg = (((p >> 5) & 0x3F) << 2) - g, db = ((p & 0x1F) << 3) - b;
            int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }

    // Byte stream: n < 0x80 -> (n + 1) literal bytes follow; n >= 0x80 -> next byte repeated (n - 0x80 + 2) times.
    static void Rle(byte[] src, List<byte> dst)
    {
        int i = 0;
        while (i < src.Length)
        {
            int run = 1;
            while (i + run < src.Length && src[i + run] == src[i] && run < 129) run++;
            if (run >= 2)
            {
                dst.Add((byte)(0x80 + run - 2)); dst.Add(src[i]); i += run;
                continue;
            }
            int start = i, lit = 0;
            while (i < src.Length && lit < 128)
            {
                if (i + 1 < src.Length && src[i + 1] == src[i]) break;
                i++; lit++;
            }
            dst.Add((byte)(lit - 1));
            for (int j = start; j < start + lit; j++) dst.Add(src[j]);
        }
    }
}
'@

[SpriteGen]::Load((Resolve-Path $Sheet).Path)
Write-Host "Sheet: $([SpriteGen]::Width) x $([SpriteGen]::Height)"
if ($Cols -le 0 -or $Rows -le 0) {
    $g = [SpriteGen]::GuessGrid()
    if ($Cols -le 0) { $Cols = $g[0] }
    if ($Rows -le 0) { $Rows = $g[1] }
    Write-Host "Grid: $Cols x $Rows (auto; pass -Cols/-Rows to override)"
}
New-Item -ItemType Directory -Force $OutDir | Out-Null
$out = Join-Path $OutDir "spr_$Id.c"
$info = [SpriteGen]::Convert($Id, $Cols, $Rows, $Fps, $Step, $out)
Write-Host $info
Write-Host "Wrote $out"

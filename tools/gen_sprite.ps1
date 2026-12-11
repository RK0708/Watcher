# Converts a sprite sheet (PNG/WebP/GIF..., transparent background, frames laid
# out on a regular grid, left-to-right then top-to-bottom) into an animated
# portrait for the PLAKORO HP firmware: assets/sprites/bin/<Id>.spr
#
#   powershell -ExecutionPolicy Bypass -File tools\gen_sprite.ps1 -Sheet aggron.webp -Id aggron -Cols 19 -Rows 4
#
# Frames are cropped to the union of their content (so the character does not
# jump around), colours go into one shared palette (index 0 = transparent) and
# every frame is stored run-length encoded. The build packs all .spr files into
# build/sprites.bin for the "storage" partition (tools/pack_sprites.py); the
# firmware decodes one frame at a time into a RAM buffer and scales it on
# screen. A decoded preview goes to assets/previews/<Id>_preview.png.
param(
    [Parameter(Mandatory = $true)][string]$Sheet,
    [Parameter(Mandatory = $true)][string]$Id,
    [int]$Cols = 0,
    [int]$Rows = 0,
    [int]$Fps = 15,
    [int]$Step = 1,         # keep every Nth frame
    [int]$MaxSize = 0,      # shrink frames so the longer side is at most this (0 = keep)
    [string]$OutDir = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $OutDir) { $OutDir = Join-Path $root "assets\sprites\bin" }
$preview = Join-Path $root "assets\previews\$($Id)_preview.png"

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

    public static string Convert(string id, int cols, int rows, int fps, int step, int maxSize, string outPath, string previewPath)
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
        int cw = ux1 - ux0 + 1, ch = uy1 - uy0 + 1;
        int fw = cw, fh = ch;
        if (maxSize > 0 && Math.Max(cw, ch) > maxSize)
        {
            double k = (double)maxSize / Math.Max(cw, ch);
            fw = Math.Max(1, (int)Math.Round(cw * k)); fh = Math.Max(1, (int)Math.Round(ch * k));
        }
        // Each kept frame as RGB565 keys (-1 = transparent), shrunk if needed.
        List<int[]> keys = new List<int[]>();
        foreach (int[] f in frames) keys.Add(FrameKeys(f[0] + ux0, f[1] + uy0, cw, ch, fw, fh));

        // 2. palette (RGB565-quantised colours, index 0 = transparent)
        Dictionary<int, int> counts = new Dictionary<int, int>();
        foreach (int[] fk in keys)
            for (int i = 0; i < fw * fh; i++)
                {
                    int k = fk[i];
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
        foreach (int[] fk in keys)
        {
            for (int i = 0; i < fw * fh; i++)
                idx[i] = (byte)(fk[i] < 0 ? 0 : map[fk[i]]);
            offsets.Add(data.Count);
            Rle(idx, data);
        }

        // 4. .spr file (layout documented in main/sprite.h), little-endian
        using (MemoryStream ms = new MemoryStream())
        using (BinaryWriter bw = new BinaryWriter(ms))
        {
            bw.Write(Encoding.ASCII.GetBytes("PKS1"));
            bw.Write((ushort)fw);
            bw.Write((ushort)fh);
            bw.Write((ushort)frames.Count);
            bw.Write((byte)fps);
            bw.Write((byte)0);
            bw.Write((ushort)(pal.Count + 1));
            bw.Write((ushort)0);
            bw.Write((uint)data.Count);
            bw.Write(new byte[] { 0, 0, 0 }); // index 0: transparent
            foreach (int k in pal)
            {
                int r = (k >> 11) & 0x1F, g = (k >> 5) & 0x3F, b = k & 0x1F;
                bw.Write((byte)((r << 3) | (r >> 2)));
                bw.Write((byte)((g << 2) | (g >> 4)));
                bw.Write((byte)((b << 3) | (b >> 2)));
            }
            while (ms.Length % 4 != 0) bw.Write((byte)0);
            foreach (int o in offsets) bw.Write((uint)o);
            bw.Write(data.ToArray());
            bw.Flush();
            File.WriteAllBytes(outPath, ms.ToArray());
        }

        // 5. preview PNG decoded back from the RLE data (checks cropping and encoding)
        Directory.CreateDirectory(Path.GetDirectoryName(previewPath));
        WritePreview(previewPath, data, offsets, pal, fw, fh);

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

    // The cw x ch area at (sx, sy) as fw x fh RGB565 keys (-1 = transparent).
    // When shrinking, each output pixel averages a 4x4 grid of samples
    // (premultiplied by alpha) and is opaque if the average alpha >= 128.
    static int[] FrameKeys(int sx, int sy, int cw, int ch, int fw, int fh)
    {
        int[] r = new int[fw * fh];
        if (fw == cw && fh == ch)
        {
            for (int y = 0; y < fh; y++)
                for (int x = 0; x < fw; x++)
                    r[y * fw + x] = Key(sx + x, sy + y);
            return r;
        }
        const int S = 4;
        double kx = (double)cw / fw, ky = (double)ch / fh;
        for (int y = 0; y < fh; y++)
            for (int x = 0; x < fw; x++)
            {
                double ta = 0, tr = 0, tg = 0, tb = 0;
                for (int j = 0; j < S; j++)
                    for (int i = 0; i < S; i++)
                    {
                        int px = sx + (int)((x + (i + 0.5) / S) * kx), py = sy + (int)((y + (j + 0.5) / S) * ky);
                        if (px < 0 || py < 0 || px >= Width || py >= Height) continue;
                        int o = (py * Width + px) * 4;
                        double a = Px[o + 3];
                        ta += a; tb += Px[o] * a; tg += Px[o + 1] * a; tr += Px[o + 2] * a;
                    }
                if (ta / (S * S) < 128) { r[y * fw + x] = -1; continue; }
                int R = (int)Math.Min(255, tr / ta + 0.5), G = (int)Math.Min(255, tg / ta + 0.5), B = (int)Math.Min(255, tb / ta + 0.5);
                r[y * fw + x] = ((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3);
            }
        return r;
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
$out = Join-Path $OutDir "$Id.spr"
$info = [SpriteGen]::Convert($Id, $Cols, $Rows, $Fps, $Step, $MaxSize, $out, $preview)
Write-Host $info
Write-Host "Wrote $out"

# Windows version of photo_nxi.py + mknxi.py, needing no Python or PIL:
# a photo of the real machine on a plain white background -> core.nxi (258x108,
# Next colours) plus a 4x preview PNG.
#
#   powershell -ExecutionPolicy Bypass -File tools\photo_nxi.ps1 -Photo assets\oric1_photo.jpg `
#       -Nxi sdcard\machines\oric\core.nxi -Preview assets\core_nxi_preview.png
param(
    [Parameter(Mandatory)] [string]$Photo,
    [Parameter(Mandatory)] [string]$Nxi,
    [string]$Preview = '',
    [int]$Tol = 18,          # how near white counts as background
    [int]$MaxHeight = 100,   # tallest the machine may be
    [int]$MaxWidth = 250,    # widest the machine may be
    [int]$Base = 104,        # row the machine stands on
    [double]$Sat = 1.15,
    [double]$Contrast = 1.1
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies ([System.Drawing.Bitmap].Assembly.Location) -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Linq;
using System.Runtime.InteropServices;

public static class PhotoNxi {
    const int W = 258, H = 108, FLOOR_Y = 84;
    static readonly int[] SKY = {36, 36, 109}, FLOOR = {0, 0, 72};
    static readonly byte[] FIXED = {0x00,0x00,0x01,0x00,0x2a,0x01,0xff,0x01,0x92,0x01,0x25,0x01,0x7b,0x01,0xe4,0x01,
                                    0x59,0x00,0x03,0x01,0xfd,0x00,0xf0,0x00,0xfc,0x01,0xb7,0x00,0x55,0x00,0x17,0x00};

    static int[] Read(Bitmap b) {
        var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        int[] px = new int[b.Width * b.Height]; Marshal.Copy(d.Scan0, px, 0, px.Length); b.UnlockBits(d); return px;
    }
    static Bitmap Make(int[] px, int w, int h) {
        var b = new Bitmap(w, h, PixelFormat.Format32bppArgb);
        var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
        Marshal.Copy(px, 0, d.Scan0, px.Length); b.UnlockBits(d); return b;
    }
    static int Snap(double v) { int q = (int)Math.Round(Math.Max(0, Math.Min(255, v)) * 7 / 255); return (int)Math.Round(q * 255.0 / 7); }
    static bool[] Morph(bool[] m, int w, int h, bool dilate) {
        // 5x5 max (dilate) or min (erode) filter, done as two 1-D passes
        bool[] t = new bool[m.Length], o = new bool[m.Length];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            bool v = !dilate;
            for (int k = -2; k <= 2; k++) { int xx = Math.Max(0, Math.Min(w - 1, x + k)); if (dilate) v |= m[y * w + xx]; else v &= m[y * w + xx]; }
            t[y * w + x] = v;
        }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            bool v = !dilate;
            for (int k = -2; k <= 2; k++) { int yy = Math.Max(0, Math.Min(h - 1, y + k)); if (dilate) v |= t[yy * w + x]; else v &= t[yy * w + x]; }
            o[y * w + x] = v;
        }
        return o;
    }

    public static string Run(string photo, string nxi, string preview, int tol, int maxH, int maxW, int bse, double sat, double con) {
        var src = new Bitmap(photo);
        int w = src.Width, h = src.Height;
        int[] px = Read(src);
        // cut away the white background: flood fill from the edges over near-white pixels
        bool[] bg = new bool[w * h];
        var q = new Queue<int>();
        for (int x = 0; x < w; x++) { q.Enqueue(x); q.Enqueue((h - 1) * w + x); }
        for (int y = 0; y < h; y++) { q.Enqueue(y * w); q.Enqueue(y * w + w - 1); }
        while (q.Count > 0) {
            int i = q.Dequeue();
            if (bg[i]) continue;
            int c = px[i]; int mn = Math.Min((c >> 16) & 255, Math.Min((c >> 8) & 255, c & 255));
            if (255 - mn > tol) continue;
            bg[i] = true; int x = i % w, y = i / w;
            if (x > 0) q.Enqueue(i - 1); if (x < w - 1) q.Enqueue(i + 1);
            if (y > 0) q.Enqueue(i - w); if (y < h - 1) q.Enqueue(i + w);
        }
        bool[] m = new bool[w * h];
        for (int i = 0; i < m.Length; i++) m[i] = !bg[i];
        m = Morph(Morph(m, w, h, true), w, h, false);   // close pinholes
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (m[y * w + x]) {
            x0 = Math.Min(x0, x); x1 = Math.Max(x1, x); y0 = Math.Min(y0, y); y1 = Math.Max(y1, y);
        }
        int cw = x1 - x0 + 1, ch = y1 - y0 + 1;
        // saturation and contrast, like PIL's ImageEnhance (contrast about the mean grey)
        double meanL = 0; int n = 0;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            int c = px[y * w + x]; meanL += 0.299 * ((c >> 16) & 255) + 0.587 * ((c >> 8) & 255) + 0.114 * (c & 255); n++;
        }
        meanL = Math.Round(meanL / n);
        int[] cp = new int[cw * ch];
        for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) {
            int i = (y + y0) * w + x + x0, c = px[i];
            double r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255, L = 0.299 * r + 0.587 * g + 0.114 * b;
            r = L + (r - L) * sat; g = L + (g - L) * sat; b = L + (b - L) * sat;
            r = meanL + (r - meanL) * con; g = meanL + (g - meanL) * con; b = meanL + (b - meanL) * con;
            int a = m[i] ? 255 : 0;
            cp[y * cw + x] = (a << 24) | (Clamp(r) << 16) | (Clamp(g) << 8) | Clamp(b);
        }
        var crop = Make(cp, cw, ch);
        double s = Math.Min((double)maxH / ch, (double)maxW / cw);
        int sw = Math.Max(1, (int)Math.Round(cw * s)), sh = Math.Max(1, (int)Math.Round(ch * s));
        // the picture: navy sky and floor, machine standing on row bse
        var pic = new Bitmap(W, H, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(pic)) {
            g.Clear(Color.FromArgb(SKY[0], SKY[1], SKY[2]));
            g.FillRectangle(new SolidBrush(Color.FromArgb(FLOOR[0], FLOOR[1], FLOOR[2])), 0, FLOOR_Y, W, H - FLOOR_Y);
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.CompositingQuality = CompositingQuality.HighQuality;
            using (var ia = new ImageAttributes()) {
                ia.SetWrapMode(WrapMode.TileFlipXY);
                g.DrawImage(crop, new Rectangle((W - sw) / 2, bse - sh, sw, sh), 0, 0, cw, ch, GraphicsUnit.Pixel, ia);
            }
        }
        int[] pp = Read(pic);
        // the 9-bit colours the picture uses most (at most 211, sky and floor exact), then dither to them
        var count = new Dictionary<int, int>();
        foreach (int c in pp) { int k = Key(Snap((c >> 16) & 255), Snap((c >> 8) & 255), Snap(c & 255)); int v; count[k] = count.TryGetValue(k, out v) ? v + 1 : 1; }
        var cols = count.OrderByDescending(kv => kv.Value).Select(kv => kv.Key).Take(209).ToList();
        foreach (int k in new[] { Key(SKY[0], SKY[1], SKY[2]), Key(FLOOR[0], FLOOR[1], FLOOR[2]) }) if (!cols.Contains(k)) cols.Add(k);
        double[,] e = new double[W * H, 3];
        for (int i = 0; i < pp.Length; i++) { e[i, 0] = (pp[i] >> 16) & 255; e[i, 1] = (pp[i] >> 8) & 255; e[i, 2] = pp[i] & 255; }
        int[] outc = new int[W * H];
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            int i = y * W + x; double r = e[i, 0], g = e[i, 1], b = e[i, 2];
            int best = cols[0]; double bd = double.MaxValue;
            foreach (int k in cols) {
                double dr = r - ((k >> 16) & 255), dg = g - ((k >> 8) & 255), db = b - (k & 255), dd = dr * dr + dg * dg + db * db;
                if (dd < bd) { bd = dd; best = k; }
            }
            outc[i] = best;
            double[] er = { r - ((best >> 16) & 255), g - ((best >> 8) & 255), b - (best & 255) };
            for (int ch2 = 0; ch2 < 3; ch2++) {
                if (x + 1 < W) e[i + 1, ch2] += er[ch2] * 7 / 16;
                if (y + 1 < H) {
                    if (x > 0) e[i + W - 1, ch2] += er[ch2] * 3 / 16;
                    e[i + W, ch2] += er[ch2] * 5 / 16;
                    if (x + 1 < W) e[i + W + 1, ch2] += er[ch2] * 1 / 16;
                }
            }
        }
        // core.nxi: 512-byte palette (entries 0-15 fixed, 227 transparent, picture in 16-226),
        // then the pixels column by column
        var used = outc.Distinct().Select(k => Rgb333(k)).Distinct().OrderBy(v => v).ToList();
        if (used.Count > 211) throw new Exception("too many colours: " + used.Count);
        var idx = new Dictionary<int, int>();
        byte[] f = new byte[512 + W * H];
        Array.Copy(FIXED, f, 32);
        for (int j = 0; j < used.Count; j++) {
            int v = used[j], r = v >> 6, g = (v >> 3) & 7, b = v & 7, e2 = 16 + j;
            idx[v] = e2; f[2 * e2] = (byte)((r << 5) | (g << 2) | (b >> 1)); f[2 * e2 + 1] = (byte)(b & 1);
        }
        f[454] = 0xe3; f[455] = 0x01;
        int o = 512;
        for (int x = 0; x < W; x++) for (int y = 0; y < H; y++) f[o++] = (byte)idx[Rgb333(outc[y * W + x])];
        System.IO.File.WriteAllBytes(nxi, f);
        if (preview != "") {
            // decode the file back, as the Next shows it, at 4x
            var pv = new Bitmap(W * 4, H * 4, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(pv)) for (int x = 0; x < W; x++) for (int y = 0; y < H; y++) {
                int a = f[512 + x * H + y], p0 = f[2 * a], p1 = f[2 * a + 1];
                int r = p0 >> 5, gg = (p0 >> 2) & 7, b = ((p0 & 3) << 1) | (p1 & 1);
                using (var br = new SolidBrush(Color.FromArgb(r * 255 / 7, gg * 255 / 7, b * 255 / 7))) g.FillRectangle(br, x * 4, y * 4, 4, 4);
            }
            pv.Save(preview, ImageFormat.Png);
        }
        return string.Format("{0}: {1} bytes, {2} colours, machine {3}x{4} at {5},{6}", nxi, f.Length, used.Count, sw, sh, (W - sw) / 2, bse - sh);
    }
    static int Clamp(double v) { return (int)Math.Max(0, Math.Min(255, Math.Round(v))); }
    static int Key(int r, int g, int b) { return (r << 16) | (g << 8) | b; }
    static int Rgb333(int k) {
        int r = (int)Math.Round(((k >> 16) & 255) * 7 / 255.0), g = (int)Math.Round(((k >> 8) & 255) * 7 / 255.0), b = (int)Math.Round((k & 255) * 7 / 255.0);
        return (r << 6) | (g << 3) | b;
    }
}
'@
$full = { param($p) if ($p -eq '') { '' } else { [System.IO.Path]::GetFullPath((Join-Path (Get-Location) $p)) } }
[PhotoNxi]::Run((& $full $Photo), (& $full $Nxi), (& $full $Preview), $Tol, $MaxHeight, $MaxWidth, $Base, $Sat, $Contrast)

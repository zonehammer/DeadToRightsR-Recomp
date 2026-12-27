#!/usr/bin/env python3
"""Makes the pictures behind the launcher and the F1 menu (launcher/art/*.png).

Nothing here comes from the game: paper, ink and blood are worked out from noise, after what the
game's own menus look like (grey paper with hexagons, a dark slanted strip, red brush strokes,
white brush lettering, torn dark boxes). The figure and the banner are the project's own pictures.

Only needed to change them: python tools/make_menu_art.py [folder with the project's artwork]
Needs numpy and Pillow, and a Japanese font (Yu Gothic, part of Windows).
"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'launcher', 'art')
ART = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'build', 'art')
FONT = r'C:\Windows\Fonts\YuGothB.ttc'
SLANT = 0.27          # the strip and everything along it: this much right for one down


def sample(a, y, x):
    """a at (y, x), between its points."""
    h, w = a.shape; y, x = np.clip(y, 0, h - 1.001), np.clip(x, 0, w - 1.001); i, j = y.astype(int), x.astype(int); v, u = y - i, x - j
    return (a[i, j] * (1 - u) + a[i, j + 1] * u) * (1 - v) + (a[i + 1, j] * (1 - u) + a[i + 1, j + 1] * u) * v


def blur(a, sigma):
    n = max(1, int(sigma * 3)); k = np.exp(-np.arange(-n, n + 1) ** 2 / (2 * sigma * sigma)); k /= k.sum()
    for axis in (0, 1):
        pad = [(n, n) if i == axis else (0, 0) for i in (0, 1)]; b = np.pad(a, pad, 'edge'); out = np.zeros_like(a, dtype=float)
        for i, q in enumerate(k):
            out += q * (b[i:i + a.shape[0]] if axis == 0 else b[:, i:i + a.shape[1]])
        a = out
    return a


def noise(w, h, cell, seed, octaves=4, stretch=1.0):
    """0..1; stretch > 1: long along x."""
    r = np.random.default_rng(seed); out = np.zeros((h, w)); total = 0
    for o in range(octaves):
        cx, cy = max(1.0, cell * stretch / 2 ** o), max(1.0, cell / 2 ** o)
        g = r.random((int(h / cy) + 4, int(w / cx) + 4))
        yy, xx = np.meshgrid(np.arange(h) / cy, np.arange(w) / cx, indexing='ij')
        out += sample(g, yy + 1, xx + 1) * 0.55 ** o; total += 0.55 ** o
    return out / total


def smooth(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1); return t * t * (3 - 2 * t)


def hexagons(w, h, r):
    """Lines of a honeycomb of nested hexagons."""
    yy, xx = np.meshgrid(np.arange(h, dtype=float), np.arange(w, dtype=float), indexing='ij')
    best = np.full((h, w), 1e9); dx, dy = r * 1.5, r * np.sqrt(3)
    for ox, oy in ((0, 0), (dx, dy / 2)):
        x = (xx - ox + dx) % (2 * dx) - dx; y = (yy - oy + dy / 2) % dy - dy / 2
        d = np.maximum(np.abs(y), np.abs(x) * np.sqrt(3) / 2 + np.abs(y) / 2) / (dy / 2)
        best = np.minimum(best, d)
    lines = np.zeros((h, w))
    for at, wide in ((0.97, 0.035), (0.72, 0.05), (0.46, 0.03)):
        lines = np.maximum(lines, 1 - smooth(np.abs(best - at), wide * 0.5, wide))
    return lines


def paper(w, h, seed=3):
    base = 46 + 26 * (noise(w, h, w / 5, seed) - 0.5) * 2 + 9 * (noise(w, h, w / 40, seed + 1) - 0.5) * 2
    weave = np.sin(np.arange(w) * np.pi * 2 / 3.2)[None, :] * np.sin(np.arange(h) * np.pi * 2 / 3.2)[:, None]
    base += weave * 2.2 + (np.random.default_rng(seed).random((h, w)) - 0.5) * 5
    patch = smooth(noise(w, h, w / 4.5, seed + 9, 3), 0.42, 0.66)
    return base - hexagons(w, h, w * 0.052) * 9 * patch


def strip_mask(w, h, x0, x1, seed=5):
    """The dark strip, leaning right as it goes down, its edges torn."""
    yy, xx = np.meshgrid(np.arange(h, dtype=float), np.arange(w, dtype=float), indexing='ij')
    u = xx - (yy - h * 0.0) * SLANT
    ragged = (noise(w, h, h / 40, seed, 3) - 0.5) * h * 0.016 + (noise(w, h, h / 300, seed + 1, 2) - 0.5) * h * 0.012
    return smooth(u + ragged, x0 - 1.5, x0 + 1.5) * (1 - smooth(u + ragged, x1 - 1.5, x1 + 1.5))


def strokes(w, h, seed, shapes):
    """Blood thrown with a dry brush. shapes: (x, y, length, thickness, degrees, wetness)."""
    out = np.zeros((h, w)); yy, xx = np.meshgrid(np.arange(h, dtype=float), np.arange(w, dtype=float), indexing='ij')
    for i, (cx, cy, long, thick, deg, wet) in enumerate(shapes):
        a = np.radians(deg); X, Y = xx - cx * w, yy - cy * h
        u, v = X * np.cos(a) + Y * np.sin(a), -X * np.sin(a) + Y * np.cos(a)
        L, T = long * w / 2, thick * h / 2
        sel = (np.abs(u) < L * 1.4) & (np.abs(v) < T * 2.2)
        if not sel.any(): continue
        n = noise(int(L * 2.8) + 8, int(T * 4.4) + 8, max(3.0, T / 5), seed + i * 7, 4, 14)
        f = noise(int(L * 2.8) + 8, int(T * 4.4) + 8, max(3.0, T / 2.2), seed + i * 7 + 3, 4, 2.2)
        ui, vi = (u[sel] + L * 1.4).astype(int), (v[sel] + T * 2.2).astype(int)
        e = 1 - np.abs(v[sel]) / T * (0.85 + 0.35 * np.abs(u[sel] / L)) - np.maximum(0, np.abs(u[sel]) / L - 0.55) * 1.6
        val = e * 0.9 + (n[vi, ui] - 0.5) * 2.3 + (f[vi, ui] - 0.5) * 1.6 + wet
        out[sel] = np.maximum(out[sel], smooth(val, 0.42, 0.50))
    return out


def spatter(w, h, seed, spots):
    """Drops round (x, y, spread, how many, largest)."""
    s = 2; im = Image.new('L', (w * s, h * s)); d = ImageDraw.Draw(im); r = np.random.default_rng(seed)
    for x, y, spread, n, big in spots:
        for _ in range(n):
            a, q = r.random() * 6.283, abs(r.normal()) * spread * w; size = big * h * r.random() ** 4 + 0.7
            px, py = (x * w + np.cos(a) * q) * s, (y * h + np.sin(a) * q * 0.8) * s
            k = 1 + r.random() * 0.8; d.ellipse([px - size * s * k, py - size * s, px + size * s * k, py + size * s], fill=255)
    m = np.asarray(im.resize((w, h), Image.LANCZOS), float) / 255
    return smooth(blur(m, 0.8) + (noise(w, h, 6, seed + 1, 2) - 0.5) * 0.35, 0.35, 0.6)


def figure(w, h, x, y, tall):
    """The samurai of the project's cover picture as a black shape, x..: its middle, y: its foot."""
    im = Image.open(os.path.join(ART, 'concept_1_samurai_cover_art.png')).convert('RGB')
    im = im.crop((14, 20, 312, 432)); W, H = im.size
    big = im.resize((W * 6, H * 6), Image.BICUBIC).filter(ImageFilter.GaussianBlur(4)); a = np.asarray(big, float).max(axis=2)
    m = Image.fromarray(((a < 74) * 255).astype('uint8')).filter(ImageFilter.MinFilter(9)).filter(ImageFilter.MaxFilter(9))
    ImageDraw.floodfill(m, (int(m.size[0] * 0.52), int(m.size[1] * 0.45)), 128); m = Image.fromarray(((np.asarray(m) == 128) * 255).astype('uint8'))
    room = Image.new('L', (m.size[0] + 2, m.size[1] + 2)); room.paste(m, (1, 1)); ImageDraw.floodfill(room, (0, 0), 128)   # what is left inside belongs to it
    m = (np.asarray(room)[1:-1, 1:-1] != 128).astype(float)
    m = np.asarray(Image.fromarray((blur(m, 3) * 255).astype('uint8')).resize((int(W * tall * h / H), int(tall * h)), Image.LANCZOS), float) / 255
    side = np.minimum(np.arange(m.shape[1]), np.arange(m.shape[1])[::-1]) / m.shape[1]   # the ground it stands on runs out raggedly
    m = m * smooth(side[None, :] + (noise(m.shape[1], m.shape[0], m.shape[1] / 12, 9, 4, 3) - 0.5) * 0.16, 0.045, 0.06)
    out = np.zeros((h, w)); fh, fw = m.shape; x0, y0 = int(x * w - fw / 2), int(y * h - fh)
    ya, yb, xa, xb = max(0, y0), min(h, y0 + fh), max(0, x0), min(w, x0 + fw)
    out[ya:yb, xa:xb] = m[ya - y0:yb - y0, xa - x0:xb - x0]
    return smooth(out, 0.35, 0.65)


def mix(rgb, colour, mask):
    return rgb + (np.asarray(colour, float)[None, None, :] - rgb) * mask[..., None]


def torn(w, h, edge, seed):
    """1 inside a box with torn edges."""
    yy, xx = np.meshgrid(np.arange(h, dtype=float), np.arange(w, dtype=float), indexing='ij')
    d = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy))
    n = noise(w, h, edge * 2.2, seed, 5)
    return smooth(d / edge + (n - 0.5) * 1.5, 0.42, 0.62)


def page(w, h, seed, banner):
    g = paper(w, h, seed); rgb = np.repeat(g[..., None], 3, 2)
    x0, x1 = -0.03 * w, 0.125 * w
    s = strip_mask(w, h, x0, x1); rgb *= (1 - 0.48 * s)[..., None]
    red = strokes(w, h, seed + 20, [(0.90, 0.62, 0.50, 0.95, -38, 0.18), (0.62, 0.30, 0.62, 0.20, -34, -0.04), (0.30, 0.66, 0.60, 0.17, -33, -0.05),
                                    (0.10, 0.93, 0.46, 0.26, -30, 0.04), (0.03, 0.10, 0.20, 0.16, -34, -0.10), (0.45, 0.97, 0.40, 0.14, -30, -0.02), (0.99, 0.12, 0.30, 0.30, -40, 0.10)])
    red = np.maximum(red, spatter(w, h, seed + 40, [(0.05, 0.07, 0.03, 50, 0.022), (0.60, 0.36, 0.06, 70, 0.012), (0.27, 0.86, 0.05, 60, 0.012), (0.78, 0.20, 0.07, 80, 0.013), (0.02, 0.8, 0.04, 40, 0.018)]))
    shade = noise(w, h, w / 7, seed + 50, 3)[..., None]
    rgb = rgb * (1 - red[..., None]) + np.concatenate([84 + 44 * shade, 1 + 3 * shade, 3 + 3 * shade], 2) * red[..., None]
    fig = figure(w, h, 0.845, 1.06, 0.98 if not banner else 0.72); rgb = mix(rgb, (3, 2, 2), fig)
    if banner:
        im = Image.open(os.path.join(ART, 'concept_2_main_banner.png')).convert('RGB').crop((6, 6, 1530, 604))
        bw = int(w * 0.52); bh = int(bw * im.size[1] / im.size[0]); b = np.asarray(im.resize((bw, bh), Image.LANCZOS), float)
        bx, by = w - bw, 0; yy, xx = np.meshgrid(np.arange(bh, dtype=float), np.arange(bw, dtype=float), indexing='ij')
        n = noise(bw, bh, bh / 9, seed + 60, 5, 2.5); lean = xx - yy * SLANT * 0.9
        m = smooth(lean / (bw * 0.14) + (n - 0.5) * 2.0, 0.25, 0.45) * (1 - smooth(yy / bh + (n - 0.5) * 0.22, 0.80, 0.86))
        rgb[by:by + bh, bx:] = rgb[by:by + bh, bx:] * (1 - m[..., None]) + b * m[..., None]
    return np.clip(rgb, 0, 255)


def save(name, a, alpha=None, grey=False):
    a = np.clip(a, 0, 255).astype('uint8')
    if grey: im = Image.fromarray(np.dstack([np.full_like(a, 255)] * 3 + [a]), 'RGBA')
    elif alpha is not None: im = Image.fromarray(np.dstack([a, (np.clip(alpha, 0, 1) * 255).astype('uint8')]), 'RGBA')
    else: im = Image.fromarray(a, 'RGB')
    im.save(os.path.join(OUT, name), optimize=True); print(name, im.size, os.path.getsize(os.path.join(OUT, name)) // 1024, 'KB')


def lettering(text, seed, w=300, h=560):
    """White brush letters, one under the other, leaning with the strip."""
    s = 2; n = len(text); size = int(min(h / n * 0.90, w * 0.72) * s); W, H = w * s, h * s
    im = Image.new('L', (W, H)); f = ImageFont.truetype(FONT, size); r = np.random.default_rng(seed); step = (H - size * 1.02) / max(1, n - 1) if n > 1 else 0
    for i, ch in enumerate(text):
        glyph = Image.new('L', (size * 2, size * 2)); ImageDraw.Draw(glyph).text((size, size), ch, font=f, fill=255, anchor='mm')
        glyph = glyph.rotate(r.uniform(-7, 5), Image.BICUBIC).transform(glyph.size, Image.AFFINE, (1, r.uniform(-0.10, 0.10), 0, r.uniform(0.02, 0.10), 1, 0), Image.BICUBIC)
        box = glyph.getbbox(); glyph = glyph.crop(box); y = size * 0.51 + i * step; x = W * 0.5 + (y / H - 0.5) * H * SLANT * 0.62
        tmp = Image.new('L', (W, H)); tmp.paste(glyph, (int(x - glyph.size[0] / 2), int(y - glyph.size[1] / 2))); im = Image.fromarray(np.maximum(np.asarray(im), np.asarray(tmp)))
    m = np.asarray(im, float) / 255
    # A loaded brush: strokes swell and shrink, edges wander, the ends run dry.
    swell = blur(m, size * 0.016) + (noise(W, H, size * 0.20, seed + 2, 2) - 0.44) * 0.80 * blur(m, size * 0.030)
    wx, wy = (noise(W, H, size * 0.22, seed + 3, 2) - 0.5) * size * 0.15, (noise(W, H, size * 0.22, seed + 4, 2) - 0.5) * size * 0.15
    yy, xx = np.meshgrid(np.arange(H, dtype=float), np.arange(W, dtype=float), indexing='ij')
    swell = sample(swell, yy + wy, xx + wx)
    dry = noise(W, H, size * 0.05, seed + 5, 3, 5); edge = blur(swell, size * 0.02)
    val = swell - np.maximum(0, dry - 0.66) * 1.3 * (1 - smooth(edge, 0.45, 0.8))
    m = smooth(val, 0.30, 0.38)
    return np.asarray(Image.fromarray((m * 255).astype('uint8')).resize((w, h), Image.LANCZOS), float)


SECTIONS = [('general', '設定'), ('display', '画面'), ('graphics', '映像'), ('performance', '速度'), ('controls', '操作'), ('cheats', '秘技'), ('achievements', '実績'), ('help', '案内'), ('customise', '衣装')]

def big():
    save('page.png', page(1920, 1080, 3, True))


def menu():
    w, h = 1360, 800; save('menu.png', page(w, h, 11, False), torn(w, h, 26, 77) * 0.97)


def small():
    w, h = 960, 560; g = paper(w, h, 31) * 0.36; stain = noise(w, h, w / 5, 90, 4)
    save('box.png', np.dstack([g + 13 * stain, g + 5 * stain, g + 4 * stain]), torn(w, h, 20, 91) * 0.88)
    # Two strokes, white to be coloured: a slider's bar (thin at its right end) and the one behind a word.
    w, h = 768, 64; yy, xx = np.meshgrid(np.linspace(-1, 1, h), np.linspace(0, 1, w), indexing='ij')
    half = 0.80 - 0.30 * smooth(xx, 0.55, 0.99) - 0.5 * (1 - smooth(xx, 0, 0.018)); tail = noise(w, h, 9, 101, 4, 16)
    save('bar.png', smooth((half - np.abs(yy + 0.10 * np.sin(xx * 5))) * 3.2 + (tail - 0.5) * (0.7 + 3.4 * smooth(xx, 0.80, 1)) - 1.6 * smooth(xx, 0.955, 1.0), 0.0, 0.30) * 255, grey=True)
    w, h = 768, 128; yy, xx = np.meshgrid(np.linspace(-1, 1, h), np.linspace(0, 1, w), indexing='ij'); tail = noise(w, h, 12, 111, 4, 14); rough = noise(w, h, 20, 113, 4, 3)
    ends = np.minimum(xx / 0.10, (1 - xx) / 0.22)
    save('stroke.png', smooth((0.86 - np.abs(yy)) * 2.6 + (tail - 0.5) * 2.6 + (rough - 0.5) * 1.1 + np.minimum(ends - 1, 0) * 1.5, 0.15, 0.45) * 255, grey=True)


def ink(i):
    name, text = SECTIONS[i]; save(f'ink_{name}.png', lettering(text, 200 + i * 10), grey=True)


def job(j):
    j[0](*j[1:])


if __name__ == '__main__':
    from multiprocessing import Pool
    os.makedirs(OUT, exist_ok=True)
    with Pool() as pool:
        pool.map(job, [(big,), (menu,), (small,)] + [(ink, i) for i in range(len(SECTIONS))], chunksize=1)

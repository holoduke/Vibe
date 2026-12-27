"""The bus station's five pictures (texture slots kTexBusStation + 0..4, world_textures.cpp):
  python tools/airfield/make_station_tex.py <folder with the scans> <vibe_roadbake>        (Python 3 with numpy and Pillow)
Scans: CC0 material scans from ambientCG, 2K JPG, each unpacked to <folder>/src_<name>: Granite005A, Terrazzo005, Wood058, Metal046A.
Output, levels/city/places/airfield_gate/tex (2048 x 2048):
  granite   flamed granite slabs, 0.8 x 0.4 m in half bond, 2.4 m a repeat; granite_h.png their height (kerb stones and copings take
            their pieces out of single slabs: bus_station_kit.py stone())
  terrazzo  ground terrazzo in 1.2 m bays between zinc strips, 2.4 m a repeat
  oak       straight-grained oak, the grain upright, 1.2 m a repeat; oak_h.png
  zinc      weathered zinc sheet, run-off down it, 2 m a repeat; zinc_h.png
  sheet     everything printed: four posters, the coast's map, the machines' fronts, screens, the coffee point's menu, a solar panel
            (bus_station_kit.py CELL). The map is the world as it is: heights and roads from vibe_roadbake."""
import math, os, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SRC, BAKE = sys.argv[1], sys.argv[2]
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
OUT = os.path.join(ROOT, 'levels', 'city', 'places', 'airfield_gate', 'tex'); os.makedirs(OUT, exist_ok=True)
N = 2048
rng = np.random.default_rng(7)


def scan(name, what='Color', size=N):
    im = Image.open(os.path.join(SRC, 'src_' + name, '%s_2K-JPG_%s.jpg' % (name, what))).convert('L' if what != 'Color' else 'RGB')
    return np.asarray(im.resize((size, size), Image.LANCZOS), np.float32) / 255.0


def cloud(n, cells, seed, octaves=4):
    """Seamless soft noise, 0..1."""
    r = np.random.default_rng(seed); a = np.zeros((n, n), np.float32); w = 0.0
    for o in range(octaves):
        c = cells * 2 ** o; g = r.random((c, c)).astype(np.float32); t = (np.arange(n) + 0.5) / n * c - 0.5; i = np.floor(t).astype(int); f = t - i; f = f * f * (3 - 2 * f)
        gx = g[:, i % c] * (1 - f) + g[:, (i + 1) % c] * f; a += 0.5 ** o * (gx[i % c] * (1 - f)[:, None] + gx[(i + 1) % c] * f[:, None]); w += 0.5 ** o
    return a / w


def even(a, share):
    """Its large blotches taken down: they are what shows a tile repeating."""
    im = Image.fromarray(np.uint8(np.clip(np.tile(a, (3, 3, 1))[::8, ::8], 0, 1) * 255)).filter(ImageFilter.GaussianBlur(24)); n = a.shape[0]
    low = np.asarray(im.resize((3 * n, 3 * n), Image.BICUBIC), np.float32)[n:2 * n, n:2 * n] / 255.0
    return a * (1 - share + share * a.mean((0, 1)) / np.maximum(low, 0.02))


def save(a, name): Image.fromarray(np.uint8(np.clip(a, 0, 1) * 255 + 0.5)).save(os.path.join(OUT, name + '.jpg'), quality=94, subsampling=0); print('TEX', name, a.mean((0, 1)).round(3))
def save_h(a, name): Image.fromarray(np.uint8(np.clip(a, 0, 1) * 255 + 0.5)).save(os.path.join(OUT, name + '_h.png'), optimize=True)


# ---------------------------------------------------------------- the granite: every slab cut from another part of the scan
def granite():
    m = 960; g = even(scan('Granite005A', size=m), 0.7); grey = g.mean(2, keepdims=True)
    g = grey + (g - grey) * 0.35                                       # (a grey granite: the scan's blue crystals nearly out)
    g = (g - g.mean()) * 1.10 + g.mean(); lum = g.mean(2)
    img = np.zeros((N, N, 3), np.float32); hgt = np.zeros((N, N), np.float32)
    rows, cols = 6, 3; px = N / 2.4
    X, Y = np.meshgrid((np.arange(N) + 0.5) / px, (np.arange(N) + 0.5) / px)
    row = np.minimum((Y / 0.4).astype(int), rows - 1); sx = (X - 0.4 * (row % 2)) % 2.4; col = np.minimum((sx / 0.8).astype(int), cols - 1)
    u, v = sx - col * 0.8, Y - row * 0.4
    k = row * cols + col; r = np.random.default_rng(11); n = rows * cols
    ox, oy = r.integers(0, m, n)[k], r.integers(0, m, n)[k]; fx, fy = r.choice([-1, 1], n)[k], r.choice([-1, 1], n)[k]
    iu, iv = (ox + fx * (u * px).astype(int)) % m, (oy + fy * (v * px).astype(int)) % m
    tone = (1.0 + r.normal(0, 0.045, n))[k][..., None]; warm = r.normal(0.012, 0.006, n)[k]
    img[:] = g[iv, iu] * tone; img[..., 0] *= 1 + warm; img[..., 2] *= 1 - warm
    e = np.minimum(np.minimum(u, 0.8 - u), np.minimum(v, 0.4 - v)) * 1000.0                      # (mm to the joint's middle)
    wob = (cloud(N, 48, 3, 2) - 0.5) * 1.6; e = e + wob
    joint = np.clip((3.6 - e) / 1.2, 0, 1); arris = np.clip((8.5 - e) / 5.0, 0, 1) * (1 - joint)
    img *= (1 + 0.07 * arris)[..., None]
    img *= (0.93 + 0.14 * cloud(N, 5, 5))[..., None] * (1 - 0.10 * np.clip((40 - e) / 40, 0, 1) * cloud(N, 24, 6))[..., None]
    grit = (0.20 + 0.10 * rng.random((N, N)).astype(np.float32))[..., None] * np.array([1.0, 0.95, 0.87], np.float32)
    img = img * (1 - joint[..., None]) + grit * joint[..., None]
    d = ImageDraw.Draw(sp := Image.new('L', (N, N), 0))                # (old chewing gum, a few)
    for _ in range(16):
        x, y, q = r.integers(20, N - 20), r.integers(20, N - 20), r.integers(4, 9); d.ellipse([x - q, y - q * r.uniform(0.7, 1), x + q, y + q], fill=int(r.integers(40, 80)))
    s = np.asarray(sp.filter(ImageFilter.GaussianBlur(1.2)), np.float32)[..., None] / 255.0; img = img * (1 - s) + 0.36 * s
    save(img, 'granite')
    hgt = 0.86 - 0.10 * arris + 0.32 * (lum[iv, iu] - lum.mean()) + 0.05 * (cloud(N, 60, 8, 3) - 0.5)
    save_h(hgt * (1 - joint) + 0.30 * joint, 'granite')


def terrazzo():
    a = even(scan('Terrazzo005', size=1024), 0.6); a = np.tile(a, (2, 2, 1))
    b = np.roll(a[::-1, ::-1], (311, 157), (0, 1)); X, Y = np.meshgrid(np.arange(N), np.arange(N)); odd = ((X // 1024 + Y // 1024) % 2).astype(bool)
    a = np.where(odd[..., None], b, a) * np.array([0.97, 0.955, 0.925], np.float32)
    a *= (0.95 + 0.10 * cloud(N, 4, 21))[..., None]
    e = np.minimum(np.minimum(X % 1024, 1024 - X % 1024), np.minimum(Y % 1024, 1024 - Y % 1024)); s = np.clip(2.6 - e, 0, 1)[..., None]
    save(a * (1 - s) + np.array([0.56, 0.55, 0.52], np.float32) * s, 'terrazzo')


def oak():
    a = even(scan('Wood058'), 0.55); grey = a.mean(2, keepdims=True)
    a = grey + (a - grey) * np.array([0.92, 0.95, 0.92], np.float32); a = (a - a.mean((0, 1))) * 1.05 + a.mean((0, 1)) * np.array([1.12, 1.16, 1.14], np.float32)
    x = np.arange(N) / N                                                # (broad bands of early and late wood along the grain)
    band = sum(q * np.sin(2 * math.pi * (f * x + p)) for f, q, p in ((3, 0.030, 0.1), (7, 0.028, 0.6), (17, 0.022, 0.3), (41, 0.016, 0.8)))
    a = a * (1 + band[None, :, None] * (0.6 + 0.8 * cloud(N, 3, 31))[..., None])
    save(a, 'oak'); h = scan('Wood058', 'Displacement'); save_h(0.5 + (h - h.mean()) * 1.4, 'oak')


def zinc():
    a = even(scan('Metal046A'), 0.5); a = (a - a.mean((0, 1))) * 0.9 + np.array([0.510, 0.520, 0.528], np.float32)
    run = np.asarray(Image.fromarray(np.uint8(cloud(N, 64, 41, 3) * 255)).resize((N, 64), Image.BILINEAR).resize((N, N), Image.BICUBIC), np.float32) / 255.0      # (run-off: soft streaks down the sheet)
    run = 0.5 * run + 0.5 * np.roll(run[::-1], 700, 1)
    a = a * (0.95 + 0.10 * run)[..., None] * (0.96 + 0.08 * cloud(N, 4, 42))[..., None]
    pat = np.clip((cloud(N, 7, 43, 5) - 0.52) * 5, 0, 1)[..., None]; a = a * (1 - 0.06 * pat) + np.array([0.64, 0.65, 0.66], np.float32) * 0.06 * pat
    save(a, 'zinc'); save_h(0.5 + 0.30 * (cloud(N, 3, 44, 2) - 0.5) + 0.03 * (cloud(N, 200, 45, 2) - 0.5), 'zinc')


# ---------------------------------------------------------------- the printed sheet, drawn at twice its size
Q = 2
FONT = {}
for ln in open(os.path.join(ROOT, 'levels', 'city', 'signal', 'board.font'), encoding='ascii'):
    w = ln.split()
    if w and w[0] == 'glyph': p = [float(q) for q in w[3:]]; FONT[chr(int(w[1]))] = (float(w[2]), [(p[i], p[i + 1]) for i in range(0, len(p), 2)])
INK, NAVY, TEAL, ORANGE, DARK, SOFT = (240, 246, 250), (18, 58, 92), (16, 150, 142), (238, 104, 38), (12, 20, 30), (150, 172, 190)


class Cell:
    """One picture of the sheet: w x h pixels of it, drawn on with coordinates in those."""
    def __init__(s, w, h, top=(0, 0, 0), low=None):
        s.w, s.h = w, h; low = low or top; t = np.linspace(0, 1, h * Q)[:, None, None]
        a = np.array(top, np.float32) * (1 - t) + np.array(low, np.float32) * t; a = np.repeat(a, w * Q, 1); s.im = Image.fromarray(np.uint8(a)); s.d = ImageDraw.Draw(s.im)
    def grad(s, y0, y1, a, b):
        for y in range(int(y0 * Q), int(y1 * Q)): t = (y / Q - y0) / (y1 - y0); s.d.line([(0, y), (s.w * Q, y)], fill=tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3)))
    def rect(s, x0, y0, x1, y1, c, r=0): s.d.rounded_rectangle([x0 * Q, y0 * Q, x1 * Q, y1 * Q], r * Q, fill=c)
    def poly(s, P, c): s.d.polygon([(x * Q, y * Q) for x, y in P], fill=c)
    def disc(s, x, y, r, c): s.d.ellipse([(x - r) * Q, (y - r) * Q, (x + r) * Q, (y + r) * Q], fill=c)
    def line(s, P, c, w): s.d.line([(x * Q, y * Q) for x, y in P], fill=c, width=max(1, int(w * Q)), joint='curve')
    def wide(s, t, cap): return cap * sum(FONT[c][0] for c in t)
    def text(s, t, x, y, cap, c, al=0.0):
        """y: the letters' foot."""
        x -= al * s.wide(t, cap)
        for ch in t:
            a, T = FONT[ch]
            for i in range(0, len(T), 3): s.d.polygon([((x + cap * u) * Q, (y - cap * v) * Q) for u, v in T[i:i + 3]], fill=c, outline=c)
            x += cap * a
    def glow(s, x, y, r, c, k):
        g = Image.new('L', s.im.size, 0); ImageDraw.Draw(g).ellipse([(x - r) * Q, (y - r) * Q, (x + r) * Q, (y + r) * Q], fill=int(255 * k)); g = g.filter(ImageFilter.GaussianBlur(r * Q * 0.5))
        s.im.paste(Image.new('RGB', s.im.size, c), (0, 0), g); s.d = ImageDraw.Draw(s.im)
    def badge(s, k, x, y, h): s.rect(x, y, x + 1.8 * h, y + h, TEAL if k == 1 else ORANGE, 0.28 * h); s.text('C%d' % k, x + 0.9 * h, y + 0.74 * h, 0.5 * h, INK, 0.5)
    def bus(s, x, y, h, c, ground):
        s.rect(x, y, x + 1.9 * h, y + 0.86 * h, c, 0.16 * h)
        for i in range(4): s.rect(x + (0.14 + 0.43 * i) * h, y + 0.16 * h, x + (0.47 + 0.43 * i) * h, y + 0.48 * h, ground)
        for q in (0.45, 1.45): s.disc(x + q * h, y + 0.85 * h, 0.21 * h, ground); s.disc(x + q * h, y + 0.85 * h, 0.13 * h, c)
    def out(s): return s.im.resize((s.w, s.h), Image.LANCZOS)


def foot(c, title, line, k, body=(14, 30, 46)):
    c.rect(0, 636, 512, 768, body); c.text(title, 32, 696, 37 if c.wide(title, 37) < 440 else 30, INK); c.text(line, 32, 734, 15.5, SOFT)
    x = 480 - 34 * len(k) * 1.8 - 6 * (len(k) - 1)
    for q in k: c.badge(q, x + (q != k[0]) * 0, 706, 28) if len(k) == 1 else c.badge(q, 480 - 56 * (len(k) - k.index(q)) + 2, 710, 26)


def hills(c, y, amp, n, colour, seed, base=768):
    r = np.random.default_rng(seed); P = [(0, base)]; ph = r.random(5) * 6.28
    for i in range(n + 1):
        x = 512 * i / n; P.append((x, y - amp * (0.55 * math.sin(x * 0.011 + ph[0]) + 0.30 * math.sin(x * 0.027 + ph[1]) + 0.15 * math.sin(x * 0.071 + ph[2]))))
    c.poly(P + [(512, base)], colour)


def poster_launch():
    c = Cell(512, 768); c.grad(0, 640, (10, 18, 54), (246, 142, 84)); r = np.random.default_rng(3)
    for _ in range(130): x, y = r.random() * 512, r.random() ** 1.6 * 330; c.disc(x, y, r.uniform(0.5, 1.5), (220, 226, 250))
    c.glow(372, 150, 84, (252, 214, 160), 0.5); c.disc(372, 150, 62, (250, 226, 186)); c.disc(352, 138, 11, (236, 206, 160)); c.disc(392, 168, 16, (238, 210, 166)); c.disc(384, 122, 7, (236, 206, 160))
    c.glow(212, 520, 130, (255, 214, 140), 0.75)
    for i in range(26):                                              # (the plume: soft balls, lighter to the middle)
        t = i / 25.0; w = 15 + 78 * t ** 1.5; y = 372 + 232 * t
        for k in (-1, 1): c.disc(212 + k * w * 0.62, y + 6, w * 0.62, (246, 176 + int(40 * (1 - t)), 122 + int(40 * (1 - t))))
    for i in range(24): t = i / 23.0; c.disc(212, 372 + 226 * t, 11 + 56 * t ** 1.5, (255, 240, 212))
    c.poly([(198, 352), (226, 352), (212, 432)], (255, 196, 80))
    c.poly([(188, 214), (212, 118), (236, 214)], (246, 246, 244)); c.rect(188, 212, 236, 342, (246, 246, 244)); c.poly([(212, 118), (236, 214), (236, 342), (216, 342)], (206, 212, 222))
    c.poly([(201, 162), (212, 118), (223, 162)], ORANGE); c.disc(212, 226, 13, (36, 70, 110)); c.disc(209, 223, 6, (120, 176, 214)); c.rect(188, 268, 236, 278, ORANGE)
    c.poly([(188, 290), (162, 350), (162, 372), (188, 342)], ORANGE); c.poly([(236, 290), (262, 350), (262, 372), (236, 342)], (206, 80, 28)); c.poly([(196, 342), (228, 342), (232, 356), (192, 356)], (70, 78, 92))
    hills(c, 596, 14, 60, (96, 54, 82), 4); hills(c, 618, 9, 60, (48, 34, 66), 5)
    for x in (78, 96): c.rect(x, 430, x + 4, 640, (40, 28, 58))
    for k in range(10): c.line([(80, 436 + 20 * k), (98, 456 + 20 * k)], (40, 28, 58), 2.4); c.line([(98, 436 + 20 * k), (80, 456 + 20 * k)], (40, 28, 58), 2.4)
    foot(c, 'Launch Site', 'See the next one go up', (2,)); return c.out()


def poster_town():
    c = Cell(512, 768); c.grad(0, 420, (52, 164, 196), (252, 226, 176)); c.glow(120, 210, 90, (255, 244, 206), 0.7); c.disc(120, 210, 46, (255, 248, 222))
    hills(c, 300, 40, 60, (126, 176, 178), 9); hills(c, 350, 34, 60, (84, 146, 146), 10); hills(c, 410, 40, 60, (54, 116, 108), 11); r = np.random.default_rng(5)
    for row, (y, n, s) in enumerate(((396, 7, 0.8), (438, 6, 1.0), (490, 5, 1.25))):      # (the houses up the slope)
        for i in range(n):
            x = 150 + 360 * (i + 0.5 * (row % 2)) / n + r.uniform(-8, 8); w, h = 44 * s, r.uniform(34, 60) * s; k = [(250, 244, 232), (246, 224, 196), (240, 198, 160), (252, 250, 246)][r.integers(0, 4)]
            c.rect(x, y - h, x + w, y + 30, k); c.rect(x + w * 0.72, y - h, x + w, y + 30, tuple(int(q * 0.86) for q in k)); c.poly([(x - 3, y - h), (x + w / 2, y - h - 15 * s), (x + w + 3, y - h)], (206, 92, 58))
            for a in range(2):
                for b in range(int(h // (17 * s))): c.rect(x + (7 + 17 * a) * s, y - h + (7 + 16 * b) * s, x + (14 + 17 * a) * s, y - h + (16 + 16 * b) * s, (64, 110, 130))
    c.poly([(0, 470), (120, 480), (260, 520), (512, 536), (512, 640), (0, 640)], (240, 216, 166)); c.poly([(0, 500), (110, 512), (230, 552), (380, 580), (512, 588), (512, 768), (0, 768)], (30, 142, 164))
    for k, y in enumerate((524, 552, 580, 606)): c.line([(x, y + 4 * math.sin(x * 0.045 + k * 2) + 0.05 * x) for x in range(0, 380 - 20 * k, 8)], (150, 220, 222), 2.6)
    for x, y, h in ((56, 494, 150), (96, 500, 112)):
        c.line([(x + 14 * (t / 10.0) ** 2, y - h * t / 10.0) for t in range(11)], (92, 66, 50), 7)
        for a in range(9):
            t = a / 8.0 * math.pi * 1.3 - 0.45; P = [(x + 14 + 46 * s * math.cos(t), y - h - 46 * s * math.sin(t) + 34 * s * s) for s in (0.0, 0.35, 0.7, 1.0)]; c.line(P, (28, 104, 84), 6)
    foot(c, 'Kestrel Court', 'Shops, homes and the beach', (1, 2)); return c.out()


def poster_quarry():
    c = Cell(512, 768); c.grad(0, 470, (244, 190, 112), (252, 232, 194)); c.disc(368, 176, 58, (252, 244, 220)); r = np.random.default_rng(8)
    def peak(x, y, w, h, a, b, snow):
        L = [(x - w, y)] + [(x - w * (1 - t / 6.0) + r.uniform(-7, 7), y - h * t / 6.0 + r.uniform(-6, 6)) for t in range(1, 6)] + [(x, y - h)]; R = [(x + w * t / 6.0 + r.uniform(-7, 7), y - h * (1 - t / 6.0) + r.uniform(-6, 6)) for t in range(1, 6)] + [(x + w, y)]
        c.poly(L + R, a); c.poly([(x, y - h)] + R + [(x + w * 0.15, y), (x - w * 0.06, y - h * 0.5), (x + w * 0.05, y - h * 0.75)], b)
        if snow: c.poly([(x, y - h), (x + w * 0.20, y - h * 0.79), (x + w * 0.09, y - h * 0.82), (x + 2, y - h * 0.70), (x - w * 0.08, y - h * 0.80), (x - w * 0.19, y - h * 0.80)], (252, 250, 244))
    peak(120, 470, 190, 270, (150, 142, 164), (120, 110, 140), True); peak(400, 480, 220, 240, (134, 124, 148), (104, 94, 124), True); c.rect(0, 452, 512, 520, (150, 118, 110)); peak(255, 500, 230, 330, (108, 94, 116), (78, 66, 92), True)
    for k in range(5): y = 466 + 34 * k; c.poly([(0, y - 4), (150 + 22 * k, y), (512, y + 14 + 3 * k), (512, 768), (0, 768)], [(214, 156, 98), (198, 136, 82), (178, 116, 70), (156, 98, 62), (130, 80, 54)][k])
    x, y = 214, 566                                                    # (a dumper on the haul road)
    c.poly([(x - 8, y - 66), (x + 104, y - 74), (x + 84, y - 22), (x + 8, y - 22)], (246, 186, 40)); c.poly([(x + 60, y - 72), (x + 104, y - 74), (x + 84, y - 22), (x + 60, y - 22)], (216, 152, 26)); c.rect(x + 88, y - 58, x + 132, y - 14, (246, 186, 40), 4); c.rect(x + 104, y - 52, x + 128, y - 34, (70, 100, 124), 2)
    c.rect(x + 4, y - 24, x + 134, y - 10, (70, 62, 60)); hx = (x + 28, x + 110)
    for q in hx: c.disc(q, y - 6, 20, (44, 40, 44)); c.disc(q, y - 6, 9, (214, 160, 60))
    for i in range(9): c.disc(x + 4 + i * 10, y - 72 + 4 * math.sin(i * 2.1), 9, (150, 118, 96))
    foot(c, 'Quarry', 'Working days, all round the clock', (1,)); return c.out()


def poster_air():
    c = Cell(512, 768); c.grad(0, 640, (16, 104, 170), (190, 226, 238)); r = np.random.default_rng(12)
    for x, y, s in ((90, 470, 1.0), (380, 520, 1.3), (250, 580, 1.0), (440, 380, 0.7)):
        for i in range(7): c.disc(x + 26 * s * (i - 3), y - 12 * s * math.cos((i - 3) * 0.5), (24 - 3 * abs(i - 3)) * s, (240, 248, 250))
    for k, (dx, dy, col) in enumerate(((0, 0, (244, 96, 52)), (-92, 66, (250, 250, 250)), (74, 96, (24, 168, 158)))):
        x, y = 306 + dx, 150 + dy; P = [(x - 7 - t * 9.2, y + 12 + 15.5 * t + 0.13 * t * t) for t in range(34)]
        for i, (a, b) in enumerate(zip(P, P[1:])): c.line([a, b], tuple(int(col[q] + (np.array([120, 190, 220])[q] - col[q]) * (i / 34.0) ** 1.5) for q in range(3)), 7 + i * 0.55)
        a = math.radians(-60); R = lambda u, v: (x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a)); s = 1.05 - 0.13 * (k > 0)
        for S, q in (([(62, 0), (30, -7), (-6, -40), (-22, -42), (-14, -9), (-38, -22), (-46, -21), (-38, 0), (-46, 21), (-38, 22), (-14, 9), (-22, 42), (-6, 40), (30, 7)], (34, 50, 76)), ([(62, 0), (30, 7), (-6, 40), (-22, 42), (-14, 9), (-38, 22), (-46, 21), (-38, 0)], (22, 34, 56)), ([(34, 0), (22, -4), (8, 0), (22, 4)], (250, 196, 80))): c.poly([R(u * s, v * s) for u, v in S], q)
    hills(c, 606, 12, 60, (70, 128, 104), 6); c.poly([(210, 640), (302, 640), (268, 604), (256, 604)], (82, 90, 98)); [c.rect(255 - 0.5 * k, 608 + 8 * k, 260 + 0.5 * k, 612 + 9 * k, (240, 240, 236)) for k in range(4)]
    foot(c, 'Open day', 'At the airfield, every summer', (1, 2)); return c.out()


def coast_map():
    """The coast as it is, from above: heights and roads asked of the road bake, the line's four stops."""
    W, H = 1024, 768; X0, Z0, SX = -3080.0, -2385.0, 5.92; gw, gh = 512, 384
    with tempfile.TemporaryDirectory() as t:
        ask = os.path.join(t, 'a.txt')
        with open(ask, 'w') as f:
            for j in range(gh): f.writelines('%.2f %.2f\n' % (X0 + SX * W * (i + 0.5) / gw, Z0 + SX * H * (j + 0.5) / gh) for i in range(gw))
        h = np.array([float(l.split()[3]) for l in subprocess.run([BAKE, '--at', ask], capture_output=True, text=True, cwd=ROOT).stdout.splitlines() if len(l.split()) >= 4], np.float32).reshape(gh, gw)
    pr = subprocess.run([BAKE, '--print'], capture_output=True, text=True, cwd=ROOT).stdout; roads, cur = [], None
    for ln in pr.splitlines():
        w = ln.split()
        if w and w[0] == 'road': cur = (w[1], float(w[3]), []); roads.append(cur)
        elif w and w[0] == 'junction': cur = None
        elif cur and len(w) == 4: cur[2].append((float(w[0]), float(w[2])))
    big = np.asarray(Image.fromarray(h).resize((W * Q, H * Q), Image.BICUBIC), np.float32); sea = 20.9
    gy, gx = np.gradient(big); shade = np.clip(1.0 + (gx * 0.7 + gy * 0.7) * -0.16, 0.74, 1.20)
    ramp = [(20.9, (232, 222, 190)), (24, (206, 218, 180)), (50, (184, 208, 164)), (90, (170, 196, 150)), (140, (186, 190, 152)), (230, (196, 184, 160)), (400, (222, 218, 210)), (560, (250, 250, 250))]
    land = np.stack([np.interp(big, [r[0] for r in ramp], [r[1][i] for r in ramp]) for i in range(3)], -1) * shade[..., None]
    deep = np.clip((sea - big) / 26.0, 0, 1)[..., None]; water = np.array([142, 198, 212], np.float32) * (1 - deep) + np.array([58, 128, 160], np.float32) * deep
    k = np.clip((big - sea) / 0.8 + 0.5, 0, 1)[..., None]; a = water * (1 - k) + land * k
    for lv in range(40, 600, 40): a *= (1 - 0.10 * np.clip(1.0 - np.abs(big - lv) / (np.hypot(gx, gy) * 0.9 + 1e-3), 0, 1) * (big > sea))[..., None]
    c = Cell(W, H); c.im = Image.fromarray(np.uint8(np.clip(a, 0, 255))); c.d = ImageDraw.Draw(c.im)
    P = lambda q: ((q[0] - X0) / SX, (q[1] - Z0) / SX)
    for edge in (1, 0):
        for name, w, pts in roads:
            if w > 3: c.line([P(q) for q in pts], (250, 250, 246) if not edge else (128, 132, 132), (2.0 + 0.16 * w) + 1.6 * edge)
    main = [P(q) for n, w, pts in roads if n == 'course' for q in pts]
    def off(o): return [(x + o * (b[1] - a_[1]) / l, y - o * (b[0] - a_[0]) / l) for (x, y), a_, b in zip(main, main[-3:] + main[:-3], main[3:] + main[:3]) for l in (max(1e-3, math.hypot(b[0] - a_[0], b[1] - a_[1])),)]
    for o, q in ((2.9, TEAL), (-2.9, ORANGE)): L = off(o); c.line(L + L[:1], (250, 250, 248), 7.0); c.line(L + L[:1], q, 4.6)
    for n, at, dx, dy, here in (('Airfield', (1496.0, -430.0), -18, 4, True), ('Launch Site', (1680.0, 760.0), -18, 5, False), ('Kestrel Court', (1036.0, 1582.0), 0, -22, False), ('Quarry', (-304.7, 1913.9), 0, -22, False)):
        x, y = P(min((q for r in roads if r[0] == 'course' for q in r[2]), key=lambda q: (q[0] - at[0]) ** 2 + (q[1] - at[1]) ** 2)); c.disc(x, y, 10.5, DARK); c.disc(x, y, 7.0, INK)
        w = c.wide(n, 15); al = 1.0 if dx < 0 else 0.5; bx = x + dx - al * w; c.rect(bx - 9, y + dy - 20, bx + w + 9, y + dy + 7, ORANGE if here else DARK, 6); c.text(n, bx, y + dy - 1, 15, INK)
        if here: c.text('You are here', bx + w * 0.5, y + dy + 24, 11, DARK, 0.5)
    c.rect(0, 0, W, 66, NAVY); c.bus(26, 18, 32, INK, NAVY); c.text('The coast', 104, 44, 24, INK); c.badge(1, W - 142, 20, 27); c.badge(2, W - 78, 20, 27)
    c.disc(W - 58, H - 62, 30, (246, 248, 246)); c.poly([(W - 58, H - 88), (W - 49, H - 58), (W - 58, H - 64), (W - 67, H - 58)], DARK); c.text('N', W - 58, H - 40, 12, DARK, 0.5)
    m = 1000.0 / SX; c.rect(30, H - 40, 30 + m, H - 35, DARK); c.rect(30, H - 40, 30 + m / 2, H - 35, INK); c.text('1 km', 30 + m + 10, H - 33, 11, DARK); return c.out()


def can(c, x, y, w, h, col, cap=True, band=INK):
    """A drink's can (or bottle: cap False) with its round shading."""
    n = 14
    for i in range(n):
        t = (i + 0.5) / n; k = 0.55 + 0.62 * math.sin(math.pi * min(1.0, t * 1.12)) ** 0.8 * (1.0 if t < 0.62 else 0.86); q = tuple(int(min(255, v * k)) for v in col); b = tuple(int(min(255, v * k)) for v in band)
        x0, x1 = x + w * i / n, x + w * (i + 1) / n + 0.3
        if cap: c.rect(x0, y - h, x1, y, q); c.rect(x0, y - h * 0.66, x1, y - h * 0.40, b); c.rect(x0, y - h - 2.2, x1, y - h + 1.5, tuple(int(210 * k) for _ in range(3))); c.rect(x0, y - 1.6, x1, y, tuple(int(190 * k) for _ in range(3)))
        else:
            s = abs(t - 0.5); neck = h * (0.70 if s > 0.24 else 0.98); c.rect(x0, y - neck + (12 * max(0.0, s - 0.24)), x1, y, q); c.rect(x0, y - h * 0.50, x1, y - h * 0.22, b)
    if not cap: c.rect(x + w * 0.27, y - h, x + w * 0.73, y - h * 0.90, tuple(int(v * 0.7) for v in band), 1)


def machine(kind):
    c = Cell(512, 768, (24, 32, 42), (12, 16, 22)); drinks = kind == 'drinks'; col = TEAL if drinks else ORANGE; r = np.random.default_rng(20 + drinks)
    c.rect(0, 0, 512, 84, col); c.text('Cold drinks' if drinks else 'Snacks', 28, 56, 30, INK); c.rect(24, 104, 372, 648, (8, 12, 18), 8); c.grad(0, 0, DARK, DARK) if False else None
    P = [(222, 60, 44), (40, 140, 88), (244, 186, 46), (46, 110, 190), (236, 120, 46), (124, 76, 160), (232, 236, 238), (70, 176, 190)]
    for row in range(6):
        y = 104 + 86 * (row + 1) + 8; c.rect(30, y - 76, 366, y + 2, (30 + 2 * row, 38 + 2 * row, 50 + 2 * row)); n = 7 if drinks else 5; k0 = r.integers(0, 8)
        for i in range(n):
            q, b = P[(k0 + i // 2) % 8], P[(k0 + i // 2 + 3) % 8]; w = 330 / n
            if drinks:
                for back in (0.9, 1.0): can(c, 34 + w * i + w * (0.12 + 0.03 * (1 - back) * 10), y - 2 - (1 - back) * 40, w * 0.72, (54 if row > 2 else 66) * back, tuple(int(v * (0.6 if back < 1 else 1)) for v in q), row > 2, tuple(int(v * (0.6 if back < 1 else 1)) for v in (INK if i % 3 else b)))
            else:                                                       # (bags on a spiral)
                x = 34 + w * i + 5
                for a in range(5): c.d.arc([(x + 4) * Q, (y - 14 - 2 * a) * Q, (x + w - 14) * Q, (y + 2 - 2 * a) * Q], 0, 180, fill=(150, 156, 162), width=2)
                c.rect(x, y - 66, x + w - 10, y - 5, q, 5); c.rect(x, y - 66, x + w - 10, y - 60, tuple(int(v * 0.7) for v in q)); c.rect(x, y - 11, x + w - 10, y - 5, tuple(int(v * 0.7) for v in q)); c.disc(x + (w - 10) / 2, y - 35, 15, b); c.disc(x + (w - 10) / 2 - 3, y - 38, 9, INK)
                c.poly([(x + 5, y - 58), (x + 11, y - 58), (x + 8, y - 14), (x + 4, y - 14)], tuple(int(min(255, v * 1.25)) for v in q))
        c.rect(30, y + 2, 366, y + 10, (196, 204, 210))
        for i in range(n): c.text('%d%d' % (row + 1, i + 1), 34 + 330 / n * (i + 0.5), y + 8.6, 5, DARK, 0.5)
    c.rect(24, 668, 372, 742, (6, 8, 10), 8); c.rect(34, 676, 362, 734, (22, 26, 30), 6); c.text('Push', 198, 712, 13, (120, 130, 140), 0.5)
    c.rect(392, 104, 492, 742, (34, 42, 52), 8); c.rect(404, 122, 480, 172, (8, 30, 36), 4); c.text('Ready', 442, 153, 13, (110, 240, 220), 0.5)
    for i in range(12): x, y = 406 + 26 * (i % 3), 190 + 28 * (i // 3); c.rect(x, y, x + 21, y + 22, (206, 212, 216), 3); c.text('123456789*0#'[i], x + 10.5, y + 16, 10, DARK, 0.5)
    c.rect(404, 322, 480, 398, (12, 16, 20), 8); [c.d.arc([(436 - q) * Q, (360 - q) * Q, (436 + q) * Q, (360 + q) * Q], -45, 45, fill=INK, width=6) for q in (8, 17, 26)]
    c.rect(414, 420, 470, 428, (6, 6, 8), 3); c.rect(404, 460, 480, 520, (50, 60, 70), 5); c.rect(420, 486, 464, 494, (6, 6, 8), 3); return c.out()


def screen_tickets():
    c = Cell(384, 512, (14, 34, 52), (8, 18, 30)); c.rect(0, 0, 384, 74, NAVY); c.bus(22, 22, 30, INK, NAVY); c.text('Tickets', 96, 47, 23, INK); c.text('13:00' if False else 'Coast Shuttle', 364, 45, 11, SOFT, 1.0)
    for k, (t, s, p, q) in enumerate((('Single', 'One ride, any distance', '2.00', TEAL), ('Day pass', 'All day, both ways round', '5.00', ORANGE), ('Week pass', 'Seven days from today', '18.00', (64, 122, 196)))):
        y = 92 + 100 * k; c.rect(20, y, 364, y + 86, (28, 52, 74), 12); c.rect(20, y, 30, y + 86, q, 4); c.text(t, 48, y + 40, 21, INK); c.text(s, 48, y + 65, 10.5, SOFT); c.text(p, 346, y + 53, 24, INK, 1.0)
    c.rect(20, 398, 188, 446, (20, 38, 54), 10); c.text('Collect', 104, 428, 14, INK, 0.5); c.rect(196, 398, 364, 446, (20, 38, 54), 10); c.text('Help', 280, 428, 14, INK, 0.5); c.text('Card or phone. Touch to begin.', 192, 486, 11.5, SOFT, 0.5); return c.out()


def fares():
    c = Cell(384, 512, (244, 246, 246)); c.rect(0, 0, 384, 74, NAVY); c.text('Fares', 24, 48, 23, INK); c.badge(1, 268, 23, 27); c.badge(2, 322, 23, 27)
    for k, (a, b, p) in enumerate((('Single', 'one ride', '2.00'), ('Day pass', 'midnight to midnight', '5.00'), ('Week pass', 'seven days', '18.00'), ('Children', 'under twelve', 'Free'), ('Airbase staff', 'show your pass', 'Free'), ('Bicycle', 'when there is room', 'Free'))):
        y = 92 + 48 * k; c.rect(14, y, 370, y + 46, (232, 236, 238) if k % 2 == 0 else (244, 246, 246), 4); c.text(a, 26, y + 25, 14, DARK); c.text(b, 26, y + 39, 8.6, (90, 104, 116)); c.text(p, 356, y + 30, 16, DARK, 1.0)
    c.text('Buses run day and night, about every four', 24, 412, 10, DARK); c.text('minutes in either direction. Please have your', 24, 430, 10, DARK); c.text('ticket ready, and let others get off first.', 24, 448, 10, DARK)
    c.rect(14, 468, 370, 500, TEAL, 6); c.text('Lost something? Ask at the airbase gate.', 192, 488, 10, INK, 0.5); return c.out()


def solar():
    """One module, 1.05 x 1.70 m: 6 x 10 cells."""
    c = Cell(512, 512, (196, 202, 208)); c.rect(8, 6, 504, 506, (10, 14, 26)); r = np.random.default_rng(31)
    for i in range(6):
        for j in range(10):
            x, y, w, h = 14 + 81 * i, 10 + 49.4 * j, 78, 47.2; t = r.uniform(0.9, 1.12); q = tuple(int(v * t) for v in (20, 30, 62)); c.poly([(x + 8, y), (x + w - 8, y), (x + w, y + 5), (x + w, y + h - 5), (x + w - 8, y + h), (x + 8, y + h), (x, y + h - 5), (x, y + 5)], q)
            for k in range(9): c.line([(x + 8 + (w - 16) * k / 8, y), (x + 8 + (w - 16) * k / 8, y + h)], (92, 104, 128), 0.7)
    return c.out()


def menu():
    c = Cell(512, 512, (24, 22, 22), (16, 14, 14)); c.text('Coffee point', 32, 62, 30, (250, 240, 224)); c.rect(32, 82, 110, 87, ORANGE)
    def cup(x, y, s, fill):
        c.poly([(x - 20 * s, y - 34 * s), (x + 20 * s, y - 34 * s), (x + 15 * s, y), (x - 15 * s, y)], (240, 236, 228)); c.poly([(x - 18.2 * s, y - 22 * s), (x + 18.2 * s, y - 22 * s), (x + 15.8 * s, y - 6 * s), (x - 15.8 * s, y - 6 * s)], fill); c.rect(x - 22 * s, y - 39 * s, x + 22 * s, y - 33 * s, (120, 84, 60), 2)
    for k, (t, p, q) in enumerate((('Espresso', '1.60', (86, 54, 36)), ('Americano', '1.90', (110, 72, 48)), ('Cappuccino', '2.40', (196, 150, 108)), ('Latte', '2.60', (214, 176, 136)), ('Hot chocolate', '2.60', (124, 74, 50)), ('Tea', '1.50', (198, 128, 56)))):
        x, y = 32 + 236 * (k % 2), 118 + 116 * (k // 2); c.rect(x, y, x + 222, y + 102, (42, 38, 36), 10); cup(x + 40, y + 74, 1.15, q); c.text(t, x + 76, y + 46, 14.5, (250, 240, 224)); c.text(p, x + 76, y + 76, 17, (244, 176, 110))
    c.text('Take a cup, choose, pay by card.', 32, 494, 12, (176, 164, 150)); return c.out()


def sheet():
    s = Image.new('RGB', (N, N))
    for im, x, y in ((poster_launch(), 0, 0), (poster_town(), 512, 0), (poster_quarry(), 1024, 0), (poster_air(), 1536, 0), (coast_map(), 0, 768), (machine('drinks'), 1024, 768), (machine('snacks'), 1536, 768),
                     (screen_tickets(), 0, 1536), (fares(), 384, 1536), (solar(), 768, 1536), (menu(), 1280, 1536)): s.paste(im, (x, y))
    s.save(os.path.join(OUT, 'sheet.jpg'), quality=94, subsampling=0); print('TEX sheet')


only = sys.argv[3:]
for f in (granite, terrazzo, oak, zinc, sheet):
    if not only or f.__name__ in only: f()

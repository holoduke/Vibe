# The third sheet of leaf sprays (cells 8..15 of the foliage atlas), drawn here:
#   python tools/foliage/make_leaf_atlas3.py     (numpy)     -> assets/foliage/leaf_atlas3.png
# 4096 x 2048 RGBA, eight sprays of 1024 px, each a twig from the bottom middle to the top. It is
# the lower half of the atlas as loaded (world_textures.cpp), so cell c lies at column
# (c >> 2 & 1) * 2 + (c & 1), row c >> 1 & 1:
#    8 ROWAN with berries   9 SILVER FIR   |  12 ASPEN              13 GORSE in flower
#   10 BEECH               11 JUNIPER      |  14 HAWTHORN, blossom  15 HOLLY with berries
# Odd cells are evergreens (the shaders' rule: dark, no autumn colour, no bare winter).
import os, struct, zlib, math
from concurrent.futures import ProcessPoolExecutor
import numpy as np

N = 1024
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'assets', 'foliage', 'leaf_atlas3.png')


class Spray:
    def __init__(self, seed):
        self.r = np.random.default_rng(seed)
        self.img = np.zeros((N, N, 4), np.float32)
        self.z = np.full((N, N), -1.0, np.float32)
        self.top = 1.0
        m = self.r.random((N // 4, N // 4)).astype(np.float32).repeat(4, 0).repeat(4, 1)
        self.mottle = sum(np.roll(m, s, (0, 1)) for s in ((0, 0), (2, 0), (0, 2), (2, 2))) * 0.25

    def u(self, a, b): return float(self.r.uniform(a, b))

    def window(self, x0, y0, x1, y1):
        i0, i1 = max(0, int(x0 * N) - 2), min(N, int(x1 * N) + 3)
        j0, j1 = max(0, int(y0 * N) - 2), min(N, int(y1 * N) + 3)
        if i0 >= i1 or j0 >= j1: return None
        Y, X = np.mgrid[j0:j1, i0:i1].astype(np.float32)
        return (slice(j0, j1), slice(i0, i1)), (X + 0.5) / N, (Y + 0.5) / N

    def put(self, w, mask, rgb, z):
        img, dep = self.img[w], self.z[w]
        m = mask & (z >= dep)
        for c in range(3): img[..., c][m] = rgb[c][m] if isinstance(rgb[c], np.ndarray) else rgb[c]
        img[..., 3][m] = 1.0
        dep[m] = z

    def stroke(self, x0, y0, x1, y1, w0, col, z=None, w1=None):
        w1 = w0 if w1 is None else w1
        g = self.window(min(x0, x1) - w0, min(y0, y1) - w0, max(x0, x1) + w0, max(y0, y1) + w0)
        if g is None: return
        w, X, Y = g
        dx, dy = x1 - x0, y1 - y0
        t = np.clip(((X - x0) * dx + (Y - y0) * dy) / (dx * dx + dy * dy + 1e-12), 0.0, 1.0)
        d = np.hypot(X - (x0 + t * dx), Y - (y0 + t * dy))
        k = 0.75 + 0.5 * t                       # (lighter toward the tip)
        self.put(w, d < w0 + (w1 - w0) * t, [np.float32(c) * k for c in col], self.top if z is None else z)

    def ball(self, x, y, rad, col):
        self.top += 1.0
        g = self.window(x - rad, y - rad, x + rad, y + rad)
        if g is None: return
        w, X, Y = g
        a, b = (X - x) / rad, (Y - y) / rad
        d = np.hypot(a, b)
        lit = np.clip(0.75 - 0.35 * a - 0.55 * b, 0.25, 1.5) + 1.2 * (np.hypot(a + 0.35, b + 0.4) < 0.22)
        self.put(w, d < 1.0, [np.float32(c) * lit for c in col], self.top)

    def leaf(self, x, y, ang, L, W, col, widest=0.5, edge=None, gloss=0.0, veins=16.0):
        """A leaf from its base along `ang` (0 = up the picture, + = right). W: half width. edge(a) multiplies the outline."""
        self.top += 1.0
        g = self.window(x - L, y - L, x + L, y + L)
        if g is None: return
        w, X, Y = g
        ux, uy = math.sin(ang), -math.cos(ang)
        a = ((X - x) * ux + (Y - y) * uy) / L
        b = ((X - x) * -uy + (Y - y) * ux) / L
        ac = np.clip(a, 0.0, 1.0)
        prof = W / L * np.sin(np.pi * ac ** (math.log(0.5) / math.log(widest))) ** 0.75
        if edge is not None: prof = prof * edge(ac)
        side = np.clip(b / np.maximum(prof, 1e-4), -1.0, 1.0)
        rim = np.clip((np.abs(side) - 0.76) / 0.24, 0.0, 1.0)
        tone = self.u(0.62, 1.38)
        k = tone * (0.80 + 0.22 * side) * (0.80 + 0.40 * self.mottle[w]) * (1.0 - 0.40 * rim) * (0.80 + 0.32 * ac)
        k = np.where(np.abs(np.sin((ac * veins - np.abs(b) * veins * 1.6) * np.pi)) < 0.12, k * 1.25, k)
        shine = gloss * np.clip(1.0 - np.abs(side - 0.35) * 4.0, 0.0, 1.0) * np.clip(np.sin(ac * np.pi), 0.0, 1.0)
        rib = np.abs(b) < 0.011
        rgb = [np.where(rib, np.float32(c) * k * 1.5 + 0.02, np.float32(c) * k + np.float32(shine * 0.07)).astype(np.float32) for c in col]
        self.put(w, (a > 0.0) & (a < 1.0) & (np.abs(b) < prof), rgb, self.top)

    def twig(self, pts, w0, w1, col=(0.075, 0.048, 0.026)):
        n = len(pts) - 1
        for k in range(n):
            self.stroke(*pts[k], *pts[k + 1], w0 + (w1 - w0) * k / n, col, 0.0, w0 + (w1 - w0) * (k + 1) / n)

    def fork(self, side_n, reach, ang=(0.65, 1.0), lo=0.14, hi=0.80, w=0.006, col=(0.075, 0.048, 0.026)):
        """The main twig and its side twigs, as lists of points (base to tip)."""
        ph = self.u(0, 6.28)
        main = [(0.5 + 0.018 * math.sin(k * 0.8 + ph), 0.998 - 0.90 * k / 10.0) for k in range(11)]
        out = [main]
        for k in range(side_n):
            f = lo + (hi - lo) * (k + 0.5) / side_n
            i = min(int(f * 10), 9)
            t = f * 10 - i
            x, y = main[i][0] * (1 - t) + main[i + 1][0] * t, main[i][1] * (1 - t) + main[i + 1][1] * t
            s = 1.0 if k % 2 else -1.0
            a, L = s * self.u(*ang), reach * (1.0 - 0.55 * f) * self.u(0.88, 1.08)
            pts = [(x, y)]
            for q in range(6):
                pts.append((pts[-1][0] + math.sin(a) * L / 6, pts[-1][1] - math.cos(a) * L / 6))
                a *= 0.93
            out.append(pts)
        for p in out[1:]: self.twig(p, w * 0.65, w * 0.3, col)
        self.twig(main, w, w * 0.4, col)
        return out


def along(p, f):
    x = f * (len(p) - 1); i = min(int(x), len(p) - 2); t = x - i
    a = math.atan2(p[i + 1][0] - p[i][0], p[i][1] - p[i + 1][1])
    return p[i][0] * (1 - t) + p[i + 1][0] * t, p[i][1] * (1 - t) + p[i + 1][1] * t, a


def rowan():
    s = Spray(81); main = s.fork(0, 0.0)[0]
    green = (0.085, 0.215, 0.040)
    for k in range(8):                                   # feathered leaves: seven pairs of leaflets and one at the end
        f = 0.10 + 0.84 * k / 7.0
        x, y, a = along(main, f)
        ang = (1.0 if k % 2 else -1.0) * s.u(0.75, 1.05) * (1.0 - 0.55 * (k == 7)) * (1.0 - 0.3 * f)
        L = 0.47 * (1.0 - 0.28 * f)
        rib = [(x, y)]
        for q in range(8): rib.append((rib[-1][0] + math.sin(ang) * L / 8, rib[-1][1] - math.cos(ang) * L / 8)); ang *= 0.97
        for q in range(8): s.stroke(*rib[q], *rib[q + 1], 0.0026, (0.12, 0.16, 0.05), s.top)
        for q in range(1, 8):
            px, py, pa = along(rib, 0.14 + 0.80 * q / 8.0)
            for side in (-1.0, 1.0):
                s.leaf(px, py, pa + side * s.u(0.95, 1.20), 0.125 * (1.0 - 0.35 * abs(q / 8.0 - 0.45)), 0.0215, green, 0.42,
                       lambda t: 1.0 + 0.10 * np.sin(t * 70.0), veins=9.0)
        s.leaf(*rib[-1], ang, 0.10, 0.020, green, 0.42, veins=9.0)
    for cx, cy in ((0.40, 0.30), (0.62, 0.52)):          # berries
        for q in range(34):
            a, r = s.u(0, 6.28), 0.075 * math.sqrt(s.u(0, 1))
            s.ball(cx + math.cos(a) * r * 1.25, cy + math.sin(a) * r * 0.8, s.u(0.0105, 0.0135), (0.55, 0.045 * s.u(0.6, 1.8), 0.012))
    return s.img


def needles(s, pts, n, L, col, flat, w=0.0030, tip=None):
    for k in range(n):
        x, y, a = along(pts, (k + 0.5) / n)
        for side in (-1.0, 1.0):
            aa = a + side * (s.u(0.85, 1.25) if flat else s.u(0.25, 1.1))
            t = s.u(0.55, 1.40); l = L * s.u(0.8, 1.15) * (1.0 - 0.45 * (k / n) ** 4)
            s.top += 0.01
            s.stroke(x, y, x + math.sin(aa) * l, y - math.cos(aa) * l, w, [c * t for c in col], s.top, w * 0.55)


def fir():
    s = Spray(92); tw = s.fork(10, 0.50, (0.80, 1.05), 0.06, 0.88, 0.007)
    for p in tw[1:] + tw[:1]: needles(s, p, 46 if p is not tw[0] else 84, 0.058, (0.050, 0.150, 0.052), True, 0.0042)
    return s.img


def juniper():
    s = Spray(113); tw = s.fork(12, 0.40, (0.40, 0.75), 0.04, 0.88, 0.007)
    more = []
    for p in tw[1:]:
        for f in (0.35, 0.62):
            x, y, a = along(p, f)
            for side in (-1.0, 1.0):
                aa = a + side * s.u(0.45, 0.75); L = s.u(0.10, 0.15)
                more.append([(x + math.sin(aa) * L * q / 4, y - math.cos(aa) * L * q / 4) for q in range(5)])
    for p in more + tw: needles(s, p, 26 if len(p) == 5 else 60, 0.032, (0.105, 0.190, 0.115), False, 0.0030)
    for q in range(26):
        p = more[int(s.u(0, len(more) - 0.01))]; x, y, _ = along(p, s.u(0.1, 0.9))
        s.ball(x, y, 0.0085, (0.050, 0.065, 0.14))
    return s.img


def beech():
    s = Spray(104); tw = s.fork(6, 0.42, (0.75, 1.0), 0.12, 0.74, 0.007)
    for p in tw[1:] + tw[:1]:
        n = 11 if p is tw[0] else 6
        for k in range(n):
            x, y, a = along(p, 0.14 + 0.84 * k / (n - 1))
            side = (1.0 if k % 2 else -1.0) * (0.2 if k == n - 1 else 1.0)
            L = s.u(0.155, 0.195)
            s.leaf(x, y, a + side * s.u(0.65, 1.0), L, L * 0.33, (0.080, 0.225, 0.026), 0.46, lambda t: 1.0 + 0.035 * np.sin(t * 44.0), 0.25, 9.0)
    return s.img


def aspen():
    s = Spray(125); tw = s.fork(6, 0.40, (0.6, 0.95), 0.10, 0.76, 0.006, (0.12, 0.10, 0.065))
    for p in tw[1:] + tw[:1]:
        n = 10 if p is tw[0] else 6
        for k in range(n):
            x, y, a = along(p, 0.12 + 0.86 * k / (n - 1))
            aa = a + (1.0 if k % 2 else -1.0) * s.u(0.5, 1.4); st = s.u(0.045, 0.075)
            ex, ey = x + math.sin(aa) * st, y - math.cos(aa) * st
            s.stroke(x, y, ex, ey, 0.0022, (0.17, 0.19, 0.07), s.top)
            L = s.u(0.105, 0.135)
            s.leaf(ex, ey, aa + s.u(-0.5, 0.5), L, L * 0.54, (0.120, 0.235, 0.070), 0.42, lambda t: 1.0 + 0.06 * np.sin(t * 40.0), 0.2, 6.0)
    return s.img


def gorse():
    s = Spray(136); tw = s.fork(12, 0.40, (0.35, 0.70), 0.05, 0.88, 0.007, (0.070, 0.110, 0.035))
    for p in tw[1:] + tw[:1]: needles(s, p, 44, 0.050, (0.070, 0.165, 0.042), False, 0.0030)
    for p in tw:
        for k in range(15 if p is not tw[0] else 18):
            x, y, a = along(p, s.u(0.45, 1.0))
            aa = a + s.u(-1.2, 1.2)
            s.leaf(x, y, aa, s.u(0.030, 0.042), 0.0115, (0.85, 0.56, 0.030), 0.62, veins=1.0)
            s.leaf(x, y, aa + 0.45, 0.026, 0.0085, (0.95, 0.68, 0.050), 0.62, veins=1.0)
    return s.img


def hawthorn():
    s = Spray(147); tw = s.fork(8, 0.40, (0.65, 1.05), 0.08, 0.80, 0.007)
    lobed = lambda t: 0.72 + 0.48 * np.abs(np.sin(t * np.pi * 2.6 + 0.5))
    for p in tw[1:] + tw[:1]:
        n = 16 if p is tw[0] else 9
        for k in range(n):
            x, y, a = along(p, 0.06 + 0.92 * k / (n - 1))
            L = s.u(0.085, 0.115)
            s.leaf(x, y, a + (1.0 if k % 2 else -1.0) * s.u(0.5, 1.3), L, L * 0.44, (0.075, 0.205, 0.028), 0.62, lobed, 0.2, 5.0)
    for p in tw[1:]:
        cx, cy, _ = along(p, s.u(0.6, 0.95))
        for q in range(9):                               # blossom: five round petals, a few stamens
            x, y = cx + s.u(-0.055, 0.055), cy + s.u(-0.045, 0.045)
            a0 = s.u(0, 6.28); w = s.u(0.62, 0.86)
            for j in range(5):
                a = a0 + 1.2566 * j
                s.ball(x + math.cos(a) * 0.0088, y + math.sin(a) * 0.0088, 0.0072, (w, w * 0.96, w * 0.90))
            s.ball(x, y, 0.0036, (0.45, 0.38, 0.10))
    return s.img


def holly():
    s = Spray(158); tw = s.fork(7, 0.38, (0.6, 1.0), 0.10, 0.80, 0.008, (0.060, 0.085, 0.035))
    spiny = lambda t: 0.74 + 0.42 * (1.0 - np.abs(np.sin(t * np.pi * 4.0))) ** 1.6
    for p in tw[1:] + tw[:1]:
        n = 13 if p is tw[0] else 7
        for k in range(n):
            x, y, a = along(p, 0.10 + 0.88 * k / (n - 1))
            L = s.u(0.125, 0.160)
            s.leaf(x, y, a + (1.0 if k % 2 else -1.0) * s.u(0.45, 1.25), L, L * 0.33, (0.030, 0.115, 0.030), 0.5, spiny, 1.0, 5.0)
    for p in tw[1:]:
        cx, cy, _ = along(p, s.u(0.15, 0.6))
        for q in range(7): s.ball(cx + s.u(-0.028, 0.028), cy + s.u(-0.022, 0.022), 0.0125, (0.52, 0.018, 0.012))
    return s.img


CELLS = [rowan, fir, beech, juniper, aspen, gorse, hawthorn, holly]


def srgb(k):
    c = np.clip(CELLS[k](), 0.0, 1.0)
    e = np.where(c[..., :3] <= 0.0031308, c[..., :3] * 12.92, 1.055 * np.power(np.maximum(c[..., :3], 1e-6), 1.0 / 2.4) - 0.055)
    e[c[..., 3] < 0.5] = 0.5
    return np.dstack([e, c[..., 3]])


def png(path, a):
    a = (np.clip(a, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    h, w = a.shape[:2]
    raw = b''.join(b'\0' + a[y].tobytes() for y in range(h))
    chunk = lambda tag, d: struct.pack('>I', len(d)) + tag + d + struct.pack('>I', zlib.crc32(tag + d) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 7)) + chunk(b'IEND', b''))


if __name__ == '__main__':
    with ProcessPoolExecutor(4) as ex: tiles = list(ex.map(srgb, range(8)))
    sheet = np.zeros((2 * N, 4 * N, 4), np.float32)
    for k, t in enumerate(tiles):
        col, row = (k >> 2) * 2 + (k & 1), (k >> 1) & 1
        sheet[row * N:(row + 1) * N, col * N:(col + 1) * N] = t
        print('[leaf] cell %d %s: covers %.0f %%' % (8 + k, CELLS[k].__name__, 100.0 * t[..., 3].mean()))
    png(OUT, sheet)
    print('[leaf] wrote', OUT)

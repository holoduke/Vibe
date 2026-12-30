# THE LEAF TREES' SPRAYS, MANY SMALL LEAVES TO A TWIG (2026-12-30, the owner: "groups of leaves are solid blobs with hard edges"):
#   python tools/foliage/make_leaf_sprays.py [<preview.png>]     (numpy, scipy, pillow)
# writes cells 0 oak, 1 spruce, 2 birch, 3 pine (assets/foliage/leaf_atlas.png), 4 maple, 6 willow, 7 shrub (leaf_atlas2.png), 10 beech, 12 aspen (leaf_atlas3.png) and leaves the
# other cells of the three sheets as they are. A card is some 0.4 - 1 m of a crown, and a leaf 5 - 11 cm: the sprays before had eleven leaves of 30 cm.
# One leaf at a time comes from a photograph (src/leaves.png: cut out of src's oak and birch, `--cut`) or is drawn here; a branched twig is set with them, each
# turned, tilted (narrower) and in its own light, and every leaf throws a little shade on what lies under it. The mean colour of a cell stays what it was,
# or the woods would change their green.
import math, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage

N, S = 1024, 2                      # a cell; drawn S times as fine
HERE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DIR = os.path.join(HERE, 'assets', 'foliage')
LEAF = 256                          # a single leaf's picture: base at the bottom middle, tip at the top

lin = lambda c: np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
enc = lambda c: np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(np.maximum(c, 1e-6), 1 / 2.4) - 0.055)


def load(name):
    a = np.asarray(Image.open(os.path.join(DIR, name)).convert('RGBA')).astype(np.float32) / 255
    a[..., :3] = lin(a[..., :3]); return a


# ---- single leaves out of the photographs: (sheet's cell, base, tip, half width), in the cell's pixels
CUTS = [('oak', (0, 0), (476, 962), (60, 902), 128), ('oak', (0, 0), (520, 958), (934, 918), 128), ('oak', (0, 0), (474, 700), (30, 596), 122), ('oak', (0, 0), (520, 700), (982, 602), 122),
        ('birch', (1, 0), (374, 762), (108, 628), 100), ('birch', (1, 0), (604, 762), (892, 682), 100), ('birch', (1, 0), (374, 530), (164, 424), 86), ('birch', (1, 0), (632, 522), (844, 436), 86)]


def cut():
    """src/leaves.png: the photographed leaves, each alone, upright (run once, from the sheet as it was photographed)."""
    a = load('leaf_atlas.png'); out = []
    for kind, (r, c), b, t, hw in CUTS:
        q = a[r * N:(r + 1) * N, c * N:(c + 1) * N]; d = np.array([t[0] - b[0], t[1] - b[1]], float); L = np.hypot(*d); d /= L; s = np.array([-d[1], d[0]])
        v, u = np.mgrid[0:LEAF, 0:LEAF].astype(float); al = (LEAF - 1 - v) / (LEAF - 1) * L * 1.04; ac = (u / (LEAF - 1) * 2 - 1) * hw
        X, Y = b[0] + d[0] * al + s[0] * ac, b[1] + d[1] * al + s[1] * ac
        im = np.dstack([ndimage.map_coordinates(q[..., k], [Y, X], order=1, cval=0) for k in range(4)])
        m = im[..., 3] > 0.5; lab, n = ndimage.label(m); hit = np.bincount(lab[110:150, 100:156].ravel(), minlength=n + 1); hit[0] = 0; m = lab == hit.argmax()
        im[..., 3] = ndimage.gaussian_filter(m.astype(np.float32), 0.6); im[..., :3][~m] = im[..., :3][m].mean(0); out.append(im)
    for name, r, c in (('spruce', 0, 1), ('pine', 1, 1)): Image.open(os.path.join(DIR, 'leaf_atlas.png')).convert('RGBA').crop((c * N, r * N, c * N + N, r * N + N)).save(os.path.join(DIR, 'src', 'shoot_%s.png' % name))
    row = np.concatenate(out, 1); row[..., :3] = enc(row[..., :3]); os.makedirs(os.path.join(DIR, 'src'), exist_ok=True)
    Image.fromarray((np.clip(row, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(DIR, 'src', 'leaves.png')); print('[leaf] cut', len(out))


def shoot(name):
    """A needle tree's shoot, photographed whole: src/<name>.png, its base at the bottom middle."""
    a = np.asarray(Image.open(os.path.join(DIR, 'src', name)).convert('RGBA').resize((LEAF * 2, LEAF * 2), Image.LANCZOS)).astype(np.float32) / 255; a[..., :3] = lin(a[..., :3]); return [a]


def photo(kind):
    a = np.asarray(Image.open(os.path.join(DIR, 'src', 'leaves.png')).convert('RGBA')).astype(np.float32) / 255; a[..., :3] = lin(a[..., :3])
    return [a[:, k * LEAF:(k + 1) * LEAF] for k, c in enumerate(CUTS) if c[0] == kind]


# ---- and drawn ones: an outline (half width along the leaf, of its length), ribs, a rim
def drawn(outline, col, ribs, seed, wide=1.0, rib_col=1.55, ang=0.9, deep=0.13):
    R = np.random.default_rng(seed); v, u = np.mgrid[0:LEAF, 0:LEAF].astype(np.float32); a = 1 - v / (LEAF - 1); b = (u / (LEAF - 1) * 2 - 1) * wide * 0.5
    w = outline(np.clip(a, 0, 1)); m = np.abs(b) < w; side = np.clip(np.abs(b) / np.maximum(w, 1e-3), 0, 1)
    blotch = ndimage.gaussian_filter(R.random((LEAF, LEAF)).astype(np.float32), 9); blotch = (blotch - blotch.mean()) / blotch.std()
    k = 1 + 0.07 * blotch - 0.22 * np.clip((side - 0.8) / 0.2, 0, 1); f = (a * ribs - np.abs(b) * ribs * ang) % 1.0
    k = k * (1 + deep * np.sin(f * 2 * np.pi)); k = np.where(f < 0.07, k * (1 + deep * 1.3), k); k = np.where(np.abs(b) < 0.010 + 0.008 * (1 - a), k * rib_col, k)
    im = np.dstack([np.float32(c) * k for c in col] + [ndimage.gaussian_filter(m.astype(np.float32), 0.6)]); return im


def oval(W, widest, teeth=0.0, n=0, sharp=0.8):
    p = math.log(0.5) / math.log(widest); return lambda a: W * np.maximum(np.sin(np.pi * np.maximum(a, 1e-5) ** p), 0) ** sharp * (1 + teeth * np.sin(a * n * 6.283))


def maple():
    """Five lobes round the stalk's end, with teeth."""
    im = drawn(lambda a: a * 0 + 1.0, (0.049, 0.142, 0.012), 1.0, 4, 1.0); v, u = np.mgrid[0:LEAF, 0:LEAF].astype(np.float32); y = 1 - v / (LEAF - 1) - 0.26; x = u / (LEAF - 1) - 0.5
    r = np.hypot(x, y); t = np.arctan2(np.abs(x), y); w = np.zeros_like(r); vein = np.zeros_like(r)
    for at, L, wd in ((0.0, 0.73, 0.30), (0.92, 0.56, 0.27), (1.92, 0.36, 0.30)):
        e = np.abs(t - at); teeth = 1 + 0.10 * np.sin(r * 46); w = np.maximum(w, (r < L) * (np.abs(r * np.sin(np.minimum(e, 1.57))) < wd * 0.62 * (np.maximum(np.sin(np.pi * np.clip(r / L, 0, 1) ** 0.9), 0) ** 0.75 + 0.16) * teeth * 0.62) * (e < 1.3))
        vein = np.maximum(vein, (np.abs(r * np.sin(np.minimum(e, 1.57))) < 0.006) * (r < L * 0.92) * (e < 1.0))
    m = (w > 0) | (r < 0.12); stalk = (np.abs(x) < 0.008) & (y < 0) ; im[..., :3] *= (1 + 0.6 * vein)[..., None]; im[..., 3] = ndimage.gaussian_filter((m | stalk).astype(np.float32), 0.6); return im


class Twig:
    def __init__(s, seed, wood):
        s.R = np.random.default_rng(seed); s.W = N * S; s.rgb = np.zeros((s.W, s.W, 3), np.float32); s.a = np.zeros((s.W, s.W), np.float32); s.wood = np.float32(wood); s.leaves = []; s.tuck = 0.0      # (tuck: how far a picture's leaf begins over its lower edge)
    def u(s, a, b): return float(s.R.uniform(a, b))

    def line(s, P, w0, w1):
        for i in range(len(P) - 1):
            (x0, y0), (x1, y1) = P[i], P[i + 1]; f = i / max(len(P) - 1, 1); w = (w0 + (w1 - w0) * f) * s.W; q = np.array([x0, y0, x1, y1]) * s.W
            i0, i1, j0, j1 = int(min(q[0], q[2]) - w - 2), int(max(q[0], q[2]) + w + 3), int(min(q[1], q[3]) - w - 2), int(max(q[1], q[3]) + w + 3); i0, j0 = max(i0, 0), max(j0, 0); i1, j1 = min(i1, s.W), min(j1, s.W)
            if i0 >= i1 or j0 >= j1: continue
            Y, X = np.mgrid[j0:j1, i0:i1].astype(np.float32); dx, dy = q[2] - q[0], q[3] - q[1]; t = np.clip(((X - q[0]) * dx + (Y - q[1]) * dy) / (dx * dx + dy * dy + 1e-6), 0, 1); d = np.hypot(X - q[0] - t * dx, Y - q[1] - t * dy); c = np.clip(w - d + 0.5, 0, 1)
            k = (1.25 - 0.5 * np.clip(d / max(w, 1e-3), 0, 1))[..., None]; s.rgb[j0:j1, i0:i1] = s.rgb[j0:j1, i0:i1] * (1 - c[..., None]) + s.wood * k * c[..., None]; s.a[j0:j1, i0:i1] = np.maximum(s.a[j0:j1, i0:i1], c)

    def stamp(s, im, x, y, ang, L, wide):
        """A leaf from its base (x, y) along `ang` (0 up, + right); `wide`: its picture's width over its length, times the tilt."""
        k = s.W; h = L * k; w = max(L * wide * k, 3.0); ca, sa = math.cos(ang), math.sin(ang); r = int(math.hypot(h, w / 2)) + 14; cx, cy = x * k, y * k
        i0, i1, j0, j1 = max(int(cx) - r, 0), min(int(cx) + r, k), max(int(cy) - r, 0), min(int(cy) + r, k)
        if i0 >= i1 or j0 >= j1: return
        Y, X = np.mgrid[j0:j1, i0:i1].astype(np.float32); dx, dy = X - cx, Y - cy; al = dx * sa - dy * ca; ac = dx * ca + dy * sa
        E = im.shape[0]; src = np.array([(1 - al / h) * (E - 1), (ac / w + 0.5) * (E - 1)]); foot = E / min(h, w); im2 = im if foot < 1.6 else ndimage.gaussian_filter(im, (0.30 * E / h, 0.30 * E / w, 0))
        px = np.dstack([ndimage.map_coordinates(im2[..., q], src, order=1, cval=0) for q in range(4)]); m = px[..., 3]; tone = s.u(0.66, 1.26)
        half = np.sign(ac) * s.u(-0.10, 0.10); bend = 0.90 + 0.20 * np.clip(al / h, 0, 1); hue = np.float32([s.u(0.92, 1.10), 1.0, s.u(0.9, 1.1)]); back = s.R.random() < 0.14
        col = px[..., :3] * ((1 + half) * bend * tone)[..., None] * hue
        if back: col = col * 0.75 + col.mean(-1, keepdims=True) * 0.55
        sh = ndimage.gaussian_filter(m, 5 * S); sh = np.roll(sh, (4 * S, -2 * S), (0, 1)); R = s.rgb[j0:j1, i0:i1]; R *= (1 - 0.46 * np.clip(sh, 0, 1))[..., None]      # (its shade on what lies under it)
        s.rgb[j0:j1, i0:i1] = R * (1 - m[..., None]) + col * m[..., None]; s.a[j0:j1, i0:i1] = np.maximum(s.a[j0:j1, i0:i1], m)

    def grow(s, side_n, reach, ang, lo=0.10, hi=0.86, sag=0.0, top=0.90):
        """The twig and its side twigs, as lists of points; the longest a third of the way up, none two alike."""
        ph = s.u(0, 6.28); main = [(0.5 + 0.022 * math.sin(k * 0.55 + ph) - 0.022 * math.sin(ph) * (1 - k / 14), 0.998 - top * k / 14) for k in range(15)]; out = []
        for k in range(side_n):
            f = min(max(lo + (hi - lo) * (k + 0.5 + s.u(-0.3, 0.3)) / side_n, lo), hi); i = min(int(f * 14), 13); t = f * 14 - i; x, y = main[i][0] * (1 - t) + main[i + 1][0] * t, main[i][1] * (1 - t) + main[i + 1][1] * t
            a = (1 if k % 2 else -1) * s.u(*ang); L = reach * (0.62 + 0.95 * f - 1.35 * f * f) / 0.78 * s.u(0.72, 1.12); P = [(x, y)]
            for q in range(8): P.append((P[-1][0] + math.sin(a) * L / 8, P[-1][1] - math.cos(a) * L / 8)); a = a * (0.95 + s.u(-0.03, 0.03)) + sag * (1 if a > 0 else -1)
            out.append(P)
        return main, out

    def leafy(s, P, step, L, art, wide, spread, f0=0.16, skip=0.10, stalk=0.25, end=True):
        """Leaves along a twig, one left, one right; tilted every way. Kept for later: the lower ones first, so the upper lie over them."""
        T = [0.0]
        for p, q in zip(P, P[1:]): T.append(T[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))
        n = max(int(T[-1] * (1 - f0) / step), 1)
        for k in range(n + 1):
            if s.R.random() < skip and k < n: continue
            d = T[-1] * (f0 + (1 - f0) * k / n); i = min(max(int(np.searchsorted(T, d)) - 1, 0), len(P) - 2); t = (d - T[i]) / max(T[i + 1] - T[i], 1e-6); x, y = P[i][0] * (1 - t) + P[i + 1][0] * t, P[i][1] * (1 - t) + P[i + 1][1] * t
            a = math.atan2(P[i + 1][0] - P[i][0], P[i][1] - P[i + 1][1]); last = end and k == n; a += (s.u(-0.35, 0.35) if last else (1 if k % 2 else -1) * s.u(*spread)); l = L * s.u(0.68, 1.12) * (1.0 if not last else 0.9)
            st = l * stalk * s.u(0.6, 1.3); x1, y1 = x + math.sin(a) * st, y - math.cos(a) * st; tx, ty = x1 + math.sin(a) * l, y1 - math.cos(a) * l
            if not (l * 0.4 < tx < 1 - l * 0.4 and l * 0.3 < ty < 0.99): continue      # (none cut off by the card's edge)
            s.leaves.append((s.R.random() + 0.6 * k / n, (x, y), (x1, y1), a + s.u(-0.30, 0.30), l, wide * s.u(0.34, 1.0) ** 0.7, art[int(s.R.integers(len(art)))]))

    def finish(s, mean, green):
        for _, p, q, a, l, w, im in sorted(s.leaves, key=lambda e: e[0]): s.line([p, q], 0.0011, 0.0009) if p != q else None; s.stamp(im, q[0] - math.sin(a) * l * s.tuck, q[1] + math.cos(a) * l * s.tuck, a, l, w)
        rgb = s.rgb.reshape(N, S, N, S, 3); al = s.a.reshape(N, S, N, S); A = al.mean((1, 3)); C = (rgb * al[..., None]).sum((1, 3)) / np.maximum(al.sum((1, 3)), 1e-4)[..., None]
        m = A > 0.33; leaf = m & (C[..., 1] > C[..., 0] * 1.02); C = C * (np.float32(mean) / C[m].mean(0)) if green else C; return np.dstack([np.clip(C, 0, 1), A]), len(s.leaves), m.mean()


def spray(seed, wood, n, reach, ang, w, art, L, wide, step, spread, sub=(2, 0.42), sag=0.0, stalk=0.2, skip=0.08, tuck=0.0):
    """A twig, its side twigs, theirs, and the leaves along all of them."""
    s = Twig(seed, wood); s.tuck = tuck; main, side = s.grow(n, reach, ang, sag=sag); s.line(main, w, w * 0.35)
    for P in side:
        s.line(P, w * 0.55, w * 0.22); s.leafy(P, step, L, art, wide, spread, stalk=stalk, skip=skip)
        for k in range(sub[0]):
            f = (k + 0.6 + s.u(-0.2, 0.2)) / (sub[0] + 0.25); i = min(int(f * 8), 7); x, y = P[i]; a = math.atan2(P[i + 1][0] - x, y - P[i + 1][1]) + (1 if k % 2 else -1) * s.u(0.6, 1.0)
            l = reach * sub[1] * s.u(0.7, 1.1) * (1.1 - 0.5 * f); Q = [(x, y)]
            for q in range(5): Q.append((Q[-1][0] + math.sin(a) * l / 5, Q[-1][1] - math.cos(a) * l / 5)); a = a * 0.96 + sag * (1 if a > 0 else -1)
            s.line(Q, w * 0.30, w * 0.18); s.leafy(Q, step, L * 0.94, art, wide, spread, 0.25, stalk=stalk, skip=skip)
    s.leafy(main, step * 1.25, L * 0.96, art, wide, spread, 0.35, stalk=stalk, skip=skip); return s


def oak(): return spray(301, (0.090, 0.058, 0.032), 12, 0.46, (0.80, 1.25), 0.0050, ART['oak'], 0.128, 0.74, 0.038, (0.50, 1.15), (3, 0.42))
def birch(): return spray(312, (0.075, 0.045, 0.030), 13, 0.46, (0.65, 1.15), 0.0040, ART['birch'], 0.098, 0.86, 0.038, (0.55, 1.25), (3, 0.40), 0.030, 0.35, 0.08, 0.10)
def maples(): return spray(323, (0.080, 0.050, 0.030), 11, 0.43, (0.75, 1.20), 0.0050, ART['maple'], 0.140, 1.0, 0.054, (0.50, 1.20), (3, 0.40), 0.0, 0.40, 0.08, 0.10)
def willow(): return spray(334, (0.110, 0.095, 0.040), 12, 0.50, (0.50, 0.95), 0.0040, ART['willow'], 0.132, 0.32, 0.024, (0.35, 0.80), (2, 0.36), 0.045, 0.05)
def beech(): return spray(345, (0.080, 0.052, 0.030), 12, 0.47, (0.80, 1.25), 0.0045, ART['beech'], 0.100, 0.74, 0.035, (0.60, 1.10), (3, 0.42), 0.0, 0.10)
def shrub(): return spray(389, (0.085, 0.055, 0.032), 10, 0.46, (0.70, 1.20), 0.0058, ART['birch'], 0.185, 0.90, 0.066, (0.55, 1.15), (3, 0.42), 0.012, 0.18, 0.05, 0.10)      # (a hazel's: a bush is seen from close by, its leaves larger on the card)
def aspen(): return spray(356, (0.115, 0.100, 0.066), 12, 0.45, (0.70, 1.20), 0.0042, ART['aspen'], 0.088, 1.0, 0.040, (0.50, 1.35), (3, 0.40), 0.0, 0.60)


def needles(seed, wood, n, reach, ang, w, art, L, wide, tips, sag=0.0, along=0, top=0.80, last=1.0):
    """A needle tree's twig: a shoot (the photograph of one, small) at the end of every side twig, `tips` more along it, and `along` on the main one."""
    s = Twig(seed, wood); main, side = s.grow(n, reach, ang, lo=0.08, hi=0.90, sag=sag, top=top); s.line(main, w, w * 0.45)
    at = lambda P, f: (P[min(int(f * (len(P) - 1)), len(P) - 2)], P[min(int(f * (len(P) - 1)), len(P) - 2) + 1])
    def shoot(p, a, l, order):
        for q, d in ((p[0], math.sin(a)), (p[1], -math.cos(a))):      # (no shoot over the card's edge: shorter)
            if abs(d) > 1e-3: l = min(l, max(((0.95 if d > 0 else 0.05) - q) / d, L * 0.35))
        s.leaves.append((order, p, p, a, l, wide * s.u(0.78, 1.0), art[0]))
    for P in side:
        s.line(P, w * 0.5, w * 0.3); a = math.atan2(P[-1][0] - P[-2][0], P[-2][1] - P[-1][1]); shoot(P[-2], a + s.u(-0.1, 0.1), L * s.u(0.85, 1.05), s.u(0.4, 1.0))
        for k in range(tips):
            p, q = at(P, (k + 0.45 + s.u(-0.15, 0.15)) / tips * 0.8); shoot(p, math.atan2(q[0] - p[0], p[1] - q[1]) + (1 if k % 2 else -1) * s.u(0.45, 0.80), L * s.u(0.62, 0.88), s.u(0.0, 0.7))
    for k in range(along): p, q = at(main, 0.12 + 0.75 * k / max(along, 1)); shoot(p, (1 if k % 2 else -1) * s.u(0.35, 0.7), L * s.u(0.55, 0.75), s.u(0.0, 0.5))
    shoot(main[-2], 0.0, L * last, 1.1); return s


def pine(): return needles(367, (0.120, 0.075, 0.045), 8, 0.36, (0.75, 1.10), 0.0070, ART['pine'], 0.235, 0.86, 2, -0.040, 2, 0.74)
def spruce(): return needles(378, (0.090, 0.055, 0.030), 12, 0.36, (0.90, 1.20), 0.0065, ART['spruce'], 0.240, 0.84, 2, 0.0, 4, 0.78, 0.9)


CELLS = [('leaf_atlas.png', 0, 0, oak), ('leaf_atlas.png', 0, 1, spruce), ('leaf_atlas.png', 1, 0, birch), ('leaf_atlas.png', 1, 1, pine), ('leaf_atlas2.png', 0, 0, maples), ('leaf_atlas2.png', 1, 0, willow), ('leaf_atlas2.png', 1, 1, shrub), ('leaf_atlas3.png', 1, 0, beech), ('leaf_atlas3.png', 0, 2, aspen)]
# (the cells' mean colours, linear, as they were with the large leaves)
MEAN = {'spruce': (0.060, 0.084, 0.014), 'pine': (0.159, 0.225, 0.120), 'oak': (0.143, 0.276, 0.006), 'shrub': (0.067, 0.183, 0.024), 'birch': (0.331, 0.482, 0.021), 'maples': (0.049, 0.142, 0.012), 'willow': (0.085, 0.199, 0.032), 'beech': (0.067, 0.183, 0.024), 'aspen': (0.094, 0.177, 0.055)}
ART = {}

if __name__ == '__main__':
    if '--cut' in sys.argv: cut(); sys.exit()
    ART['pine'], ART['spruce'] = shoot('shoot_pine.png'), shoot('shoot_spruce.png'); ART['oak'], ART['birch'] = photo('oak'), photo('birch'); ART['maple'] = [maple()]
    ART['willow'] = [drawn(oval(0.45, 0.42, 0.0, 0, 0.75), (0.085, 0.199, 0.032), 13, k, 1.0, 1.9, 0.5) for k in (5, 6)]
    ART['beech'] = [drawn(oval(0.46, 0.46, 0.02, 9, 0.72), (0.067, 0.183, 0.024), 8, k) for k in (7, 8)]; ART['aspen'] = [drawn(oval(0.47, 0.40, 0.035, 11, 0.55), (0.094, 0.177, 0.055), 5, k, deep=0.06) for k in (9, 10)]
    out = [a for a in sys.argv[1:] if a.endswith('.png')]; tiles = []; sheets = {}
    for f, r, c, make in CELLS:
        t, n, cover = make().finish(MEAN[make.__name__], True); tiles.append(t); print('[leaf] %-7s %3d leaves, covers %.0f %%' % (make.__name__, n, 100 * cover), flush=True)
        if out: continue
        if f not in sheets: sheets[f] = np.asarray(Image.open(os.path.join(DIR, f)).convert('RGBA')).copy()
        q = np.dstack([enc(t[..., :3]), t[..., 3]]); q[..., :3][t[..., 3] < 0.02] = 0.5; sheets[f][r * N:(r + 1) * N, c * N:(c + 1) * N] = (np.clip(q, 0, 1) * 255 + 0.5).astype(np.uint8)
    for f, a in sheets.items(): Image.fromarray(a).save(os.path.join(DIR, f), optimize=False, compress_level=7)
    if out:
        P = np.concatenate([np.concatenate(tiles[k:k + 4], 1) for k in (0, 4)], 0); g = lin(np.float32([0.62, 0.72, 0.84])); q = P[..., :3] * P[..., 3:] + g * (1 - P[..., 3:]); Image.fromarray((np.clip(enc(q), 0, 1) * 255).astype(np.uint8)).save(out[0])

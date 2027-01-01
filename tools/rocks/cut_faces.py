# THE ROCK BESIDE A ROAD THAT WAS CUT FOR IT (2027-01-01): faces as a road's builders leave them, from photographs of fractured rock walls.
#
#   python tools/rocks/cut_faces.py <photographs> <work folder> <build>/vibe_texpack.exe        (five minutes; numpy, scipy, Pillow)
#
# <photographs>/<name>/diffuse.jpg, nor_gl.jpg, displacement.png, ao.jpg: Poly Haven's marble_cliff_06, _02 and _03 at 4K (CC0). Out comes
# assets/cliffs/cut.rockf (meshes, three levels, collision cells), cut_bake.bin (the small bake) and cut_photo.bin (the photographs).
#
# The owner on the castle lane: "remember that rocks near castle road are most likely cut when the road was made. So it must resemble that. Whereas
# at other mountains it's maybe more rocks not cut". A natural wall (make_scan_cliffs.py) leans, bulges and overhangs. A cutting does not:
#   sheared    blasted and barred down to one steep plane: what stood out of it is gone (SHEAR), what broke off behind it along a joint is missing -
#              the photograph's own blocks and joints, in their own place;
#   drilled    where the rock stayed whole the halves of the holes it was blasted by are left: upright grooves, three feet apart (`drill`);
#   its crest  steps down along the joints, block by block; behind it a ledge runs back into the hill (`Face`), the ground's on top of it;
#   its ends   turn back into the hill, so that one face stands beside the next like the two sides of a joint.
# Two faces a photograph, one of them its mirror image with another crest; src/engine/cliff_assets.h kCut has the same list (tests/test_sea_cliffs.cpp).
# They stand in the axes of the other walls: x along it, y up, z out of it, the wall's plane leaning back 25 degrees; rock_cliffs.cpp road_cut stands
# them steeper.
import os, struct, subprocess, sys
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates
from scipy.spatial import Delaunay
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vary_cliffs import DIR, N0, UP, bc4, ease, noise, normals
Image.MAX_IMAGE_PIXELS = None

# (the photograph, metres of the game it is laid over, metres from its lowest to its highest grey, seed)
PHOTOS = [("marble_cliff_06", 8.6, 0.90, 7), ("marble_cliff_02", 7.6, 0.52, 19), ("marble_cliff_03", 6.8, 0.90, 37)]
# (the piece, which photograph, turned over, seed, how far its crest steps down: a share of its height)
CUT = [("cut_a1", 0, 0, 101, 0.10), ("cut_a2", 0, 1, 131, 0.20), ("cut_b1", 1, 0, 157, 0.12), ("cut_b2", 1, 1, 173, 0.22), ("cut_c1", 2, 0, 211, 0.10), ("cut_c2", 2, 1, 229, 0.18)]
LODS = (26000, 6500, 1300)
S, B, G, MIPS = 2048, 512, 1024, 5      # the photograph's side, the bake's, the grid the faces are measured on, the bake's levels
SHEAR, LEFT = 0.48, 0.07                # what stands out over this share of the relief is sheared off, all but so much of it
FACE, STRETCH = 0.82, 2.9               # the share of the picture that is the face; the rest is the ledge, drawn out so far
LEDGE = np.radians(13.0)                # the ledge climbs so steeply, in the piece's axes (rock_cliffs.cpp stands it up by some 9 degrees more)
STEREO = 0.75                           # (rock_breaker.glsl rk_scan)


def linear(a): return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
def srgb(a): return np.where(a <= 0.0031308, a * 12.92, 1.055 * np.maximum(a, 1e-9) ** (1 / 2.4) - 0.055)
def down(a, n):
    k = a.shape[0] // n; return a[:n * k, :n * k].reshape((n, k, n, k) + a.shape[2:]).mean((1, 3))
def luma(c): return c @ np.array([0.2126, 0.7152, 0.0722])


def photograph(folder, name, side, deep, seed):
    """The photograph laid flat, row 0 its foot: the relief as it is cut (m), its colour round 0.22, its fine normal's two slopes."""
    im = lambda f: np.asarray(Image.open(os.path.join(folder, name, f)))[::-1].astype(np.float64)
    h = im("displacement.png"); h = down(h / (65535.0 if h.max() > 255 else 255.0), S); px = side / S
    n = im("nor_gl.jpg") / 127.5 - 1.0; nz = np.maximum(n[:, :, 2], 0.25); sx, sy = down(-n[:, :, 0] / nz, S), down(-n[:, :, 1] / nz, S)
    slope = lambda a: ((np.roll(a, -1, 1) - np.roll(a, 1, 1)) / (2 * px), (np.roll(a, -1, 0) - np.roll(a, 1, 0)) / (2 * px))
    gx, gy = slope(h); q = (np.abs(sx) < 1) & (np.abs(sy) < 1)
    own = float(np.sqrt((sx[q] ** 2 + sy[q] ** 2).sum() / (gx[q] ** 2 + gy[q] ** 2).sum()))      # (metres from black to white, by the normals)
    fx, fy = sx - own * gx, sy - own * gy                                                         # (what the normals show and the relief does not)
    raw = h.copy(); mid = np.quantile(h, SHEAR); h = (h - mid) * deep
    yy, xx = np.mgrid[0:S, 0:S] * px + 0.5 * px
    h += 0.05 * noise(xx / 2.1, yy / 1.7, seed + 1) * ease(-0.30, -0.10, h)                                # (no wall is flat as a table)
    w = 0.025; over = w * np.logaddexp(0.0, h / w); h = h - (1.0 - LEFT) * over                   # (sheared off, the edge a little rounded)
    whole = ease(-0.05, 0.015, h)                                                                 # (where the plane was reached)
    # the halves of the drilled holes
    rng = np.random.default_rng(seed); g = np.zeros((S, S)); rad = 0.050; x = 0.35 + 0.4 * rng.random()
    while x < side - 0.3:
        lean = 0.02 * (rng.random() - 0.5); dx = (xx - x - lean * yy) / rad; s0 = 0.2 + 2.8 * rng.random(); s1 = s0 + 2.2 + 3.2 * rng.random()
        hole = np.sqrt(np.maximum(1.0 - dx * dx, 0.0)) * ease(s0, s0 + 0.06, yy) * ease(s1, s1 - 0.06, yy) * (rng.random() < 0.85)
        cut = np.maximum(h + 1.1 * rad * hole - 0.015, 0.0) * (hole > 0)                          # (into the plane: rock that broke off deeper has nothing left of it)
        g = np.maximum(g, hole * ease(0.004, 0.022, cut)); h -= cut; x += 0.78 + 0.12 * (rng.random() - 0.5)
    hx, hy = slope(h); keep = 1.0 - 0.60 * g; ex, ey = hx + 1.10 * fx * keep, hy + 1.10 * fy * keep
    # the colour: one brightness, one tint (the place gives the rock's), the wide light and dark mostly evened out
    c = linear(im("diffuse.jpg")[:, :, :3] / 255.0); c = down(c, S); Y = luma(c); my = Y.mean(); tint = c.mean((0, 1)) / my
    wide = gaussian_filter(Y, 0.6 / px, mode="wrap"); c = c / tint ** 0.85 * ((my / wide) ** 0.7)[:, :, None]
    ao = down(im("ao.jpg") / 255.0, S); ao = ao if ao.ndim == 2 else ao[:, :, 0]
    c *= (0.50 + 0.50 * np.clip(ao / np.quantile(ao, 0.7), 0.0, 1.1))[:, :, None]
    k = 0.55 * g[:, :, None]; c = c * (1 - k) + k * 1.12 * c.mean((0, 1)); c *= (1.0 + 0.18 * ease(0.0, 0.45, g) * (1 - ease(0.5, 0.9, g)) - 0.25 * ease(0.7, 1.0, g))[:, :, None]      # (crushed smooth and pale, its back in the shade)
    c *= 0.22 / luma(c).mean()
    print("%s: %.1f m, its relief by the normals %.2f m, laid as %.2f; cut: 5 %% lies %.2f m in, %.0f %% on the plane, %.1f %% drilled" %
          (name, side, own, deep, -np.quantile(h, 0.05), 100 * whole.mean(), 100 * (g > 0.1).mean()), flush=True)
    return dict(side=side, h=h, c=c, e=(ex, ey), ao=ao / np.quantile(ao, 0.8), raw=raw)


class Face:
    """A piece: for every point of the picture (grid n x n, row 0 the foot) where it lies, in metres."""
    def __init__(self, ph, seed, steps, over):
        self.ph, self.seed, self.steps, self.over = ph, seed, steps, over; self.A = ph["side"]; self.W = ph["side"]
    def grid(self, n, relief=True):
        A, W, k = self.A, self.W, self.seed; u = (np.arange(n) + 0.5) / n; x = (u - 0.5) * W; t = u * A; dt = A / n
        rng = np.random.default_rng(k); edges = [-0.5 * W - 1.0]
        while edges[-1] < 0.5 * W + 1.0: edges.append(edges[-1] + 0.7 + 1.7 * rng.random())
        level = rng.random(len(edges)) ** 1.6; fall = np.zeros(n)
        for i, e in enumerate(edges):
            a = ease(e - 0.07, e + 0.07, x); fall = fall * (1 - a) + level[i] * a
        crest = FACE * A * (1.0 - self.steps * fall) - 0.10 * np.abs(noise(x / 0.33, np.full(n, 3.7), k + 2))
        X, T = np.meshgrid(x, t); C = crest[None, :]
        turn = ease(-0.16, 0.34, T - C)                                          # (over the edge)
        full = np.radians(65.0); phi = full + (LEDGE - full) * turn; step = dt * (1.0 + (STRETCH - 1.0) * ease(0.1, 0.6, T - C))
        y = np.cumsum(np.sin(phi) * step, 0) - 0.5 * np.sin(phi) * step; z = -(np.cumsum(np.cos(phi) * step, 0) - 0.5 * np.cos(phi) * step)
        # (the steps of the crest die out behind it: drawn straight back they lay over the whole ledge like planks)
        b = ease(0.10, 0.75, T - C); y, z = [v * (1 - b) + b * gaussian_filter1d(v, 0.6 / dt, axis=1, mode="nearest") for v in (y, z)]
        ny, nz = np.cos(phi), np.sin(phi)
        # broken back at the crest, where there was less rock to hold it; its two ends turned into the hill
        out = -0.20 * ease(1.3, 0.0, C - T) * (1 - turn) * (0.35 + 0.65 * np.clip(0.5 + noise(X / 0.7, T / 0.6, k + 3), 0, 1))
        out = out + b * (0.16 * noise(X / 1.1, T / 0.38, k + 5) + 0.07 * noise(X / 0.37, T / 0.13, k + 6))      # (earth and rubble on it, T drawn out as it is)
        end = 0.5 * W - 0.05 - 0.14 * np.clip(0.5 + 0.8 * noise(T / 0.9, np.sign(X) * 5.0, k + 4), 0, 1)      # (rock_cliffs.cpp kCutFlat: what lies between the two)
        side = np.clip((np.abs(X) - end + 0.56) / 0.56, 0, 1); side = side * side * (1.6 - 0.6 * side); out = out - 2.6 * side
        if relief:
            h = self.ph["h"]; h = h if n == S else down(h, n); out = out + h * (1.0 - 0.5 * turn) * (1.0 - 0.6 * side)
        P = np.stack([X, y + ny * out, z + nz * out], 2)
        if self.over: P = P * np.array([-1.0, 1.0, 1.0])
        self.turn, self.sides = turn, side
        return P


def across(P, over):
    """The normal of a grid of points."""
    a, b = np.gradient(P, axis=1), np.gradient(P, axis=0); n = np.cross(a, b); n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-12); return -n if over else n


def mesh(P, A, want, start=None):
    """A height field over the picture as few triangles as it can: where the plain triangle lies furthest off a point is added, round after round."""
    n = P.shape[0]; grid = np.stack(np.meshgrid(np.arange(n), np.arange(n), indexing="ij"), -1).reshape(-1, 2).astype(np.float64); F = P.reshape(-1, 3)
    if start is None:
        e = np.unique(np.linspace(0, n - 1, 13).astype(int)); pts = [(i, j) for i in e for j in e]
    else: pts = list(start)
    have = set(pts)
    while True:
        q = np.array(pts, np.float64); D = Delaunay(q); tris = len(D.simplices)
        if tris >= 0.985 * want: break
        s = D.find_simplex(grid); ok = s >= 0; T = D.transform[s]; d = grid - T[:, 2]; b = np.einsum("nij,nj->ni", T[:, :2], d); b = np.c_[b, 1 - b.sum(1)]
        idx = D.simplices[s]; at = (q[:, 0] * n + q[:, 1]).astype(int); L = (F[at[idx]] * b[:, :, None]).sum(1); err = np.linalg.norm(L - F, axis=1) * ok
        o = np.lexsort((-err, s)); first = np.r_[True, s[o][1:] != s[o][:-1]]; cand = o[first]; cand = cand[np.argsort(-err[cand])]
        room = max(int(0.5 * (want - tris)), 1); take = min(room, max(len(pts) // 2, 60)); new = 0
        for c in cand[:take]:
            p = (int(c // n), int(c % n))
            if p not in have: have.add(p); pts.append(p); new += 1
        if new == 0: break
    at = (q[:, 0] * n + q[:, 1]).astype(int); t = D.simplices.copy(); a = q[t]
    ar = (a[:, 1, 1] - a[:, 0, 1]) * (a[:, 2, 0] - a[:, 0, 0]) - (a[:, 2, 1] - a[:, 0, 1]) * (a[:, 1, 0] - a[:, 0, 0]); t[ar < 0] = t[ar < 0][:, ::-1]; t = t[np.abs(ar) > 1e-9]
    return F[at], t, np.stack([(q[:, 1] + 0.5) / n, (q[:, 0] + 0.5) / n], 1), pts, float(np.quantile(err, 0.99)) if "err" in dir() else 0.0


def cells(P, size=0.5):
    """The collision cells: solid behind the face and under its ledge."""
    p = P.reshape(-1, 3); lo, hi = p.min(0) - 0.01, p.max(0) + 0.01; n = np.maximum(np.ceil((hi - lo) / size).astype(int), 1); i = ((p[:, 0] - lo[0]) / size).astype(int); j = ((p[:, 1] - lo[1]) / size).astype(int)
    front = np.full((n[1], n[0]), -1e9); np.maximum.at(front, (j, i), p[:, 2]); z = lo[2] + (np.arange(n[2]) + 0.5) * size
    return lo, (z[:, None, None] < front[None]).astype(np.uint8)


def levels(maps):
    """Two channels as BC5, level by level."""
    out = b""
    for _ in range(MIPS):
        a, b = bc4(maps[0]), bc4(maps[1]); out += np.concatenate([a, b], 1).tobytes(); maps = [0.25 * (m[0::2, 0::2] + m[1::2, 0::2] + m[0::2, 1::2] + m[1::2, 1::2]) for m in maps]
    return out


def packed(work, name, rgb, fmt, flag, texpack):
    png = os.path.join(work, name + ".png"); Image.fromarray(np.clip(np.rint(rgb * 255), 0, 255).astype(np.uint8)).save(png)
    r = subprocess.run([texpack, "--max", str(S), flag, "--force", str(fmt), png, png + ".vtex"], capture_output=True, text=True); v = open(png + ".vtex", "rb").read()
    magic, w, h, mips, f = struct.unpack_from("<4s4I", v, 0); assert magic == b"VTX1" and (w, h, f) == (S, S, fmt), (magic, w, h, f, r.stderr)
    block = 8 if fmt == 3 else 16; o = 48; out = b""; kept = 0
    for m in range(mips):
        s = max(S >> m, 1); nb = ((s + 3) // 4) ** 2 * block
        if s >= 4: out += v[o:o + nb]; kept += 1
        o += nb
    assert o == len(v); return out, kept


def main():
    folder, work, texpack = [os.path.abspath(a) for a in sys.argv[1:4]]; os.makedirs(work, exist_ok=True); colour = normal = b""; mips = 0; photos = []
    # (the packer brings every normal to length 1: without its third part a ripple came out as a slope of 45 degrees)
    for i, (name, side, deep, seed) in enumerate(PHOTOS):
        ph = photograph(folder, name, side, deep, seed); photos.append(ph); ex, ey = ph["e"]
        n = np.stack([-ex, -ey, np.ones_like(ex)], 2); n /= np.linalg.norm(n, axis=2, keepdims=True); q = n[:, :, :2] / (1.0 + n[:, :, 2:]) * STEREO
        a, mips = packed(work, "cut%d_colour" % i, srgb(np.clip(ph["c"], 0, 1)), 3, "--srgb", texpack); colour += a
        b, _ = packed(work, "cut%d_normal" % i, np.concatenate([0.5 + 0.5 * q, 0.5 + 0.5 * np.sqrt(1.0 - (q ** 2).sum(2, keepdims=True))], 2), 5, "--linear", texpack); normal += b
    open(os.path.join(DIR, "cut_photo.bin"), "wb").write(b"RKP1" + struct.pack("<5I", S, mips, len(PHOTOS), len(PHOTOS), len(PHOTOS)) + colour + normal)
    blob = bytearray(b"RKF2" + struct.pack("<I", len(CUT))); bake = b""; ranges = []
    for name, which, over, seed, steps in CUT:
        ph = photos[which]; F = Face(ph, seed, steps, over); P = F.grid(G); made = []; start = None
        for want in LODS[::-1]: p, t, uv, start, err = mesh(P, F.A, want, start); made.append((p, t, uv, err))
        blob += struct.pack("<24sI", name.encode("ascii"), 3)
        for p, t, uv, err in made[::-1]:
            t = t[:, ::-1] if over else t; nn = normals(p, t); q = np.concatenate([p, nn, uv], 1).astype("<f4")
            blob += struct.pack("<II6f", len(q), t.size, *q[:, :3].min(0), *q[:, :3].max(0)) + q.tobytes() + t.astype("<u4").tobytes()
        org, K = cells(P); blob += struct.pack("<4f3I", *org, 0.5, K.shape[2], K.shape[1], K.shape[0]) + K.tobytes()
        # the small bake: how the piece's own surface leans (the photograph's fine normal goes with it), what stands out, the sky it sees, the ground on its ledge
        M = F.grid(B, relief=False); nor = across(M, over); nor = np.stack([gaussian_filter(nor[:, :, j], 1.0, mode="nearest") for j in range(3)], 2); nor /= np.linalg.norm(nor, axis=2, keepdims=True)
        turn, side = F.turn, F.sides; h = down(ph["h"], B); px = F.A / B; d = h - gaussian_filter(h, 0.22 / px, mode="wrap"); hr = float(np.clip(np.percentile(np.abs(d), 99), 0.01, 0.5))
        sky = sum(np.clip((gaussian_filter(h, s / px, mode="wrap") - h) / s, 0, 1) for s in (0.08, 0.25, 0.7)); ao = np.clip(1.08 - 0.9 * sky, 0.15, 1.0); ao = ao * (1 - turn) + turn
        u = (np.arange(B) + 0.5) / B * F.A; xx, yy = np.meshgrid(u, u); W = ease(0.72, 1.0, turn) * (1 - side) * np.clip(0.75 + 0.5 * noise(xx / 0.8, yy / 0.5, seed + 9), 0, 1)
        bake += levels([0.5 + 0.5 * nor[:, :, 0], 0.5 + 0.5 * nor[:, :, 2]]) + levels([0.5 + 0.5 * nor[:, :, 1], np.clip(0.5 + 0.5 * d / hr, 0, 1)]) + levels([ao, W]); ranges.append(hr)
        lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
        print("%s: %.1f m wide, %.1f m high, %.1f deep; triangles %s, off by (cm) %s" % (name, hi[0] - lo[0], hi[1], hi[2] - lo[2], [len(m[1]) for m in made[::-1]], ["%.1f" % (100 * m[3]) for m in made[::-1]]), flush=True)
        photos[which].setdefault("seen", []).append((name, *made[-1][:3], over))
    open(os.path.join(DIR, "cut.rockf"), "wb").write(blob)
    old = open(os.path.join(DIR, "scans_bake.bin"), "rb").read(); s0, l0, m0, n0 = struct.unpack_from("<4I", old, 4); per = sum(((s0 >> m) // 4) ** 2 * 16 for m in range(m0))
    assert s0 == B and m0 == MIPS and len(bake) == per * 3 * len(CUT), (s0, m0, len(bake), per)
    open(os.path.join(DIR, "cut_bake.bin"), "wb").write(b"RKB1" + struct.pack("<4I", B, 3 * len(CUT) + 2, MIPS, len(CUT)) + struct.pack("<%df" % len(CUT), *ranges) + bake + old[len(old) - 2 * per:])
    print("cut.rockf %.1f MB, cut_photo.bin %.1f MB" % (len(blob) / 1e6, (len(colour) + len(normal)) / 1e6))
    sheet(os.path.join(work, "sheet.jpg"), photos)


def sheet(path, photos, R=620):
    """Every face from in front in the sun, its photograph on it."""
    sun = np.array([-0.62, 0.52, 0.58]); sun /= np.linalg.norm(sun); pic = [x for ph in photos for x in [(ph, *s) for s in ph["seen"]]]; out = Image.new("RGB", (3 * R, 2 * R), (70, 90, 120))
    for i, (ph, name, p, t, uv, over) in enumerate(pic):
        n = S; ex, ey = ph["e"]; F = Face(ph, *[(c[3], c[4], c[2]) for c in CUT if c[0] == name][0]); M = F.grid(B, relief=True); m = across(F.grid(B, relief=False), over)
        ex, ey = down(ex, B), down(ey, B); tx = np.array([-1.0 if over else 1.0, 0, 0]); v = m - ex[:, :, None] * tx - ey[:, :, None] * np.cross(m, tx) * (-1 if over else 1); v /= np.linalg.norm(v, axis=2, keepdims=True)
        l = np.clip(v @ sun, 0, 1) * 1.5 + 0.35 + 0.25 * v[:, :, 1]; c = down(ph["c"], B) * l[:, :, None] * 1.3
        a = np.radians(9.0); y = M[:, :, 1] * np.cos(a) - M[:, :, 2] * np.sin(a); k = 0.96 * R / 8.8; X = (R / 2 + M[:, :, 0] * k).astype(int); Y = (R - 8 - y * k).astype(int)
        im = np.zeros((R, R, 3)); im[:] = (0.1, 0.16, 0.24)
        for dy in range(2):
            for dx in range(2): im[np.clip(Y + dy, 0, R - 1), np.clip(X + dx, 0, R - 1)] = c
        out.paste(Image.fromarray((np.clip(srgb(np.clip(im, 0, 1)), 0, 1) * 255).astype(np.uint8)), (i // 2 * R, i % 2 * R))
    out.save(path, quality=92)


if __name__ == "__main__": main()

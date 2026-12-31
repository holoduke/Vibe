# THE MOUNTAINS' WALLS (2026-12-31): the photographed cliff walls once more, each in other shapes - for the large faces of the mountains.
#
#   python tools/rocks/vary_cliffs.py [--sheet <picture.png>]        (a minute; numpy, scipy; Pillow for the sheet)
#
# From assets/cliffs/scans.rockf + scans_bake.bin (make_scan_cliffs.py) to vary.rockf + vary_bake.bin beside them. The owner, asking after
# procedural modelling and noise: until then a mountain wore the walls as they were photographed - thirteen rectangles in rows, "a dry stone wall".
# What is done to a wall here, all of it before the game runs (its triangles stay as many):
#   turned over   every other one is its mirror image: another cliff to the eye, and its beds climb the other way;
#   bent          its joints and beds wander sideways (`LATERAL`);
#   ribs, gullies slow noise pushes it out of and into its plane: buttresses, and creases that run down the face (`RIBS`);
#   its outline   ragged: the rock sinks into the hill along an edge of noise, the low parts of it first, so that blocks stand out over the
#                 edge as they do on a real outcrop; no rectangle is left of the piece (`outline`).
# The photograph is the first wall's: a variation takes no picture of its own. Its fine normal was the unbent wall's; how the wall's plane leans at every
# texel now stands in the bake's normal (nobody read that one on a photographed wall), and shaders/rock_breaker.glsl rk_scan leans the fine normal by it.
# VARY's order is that of rock_breaker.glsl kRkVary and src/engine/cliff_assets.h kVary: tests/test_sea_cliffs.cpp compares them.
import os, struct, sys
import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DIR = os.path.join(ROOT, "assets", "cliffs")
TL = np.tan(np.radians(25.0)); N0 = np.array([0.0, np.sin(np.radians(25.0)), np.cos(np.radians(25.0))]); UP = np.array([0.0, N0[2], -N0[1]])
# (its name, which wall, turned over, seed, how strongly ribbed)
VARY = [("vary_l1a", "scan_l1", 1, 11, 1.0), ("vary_l1b", "scan_l1", 0, 23, 1.3), ("vary_l2a", "scan_l2", 1, 31, 1.2), ("vary_l2b", "scan_l2", 0, 47, 0.9),
        ("vary_l3a", "scan_l3", 1, 53, 1.0), ("vary_l3b", "scan_l3", 0, 61, 1.2), ("vary_l4a", "scan_l4", 1, 71, 1.0), ("vary_l4b", "scan_l4", 0, 83, 1.3),
        ("vary_m1a", "scan_m1", 1, 97, 1.0), ("vary_m3a", "scan_m3", 1, 101, 1.0), ("vary_m4a", "scan_m4", 1, 107, 1.0), ("vary_m5a", "scan_m5", 1, 113, 1.0)]
LATERAL, RIBS = 0.055, 0.052      # shares of the wall's width
LIFT = 0.022                      # and it stands out a little more in its middle: two photographs one over the other left a bare band between them


def noise(x, y, seed):
    """Smooth noise, -1 .. 1, a cell a unit."""
    i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64); u, v = x - i, y - j
    u, v = u * u * u * (u * (6 * u - 15) + 10), v * v * v * (v * (6 * v - 15) + 10)
    def h(a, b):
        k = (a * 374761393 + b * 668265263 + seed * 2147483647) & 0xFFFFFFFF; k = ((k ^ (k >> 13)) * 1274126177) & 0xFFFFFFFF
        return ((k ^ (k >> 16)) & 0xFFFFFF) / float(0xFFFFFF) * 2.0 - 1.0
    a, b, c, d = h(i, j), h(i + 1, j), h(i, j + 1), h(i + 1, j + 1); return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v
def ease(a, b, t): t = np.clip((t - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)


class Bend:
    """What becomes of a point of the wall (metres; x along it, y up, z out of it)."""
    def __init__(self, W, L, seed, ribs):
        self.W, self.L, self.seed, self.ribs = W, L, seed, ribs; self.rel = 0.13 * min(W, L * N0[2]) + 0.6; self.sink = 1.3 + 0.03 * W
        r = np.random.default_rng(seed); self.a, self.b = (0.47 + 0.03 * r.random()) * W, (0.47 + 0.03 * r.random()) * L; self.lean = 0.35 * (r.random() - 0.5)
    def push(self, x, s):
        """How far the plane is pushed out there: broad ribs down the face, a crease between two here and there, and smaller swells."""
        W, k = self.W, self.seed; q = x + self.lean * (s - 0.5 * self.L) + 0.10 * W * noise(x / (0.5 * W), s / (0.4 * W), k + 1)
        rib = noise(q / (0.30 * W), s / (1.1 * W) + 0.37, k + 2)
        cut = 1.0 - ease(0.0, 0.30, np.abs(noise(q / (0.42 * W) + 5.1, s / (1.6 * W), k + 3)))
        return RIBS * W * self.ribs * (rib + 0.45 * noise(x / (0.13 * W), s / (0.17 * W), k + 4) - 0.50 * cut)
    def outline(self, x, s, h):
        """1 on the wall, 0 past its edge; h: how far the rock stands out there (m)."""
        W, k = self.W, self.seed; t = s - 0.5 * self.L
        e = (np.abs(x / self.a) ** 2.6 + np.abs(t / self.b) ** 2.6) ** (1 / 2.6)
        e = e + 0.17 * noise(x / (0.21 * W), s / (0.21 * W), k + 5) + 0.08 * noise(x / (0.08 * W), s / (0.08 * W), k + 6) - 0.16 * (np.clip(h / self.rel, -0.5, 1.8) - 0.6)
        return 1.0 - ease(0.72, 1.0, e)
    def __call__(self, p):
        W, k = self.W, self.seed; x, s, h = p[:, 0], p @ UP, p @ N0
        front = ease(-2.2 * self.sink, -0.6 * self.sink, h)                       # (the block behind stays in the hill as it was)
        m = self.outline(x, s, h); d = self.push(x, s)
        lx = LATERAL * W * noise(x / (0.45 * W) + 3.3, s / (0.36 * W), k + 7); ls = 0.6 * LATERAL * W * noise(x / (0.34 * W), s / (0.5 * W) + 7.7, k + 8)
        out = ((d + LIFT * W) * m - (1.0 - m) * (np.maximum(h, 0.0) + self.sink)) * front
        inside = ease(1.0, 0.8, np.maximum(np.abs(x) / (0.5 * W), np.abs(s / self.L - 0.5) * 2.0))      # (nothing leaves the box)
        return p + np.outer(out, N0) + np.outer(lx * inside, [1.0, 0.0, 0.0]) + np.outer(ls * inside, UP)
    def plane(self, p):
        """The normal of the bent plane at the wall's points: what the fine normal leans by."""
        x, s, h, e = p[:, 0], p @ UP, p @ N0, 0.05
        def f(x, s): m = self.outline(x, s, h); return (self.push(x, s) + LIFT * self.W) * m - (1.0 - m) * (np.maximum(h, 0.0) + self.sink)
        gx, gs = (f(x + e, s) - f(x - e, s)) / (2 * e), (f(x, s + e) - f(x, s - e)) / (2 * e); q = np.maximum(np.hypot(gx, gs) / 1.2, 1.0)
        n = N0[None] - np.outer(gx / q, [1.0, 0.0, 0.0]) - np.outer(gs / q, UP); return n / np.linalg.norm(n, axis=1, keepdims=True)


def read_kit(path):
    b = open(path, "rb").read(); assert b[:4] == b"RKF2"; n, = struct.unpack_from("<I", b, 4); o = 8; K = []
    for _ in range(n):
        name, l = struct.unpack_from("<24sI", b, o); o += 28; P = dict(name=name.rstrip(b"\0").decode(), lod=[])
        for _ in range(l):
            nv, ni = struct.unpack_from("<II", b, o); o += 32
            v = np.frombuffer(b, np.float32, nv * 8, o).reshape(nv, 8).astype(np.float64); o += nv * 32
            P["lod"].append((v, np.frombuffer(b, np.uint32, ni, o).reshape(-1, 3).astype(np.int64))); o += ni * 4
        g = struct.unpack_from("<4f3I", b, o); o += 28 + g[4] * g[5] * g[6]; P["cell"] = g[3]; K.append(P)
    assert o == len(b); return K


def normals(p, t):
    """A normal a vertex, those in one place (on both sides of a seam of the picture) the same."""
    _, w = np.unique(np.round(p, 4), axis=0, return_inverse=True); w = w.ravel(); c = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    n = np.zeros((w.max() + 1, 3))
    for j in range(3): np.add.at(n, w[t[:, j]], c)
    k = np.linalg.norm(n, axis=1, keepdims=True); n = np.where(k > 1e-9, n / np.maximum(k, 1e-12), N0)      # (where only triangles without a surface meet: out of the wall)
    return n[w]


def solid(p, t, cell):
    """The collision grid: which cells' middles lie inside, by how often a line along z crosses the skin before them."""
    lo, hi = p.min(0) - 0.01, p.max(0) + 0.01; n = np.maximum(np.ceil((hi - lo) / cell).astype(int), 1); G = np.zeros((n[2], n[1], n[0]), np.uint8)
    X, Y, Z = [lo[k] + (np.arange(n[k]) + 0.5) * cell for k in range(3)]; X = X + 1.7e-4; Y = Y + 2.3e-4; hit = [[[] for _ in X] for _ in Y]
    for a, b, c in p[t]:
        i0, i1 = np.searchsorted(X, min(a[0], b[0], c[0])), np.searchsorted(X, max(a[0], b[0], c[0])); j0, j1 = np.searchsorted(Y, min(a[1], b[1], c[1])), np.searchsorted(Y, max(a[1], b[1], c[1]))
        D = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if D == 0.0: continue
        for j in range(j0, j1):
            for i in range(i0, i1):
                u = ((X[i] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (Y[j] - a[1])) / D; v = ((b[0] - a[0]) * (Y[j] - a[1]) - (X[i] - a[0]) * (b[1] - a[1])) / D
                if u >= 0 and v >= 0 and u + v <= 1: hit[j][i].append(a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2]))
    for j in range(len(Y)):
        for i in range(len(X)):
            if hit[j][i]: G[:, j, i] = np.searchsorted(np.sort(hit[j][i]), Z) & 1
    return lo, G


def texels(v, t, S):
    """Where on the wall every texel of its picture lies (metres), and which are its own."""
    P = np.zeros((S, S, 3)); own = np.zeros((S, S), bool); uv = v[:, 6:8] * S - 0.5
    for q in t:
        a, b, c = uv[q]; x0, y0 = np.maximum(np.floor(uv[q].min(0)).astype(int), 0); x1, y1 = np.minimum(np.ceil(uv[q].max(0)).astype(int), S - 1)
        D = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(D) < 1e-12 or x1 < x0 or y1 < y0: continue
        gy, gx = np.mgrid[y0:y1 + 1, x0:x1 + 1]; u = ((gx - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (gy - a[1])) / D; w = ((b[0] - a[0]) * (gy - a[1]) - (gx - a[0]) * (b[1] - a[1])) / D
        k = (u >= -0.02) & (w >= -0.02) & (u + w <= 1.02); P[gy[k], gx[k]] = v[q[0], :3] + u[k][:, None] * (v[q[1], :3] - v[q[0], :3]) + w[k][:, None] * (v[q[2], :3] - v[q[0], :3]); own[gy[k], gx[k]] = True
    return P, own


def bc4(ch):
    """One channel 0 .. 1 as blocks of 8 bytes."""
    S = ch.shape[0]; b = np.clip(np.rint(ch * 255), 0, 255).astype(np.int64).reshape(S // 4, 4, S // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16); hi, lo = b.max(1), b.min(1)
    pal = np.stack([hi, lo] + [((7 - i) * hi + i * lo) // 7 for i in range(1, 7)], 1); k = np.abs(b[:, :, None] - pal[:, None, :]).argmin(2); k[hi == lo] = 0
    bits = (k.astype(np.uint64) << (3 * np.arange(16, dtype=np.uint64))[None]).sum(1, dtype=np.uint64); out = np.zeros((len(b), 8), np.uint8); out[:, 0] = hi; out[:, 1] = lo
    for i in range(6): out[:, 2 + i] = (bits >> np.uint64(8 * i)) & np.uint64(255)
    return out


def main():
    kit = {P["name"]: P for P in read_kit(os.path.join(DIR, "scans.rockf"))}; order = list(kit)
    raw = open(os.path.join(DIR, "scans_bake.bin"), "rb").read(); S, layers, mips, n = struct.unpack_from("<4I", raw, 4); ranges = struct.unpack_from("<%df" % n, raw, 20)
    per = sum(((S >> m) // 4) ** 2 * 16 for m in range(mips)); layer = lambda l: raw[20 + 4 * n + per * l:20 + 4 * n + per * (l + 1)]
    blob = bytearray(b"RKF2" + struct.pack("<I", len(VARY))); bake = bytearray(); hr = []; shown = []; where = {}
    for name, base, over, seed, ribs in VARY:
        P = kit[base]; v0, t0 = P["lod"][0]; lo, hi = v0[:, :3].min(0), v0[:, :3].max(0); W, L = hi[0] - lo[0], hi[1] / N0[2]; side = np.array([-1.0 if over else 1.0, 1.0, 1.0])
        B = Bend(W, L, seed, ribs); blob += struct.pack("<24sI", name.encode("ascii"), 3)
        for i, (v, t) in enumerate(P["lod"]):
            p = B(v[:, :3] * side); t = t[:, ::-1] if over else t; q = np.concatenate([p, normals(p, t), v[:, 6:8]], 1)
            blob += struct.pack("<II6f", len(q), t.size, *p.min(0), *p.max(0)) + q.astype("<f4").tobytes() + t.astype("<u4").tobytes()
            if i == 0: shown.append((name, p, t))
            if i == 1: org, G = solid(p, t, P["cell"])
        blob += struct.pack("<4f3I", *org, P["cell"], G.shape[2], G.shape[1], G.shape[0]) + G.tobytes()
        if base not in where: where[base] = texels(v0, t0, S)
        X, own = where[base]; nor = np.tile(N0, (S, S, 1)); nor[own] = B.plane(X[own] * side); k = order.index(base); old = np.frombuffer(layer(3 * k + 1), np.uint8).reshape(-1, 16); o = 0
        first, second = bytearray(), bytearray()
        for m in range(mips):
            c = [bc4(0.5 + 0.5 * nor[:, :, j]) for j in range(3)]; b = len(c[0]); first += np.concatenate([c[0], c[2]], 1).tobytes(); second += np.concatenate([c[1], old[o:o + b, 8:]], 1).tobytes(); o += b
            nor = 0.25 * (nor[0::2, 0::2] + nor[1::2, 0::2] + nor[0::2, 1::2] + nor[1::2, 1::2]); nor /= np.linalg.norm(nor, axis=2, keepdims=True)
        assert len(first) == len(second) == per; bake += first + second + layer(3 * k + 2); hr.append(ranges[k])
        print("%s: %.1f x %.1f m, %.0f %% of it solid ground's" % (name, W, L, 100 * (G.sum() / G.size)), flush=True)
    open(os.path.join(DIR, "vary.rockf"), "wb").write(blob)
    open(os.path.join(DIR, "vary_bake.bin"), "wb").write(b"RKB1" + struct.pack("<4I", S, 3 * len(VARY) + 2, mips, len(VARY)) + struct.pack("<%df" % len(hr), *hr) + bake + layer(layers - 2) + layer(layers - 1))
    print("vary.rockf %.1f MB, vary_bake.bin %.1f MB" % (len(blob) / 1e6, len(bake) / 1e6))
    if "--sheet" in sys.argv: sheet(sys.argv[sys.argv.index("--sheet") + 1], [(b, kit[b]["lod"][0][0][:, :3], kit[b]["lod"][0][1]) for b in ("scan_l1", "scan_l2", "scan_l3", "scan_l4")] + shown)


def sheet(path, pieces, R=460):
    """Every wall from the front, lit from the side; what lies behind its plane (in the hill) dark."""
    from PIL import Image, ImageDraw
    cols = 4; out = Image.new("RGB", (cols * R, (len(pieces) + cols - 1) // cols * R)); sun = np.array([-0.62, 0.55, 0.56])
    for i, (name, p, t) in enumerate(pieces):
        s = 0.94 * R / 36.0; x, y, h = R / 2 + p[:, 0] * s, R * 0.97 - (p @ UP) * s, p @ N0; n = normals(p, t); Z = np.full((R, R), -1e9); C = np.zeros((R, R, 3))
        f = n[t].mean(1) @ N0 > 0; q = t[f]; k = np.argsort(h[q].mean(1)); im = Image.new("RGB", (R, R), (60, 72, 50)); d = ImageDraw.Draw(im); l = np.clip(n[q].mean(1) @ sun, 0, 1); hq = h[q].mean(1)
        for j in k:
            if hq[j] < 0: continue
            g = int(40 + 205 * l[j]); a, b, c = q[j]; d.polygon([(x[a], y[a]), (x[b], y[b]), (x[c], y[c])], fill=(g, g, int(g * .97)))
        ImageDraw.Draw(im).text((8, 6), name, fill=(255, 220, 120)); out.paste(im, (i % cols * R, i // cols * R))
    out.save(path)


if __name__ == "__main__": main()

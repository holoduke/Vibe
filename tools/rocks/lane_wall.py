# THE LOW DRY-STONE WALL BESIDE A NARROW ROAD (2027-01-01), laid from a photograph of one.
#
#   python tools/rocks/lane_wall.py <photograph's folder> [<a sheet to look at>.jpg]        (a minute; numpy, scipy, Pillow)
#
# <folder>/diff.png, nor_gl.png, disp.png, ao.png: Poly Haven's "stone_wall" at 4K (CC0), 2 m x 2 m. Out comes
#   assets/terrain_pbr/lane_wall/lane_wall_2K-JPG_Color.jpg, _NormalGL.jpg    8 m of wall, 2 m high: two rows of 4 m (slot kTexLaneWall)
#   assets/terrain_pbr/lane_wall/lane_wall.bin                                what stands out of it, as triangles; and the cap stones
# which vk_engine/places/lane_edge.cpp lays along the road.
#
# The owner on the castle road's walls: "I don't like them a lot. Can we make better ones. Like photorealistic ones". They were blocks a program had rounded.
#   the face      pieces of the photograph side by side, each from another place of it: the seam between two runs where it costs least - down the
#                 joints, round the stones, never through one - so that no stone is cut and the same one hardly comes back in sight of itself: a wall is a third of the picture's height, and the game begins each length elsewhere;
#   its relief    the photograph's measured depth, in triangles where it bends most; the fine rest is in the normals;
#   the cap       single stones out of the same photograph, by their own outlines, laid across the top as a waller lays them. Their sides are
#                 the middle of the same stone again.
import os, struct, sys
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, gaussian_filter1d, grey_closing, label, binary_fill_holes, distance_transform_edt, find_objects, map_coordinates, maximum_filter, median_filter, watershed_ift
from scipy.spatial import Delaunay
Image.MAX_IMAGE_PIXELS = None
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "..", "..", "assets", "terrain_pbr", "lane_wall")

PX = 512                     # pixels a metre
SIDE, ROW, ROWS = 1024, 2048, 2      # the photograph (2 m), a row (4 m)
DEEP = 0.115                 # m from its lowest to its highest grey
BRIGHT, TINT = 0.205, np.array([1.09, 1.00, 0.84])      # the stone's mean (linear) and its tone
TRIS = 2000                  # a row's triangles: 8 square metres
CAPS, RIM = 14, 14

def linear(a): return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
def srgb(a): return np.where(a <= 0.0031308, a * 12.92, 1.055 * np.maximum(a, 1e-9) ** (1 / 2.4) - 0.055)
def down(a, n):
    k = a.shape[0] // n; return a[:n * k, :n * k].reshape((n, k, n, k) + a.shape[2:]).mean((1, 3))
def luma(c): return c @ np.array([0.2126, 0.7152, 0.0722])


def photograph(folder):
    """Colour (linear), relief (0..1), normal (x right, y up), all SIDE x SIDE, row 0 on top; it repeats both ways."""
    im = lambda f: np.asarray(Image.open(os.path.join(folder, f))).astype(np.float64)
    h = im("disp.png"); h = h if h.ndim == 2 else h[..., 0]; h = down(h / (65535.0 if h.max() > 255 else 255.0), SIDE)
    n = im("nor_gl.png")[..., :3]; n = down(n / (65535.0 if n.max() > 255 else 255.0) * 2 - 1, SIDE)
    c = im("diff.png")[..., :3]; c = down(linear(c / (65535.0 if c.max() > 255 else 255.0)), SIDE)
    ao = im("ao.png"); ao = ao if ao.ndim == 2 else ao[..., 0]; ao = down(ao / (65535.0 if ao.max() > 255 else 255.0), SIDE)
    Y = luma(c); wide = gaussian_filter(Y, 0.35 * PX, mode="wrap"); c = c * ((Y.mean() / wide) ** 0.6)[..., None]      # (no lighter and darker parts of the photograph)
    g = luma(c)[..., None]; c = g + 0.72 * (c - g)                                                                     # (a greyer stone than the photograph's)
    lo = ease(0.62, 0.30, h)                                                                                       # (the joints: dark, they are deep and empty)
    c = c * (0.42 + 0.58 * np.clip(ao / np.quantile(ao, 0.75), 0, 1.1))[..., None] * (1 - 0.55 * lo)[..., None]
    c = c / c.reshape(-1, 3).mean(0) * BRIGHT * (TINT / luma(TINT)) * 0.5 + c * (BRIGHT / luma(c).mean()) * 0.5
    return c, h, n


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def piece(ph, ou, ov, mirror, w):
    """w columns of the photograph from column ou on, its rows turned by ov."""
    c, h, n = ph; j = (ou + np.arange(w)) % SIDE
    if mirror: j = (ou - np.arange(w)) % SIDE
    i = (ov + np.arange(SIDE)) % SIDE; c, h, n = c[i][:, j], h[i][:, j], n[i][:, j]
    if mirror: n = n * np.array([-1.0, 1, 1])
    return c, h, n


def seam(ha, hb, ca, cb):
    """Where to go over from a to b, a column for every row: through what lies deep in both (the joints), and the last row meets the first."""
    cost = np.maximum(ha, hb) ** 3 * 2.2 + 1.5 * np.abs(ha - hb) + 0.8 * np.abs(luma(ca) - luma(cb)); cost = gaussian_filter1d(cost, 1.0, axis=1); H, W = cost.shape; R = 9
    def run(first):
        d = np.zeros((H, W)); d[0] = cost[0] if first is None else np.where(np.arange(W) == first, 0, 1e6); back = np.zeros((H, W), int); inf = np.full(R, 1e6)
        for y in range(1, H):
            p = np.concatenate([inf, d[y - 1], inf]); q = np.stack([p[R + k:R + k + W] + 0.02 * abs(k) for k in range(-R, R + 1)]); b = q.argmin(0); back[y] = b - R; d[y] = q[b, np.arange(W)] + cost[y]
        x = int(d[-1].argmin() if first is None else np.clip(first, 0, W - 1)); total = d[-1][x]; path = [x]
        for y in range(H - 1, 0, -1): x = int(np.clip(x + back[y][x], 0, W - 1)); path.append(x)
        return np.array(path[::-1]), total
    p, _ = run(None); return run(int(p[H // 2]))


def ends(ph, ou, ov, w):
    """What every row begins and ends with, w columns either side of the line where two rows meet. It comes back after one metre down, not two:
    a wall may begin at either half of a row, whatever stands beside it."""
    over = int(0.30 * PX); H = SIDE // 2; a = [k[:H + over] for k in piece(ph, ou, ov, False, 2 * w)]; turn = [np.swapaxes(k, 0, 1) for k in a]
    row = [k[:, H:H + over].copy() for k in turn]; lay(row, [k[:, :over] for k in turn], 0, over)      # (from the lines after the first metre over into the first lines)
    one = [np.concatenate([np.swapaxes(b, 0, 1), k[over:H]]) for b, k in zip(row, a)]; return [np.concatenate([k, k]) for k in one]


def strip(ph, rng, E):
    """A row: pieces side by side between the two halves of `ends`."""
    over = int(0.50 * PX); row = [np.zeros((SIDE, ROW + over, 3)), np.zeros((SIDE, ROW + over)), np.zeros((SIDE, ROW + over, 3))]
    half = int(0.34 * PX); mid = E[1].shape[1] // 2
    for k in range(3): row[k][:, :half + over] = E[k][:, mid:mid + half + over]
    x = half; seams = []
    while x < ROW - half:
        left = ROW - half - x; w = int(PX * (0.55 + 0.55 * rng.random())); w = left if left < 1.35 * w else w; best = None
        for _ in range(140):
            o = (int(rng.integers(SIDE)), int(rng.integers(SIDE)), bool(rng.integers(2))); q = piece(ph, *o, w + over)
            p, t = seam(row[1][::4, x:x + over:4], q[1][::4, :over:4], row[0][::4, x:x + over:4], q[0][::4, :over:4])
            if best is None or t < best[0]: best = (t, o)
        lay(row, piece(ph, *best[1], w + over), x, over); seams.append(best[0]); x += w
    lay(row, [k[:, mid - half:mid + over] for k in E], ROW - half, half - 16)      # (over into the other half before the row's end)
    return [a[:, :ROW] for a in row], seams


def lay(row, q, x, over):
    p, _ = seam(row[1][:, x:x + over], q[1][:, :over], row[0][:, x:x + over], q[0][:, :over])
    d = np.arange(q[1].shape[1])[None, :] - p[:, None]; a = ease(-2.5, 2.5, d.astype(float)); w = min(q[1].shape[1], row[1].shape[1] - x)
    for k in range(3):
        A = a[..., None] if k != 1 else a; row[k][:, x:x + w] = (row[k][:, x:x + w] * (1 - A[:, :w]) + q[k][:, :w] * A[:, :w])
    joint = np.exp(-(d / 5.0) ** 2); h = row[1][:, x:x + w]; cut = joint[:, :w] * ease(0.45, 0.75, h); row[1][:, x:x + w] = h - 0.20 * cut; row[0][:, x:x + w] *= (1 - 0.50 * cut)[..., None]


def mesh(z, want):
    """z (m) on the grid of a row as few triangles as it can: -> x (m from its left), y (m from its top), z; its four edges have the same points in every row."""
    H, W = z.shape; grid = np.stack(np.meshgrid(np.arange(H), np.arange(W), indexing="ij"), -1).reshape(-1, 2).astype(np.float64); F = z.reshape(-1)
    ex, ey = np.linspace(0, W - 1, 65).round().astype(int), np.linspace(0, H - 1, 33).round().astype(int)
    edge = [(0, x) for x in ex] + [(H - 1, x) for x in ex] + [(y, 0) for y in ey] + [(y, W - 1) for y in ey]
    inner = [(y, x) for y in ey[2:-2:2] for x in ex[2:-2:2]]; pts = list(dict.fromkeys(edge + inner)); have = set(pts)
    lock = np.zeros((H, W), bool); m = 10; lock[:m] = lock[-m:] = True; lock[:, :m] = lock[:, -m:] = True; lock = lock.reshape(-1)
    while True:
        q = np.array(pts, np.float64); D = Delaunay(q)
        s = D.find_simplex(grid); T = D.transform[s]; d = grid - T[:, 2]; b = np.einsum("nij,nj->ni", T[:, :2], d); b = np.c_[b, 1 - b.sum(1)]
        at = (q[:, 0] * W + q[:, 1]).astype(int); err = np.abs((F[at[D.simplices[s]]] * b).sum(1) - F) * (s >= 0) * ~lock
        if len(D.simplices) >= want: break
        o = np.lexsort((-err, s)); first = np.r_[True, s[o][1:] != s[o][:-1]]; cand = o[first]; cand = cand[np.argsort(-err[cand])]; new = 0
        for c in cand[:min(max(int(0.5 * (want - len(D.simplices))), 1), max(len(pts) // 2, 60))]:
            p = (int(c // W), int(c % W))
            if p not in have: have.add(p); pts.append(p); new += 1
        if not new: break
    t = D.simplices; a = q[t]; ar = np.abs((a[:, 1, 1] - a[:, 0, 1]) * (a[:, 2, 0] - a[:, 0, 0]) - (a[:, 2, 1] - a[:, 0, 1]) * (a[:, 1, 0] - a[:, 0, 0]))
    return q, t[ar > 1e-6], float(np.quantile(err, 0.95))


def caps(h, rows_h, count):
    """Whole stones of the wall, each by its outline: (row, middle x, y, and how far its edge lies in RIM directions), in pixels."""
    found = []
    for r, a in enumerate(rows_h):
        b = gaussian_filter(a, 1.0, mode="wrap"); b = grey_closing(b, size=(41, 41), mode="wrap") - b      # (how deep it lies between what stands round it: the joints)
        # (from every stone's middle outward until two meet: a joint that is shallow somewhere would else join them)
        m = (b < 0.05) & (a > 0.55); d = gaussian_filter(distance_transform_edt(m), 5.0); top = (d == maximum_filter(d, size=61)) & (d > 0.045 * PX); M, n = label(top)
        M = M.astype(np.int32); M[~m] = -1; L = watershed_ift(np.clip(255 - d / d.max() * 255, 0, 255).astype(np.uint8), M); L[L < 0] = 0
        for k, s in enumerate(find_objects(L)):
            o = binary_fill_holes(L[s] == k + 1); area = o.sum() / PX ** 2; hh, ww = np.array(o.shape) / PX
            if not 0.03 < area < 0.16 or s[0].start < 4 or s[1].start < 4 or s[0].stop > SIDE - 4 or s[1].stop > ROW - 4 or max(hh, ww) > 2.3 * min(hh, ww): continue
            yy, xx = np.nonzero(o); cy, cx = yy.mean(), xx.mean(); rad = []
            for i in range(RIM):
                t = 2 * np.pi * i / RIM; d = np.arange(0, 0.5 * PX); py, px = (cy - d * np.sin(t)).round().astype(int), (cx + d * np.cos(t)).round().astype(int)
                ok = (py >= 0) & (px >= 0) & (py < o.shape[0]) & (px < o.shape[1]); ins = np.zeros(len(d), bool); ins[ok] = o[py[ok], px[ok]]
                rad.append(float(d[ins].max()) + 3.0 if ins.any() else 0.0)
            rad = np.array(rad); rad = np.minimum(rad, 1.12 * median_filter(rad, 5, mode="wrap")); rad = gaussian_filter1d(rad, 0.5, mode="wrap")
            # (one stone: nothing deep within its outline, and nearly all of the outline its own)
            g = np.mgrid[0:o.shape[0], 0:o.shape[1]]; dy, dx = cy - g[0], g[1] - cx; t = np.arctan2(dy, dx) / (2 * np.pi) * RIM % RIM; i0 = t.astype(int) % RIM; f = t - t.astype(int)
            lim = rad[i0] * (1 - f) + rad[(i0 + 1) % RIM] * f; ins = np.hypot(dy, dx) < 0.90 * lim; deep = float((b[s][ins] > 0.05).mean()); own = float(o[ins].mean())
            if rad.min() < 0.07 * PX or own < 0.94 or deep > 0.035: continue
            found.append((min(area, 0.09) ** 0.5 * (1 - 8 * deep), r, s[1].start + cx, s[0].start + cy, rad))
    found.sort(key=lambda f: -f[0]); return [f[1:] for f in found[:count]]


def main():
    ph = photograph(sys.argv[1]); rng = np.random.default_rng(11); os.makedirs(OUT, exist_ok=True); rows = []
    E = ends(ph, 250, 300, int(0.90 * PX))
    for r in range(ROWS): s, t = strip(ph, rng, E); rows.append(s); print("row %d: %d seams, the dearest %.2f a pixel" % (r, len(t), max(t) / (SIDE / 4)), flush=True)
    c = np.concatenate([r[0] for r in rows]); n = np.concatenate([r[2] for r in rows]); n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6)
    save = lambda f, a, q: Image.fromarray(np.clip(np.rint(a * 255), 0, 255).astype(np.uint8)).save(os.path.join(OUT, f), quality=q, subsampling=0)
    save("lane_wall_2K-JPG_Color.jpg", srgb(np.clip(c, 0, 1)), 91); save("lane_wall_2K-JPG_NormalGL.jpg", 0.5 + 0.5 * n, 93)
    blob = bytearray(b"LWL1" + struct.pack("<3I", ROWS, CAPS, 0)); mid = float(np.median(ph[1]))
    for r, (_, h, _) in enumerate(rows):
        # (the same at its left end and its right, and at the foot and the top: a row follows a row, and the picture itself below)
        z = gaussian_filter(h, 1.5, mode="wrap"); z = (z - mid) * DEEP; q, t, err = mesh(z, TRIS); iy, ix = q[:, 0].astype(int), q[:, 1].astype(int); zz = z[iy, ix].copy()
        for a, b in (((ix == 0), (ix == ROW - 1)), ((iy == 0), (iy == SIDE - 1))):
            A, B = np.nonzero(a)[0], np.nonzero(b)[0]; key = iy if a[ix == 0].all() and (ix[A] == 0).all() and len(A) < 40 else ix; A, B = A[np.argsort(key[A])], B[np.argsort(key[B])]; zz[A] = zz[B] = 0.5 * (zz[A] + zz[B])
        x, y = ix / (ROW - 1) * ROW / PX, iy / (SIDE - 1) * SIDE / PX; rung = np.rint(y * 16).astype(int); side = (ix == 0) | (ix == ROW - 1)
        if r == 0: left = {int(k) % 16: v for k, v in zip(rung[ix == 0], zz[ix == 0])}
        for k in np.nonzero(side)[0]: zz[k] = left[int(rung[k]) % 16]; y[k] = rung[k] / 16.0      # (every row's, and every metre's)
        a = np.stack([x, y], 1)[t]; ar = (a[:, 1, 0] - a[:, 0, 0]) * (a[:, 2, 1] - a[:, 0, 1]) - (a[:, 1, 1] - a[:, 0, 1]) * (a[:, 2, 0] - a[:, 0, 0]); t = t.copy(); t[ar > 0] = t[ar > 0][:, ::-1]      # (round to the left as seen from before it, y down)
        v = np.stack([x, y, zz, (ix + 0.5) / ROW, (r * SIDE + iy + 0.5) / (ROWS * SIDE)], 1).astype("<f4")
        blob += struct.pack("<2I", len(v), t.size) + v.tobytes() + t.astype("<u4").tobytes(); print("row %d: %d triangles, 95 %% within %.1f mm" % (r, len(t), 1000 * err), flush=True)
    C = caps(ph[1], [r[1] for r in rows], CAPS); assert len(C) == CAPS, len(C)
    for r, cx, cy, rad in C:
        h = gaussian_filter(rows[r][1], 2.0, mode="wrap"); top = float(np.quantile(h[int(cy - 0.5 * rad.min()):int(cy + 0.5 * rad.min()), int(cx - 0.5 * rad.min()):int(cx + 0.5 * rad.min())], 0.7)); V, T = [], []
        # rings: the middle, two on its face, and its worn edge
        ring = [(0.50, 0.50, None, 0.03), (0.87, 0.87, None, 0.22), (1.0, 1.0, 0.20, 0.85)]; sc = 1.0 / PX
        at = lambda px, py: float(map_coordinates(h, [[py], [px]], order=1, mode="wrap")[0]) - top
        V.append((0, 0, at(cx, cy) * DEEP, 0, 0, 1, (cx + 0.5) / ROW, (r * SIDE + cy + 0.5) / (ROWS * SIDE)))
        for f, pf, deep, tilt in ring:
            for i in range(RIM):
                t = 2 * np.pi * i / RIM; ux, uy = np.cos(t), np.sin(t); px, py = cx + pf * rad[i] * ux, cy - pf * rad[i] * uy
                # (x right, y up in the picture, z out of it: the stone lies on its back; deep: a share of its thickness, which the game knows)
                z = at(px, py) * DEEP if deep is None else -10.0 * deep * (0.6 + 0.9 * ((i * 7 + r * 5 + int(cx)) % 11) / 10.0); n = np.array([np.sin(min(tilt, 1.45)) * ux, np.sin(min(tilt, 1.45)) * uy, np.cos(min(tilt, 1.45))])
                V.append((f * rad[i] * ux * sc, f * rad[i] * uy * sc, z, *n, (px + 0.5) / ROW, (r * SIDE + py + 0.5) / (ROWS * SIDE)))
        for i in range(RIM):
            j = (i + 1) % RIM; T.append((0, 1 + i, 1 + j))
            for k in range(len(ring) - 1): a, b = 1 + RIM * k + i, 1 + RIM * k + j; T += [(a, a + RIM, b + RIM), (a, b + RIM, b)]
        # its side: the middle of its own face, to and fro as it goes round - upright, as large as on the face, and no joint in it
        w = 0.62 * rad.min(); turn = max(1, round(2 * w / (2 * np.pi * rad.mean() / RIM))); tall = min(0.16 * PX, 2 * w); first = len(V); rim = len(V) - RIM
        for i in range(RIM + 1):
            e = V[rim + i % RIM]; t = 2 * np.pi * i / RIM; k = i % (2 * turn); px = cx - w + 2 * w * (k / turn if k <= turn else 2 - k / turn)
            for foot in (0, 1):
                py = cy + tall * (foot - 0.5); n = np.array([np.cos(t), np.sin(t), 0.15]) / np.hypot(1, 0.15)
                V.append((e[0] * (1 - 0.03 * foot), e[1] * (1 - 0.03 * foot), -10.0 if foot else e[2], *n, (px + 0.5) / ROW, (r * SIDE + py + 0.5) / (ROWS * SIDE)))
            if i < RIM: a = first + 2 * i; T += [(a, a + 1, a + 3), (a, a + 3, a + 2)]
        V = np.array(V, "<f4"); T = np.array(T, "<u4"); blob += struct.pack("<2I", len(V), T.size) + V.tobytes() + T.tobytes()
        print("cap: %.2f x %.2f m, %d triangles" % (np.ptp(V[:, 0]), np.ptp(V[:, 1]), len(T)))
    open(os.path.join(OUT, "lane_wall.bin"), "wb").write(blob); print("lane_wall.bin %.0f KB" % (len(blob) / 1e3))
    if len(sys.argv) > 2:
        h = np.concatenate([r[1] for r in rows]); im = srgb(np.clip(c * 1.5, 0, 1)); im = np.concatenate([im, np.repeat(np.clip(h, 0, 1)[..., None], 3, 2)])
        im = Image.fromarray((im * 255).astype(np.uint8)); from PIL import ImageDraw; d = ImageDraw.Draw(im)
        for r, cx, cy, rad in C: d.polygon([(cx + rad[i] * np.cos(2 * np.pi * i / RIM), r * SIDE + cy - rad[i] * np.sin(2 * np.pi * i / RIM)) for i in range(RIM)], outline=(255, 40, 40))
        im.crop((0, 0, ROW, 2 * SIDE)).save(sys.argv[2], quality=88)


if __name__ == "__main__": main()

# THE CLIFF WALLS FROM REAL CLIFFS (2026-12-28), first half: photographed cliffs cut, scaled and laid together into wall pieces.
#
#   python tools/rocks/scan_cliffs_compose.py <scans folder> <work folder> [piece ...]
#   blender -b --python tools/rocks/make_scan_cliffs.py -- <scans folder> <work folder>
#
# <scans folder>: one folder a scan as the library ships it (<name>/<name>.gltf, .bin, textures/<name>_{diff,nor_gl}_8k.jpg);
# the names are SCANS below (free photo-scanned cliffs, CC0; not in the repository: 1.1 GB).
#
# A piece is made for the slope the cliff walls lie on (make_formations.py "ROCK WALLS THAT COVER STEEP GROUND",
# rock_cliffs.cpp): a plane leaning back 25 degrees, x along it, z up, the rock standing out of it. For each scan of a piece:
#   1. a window of it (metres of the scan) is cut out, turned over if asked, scaled;
#   2. its own lean and its slow wander in plan are taken off: what is left is the RELIEF, metres out of a flat face. The
#      relief is laid on the plane sideways, not turned: a ledge stays level, a joint upright;
#   3. toward its outline (the window's edge or the scan's own ragged one) the relief sinks into the plane and under it, so a
#      piece has no edge: it goes into the hill, and pieces laid over each other meet as rock does.
# Two scans one above the other make the large pieces; where they overlap the higher rock wins.
# Out, per piece: <work>/<piece>.npz - the photographed surface (points, triangles, uv, which scan) and the same closed
# behind (for the game mesh), and what brings each scan's colour to one brightness.
import json, os, sys
import numpy as np
from scipy import ndimage
from PIL import Image
Image.MAX_IMAGE_PIXELS = None

TL = np.tan(np.radians(25.0))
SCANS = ["coastal_cliff_01", "coastal_cliff_02", "namaqualand_cliff_02", "mountainside", "rock_face_01"]
C1, C2, N2, MS, RF = SCANS
# piece: (its size W x H, [(scan, x window, z window (None: all of it), scale, turned over, middle x, foot z)])
PIECES = {
    "scan_l1": (33, 23, [(C2, (-20, 1), None, 1.60, 0, 0.0, 0.0), (N2, None, None, 1.72, 0, 0.0, 10.2)]),
    "scan_l2": (34, 25, [(N2, None, None, 1.80, 1, 0.0, 0.0), (C2, (-1, 20), None, 1.55, 0, 0.0, 8.2)]),
    "scan_l3": (28, 27, [(MS, None, None, 2.60, 0, 0.0, 0.0)]),
    "scan_l4": (34, 24, [(C1, (-45, -24), None, 1.60, 0, 0.0, 0.0), (C2, (2, 20), None, 1.75, 1, 0.0, 9.4)]),
    "scan_m1": (20, 11, [(N2, (-3, 10.2), None, 1.60, 1, 0.0, 0.0)]),
    "scan_m2": (15, 15, [(MS, None, None, 1.42, 1, 0.0, 0.0)]),
    "scan_m3": (19, 13, [(C2, (6, 20), None, 1.35, 1, 0.0, 0.0)]),
    "scan_m4": (21, 11, [(N2, (-10, 3), None, 1.65, 0, 0.0, 0.0)]),
    "scan_m5": (21, 13, [(C1, (-24, -7), None, 1.28, 0, 0.0, 0.0)]),
    "scan_s1": (8.5, 6, [(RF, None, None, 1.70, 0, 0.0, 0.0)]),
    "scan_s2": (8, 6, [(N2, (-5.2, 3.4), (0.6, 6.8), 1.0, 1, 0.0, 0.0)]),
    "scan_s3": (8, 7, [(MS, (-5, 3.4), (0, 7.5), 0.95, 0, 0.0, 0.0)]),
    "scan_s4": (8, 7, [(C2, (-16.5, -7), (0.8, 8.6), 0.86, 0, 0.0, 0.0)]),
}

# THE SEA STACK: a piece that stands free. A cliff's relief laid round a column (its ends under each other at the back) and over its
# crown, on a solid core: (scan, x window, scale, turned over, how far the relief goes: as on a wall of so many metres)
STACKS = {"scan_k1": (C2, (-17.0, -3.8), 1.95, 0, 7.5)}

CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def smooth01(t): t = np.clip(t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t)


def quat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def load(folder, name):
    """A scan: points (x along the face, y into the hill, z up, foot at 0), triangles by point, uv by triangle corner."""
    g = json.load(open(f"{folder}/{name}/{name}.gltf", encoding="utf8"))
    raw = open(f"{folder}/{name}/{os.path.basename(g['buffers'][0]['uri'])}", "rb").read()

    def acc(i):
        a = g["accessors"][i]; v = g["bufferViews"][a["bufferView"]]; k = NC[a["type"]]; t = np.dtype(CT[a["componentType"]])
        off = v.get("byteOffset", 0) + a.get("byteOffset", 0); st = v.get("byteStride", k * t.itemsize)
        b = np.frombuffer(raw, np.uint8, count=st * (a["count"] - 1) + k * t.itemsize, offset=off)
        b = np.lib.stride_tricks.as_strided(b, (a["count"], k * t.itemsize), (st, 1)).copy()
        return np.frombuffer(b.tobytes(), t).reshape(-1, k)
    P, U, T, n = [], [], [], 0
    for nd in g["nodes"]:
        if "mesh" not in nd: continue
        M = quat(nd.get("rotation", (0, 0, 0, 1))) * np.array(nd.get("scale", (1, 1, 1)))[None, :]
        for pr in g["meshes"][nd["mesh"]]["primitives"]:
            p = acc(pr["attributes"]["POSITION"]).astype(np.float64) @ M.T + np.array(nd.get("translation", (0, 0, 0)))
            P.append(p); U.append(acc(pr["attributes"]["TEXCOORD_0"]).astype(np.float32)); T.append(acc(pr["indices"]).astype(np.int64).reshape(-1, 3) + n); n += len(p)
    P = np.concatenate(P); U = np.concatenate(U); T = np.concatenate(T)
    P = np.stack([P[:, 0], -P[:, 2], P[:, 1]], 1)
    c = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]).sum(0)      # (which way it looks, on the whole)
    r = -0.5 * np.pi - np.arctan2(c[1], c[0])
    P = P @ np.array([[np.cos(r), -np.sin(r), 0], [np.sin(r), np.cos(r), 0], [0, 0, 1]]).T
    lo, hi = P.min(0), P.max(0)
    P -= np.array([0.5 * (lo[0] + hi[0]), 0.0, lo[2]])
    uvc = U[T]                                                                 # (a texture's seams split the file's points: joined again)
    _, first, inv = np.unique(np.round(P * 5000.0).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    T = inv.reshape(-1)[T]; P = P[first]
    ok = (T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])
    return P, T[ok], uvc[ok]


def keep(P, T, uvc, sel):
    T, uvc = T[sel], uvc[sel]
    used = np.zeros(len(P), bool); used[T] = True
    idx = np.cumsum(used) - 1
    return P[used], idx[T], uvc


def largest(P, T, uvc):
    """The largest connected part (a cut leaves crumbs)."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    e = np.concatenate([T[:, :2], T[:, 1:]])
    n, lab = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(len(P), len(P))), directed=False)
    if n == 1: return P, T, uvc
    big = np.argmax(np.bincount(lab[T[:, 0]], minlength=n))
    return keep(P, T, uvc, lab[T[:, 0]] == big)


def gain(folder, name, uvc, area, cache={}):
    """What brings the scan's mean brightness (linear) to 0.22, over the part used."""
    if name not in cache:
        im = Image.open(f"{folder}/{name}/textures/{name}_diff_8k.jpg").convert("RGB"); im.draft("RGB", (2048, 2048))
        a = np.asarray(im.resize((2048, 2048), Image.BOX)).astype(np.float32) / 255.0
        cache[name] = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    a = cache[name]; m = uvc.mean(1)
    c = a[(m[:, 1] % 1.0 * 2048).astype(int) % 2048, (m[:, 0] % 1.0 * 2048).astype(int) % 2048]
    c = (c * area[:, None]).sum(0) / area.sum()
    return c, 0.22 / float(c @ np.array([0.2126, 0.7152, 0.0722]))


def lay(P, T, uvc, xw, zw, s, flip, mx, z0, W, H, ends=False):
    """One scan onto the piece's plane: x, o (metres out of the plane), z. (ends: it sinks at its two ends only)"""
    c = P[T].mean(1); sel = np.ones(len(T), bool)
    if xw is not None: sel &= (c[:, 0] > xw[0]) & (c[:, 0] < xw[1])
    if zw is not None: sel &= (c[:, 2] > zw[0]) & (c[:, 2] < zw[1])
    P, T, uvc = keep(P, T, uvc, sel)
    # 2. its lean and its wander, from the upright part of the face
    a = P[T[:, 0]]; cr = np.cross(P[T[:, 1]] - a, P[T[:, 2]] - a); ar = 0.5 * np.linalg.norm(cr, axis=1)
    c = P[T].mean(1); up = np.abs(cr[:, 2]) / np.maximum(2.0 * ar, 1e-12)
    w = ar * (up < 0.75)
    y = c[:, 1].copy(); X = c[:, 0]; Z = c[:, 2]
    span = X.max() - X.min(); nb = max(int(span / 0.5), 8)
    b = np.clip(((X - X.min()) / span * nb).astype(int), 0, nb - 1)
    k = 0.0; wander = np.zeros(nb)
    for it in range(6):
        r = y - wander[b]
        zm = np.average(Z, weights=w); rm = np.average(r, weights=w)
        k = (w * (Z - zm) * (r - rm)).sum() / (w * (Z - zm) ** 2).sum()
        r = y - k * Z
        m = np.bincount(b, w * r, nb) / np.maximum(np.bincount(b, w, nb), 1e-9)
        wander = ndimage.gaussian_filter1d(m, 3.2 / 0.5, mode="nearest")
        # (outliers - the ground in front, the land on top - out of the fit)
        d = y - k * Z - wander[b]; sd = np.sqrt(np.average(d * d, weights=w)); w = ar * (up < 0.75) * (np.abs(d) < 1.6 * sd)
    wx = np.interp(P[:, 0], X.min() + (np.arange(nb) + 0.5) * span / nb, wander)
    o = -(P[:, 1] - 0.85 * wx - k * P[:, 2]) * s
    oc = o[T].mean(1)
    rel = 0.10 * min(W, H) + 0.6
    base = np.quantile(np.repeat(oc, 1), 0.12) if len(oc) else 0.0
    base = max(base, np.average(oc, weights=np.maximum(w, 1e-9)) - 1.1 * rel)
    o = o - base + 0.10 * rel
    # (the land behind the scan's top and the beach before its foot: far off the face - cut away, not squashed)
    oc = o[T].mean(1)
    sel = (oc > -1.1 * rel - 0.6) & (oc < 3.2 * rel + 0.6)
    P2 = np.stack([(P[:, 0] - 0.5 * (P[:, 0].min() + P[:, 0].max())) * s, o, (P[:, 2] - P[:, 2].min()) * s], 1)
    P2, T, uvc = keep(P2, T, uvc, sel); P2, T, uvc = largest(P2, T, uvc)
    o = P2[:, 1]; cap = 2.1 * rel
    P2[:, 1] = np.where(o > 0.6 * cap, 0.6 * cap + 0.4 * cap * np.tanh((o - 0.6 * cap) / (0.4 * cap)), o)
    if flip: P2[:, 0] *= -1.0; T = T[:, ::-1]; uvc = uvc[:, ::-1]
    # 3. how far inside its outline a point lies (seen from the front), and the relief sinking toward it
    px = 8.0 / min(max(W / 16.0, 1.0), 2.0)
    lo = P2.min(0); ext = P2.max(0) - lo
    n = (int(ext[2] * px) + 9, int(ext[0] * px) + 9)
    mask = np.zeros(n, bool)
    c = P2[T]
    for q in (c[:, 0], c[:, 1], c[:, 2], c.mean(1), 0.5 * (c[:, 0] + c[:, 1]), 0.5 * (c[:, 1] + c[:, 2]), 0.5 * (c[:, 0] + c[:, 2])):
        mask[((q[:, 2] - lo[2]) * px).astype(int) + 4, ((q[:, 0] - lo[0]) * px).astype(int) + 4] = True
    mask = ndimage.binary_fill_holes(ndimage.binary_closing(mask, iterations=2))
    dist = ndimage.distance_transform_edt(mask) / px
    if ends: e = (np.arange(n[1]) - 4) / px; dist = np.repeat(np.minimum(e, ext[0] - e)[None, :], n[0], 0)
    rng = np.random.RandomState(int(abs(s) * 1000) + int(W * 7))
    wob = ndimage.gaussian_filter(rng.standard_normal(n), 1.1 * px); wob /= np.abs(wob).max()
    marg = min(0.105 * W, 0.15 * H, 2.6)
    dist = ndimage.map_coordinates(dist - 0.35 * marg * (1.0 + wob), [(P2[:, 2] - lo[2]) * px + 4, (P2[:, 0] - lo[0]) * px + 4], order=1, mode="nearest")
    f = smooth01(dist / marg)
    sink = 0.55 + 0.022 * W
    P2[:, 1] = P2[:, 1] * f - (1.0 - f) * sink
    P2[:, 0] += mx; P2[:, 2] += z0
    return P2, T, uvc


def closed(P, T, back):
    """The surface and its shadow on the plane `back` metres behind: a closed body."""
    n = len(P); B = P.copy(); B[:, 1] = -back
    e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])
    key = np.minimum(e[:, 0], e[:, 1]) * n + np.maximum(e[:, 0], e[:, 1])
    _, first, cnt = np.unique(key, return_index=True, return_counts=True)
    r = e[first[cnt == 1]]
    side = np.concatenate([np.stack([r[:, 1], r[:, 0], r[:, 0] + n], 1), np.stack([r[:, 1], r[:, 0] + n, r[:, 1] + n], 1)])
    return np.concatenate([P, B]), np.concatenate([T, T[:, ::-1] + n, side])


def column(a, th, R, A):
    """The stack's own form: the point and the outward direction at `a` metres up the profile (up the side, over the shoulder, in to
    the middle) and `th` round it (0: its front, -y)."""
    b = 0.42 * R; run = 0.62 * R; Hs = A - 1.35 * b - run
    k = np.linspace(-0.35 * A, A, 1200); ang = np.radians(90.0) * np.ones_like(k)
    ang -= np.radians(74.0) * smooth01((k - Hs) / (1.35 * b))                 # (from upright to nearly level: the crown rises a little)
    ang += np.radians(9.0) * np.cos(np.clip(k / Hs, 0, 1) * np.pi)            # (wide at the foot, a slight waist, wider again under the crown)
    dk = k[1] - k[0]; r = R * 1.06 - np.cumsum(np.cos(ang)) * dk; z = np.cumsum(np.sin(ang)) * dk
    z -= np.interp(0.0, k, z); r += R * 1.06 - np.interp(0.0, k, r); r = np.maximum(r, 0.02)
    plan = 1.0 + 0.17 * np.cos(2 * th + 0.7) + 0.09 * np.cos(3 * th + 2.1) + 0.05 * np.cos(5 * th + 0.4)
    ra, za, an = np.interp(a, k, r) * plan, np.interp(a, k, z), np.interp(a, k, ang)
    out = np.stack([np.sin(th), -np.cos(th)], -1)
    C = np.concatenate([out * ra[..., None], za[..., None]], -1)
    N = np.concatenate([out * np.sin(an)[..., None], np.cos(an)[..., None]], -1)
    return C, N


def stack(name, scans, work, cache):
    scan, xw, s, flip, size = STACKS[name]
    if scan not in cache: cache[scan] = load(scans, scan)
    P, T, U = lay(*cache[scan], xw, None, s, flip, 0.0, 0.0, size, size, ends=True)
    a = P[T]; ar = 0.5 * np.linalg.norm(np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]), axis=1)
    mean, g = gain(scans, scan, U, ar)
    E = np.ptp(P[:, 0]); R = (E - 2.4) / (2.0 * np.pi); A = np.ptp(P[:, 2]) * 0.985
    th = (P[:, 0] - 0.5 * (P[:, 0].min() + P[:, 0].max())) / R
    C, N = column(P[:, 2], th, R, A)
    fade = 1.0 - 0.6 * smooth01((P[:, 2] - 0.80 * A) / (0.2 * A))               # (toward the middle of the crown the relief is squeezed: less of it)
    Q = C + N * (P[:, 1] * fade)[:, None]
    # the closed body: every point's shadow on the axis; and a core just under the surface, so there is no hole in it
    ax = np.zeros_like(Q); ax[:, 2] = np.minimum(C[:, 2], C[:, 2].max() - 1.5)
    n = len(Q); e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]); key = np.minimum(e[:, 0], e[:, 1]) * n + np.maximum(e[:, 0], e[:, 1])
    _, first, cnt = np.unique(key, return_index=True, return_counts=True); r = e[first[cnt == 1]]
    ax += (Q - ax) * 0.03
    body = (np.concatenate([Q, ax]), np.concatenate([T, T[:, ::-1] + n, np.stack([r[:, 1], r[:, 0], r[:, 0] + n], 1), np.stack([r[:, 1], r[:, 0] + n, r[:, 1] + n], 1)]))
    na, nt = 90, 96
    ka = np.linspace(-0.12 * A, A, na); tt = np.arange(nt) / nt * 2 * np.pi
    CC, CN = column(np.repeat(ka[:, None], nt, 1), np.repeat(tt[None], na, 0), R, A)
    V = (CC - CN * 0.55).reshape(-1, 3); V = np.concatenate([V, [[0, 0, V[:nt, 2].mean()]], [[0, 0, V[-nt:, 2].mean()]]])
    i, j = np.meshgrid(np.arange(na - 1), np.arange(nt), indexing="ij"); j2 = (j + 1) % nt
    q = [np.stack([i * nt + j, i * nt + j2, (i + 1) * nt + j2], -1).reshape(-1, 3), np.stack([i * nt + j, (i + 1) * nt + j2, (i + 1) * nt + j], -1).reshape(-1, 3)]
    jj = np.arange(nt); q += [np.stack([(jj + 1) % nt, jj, np.full(nt, na * nt)], -1), np.stack([(na - 1) * nt + jj, (na - 1) * nt + (jj + 1) % nt, np.full(nt, na * nt + 1)], -1)]
    CP = np.concatenate([body[0], V]); CT2 = np.concatenate([body[1], np.concatenate(q) + len(body[0])])
    print(f"{name}: {scan} x{s} {len(T)} triangles round a column of {R:.1f} m, {np.ptp(Q[:, 2]):.1f} m tall, {np.ptp(Q[:, 0]):.1f} x {np.ptp(Q[:, 1]):.1f} m, colour {np.round(mean, 3)}", flush=True)
    np.savez(f"{work}/{name}.npz", P=Q.astype(np.float32), T=T.astype(np.int32), U=U.astype(np.float32), M=np.full(len(T), SCANS.index(scan), np.int32),
             CP=CP.astype(np.float32), CT=CT2.astype(np.int32), col=np.array([np.r_[mean, g]]), scan=np.array([SCANS.index(scan)]), size=np.array([2 * np.pi * R, Q[:, 2].max(), 0.0], np.float64))


def main():
    scans, work = sys.argv[1:3]
    os.makedirs(work, exist_ok=True)
    cache = {}
    for name in sys.argv[3:] or list(PIECES) + list(STACKS):
        if name in STACKS: stack(name, scans, work, cache); continue
        W, H, parts = PIECES[name]
        back = 1.4 + 0.05 * max(W, H)
        HP, HT, HU, HM, CP, CT_, cols, nh, nc = [], [], [], [], [], [], [], 0, 0
        for (scan, xw, zw, s, flip, mx, z0) in parts:
            if scan not in cache: cache[scan] = load(scans, scan)
            P, T, U = lay(*cache[scan], xw, zw, s, flip, mx, z0, W, H)
            a = P[T]; ar = 0.5 * np.linalg.norm(np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]), axis=1)
            mean, g = gain(scans, scan, U, ar)
            HP.append(P); HT.append(T + nh); HU.append(U); HM.append(np.full(len(T), SCANS.index(scan))); nh += len(P); cols.append(np.r_[mean, g])
            q, t = closed(P, T, back); CP.append(q); CT_.append(t + nc); nc += len(q)
            f = P[:, 1]
            print(f"{name}: {scan} x{s} {len(T)} triangles, {np.ptp(P[:, 0]):.1f} x {np.ptp(P[:, 2]):.1f} m, relief {np.quantile(f, .05):.2f} / {np.median(f):.2f} / {np.quantile(f, .95):.2f} / {f.max():.2f} m, colour {np.round(mean, 3)}", flush=True)
        def out(P): P = np.concatenate(P); return np.stack([P[:, 0], P[:, 2] * TL - P[:, 1], P[:, 2]], 1).astype(np.float32)
        np.savez(f"{work}/{name}.npz", P=out(HP), T=np.concatenate(HT).astype(np.int32), U=np.concatenate(HU).astype(np.float32), M=np.concatenate(HM).astype(np.int32),
                 CP=out(CP), CT=np.concatenate(CT_).astype(np.int32), col=np.array(cols), scan=np.array([SCANS.index(p[0]) for p in parts]), size=np.array([W, H, back], np.float64))


if __name__ == "__main__": main()

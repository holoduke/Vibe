# cloth_room.py --bodies=<dir> [--write] [<body name> ...]     (2027-01-01; docs/systems/characters.md "Cloth that is simulated")
#
# HOW FAR EVERY PIECE OF CLOTH CAN GO. The nearest people's clothes are simulated (shaders/drape.comp): that needs to know of every
# vertex of a garment how far it is from what is under it - the bare body, or the shirt under a jacket - and from what is worn over it.
# A tight place has next to no room and stays where it is; a loose one hangs, lags behind and folds. What lies ON a garment (a button, a
# pocket, a placket, the inside of a double cloth) goes along with it.
# Reads the finest level of every cooked body (assets/people_mh/mh_<name>_lod0.qchar) and the bare body of who wears it
# (<dir>/<who>.npz: P, T in the cooked files' metres - bare_body.py), writes assets/people_mh/cloth.room:
#   "CRM1", u32 n, then n times { char name[40], u32 vertices, u32 offset }, then a file's two bytes a vertex: inward room, outward room
#   | 128 when its normal looks inward; both in quarter millimetres; 255,255: no cloth, or stays as it is; 254: goes along with the cloth under it.
#   <python with numpy and scipy> tools/character/cloth_room.py --bodies=... --write
import glob, os, struct, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix
import loose_tops as L

OUT = os.path.join(L.DIR, "cloth.room")
IN_MOST, OUT_MOST, UNIT = 0.060, 0.030, 0.00025      # metres
TWIN = 0.004                                          # (two sheets of one garment closer than this are one cloth)
TRIM = 0.0070                                         # m2: a piece smaller than this is a button, a badge, a buckle
GEAR = {"brandt", "cole", "mikel", "novak", "riley", "harper"}      # (their first outfit is the armed one: vest, pouches, pads - only sleeves and trousers are cloth)


def samples(p, t, step):
    """points over the triangles, `step` apart at most; of which triangle each is"""
    a, b, c = p[t[:, 0]], p[t[:, 1]], p[t[:, 2]]
    e = np.maximum(np.maximum(np.linalg.norm(a - b, axis=1), np.linalg.norm(b - c, axis=1)), np.linalg.norm(c - a, axis=1))
    k = np.clip(np.ceil(e / step).astype(int), 1, 24)
    P, I = [], []
    for n in np.unique(k):
        w = np.where(k == n)[0]
        u, v = np.meshgrid(np.arange(n + 1) / n, np.arange(n + 1) / n); m = u + v <= 1 + 1e-9; u, v = u[m], v[m]
        P.append((a[w, None] * (1 - u - v)[None, :, None] + b[w, None] * u[None, :, None] + c[w, None] * v[None, :, None]).reshape(-1, 3)); I.append(np.repeat(w, len(u)))
    return np.concatenate(P), np.concatenate(I)


def march(tree, p, d, most, skip=0.0045):
    """how far from p along d the first of the tree's points is (from `skip` on); most: none"""
    s = np.arange(skip, most + 0.002, 0.002); q = p[:, None] + d[:, None] * s[None, :, None]
    near = tree.query(q.reshape(-1, 3), distance_upper_bound=0.0030)[0].reshape(len(p), -1) < 0.0030
    return np.where(near.any(1), s[near.argmax(1)], most)


def room(path, bodies):
    name = os.path.basename(path)[3:-11]; who = name.split("_body")[0]
    _, v, t, _ = L.read(path); p = v["p"].astype(np.float64); n = v["n"].astype(np.float64); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    region = np.floor(v["uv"][:, 0] / 4).astype(int); out = np.full((len(v), 2), 255, np.uint8)
    t = t[np.isin(region[t[:, 0]], L.CLOTH)]; file = os.path.join(bodies, who + ".npz")
    if not len(t) or not os.path.exists(file):
        return name, out, "no cloth" if not len(t) else "NO BARE BODY"
    bare = np.load(file); P, T = bare["P"], bare["T"]
    # (the throat and the top of the chest under the collar are the head's: without them the wind blew a collar into his neck)
    _, h, ht, _ = L.read(os.path.join(L.DIR, f"mh_{who}_head_lod0.qchar")); hp = h["p"].astype(np.float64); ht = ht[(np.floor(h["uv"][ht][:, :, 0] / 4) == 16).all(1) & (hp[ht][:, :, 1] < 1.66).all(1)]
    T = np.concatenate([T, ht + len(P)]); P = np.concatenate([P, hp])
    S, si = samples(P, T, 0.004); st = cKDTree(S)
    fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    used = np.unique(t); c = L.pieces(p, t)
    area = 0.5 * np.linalg.norm(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), axis=1); size = np.bincount(c, area)
    piece = np.zeros(len(v), int); piece[t.ravel()] = np.repeat(c, 3)
    gap, at = st.query(p[used]); nb = fn[si[at]]; gone = p[used] - S[at]
    side = np.where(np.where(gap[:, None] > 0.004, gone / np.maximum(gap[:, None], 1e-9), nb).__mul__(n[used]).sum(1) < 0, -1.0, 1.0)
    o = np.zeros_like(p); o[used] = n[used] * side[:, None]
    # what lies on a cloth of its own garment, or is a trifle, goes along with it
    C, ci = samples(p, t, 0.003); ct = cKDTree(C); cp, cr = c[ci], region[t[ci, 0]]
    d, k = ct.query(p[used], k=32, distance_upper_bound=0.0065); ok = np.isfinite(d); k = np.where(ok, k, 0)
    off = C[k] - p[used][:, None]; along = (off * o[used][:, None]).sum(2)
    twin = ok & (np.abs(along) > 0.0004) & (np.abs(along) < TWIN) & (np.abs(along) > 0.8 * d) & (cr[k] == region[used][:, None])
    mine, its = size[piece[used]][:, None], size[cp[k]]
    under = twin & ((its > mine * 1.001) | ((cp[k] == piece[used][:, None]) & (along < 0)))
    along_with = under.any(1) | (size[piece[used]] < TRIM)
    if name.split("_body")[0] in GEAR and name.endswith("_body"):
        x, y = np.abs(p[used][:, 0]), p[used][:, 1]; stays = ~((x > 0.24) | (y < 0.90)) | (size[piece[used]] < 0.03)
    else: stays = np.zeros(len(used), bool)
    # the room either way
    f = np.zeros(len(v), bool); f[used[along_with]] = True
    main = ~f[t[ci]].all(1); mt = cKDTree(C[main]) if main.any() else None
    q, dq = p[used], o[used]
    inw = np.minimum(march(st, q, -dq, IN_MOST, 0.0010), np.where((gone * dq).sum(1) > -0.002, 9.0, 0.0)); inw = 0.85 * np.maximum(inw - 0.001, 0)
    near = np.minimum(gap * 1.0, IN_MOST); inw = np.minimum(inw, near)      # (never more than it is to the nearest skin)
    inw = np.where(si[at] >= len(bare["T"]), 0.6 * np.maximum(inw - 0.004, 0), inw)      # (a mixed face has a throat of another width, and it turns under the collar)
    if mt is not None:
        inw = np.minimum(inw, 0.45 * march(mt, q, -dq, IN_MOST)); free = march(mt, q, dq, 0.066)
    else: free = np.full(len(q), 1.0)
    # the dog tags' chain (off duty; mh_kit.py dogtags) hangs over the garment in straight links that go along at their corners only:
    # between them the cloth may not come out, or it swallows the chain
    hung = (region[t[:, 0]] == 26) & (size[c] < TRIM) if "_off_body" in name else np.zeros(len(c), bool)
    if hung.any():
        H, hi = samples(p, t[hung], 0.006); by = cKDTree(H).query(q)[0] < 0.020
        free = np.where(by, 0.0022, free); inw = np.where(by, np.minimum(inw, 0.0030), inw)
    # as smooth as the cloth: over what hangs together
    key = np.round(p[used] * 2e4).astype(np.int64); _, w = np.unique(np.c_[key, region[used]], axis=0, return_inverse=True); w = w.ravel(); m = w.max() + 1
    back = np.full(len(v), -1); back[used] = w; e = np.concatenate([back[t[:, [0, 1]]], back[t[:, [1, 2]]], back[t[:, [2, 0]]]])
    A = coo_matrix((np.ones(len(e) * 2), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(m, m)).tocsr(); A.data[:] = 1; deg = np.maximum(np.asarray(A.sum(1)).ravel(), 1)
    def even(x, low, times):
        y = np.full(m, 1e9); np.minimum.at(y, w, x); y0 = y.copy()
        for _ in range(times): y = 0.5 * y + 0.5 * (A @ y) / deg; y = np.minimum(y, y0) if low else y
        return y
    inw_p = even(inw, True, 6); loose = even(inw, False, 10)
    out_p = np.minimum(np.minimum(0.003 + 0.8 * loose, OUT_MOST), np.minimum(even(np.where(free >= 0.066, 1.0, 0.45 * free), True, 4), OUT_MOST))
    a = np.minimum(np.round(inw_p[w] / UNIT), 240).astype(int); b = np.minimum(np.round(out_p[w] / UNIT), 120).astype(int)
    out[used, 0] = np.where(along_with, 254, a); out[used, 1] = b | np.where(side < 0, 128, 0)
    out[used[stays]] = 255
    l = ~along_with & ~stays
    return name, out, "cloth %6d: on other cloth %3.0f%%, stays %3.0f%%, turned %3.0f%%; room in %4.1f (10%%) %4.1f %4.1f (90%%) mm, out %4.1f %4.1f mm" % (len(used), along_with.mean() * 100, stays.mean() * 100, (side < 0).mean() * 100,
        *((np.percentile(a[l], [10, 50, 90]) * 0.25) if l.any() else (0, 0, 0)), *((np.percentile(b[l], [50, 90]) * 0.25) if l.any() else (0, 0)))


def main():
    o = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in sys.argv[1:] if a.startswith("--")); names = [a for a in sys.argv[1:] if not a.startswith("--")]
    files = sorted(glob.glob(os.path.join(L.DIR, "mh_*_body*_lod0.qchar"))); files = [f for f in files if "_body_fp" not in f and (not names or os.path.basename(f)[3:-11] in names)]
    with ProcessPoolExecutor(8) as ex: got = list(ex.map(room, files, [o["bodies"]] * len(files)))
    for name, _, said in got: print("%-26s %s" % (name, said))
    if "write" in o and not names:
        at = 8 + 48 * len(got); head = b"CRM1" + struct.pack("<I", len(got)); body = b""
        for name, r, _ in got: head += struct.pack("<40sII", name.encode(), len(r), at + len(body)); body += r.tobytes()
        open(OUT, "wb").write(head + body); print("%d bodies, %.1f MB" % (len(got), (len(head) + len(body)) / 1e6))


if __name__ == "__main__":
    main()

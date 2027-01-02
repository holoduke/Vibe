# loose_tops.py [--write] [<body name> ...]     (2027-01-01; docs/systems/characters.md "Clothes that stay outside")
#
# WHAT IS NOT THERE CANNOT COME THROUGH. Under a shirt worn loose the trousers went on up to the waist, with their button, belt and
# drawstring, a few millimetres under the cloth: whoever breathed, turned or had a belly showed a dark triangle in the middle of a white
# shirt. Of every cooked body (assets/people_mh/mh_<name>_lod{0,1,2}.qchar; default: all) with a top hanging over its trousers,
# shorts or skirt, nothing of the lower one is left further up than ABOVE inside the top's hem, by the way round; what is left
# there lies INSIDE the top. hide_covered.py did the former by hand for the uniforms; this finds them. Running it again changes nothing.
# AND THE OTHER WAY ROUND, tuck(): a top worn in the trousers lies inside them from the waistband down - it came through in patches the
# size of a coin. And a strip of an undershirt's hem that was left under a closed jacket goes: strips().
#   <python with numpy and scipy> tools/character/loose_tops.py --write
import glob, os, struct, sys
import numpy as np
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "people_mh")
VT = np.dtype([("p", "<3f4"), ("n", "<3f4"), ("uv", "<2f4"), ("b", "4u1"), ("w", "4u1")])
CLOTH = (18, 19, 26, 28)                         # the garments' regions (make_mh_people.py PART + 16); not the shoes
N, ABOVE, INSIDE, MOST = 32, 0.04, 0.004, 0.010  # ways round; metres
TUCKED = 0.005


def read(path):
    d = open(path, "rb").read()
    _, nb, nv, ni = struct.unpack_from("<4sIII", d, 0)
    a = 16 + nb * 60; b = a + nv * 40
    return d[:a], np.frombuffer(d, VT, nv, a).copy(), np.frombuffer(d, "<u4", ni, b).reshape(-1, 3), d[b + ni * 4:]


def pieces(p, t):
    """each triangle's garment: what hangs together (a seam's twins are one)"""
    _, w = np.unique(np.round(p * 2e4).astype(np.int64), axis=0, return_inverse=True); w = w.ravel(); n = w.max() + 1
    e = np.concatenate([w[t[:, [0, 1]]], w[t[:, [1, 2]]]])
    return connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(n, n)), False)[1][w[t[:, 0]]]


def sector(q, mid):
    return (((np.arctan2(q[:, 0], q[:, 2] - mid) / (2 * np.pi) + 0.5) * N).astype(int)) % N


def run(path, write):
    head, v, t, tail = read(path)
    p = v["p"].astype(np.float64)
    region = np.floor(v["uv"][t[:, 0], 0] / 4).astype(int)
    cloth = np.where(np.isin(region, CLOTH))[0]
    if not len(cloth):
        return None
    c = np.full(len(t), -1); c[cloth] = pieces(p, t[cloth])
    tops, lows, trim = [], [], []
    for k in np.unique(c[cloth]):
        q = p[np.unique(t[c == k])]; lo, hi = q[:, 1].min(), q[:, 1].max(); area = (c == k).sum()
        trunk = np.abs(q[:, 0]) < 0.22
        if hi > 1.30 and lo < 1.25 and trunk.any() and q[trunk, 1].min() < 1.15 and np.ptp(q[trunk, 0]) > 0.2: tops.append(k)
        elif hi < 1.27 and lo < 0.88 and np.ptp(q[:, 0]) > 0.18 and area > 30: lows.append(k)
        elif hi < 1.27 and trunk.any(): trim.append(k)
    if not tops or not lows:
        return None
    at = {k: p[np.unique(t[c == k])] for k in tops + lows + trim}
    def near(k, others):
        q = at[k][:: max(1, len(at[k]) // 24)]
        return min(np.sqrt(((q[:, None] - at[o][None]) ** 2).sum(-1)).min(1).mean() for o in others)
    # (a button, a belt, a panel sewn of its own: with the garment whose cloth it is of, or the nearer one)
    of = {k: region[np.where(c == k)[0][0]] for k in tops + lows + trim}; up_of, low_of = {of[k] for k in tops}, {of[k] for k in lows}
    lows += [k for k in trim if (of[k] in low_of and of[k] not in up_of) or ((of[k] in low_of) == (of[k] in up_of) and near(k, lows) < near(k, tops))]
    top, low = np.isin(c, tops), np.isin(c, lows)
    a = p[np.unique(t[top])]; a = a[np.abs(a[:, 0]) < 0.27]
    b = p[np.unique(t[low])]; waist = b[b[:, 1] > b[:, 1].max() - 0.15]; mid = 0.5 * (waist[:, 2].min() + waist[:, 2].max())
    s = sector(a, mid); hem = np.full(N, 9.0); np.minimum.at(hem, s, a[:, 1])
    hem = np.where(hem < 1.2, hem, 9.0)
    r_a, r_b = np.hypot(a[:, 0], a[:, 2] - mid), np.hypot(b[:, 0], b[:, 2] - mid); sb = sector(b, mid)
    over = under = 0
    for i in range(N):
        x = (s == i) & (a[:, 1] < hem[i] + 0.07); y = (sb == i) & (b[:, 1] > hem[i]) & (b[:, 1] < hem[i] + 0.07)
        if x.any() and y.any():
            if np.median(r_a[x]) > np.percentile(r_b[y], 75): over += 1
            else: under += 1
    if over < 0.6 * max(over + under, 1) or over < N // 3:
        return None
    # (by the way round, the highest of the hem here and beside it: nothing of the edge's own line goes)
    edge = np.maximum(hem, np.maximum(np.roll(hem, 1), np.roll(hem, -1)))
    lv = np.unique(t[low]); q = p[lv]; way = sector(q, mid)
    up = np.zeros(len(p), bool); up[lv] = q[:, 1] > edge[way] + ABOVE
    gone = low & up[t].all(1)
    # what is left near the hem: inside the top, as far out as the top is there at the most
    grid = np.full((N, 12), np.nan)
    for i in range(N):
        for j in range(12):
            y0 = edge[i] - 0.02 + 0.01 * j
            x = (np.abs((s - i + N // 2) % N - N // 2) <= 1) & (np.abs(a[:, 1] - y0) < 0.02)
            if x.any(): grid[i, j] = np.percentile(r_a[x], 30)
    f = ((np.arctan2(q[:, 0], q[:, 2] - mid) / (2 * np.pi) + 0.5) * N - 0.5) % N; i0 = f.astype(int) % N; i1 = (i0 + 1) % N; w = f - np.floor(f)
    j = np.clip(((q[:, 1] - edge[way] + 0.02) / 0.01), 0, 11).round().astype(int)
    most = grid[i0, j] * (1 - w) + grid[i1, j] * w - INSIDE
    r = np.hypot(q[:, 0], q[:, 2] - mid)
    how = np.clip((q[:, 1] - edge[way] + 0.008) / 0.024, 0, 1); how = how * how * (3 - 2 * how)
    k = np.where(np.isfinite(most) & (r > most) & (edge[way] < 2) & (r - most < 0.03), 1 - how * np.minimum(r - most, MOST) / np.maximum(r, 1e-6), 1.0)
    moved = (1 - k) * r
    p[lv, 0] *= k; p[lv, 2] = mid + (q[:, 2] - mid) * k
    said = f"{os.path.basename(path)[3:-6]}: {gone.sum()} of {low.sum()} triangles under the top gone (hem {hem.min():.2f}..{hem[hem < 9].max():.2f}), {(moved > 5e-4).sum()} points moved in, {moved.max() * 1000:.0f} mm at most"
    if write and (gone.any() or moved.max() > 5e-4):
        v["p"][lv] = p[lv].astype(np.float32)
        keep = t[~gone]; used = np.zeros(len(v), bool); used[keep] = True
        # (the body skin's own vertices stay where they are, and so does everybody's number where nothing was dropped)
        new = np.cumsum(used) - 1
        h = bytearray(head); struct.pack_into("<II", h, 8, int(used.sum()), int(keep.size))
        open(path, "wb").write(bytes(h) + v[used].tobytes() + new[keep].astype("<u4").tobytes() + tail)
    return said


def tuck(path, write):
    """a top worn in the trousers: inside them from the waistband down"""
    head, v, t, tail = read(path)
    p = v["p"].astype(np.float64)
    region = np.floor(v["uv"][t[:, 0], 0] / 4).astype(int)
    cloth = np.where(np.isin(region, CLOTH))[0]
    if not len(cloth):
        return None
    c = np.full(len(t), -1); c[cloth] = pieces(p, t[cloth])
    top = low = None
    for k in np.unique(c[cloth]):
        q = p[np.unique(t[c == k])]; lo, hi = q[:, 1].min(), q[:, 1].max(); n = (c == k).sum()
        if hi > 1.30 and lo < 1.12 and (np.abs(q[:, 0]) < 0.22).any() and (top is None or n > (c == top).sum()): top = k
        if 1.0 < hi < 1.27 and lo < 0.88 and np.ptp(q[:, 0]) > 0.25 and (low is None or n > (c == low).sum()): low = k
    if top is None or low is None or p[np.unique(t[c == top]), 1].min() > p[np.unique(t[c == low]), 1].max() - 0.01:
        return None
    tl = t[c == low]; b = p[np.unique(tl)]; waist = b[b[:, 1] > b[:, 1].max() - 0.15]; mid = 0.5 * (waist[:, 2].min() + waist[:, 2].max())
    brim = np.zeros(N); np.maximum.at(brim, sector(b, mid), b[:, 1]); line = np.median([np.roll(brim, k) for k in range(-3, 4)], axis=0)
    # (a splinter of them that stands up out of the waistband goes)
    way = sector(p, mid); spike = (c == low) & (p[t, 1].max(1) > line[way[t]].max(1) + 0.010) & (p[t, 1].min(1) > line[way[t]].min(1) - 0.03)
    if spike.sum() > 12: spike[:] = False
    brim = np.minimum(brim, line + (0.01 if not spike.any() else 0.0))
    # the trousers' outside, as points 4 mm apart with the way it looks
    a0, a1, a2 = p[tl[:, 0]], p[tl[:, 1]], p[tl[:, 2]]
    face = np.cross(a1 - a0, a2 - a0); size = np.linalg.norm(face, axis=1); face /= np.maximum(size, 1e-12)[:, None]
    out = (a0 + a1 + a2) / 3 - np.array([0, 0, mid]); out[:, 1] = 0; out /= np.maximum(np.linalg.norm(out, axis=1), 1e-9)[:, None]
    use = ((face * out).sum(1) > 0.3) & (np.maximum(np.maximum(a0[:, 1], a1[:, 1]), a2[:, 1]) > brim.max() - 0.25)
    at, look = [], []
    for k in np.where(use)[0]:
        m = max(1, int(np.ceil(np.sqrt(size[k]) / 0.004)))
        for i in range(m + 1):
            for j in range(m + 1 - i):
                at.append(a0[k] + (a1[k] - a0[k]) * i / m + (a2[k] - a0[k]) * j / m); look.append(out[k])
    if not at:
        return None
    at, look = np.array(at), np.array(look); near = cKDTree(at)
    own = region[np.where(c == top)[0][0]]
    tv = np.unique(t[(region == own) & (c != low)]); q = p[tv]; was = q.copy(); f = ((np.arctan2(q[:, 0], q[:, 2] - mid) / (2 * np.pi) + 0.5) * N - 0.5) % N
    i0 = f.astype(int) % N; w = f - np.floor(f); edge = brim[i0] * (1 - w) + brim[(i0 + 1) % N] * w
    belly = (np.abs(q[:, 0]) < 0.25) & (q[:, 1] < edge + 0.03) & (q[:, 1] > edge - 0.22)
    # (worn in them: most of it lies inside already; a top that hangs over them is not this one's)
    below = belly & (q[:, 1] < edge - 0.005)
    if np.percentile(p[np.unique(t[c == top]), 1], 1) > np.median(line) - 0.04:       # (its hem ends at the waistband: nothing to put away)
        belly[:] = False
    d, k = near.query(q)
    deep = ((q - at[k]) * look[k]).sum(1)
    if below.sum() < 12 or (deep[below] < 0).mean() < 0.6:
        return None
    for _ in range(3):
        d, k = near.query(q)
        deep = ((q - at[k]) * look[k]).sum(1)
        how = np.clip((edge + 0.03 - q[:, 1]) / 0.03, 0, 1)
        more = np.where(belly & (d < 0.04), np.maximum(deep + TUCKED, 0) * how, 0.0)
        q = q - look[k] * np.minimum(more, 0.02)[:, None]
    moved = np.linalg.norm(q - was, axis=1)
    if moved.max() < 5e-4 and not spike.any():
        return None
    if write:
        v["p"][tv] = q.astype(np.float32); keep = t[~spike]
        if spike.any():                                                  # (where it stood the waistband dips: level with the rest again)
            lt = np.sort(np.unique(np.round(p * 2e4).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)[t[(c == low) & ~spike]][:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2), 1)
            ends, n = np.unique(lt, axis=0, return_counts=True); rim = np.zeros(lt.max() + 1, bool); rim[ends[n == 1]] = True
            place = np.unique(np.round(p * 2e4).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)
            for x in np.unique(t[(c == low) & ~spike]):
                up = line[way[x]] - p[x, 1]
                if rim[place[x]] and 0.002 < up < 0.02: v["p"][x, 1] = line[way[x]]
        h = bytearray(head); struct.pack_into("<I", h, 12, int(keep.size))
        open(path, "wb").write(bytes(h) + v.tobytes() + keep.astype("<u4").tobytes() + tail)
    return f"{os.path.basename(path)[3:-6]}: worn in the trousers, {(moved > 5e-4).sum()} points moved in, {moved.max() * 1000:.0f} mm at the most" + (f", {spike.sum()} splinters gone" if spike.any() else "")


def strips(path, write):
    """what is left of an undershirt's hem under a closed jacket (its collar, seen at the neck, stays)"""
    head, v, t, tail = read(path)
    p = v["p"].astype(np.float64)
    region = np.floor(v["uv"][t[:, 0], 0] / 4).astype(int)
    cloth = np.where(np.isin(region, CLOTH))[0]
    if not len(cloth):
        return None
    c = np.full(len(t), -1); c[cloth] = pieces(p, t[cloth])
    def box(k): q = p[np.unique(t[c == k])]; return q[:, 1].min(), q[:, 1].max(), np.ptp(q[:, 0])
    jacket = [k for k in np.unique(c[region == 26]) if k >= 0 and box(k)[1] > 1.45 and box(k)[0] < 0.95 and box(k)[2] > 0.3]
    if not jacket:
        return None
    area = np.linalg.norm(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), axis=1)
    gone = (region == 18) & (p[t, 1].max(1) < 1.45)
    if not gone.any() or area[gone].sum() > 0.25 * area[np.isin(c, jacket)].sum():      # (a shirt of its own, under a jacket that is open)
        return None
    if write:
        keep = t[~gone]; h = bytearray(head); struct.pack_into("<I", h, 12, int(keep.size))
        open(path, "wb").write(bytes(h) + v.tobytes() + keep.astype("<u4").tobytes() + tail)
    return f"{os.path.basename(path)[3:-6]}: {gone.sum()} triangles of an undershirt under the jacket gone"


if __name__ == "__main__":
    write = "--write" in sys.argv; names = [a for a in sys.argv[1:] if not a.startswith("--")]
    files = sorted(f for f in glob.glob(os.path.join(DIR, "mh_*_body*_lod[012].qchar")) if not names or os.path.basename(f)[3:].rsplit("_lod", 1)[0] in names)
    n = 0
    for f in files:
        said = run(f, write)
        if said: n += 1; print(said)
        for more in (strips,) if said else (strips, tuck):
            also = more(f, write)
            if also: print(also)
    print(f"{n} of {len(files)} files have a top hanging over what is under it")

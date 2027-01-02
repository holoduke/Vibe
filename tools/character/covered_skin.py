# covered_skin.py [--write] [--shard=i/n] [<body name> ...]     (2027-01-01; docs/systems/characters.md "Clothes that stay outside")
#
# SKIN NOBODY CAN SEE. The cook leaves the skin out under what somebody wears, but not all of it: a patch on the shoulders, a strip down
# the thighs stayed, a few millimetres under the cloth and hung on other joints than it - an officer's bare shoulders came through his
# shirt as soon as he put his hands behind his back. Of every cooked body (assets/people_mh/mh_<name>_lod{0,1,2}.qchar; default: all but
# the player's own, whose eye looks down his sleeves) the skin with cloth over it, further than MARGIN from where it comes out from
# under it, is dropped. Running it again changes nothing.
# AND IN THE COARSER LEVELS THE SKIN STAYS UNDER THE CLOTH, inside() (2027-01-02): a few big triangles of chest and a few of shirt cut through
# each other. Where the finest level has cloth over the skin, a coarse one's skin that stands out of its cloth goes in under it.
# The neck and the top of the chest belong to the head's file, which every outfit shares: there the cloth is laid over it, over_neck().
#   <python with numpy and scipy> tools/character/covered_skin.py --write
import glob, os, struct, sys
import numpy as np
from scipy.spatial import cKDTree
from hide_covered import REACH, covered
from loose_tops import CLOTH, DIR, read

SKIN = 17
MARGIN, MARGIN_LEG = 0.06, 0.12        # metres; below the hip more: one looks up a wide leg of somebody sitting


def covered_near(p, n, tri, cell=0.08):
    """hide_covered's covered(), a block of `cell` at a time with only the triangles that reach it"""
    lo, hi = tri.min(1) - REACH, tri.max(1) + REACH; out = np.zeros(len(p), bool)
    _, of = np.unique(np.floor(p / cell).astype(int), axis=0, return_inverse=True); of = of.ravel(); order = np.argsort(of)
    for w in np.split(order, np.flatnonzero(np.diff(of[order])) + 1):
        a, b = p[w].min(0), p[w].max(0); k = ((lo <= b) & (hi >= a)).all(1)
        if k.any(): out[w] = covered(p[w], n[w], tri[k])
    return out


def run(path, write):
    head, v, t, tail = read(path)
    p, n = v["p"].astype(np.float64), v["n"].astype(np.float64); n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
    region = np.floor(v["uv"][t[:, 0], 0] / 4).astype(int)
    skin, cloth = region == SKIN, np.isin(region, CLOTH)
    if not skin.any() or not cloth.any():
        return None
    turn = np.einsum("ij,ij->i", np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), n[t].sum(1)).sum()
    tri = p[t[cloth]]; tri = tri if turn > 0 else tri[:, ::-1]
    s = np.unique(t[skin]); under = np.zeros(len(p), bool); under[s] = covered_near(p[s], n[s], tri)
    bare = p[s[~under[s]]]
    if not len(bare):
        return None
    far = np.zeros(len(p)); far[s] = cKDTree(bare).query(p[s])[0]
    gone = skin & (under & (far > np.where(p[:, 1] < 1.0, MARGIN_LEG, MARGIN)))[t].all(1)
    if not gone.any():
        return None
    if write:
        keep = t[~gone]; used = np.zeros(len(v), bool); used[keep] = True; new = np.cumsum(used) - 1
        h = bytearray(head); struct.pack_into("<II", h, 8, int(used.sum()), int(keep.size))
        open(path, "wb").write(bytes(h) + v[used].tobytes() + new[keep].astype("<u4").tobytes() + tail)
    return f"{os.path.basename(path)[3:-6]}: {gone.sum()} of {skin.sum()} triangles of skin under the cloth gone"


FURTHEST = 0.030                         # metres a point of skin may go in


def hit(q, m, tri, most, chunk=64, which=False):
    """how far from every point along its direction the first triangle lies that faces the way the SKIN faces (m: the skin's normal; most < 0: inward)"""
    out = np.full(len(q), np.inf); of = np.zeros(len(q), int); d = m * np.sign(most); most = abs(most)
    a = tri[:, 0]; e1, e2 = tri[:, 1] - a, tri[:, 2] - a; f = np.cross(e1, e2); f /= np.maximum(np.linalg.norm(f, axis=1), 1e-12)[:, None]
    lo, hi = tri.min(1) - most, tri.max(1) + most; order = np.lexsort(np.floor(q / 0.04).astype(int).T)
    for s in range(0, len(q), chunk):
        w = order[s:s + chunk]; k = np.flatnonzero(((lo <= q[w].max(0)) & (hi >= q[w].min(0))).all(1))
        if not len(k): continue
        h = np.cross(d[w][:, None], e2[k][None]); g = (h * e1[k]).sum(2); ok = np.abs(g) > 1e-12; g = np.where(ok, g, 1.0)
        o = q[w][:, None] - a[k][None]; u = (o * h).sum(2) / g; x = np.cross(o, e1[k][None]); z = (x * d[w][:, None]).sum(2) / g; far = (x * e2[k]).sum(2) / g
        ok &= (u >= 0) & (z >= 0) & (u + z <= 1) & (far > 0) & (far < most) & (m[w] @ f[k].T > 0.2)
        far = np.where(ok, far, np.inf); out[w] = far.min(1); of[w] = k[far.argmin(1)]
    return (out, of) if which else out


def inside(path, write):
    """the skin of a coarser level that comes out of its clothes, moved in under them"""
    fine = read(path[:-7] + "0.qchar"); head, v, t, tail = read(path)
    def parts(v, t):
        p = v["p"].astype(np.float64); reg = np.floor(v["uv"][t[:, 0], 0] / 4 + 1e-4).astype(int); c = p[t[np.isin(reg, CLOTH)]]
        turn = np.einsum("ij,ij->i", np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), v["n"][t].sum(1)).sum()
        return p, reg, c if turn > 0 else c[:, ::-1]
    _, _, over = parts(fine[1], fine[2]); p, reg, cloth = parts(v, t); skin = t[reg == SKIN]
    if not len(skin) or not len(cloth): return None
    n = v["n"].astype(np.float64); n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
    _, one = np.unique(np.round(p / 1e-4).astype(np.int64), axis=0, return_inverse=True); one = one.ravel()
    way = np.zeros((one.max() + 1, 3)); s = np.unique(skin); np.add.at(way, one[s], n[s]); way /= np.maximum(np.linalg.norm(way, axis=1), 1e-9)[:, None]
    worn = lambda q, m: np.isfinite(hit(q, m, over, 0.06)) | np.isfinite(hit(q, m, over, -0.06))
    free = np.zeros(one.max() + 1, bool); free[one[s]] = worn(p[s], way[one[s]])
    grid = [(i / 4, j / 4, 1 - (i + j) / 4) for i in range(5) for j in range(5 - i)]; tri = np.repeat(np.arange(len(skin)), len(grid)); bary = np.tile(np.array(grid), (len(skin), 1))
    at = lambda p: (p[skin[tri]] * bary[:, :, None]).sum(1)
    m = (way[one[skin[tri]]] * bary[:, :, None]).sum(1); m /= np.maximum(np.linalg.norm(m, axis=1), 1e-9)[:, None]
    # (only round where something stands out is it worth asking what the finest level wears there)
    some = np.isfinite(hit(at(p), m, cloth, -0.05))
    if not some.any(): return None
    look = cKDTree(at(p)[some]).query(at(p))[0] < 0.12; tri, bary, m = tri[look], bary[look], m[look]
    look = worn(at(p), m); tri, bary, m = tri[look], bary[look], m[look]
    if not len(tri): return None
    moved, first, best = np.zeros(one.max() + 1), 0, None
    for turn in range(8):
        d = hit(at(p), m, cloth, -0.05); out = np.isfinite(d); last = int(out.sum()); first = first or last
        if last and (best is None or last < best[0]) or not last and first: best = (last, p.copy(), moved.copy())
        if not last: break
        k = one[skin[tri[out]]]; b = bary[out] * free[k]; need = (d[out] + 0.003)[:, None] * b / np.maximum((b * b).sum(1), 0.35)[:, None]
        step = np.zeros(len(moved)); np.maximum.at(step, k.ravel(), need.ravel()); step = np.minimum(step, FURTHEST - moved); moved += step
        p[s] -= way[one[s]] * step[one[s]][:, None]
    if not first: return None
    last, p, moved = best
    # what still stands out and has cloth over all of it on the finest level is not missed by anybody: out it goes
    gone = np.zeros(len(skin), bool)
    if last:
        gone[tri[np.isfinite(hit(at(p), m, cloth, -0.05))]] = True; gone &= np.bincount(tri, minlength=len(skin)) == len(grid)
        last = int(np.isfinite(hit(at(p), m, cloth, -0.05))[~gone[tri]].sum())
    if not moved.any() and not gone.any(): return None
    if write:
        v["p"][s] = p[s].astype("<f4"); stay = np.ones(len(t), bool); stay[np.flatnonzero(reg == SKIN)[gone]] = False; t = t[stay]
        h = bytearray(head); struct.pack_into("<I", h, 12, int(t.size)); open(path, "wb").write(bytes(h) + v.tobytes() + t.astype("<u4").tobytes() + tail)
    return f"{os.path.basename(path)[3:-6]}: {first} places of skin stood out of the cloth, {last} left; {int((moved > 0).sum())} points in, {1000 * moved.max():.0f} mm at most, {gone.sum()} triangles out"


def over_neck(path, write):
    """the clothes of a coarser level laid over the neck and chest of the head's file, where the finest level has them over it"""
    who = os.path.basename(path)[3:].split("_body")[0]; level = path[-7]; neck = os.path.join(os.path.dirname(path), f"mh_{who}_head_lod{level}.qchar")
    if not os.path.exists(neck): return None
    def parts(v, t):
        p = v["p"].astype(np.float64); reg = np.floor(v["uv"][t[:, 0], 0] / 4 + 1e-4).astype(int); c = t[np.isin(reg, CLOTH)]
        turn = np.einsum("ij,ij->i", np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), v["n"][t].sum(1)).sum()
        return p, reg, c if turn > 0 else c[:, ::-1]
    fv, ft = read(path[:-7] + "0.qchar")[1:3]; fp, _, fc = parts(fv, ft); over = fp[fc]
    head, v, t, tail = read(path); p, _, cloth = parts(v, t); hv, ht = read(neck)[1:3]; hp, hreg, _ = parts(hv, ht)
    skin = ht[np.isin(hreg, (16, 17)) & (hp[ht][:, :, 1].min(1) < 1.60)]
    if not len(skin) or not len(cloth): return None
    n = hv["n"].astype(np.float64)
    grid = np.array([(i / 6, j / 6, 1 - (i + j) / 6) for i in range(7) for j in range(7 - i)])
    q = np.einsum("gk,tkc->tgc", grid, hp[skin]).reshape(-1, 3); m = np.einsum("gk,tkc->tgc", grid, n[skin]).reshape(-1, 3); m /= np.maximum(np.linalg.norm(m, axis=1), 1e-9)[:, None]
    some = np.isfinite(hit(q, m, p[cloth], -0.05))
    if not some.any(): return None
    near = cKDTree(q[some]).query(q)[0] < 0.10; q, m = q[near], m[near]
    look = np.isfinite(hit(q, m, over, 0.06)) | np.isfinite(hit(q, m, over, -0.02)); q, m = q[look], m[look]
    if not len(q): return None
    _, one = np.unique(np.round(p / 1e-4).astype(np.int64), axis=0, return_inverse=True); one = one.ravel(); was = p.copy(); first, best = 0, None
    for turn in range(8):
        d, k = hit(q, m, p[cloth], -0.05, which=True); out = np.isfinite(d); last = int(out.sum()); first = first or last
        if best is None or last < best[0]: best = (last, p.copy())
        if not last: break
        a = p[cloth[k[out]]]; x = q[out] - m[out] * d[out][:, None]                       # (where the cloth lies under the skin: its share of the three corners)
        e1, e2, e = a[:, 1] - a[:, 0], a[:, 2] - a[:, 0], x - a[:, 0]; g = lambda s, r: (s * r).sum(1)
        det = np.maximum(g(e1, e1) * g(e2, e2) - g(e1, e2) ** 2, 1e-14); b1 = (g(e2, e2) * g(e, e1) - g(e1, e2) * g(e, e2)) / det; b2 = (g(e1, e1) * g(e, e2) - g(e1, e2) * g(e, e1)) / det
        b = np.clip(np.stack([1 - b1 - b2, b1, b2], 1), 0, 1); need = (d[out] + 0.003)[:, None] * b / np.maximum((b * b).sum(1), 0.35)[:, None]
        step = np.zeros(one.max() + 1); way = np.zeros((one.max() + 1, 3)); c = one[cloth[k[out]]]
        np.maximum.at(step, c.ravel(), need.ravel()); np.add.at(way, c.ravel(), np.repeat(m[out], 3, 0) * need.reshape(-1, 1)); way /= np.maximum(np.linalg.norm(way, axis=1), 1e-12)[:, None]
        p = p + (way * step[:, None])[one]; off = p - was; far = np.linalg.norm(off, axis=1); p = was + off * np.minimum(1.0, 0.035 / np.maximum(far, 1e-9))[:, None]
    last, p = best; far = np.linalg.norm(p - was, axis=1)
    if not first or not far.any(): return None
    if write: v["p"] = p.astype("<f4"); open(path, "wb").write(head + v.tobytes() + t.astype("<u4").tobytes() + tail)
    return f"{os.path.basename(path)[3:-6]}: {first} places of the neck came through the cloth, {last} left; {1000 * far.max():.0f} mm at most"


if __name__ == "__main__":
    write = "--write" in sys.argv; names = [a for a in sys.argv[1:] if not a.startswith("--")]
    i, k = next((map(int, a[8:].split("/")) for a in sys.argv if a.startswith("--shard=")), (0, 1))
    files = sorted(f for f in glob.glob(os.path.join(DIR, "mh_*_body*_lod[012].qchar")) if (not names and not os.path.basename(f).startswith("mh_hero_")) or os.path.basename(f)[3:].rsplit("_lod", 1)[0] in names)[i::k]
    said = [x for x in (run(f, write) for f in files) if x]
    print("\n".join(said)); print(f"{len(said)} of {len(files)} files had skin nobody can see")
    out = [x for x in (inside(f, write) for f in files if not f.endswith("_lod0.qchar")) if x]
    print("\n".join(out)); print(f"{len(out)} coarser files had skin standing out of the cloth")
    out = [x for x in (over_neck(f, write) for f in files if not f.endswith("_lod0.qchar")) if x]
    print("\n".join(out)); print(f"{len(out)} coarser files had the neck standing out of the cloth")

# covered_skin.py [--write] [--shard=i/n] [<body name> ...]     (2027-01-01; docs/systems/characters.md "Clothes that stay outside")
#
# SKIN NOBODY CAN SEE. The cook leaves the skin out under what somebody wears, but not all of it: a patch on the shoulders, a strip down
# the thighs stayed, a few millimetres under the cloth and hung on other joints than it - an officer's bare shoulders came through his
# shirt as soon as he put his hands behind his back. Of every cooked body (assets/people_mh/mh_<name>_lod{0,1,2}.qchar; default: all but
# the player's own, whose eye looks down his sleeves) the skin with cloth over it, further than MARGIN from where it comes out from
# under it, is dropped. Running it again changes nothing.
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


if __name__ == "__main__":
    write = "--write" in sys.argv; names = [a for a in sys.argv[1:] if not a.startswith("--")]
    i, k = next((map(int, a[8:].split("/")) for a in sys.argv if a.startswith("--shard=")), (0, 1))
    files = sorted(f for f in glob.glob(os.path.join(DIR, "mh_*_body*_lod[012].qchar")) if (not names and not os.path.basename(f).startswith("mh_hero_")) or os.path.basename(f)[3:].rsplit("_lod", 1)[0] in names)[i::k]
    said = [x for x in (run(f, write) for f in files) if x]
    print("\n".join(said)); print(f"{len(said)} of {len(files)} files had skin nobody can see")

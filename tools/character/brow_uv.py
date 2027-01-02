"""THE BROWS' AND LASHES' PICTURE (2027-01-02, the owner: "making them photorealistic"). Six of the cast's brow types were cooked with the uv layer of
the light map (make_mh_people.py took "LightMapUV"): each little card showed 8 texels somewhere in the strand picture instead of its own tuft of 126 -
brows of dark crumbs on 20 of 48 heads. Every card has a place of its own in the light map's layer, so the right uv is found by it, in the files as
they stand: nothing else of a head changes.

  python brow_uv.py <folder of <who>-<type>_<lod>.npz: both layers of everybody's raw cards, a row a loop (the layouts differ)> [--write]
"""
import glob, json, os, struct, sys
import numpy as np
from scipy.spatial import cKDTree
HERE = os.path.dirname(os.path.abspath(__file__)); HEADS = os.path.join(HERE, "..", "..", "assets", "people_mh")
CELLS = {"M_Wide": (1024, 512), "M_Unruly": (6144, 512), "M_Thick": (3072, 2048), "M_Messy": (2560, 4096), "S_FlatThin": (5120, 4608), "M_Thin": (7168, 9216)}
WAT, SIDE, REGION = 8192.0, 512.0, 21
raw, write = sys.argv[1], "--write" in sys.argv


def tree(file):
    d = np.load(file); a, b = d["LightMapUV"].astype(np.float64), d["UVmap_0"].astype(np.float64)
    out = (b < -0.002) | (b > 1.002); b = np.where(out, b - np.floor(b), b)
    return cKDTree(a), b


for path in sorted(glob.glob(os.path.join(HEADS, "mh_*_head_lod[01].qchar"))):
    data = bytearray(open(path, "rb").read()); nb, nv, ni = struct.unpack("<3I", data[4:16]); at = 16 + nb * 60
    v = np.frombuffer(data, np.float32, nv * 10, at).reshape(nv, 10)      # (a view: written through)
    rows = np.nonzero((v[:, 6] // 4).astype(int) == REGION)[0]
    if not len(rows):
        continue
    x, y = (v[rows, 6].astype(np.float64) - 4 * REGION) * WAT, v[rows, 7].astype(np.float64) * WAT
    kind = next((k for k, (cx, cy) in CELLS.items() if cx <= np.median(x) < cx + SIDE and cy <= np.median(y) < cy + SIDE), None)
    if kind is None:
        continue
    cx, cy = CELLS[kind]; uv = np.c_[(x - cx) / SIDE, 1.0 - (y - cy) / SIDE]
    best = min(((lambda q: (np.median(q[0]), np.percentile(q[0], 99.5), os.path.basename(f)[:-4], q[1], b))(t.query(uv)) for f in glob.glob(os.path.join(raw, f"*-{kind}_?.npz")) for t, b in [tree(f)]), key=lambda s: s[1])
    name = os.path.basename(path)
    if best[1] > 6e-4:
        print(f"{name}: {kind}: no match ({best[1]:.5f}) - left alone"); continue
    new = np.clip(best[4][best[3]], 0.0005, 0.9995)
    print(f"{name}: {best[2]}, {len(rows)} corners, off by {best[1]:.5f} at most, moved {np.median(np.abs(new - uv)):.2f}")
    if write:
        w = np.frombuffer(data, np.float32, nv * 10, at).reshape(nv, 10).copy()
        w[rows, 6] = (cx + new[:, 0] * SIDE) / WAT + 4.0 * REGION; w[rows, 7] = (cy + (1.0 - new[:, 1]) * SIDE) / WAT
        data[at:at + nv * 40] = w.tobytes(); open(path, "wb").write(data)

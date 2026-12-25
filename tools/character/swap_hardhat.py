# swap_hardhat.py [--write] <who>:<outfit> ...     (2026-12-25)
#
# THE HARD HAT OF A COOKED OUTFIT MADE ANEW, without cooking the body again: of mh_<who>_body_<outfit>_lod{0,1,2}.qchar the third part's
# triangles (in a worker's outfit the hat alone) are replaced by mh_kit.py's hardhat, and the outfit's hair file is written again
# from the person's own hair with what is under the new hat left out. A full cook makes the same hat (make_mh_people.py HARDHAT).
#   blender -b --python tools/character/swap_hardhat.py -- --write orlando:worker victor:worker etta:worker_f sanne:worker_f
import os, struct, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_kit
from mh_kit import VT, read_qchar

REPO = os.path.join(HERE, "..", "..")
DIR = os.path.join(REPO, "assets", "people_mh")
THIRD = 12
args = sys.argv[sys.argv.index("--") + 1:]
write = "--write" in args
kit = mh_kit.Kit(REPO)
for spec in [a for a in args if ":" in a]:
    who, outfit = spec.split(":")
    for level in range(3):
        path = os.path.join(DIR, f"mh_{who}_body_{outfit}_lod{level}.qchar")
        d = open(path, "rb").read()
        nb = struct.unpack_from("<I", d, 4)[0]
        bones = {d[16 + 60 * i:48 + 60 * i].split(b"\0")[0].decode(): (i, struct.unpack_from("<3f", d, 16 + 60 * i + 36)) for i in range(nb)}
        v, t = read_qchar(path)
        part = np.floor(v["uv"][:, 0] / 4).astype(int) - 16
        old = part[t[:, 0]] == THIRD
        uv = v["uv"][part == THIRD]
        assert old.any() and np.ptp(uv, axis=0).max() < 1e-4, path + ": the third part is not a hat on one plain patch"
        head, _ = read_qchar(os.path.join(DIR, f"mh_{who}_head_lod0.qchar"))
        pieces = kit.hardhat(level, head["p"].astype(np.float64), bones["LeftEye"][1][1], bones["Head"][0], print)
        keep = t[~old]                         # (the body's own vertices, without the old hat's)
        used = np.zeros(len(v), bool); used[keep.ravel()] = True
        vs, ts, n = [v[used]], [(np.cumsum(used) - 1)[keep]], int(used.sum())
        for X, N, _u, _row, b, w, tri, kind in pieces:
            q = np.zeros(len(X), VT)
            q["p"], q["n"], q["b"], q["w"] = X, N, b, w
            q["uv"] = uv[0]                    # (the inside too: the shader makes the whole hat plastic; it lies in the hat's shade)
            vs.append(q); ts.append(tri + n); n += len(X)
        V, T = np.concatenate(vs), np.concatenate(ts).astype("<u4")
        print(f"{os.path.basename(path)}: {len(t)} -> {len(T)} triangles", flush=True)
        if write:
            with open(path, "wb") as f:
                f.write(d[:8] + struct.pack("<II", len(V), T.size) + d[16:16 + nb * 60] + V.tobytes() + T.tobytes())
            kit.hat_hair(level, os.path.join(DIR, f"mh_{who}_hair_lod{level}.qchar"), os.path.join(DIR, f"mh_{who}_hair_{outfit}_lod{level}.qchar"), print)

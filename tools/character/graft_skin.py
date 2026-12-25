# graft_skin.py <cooked dir> <body name ...> [--joints] [--write]      (2026-12-25; docs/systems/characters.md "Under a skirt the leg goes on")
#
# ONLY THE SKIN of newly cooked body files (region 17) into the cast's: the clothes, shoes, their places in the wardrobe picture and
# the .sway stay as they are. For a change of the cook that touches the skin alone (its cut, its push): a whole recooked file would
# carry the wardrobe places of the tiles on this disk, which may not be the packed picture's. Refuses a file whose clothes came out
# otherwise than they are in the cast's (then it is not a change of the skin alone).
# --joints: the clothes' joints and weights too (a change of what the cloth hangs on), their shape and pictures still the cast's.
import os, struct, sys
import numpy as np
VT = np.dtype([("p", "<3f4"), ("n", "<3f4"), ("uv", "<2f4"), ("b", "4u1"), ("w", "4u1")])
SKIN = 17
DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "people_mh")


def load(path):
    d = open(path, "rb").read()
    magic, nb, nv, ni = struct.unpack("<4sIII", d[:16])
    at = 16 + nb * 60
    assert magic == b"QCH1" and len(d) == at + nv * VT.itemsize + ni * 4, path
    v = np.frombuffer(d, VT, nv, at)
    t = np.frombuffer(d, "<u4", ni, at + nv * VT.itemsize).reshape(-1, 3)
    return magic, nb, d[16:at], v, t, np.floor(v["uv"][:, 0] / 4).astype(int) == SKIN


def part(v, t, on):
    """the vertices `on` and their triangles, numbered anew"""
    to = np.cumsum(on) - 1
    return v[on], to[t[on[t[:, 0]]]]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    bad = 0
    for name in args[1:]:
        ready = []
        for l in range(3):
            f = f"mh_{name}_lod{l}.qchar"
            m, nb, bones, v, t, s = load(os.path.join(DIR, f))
            _, nb2, _, v2, t2, s2 = load(os.path.join(args[0], f))
            cloth, new = part(v, t, ~s), part(v2, t2, ~s2)
            same = nb == nb2 and len(cloth[0]) == len(new[0]) and np.abs(cloth[0]["p"] - new[0]["p"]).max() < 2e-3
            if not same:
                print(f"{f}: the clothes differ ({len(cloth[0])} -> {len(new[0])} vertices) - left alone"); bad += 1; break
            a, b = part(v2, t2, s2), cloth
            if "--joints" in sys.argv:
                c = b[0].copy(); c["b"], c["w"] = new[0]["b"], new[0]["w"]; b = (c, b[1])
            vs = np.concatenate([a[0], b[0]]); ts = np.concatenate([a[1], b[1] + len(a[0])]).astype("<u4")
            ready.append((f, struct.pack("<4sIII", m, nb, len(vs), ts.size) + bones + vs.tobytes() + ts.tobytes()))
            print(f"{f}: skin {int(s[t[:, 0]].sum())} -> {len(a[1])} triangles, {len(b[1])} of cloth kept")
        if len(ready) == 3 and "--write" in sys.argv:
            for f, d in ready:
                open(os.path.join(DIR, f), "wb").write(d)
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)

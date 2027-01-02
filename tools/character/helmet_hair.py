"""THE HAIR UNDER A SOLDIER'S HELMET (2027-01-02; docs/systems/characters.md)

    python tools/character/helmet_hair.py [<cooked dir>]

Three soldiers have hair cards, and up to 3 cm of it stood out through the helmet, which is part of their body file. What is above the
helmet's rim goes; what goes up under it for a centimetre stays, unless it stands out there. The same points, fewer triangles. To be run
after their hair is cooked again, with head_maps.py after it. A second run changes nothing."""
import os, struct, sys
import numpy as np
from scipy.spatial import cKDTree

DIR = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "people_mh")
SECTORS = 36


def qchar(path):
    b = open(path, "rb").read()
    nb, nv, ni = struct.unpack("<3I", b[4:16]); o = 16 + nb * 60
    v = np.frombuffer(b, np.uint8, nv * 40, o).reshape(nv, 40)[:, :12].copy().view(np.float32).reshape(nv, 3).astype(float)
    return b, v, np.frombuffer(b, "<u4", ni, o + nv * 40).reshape(-1, 3), o + nv * 40


for who in ("riley", "harper", "novak"):
    _, v, _, _ = qchar(os.path.join(DIR, f"mh_{who}_body_lod0.qchar"))
    shell = v[(np.abs(v[:, 0]) < 0.14) & (v[:, 1] > 1.765)]
    cz = (shell[:, 2].min() + shell[:, 2].max()) / 2
    sector = lambda p: ((np.arctan2(p[:, 0], p[:, 2] - cz) + np.pi) / (2 * np.pi) * SECTORS).astype(int) % SECTORS
    k, wide = sector(shell), np.hypot(shell[:, 0], shell[:, 2] - cz)
    rim = np.array([np.percentile(shell[(k == i) & (wide > 0.9 * np.percentile(wide[k == i], 95)), 1], 1) for i in range(SECTORS)])      # (not the chin strap: that is further in)
    c = np.array([0, 1.78, cz])
    out = shell - c; far = np.linalg.norm(out, axis=1); tree = cKDTree(out / far[:, None])
    for level in range(3):
        path = os.path.join(DIR, f"mh_{who}_hair_lod{level}.qchar")
        b, h, tri, at = qchar(path)
        up = h[:, 1] - rim[sector(h)]
        ray = h - c; l = np.linalg.norm(ray, axis=1)
        through = (l > far[tree.query(ray / l[:, None], k=6)[1]].max(1) - 0.003) & (up > 0.002)
        keep = tri[~((up > 0.014) | through)[tri].any(1)]
        print(f"{who} lod{level}: {len(tri)} -> {len(keep)} triangles")
        with open(path, "wb") as f:
            f.write(b[:12] + struct.pack("<I", keep.size) + b[16:at] + keep.astype("<u4").tobytes())

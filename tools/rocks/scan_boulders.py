# THE BOULDERS, STACKS AND OUTCROPS FROM REAL ROCKS (2026-12-31), first half: photo-scanned blocks laid together into the pieces of
# the boulder kit (engine/cliff_assets.h kBoulderKit). Until then these were computer-made shapes under a tiling picture.
#
#   python tools/rocks/scan_boulders.py <scans folder> <work folder> [piece ...]
#   blender -b --python tools/rocks/make_scan_cliffs.py -- <scans folder> <work folder> [--only a,b]
#   blender -b --python tools/rocks/make_scan_cliffs.py -- <scans folder> <work folder> --pack build/vibe_texpack.exe
#
# <scans folder> as for scan_cliffs_compose.py (free photo-scans, CC0; not in the repository). The names are those the placers ask
# for (rock_formations.cpp, places/objects.cpp, giant_boulders.h), the sizes and how deep each lies in the ground those the old
# pieces had, so nothing had to be placed again.
#
# What is tall (pillars, a buttress, the walls of a cleft) is one great rock on end with others at its shoulders and its foot, all let deep into
# each other. Tried and no good: a cliff's scan laid round a column (a scan does not go over a step: it looked like a cake), and blocks standing
# on one another (a hiker's cairn).
import os, sys
import numpy as np
import scan_cliffs_compose as sc
from scan_cliffs_compose import B1, B2, B3, B4, B5

B6, NB, CR, M1, M2, R7, R9 = sc.SCANS[10:]
m1 = lambda i: "%s:%d" % (M1, i)      # (six mossy boulders of 2 - 3 m)
m2 = lambda i: "%s:%d" % (M2, i)      # (seven flatter ones of 1 - 2.5 m)

# piece: (a picture of its own (1) or a quarter of one (0), triangles a level, (how it is brought to size: "w" its greatest width / "h" its height over the
# ground, metres), [(rock, size, turned round the upright, leaning forward, sideways (degrees), x, y, how high its foot is over the ground)])
KIT = [
    ("giant_whole", 1, (36000, 9000, 2000), ("w", 7.8), [(B4, 3.0, 0, 0, 0, 0, 0, -1.4)]),
    ("giant_tall", 1, (36000, 9000, 2000), ("h", 7.9), [(B3, 3.5, 18, 82, 6, 0, 0, -3.5), (B4, 1.6, 60, 0, 0, -1.7, -1.2, -1.75), (m1(3), 1.15, 70, 0, 20, 3.1, -2.4, -0.6), (m2(5), 1.2, 200, 0, 0, -3.3, -1.6, -0.5)]),
    ("giant_slab", 1, (36000, 9000, 2000), ("w", 13.4), [(B5, 8.0, 12, 8, 16, 0, 0, -1.2), (B3, 1.6, 80, 0, 0, -3.4, 1.0, -0.8), (m1(1), 1.5, 40, 0, 0, -4.6, -3.0, -0.8), (m2(4), 1.6, 120, 0, 0, 4.9, -2.4, -0.5)]),
    ("giant_split", 1, (40000, 9500, 2100), ("w", 13.4), [(B3, 3.0, 14, 5, -4, -3.6, 0, -1.2), (B3, 2.9, 192, -3, 6, 3.5, 0.4, -1.4), (B4, 0.8, 60, 20, 0, 0.1, -3.9, -0.4), (m1(2), 1.0, 10, 0, 0, -0.2, 3.9, -0.4)]),
    ("giant_fallen", 1, (40000, 9500, 2100), ("w", 15.8), [(B4, 3.4, 200, 0, 0, 0.6, 3.2, -1.6), (B3, 2.7, 100, 32, 10, -2.4, -4.3, -1.8), (B2, 1.8, 24, 0, 0, 4.6, -3.0, -0.6), (m1(4), 1.4, 80, 0, 0, 2.0, -5.8, -0.6)]),
    ("giant_burst", 1, (40000, 9500, 2100), ("w", 16.8), [(B2, 3.8, 0, 0, 0, 0, 1.8, -0.9), (B3, 1.6, 40, 30, 12, -4.6, -2.8, -0.9), (B4, 1.6, 300, 0, 24, 1.8, -3.3, -0.8), (B1, 2.2, 80, 0, 0, 5.8, -2.0, -0.7), (m1(5), 1.2, 0, 0, 0, -1.4, -4.7, -0.5)]),
    ("buttress", 1, (44000, 10500, 2100), ("h", 26.0), [(B3, 9.4, 24, 80, 6, 0, 2.0, -6.5), (B3, 7.0, 150, 74, -8, -7.2, 0.6, -6.5), (B4, 6.4, 70, 0, 10, 6.6, -0.6, -6.5), (B4, 5.0, 200, 12, 0, -1.8, -5.4, -6.5), (B3, 4.4, 40, 40, 0, 6.6, 1.4, 4.6),
                                                        (B3, 3.0, 100, 10, 0, -10.6, -4.0, -4.6), (B6, 4.4, 30, 0, 0, 4.4, -7.0, -3.4)]),
    ("pillars", 1, (36000, 8600, 1700), ("h", 11.2), [(B3, 4.3, 18, 82, 6, -3.3, 0, -2.4), (B4, 2.0, 60, 0, 0, -4.6, -1.4, -2.0), (B3, 3.1, 205, 76, -7, 3.2, 0.7, -2.2), (B4, 1.7, 240, 16, 0, 4.6, -0.4, -1.7), (B3, 1.5, 70, 8, 0, 0.3, -0.6, -1.2),
                                                       (m1(4), 1.4, 60, 0, 0, 0.8, -2.8, -0.8), (B1, 1.5, 0, 0, 0, 6.6, -1.9, -0.8)]),
    ("stack", 0, (24000, 6000, 1300), ("w", 8.4), [(B3, 2.5, 64, 0, 0, 0, 0.3, -1.8), (B4, 1.9, 150, 0, 6, -0.7, 0.6, -0.2), (B3, 1.7, 20, 14, 5, 1.3, 0.8, 0.9), (B6, 2.4, 300, 14, 0, 2.8, -1.5, -0.8), (B4, 1.2, 20, 0, 0, -3.1, -1.6, -0.8)]),
    ("cleft", 0, (30000, 7000, 1400), ("h", 11.2), [(B3, 4.5, 200, 80, 7, -5.2, 0.4, -3.0), (B4, 3.0, 30, 0, 0, -7.4, -0.8, -3.0), (B3, 3.9, 30, 84, -8, 5.0, 0.4, -3.0), (B4, 2.6, 110, 0, 0, 7.4, -0.6, -2.6),
                                                     (B3, 1.9, 40, 24, 0, 0.2, 0.6, -1.2), (B4, 1.3, 0, 0, 0, 0.4, -1.8, -0.9), (B1, 1.9, 0, 0, 0, -0.6, 0.6, 1.6)]),
    ("overhang", 0, (28000, 6600, 1400), ("h", 7.0), [(B4, 3.6, 20, 0, 0, 0.4, 2.6, -2.8), (B3, 2.6, 80, 0, 0, -4.4, 2.6, -2.4), (B4, 2.4, 230, 0, 0, 4.8, 2.4, -2.2), (B5, 8.8, 6, -10, 7, 0.2, 0.0, 1.8), (m1(4), 1.6, 10, 0, 0, -2.2, -3.6, -0.9), (B4, 1.0, 10, 0, 0, 3.4, -2.8, -0.7)]),
    ("arch", 0, (30000, 7000, 1500), ("h", 11.6), [(B3, 4.3, 196, 80, 25, -5.0, 0, -3.2), (B3, 4.2, 18, 82, 24, 5.0, 0.2, -3.2), (B5, 7.4, 4, 6, 8, 0.2, 0.1, 6.6), (B4, 2.2, 60, 0, 0, -7.4, -0.8, -2.2), (B4, 1.9, 200, 0, 0, 7.6, 0.8, -2.0), (m1(4), 1.5, 30, 0, 0, 6.2, -3.0, -0.8)]),
    ("pile", 0, (22000, 5500, 1200), ("w", 10.0), [(B3, 1.7, 30, 12, 6, -1.5, 0.9, -0.7), (B4, 1.6, 140, 0, 14, 1.7, 0.8, -0.7), (m1(1), 1.25, 80, 8, -4, 0.2, 1.0, 1.0), (B6, 2.4, 200, 0, 0, -3.6, -1.1, -0.6),
                                                    (m1(0), 1.1, 110, 0, 24, 0.4, -2.0, -0.6), (B1, 1.2, 0, 0, 0, 3.8, -0.9, -0.5), (m1(3), 0.9, 250, 0, 0, -1.7, -2.6, -0.5), (m2(5), 1.0, 20, 0, 0, 2.6, -2.5, -0.4)]),
    ("outcrop", 0, (16000, 4000, 900), ("w", 6.0), [(B1, 2.7, 0, 0, 0, 0, 0.4, -0.8), (m1(4), 1.25, 75, 10, 0, -1.9, -1.0, -0.6), (m1(0), 0.95, 150, 0, 0, 1.9, -1.2, -0.6), (B4, 0.9, 30, 0, 0, 1.2, 1.4, -0.6)]),
    ("boulder_l1", 0, (14000, 3600, 900), ("w", 3.1), [(B3, 1.0, 0, 0, 0, 0, 0, -0.38)]),
    ("boulder_l2", 0, (14000, 3600, 900), ("w", 4.3), [(m1(0), 1.0, 90, 0, 0, 0, 0, -0.36)]),
    ("boulder_l3", 0, (14000, 3600, 900), ("w", 3.3), [(B4, 1.0, 70, 0, 0, 0, 0, -0.40)]),
    ("boulder_l4", 0, (14000, 3600, 900), ("w", 4.7), [(B1, 1.0, 0, 0, 0, 0, 0, -0.28)]),
    ("boulder_m1", 0, (8000, 2200, 600), ("w", 1.83), [(m1(3), 1.0, 0, 0, 0, 0, 0, -0.38)]),
    ("boulder_m2", 0, (8000, 2200, 600), ("w", 1.92), [(m2(5), 1.0, 0, 0, 0, 0, 0, -0.30)]),
    ("boulder_m3", 0, (8000, 2200, 600), ("w", 1.70), [(m1(5), 1.0, 30, 0, 0, 0, 0, -0.26)]),
    ("boulder_m4", 0, (8000, 2200, 600), ("w", 2.25), [(B6, 1.0, 0, 0, 0, 0, 0, -0.16)]),
    ("boulder_s1", 0, (4000, 1200, 350), ("w", 0.83), [(m2(6), 1.0, 0, 0, 0, 0, 0, -0.18)]),
    ("boulder_s2", 0, (4000, 1200, 350), ("w", 0.73), [("%s:0" % NB, 1.0, 0, 0, 0, 0, 0, -0.07)]),
    ("boulder_s3", 0, (4000, 1200, 350), ("w", 0.88), [(m2(3), 1.0, 0, 0, 0, 0, 0, -0.28)]),
    ("boulder_s4", 0, (4000, 1200, 350), ("w", 0.80), [(m1(2), 1.0, 0, 0, 0, 0, 0, -0.22)]),
    ("sea_boulder1", 0, (16000, 4000, 1000), ("h", 3.0), [(B4, 2.0, 40, 30, 20, 0, 0, -2.1)]),
    ("sea_boulder2", 0, (16000, 4000, 1000), ("w", 6.0), [(m1(1), 2.0, 0, 0, 0, 0, 0, -1.0), (B4, 1.7, 0, 0, 0, 0.4, 0, -2.6)]),
    ("sea_boulder3", 0, (16000, 4000, 1000), ("h", 2.1), [(B6, 2.5, 0, 60, 0, 0, 0, -1.6)]),
    ("sea_skerry", 0, (24000, 6000, 1500), ("w", 12.4), [(B1, 3.4, 0, 0, 0, 0, 0, -2.2), (B3, 1.7, 60, 0, 0, -3.4, 1.0, -1.7), (B4, 1.5, 60, 0, 0, 3.4, -0.8, -2.0), (m1(4), 1.6, 10, 0, 0, 1.4, 2.6, -1.4), (m1(1), 1.4, 120, 0, 0, -1.8, -2.4, -1.4), (B4, 2.4, 30, 0, 0, 0, 0.2, -3.2)]),
    ("sea_crag", 0, (24000, 6000, 1500), ("h", 5.0), [(B3, 2.3, 40, 80, 6, 0, 0.2, -2.6), (B4, 1.8, 0, 0, 0, -1.3, -0.9, -2.0), (B3, 1.5, 0, 14, 0, 2.1, -0.7, -1.7), (B6, 2.0, 120, 0, 0, -2.6, 0.9, -0.9), (B4, 2.2, 90, 0, 0, 0.3, 0.3, -3.6)]),
    ("sea_group", 0, (24000, 6000, 1500), ("w", 8.7), [(B4, 1.9, 0, 0, 0, -1.8, 0.8, -2.0), (m1(3), 1.9, 60, 0, 0, 2.0, 0.6, -1.7), (m1(5), 1.6, 200, 0, 0, 0.4, -2.2, -1.4), (B6, 2.4, 100, 0, 0, -3.0, -1.6, -1.1), (B4, 2.0, 0, 0, 0, 0.2, -0.4, -3.1)]),
]


def main():
    scans, work = sys.argv[1:3]; os.makedirs(work, exist_ok=True); cache = {}
    for num, (name, own, lods, (how, want), parts) in enumerate(KIT):
        if sys.argv[3:] and name not in sys.argv[3:]: continue
        HP, HT, HU, HM, CP, CT, nh, nc = [], [], [], [], [], [], 0, 0
        for rock, s, yaw, fwd, side, x, y, z in parts:
            if rock not in cache: cache[rock] = sc.load(scans, rock, False)
            P, T, U = cache[rock]; a, b, c = np.radians([yaw, fwd, side])
            R = np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1]]) @ np.array([[1, 0, 0], [0, np.cos(b), -np.sin(b)], [0, np.sin(b), np.cos(b)]]) @ \
                np.array([[np.cos(c), 0, np.sin(c)], [0, 1, 0], [-np.sin(c), 0, np.cos(c)]])
            P = (P - 0.5 * (P.min(0) + P.max(0))) @ R.T * s; P += np.array([x, y, z - P[:, 2].min()])
            HP.append(P); HT.append(T + nh); HU.append(U); HM.append(np.full(len(T), sc.SCANS.index(rock.partition(":")[0]))); nh += len(P)
            q, t = sc.capped(P, T); CP.append(q); CT.append(t + nc); nc += len(q)
        HP, CP = np.concatenate(HP), np.concatenate(CP); lo, hi = HP.min(0), HP.max(0)
        k = want / max(hi[0] - lo[0], hi[1] - lo[1]) if how == "w" else want / hi[2]
        o = np.array([0.5 * (lo[0] + hi[0]), 0.5 * (lo[1] + hi[1]), 0.0]); HP = (HP - o) * k; CP = (CP - o) * k; lo, hi = HP.min(0), HP.max(0)
        print("%2d %-13s x %.2f  %.1f x %.1f m, %.2f .. %.2f" % (num, name, k, hi[0] - lo[0], hi[1] - lo[1], lo[2], hi[2]), flush=True)
        np.savez(os.path.join(work, name + ".npz"), P=HP.astype(np.float32), T=np.concatenate(HT).astype(np.int32), U=np.concatenate(HU).astype(np.float32), M=np.concatenate(HM).astype(np.int32),
                 CP=CP.astype(np.float32), CT=np.concatenate(CT).astype(np.int32), size=np.array([hi[0] - lo[0], hi[2] - lo[2], 0.0]), num=num, own=own, lods=np.array(lods))


if __name__ == "__main__": main()

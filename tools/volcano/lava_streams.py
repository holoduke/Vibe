"""Traces the lava streams on the volcano's flanks (shaders/lava_streams.glsl) over the surveyed height field.

Each stream breaks out of the slope below the rim, splits into threads, dives under its own crust here and there and ends in the
ground far above the foot. None comes near the pass. Run with Blender's Python:
    blender -b --python tools/volcano/lava_streams.py [-- preview.pgm [output.glsl]]
A node: x, z (m from the vent), the level of the liquid (m), half the width (m; 0 = under the ground here).
"""
import math, pathlib, sys, zlib
import numpy as np

root = pathlib.Path(__file__).resolve().parents[2]
raw = np.frombuffer(zlib.decompress((root / "levels/city/world/bruna.vgeo").read_bytes(), -15), np.uint8)
N = 2305
f = raw[:N * N * 4].reshape(N, N, 4)
h = (f[..., 0].astype(float) * 256 + f[..., 1]) / 32
road = f[..., 2] / 8.0
VX, VZ = -3064.635 - 56, 2984.268 - 28
STEP = 24.0


def at(a, x, z):
    u, v = (x + VX + 7140) / 3, (z + VZ - 108) / 3
    i, j = int(u), int(v)
    s, t = u - i, v - j
    return (a[j, i] * (1 - s) + a[j, i + 1] * s) * (1 - t) + (a[j + 1, i] * (1 - s) + a[j + 1, i + 1] * s) * t


# the slope the lava feels: 20 m wide (a box blur, twice)
smooth = h.copy()
for _ in range(2):
    for axis in (0, 1):
        smooth = sum(np.roll(smooth, k, axis) for k in range(-3, 4)) / 7


def clear_of_road(q):
    # (the survey holds the distance to the pass up to 32 m: ask a ring 26 m out as well)
    return all(at(road, q[0] + r * math.cos(a), q[1] + r * math.sin(a)) > 31.8 for r in (0, 14, 26) for a in np.linspace(0, 2 * math.pi, 13)[:-1])


def trace(start, head, length, width, gaps, seed, parent=None, away=0.):
    p = np.array(start, float)
    head = np.array(head, float)
    pts = [p.copy()]
    while len(pts) * 6 < length:
        g = np.array([at(smooth, *(p - (15, 0))) - at(smooth, *(p + (15, 0))), at(smooth, *(p - (0, 15))) - at(smooth, *(p + (0, 15)))])
        g /= max(1e-6, np.linalg.norm(g))
        side = np.array([-head[1], head[0]])
        head = head * .72 + g * .34 + side * (.10 * math.sin(len(pts) * .23 + seed) + .06 * math.sin(len(pts) * .57 + 2 * seed) + away * math.exp(-len(pts) / 22))
        head /= np.linalg.norm(head)
        p = p + head * 6
        pts.append(p.copy())
    pts = np.array(pts)[::int(STEP / 6)]
    # IT NEVER MEETS THE PASS: it ends well before it, and does not come out again below (the owner, 2026-12-26)
    n = next((i for i, q in enumerate(pts) if not clear_of_road(q)), len(pts))
    n = next((i for i, q in enumerate(pts[:n]) if at(smooth, *q) < 262), n)
    pts = pts[:n]
    if n < 9:
        return None
    level = np.array([at(smooth, *q) for q in pts])
    level[1:-1] = (level[:-2] + 2 * level[1:-1] + level[2:]) / 4
    if parent is not None:
        level[0] = parent + 1.3
    for i in range(1, n):
        level[i] = min(level[i], level[i - 1] - .8)
    level -= 1.3          # (it runs in a bed, its banks over it: volcano.cpp stream_beds)
    s = np.arange(n) * STEP
    w = width * (1 + .20 * np.sin(s * .021 + seed) + .12 * np.sin(s * .047 + 3 * seed))
    w *= np.clip(1.25 - .60 * s / s[-1], 0, 2)          # (it thins out as it cools and stiffens)
    for a, b in gaps:
        w[(s >= a) & (s <= b)] = 0
    w[-1] = 0
    if parent is None:
        w[0] = 0
    # (never a single open or closed node: a pool or a plug, not a stream)
    for i in range(1, n - 1):
        if w[i] > 0 and w[i - 1] == 0 and w[i + 1] == 0:
            w[i] = 0
    return [(q[0], q[1], l, b) for q, l, b in zip(pts, level, w)]


# MANY THIN ONES (2026-12-26, the owner: "more and thinner ones; from a distance more like a red stripe"): from fissures below
# the rim on the flanks the pass does not climb, each splitting into threads on its way down.
# (angle from +x (east) toward +z (south), start (m from the vent), length, half width, [covered from, to] .., [thread: from node, turn, length] ..)
mains = [
    (-37, 460, 900, 1.8, [], [(8, 32, 520)]),
    (-52, 455, 1000, 2.1, [], [(9, 34, 620), (17, -30, 460)]),
    (-74, 460, 900, 1.7, [(430, 480)], [(7, -32, 520)]),
    (-92, 450, 1080, 2.3, [], [(8, 36, 640), (15, -34, 560)]),
    (-111, 480, 760, 1.5, [(260, 310)], []),
    (-128, 460, 980, 1.9, [], [(10, 32, 560)]),
    (-158, 470, 820, 1.6, [], [(9, -32, 460)]),
    (172, 455, 980, 2.0, [(500, 550)], [(8, 34, 560)]),
    (146, 470, 900, 1.8, [], [(11, -34, 480)]),
    (122, 455, 1000, 2.1, [], [(7, 34, 600), (15, -32, 440)]),
]
streams = []
for k, (deg, start, length, width, gaps, threads) in enumerate(mains):
    d = np.array([math.cos(math.radians(deg)), math.sin(math.radians(deg))])
    a = trace(d * start, d, length, width, gaps, .7 + 1.9 * k)
    if a is None:
        print("main", k, "is too near the pass")
        continue
    streams.append(a)
    for m, (node, turn, run) in enumerate(threads):
        if node + 1 >= len(a) or a[node][3] <= 0:
            print("thread", k, m, "has no parent there")
            continue
        q = np.array(a[node][:2])
        v = np.array(a[node + 1][:2]) - q
        v /= np.linalg.norm(v)
        t = math.radians(turn)
        v = np.array([v[0] * math.cos(t) - v[1] * math.sin(t), v[0] * math.sin(t) + v[1] * math.cos(t)])
        b = trace(q, v, run, .72 * a[node][3], [], 3.1 + 1.7 * k + m, a[node][2], math.copysign(.34, turn))
        if b:
            streams.append(b)
# (two that run side by side are one: the later one ends where it meets another, its own first nodes apart: a braid)
kept = []
for a in streams:
    cut = len(a)
    for i in range(4, len(a)):
        if any(math.hypot(a[i][0] - q[0], a[i][1] - q[1]) < 15 for b in kept for q in b):
            cut = i
            break
    if cut >= 8:
        kept.append(a[:cut - 1] + [(*a[cut - 1][:3], 0)])
streams = kept
BLOCK = 8
COUNT = -(-(max(len(a) for a in streams) - 1) // BLOCK) * BLOCK + 1
out = ["// THE LAVA STREAMS on the volcano's flanks (2026-12-22): made by tools/volcano/lava_streams.py - do not edit by hand.",
       "// A node: x, z from the vent (m), the liquid's level (m), half its width (m; 0 = under the ground).",
       f"const int kStreams = {len(streams)}, kStreamNodes = {COUNT};",
       f"const int kStreamBlock = {BLOCK}, kStreamBlocks = {(COUNT - 1) // BLOCK};      // (every {BLOCK} pieces of a path have a circle of their own)",
       f"const float kStreamStep = {STEP:.1f};",
       "// (a stream's bounding circle: x, z, radius)",
       "#ifdef __cplusplus", "#define STREAM_ARRAY(T, name, n) inline const T name[n] = {", "#define STREAM_END };", "#else",
       "#define STREAM_ARRAY(T, name, n) const T name[n] = T[n](", "#define STREAM_END );", "#endif",
       "STREAM_ARRAY(vec3, kStreamBound, kStreams)"]
bounds, blocks, nodes = [], [], []


def circle(q):
    c = (q[:, :2].max(0) + q[:, :2].min(0)) / 2
    return "    vec3(%.1f, %.1f, %.1f)" % (c[0], c[1], np.linalg.norm(q[:, :2] - c, axis=1).max() + 60)


for a in streams:
    a = a + [(a[-1][0] + .01 * (k + 1), a[-1][1], a[-1][2], 0) for k in range(COUNT - len(a))]
    q = np.array(a)
    bounds.append(circle(q))
    blocks += [circle(q[i:i + BLOCK + 1]) for i in range(0, COUNT - 1, BLOCK)]
    nodes += ["    vec4(%.2f, %.2f, %.2f, %.2f)" % tuple(v) for v in q]
    print("top %.0f m, end %.0f m, open %.0f m, half width %.1f - %.1f: %s" % (
        q[0, 2], q[-1, 2], (q[:, 3] > 0).sum() * STEP, min(v[3] for v in a if v[3] > 0), q[:, 3].max(), "".join("#" if v[3] > 0 else "." for v in a)))
out += [",\n".join(bounds), "STREAM_END",
        "#ifdef __cplusplus      // (the program alone: in a shader each use of a table is a copy in every pixel's own memory; lava_stream_flow.glsl reads them from the volcano's picture)",
        "STREAM_ARRAY(vec3, kBlockBound, kStreams * kStreamBlocks)", ",\n".join(blocks), "STREAM_END",
        "STREAM_ARRAY(vec4, kStreamPath, kStreams * kStreamNodes)", ",\n".join(nodes), "STREAM_END", "#endif", ""]
args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
pathlib.Path(args[1] if len(args) > 1 else root / "shaders/lava_streams.glsl").write_text("\n".join(out), newline="\n")
if args:
    gx, gz = np.gradient(h, 3)
    img = np.clip(150 + 110 * (gx + gz), 0, 255)
    img[road < 6] = 255
    for a in streams:
        for (x0, z0, _, w0), (x1, z1, _, w1) in zip(a, a[1:]):
            for k in np.linspace(0, 1, 20):
                i, j = int((x0 + (x1 - x0) * k + VX + 7140) / 3), int((z0 + (z1 - z0) * k + VZ - 108) / 3)
                img[j - 1:j + 2, i - 1:i + 2] = 0 if w0 > 0 and w1 > 0 else 200
    ci, cj = int((VX + 7140) / 3), int((VZ - 108) / 3)
    crop = img[cj - 520:cj + 520, ci - 520:ci + 620].astype(np.uint8)
    pathlib.Path(args[0]).write_bytes(b"P5 %d %d 255\n" % (crop.shape[1], crop.shape[0]) + crop.tobytes())

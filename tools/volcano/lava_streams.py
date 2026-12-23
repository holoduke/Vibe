"""Traces the lava streams on the volcano's flanks (shaders/lava_streams.glsl) over the surveyed height field.

Each stream breaks out of the slope below the rim, runs a few hundred metres downhill, dives under its own crust (always where
the pass is near) and comes out again, and ends in the ground far above the foot. Run with any Python that has numpy:
    python tools/volcano/lava_streams.py [preview.pgm]
A node: x, z (m from the vent), the level of the liquid (m), half the width (m; 0 = under the ground here).
"""
import math, pathlib, sys, zlib
import numpy as np

root = pathlib.Path(__file__).resolve().parents[2]
raw = np.frombuffer(zlib.decompress((root / "assets/world/bruna.vgeo").read_bytes(), -15), np.uint8)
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


def trace(angle, start, length, width, gaps, seed):
    p = np.array([math.cos(angle), math.sin(angle)]) * start
    head = p / np.linalg.norm(p)
    pts = [p.copy()]
    while len(pts) * 6 < length:
        g = np.array([at(smooth, *(p - (15, 0))) - at(smooth, *(p + (15, 0))), at(smooth, *(p - (0, 15))) - at(smooth, *(p + (0, 15)))])
        g /= max(1e-6, np.linalg.norm(g))
        side = np.array([-head[1], head[0]])
        head = head * .72 + g * .34 + side * (.10 * math.sin(len(pts) * .23 + seed) + .06 * math.sin(len(pts) * .57 + 2 * seed))
        head /= np.linalg.norm(head)
        p = p + head * 6
        pts.append(p.copy())
    pts = np.array(pts)[::int(STEP / 6)]
    n = len(pts)
    level = np.array([at(smooth, *q) for q in pts])
    level[1:-1] = (level[:-2] + 2 * level[1:-1] + level[2:]) / 4
    for i in range(1, n):
        level[i] = min(level[i], level[i - 1] - .8)
    level -= 1.3          # (it runs in a bed, its banks over it: volcano.cpp stream_beds)
    s = np.arange(n) * STEP
    w = width * (1 + .24 * np.sin(s * .021 + seed) + .14 * np.sin(s * .047 + 3 * seed))
    w *= np.clip(1.15 - .35 * s / s[-1], 0, 2)
    for a, b in gaps:
        w[(s >= a) & (s <= b)] = 0
    near = np.array([min(at(road, *(q + (dx, dz))) for dx in (-14, 0, 14) for dz in (-14, 0, 14)) for q in pts])
    w[near < 28] = 0
    w[0] = w[-1] = 0
    # (never a single open or closed node: a pool or a plug, not a stream)
    for i in range(1, n - 1):
        if w[i] > 0 and w[i - 1] == 0 and w[i + 1] == 0:
            w[i] = 0
    return [(q[0], q[1], l, b) for q, l, b in zip(pts, level, w)], near


D = math.radians
streams = [
    # (angle from +x (east) toward +z (south), start (m from the vent), length, half width, [covered from, to] ...)
    trace(D(-14), 470, 850, 5.4, [(300, 350)], .7),          # toward the coast
    trace(D(62), 500, 760, 4.6, [(330, 380)], 2.1),         # south-east, over the pass
    trace(D(-62), 450, 900, 5.0, [(400, 470)], 4.0),         # toward the airfield
    trace(D(118), 500, 700, 4.4, [(260, 310)], 5.3),         # south-west
]
COUNT = max(len(a) for a, _ in streams)
out = ["// THE LAVA STREAMS on the volcano's flanks (2026-12-22): made by tools/volcano/lava_streams.py - do not edit by hand.",
       "// A node: x, z from the vent (m), the liquid's level (m), half its width (m; 0 = under the ground).",
       f"const int kStreams = {len(streams)}, kStreamNodes = {COUNT};",
       f"const float kStreamStep = {STEP:.1f};",
       "// (a stream's bounding circle: x, z, radius)",
       "#ifdef __cplusplus", "#define STREAM_ARRAY(T, name, n) inline const T name[n] = {", "#define STREAM_END };", "#else",
       "#define STREAM_ARRAY(T, name, n) const T name[n] = T[n](", "#define STREAM_END );", "#endif",
       "STREAM_ARRAY(vec3, kStreamBound, kStreams)"]
bounds, nodes = [], []
for a, near in streams:
    a = a + [(a[-1][0] + .01 * (k + 1), a[-1][1], a[-1][2], 0) for k in range(COUNT - len(a))]
    q = np.array(a)
    c = (q[:, :2].max(0) + q[:, :2].min(0)) / 2
    bounds.append("    vec3(%.1f, %.1f, %.1f)" % (c[0], c[1], np.linalg.norm(q[:, :2] - c, axis=1).max() + 60))
    nodes += ["    vec4(%.2f, %.2f, %.2f, %.2f)" % tuple(v) for v in q]
    print("top %.0f m, end %.0f m, open %.0f m of %.0f, nearest the road where open %.0f m: %s" % (
        q[0, 2], q[-1, 2], (q[:, 3] > 0).sum() * STEP, len(q) * STEP, min([n for n, v in zip(near, a) if v[3] > 0] + [99]),
        "".join("#" if v[3] > 0 else "." for v in a)))
out += [",\n".join(bounds), "STREAM_END", "STREAM_ARRAY(vec4, kStreamPath, kStreams * kStreamNodes)", ",\n".join(nodes), "STREAM_END", ""]
(root / "shaders/lava_streams.glsl").write_text("\n".join(out), newline="\n")
if len(sys.argv) > 1:
    gx, gz = np.gradient(h, 3)
    img = np.clip(150 + 110 * (gx + gz), 0, 255)
    img[road < 6] = 255
    for a, _ in streams:
        for (x0, z0, _, w0), (x1, z1, _, w1) in zip(a, a[1:]):
            for k in np.linspace(0, 1, 20):
                i, j = int((x0 + (x1 - x0) * k + VX + 7140) / 3), int((z0 + (z1 - z0) * k + VZ - 108) / 3)
                img[j - 1:j + 2, i - 1:i + 2] = 0 if w0 > 0 and w1 > 0 else 200
    ci, cj = int((VX + 7140) / 3), int((VZ - 108) / 3)
    crop = img[cj - 520:cj + 520, ci - 520:ci + 620].astype(np.uint8)
    pathlib.Path(sys.argv[1]).write_bytes(b"P5 %d %d 255\n" % (crop.shape[1], crop.shape[0]) + crop.tobytes())

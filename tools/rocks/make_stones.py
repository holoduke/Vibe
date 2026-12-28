# THE SMALL STONES FROM REAL STONES (2026-12-28): hand-sized stones, photo-scanned, become the stone carpet's eight shapes and
# their pictures (engine/stone_carpet.h, shaders/stone_scan.glsl).
#
#   blender -b --python tools/rocks/make_stones.py -- <scans folder> <work folder> <vibe_texpack.exe>
#
# <scans folder>: a folder per scan of SCANS with its .gltf (2k) in it. Written:
#   src/engine/stone_shapes.inl     how far the surface is from the middle, in the directions of the meshes' points
#   assets/rocks/stones_photo.bin   one picture of 2048, 4 x 4 stones ("RKP1", as assets/cliffs/scans_photo.bin): colour round a
#                                   mean of 0.22, and the fine normal
# A stone's picture is the stone seen from above, all round and almost to its underside (Lambert's equal-area projection): no seam,
# the same detail everywhere, and the same for every level of its mesh. Per texel a ray from outside to the middle finds the scan.
import glob, os, struct, subprocess, sys
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCANS, WORK, TEXPACK = sys.argv[sys.argv.index("--") + 1:][:3]
T, SS = 512, 2                                            # a stone's tile, rays a texel each way
# scan, which of its stones (by size, the largest first), how far it is worn round (0 .. 1)
SHAPES = [("moon_rock_03", 0, 0), ("namaqualand_stones_01", 2, 0), ("moon_rock_04", 0, 0), ("moon_rock_02", 0, 1),
          ("namaqualand_stones_01", 1, 0), ("namaqualand_rocks_01", 3, 0), ("namaqualand_rocks_01", 1, 0), ("namaqualand_stones_01", 4, 1)]
# the second look of each shape: another stone's colour and grain on it
SKINS = [("rock_09", 0), ("namaqualand_rocks_01", 1), ("stone_01", 0), ("namaqualand_stones_01", 0),
         ("namaqualand_rocks_01", 2), ("rock_07", 0), ("namaqualand_stones_01", 3), ("stone_01", 0)]
# the moon rocks are plain as clay from near by: another stone's grain on them
GRAIN = {0: ("namaqualand_rocks_01", 1), 2: ("rock_09", 0), 3: ("namaqualand_stones_01", 0)}
N = 16                                                    # a face's grid: N x N quads (stone_carpet.h kGrid)
F = np.array([[[1, 0, 0], [0, 0, -1], [0, 1, 0]], [[-1, 0, 0], [0, 0, 1], [0, 1, 0]], [[0, 1, 0], [1, 0, 0], [0, 0, -1]],
              [[0, -1, 0], [1, 0, 0], [0, 0, 1]], [[0, 0, 1], [1, 0, 0], [0, 1, 0]], [[0, 0, -1], [-1, 0, 0], [0, 1, 0]]], float)      # (stone_carpet.h make_stone)


def unit(a): return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-9)


def grid_dirs():
    t = np.tan((np.arange(N + 1) / N * 2 - 1) * 0.7853982)
    return unit(np.array([F[f][0] + F[f][1] * t[i] + F[f][2] * t[j] for f in range(6) for j in range(N + 1) for i in range(N + 1)]))


def far_dirs(ax):
    d = [(np.cos(i * 1.04719755), -0.10, np.sin(i * 1.04719755)) for i in range(6)] + [(np.cos((2 * i + 1) * 1.04719755), 1, np.sin((2 * i + 1) * 1.04719755)) for i in range(3)]
    return unit(np.array(d + [(0, 1, 0), (0, -1, 0)]) * ax)


def tile_dirs(n):
    p = (np.arange(n) + 0.5) / n * 2 - 1
    x, z = np.meshgrid(p, p); r = np.sqrt(x * x + z * z); k = np.minimum(1.0, 0.9995 / np.maximum(r, 1e-9)); x, z = x * k, z * k
    q = 1 - x * x - z * z
    return np.stack([2 * x * np.sqrt(q), 2 * q - 1, 2 * z * np.sqrt(q)], -1)


def frame(d):                                             # (smooth everywhere but straight down: stone_scan.glsl)
    a = 1 / np.maximum(1 + d[..., 1], 1e-3); b = -d[..., 0] * d[..., 2] * a
    return np.stack([1 - d[..., 0] ** 2 * a, -d[..., 0], b], -1), np.stack([b, -d[..., 2], 1 - d[..., 2] ** 2 * a], -1)


def blur(a, s):
    r = int(3 * s + 1); k = np.exp(-0.5 * (np.arange(-r, r + 1) / s) ** 2); k /= k.sum()
    for ax in (0, 1):
        p = [(0, 0)] * a.ndim; p[ax] = (r, r); b = np.pad(a, p, mode="edge")
        a = sum(w * np.take(b, np.arange(i, i + a.shape[ax]), axis=ax) for i, w in enumerate(k))
    return a


def picture(path, srgb):
    im = bpy.data.images.load(path); im.colorspace_settings.name = "Non-Color"
    w, h = im.size; a = np.empty(w * h * 4, np.float32); im.pixels.foreach_get(a); bpy.data.images.remove(im)
    a = a.reshape(h, w, 4)[:, :, :3].astype(float)
    return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4) if srgb else a


def look_up(tex, uv):
    h, w = tex.shape[:2]; x, y = uv[..., 0] % 1 * w - 0.5, uv[..., 1] % 1 * h - 0.5
    i, j = np.floor(x).astype(int), np.floor(y).astype(int); a, b = (x - i)[..., None], (y - j)[..., None]
    g = lambda jj, ii: tex[jj % h, ii % w]
    return (g(j, i) * (1 - a) + g(j, i + 1) * a) * (1 - b) + (g(j + 1, i) * (1 - a) + g(j + 1, i + 1) * a) * b


class Scan:
    """One scanned stone: its middle on the origin, 1 across, y up."""
    def __init__(s, me, folder):
        me.calc_loop_triangles()
        co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
        s.tri = np.empty(len(me.loop_triangles) * 3, int); me.loop_triangles.foreach_get("vertices", s.tri); s.tri = s.tri.reshape(-1, 3)
        lt = np.empty(len(me.loop_triangles) * 3, int); me.loop_triangles.foreach_get("loops", lt); lt = lt.reshape(-1, 3)
        uv = np.empty(len(me.loops) * 2); me.uv_layers[0].data.foreach_get("uv", uv); s.uv = uv.reshape(-1, 2)[lt]
        s.p = np.stack([co[:, 0], co[:, 2], -co[:, 1]], 1)
        s.colour = picture(glob.glob(os.path.join(folder, "textures", "*_diff_*"))[0], True)
        s.normal = picture(glob.glob(os.path.join(folder, "textures", "*_nor_gl_*"))[0], False)
        s.p -= 0.5 * (s.p.min(0) + s.p.max(0))
        for _ in range(8):                                # (the box of the finest mesh is the measure: make_stone)
            s.tree(); q = grid_dirs(); q = q * s.cast(q)[0][:, None]; lo, hi = q.min(0), q.max(0)
            s.p = (s.p - 0.5 * (lo + hi)) / max(hi[0] - lo[0], hi[2] - lo[2])
        s.tree()

    def tree(s): s.bvh = BVHTree.FromPolygons([Vector(v) for v in s.p], s.tri.tolist())

    def cast(s, d):
        flat = d.reshape(-1, 3); r = np.zeros(len(flat)); f = np.zeros(len(flat), int)
        for i, v in enumerate(flat):
            v = Vector(v); hit = s.bvh.ray_cast(v * 4, -v)
            if hit[0] is None: hit = s.bvh.find_nearest(v * 0.3)
            r[i] = max(hit[0].dot(v), 0.02); f[i] = hit[2]
        return r.reshape(d.shape[:-1]), f.reshape(d.shape[:-1])

    def star(s):
        ok = 0; ds = tile_dirs(40).reshape(-1, 3)
        for v in ds:
            v = Vector(v); a, b = s.bvh.ray_cast(v * 4, -v), s.bvh.ray_cast(Vector((0, 0, 0)), v)
            ok += a[0] is not None and b[0] is not None and abs(a[3] + b[3] - 4) < 0.01
        return ok / len(ds)

    def bake(s):
        d = tile_dirs(T * SS); r, f = s.cast(d); q = d * r[..., None]
        A, B, C = (s.p[s.tri[f][..., i]] for i in range(3)); e1, e2, w = B - A, C - A, q - A
        dot = lambda a, b: (a * b).sum(-1)
        a, b, c = dot(e1, e1), dot(e1, e2), dot(e2, e2); m = np.maximum(a * c - b * b, 1e-20)
        v = np.clip((c * dot(w, e1) - b * dot(w, e2)) / m, 0, 1); t = np.clip((a * dot(w, e2) - b * dot(w, e1)) / m, 0, 1)
        U = s.uv[f]; uv = U[..., 0, :] * (1 - v - t)[..., None] + U[..., 1, :] * v[..., None] + U[..., 2, :] * t[..., None]
        # the surface's own normal, smoothed over its triangles, with the scan's fine one on it
        fn = np.cross(s.p[s.tri[:, 1]] - s.p[s.tri[:, 0]], s.p[s.tri[:, 2]] - s.p[s.tri[:, 0]])
        key = np.round(s.p * 1e5).astype(np.int64); _, inv = np.unique(key, axis=0, return_inverse=True); inv = inv.reshape(-1)
        vn = np.zeros((inv.max() + 1, 3))
        for i in range(3): np.add.at(vn, inv[s.tri[:, i]], fn)
        vn = unit(vn)[inv]; N = s.tri[f]
        n = unit(vn[N[..., 0]] * (1 - v - t)[..., None] + vn[N[..., 1]] * v[..., None] + vn[N[..., 2]] * t[..., None])
        du, dv = U[..., 1, :] - U[..., 0, :], U[..., 2, :] - U[..., 0, :]; det = du[..., 0] * dv[..., 1] - dv[..., 0] * du[..., 1]
        sg = np.where(det < 0, -1.0, 1.0)[..., None]
        tx = (e1 * dv[..., 1:2] - e2 * du[..., 1:2]) * sg; tx = unit(tx - n * dot(tx, n)[..., None]); ty = np.cross(n, tx) * sg
        nm = look_up(s.normal, uv) * 2 - 1
        n = unit(tx * nm[..., 0:1] + ty * nm[..., 1:2] + n * np.maximum(nm[..., 2:3], 0.05))
        X, Y = frame(d); k = dot(n, d)[..., None]; n = unit(np.where(k < 0.08, n + d * (0.08 - k), n))
        half = lambda a: a.reshape((T, SS, T, SS) + a.shape[2:]).mean((1, 3))
        return half(r), half(look_up(s.colour, uv)), np.stack([half(dot(n, X)), half(dot(n, Y))], -1)


def tilt_of(r):
    """The fine normal's two numbers from the distance alone (for a shape that was worn round)."""
    d = tile_dirs(T); q = d * r[..., None]
    n = np.cross(np.gradient(q, axis=1), np.gradient(q, axis=0)); n = unit(n * np.sign((n * d).sum(-1))[..., None])
    X, Y = frame(d); return np.stack([(n * X).sum(-1), (n * Y).sum(-1)], -1)


def sphere_mean(r, d, at, deg):                           # the distance, averaged over a cap round each direction
    k = np.exp((at @ d.reshape(-1, 3)[::7].T - 1) / (1 - np.cos(np.radians(deg)))); return (k @ r.reshape(-1)[::7]) / k.sum(1)


def scans():
    out = {}
    for name in sorted({s[0] for s in SHAPES} | {s[0] for s in SKINS}):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=glob.glob(os.path.join(SCANS, name, "*.gltf"))[0]); parts = []
        for ob in [o for o in bpy.data.objects if o.type == "MESH" and "LOD" not in o.name.replace("LOD0", "")]:
            ob.data.transform(ob.matrix_world); parts.append(ob.data)
        size = lambda m: float(np.prod(np.ptp(np.array([v.co for v in m.vertices]), axis=0)))
        for i, m in enumerate(sorted(parts, key=size, reverse=True)): out[name, i] = Scan(m, os.path.join(SCANS, name))
        print("SCAN", name, len(parts), ["%.2f" % out[name, i].star() for i in range(len(parts))], flush=True)
    return out


def grain_of(c):
    """The fine light and dark of a photograph (natural log), and how strong it is over the stone's upper side."""
    g = np.log(np.maximum(c.mean(-1), 1e-3)); g = g - blur(g, 14.0); d = tile_dirs(len(g))
    return g, g[d[..., 1] > -0.2].std()


def even(c, r, other=None):
    """A photograph's colour round a mean of 0.22: its wide light and dark evened out, half its own hue, the pits darker, and its grain
    as strong as every other stone's (other: a photograph that lends its own)."""
    if other is not None: g, s = grain_of(other); c = c * np.exp(g * 0.22 / s)[..., None]
    g, s = grain_of(c); c = c * np.exp(g * (np.clip(0.26 / s, 0.75, 2.2) - 1))[..., None]
    g = c.mean(-1); wide = blur(g, 45.0); c = c * (g.mean() / np.maximum(wide, 1e-3))[..., None] ** 0.75
    c = c / c.reshape(-1, 3).mean(0); g = c.mean(-1, keepdims=True); c = g + (c - g) * 0.6
    pit = (r - blur(r, 7.0)) / 0.012; c = np.clip(c, 0.25, 2.6) * (1 + 0.28 * np.clip(pit, -1.6, 0.9))[..., None]
    return 0.22 * c / c.mean()


def run():
    os.makedirs(WORK, exist_ok=True); S = scans(); baked = {}
    def bake(k):
        if k not in baked:
            keep = os.path.join(WORK, "bake_%s_%d.npz" % k)      # (minutes of rays: kept, so that a change of the colours alone is quick)
            if not os.path.exists(keep): np.savez(keep, *S[k].bake())
            with np.load(keep) as z: baked[k] = [z[f] for f in z.files]
        return baked[k]
    radius, far, tiles = [], [], [None] * 16; d = tile_dirs(T)
    for k, (name, i, worn) in enumerate(SHAPES):
        s = S[name, i]; r, c, n = bake((name, i)); at = grid_dirs()
        def dist(q):
            a = s.cast(q)[0]
            return a if not worn else (sphere_mean(r, d, q, 17.0) * (1 + 0.12 * (a / sphere_mean(r, d, q, 5.0) - 1)))
        g = dist(at); ax = 0.5 * np.ptp(at * g[:, None], axis=0); fd = far_dirs(ax)
        if worn:
            wide = sphere_mean(r, d, d.reshape(-1, 3)[:: 1].reshape(-1, 3)[np.arange(T * T).reshape(T, T)[::8, ::8].reshape(-1)], 17.0).reshape(T // 8, T // 8)
            wide = blur(np.kron(wide, np.ones((8, 8))), 8.0); rr = wide * (1 + 0.12 * (r / blur(r, 12.0) - 1))
            n = tilt_of(blur(rr, 1.5)) + 0.35 * (n - blur(n, 5.0)); r = rr
        o = bake(GRAIN[k]) if k in GRAIN else None
        if o: n = n + 0.6 * (o[2] - blur(o[2], 5.0))
        radius.append(g); far.append(fd * dist(fd)[:, None]); tiles[k] = (even(c, r, o and o[1]), n)
        sk = SKINS[k]; r2, c2, n2 = bake(sk); fine = (0.45 if worn else 1.0) * (n2 - blur(n2, 5.0))
        tiles[8 + k] = (even(c2, 0.5 * r + 0.5 * r2 if not worn else r), blur(n, 2.5) + fine)
        print("STONE", k, name, "half height %.3f" % ax[1], flush=True)
    with open(os.path.join(ROOT, "src", "engine", "stone_shapes.inl"), "w", newline="\n") as f:
        f.write("// WRITTEN BY tools/rocks/make_stones.py from photo-scanned stones - do not edit. Per shape: the surface's distance from the\n"
                "// middle (1/10000 of the width) at the 17 x 17 points of each of the six faces of make_stone's grid; the distant shell's points.\n")
        f.write("inline constexpr uint16_t kStoneRadius[8][1734] = {\n")
        for g in radius:
            v = np.round(g * 10000).astype(int); f.write("{\n" + "".join(",".join(map(str, v[i:i + 34])) + ",\n" for i in range(0, 1734, 34)) + "},\n")
        f.write("};\ninline constexpr int16_t kStoneFar[8][33] = {\n")
        for p in far: f.write("{" + ",".join(map(str, np.round(p.reshape(-1) * 10000).astype(int))) + "},\n")
        f.write("};\n")
    head, body = None, b""
    for what, fmt, flag in ((0, 3, "--srgb"), (1, 5, "--linear")):
        a = np.zeros((4 * T, 4 * T, 3))
        for k in range(16):
            t = tiles[k][what]
            if what == 0: t = np.where(t <= 0.0031308, t * 12.92, 1.055 * np.maximum(t, 1e-6) ** (1 / 2.4) - 0.055)
            else:                                         # (the packer brings every normal to length 1: it needs the third part too)
                t = t * np.minimum(1, 0.995 / np.maximum(np.linalg.norm(t, axis=-1, keepdims=True), 1e-6))
                t = 0.5 + 0.5 * np.concatenate([t, np.sqrt(1 - (t ** 2).sum(-1, keepdims=True))], -1)
            a[k // 4 * T:(k // 4 + 1) * T, k % 4 * T:(k % 4 + 1) * T] = t
        png = os.path.join(WORK, "stones_%s.png" % ("colour", "normal")[what])
        im = bpy.data.images.new("o", width=4 * T, height=4 * T, alpha=False); im.colorspace_settings.name = "Non-Color"
        im.pixels.foreach_set(np.concatenate([np.clip(a[::-1], 0, 1), np.ones((4 * T, 4 * T, 1))], 2).astype(np.float32).reshape(-1))      # (Blender writes the last row first)
        im.filepath_raw = png; im.file_format = "PNG"; im.save(); bpy.data.images.remove(im)
        r = subprocess.run([TEXPACK, "--max", str(4 * T), flag, "--force", str(fmt), png, png + ".vtex"], capture_output=True, text=True)
        v = open(png + ".vtex", "rb").read(); magic, w, h, mips, got = struct.unpack_from("<4s4I", v, 0)
        assert magic == b"VTX1" and w == h == 4 * T and got == fmt, (r.stdout, r.stderr)
        o = 48
        for m in range(mips):
            s = max(4 * T >> m, 1); nb = ((s + 3) // 4) ** 2 * (8 if fmt == 3 else 16)
            if s >= 4: body += v[o:o + nb]
            o += nb
    head = b"RKP1" + struct.pack("<5I", 4 * T, int(np.log2(4 * T)) - 1, 1, 16, 0)
    open(os.path.join(ROOT, "assets", "rocks", "stones_photo.bin"), "wb").write(head + body); print("WROTE", len(head + body))


run()

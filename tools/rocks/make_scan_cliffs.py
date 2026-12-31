# THE CLIFF WALLS FROM REAL CLIFFS (2026-12-28), second half: the pieces scan_cliffs_compose.py laid together become the
# kit's meshes and pictures. Run it after that one:
#
#   blender -b --python tools/rocks/make_scan_cliffs.py -- <scans folder> <work folder> [--only a,b] [--size 2048] [--preview]
#   blender -b --python tools/rocks/make_scan_cliffs.py -- <scans folder> <work folder> --pack build/vibe_texpack.exe
#
# Per piece, in <work>: <piece>.piece.npz - its three levels (RKF2's vertices), collision grid, the small bake every formation has
# (make_formations.py bake_piece: normal, height, occlusion, weight of the ground on its tops) - and two pictures at --size:
#   <piece>_colour.png  the photograph's colour, brought to one brightness (0.22, linear) and its large light and dark evened
#                       out, creases darkened by what the rock itself keeps from the sky; the game tints it for the place
# (The boulder kit's pieces, scan_boulders.py, go the same way: they come with their own numbers, triangles and picture sizes, and
# --pack knows them by that.)
#   <piece>_normal.png  the scan's own fine normal (its normal map on its own surface), seen from the front of the wall:
#                       stereographic, x along the wall, y up it (rock_breaker.glsl rk_scan has the way back)
import glob, os, sys, time
ARGS = sys.argv[sys.argv.index("--") + 1:]
sys.argv = sys.argv[:sys.argv.index("--")]
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import bmesh
import numpy as np
from mathutils.bvhtree import BVHTree
import make_formations as mf
from make_formations import log, coords, normals

SCANS_DIR, WORK = ARGS[0], ARGS[1]
SIZE = int(ARGS[ARGS.index("--size") + 1]) if "--size" in ARGS else 2048
ONLY = ARGS[ARGS.index("--only") + 1].split(",") if "--only" in ARGS else None
PREVIEW = "--preview" in ARGS
SCANS = ["coastal_cliff_01", "coastal_cliff_02", "namaqualand_cliff_02", "mountainside", "rock_face_01",
         "namaqualand_boulder_02", "namaqualand_boulder_03", "namaqualand_boulder_04", "namaqualand_boulder_05", "boulder_01",
         "namaqualand_boulder_06", "namaqualand_boulders_01", "coast_rocks_05", "rock_moss_set_01", "rock_moss_set_02", "rock_07", "rock_09"]   # (as in scan_cliffs_compose.py)
LODS = {"l": (52000, 12000, 2200), "m": (24000, 5600, 1050), "s": (9000, 2300, 480), "k": (40000, 9500, 1800), "b": (14000, 3500, 700)}      # (k: a sea stack, b: broken rock, both free on all sides)
TL = mf.CLIFF_TL
N0 = np.array([0.0, -np.cos(np.arctan(TL)), np.sin(np.arctan(TL))])        # (out of the wall, Blender axes)
UP = np.array([0.0, np.sin(np.arctan(TL)), np.cos(np.arctan(TL))])         # (up the wall)
UNWRAP = mf.unwrap
STEREO = 0.75                                                              # (rock_breaker.glsl has the same number)
STEREO_BOULDER = 0.5                                                       # (as wide as 37 degrees under level: a boulder is seen from below its widest part too; kRkBoulderStereo there)


def mesh_from(name, P, T, U=None, M=None, C=None):
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(P)); me.vertices.foreach_set("co", np.asarray(P, np.float32).reshape(-1))
    me.loops.add(T.size); me.loops.foreach_set("vertex_index", T.astype(np.int32).reshape(-1))
    me.polygons.add(len(T)); me.polygons.foreach_set("loop_start", np.arange(0, T.size, 3, dtype=np.int32))
    if M is not None: me.polygons.foreach_set("material_index", M.astype(np.int32))
    me.update(calc_edges=True)
    if U is not None:
        u = U.reshape(-1, 2).copy(); u[:, 1] = 1.0 - u[:, 1]               # (the file's v runs down)
        l = me.uv_layers.new(name="scan"); l.uv.foreach_set("vector", u.astype(np.float32).reshape(-1))
    if C is not None:
        a = me.attributes.new("gain", "FLOAT_VECTOR", "POINT"); a.data.foreach_set("vector", C.astype(np.float32).reshape(-1))
    ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob)
    return ob


def picture(path, colour):
    im = bpy.data.images.get(os.path.basename(path)) or bpy.data.images.load(path)
    im.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return im


def scan_file(name, kind): return glob.glob(os.path.join(SCANS_DIR, name, "textures", "%s_%s_*.jpg" % (name, kind)))[0]


def scan_material(name, kind):
    """kind 'colour': emits the photograph x the vertex's gain; 'normal': the scan's normal map on a plain surface."""
    m = bpy.data.materials.new(name + "_" + kind); m.use_nodes = True
    nt = m.node_tree; nt.nodes.clear(); out = nt.nodes.new("ShaderNodeOutputMaterial")
    uv = nt.nodes.new("ShaderNodeUVMap"); uv.uv_map = "scan"
    t = nt.nodes.new("ShaderNodeTexImage"); nt.links.new(uv.outputs[0], t.inputs[0])
    if kind == "colour":
        t.image = picture(scan_file(name, "diff"), True)
        g = nt.nodes.new("ShaderNodeAttribute"); g.attribute_name = "gain"
        x = nt.nodes.new("ShaderNodeVectorMath"); x.operation = "MULTIPLY"
        nt.links.new(t.outputs[0], x.inputs[0]); nt.links.new(g.outputs["Vector"], x.inputs[1])
        e = nt.nodes.new("ShaderNodeEmission"); nt.links.new(x.outputs[0], e.inputs[0]); nt.links.new(e.outputs[0], out.inputs[0])
    else:
        t.image = picture(scan_file(name, "nor_gl"), False)
        n = nt.nodes.new("ShaderNodeNormalMap"); n.uv_map = "scan"; nt.links.new(t.outputs[0], n.inputs["Color"])
        d = nt.nodes.new("ShaderNodeBsdfDiffuse"); nt.links.new(n.outputs[0], d.inputs["Normal"]); nt.links.new(d.outputs[0], out.inputs[0])
    return m


def gains(z, size):
    """Per point: what brings the photograph to 0.22 and one tint, its wide patches of light and dark mostly evened out."""
    from collections import defaultdict
    P, T, U, M = z["P"], z["T"], z["U"], z["M"]
    c = np.zeros((len(T), 3))
    for s in np.unique(M):
        im = picture(scan_file(SCANS[s], "diff"), True)
        k = bpy.data.images.new("small", 8, 8); bpy.data.images.remove(k)
        w, h = im.size; a = np.empty(w * h * 4, np.float32); im.pixels.foreach_get(a); a = a.reshape(h, w, 4)[:, :, :3]
        a = a[:h // 8 * 8, :w // 8 * 8].reshape(h // 8, 8, w // 8, 8, 3).mean((1, 3))      # (sRGB bytes as 0..1: averaged, then made linear)
        a = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
        q = M == s; m = U[q].mean(1) % 1.0
        c[q] = a[((1.0 - m[:, 1]) * a.shape[0]).astype(int) % a.shape[0], (m[:, 0] * a.shape[1]).astype(int) % a.shape[1]]
    Y = c @ np.array([0.2126, 0.7152, 0.0722])
    p = P[T]; ar = 0.5 * np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1)
    g = np.ones((len(P), 3)); cell = 0.25 * size / 16.0
    lo = P.min(0); n = (np.ptp(P[:, 0]) / cell + 3, np.ptp(P[:, 2]) / cell + 3); n = (int(n[0]), int(n[1]))
    ctr = p.mean(1)
    def smooth(a, it):
        for _ in range(it):
            b = np.pad(a, 1, mode="edge"); a = (b[1:-1, 1:-1] * 2 + b[:-2, 1:-1] + b[2:, 1:-1] + b[1:-1, :-2] + b[1:-1, 2:]) / 6.0
        return a
    for s in np.unique(M):
        q = M == s; ix = ((ctr[q, 0] - lo[0]) / cell).astype(int); iz = ((ctr[q, 2] - lo[2]) / cell).astype(int); k = iz * n[0] + ix
        W = smooth(np.bincount(k, ar[q], n[0] * n[1]).reshape(n[1], n[0]), 60) + 1e-9
        loc = np.stack([smooth(np.bincount(k, ar[q] * c[q, i], n[0] * n[1]).reshape(n[1], n[0]), 60) / W for i in range(3)], 2)
        mean = (c[q] * ar[q][:, None]).sum(0) / ar[q].sum(); my = float(mean @ np.array([0.2126, 0.7152, 0.0722]))
        ly = np.maximum(loc @ np.array([0.2126, 0.7152, 0.0722]), 0.15 * my)
        v = np.unique(T[q]); jx = ((P[v, 0] - lo[0]) / cell).astype(int); jz = ((P[v, 2] - lo[2]) / cell).astype(int)
        b = ly[jz, jx]
        amp = (0.22 / my) * np.clip(my / b, 0.4, 3.0) ** 0.65                # (two thirds of the wide light and dark gone)
        tint = mean / my                                                    # (the scan's own mean tint: 0.8 of it out - the place gives the colour)
        g[v] = amp[:, None] / tint[None, :] ** 0.8
        log("  %s: mean %.3f %.3f %.3f, gain %.2f" % (SCANS[s], *mean, float(np.median(amp))))
    return g


def upright(a): return a.reshape(-1, 3)


def tri_faces(me):
    a = np.empty(len(me.loops), dtype=np.int32); me.loops.foreach_get("vertex_index", a); return a.reshape(-1, 3)


def clean(ob):
    """No triangle without an area (the flattening cannot take one)."""
    bm = bmesh.new(); bm.from_mesh(ob.data)
    big = max(ob.dimensions)
    for _ in range(3):
        bmesh.ops.dissolve_degenerate(bm, dist=2e-4 * big, edges=bm.edges[:])
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
        thin = [f for f in bm.faces if f.calc_area() < 1e-7 * big * big]
        es = list({min(f.edges, key=lambda e: e.calc_length()) for f in thin})
        if not es: break
        bmesh.ops.collapse(bm, edges=es, uvs=False)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-9], context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(ob.data); bm.free(); ob.data.update()


def front_unwrap(ob, sink):
    """ONE CHART for all that can be seen of a wall: its front, flattened with the least stretch, filling the picture. What lies inside
    the hill (behind the plane by more than `sink`: back, sides) gets the texel in front of it - never seen, or a rim of rock at worst.
    Returns the front alone, with its unwrap: what the bakes are made on."""
    me = ob.data; co = coords(me); T = tri_faces(me)
    c = co[T].mean(1); behind = (c[:, 1] - c[:, 2] * TL)
    f = np.cross(co[T[:, 1]] - co[T[:, 0]], co[T[:, 2]] - co[T[:, 0]]); f /= np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-12)
    vis = (behind < sink * 1.02 + 0.10) & ~((f @ N0 < -0.75) & (behind > 0.3 * sink))
    # (its largest part, by shared edges)
    e = np.sort(np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1); fi = np.tile(np.arange(len(T)), 3)
    key = e[:, 0].astype(np.int64) * len(co) + e[:, 1]; o = np.argsort(key, kind="stable"); k = key[o]; same = k[1:] == k[:-1]
    a, b = fi[o][:-1][same], fi[o][1:][same]
    q = vis[a] & vis[b]; a, b = a[q], b[q]
    lab = np.arange(len(T))
    while True:
        m = np.minimum(lab[a], lab[b]); new = lab.copy(); np.minimum.at(new, a, m); np.minimum.at(new, b, m)
        new = new[new]
        if (new == lab).all(): break
        lab = new
    ids, cnt = np.unique(lab[vis], return_counts=True); vis &= lab == ids[np.argmax(cnt)]
    used, inv = np.unique(T[vis], return_inverse=True)
    fr = mesh_from("front", co[used], inv.reshape(-1, 3).astype(np.int32)); fm = fr.data
    sc = bpy.context.scene
    for x in sc.objects: x.select_set(False)
    fr.select_set(True); bpy.context.view_layer.objects.active = fr
    fm.uv_layers.new(name="bake")
    best = None
    for method in ("CONFORMAL", "MINIMUM_STRETCH"):
        bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
        kw = dict(iterations=120) if method == "MINIMUM_STRETCH" else {}
        bpy.ops.uv.unwrap(method=method, margin=0.0, **kw)
        bpy.ops.object.mode_set(mode="OBJECT")
        uv = np.empty(len(fm.loops) * 2); fm.uv_layers.active.uv.foreach_get("vector", uv); uv = uv.reshape(-1, 3, 2)
        ar = 0.5 * ((uv[:, 1, 0] - uv[:, 0, 0]) * (uv[:, 2, 1] - uv[:, 0, 1]) - (uv[:, 2, 0] - uv[:, 0, 0]) * (uv[:, 1, 1] - uv[:, 0, 1]))
        g = coords(fm)[tri_faces(fm)]; a3 = 0.5 * np.linalg.norm(np.cross(g[:, 1] - g[:, 0], g[:, 2] - g[:, 0]), axis=1)
        flip = float(min(a3[ar < 0].sum(), a3[ar > 0].sum()) / a3.sum())
        r = np.abs(ar) / np.maximum(a3, 1e-9); r /= np.abs(ar).sum() / a3.sum(); o = np.argsort(r); cum = np.cumsum(a3[o]) / a3.sum()
        lo5, hi5 = np.interp([0.05, 0.95], cum, r[o])
        log("  front, %s: %.2f %% of it folded, texels a square metre %.2f .. %.2f of the mean" % (method.lower(), 100 * flip, lo5, hi5))
        if best is None or (flip < 0.004 and lo5 > best[1]): best = (uv.copy(), lo5, ar.sum())
    uv, _, sgn = best
    if sgn < 0: uv[:, :, 0] *= -1.0                                        # (as seen from the front)
    # turned upright: x of the picture along the wall
    g = coords(fm)[tri_faces(fm)]; w = np.stack([g[:, :, 0], g @ UP], 2).reshape(-1, 2); q = uv.reshape(-1, 2)
    w0, q0 = w - w.mean(0), q - q.mean(0); A = np.linalg.svd(q0.T @ w0); R = A[0] @ A[2]
    q = q0 @ R; lo, hi = q.min(0), q.max(0)
    q = 0.006 + 0.988 * (q - lo) / (hi - lo)
    fm.uv_layers.active.uv.foreach_set("vector", q.astype(np.float32).reshape(-1)); fm.update()
    log("  the chart fills %.0f %% of the picture, %.1f x %.1f m of wall" % (100 * 0.5 * np.abs((lambda u: (u[:, 1, 0] - u[:, 0, 0]) * (u[:, 2, 1] - u[:, 0, 1]) - (u[:, 2, 0] - u[:, 0, 0]) * (u[:, 1, 1] - u[:, 0, 1]))(q.reshape(-1, 3, 2))).sum(), *np.ptp(w, 0)))
    # the whole mesh: the front's own, the rest by the nearest place of a fit of the picture over the wall
    full = np.zeros((len(T), 3, 2)); full[vis] = q.reshape(-1, 3, 2)
    X = np.c_[w, np.ones(len(w))]; K = np.linalg.lstsq(X, q, rcond=None)[0]
    h = co[T[~vis]]; hw = np.stack([h[:, :, 0], h @ UP, np.ones(h.shape[:2])], 2)
    full[~vis] = np.clip(hw @ K, 0.03, 0.97)
    l = me.uv_layers.new(name="bake"); l.uv.foreach_set("vector", full.astype(np.float32).reshape(-1)); me.update()
    return fr


def drum_unwrap(ob):
    """ONE CHART for a piece that stands free: cut open up its back, from the foot to the middle of its crown, and rolled out - u goes
    round it (0 and 1 the back, 0.5 the front), v up it. The flattening is the spring net of a rectangle with positive springs, which
    cannot fold; the springs are then eased where it is stretched. Returns the outside alone, with its unwrap."""
    import heapq
    me = ob.data; co = coords(me); T = tri_faces(me); zlo, zhi = co[:, 2].min(), co[:, 2].max()
    c = co[T].mean(1); rad = np.hypot(co[:, 0], co[:, 1]); wide = np.quantile(rad, 0.9)
    vis = (c[:, 2] > zlo + 0.02 * (zhi - zlo) + 0.1) & ~((c[:, 2] > 0.6 * zhi) & (rad[T].max(1) < 0.13 * wide))
    def edges_of(t): return np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]])
    e = edges_of(T); n = len(co); fi = np.tile(np.arange(len(T)), 3)
    key = np.minimum(e[:, 0], e[:, 1]).astype(np.int64) * n + np.maximum(e[:, 0], e[:, 1]); o = np.argsort(key, kind="stable"); same = key[o][1:] == key[o][:-1]
    a, b = fi[o][:-1][same], fi[o][1:][same]; q = vis[a] & vis[b]; a, b = a[q], b[q]; lab = np.arange(len(T))
    while True:
        m = np.minimum(lab[a], lab[b]); new = lab.copy(); np.minimum.at(new, a, m); np.minimum.at(new, b, m); new = new[new]
        if (new == lab).all(): break
        lab = new
    ids, cnt = np.unique(lab[vis], return_counts=True); vis &= lab == ids[np.argmax(cnt)]
    F = T[vis].copy()
    ue, first, k = np.unique(np.sort(edges_of(F), 1), axis=0, return_index=True, return_counts=True)
    rim = np.unique(ue[k == 1]); foot = rim[co[rim, 2] < 0.4 * zhi]; crown = rim[co[rim, 2] >= 0.4 * zhi]
    log("  drum: %d triangles, foot ring %d, crown ring %d, handles %d" % (len(F), len(foot), len(crown), (0 - (len(np.unique(F)) - len(ue) + len(F))) // 2))
    # the cut: the shortest way up the back
    nb = [[] for _ in range(n)]
    d = np.linalg.norm(co[ue[:, 0]] - co[ue[:, 1]], axis=1); off = np.abs(co[ue, 0]).mean(1) + np.maximum(-co[ue, 1].mean(1), 0.0) * 10.0
    for (i, j), w in zip(ue.tolist(), (d * (1.0 + 2.0 * off)).tolist()): nb[i].append((j, w)); nb[j].append((i, w))
    start = foot[np.argmin(np.abs(co[foot, 0]) + 10.0 * np.maximum(-co[foot, 1], 0))]; best = {int(start): 0.0}; prev = {}; heap = [(0.0, int(start))]; top = set(crown.tolist()); foots = set(foot.tolist())
    while heap:
        dd, i = heapq.heappop(heap)
        if dd > best[i]: continue
        if i in top: end = i; break
        for j, w in nb[i]:
            if j in foots: continue
            if dd + w < best.get(j, 1e30): best[j] = dd + w; prev[j] = i; heapq.heappush(heap, (dd + w, j))
    path = [end]
    while path[-1] != start: path.append(prev[path[-1]])
    path = path[::-1]; up = set(zip(path[:-1], path[1:])); on = set(path)
    # the points of the cut, twice: the faces to its right (seen from outside, looking up) get the second one
    by = {}
    for f in np.nonzero(np.isin(F, path).any(1))[0].tolist():
        for v in F[f].tolist():
            if v in on: by.setdefault(v, []).append(f)
    twin = {v: n + i for i, v in enumerate(path)}; src = np.concatenate([np.arange(n), np.array(path)]); G = F.copy()
    for v, fs in by.items():
        side = {}; ring = {}
        for f in fs:
            t = F[f].tolist(); i = t.index(v); p_, q_ = t[(i + 1) % 3], t[(i + 2) % 3]             # (v -> p_ -> q_)
            for w in (p_, q_):
                if (v, w) not in up and (w, v) not in up: ring.setdefault(w, []).append(f)
            for x, y in ((v, p_), (q_, v)):
                if (x, y) in up: side[f] = 0
                elif (y, x) in up: side[f] = 1
        todo = list(side)
        while todo:
            f = todo.pop()
            for fs2 in ring.values():
                if f in fs2:
                    for g in fs2:
                        if g not in side: side[g] = side[f]; todo.append(g)
        for f in fs:
            if side.get(f, 0) == 1: G[f][F[f] == v] = twin[v]
    used, inv = np.unique(G, return_inverse=True); G = inv.reshape(-1, 3); P = co[src[used]]; N = len(P)
    pos = {int(x): i for i, x in enumerate(used)}
    left = np.array([pos[v] for v in path if v in pos]); right = np.array([pos[twin[v]] for v in path if twin[v] in pos])
    isfoot = np.isin(src[used], foot); iscrown = np.isin(src[used], crown)
    E = edges_of(G); A3 = P[G]; area = 0.5 * np.linalg.norm(np.cross(A3[:, 1] - A3[:, 0], A3[:, 2] - A3[:, 0]), axis=1)
    def cot(i, j, k):
        x, y = P[G[:, i]] - P[G[:, k]], P[G[:, j]] - P[G[:, k]]
        return (x * y).sum(1) / np.maximum(np.linalg.norm(np.cross(x, y), axis=1), 1e-9)
    w = 0.5 * np.concatenate([cot(0, 1, 2), cot(1, 2, 0), cot(2, 0, 1)]); w = np.clip(w, 0.06, 6.0)
    def solve(fix, val, x, w):
        I, J = E[:, 0], E[:, 1]; free = ~fix
        D = np.bincount(I, w, N) + np.bincount(J, w, N); x = np.where(fix, val, x)
        def mul(y): return D * y - np.bincount(I, w * y[J], N) - np.bincount(J, w * y[I], N)
        r = -mul(x) * free; z = r / D; p = z.copy(); rz = r @ z; r0 = np.sqrt(r @ r) + 1e-30
        for it in range(6000):
            Ap = mul(p) * free; al = rz / (p @ Ap); x += al * p; r -= al * Ap
            if np.sqrt(r @ r) < 1e-7 * r0: break
            z = r / D; rn = r @ z; p = z + (rn / rz) * p; rz = rn
        return x
    th = np.arctan2(P[:, 0], -P[:, 1]); u = 0.5 + th / (2 * np.pi); v = np.clip((P[:, 2] - zlo) / (zhi - zlo), 0, 1)
    fu = np.zeros(N, bool); fu[left] = fu[right] = True; vu = np.zeros(N); vu[left] = 1.0
    fv = isfoot | iscrown; vv = iscrown.astype(float); best = None
    for it in range(9):
        u = solve(fu, vu, u, w); v = solve(fv, vv, v, w)
        uv = np.stack([u, v], 1)[G]
        ar = 0.5 * ((uv[:, 1, 0] - uv[:, 0, 0]) * (uv[:, 2, 1] - uv[:, 0, 1]) - (uv[:, 2, 0] - uv[:, 0, 0]) * (uv[:, 1, 1] - uv[:, 0, 1]))
        r = np.maximum(ar, 1e-12) / area; r /= ar.sum() / area.sum(); o = np.argsort(r); cum = np.cumsum(area[o]) / area.sum(); lo5, hi5 = np.interp([0.05, 0.95], cum, r[o])
        fold = area[ar <= 0].sum() / area.sum()
        if best is None or lo5 > best[1]: best = (uv.copy(), lo5, hi5, fold)
        # (springs over places the picture is short on are loosened)
        s = np.bincount(G.reshape(-1), np.repeat(np.clip(r, 0.05, 20) * area, 3), N) / np.bincount(G.reshape(-1), np.repeat(area, 3), N)
        w = np.clip(w * np.clip(0.5 * (s[E[:, 0]] + s[E[:, 1]]), 0.2, 5.0) ** 0.5, 1e-3, 1e3)
    uv, lo5, hi5, fold = best
    log("  drum: %.2f %% of it folded, texels a square metre %.2f .. %.2f of the mean, %.0f m2 of rock" % (100 * fold, lo5, hi5, area.sum()))
    uv = 0.002 + 0.996 * uv
    fr = mesh_from("front", P, G.astype(np.int32)); fr.data.uv_layers.new(name="bake").uv.foreach_set("vector", uv.astype(np.float32).reshape(-1)); fr.data.update()
    full = np.zeros((len(T), 3, 2)); full[vis] = uv
    h = co[T[~vis]]; hu = 0.5 + np.arctan2(h[:, :, 0].mean(1), -h[:, :, 1].mean(1)) / (2 * np.pi)
    full[~vis, :, 0] = np.clip(hu, 0.01, 0.99)[:, None]; full[~vis, :, 1] = np.where(h[:, :, 2].mean(1) > 0.4 * zhi, 0.995, 0.005)[:, None]
    me.uv_layers.new(name="bake").uv.foreach_set("vector", full.astype(np.float32).reshape(-1)); me.update()
    return fr


def charts(ob, P):
    """Broken rock: seen from every side, so cut into charts as every other formation is. Returns a copy to bake on."""
    UNWRAP(ob, P); ob.data.uv_layers.active.name = "bake"
    fr = ob.copy(); fr.data = ob.data.copy(); fr.name = "front"; bpy.context.scene.collection.objects.link(fr)
    return fr


def outside(ob):
    """Without the closed hollows a fused body can hold (their walls look inward: a volume below nothing)."""
    me = ob.data; T = tri_faces(me) if len(me.loops) == 3 * len(me.polygons) else None
    bm = bmesh.new(); bm.from_mesh(me); seen = set(); parts = []
    for f in bm.verts:
        if f.index in seen: continue
        st = [f]; seen.add(f.index); part = []
        while st:
            x = st.pop(); part.append(x)
            for e in x.link_edges:
                y = e.other_vert(x)
                if y.index not in seen: seen.add(y.index); st.append(y)
        parts.append(part)
    def volume(part): return sum(f.calc_center_median().dot(f.normal) * f.calc_area() for f in {f for v in part for f in v.link_faces}) / 3.0
    big = max(len(p) for p in parts); drop = [p for p in parts if len(p) < 0.002 * big or volume(p) <= 0.0]
    bmesh.ops.delete(bm, geom=[v for p in drop for v in p], context="VERTS")
    bm.to_mesh(me); bm.free(); me.update()
    if drop: log("  %d closed hollows taken out, %d parts left" % (len(drop), len(parts) - len(drop)))


def bake_scan(low, high, mats, extr, extr2):
    """The colour and the fine normal onto level 0's unwrap; what a ray misses is taken from further off."""
    S = SIZE
    img = bpy.data.images.new("scanbake", width=S, height=S, alpha=False, float_buffer=True); img.colorspace_settings.name = "Non-Color"
    ml = mf.pos_material("sl", np.zeros(3), np.ones(3), img)
    low.data.materials.clear(); low.data.materials.append(ml)
    res = []
    for kind, bk in (("colour", "EMIT"), ("normal", "NORMAL")):
        for i, s in enumerate(mats): high.data.materials[i] = mats[s][kind]
        a = mf.bake_pass(bk, low, high, img, extr)
        miss = (a.max(2) <= 0.0) if kind == "colour" else (np.abs(a).max(2) < 1e-4)
        b = mf.bake_pass(bk, low, high, img, extr2)
        a[miss] = b[miss]
        still = (a.max(2) <= 0.0) if kind == "colour" else (np.abs(a).max(2) < 1e-4)
        res.append((a, still))
    bpy.data.images.remove(img); low.data.materials.clear(); bpy.data.materials.remove(ml)
    return res


def save_png(path, rgb):
    S = rgb.shape[0]
    im = bpy.data.images.new("out", width=S, height=S, alpha=False); im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(np.concatenate([np.clip(rgb, 0, 1), np.ones((S, S, 1))], 2).astype(np.float32).reshape(-1))
    im.filepath_raw = path; im.file_format = "PNG"; im.save(); bpy.data.images.remove(im)


def up2(a, S):
    while a.shape[0] < S: a = np.repeat(np.repeat(a, 2, 0), 2, 1); a = mf.blur(a, 1)
    return a


def piece(name):
    global SIZE
    t0 = time.time()
    z = dict(np.load(os.path.join(WORK, name + ".npz")))
    W, H, back = z["size"]; boulder = "num" in z; tier = "b" if boulder else name.split("_")[1][0]
    if boulder: SIZE = 2048 if z["own"] else 1024
    big = max(W, H)
    P = dict(style="blocks" if tier == "b" else "cliff", geo="scan", W=W, H=H, lods=tuple(int(x) for x in z["lods"]) if boulder else LODS[tier])
    # the game mesh: the closed bodies fused, and cut down
    body = mesh_from(name, z["CP"], z["CT"])
    mf.remesh(body, float(big / (330.0 if tier == "l" else 260.0)))
    if tier in "kb": outside(body)
    nb = len(body.data.loops) - 2 * len(body.data.polygons)
    log("%s: fused body %d triangles" % (name, nb))
    high = mesh_from(name + "_scan", z["P"], z["T"], z["U"], None, gains(z, big))
    names = [int(s) for s in np.unique(z["M"])]
    mats = {s: {k: scan_material(SCANS[s], k) for k in ("colour", "normal")} for s in names}
    for s in names: high.data.materials.append(mats[s]["colour"])
    high.data.polygons.foreach_set("material_index", np.searchsorted(names, z["M"]).astype(np.int32))
    high.data.polygons.foreach_set("use_smooth", np.ones(len(high.data.polygons), dtype=bool)); high.data.update()
    lo, hi = coords(body.data).min(0), coords(body.data).max(0)
    levels = []; made = []; src = body; bvh = None
    for target in P["lods"]:
        lod = mf.decimate(src, target); made.append(lod)
        if bvh is None:
            bvh = BVHTree.FromPolygons([v.co.copy() for v in lod.data.vertices], [tuple(p.vertices) for p in lod.data.polygons]); src = lod
            mf.BAKE = 512
            clean(lod)
            front = drum_unwrap(lod) if tier == "k" else charts(lod, P) if tier == "b" else front_unwrap(lod, 0.55 + 0.022 * W)
            mf.unwrap = lambda ob, P: None                           # (it has one)
            lod.hide_render = high.hide_render = True                # (what stands in the same place would take the light from the occlusion's rays)
            layers, hr = mf.bake_piece(front, body, name, P)           # (the small bake every formation has: from the fused body)
            high.hide_render = False; body.hide_render = True
            (col, cm), (nor, nm) = bake_scan(front, high, mats, float(np.clip(0.010 * big, 0.10, 0.35)), float(np.clip(0.06 * big, 0.6, 2.0)))
            body.hide_render = True; high.hide_render = True; front.hide_render = True
        levels.append(mf.game_mesh(lod.data, bvh, 1.0))
        log("  level %d: %d triangles, %d vertices" % (len(levels) - 1, len(levels[-1][1]), len(levels[-1][0])))
    # the pictures
    ao = up2(layers[2][0], SIZE)
    S = SIZE
    Y = col @ np.array([0.2126, 0.7152, 0.0722])
    log("  colour: missed %.2f %%, mean %.3f %.3f %.3f" % (100.0 * cm.mean(), *(col[~cm].mean(0))))
    n = nor * 2.0 - 1.0; n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6)
    if tier == "k":                                                      # (a stack: as seen from the side its u stands for - rk_scan turns it back)
        t = ((np.arange(S) + 0.5) / S * 2.0 - 1.0) * np.pi; ct, st = np.cos(t)[None], np.sin(t)[None]
        n = np.stack([n[:, :, 0] * ct + n[:, :, 1] * st, n[:, :, 1] * ct - n[:, :, 0] * st, n[:, :, 2]], 2)
    d = n @ N0; q = np.stack([n[:, :, 0], n @ UP], 2) / np.maximum(1.0 + d, 0.05)[:, :, None]
    if tier == "b": q = np.stack([n[:, :, 0], -n[:, :, 1]], 2) / np.maximum(1.0 + n[:, :, 2], 0.05)[:, :, None]      # (broken rock: as seen from above)
    k = STEREO_BOULDER if boulder else STEREO
    r = np.linalg.norm(q, axis=2, keepdims=True); q = q * np.minimum(1.0, 0.999 / k / np.maximum(r, 1e-6)) * k
    maps = [col[:, :, 0], col[:, :, 1], col[:, :, 2]]
    (r_, g_, b_), full = mf.spread(maps, ~cm, 20)
    col = np.stack([r_, g_, b_], 2); col[~full] = 0.22
    (qx, qy), fulln = mf.spread([q[:, :, 0], q[:, :, 1]], ~nm, 20); qx[~fulln] = 0; qy[~fulln] = 0
    col *= (0.45 + 0.55 * np.clip(ao / max(np.quantile(ao, 0.7), 0.3), 0.0, 1.15))[:, :, None]      # (the wide creases: the photograph was taken in even light)
    col *= 0.22 / float((col[full] @ np.array([0.2126, 0.7152, 0.0722])).mean())
    enc = np.where(col <= 0.0031308, col * 12.92, 1.055 * np.maximum(col, 1e-9) ** (1 / 2.4) - 0.055)
    save_png(os.path.join(WORK, name + "_colour.png"), enc)
    save_png(os.path.join(WORK, name + "_normal.png"), np.stack([0.5 + 0.5 * qx, 0.5 + 0.5 * qy, np.ones((S, S))], 2))
    cell = float(np.clip(max(hi[0] - lo[0], hi[1] - lo[1]) / 24.0, 0.08 if boulder else 0.4, 1.3))
    org, grid = mf.solid_grid(bvh, lo, hi, cell)
    np.savez(os.path.join(WORK, name + ".piece.npz"), org=np.array(org), cell=cell, grid=grid, hr=hr,
             **{"v%d" % i: l[0] for i, l in enumerate(levels)}, **{"i%d" % i: l[1] for i, l in enumerate(levels)},
             **{"bake%d%s" % (i, "ab"[j]): layers[i][j].astype(np.float32) for i in range(3) for j in range(2)})
    for o in made + [body, high, front]: o.hide_render = o is not made[0]
    if PREVIEW: look(made[0], name, os.path.join(WORK, name + "_colour.png"))
    for o in made + [body, high, front]:
        me = o.data; bpy.data.objects.remove(o); bpy.data.meshes.remove(me)
    log("%s: done in %.0f s, box %.1f x %.1f x %.1f m" % (name, time.time() - t0, *(hi - lo)))


def look(ob, name, colour):
    """The finished level 0 under a sun, with its pictures (Cycles)."""
    sc = bpy.context.scene
    m = bpy.data.materials.new("look"); m.use_nodes = True; nt = m.node_tree
    b = nt.nodes["Principled BSDF"]; b.inputs["Roughness"].default_value = 0.9
    t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(colour, check_existing=False); nt.links.new(t.outputs[0], b.inputs["Base Color"])
    ob.data.materials.clear(); ob.data.materials.append(m)
    ob.data.polygons.foreach_set("material_index", np.zeros(len(ob.data.polygons), np.int32))
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 5.0; sun.data.angle = 0.01; sun.rotation_euler = (0.9, 0.0, -0.75); sc.collection.objects.link(sun)
    sc.world.use_nodes = True; sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.7, 1.0, 1); sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    sc.cycles.samples = 48; sc.render.resolution_x = 1100; sc.render.resolution_y = 800
    co = coords(ob.data); lo, hi = co.min(0), co.max(0); c = 0.5 * (lo + hi); r = float(np.linalg.norm(hi - lo))
    from mathutils import Vector
    for tag, d in (("f", Vector((0.12, -1.0, 0.05))), ("s", Vector((-0.75, -0.8, 0.0)))):
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam)
        cam.location = Vector(c) + d.normalized() * r * 1.05; cam.rotation_euler = (Vector(c) - cam.location).to_track_quat("-Z", "Y").to_euler()
        sc.camera = cam; sc.render.filepath = os.path.join(WORK, name + "_look_" + tag + ".png"); bpy.ops.render.render(write_still=True); bpy.data.objects.remove(cam)
    bpy.data.objects.remove(sun); ob.data.materials.clear()


def pack(texpack):
    """All pieces into the game's three files (engine/cliff_assets.h): large, medium, stack, small, broken rock - the last two four to a picture."""
    import struct, subprocess
    names = [f[:-10] for f in os.listdir(WORK) if f.endswith(".piece.npz")]
    first = np.load(os.path.join(WORK, names[0] + ".npz")); files = "scans"
    if "num" in first:                                                    # (the boulder kit: scan_boulders.py's order, those with a picture of their own first)
        num = {n: (int(np.load(os.path.join(WORK, n + ".npz"))["num"]), int(np.load(os.path.join(WORK, n + ".npz"))["own"])) for n in names}
        names.sort(key=lambda n: num[n][0]); own = [n for n in names if num[n][1]]; small = names[len(own):]
        assert not any(num[n][1] for n in small), "those with a picture of their own come first"
        out = os.path.join(mf.ROOT, "assets", "rocks"); files = "boulders"
    else:
        names.sort(key=lambda n: ("lmksb".index(n.split("_")[1][0]), n))
        small = [n for n in names if n.split("_")[1][0] in "sb"]; own = names[:len(names) - len(small)]
        assert len(small) == 8 and small[-4][5] == "b" and [n[5] for n in own].count("k") == 3 == len([n for n in own[-3:] if n[5] == "k"]), "engine/cliff_assets.h kScanSmall, kScanStacks, kScanBlocks"
        out = os.path.join(mf.ROOT, "assets", "cliffs")
    # the meshes (RKF2) and the small bake (RKB1), as make_formations.py main() writes them
    blob = bytearray(b"RKF2" + struct.pack("<I", len(names))); bake = []; ranges = []
    for n in names:
        z = np.load(os.path.join(WORK, n + ".piece.npz"))
        blob += struct.pack("<24sI", n.encode("ascii"), 3)
        for i in range(3):
            v, k = z["v%d" % i], z["i%d" % i]
            blob += struct.pack("<II6f", len(v), k.size, *v[:, 0:3].min(0), *v[:, 0:3].max(0)) + v.tobytes() + k.tobytes()
        g = z["grid"]
        blob += struct.pack("<4f3I", *z["org"], float(z["cell"]), *g.shape) + np.ascontiguousarray(g.transpose(2, 1, 0)).tobytes()
        bake += [(z["bake%da" % i].astype(np.float64), z["bake%db" % i].astype(np.float64)) for i in range(3)]; ranges.append(float(z["hr"]))
    open(os.path.join(out, files + ".rockf"), "wb").write(blob)
    bake += mf.breaker_pattern(512)
    bb = bytearray(b"RKB1" + struct.pack("<4I", 512, len(bake), mf.BAKE_MIPS, len(names)) + struct.pack("<%df" % len(names), *ranges))
    for a, b in bake: bb += mf.bc5_mips(a, b)
    open(os.path.join(out, files + "_bake.bin"), "wb").write(bb)
    # the photographs (RKP1): made into blocks by the game's own packer; a picture's first row is v = 0
    def rgb(n, k):
        im = bpy.data.images.load(os.path.join(WORK, "%s_%s.png" % (n, k)), check_existing=False); im.colorspace_settings.name = "Non-Color"
        S = im.size[0]; a = np.empty(S * S * 4, np.float32); im.pixels.foreach_get(a); bpy.data.images.remove(im)
        return a.reshape(S, S, 4)[:, :, :3]
    layers = [[n] for n in own] + [small[i:i + 4] for i in range(0, len(small), 4)]
    data = {"colour": b"", "normal": b""}; mips = 0
    for k, fmt, flag in (("colour", 3, "--srgb"), ("normal", 5, "--linear")):
        for i, l in enumerate(layers):
            if len(l) == 1: a = rgb(l[0], k)
            else:
                a = np.zeros((SIZE, SIZE, 3), np.float32); h = SIZE // 2
                for q, n in enumerate(l):
                    b = rgb(n, k)
                    if b.shape[0] == SIZE:
                        if k == "colour": b = np.sqrt(0.25 * (b[0::2, 0::2] ** 2 + b[1::2, 0::2] ** 2 + b[0::2, 1::2] ** 2 + b[1::2, 1::2] ** 2))
                        else: b = 0.25 * (b[0::2, 0::2] + b[1::2, 0::2] + b[0::2, 1::2] + b[1::2, 1::2])
                    a[(q // 2) * h:(q // 2 + 1) * h, (q % 2) * h:(q % 2 + 1) * h] = b
            png = os.path.join(WORK, "layer%d_%s.png" % (i, k)); save_png(png, a[::-1])      # (Blender writes the last row first)
            r = subprocess.run([texpack, "--max", str(SIZE), flag, "--force", str(fmt), png, png + ".vtex"], capture_output=True, text=True)
            log(r.stdout.strip().splitlines()[-1] if r.stdout else r.stderr)
            v = open(png + ".vtex", "rb").read()
            magic, w, h2, mips, f = struct.unpack_from("<4s4I", v, 0)
            assert magic == b"VTX1" and w == SIZE and h2 == SIZE and f == fmt, (magic, w, h2, f)
            block = 8 if fmt == 3 else 16; o = 48
            for m in range(mips):
                s = max(SIZE >> m, 1); nb = (s + 3) // 4 * ((s + 3) // 4) * block
                if s >= 4: data[k] += v[o:o + nb]
                o += nb
            assert o == len(v)
    mips = int(np.log2(SIZE)) - 1
    ph = b"RKP1" + struct.pack("<5I", SIZE, mips, len(layers), len(names), len(own)) + data["colour"] + data["normal"]
    open(os.path.join(out, files + "_photo.bin"), "wb").write(ph)
    log("packed %d pieces: meshes %.1f MB, bake %.1f MB, photographs %.1f MB" % (len(names), len(blob) / 1e6, len(bb) / 1e6, len(ph) / 1e6))


def run():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if "--pack" in ARGS: return pack(os.path.abspath(ARGS[ARGS.index("--pack") + 1]))
    todo = [f[:-4] for f in sorted(os.listdir(WORK)) if f.endswith(".npz") and not f.endswith(".piece.npz")]
    for n in todo:
        if ONLY is None or n in ONLY: piece(n)


run()

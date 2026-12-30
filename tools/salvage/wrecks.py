"""The wrecks of Westvale Auto Salvage, made out of the game's own cars (assets/<car>/body.mesh, wheel.mesh).
Each is stripped (bonnet, doors, glass, wheels), thinned out, bent - a crushed roof, a folded nose, a dented side, or flattened, or
pressed into a bale - and written as a DESIGN of the place package: on the GPU once, standing in the yard many times
(make_salvage.py writes the `plot` lines). Run by make_salvage.py; alone, for one of them:
    blender -b --factory-startup --python tools/salvage/wrecks.py -- saloon
Game space: x right, y up, front -z, origin on the ground under the middle. Metres.
uv is not a texture's: u = how worn the metal is there (bent, an edge, low on the body: 0..1), v = how much dirt lies in it (0..1).
shaders/wreck_finish.glsl draws paint, primer and rust from it. Sets: s the wreck, p what is small or inside (near only), l1 a plain
one, l2 the plainest (all of them in one model from far off).
"""
import json, math, sys
from pathlib import Path
import numpy as np
import bpy

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'levels/city/places/westvale_salvage'

# what each of a car's materials is on a wreck; what is not here is dropped (dials, screens)
MAT = {'s_paint': 'paint', 's_paint_dark': 'dark', 's_carbon': 'dark', 's_metal': 'metal', 's_rubber': 'rubber', 's_glass': 'glass', 's_seat': 'seat',
       's_dash': 'trim', 's_light': 'lens', 's_light_lens': 'lens', 's_light_drl': 'lens', 's_light_red': 'lens_r', 's_light_brake': 'lens_r',
       's_light_amber': 'lens_a', 's_rust': 'dark', 's_primer': 'metal'}
WHEEL = {'s_tyre': 'rubber', 's_rubber': 'rubber', 's_rim': 'metal', 's_metal': 'metal', 's_brake': 'dark', 's_caliper': 'dark', 's_paint_dark': 'metal', 's_carbon': 'dark'}
INSIDE = {'rubber', 'seat', 'trim', 'lens', 'lens_r', 'lens_a'}


# ------------------------------------------------------------------ meshes: (n, 3, 3) corners per material
def read_mesh(path):
    out, name, rows, left = {}, None, [], 0
    with open(path) as f:
        for line in f:
            if line.startswith('mesh '):
                if name: out.setdefault(name, []).append(np.array(rows, float))
                name, rows = line.split()[1], []
            elif line[0] in '-0123456789':
                rows.append([float(x) for x in line.split()[:3]])
    if name: out.setdefault(name, []).append(np.array(rows, float))
    return {k: np.concatenate(v).reshape(-1, 3, 3) for k, v in out.items() if sum(map(len, v))}


def weld(t, eps=2e-4):
    p = t.reshape(-1, 3)
    _, first, inv = np.unique(np.round(p / eps).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    v, f = p[first], inv.reshape(-1, 3)
    ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])
    return v, f[ok]


def thin(t, want):
    """Blender's edge collapse down to about `want` triangles."""
    if len(t) <= want or want <= 0: return t
    v, f = weld(t)
    me = bpy.data.meshes.new('t'); me.from_pydata(v.tolist(), [], f.tolist()); me.update()
    ob = bpy.data.objects.new('t', me); bpy.context.scene.collection.objects.link(ob)
    m = ob.modifiers.new('d', 'DECIMATE'); m.ratio = max(want / len(f), 0.01); m.use_collapse_triangulate = True
    bpy.context.view_layer.update()
    e = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()); me2 = e.to_mesh(); me2.calc_loop_triangles()
    vv = np.empty(len(me2.vertices) * 3); me2.vertices.foreach_get('co', vv)
    ff = np.empty(len(me2.loop_triangles) * 3, int); me2.loop_triangles.foreach_get('vertices', ff)
    out = vv.reshape(-1, 3)[ff.reshape(-1, 3)]
    e.to_mesh_clear(); bpy.data.objects.remove(ob); bpy.data.meshes.remove(me)
    return out


def dice(t, longest, rounds=5):
    """Every edge longer than `longest` halved, on both sides alike: sheet that is to be bent needs corners to bend at."""
    for _ in range(rounds):
        a, b, c = t[:, 0], t[:, 1], t[:, 2]
        L = np.stack([np.linalg.norm(b - a, axis=1), np.linalg.norm(c - b, axis=1), np.linalg.norm(a - c, axis=1)], 1) > longest
        n = L.sum(1)
        if not n.any(): break
        out = [t[n == 0]]
        for k in range(3):          # turned so that the long edges come first
            r = np.roll(np.arange(3), -k)
            one = (n == 1) & L[:, k]
            q = t[one][:, r]; m = (q[:, 0] + q[:, 1]) / 2
            out += [np.stack([q[:, 0], m, q[:, 2]], 1), np.stack([m, q[:, 1], q[:, 2]], 1)]
            two = (n == 2) & L[:, k] & L[:, (k + 1) % 3]
            q = t[two][:, r]; m = (q[:, 0] + q[:, 1]) / 2; w = (q[:, 1] + q[:, 2]) / 2
            out += [np.stack([m, q[:, 1], w], 1), np.stack([q[:, 0], m, w], 1), np.stack([q[:, 0], w, q[:, 2]], 1)]
        q = t[n == 3]; x, y, z = (q[:, 0] + q[:, 1]) / 2, (q[:, 1] + q[:, 2]) / 2, (q[:, 2] + q[:, 0]) / 2
        out += [np.stack([q[:, 0], x, z], 1), np.stack([x, q[:, 1], y], 1), np.stack([z, y, q[:, 2]], 1), np.stack([x, y, z], 1)]
        t = np.concatenate(out)
    return t


def cut(t, ax, at):
    """Every triangle that crosses the plane (axis ax = at) in two along it: a panel that is taken off leaves a clean edge."""
    s = t[..., ax] - at; pos = (s > 1e-5).sum(1); neg = (s < -1e-5).sum(1); x = (pos > 0) & (neg > 0); out = [t[~x]]
    for q, d in zip(t[x], s[x]):
        P, N = [], []
        for i in range(3):
            a, b, da, db = q[i], q[(i + 1) % 3], d[i], d[(i + 1) % 3]
            if da >= 0: P.append(a)
            if da <= 0: N.append(a)
            if da * db < 0: m = a + (b - a) * (da / (da - db)); P.append(m); N.append(m)
        for r in (P, N): out.append(np.array([(r[0], r[k], r[k + 1]) for k in range(1, len(r) - 1)]).reshape(-1, 3, 3))
    return np.concatenate(out)


def smooth(t, angle=44.0):
    """A normal per corner: the mean of the faces round it that turn from its own by less than `angle`."""
    v, inv = np.unique(np.round(t.reshape(-1, 3) / 2e-4).astype(np.int64), axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    fn = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); area = np.linalg.norm(fn, axis=1, keepdims=True)
    fu = fn / np.maximum(area, 1e-12)
    face = np.repeat(np.arange(len(t)), 3)
    order = np.argsort(inv, kind='stable'); start = np.searchsorted(inv[order], np.arange(len(v) + 1))
    N = np.repeat(fu, 3, axis=0); lim = math.cos(math.radians(angle))
    for i in range(len(v)):
        c = order[start[i]:start[i + 1]]
        if len(c) < 2: continue
        F = fu[face[c]]; W = (F @ F.T > lim) * area[face[c]].T
        n = W @ F; L = np.linalg.norm(n, axis=1, keepdims=True)
        N[c] = np.where(L > 1e-9, n / np.maximum(L, 1e-9), F)
    return N.reshape(-1, 3, 3)


# ------------------------------------------------------------------ noise: a value per lattice point, smooth between
def noise(p, seed=0.0):
    p = p + seed * np.array([13.1, 7.7, 3.3]); i = np.floor(p); f = p - i; f = f * f * (3 - 2 * f); s = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                h = np.sin((i[..., 0] + dx) * 127.1 + (i[..., 1] + dy) * 311.7 + (i[..., 2] + dz) * 74.7) * 43758.5453
                s = s + (h - np.floor(h)) * (f[..., 0] if dx else 1 - f[..., 0]) * (f[..., 1] if dy else 1 - f[..., 1]) * (f[..., 2] if dz else 1 - f[..., 2])
    return s


def noise3(p, seed): return np.stack([noise(p, seed), noise(p, seed + 5.3), noise(p, seed + 9.1)], -1) - 0.5
def ramp(x, a, b): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


# ------------------------------------------------------------------ a car in pieces (src/engine/car_damage.cpp piece_of)
class Car:
    def __init__(self, name):
        self.name = name
        js = json.loads((ROOT / 'assets' / name / 'car.json').read_text())
        self.r = js['wheel_radius']
        w = js['wheels']; self.w = np.array([w['front_left'], w['front_right'], w['rear_left'], w['rear_right']], float)
        self.seat = np.array(js.get('seat_driver', [-0.4, 1.0, 0.0]), float); self.hub = js.get('steering_hub', [-0.4, 0.9, -0.4])
        self.body = read_mesh(ROOT / 'assets' / name / 'body.mesh'); self.wheel = read_mesh(ROOT / 'assets' / name / 'wheel.mesh')
        p = np.concatenate([t.reshape(-1, 3) for t in self.body.values()]); self.lo, self.hi = p.min(0), p.max(0)
        side = self.body['s_paint'].reshape(-1, 3); self.hull = np.percentile(np.abs(side[(side[:, 1] < 0.8)][:, 0]), 98)
        self.zf, self.zr = self.w[:2, 2].mean(), self.w[2:, 2].mean()
        q = p[(np.abs(p[:, 0]) < 0.45) & (p[:, 2] > self.zf - 0.1) & (p[:, 2] < self.hub[2] - 0.5)]
        self.bonnet = q[:, 1].max() if len(q) and q[:, 1].max() < self.hub[1] + 0.3 else -1
        z = side[:, 2]; mid = np.abs(side[:, 0]) < 0.5      # (the bonnet's own height along the car: it falls toward the nose)
        self.hz = np.arange(self.lo[2], self.hi[2] + 0.1, 0.1); self.hy = np.array([side[mid & (np.abs(z - q) < 0.08)][:, 1].max(initial=0.0) for q in self.hz])
        s = self.seat; q = side[(side[:, 1] > s[1] - 0.45) & (side[:, 1] < s[1] + 0.25) & (side[:, 2] > s[2] + 0.15) & (side[:, 2] < s[2] + 1.0)]; self.flank = np.abs(q[:, 0]).max()      # (how far the side bulges where the mirrors are)
        self.belt = self.seat[1] - 0.12          # the lower edge of the windows
        self.roof = self.hi[1]

    def piece(self, t):
        c = t.mean(1); x, y, z = c.T; ax = np.abs(x); s = self.seat; yb = 0.5 * (self.w[0, 1] + self.w[2, 1]) + 0.55 * self.r
        out = np.full(len(t), 'body', dtype='<U8')
        wing = (z > self.zf - self.r - 0.12) & (z < s[2] - 1.05) & (y > yb) & (y < (self.bonnet - 0.10 if self.bonnet > 0 else yb + 0.45)) & (ax > self.hull - 0.28)
        out[wing] = np.where(x[wing] < 0, 'wing_l', 'wing_r')
        out[(ax < self.hull - 0.06) & (y > yb) & (z > self.hi[2] - 0.30) & (z > self.zr + self.r)] = 'boot'
        if self.bonnet > 0: out[(z > self.lo[2] + 0.22) & (z < self.hub[2] - 0.45) & (y > np.interp(z, self.hz, self.hy) - 0.13) & (y > yb) & (ax < self.hull - 0.10)] = 'bonnet'
        out[(z > self.zr + self.r + 0.12) & (y < yb)] = 'bump_r'
        out[(z < self.zf - self.r - 0.12) & (y < yb)] = 'bump_f'
        door = (y > 0.30) & (y < 2.4) & (z > s[2] - 1.05) & (z < s[2] + 0.50) & (ax > abs(s[0]) + 0.30)
        out[door] = np.where(x[door] < 0, 'door_l', 'door_r')
        mir = (ax > self.flank + 0.012) & (y > s[1] - 0.45) & (y < s[1] + 0.25) & (z > s[2] - 1.30) & (z < s[2] + 0.10)
        out[mir] = np.where(x[mir] < 0, 'mir_l', 'mir_r')
        return out

    def cuts(self, gone):
        """The planes the pieces that go are cut along."""
        s, P = self.seat, []; yb = 0.5 * (self.w[0, 1] + self.w[2, 1]) + 0.55 * self.r; g = set(gone)
        if g & {'door_l', 'door_r'}: P += [(2, s[2] - 1.05), (2, s[2] + 0.50), (1, 0.30), (0, abs(s[0]) + 0.30), (0, -abs(s[0]) - 0.30)]
        if 'bonnet' in g: P += [(2, self.lo[2] + 0.22), (2, self.hub[2] - 0.45), (0, self.hull - 0.10), (0, 0.10 - self.hull)]
        if g & {'wing_l', 'wing_r'}: P += [(2, s[2] - 1.05), (0, self.hull - 0.28), (0, 0.28 - self.hull), (1, yb)]
        if 'bump_f' in g: P += [(2, self.zf - self.r - 0.12), (1, yb)]
        if 'bump_r' in g: P += [(2, self.zr + self.r + 0.12), (1, yb)]
        if 'boot' in g: P += [(2, self.hi[2] - 0.30), (1, yb), (0, self.hull - 0.06), (0, 0.06 - self.hull)]
        return P

    def window(self, t):
        c = t.mean(1); n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        side = np.abs(n[:, 0]) > 0.6
        return np.where(side, np.where(c[:, 0] < 0, 'l', 'r'), np.where(c[:, 2] < self.seat[2] + 0.2, 'front', 'rear'))


def engine():
    """What stands under a bonnet that is gone: a block, its head, belt wheels, an air box, pipes. Round the origin, 0.7 m long."""
    T = {}
    def add(m, t): T.setdefault(m, []).append(np.asarray(t, float))
    add('dark', bar((-.24, -.30, -.30), (.24, .16, .30), .03)); add('metal', bar((-.17, .16, -.29), (.17, .27, .29), .035))
    for k in range(4): add('rubber', rod((-.10 + .07 * (k % 2), .27, -.21 + .14 * k), (-.10 + .07 * (k % 2), .33, -.21 + .14 * k), .022, 8))
    for x, y, r in ((0, -.12, .10), (.15, .05, .065), (-.16, .08, .05)): add('metal', rod((x, y, -.36), (x, y, -.31), r, 16)); add('rubber', rod((x, y, -.355), (x, y, -.325), r + .012, 16))
    for k in range(4): add('metal', pipe([(.24, .10, -.21 + .14 * k), (.33, .08, -.21 + .14 * k), (.37, -.05, -.19 + .13 * k), (.37, -.24, .02)], .024, 7))
    add('trim', bar((-.52, .02, -.12), (-.27, .24, .22), .04)); add('rubber', pipe([(-.38, .20, -.12), (-.36, .25, -.25), (-.2, .27, -.36), (.1, .24, -.44)], .035, 9))
    add('metal', rod((-.30, -.10, .10), (-.30, -.10, .32), .07, 14)); add('dark', bar((.28, .0, .22), (.52, .20, .40), .015))
    return {m: np.concatenate(v) for m, v in T.items()}


# ------------------------------------------------------------------ a few shapes (also make_salvage.py's: yard_kit.py has the rest)
def bar(lo, hi, bevel=0.0):
    lo, hi = np.array(lo, float), np.array(hi, float); b = min(bevel, 0.45 * (hi - lo).min()); out = []
    if b <= 0:
        P = lambda i, j, k: np.array([(lo, hi)[i][0], (lo, hi)[j][1], (lo, hi)[k][2]])
        for q in (((0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)), ((1, 0, 0), (0, 0, 0), (0, 1, 0), (1, 1, 0)), ((1, 0, 1), (1, 0, 0), (1, 1, 0), (1, 1, 1)),
                  ((0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0)), ((0, 1, 1), (1, 1, 1), (1, 1, 0), (0, 1, 0)), ((0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1))):
            a, c, d, e = (P(*x) for x in q); out += [(a, c, d), (a, d, e)]
        return np.array(out)
    def corner(s, ax):         # the corner s (+-1 each), on the face across axis ax
        return np.array([(hi[i] if s[i] > 0 else lo[i]) - (0 if i == ax else s[i] * b) for i in range(3)])
    for ax in range(3):
        u, v = (ax + 1) % 3, (ax + 2) % 3
        for sg in (-1, 1):
            q = []
            for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                s = [0, 0, 0]; s[ax], s[u], s[v] = sg, su, sv; q.append(corner(s, ax))
            if sg < 0: q.reverse()
            out += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
        for su in (-1, 1):       # the edges along ax
            for sv in (-1, 1):
                s0, s1 = [0, 0, 0], [0, 0, 0]; s0[ax], s1[ax] = -1, 1; s0[u] = s1[u] = su; s0[v] = s1[v] = sv
                q = [corner(s0, u), corner(s0, v), corner(s1, v), corner(s1, u)]
                if su * sv < 0: q.reverse()
                out += [(q[0], q[2], q[1]), (q[0], q[3], q[2])]
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                q = [corner((sx, sy, sz), a) for a in range(3)]
                out.append(tuple(q) if sx * sy * sz > 0 else tuple(reversed(q)))
    t = np.array(out); c = (lo + hi) / 2                      # (faces look out)
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); bad = ((t.mean(1) - c) * n).sum(1) < 0; t[bad] = t[bad][:, ::-1]
    return t


def pipe(pts, r, seg=8, caps=True):
    P = [np.array(p, float) for p in pts]; R = r if hasattr(r, '__len__') else [r] * len(P); rings = []; u = None
    for i, p in enumerate(P):
        d = P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]; d /= np.linalg.norm(d)
        if u is None: u = np.cross(d, (1, 0, 0) if abs(d[0]) < 0.8 else (0, 1, 0))
        u = u - d * (u @ d); u /= np.linalg.norm(u); w = np.cross(d, u)
        a = np.arange(seg) * 2 * math.pi / seg; rings.append(p + R[i] * (np.cos(a)[:, None] * u + np.sin(a)[:, None] * w))
    out = []
    for A, B in zip(rings, rings[1:]):
        A2, B2 = np.roll(A, -1, 0), np.roll(B, -1, 0); out += [np.stack([A, A2, B2], 1), np.stack([A, B2, B], 1)]
    if caps:
        for q, p, f in ((rings[0], P[0], 1), (rings[-1], P[-1], 0)):
            c = np.repeat(p[None], seg, 0); n = np.roll(q, -1, 0); out.append(np.stack([c, n, q] if f else [c, q, n], 1))
    return np.concatenate(out)


def rod(a, b, r, seg=12): return pipe([a, b], r, seg)


def turn(t, yaw=0.0, pitch=0.0, roll=0.0, at=(0, 0, 0)):
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    M = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]) @ np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]]) @ np.array([[cr, -sr, 0], [sr, cr, 0], [0, 0, 1]])
    return t @ M.T + np.array(at, float)


# ------------------------------------------------------------------ how a body bends: p -> moved p
def dents(car, rng, n, deep=0.085):
    """n blows from outside, each a hollow with a rim."""
    D = []
    for _ in range(n):
        z = rng.uniform(car.lo[2] + 0.2, car.hi[2] - 0.2); k = rng.integers(0, 4)
        if k < 2: c = np.array([(-1, 1)[k] * car.hull, rng.uniform(0.45, 0.95), z]); d = np.array([-(-1, 1)[k], -0.1, 0.0])
        elif k == 2: c = np.array([rng.uniform(-0.7, 0.7), car.bonnet if car.bonnet > 0 else 0.9, rng.uniform(car.lo[2] + 0.3, car.zf + 0.5)]); d = np.array([0, -1.0, 0])
        else: c = np.array([rng.uniform(-0.5, 0.5), car.roof, rng.uniform(-0.3, 1.0)]); d = np.array([0, -1.0, 0])
        D.append((c, d, rng.uniform(0.10, 0.34), rng.uniform(0.35, 1.0) * deep))
    def f(p):
        o = np.zeros_like(p)
        for c, d, r, h in D:
            q = ((p - c) ** 2).sum(-1) / r ** 2; o += d * (h * np.exp(-1.6 * q) - 0.25 * h * np.exp(-1.2 * (np.sqrt(q) - 1.35) ** 2 * 6))[..., None]
        return o
    return f


def bend(car, seed, roof=0.0, lean=0.0, nose=0.0, tail=0.0, side=None, hits=12):
    """roof: how much of the glass house's height is gone; nose, tail: metres pushed in; side: (left -1 | right 1, z, metres)."""
    rng = np.random.default_rng(seed); dn = dents(car, rng, hits); top = car.roof - car.belt; s = seed * 1.7
    def f(p):
        q = p.copy(); x, y, z = p[..., 0], p[..., 1], p[..., 2]
        if roof > 0:
            up = np.clip((y - car.belt) / top, 0, 1.2); m = roof * (0.62 + 0.76 * noise(p * [1.1, 0, 0.9], s))
            q[..., 1] -= up * top * np.clip(m, 0, 0.93)
            wave = (noise(p * [2.3, 1.1, 2.7], s + 1) - 0.5)
            q[..., 1] += up * roof * 0.16 * wave; q[..., 0] += up * (lean + roof * 0.34 * (noise(p * [0.9, 2.0, 1.1], s + 2) - 0.5)); q[..., 2] += up * roof * 0.22 * (noise(p * [1.3, 2.0, 0.9], s + 3) - 0.3)
        for push, z0, sg in ((nose, car.lo[2], 1), (tail, car.hi[2], -1)):
            if push <= 0: continue
            reach = 1.05 + push; u = np.clip(1 - np.abs(z - z0) / reach, 0, 1)      # 1 at the bumper, 0 behind the folds
            m = push * (0.75 + 0.5 * noise(np.stack([x * 1.3, y * 1.1, z * 0], -1), s + 4))
            q[..., 2] += sg * m * u ** 1.35
            fold = np.sin(u * 13 + 2.5 * noise(p * [1.7, 1.3, 0.6], s + 5)) * ramp(u, 0.05, 0.4) * push
            hood = ramp(y, 0.55, 0.85)
            q[..., 1] += fold * (0.16 * hood + 0.05) + 0.22 * push * hood * u * (1 - u) * 3
            q[..., 0] += np.sign(x) * np.abs(fold) * 0.10 * ramp(np.abs(x), 0.4, 0.9) + push * 0.18 * (noise(p * [1.1, 1.9, 1.7], s + 6) - 0.5) * u
        if side:
            sg, z0, d = side; g = np.exp(-((z - z0) / 0.75) ** 2) * np.exp(-((y - 0.62) / 0.55) ** 2) * ramp(x * sg, -0.3, car.hull)
            q[..., 0] -= sg * d * g * (0.8 + 0.4 * noise(p * 2.1, s + 7)); q[..., 1] += 0.10 * d * g * np.sin(z * 9)
        q += dn(p) + 0.022 * noise3(p * 2.9, s + 8) + 0.008 * noise3(p * 8.0, s + 9)
        return q
    return f


def flatten(car, seed, high=0.55):
    """Run through the flattener: a car as high as a table, bulged and folded, stacked by the dozen."""
    s = seed * 2.3
    def f(p):
        q = p.copy(); y = np.clip((p[..., 1] - car.lo[1]) / (car.roof - car.lo[1]), 0, 1)
        fold = noise(p * [2.1, 1.3, 2.3], s) - 0.5; crease = np.abs(noise(p * [1.4, 0.2, 1.1], s + 7) - 0.5) * 2      # (sharp valleys where the sheet broke)
        h = high * (0.66 + 0.62 * noise(p * [0.9, 0, 0.8], s + 1))
        q[..., 1] = h * (0.10 + 0.90 * ramp(y, -0.05, 1.0) ** 0.85) + 0.34 * high * fold * y - 0.40 * high * (1 - ramp(crease, 0.0, 0.32)) * ramp(y, 0.35, 0.8)
        out = 1 + 0.10 * np.sin(math.pi * y) + 0.04 * (noise(p * [0, 2, 1.7], s + 2) - 0.5)
        q[..., 0] = p[..., 0] * out + 0.16 * (y - 0.3) * (noise(p * [0.5, 1.3, 0.8], s + 3) - 0.5); q[..., 2] = p[..., 2] * (1 + 0.03 * y) + 0.18 * y * (noise(p * [0.9, 1.0, 0.4], s + 4) - 0.5)
        q += 0.105 * noise3(p * 3.3, s + 5) + 0.050 * noise3(p * 7.7, s + 6)
        q[..., 1] -= 0.13 * high * (1 - ramp(np.abs(noise(p * [4.3, 0.5, 3.7], s + 9) - 0.5), 0.0, 0.10)) * ramp(y, 0.3, 0.8)
        return q
    return f


def crushed(car, seed, size=(1.25, 0.85, 1.55)):
    """The press: the whole car folded like a cloth into a block, its skin on the outside of every fold."""
    s = seed * 3.1; W, H, L = size
    def zig(u, n): v = u * n; k = np.floor(v); r = v - k; return np.where(k % 2 == 0, r, 1 - r), k
    def f(p):
        a = (p - car.lo) / (car.hi - car.lo); a = np.clip(a + 0.05 * noise3(p * 2.2, s), 0, 1)
        z, k = zig(a[..., 2], 4.0); x, j = zig(np.clip(a[..., 0], 0, 0.9999), 2.0); y = a[..., 1]
        q = np.stack([(x - 0.5) * W * (0.99 - 0.05 * (k % 3)), (0.06 + 0.94 * (0.45 * y + 0.55 * ((k + 0.7 * j) % 3 + y) / 3.7)) * H, (z - 0.5) * L * (0.99 - 0.04 * (j + k % 2))], -1)
        q += 0.085 * noise3(p * 4.1, s + 2) + 0.035 * noise3(p * 9.7, s + 3)
        for i, h in ((0, W / 2), (2, L / 2)): q[..., i] = np.clip(q[..., i], -h, h) + 0.012 * (noise(p * 6.0, s + 4 + i) - 0.5)      # (the press's plates: flat sides)
        q[..., 1] = np.clip(q[..., 1], 0.0, H) + 0.012 * noise(p * 6.0, s + 8)
        return q
    return f


def block(size, seed):
    """The body of a bale: layers of sheet pressed on one another, seen from the side as creased edges. [painted, dark, dark but pushed in]"""
    W, H, L = size; t = dice(bar((-W / 2 + .03, .03, -L / 2 + .03), (W / 2 - .03, H - .05, L / 2 - .03)), 0.095, 8); c = np.array([0, H / 2, 0]); s = seed * 1.3
    def f(p):
        out = p - c; out = out / np.linalg.norm(out, axis=-1, keepdims=True) * [1, 0.7, 1]
        lay = p[..., 1:2] * 9 + 2.2 * noise(p * [2.6, 1.5, 2.6], s)[..., None]; edge = np.abs(lay - np.floor(lay) - 0.5) * 2       # (a layer every 11 cm, each with a rim)
        return p + out * (0.085 * (edge - 0.6) + 0.11 * (noise(p * 5.3, s + 1)[..., None] - 0.55)) + 0.095 * noise3(p * 6.1, s + 2)
    c1 = t.mean(1); k = np.floor(c1[:, 1] * 9 + 2.2 * noise(c1 * [2.6, 1.5, 2.6], s)) + 0.8 * np.floor(2 * noise(c1 * [1.3, 0.2, 1.3], s + 5)); k = np.sin(k * 12.9898 + seed) * 43758.5453; k = 0.12 + 0.88 * (k - np.floor(k))      # (a layer is of one car's sheet)
    q = f(t); return q[k > 0.44], q[(k <= 0.44) & (k > 0.2)], q[k <= 0.2]


# ------------------------------------------------------------------ one wreck
def wreck(car, seed, move, gone=(), glass=(), wheels='0000', want=15000, rest=(0, 0, 0), sink=0.0, worn=0.22, seats=True, dicing=0.13, core=None):
    """gone: pieces taken off. glass: windows still in (l r front rear). wheels: per wheel 0 none, 1 there, 2 only the brake's disc. rest: yaw, pitch, roll."""
    parts = {}; gone = set(gone)
    if 'mirror' in gone: gone |= {'mir_l', 'mir_r'}
    for s in 'lr':
        if 'door_' + s in gone: gone.add('mir_' + s)
    planes = car.cuts(gone)
    def add(m, t):
        if len(t): parts.setdefault(m, []).append(t)
    total = sum(len(t) for n, t in car.body.items() if n in MAT)
    share = min(1.0, want / total)
    for n, t in car.body.items():
        m = MAT.get(n)
        if not m or (not seats and m in ('seat', 'trim', 'lens', 'lens_r', 'lens_a')): continue
        for ax, at in planes: t = cut(t, ax, at)
        keep = ~np.isin(car.piece(t), list(gone))
        if m == 'glass': keep &= np.isin(car.window(t), list(glass))
        if not seats and m in ('dark', 'metal', 'rubber'):      # (flattened or pressed: what is inside is seen no more, and came out through the roof)
            c = t.mean(1); keep &= (np.abs(c[:, 0]) > car.hull - 0.22) | (c[:, 1] < 0.34) | (c[:, 2] < car.lo[2] + 0.25) | (c[:, 2] > car.hi[2] - 0.25)
        t = t[keep]
        if not len(t): continue
        k = {'paint': 1.25, 'dark': 0.50, 'rubber': 0.24, 'glass': 0.5, 'metal': 0.36}.get(m, 0.6)
        t = thin(t, int(len(t) * min(1.0, share * k)))
        if m == 'dark' and seats:      # (the lining behind a skin that is dented: bent as finely as the skin, and a finger further in, or it comes out through it)
            c = t.mean(1); near = (c[:, 1] > car.belt) | (np.abs(c[:, 0]) > car.hull - 0.30); a = dice(t[near], 2.2 * dicing)
            a = a - np.stack([0.018 * np.sign(a[..., 0]) * (np.abs(a[..., 0]) > 0.5), 0.018 * (a[..., 1] > car.belt + 0.2) + 0.045 * ramp(a[..., 1], car.roof - 0.25, car.roof - 0.1) * (1 - ramp(np.abs(a[..., 0]), car.hull - 0.5, car.hull - 0.25)), 0 * a[..., 0]], -1); add(m, a); t = t[~near]
        add(m, dice(t, dicing if m == 'paint' else 3.2 * dicing) if m in ('paint', 'dark', 'glass') else t)
    for i, w in enumerate(wheels):
        if w == '0': continue
        for n, t in car.wheel.items():
            m = WHEEL.get(n)
            if not m or (w == '2' and n not in ('s_brake', 's_caliper', 's_metal')): continue
            t = thin(t, int(min(len(t) * (0.30 if m == 'rubber' else 0.42), 700)))
            if i % 2 == 0: t = t * [-1, 1, -1]
            q = t + car.w[i]
            if w == '1':                                    # (no air in it: it spreads on the ground)
                low = car.w[i][1] - car.r; y = q[..., 1] - low; q = q.copy(); q[..., 1] = low + np.maximum(y, 0.055 + 0.12 * y); q[..., 0] += np.sign(car.w[i][0]) * 0.05 * np.exp(-y / 0.09) * np.sign(t[..., 0] * (1 if i % 2 else -1) + 1e-6)
            add('wheel_' + m, q)
    if 'bonnet' in gone:
        for m, t in engine().items(): add(m, t + np.array([0.0, car.w[0, 1] + 0.33, 0.5 * (car.zf + car.lo[2] + 0.55)]))
        # (the bay round it: walls and the front frame, or one looks through the car to the ground)
        z0, z1 = car.lo[2] + 0.30, car.hub[2] - 0.40; h = car.bonnet - 0.13 if car.bonnet > 0 else 0.8
        for q in (bar((-car.hull + .20, .30, z0), (-car.hull + .24, h, z1)), bar((car.hull - .24, .30, z0), (car.hull - .20, h, z1)), bar((-car.hull + .2, .30, z1), (car.hull - .2, h + .04, z1 + .03)),
                  bar((-car.hull + .2, .24, z0), (car.hull - .2, .28, z1)), bar((-.62, .34, z0 - .06), (.62, h - .06, z0))): add('dark', dice(q, 0.2))
    if core: fill = block(core, seed); parts.setdefault('dark', []); parts['dark'] += [fill[1], fill[2]]; parts['paint'].append(fill[0])
    out = {}
    for m, v in parts.items():
        t0 = np.concatenate(v); fixed = m.startswith('wheel_'); t1 = t0 if fixed else move(t0)
        if core and m in ('paint', 'dark'): n = sum(map(len, v[-(1 if m == 'paint' else 2):])); t1[-n:] = t0[-n:]          # (what fills a bale is not folded again)
        # worn: where it was bent (the move differs from the corner next to it), low down, round the wheels, in patches
        strain = 0 if fixed else np.linalg.norm((t1 - t0) - (t1 - t0).mean(1, keepdims=True), axis=-1) / np.maximum(np.linalg.norm(t0 - t0.mean(1, keepdims=True), axis=-1), 0.02)
        arch = np.min([np.abs(np.linalg.norm((t0 - w)[..., 1:], axis=-1) - car.r * 1.12) for w in car.w], axis=0)
        u = worn + 0.75 * np.clip(strain, 0, 0.6) + 0.30 * (1 - ramp(t0[..., 1], 0.22, 0.50)) + 0.22 * (1 - ramp(arch, 0.0, 0.10)) + 0.34 * (noise(t0 * 1.9, seed) - 0.5)
        d = 0.25 + 0.5 * (1 - ramp(t0[..., 1], 0.2, 0.7)) + 0.3 * (noise(t0 * 3.0, seed + 4) - 0.5)
        out.setdefault(m.replace('wheel_', ''), []).append((t1, np.clip(np.stack([np.broadcast_to(u, t0.shape[:2]), d], -1), 0, 1)))
    out = {m: (np.concatenate([a for a, _ in v]), np.concatenate([b for _, b in v])) for m, v in out.items()}
    out = {m: (turn(t, *rest), w) for m, (t, w) in out.items()}
    low = min(np.percentile(t[..., 1], 0.3) for t, _ in out.values()); mid = np.array([0, 0, 0.0])
    P = np.concatenate([t.reshape(-1, 3) for t, _ in out.values()]); mid[0], mid[2] = (P[:, 0].min() + P[:, 0].max()) / 2, (P[:, 2].min() + P[:, 2].max()) / 2
    return {m: (t - [mid[0], low + sink, mid[2]], w) for m, (t, w) in out.items()}


def plain(parts, want):
    """The same from a distance: the skin only."""
    out = {}
    for m, share in (('paint', 0.62), ('dark', 0.38)):
        t = [parts[k][0] for k in ({'paint': ('paint',), 'dark': ('dark', 'metal', 'rubber')}[m]) if k in parts]
        if not t: continue
        t = np.concatenate(t); a = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
        if m == 'dark': t = t[np.argsort(-a)[:int(1.5 * want * share)]]        # (single small pieces do not collapse: the largest)
        t = thin(t, int(want * share)); w = np.full(t.shape[:2] + (2,), 0.42); out[m] = (t, w)
    return out


def write(name, parts, cols, plain_to=(1100, 150), angle=44.0):
    sets = {}
    for m, (t, w) in parts.items(): sets[('p.' if m in INSIDE and m != 'rubber' else 's.') + m] = (t, w)
    if 'paint' in parts:
        for s, n in zip(('l1.', 'l2.'), plain_to):
            for m, tw in plain(parts, n).items(): sets[s + m] = tw
    n_all = 0
    with open(OUT / (name + '.mesh'), 'w', newline='\n') as f:
        for g, (t, w) in sets.items():
            a = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 2e-7
            t, w = t[a], w[a]; t = np.round(t, 3)
            if not len(t): continue
            N = smooth(t, angle if g[0] != 'l' else 60.0); n_all += len(t)
            f.write('mesh %s %d\n' % (g, len(t)))
            f.write(''.join('%.3f %.3f %.3f %.2f %.2f %.2f %.2f %.2f\n' % tuple(r) for r in np.concatenate([t, N, w], -1).reshape(-1, 8)))
    with open(OUT / (name + '.col'), 'w', newline='\n') as f:
        f.write('# %s (tools/salvage): its own frame, the origin on the ground under its middle, the front north\n' % name)
        for c in cols: f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' % tuple(c))
    print('%-12s %6d triangles  %s' % (name, n_all, {g: len(t) for g, (t, w) in sets.items()}), flush=True)


def boxes(parts, flat=False):
    P = np.concatenate([parts[m][0].reshape(-1, 3) for m in ('paint', 'dark') if m in parts]); lo, hi = np.percentile(P, 1, 0), np.percentile(P, 99, 0)
    if flat: return [(lo[0], 0, lo[2], hi[0], hi[1], hi[2])]
    waist = lo[1] + 0.60 * (hi[1] - lo[1]); Q = P[P[:, 1] > waist + 0.12]
    c = [(lo[0], 0, lo[2], hi[0], waist, hi[2])]
    if len(Q): c.append((np.percentile(Q[:, 0], 2), waist, np.percentile(Q[:, 2], 3), np.percentile(Q[:, 0], 98), hi[1], np.percentile(Q[:, 2], 97)))
    return c


ALL = {}
def make(name):
    def reg(f): ALL[name] = f; return f
    return reg
DEG = math.pi / 180


@make('w_saloon')
def _():           # driven into something at speed: the nose folded, the windscreen in, the front bumper lost
    c = Car('saloon'); return wreck(c, 3, bend(c, 3, roof=0.30, lean=0.05, nose=0.72, hits=18), gone=('bump_f', 'mirror', 'door_l'), glass=('rear', 'r'), wheels='2101', rest=(4 * DEG, 1.5 * DEG, 1.6 * DEG))
@make('w_hatch')
def _():           # struck in the side, stripped of its bonnet and wheels
    c = Car('hatchback'); return wreck(c, 5, bend(c, 5, roof=0.30, lean=-0.10, side=(1, 0.1, 0.50), hits=18), gone=('bonnet', 'boot', 'mirror'), glass=('front',), wheels='0020', rest=(-3 * DEG, -0.8 * DEG, -1.2 * DEG))
@make('w_estate')
def _():           # its roof down after something fell on it
    c = Car('estate'); return wreck(c, 8, bend(c, 8, roof=0.66, lean=0.16, hits=16), gone=('door_r', 'wing_l'), glass=(), wheels='1010', rest=(3 * DEG, 0, -2.4 * DEG))
@make('w_suv')
def _():           # rolled over: the roof in, every panel dented
    c = Car('suv'); return wreck(c, 11, bend(c, 11, roof=0.50, lean=-0.22, nose=0.24, tail=0.16, hits=30), gone=('bump_r', 'mirror', 'door_l'), glass=('rear',), wheels='1100', rest=(-5 * DEG, 1.8 * DEG, 0), dicing=0.16)
@make('w_van')
def _():           # an old van, rusted where it stands
    c = Car('van'); return wreck(c, 14, bend(c, 14, roof=0.0, nose=0.30, side=(-1, 1.4, 0.22), hits=18), gone=('door_r', 'mirror', 'bump_f'), glass=('front',), wheels='0000', worn=0.40, rest=(2 * DEG, 0.4 * DEG, 0.8 * DEG), dicing=0.20)
@make('w_pickup')
def _():           # hit from behind; its front wheels sold
    c = Car('pickup'); return wreck(c, 17, bend(c, 17, roof=0.16, tail=0.55, hits=18), gone=('bonnet', 'door_l', 'mirror'), glass=('front', 'r'), wheels='0011', worn=0.30, rest=(-2 * DEG, 2.6 * DEG, 0.5 * DEG), dicing=0.15)
@make('w_muscle')
def _():           # sixty years old and never sold
    c = Car('muscle'); return wreck(c, 21, bend(c, 21, roof=0.08, hits=9), gone=('boot', 'wing_r'), glass=('rear',), wheels='1210', worn=0.46, rest=(6 * DEG, 0.6 * DEG, -1.2 * DEG))
def _flat(car, seed, high): return lambda: wreck(Car(car), seed, flatten(Car(car), seed, high), gone=('mirror', 'bump_f'), glass=('rear',), want=8500, worn=0.34, seats=False, dicing=0.17)
ALL['f_saloon'] = _flat('saloon', 31, 0.55); ALL['f_hatch'] = _flat('hatchback', 34, 0.60); ALL['f_estate'] = _flat('estate', 37, 0.50)
def _bale(car, seed, size): return lambda: wreck(Car(car), seed, crushed(Car(car), seed, size), gone=('mirror',), glass=(), want=5200, worn=0.50, seats=False, dicing=0.16, core=size)
ALL['b_red'] = _bale('hatchback', 41, (1.25, 0.86, 1.55)); ALL['b_two'] = _bale('saloon', 44, (1.25, 0.86, 1.55))


def build(names=()):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for n, f in ALL.items():
        if names and n not in names: continue
        parts = f(); flat = n[0] in 'fb'
        write(n, parts, boxes(parts, flat), (500, 90) if flat else (1100, 150), {'f': 34.0, 'b': 56.0, 'w': 44.0}[n[0]])


if __name__ == '__main__':
    build(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else ())

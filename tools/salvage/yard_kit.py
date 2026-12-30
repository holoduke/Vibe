"""Shapes and models for the scrapyard's things (make_salvage.py): a Model holds triangles with, per corner, how worn and how dirty it is
there (shaders/wreck_finish.glsl) - or, for the materials in PLANE, metres on the surface. Game space, metres, y up."""
import math
import numpy as np
import bpy
import wrecks as W
from wrecks import bar, pipe, rod, turn, dice, noise, noise3, thin

PLANE = {'wood', 'wall'}          # these take metres for uv
V = lambda *a: np.array(a, float)


class Model:
    def __init__(self, name): self.name, self.g, self.cols = name, {}, []
    def add(self, m, t, wear=0.24, dirt=0.35, s='s', edge=0.0, near=0, at=None, yaw=0.0):
        """edge: more wear on the small faces (bevels, rims)."""
        t = np.asarray(t, float)
        if at is not None or yaw: t = turn(t, yaw, at=at if at is not None else (0, 0, 0))
        n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        if m in PLANE:
            ax = np.abs(n).argmax(1); uv = np.where(ax[:, None, None] == 1, t[..., [0, 2]], np.where(ax[:, None, None] == 0, t[..., [2, 1]], t[..., [0, 1]]))
        else:
            w = np.broadcast_to(np.asarray(wear, float), t.shape[:2]).copy() if np.ndim(wear) != 1 else np.repeat(np.asarray(wear)[:, None], 3, 1)
            if edge: a = np.linalg.norm(n, axis=1); w += edge * (a < 0.12 * a.max())[:, None]
            uv = np.stack([np.clip(w, 0, 1), np.clip(np.broadcast_to(np.asarray(dirt, float), t.shape[:2]), 0, 1)], -1)
        self.g.setdefault('%s.%s%s' % (s, m, '@%d' % near if near else ''), []).append((t, uv)); return self
    def box(self, m, lo, hi, bevel=0.012, solid=False, **k):
        self.add(m, bar(lo, hi, bevel), edge=k.pop('edge', 0.28), **k)
        if solid: self.solid(lo, hi)
    def solid(self, lo, hi): self.cols.append('box %.3f %.3f %.3f %.3f %.3f %.3f' % (*np.minimum(lo, hi), *np.maximum(lo, hi)))
    def join(self, other, at=(0, 0, 0), yaw=0.0, pitch=0.0, roll=0.0, size=1.0, rename=None, s=None):
        """Another model's (or a dict's: material -> triangles, or (triangles, uv)) parts put into this one."""
        for k, v in (other.g if isinstance(other, Model) else other).items():
            for q in (v if isinstance(v, list) else [v]):
                t, uv = q if isinstance(q, tuple) else (q, np.full(np.shape(q)[:2] + (2,), 0.35)); st, _, m = k.partition('.')
                if not m: st, m = 's', k
                m = (rename or {}).get(m, m); self.g.setdefault((s or st) + '.' + m, []).append((turn(np.asarray(t) * size, yaw, pitch, roll, at), uv))
        return self
    def far(self, m, t, s='l1', wear=0.4): self.add(m, t, wear=wear, s=s)
    def count(self, s=None): return sum(len(t) for k, v in self.g.items() for t, _ in v if s is None or k.startswith(s + '.'))
    def write(self, path, head='', angle=40.0, col=True):
        with open(path.with_suffix('.mesh'), 'w', newline='\n') as f:
            for k, v in sorted(self.g.items()):
                t = np.concatenate([a for a, _ in v]); uv = np.concatenate([b for _, b in v]); t = np.round(t, 3)
                ok = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 2e-7; t, uv = t[ok], uv[ok]
                if not len(t): continue
                N = W.smooth(t, angle); f.write('mesh %s %d\n' % (k, len(t)))
                f.write(''.join('%.3f %.3f %.3f %.2f %.2f %.2f %.2f %.2f\n' % tuple(r) for r in np.concatenate([t, N, uv], -1).reshape(-1, 8)))
        if col:
            with open(path.with_suffix('.col'), 'w', newline='\n') as f: f.write(head + ''.join(c + '\n' for c in self.cols))
        print('%-12s %6d triangles  %s' % (path.stem, self.count(), {s: self.count(s) for s in sorted({k.split('.')[0] for k in self.g})}), flush=True)


def beam(a, b, h=0.16, w=0.14, tw=0.012, up=(0, 1, 0)):
    """A rolled steel beam from a to b: two flanges and a web."""
    a, b, up = V(*a), V(*b), V(*up); d = b - a; L = np.linalg.norm(d); d /= L
    if abs(d @ up) > 0.95: up = V(1, 0, 0) if abs(d[0]) < 0.9 else V(0, 0, 1)
    s = np.cross(d, up); s /= np.linalg.norm(s); u = np.cross(s, d); H, B, f, t = h / 2, w / 2, 1.4 * tw, tw / 2
    P = [(-B, -H), (B, -H), (B, -H + f), (t, -H + f), (t, H - f), (B, H - f), (B, H), (-B, H), (-B, H - f), (-t, H - f), (-t, -H + f), (-B, -H + f)]
    q = np.array([s * x + u * y for x, y in P]); n = len(q); out = []
    for i in range(n): j = (i + 1) % n; out += [(a + q[i], b + q[i], b + q[j]), (a + q[i], b + q[j], a + q[j])]
    for e, sg in ((a, 1), (b, -1)):
        for r in ((0, 1, 2, 11), (8, 5, 6, 7), (10, 3, 4, 9)):
            c = [e + q[i] for i in r]; c = c if sg > 0 else c[::-1]; out += [(c[0], c[1], c[2]), (c[0], c[2], c[3])]
    t = np.array(out); return t[:, ::-1] if ((t.mean(1) - (a + b) / 2) * np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])).sum() < 0 else t


def spin(prof, seg=24, axis='y', close=True):
    """A profile [(radius, height)] turned round the y axis (or x, z)."""
    P = np.array(prof, float); a = np.arange(seg + 1) * 2 * math.pi / seg; c, s = np.cos(a), np.sin(a)
    R = np.stack([P[:, None, 0] * c, np.repeat(P[:, 1:2], seg + 1, 1), P[:, None, 0] * s], -1); A, B, C, D = R[:-1, :-1], R[:-1, 1:], R[1:, 1:], R[1:, :-1]
    t = np.concatenate([np.stack([A, D, C], -2).reshape(-1, 3, 3), np.stack([A, C, B], -2).reshape(-1, 3, 3)])
    t = t[np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) > 1e-10]
    return t if axis == 'y' else t[..., [1, 2, 0]] if axis == 'x' else t[..., [2, 0, 1]]


def cladding(a, b, y0, y1, pitch=0.25, deep=0.035, rng=None, sheet=1.0):
    """Ribbed steel sheets from a to b (x, z), y0..y1, seen from both sides: every sheet a little off its neighbour. (triangles, wear, dirt)"""
    a, b = V(a[0], 0, a[1]), V(b[0], 0, b[1]); d = b - a; L = np.linalg.norm(d); d /= L; n = V(-d[2], 0, d[0]); rng = rng or np.random.default_rng(1); T, U, D = [], [], []
    k = max(1, round(L / sheet)); w = L / k
    for i in range(k):
        off, tilt, low, high = rng.normal(0, .006), rng.normal(0, .004), y0 + rng.uniform(0, .03), y1 + rng.normal(0, .012); age = np.clip(rng.normal(.20, .11), .05, .6)
        ribs = max(1, round(w / pitch)); prof = [(0, 0)]
        for r in range(ribs): x = r * w / ribs; q = w / ribs; prof += [(x + .30 * q, 0), (x + .42 * q, deep), (x + .78 * q, deep), (x + .90 * q, 0)]
        prof.append((w + .01, 0)); ys = [low, low + .35 * (high - low), high]
        dent = rng.uniform(0, .05) * (rng.random() < .35)
        P = np.array([[a + d * (i * w + x) + n * (z + off + tilt * x - dent * math.exp(-((x - .5 * w) / .3) ** 2) * (j < 2)) + V(0, y, 0) for x, z in prof] for j, y in enumerate(ys)])
        wv = [age + .34, age, age + .16]; dv = [.8, .35, .2]
        for j in range(2):
            for c in range(len(prof) - 1):
                p = (P[j, c], P[j, c + 1], P[j + 1, c + 1], P[j + 1, c]); T += [(p[0], p[1], p[2]), (p[0], p[2], p[3])]
                U += [(wv[j], wv[j], wv[j + 1]), (wv[j], wv[j + 1], wv[j + 1])]; D += [(dv[j], dv[j], dv[j + 1]), (dv[j], dv[j + 1], dv[j + 1])]
    T, U, D = np.array(T), np.array(U), np.array(D); m = T + n * -.004          # (its back, a sheet's thickness behind)
    return np.concatenate([T, m[:, ::-1]]), np.concatenate([U, U[:, ::-1]]), np.concatenate([D, D[:, ::-1]])


def text(s, at, size, right=(0, 0, 1), up=(0, 1, 0), lip=.02):
    c = bpy.data.curves.new('t', 'FONT'); c.body = s; c.align_x = c.align_y = 'CENTER'; c.size = size; c.extrude = lip; c.resolution_u = 4
    o = bpy.data.objects.new('t', c); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update()
    e = o.evaluated_get(bpy.context.evaluated_depsgraph_get()); me = e.to_mesh(); me.calc_loop_triangles(); r, u = V(*right), V(*up); n = np.cross(r, u)
    p = np.array([V(*at) + r * v.co.x + u * v.co.y + n * v.co.z for v in me.vertices]); t = np.array([[p[i] for i in f.vertices] for f in me.loop_triangles])
    e.to_mesh_clear(); bpy.data.objects.remove(o); return t


# ------------------------------------------------------------------ things
def tyre(r=.33, w=.21, seg=24):
    """Lying flat, its middle at the origin: side walls, a tread of blocks, the hollow inside."""
    h = w / 2; t = spin([(.60 * r, -.72 * h), (.66 * r, -.95 * h), (.82 * r, -h), (.95 * r, -.86 * h), (r, -.62 * h), (r, -.12 * h), (.965 * r, -.10 * h), (.965 * r, .10 * h), (r, .12 * h), (r, .62 * h), (.95 * r, .86 * h), (.82 * r, h), (.66 * r, .95 * h), (.60 * r, .72 * h), (.70 * r, .60 * h), (.88 * r, 0), (.70 * r, -.60 * h), (.60 * r, -.72 * h)], seg)
    a = np.round(np.arctan2(t[..., 2], t[..., 0]) / (2 * math.pi / seg)).astype(int); R = np.hypot(t[..., 0], t[..., 2]); k = np.where((R > .99 * r) & (a % 2 == 0), .972, 1.0)
    t = t.copy(); t[..., 0] *= k; t[..., 2] *= k; return t


def rim(r=.21, w=.17, spokes=6):
    t = [spin([(r, -w / 2), (r + .012, -w / 2), (r + .012, -w / 2 + .012), (r - .012, -.2 * w), (r - .012, .25 * w), (r + .012, w / 2 - .012), (r + .012, w / 2), (r, w / 2), (r - .024, .25 * w), (r - .024, -.2 * w), (r, -w / 2)], 20), rod((0, .1 * w, 0), (0, .36 * w, 0), .055, 12)]
    for i in range(spokes): t.append(turn(bar((.04, .16 * w, -.022), (r - .01, .30 * w, .022), .006), i * 2 * math.pi / spokes))
    return np.concatenate(t)


def drum(h=.88, r=.29): return spin([(0, 0), (r - .01, 0), (r, .012), (r - .006, .03), (r - .006, .27), (r + .010, .29), (r - .006, .31), (r - .006, .57), (r + .010, .59), (r - .006, .61), (r - .006, h - .03), (r, h - .012), (r - .012, h), (r - .02, h - .018), (0, h - .018)], 20)


def pallet(M, x, z, y=0.0, yaw=0.0):
    t = [bar((-.6, .022 + .10, -.4 + .8 * i / 6 - .0), (.6, .144, -.4 + .8 * i / 6 + .095), .003) for i in range(7)] + [bar((-.6, 0, q), (.6, .022, q + .10), .003) for q in (-.4, -.0, .395)]
    t += [bar((p, .022, q), (p + .14, .122, q + .10), .003) for p in (-.6, -.07, .46) for q in (-.4, -.0, .395)]; M.add('wood', np.concatenate(t), at=(x, y, z), yaw=yaw); return y + .144


def chain(a, b, r=.045, th=.012):
    a, b = V(*a), V(*b); L = np.linalg.norm(b - a); n = max(2, int(L / (1.55 * r))); d = (b - a) / L; u = np.cross(d, (1, 0, 0) if abs(d[0]) < .8 else (0, 0, 1)); u /= np.linalg.norm(u); v = np.cross(d, u); out = []
    for i in range(n):
        c = a + d * L * (i + .5) / n; s = u if i % 2 else v; out.append(pipe([c + d * r * math.cos(q) + s * .62 * r * math.sin(q) for q in np.arange(9) * math.pi / 4], th, 4, False))
    return np.concatenate(out)


class Cars:
    """Parts taken off the game's cars: a door, a bonnet, a wing, a bumper - thinned out, in their own frame."""
    def __init__(self): self.c, self.k = {}, {}
    def part(self, car, piece, want=520, bent=0.0, seed=1, dicing=.16):
        key = (car, piece, want, bent, seed)
        if key in self.k: return self.k[key]
        c = self.c.setdefault(car, W.Car(car)); out = {}
        for n, t in c.body.items():
            m = W.MAT.get(n)
            if m not in ('paint', 'dark', 'glass', 'metal'): continue
            for ax, at in c.cuts([piece]): t = W.cut(t, ax, at)
            t = t[c.piece(t) == piece]
            if len(t): out.setdefault(m, []).append(t)
        if not out: raise SystemExit('no %s on the %s' % (piece, car))
        out = {m: np.concatenate(v) for m, v in out.items()}; total = sum(map(len, out.values())); P = np.concatenate([t.reshape(-1, 3) for t in out.values()]); mid = (P.min(0) + P.max(0)) / 2; r = {}
        for m, t in out.items():
            t = thin(t, int(want * len(t) / total) + 8); t = dice(t, dicing) if m == 'paint' else t; t = t - mid
            if bent: t = t + bent * (noise3(t * 1.9, seed) + .5 * noise3(t * 4.1, seed + 2)) * [1, 1, 1]
            r[m] = t
        self.k[key] = r; return r

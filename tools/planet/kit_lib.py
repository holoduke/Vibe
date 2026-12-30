# The small modelling library of the village kit (tools/planet/make_village_kit.py): triangles straight into the
# game's .mesh text, three levels of detail from one description, colliders and lamps beside them.
# Pure Python (run in Blender's interpreter: this machine has no other).
#
# THE PIECE'S FRAME is the game's own (engine/place_plots.h): x to the right seen from its front, y up, z toward the front
# (a building stands at negative z), origin in the middle of the front edge on the ground.
#
# Sets: s the shell (near), p props (near), l1 the plain model, l2 the far box. While LOD > 0 only what is not `fine` is made.
import math, os, random

TAU = 2.0 * math.pi


class Piece:
    def __init__(s, name):
        s.name = name; s.G = {}; s.col = []; s.foot = None


P = None; SET = 's'; LOD = 0; ORIGIN = (0.0, 0.0, 0.0); YAW = 0.0
TOPS = {}      # a wall's top edge (x or z, height) -> where its columns stand: a gable over it takes the same corners


def begin(name):
    global P, SET, LOD
    P = Piece(name); SET = 's'; LOD = 0
    return P


class part:
    """Everything inside goes into another set (props): near only."""
    def __init__(s, name): s.name = name
    def __enter__(s):
        global SET
        s.old = SET; SET = s.name
    def __exit__(s, *a):
        global SET
        SET = s.old


class move:
    """A frame of its own: moved, and turned by `deg` about the up axis."""
    def __init__(s, x=0.0, y=0.0, z=0.0, deg=0.0): s.v = (x, y, z, math.radians(deg))
    def __enter__(s):
        global ORIGIN, YAW
        s.old = (ORIGIN, YAW)
        o = xp((s.v[0], s.v[1], s.v[2]))
        ORIGIN = o; YAW = YAW + s.v[3]
    def __exit__(s, *a):
        global ORIGIN, YAW
        ORIGIN, YAW = s.old


def rot(v):
    c, n = math.cos(YAW), math.sin(YAW)
    return (c * v[0] + n * v[2], v[1], -n * v[0] + c * v[2])


def xp(p):
    r = rot(p)
    return (r[0] + ORIGIN[0], r[1] + ORIGIN[1], r[2] + ORIGIN[2])


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, k): return (a[0] * k, a[1] * k, a[2] * k)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(max(dot(a, a), 1e-30))
    return (a[0] / l, a[1] / l, a[2] / l)
def lerp(a, b, t): return add(mul(a, 1 - t), mul(b, t))


def uv(p, n):
    if abs(n[1]) > 0.95: return (p[0], p[2])
    t = norm(cross((0, 1, 0), n)); b = norm(cross(n, t))
    return (dot(p, t), -dot(p, b))


def tri(g, a, b, c, n=None, fine=False):
    """Its front is where the corners run counter-clockwise."""
    if LOD > 0 and (SET != 's' or fine): return
    f = cross(sub(b, a), sub(c, a))
    if dot(f, f) < 1e-14: return
    N = [norm(rot(f))] * 3 if n is None else [norm(rot(x)) for x in n]
    fn = norm(rot(f)); a, b, c = xp(a), xp(b), xp(c)
    key = ('l%d' % LOD if LOD else SET) + '.' + g
    P.G.setdefault(key, []).extend([(a, N[0], uv(a, fn)), (b, N[1], uv(b, fn)), (c, N[2], uv(c, fn))])


def quad(g, a, b, c, d, fine=False): tri(g, a, b, c, None, fine); tri(g, a, c, d, None, fine)


def poly(g, pts, facing, fine=False):
    f = cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))
    if dot(f, facing) < 0: pts = pts[::-1]
    for i in range(1, len(pts) - 1): tri(g, pts[0], pts[i], pts[i + 1], None, fine)


def solid(lo, hi, see=False):
    """A collider (an axis box in the piece's frame; a turned frame gives the box round it)."""
    if LOD: return
    q = [xp((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
    a = [min(v[k] for v in q) for k in range(3)]; b = [max(v[k] for v in q) for k in range(3)]
    P.col.append('box %.3f %.3f %.3f %.3f %.3f %.3f%s' % (*a, *b, ' see' if see else ''))


def box(g, lo, hi, col=False, fine=False, batter=0.0, skip=''):
    """batter: how much its top is drawn in on every side (a mud wall leans). skip: faces left out, of 'xXyYzZ'."""
    x0, y0, z0 = [min(a, b) for a, b in zip(lo, hi)]; x1, y1, z1 = [max(a, b) for a, b in zip(lo, hi)]
    k = batter
    b0, b1, b2, b3 = (x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)
    t0, t1, t2, t3 = (x0 + k, y1, z0 + k), (x1 - k, y1, z0 + k), (x1 - k, y1, z1 - k), (x0 + k, y1, z1 - k)
    if 'Y' not in skip: poly(g, [t0, t1, t2, t3], (0, 1, 0), fine)
    if 'y' not in skip: poly(g, [b0, b1, b2, b3], (0, -1, 0), fine)
    if 'z' not in skip: poly(g, [b0, b1, t1, t0], (0, 0, -1), fine)
    if 'Z' not in skip: poly(g, [b3, b2, t2, t3], (0, 0, 1), fine)
    if 'x' not in skip: poly(g, [b0, b3, t3, t0], (-1, 0, 0), fine)
    if 'X' not in skip: poly(g, [b1, b2, t2, t1], (1, 0, 0), fine)
    if col: solid((x0, y0, z0), (x1, y1, z1))


def cyl(g, p0, p1, r, seg=8, r1=None, caps=True, fine=False):
    r1 = r if r1 is None else r1
    ax = norm(sub(p1, p0)); u = cross(ax, (0, 1, 0))
    if dot(u, u) < 1e-8: u = cross(ax, (1, 0, 0))
    u = norm(u); v = cross(ax, u)
    ring = [add(mul(u, math.cos(TAU * i / seg)), mul(v, math.sin(TAU * i / seg))) for i in range(seg)]
    for i in range(seg):
        a, b = ring[i], ring[(i + 1) % seg]
        A0, B0, A1, B1 = add(p0, mul(a, r)), add(p0, mul(b, r)), add(p1, mul(a, r1)), add(p1, mul(b, r1))
        tri(g, A0, B0, B1, (a, b, b), fine); tri(g, A0, B1, A1, (a, b, a), fine)
        if caps: tri(g, p0, B0, A0, None, fine); tri(g, p1, A1, B1, None, fine)


def dome(g, c, r, h, seg=16, rings=6, fine=False):
    def q(i, j):
        t = 0.5 * math.pi * j / rings; a = TAU * i / seg
        return (c[0] + r * math.cos(t) * math.cos(a), c[1] + h * math.sin(t), c[2] + r * math.cos(t) * math.sin(a))
    def nn(i, j):
        t = 0.5 * math.pi * j / rings; a = TAU * i / seg
        return norm((math.cos(t) * math.cos(a) / r, math.sin(t) / h, math.cos(t) * math.sin(a) / r))
    if LOD: seg = max(6, seg // 2); rings = max(2, rings // 2)
    for j in range(rings):
        for i in range(seg):
            tri(g, q(i, j), q(i, j + 1), q(i + 1, j + 1), (nn(i, j), nn(i, j + 1), nn(i + 1, j + 1)), fine)
            tri(g, q(i, j), q(i + 1, j + 1), q(i + 1, j), (nn(i, j), nn(i + 1, j + 1), nn(i + 1, j)), fine)


class Wall:
    """A wall's frame: u along it from a to b (x, z), w outward (to the right of a -> b seen from above), y up."""
    def __init__(s, a, b, t):
        s.a = a; dx, dz = b[0] - a[0], b[1] - a[1]; s.L = math.hypot(dx, dz); s.d = (dx / s.L, dz / s.L); s.t = t
        s.n = (-s.d[1], s.d[0])
    def at(s, u, w, y): return (s.a[0] + s.d[0] * u + s.n[0] * w, y, s.a[1] + s.d[1] * u + s.n[1] * w)
    def out(s, k=1.0): return (s.n[0] * k, 0, s.n[1] * k)
    def along(s, k=1.0): return (s.d[0] * k, 0, s.d[1] * k)
    def face(s, g, u0, u1, y0, y1, w, k, fine=False):
        if u1 - u0 < 1e-4 or y1 - y0 < 1e-4: return
        poly(g, [s.at(u0, w, y0), s.at(u1, w, y0), s.at(u1, w, y1), s.at(u0, w, y1)], s.out(k), fine)
    def block(s, g, u0, u1, w0, w1, y0, y1, col=False, fine=False):
        p, q = s.at(u0, w0, y0), s.at(u1, w1, y1)
        box(g, p, q, col, fine)


def wall(a, b, t, y0, y1, outer, inner, holes=(), base=None):
    """A wall from a to b (outside to the right), `t` thick inward, with holes (u0, u1, y0, y1, kind); both skins and
    the reveals. The far box (LOD 2) is a plain face with its larger windows painted on. Returns its frame."""
    W = Wall(a, b, t)
    hs = sorted(holes)
    if LOD < 2 or True:
        us = [0.0]
        for h in hs: us += [h[0], h[1]]
        us.append(W.L)
        if LOD:
            W.face(outer, 0, W.L, y0, y1, 0.0, 1)
        else:
            # (every face meets its neighbours corner to corner - a grid over all the holes' edges -: with strips whose corners lay in the
            #  middle of a neighbour's edge the game's simplifier tore black wedges into the gables, 2026-12-27)
            ys = sorted(set([y0, y1] + [min(max(y, y0), y1) for h in hs for y in (h[2], h[3])]))
            W.us = us
            TOPS[(round(a[0], 3), round(b[0], 3), round(a[1], 3), round(b[1], 3), round(y1, 3))] = [W.at(u, 0, y1) for u in us]
            def skins(u0, u1, hole):
                for ya, yb in zip(ys, ys[1:]):
                    if hole and ya > hole[2] - 1e-4 and yb < hole[3] + 1e-4: continue
                    W.face(outer, u0, u1, ya, yb, 0.0, 1); W.face(inner, u0, u1, ya, yb, -t, -1)
            for i in range(0, len(us) - 1):
                u0, u1 = us[i], us[i + 1]
                skins(u0, u1, hs[i // 2] if i % 2 else None)
                if i % 2 == 0:
                    if u1 - u0 > 0.02: solid(W.at(u0, 0, y0), W.at(u1, -t, y1))
                else:
                    h = hs[i // 2]
                    for (ya, yb) in ((y0, h[2]), (h[3], y1)):
                        if yb - ya < 0.01: continue
                        solid(W.at(u0, 0, ya), W.at(u1, -t, yb))
                    # reveals
                    poly(outer, [W.at(u0, 0, h[2]), W.at(u0, -t, h[2]), W.at(u0, -t, h[3]), W.at(u0, 0, h[3])], W.along(1))
                    poly(outer, [W.at(u1, 0, h[2]), W.at(u1, -t, h[2]), W.at(u1, -t, h[3]), W.at(u1, 0, h[3])], W.along(-1))
                    poly(outer, [W.at(u0, 0, h[3]), W.at(u1, 0, h[3]), W.at(u1, -t, h[3]), W.at(u0, -t, h[3])], (0, -1, 0))
                    poly(outer, [W.at(u0, 0, h[2]), W.at(u1, 0, h[2]), W.at(u1, -t, h[2]), W.at(u0, -t, h[2])], (0, 1, 0))
    return W


def light(x, y, z):
    if LOD: return
    p = xp((x, y, z)); P.col.append('light %.3f %.3f %.3f' % p)
def room_light(x, y, z, k=0.5, down=False):      # (down: a downlight - close under a ceiling a lamp that shines all round burns a white patch in it)
    if LOD: return
    p = xp((x, y, z)); P.col.append('lightin %.3f %.3f %.3f %.2f' % (*p, k) + (' spot 0 -1 0 50 84' if down else ''))
def shelter(x0, z0, x1, z1, top, clear=1.5):
    if LOD: return
    P.col.append('shelter %.3f %.3f %.3f %.3f %.3f %.2f' % (x0, z0, x1, z1, top, clear))
def nograss(x0, z0, x1, z1):
    if LOD: return
    P.col.append('nograss %.3f %.3f %.3f %.3f' % (x0, z0, x1, z1))
def deck(x0, z0, x1, z1, y):
    if LOD: return
    solid((x0, y - 0.18, z0), (x1, y, z1))


def write_mesh(path, groups):
    with open(path, 'w', newline='\n') as f:
        for g, v in groups:
            f.write('mesh %s %d\n' % (g, len(v) // 3))
            for p, n, t in v: f.write('%.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n' % (*p, *n, *t))


def save(out):
    write_mesh(os.path.join(out, P.name + '.mesh'), P.G.items())
    write_mesh(os.path.join(out, P.name + '_far.mesh'), [(g, v) for g, v in P.G.items() if g.startswith('l2.')])
    with open(os.path.join(out, P.name + '.col'), 'w', newline='\n') as f:
        f.write('# %s: a piece of the village kit in its own frame (tools/planet/make_village_kit.py)\n' % P.name)
        f.write('\n'.join(P.col) + '\n')
    n = {}
    for g, v in P.G.items(): n[g.split('.')[0]] = n.get(g.split('.')[0], 0) + len(v) // 3
    print('%-14s' % P.name, ' '.join('%s %d' % kv for kv in sorted(n.items())), '| %d boxes' % sum(1 for l in P.col if l.startswith('box')))

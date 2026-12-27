# THE VILLAGE KIT: the pieces the planet's own villages are laid out of (engine/settlements.h chooses where and how):
#   blender -b --python tools/planet/make_village_kit.py          (or any Python 3)
# Output: assets/kits/village/<piece>.mesh, <piece>_far.mesh, <piece>.col. What they are for, how much ground they take and
# their materials stand in assets/kits/village/kit.txt - written by hand: a piece added here gets its lines there.
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, dome, wall, Wall, part, move, light, room_light, shelter, nograss, solid, deck

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'assets', 'kits', 'village')
os.makedirs(OUT, exist_ok=True)
DOWN = -1.3            # how deep a wall goes into the ground (the village's ground slopes a little)
WIN = [0]
R = random.Random(3)


def win_mat():
    WIN[0] += 1
    return 'win_' + 'abcd'[WIN[0] % 4]


def lod0(): return K.LOD == 0


def window(W, u0, u1, y0, y1, frame='wood', shutters=None, bars=False, sill='sill', big=True):
    """In a hole of the wall W (or painted on it where the wall is plain)."""
    m = win_mat()
    if not lod0():
        if big or K.LOD == 1: W.face('l_' + m, u0, u1, y0, y1, 0.03, 1)
        if K.LOD == 1 and shutters:
            w = (u1 - u0) * 0.5
            W.face(shutters, u0 - w - 0.02, u0 - 0.02, y0, y1, 0.04, 1); W.face(shutters, u1 + 0.02, u1 + w + 0.02, y0, y1, 0.04, 1)
        return
    d = 0.16
    W.face(m, u0, u1, y0, y1, -d, 1); W.face(m, u0, u1, y0, y1, -d - 0.02, -1)
    solid(W.at(u0, -d + 0.02, y0), W.at(u1, -d - 0.03, y1))
    f = 0.055
    for (a, b, c, e) in ((u0, u0 + f, y0, y1), (u1 - f, u1, y0, y1), (u0 + f, u1 - f, y0, y0 + f), (u0 + f, u1 - f, y1 - f, y1)):
        W.block(frame, a, b, -d - 0.03, -d + 0.045, c, e)
    um, ym = 0.5 * (u0 + u1), 0.5 * (y0 + y1)
    if u1 - u0 > 0.75: W.block(frame, um - 0.022, um + 0.022, -d - 0.02, -d + 0.03, y0 + f, y1 - f)
    W.block(frame, u0 + f, u1 - f, -d - 0.02, -d + 0.03, ym - 0.018, ym + 0.018)
    if bars:
        n = max(2, int((u1 - u0) / 0.16))
        for i in range(1, n):
            u = u0 + (u1 - u0) * i / n
            cyl('beam', W.at(u, -0.05, y0), W.at(u, -0.05, y1), 0.018, 5, caps=False)
    if sill: W.block(sill, u0 - 0.08, u1 + 0.08, -0.12, 0.07, y0 - 0.07, y0)
    if shutters:
        w = (u1 - u0) * 0.5
        for (a, b) in ((u0 - w - 0.02, u0 - 0.02), (u1 + 0.02, u1 + w + 0.02)):
            W.block(shutters, a, b, 0.012, 0.045, y0, y1)
            for y in (y0 + 0.12, y1 - 0.18): W.block(shutters, a + 0.03, b - 0.03, 0.045, 0.062, y, y + 0.06)


def door_hole(W, u0, u1, y1, frame='wood', leaf=None, open_deg=95.0, floor=0.3, plain='door'):
    """An open doorway: its frame, its leaf standing open on the inside; a painted leaf where the wall is plain."""
    if not lod0():
        W.face(plain, u0, u1, floor, y1, 0.03, 1); return
    f = 0.07; t = W.t
    W.block(frame, u0, u0 + f, -t - 0.02, 0.03, floor, y1); W.block(frame, u1 - f, u1, -t - 0.02, 0.03, floor, y1)
    W.block(frame, u0, u1, -t - 0.02, 0.03, y1 - f, y1)
    if leaf:
        w = u1 - u0 - 2 * f; h = W.at(u0 + f, -t, floor)
        a = math.radians(open_deg)
        d = K.add(K.mul(W.along(), math.cos(a)), K.mul(W.out(-1), math.sin(a)))
        n = K.cross(d, (0, 1, 0))
        y2 = y1 - f - 0.01
        p = [h, K.add(h, K.mul(d, w))]
        for s in (0.0, 0.045):
            o = K.mul(n, s)
            q = [K.add(p[0], o), K.add(p[1], o), K.add((p[1][0], y2, p[1][2]), o), K.add((p[0][0], y2, p[0][2]), o)]
            poly(leaf, q, K.mul(n, 1 if s else -1))
        e = K.add(p[1], K.mul(n, 0.0)); g = K.add(p[1], K.mul(n, 0.045))
        poly(leaf, [e, g, (g[0], y2, g[2]), (e[0], y2, e[2])], d)
        k = K.add(K.add(p[0], K.mul(d, w - 0.1)), (0, 0.98, 0))
        cyl('iron', K.add(k, K.mul(n, -0.05)), K.add(k, K.mul(n, 0.095)), 0.022, 6)


def arch(W, g, u0, u1, y0, y1, n=8):
    """Fills a doorway's corners to a round arch whose spring is y0 (both skins)."""
    if not lod0(): return
    um, r, h = 0.5 * (u0 + u1), 0.5 * (u1 - u0), y1 - y0
    pts = [(um - r * math.cos(math.pi * i / n), y0 + h * math.sin(math.pi * i / n)) for i in range(n + 1)]
    for i in range(n):
        (a, ya), (b, yb) = pts[i], pts[i + 1]
        for (w, k) in ((0.0, 1), (-W.t, -1)): poly(g, [W.at(a, w, ya), W.at(b, w, yb), W.at(b, w, y1), W.at(a, w, y1)], W.out(k))
        poly(g, [W.at(a, 0, ya), W.at(b, 0, yb), W.at(b, -W.t, yb), W.at(a, -W.t, ya)], K.sub(W.at(um, 0, y0 - r), W.at(0.5 * (a + b), 0, 0.5 * (ya + yb))))


def lamp(x, y, z, dx=0.0, dz=1.0):
    """A lantern on a bracket: lit at night."""
    if K.LOD == 0:
        cyl('iron', (x - dx * 0.24, y + 0.16, z - dz * 0.24), (x, y + 0.16, z), 0.013, 5)
        cyl('lampglow', (x, y - 0.11, z), (x, y + 0.07, z), 0.055, 8)
        cyl('iron', (x, y + 0.07, z), (x, y + 0.16, z), 0.085, 8, r1=0.015)
        cyl('iron', (x, y - 0.14, z), (x, y - 0.11, z), 0.07, 8)
        light(x + dx * 0.1, y, z + dz * 0.1)
    elif K.LOD == 1: box('lampglow', (x - 0.07, y - 0.12, z - 0.07), (x + 0.07, y + 0.1, z + 0.07))


def pot(x, z, y=0.0, r=0.2, h=0.45, g='clay'):
    with part('p'):
        prof = [(0.55, 0.0), (0.95, 0.28), (1.0, 0.5), (0.72, 0.8), (0.5, 0.9), (0.62, 1.0)]
        n = 10
        for i in range(len(prof) - 1):
            (a, ya), (b, yb) = prof[i], prof[i + 1]
            cyl(g, (x, y + ya * h, z), (x, y + yb * h, z), a * r, n, r1=b * r, caps=(i == 0))
        cyl('dark', (x, y + 0.93 * h, z), (x, y + 0.94 * h, z), 0.5 * r, n)


def rug(x0, z0, x1, z1, y, g='rug'):
    with part('p'): box(g, (x0, y, z0), (x1, y + 0.018, z1))


def table(x, z, y, w=1.3, d=0.75, h=0.74, g='wood'):
    with part('p'):
        box(g, (x - w / 2, y + h - 0.045, z - d / 2), (x + w / 2, y + h, z + d / 2))
        for sx in (-1, 1):
            for sz in (-1, 1): box(g, (x + sx * (w / 2 - 0.09) - 0.035, y, z + sz * (d / 2 - 0.09) - 0.035), (x + sx * (w / 2 - 0.09) + 0.035, y + h - 0.045, z + sz * (d / 2 - 0.09) + 0.035))
        solid((x - w / 2, y, z - d / 2), (x + w / 2, y + h, z + d / 2))


def stool(x, z, y, h=0.44, g='wood'):
    with part('p'):
        cyl(g, (x, y + h - 0.05, z), (x, y + h, z), 0.17, 10)
        for k in range(3):
            a = K.TAU * k / 3
            cyl(g, (x + 0.15 * math.cos(a), y, z + 0.15 * math.sin(a)), (x + 0.09 * math.cos(a), y + h - 0.05, z + 0.09 * math.sin(a)), 0.02, 5)


def bed(x0, z0, y, w=1.0, l=2.0, g='wood', cover='rug'):
    with part('p'):
        box(g, (x0, y, z0), (x0 + w, y + 0.32, z0 + l), col=True)
        box('linen', (x0 + 0.03, y + 0.32, z0 + 0.03), (x0 + w - 0.03, y + 0.46, z0 + l - 0.03))
        box(cover, (x0 + 0.02, y + 0.40, z0 + 0.55), (x0 + w - 0.02, y + 0.485, z0 + l - 0.02))
        box('linen', (x0 + 0.12, y + 0.46, z0 + 0.08), (x0 + w - 0.12, y + 0.56, z0 + 0.42))


def shelf(x0, z0, x1, z1, y, face=(0, 1), n=3, g='wood'):
    """Boards on a wall with crocks on them."""
    with part('p'):
        for i in range(n):
            yy = y + 0.42 * i
            box(g, (x0, yy, z0), (x1, yy + 0.03, z1))
            L = max(x1 - x0, z1 - z0); m = int(L / 0.28)
            for k in range(m):
                if R.random() < 0.25: continue
                t = (k + 0.5) / m
                cx, cz = (x0 + (x1 - x0) * t, 0.5 * (z0 + z1)) if x1 - x0 > z1 - z0 else (0.5 * (x0 + x1), z0 + (z1 - z0) * t)
                r = 0.05 + 0.035 * R.random(); h = 0.1 + 0.14 * R.random()
                cyl(R.choice(('clay', 'linen', 'iron', 'clay')), (cx, yy + 0.03, cz), (cx, yy + 0.03 + h, cz), r, 8, r1=r * R.uniform(0.6, 1.1))


# ============================================================================================ the desert: mud brick
def beams(x0, x1, z, y, n, out=0.42, back=None):
    """The roof's palm beams standing out of the wall, front and back."""
    for i in range(n):
        x = x0 + (x1 - x0) * (i + 0.5) / n + R.uniform(-0.06, 0.06)
        if K.LOD < 2: cyl('beam', (x, y + R.uniform(-0.02, 0.02), z - 0.1), (x, y - 0.03, z + out * R.uniform(0.75, 1.1)), 0.065, 6 if lod0() else 4, r1=0.05)
        if back is not None and K.LOD < 1: cyl('beam', (x, y, back + 0.1), (x, y - 0.03, back - out * 0.8), 0.06, 6, r1=0.05)


def mud_box(x0, z0, x1, z1, y1, t=0.42, front=(), back=(), left=(), right=(), parapet=0.55, base=DOWN, roof_col=True, inner='mud_in', g='mud'):
    """A room of mud brick: four walls, a flat roof one can stand on, a rounded parapet, waterspouts."""
    A = wall((x0, z1), (x1, z1), t, base, y1 + parapet, g, inner, front)               # (front: outside is +z)
    B = wall((x1, z0), (x0, z0), t, base, y1 + parapet, g, inner, back)
    C = wall((x0, z0), (x0, z1), t, base, y1 + parapet, g, inner, left)
    D = wall((x1, z1), (x1, z0), t, base, y1 + parapet, g, inner, right)
    i = t
    # the roof between the parapets, its underside, the parapet's top
    poly('mud_top', [(x0 + i, y1, z0 + i), (x1 - i, y1, z0 + i), (x1 - i, y1, z1 - i), (x0 + i, y1, z1 - i)], (0, 1, 0))
    if lod0():
        poly('ceil', [(x0 + i, y1 - 0.26, z0 + i), (x1 - i, y1 - 0.26, z0 + i), (x1 - i, y1 - 0.26, z1 - i), (x0 + i, y1 - 0.26, z1 - i)], (0, -1, 0))
        n = max(3, int((x1 - x0) / 0.75))
        for k in range(n):
            x = x0 + i + (x1 - x0 - 2 * i) * (k + 0.5) / n
            cyl('beam', (x, y1 - 0.30, z0 + i - 0.02), (x, y1 - 0.30, z1 - i + 0.02), 0.06, 6, caps=False)
    yt = y1 + parapet
    for (a, b, c, d) in ((x0, z1 - i, x1, z1), (x0, z0, x1, z0 + i), (x0, z0 + i, x0 + i, z1 - i), (x1 - i, z0 + i, x1, z1 - i)):
        poly('mud', [(a, yt, b), (c, yt, b), (c, yt, d), (a, yt, d)], (0, 1, 0))
    if K.LOD < 2:
        for (cx, cz) in ((x0, z0), (x1 - i, z0), (x0, z1 - i), (x1 - i, z1 - i)):
            box('mud', (cx, yt, cz), (cx + i, yt + 0.3, cz + i), batter=0.11, skip='y')
    if roof_col: solid((x0, y1 - 0.26, z0), (x1, y1, z1))
    return A, B, C, D


def floor_in(x0, z0, x1, z1, y=0.3, g='earth', deep=0.5):
    if lod0(): poly(g, [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], (0, 1, 0))
    solid((x0, y - deep, z0), (x1, y, z1))


def step(x0, z0, x1, z1, y, g='stone'):
    if K.LOD < 2: box(g, (x0, DOWN, z0), (x1, y, z1), col=True, skip='y')


def ramp(x0, x1, z, y, l, g):
    """From a floor's edge down into the ground before it."""
    if K.LOD > 1: return
    poly(g, [(x0, y, z), (x1, y, z), (x1, y - 0.62, z + l), (x0, y - 0.62, z + l)], (0, 1, 0.3))
    for s, x in ((-1, x0), (1, x1)): poly(g, [(x, y, z), (x, y - 0.62, z + l), (x, y - 1.2, z)], (s, 0, 0))
    for i in range(4): solid((x0, y - 1.2, z + l * i / 4), (x1, y - 0.62 * (i + 0.5) / 4, z + l * (i + 1) / 4))


def stairs(x0, x1, z0, dz, y0, y1, n, g='mud'):
    """An outer stair along z from (z0, y0) up to y1, solid below."""
    for i in range(n):
        a = z0 + dz * i / n; b = z0 + dz * (i + 1) / n; y = y0 + (y1 - y0) * (i + 1) / n
        lo, hi = min(a, b), max(a, b)
        if K.LOD < 2:
            poly(g, [(x0, y, lo), (x1, y, lo), (x1, y, hi), (x0, y, hi)], (0, 1, 0))
            yb = y - (y1 - y0) / n
            poly(g, [(x0, yb, a), (x1, yb, a), (x1, y, a), (x0, y, a)], (0, 0, -1 if dz > 0 else 1))
            for (x, k) in ((x0, -1), (x1, 1)): poly(g, [(x, DOWN, lo), (x, DOWN, hi), (x, y, hi), (x, y, lo)], (k, 0, 0))
        solid((x0, DOWN, lo), (x1, y, hi))
    e = z0 + dz
    if K.LOD < 2: poly(g, [(x0, DOWN, e), (x1, DOWN, e), (x1, y1, e), (x0, y1, e)], (0, 0, 1 if dz > 0 else -1))


def awning(x0, z0, x1, z1, y, sag=0.22, g='cloth', posts=True, slope=0.0):
    """A cloth on four poles, sagging in the middle."""
    n = 6 if lod0() else 2
    if K.LOD == 2: n = 1
    def q(i, j):
        a, b = i / n, j / n
        return (x0 + (x1 - x0) * a, y - sag * 16 * a * (1 - a) * b * (1 - b) - slope * b, z0 + (z1 - z0) * b)
    for i in range(n):
        for j in range(n):
            poly(g, [q(i, j), q(i + 1, j), q(i + 1, j + 1), q(i, j + 1)], (0, 1, 0)); poly(g, [q(i, j), q(i + 1, j), q(i + 1, j + 1), q(i, j + 1)], (0, -1, 0))
    if posts and K.LOD < 2:
        for (x, z, b) in ((x0, z0, 0), (x1, z0, 0), (x0, z1, 1), (x1, z1, 1)):
            cyl('beam', (x, DOWN * 0.5, z), (x + R.uniform(-0.05, 0.05), y - slope * b + 0.12, z), 0.05, 6 if lod0() else 4)
            solid((x - 0.05, 0, z - 0.05), (x + 0.05, y, z + 0.05))


def mud_a():
    """One room, an outer stair to the roof."""
    x0, x1, z0, z1, y1 = -3.7, 3.5, -7.2, -1.2, 3.15
    A, B, C, D = mud_box(x0, z0, x1, z1, y1, front=((0.9, 1.6, 1.35, 2.05), (3.1, 4.15, DOWN, 2.35), (5.5, 6.2, 1.35, 2.05)), back=((2.6, 3.2, 1.5, 2.1),), left=((2.6, 3.3, 1.35, 2.05),))
    for (u0, u1) in ((0.9, 1.6), (5.5, 6.2)): window(A, u0, u1, 1.35, 2.05, bars=True, sill=None)
    window(B, 2.6, 3.2, 1.5, 2.1, bars=True, sill=None); window(C, 2.6, 3.3, 1.35, 2.05, bars=True, sill=None)
    door_hole(A, 3.1, 4.15, 2.35, leaf='door')
    beams(x0 + 0.3, x1 - 0.3, z1, y1 - 0.12, 8, back=z0)
    floor_in(x0 + 0.4, z0 + 0.4, x1 - 0.4, z1 - 0.4); box('earth', (-0.6, -0.3, z1 - 0.44), (0.45, 0.3, z1), skip='yxXzZ')
    step(-0.9, z1, 0.75, z1 + 0.45, 0.15)
    stairs(x1, x1 + 0.95, z1 - 0.3, -4.9, 0.0, y1, 14)
    # the way from the stair's head over the parapet: a gap would need its wall cut - a block to step on instead
    box('mud', (x1 - 0.42, y1, z1 - 5.9), (x1 + 0.95, y1 + 0.28, z1 - 5.2), col=True) if K.LOD < 2 else None
    lamp(1.0, 2.35, z1 + 0.28)
    with part('p'):
        box('mud_in', (x0 + 0.42, 0.3, z0 + 0.42), (x0 + 1.15, 0.74, z1 - 0.42), col=True)       # the bench along the wall
        box('rug', (x0 + 0.42, 0.74, z0 + 0.6), (x0 + 1.12, 0.80, z1 - 0.7))
        for z in (-6.2, -4.2, -2.4): box('cloth', (x0 + 0.43, 0.80, z - 0.24), (x0 + 0.62, 1.16, z + 0.24))
    rug(-1.7, -5.9, 0.9, -3.1, 0.3); table(-0.4, -4.5, 0.3, 0.95, 0.95, 0.32)
    bed(x1 - 1.5, z0 + 0.5, 0.3); shelf(-1.6, z0 + 0.42, 0.6, z0 + 0.66, 1.35, n=2)
    for (x, z, r, h) in ((2.7, -2.0, 0.24, 0.62), (2.2, -1.95, 0.17, 0.4), (x0 - 0.35, z1 - 0.6, 0.26, 0.66), (x0 - 0.4, z1 - 1.25, 0.2, 0.42), (1.9, z1 + 0.35, 0.16, 0.36)): pot(x, z, 0.3 if z < z1 and x > x0 else 0.0, r, h)
    pot(-2.4, -6.1, y1, 0.22, 0.5); rug(-2.6, -4.6, -0.6, -2.4, y1 + 0.005, 'cloth')
    room_light(-0.2, 2.5, -4.2)
    shelter(x0, z0, x1, z1, y1); nograss(x0 - 1.2, z0 - 0.8, x1 + 1.6, 1.5)


def mud_b():
    """Two storeys on one side, a roof terrace with a cloth over it on the other."""
    x0, x1, z0, z1, y1, y2 = -5.2, 4.6, -8.4, -1.4, 3.2, 6.1
    A, B, C, D = mud_box(x0, z0, x1, z1, y1, front=((1.2, 1.9, 1.3, 2.1), (4.3, 5.5, DOWN, 2.55), (7.6, 8.3, 1.3, 2.1)), back=((2.2, 2.9, 1.5, 2.1), (6.9, 7.6, 1.5, 2.1)), right=((3.0, 3.7, 1.3, 2.1),))
    window(A, 1.2, 1.9, 1.3, 2.1, bars=True, sill=None); window(A, 7.6, 8.3, 1.3, 2.1, bars=True, sill=None)
    window(B, 2.2, 2.9, 1.5, 2.1, bars=True, sill=None); window(B, 6.9, 7.6, 1.5, 2.1, bars=True, sill=None); window(D, 3.0, 3.7, 1.3, 2.1, bars=True, sill=None)
    arch(A, 'mud', 4.3, 5.5, 1.95, 2.55)
    if not lod0(): A.face('dark', 4.3, 5.5, 0.3, 2.4, 0.03, 1)
    # the upper room on the left (closed: its door stands on the terrace)
    u0, u1 = x0 + 0.02, -0.6
    A2, B2, C2, D2 = mud_box(u0, z0 + 0.02, u1, z1 - 0.02, y2, t=0.36, base=y1, front=((1.0, 1.65, 4.3, 5.2), (2.8, 3.45, 4.3, 5.2)), left=((3.0, 3.7, 4.3, 5.2),))
    window(A2, 1.0, 1.65, 4.3, 5.2, shutters='door', sill=None); window(A2, 2.8, 3.45, 4.3, 5.2, shutters='door', sill=None); window(C2, 3.0, 3.7, 4.3, 5.2, shutters='door', sill=None)
    D2.block('door', 3.1, 4.0, -0.02, 0.05, y1, y1 + 2.05, fine=False)
    beams(x0 + 0.3, x1 - 0.3, z1, y1 - 0.12, 11); beams(u0 + 0.2, u1 - 0.2, z1, y2 - 0.12, 5, back=z0)
    floor_in(x0 + 0.4, z0 + 0.4, x1 - 0.4, z1 - 0.4); step(-1.1, z1, 0.5, z1 + 0.5, 0.15)
    awning(0.2, z0 + 0.7, x1 - 0.6, z1 - 0.8, y1 + 2.5, posts=False)
    if K.LOD < 2:
        for (x, z) in ((0.2, z0 + 0.7), (x1 - 0.6, z0 + 0.7), (0.2, z1 - 0.8), (x1 - 0.6, z1 - 0.8)): cyl('beam', (x, y1, z), (x, y1 + 2.6, z), 0.045, 6 if lod0() else 4)
    stairs(x1, x1 + 1.0, z1 - 0.2, -5.0, 0.0, y1, 14)
    if K.LOD < 2: box('mud', (x1 - 0.42, y1, z1 - 6.1), (x1 + 1.0, y1 + 0.28, z1 - 5.2), col=True)
    lamp(-1.35, 2.5, z1 + 0.28); lamp(0.85, 2.5, z1 + 0.28)
    # inside: a wall with a passage, benches, a hearth
    if lod0():
        W = wall((0.9, z0 + 0.42), (0.9, z1 - 0.42), 0.24, 0.0, y1 - 0.26, 'mud_in', 'mud_in', ((3.9, 4.9, 0.0, 2.3),))
    with part('p'):
        box('mud_in', (x0 + 0.42, 0.3, z0 + 0.42), (0.6, 0.72, z0 + 1.15), col=True); box('rug', (x0 + 0.5, 0.72, z0 + 0.44), (0.5, 0.78, z0 + 1.12))
        for x in (-4.2, -2.9, -1.6, -0.4): box('cloth', (x - 0.25, 0.78, z0 + 0.45), (x + 0.25, 1.14, z0 + 0.64))
        box('mud_in', (3.1, 0.3, z0 + 0.42), (4.15, 1.0, z0 + 1.1), col=True); box('dark', (3.35, 0.42, z0 + 1.06), (3.9, 0.8, z0 + 1.105))
    rug(-3.9, -6.6, -0.6, -3.6, 0.3); table(-2.2, -5.1, 0.3, 1.2, 0.9, 0.34); shelf(1.3, z0 + 0.42, 2.7, z0 + 0.66, 1.3, n=3)
    bed(3.1, -4.2, 0.3); rug(1.5, -5.6, 2.9, -2.6, 0.3, 'cloth')
    for (x, z, r, h) in ((x0 + 0.8, z1 - 0.8, 0.25, 0.65), (2.0, z1 - 0.75, 0.2, 0.45), (x0 - 0.3, z1 - 0.4, 0.24, 0.6), (1.2, z1 + 0.35, 0.18, 0.4)): pot(x, z, 0.3 if x > x0 and z < z1 else 0.0, r, h)
    for (x, z) in ((1.4, -6.6), (3.4, -2.8)): pot(x, z, y1, 0.22, 0.5)
    rug(1.0, -5.9, 3.2, -3.4, y1 + 0.005)
    room_light(-2.2, 2.5, -4.6); room_light(2.6, 2.5, -4.6)
    shelter(x0, z0, x1, z1, y1); nograss(x0 - 1.0, z0 - 0.8, x1 + 1.7, 1.5)


def mud_c():
    """A small house under a dome."""
    x0, x1, z0, z1, y1 = -2.9, 2.9, -7.0, -1.2, 2.7
    A, B, C, D = mud_box(x0, z0, x1, z1, y1, parapet=0.35, front=((2.35, 3.45, DOWN, 2.3),), left=((2.5, 3.1, 1.3, 1.95),), right=((2.6, 3.2, 1.3, 1.95),), back=((2.6, 3.2, 1.4, 2.0),))
    window(C, 2.5, 3.1, 1.3, 1.95, bars=True, sill=None); window(D, 2.6, 3.2, 1.3, 1.95, bars=True, sill=None); window(B, 2.6, 3.2, 1.4, 2.0, bars=True, sill=None)
    arch(A, 'mud', 2.35, 3.45, 1.75, 2.3)
    if not lod0(): A.face('dark', 2.35, 3.45, 0.3, 2.2, 0.03, 1)
    dome('mud', (0, y1 + 0.3, -4.1), 2.35, 2.0)
    if lod0(): cyl('mud', (0, y1 - 0.05, -4.1), (0, y1 + 0.32, -4.1), 2.42, 18, r1=2.38)
    solid((-1.7, y1, -5.8), (1.7, y1 + 1.7, -2.4))
    if K.LOD < 2: cyl('mud', (0, y1 + 2.25, -4.1), (0, y1 + 2.75, -4.1), 0.13, 6, r1=0.05)
    floor_in(x0 + 0.4, z0 + 0.4, x1 - 0.4, z1 - 0.4); step(-0.8, z1, 0.8, z1 + 0.42, 0.15)
    lamp(0.95, 2.2, z1 + 0.28)
    rug(-1.2, -5.2, 1.2, -2.6, 0.3); bed(x0 + 0.5, z0 + 0.5, 0.3); shelf(0.2, z0 + 0.42, 2.2, z0 + 0.66, 1.3, n=2)
    for (x, z, r, h) in ((2.05, -2.1, 0.23, 0.6), (2.1, -2.75, 0.17, 0.4), (x1 + 0.35, z1 - 0.7, 0.24, 0.6)): pot(x, z, 0.3 if x < x1 else 0.0, r, h)
    room_light(0, 2.3, -3.9)
    shelter(x0, z0, x1, z1, y1 + 0.3); nograss(x0 - 1.0, z0 - 0.8, x1 + 1.0, 1.4)


def mud_court():
    """A walled court: a gate, a room along its back, a lattice for shade, an oven."""
    X, Z0, Z1 = 7.2, -15.2, -1.0
    A, B, C, D = mud_box(-X, Z0, X, Z0 + 5.4, 3.2, front=((1.6, 2.3, 1.3, 2.1), (4.2, 5.3, DOWN, 2.35), (8.6, 9.7, DOWN, 2.35), (12.0, 12.7, 1.3, 2.1)), back=((3.0, 3.6, 1.5, 2.1), (10.0, 10.6, 1.5, 2.1)))
    window(A, 1.6, 2.3, 1.3, 2.1, bars=True, sill=None); window(A, 12.0, 12.7, 1.3, 2.1, bars=True, sill=None); window(B, 3.0, 3.6, 1.5, 2.1, bars=True, sill=None); window(B, 10.0, 10.6, 1.5, 2.1, bars=True, sill=None)
    door_hole(A, 4.2, 5.3, 2.35, leaf='door'); door_hole(A, 8.6, 9.7, 2.35, leaf='door', open_deg=80)
    beams(-X + 0.3, X - 0.3, Z0 + 5.4, 3.08, 14, out=0.4)
    floor_in(-X + 0.4, Z0 + 0.4, X - 0.4, Z0 + 5.0); step(-3.4, Z0 + 5.4, 2.9, Z0 + 5.85, 0.15)
    if lod0(): wall((0.1, Z0 + 0.42), (0.1, Z0 + 4.98), 0.3, 0.0, 2.94, 'mud_in', 'mud_in')
    # the court's wall and its gate
    h = 2.25; t = 0.4
    for (a, b, holes) in (((-X, Z1), (X, Z1), ((6.2, 8.2, DOWN, 9.0),)), ((-X, Z0 + 5.4), (-X, Z1), ()), ((X, Z1), (X, Z0 + 5.4), ())):
        if holes:
            for (u0, u1) in ((0, holes[0][0]), (holes[0][1], 2 * X)):
                box('mud', (-X + u0, DOWN, Z1 - t), (-X + u1, h, Z1), col=True, batter=0.0, skip='y')
        else:
            xa = a[0] if a[0] < 0 else a[0] - t
            box('mud', (xa, DOWN, Z0 + 5.4), (xa + t, h, Z1 - t), col=True, skip='y')
    for x in (-1.32, 1.0):                                      # the gate's piers and the beam over it
        box('mud', (x - 0.12, DOWN, Z1 - t - 0.12), (x + 0.44, 3.15, Z1 + 0.12), col=True, batter=0.05, skip='y')
    box('mud', (-1.4, 2.6, Z1 - t - 0.04), (1.4, 3.05, Z1 + 0.04), col=True)
    if lod0():
        for (s, a) in ((-1, 62), (1, 70)):                       # two leaves standing open
            with move(s * 0.98, 0, Z1 - t, -s * a):
                box('door', (0 if s < 0 else -0.95, 0.06, -0.03), (0.95 if s < 0 else 0, 2.5, 0.03))
    # shade: beams and mats over the left half
    if K.LOD < 2:
        for (x, z) in ((-6.4, -5.4), (-2.4, -5.4)): cyl('beam', (x, DOWN * .5, z), (x, 2.7, z), 0.07, 6); solid((x - .07, 0, z - .07), (x + .07, 2.7, z + .07))
        cyl('beam', (-6.8, 2.68, -5.4), (-1.9, 2.68, -5.4), 0.06, 6)
        for i in range(9 if lod0() else 4):
            x = -6.6 + 4.6 * i / (8 if lod0() else 3); cyl('beam', (x, 2.8, -9.9), (x, 2.74, -5.0), 0.035, 5)
    poly('straw', [(-6.7, 2.86, -9.8), (-2.0, 2.86, -9.8), (-2.0, 2.80, -5.1), (-6.7, 2.80, -5.1)], (0, 1, 0)); poly('straw', [(-6.7, 2.85, -9.8), (-2.0, 2.85, -9.8), (-2.0, 2.79, -5.1), (-6.7, 2.79, -5.1)], (0, -1, 0))
    with part('p'):
        dome('mud', (5.4, 0.25, -4.0), 0.85, 0.95, 14, 5); cyl('mud', (5.4, -0.4, -4.0), (5.4, 0.27, -4.0), 0.95, 14, r1=0.86); solid((4.6, 0, -4.8), (6.2, 1.1, -3.2))
        cyl('dark', (4.62, 0.5, -4.0), (4.70, 0.5, -4.0), 0.24, 10)
        for k in range(9): cyl('beam', (5.9 + 0.12 * (k % 3), 0.06 + 0.1 * (k // 3), -2.6), (5.9 + 0.12 * (k % 3), 0.06 + 0.1 * (k // 3), -1.7), 0.05, 6)
    rug(-6.2, -8.8, -2.6, -6.2, 0.03); table(-4.4, -7.5, 0.03, 1.2, 0.9, 0.33)
    for (x, z) in ((-5.6, -7.5), (-4.4, -6.55), (-3.2, -7.5)):
        with part('p'): box('cloth', (x - 0.28, 0.05, z - 0.28), (x + 0.28, 0.2, z + 0.28), batter=0.05)
    rug(-5.6, Z0 + 1.2, -1.6, Z0 + 4.0, 0.3); bed(-X + 0.5, Z0 + 0.6, 0.3); bed(X - 1.55, Z0 + 0.6, 0.3); shelf(1.0, Z0 + 0.42, 4.2, Z0 + 0.66, 1.3, n=2)
    for (x, z, r, hh) in ((-6.2, -9.0, .26, .68), (-1.4, -9.2, .22, .5), (3.6, -9.2, .25, .62), (6.2, -8.7, .2, .45), (1.75, -0.4, .24, .55), (-1.75, -0.45, .24, .55)): pot(x, z, 0, r, hh)
    lamp(-1.55, 2.4, Z1 + 0.35); lamp(0.2, 2.45, Z0 + 5.68)
    room_light(-3.4, 2.5, Z0 + 2.7); room_light(3.8, 2.5, Z0 + 2.7)
    shelter(-X, Z0, X, Z0 + 5.4, 3.2); nograss(-X - 0.8, Z0 - 0.8, X + 0.8, 1.2)


def mud_tower():
    """The watchtower: tapering, with its scaffold beams left in the walls."""
    x, zc = 2.3, -3.2
    H = 10.2; k = 0.75
    if K.LOD < 2:
        g = 'mud'; r0, r1 = x, x - k
        z0, z1 = zc - r0, zc + r0
        box(g, (-r0, DOWN, zc - r0), (r0, H, zc + r0), batter=k, skip='y')
        for (sx, sz) in ((-1, -1), (1, -1), (-1, 1), (1, 1)): box(g, (sx * r1 - (0.55 if sx > 0 else 0), H, zc + sz * r1 - (0.55 if sz > 0 else 0)), (sx * r1 + (0.55 if sx < 0 else 0), H + 1.1, zc + sz * r1 + (0.55 if sz < 0 else 0)), batter=0.14)
        for s in range(4):
            with move(0, 0, zc, 90 * s): box(g, (-0.28, H, r1 - 0.4), (0.28, H + 0.7, r1), batter=0.1)
    else: box('mud', (-x, DOWN, zc - x), (x, H + 0.6, zc + x), batter=k, skip='y')
    for lvl in range(4):
        y = 2.9 + 2.1 * lvl; r = x - k * (y - DOWN) / (H - DOWN)
        for s in range(4):
            with move(0, 0, zc, 90 * s):
                if K.LOD < 2:
                    for u in (-0.8, 0.0, 0.8): cyl('beam', (u, y, r - 0.1), (u, y, r + 0.5), 0.05, 6 if lod0() else 4)
                if lvl in (1, 3) and K.LOD < 2: box('dark', (-0.16, y + 0.55, r - 0.35), (0.16, y + 1.25, r - 0.02 + 0.0))
    if K.LOD < 2:
        with move(0, 0, zc): box('door', (-0.5, 0.0, x - 0.42), (0.5, 2.0, x - 0.02)); box('beam', (-0.7, 2.0, x - 0.5), (0.7, 2.2, x + 0.04))
    solid((-x + 0.1, DOWN, zc - x + 0.1), (x - 0.1, H, zc + x - 0.1))
    lamp(0.95, 2.5, zc + x + 0.12); nograss(-3, zc - 3, 3, 0.6)


def mud_well():
    """The middle of the oasis: the well under its frame, a trough, a market cloth with rugs and baskets."""
    if K.LOD < 2:
        n = 14 if lod0() else 8
        for (r, r1, y0, y1, k) in ((1.05, 1.0, DOWN, 0.85, 1), (0.72, 0.72, -1.2, 0.85, -1)):
            for i in range(n):
                a, b = K.TAU * i / n, K.TAU * (i + 1) / n
                q = lambda t, rr, y: (rr * math.cos(t), y, -4.0 + rr * math.sin(t))
                poly('stone', [q(a, r, y0), q(b, r, y0), q(b, r1, y1), q(a, r1, y1)], (k * math.cos(0.5 * (a + b)), 0, k * math.sin(0.5 * (a + b))))
                if k > 0: poly('stone', [q(a, 1.0, y1), q(b, 1.0, y1), q(b, 0.72, y1), q(a, 0.72, y1)], (0, 1, 0))
        cyl('water', (0, 0.2, -4.0), (0, 0.22, -4.0), 0.73, 12)
        for s in (-1, 1): cyl('beam', (s * 1.18, DOWN * .5, -4.0), (s * 1.0, 2.5, -4.0), 0.08, 6)
        cyl('beam', (-1.3, 2.45, -4.0), (1.3, 2.45, -4.0), 0.07, 6)
        if lod0():
            cyl('wood', (-0.16, 2.12, -4.0), (0.16, 2.12, -4.0), 0.15, 10); cyl('rope', (0.0, 0.95, -3.86), (0.0, 2.12, -3.86), 0.012, 5)
            cyl('wood', (0, 0.86, -3.75), (0, 1.12, -3.75), 0.11, 10, r1=0.14)
    solid((-1.0, 0, -5.0), (1.0, 0.85, -3.0))
    box('stone', (1.9, DOWN, -4.6), (3.9, 0.55, -3.8), skip='y', col=True)
    if K.LOD < 2: box('water', (2.05, 0.4, -4.45), (3.75, 0.56, -3.95), skip='y')
    awning(-5.6, -6.0, -2.4, -2.4, 2.55, slope=0.25)
    rug(-5.4, -5.8, -2.6, -2.7, 0.03)
    with part('p'):
        for (x, z, m) in ((-5.0, -5.2, 'clay'), (-4.4, -5.3, 'cloth'), (-3.8, -5.2, 'straw'), (-3.2, -5.3, 'clay'), (-5.0, -4.4, 'straw'), (-3.1, -4.5, 'cloth')):
            cyl('straw', (x, 0.05, z), (x, 0.3, z), 0.2, 10, r1=0.25); cyl(m, (x, 0.24, z), (x, 0.33, z), 0.22, 10, r1=0.05)
        for k in range(3): cyl('rug', (-5.2, 0.13 + 0.0 * k, -3.4 + 0.24 * k), (-4.1, 0.13, -3.4 + 0.24 * k), 0.1, 8)
    stool(-3.3, -3.4, 0.03, 0.4)
    for (x, z, r, h) in ((1.5, -5.6, .25, .62), (0.9, -5.8, .2, .46), (-1.7, -2.4, .23, .55), (4.2, -5.0, .22, .5)): pot(x, z, 0, r, h)
    lamp(-2.4, 2.2, -2.15); nograss(-6.2, -7.0, 4.8, 0.0)


# ============================================================================================ timber and stone: the green country
def gable_roof(x0, x1, z0, z1, ye, yr, g, over=0.35, side=0.3, th=0.12, under='wood'):
    """A roof whose ridge runs along x: two slopes with their thickness, the gable's ends."""
    zm = 0.5 * (z0 + z1); k = (yr - ye) / (0.5 * (z1 - z0))
    a0, a1 = x0 - side, x1 + side
    for s in (1, -1):
        ze = zm + s * (0.5 * (z1 - z0) + over); yl = ye - k * over
        T = [(a0, yl + th, ze), (a1, yl + th, ze), (a1, yr + th, zm), (a0, yr + th, zm)]
        B = [(a0, yl, ze), (a1, yl, ze), (a1, yr, zm), (a0, yr, zm)]
        poly(g, T, (0, 1, s * k))
        if K.LOD < 2:
            poly(under, B, (0, -1, -s * k)); poly('fascia', [B[0], B[1], T[1], T[0]], (0, 0, s))
            for (x, i, j, n) in ((a0, 0, 3, -1), (a1, 1, 2, 1)): poly('fascia', [B[i], B[j], T[j], T[i]], (n, 0, 0))
    if lod0():
        cyl('ridge', (a0, yr + th + 0.0, zm), (a1, yr + th + 0.0, zm), 0.09, 8)
        for s in (1, -1):
            ze = zm + s * (0.5 * (z1 - z0) + over + 0.06); yl = ye - k * over + 0.02
            cyl('iron', (a0, yl, ze), (a1, yl, ze), 0.055, 6)
    # it carries: steps of boxes under the slopes
    n = 5
    for i in range(n):
        h0 = 0.5 * (z1 - z0) * (1 - (i + 1) / n); y0 = ye + (yr - ye) * i / n
        solid((x0, y0, zm - 0.5 * (z1 - z0) * (1 - i / n)), (x1, y0 + (yr - ye) / n, zm + 0.5 * (z1 - z0) * (1 - i / n)))


def gable_ends(x0, x1, z0, z1, y, yr, outer, inner=None, t=0.3):
    zm = 0.5 * (z0 + z1)
    for (x, n) in ((x0, -1), (x1, 1)):
        za, zb = (z0, z1) if n < 0 else (z1, z0)
        top = K.TOPS.get((round(x, 3), round(x, 3), round(za, 3), round(zb, 3), round(y, 3))) if lod0() else None
        zs = sorted(p[2] for p in top) if top else [z0, z1]
        for (p, q) in zip(zs, zs[1:]):
            if q - p < 1e-4: continue
            poly(outer, [(x, y, p), (x, y, q), (x, yr, zm)], (n, 0, 0))
            if inner and lod0(): poly(inner, [(x - n * t, y, p), (x - n * t, y, q), (x - n * t, yr, zm)], (-n, 0, 0))


def house_box(x0, z0, x1, z1, y1, outer, front=(), back=(), left=(), right=(), t=0.32, inner='wall_in', base=DOWN):
    A = wall((x0, z1), (x1, z1), t, base, y1, outer, inner, front); B = wall((x1, z0), (x0, z0), t, base, y1, outer, inner, back)
    C = wall((x0, z0), (x0, z1), t, base, y1, outer, inner, left); D = wall((x1, z1), (x1, z0), t, base, y1, outer, inner, right)
    return A, B, C, D


def plinth(x0, z0, x1, z1, y=0.34, o=0.07, g='stone', gap=None):
    """A course of stone round a house's foot, with a gap at the door."""
    if K.LOD == 2: return
    for (a, b, c, d) in ((x0 - o, z0 - o, x1 + o, z0), (x0 - o, z0, x0, z1), (x1, z0, x1 + o, z1)): box(g, (a, DOWN, b), (c, y, d), skip='y')
    e = [(x0 - o, x1 + o)] if gap is None else [(x0 - o, gap[0]), (gap[1], x1 + o)]
    for (a, c) in e: box(g, (a, DOWN, z1), (c, y, z1 + o), skip='y')


def chimney(x, z, y0, y1, w=0.62, g='brick'):
    box(g, (x - w / 2, y0, z - w / 2), (x + w / 2, y1, z + w / 2), skip='y')
    if K.LOD < 2: box(g, (x - w / 2 - 0.06, y1 - 0.22, z - w / 2 - 0.06), (x + w / 2 + 0.06, y1 - 0.08, z + w / 2 + 0.06)); cyl('clay', (x, y1, z), (x, y1 + 0.38, z), 0.13, 8, r1=0.11)


def hearth(x, z, y, k=1):
    """A fireplace on a wall at x, opening along +x * k."""
    with part('p'):
        a, b = (x, x + 0.6 * k) if k > 0 else (x + 0.6 * k, x)
        box('stone', (a, y, z - 0.8), (b, y + 1.15, z - 0.45), col=True); box('stone', (a, y, z + 0.45), (b, y + 1.15, z + 0.8), col=True); box('stone', (a, y + 0.85, z - 0.8), (b, y + 1.15, z + 0.8))
        box('wood', (a - 0.05, y + 1.15, z - 0.9), (b + 0.05, y + 1.23, z + 0.9)); box('dark', (min(x, x + 0.05 * k), y, z - 0.45), (max(x, x + 0.05 * k), y + 0.85, z + 0.45))
        for i in range(3): cyl('beam', (x + 0.32 * k, y + 0.06 + 0.07 * (i == 2), z - 0.26 + 0.05 * i), (x + 0.36 * k, y + 0.06 + 0.07 * (i == 2), z + 0.26 - 0.05 * i), 0.05, 6)
        cyl('ember', (x + 0.32 * k, y + 0.03, z - 0.2), (x + 0.32 * k, y + 0.05, z + 0.2), 0.09, 6)


def chair(x, z, y, deg, g='wood'):
    with part('p'):
        with move(x, y, z, deg):
            box(g, (-0.21, 0.42, -0.21), (0.21, 0.46, 0.21))
            for (a, b) in ((-0.19, -0.19), (0.19, -0.19), (-0.19, 0.19), (0.19, 0.19)): box(g, (a - 0.02, 0, b - 0.02), (a + 0.02, 0.92 if b < 0 else 0.42, b + 0.02))
            for yy in (0.6, 0.78): box(g, (-0.19, yy, -0.205), (0.19, yy + 0.08, -0.18))


def sea_a():
    """A whitewashed cottage: two rooms, painted shutters."""
    x0, x1, z0, z1, y1, yr = -4.3, 4.3, -7.6, -1.5, 2.75, 5.5
    A, B, C, D = house_box(x0, z0, x1, z1, y1, 'render', front=((1.0, 2.0, 1.15, 2.15), (3.75, 4.75, DOWN, 2.3), (6.3, 7.3, 1.15, 2.15)), back=((1.2, 2.1, 1.2, 2.1), (6.4, 7.3, 1.2, 2.1)), left=((2.6, 3.4, 1.2, 2.1),))
    for (u0, u1) in ((1.0, 2.0), (6.3, 7.3)): window(A, u0, u1, 1.15, 2.15, 'frame', 'paint')
    window(B, 1.2, 2.1, 1.2, 2.1, 'frame'); window(B, 6.4, 7.3, 1.2, 2.1, 'frame'); window(C, 2.6, 3.4, 1.2, 2.1, 'frame', 'paint')
    door_hole(A, 3.75, 4.75, 2.3, 'frame', 'paint', plain='paint')
    gable_ends(x0, x1, z0, z1, y1, yr, 'render'); gable_roof(x0, x1, z0, z1, y1, yr, 'roof')
    if K.LOD < 2:
        with move(x0 - 0.0, 0, 0): pass
        cyl('dark', (x0 - 0.015, 4.1, -4.55), (x0 + 0.02, 4.1, -4.55), 0.24, 12)
    chimney(2.9, -5.3, 3.6, 6.45); plinth(x0, z0, x1, z1, gap=(-0.6, 0.5))
    floor_in(x0 + 0.3, z0 + 0.3, x1 - 0.3, z1 - 0.3, g='boards')
    if lod0():
        box('boards', (-0.55, -0.2, z1 - 0.34), (0.45, 0.3, z1), skip='yxXzZ')
        poly('wall_in', [(x0 + .3, y1, z0 + .3), (x1 - .3, y1, z0 + .3), (x1 - .3, y1, z1 - .3), (x0 + .3, y1, z1 - .3)], (0, -1, 0))
        for x in (-2.9, -1.4, 0.1, 1.6, 3.1): box('beam', (x - 0.07, y1 - 0.16, z0 + 0.3), (x + 0.07, y1, z1 - 0.3))
        wall((1.3, z0 + 0.32), (1.3, z1 - 0.32), 0.12, 0.3, y1, 'wall_in', 'wall_in', ((3.2, 4.1, 0.3, 2.3),))
    step(-1.0, z1, 0.9, z1 + 0.95, 0.15)
    box('wood', (-1.05, 2.5, z1), (0.95, 2.58, z1 + 0.85)) if K.LOD < 2 else None          # the little roof over the door
    if lod0():
        for x in (-0.95, 0.85): poly('wood', [(x, 1.95, z1), (x, 2.5, z1), (x, 2.5, z1 + 0.6)], (1, 0, 0)); poly('wood', [(x, 1.95, z1), (x, 2.5, z1), (x, 2.5, z1 + 0.6)], (-1, 0, 0))
    lamp(-1.2, 2.05, z1 + 0.28)
    table(-1.9, -4.4, 0.3); chair(-1.9, -3.7, 0.3, 180); chair(-1.9, -5.1, 0.3, 0); chair(-3.0, -4.4, 0.3, 90); hearth(x0 + 0.31, -4.5 - 1.4, 0.3)
    shelf(-1.4, z0 + 0.32, 0.6, z0 + 0.56, 1.3, n=3); bed(x1 - 1.45, z0 + 0.5, 0.3, cover='cloth'); rug(-3.1, -5.6, -0.7, -3.2, 0.3); rug(1.7, -4.4, 2.7, -2.6, 0.3, 'cloth')
    with part('p'):
        box('wood', (2.6, 0, z1 + 0.06), (4.0, 0.06, z1 + 0.5)); box('wood', (2.6, 0.42, z1 + 0.1), (4.0, 0.47, z1 + 0.5)); box('wood', (2.7, 0, z1 + 0.15), (2.78, 0.42, z1 + 0.45)); box('wood', (3.82, 0, z1 + 0.15), (3.9, 0.42, z1 + 0.45)); solid((2.6, 0, z1 + 0.1), (4.0, 0.47, z1 + 0.5))
        for (x, z) in ((-3.9, z1 + 0.35), (-3.3, z1 + 0.35)): box('wood', (x - 0.25, 0, z - 0.2), (x + 0.25, 0.32, z + 0.2))
        for k in range(4): cyl('float', (x1 + 0.12, 1.75 - 0.22 * k, -3.0 + 0.04 * k), (x1 + 0.3, 1.75 - 0.22 * k, -3.0 + 0.04 * k), 0.1, 10)
    room_light(-1.6, 2.3, -4.4); room_light(2.7, 2.3, -4.4)
    shelter(x0, z0, x1, z1, y1); nograss(x0 - 0.5, z0 - 0.5, x1 + 0.5, z1 + 1.6)


def dormer(x, zf, y, zm, yr, w=1.5):
    """A window standing out of the front slope: its face at zf, its own small roof back to the ridge."""
    h = 1.25; W = Wall((x - w / 2, zf), (x + w / 2, zf), 0.2)
    W.face('render', 0, w, y, y + h, 0, 1)
    if lod0():
        m = win_mat(); W.face(m, 0.3, w - 0.3, y + 0.25, y + h - 0.1, 0.012, 1)
        for (a, b, c, d) in ((0.24, 0.32, 0.2, h - 0.05), (w - 0.32, w - 0.24, 0.2, h - 0.05), (0.32, w - 0.32, 0.2, 0.28), (0.32, w - 0.32, h - 0.13, h - 0.05), (w / 2 - 0.03, w / 2 + 0.03, 0.28, h - 0.1)): W.block('frame', a, b, 0, 0.05, y + c, y + d)
    else: W.face('l_' + win_mat(), 0.3, w - 0.3, y + 0.25, y + h - 0.1, 0.02, 1)
    zb = zm - 0.0
    for s in (-1, 1): poly('render', [(x + s * w / 2, y, zf), (x + s * w / 2, y + h, zf), (x + s * w / 2, y + h, zb), (x + s * w / 2, y, zb)], (s, 0, 0))
    yt = y + h + 0.55
    poly('render', [(x - w / 2, y + h, zf), (x + w / 2, y + h, zf), (x, yt, zf)], (0, 0, 1))
    for s in (-1, 1):
        poly('roof', [(x + s * (w / 2 + 0.15), y + h - 0.08, zf + 0.2), (x, yt + 0.06, zf + 0.2), (x, yt + 0.06, zb), (x + s * (w / 2 + 0.15), y + h - 0.08, zb)], (s * 0.6, 1, 0))
        if lod0(): poly('wood', [(x + s * (w / 2 + 0.15), y + h - 0.10, zf + 0.2), (x, yt + 0.04, zf + 0.2), (x, yt + 0.04, zb), (x + s * (w / 2 + 0.15), y + h - 0.10, zb)], (-s * 0.6, -1, 0))


def sea_b():
    """The harbour's larger house: a floor under the roof with dormers, a porch to sit in."""
    x0, x1, z0, z1, y1, yr = -5.6, 5.6, -9.4, -2.6, 2.95, 6.7
    A, B, C, D = house_box(x0, z0, x1, z1, y1, 'render', front=((1.1, 2.2, 1.1, 2.25), (3.5, 4.6, 1.1, 2.25), (5.6, 6.65, DOWN, 2.35), (8.6, 9.9, 1.1, 2.25)), back=((1.4, 2.4, 1.2, 2.15), (5.0, 5.9, 1.2, 2.15), (8.6, 9.6, 1.2, 2.15)), left=((2.8, 3.8, 1.2, 2.15),), right=((2.9, 3.9, 1.2, 2.15),))
    for (u0, u1) in ((1.1, 2.2), (3.5, 4.6), (8.6, 9.9)): window(A, u0, u1, 1.1, 2.25, 'frame', 'paint')
    for (u0, u1) in ((1.4, 2.4), (5.0, 5.9), (8.6, 9.6)): window(B, u0, u1, 1.2, 2.15, 'frame')
    window(C, 2.8, 3.8, 1.2, 2.15, 'frame', 'paint'); window(D, 2.9, 3.9, 1.2, 2.15, 'frame', 'paint')
    door_hole(A, 5.6, 6.65, 2.35, 'frame', 'paint', plain='paint')
    gable_ends(x0, x1, z0, z1, y1, yr, 'render'); gable_roof(x0, x1, z0, z1, y1, yr, 'roof', over=0.4)
    for x in (-3.0, 3.0): dormer(x, z1 - 0.35, 3.15, 0.5 * (z0 + z1), yr)
    for x in (x0, x1):
        s = -1 if x < 0 else 1
        if K.LOD < 2: W = Wall((x, z0), (x, z1), 0.3) if s < 0 else Wall((x, z1), (x, z0), 0.3); W.face('l_' + win_mat(), 2.95, 3.85, 3.7, 4.8, 0.02, 1); [W.block('frame', a, b, 0, 0.05, c, d) for (a, b, c, d) in ((2.88, 2.96, 3.65, 4.85), (3.84, 3.92, 3.65, 4.85), (2.96, 3.84, 3.62, 3.7), (2.96, 3.84, 4.8, 4.88))] if lod0() else None
    chimney(-4.6, -6.0, 3.9, 7.7); chimney(4.6, -6.0, 3.9, 7.7); plinth(x0, z0, x1, z1, gap=(-0.05, 1.1))
    floor_in(x0 + 0.3, z0 + 0.3, x1 - 0.3, z1 - 0.3, g='boards')
    if lod0():
        box('boards', (0.0, -0.2, z1 - 0.34), (1.05, 0.3, z1), skip='yxXzZ')
        poly('wall_in', [(x0 + .3, y1 - 0.05, z0 + .3), (x1 - .3, y1 - 0.05, z0 + .3), (x1 - .3, y1 - 0.05, z1 - .3), (x0 + .3, y1 - 0.05, z1 - .3)], (0, -1, 0))
        for i in range(8): x = x0 + 0.9 + i * 1.35; box('beam', (x - 0.07, y1 - 0.2, z0 + 0.3), (x + 0.07, y1 - 0.05, z1 - 0.3))
        wall((1.9, z0 + 0.32), (1.9, z1 - 0.32), 0.12, 0.3, y1, 'wall_in', 'wall_in', ((3.6, 4.5, 0.3, 2.3),))
    # the porch: a floor of boards, posts, its own low roof
    if K.LOD < 2:
        box('stone', (-2.2, DOWN, z1 + 0.0), (3.6, 0.17, z1 + 2.1), skip='y', col=True); box('boards', (-2.2, 0.17, z1), (3.6, 0.23, z1 + 2.15))
        for x in (-2.1, 0.0, 1.5, 3.5): box('frame', (x - 0.06, 0.2, z1 + 1.95), (x + 0.06, 2.4, z1 + 2.07), col=True)
        box('frame', (-2.2, 2.35, z1 + 1.93), (3.6, 2.5, z1 + 2.09))
        for (a, b) in ((-2.1, 0.0), (1.5, 3.5)):
            box('frame', (a, 1.0, z1 + 1.98), (b, 1.06, z1 + 2.05)); solid((a, 0.2, z1 + 1.96), (b, 1.06, z1 + 2.07))
            if lod0():
                n = int((b - a) / 0.14)
                for i in range(1, n): u = a + (b - a) * i / n; box('frame', (u - 0.014, 0.25, z1 + 2.0), (u + 0.014, 1.0, z1 + 2.03))
    P0 = [(-2.4, 2.45, z1 + 2.35), (3.8, 2.45, z1 + 2.35), (3.8, 3.0, z1 - 0.1), (-2.4, 3.0, z1 - 0.1)]
    poly('roof', [K.add(p, (0, 0.09, 0)) for p in P0], (0, 1, 0.3))
    if K.LOD < 2: poly('wood', P0, (0, -1, -0.3)); poly('fascia', [P0[0], P0[1], K.add(P0[1], (0, 0.09, 0)), K.add(P0[0], (0, 0.09, 0))], (0, 0, 1))
    step(-0.1, z1 + 2.1, 1.6, z1 + 2.6, 0.1); lamp(-0.35, 2.05, z1 + 0.28)
    table(-2.6, -5.8, 0.3, 1.7, 0.9)
    for (x, d) in ((-3.1, 180), (-2.1, 180)): chair(x, -5.05, 0.3, d); chair(x, -6.55, 0.3, 0)
    hearth(x0 + 0.31, -6.0, 0.3); rug(-4.4, -7.4, -0.9, -4.2, 0.3); shelf(-1.4, z0 + 0.32, 1.2, z0 + 0.58, 1.3, n=3)
    bed(x1 - 1.95, z0 + 0.55, 0.3, 1.5, 2.05, cover='cloth'); rug(2.5, -6.6, 4.6, -4.6, 0.3, 'rug'); stool(3.0, -3.6, 0.3)
    table(-1.3, z1 + 1.0, 0.23, 0.9, 0.6, 0.6); chair(-0.55, z1 + 0.95, 0.23, 90); chair(-1.9, z1 + 0.95, 0.23, 90)
    room_light(-2.4, 2.4, -5.8); room_light(3.7, 2.4, -5.8)
    shelter(x0, z0, x1, z1, y1); nograss(x0 - 0.5, z0 - 0.5, x1 + 0.5, z1 + 3.0)


def hull(L, B, H, g, inside, x=0.0, y=0.0, z=0.0, deg=0.0, flip=False, seats=True, lod_ok=2):
    """An open boat (its bow toward +z of its own frame), or one lying keel up."""
    if K.LOD > lod_ok: return
    n, m = (10, 5) if lod0() else (4, 2)
    if K.LOD == 2: n, m = 3, 1
    def sec(t, s, inn):                     # t 0 stern .. 1 bow, s -1 .. 1 round the frame
        w = 0.5 * B * (1 - max(0.0, (t - 0.45) / 0.55) ** 2.2) * (0.78 + 0.22 * min(1.0, t / 0.3)) - (0.05 if inn else 0.0)
        a = abs(s); xx = math.copysign(max(w, 0.0) * (a ** 0.55 if a > 0 else 0), s)
        sheer = H + 0.28 * max(0.0, t - 0.4) ** 2 * 2.0 + 0.05 * (1 - t)
        yy = sheer * (a ** 2.1) + (0.05 if inn else 0.0) + 0.16 * max(0.0, (t - 0.75) / 0.25) ** 2 * (1 - a)
        return (xx, min(yy, sheer), L * (t - 0.5))
    with move(x, y, z, deg):
        fl = (lambda p: (p[0], H + 0.12 - p[1], p[2])) if flip else (lambda p: p)
        for i in range(n):
            for j in range(-m, m):
                t0, t1, s0, s1 = i / n, (i + 1) / n, j / m, (j + 1) / m
                o = [fl(sec(t0, s0, 0)), fl(sec(t1, s0, 0)), fl(sec(t1, s1, 0)), fl(sec(t0, s1, 0))]; mid = 0.5 * (s0 + s1)
                poly(g, o, (mid, (0.6 if flip else -0.6) * (1.1 - abs(mid)), 0))
                if not flip and K.LOD < 2:
                    q = [sec(t0, s0, 1), sec(t1, s0, 1), sec(t1, s1, 1), sec(t0, s1, 1)]; poly(inside, q, (-mid, 0.6 * (1.1 - abs(mid)), 0))
        T = [fl(sec(0, j / m, 0)) for j in range(-m, m + 1)]
        for j in range(len(T) - 2): poly(g, [T[0], T[j + 1], T[j + 2]], (0, 0, -1)); poly(inside, [T[0], T[j + 1], T[j + 2]], (0, 0, 1)) if not flip else None
        if lod0():
            for s in (-1, 1):
                for i in range(n):
                    a, b = fl(sec(i / n, s, 0)), fl(sec((i + 1) / n, s, 0)); cyl('wood', a, b, 0.03, 5, caps=False)
            if seats and not flip:
                for t in (0.22, 0.5, 0.74):
                    w = abs(sec(t, 0.8, 1)[0]); box('wood', (-w, H * 0.62, L * (t - 0.5) - 0.12), (w, H * 0.62 + 0.03, L * (t - 0.5) + 0.12))
                for s in (-1, 1): cyl('wood', (s * 0.2, H * 0.72, -L * 0.36), (s * 0.34, H * 0.7, L * 0.2), 0.022, 5)
        if flip: solid((-B / 2 + 0.1, 0, -L / 2 + 0.2), (B / 2 - 0.1, H, L / 2 - 0.4))
        else: solid((-B / 2 + 0.05, 0, -L / 2), (B / 2 - 0.05, H * 0.9, L / 2 - 0.4))


def planks(W, g, u0, u1, y0, y1, w=0.18):
    """Battens over the joints of a boarded wall."""
    if not lod0(): return
    n = int((u1 - u0) / (w * 2))
    for i in range(n + 1): u = u0 + (u1 - u0) * i / n; W.block(g, u - 0.022, u + 0.022, 0.0, 0.022, y0, y1)


def sea_shed():
    """The boathouse: boarded, its doors open to the water, a boat being mended inside."""
    x0, x1, z0, z1, y1, yr = -3.4, 3.4, -9.6, -1.2, 2.9, 5.2
    A, B, C, D = house_box(x0, z0, x1, z1, y1, 'planks', front=((1.5, 5.3, DOWN, 2.65),), left=((3.4, 4.4, 1.3, 2.0),), right=((3.6, 4.6, 1.3, 2.0),), t=0.14, inner='planks_in')
    if not lod0(): A.face('dark', 1.5, 5.3, 0.0, 2.65, 0.03, 1)
    window(C, 3.4, 4.4, 1.3, 2.0, 'frame'); window(D, 3.6, 4.6, 1.3, 2.0, 'frame')
    for (W, L) in ((C, 8.4), (D, 8.4), (B, 6.8)): planks(W, 'planks', 0.05, L - 0.05, 0.0, y1 - 0.05)
    gable_ends(x0, x1, z0, z1, y1, y1 + 0.001, 'planks')
    # its ridge runs toward the water: the gable faces the front
    xm = 0.0
    for z, n in ((z1, 1), (z0, -1)): poly('planks', [(x0, y1, z), (x1, y1, z), (xm, yr, z)], (0, 0, n)); poly('planks_in', [(x0, y1, z - 0.14 * n), (x1, y1, z - 0.14 * n), (xm, yr, z - 0.14 * n)], (0, 0, -n)) if lod0() else None
    k = (yr - y1) / 3.4; o = 0.35
    for s in (1, -1):
        q = [(s * (3.4 + o), y1 - k * o, z1 + 0.35), (xm, yr, z1 + 0.35), (xm, yr, z0 - 0.35), (s * (3.4 + o), y1 - k * o, z0 - 0.35)]
        poly('roof_b', [K.add(p, (0, 0.1, 0)) for p in q], (s * k, 1, 0))
        if K.LOD < 2:
            poly('planks_in', q, (-s * k, -1, 0))
            for (a, b, n) in ((0, 1, 1), (3, 2, -1)): poly('fascia', [q[a], q[b], K.add(q[b], (0, 0.1, 0)), K.add(q[a], (0, 0.1, 0))], (0, 0, n))
    solid((x0, y1, z0), (x1, y1 + 0.8, z1)); solid((-1.7, y1 + 0.8, z0), (1.7, yr, z1))
    if lod0():
        for s in (-1, 1):
            with move(s * 1.9, 0, z1, -s * 100):
                a, b = (0, 1.85) if s < 0 else (-1.85, 0)
                box('paint', (a, 0.06, -0.03), (b, 2.6, 0.03)); box('paint', (a + 0.05, 0.4, 0.03), (b - 0.05, 0.52, 0.055)); box('paint', (a + 0.05, 2.1, 0.03), (b - 0.05, 2.22, 0.055))
    solid((-3.9, 0, z1), (-1.85, 2.6, z1 + 0.2)) if False else None
    floor_in(x0 + 0.14, z0 + 0.14, x1 - 0.14, z1, y=0.08, g='boards'); ramp(-1.9, 1.9, z1, 0.08, 1.7, 'boards')
    with part('p'):
        for z in (-6.8, -4.2): box('wood', (-1.0, 0.08, z - 0.08), (1.0, 0.62, z + 0.08), col=True)
        for k in range(3): cyl('float', (x0 + 0.35, 0.3, -2.4 - 0.5 * k), (x0 + 0.35, 0.62, -2.4 - 0.5 * k), 0.17, 10)
        box('wood', (x1 - 0.85, 0.85, -8.8), (x1 - 0.16, 0.92, -5.4), col=True); [box('wood', (x1 - 0.8, 0.08, z), (x1 - 0.72, 0.85, z + 0.08)) for z in (-8.7, -7.0, -5.5)]
        for i in range(7): box('iron', (x1 - 0.2, 1.4, -8.6 + 0.42 * i), (x1 - 0.17, 1.4 + R.uniform(0.2, 0.45), -8.55 + 0.42 * i))
        for i in range(5): cyl('rope', (x0 + 0.22, 1.7, -8.4 + 0.45 * i), (x0 + 0.3, 1.7, -8.4 + 0.45 * i), 0.18, 10)
    with part('p'): hull(4.6, 1.5, 0.55, 'paint', 'wood', 0, 0.62, -5.4, 0)
    lamp(0, 3.1, z1 + 0.3); room_light(0, 2.6, -5.2)
    shelter(x0, z0, x1, z1, y1); nograss(x0 - 0.4, z0 - 0.4, x1 + 0.4, 1.0)


def crab_pot(x, z, y, deg=0):
    with part('p'):
        with move(x, y, z, deg):
            for i in range(5):
                a = -0.34 + 0.17 * i
                for k in range(6):
                    t0, t1 = math.pi * k / 6, math.pi * (k + 1) / 6
                    cyl('rope', (a, 0.36 * math.sin(t0), 0.24 * math.cos(t0)), (a, 0.36 * math.sin(t1), 0.24 * math.cos(t1)), 0.011, 4, caps=False)
            for t in (0.0, 0.25, 0.5, 0.75, 1.0): cyl('wood', (-0.35, 0.36 * math.sin(math.pi * t), 0.24 * math.cos(math.pi * t)), (0.35, 0.36 * math.sin(math.pi * t), 0.24 * math.cos(math.pi * t)), 0.012, 4)
            box('wood', (-0.36, 0, -0.25), (0.36, 0.025, 0.25))


def sea_rack():
    """The beach: nets on drying poles, a boat keel up, another drawn up, pots and barrels."""
    if K.LOD < 2:
        for i in range(4):
            x = -5.5 + 2.6 * i; cyl('beam', (x, DOWN * .5, -4.4), (x, 2.1, -4.4), 0.055, 6); solid((x - .06, 0, -4.46), (x + .06, 2.1, -4.34))
        for y in (2.05, 1.25): cyl('beam', (-5.9, y, -4.4), (2.7, y, -4.4), 0.035, 5)
    n = 10 if lod0() else 3
    if K.LOD < 2:
        for (a, b) in ((-5.4, -3.0), (-2.8, -0.4), (-0.2, 2.2)):
            for i in range(n):
                q = lambda t, y: (a + (b - a) * t, y, -4.4 + 0.10 * math.sin(9 * t + a) * (2.1 - y))
                t0, t1 = i / n, (i + 1) / n; yb0, yb1 = 0.35 + 0.16 * math.sin(5 * t0), 0.35 + 0.16 * math.sin(5 * t1)
                for kk in (1, -1): poly('net', [q(t0, yb0), q(t1, yb1), q(t1, 2.06), q(t0, 2.06)], (0, 0, kk))
    hull(4.4, 1.55, 0.55, 'paint', 'wood', 4.6, 0.0, -2.2, 22); hull(3.9, 1.4, 0.5, 'planks', 'wood', -4.2, 0.0, -1.5, 80, flip=True)
    for (x, z, y, d) in ((0.2, -2.4, 0, 10), (1.05, -2.5, 0, -8), (0.6, -2.45, 0.37, 4), (0.1, -1.6, 0, 60)): crab_pot(x, z, y, d)
    with part('p'):
        for (x, z) in ((2.0, -3.4), (2.6, -3.7)):
            cyl('wood', (x, 0, z), (x, 0.42, z), 0.24, 12, r1=0.29); cyl('wood', (x, 0.42, z), (x, 0.84, z), 0.29, 12, r1=0.24)
            for y in (0.12, 0.40, 0.68): cyl('iron', (x, y, z), (x, y + 0.04, z), 0.29, 12, r1=0.29, caps=False)
            solid((x - .27, 0, z - .27), (x + .27, .84, z + .27))
        for k in range(6): cyl('float', (-1.6 + 0.28 * k, 0.12, -3.2 + 0.1 * (k % 2)), (-1.6 + 0.28 * k, 0.34, -3.2 + 0.1 * (k % 2)), 0.11, 8)


def sea_jetty():
    """The landing stage: from the shore (its front edge) out over the water, toward +z. y = 0 is its deck."""
    L, w = 38.0, 1.15
    nb = 38 * 5
    if lod0():
        for i in range(nb):
            z = L * i / nb; box('boards', (-w, -0.05, z + 0.012), (w, R.uniform(-0.004, 0.006), z + L / nb - 0.01), skip='')
    else: box('boards', (-w, -0.06, 0), (w, 0.0, L))
    if K.LOD < 2:
        for x in (-w + 0.14, w - 0.14): box('beam', (x - 0.07, -0.27, 0), (x + 0.07, -0.05, L), fine=False)
        n = 11
        for i in range(n):
            z = 0.6 + (L - 1.0) * i / (n - 1); up = 0.95 if i % 2 == 0 else -0.05
            for s in (-1, 1): cyl('beam', (s * (w + 0.09), -6.5, z), (s * (w + 0.04), up, z), 0.105, 8 if lod0() else 5); solid((s * (w + .07) - .1, -6.5, z - .1), (s * (w + .07) + .1, up, z + .1))
            box('beam', (-w - 0.1, -0.45, z - 0.07), (w + 0.1, -0.27, z + 0.07))
            if lod0(): cyl('beam', (-w, -2.4, z), (w, -0.5, z), 0.05, 6)
        box('boards', (-w - 1.6, -0.06, L - 3.4), (w + 1.6, 0.004, L)); [cyl('beam', (s * (w + 1.5), -6.5, z), (s * (w + 1.5), 0.95, z), 0.105, 7) for s in (-1, 1) for z in (L - 3.2, L - 0.3)]
    deck(-w, 0, w, L, 0.0); deck(-w - 1.6, L - 3.4, w + 1.6, L, 0.0)
    if lod0():
        with part('p'):
            for (x, z) in ((w + 1.2, L - 2.8), (-w - 1.2, L - 0.8)): cyl('rope', (x, 0.0, z), (x, 0.14, z), 0.26, 12, r1=0.2)
            for k in range(2): box('wood', (-w - 1.3, 0.0, L - 2.9 + 0.6 * k), (-w - 0.8, 0.3, L - 2.5 + 0.6 * k), col=True)
        crab_pot(w + 0.9, L - 1.2, 0, 30); crab_pot(w + 0.95, L - 1.75, 0, 15)
    cyl('beam', (w + 0.06, 0.9, 19.6), (w + 0.06, 2.75, 19.6), 0.06, 6) if K.LOD < 2 else None
    lamp(w - 0.2, 2.55, 19.6, -1, 0); lamp(-w - 1.3, 1.1, L - 0.3, 0, -1)
    # two boats at their lines: their keels lie 1.45 m under the deck (the water is about 1.1 m under it)
    hull(4.6, 1.6, 0.6, 'paint', 'wood', w + 1.25, -1.42, 13.0, 2); hull(6.4, 2.1, 0.85, 'render', 'wood', -w - 1.5, -1.6, 26.0, 180)
    if K.LOD < 2:                                              # ... the larger with a little wheelhouse
        with move(-w - 1.5, -1.6, 26.0):
            box('render', (-0.62, 0.55, -0.4), (0.62, 1.95, 1.0)); box('paint', (-0.75, 1.95, -0.55), (0.75, 2.03, 1.15))
            for (a, b, c, d) in ((-0.5, 0.5, 1.0, 1.02), (-0.5, 0.5, -0.42, -0.4)): box('l_win_a', (a, 1.25, min(c, d)), (b, 1.8, max(c, d)))
            box('l_win_a', (-0.64, 1.25, -0.2), (-0.62, 1.8, 0.8)); box('l_win_a', (0.62, 1.25, -0.2), (0.64, 1.8, 0.8)); cyl('iron', (0, 2.0, 0.3), (0, 3.6, 0.3), 0.03, 6)
            solid((-0.7, 0.4, -0.5), (0.7, 2.0, 1.1))


def farm_a():
    """The farmhouse: stone, two storeys, a tiled roof."""
    x0, x1, z0, z1, y1, yr = -6.2, 6.2, -9.6, -2.4, 5.7, 8.7
    low = ((1.2, 2.3, 1.15, 2.3), (3.7, 4.8, 1.15, 2.3), (5.7, 6.8, DOWN, 2.4), (8.0, 9.1, 1.15, 2.3), (10.3, 11.4, 1.15, 2.3))
    A, B, C, D = house_box(x0, z0, x1, z1, 3.0, 'stone', front=low, back=((1.6, 2.6, 1.2, 2.2), (5.6, 6.6, 1.2, 2.2), (9.6, 10.6, 1.2, 2.2)), left=((3.1, 4.1, 1.2, 2.2),), right=((3.1, 4.1, 1.2, 2.2),), t=0.45)
    up = tuple((u0, u1, 3.85, 4.95) for (u0, u1, a, b) in low)
    A2, B2, C2, D2 = house_box(x0, z0, x1, z1, y1, 'stone', front=up, back=((1.6, 2.6, 3.9, 4.9), (9.6, 10.6, 3.9, 4.9)), left=((3.1, 4.1, 3.9, 4.9),), right=((3.1, 4.1, 3.9, 4.9),), t=0.45, base=3.0)
    for (u0, u1, a, b) in low:
        if a > 0: window(A, u0, u1, a, b, 'frame', 'paint')
    for (u0, u1, a, b) in up: window(A2, u0, u1, a, b, 'frame', 'paint')
    for (u0, u1) in ((1.6, 2.6), (5.6, 6.6), (9.6, 10.6)): window(B, u0, u1, 1.2, 2.2, 'frame')
    for (u0, u1) in ((1.6, 2.6), (9.6, 10.6)): window(B2, u0, u1, 3.9, 4.9, 'frame')
    for (W, W2) in ((C, C2), (D, D2)): window(W, 3.1, 4.1, 1.2, 2.2, 'frame', 'paint'); window(W2, 3.1, 4.1, 3.9, 4.9, 'frame', 'paint')
    door_hole(A, 5.7, 6.8, 2.4, 'frame', 'paint', plain='paint')
    gable_ends(x0, x1, z0, z1, y1, yr, 'stone'); gable_roof(x0, x1, z0, z1, y1, yr, 'roof', over=0.45, side=0.25)
    chimney(-5.6, -6.0, 6.4, 9.9, 0.8, 'stone'); chimney(5.6, -6.0, 6.4, 9.9, 0.8, 'stone')
    floor_in(x0 + 0.44, z0 + 0.44, x1 - 0.44, z1 - 0.44, g='slabs')
    if lod0():
        box('slabs', (-0.5, -0.2, z1 - 0.46), (0.6, 0.3, z1), skip='yxXzZ')
        i = 0.44; poly('wood', [(x0 + i, 2.98, z0 + i), (x1 - i, 2.98, z0 + i), (x1 - i, 2.98, z1 - i), (x0 + i, 2.98, z1 - i)], (0, -1, 0)); solid((x0 + i, 2.95, z0 + i), (x1 - i, 3.15, z1 - i))
        for k in range(9): x = x0 + 0.9 + 1.32 * k; box('beam', (x - 0.09, 2.76, z0 + i), (x + 0.09, 2.98, z1 - i))
        wall((1.7, z0 + i), (1.7, z1 - i), 0.14, 0.3, 2.98, 'wall_in', 'wall_in', ((3.7, 4.7, 0.3, 2.35),))
    step(-1.1, z1, 1.2, z1 + 0.6, 0.17)
    # the vine's frame over the door
    if K.LOD < 2:
        for x in (-1.5, 1.6): cyl('beam', (x, DOWN * .5, z1 + 2.0), (x, 2.55, z1 + 2.0), 0.07, 6); solid((x - .07, 0, z1 + 1.93), (x + .07, 2.55, z1 + 2.07))
        box('beam', (-1.8, 2.52, z1 + 1.94), (1.9, 2.64, z1 + 2.06))
        for k in range(7 if lod0() else 3): x = -1.7 + 3.5 * k / (6 if lod0() else 2); box('beam', (x - 0.035, 2.64, z1), (x + 0.035, 2.73, z1 + 2.3))
    lamp(-0.95, 2.1, z1 + 0.28)
    table(-2.6, -6.0, 0.3, 2.2, 0.95)
    for x in (-3.3, -2.6, -1.9): chair(x, -5.2, 0.3, 180); chair(x, -6.8, 0.3, 0)
    hearth(x0 + 0.46, -6.0, 0.3); rug(-4.6, -7.6, -0.6, -4.4, 0.3); shelf(-2.6, z0 + 0.46, 0.6, z0 + 0.74, 1.35, n=3); bed(x1 - 2.0, z0 + 0.65, 0.3, 1.5, 2.05); table(3.0, -3.5, 0.3, 1.1, 0.6); rug(2.3, -7.0, 4.2, -5.0, 0.3, 'cloth')
    for (x, z, r, h) in ((-1.5, z1 + 0.35, .24, .5), (1.6, z1 + 0.4, .24, .5)): pot(x, z, 0, r, h)
    with part('p'):
        for k in range(24): cyl('beam', (x1 + 0.1, 0.1 + 0.17 * (k // 6), -8.8 + 0.2 * (k % 6)), (x1 + 0.75, 0.1 + 0.17 * (k // 6), -8.8 + 0.2 * (k % 6)), 0.085, 6)
        solid((x1, 0, -8.9), (x1 + 0.75, 0.7, -7.7))
    room_light(-2.6, 2.5, -6.0); room_light(3.8, 2.5, -6.0)
    shelter(x0, z0, x1, z1, y1); nograss(x0 - 0.5, z0 - 0.5, x1 + 0.9, z1 + 2.6)


def farm_b():
    """A log cabin with a verandah."""
    x0, x1, z0, z1, y1, yr = -4.1, 4.1, -9.0, -2.8, 2.7, 5.6
    A, B, C, D = house_box(x0, z0, x1, z1, y1, 'logs', front=((0.9, 2.0, 1.15, 2.1), (3.6, 4.65, DOWN, 2.3), (6.2, 7.3, 1.15, 2.1)), back=((3.4, 4.5, 1.2, 2.1),), left=((2.6, 3.6, 1.2, 2.1),), right=((2.6, 3.6, 1.2, 2.1),), t=0.22, inner='planks_in')
    for (u0, u1) in ((0.9, 2.0), (6.2, 7.3)): window(A, u0, u1, 1.15, 2.1, 'frame', 'paint')
    window(B, 3.4, 4.5, 1.2, 2.1, 'frame'); window(C, 2.6, 3.6, 1.2, 2.1, 'frame'); window(D, 2.6, 3.6, 1.2, 2.1, 'frame')
    door_hole(A, 3.6, 4.65, 2.3, 'frame', 'paint', plain='paint')
    if lod0():                                                 # the logs' round faces on the closed stretches, and their crossed ends
        for i in range(12):
            y = 0.14 + 0.225 * i
            for (W, L, hs) in ((A, 8.2, ((0.86, 2.04, 1.1, 2.15), (3.5, 4.75, 0, 2.38), (6.16, 7.34, 1.1, 2.15))), (B, 8.2, ((3.36, 4.54, 1.15, 2.15),)), (C, 6.2, ((2.56, 3.64, 1.15, 2.15),)), (D, 6.2, ((2.56, 3.64, 1.15, 2.15),))):
                u = -0.22
                for h in list(hs) + [(L + 0.22, 0, -1, -1)]:
                    if h[2] >= 0 and not (h[2] < y + 0.1 and h[3] > y - 0.1): continue
                    cyl('logs', W.at(u, -0.02, y), W.at(h[0], -0.02, y), 0.115, 7); u = h[1]
    gable_ends(x0, x1, z0, z1, y1, yr, 'planks'); gable_roof(x0, x1, z0, z1, y1, yr, 'shingle', over=0.45, side=0.55)
    chimney(2.7, -7.0, 3.3, 6.7, 0.75, 'stone'); plinth(x0, z0, x1, z1, 0.1, 0.1)
    floor_in(x0 + 0.2, z0 + 0.2, x1 - 0.2, z1 - 0.2, g='boards')
    if lod0(): box('boards', (-0.5, -0.2, z1 - 0.24), (0.55, 0.3, z1), skip='yxXzZ'); poly('planks_in', [(x0 + .2, y1, z0 + .2), (x1 - .2, y1, z0 + .2), (x1 - .2, y1, z1 - .2), (x0 + .2, y1, z1 - .2)], (0, -1, 0))
    if K.LOD < 2:
        box('boards', (x0, 0.12, z1), (x1, 0.24, z1 + 2.2)); solid((x0, DOWN, z1), (x1, 0.24, z1 + 2.2)); box('stone', (x0, DOWN, z1), (x1, 0.12, z1 + 2.1), skip='yY')
        for x in (x0 + 0.1, -1.2, 1.25, x1 - 0.1): cyl('beam', (x, 0.2, z1 + 2.05), (x, 2.3, z1 + 2.05), 0.075, 7); solid((x - .07, 0.2, z1 + 1.98), (x + .07, 2.3, z1 + 2.12))
        cyl('beam', (x0 - 0.3, 2.32, z1 + 2.05), (x1 + 0.3, 2.32, z1 + 2.05), 0.08, 7)
        for (a, b) in ((x0 + 0.1, -1.2), (1.25, x1 - 0.1)):
            for y in (0.62, 1.05): cyl('beam', (a, y, z1 + 2.05), (b, y, z1 + 2.05), 0.045, 6)
            solid((a, 0.2, z1 + 2.0), (b, 1.1, z1 + 2.1))
    q = [(x0 - 0.5, 2.3, z1 + 2.5), (x1 + 0.5, 2.3, z1 + 2.5), (x1 + 0.5, 2.95, z1 - 0.2), (x0 - 0.5, 2.95, z1 - 0.2)]
    poly('shingle', [K.add(p, (0, 0.1, 0)) for p in q], (0, 1, 0.3))
    if K.LOD < 2: poly('planks_in', q, (0, -1, -0.3)); poly('fascia', [q[0], q[1], K.add(q[1], (0, .1, 0)), K.add(q[0], (0, .1, 0))], (0, 0, 1))
    step(-0.9, z1 + 2.2, 0.95, z1 + 2.65, 0.12); lamp(-0.95, 2.1, z1 + 0.28)
    table(-1.9, -5.9, 0.3, 1.3, 0.8); chair(-1.9, -5.15, 0.3, 180); chair(-1.9, -6.65, 0.3, 0); hearth(x1 - 0.21, -7.0, 0.3, -1); bed(x0 + 0.4, z0 + 0.4, 0.3, cover='rug'); rug(-0.6, -7.4, 1.6, -4.4, 0.3); shelf(-1.4, z0 + 0.22, 0.7, z0 + 0.46, 1.3, n=3)
    with part('p'):
        box('wood', (2.0, 0.62, z1 + 0.15), (3.6, 0.68, z1 + 0.6)); box('wood', (2.0, 0.62, z1 + 0.1), (3.6, 1.15, z1 + 0.15)); [box('wood', (x, 0.24, z1 + 0.15), (x + 0.07, 0.62, z1 + 0.58)) for x in (2.05, 3.48)]; solid((2.0, .24, z1 + .1), (3.6, .68, z1 + .6))
        for k in range(18): cyl('beam', (x0 + 0.3 + 0.19 * (k % 6), 0.33 + 0.17 * (k // 6), z1 + 0.05), (x0 + 0.3 + 0.19 * (k % 6), 0.33 + 0.17 * (k // 6), z1 + 0.5), 0.085, 6)
    room_light(0.2, 2.3, -5.9)
    shelter(x0, z0, x1, z1 + 2.2, y1); nograss(x0 - 0.5, z0 - 0.5, x1 + 0.5, z1 + 3.0)


def bale(x, z, y, deg=0, r=0.62, w=1.2):
    with move(x, y, z, deg): cyl('straw', (-w / 2, r, 0), (w / 2, r, 0), r, 16 if lod0() else 8)
    solid((x - 0.6, y, z - 0.6), (x + 0.6, y + 2 * r, z + 0.6))


def farm_barn():
    """The barn: tall, boarded, its doors open; hay, a loft, a cart."""
    x0, x1, z0, z1, y1, yr = -8.2, 8.2, -12.6, -2.2, 4.1, 8.3
    A, B, C, D = house_box(x0, z0, x1, z1, y1, 'planks_b', front=((6.1, 10.3, DOWN, 3.7),), back=((1.5, 2.6, 2.4, 3.1), (13.8, 14.9, 2.4, 3.1)), left=((4.6, 5.8, 2.4, 3.1),), right=((4.6, 5.8, 2.4, 3.1),), t=0.16, inner='planks_in')
    window(B, 1.5, 2.6, 2.4, 3.1, 'frame'); window(B, 13.8, 14.9, 2.4, 3.1, 'frame'); window(C, 4.6, 5.8, 2.4, 3.1, 'frame'); window(D, 4.6, 5.8, 2.4, 3.1, 'frame')
    if not lod0(): A.face('dark', 6.1, 10.3, 0.0, 3.7, 0.03, 1)
    for (W, spans) in ((A, ((0.05, 6.05), (10.35, 16.35))), (B, ((0.05, 16.35),)), (C, ((0.05, 10.35),)), (D, ((0.05, 10.35),))):
        for (a, b) in spans: planks(W, 'planks_b', a, b, 0.0, y1 - 0.05, 0.25)
    for (W, a, b) in ((A, 0, 6.0), (A, 10.4, 16.4)):
        W.block('frame', a, b, 0.02, 0.05, y1 - 0.24, y1 - 0.08) if K.LOD < 2 else None
    gable_ends(x0, x1, z0, z1, y1, yr, 'planks_b', 'planks_in', 0.16); gable_roof(x0, x1, z0, z1, y1, yr, 'roof', over=0.5, side=0.4, under='planks_in')
    if K.LOD < 2:
        for s in (-1, 1): box('frame', (s * 2.1 - 0.09, 0, z1 + 0.02), (s * 2.1 + 0.09, 3.85, z1 + 0.07)); box('paint', (s * 2.2 if s > 0 else -4.3, 0.08, z1 + 0.09), (4.3 if s > 0 else -2.2, 3.7, z1 + 0.16), col=True)      # (the doors, slid aside)
        box('iron', (-4.5, 3.72, z1 + 0.08), (4.5, 3.82, z1 + 0.18))
        if lod0():
            for s in (-1, 1):
                a, b = (2.25, 4.25) if s > 0 else (-4.25, -2.25)
                for (p, q) in (((a, 0.15), (b, 3.6)), ((a, 3.6), (b, 0.15))):
                    d = K.norm((q[0] - p[0], q[1] - p[1], 0)); n = (-d[1] * 0.07, d[0] * 0.07, 0)
                    poly('frame', [K.add((p[0], p[1], z1 + 0.175), n), K.add((q[0], q[1], z1 + 0.175), n), K.sub((q[0], q[1], z1 + 0.175), n), K.sub((p[0], p[1], z1 + 0.175), n)], (0, 0, 1))
        box('door', (-0.7, 5.0, z1 + 0.0), (0.7, 6.3, z1 + 0.05)) if False else None
    plinth(x0, z0, x1, z1, 0.25, 0.08, gap=(-2.1, 2.1)); floor_in(x0 + 0.15, z0 + 0.15, x1 - 0.15, z1, y=0.1, g='earth'); ramp(-2.1, 2.1, z1, 0.1, 2.0, 'earth')
    if lod0():
        for x in (-4.6, 4.6):
            for z in (-9.6, -5.8): box('beam', (x - 0.12, 0.1, z - 0.12), (x + 0.12, 3.0, z + 0.12), col=True)
            box('beam', (x - 0.1, 2.85, z0 + 0.2), (x + 0.1, 3.08, z1 - 0.2))
        for s in (-1, 1): a, b = (4.5, 8.0) if s > 0 else (-8.0, -4.5); box('boards', (a, 3.08, z0 + 0.2), (b, 3.16, z1 - 0.2), col=True)
        for z in (-11.0, -8.4, -5.6): box('beam', (x0 + 0.2, y1 - 0.1, z - 0.1), (x1 - 0.2, y1 + 0.12, z + 0.1))
    for (x, z, y) in ((-6.6, -10.9, .1), (-6.6, -9.5, .1), (-6.6, -10.2, 1.2), (6.7, -11.0, .1), (6.7, -9.6, .1), (5.3, -11.0, .1)):
        with part('p'): bale(x, z, y, 90)
    with part('p'):
        for (x, z) in ((-6.8, -11.2), (-6.8, -9.6), (6.6, -10.4), (6.6, -8.4)): box('straw', (x - 1.0, 3.16, z - 0.7), (x + 1.0, 3.95, z + 0.7), batter=0.18)
        with move(1.2, 0.1, -8.6, 12):                             # a hay cart
            box('wood', (-0.9, 0.72, -1.7), (0.9, 0.82, 1.7)); [box('wood', (s * 0.92 - 0.03, 0.82, -1.7), (s * 0.92 + 0.03, 1.2, 1.7)) for s in (-1, 1)]; solid((-0.95, 0.3, -1.7), (0.95, 1.2, 1.7))
            for s in (-1, 1):
                for k in range(14):
                    a, b = K.TAU * k / 14, K.TAU * (k + 1) / 14; cyl('wood', (s * 1.05, 0.62 + 0.6 * math.sin(a), 0.6 * math.cos(a)), (s * 1.05, 0.62 + 0.6 * math.sin(b), 0.6 * math.cos(b)), 0.035, 5, caps=False)
                    if k % 2 == 0: cyl('wood', (s * 1.05, 0.62, 0), (s * 1.05, 0.62 + 0.6 * math.sin(a), 0.6 * math.cos(a)), 0.02, 4, caps=False)
            for s in (-1, 1): cyl('wood', (s * 0.5, 0.7, 1.6), (s * 0.45, 0.35, 3.6), 0.04, 5)
            box('straw', (-0.82, 0.82, -1.6), (0.82, 1.35, 1.5), batter=0.2)
    lamp(-2.7, 3.0, z1 + 0.42); room_light(0, 3.6, -7.0, 0.6)
    shelter(x0, z0, x1, z1, y1); nograss(x0 - 0.5, z0 - 0.5, x1 + 0.5, z1 + 2.5)


def farm_yard():
    """The yard: a pump with its trough, a stack of hay, a woodpile under a lean-to."""
    if K.LOD < 2:
        box('stone', (-1.3, DOWN, -4.6), (0.9, 0.58, -3.7), skip='y', col=True); box('water', (-1.15, 0.45, -4.45), (0.75, 0.59, -3.85), skip='y')
        cyl('iron', (1.25, -0.3, -4.15), (1.25, 1.15, -4.15), 0.07, 8)
        if lod0(): cyl('iron', (1.25, 0.85, -4.15), (0.72, 0.8, -4.15), 0.035, 6); cyl('iron', (1.25, 1.12, -4.15), (1.62, 0.62, -4.15), 0.022, 5); cyl('iron', (1.25, 1.15, -4.15), (1.25, 1.24, -4.15), 0.09, 8, r1=0.03)
    # a hay stack
    dome('straw', (-5.2, 0.7, -4.6), 1.75, 2.3, 16, 6); cyl('straw', (-5.2, -0.4, -4.6), (-5.2, 0.72, -4.6), 1.55, 16 if lod0() else 8, r1=1.75); solid((-6.5, 0, -5.9), (-3.9, 2.4, -3.3))
    if K.LOD < 2: cyl('beam', (-5.2, 2.8, -4.6), (-5.2, 3.5, -4.6), 0.05, 6)
    # the lean-to
    if K.LOD < 2:
        for (x, z, h) in ((3.4, -6.4, 2.5), (6.9, -6.4, 2.5), (3.4, -4.6, 2.05), (6.9, -4.6, 2.05)): box('beam', (x - 0.07, DOWN * .5, z - 0.07), (x + 0.07, h, z + 0.07), col=True)
        n = 11 if lod0() else 3
        for k in range(n * 6): i, j = k % n, k // n; r = 1.72 / n; cyl('beam', (3.6 + 3.1 * (i + 0.5) / n, 0.1 + 0.26 * j, -6.2), (3.6 + 3.1 * (i + 0.5) / n, 0.1 + 0.26 * j, -5.1), min(0.14, r), 6 if lod0() else 4) if lod0() else None
        if not lod0(): box('beam', (3.6, 0, -6.2), (6.7, 1.5, -5.1))
        solid((3.5, 0, -6.3), (6.8, 1.5, -5.0))
    q = [(3.0, 2.0, -4.2), (7.3, 2.0, -4.2), (7.3, 2.62, -6.8), (3.0, 2.62, -6.8)]
    poly('shingle', [K.add(p, (0, .08, 0)) for p in q], (0, 1, .2)); poly('planks_in', q, (0, -1, -.2))
    with part('p'):
        cyl('beam', (2.3, 0, -3.0), (2.3, 0.55, -3.0), 0.3, 12); cyl('wood', (2.2, 0.56, -3.0), (2.75, 1.05, -3.05), 0.02, 5); box('iron', (2.12, 0.5, -3.03), (2.3, 0.62, -2.97)); solid((2.05, 0, -3.25), (2.55, .55, -2.75))
        for (x, z) in ((-1.7, -3.6), (-2.05, -3.9)): cyl('iron', (x, 0, z), (x, 0.3, z), 0.13, 10, r1=0.17)
    nograss(-3.0, -5.2, 7.2, -2.6)


def farm_field():
    """A small field: rows of cabbages and corn, a scarecrow. Flat enough to follow the ground."""
    if K.LOD == 0:
        for r in range(7):
            z = -9.6 + 1.25 * r
            box('soil', (-5.6, -0.4, z - 0.32), (5.6, 0.10, z + 0.32), batter=0.1, skip='y')
            for i in range(20):
                x = -5.3 + 0.56 * i + R.uniform(-0.05, 0.05); zz = z + R.uniform(-0.05, 0.05)
                if r < 4:
                    s = R.uniform(0.75, 1.15)
                    with part('p'):
                        for k in range(6):
                            a = K.TAU * k / 6 + R.random(); c, n = math.cos(a), math.sin(a)
                            A = (x + 0.04 * c, 0.1, zz + 0.04 * n); B0 = (x + 0.17 * s * c - 0.09 * n, 0.2, zz + 0.17 * s * n + 0.09 * c); B1 = (x + 0.17 * s * c + 0.09 * n, 0.2, zz + 0.17 * s * n - 0.09 * c); T = (x + 0.27 * s * c, 0.19, zz + 0.27 * s * n)
                            for kk in (1, -1): poly('leafy', [A, B0, T, B1], (0, kk, 0))
                        K.dome('leafy2', (x, 0.12, zz), 0.1 * s, 0.13 * s, 7, 3)
                else:
                    h = R.uniform(1.2, 1.65)
                    with part('p'):
                        cyl('leafy', (x, 0.05, zz), (x, h, zz), 0.014, 4, r1=0.008, caps=False)
                        for k in range(6):
                            a = R.random() * K.TAU; c, n = math.cos(a), math.sin(a); y = 0.25 + h * 0.13 * k
                            p0 = (x, y, zz); m = (x + 0.24 * c, y + 0.24, zz + 0.24 * n); e = (x + 0.5 * c, y + 0.05, zz + 0.5 * n)
                            for kk in (1, -1): poly('leafy', [p0, K.add(m, (-0.03 * n, 0, 0.03 * c)), e, K.add(m, (0.03 * n, 0, -0.03 * c))], (0, kk, 0))
    else:
        for r in range(7):
            z = -9.6 + 1.25 * r; h = 0.32 if r < 4 else 1.35
            if K.LOD == 1: box('soil', (-5.6, -0.4, z - 0.32), (5.6, 0.10, z + 0.32), skip='y'); box('leafy', (-5.4, 0.1, z - 0.2), (5.4, h, z + 0.2), batter=0.1, skip='y')
        if K.LOD == 2: box('leafy', (-5.6, -0.3, -10), (5.6, 0.3, -5.3), skip='y'); box('leafy', (-5.6, -0.3, -5.0), (5.6, 1.3, -1.8), skip='y')
    if K.LOD < 2:
        cyl('beam', (0.3, -0.3, -5.45), (0.3, 1.9, -5.45), 0.03, 5); cyl('beam', (-0.45, 1.4, -5.45), (1.05, 1.4, -5.45), 0.025, 5)
        box('cloth', (0.05, 0.85, -5.55), (0.55, 1.5, -5.35), batter=0.03); K.dome('straw', (0.3, 1.62, -5.45), 0.13, 0.2, 8, 3); cyl('straw', (0.3, 1.72, -5.45), (0.3, 1.73, -5.45), 0.28, 10)
    nograss(-6.2, -10.4, 6.2, -1.2)


def palm(x, z, h, lean, az, n, long=3.0):
    """A date palm: its trunk in the old leaves' scars, a crown of feathers from upright to hanging, the dry ones under it."""
    ca, sa = math.cos(az), math.sin(az); lod = K.LOD
    def trunk(t): return (x + lean * t * t * ca, h * t, z + lean * t * t * sa)
    r = lambda t: 0.25 - 0.09 * t + 0.10 * max(0.0, 1 - t * 9)
    m = max(4, int(h / 0.30)) if lod == 0 else 4 if lod == 1 else 2
    for i in range(m):
        a, b = trunk(i / m), trunk((i + 1) / m)
        if i == 0: a = (a[0], -0.5, a[2])
        k = 1.16 if lod == 0 else 1.0
        cyl('palm_trunk', a, b, r(i / m) * (0.92 if lod == 0 else 1.0), 9 if lod == 0 else 5 if lod == 1 else 3, r1=r((i + 1) / m) * k, caps=lod == 0)
    solid((x - 0.24, -0.4, z - 0.24), (x + 0.24, 2.6, z + 0.24))
    T = trunk(1.0)
    n = n if lod == 0 else int(n * 0.6) if lod == 1 else 9
    for i in range(n + (9 if lod == 0 else 3 if lod == 1 else 0)):
        dry = i >= n; u = (i + 0.5) / n if not dry else 1.0
        a = 2.39996 * i + (R.uniform(-0.2, 0.2) if lod == 0 else 0.0)
        e = math.radians(82 - 104 * u ** 0.85) if not dry else math.radians(-58 - 6 * (i % 4))
        L = long * (0.72 + 0.28 * math.sin(math.pi * min(1.0, 0.25 + 0.7 * u))) * (0.62 if dry else 1.0) * (R.uniform(0.9, 1.08) if lod == 0 else 1.0)
        seg = 7 if lod == 0 else 4 if lod == 1 else 2; bend = math.radians(74 if not dry else 22) / seg
        p = [K.add(T, (0, 0.05, 0))]; ee = e
        for j in range(seg): p.append(K.add(p[-1], (L / seg * math.cos(ee) * math.cos(a), L / seg * math.sin(ee), L / seg * math.cos(ee) * math.sin(a)))); ee -= bend
        side = (-math.sin(a), 0.0, math.cos(a)); g = 'palm_dry' if dry else 'palm' if i % 3 else 'palm_b'
        def on(t):
            f = min(seg - 1e-4, t * seg); q = int(f); return K.lerp(p[q], p[q + 1], f - q), K.norm(K.sub(p[q + 1], p[q]))
        def wide(t): return 0.60 * L / 3.0 * (0.35 + 0.65 * math.sin(math.pi * min(1.0, 0.16 + 0.80 * t))) * (0.7 if dry else 1.0)
        if lod == 0:
            for j in range(seg):
                w0, w1 = 0.045 * (1 - j / seg) + 0.008, 0.045 * (1 - (j + 1) / seg) + 0.008
                for f in (1, -1): poly('palm_rib' if not dry else 'palm_dry', [K.sub(p[j], K.mul(side, w0)), K.add(p[j], K.mul(side, w0)), K.add(p[j + 1], K.mul(side, w1)), K.sub(p[j + 1], K.mul(side, w1))], (0.01, f, 0.01))
            q = 23
            for j in range(q):
                t = 0.13 + 0.87 * (j + 0.5) / q; c, d = on(t); w = wide(t); up = K.norm(K.cross(side, d)); up = up if up[1] >= 0 else K.mul(up, -1)
                for s in (-1, 1):
                    tip = K.add(c, K.add(K.add(K.mul(side, s * w * 0.80), K.mul(d, w * 0.62)), K.add(K.mul(up, w * 0.20), (0, -0.10 * w - 0.06 * R.random(), 0))))
                    b0, b1 = K.add(c, K.mul(d, -0.034)), K.add(c, K.mul(d, 0.034))
                    for f in (1, -1): poly(g, [b0, b1, tip], K.mul(up, f))
        else:
            for j in range(seg):
                (c0, d0), (c1, d1) = on(j / seg), on(min(1.0, (j + 1) / seg)); w0, w1 = wide(j / seg) * (0.45 if j == 0 else 0.86), wide((j + 1) / seg) * (0.86 if j + 1 < seg else 0.12)
                for s in (-1, 1):
                    q = [c0, c1, K.add(c1, K.add(K.mul(side, s * w1), (0, -0.05, 0))), K.add(c0, K.add(K.mul(side, s * w0), (0, -0.05, 0)))]
                    for f in (1, -1): poly(g, q, (0.01, f, 0.01))
    if lod == 0:
        for i in range(4):                                      # the dates
            a = 1.57 * i + 0.4; c = K.add(T, (0.42 * math.cos(a), -0.42, 0.42 * math.sin(a)))
            cyl('dates', K.add(T, (0.1 * math.cos(a), 0.1, 0.1 * math.sin(a))), c, 0.018, 4, caps=False); dome('dates', K.add(c, (0, -0.26, 0)), 0.12, 0.30, 7, 3)


def palm_a(): palm(0, 0, 7.4, 0.9, 0.7, 27)
def palm_b(): palm(-0.25, 0, 6.3, 1.5, 3.4, 24); palm(0.25, 0.1, 4.7, 1.2, 0.3, 22, 2.8)
def palm_c(): palm(0, 0, 1.5, 0.1, 2.0, 21, 2.7)


PIECES = [palm_a, palm_b, palm_c, mud_a, mud_b, mud_c, mud_court, mud_tower, mud_well, sea_a, sea_b, sea_shed, sea_rack, sea_jetty, farm_a, farm_b, farm_barn, farm_yard, farm_field]
for fn in PIECES:
    K.begin(fn.__name__)
    for K.LOD in (0, 1, 2):
        WIN[0] = 0; R.seed(11); K.SET = 's'
        fn()
    K.LOD = 0
    K.save(OUT)

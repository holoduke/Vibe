# HIGHMILL'S GROUND (make_highmill.py): the paving, cut round the streets as they lie (roads.ways) and at the plan's edge; the long pool,
# trees, beds, benches, lamps; light art; and who walks there (highmill.nav). In the plan's coordinates, the paving at y 0, the streets 13 cm lower.
#
# How the paving is cut: every rectangle of the pattern asks how far its middle is from a street and from the edge. A distance changes by
# no more than a metre a metre, so a rectangle that is clear of every border is one quad; the others are divided until they are
# small, and those triangles are cut along the borders.
import math, os, random
import kit_lib as K
import highmill_plan as plan
import highmill_lib as lib
from kit_lib import box, tri, quad, poly, cyl, part, move, light, room_light, shelter, nograss, solid, add, sub, mul, norm, cross, dot
from highmill_lib import *
from highmill_neon import media, glow_lamp, ribbon
import highmill_fine as fine

PITCH = 10.825                                            # metres from band to band of the paving
POOL = (-6.0, -66.0, 10.0, 62.0)                          # x0 z0 x1 z1
BENCHES = (-5, -3, 0, 1, 3, 4, 5)                         # (which bands of the paving have one, either side of the pool)
BEDS = ((-20.0, -30.0, 7.0, 16.0, 'mixed'), (24.0, -8.0, 7.0, 16.0, 'grass'), (-84.0, 4.0, 18.0, 9.0, 'mixed'), (86.0, -2.0, 16.0, 9.0, 'grass'), (-88.0, 84.0, 14.0, 10.0, 'mixed'), (88.0, 84.0, 14.0, 9.0, 'mixed'), (-10.0, 92.0, 34.0, 6.0, 'grass'))
# round beds: middle, half long, half wide, turned, planting
OVALS = ((44, 143, 10, 4.5, 12, 'mixed'), (47, 190, 9, 4, -28, 'grass'), (-44, 190, 5, 3.4, 70, 'mixed'), (-104, 196, 8, 4, 56, 'grass'), (112, 200, 9, 4, -60, 'mixed'), (-30, 262, 9, 4.2, 20, 'grass'), (44, 256, 9, 4.0, -24, 'mixed'),
         (150, 28, 9, 4.0, 82, 'mixed'), (146, -84, 9, 4.2, 58, 'grass'), (-142, 26, 7, 3.6, 88, 'mixed'), (-150, -86, 9, 4.4, -46, 'mixed'), (196, 128, 9, 4, 78, 'grass'), (158, 214, 10, 4.2, -40, 'grass'), (-196, 122, 9, 4, 84, 'grass'), (-158, 208, 8, 4, 20, 'mixed'), (52, -128, 13, 3.2, 6, 'grass'), (-62, -128.5, 13, 3.2, -8, 'mixed'), (-58, 301, 10, 3.2, -24, 'grass'), (92, 280, 11, 3.4, -36, 'mixed'))
# islands: larger ones, each with a grove on it
ISLANDS = ((168, 131, 17, 10, 64, 'mixed'), (-160, 118, 14, 9, -70, 'mixed'), (-131, -102, 12, 6.5, 50, 'grass'), (147, 236, 13, 8, 38, 'mixed'), (131, -105, 12, 6.5, -52, 'mixed'), (187, 43, 11, 7, 84, 'grass'), (94, 214, 11, 7, 60, 'grass'),
           (-166, 31, 10, 6, 10, 'grass'), (-137, 227, 10, 5.5, -52, 'mixed'), (-141, -64, 8, 4.4, 84, 'grass'), (134, 50, 8, 4.6, 86, 'grass'), (142, -36, 11, 4.2, 88, 'mixed'), (124, 256, 9, 5, 36, 'grass'), (-24, 239, 7, 4.6, -40, 'grass'), (-49, 146, 7, 4.4, 60, 'mixed'), (-93, 212, 6.5, 4.4, -50, 'mixed'))
OVALS += ISLANDS
GARDEN = (43.0, 166.0, 13.0)                              # the garden of light: middle, how far it goes
KERB, WALK, LINE = 0.40, 5.15, 5.27                       # metres from a street: the kerb, the walk, the line of light between it and the field
SMALL = 3.0


class Quarter:
    """What a piece of the city's ground is made after. This one: the valley floor (highmill_plan.py); the others: neo_plan.py. All in the frame of its own place."""
    folder = plan.OUT                                     # whose streets it is cut round (roads.ways)
    edge, holes, wells = plan.EDGE, (), ()                # the paving's outer edge; the edges of what is let into it: the lakes, and what is open to a storey below
    plots, passage = plan.PLOTS, plan.PASSAGE
    pool, beds, ovals, islands, garden, sculpture = POOL, BEDS, OVALS, ISLANDS, GARDEN, (2.0, 76.0)
    lines = ((2.0 + 8.97, 2.0 - 8.97), -2.0)              # where the paving's bands lie: x to the right and to the left of the middle (from there every PITCH), z
    def tone(s, x, z, kind): return ''                      # a tree's leaves in another colour than green (engine/garden.h Tone): ' violet', ' plum', ' lilac'
    def shrub(s, R, x, z, rim, k, y): return None           # its own planting in the beds: a whole `plant` line
    treed = (('ring', 17.0), ('cross', 16.0))             # the streets with trees, how far apart; with lamps
    lit = (('ring', 30.0), ('cross', 28.0), ('avenue', 26.0))
    strung = 'cross'                                      # (the street with bulbs on cables between its lamps)
    cross = (('cross', (3.0, 118)), ('cross', (-84, 118)), ('cross', (82, 113)), ('ring', (120, -34)), ('ring', (112, 58)), ('ring', (-113, 10)), ('ring', (-114, 84)), ('ring', (24, -120)), ('ring', (-34, -121)),
             ('ring', (138, 172)), ('ring', (-133, 178)), ('ring', (-20, 295)), ('ring', (66, 273)), ('avenue', (-9, -132)))      # where one crosses: street, near which point

    def zone(s, p):
        """Which part of the city: its paving, its bands, what a crossing of two bands and a street's edge are made of."""
        d = district(p)
        return ('pave', 'band', 'band', 'led') if d == 'square' else ('pave_d', 'band_l', 'line_v', 'neon_m' if d == 'south' else 'neon_c')


HERE = Quarter()


def use(q):
    """The quarter that is made from here on."""
    global HERE, SITE
    HERE = q; SITE = None


class Site:
    """Distances to what the ground is cut by."""
    def __init__(s):
        s.ways = plan.ways(HERE.folder)
        L = []
        for n, (P, H) in s.ways.items(): L.append(([(p[0], p[2]) for p in P], H))
        s.street = plan.Near(L, 15.0, 8.0)
        s.E = plan.spline(HERE.edge, True, 4.0); s.H = [plan.spline(h, True, 4.0) for h in (*HERE.holes, *getattr(HERE, 'wells', ()))]
        s.edge_ = plan.Near([(E + [E[0]], [0.0] * (len(E) + 1)) for E in [s.E] + s.H], 15.0, 8.0); s.known = {}
        s.pass_ = plan.Near([(plan.spline(HERE.passage, False, 2.0), [0.0] * 400)]) if HERE.passage else None
        s.box = (min(p[0] for p in s.E), min(p[1] for p in s.E), max(p[0] for p in s.E), max(p[1] for p in s.E))
    def within(s, p): return plan.inside(s.E, p) and not any(plan.inside(h, p) for h in s.H)
    def edge(s, p):
        """Metres inside the paving's edge (outside it: less than nothing)."""
        d = s.edge_(p)
        if d < 15.0: return d if s.within(p) else -d
        k = (int(p[0] // 8.0), int(p[1] // 8.0))          # (no edge within 15 m: the whole cell of 8 m is on one side of it)
        if k not in s.known: s.known[k] = s.within(p)
        return d if s.known[k] else -d


SITE = None
def site():
    global SITE
    if SITE is None: SITE = Site()
    return SITE


def district(p):
    """Which part of the city: the square, the houses with the passage, east and west of the street."""
    S = site(); R = S.ways['ring'][0]
    if not plan.inside([(q[0], q[2]) for q in R[::4]], p): return 'out'
    c = min(S.ways['cross'][0], key=lambda q: abs(q[0] - p[0]))
    return 'square' if p[1] < c[2] else 'south'


# ------------------------------------------------------------------------------------------------ the paving
def paving():
    S = site(); (px0, pz0, px1, pz1) = HERE.pool or (0, 0, -9, -9); X, Z = bands(); h = 0.42
    def cuts(L):
        out = []
        for a, b in zip(L, L[1:]): out += [(a - h, a + h, True), (a + h, b - h, False)]
        return out
    borders = (0.0, KERB, WALK, LINE)
    names = ('kerb', 'walk', 'line', 'field')
    def clip(P, f, lo, hi):
        """The part of a small polygon where lo < f < hi (f at its corners)."""
        for lim, sgn in ((lo, 1), (hi, -1)):
            if lim is None: continue
            Q = []
            for i in range(len(P)):
                a, b = P[i], P[(i + 1) % len(P)]; fa, fb = sgn * (a[f] - lim), sgn * (b[f] - lim)
                if fa >= 0: Q.append(a)
                if (fa >= 0) != (fb >= 0): t = fa / (fa - fb); Q.append(tuple(a[k] + (b[k] - a[k]) * t for k in range(4)))
            P = Q
            if len(P) < 3: return []
        return P
    def put(mat, P, zone):
        if mat == 'field': mat = zone[0]
        elif mat == 'line': mat = zone[1]
        poly(mat, [(p[0], 0.0, p[1]) for p in P], (0, 1, 0))
    def cell(x0, z0, x1, z1, zone, border):
        """border: the strips beside the streets and the edge's kerb; else the field between them."""
        cx, cz = 0.5 * (x0 + x1), 0.5 * (z0 + z1); r = 0.5 * math.hypot(x1 - x0, z1 - z0)
        f, e = S.street((cx, cz)), S.edge((cx, cz))
        if f + r < 0 or e + r < 0: return
        clear = all(not (f - r < b < f + r) for b in borders) and e - r > 0.5
        if f + r < LINE and e - r > 0.5 and not border: return
        if clear:
            n = names[sum(1 for b in borders if f > b) - 1]
            if (n != 'field') == border: put(n, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], zone)
            return
        if max(x1 - x0, z1 - z0) > SMALL:
            if x1 - x0 > z1 - z0: cell(x0, z0, cx, z1, zone, border); cell(cx, z0, x1, z1, zone, border)
            else: cell(x0, z0, x1, cz, zone, border); cell(x0, cz, x1, z1, zone, border)
            return
        C = [(x, z, S.street((x, z)), S.edge((x, z))) for x, z in ((x0, z0), (x1, z0), (x1, z1), (x0, z1))]
        for T in ([C[0], C[1], C[2]], [C[0], C[2], C[3]]):
            for k, n in enumerate(names):
                if (n != 'field') != border: continue
                P = clip(T, 2, borders[k], borders[k + 1] if k < 3 else None)
                if not P: continue
                Q = clip(P, 3, 0.5, None)
                if Q: put(n, Q, zone)
                Q = clip(P, 3, 0.0, 0.5)
                if Q: poly('kerb', [(p[0], 0.0, p[1]) for p in Q], (0, 1, 0))
            if not border: continue
            for f_, other, y in ((2, 3, -0.45), (3, 2, -1.10)):      # the kerb's face, along the street and round the edge
                P = clip(T, other, 0.0, None)
                on = [tuple(a[k] + (b[k] - a[k]) * (a[f_] / (a[f_] - b[f_])) for k in range(4)) for a, b in zip(P, P[1:] + P[:1]) if (a[f_] > 0) != (b[f_] > 0)]
                if len(on) == 2:
                    a, b = on; inn = max(P, key=lambda p: p[f_])
                    poly('kerb', [(a[0], y, a[1]), (b[0], y, b[1]), (b[0], 0.0, b[1]), (a[0], 0.0, a[1])], (0.5 * (a[0] + b[0]) - inn[0], 0.0, 0.5 * (a[1] + b[1]) - inn[1]))
    for xa, xb, bx in cuts(X):
        for za, zb, bz in cuts(Z):
            if xa >= px0 - 0.7 and xb <= px1 + 0.7 and za >= pz0 - 0.7 and zb <= pz1 + 0.7: continue      # (the pool)
            z = HERE.zone((0.5 * (xa + xb), 0.5 * (za + zb))); cell(xa, za, xb, zb, (z[2] if bx and bz else z[1] if bx or bz else z[0], z[3]), False)
    for i in range(int(S.box[0] // 12), int(S.box[2] // 12) + 1):
        for j in range(int(S.box[1] // 12), int(S.box[3] // 12) + 1):
            a = (i * 12.0, j * 12.0); cell(a[0], a[1], a[0] + 12.0, a[1] + 12.0, ('pave', HERE.zone((a[0] + 6, a[1] + 6))[3]), True)


def bands():
    """Where the paving's bands lie: x, z."""
    (r, l), z = HERE.lines; b = site().box
    X = [r + PITCH * k for k in range(-60, 60) if r + PITCH * k > l + 0.1] + [l - PITCH * k for k in range(60)]
    return sorted(x for x in X if b[0] - PITCH < x < b[2] + PITCH), sorted(z + PITCH * k for k in range(-60, 61) if b[1] - PITCH < z + PITCH * k < b[3] + PITCH)


def plain():
    """The paving for the plain models: the edge's outline over everything, the streets lie on it."""
    S = site(); step = PITCH * (1 if K.LOD == 1 else 2)
    for i in range(int(S.box[0] // step), int(S.box[2] // step) + 1):
        for j in range(int(S.box[1] // step), int(S.box[3] // step) + 1):
            x0, z0 = i * step, j * step; C = [(x0, z0), (x0 + step, z0), (x0 + step, z0 + step), (x0, z0 + step)]
            e = [S.edge(p) for p in C]
            if max(e) <= 0: continue
            P = []
            for a, b, ea, eb in zip(C, C[1:] + C[:1], e, e[1:] + e[:1]):
                if ea > 0: P.append(a)
                if (ea > 0) != (eb > 0): P.append(lerp2(a, b, ea / (ea - eb)))
            if len(P) >= 3: poly(HERE.zone((x0 + step / 2, z0 + step / 2))[0], [(p[0], -0.16, p[1]) for p in P], (0, 1, 0))


def floors():
    """What is stood on: boxes, a row of them every metre along z, from border to border; where no grass grows."""
    S = site(); E = S.E; z0, z1 = min(p[1] for p in E), max(p[1] for p in E)
    def runs(z, lim, step=1.0):
        out = []; x = S.box[0] - 8.0; start = None; ok = lambda x: S.street((x, z)) > lim and S.edge((x, z)) > 0
        was = False
        while x <= S.box[2] + 8.0:
            now = ok(x)
            if now != was:                                # (the border itself, by halving)
                a, b = x - step, x
                for _ in range(7):
                    m = 0.5 * (a + b)
                    if ok(m) == was: a = m
                    else: b = m
                if now: start = b
                else: out.append((start, a))
                was = now
            f = S.street((x, z)); x += max(step, abs(f) * 0.9 if f < 39 else step)
        return out
    rows = []; z = z0
    while z < z1:
        R = runs(z + 0.5, 0.0)
        if rows and len(rows[-1][2]) == len(R) and all(abs(a[0] - b[0]) < 0.12 and abs(a[1] - b[1]) < 0.12 for a, b in zip(rows[-1][2], R)): rows[-1][1] = z + 1.0
        else: rows.append([z, z + 1.0, R])
        z += 1.0
    n = 0
    for a, b, R in rows:
        for x0, x1 in R:
            if x1 - x0 > 0.3: solid((x0, -0.6, a), (x1, 0.0, b)); n += 1
    z = z0
    while z < z1:
        for x0, x1 in runs(z + 4.0, -50.0): nograss(x0, z, x1, z + 8.0)
        z += 8.0
    return n


# ------------------------------------------------------------------------------------------------ along the streets
def along(name, off, step, first=0.0):
    """Points beside a street, `off` metres from its kerb, both sides: (x, z), the way out from the street, how far along."""
    P, H = site().ways[name]; L = [0.0]
    for a, b in zip(P, P[1:]): L.append(L[-1] + math.hypot(b[0] - a[0], b[2] - a[2]))
    out = []; s = first; k = 0
    while s < L[-1] - 1:
        while L[k + 1] < s: k += 1
        a, b = P[k], P[k + 1]; t = (s - L[k]) / (L[k + 1] - L[k]); l = math.hypot(b[0] - a[0], b[2] - a[2]); r = (-(b[2] - a[2]) / l, (b[0] - a[0]) / l)
        for q in (1, -1): out.append(((a[0] + (b[0] - a[0]) * t + r[0] * q * (H[k] + off), a[2] + (b[2] - a[2]) * t + r[1] * q * (H[k] + off)), (r[0] * q, r[1] * q), s))
        s += step
    return out


# where one crosses: street, metres along it (highmill.nav has the same)
def crossings():
    S = site(); out = []
    for name, p in HERE.cross:
        P, H = S.ways[name]; i = min(range(1, len(P) - 1), key=lambda i: math.hypot(P[i][0] - p[0], P[i][2] - p[1]))
        a, b = P[i - 1], P[i + 1]; l = math.hypot(b[0] - a[0], b[2] - a[2])
        out.append((P[i], ((b[0] - a[0]) / l, (b[2] - a[2]) / l), H[i]))
    return out


def near_crossing(p, e): return any(math.hypot(p[0] - c[0][0], p[1] - c[0][2]) < c[2] + e for c in crossings())


def beside_crossing(p, off=4.6):
    """A lamp's place at a street's kerb: beside a crossing, never in the way of who comes over it (nor straight over its white stripes, which it burned out)."""
    for c, d, half in crossings():
        u, v = (p[0] - c[0]) * d[0] + (p[1] - c[2]) * d[1], (p[1] - c[2]) * d[0] - (p[0] - c[0]) * d[1]
        if abs(u) < off and abs(v) < half + 3.0:
            W = [(p[0] + d[0] * (s * off - u), p[1] + d[1] * (s * off - u)) for s in ((1, -1) if u >= 0 else (-1, 1))]
            if HERE.passage and math.dist(p, HERE.passage[0]) < 12.0: return max(W)      # (before the passage: east, by the dark house - the white frame of the other burned out)
            return next((q for q in W if not footprint(q, 3.0)), W[0])
    return p


def footprint(p, e=0.0):
    """Whether p is on ground a building covers (or within e metres of it)."""
    for n, (x, z), m, c, q, half in HERE.plots:
        if half is None: continue
        a, b = half[::-1] if q % 2 else half
        if abs(p[0] - x) < a + e and abs(p[1] - z) < b + e: return True
    if not HERE.passage: return False
    A = HERE.passage                                         # (the passage's houses: not beyond its two mouths)
    for a, b in ((A[0], A[1]), (A[-1], A[-2])):
        l = math.dist(a, b)
        if ((p[0] - a[0]) * (b[0] - a[0]) + (p[1] - a[1]) * (b[1] - a[1])) / l < -e and math.dist(p, a) < 40: return False
    return site().pass_(p) < plan.PASS_HALF + plan.PASS_DEEP + e


def before_bays(p, e=0.5):
    """Whether p lies where the cars of a row of bays come out (highmill_street.py pods): no post, no tree there."""
    for n, (x, z), m, c, q, half in HERE.plots:
        if n != 'pods': continue
        t = math.radians(90.0 * q); dx, dz = p[0] - x, p[1] - z; u, v = dx * math.cos(t) - dz * math.sin(t), dx * math.sin(t) + dz * math.cos(t)
        if abs(u) < 6.4 + e and 0 < v < 10.0 + e: return True
    return False


def taken(p, e=0.5):
    """Whether something low stands there: a bed, the garden of light, the pool, the sculpture."""
    x, z = p
    if any(abs(x - b[0]) < b[2] / 2 + e and abs(z - b[1]) < b[3] / 2 + e for b in HERE.beds): return True
    for cx, cz, a, b, deg, k in HERE.ovals:
        t = math.radians(deg); u, v = (x - cx) * math.cos(t) - (z - cz) * math.sin(t), (x - cx) * math.sin(t) + (z - cz) * math.cos(t)
        if (u / (a + e)) ** 2 + (v / (b + e)) ** 2 < 1: return True
    if HERE.garden and math.hypot(x - HERE.garden[0], z - HERE.garden[1]) < HERE.garden[2] + e: return True
    if HERE.sculpture and math.dist(p, HERE.sculpture) < 5.0 + e: return True
    return bool(HERE.pool) and HERE.pool[0] - 1 - e < x < HERE.pool[2] + 1 + e and HERE.pool[1] - 1 - e < z < HERE.pool[3] + 1 + e


def under_the_train(x, z, top):
    import neo_line
    o = getattr(HERE, 'at', (0.0, 0.0, 0.0)); return neo_line.overhead(x + o[0], z + o[2], o[1] + top + 0.5)


def a_pier(p, e):
    """Whether a pier of the train stands there: who walks here goes round it."""
    import neo_line
    o = getattr(HERE, 'at', (0.0, 0.0, 0.0)); return neo_line.pier_near(p[0] + o[0], p[1] + o[2], e)


def train_by(p, e):
    """Whether the elevated train passes within e metres (seen from above)."""
    import neo_line
    o = getattr(HERE, 'at', (0.0, 0.0, 0.0)); return neo_line.aside(p[0] + o[0], p[1] + o[2]) < e


def tree(x, z, kind, h, a):
    if under_the_train(x, z, h): return
    for g, e, y in (('metal_d', a, 0.012), ('soil', a - 0.12, 0.020)): poly(g, [(x - e, y, z - e), (x + e, y, z - e), (x + e, y, z + e), (x - e, y, z + e)], (0, 1, 0), True)
    K.P.col.append('plant %s %.2f 0.01 %.2f %.1f out%s' % (kind, x, z, h, HERE.tone(x, z, kind))); solid((x - 0.16, 0, z - 0.16), (x + 0.16, 3, z + 0.16))


def street_lamp(p, o, k):
    """A post that bends over the street in one line, its light along the bend."""
    x, z = p; h = 7.4
    pts = [(0.0, 0.0), (0.0, 4.6), (-0.12, 6.0), (-0.55, 6.9), (-1.3, 7.35), (-2.5, 7.5)]
    Q = [(x + o[0] * a, y, z + o[1] * a) for a, y in pts]
    for i in range(len(Q) - 1): cyl('black', Q[i], Q[i + 1], 0.085 - 0.008 * i, 7, 0.085 - 0.008 * (i + 1), caps=False)
    cyl('black', (x, 0, z), (x, 0.55, z), 0.15, 8, 0.10, caps=False)
    s = (-o[1], o[0]); a, b = Q[-2], Q[-1]; w = 0.11
    poly('lamp', [(a[0] + s[0] * w, a[1] - 0.09, a[2] + s[1] * w), (b[0] + s[0] * w, b[1] - 0.09, b[2] + s[1] * w), (b[0] - s[0] * w, b[1] - 0.09, b[2] - s[1] * w), (a[0] - s[0] * w, a[1] - 0.09, a[2] - s[1] * w)], (0, -1, 0))
    g = ('neon_c', 'neon_m', 'neon_v')[k % 3]             # (a thin line of colour up the post, away from the street)
    e = 0.092; poly(g, [(x + o[0] * e + s[0] * 0.03, 0.8, z + o[1] * e + s[1] * 0.03), (x + o[0] * e - s[0] * 0.03, 0.8, z + o[1] * e - s[1] * 0.03), (x + o[0] * e - s[0] * 0.03, 4.4, z + o[1] * e - s[1] * 0.03), (x + o[0] * e + s[0] * 0.03, 4.4, z + o[1] * e + s[1] * 0.03)], (o[0], 0, o[1]))
    light(x - o[0] * 2.0, 7.25, z - o[1] * 2.0); solid((x - 0.13, 0, z - 0.13), (x + 0.13, h, z + 0.13))


def bed(a, k):
    """A bed planted as a city gardener does: drifts of one kind, shrub by shrub, no soil to be seen; a clipped edge round the grasses."""
    R = random.Random(int(a[0] * 7 + a[1] * 13)); g = 0.78
    nx, nz = int((a[2] - a[0] - 0.7) / g), int((a[3] - a[1] - 0.7) / g)
    for i in range(nx + 1):
        for j in range(nz + 1):
            rim = i in (0, nx) or j in (0, nz)
            x = a[0] + 0.35 + (a[2] - a[0] - 0.7) * i / nx; z = a[1] + 0.35 + (a[3] - a[1] - 0.7) * j / nz
            if not rim: x += (R.random() - 0.5) * 0.4; z += (R.random() - 0.5) * 0.4
            shrub(R, x, z, rim, k)


def shrub(R, x, z, rim, k, y=0.49):
    own = HERE.shrub(R, x, z, rim, k, y)
    if own: K.P.col.append(own); return
    d = math.sin(x * 0.42 + 1.1) * math.cos(z * 0.36) + (R.random() - 0.5) * 0.35
    kind, h = ('boxwood', 0.62) if rim and k == 'grass' else ('grass', 0.80 + 0.35 * R.random()) if d > (-0.35 if k == 'grass' else 0.15) else ('boxball', 0.55 + 0.30 * R.random())
    K.P.col.append('plant %s %.2f %.2f %.2f %.2f out' % (kind, x, y, z, h))


def oval(cx, cz, a, b, deg, k):
    """A raised bed like a pebble: a smooth rim of pale stone to sit on, light under it, a tree or two in it."""
    t = math.radians(deg); M = 40
    P = [(cx + a * math.sin(TAU * i / M) * math.cos(t) + b * math.cos(TAU * i / M) * math.sin(t), cz - a * math.sin(TAU * i / M) * math.sin(t) + b * math.cos(TAU * i / M) * math.cos(t)) for i in range(M)]
    I = offset(P, -0.55); F = offset(P, -0.10)
    band('white', P, 0.12, 0.48, 0.0, -0.55, bottom=True); band('black', F, 0.0, 0.12, 0.0, -0.3, top=False, bottom=False)
    band('neon_v' if k == 'mixed' else 'neon_c', F, 0.07, 0.115, 0.02, 0.0, top=False, bottom=False)
    lid('moss', I, 0.46)
    R = random.Random(int(cx * 7 + cz * 3)); grove = a * b > 26 and (cx, cz, a, b, deg, k) in HERE.islands; g = 1.25 if grove else 0.95
    n = int(a / g) + 1
    for i in range(-n, n + 1):
        for j in range(-n, n + 1):
            u, v = i * g + (R.random() - 0.5) * 0.4, j * g + (R.random() - 0.5) * 0.4; q = math.sqrt((u / (a - 0.95)) ** 2 + (v / (b - 0.95)) ** 2)
            if q < 1: shrub(R, cx + u * math.cos(t) + v * math.sin(t), cz - u * math.sin(t) + v * math.cos(t), q > 0.82, k, 0.47)
    n = max(3, round(a * b / 13)) if grove else 0
    for u, v in [(0.66 * math.sqrt((i + 0.5) / n) * math.cos(2.4 * i + cx), 0.62 * math.sqrt((i + 0.5) / n) * math.sin(2.4 * i + cx)) for i in range(n)] if grove else ((-0.45, 0.0), (0.45, 0.0)) if a > 7 else ((0.0, 0.0),):
        x, z = cx + u * a * math.cos(t) + v * b * math.sin(t), cz - u * a * math.sin(t) + v * b * math.cos(t)
        what, h = ('mountain_birch', 'aspen', 'rowan')[int(R.random() * 3)], 6.0 + 2.5 * R.random()
        if under_the_train(x, z, h): continue
        K.P.col.append('plant %s %.2f 0.46 %.2f %.1f out%s' % (what, x, z, h, HERE.tone(x, z, what))); solid((x - 0.15, 0, z - 0.15), (x + 0.15, 3, z + 0.15))
    for i in range(-5, 6):                                # (what one bumps into: slices across it)
        u0, u1 = a * (i - 0.5) / 5.5, a * (i + 0.5) / 5.5; w = b * math.sqrt(max(0.0, 1 - (max(abs(u0), abs(u1)) / a) ** 2)); w = max(w, 0.35 * b)
        Q = [(cx + u * math.cos(t) + v * math.sin(t), cz - u * math.sin(t) + v * math.cos(t)) for u in (u0, u1) for v in (-w, w)]
        if abs(math.sin(2 * t)) < 0.5: solid((min(p[0] for p in Q), 0, min(p[1] for p in Q)), (max(p[0] for p in Q), 0.48, max(p[1] for p in Q)))
        else:
            for j in range(4):
                v0, v1 = -w + 2 * w * j / 4, -w + 2 * w * (j + 1) / 4
                c = (cx + 0.5 * (u0 + u1) * math.cos(t) + 0.5 * (v0 + v1) * math.sin(t), cz - 0.5 * (u0 + u1) * math.sin(t) + 0.5 * (v0 + v1) * math.cos(t)); e = 0.5 * max(u1 - u0, v1 - v0)
                solid((c[0] - e, 0, c[1] - e), (c[0] + e, 0.48, c[1] + e))


# ------------------------------------------------------------------------------------------------ light as art
def light_art():
    # THE WAY IN: square frames of black steel over the avenue, each turned a little further than the one before: driving in, the city turns.
    P, H = site().ways['avenue']; L = [0.0]
    for a, b in zip(P, P[1:]): L.append(L[-1] + math.hypot(b[0] - a[0], b[2] - a[2]))
    n = 8
    for i in range(n):
        s = 11.0 + (L[-1] - 21.0) * i / (n - 1); k = max(j for j in range(len(P) - 1) if L[j] <= s); a, b = P[k], P[k + 1]; l = math.hypot(b[0] - a[0], b[2] - a[2]); d = ((b[0] - a[0]) / l, (b[2] - a[2]) / l); r = (-d[1], d[0])
        c = lerp2((a[0], a[2]), (b[0], b[2]), (s - L[k]) / l); g = ('neon_c', 'neon_v', 'neon_m')[min(2, i * 3 // n)]
        R = 7.6 * math.sqrt(2.0); q = math.radians(45.0 + 90.0 * i / n); at_ = lambda e, a_: (c[0] + r[0] * e * math.sin(a_), 4.6 + e * math.cos(a_), c[1] + r[1] * e * math.sin(a_))
        for e in range(4):
            p0, p1 = at_(R, q + TAU * e / 4), at_(R, q + TAU * (e + 1) / 4); m = (math.sin(q + TAU * (e + 0.5) / 4), math.cos(q + TAU * (e + 0.5) / 4)); o = (r[0] * m[0], m[1], r[1] * m[0])
            t = norm(sub(p1, p0)); w = 0.55 if K.LOD == 0 else 0.8
            beam('black', sub(p0, mul(t, 0.25)), add(p1, mul(t, 0.25)), o, w, 0.5, back=True)
            i0, i1 = sub(p0, mul(o, 0.03)), sub(p1, mul(o, 0.03)); beam(g, i1, i0, mul(o, -1), 0.22 if K.LOD == 0 else 0.5, 0.04)
        if K.LOD == 0:
            for side in (1, -1):
                for e in range(-4, 5):                    # (where its sides come down beside the road)
                    x = c[0] + r[0] * side * (7.2 + 0.25 * e), c[1] + r[1] * side * (7.2 + 0.25 * e)
                    if site().street(x) > 0.8 and e % 2 == 0: solid((x[0] - 0.3, 0, x[1] - 0.3), (x[0] + 0.3, 2.5, x[1] + 0.3))
            if i % 2 == 0: glow_lamp((c[0], 11.0, c[1]), (0, -1, 0), 3.0, 30, 66, 20, 'cvm'[min(2, i * 3 // n)])
    if K.LOD > 1: return
    # THE GARDEN OF LIGHT, by the passage: reeds of steel whose tips glow, in a wave that stands still
    x0, z0, e = GARDEN; R = random.Random(5); g = 1.55 if K.LOD == 0 else 3.1; n = int(e / g)
    for i in range(-n, n + 1):
        for j in range(-n, n + 1):
            x, z = x0 + i * g + 0.35 * R.random(), z0 + j * g + 0.35 * R.random(); d = math.hypot(x - x0, z - z0)
            if d > e or abs((x - x0) * 0.6 + (z - z0) * 0.8) < 1.6 and K.LOD == 0: continue      # (a path through it)
            h = 3.4 + 2.3 * math.sin(d * 0.55 + 0.8) + 1.6 * math.sin(x * 0.33); h = max(1.0, h); lean = (0.10 * math.sin(z * 0.4) * h, 0.10 * math.cos(x * 0.4) * h)
            t = 0.5 + 0.5 * math.sin(d * 0.55 + 0.8); c = 'neon_c' if t > 0.66 else 'neon_v' if t > 0.33 else 'neon_m'
            a, b, q = (x, 0.0, z), (x + lean[0] * 0.8, h * 0.8, z + lean[1] * 0.8), (x + lean[0], h, z + lean[1])
            if K.LOD == 0: cyl('metal_d', a, b, 0.032, 5, 0.026, caps=False)
            cyl(c, b, q, 0.042 if K.LOD == 0 else 0.14, 5 if K.LOD == 0 else 4, 0.02, caps=False)
            if K.LOD == 0: solid((x - 0.05, 0, z - 0.05), (x + 0.05, h, z + 0.05))
    if K.LOD == 0:
        lid('floor_n', [(x0 + (e + 0.8) * math.sin(TAU * i / 40), z0 + (e + 0.8) * math.cos(TAU * i / 40)) for i in range(40)], 0.02)
        for a, c in ((0.6, 'c'), (2.7, 'm'), (4.8, 'v')): glow_lamp((x0 + 7 * math.sin(a), 6.0, z0 + 7 * math.cos(a)), (0, -1, 0), 1.6, 40, 76, 14, c)
    koi()


def sheet(mat, A, B):
    """A fin: a strip between two lines of points, seen from both sides; mat(i): the material of its i-th piece."""
    for i in range(len(A) - 1):
        q = (A[i], A[i + 1], B[i + 1], B[i])
        quad(mat(i), *q); quad(mat(i), *q[::-1])


def koi():
    """A great koi over the pool's north end: a lantern, its skin panels of light between ribs of steel, white with orange over its back; it hangs on wires."""
    near_ = K.LOD == 0; N, M = (40, 20) if near_ else (14, 8); y0 = 11.5
    def spine(t):                                         # (t 0: the nose, 1: where the tail begins)
        a = -0.55 + 2.1 * t; return (2.0 + 5.6 * math.sin(a * 1.35), y0 + 1.5 * math.sin(t * 3.1 - 0.4), -45.0 + 17.0 * t)
    def girth(t): return 2.75 * (max(0.0, math.sin(math.pi * min(1.0, 0.004 + 0.955 * t ** 0.80))) ** 0.62) + 0.06      # (a round nose, thickest behind the head)
    def frame_(t):
        p, q = spine(t - 0.02), spine(t + 0.02); d = norm(sub(q, p)); s = norm(cross(d, (0, 1, 0))); return spine(t), d, s, cross(s, d)
    def skin(t, a, k=1.0):
        c, d, s, u = frame_(t); r = girth(t) * k; return add(c, add(mul(s, 0.74 * r * math.sin(a)), mul(u, r * math.cos(a) * (1.0 if math.cos(a) > 0 else 0.86))))
    def patch(t, a):
        """Orange or white there (a 0: its back)."""
        c = math.cos(a)                                   # (three saddles over its back, their edges uneven, one down to its side; the belly white)
        v = max(1.0 - abs(t - m_) / w_ + 0.16 * math.sin(a * 3.0 + m_ * 40.0) + 0.55 * (c - 0.45) for m_, w_ in ((0.15, 0.13), (0.46, 0.15), (0.80, 0.12)))
        return 'koi_o' if v > 0.42 and c > -0.45 else 'koi_w'
    e = 0.03 if near_ else 0.0
    for i in range(N):
        t0, t1 = i / N, (i + 1) / N
        for k in range(M):
            a0, a1 = TAU * k / M, TAU * (k + 1) / M; h0, h1, b0, b1 = t0 + e / N, t1 - e / N, a0 + e * TAU / M, a1 - e * TAU / M
            P = [skin(h0, b0), skin(h0, b1), skin(h1, b1), skin(h1, b0)]; o = sub(skin(0.5 * (t0 + t1), 0.5 * (a0 + a1)), spine(0.5 * (t0 + t1)))
            eye = near_ and i in (4, 5) and (k in (M // 4 - 1, 3 * M // 4))
            poly('black' if eye else patch(0.5 * (t0 + t1), 0.5 * (a0 + a1)), P, o)
            if near_: poly('black', [skin(t0, a0, 0.965), skin(t0, a1, 0.965), skin(t1, a1, 0.965), skin(t1, a0, 0.965)], o)
    m = 9 if near_ else 4
    fan = lambda i: 'koi_o' if i % 4 == 1 else 'koi_w'
    c, d, s, u = frame_(0.985)                            # the tail: two lobes, bent as it swims
    root = [add(c, mul(u, girth(1.0) * (1 - 2 * i / m))) for i in range(m + 1)]
    tip = []
    for i in range(m + 1):
        v = 1 - 2 * i / m; l = 3.4 + 3.4 * abs(v) ** 1.4; tip.append(add(c, add(mul(d, l), add(mul(u, 4.0 * v), mul(s, 1.6 * math.sin(1.6 * v + 0.6))))))
    mid_ = [add(lerp3(p, q, 0.5), mul(s, 0.5)) for p, q in zip(root, tip)]
    sheet(fan, root, mid_); sheet(fan, mid_, tip)
    T = [0.26 + 0.46 * i / m for i in range(m + 1)]       # the back's fin
    foot = [skin(t, 0.0, 0.97) for t in T]; sheet(fan, foot, [add(p, add(mul(frame_(t)[1], 0.9), (0, 2.1 * math.sin(math.pi * min(1.0, 0.18 + 0.80 * i / m)) ** 0.7, 0))) for i, (p, t) in enumerate(zip(foot, T))])
    for q in (1, -1):                                     # the pairs underneath
        for t, l, w in ((0.27, 4.4, 2.5), (0.60, 2.6, 1.5)):
            c, d, s, u = frame_(t); r = skin(t, q * 1.95, 0.95)
            root = [add(r, mul(d, w * 0.5 * i / m)) for i in range(m + 1)]; rows = [root]
            for f in (0.35, 0.7, 1.0):                    # (it sweeps back and hangs, its edge round)
                rows.append([add(root[i], add(mul(s, q * l * f * 0.80 * math.cos(1.15 * i / m) * (1 - 0.15 * f)), add(mul(d, l * f * (0.18 + 0.85 * math.sin(1.35 * i / m))), mul(u, -0.62 * l * f * f - 0.12 * math.sin(6.0 * i / m) * f)))) for i in range(m + 1)])
            for A, B in zip(rows, rows[1:]): sheet(fan, A, B)
        if near_:
            c, d, s, u = frame_(0.02)                     # whiskers
            for l, h in ((1.7, -0.9), (1.1, -0.45)): p = add(c, mul(s, 0.42 * q)); beam('koi_w', p, add(p, add(mul(s, q * l), add(mul(d, -0.7), mul(u, h)))), u, 0.05, 0.05, back=True)
    if near_:                                             # (four masts by the rim hold its wires)
        for x, z, t in ((-7.9, -50.0, 0.16), (11.9, -50.0, 0.16), (-7.9, -24.0, 0.80), (11.9, -24.0, 0.80)):
            cyl('black', (x, 0, z), (x, 19.0, z), 0.17, 8, 0.07, caps=False); solid((x - 0.17, 0, z - 0.17), (x + 0.17, 19, z + 0.17)); beam('metal_l', (x, 18.8, z), skin(t, 0.0), (0, 1, 0), 0.025, 0.025, back=True)
        glow_lamp((1.0, 15.5, -36.0), (0, -1, 0), 3.0, 40, 76, 26, 'a')


def lerp3(a, b, t): return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)
def mid3(a, b): return (0.5 * (a[0] + b[0]), 0.5 * (a[1] + b[1]), 0.5 * (a[2] + b[2]))


# ------------------------------------------------------------------------------------------------ all of it
def valley():
    """What only the valley floor has: the first square's pool with its bridges, the sculpture, the light art."""
    x0, z0, x1, z1 = POOL; light_art()
    if K.LOD:
        poly('water', [(x0, 0.10, z0), (x1, 0.10, z0), (x1, 0.10, z1), (x0, 0.10, z1)], (0, 1, 0))
        return
    # the pool: a rim to sit on, the water, two bridges, light along the rim's foot
    e = 0.55
    box('floor_d', (x0 - e, 0, z0 - e), (x0, 0.44, z1 + e)); box('floor_d', (x1, 0, z0 - e), (x1 + e, 0.44, z1 + e))
    box('floor_d', (x0, 0, z0 - e), (x1, 0.44, z0)); box('floor_d', (x0, 0, z1), (x1, 0.44, z1 + e))
    solid((x0 - e, 0, z0 - e), (x0, 0.44, z1 + e)); solid((x1, 0, z0 - e), (x1 + e, 0.44, z1 + e)); solid((x0, 0, z0 - e), (x1, 0.44, z0)); solid((x0, 0, z1), (x1, 0.44, z1 + e))
    poly('water', [(x0, 0.30, z0), (x1, 0.30, z0), (x1, 0.30, z1), (x0, 0.30, z1)], (0, 1, 0))
    for zz in (-12.0, 20.0):
        box('deck', (x0 - 2.6, 0.44, zz - 2.2), (x1 + 2.6, 0.60, zz + 2.2)); solid((x0 - e - 0.4, 0.0, zz - 2.2), (x1 + e + 0.4, 0.60, zz + 2.2))
        for s in (1, -1):
            box('deck', (x0 - 2.6 if s < 0 else x1 + 1.6, 0.0, zz - 2.2), (x0 - 1.6 if s < 0 else x1 + 2.6, 0.30, zz + 2.2))
            solid((x0 - 2.6 if s < 0 else x1 + e, 0.0, zz - 2.2), (x0 - e if s < 0 else x1 + 2.6, 0.30, zz + 2.2))
            box('led', (x0 - 2.0, 0.40, zz + s * 2.21), (x1 + 2.0, 0.43, zz + s * 2.24))
    for x, s in ((x0 - e, -1), (x1 + e, 1)): box('neon_c', (x, 0.05, z0), (x + 0.02 * s, 0.11, z1))
    # the sculpture at its south end: three leaning blades of polished steel
    for k in range(3):
        a = TAU * k / 3 + 0.4; cx, cz = 2.0, 76.0
        p = [(cx + 3.0 * math.cos(a), 0.0, cz + 3.0 * math.sin(a)), (cx + 1.6 * math.cos(a + 0.9), 0.0, cz + 1.6 * math.sin(a + 0.9))]
        t = (cx + 0.9 * math.cos(a + 2.4), 15.0 + 2.0 * k, cz + 0.9 * math.sin(a + 2.4))
        th = norm(cross(sub(p[1], p[0]), sub(t, p[0]))); q = mul(th, 0.22)
        A, B = [add(v, q) for v in (p[0], p[1], t)], [sub(v, q) for v in (p[0], p[1], t)]
        poly('polish', A, th); poly('polish', B, mul(th, -1))
        for i in range(3):
            j = (i + 1) % 3; mm = sub(mul(add(A[i], A[j]), 0.5), mul(add(add(A[0], A[1]), A[2]), 1 / 3))
            poly('polish', [A[i], A[j], B[j], B[i]], mm)
        up_light((cx + 5.0 * math.cos(a + 0.45), 0.2, cz + 5.0 * math.sin(a + 0.45)), (-math.cos(a + 0.45) * 0.55, 1.0, -math.sin(a + 0.45) * 0.55), 1.4, 14, 30, 26)
        solid((min(p[0][0], p[1][0]) - 0.3, 0, min(p[0][2], p[1][2]) - 0.3), (max(p[0][0], p[1][0]) + 0.3, 5, max(p[0][2], p[1][2]) + 0.3))
    cyl('floor_d', (2.0, 0.0, 76.0), (2.0, 0.16, 76.0), 4.6, 32)


def lakes():
    """Still water let into the paving (Quarter.holes): a rim to sit on with a line of light under it, the water a hand's breadth lower; the towers stand in it upside down."""
    for h in site().H[:len(HERE.holes)]:
        P = h if plan.area(h) > 0 else h[::-1]            # (as rounded() goes round: outward is the way out of the water)
        if K.LOD: P = P[::2]
        c = (sum(p[0] for p in P) / len(P), sum(p[1] for p in P) / len(P))
        for i in range(len(P)): tri('lake', (c[0], -0.24, c[1]), at3(P[i], -0.24), at3(P[(i + 1) % len(P)], -0.24))
        if K.LOD: continue
        band('floor_d', P, -0.60, 0.42, 0.75, 0.0); band('floor_d', offset(P, 0.0)[::-1], -0.60, 0.42, 0.0, 0.0, top=False, bottom=False)
        band('neon_c', P, 0.05, 0.11, 0.77, 0.75, top=False, bottom=False)
        for i in range(len(P)):
            a, b = P[i], P[(i + 1) % len(P)]; o = outward(P, i)
            for t in (0.0, 0.5): q = lerp2(a, b, t); x, z = q[0] + o[0] * 0.38, q[1] + o[1] * 0.38; e = 0.25 * max(abs(b[0] - a[0]), 0.7) + 0.12, 0.25 * max(abs(b[1] - a[1]), 0.7) + 0.12; solid((x - e[0], -0.5, z - e[1]), (x + e[0], 0.42, z + e[1]))


def ground():
    """A quarter's ground: its paving cut round its streets, lakes, trees, beds, lamps, crossings; then what it alone has (valley)."""
    S = site()
    if K.LOD: plain(); lakes(); HERE.art() if hasattr(HERE, 'art') else valley(); return
    paving(); floors(); lakes(); HERE.art() if hasattr(HERE, 'art') else valley()
    x0, z0, x1, z1 = HERE.pool or (0, 0, 0, 0)
    # trees: two rows along the pool, and along every street
    R = random.Random(11); n = 0
    for i, (x, z) in enumerate((x, z) for x in (x0 - 6.5, x1 + 6.5) for z in (-2.0 + PITCH * (k + 0.5) for k in range(-6, 6)) if HERE.pool and not -58 < z < -18 and not footprint((x, z), 1.2)): tree(x, z, ('aspen', 'mountain_birch')[i % 2], 7.5 + 2.5 * R.random(), 1.1); n += 1
    for name, step in HERE.treed:
        for i, (p, o, s) in enumerate(along(name, 2.9, step, 5.0)):
            if S.street(p) < 2.7 or S.edge(p) < 2.0 or footprint(p, 3.5) or taken(p, 1.0) or near_crossing(p, 4.5) or before_bays(p, 1.5): continue
            tree(p[0], p[1], ('beech', 'rowan', 'alder')[i // 2 % 3], 7.0 + 2.5 * R.random(), 0.8); n += 1
    # and round the city's edge, two and three together
    for i, a, b in [(i, E[i], E[(i + 1) % len(E)]) for E in [S.E] + S.H[:len(HERE.holes)] for i in range(0, len(E), 7)]:
        l = math.dist(a, b); q = ((-(b[1] - a[1]) / l), (b[0] - a[0]) / l)
        p = (a[0] + q[0] * 4.0, a[1] + q[1] * 4.0)
        if S.edge(p) < 2: p = (a[0] - q[0] * 4.0, a[1] - q[1] * 4.0)
        if S.street(p) < 7 or footprint(p, 4.0) or taken(p, 1.5) or before_bays(p, 1.5): continue
        tree(p[0], p[1], ('beech', 'aspen', 'mountain_birch')[i % 3], 7.5 + 3.0 * R.random(), 1.1); n += 1
    # benches between the pool's trees: a long block of stone, a wooden seat on it
    for x, s in ((x0 - 6.5, 1), (x1 + 6.5, -1)) if HERE.pool else ():
        for z in (-2.0 + PITCH * k for k in BENCHES):
            box('floor_d', (x - 0.26, 0, z - 1.5), (x + 0.26, 0.38, z + 1.5)); box('deck', (x - 0.34, 0.38, z - 1.7), (x + 0.34, 0.46, z + 1.7))
            solid((x - 0.34, 0, z - 1.7), (x + 0.34, 0.46, z + 1.7))
            box('led', (x + 0.27 * s, 0.06, z - 1.45), (x + 0.28 * s, 0.09, z + 1.45), fine=True)
    for x, z, w, d, k in HERE.beds:
        a = (x - w / 2, z - d / 2, x + w / 2, z + d / 2)
        box('planter', (a[0], 0, a[1]), (a[2], 0.48, a[3])); box('moss', (a[0] + 0.25, 0.48, a[1] + 0.25), (a[2] - 0.25, 0.50, a[3] - 0.25))
        solid((a[0], 0, a[1]), (a[2], 0.48, a[3])); bed(a, k)
    for o in HERE.ovals: oval(*o)
    # lamps: along the streets, their light over the road; low ones in the square and about the towers
    m = 0; posts = []
    for name, step in HERE.lit:
        for i, (p, o, s) in enumerate(along(name, 1.1, step / 2, 12.0)):
            if (i // 2 + i) % 2 or S.street(p) < 1.0 or S.edge(p) < 1.0 or near_crossing(p, 0.5): continue      # (one side, then the other)
            p = beside_crossing(p)
            if footprint(p, 0.3) or train_by(p, 3.6) or before_bays(p): continue
            street_lamp(p, o, m); m += 1
            if name == HERE.strung: posts.append(p)
    fine.strings(posts); fine.in_the_street(S, crossings, near_crossing, [n for n, _ in HERE.treed])
    low = [(x, z) for x in (x0 - 3.4, x1 + 3.4) for z in (-48, -24, 8, 36, 60) if HERE.pool and not footprint((x, z), 0.6)]
    X, Z = bands(); mid_ = min(range(len(X)), key=lambda i: abs(X[i] - HERE.lines[0][0])); j0 = min(range(len(Z)), key=lambda j: abs(Z[j] - HERE.lines[1]))
    for i, x in enumerate(X):
        for j, z in enumerate(Z):
            i_ = i - mid_ + 1
            if (i_ - 1 + 2 * (j - j0)) % 7 or i_ in (0, 1): continue
            x, z = X[i] + 0.9, z + 0.9
            if S.street((x, z)) > 6.0 and S.edge((x, z)) > 2.5 and not footprint((x, z), 1.6) and not taken((x, z), 1.0): low.append((x, z))
    # (a lamp close to a wall, a pier of the train or under an overhang burns a white patch in it: such a post goes to the nearest free spot 4 m from the building, or is left out)
    def clear(p):
        if not footprint(p, 4.0) and not train_by(p, 5.5) and not before_bays(p): return p
        W = [(p[0] + r * 0.5 * math.sin(w * math.pi / 8), p[1] + r * 0.5 * math.cos(w * math.pi / 8)) for r in range(1, 13) for w in range(16)]
        return next((q for q in W if not footprint(q, 4.0) and not train_by(q, 5.5) and S.street(q) > 1.3 and S.edge(q) > 2.5 and not taken(q, 1.0) and not before_bays(q)), None)
    moved = [clear(p) for p in low]; print('low lamps: %d, %d moved away from a wall, %d left out' % (len(low), sum(q is not None and q != p for p, q in zip(low, moved)), moved.count(None)))
    for x, z in filter(None, moved):
        h = 4.7; cyl('metal_d', (x, 0, z), (x, h - 0.75, z), 0.05, 7, 0.045, caps=False); cyl('metal_d', (x, 0, z), (x, 0.5, z), 0.13, 8, 0.05, caps=False)
        cyl('lamp', (x, h - 0.75, z), (x, h - 0.05, z), 0.085, 9, caps=False); cyl('metal_d', (x, h - 0.05, z), (x, h + 0.02, z), 0.11, 8); light(x, h - 0.35, z)
        solid((x - 0.12, 0, z - 0.12), (x + 0.12, h, z + 0.12))
    # the crossings: broad stripes over the street, posts with a ring of light on either kerb
    for c, d, half in crossings():
        r = (-d[1], d[0]); k = 0; w = -half + 0.35
        while w < half - 0.5:
            W = []
            for a, b in ((-1.9, w), (1.9, w), (1.9, w + 0.5), (-1.9, w + 0.5)):
                W.append((c[0] + d[0] * a + r[0] * b, c[1] + 0.03 * (1 - abs(b) / half) + 0.017, c[2] + d[1] * a + r[1] * b))
            poly('r_white', W, (0, 1, 0)); w += 1.0
        for q in (1, -1):
            for a in (-2.6, 2.6):
                x, z = c[0] + d[0] * a + r[0] * q * (half + 0.55), c[2] + d[1] * a + r[1] * q * (half + 0.55)
                cyl('black', (x, 0, z), (x, 1.0, z), 0.08, 10); cyl('neon_c', (x, 0.82, z), (x, 0.90, z), 0.084, 10, caps=False); solid((x - 0.1, 0, z - 0.1), (x + 0.1, 1.0, z + 0.1))
    print('           %d trees, %d street lamps, %d low ones' % (n, m, len(low)))


# ------------------------------------------------------------------------------------------------ who walks there
def nav(designs):
    """The ways are the paving's bands (outside the square every second crossing of them), the crossings, the passage; the towers' doors are where they live."""
    S = site(); (x0, z0, x1, z1) = POOL
    out = ["# Who lives and walks here (made by tools/planet/make_highmill.py nav; docs/systems/hosting-a-sector.md \"Its people\")."]
    def free(x, z, e=0.6):
        p = (x, z)
        if S.street(p) < 0.9 or S.edge(p) < 1.2 or footprint(p, e) or taken(p, e) or a_pier(p, e): return False
        return not (-9.2 < x < 13.2 and any(abs(z - zz) < 2.2 + e for zz in (-12.0, 20.0)))
    N = {}
    def node(n, x, y, z): out.append('node %s %.2f %.2f %.2f' % (n, x, y, z)); N[n] = (x, z)
    def link(a, b): out.append('link %s %s' % (a, b))
    X = sorted(2.0 + s * (8.97 + PITCH * k) for s in (1, -1) for k in range(20)); Z = [-2.0 + PITCH * k for k in range(-13, 30)]
    here = {}
    for i, x in enumerate(X):
        for j, z in enumerate(Z):
            q = district((x, z)) == 'square'
            if free(x, z) and (q or (i + j) % 2 == 0): node('g%d_%d' % (i, j), x, 0.0, z); here[(i, j)] = q
    clear = lambda a, b, e=0.5: all(free(*lerp2(a, b, t / 24), e) for t in range(25))
    for (i, j), q in here.items():
        for di, dj in ((1, 0), (0, 1), (1, 1), (1, -1), (2, 0), (0, 2)):
            b = (i + di, j + dj)
            if b not in here or (abs(di) + abs(dj) == 2 and q and here[b]): continue
            if clear(N['g%d_%d' % (i, j)], N['g%d_%d' % b]): link('g%d_%d' % (i, j), 'g%d_%d' % b)
    grid = dict(N); lone = []
    def tie(n, most=2, reach=40.0):
        """Joined to the nearest points one can walk to in a straight line."""
        k = 0
        for a in sorted(grid, key=lambda g: math.dist(grid[g], N[n])):
            if math.dist(grid[a], N[n]) > reach or k == most: break
            if clear(grid[a], N[n], 0.25) or math.dist(grid[a], N[n]) < 1.0: link(n, a); k += 1
        if not k: lone.append(n)
    for k, zz in enumerate((-12.0, 20.0)):                # the bridges: a step, the deck, a step
        P = [(-10.2, 0.0), (-8.1, 0.30), (-6.9, 0.60), (10.9, 0.60), (12.1, 0.30), (14.2, 0.0)]
        for i, (x, y) in enumerate(P):
            node('b%d_%d' % (k, i), x, y, zz)
            if i: link('b%d_%d' % (k, i - 1), 'b%d_%d' % (k, i))
        for i, side in ((0, -1), (5, 1)): link('b%d_%d' % (k, i), min((g for g in grid if (grid[g][0] - 2) * side > 12), key=lambda g: math.dist(grid[g], (P[i][0] + 7.0 * side, zz))))
    for k, (c, d, half) in enumerate(crossings()):        # over the streets
        r = (-d[1], d[0])
        for q, n in ((1, 'a'), (-1, 'b')): node('c%d%s' % (k, n), c[0] + r[0] * q * (half + 1.6), 0.0, c[2] + r[1] * q * (half + 1.6))
        link('c%da' % k, 'c%db' % k)
        for n in 'ab':
            # (the passage's mouth is right behind its crossing)
            if math.hypot(N['c%d%s' % (k, n)][0] - plan.PASSAGE[0][0], N['c%d%s' % (k, n)][1] - plan.PASSAGE[0][1]) < 7: link('c%d%s' % (k, n), 'p0'); mouth = 'c%d%s' % (k, n)
            else: tie('c%d%s' % (k, n))
    import highmill_arcade as arc                         # the passage: down its middle, before its shops
    m = round(arc.LENGTH / arc.BAY)
    for i in range(m + 1):
        q = arc.at(i * arc.BAY, 0.0, 0.0); node('p%d' % i, q[0], 0.04, q[2])
        if i: link('p%d' % (i - 1), 'p%d' % i)
    a = arc.at(arc.LENGTH, 0, 0); d = arc.frame(arc.LENGTH)[1]
    node('pe', a[0] + d[0] * 4.5, 0.0, a[2] + d[1] * 4.5); link('p%d' % m, 'pe')
    for s, n in ((-1, 'pw'), (1, 'px')):                  # (from its south mouth round the landmark, either way)
        r = arc.frame(arc.LENGTH)[2]; e = (a[0] + d[0] * 5.5 + r[0] * 24.0 * s, a[2] + d[1] * 5.5 + r[1] * 24.0 * s); node(n, e[0], 0.0, e[1]); link('pe', n); tie(n)
    p = 0
    for i, (name, (sx, sz), mirror, col, turns, foot) in enumerate(plan.PLOTS):      # the doors
        K.begin(name); K.LOD = 0; K.SET = 's'; lib.DOORS.clear(); designs[name]()
        t = math.radians(90.0 * turns)
        for c, f, h in list(lib.DOORS):
            c, f = K.xp(c) if False else c, f
            def turn(v):                                  # (as the game lays a plot down: mirrored in x, then turned)
                v = (-v[0] if mirror else v[0], v[1], v[2]); return (math.cos(t) * v[0] + math.sin(t) * v[2], v[1], -math.sin(t) * v[0] + math.cos(t) * v[2])
            c, f = turn(c), turn(f); x, z = sx + c[0], sz + c[2]
            node('d%d' % p, x + f[0] * 1.6, 0.03, z + f[2] * 1.6)
            k = 5.0
            while (footprint((x + f[0] * k, z + f[2] * k), 0.5) or not free(x + f[0] * k, z + f[2] * k, 0.3)) and k < 26: k += 0.5
            node('e%d' % p, x + f[0] * k, 0.0, z + f[2] * k); link('d%d' % p, 'e%d' % p); tie('e%d' % p)
            out.append('spot porch%d %.2f 0.03 %.2f %.2f' % (p, x + f[0] * 0.9, z + f[2] * 0.9, math.atan2(f[0], -f[2]))); p += 1
    out += ['villagers 160', 'nightlife 0.55']
    nearest = lambda q: min(grid, key=lambda n: math.dist(grid[n], q))
    for x, s in ((-12.5, 1), (16.5, -1)):                 # the benches by the pool
        for k in BENCHES:
            z = -2.0 + PITCH * k; n = 's%d_%d' % (s + 1, k + 9)
            node(n, x + 1.1 * s, 0.0, z); link(n, nearest((x + 5.5 * s, z)))
            for d in (-0.85, 0.75): out.append('seat bench %.2f 0.46 %.2f %.2f' % (x + 0.02 * s, z + d, 1.57 if s > 0 else 4.71))
    for i in range(1, m):                                 # in the passage: before the windows, and talking
        for s in (1, -1):
            q = arc.at((i + 0.5) * arc.BAY, s * 3.4, 0.0); t = arc.at((i + 0.5) * arc.BAY, s * 9.0, 1.5); o = (t[0] - q[0], t[2] - q[2])
            node('w%d%s' % (i, 'ab'[s < 0]), q[0], 0.04, q[2]); link('w%d%s' % (i, 'ab'[s < 0]), 'p%d' % i); link('w%d%s' % (i, 'ab'[s < 0]), 'p%d' % (i + 1))
            if (i + (s > 0)) % 2: out.append('spot terrace %.2f 0.04 %.2f %.2f  %.2f 1.50 %.2f' % (q[0], q[2], math.atan2(o[0], -o[1]), t[0], t[2]))
            else:
                for a in (0.3, 3.4): out.append('spot group %.2f 0.04 %.2f %.2f' % (q[0] + 0.5 * math.sin(a), q[2] - 0.5 * math.cos(a), a + math.pi))
    import highmill_shops as shops                        # in the shops: at the bars, before what is for sale
    for side in (1, -1):
        for b in range(1, m):
            a_ = 'ab'[side < 0]; q, L = shops.visitors(side, b); door = 'q%d%s' % (b, a_); node(door, q[0], 0.04, q[1]); link(door, 'w%d%s' % (b, a_))
            for i, (kind, at_, y, t, via) in enumerate(L):
                was = door
                for j, v in enumerate(via + ([] if kind == 'seat' else [at_])): n = '%s_%d%d' % (door, i, j); node(n, v[0], 0.04, v[1]); link(was, n); was = n
                yaw = math.atan2(t[0] - at_[0], -(t[1] - at_[1]))
                out.append('seat bench %.2f %.2f %.2f %.2f' % (at_[0], y, at_[1], yaw) if kind == 'seat' else 'spot terrace %.2f 0.04 %.2f %.2f  %.2f %.2f %.2f' % (at_[0], at_[1], yaw, t[0], t[2], t[1]))
    for b in range(2, m - 1, 2):                          # its stools round the small tables, its long benches (highmill_fine.passage: where they stand)
        for side in (1, -1):
            c = (b + 0.5) * arc.BAY; what = (b // 2 + (side > 0)) % 3; d, r = arc.frame(c)[1:]
            if what == 0: continue
            for k, u in ((0, -1.35), (1, 1.35)):
                q = arc.at(c + u, side * 1.15, 0.0); n = 't%d%s%d' % (b, 'ab'[side < 0], k); node(n, q[0], 0.04, q[2]); link(n, 'p%d' % (b + k))
            link('t%d%s0' % (b, 'ab'[side < 0]), n)
            if what == 1:
                for q in (-1.35, 1.35):
                    tb = arc.at(c + q, side * 2.3, 0.0)
                    for i in range(3):
                        t = 2 * math.pi * i / 3 + q; x, z = tb[0] + 0.66 * math.sin(t), tb[2] + 0.66 * math.cos(t)
                        if (((x - tb[0]) * r[0] + (z - tb[2]) * r[1]) * side) < 0.25: out.append('seat bench %.2f 0.44 %.2f %.2f' % (x, z, math.atan2(tb[0] - x, -(tb[2] - z))))
            else:
                for q in (-1.25, 1.25): tb = arc.at(c + q, side * 2.1, 0.0); out.append('seat bench %.2f 0.46 %.2f %.2f' % (tb[0], tb[2], math.atan2(-r[0] * side, r[1] * side)))
    out += ['spot sweep %.2f 0 %.2f 0' % N[nearest(q)] for q in ((-28.6, 8.8), (32.6, -78.0), (120.0, 230.0))]
    for q in ((21.8, 9.0), (-17.8, -45.3), (10.97, 73.8), (-28.6, 84.6), (32.6, 84.6), (150, -60), (-150, 20), (40, 200), (-40, 160), (150, 130), (-160, 140),
              (-17.8, 30.5), (21.8, 41.3), (-17.8, 52.1), (21.8, -34.5), (-7, 84.6), (11, 95.4), (21.8, 95.4), (-17.8, -2)):      # where they stand and talk (the last eight: about the pool)
        x, z = N[nearest(q)]
        for a in (0.3, 2.4, 4.5): out.append('spot group %.2f 0 %.2f %.2f' % (x + 0.65 * math.sin(a), z - 0.65 * math.cos(a), a + math.pi))
    for x, z, a in ((-17.8, -12.8, 1.2), (-17.8, 19.6, .9), (-17.8, 41.3, .8), (21.8, 19.6, -1.2), (21.8, 30.5, -.9), (21.8, 63, -.5), (-7, 73.8, .3), (11, 84.6, -.3), (-17.8, 73.8, .5), (21.8, 73.8, -.4)):      # looking at the pool, up at the dragon
        n = nearest((x, z)); q = N[n]; out.append('spot terrace %.2f 0 %.2f %.2f  %.2f 12 %.2f' % (q[0], q[1], a, q[0] + 30 * math.sin(a), q[1] - 30 * math.cos(a)))
    out += ['spot dogwalk %.2f 0 %.2f 0' % N[nearest(q)] for q in ((-93.0, -10.0), (86.0, 20.0), (-60, 280), (190, 30))]
    out += ['post city-north patrol 0 -121 the city square', 'post city-south mp 0 118 the south side of Neo City']      # (src/npc/posts.h)
    open(os.path.join(plan.OUT, 'highmill.nav'), 'w', newline='\n').write('\n'.join(out) + '\n')
    # (what cannot be walked to from the square is said here)
    J = {}
    for l in out:
        if l.startswith('link'): a, b = l.split()[1:]; J.setdefault(a, []).append(b); J.setdefault(b, []).append(a)
    seen = {'p0'}; todo = ['p0']
    while todo:
        for b in J.get(todo.pop(), ()):
            if b not in seen: seen.add(b); todo.append(b)
    off = [n for n in N if n not in seen]
    print('nav        %d nodes, %d links, %d doors; not joined: %d %s; no way out: %s' % (len(N), sum(len(v) for v in J.values()) // 2, p, len(off), ' '.join(off[:12]), ' '.join(lone[:12])))

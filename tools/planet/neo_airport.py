# NEO CITY'S AIRFIELD (docs/systems/charter.md "The airport"; the owner, 2026-12-30: "we also need an airport near Neo City, with charter flights to Vibe City .. modern and
# artistic"): the ground it is levelled on, the runway, the taxiways, the apron with its three stands, their paint and their lights, what stands about on it.
#   python tools/planet/neo_airport.py [places | ground | package]      -> assets/sectors/neo-airfield
# The hall, the tower and the streets before it are a quarter of the city: neo_airhall.py, and `Airport` in neo_plan.py (made by make_neo.py neo-airport).
#
# IN STEP WITH THE GAME: where the aircraft go is code - src/npc/regional.h (the middle, the stands), src/npc/charter.cpp CharterMap (the runway, the ways in and out);
# IN, OUT below are those ways, and the paving is laid under them.
#
# ITS FRAME: metres from its middle, x east, y up, z south; the paving at y 0. The runway lies along z at x = 0, from +850 (its name there: 36) to -850 (18).
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, nograss, solid, add, sub, mul, norm, cross
import highmill_lib as lib, highmill_neon as neon
from highmill_lib import beam, lid, band, offset, rounded, lerp2
import make_highmill as mk
import neo_plan as neo
import neo_airhall as hall

ID = 'neo-airfield'
OUT = os.path.join(neo.ROOT, 'assets', 'sectors', ID)
AT = (-23940.0, 59.54, 400.0)                                 # npc/regional.h `neo`
HALF, LONG, SHOULDER = 22.5, 850.0, 7.5                       # half the runway; half its length; the paved strip beside it
TAXI, LANE, STAND = 70.0, 112.0, 150.0                        # npc/charter.cpp: the taxiway, the lane past the stands, the stands
GATES = (62.0, 0.0, -62.0)
APRON = (97.0, -150.0, 186.0, 150.0)
IN = lambda s: [(0, -100, 0), (0, -195, 35), (TAXI, -195, 35), (TAXI, 170, 21), (LANE, 170, 21), (LANE, s + 47, 24), (STAND, s + 21, 15), (STAND, s - 7.0, 0)]
OUTW = lambda s: [(STAND, s - 7.0, 0), (STAND, s - 26, 15), (LANE, s - 52, 24), (LANE, -170, 21), (TAXI, -170, 21), (TAXI, 838, 35), (0, 838, 35), (0, 770, 0)]
GROUND, SINK = -0.08, 0.40                                    # the grass beside the paving; how much lower the land lies under it
PAINT, LAMPS = [], []


def way(P, step=1.5):
    """A line round corners: (x, z, the bend's radius)."""
    out = [P[0][:2]]
    for a, b, c in zip(P, P[1:], P[2:]):
        u, v = [(p[0] - b[0], p[1] - b[1]) for p in (a, c)]; lu, lv = math.hypot(*u), math.hypot(*v); u, v = (u[0] / lu, u[1] / lu), (v[0] / lv, v[1] / lv)
        t = math.acos(max(-1.0, min(1.0, u[0] * v[0] + u[1] * v[1]))); r = b[2]
        if r <= 0 or t > 3.1: out.append(b[:2]); continue
        d = r / math.tan(t / 2); s = (b[0] + u[0] * d, b[1] + u[1] * d); e = (b[0] + v[0] * d, b[1] + v[1] * d); m = norm((u[0] + v[0], 0.0, u[1] + v[1])); k = r / math.sin(t / 2); o = (b[0] + m[0] * k, b[1] + m[2] * k)
        a0, a1 = math.atan2(s[1] - o[1], s[0] - o[0]), math.atan2(e[1] - o[1], e[0] - o[0]); w = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi; n = max(2, round(abs(w) * r / step))
        out += [(o[0] + r * math.cos(a0 + w * i / n), o[1] + r * math.sin(a0 + w * i / n)) for i in range(n + 1)]
    out.append(P[-1][:2]); keep = [out[0]]
    for p in out[1:]:
        if math.dist(p, keep[-1]) > 0.02: keep.append(p)
    return keep


# ------------------------------------------------------------------------------------------------ what is paved, as areas with one height each
def ring(cx, cz, r0, r1, a0, a1, n):
    """A part of a ring as cells (degrees, 0 toward +x, 90 toward +z)."""
    A = [math.radians(a0 + (a1 - a0) * i / n) for i in range(n + 1)]; q = lambda r, a: (cx + r * math.cos(a), cz + r * math.sin(a))
    return [[q(r0, a), q(r1, a), q(r1, b), q(r0, b)] for a, b in zip(A, A[1:])]


def areas():
    """(material, height, cells). Where two lie over one another the higher shows."""
    n = (28, 14, 7)[K.LOD]; R = lambda x0, z0, x1, z1: [[(x0, z0), (x1, z0), (x1, z1), (x0, z1)]]; h, l, s = HALF, LONG, SHOULDER; out = []
    out.append(('tar_b', -0.030, R(-h - s, -l - 60, h + s, l + 60)))                                                                         # shoulders, and the pads beyond both ends
    t = 9.0; e = t + 3.0
    for w, m, y in ((e, 'tar_b', -0.028), (t, 'tar_t', -0.014)):                                                                               # the taxiway, its bends at both ends, the ways from it to the apron
        out.append((m, y, R(TAXI - w, -160, TAXI + w, 803) + ring(35, 803, 35 - w, 35 + w, 0, 180, n) + ring(35, -160, 35 - w, 35 + w, 180, 360, n)))
        out.append((m, y, R(TAXI - w, 149, LANE + w, 149.01) + ring(91, 149, 0.01, 21 + w, 0, 180, n) + ring(91, -149, 0.01, 21 + w, 180, 360, n)))
    out.append(('tar', 0.0, R(-h, -l, h, l)))
    return out


CELL = 7.6
def slabs():
    """The apron: slabs of concrete, no two quite the same grey."""
    x0, z0, x1, z1 = APRON
    if K.LOD: poly('conc', [(x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z1)], (0, 1, 0)); return
    nx, nz = round((x1 - x0) / CELL), round((z1 - z0) / CELL); R = random.Random(4); a, b = (x1 - x0) / nx, (z1 - z0) / nz
    for i in range(nx):
        for j in range(nz): u, v = x0 + a * i, z0 + b * j; poly(('conc', 'conc', 'conc_b', 'conc_c', 'conc')[int(R.random() * 5)], [(u, 0, v), (u + a, 0, v), (u + a, 0, v + b), (u, 0, v + b)], (0, 1, 0))
    for i in range(1, nx): u = x0 + a * i; poly('joint', [(u - 0.02, 0.004, z0), (u + 0.02, 0.004, z0), (u + 0.02, 0.004, z1), (u - 0.02, 0.004, z1)], (0, 1, 0))
    for j in range(1, nz): v = z0 + b * j; poly('joint', [(x0, 0.004, v - 0.02), (x1, 0.004, v - 0.02), (x1, 0.004, v + 0.02), (x0, 0.004, v + 0.02)], (0, 1, 0))
    for z in GATES:                                                                                                                             # (a drain along the front of the stands)
        poly('grate', [(163.0, 0.005, z - 24), (163.35, 0.005, z - 24), (163.35, 0.005, z + 18), (163.0, 0.005, z + 18)], (0, 1, 0))


def paving():
    for m, y, C in areas():
        for c in C: poly(m, [(p[0], y, p[1]) for p in c], (0, 1, 0))
    slabs()
    if K.LOD: return
    poly('conc', [(186.0, -0.02, -152.0), (191.0, -0.02, -152.0), (191.0, -0.02, 152.0), (186.0, -0.02, 152.0)], (0, 1, 0))      # (under the quarter's edge)
    # the paving's sides, down into the ground: only where the grass begins
    def side(P, y=-0.03):
        for a, b in zip(P, P[1:]): m = (b[1] - a[1], 0.0, -(b[0] - a[0])); poly('tar_b', [(a[0], y, a[1]), (b[0], y, b[1]), (b[0], y - 0.5, b[1]), (a[0], y - 0.5, a[1])], m); poly('tar_b', [(a[0], y, a[1]), (b[0], y, b[1]), (b[0], y - 0.5, b[1]), (a[0], y - 0.5, a[1])], mul(m, -1))
    h, l = HALF + SHOULDER, LONG + 60; side([(-h, -l), (-h, l), (h, l), (h, -l), (-h, -l)])
    x0, z0, x1, z1 = APRON; side([(x1, z1), (x0, z1), (x0, z0), (x1, z0)], 0.0)
    side([(TAXI + 12, -149), (TAXI + 12, 149)]); side([(TAXI - 12, -160), (TAXI - 12, 803)]); side([(TAXI + 12, 149), (TAXI + 12, 803)])
    for c in ring(35, 803, 47, 47.1, 0, 180, 28) + ring(35, -160, 47, 47.1, 180, 360, 28) + ring(35, 803, 23, 23.1, 0, 180, 28) + ring(35, -160, 23, 23.1, 180, 360, 28) + ring(91, 149, 33, 33.1, 0, 180, 28) + ring(91, -149, 33, 33.1, 180, 360, 28): side([c[0], c[3]])


def rows():
    """The paving as boxes, (x0, z0, x1, z1): what is driven on, where no grass grows, where the land is lowered."""
    h = HALF + SHOULDER; out = [(-h, -LONG - 60, h, LONG + 60), (TAXI - 12, -160, TAXI + 12, 803), APRON]; s = 3.0
    def bend(cx, cz, r0, r1, sg):
        z = 0.0
        while z < r1 - 0.2:
            m = z + s / 2; a = math.sqrt(max(0.0, r1 * r1 - m * m)); b = math.sqrt(max(0.0, r0 * r0 - m * m)); v = sorted((cz + sg * z, cz + sg * min(z + s, r1)))
            if b > 0: out.extend([(cx - a, v[0], cx - b, v[1]), (cx + b, v[0], cx + a, v[1])])
            else: out.append((cx - a, v[0], cx + a, v[1]))
            z += s
    bend(35, 803, 23, 47, 1); bend(35, -160, 23, 47, -1); bend(91, 149, 0, 33, 1); bend(91, -149, 0, 33, -1)
    return out


# ------------------------------------------------------------------------------------------------ paint: real paint near by (marks.paint), flat pieces in the plain models
def paint(l):
    if K.LOD == 0: PAINT.append(l)
def stripe(a, b, w, c='white', wear=0.2, dash=None, far=0, plain=True):
    """A stripe from a to b (x, z)."""
    paint('line %.2f 0 %.2f  %.2f 0 %.2f  %.2f %s%s wear %.2f%s' % (*a, *b, w, c, ' dash %g %g' % dash if dash else '', wear, ' range %d' % far if far else ''))
    if K.LOD != 1 or not plain or w < 0.25: return
    L = math.dist(a, b); d = ((b[0] - a[0]) / L, (b[1] - a[1]) / L); o = (-d[1] * w / 2, d[0] * w / 2); s = 0.0; k = 'mark' if c == 'white' else 'mark_y'
    while s < L:
        e = min(L, s + dash[0]) if dash else L; p, q = (a[0] + d[0] * s, a[1] + d[1] * s), (a[0] + d[0] * e, a[1] + d[1] * e)
        poly(k, [(p[0] - o[0], 0.02, p[1] - o[1]), (q[0] - o[0], 0.02, q[1] - o[1]), (q[0] + o[0], 0.02, q[1] + o[1]), (p[0] + o[0], 0.02, p[1] + o[1])], (0, 1, 0)); s = e + (dash[1] if dash else 1.0)
def line(P, w, c, wear=0.2, dash=None, far=0): paint('polyline %.2f %s%s wear %.2f%s n %d  %s' % (w, c, ' dash %g %g' % dash if dash else '', wear, ' range %d' % far if far else '', len(P), '  '.join('%.2f 0 %.2f' % tuple(p[:2]) for p in P)))
def words(x, z, yaw, h, s, c='white', far=0):
    paint('text %.2f 0 %.2f %.4f %.2f %s%s "%s"' % (x, z, yaw, h, c, ' range %d' % far if far else '', s))
    if K.LOD == 1: r = (math.cos(yaw), 0, math.sin(yaw)); u = (math.sin(yaw), 0, -math.cos(yaw)); flat('mark' if c == 'white' else 'mark_y', s, (x - u[0] * h / 2, 0.02, z - u[2] * h / 2), r, u, h)


def flat(g, s, at, right, up, cap, align=0.5):
    """Letters that lie on the ground."""
    F = hall.font(); x = -align * hall.wide(s, cap)
    for c in s:
        adv, T = F[ord(c)]
        for i in range(0, len(T), 3): poly(g, [add(at, add(mul(right, x + t[0] * cap), mul(up, t[1] * cap))) for t in T[i:i + 3]], (0, 1, 0))
        x += adv * cap


def marks():
    h, l = HALF, LONG; R = random.Random(9)
    for s in (1, -1):                                                                                                                           # both ends alike, turned about
        q = lambda x, z: (x * s, z * s)
        for k in range(6):
            for e in (1, -1): x = e * (2.6 + 3.55 * k); stripe(q(x, l - 6), q(x, l - 36), 1.8, far=2600)
        yaw = 0.0 if s > 0 else math.pi; words(0, (l - 52) * s, yaw, 14, '36' if s > 0 else '18', far=2600)
        for e in (1, -1):
            stripe(q(e * 7.5, l - 300), q(e * 7.5, l - 345), 6.0, far=2600)                                                                      # where one means to come down
            for d, n in ((150, 3), (450, 2), (600, 1)):
                for i in range(n): x = e * (5.4 + 2.9 * i); stripe(q(x, l - d), q(x, l - d - 22.5), 1.8, far=2000)
        for i in range(7):                                                                                                                       # (the pads beyond: chevrons)
            z = l + 6 + 8 * i
            for e in (1, -1): stripe(q(e * 21, z + 0), q(0, z - 12 if z - 12 > l + 1 else l + 1), 0.9, 'yellow', far=1200)
    stripe((0, l - 84), (0, -l + 84), 0.9, dash=(30, 20), far=2600)
    for e in (1, -1): stripe((e * (h - 0.9), l), (e * (h - 0.9), -l), 0.9, wear=0.25, far=2600)
    # rubber: where every aircraft comes down, lane upon lane of it, thinning out
    if K.LOD == 0:
        for i in range(46):
            x = R.choice((-1, 1)) * (1.55 + R.gauss(0, 0.55)); z = 560 + R.gauss(0, 75); L = 30 + 90 * R.random(); d = R.gauss(0, 0.012); paint('line %.2f 0 %.2f  %.2f 0 %.2f  %.2f rgb 0.07 0.07 0.075 wear %.2f order -2 range 900' % (x, z, x + d * L, z - L, 0.24 + 0.2 * R.random(), 0.62 + 0.3 * R.random()))
    # the taxiways' yellow: a middle line everywhere the aircraft go, double lines along the edges, the lines before which they wait
    Y = 'yellow'
    line([p for p in way(IN(0)) if p[1] <= 172 and p[0] <= LANE], 0.30, Y, 0.15, far=900)
    line([(LANE, 149), (LANE, -149)], 0.30, Y, 0.15, far=700); line(way([(LANE, -140, 0), (LANE, -170, 21), (TAXI, -170, 21), (TAXI, -130, 0)]), 0.30, Y, 0.15, far=700); line(way([(TAXI, 790, 0), (TAXI, 838, 35), (0, 838, 35), (0, 740, 0)]), 0.30, Y, 0.15, far=900); line([(TAXI, 168), (TAXI, 792)], 0.30, Y, 0.15, far=900)
    if K.LOD == 1: stripe((TAXI, -160), (TAXI, 803), 0.35, Y); stripe((LANE, -149), (LANE, 149), 0.35, Y)
    for w in (9.0, 8.55):
        line([(TAXI - w, -160), (TAXI - w, 803)], 0.15, Y); line([(TAXI + w, 182), (TAXI + w, 803)], 0.15, Y); line([(TAXI + w, -120), (TAXI + w, 120)], 0.15, Y)
        for cz, g in ((803, 1), (-160, -1)): line([(35 + (35 + w) * math.cos(math.pi * i / 40), cz + g * (35 + w) * math.sin(math.pi * i / 40)) for i in range(2, 39)], 0.15, Y)
    def hold(x, z, along):                                                                                                                       # along: the way to the runway (z)
        for k, d in ((0, None), (1, None), (2, (0.9, 0.9)), (3, (0.9, 0.9))): stripe((x - 9, z + along * 0.6 * k), (x + 9, z + along * 0.6 * k), 0.30, Y, 0.1, d, 400, False)
    hold(TAXI, 769.0, 1); words(TAXI, 760.5, math.pi, 3.0, '36-18', Y, 200); hold(TAXI, -142.0, -1); words(TAXI, -133.5, 0.0, 3.0, '18-36', Y, 200)
    # the stands: the way in and on, where the nose wheel stops, what must be kept clear, the way for those who walk
    for g, z in enumerate(GATES):
        line([p for p in way(IN(z)) if p[0] > LANE + 0.01], 0.20, Y, 0.1, far=300); line([p for p in way(OUTW(z)) if p[0] > LANE + 0.01], 0.20, Y, 0.1, (1.5, 1.5), 300)
        stripe((STAND - 1.6, z - 5.6), (STAND + 1.6, z - 5.6), 0.35, Y, 0.1, None, 200, False); words(STAND - 4.4, z - 4.6, 0.0, 2.0, str(g + 1), Y, 200)
        box_ = [(138.5, z + 19), (138.5, z - 21), (161.5, z - 21), (161.5, z - 7.9)]; line(box_, 0.20, 'red', 0.15, far=250); line([(161.5, z - 2.1), (161.5, z + 19), (138.5, z + 19)], 0.20, 'red', 0.15, far=250)
        paint('hatch 0.20 0.9 45 white wear 0.25 range 200 n 4  162.5 0 %.2f  171.5 0 %.2f  171.5 0 %.2f  162.5 0 %.2f' % (z + 5, z + 5, z + 17, z + 17)); line([(162.5, z + 5), (171.5, z + 5), (171.5, z + 17), (162.5, z + 17), (162.5, z + 5)], 0.15, 'white')
        paint('fill rgb 0.03 0.30 0.27 wear 0.22 range 260 n 4  154.6 0 %.2f  185.0 0 %.2f  185.0 0 %.2f  154.6 0 %.2f' % (z - 6.5, z - 6.5, z - 3.5, z - 3.5))
        for e in (-6.6, -3.4): line([(154.6, z + e), (185.0, z + e)], 0.12, 'white', far=250)
        for k in range(5): x = 158.0 + 5.4 * k; paint('arrow %.2f 0 %.2f %.4f ahead 1.5 white wear 0.2 order 2 range 120' % (x, z - 5, math.pi / 2 if k % 2 else -math.pi / 2))
    for e in (1, -1): line([(124.5, e * 149), (183.5, e * 149)], 0.15, 'white')
    # its name in white stone on the grass: for who comes in from the south and looks out to the right
    if K.LOD < 2: flat('mark_s', 'NEO CITY', (31.0, GROUND + 0.07 if K.LOD else GROUND + 0.05, 330.0), (0, 0, 1), (1, 0, 0), 21.0)


# ------------------------------------------------------------------------------------------------ lights: `rwy_light x y z colour facing strength` in the sidecar (places/charter_draw.cpp shows them)
def lamp(x, z, c, face=None, k=1.0, y=0.0, set_in=False):
    """c: w g r b y; face: the way it shines (degrees, 0 north, 90 east), None: all round."""
    if K.LOD: return
    LAMPS.append('rwy_light %.2f %.2f %.2f %s %.0f %.2f' % (x, y + (0.02 if set_in else 0.34), z, c, -1 if face is None else face, k)); g = 'lens_' + c
    if set_in: cyl('metal_d', (x, y - 0.02, z), (x, y + 0.012, z), 0.13, 10); cyl(g, (x, y + 0.012, z), (x, y + 0.022, z), 0.05, 8); return
    cyl('pod_o' if c != 'b' else 'metal_d', (x, y - 0.1, z), (x, y + 0.26, z), 0.035, 6); cyl('metal_d', (x, y + 0.26, z), (x, y + 0.29, z), 0.08, 8); K.dome(g, (x, y + 0.29, z), 0.065, 0.10, 8, 3)


def lights():
    h, l = HALF + 1.5, LONG
    for i in range(29):
        z = -l + 1 + (2 * l - 2) * i / 28
        for e in (1, -1): lamp(e * h, z, 'y' if z < -l + 400 and i else 'w')
    for s in (1, -1):
        for k in range(12): x = -h + 2 * h * k / 11; lamp(x, s * (l + 2.0), 'g', 180 if s > 0 else 0, 1.3); lamp(x, s * (l + 2.6), 'r', 0 if s > 0 else 180, 1.0)
    for k in range(56): lamp(0.0, l - 15 - 30 * k, 'w', 180, 0.5, set_in=True)
    for d in range(60, 600, 30):                                                                                                                 # the touchdown zone's bars
        for e in (1, -1):
            for i in range(3): lamp(e * (9.6 + 1.5 * i), l - d, 'w', 180, 0.4, set_in=True)
    # the approach: bars on slender masts, one every 30 m, a wide one 300 m out; whoever comes in sees them run toward the runway
    for k in range(1, 15):
        z = l + 30 * k; wide = k == 10; X = [i * 1.0 for i in range(-2, 3)] + ([e * (4.5 + 1.5 * i) for i in range(8) for e in (1, -1)] if wide else []); y = 0.35 if z < l + 60 else 1.5
        for x in X: lamp(x, z, 'w', 180, 1.5, y)
        if K.LOD == 0:
            r = max(abs(x) for x in X) + 0.2; box('pod_o', (-r, y - 0.12, z - 0.04), (r, y - 0.04, z + 0.04))
            for x in ((-1.4, 1.4) if not wide else (-12, -5, 0, 5, 12)):
                cyl('pod_o', (x, -22.0, z), (x, y - 0.1, z), 0.07, 6); solid((x - 0.1, -22, z - 0.1), (x + 0.1, y, z + 0.1))
    for e in range(4):                                                                                                                           # red and white, from the left of who comes in: too low, too high
        x = -34.0 - 9.0 * e
        if K.LOD == 0: box('pod_o', (x - 0.6, GROUND + 0.35, 556.0), (x + 0.6, GROUND + 0.75, 557.0)); [cyl('metal_d', (x + a, GROUND - 0.2, z), (x + a, GROUND + 0.36, z), 0.04, 6) for a in (-0.45, 0.45) for z in (556.2, 556.8)]; box('black', (x - 0.5, GROUND + 0.42, 557.0), (x + 0.5, GROUND + 0.68, 557.01)); solid((x - 0.6, 0, 556), (x + 0.6, 0.7, 557))
        if K.LOD == 0: LAMPS.append('papi %.2f %.2f %.2f %d' % (x, GROUND + 0.56, 557.05, e))
    # blue along the taxiways, green down their middle
    for z in range(-150, 801, 38):
        lamp(TAXI - 11, z, 'b')
        if abs(z) > 186 or abs(z) < 118: lamp(TAXI + 11, z, 'b')
    for cz, g in ((803, 1), (-160, -1)):
        for i in range(1, 12): a = math.pi * i / 12; lamp(35 + 46 * math.cos(a), cz + g * 46 * math.sin(a), 'b') if abs(35 + 46 * math.cos(a)) > 31 else None
    for g in (1, -1):
        for i in range(1, 8): a = math.pi * i / 8; lamp(91 + 32 * math.cos(a), g * (149 + 32 * math.sin(a)), 'b')
    s = 0.0; P = way([(TAXI, 170, 0), (TAXI, 838, 35), (0, 838, 35), (0, 800, 0)]); Q = way([(0, -120, 0), (0, -195, 35), (TAXI, -195, 35), (TAXI, 170, 21), (LANE, 170, 21), (LANE, -170, 21), (TAXI, -170, 21), (TAXI, -140, 0)])
    for W in (P, Q):
        s = 0.0
        for a, b in zip(W, W[1:]):
            d = math.dist(a, b)
            while s < d: p = lerp2(a, b, s / d); lamp(p[0] + 0.35, p[1], 'g', None, 0.3, set_in=True); s += 20.0
            s -= d


# ------------------------------------------------------------------------------------------------ what stands about
def mast(x, z):
    """Light for the apron: a white blade that bends over it, the lamps in its underside."""
    n = (18, 6, 3)[K.LOD]; H = 19.0; P = []; O = []
    for i in range(n + 1):
        t = i / n; a = 1.45 * max(0.0, (t - 0.45) / 0.55) ** 1.6; P.append((x + (6.0 * max(0.0, (t - 0.45) / 0.55) ** 2.1), H * (1 - (1 - t) ** 1.25) if t < 1 else H, z)); O.append((-math.cos(a), math.sin(a), 0.0))
    for i in range(n):
        a, b = P[i], P[i + 1]; w0, w1 = 0.62 - 0.30 * i / n, 0.62 - 0.30 * (i + 1) / n; d0, d1 = 0.55 - 0.38 * i / n, 0.55 - 0.38 * (i + 1) / n
        A = [add(a, (0, 0, w0 / 2)), add(a, (0, 0, -w0 / 2)), add(add(a, mul(O[i], d0)), (0, 0, -w0 / 5)), add(add(a, mul(O[i], d0)), (0, 0, w0 / 5))]; B = [add(b, (0, 0, w1 / 2)), add(b, (0, 0, -w1 / 2)), add(add(b, mul(O[i + 1], d1)), (0, 0, -w1 / 5)), add(add(b, mul(O[i + 1], d1)), (0, 0, w1 / 5))]
        for j, f in enumerate((mul(O[i], -1), (0, 0, -1), O[i], (0, 0, 1))): poly('skin', [A[j], A[(j + 1) % 4], B[(j + 1) % 4], B[j]], f)
        if K.LOD == 0 and i < n * 0.45: poly('neon_w', [add(a, (0.006, 0, 0.03)), add(a, (0.006, 0, -0.03)), add(b, (0.006, 0, -0.03)), add(b, (0.006, 0, 0.03))], (1, 0, 0))
    if K.LOD == 0:
        cyl('band_l', (x - 0.1, -0.3, z), (x - 0.1, 0.35, z), 0.75, 20); solid((x - 0.8, 0, z - 0.7), (x + 0.6, 0.35, z + 0.7)); solid((x - 0.55, 0, z - 0.3), (x + 0.3, 9, z + 0.3))
        for k in range(6): u = P[-1]; box('lamp', (u[0] - 2.4 + 0.44 * k, u[1] - 0.20 - 0.10 * (5 - k) * 0.6, z - 0.14), (u[0] - 2.06 + 0.44 * k, u[1] - 0.14 - 0.10 * (5 - k) * 0.6, z + 0.14))
        q = P[-1]; K.P.col.append('lightin %.2f %.2f %.2f 3.2 spot %.3f %.3f %.3f 16 52 night reach 96' % (q[0] + 0.6, q[1] - 0.7, z, *norm((1.0, -0.27, 0.0)))); K.P.col.append('lightin %.2f %.2f %.2f 2.6 spot %.3f %.3f %.3f 50 80 night reach 60' % (q[0] + 0.3, q[1] - 0.8, z, *norm((0.12, -1.0, 0.0))))
        LAMPS.append('flood %.2f %.2f %.2f 90' % (q[0] - 1.2, q[1] - 0.55, z)); LAMPS.append('warn %.2f %.2f %.2f' % (q[0] - 2.6, q[1] + 0.7, z)); cyl('metal_d', (q[0] - 2.6, q[1] - 0.2, z), (q[0] - 2.6, q[1] + 0.6, z), 0.03, 5); box('warn', (q[0] - 2.66, q[1] + 0.6, z - 0.06), (q[0] - 2.54, q[1] + 0.76, z + 0.06))


def suitcase(R, x, y, z):
    w, h, d = 0.42 + 0.2 * R.random(), 0.22 + 0.08 * R.random(), 0.32 + 0.12 * R.random(); g = ('pod_o', 'pod_t', 'btl_r', 'btl_b', 'black', 'sofa', 'metal_l')[int(R.random() * 7)]
    box(g, (x, y, z), (x + w, y + h, z + d)); box('black', (x + w * 0.4, y + h, z + d * 0.45), (x + w * 0.6, y + h + 0.025, z + d * 0.55)); return w


def cart(x, z, seed, cover=True):
    """A luggage cart: a bed on four wheels, a bar to pull it by, a roof on four posts, suitcases in it."""
    R = random.Random(seed)
    with move(x, 0, z):
        box('metal_d', (-0.75, 0.42, -1.45), (0.75, 0.52, 1.45)); box('rubber', (-0.79, 0.44, -1.5), (0.79, 0.50, -1.45)); box('rubber', (-0.79, 0.44, 1.45), (0.79, 0.50, 1.5))
        for a in (-0.62, 0.62):
            for b in (-1.05, 1.05): cyl('rubber', (a - 0.07, 0.2, b), (a + 0.07, 0.2, b), 0.2, 16); cyl('metal_l', (a - 0.075, 0.2, b), (a + 0.075, 0.2, b), 0.11, 12); box('metal_d', (a - 0.03, 0.2, b - 0.04), (a + 0.03, 0.44, b + 0.04))
        cyl('metal_d', (0, 0.40, 1.45), (0, 0.16, 2.35), 0.03, 6); cyl('metal_d', (0, 0.16, 2.35), (0, 0.16, 2.46), 0.05, 8)
        for a in (-0.72, 0.72):
            for b in (-1.40, 1.40): box('metal_l', (a - 0.025, 0.52, b - 0.025), (a + 0.025, 1.92, b + 0.025))
        box('skin', (-0.80, 1.92, -1.50), (0.80, 1.98, 1.50)); box('neon_c', (-0.805, 1.935, -1.4), (0.805, 1.955, 1.4)); box('metal_l', (-0.72, 0.52, -1.42), (0.72, 1.0, -1.39))
        for row in range(3):
            y = 0.52 + 0.27 * row; zz = -1.32
            while zz < 1.0:
                xx = -0.68
                while xx < 0.25:
                    if R.random() < 0.92 - 0.3 * row: xx += suitcase(R, xx, y, zz) + 0.03
                    else: xx += 0.5
                zz += 0.46
        solid((-0.8, 0, -1.5), (0.8, 1.98, 1.5))


def power(x, z):
    """What a stand gives the aircraft: current and cool air out of the ground, on a white blade."""
    with move(x, 0, z):
        P = rounded(0.45, 0.24, 0.2, 5); band('skin', P, 0.0, 1.55, 0.0, -0.1, top=False, bottom=False); lid('skin', P, 1.55); band('neon_g', P, 1.42, 1.46, 0.006, -0.02, bottom=True); band('black', P, 0.0, 0.10, 0.012, -0.02, bottom=False)
        box('black', (-0.457, 0.85, -0.14), (-0.45, 1.25, 0.14)); neon.media('screen_lines', (-0.459, 0.95, -0.12), (-0.459, 0.95, 0.12), (-0.459, 1.2, 0.12), (-0.459, 1.2, -0.12), 7, 6, 4)
        T = [(-0.45 + 0.02 * math.cos(t), 0.45 + 0.24 * math.cos(t), 0.24 * math.sin(t)) for t in [K.TAU * i / 20 for i in range(21)]]
        for r in range(4):
            for a, b in zip(T, T[1:]): cyl('rubber', add(a, (-0.05 - 0.055 * r, 0, 0)), add(b, (-0.05 - 0.055 * r, 0, 0)), 0.026, 6, caps=False)
        solid((-0.7, 0, -0.3), (0.5, 1.55, 0.3))


def cone(x, z):
    cyl('pod_o', (x, 0.03, z), (x, 0.55, z), 0.14, 14, 0.03); box('rubber', (x - 0.19, 0, z - 0.19), (x + 0.19, 0.035, z + 0.19)); cyl('white', (x, 0.24, z), (x, 0.36, z), 0.099, 14, 0.074, caps=False)


def stands():
    if K.LOD: return
    for g, z in enumerate(GATES):
        power(164.8, z - 8.4); power(164.8, z + 3.2)
        for k in range(3): cart(164.5 + 2.3 * k, z + 8.0 + 0.4 * (k % 2), 10 * g + k)
        cart(166.8, z + 14.2, 10 * g + 7)
        for x, w in ((162.2, 4.4), (162.2, 17.6), (171.9, 4.4), (171.9, 17.6), (162.2, 11.0)): cone(x, z + w)
        for k in range(4): box('pod_o', (173.0, 0.0 + 0.16 * (k // 2), z + 6 + 0.35 * (k % 2)), (173.6, 0.15 + 0.16 * (k // 2), z + 6.28 + 0.35 * (k % 2)))      # (chocks)
        with move(174.2, 0, z + 9): box('btl_r', (-0.25, 0.25, -0.25), (0.25, 1.05, 0.25)); cyl('black', (-0.3, 0.2, -0.3), (-0.3, 0.2, 0.3), 0.16, 12); cyl('metal_d', (0.2, 0.2, 0), (0.75, 1.1, 0), 0.02, 6); box('white', (-0.255, 0.5, -0.12), (-0.25, 0.85, 0.12)); solid((-0.4, 0, -0.35), (0.4, 1.05, 0.35))
        # the stand's number on a slim white portal at its head
        with move(STAND + 14.5, 0, z - 13.5):
            beam('skin', (0, 0, 0), (0.0, 4.4, 0), (-1, 0, 0), 0.5, 0.12, back=True); box('black', (-0.18, 3.0, -0.75), (-0.10, 4.5, 0.75)); box('neon_w', (-0.185, 2.94, -0.75), (-0.10, 2.98, 0.75)); hall.text('sign_y', str(g + 1), (-0.186, 3.3, 0), (0, 0, 1), 0.95, 0.5); solid((-0.2, 0, -0.3), (0.2, 4.4, 0.3))


def signs():
    """Yellow and black beside the taxiways: where one is, which way goes where."""
    def one(x, z, t, look, ink='sign_y', on='black'):
        w = hall.wide(t, 0.62) + 0.5; o = 1 if look == 'n' else -1      # (look: which way who reads it goes)
        if K.LOD: return
        box('black', (x - w / 2, GROUND + 0.35, z - 0.09), (x + w / 2, GROUND + 1.35, z + 0.09)); [cyl('metal_d', (x + a * w * 0.35, GROUND - 0.3, z), (x + a * w * 0.35, GROUND + 0.4, z), 0.04, 6) for a in (1, -1)]
        poly(on, [(x - w / 2 + 0.04, GROUND + 0.39, z + o * 0.094), (x + w / 2 - 0.04, GROUND + 0.39, z + o * 0.094), (x + w / 2 - 0.04, GROUND + 1.31, z + o * 0.094), (x - w / 2 + 0.04, GROUND + 1.31, z + o * 0.094)], (0, 0, o)); hall.text(ink, t, (x, GROUND + 0.54, z + o * 0.099), (o, 0, 0), 0.62, 0.5); solid((x - w / 2, 0, z - 0.1), (x + w / 2, 1.3, z + 0.1))
    one(TAXI - 15, 768, 'A', 's'); one(TAXI + 15, 768, '36 - 18', 's', 'ink_w', 'sign_r'); one(TAXI - 15, -140, '18 - 36', 'n', 'ink_w', 'sign_r'); one(TAXI + 15, 186, 'APRON 1 - 3', 'n', 'ink', 'sign_y'); one(TAXI + 15, -190, 'A', 'n'); one(-34, -120, 'A', 'n', 'ink', 'sign_y'); one(34, -112, 'A', 'n', 'ink', 'sign_y')
    for s in (1, -1):                                                                                                                             # how much is left, in hundreds of metres
        for k in range(1, 6): one(-34.5, s * (850 - 300 * k), str(3 * k), 'n' if s < 0 else 's', 'ink_w')


def windsock(x, z):
    if K.LOD: return
    cyl('skin', (x, GROUND - 0.3, z), (x, 6.4, z), 0.09, 10, 0.05); solid((x - 0.1, 0, z - 0.1), (x + 0.1, 6, z + 0.1)); a = (0.94, -0.18, 0.28); a = norm(a); p = (x, 6.2, z)
    for k in range(5): q0, q1 = add(p, mul(a, 0.12 + 0.62 * k)), add(p, mul(a, 0.12 + 0.62 * (k + 1))); q0 = add(q0, (0, -0.02 * k * k, 0)); q1 = add(q1, (0, -0.02 * (k + 1) ** 2, 0)); cyl('pod_o' if k % 2 == 0 else 'white', q0, q1, 0.42 - 0.05 * k, 18, 0.42 - 0.05 * (k + 1), caps=False); cyl('pod_o' if k % 2 == 0 else 'white', q1, q0, 0.40 - 0.05 * (k + 1), 18, 0.40 - 0.05 * k, caps=False)
    LAMPS.append('warn %.2f 6.55 %.2f' % (x, z)); box('warn', (x - 0.07, 6.4, z - 0.07), (x + 0.07, 6.6, z + 0.07))


def localizer():
    """What the aircraft steer by: a comb of frames across the runway's far end."""
    if K.LOD: return
    for i in range(14):
        x = -13 + 2.0 * i; cyl('pod_o', (x, GROUND - 0.4, -960), (x, 2.3, -960), 0.05, 6)
        for y in (2.3, 1.9): beam('metal_l', (x, y, -961.2), (x, y, -958.8), (0, 1, 0), 0.05, 0.05, back=True)
        for k in range(5): beam('metal_l', (x - 0.5 + 0.06 * k, 2.32, -961 + 0.5 * k), (x + 0.5 - 0.06 * k, 2.32, -961 + 0.5 * k), (0, 1, 0), 0.03, 0.03, back=True)
        solid((x - 0.1, 0, -960.1), (x + 0.1, 2.4, -959.9))
    box('pod_o', (-13.4, 0.5, -960.05), (13.4, 0.6, -959.95))
    with move(24, 0, -962): box('skin', (-1.2, GROUND - 0.3, -0.9), (1.2, 2.3, 0.9), col=True); box('pod_o', (-1.25, 2.3, -0.95), (1.25, 2.4, 0.95)); box('metal_d', (-0.4, 0, 0.9), (0.4, 2.0, 0.92))


def island():
    """The long strip between the taxiway and the apron: low walls of white stone that run like waves, light under them, grass between."""
    if K.LOD == 2: return
    for k, (ph, a, x0) in enumerate(((0.0, 2.6, 88.3), (1.1, 2.2, 90.6))):
        P = [(x0 + a * math.sin(z / 19.0 + ph) * (1 - (z / 128.0) ** 2), z) for z in [-122 + 4 * i for i in range(62)]]
        for a_, b_ in zip(P, P[1:]):
            m = lerp2(a_, b_, 0.5); d = norm((b_[1] - a_[1], 0.0, -(b_[0] - a_[0]))); w = 0.22
            q = lambda p, s, y: (p[0] + d[0] * s * w, y, p[1] + d[2] * s * w); top = lambda z: 0.24 + 0.16 * math.sin(z / 11.0 + 2 * k)
            for s in (1, -1): poly('skin', [q(a_, s, GROUND - 0.3), q(b_, s, GROUND - 0.3), q(b_, s, top(b_[1])), q(a_, s, top(a_[1]))], mul(d, s))
            poly('skin', [q(a_, 1, top(a_[1])), q(b_, 1, top(b_[1])), q(b_, -1, top(b_[1])), q(a_, -1, top(a_[1]))], (0, 1, 0))
            if K.LOD == 0: s = 1 if k else -1; poly('neon_c' if k else 'neon_w', [q(a_, s * 1.03, top(a_[1]) - 0.07), q(b_, s * 1.03, top(b_[1]) - 0.07), q(b_, s * 1.03, top(b_[1]) - 0.03), q(a_, s * 1.03, top(a_[1]) - 0.03)], mul(d, s)); solid((min(a_[0], b_[0]) - w, 0, a_[1]), (max(a_[0], b_[0]) + w, 0.35, b_[1]))


def ground():
    paving(); marks(); lights(); island()
    for z in (-124.0, -62.0, 0.0, 62.0, 124.0): mast(88.5, z)
    stands(); signs(); windsock(-46.0, 610.0); windsock(-46.0, -560.0); localizer()
    if K.LOD == 0:
        for x0, z0, x1, z1 in rows(): K.P.col.append('pad %.2f %.2f %.2f %.2f 0 0' % (x0, z0, x1, z1)); nograss(x0, z0, x1, z1)
        nograss(30, 218, 53, 442)
        for r in ((-85, -905, -30.5, 905), (30.5, -905, 57.5, 803), (82.5, -160, 96.5, 160), (82.5, 172, 150, 803), (82.5, -905, 186, -215)): K.P.col.append('mown %.1f %.1f %.1f %.1f' % r)      # the strip beside the paving is kept short


# ------------------------------------------------------------------------------------------------ its files
def places():
    X, Y, Z = AT; r = lambda q, m=0.0: '  shape rect %.1f %.1f %.1f %.1f\n' % (X + q[0] - m, Z + q[1] - m, X + q[2] + m, Z + q[3] + m); os.makedirs(OUT, exist_ok=True)
    s = '# The airfield of Neo City: its ground (tools/planet/neo_airport.py; what these lines are: src/engine/world_places.h).\n'
    s += '# Level with the paving but a hand, the land round it brought there over a hundred metres; then lower again under the paving, so that nothing of it shows through.\n'
    s += 'place %s\n' % ID + r((-75, -970, 100, 970)) + r((60, -190, 420, 330)) + '  at %.0f %.3f %.0f\n  clear rocks 12\n  clear props 10\n  clear trees 30\n  ground flat %.3f blend 110\n  order -1\n  woods 30 150 south 460 north 440\n' % (X, Y, Z, Y + GROUND)
    open(os.path.join(OUT, ID + '.places'), 'w', newline='\n').write(s)
    # (a hosted place has one block of ground: what lies lower under the paving is a second place, laid after this one)
    bed = ID + '-bed'; o = os.path.join(neo.ROOT, 'assets', 'sectors', bed); os.makedirs(o, exist_ok=True)
    open(os.path.join(o, bed + '.places'), 'w', newline='\n').write('# Under the paving of Neo City\'s airfield the land lies lower, so that nothing of it shows through (tools/planet/neo_airport.py).\nplace %s\n' % bed + ''.join(r(q, 0.5) for q in rows()) + '  at %.0f %.3f %.0f\n  ground sink %.2f feather -1.3 -0.1\n  order 2\n' % (X, Y, Z, SINK))
    if not os.path.exists(os.path.join(o, 'place.pkg')): open(os.path.join(o, 'place.pkg'), 'w', newline='\n').write('# Only ground: neo-airfield has the rest (tools/planet/neo_airport.py).\nvibe-place 2\nid %s\nversion 1\nplaces %s.places\nlevel near\n' % (bed, bed))
    print('places     %d boxes of paving' % len(rows()))


MATERIALS = '''material tar             38 0.74 0.74 0.76 tile 4.0
material tar_t           38 0.80 0.80 0.81 tile 4.0
material tar_b           38 1.05 1.04 1.02 tile 4.0
material conc            24 0.98 0.965 0.94 tile 5.0
material conc_b          24 1.04 1.025 1.00 tile 5.0
material conc_c          24 0.92 0.91 0.885 tile 5.0
material joint           -1 0.085 0.082 0.078 near 110
material grate           -2 0.10 0.10 0.105 near 90
material mark            -1 0.80 0.80 0.78
material mark_s          -1 0.78 0.77 0.73
material mark_y          -1 0.82 0.56 0.05
material skin            -6 0.86 0.86 0.85
material rubber          -1 0.030 0.030 0.032
material sign_y          -1 0.95 0.62 0.03 glow 0.55 0.33 0.02 night lamp 0.35 1
material sign_r          -1 0.70 0.03 0.03 glow 0.42 0.015 0.012 night lamp 0.35 1
material ink             -1 0.012 0.012 0.014
material ink_w           -1 0.92 0.93 0.95 glow 0.50 0.52 0.56 night lamp 0.35 1
material lens_w          -1 1.0 0.94 0.82 glow 3.0 2.8 2.4 night lamp 0.15 1 point 0.2
material lens_g          -1 0.06 0.90 0.30 glow 0.10 2.8 0.70 night lamp 0.15 1 point 0.2
material lens_r          -1 0.95 0.06 0.03 glow 3.2 0.14 0.05 night lamp 0.15 1 point 0.2
material lens_b          -1 0.05 0.20 0.95 glow 0.10 0.50 3.4 night lamp 0.15 1 point 0.2
material lens_y          -1 1.0 0.62 0.08 glow 3.0 1.7 0.20 night lamp 0.15 1 point 0.2'''


def package():
    import re
    have = {l.split()[1]: l.rstrip('\n') for l in open(os.path.join(neo.plan.OUT, 'place.pkg')) if l.startswith('material ')}; have.update({l.split()[1]: l for l in MATERIALS.split('\n')}); f = os.path.join(OUT, 'place.pkg'); old = open(f).read() if os.path.exists(f) else ''
    v = re.search(r'^version (\d+)', old, re.M); used = {l.split()[1].split('.', 1)[1] for l in open(os.path.join(OUT, 'ground.mesh')) if l.startswith('mesh ')}; lost = [m for m in used if m not in have]
    if lost: sys.exit('neo_airport.py: no material for ' + ' '.join(lost))
    s = '# THE AIRFIELD OF NEO CITY (tools/planet/neo_airport.py; docs/systems/charter.md): runway 36 / 18, its taxiways, the apron with three stands. The aircraft: src/npc/charter.h.\n'
    s += 'vibe-place 2\nid %s\nversion %s\ncity neo\nplaces %s.places\nbox plot -30 -910 186 910 top 20\nslab\nroomlights 550 700\npaint marks.paint\n\nstream ground ground.mesh read 7000 free 8000\ncol ground.col\n' % (ID, v.group(1) if v else '1', ID)
    s += 'level near in 420 out 480 draw ground:s\nlevel plain in 3200 out 3500 draw ground:l1\nlevel far draw ground:l2\n\n' + '\n'.join(l for n, l in have.items() if n in used) + '\n'
    open(f, 'w', newline='\n').write(s); print('package    %d materials' % len(used))


def make():
    PAINT.clear(); LAMPS.clear(); os.makedirs(OUT, exist_ok=True); mk.make('ground', ground, OUT)
    open(os.path.join(OUT, 'ground.col'), 'a', newline='\n').write('# its lights (places/charter_field.cpp): rwy_light x y z colour, the way it shines (-1: all round), strength\n' + '\n'.join(LAMPS) + '\n')
    open(os.path.join(OUT, 'marks.paint'), 'w', newline='\n').write('vibe-paint 1\n# (made by tools/planet/neo_airport.py; what these lines are: src/engine/paint.h)\n' + '\n'.join(PAINT) + '\n'); print('marks      %d lines of paint, %d lamps' % (len(PAINT), len(LAMPS)))


# ------------------------------------------------------------------------------------------------ the fork: where its road leaves the one between Neo City and Brook Farm
FORK, FORK_AT = 'neo-fork', (-22150.0, 48.62, 82.0)           # (the middle of that road is at x -22111 there, 48.6 m high, going 172 degrees)
def totem():
    """What says where it goes: a white blade as high as a house, dark on both its faces, an aircraft and the way there in light."""
    H, W, D = 7.6, 1.5, 0.22; x, z = 26.5, -14.0; a = math.radians(-8)
    with move(x, 0.0, z, math.degrees(a)):
        n = (24, 8, 3)[K.LOD]; L = lambda t: -W / 2 - 0.42 * math.sin(math.pi * t) ** 2; R = lambda t: W / 2 + 0.55 * t * t
        for i in range(n):
            t0, t1 = i / n, (i + 1) / n; y0, y1 = -1.2 + (H + 1.2) * t0, -1.2 + (H + 1.2) * t1
            for s in (1, -1): poly('skin', [(L(t0), y0, s * D), (R(t0), y0, s * D), (R(t1), y1, s * D), (L(t1), y1, s * D)], (0, 0, s))
            poly('skin', [(L(t0), y0, -D), (L(t0), y0, D), (L(t1), y1, D), (L(t1), y1, -D)], (-1, 0, 0)); poly('skin', [(R(t0), y0, -D), (R(t0), y0, D), (R(t1), y1, D), (R(t1), y1, -D)], (1, 0, 0))
            if K.LOD < 2 and y0 > 0.2: poly('neon_c', [(R(t0) + 0.01, y0, -0.05), (R(t0) + 0.01, y0, 0.05), (R(t1) + 0.01, y1, 0.05), (R(t1) + 0.01, y1, -0.05)], (1, 0, 0))
        poly('skin', [(L(1), H, -D), (R(1), H, -D), (R(1), H, D), (L(1), H, D)], (0, 1, 0))
        if K.LOD < 2:
            PLANE = [(0, 1.0), (0.09, 0.8), (0.10, 0.48), (0.95, -0.02), (0.95, -0.2), (0.10, 0.02), (0.07, -0.52), (0.36, -0.76), (0.36, -0.9), (0, -0.8)]
            for s in (1, -1):                                 # (s 1: read by who comes from the south, going north; its arrow then points left, to the west)
                q = lambda u, y: (u * s, y, s * (D + 0.012)); poly('black', [q(-0.72, 2.5), q(0.72, 2.5), q(0.98, 7.0), q(-0.98, 7.0)], (0, 0, s)); e = lambda u, y: (u * s, y, s * (D + 0.022)); w = -s      # w: toward the west, as it is read
                for m in (1, -1):
                    for i in range(1, len(PLANE) - 1): poly('ink_w', [e(m * PLANE[k][0] * 0.62, 5.95 + PLANE[k][1] * 0.62) for k in (0, i, i + 1)] if i != 2 else [e(m * PLANE[k][0] * 0.62, 5.95 + PLANE[k][1] * 0.62) for k in (0, 2, 3)], (0, 0, s))
                hall.text('ink_w', 'AIRPORT', e(0.0, 4.55), (s, 0, 0), 0.30, 0.5); hall.text('sign_y', 'NEO CITY', e(0.0, 4.10), (s, 0, 0), 0.20, 0.5)
                A = [(w * 0.62, 3.30), (w * 0.18, 3.62), (w * 0.18, 3.40), (-w * 0.55, 3.40), (-w * 0.55, 3.20), (w * 0.18, 3.20), (w * 0.18, 2.98)]
                poly('ink_w', [e(*A[0]), e(*A[1]), e(*A[6])], (0, 0, s)); poly('ink_w', [e(*A[2]), e(*A[3]), e(*A[4]), e(*A[5])], (0, 0, s))
    if K.LOD == 0:
        solid((x - 1.2, 0, z - 0.45), (x + 1.4, H, z + 0.45))
        with move(x + 0.1, 0, z): neon.revolve('band_l', ((2.3, -0.5), (2.25, 0.16), (2.0, 0.2), (0.01, 0.2)), 40); solid((-1.8, -0.4, -1.8), (1.8, 0.2, 1.8))
        for s in (1, -1): lib.up_light((x, 0.4, z + s * 1.7), (0.0, 1.0, -0.22 * s), 1.6, 20, 44, 12)


def fork():
    import re
    out = os.path.join(neo.ROOT, 'assets', 'sectors', FORK); os.makedirs(out, exist_ok=True); X, Y, Z = FORK_AT; mk.make('ground', totem, out); w = lambda n, t: open(os.path.join(out, n), 'w', newline='\n').write(t)
    w(FORK + '.roads', '# The first metres of the road to Neo City\'s airport (tools/planet/neo_airport.py fork).\nmeets ../highmill-brook-farm/2\n\nroad stub\n  via  38.6 -1.0  30.0 -0.6  20.0 0.0  8.0 0.6  -8.0 1.6  -24.0 3.4  -34.0 4.8\n  width 8\n  marks both\n  wear none\n')
    f = os.path.join(out, 'place.pkg'); old = open(f).read() if os.path.exists(f) else ''; g = os.path.join(out, FORK + '.places'); was = open(g).read() if os.path.exists(g) else ''
    keep = lambda s: s[s.find('# --- the roads'):s.index('\n', s.index('# --- to here')) + 1] if '# --- the roads' in s else ''
    w(FORK + '.places', '# Where the road to Neo City\'s airport leaves the one to Brook Farm (tools/planet/neo_airport.py fork).\nplace %s\n  shape rect %.0f %.0f %.0f %.0f\n  at %.0f %.3f %.0f\n  clear rocks 8\n  clear props 6\n  clear trees 9\n  ground flat %.3f blend 45 east 7\n  woods 8 50\n%s' % (FORK, X - 34, Z - 22, X + 28, Z + 18, X, Y, Z, Y - 0.25, keep(was)))
    have = {l.split()[1]: l.rstrip('\n') for l in open(os.path.join(neo.plan.OUT, 'place.pkg')) if l.startswith('material ')}; have.update({l.split()[1]: l for l in MATERIALS.split('\n')}); used = {l.split()[1].split('.', 1)[1] for l in open(os.path.join(out, 'ground.mesh')) if l.startswith('mesh ')}; v = re.search(r'^version (\d+)', old, re.M); r = keep(old)
    w('place.pkg', '# THE FORK TO THE AIRPORT (tools/planet/neo_airport.py fork; docs/systems/charter.md).\nvibe-place 2\nid %s\nversion %s\nplaces %s.places\n%sbox plot -34 -22 40 18 top 8\nroads %s.roads\n\nstream ground ground.mesh read 1800 free 2200\ncol ground.col\n%s' % (FORK, v.group(1) if v else '1', FORK, ''.join(re.findall(r'^heights .*\n', old, re.M)), FORK, r)
      + 'level near in 260 out 300 draw ground:s%s\nlevel plain in 900 out 1000 draw ground:l1%s\nlevel far draw ground:l2%s\n\n' % ((' roads:s', ' roads:s', ' roads:l2') if r else ('', '', '')) + '\n'.join(l for n, l in have.items() if n in used) + '\n')


if __name__ == '__main__':
    steps = {'places': places, 'ground': make, 'package': package, 'fork': fork}
    for w in sys.argv[1:] or ['places', 'ground', 'package', 'fork']: steps[w]() if w in steps else sys.exit('neo_airport.py [places | ground | package | fork]')

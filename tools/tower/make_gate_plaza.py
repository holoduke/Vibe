# THE HOTEL'S GATE PLAZA (2026-12-27): run in Blender -
#   blender -b --python tools/tower/make_gate_plaza.py
# Writes levels/city/places/tower_gate/plaza.mesh, plaza.col and plaza.blend: the paving between the end of the road from the south
# highway and the car park, four lanes in and four out, each to a gate of its own; islands with a ticket pillar a lane, a glass
# booth in the middle and one on each side; one roof over all of it, a lit sign above every lane; kerbs, footways, hedges.
# The booms are the game's (vk_engine/places/gates.cpp, levels/city/signal/boom.mesh), the paint is too (engine/gate_paint.h).
# Every measure the traffic needs is READ FROM src/engine/gate_junction.h: change it there, then run this and the road bake.
# X east, Y north, Z up, from the tower's place (home.places `tower`). Then: vibe_placepack levels/city/places/tower_gate --far 800
import bpy, math, os, re

_here = os.path.dirname(os.path.abspath(__file__))
_root = os.path.dirname(os.path.dirname(_here))
_sig = open(os.path.join(_root, 'tools', 'signal', 'make_signal.py'), encoding='utf-8').read()
exec(_sig[:_sig.index('\n# The heads: (x, z')].replace("'levels', 'city', 'signal'", "'levels', 'city', 'places', 'tower_gate'"))      # (tri, quad, box, rbox, cyl, write, to_blend)
G.clear()

_h = open(os.path.join(_root, 'src', 'engine', 'gate_junction.h'), encoding='utf-8').read()
def num(name):
    m = re.search(r'\b' + name + r' = ([-0-9.]+)f?[,;]', _h)
    if not m: raise SystemExit('gate_junction.h: no ' + name)
    return float(m.group(1))
SLAB_E, PLAZA_E, GATE_IN, GATE_OUT = num('kSlabE'), num('kPlazaE'), num('kGateIn'), num('kGateOut')
GATES, LANE0, PITCH, HALF_L, HINGE = int(num('kGates')), num('kLane0'), num('kLanePitch'), num('kLaneHalf'), num('kHinge')
FAN_W, FAN_OUT_W, ROAD_HALF = num('kFanW'), num('kFanOutW'), 5.5 * num('kRoadK') + num('kWiden')
CAMBER, CAMBER_OUT = num('kCamber'), num('kCamberOut')
HALF = LANE0 + PITCH * (GATES - 1) + HALF_L
lane_y = lambda g: LANE0 + PITCH * g

TOP, DEEP = 0.06, -0.62           # the car park's own level (make_tower.py ASPH)
KERB = 0.14
OPEN = HALF + 2.0                 # the car park's kerb is open this far either side (make_tower.py GATE_HALF)
ASPH, PAVE, STONE, FRAME, BRASS, WOOD, LAMP = 'g_asphalt', 'g_paver', 'g_t_stone', 'g_t_frame', 'g_t_brass', 'g_wood', 'g_lamp'
COL, LIGHTS, PADS, GREEN = [], [], [], []      # (GREEN: what the game plants - src/engine/garden.h)


def col(lo, hi): COL.append((tuple(min(a, b) for a, b in zip(lo, hi)), tuple(max(a, b) for a, b in zip(lo, hi))))


def smooth(t):
    t = max(0.0, min(1.0, t)); return t * t * (3.0 - 2.0 * t)


def top(x, y):
    """The paving's level: the road's camber runs out over the plaza's first metres (gate_junction.h fall)."""
    return TOP - CAMBER * min(abs(y), ROAD_HALF) * smooth((x - (PLAZA_E - CAMBER_OUT)) / CAMBER_OUT)


def half(x):
    """The paving's half width: the road's at the east edge, the gates' from the fan on, a round corner on to the car park."""
    w = ROAD_HALF + (HALF - ROAD_HALF) * smooth((PLAZA_E - 1.0 - x) / (PLAZA_E - 1.0 - (FAN_OUT_W + 1.0)))
    r = OPEN - HALF
    if x < SLAB_E + r: w += r - math.sqrt(max(0.0, r * r - (SLAB_E + r - x) ** 2))
    return w


XS = [SLAB_E, SLAB_E + 0.15, SLAB_E + 0.4, SLAB_E + 0.8, SLAB_E + 1.3, SLAB_E + 2.0]
x = SLAB_E + 4.0
while x < PLAZA_E - 0.5: XS.append(x); x += 1.0 if x > PLAZA_E - CAMBER_OUT - 1.0 else 1.5 if x > FAN_OUT_W - 2.0 else 4.0
XS.append(PLAZA_E)


def edge(s, d, i):
    """The outline's point i moved d metres outward (along its own normal)."""
    a, b = XS[max(0, i - 1)], XS[min(len(XS) - 1, i + 1)]
    tx, ty = b - a, half(b) - half(a)
    l = math.hypot(tx, ty)
    if i == 0: return (XS[0], s * (half(XS[0]) + d))
    return (XS[i] - ty / l * d, s * (half(XS[i]) + tx / l * d))


def up_quad(g, a, b, c, d):
    """A quad that looks up, whichever way round it is given."""
    n = (Vector(b) - Vector(a)).cross(Vector(c) - Vector(a))
    quad(g, a, b, c, d) if n.z > 0.0 else quad(g, d, c, b, a)


def wall_quad(g, p, q, z0, z1, away):
    """An upright quad from p to q that looks along `away` (2D)."""
    a, b, c, d = (p[0], p[1], z0), (q[0], q[1], z0), (q[0], q[1], z1), (p[0], p[1], z1)
    n = (Vector(b) - Vector(a)).cross(Vector(c) - Vector(a))
    quad(g, a, b, c, d) if n.x * away[0] + n.y * away[1] > 0.0 else quad(g, d, c, b, a)


def paving():
    for i in range(len(XS) - 1):
        x0, x1, w0, w1 = XS[i], XS[i + 1], half(XS[i]), half(XS[i + 1])
        for s in (1.0, -1.0):
            for (a0, a1), (b0, b1) in (((0.0, 0.0), (min(w0, ROAD_HALF), min(w1, ROAD_HALF))), ((min(w0, ROAD_HALF), min(w1, ROAD_HALF)), (w0, w1))):
                if b0 - a0 < 1e-4 and b1 - a1 < 1e-4: continue
                up_quad(ASPH, (x0, s * a0, top(x0, a0)), (x1, s * a1, top(x1, a1)), (x1, s * b1, top(x1, b1)), (x0, s * b0, top(x0, b0)))
        w = min(w0, w1)
        if x1 <= PLAZA_E - CAMBER_OUT: PADS.append((x0, -w, x1, w, TOP, TOP)); continue
        n = 10      # (what is driven on there: level tiles, a centimetre or two from one to the next - only a level pad is solid)
        for k in range(n):
            ya, yb = -w + 2.0 * w * k / n, -w + 2.0 * w * (k + 1) / n
            z = top(0.5 * (x0 + x1), 0.5 * (ya + yb)); PADS.append((x0, ya, x1, yb, z, z))
    # (its edge dips a hand's breadth under the ground's asphalt: no slit)
    w = half(PLAZA_E)
    for s in (1.0, -1.0):
        up_quad(ASPH, (PLAZA_E, 0.0, top(PLAZA_E, 0.0)), (PLAZA_E + 0.35, 0.0, top(PLAZA_E, 0.0) - 0.03), (PLAZA_E + 0.35, s * w, top(PLAZA_E, w) - 0.03), (PLAZA_E, s * w, top(PLAZA_E, w)))
    wall_quad(ASPH, (PLAZA_E + 0.35, -w), (PLAZA_E + 0.35, w), DEEP, top(PLAZA_E, w) - 0.03, (1.0, 0.0))
    # the kerb, the footway beside it (level with its top), and a low hedge behind that
    foot = 2.2
    for s in (1.0, -1.0):
        for i in range(len(XS) - 1):
            k0, k1 = edge(s, 0.0, i), edge(s, 0.0, i + 1)
            m0, m1 = edge(s, 0.28, i), edge(s, 0.28, i + 1)
            f0, f1 = edge(s, 0.28 + foot, i), edge(s, 0.28 + foot, i + 1)
            z0, z1 = top(XS[i], half(XS[i])) + KERB, top(XS[i + 1], half(XS[i + 1])) + KERB
            z = min(z0, z1)
            wall_quad4('g_kerb', (*k0, z0 - KERB - 0.02), (*k1, z1 - KERB - 0.02), (*k1, z1), (*k0, z0), (0.0, -s, 0.0))
            up_quad('g_kerb', (*k0, z0), (*k1, z1), (*m1, z1), (*m0, z0))
            up_quad(PAVE, (*m0, z0), (*m1, z1), (*f1, z1), (*f0, z0))
            wall_quad4(PAVE, (*f0, DEEP), (*f1, DEEP), (*f1, z1), (*f0, z0), (0.0, s, 0.0))
            y0, y1 = sorted((k0[1], f1[1])) if s > 0 else sorted((f1[1], k0[1]))
            lo, hi = min(abs(k0[1]), abs(k1[1])), max(abs(f0[1]), abs(f1[1]))
            if XS[i + 1] - XS[i] > 0.6: col((XS[i], s * max(abs(k0[1]), abs(k1[1])), DEEP), (XS[i + 1], s * hi, z))
        wall_quad(PAVE, edge(s, 0.0, 0), edge(s, 0.28 + foot, 0), DEEP, TOP + KERB, (-1.0, 0.0))
        # on to the road's own footway (engine/road_walk.h: it stops 1 - 2 m before the road's end, its top 2 cm lower)
        n = len(XS) - 1
        xe, z = PLAZA_E + 2.3, top(PLAZA_E, half(PLAZA_E)) + KERB
        a, b, c = edge(s, 0.0, n), edge(s, 0.28, n), edge(s, 0.28 + foot, n)
        ya, yb, yc = s * (ROAD_HALF - 0.20), s * (ROAD_HALF + 0.08), s * (ROAD_HALF - 0.20 + 2.02)      # (the road's own footway: kKerbIn, home.signs `walk 2.0`)
        wall_quad('g_kerb', a, (xe, ya), DEEP, z, (0.0, -s))
        up_quad('g_kerb', (*a, z), (xe, ya, z), (xe, yb, z), (*b, z))
        up_quad(PAVE, (*b, z), (xe, yb, z), (xe, yc, z), (*c, z))
        wall_quad(PAVE, c, (xe, yc), DEEP, z, (0.0, s))
        wall_quad(PAVE, (xe, ya), (xe, yc), DEEP, z, (1.0, 0.0))
        col((PLAZA_E, a[1], DEEP), (xe, yc, z))


def rail_and_hedge():
    """Outside the footways: stone troughs with a brass line, a clipped hedge in each and a small tree in every other one."""
    for s in (1.0, -1.0):
        x = SLAB_E + 1.0
        n = 0
        while x < PLAZA_E - 7.0:
            x1 = x + 5.4
            y0 = max(half(x), half(x1)) + 2.95
            y2, h = y0 + 1.5, 0.62
            for lo, hi in (((x, y0), (x1, y0 + 0.14)), ((x, y2 - 0.14), (x1, y2)), ((x, y0 + 0.14), (x + 0.14, y2 - 0.14)), ((x1 - 0.14, y0 + 0.14), (x1, y2 - 0.14))):
                rbox(STONE, (lo[0], s * lo[1], DEEP), (hi[0], s * hi[1], h), 0.02, 2)
            up_quad('o_soil', (x + 0.13, s * (y0 + 0.13), h - 0.07), (x1 - 0.13, s * (y0 + 0.13), h - 0.07), (x1 - 0.13, s * (y2 - 0.13), h - 0.07), (x + 0.13, s * (y2 - 0.13), h - 0.07))
            box(BRASS, (x + 0.04, s * (y0 - 0.012), h - 0.16), (x1 - 0.04, s * (y0 + 0.02), h - 0.125))
            col((x, s * y0, DEEP), (x1, s * y2, h))
            GREEN.append('planter %.3f %.3f %.3f %.3f %.3f out hedge' % (x + 0.14, min(-s * (y0 + 0.14), -s * (y0 + 0.86)), x1 - 0.14, max(-s * (y0 + 0.14), -s * (y0 + 0.86)), h - 0.07))
            if n % 2 == 0: GREEN.append('plant tree %.3f %.3f %.3f %.2f out' % (0.5 * (x + x1), h - 0.07, -s * (y0 + 1.12), 3.6 + 0.25 * (n % 3)))
            x = x1 + 0.35; n += 1


def island(x0, x1, y0, y1, planted=None):
    """A kerbed island, its two ends round."""
    r, z = 0.5 * (y1 - y0), TOP + KERB + 0.04
    r = min(r, 1.2)
    P = []
    for cx, cy, a0 in ((x1 - r, y1 - r, 0.0), (x0 + r, y1 - r, 90.0), (x0 + r, y0 + r, 180.0), (x1 - r, y0 + r, 270.0)):
        for k in range(6):
            a = math.radians(a0 + 90.0 * k / 5.0); P.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    c = (0.5 * (x0 + x1), 0.5 * (y0 + y1))
    inner = [(p[0] + (c[0] - p[0]) * 0.0 + (-0.16 if p[0] > c[0] else 0.16), p[1] + (-0.16 if p[1] > c[1] else 0.16)) for p in P]
    for i in range(len(P)):
        a, b, ia, ib = P[i], P[(i + 1) % len(P)], inner[i], inner[(i + 1) % len(P)]
        if math.hypot(a[0] - b[0], a[1] - b[1]) < 1e-4: continue
        m = (0.5 * (a[0] + b[0]) - c[0], 0.5 * (a[1] + b[1]) - c[1])
        nrm = (b[1] - a[1], a[0] - b[0])
        wall_quad('g_kerb', a, b, TOP - 0.02, z, nrm if nrm[0] * m[0] + nrm[1] * m[1] > 0 else (-nrm[0], -nrm[1]))
        up_quad('g_kerb', (*a, z), (*b, z), (*ib, z), (*ia, z))
        t = (Vector((*ia, z)), Vector((*ib, z)), Vector((*c, z)))
        tri(PAVE, *t) if (t[1] - t[0]).cross(t[2] - t[0]).z > 0 else tri(PAVE, t[1], t[0], t[2])
    col((x0 + 0.25 * r, y0, DEEP), (x1 - 0.25 * r, y1, z))
    return z


def bollard(x, y, z):
    cyl(FRAME, (x, y, z), (x, y, z + 0.92), 0.085, 12)
    cyl(LAMP, (x, y, z + 0.78), (x, y, z + 0.84), 0.089, 12, caps=False)
    cyl('g_yellow', (x, y, z + 0.40), (x, y, z + 0.56), 0.088, 12, caps=False)
    col((x - 0.1, y - 0.1, 0.0), (x + 0.1, y + 0.1, z + 0.92))


def pillar(x, y, z, side, along):
    """A ticket pillar: a slim stone-and-bronze column, its screen turned to the driver. side: +1 the driver is north of it;
    along: the way the traffic drives (+1 east)."""
    rbox(FRAME, (x - 0.24, y - 0.17, z), (x + 0.24, y + 0.17, z + 1.36), 0.035)
    box(BRASS, (x - 0.25, y - 0.18, z + 1.36), (x + 0.25, y + 0.18, z + 1.385))
    f = y + side * 0.172
    box('g_black', (x - 0.17, f, z + 0.92), (x + 0.17, f + side * 0.008, z + 1.26))
    box('screen', (x - 0.14, f + side * 0.008, z + 1.00), (x + 0.14, f + side * 0.012, z + 1.22))
    box('g_metal', (x - 0.09, f, z + 0.72), (x + 0.09, f + side * 0.014, z + 0.80))          # (the slot)
    cyl('g_sig_g', (x + 0.11, f, z + 0.86), (x + 0.11, f + side * 0.02, z + 0.86), 0.022, 10)
    col((x - 0.24, y - 0.17, 0.0), (x + 0.24, y + 0.17, z + 1.38))


def boom_post(x, y, z, s):
    """The housing the game hangs a boom on: its hinge is at (x, y, 0.95 over the paving)."""
    rbox(FRAME, (x - 0.19, y - s * 0.34, z), (x + 0.19, y - s * 0.10, TOP + 1.10), 0.03)
    box('g_yellow', (x - 0.195, y - s * 0.345, TOP + 0.62), (x + 0.195, y - s * 0.095, TOP + 0.70))
    cyl('g_metal', (x, y - s * 0.12, TOP + 0.95), (x, y + s * 0.02, TOP + 0.95), 0.06, 12)
    col((x - 0.19, y - s * 0.34, 0.0), (x + 0.19, y - s * 0.10, TOP + 1.10))


def booth(x0, x1, y0, y1, z, desk):
    """A glass booth: a stone plinth, bronze posts, glass from hip height, a thin roof with a lit edge."""
    rbox(STONE, (x0, y0, z - 0.02), (x1, y1, z + 0.86), 0.02)
    box(BRASS, (x0 - 0.01, y0 - 0.01, z + 0.86), (x1 + 0.01, y1 + 0.01, z + 0.89))
    t, zt = 0.055, z + 2.42
    xs = [x0] + ([0.5 * (x0 + x1) - 0.5 * t] if x1 - x0 > 2.4 else []) + [x1 - t]
    for px in xs:
        for py in (y0, y1 - t): box(FRAME, (px, py, z + 0.89), (px + t, py + t, zt))
    e = 0.5 * t
    for (a, b) in (((x0 + e, y0 + e), (x1 - e, y0 + e)), ((x1 - e, y0 + e), (x1 - e, y1 - e)), ((x1 - e, y1 - e), (x0 + e, y1 - e)), ((x0 + e, y1 - e), (x0 + e, y0 + e))):
        quad2('o_glass', (*a, z + 0.89), (*b, z + 0.89), (*b, zt), (*a, zt))
    rbox('g_roof', (x0 - 0.16, y0 - 0.12, zt), (x1 + 0.16, y1 + 0.12, zt + 0.12), 0.03)
    box(LAMP, (x0 + 0.25, 0.5 * (y0 + y1) - 0.06, zt - 0.025), (x1 - 0.25, 0.5 * (y0 + y1) + 0.06, zt - 0.005))
    # inside: a desk with two screens, a chair's back
    if desk:
        ym = 0.5 * (y0 + y1)
        box(WOOD, (x0 + 0.5, ym - 0.42, z + 0.86), (x1 - 0.5, ym + 0.42, z + 0.93))
        for px, sy in ((x0 + 1.0, 1), (x1 - 1.0, -1)):
            box('g_black', (px - 0.22, ym + sy * 0.18, z + 1.00), (px + 0.22, ym + sy * 0.21, z + 1.28))
            box('screen', (px - 0.20, ym + sy * 0.175, z + 1.02), (px + 0.20, ym + sy * 0.18, z + 1.26))
    col((x0, y0, 0.0), (x1, y1, zt + 0.12))


# ---- the roof: a thin wing over all the lanes, a little higher at its ends; wood below, bronze edge, a line of light under it
ROOF_X = (min(GATE_IN, GATE_OUT) - 3.4, max(GATE_IN, GATE_OUT) + 3.6)
ROOF_Y = HALF + 2.6
def roof_z(y): return TOP + 5.25 + 0.95 * (abs(y) / ROOF_Y) ** 2.2
ROOF_T = 0.42


def roof():
    x0, x1 = ROOF_X
    n = 28
    Y = [-ROOF_Y + 2.0 * ROOF_Y * i / n for i in range(n + 1)]
    inset = 0.9                                         # (the roof thins to its edge: the underside slopes up to a slim fascia)
    for i in range(n):
        a, b = Y[i], Y[i + 1]; za, zb = roof_z(a), roof_z(b); ta, tb = za + ROOF_T, zb + ROOF_T
        fa, fb = ta - 0.16, tb - 0.16
        up_quad('g_roof', (x0, a, ta), (x1, a, ta), (x1, b, tb), (x0, b, tb))
        for (xe, xi, w) in ((x0, x0 + inset, -1.0), (x1, x1 - inset, 1.0)):
            wall_quad4(FRAME, (xe, a, fa), (xe, b, fb), (xe, b, tb), (xe, a, ta), (w, 0.0, 0.0))
            wall_quad4('g_white', (xe, a, fa), (xe, b, fb), (xi, b, zb), (xi, a, za), (0.0, 0.0, -1.0))
        wall_quad4(WOOD, (x0 + inset, a, za), (x0 + inset, b, zb), (x1 - inset, b, zb), (x1 - inset, a, za), (0.0, 0.0, -1.0))
        # (a line of light along each long side of the soffit)
        for xl in (x0 + inset + 0.35, x1 - inset - 0.35):
            wall_quad4(LAMP, (xl - 0.05, a, za - 0.012), (xl - 0.05, b, zb - 0.012), (xl + 0.05, b, zb - 0.012), (xl + 0.05, a, za - 0.012), (0.0, 0.0, -1.0))
    for s in (1.0, -1.0):
        y = s * ROOF_Y; z = roof_z(y)
        wall_quad4(FRAME, (x0, y, z + ROOF_T - 0.16), (x1, y, z + ROOF_T - 0.16), (x1, y, z + ROOF_T), (x0, y, z + ROOF_T), (0.0, s, 0.0))
        wall_quad4(FRAME, (x0, y, z + ROOF_T - 0.16), (x1, y, z + ROOF_T - 0.16), (x1 - inset, y, z), (x0 + inset, y, z), (0.0, s, 0.0))
    # its columns: pairs that lean apart a little, on the islands and outside the last lanes
    mid_y = 0.5 * (lane_y(1) + lane_y(2))
    for y in (0.0, mid_y, -mid_y, HALF + 1.25, -HALF - 1.25):
        for x in (x0 + 2.1, x1 - 2.1):
            zt = roof_z(y) + 0.02
            cyl(FRAME, (x, y, TOP + 0.1), (x, y, zt), 0.13, 16, caps=False)
            cyl(BRASS, (x, y, TOP + 0.16), (x, y, TOP + 0.24), 0.137, 16, caps=False)
            cyl(BRASS, (x, y, zt - 0.10), (x, y, zt - 0.03), 0.16, 16)
            col((x - 0.13, y - 0.13, 0.0), (x + 0.13, y + 0.13, zt))
    col((x0, -ROOF_Y, roof_z(0.0)), (x1, ROOF_Y, roof_z(ROOF_Y) + ROOF_T))
    for y in (lane_y(0) + 0.5 * PITCH, lane_y(2) + 0.5 * PITCH, -lane_y(0) - 0.5 * PITCH, -lane_y(2) - 0.5 * PITCH): LIGHTS.append((0.5 * (x0 + x1), y, roof_z(y) - 0.25))


def wall_quad4(g, a, b, c, d, away):
    n = (Vector(b) - Vector(a)).cross(Vector(c) - Vector(a))
    quad(g, a, b, c, d) if n.dot(Vector(away)) > 0.0 else quad(g, d, c, b, a)


def text(g, body, size, x, y, z, east, depth=0.03):
    """Upright letters that look east or west; Blender's own font."""
    cu = bpy.data.curves.new('t', 'FONT')
    cu.body = body; cu.size = size; cu.extrude = depth; cu.align_x = 'CENTER'; cu.resolution_u = 3; cu.space_character = 1.15
    ob = bpy.data.objects.new('t', cu); bpy.context.scene.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get())); me.calc_loop_triangles()
    s = 1.0 if east else -1.0
    W = lambda q: (x + s * q.z, y + s * q.x, z + q.y)
    for t in me.loop_triangles: tri(g, *[W(me.vertices[i].co) for i in t.vertices])
    bpy.data.objects.remove(ob)


def arrow_sign(x, y, z, east, kind):
    """A lit sign over a lane: a dark panel, on it a green arrow down (in), or left / right (out: to the north, to the south)."""
    s = 1.0 if east else -1.0
    box('g_black', (x - 0.05, y - 0.62, z - 0.36), (x + 0.05, y + 0.62, z + 0.36))
    for a in (-0.4, 0.4): cyl(FRAME, (x, y + a, z + 0.36), (x, y + a, roof_z(y) + 0.02), 0.022, 8, caps=False)
    f = x + s * 0.056
    def poly(P):
        for i in range(1, len(P) - 1):
            a, b, c = [(f, y + s * p[0], z + p[1]) for p in (P[0], P[i], P[i + 1])]
            n = (Vector(b) - Vector(a)).cross(Vector(c) - Vector(a))
            tri('g_sig_g', a, b, c) if n.x * s > 0 else tri('g_sig_g', a, c, b)
    turn = {'down': 0, 'left': 1, 'right': 2}[kind]
    def T(p): return p if turn == 0 else ((p[1], -p[0]) if turn == 1 else (-p[1], p[0]))
    poly([T(p) for p in ((-0.055, 0.25), (0.055, 0.25), (0.055, -0.02), (-0.055, -0.02))])
    poly([T(p) for p in ((-0.19, 0.0), (0.19, 0.0), (0.0, -0.25))])


def lamp_mast(x, y, s):
    cyl(FRAME, (x, y, 0.1), (x, y, 7.6), 0.075, 12)
    box(FRAME, (x - 0.07, y, 7.48), (x + 0.07, y - s * 1.7, 7.56))
    box(LAMP, (x - 0.06, y - s * 0.6, 7.455), (x + 0.06, y - s * 1.65, 7.48))
    col((x - 0.1, y - 0.1, 0.0), (x + 0.1, y + 0.1, 3.0)); LIGHTS.append((x, y - s * 1.2, 7.2))


def gates():
    I0 = SLAB_E + 4.6                                    # (west of it the lanes turn off the car park's aisle)
    # the middle island: the big booth between the first lanes, planting before and behind it
    zc = island(I0 + 1.2, FAN_OUT_W + 0.6, -LANE0 + HALF_L, LANE0 - HALF_L)
    booth(GATE_IN + 1.0, GATE_OUT - 1.6, -0.95, 0.95, zc, True)
    # (its planted point toward the road: the two inner lanes run together there)
    px0, px1 = FAN_OUT_W + 0.9, FAN_OUT_W + 8.4
    n = 7
    zp = TOP + KERB + 0.04
    prof = [(px0 + (px1 - px0) * i / n, max(0.22, (LANE0 - HALF_L) * (1.0 - (i / n) ** 1.25) * 0.98)) for i in range(n + 1)]
    for (xa, wa), (xb, wb) in zip(prof, prof[1:]):
        for s in (1.0, -1.0):
            wall_quad('g_kerb', (xa, s * wa), (xb, s * wb), TOP - 0.02, zp, (0.0, s))
            up_quad('g_kerb', (xa, s * wa, zp), (xb, s * wb, zp), (xb, s * max(0.05, wb - 0.16), zp), (xa, s * max(0.05, wa - 0.16), zp))
        up_quad('o_soil', (xa, -max(0.05, wa - 0.16), zp), (xb, -max(0.05, wb - 0.16), zp), (xb, max(0.05, wb - 0.16), zp), (xa, max(0.05, wa - 0.16), zp))
        col((xa, -wb, DEEP), (xb, wb, zp))
    GREEN.append('planter %.3f %.3f %.3f %.3f %.3f out mixed' % (px0 + 0.25, -0.75, px0 + 4.6, 0.75, zp))
    wall_quad('g_kerb', (px0, -prof[0][1]), (px0, prof[0][1]), TOP - 0.02, zp, (-1.0, 0.0))
    wall_quad('g_kerb', (px1, -prof[-1][1]), (px1, prof[-1][1]), TOP - 0.02, zp, (1.0, 0.0))
    for s in (1.0, -1.0):
        inward = s > 0.0
        gx, x1 = (GATE_IN, FAN_W) if inward else (GATE_OUT, FAN_OUT_W)
        for g in range(GATES):
            y = s * lane_y(g)
            yi = y - s * (HALF_L + 0.70)                 # (the island at the driver's left: g 0 has the middle one)
            if g: z = island(I0 + (1.2 if g == 1 else 0.4), x1 - 0.2, min(yi - 0.7, yi + 0.7), max(yi - 0.7, yi + 0.7))
            else: z = zc
            hy = y - s * (HALF_L + HINGE)
            boom_post(gx, hy, z, s)
            pillar(gx + (3.0 if inward else -3.0), y - s * (HALF_L + 0.42), z, s, -s)
            nose = x1 - 0.75
            if g: bollard(nose, yi, z)
            # (a slim booth on the island between the second and the third gate)
            if g == 2: booth(*sorted((gx + (3.7 if inward else -3.7), gx + (4.9 if inward else -4.9))), yi - 0.5, yi + 0.5, z, False)
            if inward: arrow_sign(ROOF_X[1] - 0.45, y, roof_z(y) - 0.62, True, 'down')
            else: arrow_sign(ROOF_X[0] + 0.45, y, roof_z(y) - 0.62, False, 'left' if g < 2 else 'right')
    text('sign_lit', 'THE  TOWER', 0.95, ROOF_X[1] - 0.9, 0.0, roof_z(0.0) + ROOF_T + 0.02, True, 0.06)

    for s in (1.0, -1.0):
        for x in (FAN_OUT_W + 8.0,): lamp_mast(x, s * (half(x) + 2.72), s)


paving(); rail_and_hedge(); gates(); roof()
OUT = os.path.join(_root, 'levels', 'city', 'places', 'tower_gate')
n = write('plaza.mesh')
with open(os.path.join(OUT, 'plaza.col'), 'w', newline='\n') as f:
    f.write('# plaza.mesh: solids, lamps, paving - game space (x east, y up, z south) from the tower\'s place. Written by tools/tower/make_gate_plaza.py.\n')
    for lo, hi in COL: f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' % (lo[0], lo[2], -hi[1], hi[0], hi[2], -lo[1]))
    for p in LIGHTS: f.write('light %.3f %.3f %.3f\n' % (p[0], p[2], -p[1]))
    for (x0, y0, x1, y1, h0, h1) in PADS: f.write('pad %.3f %.3f %.3f %.3f %.3f %.3f\n' % (x0, -y1, x1, -y0, h0, h1))
    f.write('shelter %.3f %.3f %.3f %.3f %.3f 5\n' % (ROOF_X[0], -ROOF_Y, ROOF_X[1], ROOF_Y, roof_z(0.0) + ROOF_T))
    for g in GREEN: f.write(g + '\n')
    f.write('nograss %.3f %.3f %.3f %.3f\n' % (SLAB_E, -(OPEN + 5.0), PLAZA_E + 1.0, OPEN + 5.0))
to_blend('tower_gate')
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'plaza.blend'))
print('PLAZA', n, 'triangles', {g: len(v) // 3 for g, v in G.items()}, 'solids', len(COL), 'kerb open to', round(OPEN, 2))

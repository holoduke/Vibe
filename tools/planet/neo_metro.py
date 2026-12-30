# WHERE NEO CITY'S TRAIN IS UNDER THE GROUND (docs/systems/highmill.md "The train"): the station beneath the airport's forecourt, the two tunnels to it, the loop round which the trains turn, and
# the mouth in the terrace through which they come in from the viaduct. A place of its own: assets/sectors/neo-metro.  python tools/planet/neo_metro.py
# Everything in the airport's frame (neo_plan.py Airport): metres from its middle, x east, z south, y over its paving. The line itself is neo_line.py's (its rails lie at RY here).
#   the hall       a vault of white ribs and wood over one platform between the tracks; two ovals open in the forecourt (Airport.wells) let the day in, a stair in each; the hall's own
#                  columns that stand there go on down through them to the platform
#   people         come and go by two lifts in the middle (npc/npc_train_ride.cpp), wait, take the train; a player takes the stairs
import math, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, poly, tri, cyl, solid, move, part, norm, cross, sub
import highmill_lib as lib, highmill_plan as plan, highmill_neon as neon, highmill_street as street
import neo_plan as neo, neo_line as line, neo_airhall as hall

ID = 'neo-metro'
OUT = os.path.join(neo.ROOT, 'assets', 'sectors', ID)
AT = line.AIR                                               # the airport's middle in the city's frame
RY = -7.42; F = RY + 0.92                                   # the rails; the platform
MX, HW, HALL = -11.0, 9.05, line.HALL                       # the hall's middle, half its width, half its length
TRACKS = ((-4.4, 1), (-17.6, -1))                           # where the tracks lie; which way they go (1: south)
CEIL, SPRING, FLAT = -1.05, -4.60, 6.0                      # its ceiling; where the vault begins; half of what is level of it
STAIR = (-10.9, -6.9); FOOT, RUN, STEPS = 19.3, 0.30, 39    # a stair: from where to where across, where it begins, a tread, how many
EDGE_IN = (F - 0.0)
COLUMN = (-13.0, 22.0)                                      # the terminal's columns before its doors (neo_airhall.py COLUMNS), either side of the middle


def wells(): return [plan.spline(h, True, 4.0) for h in neo.QUARTERS['neo-airport'].wells]


def points(): return [(p[0] - AT[0], p[1] - AT[1], p[2] - AT[2]) for p in line.points()]


# ------------------------------------------------------------------------------------------------ the hall
def vault(k):
    """The hall's outline from the foot of a wall (0) up to where its ceiling is level (1): metres from the middle, height."""
    n = 16
    if k == 0: return HW, RY - 0.18
    t = 0.5 * math.pi * (k - 1) / (n - 1); return FLAT + (HW - FLAT) * math.cos(t), SPRING + (CEIL - SPRING) * math.sin(t)
VAULT = [vault(k) for k in range(17)]


def open_at(z, H):
    """How far a well reaches across at z: from x to x, or None."""
    X = []
    for a, b in zip(H, H[1:] + H[:1]):
        if (a[1] > z) != (b[1] > z): X.append(a[0] + (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]))
    return (min(X), max(X)) if len(X) > 1 else None


def the_hall():
    # its walls and vault, bay by bay: wood between white ribs
    for s in (1, -1):
        X = lambda u: MX + s * u
        n = round(2 * HALL / 3.0); d = 2 * HALL / n
        for i in range(n):
            z0, z1 = -HALL + d * i, -HALL + d * (i + 1)
            for k in range(16):
                (u0, y0), (u1, y1) = VAULT[k], VAULT[k + 1]; m = (-s * (y1 - y0), 0, 0) if k == 0 else (-s * (0.5 * (u0 + u1) - FLAT + 0.2), -(0.5 * (y0 + y1) - SPRING), 0)
                poly('wall_m' if k == 0 else 'wood_v', [(X(u0), y0, z0), (X(u0), y0, z1), (X(u1), y1, z1), (X(u1), y1, z0)], m)
        for i in range(n + 1):                              # the ribs
            z = -HALL + d * i; P = [(X(u - 0.10), y, z) for u, y in VAULT[1:]] + [(X(FLAT - 0.12), CEIL - 0.02, z)]; O = [(-s * max(0.02, (u - FLAT)), -(y - SPRING) - 0.02, 0) for u, y in VAULT[1:]] + [(0, -1, 0)]
            neon.ribbon('vault', [(X(HW - 0.10), RY, z)] + P, [(-s, 0, 0)] + O, 0.34, 0.24)
        # a long light where wall and vault meet, another where the ceiling is level, and a dark foot by the track
        for y0, y1, u, g in ((SPRING - 0.10, SPRING - 0.02, HW - 0.24, 'led_d'), (SPRING - 0.16, SPRING - 0.13, HW - 0.24, 'neon_cd')): poly(g, [(X(u), y0, -HALL), (X(u), y0, HALL), (X(u), y1, HALL), (X(u), y1, -HALL)], (-s, 0, 0))
        box('vault', (X(HW), SPRING - 0.18, -HALL), (X(HW - 0.24), SPRING, HALL))
        box('black', (X(HW), RY - 0.2, -HALL), (X(HW - 0.05), RY + 1.05, HALL)); solid((min(X(HW), X(HW + 0.4)), RY - 0.6, -HALL), (max(X(HW), X(HW + 0.4)), CEIL, HALL))
        # what it is called, in letters as high as a man, on the wall beyond each track
        right = (0, 0, s)
        for z in (-15.0, 15.0):
            box('black', (X(HW - 0.24), RY + 1.42, z - 5.6), (X(HW - 0.31), RY + 2.62, z + 5.6)); hall.text('ink_w', 'NEO CITY AIRPORT', (X(HW - 0.315), RY + 1.68, z), right, 0.80, 0.5, 0.03, 'metal_l')
            for y in (1.42, 2.60): box('neon_cd', (X(HW - 0.30), RY + y, z - 5.6), (X(HW - 0.32), RY + y + 0.02, z + 5.6))
    # the level part of the ceiling, cut out where the wells are
    W = wells(); z = -HALL; step = 0.55
    while z < HALL - 1e-6:
        a, b = z, min(z + step, HALL); g = 'vault'
        spans = []
        for H in W:
            p, q = open_at(a + 1e-4, H), open_at(b - 1e-4, H)
            if p or q: p = p or (0.5 * sum(q), ) * 2; q = q or (0.5 * sum(p), ) * 2; spans = [((MX - FLAT, p[0]), (MX - FLAT, q[0])), ((p[1], MX + FLAT), (q[1], MX + FLAT))]
        for (p0, p1), (q0, q1) in spans or [((MX - FLAT, MX + FLAT), (MX - FLAT, MX + FLAT))]: poly(g, [(p0, CEIL, a), (p1, CEIL, a), (q1, CEIL, b), (q0, CEIL, b)], (0, -1, 0))
        z = b
    for H in W:                                             # the wells' insides: white, a line of light round their foot
        P = H if plan.area(H) > 0 else H[::-1]
        for a, b in zip(P, P[1:] + P[:1]):
            m = (0.5 * (a[0] + b[0]), 0.5 * (a[1] + b[1])); c = (sum(p[0] for p in P) / len(P), sum(p[1] for p in P) / len(P)); o = (c[0] - m[0], 0, c[1] - m[1]); f = lambda p, e: (p[0] + (c[0] - p[0]) * e, p[1] + (c[1] - p[1]) * e)
            A, B = f(a, 0.012), f(b, 0.012); poly('vault', [(a[0], CEIL - 0.02, a[1]), (b[0], CEIL - 0.02, b[1]), (b[0], -0.45, b[1]), (a[0], -0.45, a[1])], o)
            poly('led_d', [(A[0], CEIL + 0.03, A[1]), (B[0], CEIL + 0.03, B[1]), (B[0], CEIL + 0.09, B[1]), (A[0], CEIL + 0.09, A[1])], o); poly('vault', [(a[0], CEIL - 0.02, a[1]), (b[0], CEIL - 0.02, b[1]), (*f(b, 0.03)[:1], CEIL - 0.02, f(b, 0.03)[1]), (*f(a, 0.03)[:1], CEIL - 0.02, f(a, 0.03)[1])], (0, -1, 0))
    # its two ends, with the tunnels' mouths in them
    for s in (1, -1):
        z = s * HALL; n = (0, 0, -s); top = RY + 4.05
        for x0, x1, y0, y1 in ((MX - HW, -17.6 - 2.35, RY - 0.2, CEIL), (-17.6 + 2.35, -4.4 - 2.35, RY - 0.2, CEIL), (-4.4 + 2.35, MX + HW, RY - 0.2, CEIL), (-17.6 - 2.35, -17.6 + 2.35, top, CEIL), (-4.4 - 2.35, -4.4 + 2.35, top, CEIL)):
            if x1 - x0 > 0.02: poly('vault', [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], n)
        solid((-15.2, RY, min(z, z + s * 0.3)), (-6.8, CEIL, max(z, z + s * 0.3)))
        for x, _ in TRACKS:                                 # (a frame of light round each)
            for a, b in (((x - 2.35, RY + 1.2), (x - 2.35, top)), ((x - 2.35, top), (x + 2.35, top)), ((x + 2.35, top), (x + 2.35, RY + 1.2))): lib.beam('neon_vd' if s > 0 else 'neon_cd', (*a, z - s * 0.01), (*b, z - s * 0.01), n, 0.07, 0.03)


def the_platform():
    L = 31.0; x0, x1 = -16.0, -6.0
    poly('floor_m', [(x0 + 0.62, F, -L), (x1 - 0.62, F, -L), (x1 - 0.62, F, L), (x0 + 0.62, F, L)], (0, 1, 0)); solid((x0, F - 0.4, -L), (x1, F, L))
    for x, s in ((x1, 1), (x0, -1)):
        a, b = x - s * 0.62, x; poly('band_l', [(a, F, -L), (b, F, -L), (b, F, L), (a, F, L)], (0, 1, 0)); poly('neon_cd', [(b - s * 0.10, F + 0.004, -L), (b - s * 0.05, F + 0.004, -L), (b - s * 0.05, F + 0.004, L), (b - s * 0.10, F + 0.004, L)], (0, 1, 0))
        box('black', (min(b, b - s * 0.3), RY - 0.2, -L), (max(b, b - s * 0.3), F - 0.003, L), skip='Y'); box('metal_d', (min(b, b + s * 0.23), F - 0.10, -19), (max(b, b + s * 0.23), F - 0.004, 19), col=True)
        # the strip whoever cannot see feels with a stick
        for k in range(3): poly('metal_l', [(a - s * (0.10 + 0.09 * k), F + 0.005, -L + 1), (a - s * (0.13 + 0.09 * k), F + 0.005, -L + 1), (a - s * (0.13 + 0.09 * k), F + 0.005, L - 1), (a - s * (0.10 + 0.09 * k), F + 0.005, L - 1)], (0, 1, 0))
    for s in (1, -1): poly('vault', [(x0, RY - 0.2, s * L), (x1, RY - 0.2, s * L), (x1, F, s * L), (x0, F, s * L)], (0, 0, s))
    # the walls of glass along its edges, their doors where the trains' are; plain glass beyond
    P, at, _ = line.line()
    for (x, go), name in zip(TRACKS, ('airport', 'airport2')):
        c = (P[at[name]][2] - AT[2]) * go                   # (a train stops at a point of its line: some decimetres from the hall's middle)
        with move(x, RY, 0, math.degrees(math.atan2(-go, 0))):
            with move(c, 0, 0): line.edge_glass(-1, -19.0, 19.0)
            for a, b in ((-L, c - 19.0), (c + 19.0, L)): line.edge_pane(-1, a, b)
    # benches, back to back
    for z in (-14.6, -9.6, -5.0, 5.0, 9.6, 14.6):
        box('floor_d', (MX - 0.55, F, z - 1.5), (MX + 0.55, F + 0.40, z + 1.5), skip='yY'); box('desk', (MX - 0.72, F + 0.40, z - 1.6), (MX + 0.72, F + 0.48, z + 1.6)); box('desk', (MX - 0.05, F + 0.48, z - 1.6), (MX + 0.05, F + 0.92, z + 1.6))
        for s in (1, -1): box('led_d', (MX + s * 0.56, F + 0.34, z - 1.45), (MX + s * 0.58, F + 0.38, z + 1.45))
        solid((MX - 0.72, F, z - 1.6), (MX + 0.72, F + 0.48, z + 1.6)); solid((MX - 0.06, F, z - 1.6), (MX + 0.06, F + 0.92, z + 1.6))
    # screens from the ceiling: when the next one comes, on this side and on that
    for z in (-7.3, 7.3):
        for c in (-8.2, -13.8):
            box('black', (c - 1.3, F + 2.75, z - 0.06), (c + 1.3, F + 3.42, z + 0.06)); solid((c - 1.3, F + 2.75, z - 0.06), (c + 1.3, F + 3.42, z + 0.06))
            for e in (-1.0, 1.0): cyl('black', (c + e, F + 3.42, z), (c + e, CEIL, z), 0.02, 6, caps=False)
            for s in (1, -1):
                right = (s, 0, 0); at = lambda v, h: (c + s * v, F + h, z + s * 0.068); track = '1' if c > MX else '2'
                hall.text('sign_y', track, at(-1.14, 2.93), right, 0.32); hall.text('sign_w', 'NEO CITY', at(-0.72, 3.13), right, 0.20); hall.text('sign_w', 'WEST  LANTERNS  HEIGHTS', at(-0.72, 2.90), right, 0.105)
    for z in (-26.0, -19.0, -13.0, -4.0, 4.0, 13.0, 19.0, 26.0):
        for x in (-5.4, -16.6): K.room_light(x, CEIL - 0.25, z, 0.62, down=True)
    # the terminal's columns come down through the wells
    for s in (1, -1):
        x, z = COLUMN[0], s * COLUMN[1]; neon.revolve('vault', ((0, 0), (0, 0)), 4) if False else None
        with move(x, F, z): neon.revolve('vault', ((0.62, 0.0), (0.52, 0.25), (0.47, 0.8), (0.46, 0.1 - F)), 32); neon.revolve('metal_d', ((0.64, 0.0), (0.62, 0.05), (0.56, 0.07)), 24); neon.revolve('led_d', ((0.66, 0.012), (0.66, 0.03)), 24)
        solid((x - 0.48, F, z - 0.48), (x + 0.48, 0.05, z + 0.48))


def the_stair(s):
    """From the platform up through a well to the forecourt: s 1 the southern one."""
    x0, x1 = STAIR; rise = -F / STEPS; top = FOOT + RUN * STEPS; Z = lambda v: s * v
    for i in range(1, STEPS + 1):
        a, b, y = FOOT + (i - 1) * RUN, FOOT + i * RUN, F + i * rise
        poly('floor_m', [(x0, y, Z(a)), (x1, y, Z(a)), (x1, y, Z(b)), (x0, y, Z(b))], (0, 1, 0)); poly('floor_d', [(x0, y - rise, Z(a)), (x1, y - rise, Z(a)), (x1, y, Z(a)), (x0, y, Z(a))], (0, 0, -s))
        poly('metal_l', [(x0, y + 0.002, Z(a)), (x1, y + 0.002, Z(a)), (x1, y + 0.002, Z(a + 0.045)), (x0, y + 0.002, Z(a + 0.045))], (0, 1, 0))
        if i % 3 == 1: poly('led_d', [(x0 + 0.5, y - 0.05, Z(a - 0.004)), (x1 - 0.5, y - 0.05, Z(a - 0.004)), (x1 - 0.5, y - 0.03, Z(a - 0.004)), (x0 + 0.5, y - 0.03, Z(a - 0.004))], (0, 0, -s))
        solid((x0, F, min(Z(a), Z(b))), (x1, y, max(Z(a), Z(b))))
    box('floor_m', (x0, -0.40, min(Z(top), Z(33.7))), (x1, -0.006, max(Z(top), Z(33.7)))); solid((x0, -0.40, min(Z(top), Z(33.7))), (x1, 0.0, max(Z(top), Z(33.7))))
    for x, o in ((x0 - 0.02, -1), (x1 + 0.02, 1)):          # its sides: a white wedge, a line of light up it
        poly('vault', [(x, F, Z(FOOT)), (x, F, Z(33.0)), (x, -0.02, Z(33.0)), (x, -0.02, Z(top)), (x, F + 0.02, Z(FOOT))], (o, 0, 0)); h = lambda v: F + (v - FOOT) / RUN * rise
        poly('neon_cd', [(x + o * 0.012, h(FOOT + 0.8) - 0.30, Z(FOOT + 0.8)), (x + o * 0.012, h(top) - 0.30, Z(top)), (x + o * 0.012, h(top) - 0.24, Z(top)), (x + o * 0.012, h(FOOT + 0.8) - 0.24, Z(FOOT + 0.8))], (o, 0, 0))
        with move(x + o * 0.05, 0, 0, -90.0): line.poly_rail(1, s * FOOT, F + 0.17, s * top, 0.10, 0.0); line.poly_rail(1, s * top, 0.10, s * 33.0, 0.10, 0.0)
    poly('vault', [(x0, F, Z(33.0)), (x1, F, Z(33.0)), (x1, -0.4, Z(33.0)), (x0, -0.4, Z(33.0))], (0, 0, s))


def the_lift(s):
    """One of two, back to back: s 1 to the train out of the city's side (east), -1 to the other. Its cabin stands at the platform, half its front its open door."""
    X = lambda v: MX + s * v; Z = lambda u: s * u; B = lambda g, v0, y0, u0, v1, y1, u1, **k: box(g, (min(X(v0), X(v1)), y0, min(Z(u0), Z(u1))), (max(X(v0), X(v1)), y1, max(Z(u0), Z(u1))), **k)
    for v in (0.12, 2.28):
        for u in (-1.2, 1.08): B('black', v, F, u, v + 0.12, 2.9, u + 0.12)
    B('black', 0.10, 2.9, -1.3, 2.5, 3.02, 1.3); B('neon_c', 2.5, 2.92, -1.3, 2.52, 2.98, 1.3); B('soffit', 0.2, F + 2.42, -1.1, 2.3, F + 2.54, 1.1); B('led_d', 0.6, F + 2.40, -0.7, 1.9, F + 2.42, -0.58); B('led_d', 0.6, F + 2.40, 0.58, 1.9, F + 2.42, 0.7); B('floor_d', 0.2, F, -1.1, 2.4, F + 0.006, 1.1)
    for v0, u0, v1, u1 in ((0.12, -1.1, 0.20, 1.1), (0.2, -1.12, 2.3, -1.04), (0.2, 1.04, 2.3, 1.12), (2.30, 0.0, 2.40, 1.08)): B('metal_l', v0, F, u0, v1, F + 2.42, u1); solid((min(X(v0), X(v1)), F, min(Z(u0), Z(u1))), (max(X(v0), X(v1)), F + 2.4, max(Z(u0), Z(u1))))
    for u in (-1.12, 1.12):                                 # (its sides: panels between dark joints, a line of light along the foot and under the top)
        for v in (0.72, 1.24, 1.76): B('black', v, F + 0.10, u - 0.006, v + 0.012, F + 2.34, u + 0.006)
        for y in (0.06, 2.35): B('neon_cd', 0.24, F + y, u - 0.012, 2.28, F + y + 0.03, u + 0.012)
    B('metal_d', 2.28, F + 2.42, -1.2, 2.44, F + 2.75, 1.2); hall.text('sign_w', 'LIFT', (X(2.445), F + 2.53, 0.0), (0, 0, -s), 0.13, 0.5); B('neon_cd', 2.43, F + 2.44, -1.08, 2.45, F + 2.49, -0.05)
    for y0, y1 in ((F + 2.75, CEIL), (0.02, 2.9)):
        for a, b, o in (((2.34, -1.1), (2.34, 1.1), (1, 0)), ((0.24, -1.14), (2.3, -1.14), (0, -1)), ((0.24, 1.14), (2.3, 1.14), (0, 1))):
            for e in (1, -1): poly('rail_glass', [(X(a[0]), y0, Z(a[1])), (X(b[0]), y0, Z(b[1])), (X(b[0]), y1, Z(b[1])), (X(a[0]), y1, Z(a[1]))], (s * o[0] * e, 0, s * o[1] * e))
    B('metal_d', 2.36, 2.12, -1.1, 2.42, 2.22, 1.1); B('metal_d', 2.36, 0.0, -0.02, 2.42, 2.12, 0.02); solid((min(X(0.1), X(2.44)), -0.5, -1.24), (max(X(0.1), X(2.44)), 3.0, 1.24), see=True)
    K.room_light(X(1.2), F + 2.3, 0.0, 0.35, down=True)


# ------------------------------------------------------------------------------------------------ on the forecourt
def round_a_well(H, s):
    """Glass round the opening, but where its stair comes up; over it ribs like a whale's, a line of light in each."""
    P = H if plan.area(H) > 0 else H[::-1]; gate = lambda p: STAIR[0] - 0.1 < p[0] < STAIR[1] + 0.1 and s * p[1] > 30.0; g = 0.14; Q = lib.offset(P, g); full = K.LOD == 0
    for i in range(len(P)):
        a, b = Q[i], Q[(i + 1) % len(P)]; k = 1
        for q in range(4 if full else 1):
            p, r = lib.lerp2(a, b, q / (4 if full else 1)), lib.lerp2(a, b, (q + 1) / (4 if full else 1)); m = lib.mid(p, r)
            if gate(m): continue
            o = lib.outward(P, i); n = (o[0], 0, o[1])
            for e in (1, -1): poly('rail_glass', [(p[0], 0.06, p[1]), (r[0], 0.06, r[1]), (r[0], 1.04, r[1]), (p[0], 1.04, p[1])], (n[0] * e, 0, n[2] * e))
            if not full: continue
            lib.beam('metal_l', (p[0], 1.04, p[1]), (r[0], 1.04, r[1]), (0, 1, 0), 0.07, 0.05, back=True); lib.beam('metal_d', (p[0], 0.0, p[1]), (r[0], 0.0, r[1]), (0, 1, 0), 0.10, 0.07); lib.beam('neon_c', (p[0] + o[0] * 0.05, 0.03, p[1] + o[1] * 0.05), (r[0] + o[0] * 0.05, 0.03, r[1] + o[1] * 0.05), n, 0.03, 0.01)
            solid((min(p[0], r[0]) - 0.05, 0, min(p[1], r[1]) - 0.05), (max(p[0], r[0]) + 0.05, 1.09, max(p[1], r[1]) + 0.05), see=True)
    zc = 0.5 * (min(p[1] for p in P) + max(p[1] for p in P)); half = 0.5 * (max(p[1] for p in P) - min(p[1] for p in P)); N = 11; tops = []
    for k in range(N):
        t = (k - (N - 1) / 2) / ((N - 1) / 2); z = zc + s * t * (half - 0.9); w = 6.0 * max(0.0, 1 - abs(t * (half - 0.9) / half) ** 3.2) ** (1 / 3.2) + 0.62; h = 3.1 + 1.9 * math.sin(math.pi * min(1.0, max(0.0, 0.5 + 0.5 * t)) ** 1.0) ** 0.9 + 0.5 * t; m = (26, 10, 5)[K.LOD]; A, O = [], []
        lean = s * 0.55 * t
        for i in range(m + 1):
            a = math.pi * i / m; c, n = math.cos(a), math.sin(a); u = math.copysign(abs(c) ** 0.80, c) * w; y = max(0.0, n) ** 0.80 * h; A.append((MX + u, y, z + lean * y / h * 1.8)); O.append(norm((c + 1e-6, n * 0.9 + 0.02, 0)))
        neon.ribbon('skin', A, O, 0.26, 0.20, 'neon_w' if k % 2 else 'neon_c', 0.05); tops.append((A[m // 2], O[m // 2]))
        if full:
            for i in (0, m): solid((A[i][0] - 0.16, 0, A[i][2] - 0.16), (A[i][0] + 0.16, 2.2, A[i][2] + 0.16))
    neon.ribbon('skin', [(p[0], p[1] + 0.05, p[2]) for p, o in tops], [(0, 1, 0)] * N, 0.42, 0.16)
    if full:                                                # what is down there, to be read from the kerb and from the doors
        x, z = STAIR[0] - 1.7, s * 35.2; box('black', (x - 0.70, 0, z - 0.09), (x + 0.70, 3.1, z + 0.09)); solid((x - 0.70, 0, z - 0.09), (x + 0.70, 3.1, z + 0.09)); box('neon_c', (x - 0.72, 0.02, z - 0.10), (x - 0.70, 3.1, z + 0.10)); box('neon_v', (x + 0.70, 0.02, z - 0.10), (x + 0.72, 3.1, z + 0.10))
        for e in (1, -1):
            hall.text('sign_w', 'TRAIN', (x, 2.42, z + e * 0.092), (e, 0, 0), 0.30, 0.5); hall.text('sign_y', 'NEO CITY', (x, 1.98, z + e * 0.092), (e, 0, 0), 0.17, 0.5)
            t = lambda a, b: (x + a * e, b, z + e * 0.094)      # (an arrow down)
            poly('sign_w', [t(-0.05, 1.72), t(0.05, 1.72), t(0.05, 1.32), t(-0.05, 1.32)], (0, 0, e)); poly('sign_w', [t(-0.22, 1.40), t(0.22, 1.40), t(0, 1.10)], (0, 0, e))


# ------------------------------------------------------------------------------------------------ the tunnels
WIDE, HIGH, BEND = 2.35, 2.95, 0.80                         # half a tube's width; how high its walls go straight up; how far its corner is cut
NEAR_END = -132.0                                           # (as far in from the mouth the tunnels are drawn with the wing: else one looks through it at whatever stands behind)
def tubes(first):
    """The tunnels (first: their stretch behind the mouth; else the rest): concrete rings, a walkway with a line of light along it, every eight metres a frame of light. Where the two still lie side by side there is no wall between them."""
    P = points(); n = len(P); (i0, i1), = line.runs('metro'); T = [i for i in range(i0, i1)]
    def way(i): return line.way(i % n)
    def in_hall(i): x, y, z = P[i % n]; return abs(z) < HALL - 0.2 and x > -30 and any(abs(x - t) < 0.3 for t, _ in TRACKS) and (i - i0 < 110 or i1 - i < 110)
    def inner(i): x, y, z = P[i % n]; return min(WIDE, abs(x - MX)) if z < 0 else WIDE
    def at(i, s, h): (dx, dz), p = way(i), P[i % n]; return (p[0] + dz * s, p[1] + h, p[2] - dx * s)
    def strip(g, i, a, b, f):
        """a, b: (to the left, up) at a point of the line; f: where its front looks."""
        j = i + 1; dx, dz = way(i); poly(g, [at(i, *a(i)), at(j, *a(j)), at(j, *b(j)), at(i, *b(i))], (dz * f[0], f[1], -dx * f[0]))
    flat = lambda s, h: (lambda i: (s, h))
    for i in T[:-1]:
        if (P[i % n][2] < NEAR_END) != first: continue
        a, b, c, e = 0.60, 1.12, 0.09, 0.22
        strip('tube_d', i, flat(WIDE, 0.02), lambda q: (-inner(q), 0.02), (0, 1))
        for s in (1, -1): strip('band_m', i, flat(s * a, 0.07), flat(s * b, 0.07), (0, 1)); strip('stone_d', i, flat(s * a, 0.02), flat(s * a, 0.07), (-s, 0))
        strip('metal_l', i, flat(c, e), flat(-c, e), (0, 1)); strip('metal_l', i, flat(c, 0.02), flat(c, e), (1, 0)); strip('metal_l', i, flat(-c, 0.02), flat(-c, e), (-1, 0))
        if (i - i0) % 4 == 0: p, q = P[i % n], P[(i + 4) % n]; solid((min(p[0], q[0]) - 2.3, min(p[1], q[1]) - 0.6, min(p[2], q[2]) - 0.1), (max(p[0], q[0]) + 2.3, max(p[1], q[1]) + 0.02, max(p[2], q[2]) + 0.1))
        if in_hall(i) and in_hall(i + 1): continue
        whole = inner(i) >= WIDE - 1e-6 and inner(i + 1) >= WIDE - 1e-6; k = lambda q: -inner(q); top = HIGH + 1.10
        strip('tube_c', i, flat(WIDE, 0.0), flat(WIDE, HIGH), (-1, 0)); strip('tube_c', i, flat(WIDE, HIGH), flat(WIDE - BEND, top), (-0.8, -0.6))
        if whole: strip('tube_c', i, flat(-WIDE, 0.0), flat(-WIDE, HIGH), (1, 0)); strip('tube_c', i, flat(-WIDE, HIGH), flat(BEND - WIDE, top), (0.8, -0.6)); strip('tube_c', i, flat(WIDE - BEND, top), flat(BEND - WIDE, top), (0, -1))
        else: strip('tube_c', i, flat(WIDE - BEND, top), lambda q: (-inner(q), top), (0, -1))
        # the walkway along its outer wall: its edge lit
        strip('band_m', i, flat(WIDE - 0.62, 0.92), flat(WIDE, 0.92), (0, 1)); strip('tube_d', i, flat(WIDE - 0.62, 0.0), flat(WIDE - 0.62, 0.92), (-1, 0)); strip('led_d', i, flat(WIDE - 0.63, 0.80), flat(WIDE - 0.63, 0.85), (-1, 0)); strip('metal_l', i, flat(WIDE - 0.08, 1.86), flat(WIDE - 0.08, 1.91), (-1, 0))
        if whole:
            for h, g in ((1.55, 'black'), (1.75, 'black'), (1.95, 'metal_d')): strip(g, i, flat(-WIDE + 0.05, h), flat(-WIDE + 0.05, h + 0.09), (1, 0))
        if (i - i0) % 4 == 2:                               # a ring
            dx, dz = way(i); p = P[i % n]; side = 'neon_cd' if (i - i0) % 8 == 2 else 'neon_vd'; r = inner(i)
            with move(*p, math.degrees(math.atan2(-dz, dx))):      # (its frame: x the way, z to the right)
                box('tube_d', (-0.22, 0.92, -WIDE), (0.22, HIGH + 0.05, -WIDE + 0.12)); box('tube_d', (-0.22, top - 0.12, -WIDE + BEND - 0.1), (0.22, top, (WIDE - BEND + 0.1) if whole else r)); lib.beam('tube_d', (0, HIGH, -WIDE + 0.02), (0, top, -WIDE + BEND), (0, -0.6, 0.8), 0.44, 0.12)
                box(side, (-0.03, 0.95, -WIDE + 0.12), (0.03, HIGH, -WIDE + 0.135)); box(side, (-0.03, top - 0.135, -WIDE + BEND), (0.03, top - 0.12, (WIDE - BEND) if whole else r)); lib.beam(side, (0, HIGH, -WIDE + 0.15), (0, top - 0.1, -WIDE + BEND + 0.02), (0, -0.6, 0.8), 0.06, 0.02)
                if whole: box('tube_d', (-0.22, 0.0, WIDE - 0.12), (0.22, HIGH + 0.05, WIDE)); lib.beam('tube_d', (0, HIGH, WIDE - 0.02), (0, top, WIDE - BEND), (0, -0.6, -0.8), 0.44, 0.12); box(side, (-0.03, 0.30, WIDE - 0.135), (0.03, HIGH, WIDE - 0.12)); lib.beam(side, (0, HIGH, WIDE - 0.15), (0, top - 0.1, WIDE - BEND - 0.02), (0, -0.6, -0.8), 0.06, 0.02)
    for i in range(i0, i1 - 1) if first else ():            # where the wall between them begins: its cut corner closed
        for q, w in ((i, i + 1), (i + 1, i)):
            if inner(q) < WIDE - 1e-6 <= inner(w) and P[q % n][2] < -30:
                p, r = at(w, -WIDE, HIGH), at(w, -WIDE, HIGH + 1.10); c = at(w, BEND - WIDE, HIGH + 1.10); poly('tube_c', [p, r, c], (0, 0, -1))
        if K.LOD == 0 and in_hall(i) != in_hall(i + 1): pass


# ------------------------------------------------------------------------------------------------ the mouth in the terrace
def rim():
    """The paving's edge along the terrace's north side, west to east, a point a metre (a little outside it)."""
    E = plan.spline(neo.QUARTERS['neo-airport'].edge, True, 1.0); E = E if plan.area(E) > 0 else E[::-1]; Q = lib.offset(E, 0.12); P = sorted((p for p in Q if p[1] < -128 and p[0] > -83), key=lambda p: p[0])
    out = [P[0]]
    for p in P[1:]:
        if p[0] - out[-1][0] > 0.4: out.append(p)
    return out


# THE WING (2026-12-30, the owner: "make it architectural nice. Almost art", "don't like the gray wall"). One thing made forty times: a blade of white, thin as a leaf. At the terrace the blades
# lie over one another like scales and are a vault; the further out over the track, the more each is turned about its own length, until they stand edge-on with the sky between them; on the
# way they rise to a crest higher than the terrace, part over the track and lean back like the petals of a lily. They stand in a sheet of water, which makes the other half of each. Beside the
# vault its folds go on as a shell of white flutes into two banks of grass: no wall is left. By night one slow current of light runs through all of them (texture -96, its coordinates the same
# field for all). Everything hangs on t: 0 at the terrace, 1 the last blade.
BLADES, REACH, DEEP, WATER = 42, 74.0, -9.6, -8.78         # how many; how far they go out; their feet; the water
LAND = -9.2                                                 # the meadow they stand in
def smooth(a, b, x): x = min(1.0, max(0.0, (x - a) / (b - a))); return x * x * (3 - 2 * x)
def mix(a, b, k): return a + (b - a) * k
def out_at(t): return 0.75 + (REACH - 0.75) * (0.34 * t + 0.66 * t * t)      # (closer together where they are a vault)
def stand(t): return 5.9 + 6.6 * math.sin(math.pi * 0.90 * t) ** 1.15      # half the width between their feet
def crest(t, s):                                           # how high over its foot, east (s 1) higher and later than west
    k = t if s < 0 else max(0.0, t - 0.05 * smooth(0.2, 0.6, t)); return 8.5 * (1 - 0.42 * smooth(0.6, 1.0, t)) + (8.6 + 2.6 * s * smooth(0.25, 0.6, t)) * max(0.0, math.sin(math.pi * k ** 0.92)) ** 1.35


def blade(t, s, v):
    """A blade's middle line at v (0 its foot, 1 its tip): x, y, z in the airport's frame, over the ground before the terrace (z: out from the wall)."""
    W, H, o = stand(t), crest(t, s), smooth(0.27, 0.96, t); shut = ((W, 0), (W * 1.03, 0.64 * H), (0.64 * W, H), (0, H)); wide = ((W, 0), (W - 1.2, 0.36 * H), (W - 1.6, 0.74 * H), (W + 1.5, H))
    P = [(mix(a[0], b[0], o), mix(a[1], b[1], o)) for a, b in zip(shut, wide)]; w = 1 - v; B = (w * w * w, 3 * w * w * v, 3 * w * v * v, v * v * v); u, h = sum(b * q[0] for b, q in zip(B, P)), sum(b * q[1] for b, q in zip(B, P))
    return MX + s * u, DEEP + h, WALL - out_at(t) - (0.5 + 7.6 * smooth(0.08, 0.75, t) * (1 - 0.45 * smooth(0.65, 1.0, t))) * (h / H) ** 1.5


def section(t, s, v):
    """There: the point, the blade's breadth, its thickness, the way across it (its outer edge flared away from the track) and out of it."""
    e = 0.012; p = blade(t, s, v); T = norm(sub(blade(t, s, min(1, v + e)), blade(t, s, max(0, v - e)))); D = (0, 0, -1); k = K.dot(T, D); D = norm(sub(D, K.mul(T, k))); M = norm(cross(T, D))
    if M[0] * s < -1e-9 or abs(M[0]) < 1e-6 and M[1] < 0 or v > 0.6 and M[1] < 0 and t < 0.3: M = K.mul(M, -1)
    o = smooth(0.27, 0.96, t); f = math.radians(13 + 40 * smooth(0.05, 0.95, t) + 34 * o * (v - 0.35)); C = K.add(K.mul(D, math.cos(f)), K.mul(M, math.sin(f))); B = norm(K.add(K.mul(M, math.cos(f)), K.mul(D, -math.sin(f))))
    c = mix(1.42, 1.02, t) * mix(1.0, (0.70 + 0.55 * math.sin(math.pi * min(1.0, v * 0.95)) ** 0.8) * (1 - 0.94 * smooth(0.50, 1.0, v) ** 1.25), smooth(0.24, 0.42, t)); return p, c, 0.05 + 0.15 * c, C, B


def current(p): return ((p[2] - WALL) * 1.9 + (p[0] - MX) * 0.7, p[1] * 2.2)      # (where in the current of light a point lies)
def light_strip(a, b, c, d, n):                            # a b along, c d back
    g = 'mouth_l'; f = cross(sub(b, a), sub(c, a)); q = (a, b, c, d) if K.dot(f, n) > 0 else (d, c, b, a); k = 256.0 * 4 + 196
    for i, j, m in ((0, 1, 2), (0, 2, 3)): lib.tuv(g, q[i], q[j], q[m], *[(k + current(q[w])[0], current(q[w])[1]) for w in (i, j, m)], (n, n, n))


def soft(g, Q, N):
    """A four-cornered piece with a normal at each corner, its front where they look."""
    for f in ((0, 1, 2), (0, 2, 3)):
        p, q = [Q[i] for i in f], [N[i] for i in f]; c = cross(sub(p[1], p[0]), sub(p[2], p[0]))
        if K.dot(c, K.add(K.add(q[0], q[1]), q[2])) < 0: p, q = [p[0], p[2], p[1]], [q[0], q[2], q[1]]
        tri(g, *p, tuple(q))


def the_wing():
    m, X, step = ((30, (-1, -0.62, 0, 0.62, 1), 1), (11, (-1, 0, 1), 1), (5, (-1, 1), 3))[K.LOD]; fat = (1.0, 1.15, 2.6)[K.LOD]; line_w = (0.055, 0.11, 0.30)[K.LOD]
    for i in range(0, BLADES, step):
        t = i / (BLADES - 1)
        for s in (1, -1):
            R = []
            for j in range(m + 1):
                p, c, d, C, B = section(t, s, j / m); c *= fat; R.append([(K.add(K.add(p, K.mul(C, 0.5 * c * x)), K.mul(B, e * 0.5 * d * (1 - x * x))), norm(K.add(K.mul(B, e), K.mul(C, 2 * x * d / c)))) for e in (1, -1) for x in X] + [(p, c, d, C, B)])
            n = len(X)
            for a, b in zip(R, R[1:]):
                for e in (0, 1):
                    for x in range(n - 1):
                        q = [a[e * n + x], a[e * n + x + 1], b[e * n + x + 1], b[e * n + x]]
                        if K.LOD == 2: q = [(v, K.mul(a[-1][4], 1 - 2 * e)) for v, _ in q]
                        soft('skin' if e == 0 else 'skin_in', [v[0] for v in q], [v[1] for v in q])
                # the line of light: on its inner side, along the edge that looks out
                def on(r, x): p, c, d, C, B = r[-1]; return K.add(K.add(p, K.mul(C, 0.5 * c * 0.80 + x * line_w)), K.mul(B, -0.5 * d * (1 - 0.64) - 0.012))
                light_strip(on(a, -1), on(b, -1), on(b, 1), on(a, 1), K.mul(a[-1][4], -1))
            if K.LOD == 0:
                for j in range(0, m, 5):                   # (solid as far up as anybody gets)
                    p, q = R[j][-1][0], R[min(m, j + 5)][-1][0]
                    if min(p[1], q[1]) < -2.0: solid([min(p[k], q[k]) - (0.25, 0, 0.45)[k] for k in range(3)], [max(p[k], q[k]) + (0.25, 0, 0.45)[k] for k in range(3)])


def half_pool(z):
    """Half the water's width, so far out from the wall."""
    if z <= 0: return stand(0) + 0.6
    lo, hi = 0.0, 1.0
    for _ in range(30): m = 0.5 * (lo + hi); lo, hi = (m, hi) if out_at(m) < z else (lo, m)
    return mix(stand(lo) + 1.7, 0.0, max(0.0, (z - REACH + 6) / 16.0) ** 2.2 if z > REACH - 6 else 0.0)


def the_water():
    """A plate of still water a hand over the meadow, in a rim of dark stone; a thread of light under the rim."""
    n = (60, 24, 10)[K.LOD]; end = REACH + 10.0; S = [-0.85 if i == 0 else end * i / n for i in range(n + 1)]; L = [(half_pool(z), WALL - z) for z in S]; e = 0.55
    Q = [(MX + w, z) for w, z in L] + [(MX - w, z) for w, z in L[::-1]][1:]; W = []
    for i, p in enumerate(Q): a, b = Q[max(0, i - 1)], Q[min(len(Q) - 1, i + 1)]; l = math.dist(a, b); W.append((p[0] - (b[1] - a[1]) / l * e, p[1] + (b[0] - a[0]) / l * e))
    if (W[2][0] - Q[2][0]) < 0: W = [(2 * q[0] - w[0], 2 * q[1] - w[1]) for q, w in zip(Q, W)]
    for (w0, z0), (w1, z1) in zip(L, L[1:]): poly('mirror', [(MX - w0, WATER, z0), (MX + w0, WATER, z0), (MX + w1, WATER, z1), (MX - w1, WATER, z1)], (0, 1, 0))
    for a, b, c, d in zip(Q, Q[1:], W[1:], W):
        o = (d[0] - a[0], 0, d[1] - a[1]); poly('sill', [at3(a, WATER + 0.015), at3(b, WATER + 0.015), at3(c, WATER + 0.015), at3(d, WATER + 0.015)], (0, 1, 0)); poly('sill', [at3(d, LAND - 0.8), at3(c, LAND - 0.8), at3(c, WATER + 0.015), at3(d, WATER + 0.015)], o)
        if K.LOD < 2: k = lambda q: (q[0] + o[0] * 0.03, q[1] + o[2] * 0.03); light_strip(at3(k(d), WATER - 0.13), at3(k(c), WATER - 0.13), at3(k(c), WATER - 0.07), at3(k(d), WATER - 0.07), norm(o))
    if K.LOD == 0:
        for (w0, z0), (w1, z1) in list(zip(L, L[1:]))[::2]: w = max(w0, w1); solid((MX - w - e, LAND - 1.0, min(z0, z1) - end / n), (MX + w + e, WATER, max(z0, z1))); K.nograss(MX - w - 0.8, min(z0, z1) - end / n, MX + w + 0.8, max(z0, z1))


def at3(p, y): return (p[0], y, p[1])


def the_shell(P):
    """Beside the vault: flutes that go out from its outline like the folds of a shell, along the terrace's edge and down into the banks."""
    F, r_, w_ = ((26, 9, 6), (26, 3, 2), (9, 1, 1))[K.LOD]; FAR = 36.0
    for s in (1, -1):
        E = [p for p in P if (p[0] - MX) * s > 0]; E = E if s > 0 else E[::-1]; E = [(MX, WALL)] + E; D = [0.0]
        for a, b in zip(E, E[1:]): D.append(D[-1] + math.dist(a, b))
        def along(d):                                      # the point of the terrace's edge so far from the middle, and the way out there
            i = max(0, min(len(E) - 2, next((k for k in range(len(D) - 1) if D[k + 1] >= d), len(D) - 2))); a, b = E[i], E[i + 1]; k = (d - D[i]) / max(1e-6, D[i + 1] - D[i]); l = math.dist(a, b); return (a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k), ((b[1] - a[1]) / l * s, 0, -(b[0] - a[0]) / l * s)
        whole = FAR + 10.0
        def ray(f):                                        # from the vault's outline (f 0 its crown, 1 its foot) to the edge, or down in the bank: (metres from the middle, height)
            x, y, _ = blade(0.0, s, 1 - f); d = 1.2 + (whole - 1.2) * f ** 1.25; return ((x - MX) * s * 0.985, y - 0.03), (min(d, FAR), -0.93 - max(0.0, d - FAR))
        def at(k, r):                                      # k: which flute and where across it; r: 0 .. 1 out
            f = k / F; a, b = ray(f); u, y = mix(a[0], b[0], r), mix(a[1], b[1], r); q, o = along(u); g0, g1 = ray(math.floor(min(k, F - 1e-6)) / F), ray((math.floor(min(k, F - 1e-6)) + 1) / F)
            wide = math.hypot(mix(g1[0][0] - g0[0][0], g1[1][0] - g0[1][0], r), mix(g1[0][1] - g0[0][1], g1[1][1] - g0[1][1], r)); c = k - math.floor(min(k, F - 1e-6)); d = 0.10 + 0.34 * wide * math.sqrt(max(0.0, 1 - (2 * c - 1) ** 2)) * (1 - r ** 14) + 0.9 * math.sin(math.pi * r) ** 1.5 * smooth(0, 0.3, f)
            return q[0] + o[0] * d, y, q[1] + o[2] * d
        for k in range(F):
            for r in range(r_):
                r0, r1 = r / r_, (r + 1) / r_
                for c in range(w_):
                    k0, k1 = k + c / w_, k + (c + 1) / w_; Q = [at(k0, r0), at(k0, r1), at(k1 - 1e-7, r1), at(k1 - 1e-7, r0)]; mid = along(ray((k + .5) / F)[1][0])[1]
                    def nn(a, r):
                        lo, hi = k + 1e-4, k + 1 - 1e-4; p, q = at(max(lo, a - 0.04), r), at(min(hi, a + 0.04), r); u, v = at(min(hi, max(lo, a)), max(0, r - 0.02)), at(min(hi, max(lo, a)), min(1, r + 0.02)); n = norm(cross(sub(q, p), sub(v, u))); return n if K.dot(n, mid) > 0 else K.mul(n, -1)
                    soft('skin', Q, [mid] * 4 if K.LOD == 2 else [nn(k0, r0), nn(k0, r1), nn(k1, r1), nn(k1, r0)])
                if K.LOD < 2 and k:                        # (a thread of the same light in each fold)
                    a, b = at(k, r0), at(k, r1); o = along(ray(k / F)[1][0])[1]; q = lambda p, w: (p[0] + o[0] * 0.05, p[1] + w, p[2] + o[2] * 0.05); light_strip(q(a, -0.02), q(b, -0.035), q(b, 0.035), q(a, 0.02), o)


WALL = -202.6                                               # (where the terrace's edge crosses the line)
def the_mouth():
    """The terrace's edge, and in it the way under the ground."""
    P = rim(); step = (1, 2, 4)[K.LOD]; I = sorted(set(range(0, len(P), step)) | {len(P) - 1})
    for i, j in zip(I, I[1:]):
        a, b = P[i], P[j]; l = math.dist(a, b); o = ((b[1] - a[1]) / l, 0, -(b[0] - a[0]) / l); q = lambda p, d: (p[0] - o[0] * d, p[1] - o[2] * d)
        poly('skin', [at3(a, -0.95), at3(b, -0.95), at3(b, 0.0), at3(a, 0.0)], o)
        if K.LOD < 2: a_, b_ = q(a, -0.02), q(b, -0.02); poly('neon_c', [at3(a_, -0.30), at3(b_, -0.30), at3(b_, -0.24), at3(a_, -0.24)], o)
        if K.LOD == 0:                                      # glass before the drop
            u, v = q(a, 0.55), q(b, 0.55)
            for e in (1, -1): poly('rail_glass', [at3(u, 0.05), at3(v, 0.05), at3(v, 1.05), at3(u, 1.05)], (o[0] * e, 0, o[2] * e))
            lib.beam('metal_l', at3(u, 1.05), at3(v, 1.05), (0, 1, 0), 0.07, 0.05, back=True); solid((min(u[0], v[0]) - 0.05, 0, min(u[1], v[1]) - 0.05), (max(u[0], v[0]) + 0.05, 1.1, max(u[1], v[1]) + 0.05), see=True)
    the_shell(P); the_wing(); the_water()
    # behind the vault, round the two tubes: dark, and a line of light round them
    x0, x1, z = MX - 6.4, MX + 6.4, WALL + 0.85; top = -5.44 + 4.05; a, b = MX - 2.2 - WIDE, MX + 2.2 + WIDE
    if K.LOD: poly('black', [(x0, DEEP, z), (x1, DEEP, z), (x1, -0.4, z), (x0, -0.4, z)], (0, 0, -1)); return
    for u, v, h0, h1 in ((x0, a, DEEP, -0.3), (b, x1, DEEP, -0.3), (a, b, top, -0.3), (a, b, DEEP, -5.44)): poly('tube_d', [(u, h0, z), (v, h0, z), (v, h1, z), (u, h1, z)], (0, 0, -1))
    for u, v, h0, h1 in ((a - 0.16, a - 0.04, -5.4, top + 0.16), (b + 0.04, b + 0.16, -5.4, top + 0.16), (a - 0.04, b + 0.04, top + 0.04, top + 0.16)): light_strip((u, h0, z - 0.03), (v, h0, z - 0.03), (v, h1, z - 0.03), (u, h1, z - 0.03), (0, 0, -1))
    # lamps in the water's edge that wash them, cool; under the vault warm ones
    for t, w in ((0.08, 0.40), (0.24, 0.52), (0.38, 0.70), (0.51, 0.88), (0.63, 0.98), (0.75, 0.98), (0.87, 0.86), (0.98, 0.7)):
        for s in (1, -1): K.P.col.append('lightin %.2f %.2f %.2f %.2f spot %.3f %.3f %.3f 30 72 night reach 24 colour %s glow' % (MX + s * (stand(t) - 3.2), WATER + 0.25, WALL - out_at(t), w, *norm((s * 0.42, 1, -0.10)), '0.36 0.62 1.25' if s > 0 else '0.70 0.44 1.22'))
    for t in (0.06, 0.20):
        for s in (1, -1): p = blade(t, s, 0.86); K.room_light(p[0], p[1] - 0.6, p[2], 0.5, down=True)


# ------------------------------------------------------------------------------------------------ the whole
def metro():
    W = wells()
    for H in W: round_a_well(H, 1 if H[0][1] > 0 else -1)
    if K.LOD: return
    tubes(True)
    with part('u'):                                         # (under the ground: drawn only from near)
        the_hall(); the_platform(); tubes(False); the_stair(1); the_stair(-1)
        for s in (1, -1): the_lift(s)
    # no rain and no snow in it but through the wells
    top = -0.55; zs = sorted(p[1] for H in W for p in H); s0, s1 = min(abs(z) for z in zs), max(abs(z) for z in zs)
    for x0, z0, x1, z1 in ((MX - HW, -HALL, -17.1, HALL), (-4.9, -HALL, MX + HW, HALL), (-17.1, -s0, -4.9, s0), (-17.1, s1, -4.9, HALL + 1), (-17.1, -HALL - 1, -4.9, -s1), (MX - HW, line.PORTAL, MX + HW, -HALL), (-63, 30, 0, 136)): K.shelter(x0, z0, x1, z1, top, 0)


def waiting(A, look, y, stop):
    """Who waits on one side of the platform (neo_line.py write_people): A(along the way, from the track toward the platform's middle), look(the same) -> a heading."""
    d = A(1, 0)[1] - A(0, 0)[1]; c = (AT[2] - line.OWN[1] - A(0, 0)[1]) * d; H = lambda u, v: A(u + c, v)      # (H: from the hall's middle instead of from where the train stops)
    L = []; N = {'n%d' % j: (u, 3.1) for j, u in enumerate((-16.4, -12.0, -7.4, -3.4, -0.5, 3.4, 7.4, 12.0, 16.4))}; N.update({'lift': (-0.55, 3.6), 'in': (-0.55, 5.3)}); near_ = {}
    for k, q in enumerate((-14.6, -9.6, -5.0, 5.0, 9.6, 14.6)): near_['b%d' % k] = min((n for n in N if n[0] == 'n'), key=lambda n: abs(N[n][0] - q)); N['b%d' % k] = (q, 5.0)      # (before each bench)
    for n, p in N.items(): L.append('node %s %.2f %.2f %.2f' % (n, H(*p)[0], y, H(*p)[1]))
    for j in range(8): L.append('link n%d n%d' % (j, j + 1))
    L += ['link %s %s' % v for v in near_.items()]
    L += ['link n4 lift', 'link lift in', 'station %d' % stop, 'riders 18', 'nightlife 0.7', 'spot porch0 %.2f %.2f %.2f %.2f' % (H(-0.4, 5.75)[0], y, H(-0.4, 5.75)[1], look(-0.1, -1))]
    for u in (-17.4, -11.0, -1.9, 5.4, 11.0): p, q = A(u, 2.50), A(u - 14, -2.4); L.append('spot terrace %.2f %.2f %.2f %.2f  %.1f %.1f %.1f' % (p[0], y, p[1], look(-1, -0.7), q[0], y + 1.2, q[1]))
    for u, v, a, b in ((-12.2, 4.2, 1, 0), (-11.2, 4.2, -1, 0), (6.9, 4.1, 1, 0), (7.9, 4.1, -1, 0)): p = A(u, v); L.append('spot group %.2f %.2f %.2f %.2f' % (p[0], y, p[1], look(a, b)))
    for q in line.doorways():                               # (either side of a doorway: who gets off goes between them)
        for e in (-0.95, 0.95): p = A(q + e, 2.75); L.append('spot trainside %.2f %.2f %.2f %.2f' % (p[0], y, p[1], look(0, -1)))
    for q in (-14.6, -9.6, -5.0, 5.0, 9.6, 14.6):
        for e in (-0.8, 0.8): p = H(q + e, 6.6 - 0.45); L.append('seat bench %.2f %.2f %.2f %.2f' % (p[0], y + 0.48, p[1], look(0, -1)))
    return L


MATERIALS = '''material vault           -1 0.80 0.80 0.785 own 0.055 0.050 0.042
material wall_m          -6 0.62 0.63 0.64 own 0.030 0.031 0.034
material wood_v          26 1.35 1.13 0.86 tile 2.6 own 0.050 0.034 0.018
material floor_m         67 0.80 0.78 0.75 tile 2.6 own 0.022 0.020 0.018
material band_m          24 0.60 0.60 0.59 tile 3.0 own 0.010 0.010 0.011
material tube_c          27 0.42 0.42 0.44 tile 3.0 own 0.018 0.019 0.024
material tube_d          -1 0.115 0.118 0.125 own 0.004 0.004 0.006
material stone_d         27 0.20 0.20 0.21 tile 2.0
material stone_w         27 0.62 0.60 0.57 tile 3.2
material skin            -6 0.86 0.86 0.85
material mouth_l        -96 1.00 1.00 1.00
material mirror          -87 0.010 0.022 0.022
material sill            24 0.16 0.16 0.17 tile 2.0
material skin_in         -6 0.80 0.80 0.79 night room 0.10 0.085 0.06
material led_d           -1 0.95 0.94 0.90 glow 1.7 1.58 1.36 day
material neon_cd         -1 0.02 0.52 0.86 glow 0.06 1.05 1.9 day
material neon_vd         -1 0.32 0.06 0.92 glow 0.85 0.10 2.1 day
material sign_y          -1 0.95 0.62 0.03 glow 0.42 0.25 0.012 day
material sign_w          -1 0.030 0.032 0.036 glow 1.5 1.55 1.65 day
material ink_w           -1 0.92 0.93 0.95 glow 0.62 0.65 0.70 day'''


def make():
    import make_highmill as mk, make_neo as mn
    os.makedirs(OUT, exist_ok=True); mk.make('metro', metro, OUT); X, Y, Z = [neo.CITY[k] + AT[k] for k in range(3)]
    # the land under the paving lies lower than the tunnels' floor: all of it a few metres inside this outline, none at its edge, and all of that under the paving
    r = lambda x0, z0, x1, z1: '  shape rect %.1f %.1f %.1f %.1f\n' % (X + x0, Z + z0, X + x1, Z + z1)
    open(os.path.join(OUT, ID + '.places'), 'w', newline='\n').write('# The bed of the station and the tunnels under Neo City\'s airport (tools/planet/neo_metro.py): the land under the paving lies lower there.\nplace %s\n' % ID
        + r(-27, line.PORTAL + 0.5, 2.6, 60) + r(-67, 26, 2.6, 139) + '  at %.0f %.3f %.0f\n  ground sink 9.80 feather -4.2 -0.4\n  order 2\n' % (X, Y, Z))
    # and before the mouth it goes down from the country to just under the rails, between two banks. A place of its own, the wing with it: a place has one way of shaping the land, and one distance
    # to which its lamps burn (the wing's by night are seen from the road, those under the ground from the platform)
    G = os.path.join(neo.ROOT, 'assets', 'sectors', 'neo-mouth'); os.makedirs(G, exist_ok=True); f = os.path.join(G, 'place.pkg'); v = re.search(r'^version (\d+)', open(f).read(), re.M) if os.path.exists(f) else None
    open(os.path.join(G, 'neo-mouth.places'), 'w', newline='\n').write('# The land before the mouth of the train\'s tunnel at Neo City\'s airport (tools/planet/neo_metro.py).\nplace neo-mouth\n' + r(MX - 9.5, WALL - 14, MX + 9.5, WALL - 5) + r(MX - 16.5, WALL - 78, MX + 16.5, WALL - 13) + r(MX - 8, -330, MX + 8, WALL - 77)
        + '  at %.0f %.3f %.0f\n  clear rocks 4\n  clear props 4\n  clear trees 9\n  ground slope %.2f at %.0f %.0f to %.2f at %.0f %.0f blend 22\n  order 1\n' % (X, Y, Z, Y + LAND, X - 11, Z + WALL - 80, Y + LAND + 0.6, X - 11, Z - 330))
    mk.make('mouth', the_mouth, G); have = line.materials(); have.update({l.split()[1]: l for l in MATERIALS.split('\n')}); want = dict.fromkeys(g.split('@')[0] for g in mn.groups(os.path.join(G, 'mouth.mesh')))
    open(f, 'w', newline='\n').write('# THE WING OVER THE MOUTH OF THE TRAIN\'S TUNNEL at Neo City\'s airport, its water, and the land before it (tools/planet/neo_metro.py; docs/systems/highmill.md "The train").\nvibe-place 2\nid neo-mouth\nversion %s\nplaces neo-mouth.places\n' % (v.group(1) if v else '1')
        + 'box plot -84 -296 34 -124 top 13\n\nstream mouth mouth.mesh read 2200 free 2600\ncol mouth.col\nlevel near in 330 out 370 draw mouth:s\nlevel plain in 1500 out 1650 draw mouth:l1\nlevel far draw mouth:l2\nroomlights 520 640\n\n' + '\n'.join(have[g] for g in want) + '\n')
    f = os.path.join(OUT, 'place.pkg'); v = re.search(r'^version (\d+)', open(f).read(), re.M) if os.path.exists(f) else None; have = line.materials(); have.update({l.split()[1]: l for l in MATERIALS.split('\n')})
    want = dict.fromkeys(g.split('@')[0] for g in mn.groups(os.path.join(OUT, 'metro.mesh'))); lost = [g for g in want if g not in have]
    if lost: sys.exit('neo_metro.py: no material for ' + ' '.join(lost))
    t = '# WHERE NEO CITY\'S TRAIN IS UNDER THE GROUND (tools/planet/neo_metro.py; docs/systems/highmill.md "The train"): the station beneath the airport, the tunnels, the mouth in the terrace.\nvibe-place 2\nid %s\nversion %s\nplaces %s.places\nslab\n' % (ID, v.group(1) if v else '1', ID)
    t += 'box plot -84 -212 40 40 top 6\nbox under -66 -330 4 138 top -0.5\nbox hall -21 -34 0 34 top -0.5\n\nstream metro metro.mesh read 2200 free 2600\ncol metro.col\nlevel near in 330 out 370 draw metro:s\nlevel plain in 1500 out 1650 draw metro:l1\nlevel far draw metro:l2\n'
    t += 'detail below in 45 out 60 from under with near draw metro:u\nroomlights 40 60 from under\n\n'
    open(f, 'w', newline='\n').write(t + '\n'.join(have[g] for g in want) + '\n'); print('package    %s: %d materials' % (ID, len(want)))


if __name__ == '__main__': make()

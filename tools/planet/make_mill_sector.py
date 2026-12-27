# THE OLD MILL: a place made of files only - what somebody who hosts a sector of their own makes (docs/systems/hosting-a-sector.md).
#   blender -b --python tools/planet/make_mill_sector.py          (or any Python 3)
# Output: assets/sectors/old-mill/mill.mesh and mill.col. The rest of that folder is written by hand: place.pkg (what is drawn
# from how far, the materials), old-mill.places (its ground), old-mill.logic (the sails, the door, the shooting game).
#
# The place's frame: x east, y up, z south, the origin in the middle of the mill on the ground.
# Sets: s the shell, p small things, l1 / l2 the plain models, and one set for each thing the logic moves (sails, door, stone,
# plate1..3): a set's name is a prop's name.
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, dome, part, move, light, room_light, shelter, nograss, solid

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'assets', 'sectors', 'old-mill')
os.makedirs(OUT, exist_ok=True)
R = random.Random(5)
TAU = K.TAU

H = 11.6                      # the tower's wall
R0, R1 = 4.15, 3.15           # its radius at the foot and under the cap
T = 0.62                      # how thick the wall is
HUB = (0.0, 11.75, 4.75)      # the middle of the sails (old-mill.logic turns them about it)
DOOR_A = math.asin(0.80 / R0)


def rad(y): return R0 + (R1 - R0) * y / H


def ring_angles(n):
    """Angles from the door's one side round to its other (0 = south, the door)."""
    return [DOOR_A + (TAU - 2 * DOOR_A) * i / n for i in range(n + 1)]


def at(a, r, y): return (r * math.sin(a), y, r * math.cos(a))


def skin(g, a0, a1, y0, y1, inner=False):
    """A piece of the round wall between two angles; smooth round."""
    f = -1.0 if inner else 1.0
    r = (lambda y: 3.42) if inner else rad
    p = [at(a0, r(y0), y0), at(a1, r(y0), y0), at(a1, r(y1), y1), at(a0, r(y1), y1)]
    n = [(f * math.sin(a), 0.09 * f, f * math.cos(a)) for a in (a0, a1, a1, a0)]
    if inner:
        tri(g, p[0], p[2], p[1], (n[0], n[2], n[1])); tri(g, p[0], p[3], p[2], (n[0], n[3], n[2]))
    else:
        tri(g, p[0], p[1], p[2], (n[0], n[1], n[2])); tri(g, p[0], p[2], p[3], (n[0], n[2], n[3]))


def tower():
    n = 26 if K.LOD == 0 else 14 if K.LOD == 1 else 8
    A = ring_angles(n)
    top = 2.42
    for i in range(n):
        for y0, y1 in ((-1.0, 0.75), (0.75, 4.2), (4.2, 8.0), (8.0, H)):
            skin('stone' if y0 < 0.7 else 'render', A[i], A[i + 1], y0, y1)
        if K.LOD == 0:
            skin('wall_in', A[i], A[i + 1], 0.0, 3.7, inner=True)
            for a, b in ((A[i], 0.5 * (A[i] + A[i + 1])), (0.5 * (A[i] + A[i + 1]), A[i + 1])):
                q = [at(a, R0 - 0.02, 0), at(b, R0 - 0.02, 0), at(a, R0 - T, 0), at(b, R0 - T, 0)]
                solid((min(v[0] for v in q), -0.8, min(v[2] for v in q)), (max(v[0] for v in q), 3.6, max(v[2] for v in q)))
    # over the door
    skin('render', -DOOR_A, DOOR_A, top, 4.2); skin('render', -DOOR_A, DOOR_A, 4.2, 8.0); skin('render', -DOOR_A, DOOR_A, 8.0, H)
    if K.LOD == 0:
        skin('wall_in', -DOOR_A, DOOR_A, top, 3.7, inner=True)
        solid((-0.8, top, R0 - T - 0.1), (0.8, 3.6, R0))
        for s in (-1, 1):
            x = 0.80 * s
            poly('render', [(x, -0.3, 3.28), (x, -0.3, R0 + 0.02), (x, top, 3.95), (x, top, 3.28)], (-s, 0, 0))
        poly('render', [(-0.8, top, 3.28), (0.8, top, 3.28), (0.8, top, 4.0), (-0.8, top, 4.0)], (0, -1, 0))
        # the door's frame and step
        for s in (-1, 1): box('beam', (0.74 * s, 0.0, 3.80), (0.92 * s, top + 0.04, 4.17))
        box('beam', (-1.02, top - 0.06, 3.78), (1.02, top + 0.16, 4.16))
        box('slabs', (-0.80, -0.4, 3.2), (0.80, 0.245, 4.12), batter=0.0); solid((-0.80, -0.4, 3.2), (0.80, 0.24, 4.12))
        box('slabs', (-1.15, -0.4, 4.0), (1.15, 0.12, 5.0), batter=0.03); solid((-1.15, -0.4, 4.1), (1.15, 0.12, 5.0))
    if K.LOD == 1:
        poly('door', [(-0.75, 0.0, R0 + 0.03), (0.75, 0.0, R0 + 0.03), (0.75, 2.35, R0 - 0.12), (-0.75, 2.35, R0 - 0.12)], (0, 0, 1))
    # a stone band, windows with their sills
    if K.LOD < 2:
        for i in range(n):
            y = 8.02; r = rad(y) + 0.09
            quad('stone', at(A[i], r, y), at(A[i + 1], r, y), at(A[i + 1], r - 0.02, y + 0.22), at(A[i], r - 0.02, y + 0.22))
            quad('stone', at(A[i], r - 0.02, y + 0.22), at(A[i + 1], r - 0.02, y + 0.22), at(A[i + 1], r - 0.16, y + 0.26), at(A[i], r - 0.16, y + 0.26))
            quad('stone', at(A[i + 1], r, y), at(A[i], r, y), at(A[i], r - 0.12, y - 0.02), at(A[i + 1], r - 0.12, y - 0.02))
    k = 0
    for deg, y in ((90, 1.35), (-90, 1.35), (150, 1.35), (0, 5.0), (120, 5.2), (-120, 5.2), (60, 8.9), (-60, 8.9), (180, 8.9)):
        r = rad(y + 0.5); m = 'win_' + 'abcd'[k % 4]; k += 1
        with move(0, y, 0, deg):
            if K.LOD: poly('l_' + m, [(-0.36, 0, r + 0.05), (0.36, 0, r + 0.05), (0.36, 1.05, r - 0.02), (-0.36, 1.05, r - 0.02)], (0, 0, 1)); continue
            z = r + 0.06
            poly(m, [(-0.36, 0, z), (0.36, 0, z), (0.36, 1.05, z - 0.05), (-0.36, 1.05, z - 0.05)], (0, 0, 1))
            for s in (-1, 1): box('frame', (0.34 * s, -0.04, z - 0.2), (0.43 * s, 1.1, z + 0.03))
            box('frame', (-0.43, 1.04, z - 0.2), (0.43, 1.13, z + 0.02)); box('frame', (-0.02, 0, z - 0.1), (0.02, 1.05, z + 0.02)); box('frame', (-0.36, 0.5, z - 0.1), (0.36, 0.54, z + 0.02))
            box('slabs', (-0.52, -0.14, z - 0.25), (0.52, -0.03, z + 0.13))
            if y < 3.0: poly(m, [(-0.36, 0, 3.40), (-0.36, 1.05, 3.40), (0.36, 1.05, 3.40), (0.36, 0, 3.40)], (0, 0, -1))
            with part('p'):
                for s in (-1, 1):
                    box('door', (0.45 * s, -0.02, z - 0.10), (0.80 * s, 1.08, z - 0.03))
                    for q in (0.2, 0.85): box('iron', (0.44 * s, q, z - 0.03), (0.74 * s, q + 0.04, z - 0.015))


def cap():
    n = 28 if K.LOD == 0 else 12 if K.LOD == 1 else 8
    prof = [(3.62, H - 0.12), (3.42, H + 0.75), (2.75, H + 1.75), (1.65, H + 2.55), (0.55, H + 2.98), (0.0, H + 3.05)]
    if K.LOD == 2: prof = [prof[0], prof[2], prof[5]]
    for i in range(n):
        a, b = TAU * i / n, TAU * (i + 1) / n
        for (r0, y0), (r1, y1) in zip(prof, prof[1:]):
            s = (r0 - r1) / max(math.hypot(r0 - r1, y1 - y0), 1e-6); c = (y1 - y0) / max(math.hypot(r0 - r1, y1 - y0), 1e-6)
            na, nb = (c * math.sin(a), s, c * math.cos(a)), (c * math.sin(b), s, c * math.cos(b))
            tri('shingle', at(a, r0, y0), at(b, r0, y0), at(b, r1, y1), (na, nb, nb)); tri('shingle', at(a, r0, y0), at(b, r1, y1), at(a, r1, y1), (na, nb, na))
        poly('beam', [at(a, 3.62, H - 0.12), at(b, 3.62, H - 0.12), at(b, 2.9, H - 0.1), at(a, 2.9, H - 0.1)], (0, -1, 0))
    # the windshaft and its housing
    box('planks', (-0.75, H - 0.55, 2.2), (0.75, H + 1.15, 3.75), skip='z')
    if K.LOD < 2: poly('roof_b', [(-0.95, H + 1.05, 2.0), (0.95, H + 1.05, 2.0), (0.95, H + 1.2, 4.0), (-0.95, H + 1.2, 4.0)], (0, 1, 0))
    cyl('beam', (0, HUB[1], 3.4), (0, HUB[1], 4.62), 0.24, 10 if K.LOD == 0 else 5)
    # the tail pole that turns the cap, with its stays
    if K.LOD < 2:
        seg = 8 if K.LOD == 0 else 4
        cyl('beam', (0, H + 0.6, -3.2), (0, 1.2, -7.4), 0.14, seg)
        for s in (-1, 1): cyl('beam', (2.4 * s, H + 0.2, -2.2), (0.1 * s, 2.2, -7.0), 0.08, seg)
        cyl('beam', (0, -0.6, -7.5), (0, 1.5, -7.5), 0.13, seg)
        solid((-0.2, -0.5, -7.7), (0.2, 1.5, -7.3))


def sails():
    """Four arms, each with its lattice; drawn at every distance (place.pkg: `sails` in every level)."""
    if K.LOD: return
    with part('sails'):
        x, y, z = HUB
        box('beam', (x - 0.34, y - 0.34, z - 0.18), (x + 0.34, y + 0.34, z + 0.22))
        cyl('iron', (x, y, z + 0.2), (x, y, z + 0.36), 0.2, 10)
        for k in range(4):
            a = 0.5 * math.pi * k + 0.35; u = (math.cos(a), math.sin(a), 0.0); v = (-math.sin(a), math.cos(a), 0.0)
            def P(r, s, d): return (x + u[0] * r + v[0] * s, y + u[1] * r + v[1] * s, z + d)
            def bar(g, r0, s0, r1, s1, w, d0, d1):
                """A lath from (r0, s0) to (r1, s1), w wide, between the depths d0 and d1."""
                L = math.hypot(r1 - r0, s1 - s0); ex, ey = (r1 - r0) / L, (s1 - s0) / L; nx, ny = -ey * w * 0.5, ex * w * 0.5
                q = [(r0 + nx, s0 + ny), (r1 + nx, s1 + ny), (r1 - nx, s1 - ny), (r0 - nx, s0 - ny)]
                poly(g, [P(*c, d1) for c in q], (0, 0, 1)); poly(g, [P(*c, d0) for c in q], (0, 0, -1))
                for i in range(4):
                    c, d = q[i], q[(i + 1) % 4]; f = K.sub(P(0.5 * (c[0] + d[0]), 0.5 * (c[1] + d[1]), 0), P(0.5 * (r0 + r1), 0.5 * (s0 + s1), 0))
                    poly(g, [P(*c, d0), P(*d, d0), P(*d, d1), P(*c, d1)], f)
            bar('beam', 0.2, 0.0, 7.7, 0.0, 0.2, -0.02, 0.18)
            for s in (-0.42, 0.72, 1.36): bar('wood', 1.55, s, 7.62, s, 0.06, 0.03, 0.09)
            r = 1.6
            while r < 7.7: bar('wood', r, -0.45, r, 1.40, 0.055, 0.0, 0.05); r += 0.50
            # its cloth, set on the driving side
            for d, f in ((0.112, 1), (0.106, -1)): poly('linen', [P(1.9, 0.12, d), P(7.4, 0.12, d), P(7.4, 1.34, d), P(1.9, 1.34, d)], (0, 0, f))


def inside():
    if K.LOD: return
    with move(0, 0.18, 0): room()
    with part('door'):
        # hung on its left side: old-mill.logic turns it about (-0.75, 0, 3.86)
        for k in range(5): box('door', (-0.75 + 0.30 * k + 0.005, 0.27, 3.80), (-0.75 + 0.30 * k + 0.295, 2.36, 3.86))
        for y in (0.6, 1.85): box('iron', (-0.74, y, 3.86), (0.55, y + 0.07, 3.875)); box('door', (-0.72, y - 0.05, 3.74), (0.72, y + 0.12, 3.80))
        for z in (3.90, 3.76): cyl('iron', (0.58, 1.25, z), (0.58, 1.12, z), 0.035, 8)
    K.P.col.append('box -0.750 0.000 3.780 0.750 2.360 3.880 prop door')


def room():
    # (its floor lies 24 cm over the ground: the ground's own stones and rills stand up to a hand high)
    # the floor's boards, the ceiling's beams
    n = 26
    for i in range(n):
        a, b = TAU * i / n, TAU * (i + 1) / n
        poly('boards', [(0, 0.06, 0), at(a, 3.6, 0.06), at(b, 3.6, 0.06)], (0, 1, 0)); poly('planks_in', [(0, 3.45, 0), at(a, 3.6, 3.45), at(b, 3.6, 3.45)], (0, -1, 0))
    solid((-3.5, -0.4, -3.5), (3.5, 0.06, 3.5)); solid((-3.5, 3.45, -3.5), (3.5, 3.6, 3.5))
    for x in (-1.7, 0.0, 1.7):
        l = math.sqrt(3.4 ** 2 - x * x); box('beam', (x - 0.11, 3.2, -l), (x + 0.11, 3.46, l))
    # the shaft from above, the stones in their casing
    cyl('beam', (0, 1.2, -0.9), (0, 3.4, -0.9), 0.15, 10); cyl('planks_in', (0, 0.06, -0.9), (0, 0.72, -0.9), 0.98, 18)
    cyl('iron', (0, 0.36, -0.9), (0, 0.42, -0.9), 1.0, 18, caps=False); solid((-0.9, 0.0, -1.8), (0.9, 1.05, 0.0))
    with part('stone'):
        cyl('stone', (0, 0.74, -0.9), (0, 1.02, -0.9), 0.86, 20); cyl('iron', (0, 1.0, -0.9), (0, 1.1, -0.9), 0.2, 8)
        for k in range(4):
            a = TAU * k / 4; box('iron', (0.55 * math.cos(a) - 0.05, 1.0, -0.9 + 0.55 * math.sin(a) - 0.05), (0.55 * math.cos(a) + 0.05, 1.06, -0.9 + 0.55 * math.sin(a) + 0.05))
    with part('p'):
        # the hopper over it, the flour chest, sacks, a bench, a broom, a ladder
        for s in (-1, 1): cyl('beam', (0.85 * s, 0.0, -1.75), (0.85 * s, 2.1, -1.75), 0.05, 6)
        b0, t0 = 1.35, 2.0
        for a, b in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            q = [(0.14 * a[0] - 0.45, b0, -0.9 + 0.14 * a[1]), (0.14 * b[0] - 0.45, b0, -0.9 + 0.14 * b[1]), (0.42 * b[0] - 0.45, t0, -0.9 + 0.42 * b[1]), (0.42 * a[0] - 0.45, t0, -0.9 + 0.42 * a[1])]
            f = (a[0] + b[0], 0, a[1] + b[1]); poly('planks_in', q, f); poly('planks_in', q, K.mul(f, -1))
        box('planks', (-3.0, 0.06, -0.6), (-2.2, 0.75, 0.7), col=True); box('planks', (-3.05, 0.75, -0.65), (-2.15, 0.80, 0.75))
        for i, (x, z, h) in enumerate(((2.35, -1.3, 0.72), (2.75, -0.65, 0.66), (2.15, -0.62, 0.70), (2.5, -0.95, 1.30), (1.85, 1.9, 0.68), (2.35, 1.75, 0.74))):
            y = 0.06 if i != 3 else 0.68; h = h if i != 3 else 0.62
            dome('sack', (x, y, z), 0.31, h, 12, 6); cyl('rope', (x, y + h - 0.10, z), (x, y + h - 0.05, z), 0.10, 8); dome('sack', (x, y + h - 0.06, z), 0.11, 0.13, 8, 3)
        solid((1.8, 0.0, -1.65), (3.05, 1.2, -0.3)); solid((1.55, 0.0, 1.45), (2.65, 0.75, 2.2))
        box('wood', (-2.35, 0.42, 1.55), (-1.05, 0.48, 1.95), col=True)
        for x in (-2.2, -1.2): box('wood', (x - 0.04, 0.06, 1.6), (x + 0.04, 0.42, 1.9))
        for s in (0.0, 0.46): cyl('wood', (-1.5 + s, 0.06, -2.6), (-1.5 + s, 3.45, -3.1), 0.035, 6)
        for k in range(10): cyl('wood', (-1.5, 0.4 + 0.31 * k, -2.65 - 0.046 * k), (-1.04, 0.4 + 0.31 * k, -2.65 - 0.046 * k), 0.022, 5)
        cyl('beam', (1.1, 3.2, 0.9), (1.1, 2.55, 0.9), 0.008, 4); cyl('iron', (1.1, 2.30, 0.9), (1.1, 2.55, 0.9), 0.075, 8, r1=0.045); dome('lampglow', (1.1, 2.33, 0.9), 0.062, 0.18, 8, 4)
    room_light(1.1, 2.3, 0.9, 0.8); room_light(-1.2, 2.3, -0.4, 0.4)


def yard():
    # the shooting game: a stand with its shelf, three steel plates 17 m on, before a bank of straw
    X, Z = 11.0, 6.0
    if K.LOD < 2:
        for x in (-1.3, 1.3):
            for z in (-0.9, 0.9): cyl('beam', (X + x, -0.5, Z + z), (X + x, 2.3 + (0.35 if z < 0 else 0), Z + z), 0.06, 6 if K.LOD == 0 else 4)
        poly('planks', [(X - 1.7, 2.24, Z + 1.3), (X + 1.7, 2.24, Z + 1.3), (X + 1.7, 2.80, Z - 1.3), (X - 1.7, 2.80, Z - 1.3)], (0, 1, 0))
        poly('planks', [(X - 1.7, 2.20, Z + 1.3), (X + 1.7, 2.20, Z + 1.3), (X + 1.7, 2.76, Z - 1.3), (X - 1.7, 2.76, Z - 1.3)], (0, -1, 0))
        box('planks', (X - 1.5, 0.95, Z - 1.15), (X + 1.5, 1.01, Z - 0.7)); box('planks', (X - 1.4, 0.3, Z - 0.98), (X + 1.4, 0.95, Z - 0.93))
    solid((X - 1.5, 0.0, Z - 1.15), (X + 1.5, 1.01, Z - 0.7)); solid((X - 1.7, 2.2, Z - 1.3), (X + 1.7, 2.85, Z + 1.3))
    for x in (-1.3, 1.3):
        for z in (-0.9, 0.9): solid((X + x - 0.07, 0, Z + z - 0.07), (X + x + 0.07, 2.3, Z + z + 0.07))
    for i, x in enumerate((8.6, 11.0, 13.4)):
        z = -11.0; y = 1.0 + 0.25 * i
        if K.LOD < 2: cyl('beam', (x, -0.4, z), (x, y, z), 0.07, 6 if K.LOD == 0 else 4); box('iron', (x - 0.14, y - 0.03, z - 0.07), (x + 0.14, y + 0.02, z + 0.07), fine=True)
        solid((x - 0.08, 0, z - 0.08), (x + 0.08, y, z + 0.08))
        if K.LOD == 0:
            with part('plate%d' % (i + 1)):
                cyl('plate', (x, y + 0.36, z - 0.012), (x, y + 0.36, z + 0.012), 0.34, 24); cyl('plate_mid', (x, y + 0.36, z + 0.012), (x, y + 0.36, z + 0.018), 0.13, 16)
                box('iron', (x - 0.03, y, z - 0.03), (x + 0.03, y + 0.2, z - 0.012))
    # the straw behind
    for r, (y, m) in enumerate(((0.0, 7), (0.85, 6), (1.7, 5))):
        for k in range(m):
            x = 11.0 + (k - 0.5 * (m - 1)) * 1.42 + R.uniform(-0.05, 0.05); z = -14.2 + R.uniform(-0.08, 0.08); a = 0.0
            if K.LOD == 2: continue
            box('straw', (x - 0.69, y - (0.3 if r == 0 else 0), z - 0.45), (x + 0.69, y + 0.84, z + 0.45), batter=0.035)
            if K.LOD == 0:
                for q in (-0.34, 0.34): box('rope', (x + q - 0.012, y + 0.02, z - 0.452), (x + q + 0.012, y + 0.852, z + 0.452), skip='y')
    if K.LOD == 2: box('straw', (6.2, -0.3, -14.65), (15.8, 2.4, -13.75), batter=0.4)
    for r, (y, m) in enumerate(((0.0, 7), (0.85, 6), (1.7, 5))): solid((11.0 - 0.71 * m, y - 0.3, -14.65), (11.0 + 0.71 * m, y + 0.85, -13.75))
    # a cart with its shafts down, millstones against the wall, a trough, a well-worn fence along the road
    if K.LOD < 2:
        with move(-7.6, 0, 3.0, 28):
            box('planks', (-0.85, 0.72, -1.5), (0.85, 0.80, 1.5))
            for s in (-1, 1): box('planks', (0.85 * s, 0.80, -1.5), (0.90 * s, 1.22, 1.5)); cyl('beam', (0.6 * s, 0.70, 1.4), (0.5 * s, 0.12, 3.7), 0.045, 6)
            box('planks', (-0.85, 0.80, -1.5), (0.85, 1.22, -1.45)); cyl('beam', (-1.05, 0.62, -0.1), (1.05, 0.62, -0.1), 0.06, 6)
            for s in (-1, 1):
                n = 18 if K.LOD == 0 else 8
                for i in range(n):
                    a, b = TAU * i / n, TAU * (i + 1) / n; w = 0.035
                    for r, f in ((0.62, 1), (0.52, -1)):
                        p = [(1.0 * s - w, 0.62 + r * math.sin(a), -0.1 + r * math.cos(a)), (1.0 * s + w, 0.62 + r * math.sin(a), -0.1 + r * math.cos(a)), (1.0 * s + w, 0.62 + r * math.sin(b), -0.1 + r * math.cos(b)), (1.0 * s - w, 0.62 + r * math.sin(b), -0.1 + r * math.cos(b))]
                        poly('wood', p, (0, f * math.sin(0.5 * (a + b)), f * math.cos(0.5 * (a + b))))
                    for q in (-1, 1):
                        x = 1.0 * s + q * w; poly('wood', [(x, 0.62 + 0.52 * math.sin(a), -0.1 + 0.52 * math.cos(a)), (x, 0.62 + 0.62 * math.sin(a), -0.1 + 0.62 * math.cos(a)), (x, 0.62 + 0.62 * math.sin(b), -0.1 + 0.62 * math.cos(b)), (x, 0.62 + 0.52 * math.sin(b), -0.1 + 0.52 * math.cos(b))], (q, 0, 0))
                if K.LOD == 0:
                    for i in range(8):
                        a = TAU * i / 8; cyl('wood', (1.0 * s, 0.62, -0.1), (1.0 * s, 0.62 + 0.54 * math.sin(a), -0.1 + 0.54 * math.cos(a)), 0.02, 4, caps=False)
            with part('p'):
                for x, z in ((-0.35, -0.9), (0.3, -0.85), (0.0, -0.3)): dome('linen', (x, 0.80, z), 0.31, 0.7, 12, 5); dome('linen', (x, 1.44, z), 0.1, 0.12, 8, 3)
    solid((-8.7, 0.0, 1.6), (-6.5, 1.2, 4.6))
    for dx, a in ((0.0, 0.16), (0.42, 0.20)):
        if K.LOD < 2:
            c, n = math.cos(a), math.sin(a); b = (-4.75 - dx, 0.66, -1.6)
            cyl('stone', b, (b[0] - 0.24 * c, b[1] + 0.24 * n, b[2]), 0.68, 20 if K.LOD == 0 else 8); cyl('dark', (b[0] - 0.24 * c - 0.003, b[1] + 0.24 * n, b[2]), (b[0] - 0.25 * c, b[1] + 0.25 * n, b[2]), 0.12, 8, fine=True)
    solid((-5.5, 0, -2.3), (-4.6, 1.35, -0.9))
    pts = [(-13.0 + 2.2 * k, 12.6 + 0.35 * math.sin(k * 0.9)) for k in range(13)]
    for k, (x, z) in enumerate(pts):
        if 5 <= k <= 7: continue                      # the way in
        if K.LOD < 2: cyl('logs', (x, -0.6, z), (x + 0.02, 1.12, z), 0.065, 6 if K.LOD == 0 else 4)
        if k + 1 < len(pts) and k + 1 not in (5, 6, 7):
            x1, z1 = pts[k + 1]
            for y in (0.42, 0.86):
                if K.LOD < 2: cyl('logs', (x - 0.12, y + R.uniform(-0.03, 0.03), z), (x1 + 0.12, y + R.uniform(-0.03, 0.03), z1), 0.045, 6 if K.LOD == 0 else 3)
            solid((x, 0, min(z, z1) - 0.07), (x1, 1.1, max(z, z1) + 0.07))
    # the two lanterns by the way in
    for x in (-2.25, 2.25):
        if K.LOD < 2: cyl('beam', (x, -0.5, 12.5), (x, 2.45, 12.5), 0.055, 6 if K.LOD == 0 else 4)
        solid((x - 0.07, 0, 12.43), (x + 0.07, 2.45, 12.57))
        if K.LOD == 0:
            cyl('iron', (x, 2.40, 12.5), (x, 2.44, 12.5), 0.12, 8); cyl('lampglow', (x, 2.44, 12.5), (x, 2.66, 12.5), 0.075, 8); cyl('iron', (x, 2.66, 12.5), (x, 2.80, 12.5), 0.13, 8, r1=0.02)
        light(x, 2.55, 12.5)
    # the way from the road to the door and on to the stand: laid on the land, worn at its edges
    def way(pts, w):
        for (x0, z0), (x1, z1) in zip(pts, pts[1:]):
            L = math.hypot(x1 - x0, z1 - z0); n = max(1, int(L / 1.2)); nx, nz = -(z1 - z0) / L, (x1 - x0) / L
            for i in range(n):
                a, b = i / n, (i + 1) / n
                p, q = (x0 + (x1 - x0) * a, z0 + (z1 - z0) * a), (x0 + (x1 - x0) * b, z0 + (z1 - z0) * b)
                wa, wb = [w * (1 + 0.16 * math.sin(3.1 * v[0] + 2.3 * v[1])) for v in (p, q)]
                poly('track', [(p[0] - nx * wa, 0.11, p[1] - nz * wa), (p[0] + nx * wa, 0.11, p[1] + nz * wa), (q[0] + nx * wb, 0.11, q[1] + nz * wb), (q[0] - nx * wb, 0.11, q[1] - nz * wb)], (0, 1, 0))
                for s in (-1, 1): poly('track', [(p[0] + s * nx * wa, 0.11, p[1] + s * nz * wa), (q[0] + s * nx * wb, 0.11, q[1] + s * nz * wb), (q[0] + s * nx * (wb + 0.5), -0.12, q[1] + s * nz * (wb + 0.5)), (p[0] + s * nx * (wa + 0.5), -0.12, p[1] + s * nz * (wa + 0.5))], (0, 1, 0))
    if K.LOD < 2:
        way([(0, 26), (0, 18), (0, 11), (0, 4.8)], 1.25); way([(0.4, 9.6), (5.0, 8.6), (9.4, 7.9), (11.0, 7.4)], 0.8)
    nograss(-4.3, -4.3, 4.3, 4.3); nograss(-1.2, 4.0, 1.2, 26.0); nograss(9.2, 4.6, 12.8, 7.8); nograss(1.0, 8.6, 5.4, 9.6); nograss(5.0, 7.6, 9.6, 8.8); nograss(5.8, -14.8, 16.2, -13.6)
    shelter(-3.4, -3.4, 3.4, 3.4, 3.45)
    shelter(X - 1.7, Z - 1.3, X + 1.7, Z + 1.3, 2.3)


K.begin('mill')
for K.LOD in (0, 1, 2):
    R.seed(7); K.SET = 's'
    tower(); cap(); sails(); inside(); yard()
K.LOD = 0
K.write_mesh(os.path.join(OUT, 'mill.mesh'), K.P.G.items())
with open(os.path.join(OUT, 'mill.col'), 'w', newline='\n') as f:
    f.write('# the old mill (tools/planet/make_mill_sector.py): what is solid, its lamps, its rooms\n' + '\n'.join(K.P.col) + '\n')
n = {}
for g, v in K.P.G.items(): n[g.split('.')[0]] = n.get(g.split('.')[0], 0) + len(v) // 3
print('mill', ' '.join('%s %d' % kv for kv in sorted(n.items())), '| %d lines of col' % len(K.P.col))

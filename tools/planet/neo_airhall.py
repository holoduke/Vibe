# THE HALL AND THE TOWER OF NEO CITY'S AIRPORT (make_neo.py kit airhall airtower; docs/systems/charter.md "The airport").
#
# ONE ROOF. Two thin shells lie over everything, 276 m from tip to tip. They part along the spine: a lens of glass 150 m long, under it two gardens and a
# pool. Toward the apron the roof comes down in three tongues, one to each gate, low enough to walk under from the jet's stairs to the door; between them
# it rises, so that from inside one looks out under three high arches. Toward the city one wide arch stands over the way in. Its underside is wood, in
# battens that run the length of the building and draw together at both tips; lines of light run with them. Columns grow out of the floor and into it.
#
# HOW HIGH IT IS is one function, under(x, z): the glass, the columns, the battens and the lamps all ask it, so they meet it whatever it is changed to.
#
# THE FRAME here is the airport's own (src/npc/regional.h, npc/charter.cpp): metres from its middle, x east, z south, the runway at x = 0, the stands at
# x = 150 and z = 62, 0, -62. The model itself is made round (CX, 0), where its plot stands (neo_plan.py Airport). What is fixed from outside: the glass before
# the apron at x = 186, a way in at each stand's z - 5, the seats of the flights' passengers (Regional::lounge).
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, room_light, shelter, nograss, solid, add, sub, mul, norm, cross, dot
import highmill_lib as lib
from highmill_lib import tuv, quv, at3, resample, offset, lid, band, beam, up_light, lerp2
import highmill_neon as neon, highmill_street as street
from highmill_neon import media, ribbon, revolve, circle

TAU = K.TAU
CX, HZ, F = 216.0, 138.0, 0.10                                  # the spine; half its length; its floor over the paving
GATES, DOOR, HALL = (62.0, 0.0, -62.0), -5.0, 186.0             # Regional::stand, gate_trip, hallX
EAST, END, BEND = 246.0, 82.0, 30.0                             # the glass toward the city; where its straight sides end; its round ends
BAY = 3.1
ease = lambda t: (lambda v: v * v * (3.0 - 2.0 * v))(min(1.0, max(0.0, t)))
bump = lambda z, c, w: math.exp(-((z - c) / w) ** 2)


# ------------------------------------------------------------------------------------------------ the roof, as numbers
def spine(z): return CX + 5.0 * math.sin(math.pi * z / HZ)      # (a slow S: no two views along it are the same)
def cap(z): return math.sqrt(max(0.0, 1.0 - min(1.0, abs(z) / HZ) ** 3.0))
def west(z): return (40.0 + 15.0 * sum(bump(z, g + DOOR, 8.5) for g in GATES)) * cap(z)
def east(z): return (43.0 + 13.0 * bump(z, 0.0, 27.0)) * cap(z)
def eye(z): return 6.4 * max(0.0, math.cos(math.pi * z / 150.0)) ** 1.25 if abs(z) < 75.0 else 0.0


def under(x, z):
    """The underside of the roof."""
    v = min(1.0, abs(z) / HZ); top = 5.0 + 13.5 * (1.0 - v ** 2.2) + 2.6 * max(0.0, (v - 0.84) / 0.16) ** 2
    d = x - spine(z); w = west(z) if d < 0 else east(z); t = min(1.25, abs(d) / max(w, 0.5))
    rim = 4.6 + 5.6 * (1.0 - v ** 2.5) if d < 0 else 4.9 + 1.8 * (1.0 - v ** 2.5) + 5.2 * bump(z, 0.0, 33.0)
    y = top + (min(rim, top) - top) * t ** 2.1
    if d < 0:                                                    # (the folds that run out into the tongues)
        y -= 5.7 * (1.0 - ease((x - 190.0) / 27.0)) * sum(bump(z, g + DOOR, 6.5 + 0.17 * max(0.0, x - 161.0)) for g in GATES)
    return y


def thick(k): return 0.32 + 0.95 * math.sin(math.pi * min(1.0, max(0.0, k))) ** 0.7
def place(side, k, z):
    """A point of one half (side -1: toward the apron): k 0 at the spine's edge, 1 at the outer one."""
    g, w = eye(z), west(z) if side < 0 else east(z)
    return spine(z) + side * (g + (max(w, g + 0.02) - g) * k)
def skin(side, k, z, up):
    x = place(side, k, z); return (x, under(x, z) + (thick(k) if up else 0.0), z)
def way_up(side, k, z, up):
    e, h = 0.02, 0.4; k0, k1 = max(0.0, k - e), min(1.0, k + e); z0, z1 = max(-HZ + 0.05, z - h), min(HZ - 0.05, z + h)
    n = cross(sub(skin(side, k, z1, up), skin(side, k, z0, up)), sub(skin(side, k1, z, up), skin(side, k0, z, up)))
    if n[1] < 0: n = mul(n, -1)
    return norm(n if up else mul(n, -1))


def lines(n):
    """Where the roof is cut across: closer together at the tips, where it curves."""
    Z = [HZ * math.sin(0.5 * math.pi * (2.0 * i / n - 1.0)) * 0.55 + HZ * (2.0 * i / n - 1.0) * 0.448 for i in range(n + 1)]
    return Z if n < 100 else sorted(Z + [a + (b - a) * t for a, b in zip(Z, Z[1:]) if min(abs(0.5 * (a + b) - g - DOOR) for g in GATES) < 11.0 for t in (1 / 3, 2 / 3)])      # (three times as close in the folds)


# ------------------------------------------------------------------------------------------------ the roof, as a model
def roof():
    nz, nk = ((132, 34), (56, 8), (26, 4))[K.LOD]; Z = lines(nz); nz = len(Z) - 1; S = [0.0]
    for a, b in zip(Z, Z[1:]): S.append(S[-1] + b - a)
    for side in (-1, 1):
        def sheet(up, g):
            P = [[skin(side, j / nk, z, up) for j in range(nk + 1)] for z in Z]; N = [[way_up(side, j / nk, z, up) for j in range(nk + 1)] for z in Z]
            for i in range(nz):
                for j in range(nk):
                    a, b, c, d = (i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)
                    for T in ((a, b, c), (a, c, d)):
                        p = [P[q[0]][q[1]] for q in T]; n = [N[q[0]][q[1]] for q in T]; f = cross(sub(p[1], p[0]), sub(p[2], p[0]))
                        if dot(f, f) < 1e-9: continue
                        t = [(S[q[0]], abs(P[q[0]][q[1]][0] - CX)) for q in T]
                        if dot(f, n[0]) < 0: p, n, t = p[::-1], n[::-1], t[::-1]
                        tuv(g, *p, *t, n)
        sheet(True, 'skin'); sheet(False, 'soffit' if K.LOD == 0 else 'soffit_far')
        # its edges: round, a line of light under the outer one
        for k, o in ((1.0, side), (0.0, -side)):
            for i in range(nz):
                z0, z1 = Z[i], Z[i + 1]
                if k == 0.0 and eye(z0) < 0.05 and eye(z1) < 0.05: continue
                a, b, c, d = skin(side, k, z0, False), skin(side, k, z1, False), skin(side, k, z1, True), skin(side, k, z0, True)
                e = norm(cross(sub(b, a), (0, 1, 0))); e = e if e[0] * o > 0 else mul(e, -1); r = 0.22 if K.LOD == 0 else 0.0
                if K.LOD == 0:
                    m0, m1 = add(mul(add(a, d), 0.5), mul(e, r)), add(mul(add(b, c), 0.5), mul(e, r)); poly('skin', [d, c, m1, m0], add(e, (0, 0.6, 0))); poly('skin', [m0, m1, b, a], add(e, (0, -0.6, 0)))
                    if k == 1.0: q = lambda p, w: add(p, add(mul(e, w), (0, -0.015, 0))); poly('neon_w', [q(a, -0.10), q(b, -0.10), q(b, -0.24), q(a, -0.24)], (0, -1, 0))
                else: poly('skin', [a, b, c, d], e)
        if K.LOD: continue
        # battens: along the building, one line each from tip to tip; between some of them a line of light
        n = 17                                                     # (every second line of the sheet: a line of light lies right on it)
        for m in range(1, n):
            k = m / n; lit = m % 4 == 2; Q = Z[2:-2]
            for z0, z1 in zip(Q, Q[1:]):
                if lit:
                    a, b = add(skin(side, k, z0, False), (0, -0.02, 0)), add(skin(side, k, z1, False), (0, -0.02, 0)); poly('led', [add(a, (-0.05, 0, 0)), add(a, (0.05, 0, 0)), add(b, (0.05, 0, 0)), add(b, (-0.05, 0, 0))], (0, -1, 0)); continue
                with part('p'): beam('oak', skin(side, k, z0, False), skin(side, k, z1, False), (0, -1, 0), 0.10, 0.30)
        # what lies on it: fields of solar cells between the seams
        for i in range(8, nz - 8, 2):
            for j in range(4, nk - 7, 2):
                if (i // 2) % 9 in (0, 1) or abs(Z[i + 1]) > 104 or (side > 0 and abs(Z[i + 1]) < 20 and j > 16): continue
                k0, k1 = (j + 0.08) / nk, (j + 1.92) / nk; R_ = [[add(skin(side, k, z, True), (0, 0.06, 0)) for k in (k0, (j + 1) / nk, k1)] for z in (Z[i] + 0.12, Z[i + 1], Z[i + 2] - 0.12)]
                for u in (0, 1):
                    for v in (0, 1): poly('solar', [R_[u][v], R_[u][v + 1], R_[u + 1][v + 1], R_[u + 1][v]], (0, 1, 0))


def lens():
    """The glass over the opening along the spine: it swells a little, on ribs like a leaf's."""
    n = (50, 24, 10)[K.LOD]; Z = [-74.0 + 148.0 * i / n for i in range(n + 1)]; m = (4, 2, 2)[K.LOD]
    def at(i, j):
        z = Z[i]; g = eye(z) + 0.05; u = 2.0 * j / m - 1.0; x = spine(z) + u * g; y = under(spine(z) + g, z) * (0.5 + 0.5 * u) + under(spine(z) - g, z) * (0.5 - 0.5 * u)
        return (x, y + thick(0) - 0.05 + 0.26 * g * (1.0 - u * u), z)
    for i in range(n):
        for j in range(m): poly('vault' if K.LOD == 0 else 'lens_far', [at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j)], (0, 1, 0))
    if K.LOD: return
    for i in range(1, n):
        for j in range(m): beam('metal_l', at(i, j), at(i, j + 1), (0, 1, 0), 0.09, 0.10, back=True)
    for j in range(1, m):
        for i in range(n): beam('metal_l', at(i, j), at(i + 1, j), (0, 1, 0), 0.07, 0.08, back=True)


def lily(x, z, r0=0.36, r1=4.0, turn=0.0):
    """A column that opens into the roof."""
    n, m = ((12, 48), (4, 8), (2, 5))[K.LOD]; Q = [i / n for i in range(n + 1)]; r = lambda q: r0 + (r1 - r0) * max(0.0, (q - 0.40) / 0.60) ** 2.7 + 0.10 * (1 - q) ** 6
    def at(q, a): w = r(q); X, Z = x + w * math.sin(a), z + w * math.cos(a); return (X, F + q * (under(X, Z) + (0.16 if K.LOD else -0.27) - F), Z)
    def nn(q, a):
        e = 0.02; p = cross(sub(at(q, a + e), at(q, a - e)), sub(at(min(1.0, q + e), a), at(max(0.0, q - e), a))); return norm(p if p[0] * math.sin(a) + p[2] * math.cos(a) > 0 else mul(p, -1))
    for i in range(n):
        for j in range(m):
            a, b = TAU * j / m, TAU * (j + 1) / m; q0, q1 = Q[i], Q[i + 1]; A, B, C, D = at(q0, a), at(q0, b), at(q1, b), at(q1, a); tri('skin_c', A, B, C, (nn(q0, a), nn(q0, b), nn(q1, b))); tri('skin_c', A, C, D, (nn(q0, a), nn(q1, b), nn(q1, a)))
    if K.LOD == 0:                                                 # its rim ends just under the battens, and floats: a line of light goes round behind it
        M = 48; c = lambda w, a, d: (x + w * math.sin(a), under(x + w * math.sin(a), z + w * math.cos(a)) + d, z + w * math.cos(a))
        for j in range(M):
            a, b = TAU * j / M, TAU * (j + 1) / M; o = (math.sin((a + b) / 2), 0, math.cos((a + b) / 2))
            for w0, d0, w1, d1, g, nn_ in ((r1, -0.27, r1 + 0.02, -0.20, 'skin_c', o), (r1 + 0.02, -0.20, r1 - 0.55, -0.20, 'skin_c', (0, 1, 0)), (r1 - 0.55, -0.20, r1 - 0.55, -0.15, 'led', o), (r1 - 0.55, -0.15, r1 - 0.55, 0.10, 'fin_d', o)): poly(g, [c(w0, a, d0), c(w0, b, d0), c(w1, b, d1), c(w1, a, d1)], nn_)
        with move(x, F, z): revolve('metal_d', ((r0 + 0.16, 0.0), (r0 + 0.14, 0.05), (r0 + 0.08, 0.07)), 20); revolve('led', ((r0 + 0.17, 0.012), (r0 + 0.17, 0.03)), 20)
        solid((x - r0 - 0.05, 0, z - r0 - 0.05), (x + r0 + 0.05, F + 3.2, z + r0 + 0.05))


COLUMNS = [(201.0, z, 4.2) for z in (-77.5, -46.5, -15.5, 15.5, 46.5, 77.5)] + [(232.0, z, 4.0) for z in (-77.5, -46.5, -15.5, 15.5, 46.5, 77.5)] + [(181.2, z, 3.2) for z in (-93.0, -31.0, 31.0, 90.0)] + [(257.0, z, 3.2) for z in (-22.0, 22.0)] + [(253.5, z, 2.6) for z in (-60.0, 60.0)] + [(CX, z, 3.4) for z in (-121.0, 121.0)]


# ------------------------------------------------------------------------------------------------ the glass, and the ways in
def line():
    """The glass's line on the floor, from the middle of the south end by the east: every pane's edge a point."""
    a = [(CX + BEND * math.sin(TAU / 4 * i / 14), END + BEND * math.cos(TAU / 4 * i / 14)) for i in range(15)]
    e = [(EAST, BAY * (k + 0.5)) for k in range(25, -27, -1)]; w = [(HALL, DOOR + BAY * (k + 0.5)) for k in range(-25, 28)]
    b = [(CX + BEND * math.sin(TAU / 4 * (1 + i / 14)), -END + BEND * math.cos(TAU / 4 * (1 + i / 14))) for i in range(15)] + [(CX + BEND * math.sin(TAU / 4 * (2 + i / 14)), -END + BEND * math.cos(TAU / 4 * (2 + i / 14))) for i in range(1, 15)]
    c = [(CX + BEND * math.sin(TAU / 4 * (3 + i / 14)), END + BEND * math.cos(TAU / 4 * (3 + i / 14))) for i in range(14)]
    P = a + e + b + w + c; out = []
    for p in P:
        if not out or math.dist(out[-1], p) > 0.25: out.append(p)
    return out


def doors(a, b):
    """Which way in lies between these two panes' edges: a gate's number, 'in' for the city's side; None: glass."""
    m = lerp2(a, b, 0.5)
    if a[0] == b[0] == HALL: return next((str(i + 1) for i, g in enumerate(GATES) if abs(m[1] - g - DOOR) < 0.1), None)
    if a[0] == b[0] == EAST: return 'in' if min(abs(abs(m[1]) - BAY), abs(abs(m[1]) - 20 * BAY)) < 0.1 else None


def glass():
    P = line(); n = len(P)
    if K.LOD:
        k = 3 if K.LOD == 1 else 9; Q = P[::k]
        for i in range(len(Q)):
            a, b = Q[i], Q[(i + 1) % len(Q)]; ya, yb = under(*a), under(*b); u = i * k; quv('hall_far', at3(a, 0), at3(b, 0), at3(b, yb), at3(a, ya), u, u + k, 0.0, 0.5 * (ya + yb) / 4.2)
        return
    for i in range(n):
        a, b = P[i], P[(i + 1) % n]; ya, yb = under(*a) + 0.05, under(*b) + 0.05; L = math.dist(a, b); m = norm((b[0] - a[0], 0.0, b[1] - a[1])); f = (-m[2], 0.0, m[0]); d = doors(a, b); y0 = F + 3.05 if d else F + 0.10
        quad('lob_glass', at3(a, y0), at3(b, y0), at3(b, yb), at3(a, ya))
        o = lib.nrm(P, i); beam('fin', at3(a, F), at3(a, ya), o, 0.075, 0.34, back=True); beam('fin_d', at3(a, F), at3(a, ya), mul(o, -1), 0.05, 0.12, back=True)
        for y in (3.10, 6.2, 9.3, 12.4, 15.5):
            if y < min(ya, yb) - 0.6: beam('fin', at3(a, F + y), at3(b, F + y), f, 0.06, 0.12, back=True)
        if d is None:
            beam('fin_d', at3(a, F + 0.05), at3(b, F + 0.05), f, 0.12, 0.14, back=True)
            for k in range(1 if a[0] == b[0] else 3):
                s = 1 if a[0] == b[0] else 3; p, q = lerp2(a, b, k / s), lerp2(a, b, (k + 1) / s); solid((min(p[0], q[0]) - 0.05, 0, min(p[1], q[1]) - 0.05), (max(p[0], q[0]) + 0.05, F + 4.5, max(p[1], q[1]) + 0.05), see=True)
        else: portal(a, b, m, f, d)


def portal(a, b, m, f, d):
    """A way in: a deep frame of white with a line of light in it; its number, or a line of writing."""
    c = at3(lerp2(a, b, 0.5), F); w = 0.5 * math.dist(a, b); deep = 1.7; H = 3.05
    q = lambda s, y, e: add(add(add(c, mul(m, s)), mul(f, e)), (0, y, 0))
    for s in (1, -1):
        A, B = (w, w - 0.20); E0, E1 = -0.75, deep - 0.75
        for u, k in ((A, 1), (B, -1)): poly('skin', [q(s * u, 0, E0), q(s * u, 0, E1), q(s * u, H if u == B else H + 0.28, E1), q(s * u, H if u == B else H + 0.28, E0)], mul(m, s * k))
        for e, k in ((E0, -1), (E1, 1)): poly('skin', [q(s * A, 0, e), q(s * B, 0, e), q(s * B, H + 0.28, e), q(s * A, H + 0.28, e)], mul(f, k))
        poly('neon_w', [q(s * (B - 0.004), 0.05, 0.30), q(s * (B - 0.004), 0.05, 0.36), q(s * (B - 0.004), H, 0.36), q(s * (B - 0.004), H, 0.30)], mul(m, -s))
        p0, p1 = q(s * A, 0, E0), q(s * B, 0, E1); solid((min(p0[0], p1[0]), 0, min(p0[2], p1[2])), (max(p0[0], p1[0]), F + H, max(p0[2], p1[2])))
        # a leaf of glass, drawn back
        with part('p'):
            for k in (1, -1): poly('rail_glass', [q(s * (B - 0.05), 0.03, 0.02 * k + 0.05), q(s * (B - 0.34), 0.03, 0.02 * k + 0.05), q(s * (B - 0.34), H - 0.05, 0.02 * k + 0.05), q(s * (B - 0.05), H - 0.05, 0.02 * k + 0.05)], mul(f, k))
    for y, k in ((H, -1), (H + 0.28, 1)): poly('skin', [q(-w, y, -0.75), q(w, y, -0.75), q(w, y, deep - 0.75), q(-w, y, deep - 0.75)], (0, k, 0))
    for e, k in ((-0.75, -1), (deep - 0.75, 1)): poly('skin', [q(-w + 0.2, H, e), q(w - 0.2, H, e), q(w - 0.2, H + 0.28, e), q(-w + 0.2, H + 0.28, e)], mul(f, k))
    poly('neon_w', [q(-w + 0.2, H - 0.004, 0.30), q(w - 0.2, H - 0.004, 0.30), q(w - 0.2, H - 0.004, 0.36), q(-w + 0.2, H - 0.004, 0.36)], (0, -1, 0))
    if d == 'in': return
    for e, k in ((deep - 0.75 + 0.012, 1), (-0.75 - 0.012, -1)):    # (the gate's number, to the apron and into the hall)
        poly('sign_y', [q(-0.42, H + 0.42, e - 0.03 * k), q(0.42, H + 0.42, e - 0.03 * k), q(0.42, H + 1.26, e - 0.03 * k), q(-0.42, H + 1.26, e - 0.03 * k)], mul(f, k)); poly('black', [q(-0.42, H + 0.42, e - 0.09 * k), q(0.42, H + 0.42, e - 0.09 * k), q(0.42, H + 1.26, e - 0.09 * k), q(-0.42, H + 1.26, e - 0.09 * k)], mul(f, -k))
        text('ink', d, q(0, H + 0.62, e), mul(m, k), 0.46, 0.5)


# ------------------------------------------------------------------------------------------------ writing: the outlines of the game's own board letters
FONT = {}
def font():
    if not FONT:
        for l in open(os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'levels', 'city', 'signal', 'board.font')):
            w = l.split()
            if w and w[0] == 'glyph': v = list(map(float, w[3:])); FONT[int(w[1])] = (float(w[2]), [(v[i], v[i + 1]) for i in range(0, len(v) - 1, 2)])
    return FONT


def wide(s, cap): return sum(font()[ord(c)][0] for c in s) * cap
def text(g, s, at, right, cap, align=0.0, deep=0.0, side='skin'):
    """Letters `cap` high from `at` on toward `right`, upright; deep: so far they stand out (toward who reads them), with sides."""
    o = norm(cross(right, (0, 1, 0))); o = mul(o, 1.0); x = -align * wide(s, cap); up = (0, 1, 0)
    for c in s:
        adv, T = font()[ord(c)]; p = lambda t, d: add(add(add(at, mul(right, x + t[0] * cap)), (0, t[1] * cap, 0)), mul(o, d))
        for i in range(0, len(T), 3): poly(g, [p(T[i], deep), p(T[i + 1], deep), p(T[i + 2], deep)], o)
        if deep:
            E = {}
            for i in range(0, len(T), 3):
                for a, b in ((T[i], T[i + 1]), (T[i + 1], T[i + 2]), (T[i + 2], T[i])): E.setdefault(tuple(sorted((a, b))), []).append((a, b, T[i:i + 3]))
            for v in E.values():
                if len(v) != 1: continue
                a, b, t = v[0]; m = (sum(q[0] for q in t) / 3 - 0.5 * (a[0] + b[0]), sum(q[1] for q in t) / 3 - 0.5 * (a[1] + b[1])); poly(side, [p(a, 0), p(b, 0), p(b, deep), p(a, deep)], add(mul(right, -m[0]), (0, -m[1], 0)))
        x += adv * cap


# ------------------------------------------------------------------------------------------------ inside
def floor():
    P = line(); n = len(P); c = (CX, F, 0.0); O = offset(P, 0.55)
    if K.LOD: return
    # (cut across every so many metres: one fan of 200 thin triangles from the middle would shimmer)
    W = [p for p in P if p[0] <= CX]; E = [p for p in P if p[0] >= CX]; Z = sorted({round(p[1], 3) for p in P})
    def edge(L, z): return next(a[0] + (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]) for a, b in zip(L, L[1:]) if min(a[1], b[1]) - 1e-4 <= z <= max(a[1], b[1]) + 1e-4 and abs(a[1] - b[1]) > 1e-5) if abs(z) < END + BEND - 0.01 else CX
    W, E = sorted(W, key=lambda p: p[1]), sorted(E, key=lambda p: p[1])
    for z0, z1 in zip(Z, Z[1:]):
        w0, w1, e0, e1 = edge(W, z0), edge(W, z1), edge(E, z0), edge(E, z1); poly('floor_h', [(w0, F, z0), (e0, F, z0), (e1, F, z1), (w1, F, z1)], (0, 1, 0)); solid((min(w0, w1), -0.3, z0), (max(e0, e1), F, z1))
    for i in range(n): a, b, p, q = P[i], P[(i + 1) % n], O[i], O[(i + 1) % n]; poly('band_l', [at3(a, F), at3(b, F), at3(q, 0.0), at3(p, 0.0)], (0, 1, 0))      # (a sill that slopes to the paving: no step)
    # the roof's lines again, inlaid in brass
    for side in (-1, 1):
        for k in (0.0, 0.16, 0.33, 0.5):
            Q = [(place(side, k, z), z) for z in [-100 + 4 * i for i in range(51)]]; Q = [q for q in Q if abs(q[1]) < 100]
            for a, b in zip(Q, Q[1:]):
                if min(abs(a[1]), 99) < 99: poly('metal_b', [(a[0] - 0.03, F + 0.004, a[1]), (a[0] + 0.03, F + 0.004, a[1]), (b[0] + 0.03, F + 0.004, b[1]), (b[0] - 0.03, F + 0.004, b[1])], (0, 1, 0))


def seat(x, z, s=-1):
    """One place in a row: a white shell on a bar, its cushion 0.5 m over the floor; s -1: who sits there looks north."""
    y = F; k = -s
    box('skin', (x - 0.38, y + 0.40, z - k * 0.30), (x + 0.38, y + 0.44, z + k * 0.22))
    box('sofa_n', (x - 0.36, y + 0.44, z - k * 0.28), (x + 0.36, y + 0.50, z + k * 0.18))
    B = [(-0.38, 0.44, 0.20), (0.38, 0.44, 0.20), (0.38, 0.98, 0.34), (-0.38, 0.98, 0.34)]
    poly('sofa_n', [(x + p[0], y + p[1], z + k * p[2]) for p in B], (0, 0.2, -k)); poly('skin', [(x + p[0], y + p[1], z + k * (p[2] + 0.05)) for p in B], (0, -0.2, k)); poly('skin', [(x - 0.38, y + 0.98, z + k * 0.34), (x + 0.38, y + 0.98, z + k * 0.34), (x + 0.38, y + 0.98, z + k * 0.39), (x - 0.38, y + 0.98, z + k * 0.39)], (0, 1, 0))
    for q in (-0.40, 0.38): box('metal_l', (x + q, y + 0.60, z - k * 0.20), (x + q + 0.03, y + 0.63, z + k * 0.22)); box('metal_l', (x + q, y + 0.42, z + k * 0.19), (x + q + 0.03, y + 0.62, z + k * 0.22))


def row(x, z, n, s=-1, w=0.86, table=False):
    """n places side by side from x on."""
    for i in range(n): seat(x + w * i, z, s)
    x0, x1 = x - 0.43, x + w * (n - 1) + 0.43
    box('metal_d', (x0, F + 0.33, z - 0.03), (x1, F + 0.40, z + 0.05))
    for q in (x0 + 0.35, x1 - 0.41): box('metal_d', (q, F, z - 0.02), (q + 0.06, F + 0.35, z + 0.04)); box('metal_d', (q - 0.02, F, z - 0.26), (q + 0.08, F + 0.025, z + 0.28))
    solid((x0, 0, z - 0.30), (x1, F + 0.50, z + 0.24)); solid((x0, 0, z + (0.2 if s < 0 else -0.4)), (x1, F + 0.98, z + (0.4 if s < 0 else -0.2)))
    if table: K.box('oak', (x1 + 0.02, F + 0.46, z - 0.26), (x1 + 0.52, F + 0.50, z + 0.26)); cyl('metal_d', (x1 + 0.27, F, z), (x1 + 0.27, F + 0.46, z), 0.03, 8); cyl('metal_d', (x1 + 0.27, F, z), (x1 + 0.27, F + 0.02, z), 0.2, 14)


def garden(cx, cz, a, b, k):
    """A garden under the glass: a raised bed like a pebble, birches in it, a rim of wood to sit on with light under it."""
    M = 44; P = [(cx + a * math.sin(TAU * i / M), cz + b * math.cos(TAU * i / M)) for i in range(M)]; I = offset(P, -0.62); L = offset(P, -0.12); R = random.Random(k)
    with move(0, F, 0):
        band('skin', L, 0.10, 0.40, 0.0, -0.5, top=False, bottom=True); band('deck', P, 0.40, 0.47, 0.0, -0.62, bottom=True); band('black', offset(P, -0.3), 0.0, 0.10, 0.0, -0.3, top=False, bottom=False); band('neon_w', offset(P, -0.16), 0.355, 0.385, 0.0, -0.02, top=False, bottom=True); lid('moss', I, 0.42)
    K.P.col.append('# (what grows in it: garden.h)')
    for i in range(4): K.P.col.append(plant('mountain_birch' if i % 2 else 'aspen', cx + a * 0.35 * (1 if i % 2 else -1), cz + b * (i - 1.5) / 2.3, F + 0.40, 6.2 + 1.8 * R.random()))
    for i in range(-3, 4):
        for j in range(-9, 10):
            u, v = i * 1.05 + 0.5 * (R.random() - 0.5), j * 1.05 + 0.5 * (R.random() - 0.5); q = math.hypot(u / (a - 0.95), v / (b - 0.95))
            if q < 1: K.P.col.append(plant('boxball' if q > 0.80 else ('grass', 'boxball', 'grass')[int(R.random() * 3)], cx + u, cz + v, F + 0.43, (0.45 + 0.25 * R.random()) if q > 0.8 else 0.7 + 0.4 * R.random()))
    for i in range(-4, 5):
        z0, z1 = b * (i - 0.5) / 4.5, b * (i + 0.5) / 4.5; w = a * math.sqrt(max(0.05, 1 - (max(abs(z0), abs(z1)) / b * 0.96) ** 2)); solid((cx - w, 0, cz + z0), (cx + w, F + 0.47, cz + z1))


def plant(kind, x, z, y, h): p = K.xp((x, y, z)); return 'plant %s %.2f %.2f %.2f %.2f out' % (kind, p[0], p[1], p[2], h)


def pool():
    """The middle of the hall: still water, and over it, down from the glass, rings of light, each a little out of the one before."""
    x, z = spine(0.0), 0.0; r = 4.6
    with move(x, F, z):
        revolve('skin', ((r + 0.55, 0.0), (r + 0.52, 0.34), (r + 0.40, 0.40), (r, 0.40), (r - 0.03, 0.22)), 56); revolve('neon_w', ((r + 0.57, 0.02), (r + 0.57, 0.05)), 56); lid('water', circle(r, 56), 0.30)
    with move(x, 0, z): lid('black', circle(r, 40), F + 0.05)
    for i in range(8): a, b = TAU * i / 8, TAU * (i + 1) / 8; w = (r + 0.5) * math.cos(a), (r + 0.5) * math.sin(a), (r + 0.5) * math.cos(b), (r + 0.5) * math.sin(b); solid((x + min(w[0], w[2], 0), 0, z + min(w[1], w[3], 0)), (x + max(w[0], w[2], 0), F + 0.40, z + max(w[1], w[3], 0)))
    for i in range(9):
        t = i / 8.0; R = 1.1 + 2.3 * math.sin(math.pi * (0.12 + 0.86 * t)); y = 6.0 + 8.8 * t; dx, dz = 0.75 * math.sin(2.4 * t * math.pi), 0.75 * math.cos(2.0 * t * math.pi); n = 48; tilt = 0.16 * math.sin(5.0 * t)
        q = lambda a, w, h: (x + dx + (R + w) * math.sin(a), y + h + tilt * (R + w) * math.sin(a + 1.3 * i), z + dz + (R + w) * math.cos(a))
        for j in range(n):
            a, b = TAU * j / n, TAU * (j + 1) / n
            for g, w0, h0, w1, h1, f in (('metal_l', 0.06, 0.05, 0.06, -0.05, (math.sin(a), 0, math.cos(a))), ('metal_l', -0.06, 0.05, 0.06, 0.05, (0, 1, 0)), ('led', -0.06, -0.05, 0.06, -0.05, (0, -1, 0)), ('led', -0.06, 0.05, -0.06, -0.05, (-math.sin(a), 0, -math.cos(a)))): poly(g, [q(a, w0, h0), q(b, w0, h0), q(b, w1, h1), q(a, w1, h1)], f)
        if i % 3 == 1:
            for j in range(3): a = TAU * (j / 3 + 0.07 * i); p = q(a, 0, 0.05); cyl('metal_l', p, (p[0], under(p[0], p[2]) + 1.2 if abs(p[0] - x) > eye(0) else 19.0, p[2]), 0.008, 4, caps=False)


def desks(x, z, n, word):
    """A check-in: n places at one long counter that bends, belts beside them, a wall of wood behind with what it is in letters."""
    for i in range(n):
        u = (i - (n - 1) / 2.0) * 2.7; bend = 0.030 * u * u
        with move(x - bend, F, z + u, 0):
            box('skin', (0.0, 0.0, -0.72), (0.10, 1.05, 0.72)); box('oak', (-0.62, 1.05, -0.78), (0.18, 1.10, 0.78)); box('neon_c', (0.101, 0.12, -0.70), (0.106, 0.15, 0.70)); box('oak', (-0.55, 0.70, -0.70), (0.0, 0.73, 0.70))
            box('black', (-0.36, 1.18, -0.30), (-0.33, 1.50, 0.26)); cyl('black', (-0.30, 1.10, 0), (-0.32, 1.3, 0), 0.02, 6)
            media('screen_lines', (-0.361, 1.20, -0.28), (-0.361, 1.20, 0.24), (-0.361, 1.48, 0.24), (-0.361, 1.48, -0.28), 3 + i, 9.0, 5.0)
            box('metal_l', (-0.70, 0.0, 0.86), (0.62, 0.34, 1.62)); box('black', (-0.72, 0.34, 0.90), (0.60, 0.36, 1.58)); box('metal_d', (0.62, 0.0, 0.84), (0.66, 0.42, 1.64))
            solid((-0.05, 0, -0.75), (0.15, 1.1, 0.75)); solid((-0.7, 0, 0.84), (0.66, 0.40, 1.64))
            box('metal_d', (-0.05, 1.10, 0.70), (0.0, 2.55, 0.75)); box('black', (-0.10, 2.35, -0.72), (0.02, 2.75, 0.74)); text('ink_w', '%s%d' % (word[-1], i + 1), (0.028, 2.44, 0.0), (0, 0, -1), 0.22, 0.5)
    w = (n * 2.7 + 1.0) / 2; box('oak', (x - 4.1, F, z - w), (x - 3.9, F + 3.0, z + w), col=True); box('black', (x - 4.12, F, z - w - 0.02), (x - 3.88, F + 0.08, z + w + 0.02)); box('neon_w', (x - 3.9, F + 2.94, z - w), (x - 3.87, F + 2.98, z + w)); text('ink_w', word, (x - 3.90, F + 2.15, z), (0, 0, -1), 0.42, 0.5, deep=0.03, side='metal_l')
    media('screen_flow', (x - 4.12, F + 0.9, z - 3.2), (x - 4.12, F + 0.9, z + 3.2), (x - 4.12, F + 2.5, z + 3.2), (x - 4.12, F + 2.5, z - 3.2), 11, 6.4, 1.6)


def lanes(z0, s):
    """Three lanes where bags and people are looked through: belts with a tunnel over them, frames to walk through, a table before and after."""
    for i in range(3):
        z = z0 + s * 3.5 * i
        with move(226.0, F, z):
            for a, b in ((-3.6, -0.9), (0.9, 3.6)): box('metal_l', (a, 0.0, -0.36), (b, 0.62, 0.36)); box('black', (a, 0.62, -0.30), (b, 0.64, 0.30)); [cyl('metal_l', (a + 0.1 + 0.18 * k, 0.655, -0.30), (a + 0.1 + 0.18 * k, 0.655, 0.30), 0.018, 6, caps=False) for k in range(int((b - a) / 0.18))]
            for y0, y1, zz in ((0.0, 0.62, 0.52), (1.14, 1.62, 0.52)): box('skin', (-1.0, y0, -zz), (1.0, y1, zz))
            for q in (1, -1): box('skin', (-1.0, 0.62, q * 0.52), (1.0, 1.14, q * 0.38)); box('black', (q * 0.99, 0.66, -0.38), (q * 1.0, 1.14, 0.38)); box('neon_c', (-0.9, 1.40, q * 0.52), (0.9, 1.44, q * 0.526))
            solid((-3.6, 0, -0.36), (3.6, 0.64, 0.36)); solid((-1, 0, -0.52), (1, 1.62, 0.52))
            for q in (1.05, 2.05): box('skin', (-0.32, 0.0, q), (0.32, 2.15, q + 0.09)); solid((-0.32, 0, q), (0.32, 2.15, q + 0.09))
            box('skin', (-0.32, 2.15, 1.05), (0.32, 2.36, 2.14)); box('neon_g', (-0.325, 0.3, 1.09), (-0.32, 2.1, 1.12)); box('neon_g', (-0.325, 2.20, 1.2), (-0.32, 2.26, 2.0))


def fence(z0, z1):
    """A wall of glass to a man's height and a half: this side the city, that side the flights."""
    n = max(1, round(abs(z1 - z0) / 2.4));
    for i in range(n):
        a, b = z0 + (z1 - z0) * i / n, z0 + (z1 - z0) * (i + 1) / n
        for s in (1, -1): poly('rail_glass', [(226.0, F + 0.05, a), (226.0, F + 0.05, b), (226.0, F + 2.5, b), (226.0, F + 2.5, a)], (s, 0, 0))
        box('fin_d', (225.95, F, a - 0.02), (226.05, F + 2.5, a + 0.02))
    a, b = min(z0, z1), max(z0, z1); box('fin_d', (225.94, F + 2.5, a), (226.06, F + 2.56, b)); box('fin_d', (225.94, F, a), (226.06, F + 0.06, b)); solid((225.9, 0, a), (226.1, F + 2.6, b), see=True)


def board(x, y, z, w, h, s, name):
    """The case of a live flight board, hung from the roof; what it says is written by the game (places/charter_boards.cpp): `mark board`. s 1: read from the east."""
    d = 0.09
    box('black', (x - d, y, z - w / 2), (x + d, y + h, z + w / 2)); box('neon_c', (x - d - 0.005, y - 0.03, z - w / 2), (x + d + 0.005, y, z + w / 2))
    for q in (-0.36, 0.36): t = under(x, z + q * w); box('metal_d', (x - 0.025, y + h, z + q * w - 0.025), (x + 0.025, t + 0.2, z + q * w + 0.025))
    for k in ((1, -1) if s == 0 else (s,)):
        o = K.xp((x + k * (d + 0.006), y, z + k * w / 2)); K.P.col.append('mark board %.3f %.3f %.3f %.4f %s' % (o[0], o[1], o[2], -k * math.pi / 2, name))


def shop(x0, x1, z0, z1, word, tone, seed):
    """A shop without a door: a floor of wood, shelves round it lit from behind, tables with things on them, its name in light."""
    R = random.Random(seed); H = 2.9; s = 1 if x0 > CX else -1
    import highmill_shops as shops
    lid('deck', [(x0, z0), (x0, z1), (x1, z1), (x1, z0)], F + 0.012); box('skin', (x0 - 0.12, F + H, z0 - 0.12), (x1 + 0.12, F + H + 0.34, z1 + 0.12)); box('soffit_d', (x0, F + H - 0.02, z0), (x1, F + H, z1)); band('neon_' + tone, [(x0 - 0.12, z1 + 0.12), (x1 + 0.12, z1 + 0.12), (x1 + 0.12, z0 - 0.12), (x0 - 0.12, z0 - 0.12)], F + H + 0.02, F + H + 0.06, 0.015, 0.0, top=False, bottom=False)
    for x in (x0, x1 - 0.12):
        for z in (z0, z1 - 0.12): box('fin_d', (x, F, z), (x + 0.12, F + H, z + 0.12), col=True)
    bx = x1 if s > 0 else x0
    box('walnut', (bx - 0.06, F, z0), (bx + 0.06, F + H, z1), col=True)
    n = int((z1 - z0 - 0.4) / 1.5); D = 0.40
    for i in range(n):
        a = z0 + 0.2 + i * (z1 - z0 - 0.4) / n; b = a + (z1 - z0 - 0.4) / n - 0.08; u, v = (bx - 0.06 - D, bx - 0.06) if s > 0 else (bx + 0.06, bx + 0.06 + D)
        box('shelf_glow', (v - 0.01 if s > 0 else u, F + 0.4, a), (v if s > 0 else u + 0.01, F + 2.6, b))
        for y in (0.40, 0.92, 1.44, 1.96, 2.48): box('oak', (u, F + y - 0.03, a), (v, F + y, b))
        for y in (0.40, 0.92, 1.44, 1.96):
            z = a + 0.05
            while z < b - 0.12: w, h = 0.09 + 0.10 * R.random(), 0.18 + 0.24 * R.random(); g = ('btl_a', 'btl_o', 'btl_r', 'btl_g', 'btl_b', 'white', 'black', 'pod_o', 'pod_t', 'sofa', 'metal_b')[int(R.random() * 11)]; box(g, (u + 0.05 if s > 0 else v - 0.05 - w, F + y, z), (u + 0.05 + w if s > 0 else v - 0.05, F + y + h, z + w)); z += w + 0.03
        solid((u, 0, a), (v, F + 2.6, b))
    for k in range(int((z1 - z0) / 4.2)):
        z = z0 + 2.4 + 4.2 * k; x = 0.5 * (x0 + x1) - s * 0.6; box('oak', (x - 0.6, F + 0.80, z - 1.0), (x + 0.6, F + 0.86, z + 1.0)); box('skin', (x - 0.45, F, z - 0.8), (x + 0.45, F + 0.80, z + 0.8)); solid((x - 0.6, 0, z - 1.0), (x + 0.6, F + 0.86, z + 1.0))
        for i in range(-2, 3):
            for j in range(-1, 2): h = 0.08 + 0.16 * R.random(); g = ('white', 'pod_t', 'btl_a', 'cloth_i', 'sofa', 'metal_b')[int(R.random() * 6)]; box(g, (x + j * 0.34 - 0.10, F + 0.86, z + i * 0.36 - 0.10), (x + j * 0.34 + 0.10, F + 0.86 + h, z + i * 0.36 + 0.10))
    f = x0 - 0.13 if s > 0 else x1 + 0.13; text('ink_w', word, (f, F + H + 0.07, 0.5 * (z0 + z1)), (0, 0, s), 0.20, 0.5, deep=0.02, side='metal_l')
    room_light(0.5 * (x0 + x1), F + 2.75, 0.5 * (z0 + z1), 0.8, down=True)


def cafe(x, z):
    """A bar one walks round, bottles in a tower of light in its middle; tables about it."""
    P = lib.rounded(2.3, 4.6, 2.2, 9); P = [(x + p[0], z + p[1]) for p in P]; I = offset(P, -0.62)
    band('oak', offset(P, -0.12), F, F + 1.02, 0.0, -0.06, top=False, bottom=False); band('desk', P, F + 1.02, F + 1.09, 0.10, -0.62, bottom=True); band('neon_a', P, F + 0.96, F + 0.99, 0.0, -0.10, top=False, bottom=True); band('skin', I, F, F + 0.86, 0.0, -0.05, top=False, bottom=False)
    for i in range(len(P)): a, b = P[i], P[(i + 1) % len(P)]; solid((min(a[0], b[0]) - 0.1, 0, min(a[1], b[1]) - 0.1), (max(a[0], b[0]) + 0.1, F + 1.09, max(a[1], b[1]) + 0.1))
    for y in (0.95, 1.45, 1.95, 2.45):
        box('metal_l', (x - 0.42, F + y - 0.02, z - 1.7), (x + 0.42, F + y, z + 1.7)); box('shelf_glow', (x - 0.05, F + y, z - 1.65), (x + 0.05, F + y + 0.44, z + 1.65))
        if y < 2.4:
            for i in range(22):
                for s in (1, -1): q = z - 1.6 + 3.2 * i / 21; g = 'btl_' + 'aorgbck'[(i * 5 + int(y * 7) + (s > 0)) % 7]; h = 0.24 + 0.09 * ((i * 7 + s) % 4) / 3; cyl(g, (x + s * 0.24, F + y, q), (x + s * 0.24, F + y + h * 0.62, q), 0.038, 7); cyl(g, (x + s * 0.24, F + y + h * 0.62, q), (x + s * 0.24, F + y + h, q), 0.013, 6)
    box('metal_d', (x - 0.45, F, z - 1.75), (x + 0.45, F + 0.93, z + 1.75), col=True)
    for i in range(18):
        a = TAU * i / 18; p = resample(offset(P, 0.55), 18)[i]; cyl('metal_d', (p[0], F, p[1]), (p[0], F + 0.02, p[1]), 0.20, 14); cyl('metal_d', (p[0], F, p[1]), (p[0], F + 0.70, p[1]), 0.025, 8); cyl('sofa_n', (p[0], F + 0.70, p[1]), (p[0], F + 0.77, p[1]), 0.19, 14, 0.18)
    H = [(x + 3.0 * math.sin(TAU * i / 40), z + 5.3 * math.cos(TAU * i / 40)) for i in range(40)]; band('metal_b', H, F + 3.4, F + 3.52, 0.0, -0.10); band('led', H, F + 3.39, F + 3.40, -0.02, -0.08, top=False)
    for i in range(0, 40, 10): p = H[i]; cyl('metal_d', (p[0], F + 3.5, p[1]), (p[0], under(*p), p[1]), 0.01, 4, caps=False)
    for i, (tx, tz) in enumerate(((-9.0, -5.5), (-9.5, 0.0), (-9.0, 5.0), (8.6, -4.5), (9.4, 0.6), (8.8, 5.6), (-5.4, -9.6), (0.6, -11.6), (6.0, -9.4))):
        u, v = x + tx, z + tz; cyl('metal_d', (u, F, v), (u, F + 0.02, v), 0.27, 18); cyl('metal_d', (u, F, v), (u, F + 0.72, v), 0.035, 8); cyl('oak', (u, F + 0.72, v), (u, F + 0.75, v), 0.40, 24); solid((u - 0.3, 0, v - 0.3), (u + 0.3, F + 0.75, v + 0.3)); cyl('white', (u + 0.14, F + 0.75, v - 0.1), (u + 0.14, F + 0.84, v - 0.1), 0.036, 10, 0.042)
        for s in (1, -1): chair(u + 0.72 * s, v, -90 * s)
    for a, b in ((-6.5, 0.7), (6.5, 0.7)): room_light(x + a, F + 3.3, z + b, 0.8, down=True)


def chair(x, z, deg):
    with move(x, F, z, deg):
        box('oak', (-0.22, 0.43, -0.22), (0.22, 0.47, 0.22)); poly('oak', [(-0.21, 0.52, 0.20), (0.21, 0.52, 0.20), (0.19, 0.84, 0.27), (-0.19, 0.84, 0.27)], (0, 0, -1)); poly('oak', [(-0.21, 0.52, 0.22), (0.21, 0.52, 0.22), (0.19, 0.84, 0.29), (-0.19, 0.84, 0.29)], (0, 0, 1))
        for a in (-0.19, 0.17):
            for b in (-0.19, 0.17): box('metal_d', (a, 0, b), (a + 0.02, 0.43, b + 0.02))
            box('metal_d', (a, 0.43, 0.20), (a + 0.02, 0.86, 0.225))
        solid((-0.22, 0, -0.22), (0.22, 0.47, 0.22))


def inside():
    with part('p'):
        for g in GATES:
            for q in (0, 1): row(HALL + 12.0, g + 1.5 + 3.0 * q, 4)                # (the flights' own passengers: Regional::lounge)
            for q, x, n in ((-20.0, 190.6, 6), (-17.0, 190.6, 6), (17.6, 190.6, 6), (20.6, 190.6, 6)):      # (and everybody else's)
                if abs(g + q) > 84: continue
                row(x, g + q, n, table=True)
            board(HALL + 1.55, F + 4.25, g + DOOR, 3.4, 0.95, 1, 'gate%d' % (GATES.index(g) + 1))
        board(228.5, F + 4.2, 0.0, 9.6, 3.0, 0, 'all'); board(228.5, F + 4.2, 32.0, 6.4, 2.0, 1, 'few'); board(228.5, F + 4.2, -32.0, 6.4, 2.0, 1, 'few')
        garden(spine(31.0), 31.0, 4.6, 13.5, 1); garden(spine(-31.0), -31.0, 4.6, 13.5, 2); pool()
        desks(238.5, 30.0, 5, 'CHECK-IN A'); desks(238.5, -30.0, 5, 'CHECK-IN B')
        lanes(49.5, 1); lanes(-58.0, 1)
        for a, b in ((8.0, 47.6), (60.8, 109.6), (-8.0, -44.4), (-58.9, -109.6), (-3.0, 3.0)): fence(a, b)
        shop(233.0, 241.0, 66.0, 80.0, 'NORTHBOUND BOOKS', 'a', 5); shop(233.0, 241.0, -80.0, -66.0, 'DUTY FREE', 'c', 9)
        cafe(CX - 1.0, -88.0)
        # what tells the way
        for x, z, w in ((229.0, 54.5, 'Gates 1 - 3'), (229.0, -54.5, 'Gates 1 - 3')): sign(x, z, w)
        for z in (31.0, -31.0): sign(207.0, z, 'Gate 1' if z > 0 else 'Gate 3', 3.4)
        for s in (1, -1):
            nest(199.5, 31.0 * s); [kiosk(241.5, s * (8.0 + 1.7 * i)) for i in range(4)]; trolleys(243.6, s * 52.0)
            for z in (12.0, 48.0, 74.0): bin_(191.0 if z < 40 else 209.5, s * z)
        for z in (105.0,): nest(200.0, z - 11.5, 1.9)
        info(237.0, 0.0)
        for g in GATES:
            for q in (-18.5, 19.1):
                if abs(g + q) < 84: rug_(192.9, g + q, 3.9, 3.0)
            rug_(HALL + 13.3, g + 3.0, 2.7, 3.0); desk_(190.2, g + DOOR + 4.4)
        # a whale swims along the south end
        whale()
    for z in [-96 + 19.2 * i for i in range(11)]:
        for x in (194.0, 209.0 if abs(z) > 60 else 206.0, 238.0): room_light(x, min(under(x, z) - 0.6, 7.6), z, 1.7, down=True)


def rug_(x, z, hx, hz): P = lib.rounded(hx, hz, 1.3, 6); lid('carpet_n', [(x + p[0], z + p[1]) for p in P], F + 0.006); band('metal_b', [(x + p[0], z + p[1]) for p in P], F, F + 0.008, 0.03, 0.0, bottom=False)


def nest(x, z, r=2.5):
    """A round sofa with a way into it, a tree in its middle."""
    n = 40; A = [TAU * (0.10 + 0.80 * i / n) - TAU / 4 for i in range(n + 1)]; q = lambda a, w, y: (x + w * math.cos(a) * (1 if x < CX else -1) * -1, F + y, z + w * math.sin(a))
    prof = (('skin', 0.0, 0.0, 0.0, 0.30), ('sofa_n', 0.02, 0.30, 0.0, 0.46), ('sofa_n', 0.0, 0.46, 0.62, 0.44), ('sofa_n', 0.62, 0.44, 0.76, 0.92), ('sofa_n', 0.76, 0.92, 0.92, 0.92), ('skin', 0.92, 0.92, 0.86, 0.0))
    for g, w0, y0, w1, y1 in prof:
        for i in range(n):
            a, b = A[i], A[i + 1]; m = 0.5 * (a + b); d = (w1 - w0, y1 - y0); o = q(m, 1.0, 0.0); u = norm(sub(o, (x, F, z))); f = add(mul(u, -d[1]), (0, d[0], 0))
            poly(g, [q(a, r + w0, y0), q(b, r + w0, y0), q(b, r + w1, y1), q(a, r + w1, y1)], f)
    for a in (A[0], A[-1]): poly('skin', [q(a, r, 0), q(a, r + 0.86, 0), q(a, r + 0.92, 0.92), q(a, r + 0.76, 0.92), q(a, r + 0.62, 0.45), q(a, r, 0.46)], sub(q(a - (0.1 if a == A[0] else -0.1), r, 0), q(a, r, 0)))
    for i in range(0, n, 4): a, b = q(A[i], r, 0), q(A[min(n, i + 4)], r + 0.92, 0); c = q(A[i], r + 0.92, 0); solid((min(a[0], b[0], c[0]), 0, min(a[2], b[2], c[2])), (max(a[0], b[0], c[0]), F + 0.5, max(a[2], b[2], c[2])))
    with move(x, F, z): revolve('skin', ((0.55, 0.0), (0.78, 0.5), (0.74, 0.54), (0.66, 0.50)), 28); lid('soil', circle(0.68, 20), 0.47); revolve('neon_w', ((0.56, 0.01), (0.565, 0.035)), 28)
    K.P.col.append(plant('aspen', x, z, F + 0.45, 4.6 if r > 2 else 3.8)); solid((x - 0.6, 0, z - 0.6), (x + 0.6, F + 0.54, z + 0.6))
    for i in range(7): a = TAU * i / 7; K.P.col.append(plant('grass', x + 0.45 * math.cos(a), z + 0.45 * math.sin(a), F + 0.46, 0.5))


def kiosk(x, z):
    """Where one checks in oneself: a leaning white stem with a screen, to the door."""
    S = [(-0.16, 0.0), (0.16, 0.0), (0.05, 1.18), (-0.02, 1.52), (-0.10, 1.52), (-0.10, 1.18)]
    for s in (1, -1): poly('skin', [(x + p[0], F + p[1], z + 0.25 * s) for p in S], (0, 0, s))
    for a, b, g in ((S[1], S[2], 'skin'), (S[2], S[3], 'black'), (S[3], S[4], 'skin'), (S[4], S[0], 'skin')): poly(g, [(x + a[0], F + a[1], z - 0.25), (x + b[0], F + b[1], z - 0.25), (x + b[0], F + b[1], z + 0.25), (x + a[0], F + a[1], z + 0.25)], (b[1] - a[1], a[0] - b[0], 0))
    media('screen_lines', (x + 0.045, F + 1.21, z + 0.22), (x + 0.045, F + 1.21, z - 0.22), (x - 0.012, F + 1.49, z - 0.22), (x - 0.012, F + 1.49, z + 0.22), int(abs(z)), 7.0, 5.0)
    box('neon_c', (x + 0.13, F + 0.06, z - 0.2), (x + 0.155, F + 0.08, z + 0.2)); box('black', (x + 0.06, F + 0.92, z - 0.12), (x + 0.14, F + 0.98, z + 0.12)); solid((x - 0.16, 0, z - 0.25), (x + 0.16, F + 1.5, z + 0.25))


def trolleys(x, z):
    """Luggage trolleys pushed into one another."""
    for i in range(7):
        q = z + 0.32 * i; s = lambda a, b, r=0.014, g='metal_l': cyl(g, (x + a[0], F + a[1], q + a[2]), (x + b[0], F + b[1], q + b[2]), r, 6, caps=False)
        for e in (0.27, -0.27): s((e, 0.14, -0.45), (e, 0.16, 0.30)); s((e, 0.16, 0.30), (e, 1.0, 0.42)); cyl('black', (x + e - 0.02, F + 0.06, q - 0.38), (x + e + 0.02, F + 0.06, q - 0.38), 0.06, 10); cyl('black', (x + e - 0.02, F + 0.08, q + 0.26), (x + e + 0.02, F + 0.08, q + 0.26), 0.08, 10)
        s((-0.27, 1.0, 0.42), (0.27, 1.0, 0.42), 0.02, 'pod_o'); s((-0.27, 0.62, 0.36), (0.27, 0.62, 0.36)); s((-0.27, 0.14, -0.45), (0.27, 0.14, -0.45))
        for k in range(5): s((-0.27 + 0.11 * k + 0.05, 0.15, -0.45), (-0.27 + 0.11 * k + 0.05, 0.16, 0.30), 0.008)
    solid((x - 0.3, 0, z - 0.46), (x + 0.3, F + 1.0, z + 0.32 * 6 + 0.45))


def bin_(x, z):
    with move(x, F, z):
        for i, g in enumerate(('pod_t', 'pod_o', 'black')): box('metal_l', (-0.6 + 0.41 * i, 0, -0.2), (-0.21 + 0.41 * i, 0.95, 0.2)); box(g, (-0.6 + 0.41 * i, 0.95, -0.2), (-0.21 + 0.41 * i, 1.0, 0.2)); box('black', (-0.52 + 0.41 * i, 0.72, 0.2), (-0.29 + 0.41 * i, 0.82, 0.206))
        solid((-0.6, 0, -0.2), (0.61, 1.0, 0.2))


def desk_(x, z):
    """The desk at a gate."""
    P = [(x + p[0], z + p[1]) for p in lib.rounded(0.42, 1.0, 0.4, 7)]
    band('skin', P, F + 0.08, F + 1.02, 0.0, -0.05, top=False, bottom=False); band('oak', P, F + 1.02, F + 1.08, 0.06, -0.4, bottom=True); lid('oak', offset(P, -0.3), F + 1.075); band('black', offset(P, -0.06), F, F + 0.08, 0.0, -0.05, top=False, bottom=False); band('neon_c', P, F + 0.10, F + 0.125, 0.004, -0.02, bottom=False)
    box('black', (x - 0.02, F + 1.16, z - 0.28), (x + 0.02, F + 1.46, z + 0.24)); cyl('black', (x, F + 1.08, z), (x, F + 1.2, z), 0.02, 6); solid((x - 0.42, 0, z - 1.0), (x + 0.42, F + 1.08, z + 1.0))


def info(x, z):
    """The desk in the middle of the way in: a ring of white, a ring of light over it, an i."""
    n = 40; A = [TAU * (0.07 + 0.86 * i / n) for i in range(n + 1)]; q = lambda a, w, y: (x - w * math.cos(a), F + y, z + w * math.sin(a))
    for i in range(n):
        a, b = A[i], A[i + 1]; m = 0.5 * (a + b); o = (-math.cos(m), 0, math.sin(m))
        for g, w0, y0, w1, y1, f in (('skin', 1.75, 0.0, 1.95, 1.06, add(o, (0, -0.2, 0))), ('oak', 2.0, 1.06, 2.0, 1.12, o), ('oak', 2.0, 1.12, 1.35, 1.12, (0, 1, 0)), ('oak', 2.0, 1.06, 1.9, 1.06, (0, -1, 0)), ('skin', 1.45, 0.0, 1.35, 1.12, mul(o, -1)), ('neon_w', 1.78, 0.05, 1.785, 0.09, o)): poly(g, [q(a, w0, y0), q(b, w0, y0), q(b, w1, y1), q(a, w1, y1)], f)
    for a in (A[0], A[-1]): poly('skin', [q(a, 1.45, 0), q(a, 1.75, 0), q(a, 1.95, 1.06), q(a, 1.35, 1.12)], sub(q(a + (-0.1 if a == A[0] else 0.1), 1.6, 0), q(a, 1.6, 0)))
    for i in range(0, n, 5): a, b = q(A[i], 1.4, 0), q(A[min(n, i + 5)], 1.95, 0); c = q(A[i], 1.95, 0); solid((min(a[0], b[0], c[0]), 0, min(a[2], b[2], c[2])), (max(a[0], b[0], c[0]), F + 1.12, max(a[2], b[2], c[2])))
    for a in (1.9, 3.14, 4.4): p = q(a, 1.62, 1.18); box('black', (p[0] - 0.02, p[1], p[2] - 0.2), (p[0] + 0.02, p[1] + 0.3, p[2] + 0.2))
    with move(x, F + 3.5, z): revolve('metal_l', ((1.6, 0.0), (1.9, 0.0), (1.95, 0.12), (1.55, 0.12), (1.6, 0.0)), 48); revolve('led', ((1.62, -0.006), (1.88, -0.006))[::-1], 48)
    for i in range(3): a = TAU * i / 3; p = (x + 1.75 * math.cos(a), F + 3.6, z + 1.75 * math.sin(a)); cyl('metal_l', p, (p[0], under(p[0], p[2]) + 0.1, p[2]), 0.01, 4, caps=False)
    for k in (1, -1): text('sign_y', 'i', (x + 0.07 * k, F + 3.75, z), (0, 0, -k), 0.9, 0.5, deep=0.07, side='sign_y')
    room_light(x, F + 3.3, z, 0.9, down=True)


def sign(x, z, words, y=3.1, s=0):
    w = wide(words, 0.30) + 0.5; box('sign_y', (x - 0.05, F + y, z - w / 2), (x + 0.05, F + y + 0.62, z + w / 2))
    for q in (-0.4, 0.4): box('metal_d', (x - 0.015, F + y + 0.62, z + q * w - 0.015), (x + 0.015, under(x, z + q * w) + 0.1, z + q * w + 0.015))
    for k in (1, -1): text('ink', words, (x + k * 0.056, F + y + 0.16, z), (0, 0, -k), 0.30, 0.5)


def whale():
    """A wall of film across the south end, bent like the glass behind it."""
    n = 14; R = 26.0; W = 25.0; H = W * 1088 / 1920; y0 = F + 1.0; c = (CX, 74.0 + 2.0); A = lambda t: (t - 0.5) * W / R
    H = min(H, 9.6); W = H * 1920 / 1088; a0 = lambda i: (i / n - 0.5) * W / R; p = lambda i, y, r=0.0: (c[0] - (R + r) * math.sin(a0(i)), y, c[1] + (R + r) * math.cos(a0(i)))
    for i in range(n):
        lib.quv('film_whale', p(i, y0), p(i + 1, y0), p(i + 1, y0 + H), p(i, y0 + H), i / n, (i + 1) / n, 0.0, 1.0)
        o = (math.sin(a0(i + 0.5)), 0, math.cos(a0(i + 0.5))); q = [p(i, 0, 0.25), p(i + 1, 0, 0.25)]
        poly('black', [(q[0][0], F, q[0][2]), (q[1][0], F, q[1][2]), (q[1][0], y0 + H + 0.3, q[1][2]), (q[0][0], y0 + H + 0.3, q[0][2])], (-o[0], 0, o[2]))
        for ya, yb in ((F, y0), (y0 + H, y0 + H + 0.3)): poly('black', [p(i, ya, -0.02), p(i + 1, ya, -0.02), p(i + 1, yb, -0.02), p(i, yb, -0.02)], (o[0], 0, -o[2]))
        a, b = p(i, 0, -0.1), p(i + 1, 0, 0.3); solid((min(a[0], b[0]), 0, min(a[2], b[2])), (max(a[0], b[0]), y0 + H + 0.3, max(a[2], b[2])))
    if K.LOD == 0:                                               # (the floor before it in the water's blue)
        q, r = K.xp((CX, y0 + 3.4, c[1] + R - 1.6)), norm(K.rot((0, -0.55, -1))); K.P.col.append('lightin %.2f %.2f %.2f 1.8 spot %.3f %.3f %.3f 34 84 night reach 30 colour 0.34 0.72 1.1' % (*q, *r))


# ------------------------------------------------------------------------------------------------ who is in it
def people(q, node, link, out):
    """The ways through the hall, for make_neo.py `nav` (its first four doors are this hall's): in by the city's side, past the desks, through the lanes, on to the gates, the cafe and the whale;
    seats, and where one stands and looks. The flights' own passengers are not of these (npc/charter.cpp)."""
    ox = CX - next(p[1][0] for p in q.plots if p[0] == 'airhall'); at = lambda n, x, z: node(n, x - ox, F, z)
    def row_(name, x, Z, way):
        for i, z in enumerate(Z): at('%s%d' % (name, i), x, z)
        for i in range(len(Z) - 1): link('%s%d' % (name, i), '%s%d' % (name, i + 1))
        return dict((z, '%s%d' % (name, i)) for i, z in enumerate(Z))
    def spot(kind, x, z, yaw, more=''): out.append('spot %s %.2f %.2f %.2f %.2f%s' % (kind, x - ox, F, z, yaw, more))
    A = row_('ha', 242.5, [-62, -51, -40, -22, -12, -BAY, BAY, 12, 22, 40, 52, 62], 0)
    for k, z in enumerate((BAY, -BAY, 62, -62)): link('d%d' % k, A[z])
    C = row_('hc', 230.6, [-62.5, -52.95, -41.0, -22.0, -5.5, 5.5, 22.0, 41.0, 51.05, 62.5], 0)
    for a, b in ((-51, -52.95), (52, 51.05), (-12, -5.5), (12, 5.5)): link(A[a], C[b])
    H = row_('hh', 206.6, [-72, -57, -40, -26, -10, 4, 18, 26, 40, 51.05, 72, 88], 0)
    for z, h in ((-52.95, -57), (51.05, 51.05)): n = 'hl%d' % (z > 0); at(n, 220.8, z); link(C[z], n); link(n, H[h])                          # (through the frame between two belts)
    at('hw0', 216.0, 86.0); link('hw0', H[88]); at('hw1', 212.0, 92.0); link('hw1', 'hw0'); at('hk0', 206.6, -79.5); link('hk0', H[-72]); at('hk1', 211.5, -81.0); link('hk1', 'hk0')
    k = 0
    for g in GATES:                                               # to the seats before each gate
        for z, sgn in ((g - 21.1, 1), (g - 18.1, 1), (g + 16.5, 1), (g + 19.5, 1)):
            if abs(z) > 84: continue
            h = min(H, key=lambda v: abs(v - z)); a, b, c = 'hs%da' % k, 'hs%db' % k, 'hs%dc' % k; at(a, 197.3, z); at(b, 194.0, z); at(c, 191.4, z); link(H[h], a); link(a, b); link(b, c); k += 1
            for i, x in enumerate((190.6 + 0.86 * j for j in range(6))):
                if (i * 7 + k * 3) % 5 < 2: out.append('seat bench %.2f %.2f %.2f 0' % (x - ox, F + 0.50, z + 1.1))
    for x, z, y in ((215.0, 84.6, math.pi), (217.4, 85.2, math.pi), (213.2, 87.4, 2.9)): spot('terrace', x, z, y, '  %.2f 5 %.2f' % (CX - ox, 101.0))          # (before the whale)
    for z in (4.0, -4.2): spot('terrace', 231.6, z, -math.pi / 2, '  %.2f 5.7 0' % (228.5 - ox))                                                                     # (under the great board)
    for x, z in ((240.6, 20.0), (207.6, 4.0), (208.0, -26.0), (231.4, -22.0)):
        for a in (0.3, 3.4): spot('group', x + 0.5 * math.sin(a), z - 0.5 * math.cos(a), a + math.pi)
    spot('gate', 190.4, 9.0, -math.pi / 2)                        # (the charter's passengers are in this world too: npc.cpp)
    spot('sweep', 207.4, 19.0, 0.0); spot('sweep', 231.2, 41.6, 1.0)
    for x, z, y in ((211.0, -82.4, 0.2), (212.2, -82.0, -0.1)): spot('terrace', x, z, y, '  %.2f 1.5 -88' % (CX - 1 - ox))                                       # (at the bar)


# ------------------------------------------------------------------------------------------------ outside: its name
def name():
    if K.LOD == 2: return
    for s, z, t in ((1, 0.0, 'NEO CITY'),):
        x = spine(0) + east(0) - 1.6; y = min(under(x, q) for q in (-8, 0, 8)) + 0.9; cap = 1.9; w = wide(t, cap)
        if K.LOD == 0: text('sign_w', t, (x, y + 0.35, z), (0, 0, -s), cap, 0.5, deep=0.28, side='metal_d'); box('metal_d', (x - 0.05, y + 0.25, z - w / 2 - 0.3), (x + 0.12, y + 0.33, z + w / 2 + 0.3)); [box('metal_d', (x, y - 1.0, z + q * w - 0.04), (x + 0.08, y + 0.3, z + q * w + 0.04)) for q in (-0.45, -0.15, 0.15, 0.45)]
        else: poly('sign_w', [(x + 0.2, y + 0.7, z + w / 2), (x + 0.2, y + 0.7, z - w / 2), (x + 0.2, y + 1.3, z - w / 2), (x + 0.2, y + 1.3, z + w / 2)], (1, 0, 0))
    for z in (28.0, -33.0):                                      # (to the runway, over the arches between the gates)
        x = spine(z) - west(z) + 1.6; t = 'NEO CITY'; cap = 1.7; w = wide(t, cap); y = max(under(x, z + q) for q in (-w / 2, 0, w / 2)) + 0.7
        if K.LOD == 0: text('sign_w', t, (x, y + 0.3, z), (0, 0, 1), cap, 0.5, deep=0.28, side='metal_d'); box('metal_d', (x - 0.12, y + 0.2, z - w / 2 - 0.3), (x + 0.05, y + 0.28, z + w / 2 + 0.3)); [box('metal_d', (x - 0.08, y - 1.6, z + q * w - 0.04), (x, y + 0.25, z + q * w + 0.04)) for q in (-0.45, -0.15, 0.15, 0.45)]
        else: poly('sign_w', [(x - 0.2, y + 0.7, z - w / 2), (x - 0.2, y + 0.7, z + w / 2), (x - 0.2, y + 1.3, z + w / 2), (x - 0.2, y + 1.3, z - w / 2)], (-1, 0, 0))


def airhall():
    """The whole of it."""
    lib.DOORS.clear()
    with move(-CX, 0, 0):
        roof(); lens(); glass(); floor(); name()
        for x, z, r in COLUMNS: lily(x, z, 0.36 if x != CX else 0.42, r)
        if K.LOD == 0:
            inside()
            for g in GATES:                                       # the ways to the jets: a line of light either side, one of brass, lamps under the tongue
                z = g + DOOR
                for s in (1, -1): box('metal_d', (163.0, 0, z + s * 2.25 - 0.06), (185.0, 0.05, z + s * 2.25 + 0.06)); box('neon_c', (163.0, 0.05, z + s * 2.25 - 0.02), (185.0, 0.065, z + s * 2.25 + 0.02))
                for x in (166.0, 173.0, 180.0): light(x, under(x, z) - 0.25, z)
                for s in (1, -1): prop(164.6, z + s * 3.4, z + s * 1.2)
            shelter(HALL, -END - 20, EAST, END + 20, 4.0); [shelter(163.0, g + DOOR - 5.0, HALL, g + DOOR + 5.0, 3.6) for g in GATES]
            for z in (-24.0, -8.0, 8.0, 24.0): light(262.0, under(262.0, z) - 0.3, z)
        for z in (BAY, -BAY, 20 * BAY, -20 * BAY): lib.DOORS.append(((EAST - CX, 0, z), (1, 0, 0), 3.0))      # (in the model's own frame)


def prop(x, z0, z1):
    """What holds a tongue's tip up: a slender leg that leans in."""
    a, b = (x, 0.0, z0), (x + 0.6, under(x + 0.6, z1) + 0.1, z1)
    cyl('skin_c', a, b, 0.10, 12, 0.07); cyl('metal_d', (x, 0, z0), (x, 0.03, z0), 0.22, 16); s = 1 if z1 > z0 else -1; solid((x - 0.12, 0, z0 - 0.12 * s), (x + 0.3, 2.2, z0 + 0.7 * s))


# ------------------------------------------------------------------------------------------------ the tower
TOP = 43.0                                                      # the floor of its cab
def airtower():
    """Three leaves that grow out of the ground, wind round each other once and open under a ring of glass."""
    m, n = ((54, 44), (24, 12), (9, 5))[K.LOD]
    def radius(q): return 3.0 + 3.6 * (1 - ease(q / 0.55)) ** 1.6 + 4.6 * ease((q - 0.70) / 0.30) ** 1.9
    def at(q, a):
        t = a + 2.3 * q; lobe = 0.5 + 0.5 * math.cos(3 * a); k = 0.42 * (1 - 0.55 * ease((q - 0.75) / 0.25)); r = radius(q) * (1.0 - k * (1 - lobe) ** 1.5); return (r * math.sin(t), q * TOP, r * math.cos(t))
    def nn(q, a):
        e = 0.01; p = cross(sub(at(q, a + e), at(q, a - e)), sub(at(min(1, q + e), a), at(max(0, q - e), a))); c = at(q, a); return norm(p if p[0] * c[0] + p[2] * c[2] > 0 else mul(p, -1))
    N = {(i, j): nn(i / n, TAU * j / m) for i in range(n + 1) for j in range(m)}
    for i in range(n):
        for j in range(m):
            k = (j + 1) % m; A, B, C, D = at(i / n, TAU * j / m), at(i / n, TAU * k / m), at((i + 1) / n, TAU * k / m), at((i + 1) / n, TAU * j / m)
            valley = K.LOD == 0 and abs((j + 0.5) % 18 - 9.0) < 1.6                       # (between two leaves: dark, a line of light down the middle)
            g = 'fin_d' if valley else 'skin'; tri(g, A, B, C, (N[i, j], N[i, k], N[i + 1, k])); tri(g, A, C, D, (N[i, j], N[i + 1, k], N[i + 1, j]))
    if K.LOD < 2:
        for s in range(3):
            P = [at(i / n, TAU * (s + 0.5) / 3) for i in range(1, n)]; O = [nn(i / n, TAU * (s + 0.5) / 3) for i in range(1, n)]
            for a, b, o in zip(P, P[1:], O): beam('neon_w', add(a, mul(o, 0.02)), add(b, mul(o, 0.02)), o, 0.12 if K.LOD == 0 else 0.3, 0.05)
    s = (48, 20, 10)[K.LOD]; C = lambda r: circle(r, s)
    with move(0, TOP, 0):
        revolve('skin', ((7.55, 0.0), (8.3, 0.35), (8.4, 0.75), (8.05, 1.0)), s); lid('soffit_d', C(7.55), 0.0, up=False); lid('floor_c', C(8.0), 0.9)
        # the cab: glass that leans out, a roof like a disc with a ring of light round it
        G, H = C(7.4), C(8.5); k = s // 24 or 1
        for i in range(0, s):
            j = (i + 1) % s; a, b, c, d = at3(G[i], 1.0), at3(G[j], 1.0), at3(H[j], 4.7), at3(H[i], 4.7)
            quad('lob_glass', a, b, c, d) if K.LOD == 0 else quv('glass_far', a, b, c, d, i, i + 1, 0, 1)
            if K.LOD == 0 and i % 2 == 0: beam('fin_d', a, d, norm(at3(G[i], 0)), 0.07, 0.10, back=True)
        revolve('skin', ((8.3, 4.7), (9.9, 4.95), (10.1, 5.15), (9.8, 5.4), (6.0, 6.1), (2.2, 6.5), (0.01, 6.6)), s); lid('soffit_d', C(9.4), 4.72, up=False)
        revolve('neon_w', ((10.0, 4.98), (10.13, 5.08)), s)
        if K.LOD < 2: revolve('neon_c', ((8.42, 0.50), (8.44, 0.62)), s)
        cyl('metal_l', (0, 6.5, 0), (0, 13.5, 0), 0.16, 8 if K.LOD == 0 else 4, 0.05, caps=False); box('warn', (-0.2, 13.4, -0.2), (0.2, 13.8, 0.2))
        if K.LOD == 0:
            for i in range(3): a = TAU * i / 3 + 0.4; x, z = 3.2 * math.sin(a), 3.2 * math.cos(a); cyl('metal_l', (x, 6.3, z), (x, 7.3, z), 0.05, 6); revolve_at('white', (x, 7.3, z), ((0.05, 0.0), (0.42, 0.08), (0.46, 0.35), (0.2, 0.6), (0.01, 0.64)), 18)
            with part('p'):
                # who works there: a ring of desks with screens, one desk in the middle
                R = circle(6.3, 48); Q = circle(5.4, 48)
                for i in range(48):
                    if i % 12 in (0, 11): continue
                    j = (i + 1) % 48; poly('oak', [at3(R[i], 1.72), at3(R[j], 1.72), at3(Q[j], 1.66), at3(Q[i], 1.66)], (0, 1, 0)); poly('fin_d', [at3(Q[i], 0.9), at3(Q[j], 0.9), at3(Q[j], 1.66), at3(Q[i], 1.66)], mul(at3(Q[i], 0), -1))
                    if i % 3 == 1: a, b = R[i], R[j]; o = norm(mul(at3(lerp2(a, b, 0.5), 0), -1)); media('screen_lines', at3(b, 1.80), at3(a, 1.80), at3(a, 2.12), at3(b, 2.12), 20 + i, 8.0, 5.0); poly('black', [add(at3(p, y), mul(o, -0.02)) for p, y in ((a, 1.80), (b, 1.80), (b, 2.12), (a, 2.12))], mul(o, -1))
                lid('soffit', C(8.3), 4.66, up=False); revolve('led', ((3.4, 4.62), (3.6, 4.62)), 36)
            room_light(0, 4.4, 0, 0.5, down=True)
    # its foot: a ring of stone, a door toward the hall
    if K.LOD == 0:
        revolve('band_l', ((7.6, 0.0), (7.5, 0.28), (7.0, 0.30)), 48); revolve('neon_w', ((7.62, 0.05), (7.61, 0.09)), 48); box('fin_d', (-1.0, 0.28, 5.2), (1.0, 2.9, 7.2)); box('skin', (-1.25, 2.9, 5.0), (1.25, 3.1, 8.0)); box('metal_l', (-0.75, 0.30, 7.2), (0.75, 2.6, 7.24)); box('neon_w', (-1.2, 2.86, 7.9), (1.2, 2.89, 7.94)); light(0, 2.7, 9.0)
        for y0, y1, r in ((0.0, 0.29, 7.6), (0.29, 7.0, 4.6), (7.0, TOP - 4, 2.6)): solid((-r * 0.8, y0, -r * 0.8), (r * 0.8, y1, r * 0.8))
        solid((-7.4, TOP, -7.4), (7.4, TOP + 6.0, 7.4)); solid((-1.2, 0, 5), (1.2, 3.1, 7.3))
        for i in range(3): a = TAU * i / 3; up_light((9.5 * math.sin(a), 0.4, 9.5 * math.cos(a)), (-0.28 * math.sin(a), 1, -0.28 * math.cos(a)), 1.9, 14, 40, 60)


def revolve_at(g, p, prof, m):
    with move(*p): revolve(g, prof, m)

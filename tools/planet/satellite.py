# THE SATELLITE over Vibe City (2026-12-31, the owner: "start from space. Then go lower to a shot near a satellite with solar panels. Then go further down to our
# vibe city"). A place of files only (assets/sectors/satellite), 64 km over the bay: docs/systems/highmill.md "The satellite".
#   python tools/planet/satellite.py
# (At 64 km a place on the planet is known to 4 mm: what lies on something else lies 2 cm over it, or the two flicker through each other.)
# Its frame: x along its wings, y away from the planet, z south; the origin is the middle of its body. 62 m from tip to tip.
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, add, sub, mul, norm, cross, dot, lerp
from highmill_lib import *
from highmill_neon import circle, revolve, ribbon

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')); OUT = os.path.join(ROOT, 'assets', 'sectors', 'satellite')
AT = (2400.0, 64000.0, 4700.0)      # (over the open sea before the home tower)
B = (3.4, 4.6, 3.4)                 # half its body
TILT = math.radians(33)             # its wings, turned to the sun
pick = lambda *v: v[min(K.LOD, len(v) - 1)]


def foil(g, o, u, v, nu, nv, seed, deep=0.055):
    """A side wrapped in foil: o a corner, u and v its edges. Every crease is a facet of its own; the rim lies still."""
    R = random.Random(seed); n = norm(cross(u, v)); nu, nv = pick((nu, nv), (3, 4), (1, 1))
    big = [[R.uniform(-1, 1) for _ in range(nv // 4 + 2)] for _ in range(nu // 4 + 2)]
    def p(i, j):
        s, t = i / nu, j / nv; rim = 0 < i < nu and 0 < j < nv
        a, b = i / 4, j / 4; i0, j0 = int(a), int(b); f, h = a - i0, b - j0; w = (big[i0][j0] * (1 - f) + big[i0 + 1][j0] * f) * (1 - h) + (big[i0][j0 + 1] * (1 - f) + big[i0 + 1][j0 + 1] * f) * h
        q = add(add(o, mul(u, s + (R.uniform(-.3, .3) / nu if rim else 0))), mul(v, t + (R.uniform(-.3, .3) / nv if rim else 0))); return add(q, mul(n, deep * (0.9 * w + R.uniform(-.55, .55)) if rim else 0))
    G = [[p(i, j) for j in range(nv + 1)] for i in range(nu + 1)]
    for i in range(nu):
        for j in range(nv):
            a, b, c, d = G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]
            if R.random() < .5: tri(g, a, b, c); tri(g, a, c, d)
            else: tri(g, a, b, d); tri(g, b, c, d)


def dish(c, axis, r, deep, m, ribs, feed):
    """A reflector: c its middle, axis the way it looks; ribs on its back, what it is fed from on three legs before it."""
    w = norm(axis); s = norm(cross(w, (0, 0, 1) if abs(w[2]) < .9 else (1, 0, 0))); t = cross(s, w); k = pick(9, 4, 2); m = pick(m, 24, 12)
    at = lambda q, a, off=0.0: add(add(c, mul(w, deep * q * q + off)), add(mul(s, r * q * math.cos(a)), mul(t, r * q * math.sin(a))))
    nn = lambda q, a: norm(sub(mul(w, 1.0), mul(add(mul(s, math.cos(a)), mul(t, math.sin(a))), 2 * deep * q / r)))
    for i in range(k):
        for j in range(m):
            q0, q1, a, b = i / k, (i + 1) / k, TAU * j / m, TAU * (j + 1) / m; N = [nn(q0, a), nn(q0, b), nn(q1, b), nn(q1, a)]
            for g, off, sg in (('dish', 0.0, 1), ('dish_b', -0.05, -1)):
                p = [at(q0, a, off), at(q0, b, off), at(q1, b, off), at(q1, a, off)]; M = [mul(x, sg) for x in N]
                if i: tri(g, p[0], p[1], p[2], (M[0], M[1], M[2]))
                tri(g, p[0], p[2], p[3], (M[0], M[2], M[3]))
    ring = [at(1.0, TAU * j / m) for j in range(m + 1)]; ribbon('metal_l', ring, [norm(sub(p, c)) for p in ring], 0.10, 0.07)
    if K.LOD > 1: return
    for j in range(ribs if K.LOD == 0 else 0):
        a = TAU * j / ribs; P = [at(q / 6, a, -0.12) for q in range(1, 7)]; ribbon('metal_l', P, [mul(w, -1)] * 6, 0.05, 0.12)
        if j % 2 == 0: P = [at(.62, a + TAU * x / ribs / 4, -0.13) for x in range(0, 9)]; ribbon('metal_l', P, [mul(w, -1)] * 9, 0.04, 0.07)
    f = add(c, mul(w, feed))
    for j in range(3): cyl('metal_l', at(.86, TAU * j / 3 + .5), add(f, mul(w, -.15)), 0.035, 8)
    cyl('black', add(f, mul(w, -.28)), add(f, mul(w, .42)), 0.24, pick(20, 8), 0.30); cyl('gold', add(f, mul(w, -.62)), add(f, mul(w, -.28)), 0.30, pick(20, 8), 0.13)


def wing(side):
    """One wing: the joint that turns it to the sun, a yoke, five panels hinged to each other."""
    c, s = math.cos(TILT), math.sin(TILT); T = lambda x, h, z: (side * x, h * c - z * s, h * s + z * c)      # (h: over its face, z: across it)
    up = (0, c, s); X0, L, W, GAP, N = 7.4, 4.55, 7.7, 0.22, 5; e = side
    def slab(g, x0, x1, h0, h1, z0, z1):
        p = [T(x, h, z) for x in (x0, x1) for h in (h0, h1) for z in (z0, z1)]; mid = T((x0 + x1) / 2, (h0 + h1) / 2, (z0 + z1) / 2)
        for q in ((0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)): poly(g, [p[k] for k in q], sub(mul(add(p[q[0]], p[q[2]]), .5), mid))
    def flat(g, P, h, facing=1): poly(g, [T(x, h, z) for x, z in P], mul(up, facing))
    # the joint on the body, the drive in it, the arm
    cyl('metal_l', (e * B[0], 0, 0), (e * (B[0] + .35), 0, 0), .95, pick(32, 12, 6)); cyl('black', (e * (B[0] + .35), 0, 0), (e * (B[0] + .62), 0, 0), .72, pick(32, 12, 6)); cyl('metal_l', (e * (B[0] + .62), 0, 0), (e * (B[0] + 1.3), 0, 0), .5, pick(28, 10, 6), .34)
    if K.LOD == 0:
        for i in range(12): a = TAU * i / 12; cyl('black', (e * (B[0] + .34), .84 * math.cos(a), .84 * math.sin(a)), (e * (B[0] + .40), .84 * math.cos(a), .84 * math.sin(a)), .045, 6)
    root = T(B[0] + 1.25, 0, 0)
    for z in (-1, 1):
        a, b = root, T(X0 - .1, 0, z * W * .40); cyl('metal_l', a, b, .11, pick(10, 5, 4))
        if K.LOD == 0:
            for q in (.42, .72): cyl('metal_l', lerp(root, T(X0 - .1, 0, W * .40), q), lerp(root, T(X0 - .1, 0, -W * .40), q), .06, 8)
    slab('metal_l', X0 - .22, X0 - .04, -.09, .09, -W * .46, W * .46)
    for k in range(N):
        x0 = X0 + k * (L + GAP); x1 = x0 + L
        slab('panel', x0, x1, -.055, .035, -W / 2, W / 2)
        for z0, z1 in ((-W / 2 - .03, -W / 2 + .07), (W / 2 - .07, W / 2 + .03)): slab('metal_l', x0, x1, -.09, .085, z0, z1)
        for u0, u1 in ((x0 - .02, x0 + .07), (x1 - .07, x1 + .02)): slab('metal_l', u0, u1, -.09, .085, -W / 2, W / 2)
        # the cells: their corners cut off, silver lines over them; one row in the middle left free for the spine
        nx, nz = pick((8, 14), (2, 4), (1, 1)); cx, cz = (L - .24) / nx, (W - .28) / nz; m, cut = pick(.012, .03, .04), pick(.075, 0, 0)
        for i in range(nx):
            for j in range(nz):
                a0, a1 = x0 + .12 + cx * i + m, x0 + .12 + cx * (i + 1) - m; b0, b1 = -W / 2 + .14 + cz * j + m, -W / 2 + .14 + cz * (j + 1) - m; g = 'cell_b' if (i * 7 + j * 5 + k * 3) % 11 < 2 else 'cell'
                flat(g, [(a0 + cut, b0), (a1 - cut, b0), (a1, b0 + cut), (a1, b1 - cut), (a1 - cut, b1), (a0 + cut, b1), (a0, b1 - cut), (a0, b0 + cut)] if cut else [(a0, b0), (a1, b0), (a1, b1), (a0, b1)], .060)
                if K.LOD == 0:
                    for q in (.27, .73): z = b0 + (b1 - b0) * q; flat('wire', [(a0, z - .008), (a1, z - .008), (a1, z + .008), (a0, z + .008)], .078)
                    for q in range(1, 6): x = a0 + (a1 - a0) * q / 6; flat('wire', [(x - .003, b0 + .02), (x + .003, b0 + .02), (x + .003, b1 - .02), (x - .003, b1 - .02)], .076)
        if K.LOD < 2:      # its back: amber foil, a cross of ribs, the cables to the next one
            flat('amber', [(x0 + .1, -W / 2 + .1), (x1 - .1, -W / 2 + .1), (x1 - .1, W / 2 - .1), (x0 + .1, W / 2 - .1)], -.078, -1)
        if K.LOD == 0:
            for z in (-W * .28, 0, W * .28): slab('metal_l', x0 + .1, x1 - .1, -.125, -.055, z - .035, z + .035)
            for u in (x0 + L * .33, x0 + L * .67): slab('metal_l', u - .03, u + .03, -.112, -.055, -W / 2 + .1, W / 2 - .1)
            for z in (-.42, -.36, .36, .42): P = [T(x0 + L * q / 10, -.115 - .012 * math.sin(q * 2.1 + z * 9), z + .01 * math.sin(q * 1.3)) for q in range(11)]; ribbon('black', P, [mul(up, -1)] * 11, .022, .022)
            for z in (-W * .38, -W * .1, W * .1, W * .38):      # the hinges
                if k: slab('gold', x0 - GAP - .10, x0 + .10, -.045, .105, z - .13, z + .13); cyl('metal_l', T(x0 - GAP / 2, .09, z - .19), T(x0 - GAP / 2, .09, z + .19), .045, 10)
            if k == N - 1:
                for z in (-W * .42, W * .42): cyl('black', T(x1 + .02, 0, z), T(x1 + .20, 0, z), .05, 8)
                cyl('lamp_r' if e > 0 else 'lamp_g', T(x1 + .02, 0, 0), T(x1 + .20, 0, 0), .10, 14)


def letters(word, x0, y0, h, z, face, g):
    """The name on its side: strokes laid on, h high, read from outside."""
    w, t = h * .62, h * .17; S = {'V': [((0, 1), (.5, 0)), ((.5, 0), (1, 1))], 'I': [((.5, 0), (.5, 1))], 'B': [((.13, 0), (.13, 1)), ((.1, .92), (.8, .92)), ((.1, .5), (.8, .5)), ((.1, .08), (.8, .08)), ((.87, .16), (.87, .42)), ((.87, .58), (.87, .84))],
              'E': [((.13, 0), (.13, 1)), ((.1, .92), (.95, .92)), ((.1, .5), (.8, .5)), ((.1, .08), (.95, .08))], '1': [((.55, 0), (.55, 1)), ((.55, .98), (.25, .74))], '-': [((.2, .5), (.8, .5))]}
    for i, ch in enumerate(word):
        for a, b in S[ch]:
            p, q = [(x0 + (i * 1.32 + u[0]) * w, y0 + u[1] * h) for u in (a, b)]; d = math.dist(p, q); n = (-(q[1] - p[1]) / d * t / 2, (q[0] - p[0]) / d * t / 2)
            poly(g, [(face * z, y, -face * x) for x, y in ((p[0] + n[0], p[1] + n[1]), (q[0] + n[0], q[1] + n[1]), (q[0] - n[0], q[1] - n[1]), (p[0] - n[0], p[1] - n[1]))], (face, 0, 0))


def satellite():
    x, y, z = B
    # --- the body: foil on four sides, white radiators where its wings are
    for q, sg in ((z, 1), (-z, -1)): foil('foil', (-x * sg, -y, q), (2 * x * sg, 0, 0), (0, 2 * y, 0), 30, 40, 5 + sg)
    foil('foil', (-x, y, z), (2 * x, 0, 0), (0, 0, -2 * z), 30, 30, 11); foil('foil_c', (-x, -y, -z), (2 * x, 0, 0), (0, 0, 2 * z), 30, 30, 12)
    for e in (1, -1):
        poly('white', [(e * x, -y, -z), (e * x, -y, z), (e * x, y, z), (e * x, y, -z)], (e, 0, 0))
        if K.LOD == 0:
            for j in range(1, 12): v = -y + 2 * y * j / 12; poly('line', [(e * (x + .018), v - .012, -z + .3), (e * (x + .018), v + .012, -z + .3), (e * (x + .018), v + .012, z - .3), (e * (x + .018), v - .012, z - .3)], (e, 0, 0))
            for j in range(9):      # louvres, half open
                v = -y + .7 + .24 * j
                for q in (-1, 1): a = (e * (x + .03), v, q * 2.2 - .8); b = (e * (x + .17), v + .13, q * 2.2 - .8); poly('mirror', [a, b, add(b, (0, 0, 1.6)), add(a, (0, 0, 1.6))], (e, .8, 0)); poly('black', [a, b, add(b, (0, 0, 1.6)), add(a, (0, 0, 1.6))], (e, -.8, 0))
        if K.LOD < 2: letters('VIBE-1', -2.55, y - 1.75, 1.05, x + .036, e, 'ink')
    for sx in (-1, 1):
        for sz in (-1, 1): box('metal_l', (sx * x - .07, -y - .05, sz * z - .07), (sx * x + .07, y + .05, sz * z + .07))
        for sy in (-1, 1): box('metal_l', (sx * x - .07, sy * y - .07, -z), (sx * x + .07, sy * y + .07, z)); box('metal_l', (-x, sy * y - .07, sx * z - .07), (x, sy * y + .07, sx * z + .07))
    wing(1); wing(-1)
    # --- the great dish, on an arm out to the south, looking down along the coast; two small ones on the lid
    hub = (0, .6, z + 5.2); cyl('metal_l', (0, .6, z), hub, .22, pick(16, 8, 4)); dish(hub, (0, .55, .85), 4.5, 1.05, 64, 24, 3.9)
    if K.LOD < 2:
        cyl('metal_l', (0, -2.2, z), lerp((0, .6, z), hub, .72), .09, 8); cyl('gold', (0, .6, z + .02), (0, .6, z + .7), .46, 20, .30); box('white', (-.55, .1, z + 4.35), (.55, 1.1, z + 5.0))
        for sx in (-1, 1):
            f = (sx * 2.1, y, -1.9); cyl('metal_l', f, add(f, (0, .9, 0)), .13, 12); box('white', (f[0] - .28, y + .85, f[2] - .28), (f[0] + .28, y + 1.35, f[2] + .28)); dish(add(f, (sx * .25, 1.55, -.2)), (sx * .7, .75, -.45), 1.15, .26, 32, 8, 1.0)
    # --- under it: the eye that looks at the land, in its tube, and a wall of small aerials
    if K.LOD < 2:
        cyl('white', (0, -y, .2), (0, -y - .5, .2), 1.75, pick(40, 14), 1.6); cyl('foil', (0, -y - .5, .2), (0, -y - 3.0, .2), 1.42, pick(40, 14)); cyl('metal_l', (0, -y - 3.0, .2), (0, -y - 3.12, .2), 1.5, pick(40, 14)); cyl('black', (0, -y - 3.121, .2), (0, -y - 3.13, .2), 1.3, pick(40, 14))
    # --- on the lid: a cage of rods with a long boom, tanks, star eyes, handrails, whips, boxes
    if K.LOD < 2:
        T = [(-.32, 0, -.32), (.32, 0, -.32), (.32, 0, .32), (-.32, 0, .32)]; H, n = 9.6, pick(16, 4); c = (0, y, .9)
        for i in range(4): cyl('metal_l', add(c, T[i]), add(c, add(mul(T[i], .55), (0, H, 0))), .032, 6)
        for k in range(n if K.LOD == 0 else 0):
            s0, s1 = 1 - .45 * k / n, 1 - .45 * (k + 1) / n
            for i in range(4):
                a, b = T[i], T[(i + 1) % 4]; p, q = add(c, add(mul(a, s0), (0, H * k / n, 0))), add(c, add(mul(b, s1), (0, H * (k + 1) / n, 0))); cyl('metal_l', p, q, .016, 5); cyl('metal_l', add(c, add(mul(a, s1), (0, H * (k + 1) / n, 0))), q, .018, 5)
        box('white', (-.34, y + H, .56), (.34, y + H + .5, 1.24)); cyl('gold', (0, y + H + .5, .9), (0, y + H + .95, .9), .16, 14); cyl('lamp_w', (0, y + H + .95, .9), (0, y + H + 1.12, .9), .11, 14)
        for sx in (-1, 1):
            t = (sx * 2.35, y + .62, 1.6); revolve_at('tank', t, .62, pick(22, 10)); cyl('metal_l', (t[0], y, t[2]), (t[0], y + .1, t[2]), .5, pick(20, 8))
    if K.LOD == 0:
        for sx, sz, h, tone in ((-1.0, -.6, .55, 'white'), (.95, -.8, .38, 'black'), (-.4, -2.5, .30, 'white'), (1.05, 2.6, .42, 'gold'), (-1.1, 2.7, .28, 'black')): box(tone, (sx - .45, y, sz - .35), (sx + .45, y + h, sz + .35)); [box('metal_l', (sx + u * .36 - .03, y + h, sz + w * .26 - .03), (sx + u * .36 + .03, y + h + .03, sz + w * .26 + .03)) for u in (-1, 1) for w in (-1, 1)]
        for sx, d in ((-.35, (-.35, 1, -.3)), (.35, (.35, 1, -.3))):      # the star eyes in their hoods
            a = (sx, y + .05, -1.55); w = norm(d); cyl('white', a, add(a, mul(w, .5)), .17, 18); cyl('black', add(a, mul(w, .5)), add(a, mul(w, 1.05)), .19, 18, .30); cyl('lens', add(a, mul(w, 1.02)), add(a, mul(w, 1.055)), .22, 18)
        for sx in (-1, 1):      # handrails, the whips, the nozzles at its corners
            for q in (-1, 1):
                P = [(sx * 3.0, y + .02, q * 1.0 - .7), (sx * 3.0, y + .26, q * 1.0 - .6), (sx * 3.0, y + .26, q * 1.0 + .6), (sx * 3.0, y + .02, q * 1.0 + .7)]; [cyl('amber', P[i], P[i + 1], .028, 8) for i in range(3)]
                cyl('metal_l', (sx * (x - .3), y, q * (z - .3)), (sx * (x + 1.6), y + 3.6, q * (z + 1.3)), .022, 6, .008)
                for v in (-1, 1):
                    b = (sx * (x - .55), v * (y - .75), q * z); box('metal_l', (b[0] - .24, b[1] - .24, b[2] - .05), (b[0] + .24, b[1] + .24, b[2] + .14) if q > 0 else (b[0] + .24, b[1] + .24, b[2] + .05)); f = add(b, (0, 0, q * .12))
                    for d in ((0, 0, q), (sx * .8, 0, q * .6), (0, v * .8, q * .6)): w = norm(d); cyl('black', add(f, mul(w, .05)), add(f, mul(w, .34)), .045, 14, .115); cyl('metal_l', f, add(f, mul(w, .10)), .06, 10)
        for i in range(5):      # cables over the foil
            R = random.Random(40 + i); u = -2.6 + i * 1.15; P = [(u + .10 * math.sin(k * .9 + i), y - .3 - k * .42, -z - .075 - .02 * R.random()) for k in range(19)]; ribbon('black' if i % 2 else 'white', P, [(0, 0, -1)] * 19, .035, .035)
            for k in range(2, 19, 4): box('metal_l', (P[k][0] - .07, P[k][1] - .02, -z - .10), (P[k][0] + .07, P[k][1] + .02, -z - .03))
        box('white', (-1.5, -1.3, -z - .34), (1.5, .5, -z - .02)); [box('black', (-1.3 + .52 * i, -1.1, -z - .36), (-.9 + .52 * i, .3, -z - .33)) for i in range(6)]
        for j in range(8):      # the small aerials beside its eye
            for i in range(3):
                for sx in (-1, 1): p = (sx * (2.05 + .42 * i), -y, -2.8 + .8 * j); cyl('white', p, add(p, (0, -.34, 0)), .15, 12, .05)


def revolve_at(g, c, r, m):
    """A ball (a tank)."""
    n = max(4, m // 2)
    for k in range(n):
        a0, a1 = math.pi * k / n, math.pi * (k + 1) / n
        for i in range(m):
            b0, b1 = TAU * i / m, TAU * (i + 1) / m; q = lambda a, b: (math.sin(a) * math.sin(b), math.cos(a), math.sin(a) * math.cos(b)); N = [q(a0, b0), q(a1, b0), q(a1, b1), q(a0, b1)]; p = [add(c, mul(v, r)) for v in N]
            tri(g, p[0], p[1], p[2], (N[0], N[1], N[2])); tri(g, p[0], p[2], p[3], (N[0], N[2], N[3]))


MATERIALS = '''material foil            -4 0.92 0.63 0.24
material foil_c          -4 0.80 0.44 0.20
material white           -6 0.86 0.86 0.85
material line            -1 0.42 0.43 0.45
material ink             -1 0.055 0.06 0.075
material mirror          -4 0.80 0.81 0.82
material black           -2 0.040 0.041 0.046
material metal_l         -2 0.62 0.63 0.64
material gold            -2 0.86 0.58 0.21
material tank            -2 0.72 0.70 0.66
material panel           -1 0.030 0.034 0.055
material cell            -4 0.022 0.034 0.105
material cell_b          -4 0.030 0.030 0.120
material wire            -2 0.55 0.57 0.60
material amber           -1 0.62 0.34 0.09
material dish            -6 0.80 0.80 0.79
material dish_b          -2 0.34 0.35 0.37
material lens            -3 0.020 0.025 0.050
material lamp_r          -1 0.95 0.10 0.05 glow 2.2 0.16 0.06 day
material lamp_g          -1 0.08 0.90 0.30 glow 0.08 1.9 0.55 day
material lamp_w          -1 0.95 0.95 0.95 glow 2.4 2.4 2.5 day'''

if __name__ == '__main__':
    import make_highmill as mk
    os.makedirs(OUT, exist_ok=True); mk.make('satellite', satellite, OUT); os.replace(os.path.join(OUT, 'satellite.col'), os.path.join(OUT, 'body.col'))
    open(os.path.join(OUT, 'satellite.places'), 'w', newline='\n').write('# The satellite over Vibe City (tools/planet/satellite.py): it stands on nothing, 64 km up.\nplace satellite\n  shape rect %g %g %g %g\n  at %g %.3f %g\n  order 1\n' % (AT[0] - 34, AT[2] - 14, AT[0] + 34, AT[2] + 14, *AT))
    open(os.path.join(OUT, 'place.pkg'), 'w', newline='\n').write('# THE SATELLITE over Vibe City (tools/planet/satellite.py; docs/systems/highmill.md "The satellite"): 64 km up, seen by whoever comes from space.\nvibe-place 2\nid satellite\nversion 1\nplaces satellite.places\n'
        'box plot -34 -14 34 14 top 16 foot -10\n\nstream satellite satellite.mesh read 24000 free 28000\ncol body.col\nlevel near in 420 out 480 draw satellite:s,satellite:p\nlevel plain in 1800 out 2100 draw satellite:l1\nlevel far draw satellite:l2\n\n' + MATERIALS + '\n')

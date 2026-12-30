# HIGHMILL'S STREET FURNITURE (make_highmill.py): what stands about in the squares and along the streets. Each is a design of its own that stands on
# several plots (highmill_plan.py PLOTS): in memory once, and its small parts (part 'p') are drawn within 120 m only.
# In their own frame: the front looks to +z.
import math, random
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, solid, add, sub, mul, norm, cross, dot
from highmill_lib import *
from highmill_neon import media, glow_lamp, ribbon, circle, revolve


def panel(g, x0, x1, y0, y1, z, number, w, h, front=1):
    """A picture or a sign in the plane z, looking to +z (front 1) or -z."""
    a, b = (x0, x1) if front > 0 else (x1, x0)
    media(g, (a, y0, z), (b, y0, z), (b, y1, z), (a, y1, z), number, w, h)


def ring_(g, c, r, t, m=14, axis='x'):
    """A thin upright ring (a wheel's tyre)."""
    P, O = [], []
    for i in range(m + 1):
        a = TAU * i / m; v = (0.0, math.sin(a), math.cos(a)) if axis == 'x' else (math.cos(a), math.sin(a), 0.0)
        P.append(add(c, mul(v, r))); O.append(v)
    ribbon(g, P, O, t, t)


def glass_box(x0, x1, y0, y1, z0, z1):
    """Panes on its four sides, seen from both."""
    for a, b, n in (((x0, z1), (x1, z1), (0, 0, 1)), ((x1, z0), (x0, z0), (0, 0, -1)), ((x1, z1), (x1, z0), (1, 0, 0)), ((x0, z0), (x0, z1), (-1, 0, 0))):
        poly('rail_glass', [at3(a, y0), at3(b, y0), at3(b, y1), at3(a, y1)], n)


# ------------------------------------------------------------------------------------------------ a food stall
def stall():
    """A black box with an open front: a counter with stools, pots that boil, lanterns, cloths, its menu in light, and two high tables before it."""
    x, z0, z1, h = 2.9, -1.7, 0.7, 2.9
    if K.LOD:
        box('black', (-x, 0, z0), (x, h + 0.3, z1)); box('neon_a', (-x, h - 0.1, z1), (x, h + 0.2, z1 + 1.1)); return
    # the box: floor, back, sides, a roof that reaches out over the guests
    box('floor_d', (-x, 0, z0), (x, 0.10, z1)); box('black', (-x, 0.1, z0), (x, h, z0 + 0.08))
    for s in (1, -1): box('black', (s * x, 0.1, z0), (s * (x - 0.08), h, z1))
    box('black', (-x - 0.12, h, z0 - 0.12), (x + 0.12, h + 0.16, z1 + 1.35)); box('desk', (-x, h - 0.03, z0 + 0.1), (x, h, z1 + 1.25))
    for y in (h + 0.02, h + 0.11): box('neon_a', (-x - 0.13, y, z1 + 1.35), (x + 0.13, y + 0.035, z1 + 1.375))
    for s in (1, -1): box('neon_a', (s * (x + 0.12), h + 0.02, z0), (s * (x + 0.145), h + 0.055, z1 + 1.35)); box('metal_d', (s * (x - 0.05), 0, z1 + 1.15), (s * (x - 0.13), h, z1 + 1.23))
    box('black', (-1.9, h + 0.16, z1 + 0.9), (1.9, h + 0.98, z1 + 1.06)); panel('script_a', -1.75, 1.75, h + 0.22, h + 0.92, z1 + 1.07, 3, 5.0, 1.0)
    # the counter
    box('desk', (-x + 0.08, 0.1, z1 - 0.62), (x - 0.08, 1.02, z1 - 0.06)); box('floor_d', (-x + 0.02, 1.02, z1 - 0.72), (x - 0.02, 1.08, z1 + 0.18)); box('led', (-x + 0.1, 0.96, z1 - 0.05), (x - 0.1, 0.99, z1 - 0.03))
    solid((-x, 0, z0), (x, h, z1 + 0.18)); solid((-x, h, z0), (x, h + 0.16, z1 + 1.35))
    import highmill_shops as S; R = random.Random(8)
    with part('p'):
        # its back and its sides are painted: what is behind it sees a picture, not a black box
        with move(0.0, 0.0, z0, 180): S.framed('art_l', 0.0, 0.32, 4.72, 2.30, 0.0, (lambda r: (r[0], r[1] + 0.004, r[2], r[3] - 0.004))(S.art(9)), 'black', 0.05, 0.03); box('neon_m', (-2.6, 2.70, 0.0), (2.6, 2.73, 0.05))
        for q in (-1, 1):
            with move(q * x, 0.0, 0.5 * (z0 + z1), 90 * q): S.framed('art_l', 0.0, 0.36, 1.50, 2.25, 0.0, S.art(6 if q > 0 else 2), 'black', 0.04, 0.03)
        with move(0.55, 0.0, 0.0, 0): S.robot(0.0, -0.62, 'a', 0.10, 'shell_w', 1)      # (who cooks)
        box('metal_l', (-x + 0.12, 0.1, z0 + 0.1), (x - 0.12, 0.92, z0 + 0.72))
        for i, r in ((-2.1, 0.24), (-1.35, 0.30), (-0.5, 0.24)):
            cyl('metal_l', (i, 0.92, z0 + 0.42), (i, 1.30, z0 + 0.42), r, 14); cyl('metal_d', (i, 1.30, z0 + 0.42), (i, 1.33, z0 + 0.42), r * 1.04, 14); cyl('black', (i, 1.33, z0 + 0.42), (i, 1.39, z0 + 0.42), 0.04, 6)
        box('metal_l', (-2.55, 2.0, z0 + 0.1), (0.0, 2.35, z0 + 0.85)); cyl('metal_l', (-1.2, 2.35, z0 + 0.45), (-1.2, h + 0.95, z0 + 0.45), 0.16, 10); cyl('metal_d', (-1.2, h + 0.95, z0 + 0.45), (-1.2, h + 1.05, z0 + 0.45), 0.22, 10)      # the hood, its flue
        for q in range(3):                                # a shelf of bowls and bottles
            y = 1.35 + 0.42 * q; box('desk', (0.5, y - 0.03, z0 + 0.09), (x - 0.15, y, z0 + 0.34))
            for i in range(9):
                X = 0.65 + 0.24 * i
                if (i + q) % 3: [S.bowl(('white', 'sofa_r', 'pod_t', 'black')[(i * 3 + q) % 4], X, y + 0.035 * j, z0 + 0.21, 0.095, 10) for j in range(1 + i % 3)]
                else: S.bottle(X, y, z0 + 0.21, i * 3 + q, 0.95)
        for i in range(3): panel(('screen_koi', 'script_w', 'screen_flow')[i], -x + 0.3 + 1.85 * i, -x + 1.95 + 1.85 * i, 2.28, 2.78, z1 - 0.02, 5 + i, (24.0, 6.0, 24.0)[i], (8.0, 2.0, 8.0)[i])
        box('black', (-x + 0.2, 2.24, z1 - 0.12), (x - 0.2, 2.82, z1 - 0.03))
        for i in range(6):                                # lanterns under the roof's edge, cloths between them
            X = -2.4 + 0.96 * i; cyl('black', (X, h - 0.16, z1 + 0.98), (X, h, z1 + 0.98), 0.008, 4); S.turned('lantern_r' if i % 3 else 'lantern_w', X, h - 0.58, z1 + 0.98, ((0.07, 0.0), (0.145, 0.05), (0.19, 0.12), (0.205, 0.21), (0.19, 0.30), (0.145, 0.37), (0.07, 0.42)), 14); cyl('black', (X, h - 0.61, z1 + 0.98), (X, h - 0.58, z1 + 0.98), 0.075, 10)
        for i in range(5):                                # stools
            X = -2.2 + 1.1 * i; S.stool(X, z1 + 0.62, 'sofa_r', 0.68); solid((X - 0.15, 0, z1 + 0.47), (X + 0.15, 0.75, z1 + 0.77))
            if i % 2 == 0:                                # (a bowl of noodles, a cup, sticks in a tin)
                S.bowl(('white', 'black', 'sofa_r')[i // 2], X, 1.08, z1 - 0.10, 0.12, 14); cyl('broth', (X, 1.145, z1 - 0.10), (X, 1.150, z1 - 0.10), 0.100, 12); S.cup('pod_t', X + 0.22, 1.08, z1 - 0.18)
                for j in range(4): t = j * 1.6; S.hoop('noodle', (X + 0.03 * math.cos(t), 1.157, z1 - 0.10 + 0.03 * math.sin(t)), 0.034 + 0.009 * j, 0.009, (1, 0, 0), (0, 0.10, -1), 7)
                S.ball('petal_w', X + 0.045, 1.155, z1 - 0.06, 0.026, 7); S.ball('leaf', X - 0.05, 1.155, z1 - 0.12, 0.020, 5)
            else: S.turned('walnut', X, 1.08, z1 - 0.22, ((0.032, 0.0), (0.036, 0.11), (0.030, 0.11)), 9); [S.rod('oak', (X + 0.008 * j, 1.10, z1 - 0.22), (X + 0.03 * j, 1.29, z1 - 0.21 + 0.012 * (j % 2)), 0.004, 4) for j in (-1, 0, 1)]
        for i in range(4): box(('sofa', 'white', 'pod_o', 'metal_l')[i], (1.0 + 0.36 * i, 1.08, z1 - 0.45), (1.24 + 0.36 * i, 1.22 + 0.05 * (i % 2), z1 - 0.2))
        box('black', (x - 0.4, 0.0, z1 + 0.30), (x - 0.36, 1.25, z1 + 0.95)); panel_x('script_w', x - 0.355, z1 + 0.36, z1 + 0.89, 0.15, 1.18, 9, 3.0, 4.0)      # the board on the ground
    for X in (-1.9, 1.7):                                 # two high tables
        S.turned('metal_d', X, 0.0, 3.7, ((0.30, 0.0), (0.30, 0.015), (0.05, 0.05), (0.032, 0.12), (0.032, 0.95), (0.10, 1.03)), 14); S.turned('walnut', X, 1.05, 3.7, ((0.10, 0.0), (0.37, 0.0), (0.38, 0.02), (0.37, 0.04), (0.0, 0.04)), 24); solid((X - 0.33, 0, 3.37), (X + 0.33, 1.09, 4.03))
        with part('p'): S.bowl('white', X + 0.12, 1.09, 3.60, 0.11, 12); S.cup('sofa_r', X - 0.05, 1.09, 3.85); S.turned('btl_a', X - 0.12, 1.09, 3.68, ((0.035, 0.0), (0.045, 0.04), (0.036, 0.09)), 10); S.ball('glow_in', X - 0.12, 1.125, 3.68, 0.022, 6)
    up_light((0.0, h - 0.2, z1 + 0.35), (0.0, -1.0, -0.12), 0.75, 48, 82, 8); glow_lamp((0, h + 0.4, z1 + 1.6), (0, -1, 0.15), 0.8, 40, 76, 11, 'a')      # (under the roof: a street lamp's light here burned the ground white)


def revolve_at(g, at, prof, m):
    with move(*at): revolve(g, prof, m)


def panel_x(g, x, z0, z1, y0, y1, number, w, h):
    """A sign in the plane x, looking to +x."""
    media(g, (x, y0, z1), (x, y0, z0), (x, y1, z0), (x, y1, z1), number, w, h)


# ------------------------------------------------------------------------------------------------ a terrace
def terrace():
    """Four round tables with chairs under parasols whose rims glow, between troughs of green."""
    for i, (x, z) in enumerate(((-2.6, -2.3), (2.6, -2.5), (-2.4, 2.4), (2.7, 2.2))):
        if K.LOD:
            box('white' if i % 2 else 'sofa_r', (x - 1.4, 2.35, z - 1.4), (x + 1.4, 2.6, z + 1.4)); continue
        cyl('metal_d', (x, 0, z), (x, 0.05, z), 0.34, 14); cyl('metal_l', (x, 0.05, z), (x, 2.72, z), 0.028, 7, caps=False); cyl('desk', (x, 0.72, z), (x, 0.755, z), 0.46, 20); solid((x - 0.38, 0, z - 0.38), (x + 0.38, 0.75, z + 0.38))
        m, r = 8, 1.55; P = circle(r, m, 0.2 * i); g = ('sofa_r', 'sofa', 'pod_t', 'sofa')[i]      # the parasol: eight fields, a rim, light under it
        for k in range(m):
            a, b = P[k], P[(k + 1) % m]; A, B, T = (x + a[0], 2.32, z + a[1]), (x + b[0], 2.32, z + b[1]), (x, 2.75, z)
            cloth(g, [A, B, T], (a[0] + b[0], 3, a[1] + b[1])); lo = lambda v: (v[0], 2.16, v[2])
            cloth(g, [lo(A), lo(B), B, A], (a[0] + b[0], 0, a[1] + b[1]))
            beam('metal_l', (x, 2.70, z), (A[0], 2.31, A[2]), (0, -1, 0), 0.016, 0.016)
        with part('p'):
            cyl('glow_in', (x, 0.755, z + 0.12), (x, 0.86, z + 0.12), 0.04, 8); cyl('white', (x + 0.2, 0.755, z - 0.1), (x + 0.2, 0.83, z - 0.1), 0.035, 8, 0.045); cyl('led', (x, 2.18, z), (x, 2.21, z), 0.16, 12)
            for k in range(3 + i % 2):                    # chairs: a bent shell on four thin legs
                a = TAU * k / (3 + i % 2) + 0.5 * i; c, s = math.cos(a), math.sin(a); X, Z = x + 0.88 * s, z + 0.88 * c; t = (c, -s)
                q = lambda u, v, y: (X + s * u + t[0] * v, y, Z + c * u + t[1] * v)
                for u in (-0.17, 0.17):
                    for v in (-0.17, 0.17): cyl('metal_d', q(u * 1.15, v * 1.15, 0), q(u * 0.8, v * 0.8, 0.44), 0.012, 5, caps=False)
                S = 'white' if (i + k) % 3 else 'pod_t'; rows = [(-0.21, 0.46), (0.10, 0.44), (0.20, 0.50), (0.25, 0.80)]
                for (u0, y0), (u1, y1) in zip(rows, rows[1:]):
                    p = [q(u0, -0.21, y0), q(u0, 0.21, y0), q(u1, 0.19, y1), q(u1, -0.19, y1)]; n = cross(sub(p[1], p[0]), sub(p[2], p[0])); cloth(S, p, n if n[1] >= 0 else mul(n, -1))
                solid((X - 0.2, 0, Z - 0.2), (X + 0.2, 0.46, Z + 0.2))
        glow_lamp((x, 2.10, z), (0, -1, 0), 0.35, 40, 78, 6, 'a')      # (what hangs under the parasol: warm, no more than the table)
    if K.LOD: return
    for x0, z0, x1, z1 in ((-4.7, -4.4, -4.2, 4.4), (4.4, -4.4, 4.9, 4.4)):
        box('planter', (x0, 0, z0), (x1, 0.55, z1)); box('moss', (x0 + 0.05, 0.55, z0 + 0.05), (x1 - 0.05, 0.57, z1 - 0.05)); solid((x0, 0, z0), (x1, 0.6, z1))
        for i in range(10): K.P.col.append('plant %s %.2f 0.56 %.2f %.2f out' % ('boxball' if i % 3 else 'grass', 0.5 * (x0 + x1), z0 + 0.45 + 0.88 * i, 0.62 + 0.08 * (i % 3)))


# ------------------------------------------------------------------------------------------------ where one waits for a ride
def shelter():
    """A thin roof on two bent posts, glass behind, a long bench with light under it, a screen at its end that says when."""
    L = 3.9
    if K.LOD: box('black', (-L, 2.55, -1.1), (L, 2.75, 0.9)); box('black', (L - 0.3, 0, -0.9), (L, 2.55, 0.5)); return
    box('black', (-L, 2.62, -1.15), (L, 2.74, 1.05)); box('soffit', (-L + 0.05, 2.60, -1.1), (L - 0.05, 2.62, 1.0)); box('neon_c', (-L, 2.66, 1.05), (L, 2.70, 1.07)); box('led', (-L + 0.3, 2.58, -0.1), (L - 0.3, 2.60, -0.03))
    for x in (-L + 0.6, 0.0, L - 0.6): beam('black', (x, 0, -0.95), (x, 2.62, -0.95), (0, 0, 1), 0.12, 0.14, back=True)
    for a, b in ((-L + 0.7, -0.1), (0.1, L - 0.7)): poly('rail_glass', [(a, 0.25, -0.95), (b, 0.25, -0.95), (b, 2.45, -0.95), (a, 2.45, -0.95)], (0, 0, 1)); poly('rail_glass', [(a, 0.25, -0.96), (b, 0.25, -0.96), (b, 2.45, -0.96), (a, 2.45, -0.96)], (0, 0, -1))
    box('black', (L - 0.42, 0.0, -0.85), (L - 0.22, 2.62, 0.55)); media('screen_flow', (L - 0.43, 0.75, -0.78), (L - 0.43, 0.75, 0.48), (L - 0.43, 2.35, 0.48), (L - 0.43, 2.35, -0.78), 7, 20.0, 26.0); media('screen_koi', (L - 0.21, 0.75, 0.48), (L - 0.21, 0.75, -0.78), (L - 0.21, 2.35, -0.78), (L - 0.21, 2.35, 0.48), 8, 20.0, 26.0)
    box('desk', (-L + 0.9, 0.42, -0.72), (L - 1.4, 0.48, -0.22)); box('metal_d', (-L + 1.2, 0, -0.55), (-L + 1.3, 0.42, -0.35)); box('metal_d', (L - 1.8, 0, -0.55), (L - 1.7, 0.42, -0.35)); box('neon_c', (-L + 1.0, 0.39, -0.24), (L - 1.5, 0.41, -0.22))
    with part('p'):
        panel('script_c', -L + 0.5, -L + 3.0, 2.76, 3.16, 0.95, 21, 6.0, 1.0); box('black', (-L + 0.42, 2.74, 0.82), (-L + 3.08, 3.20, 0.94))
        for i in range(3): panel('script_w', -2.4 + 1.55 * i, -1.3 + 1.55 * i, 1.35, 2.15, -0.93, 22 + i, 8.0, 5.0)
        for i in range(9): box('band', (-L + 0.35 + 0.85 * i, 0.0, 1.55), (-L + 0.95 + 0.85 * i, 0.012, 1.95))      # (a row of raised studs before the kerb)
    solid((-L + 0.5, 0, -1.02), (L - 0.5, 2.5, -0.88)); solid((L - 0.42, 0, -0.85), (L - 0.22, 2.6, 0.55)); solid((-L + 0.9, 0, -0.72), (L - 1.4, 0.48, -0.22)); solid((-L, 2.6, -1.15), (L, 2.74, 1.05))
    up_light((0.0, 2.5, 0.0), (0.0, -1.0, 0.1), 0.6, 50, 84, 7); glow_lamp((0.0, 2.9, 1.5), (0, -1, 0.2), 0.6, 40, 76, 9, 'w')      # (as at the stall: a street lamp's light under a low roof burned all of it white)


# ------------------------------------------------------------------------------------------------ bays with a charger each
BAYS = (-4.5, -1.5, 1.5, 4.5)      # (their middles; 3 m from one to the next: a door opens between two cars)


def pods():
    """Four bays under a roof of solar panels, a charger at the head of each. The cars in them are the game's own (`park`, place_package.h): they are got into, driven off, dented.
    (Until 2026-12-30 three small cars stood here that were part of the model. The owner: "make sure we don't have fake ugly cars in neo city that do not work". None may come back.)"""
    L, B, F = 6.2, -3.0, 2.3
    if K.LOD: box('black', (-L, 2.75, B), (L, 2.95, F)); return
    for i in range(6):                                    # the roof: panels in thin frames, leaning to the light
        a, b = -L + i * 2 * L / 6 + 0.03, -L + (i + 1) * 2 * L / 6 - 0.03; P = [(a, 2.72, F), (b, 2.72, F), (b, 3.25, B), (a, 3.25, B)]
        poly('solar', P, (0, 1, 0.1)); poly('metal_d', [add(p, (0, -0.06, 0)) for p in P], (0, -1, 0))
        for u, v in ((0, 1), (3, 2), (0, 3), (1, 2)): beam('metal_l', P[u], P[v], (0, 1, 0), 0.05, 0.05)
        with part('p'):
            for t in (1 / 3, 2 / 3): beam('metal_l', lerp_(P[0], P[1], t), lerp_(P[3], P[2], t), (0, 1, 0), 0.018, 0.012)
            for t in (0.2, 0.4, 0.6, 0.8): beam('metal_l', lerp_(P[0], P[3], t), lerp_(P[1], P[2], t), (0, 1, 0), 0.018, 0.012)
    box('neon_g', (-L, 2.66, F), (L, 2.70, F + 0.02)); solid((-L, 2.6, B), (L, 3.2, F))
    for i in range(5):
        x = -6.0 + 3.0 * i; beam('metal_d', (x, 0, B + 0.08), (x, 3.12, B + 0.08), (0, 0, 1), 0.14, 0.14, back=True); beam('metal_d', (x, 3.02, B + 0.1), (x, 2.62, F - 0.15), (0, -1, 0), 0.10, 0.12, back=True)
        beam('metal_d', (x, 2.1, B + 0.1), (x, 2.86, B + 1.5), (0, -1, 0), 0.06, 0.06, back=True); solid((x - 0.08, 0, B), (x + 0.08, 3.0, B + 0.16)); box('r_white', (x - 0.05, 0.0, B + 0.5), (x + 0.05, 0.012, 3.0))
    for i, x in enumerate(BAYS):
        z = B + 0.10; free = i == 2                       # the charger, its cable in a loop on its hook, a stop for the wheels
        box('white', (x - 0.19, 0.10, z), (x + 0.19, 1.62, z + 0.24)); box('black', (x - 0.21, 0, z - 0.02), (x + 0.21, 0.10, z + 0.26)); box('black', (x - 0.15, 0.98, z + 0.24), (x + 0.15, 1.46, z + 0.25)); solid((x - 0.21, 0, z - 0.02), (x + 0.21, 1.62, z + 0.26))
        box('neon_c' if free else 'neon_g', (x - 0.19, 1.62, z + 0.02), (x + 0.19, 1.65, z + 0.22)); box('metal_d', (x - 0.85, 0.0, B + 0.52), (x + 0.85, 0.11, B + 0.66)); solid((x - 0.85, 0, B + 0.52), (x + 0.85, 0.11, B + 0.66))
        with part('p'):
            panel('script_c' if free else 'script_g', x - 0.13, x + 0.13, 1.16, 1.43, z + 0.255, 40 + i, 3.0, 2.0); box('metal_l', (x + 0.19, 1.05, z + 0.08), (x + 0.27, 1.12, z + 0.16)); cyl('black', (x + 0.23, 0.98, z + 0.12), (x + 0.23, 1.20, z + 0.12), 0.030, 7)
            Q = [(x + 0.23 + 0.09 * math.sin(TAU * t / 14), 0.72 + 0.32 * math.cos(TAU * t / 14), z + 0.12 + 0.03 * (t / 14)) for t in range(15)]
            for a, b in zip(Q, Q[1:]): cyl('black', a, b, 0.016, 5, caps=False)
        K.P.col.append('park %.2f 0.0 0.15' % x)
    for x in (-4.0, 0.0, 4.0): up_light((x, 2.62, 0.6), (0.0, -1.0, 0.0), 0.55, 50, 84, 7)
    glow_lamp((0.0, 3.0, 2.8), (0, -1, 0.2), 0.7, 42, 78, 11, 'g')


def bays(plots):
    """What is painted on the ground of a quarter's bays: a flash at the mouth of each. A model of its own (bays.mesh), for the parked cars are read and given back with it."""
    M = [(0.07, 2.20), (-0.26, 2.62), (-0.03, 2.62), (-0.07, 3.04), (0.26, 2.62), (0.03, 2.62)]
    if K.LOD: return
    for n, (sx, sz), mirror, c, turns, half in plots:
        if n != 'pods': continue
        t = TAU * turns / 4; c, s = math.cos(t), math.sin(t)
        for x in BAYS:
            for f in ((0, 2, 1), (0, 5, 2), (3, 4, 5), (3, 5, 2)): poly('neon_g', [(sx + c * (x + M[k][0]) + s * M[k][1], 0.014, sz - s * (x + M[k][0]) + c * M[k][1]) for k in f], (0, 1, 0))


TAKE = 0.75
def bay_seed(groups, start):
    """The first number from `start` on with which three of every four bays are taken and no two cars side by side are alike (engine/package_levels.h bay_taken, bay_car)."""
    M = 0xffffffff
    def h(b): v = ((b + 7) * 2654435761) & M; v ^= v >> 15; v = (v * 2246822519) & M; return v ^ (v >> 13)
    def car(b): v = h((b * 3 + 1) & M); return (5 if (v >> 5) & 7 == 3 else (v >> 17) % 5), (v >> 22) % 8
    for n in range(start, start + 90000):
        T = [[car(n + 4 * g + i) if (h(n + 4 * g + i) & 1023) < TAKE * 1024 else None for i in range(4)] for g in range(groups)]
        if all(sum(c is not None for c in t) == 3 and len({c[0] for c in t if c}) == 3 and len({c[1] for c in t if c}) == 3 for t in T) and len({t.index(None) for t in T}) > 1: return n
    return start


PARKED = 'stream bays bays.mesh read 380 free 460\nparked take %g %g with bays within 165 205 seed %d\n'      # (the cars come with it: as near as they are drawn, and a little before)


def lerp_(a, b, t): return tuple(p + (q - p) * t for p, q in zip(a, b))


# ------------------------------------------------------------------------------------------------ bicycles and scooters
def bike(x, z, turn, g):
    """A town bicycle, about 1.75 m long, leaning on its stand; its wheels turn about x."""
    with move(x, 0, z):
        for zz in (-0.54, 0.54): ring_('black', (0, 0.335, zz), 0.32, 0.036, 16); ring_('metal_l', (0, 0.335, zz), 0.285, 0.016, 16); cyl('metal_l', (-0.05, 0.335, zz), (0.05, 0.335, zz), 0.022, 6)
        bb, st, hd, dr, fr = (0, 0.29, -0.06), (0, 0.80, -0.24), (0, 0.82, 0.36), (0, 0.335, -0.54), (0, 0.335, 0.54)
        for a, b, w in ((bb, st, 0.018), (st, hd, 0.018), (bb, hd, 0.021), (bb, dr, 0.012), (st, dr, 0.010), (hd, fr, 0.015), ((0, 0.80, -0.24), (0, 0.95, -0.29), 0.013), (hd, (0, 0.98, 0.31), 0.013)): cyl(g, a, b, w, 5, caps=False)
        box('black', (-0.075, 0.95, -0.42), (0.075, 1.00, -0.17)); cyl('black', (-0.27, 0.98, 0.26), (0.27, 0.98, 0.26), 0.014, 5)
        for s in (1, -1): cyl('black', (s * 0.27, 0.98, 0.26), (s * 0.27, 0.99, 0.14), 0.017, 5); beam('black', (s * 0.03, 0.335, -0.90), (s * 0.03, 0.70, -0.55), (0, 1, 0), 0.05, 0.01)
        cyl('metal_d', (-0.025, 0.29, -0.06), (0.025, 0.29, -0.06), 0.095, 12); box('metal_d', (-0.14, 0.60, 0.50), (0.14, 0.62, 0.80)); box('desk', (-0.15, 0.62, 0.50), (0.15, 0.80, 0.80)); box('neon_m', (-0.02, 0.66, -0.90), (0.02, 0.69, -0.89))
        cyl('metal_d', (0.02, 0.28, -0.14), (0.16, 0.0, -0.20), 0.010, 4, caps=False)
    solid((x - 0.2, 0, z - 0.85), (x + 0.2, 1.0, z + 0.85))


def scooter(x, z, g):
    with move(x, 0, z):
        for zz in (-0.44, 0.46): ring_('black', (0, 0.115, zz), 0.095, 0.05, 12); cyl('metal_l', (-0.03, 0.115, zz), (0.03, 0.115, zz), 0.06, 8)
        box('black', (-0.085, 0.125, -0.36), (0.085, 0.17, 0.30)); box(g, (-0.03, 0.17, -0.34), (0.03, 0.176, 0.28)); cyl(g, (0, 0.13, 0.46), (0, 1.12, 0.30), 0.024, 7, caps=False); cyl('black', (-0.22, 1.12, 0.30), (0.22, 1.12, 0.30), 0.016, 6); box('neon_c', (-0.015, 0.90, 0.36), (0.015, 0.96, 0.375))
    solid((x - 0.12, 0, z - 0.5), (x + 0.12, 1.1, z + 0.5))


def bikes():
    """A row of bent rails with bicycles at them, four scooters, a post that lends them out."""
    if K.LOD: return
    for i in range(6):
        x = -3.4 + 0.75 * i; P = [(x, 0, -0.45), (x, 0.72, -0.45), (x, 0.80, -0.37), (x, 0.80, 0.30), (x, 0.72, 0.38), (x, 0, 0.38)]
        for a, b in zip(P, P[1:]): cyl('metal_l', a, b, 0.024, 6, caps=False)
    with part('p'):
        for i, g in enumerate(('pod_t', 'black', 'pod_o', 'white', 'black')): bike(-3.4 + 0.75 * i + 0.30, 0.08 * ((i * 2) % 3 - 1), 0, g) if i != 3 else None
        for i in range(4): scooter(1.35 + 0.55 * i, 0.0, ('neon_g', 'pod_o')[0 if i % 2 else 1])
    box('metal_d', (1.0, 0, -0.62), (3.35, 0.10, -0.50)); box('neon_g', (1.0, 0.10, -0.60), (3.35, 0.115, -0.585))
    box('black', (3.75, 0, -0.3), (4.0, 1.95, 0.3)); media('script_g', (4.005, 1.0, 0.24), (4.005, 1.0, -0.24), (4.005, 1.8, -0.24), (4.005, 1.8, 0.24), 51, 3.0, 5.0); media('screen_lines', (3.745, 1.0, -0.24), (3.745, 1.0, 0.24), (3.745, 1.8, 0.24), (3.745, 1.8, -0.24), 6, 12.0, 20.0); solid((3.75, 0, -0.3), (4.0, 1.95, 0.3))


# ------------------------------------------------------------------------------------------------ a corner of small things
def corner():
    """A pillar with a plan of the city on it, three bins, lockers for parcels, a fountain to drink from."""
    if K.LOD: box('black', (-0.35, 0, -0.12), (0.35, 3.0, 0.12)); return
    box('black', (-0.42, 0, -0.13), (0.42, 3.05, 0.13)); solid((-0.42, 0, -0.13), (0.42, 3.05, 0.13)); box('neon_v', (-0.42, 3.05, -0.05), (0.42, 3.08, 0.05))
    panel('screen_lines', -0.36, 0.36, 0.95, 2.75, 0.14, 11, 14.0, 34.0); panel('screen_flow', -0.36, 0.36, 0.95, 2.75, -0.14, 12, 14.0, 34.0, -1)
    with part('p'):
        panel('script_w', -0.36, 0.36, 0.45, 0.85, 0.135, 60, 6.0, 3.0); panel('script_w', -0.36, 0.36, 0.45, 0.85, -0.135, 61, 6.0, 3.0, -1)
        for i, g in enumerate(('neon_g', 'neon_c', 'neon_a')):      # bins, a line of colour for what goes in
            x = 1.5 + 0.56 * i; box('metal_d', (x - 0.25, 0.05, -0.25), (x + 0.25, 1.02, 0.25)); box('black', (x - 0.23, 0, -0.23), (x + 0.23, 0.05, 0.23)); box('black', (x - 0.17, 0.72, 0.25), (x + 0.17, 0.88, 0.255)); box(g, (x - 0.17, 0.90, 0.25), (x + 0.17, 0.915, 0.262)); box('metal_l', (x - 0.265, 1.02, -0.265), (x + 0.265, 1.05, 0.265))
        for i in range(5):                                # lockers: five by four doors
            for k in range(4):
                x, y = -3.6 + 0.46 * i, 0.12 + 0.46 * k; box('white' if (i * 3 + k) % 5 else 'pod_t', (x + 0.012, y + 0.012, 0.25), (x + 0.448, y + 0.448, 0.27)); box('neon_g' if (i + 2 * k) % 4 else 'neon_m', (x + 0.37, y + 0.36, 0.27), (x + 0.41, y + 0.38, 0.274))
        cyl('metal_l', (0.95, 0, 0.0), (0.95, 0.86, 0.0), 0.10, 12, 0.07); cyl('metal_l', (0.95, 0.86, 0.0), (0.95, 0.94, 0.0), 0.12, 16, 0.21); cyl('water', (0.95, 0.93, 0.0), (0.95, 0.945, 0.0), 0.18, 16); cyl('polish', (0.95, 0.94, -0.15), (0.95, 1.06, -0.10), 0.014, 6)
    box('black', (-3.66, 0, -0.25), (-1.24, 2.06, 0.25)); box('neon_c', (-3.66, 2.06, 0.20), (-1.24, 2.09, 0.25)); solid((-3.66, 0, -0.25), (-1.24, 2.06, 0.27)); solid((1.2, 0, -0.27), (2.9, 1.05, 0.27)); solid((0.75, 0, -0.2), (1.15, 0.95, 0.2))


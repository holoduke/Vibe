# What stands in the towers' lobbies, behind their glass (highmill_lib.py `lobby` makes the room itself: floor, ceiling, panes, doors).
# One seed is one tower; seed % 4 says what its art wall is: a pond of light with koi, three great paintings, a flow of light, a garden that grows on the wall.
# The bodies and the pictures are the shops' (highmill_shops.py). Everything is in part 'p': there from 140 m, untraced.
import math, random
import kit_lib as K
from kit_lib import box, quad, poly, cyl, part, move, solid, add, sub, mul, norm
from highmill_lib import *
from highmill_neon import media
import highmill_shops as S

TAU = 2 * math.pi
TONE = 'camvcgam'


def cushion(g, lo, hi, e=0.05):
    """A soft block: its upper edges slope."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi; ym = y1 - e
    box(g, (x0, y0, z0), (x1, ym, z1), skip='y'); quad(g, (x0 + e, y1, z1 - e), (x1 - e, y1, z1 - e), (x1 - e, y1, z0 + e), (x0 + e, y1, z0 + e))
    A = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]; B = [(x0 + e, z0 + e), (x1 - e, z0 + e), (x1 - e, z1 - e), (x0 + e, z1 - e)]
    for i, n in enumerate(((0, 1, -1), (1, 1, 0), (0, 1, 1), (-1, 1, 0))): j = (i + 1) % 4; poly(g, [(A[i][0], ym, A[i][1]), (A[j][0], ym, A[j][1]), (B[j][0], y1, B[j][1]), (B[i][0], y1, B[i][1])], n)


def sofa(w, g, seats=3):
    """It stands with its back at z = -0.45 and looks to z +."""
    box('black', (-w + 0.08, 0.05, -0.38), (w - 0.08, 0.14, 0.38)); cushion(g, (-w, 0.14, -0.45), (w, 0.30, 0.45), 0.02)
    for i in range(seats):
        a, b = -w + 0.17 + i * (2 * w - 0.34) / seats, -w + 0.17 + (i + 1) * (2 * w - 0.34) / seats
        cushion(g, (a + 0.008, 0.30, -0.24), (b - 0.008, 0.46, 0.46), 0.045); cushion(g, (a + 0.008, 0.40, -0.40), (b - 0.008, 0.86, -0.20), 0.06)
    for q in (-1, 1): x0, x1 = sorted((q * w, q * (w - 0.17))); cushion(g, (x0, 0.14, -0.45), (x1, 0.62, 0.45), 0.04)
    quad(g, (w, 0.14, -0.45), (-w, 0.14, -0.45), (-w, 0.80, -0.42), (w, 0.80, -0.42))


def floor_lamp(x, z):
    S.turned('metal_b', x, 0.03, z, ((0.16, 0.0), (0.16, 0.015), (0.012, 0.03), (0.012, 1.55)), 12); S.turned('shelf_glow', x, 1.45, z, ((0.24, 0.0), (0.17, 0.32)), 18); S.turned('metal_b', x, 1.77, z, ((0.171, 0.0), (0.0, 0.004)), 18)


def rings(x, y, z, h, tone, k=1.0):
    """Rings of light that hang from the ceiling at h, one in the other, none of them level."""
    for i, (r, a, b) in enumerate(((1.55, 0.16, 0.05), (1.12, -0.20, 0.14), (0.70, 0.10, -0.28))):
        u, v = norm((1.0, a, 0.0)), norm((0.0, b, -1.0)); c = (x, y + 0.34 * (i - 1), z)
        S.hoop('neon_w' if i != 1 else 'neon_' + tone, c, r * k, 0.045, u, v, 40)
        for q in range(3): t = TAU * q / 3 + i; p = add(c, mul(add(mul(u, math.cos(t)), mul(v, math.sin(t))), r * k)); S.rod('black', p, (p[0], h, p[2]), 0.005, 3)


def growing(x0, x1, y0, y1, z, R):
    """A wall that grows: moss, leaves, some of it in flower."""
    quad('moss', (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z))
    for i in range(int((x1 - x0) * (y1 - y0) * 11)):
        x, y = x0 + 0.15 + (x1 - x0 - 0.3) * R.random(), y0 + 0.12 + (y1 - y0 - 0.24) * R.random(); a, l, q = R.random() * TAU, 0.14 + 0.18 * R.random(), 0.04 + 0.10 * R.random()
        for j in range(3):
            t = a + 2.1 * j; d = (math.cos(t), math.sin(t), 0.0); n = (-d[1] * 0.3, d[0] * 0.3, 0.0); c = (x, y, z + 0.02); m = add(c, mul(d, 0.55 * l))
            poly('leaf' if (i + j) % 3 else 'moss', [c, add(add(m, mul(n, l)), (0, 0, q)), add(add(c, mul(d, l)), (0, 0, 0.5 * q)), add(sub(m, mul(n, l)), (0, 0, q))], (0, 0.3, 1))
        if i % 17 == 0: S.flower(x, y, z + 0.06 + q, S.PETALS[(i // 17) % 7], 0.09 + 0.03 * R.random(), R)


def wall(kind, w, y0, y1, seed, tone, R):
    """Over the lifts: 2 w wide, from y0 to y1, on the plane z = 0 of the lifts' wall."""
    h = y1 - y0
    box('black', (-w - 0.12, y0 - 0.12, 0.0), (w + 0.12, y1 + 0.12, 0.06), skip='z')
    for a, b in ((y0 - 0.16, y0 - 0.12), (y1 + 0.12, y1 + 0.16)): box('neon_' + tone, (-w - 0.12, a, 0.02), (w + 0.12, b, 0.09), skip='z')
    if kind == 0 or kind == 2: media('screen_koi' if kind == 0 else 'screen_flow', (-w, y0, 0.065), (w, y0, 0.065), (w, y1, 0.065), (-w, y1, 0.065), 70 + seed, 2.0 * w, h)
    elif kind == 1:
        n = max(1, min(3, round(2 * w / (h * 0.80)))); a = 2 * w / n      # (as many as stand side by side; each cut from the middle of its painting)
        for i in range(n):
            r = S.art((seed + i * 3) % 8); pw, ph = a - 0.24, h - 0.20; k = pw / ph; u, v = r[2] - r[0], r[3] - r[1]
            if k > u / v: q = 0.5 * u / k; m = r[1] + q + 0.10 * (v - 2 * q); r = (r[0], m - q, r[2], m + q)      # (its upper part: that is where the heads are)
            else: m = 0.5 * (r[0] + r[2]); q = 0.5 * v * k; r = (m - q, r[1], m + q, r[3])
            x = -w + (i + 0.5) * a; S.face('art_l', x - pw / 2, x + pw / 2, y0 + 0.10, y1 - 0.10, 0.065, r)
    else:
        growing(-w, w, y0, y1, 0.065, R); k = min(h * 0.24, 1.0); a, b = K.xp((0.0, 3.2, 3.6)), K.xp((0.0, 0.5 * (y0 + y1), 0.0)); up_light(a, sub(b, a), 1.5, 34, 66, 16)
        for i in range(6): a = TAU * i / 6; S.hoop('neon_' + tone, (k * math.cos(a), 0.5 * (y0 + y1) + k * math.sin(a), 0.42), 0.72 * k, 0.04, m=22)


def lifts(hx, tone):
    """Four doors in the wall z = 0, each with its storey in light over it."""
    e = min(3.0, hx * 0.45)
    for i in range(4):
        x = (i - 1.5) * e; box('metal_b', (x - 0.85, 0.03, 0.0), (x + 0.85, 2.72, 0.07), skip='z')
        for q in (-1, 1): a, b = sorted((x + 0.012 * q, x + 0.70 * q)); box('metal_l', (a, 0.03, 0.02), (b, 2.40, 0.085), skip='z'); box('metal_d', (x + 0.60 * q - 0.008, 0.03, 0.085), (x + 0.60 * q + 0.008, 2.40, 0.089), skip='z')
        box('black', (x - 0.70, 2.44, 0.07), (x + 0.70, 2.67, 0.085), skip='z'); media('script_' + tone, (x - 0.42, 2.465, 0.09), (x + 0.42, 2.465, 0.09), (x + 0.42, 2.645, 0.09), (x - 0.42, 2.645, 0.09), 400 + i, 4.0, 1.0)
        if e > 2.2: box('black', (x + 0.92, 1.05, 0.0), (x + 1.08, 1.45, 0.03), skip='z'); [S.hoop('neon_' + tone, (x + 1.0, y, 0.033), 0.034, 0.010, m=10) for y in (1.17, 1.33)]


def desk(z, h, seed, tone, R):
    """Where one says one's name: battens with light behind them, a stone top, screens, flowers, who receives."""
    box('black', (-2.95, 0.03, z - 0.42), (2.95, 1.04, z + 0.36)); box('neon_' + tone, (-2.9, 0.10, z + 0.36), (2.9, 0.14, z + 0.40)); box('led', (-2.9, 0.985, z + 0.36), (2.9, 1.005, z + 0.40))
    for i in range(40): x = -2.93 + i * 5.86 / 39; box('walnut', (x - 0.045, 0.16, z + 0.36), (x + 0.045, 0.97, z + 0.42), skip='z')
    cushion('floor_d', (-3.1, 1.04, z - 0.50), (3.1, 1.12, z + 0.52), 0.02)
    for x, q in ((-1.55, 1), (0.95, -1)):                 # (two screens that look to who works there)
        box('metal_l', (x - 0.12, 1.12, z - 0.12), (x + 0.12, 1.13, z + 0.06)); S.rod('metal_l', (x, 1.13, z - 0.01), (x, 1.30, z - 0.01), 0.018); box('metal_d', (x - 0.30, 1.24, z - 0.03), (x + 0.30, 1.60, z), skip='Z'); quad('shelf_glow', (x + 0.28, 1.26, z - 0.034), (x - 0.28, 1.26, z - 0.034), (x - 0.28, 1.58, z - 0.034), (x + 0.28, 1.58, z - 0.034))
    S.bunch(2.35, 1.12, z + 0.05, R, S.PETALS[seed % 7], 11, 0.42, 0.075)
    for i in range(3): S.wrapped('mall', (-2.55 + 0.02 * i, 1.12 + 0.012 * i, z - 0.1), (-2.33 + 0.02 * i, 1.131 + 0.012 * i, z + 0.18), S.mall(S.MA.POSTER[i])) if hasattr(S.MA, 'POSTER') else None
    y = min(h - 1.2, 4.95); box('black', (-2.3, y, z - 0.06), (2.3, y + 0.05, z + 0.06)); box('led', (-2.3, y - 0.02, z - 0.05), (2.3, y, z + 0.05)); [S.rod('black', (x, y + 0.05, z), (x, h, z), 0.006, 3) for x in (-2.0, 2.0)]      # (its lamp)
    S.robot(-0.35, z - 0.85, tone, 0.03, 'shell_w' if seed % 3 else 'black', 1)
    solid((-3.1, 0, z - 0.55), (3.1, 1.12, z + 0.55))


def lounge(x, seed, tone, q, h):
    """Beside the lifts: a rug, two sofas and two chairs round a low table, a lamp, rings of light over it. The wall is on the side -q."""
    R = random.Random(seed * 3 + q); g = ('sofa', 'cloth_i', 'sofa_r', 'rug')[(seed + (q > 0)) % 4]
    box('rug', (x - 2.3, 0.03, -3.5), (x + 2.3, 0.045, 3.5)); box('sofa', (x - 2.15, 0.045, -3.35), (x + 2.15, 0.048, 3.35)); box('rug', (x - 2.05, 0.048, -3.25), (x + 2.05, 0.051, 3.25))
    for d, z in ((0, -2.35), (180, 2.35)):
        with move(x, 0.02, z, d): sofa(1.5, g); S.ball(('petal_y', 'pod_t', 'petal_v')[seed % 3], -1.12, 0.60, -0.08, 0.17, 12, 0.95); S.ball('sofa', 1.14, 0.60, -0.06, 0.16, 12, 0.95)
    for z in (-0.62, 0.62):
        with move(x - q * 1.55, 0.02, z * 1.25, 90 * q): sofa(0.46, ('pod_o', 'sofa', 'pod_t', 'sofa')[seed % 4], 1)
    S.turned('metal_b', x, 0.05, 0.0, ((0.36, 0.0), (0.36, 0.015), (0.05, 0.05), (0.045, 0.29), (0.20, 0.33)), 20); S.turned('floor_d', x, 0.38, 0.0, ((0.20, 0.0), (0.72, 0.0), (0.74, 0.02), (0.72, 0.04), (0.0, 0.04)), 32)
    for i in range(3): r = S.label((seed * 5 + i * 4) % 18); y = 0.42 + 0.022 * i; S.wrapped('goods', (x - 0.42 + 0.03 * i, y, -0.30), (x - 0.16 + 0.03 * i, y + 0.02, 0.04), r)
    S.turned('white', x + 0.28, 0.42, 0.18, ((0.05, 0.0), (0.16, 0.05), (0.19, 0.09), (0.17, 0.09), (0.05, 0.03)), 18); [S.ball(('pod_o', 'leaf', 'sofa_r')[i % 3], x + 0.28 + 0.07 * math.cos(i * 2.1), 0.50, 0.18 + 0.07 * math.sin(i * 2.1), 0.040, 8) for i in range(4)]
    S.cup('white', x + 0.10, 0.42, -0.36); floor_lamp(x + q * 1.75, -2.35 * q)
    rings(x, min(h - 1.9, 4.6), 0.0, h, tone); solid((x - 1.6, 0, -2.9), (x + 1.6, 0.8, 2.9))


def furnish(h, core, seed):
    """All of it. h: the ceiling; core (hx, hz): the lifts' block."""
    R = random.Random(seed); hx, hz = core; tone = TONE[seed % 8]; kind = seed % 4
    for y0, y1 in ((0.0, 0.18), (0.18, h)): box('core' if y0 > 0 else 'metal_d', (-hx, y0, -hz), (hx, y1, hz), skip='yY')
    for s in (1, -1):
        with move(0.0, 0.0, s * hz, 0 if s > 0 else 180):
            lifts(hx, tone); wall(kind, hx * 0.84, 3.55, max(h - 0.9, 4.9), seed + (s < 0), tone, R)
        with move(0.0, 0.0, 0.0, 0 if s > 0 else 180): desk(hz + 5.2, h, seed, tone, R)
        # the block's narrow sides: a painting where one sits, a lamp over it
        with move(s * hx, 0.0, 0.0, 90 * s):
            w = min(hz * 0.62, 2.0); b = w * 1.5; y = 1.35; b = min(2 * b, h - 2.6); S.framed('art_l', 0.0, y, b / 1.5, b, 0.0, S.art((seed * 3 + (s > 0) * 4 + 1) % 8), 'metal_b', 0.05, 0.06)
        lounge(s * (hx + 4.4), seed, tone, s, h)
    # which storey who is on, by the way in
    for s in (1, -1):
        with move(3.9 * s, 0.0, s * (hz + 5.2), 0 if s > 0 else 180):
            box('black', (-0.36, 0.03, -0.09), (0.36, 2.25, 0.09)); media('screen_lines', (-0.31, 0.95, 0.094), (0.31, 0.95, 0.094), (0.31, 2.18, 0.094), (-0.31, 2.18, 0.094), 90 + seed, 6.0, 12.0)
            for i in range(6): box('neon_' + tone if i == 1 else 'white', (-0.28, 0.80 - 0.09 * i, 0.09), (-0.28 + 0.24 + 0.05 * (i * 3 % 5), 0.815 - 0.09 * i, 0.093), skip='z')
            solid((-0.4, 0, -0.12), (0.4, 2.2, 0.12))
    for sx in (1, -1):
        for sz in (1, -1): x, z = sx * (hx + 1.0), sz * (hz + 1.2); S.turned('pot', x, 0.03, z, ((0.30, 0.0), (0.44, 0.10), (0.50, 0.45), (0.44, 0.70), (0.40, 0.66), (0.0, 0.62)), 20); K.P.col.append('pot fiddle %.2f 0.66 %.2f 0.40 in' % (x, z))

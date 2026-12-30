# THE SHOPS OF HIGHMILL'S PASSAGE (make_highmill.py): thirty rooms of ten kinds behind the glass that highmill_arcade.py puts up. A design of its own
# (`shops`: only what is seen from close by, part 'p'), on a plot at the plan's origin like the passage itself.
#
# A SHOP'S FRAME: x to the right as you look in from the passage, y up, z toward you; the glass at z = 0, the back wall near z = -5. The passage
# bends, so a shop is wider or narrower at the back than at the front: Room.hw(z) is half its width there, and everything asks it.
# WHAT IS PRINTED comes from sheets the game has already (place.pkg: art, cells, mall, goods and the same with _l, which light themselves):
# paintings and game pictures of the party centre, the shopping centre's menus, posters, spines and cloth, the beach bar's bottle labels.
# WALLS ARE DULL: a surface smoother than 0.38 asks for a mirror's ray at every pixel (deferred_lighting.frag "A DULL SURFACE TAKES NO RAY"), and a room is all walls.
# In `walnut` instead of the lobbies' satin `desk` (slot 69: 0.36) the noodle bar is 0.9 ms cheaper at 2560 x 1440: its mirror rays 1.8 -> 0.7 ms.
import math, os, random, sys
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, solid, add, sub, mul, norm, cross, dot, lerp
from highmill_lib import *
from highmill_neon import media, ribbon, revolve
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'mall'))
import mall_atlas as MA

NOODLES, SCREENS, CLOTHES, GAMES, BOOKS, FLOWERS, GALLERY, BAR, TANKS, ROBOTS = range(10)
# which shop is where: the right side (west) from the first bay on, then the left; the wide ones to who needs room
RIGHT = (BAR, CLOTHES, FLOWERS, ROBOTS, GAMES, TANKS, NOODLES, SCREENS, GALLERY, BOOKS, BAR, CLOTHES, FLOWERS, NOODLES, GAMES)
LEFT = (BOOKS, SCREENS, GALLERY, NOODLES, FLOWERS, BAR, CLOTHES, BOOKS, TANKS, SCREENS, ROBOTS, GAMES, GALLERY, CLOTHES, TANKS)
TONE = ('a', 'c', 'm', 'v', 'a', 'g', 'w', 'a', 'c', 'm')                # (the colour of its sign and of its lines of light)
#        noodles  screens    clothes  games      books    flowers  gallery  bar     tanks      robots
FLOOR = ('deck', 'floor_n', 'deck', 'carpet', 'deck', 'floor_c', 'floor', 'deck', 'floor_n', 'floor_n')
BACK = ('walnut', 'soffit_d', 'wall_w', 'soffit_d', 'walnut', 'moss', 'wall_w', 'walnut', 'soffit_d', 'fin_d')
SIDE = ('walnut', 'soffit_d', 'wall_w', 'soffit_d', 'walnut', 'wall_g', 'wall_w', 'wall_r', 'soffit_d', 'fin_d')
H = 4.45                                                                  # (the ceiling)
BRIGHT = ('sofa_r', 'pod_o', 'pod_t', 'sofa', 'cloth_i', 'white', 'rug', 'black')


def kind_of(side, b): return (RIGHT if side > 0 else LEFT)[b - 1]


# ------------------------------------------------------------------------------------------------ pictures: (u0, v at its top, u1, v at its foot)
def art(i): return (i % 4 * 0.25 + 0.002, i // 4 * 0.375 + 0.002, i % 4 * 0.25 + 0.248, i // 4 * 0.375 + 0.373) if i < 8 else ((i - 8) * 0.5 + 0.002, 0.752, (i - 8) * 0.5 + 0.498, 0.998)
def cell(i): return (i % 5 * 0.2 + 0.002, i // 5 * 0.2 + 0.002, i % 5 * 0.2 + 0.198, i // 5 * 0.2 + 0.198)
def mall(r): return ((r[0] + 3) / 4096, (r[1] + 3) / 4096, (r[0] + r[2] - 3) / 4096, (r[1] + r[3] - 3) / 4096)
def label(i): x, y = (512 + 384 * i, 3072) if i < 9 else (384 * (i - 9), 3584); return ((x + 8) / 4096, (y + 8) / 4096, (x + 376) / 4096, (y + 504) / 4096)
def spines(k, n): return ((32 * k) / 4096, (MA.SPINE_Y + 3) / 4096, (32 * (k + n)) / 4096, (MA.SPINE_Y + MA.SPINE_H - 3) / 4096)


def face(g, x0, x1, y0, y1, z, r):
    """A picture that looks to the passage."""
    quv(g, (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), r[0], r[2], r[3], r[1])


def flat(g, x0, x1, z0, z1, y, r):
    """One that lies on a table, to be read from the passage (z1 is nearer)."""
    quv(g, (x0, y, z1), (x1, y, z1), (x1, y, z0), (x0, y, z0), r[0], r[2], r[3], r[1])


def framed(g, cx, y0, w, h, z, r, rim='black', e=0.05, d=0.05):
    box(rim, (cx - w / 2 - e, y0 - e, z), (cx + w / 2 + e, y0 + h + e, z + d), skip='z'); face(g, cx - w / 2, cx + w / 2, y0, y0 + h, z + d + 0.004, r)


def wrapped(g, lo, hi, r):
    """A box with the picture on its front, its top and its sides."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    face(g, x0, x1, y0, y1, z1, r); flat(g, x0, x1, z0, z1, y1, r)
    quv(g, (x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0), r[0], r[2], r[3], r[1]); quv(g, (x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), r[0], r[2], r[3], r[1])


# ------------------------------------------------------------------------------------------------ bodies
def turned(g, x, y, z, prof, m=10, kx=1.0, kz=1.0):
    """A turned body that stands at (x, y, z), pressed flat by kx, kz; smooth where its outline bends gently, an edge where it does not."""
    S = []
    for (r0, y0), (r1, y1) in zip(prof, prof[1:]): l = max(math.hypot(r1 - r0, y1 - y0), 1e-6); S.append(((y1 - y0) / l, -(r1 - r0) / l))
    def at_(k, j):                                        # (piece k's slope at the point j of the outline)
        o = S[j - 1] if j == k else S[j] if j < len(S) else S[k]
        if j == 0 and k == 0 or o[0] * S[k][0] + o[1] * S[k][1] < 0.35: o = S[k]
        return (o[0] + S[k][0], o[1] + S[k][1])
    for k, ((r0, y0), (r1, y1)) in enumerate(zip(prof, prof[1:])):
        n0, n1 = at_(k, k), at_(k, k + 1)
        for i in range(m):
            a, b = TAU * i / m, TAU * (i + 1) / m; A, B = (math.sin(a), math.cos(a)), (math.sin(b), math.cos(b))
            p = [(x + q[0] * r * kx, y + h, z + q[1] * r * kz) for q, r, h in ((A, r0, y0), (B, r0, y0), (B, r1, y1), (A, r1, y1))]
            N = [(q[0] * n[0] / kx, n[1], q[1] * n[0] / kz) for q, n in ((A, n0), (B, n0), (B, n1), (A, n1))]
            tri(g, p[0], p[1], p[2], (N[0], N[1], N[2])); tri(g, p[0], p[2], p[3], (N[0], N[2], N[3]))


def lantern(g, x, y, z, k=1.0):
    """A paper lantern under (x, y, z), rounder than those over the passage: here one stands right under it."""
    turned(g, x, y - 0.62 * k, z, [(r * k, h * k) for r, h in ((0.07, 0.0), (0.135, 0.045), (0.178, 0.11), (0.195, 0.20), (0.178, 0.29), (0.135, 0.355), (0.07, 0.40))], 14)
    for h in (0.63, 0.23): cyl('black', (x, y - h * k, z), (x, y - (h - 0.03) * k, z), 0.078 * k, 10)
    rod('black', (x, y - 0.20 * k, z), (x, H, z), 0.006, 4)


BALL = (((0.0, 0.0), (1.0, 1.0), (0.0, 2.0)), ((0.0, 0.0), (0.78, 0.38), (0.98, 1.2), (0.0, 2.0)), ((0.0, 0.0), (0.72, 0.30), (1.0, 1.0), (0.72, 1.70), (0.0, 2.0)), ((0.0, 0.0), (0.5, 0.134), (0.866, 0.5), (1.0, 1.0), (0.866, 1.5), (0.5, 1.866), (0.0, 2.0)))
def ball(g, x, y, z, r, m=8, k=1.0):
    """As round as its size asks for: thirty shops hold thousands."""
    q = 0 if r < 0.022 else 1 if r < 0.045 else 2 if r < 0.085 else 3; turned(g, x, y - r * k, z, [(a * r, b * r * k) for a, b in BALL[q]], min(m, (4, 6, 8, 14)[q]))
def disc(g, c, n, r, m=8):
    n = norm(n); u = norm(cross(n, (0.0, 0.0, 1.0) if abs(n[2]) < 0.9 else (1.0, 0.0, 0.0))); v = cross(n, u)
    poly(g, [add(c, add(mul(u, r * math.cos(TAU * i / m)), mul(v, r * math.sin(TAU * i / m)))) for i in range(m)], n)
def rod(g, a, b, r, m=6, r1=None): cyl(g, a, b, r, m, r1, caps=False)
def bars(g, X, y0, y1, z0, z1):
    for x0, x1 in X: box(g, (x0, y0, z0), (x1, y1, z1))


def hoop(g, c, r, w, u=(1, 0, 0), v=(0, 1, 0), m=20, part_=1.0, at=0.0):
    """A ring of light (or a piece of one) in the plane of u and v."""
    A = [at + TAU * part_ * i / m for i in range(m + 1)]; O = [norm(add(mul(u, math.cos(a)), mul(v, math.sin(a)))) for a in A]
    ribbon(g, [add(c, mul(add(mul(u, math.cos(a)), mul(v, math.sin(a))), r)) for a in A], O, w, w)


BOTTLES = (((0.036, 0.0), (0.038, 0.19), (0.036, 0.205), (0.013, 0.25), (0.013, 0.31)), ((0.046, 0.0), (0.048, 0.13), (0.044, 0.15), (0.016, 0.19), (0.016, 0.25)),
           ((0.033, 0.0), (0.034, 0.24), (0.013, 0.27), (0.013, 0.335)), ((0.050, 0.0), (0.056, 0.06), (0.046, 0.14), (0.016, 0.18), (0.016, 0.24)))
GLASS = ('btl_a', 'btl_k', 'btl_c', 'btl_b', 'btl_g', 'btl_a', 'btl_g', 'btl_c', 'btl_c', 'btl_a', 'btl_o', 'btl_k', 'btl_g', 'btl_r', 'btl_a', 'btl_a', 'btl_g', 'btl_r')
def bottle(x, y, z, i, k=1.0):
    P = BOTTLES[(i * 7 + i // 3) % 4]; turned(GLASS[i % 18], x, y, z, [(r * k, h * k) for r, h in P], 7); t = P[-1][1] * k; r = P[1][0] * k
    turned('black' if i % 3 else 'metal_b', x, y + t, z, ((0.017 * k, 0.0), (0.017 * k, 0.022 * k), (0.0, 0.023 * k)), 5)
    y0, y1 = y + 0.035 * k, y + (0.125 if i % 4 else 0.115) * k; q = r * 1.03; L = label(i % 18); m = 0.5 * (L[0] + L[2])      # (its label: two faces round the front)
    for a, b, u0, u1 in ((-0.95, 0.0, L[0], m), (0.0, 0.95, m, L[2])):
        A, B = (x + q * math.sin(a), z + q * math.cos(a)), (x + q * math.sin(b), z + q * math.cos(b)); quv('goods', at3(A, y0), at3(B, y0), at3(B, y1), at3(A, y1), u0, u1, L[3], L[1])


def bowl(g, x, y, z, r=0.10, m=12): turned(g, x, y, z, ((r * 0.45, 0.0), (r * 0.86, r * 0.45), (r, r * 0.82), (r * 0.93, r * 0.82), (r * 0.80, r * 0.5))[:5 if m > 9 else 4], m)
def glass_(x, y, z, k=1.0): turned('btl_c', x, y, z, ((0.026 * k, 0.0), (0.034 * k, 0.095 * k)), 8)
def cup(g, x, y, z): turned(g, x, y, z, ((0.026, 0.0), (0.040, 0.075), (0.035, 0.075), (0.030, 0.03)), 9)


def stool(x, z, g='sofa_r', h=0.66):
    low = h < 0.6; m = 'black' if low else 'metal_l'        # (the low ones stand in the passage, right under its spots)
    turned(m, x, 0.03, z, ((0.20, 0.0), (0.20, 0.015), (0.035, 0.04), (0.028, h - 0.05)), 14 if low else 10); turned(g, x, h, z, ((0.19, -0.02), (0.205, 0.03), (0.18, 0.065), (0.0, 0.075)), 16 if low else 12)
    if not low: hoop(m, (x, 0.27, z), 0.15, 0.016, (1, 0, 0), (0, 0, -1), 8)


def figure(x, z, g, legs, hang, pose=0, base=True):
    """A shop's figure (white, no face) with clothes on. hang: how far the coat comes down; legs: the trousers' stuff."""
    y = 0.10 if base else 0.03
    if base: cyl('white', (x, 0.03, z), (x, y, z), 0.34, 16)
    s = 0.06 * (1 if pose % 2 else -1)
    for k in (-1, 1):                                     # shoes, trousers
        fx, fz = x + 0.10 * k, z + s * k; ball('black', fx, y + 0.045, fz + 0.05, 0.055, 7, 0.75); ball('black', fx, y + 0.04, fz + 0.12, 0.045, 7, 0.8)
        cyl(legs, (fx, y + 0.06, fz), (x + 0.085 * k, y + 0.50, z + 0.5 * s * k), 0.060, 9, 0.072, caps=False); cyl(legs, (x + 0.085 * k, y + 0.50, z + 0.5 * s * k), (x + 0.075 * k, y + 0.92, z), 0.072, 9, 0.095, caps=False)
    b = y + 0.90 - hang
    turned(g, x, b, z, ((0.02, 0.0), (0.215 + 0.12 * hang, 0.0), (0.185, hang + 0.05), (0.165, hang + 0.18), (0.205, hang + 0.42), (0.215, hang + 0.53), (0.13, hang + 0.60), (0.062, hang + 0.635)), 14, 1.0, 0.66)
    turned('sofa' if g != 'sofa' else 'sofa_r', x, b + hang + 0.585, z, ((0.075, 0.0), (0.085, 0.03), (0.070, 0.075), (0.05, 0.08)), 10, 1.0, 0.85)      # (a collar)
    cyl('white', (x, b + hang + 0.62, z), (x, b + hang + 0.74, z + 0.01), 0.05, 9, caps=False); ball('white', x, b + hang + 0.84, z + 0.02, 0.092, 11, 1.28)
    t = b + hang + 0.54
    for k in (-1, 1):                                     # arms: down, or a hand on the hip
        a = (x + 0.20 * k, t, z)
        if pose == 2 and k > 0: e, h = (x + 0.40 * k, t - 0.24, z - 0.05), (x + 0.21 * k, t - 0.44, z + 0.08)
        else: e, h = (x + 0.265 * k, t - 0.28, z - 0.02), (x + 0.27 * k, t - 0.54, z + 0.08 + 0.05 * k * (pose == 1))
        ball(g, *a, 0.070, 8); cyl(g, a, e, 0.062, 8, 0.050, caps=False); ball(g, *e, 0.050, 7); cyl(g, e, h, 0.050, 8, 0.040, caps=False); ball('white', h[0], h[1] - 0.05, h[2] + 0.01, 0.040, 7, 1.5)


def robot(x, z, tone, y=0.0, g='shell_w', arm=0):
    """A machine that looks a little like us: shells over dark joints, a visor of light."""
    n = 'neon_' + tone
    for k in (-1, 1):
        f, kn, hp = (x + 0.13 * k, y + 0.05, z + 0.03), (x + 0.125 * k, y + 0.50, z + 0.04), (x + 0.10 * k, y + 0.93, z)
        box('metal_d', (f[0] - 0.055, y, z - 0.10), (f[0] + 0.055, y + 0.055, z + 0.17)); ball(g, f[0], y + 0.07, z + 0.06, 0.06, 8, 0.8)
        cyl('metal_d', f, kn, 0.035, 7, caps=False); cyl(g, lerp(f, kn, 0.18), lerp(f, kn, 0.86), 0.052, 10, 0.074); ball('metal_d', *kn, 0.060, 8); cyl(n, (kn[0] - 0.062, kn[1], kn[2]), (kn[0] + 0.062, kn[1], kn[2]), 0.030, 10)
        cyl('metal_d', kn, hp, 0.045, 7, caps=False); cyl(g, lerp(kn, hp, 0.16), lerp(kn, hp, 0.88), 0.074, 10, 0.092); ball('metal_d', *hp, 0.075, 8)
    turned('metal_d', x, y + 0.90, z, ((0.02, 0.0), (0.13, 0.02), (0.105, 0.12), (0.10, 0.26), (0.12, 0.32)), 12, 1.0, 0.75)
    for i in range(3): turned('metal_l', x, y + 1.03 + 0.055 * i, z, ((0.105, 0.0), (0.118, 0.012), (0.105, 0.024)), 12, 1.0, 0.78)
    turned(g, x, y + 1.18, z, ((0.09, 0.0), (0.155, 0.05), (0.215, 0.20), (0.205, 0.30), (0.10, 0.36), (0.05, 0.37)), 14, 1.0, 0.68)
    cyl(n, (x, y + 1.36, z + 0.125), (x, y + 1.36, z + 0.150), 0.040, 14); hoop('metal_d', (x, y + 1.36, z + 0.142), 0.052, 0.016, m=14)
    cyl('metal_d', (x, y + 1.52, z), (x, y + 1.62, z), 0.042, 8, caps=False); ball(g, x, y + 1.73, z, 0.105, 12, 1.22); turned('btl_k', x, y + 1.665, z + 0.020, ((0.080, 0.0), (0.098, 0.04), (0.098, 0.09), (0.078, 0.13)), 12)
    hoop(n, (x, y + 1.735, z + 0.022), 0.101, 0.014, (1, 0, 0), (0, 0, 1), 8, 0.42, 0.10 * TAU / 2.5)
    for k in (-1, 1):
        cyl('metal_d', (x + 0.095 * k, y + 1.73, z), (x + 0.125 * k, y + 1.73, z), 0.045, 9); s = (x + 0.245 * k, y + 1.44, z); ball(g, *s, 0.082, 10)
        if arm and k > 0: e, h = (x + 0.36 * k, y + 1.24, z + 0.10), (x + 0.33 * k, y + 1.50, z + 0.24)
        else: e, h = (x + 0.30 * k, y + 1.15, z - 0.02), (x + 0.29 * k, y + 0.88, z + 0.09)
        robot_arm(s, e, h, g, n)


def robot_arm(s, e, h, g='shell_w', n='neon_c'):
    cyl('metal_d', s, e, 0.034, 7, caps=False); cyl(g, lerp(s, e, 0.22), lerp(s, e, 0.82), 0.052, 9, 0.046); ball('metal_d', *e, 0.045, 8)
    cyl('metal_d', e, h, 0.028, 7, caps=False); cyl(g, lerp(e, h, 0.16), lerp(e, h, 0.86), 0.046, 9, 0.036); cyl(n, lerp(e, h, 0.86), lerp(e, h, 0.90), 0.037, 9)
    d = norm(sub(h, e)); s_ = norm(cross(d, (0.3, 0.2, 1.0))); box('metal_d', sub(h, (0.028, 0.028, 0.028)), add(h, (0.028, 0.028, 0.028)))
    for q in (-1.2, -0.4, 0.4, 1.2): a = add(h, mul(s_, 0.018 * q)); m = add(a, mul(d, 0.055)); rod('metal_l', a, m, 0.009, 5); rod('metal_l', m, add(m, add(mul(d, 0.045), mul(s_, -0.008 * q))), 0.008, 5)


def flower(x, y, z, g, r, R):
    """One blossom: five petals round a yellow heart, somewhat turned up."""
    a0 = R.random() * TAU; t = 0.35 + 0.4 * R.random(); f = norm((0.5 * math.sin(a0), 0.8, 0.5 + 0.5 * math.cos(a0))); u = norm(cross(f, (0.3, 0.1, -1.0))); v = cross(f, u); c = (x, y, z)
    for i in range(5):
        a = TAU * i / 5 + a0; d = add(mul(u, math.cos(a)), mul(v, math.sin(a))); s = add(mul(u, -math.sin(a)), mul(v, math.cos(a))); m = add(add(c, mul(d, 0.62 * r)), mul(f, 0.30 * r * t)); e = add(add(c, mul(d, r)), mul(f, 0.5 * r * t))
        for w in ((1, -1) if r > 0.07 else (1,)): poly(g, [c, add(m, mul(s, 0.36 * r)), e, add(m, mul(s, -0.36 * r))], mul(f, w))
    ball('petal_y', *add(c, mul(f, 0.10 * r)), 0.20 * r, 4)


def green(x, y, z, R, n=6):
    """A few leaves between the stems."""
    for i in range(n):
        a = TAU * i / n + R.random(); d = (math.cos(a), 0.0, math.sin(a)); s = (-d[2] * 0.045, 0.0, d[0] * 0.045); m = (x + 0.10 * d[0], y + 0.10, z + 0.10 * d[2]); e = (x + 0.20 * d[0], y + 0.08 + 0.10 * R.random(), z + 0.20 * d[2])
        for w in (1, -1): poly('leaf', [(x, y, z), add(m, s), e, sub(m, s)], (0, w, 0))


def vine(x, y, z, l, R, d=(0.0, 1.0)):
    """A shoot that hangs down l metres, a leaf left and right all along it. d: the way it leans out first."""
    n = max(3, round(l / 0.075)); s = (-d[1], d[0]); w = 0.03 + 0.05 * R.random(); f = R.random() * TAU; o = 0.05 + 0.07 * R.random()
    P = [(x + d[0] * o * min(1.0, 3.0 * i / n) + s[0] * w * math.sin(f + 4.0 * i / n), y - l * i / n + 0.04 * math.sin(min(1.0, 3.0 * i / n) * math.pi), z + d[1] * o * min(1.0, 3.0 * i / n) + s[1] * w * math.sin(f + 4.0 * i / n)) for i in range(n + 1)]
    for i in range(1, n + 1):
        k = (1 if i % 2 else -1); q = 0.055 * (1.15 - 0.5 * i / n) * (0.8 + 0.4 * R.random()); t = (s[0] * k, 0.0, s[1] * k); c = P[i]; m = add(add(c, mul(t, q)), (d[0] * 0.02, -0.35 * q, d[1] * 0.02)); e = add(add(c, mul(t, 1.9 * q)), (0, -1.3 * q, 0)); u = mul((d[0] * 0.3, 1.0, d[1] * 0.3), 0.62 * q)
        poly('leaf' if (i + int(f * 9)) % 4 else 'moss', [c, sub(m, u), e, add(m, u)], (d[0], 0.5, d[1])); a = P[i - 1]; poly('moss', [add(a, mul(t, 0.004)), sub(a, mul(t, 0.004)), sub(c, mul(t, 0.004)), add(c, mul(t, 0.004))], (d[0], 0, d[1]))


PETALS = ('sofa_r', 'petal_p', 'petal_w', 'petal_y', 'petal_v', 'bloom', 'pod_o')
def bunch(x, y, z, R, g=None, n=7, h=0.42, r=0.055):
    """Cut flowers in a tin."""
    turned('metal_l' if R.random() < 0.6 else 'btl_b', x, y, z, ((0.075, 0.0), (0.105, 0.24), (0.095, 0.24)), 10); g = g or PETALS[int(R.random() * 7)]
    for i in range(n):
        a = TAU * i / n + R.random(); q = 0.05 + 0.10 * R.random(); t = (x + q * 1.5 * math.cos(a), y + 0.20 + h * (0.7 + 0.4 * R.random()), z + q * 1.5 * math.sin(a)); rod('leaf', (x + 0.3 * q * math.cos(a), y + 0.18, z + 0.3 * q * math.sin(a)), t, 0.006, 4); flower(*t, g, r * (0.85 + 0.4 * R.random()), R)
    green(x, y + 0.22, z, R)


# ------------------------------------------------------------------------------------------------ a room
class Room:
    def __init__(s, side, b, kind):
        import highmill_arcade as A
        s.A, s.side, s.b, s.kind, s.R, s.tone = A, side, b, kind, random.Random(b * 2 + (side > 0) + 40), TONE[kind]
        s.s0, s.s1 = b * A.BAY + 0.18, (b + 1) * A.BAY - 0.18; s.c = 0.5 * (s.s0 + s.s1); s.W = lambda w: side * (A.HALF + w)
        r = A.frame(s.c)[2]; t = (-r[0] * side, -r[1] * side); s.o = A.at(s.c, s.W(0.0), 0.0); s.deg = math.degrees(math.atan2(t[0], t[1]))
        def loc(p): d = (p[0] - s.o[0], p[2] - s.o[2]); return (d[0] * t[1] - d[1] * t[0], d[0] * t[0] + d[1] * t[1])      # (the plan's place -> x, z here)
        F = [loc(A.at(q, s.W(0.0), 0)) for q in (s.s0, s.s1)]; B = [loc(A.at(q, s.W(A.BACK), 0)) for q in (s.s0, s.s1)]
        s.f, s.k = min(abs(p[0]) for p in F) - 0.03, min(abs(p[0]) for p in B) - 0.03
        s.zb = max(loc(A.at(s.s0 + (s.s1 - s.s0) * i / 8, s.W(A.BACK), 0))[1] for i in range(9)) + 0.04      # (the back wall: straight, before the bent one)
        def wx(i): t = (s.zb - F[i][1]) / (B[i][1] - F[i][1]); return F[i][0] + (B[i][0] - F[i][0]) * t
        s.ends = sorted((wx(0), wx(1)))                    # (the back wall reaches to the side walls themselves: in a bend one of them stands further out than hw)
        s.zf = min(loc(A.at(s.s0 + (s.s1 - s.s0) * i / 8, s.W(0.18), 0))[1] for i in range(9)) - 0.05       # (behind the glass)
    def hw(s, z): return s.f + (s.k - s.f) * min(max(-z / s.A.BACK, 0.0), 1.0)
    def frame(s): return move(s.o[0], 0.0, s.o[2], s.deg)
    def wall(s, q):
        """The side wall on the right (1) or the left (-1): x along it, from -2.4 to 2.4 (the front at x = 2.4 q), z out from it."""
        a, b = (s.hw(0.0) * q, 0.0), (s.hw(-5.0) * q, -5.0); a, b = (b, a) if q > 0 else (a, b); l = math.dist(a, b); d = ((b[0] - a[0]) / l, (b[1] - a[1]) / l)
        return move(0.5 * (a[0] + b[0]), 0.0, 0.5 * (a[1] + b[1]), math.degrees(math.atan2(-d[1], d[0])))
    def stop(s, x0, x1, z0, z1, h, step=0.7):
        """What one bumps into: in pieces, as the boxes of a turned thing are larger than it."""
        n, m = max(1, math.ceil((x1 - x0) / step)), max(1, math.ceil((z1 - z0) / step))
        for i in range(n):
            for j in range(m): solid((x0 + (x1 - x0) * (i + 0.12) / n, 0, z0 + (z1 - z0) * (j + 0.12) / m), (x0 + (x1 - x0) * (i + 0.88) / n, h, z0 + (z1 - z0) * (j + 0.88) / m))

    def shell(s):
        A, W, k = s.A, s.W, s.kind; g = SIDE[k]
        A.strip(FLOOR[k], s.s0, s.s1, W(0.0), W(A.BACK), 0.035); A.strip('soffit_d' if k != GALLERY else 'wall_w', s.s0, s.s1, W(0.0), W(A.BACK), H, False)
        A.across(g, s.s0, W(0), W(A.BACK), 0, H, 1); A.across(g, s.s1, W(0), W(A.BACK), 0, H, -1)
        with s.frame():
            a, b = s.ends[0] - 0.03, s.ends[1] + 0.03; quad(BACK[k], (a, 0, s.zb), (b, 0, s.zb), (b, H, s.zb), (a, H, s.zb))
            for q in (-1, 1):                             # a foot along the walls, a line of light in the corner of wall and ceiling, two rails with spots
                with s.wall(q): box('black', (-2.45, 0.03, 0.0), (2.3, 0.13, 0.025)); box('neon_' + ('a' if s.tone == 'g' else s.tone), (-2.4, H - 0.07, 0.02), (2.2, H - 0.03, 0.05), skip='zY')
            for z in (-1.35, -3.3):
                w = s.hw(z) - 0.5; box('black', (-w, H - 0.10, z - 0.02), (w, H - 0.06, z + 0.02)); n = max(3, round(w * 2 / 1.3))
                for i in range(n):
                    x = -w + 2 * w * (i + 0.5) / n; rod('black', (x, H - 0.24, z), (x, H - 0.10, z), 0.012, 4); rod('black', (x, H - 0.24, z + 0.05), (x, H - 0.33, z - 0.10), 0.045, 8); disc('black', (x, H - 0.24, z + 0.05), (0, 0.09, 0.15), 0.045); disc('glow_in', (x, H - 0.329, z - 0.099), (0, -0.09, -0.15), 0.040)
        p = A.at(s.c, W(1.9), H - 0.1); K.P.col.append('lightin %.2f %.2f %.2f %.2f spot 0 -1 0 46 80' % (*p, (1.5, 1.2, 1.7, 0.7, 1.5, 1.6, 1.6, 1.1, 0.8, 1.2)[k]))

    def rows(s, x0, x1, Y, z0, z1, g='walnut', posts=1.1, back=None):
        """A case of shelves: uprights, boards at the heights Y."""
        n = max(1, round((x1 - x0) / posts))
        for i in range(n + 1): x = x0 + (x1 - x0) * i / n; box(g, (x - 0.018, 0.03, z0), (x + 0.018, Y[-1] + 0.02, z1), skip='zy')
        for y in Y: box(g, (x0, y - 0.03, z0), (x1, y, z1), skip='z')
        if back: quad(back, (x0, Y[0], z0 + 0.01), (x1, Y[0], z0 + 0.01), (x1, Y[-1], z0 + 0.01), (x0, Y[-1], z0 + 0.01))

    def books(s, x0, x1, y, h, z0, z1):
        R = s.R; x = x0
        while x < x1 - 0.12:
            n = 3 + int(R.random() * 7); w = min(n * 0.042, x1 - x); n = max(1, int(w / 0.042)); t = h * (0.62 + 0.34 * R.random())
            if R.random() < 0.10: cup(BRIGHT[int(R.random() * 7)], x + 0.09, y, 0.5 * (z0 + z1)); x += 0.20; continue
            d = z1 - 0.03 * R.random(); face('mall', x, x + w, y, y + t, d, spines(int(R.random() * (127 - n)), n)); box('sofa', (x, y, z0), (x + w, y + t - 0.008, d - 0.004), skip='zyZ'); x += w + (0.008 if R.random() < 0.75 else 0.16)

    # ---------------------------------------------------------------------------------------- the ten
    def noodles(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.1
        # the kitchen: tiles, a steel bench with fires, pots, a hood; bowls on a board; the menu in light over it
        quad('tile_w', (-w, 0.95, zb + 0.02), (w, 0.95, zb + 0.02), (w, 2.75, zb + 0.02), (-w, 2.75, zb + 0.02)); box('metal_l', (-w, 0.10, zb), (w, 0.92, zb + 0.70)); box('black', (-w, 0.03, zb), (w, 0.10, zb + 0.62)); s.stop(-w, w, zb, zb + 0.7, 1.0)
        for i in range(round(w * 2 / 0.6)): x = -w + 0.05 + i * 0.6; box('metal_d', (x, 0.16, zb + 0.70), (x + 0.50, 0.86, zb + 0.712)); box('metal_l', (x + 0.10, 0.76, zb + 0.712), (x + 0.40, 0.785, zb + 0.735))
        n = max(3, round(w * 2 / 1.1))
        for i in range(n):
            x = -w + (i + 0.5) * 2 * w / n; hoop('neon_a' if i % 3 else 'neon_c', (x, 0.945, zb + 0.36), 0.13, 0.018, (1, 0, 0), (0, 0, -1), 12)
            if i % 2 == 0: turned('metal_l', x, 0.97, zb + 0.36, ((0.20, 0.0), (0.21, 0.02), (0.21, 0.36), (0.225, 0.37), (0.20, 0.38)), 16); cyl('broth', (x, 1.30, zb + 0.36), (x, 1.31, zb + 0.36), 0.20, 16); rod('metal_l', (x + 0.05, 1.28, zb + 0.40), (x + 0.24, 1.62, zb + 0.52), 0.010)
            else: turned('black', x, 0.97, zb + 0.36, ((0.07, 0.0), (0.15, 0.03), (0.235, 0.13), (0.225, 0.13), (0.14, 0.05)), 16); rod('walnut', (x, 1.08, zb + 0.58), (x + 0.02, 1.16, zb + 0.86), 0.014); [ball(('leaf', 'pod_o', 'noodle')[j % 3], x + 0.09 * math.cos(j * 2.4), 1.05, zb + 0.36 + 0.09 * math.sin(j * 2.4), 0.022, 5) for j in range(7)]
        a, b = (-w * 0.8, w * 0.8); poly('metal_l', [(a, 2.12, zb + 0.75), (b, 2.12, zb + 0.75), (b, 2.42, zb + 0.45), (a, 2.42, zb + 0.45)], (0, 0.7, 0.7)); box('metal_l', (a, 2.04, zb + 0.02), (b, 2.12, zb + 0.75)); box('led', (a + 0.1, 2.03, zb + 0.3), (b - 0.1, 2.04, zb + 0.36))
        s.rows(-w, w, (1.72,), zb + 0.02, zb + 0.24, 'metal_l', 9)
        for i in range(int(w * 2 / 0.27)):
            x = -w + 0.16 + 0.27 * i
            if R.random() < 0.8: [bowl(('white', 'black', 'sofa_r', 'btl_b')[(i // 3) % 4], x, 1.72 + 0.035 * j, zb + 0.13, 0.10, 8) for j in range(1 + int(R.random() * 3))]
            else: bottle(x, 1.72, zb + 0.13, i + s.b)
        m = max(1, int(w * 2 / 2.0)); mw = min(2.1, 2 * w / m - 0.1)
        for i in range(m):                                # (every second one: what is on it, large)
            x = (i - (m - 1) / 2) * (mw + 0.1); q = mw * 0.5625
            if i % 2 == 0: framed('mall_l', x, 2.92, mw, q, zb + 0.10, mall(MA.MENU[0]))
            else: [framed('cells_l', x + e * (mw - q) / 2, 2.92, q - 0.02, q, zb + 0.10, cell(20 if e < 0 else 23)) for e in (-1, 1)]
        # the bar: battens, a stone top, light under its edge; places laid; stools; cloths and lanterns over it
        z = -2.25; w = s.hw(z) - 0.75; box('walnut', (-w, 0.03, z - 0.30), (w, 1.02, z + 0.22)); box('floor_d', (-w - 0.05, 1.02, z - 0.36), (w + 0.05, 1.08, z + 0.40)); box('led', (-w + 0.05, 0.985, z + 0.225), (w - 0.05, 1.01, z + 0.245)); s.stop(-w, w, z - 0.3, z + 0.3, 1.08)
        for i in range(round(w * 2 / 0.09)): x = -w + 0.045 + i * 0.09; box('walnut' if i % 2 else 'fin_d', (x - 0.022, 0.06, z + 0.22), (x + 0.022, 0.96, z + 0.245), skip='zyY')
        n = max(3, int(w * 2 / 0.78))
        for i in range(n):
            x = -w + (i + 0.5) * 2 * w / n; stool(x, z + 0.78)
            if (i + s.b) % 4 != 3:
                g = ('black', 'white', 'sofa_r')[(i + s.b) % 3]; bowl(g, x, 1.08, z + 0.12, 0.115); cyl('broth', (x, 1.150, z + 0.12), (x, 1.156, z + 0.12), 0.103, 14)
                for j in range(4): t = j * 1.6; hoop('noodle', (x - 0.02 + 0.03 * math.cos(t), 1.160, z + 0.12 + 0.03 * math.sin(t)), 0.034 + 0.009 * j, 0.009, (1, 0, 0), (0, 0.10, -1), 7)
                turned('white', x + 0.05, 1.157, z + 0.15, ((0.030, 0.0), (0.028, 0.012), (0.01, 0.018)), 8); ball('petal_y', x + 0.05, 1.170, z + 0.15, 0.013, 6); [cyl('leaf', (x - 0.05 + 0.02 * j, 1.160, z + 0.17), (x - 0.05 + 0.02 * j, 1.168, z + 0.17), 0.008, 5) for j in range(4)]
                for q in (0, 0.014): rod('walnut', (x - 0.09, 1.182, z + 0.04 + q), (x + 0.13, 1.190, z + 0.10 + q), 0.0035, 4)
            glass_(x + 0.20, 1.08, z + 0.05)
            if i % 2: turned('sofa_r', x + 0.36, 1.08, z - 0.08, ((0.032, 0.0), (0.034, 0.10), (0.030, 0.10)), 8); [rod('walnut', (x + 0.36, 1.10, z - 0.08), (x + 0.36 + 0.03 * math.cos(j), 1.31, z - 0.08 + 0.03 * math.sin(j)), 0.003, 3) for j in range(7)]; turned('btl_k', x + 0.45, 1.08, z - 0.10, ((0.026, 0.0), (0.026, 0.09), (0.01, 0.12), (0.01, 0.14)), 7)
        rod('walnut', (-w, 3.02, z + 0.55), (w, 3.02, z + 0.55), 0.022); m = max(4, round(w * 2 / 0.62))
        for i in range(m):
            x = -w + (i + 0.5) * 2 * w / m; e = w / m - 0.02; cloth('cloth_i' if s.b % 2 else 'sofa_r', [(x - e, 2.42, z + 0.55), (x + e, 2.42, z + 0.55), (x + e, 3.02, z + 0.55), (x - e, 3.02, z + 0.55)], (0, 0, 1)); cyl('petal_w', (x, 2.72, z + 0.552), (x, 2.72, z + 0.556), 0.15, 16)
            for q in (-0.55, 0.55): rod('black', (x + e * q, H, z + 0.55), (x + e * q, 3.02, z + 0.55), 0.006, 4)
        for i in range(m + 1): lantern('lantern_r' if i % 3 else 'lantern_w', -w + i * 2 * w / m, 4.02 - 0.14 * (i % 2), z + 1.05, 0.95 + 0.2 * (i % 2))
        # the cook: two arms on a rail over the fires
        box('metal_d', (-w, 2.66, zb + 1.10), (w, 2.76, zb + 1.22)); box('neon_c', (-w, 2.655, zb + 1.15), (w, 2.66, zb + 1.17))
        for x, u in ((-0.9, 0.25), (0.75, -0.35)):
            box('shell_w', (x - 0.13, 2.50, zb + 1.03), (x + 0.13, 2.70, zb + 1.29)); robot_arm((x, 2.48, zb + 1.16), (x + u, 2.05, zb + 1.22), (x + 0.6 * u, 1.66, zb + 0.72)); rod('metal_l', (x + 0.6 * u, 1.62, zb + 0.70), (x + 0.5 * u, 1.36, zb + 0.44), 0.009)
        for q in (-1, 1):
            with s.wall(q): framed('art_l', 0.15 * q, 1.30, 1.05, 1.575, 0.0, art((s.b + (q > 0) * 2) % 8), 'walnut'); [bunch(-1.6 * q, 0.03, 0.28, R, 'leaf', 5, 0.7) for _ in range(1)]

    def screens(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.12
        framed('mall_l', 0.0, 1.85, 3.0, 1.6875, zb + 0.06, mall(MA.SCREEN[1]), 'black', 0.04, 0.07); hoop('neon_c', (0, 2.69, zb + 0.05), 2.0, 0.035, m=36)
        for q in (-1, 1):                                 # smaller ones at both sides, playing
            m = max(0, int((w - 1.6) / 1.12))
            for i in range(m):
                for r in range(3):
                    x = q * (1.72 + (i + 0.5) * 1.12); y = 1.28 + r * 0.92; box('black', (x - 0.52, y, zb + 0.02), (x + 0.52, y + 0.80, zb + 0.09), skip='z'); media(('screen_flow', 'screen_lines', 'screen_koi')[(i + r + s.b) % 3], (x - 0.49, y + 0.03, zb + 0.095), (x + 0.49, y + 0.03, zb + 0.095), (x + 0.49, y + 0.77, zb + 0.095), (x - 0.49, y + 0.77, zb + 0.095), (i * 3 + r + s.b) % 5, 26.0, 19.0)
        box('white', (-w, 0.45, zb), (w, 0.95, zb + 0.42)); s.stop(-w, w, zb, zb + 0.45, 1.0); box('neon_c', (-w, 0.42, zb + 0.30), (w, 0.44, zb + 0.34))
        for i in range(max(4, round(w * 2 / 0.62))):      # loudspeakers, amplifiers on the low case
            x = -w + 0.32 + i * 0.62
            if x > w - 0.25: break
            if i % 3 == 1: box('metal_l', (x - 0.23, 0.95, zb + 0.06), (x + 0.23, 1.08, zb + 0.38)); [disc('black', (x - 0.14 + 0.10 * j, 1.015, zb + 0.386), (0, 0, 1), 0.028, 10) for j in range(3)]; box('neon_c', (x + 0.12, 1.00, zb + 0.38), (x + 0.20, 1.03, zb + 0.383))
            else:
                h = 0.27 if i % 3 else 0.33; box(('black', 'walnut', 'white')[(i // 2) % 3], (x - 0.12, 0.95, zb + 0.08), (x + 0.12, 0.95 + h, zb + 0.34))
                for y, r in ((0.095, 0.078), (0.095 + 0.62 * h, 0.040)): turned_front('metal_d', x, 0.95 + y, zb + 0.342, r); turned_front('black', x, 0.95 + y, zb + 0.352, r * 0.72); turned_front('metal_l', x, 0.95 + y, zb + 0.360, r * 0.25)
        # two tables: telephones and tablets that stand up a little, headphones on their stands
        for z, d in ((-1.70, 0.36), (-3.15, 0.36)):
            w = s.hw(z) - 1.05
            box('white', (-w, 0.86, z - d), (w, 0.92, z + d)); box('neon_c', (-w + 0.02, 0.845, z + d - 0.03), (w - 0.02, 0.86, z + d - 0.01)); [box('metal_l', (x - 0.03, 0.03, z - 0.28), (x + 0.03, 0.86, z + 0.28)) for x in (-w + 0.2, w - 0.2)]; s.stop(-w, w, z - d, z + d, 0.92)
            n = int(w * 2 / 0.31)
            for i in range(n):
                x = -w + (i + 0.5) * 2 * w / n; t = (i + int(z)) % 4
                if t == 3: headphones(x, 0.92, z - 0.02, ('shell_w', 'sofa_r', 'black', 'pod_t')[(i // 4 + s.b) % 4]); continue
                a, h = ((0.045, 0.16), (0.11, 0.15), (0.045, 0.16))[t]; y = 0.955; q = 0.45      # (it leans back)
                for g, e, o in (('black', 0.006, -0.003), ('mall_l', 0.0, 0.0)): r = mall(MA.DEVICE[(i * 3 + s.b) % 4]); quv(g, (x - a - e, y - e, z + 0.10 + o), (x + a + e, y - e, z + 0.10 + o), (x + a + e, y + (h + e) * 0.87, z + 0.10 + o - h * q), (x - a - e, y + (h + e) * 0.87, z + 0.10 + o - h * q), r[0], r[2], r[3], r[1])
                box('metal_l', (x - 0.025, 0.92, z - 0.05), (x + 0.025, 1.00, z + 0.02)); box('white', (x - 0.04, 0.92, z + 0.20), (x + 0.04, 0.925, z + 0.27))
        for i, x in enumerate((-1.6, 0.2, 1.9)): drone(x, 3.05 + 0.22 * (i % 2), -1.5 - 0.5 * i, ('shell_w', 'black', 'pod_o')[i], ('m', 'c', 'g')[i])
        for q in (-1, 1):
            with s.wall(q):
                s.rows(-1.9, 1.9, (0.5, 1.05, 1.6, 2.15, 2.7), 0.0, 0.32, 'metal_d', 1.27)
                for r in range(4):
                    x = -1.8
                    while x < 1.65:
                        a = 0.16 + 0.16 * R.random(); h = 0.14 + 0.28 * R.random(); k = int(R.random() * 8); wrapped('mall', (x, 0.5 + 0.55 * r, 0.05), (min(x + a, 1.85), 0.5 + 0.55 * r + h, 0.27), mall(MA.DEVICE[k] if R.random() < 0.4 else MA.SCREEN[1] if R.random() < 0.3 else MA.COVER[k + 8])); x += a + (0.02 if R.random() < 0.7 else 0.14)

    def clothes(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.12
        slats(-w, w, zb + 0.015, 0.13, H); framed('mall_l', 0.0, 1.05, 1.55, 2.33, zb + 0.03, mall(MA.POSTER[0]), 'metal_b', 0.03)
        for q in (-1, 1):                                 # rails before the wall, a board of bags and shoes over them
            a, b = sorted((q * 1.05, q * (w - 0.1)))
            if b - a > 0.8:
                for y in (1.02, 1.98): s.rack(a, b, y, zb + 0.32)
                box('walnut', (a, 2.30, zb), (b, 2.34, zb + 0.34)); box('led', (a, 2.285, zb + 0.28), (b, 2.30, zb + 0.30)); x = a + 0.18
                while x < b - 0.15: (bag if R.random() < 0.55 else hat)(x, 2.34, zb + 0.17, BRIGHT[int(R.random() * 7)]); x += 0.36
        for q in (-1, 1):
            with s.wall(q):
                s.rack(-1.9, 0.1, 1.55, 0.30); s.stop(-1.9, 0.1, 0.02, 0.5, 1.5)
                if q > 0: box('metal_b', (0.55, 0.12, 0.0), (1.45, 2.30, 0.05)); box('mirror', (0.60, 0.17, 0.05), (1.40, 2.25, 0.055), skip='z'); hoop('neon_w', (1.0, 3.0, 0.04), 0.42, 0.035, m=28)
                else:
                    s.rows(0.45, 1.75, (0.40, 0.78, 1.16, 1.54, 1.92), 0.0, 0.30, 'walnut', 1.3); hoop('neon_m', (1.0, 3.0, 0.04), 0.42, 0.035, m=28)
                    for r in range(4): [shoe(0.62 + 0.24 * i + (0.09 if k else 0), 0.40 + 0.38 * r, 0.17, BRIGHT[(i * 3 + r) % 8]) for i in range(5) for k in (0, 1)]
        z = -2.75; box('walnut', (-0.95, 0.76, z - 0.42), (0.95, 0.82, z + 0.42)); [box('metal_b', (x - 0.02, 0.03, z - 0.38), (x + 0.02, 0.76, z + 0.38)) for x in (-0.85, 0.85)]; s.stop(-0.95, 0.95, z - 0.4, z + 0.4, 0.85)
        for i in range(5):                                # folded shirts
            for j in (0, 1):
                k = int(R.random() * 16)
                for t in range(3 + int(R.random() * 4)): e = 0.008 * R.random(); wrapped('mall', (-0.88 + 0.36 * i + e, 0.82 + 0.035 * t, z - 0.36 + 0.38 * j), (-0.60 + 0.36 * i + e, 0.852 + 0.035 * t, z - 0.04 + 0.38 * j), mall(MA.PRINT[(k + t // 3) % 16]))
        x = s.hw(-0.7) - 0.45
        for i, (a, g, l, h) in enumerate(((-x, 'sofa', 'cloth_i', 0.55), (-x + 0.85, 'sofa_r', 'black', 0.12), (x, 'pod_t', 'sofa', 0.62), (x - 0.85, 'black', 'rug', 0.16))):
            if abs(a) > 1.45: g, l = (g, l) if s.b % 3 else (('rug', 'cloth_i', 'sofa_r', 'pod_o')[i], ('sofa', 'black', 'cloth_i', 'sofa')[i]); figure(a, -0.72, g, l, h, i % 3); solid((a - 0.2, 0, -0.92), (a + 0.2, 1.8, -0.52))

    def rack(s, a, b, y, z):
        """A rail of coats and shirts, side on."""
        R = s.R; rod('metal_b', (a, y, z), (b, y, z), 0.014)
        for x in (a + 0.03, b - 0.03): rod('metal_b', (x, y, z), (x, y, z - 0.30), 0.010, 5)
        x = a + 0.08; k = int(R.random() * 16); g = BRIGHT[int(R.random() * 7)]; h = 0.75
        while x < b - 0.08:
            if R.random() < 0.22: k = int(R.random() * 16); g = BRIGHT[int(R.random() * 7)]; h = 0.60 + 0.28 * R.random()
            t = 0.028 + 0.016 * R.random(); hh = min(h, y - 0.12); q = (0.23, 0.25, 0.27); rod('metal_l', (x, y + 0.012, z), (x, y - 0.05, z), 0.004, 4)
            for u, n in ((-t / 2, -1), (t / 2, 1)):       # the two sides: sloping shoulders, wider at the hem; the front edge
                P = [(x + u, y - 0.055, z - 0.05), (x + u, y - 0.055, z + 0.05), (x + u, y - 0.14, z + q[0]), (x + u, y - hh, z + q[2]), (x + u, y - hh, z - q[2]), (x + u, y - 0.14, z - q[0])]
                poly(g, P, (n, 0, 0))
            r = mall(MA.PRINT[k]); quv('mall', (x - t / 2, y - hh, z + q[2]), (x + t / 2, y - hh, z + q[2]), (x + t / 2, y - 0.14, z + q[0]), (x - t / 2, y - 0.14, z + q[0]), r[0], r[0] + 0.012, r[3], r[1]); poly(g, [(x - t / 2, y - 0.14, z + q[0]), (x + t / 2, y - 0.14, z + q[0]), (x + t / 2, y - 0.055, z + 0.05), (x - t / 2, y - 0.055, z + 0.05)], (0, 1, 0.5))
            x += t + 0.018 + 0.05 * (R.random() < 0.15)

    def games(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.15; n = max(4, int(w * 2 / 0.86)); G = (9, 10, 11, 13, 14, 16)
        for i in range(n): cabinet(-w + (i + 0.5) * 2 * w / n, zb + 0.52, G[(i + s.b) % 6], ('pod_o', 'black', 'pod_t', 'sofa_r', 'shell_v')[(i * 2 + s.b) % 5], 'cmvag'[(i * 3 + s.b) % 5]); stool(-w + (i + 0.5) * 2 * w / n, zb + 1.45, ('sofa_r', 'black')[i % 2], 0.60) if i % 2 else None
        s.stop(-w, w, zb, zb + 1.05, 1.9)
        for i, c in enumerate((17, 10, 16) if w > 3.4 else (17, 9)): m = 3 if w > 3.4 else 2; framed('cells_l', (i - (m - 1) / 2) * 1.95, 2.42, 1.55, 1.55, zb + 0.05, cell(c), 'black', 0.06); hoop('neon_' + 'mcv'[i], ((i - (m - 1) / 2) * 1.95, 3.195, zb + 0.03), 1.22, 0.03, m=32)
        # the machine with the claw, and a table with a game under glass
        x = s.hw(-1.0) - 0.62; claw(x, -1.05, 'sofa_r' if s.b % 2 else 'pod_t', R); solid((x - 0.4, 0, -1.45), (x + 0.4, 2, -0.65)); x = -x
        for z in (-0.95, -1.95):                          # pinball, seen from its foot
            tilt = lambda u, v, h=0.0: (x + u, 0.86 + 0.13 * (v + 0.62) / 1.24 + h, z - v)
            g = ('black', 'shell_v')[z < -1.5]; r = cell(17)
            for u in (-0.31, 0.29): poly(g, [tilt(u, -0.62, -0.20), tilt(u, 0.62, -0.26), tilt(u, 0.62, 0.05), tilt(u, -0.62, 0.05)], (1 if u > 0 else -1, 0, 0)); poly(g, [tilt(u + 0.02, -0.62, -0.20), tilt(u + 0.02, 0.62, -0.26), tilt(u + 0.02, 0.62, 0.05), tilt(u + 0.02, -0.62, 0.05)], (-1 if u > 0 else 1, 0, 0)); poly('metal_l', [tilt(u, -0.62, 0.052), tilt(u + 0.02, -0.62, 0.052), tilt(u + 0.02, 0.62, 0.052), tilt(u, 0.62, 0.052)], (0, 1, 0))
            poly(g, [tilt(-0.31, -0.62, -0.20), tilt(0.31, -0.62, -0.20), tilt(0.31, -0.62, 0.05), tilt(-0.31, -0.62, 0.05)], (0, 0, 1)); quv('cells_l', tilt(-0.29, -0.61), tilt(0.29, -0.61), tilt(0.29, 0.61), tilt(-0.29, 0.61), r[0], r[2], r[3], r[1])
            box(g, (x - 0.33, 1.02, z - 0.74), (x + 0.33, 1.80, z - 0.60)); face('cells_l', x - 0.29, x + 0.29, 1.16, 1.74, z - 0.594, cell(9 if z < -1.5 else 4)); [rod('metal_l', (x + u, 0.03, z + v), (x + u, 0.72, z + v), 0.022) for u in (-0.28, 0.28) for v in (-0.55, 0.55)]; solid((x - 0.3, 0, z - 0.6), (x + 0.3, 1.1, z + 0.6))
        for i in range(7):                                # lines of light over the ceiling, this way and that
            a, b = -s.hw(-2) + 0.3, s.hw(-2) - 0.3; x0, x1 = a + (b - a) * i / 7, a + (b - a) * (i + 1) / 7; z0, z1 = (-0.7, -3.9) if i % 2 else (-3.9, -0.7); beam('neon_' + 'cmv'[i % 3], (x0, H - 0.13, z0), (x1, H - 0.13, z1), (0, -1, 0), 0.045, 0.03)
        for q in (-1, 1):
            with s.wall(q): [framed('cells', 1.62 * q - q * 1.35 * i - q * 1.3, 1.35 + 0.0 * i, 1.1, 1.1, 0.0, cell((s.b + i * 2 + (q > 0) * 3) % 9), 'neon_v' if i % 2 else 'neon_c', 0.03) for i in range(2)]

    def bookshop(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.10; Y = [0.14 + 0.375 * i for i in range(10)]
        s.rows(-w, w, Y, zb, zb + 0.32, 'walnut', 1.0); m = max(1, round(w * 2 / 1.0)); s.stop(-w, w, zb, zb + 0.34, 2.0)
        for r in range(9):
            for i in range(m): x = -w + 2 * w * i / m; s.books(x + 0.03, x + 2 * w / m - 0.03, Y[r], 0.33, zb + 0.06, zb + 0.29)
        for y in (0.14 + 0.375 * 5 - 0.045, 3.50): box('led', (-w, y, zb + 0.325), (w, y + 0.012, zb + 0.335))
        rod('metal_b', (-w, 2.62, zb + 0.38), (w, 2.62, zb + 0.38), 0.016)      # (the ladder and its rail)
        for u in (-0.22, 0.22): rod('metal_b', (w * 0.45 + u, 0.05, zb + 0.95), (w * 0.45 + u, 2.75, zb + 0.40), 0.018)
        for i in range(8): y = 0.32 + 0.30 * i; q = zb + 0.95 - 0.55 * (y - 0.05) / 2.7; rod('walnut', (w * 0.45 - 0.22, y, q), (w * 0.45 + 0.22, y, q), 0.016)
        for q in (-1, 1):
            with s.wall(q):
                if q > 0:                                 # books on the one side, records on the other: sleeves on the wall, bins below
                    s.rows(-2.0, 0.6, Y[:8], 0.0, 0.30, 'walnut', 1.3); [s.books(-1.97 + 1.3 * i, -0.73 + 1.3 * i, Y[r], 0.33, 0.04, 0.27) for r in range(7) for i in (0, 1)]; s.stop(-2.0, 0.6, 0.02, 0.32, 2)
                else:
                    for i in range(5):
                        for r in range(3): k = (i * 3 + r + s.b) % 13; x = -0.55 + 0.52 * i; g, c = ('cells', cell((3, 5, 4, 8, 0, 7)[k % 6])) if k < 7 else ('art', art(k % 8)) if k < 11 else ('mall', mall(MA.COVER[k])); c = c if g != 'art' else (c[0], c[1] + 0.05, c[2], c[1] + 0.30); framed(g, x, 1.40 + 0.56 * r, 0.42, 0.42, 0.0, c, 'black', 0.012, 0.03)
                    box('walnut', (-0.85, 0.46, 0.0), (1.85, 0.90, 0.62), skip='Y'); [box('metal_b', (x - 0.02, 0.03, 0.05), (x + 0.02, 0.46, 0.55)) for x in (-0.75, 1.75)]; s.stop(-0.85, 1.85, 0.0, 0.6, 0.95)
                    for i in range(6):
                        for j in range(9): x = -0.62 + 0.44 * i; k = (i * 5 + j * 3) % 9; r = cell(k); z = 0.06 + 0.058 * j; quv('cells', (x - 0.155, 0.62, z), (x + 0.155, 0.62, z), (x + 0.155, 0.93, z - 0.05), (x - 0.155, 0.93, z - 0.05), r[0], r[2], r[3], r[1])
        z = -2.55; box('walnut', (-1.25, 0.72, z - 0.48), (1.25, 0.78, z + 0.48)); box('walnut', (-0.9, 0.03, z - 0.30), (0.9, 0.72, z + 0.30)); s.stop(-1.2, 1.2, z - 0.45, z + 0.45, 0.8)
        for i in range(8):
            for j in range(3):
                k = int(R.random() * 16); x = -1.10 + 0.30 * i; y = 0.78
                for t in range(1 + int(R.random() * 5)): d = 0.022 + 0.02 * R.random(); e = 0.02 * R.random(); box('petal_w', (x + e, y + 0.003, z - 0.40 + 0.29 * j), (x + 0.158 + e, y + d - 0.003, z - 0.18 + 0.29 * j), skip='yY'); flat('mall', x + e - 0.003, x + 0.163 + e, z - 0.402 + 0.29 * j, z - 0.176 + 0.29 * j, y + d, mall(MA.COVER[(k + t) % 16])); y += d
        x = -s.hw(-0.9) + 0.75; armchair(x, -0.95, 'rug'); solid((x - 0.35, 0, -1.3), (x + 0.35, 0.8, -0.6)); x += 0.62; rod('metal_b', (x, 0.03, -1.3), (x, 1.55, -1.3), 0.014); turned('lantern_w', x, 1.48, -1.3, ((0.17, 0.0), (0.10, 0.24)), 14); cyl('metal_b', (x, 0.03, -1.3), (x, 0.05, -1.3), 0.14, 12)
        for i in range(3): x = -0.8 + 0.8 * i; rod('black', (x, H, z), (x, 2.45, z), 0.006, 4); turned('metal_b', x, 2.20, z, ((0.20, 0.0), (0.19, 0.06), (0.05, 0.22), (0.03, 0.26)), 14); ball('glow_in', x, 2.235, z, 0.05, 8)

    def flowers(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.10
        for i in range(int(w * 70)):                      # the wall that grows, a flower of light on it
            x, y = (R.random() * 2 - 1) * (w - 0.2), 0.9 + 3.3 * R.random(); a, l, q = R.random() * TAU, 0.09 + 0.13 * R.random(), 0.02 + 0.07 * R.random()
            for j in range(3): t = a + 2.1 * j; d = (math.cos(t), math.sin(t), 0.0); n = (-d[1] * 0.3, d[0] * 0.3, 0.0); c = (x, y, zb + 0.02); poly('leaf' if (i + j) % 3 else 'moss', [c, add(add(c, mul(d, 0.55 * l)), add(mul(n, l), (0, 0, q))), add(add(c, mul(d, l)), (0, 0, q * 0.5)), add(add(c, mul(d, 0.55 * l)), add(mul(n, -l), (0, 0, q)))], (0, 0, 1))
            if i % 13 == 0: flower(x, y, zb + 0.05 + q, PETALS[(i // 13) % 7], 0.05 + 0.02 * R.random(), R)
        for i in range(6): a = TAU * i / 6; hoop('neon_m', (0.42 * math.cos(a), 2.85 + 0.42 * math.sin(a), zb + 0.24), 0.30, 0.030, m=16)
        hoop('neon_a', (0, 2.85, zb + 0.24), 0.17, 0.035, m=14)
        for r in range(3):                                # steps of tins full of flowers
            z = zb + 1.35 - 0.45 * r; y = 0.22 + 0.36 * r; u = s.hw(z) - 0.15; box('walnut', (-u, 0.03, z - 0.22), (u, y, z + 0.22), skip='yz'); n = int(u * 2 / 0.40)
            for i in range(n): bunch(-u + (i + 0.5) * 2 * u / n, y, z, R, None, 7 if (i + r) % 2 else 9, 0.34 + 0.12 * R.random(), 0.050 + 0.02 * R.random())
        s.stop(-s.hw(zb + 0.6) + 0.15, s.hw(zb + 0.6) - 0.15, zb, zb + 1.55, 1.1)
        for q in (-1, 1):                                 # tall tins by the door, a table where they are bound
            for i in range(3): x = q * (s.hw(-0.7) - 0.35 - 0.42 * i); turned('metal_d', x, 0.03, -0.75 - 0.15 * (i % 2), ((0.12, 0.0), (0.17, 0.48), (0.155, 0.48)), 12); bunch(x, 0.32, -0.75 - 0.15 * (i % 2), R, PETALS[(i * 2 + s.b + (q > 0)) % 7], 11, 0.55, 0.075)
            solid((q * (s.hw(-0.7) - 0.1), 0, -1.0), (q * (s.hw(-0.7) - 1.35), 0.8, -0.6))
            with s.wall(q): s.rows(-1.5, 1.3, (1.35, 2.0), 0.0, 0.26, 'walnut', 2.8); [(turned('pot', -1.3 + 0.36 * i, 1.35 + 0.65 * r, 0.13, ((0.055, 0.0), (0.085, 0.14), (0.075, 0.14)), 9), green(-1.3 + 0.36 * i, 1.47 + 0.65 * r, 0.13, R, 7), [vine(-1.3 + 0.36 * i + 0.05 * e, 1.49 + 0.65 * r, 0.20, 0.22 + 0.33 * R.random(), R) for e in (-1, 0, 1)] if (i + r) % 2 else None) for r in (0, 1) for i in range(8)]
        x = s.hw(-2.2) - 1.0; box('walnut', (x - 0.65, 0.84, -2.50), (x + 0.65, 0.90, -1.95)); [box('walnut', (x + a - 0.03, 0.03, -2.45), (x + a + 0.03, 0.84, -2.0)) for a in (-0.55, 0.55)]; s.stop(x - 0.6, x + 0.6, -2.5, -1.95, 0.9)
        for i, g in enumerate(('sofa', 'petal_p', 'rug')): cyl(g, (x - 0.5, 0.96 + 0.0 * i, -2.42 + 0.13 * i), (x + 0.05, 0.96, -2.42 + 0.13 * i), 0.055, 10)
        for i in range(5): a = -0.4 + 0.2 * i; rod('leaf', (x + 0.15, 0.92, -2.1 + 0.03 * i), (x + 0.45, 0.94, -2.15 + 0.03 * i), 0.006, 4); flower(x + 0.50, 0.96, -2.15 + 0.05 * i, 'sofa_r', 0.05, R)
        for i in range(6):                                # green that hangs from the ceiling in balls of moss
            x = -s.hw(-2) + 0.7 + i * (2 * s.hw(-2) - 1.4) / 5; z = -1.2 - 0.9 * (i % 3); y = 3.25 + 0.35 * (i % 2); rod('black', (x, H, z), (x, y, z), 0.004, 3); ball('moss', x, y - 0.10, z, 0.13, 9); green(x, y, z, R, 9); [vine(x + 0.10 * math.sin(a), y - 0.08, z + 0.10 * math.cos(a), 0.35 + 0.55 * R.random(), R, (math.sin(a), math.cos(a))) for a in (TAU * j / 9 for j in range(9))]

    def gallery(s):
        R, zb = s.R, s.zb; w = s.hw(zb); k0 = s.b * 3 + (s.side > 0)
        def hang(cx, y, a, h, r, z): framed('art_l', cx, y, a, h, z, r, 'black', 0.035, 0.05); box('metal_b', (cx - a * 0.3, y + h + 0.13, z + 0.16), (cx + a * 0.3, y + h + 0.16, z + 0.20)); [rod('metal_b', (cx + e * a, y + h + 0.05, z + 0.02), (cx + e * a, y + h + 0.15, z + 0.17), 0.007, 4) for e in (-0.2, 0.2)]; box('glow_in', (cx - a * 0.29, y + h + 0.124, z + 0.165), (cx + a * 0.29, y + h + 0.13, z + 0.195)); box('white', (cx + a / 2 + 0.12, y + 0.25, z), (cx + a / 2 + 0.26, y + 0.34, z + 0.008))
        n = 3 if w > 3.1 else 2 if w > 2.0 else 1
        for i in range(n): hang((i - (n - 1) / 2) * min(2.35, 2 * w / n), 0.95, 1.60, 2.40, art((k0 + i * 3) % 8), zb)
        for q in (-1, 1):
            with s.wall(q): hang(-0.55 * q, 1.15, 2.7, 1.35 * 1.0, art(8 + (q > 0)), 0.0)
        # what stands in the middle: rings of light one through the other, or a figure of folded steel
        z = -2.55; cyl('white', (0, 0.03, z), (0, 0.42, z), 0.62, 32); cyl('black', (0, 0.03, z), (0, 0.06, z), 0.66, 32); s.stop(-0.5, 0.5, z - 0.5, z + 0.5, 2.0)
        if s.b % 2:
            for i in range(5): e = TAU * i / 10; r = 0.86 - 0.05 * i; hoop(('neon_c', 'neon_m', 'neon_v', 'neon_a', 'neon_w')[i], (0, 1.40, z), r, 0.035, (math.cos(e), 0.18, math.sin(e)), (0, 1, 0), 40)
        else:
            P = [(0.42 * math.sin(i * 0.33) * (1.0 - i / 60), 0.42 + 0.052 * i, z + 0.42 * math.cos(i * 0.33) * (1.0 - i / 60)) for i in range(39)]; O = [norm((math.sin(i * 0.33 + 0.5), 0.4 * math.sin(i * 0.2), math.cos(i * 0.33 + 0.5))) for i in range(39)]; ribbon('mirror', P, O, 0.34, 0.02); ribbon('neon_a', [add(p, (0, 0.18, 0)) for p in P], O, 0.016, 0.03)
        x = s.hw(-1.1) - 0.95
        for a in (-x, x): box('walnut', (a - 0.60, 0.40, -1.42), (a + 0.60, 0.46, -0.98)); [box('black', (a + e - 0.02, 0.03, -1.38), (a + e + 0.02, 0.40, -1.02)) for e in (-0.5, 0.5)]; s.stop(a - 0.6, a + 0.6, -1.42, -0.98, 0.46)

    def bar_(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.12; Y = (1.22, 1.68, 2.14, 2.60)
        box('walnut', (-w, 0.03, zb), (w, 0.95, zb + 0.50)); box('floor_d', (-w, 0.95, zb), (w, 0.99, zb + 0.52)); s.stop(-w, w, zb, zb + 0.5, 1.0)
        c = 0.85; framed('cells_l', 0.0, 1.35, 2 * c - 0.14, 2 * c - 0.14, zb + 0.06, cell(5 if s.side > 0 else 2), 'metal_b', 0.03); hoop('neon_m', (0, 2.13, zb + 0.05), 1.22, 0.035, m=36)
        for q in (-1, 1):
            a, b = sorted((q * 1.15, q * w)); quad('shelf_glow', (a, 1.15, zb + 0.02), (b, 1.15, zb + 0.02), (b, 3.0, zb + 0.02), (a, 3.0, zb + 0.02)); n = max(1, round((b - a) / 0.9))
            for y in Y: box('walnut', (a, y - 0.035, zb + 0.02), (b, y, zb + 0.30), skip='z')
            for i in range(n + 1): x = a + (b - a) * i / n; box('walnut', (x - 0.025, 1.0, zb + 0.02), (x + 0.025, 3.06, zb + 0.31), skip='z')
            box('walnut', (a, 3.02, zb + 0.02), (b, 3.08, zb + 0.33), skip='z')
            for r, y in enumerate(Y):
                x = a + 0.10
                while x < b - 0.06:
                    if abs((x - a) / (b - a) * n - round((x - a) / (b - a) * n)) * (b - a) / n > 0.055 and R.random() < 0.94: bottle(x, y, zb + 0.13 + 0.05 * (R.random() < 0.5), int(R.random() * 18), 0.95 + 0.2 * R.random())
                    x += 0.105 + 0.02 * R.random()
        for i in range(10): x = -w + 0.2 + i * (2 * w - 0.4) / 9; glass_(x, 0.99, zb + 0.30, 1.2); glass_(x + 0.09, 0.99, zb + 0.36, 1.2)
        z = -2.50; u = s.hw(z) - 0.70; box('wall_g', (-u, 0.03, z - 0.30), (u, 1.03, z + 0.18)); box('floor_d', (-u - 0.05, 1.03, z - 0.36), (u + 0.05, 1.09, z + 0.38)); box('neon_a', (-u, 0.985, z + 0.185), (u, 1.005, z + 0.20)); rod('metal_b', (-u, 0.22, z + 0.34), (u, 0.22, z + 0.34), 0.022); s.stop(-u, u, z - 0.3, z + 0.3, 1.1)
        for i in range(round(u * 2 / 0.55)): x = -u + (i + 0.5) * 0.55; box('metal_b', (x - 0.24, 0.16, z + 0.18), (x + 0.24, 0.92, z + 0.187)); box('wall_g', (x - 0.225, 0.175, z + 0.187), (x + 0.225, 0.905, z + 0.193))
        n = max(3, int(u * 2 / 0.8))
        for i in range(n):
            x = -u + (i + 0.5) * 2 * u / n; stool(x, z + 0.78, 'rug' if s.b % 2 else 'cloth_i', 0.74)
            if i % 3 != 1: turned('btl_c', x + 0.05, 1.09, z + 0.16, ((0.032, 0.0), (0.030, 0.008), (0.005, 0.014), (0.005, 0.09), (0.052, 0.145)), 10); cyl(('broth', 'btl_r', 'btl_b')[i % 3], (x + 0.05, 1.212, z + 0.16), (x + 0.05, 1.216, z + 0.16), 0.036, 10)
            rod('black', (x, H, z + 0.05), (x, 2.42, z + 0.05), 0.006, 4); turned('btl_o', x, 2.14, z + 0.05, ((0.075, 0.0), (0.107, 0.03), (0.126, 0.07), (0.128, 0.11), (0.115, 0.16), (0.088, 0.205), (0.055, 0.245), (0.030, 0.275), (0.022, 0.31)), 18); ball('glow_in', x, 2.155, z + 0.05, 0.045, 8)
        box('metal_b', (-0.40, 1.09, z - 0.16), (0.40, 1.14, z - 0.08)); [rod('metal_b', (x, 1.12, z - 0.12), (x, 1.44, z - 0.12), 0.022) for x in (-0.3, 0.3)]; rod('metal_b', (-0.40, 1.42, z - 0.12), (0.40, 1.42, z - 0.12), 0.030, 8); [(rod('metal_b', (x, 1.42, z - 0.12), (x, 1.33, z - 0.02), 0.010), rod(('sofa_r', 'black', 'petal_w')[i % 3], (x, 1.44, z - 0.12), (x, 1.62, z - 0.14), 0.016, 7)) for i, x in enumerate((-0.26, -0.09, 0.09, 0.26))]
        robot(0.95, -3.55, 'a', 0.03, 'black' if s.b % 2 else 'shell_w', 1); turned('metal_l', 1.28, 1.53, -3.26, ((0.030, 0.0), (0.042, 0.13), (0.036, 0.15), (0.018, 0.19), (0.0, 0.20)), 10)      # (who mixes)
        for q in (-1, 1):
            with s.wall(q): framed('art_l', -0.35 * q, 1.35, 1.10, 1.65, 0.0, art((s.b * 2 + (q > 0) * 5) % 8), 'metal_b'); box('rug', (0.55 if q > 0 else -2.05, 0.10, 0.02), (2.05 if q > 0 else -0.55, 0.46, 0.55)); box('rug', (0.55 if q > 0 else -2.05, 0.46, 0.02), (2.05 if q > 0 else -0.55, 1.02, 0.16)); s.stop(0.55 if q > 0 else -2.05, 2.05 if q > 0 else -0.55, 0.02, 0.55, 0.5)

    def tanks(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.10; n = max(2, round(w * 2 / 1.55)); a = 2 * w / n
        box('black', (-w, 0.03, zb), (w, 0.55, zb + 0.62)); s.stop(-w, w, zb, zb + 0.62, 2)
        for r in range(2):                                # water in two rows: a picture that swims behind, sand, stones and weed before it
            y0 = 0.62 + 1.62 * r; y1 = y0 + 1.38
            for i in range(n):
                x0, x1 = -w + a * i + 0.05, -w + a * (i + 1) - 0.05
                media('screen_koi', (x0, y0, zb + 0.10), (x1, y0, zb + 0.10), (x1, y1, zb + 0.10), (x0, y1, zb + 0.10), (i * 2 + r * 3 + s.b) % 11, 26.0 * (x1 - x0) / 1.45, 20.0)
                box('sofa', (x0, y0, zb + 0.10), (x1, y0 + 0.07, zb + 0.56), skip='zyxX'); box('neon_c', (x0 + 0.04, y1 - 0.03, zb + 0.30), (x1 - 0.04, y1 - 0.01, zb + 0.36))
                for j in range(5): x = x0 + 0.12 + (x1 - x0 - 0.24) * R.random(); z = zb + 0.20 + 0.28 * R.random(); ball(('pot', 'metal_d', 'soffit_d')[j % 3], x, y0 + 0.08, z, 0.05 + 0.06 * R.random(), 7, 0.7)
                for j in range(7):
                    x = x0 + 0.08 + (x1 - x0 - 0.16) * R.random(); z = zb + 0.18 + 0.30 * R.random(); h = 0.25 + 0.65 * R.random(); g = ('leaf', 'moss', 'weed')[j % 3]; q = 0.025 + 0.02 * R.random(); t = 0.08 * (R.random() - 0.5)
                    for k in range(3): y = y0 + 0.06 + h * k / 3; e0, e1 = t * math.sin(k * 1.4), t * math.sin((k + 1) * 1.4); poly(g, [(x + e0 - q * (1 - k / 4), y, z), (x + e0 + q * (1 - k / 4), y, z), (x + e1 + q * (0.75 - k / 4), y + h / 3, z), (x + e1 - q * (0.75 - k / 4), y + h / 3, z)], (0, 0, 1))
                for j in range(4): fish(x0 + 0.2 + (x1 - x0 - 0.4) * R.random(), y0 + 0.3 + 0.85 * R.random(), zb + 0.25 + 0.2 * R.random(), 0.07 + 0.05 * R.random(), ('pod_o', 'petal_w', 'petal_y', 'btl_b', 'sofa_r')[int(R.random() * 5)], R.random() < 0.5)
            for i in range(n + 1): x = -w + a * i; box('black', (x - 0.05, y0 - 0.07, zb), (x + 0.05, y1 + 0.10, zb + 0.62))
            for y in (y0 - 0.07, y1): box('black', (-w, y, zb), (w, y + (0.07 if y < y0 else 0.17), zb + 0.62))
        # a pillar of water in the middle
        z = -2.15; r = 0.52; m = 28
        for i in range(m):
            t0, t1 = TAU * i / m + math.pi, TAU * (i + 1) / m + math.pi; p = [(r * math.sin(t), y, z + r * math.cos(t)) for t, y in ((t0, 0.62), (t1, 0.62), (t1, 2.85), (t0, 2.85))]; quv('screen_koi', *p, 256.0 * (s.b % 7) + 52.0 * i / m, 256.0 * (s.b % 7) + 52.0 * (i + 1) / m, 0.0, 40.0)
        for y0, y1, e in ((0.03, 0.60, 0.10), (2.85, 3.05, 0.07)): cyl('black', (0, y0, z), (0, y1, z), r + e, 28); hoop('neon_c', (0, y1 if y1 < 1 else y0, z), r + 0.045, 0.025, (1, 0, 0), (0, 0, -1), 28)
        cyl('black', (0, 3.05, z), (0, H, z), 0.16, 12, caps=False); s.stop(-0.55, 0.55, z - 0.55, z + 0.55, 2.5, 0.4)
        for q in (-1, 1):                                 # jars and round bowls along the walls, each with its light
            with s.wall(q):
                s.rows(-1.7, 1.5, (0.80, 1.45, 2.10), 0.0, 0.34, 'metal_d', 3.2); s.stop(-1.7, 1.5, 0.02, 0.34, 2.1)
                for r_ in range(3):
                    for i in range(6):
                        x = -1.42 + 0.53 * i; y = 0.80 + 0.65 * r_; e = 0.13 + 0.02 * ((i + r_) % 3); cyl('neon_' + 'cvm'[(i + r_) % 3], (x, y, 0.17), (x, y + 0.012, 0.17), e * 0.75, 12); turned('pool_' + 'cvm'[(i + r_) % 3], x, y + 0.012, 0.17, ((e * 0.6, 0.0), (e * 0.93, e * 0.35), (e, e * 0.85), (e * 0.92, e * 1.32), (0.0, e * 1.33)), 14); hoop('btl_c', (x, y + e * 1.72, 0.17), e * 0.66, 0.012, (1, 0, 0), (0, 0, -1), 12); turned('tank', x, y + 0.012, 0.17, ((e * 0.93, e * 1.32), (e * 0.66, e * 1.72)), 12)
                        fish(x, y + e * 0.80, 0.17 + e * 1.04, 0.05, ('pod_o', 'sofa_r', 'petal_y')[i % 3], i % 2 == 0)

    def robots(s):
        R, zb = s.R, s.zb; w = s.hw(zb) - 0.12; n = max(3, round(w * 2 / 1.15)); a = 2 * w / n
        for i in range(n):                                # niches of light with heads and arms; below them cases
            x = -w + a * (i + 0.5); e = a / 2 - 0.07; t = 'mcv'[i % 3]; box('shell_w' if i % 2 else 'black', (x - e, 0.10, zb), (x + e, 1.05, zb + 0.48)); box('neon_' + t, (x - e, 1.05, zb + 0.44), (x + e, 1.07, zb + 0.47)); [box('metal_l', (x - 0.12, y, zb + 0.48), (x + 0.12, y + 0.02, zb + 0.505)) for y in (0.34, 0.64, 0.94)]
            for r, (y0, y1) in enumerate(((1.25, 2.20), (2.38, 3.60))):
                quad('shop_' + t, (x - e, y0, zb + 0.03), (x + e, y0, zb + 0.03), (x + e, y1, zb + 0.03), (x - e, y1, zb + 0.03)); [box('black', *q) for q in (((x - e - 0.05, y0 - 0.05, zb), (x - e, y1 + 0.05, zb + 0.40)), ((x + e, y0 - 0.05, zb), (x + e + 0.05, y1 + 0.05, zb + 0.40)), ((x - e, y0 - 0.05, zb), (x + e, y0, zb + 0.40)), ((x - e, y1, zb), (x + e, y1 + 0.05, zb + 0.40)))]
                if r == 0:
                    y = y0 + 0.12; g = ('shell_w', 'black', 'pod_o', 'metal_b')[(i + s.b) % 4]; cyl('metal_d', (x, y0, zb + 0.22), (x, y0 + 0.30, zb + 0.22), 0.07, 10, 0.045); ball(g, x, y + 0.40, zb + 0.22, 0.17, 14, 1.18); turned('btl_k', x, y + 0.30, zb + 0.255, ((0.13, 0.0), (0.158, 0.06), (0.158, 0.13), (0.125, 0.20)), 14); hoop('neon_' + 'gac'[i % 3], (x, y + 0.40, zb + 0.258), 0.163, 0.018, (1, 0, 0), (0, 0, 1), 9, 0.40, 0.30)
                    for k in (-1, 1): cyl('metal_d', (x + 0.15 * k, y + 0.40, zb + 0.22), (x + 0.20 * k, y + 0.40, zb + 0.22), 0.07, 10); rod('metal_l', (x + 0.19 * k, y + 0.40, zb + 0.20), (x + 0.24 * k, y + 0.68, zb + 0.14), 0.007, 5)
                else:
                    for k in (-1, 1): robot_arm((x + 0.20 * k, y1 - 0.14, zb + 0.2), (x + 0.16 * k, y1 - 0.50, zb + 0.16), (x + 0.20 * k, y1 - 0.86, zb + 0.28), 'shell_w' if i % 2 == 0 else 'pod_o', 'neon_c')
        s.stop(-w, w, zb, zb + 0.5, 2)
        x = s.hw(-1.0) - 0.75                             # two of them stand in the window, one waves; a dog of steel
        for q, (g, t) in zip((-1, 1), (('shell_w', 'c'), ('black', 'm'))): cyl('black', (q * x, 0.03, -0.95), (q * x, 0.22, -0.95), 0.50, 28); hoop('neon_' + t, (q * x, 0.225, -0.95), 0.44, 0.03, (1, 0, 0), (0, 0, -1), 28); robot(q * x, -0.95, t, 0.23, g, q > 0); solid((q * x - 0.3, 0, -1.25), (q * x + 0.3, 2, -0.65))
        dog(-x + 0.15, -2.35, 'pod_o', 'c'); solid((-x - 0.3, 0, -2.6), (-x + 0.6, 0.7, -2.1))
        x -= 0.25; z = -2.7; box('metal_l', (x - 0.8, 0.86, z - 0.40), (x + 0.8, 0.91, z + 0.40)); [box('black', (x + u - 0.04, 0.03, z - 0.35), (x + u + 0.04, 0.86, z + 0.35)) for u in (-0.7, 0.7)]; s.stop(x - 0.75, x + 0.75, z - 0.4, z + 0.4, 0.95)      # the bench: one half made, tools, a picture of it in the air
        turned('shell_w', x - 0.35, 0.93, z, ((0.09, 0.0), (0.155, 0.05), (0.215, 0.20), (0.205, 0.30), (0.10, 0.36), (0.05, 0.37)), 14, 1.0, 0.68); cyl('neon_m', (x - 0.35, 1.11, z + 0.125), (x - 0.35, 1.11, z + 0.150), 0.040, 14); robot_arm((x + 0.05, 0.96, z + 0.18), (x + 0.32, 0.96, z + 0.22), (x + 0.60, 0.97, z + 0.10), 'shell_w', 'neon_m')
        for i in range(7): u = x + 0.05 + 0.085 * i; rod('metal_l', (u, 0.92, z - 0.10), (u + 0.03, 0.92, z - 0.30), 0.008, 5); rod(('sofa_r', 'pod_o', 'black')[i % 3], (u + 0.03, 0.92, z - 0.30), (u + 0.04, 0.92, z - 0.37), 0.014, 6)
        rod('metal_d', (x + 0.7, 0.91, z - 0.3), (x + 0.6, 1.55, z - 0.3), 0.014); rod('metal_d', (x + 0.6, 1.55, z - 0.3), (x + 0.15, 1.70, z - 0.05), 0.014); cyl('metal_d', (x + 0.15, 1.72, z - 0.05), (x + 0.12, 1.66, z - 0.03), 0.07, 12, 0.10); cyl('glow_in', (x + 0.12, 1.662, z - 0.03), (x + 0.118, 1.655, z - 0.028), 0.085, 12)
        for q in (-1, 1):
            with s.wall(q):
                box('black', (-1.35 - 0.2 * q, 1.35, 0.0), (0.75 - 0.2 * q, 2.60, 0.06)); media('screen_lines' if q > 0 else 'screen_flow', (-1.30 - 0.2 * q, 1.40, 0.065), (0.70 - 0.2 * q, 1.40, 0.065), (0.70 - 0.2 * q, 2.55, 0.065), (-1.30 - 0.2 * q, 2.55, 0.065), (s.b + q) % 5, 40.0, 23.0)
                for i in range(5): rod('black', (-1.7 + 0.06 * i, H, 0.05 + 0.03 * (i % 2)), (-1.7 + 0.06 * i, 0.3 + 0.2 * i, 0.05 + 0.03 * (i % 2)), 0.016, 5)


# ------------------------------------------------------------------------------------------------ who is in it (highmill_ground.nav)
def visitors(side, b):
    """Where people sit, stand and look in this shop: (kind, place, height, what they look at, the way there from just inside the door), in the plan's metres."""
    s = Room(side, b, kind_of(side, b)); zb = s.zb; out = []; w = s.hw(zb)
    def P(x, z): t = math.radians(s.deg); return (s.o[0] + math.cos(t) * x + math.sin(t) * z, s.o[2] - math.sin(t) * x + math.cos(t) * z)
    def look(x, z, tx, ty, tz, *via): out.append(('terrace', P(x, z), 0.04, (*P(tx, tz), ty), [P(*v) for v in via]))
    def seats(z, u, n, h, odd):
        for i in range(n):
            if (i + odd) % 2: x = -u + (i + 0.5) * 2 * u / n; out.append(('seat', P(x, z), h, (*P(x, z - 1.0), 1.0), [P(x, z + 0.62)]))
    k = s.kind
    if k == NOODLES: u = s.hw(-2.25) - 0.75; seats(-1.47, u, max(3, int(u * 2 / 0.78)), 0.70, b)
    elif k == BAR: u = s.hw(-2.50) - 0.70; seats(-1.72, u, max(3, int(u * 2 / 0.8)), 0.78, b)
    elif k == SCREENS: look(0.55, -1.02, 0.55, 0.95, -1.7)
    elif k == CLOTHES: look(-0.45, -1.92, -0.45, 0.85, -2.75); look(s.hw(-3.2) - 1.0, -3.55, s.hw(-3.2) + 0.3, 1.2, -3.55, (1.35, -1.6))
    elif k == GAMES:
        u = w - 0.15; n = max(4, int(u * 2 / 0.86)); I = [i for i in range(n) if i % 2]
        for i in (I[0], I[-1]): x = -u + (i + 0.5) * 2 * u / n; look(x, zb + 1.42, x, 1.35, zb + 0.5, (0.45 * x, -2.2))
    elif k == BOOKS: look(0.75, -1.72, 0.75, 0.8, -2.55); look(-1.75, zb + 0.95, -1.75, 1.5, zb, (-1.7, -1.8)) if w > 2.3 else None
    elif k == FLOWERS: look(-0.7, zb + 2.35, -0.7, 0.9, zb + 0.9); look(s.hw(-1.6) - 1.0, -1.55, s.hw(-1.0), 1.6, -1.55) if w > 3 else None
    elif k == GALLERY: look(-1.25, -1.95, -1.2, 2.0, zb); look(s.hw(-2.6) - 1.35, -2.75, s.hw(-2.6), 1.8, -2.75, (1.3, -1.6))
    elif k == TANKS: look(1.15, -1.15, 0.0, 1.7, -2.15); look(-1.55, zb + 1.55, -1.55, 1.5, zb, (-1.5, -1.6))
    elif k == ROBOTS: look(0.0, zb + 1.35, 0.0, 1.7, zb, (0.0, -2.0))
    return P(0.0, -0.72), out


# ------------------------------------------------------------------------------------------------ things
def turned_front(g, x, y, z, r): disc(g, (x, y, z + 0.004), (0, 0, 1), r, 14)


def headphones(x, y, z, g):
    rod('metal_l', (x, y, z), (x, y + 0.24, z), 0.008); cyl('metal_l', (x, y, z), (x, y + 0.01, z), 0.055, 12); hoop(g, (x, y + 0.165, z), 0.088, 0.018, m=12, part_=0.5)
    for k in (-1, 1): cyl(g, (x + 0.085 * k, y + 0.145, z), (x + 0.115 * k, y + 0.140, z), 0.043, 12); cyl('black', (x + 0.062 * k, y + 0.147, z), (x + 0.085 * k, y + 0.145, z), 0.040, 12)


def drone(x, y, z, g, t):
    turned(g, x, y, z, ((0.02, 0.0), (0.10, 0.015), (0.13, 0.05), (0.09, 0.09), (0.02, 0.10)), 12, 1.0, 1.5); ball('btl_k', x, y + 0.02, z + 0.17, 0.035, 8); rod('black', (x, y + 0.1, z), (x, H, z), 0.003, 3)
    for a in (0.7, 2.44, 3.84, 5.58): c = (x + 0.30 * math.sin(a), y + 0.07, z + 0.30 * math.cos(a)); rod('metal_d', (x, y + 0.05, z), c, 0.014); cyl('metal_d', add(c, (0, -0.02, 0)), add(c, (0, 0.03, 0)), 0.022, 7); hoop('black', c, 0.145, 0.014, (1, 0, 0), (0, 0, -1), 16); box('metal_l', (c[0] - 0.135, c[1] + 0.028, c[2] - 0.010), (c[0] + 0.135, c[1] + 0.034, c[2] + 0.010)); cyl('neon_' + t, add(c, (0, -0.030, 0)), add(c, (0, -0.020, 0)), 0.018, 7)


def slats(x0, x1, z, y0, y1):
    n = round((x1 - x0) / 0.115)
    for i in range(n): x = x0 + (x1 - x0) * (i + 0.5) / n; box('oak', (x - 0.032, y0, z), (x + 0.032, y1, z + 0.035), skip='zyY')


def bag(x, y, z, g):
    turned(g, x, y, z, ((0.115, 0.0), (0.12, 0.03), (0.095, 0.17), (0.085, 0.18)), 10, 1.0, 0.45); hoop('metal_b' if g != 'rug' else 'black', (x, y + 0.17, z), 0.062, 0.010, m=10, part_=0.5)


def hat(x, y, z, g): turned(g, x, y, z, ((0.15, 0.0), (0.155, 0.008), (0.088, 0.016), (0.084, 0.09), (0.060, 0.115), (0.01, 0.105)), 14, 0.92, 1.0); turned('black', x, y + 0.018, z, ((0.089, 0.0), (0.087, 0.025)), 14, 0.92, 1.0)
def shoe(x, y, z, g): box('white', (x - 0.035, y, z - 0.115), (x + 0.035, y + 0.022, z + 0.115), skip='y'); ball(g, x, y + 0.05, z + 0.055, 0.038, 7, 0.95); turned(g, x, y + 0.02, z - 0.055, ((0.036, 0.0), (0.040, 0.03), (0.032, 0.085), (0.026, 0.085)), 7, 1.0, 1.35)


def cabinet(x, z, c, g, t):
    """A game: its picture, its name in light, a stick and buttons. It stands with its back at z - 0.42."""
    e = 0.33; P = [(-0.40, 0.03), (0.34, 0.03), (0.34, 0.85), (0.46, 0.95), (0.42, 1.02), (0.12, 1.12)]; Q = [(0.12, 1.12), (0.01, 1.70), (0.28, 1.80), (0.28, 2.04), (-0.40, 2.04), (-0.40, 1.12)]
    for u, k in ((-e, -1), (e, 1), (-e + 0.03, 1), (e - 0.03, -1)):
        poly(g, [(x + u, b, z + a) for a, b in P + [(-0.40, 1.12)]], (k, 0, 0)); poly(g, [(x + u, b, z + a) for a, b in ((-0.40, 1.12), (0.12, 1.12), (0.01, 1.70), (-0.40, 1.70))], (k, 0, 0)); poly(g, [(x + u, b, z + a) for a, b in ((-0.40, 1.70), (0.01, 1.70), (0.28, 1.80), (0.28, 2.04), (-0.40, 2.04))], (k, 0, 0))
    i = e - 0.03; at_ = lambda a, b, u: (x + u, b, z + a)
    for (a0, b0), (a1, b1), m, n in (((0.31, 0.03), (0.31, 0.85), 'black', (0, 0, 1)), ((0.31, 0.85), (0.43, 0.95), 'black', (0, -1, 1)), ((0.43, 0.95), (0.40, 1.01), 'metal_l', (0, 0, 1)), ((0.40, 1.01), (0.10, 1.10), 'black', (0, 1, 0)), ((0.0, 1.69), (0.26, 1.80), 'black', (0, -1, 0.3)), ((0.26, 2.03), (-0.40, 2.03), g, (0, 1, 0))):
        poly(m, [at_(a0, b0, -i), at_(a0, b0, i), at_(a1, b1, i), at_(a1, b1, -i)], n)
    r = cell(c); quv('cells_l', at_(0.095, 1.12, -i + 0.03), at_(0.095, 1.12, i - 0.03), at_(-0.01, 1.68, i - 0.03), at_(-0.01, 1.68, -i + 0.03), r[0], r[2], r[3], r[1]); poly('black', [at_(0.090, 1.10, -i), at_(0.090, 1.10, i), at_(-0.020, 1.70, i), at_(-0.020, 1.70, -i)], (0, 0.2, 1))
    media('script_' + t, at_(0.265, 1.82, -i), at_(0.265, 1.82, i), at_(0.265, 2.02, i), at_(0.265, 2.02, -i), 300 + c * 7 + int(x * 3) % 7, 5.0, 1.0)
    for u in (-0.12, 0.10): rod('metal_l', at_(0.27, 1.05, u), at_(0.27, 1.13, u), 0.007, 5); ball('sofa_r' if u < 0 else 'pod_t', *at_(0.27, 1.14, u), 0.020, 7); [turned(('sofa_r', 'petal_y', 'petal_w', 'pod_t')[q], *at_(0.30 - 0.05 * (q % 2), 1.044 + 0.015 * (q % 2), u + 0.055 + 0.038 * (q // 2)), ((0.014, 0.0), (0.014, 0.012), (0.0, 0.015)), 6) for q in range(4)]
    box('metal_d', at_(0.31, 0.30, -0.13), at_(0.322, 0.66, 0.13)); [box('neon_a', at_(0.322, 0.52, u - 0.02), at_(0.326, 0.56, u + 0.02)) for u in (-0.06, 0.06)]; [beam('neon_' + t, at_(a0, b0, k * (e + 0.001)), at_(a1, b1, k * (e + 0.001)), (k, 0, 0), 0.012, 0.006) for k in (-1, 1) for (a0, b0), (a1, b1) in (((0.12, 1.12), (0.01, 1.70)), ((0.01, 1.70), (0.28, 1.80)))]


def claw(x, z, g, R):
    e = 0.42; box(g, (x - e, 0.03, z - e), (x + e, 0.80, z + e)); box(g, (x - e, 1.95, z - e), (x + e, 2.20, z + e)); [box('metal_l', (x + a * (e - 0.02) - 0.02, 0.80, z + b * (e - 0.02) - 0.02), (x + a * (e - 0.02) + 0.02, 1.95, z + b * (e - 0.02) + 0.02)) for a in (-1, 1) for b in (-1, 1)]
    media('script_a', (x - e + 0.03, 1.98, z + e + 0.004), (x + e - 0.03, 1.98, z + e + 0.004), (x + e - 0.03, 2.17, z + e + 0.004), (x - e + 0.03, 2.17, z + e + 0.004), 331, 5.0, 1.0); hoop('neon_w', (x, 1.94, z), 0.36, 0.02, (1, 0, 0), (0, 0, -1), 16); box('black', (x - 0.32, 0.12, z + e), (x - 0.05, 0.42, z + e + 0.01)); box('metal_d', (x - 0.05, 0.80, z + e), (x + 0.30, 0.84, z + e + 0.14)); rod('metal_l', (x + 0.05, 0.84, z + e + 0.07), (x + 0.05, 0.93, z + e + 0.07), 0.008); ball('sofa_r', x + 0.05, 0.945, z + e + 0.07, 0.022, 7)
    for i in range(20):                                   # soft beasts: a body, a head, two ears
        a, r = i * 2.4, 0.34 * math.sqrt((i % 10 + 0.5) / 10); u, v, y = x + r * math.cos(a), z + r * math.sin(a), 0.86 + 0.12 * (i // 10) + 0.03 * R.random(); m = ('petal_p', 'petal_y', 'pod_t', 'petal_w', 'pod_o', 'petal_v', 'leaf')[i % 7]; ball(m, u, y, v, 0.075, 8); ball(m, u + 0.01, y + 0.09, v + 0.03, 0.050, 8); [ball(m, u + 0.01 + 0.035 * k, y + 0.135, v + 0.025, 0.018, 5) for k in (-1, 1)]; [ball('black', u + 0.01 + 0.018 * k, y + 0.10, v + 0.075, 0.007, 4) for k in (-1, 1)]
    rod('metal_l', (x + 0.05, 1.93, z - 0.03), (x + 0.05, 1.52, z - 0.03), 0.008); cyl('metal_d', (x + 0.05, 1.46, z - 0.03), (x + 0.05, 1.54, z - 0.03), 0.045, 9)
    for i in range(3): a = TAU * i / 3; d = (math.cos(a), 0, math.sin(a)); c = (x + 0.05, 1.47, z - 0.03); m = add(add(c, mul(d, 0.11)), (0, -0.06, 0)); rod('metal_l', c, m, 0.008, 5); rod('metal_l', m, add(add(c, mul(d, 0.05)), (0, -0.15, 0)), 0.007, 5)


def armchair(x, z, g):
    box(g, (x - 0.33, 0.16, z - 0.32), (x + 0.33, 0.44, z + 0.34)); poly(g, [(x - 0.40, 0.40, z - 0.32), (x + 0.40, 0.40, z - 0.32), (x + 0.40, 1.02, z - 0.48), (x - 0.40, 1.02, z - 0.48)], (0, 0.2, 1)); poly(g, [(x - 0.40, 0.16, z - 0.46), (x + 0.40, 0.16, z - 0.46), (x + 0.40, 1.02, z - 0.60), (x - 0.40, 1.02, z - 0.60)], (0, 0, -1)); poly(g, [(x - 0.40, 1.02, z - 0.48), (x + 0.40, 1.02, z - 0.48), (x + 0.40, 1.02, z - 0.60), (x - 0.40, 1.02, z - 0.60)], (0, 1, 0))
    for k in (-1, 1): poly(g, [(x + 0.40 * k, 0.16, z - 0.46), (x + 0.40 * k, 0.40, z - 0.30), (x + 0.40 * k, 1.02, z - 0.48), (x + 0.40 * k, 1.02, z - 0.60)], (k, 0, 0)); a, b = sorted((x + 0.33 * k, x + 0.44 * k)); box(g, (a, 0.12, z - 0.46), (b, 0.62, z + 0.34)); [rod('walnut', (x + 0.36 * k, 0.03, z + v), (x + 0.36 * k, 0.14, z + v), 0.02) for v in (-0.38, 0.28)]
    ball('sofa', x + 0.10, 0.60, z - 0.24, 0.17, 10, 0.95)


def fish(x, y, z, l, g, left):
    k = -1 if left else 1; turned_side = [(0.0, 0.0), (0.18, 0.30), (0.45, 0.42), (0.75, 0.26), (1.0, 0.03)]
    for w, n in ((0.012, 1), (-0.012, -1)):
        U = [(x + k * l * (0.5 - a) * 2, y + b * l * 0.9, z + w) for a, b in turned_side]; D = [(x + k * l * (0.5 - a) * 2, y - b * l * 0.8, z + w) for a, b in turned_side]; poly(g, U + D[::-1], (0, 0, n)); poly(g, [(x - k * l * 0.95, y, z + w), (x - k * l * 1.55, y + l * 0.42, z + w), (x - k * l * 1.35, y, z + w), (x - k * l * 1.55, y - l * 0.42, z + w)], (0, 0, n))
    ball('black', x + k * l * 0.62, y + l * 0.10, z + 0.012, l * 0.07, 4)


def dog(x, z, g, t):
    """A beast of steel on four legs, its head a ring of light."""
    y = 0.46; box(g, (x - 0.30, y, z - 0.10), (x + 0.30, y + 0.15, z + 0.10)); box('metal_d', (x - 0.33, y + 0.02, z - 0.085), (x + 0.33, y + 0.13, z + 0.085)); box('neon_' + t, (x - 0.20, y + 0.15, z - 0.01), (x + 0.20, y + 0.155, z + 0.01))
    for a in (-0.27, 0.27):
        for b in (-0.14, 0.14): h, k_, f = (x + a, y + 0.06, z + b), (x + a - 0.11, y - 0.19, z + b), (x + a - 0.01, 0.05, z + b); ball('metal_d', *h, 0.050, 8); cyl(g, h, k_, 0.036, 8, 0.028); ball('metal_d', *k_, 0.030, 7); rod('metal_l', k_, f, 0.015); ball('black', *f, 0.024, 6)
    rod('metal_d', (x + 0.30, y + 0.10, z), (x + 0.42, y + 0.24, z), 0.030, 8); box(g, (x + 0.34, y + 0.20, z - 0.075), (x + 0.56, y + 0.33, z + 0.075)); hoop('neon_' + t, (x + 0.565, y + 0.265, z), 0.045, 0.014, (0, 1, 0), (0, 0, 1), 12)


# ------------------------------------------------------------------------------------------------ what stands in the passage itself
def can(x, y, z, i):
    turned(('sofa_r', 'btl_b', 'pod_o', 'pod_t', 'petal_v', 'black')[i % 6], x, y, z, ((0.033, 0.0), (0.033, 0.108)), 8); turned('metal_l', x, y + 0.108, z, ((0.033, 0.0), (0.024, 0.012)), 8)
    L = label(i * 5 % 18); q = 0.0345; m = 0.5 * (L[0] + L[2])
    for a, b, u0, u1 in ((-0.9, 0.0, L[0], m), (0.0, 0.9, m, L[2])): A, B = (x + q * math.sin(a), z + q * math.cos(a)), (x + q * math.sin(b), z + q * math.cos(b)); quv('goods', at3(A, y + 0.02), at3(B, y + 0.02), at3(B, y + 0.095), at3(A, y + 0.095), u0, u1, L[3], L[1])


def vending(v, tone):
    """A machine that sells drinks, 1 m wide, its back at z = 0: a lit window with shelves, a panel with a small screen, a flap, its name in light, a picture on either side."""
    g = ('shell_w', 'sofa_r', 'pod_t', 'black', 'pod_o')[v % 5]; e, f = 0.49, 0.74; a, b, lo, hi = -0.43, 0.17, 0.60, 1.74
    for x in (-0.40, 0.40):
        for z in (0.08, 0.64): cyl('black', (x, 0.03, z), (x, 0.10, z), 0.035, 7)
    box(g, (-e, 0.10, 0.0), (a, 1.95, f)); box(g, (b, 0.10, 0.0), (e, 1.95, f)); box(g, (a, 0.10, 0.0), (b, lo, f), skip='x'); box(g, (a, hi, 0.0), (b, 1.95, f), skip='x')
    for x in (-e, e): rod('metal_l', (x, 0.10, f), (x, 1.95, f), 0.014, 6)
    for y in (0.10, 1.95): rod('metal_l', (-e, y, f), (e, y, f), 0.014, 6)
    # behind the glass: a wall of light, five shelves
    quad('shelf_glow', (a, lo, 0.36), (b, lo, 0.36), (b, hi, 0.36), (a, hi, 0.36)); [box('led', (x - 0.012, lo, f - 0.05), (x + 0.012, hi, f - 0.03)) for x in (a + 0.012, b - 0.012)]
    for r in range(4):
        y = lo + 0.03 + r * 0.285; box('metal_l', (a, y - 0.02, 0.37), (b, y, f - 0.06)); box('black', (a, y - 0.035, f - 0.06), (b, y + 0.012, f - 0.052))
        for i in range(6):
            x = a + 0.055 + i * 0.098; k = v * 5 + r * 7 + i // 2; box('neon_' + tone, (x - 0.012, y - 0.022, f - 0.052), (x + 0.012, y - 0.004, f - 0.049), skip='zxy')
            bottle(x, y, f - 0.14, k, 0.74) if r >= 2 else can(x, y, f - 0.14, k)
    quad('lob_glass', (a, lo, f - 0.012), (b, lo, f - 0.012), (b, hi, f - 0.012), (a, hi, f - 0.012))
    # the panel: a picture, keys, where a card goes, a slot
    c = 0.5 * (b + e); box('black', (b + 0.03, 0.86, f), (e - 0.03, 1.70, f + 0.012)); face('cells_l', b + 0.05, e - 0.05, 1.45, 1.67, f + 0.014, cell((v * 7 + 3) % 25))
    for r in range(4):
        for i in range(3): x = c + (i - 1) * 0.055; box('metal_l' if r else 'white', (x - 0.019, 1.20 + r * 0.052, f + 0.012), (x + 0.019, 1.236 + r * 0.052, f + 0.018), skip='z')
    box('metal_d', (c - 0.075, 1.03, f + 0.012), (c + 0.075, 1.15, f + 0.045), skip='z'); box('neon_' + tone, (c - 0.055, 1.125, f + 0.045), (c + 0.055, 1.135, f + 0.048)); box('metal_l', (c - 0.05, 0.90, f + 0.012), (c + 0.05, 0.99, f + 0.018), skip='z'); box('black', (c - 0.006, 0.915, f + 0.018), (c + 0.006, 0.975, f + 0.020), skip='z')
    # the flap where it falls
    box('metal_l', (a + 0.04, 0.20, f), (b - 0.04, 0.48, f + 0.010), skip='z'); poly('black', [(a + 0.065, 0.22, f + 0.012), (b - 0.065, 0.22, f + 0.012), (b - 0.065, 0.46, f + 0.030), (a + 0.065, 0.46, f + 0.030)], (0, 0.1, 1)); box('neon_' + tone, (a + 0.065, 0.462, f + 0.012), (b - 0.065, 0.470, f + 0.034))
    media('script_' + tone, (-0.45, 1.775, f + 0.004), (0.45, 1.775, f + 0.004), (0.45, 1.925, f + 0.004), (-0.45, 1.925, f + 0.004), 340 + v * 3, 6.0, 1.0)
    for q in (-1, 1):
        r = art((v * 3 + (q > 0)) % 8); m, h = 0.5 * (r[0] + r[2]), 0.29 * (r[2] - r[0]); z0, z1 = (f - 0.04, 0.04) if q > 0 else (0.04, f - 0.04); x = q * (e + 0.002); quv('art_l', (x, 0.17, z0), (x, 0.17, z1), (x, 1.88, z1), (x, 1.88, z0), m - h, m + h, r[3], r[1])


def table(x, z, k):
    """Where one drinks a coffee: a turned foot, a round top, a small lamp, cups, a card; three stools."""
    turned('black', x, 0.03, z, ((0.27, 0.0), (0.27, 0.012), (0.05, 0.05), (0.028, 0.10), (0.028, 0.60), (0.09, 0.665)), 18); turned('walnut', x, 0.695, z, ((0.10, 0.0), (0.350, 0.0), (0.360, 0.018), (0.350, 0.036), (0.0, 0.036)), 22)
    y = 0.731; turned('metal_b', x, y, z, ((0.045, 0.0), (0.045, 0.008), (0.008, 0.014), (0.008, 0.17)), 10); turned('shelf_glow', x, y + 0.15, z, ((0.075, 0.0), (0.035, 0.085)), 14); turned('metal_b', x, y + 0.235, z, ((0.036, 0.0), (0.0, 0.006)), 14)
    for i in range(2 + k % 2):
        t = k * 1.3 + TAU * i / 3 + 0.5; u, v = x + 0.22 * math.sin(t), z + 0.22 * math.cos(t); turned('white', u, y, v, ((0.030, 0.0), (0.070, 0.012), (0.0, 0.008)), 10); cup(('white', 'pod_t', 'sofa_r')[(i + k) % 3], u, y + 0.010, v); cyl('broth', (u, y + 0.070, v), (u, y + 0.074, v), 0.034, 9)
    t = k * 1.3 - 0.6; u, v = x + 0.24 * math.sin(t), z + 0.24 * math.cos(t); wrapped('goods', (u - 0.045, y, v - 0.012), (u + 0.045, y + 0.12, v + 0.012), label(k * 5 % 18))
    for i in range(3): t = TAU * i / 3 + k; stool(x + 0.68 * math.sin(t), z + 0.68 * math.cos(t), ('sofa_r', 'pod_t', 'walnut')[i], 0.42)


def standing():
    """Against the piers between shops, and in the middle where highmill_fine.py keeps the place for tables."""
    import highmill_arcade as A
    def facing(s, w, q): r = A.frame(s)[2]; p = A.at(s, w, 0.0); return move(p[0], 0.0, p[2], math.degrees(math.atan2(-r[0] * q, -r[1] * q)))
    for b in range(1, A.BAYS, 3):
        for side in (1, -1):
            with facing((b + (side > 0)) * A.BAY, side * (A.HALF - 0.05), side): vending(b // 3 * 2 + (side > 0), 'cmav'[(b + (side > 0)) % 4])
    for b in range(2, A.BAYS - 1, 2):
        for side in (1, -1):
            if (b // 2 + (side > 0)) % 3 != 1: continue
            for q in (-1.35, 1.35):
                with facing((b + 0.5) * A.BAY + q, side * 2.3, side): table(0.0, 0.0, b + (q > 0))


# ------------------------------------------------------------------------------------------------ all of them
def shops(only=None):
    if K.LOD: return
    import highmill_arcade as A
    F = (Room.noodles, Room.screens, Room.clothes, Room.games, Room.bookshop, Room.flowers, Room.gallery, Room.bar_, Room.tanks, Room.robots); n = {}
    for side in (1, -1):
        for b in range(1, A.BAYS):
            k = kind_of(side, b)
            if only is not None and k != only: continue
            with part('p'):
                was = sum(len(v) for v in K.P.G.values()); r = Room(side, b, k); r.shell()
                with r.frame(): F[k](r)
                n.setdefault(k, []).append((sum(len(v) for v in K.P.G.values()) - was) // 3)
    print('           shops, triangles each:', ' '.join('%s %s' % (F[k].__name__, '/'.join(map(str, v))) for k, v in sorted(n.items())))

# HIGHMILL'S PASSAGE (make_highmill.py): a covered street for people on foot, bending through a row of houses from the cross street to the
# landmark. Shops on both sides, galleries over them, a vault of glass and steel with three lines of light that wind along under it, and
# above the vault the houses go on: flats and offices of different heights, with gardens where one ends and the next goes on.
# In the plan's own coordinates (highmill_plan.py PASSAGE: its middle line). w: metres to the right of the way south, y up.
import math, random
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, room_light, shelter, nograss, solid, add, sub, mul, norm, cross, dot
from highmill_lib import *
from highmill_neon import media, sign, glow_lamp, ribbon, screen
import highmill_plan as plan

HALF, DEEP = plan.PASS_HALF, plan.PASS_DEEP
_L = plan.spline(plan.PASSAGE, False, 0.5)
_S = [0.0]
for _a, _b in zip(_L, _L[1:]): _S.append(_S[-1] + math.dist(_a, _b))
LENGTH = _S[-1]
BAYS = round(LENGTH / 7.0); BAY = LENGTH / BAYS           # (a shop's front)
STREETS = plan.Near([([(p[0], p[2]) for p in P], H) for P, H in plan.ways().values()]) if plan.os.path.exists(plan.os.path.join(plan.OUT, 'roads.ways')) else (lambda p: 40.0)


def frame(s):
    """The middle line at s metres: where, which way it runs, its right."""
    s = max(0.0, min(LENGTH, s)); lo, hi = 0, len(_S) - 1
    while hi - lo > 1:
        m = (lo + hi) // 2
        if _S[m] <= s: lo = m
        else: hi = m
    t = (s - _S[lo]) / max(_S[hi] - _S[lo], 1e-9); p = lerp2(_L[lo], _L[hi], t)
    a, b = _L[max(lo - 3, 0)], _L[min(hi + 3, len(_L) - 1)]
    l = math.dist(a, b); d = ((b[0] - a[0]) / l, (b[1] - a[1]) / l)
    return p, d, (-d[1], d[0])


def at(s, w, y):
    p, d, r = frame(s)
    return (p[0] + r[0] * w, y, p[1] + r[1] * w)


# THE HOUSES: side (1: right of the way south, west; -1: east), first and last bay, storeys over the vault's foot, glass, frame
HOUSES = [(1, 1, 5, 5, 'glass', 'white'), (1, 5, 8, 8, 'glass_b', 'black'), (1, 8, 12, 4, 'glass', 'bronze'), (1, 12, 99, 6, 'glass_b', 'white'),
          (-1, 1, 4, 7, 'glass_b', 'black'), (-1, 4, 8, 4, 'glass', 'white'), (-1, 8, 11, 9, 'glass_b', 'bronze'), (-1, 11, 99, 5, 'glass', 'black')]
SHOP, GAL, SPRING, FL = 4.5, 5.2, 12.6, 3.9               # the shops' height, the gallery's floor, where the vault begins, a storey over it
BACK = 5.0                                                # how deep a shop is


def deep(side, b):
    """How far a house goes back at bay line b: as far as it can stay 7 m from a street."""
    w = HALF + DEEP
    while w > HALF + BACK + 2.0 and STREETS(at(b * BAY, side * w, 0)[::2]) < 7.0: w -= 0.5
    return w


def strip(g, s0, s1, w0, w1, y, up=True, n=None, fine=False):
    """A level piece between two bay lines and two distances from the middle."""
    n = n or (4 if K.LOD == 0 else 2 if K.LOD == 1 else 1)
    for i in range(n):
        a, b = s0 + (s1 - s0) * i / n, s0 + (s1 - s0) * (i + 1) / n
        poly(g, [at(a, w0, y), at(b, w0, y), at(b, w1, y), at(a, w1, y)], (0, 1 if up else -1, 0), fine)


def upright(g, s0, s1, w, y0, y1, out, n=None, uv=None, fine=False):
    """A wall along the way at w, looking out to the right (1) or the left (-1). uv: (first bay, metres a bay, v0, v1): a facade."""
    n = n or (4 if K.LOD == 0 else 2 if K.LOD == 1 else 1)
    for i in range(n):
        a, b = s0 + (s1 - s0) * i / n, s0 + (s1 - s0) * (i + 1) / n
        p, q = (a, b) if out < 0 else (b, a)              # (from outside, the foot runs counter-clockwise)
        A, B, C, D = at(p, w, y0), at(q, w, y0), at(q, w, y1), at(p, w, y1)
        if dot(cross(sub(B, A), sub(D, A)), (lambda r: (r[0] * out, 0, r[1] * out))(frame(0.5 * (a + b))[2])) < 0: A, B, C, D = B, A, D, C; p, q = q, p
        if uv: quv(g, A, B, C, D, uv[0] + p / uv[1], uv[0] + q / uv[1], uv[2], uv[3])
        else: quad(g, A, B, C, D, fine)


def across(g, s, w0, w1, y0, y1, way, fine=False):
    """A wall across the way at s, looking on along it (1) or back (-1)."""
    d = frame(s)[1]
    poly(g, [at(s, w0, y0), at(s, w1, y0), at(s, w1, y1), at(s, w0, y1)], (d[0] * way, 0, d[1] * way), fine)


def bar(g, s0, s1, w0, w1, y0, y1, fine=False, ends=True, n=1):
    """A box that follows the way."""
    strip(g, s0, s1, w0, w1, y1, True, n, fine); strip(g, s0, s1, w0, w1, y0, False, n, fine)
    a, b = min(w0, w1), max(w0, w1)
    upright(g, s0, s1, b, y0, y1, 1, n, None, fine); upright(g, s0, s1, a, y0, y1, -1, n, None, fine)
    if ends: across(g, s0, a, b, y0, y1, -1, fine); across(g, s1, a, b, y0, y1, 1, fine)


def block_solid(s0, s1, w0, w1, y0, y1, step=1.8):
    """Boxes for a piece of it: small ones, as the way bends."""
    if K.LOD: return
    n = max(1, math.ceil((s1 - s0) / step)); m = max(1, math.ceil(abs(w1 - w0) / step))
    for i in range(n):
        for j in range(m):
            q = [at(s0 + (s1 - s0) * (i + a) / n, w0 + (w1 - w0) * (j + b) / m, 0) for a in (0.06, 0.94) for b in (0.06, 0.94)]
            solid((min(p[0] for p in q), y0, min(p[2] for p in q)), (max(p[0] for p in q), y1, max(p[2] for p in q)))


def shop(side, k, kind, seed):
    """One shop: its room behind glass, open in the middle, what it sells, its sign."""
    R = random.Random(seed)
    s0, s1 = k * BAY + 0.18, (k + 1) * BAY - 0.18; c = 0.5 * (s0 + s1); W = lambda w: side * (HALF + w)
    tone = ('c', 'm', 'a', 'v', 'a', 'w', 'g')[kind]
    # the front: posts, a door's gap 2 m wide, glass either side of it, a low sill
    for s in (s0 + 0.05, c - 1.1, c + 1.1, s1 - 0.05): bar('black', s - 0.05, s + 0.05, W(0.0), W(0.14), 0.0, SHOP)
    for a, b in ((s0, c - 1.1), (c + 1.1, s1)):
        bar('black', a, b, W(0.0), W(0.16), 0.0, 0.30)
        with part('p'): upright('lob_glass', a, b, W(0.07), 0.30, SHOP - 0.9, -side, 2)
        block_solid(a, b, W(0.0), W(0.2), 0.0, SHOP)
    if K.LOD: return
    # the sign over it
    n = 3 + int(R.random() * 5); w = 0.95 * n; g = 'script_' + tone; num = int(R.random() * 900)
    a, b = at(c + w / 2 * side, W(-0.09), 0), at(c - w / 2 * side, W(-0.09), 0)      # (read from the passage: its front looks to the middle)
    y0, y1 = SHOP - 0.92, SHOP + 0.10
    bar('black', s0, s1, W(-0.02), W(0.12), SHOP - 0.95, SHOP + 0.2)
    o = frame(c)[2]; q = [at3((a[0], a[2]), y0), at3((b[0], b[2]), y0), at3((b[0], b[2]), y1), at3((a[0], a[2]), y1)]
    if dot(cross(sub(q[1], q[0]), sub(q[2], q[0])), (-o[0] * side, 0, -o[1] * side)) < 0: q = [q[1], q[0], q[3], q[2]]
    media(g, *q, num % 200, float(n), 1.0)
    if R.random() < 0.62:                                 # (one that stands out into the way, under the gallery or by it)
        s = s0 + 0.35 if R.random() < 0.5 else s1 - 0.35; p = at(s, W(0.0), 0); r = frame(s)[2]
        sign((p[0], p[2]), (-r[0] * side, -r[1] * side), 2.75, 5.0, 0.92, 'script_' + ('c', 'm', 'a', 'v', 'g')[int(R.random() * 5)], num % 97 + 200)
    with part('p'):
        strip('floor_n', s0, s1, W(0.0), W(BACK), 0.035); strip('black', s0, s1, W(0.0), W(BACK), SHOP - 0.02, False)
        upright('shop_' + tone, s0, s1, W(BACK), 0.0, SHOP, -side); across('shop_w', s0, W(0), W(BACK), 0, SHOP, 1); across('shop_w', s1, W(0), W(BACK), 0, SHOP, -1)
        for w in (1.2, 3.4): bar('neon_w' if kind in (1, 2, 5) else 'neon_' + ('a' if tone == 'g' else tone), s0 + 0.5, s1 - 0.5, W(w), W(w + 0.07), SHOP - 0.10, SHOP - 0.05, True)
        if kind == 0:                                     # noodles: a counter, stools, cloths over it, red lanterns, pots
            bar('desk', s0 + 0.4, s1 - 0.4, W(2.1), W(2.75), 0.0, 1.05); bar('floor_d', s0 + 0.3, s1 - 0.3, W(1.95), W(2.85), 1.05, 1.11); block_solid(s0 + 0.4, s1 - 0.4, W(2.0), W(2.8), 0, 1.1)
            for i in range(5):
                s = s0 + 0.9 + i * (s1 - s0 - 1.8) / 4; p = at(s, W(1.45), 0)
                cyl('metal_l', p, add(p, (0, 0.66, 0)), 0.04, 6, caps=False); cyl('sofa_r', add(p, (0, 0.66, 0)), add(p, (0, 0.74, 0)), 0.19, 10)
                p = at(s, W(2.35), 1.11); cyl('white', p, add(p, (0, 0.10, 0)), 0.07, 8, 0.12)
                upright('sofa_r', s - 0.42, s + 0.42, W(1.9), 2.35, 3.0, -side, 1); upright('sofa_r', s - 0.42, s + 0.42, W(1.92), 2.35, 3.0, side, 1)
                p = at(s, W(0.95), 3.05); cyl('lantern_r', p, add(p, (0, 0.52, 0)), 0.20, 10, 0.20); cyl('black', add(p, (0, 0.52, 0)), add(p, (0, 0.60, 0)), 0.10, 8)
            for i in range(3):
                p = at(s0 + 1.4 + 1.5 * i, W(3.9), 0.95); cyl('metal_l', p, add(p, (0, 0.42, 0)), 0.30, 12)
            bar('metal_l', s0 + 0.5, s1 - 0.5, W(3.5), W(4.4), 0.0, 0.95)
        elif kind == 1:                                   # screens: shelves of them, a table with small ones
            for r in range(3):
                for i in range(5):
                    s = s0 + 0.9 + i * (s1 - s0 - 1.8) / 4
                    bar('black', s - 0.52, s + 0.52, W(BACK - 0.16), W(BACK - 0.02), 0.95 + r * 0.98, 1.72 + r * 0.98, True)
                    a, b = at(s + 0.48 * side, W(BACK - 0.18), 0), at(s - 0.48 * side, W(BACK - 0.18), 0); y = 0.99 + r * 0.98
                    q = [(a[0], y, a[2]), (b[0], y, b[2]), (b[0], y + 0.69, b[2]), (a[0], y + 0.69, a[2])]; o = frame(s)[2]
                    if dot(cross(sub(q[1], q[0]), sub(q[2], q[0])), (-o[0] * side, 0, -o[1] * side)) < 0: q = [q[1], q[0], q[3], q[2]]
                    media(('screen_flow', 'screen_lines', 'screen_koi')[(i + r + k) % 3], *q, (i * 3 + r) % 5, 26.0, 18.0)
            bar('white', s0 + 1.2, s1 - 1.2, W(2.0), W(2.9), 0.72, 0.78); block_solid(s0 + 1.2, s1 - 1.2, W(2.0), W(2.9), 0, 0.78)
            for s in (s0 + 1.5, s1 - 1.5): bar('black', s - 0.05, s + 0.05, W(2.1), W(2.8), 0.0, 0.72)
            for i in range(7): s = s0 + 1.5 + i * (s1 - s0 - 3.0) / 6; bar('pod_w1', s - 0.07, s + 0.07, W(2.3), W(2.6), 0.78, 0.80, True)
        elif kind == 2:                                   # clothes: rails of coats
            for w in (1.3, 3.2):
                bar('metal_l', s0 + 0.8, c - 0.6, W(w), W(w + 0.04), 1.70, 1.74); bar('metal_l', c + 0.6, s1 - 0.8, W(w), W(w + 0.04), 1.70, 1.74)
                for i in range(22):
                    s = s0 + 0.95 + i * 0.105 if i < 11 else c + 0.75 + (i - 11) * 0.105
                    if s > s1 - 0.9: continue
                    h = 0.75 + 0.4 * R.random(); bar(('rug', 'sofa', 'black', 'pod_o', 'pod_t', 'sofa_r')[int(R.random() * 6)], s, s + 0.055, W(w - 0.24), W(w + 0.26), 1.62 - h, 1.62, True)
                block_solid(s0 + 0.8, c - 0.6, W(w - 0.2), W(w + 0.2), 0, 1.7); block_solid(c + 0.6, s1 - 0.8, W(w - 0.2), W(w + 0.2), 0, 1.7)
        elif kind == 3:                                   # games: a row of cabinets, each with its picture
            for i in range(5):
                s = s0 + 0.9 + i * (s1 - s0 - 1.8) / 4
                bar(('pod_o', 'black', 'pod_t')[i % 3], s - 0.36, s + 0.36, W(3.6), W(4.6), 0.0, 1.95); bar('black', s - 0.34, s + 0.34, W(3.15), W(3.6), 0.0, 0.95)
                a, b = at(s + 0.30 * side, W(3.58), 0), at(s - 0.30 * side, W(3.58), 0); o = frame(s)[2]
                q = [(a[0], 1.05, a[2]), (b[0], 1.05, b[2]), (b[0], 1.60, b[2]), (a[0], 1.60, a[2])]
                if dot(cross(sub(q[1], q[0]), sub(q[2], q[0])), (-o[0] * side, 0, -o[1] * side)) < 0: q = [q[1], q[0], q[3], q[2]]
                media('screen_lines' if i % 2 else 'screen_flow', *q, i, 14.0, 12.0); bar('neon_m' if i % 2 else 'neon_c', s - 0.34, s + 0.34, W(3.56), W(3.60), 1.70, 1.85, True)
            block_solid(s0 + 0.5, s1 - 0.5, W(3.2), W(4.6), 0, 1.9)
        elif kind == 4:                                   # books: three cases full, a lamp over a table
            for r in range(6):
                y = 0.35 + r * 0.60
                bar('desk', s0 + 0.25, s1 - 0.25, W(BACK - 0.36), W(BACK - 0.04), y - 0.05, y, True); s = s0 + 0.3
                while s < s1 - 0.5:
                    t = 0.12 + 0.34 * R.random(); h = 0.30 + 0.16 * R.random()
                    bar(('rug', 'sofa', 'black', 'pod_o', 'pod_t', 'white', 'sofa_r', 'desk')[int(R.random() * 8)], s, s + t, W(BACK - 0.30), W(BACK - 0.05), y, y + h, True); s += t + (0.02 if R.random() < 0.85 else 0.25)
            bar('desk', c - 1.4, c + 1.4, W(2.0), W(3.0), 0.70, 0.78); bar('desk', c - 0.2, c + 0.2, W(2.3), W(2.7), 0, 0.70); block_solid(c - 1.4, c + 1.4, W(2.0), W(3.0), 0, 0.8)
            for i in range(9): s = c - 1.2 + 0.28 * i; bar(('rug', 'sofa', 'pod_o', 'white')[i % 4], s, s + 0.2, W(2.2 + 0.3 * (i % 2)), W(2.5 + 0.3 * (i % 2)), 0.78, 0.82 + 0.05 * (i % 3), True)
        elif kind == 5:                                   # flowers: steps of pots, green and blossom
            for r in range(4):
                bar('metal_d', s0 + 0.4, s1 - 0.4, W(2.3 + 0.6 * r), W(2.9 + 0.6 * r), 0.0, 0.25 + 0.45 * r)
                for i in range(9):
                    s = s0 + 0.7 + i * (s1 - s0 - 1.4) / 8; p = at(s, W(2.6 + 0.6 * r), 0.25 + 0.45 * r)
                    cyl('pot', p, add(p, (0, 0.20, 0)), 0.09, 8, 0.13); leaves((p[0], p[2]), p[1] + 0.18, seed * 50 + r * 10 + i)
                    g = ('pod_o', 'sofa_r', 'white', 'bloom')[(i * 5 + r * 3) % 4]
                    for _ in range(3):
                        a = R.random() * TAU; q = (p[0] + 0.16 * math.cos(a), p[1] + 0.50 + 0.22 * R.random(), p[2] + 0.16 * math.sin(a)); cyl(g, q, add(q, (0, 0.05, 0)), 0.03, 6, 0.08)
            block_solid(s0 + 0.4, s1 - 0.4, W(2.3), W(4.7), 0, 1.6)
        else:                                             # a gallery: rings of light one through the other
            p = at(c, W(3.0), 0.0); cyl('black', p, add(p, (0, 0.30, 0)), 1.1, 24); solid((p[0] - 1, 0, p[2] - 1), (p[0] + 1, 2, p[2] + 1))
            for q in range(3):
                r = 0.95 - 0.12 * q; M = 28; e = TAU * q / 3; P, O = [], []
                for i in range(M + 1):
                    a = TAU * i / M; v = (r * math.cos(a), r * math.sin(a), 0.0); v = (v[0] * math.cos(e), v[1] * 0.92 + 0.3 * v[0], v[0] * math.sin(e))
                    P.append(add(p, (v[0], v[1] + 1.65, v[2]))); O.append(norm(v))
                ribbon(('neon_g', 'neon_c', 'neon_v')[q], P, O, 0.06, 0.06)
    p = at(c, W(1.9), SHOP - 0.15); K.P.col.append('lightin %.2f %.2f %.2f %.2f spot 0 -1 0 46 80' % (*p, 1.5 if kind != 6 else 0.7))
    with part('p'):
        for s, q in ((s0, 1), (s1, -1)):                  # its side walls: a line of light up the corner, a lit shelf, a picture
            t = 'neon_' + ('a' if tone == 'g' else tone)
            bar(t, s + 0.02 * q, s + 0.06 * q, W(BACK - 0.12), W(BACK - 0.06), 0.1, SHOP - 0.1, True)
            if kind in (0, 2, 3, 6): bar('black', s, s + 0.08 * q, W(1.5), W(3.3), 1.05, 2.75, True); bar(('pod_o', 'pod_t', 'sofa_r', 'sofa')[(k + q) % 4], s + 0.08 * q, s + 0.10 * q, W(1.6), W(3.2), 1.15, 2.65, True)
            else:
                for r in range(4):
                    y = 0.6 + 0.75 * r; bar('metal_d', s, s + 0.34 * q, W(0.9), W(BACK - 0.6), y - 0.04, y, True)
                    for i in range(9): w = 1.0 + i * 0.37; bar(('rug', 'sofa', 'pod_o', 'pod_t', 'white', 'sofa_r', 'black')[int(R.random() * 7)], s + 0.04 * q, s + 0.28 * q, W(w), W(w + 0.16 + 0.14 * R.random()), y, y + 0.16 + 0.26 * R.random(), True)
        if kind == 2:                                     # (three figures in the window, coats on)
            for i, s in enumerate((s0 + 0.8, s0 + 1.6, s1 - 0.9)):
                p = at(s, W(0.62), 0.12); cyl('white', at(s, W(0.62), 0.0), p, 0.36, 14); g = ('rug', 'pod_t', 'sofa_r')[(i + k) % 3]
                cyl('black', p, add(p, (0, 0.78, 0)), 0.10, 8, 0.13); cyl(g, add(p, (0, 0.62, 0)), add(p, (0, 1.12, 0)), 0.27, 12, 0.17); cyl(g, add(p, (0, 1.12, 0)), add(p, (0, 1.48, 0)), 0.17, 12, 0.22); cyl(g, add(p, (0, 1.48, 0)), add(p, (0, 1.56, 0)), 0.22, 12, 0.07); cyl('white', add(p, (0, 1.55, 0)), add(p, (0, 1.80, 0)), 0.075, 10, 0.095)


def arcade():
    n0 = {0: 4, 1: 2, 2: 1}[K.LOD]
    # the floor: dark and polished, a line of light along either side
    if K.LOD == 0:
        strip('floor_n', 0, LENGTH, -HALF, HALF, 0.035, True, 56)
        for s in (1, -1):
            strip('neon_c' if s > 0 else 'neon_m', 0, LENGTH, s * (HALF - 0.75), s * (HALF - 0.65), 0.045, True, 56)
        for i in range(8):                                # (bands of pale stone across it)
            s = (i + 0.5) * LENGTH / 8; strip('band', s - 0.4, s + 0.4, -HALF + 0.75, HALF - 0.75, 0.042, True, 1)
    # the houses
    for hi, (side, b0, b1, floors, g, fr) in enumerate(HOUSES):
        b1 = min(b1, BAYS)
        top = SPRING + 1.2 + FL * floors
        for b in range(b0, b1):
            s0, s1 = b * BAY, (b + 1) * BAY; w1 = min(deep(side, b), deep(side, b + 1)); In, Out = side * HALF, side * w1
            up = side * (HALF + 2.6)                      # (over the vault's foot the house stands back)
            u0 = 1000 * hi
            # toward the passage: the gallery's shops, a belt over them; over the vault the storeys
            if K.LOD == 0:
                upright('glass_g', s0, s1, side * (HALF + 0.9), GAL + 0.2, GAL + 3.6, -side, 2, (u0, 1.75, 0, 1)); upright('fin_d', s0, s1, In, GAL + 3.6, SPRING, -side, 2)
                for y in (GAL + 3.75, SPRING - 0.35): bar('neon_v' if hi % 2 else 'neon_c', s0, s1, side * (HALF - 0.02), side * (HALF + 0.05), y, y + 0.06, True, False, 2)
                strip('soffit_d', s0, s1, In, side * (HALF + 0.9), GAL + 3.6, False, 2)
            else: upright('fin_d', s0, s1, In, 0.0, SPRING, -side)
            upright(g, s0, s1, up, SPRING, top, -side, None, (u0, 1.6, 0, floors + 1.2 / FL))
            strip('roof', s0, s1, In, up, SPRING, True)
            # toward the street: a high ground floor, the storeys
            upright('glass_g', s0, s1, Out, 0.25, SHOP + 0.7, side, None, (u0 + 40, 1.75, 0, 1)); upright(fr, s0, s1, side * (w1 + 0.02), 0.0, 0.25, side)
            upright(g, s0, s1, Out, SHOP + 0.7, top, side, None, (u0 + 80, 1.6, 0, round((top - SHOP - 0.7) / FL)))
            strip('terrace' if K.LOD == 0 else 'roof', s0, s1, up, Out, top, True)
            if K.LOD < 2:
                # frames: a belt at the head, one over the shops, uprights at every bay line, a ledge every storey
                for y0, y1, o in ((top - 0.3, top + 1.1, 0.35), (SHOP + 0.4, SHOP + 1.2, 0.55)): bar(fr, s0, s1, side * (w1 - 0.1), side * (w1 + o), y0, y1, False, False, n0)
                bar(fr, s0, s1, side * (HALF + 2.5 - 0.25), side * (HALF + 2.7), top - 0.3, top + 1.1, False, False, n0)
                for s in (s0, 0.5 * (s0 + s1)): bar(fr, s - 0.16, s + 0.16, side * (w1 - 0.05), side * (w1 + 0.42), SHOP + 1.2, top - 0.3)
            if K.LOD == 0:
                for k in range(1, round((top - SHOP - 0.7) / FL)): bar(fr, s0, s1, side * (w1 - 0.05), side * (w1 + 0.16), SHOP + 0.7 + k * FL - 0.10, SHOP + 0.7 + k * FL + 0.10, False, False, 2)
                # flats have balconies on that side, not all: a slab, glass, something green
                for k in range(1, round((top - SHOP - 0.7) / FL)):
                    if (b * 7 + k * 5 + hi * 3) % 4: continue
                    y = SHOP + 0.7 + k * FL; a, c = s0 + 0.35, s1 - 0.35
                    bar('white', a, c, side * w1, side * (w1 + 1.7), y - 0.16, y + 0.04, False, True, 2); strip('soffit_d', a + 0.05, c - 0.05, side * w1, side * (w1 + 1.65), y - 0.17, False, 2)      # (dark below: a lamp stands close under some)
                    with part('p'):
                        upright('rail_glass', a, c, side * (w1 + 1.62), y + 0.06, y + 1.05, side, 2); bar('planter', a + 0.3, a + 2.2, side * (w1 + 1.1), side * (w1 + 1.5), y + 0.04, y + 0.5)
                    for i in range(3): p = at(a + 0.6 + 0.6 * i, side * (w1 + 1.3), 0); leaves((p[0], p[2]), y + 0.48, hi * 1000 + b * 40 + k * 7 + i)
                # the gallery over the shops: its floor, a line of light along its edge, glass to lean on
                bar('white', s0, s1, side * (HALF - 1.7), side * (HALF + 0.9), GAL - 0.32, GAL, False, False, 2)
                bar('neon_m' if side > 0 else 'neon_c', s0, s1, side * (HALF - 1.76), side * (HALF - 1.69), GAL - 0.22, GAL - 0.12, False, False, 2)
                with part('p'): upright('rail_glass', s0, s1, side * (HALF - 1.6), GAL + 0.05, GAL + 1.05, -side, 2)
                bar('metal_l', s0, s1, side * (HALF - 1.63), side * (HALF - 1.57), GAL + 1.05, GAL + 1.10, True, False, 2)
                strip('soffit_d', s0, s1, side * HALF, side * (HALF + 0.1), SHOP + 0.2, False, 1)
                across('black', s0 + 0.0, side * HALF, side * (HALF + BACK), 0, GAL - 0.32, 1); across('black', s0 + 0.0, side * HALF, side * (HALF + BACK), 0, GAL - 0.32, -1)
                block_solid(s0 - 0.12, s0 + 0.12, side * HALF, side * (HALF + BACK), 0, SHOP); block_solid(s0, s1, side * (HALF + BACK), Out, 0, top)
                # a garden on the roof: a walk of planks down its middle, green on both sides, light along the walk; a glass room here and there
                wa, wb = HALF + 3.0, w1 - 0.5; c = 0.5 * (wa + wb); k = 0.9
                if wb - wa > 5:
                    strip('deck', s0, s1, side * (c - k), side * (c + k), top + 0.10, True, 2)
                    for q in (-1, 1):
                        x0, x1 = sorted((c + q * k, wa if q < 0 else wb)); bar('planter', s0 + 0.25, s1 - 0.25, side * x0, side * x1, top, top + 0.45, False, True, 2); strip('soil', s0 + 0.35, s1 - 0.35, side * (x0 + 0.1), side * (x1 - 0.1), top + 0.46, True, 2)
                        bar('neon_c' if hi % 2 else 'neon_v', s0 + 0.25, s1 - 0.25, side * (c + q * (k - 0.02)), side * (c + q * (k + 0.02)), top + 0.12, top + 0.17, True, False, 2)
                        n = max(1, int((x1 - x0) / 1.15))
                        for i in range(6):
                            for j in range(n):
                                p = at(s0 + 0.7 + i * (BAY - 1.4) / 5 + 0.3 * math.sin(i * 7 + j * 3 + b), side * (x0 + (j + 0.5) * (x1 - x0) / n), 0); v = (i * 5 + j * 3 + b) % 7
                                K.P.col.append('plant %s %.2f %.2f %.2f %.2f out' % ('boxball' if v < 2 else 'grass', p[0], top + 0.47, p[2], 0.6 + 0.09 * v))
                        if b % 2 == (q > 0): p = at(0.5 * (s0 + s1), side * (0.5 * (x0 + x1)), 0); K.P.col.append('plant %s %.2f %.2f %.2f %.1f out' % (('rowan', 'mountain_birch')[b % 2], p[0], top + 0.46, p[2], 4.0 + (b % 3) * 0.5))
        # the ends of a house: panels, a tall sign or a screen on them
        for b, way in ((b0, -1), (b1, 1)):
            s = b * BAY; nb = b if way > 0 else b - 1
            w1 = min(deep(side, b), deep(side, b + (1 if way < 0 else -1))); y0 = 0.0
            other = [h for h in HOUSES if h[0] == side and h[1] <= nb < min(h[2], BAYS)]
            if other: y0 = SPRING + 1.2 + FL * other[0][3]
            if y0 > top: continue
            v = lambda y: (y - SHOP - 0.7) / FL
            in_ = side * (HALF + (2.6 if y0 else 0.0)); ya = max(y0, SHOP + 0.7)
            a, c = at(s, in_, 0), at(s, side * w1, 0)
            if (side > 0) == (way > 0): a, c = c, a       # (seen from outside its foot runs counter-clockwise)
            L = math.dist(a, c)
            if not y0:                                    # (the lower part reaches to the passage; over the vault it stands back)
                quv('glass_g', (a[0], 0.0, a[2]), (c[0], 0.0, c[2]), (c[0], ya, c[2]), (a[0], ya, a[2]), 0, round(L / 1.75), 0, 1)
                quv(g, (a[0], ya, a[2]), (c[0], ya, c[2]), (c[0], SPRING, c[2]), (a[0], SPRING, a[2]), 300, 300 + round(L / 1.6), v(ya), v(SPRING)); ya = SPRING
                a, c = at(s, side * (HALF + 2.6), 0), at(s, side * w1, 0)
                if (side > 0) == (way > 0): a, c = c, a
                L = math.dist(a, c)
            quv(g, (a[0], ya, a[2]), (c[0], ya, c[2]), (c[0], top, c[2]), (a[0], top, a[2]), 300, 300 + max(1, round(L / 1.6)), v(ya), v(top))
            if K.LOD < 2:
                o = (frame(s)[1][0] * way, 0.0, frame(s)[1][1] * way)
                for y in ([] if y0 else [SHOP + 0.8]) + [top + 0.4]: beam(fr, (a[0], y, a[2]), (c[0], y, c[2]), o, 1.4 if y > SHOP + 1 else 0.8, 0.4, back=True)
                for p in (a, c): beam(fr, (p[0], y0, p[2]), (p[0], top + 1.1, p[2]), o, 0.5, 0.34, back=True)
                if L > 8 and top - max(y0, SPRING) > 11:
                    p, q = lerp2((a[0], a[2]), (c[0], c[2]), 1.6 / L), lerp2((a[0], a[2]), (c[0], c[2]), 1 - 1.6 / L)
                    if y0: screen(('screen_lines', 'screen_flow', 'screen_koi')[hi % 3], p, q, y0 + 1.2, top - 1.0, hi % 5, 0.05, 0.3)
                    else:                                 # (at the passage's two mouths: a film)
                        from highmill_screens import film
                        film('ronin' if way > 0 else 'skull', p, q, SPRING + 0.6, top - 0.6, 0.05, 0.3, 1.0)
                        if K.LOD == 0: print('           a film at a mouth: %.1f wide, %.1f high, at %.0f %.0f, way %d' % (L, top - SPRING, p[0], p[1], way))
        # signs on the street side
        if K.LOD < 2:
            for q, b in enumerate(range(b0, b1, 2)):
                w1 = min(deep(side, b), deep(side, b + 1)); s = b * BAY + 0.3; p = at(s, side * (w1 + 0.4), 0); r = frame(s)[2]; t = ('c', 'm', 'a', 'v')[(q + hi) % 4]
                h = min(top - 2, SHOP + 2.2 + 3.0 * (2 + (q * 3 + hi) % 4)); sign((p[0], p[2]), (r[0] * side, r[1] * side), SHOP + 2.0, h, 1.5, 'script_' + t, 220 + hi * 9 + q)
                p = at(s + 1.0, side * (w1 + 2.6), 7.0); glow_lamp(p, (0, -1, 0), 2.2, 32, 70, 15, t)
    # the shops
    if K.LOD == 0:
        for side in (1, -1):
            for b in range(1, BAYS): shop(side, b, (b * 3 + (0 if side > 0 else 2)) % 7, b * 2 + (side > 0))
    # two bridges from gallery to gallery
    if K.LOD == 0:
        import highmill_fine; highmill_fine.passage(); highmill_fine.fronts()
        for s in (0.36 * LENGTH, 0.71 * LENGTH):
            bar('white', s - 1.5, s + 1.5, -HALF + 1.7, HALF - 1.7, GAL - 0.32, GAL)
            for q in (-1.5, 1.5):
                bar('neon_v', s + q - 0.04, s + q + 0.04, -HALF + 1.7, HALF - 1.7, GAL - 0.24, GAL - 0.12)
                with part('p'): across('rail_glass', s + q, -HALF + 1.7, HALF - 1.7, GAL, GAL + 1.05, 1 if q > 0 else -1)
    # the vault: ribs of steel, every second with light under it, glass between
    A = [(-math.pi / 2 + math.pi * i / 8) for i in range(9)] if K.LOD == 0 else [(-math.pi / 2 + math.pi * i / 4) for i in range(5)]
    arch = lambda a, e=0.0: ((HALF + e) * math.sin(a), SPRING + (4.6 + e) * math.cos(a))
    N = 2 * BAYS if K.LOD == 0 else BAYS if K.LOD == 1 else max(4, BAYS // 3)
    s00 = 0.0
    for i in range(N):
        s0, s1 = s00 + (LENGTH - s00) * i / N, s00 + (LENGTH - s00) * (i + 1) / N
        for a, b in zip(A, A[1:]):
            (w0, y0), (w1, y1) = arch(a), arch(b)
            q = [at(s0, w0, y0), at(s1, w0, y0), at(s1, w1, y1), at(s0, w1, y1)]
            if K.LOD == 0:
                with part('p'): poly('vault', q, (0, 1, 0))
            else: poly('vault_far', q, (0, 1, 0))
    if K.LOD == 0:
        for i in range(N + 1):
            s = min(max(LENGTH * i / N, 0.12), LENGTH - 0.12)
            for a, b in zip(A, A[1:]):
                (w0, y0), (w1, y1) = arch(a, -0.05), arch(b, -0.05); (v0, z0), (v1, z1) = arch(a, 0.28), arch(b, 0.28)
                for q, way in ((-0.10, -1), (0.10, 1)):
                    d = frame(s)[1]; poly('fin', [at(s + q, w0, y0), at(s + q, w1, y1), at(s + q, v1, z1), at(s + q, v0, z0)], (d[0] * way, 0, d[1] * way))
                poly('neon_w' if i % 4 == 0 else 'fin', [at(s - 0.10, w0, y0), at(s + 0.10, w0, y0), at(s + 0.10, w1, y1), at(s - 0.10, w1, y1)], (0, -1, 0)); poly('fin', [at(s - 0.10, v0, z0), at(s + 0.10, v0, z0), at(s + 0.10, v1, z1), at(s - 0.10, v1, z1)], (0, 1, 0))
        # three lines of light that wind along under it
        for q, g in enumerate(('neon_c', 'neon_m', 'neon_v')):
            P, O = [], []
            for i in range(97):
                s = 1.0 + (LENGTH - 2.0) * i / 96; a = TAU * (s / 34.0) + TAU * q / 3
                P.append(at(s, 2.0 * math.sin(a), SPRING - 1.2 + 1.3 * math.cos(a * 1.0 + 0.6))); O.append((0.0, 1.0, 0.0))
            ribbon(g, P, O, 0.12, 0.12)
        for i in range(9):
            p = at((i + 0.5) * LENGTH / 9, 0.0, SPRING - 2.6); room_light(*p, 0.8)
            c = 'cmv'[i % 3]; glow_lamp(at((i + 0.2) * LENGTH / 9, 0.0, SPRING - 1.4), (0, -1, 0), 2.4, 34, 74, 18, c)
        for i in range(math.ceil(LENGTH / 5)):
            q = [at(min(i * 5.0 + a, LENGTH), w, 0) for a in (0, 5) for w in (-HALF - 5, HALF + 5)]
            shelter(min(p[0] for p in q), min(p[2] for p in q), max(p[0] for p in q), max(p[2] for p in q), SPRING, 1.5)
    # the ways in: a ring of light you walk through, a wall of writing over it
    if K.LOD < 2:
        for s, way in ((0.0, -1), (LENGTH, 1)):
            M = 40 if K.LOD == 0 else 16; P, O = [], []; p, d, r = frame(s)
            for i in range(M + 1):
                a = TAU * i / M; e = 1.0 / (abs(math.sin(a)) ** 3 + abs(math.cos(a)) ** 3) ** (1 / 3)
                w, y = (HALF + 1.6) * math.sin(a) * e, 7.0 + 9.4 * math.cos(a) * e
                q = at(s, w, y); P.append((q[0] + d[0] * way * 0.9, y, q[2] + d[1] * way * 0.9)); O.append((r[0] * math.sin(a), math.cos(a), r[1] * math.sin(a)))
            ribbon('black', P, O, 1.5, 0.8); ribbon('neon_c' if way < 0 else 'neon_m', [sub(p_, mul(o, 0.45)) for p_, o in zip(P, O)], O, 0.30, 0.12)
            for w in (-HALF - 1.6, HALF + 1.6): q = at(s, w, 0); solid((q[0] - 0.8, 0, q[2] - 0.8), (q[0] + 0.8, 8, q[2] + 0.8))
            for i in (-1, 1): glow_lamp(add(at(s, 2.4 * i, 10.0), (d[0] * way * 2.5, 0, d[1] * way * 2.5)), (d[0] * way * 0.4, -1, d[1] * way * 0.4), 2.6, 34, 72, 18, 'c' if way < 0 else 'm')

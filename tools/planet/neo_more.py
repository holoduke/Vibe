# NEO CITY: NO HOUSE TWICE (2026-12-30, the owner's friend: "same kind of building .. they must be unique"). The designs that took the place of every tower
# that stood in the city a second time; neo_more2.py has the rest. Frame, sets and tools: highmill_lib.py; made by make_neo.py like the others.
# What tells them apart is the outline first - woven, fanned, stepped, folded, pierced, dissolving - then the stuff they are made of (copper, brick, stone,
# terracotta, white steel, coloured glass), and only then the light.
import math, random
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, room_light, solid, add, sub, mul, norm, cross, dot, lerp
from highmill_lib import *
from highmill_neon import circle, media, screen, revolve, ribbon, facet, glow_lamp, wash, sign
from highmill_fine import roof_kit
from neo_towers import guv, ellipse, polar, smooth, nrm3


def pick(*v): return v[min(K.LOD, len(v) - 1)]


# ------------------------------------------------------------------------------------------------ what they share
def hull(g, ring, Y, fl, y0, bay, smooth_=True, flat=False):
    """A body whose outline changes with the height: ring(y) the closed line there (always as many points), Y the heights it is cut at; flat: every piece with its own normal."""
    R = [ring(y) for y in Y]; n = len(R[0]); W = max(R, key=lambda r: sum(math.dist(r[i], r[i - 1]) for i in range(n))); S = [math.dist(W[i], W[(i + 1) % n]) for i in range(n)]; U = [0.0]
    if smooth_: q = round(sum(S) / bay) / sum(S); [U.append(U[-1] + s * q) for s in S]
    else: [U.append(U[-1] + max(1, round(s / bay))) for s in S]
    for k in range(len(Y) - 1):
        A, B = R[k], R[k + 1]; v0, v1 = (Y[k] - y0) / fl, (Y[k + 1] - y0) / fl
        for i in range(n):
            j = (i + 1) % n; p = (at3(A[i], Y[k]), at3(A[j], Y[k]), at3(B[j], Y[k + 1]), at3(B[i], Y[k + 1]))
            quv(g, *p, U[i], U[i + 1], v0, v1, (nrm(A, i), nrm(A, j), nrm(B, j), nrm(B, i)) if smooth_ else None)


def storeys(g, ring, base, fl, n, h=0.18, out=0.3, every=1, deep=None):
    """Every storey's edge round a hull; deep: (every so many, how far out) for the ones that show from afar."""
    for k in range(1, n, every):
        y = base + fl * k; o = deep[1] if deep and k % deep[0] == 0 else out; band(g, ring(y), y - h * 0.5, y + h * 0.5, o, 0.0)


def stand(P, r, h, g='column', wide=None):
    """Round legs under a building, and what stops a walker at them."""
    for p in P:
        cyl(g, (p[0], 0, p[1]), (p[0], h, p[1]), r, pick(14, 6, 4), wide or r, caps=False)
        if K.LOD == 0: solid((p[0] - r, 0, p[1] - r), (p[0] + r, 4, p[1] + r))


def solids(ring, base, top, n, k=0.72):
    """What a flying thing bumps into: boxes one on another, each two crosswise."""
    if K.LOD: return
    for i in range(n):
        a, b = base + (top - base) * i / n, base + (top - base) * (i + 1) / n; R = ring(0.5 * (a + b)); x0, x1, z0, z1 = min(p[0] for p in R), max(p[0] for p in R), min(p[1] for p in R), max(p[1] for p in R)
        cx, cz, hx, hz = 0.5 * (x0 + x1), 0.5 * (z0 + z1), 0.5 * (x1 - x0), 0.5 * (z1 - z0); solid((cx - hx, a, cz - hz * k * 0.7), (cx + hx, b, cz + hz * k * 0.7)); solid((cx - hx * k, a, cz - hz), (cx + hx * k, b, cz + hz))


def plant(kind, x, y, z, h, tone=''):
    """One of the game's own trees or shrubs (engine/garden.h), wherever on the house: real leaves, wind, seasons, its own levels of detail."""
    if K.LOD == 0: p = K.xp((x, y, z)); K.P.col.append('plant %s %.2f %.2f %.2f %.2f out%s' % (kind, *p, h, tone))


SMALL, TALL = ('rowan_shoot', 'beech_shoot', 'hawthorn_bush', 'young_aspen'), ('mountain_birch', 'rowan', 'aspen', 'young_aspen', 'alder', 'mountain_birch')
def treelet(x, y, z, h, seed, g=None):
    """A small tree on a balcony or a roof, h metres high; g 'leaf_p': one in violet, plum or lilac."""
    R = random.Random(seed * 7919 + 13); kind = R.choice(SMALL if h < 3.1 else TALL); plant(kind, x, y - 0.04, z, h * R.uniform(0.9, 1.12), R.choice((' violet', ' violet', ' plum', ' lilac')) if g else '')


def hedge(a, b, y, h, d, seed, g=None):
    """Green along an edge, from a to b (x, z): box, grasses and lavender in drifts."""
    L = math.dist(a, b); R = random.Random(seed * 31 + 5)
    if K.LOD or L < 0.3: return
    n = max(1, round(L / 1.25)); u = R.random() * 9
    for i in range(n):
        t = (i + 0.3 + 0.4 * R.random()) / n; q = math.sin(u + 1.1 * i) + R.random() * 0.6; plant('lavender' if g else 'boxball' if q > 0.5 else 'grass' if q > -0.7 else 'lavender', a[0] + (b[0] - a[0]) * t, y - 0.03, a[1] + (b[1] - a[1]) * t, h * R.uniform(0.75, 1.1), '')


def rail(P, y, closed=True, h=1.05):
    """A glass rail along an edge."""
    if K.LOD: return
    Q = list(zip(P, P[1:] + P[:1])) if closed else list(zip(P, P[1:]))
    with part('p'):
        for a, b in Q: quad('rail_glass', at3(a, y), at3(b, y), at3(b, y + h), at3(a, y + h))
        for a, b in Q: beam('metal_l', at3(a, y + h), at3(b, y + h), (0, 1, 0), 0.06, 0.05, back=True)


def washes(r, k, c, n=4, reach=80, turn=0.0):
    for i in range(n if K.LOD == 0 else 0): a = TAU * i / n + turn; wash(polar(r, a, 0.4), (-0.03 * math.sin(a), 1, -0.03 * math.cos(a)), k, 16, 40, reach, c[i % len(c)])


# ------------------------------------------------------------------------------------------------ THE BASKET, 132 m
def weave():
    """A basket of copper: broad bands go round it over one post and under the next, dark glass behind."""
    base, fl, n = 11.0, 4.0, 38; top = base + fl * n; P = rounded(21.0, 14.0, 8.0, pick(6, 3, 1)); H = 8.0; N = 14
    ring = lambda y: P
    wall_uv('glass_k', P, base, top, 1.5, 0, n, smooth=True); lid('soffit_d', P, base, up=False); roof(P, top)
    L = [0.0]; [L.append(L[-1] + math.dist(P[i], P[(i + 1) % len(P)])) for i in range(len(P))]; Q = resample(P, pick(N * 8, N * 4, N * 2)); m = len(Q)
    out = [nrm(resample(P, m), i) for i in range(m)]
    for k in range(int((top + 10 - base) / H) + 1):       # a course: half of it stands before a post, half behind
        y0, y1 = base - 1.2 + H * k, base - 1.2 + H * k + 5.4; ph = math.pi * (k % 2)
        d = [1.55 + 1.15 * math.sin(TAU * N * i / (2 * m) * 1.0 + ph) for i in range(m)]
        for i in range(m):
            j = (i + 1) % m; a, b = Q[i], Q[j]; oa, ob = out[i], out[j]; A = (a[0] + oa[0] * d[i], a[1] + oa[2] * d[i]); B = (b[0] + ob[0] * d[j], b[1] + ob[2] * d[j]); A1, B1 = ((a[0] + oa[0] * (d[i] - 0.35), a[1] + oa[2] * (d[i] - 0.35)), (b[0] + ob[0] * (d[j] - 0.35), b[1] + ob[2] * (d[j] - 0.35)))
            quad('copper', at3(A, y0), at3(B, y0), at3(B, y1), at3(A, y1))
            if K.LOD < 2: poly('copper', [at3(A, y1), at3(B, y1), at3(B1, y1), at3(A1, y1)], (0, 1, 0)); poly('copper', [at3(A, y0), at3(B, y0), at3(B1, y0), at3(A1, y0)], (0, -1, 0))
            if y1 > top: poly('copper', [at3(B1, y0), at3(A1, y0), at3(A1, y1), at3(B1, y1)], mul(oa, -1))
            if K.LOD == 0:                                # (the sheets' seams, and a line of light under every second course)
                if i % 4 == 0: beam('bronze', add(at3(A, y0), mul(oa, 0.0)), add(at3(A, y1), mul(oa, 0.0)), oa, 0.07, 0.05)
                if k % 2 == 0: beam('neon_a', at3(A1, y0 + 0.02), at3(B1, y0 + 0.02), (0, -1, 0), 0.10, 0.05)
    if K.LOD < 2:
        for i in range(0, m, m // N):                     # the posts it is woven round
            p, o = Q[i], out[i]; q = (p[0] + o[0] * 1.35, p[1] + o[2] * 1.35); cyl('metal_b', (q[0], 0 if K.LOD == 0 else base, q[1]), (q[0], top + 9.0, q[1]), 0.42, pick(8, 4), caps=False)
            if K.LOD == 0: solid((q[0] - 0.45, 0, q[1] - 0.45), (q[0] + 0.45, 4, q[1] + 0.45))
    band('crown_a', P, top + 1.6, top + 3.4, 0.1, -0.1)
    if K.LOD < 2: plant_room(8.0, 5.0, top, 4.0); roof_kit(P, top, (8.0, 5.0), 31)
    lobby(resample(offset(P, -2.4), 26), base - 0.5, (7.0, 4.2), door_sides=(0.0, 0.5), seed=31); solids(ring, base, top, 1)
    washes(30, 1.7, 'a', 4, 70, 0.785)


# ------------------------------------------------------------------------------------------------ THE BAMBOO, 178 m
def bamboo():
    """Five green canes out of one root, each cut off slantwise at a height of its own, a ring of light at every joint."""
    C = ((0.0, -1.0, 8.4, 164.0, 0.6), (11.0, 6.5, 6.8, 132.0, 2.0), (-9.5, 9.0, 6.6, 112.0, 4.0), (-9.5, -10.0, 6.9, 146.0, 5.2), (9.5, -10.0, 6.0, 92.0, 1.2)); base = 9.0; step = 15.2; fl = 3.8
    Q = rounded(19.5, 19.5, 9.0, pick(8, 4, 2)); lid('soffit', Q, base - 0.4, up=False); band('white', Q, base - 0.5, base + 0.5, 0.4, -0.3); lid('terrace', Q, base + 0.2)
    for i, (x, z, r, H, a0) in enumerate(C):
        m = pick(32, 12, 7); n = int((H - base) / step)
        with move(x, 0, z):
            for k in range(n):                            # an internode: a hand narrower in its middle than at its joints
                y0, y1 = base + step * k, base + step * (k + 1); e = 0.35
                Y = [y0 + (y1 - y0) * t for t in pick((0, 0.12, 0.3, 0.5, 0.7, 0.88, 1), (0, 0.5, 1), (0, 1))]; revolve('glass_t', [(r + e * abs(2 * (y - y0) / step - 1) ** 2.4 - e * 0.4, y) for y in Y], m, (round(TAU * r / 1.45), fl, base))
                revolve('ivory', [(r - 0.1, y1 - 0.75), (r + 0.62, y1 - 0.35), (r + 0.72, y1), (r + 0.62, y1 + 0.35), (r - 0.1, y1 + 0.75)], m)
                if K.LOD < 2: revolve('neon_g', [(r + 0.74, y1 - 0.13), (r + 0.80, y1), (r + 0.74, y1 + 0.13)], m)
                if K.LOD == 0:
                    with part('p'):
                        for q in range(1, 4): y = y0 + fl * q; revolve('metal_l', [(r - 0.1, y - 0.07), (r + 0.18, y - 0.07), (r + 0.18, y + 0.07), (r - 0.1, y + 0.07)], m)
                    for q in range(0, m, 3): o = polar(1.0, TAU * q / m, 0); beam('fin', add(mul(o, r - 0.1), (0, y0 + 0.7, 0)), add(mul(o, r - 0.1), (0, y1 - 0.7, 0)), o, 0.10, 0.36)
            y0 = base + step * n; lid('roof', circle(r - 0.4, m), y0 + 0.8)      # the cut: a sleeve of glass with a slanting lip
            cut = lambda a: y0 + 9.0 + 6.0 * math.cos(a - a0)
            for q in range(m):
                a, b = TAU * q / m, TAU * (q + 1) / m; p = [polar(r, a, y0 + 0.7), polar(r, b, y0 + 0.7), polar(r, b, cut(b)), polar(r, a, cut(a))]; n0, n1 = polar(1, a, 0), polar(1, b, 0)
                quv('glass_t', *p, q * 0.8, q * 0.8 + 0.8, n * 4, (cut(a) - base) / fl, (n0, n1, n1, n0)); I = [polar(r - 0.45, a, y0 + 0.7), polar(r - 0.45, b, y0 + 0.7), polar(r - 0.45, b, cut(b)), polar(r - 0.45, a, cut(a))]; poly('white_u', I, mul(n0, -1))
                poly('neon_g' if K.LOD < 2 else 'crown_c', [p[3], p[2], I[2], I[3]], (0, 1, 0)); poly('ivory', [add(p[3], add(mul(n0, 0.12), (0, -0.9, 0))), add(p[2], add(mul(n1, 0.12), (0, -0.9, 0))), add(p[2], mul(n1, 0.12)), add(p[3], mul(n0, 0.12))], n0)
            if K.LOD == 0: solid((-r * 0.95, base, -r * 0.5), (r * 0.95, y0 + 4, r * 0.5)); solid((-r * 0.5, base, -r * 0.95), (r * 0.5, y0 + 4, r * 0.95)); solid((-r * 0.72, base, -r * 0.72), (r * 0.72, y0 + 4, r * 0.72))
    for i in range(22): a = TAU * i / 22; treelet(17.0 * math.sin(a), base + 0.2, 17.0 * math.cos(a), 3.2 + (i * 7 % 5) * 0.4, 300 + i) if i % 11 else None
    rail(offset(Q, -0.4), base + 0.4)
    stand([(p[0], p[1]) for p in resample(offset(Q, -1.6), 12)], 0.40, base - 0.4, 'white'); lobby(resample(offset(Q, -4.2), 26), base - 0.5, (6.0, 6.0), door_sides=(0.0, 0.5), seed=32)
    if K.LOD == 0: solid((-19, base - 0.5, -19), (19, base + 0.2, 19))
    washes(24, 1.8, 'g', 4, 90)


# ------------------------------------------------------------------------------------------------ THE GINKGO, 122 m
def fan():
    """A ginkgo's leaf: narrow at its stalk, wide at its head, gold ribs that part as they climb, a notch in the middle of its rim."""
    base, fl = 10.0, 4.0; m = pick(32, 16, 8); X = [-1 + 2 * i / m for i in range(m + 1)]; T = pick([i / 14 for i in range(15)], [i / 6 for i in range(7)], [0, 0.4, 0.75, 1])
    head = lambda u: 156.0 + 13.0 * (1 - u * u) - 13.0 * math.exp(-(u / 0.13) ** 2) * (1 if K.LOD < 2 else 0.6)
    half = lambda t: 8.5 + 13.5 * t ** 1.7
    deep = lambda u, t: (3.0 + 6.4 * math.sqrt(max(0.0, 1 - u * u * 0.97))) * (1 - 0.28 * t)
    pt = lambda u, t, s: (u * half(t), base + (head(u) - base) * t, s * deep(u, t))
    def out(u, t, s): e = 0.02; a, b = pt(max(u - e, -1), t, s), pt(min(u + e, 1), t, s); c, d = pt(u, max(t - e, 0), s), pt(u, min(t + e, 1), s); return norm(mul(cross(sub(b, a), sub(d, c)), s))
    for s in (1, -1):
        for i in range(m):
            for k in range(len(T) - 1):
                c = [(X[i], T[k]), (X[i + 1], T[k]), (X[i + 1], T[k + 1]), (X[i], T[k + 1])]; p = [pt(u, t, s) for u, t in c]
                guv('glass_h', p, [(u * 14, (q[1] - base) / fl) for (u, t), q in zip(c, p)], (0, 0.0, s), [out(u, t, s) for u, t in c])
    for s in (1, -1):                                     # its two edges, and the rim
        for k in range(len(T) - 1): a, b, c, d = pt(s, T[k], -1), pt(s, T[k], 1), pt(s, T[k + 1], 1), pt(s, T[k + 1], -1); poly('gold', [a, b, c, d], (s, -0.3, 0))
    for i in range(m): poly('louvre', [pt(X[i], 1, 1), pt(X[i + 1], 1, 1), pt(X[i + 1], 1, -1), pt(X[i], 1, -1)], (0, 1, 0))
    N = pick(24, 10, 4)
    for s in (1, -1):
        R = pick(X, X, X[::2]); w = pick(0.24, 0.45, 0.8)
        for u in R: P = [pt(u, i / N, s) for i in range(N + 1)] + [add(pt(u, 1, s), (0, 2.2, 0))]; ribbon('gold', P, [out(u, min(i / N, 1), s) for i in range(N + 2)], w, 1.3)
        E = [add(pt(-1 + 2 * i / (2 * m), 1, s), (0, 1.0, 0.3 * s)) for i in range(2 * m + 1)]; ribbon('crown_a', E, [(0, 0, s)] * len(E), 1.5, 0.5)
    if K.LOD == 0:
        for k in range(1, 28):                            # the storeys' edges between the ribs
            y = base + fl * k
            for s in (1, -1):
                for i in range(m):
                    ta, tb = (y - base) / (head(X[i]) - base), (y - base) / (head(X[i + 1]) - base)
                    if max(ta, tb) > 0.99: continue
                    beam('metal_b', pt(X[i], ta, s), pt(X[i + 1], tb, s), (0, 0, s), 0.15, 0.35)
    E = [(pt(u, 0, 1)[0], pt(u, 0, 1)[2]) for u in X] + [(pt(u, 0, -1)[0], pt(u, 0, -1)[2]) for u in reversed(X)]; lid('soffit', E, base, up=False)
    band('gold', E, base - 0.3, base + 0.3, 0.6, -0.2)
    for i in range(10):                                   # it stands on its ribs: they come down as legs, closer together
        a = TAU * (i + 0.5) / 10; p, q = (12.5 * math.sin(a), 10.0 * math.cos(a)), (7.0 * math.sin(a), 7.0 * math.cos(a)); cyl('gold', (p[0], 0, p[1]), (q[0], base, q[1]), 0.34, pick(10, 5, 3), 0.5, caps=False)
        if K.LOD == 0: solid((p[0] - 0.7, 0, p[1] - 0.7), (p[0] + 0.7, 2.6, p[1] + 0.7))
    lobby(resample(ellipse(7.6, 6.6, 24), 16), base - 0.3, (3.2, 2.6), door_sides=(0.0, 0.5), seed=33)
    if K.LOD == 0:
        for k in range(4): a, b = base + 27 * k, base + 27 * (k + 1); h = half(k / 4 + 0.1); solid((-h, a, -7), (h, min(b, 114), 7))
        for x in (-9, 9): wash((x, 0.4, 15.0), (x * 0.012, 1, -0.05), 1.9, 18, 46, 90, 'a'); wash((x, 0.4, -15.0), (x * 0.012, 1, 0.05), 1.9, 18, 46, 90, 'a')


# ------------------------------------------------------------------------------------------------ THE CROWN OF STONE, 226 m
def deco():
    """An old idea of the future: pale stone that steps back six times, piers that run past every step, gold sunbursts, a needle of gold on top."""
    base = 10.0; tiers = ((22.0, 58.0), (18.0, 104.0), (14.2, 142.0), (10.6, 172.0), (7.2, 192.0), (4.2, 204.0)); y0 = 0.0; fl = 4.0; b0 = base
    for q, (h, y1) in enumerate(tiers):
        c = h * 0.24; P = [(h - c, h), (h - c, h - c * 0.6), (h, h - c * 0.6), (h, -h + c * 0.6), (h - c, -h + c * 0.6), (h - c, -h), (-h + c, -h), (-h + c, -h + c * 0.6), (-h, -h + c * 0.6), (-h, h - c * 0.6), (-h + c, h - c * 0.6), (-h + c, h)]
        n = round((y1 - b0) / fl); lo = b0 if q == 0 else tiers[q - 1][1] - 0.5
        wall_uv('glass_k', P, b0, y1, 1.7, 0, n)
        lid('terrace' if q < 5 else 'roof', P, y1); 
        if q == 0: lid('soffit_d', P, base, up=False)
        if K.LOD == 2: band('stone', P, y1 - 3.0, y1 + 1.0, 0.5, 0.0); band('stone', P, b0, b0 + 2.0, 0.5, 0.0)
        for i in range(12):                               # the piers: every second one runs on over the step's edge
            a, b = P[i], P[(i + 1) % 12]; L = math.dist(a, b); o = nrm3(a, b); k = max(1, round(L / pick(1.7, 3.4, 6.0)))
            for j in range(k + 1):
                p = lerp2(a, b, j / k); tall = j % 2 == 0; end = y1 + (3.6 - q * 0.3 if tall else 1.4); w = pick(0.55 if tall else 0.30, 0.8, 1.6)
                f0 = b0 + 0.6 if q == 0 else lo; beam('stone', at3(p, 0.0 if q == 0 else lo), at3(p, end), o, w, 0.75 if tall else 0.45, back=True)
                if tall:                                  # (lit from its own step at night: the light on the stone, strong at the foot, fading upward - from any distance)
                    for g, u0, u1 in (('flood_a', 0.0, 5.0), ('flood_b', 5.0, 11.0), ('flood_c', 11.0, 19.0)): z = f0 + u1 * (0.6 if q > 3 else 1.0); beam(g, at3(p, f0 + u0 * (0.6 if q > 3 else 1.0)), at3(p, min(z, y1 - 1.0)), o, w + 0.02, 0.77) if f0 + u0 < y1 - 3 else None
                if K.LOD == 0 and tall and L > 4: beam('gold', add(at3(p, end - 2.6), mul(o, 0.75)), add(at3(p, end + 0.25), mul(o, 0.75)), o, 0.24, 0.12)
            if K.LOD == 0:
                for s in range(n): y = b0 + fl * s; beam('spandrel', at3(a, y + 0.35), at3(b, y + 0.35), o, 1.25, 0.12); beam('stone', at3(a, y + 1.0), at3(b, y + 1.0), o, 0.12, 0.22) if s % 4 == 0 else None
            if L > h and K.LOD < 2:                       # a sunburst under the step, in the middle of every broad side
                e = mid(a, b); t = ((b[0] - a[0]) / L, (b[1] - a[1]) / L); r = h * 0.34; c0 = y1 - r - 1.5; at = lambda u, y, d: (e[0] + t[0] * u + o[0] * d, y, e[1] + t[1] * u + o[2] * d)
                for g in range(9 if K.LOD == 0 else 5): A = math.pi * (g + 0.5) / (9 if K.LOD == 0 else 5); beam('gold', at(0.14 * r * math.cos(A), c0 + 0.14 * r * math.sin(A), 0.76), at(r * math.cos(A), c0 + r * math.sin(A), 0.76), o, pick(0.34, 0.6), 0.16)
                beam('gold', at(-r, c0, 0.76), at(r, c0, 0.76), o, 0.35, 0.2)
        band('gold', P, y1 + 0.5, y1 + 0.95, 0.62, 0.0) if K.LOD < 2 else None
        band('crown_a', P, y1 - 1.1, y1 - 0.1, 0.10, 0.0)
        if K.LOD == 0:
            for j, (x, z) in enumerate(((h - 1.2, h - c), (-h + 1.2, h - c), (h - 1.2, -h + c), (-h + 1.2, -h + c))): up_light((x * 0.98, y1 + 0.3, z), (-x * 0.004, 1, -z * 0.004), 1.0, 20, 50, 34) if q < 5 else None
            if q < 3:
                for j in range(8): a = TAU * (j + 0.5) / 8; r = h - 1.5; x, z = max(-r, min(r, 1.4 * r * math.sin(a))), max(-r, min(r, 1.4 * r * math.cos(a))); treelet(x * 0.97, y1, z * 0.80, 2.4, 330 + q * 9 + j)
            solid((-h, b0, -h), (h, y1, h))
        b0 = y1
    y = 204.0                                             # the needle: gold fins that close to a point
    revolve('crown_a', [(3.0, y), (2.6, y + 4.0), (1.5, y + 7.0)], pick(24, 12, 6))
    for i in range(pick(12, 8, 4)): o = polar(1.0, TAU * i / pick(12, 8, 4), 0); ribbon('gold', [add(mul(o, r), (0, y + e, 0)) for r, e in ((3.4, 0), (3.1, 4.5), (1.9, 8.0), (0.8, 12.0), (0.25, 19.0))], [o] * 5, 0.30, 0.5)
    mast(0, 0, y + 12, y + 34, 0.32)
    band('stone', rounded(22.4, 22.4, 1.0, 1), base - 1.6, base, 0.3, -3.0)
    lobby(resample(rounded(18.6, 18.6, 2.0, 3), 30), base - 1.4, (7.0, 7.0), door_sides=(0.0, 0.5), seed=34)
    washes(27, 2.4, 'aw', 4, 70)


# ------------------------------------------------------------------------------------------------ THE STANDING WOOD, 112 m
def forest():
    """Flats in a wood that stands on end: every home has a white tray before it, no two over each other, and in every tray its own trees."""
    base, fl, n = 8.0, 3.5, 35; top = base + fl * n; P = rounded(25.0, 9.5, 5.0, pick(6, 3, 1)); R = random.Random(35)
    wall_uv('flats', P, base, top, 1.9, 0, n, smooth=True); lid('soffit', P, base, up=False); roof(P, top, 'terrace')
    for s in (1, -1):                                     # the trays: 5.5 to 9 m long, a metre and a half to three deep, each storey begun somewhere else
        for k in range(n):
            y = base + fl * k; x = -25.0 + R.uniform(-2, 3)
            while x < 22.0:
                L = R.uniform(5.4, 9.0); d = R.uniform(1.6, 3.6); x1 = min(x + L, 27.0)
                if R.random() < 0.90 and x1 - x > 3 and (K.LOD < 2 or (k % 2 == 0)):
                    z0 = 9.4 * s; z1 = (9.5 + d) * s; lo, hi = (min(z0, z1), max(z0, z1)); w = lambda u, v, h0, h1, g='white': box(g, (u[0], h0, min(u[1], v[1])), (v[0], h1, max(u[1], v[1])), skip='')
                    e = 1.0 if K.LOD < 2 else fl * 0.75
                    box('white', (x, y - 0.24, lo), (x1, y + pick(0.02, 0.62, e), hi), skip='')
                    if K.LOD == 0:
                        box('white', (x, y, z1 - 0.14 * s if s > 0 else z1), (x1, y + 0.62, z1 if s > 0 else z1 + 0.14), skip='y'); [box('white', (u, y, lo), (u + 0.14, y + 0.62, hi), skip='y') for u in (x, x1 - 0.14)]
                        box('soil', (x + 0.14, y, z1 - 0.85 if s > 0 else z1 + 0.14), (x1 - 0.14, y + 0.48, z1 - 0.14 if s > 0 else z1 + 0.85), skip='y')
                        if K.LOD == 0:
                            with part('p'): beam('metal_l', (x, y + 1.05, z1 - 0.07 * s), (x1, y + 1.05, z1 - 0.07 * s), (0, 1, 0), 0.05, 0.05, back=True)
                            if k % 3 == 0: box('led', (x + 0.4, y - 0.28, z1 - 0.5 * s - 0.03), (x1 - 0.4, y - 0.24, z1 - 0.5 * s + 0.03), skip='')
                            if R.random() < 0.5: box('desk', (x + 1.6, y + 0.02, 9.9 * s - 0.4), (x + 2.6, y + 0.74, 9.9 * s + 0.4), skip='y')
                        hedge((x + 0.3, z1 - 0.5 * s), (x1 - 0.3, z1 - 0.5 * s), y + 0.45, 0.65, 0.5, k * 41 + int(x * 3))
                        for t in range(1 if d < 2 else 2): treelet(x + (x1 - x) * (0.25 + 0.5 * t) + R.uniform(-0.5, 0.5), y + 0.4, z1 - 0.65 * s, R.uniform(2.9, 4.2) + (1.6 if d > 2.4 else 0), k * 97 + int(x * 7) + t + (500 if s < 0 else 0))
                    elif K.LOD == 2: box('leaf', (x + 0.4, y + e, lo + 0.2), (x1 - 0.4, y + e + 2.0, hi), skip='y')
                x = x1 + R.uniform(0.4, 2.4)
    if K.LOD < 2:
        for i in range(26): a = TAU * i / 26; treelet(21.5 * math.sin(a), top + 0.2, 6.5 * math.cos(a), 4.0 + (i * 5 % 7) * 0.35, 900 + i)
        plant_room(7.0, 3.2, top, 3.4)
    else: box('leaf', (-21, top, -7), (21, top + 3.5, 7), skip='y')
    band('white', P, base - 0.5, base + 0.3, 0.6, -0.2); band('neon_g', P, base - 0.62, base - 0.5, 0.4, 0.2, bottom=True) if K.LOD == 0 else None
    stand(resample(offset(P, -0.9), 14), 0.36, base, 'white'); lobby(resample(offset(P, -2.6), 24), base - 0.4, (6.0, 2.6), door_sides=(0.0, 0.5), seed=35)
    if K.LOD == 0: solid((-26, base, -12), (26, top, 12)); [wash((x, 0.4, 15.5 * s), (0, 1, -0.04 * s), 1.4, 18, 46, 60, 'g') for x in (-14, 14) for s in (1, -1)]


# ------------------------------------------------------------------------------------------------ THE VASE, 98 m
def vase():
    """Turned on a wheel: full at the foot, a waist a third of the way up, a wide lip; forty white ribs follow the curve, a garden lies in the bowl."""
    base, H, fl = 7.0, 92.0, 3.8; r = lambda y: (lambda t: 11.6 - 5.0 * math.sin(math.pi * min(t / 0.86, 1.0)) ** 1.5 + 3.0 * smooth(0.55, 1.0, t))(max(0.0, min(1.0, (y - base) / (H - base))))
    Y = [base + (H - base) * i / pick(26, 11, 5) for i in range(pick(26, 11, 5) + 1)]; m = pick(60, 30, 12)
    revolve('glass_s', [(r(y), y) for y in Y], m, (60, fl, base)); lid('soffit', circle(r(base), 36), base, up=False)
    N = pick(40, 20, 10); T = [base - 6.8 + (H + 5.5 - base + 6.8) * i / pick(44, 18, 7) for i in range(pick(44, 18, 7) + 1)]
    for i in range(N):                                    # (the ribs start on the paving and end over the lip, bent outward)
        a = TAU * i / N; o = polar(1.0, a, 0.0); P = [add(mul(o, r(y) + 0.40 + 1.5 * max(0.0, (base - y) / 7.0) ** 1.5 + 1.6 * max(0.0, (y - H) / 5.5) ** 1.4), (0, y, 0)) for y in T]
        ribbon('white', P, [o] * len(P), pick(0.26, 0.42, 0.9), 0.95, 'neon_v' if i % 5 == 0 and K.LOD < 2 else None, 0.10)
        if K.LOD == 0 and i % 2 == 0: q = P[0]; solid((q[0] - 0.35, 0, q[2] - 0.35), (q[0] + 0.35, 3, q[2] + 0.35)) if i % 20 else None
    if K.LOD == 0:
        for k in range(1, 23): y = base + fl * k; e = r(y); revolve('metal_l', [(e - 0.05, y - 0.08), (e + 0.30, y - 0.08), (e + 0.30, y + 0.08), (e - 0.05, y + 0.08)], m)
    R = r(H); revolve('white', [(R - 0.1, H - 0.4), (R + 0.9, H), (R + 0.9, H + 0.4), (R - 0.5, H + 0.6), (R - 0.6, H - 1.2)], m); lid('terrace', circle(R - 0.5, 36), H - 1.2); revolve('crown_v', [(R + 0.05, H - 3.2), (R + 0.05, H - 1.0)], m)
    for i in range(16): a = TAU * i / 16 + 0.2; e = (4.0 + (i * 7 % 6)) * 1.25; treelet(e * math.sin(a), H - 1.2, e * math.cos(a), 3.0 + (i * 3 % 5) * 0.6, 360 + i)
    rail(circle(R - 0.7, 30), H - 0.2)
    lobby(resample(circle(9.6, 24), 20), base - 0.3, (3.4, 3.4), door_sides=(0.0, 0.5), seed=36); solids(lambda y: circle(r(y), 12), base, H, 6); washes(17.5, 1.8, 'v', 4, 60, 0.785)


# ------------------------------------------------------------------------------------------------ THE FOLDED PAPER, 146 m
def origami():
    """A sheet folded into diamonds and stood on end: no wall of it is upright, every facet mirrors another piece of sky."""
    base, fl, n = 10.0, 4.0, 33; top = base + fl * n; h, d, c = 16.8, 2.9, 12.0; q = 5 if K.LOD < 2 else 3; rows = int((top - base) / c); c = (top - base) / rows
    C = []                                                # the closed line at rest: q pieces a side
    for s in range(4): a = TAU * s / 4; f = (math.sin(a), math.cos(a)); t = (f[1], -f[0]); C += [(f[0] * h + t[0] * h * (-1 + 2 * i / q), f[1] * h + t[1] * h * (-1 + 2 * i / q)) for i in range(q)]
    m = len(C); O = [(p[0] / max(abs(p[0]), abs(p[1])), p[1] / max(abs(p[0]), abs(p[1]))) for p in C]; V = lambda i, k: (lambda p, o, e: (p[0] + o[0] * e, base + c * k, p[1] + o[1] * e))(C[i % m], O[i % m], d * (0.5 if (i % m + k) % 2 else -0.5))
    for k in range(rows):
        for i in range(m):
            a, b, e, f = V(i, k), V(i + 1, k), V(i + 1, k + 1), V(i, k + 1); g = ('glass', 'glass_b', 'glass_s')
            for w, tr in enumerate(((a, b, e), (a, e, f)) if (i + k) % 2 else ((a, b, f), (b, e, f))): facet(g[(w + i + k // 2) % 3 if (i * 5 + k * 3) % 7 else 2], *tr, 1.5, fl, base)
            if K.LOD < 2:
                w = pick(0.22, 0.4); out = norm((0.5 * (a[0] + e[0]), 0, 0.5 * (a[2] + e[2]))); x, y = (a, e) if (i + k) % 2 else (b, f); ribbon('white', [x, y], [out, out], w, 0.26); ribbon('white', [a, b], [out, out], w, 0.26); ribbon('white', [a, f], [out, out], w, 0.26, 'neon_c' if (i % q == 0) else None, 0.14)
    E = [(V(i, 0)[0], V(i, 0)[2]) for i in range(m)]; lid('soffit_d', E, base, up=False); F = [(V(i, rows)[0], V(i, rows)[2]) for i in range(m)]; lid('roof', F, top)
    for i in range(m):                                    # the head: one more row of folds, open, lit from within
        a, b, e, f = V(i, rows), V(i + 1, rows), V(i + 1, rows + 1), V(i, rows + 1); e, f = lerp(b, e, 0.62), lerp(a, f, 0.62); o = norm((a[0] + b[0], 0, a[2] + b[2])); poly('crown_c' if i % 2 else 'crown_v', [a, b, e, f], o); poly('white_u', [a, b, e, f], mul(o, -1))
    for i in range(0, m, 1):                              # it stands on its lower folds' points
        if (i % m) % 2 == 0 or K.LOD == 2: continue
        p = V(i, 0); cyl('white', (p[0] * 0.93, 0, p[2] * 0.93), p, 0.42, pick(10, 5), 0.30, caps=False)
        if K.LOD == 0: solid((p[0] * 0.93 - 0.5, 0, p[2] * 0.93 - 0.5), (p[0] * 0.93 + 0.5, 3, p[2] * 0.93 + 0.5))
    if K.LOD < 2: plant_room(6.0, 6.0, top, 4.5)
    lobby(resample(rounded(12.0, 12.0, 1.5, 3), 24), base - 0.4, (5.0, 5.0), door_sides=(0.0, 0.5), seed=37); solids(lambda y: rounded(h, h, 1.0, 1), base, top, 1); washes(24, 2.2, 'cv', 4, 84, 0.785)


# ------------------------------------------------------------------------------------------------ THE MACHINE, 143 m
def rack():
    """Where the city thinks: forty black drawers in a frame of steel, each full of small lights, warm air going up over it. No windows but at two storeys."""
    R = random.Random(38); h, base, u, n = 11.0, 9.0, 3.2, 40; top = base + u * n
    for x in (-1, 1):
        for z in (-1, 1): box('metal_d', (x * (h + 0.2) - 0.6, 0, z * (h + 0.2) - 0.6), (x * (h + 0.2) + 0.6, top + 3.0, z * (h + 0.2) + 0.6)); box('neon_c' if x * z > 0 else 'neon_g', (x * (h + 0.86) - 0.06, 2.0, z * (h + 0.86) - 0.06), (x * (h + 0.86) + 0.06, top + 3.0, z * (h + 0.86) + 0.06)) if K.LOD < 2 else None
    if K.LOD == 0: [solid((x * 11.2 - 0.7, 0, z * 11.2 - 0.7), (x * 11.2 + 0.7, 5, z * 11.2 + 0.7)) for x in (-1, 1) for z in (-1, 1)]
    if K.LOD == 2: box('fin_d', (-h, base, -h), (h, top, h)); [band('screen_lines', rounded(h, h, 0.1, 1), base + 12 * k + 3, base + 12 * k + 6, 0.1, 0.0) for k in range(8)]
    for k in range(n if K.LOD < 2 else 0):
        y = base + u * k; room = k in (9, 10, 20, 21, 31, 32); e = 0.0 if room else R.choice((0.0, 0.0, 0.25, 0.6)); q = h - 0.6 + e
        if room: P = rounded(h - 0.9, h - 0.9, 0.1, 1); wall_uv('glass_h', P, y, y + u, 1.6, 0, 1); continue
        box('fin_d' if k % 3 else 'black', (-q, y + 0.12, -q), (q, y + u - 0.12, q), skip='')
        for s in range(4):
            with move(0, 0, 0, 90.0 * s):
                kind = R.randrange(4); f = q + 0.02
                if K.LOD == 1: box(('neon_c', 'neon_g', 'neon_a', 'neon_c')[R.randrange(4)], (-q * R.uniform(0.3, 0.9), y + 1.2, f - 0.1), (q * R.uniform(0.3, 0.9), y + 1.7, f + 0.05), skip='z', fine=False) if kind % 2 else None; continue
                if kind == 0:                             # a grille, a handle at each side
                    for i in range(6): box('metal_d', (-q + 1.4, y + 0.45 + i * 0.4, f - 0.1), (q - 1.4, y + 0.62 + i * 0.4, f + 0.16), skip='z')
                elif kind == 1:                           # rows of small lights, most of them one colour, some another
                    for r_ in range(3):
                        for i in range(26):
                            if R.random() < 0.38: continue
                            g = 'neon_c' if R.random() < 0.72 else 'neon_g' if R.random() < 0.6 else 'neon_a' if R.random() < 0.7 else 'neon_m'; x = -q + 1.6 + i * (2 * q - 3.2) / 25; quad(g, (x - 0.13, y + 0.7 + r_ * 0.8, f + 0.03), (x + 0.13, y + 0.7 + r_ * 0.8, f + 0.03), (x + 0.13, y + 0.88 + r_ * 0.8, f + 0.03), (x - 0.13, y + 0.88 + r_ * 0.8, f + 0.03))
                elif kind == 2: media('screen_lines', (-q + 1.2, y + 0.6, f + 0.04), (q - 1.2, y + 0.6, f + 0.04), (q - 1.2, y + u - 0.6, f + 0.04), (-q + 1.2, y + u - 0.6, f + 0.04), 70 + k * 4 + s, 2 * q - 2.4, u - 1.2)
                else:                                     # big wheels that blow the warm air out
                    quad('metal_d', (-q + 1.4, y + 0.6, f), (q - 1.4, y + 0.6, f), (q - 1.4, y + u - 0.6, f), (-q + 1.4, y + u - 0.6, f))
                    for i in range(5):
                      with part('p'): x = -q + 2.6 + i * (2 * q - 5.2) / 4; cyl('metal_l', (x, y + u / 2, f - 0.05), (x, y + u / 2, f + 0.10), 1.12, 20); cyl('black', (x, y + u / 2, f + 0.10), (x, y + u / 2, f + 0.12), 0.98, 20); [beam('metal_d', (x + 0.15 * math.cos(a), y + u / 2 + 0.15 * math.sin(a), f + 0.12), (x + 0.95 * math.cos(a + 0.5), y + u / 2 + 0.95 * math.sin(a + 0.5), f + 0.12), (0, 0, 1), 0.3, 0.04) for a in [TAU * j / 5 for j in range(5)]]
                for x in (-q + 0.7, q - 0.7): box('metal_l', (x - 0.12, y + 0.7, f), (x + 0.12, y + u - 0.7, f + 0.22), skip='z')
    if K.LOD == 0:                                        # the cables: bundles down two of its corners, clamped every drawer
        for s, a in ((1, 1), (-1, -1)):
            for i in range(9): x, z = s * (h + 0.95 + 0.28 * (i % 3)), a * (h - 1.0 - 0.32 * (i // 3) - 0.3 * (i % 2)); cyl(('black', 'fin_d', 'pod_t', 'pod_o', 'black')[i % 5], (x, 0.0, z), (x, top + 1.0, z), 0.13, 6, caps=False)
            for k in range(0, n, 2): box('metal_l', (min(s * h, s * (h + 1.75)), base + u * k, a * (h - 1.4) - 1.0), (max(s * h, s * (h + 1.75)), base + u * k + 0.18, a * (h - 1.4) + 1.0), skip='')
    box('metal_d', (-h - 0.4, top, -h - 0.4), (h + 0.4, top + 0.8, h + 0.4)); y = top + 0.8
    for x in (-5.2, 0.0, 5.2):                            # its breath: nine cooling towers
        for z in (-5.2, 0.0, 5.2):
            m = pick(24, 12, 6); 
            with move(x, 0, z): revolve('metal_l', [(2.3, y), (1.7, y + 2.6), (2.0, y + 4.6)], m); revolve('crown_c', [(1.95, y + 4.6), (1.2, y + 3.9)], m); lid('black', circle(1.7, 12), y + 3.8)
    band('crown_c', rounded(h + 0.4, h + 0.4, 0.05, 1), top + 0.15, top + 0.65, 0.06, 0.0)
    lid('soffit_d', rounded(h, h, 0.05, 1), base, up=False); lobby(resample(rounded(9.2, 9.2, 1.0, 2), 22), base - 0.3, (3.6, 3.6), door_sides=(0.0, 0.5), seed=38)
    if K.LOD == 0: solid((-h, base, -h), (h, top, h)); [wash((x, 0.4, z), (-x * 0.004, 1, -z * 0.004), 1.4, 16, 40, 64, c) for x, z, c in ((17, 0, 'c'), (-17, 0, 'g'), (0, 17, 'g'), (0, -17, 'c'))]


# ------------------------------------------------------------------------------------------------ THE ARCHES, 58 m
def arches():
    """Seven storeys of brick arches over one another, a lamp in every one of them; trees stand in the deep shade behind the topmost row."""
    hx, hz, n, fl, bay = 32.0, 11.2, 7, 7.2, 6.4; R = random.Random(39); r, sp = 2.35, 3.6; N = pick(10, 5); D = 2.6; top = n * fl
    box('glass_h' if False else 'black', (-hx + D, 0, -hz + D), (hx - D, top - 0.4, hz - D), skip='yY'); lid('brick', [(hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz)], top)
    if K.LOD == 2:
        wall_uv('glass_h', [(hx - 0.8, hz - 0.8), (hx - 0.8, -hz + 0.8), (-hx + 0.8, -hz + 0.8), (-hx + 0.8, hz - 0.8)], 0, top, 6.4, 0, n)
        for k in range(n + 1): band('brick', [(hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz)], max(0, k * fl - 1.6), min(k * fl + 0.6, top + 1.2), 0.0, -0.9)
        for s in (1, -1): [box('brick', (-hx + bay * i - 0.9, 0, s * hz - 0.4), (-hx + bay * i + 0.9, top, s * hz + 0.02)) for i in range(11)]
    for s in range(4 if K.LOD < 2 else 0):
        half, deep = (hx, hz) if s % 2 == 0 else (hz, hx); q = round(2 * half / bay); b = 2 * half / q
        with move(0, 0, 0, 90.0 * s):
            for k in range(n):
                y = k * fl; u0 = -half; quv('glass_h' if k else 'lob_glass', (-half + D, y, deep - D + 0.03), (half - D, y, deep - D + 0.03), (half - D, y + fl - 0.4, deep - D + 0.03), (-half + D, y + fl - 0.4, deep - D + 0.03), 40 * s, 40 * s + 2 * (q - 1), k * 2, k * 2 + 2)
                if k: poly('floor_d', [(-half, y, deep), (half, y, deep), (half - D, y, deep - D), (-half + D, y, deep - D)], (0, 1, 0))
                poly('stone_lit' if K.LOD == 0 else 'soffit', [(-half, y + fl - 0.4, deep), (half, y + fl - 0.4, deep), (half - D, y + fl - 0.4, deep - D), (-half + D, y + fl - 0.4, deep - D)], (0, -1, 0))
                for i in range(q):                        # a bay: the wall round its arch, the arch's inside, a ring of paler brick
                    x = -half + b * (i + 0.5); z = deep; h1 = y + fl; A = [(x + r * math.cos(math.pi * t / N), y + sp + r * math.sin(math.pi * t / N)) for t in range(N + 1)]
                    x0, x1 = x - b / 2, x + b / 2; quad('brick', (x + r, y, z), (x1, y, z), (x1, y + sp, z), (x + r, y + sp, z)); quad('brick', (x0, y, z), (x - r, y, z), (x - r, y + sp, z), (x0, y + sp, z))
                    for t in range(N):
                        a, c = A[t], A[t + 1]; e = lambda p, v: (x1, y + sp + (h1 - y - sp) * min(1, v * 2)) if v <= 0.5 else (x0, h1 - (h1 - y - sp) * (2 * v - 1)); fa, fc = t / N, (t + 1) / N
                        def rim(f):
                            g = math.pi * f; cx, sy = math.cos(g), math.sin(g); k_ = min(b / 2 / max(abs(cx), 1e-6), (h1 - y - sp) / max(sy, 1e-6)); return (x + cx * k_, y + sp + sy * k_)
                        ra, rc = rim(fa), rim(fc); poly('brick', [(a[0], a[1], z), (ra[0], ra[1], z), (rc[0], rc[1], z), (c[0], c[1], z)], (0, 0, 1))
                        for g_, X, Y_ in (('brick', x1, h1), ('brick', x0, h1)):
                            if (ra[0] - X) * (rc[0] - X) == 0 and abs(ra[0] - X) + abs(rc[0] - X) > 1e-6 and (abs(ra[1] - Y_) < 1e-6 or abs(rc[1] - Y_) < 1e-6): poly(g_, [(ra[0], ra[1], z), (X, Y_, z), (rc[0], rc[1], z)], (0, 0, 1))
                        poly('brick_l', [(a[0], a[1], z), (c[0], c[1], z), (c[0], c[1], z - 1.1), (a[0], a[1], z - 1.1)], (x - a[0], y + sp - a[1], 0))
                        if K.LOD == 0: v = 1.13; o = lambda p: (x + (p[0] - x) * v, y + sp + (p[1] - y - sp) * v); oa, oc = o(a), o(c); poly('brick_l', [(a[0], a[1], z + 0.10), (oa[0], oa[1], z + 0.10), (oc[0], oc[1], z + 0.10), (c[0], c[1], z + 0.10)], (0, 0, 1)); poly('brick_l', [(oa[0], oa[1], z), (oa[0], oa[1], z + 0.10), (oc[0], oc[1], z + 0.10), (oc[0], oc[1], z)], (oa[0] - x, oa[1] - y - sp, 0))
                    for e_, w in ((x + r, -1), (x - r, 1)): quad('brick_l', *((e_, y, z), (e_, y, z - 1.1), (e_, y + sp, z - 1.1), (e_, y + sp, z))[::1 if w < 0 else -1])
                    if K.LOD == 0:
                        for w in (-1, 1): box('stone', (x + w * (r + 0.28) - 0.42, y + sp - 0.22, z - 0.2), (x + w * (r + 0.28) + 0.42, y + sp + 0.02, z + 0.22), skip='z')
                        c_ = R.random(); g_ = 'lantern_r' if c_ < 0.34 else 'lantern_w'; cyl('black', (x, y + fl - 0.4, z - 1.3), (x, y + fl - 2.3, z - 1.3), 0.02, 3, caps=False)
                        with move(x, 0, z - 1.3): revolve(g_, [(0.10, y + 4.0), (0.42, y + 4.28), (0.42, y + 4.72), (0.10, y + 5.0)], 8)
                        if k:
                            with part('p'): beam('metal_d', (x - r, y + 1.05, z - 0.35), (x + r, y + 1.05, z - 0.35), (0, 0, 1), 0.07, 0.07, back=True); [box('metal_d', (x - r + 2 * r * j / 12 - 0.02, y, z - 0.34), (x - r + 2 * r * j / 12 + 0.02, y + 1.05, z - 0.30), skip='yY') for j in range(1, 12)]
                        if k and R.random() < 0.45: box('planter', (x - 1.1, y, z - 1.0), (x + 1.1, y + 0.5, z - 0.5), skip='y'); hedge((x - 1.0, z - 0.75), (x + 1.0, z - 0.75), y + 0.48, 0.8, 0.35, 390 + k * 40 + i + s * 200)
                    else: box('lantern_w', (x - 0.5, y + 3.9, z - 1.6), (x + 0.5, y + 5.1, z - 1.0), skip='z') if (i + k) % 2 else None
                    if K.LOD == 0 and k == 0: solid((-b / 2, 0, -0.6), (-b / 2, 0, -0.6)) if False else None
                for j in range(2): beam('stone', (-half, y + fl - 0.15 + 0.32 * j - 0.3, deep), (half, y + fl - 0.15 + 0.32 * j - 0.3, deep), (0, 0, 1), 0.22, 0.30 - 0.12 * j) if K.LOD == 0 else None
            if K.LOD == 0:
                for i in range(q + 1): x = -half + b * i; z = deep - 0.55; w = b / 2 - r; solid(*((x - w, 0, z - 0.55), (x + w, fl, z + 0.55)))
    band('brick', [(hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz)], top, top + 1.2, 0.0, -0.5); band('crown_a', [(hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz)], top + 0.2, top + 0.55, 0.06, 0.0)
    for i in range(18): x, z = -28 + 56 * (i % 9) / 8, (-6.5 if i < 9 else 6.5); treelet(x + R.uniform(-1, 1), top, z + R.uniform(-1, 1), R.uniform(4.2, 6.2), 3900 + i)
    if K.LOD == 0:
        solid((-hx + D, 0, -hz + D), (hx - D, top, hz - D)); solid((-hx, top - 0.5, -hz), (hx, top, hz))
        for s in (1, -1):
            for x in (-3.2, 3.2): DOORS.append(((x * s, 0.0, s * (hz - D)), (0, 0, s), 4.0)); box('metal_b', (x * s - 1.7, 0, min(s * (hz - D), s * (hz - D + 0.25))), (x * s + 1.7, 3.3, max(s * (hz - D), s * (hz - D + 0.25)))); box('glow_in', (x * s - 1.4, 0.1, min(s * (hz - D + 0.2), s * (hz - D + 0.29))), (x * s + 1.4, 3.0, max(s * (hz - D + 0.2), s * (hz - D + 0.29))))
            for x in (-22, -8, 8, 22): wash((x, 0.3, s * (hz + 3.5)), (0, 1, -0.16 * s), 1.1, 24, 56, 44, 'a')


# ------------------------------------------------------------------------------------------------ THE MOON GATE, 152 m
def moongate():
    """A tall quiet slab with a round hole through its head, a garden in the bottom of the hole: the moon stands in it when it is there."""
    base, fl, hx, hz, r, cy = 10.0, 4.0, 20.0, 8.0, 13.0, 124.0; top, y1 = 146.0, 102.0; n = round((y1 - base) / fl); c = 3.0; bx = hx - c
    P = [(-bx, hz), (bx, hz), (hx, hz - c), (hx, -hz + c), (bx, -hz), (-bx, -hz), (-hx, -hz + c), (-hx, hz - c)]
    wall_uv('glass_s', P, base, y1, 1.6, 0, n); lid('soffit', P, base, up=False)
    m = pick(64, 32, 16); C = [(r * math.sin(TAU * i / m), cy + r * math.cos(TAU * i / m)) for i in range(m)]
    def rim(i):
        s, k = math.sin(TAU * i / m), math.cos(TAU * i / m); q = min(bx / max(abs(s), 1e-6), (top - cy if k > 0 else cy - y1) / max(abs(k), 1e-6)); return (s * q, cy + k * q)
    E = [rim(i) for i in range(m)]; corners = [(bx, top), (bx, y1), (-bx, y1), (-bx, top)]
    for s in (1, -1):
        w = lambda p: ((p[0] + bx) / 1.6 * s, (p[1] - base) / fl); z = hz * s
        for i in range(m):
            j = (i + 1) % m; guv('glass_s', [(C[i][0], C[i][1], z), (E[i][0], E[i][1], z), (E[j][0], E[j][1], z), (C[j][0], C[j][1], z)], [w(C[i]), w(E[i]), w(E[j]), w(C[j])], (0, 0, s))
            if abs(E[i][0] - E[j][0]) > 1e-4 and abs(E[i][1] - E[j][1]) > 1e-4: q = min(corners, key=lambda p: math.dist(p, E[i])); g = [E[i], q, E[j]]; f = [(p[0], p[1], z) for p in g]; f = f if dot(cross(sub(f[1], f[0]), sub(f[2], f[0])), (0, 0, s)) > 0 else f[::-1]; tuv('glass_s', *f, *[w((p[0], p[1])) for p in f])
    for a, b in ((P[1], P[2]), (P[2], P[3]), (P[3], P[4]), (P[5], P[6]), (P[6], P[7]), (P[7], P[0])): k = max(1, round(math.dist(a, b) / 1.6)); quv('glass_s', at3(a, y1), at3(b, y1), at3(b, top), at3(a, top), 0, k, n, n + (top - y1) / fl)
    roof(P, top)
    O = [norm((p[0], p[1] - cy, 0)) for p in C]           # the hole's lining, its two rims, a ring of light in each
    for i in range(m):
        j = (i + 1) % m; a, b = C[i], C[j]; tri('polish', (a[0], a[1], -hz), (a[0], a[1], hz), (b[0], b[1], hz), (mul(O[i], -1), mul(O[i], -1), mul(O[j], -1))); tri('polish', (a[0], a[1], -hz), (b[0], b[1], hz), (b[0], b[1], -hz), (mul(O[i], -1), mul(O[j], -1), mul(O[j], -1)))
    L = [(p[0], p[1], 0) for p in C] + [(C[0][0], C[0][1], 0)]
    for s in (1, -1):
        Q = [(p[0] * 1.02, cy + (p[1] - cy) * 1.02, hz * s + 0.2 * s) for p in L]; ribbon('white', Q, [(0, 0, s)] * len(Q), pick(1.1, 1.5, 2.2), 0.8); ribbon('neon_w', [(p[0] * 0.985, cy + (p[1] - cy) * 0.985, p[2] - 0.2 * s) for p in Q], [(0, 0, s)] * len(Q), pick(0.28, 0.6, 1.4), 0.75)
    g = cy - r * 0.86; w = r * 0.51                       # the garden in it
    lid('terrace', [(w, hz), (w, -hz), (-w, -hz), (-w, hz)], g)
    for s in (1, -1): poly('white', [(-w, g, hz * s * 0.99), (w, g, hz * s * 0.99), (w * 0.5, cy - r * 0.99, hz * s * 0.99), (-w * 0.5, cy - r * 0.99, hz * s * 0.99)], (0, 0, s))
    for i in range(7): treelet(-w + 1 + (2 * w - 2) * i / 6, g, (-1) ** i * 3.2, 3.6 + (i % 3) * 1.0, 400 + i, 'leaf_p' if i % 2 else None)
    rail([(-w, hz - 0.3), (w, hz - 0.3)], g, False); rail([(w, -hz + 0.3), (-w, -hz + 0.3)], g, False)
    if K.LOD < 2:
        for i in range(17):                               # fins of white steel, straight up past the hole, none across it
            x = -bx + 2 * bx * i / 16
            for s in (1, -1):
                cut = [(base, top + 1.6)] if abs(x) >= r * 1.02 else [(base, cy - math.sqrt((r * 1.02) ** 2 - x * x)), (cy + math.sqrt((r * 1.02) ** 2 - x * x), top + 1.6)]
                for a, b in cut: beam('fin', (x, a, hz * s), (x, b, hz * s), (0, 0, s), pick(0.20, 0.45), 0.55, back=True)
    if K.LOD == 0:
        for k in range(1, 34):
            y = base + fl * k
            if y < cy - r - 0.6 or y > cy + r + 0.6: band('metal_l', P, y - 0.09, y + 0.09, 0.2, 0.0); continue
            e = math.sqrt(max(0.0, (r * 1.02) ** 2 - (y - cy) ** 2))
            for s in (1, -1): beam('metal_l', (e, y, hz * s), (bx, y, hz * s), (0, 0, s), 0.18, 0.2); beam('metal_l', (-bx, y, hz * s), (-e, y, hz * s), (0, 0, s), 0.18, 0.2)
        solid((-hx, base, -hz), (hx, cy - r, hz)); solid((-hx, cy - r, -hz), (-r * 0.8, cy + r, hz)); solid((r * 0.8, cy - r, -hz), (hx, cy + r, hz)); solid((-hx, cy + r, -hz), (hx, top, hz))
        for x in (-12, 12): wash((x, 0.4, 14), (0, 1, -0.03), 2.2, 14, 34, 100, 'w'); wash((x, 0.4, -14), (0, 1, 0.03), 2.2, 14, 34, 100, 'w')
    if K.LOD < 2: roof_kit(P, top, (6.0, 2.5), 40); plant_room(6.0, 2.5, top, 3.0)
    band('crown_v', P, base - 0.9, base - 0.3, 0.1, 0.0); stand(resample(offset(P, -1.2), 14), 0.45, base, 'white'); lobby(resample(offset(P, -2.8), 24), base - 0.4, (6.0, 2.0), door_sides=(0.0, 0.5), seed=40)


# ------------------------------------------------------------------------------------------------ THE CRYSTALS, 168 m
def shards():
    """Seven crystals out of one stone: six-sided, leaning away from each other, each with a point cut its own way and an edge that glows."""
    S = ((0, 0, 8.2, 158, 0.00, 0.0, 'glass_r'), (9.0, 6.0, 6.4, 120, 0.085, 0.95, 'glass'), (-10.0, 5.0, 6.8, 134, 0.07, 5.2, 'glass_b'), (-6.5, -8.5, 6.2, 96, 0.12, 3.8, 'glass_r'), (8.5, -8.0, 6.6, 108, 0.10, 2.35, 'glass_s'), (1.0, 11.5, 4.6, 66, 0.15, 0.1, 'glass_b'), (-14.0, -4.0, 4.0, 52, 0.16, 4.5, 'glass')); y0 = 7.6
    Q = [(20.5 * math.sin(a), 18.0 * math.cos(a)) for a in [TAU * (i + 0.5) / 8 for i in range(8)]]; lid('soffit_d', Q, y0 - 0.5, up=False); band('black', Q, y0 - 0.7, y0 + 0.9, 0.0, -1.0); lid('terrace', Q, y0 + 0.3); band('crown_m', Q, y0 - 0.55, y0 - 0.15, 0.1, 0.0)
    for i, (x, z, r, H, lean, a0, g) in enumerate(S):
        d = (math.sin(a0) * lean, 1.0, math.cos(a0) * lean); f = lambda a, y, k=1.0: (x + d[0] * y + r * k * math.sin(a), y0 + 0.2 + y, z + d[2] * y + r * k * math.cos(a)); A = [TAU * (j / 6 + 0.07 * i) for j in range(6)]
        body = H * 0.80; Y = [0, body * 0.33, body * 0.66, body]; cut = [body + (H * 0.075) * (1 + math.cos(a - a0 - 1.0 - i)) for a in A]; tip = add(f(0, H, 0.0), (r * 0.42 * math.sin(a0 + 1 + i), 0, r * 0.42 * math.cos(a0 + 1 + i)))
        k = lambda y: 1.0 + 0.10 * y / body               # (a little wider toward its head)
        for j in range(6):
            a, b = A[j], A[(j + 1) % 6]; ca, cb = cut[j], cut[(j + 1) % 6]; p = [f(a, 0), f(b, 0), f(b, cb, k(cb)), f(a, ca, k(ca))]; facet(g, p[0], p[1], p[2], 1.6, 4.0, y0); facet(g, p[0], p[2], p[3], 1.6, 4.0, y0); facet('glass_s' if j % 2 else g, p[3], p[2], tip, 1.6, 4.0, y0)
            if K.LOD < 2:
                o = norm((math.sin(a), 0, math.cos(a))); lit = j == i % 6 or j == (i + 3) % 6; w = pick(0.24, 0.5); ribbon('polish' if not lit else 'fin_d', [p[0], p[3]], [o, o], w, 0.3, ('neon_m', 'neon_v', 'neon_c')[i % 3] if lit else None, 0.16 if K.LOD == 0 else 0.4); ribbon('polish', [p[3], tip], [o, add(o, (0, 0.4, 0))], w, 0.3); ribbon('polish', [p[3], p[2]], [o, o], w * 0.8, 0.25)
                if K.LOD == 0:
                    for q in range(1, int(min(ca, cb) / 4)): u, v = f(a, 4.0 * q, k(4.0 * q)), f(b, 4.0 * q, k(4.0 * q)); beam('metal_d', u, v, norm((math.sin(0.5 * (a + b)) if abs(a - b) < 3 else math.sin(0.5 * (a + b) + math.pi), 0, math.cos(0.5 * (a + b)) if abs(a - b) < 3 else math.cos(0.5 * (a + b) + math.pi))), 0.12, 0.10)
        if K.LOD == 0:
            for q in range(6): a, b = body * q / 6, body * (q + 1) / 6; c = f(0, 0.5 * (a + b), 0.0); e = r * 0.86; solid((c[0] - e, y0 + a, c[2] - e), (c[0] + e, y0 + b, c[2] + e))
    for i in range(12): a = TAU * (i + 0.5) / 12; t = 0.9 + 0.05 * (i % 2); treelet(19.0 * t * math.sin(a), y0 + 0.3, 16.5 * t * math.cos(a), 2.4 + (i % 4) * 0.5, 410 + i, 'leaf_p' if i % 3 == 0 else None)
    lobby(resample([(p[0] * 0.84, p[1] * 0.84) for p in Q], 26), y0 - 0.5, (6.0, 5.0), door_sides=(0.0625, 0.5625), seed=41); stand([(p[0] * 0.94, p[1] * 0.94) for p in Q], 0.45, y0 - 0.5, 'fin_d')
    if K.LOD == 0: solid((-18, y0 - 0.5, -14), (18, y0 + 0.3, 14))
    washes(25, 2.4, 'mvc', 6, 90)


# ------------------------------------------------------------------------------------------------ THE DRUM, 64 m
def drum():
    """Low and round and warm: rods of terracotta all about it, every storey's turned a little further than the last, a round court in the middle, a wood on its rim."""
    base, fl, n, R_ = 6.0, 3.8, 13, 17.2; top = base + fl * n; m = pick(72, 36, 16); r0 = 7.5
    revolve('glass_h', [(R_, base), (R_, top)], m, (72, fl, base)); revolve('flats', [(r0, top), (r0, base)], pick(36, 18, 8), (24, fl, base)); lid('soffit', circle(R_, 48), base, up=False)
    for a in range(m): p, q = TAU * a / m, TAU * (a + 1) / m; poly('terrace', [polar(R_, p, top), polar(R_, q, top), polar(r0, q, top), polar(r0, p, top)], (0, 1, 0))
    lid('water', circle(r0, 24), base + 0.3); N = pick(108, 54, 18)
    for k in range(n):
        y = base + fl * k; revolve('terra_d', [(R_ - 0.1, y - 0.22), (R_ + 1.25, y - 0.22), (R_ + 1.25, y + 0.16), (R_ - 0.1, y + 0.16)], m)
        if K.LOD == 0 and k % 3 == 0: revolve('neon_a', [(R_ + 1.27, y - 0.10), (R_ + 1.30, y - 0.03), (R_ + 1.27, y + 0.04)], m)
        for i in range(N):                                # the rods: four-sided, turned about themselves in a slow wave round the house
            a = TAU * (i + 0.5 * (k % 2)) / N; tw = 0.9 * math.sin(3 * a + k * 0.55); o = polar(1.0, a + tw, 0.0); c = polar(R_ + 0.72, a, 0.0); w = pick(0.15, 0.2, 0.5); d = pick(0.44, 0.44, 0.4)
            t = (o[2], 0, -o[0]); q = [add(c, add(mul(t, u * w), mul(o, v * d))) for u, v in ((-1, 1), (1, 1), (1, -1), (-1, -1))]
            for e in range(4 if K.LOD == 0 else 3 if K.LOD == 1 else 1): f, h = q[e], q[(e + 1) % 4]; poly('terra', [add(f, (0, y + 0.16, 0)), add(h, (0, y + 0.16, 0)), add(h, (0, y + fl - 0.22, 0)), add(f, (0, y + fl - 0.22, 0))], sub(mul(add(f, h), 0.5), c))
    revolve('terra_d', [(R_ - 0.1, top - 0.3), (R_ + 1.4, top - 0.3), (R_ + 1.4, top + 0.9), (R_ + 1.0, top + 0.9), (R_ + 1.0, top)], m); revolve('crown_a', [(R_ + 1.43, top - 0.05), (R_ + 1.43, top + 0.35)], m)
    for i in range(34): a = TAU * i / 34; e = (10.2, 15.0, 12.7)[i % 3]; treelet(e * math.sin(a), top, e * math.cos(a), 3.6 + (i * 5 % 7) * 0.45, 420 + i)
    rail(circle(R_ + 0.8, 40), top + 0.5); rail(circle(r0 + 0.3, 24), top)
    stand(resample(circle(R_ - 0.4, 30), 15), 0.42, base, 'terra'); lobby(resample(circle(R_ - 3.0, 36), 28), base - 0.3, (5.5, 5.5), door_sides=(0.0, 0.5), seed=42); solids(lambda y: circle(R_ + 1.1, 16), base, top, 1); washes(22, 1.1, 'a', 6, 50)


# ------------------------------------------------------------------------------------------------ THE LADDER, 160 m
def ladder():
    """Two slim towers and five gardens hung between them, one over the other: from the street the sky stands in the gaps."""
    fl, base = 4.0, 9.0; T = ((26.0, 10.5, 12.5, 37, 'glass_t', 'neon_g'), (-26.0, 10.5, 12.5, 33, 'glass_s', 'neon_c'))
    for z, hx, hz, n, g, l in T:
        with move(0, 0, z):
            P = rounded(hx, hz, 3.0, pick(5, 2, 1)); top = base + fl * n; wall_uv(g, P, base, top, 1.6, 0, n, smooth=False); lid('soffit', P, base, up=False); roof(P, top)
            if K.LOD == 0: storeys(None, lambda y: P, base, fl, n) if False else [band('white' if k % 4 == 0 else 'metal_l', P, base + fl * k - 0.12, base + fl * k + (0.5 if k % 4 == 0 else 0.10), 0.65 if k % 4 == 0 else 0.22, 0.0) for k in range(1, n)]
            elif K.LOD == 1: [band('white', P, base + fl * k - 0.2, base + fl * k + 0.5, 0.6, 0.0, bottom=False) for k in range(4, n, 4)]
            for s in (1, -1):                             # the bracing: one big zigzag up each end
                for k in range(0, n - 3, 4 if K.LOD < 2 else 8):
                    e = 4 if K.LOD < 2 else 8; a, b = base + fl * k, min(base + fl * (k + e), top); x = 7.0 * (1 if (k // e) % 2 else -1); beam('white', (x, a, (hz + 0.1) * s), (-x, b, (hz + 0.1) * s), (0, 0, s), pick(0.55, 0.8, 1.4), 0.5)
            band('crown_c' if z > 0 else 'crown_v', P, top - 2.0, top - 0.4, 0.12, 0.0)
            for s in (1, -1): beam(l, (hx * s, base, 0), (hx * s, top + 1.3, 0), (s, 0, 0), pick(0.22, 0.5, 1.2), 0.5)
            if K.LOD < 2: plant_room(4.0, 5.0, top, 3.6); roof_kit(P, top, (4.0, 5.0), 43 + n)
            q = len(DOORS); stand(resample(offset(P, -1.0), 10), 0.42, base, 'white'); lobby(resample(offset(P, -2.4), 20), base - 0.4, (3.0, 4.0), door_sides=(0.0, 0.25) if z > 0 else (0.5, 0.25), seed=43 + n)
            DOORS[q:] = [(add(c, (0, 0, z)), *r) for c, *r in DOORS[q:]]      # (a door is noted where it is in the house, and this lobby stands aside of its middle)
            if K.LOD == 0: solid((-hx, base, -hz), (hx, top, hz)); [wash((x, 0.4, 0), (-x * 0.002, 1, 0), 1.9, 16, 38, 80, 'g' if z > 0 else 'c') for x in (-15, 15)]
    for i, y in enumerate((26.0, 49.0, 72.0, 95.0, 118.0)):      # the rungs: two storeys of glass, a wood on top, light along the belly
        hx, hz = 7.5 - 0.5 * i, 13.8; P = [(hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz)]; wall_uv('glass_h', P, y, y + 7.0, 1.6, 0, 2); lid('soffit', P, y, up=False); lid('soil', P, y + 7.2); band('white', P, y - 0.5, y + 0.3, 0.5, -0.4); band('white', P, y + 6.6, y + 8.0, 0.5, -0.1)
        for s in (1, -1):
            if K.LOD < 2: beam('neon_a', (hx * s * 0.6, y - 0.02, -hz), (hx * s * 0.6, y - 0.02, hz), (0, -1, 0), pick(0.14, 0.4), 0.05); hedge(((hx - 0.4) * s, -hz), ((hx - 0.4) * s, hz), y + 7.6, 0.9, 0.5, 430 + i * 2 + (s > 0))
            for q in (-0.5, 0.5): beam('white', (hx * s * 0.8, y - 9.0, hz * 2 * q), (hx * s * 0.8, y, hz * 2 * q * 0.35), norm((0, -1, -q)), pick(0.4, 0.5, 0.7), 0.4, back=True)
        for q in range(9): treelet((-1) ** q * hx * 0.45, y + 7.2, -hz + 2.0 + (2 * hz - 4) * q / 8, 3.6 + (q * 3 % 5) * 0.55, 4300 + i * 20 + q)
        if K.LOD == 0: solid((-hx, y, -hz), (hx, y + 7.2, hz))


# ------------------------------------------------------------------------------------------------ THE CUBES, 148 m
def cubes():
    """A block built of rooms six metres each way, and where the wind comes from it falls apart: rooms are missing, rooms stand by themselves, gardens lie on the ones below."""
    u, NX, NY, NZ = 6.0, 7, 22, 5; base = 10.0; R = random.Random(44); full = {}
    for i in range(NX):
        for j in range(NY):
            for k in range(NZ):
                e = (i / (NX - 1) * 0.9 + k / (NZ - 1) * 0.45) * 0.75 + (j / (NY - 1)) * 1.05 - 1.02      # (how far into the corner where it comes apart)
                core = 1 <= i <= 3 and 1 <= k <= 3 and j < NY - 1; full[i, j, k] = core or R.random() > max(0.0, e) * 2.6
    for (i, j, k), v in list(full.items()):               # (nothing floats: a room hangs on at least one other beside or below it)
        if v and not any(full.get(q) for q in ((i - 1, j, k), (i + 1, j, k), (i, j, k - 1), (i, j, k + 1), (i, j - 1, k))): full[i, j, k] = False
    X, Z = -NX * u / 2, -NZ * u / 2; F = ((1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1))
    for (i, j, k), v in full.items():
        if not v: continue
        x, y, z = X + i * u, base + j * u, Z + k * u; c = (x + u / 2, y + u / 2, z + u / 2); s_ = i * 131 + j * 17 + k * 7
        for d in F:
            if full.get((i + d[0], j, k + d[2])): continue
            t = (d[2], 0, -d[0]); at = lambda a, b, o: add(add(add(c, mul(t, a)), (0, b, 0)), mul(d, u / 2 + o)); r = R.random(); q = u / 2; w = 0.42
            g = 'glass_h' if r < 0.16 else 'glass_s' if r < 0.55 else 'glass'
            if K.LOD == 2: quv(g if r < 0.7 else 'white', at(-q, -q, 0), at(q, -q, 0), at(q, q, 0), at(-q, q, 0), 0, 2, j * 2, j * 2 + 2) if g != 'white' and r < 0.7 else quad('white', at(-q, -q, 0), at(q, -q, 0), at(q, q, 0), at(-q, q, 0)); continue
            if r > 0.955: g = 'pod_t'
            elif r > 0.93: g = 'pod_o'
            ins = -0.5 if g.startswith('glass') else -0.1; I = q - w
            if g.startswith('glass'): quv(g, at(-I, -I, ins), at(I, -I, ins), at(I, I, ins), at(-I, I, ins), s_ * 3, s_ * 3 + 3, j * 2, j * 2 + 2)
            else: quad(g, at(-I, -I, ins), at(I, -I, ins), at(I, I, ins), at(-I, I, ins))
            f = 0.0 if K.LOD else 0.02                    # (its frame, and the frame's inner sides)
            for a0, b0, a1, b1 in ((-q, -q, q, -I), (-q, I, q, q), (-q, -I, -I, I), (I, -I, q, I)): quad('white', at(a0, b0, f), at(a1, b0, f), at(a1, b1, f), at(a0, b1, f))
            if K.LOD == 0:
                for p0, p1, n_ in (((-I, -I), (I, -I), (0, 1, 0)), ((I, I), (-I, I), (0, -1, 0)), ((-I, I), (-I, -I), t), ((I, -I), (I, I), mul(t, -1))): poly('white_u', [at(*p0, f), at(*p1, f), at(*p1, ins), at(*p0, ins)], n_)
                if g.startswith('glass'): beam('metal_d', at(0, -I, ins), at(0, I, ins), d, 0.10, 0.10); beam('metal_d', at(-I, 0.0, ins), at(I, 0.0, ins), d, 0.22, 0.12)
                if r < 0.05: beam('neon_c', at(-I, I - 0.06, -0.05), at(I, I - 0.06, -0.05), d, 0.09, 0.05)
        if not full.get((i, j + 1, k)):                   # a top: a garden, mostly
            y1 = y + u; quad('terrace' if K.LOD else 'terrace', (x, y1, z + u), (x + u, y1, z + u), (x + u, y1, z), (x, y1, z))
            if j < NY - 1 or True:
                for d in F:
                    if full.get((i + d[0], j + 1, k + d[2])) or K.LOD == 2: continue
                    t = (d[2], 0, -d[0]); a, b = [add(add((c[0], y1, c[2]), mul(t, e)), mul(d, u / 2 - 0.25)) for e in (-u / 2, u / 2)]; hedge((a[0], a[2]), (b[0], b[2]), y1 + 0.02, 0.8, 0.3, s_ + F.index(d)) if s_ % 3 else None; rail([(a[0], a[2]), (b[0], b[2])], y1, False)
                if s_ % 5 < 3: treelet(c[0] + R.uniform(-1.2, 1.2), y1, c[2] + R.uniform(-1.2, 1.2), R.uniform(3.0, 5.0), 4400 + s_, 'leaf_p' if s_ % 11 == 0 else None)
        if j == 0 or not full.get((i, j - 1, k)): quad('soffit', (x, y, z), (x + u, y, z), (x + u, y, z + u), (x, y, z + u))
        if K.LOD == 0: solid((x, y, z), (x + u, y + u, z + u)) if any(not full.get(q) for q in ((i - 1, j, k), (i + 1, j, k), (i, j, k - 1), (i, j, k + 1), (i, j + 1, k))) and (i + k) % 1 == 0 and j < 0 else None
    if K.LOD == 0:
        for j in range(0, NY, 2):                         # (what one bumps into, two storeys of rooms at a time)
            I = [(i, k) for (i, jj, k), v in full.items() if v and jj in (j, j + 1)]
            for k in range(NZ):
                q = [i for i, kk in I if kk == k]
                if q: solid((X + min(q) * u, base + j * u, Z + k * u), (X + (max(q) + 1) * u, base + min(j + 2, NY) * u, Z + (k + 1) * u))
    P = [(-X, -Z), (-X, Z), (X, Z), (X, -Z)]; stand([(a * 0.90, b * 0.88) for a in (-21, -10.5, 0, 10.5, 21) for b in (-15, 15)], 0.40, base, 'white'); lobby(resample(offset(P, -3.2), 26), base - 0.3, (6.0, 4.0), door_sides=(0.12, 0.62), seed=44)
    if K.LOD == 0: [wash((x, 0.4, 20 * s), (0, 1, -0.03 * s), 1.8, 18, 44, 76, 'c' if x > 0 else 'v') for x in (-13, 13) for s in (1, -1)]

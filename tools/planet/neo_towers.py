# NEO CITY'S LATER QUARTERS: THEIR BUILDINGS (make_neo.py; docs/systems/highmill.md "The quarters on the hills"). The frame, the sets and what
# every tower is made with: highmill_lib.py; light as a material: highmill_neon.py. Thirteen designs, from a landmark of 318 m to the narrow
# houses of the lantern streets. Each is a picture of its own from afar: the outline first, then what it does with light, then the small things.
import math, random
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, room_light, shelter, nograss, solid, add, sub, mul, norm, cross, dot, lerp
from highmill_lib import *
from highmill_neon import circle, media, screen, revolve, ribbon, facet, glow_lamp, wash, sign, TINTS
from highmill_fine import roof_kit


def smooth(a, b, x): t = max(0.0, min(1.0, (x - a) / (b - a))); return t * t * (3 - 2 * t)


def guv(g, p, t, out, n=None):
    """A four-cornered piece of a wall with texture coordinates, its front toward `out`; n: its corners' own directions (a round wall)."""
    if dot(cross(sub(p[1], p[0]), sub(p[2], p[0])), out) < 0: p, t, n = p[::-1], t[::-1], n[::-1] if n else None
    n = n or [norm(out)] * 4
    tuv(g, p[0], p[1], p[2], t[0], t[1], t[2], (n[0], n[1], n[2])); tuv(g, p[0], p[2], p[3], t[0], t[2], t[3], (n[0], n[2], n[3]))


def ellipse(a, b, m): return [(a * math.sin(TAU * i / m), b * math.cos(TAU * i / m)) for i in range(m)]


def polar(r, a, y): return (r * math.sin(a), y, r * math.cos(a))


# ------------------------------------------------------------------------------------------------ THE BLOOM, 318 m
def bloom():
    """The upper town's landmark: five petals of glass that stand up out of the paving, close round a slender shaft and open again three hundred metres up, a heart of light between them."""
    N, top = 5, 318.0; base = 13.0; fl = 4.0
    def r(y): return 13.2 + 9.5 * (1 - smooth(0, 46, y)) + 2.0 * smooth(40, 150, y) * (1 - smooth(150, 235, y)) + 17.0 * max(0.0, (y - 226.0) / 92.0) ** 1.9
    def half(y):                                          # (of the sector it has: its legs are slim, its tip comes to a point)
        s = 0.42 + 0.56 * smooth(4, 34, y)
        return math.pi / N * (s if y < 236 else 0.98 * max(0.05, 1 - ((y - 236.0) / (top - 236.0)) ** 2.3) ** 0.75)
    ys = [0.0, 4.0, 8.0] + [base + fl * k for k in range(0, 56)] + [236.0 + 82.0 * i / 16 for i in range(1, 17)] if K.LOD == 0 else [0.0, base, 30.0, 46.0, 90.0, 150.0, 200.0, 236.0, 262.0, 286.0, 304.0, top] if K.LOD == 1 else [0.0, 40.0, 150.0, 236.0, 285.0, top]
    m = 8 if K.LOD == 0 else 4 if K.LOD == 1 else 2
    for k in range(N):
        c = TAU * k / N; P = lambda y, u: polar(r(y), c + u * half(y), y)
        def nn(y, u):
            d = 0.5; q = (r(min(y + d, top)) - r(max(y - d, 0))) / (2 * d); a = c + u * half(y); return norm((math.sin(a), -q, math.cos(a)))
        for i in range(len(ys) - 1):
            y0, y1 = ys[i], ys[i + 1]
            for j in range(m):
                u0, u1 = -1 + 2 * j / m, -1 + 2 * (j + 1) / m
                p = [P(y0, u0), P(y0, u1), P(y1, u1), P(y1, u0)]; a = c + 0.5 * (u0 + u1) * half(y0)
                v0, v1 = (y0 - base) / fl, (y1 - base) / fl; b = 10.0
                guv('glass' if y0 >= base - 1 else 'white', p, [(b * (u0 + 1) / 2 + 12 * k, v0), (b * (u1 + 1) / 2 + 12 * k, v0), (b * (u1 + 1) / 2 + 12 * k, v1), (b * (u0 + 1) / 2 + 12 * k, v1)], (math.sin(a), 0, math.cos(a)), [nn(y0, u0), nn(y0, u1), nn(y1, u1), nn(y1, u0)])
                if y1 > 228 or y0 < 34:                   # (its inside, where one sees it: between the legs, and in the flower)
                    q = [mul(x, 1.0) for x in p]; e = lambda s: (s[0] * (1 - 0.9 / max(1.0, math.hypot(s[0], s[2]))), s[1], s[2] * (1 - 0.9 / max(1.0, math.hypot(s[0], s[2]))))
                    guv('crown_m' if y0 > 228 else 'white_u', [e(s) for s in q], [(0, 0), (1, 0), (1, 1), (0, 1)], (-math.sin(a), 0.2, -math.cos(a)))
            if K.LOD == 0 and base <= y0 < 236:           # (each storey's edge, deeper every fourth)
                deep = 0.55 if round((y0 - base) / fl) % 4 == 0 else 0.22
                for j in range(m):
                    a, b = P(y0, -1 + 2 * j / m), P(y0, -1 + 2 * (j + 1) / m); beam('fin', a, b, norm((a[0] + b[0], 0, a[2] + b[2])), 0.18, deep)
        # the edges: a frame of pale metal, a line of light in it the whole way up
        E = [y for y in ys] if K.LOD else [4.0 * i for i in range(0, 60)] + [236.0 + 82.0 * i / 20 for i in range(0, 21)]
        for s in (-1, 1):
            Q = [P(y, s) for y in E]; O = [norm(add((math.sin(c + s * half(y)), 0.0, math.cos(c + s * half(y))), mul((math.cos(c), 0, -math.sin(c)), 0.55 * s))) for y in E]
            ribbon('fin', Q, O, (0.9, 1.3, 2.0)[K.LOD], (1.0, 1.0, 1.4)[K.LOD], 'neon_m' if s > 0 else 'neon_v', (0.26, 0.7, 1.4)[K.LOD])
        if K.LOD == 0:
            for y in (0.0, 8.0): e = polar(r(y) - 0.4, c, y); w = r(y) * math.sin(half(y)); solid((e[0] - w * abs(math.cos(c)) - 0.6, y, e[2] - w * abs(math.sin(c)) - 0.6), (e[0] + w * abs(math.cos(c)) + 0.6, y + 8.0, e[2] + w * abs(math.sin(c)) + 0.6))
            q = polar(r(0) + 4.0, c, 0.3); wash(q, (-0.05 * math.sin(c), 1.0, -0.05 * math.cos(c)), 2.4, 14, 34, 96, 'm' if k % 2 else 'v')
    # the shaft inside, and the heart
    w = 24 if K.LOD < 2 else 10
    revolve('glass_b', [(9.4, base), (9.4, 246.0)], w, (24, fl, base))
    revolve('white', [(9.4, 246.0), (11.2, 249.0), (8.0, 253.0)], w)
    H = [(2.0, 253.0), (5.6, 257.0), (8.2, 264.0), (8.6, 270.0), (7.0, 279.0), (4.0, 288.0), (0.9, 296.0)]
    for q in range(3 if K.LOD == 0 else 1): revolve(('glow_art', 'neon_a', 'neon_m')[q] if q else 'screen_flow', [(a * (1.0 + 0.03 * q), y) for a, y in H] if not q else [(H[2 * q][0] + 0.7, H[2 * q][1] - 0.35), (H[2 * q][0] + 0.95, H[2 * q][1]), (H[2 * q][0] + 0.7, H[2 * q][1] + 0.35)], w, (50.0, 1.0, 253.0) if not q else None)
    cyl('metal_l', (0, 296, 0), (0, 330, 0), 0.45, 8 if K.LOD == 0 else 4, 0.06, caps=False); box('warn', (-0.25, 330, -0.25), (0.25, 330.5, 0.25))
    if K.LOD < 2: lid('soffit', circle(12.4, 30), base - 0.2, up=False); lid('terrace', circle(12.0, 30), 236.0)
    lobby(circle(11.2, 26), base - 0.5, (4.6, 4.6), door_sides=(0.1, 0.5), seed=14)
    if K.LOD == 0: solid((-9.5, base, -9.5), (9.5, 236, 9.5))


# ------------------------------------------------------------------------------------------------ THE SAIL, 236 m
def sail():
    """A leaf of glass set on its edge: round to the south, almost flat to the north, its head cut in one long curve from the high corner down."""
    base, fl, L = 10.0, 4.0, 22.0; m = 22 if K.LOD == 0 else 11 if K.LOD == 1 else 5
    front = lambda x: 11.5 * (1 - (x / L) ** 2) + 1.6
    back = lambda x: -(4.5 * (1 - (x / L) ** 2) + 1.6)
    head = lambda x: 138.0 + 98.0 * ((x + L) / (2 * L)) ** 1.55
    X = [-L + 2 * L * i / m for i in range(m + 1)]
    nz = lambda f, x, s: norm((-(f(min(x + 0.5, L)) - f(max(x - 0.5, -L))) * s, 0.0, 1.0 * s))
    for f, s in ((front, 1), (back, -1)):
        for i in range(m):
            a, b = X[i], X[i + 1]
            u0, u1 = (22.0 * i / m * 1.35, 22.0 * (i + 1) / m * 1.35); u0, u1 = (u0 * s, u1 * s)
            p = [(a, base, f(a)), (b, base, f(b)), (b, head(b), f(b)), (a, head(a), f(a))]
            guv('glass', p, [(u0, 0), (u1, 0), (u1, (head(b) - base) / fl), (u0, (head(a) - base) / fl)], (0, 0, s), [nz(f, a, s), nz(f, b, s), nz(f, b, s), nz(f, a, s)])
    for x, s in ((-L, -1), (L, 1)):
        p = [(x, base, back(x)), (x, base, front(x)), (x, head(x), front(x)), (x, head(x), back(x))]
        guv('glass_b', p, [(0, 0), (2, 0), (2, (head(x) - base) / fl), (0, (head(x) - base) / fl)], (s, 0, 0))
    for i in range(m):                                    # (the head: a sloping deck with the machines out of sight under it)
        a, b = X[i], X[i + 1]; poly('louvre', [(a, head(a), front(a)), (b, head(b), front(b)), (b, head(b), back(b)), (a, head(a), back(a))], (0, 1, 0))
    if K.LOD < 2:
        for i in range(0, m + 1):                         # the ribs: a hand deep below, a metre and more at the head, and over it
            x = X[i]; o = nz(front, x, 1); w = 0.20 if K.LOD == 0 else 0.34
            for t0, t1 in ((0.0, 0.5), (0.5, 0.8), (0.8, 1.0)):
                y0, y1 = base + (head(x) - base) * t0, base + (head(x) - base) * t1 + (5.0 if t1 == 1 else 0); d = 0.35 + 1.0 * t1 ** 2
                beam('fin', (x, y0, front(x)), (x, y1, front(x)), o, w, d, back=t1 == 1)
            if i % 2 == 0: beam('metal_d', (x, base, back(x)), (x, head(x) + 1.5, back(x)), nz(back, x, -1), w, 0.4)
            if K.LOD == 0 and i % 2 == 0: beam('neon_c', add((x, base + 0.62 * (head(x) - base), front(x)), mul(o, 1.36)), add((x, head(x) + 4.8, front(x)), mul(o, 1.36)), o, 0.10, 0.05)
    if K.LOD == 0:
        for k in range(1, 57):                            # every storey's edge, as far as the head lets it run
            y = base + fl * k
            for i in range(m):
                if head(X[i]) < y + 0.5: continue
                for f, s in ((front, 1), (back, -1)): beam('metal_d', (X[i], y, f(X[i])), (X[i + 1], y, f(X[i + 1])), nz(f, 0.5 * (X[i] + X[i + 1]), s), 0.16, 0.24 if k % 4 else 0.6)
    N = 40 if K.LOD == 0 else 14 if K.LOD == 1 else 6     # the edge of the sail: one line of light along its whole head
    for f, s, g in ((front, 1, 'crown_c'), (back, -1, 'crown_v')):
        P = [(-L + 2 * L * i / N, head(-L + 2 * L * i / N) - 1.6, f(-L + 2 * L * i / N) + 0.35 * s) for i in range(N + 1)]
        ribbon('fin', [add(p, (0, 2.4, 0)) for p in P], [nz(f, p[0], s) for p in P], 0.7, 0.9); ribbon(g, P, [nz(f, p[0], s) for p in P], 3.0, 0.3)
    E = [(x, front(x)) for x in reversed([-L + 2 * L * i / 14 for i in range(15)])] + [(x, back(x)) for x in [-L + 2 * L * i / 14 for i in range(15)]]
    E = E[::-1] if __import__('highmill_plan').area(E) < 0 else E
    lid('soffit', E, base, up=False); band('fin', E, base - 0.4, base + 0.35, 0.5, -0.2)
    C = resample(offset(E, -0.8), 14)
    for p in C:
        cyl('column', (p[0], 0, p[1]), (p[0], base, p[1]), 0.5, 12 if K.LOD == 0 else 4, caps=False)
        if K.LOD == 0: solid((p[0] - 0.5, 0, p[1] - 0.5), (p[0] + 0.5, 5, p[1] + 0.5))
    lobby(resample(offset(E, -2.6), 24), base - 0.4, (7.0, 2.6), door_sides=(0.25, 0.75), seed=15)
    if K.LOD == 0:
        for i in range(6): a, b = -L + 2 * L * i / 6, -L + 2 * L * (i + 1) / 6; solid((a, base, back(0.5 * (a + b))), (b, head(a), front(0.5 * (a + b))))
        for x in (-12.0, 0.0, 12.0): wash((x, 0.4, front(x) + 5.0), (0, 1.0, -0.04), 2.0, 16, 38, 84, 'c')


# ------------------------------------------------------------------------------------------------ THE HONEYCOMB, 156 m
def honey():
    """Six sides of flats behind a white honeycomb; here and there a cell is a garden, a cell is a lamp."""
    R, base, fl = 20.0, 9.0, 3.5; n = 42; top = base + fl * n; rnd = random.Random(12)
    P = [(R * math.sin(TAU * (i + 0.5) / 6), R * math.cos(TAU * (i + 0.5) / 6)) for i in range(6)]
    wall_uv('flats', P, base, top, 2.0, 0, n); lid('soffit_d', P, base, up=False)
    roof(P, top) if K.LOD < 2 else lid('roof', P, top)
    q = 3.3 if K.LOD == 0 else 6.6                        # (a cell's half height is q sin 60)
    hh = q * math.sin(math.pi / 3)
    if K.LOD < 2:
        for i in range(6):
            a, b = P[i], P[(i + 1) % 6]; L = math.dist(a, b); d = ((b[0] - a[0]) / L, (b[1] - a[1]) / L); o = nrm3(a, b)
            at = lambda x, y, e=0.0: (a[0] + d[0] * x + o[0] * e, y, a[1] + d[1] * x + o[2] * e)
            cols = int(L / (1.5 * q)) + 2; rows = int((top - base) / (2 * hh)) + 2
            for c in range(cols):
                for r_ in range(rows):
                    cx = -0.2 * q + 1.5 * q * c; cy = base + 2 * hh * r_ + (hh if c % 2 else 0)
                    V = [(cx + q * math.cos(TAU * k / 6), cy + q * math.sin(TAU * k / 6)) for k in range(6)]
                    for k in range(3):
                        u, v = V[k], V[k + 1]
                        if not all(-0.05 <= p[0] <= L + 0.05 and base - 0.1 <= p[1] <= top + 1.6 for p in (u, v)):
                            # (cut at the wall's ends)
                            s = clip_box(u, v, 0.0, L, base, top + 1.5)
                            if not s: continue
                            u, v = s
                        beam('white', at(*u), at(*v), o, 0.42 if K.LOD == 0 else 0.7, 0.75)
                    if K.LOD == 0 and q < cx < L - q and base + hh < cy < top - hh:
                        t = rnd.random(); W = [at(p[0] * 0.90 + cx * 0.10, p[1] * 0.90 + cy * 0.10, 0.16) for p in V]
                        if t < 0.05: poly('glow_art', W, o)
                        elif t < 0.075: poly('screen_flow', W, o)
                        elif t < 0.11: poly('pod_o', W, o)
                        elif t < 0.26:                    # (a garden: a floor, a glass, green)
                            y = cy - hh * 0.86; f = [at(cx - q * 0.55, y, 0.05), at(cx + q * 0.55, y, 0.05), at(cx + q * 0.55, y, 1.7), at(cx - q * 0.55, y, 1.7)]
                            poly('terrace', f, (0, 1, 0)); poly('white_u', [add(p, (0, -0.2, 0)) for p in f], (0, -1, 0)); beam('metal_l', add(f[3], (0, 1.0, 0)), add(f[2], (0, 1.0, 0)), o, 0.06, 0.06, back=True)
                            for s in (1, 2): beam('white', add(f[2 if s == 1 else 3], (0, -0.1, 0)), add(f[1 if s == 1 else 0], (0, -0.1, 0)), mul((d[0], 0, d[1]), 1 if s == 1 else -1), 0.2, 0.05)
                            with part('p'): quad('rail_glass', add(f[3], (0, 0, 0)), add(f[2], (0, 0, 0)), add(f[2], (0, 0.98, 0)), add(f[3], (0, 0.98, 0)))
                            for w in (-0.9, 0.0, 0.9): z = at(cx + w, y, 1.3); leaves((z[0], z[2]), y + 0.05, int(cy * 7 + c + i * 31))
            for y in ((base, top + 1.4) if K.LOD == 0 else (base,)): beam('white', at(0, y), at(L, y), o, 0.8, 0.8)
            beam('neon_a', at(0.0, base), at(0.0, top + 1.4), norm((a[0], 0, a[1])), 0.30 if K.LOD == 0 else 0.7, 0.9)
    else:
        for y in range(5): band('white', P, base + y * 36.0, base + y * 36.0 + 1.6, 0.6, 0.0)
        for i in range(6): beam('neon_a', at3(P[i], base), at3(P[i], top + 1.4), norm((P[i][0], 0, P[i][1])), 1.4, 0.9)
    if K.LOD < 2: plant_room(6.0, 6.0, top, 4.0); roof_kit(P, top, (6.0, 6.0), 9)
    band('crown_a', P, top - 4.2, top - 0.6, 0.12, 0.0)
    C = [lerp2(P[i], P[(i + 1) % 6], t) for i in range(6) for t in (0.0, 0.5)]
    for c in C:
        c = (c[0] * 0.96, c[1] * 0.96)
        for s in (-1, 1): e = math.atan2(c[0], c[1]) + 0.07 * s; r_ = math.hypot(*c); cyl('white', (r_ * 1.04 * math.sin(e), 0, r_ * 1.04 * math.cos(e)), (c[0], base, c[1]), 0.34, 8 if K.LOD == 0 else 4, 0.30, caps=False)
        if K.LOD == 0: solid((c[0] - 1.2, 0, c[1] - 1.2), (c[0] + 1.2, 3, c[1] + 1.2))
    lobby(resample([(p[0] * 0.80, p[1] * 0.80) for p in P], 24), base - 0.4, (5.0, 5.0), door_sides=(0.08, 0.58), seed=16)
    if K.LOD == 0:
        solid((-17, base, -10), (17, top, 10)); solid((-10, base, -17), (10, top, 17))
        for i in range(0, 6, 2): a = TAU * i / 6; wash(polar(R + 4, a, 0.4), (-0.04 * math.sin(a), 1, -0.04 * math.cos(a)), 1.7, 18, 44, 70, 'a')


def nrm3(a, b): l = math.dist(a, b); return (-(b[1] - a[1]) / l, 0.0, (b[0] - a[0]) / l)


def clip_box(a, b, x0, x1, y0, y1):
    """The part of a line inside a box, or nothing."""
    t0, t1 = 0.0, 1.0; dx, dy = b[0] - a[0], b[1] - a[1]
    for p, q in ((-dx, a[0] - x0), (dx, x1 - a[0]), (-dy, a[1] - y0), (dy, y1 - a[1])):
        if abs(p) < 1e-9:
            if q < 0: return None
            continue
        r = q / p
        if p < 0: t0 = max(t0, r)
        else: t1 = min(t1, r)
    if t1 - t0 < 0.05: return None
    return (a[0] + dx * t0, a[1] + dy * t0), (a[0] + dx * t1, a[1] + dy * t1)


# ------------------------------------------------------------------------------------------------ THE GREEN HILL, 46 m
def terra():
    """Flats laid like a hill: ten storeys that step back from the south, each with a garden before its glass, a wood on top."""
    fl, n = 4.0, 10; rnd = random.Random(77)
    def ring(k, e=0.0, m=56):
        hx, hz = 41.0 - 2.5 * k, 27.0 - 1.9 * k; cz = -1.3 * k + 1.5 * math.sin(k * 1.1); cx = 2.0 * math.sin(k * 0.8)
        S = resample(rounded(hx, hz, min(hz, hx) * 0.72, 8), m); out = []
        for i, p in enumerate(S):
            a = TAU * i / m; w = 1.3 * math.sin(3 * a + 0.7 * k) + 0.7 * math.sin(5 * a - 0.5 * k); o = outward(S, i); out.append((p[0] + o[0] * (w + e) + cx, p[1] + o[1] * (w + e) + cz))
        return out
    m = 56 if K.LOD == 0 else 28 if K.LOD == 1 else 14
    for k in range(n):
        y = fl * k; A = ring(k, 0, m); G = offset(A, -2.6); B = ring(k + 1, 0, m)
        wall_uv('glass_g' if k == 0 else 'flats', G, y, y + fl - 0.5, 2.6, -8.0 if k == 0 else k, -7.0 if k == 0 else k + 1, smooth=True)
        # the storey's edge: a white band whose underside is timber, earth and green on it
        band('white', A, y + fl - 0.62, y + fl + 0.55, 0.0, -0.5, bottom=False)
        for i in range(m):
            j = (i + 1) % m
            poly('soffit', [at3(A[i], y + fl - 0.62), at3(A[j], y + fl - 0.62), at3(G[j], y + fl - 0.5), at3(G[i], y + fl - 0.5)], (0, -1, 0))
            I = offset(A, -0.5); J = offset(A, -2.0)
            if i == 0: I_, J_ = I, J
            poly('grass_roof', [at3(I_[i], y + fl + 0.42), at3(I_[j], y + fl + 0.42), at3(J_[j], y + fl + 0.42), at3(J_[i], y + fl + 0.42)], (0, 1, 0))
            if K.LOD < 2: quad('white', at3(J_[j], y + fl), at3(J_[i], y + fl), at3(J_[i], y + fl + 0.42), at3(J_[j], y + fl + 0.42))
        lid('terrace' if k < n - 1 else 'grass_roof', offset(A, -1.9), y + fl)
        if K.LOD: continue
        F = offset(A, 0.02)
        band('glow_soft', offset(A, -0.75), y + fl - 0.70, y + fl - 0.64, 0.0, -0.10, top=False)      # (a line of warm light under every edge)
        for i in range(0, m):
            p = lerp2(I_[i], J_[i], 0.5); leaves(p, y + fl + 0.42, 100 * k + i)
            if i % 2 == 0: K.P.col.append('plant %s %.2f %.2f %.2f %.2f out' % (('boxball', 'grass', 'grass')[i // 2 % 3], p[0], y + fl + 0.42, p[1], 0.7 + 0.5 * rnd.random()))
            if (i * 5 + k * 3) % 14 == 0 and 0 < k < n - 1: K.P.col.append('plant %s %.2f %.2f %.2f %.1f out' % (('aspen', 'rowan', 'mountain_birch')[(i + k) % 3], p[0], y + fl + 0.3, p[1], 3.6 + 1.6 * rnd.random()))
        for i in range(0, m, 4): a, b = G[i], A[i]; o = nrm(A, i); poly('white', [at3(a, y), at3(lerp2(a, b, 0.62), y), at3(lerp2(a, b, 0.62), y + fl - 0.5), at3(a, y + fl - 0.5)], (o[2], 0, -o[0])); poly('white', [at3(a, y), at3(lerp2(a, b, 0.62), y), at3(lerp2(a, b, 0.62), y + fl - 0.5), at3(a, y + fl - 0.5)], (-o[2], 0, o[0]))
        x = [p[0] for p in G]; z = [p[1] for p in G]; e = 3.5
        solid((min(x) + e, y, min(z) + 1), (max(x) - e, y + fl, max(z) - 1)); solid((min(x), y, min(z) + 9), (max(x), y + fl, max(z) - 9))
    if K.LOD == 0:
        T = ring(n - 1, -5.0, 22)
        for i, p in enumerate(T): K.P.col.append('plant %s %.2f %.2f %.2f %.1f out' % (('mountain_birch', 'aspen', 'rowan', 'alder')[i % 4], p[0] * (0.55 + 0.4 * rnd.random()), fl * n + 0.02, p[1] * 0.9, 6.0 + 2.5 * rnd.random()))
        for x in (-30, -10, 10, 30): glow_lamp((x, 3.2, 29.0), (0, -1, 0), 1.6, 34, 70, 13, 'a')
    with move(-3, fl * n, -9): plant_room(5.0, 3.0, 0.0, 3.0) if K.LOD < 2 else None


# ------------------------------------------------------------------------------------------------ THE ARENA, 124 x 96 m
def arena():
    """Where the games are played: a bowl under a skin of light that never stands still, folded like cloth; its roof is open to the sky."""
    A, B = 60.0, 46.0; m = 96 if K.LOD == 0 else 48 if K.LOD == 1 else 24
    fold = lambda i: 1.0 + 0.030 * math.sin(TAU * i / m * 12)
    def ring(s, y, f=1.0): return [((A * s) * math.sin(TAU * i / m) * (1 + (fold(i) - 1) * f), y + (3.0 * math.sin(TAU * i / m * 2 + 0.6) if f and y > 20 else 0.0), (B * s) * math.cos(TAU * i / m) * (1 + (fold(i) - 1) * f)) for i in range(m)]
    prof = [(0.955, 7.0), (1.0, 13.0), (1.035, 21.0), (1.02, 29.0), (0.94, 34.0)]
    R = [ring(s, y) for s, y in prof]; per = 330.0
    for q in range(len(R) - 1):                           # the skin: panels that play, dark ribs between them
        for i in range(m):
            j = (i + 1) % m; p = [R[q][i], R[q][j], R[q + 1][j], R[q + 1][i]]; a = TAU * (i + 0.5) / m
            dark = (i // (m // 24)) % 6 == 5
            guv('fin_d' if dark else 'screen_flow' if q in (1, 2) else 'fin', p, [(256.0 * 9 + per * i / m, prof[q][1]), (256.0 * 9 + per * (i + 1) / m, prof[q][1]), (256.0 * 9 + per * (i + 1) / m, prof[q + 1][1]), (256.0 * 9 + per * i / m, prof[q + 1][1])], (math.sin(a), 0.1, math.cos(a)))
        if K.LOD < 2:
            P = [R[q][i % m] for i in range(m + 1)]; ribbon('black', P, [norm((p[0], 0, p[2])) for p in P], 0.5, 0.9, ('neon_m', None, None, 'neon_c')[q], 0.22)
    P = [R[-1][i % m] for i in range(m + 1)]; ribbon('white', P, [(0, 1, 0)] * (m + 1), 2.2, 1.2, 'neon_w', 0.5)
    # the roof: a ring of cloth between two hoops, held by spokes; the inner hoop carries the lamps
    I = ring(0.52, 30.0, 0.0); O = R[-1]
    for i in range(m):
        j = (i + 1) % m; poly('white_u', [O[i], O[j], I[j], I[i]], (0, 1, 0)); poly('white_u', [add(O[i], (0, -0.3, 0)), add(O[j], (0, -0.3, 0)), add(I[j], (0, -0.3, 0)), add(I[i], (0, -0.3, 0))], (0, -1, 0))
        if K.LOD == 0 and i % 4 == 0: beam('metal_l', add(O[i], (0, 0.2, 0)), add(I[i], (0, 0.2, 0)), (0, 1, 0), 0.35, 0.5)
    P = [I[i % m] for i in range(m + 1)]; ribbon('metal_d', P, [(0, 1, 0)] * (m + 1), 1.4, 1.6); ribbon('lamp', [add(p, (0, -0.9, 0)) for p in P], [(0, -1, 0)] * (m + 1), 0.5, 0.1)
    # the bowl: stands in rows of colour, the field a floor of light
    S = [(0.40, 1.2), (0.62, 7.0), (0.64, 9.0), (0.92, 22.0)]
    for q in range(3):
        a, b = ring(S[q][0], S[q][1], 0), ring(S[q + 1][0], S[q + 1][1], 0)
        for i in range(m): j = (i + 1) % m; c = TAU * i / m; poly(('sofa_r', 'black', 'cloth_i')[q] if K.LOD else ('sofa_r', 'black', 'cloth_i')[q], [a[i], a[j], b[j], b[i]], (-math.sin(c), 1.0, -math.cos(c)))
    F = ellipse(A * 0.40, B * 0.40, 40); lid('floor_n', F, 1.0); lid('pool_c', ellipse(A * 0.30, B * 0.28, 32), 1.04)
    if K.LOD == 0:
        for q, g in ((0.33, 'neon_c'), (0.15, 'neon_m')): E = ellipse(A * q, B * q, 40); band(g, E, 1.02, 1.09, 0.0, -0.25, bottom=False)
        for q in range(1, 12):                            # (the rows' edges)
            for s in (0, 2):
                t = q / 12; P = ring(S[s][0] + (S[s + 1][0] - S[s][0]) * t, S[s][1] + (S[s + 1][1] - S[s][1]) * t + 0.05, 0); P = P[::2]; P.append(P[0]); ribbon('metal_d', P, [(0, 1, 0)] * len(P), 0.16, 0.22)
    # the cube that hangs in the middle
    if K.LOD < 2:
        for t in range(4):
            with move(0, 0, 0, 90.0 * t): media('screen_lines', (-7.0, 17.0, 5.5), (7.0, 17.0, 5.5), (7.0, 24.5, 5.5), (-7.0, 24.5, 5.5), 21 + t, 14.0, 7.5); box('black', (-7.3, 16.6, 5.2), (7.3, 17.0, 5.7)); box('black', (-7.3, 24.5, 5.2), (7.3, 25.0, 5.7))
        for i in range(8): p = I[i * m // 8]; cyl('metal_d', p, (4.0 * math.sin(TAU * i / 8), 25.0, 4.0 * math.cos(TAU * i / 8)), 0.06, 4, caps=False)
    # the foot: a ring of bars and shops behind glass, its doors, the walk round it under the skin
    G = ellipse(A * 0.90, B * 0.90, 60 if K.LOD == 0 else 30); wall_uv('glass_g', G, 0.0, 6.4, 3.0, -8.0, -7.0, smooth=True); lid('soffit_d', ellipse(A * 0.955, B * 0.955, 48), 6.9, up=False)
    band('white', G, 6.4, 7.2, 1.6, 0.0)
    C = ellipse(A * 0.955, B * 0.955, 32)
    for i, c in enumerate(C):
        cyl('column', (c[0], 0, c[1]), (c[0], 7.0, c[1]), 0.42, 10 if K.LOD == 0 else 4, caps=False)
        if K.LOD == 0:
            solid((c[0] - 0.42, 0, c[1] - 0.42), (c[0] + 0.42, 7, c[1] + 0.42))
            if i % 4 == 0: glow_lamp((c[0] * 1.06, 6.4, c[1] * 1.08), (0, -1, 0), 2.4, 36, 74, 18, 'mcv'[i // 4 % 3])
    if K.LOD == 0:
        for i in range(24):                               # (its body, for who drives against it)
            a, b = TAU * i / 24, TAU * (i + 1) / 24; x = sorted((A * 0.88 * math.sin(a), A * 0.88 * math.sin(b))); z = sorted((B * 0.88 * math.cos(a), B * 0.88 * math.cos(b)))
            solid((x[0] - 0.4, 0, z[0] - 0.4), (x[1] + 0.4, 34, z[1] + 0.4))
        for i in range(8): a = TAU * i / 8 + 0.2; p = (A * 0.42 * math.sin(a), 29.0, B * 0.42 * math.cos(a)); K.P.col.append('lightin %.2f %.2f %.2f 5.0 spot %.3f -1 %.3f 20 52 night reach 42 colour 1.0 1.05 1.2 glow' % (*p, -0.4 * math.sin(a), -0.4 * math.cos(a)))
        for i in range(4):
            a = TAU * (i + 0.5) / 4; x, z = A * 0.90 * math.sin(a), B * 0.90 * math.cos(a); n = norm((math.sin(a) / A, 0, math.cos(a) / B)); DOORS.append(((x, 0.0, z), n, 6.0))
            t = (n[2], 0, -n[0]); c = (x + n[0] * 0.4, 0, z + n[2] * 0.4)
            for s in (-1, 1): e = add(c, mul(t, 3.4 * s)); beam('white', e, add(e, (0, 5.6, 0)), n, 0.6, 1.4, back=True)
            beam('neon_m', add(add(c, mul(t, -3.4)), (0, 5.5, 0)), add(add(c, mul(t, 3.4)), (0, 5.5, 0)), n, 0.4, 1.6)


# ------------------------------------------------------------------------------------------------ THE SPIRAL, 34 m
def spiral():
    """A house for pictures: one white ramp that winds outward as it climbs, glass between its turns, a lantern of glass on top."""
    m = 72 if K.LOD == 0 else 36 if K.LOD == 1 else 18; turns, y0, rise = 4.0, 5.0, 6.2
    rad = lambda t: 15.0 + 1.75 * t                       # (t: turns)
    N = int(m * turns)
    P = [polar(rad(i / m), TAU * i / m, y0 + rise * i / m) for i in range(N + 1)]; O = [(math.sin(TAU * i / m), 0.0, math.cos(TAU * i / m)) for i in range(N + 1)]
    for i in range(N):                                    # the ramp's wall: a broad white band, a thin line of light along its foot
        a, b, na, nb = P[i], P[i + 1], O[i], O[i + 1]; h = 2.9
        tri('white', a, b, add(b, (0, h, 0)), (na, nb, nb)); tri('white', a, add(b, (0, h, 0)), add(a, (0, h, 0)), (na, nb, na))
        ia, ib = add(a, mul(na, -3.4)), add(b, mul(nb, -3.4)); poly('white_u', [a, b, ib, ia], (0, -1, 0)); poly('floor', [add(add(a, mul(na, -0.2)), (0, 1.9, 0)), add(add(b, mul(nb, -0.2)), (0, 1.9, 0)), add(ib, (0, 1.9, 0)), add(ia, (0, 1.9, 0))], (0, 1, 0))
        poly('white', [add(a, (0, h, 0)), add(b, (0, h, 0)), add(add(b, mul(nb, -0.3)), (0, h, 0)), add(add(a, mul(na, -0.3)), (0, h, 0))], (0, 1, 0))
        if K.LOD < 2: beam('neon_w' if i // m % 2 else 'neon_a', add(a, (0, 0.05, 0)), add(b, (0, 0.05, 0)), mul(add(na, nb), 0.5), 0.10 if K.LOD == 0 else 0.4, 0.06)
    top = y0 + rise * turns
    for q in range(5):                                    # the glass drums between the turns: galleries behind it
        y, r = (q * rise if q else 0.0), rad(max(q - 1, 0)) - 2.6; revolve('glass_g', [(r, y), (r, y + rise + (3.0 if q == 4 else 0))], m, (round(TAU * r / 3.0), rise, y + 8 * rise))
    r = rad(3.4); revolve('white', [(r, top + 2.2), (r + 0.4, top + 2.6), (r - 1.0, top + 3.2)], m); revolve('vault', [(r - 1.0, top + 3.2), (r * 0.72, top + 6.4), (r * 0.36, top + 8.0), (0.3, top + 8.5)], m if K.LOD == 0 else 24); lid('floor', circle(r - 1.2, 36), top + 1.0)
    if K.LOD == 0:
        for i in range(24): a = TAU * i / 24; Q = [polar(x, a, y) for x, y in ((r - 1.0, top + 3.2), (r * 0.72, top + 6.4), (r * 0.36, top + 8.0), (0.3, top + 8.5))]; [beam('fin', Q[k], Q[k + 1], norm((math.sin(a), 1.2, math.cos(a))), 0.14, 0.16) for k in range(3)]
        light_ = [(0.0, top - 1.0, 0.0)]; [room_light(8 * math.sin(a), y, 8 * math.cos(a), 1.6, down=True) for y in (4.6, 16.0) for a in (0.5, 2.6, 4.7)]
        for q in range(5): e = rad(max(q - 1, 0)) - 2.6; solid((-e * 0.9, q * rise, -e * 0.42), (e * 0.9, (q + 1) * rise, e * 0.42)); solid((-e * 0.42, q * rise, -e * 0.9), (e * 0.42, (q + 1) * rise, e * 0.9)); solid((-e * 0.7, q * rise, -e * 0.7), (e * 0.7, (q + 1) * rise, e * 0.7))
        for q in range(2):
            n = (0, 0, 1 if q == 0 else -1); c = (0, 0, n[2] * (rad(0) - 2.6)); DOORS.append((c, n, 4.0))
            for x in (-2.2, 2.2): box('white', (x - 0.25, 0, c[2] - 0.1), (x + 0.25, 4.2, c[2] + 4.6 * n[2]))
            box('white', (-2.45, 4.2, c[2] - 0.1), (2.45, 4.7, c[2] + 4.6 * n[2])); box('neon_a', (-2.2, 4.14, c[2] + 4.4 * n[2]), (2.2, 4.19, c[2] + 4.5 * n[2]))
        for i in range(6): a = TAU * i / 6; wash(polar(27.0, a, 0.3), (-0.25 * math.sin(a), 1, -0.25 * math.cos(a)), 0.9, 24, 52, 36, 'a' if i % 2 else 'w')


# ------------------------------------------------------------------------------------------------ THE HALO, 206 m
def halo():
    """A slim dark tower that wears a ring: a hundred and fifty metres up a round deck goes about it like a saucer, light running round under it."""
    base, fl, h = 11.0, 4.0, 11.5; n = 46; top = base + fl * n; c = 3.6
    P = [(h - c, h), (h, h - c), (h, -h + c), (h - c, -h), (-h + c, -h), (-h, -h + c), (-h, h - c), (-h + c, h)]
    wall_uv('glass', P, base, top, 1.6, 0, n); lid('soffit_d', P, base, up=False); lid('roof', P, top)
    if K.LOD < 2:
        L = resample(P, 48 if K.LOD == 0 else 16)
        for i, p in enumerate(L): beam('fin_d', at3(p, base - 0.6), at3(p, top + 5.0 + 4.0 * math.sin(TAU * i / len(L))), nrm(L, i), 0.22 if K.LOD == 0 else 0.5, 0.7 if i % 3 == 0 else 0.4, back=False)
    if K.LOD == 0:
        for k in range(1, n): band('metal_d', P, base + fl * k - 0.1, base + fl * k + 0.1, 0.14 if k % 4 else 0.5, 0.0)
    for i in (1, 3, 5, 7):                                # (two corners of light the whole way up, two dark ones)
        p = lerp2(P[i], P[i - 1], 0.5); g = 'neon_v' if i % 4 == 1 else 'neon_c'; beam(g, at3(p, base), at3(p, top + 4), norm((p[0], 0, p[1])), (0.30, 0.8, 1.5)[K.LOD], 0.75)
    m = 72 if K.LOD == 0 else 36 if K.LOD == 1 else 18
    for y, R, w, k, g in ((150.0, 31.0, 7.5, 1.0, 'neon_c'), (78.0, 21.5, 4.5, 0.62, 'neon_v')):
        r = R - w
        revolve('white', [(r + 0.6, y), (R - 2.0 * k, y + 0.6 * k)], m)
        revolve('screen_flow', [(R - 2.0 * k, y + 0.6 * k), (R, y + 2.2 * k)], m, (TAU * R, 1.0, 0.0)) if K.LOD < 2 else revolve('crown_c', [(R - 2.0 * k, y + 0.6 * k), (R, y + 2.2 * k)], m)
        revolve(g, [(R, y + 2.2 * k), (R + 0.22, y + 2.5 * k), (R, y + 2.8 * k)], m)
        revolve('glass_g', [(R, y + 2.8 * k), (R - 0.5, y + 6.2 * k)], m, (round(TAU * R / 2.6), 3.4 * k, y + 2.8 * k + 8 * 3.4 * k)); revolve('fin', [(R - 0.5, y + 6.2 * k), (R + 0.3, y + 6.5 * k), (R - 1.4, y + 7.4 * k)], m)
        revolve('terrace', [(R - 1.4, y + 7.4 * k), (r, y + 7.4 * k)], m); revolve('fin', [(r, y + 7.4 * k), (r - 0.4, y + 3.5 * k), (r + 0.6, y)], m)      # (its inner side)
        revolve('neon_w' if K.LOD < 2 else 'crown_v', [(r - 0.42, y + 3.8 * k), (r - 0.44, y + 3.3 * k)], m)
        for i in range(4):                                # the bridges to the tower, their props
            a = TAU * i / 4; o = polar(1.0, a, 0.0); s = (o[2], 0, -o[0]); p0, p1 = mul(o, h - 0.5), mul(o, r + 0.4)
            beam('fin', add(p0, (0, y + 3.0 * k, 0)), add(p1, (0, y + 3.0 * k, 0)), (0, 1, 0), 3.2, 3.6 * k, back=True)
            for q in (-1.2, 1.2): beam('fin_d', add(add(p0, mul(s, q)), (0, y - 15.0 * k, 0)), add(add(p1, mul(s, q)), (0, y + 1.0, 0)), norm(add(o, (0, -1, 0))), 0.5, 0.5, back=True)
        if K.LOD == 0:
            with part('p'): revolve('rail_glass', [(R - 1.5, y + 7.4 * k), (R - 1.5, y + 8.5 * k)], m)
            for i in range(16): a = TAU * i / 16; solid(sub(polar(R - w / 2, a, y), (w * 0.62, 0, w * 0.62)), add(polar(R - w / 2, a, y + 7.4 * k), (w * 0.62, 0, w * 0.62)))
    for k in range(3): band('crown_v', P, top - 5.0 - 5 * k, top - 1.4 - 5 * k - 0.6 * k, 0.20, 0.0)
    if K.LOD < 2: plant_room(5.0, 5.0, top, 5.0); mast(0, 0, top + 5.0, top + 30.0, 0.4); roof_kit(P, top, (5.0, 5.0), 21)
    for x in (-1, 1):
        for z in (-1, 1):
            box('fin_d', (x * (h - 0.4), 0, z * (h - 4.2)), (x * (h - 1.6), base, z * (h - 2.8))); box('fin_d', (x * (h - 4.2), 0, z * (h - 0.4)), (x * (h - 2.8), base, z * (h - 1.6)))
            if K.LOD == 0: solid((x * (h - 0.4), 0, z * (h - 4.2)), (x * (h - 1.6), 5, z * (h - 2.8))); solid((x * (h - 4.2), 0, z * (h - 0.4)), (x * (h - 2.8), 5, z * (h - 1.6)))
    lobby(resample(rounded(8.4, 8.4, 2.0, 5), 22), base - 0.4, (3.6, 3.6), door_sides=(0.0, 0.5), seed=17)
    if K.LOD == 0:
        solid((-h, base, -h), (h, top, h))
        for x, z, g in ((16, 0, 'v'), (-16, 0, 'v'), (0, 16, 'c'), (0, -16, 'c')): wash((x, 0.4, z), (-x * 0.004, 1, -z * 0.004), 2.6, 14, 34, 110, g)


# ------------------------------------------------------------------------------------------------ THE FRAME, 104 m
def frame():
    """A building as a picture's frame, over the middle of the lake quarter: who comes down from the passage sees the hills in it, and a moon of light."""
    X, T, D = 45.0, 13.0, 9.0; H, U = 104.0, 18.0; fl = 4.0; y0 = 9.0
    # outside and in: a ring with square corners, each face in storeys
    for s in (1, -1):
        z = s * D; q = lambda x0, x1, a, b: guv('glass', [(x0, a, z), (x1, a, z), (x1, b, z), (x0, b, z)], [(x0 * s / 1.6, (a - y0) / fl), (x1 * s / 1.6, (a - y0) / fl), (x1 * s / 1.6, (b - y0) / fl), (x0 * s / 1.6, (b - y0) / fl)], (0, 0, s))
        q(-X, -X + T, y0, H); q(X - T, X, y0, H); q(-X + T, X - T, H - U, H)
    for s in (1, -1):
        guv('glass', [(s * X, y0, -D), (s * X, y0, D), (s * X, H, D), (s * X, H, -D)], [(0, 0), (11, 0), (11, (H - y0) / fl), (0, (H - y0) / fl)], (s, 0, 0))
        guv('white', [(s * (X - T), y0, -D), (s * (X - T), y0, D), (s * (X - T), H - U, D), (s * (X - T), H - U, -D)], [(0, 0), (11, 0), (11, 20), (0, 20)], (-s, 0, 0))
        poly('soffit', [(s * X, y0, -D), (s * (X - T), y0, -D), (s * (X - T), y0, D), (s * X, y0, D)], (0, -1, 0))
    media('screen_koi', (-X + T + 1, H - U - 0.05, -D + 1), (X - T - 1, H - U - 0.05, -D + 1), (X - T - 1, H - U - 0.05, D - 1), (-X + T + 1, H - U - 0.05, D - 1), 31, 2 * (X - T - 1), 2 * D - 2)      # (the lintel's underside: water with fish in it, over your head)
    poly('white', [(-X + T, H - U, -D), (X - T, H - U, -D), (X - T, H - U, D), (-X + T, H - U, D)], (0, -1, 0)) if K.LOD == 2 else None
    lid('roof', [(X, D), (X, -D), (-X, -D), (-X, D)], H)
    w = (1.1, 1.5, 2.2)[K.LOD]
    for s in (1, -1):                                     # the white edges, a line of light on the inner one
        z = s * D; o = (0, 0, s)
        for a, b in (((-X, y0), (-X, H)), ((X, y0), (X, H)), ((-X, H - 0.4), (X, H - 0.4)), ((-X + T, y0), (-X + T, H - U)), ((X - T, y0), (X - T, H - U)), ((-X + T, H - U), (X - T, H - U)), ((-X, y0), (-X + T, y0)), ((X - T, y0), (X, y0))):
            beam('white', (*a, z), (*b, z), o, w, 0.7)
        for a, b in (((-X + T, y0), (-X + T, H - U)), ((X - T, y0), (X - T, H - U)), ((-X + T, H - U), (X - T, H - U))): beam('neon_m' if s > 0 else 'neon_c', (*a, z + s * 0.7), (*b, z + s * 0.7), o, (0.28, 0.7, 1.4)[K.LOD], 0.06)
        if K.LOD == 0:
            for k in range(1, 24):
                y = y0 + fl * k
                if y > H - 1: continue
                for x0, x1 in ((-X, -X + T), (X - T, X)) if y < H - U else ((-X, X),): beam('fin_d', (x0, y, z), (x1, y, z), o, 0.18, 0.30)
            for i in range(0, 57):
                x = -X + 1.6 * i
                beam('fin', (x, (y0 if abs(x) > X - T else H - U), z), (x, H, z), o, 0.12, 0.42) if i % 2 else None
    if K.LOD < 2:
        for t in range(1, 20):                            # (ledges up the inside of the legs, a light in every third)
            y = y0 + fl * t
            if y < H - U:
                for s in (1, -1): box('white' if t % 3 else 'neon_v', (s * (X - T), y - 0.12, -D), (s * (X - T - 0.35), y + 0.12, D), fine=t % 3 != 0)
    # the moon: a sphere of light on six cables
    c, R = (0.0, 50.0, 0.0), 10.5; m = 40 if K.LOD == 0 else 20 if K.LOD == 1 else 10; Q = 20 if K.LOD == 0 else 10 if K.LOD == 1 else 5
    revolve('screen_flow', [(max(R * math.sin(math.pi * i / Q), 0.02), c[1] - R * math.cos(math.pi * i / Q)) for i in range(Q + 1)], m, (TAU * R, 1.0, c[1] - R))
    for y in (-0.72, 0.0, 0.72): e = R * math.sqrt(1 - y * y); revolve('black', [(e + 0.02, c[1] + R * y - 0.22), (e + 0.35, c[1] + R * y), (e + 0.02, c[1] + R * y + 0.22)], m)
    if K.LOD < 2:
        for s in (1, -1):
            for y in (20.0, 50.0, H - U - 2.0): a = (s * (X - T), y, 0.0); d = norm(sub(a, c)); cyl('metal_d', add(c, mul(d, R + 0.2)), a, 0.10 if K.LOD == 0 else 0.2, 6 if K.LOD == 0 else 3, caps=False)
    if K.LOD < 2:
        for s in (-1, 1):
            with move(s * 30, 0, 0): plant_room(5.0, 4.0, H, 3.4)
        roof_kit([(X, D), (X, -D), (-X, -D), (-X, D)], H, (7.0, 5.0), 31)
        for x in range(-40, 41, 8): box('crown_v', (x - 3.0, H + 0.2, -D + 0.1), (x + 3.0, H + 2.2, -D + 0.3)); box('crown_c', (x - 3.0, H + 0.2, D - 0.3), (x + 3.0, H + 2.2, D - 0.1))
    for s in (1, -1):                                     # the feet: halls behind glass under either leg
        for x in (s * (X - 1.0), s * (X - T + 1.0)):
            for z in (-D + 1.0, 0.0, D - 1.0):
                box('white', (x - 0.6, 0, z - 0.6), (x + 0.6, y0, z + 0.6), skip='yY')
                if K.LOD == 0: solid((x - 0.6, 0, z - 0.6), (x + 0.6, y0, z + 0.6))
        k = len(DOORS)
        with move(s * (X - T / 2), 0, 0): lobby(resample([(5.2, 8.0), (5.2, -8.0), (-5.2, -8.0), (-5.2, 8.0)], 18), y0 - 0.4, (2.2, 3.2), door_sides=(0.04, 0.54), seed=18 + s)
        DOORS[k:] = [(add(c, (s * (X - T / 2), 0, 0)), f, h) for c, f, h in DOORS[k:]]
        if K.LOD == 0: solid((s * (X - T), y0, -D), (s * X, H, D))
    if K.LOD == 0:
        solid((-X + T, H - U, -D), (X - T, H, D))
        for s in (1, -1): K.P.col.append('lightin 0 %.1f %.1f 5.0 spot 0 -1 %.2f 30 76 night reach 60 colour 0.45 0.30 1.2 glow' % (c[1] - 6.0, s * 9.0, 0.25 * s)); glow_lamp((s * 24.0, 12.0, 0), (0, -1, 0), 3.0, 36, 74, 24, 'm' if s > 0 else 'c')


# ------------------------------------------------------------------------------------------------ THE PAGODA, 150 m
def pagoda():
    """Twelve roofs over one another, their corners turned up, light under every one and a lantern on every corner."""
    n = 12; y = 9.0; rnd = random.Random(3)
    oct_ = lambda r: [(r * math.sin(TAU * (i + 0.5) / 8), r * math.cos(TAU * (i + 0.5) / 8)) for i in range(8)]
    P0 = oct_(19.0)
    for q in range(n):
        r = 18.0 * (1 - 0.047 * q); fl = 3.9; k = 3 if q < 4 else 2; h = fl * k * (0.92 if q > 7 else 1.0); E = oct_(r)
        wall_uv('glass_b' if q % 3 == 1 else 'glass', E, y, y + h, 1.5, 0 + 4 * q, k + 4 * q)
        if K.LOD < 2:
            for i in range(8): beam('sofa_r' if K.LOD else 'wall_r', at3(E[i], y), at3(E[i], y + h), norm((E[i][0], 0, E[i][1])), 0.8, 0.5)
        if K.LOD == 0:
            for j in range(k): band('metal_b', E, y + fl * j - 0.12, y + fl * j + 0.14, 0.34, 0.0)
            for i in range(8):                            # (uprights of bronze between the windows)
                for t in (0.2, 0.4, 0.6, 0.8): p = lerp2(E[i], E[(i + 1) % 8], t); beam('metal_b', at3(p, y), at3(p, y + h), nrm3(E[i], E[(i + 1) % 8]), 0.16, 0.3)
        y += h
        # its roof: a skirt that hangs out, hollow like a bow, its corners up
        o = 5.4 * (1 - 0.035 * q); A = oct_(r * 0.86); lift = 1.7
        S = 6 if K.LOD == 0 else 2 if K.LOD == 1 else 1
        for i in range(8):
            j = (i + 1) % 8
            for s in range(S):
                t0, t1 = s / S, (s + 1) / S; up = lambda t: lift * abs(2 * t - 1) ** 2.4
                w = lambda t: 1.0 + 0.05 * abs(2 * t - 1) ** 2
                inn = [lerp2(A[i], A[j], t) for t in (t0, t1)]; mm = [lerp2(oct_(r + o * 0.42)[i], oct_(r + o * 0.42)[j], t) for t in (t0, t1)]; out = [mul2(lerp2(oct_(r + o)[i], oct_(r + o)[j], t), w(t)) for t in (t0, t1)]
                nrm_ = nrm3(E[i], E[j]); hi, md = y + 3.1, y + 1.05
                if K.LOD == 2: poly('fin_d', [at3(inn[0], hi), at3(inn[1], hi), at3(out[1], y + lift * 0.6), at3(out[0], y + lift * 0.6)], (nrm_[0], 1.5, nrm_[2])); poly('soffit', [at3(E[i], y), at3(E[j], y), at3(out[1], y + lift * 0.6 - 0.3), at3(out[0], y + lift * 0.6 - 0.3)], (0, -1, 0)); continue
                poly('fin_d', [at3(inn[0], hi), at3(inn[1], hi), at3(mm[1], md + 0.35 * up(t1)), at3(mm[0], md + 0.35 * up(t0))], (nrm_[0], 1.4, nrm_[2])); poly('fin_d', [at3(mm[0], md + 0.35 * up(t0)), at3(mm[1], md + 0.35 * up(t1)), at3(out[1], y + up(t1)), at3(out[0], y + up(t0))], (nrm_[0], 2.4, nrm_[2]))
                poly('soffit', [at3(lerp2(E[i], E[j], t0), y), at3(lerp2(E[i], E[j], t1), y), at3(out[1], y + up(t1) - 0.32), at3(out[0], y + up(t0) - 0.32)], (0, -1, 0))
                beam('neon_a' if q % 3 else 'neon_m', at3(out[0], y + up(t0) - 0.16), at3(out[1], y + up(t1) - 0.16), nrm_, 0.18 if K.LOD == 0 else 0.5, 0.10)
                beam('wall_r', at3(out[0], y + up(t0) + 0.06), at3(out[1], y + up(t1) + 0.06), nrm_, 0.28, 0.06, fine=True)
            if K.LOD == 0:
                for t in range(1, 6):                     # (rolls of tile down the slope; rafters under it)
                    t = t / 6; a, b, c = lerp2(A[i], A[j], t), lerp2(oct_(r + o * 0.42)[i], oct_(r + o * 0.42)[j], t), lerp2(oct_(r + o)[i], oct_(r + o)[j], t); up = lift * abs(2 * t - 1) ** 2.4
                    beam('black', at3(a, hi), at3(b, md + 0.35 * up), (0, 1, 0), 0.22, 0.16); beam('black', at3(b, md + 0.35 * up), at3(c, y + up), (0, 1, 0), 0.22, 0.16)
                e = mul2(oct_(r + o)[i], 1.05); c = at3(e, y + lift - 0.4)       # the lantern on the corner
                cyl('black', c, add(c, (0, -0.8, 0)), 0.03, 4, caps=False); cyl('lantern_r', add(c, (0, -2.1, 0)), add(c, (0, -0.8, 0)), 0.42, 8, 0.42); cyl('metal_b', add(c, (0, -0.8, 0)), add(c, (0, -0.68, 0)), 0.30, 8); cyl('metal_b', add(c, (0, -2.22, 0)), add(c, (0, -2.1, 0)), 0.30, 8)
        if q == n - 1: lid('fin_d', A, y + 3.1)
        if K.LOD == 0: solid((-r * 0.9, y - h, -r * 0.9), (r * 0.9, y + 1, r * 0.9))
        y += 0.9
    # the spire: rings that grow smaller, a ball of light
    y += 2.0; cyl('metal_b', (0, y, 0), (0, y + 20, 0), 0.5, 10 if K.LOD == 0 else 4, 0.12, caps=False)
    for i in range(7 if K.LOD < 2 else 0): e = 2.6 - 0.28 * i; revolve('neon_a' if i % 2 else 'metal_b', [(e - 0.25, y + 2 + 2.0 * i - 0.2), (e, y + 2 + 2.0 * i), (e - 0.25, y + 2 + 2.0 * i + 0.2)], 20 if K.LOD == 0 else 10)
    revolve('lantern_w', [(0.02, y + 16.6), (0.9, y + 17.3), (0.9, y + 18.2), (0.02, y + 19.0)], 14 if K.LOD == 0 else 6)
    # the foot: a hall in a ring of red columns under the first roof of its own
    lid('soffit', P0, 9.0, up=False)
    for c in resample(oct_(21.0), 24):
        cyl('wall_r', (c[0], 0, c[1]), (c[0], 8.4, c[1]), 0.5, 12 if K.LOD == 0 else 4, caps=False)
        if K.LOD == 0: cyl('metal_b', (c[0], 0, c[1]), (c[0], 0.5, c[1]), 0.66, 12); solid((c[0] - 0.5, 0, c[1] - 0.5), (c[0] + 0.5, 5, c[1] + 0.5))
    band('wall_r', oct_(21.4), 8.0, 9.1, 0.0, -3.2); E = oct_(24.0); A = oct_(18.2)
    for i in range(8):
        j = (i + 1) % 8; o = nrm3(E[i], E[j]); poly('fin_d', [at3(A[i], 11.6), at3(A[j], 11.6), at3(E[j], 9.1), at3(E[i], 9.1)], (o[0], 1.6, o[2])); poly('soffit', [at3(oct_(21)[i], 9.0), at3(oct_(21)[j], 9.0), at3(E[j], 8.9), at3(E[i], 8.9)], (0, -1, 0)); beam('neon_m', at3(E[i], 9.0), at3(E[j], 9.0), o, 0.22 if K.LOD == 0 else 0.6, 0.1)
    lobby(resample(oct_(15.5), 28), 8.5, (5.0, 5.0), door_sides=(0.0625, 0.5625), seed=20)
    if K.LOD == 0:
        for i in range(4): a = TAU * (i + 0.5) / 4; wash(polar(26.5, a, 0.4), (-0.09 * math.sin(a), 1, -0.09 * math.cos(a)), 2.0, 16, 40, 96, 'a' if i % 2 else 'm')


def mul2(p, k): return (p[0] * k, p[1] * k)


# ------------------------------------------------------------------------------------------------ THE COCOON, 178 m
def cocoon():
    """A pine cone of glass: round in plan, widest at a third of its height, closed at the top, in a net of steel that winds up it both ways."""
    base, fl, H = 10.0, 4.0, 178.0
    def r(y): t = (y - base) / (H - base); return 14.8 * (1 + 0.42 * math.sin(math.pi * min(1.0, t * 0.92 + 0.08) ** 0.86)) * max(0.0, 1 - t ** 3.6) ** 0.62
    ys = [base + fl * k for k in range(0, 40)] + [base + 159 + 1.8 * i for i in range(0, 5)] + [H - 0.4] if K.LOD == 0 else [base + (H - base) * t for t in (0, 0.12, 0.25, 0.4, 0.55, 0.7, 0.82, 0.91, 0.97, 0.998)] if K.LOD == 1 else [base + (H - base) * t for t in (0, 0.25, 0.55, 0.8, 0.94, 0.998)]
    m = 48 if K.LOD == 0 else 24 if K.LOD == 1 else 12
    revolve('glass', [(r(y), y) for y in ys], m, (48, fl, base)); lid('soffit', circle(r(base), 32), base, up=False)
    n = 12 if K.LOD == 0 else 8 if K.LOD == 1 else 4; N = 66 if K.LOD == 0 else 22 if K.LOD == 1 else 10; top = H - 6.0
    for s in (1, -1):
        for i in range(n):
            P, O = [], []
            for k in range(N + 1):
                t = k / N; y = base - 0.4 + (top - base) * t; a = TAU * i / n + s * TAU * 0.62 * t; e = r(max(y, base)) + 0.25; P.append(polar(e, a, y)); O.append((math.sin(a), 0.0, math.cos(a)))
            lit = s > 0 and i % (n // 4) == 0 if n > 4 else s > 0
            ribbon('fin' if not lit else 'fin_d', P, O, (0.42, 0.7, 1.0)[K.LOD], 0.6, ('neon_g' if i % 2 else 'neon_c') if lit else None, (0.24, 0.6, 1.2)[K.LOD])
    if K.LOD == 0:
        for k in range(1, 40): y = base + fl * k; e = r(y); revolve('metal_d', [(e - 0.02, y - 0.09), (e + (0.45 if k % 4 == 0 else 0.16), y - 0.09), (e + (0.45 if k % 4 == 0 else 0.16), y + 0.09), (e - 0.02, y + 0.09)], m)
    revolve('white', [(r(top), top - 0.6), (r(top) + 0.7, top), (r(top), top + 0.6)], m)
    revolve('crown_c', [(r(H - 24) + 0.12, H - 24), (r(H - 19) + 0.12, H - 19)], m); revolve('crown_v', [(r(H - 15) + 0.12, H - 15), (r(H - 11) + 0.12, H - 11)], m)
    mast(0, 0, H - 1, H + 14, 0.3)
    for i in range(12):
        a = TAU * (i + 0.5) / 12; f = polar(r(base) + 1.6, a + 0.12, 0); t = polar(r(base), a, base)
        for s in (1, -1): f = polar(r(base) + 1.6, a + 0.13 * s, 0); cyl('fin', f, t, 0.38, 10 if K.LOD == 0 else 4, 0.30, caps=False)
        if K.LOD == 0: q = polar(r(base) + 1.4, a, 0); solid((q[0] - 1.6, 0, q[2] - 1.6), (q[0] + 1.6, 2.6, q[2] + 1.6)) if i % 3 else None
    lobby(circle(r(base) - 3.2, 26), base - 0.4, (4.8, 4.8), door_sides=(0.0, 0.5), seed=21)
    if K.LOD == 0:
        for k in range(7): y = base + 24 * k; e = min(r(y), r(min(y + 24, H - 1))) * 0.75; solid((-e, y, -e), (e, y + 24, e))
        for i in range(4): a = TAU * i / 4; wash(polar(24, a, 0.4), (-0.02 * math.sin(a), 1, -0.02 * math.cos(a)), 2.0, 16, 38, 88, 'g' if i % 2 else 'c')


# ------------------------------------------------------------------------------------------------ THE HIVE, 92 m
def hive():
    """A cliff of small homes: every balcony somebody's own - closed in, painted, hung with washing, with a sign, a garden, a machine for the heat."""
    X, D, fl, n, base = 31.0, 9.0, 3.3, 25, 6.0; top = base + fl * n; rnd = random.Random(99); bay = 3.875; nb = 16
    E = [(X, D), (X, -D), (-X, -D), (-X, D)]
    wall_uv('flats', E, base, top, bay / 2, 0, n); lid('roof', E, top)
    if K.LOD == 2:
        for k in range(0, n, 5): band('band', E, base + fl * k - 0.5, base + fl * k + 0.9, 0.9, 0.0)
        for x in (-20.0, 4.0): beam('script_m', (x, base + 8, D + 0.5), (x, base + 60, D + 0.5), (0, 0, 1), 2.6, 0.5)
    G = ('band', 'band', 'roof', 'pod_t', 'wall_r', 'band', 'cloth_i', 'pod_o')
    if K.LOD < 2:
        for s in (1, -1):
            with move(0, 0, 0, 0 if s > 0 else 180):
                for k in range(n):
                    y = base + fl * k
                    box('band', (-X, y - 0.16, D), (X, y + 0.06, D + 1.45), skip='z')
                    if K.LOD == 1:
                        if k % 2 == 0: box('band', (-X, y, D + 1.35), (X, y + 1.0, D + 1.45), skip='zyxX')
                        continue
                    for b in range(nb):
                        x0, x1 = -X + bay * b, -X + bay * (b + 1); t, t2, t3 = rnd.random(), rnd.random(), rnd.random(); z = D + 1.45; g = G[int(t2 * 8)]
                        box('band', (x0 - 0.07, y, D), (x0 + 0.07, y + fl - 0.16, z - 0.05), skip='yYz')
                        if t < 0.30: box(g, (x0 + 0.1, y, z - 0.10), (x1 - 0.1, y + 1.0, z), skip='y')      # a solid parapet
                        elif t < 0.55:                    # bars
                            box('metal_l', (x0 + 0.07, y + 0.98, z - 0.07), (x1 - 0.07, y + 1.04, z - 0.01))
                            for i in range(9): u = x0 + 0.3 + (bay - 0.6) * i / 8; quad('metal_l', (u - 0.02, y, z - 0.03), (u + 0.02, y, z - 0.03), (u + 0.02, y + 1.0, z - 0.03), (u - 0.02, y + 1.0, z - 0.03))
                        elif t < 0.80:                    # closed in: a box of glass and panels with its light on
                            e = 0.35 * t3; box(g, (x0 + 0.1, y, D), (x1 - 0.1, y + 1.05, z + e), skip='yzY'); box(g, (x0 + 0.1, y + fl - 0.7, D), (x1 - 0.1, y + fl - 0.16, z + e), skip='yYz')
                            quad('pod_w%d' % int(t3 * 3), (x0 + 0.1, y + 1.05, z + e - 0.05), (x1 - 0.1, y + 1.05, z + e - 0.05), (x1 - 0.1, y + fl - 0.7, z + e - 0.05), (x0 + 0.1, y + fl - 0.7, z + e - 0.05))
                            for i in range(4): u = x0 + 0.1 + (bay - 0.2) * i / 3; box('metal_d', (u - 0.04, y + 1.05, z + e - 0.05), (u + 0.04, y + fl - 0.7, z + e + 0.02), skip='yYz')
                        else:                             # a bay window in a frame of light
                            box('black', (x0 + 0.5, y + 0.3, D), (x1 - 0.5, y + fl - 0.5, z + 0.5), skip='z'); quad('pod_w%d' % int(t3 * 3), (x0 + 0.7, y + 0.5, z + 0.52), (x1 - 0.7, y + 0.5, z + 0.52), (x1 - 0.7, y + fl - 0.7, z + 0.52), (x0 + 0.7, y + fl - 0.7, z + 0.52))
                            if t2 < 0.4: g = ('neon_c', 'neon_m', 'neon_v', 'neon_a')[int(t3 * 4)]; [box(g, (a, y + 0.38, z + 0.50), (a + 0.07, y + fl - 0.58, z + 0.56)) for a in (x0 + 0.56, x1 - 0.63)]; box(g, (x0 + 0.56, y + 0.38, z + 0.50), (x1 - 0.56, y + 0.45, z + 0.56)); box(g, (x0 + 0.56, y + fl - 0.65, z + 0.50), (x1 - 0.56, y + fl - 0.58, z + 0.56))
                        with part('p'):
                            if t2 > 0.62 and t < 0.80: u = x0 + 0.5 + 2.0 * t3; box('white', (u, y + 1.6, D + 0.02), (u + 0.85, y + 2.15, D + 0.36)); cyl('metal_d', (u + 0.32, y + 1.87, D + 0.36), (u + 0.32, y + 1.87, D + 0.38), 0.21, 10)
                            if 0.30 < t < 0.55 and t2 < 0.5:        # washing on a line
                                for i in range(5): u = x0 + 0.5 + 0.6 * i; q = ('petal_w', 'cloth_i', 'sofa_r', 'pod_t', 'petal_y')[(i + int(t3 * 5)) % 5]; h = 0.5 + 0.35 * ((i * 7 + b) % 3) / 2; cloth(q, [(u, y + 2.3 - h, z - 0.2), (u + 0.46, y + 2.3 - h, z - 0.2), (u + 0.46, y + 2.3, z - 0.2), (u, y + 2.3, z - 0.2)], (0, 0, 1))
                                cyl('black', (x0 + 0.1, y + 2.31, z - 0.2), (x1 - 0.1, y + 2.31, z - 0.2), 0.012, 3, caps=False)
                        if t < 0.55 and t3 > 0.55: box('planter', (x0 + 0.4, y + 0.98, z - 0.02), (x1 - 0.4, y + 1.2, z + 0.24)); leaves((0.5 * (x0 + x1), z + 0.1), y + 1.18, k * 40 + b + (0 if s > 0 else 9000))
                if K.LOD == 0:
                    for b in (3, 9, 13): x = -X + bay * b; cyl('metal_d', (x + 0.35, base, D + 0.2), (x + 0.35, top, D + 0.2), 0.09, 6, caps=False)
        for x, z, o in ((X, 0, 1), (-X, 0, -1)):          # the stairs at either end: a tower of landings with a lamp on each
            box('roof', (x, 0, z - 3.2), (x + o * 3.4, top + 3.0, z + 3.2), skip='y');
            for k in range(n): y = base + fl * k; box('glow_soft' if k % 3 else 'neon_a', (x + o * 3.42, y + 0.9, z - 1.6), (x + o * 3.46, y + 2.3, z + 1.6), fine=K.LOD > 0)
    for q, (x, s, a, b, g, k) in enumerate(((-X + 5 * bay, 1, 12, 42, 'script_m', 41), (-X + 12 * bay, 1, 26, 62, 'script_c', 42), (-X + 3 * bay, -1, 20, 50, 'script_a', 43), (-X + 10 * bay, -1, 34, 74, 'script_v', 44))): sign((x, s * (D + 1.4)), (0, s), a, b, 2.8, g, k)
    # the roof: huts, tanks, aerials, a great sign that shows itself to the whole city
    if K.LOD < 2:
        for i in range(9): x = -X + 4 + 6.6 * i; w, h = 1.8 + rnd.random(), 2.2 + rnd.random(); z = rnd.uniform(-4, 4); box(G[int(rnd.random() * 8)], (x - w, top, z - 1.8), (x + w, top + h, z + 1.8), skip='y'); quad('pod_w0', (x - 0.6, top + 0.9, z + 1.83), (x + 0.6, top + 0.9, z + 1.83), (x + 0.6, top + 1.7, z + 1.83), (x - 0.6, top + 1.7, z + 1.83))
        for x in (-22.0, 14.0): cyl('metal_l', (x, top + 2.4, -5.0), (x, top + 5.4, -5.0), 1.7, 14 if K.LOD == 0 else 7); [cyl('metal_d', (x + 1.2 * a, top, -5.0 + 1.2 * b), (x + 1.2 * a, top + 2.4, -5.0 + 1.2 * b), 0.09, 4, caps=False) for a in (-1, 1) for b in (-1, 1)]
    screen('screen_lines', (-16.0, D - 2.0), (16.0, D - 2.0), top + 4.0, top + 15.0, 45) if K.LOD < 2 else media('screen_lines', (-16, top + 4, D - 1), (16, top + 4, D - 1), (16, top + 15, D - 1), (-16, top + 15, D - 1), 45, 32, 11)
    for x in range(-15, 16, 6): beam('metal_d', (x, top, D - 2.4), (x, top + 15, D - 2.4), (0, 0, -1), 0.3, 0.3, back=True) if K.LOD < 2 else None
    # the foot: shops the whole length, both sides
    for s in (1, -1):
        with move(0, 0, 0, 0 if s > 0 else 180): shopfront(-X, X, D - 0.4, base, 61 + s, 8)
    if K.LOD == 0: solid((-X, 0, -D + 0.4), (X, top, D - 0.4)); solid((-X - 3.4, 0, -3.2), (X + 3.4, top, 3.2)); solid((-X, base, -D - 1.4), (X, top, D + 1.4))


NEON = ('neon_c', 'neon_m', 'neon_a', 'neon_v', 'neon_g')
SCRIPT = ('script_c', 'script_m', 'script_a', 'script_v', 'script_g', 'script_w')


def shopfront(x0, x1, z, h, seed, n):
    """A row of shops at the foot of a building, their front in the plane z: glass with a room behind it, piers, awnings, a sign over each, lanterns; a lamp of its colour before it."""
    R = random.Random(seed); w = (x1 - x0) / n; gh = min(3.5, h - 1.2)
    k = round((x1 - x0) / 3.0); quv('glass_g', (x0, 0.0, z), (x1, 0.0, z), (x1, gh, z), (x0, gh, z), 40.0 * seed, 40.0 * seed + k, -8.0, -7.0)
    box('black', (x0, gh, z - 0.1), (x1, h, z + 0.25), skip='z')
    for i in range(n):
        a, b = x0 + w * i, x0 + w * (i + 1); c = R.randrange(5); t = R.random(); g = NEON[c]
        media(SCRIPT[c], (a + 0.5, gh + 0.15, z + 0.42), (b - 0.5, gh + 0.15, z + 0.42), (b - 0.5, h - 0.25, z + 0.42), (a + 0.5, h - 0.25, z + 0.42), seed * 10 + i, max(3.0, round((w - 1.0) / (h - 0.4 - gh))), 1.0)
        if K.LOD: continue
        box('fin_d', (a - 0.28, 0, z - 0.1), (a + 0.28, gh, z + 0.42), skip='zy'); box('black', (a + 0.42, gh + 0.08, z + 0.2), (b - 0.42, h - 0.18, z + 0.40), skip='z')
        box(g, (a + 0.42, gh + 0.02, z + 0.36), (b - 0.42, gh + 0.08, z + 0.44))
        with part('p'):
            if t < 0.6:                                   # an awning
                q = ('sofa_r', 'cloth_i', 'pod_t', 'sofa')[R.randrange(4)]; cloth(q, [(a + 0.4, gh - 0.1, z + 0.3), (b - 0.4, gh - 0.1, z + 0.3), (b - 0.4, gh - 0.75, z + 1.75), (a + 0.4, gh - 0.75, z + 1.75)], (0, 1, 0.45)); cloth(q, [(a + 0.4, gh - 0.75, z + 1.75), (b - 0.4, gh - 0.75, z + 1.75), (b - 0.4, gh - 1.0, z + 1.76), (a + 0.4, gh - 1.0, z + 1.76)], (0, 0, 1))
            else:
                for u in range(4): lantern_at(a + w * (u + 0.5) / 4, gh - 0.25, z + 0.9, 'lantern_r' if c % 2 else 'lantern_w')
            for u in (0.25, 0.75): box('metal_d', (a + w * u - 0.03, 0, z), (a + w * u + 0.03, gh, z + 0.06), skip='zyY')
            box('floor_d', (a + 0.3, 0, z), (b - 0.3, 0.32, z + 0.08), skip='zy')
            if t > 0.35: s = a + w * (0.2 + 0.5 * R.random()); box('planter', (s, 0, z + 0.5), (s + 0.9, 0.55, z + 0.95)); leaves((s + 0.45, z + 0.72), 0.52, seed * 77 + i)
            if t < 0.3: s = a + w * 0.7; box('white', (s, 0.02, z + 0.5), (s + 0.7, 0.9, z + 0.54)); media(SCRIPT[(c + 2) % 6], (s + 0.05, 0.15, z + 0.55), (s + 0.65, 0.15, z + 0.55), (s + 0.65, 0.85, z + 0.55), (s + 0.05, 0.85, z + 0.55), seed + 3 * i, 1.0, 2.0)
        if i % 2 == 0: glow_lamp((0.5 * (a + b) + w * 0.5 * (i % 4 == 0), gh + 0.3, z + 1.7), (0, -1, 0.15), 1.5, 38, 76, 11, 'cmavg'[c])


def lantern_at(x, y, z, g):
    """A paper lantern on its cord."""
    cyl('black', (x, y - 0.18, z), (x, y + 0.25, z), 0.012, 3, caps=False); K_ = [(0.10, y - 0.72), (0.23, y - 0.60), (0.27, y - 0.45), (0.23, y - 0.30), (0.10, y - 0.18)]
    with move(x, 0, z): revolve(g, K_, 9)


# ------------------------------------------------------------------------------------------------ THE LANTERN STREETS' HOUSES, 14 - 34 m
def house(x0, x1, D, n, seed, kind):
    """One narrow house of a row, from x0 to x1, D deep to either side: n storeys over a shop; kind: how its front is made."""
    R = random.Random(seed); base = 4.6; fl = 3.4; top = base + fl * n; w = x1 - x0
    wall = ('tile_w', 'wall_r', 'black', 'band', 'wall_g', 'roof', 'stone', 'white')[kind % 8]; g = NEON[R.randrange(5)]
    for s in (1, -1):
        d = D - (0.0 if kind % 3 else 0.35)
        with move(0, 0, 0, 0 if s > 0 else 180):
            a, b = (x0, x1) if s > 0 else (-x1, -x0)
            bays = max(2, round(w / 2.6)); q = w / bays
            quv('flats' if kind % 4 != 2 else 'glass_b', (a, base, d), (b, base, d), (b, top, d), (a, top, d), 30.0 * seed, 30.0 * seed + bays * (2 if kind % 4 == 2 else 1), 0.0, float(n))
            if K.LOD == 2: continue
            for i in range(bays + 1):                     # piers and belts: the wall round its windows
                x = a + q * i; pw = 0.5 if kind % 2 else 0.34; box(wall, (max(a, x - pw), base, d), (min(b, x + pw), top, d + 0.28), skip='yYz')
            for k in range(n + 1): y = base + fl * k; box(wall, (a, y - 0.55, d), (b, min(y + (0.75 if kind % 3 == 1 else 0.30), top + 0.9), d + 0.24), skip='z')
            if K.LOD: continue
            for k in range(n):
                y = base + fl * k
                for i in range(bays):
                    x = a + q * i; t, t2 = R.random(), R.random()
                    if kind % 3 == 0 and t < 0.62:        # a balcony
                        box('band', (x + 0.35, y - 0.12, d), (x + q - 0.35, y + 0.05, d + 1.25), skip='z'); box('metal_d', (x + 0.35, y + 0.95, d + 1.19), (x + q - 0.35, y + 1.02, d + 1.25))
                        for u in range(7): v = x + 0.38 + (q - 0.76) * u / 6; quad('metal_d', (v - 0.018, y, d + 1.22), (v + 0.018, y, d + 1.22), (v + 0.018, y + 0.96, d + 1.22), (v - 0.018, y + 0.96, d + 1.22))
                        if t2 < 0.4: leaves((x + q / 2, d + 0.9), y + 0.05, seed * 100 + k * 10 + i)
                    elif t2 < 0.30:                       # a shade over the window; a lit frame
                        box(g if t2 < 0.10 else 'metal_d', (x + 0.45, y + fl - 0.62, d + 0.25), (x + q - 0.45, y + fl - 0.52, d + 0.75))
                    with part('p'):
                        if t2 > 0.60: u = x + 0.55 + 0.6 * t; box('white', (u, y + 0.32, d + 0.25), (u + 0.80, y + 0.86, d + 0.60)); cyl('metal_d', (u + 0.30, y + 0.59, d + 0.60), (u + 0.30, y + 0.59, d + 0.62), 0.20, 10); cyl('metal_l', (u + 0.7, y + 0.4, d + 0.3), (u + 0.7, y - 1.6, d + 0.3), 0.025, 4, caps=False)
            x = b - 0.22; cyl('metal_d', (x, 0, d + 0.36), (x, top, d + 0.36), 0.06, 6, caps=False)
            if n >= 5 and kind % 2 == 0:                  # the stairs outside: landings and flights zigzag
                u0, u1 = a + 0.8, min(a + 4.4, b - 0.6)
                for k in range(n):
                    y = base + fl * k; box('fin_d', (u0 - 0.5, y - 0.05, d + 0.3), (u1 + 0.5, y + 0.02, d + 1.35), skip=''); e0, e1 = (u0, u1) if k % 2 else (u1, u0)
                    if k < n - 1: beam('fin_d', (e0, y, d + 0.95), (e1, y + fl, d + 0.95), (0, 0, 1), 0.22, 0.42, back=True)
                    box('metal_d', (u0 - 0.5, y + 0.95, d + 1.31), (u1 + 0.5, y + 1.0, d + 1.35)); [box('metal_d', (v - 0.02, y, d + 1.31), (v + 0.02, y + 0.97, d + 1.35), skip='yY') for v in (u0 - 0.48, 0.5 * (u0 + u1), u1 + 0.48)]
    box(wall, (x0, top - 0.2, -D), (x1, top, D), skip='y')
    if K.LOD < 2:
        band(wall, [(x1, D), (x1, -D), (x0, -D), (x0, D)], top - 0.1, top + 0.9, 0.05, -0.25, bottom=False)
        for q in range(3):
            x, z = x0 + w * (0.25 + 0.5 * R.random()), (q - 1) * D * 0.55; t = R.random()
            if t < 0.35: cyl('metal_l', (x, top + 1.3, z), (x, top + 3.4, z), 1.1, 12 if K.LOD == 0 else 6); cyl('metal_d', (x, top, z), (x, top + 1.3, z), 0.7, 5, caps=False)
            elif t < 0.75: box('louvre', (x - 1.3, top, z - 0.9), (x + 1.3, top + 1.5, z + 0.9), skip='y')
            else: box('roof', (x - 1.4, top, z - 1.6), (x + 1.4, top + 2.5, z + 1.6), skip='y')
        for q in range(2): x, z = x0 + w * R.random(), D * R.uniform(-0.7, 0.7); cyl('metal_d', (x, top, z), (x, top + 4 + 3 * R.random(), z), 0.04, 4, 0.02, caps=False, fine=True)
    if K.LOD == 0: solid((x0, base, -D), (x1, top + 0.8, D))
    return top


def row(seed, heights, widths, D=7.5, tall=None):
    """A row of narrow houses wall to wall with a street on either side; signs stand out over both."""
    R = random.Random(seed); X = sum(widths) / 2; x = -X; tops = []
    for i, (n, w) in enumerate(zip(heights, widths)): tops.append((x, x + w, house(x, x + w, D, n, seed * 10 + i, seed + i * 3))); x += w
    for s in (1, -1):
        with move(0, 0, 0, 0 if s > 0 else 180): shopfront(-X, X, D - 0.3, 4.6, seed * 3 + s, round(2 * X / 5.4))
    for i, (a, b, top) in enumerate(tops):                # the signs: tall ones that stand out from the wall, one on each side of every other house
        for s in (1, -1):
            if (i + (s > 0)) % 2 and top < 26: continue
            y0 = 6.2 + 2 * R.random(); y1 = min(top - 0.5, y0 + 6 + 10 * R.random()); sign((a + 0.5 if s > 0 else b - 0.5, s * (D + 0.3)), (0, s), y0, y1, 1.5 + 0.5 * R.random(), SCRIPT[R.randrange(6)], seed * 7 + i * 2 + (s > 0))
            if K.LOD == 0: glow_lamp((a + 0.5 if s > 0 else b - 0.5, y0 + 0.5, s * (D + 1.6)), (0, -1, 0.3 * s), 1.6, 34, 76, 14, 'cmavg'[(i + seed) % 5])
    if K.LOD == 0:
        solid((-X, 0, -D + 0.4), (X, 4.6, D - 0.4))
        for s in (1, -1):
            for q in (0.22, 0.72): DOORS.append(((-X + 2 * X * q, 0.0, s * (D - 0.3)), (0, 0, s), 4.0))
    big = max(tops, key=lambda t: t[2])                   # and one picture on the tallest one's bare side
    if K.LOD < 2: a = big[0]; media('screen_koi' if seed % 2 else 'screen_flow', (a - 0.12, big[2] - 9.5, -4.5), (a - 0.12, big[2] - 9.5, 4.5), (a - 0.12, big[2] - 1.0, 4.5), (a - 0.12, big[2] - 1.0, -4.5), 50 + seed, 9.0, 8.5)


def rowa(): row(1, (4, 7, 5, 3, 6, 8), (7.0, 6.2, 8.4, 6.8, 7.4, 8.2))
def rowb(): row(2, (6, 3, 8, 5, 4), (8.4, 7.2, 7.8, 9.0, 7.6))
def rowc(): row(3, (5, 4, 3, 7), (7.6, 8.8, 7.2, 8.4))

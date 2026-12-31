# NEO CITY: NO HOUSE TWICE, the second half (neo_more.py says what this is): the Heights', two of the lantern quarter's and its canal houses.
from neo_more import *
from neo_towers import shopfront, NEON, SCRIPT
from highmill_lib import DOORS


# ------------------------------------------------------------------------------------------------ THE FOLDED RIBBON, 117 m
def fold():
    """One white band, two storeys thick, that goes to and fro seven times: glass between its layers, and an open deck with trees at every second end."""
    hx, hz, base, gap, th, n = 29.0, 12.0, 8.5, 8.4, 7.2, 7; m = pick(14, 6, 3); r = (gap + th) / 2
    y = lambda k: base + (gap + th) * k
    def slab(x0, x1, y0, y1, g='white'):                  # a layer: its white faces, rounded long edges, two storeys of glass let into its fronts
        for s in (1, -1):
            z = hz * s; f = lambda x, h: (x, h, z)
            quv('glass_s', *((f(x0, y0 + 0.7), f(x1, y0 + 0.7), f(x1, y1 - 0.7), f(x0, y1 - 0.7)) if s > 0 else (f(x1, y0 + 0.7), f(x0, y0 + 0.7), f(x0, y1 - 0.7), f(x1, y1 - 0.7))), 0, round((x1 - x0) / 1.8), 0, 2)
            box(g, (x0, y0, z - 0.1 if s > 0 else z - 0.7), (x1, y0 + 0.7, z + 0.7 if s > 0 else z + 0.1), skip=''); box(g, (x0, y1 - 0.7, z - 0.1 if s > 0 else z - 0.7), (x1, y1, z + 0.7 if s > 0 else z + 0.1), skip='')
            if K.LOD == 0:
                box('metal_l', (x0, (y0 + y1) / 2 - 0.12, z if s > 0 else z - 0.35), (x1, (y0 + y1) / 2 + 0.12, z + 0.35 if s > 0 else z), skip='')
                for i in range(int((x1 - x0) / 3.6) + 1): x = x0 + 3.6 * i; box('fin', (x - 0.06, y0 + 0.7, z if s > 0 else z - 0.5), (x + 0.06, y1 - 0.7, z + 0.5 if s > 0 else z), skip='yY')
            if K.LOD < 2: beam('neon_v' if s > 0 else 'neon_c', f(x0, y0 + 0.10), f(x1, y0 + 0.10), (0, 0, s), pick(0.12, 0.4), 0.74)
        poly(g, [(x0, y1, hz), (x1, y1, hz), (x1, y1, -hz), (x0, y1, -hz)], (0, 1, 0)); poly('soffit', [(x0, y0, hz), (x1, y0, hz), (x1, y0, -hz), (x0, y0, -hz)], (0, -1, 0))
    for k in range(n):
        slab(-hx + r, hx - r, y(k), y(k) + th); s = 1 if k % 2 == 0 else -1; cx = s * (hx - r)
        if k < n - 1:                                     # the turn: half a round, as thick as the layers it joins
            cy = y(k) + th + gap / 2; ro, ri = gap / 2 + th, gap / 2; A = [-math.pi / 2 + math.pi * i / m for i in range(m + 1)]; q = lambda a, e, z: (cx + s * e * math.cos(a) * 0.86, cy + e * math.sin(a), z)
            for i in range(m):
                a, b = A[i], A[i + 1]; na, nb = norm((s * math.cos(a), math.sin(a), 0)), norm((s * math.cos(b), math.sin(b), 0)); o = norm(add(na, nb))
                poly('white', [q(a, ro, -hz - 0.7), q(b, ro, -hz - 0.7), q(b, ro, hz + 0.7), q(a, ro, hz + 0.7)], o); poly('soffit', [q(a, ri, -hz - 0.7), q(b, ri, -hz - 0.7), q(b, ri, hz + 0.7), q(a, ri, hz + 0.7)], mul(o, -1))
                for w in (1, -1):
                    z = hz * w; poly('white', [q(a, ro, z + 0.7 * w), q(b, ro, z + 0.7 * w), q(b, ro - 0.7, z + 0.7 * w), q(a, ro - 0.7, z + 0.7 * w)], (0, 0, w)); poly('white', [q(a, ri, z + 0.7 * w), q(b, ri, z + 0.7 * w), q(b, ri + 0.7, z + 0.7 * w), q(a, ri + 0.7, z + 0.7 * w)], (0, 0, w))
                    p = [q(a, ri + 0.7, z), q(a, ro - 0.7, z), q(b, ro - 0.7, z), q(b, ri + 0.7, z)]; guv('glass_s', p, [(i * 1.0, 0), (i * 1.0, 2), (i + 1.0, 2), (i + 1.0, 0)], (0, 0, w))
                    if K.LOD == 0 and i % 2 == 0: beam('fin', p[0], p[1], (0, 0, w), 0.12, 0.5)
                    if K.LOD < 2: beam('neon_v' if w > 0 else 'neon_c', q(a, ro - 0.10, z), q(b, ro - 0.10, z), (0, 0, w), pick(0.12, 0.4), 0.74)
            # between two layers: a glass hall near the turn, and at the open end a deck with trees
            x0, x1 = (-hx + r + 16, hx - r) if s > 0 else (-hx + r, hx - r - 16); P = [(x1, hz - 2.6), (x1, -hz + 2.6), (x0, -hz + 2.6), (x0, hz - 2.6)]; wall_uv('glass_h', P, y(k) + th, y(k) + th + gap, 1.8, 0, 2)
            e0, e1 = (-hx + r, -hx + r + 15) if s > 0 else (hx - r - 15, hx - r)
            for i in range(9): treelet(e0 + 1.5 + (e1 - e0 - 3) * (i % 5) / 4 + 0.6 * (i % 2), y(k) + th, (-1) ** i * (4.0 + 1.3 * (i % 4)), 3.6 + (i * 3 % 5) * 0.55, 4500 + k * 20 + i, 'leaf_p' if (i + k) % 5 == 0 else None)
            for z in (hz + 0.4, -hz - 0.4): hedge((-hx + r, z), (hx - r, z), y(k) + th, 0.8, 0.4, 450 + k); rail([(-hx + r, z * 1.02), (hx - r, z * 1.02)], y(k) + th, False)
        if K.LOD == 0:
            solid((-hx + 1, y(k), -hz), (hx - 1, y(k) + th, hz))
            if k < n - 1: solid(*((hx - r, y(k), -hz), (hx - 0.5, y(k + 1) + th, hz)) if s > 0 else ((-hx + 0.5, y(k), -hz), (-hx + r, y(k + 1) + th, hz)))
    e = (gap + th) / 2                                    # the band's two ends: closed with glass, slanting
    for k, s in ((0, -1), (n - 1, 1 if (n - 1) % 2 == 0 else -1)):
        x = s * (hx - r); X = x + s * 5.0
        for w in (1, -1): p = [(x, y(k), hz * w), (X, y(k), hz * w), (X - s * 3.0, y(k) + th, hz * w), (x, y(k) + th, hz * w)]; guv('glass_s', p, [(0, 0), (3, 0), (2, 2), (0, 2)], (0, 0, w))
        poly('white', [(x, y(k) + th, hz), (X - s * 3.0, y(k) + th, hz), (X - s * 3.0, y(k) + th, -hz), (x, y(k) + th, -hz)], (0, 1, 0)); poly('soffit', [(x, y(k), hz), (X, y(k), hz), (X, y(k), -hz), (x, y(k), -hz)], (0, -1, 0)); guv('screen_koi', [(X, y(k), hz), (X, y(k), -hz), (X - s * 3.0, y(k) + th, -hz), (X - s * 3.0, y(k) + th, hz)], [(256 * 46, 0), (256 * 46 + 2 * hz, 0), (256 * 46 + 2 * hz, 7.8), (256 * 46, 7.8)], (s, 0.4, 0))
    T = y(n - 1) + th; P = [(hx - r - 1, hz - 1), (hx - r - 1, -hz + 1), (-hx + r + 1, -hz + 1), (-hx + r + 1, hz - 1)]; roof_kit(P, T, (5.0, 3.0), 45); plant_room(5.0, 3.0, T, 3.0) if K.LOD < 2 else None; [treelet(-18 + 4.0 * i, T, 7.5 * (-1) ** i, 3.8, 4590 + i) for i in range(10)]
    P = rounded(hx - 5, hz - 1.5, 3.0, 3); stand(resample(P, 14), 0.42, base, 'white'); lobby(resample(offset(P, -1.8), 26), base - 0.3, (6.0, 3.0), door_sides=(0.0, 0.5), seed=45); washes(24, 1.2, 'v', 2, 70, 0.0)


# ------------------------------------------------------------------------------------------------ THE TULIP, 124 m
def tulip():
    """Six petals of rose glass on a green stalk: closed at the foot, open at the head, each with a white rim that curls outward."""
    base, fl = 7.0, 3.8; m = pick(72, 36, 18); T = pick([i / 20 for i in range(21)], [i / 9 for i in range(10)], [0, 0.35, 0.7, 1])
    head = lambda a: 112.0 + 9.0 * math.cos(6 * a); rad = lambda t: 5.6 + 8.8 * math.sin(math.pi * 0.5 * min(1.0, t * 1.25)) ** 1.3 - 1.8 * smooth(0.72, 1.0, t)
    def pt(a, t, k=1.0): r = rad(t) * (1 + 0.085 * math.cos(6 * a) * (0.35 + 0.65 * t)) * k; return (r * math.sin(a), base + (head(a) - base) * t, r * math.cos(a))
    def out(a, t): e = 0.02; return norm(cross(sub(pt(a + e, t), pt(a - e, t)), sub(pt(a, min(t + e, 1)), pt(a, max(t - e, 0)))))
    for k in range(len(T) - 1):
        for i in range(m):
            a, b = TAU * i / m, TAU * (i + 1) / m; c = [(a, T[k]), (b, T[k]), (b, T[k + 1]), (a, T[k + 1])]; p = [pt(*q) for q in c]; guv('glass_r', p, [(48.0 * (i + d) / m, (q[1] - base) / fl) for q, d in zip(p, (0, 1, 1, 0))], out(a, 0.5 * (T[k] + T[k + 1])), [out(*q) for q in c])
            if T[k] > 0.7: poly('ivory', [pt(*q, 0.965) for q in c], mul(out(a, T[k]), -1))
    lid('terrace', [(pt(TAU * i / 24, 0.80, 0.96)[0], pt(TAU * i / 24, 0.80, 0.96)[2]) for i in range(24)], base + 0.76 * 105)
    N = pick(96, 48, 24); E = [pt(TAU * i / N, 1.0) for i in range(N + 1)]; O = [norm(add(out(TAU * i / N, 1.0), (0, 0.5, 0))) for i in range(N + 1)]; ribbon('white', E, O, pick(0.9, 1.2, 1.8), 1.0); ribbon('crown_m', [add(p, (0, -1.5, 0)) for p in E], O, pick(1.0, 1.3, 2.4), 0.4)
    if K.LOD < 2:
        for i in range(24 if K.LOD == 0 else 12):         # the petals' veins, and where two of them meet a deep white groove
            n_ = 24 if K.LOD == 0 else 12; a = TAU * (i + 0.5 * 0) / n_; valley = i % (n_ // 6) == n_ // 12; S = pick(20, 9); ribbon('white' if valley else 'polish', [pt(a, j / S) for j in range(S + 1)], [out(a, j / S) for j in range(S + 1)], 0.5 if valley else 0.16, 0.8 if valley else 0.35, 'neon_m' if valley else None, 0.16)
    if K.LOD == 0:
        for k in range(1, 30):
            y = base + fl * k
            for i in range(m):
                a, b = TAU * i / m, TAU * (i + 1) / m; ta, tb = (y - base) / (head(a) - base), (y - base) / (head(b) - base)
                if max(ta, tb) < 0.99: beam('metal_l', pt(a, ta), pt(b, tb), out(a, ta), 0.13, 0.16)
    for i in range(9): a = TAU * i / 9; treelet(5.5 * math.sin(a), base + 0.76 * 105, 5.5 * math.cos(a), 5.0 + (i % 3), 460 + i, 'leaf_p' if i % 2 else None)
    revolve('white', [(5.7, base - 0.6), (6.6, base), (6.0, base + 0.8)], m); lid('soffit', circle(6.4, 24), base - 0.5, up=False)
    for i in range(6):                                    # leaves: six green shells about the foot, doors between two of them
        a = TAU * (i + 0.5) / 6
        for w in (1, -1):
            L = [((8.8 + 4.4 * math.sin(math.pi * t * 0.62)) , 17.0 * t, 1.9 * math.sin(math.pi * min(1, t * 0.9 + 0.12)) * (1 - t ** 3)) for t in [j / pick(12, 6, 3) for j in range(pick(12, 6, 3) + 1)]]; o = polar(1, a, 0); s_ = (o[2], 0, -o[0]); q = lambda r, y, u: (o[0] * r + s_[0] * u, y, o[2] * r + s_[2] * u)
            for (r0, y0, u0), (r1, y1, u1) in zip(L, L[1:]): poly('glass_t' if False else 'jade', [q(r0, y0, 0), q(r0 - 0.7, y0, u0 * w), q(r1 - 0.7, y1, u1 * w), q(r1, y1, 0)], add(o, mul(s_, 0.3 * w))); poly('jade', [q(r0, y0, 0), q(r0 - 0.7, y0, u0 * w), q(r1 - 0.7, y1, u1 * w), q(r1, y1, 0)], mul(o, -1))
        if K.LOD == 0: p = polar(8.6, a, 0); solid((p[0] - 1.1, 0, p[2] - 1.1), (p[0] + 1.1, 5, p[2] + 1.1))
    lobby(resample(circle(7.4, 24), 18), base - 0.5, (2.6, 2.6), door_sides=(0.0, 0.5), seed=46); solids(lambda y: circle(rad((y - base) / 108), 16), base, 114, 6); washes(16.5, 1.7, 'm', 6, 60)


# ------------------------------------------------------------------------------------------------ THE CANAL HOUSES, 14 - 26 m
def canal(seed, houses):
    """A row of old brick houses in the new town, wall to wall, no two gables alike: stepped, bell, neck, plain; a hoist beam over every loft, shops of light below."""
    X = sum(h[0] for h in houses) / 2; x = -X; D = 7.4; R = random.Random(seed); tops = []
    for i, (w, n, gable, wall) in enumerate(houses):
        x1 = x + w; c = x + w / 2; g0 = 4.4; fl = 3.4; e = g0 + fl * n; gh = w * (0.78 if gable != 'plain' else 0.45); trim = 'ivory' if wall != 'ivory' else 'brick_l'
        for s in (1, -1):
            with move(0, 0, 0, 0 if s > 0 else 180):
                u0, u1 = (x, x1) if s > 0 else (-x1, -x); m = (u0 + u1) / 2; z = D - 0.15 * (i % 2); bays = 3 if w > 6.6 else 2; q = w / bays
                if K.LOD == 2: quv('flats', (u0, 0, z), (u1, 0, z), (u1, e, z), (u0, e, z), 0, bays * 2, 0, n + 1); poly(wall, [(u0, e, z), (u1, e, z), (m + w * 0.12, e + gh, z), (m - w * 0.12, e + gh, z)], (0, 0, 1)); box(wall, (u0, e - 0.8, z - 0.2), (u1, e, z + 0.1)); continue
                for k in range(n + 1):                    # the wall round its windows, storey by storey, the windows a hand deep in it
                    y = g0 + fl * k; attic = k == n
                    if attic: break
                    ww, wh, sill = q * 0.56, fl * 0.68 * (1 - 0.05 * k), 0.75
                    for b in range(bays):
                        a0 = u0 + q * b; l, r = a0 + (q - ww) / 2, a0 + (q + ww) / 2; y0, y1 = y + sill, y + sill + wh
                        for p in ((a0, y, l, y + fl), (r, y, a0 + q, y + fl), (l, y, r, y0), (l, y1, r, y + fl)): quad(wall, (p[0], p[1], z), (p[2], p[1], z), (p[2], p[3], z), (p[0], p[3], z))
                        quv('flats', (l, y0, z - 0.28), (r, y0, z - 0.28), (r, y1, z - 0.28), (l, y1, z - 0.28), seed * 50 + i * 9 + b, seed * 50 + i * 9 + b + 1, k + 0.12, k + 0.92)
                        if K.LOD: continue
                        for p0, p1, f in (((l, y0), (l, y1), (1, 0, 0)), ((r, y0), (r, y1), (-1, 0, 0)), ((l, y1), (r, y1), (0, -1, 0))): poly(wall, [(p0[0], p0[1], z), (p1[0], p1[1], z), (p1[0], p1[1], z - 0.28), (p0[0], p0[1], z - 0.28)], f)
                        box(trim, (l - 0.10, y0 - 0.14, z - 0.28), (r + 0.10, y0, z + 0.12)); box(trim, (l - 0.08, y1, z - 0.02), (r + 0.08, y1 + 0.24, z + 0.08))
                        for v in (l + 0.05, (l + r) / 2, r - 0.05): box('white', (v - 0.05, y0, z - 0.27), (v + 0.05, y1, z - 0.19), skip='zyY')
                        for v in (y0 + 0.05, y0 + wh * 0.5, y1 - 0.05): box('white', (l, v - 0.045, z - 0.27), (r, v + 0.045, z - 0.19), skip='zxX')
                        t = R.random()
                        if t < 0.30: box('jade' if i % 2 else 'wall_r', (l - 0.62, y0, z), (l - 0.06, y1, z + 0.07), skip='z'); box('jade' if i % 2 else 'wall_r', (r + 0.06, y0, z), (r + 0.62, y1, z + 0.07), skip='z')
                        elif t < 0.55: box('planter', (l, y0 - 0.30, z + 0.1), (r, y0 - 0.02, z + 0.42)); hedge((l + 0.1, z + 0.26), (r - 0.1, z + 0.26), y0 - 0.04, 0.42, 0.2, seed * 99 + k * 7 + b + i * 31, 'leaf_p' if t < 0.42 else None)
                # the gable
                if gable == 'step': S = [(w / 2 * (1 - 0.18 * j), e + gh * j / 5, e + gh * (j + 1) / 5) for j in range(5)]
                elif gable == 'neck': S = [(w / 2, e, e + gh * 0.16), (w * 0.27, e + gh * 0.16, e + gh * 0.86)]
                elif gable == 'bell': S = [(w / 2 * (1 - 0.66 * smooth(0, 1, j / 8)), e + gh * j / 8 * 0.95, e + gh * (j + 1) / 8 * 0.95) for j in range(8)]
                else: S = [(w / 2, e, e + gh)]
                for hw, a, b in S: box(wall, (m - hw, a, z - 0.45), (m + hw, b, z), skip='y' if a > e else ''); box(trim, (m - hw - 0.06, b - 0.02, z - 0.50), (m + hw + 0.06, b + 0.14, z + 0.10), skip='') if K.LOD == 0 or gable == 'plain' else None
                yt = S[-1][2]
                if gable in ('neck', 'bell'): poly(trim, [(m - S[-1][0] - 0.1, yt + 0.1, z), (m + S[-1][0] + 0.1, yt + 0.1, z), (m, yt + 1.3, z)], (0, 0, 1)); poly(trim, [(m - S[-1][0] - 0.1, yt + 0.1, z - 0.4), (m + S[-1][0] + 0.1, yt + 0.1, z - 0.4), (m, yt + 1.3, z - 0.4)], (0, 0, -1)); poly(trim, [(m - S[-1][0] - 0.1, yt + 0.1, z), (m, yt + 1.3, z), (m, yt + 1.3, z - 0.4), (m - S[-1][0] - 0.1, yt + 0.1, z - 0.4)], (-1, 1, 0)); poly(trim, [(m + S[-1][0] + 0.1, yt + 0.1, z), (m, yt + 1.3, z), (m, yt + 1.3, z - 0.4), (m + S[-1][0] + 0.1, yt + 0.1, z - 0.4)], (1, 1, 0))
                if gable == 'neck' and K.LOD == 0:        # (its scrolls)
                    for v in (1, -1): P = [(m + v * (w * 0.27 + (w * 0.22) * (1 - t) ** 1.8), e + gh * (0.16 + 0.62 * t), z - 0.2) for t in [j / 9 for j in range(10)]]; ribbon(trim, P, [(v, 0.4, 0)] * 10, 0.34, 0.28)
                if K.LOD == 0:                            # a loft door, the beam over it with its hook; a line of light along the gable
                    box('jade' if i % 2 == 0 else 'desk', (m - 0.55, e + 0.5, z - 0.02), (m + 0.55, e + 0.5 + min(1.9, gh * 0.45), z + 0.06), skip='z'); box('trunk', (m - 0.11, e + min(3.0, gh * 0.72), z - 0.3), (m + 0.11, e + min(3.0, gh * 0.72) + 0.24, z + 1.25)); cyl('black', (m, e + min(3.0, gh * 0.72), z + 1.1), (m, e + min(3.0, gh * 0.72) - 0.7, z + 1.1), 0.02, 4, caps=False)
                    g = NEON[(i + seed) % 5]
                    for hw, a, b in S: [box(g, (m + v * (hw + 0.02) - 0.04, a, z + 0.02), (m + v * (hw + 0.02) + 0.04, b, z + 0.10), skip='z') for v in (1, -1)]
        # its body: the party walls and the tiled roof, ridge from front to front
        hy = e + gh * 0.72; o = 0.35
        for v in (1, -1): poly('tiles_r', [(c + v * w / 2, e, D - o), (c + v * w / 2, e, -D + o), (c, hy, -D + o), (c, hy, D - o)], (v, 1.0, 0)); poly(wall, [(c + v * w / 2, 0, D), (c + v * w / 2, 0, -D), (c + v * w / 2, e, -D), (c + v * w / 2, e, D)], (v, 0, 0))
        if K.LOD == 0:
            for v in (1, -1):                             # a dormer on each side, a chimney, a dish
                z = (-1) ** i * 2.2 * v; xx = c + v * w * 0.30; yy = e + (hy - e) * 0.40; box('white', (xx - 0.8, yy - 0.8, z - 0.8), (xx + 0.8, yy + 1.1, z + 0.8)); poly('pod_w0', [(xx + 0.81 * v, yy - 0.3, z - 0.55), (xx + 0.81 * v, yy - 0.3, z + 0.55), (xx + 0.81 * v, yy + 0.85, z + 0.55), (xx + 0.81 * v, yy + 0.85, z - 0.55)], (v, 0, 0)); box('metal_d', (xx - 0.95, yy + 1.1, z - 0.95), (xx + 0.95, yy + 1.22, z + 0.95))
            box(wall, (c + 0.9, hy - 1.2, 1.2), (c + 1.7, hy + 1.3, 2.4)); [cyl('terra', (c + 1.3, hy + 1.3, zz), (c + 1.3, hy + 1.9, zz), 0.16, 8) for zz in (1.5, 2.1)]
            solid((x, 0, -D), (x1, e + gh * 0.4, D)) if False else solid((x, 4.4, -D), (x1, e + gh * 0.35, D))
        tops.append((x, x1, e)); x = x1
    for s in (1, -1):
        with move(0, 0, 0, 0 if s > 0 else 180): shopfront(-X, X, D - 0.3, 4.4, seed * 5 + s, round(2 * X / 5.2)) if K.LOD < 2 else quad('sign_far' if False else 'glow_soft', (-X, 0.6, D - 0.1), (X, 0.6, D - 0.1), (X, 3.4, D - 0.1), (-X, 3.4, D - 0.1))
    for i, (a, b, top) in enumerate(tops):
        for s in (1, -1):
            if (i + (s > 0)) % 2: continue
            y0 = 5.6; y1 = min(top - 0.6, y0 + 5 + 4 * R.random()); sign((a + 0.45 if s > 0 else b - 0.45, s * (D + 0.25)), (0, s), y0, y1, 1.3, SCRIPT[R.randrange(6)], seed * 11 + i * 2 + (s > 0))
            if K.LOD == 0: glow_lamp((a + 0.45 if s > 0 else b - 0.45, y0 + 0.5, s * (D + 1.5)), (0, -1, 0.3 * s), 1.5, 34, 76, 13, 'cmavg'[(i + seed) % 5])
    if K.LOD == 0:
        solid((-X, 0, -D + 0.4), (X, 4.4, D - 0.4))
        for s in (1, -1):
            for q in (0.22, 0.72): DOORS.append(((-X + 2 * X * q, 0.0, s * (D - 0.3)), (0, 0, s), 4.0))


def canala(): canal(4, ((7.2, 4, 'step', 'brick'), (6.4, 5, 'neck', 'brick_d'), (7.6, 3, 'bell', 'ivory'), (6.6, 4, 'plain', 'jade_d'), (8.2, 4, 'step', 'brick_l'), (7.2, 5, 'bell', 'brick')))
def canalb(): canal(5, ((8.0, 3, 'bell', 'brick_d'), (6.8, 5, 'step', 'brick_l'), (7.4, 4, 'neck', 'ivory'), (9.0, 3, 'step', 'brick'), (8.0, 4, 'plain', 'terra')))
def canalc(): canal(6, ((7.8, 5, 'neck', 'brick'), (8.0, 3, 'step', 'ivory'), (7.6, 4, 'bell', 'jade_d'), (8.2, 4, 'step', 'brick_d')))


# ------------------------------------------------------------------------------------------------ THE SHELLS, 44 m
def shells():
    """The concert hall: white shells one before the other like a row of gulls, glass in every mouth, gold inside, on a broad stone stair."""
    n = pick(14, 7, 3); m = pick(10, 5, 2); y0 = 3.2
    Q = [(20.5 * math.copysign(abs(math.sin(a)) ** 0.7, math.sin(a)), 21.0 * math.copysign(abs(math.cos(a)) ** 0.7, math.cos(a))) for a in [TAU * (i + 0.5) / 32 for i in range(32)]]
    for k in range(5 if K.LOD == 0 else 1): R = offset(Q, -0.45 * k); y = y0 * (k + 1) / 5 if K.LOD == 0 else y0; band('stone', R, y - (y0 / 5 if K.LOD == 0 else y0), y, 0.0, -0.5); lid('stone' if y < y0 else 'terrace', R, y) if K.LOD == 0 or k == 0 else None
    def shell(zb, zf, w, H, lean, lit):                   # two halves, each a fan from its foot to the ridge, swelling outward between
        ridge = lambda t: (0.0, y0 + H * math.sin(math.pi * 0.5 * min(1.0, 0.10 + 0.90 * t)) ** 0.85, zb + (zf - zb) * (t + lean * t * t) / (1 + lean))
        for s in (1, -1):
            F = (s * w, y0, zb + (zf - zb) * 0.52)
            def p(q, t):
                c = ridge(t); b = math.sin(math.pi * q) * 0.24 * H * (0.55 + 0.45 * t); return (F[0] * (1 - q) + s * b * 0.55 * (1 - q * q), F[1] * (1 - q) + c[1] * q + b * 0.42, (F[2] + (c[2] - F[2]) * 0.12) * (1 - q) + c[2] * q)
            nn = lambda q, t: norm(mul(cross(sub(p(min(q + .02, 1), t), p(max(q - .02, 0), t)), sub(p(q, min(t + .02, 1)), p(q, max(t - .02, 0)))), 1.0)) if q > 0.03 else (s, 0.2, 0)
            G = [[p(0.03 + 0.97 * i / m, j / n) for j in range(n + 1)] for i in range(m + 1)]
            for i in range(m):
                for j in range(n):
                    a, b, c, d = G[i][j], G[i][j + 1], G[i + 1][j + 1], G[i + 1][j]; o = (s, 0.55, 0.0)
                    poly('white', [a, b, c, d], o); i_ = lambda v: add(v, (-0.20 * s, -0.16, 0.0)); poly('gold', [i_(a), i_(b), i_(c), i_(d)], mul(o, -1))
            E = [G[i][n] for i in range(m + 1)]; ribbon('white', E, [norm((s * 0.4, 0.3, 1.0 if zf > zb else -1.0))] * (m + 1), pick(0.55, 0.8, 1.2), 0.8, lit, 0.2)
            if K.LOD == 0:
                for j in range(1, n, 2): ribbon('polish', [add(G[i][j], (s * 0.03, 0.04, 0)) for i in range(m + 1)], [norm((s, 0.6, 0))] * (m + 1), 0.10, 0.06)
            # the mouth: glass from the rim down, set back a little, with thin posts
            o = 1.0 if zf > zb else -1.0; X = [G[i][n] for i in range(m + 1)]; back = 0.86
            for i in range(m):
                a, b = X[i], X[i + 1]; za, zb_ = a[2] * back + zb * (1 - back), b[2] * back + zb * (1 - back); foot = lambda v, z: (v[0], y0, F[2] + (z - F[2]) * 0.35)
                guv('glass_h', [foot(a, za), foot(b, zb_), (b[0], b[1], zb_), (a[0], a[1], za)], [(a[0] / 1.8, 0), (b[0] / 1.8, 0), (b[0] / 1.8, (b[1] - y0) / 4), (a[0] / 1.8, (a[1] - y0) / 4)], (0, 0, o))
                if K.LOD == 0: beam('fin', foot(b, zb_), (b[0], b[1], zb_), (0, 0, o), 0.12, 0.4)
    S = ((-13.0, 19.0, 15.5, 25.0, 0.5, 'neon_a'), (-15.0, 11.0, 17.0, 33.0, 0.45, 'neon_m'), (-16.0, 2.0, 16.0, 40.0, 0.4, 'neon_v'), (3.0, -19.5, 14.0, 26.0, 0.5, 'neon_c'))
    for q in S: shell(*q)
    if K.LOD == 0:
        for z0, z1, w, h in ((-15, 15, 11, 14), (-13, 9, 8, 25), (-12, 1, 4, 35)): solid((-w, y0, z0), (w, y0 + h, z1))
        solid((-18.5, 0, -19), (18.5, y0 - 0.02, 19))
        for s in (1, -1):
            for x in (-9, 9): wash((x, y0 + 0.3, s * 19.0), (-x * 0.02, 1, -0.35 * s), 1.5, 26, 60, 60, 'a' if s > 0 else 'c')
            DOORS.append(((0.0, 0.0, s * 21.0), (0, 0, s), 4.0))
        for i in range(10): a = TAU * (i + 0.5) / 10; x, z = 18.0 * math.sin(a), 18.6 * math.cos(a); (treelet(x, y0, z, 3.6 + (i % 3) * 0.7, 4700 + i, 'leaf_p' if i % 2 else None) if abs(x) > 8 else None)


# ------------------------------------------------------------------------------------------------ THE THREE BLADES OF GRASS, 176 m
def trio():
    """Three towers, each a lens in plan, leaning past one another like people in a crowd; two bridges hold them, the tallest ends in an open point."""
    base, fl = 8.0, 4.0; m = pick(28, 14, 8); T = ((0.0, 168.0, 'glass_t', 'neon_g'), (TAU / 3, 142.0, 'glass_s', 'neon_c'), (2 * TAU / 3, 116.0, 'glass_k', 'neon_a')); L = []
    for q, (a, H, g, lit) in enumerate(T):
        o, t = (math.sin(a), math.cos(a)), (math.cos(a), -math.sin(a))
        def ring(y, a=a, o=o, t=t, H=H):
            h = (y - base) / (H - base); sh = 6.5 - 13.0 * h * (H / 168.0); k = 1.0 - 0.22 * h * h; r = 11.5 - 1.5 * math.sin(math.pi * h); P = []
            for i in range(m):
                b = TAU * i / m; u, v = 10.2 * k * math.sin(b), 5.2 * k * math.copysign(abs(math.cos(b)) ** 1.35, math.cos(b)); P.append((o[0] * (r + v) + t[0] * (sh + u), o[1] * (r + v) + t[1] * (sh + u)))
            return P if (P[1][0] - P[0][0]) * (P[2][1] - P[1][1]) - (P[1][1] - P[0][1]) * (P[2][0] - P[1][0]) < 0 else P[::-1]
        L.append(ring); n = int((H - base) / fl); Y = [base + (H - base) * k / pick(14, 7, 4) for k in range(pick(14, 7, 4) + 1)]; hull(g, ring, Y, fl, base, 1.6); lid('soffit', ring(base), base, up=False); roof(ring(H), H, wall=2.4)
        if K.LOD < 2: storeys('metal_l' if K.LOD == 0 else 'white', ring, base, fl, n, 0.16 if K.LOD == 0 else 0.5, 0.24, 1 if K.LOD == 0 else 5)
        if K.LOD == 0: [band('white', ring(base + fl * k), base + fl * k - 0.1, base + fl * k + 1.0, 0.55, 0.0) for k in range(6, n, 6)]
        N = pick(24, 10, 4); O = ring(base); e = [max(range(m), key=lambda i: s * ((ring(base)[i][0]) * t[0] + (ring(base)[i][1]) * t[1])) for s in (1, -1)]
        for w, s in zip(e, (1, -1)):                      # the two sharp edges, each with its line of light
            E = [at3(ring(base + (H + 2.4 - base) * j / N)[w], base + (H + 2.4 - base) * j / N) for j in range(N + 1)]; ribbon('white', E, [(t[0] * s, 0, t[1] * s)] * (N + 1), pick(0.7, 0.9, 1.4), 0.7, lit, 0.22 if K.LOD == 0 else 0.5)
        band('crown_%s' % 'gca'[q], ring(H), H + 0.4, H + 1.6, 0.10, 0.0); solids(ring, base, H, 7)
        P = ring(base); stand([(p[0] * 0.96, p[1] * 0.96) for p in P[::max(1, m // 7)]], 0.45, base, 'white')
        if K.LOD < 2: roof_kit(offset(ring(H), -1.0), H, (2.0, 2.0), 470 + q)
    for y, i, j in ((46.0, 0, 1), (84.0, 1, 2), (104.0, 2, 0)):     # the bridges
        c = lambda R: (sum(p[0] for p in R) / len(R), sum(p[1] for p in R) / len(R)); A, B = c(L[i](y)), c(L[j](y)); d = norm((B[0] - A[0], 0, B[1] - A[1])); s = (d[2], 0, -d[0]); w = 1.9; P = [(A[0] + s[0] * w, A[1] + s[2] * w), (B[0] + s[0] * w, B[1] + s[2] * w), (B[0] - s[0] * w, B[1] - s[2] * w), (A[0] - s[0] * w, A[1] - s[2] * w)]; P = P if (P[1][0] - P[0][0]) * (P[2][1] - P[1][1]) - (P[1][1] - P[0][1]) * (P[2][0] - P[1][0]) < 0 else P[::-1]
        wall_uv('glass_h', P, y, y + 3.6, 1.6, 0, 1); band('white', P, y - 0.5, y + 0.2, 0.25, -0.2); band('white', P, y + 3.5, y + 4.2, 0.25, -0.2); lid('soffit', P, y, up=False); lid('terrace', P, y + 3.9)
        if K.LOD < 2: beam('neon_w', at3(P[0], y - 0.1), at3(P[1], y - 0.1), mul(s, 1.0 if dot(s, sub(at3(P[0], 0), at3(P[3], 0))) > 0 else -1.0), 0.12, 0.35)
    C = resample(circle(13.5, 30), 26); lobby(C, base - 0.4, (4.5, 4.5), door_sides=(0.0, 0.5), seed=47); washes(22.5, 2.3, 'gca', 6, 100, 0.0)


# ------------------------------------------------------------------------------------------------ THE THREAD, 196 m
def thread():
    """The thinnest house of the city: eight metres wide, twenty-odd times as high. Five open storeys let the wind through, a lamp burns in every one."""
    h, base, fl = 5.4, 8.0, 4.0; P = rounded(h, h, 1.2, pick(3, 1, 1)); S = ((8.0, 36.0), (44.0, 32.0), (80.0, 32.0), (116.0, 28.0), (148.0, 24.0), (176.0, 12.0)); top = 188.0
    G = ('glass_k', 'glass_h', 'glass_k', 'glass_h', 'glass_k', 'glass_h')
    for i, (y, l) in enumerate(S):
        n = round(l / fl); R = offset(P, 0.55 if i % 2 else 0.0); wall_uv(G[i], R, y, y + l, 1.4, 0, n); lid('soffit_d', R, y, up=False); lid('terrace', R, y + l)
        band('gold', R, y - 0.35, y + 0.35, 0.35, -0.4); band('gold', R, y + l - 0.35, y + l + 0.35, 0.35, -0.4)
        if K.LOD == 0:
            [band('bronze', R, y + fl * k - 0.12, y + fl * k + 0.12, 0.16, 0.0) for k in range(1, n)]
            for q in resample(R, 28): o = norm((q[0], 0, q[1])); d = (o[0], 0, 0) if abs(q[0]) > abs(q[1]) else (0, 0, o[2]); beam('gold', at3(q, y), at3(q, y + l), norm(d), 0.10, 0.45, back=True)
        elif K.LOD == 1: [beam('gold', at3(q, y), at3(q, y + l), norm((q[0], 0, q[1])), 0.3, 0.4) for q in resample(R, 12)]
        if i:                                             # the open storey under it: four posts at the corners, a core, trees, a warm floor
            a = S[i - 1][0] + S[i - 1][1]
            for x in (-1, 1):
                for z in (-1, 1): box('gold', (x * (h - 0.9) - 0.35, a, z * (h - 0.9) - 0.35), (x * (h - 0.9) + 0.35, y, z * (h - 0.9) + 0.35), skip='yY')
            box('glow_in' if K.LOD else 'fin_d', (-1.9, a, -1.9), (1.9, y, 1.9), skip='yY'); band('crown_a', offset(P, -0.3), y - 0.75, y - 0.38, 0.0, -0.3)
            for q in range(4): b = TAU * (q + 0.5 * (i % 2)) / 4; treelet(3.4 * math.sin(b), a, 3.4 * math.cos(b), 2.9 + 0.3 * q, 4800 + i * 9 + q, 'leaf_p' if i % 2 else None)
            rail(offset(P, -0.15), a)
    for x in (-1, 1):                                     # its head: four gold blades closing to a point round a lamp
        for z in (-1, 1):
            Q = [((h - 0.2) * x * (1 - t ** 2.2), top + 16.0 * t, (h - 0.2) * z * (1 - t ** 2.2)) for t in [j / pick(8, 4, 2) for j in range(pick(8, 4, 2) + 1)]]; ribbon('gold', Q, [norm((x, 0.3, z))] * len(Q), pick(0.5, 0.7, 1.0), 0.6, 'neon_a', 0.14)
    revolve('crown_a', [(0.5, top), (1.6, top + 2.5), (1.2, top + 6.0), (0.1, top + 9.5)], pick(12, 8, 5)); mast(0, 0, top + 15.5, top + 27.0, 0.18) if K.LOD < 2 else None
    for x in (-1, 1):
        for z in (-1, 1): beam('gold', (x * 10.6, 0, z * 10.6), (x * (h - 0.6), base, z * (h - 0.6)), norm((x, 0.8, z)), pick(0.8, 0.9, 1.2), 0.8, back=True); (solid((x * 10.2 - 0.8, 0, z * 10.2 - 0.8), (x * 10.2 + 0.8, 3, z * 10.2 + 0.8)) if K.LOD == 0 else None)
    lobby(resample(rounded(7.2, 7.2, 1.5, 3), 18), base - 0.4, (2.4, 2.4), door_sides=(0.0, 0.5), seed=48); solids(lambda y: P, base, top, 1, 1.0); washes(11.4, 2.4, 'a', 4, 110, math.pi / 4)


# ------------------------------------------------------------------------------------------------ THE HARP, 132 m
def harp():
    """A tall bowed column, a long glass body that swells toward it, and forty strings between them that light up one after the other at night."""
    base, fl, H = 7.0, 4.0, 124.0; N = pick(20, 10, 5); hz0, hz1 = -39.0, 30.0
    cz = lambda y: 32.0 + 7.5 * math.sin(math.pi * 0.5 * (y / H)) ** 2 - 13.0 * smooth(0.62, 1.12, y / H)      # (the column: bows out, then over)
    def ring(y): k = 1.0 - 0.45 * (y / H) ** 1.5; c = cz(y) - 3.0; return [(p[0] * k, p[1] * k + c) for p in rounded(6.2, 5.8, 2.6, pick(4, 2, 1))]
    Y = [base + (H - base) * k / N for k in range(N + 1)]; hull('glass_s', ring, Y, fl, base, 1.6); lid('soffit', ring(base), base, up=False); roof(ring(H), H)
    if K.LOD < 2: storeys('white', ring, base, fl, int((H - base) / fl), 0.18 if K.LOD == 0 else 0.4, 0.3, 1 if K.LOD == 0 else 4)
    for s in (1, -1): E = [(s * 0.72 * max(p[0] for p in ring(y)), y, max(p[1] for p in ring(y)) - 0.4) for y in Y]; ribbon('gold', E, [norm((s, 0, 0.6))] * len(E), pick(0.6, 0.9, 1.4), 0.5, 'neon_a', 0.2)
    hb = lambda t: 13.0 + 21.0 * t ** 1.7; wb = lambda t: 5.0 + 8.2 * math.sin(math.pi * (0.16 + 0.62 * t)); M = pick(28, 14, 6); Z = [hz0 + (hz1 - hz0) * i / M for i in range(M + 1)]; T = [i / M for i in range(M + 1)]
    A = [math.pi * j / pick(12, 8, 4) for j in range(pick(12, 8, 4) + 1)]             # (the body: a hull upside down, ribs across it)
    p = lambda t, a: (wb(t) * math.copysign(abs(math.cos(a)) ** 0.55, math.cos(a)), 0.4 + hb(t) * math.sin(a) ** 0.62, hz0 + (hz1 - hz0) * t)
    for i in range(M):
        for j in range(len(A) - 1): q = [p(T[i], A[j]), p(T[i], A[j + 1]), p(T[i + 1], A[j + 1]), p(T[i + 1], A[j])]; o = norm((math.cos(0.5 * (A[j] + A[j + 1])), math.sin(0.5 * (A[j] + A[j + 1])) + 0.05, 0)); guv('glass_h' if j in (0, len(A) - 2) else 'glass_k', q, [(v[2] / 1.6, w) for v, w in zip(q, (j, j + 1, j + 1, j))], o)
    for i in range(0, M + 1, 1 if K.LOD == 0 else 2):
        if K.LOD < 2: Q = [p(T[i], a) for a in A]; ribbon('white', Q, [norm((math.cos(a), math.sin(a) + 0.05, 0)) for a in A], pick(0.35, 0.6), 0.55)
    for t, s in ((0.0, -1), (1.0, 1)): Q = [p(t, a) for a in A]; [guv('glass_h', [(0.5 * (Q[j][0] + Q[j + 1][0]), 0.4, Q[0][2]), Q[j], Q[j + 1], (Q[j + 1][0], 0.4, Q[0][2])] if False else [(Q[j][0], 0.4, Q[0][2]), Q[j], Q[j + 1], (Q[j + 1][0], 0.4, Q[0][2])], [(Q[j][0] / 1.6, 0), (Q[j][0] / 1.6, Q[j][1] / 4), (Q[j + 1][0] / 1.6, Q[j + 1][1] / 4), (Q[j + 1][0] / 1.6, 0)], (0, 0, s)) for j in range(len(Q) - 1)]
    S = pick(40, 20, 9)                                   # the strings
    for i in range(S):
        t = (i + 0.5) / S; b = p(0.03 + 0.80 * t, math.pi / 2); y = H - 3.0 - 62.0 * t ** 1.15; a = (0.0, y, min(q[1] for q in ring(y)) - 0.1); g = 'neon_a' if i % 5 == 0 else 'neon_w' if i % 5 == 2 else 'polish'
        cyl(g, b, a, pick(0.09, 0.2, 0.4), pick(5, 3, 3), caps=False)
    spine = [add(p(t, math.pi / 2), (0, 0.2, 0)) for t in T]; ribbon('gold', spine, [(0, 1, 0)] * len(spine), pick(1.4, 1.8, 2.4), 0.5)
    for s in (1, -1):
        for q in range(8): z = -34 + 8.0 * q; treelet(s * 12.6, 0, z, 4.4 + (q * 3 % 5) * 0.4, 490 + q + (s > 0) * 20) if wb((z - hz0) / (hz1 - hz0)) < 11.0 else None
        if K.LOD == 0:
            z = -4.0; w = wb((z - hz0) / (hz1 - hz0)); DOORS.append(((s * w, 0.0, z), (s, 0, 0), 4.0)); box('metal_b', (min(s * (w - 1.2), s * (w + 1.1)), 0, z - 2.4), (max(s * (w - 1.2), s * (w + 1.1)), 3.6, z + 2.4)); box('glow_in', (min(s * w, s * (w + 1.16)), 0.1, z - 1.9), (max(s * w, s * (w + 1.16)), 3.2, z + 1.9))
    lobby(resample([(q[0] * 0.92, (q[1] - 29) * 0.92 + 29) for q in ring(base)], 14), base - 0.3, (2.0, 2.0), door_sides=(0.0,), seed=49)
    if K.LOD == 0:
        for i in range(6): t0, t1 = i / 6, (i + 1) / 6; w = 0.5 * (wb(t0) + wb(t1)) * 0.96; solid((-w, 0, hz0 + 69 * t0), (w, hb(0.5 * (t0 + t1)) * 0.8, hz0 + 69 * t1))
        for i in range(8): a, b = base + (H - base) * i / 8, base + (H - base) * (i + 1) / 8; R = ring(0.5 * (a + b)); solid((min(q[0] for q in R), a, min(q[1] for q in R)), (max(q[0] for q in R), b, max(q[1] for q in R)))
        for z in (-30, -12, 6, 22): [wash((s * 13.2, 0.3, z), (-0.16 * s, 1, 0), 1.0, 24, 56, 50, 'a') for s in (1, -1)]
        wash((0, 0.4, 41.0), (0, 1, -0.05), 2.4, 14, 36, 110, 'w')


# ------------------------------------------------------------------------------------------------ THE FLAME, 172 m
def flame():
    """Three tongues of amber glass curling round each other, open slits of light where they part; from the hill it burns at dusk."""
    base, fl = 5.5, 4.0; m = pick(26, 14, 8); F = ((0.0, 0.0, 9.8, 172.0, 0.3, 5.5, 'glass_h', 'a'), (8.0, 5.5, 8.0, 128.0, 2.3, 4.5, 'glass_r', 'm'), (-8.5, -4.5, 8.4, 98.0, 4.6, 4.0, 'glass_h', 'a'))
    for q, (x, z, r, H, a0, sway, g, c) in enumerate(F):
        def ring(y, x=x, z=z, r=r, H=H, a0=a0, sway=sway):
            h = max(0.0, min(1.0, (y - base) / (H - base))); k = r * (0.80 + 0.62 * h * (1 - h) * 2.0) * max(0.012, (1 - h ** 2.6)) ** 0.72; tw = a0 + 1.9 * h; e = sway * (math.sin(math.pi * 1.55 * h) * 0.9 + 0.5 * h); cx, cz_ = x + e * math.sin(a0 + 0.6), z + e * math.cos(a0 + 0.6); P = []
            for i in range(m): a = TAU * i / m; w = k * (1.0 + 0.34 * max(0.0, math.cos(a)) ** 5 - 0.08 * math.cos(2 * a)); P.append((cx + w * math.sin(a + tw), cz_ + w * 0.92 * math.cos(a + tw)))
            return P
        N = pick(22, 11, 6); Y = [base + (H - base) * (1 - (1 - k / N) ** 1.25) for k in range(N + 1)]; hull(g, ring, Y, fl, base, 1.6); lid('soffit_d', ring(base), base, up=False)
        if K.LOD == 0: storeys('bronze', ring, base, fl, int((H - 8 - base) / fl), 0.16, 0.20)
        for i, lit in ((0, 'neon_' + c), (m // 3, None), (m - m // 3, None)):         # the crest of each tongue, and two seams
            if K.LOD == 2 and i: continue
            E = [at3(ring(y)[i], y) for y in Y]; O = [norm((nrm(ring(y), i)[0], 0.0, nrm(ring(y), i)[2])) for y in Y[:-1]]; O.append(O[-1]); ribbon('gold' if lit else 'bronze', E, O, pick(0.55 if lit else 0.22, 0.8 if lit else 0.4, 1.4), 0.7 if lit else 0.35, lit, 0.22 if K.LOD == 0 else 0.5)
        band('crown_%s' % c, ring(base + 0.8), base + 0.1, base + 0.7, 0.14, 0.0); solids(ring, base, H - 10, 7)
    C = resample([(18.0 * math.sin(a), 16.0 * math.cos(a)) for a in [TAU * i / 40 for i in range(40)]], 32); band('white', offset(C, 1.4), base - 0.5, base + 0.4, 0.0, -1.0); lid('terrace', offset(C, 1.4), base + 0.1); lid('soffit_d', offset(C, 1.4), base - 0.45, up=False)
    for i in range(14): a = TAU * (i + 0.3) / 14; treelet(17.6 * math.sin(a), base + 0.1, 15.6 * math.cos(a), 2.8 + (i % 4) * 0.5, 500 + i)
    rail(offset(C, 1.2), base + 0.3); lobby(C, base - 0.45, (5.0, 5.0), door_sides=(0.0, 0.5), seed=50); washes(20.0, 2.0, 'am', 6, 90)
    if K.LOD == 0: solid((-16, base - 0.5, -14), (16, base + 0.1, 14))


# ------------------------------------------------------------------------------------------------ THE PLATES, 157 m
def plates():
    """Thirty-eight white floors that each reach out where they like: a soft hilly landscape stood on end, balconies in its bays, glass far back in the shade."""
    base, fl, n = 9.0, 3.9, 38; m = pick(72, 36, 16); top = base + fl * n; core = 14.2
    def ring(k, d=0.0):
        P = []
        for i in range(m):
            a = TAU * i / m; s, c = math.sin(a), math.cos(a); r = core / (abs(s) ** 5 + abs(c) ** 5) ** 0.2; w = 3.6 + 2.3 * math.sin(3 * a + 0.21 * k) + 1.5 * math.sin(5 * a - 0.33 * k + 1.0) * math.sin(0.17 * k + 0.6); P.append(((r + max(0.5, w) + d) * s, (r + max(0.5, w) + d) * c))
        return P
    C = [(core / (abs(math.sin(a)) ** 5 + abs(math.cos(a)) ** 5) ** 0.2 * math.sin(a), core / (abs(math.sin(a)) ** 5 + abs(math.cos(a)) ** 5) ** 0.2 * math.cos(a)) for a in [TAU * i / 32 for i in range(32)]]
    wall_uv('glass_t', C, base, top, 1.6, 0, n, smooth=True)
    for k in range(0, n + 1, pick(1, 1, 3)):
        y = base + fl * k; P = ring(k); t = pick(0.42, 0.5, 1.6); band('white', P, y - t, y + 0.05, 0.0, None)
        lid('terrace' if k == n else 'floor_l', P, y + 0.05); lid('soffit', P, y - t, up=False)
        if K.LOD == 0:
            rail(offset(P, -0.25), y + 0.05)
            if k % 5 == 0: band('neon_g' if k % 10 else 'neon_c', offset(P, 0.02), y - 0.30, y - 0.18, 0.02, 0.0)
            for j in range(3): i = (k * 17 + j * 24) % m; q = P[i]; l = math.hypot(*q); (treelet(q[0] * (1 - 1.3 / l), y + 0.05, q[1] * (1 - 1.3 / l), 2.5, 5100 + k * 5 + j) if l > 18.6 and k < n else None)
    for i in range(20): a = TAU * i / 20; r = (8.0, 12.5)[i % 2]; treelet(r * math.sin(a), top, r * math.cos(a), 3.8 + (i % 4) * 0.5, 5300 + i)
    plant_room(4.0, 4.0, top, 3.4) if K.LOD < 2 else None; band('crown_g', ring(n), top - 0.42, top - 0.05, 0.05, 0.0)
    stand(resample(circle(16.0, 24), 13), 0.5, base, 'white', 0.8); lobby(resample(circle(12.5, 36), 26), base - 0.5, (4.5, 4.5), door_sides=(0.0, 0.5), seed=51); solids(lambda y: circle(18.5, 16), base, top, 1); washes(21.5, 1.9, 'gc', 6, 90)


# ------------------------------------------------------------------------------------------------ THE CORAL, 140 m
def coral():
    """A white shell full of round holes, large in its belly and small at foot and head, as if it had grown there; the rooms shine through from behind."""
    base, H, NX, NY = 6.5, 140.0, 20, 35; R = random.Random(52); J = {}
    def sw(y): h = (y - base) / (H - base); return 0.80 + 0.24 * math.sin(math.pi * (0.10 + 0.86 * h)) - 0.16 * h ** 3
    def at(u, y, d=0.0): a = TAU * u / NX; s, c = math.sin(a), math.cos(a); r = 1.0 / (abs(s) ** 2.6 + abs(c) ** 2.6) ** (1 / 2.6); k = sw(y) * (1 + 0.035 * math.sin(3 * a + y * 0.06)); return ((18.6 * k * r + d) * s, y, (16.8 * k * r + d) * c)
    Y = [base + (H - base) * k / pick(20, 10, 6) for k in range(pick(20, 10, 6) + 1)]; m = pick(40, 28, 16); ring = lambda y, d=0.0: [(at(NX * i / m, y, d)[0], at(NX * i / m, y, d)[2]) for i in range(m)]
    hull('glass_h' if K.LOD < 2 else 'glass_s', lambda y: ring(y, pick(-1.5, -0.5, 0.0)), Y, 4.0, base, 1.6); lid('soffit', ring(base), base, up=False)
    hy = (H - base) / NY; M = pick(12, 6)
    def corner(i, j):                                     # a corner of the net, moved a little, the same for the three cells that share it
        key_ = (i % (2 * NX), j)
        if key_ not in J: J[key_] = (R.uniform(-0.13, 0.13), R.uniform(-0.16, 0.16) if 0 < j < 3 * NY else 0.0)
        return (i * 0.5 + J[key_][0], j / 3 + J[key_][1])
    if K.LOD < 2:
        for r in range(NY):
            for c in range(NX):
                o = r % 2; I = 2 * c + o; V = [corner(I, 3 * r - 1 if r else 0), corner(I + 1, 3 * r + 1 if r else 1), corner(I + 1, 3 * r + 3 - 0 if False else 3 * r + 2 if r < NY - 1 else 3 * r + 3), corner(I, 3 * r + 4 if r < NY - 1 else 3 * r + 3), corner(I - 1, 3 * r + 2 if r < NY - 1 else 3 * r + 3), corner(I - 1, 3 * r + 1 if r else 1)]
                u0, v0 = sum(v[0] for v in V) / 6, sum(v[1] for v in V) / 6; h = r / (NY - 1); size = 0.50 + 0.36 * math.sin(math.pi * min(1, h * 1.08)) ** 0.8 + R.uniform(-0.16, 0.10); L = []
                for i in range(M):                        # the cell's own outline at M places round it, and the hole's, rounder and smaller
                    s = 6 * i / M; a, b = V[int(s) % 6], V[(int(s) + 1) % 6]; f = s - int(s); E = (a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f); L.append(E)
                rr = min(math.hypot((e[0] - u0) * 5.6, (e[1] - v0) * hy) for e in L); Q = []
                for e in L: dx, dy = (e[0] - u0) * 5.6, (e[1] - v0) * hy; l = max(1e-5, math.hypot(dx, dy)); k = (0.55 * rr + 0.45 * l) * size / l; Q.append((u0 + dx * k / 5.6, v0 + dy * k / hy))
                P = lambda e, d: at(e[0], base + min(max(e[1], 0), NY) * hy, d); n_ = norm(sub(P((u0, v0), 1.0), P((u0, v0), 0.0)))
                for i in range(M):
                    j = (i + 1) % M; poly('white', [P(L[i], 0.0), P(L[j], 0.0), P(Q[j], 0.22), P(Q[i], 0.22)], n_); poly('pore_a' if r < 11 else 'pore_m' if r < 23 else 'pore_v', [P(Q[i], 0.22), P(Q[j], 0.22), P(Q[j], -1.5), P(Q[i], -1.5)], sub(P((u0, v0), 0), P(Q[i], 0))) if K.LOD == 0 else None
                if K.LOD == 0 and R.random() < 0.10: g = ('neon_m', 'neon_a', 'neon_v')[R.randrange(3)]; [poly(g, [P(Q[i], -1.30), P(Q[(i + 1) % M], -1.30), P(Q[(i + 1) % M], -1.46), P(Q[i], -1.46)], sub(P((u0, v0), 0), P(Q[i], 0))) for i in range(M)]
    else:
        for r in range(1, 9): y = base + (H - base) * r / 9; band('white', ring(y, 0.05), y - 1.6, y + 1.6, 0.0, 0.0)
        for i in range(0, 16, 2): E = [at(NX * i / 16, y, 0.1) for y in Y]; ribbon('white', E, [norm((p[0], 0, p[2])) for p in E], 2.2, 0.2)
    T = ring(H, 0.0); band('white', T, H - 0.6, H + 1.4, 0.25, -0.8); lid('terrace', T, H); band('crown_m', offset(T, -0.8), H + 0.3, H + 1.0, 0.0, -0.1); band('white', ring(base), base - 0.5, base + 0.2, 0.2, -1.0)
    for i in range(12): a = TAU * i / 12; treelet(8.2 * math.sin(a), H, 7.2 * math.cos(a), 3.6 + (i % 3) * 0.7, 520 + i, 'leaf_p' if i % 3 == 0 else None)
    stand(resample(ring(base, -1.2), 11), 0.5, base, 'white', 1.0); lobby(resample(ring(base, -3.0), 26), base - 0.4, (4.5, 4.0), door_sides=(0.0, 0.5), seed=52); solids(lambda y: ring(y), base, H, 5); washes(20.0, 1.7, 'mav', 6, 80)


# ------------------------------------------------------------------------------------------------ THE WELLS, 127 m
def wells():
    """One great block of pale stone, and rooms of air cut out of it, four storeys high: gates to the sky, their walls red lacquer and lit, gardens on their floors."""
    u, NX, NY = 12.0, 4, 10; base = 7.0; X = -NX * u / 2; R = random.Random(53); gone = set()
    for i in range(4): gone |= {(i, 2, 1), (i, 3, 1)}; gone |= {(1, 5, i), (1, 6, i)}      # (one right through from side to side, one from front to back above it)
    gone |= {(3, 7, 3), (3, 8, 3), (3, 9, 3), (3, 9, 2), (0, 0, 3), (0, 9, 0), (0, 8, 0), (2, 9, 1), (2, 9, 2), (3, 0, 0), (3, 1, 0), (0, 4, 3), (0, 5, 3)}; full = lambda i, j, k: 0 <= i < NX and 0 <= k < NX and 0 <= j < NY and (i, j, k) not in gone
    inside = lambda i, j, k: 0 <= i < NX and 0 <= k < NX and 0 <= j < NY
    for i in range(NX):
        for j in range(NY):
            for k in range(NX):
                if not full(i, j, k): continue
                x, y, z = X + i * u, base + j * u, X + k * u; c = (x + 6, y + 6, z + 6)
                for d in ((1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1)):
                    q = (i + d[0], j, k + d[2])
                    if full(*q): continue
                    red = inside(*q); t = (d[2], 0, -d[0]); at = lambda a, b, o: add(add(add(c, mul(t, a)), (0, b, 0)), mul(d, 6 + o)); seed = i * 31 + j * 57 + k * 13
                    if K.LOD == 2: quv('glass_h' if red else 'glass_s', at(-6, -6, 0), at(6, -6, 0), at(6, 6, 0), at(-6, 6, 0), 0, 4, j * 3, j * 3 + 3); [quad('lacquer' if red else 'stone', at(-6, b - 0.8, 0.04), at(6, b - 0.8, 0.04), at(6, b + 0.8, 0.04), at(-6, b + 0.8, 0.04)) for b in (-5.2, -2, 2, 5.2)]; continue
                    g = 'lacquer' if red else 'stone'; W, S = (4, 3) if not red else (3, 3); w, h = 12.0 / W, 4.0; ins = -0.3 if K.LOD else -0.9 if not red else -0.35; mx = 0.42 if not red else 0.30
                    quv('glass_h' if red else 'glass_s', at(-6, -6, ins), at(6, -6, ins), at(6, 6, ins), at(-6, 6, ins), seed * W, seed * W + W * 2, j * 3, j * 3 + 3)
                    if K.LOD == 1:                        # (from further off: the grid alone, flat before the glass)
                        for a in range(W + 1): e0, e1 = max(-6, -6 + a * w - mx), min(6, -6 + a * w + mx); quad(g, at(e0, -6, 0), at(e1, -6, 0), at(e1, 6, 0), at(e0, 6, 0))
                        for b in range(S + 1): f0, f1 = max(-6, -6 + b * h - 0.38), min(6, -6 + b * h + 0.38); quad(g, at(-6, f0, 0), at(6, f0, 0), at(6, f1, 0), at(-6, f1, 0))
                        continue
                    for a in range(W + 1):                # the grid of stone: posts and lintels, their sides
                        e0, e1 = max(-6, -6 + a * w - mx), min(6, -6 + a * w + mx); quad(g, at(e0, -6, 0), at(e1, -6, 0), at(e1, 6, 0), at(e0, 6, 0))
                        if a: poly(g, [at(e0, -6, 0), at(e0, 6, 0), at(e0, 6, ins), at(e0, -6, ins)], mul(t, -1))
                        if a < W: poly(g, [at(e1, -6, 0), at(e1, 6, 0), at(e1, 6, ins), at(e1, -6, ins)], t)
                    for b in range(S + 1):
                        f0, f1 = max(-6, -6 + b * h - 0.38), min(6, -6 + b * h + 0.38)
                        for a in range(W): e0, e1 = -6 + a * w + mx, -6 + (a + 1) * w - mx; quad(g, at(e0, f0, 0), at(e1, f0, 0), at(e1, f1, 0), at(e0, f1, 0)); (poly(g, [at(e0, f1, 0), at(e1, f1, 0), at(e1, f1, ins), at(e0, f1, ins)], (0, 1, 0)) if b < S else None); (poly(g, [at(e0, f0, 0), at(e1, f0, 0), at(e1, f0, ins), at(e0, f0, ins)], (0, -1, 0)) if b else None)
                    if red and K.LOD == 0: beam('neon_a', at(-6, 5.8, 0.05), at(6, 5.8, 0.05), d, 0.14, 0.10); beam('neon_m', at(-6, -5.8, 0.05), at(6, -5.8, 0.05), d, 0.10, 0.10)
                if not full(i, j + 1, k):
                    y1 = y + u; quad('terrace', (x, y1, z + u), (x + u, y1, z + u), (x + u, y1, z), (x, y1, z))
                    for q in range(4 if (i + k) % 2 else 3): treelet(c[0] + R.uniform(-4.6, 4.6), y1, c[2] + R.uniform(-4.6, 4.6), R.uniform(4.2, 7.0), 5400 + i * 50 + j * 11 + k * 7 + q * 131, 'leaf_p' if R.random() < 0.3 else None)
                    for d in ((1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1)):
                        if full(i + d[0], j + 1, k + d[2]) or (full(i + d[0], j, k + d[2]) and not full(i + d[0], j + 1, k + d[2])): continue
                        t = (d[2], 0, -d[0]); a, b = [(c[0] + t[0] * e + d[0] * 5.8, c[2] + t[2] * e + d[2] * 5.8) for e in (-6, 6)]; rail([a, b], y1, False); hedge(a, b, y1, 0.8, 0.3, i * 7 + j * 5 + k)
                if not full(i, j - 1, k):
                    quad('soffit', (x, y, z), (x + u, y, z), (x + u, y, z + u), (x, y, z + u))
                    if j and K.LOD == 0: [box('lantern_w', (c[0] + a * 3 - 0.35, y - 1.7 - 0.5 * ((a + b) % 3), c[2] + b * 3 - 0.35), (c[0] + a * 3 + 0.35, y - 1.0 - 0.5 * ((a + b) % 3), c[2] + b * 3 + 0.35)) for a in (-1, 1) for b in (-1, 1)]
                if K.LOD == 0 and k == 0: pass
    if K.LOD == 0:
        for j in range(NY):
            for k in range(NX):                           # (whole runs of a row at once)
                i = 0
                while i < NX:
                    if not full(i, j, k): i += 1; continue
                    e = i
                    while e < NX and full(e, j, k): e += 1
                    solid((X + i * u, base + j * u, X + k * u), (X + e * u, base + (j + 1) * u, X + (k + 1) * u)); i = e
    stand([(X + 1.4 + (NX * u - 2.8) * a / 4, X + 1.4 + (NX * u - 2.8) * b / 4) for a in range(5) for b in range(5) if (a in (0, 4) or b in (0, 4)) and any(full(i, 0, k) for i in (a - 1, a) for k in (b - 1, b))], 0.55, base, 'stone'); P = [(-X - 4, -X - 4), (-X - 4, X + 4), (X + 4, X + 4), (X + 4, -X - 4)]; lobby(resample(P, 34), base - 0.4, (8.0, 8.0), door_sides=(0.06, 0.56), seed=53); washes(25.4, 1.5, 'a', 8, 70)


# ------------------------------------------------------------------------------------------------ THE OPEN BOOK, 152 m
def book():
    """A book stood open on the square: its pages swell out toward one, the lines on them are lit windows; behind, a dark cover with gold on it."""
    base, fl, n = 7.0, 4.0, 36; top = base + fl * n; m = pick(18, 9, 4); W = 20.5; R = random.Random(54)
    f = lambda t: -5.0 + 15.5 * math.sin(math.pi * min(1.0, t * 1.0 + 0.0) ** 0.55 * 0.62) - 3.0 * t ** 2.2; b = lambda t: -13.0 + 13.0 * t ** 1.25
    F = [(W * s * t, f(t)) for s, t in [(-1, 1 - i / m) for i in range(m)] + [(1, i / m) for i in range(m + 1)]]; B = [(W * s * t, b(t)) for s, t in [(1, 1 - i / m) for i in range(m)] + [(-1, i / m) for i in range(m + 1)]]
    for half in (F[:m + 1], F[m:]):                       # the pages: glass, a white edge every storey, words of light
        L = [0.0]; [L.append(L[-1] + math.dist(p, q)) for p, q in zip(half, half[1:])]; ln = L[-1]
        def pt(s, y, d=0.0):
            k = min(range(len(L) - 1), key=lambda i: 0 if L[i] <= s <= L[i + 1] + 1e-6 else 1 + abs(L[i] - s)); e = (s - L[k]) / (L[k + 1] - L[k]); p, q = half[k], half[k + 1]; o = norm((-(q[1] - p[1]), 0, q[0] - p[0])); return (p[0] + (q[0] - p[0]) * e + o[0] * d, y, p[1] + (q[1] - p[1]) * e + o[2] * d), o
        for i in range(len(half) - 1): p, q = half[i], half[i + 1]; quv('glass_s', at3(p, base), at3(q, base), at3(q, top), at3(p, top), L[i] / 1.6, L[i + 1] / 1.6, 0, n)
        for k in range(0, n + 1, pick(1, 2, 6)):
            E = [pt(s, base + fl * k, 0.04) for s in L]; ribbon('ivory', [e[0] for e in E], [e[1] for e in E], pick(0.45, 0.8, 2.2), 0.25)
            if K.LOD < 2 and 2 < k < n - 1 and k % 7:     # a line of text: words, a gap between them; the last line of a paragraph is short
                s, stop = 1.8, (ln - 1.8) * (0.45 if k % 7 == 1 else 1.0)
                while s < stop - 1.0:
                    w = min(R.uniform(1.4, 4.6), stop - s); a, c = pt(s, base + fl * k + 2.0, 0.12), pt(s + w, base + fl * k + 2.0, 0.12); beam('neon_w' if R.random() < 0.93 else 'neon_a', a[0], c[0], norm(add(a[1], c[1])), pick(0.34, 0.6), 0.12); s += w + 0.9
    for i in range(len(B) - 1):                           # the cover, thick, round at the back, its ornament
        p, q = B[i], B[i + 1]; poly('cover', [at3(p, base - 1.2), at3(q, base - 1.2), at3(q, top + 2.2), at3(p, top + 2.2)], (-(q[1] - p[1]) * (1 if q[0] < p[0] else -1), 0, -1.0 if True else 0))
        if K.LOD < 2: quv('glass_k', add(at3(p, base + 14), (0, 0, -0.04)), add(at3(q, base + 14), (0, 0, -0.04)), add(at3(q, top - 14), (0, 0, -0.04)), add(at3(p, top - 14), (0, 0, -0.04)), i * 1.5, i * 1.5 + 1.5, 3, 32)
    for y0, y1 in ((base - 1.2, base), (top, top + 2.2)): poly('cover', [at3(p, y1) for p in (F[-1], (W + 0.8, b(1) - 0.2), (W + 0.8, f(1) + 1.2))], (0, 1, 0)) if False else None
    for y, w in ((base + 6, 1.0), (base + 9, 0.35), (top - 5, 0.35), (top - 8, 1.0)): ribbon('gold', [add(at3(p, y), (0, 0, -0.06)) for p in B], [norm((0.3 * p[0] / W, 0, -1))] * len(B), w, 0.2)
    if K.LOD == 0:                                        # (a gold rose on each board, five bands on the spine)
        for s in (1, -1): x = s * 11.0; t = 11.0 / W; z = b(t) - 0.35; o = norm((s * 0.55, 0, -1)); [ribbon('gold', [add((x, 80, z), add(mul((-o[2], 0, o[0]), rr * math.cos(a)), (0, rr * math.sin(a), 0))) for a in [TAU * i / 24 for i in range(25)]], [o] * 25, 0.35, 0.3) for rr in (8.0, 7.0, 4.4)]; [beam('gold', add((x, 80, z), add(mul((-o[2], 0, o[0]), 4.4 * math.cos(a)), (0, 4.4 * math.sin(a), 0))), add((x, 80, z), add(mul((-o[2], 0, o[0]), 7.0 * math.cos(a + 0.26)), (0, 7.0 * math.sin(a + 0.26), 0))), o, 0.25, 0.3) for a in [TAU * i / 12 for i in range(12)]]
        for s in (1, -1):
            for t in (0.06, 0.97): p = (s * W * t, b(t)); beam('gold', add(at3(p, base + 13), (0, 0, -0.1)), add(at3(p, top - 13), (0, 0, -0.1)), norm((0.3 * s, 0, -1)), 0.5, 0.2)
        for k in range(7): y = base + 16 + 18 * k; box('gold', (-1.6, y, -13.5), (1.6, y + 1.4, -12.4), skip='')
    P = F + [(W + 0.5, f(1)), (W + 0.5, b(1))] + B[1:-1] + [(-W - 0.5, b(1)), (-W - 0.5, f(1))]; lid('terrace', P, top); lid('soffit', P, base, up=False)
    for s in (1, -1): box('cover', (min(s * (W - 0.2), s * (W + 0.7)), base - 1.2, b(1) - 0.2), (max(s * (W - 0.2), s * (W + 0.7)), top + 2.2, f(1) + 1.0), skip='')
    if K.LOD < 2:                                         # the edges of the pages on top, a red ribbon that hangs down between them
        for j in range(7): Q = [(p[0] * 0.98, top + 0.5, p[1] + (b(abs(p[0]) / W) - p[1]) * (j + 0.5) / 7.5) for p in F]; ribbon('ivory', Q, [(0, 1, 0)] * len(Q), 0.35, 0.9)
        Q = [(0.0, top + 1.5, -8.0), (0.0, top + 1.6, -5.2), (0.0, top - 6, -3.4), (0.6, 60, -3.1), (-0.5, 34, -2.6), (0.4, 17, -1.2)]; ribbon('lacquer', Q, [(0, 1, 0.2), (0, 1, 1), (0, 0, 1), (0, 0, 1), (0, 0, 1), (0, 0.2, 1)], 1.7, 0.12)
    stand([(p[0] * 0.92, p[1] * 0.86) for p in F[::max(1, m // 4)]] + [(p[0] * 0.90, p[1] * 0.86) for p in B[1::max(1, m // 3)]], 0.42, base - 1.2, 'ivory')
    V = [(15, 7), (15, -2), (6, -9), (-6, -9), (-15, -2), (-15, 7)]; lobby(resample(V, 24), base - 1.2, (5.0, 2.5), door_sides=(0.0, 0.5), seed=54)
    if K.LOD == 0:
        for s in (1, -1): solid((min(0, s * 10), base - 1, -11), (max(0, s * 10), top, 8)); solid((min(s * 10, s * W), base - 1, -5), (max(s * 10, s * W), top, 9.5))
        for x in (-13, 13): wash((x, 0.4, 14), (0, 1, -0.05), 1.7, 18, 42, 80, 'w'); wash((x, 0.4, -12.5), (0, 1, 0.09), 1.5, 20, 46, 80, 'a')


# ------------------------------------------------------------------------------------------------ THE PEARLS, 186 m
def pearl():
    """Three glass balls on three leaning legs, large, middling, small, a needle through them all: the one thing in the city a child draws from memory."""
    S = ((15.5, 40.0, 'glass_r', 'm'), (9.6, 92.0, 'glass_s', 'v'), (5.4, 126.0, 'glass_r', 'm')); m = pick(40, 22, 12); q = pick(20, 11, 6)
    for i, (r, y, g, c) in enumerate(S):
        revolve(g, [(max(0.01, r * math.cos(b)), y + r * math.sin(b)) for b in [-math.pi / 2 + math.pi * k / q for k in range(q + 1)]], m, (round(TAU * r / 1.7), 4.0, y - r))
        if K.LOD < 2:                                     # ribs from pole to pole, turning as they go; a deck round the middle with light above and below
            N = pick(18, 9); J = pick(14, 7)
            for k in range(N):
                for s in (1, -1): Q = [polar((r + 0.04) * math.cos(b), TAU * k / N + s * 0.62 * b, y + (r + 0.04) * math.sin(b)) for b in [-1.40 + 2.80 * j / J for j in range(J + 1)]]; ribbon('white', Q, [norm(sub(p, (0, y, 0))) for p in Q], pick(0.26, 0.5) * (0.7 + 0.3 * r / 15.5), 0.35)
        revolve('white', [(r * 0.97, y - 0.9), (r + 1.3, y - 0.45), (r + 1.3, y + 0.35), (r * 0.97, y + 0.9)], m); revolve('crown_' + c, [(r + 1.33, y - 0.32), (r + 1.33, y + 0.22)], m)
        if K.LOD == 0: rail(circle(r + 1.1, 36), y + 0.4); solid((-r * 0.94, y - r * 0.5, -r * 0.55), (r * 0.94, y + r * 0.5, r * 0.55)); solid((-r * 0.55, y - r * 0.5, -r * 0.94), (r * 0.55, y + r * 0.5, r * 0.94)); solid((-r * 0.55, y - r * 0.92, -r * 0.55), (r * 0.55, y + r * 0.92, r * 0.55))
    for k in range(3):                                    # the legs, and the three tubes that run up through the balls
        a = TAU * k / 3; f, t = polar(20.0, a, 0.0), polar(3.4, a, 80.0); cyl('white', f, t, pick(1.9, 1.9, 2.0), pick(18, 9, 5), 1.2, caps=False); n = norm(sub(t, f)); s = norm(cross(n, (0, 1, 0))); o = norm(cross(s, n)); o = o if o[1] < 0 or True else o
        for w in (1, -1): beam(('neon_m', 'neon_v', 'neon_c')[k], add(f, mul(s, 1.86 * w)), add(t, mul(s, 1.22 * w)), mul(s, w), pick(0.18, 0.4, 0.9), 0.12)
        revolve_at = polar(20.0, a, 0.0); box('stone', (f[0] - 2.6, 0, f[2] - 2.6), (f[0] + 2.6, 0.9, f[2] + 2.6)) if K.LOD < 2 else None
        p = polar(2.5, a + math.pi / 3, 0); cyl('white', (p[0], 5.0, p[2]), (p[0], 128, p[2]), 1.15, pick(14, 7, 4), caps=False)
        if K.LOD == 0:
            for j in range(6): c = lerp(f, t, (j + 0.5) / 6); solid((c[0] - 2.4, 80 * j / 6, c[2] - 2.4), (c[0] + 2.4, 80 * (j + 1) / 6, c[2] + 2.4))
            for j in range(9): y = 58 + 2.6 * j; revolve('metal_l', [(3.9, y), (4.05, y + 0.12), (3.9, y + 0.24)], 20) if k == 0 else None
    solid((-3.4, 0, -3.4), (3.4, 128, 3.4)) if K.LOD == 0 else None
    revolve('white', [(2.4, 131.0), (1.0, 138.0), (0.55, 160.0), (0.12, 186.0)], pick(12, 7, 4)); [revolve('crown_v', [(0.95 - 0.1 * j, 143.0 + 9 * j), (1.5 - 0.2 * j, 143.5 + 9 * j), (0.95 - 0.1 * j, 144.0 + 9 * j)], 12) for j in range(3)] if K.LOD < 2 else None
    C = circle(13.0, pick(40, 24, 12)); P = circle(15.4, pick(40, 24, 12)); lid('terrace', P, 6.0); band('white', P, 5.2, 6.3, 0.0, -0.6); lid('soffit', P, 5.2, up=False); band('crown_m', P, 5.45, 5.8, 0.05, 0.0); lobby(resample(C, 30), 5.2, (4.0, 4.0), door_sides=(0.0, 0.5), seed=55); rail(offset(P, -0.4), 6.0)
    for i in range(15): a = TAU * i / 15; r = 11.5 if i % 2 else 13.6; treelet(r * math.sin(a), 6.0, r * math.cos(a), 3.2 + (i * 7 % 5) * 0.4, 560 + i, 'leaf_p' if i % 3 == 0 else None)
    washes(17.5, 2.0, 'mv', 6, 80, math.pi / 6)
    if K.LOD == 0: solid((-13, 5.2, -9), (13, 6.0, 9)); solid((-9, 5.2, -13), (9, 6.0, 13))


# ------------------------------------------------------------------------------------------------ THE HELIX, 150 m
def helix():
    """A glass stem and two green paths that wind up round it, one opposite the other, all the way to a garden on the roof; rungs tie them to the stem."""
    base, fl, H, r, w0, w1 = 6.0, 4.0, 146.0, 8.2, 10.4, 13.6; m = pick(36, 20, 10); revolve('glass_t', [(r, base), (r, H)], m, (30, fl, base)); lid('soffit', circle(r, 24), base, up=False); lid('terrace', circle(r, 24), H); band('white', circle(r, 24), H - 0.6, H + 0.8, 0.5, -0.4); band('crown_g', circle(r + 0.5, 24), H - 0.3, H + 0.2, 0.05, 0.0)
    if K.LOD == 0: [band('metal_l', circle(r, 36), base + fl * k - 0.1, base + fl * k + 0.1, 0.22, 0.0) for k in range(1, 35)]
    T = 4.0; N = pick(192, 96, 40); R = random.Random(56)
    for s in range(2):
        A = [TAU * (T * i / N + 0.5 * s) for i in range(N + 1)]; Y = [base + 0.5 + (H - 4.0 - base) * i / N for i in range(N + 1)]; lit = ('neon_g', 'neon_c')[s]
        for i in range(N):
            a, b, y, z = A[i], A[i + 1], Y[i], Y[i + 1]; o = norm(polar(1, 0.5 * (a + b), 0))
            q = lambda rr, dy: (polar(rr, a, y + dy), polar(rr, b, z + dy))
            i0, i1 = q(w0, 0.0); o0, o1 = q(w1, 0.0); poly('soil', [i0, o0, o1, i1], (0, 1, 0)); u0, u1 = q(w0 + 0.7, -1.3); v0, v1 = q(w1 - 0.7, -1.3); poly('white', [u0, v0, v1, u1], (0, -1, 0))
            e0, e1 = q(w1, 0.55); d0, d1 = q(w1 - 0.7, -1.3); poly('white', [e0, d0, d1, e1], add(o, (0, -0.4, 0))); f0, f1 = q(w1 - 0.18, 0.55); poly('white', [e0, e1, f1, f0], (0, 1, 0)); poly('white', [f0, f1, o1 if False else q(w1 - 0.18, 0.0)[1], q(w1 - 0.18, 0.0)[0]], mul(o, -1))
            g0, g1 = q(w0, 0.55); h0, h1 = q(w0 + 0.7, -1.3); poly('white', [g0, h0, h1, g1], add(mul(o, -1), (0, -0.4, 0))); k0, k1 = q(w0 + 0.18, 0.55); poly('white', [g0, g1, k1, k0], (0, 1, 0))
            if K.LOD < 2: l0, l1 = q(w1 - 0.33, -0.33); m0, m1 = q(w1 - 0.45, -0.62); o_ = norm(add(o, (0, -0.4, 0))); poly(lit, [add(p, mul(o_, 0.05)) for p in (l0, m0, m1, l1)], o_)
            if K.LOD == 0:
                c = polar(0.5 * (w0 + w1), a, y); hedge((polar(w1 - 0.5, a, 0)[0], polar(w1 - 0.5, a, 0)[2]), (polar(w1 - 0.5, b, 0)[0], polar(w1 - 0.5, b, 0)[2]), y, 0.9, 0.5, 560 + i + s * 300, 'leaf_p' if (i // 13) % 4 == 1 else None)
                if i % 4 == 1: treelet(c[0], y, c[2], R.uniform(2.6, 4.2), 5700 + i + 400 * s, 'leaf_p' if (i // 13) % 4 == 1 else None)
            elif K.LOD == 1 and i % 4 == 1: c = polar(0.5 * (w0 + w1), a, y); treelet(c[0], y, c[2], 3.6, 5700 + i + 400 * s)
            if i % pick(6, 6, 8) == 0 and i: beam('white', polar(r, a, y - 0.7), polar(w0 + 0.5, a, y - 0.7), (0, -1, 0), pick(0.4, 0.6, 0.9), 0.4, back=True)
        if K.LOD == 0:
            for i in range(0, N, 6): a = A[min(i + 3, N)]; p = polar(12.0, a, 0); solid((p[0] - 2.2, Y[i] - 1.3, p[2] - 2.2), (p[0] + 2.2, Y[min(i + 6, N)] + 0.5, p[2] + 2.2))
    for i in range(10): a = TAU * i / 10; e = 6.0 if i % 2 else 3.2; treelet(e * math.sin(a), H, e * math.cos(a), 4.0 + (i % 3) * 0.8, 5990 + i, 'leaf_p' if i % 3 == 0 else None)
    rail(circle(r + 0.2, 30), H + 0.1); stand(resample(circle(r - 0.5, 24), 9), 0.42, base, 'white'); lobby(resample(circle(7.4, 24), 18), base - 0.4, (2.8, 2.8), door_sides=(0.0, 0.5), seed=56); solid((-r, base, -r), (r, H, r)) if K.LOD == 0 else None; washes(15.0, 1.8, 'gc', 6, 80)


# ------------------------------------------------------------------------------------------------ THE CURTAIN, 170 m
def drape():
    """A tower behind a curtain: thin white slats that hang in deep folds from its roof, drawn up at one corner so that one sees the warm glass and the hall behind."""
    base, fl, H = 8.5, 4.1, 165.0; hx, hz = 16.8, 14.0; C = rounded(hx, hz, 3.0, pick(5, 2, 1)); n = int((H - base) / fl); wall_uv('glass_h', C, base, H, 1.6, 0, n); lid('soffit', C, base, up=False); roof(C, H)
    if K.LOD == 0: [band('metal_l', C, base + fl * k - 0.12, base + fl * k + 0.12, 0.25, 0.0) for k in range(1, n)]
    elif K.LOD == 1: [band('metal_l', C, base + fl * k - 0.25, base + fl * k + 0.25, 0.2, 0.0) for k in range(4, n, 4)]
    a0 = 0.75; near_ = lambda a: math.cos(0.5 * (a - a0)) ** 2     # (1 at the corner where it is drawn up)
    hem = lambda a: 6.0 + 78.0 * near_(a) ** 5.0
    def pt(a, t):                                         # a: round it; t: 0 at the hem, 1 at the rail
        y = hem(a) + (H + 1.6 - hem(a)) * t; h = 1 - (y - 6) / (H - 4); g = near_(a) ** 5.0; b = a - 0.32 * g * math.sin(a - a0 + 1e-6) * (1 - t); s, c = math.sin(b), math.cos(b); r = 1.0 / (abs(s / (hx + 1.6)) ** 6 + abs(c / (hz + 1.6)) ** 6) ** (1 / 6); w = (0.35 + 1.25 * h ** 0.8) * (math.cos(19 * a) + 0.35 * math.cos(31 * a + 1.0)) + 2.2 * h - 1.4 * g * (1 - t) ; r += max(-1.0, w); return (r * s, y, r * c)
    N = pick(230, 92, 34); J = pick(12, 7, 3)
    for i in range(N):
        a = TAU * i / N; P = [pt(a, j / J) for j in range(J + 1)]; e = 0.01; O = [norm(cross(sub(pt(a + e, j / J), pt(a - e, j / J)), (0, 1, 0))) for j in range(J + 1)]; O = [o if o[0] * p[0] + o[2] * p[2] > 0 else mul(o, -1) for o, p in zip(O, P)]
        for (p, o), (q, u) in zip(zip(P, O), zip(P[1:], O[1:])):     # a slat: a strip that one sees from both sides
            w = pick(0.19, 0.44, 1.0); s, v = (o[2], 0, -o[0]), (u[2], 0, -u[0]); Q = [add(p, mul(s, -w)), add(p, mul(s, w)), add(q, mul(v, w)), add(q, mul(v, -w))]; poly('white', Q, o); poly('white_u' if K.LOD == 0 else 'white', Q, mul(o, -1))
    M = pick(230, 92, 34); L = [pt(TAU * i / M, 0.0) for i in range(M + 1)]; O = [norm((p[0], 0, p[2])) for p in L]; ribbon('gold', L, O, pick(0.7, 1.0, 1.6), 0.25, 'neon_a', 0.2)
    M = min(M, 116); O = [norm((p[0], 0, p[2])) for p in (pt(TAU * i / M, 0.0) for i in range(M + 1))]
    for t in ((0.33, 0.66, 1.0) if K.LOD == 0 else (1.0,)): Q = [pt(TAU * i / M, t) for i in range(M + 1)]; ribbon('metal_l' if t < 1 else 'gold', [mul(q, 1.0) if t == 1 else (q[0] * 0.988, q[1], q[2] * 0.988) for q in Q], O, 0.16 if t < 1 else pick(1.0, 1.4, 2.0), 0.2)
    band('crown_a', C, H - 1.6, H - 0.4, 0.2, 0.0); roof_kit(C, H, (5.0, 4.0), 57) if K.LOD < 2 else None; plant_room(5.0, 4.0, H, 3.0) if K.LOD < 2 else None
    stand(resample(offset(C, -1.0), 12), 0.45, base, 'gold'); lobby(resample(offset(C, -2.4), 26), base - 0.4, (5.0, 4.0), door_sides=(0.08, 0.58), seed=57); solids(lambda y: rounded(hx + 2.2, hz + 2.2, 3.0, 2), base, H, 1, 0.8)
    if K.LOD == 0: [wash((x, 0.4, z), (-x * 0.004, 1, -z * 0.004), 2.0, 18, 42, 100, c) for x, z, c in ((21, 0, 'w'), (-21, 0, 'w'), (0, 18.5, 'w'), (0, -18.5, 'w'), (19, 16.5, 'a'))]

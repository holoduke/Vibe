# HIGHMILL'S FIRST FOUR TOWERS (make_highmill.py; the frame, the sets: highmill_lib.py).
import math, random
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, room_light, shelter, nograss, solid, add, sub, mul, norm, cross, dot
from highmill_lib import *
from highmill_fine import roof_kit


# ------------------------------------------------------------------------------------------------ 1: THE TWIST, 268 m
def twist():
    """A rounded square that turns 80 degrees and draws in on its way up; fins on every bay, a line of light up each corner."""
    base, fl, n = 13.0, 4.0, 62
    top = base + fl * n                                   # 261
    crown = top + 12.0
    unit = rounded(1.0, 1.0, 0.42, 10)
    def ring(y, m):
        t = max(0.0, min(1.0, (y - base) / (crown - base)))
        a = 21.0 - 6.6 * t ** 1.15
        w = math.radians(80.0) * (t * t * (3 - 2 * t) * 0.35 + 0.65 * t)
        c, s = math.cos(w), math.sin(w)
        return [(a * (c * x + s * z), a * (-s * x + c * z)) for x, z in resample(unit, m)]
    if K.LOD == 0:
        m = 60
        ys = [base + fl * k for k in range(n + 1)] + [top + 4.0, top + 8.0, crown]
        R = [ring(y, m) for y in ys]
        for k in range(len(ys) - 1):
            y0, y1 = ys[k], ys[k + 1]
            for i in range(m):
                j = (i + 1) % m
                g = 'glass' if k < n else 'screen'
                quv(g, at3(R[k][i], y0), at3(R[k][j], y0), at3(R[k + 1][j], y1), at3(R[k + 1][i], y1), i, i + 1, k, k + 1)
                o = nrm(R[k], i); o1 = nrm(R[k + 1], i)
                a, b = at3(R[k][i], y0), at3(R[k + 1][i], y1)
                deep = 0.62 if i % 3 == 0 else 0.34
                beam('fin', sub(a, mul(o, 0.02)), sub(b, mul(o1, 0.02)), norm(add(o, o1)), 0.13, deep)
        for k in range(1, len(ys)):
            y = ys[k]
            band('fin', R[k], y - 0.12, y + 0.10, 0.20, -0.02)
        # the corners' lines of light
        for c in range(4):
            i = round(m * (c + 0.5) / 4) % m
            for k in range(len(ys) - 1):
                a, b = at3(R[k][i], ys[k]), at3(R[k + 1][i], ys[k + 1]); o = nrm(R[k], i)
                beam('led', add(a, mul(o, 0.60)), add(b, mul(o, 0.60)), o, 0.20, 0.12)
    else:
        m, step = (28, 4) if K.LOD == 1 else (12, 11)
        ks = list(range(0, n + 1, step))
        if ks[-1] != n: ks.append(n)
        ys = [(base + fl * k, k) for k in ks] + [(crown, n + 3)]
        R = [ring(y, m) for y, _ in ys]
        for q in range(len(ys) - 1):
            for i in range(m):
                j = (i + 1) % m
                N = (nrm(R[q], i), nrm(R[q], j), nrm(R[q + 1], j), nrm(R[q + 1], i))
                quv('glass', at3(R[q][i], ys[q][0]), at3(R[q][j], ys[q][0]), at3(R[q + 1][j], ys[q + 1][0]), at3(R[q + 1][i], ys[q + 1][0]), 60 * i / m, 60 * (i + 1) / m, ys[q][1], ys[q + 1][1], N)
        for c in range(4):
            i = round(m * (c + 0.5) / 4) % m
            for q in range(len(ys) - 1):
                o = nrm(R[q], i)
                beam('led', add(at3(R[q][i], ys[q][0]), mul(o, 0.3)), add(at3(R[q + 1][i], ys[q + 1][0]), mul(o, 0.3)), o, 0.45 if K.LOD == 1 else 1.0, 0.25)
    P = ring(base, 40 if K.LOD == 0 else 16)
    # under the first storey: a soffit, slanting columns, the lobby set back
    lid('soffit', P, base, up=False)
    Q = ring(top, 30 if K.LOD == 0 else 12)
    lid('roof', Q, top)
    if K.LOD < 2: plant_room(6.0, 6.0, top, 6.5); mast(0, 0, top + 6.5, top + 31.0, 0.55)
    band('fin', ring(crown, 60 if K.LOD == 0 else 20), crown - 0.3, crown + 0.5, 0.5, -0.3)
    for y, h in ((crown - 4.2, 3.7), (crown - 6.6, 1.6), (crown - 8.6, 0.8)): band('crown_c', ring(y, 60 if K.LOD == 0 else 20), y, y + h, 0.42, 0.05)      # (dark by day, the skyline's colour at night: wide and soft, thin and bright turns white)
    C = ring(base, 16); F = offset(C, 2.2)
    for i in range(16):
        a, b = offset(C, -0.9)[i], F[i]
        cyl('column', (b[0], 0.0, b[1]), (a[0], base, a[1]), 0.62, 14 if K.LOD == 0 else 5, 0.46, caps=False)
        if K.LOD == 0:
            cyl('metal_b', (b[0], 0.0, b[1]), (b[0], 0.16, b[1]), 0.80, 16)
            solid((b[0] - 0.6, 0, b[1] - 0.6), (b[0] + 0.6, 4, b[1] + 0.6))
    for i in range(0, 16, 2):                             # (lamps at the columns' feet: the timber over the walk glows)
        b = offset(C, 3.6)[i]; up_light((b[0], 0.3, b[1]), (-b[0] * 0.030, 1.0, -b[1] * 0.030), 1.3, 26, 52, 22)
    G = offset(ring(base, 24), -4.4)
    lobby(G, base - 0.4, (7.5, 7.5), door_sides=(0.0, 0.5), seed=2)
    if K.LOD == 0:
        for k in range(0, 13):
            y0 = base + (top - base) * k / 13; r = 21.0 - 6.6 * ((y0 + 10 - base) / (crown - base)) ** 1.15
            solid((-r * 0.86, y0, -r * 0.86), (r * 0.86, y0 + (top - base) / 13, r * 0.86))


# ------------------------------------------------------------------------------------------------ 2: THE LATTICE, 172 m
def lattice():
    """Bronze glass in a cage of steel: the diagonals carry the tower and come down to the paving as its columns."""
    base, fl, n = 12.0, 4.0, 38
    top = base + fl * n; crown = top + 8.0                # 164, 172
    hx, hz, c = 23.0, 16.0, 7.0
    P = [(0.0, hz), (hx - c, hz), (hx, hz - c), (hx, -hz + c), (hx - c, -hz), (-hx + c, -hz), (-hx, -hz + c), (-hx, hz - c), (-hx + c, hz)]
    E = P[1:]                                             # (the eight corners)
    wall_uv('glass', E, base, top, 1.5, 0, n)
    lid('soffit', E, base, up=False); roof(E, top)
    if K.LOD < 2: plant_room(8.0, 5.0, top, 4.5)
    roof_kit(E, top, (8.0, 5.0), 3)
    # the cage: along the whole way round, 12 diamonds; a diagonal climbs a half diamond in two storeys
    D = offset(E, 0.35)
    L = [0.0]
    for i in range(8): L.append(L[-1] + math.dist(D[i], D[(i + 1) % 8]))
    def pt(s):
        s %= L[-1]
        k = max(i for i in range(8) if L[i] <= s + 1e-9)
        a, b = D[k], D[(k + 1) % 8]; t = (s - L[k]) / (L[k + 1] - L[k])
        e = norm((b[0] - a[0], 0, b[1] - a[1]))
        return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t), (-e[2], 0.0, e[0])
    m = 12; W = L[-1] / m; H = 16.0                       # (a diamond: 11.6 m wide, 16 m high)
    if K.LOD < 2:
        y_end = crown
        w, d = (0.62, 0.50) if K.LOD == 0 else (0.75, 0.40)
        for i in range(m):
            for s in (1, -1):
                y = 0.0; x = i * W
                while y < y_end - 1e-6:
                    y1 = min(y + H / 2, y_end)
                    # cut where the way round turns a corner, so that a bar lies on the glass's side
                    x0, x1 = x + s * W * (y / H), x + s * W * (y1 / H)
                    cuts = [0.0, 1.0]
                    for q in range(-9, 26):
                        e = L[q % 8] + L[-1] * (q // 8)
                        if min(x0, x1) + 1e-3 < e < max(x0, x1) - 1e-3: cuts.append((e - x0) / (x1 - x0))
                    cuts.sort()
                    for t0, t1 in zip(cuts, cuts[1:]):
                        tm = 0.5 * (t0 + t1)
                        pa, _ = pt(x0 + (x1 - x0) * t0 + s * 1e-4); pb, _ = pt(x0 + (x1 - x0) * t1 - s * 1e-4); _, o = pt(x0 + (x1 - x0) * tm)
                        beam('bronze', at3(pa, y + (y1 - y) * t0), at3(pb, y + (y1 - y) * t1), o, w, d, back=y < base or y1 > top)
                    y = y1
        # where two cross: a cast node with a lamp in it
        if K.LOD == 0:
            for k in range(0, int(crown / (H / 2)) + 1):
                y = k * H / 2
                if y < 1 or y > crown - 1: continue
                for i in range(m):
                    p, o = pt((i + (0.5 if k % 2 else 0.0)) * W)
                    a = add(at3(p, y), mul(o, 0.02))
                    beam('bronze', add(a, (0, -0.85, 0)), add(a, (0, 0.85, 0)), o, 0.95, 0.62)
                    beam('led', add(add(a, mul(o, 0.60)), (0, -0.22, 0)), add(add(a, mul(o, 0.60)), (0, 0.22, 0)), o, 0.44, 0.06)
            for i in range(m):
                p, o = pt(i * W)
                solid((p[0] - 0.9, 0, p[1] - 0.9), (p[0] + 0.9, 3, p[1] + 0.9))
        # a belt every four storeys, a ring round the top
        for k in range(1, int(top / H) + 1):
            if K.LOD == 0: band('bronze', E, k * H - 0.14, k * H + 0.14, 0.42, 0.0)
        band('bronze', E, base - 0.5, base + 0.35, 0.75, -0.2)
        band('bronze', E, crown - 0.5, crown, 0.95, 0.10)
    band('crown_a', E, top + 1.4, top + 5.6, 0.05, -0.2)
    lobby(offset(E, -3.4), base - 0.5, (9.0, 5.0), door_sides=(0.12, 0.62), seed=3)
    if K.LOD == 0: solid((-hx + 2, base, -hz + 2), (hx - 2, top, hz - 2))


# ------------------------------------------------------------------------------------------------ 3: THE LANTERN, 204 m
def lantern():
    """Limestone in steps: tall piers between dark windows, terraces where it draws in, and a lantern that is lit at night."""
    fl = 3.9
    M = [(23.0, 23.0, 0, 7), (19.8, 19.8, 7, 27), (15.0, 15.0, 27, 38), (10.2, 10.2, 38, 45)]      # half widths, storeys
    base = 7.0
    Y = lambda k: base + fl * k
    bay = 3.2
    for q, (hx, hz, k0, k1) in enumerate(M):
        y0, y1 = Y(k0) if k0 else base, Y(k1)
        E = [(hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz)]
        wall_uv('glass', E, y0, y1, 1.6, k0, k1)
        # the head of a step: a cornice, a terrace
        if K.LOD < 2:
            band('stone', E, y1 - 0.9, y1 + 1.0, 0.95, -0.4)
            band('stone', E, y1 - 1.5, y1 - 1.2, 0.80, 0.0, fine=True)
        else: band('stone', E, y1 - 1.5, y1 + 1.0, 0.9, -0.4)
        lid('terrace', offset(E, 0.0), y1 + 0.05)
        # corner blocks and piers
        cw = 1.9
        for sx in (1, -1):
            for sz in (1, -1):
                box('stone', (sx * (hx - cw), y0, sz * (hz - cw)), (sx * (hx + 0.7), y1 - 0.2, sz * (hz + 0.7)), skip='yY')
        nb = int(round((2 * hx - 2 * cw) / bay)); w = (2 * hx - 2 * cw) / nb
        if K.LOD < 2:
            for i in range(1, nb):
                x = -hx + cw + i * w
                pw = 0.98; d = 0.72
                for s in (1, -1):
                    box('stone', (x - pw / 2, y0, s * hz), (x + pw / 2, y1 - 0.2, s * (hz + d)), skip='yYz' if s > 0 else 'yYZ')
                    box('stone', (s * hx, y0, x - pw / 2), (s * (hx + d), y1 - 0.2, x + pw / 2), skip='yYx' if s > 0 else 'yYX')
        else:
            # from afar the piers are a share of the wall: broad ones, half as many
            for i in range(1, nb, 2):
                x = -hx + cw + (i + 0.5) * w
                for s in (1, -1):
                    box('stone', (x - w * 0.45, y0, s * hz), (x + w * 0.35, y1 - 0.2, s * (hz + 0.6)), skip='yYz' if s > 0 else 'yYZ')
                    box('stone', (s * hx, y0, x - w * 0.45), (s * (hx + 0.6), y1 - 0.2, x + w * 0.35), skip='yYx' if s > 0 else 'yYX')
        # the spandrels: a bronze panel under every window, set back between the piers
        if K.LOD < 2:
            for k in range(k0, k1):
                y = Y(k)
                for s in (1, -1):
                    box('spandrel', (-hx + cw, y - 0.55, s * hz), (hx - cw, y + 0.62, s * (hz + 0.24)), skip='xXz' if s > 0 else 'xXZ')
                    box('spandrel', (s * hx, y - 0.55, -hz + cw), (s * (hx + 0.24), y + 0.62, hz - cw), skip='zZx' if s > 0 else 'zZX')
                    if K.LOD == 0:      # (a rib in the middle of each)
                        for i in range(nb):
                            x = -hx + cw + (i + 0.5) * w
                            box('metal_b', (x - 0.07, y - 0.60, s * (hz + 0.24)), (x + 0.07, y + 0.68, s * (hz + 0.34)), fine=True, skip='yz' if s > 0 else 'yZ')
                            box('metal_b', (s * (hx + 0.24), y - 0.60, x - 0.07), (s * (hx + 0.34), y + 0.68, x + 0.07), fine=True, skip='yx' if s > 0 else 'yX')
        if K.LOD == 0:
            solid((-hx - 0.6, y0, -hz - 0.6), (hx + 0.6, y1 + 1.0, hz + 0.6))
            # planted terraces: boxes along the parapet
            if q < 3:
                h2 = M[q + 1][0]
                for sx in (1, -1):
                    for a0, a1 in ((-hx + 1, -2), (2, hx - 1)):
                        x0, x1 = sorted((sx * (hx - 0.6), sx * (hx - 1.9))); z0, z1 = a0, a1
                        with part('p'): box('planter', (x0, y1, z0), (x1, y1 + 0.75, z1)); box('soil', (x0 + 0.1, y1 + 0.70, z0 + 0.1), (x1 - 0.1, y1 + 0.71, z1 - 0.1))
    # lamps on the terraces and at the foot, close to the wall: the piers stand in light from below
    for q in range(4):
        h2 = M[q][0]; y = 0.35 if q == 0 else Y(M[q][2]) + 1.3
        for u in ((-0.62, 0.0, 0.62) if q == 0 else (-0.45, 0.45)):
            for o in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                e = h2 + 2.5; x, z = o[0] * e + o[1] * u * h2, o[1] * e + o[0] * u * h2
                up_light((x, y, z), (-o[0] * 0.075, 1.0, -o[1] * 0.075), 2.2, 16, 34, 62 if q else 48)
    # the lantern: a glowing room behind tall stone fingers, a stepped cap, a needle
    y0 = Y(45); h = 6.8; H = 15.0
    E = [(h, h), (h, -h), (-h, -h), (-h, h)]
    for i in range(4):
        a, b = E[i], E[(i + 1) % 4]
        quad('lantern', at3(a, y0), at3(b, y0), at3(b, y0 + H), at3(a, y0 + H))
    nf = 7 if K.LOD == 0 else 5
    for i in range(nf):
        x = -h + 2 * h * i / (nf - 1); pw = 0.95 if K.LOD == 0 else 1.2
        for s in (1, -1):
            box('stone_lit', (x - pw / 2, y0, s * h), (x + pw / 2, y0 + H, s * (h + 0.9)), skip='yY')
            box('stone_lit', (s * h, y0, x - pw / 2), (s * (h + 0.9), y0 + H, x + pw / 2), skip='yY')
    y = y0 + H
    for a, d in ((h + 1.3, 1.1), (h - 0.6, 1.5), (h - 2.4, 1.5), (h - 4.1, 1.7)):
        box('stone_lit', (-a, y, -a), (a, y + d, a)); y += d
    cyl('metal_b', (0, y, 0), (0, y + 3.0, 0), 1.3, 12 if K.LOD == 0 else 6, 0.7); mast(0, 0, y + 3.0, y + 19.0, 0.45)
    # the foot: a tall ground floor of stone piers
    hx = 23.0; E = [(hx, hx), (hx, -hx), (-hx, -hx), (-hx, hx)]
    nb = 8; w = 2 * hx / nb
    for i in range(nb + 1):
        x = -hx + i * w
        for s in (1, -1):
            a = 1.5 if i in (0, nb) else 0.9
            box('stone', (x - a, 0, s * hx - a * 0.6), (x + a, base, s * hx + a * 0.75), skip='yY'); box('stone', (s * hx - a * 0.6, 0, x - a), (s * hx + a * 0.75, base, x + a), skip='yY')
            if K.LOD == 0:
                solid((x - a, 0, s * hx - a * 0.6), (x + a, base, s * hx + a * 0.75)); solid((s * hx - a * 0.6, 0, x - a), (s * hx + a * 0.75, base, x + a))
                box('floor_d', (x - a - 0.12, 0, s * hx - a * 0.6 - 0.1), (x + a + 0.12, 0.55, s * hx + a * 0.75 + 0.12), skip='y'); box('floor_d', (s * hx - a * 0.6 - 0.1, 0, x - a - 0.12), (s * hx + a * 0.75 + 0.12, 0.55, x + a + 0.12), skip='y')
    band('stone', E, base - 1.0, base + 0.25, 1.15, -0.6)
    lid('soffit', E, base - 0.3, up=False)
    lobby(offset(E, -2.4), base - 0.4, (9.5, 9.5), door_sides=(0.125, 0.625), seed=4)


# ------------------------------------------------------------------------------------------------ 4: THE WAVES, 112 m
def waves():
    """Flats behind white balconies whose edge runs in waves, each storey a little further on than the one under it."""
    base, fl, n = 8.0, 3.5, 28
    top = base + fl * n                                   # 106
    hx, hz, r = 27.0, 10.5, 9.5
    S = rounded(hx, hz, r, 6 if K.LOD == 0 else 3)
    body = resample(S, 88 if K.LOD == 0 else 28 if K.LOD == 1 else 14)
    wall_uv('flats', body, base, top, 2.2, 0, n, smooth=True)
    m = 96 if K.LOD == 0 else 36
    if K.LOD < 2:
        R = resample(S, m); N = [nrm(R, i) for i in range(m)]
        def edge(k, i, extra=0.0):
            a = TAU * i / m
            d = 1.75 + 0.95 * math.sin(4 * a + 0.38 * k) + 0.35 * math.sin(7 * a - 0.21 * k) + extra
            return (R[i][0] + N[i][0] * d, R[i][1] + N[i][2] * d)
        for k in range(0, n + 1):
            y = base + fl * k
            Q = [edge(k, i) for i in range(m)]
            for i in range(m):
                j = (i + 1) % m
                quad('white', at3(Q[i], y - 0.30), at3(Q[j], y - 0.30), at3(Q[j], y + 0.04), at3(Q[i], y + 0.04))
                poly('terrace', [at3(R[i], y + 0.02), at3(Q[i], y + 0.04), at3(Q[j], y + 0.04), at3(R[j], y + 0.02)], (0, 1, 0))
                poly('white_u', [at3(R[i], y - 0.30), at3(Q[i], y - 0.30), at3(Q[j], y - 0.30), at3(R[j], y - 0.30)], (0, -1, 0))
            if K.LOD or k == n: continue
            # the balustrade: glass, seen close by, and its rail
            B = [edge(k, i, -0.10) for i in range(m)]
            for i in range(m):
                j = (i + 1) % m
                with part('p'): quad('rail_glass', at3(B[i], y + 0.10), at3(B[j], y + 0.10), at3(B[j], y + 1.02), at3(B[i], y + 1.02))
                beam('metal_l', at3(B[i], y + 1.05), at3(B[j], y + 1.05), N[i], 0.05, 0.05, fine=True)
            # a wall between two flats, here and there a planter
            for q in range(10):
                i = (q * m // 10 + 3) % m
                a, b = at3(R[i], y), at3(edge(k, i, -0.35), y); o = norm((-(b[2] - a[2]), 0, b[0] - a[0]))
                e = mul(o, 0.09)
                poly('white', [add(sub(a, e), (0, 0, 0)), add(sub(b, e), (0, 0, 0)), add(sub(b, e), (0, fl - 0.3, 0)), add(sub(a, e), (0, fl - 0.3, 0))], mul(o, -1), True)
                poly('white', [add(a, e), add(b, e), add(add(b, e), (0, fl - 0.3, 0)), add(add(a, e), (0, fl - 0.3, 0))], o, True)
                poly('white', [sub(b, e), add(b, e), add(add(b, e), (0, fl - 0.3, 0)), add(sub(b, e), (0, fl - 0.3, 0))], sub(b, a), True)
            for q in range(6):
                i = (q * m // 6 + 5 * k) % m; j = (i + 2) % m
                a, b = edge(k, i, -0.32), edge(k, j, -0.32)
                o = N[(i + 1) % m]
                with part('p'):
                    beam('planter', at3(a, y + 0.30), at3(b, y + 0.30), mul(o, -1), 0.52, 0.42)
                c = mid(a, b); c = (c[0] - o[0] * 0.21, c[1] - o[2] * 0.21)
                leaves(c, y + 0.52, k * 7 + q)
    lid('roof', body, top + 0.06)
    if K.LOD < 2: plant_room(9.0, 4.0, top + 0.05, 3.4)
    roof_kit(body, top + 0.06, (9.0, 4.0), 5)
    # the foot: slim round columns under the first deck, shops' glass behind
    C = resample(offset(S, 0.6), 22)
    for p in C:
        cyl('column', (p[0], 0, p[1]), (p[0], base - 0.3, p[1]), 0.34, 12 if K.LOD == 0 else 4, caps=False)
        if K.LOD == 0: solid((p[0] - 0.35, 0, p[1] - 0.35), (p[0] + 0.35, 4, p[1] + 0.35))
    lid('soffit', S, base - 0.3, up=False)
    lobby(offset(resample(S, 24), -2.2), base - 0.5, (10.0, 3.2), door_sides=(0.0, 0.5), seed=5)
    if K.LOD == 0:
        solid((-hx, base, -hz), (hx, top, hz))
        for x, z, c in ((14, 15.5, (0.55, 0.22, 1.40)), (-14, 15.5, (0.10, 0.75, 1.30)), (14, -15.5, (0.10, 0.75, 1.30)), (-14, -15.5, (0.55, 0.22, 1.40))):      # (its white balconies in coloured light)
            K.P.col.append('lightin %.2f 0.60 %.2f 1.60 spot %.3f %.3f %.3f 20 48 night reach 80 colour %g %g %g glow' % (x, z, *norm((0.0, 1.0, -z * 0.006)), *c))

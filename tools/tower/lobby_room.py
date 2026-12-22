"""The Vibe Tower lobby's finishes and furniture (2026-12-22), called by build_lobby() in lobby.py.

These parts stand a few millimetres to a few centimetres in front of the plain shell in tower.mesh (podium(), make_tower.py)
and are drawn while the lobby's own file is in; the shell is what one sees from afar.
Blender axes: X east, Y north, Z up. The colliders of the shell stay as they are; only new furniture adds some.
"""
LOB_Z = FL + 0.009      # the laid floor's surface: over the shell's floor and its inlays, under the compass rose
LOB_CEIL = 10.5         # the coffers' beams


def lob_face(g, pts, n, uv=None):
    """A flat polygon facing n, whichever way round its points are given; uv: a function of a point, or metres."""
    P = [Vector(p) for p in pts]; n = Vector(n)
    if (P[1] - P[0]).cross(P[2] - P[0]).dot(n) < 0: P.reverse()
    f = uv if uv else (lambda p: planar_uv(p, n))
    for k in range(1, len(P) - 1):
        G.setdefault(g, []).extend([(q, n, f(q)) for q in (P[0], P[k], P[k + 1])])


def lob_slab(g, o, e1, e2, w, h, n, rng, size=2.6, flip=False):
    """One stone slab w x h from corner o: its own cut of the quarry picture, so that no two are alike."""
    o, e1, e2 = Vector(o), Vector(e1), Vector(e2); a, b = rng.random(), rng.random(); s = -1.0 if flip else 1.0; turn = rng.random() < .5 and not flip
    def uv(p):
        u, v = (p - o).dot(e1) / size, -(p - o).dot(e2) / size
        return (a + v, b + u) if turn else (a + s * u, b + v)
    lob_face(g, (o, o + e1 * w, o + e1 * w + e2 * h, o + e2 * h), n, uv)


def lob_grid(g, x0, y0, x1, y1, rng, size=1.2):
    nx, ny = max(1, round((x1 - x0) / size)), max(1, round((y1 - y0) / size)); dx, dy = (x1 - x0) / nx, (y1 - y0) / ny
    for i in range(nx):
        for j in range(ny):
            lob_slab(g, (x0 + i * dx, y0 + j * dy, LOB_Z), (1, 0, 0), (0, 1, 0), dx, dy, (0, 0, 1), rng)
    w = .0018                                           # the joints: grout, seen close by only
    for i in range(nx + 1):
        x = x0 + i * dx; lob_face('lob.g_lob_grout@14', ((x - w, y0, LOB_Z + .0006), (x + w, y0, LOB_Z + .0006), (x + w, y1, LOB_Z + .0006), (x - w, y1, LOB_Z + .0006)), (0, 0, 1))
    for j in range(ny + 1):
        y = y0 + j * dy; lob_face('lob.g_lob_grout@14', ((x0, y - w, LOB_Z + .0006), (x1, y - w, LOB_Z + .0006), (x1, y + w, LOB_Z + .0006), (x0, y + w, LOB_Z + .0006)), (0, 0, 1))


def lob_band(x0, y0, x1, y1, rng):
    """A dark green border strip with a brass line down each long side."""
    along = x1 - x0 > y1 - y0; L = x1 - x0 if along else y1 - y0; n = max(1, round(L / 1.9)); d = L / n
    for k in range(n):
        if along: lob_slab('lob.g_lob_verde', (x0 + k * d, y0, LOB_Z), (1, 0, 0), (0, 1, 0), d, y1 - y0, (0, 0, 1), rng, 2.0)
        else: lob_slab('lob.g_lob_verde', (x0, y0 + k * d, LOB_Z), (1, 0, 0), (0, 1, 0), x1 - x0, d, (0, 0, 1), rng, 2.0)
    z, w = LOB_Z + .001, .014
    for a in ((y0, y1 - w) if along else (x0, x1 - w)):
        r = (x0, a, x1, a + w) if along else (a, y0, a + w, y1)
        lob_face('lob.g_lob_gold', ((r[0], r[1], z), (r[2], r[1], z), (r[2], r[3], z), (r[0], r[3], z)), (0, 0, 1))


def lob_floor(rng):
    m = 'lob.g_lob_marble'; s, n = LY0 + .3, LY1 - .3; e = LX1 - .3
    lob_grid(m, CORE + .02, s, -58.0, n, rng)
    lob_band(-58.0, s, -57.5, n, rng)
    lob_grid(m, -57.5, s, e, -20.0, rng)
    lob_band(-57.5, -20.0, -32.0, -19.5, rng)
    lob_grid(m, -32.0, -20.0, e, 5.8, rng)
    lob_band(-32.5, -19.5, -32.0, 5.8, rng)
    lob_band(-54.0, 5.3, -32.5, 5.8, rng)
    lob_grid(m, -57.5, -19.5, -32.5, -.25, rng)
    lob_band(-57.5, -.25, -32.5, .25, rng)
    lob_grid(m, -57.5, .25, -32.5, 5.3, rng)
    lob_grid(m, -57.5, 5.3, -54.0, n, rng)


def lob_coffer(x0, y0, x1, y1):
    """One coffer: the beams' undersides, two steps, a lit cove line and the raised panel."""
    pl, z = 'lob.g_lob_plaster', LOB_CEIL
    def ring(g, a, b, h):                                # the flat strip between two insets, facing down
        X, Y, U, V = x0 + a, y0 + a, x1 - a, y1 - a; p, q, r, s = x0 + b, y0 + b, x1 - b, y1 - b
        for c in (((X, Y), (U, Y), (r, q), (p, q)), ((U, Y), (U, V), (r, s), (r, q)), ((U, V), (X, V), (p, s), (r, s)), ((X, V), (X, Y), (p, q), (p, s))):
            lob_face(g, [(i, j, h) for i, j in c], (0, 0, -1))
    def rise(g, a, lo, hi):                              # the upright round an inset, facing in
        X, Y, U, V = x0 + a, y0 + a, x1 - a, y1 - a
        for (c, d, nn) in (((X, Y), (U, Y), (0, 1, 0)), ((U, Y), (U, V), (-1, 0, 0)), ((U, V), (X, V), (0, -1, 0)), ((X, V), (X, Y), (1, 0, 0))):
            lob_face(g, ((*c, lo), (*d, lo), (*d, hi), (*c, hi)), nn)
    ring(pl, 0, .29, z); ring('lob.g_lob_gold', .29, .32, z - .002); rise(pl, .32, z - .002, z + .2)
    ring(pl, .32, .50, z + .2); rise(pl, .50, z + .2, z + .27)
    ring(pl, .50, .62, z + .27); rise('lob.g_lob_cove', .62, z + .29, z + .34); rise(pl, .62, z + .27, z + .29); rise(pl, .62, z + .34, z + .53)
    ring('lob.g_lob_plaster2', .62, .5 * min(x1 - x0, y1 - y0), z + .53) if abs((x1 - x0) - (y1 - y0)) < .01 else lob_face('lob.g_lob_plaster2', ((x0 + .62, y0 + .62, z + .53), (x1 - .62, y0 + .62, z + .53), (x1 - .62, y1 - .62, z + .53), (x0 + .62, y1 - .62, z + .53)), (0, 0, -1))


def lob_downlight(x, y, z=LOB_CEIL):
    cyl('lob.g_lob_gold', (x, y, z - .022), (x, y, z), .105, 24)
    cyl('lob.g_lob_lens', (x, y, z - .024), (x, y, z - .021), .075, 20)


def lob_ceiling():
    xs, ys = [-59.3, -56, -51, -46, -41, -36, -31], [-21, -16, -11, -5.5, 0, 5.7]
    pl, z, top = 'lob.g_lob_plaster', LOB_CEIL, CEIL
    for a, b in zip(xs, xs[1:]):
        for c, d in zip(ys, ys[1:]): lob_coffer(a, c, b, d)
    ay = [5.7, 11.35, 17.0, 22.6]
    for c, d in zip(ay, ay[1:]): lob_coffer(-59.3, c, -54.65, d)
    # the plain border by the glass, and the outer faces
    for (a, c, b, d) in ((-59.3, -22.6, -29.4, -21), (-31, -21, -29.4, 5.7)): lob_face(pl, ((a, c, z), (b, c, z), (b, d, z), (a, d, z)), (0, 0, -1))
    for p, q, n in (((-59.3, -22.6), (-59.3, 22.6), (-1, 0, 0)), ((-59.3, -22.6), (-29.4, -22.6), (0, -1, 0)), ((-29.4, -22.6), (-29.4, 5.7), (1, 0, 0)),
                    ((-54.65, 5.7), (-29.4, 5.7), (0, 1, 0)), ((-54.65, 5.7), (-54.65, 22.6), (1, 0, 0))):
        lob_face(pl, ((*p, z), (*q, z), (*q, top), (*p, top)), n)
    # the slot along the core's wall: a line of light grazing the panels
    lob_face('lob.g_lob_cove', ((-59.62, -22.6, top - .02), (-59.4, -22.6, top - .02), (-59.4, 22.6, top - .02), (-59.62, 22.6, top - .02)), (0, 0, -1))
    for x in xs[1:-1]:
        for y in ys[:-1]:
            if not (x == -41 and y == 0): lob_downlight(x, y)
    # a plaster rose where the great ring hangs
    for r, h in ((.62, .03), (.47, .06), (.3, .1)): cyl(pl, (-41, 0, z - h), (-41, 0, z), r, 48)
    cyl('lob.g_lob_gold', (-41, 0, z - .13), (-41, 0, z - .1), .12, 24)


def lob_walls(rng):
    """The core's face: ivory slabs to 4.36 m, a brass line, walnut over it - flat matched leaves between fluted fields."""
    x = CORE + .03; g = 'lob.g_lob_marble'
    def stone(y0, y1, z0, z1, mat=g):
        n = max(1, round((y1 - y0) / 1.25)); d = (y1 - y0) / n
        for k in range(n): lob_slab(mat, (x, y0 + k * d, z0), (0, 1, 0), (0, 0, 1), d, z1 - z0, (1, 0, 0), rng, 2.9, flip=bool(k % 2))
        for k in range(1, n): lob_face('lob.g_lob_grout@14', ((x + .0008, y0 + k * d - .002, z0), (x + .0008, y0 + k * d + .002, z0), (x + .0008, y0 + k * d + .002, z1), (x + .0008, y0 + k * d - .002, z1)), (1, 0, 0))
    edge = [LY0 + .3]
    for y in LIFT_Y: edge += [y - .12, y + 2.32]
    edge.append(LY1 - .3)
    for a, b in zip(edge[::2], edge[1::2]):
        for c, d in (((a, -6.07), (6.07, b)) if a < 0 < b else ((a, b),)):
            stone(c, d, FL, 2.6); stone(c, d, 2.6, 4.36)
            box('lob.g_lob_verde2', (CORE, c, FL), (x + .012, d, FL + .16)); box('lob.g_lob_gold', (CORE, c, FL + .16), (x + .016, d, FL + .172))
            box('lob.g_lob_gold', (CORE, c, 2.594), (x + .003, d, 2.606))
    for y in LIFT_Y: stone(y - .12, y + 2.32, FL + 2.55, 4.36)
    stone(-6.07, 6.07, FL, 1.04, 'lob.g_lob_verde')
    for s in (-1, 1): box('lob.g_lob_gold', (CORE, min(s * 6.066, s * 22.7), 4.36), (x + .03, max(s * 6.066, s * 22.7), 4.42))
    def leaf(y0, y1):                                    # two sheets of one log, opened like a book
        m = .5 * (y0 + y1)
        for a, b, s in ((y0, m, -1), (m, y1, 1)):
            for z0, z1 in ((4.42, 7.72), (7.76, 11.1)):
                lob_face('lob.g_lob_walnut', ((x, a, z0), (x, b, z0), (x, b, z1), (x, a, z1)), (1, 0, 0), lambda p, s=s: (.5 + s * (p.y - m) / 1.9, -p.z / 3.4))
        lob_face('lob.g_lob_gold', ((x + .002, y0, 7.72), (x + .002, y1, 7.72), (x + .002, y1, 7.76), (x + .002, y0, 7.76)), (1, 0, 0))
    def flutes(y0, y1):
        n = max(1, round((y1 - y0) / .13)); d = (y1 - y0) / n; r = d * .47
        for k in range(n):
            c = y0 + (k + .5) * d; seg = 6; off = rng.random()
            ring = [(math.sin(math.pi * (j / seg - .5)), math.cos(math.pi * (j / seg - .5))) for j in range(seg + 1)]
            for (s0, c0), (s1, c1) in zip(ring, ring[1:]):
                P = [Vector((x + r * c0, c + r * s0, 4.42)), Vector((x + r * c1, c + r * s1, 4.42)), Vector((x + r * c1, c + r * s1, 11.1)), Vector((x + r * c0, c + r * s0, 11.1))]
                N = [Vector((c0, s0, 0)), Vector((c1, s1, 0)), Vector((c1, s1, 0)), Vector((c0, s0, 0))]
                U = [(off + s0 * .05, -P[0].z / 2.4), (off + s1 * .05, -P[1].z / 2.4), (off + s1 * .05, -P[2].z / 2.4), (off + s0 * .05, -P[3].z / 2.4)]
                for t in ((0, 1, 2), (0, 2, 3)): G.setdefault('lob.g_lob_walnut', []).extend([(P[i], N[i], U[i]) for i in t])
        box('lob.g_black', (CORE + .002, y0, 4.42), (x - .001, y1, 11.1))
    for y in LIFT_Y:
        a, b = y - .7, y + 2.9; flutes(a, a + .92); leaf(a + .94, b - .94); flutes(b - .92, b)
        for v in (a + .93, b - .93): box('lob.g_lob_gold', (CORE, v - .01, 4.42), (x + .035, v + .01, 11.1))
    leaf(-22.7, -20.45); leaf(-20.45, -18.2); flutes(-7.4, -6.07); flutes(6.07, 9.6); leaf(20.4, 22.7)


def lob_columns(rng, light):
    for cx in (TX + 6.0, TX + 16.0):
        cy, r = -11.0, .725
        for n, e in (((1, 0, 0), (0, 1, 0)), ((-1, 0, 0), (0, -1, 0)), ((0, 1, 0), (-1, 0, 0)), ((0, -1, 0), (1, 0, 0))):
            n, e = Vector(n), Vector(e); z = FL + .3
            for k in range(4):
                h = (9.72 - z) / 4 if k == 0 else h
                lob_slab('lob.g_lob_verde', Vector((cx, cy, z + k * h)) + n * r - e * r, e, (0, 0, 1), 2 * r, h, n, rng, 2.6, flip=bool(k % 2))
                if k: lob_face('lob.g_lob_gold', [Vector((cx, cy, z + k * h + dz)) + n * (r + .001) + e * (s * r) for s, dz in ((-1, -.006), (1, -.006), (1, .006), (-1, .006))], n)
        for sx in (-1, 1):
            for sy in (-1, 1):
                a, b = cx + sx * r, cy + sy * r; box('lob.g_lob_gold', (a - .016, b - .016, FL + .3), (a + .016, b + .016, 9.72))
        for h0, h1, w, g in ((FL, FL + .15, .86, 'verde2'), (FL + .15, FL + .175, .84, 'gold'), (FL + .175, FL + .27, .80, 'verde2'), (FL + .27, FL + .315, .775, 'gold'),
                             (9.72, 9.8, .77, 'gold'), (9.8, 10.06, .75, 'verde2'), (10.06, 10.12, .81, 'gold'), (10.12, 10.3, .87, 'plaster'), (10.3, 10.5, .98, 'plaster')):
            box('lob.g_lob_' + g, (cx - w, cy - w, h0), (cx + w, cy + w, h1))
        # a wall lamp on the north and the south face: a bronze plate, a ribbed opal tube between brass caps
        for s in (-1, 1):
            y = cy + s * (r + .001); q = y + s * .075
            box('lob.g_t_frame', (cx - .13, min(y, y + s * .03), 1.55), (cx + .13, max(y, y + s * .03), 3.1))
            cyl('lob.g_lob_opal', (cx, q, 1.72), (cx, q, 2.93), .046, 20)
            for zz in (1.68, 2.3, 2.93): cyl('lob.g_lob_gold', (cx, q, zz), (cx, q, zz + .04), .056, 20)
            if s > 0: light(cx, y + s * .3, 2.37, .33, 32, 63, (0, s, -.28), wash=True)
            if s > 0: light(cx, y + s * .5, 8.9, .9, 40, 72, (0, s * .35, 1), wash=True)


def lob_desk(rng):
    x0 = CORE + 3.2; x = x0 + 1.02; z0, z1 = FL + .10, 1.10
    for k in range(8): lob_slab('lob.g_lob_verde', (x, -5.02 + k * 1.255, z0), (0, 1, 0), (0, 0, 1), 1.255, z1 - z0, (1, 0, 0), rng, 2.2, flip=bool(k % 2))
    for k in range(9): box('lob.g_lob_gold', (x - .01, -5.02 + k * 1.255 - .008, z0), (x + .008, -5.02 + k * 1.255 + .008, z1))
    for s in (-1, 1): lob_slab('lob.g_lob_verde', (x0 - .02, s * 5.02, z0), (1, 0, 0), (0, 0, 1), 1.04, z1 - z0, (0, s, 0), rng, 2.2)
    for z in (z0, z1 - .05): box('lob.g_lob_gold', (x - .01, -5.02, z), (x + .012, 5.02, z + .018))
    # the counter: a thick ivory slab with a soft edge, in three lengths
    for a, b in ((-5.16, -1.7), (-1.698, 1.698), (1.7, 5.16)): rbox('lob.g_t_marble', (x0 - .09, a, 1.10), (x0 + 1.17, b, 1.173), .014)
    # the clerks' side: drawers under the counter
    for k in range(10):
        a = -4.95 + k * .99; box('lob.g_walnut', (x0 - .022, a + .012, .36), (x0 - .002, a + .978, 1.06)); cyl('lob.g_lob_gold@25', (x0 - .045, a + .35, .92), (x0 - .045, a + .64, .92), .008, 8)


def lob_pillow(g, c, w, h, t, yaw=0.0, lean=0.0):
    """A stuffed cushion standing on its edge: pinched corners, a full belly, a piped seam. yaw: the way it faces."""
    N = 10; cu, su, cl, sl = math.cos(yaw), math.sin(yaw), math.cos(lean), math.sin(lean)
    def W(a, b, d): b2, d2 = b * cl - d * sl, b * sl + d * cl; return Vector((c[0] + d2 * cu - a * su, c[1] + d2 * su + a * cu, c[2] + b2))
    def P(i, j, s):
        u, v = 2 * i / N - 1, 2 * j / N - 1; k = (max(0, 1 - u * u) * max(0, 1 - v * v)) ** .42
        return W(.5 * w * u * (1 - .10 * v * v * (1 - u * u) - .02), .5 * h * v * (1 - .10 * u * u * 0 - .08 * (1 - v * v) * 0 - .02), s * .5 * t * k)
    for s in (-1, 1):
        def nn(i, j):
            i0, i1, j0, j1 = max(i - 1, 0), min(i + 1, N), max(j - 1, 0), min(j + 1, N)
            q = (P(i1, j, s) - P(i0, j, s)).cross(P(i, j1, s) - P(i, j0, s)); f = W(0, 0, s) - W(0, 0, 0)
            return (q if q.dot(f) > 0 else -q).normalized() if q.length > 1e-9 else f.normalized()
        for i in range(N):
            for j in range(N):
                ij = ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))
                for t3 in ((0, 1, 2), (0, 2, 3)):
                    I = [ij[k] for k in t3]; p = [P(*k, s) for k in I]; n = [nn(*k) for k in I]
                    if (p[1] - p[0]).cross(p[2] - p[0]).dot(n[0] + n[1] + n[2]) < 0: p[1], p[2] = p[2], p[1]; n[1], n[2] = n[2], n[1]; I[1], I[2] = I[2], I[1]
                    G.setdefault(g, []).extend([(p[k], n[k], (I[k][0] * w / N, I[k][1] * h / N)) for k in range(3)])


def lob_cushion(g, x, y, z, hx, hy, h):
    sculpt(g, [(z + h * k, rrect(hx * f, hy * f, .07)) for k, f in ((0, .90), (.12, .985), (.5, 1.0), (.84, .985), (1.0, .88), (1.04, .5))], at=(x, y), level=2)


def lob_arc(g, cx, cy, a0, a1, r, t, z0, height, n=26):
    """A curved, rounded back (a tub chair): thickness t inside radius r; height(k 0..1) its top."""
    M = 14
    def sec(k):
        a = a0 + (a1 - a0) * k; z1 = height(k); out = []
        for j in range(M):                               # a rounded rectangle's outline
            b = TAU * j / M; c, s = math.cos(b), math.sin(b); e = .38
            out.append(Vector((cx + (r - t * .5 + .5 * t * math.copysign(abs(c) ** e, c)) * math.cos(a), cy + (r - t * .5 + .5 * t * math.copysign(abs(c) ** e, c)) * math.sin(a), .5 * (z0 + z1) + .5 * (z1 - z0) * math.copysign(abs(s) ** e, s))))
        return out
    S = [sec(k / n) for k in range(n + 1)]; C = [sum(s, Vector()) / M for s in S]
    def nn(i, j):
        d = (S[min(i + 1, n)][j] - S[max(i - 1, 0)][j]).cross(S[i][(j + 1) % M] - S[i][j - 1]); return (d if d.dot(S[i][j] - C[i]) > 0 else -d).normalized()
    for i in range(n):
        for j in range(M):
            q = [(i, j), (i + 1, j), (i + 1, (j + 1) % M), (i, (j + 1) % M)]
            for t3 in ((0, 1, 2), (0, 2, 3)):
                I = [q[k] for k in t3]; p = [S[a][b] for a, b in I]; m = [nn(a, b) for a, b in I]
                if (p[1] - p[0]).cross(p[2] - p[0]).dot(m[0] + m[1] + m[2]) < 0: p[1], p[2] = p[2], p[1]; m[1], m[2] = m[2], m[1]
                G.setdefault(g, []).extend([(p[k], m[k], (math.atan2(p[k].y - cy, p[k].x - cx) * r, p[k].z)) for k in range(3)])
    for i, d in ((0, -1), (n, 1)):
        a = a0 if i == 0 else a1; lob_face(g, S[i], (-math.sin(a) * d * math.copysign(1, a1 - a0), math.cos(a) * d * math.copysign(1, a1 - a0), 0))


def lob_tub(x, y, face, g='lob.g_lob_boucle'):
    """A tub armchair: a brass swivel foot, a round seat cushion, a back that falls away into the arms."""
    cyl('lob.g_lob_gold', (x, y, LOB_Z), (x, y, LOB_Z + .022), .27, 32); cyl('lob.g_lob_gold', (x, y, LOB_Z), (x, y, FL + .17), .05, 14)
    sculpt(g, [(FL + .16, circ(.33, 12)), (FL + .19, circ(.39, 12)), (FL + .30, circ(.40, 12)), (FL + .33, circ(.36, 12))], at=(x, y), level=1)
    sculpt(g, [(FL + .31, circ(.29, 12)), (FL + .335, circ(.335, 12)), (FL + .42, circ(.34, 12)), (FL + .47, circ(.27, 12)), (FL + .475, circ(.12, 12))], at=(x, y), level=2)
    lob_arc(g, x, y, face + math.pi - 2.05, face + math.pi + 2.05, .45, .115, FL + .17, lambda k: FL + .60 + .21 * math.sin(math.pi * k) ** 1.4)
    c, s = math.cos(face), math.sin(face); lob_pillow('lob.g_lob_silk', (x - c * .19, y - s * .19, FL + .63), .40, .30, .13, face, -.22)
    collide((x - .42, y - .42, FL), (x + .42, y + .42, FL + .7))


def lob_sofa(x, y, s, velvet='lob.g_lob_silk'):
    """Three seats, its back at x + s: it stands round the shell's plain block (colliders there), 3 m long."""
    def r(g, u0, v0, z0, u1, v1, z1, k): rbox(g, (min(x + s * u0, x + s * u1), y + v0, FL + z0), (max(x + s * u0, x + s * u1), y + v1, FL + z1), k)
    r('lob.g_walnut', -.53, -1.56, .10, .54, 1.56, .16, .008)
    r(velvet, -.52, -1.55, .155, .54, 1.55, .455, .03)
    r(velvet, .27, -1.55, .40, .56, 1.55, .915, .075)
    for a, b in ((-1.60, -1.30), (1.30, 1.60)): r(velvet, -.55, a, .15, .56, b, .70, .07)
    for j in (-1, 0, 1):
        lob_cushion(velvet, x - s * .13, y + j * .865, FL + .445, .41, .428, .165)
        lob_pillow(velvet, (x + s * .20, y + j * .865, FL + .815), .84, .46, .24, math.pi if s > 0 else 0, -.16)
    for j, g, w in ((-1.08, 'lob.g_lob_boucle', .46), (1.10, 'lob.g_a_cushion', .44), (.80, 'lob.g_lob_boucle', .38)):
        lob_pillow(g, (x + s * (.02 if j != .80 else -.07), y + j, FL + .80), w, w, .17, (math.pi if s > 0 else 0) + (.25 if j < 0 else -.2), -.3)
    for v in (-1.45, 1.45):
        for u in (-.45, .46): cyl('lob.g_lob_gold', (x + s * u, y + v, LOB_Z), (x + s * u, y + v, FL + .11), .018, 12, r1=.027)


def lob_round_table(x, y, r, h):
    cyl('lob.g_lob_gold', (x, y, LOB_Z), (x, y, LOB_Z + .018), r * .62, 32); cyl('lob.g_lob_gold', (x, y, LOB_Z), (x, y, FL + h - .03), .022, 14)
    cyl('lob.g_lob_gold', (x, y, FL + h - .036), (x, y, FL + h - .024), r + .006, 48); cyl('lob.g_lob_verde2', (x, y, FL + h - .026), (x, y, FL + h), r, 48)
    collide((x - r * .75, y - r * .75, FL), (x + r * .75, y + r * .75, FL + h))


def lob_lounge(light):
    x, y = TX + 13.0, -13.5
    # the rug: a photographed weave (the picture's upper half), 14 mm thick, with a bound edge
    X, Y, z = 4.35, 3.32, FL + .024
    lob_face('lob.g_lob_rug', ((x - X, y - Y, z), (x + X, y - Y, z), (x + X, y + Y, z), (x - X, y + Y, z)), (0, 0, 1), lambda p: (.004 + .992 * (p.x - x + X) / (2 * X), .004 + .490 * (y + Y - p.y) / (2 * Y)))
    for a, b, c, d, n in ((-X, -Y, X, -Y, (0, -1, 0)), (X, -Y, X, Y, (1, 0, 0)), (X, Y, -X, Y, (0, 1, 0)), (-X, Y, -X, -Y, (-1, 0, 0))):
        lob_face('lob.g_lob_silk', ((x + a, y + b, FL), (x + c, y + d, FL), (x + c, y + d, z), (x + a, y + b, z)), n)
    for s in (-1, 1): lob_sofa(x + s * 2.6, y, s)
    for s in (-1, 1): lob_tub(x + s * .78, y - 2.35, math.pi / 2 + s * .22)
    lob_round_table(x, y - 2.5, .24, .52)
    for s in (-1, 1): lob_round_table(x + s * 2.62, y + 1.98, .27, .55)
    # the low table: a thick verde slab on the shell's legs, a brass shelf line under it
    rbox('lob.g_lob_verde2', (x - .84, y - .54, FL + .295), (x + .84, y + .54, FL + .364), .012); box('lob.g_lob_gold', (x - .82, y - .52, FL + .28), (x + .82, y + .52, FL + .296))
    # small things: cups and saucers, a bowl
    for u, v, h in ((x + .28, y - .40, .364), (x - 2.62, y + 1.94, .55), (x + .03, y - 2.46, .52)):
        cyl('lob.g_a_canvas@30', (u, v, FL + h), (u, v, FL + h + .012), .052, 20, r1=.075); cyl('lob.g_a_canvas@30', (u, v, FL + h + .012), (u, v, FL + h + .072), .026, 20, r1=.042); cyl('lob.g_soil@30', (u, v, FL + h + .068), (u, v, FL + h + .0725), .037, 16)
    light(x, y, 10.3, 2.3, 22, 40)


def lob_art(yc, zc, w, light, flip=False):
    """A painting (the lower half of the lounge's picture) in a gilt frame inside a walnut one, with its own lamp."""
    x, h = CORE + .03, w / 1.336; a, b = .5 * w, .5 * h
    f = lambda p: ((.012 + .976 * ((p.y - yc + a) / w if not flip else (yc + a - p.y) / w)), .507 + .486 * (zc + b - p.z) / h)
    lob_face('lob.g_lob_art', ((x + .05, yc - a, zc - b), (x + .05, yc + a, zc - b), (x + .05, yc + a, zc + b), (x + .05, yc - a, zc + b)), (1, 0, 0), f)
    for g, i, o, d in (('lob_gold', 0, .035, .062), ('walnut', .035, .12, .085)):
        for lo, hi in (((-a - o, -b - o), (a + o, -b - i)), ((-a - o, b + i), (a + o, b + o)), ((-a - o, -b - i), (-a - i, b + i)), ((a + i, -b - i), (a + o, b + i))):
            box('lob.g_' + g, (x, yc + lo[0], zc + lo[1]), (x + d, yc + hi[0], zc + hi[1]))
    t = zc + b + .27
    for s in (-.3, .3): cyl('lob.g_lob_gold', (x, yc + s, t - .1), (x + .26, yc + s, t), .009, 8)
    cyl('lob.g_lob_gold', (x + .27, yc - .5, t), (x + .27, yc + .5, t), .03, 14); cyl('lob.g_lob_opal', (x + .262, yc - .47, t - .018), (x + .262, yc + .47, t - .018), .02, 10)
    light(CORE + 1.7, yc, zc + b + 1.2, .85, 26, 44, (-.72, 0, -1))


def lob_console(yc, vase):
    x0 = CORE + .06
    rbox('lob.g_t_marble', (x0, yc - .85, FL + .80), (x0 + .42, yc + .85, FL + .84), .01); box('lob.g_walnut', (x0 + .01, yc - .82, FL + .68), (x0 + .40, yc + .82, FL + .80))
    for s in (-1, 1):
        for u in (.04, .37): box('lob.g_lob_gold', (x0 + u - .013, yc + s * .78 - .013, FL), (x0 + u + .013, yc + s * .78 + .013, FL + .68))
        box('lob.g_lob_gold', (x0 + .04, yc + s * .78 - .01, FL + .12), (x0 + .37, yc + s * .78 + .01, FL + .14))
    box('lob.g_lob_verde2', (x0 + .03, yc - .79, FL + .14), (x0 + .38, yc + .79, FL + .16))
    collide((CORE, yc - .85, FL), (x0 + .42, yc + .85, FL + .84)); vase(x0 + .21, yc, FL + .84)


def lob_piano(x, y, light):
    """A concert grand, 1.5 m wide and 2.1 m long, its tail to the west wall, its lid up toward the room (north)."""
    B, Gd = 'lob.g_lob_piano', 'lob.g_lob_gold'
    # the case in plan: u along its length from the keys (east) to the tail (west), v from the straight side (south) to the lid's side
    curve = [(0, 0), (0, 1.5), (.42, 1.5), (.62, 1.49), (.80, 1.44), (.98, 1.34), (1.14, 1.2), (1.30, 1.06), (1.48, .96), (1.68, .90), (1.86, .84), (2.0, .72), (2.08, .54), (2.1, .34), (2.07, .14), (1.98, .03), (1.85, 0)]
    W = lambda u, v, z: Vector((x - u, y + v, FL + z))
    def loop(z, k=0.0):
        cu, cv = 1.0, .6; return [W(cu + (u - cu) * (1 - k), cv + (v - cv) * (1 - k), z) for u, v in curve]
    n = len(curve)
    def wall(a, b, out=1):
        c = sum(a, Vector()) / n
        for i in range(n):
            j = (i + 1) % n; e = a[j] - a[i]; nn = Vector((e.y, -e.x, 0)).normalized(); nn = nn if nn.dot(.5 * (a[i] + a[j]) - Vector((c.x, c.y, a[i].z))) * out > 0 else -nn
            lob_face(B, (a[i], a[j], b[j], b[i]), nn)
    def cap(l, up, g=B):
        c = sum(l, Vector()) / n
        for i in range(n): lob_face(g, (c, l[i], l[(i + 1) % n]), (0, 0, up))
    wall(loop(.62), loop(.98)); wall(loop(.86, .05), loop(.98, .05), -1); cap(loop(.62), -1); cap(loop(.88, .05), 1, Gd)
    a, b = loop(.98), loop(.98, .05)
    for i in range(n): j = (i + 1) % n; lob_face(B, (a[i], a[j], b[j], b[i]), (0, 0, 1))
    for k in range(34):                                  # the strings over the gilt frame
        v = .12 + k * .036; lob_face('lob.g_t_frame@16', (W(.35, v, .905), W(.35, v + .006, .905), W(1.9 - .75 * max(0, (k - 8) / 26), v * .55 + .11, .905), W(1.9 - .75 * max(0, (k - 8) / 26), v * .55 + .106, .905)), (0, 0, 1))
    # the lid: hinged on the straight side, 38 degrees up
    ca, sa = math.cos(.66), math.sin(.66)
    def lid(z): return [W(u, v * ca - z * sa, .985 + v * sa + z * ca) for u, v in ((u, v) for u, v in curve if u > .001 or True)]
    lo, hi = lid(0), lid(.022); up = Vector((0, -sa, ca))
    for l, m in ((lo, -up), (hi, up)):
        c = sum(l, Vector()) / n
        for i in range(n): lob_face(B, (c, l[i], l[(i + 1) % n]), m)
    for i in range(n): quad2(B, lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i])
    cyl(B, W(.55, 1.42, .95), W(.55, 1.42 * ca, .985 + 1.42 * sa), .011, 8)
    # the keyboard, its cheeks and slip, the music desk
    box(B, tuple(W(0, 0, .60)), tuple(W(-.26, 1.5, .70))); box(B, tuple(W(0, 0, .70)), tuple(W(-.24, .10, .83))); box(B, tuple(W(0, 1.4, .70)), tuple(W(-.24, 1.5, .83)))
    box('lob.g_a_canvas', tuple(W(-.02, .10, .70)), tuple(W(-.20, 1.4, .735)))
    for k in range(1, 52): v = .10 + k * .025; lob_face('lob.g_black@14', (W(-.02, v - .0008, .7355), W(-.20, v - .0008, .7355), W(-.20, v + .0008, .7355), W(-.02, v + .0008, .7355)), (0, 0, 1))
    for k in range(51):
        if k % 7 not in (1, 4): v = .125 + k * .025; box('lob.g_black@30', tuple(W(-.02, v - .006, .735)), tuple(W(-.125, v + .006, .747)))
    lob_face(B, (W(.30, .35, .99), W(.30, 1.15, .99), W(.37, 1.15, 1.24), W(.37, .35, 1.24)), (1, 0, .28)); lob_face(B, (W(.302, .35, .99), W(.302, 1.15, .99), W(.372, 1.15, 1.24), W(.372, .35, 1.24)), (-1, 0, -.28))
    for v in (.52, .76): lob_face('lob.g_a_canvas@30', (W(.300, v, 1.0), W(.300, v + .22, 1.0), W(.361, v + .22, 1.22), W(.361, v, 1.22)), (1, 0, .28))
    for u, v in ((.12, .14), (.12, 1.36), (1.72, .42)):
        p = W(u, v, 0); sculpt(B, [(FL + .10, circ(.035, 8)), (FL + .14, circ(.045, 8)), (FL + .42, circ(.062, 8)), (FL + .55, circ(.085, 8)), (FL + .63, circ(.09, 8))], at=(p.x, p.y), level=1)
        cyl(Gd, (p.x, p.y - .02, FL + .055), (p.x, p.y + .02, FL + .055), .045, 16); cyl(Gd, (p.x, p.y, FL + .06), (p.x, p.y, FL + .12), .03, 12)
    for v in (.68, .82): cyl(B, W(.22, v, .10), W(.22, v, .62), .012, 8)
    box(B, tuple(W(.15, .62, .07)), tuple(W(.29, .88, .12)))
    for v in (.68, .75, .82): box(Gd, tuple(W(.02, v - .012, .065)), tuple(W(.16, v + .012, .075)))
    # the bench: buttoned leather on black legs
    c = W(-.62, .75, 0); lob_cushion('lob.g_lob_hide', c.x, c.y, FL + .43, .19, .40, .09); rbox(B, (c.x - .18, c.y - .39, FL + .38), (c.x + .18, c.y + .39, FL + .435), .01)
    for sx in (-1, 1):
        for sy in (-1, 1): cyl(B, (c.x + sx * .14, c.y + sy * .34, LOB_Z), (c.x + sx * .15, c.y + sy * .35, FL + .39), .017, 10, r1=.026)
    collide((x - 2.05, y, FL), (x + .26, y + 1.5, FL + 1.0)); collide((c.x - .19, c.y - .4, FL), (c.x + .19, c.y + .4, FL + .5))
    light(x - .9, y + .8, 7.5, 1.4, 16, 30)


def lob_drape(x, y, w, along):
    """A pair-height linen curtain, gathered in soft folds, on a brass rail. along: 'x' or 'y'."""
    n = max(12, int(w / .021)); top, foot = 10.2, FL + .015
    def P(i, z):
        t = i / n; f = t * w / .22 * TAU; k = (z - foot) / (top - foot); a = .095 * (1 - .35 * k) * math.sin(f + .5 * math.sin(f * .31)) + .018 * math.sin(f * .43 + 1.7 * k); s = t * w
        return Vector((x + s, y + a, z)) if along == 'x' else Vector((x + a, y + s, z))
    zs = (foot, 1.6, 4.4, 7.4, top)
    for i in range(n):
        for z0, z1 in zip(zs, zs[1:]):
            q = [(i, z0), (i + 1, z0), (i + 1, z1), (i, z1)]
            def N(i, z): d = P(min(i + 1, n), z) - P(max(i - 1, 0), z); return (Vector((d.y, -d.x, 0)) if along == 'x' else Vector((d.y, -d.x, 0))).normalized()
            for s in (1, -1):
                for t in ((0, 1, 2), (0, 2, 3)):
                    I = [q[k] for k in (t if s > 0 else t[::-1])]; G.setdefault('lob.g_lob_drape', []).extend([(P(*k), N(*k) * s, (k[0] * w / n * 1.6, -k[1])) for k in I])
    e = (w + .2, 0) if along == 'x' else (0, w + .2)
    cyl('lob.g_lob_gold', (x - (.1 if along == 'x' else 0), y - (.1 if along == 'y' else 0), top + .05), (x + e[0] - (.1 if along == 'x' else 0), y + e[1] - (.1 if along == 'y' else 0), top + .05), .022, 12)


def lobby_room(light, vase):
    rng = random.Random(977)
    lob_floor(rng); lob_ceiling(); lob_walls(rng); lob_columns(rng, light); lob_desk(rng); lob_lounge(light)
    lob_art(-20.35, 2.95, 3.3, light); lob_art(21.25, 2.85, 1.9, light, True); lob_console(21.25, vase)
    lob_piano(-54.4, -21.3, light)
    for y in (-5.35, 4.25): lob_drape(-29.66, y, 1.1, 'y')
    lob_drape(-29.66, -12.1, 1.1, 'y')
    for a in (-59.1, -53.0, -43.6, -36.8): lob_drape(a, -22.52, 1.1, 'x')
    for a, b in ((-51, -5.5), (-36, -5.5), (-51, -16)): light(a, b, 10.3, 1.7, 24, 42)
    print('ROOM', {g: len(v) // 3 for g, v in G.items() if g.startswith('lob.')})

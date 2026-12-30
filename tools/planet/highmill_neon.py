# HIGHMILL'S LATER BUILDINGS (make_highmill.py; the frame, the sets: highmill_lib.py): the owner asked for "a bit cyberpunk, futuristic,
# modern artistic". Sculpture first, glass second, and light as a material: lines of coloured light along the edges, whole walls that move
# (texture index -96 .. -99, shaders/media_wall.glsl; `media` below).
import math, random
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, room_light, shelter, nograss, solid, add, sub, mul, norm, cross, dot
from highmill_lib import *


def circle(r, m, turn=0.0): return [(r * math.sin(turn + TAU * i / m), r * math.cos(turn + TAU * i / m)) for i in range(m)]


def media(g, a, b, c, d, number, w, h):
    """A wall of light: a b along its foot (counter-clockwise from the front), c d along its head; w, h its coordinates' reach (metres, or characters and lines)."""
    quv(g, a, b, c, d, 256.0 * number, 256.0 * number + w, 0.0, h)


def screen(g, a, b, y0, y1, number, off=0.55, deep=0.45, scale=1.0, frame=True):
    """One that hangs before a facade: from a to b (x, z; its front to the right of the way), y0 to y1, on a dark box."""
    L = math.dist(a, b); d = ((b[0] - a[0]) / L, (b[1] - a[1]) / L); o = (-d[1], d[0])
    p = lambda s, w, y: (a[0] + d[0] * s + o[0] * w, y, a[1] + d[1] * s + o[1] * w)
    media(g, p(0, off + deep, y0), p(L, off + deep, y0), p(L, off + deep, y1), p(0, off + deep, y1), number, L * scale, (y1 - y0) * scale)
    if not frame: return
    e = 0.35
    for s0, s1, h0, h1 in ((-e, 0, y0 - e, y1 + e), (L, L + e, y0 - e, y1 + e), (0, L, y0 - e, y0), (0, L, y1, y1 + e)):
        q = off + deep + 0.12
        poly('black', [p(s0, q, h0), p(s1, q, h0), p(s1, q, h1), p(s0, q, h1)], (o[0], 0, o[1]))
        for s, k in ((s0, -1), (s1, 1)): poly('black', [p(s, off - 0.4, h0), p(s, q, h0), p(s, q, h1), p(s, off - 0.4, h1)], (d[0] * k, 0, d[1] * k))
        for h, k in ((h0, -1), (h1, 1)): poly('black', [p(s0, off - 0.4, h), p(s1, off - 0.4, h), p(s1, q, h), p(s0, q, h)], (0, k, 0))


def revolve(g, prof, m, glass=None, fine=False):
    """A turned body: prof (radius, height) from its foot up, m sides, smooth. glass: (bays, storeys a metre of height): with a facade's coordinates."""
    if K.LOD > 0 and fine: return
    for k in range(len(prof) - 1):
        (r0, y0), (r1, y1) = prof[k], prof[k + 1]
        l = max(math.hypot(r1 - r0, y1 - y0), 1e-6); ny, nr = -(r1 - r0) / l, (y1 - y0) / l
        for i in range(m):
            a, b = TAU * i / m, TAU * (i + 1) / m
            A, B = (math.sin(a), math.cos(a)), (math.sin(b), math.cos(b))
            p = [(A[0] * r0, y0, A[1] * r0), (B[0] * r0, y0, B[1] * r0), (B[0] * r1, y1, B[1] * r1), (A[0] * r1, y1, A[1] * r1)]
            na, nb = (A[0] * nr, ny, A[1] * nr), (B[0] * nr, ny, B[1] * nr)
            if glass: quv(g, *p, glass[0] * i / m, glass[0] * (i + 1) / m, (y0 - glass[2]) / glass[1], (y1 - glass[2]) / glass[1], (na, nb, nb, na))
            else: tri(g, p[0], p[1], p[2], (na, nb, nb), fine); tri(g, p[0], p[2], p[3], (na, nb, na), fine)


def ribbon(g, P, O, w, d, line=None, lw=0.3, every=1):
    """A bar swept along the points P, O the way out at each: `w` wide across it, `d` deep; line: a strip of light along its outer face."""
    Q = list(range(0, len(P) - 1, every)) + [len(P) - 1]
    def ring(i, w, d0, d1):
        a, b = P[max(i - 1, 0)], P[min(i + 1, len(P) - 1)]
        t = norm(sub(b, a)); s = norm(cross(O[i], t)); o = norm(cross(t, s))
        return [add(add(P[i], mul(s, x * w * 0.5)), mul(o, y)) for x, y in ((-1, d0), (1, d0), (1, d1), (-1, d1))], s, o
    for q in range(len(Q) - 1):
        A, sa, oa = ring(Q[q], w, -d * 0.5, d * 0.5); B, sb, ob = ring(Q[q + 1], w, -d * 0.5, d * 0.5)
        for i, n0, n1 in ((0, mul(oa, -1), mul(ob, -1)), (1, sa, sb), (2, oa, ob), (3, mul(sa, -1), mul(sb, -1))):
            j = (i + 1) % 4
            f = cross(sub(A[j], A[i]), sub(B[i], A[i]))
            if dot(f, n0) > 0: tri(g, A[i], A[j], B[j], (n0, n0, n1)); tri(g, A[i], B[j], B[i], (n0, n1, n1))
            else: tri(g, A[i], B[j], A[j], (n0, n1, n0)); tri(g, A[i], B[i], B[j], (n0, n1, n1))
        if line:
            A, sa, oa = ring(Q[q], lw, 0, d * 0.5 + 0.06); B, sb, ob = ring(Q[q + 1], lw, 0, d * 0.5 + 0.06)
            poly(line, [A[2], A[3], B[3], B[2]], oa)


def tube(g, r, y, w, m, h=None):
    """A ring of light lying level: radius r, a band `w` wide, facing out and down."""
    revolve(g, [(r - w, y - (h or w) * 0.5), (r, y), (r - w, y + (h or w) * 0.5)], m)


def facet(g, a, b, c, bay=1.5, fl=4.0, y0=0.0, u0=0.0):
    """A flat piece of glass wall, its bays counted along the level, its storeys by height."""
    n = norm(cross(sub(b, a), sub(c, a))); t = norm(cross((0, 1, 0), n))
    tuv(g, a, b, c, *[(u0 + dot(p, t) / bay, (p[1] - y0) / fl) for p in (a, b, c)])


# ------------------------------------------------------------------------------------------------ 5: THE NEEDLE, 342 m
def needle():
    """The landmark at the end of the passage: a slender shaft of glass in two bands of steel that wind up it out of the paving, two lenses to look out of, rings of light."""
    base, fl = 14.0, 4.0
    top = base + fl * 71                                  # 298
    r = lambda y: 10.4 - 4.2 * min(1.0, (y - base) / 236.0) - 2.0 * max(0.0, (y - 250.0) / 48.0)
    m = 36 if K.LOD == 0 else 20 if K.LOD == 1 else 10
    ys = [base + fl * k for k in range(0, 72, 4)][:-1] + [250.0, top] if K.LOD < 2 else [base, 90.0, 170.0, 250.0, top]
    revolve('glass', [(r(y), y) for y in ys], m, (36, fl, base))
    if K.LOD == 0:
        for k in range(0, 71):
            y = base + fl * k; a = r(y)
            revolve('fin', [(a - 0.02, y - 0.10), (a + (0.55 if k % 4 == 0 else 0.22), y - 0.10), (a + (0.55 if k % 4 == 0 else 0.22), y + 0.10), (a - 0.02, y + 0.10)], m)
    # the two bands: far out at the foot, on the shaft at the top
    N = 200 if K.LOD == 0 else 72 if K.LOD == 1 else 30
    for q in range(2):
        P, O = [], []
        for i in range(N + 1):
            t = i / N; y = t * 292.0 - 0.5; e = max(r(max(y, base)), 4.0) + 1.5 + 9.5 * (1 - t) ** 3.2
            a = math.pi * q + TAU * 2.35 * t ** 0.86
            P.append((e * math.sin(a), y, e * math.cos(a))); O.append((math.sin(a), 0.0, math.cos(a)))
        ribbon('fin', P, O, 2.6 if K.LOD < 2 else 3.4, 0.9, 'neon_c' if q == 0 else 'neon_m', 0.42 if K.LOD == 0 else 0.9 if K.LOD == 1 else 1.6)
        if K.LOD == 0:
            for i in range(12, N, 7):
                a = P[i]; o = O[i]; y = a[1]
                if y < base + 2 or y > 288: continue
                c = r(y) - 0.3
                beam('metal_d', (o[0] * c, y, o[2] * c), sub(a, mul(o, 0.4)), (0, 1, 0), 0.34, 0.34, back=True)
            for i in range(0, 14):
                p = P[i]
                if p[1] < 5: solid((p[0] - 1.3, max(p[1] - 1.5, 0), p[2] - 1.3), (p[0] + 1.3, p[1] + 1.5, p[2] + 1.3))
            p = P[1]
            a = math.pi * q + 0.8; wash((13.2 * math.sin(a), base + 0.9, 13.2 * math.cos(a)), (-0.03 * math.sin(a), 1.0, -0.03 * math.cos(a)), 2.4, 16, 40, 92, 'c' if q == 0 else 'm')
    # the lenses
    for y, R, w, g in ((236.0, 19.0, 1.0, 'neon_c'), (160.0, 13.8, 0.72, 'neon_m')):
        c = r(y)
        revolve('white', [(c, y), (R * 0.72, y + 4.6 * w)], m); revolve('screen_flow', [(R * 0.72, y + 4.6 * w), (R - 0.4, y + 7.6 * w)], m, (R * TAU, 1.0, 0.0)) if K.LOD < 2 else revolve('white', [(R * 0.72, y + 4.6 * w), (R - 0.4, y + 7.6 * w)], m)
        revolve('glass', [(R - 0.4, y + 8.1 * w), (R, y + 10.4 * w), (R - 0.6, y + 12.4 * w)], m, (72, 2.15 * w, y + 8.1 * w))
        revolve('fin', [(R - 0.6, y + 12.4 * w), (R * 0.70, y + 15.6 * w), (c, y + 17.0 * w)], m)
        revolve(g, [(R - 0.4, y + 7.6 * w), (R + 0.25, y + 7.85 * w), (R - 0.4, y + 8.1 * w)], m)
        if K.LOD == 0:
            for i in range(24):
                a = TAU * i / 24; o = (math.sin(a), 0, math.cos(a))
                beam('fin', (o[0] * (R - 0.45), y + 8.0 * w, o[2] * (R - 0.45)), (o[0] * (R - 0.62), y + 12.4 * w, o[2] * (R - 0.62)), o, 0.22, 0.62)
    # the head: rings of light round the last storeys, a mast
    for i in range(5):
        y = 272.0 + 5.2 * i; e = r(min(y, 298)) + 2.6 - 0.34 * i
        if K.LOD < 2 or i % 2 == 0: revolve('neon_w' if i % 2 else 'neon_c', [(e - 0.25, y - 0.25), (e, y), (e - 0.25, y + 0.25)], m); revolve('fin', [(e - 0.25, y + 0.25), (e - 0.7, y), (e - 0.25, y - 0.25)], m)
    lid('roof', circle(r(top), m), top)
    mast(0, 0, top, 342.0, 0.8)
    # the foot
    if K.LOD == 0:
        C = circle(13.6, 48)
        lid('fin', C, base + 0.4); lid('soffit', C, base - 0.3, up=False)
        revolve('fin', [(13.6, base - 0.3), (14.0, base + 0.05), (13.6, base + 0.4)], 48)
        revolve('neon_w', [(13.0, base - 0.36), (13.3, base - 0.36)][::-1], 48)
        for i in range(10):
            a = TAU * (i + 0.5) / 10; p = (12.0 * math.sin(a), 12.0 * math.cos(a))
            cyl('column', (p[0], 0, p[1]), (p[0], base - 0.3, p[1]), 0.36, 14, 0.30, caps=False); solid((p[0] - 0.36, 0, p[1] - 0.36), (p[0] + 0.36, 5, p[1] + 0.36))
    lobby(circle(9.6, 24), base - 0.4, (4.4, 4.4), door_sides=(0.0, 0.5), seed=6)
    if K.LOD == 0:
        for k in range(11):
            y = base + 26.0 * k; e = r(y)
            solid((-e * 0.8, y, -e * 0.8), (e * 0.8, y + 26.0, e * 0.8))


# ------------------------------------------------------------------------------------------------ 6: THE BLADE, 226 m
def blade():
    """A dark crystal: six sides that never stand straight, every one folded into triangles, the fold that climbs round it drawn in light."""
    base = 10.0
    L = [(base, [(5, 18.5), (21.5, 7), (17, -13.5), (-4, -18.5), (-21.5, -6), (-16, 13)]),
         (78.0, [(-2, 19.0), (18, 12), (21.0, -7), (3, -18.0), (-17, -11), (-20.5, 7.5)]),
         (142.0, [(6, 16.0), (18.5, 3.5), (12, -12), (-6, -15.5), (-17.5, -2.5), (-10.5, 12.0)]),
         (None, [(1, 11.0, 184.0), (11.5, 5.5, 176.0), (12.0, -5.5, 196.0), (1.5, -10.0, 216.0), (-9.5, -6.0, 226.0), (-9.5, 6.0, 206.0)])]
    R = [[(p[0], y if y is not None else p[2], p[1]) for p in P] for y, P in L]
    path = []
    for k in range(3):
        for i in range(6):
            j = (i + 1) % 6
            a, b, c, d = R[k][i], R[k][j], R[k + 1][j], R[k + 1][i]
            T = [(a, b, c), (a, c, d)] if (i + k) % 2 else [(a, b, d), (b, c, d)]; e = (a, c) if (i + k) % 2 else (b, d)
            for q, t in enumerate(T):                     # (on opposite sides one whole facet is a wall of light, sixty metres high: the skyline's own fire)
                if (k, i, q) in ((1, 0, 1), (1, 3, 1)): facet('screen_flow' if i else 'screen_lines', *t, 1.0, 1.0, base, 256.0 * (1 if i else 0) + 100.0)
                else: facet('glass', *t, 1.5, 4.0, base)
            # the folds: slim bars of steel; and light on some of them
            o = norm((0.5 * (a[0] + b[0]), 0.0, 0.5 * (a[2] + b[2])))
            lit = (k, i) in ((0, 0), (0, 3), (1, 1), (1, 4), (2, 0), (2, 3))
            w = (0.30, 0.8, 1.5)[K.LOD]
            if lit: beam('neon_v', e[0], e[1], o, w, 0.30)
            if K.LOD == 0 and not lit: beam('metal_d', e[0], e[1], o, 0.34, 0.16)
            if K.LOD < 2:
                oc = norm((a[0], 0, a[2]))
                beam('metal_d', a, d, oc, 0.40, 0.18)
                beam('metal_d', d, c, o, 0.36, 0.16)
    c = (1.0, 200.0, 0.0)
    for i in range(6): facet('glass', c, R[3][i], R[3][(i + 1) % 6], 1.5, 4.0, base)
    if K.LOD < 2:
        for i in range(6): beam('neon_v' if K.LOD == 0 or i % 2 else 'metal_d', R[3][i], R[3][(i + 1) % 6], norm((R[3][i][0], 0.3, R[3][i][2])), (0.30, 0.6)[K.LOD], 0.3)
    # the foot: the glass comes down on six pairs of leaning legs, the hall set back behind them
    P = [(p[0], p[2]) for p in R[0]]
    lid('soffit_d', P, base, up=False)
    band('metal_d', P, base - 0.5, base + 0.3, 0.25, -0.2)
    if K.LOD == 0:
        I = offset(P, -1.2); J = offset(P, -1.55)
        for i in range(6):
            j = (i + 1) % 6
            poly('neon_v', [at3(I[i], base - 0.03), at3(I[j], base - 0.03), at3(J[j], base - 0.03), at3(J[i], base - 0.03)], (0, -1, 0))
    for i in range(6):
        p = P[i]; q = offset(P, -1.0)[i]
        for t in (-1, 1):
            e = P[(i + t) % 6]; f = lerp2(p, e, 0.30); f = (f[0] * 1.02, f[1] * 1.02)
            cyl('metal_d', (f[0], 0, f[1]), (q[0], base, q[1]), 0.42, 10 if K.LOD == 0 else 4, 0.32, caps=False)
            if K.LOD == 0: solid((f[0] - 0.4, 0, f[1] - 0.4), (f[0] + 0.4, 3, f[1] + 0.4))
    lobby(resample(offset(P, -5.0), 24), base - 0.4, (6.0, 5.0), door_sides=(0.04, 0.54), seed=7)
    if K.LOD == 0:
        solid((-15, base, -12), (15, 80, 12)); solid((-13, 80, -10), (13, 184, 10)); solid((-9, 184, -9), (6, 212, 3))
        for i in range(6):
            p = offset(P, 2.4)[i]; up_light((p[0], 0.3, p[1]), (-p[0] * 0.02, 1.0, -p[1] * 0.02), 1.0, 20, 46, 40)


# ------------------------------------------------------------------------------------------------ 7: THE STACK, 141 m
def stack():
    """Six houses put on top of each other, none straight over the one below: a line of light in every joint, gardens on the ledges, two of its walls alive."""
    B = [(2.0, 0.0, 21.0, 17.0, 8.0, 5, 'glass'), (-4.0, 3.0, 17.0, 20.0, 30.4, 5, 'glass_b'), (3.0, -3.0, 20.0, 15.0, 52.8, 4, 'glass'),
         (-2.5, 2.0, 15.5, 18.0, 71.2, 6, 'glass_b'), (4.0, -2.5, 17.0, 13.0, 97.6, 4, 'glass'), (0.0, 1.0, 12.0, 14.5, 116.0, 6, 'glass_b')]
    neon = ('neon_c', 'neon_m', 'neon_a', 'neon_c', 'neon_m', 'neon_v')
    fl = 4.0
    for q, (cx, cz, hx, hz, y0, n, g) in enumerate(B):
        y1 = y0 + n * fl
        E = [(cx + x, cz + z) for x, z in ((hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz))]
        wall_uv(g, E, y0, y1, 1.6, 0, n)
        lid('soffit_d', E, y0, up=False); lid('terrace' if K.LOD == 0 else 'roof', E, y1)
        # its frame: a deep belt under and over it, square posts at the corners
        w = 0.55 if K.LOD < 2 else 0.8
        for a, b in ((y0 - 0.35, y0 + 0.55), (y1 - 0.45, y1 + 0.75)): band('black' if q % 2 else 'white', E, a, b, 0.55, -0.30)
        if K.LOD < 2:
            for x, z in E:
                sx, sz = math.copysign(1, x - cx), math.copysign(1, z - cz)
                box('black' if q % 2 else 'white', (x - 0.6 * sx, y0 + 0.55, z - 0.6 * sz), (x + 0.55 * sx, y1 - 0.45, z + 0.55 * sz), skip='yY')
        if K.LOD == 0:
            for k in range(1, n):
                band('metal_d', E, y0 + k * fl - 0.09, y0 + k * fl + 0.09, 0.20, 0.0)
        # the joint over it: the core set back, light round it, the garden and its glass
        if q < 5:
            nx = B[q + 1]; yj = nx[4]
            C = [(x * 0.55 + 0.45 * nx[0] * 0.5, z * 0.55) for x, z in ((hx, hz), (hx, -hz), (-hx, -hz), (-hx, hz))]
            for i in range(4): quad(neon[q], at3(C[i], y1), at3(C[(i + 1) % 4], y1), at3(C[(i + 1) % 4], yj), at3(C[i], yj))
        if K.LOD == 0:
            # a line of light a little inside the edge underneath: what the street sees of it
            I, J = offset(E, -1.1), offset(E, -1.4)
            for i in range(4):
                j = (i + 1) % 4
                poly(neon[(q + 5) % 6], [at3(I[i], y0 - 0.03), at3(I[j], y0 - 0.03), at3(J[j], y0 - 0.03), at3(J[i], y0 - 0.03)], (0, -1, 0))
            if q < 5:
                n2 = B[q + 1]
                with part('p'):
                    G = offset(E, 0.35)
                    for i in range(4): quad('rail_glass', at3(G[i], y1 + 0.75), at3(G[(i + 1) % 4], y1 + 0.75), at3(G[(i + 1) % 4], y1 + 1.6), at3(G[i], y1 + 1.6))
                for s in (1, -1):                         # (planters on the ledges that are wide enough)
                    ex = cx + s * hx - (n2[0] + s * n2[2])
                    if s * ex > 2.4:
                        x0, x1 = sorted((cx + s * (hx - 0.6), cx + s * (hx - 1.9)))
                        box('planter', (x0, y1, cz - hz + 1), (x1, y1 + 0.7, cz + hz - 1))
                        for i in range(int(2 * hz / 1.1)): leaves(((x0 + x1) / 2, cz - hz + 1.5 + i * 1.08), y1 + 0.68, q * 100 + i)
                    ez = cz + s * hz - (n2[1] + s * n2[3])
                    if s * ez > 2.4:
                        z0, z1 = sorted((cz + s * (hz - 0.6), cz + s * (hz - 1.9)))
                        box('planter', (cx - hx + 1, y1, z0), (cx + hx - 1, y1 + 0.7, z1))
                        for i in range(int(2 * hx / 1.1)): leaves((cx - hx + 1.5 + i * 1.08, (z0 + z1) / 2), y1 + 0.68, q * 100 + 50 + i)
            solid((cx - hx, y0, cz - hz), (cx + hx, y1 + 0.7, cz + hz))
    # the walls that live: koi to the north over the street, liquid light to the west, a tall sign on the corner
    c = B[0]; screen('screen_koi', (c[0] + 15.0, c[1] - c[3]), (c[0] - 15.0, c[1] - c[3]), 10.0, 26.0, 0)
    from highmill_screens import film
    c = B[3]; film('ramen', (c[0] - c[2], c[1] - 14.5), (c[0] - c[2], c[1] + 14.5), 72.6, 94.0)
    c = B[2]; film('flight', (c[0] - 17.0, c[1] + c[3]), (c[0] + 17.0, c[1] + c[3]), 53.6, 68.4)
    c = B[1]; sign((c[0] - c[2] - 0.6, c[1] - c[3] + 3.0), (-1, 0), 31.5, 49.0, 2.6, 'script_c', 3)
    # the foot
    E = [(17.0, 14.0), (17.0, -14.0), (-13.0, -14.0), (-13.0, 14.0)]
    lobby(E if K.LOD else resample(E, 28), 7.6, (6.0, 5.0), door_sides=(0.10, 0.60), seed=8)
    for x in (-15.5, 19.5):
        for z in (-14.5, 0.0, 14.5):
            box('black', (x - 0.6, 0, z - 0.6), (x + 0.6, 8.0, z + 0.6), skip='yY')
            if K.LOD == 0: solid((x - 0.6, 0, z - 0.6), (x + 0.6, 8, z + 0.6))
    y = 116.0 + 24.0
    if K.LOD < 2: plant_room(5.0, 6.0, y, 4.0); mast(6.0, -8.0, y, y + 16.0, 0.3)
    import highmill_fine as fine; c = B[-1]; fine.roof_kit([(c[0] + c[2], c[1] + c[3]), (c[0] + c[2], c[1] - c[3]), (c[0] - c[2], c[1] - c[3]), (c[0] - c[2], c[1] + c[3])], y, (6.4, 9.0), 2)
    for x, z, c in ((22.5, 10.0, 'c'), (22.5, -10.0, 'm'), (-16.5, -12.0, 'm'), (-16.5, 14.0, 'c')): glow_lamp((x, 7.4, z), (0, -1, 0), 3.0, 30, 70, 18, c)


TINTS = {'c': (0.10, 0.75, 1.30), 'm': (1.35, 0.10, 0.62), 'v': (0.55, 0.22, 1.40), 'a': (1.40, 0.62, 0.12), 'w': (0.95, 1.0, 1.15), 'g': (0.10, 1.1, 0.55)}


def glow_lamp(p, d, k, inner, outer, reach, c):
    """Coloured light on the street at night (a light sprite: no shadow, no grain): place_package.h RoomLamp::colour, glow."""
    if K.LOD == 0:
        q, r = K.xp(p), K.rot(d)
        K.P.col.append('lightin %.2f %.2f %.2f %.2f spot %.3f %.3f %.3f %g %g night reach %g colour %g %g %g glow' % (*q, k, *norm(r), inner, outer, reach, *TINTS[c]))


def wash(p, d, k, inner, outer, reach, c):
    """A facade in coloured light from its foot (96 m at most)."""
    glow_lamp(p, d, k, inner, outer, min(reach, 96), c)      # (the game reads no lamp that reaches farther: `parse_lightin`)


def sign(at, out, y0, y1, w, g, number, two=True):
    """A sign that stands out from a wall: a writing of one character a line, on both its sides. at: where it touches the wall, out: the way it stands out."""
    n = max(1, round((y1 - y0) / (w * 1.25)))
    s = (-out[1], out[0]); t = 0.16
    a = (at[0], at[1]); b = (at[0] + out[0] * w, at[1] + out[1] * w)
    if K.LOD < 2:
        lo = (min(a[0], b[0]) - abs(s[0]) * t, y0 - 0.1, min(a[1], b[1]) - abs(s[1]) * t); hi = (max(a[0], b[0]) + abs(s[0]) * t, y1 + 0.1, max(a[1], b[1]) + abs(s[1]) * t)
        if abs(out[0]) > 0.99 or abs(out[1]) > 0.99: box('black', lo, hi)
        else:
            q = [(p[0] + s[0] * k * t, p[1] + s[1] * k * t) for p, k in ((a, 1), (a, -1), (b, -1), (b, 1))]
            for i in range(4):
                j = (i + 1) % 4; m = sub2(mid(q[i], q[j]), mid(a, b))
                poly('black', [at3(q[i], y0 - 0.1), at3(q[j], y0 - 0.1), at3(q[j], y1 + 0.1), at3(q[i], y1 + 0.1)], (m[0], 0, m[1]))
            poly('black', [at3(p, y1 + 0.1) for p in q], (0, 1, 0)); poly('black', [at3(p, y0 - 0.1) for p in q], (0, -1, 0))
    e = 0.02
    for k in ((1, -1) if two else (1,)):
        A, B = (a, b) if k < 0 else (b, a)
        o = (s[0] * k * (t + e), s[1] * k * (t + e))
        p = [(A[0] + o[0], y0, A[1] + o[1]), (B[0] + o[0], y0, B[1] + o[1]), (B[0] + o[0], y1, B[1] + o[1]), (A[0] + o[0], y1, A[1] + o[1])]
        f = cross(sub(p[1], p[0]), sub(p[2], p[0]))
        if f[0] * o[0] + f[2] * o[1] < 0: p = [p[1], p[0], p[3], p[2]]
        media(g, *p, number, 1.0, float(n))


# ------------------------------------------------------------------------------------------------ 8: THE GATE, 124 m
def gate():
    """Two slim towers that lean their heads together over a street of their own: a bridge with a garden between them, an arch of light under it."""
    base, fl = 9.0, 4.0
    T = [(-32.0, 21, 12.0, 14.0, 1), (32.0, 27, 12.0, 14.0, -1)]      # (z, storeys, half widths, which way the other one is)
    for q, (cz, n, hx, hz, s) in enumerate(T):
        top = base + fl * n
        S = rounded(hx, hz, 5.0, 6 if K.LOD == 0 else 2)
        P = [(x, z + cz) for x, z in S]
        wall_uv('glass', resample(P, 40) if K.LOD == 0 else resample(P, 16 if K.LOD == 1 else 8), base, top, 1.6, 0, n, smooth=True)
        lid('soffit_d', P, base, up=False); lid('roof', P, top)
        # blades of dark metal all the way up, longer toward the other tower: their heads draw a curve in the air
        m = 44 if K.LOD == 0 else 20
        if K.LOD < 2:
            Q = resample(P, m)
            for i in range(m):
                o = nrm(Q, i); t = 0.5 + 0.5 * s * (Q[i][1] - cz) / hz
                h = top + 2.0 + 13.0 * t * t
                beam('fin_d', at3(Q[i], base - 1.0), at3(Q[i], h), o, 0.24 if K.LOD == 0 else 0.4, 0.95, back=K.LOD == 0)
                if i % 4 == 0: beam('neon_c' if q else 'neon_m', add(at3(Q[i], top - 26.0 * t - 4.0), mul(o, 0.95)), add(at3(Q[i], h), mul(o, 0.95)), o, 0.16 if K.LOD == 0 else 0.45, 0.05)
        else:
            for i in range(0, 8): beam('fin_d', at3(resample(P, 8)[i], base), at3(resample(P, 8)[i], top + 8), nrm(resample(P, 8), i), 1.2, 0.9)
        if K.LOD == 0:
            for k in range(1, n): band('metal_d', resample(P, 40), base + k * fl - 0.10, base + k * fl + 0.10, 0.16, 0.0)
        with move(0, 0, cz): lobby(resample(rounded(hx - 2.4, hz - 2.4, 4.0, 6), 20), base - 0.4, (4.4, 5.2), door_sides=(0.25, 0.75), seed=9 + q)
        for i in range(8):
            a = TAU * (i + 0.5) / 8; c = (0.93 * hx * math.copysign(abs(math.sin(a)) ** 0.7, math.sin(a)), cz + 0.93 * hz * math.copysign(abs(math.cos(a)) ** 0.7, math.cos(a)))
            cyl('column', (c[0], 0, c[1]), (c[0], base, c[1]), 0.55, 12 if K.LOD == 0 else 4, caps=False)
            if K.LOD == 0: solid((c[0] - 0.5, 0, c[1] - 0.5), (c[0] + 0.5, 5, c[1] + 0.5))
        if K.LOD < 2:
            import highmill_fine as fine
            with move(0, 0, cz): plant_room(5.0, 6.0, top, 3.6); fine.roof_kit(S, top, (5.0, 6.0), 4 + 7 * q)
        for k in range(3): band('crown_v' if q else 'crown_m', resample(P, 40 if K.LOD == 0 else 16), top - 3.3 + 0.5 * k - k * fl, top - 0.5 - 0.5 * k - k * fl, 0.12, 0.0)
        if K.LOD == 0: solid((-hx, base, cz - hz), (hx, top, cz + hz))
    # the bridge: three storeys, its underside a sheet of running lines, a garden on top
    y0, y1, z0, z1, w = 61.0, 73.0, -18.4, 18.4, 8.6
    for s in (1, -1):
        a, b = ((w * s, z1 * s), (w * s, z0 * s))
        quv('glass', at3(a, y0), at3(b, y0), at3(b, y1), at3(a, y1), 0, 23, 0, 3)
        box('white', (s * w - 0.2 * s, y0 - 0.9, z0), (s * (w + 0.7), y0 + 0.35, z1)); box('white', (s * w - 0.2 * s, y1 - 0.35, z0), (s * (w + 0.7), y1 + 0.9, z1))
        if K.LOD < 2:
            for i in range(6):                            # (a truss of steel over the glass)
                a, b = z0 + (z1 - z0) * i / 6, z0 + (z1 - z0) * (i + 1) / 6
                p, q = ((s * w, y0, a), (s * w, y1, b)) if i % 2 else ((s * w, y1, a), (s * w, y0, b))
                beam('fin_d', p, q, (s, 0, 0), 0.5, 0.45)
            box('neon_c', (s * (w + 0.70), y0 - 0.55, z0), (s * (w + 0.76), y0 - 0.35, z1)); box('neon_m', (s * (w + 0.70), y1 + 0.35, z0), (s * (w + 0.76), y1 + 0.55, z1))
    media('screen_lines', (-w, y0 - 0.5, z0), (w, y0 - 0.5, z0), (w, y0 - 0.5, z1), (-w, y0 - 0.5, z1), 1, 2 * w, z1 - z0)
    poly('grass_roof', [(-w, y1, z0), (w, y1, z0), (w, y1, z1), (-w, y1, z1)], (0, 1, 0))
    if K.LOD == 0:
        for i in range(60): leaves((-w + 1.2 + (i % 2) * (2 * w - 2.4), z0 + 1.0 + i * 0.58), y1, 900 + i)
        solid((-w, y0 - 0.8, z0), (w, y1 + 0.8, z1))
    # the arch: from foot to foot, twice, leaning apart at the top
    N = 48 if K.LOD == 0 else 20 if K.LOD == 1 else 10
    for s in (1, -1):
        P, O = [], []
        for i in range(N + 1):
            t = -1 + 2 * i / N; y = 52.0 * (1 - abs(t) ** 2.6)
            P.append((s * (4.0 + 6.5 * (y / 52.0)), y - 0.2, 17.2 * t)); O.append(norm((s, 0.0, 0.0)))
        ribbon('fin', P, O, 1.1, 0.7, 'neon_m' if s > 0 else 'neon_c', 0.34 if K.LOD == 0 else 0.8)
        if K.LOD == 0:
            for t in (0, N): p = P[t]; solid((p[0] - 0.6, 0, p[2] - 0.8), (p[0] + 0.6, 5, p[2] + 0.8))
    for z, c in ((-8.0, 'c'), (8.0, 'm')): glow_lamp((0.0, 13.0, z), (0, -1, 0), 4.0, 40, 74, 26, c)


# ------------------------------------------------------------------------------------------------ 9: THE LOOP, 112 m
def loop():
    """A building with a hole in it: one great rounded ring of flats and offices, and the inside of the ring is a river of light."""
    base, fl, hx = 8.0, 4.0, 10.5
    cy, cz = 63.0, 3.0                                    # the hole's middle (y, z)
    def outer(a):
        """The outline seen from the hole's middle at angle a (0: up, a quarter: toward +z)."""
        dy, dz = math.cos(a), math.sin(a)
        lo, hi = 0.0, 120.0
        for _ in range(30):
            t = 0.5 * (lo + hi); y, z = cy + dy * t, cz + dz * t
            q = abs((z - 0.0) / 40.0) ** 3.0 + abs((y - 54.0) / 58.0) ** 3.0
            if q < 1 and y > base: lo = t
            else: hi = t
        return (cy + dy * lo, cz + dz * lo)
    def hole(a):
        s = 0.20; dy, dz = 27.0 * math.cos(a), 16.5 * math.sin(a)
        return (cy + dy * math.cos(s) - dz * math.sin(s), cz + dy * math.sin(s) + dz * math.cos(s))
    m = 72 if K.LOD == 0 else 36 if K.LOD == 1 else 18
    A = [TAU * i / m for i in range(m)]
    # (corners where the outline meets the level of the first floor: angles of its own, so that the foot is straight)
    cor = [math.atan2(z - cz, base - cy) % TAU for z in (26.6, -26.6)]
    for c in cor:
        i = min(range(m), key=lambda i: abs(A[i] - c)); A[i] = c
    O = [outer(a) for a in A]; H = [hole(a) for a in A]
    for i in range(m):
        j = (i + 1) % m
        for s in (1, -1):
            P = [(s * hx, *O[i]), (s * hx, *O[j]), (s * hx, *H[j]), (s * hx, *H[i])]
            uv_ = lambda p: (p[2] * s / 1.6, (p[1] - base) / fl)
            for t in ((0, 1, 2), (0, 2, 3)):
                q = [P[k] for k in t]
                if cross(sub(q[1], q[0]), sub(q[2], q[0]))[0] * s < 0: q = [q[0], q[2], q[1]]
                tuv('glass', *q, *[uv_(p) for p in q])
        # the outside of the ring: pale panels with a groove of light; its underside is the hall's ceiling
        a, b = O[i], O[j]; n = norm((0.0, -(b[1] - a[1]), b[0] - a[0]))
        if dot(n, (0, 0.5 * (a[0] + b[0]) - cy, 0.5 * (a[1] + b[1]) - cz)) < 0: n = mul(n, -1)
        foot = abs(a[0] - base) < 0.05 and abs(b[0] - base) < 0.05
        if foot: poly('soffit', [(-hx, *a), (hx, *a), (hx, *b), (-hx, *b)], (0, -1, 0))
        else:
            poly('white', [(-hx - 0.5, *a), (hx + 0.5, *a), (hx + 0.5, *b), (-hx - 0.5, *b)], n)
            e = mul(n, 0.05); w = 0.35 if K.LOD == 0 else 0.8 if K.LOD == 1 else 1.4
            poly('neon_a', [add((-w, *a), e), add((w, *a), e), add((w, *b), e), add((-w, *b), e)], n)
            if K.LOD < 2:
                for s in (1, -1):                         # (its edge: a hand's breadth proud of the glass)
                    d = mul(n, -0.8)
                    poly('white', [(s * (hx + 0.5), *a), (s * (hx + 0.5), *b), add((s * (hx + 0.5), *b), d), add((s * (hx + 0.5), *a), d)], (s, 0, 0))
                    poly('white', [add((s * (hx + 0.5), *a), d), add((s * (hx + 0.5), *b), d), add((s * hx, *b), d), add((s * hx, *a), d)], mul(n, -1))
    # the inside of the ring: a wall of light all the way round, framed
    L = 0.0
    for i in range(m):
        j = (i + 1) % m; a, b = H[i], H[j]; l = math.hypot(b[0] - a[0], b[1] - a[1])
        n = norm((0.0, cy - 0.5 * (a[0] + b[0]), cz - 0.5 * (a[1] + b[1])))
        p = [(hx - 1.2, *a), (hx - 1.2, *b), (-hx + 1.2, *b), (-hx + 1.2, *a)]; t = [(0, L), (0, L + l), (2 * hx - 2.4, L + l), (2 * hx - 2.4, L)]
        if dot(cross(sub(p[1], p[0]), sub(p[2], p[0])), n) < 0: p, t = p[::-1], t[::-1]
        tuv('screen_flow', p[0], p[1], p[2], t[0], t[1], t[2]); tuv('screen_flow', p[0], p[2], p[3], t[0], t[2], t[3])
        for s in (1, -1):
            poly('black', [(s * (hx - 1.2), *a), (s * (hx + 0.6), *a), (s * (hx + 0.6), *b), (s * (hx - 1.2), *b)], n)
            if K.LOD < 2:
                d = mul(n, -1.1)
                poly('black', [(s * (hx + 0.6), *a), (s * (hx + 0.6), *b), add((s * (hx + 0.6), *b), d), add((s * (hx + 0.6), *a), d)], (s, 0, 0))
        L += l
    # every storey's edge: a ledge along the glass, cut by the outline and the hole
    if K.LOD < 2:
        def span(P, y):
            z = []
            for i in range(m):
                a, b = P[i], P[(i + 1) % m]
                if (a[0] > y) != (b[0] > y): z.append(a[1] + (b[1] - a[1]) * (y - a[0]) / (b[0] - a[0]))
            return sorted(z)
        for k in range(1, 26):
            if K.LOD == 1 and k % 2: continue
            y = base + fl * k
            o, h = span(O, y), span(H, y)
            if len(o) < 2: continue
            S = [(o[0], h[0]), (h[1], o[-1])] if len(h) == 2 else [(o[0], o[-1])]
            for a, b in S:
                if b - a < 0.5: continue
                for s in (1, -1): box('white', (s * hx, y - 0.16, a + 0.3), (s * (hx + (0.75 if k % 3 == 0 else 0.35)), y + 0.16, b - 0.3), skip='x' if s > 0 else 'X')
    # the foot: a hall behind glass, columns under the ring's belly
    S = rounded(hx - 1.6, 22.0, 5.0, 6)
    lobby(resample(S, 26), base - 0.4, (3.2, 7.0), door_sides=(0.25, 0.75), seed=12)
    for z in (-24.0, -14.0, 14.0, 24.0):
        for s in (1, -1):
            cyl('column', (s * (hx - 0.9), 0, z), (s * (hx - 0.9), base, z), 0.5, 12 if K.LOD == 0 else 4, caps=False)
            if K.LOD == 0: solid((s * (hx - 0.9) - 0.5, 0, z - 0.5), (s * (hx - 0.9) + 0.5, 5, z + 0.5))
    if K.LOD == 0:
        solid((-hx, base, -34), (hx, 34, 34)); solid((-hx, 34, -39), (hx, 92, -15)); solid((-hx, 34, 21), (hx, 92, 39)); solid((-hx, 92, -32), (hx, 110, 32))
        for s in (1, -1):
            glow_lamp((s * 14.0, 40.0, cz), (s * 0.55, -1, 0), 6.0, 30, 62, 64, 'v')
            wash((0.0, 0.6, s * 47.0), (0.0, 1.0, -s * 0.10), 3.0, 18, 42, 90, 'v' if s > 0 else 'c')


# ------------------------------------------------------------------------------------------------ 10: THE CAPSULES, 92 m
def capsule():
    """A mast of dark steel with little houses plugged into it, each a cabin with one round window; no two storeys are alike."""
    h, fl, H = 5.2, 3.5, 24
    base = 7.0; top = base + fl * H                       # 91
    R = random.Random(41)
    box('louvre', (-h, base - 1.0, -h), (h, top + 3.0, h), skip='y')
    colours = ('white', 'white', 'pod_o', 'pod_t', 'black', 'white', 'pod_o')
    if K.LOD < 2:
        for x in (-1, 1):
            for z in (-1, 1): box('fin_d', (x * h - 0.5, 0, z * h - 0.5), (x * h + 0.5, top + 5.0, z * h + 0.5))
        for k in range(0, H + 1, 2):
            y = base + fl * k
            band('fin_d', [(h, h), (h, -h), (-h, -h), (-h, h)], y - 0.25, y + 0.25, 0.7, 0.0, bottom=True)
    for k in range(H):
        for side in range(4):
            slots = [(-3.6, 3.3), (0.0, 3.3), (3.6, 3.3)] if (k + side) % 3 else [(-2.4, 4.4), (2.7, 4.0)]
            for u, w in slots:
                r1, r2, r3, r4 = R.random(), R.random(), R.random(), R.random()
                if r1 < 0.13: continue
                deep = 3.4 + 3.4 * r2 ** 1.6; y = base + fl * k + 0.2 + 0.5 * (r3 - 0.5); u += 0.5 * (r4 - 0.5); g = colours[int(r1 * 991) % 7]
                if K.LOD == 2 and (k % 2 or w > 4.2 or u > 2): continue
                with move(0, 0, 0, 90.0 * side):
                    if K.LOD == 2: box(g, (-5.4, y, h), (5.4, y + 6.0, h + deep), skip='z'); continue
                    hw, hh = 0.5 * w - 0.12, 1.42
                    z1 = h + deep; c = 0.42              # (its front has cut corners)
                    F = [(u + hw, y), (u + hw, y + 2 * hh), (u - hw, y + 2 * hh), (u - hw, y)]
                    N = [(u + hw - c, y), (u + hw, y + c), (u + hw, y + 2 * hh - c), (u + hw - c, y + 2 * hh), (u - hw + c, y + 2 * hh), (u - hw, y + 2 * hh - c), (u - hw, y + c), (u - hw + c, y)]
                    if K.LOD == 1:
                        box(g, (u - hw, y, h), (u + hw, y + 2 * hh, z1), skip='z')
                        q = 0.95; quad('pod_w%d' % (int(r2 * 997) % 3), (u - q, y + hh - q, z1 + 0.05), (u + q, y + hh - q, z1 + 0.05), (u + q, y + hh + q, z1 + 0.05), (u - q, y + hh + q, z1 + 0.05))
                        continue
                    for i in range(8):
                        a, b = N[i], N[(i + 1) % 8]; o = (0.5 * (a[0] + b[0]) - u, 0.5 * (a[1] + b[1]) - y - hh, 0.0)
                        poly(g, [(a[0], a[1], h), (b[0], b[1], h), (b[0], b[1], z1), (a[0], a[1], z1)], o)
                    # the front round its window, the window's ring, the pane
                    M = 16; q = 1.0
                    W = [(u + q * math.sin(TAU * i / M), y + hh + q * math.cos(TAU * i / M)) for i in range(M)]
                    for i in range(M):
                        a, b = W[i], W[(i + 1) % M]; p0, p1 = N[min(range(8), key=lambda t: math.dist(N[t], (u + 3 * (a[0] - u), y + hh + 3 * (a[1] - y - hh))))], N[min(range(8), key=lambda t: math.dist(N[t], (u + 3 * (b[0] - u), y + hh + 3 * (b[1] - y - hh))))]
                        poly(g, [(a[0], a[1], z1), (b[0], b[1], z1), (p0[0], p0[1], z1)], (0, 0, 1))
                        if p0 != p1: poly(g, [(b[0], b[1], z1), (p1[0], p1[1], z1), (p0[0], p0[1], z1)], (0, 0, 1))
                        oa = (u + (a[0] - u) * 1.13, y + hh + (a[1] - y - hh) * 1.13); ob = (u + (b[0] - u) * 1.13, y + hh + (b[1] - y - hh) * 1.13)
                        poly('fin_d', [(a[0], a[1], z1 + 0.10), (b[0], b[1], z1 + 0.10), (ob[0], ob[1], z1 + 0.02), (oa[0], oa[1], z1 + 0.02)], (0, 0, 1))
                        poly('pod_w%d' % (int(r2 * 997) % 3), [(u, y + hh, z1 + 0.03), (a[0], a[1], z1 + 0.03), (b[0], b[1], z1 + 0.03)], (0, 0, 1))
                    if r4 > 0.86: box('fin_d', (u - hw * 0.7, y + 2 * hh, h + 0.6), (u + hw * 0.7, y + 2 * hh + 0.5, h + 1.8))      # (a machine on its roof)
    # two tall signs, lines of light up the mast, a crane that put them there
    sign((h + 0.5, h + 0.5), (0.7071, 0.7071), 12.0, 42.0, 3.4, 'script_m', 5); sign((-h - 0.5, -h - 0.5), (-0.7071, -0.7071), 46.0, 76.0, 3.4, 'script_c', 6)
    if K.LOD < 2:
        y = top + 5.0
        box('fin_d', (-0.6, top + 3.0, -0.6), (0.6, y + 6.0, 0.6)); box('pod_o', (-6.0, y + 5.0, -0.5), (13.0, y + 5.9, 0.5)); box('black', (-6.0, y + 3.6, -0.9), (-3.8, y + 5.0, 0.9))
        for x in (0.0, 9.0): beam('fin_d', (0.0, y + 9.0, 0.0), (x if x else -5.0, y + 5.9, 0.0), (0, 0, 1), 0.10, 0.10, back=True)
        box('fin_d', (-0.2, y + 6.0, -0.2), (0.2, y + 9.2, 0.2)); box('warn', (12.6, y + 5.9, -0.2), (13.0, y + 6.3, 0.2))
        for x in (-1, 1):
            for z in (-1, 1): box('neon_m' if x * z > 0 else 'neon_c', (x * (h + 0.52) - 0.07, 1.0, z * (h + 0.52) - 0.07), (x * (h + 0.52) + 0.07, top + 5.0, z * (h + 0.52) + 0.07), fine=K.LOD > 0)
    # the foot: a hall under it
    lobby(resample(rounded(9.0, 9.0, 3.0, 5), 24), base - 0.4, (3.2, 3.2), door_sides=(0.0, 0.5), seed=13)
    C = resample(rounded(10.5, 10.5, 3.5, 5), 32)
    lid('soffit_d', C, base - 0.3, up=False); lid('roof', C, base + 0.1); band('black', C, base - 0.35, base + 0.45, 0.25, -0.2)
    if K.LOD == 0:
        band('neon_m', C, base - 0.02, base + 0.12, 0.29, 0.2, top=False, bottom=False)
        solid((-h, base, -h), (h, top + 5, h)); solid((-h - 5, base + 4, -h - 5), (h + 5, top - 4, h + 5))
        for x, z, c in ((12.5, 12.5, 'm'), (-12.5, -12.5, 'c'), (12.5, -12.5, 'a')): glow_lamp((x, 6.0, z), (0, -1, 0), 2.6, 34, 72, 16, c)
        for x, z, c in ((19, 0, 'm'), (-19, 0, 'c'), (0, 19, 'c'), (0, -19, 'm')): wash((x, 6.5, z), (-x * 0.012, 1, -z * 0.012), 1.3, 16, 38, 84, c)

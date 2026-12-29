# HIGHMILL: the city of towers beside the old mill (docs/systems/highmill.md). This makes its models: the tower designs, and the block
# they stand on.
#   blender -b --python tools/planet/make_highmill.py          (or any Python 3)
# Output: assets/sectors/highmill/<design>.mesh + .col, block.mesh + .col. Written by hand there: place.pkg (what is drawn from how
# far, the materials, which design stands where), highmill.places (its ground), highmill.roads (its streets).
#
# A DESIGN'S FRAME: x east, y up, z south, the origin in the middle of the tower on the paving. Sets: s the shell (near), p what is only
# seen close by (the lobby's inside, glass balustrades), l1 the plain model, l2 the far one.
#
# THE GLASS IS NOT MODELLED PANE BY PANE. A side of a tower is a few large quads whose texture coordinates count the bays (u) and the
# storeys (v); shaders/facade_glass.glsl draws the frames, the spandrels, the panes and the rooms behind them, at every distance. So the
# far models are a few hundred triangles and look the same. Only what stands out from the glass - fins, ledges, a diagrid, stone piers,
# balconies - is geometry, near by.
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, move, light, room_light, shelter, nograss, solid, add, sub, mul, norm, cross, dot

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'assets', 'sectors', 'highmill')
os.makedirs(OUT, exist_ok=True)
TAU = K.TAU


def key(): return 'l%d' % K.LOD if K.LOD else K.SET


def tuv(g, a, b, c, ta, tb, tc, n=None):
    """A triangle with texture coordinates of its own (the facades: bays and storeys)."""
    if K.LOD and K.SET != 's': return
    f = cross(sub(b, a), sub(c, a))
    if dot(f, f) < 1e-14: return
    N = [norm(f)] * 3 if n is None else [norm(x) for x in n]
    K.P.G.setdefault(key() + '.' + g, []).extend([(K.xp(a), K.rot(N[0]), ta), (K.xp(b), K.rot(N[1]), tb), (K.xp(c), K.rot(N[2]), tc)])


def quv(g, a, b, c, d, u0, u1, v0, v1, n=None):
    """a b along the foot (counter-clockwise from outside), c d along the head."""
    if n is None:
        m = norm(cross(sub(c, a), sub(d, b))); n = (m, m, m, m)
    tuv(g, a, b, c, (u0, v0), (u1, v0), (u1, v1), (n[0], n[1], n[2])); tuv(g, a, c, d, (u0, v0), (u1, v1), (u0, v1), (n[0], n[2], n[3]))


def at3(p, y): return (p[0], y, p[1])


def resample(P, n):
    """A closed line as n points the same way apart along it, the first where it was."""
    L = [0.0]
    m = len(P)
    for i in range(m): L.append(L[-1] + math.dist(P[i], P[(i + 1) % m]))
    out = []; k = 0
    for i in range(n):
        s = L[-1] * i / n
        while L[k + 1] < s: k += 1
        t = (s - L[k]) / max(L[k + 1] - L[k], 1e-9)
        a, b = P[k], P[(k + 1) % m]
        out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    return out


def rounded(hx, hz, r, seg=8):
    """A rectangle with round corners, from the middle of its south side toward the east (so that its sides face outward)."""
    P = [(0.0, hz)]
    for cx, cz, a0 in ((hx - r, hz - r, 0.0), (hx - r, -hz + r, 0.25), (-hx + r, -hz + r, 0.5), (-hx + r, hz - r, 0.75)):
        for i in range(seg + 1):
            a = TAU * (a0 + 0.25 * i / seg)
            P.append((cx + r * math.sin(a), cz + r * math.cos(a)))
    return P


def outward(P, i):
    """The way out at point i of a closed line (unit)."""
    a, b = P[i - 1], P[(i + 1) % len(P)]
    d = (b[0] - a[0], b[1] - a[1]); l = math.hypot(*d)
    return (-d[1] / l, d[0] / l) if False else (d[1] / l * -1.0, d[0] / l)


def offset(P, d):
    """Every point `d` out (its sides stay parallel)."""
    out = []
    n = len(P)
    for i in range(n):
        a, b, c = P[i - 1], P[i], P[(i + 1) % n]
        def nn(p, q):
            e = (q[0] - p[0], q[1] - p[1]); l = max(math.hypot(*e), 1e-9)
            return (-e[1] / l, e[0] / l)
        n0, n1 = nn(a, b), nn(b, c)
        m = (n0[0] + n1[0], n0[1] + n1[1]); q = m[0] * m[0] + m[1] * m[1]
        k = 2.0 * d / max(q, 0.5)
        out.append((b[0] + m[0] * k, b[1] + m[1] * k))
    return out


def lid(g, P, y, up=True, fine=False):
    """A level face over a closed line (convex)."""
    c = (sum(p[0] for p in P) / len(P), y, sum(p[1] for p in P) / len(P))
    for i in range(len(P)):
        a, b = at3(P[i], y), at3(P[(i + 1) % len(P)], y)
        if up: tri(g, c, a, b, None, fine)
        else: tri(g, c, b, a, None, fine)


def band(g, P, y0, y1, out=0.0, inner=None, fine=False, top=True, bottom=True):
    """A belt round a closed line: its face `out` outside it, with a top and an underside back to the line `inner` outside it."""
    Q = offset(P, out); I = offset(P, inner) if inner is not None else P
    n = len(P)
    for i in range(n):
        j = (i + 1) % n
        poly(g, [at3(Q[i], y0), at3(Q[j], y0), at3(Q[j], y1), at3(Q[i], y1)], at3(sub2(mid(Q[i], Q[j]), mid(I[i], I[j])), 0.0), fine) if out > (inner or 0.0) else \
            quad(g, at3(Q[i], y0), at3(Q[j], y0), at3(Q[j], y1), at3(Q[i], y1), fine)
        if top: poly(g, [at3(I[i], y1), at3(Q[i], y1), at3(Q[j], y1), at3(I[j], y1)], (0, 1, 0), fine)
        if bottom: poly(g, [at3(I[i], y0), at3(Q[i], y0), at3(Q[j], y0), at3(I[j], y0)], (0, -1, 0), fine)


def sub2(a, b): return (a[0] - b[0], a[1] - b[1])
def mid(a, b): return (0.5 * (a[0] + b[0]), 0.5 * (a[1] + b[1]))


def wall_uv(g, P, y0, y1, bay, v0, v1, smooth=False):
    """Glass straight up over every side of a closed line: whole bays a side, about `bay` metres each."""
    u = 0
    n = len(P)
    for i in range(n):
        a, b = P[i], P[(i + 1) % n]
        k = max(1, round(math.dist(a, b) / bay))
        N = None
        if smooth:
            na, nb = nrm(P, i), nrm(P, (i + 1) % n)
            N = (na, nb, nb, na)
        quv(g, at3(a, y0), at3(b, y0), at3(b, y1), at3(a, y1), u, u + k, v0, v1, N)
        u += k


def nrm(P, i):
    a, b = P[i - 1], P[(i + 1) % len(P)]
    e = (b[0] - a[0], b[1] - a[1]); l = max(math.hypot(*e), 1e-9)
    return (-e[1] / l, 0.0, e[0] / l)


def beam(g, a, b, out, w, d, fine=False, back=False):
    """A bar from a to b lying on a facade: `w` wide in it, standing `d` out (out: the way out there)."""
    ax = norm(sub(b, a)); s = norm(cross(out, ax)); o = norm(cross(ax, s))
    hs, od = mul(s, 0.5 * w), mul(o, d)
    A = [sub(a, hs), add(a, hs), add(add(a, hs), od), add(sub(a, hs), od)]
    B = [sub(b, hs), add(b, hs), add(add(b, hs), od), add(sub(b, hs), od)]
    poly(g, [A[3], A[2], B[2], B[3]], o, fine)
    poly(g, [A[1], A[2], B[2], B[1]], s, fine)
    poly(g, [A[0], A[3], B[3], B[0]], mul(s, -1), fine)
    if back: poly(g, [A[0], A[1], B[1], B[0]], mul(o, -1), fine)


# ------------------------------------------------------------------------------------------------ the lobbies
DOORS = []                                                # (the ways in of the design being made: where, which way out)


def lobby(P, h, core, glass='lob_glass', door_sides=(0.0, 0.5), seed=1):
    """A ground floor behind real glass: P the glass line, h its height, core (hx, hz) the lifts' block in the middle."""
    R = random.Random(seed)
    n = len(P)
    if K.LOD:
        wall_uv('glass_far', P, 0.0, h, 6.0, 0.0, 1.0)
        return
    hx, hz = core
    # the floor, polished; the ceiling, walnut battens' colour with a ring of light
    lid('floor', P, 0.03)
    with part('p'):
        lid('ceil', P, h, up=False)
        # the core: stone, a wide joint every 3 m, four lift doors to the south and the north
        for y0, y1 in ((0.0, 0.18), (0.18, h)):
            box('core' if y0 > 0 else 'metal_d', (-hx, y0, -hz), (hx, y1, hz), skip='yY')
        for z, s in ((hz, 1), (-hz, -1)):
            for i in range(4):
                x = (i - 1.5) * min(3.0, hx * 0.45)
                box('metal_b', (x - 0.85, 0.03, z), (x + 0.85, 2.72, z + 0.07 * s))
                box('metal_l', (x - 0.70, 0.03, z + 0.03 * s), (x - 0.015, 2.55, z + 0.09 * s)); box('metal_l', (x + 0.015, 0.03, z + 0.03 * s), (x + 0.70, 2.55, z + 0.09 * s))
                box('glow_in', (x + 0.93, 1.32, z), (x + 1.01, 1.44, z + 0.04 * s))
            # a wide art wall of light over the lifts
            box('glow_art', (-hx * 0.80, 3.6, z), (hx * 0.80, h - 1.6, z + 0.05 * s))
            for i in range(9):
                x = -hx * 0.80 + hx * 1.60 * i / 8
                box('metal_b', (x - 0.05, 3.5, z), (x + 0.05, h - 1.5, z + 0.16 * s))
        # light: thin rings in the ceiling
        for d in (1.6, 4.2):
            Q = offset(P, -d); Q2 = offset(P, -d - 0.16)
            for i in range(n):
                j = (i + 1) % n
                poly('glow_in', [at3(Q[i], h - 0.02), at3(Q[j], h - 0.02), at3(Q2[j], h - 0.02), at3(Q2[i], h - 0.02)], (0, -1, 0))
        # the desk, seats on a rug, plants
        for s in (1, -1):
            z = s * (hz + 5.2)
            box('desk', (-3.0, 0.03, z - 0.45), (3.0, 1.06, z + 0.45)); box('floor_d', (-3.1, 1.06, z - 0.55), (3.1, 1.12, z + 0.55))
            box('glow_in', (-2.9, 0.12, z + 0.46 * s), (2.9, 0.16, z + 0.47 * s))
            solid((-3.1, 0, z - 0.55), (3.1, 1.12, z + 0.55))
        for sx in (1, -1):
            x = sx * (hx + 4.4)
            box('rug', (x - 2.2, 0.03, -3.4), (x + 2.2, 0.05, 3.4))
            for sz in (-1, 1):
                z = 2.35 * sz
                box('sofa', (x - 1.5, 0.12, z - 0.42), (x + 1.5, 0.44, z + 0.42)); box('sofa', (x - 1.5, 0.44, z + 0.20 * sz), (x + 1.5, 0.82, z + 0.45 * sz))
                box('metal_d', (x - 1.4, 0.03, z - 0.36), (x + 1.4, 0.12, z + 0.36))
            box('floor_d', (x - 0.7, 0.30, -0.5), (x + 0.7, 0.36, 0.5)); box('metal_b', (x - 0.1, 0.05, -0.1), (x + 0.1, 0.30, 0.1))
            solid((x - 1.6, 0, -2.9), (x + 1.6, 0.8, 2.9))
        if not K.LOD:
            for sx in (1, -1):
                for sz in (1, -1):
                    x, z = sx * (hx + 1.0), sz * (hz + 1.2)
                    cyl('pot', (x, 0.03, z), (x, 0.72, z), 0.42, 14, 0.50)
                    K.P.col.append('pot fiddle %.2f 0.70 %.2f 0.40 in' % (x, z))
    solid((-hx, 0, -hz), (hx, h, hz))
    for sx in (1, -1):
        for sz in (1, -1): room_light(sx * (hx + 3.6), h - 1.3, sz * (hz + 3.2), 1.6)
    # the glass: panes 3 m wide between slim mullions; two of them are open: the way in
    L = [0.0]
    for i in range(n): L.append(L[-1] + math.dist(P[i], P[(i + 1) % n]))
    doors = [d * L[-1] for d in door_sides]
    cells = max(8, round(L[-1] / 3.0)); w = L[-1] / cells
    Q = resample(P, cells)
    for i in range(cells):
        a, b = Q[i], Q[(i + 1) % cells]
        s = (i + 0.5) * w
        open_ = min(min(abs(s - d), L[-1] - abs(s - d)) for d in doors) < 0.55 * w
        o = nrm(Q, i)
        m = norm((b[0] - a[0], 0.0, b[1] - a[1])); f = (-m[2], 0.0, m[0])
        y0 = 3.05 if open_ else 0.10
        with part('p'):
            quad(glass, at3(a, y0), at3(b, y0), at3(b, h), at3(a, h))
        beam('metal_d', at3(a, 0.0), at3(a, h), o, 0.09, 0.16, back=True)
        for y in ((3.05, 3.17), (h * 0.62, h * 0.62 + 0.07)) + (() if open_ else ((0.0, 0.10),)):
            beam('metal_d', at3(a, 0.5 * (y[0] + y[1])), at3(b, 0.5 * (y[0] + y[1])), f, y[1] - y[0], 0.10, back=True)
        if open_:
            # a bronze portal round the way in, with a canopy
            c = mid(a, b); c3 = (c[0], 0.0, c[1])
            DOORS.append((c3, f, h))
            for t, u in ((-0.5, 1), (0.5, -1)):
                e = add(c3, mul(m, t * w))
                beam('metal_b', e, add(e, (0, 3.2, 0)), f, 0.30, 0.55, back=True)
            pts = [add(add(c3, mul(m, x * (0.5 * w + 0.7))), mul(f, z)) for x, z in ((-1, -0.3), (1, -0.3), (1, 3.0), (-1, 3.0))]
            poly('metal_b', [add(p, (0, 3.42, 0)) for p in pts], (0, 1, 0)); poly('glow_soft', [add(p, (0, 3.22, 0)) for p in pts], (0, -1, 0))
            for k in range(4):
                a1, b1 = pts[k], pts[(k + 1) % 4]
                poly('metal_b', [add(a1, (0, 3.22, 0)), add(b1, (0, 3.22, 0)), add(b1, (0, 3.42, 0)), add(a1, (0, 3.42, 0))], sub(mul(add(a1, b1), 0.5), c3))
        else:
            lo = [min(a[0], b[0]) - 0.06, min(a[1], b[1]) - 0.06]; hi = [max(a[0], b[0]) + 0.06, max(a[1], b[1]) + 0.06]
            if max(hi[0] - lo[0], hi[1] - lo[1]) > 0.1:
                for k in range(3):      # (a slanting pane as three short boxes: a walker is not stopped before the glass)
                    p, q = lerp2(a, b, k / 3), lerp2(a, b, (k + 1) / 3)
                    solid((min(p[0], q[0]) - 0.05, 0, min(p[1], q[1]) - 0.05), (max(p[0], q[0]) + 0.05, h, max(p[1], q[1]) + 0.05), see=True)


def up_light(p, d, k, inner, outer, reach):
    """A lamp that washes a facade at night: from p along d, a cone of inner / outer degrees, `reach` metres."""
    if K.LOD == 0: K.P.col.append('lightin %.2f %.2f %.2f %.2f spot %.3f %.3f %.3f %g %g night reach %g warm' % (*p, k, *norm(d), inner, outer, reach))


def lerp2(a, b, t): return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)


def roof(P, y, g='roof', wall=1.3):
    """A flat roof with its parapet and what stands on it."""
    lid(g, P, y)
    if K.LOD > 1: return
    band('metal_d', P, y - 0.05, y + wall, 0.0, -0.35, top=True, bottom=False)
    I = offset(P, -0.35)
    for i in range(len(I)):
        j = (i + 1) % len(I)
        quad('metal_d', at3(I[j], y), at3(I[i], y), at3(I[i], y + wall), at3(I[j], y + wall))


def plant_room(hx, hz, y, h):
    box('louvre', (-hx, y, -hz), (hx, y + h, hz), skip='y')
    if K.LOD: return
    for i in range(int(h / 0.45)):
        yy = y + 0.2 + i * 0.45
        for s in (1, -1):
            box('metal_d', (-hx, yy, s * hz), (hx, yy + 0.12, s * (hz + 0.14)), fine=True); box('metal_d', (s * hx, yy, -hz), (s * (hx + 0.14), yy + 0.12, hz), fine=True)
    for x in (-0.5, 0.5):
        cyl('metal_l', (x * hx, y + h, 0), (x * hx, y + h + 1.4, 0), min(hx, hz) * 0.42, 16); cyl('metal_d', (x * hx, y + h + 1.4, 0), (x * hx, y + h + 1.45, 0), min(hx, hz) * 0.36, 16)


def mast(x, z, y0, y1, r=0.5):
    cyl('metal_l', (x, y0, z), (x, y0 + 0.55 * (y1 - y0), z), r, 10 if not K.LOD else 5, r * 0.55, caps=False)
    cyl('metal_l', (x, y0 + 0.55 * (y1 - y0), z), (x, y1, z), r * 0.5, 8 if not K.LOD else 4, 0.06, caps=False)
    if K.LOD < 2:
        for y in (y1, y0 + 0.55 * (y1 - y0)): box('warn', (x - 0.22, y, z - 0.22), (x + 0.22, y + 0.4, z + 0.22))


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
    # the foot: slim round columns under the first deck, shops' glass behind
    C = resample(offset(S, 0.6), 22)
    for p in C:
        cyl('column', (p[0], 0, p[1]), (p[0], base - 0.3, p[1]), 0.34, 12 if K.LOD == 0 else 4, caps=False)
        if K.LOD == 0: solid((p[0] - 0.35, 0, p[1] - 0.35), (p[0] + 0.35, 4, p[1] + 0.35))
    lid('soffit', S, base - 0.3, up=False)
    lobby(offset(resample(S, 24), -2.2), base - 0.5, (10.0, 3.2), door_sides=(0.0, 0.5), seed=5)
    if K.LOD == 0: solid((-hx, base, -hz), (hx, top, hz))


def leaves(c, y, seed):
    """Something green in a balcony's planter: a few blades and leaves of its own (the garden's plants would be thousands)."""
    if K.LOD: return
    R = random.Random(seed * 131 + 7)
    with part('p'):
        for i in range(16):
            a = R.random() * TAU; l = 0.28 + 0.42 * R.random(); x, z = c[0] + (R.random() - 0.5) * 0.9, c[1] + (R.random() - 0.5) * 0.9 * 0.4
            h = 0.25 + 0.55 * R.random(); w = 0.07 + 0.09 * R.random()
            t = (x + math.cos(a) * l * 0.6, y + h, z + math.sin(a) * l * 0.6); s = (-math.sin(a) * w, 0, math.cos(a) * w)
            b = (x, y, z); m = add(mul(add(b, t), 0.5), (0, 0.10, 0))
            for q in (1, -1):
                tri('leaf', b, add(m, mul(s, q)), t) if q > 0 else tri('leaf', b, t, add(m, mul(s, q)))
                tri('leaf', b, t, add(m, mul(s, q))) if q > 0 else tri('leaf', b, add(m, mul(s, q)), t)


# ------------------------------------------------------------------------------------------------ the block
SITES = {'twist': (-46.0, 44.0), 'lattice': (54.0, 44.0), 'lantern': (52.0, -52.0), 'waves': (-50.0, -58.0)}      # (as in place.pkg)
FOOT = {'twist': (24.0, 24.0), 'lattice': (26.0, 19.0), 'lantern': (26.0, 26.0), 'waves': (31.0, 15.0)}      # (half the ground each covers)
KERB = 107.5                                              # the kerb's line; the street lies outside it (highmill.roads)
BENCHES = (-5, -3, 0, 1, 3, 4, 5)                         # (which bands of the paving have one, either side of the pool)
BEDS = ((-20.0, -30.0, 7.0, 16.0, 'mixed'), (24.0, -8.0, 7.0, 16.0, 'grass'), (-84.0, 4.0, 18.0, 9.0, 'mixed'), (86.0, -2.0, 16.0, 9.0, 'grass'), (-88.0, 84.0, 14.0, 10.0, 'mixed'), (88.0, 84.0, 14.0, 9.0, 'mixed'), (-10.0, 92.0, 34.0, 6.0, 'grass'))


def block():
    """The paving, the kerbs, a long pool down the middle, trees, benches, lamps."""
    S = rounded(KERB, KERB, 13.5, 8 if K.LOD == 0 else 3)
    pool = (-6.0, -66.0, 10.0, 62.0)                      # x0 z0 x1 z1
    x0, z0, x1, z1 = pool
    if K.LOD:
        lid('pave', S, 0.0)
        poly('water', [(x0, 0.10, z0), (x1, 0.10, z0), (x1, 0.10, z1), (x0, 0.10, z1)], (0, 1, 0))
        return
    # the paving: large slabs, a hole where the pool is; a band of darker stone along the kerb and round the pool
    I = offset(S, -0.40); W = offset(S, -5.2)
    for i in range(len(S)):
        j = (i + 1) % len(S)
        poly('kerb', [at3(S[i], 0.0), at3(S[j], 0.0), at3(I[j], 0.0), at3(I[i], 0.0)], (0, 1, 0))
        quad('kerb', at3(S[i], -0.60), at3(S[j], -0.60), at3(S[j], 0.0), at3(S[i], 0.0))
        poly('walk', [at3(I[i], 0.0), at3(I[j], 0.0), at3(W[j], 0.0), at3(W[i], 0.0)], (0, 1, 0))
    # inside the walk: slabs between bands of dark stone, the bands on the pool's rim
    paving(W, pool)
    solid((-KERB, -0.6, -KERB + 13), (KERB, 0.0, KERB - 13)); solid((-KERB + 13, -0.6, -KERB), (KERB - 13, 0.0, KERB))
    nograss(-KERB, -KERB, KERB, KERB)
    # the pool: a rim to sit on, the water, a bridge across, stepping plates, jets that stand still in the picture: light under the water
    e = 0.55
    box('floor_d', (x0 - e, 0, z0 - e), (x0, 0.44, z1 + e)); box('floor_d', (x1, 0, z0 - e), (x1 + e, 0.44, z1 + e))
    box('floor_d', (x0, 0, z0 - e), (x1, 0.44, z0)); box('floor_d', (x0, 0, z1), (x1, 0.44, z1 + e))
    solid((x0 - e, 0, z0 - e), (x0, 0.44, z1 + e)); solid((x1, 0, z0 - e), (x1 + e, 0.44, z1 + e)); solid((x0, 0, z0 - e), (x1, 0.44, z0)); solid((x0, 0, z1), (x1, 0.44, z1 + e))
    poly('water', [(x0, 0.30, z0), (x1, 0.30, z0), (x1, 0.30, z1), (x0, 0.30, z1)], (0, 1, 0))
    solid((x0, -0.5, z0), (x1, 0.05, z1))
    for zz in (-12.0, 20.0):                              # two bridges
        box('deck', (x0 - 2.6, 0.44, zz - 2.2), (x1 + 2.6, 0.60, zz + 2.2)); solid((x0 - e - 0.4, 0.0, zz - 2.2), (x1 + e + 0.4, 0.60, zz + 2.2))
        for s in (1, -1):
            box('deck', (x0 - 2.6 if s < 0 else x1 + 1.6, 0.0, zz - 2.2), (x0 - 1.6 if s < 0 else x1 + 2.6, 0.30, zz + 2.2))
            solid((x0 - 2.6 if s < 0 else x1 + e, 0.0, zz - 2.2), (x0 - e if s < 0 else x1 + 2.6, 0.30, zz + 2.2))
            box('led', (x0 - 2.0, 0.40, zz + s * 2.21), (x1 + 2.0, 0.43, zz + s * 2.24))
    # lines of light along the rim, under its edge
    for x, s in ((x0 - e, -1), (x1 + e, 1)): box('led', (x, 0.05, z0), (x + 0.02 * s, 0.09, z1))
    # a sculpture at the south end: three leaning blades of polished steel
    for k in range(3):
        a = TAU * k / 3 + 0.4; cx, cz = 2.0, 76.0
        p = [(cx + 3.0 * math.cos(a), 0.0, cz + 3.0 * math.sin(a)), (cx + 1.6 * math.cos(a + 0.9), 0.0, cz + 1.6 * math.sin(a + 0.9))]
        t = (cx + 0.9 * math.cos(a + 2.4), 15.0 + 2.0 * k, cz + 0.9 * math.sin(a + 2.4))
        th = norm(cross(sub(p[1], p[0]), sub(t, p[0]))); q = mul(th, 0.22)
        A, B = [add(v, q) for v in (p[0], p[1], t)], [sub(v, q) for v in (p[0], p[1], t)]
        poly('polish', A, th); poly('polish', B, mul(th, -1))
        for i in range(3):
            j = (i + 1) % 3; mm = sub(mul(add(A[i], A[j]), 0.5), mul(add(add(A[0], A[1]), A[2]), 1 / 3))
            poly('polish', [A[i], A[j], B[j], B[i]], mm)
        up_light((cx + 5.0 * math.cos(a + 0.45), 0.2, cz + 5.0 * math.sin(a + 0.45)), (-math.cos(a + 0.45) * 0.55, 1.0, -math.sin(a + 0.45) * 0.55), 1.4, 14, 30, 26)
        solid((min(p[0][0], p[1][0]) - 0.3, 0, min(p[0][2], p[1][2]) - 0.3), (max(p[0][0], p[1][0]) + 0.3, 5, max(p[0][2], p[1][2]) + 0.3))
    cyl('floor_d', (2.0, 0.0, 76.0), (2.0, 0.16, 76.0), 4.6, 32)
    # trees: two rows along the pool in square beds, and along the four walks
    trees = [(x, z) for x in (x0 - 6.5, x1 + 6.5) for z in (-2.0 + PITCH * (k + 0.5) for k in range(-6, 6))]
    walk = [(s * (KERB - 3.0), t) for s in (1, -1) for t in range(-84, 85, 14)] + [(t, s * (KERB - 3.0)) for s in (1, -1) for t in range(-84, 85, 14) if not (s < 0 and abs(t - 2) < 9)]
    R = random.Random(11)
    for i, (x, z) in enumerate(trees + walk):
        a = 1.1 if i < len(trees) else 0.8
        for lo, hi in (((-a, -a), (a, -a + 0.12)), ((-a, a - 0.12), (a, a)), ((-a, -a), (-a + 0.12, a)), ((a - 0.12, -a), (a, a))):
            box('metal_d', (x + lo[0], 0.0, z + lo[1]), (x + hi[0], 0.05, z + hi[1]), fine=True)
        poly('soil', [(x - a, 0.012, z - a), (x + a, 0.012, z - a), (x + a, 0.012, z + a), (x - a, 0.012, z + a)], (0, 1, 0), True)
        K.P.col.append('plant %s %.2f 0.01 %.2f %.1f out' % (('aspen', 'mountain_birch')[i % 2] if i < len(trees) else ('beech', 'rowan', 'alder')[i % 3], x, z, 7.5 + 2.5 * R.random()))
        solid((x - 0.16, 0, z - 0.16), (x + 0.16, 3, z + 0.16))
    # benches between the trees: a long block of stone, a wooden seat on it
    for x, s in ((x0 - 6.5, 1), (x1 + 6.5, -1)):
        for z in (-2.0 + PITCH * k for k in BENCHES):
            box('floor_d', (x - 0.26, 0, z - 1.5), (x + 0.26, 0.38, z + 1.5)); box('deck', (x - 0.34, 0.38, z - 1.7), (x + 0.34, 0.46, z + 1.7))
            solid((x - 0.34, 0, z - 1.7), (x + 0.34, 0.46, z + 1.7))
            box('led', (x + 0.27 * s, 0.06, z - 1.45), (x + 0.28 * s, 0.09, z + 1.45), fine=True)
    # beds of grass and low hedge at the towers' corners
    for x, z, w, d, k in BEDS:
        a = (x - w / 2, z - d / 2, x + w / 2, z + d / 2)
        box('planter', (a[0], 0, a[1]), (a[2], 0.48, a[3])); box('soil', (a[0] + 0.25, 0.48, a[1] + 0.25), (a[2] - 0.25, 0.50, a[3] - 0.25))
        solid((a[0], 0, a[1]), (a[2], 0.48, a[3]))
        bed(a, k)
    # lamps: slim posts with an arm on the walks, lower ones in the square
    posts = [(s * (KERB - 1.2), t, 1) for s in (1, -1) for t in range(-77, 78, 28)] + [(t, s * (KERB - 1.2), 1) for s in (1, -1) for t in range(-77, 78, 28)] + \
            [(x, z, 0) for x in (x0 - 3.4, x1 + 3.4) for z in (-48, -24, 8, 36, 60)] + \
            [(2.0 + s * (8.97 + PITCH * k) + 0.9, -2.0 + PITCH * j + 0.9, 0) for s in (1, -1) for k in (2, 5, 8) for j in (-8, -5, -2, 1, 4, 7)
             if clear_of(2.0 + s * (8.97 + PITCH * k) + 0.9, -2.0 + PITCH * j + 0.9)]
    for x, z, tall in posts:
        h = 7.2 if tall else 3.9
        o = (math.copysign(1, x), 0) if abs(x) > abs(z) else (0, math.copysign(1, z))
        cyl('metal_d', (x, 0, z), (x, h, z), 0.075 if tall else 0.05, 8, 0.05 if tall else 0.045); cyl('metal_d', (x, 0, z), (x, 0.5, z), 0.13, 8, 0.11)
        if tall:
            for s in (1, -0.7):
                a, b = (x, h - 0.05, z), (x + o[0] * 2.1 * s, h + 0.12, z + o[1] * 2.1 * s)
                cyl('metal_d', a, b, 0.045, 6, 0.035)
                c = (x + o[0] * 1.75 * s, h + 0.06, z + o[1] * 1.75 * s); q = (0.48, 0.13) if o[0] else (0.13, 0.48)
                box('metal_d', (c[0] - q[0], h + 0.10, c[2] - q[1]), (c[0] + q[0], h + 0.19, c[2] + q[1])); box('lamp', (c[0] - q[0] + 0.03, h + 0.07, c[2] - q[1] + 0.03), (c[0] + q[0] - 0.03, h + 0.10, c[2] + q[1] - 0.03))
            light(x + o[0] * 1.5, h - 0.1, z + o[1] * 1.5)
        else:
            cyl('lamp', (x, h - 0.75, z), (x, h - 0.05, z), 0.085, 10); cyl('metal_d', (x, h - 0.05, z), (x, h + 0.02, z), 0.11, 10); light(x, h - 0.35, z)
        solid((x - 0.12, 0, z - 0.12), (x + 0.12, h, z + 0.12))
    # bollards where the avenue from the main road comes in
    for i in range(9):
        x = -10.0 + 3.0 * i
        cyl('metal_l', (x, 0, -98.0), (x, 0.92, -98.0), 0.09, 10); cyl('led', (x, 0.78, -98.0), (x, 0.82, -98.0), 0.094, 10, caps=False); solid((x - 0.1, 0, -98.1), (x + 0.1, 0.92, -97.9))


def clear_of(x, z, e=1.6):
    """Open paving: not under a tower, in a bed, on the walk along the street."""
    if max(abs(x), abs(z)) > KERB - 6.0 or math.hypot(x - 2.0, z - 76.0) < 5.0 + e: return False
    if any(abs(x - SITES[n][0]) < a[0] + e and abs(z - SITES[n][1]) < a[1] + e for n, a in FOOT.items()): return False
    return not any(abs(x - b[0]) < b[2] / 2 + e and abs(z - b[1]) < b[3] / 2 + e for b in BEDS)


def bed(a, k):
    """A bed planted as a city gardener does: drifts of one kind, shrub by shrub, no soil to be seen; a clipped edge round the grasses."""
    R = random.Random(int(a[0] * 7 + a[1] * 13)); g = 0.78
    nx, nz = int((a[2] - a[0] - 0.7) / g), int((a[3] - a[1] - 0.7) / g)
    for i in range(nx + 1):
        for j in range(nz + 1):
            rim = i in (0, nx) or j in (0, nz)
            x = a[0] + 0.35 + (a[2] - a[0] - 0.7) * i / nx; z = a[1] + 0.35 + (a[3] - a[1] - 0.7) * j / nz
            if not rim: x += (R.random() - 0.5) * 0.4; z += (R.random() - 0.5) * 0.4
            d = math.sin(x * 0.42 + 1.1) * math.cos(z * 0.36) + (R.random() - 0.5) * 0.35
            kind, h = ('boxwood', 0.62) if rim and k == 'grass' else ('grass', 0.80 + 0.35 * R.random()) if d > (-0.35 if k == 'grass' else 0.15) else ('boxball', 0.55 + 0.30 * R.random())
            K.P.col.append('plant %s %.2f 0.49 %.2f %.2f out' % (kind, x, z, h))


PITCH = 10.825                                            # metres from band to band of the square's paving


def paving(P, pool):
    """The square: a grid of dark bands (its middle lines run by the pool's rim), slabs between, all cut by the walk's edge."""
    def clip(Q, f):
        out = []
        for i in range(len(Q)):
            a, b = Q[i], Q[(i + 1) % len(Q)]; fa, fb = f(a), f(b)
            if fa >= 0: out.append(a)
            if (fa >= 0) != (fb >= 0): out.append(lerp2(a, b, fa / (fa - fb)))
        return out
    c = (2.0, -2.0); h = 0.42
    def lines(m, half):                                   # (the bands' middles, both ways from the pool's own two)
        L = [m + s * (half + PITCH * k) for s in (1, -1) for k in range(12)]
        return sorted(L)
    X = lines(c[0], 8.97)
    Z = sorted(c[1] + PITCH * k for k in range(-13, 14))
    def cuts(L):                                          # (strips: a band, a field, a band ..)
        out = []
        for a, b in zip(L, L[1:]): out += [(a - h, a + h, True), (a + h, b - h, False)]
        return out
    lim = max(abs(p[0]) for p in P)
    x0, z0, x1, z1 = pool
    for xa, xb, bx in cuts(X):
        if xb < -lim or xa > lim: continue
        col = clip(clip(P, lambda p: p[0] - xa), lambda p: xb - p[0])
        if len(col) < 3: continue
        for za, zb, bz in cuts(Z):
            if zb < -lim or za > lim: continue
            if xa >= x0 - 0.7 and xb <= x1 + 0.7 and za >= z0 - 0.7 and zb <= z1 + 0.7: continue      # (the pool)
            q = clip(clip(col, lambda p: p[1] - za), lambda p: zb - p[1])
            if len(q) >= 3: lid('band' if bx or bz else 'pave', q, 0.0)


def nav():
    """Who walks the square: its ways are the paving's bands, the towers' doors are where they live, benches, bridges."""
    out = ["# Who lives and walks here (made by tools/planet/make_highmill.py nav; docs/systems/hosting-a-sector.md \"Its people\")."]
    X = sorted(2.0 + s * (8.97 + PITCH * k) for s in (1, -1) for k in range(10)); Z = [-2.0 + PITCH * k for k in range(-10, 11)]
    beds = [(x - w / 2, z - d / 2, x + w / 2, z + d / 2) for x, z, w, d, k in BEDS]
    def free(x, z, e=0.6):
        if max(abs(x), abs(z)) > KERB - 5.6: return False
        if any(abs(x - SITES[n][0]) < a[0] + e and abs(z - SITES[n][1]) < a[1] + e for n, a in FOOT.items()): return False
        if any(b[0] - e < x < b[2] + e and b[1] - e < z < b[3] + e for b in beds): return False
        if -9.2 < x < 13.2 and any(abs(z - zz) < 2.2 + e for zz in (-12.0, 20.0)): return False      # (under the bridges' ends)
        return math.hypot(x - 2.0, z - 76.0) > 5.0 + e
    N = {}
    def node(n, x, y, z): out.append('node %s %.2f %.2f %.2f' % (n, x, y, z)); N[n] = (x, z)
    def link(a, b): out.append('link %s %s' % (a, b))
    for i, x in enumerate(X):
        for j, z in enumerate(Z):
            if free(x, z): node('g%d_%d' % (i, j), x, 0.0, z)
    for i, x in enumerate(X):
        for j, z in enumerate(Z):
            a = 'g%d_%d' % (i, j)
            if a not in N: continue
            for b in ('g%d_%d' % (i + 1, j), 'g%d_%d' % (i, j + 1)):
                if b in N and all(free(*lerp2(N[a], N[b], t / 16)) for t in range(17)) and not (min(N[a][0], N[b][0]) < 2 < max(N[a][0], N[b][0]) and -67 < z < 63): link(a, b)
    grid = dict(N)
    def nearest(p, ok=lambda q: True):
        return min((n for n in grid if ok(grid[n])), key=lambda n: math.dist(grid[n], p))
    for k, zz in enumerate((-12.0, 20.0)):               # the bridges: a step, the deck, a step
        P = [(-10.2, 0.0), (-8.1, 0.30), (-6.9, 0.60), (10.9, 0.60), (12.1, 0.30), (14.2, 0.0)]
        for i, (x, y) in enumerate(P):
            node('b%d_%d' % (k, i), x, y, zz)
            if i: link('b%d_%d' % (k, i - 1), 'b%d_%d' % (k, i))
        link(nearest((-17.8, zz), lambda q: q[0] < -10.5), 'b%d_0' % k); link(nearest((21.8, zz), lambda q: q[0] > 14.5), 'b%d_5' % k)
    p = 0
    for name in ('twist', 'lattice', 'lantern', 'waves'):  # the doors
        K.begin(name); K.LOD = 0; K.SET = 's'; DOORS.clear(); globals()[name]()
        sx, sz = SITES[name]
        for c, f, h in list(DOORS):
            x, z = sx + c[0], sz + c[2]
            node('d%d' % p, x + f[0] * 1.6, 0.03, z + f[2] * 1.6)
            e = (x + f[0] * 9.0, z + f[2] * 9.0)
            a = nearest(e); node('e%d' % p, e[0], 0.0, e[1]); link('d%d' % p, 'e%d' % p); link('e%d' % p, a)
            out.append('spot porch%d %.2f 0.03 %.2f %.2f' % (p, x + f[0] * 0.9, z + f[2] * 0.9, math.atan2(f[0], -f[2]))); p += 1
    out.append('villagers 34')
    for x, s in ((-12.5, 1), (16.5, -1)):                 # the benches by the pool
        for k in BENCHES:
            z = -2.0 + PITCH * k; n = 's%d_%d' % (s + 1, k + 9)
            node(n, x + 1.1 * s, 0.0, z); link(n, nearest((x + 5.5 * s, z)))
            for d in (-0.85, 0.75): out.append('seat bench %.2f 0.46 %.2f %.2f' % (x + 0.02 * s, z + d, 1.57 if s > 0 else 4.71))
    out += ['spot sweep %.2f 0 %.2f 0' % p for p in ((-28.6, 8.8), (32.6, -78.0))]
    for x, z in ((21.8, 9.0), (-17.8, -45.3), (10.97, 73.8), (-28.6, 84.6), (32.6, 84.6)):      # where they stand and talk
        for a in (0.3, 2.4, 4.5): out.append('spot group %.2f 0 %.2f %.2f' % (x + 0.65 * math.sin(a), z - 0.65 * math.cos(a), a + math.pi))
    out += ['spot dogwalk %.2f 0 %.2f 0' % p for p in ((-93.0, -10.0), (86.0, 20.0))]
    open(os.path.join(OUT, 'highmill.nav'), 'w', newline='\n').write('\n'.join(out) + '\n')
    print('nav        %d nodes, %d doors' % (len(N), p))


def make(name, f):
    K.begin(name)
    for lod in (0, 1, 2):
        K.LOD = lod; K.SET = 's'
        f()
    K.LOD = 0
    K.write_mesh(os.path.join(OUT, name + '.mesh'), sorted(K.P.G.items()))
    with open(os.path.join(OUT, name + '.col'), 'w', newline='\n') as h:
        h.write('# %s: in its own frame (tools/planet/make_highmill.py)\n' % name + '\n'.join(K.P.col) + '\n')
    n = {}
    for g, v in K.P.G.items(): n[g.split('.')[0]] = n.get(g.split('.')[0], 0) + len(v) // 3
    print('%-10s' % name, ' '.join('%s %d' % kv for kv in sorted(n.items())), '| %d lines of sidecar, %.1f MB' % (len(K.P.col), os.path.getsize(os.path.join(OUT, name + '.mesh')) / 1e6))


if __name__ == '__main__':
    want = [a for a in sys.argv[1:] if a in globals()] or ['twist', 'lattice', 'lantern', 'waves', 'block', 'nav']
    for w in want: make(w, globals()[w]) if w != 'nav' else nav()

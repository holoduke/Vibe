# HIGHMILL'S GENERATOR, the shared part (make_highmill.py): glass that counts its bays and storeys, belts, beams, roofs, the lobbies.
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
    return (-d[1] / l, d[0] / l)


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


def cloth(g, pts, n, t=0.012):
    """A thin thing seen from both sides (cloth, a chair's shell): two faces a finger apart - on one another, the loader's coarser levels would take them for nothing."""
    n = norm(n); poly(g, pts, n); poly(g, [sub(p, mul(n, t)) for p in pts], mul(n, -1))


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
        import highmill_lobby; highmill_lobby.furnish(h, core, seed)      # (the lifts, the art over them, the desk, where one waits)
        # light: thin rings in the ceiling
        for d in (1.6, 4.2):
            Q = offset(P, -d); Q2 = offset(P, -d - 0.16)
            for i in range(n):
                j = (i + 1) % n
                poly('glow_in', [at3(Q[i], h - 0.02), at3(Q[j], h - 0.02), at3(Q2[j], h - 0.02), at3(Q2[i], h - 0.02)], (0, -1, 0))
    solid((-hx, 0, -hz), (hx, h, hz))
    y = min(h - 1.3, 4.9)                                 # (where its lamps hang: over the desks, in the rings over the seats; under a ceiling 12 m up they lit nothing)
    for s in (1, -1): room_light(s * (hx + 4.0), y, 0.0, 1.7, down=True); room_light(0.0, y, s * (hz + 4.4), 1.7, down=True)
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
            poly('metal_b', [add(p, (0, 3.42, 0)) for p in pts], (0, 1, 0)); poly('ceil', [add(p, (0, 3.22, 0)) for p in pts], (0, -1, 0))
            with part('p'):                               # (lines of light under it, one round its edge)
                q = lambda x, z, y: add(add(add(c3, mul(m, x * (0.5 * w + 0.7))), mul(f, z)), (0, y, 0))
                for x in (-0.72, -0.24, 0.24, 0.72): beam('led', q(x, -0.1, 3.212), q(x, 2.8, 3.212), (0, -1, 0), 0.05, 0.02)
                for a1, b1 in (((-1, 3.0), (1, 3.0)), ((-1, -0.3), (-1, 3.0)), ((1, 3.0), (1, -0.3))): beam('neon_' + 'camvcgam'[seed % 8], q(*a1, 3.25), q(*b1, 3.25), f if a1[1] == b1[1] else mul(m, a1[0]), 0.035, 0.02)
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

# THE BUS STATION'S BUILDINGS (2026-12-27, the owner: "improve the quality of the bus station buildings. High polygons. Textures etc."):
# run by make_air_gate.py, in its names (G, col, rbox, box, cyl, Screen, PT, LIGHTS ...). Roofs of oak slats on glulam ribs and cast steel
# trees under standing-seam zinc, glass halls with moulded seats, a coffee point, machines, benches, granite kerbs of single stones.
# Pictures: make_station_tex.py (texture slots kTexBusStation). A group `<material>@<m>` is fine detail: it goes into station.mesh, read
# and drawn only that near (place.pkg `detail fine`); without it everything still stands: what it lies on is in gate.mesh.
import random
from mathutils.geometry import tessellate_polygon

SLAB, KERBS, TERR, OAK, BACK, ZINC, TRIM, INOX, SHEET, GLOWS, LEATHER, RUBBER, CERAM = 'b_slab', 'b_kerb', 'b_terrazzo', 'b_oak', 'b_back', 'b_zinc', 'b_trim', 'b_inox', 'b_sheet', 'b_lit', 'b_leather', 'b_rubber', 'b_ceramic'
RND = random.Random(27)
UP = Vector((0.0, 0.0, 1.0))


# ================================================================== shapes
def face(g, P, N, U):
    """A convex face with its own normals and texture; its winding follows the normals."""
    P = [Vector(p) for p in P]; N = [Vector(n) for n in N]
    for i in range(1, len(P) - 1):
        f = (P[i] - P[0]).cross(P[i + 1] - P[0])
        if f.length < 1e-11: continue
        t = (0, i, i + 1) if f.dot(N[0] + N[i] + N[i + 1]) > 0.0 else (0, i + 1, i)
        G.setdefault(g, []).extend([(P[k], N[k].normalized(), U[k]) for k in t])


def section(w, h, r=0.0, n=3):
    """A bar's section, w across and h high: edges ((a, b), (a, b), normal, normal), its corners round when r > 0."""
    if r <= 0.0:
        c = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)]
        return [(c[i], c[(i + 1) % 4], q, q) for i, q in enumerate(((0, -1), (1, 0), (0, 1), (-1, 0)))]
    r = min(r, 0.499 * min(w, h)); V = []
    for cx, cy, a0 in ((w / 2 - r, -h / 2 + r, -90), (w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180)):
        for k in range(n + 1): a = math.radians(a0 + 90.0 * k / n); V.append(((cx + r * math.cos(a), cy + r * math.sin(a)), (math.cos(a), math.sin(a))))
    return [(V[i][0], V[(i + 1) % len(V)][0], V[i][1], V[(i + 1) % len(V)][1]) for i in range(len(V)) if math.hypot(V[i][0][0] - V[(i + 1) % len(V)][0][0], V[i][0][1] - V[(i + 1) % len(V)][0][1]) > 1e-6]


def round_section(n=16): return [((math.cos(TAU * i / n), math.sin(TAU * i / n)), (math.cos(TAU * (i + 1) / n), math.sin(TAU * (i + 1) / n)), (math.cos(TAU * i / n), math.sin(TAU * i / n)), (math.cos(TAU * (i + 1) / n), math.sin(TAU * (i + 1) / n))) for i in range(n)]


def sweep(g, path, sec, up=UP, size=None, caps=True, uv=(0.0, 0.0)):
    """A section drawn along a path; size: its scale (or two: across, up) at every point. Grain and length run along the texture's v."""
    P = [Vector(p) for p in path]; up = Vector(up); F = []; run = 0.0
    for i, p in enumerate(P):
        t = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized(); s = t.cross(up)
        if s.length < 1e-3: s = F[-1][0].copy() if F else t.cross(Vector((0.0, 1.0, 0.0)))
        s.normalize(); u = s.cross(t).normalized()
        if i: run += (p - P[i - 1]).length
        q = size[i] if size else 1.0; F.append((s, u, q if isinstance(q, tuple) else (q, q), run, t))
    at = lambda i, c: P[i] + F[i][0] * (c[0] * F[i][2][0]) + F[i][1] * (c[1] * F[i][2][1]); nr = lambda i, n: F[i][0] * n[0] + F[i][1] * n[1]
    per = 0.0
    for a, b, na, nb in sec:
        l = math.hypot(b[0] - a[0], b[1] - a[1]) * (max(F[0][2]) if size else 1.0); u0, u1 = uv[0] + per, uv[0] + per + l; per += l
        for i in range(len(P) - 1): face(g, (at(i, a), at(i, b), at(i + 1, b), at(i + 1, a)), (nr(i, na), nr(i, nb), nr(i + 1, nb), nr(i + 1, na)), ((u0, uv[1] + F[i][3]), (u1, uv[1] + F[i][3]), (u1, uv[1] + F[i + 1][3]), (u0, uv[1] + F[i + 1][3])))
    if caps:
        for i, s in ((0, -1.0), (len(P) - 1, 1.0)):
            ring = [at(i, e[0]) for e in sec]; face(g, ring, [F[i][4] * s] * len(ring), [(uv[0] + e[0][0], uv[1] + e[0][1]) for e in sec])


def tube(g, path, r, n=16, caps=True):
    sweep(g, path, round_section(n), size=list(r) if isinstance(r, (list, tuple)) else [r] * len(path), caps=caps)


def bow(a, b, c, n=12):
    """From a to c, drawn towards b."""
    a, b, c = Vector(a), Vector(b), Vector(c); return [a * (1 - t) ** 2 + b * (2 * t * (1 - t)) + c * t * t for t in (i / n for i in range(n + 1))]


def bent(P, r, n=6):
    """The path P with its corners rounded."""
    P = [Vector(p) for p in P]; out = [P[0]]
    for a, b, c in zip(P, P[1:], P[2:]):
        q = min(r, 0.49 * (a - b).length, 0.49 * (c - b).length); out += bow(b + (a - b).normalized() * q, b, b + (c - b).normalized() * q, n)
    return out + [P[-1]]


def lathe(g, prof, x, y, n=32):
    """Turned about the upright through (x, y): prof (radius, height) from the foot up; a point given twice is a sharp edge."""
    S = []
    for i, (r, z) in enumerate(prof):
        a = prof[i - 1] if i and prof[i - 1] != (r, z) else (r, z); b = prof[i + 1] if i + 1 < len(prof) and prof[i + 1] != (r, z) else (r, z)
        d = (b[0] - a[0], b[1] - a[1]); l = math.hypot(*d) or 1.0; S.append((d[1] / l, -d[0] / l))
    for i in range(len(prof) - 1):
        (r0, z0), (r1, z1) = prof[i], prof[i + 1]
        if abs(r0 - r1) + abs(z0 - z1) < 1e-7: continue
        for k in range(n):
            c0, s0, c1, s1 = math.cos(TAU * k / n), math.sin(TAU * k / n), math.cos(TAU * (k + 1) / n), math.sin(TAU * (k + 1) / n); nn = lambda q, c, s: (q[0] * c, q[0] * s, q[1])
            face(g, ((x + r0 * c0, y + r0 * s0, z0), (x + r0 * c1, y + r0 * s1, z0), (x + r1 * c1, y + r1 * s1, z1), (x + r1 * c0, y + r1 * s0, z1)), (nn(S[i], c0, s0), nn(S[i], c1, s1), nn(S[i + 1], c1, s1), nn(S[i + 1], c0, s0)),
                 ((r0 * TAU * k / n, z0), (r0 * TAU * (k + 1) / n, z0), (r1 * TAU * (k + 1) / n, z1), (r1 * TAU * k / n, z1)))


def plate(g, outline, at, t, uv=(0.0, 0.0)):
    """A flat shape with an outline of (a, b) pairs, t thick: at(a, b, c) places it, c across its thickness."""
    V = [Vector((p[0], p[1], 0.0)) for p in outline]; n = len(V); T = tessellate_polygon([V]); area = sum(V[i].x * V[(i + 1) % n].y - V[(i + 1) % n].x * V[i].y for i in range(n)); s = 1.0 if area > 0 else -1.0
    ax = Vector(at(0, 0, 1)) - Vector(at(0, 0, 0)); ea, eb = Vector(at(1, 0, 0)) - Vector(at(0, 0, 0)), Vector(at(0, 1, 0)) - Vector(at(0, 0, 0))
    for c, k in ((t / 2, 1.0), (-t / 2, -1.0)):
        for tr in T: face(g, [at(V[i].x, V[i].y, c) for i in tr], [ax * k] * 3, [(uv[0] + V[i].x, uv[1] + V[i].y) for i in tr])
    for i in range(n):
        a, b = V[i], V[(i + 1) % n]; d = (b - a).normalized(); nm = (ea * d.y - eb * d.x) * s
        face(g, (at(a.x, a.y, -t / 2), at(b.x, b.y, -t / 2), at(b.x, b.y, t / 2), at(a.x, a.y, t / 2)), [nm] * 4, ((0, 0), ((b - a).length, 0), ((b - a).length, t), (0, t)))


def spline(P, n):
    """Through the points P, n steps a span."""
    P = [Vector(p) for p in P]; Q = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]; out = []
    for i in range(1, len(Q) - 2):
        for k in range(n): t = k / n; out.append(0.5 * (2 * Q[i] + (Q[i + 1] - Q[i - 1]) * t + (2 * Q[i - 1] - 5 * Q[i] + 4 * Q[i + 1] - Q[i + 2]) * t * t + (3 * Q[i] - Q[i - 1] - 3 * Q[i + 1] + Q[i + 2]) * t ** 3))
    return out + [P[-1]]


# the printed sheet's pictures (make_station_tex.py sheet): x, y, w, h in its 2048 pixels
CELL = {'launch': (0, 0, 512, 768), 'town': (512, 0, 512, 768), 'quarry': (1024, 0, 512, 768), 'air': (1536, 0, 512, 768), 'map': (0, 768, 1024, 768), 'drinks': (1024, 768, 512, 768), 'snacks': (1536, 768, 512, 768),
        'tickets': (0, 1536, 384, 512), 'fares': (384, 1536, 384, 512), 'solar': (768, 1536, 512, 512), 'menu': (1280, 1536, 512, 512)}
def picture(g, name, o, r, u, w, h):
    """A picture of the sheet: o its lower left corner, r and u the ways right and up."""
    x, y, cw, ch = CELL[name]; e = 1.0; o, r, u = Vector(o), Vector(r), Vector(u); n = r.cross(u); a, b, c, d = (x + e) / 2048, (x + cw - e) / 2048, (y + ch - e) / 2048, (y + e) / 2048
    face(g, (o, o + r * w, o + r * w + u * h, o + u * h), [n] * 4, ((a, c), (b, c), (b, d), (a, d)))


# ================================================================== granite: kerb stones and copings, each out of a slab of the picture (0.8 x 0.4 m)
def stone(P, n, l0=0.0, joint=True):
    """A stone's face P (a, b along the run; c, d behind b, a), normal n: textured from inside one slab."""
    row, c = RND.randrange(6), RND.randrange(3); ou, ov = 0.8 * c + 0.4 * (row % 2) + 0.012, 0.4 * row + 0.012; P = [Vector(p) for p in P]; l, w = (P[1] - P[0]).length, (P[3] - P[0]).length
    k, q = min(1.0, 0.776 / max(l, 1e-6)), min(1.0, 0.376 / max(w, 1e-6)); ou += RND.random() * max(0.0, 0.776 - l * k); ov += RND.random() * max(0.0, 0.376 - w * q)
    face(KERBS, P, [n] * 4, ((ou, ov), (ou + l * k, ov), (ou + l * k, ov + w * q), (ou, ov + w * q)))


def kerb_run(A, B, zs, foot, wide=None):
    """Kerb stones along A -> B (points X, Y of the kerb's outer edge) with their backs along `wide` (as many points): the top at zs, a worn
    arris, the face down to `foot`; stones of 0.78 m at the most, a fine joint between them."""
    A = [Vector((*p, 0.0)) for p in A]; W = [Vector((*p, 0.0)) for p in wide]; Z = zs if isinstance(zs, (list, tuple)) else [zs] * len(A); Fz = foot if isinstance(foot, (list, tuple)) else [foot] * len(A); r = 0.014
    for i in range(len(A) - 1):
        l = (A[i + 1] - A[i]).length; n = max(1, int(math.ceil(l / 0.78)))
        if l < 1e-4: continue
        for k in range(n):
            t0, t1 = k / n, (k + 1) / n; mix = lambda L, t: L[i] + (L[i + 1] - L[i]) * t; z0, z1, f0, f1 = (q[i] + (q[i + 1] - q[i]) * t for q, t in ((Z, t0), (Z, t1), (Fz, t0), (Fz, t1)))
            a, b, c, d = mix(A, t0), mix(A, t1), mix(W, t1), mix(W, t0); back = lambda p, q: (q - p).normalized() * r; out = ((a - d) + (b - c)).normalized()
            a2, b2 = a + back(a, d), b + back(b, c); h = lambda p, z: Vector((p.x, p.y, z))
            stone((h(a2, z0), h(b2, z1), h(c, z1), h(d, z0)), UP); stone((h(a, z0 - r), h(b, z1 - r), h(b2, z1), h(a2, z0)), out + UP); stone((h(a, f0), h(b, f1), h(b, z1 - r), h(a, z0 - r)), out)
            j = (b - a).normalized() * 0.003; face(RUBBER + '@25', (h(a2 - j, z0 + 0.0012), h(a2 + j, z0 + 0.0012), h(d + j, z0 + 0.0012), h(d - j, z0 + 0.0012)), [UP] * 4, [(0, 0)] * 4)


def edge_strip(x, w, y0, y1):
    """A platform's edge at x, the bays on its side w: granite kerb stones, a yellow line, two rows of ceramic bars behind it for who feels his way."""
    n = int(math.ceil((y1 - y0) / 0.78)); Y = [y0 + (y1 - y0) * i / n for i in range(n + 1)]; kerb_run([(x, y) for y in Y], None, PT, TOP - 0.03, [(x - w * 0.32, y) for y in Y])
    a, b = sorted((x, x - w * 0.32))
    for y, s in ((y0, -1.0), (y1, 1.0)): wall_quad(KERBS, (a, y), (b, y), DEEP, PT, (0.0, s))
    a, b = sorted((x - w * 0.46, x - w * 0.36)); box(YEL, (a, y0 + 0.1, PT), (b, y1 - 0.1, PT + 0.004))
    m = x - w * 0.71; box('b_tac', (m - 0.20, y0 + 0.2, PT), (m + 0.20, y1 - 0.2, PT + 0.003)); y = y0 + 0.30; k = 0
    while y < y1 - 0.30:                                                # (capsules, one row half a step on)
        for c, dy in ((-0.095, 0.0), (0.095, 0.045)):
            N = 3; ring = lambda r, z, L: [(m + c + s * L + s * r * math.cos(t), y + dy + r * math.sin(t) * s, PT + z) for s in (1.0, -1.0) for t in (-math.pi / 2 + math.pi * i / N for i in range(N + 1))]
            lo, hi = ring(0.017, 0.003, 0.062), ring(0.012, 0.0085, 0.062)
            for i in range(len(lo)):
                j = (i + 1) % len(lo); o = Vector(lo[i]) + Vector(lo[j]) - 2 * Vector((m + c, y + dy, 0.0)); o.z = 0.0; o = Vector((0.15 * o.x, o.y, 0.0)).normalized() + UP; face(CERAM + '@30', (lo[i], lo[j], hi[j], hi[i]), [o] * 4, [(0, 0)] * 4)
            face(CERAM + '@30', hi, [UP] * len(hi), [(0, 0)] * len(hi))
        y += 0.09; k += 1


def gully(x, y, z, along=True):
    """A cast-iron gully grating by the kerb."""
    a, b = (0.22, 0.42) if along else (0.42, 0.22); box(BLACK, (x - a, y - b, z - 0.02), (x + a, y + b, z + 0.002)); g = 'b_iron@45'
    for s in (-1, 1): box(g, (x - a, y + s * (b - 0.02) - 0.02, z), (x + a, y + s * (b - 0.02) + 0.02, z + 0.006)); box(g, (x + s * (a - 0.02) - 0.02, y - b, z), (x + s * (a - 0.02) + 0.02, y + b, z + 0.006))
    for i in range(1, 12): q = -b + 2 * b * i / 12 if along else -a + 2 * a * i / 12; box(g, (x - a, y + q - 0.011, z), (x + a, y + q + 0.011, z + 0.006)) if along else box(g, (x + q - 0.011, y - b, z), (x + q + 0.011, y + b, z + 0.006))


# ================================================================== the roofs
def slope(f, x): e = 0.02; d = (f(x + e) - f(x - e)) / (2 * e); l = math.hypot(1.0, d); return Vector((-d / l, 0.0, 1.0 / l))


def wing(xa, xb, under, y0, y1, th, lamps=(), n=18, near=75, pans=0.5):
    """A length of roof from y0 to y1: its section goes from xa to xb, its underside at under(x), th(x) thick. Oak slats across it over a dark
    board, a round metal nose along its two edges, a folded verge at its ends, zinc with standing seams on top; lamps: lines of light at these x."""
    X = [xa + (xb - xa) * i / n for i in range(n + 1)]; top = lambda x: under(x) + th(x); back = lambda x: under(x) + 0.050
    for a, b in zip(X, X[1:]):
        na, nb = -slope(under, a), -slope(under, b); u = RND.random()
        face(BACK, ((a, y0 + 0.03, back(a)), (b, y0 + 0.03, back(b)), (b, y1 - 0.03, back(b)), (a, y1 - 0.03, back(a))), (na, nb, nb, na), ((a + u, y0), (b + u, y0), (b + u, y1), (a + u, y1)))
    # the slats: 11 cm wide, 5 cm apart, their lower edges eased
    m = int((y1 - y0 - 0.12) / 0.16); first = 0.5 * (y0 + y1) - 0.08 * (m - 1); w, d, c = 0.055, 0.027, 0.006
    sec = [((-w, d), (-w, -d + c), (-1, 0), (-1, 0)), ((-w, -d + c), (-w + c, -d), (-0.7, -0.7), (-0.7, -0.7)), ((-w + c, -d), (w - c, -d), (0, -1), (0, -1)), ((w - c, -d), (w, -d + c), (0.7, -0.7), (0.7, -0.7)), ((w, -d + c), (w, d), (1, 0), (1, 0))]
    S = [xa + 0.07 + (xb - xa - 0.14) * i / n for i in range(n + 1)]
    for k in range(m): y = first + 0.16 * k; sweep('%s@%d' % (OAK, near), [(x, y, under(x) + d) for x in S], sec, caps=False, uv=(RND.random() * 1.2, RND.random() * 1.2))
    # the nose along either edge: a half round, folded back under the slats and over the zinc
    for x, s in ((xa, -1.0), (xb, 1.0)):
        zc, r = 0.5 * (under(x) + top(x)) + 0.004, 0.5 * th(x) + 0.014; K = 12; P = [((x - s * 0.12, zc - r), (0, -1)), ((x, zc - r), (0, -1))] + [((x + s * r * math.cos(a), zc + r * math.sin(a)), (s * math.cos(a), math.sin(a))) for a in (-math.pi / 2 + math.pi * i / K for i in range(1, K))] + [((x, zc + r), (0, 1)), ((x - s * 0.20, zc + r + s * 0.20 * -(top(x) - top(x - s * 0.2)) / 0.2 * s), (0, 1))]
        for (p, a), (q, b) in zip(P, P[1:]): face(TRIM, ((p[0], y0, p[1]), (q[0], y0, q[1]), (q[0], y1, q[1]), (p[0], y1, p[1])), ((a[0], 0, a[1]), (b[0], 0, b[1]), (b[0], 0, b[1]), (a[0], 0, a[1])), [(0, 0)] * 4)
    # the verge at either end
    for y, s in ((y0, 1.0), (y1, -1.0)):
        ring = lambda x: [(y + s * 0.07, under(x) - 0.010), (y + s * 0.008, under(x) - 0.010), (y, under(x) - 0.002), (y, top(x) + 0.018), (y + s * 0.008, top(x) + 0.026), (y + s * 0.13, top(x) + 0.026), (y + s * 0.13, top(x))]
        N = [(0, 0, -1), (0, -s, -1), (0, -s, 0), (0, -s, 1), (0, 0, 1), (0, s, 0)]
        for a, b in zip(X, X[1:]):
            A, B = ring(a), ring(b)
            for j in range(6): face(TRIM, ((a, *A[j]), (b, *B[j]), (b, *B[j + 1]), (a, *A[j + 1])), [N[j]] * 4, [(0, 0)] * 4)
    # the zinc: trays half a metre wide, a folded seam between them
    q = max(1, int(round((y1 - y0 - 0.2) / pans)))
    for k in range(q):
        a, b = y0 + 0.1 + (y1 - y0 - 0.2) * k / q, y0 + 0.1 + (y1 - y0 - 0.2) * (k + 1) / q; u, v = RND.random() * 2, RND.random() * 2
        for xi, xj in zip(X, X[1:]): na, nb = slope(top, xi), slope(top, xj); face(ZINC, ((xi, a, top(xi)), (xj, a, top(xj)), (xj, b, top(xj)), (xi, b, top(xi))), (na, nb, nb, na), ((a + u, xi + v), (a + u, xj + v), (b + u, xj + v), (b + u, xi + v)))
        if k: sweep(ZINC + '@140', [(x, a, top(x) + 0.016) for x in X[1:-1:3] + X[-2:-1]], section(0.016, 0.034)[1:], uv=(u, v))
    for x in lamps:                                                    # (a line of light in an aluminium channel)
        z = under(x); rbox(TRIM, (x - 0.055, y0 + 0.25, z - 0.016), (x + 0.055, y1 - 0.25, z + 0.045), 0.006, 2); box(LAMP, (x - 0.034, y0 + 0.28, z - 0.019), (x + 0.034, y1 - 0.28, z - 0.010))


def glass_joint(xa, xb, under, th, y0, y1):
    """The gap between two lengths of roof: a strip of glass in a slim frame."""
    n = 10; X = [xa + (xb - xa) * i / n for i in range(n + 1)]; z = lambda x: under(x) + th(x) + 0.034
    for a, b in zip(X, X[1:]): wall_quad4('o_glass', (a, y0 - 0.02, z(a)), (b, y0 - 0.02, z(b)), (b, y1 + 0.02, z(b)), (a, y1 + 0.02, z(a)), (0.0, 0.0, 1.0))
    for i in range(1, n, 2): x = X[i]; box(INOX + '@40', (x - 0.02, y0 - 0.03, z(x) - 0.012), (x + 0.02, y1 + 0.03, z(x) + 0.006))


def rib(y, xa, xb, under):
    """A glulam rib under the slats, thinner to its ends."""
    n = 28; X = [xa + (xb - xa) * i / n for i in range(n + 1)]; h = lambda t: 1.0 - 0.55 * abs(2 * t - 1) ** 2.6
    H = [h(i / n) for i in range(n + 1)]; sweep(OAK, [(x, y, under(x) - 0.085 * q) for x, q in zip(X, H)], section(0.10, 0.17, 0.012, 2), size=[(1.0, q) for q in H], uv=(RND.random(), RND.random()))
    return lambda x: under(x) - 0.17 * h((x - xa) / (xb - xa))


def tree(x, y, heads, low, z0=None):
    """A cast steel tree: a flanged foot, a tapering trunk, its crown, arms that bow out to a shoe under each head (dx, dy); low(x): the rib's underside."""
    z = PT if z0 is None else z0; zk = 2.66
    lathe(TRIM, [(0.0, z), (0.235, z), (0.235, z), (0.235, z + 0.016), (0.229, z + 0.022), (0.229, z + 0.022), (0.175, z + 0.024), (0.150, z + 0.045), (0.138, z + 0.09), (0.132, z + 0.16), (0.120, z + 1.2), (0.108, zk - 0.25), (0.110, zk - 0.12), (0.124, zk), (0.133, zk + 0.10), (0.126, zk + 0.19), (0.098, zk + 0.26), (0.05, zk + 0.295), (0.0, zk + 0.30)], x, y, 28)
    lathe(INOX, [(0.1275, z + 0.98), (0.1275, z + 0.98), (0.1275, z + 1.06), (0.1275, z + 1.06)], x, y, 28); lathe(INOX, [(0.1225, z + 1.30), (0.1225, z + 1.36)], x, y, 28)
    for k in range(8):
        a = TAU * (k + 0.5) / 8; bx, by = x + 0.203 * math.cos(a), y + 0.203 * math.sin(a); lathe(INOX + '@30', [(0.021, z + 0.022), (0.021, z + 0.026), (0.021, z + 0.026), (0.0, z + 0.026)], bx, by, 14)
        lathe(INOX + '@30', [(0.0145, z + 0.026), (0.0145, z + 0.040), (0.013, z + 0.043), (0.013, z + 0.043), (0.0, z + 0.043)], bx, by, 6); lathe(INOX + '@30', [(0.007, z + 0.043), (0.007, z + 0.056), (0.0, z + 0.058)], bx, by, 10)
    for dx, dy in heads:
        l = math.hypot(dx, dy); ux, uy = dx / l, dy / l; hx, hy = x + dx, y + dy; zt = low(hx); a = (x + 0.055 * ux, y + 0.055 * uy, zk + 0.08); b = (x + 0.42 * dx, y + 0.42 * dy, zk + 0.10 + 0.70 * (zt - zk)); c = (hx, hy, zt - 0.085)
        path = bow(a, b, c, 11); tube(TRIM, path, [0.064 - 0.027 * (i / 11.0) ** 0.8 for i in range(12)], 14, caps=False)
        # the shoe: a fork, its pin, a plate screwed to the rib
        lathe(TRIM, [(0.0, zt - 0.125), (0.030, zt - 0.118), (0.043, zt - 0.095), (0.043, zt - 0.075), (0.030, zt - 0.052), (0.0, zt - 0.045)], hx, hy, 14)
        for s in (-1, 1): rbox(TRIM, (hx - 0.032, hy + s * 0.034 - 0.006, zt - 0.115), (hx + 0.032, hy + s * 0.034 + 0.006, zt - 0.004), 0.004, 1)
        cyl(INOX + '@30', (hx, hy - 0.056, zt - 0.085), (hx, hy + 0.056, zt - 0.085), 0.014, 14); rbox(TRIM, (hx - 0.13, hy - 0.05, zt - 0.014), (hx + 0.13, hy + 0.05, zt + 0.004), 0.004, 1)
        for sx in (-0.10, 0.10):
            for sy in (-0.028, 0.028): lathe(INOX + '@20', [(0.0, zt - 0.022), (0.008, zt - 0.020), (0.010, zt - 0.014)], hx + sx, hy + sy, 10)


def solar(xa, xb, top, y0, y1):
    """Rows of solar modules on the roof between xa and xb, 1.05 m wide along it."""
    n = max(1, int((y1 - y0) / 1.09)); y = 0.5 * (y0 + y1) - 0.545 * n
    za, zb = top(xa) + 0.12, top(xb) + 0.12; r = Vector((xb - xa, 0.0, zb - za)); l = r.length; r.normalize(); up = Vector((-r.z, 0.0, r.x))
    for k in range(n):
        o = Vector((xa, y + 1.09 * k + 0.02, za)); a, b = o + r * l, Vector((0.0, 1.05, 0.0)); P = (o, a, a + b, o + b); x, yy, cw, ch = CELL['solar']; e = 2.0
        face('b_solar', [p + up * 0.036 for p in P], [up] * 4, [((x + e + (cw - 2 * e) * u) / 2048, (yy + e + (ch - 2 * e) * v) / 2048) for u, v in ((0, 0), (0, 1), (1, 1), (1, 0))])
        for p, q, w in ((P[0], P[1], (0, -1, 0)), (P[1], P[2], r), (P[2], P[3], (0, 1, 0)), (P[3], P[0], -r)): face(INOX, (p, q, q + up * 0.036, p + up * 0.036), [w] * 4, [(0, 0)] * 4)
    for f in (0.22, 0.78):
        p = Vector((xa, 0, za)) + r * (l * f); box(INOX + '@140', (p.x - 0.02, y, p.z - 0.05), (p.x + 0.02, y + 1.09 * n, p.z - 0.004))
        for k in range(n + 1): box(INOX + '@90', (p.x - 0.03, y + 1.09 * k - 0.03, p.z - 0.13), (p.x + 0.03, y + 1.09 * k + 0.03, p.z - 0.045))


# ================================================================== what one sits on
SHELL = spline([(0.232, 0.418, 0), (0.205, 0.442, 0), (0.10, 0.448, 0), (-0.04, 0.434, 0), (-0.150, 0.430, 0), (-0.205, 0.468, 0), (-0.228, 0.560, 0), (-0.250, 0.690, 0), (-0.276, 0.815, 0), (-0.300, 0.872, 0)], 2)
def shell(x, y, z, f, col_=LEATHER):
    """A moulded oak seat, its back to -f along X, a leather pad in it."""
    W, m = 0.235, 8; n = len(SHELL)
    def P(i, j, off, k=1.0):
        d, h, t = SHELL[i].x, SHELL[i].y, 2.0 * j / m - 1.0; a, b = SHELL[max(i - 1, 0)], SHELL[min(i + 1, n - 1)]; q = (b - a).normalized(); nn = Vector((-q.y, q.x))      # (away from who sits in it)
        w = W * k * (1.0 - 0.10 * max(0.0, (i - 0.68 * n) / (0.32 * n)) ** 2 - 0.05 * max(0.0, (3 - i) / 3.0)); lift = -0.022 * t * t * k; off += lift
        return Vector((x + f * (d + nn.x * off), y + w * t, z + h + nn.y * off))
    def skin(g, off, sign, i0, i1, k):
        for i in range(i0, i1):
            for j in range(m):
                q = (P(i, j, off, k), P(i, j + 1, off, k), P(i + 1, j + 1, off, k), P(i + 1, j, off, k)); N = []
                for a, b in ((i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)):
                    du = P(min(a + 1, n - 1), b, off, k) - P(max(a - 1, 0), b, off, k); dv = P(a, min(b + 1, m), off, k) - P(a, max(b - 1, 0), off, k); N.append(du.cross(dv).normalized() * (f * sign))
                face(g, q, N, [((p.y - y) + 0.3, 0.045 * (i + (c > 1))) for c, p in enumerate(q)])
    skin(OAK, 0.0, -1.0, 0, n - 1, 1.0); skin(OAK, 0.011, 1.0, 0, n - 1, 1.0)
    for i in range(n - 1):
        for j in (0, m): face(OAK, (P(i, j, 0), P(i, j, 0.011), P(i + 1, j, 0.011), P(i + 1, j, 0)), [Vector((0, 1.0 if j else -1.0, 0))] * 4, [(0, 0), (0.011, 0), (0.011, 0.05), (0, 0.05)])
    for i, w in ((0, Vector((f, 0, 0))), (n - 1, UP)):
        for j in range(m): face(OAK, (P(i, j, 0), P(i, j + 1, 0), P(i, j + 1, 0.011), P(i, j, 0.011)), [w] * 4, [(0, 0), (0.05, 0), (0.05, 0.011), (0, 0.011)])
    for i0, i1 in ((1, 8), (10, n - 3)):                               # (the pad: seat and back)
        skin(col_, -0.016, -1.0, i0, i1, 0.86)
        for i in range(i0, i1):
            for j, s in ((0, -1.0), (m, 1.0)): face(col_, (P(i, j, -0.016, 0.86), P(i + 1, j, -0.016, 0.86), P(i + 1, j, 0.0, 0.90), P(i, j, 0.0, 0.90)), [Vector((0, s, 0.4))] * 4, [(0, 0), (0.05, 0), (0.05, 0.02), (0, 0.02)])
        for i in (i0, i1):
            for j in range(m): a, b = P(i, j, -0.016, 0.86), P(i, j + 1, -0.016, 0.86); e = (P(max(i - 1, 0), j, 0) - P(min(i + 1, n - 1), j, 0)).normalized() * (0.010 if i == i0 else -0.010); face(col_, (a, b, P(i, j + 1, 0.0, 0.90) + e, P(i, j, 0.0, 0.90) + e), [e] * 4, [(0, 0), (0.05, 0), (0.05, 0.02), (0, 0.02)])


def seats(x, y0, y1, f):
    """A row of them on a steel beam."""
    n = int(round((y1 - y0) / 0.54)); p = (y1 - y0) / n; z = PT; rbox(TRIM, (x - 0.045, y0 + 0.05, z + 0.335), (x + 0.035, y1 - 0.05, z + 0.395), 0.012, 3)
    for k in range(n): shell(x + f * 0.03, y0 + p * (k + 0.5), z, f, LEATHER if k % 3 != 1 else 'b_leather_c')
    for k in range(n + 1):
        y = y0 + p * k + (0.05 if k == 0 else -0.05 if k == n else 0.0)
        tube(INOX + '@45', bent([(x - f * 0.14, y, z + 0.37), (x - f * 0.14, y, z + 0.63), (x + f * 0.17, y, z + 0.63), (x + f * 0.17, y, z + 0.37)], 0.05, 5), 0.009, 10); rbox(OAK + '@45', (x - f * 0.10, y - 0.022, z + 0.636), (x + f * 0.14, y + 0.022, z + 0.652), 0.006, 2)
    for y in [y0 + p * (0.5 + k) for k in range(0, n, 3)] + ([y0 + p * (n - 0.5)] if (n - 1) % 3 else []):
        sweep(TRIM, bent([(x - 0.24, y, z + 0.020), (x - 0.02, y, z + 0.33)], 0.02), section(0.05, 0.022, 0.006, 2)); sweep(TRIM, bent([(x + 0.24, y, z + 0.020), (x + 0.0, y, z + 0.33)], 0.02), section(0.05, 0.022, 0.006, 2)); rbox(TRIM, (x - 0.27, y - 0.03, z), (x + 0.27, y + 0.03, z + 0.018), 0.006, 2)
    col((x - 0.28, y0, 0.0), (x + 0.28, y1, PT + 0.5))


def bench(x, y0, y1, face_):
    """A platform bench: oak slats round a curved cast frame, three armrests."""
    f = face_; prof = spline([(0.250, 0.395, 0), (0.225, 0.436, 0), (0.13, 0.446, 0), (0.0, 0.432, 0), (-0.13, 0.424, 0), (-0.205, 0.458, 0), (-0.248, 0.560, 0), (-0.285, 0.700, 0), (-0.318, 0.835, 0)], 6); L = [0.0]
    for a, b in zip(prof, prof[1:]): L.append(L[-1] + (b - a).length)
    def on(s):
        i = max(k for k in range(len(L) - 1) if L[k] <= s); t = (s - L[i]) / (L[i + 1] - L[i]); q = (prof[i + 1] - prof[i]).normalized(); return prof[i] + (prof[i + 1] - prof[i]) * t, Vector((-q.y, q.x, 0.0)) * -1.0
    n = 15; q = L[-1] / n
    for k in range(n):
        p, nn = on(q * (k + 0.5)); up = Vector((f * nn.x, 0.0, nn.y)); c = Vector((x + f * p.x, 0.0, PT + p.y)) + up * 0.012
        sweep(OAK, [(c.x, y0, c.z), (c.x, y1, c.z)], section(q - 0.011, 0.024, 0.007, 3), up=up, uv=(RND.random(), RND.random()))
    m = max(2, int(round((y1 - y0) / 1.25)))
    inner = [p - Vector((0, 0, 0)) for p in prof[2:]]; frame = [(p.x, p.y) for p in inner] + [(p.x + d, p.y + e) for p, d, e in ((prof[-1], -0.016, -0.004), (prof[-8], -0.034, -0.012), (prof[-16], -0.052, -0.030))]
    foot_ = [(-0.235, 0.36), (-0.165, 0.22), (-0.175, 0.05), (-0.235, 0.022), (-0.235, 0.0), (0.235, 0.0), (0.235, 0.022), (0.165, 0.05), (0.110, 0.24), (0.170, 0.352), (0.225, 0.378)]
    inside = [(0.080, 0.050), (0.020, 0.250), (-0.075, 0.250), (-0.095, 0.050)]
    for k in range(m + 1):
        y = y0 + 0.16 + (y1 - y0 - 0.32) * k / m; at = lambda a, b, c: (x + f * a, y + c, PT + b); plate(TRIM, frame + foot_, at, 0.044)
        for s in (-1, 1): lathe(INOX + '@20', [(0.014, PT + 0.022), (0.014, PT + 0.028), (0.0, PT + 0.031)], x + s * 0.205, y, 12)
        if k in (0, m) or m == 2: tube(TRIM, bent([at(-0.262, 0.62, 0), at(0.02, 0.655, 0), at(0.150, 0.640, 0), at(0.165, 0.43, 0)], 0.06, 6), 0.013, 12); rbox(OAK, (min(x - f * 0.18, x + f * 0.12), y - 0.026, PT + 0.655), (max(x - f * 0.18, x + f * 0.12), y + 0.026, PT + 0.675), 0.008, 2)
    col((x - 0.27, y0, 0.0), (x + 0.27, y1, PT + 0.5))


def bin_(x, y):
    """Three bins in one case: paper, cans, the rest."""
    w, d, z = 0.54, 0.19, PT; rbox(TRIM, (x - d, y - w, z + 0.05), (x + d, y + w, z + 1.02), 0.035, 4); box(RUBBER, (x - d + 0.03, y - w + 0.03, z), (x + d - 0.03, y + w - 0.03, z + 0.06)); rbox(OAK, (x - d - 0.004, y - w - 0.004, z + 1.02), (x + d + 0.004, y + w + 0.004, z + 1.045), 0.008, 3)
    for k, c in enumerate(('board_c1', YEL, 'b_inox')):
        yy = y + 0.345 * (k - 1)
        for s in (-1, 1):
            xf = x + s * d; rbox(TRIM, (min(xf, xf + s * 0.010), yy - 0.158, z + 0.10), (max(xf, xf + s * 0.010), yy + 0.158, z + 0.985), 0.004, 2)
            C = lambda r, o, q: [(xf + s * o, yy + r * math.cos(TAU * i / 28), z + 0.80 + r * math.sin(TAU * i / 28)) for i in range(28)]
            for (r0, o0, r1, o1, g) in ((0.108, 0.010, 0.102, 0.020, c), (0.102, 0.020, 0.080, 0.020, c), (0.080, 0.020, 0.074, 0.008, BLACK)):
                A, B = C(r0, o0, 0), C(r1, o1, 0)
                for i in range(28): j = (i + 1) % 28; a = TAU * (i + 0.5) / 28; k_ = 1.0 if g != BLACK else -1.0; face(g, (A[i], A[j], B[j], B[i]), [Vector((s * (1.0 if o0 == o1 else 0.6), k_ * 0.8 * math.cos(a) * (o0 != o1), k_ * 0.8 * math.sin(a) * (o0 != o1)))] * 4, [(0, 0)] * 4)
            face(BLACK, C(0.076, 0.0105, 0), [(s, 0, 0)] * 28, [(0, 0)] * 28); rbox(INOX + '@30', (min(xf + s * 0.010, xf + s * 0.024), yy - 0.05, z + 0.50), (max(xf + s * 0.010, xf + s * 0.024), yy + 0.05, z + 0.516), 0.004, 2)
    col((x - d, y - w, 0.0), (x + d, y + w, PT + 1.04))


def rail(P, z, h=1.05):
    """A stainless handrail along the points P (X, Y[, its foot's level]): flanged posts, a round top rail, three lines under it."""
    P = [Vector((p[0], p[1], p[2] if len(p) > 2 else z)) for p in P]; at = [Vector((0.0, 0.0, h * u)) for u in (0.24, 0.48, 0.72, 1.0)]
    for q, r in zip(at, (0.008, 0.008, 0.008, 0.0225)): tube(INOX, [p + q for p in P], r, 14 if r > 0.01 else 8)
    for i, (a, b) in enumerate(zip(P, P[1:])):
        l = (b - a).length; n = max(1, int(round(l / 1.8)))
        for k in range(n + (i == len(P) - 2)):
            q = a + (b - a) * (k / n); tube(INOX, [q, q + Vector((0, 0, h - 0.045))], 0.0205, 14, caps=False); tube(INOX, [q + Vector((0, 0, h - 0.05)), q + Vector((0, 0, h - 0.018))], 0.009, 10, caps=False); lathe(INOX + '@35', [(0.052, q.z), (0.052, q.z + 0.007), (0.052, q.z + 0.007), (0.024, q.z + 0.010), (0.0215, q.z + 0.02)], q.x, q.y, 20)
        if min(abs(b.x - a.x), abs(b.y - a.y)) < 1.3: col((min(a.x, b.x) - 0.03, min(a.y, b.y) - 0.03, min(a.z, b.z)), (max(a.x, b.x) + 0.03, max(a.y, b.y) + 0.03, max(a.z, b.z) + h))


def racks(x0, y0, y1, n):
    """Hoops for bicycles, bent out of one tube."""
    for k in range(n):
        x = x0 + 0.75 * k; tube(INOX, bent([(x, y0, PT), (x, y0, PT + 0.80), (x, y1, PT + 0.80), (x, y1, PT)], 0.16, 8), 0.024, 16, caps=False); tube(INOX, [(x, y0, PT + 0.36), (x, y1, PT + 0.36)], 0.012, 10)
        for y in (y0, y1): lathe(INOX + '@30', [(0.062, PT), (0.062, PT + 0.008), (0.062, PT + 0.008), (0.030, PT + 0.011), (0.025, PT + 0.02)], x, y, 20)


def tub(x0, y0, x1, y1, h=0.52, kind='mixed'):
    """A planter: zinc-coloured sheet with a rolled rim on a shadow gap; the game plants it (engine/garden.h)."""
    z = PT; t = 0.045; box(RUBBER, (x0 + 0.05, y0 + 0.05, z), (x1 - 0.05, y1 - 0.05, z + 0.05))
    for lo, hi in (((x0, y0), (x1, y0 + t)), ((x0, y1 - t), (x1, y1)), ((x0, y0), (x0 + t, y1)), ((x1 - t, y0), (x1, y1))): rbox(TRIM, (*lo, z + 0.04), (*hi, z + h), 0.016, 3)
    up_quad('o_soil', (x0 + t, y0 + t, z + h - 0.06), (x1 - t, y0 + t, z + h - 0.06), (x1 - t, y1 - t, z + h - 0.06), (x0 + t, y1 - t, z + h - 0.06)); col((x0, y0, 0.0), (x1, y1, z + h)); GREEN.append('planter %.3f %.3f %.3f %.3f %.3f out %s' % (x0 + 0.08, -y1 + 0.08, x1 - 0.08, -y0 - 0.08, z + h - 0.06, kind))


# ================================================================== the glass halls
def pane(a, b, z0, z1, out, frit=True):
    """A pane from a to b (X, Y) with clamps at its corners and two rows of dots, so that nobody walks into it."""
    a, b = Vector((*a, 0)), Vector((*b, 0)); d = (b - a).normalized(); o = Vector((*out, 0.0)); g = d * 0.012; a, b = a + g, b - g; q = lambda p, z, k=0.0: (p.x + o.x * k, p.y + o.y * k, z)
    quad2('o_glass', q(a, z0), q(b, z0), q(b, z1), q(a, z1))
    for p, s in ((a, 1.0), (b, -1.0)):
        for z in (z0 + 0.26, z1 - 0.26): c = p + d * (s * 0.03); lo, hi = c - d * 0.032 - o * 0.014, c + d * 0.032 + o * 0.014; rbox(INOX + '@40', (min(lo.x, hi.x), min(lo.y, hi.y), z - 0.03), (max(lo.x, hi.x), max(lo.y, hi.y), z + 0.03), 0.006, 2)
    if frit:
        n = int((b - a).length / 0.075)
        for z, r in ((PT + 1.02, 0.016), (PT + 1.09, 0.010), (PT + 1.52, 0.016), (PT + 1.59, 0.010)):
            for k in range(n):
                c = a + d * ((k + 0.5) * (b - a).length / n)
                for s in (1.0, -1.0): face('b_frit@35', [(c.x + d.x * r * math.cos(t) + o.x * 0.003 * s, c.y + d.y * r * math.cos(t) + o.y * 0.003 * s, z + r * math.sin(t)) for t in (TAU * i / 6 for i in range(6))], [o * s] * 6, [(0, 0)] * 6)


def post(x, y, z0, z1, a=0.05, b=0.09):
    """A slim T of steel on a foot plate."""
    rbox(TRIM, (x - a / 2, y - b / 2, z0), (x + a / 2, y + b / 2, z1), 0.010, 3); rbox(TRIM + '@40', (x - 0.08, y - 0.08, z0), (x + 0.08, y + 0.08, z0 + 0.012), 0.004, 2)
    for sx in (-1, 1):
        for sy in (-1, 1): lathe(INOX + '@20', [(0.010, z0 + 0.012), (0.010, z0 + 0.020), (0.0, z0 + 0.023)], x + sx * 0.060, y + sy * 0.060, 6)


def light_case(name, x, y, f, z, w):
    """A lit poster in a slim case against a wall or a pane: (x, y) the middle of its back, f the way out of it."""
    h = w * CELL[name][3] / CELL[name][2]; r = Vector((-f[1], f[0], 0.0)); o = Vector((x, y, z)); F = Vector((*f, 0.0)); m = 0.035; a, b = o - r * (w / 2 + m), o + r * (w / 2 + m) + F * 0.07
    rbox(TRIM, (min(a.x, b.x), min(a.y, b.y), z - m), (max(a.x, b.x), max(a.y, b.y), z + h + m), 0.012, 3); picture(GLOWS, name, o - r * (w / 2) + F * 0.0715, r, UP, w, h)


def small_roof(x0, x1, y0, y1, z):
    """The halls' own roof: the same slats, a gentle fall to the back."""
    wing(x0, x1, lambda x: z + 0.05 * max(0.0, (x - x0) / (x1 - x0)) ** 1.5, y0, y1, lambda x: 0.13, lamps=(x0 + 0.62 * (x1 - x0),), n=8, near=50, pans=0.5)


def hall(x0, x1, y0, y1, z, end):
    """A waiting hall: glass on three sides, open to the platform, terrazzo, a row of seats, the plan of the line; end(y0, y1): what stands in it."""
    n = int(round((y1 - y0) / 2.0)); dy = (y1 - y0) / n; zf = PT + 0.006
    face(TERR, ((x0 - 0.06, y0 - 0.06, zf), (x1 + 0.06, y0 - 0.06, zf), (x1 + 0.06, y1 + 0.06, zf), (x0 - 0.06, y1 + 0.06, zf)), [UP] * 4, ((x0, -y0), (x1 + 0.12, -y0), (x1 + 0.12, -y1), (x0, -y1)))
    for lo, hi in (((x0 - 0.08, y0 - 0.08), (x1 + 0.08, y0 - 0.06)), ((x0 - 0.08, y1 + 0.06), (x1 + 0.08, y1 + 0.08)), ((x1 + 0.06, y0 - 0.08), (x1 + 0.08, y1 + 0.08))): box(INOX, (*lo, PT), (*hi, zf + 0.001))
    for k in range(n + 1):
        y = y0 + dy * k; post(x0, y, PT, z, 0.09, 0.05)
        if k < n: rbox(TRIM, (x0 - 0.03, y + 0.02, PT), (x0 + 0.03, y + dy - 0.02, PT + 0.11), 0.008, 2); pane((x0, y + 0.02), (x0, y + dy - 0.02), PT + 0.10, z + 0.01, (-1.0, 0.0))
    for y in (y0, y1):
        post(x1, y, PT, z + 0.02, 0.05, 0.09); xm = 0.5 * (x0 + x1); post(xm, y, PT, z + 0.01, 0.04, 0.06); w = (0.0, -1.0 if y == y0 else 1.0)
        for a, b in ((x0 + 0.04, xm - 0.01), (xm + 0.01, x1 - 0.02)): rbox(TRIM, (a, y - 0.03, PT), (b, y + 0.03, PT + 0.11), 0.008, 2); pane((a, y), (b, y), PT + 0.10, z + 0.01, w)
        col((x0, y - 0.05, 0.0), (x1, y + 0.05, z))
    rbox(TRIM, (x1 - 0.04, y0 - 0.05, z - 0.10), (x1 + 0.04, y1 + 0.05, z + 0.03), 0.012, 3); rbox(TRIM, (x0 - 0.04, y0 - 0.05, z - 0.06), (x0 + 0.04, y1 + 0.05, z + 0.02), 0.012, 3)
    small_roof(x0 - 0.28, x1 + 0.55, y0 - 0.35, y1 + 0.35, z + 0.03)
    for yy in (y0 + 0.27 * (y1 - y0), y0 + 0.73 * (y1 - y0)):          # (radiant heaters over the seats)
        rbox(BLACK, (x0 + 0.36, yy - 0.75, z - 0.17), (x0 + 0.52, yy + 0.75, z - 0.12), 0.012, 3); rbox('b_ember', (x0 + 0.385, yy - 0.70, z - 0.176), (x0 + 0.495, yy + 0.70, z - 0.165), 0.004, 2)
        for s in (-0.6, 0.6): tube(INOX + '@30', [(x0 + 0.44, yy + s, z - 0.125), (x0 + 0.44, yy + s, z + 0.05)], 0.006, 8)
    col((x0 - 0.05, y0, 0.0), (x0 + 0.05, y1, z)); LIGHTS.append((0.5 * (x0 + x1), 0.5 * (y0 + y1), z - 0.3)); end(y0, y1)


# ================================================================== machines
def ticket_machine(x, y):
    """(its face looks east) a rounded case, a black glass front with the lit screen, reader, keys, slot, tray; a line of light over it."""
    z = PT; rbox(RUBBER, (x - 0.27, y - 0.37, z), (x + 0.24, y + 0.37, z + 0.08), 0.02, 2); rbox(TRIM, (x - 0.31, y - 0.42, z + 0.05), (x + 0.265, y + 0.42, z + 1.90), 0.045, 5); xf = x + 0.265
    rbox(BLACK, (xf - 0.01, y - 0.36, z + 0.62), (xf + 0.012, y + 0.36, z + 1.60), 0.010, 3); xg = xf + 0.0125
    picture(GLOWS, 'tickets', (xg, y - 0.315, z + 0.98), (0, 1, 0), UP, 0.405, 0.54)
    for lo, hi in ((( -0.325, 0.97), (0.10, 0.98)), ((-0.325, 1.52), (0.10, 1.53)), ((-0.325, 0.97), (-0.315, 1.53)), ((0.09, 0.97), (0.10, 1.53))): box(INOX, (xg, y + lo[0], z + lo[1]), (xg + 0.004, y + hi[0], z + hi[1]))
    q = y + 0.225; rbox(TRIM, (xg - 0.005, q - 0.075, z + 1.30), (xg + 0.030, q + 0.075, z + 1.50), 0.012, 3); rbox('screen', (xg + 0.026, q - 0.055, z + 1.42), (xg + 0.032, q + 0.055, z + 1.48), 0.003, 1)      # (the reader for a card or a phone)
    for r in (0.014, 0.028, 0.042): tube(CERAM + '@20', [(xg + 0.031, q - 0.03 + r * math.cos(a), z + 1.355 + r * math.sin(a)) for a in (-0.8 + 1.6 * i / 8 for i in range(9))], 0.0022, 6)
    for i in range(12): a, b = q - 0.052 + 0.0375 * (i % 3), z + 1.235 - 0.036 * (i // 3); rbox(INOX + '@30', (xg, a, b), (xg + 0.008, a + 0.029, b + 0.027), 0.004, 2)
    box(BLACK, (xg, q - 0.055, z + 1.055), (xg + 0.012, q + 0.055, z + 1.070)); box('g_sig_g', (xg, q - 0.055, z + 1.078), (xg + 0.013, q + 0.055, z + 1.083))
    rbox(INOX, (xf - 0.005, y - 0.24, z + 0.66), (xf + 0.022, y + 0.24, z + 0.88), 0.012, 3); rbox(BLACK, (xf + 0.018, y - 0.205, z + 0.69), (xf + 0.0235, y + 0.205, z + 0.85), 0.006, 2); rbox(INOX, (xf + 0.020, y - 0.20, z + 0.775), (xf + 0.030, y + 0.20, z + 0.845), 0.004, 2)
    S = Screen((xf + 0.001, y + -0.36, z + 1.66), (-1.0, 0.0), 0.72, 0.16); S.rect('board_c1', 0.0, 0.0, 0.72, 0.16, 0.002); S.text(INK, 'Tickets', 0.05, 0.05, 0.068, d=0.004); S.arrow(INK, 0.63, 0.08, 0.085, 2)
    for s in (-1, 1):                                                  # (louvres low on its sides)
        for i in range(7): box(BLACK, (x - 0.18, min(y + s * 0.42, y + s * 0.4215), z + 0.22 + 0.045 * i), (x + 0.12, max(y + s * 0.42, y + s * 0.4215), z + 0.237 + 0.045 * i))
    col((x - 0.32, y - 0.45, 0.0), (x + 0.29, y + 0.45, PT + 1.90)); LIGHTS.append((x + 0.9, y, z + 2.2))


def vending(name, x, y, z):
    """(its back at x, its face looks east)"""
    xf = x + 0.78; rbox(RUBBER, (x + 0.03, y - 0.42, z), (xf - 0.04, y + 0.42, z + 0.09), 0.01, 1); rbox(TRIM, (x, y - 0.465, z + 0.07), (xf, y + 0.465, z + 1.90), 0.035, 5); picture(GLOWS, name, (xf + 0.0015, y - 0.435, z + 0.52), (0, 1, 0), UP, 0.87, 1.305)
    for lo, hi in (((-0.447, 0.508), (0.447, 0.520)), ((-0.447, 1.825), (0.447, 1.837)), ((-0.447, 0.508), (-0.435, 1.837)), ((0.435, 0.508), (0.447, 1.837))): rbox(INOX, (xf - 0.004, y + lo[0], z + lo[1]), (xf + 0.010, y + hi[0], z + hi[1]), 0.003, 1)
    for i in range(7): rbox(BLACK, (xf - 0.002, y - 0.38, z + 0.15 + 0.045 * i), (xf + 0.004, y + 0.38, z + 0.170 + 0.045 * i), 0.003, 1)
    tube(INOX, bent([(xf, y - 0.40, z + 0.95), (xf + 0.035, y - 0.40, z + 0.95), (xf + 0.035, y - 0.40, z + 1.25), (xf, y - 0.40, z + 1.25)], 0.02, 4), 0.008, 10); col((x, y - 0.47, 0.0), (xf, y + 0.47, z + 1.9))


def coffee_machine(x, y, z):
    """(its face looks east, on the counter at z)"""
    rbox(BLACK, (x - 0.24, y - 0.20, z), (x + 0.06, y + 0.20, z + 0.70), 0.022, 4); rbox(BLACK, (x - 0.24, y - 0.20, z + 0.34), (x + 0.22, y + 0.20, z + 0.70), 0.022, 4); rbox(INOX, (x - 0.24, y - 0.20, z), (x + 0.24, y + 0.20, z + 0.055), 0.012, 3)
    x0, y0, cw, ch = CELL['menu']; xf = x + 0.2215; u = lambda a, b: ((x0 + a * cw) / 2048, (y0 + b * ch) / 2048); face(GLOWS, ((xf, y - 0.15, z + 0.39), (xf, y + 0.15, z + 0.39), (xf, y + 0.15, z + 0.66), (xf, y - 0.15, z + 0.66)), [(1, 0, 0)] * 4, (u(0.05, 0.92), u(0.95, 0.92), u(0.95, 0.20), u(0.05, 0.20)))
    for i in range(11): box(BLACK, (x + 0.08, y - 0.165 + 0.03 * i, z + 0.055), (x + 0.225, y - 0.153 + 0.03 * i, z + 0.058))
    rbox(INOX, (x + 0.10, y - 0.05, z + 0.27), (x + 0.19, y + 0.05, z + 0.345), 0.012, 3)
    for s in (-0.022, 0.022): lathe(INOX, [(0.009, z + 0.235), (0.011, z + 0.275)], x + 0.145, y + s, 12)
    cup(x + 0.145, y, z + 0.058); lathe('o_glass', [(0.085, z + 0.70), (0.115, z + 0.86), (0.118, z + 0.88)], x - 0.09, y, 24); lathe('b_bean', [(0.0, z + 0.80), (0.05, z + 0.805), (0.100, z + 0.79), (0.082, z + 0.705)][::-1], x - 0.09, y, 20); lathe(BLACK, [(0.122, z + 0.88), (0.122, z + 0.90), (0.0, z + 0.915)], x - 0.09, y, 24)


def cup(x, y, z, n=1):
    for k in range(n): q = z + 0.012 * k; lathe(CERAM + '@25', [(0.0, q), (0.026, q), (0.026, q), (0.036, q + 0.092), (0.038, q + 0.094), (0.036, q + 0.097), (0.034, q + 0.092)], x, y, 12)


def coffee_point(x0, x1, y0, y1, z):
    """A pavilion in the halls' row: oak inside, two vending machines, a counter with two coffee machines under a lit menu, a high table."""
    zf = PT + 0.006; face(TERR, ((x0 - 0.06, y0 - 0.06, zf), (x1 + 0.06, y0 - 0.06, zf), (x1 + 0.06, y1 + 0.06, zf), (x0 - 0.06, y1 + 0.06, zf)), [UP] * 4, ((x0, -y0), (x1 + 0.12, -y0), (x1 + 0.12, -y1), (x0, -y1))); box(INOX, (x1 + 0.06, y0 - 0.08, PT), (x1 + 0.08, y1 + 0.08, zf + 0.001))
    # three walls: dark outside and in, upright oak battens on both faces
    for lo, hi in (((x0 - 0.05, y0 - 0.05), (x0 + 0.05, y1 + 0.05)), ((x0, y0 - 0.05), (x1, y0 + 0.05)), ((x0, y1 - 0.05), (x1, y1 + 0.05))): rbox(BACK, (*lo, PT), (*hi, z + 0.04), 0.006, 1); col((*lo, 0.0), (*hi, z))
    def battens(a, b, out):
        a, b = Vector((*a, 0)), Vector((*b, 0)); d = (b - a).normalized(); l = (b - a).length; n = int(l / 0.075); o = Vector((*out, 0.0))
        for k in range(n): c = a + d * ((k + 0.5) * l / n) + o * 0.014; sweep(OAK + '@60', [(c.x, c.y, PT + 0.10), (c.x, c.y, z)], section(0.050, 0.028, 0.004, 1), up=o, uv=(RND.random() * 1.2, RND.random()))
        for zz in (PT + 0.05,): c, e = a + o * 0.012, b; rbox(TRIM, (min(a.x, b.x) - 0.012 * abs(o.x), min(a.y, b.y) - 0.012 * abs(o.y), PT), (max(a.x, b.x) + 0.012 * abs(o.x), max(a.y, b.y) + 0.012 * abs(o.y), PT + 0.09), 0.004, 1)
    battens((x0 - 0.05, y0 - 0.05), (x0 - 0.05, y1 + 0.05), (-1, 0)); battens((x0 + 0.05, y0 + 0.05), (x0 + 0.05, y1 - 0.05), (1, 0))
    for y, s in ((y0, 1.0), (y1, -1.0)): battens((x0 + 0.05, y + s * 0.05), (x1, y + s * 0.05), (0, s)); battens((x0 - 0.05, y - s * 0.05), (x1, y - s * 0.05), (0, -s)); rbox(TRIM, (x1 - 0.02, y - 0.085, PT), (x1 + 0.03, y + 0.085, z + 0.03), 0.010, 3)
    rbox(TRIM, (x1 - 0.03, y0 - 0.05, z - 0.14), (x1 + 0.05, y1 + 0.05, z + 0.03), 0.012, 3); small_roof(x0 - 0.28, x1 + 0.55, y0 - 0.35, y1 + 0.35, z + 0.03)
    S = Screen((x1 + 0.051, 0.5 * (y0 + y1) - 0.62, z - 0.125), (-1.0, 0.0), 1.24, 0.14); S.text(INK, 'Coffee point', 0.62, 0.035, 0.088, 0.5, 0.003)
    # the machines, the counter, the menu
    vending('drinks', x0 + 0.08, y0 + 0.62, PT); vending('snacks', x0 + 0.08, y0 + 1.60, PT); xb = x0 + 0.07; c0, c1 = y0 + 2.25, y1 - 0.10
    rbox(TRIM, (xb, c0, PT + 0.08), (xb + 0.60, c1, PT + 0.90), 0.012, 3); box(RUBBER, (xb + 0.05, c0 + 0.03, PT), (xb + 0.54, c1 - 0.03, PT + 0.10)); rbox(TERR, (xb - 0.01, c0 - 0.02, PT + 0.90), (xb + 0.65, c1 + 0.02, PT + 0.94), 0.010, 3); zc = PT + 0.94; m = 5
    for k in range(m):
        a, b = c0 + 0.02 + (c1 - c0 - 0.04) * k / m, c0 + 0.02 + (c1 - c0 - 0.04) * (k + 1) / m; rbox(OAK, (xb + 0.595, a + 0.006, PT + 0.12), (xb + 0.615, b - 0.006, PT + 0.87), 0.004, 2); rbox(INOX + '@30', (xb + 0.613, a + 0.06, PT + 0.815), (xb + 0.634, b - 0.06, PT + 0.829), 0.004, 2)
    col((xb, c0, 0.0), (xb + 0.65, c1, zc)); L = c1 - c0
    for t in (0.20, 0.50): coffee_machine(xb + 0.32, c0 + L * t, zc)
    for i in range(4): cup(xb + 0.16, c0 + L * 0.68 + 0.095 * i, zc, 16 - 3 * i); cup(xb + 0.28, c0 + L * 0.68 + 0.095 * i, zc, 6 + 3 * (i % 3))
    rbox(INOX, (xb + 0.10, c0 + L * 0.86, zc), (xb + 0.40, c0 + L * 0.96, zc + 0.12), 0.010, 3)
    for i in range(3): rbox(BLACK, (xb + 0.12 + 0.09 * i, c0 + L * 0.87, zc + 0.115), (xb + 0.19 + 0.09 * i, c0 + L * 0.95, zc + 0.122), 0.002, 1)
    for i in range(2):
        yy = c0 + 0.30 + 1.15 * i; rbox(BLACK, (xb, yy - 0.04, PT + 1.72), (xb + 0.05, yy + 1.04, PT + 2.36), 0.010, 3)
        x_, y_, cw, ch = CELL['menu']; u = lambda a, b: ((x_ + a * cw) / 2048, (y_ + b * ch) / 2048); lo, hi = (0.0, 0.62) if i == 0 else (0.215, 0.835); face(GLOWS, ((xb + 0.051, yy, PT + 1.76), (xb + 0.051, yy + 1.0, PT + 1.76), (xb + 0.051, yy + 1.0, PT + 2.32), (xb + 0.051, yy, PT + 2.32)), [(1, 0, 0)] * 4, (u(0.02, hi), u(0.98, hi), u(0.98, lo + 0.02), u(0.02, lo + 0.02)))
    a = c0 + 2.60                                                      # (a shelf with cups and a plant)
    if c1 - a > 0.5:
        for zz in (PT + 1.55, PT + 1.95): rbox(OAK, (xb, a, zz), (xb + 0.24, c1 - 0.05, zz + 0.026), 0.005, 2); box(LAMP, (xb + 0.03, a + 0.05, zz - 0.006), (xb + 0.045, c1 - 0.10, zz))
        for i in range(int((c1 - a - 0.2) / 0.13)): cup(xb + 0.13, a + 0.14 + 0.13 * i, PT + 1.576, 3 + i % 3)
    for i in range(3):                                                 # (lamps over the counter)
        yy = c0 + L * (0.18 + 0.32 * i); zl = z - 0.62; tube(BLACK, [(xb + 0.48, yy, zl + 0.13), (xb + 0.48, yy, z + 0.04)], 0.0035, 6); lathe(TRIM, [(0.115, zl), (0.108, zl + 0.035), (0.075, zl + 0.085), (0.030, zl + 0.115), (0.022, zl + 0.14), (0.0, zl + 0.145)], xb + 0.48, yy, 32); lathe('b_brass', [(0.030, zl + 0.112), (0.112, zl + 0.0)][::-1], xb + 0.48, yy, 32); lathe(LAMP, [(0.0, zl + 0.018), (0.034, zl + 0.030), (0.042, zl + 0.055), (0.026, zl + 0.085)], xb + 0.48, yy, 20)
    LIGHTS.append((xb + 1.1, 0.5 * (y0 + y1) + 0.8, z - 0.35)); LIGHTS.append((xb + 1.3, y0 + 1.1, z - 0.35))
    light_case('town', x0 + 1.45, y1 - 0.08, (0.0, -1.0), PT + 0.72, 0.86)
    tx, ty = x1 - 0.55, y1 - 1.30                                      # (a high table, three stools)
    lathe(TRIM, [(0.0, PT), (0.23, PT), (0.23, PT), (0.23, PT + 0.012), (0.06, PT + 0.030), (0.034, PT + 0.08), (0.030, PT + 1.0), (0.10, PT + 1.055)], tx, ty, 32); lathe(OAK, [(0.0, PT + 1.055), (0.315, PT + 1.055), (0.33, PT + 1.066), (0.33, PT + 1.084), (0.318, PT + 1.092), (0.318, PT + 1.092), (0.0, PT + 1.092)], tx, ty, 48); col((tx - 0.2, ty - 0.2, 0.0), (tx + 0.2, ty + 0.2, PT + 1.09)); cup(tx + 0.10, ty - 0.12, PT + 1.092)
    for a in (2.4, 4.4): stool(tx + 0.52 * math.cos(a), ty + 0.52 * math.sin(a))


def stool(x, y):
    lathe(TRIM, [(0.0, PT), (0.19, PT), (0.19, PT), (0.19, PT + 0.010), (0.05, PT + 0.026), (0.026, PT + 0.07), (0.022, PT + 0.70)], x, y, 28); lathe('b_leather_c', [(0.0, PT + 0.70), (0.16, PT + 0.70), (0.178, PT + 0.715), (0.180, PT + 0.745), (0.165, PT + 0.768), (0.08, PT + 0.775), (0.0, PT + 0.772)], x, y, 32)
    tube(INOX, [(x + 0.14 * math.cos(t), y + 0.14 * math.sin(t), PT + 0.26) for t in (TAU * i / 24 for i in range(25))], 0.008, 8); [tube(INOX, [(x + s * 0.02, y, PT + 0.26), (x + s * 0.14, y, PT + 0.26)], 0.006, 8) for s in (-1, 1)]; col((x - 0.15, y - 0.15, 0.0), (x + 0.15, y + 0.15, PT + 0.77))


def mast(x, y, arms, h=7.4):
    """A lamp mast: a tapering tube, a flat round-edged head on a bowed arm."""
    z = 0.0; lathe(TRIM, [(0.15, z - 0.3), (0.15, z + 0.20), (0.142, z + 0.215), (0.142, z + 0.215), (0.095, z + 0.225), (0.088, z + 1.1), (0.088, z + 1.1), (0.074, z + 1.13), (0.050, h - 0.06), (0.050, h - 0.06), (0.044, h - 0.02), (0.0, h)], x, y, 24); rbox(TRIM, (x - 0.03, y - 0.092, 0.55), (x + 0.03, y - 0.070, 0.95), 0.006, 2)
    for sx, sy in arms:
        tube(TRIM, bow((x, y, h - 0.42), (x + sx * 0.25, y + sy * 0.25, h - 0.02), (x + sx * 0.95, y + sy * 0.95, h - 0.02), 14), [0.034 - 0.012 * i / 14 for i in range(15)], 14); lx, ly = x + sx * 1.25, y + sy * 1.25; a, b = (0.38, 0.13) if sx else (0.13, 0.38)
        rbox(TRIM, (lx - a, ly - b, h - 0.055), (lx + a, ly + b, h + 0.005), 0.026, 4); a, b = a - 0.05, b - 0.04; rbox(LAMP, (lx - a, ly - b, h - 0.060), (lx + a, ly + b, h - 0.045), 0.004, 1); LIGHTS.append((lx, ly, h - 0.2))
        for i in range(5): q = -0.6 + 0.3 * i; box(TRIM + '@40', *(((lx + q * 0.38 - 0.006, ly - 0.10, h), (lx + q * 0.38 + 0.006, ly + 0.10, h + 0.02)) if sx else ((lx - 0.10, ly + q * 0.38 - 0.006, h), (lx + 0.10, ly + q * 0.38 + 0.006, h + 0.02))))
    col((x - 0.1, y - 0.1, 0.0), (x + 0.1, y + 0.1, h))


# ================================================================== the gates' booths and the frames one walks through
def guard_booth(x0, x1, y0, y1, z, s, number):
    """A guard's booth beside a lane in: a rounded plinth in panels, slim frames, glass all round with a dark band on top, a thin roof with
    a lit edge and its cooler; a desk, two screens, a lamp; a badge reader outside at the driver's window. s: +1 the lane is north of it."""
    zs, zt = z + 0.94, z + 2.36; ym = 0.5 * (y0 + y1); yl = y1 if s > 0 else y0
    # (a room: four walls on a floor, round posts on the corners, the navy band and the plinth run along the outside, a sill on top)
    w = 0.07; zf = z + 0.06; rbox(RUBBER, (x0 + 0.02, y0 + 0.02, z - 0.02), (x1 - 0.02, y1 - 0.02, zf), 0.004, 1)
    for lo, hi, out in (((x0 + 0.05, y0), (x1 - 0.05, y0 + w), (0, -1)), ((x0 + 0.05, y1 - w), (x1 - 0.05, y1), (0, 1)), ((x0, y0 + 0.05), (x0 + w, y1 - 0.05), (-1, 0)), ((x1 - w, y0 + 0.05), (x1, y1 - 0.05), (1, 0))):
        rbox(CONC, (*lo, z - 0.02), (*hi, zs), 0.006, 1)
        for g, o, a, b in ((NAVY, 0.008, z + 0.52, z + 0.70), (TRIM, 0.012, z - 0.02, z + 0.10)): rbox(g, (lo[0] + min(0, out[0] * o), lo[1] + min(0, out[1] * o), a), (hi[0] + max(0, out[0] * o), hi[1] + max(0, out[1] * o), b), 0.004, 1)
        rbox(TRIM, (lo[0] - (0.035 if out[0] <= 0 else 0.0), lo[1] - (0.035 if out[1] <= 0 else 0.0), zs), (hi[0] + (0.035 if out[0] >= 0 else 0.0), hi[1] + (0.035 if out[1] >= 0 else 0.0), zs + 0.045), 0.014, 3)
    for px in (x0 + 0.045, x1 - 0.045):
        for py in (y0 + 0.045, y1 - 0.045): lathe(TRIM, [(0.062, z - 0.02), (0.062, zs + 0.044), (0.062, zs + 0.044), (0.0, zs + 0.046)], px, py, 24)
    n = max(2, int(round((x1 - x0) / 0.78)))
    for k in range(1, n):
        x = x0 + (x1 - x0) * k / n
        for y in (y0 - 0.001, y1 + 0.001): box(RUBBER + '@30', (x - 0.003, y - 0.001, z + 0.10), (x + 0.003, y + 0.001, z + 0.52)); box(RUBBER + '@30', (x - 0.003, y - 0.001, z + 0.70), (x + 0.003, y + 0.001, zs))
    t = 0.045; g0, g1 = zs + 0.045, zt
    for px in (x0 + t / 2, 0.5 * (x0 + x1), x1 - t / 2):
        for py in (y0 + t / 2, y1 - t / 2): rbox(TRIM, (px - t / 2, py - t / 2, g0), (px + t / 2, py + t / 2, g1), 0.010, 3)
    for y in (y0 + t / 2, y1 - t / 2):
        for zz in (g0 + 0.015, g1 - 0.30): rbox(TRIM, (x0 + t, y - 0.014, zz - 0.015), (x1 - t, y + 0.014, zz + 0.015), 0.004, 1)
        box(RUBBER, (x0 + t, y - 0.004, g1 - 0.29), (x1 - t, y + 0.004, g1))
    for x in (x0 + t / 2, x1 - t / 2):
        for zz in (g0 + 0.015, g1 - 0.30): rbox(TRIM, (x - 0.014, y0 + t, zz - 0.015), (x + 0.014, y1 - t, zz + 0.015), 0.004, 1)
        box(RUBBER, (x - 0.004, y0 + t, g1 - 0.29), (x + 0.004, y1 - t, g1))
    e = 0.5 * t
    for (a, b) in (((x0 + e, y0 + e), (x1 - e, y0 + e)), ((x1 - e, y0 + e), (x1 - e, y1 - e)), ((x1 - e, y1 - e), (x0 + e, y1 - e)), ((x0 + e, y1 - e), (x0 + e, y0 + e))): quad2('o_glass', (*a, g0), (*b, g0), (*b, g1), (*a, g1))
    xw = x0 + 1.05; rbox(TRIM, (xw - 0.42, yl + s * 0.004 - 0.014, g0 + 0.02), (xw + 0.42, yl + s * 0.004 + 0.014, g0 + 0.045), 0.004, 1)      # (the hatch: rails, a handle, a shelf outside)
    for q in (-0.42, 0.0, 0.42): rbox(TRIM, (xw + q - 0.012, yl - 0.016, g0 + 0.03), (xw + q + 0.012, yl + 0.016, g1 - 0.31), 0.004, 1)
    rbox(INOX, (xw - 0.40, min(yl, yl + s * 0.16), zs + 0.010), (xw + 0.40, max(yl, yl + s * 0.16), zs + 0.030), 0.008, 2); rbox(INOX + '@25', (xw + 0.02, yl + min(0, s * 0.03), g0 + 0.36), (xw + 0.035, yl + max(0, s * 0.03), g0 + 0.56), 0.004, 2)
    # the roof
    rbox(TRIM, (x0 - 0.24, y0 - 0.12, zt), (x1 + 0.24, y1 + 0.12, zt + 0.15), 0.070, 6); rbox('b_oak', (x0 - 0.16, y0 - 0.05, zt - 0.012), (x1 + 0.16, y1 + 0.05, zt + 0.02), 0.004, 1); box(LAMP, (x0 + 0.35, ym - 0.035, zt - 0.018), (x1 - 0.35, ym + 0.035, zt - 0.010))
    for f, ye in ((1.0, y1 + 0.12), (-1.0, y0 - 0.12)): box(LAMP, (x0 - 0.10, min(ye, ye + f * 0.004), zt + 0.060), (x1 + 0.10, max(ye, ye + f * 0.004), zt + 0.088))
    cx = x1 - 0.55; rbox('b_white', (cx - 0.36, ym - 0.22, zt + 0.17), (cx + 0.36, ym + 0.22, zt + 0.45), 0.03, 3)
    for sx in (-0.28, 0.28): box(RUBBER, (cx + sx - 0.03, ym - 0.20, zt + 0.14), (cx + sx + 0.03, ym + 0.20, zt + 0.18))
    lathe(BLACK, [(0.0, zt + 0.452), (0.165, zt + 0.452)][::-1], cx, ym, 28); [tube(INOX + '@40', [(cx + r * math.cos(TAU * i / 24), ym + r * math.sin(TAU * i / 24), zt + 0.458) for i in range(25)], 0.0035, 6) for r in (0.05, 0.09, 0.13, 0.17)]; tube(INOX + '@40', [(cx - 0.17, ym, zt + 0.458), (cx + 0.17, ym, zt + 0.458)], 0.004, 6)
    tube(TRIM, [(x0 + 0.25, ym, zt + 0.14), (x0 + 0.25, ym, zt + 0.95)], [0.010, 0.004], 8)
    # inside: the desk along the lane, two screens, keys, a telephone, a lamp, a mug
    a, b = sorted((yl - s * 0.46, yl - s * 0.07)); rbox(OAK, (x0 + 0.075, a, zs - 0.10), (x1 - 0.075, b, zs - 0.06), 0.008, 2); yd = yl - s * 0.20; F = '@28'; zd = zs - 0.06
    for k, xm in enumerate((x0 + 0.62, x0 + 1.22)):
        rbox(BLACK, (xm - 0.26, yd - 0.012, zd + 0.13), (xm + 0.26, yd + 0.012, zd + 0.45), 0.008, 2); rbox('screen', (xm - 0.245, yd - s * 0.0135 - 0.0015, zd + 0.145), (xm + 0.245, yd - s * 0.0135 + 0.0015, zd + 0.435), 0.001, 1); rbox(BLACK + F, (xm - 0.03, yd - 0.01, zd), (xm + 0.03, yd + 0.01, zd + 0.16), 0.006, 2); rbox(BLACK + F, (xm - 0.11, yd - 0.07, zd), (xm + 0.11, yd + 0.07, zd + 0.010), 0.004, 2)
    yk = yl - s * 0.36; rbox(BLACK + F, (x0 + 0.70, yk - 0.065, zd), (x0 + 1.12, yk + 0.065, zd + 0.018), 0.005, 2)
    for i in range(12):
        for j in range(4): rbox('b_white' + F, (x0 + 0.715 + 0.0325 * i, yk - 0.055 + 0.028 * j, zd + 0.017), (x0 + 0.742 + 0.0325 * i, yk - 0.032 + 0.028 * j, zd + 0.023), 0.002, 1)
    xt = x1 - 0.75; rbox(BLACK + F, (xt - 0.09, yk - 0.09, zd), (xt + 0.09, yk + 0.09, zd + 0.045), 0.010, 3); tube(BLACK + F, bent([(xt - 0.055, yk - 0.075, zd + 0.052), (xt - 0.055, yk - 0.075, zd + 0.082), (xt - 0.055, yk + 0.075, zd + 0.082), (xt - 0.055, yk + 0.075, zd + 0.052)], 0.02, 4), 0.017, 10)
    cup(x0 + 1.32, yk, zd); xl = x1 - 0.42; lathe(TRIM + F, [(0.0, zd), (0.07, zd), (0.07, zd), (0.068, zd + 0.012), (0.010, zd + 0.018), (0.007, zd + 0.05)], xl, yd, 20); tube(TRIM + F, bent([(xl, yd, zd + 0.02), (xl + 0.10, yd, zd + 0.30), (xl - 0.12, yd - s * 0.06, zd + 0.42)], 0.03, 5), 0.007, 10); lathe(TRIM + F, [(0.055, zd + 0.375), (0.040, zd + 0.42), (0.014, zd + 0.445), (0.0, zd + 0.447)], xl - 0.13, yd - s * 0.06, 20)
    # a chair, drawers under the desk
    ch, cy_ = x0 + 1.0, yl - s * 0.70; lathe(TRIM + F, [(0.0, zf), (0.20, zf), (0.20, zf), (0.20, zf + 0.012), (0.05, zf + 0.03), (0.026, zf + 0.07), (0.022, zf + 0.58)], ch, cy_, 24); rbox('b_leather' + F, (ch - 0.21, cy_ - 0.19, zf + 0.58), (ch + 0.21, cy_ + 0.19, zf + 0.655), 0.035, 4)
    yb = cy_ - s * 0.185; rbox('b_leather' + F, (ch - 0.20, yb - 0.028, zf + 0.76), (ch + 0.20, yb + 0.028, zf + 1.14), 0.026, 4); tube(TRIM + F, [(ch, yb - s * 0.03, zf + 0.60), (ch, yb - s * 0.035, zf + 0.95)], 0.012, 8)
    rbox(TRIM + F, (x1 - 0.60, a + 0.02, zf), (x1 - 0.16, b - 0.01, zs - 0.105), 0.006, 1); fa = a + 0.02 if s > 0 else b - 0.01
    for i in range(3): rbox('b_white' + F, (x1 - 0.59, min(fa, fa - s * 0.008), zf + 0.03 + 0.25 * i), (x1 - 0.17, max(fa, fa - s * 0.008), zf + 0.265 + 0.25 * i), 0.003, 1); rbox(INOX + F, (x1 - 0.46, min(fa - s * 0.010, fa - s * 0.026), zf + 0.225 + 0.25 * i), (x1 - 0.30, max(fa - s * 0.010, fa - s * 0.026), zf + 0.235 + 0.25 * i), 0.002, 1)
    # the badge reader on its arm
    rx = x0 + 1.75; rbox(TRIM, (rx - 0.10, min(yl, yl + s * 0.13), z + 0.98), (rx + 0.10, max(yl, yl + s * 0.13), z + 1.28), 0.022, 4); f = yl + s * 0.1305
    rbox('screen', (rx - 0.075, min(f - s * 0.002, f + s * 0.003), z + 1.12), (rx + 0.075, max(f - s * 0.002, f + s * 0.003), z + 1.25), 0.002, 1); cyl('g_sig_g', (rx, f - s * 0.004, z + 1.045), (rx, f + s * 0.006, z + 1.045), 0.022, 16)
    for r in (0.034, 0.045): tube(INOX + '@20', [(rx + r * math.cos(TAU * i / 20), f + s * 0.002, z + 1.045 + r * math.sin(TAU * i / 20)) for i in range(21)], 0.002, 6)
    col((x0, y0, 0.0), (x1, y1, zt + 0.16))


def walk_frame(x, yc):
    """A frame one walks through: two rounded pillars with dark glass faces and a line of light, a head with a lamp and a small screen."""
    z = TOP + 0.01; zt = 2.24
    for s in (-1.0, 1.0):
        y = yc + s * 0.50; rbox('b_white', (x - 0.31, y - 0.085, z), (x + 0.31, y + 0.085, zt), 0.070, 6); rbox(TRIM, (x - 0.33, y - 0.10, z), (x + 0.33, y + 0.10, z + 0.09), 0.05, 4)
        for f in (-1.0, 1.0): rbox(BLACK, (x - 0.225, y + f * 0.086 - 0.003, z + 0.16), (x + 0.225, y + f * 0.086 + 0.003, zt - 0.14), 0.0025, 1); rbox('g_sig_g', (x + f * 0.3095 - 0.003, y - 0.008, z + 0.22), (x + f * 0.3095 + 0.003, y + 0.008, zt - 0.20), 0.002, 1)
        for sx in (-0.26, 0.26): lathe(INOX + '@20', [(0.012, z + 0.09), (0.012, z + 0.096), (0.0, z + 0.099)], x + sx, y + s * 0.0, 12)
        col((x - 0.32, y - 0.09, 0.0), (x + 0.32, y + 0.09, 2.22))
    rbox('b_white', (x - 0.31, yc - 0.585, zt - 0.02), (x + 0.31, yc + 0.585, zt + 0.22), 0.070, 6)
    for f in (-1.0, 1.0): rbox(BLACK, (x + f * 0.309 - 0.004, yc - 0.40, zt + 0.045), (x + f * 0.309 + 0.004, yc + 0.40, zt + 0.155), 0.003, 1); xf = x + f * 0.3135; box('g_sig_g', (min(xf, xf + f * 0.002), yc - 0.36, zt + 0.092), (max(xf, xf + f * 0.002), yc - 0.02, zt + 0.108))
    S = Screen((x + 0.3135, yc + 0.03, zt + 0.045), (-1.0, 0.0), 0.36, 0.11); S.arrow(INK, 0.18, 0.055, 0.070, 0)

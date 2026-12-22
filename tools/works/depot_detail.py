# THE ROAD WORKS DEPOT, second look (2026-12-22): the shaped machines, the buildings' dressing, the worn yard and what
# stands about in it. Run by make_depot.py (exec, after its own definitions, before its BUILD part): it uses that file's
# helpers and replaces wheel_loader / compressor / skip. The layout is make_depot.py's: bays, gate, doors, seats and the
# people's ways do not move, because the teams and the bin lorry drive by them.
from mathutils.geometry import tessellate_polygon


# ------------------------------------------------------------------ helpers: chamfers, profiles, turned parts
def _vt(fr, n): return Vector((n[0] * fr.c - n[1] * fr.s, n[0] * fr.s + n[1] * fr.c, n[2]))


def ptri(fr, g, P, N=None):
    """A triangle in a frame; its winding follows its normals."""
    W = [Vector(fr(p)) for p in P]
    fn = (W[1] - W[0]).cross(W[2] - W[0])
    if fn.length < 1e-12: return
    if N is None: tri(g, *W); return
    M = [_vt(fr, n) for n in N]
    if fn.dot(M[0] + M[1] + M[2]) < 0.0: W = [W[0], W[2], W[1]]; M = [M[0], M[2], M[1]]
    tri(g, W[0], W[1], W[2], M)


def pquad(fr, g, a, b, c, d, N):
    ptri(fr, g, (a, b, c), (N[0], N[1], N[2])); ptri(fr, g, (a, c, d), (N[0], N[2], N[3]))


W0 = Frame(0.0, 0.0, 0.0, 0.0)              # the plot's own frame


def cbox(fr, g, lo, hi, c=0.02):
    """A box with chamfered edges."""
    lo, hi = [min(a, b) for a, b in zip(lo, hi)], [max(a, b) for a, b in zip(lo, hi)]
    c = min(c, 0.45 * min(hi[i] - lo[i] for i in range(3)))
    def P(s, ax): return tuple((hi[i] if s[i] > 0 else lo[i]) if i == ax else (hi[i] - c if s[i] > 0 else lo[i] + c) for i in range(3))
    for ax in range(3):
        a1, a2 = (ax + 1) % 3, (ax + 2) % 3
        for sg in (-1, 1):
            q = []
            for s1, s2 in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                s = [0, 0, 0]; s[ax] = sg; s[a1] = s1; s[a2] = s2; q.append(P(s, ax))
            n = [0, 0, 0]; n[ax] = sg
            pquad(fr, g, *q, [n] * 4)
        for s1 in (-1, 1):
            for s2 in (-1, 1):
                sa = [0, 0, 0]; sa[ax] = -1; sa[a1] = s1; sa[a2] = s2
                sb = list(sa); sb[ax] = 1
                n = [0, 0, 0]; n[a1] = s1; n[a2] = s2
                pquad(fr, g, P(sa, a1), P(sb, a1), P(sb, a2), P(sa, a2), [n] * 4)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                s = (sx, sy, sz); ptri(fr, g, (P(s, 0), P(s, 1), P(s, 2)), [s] * 3)


def prism(fr, g, poly, y0, y1, c=0.02, smooth=0.80):
    """An outline in the frame's (x, z), pushed out along y from y0 to y1, its end edges chamfered. Edges that meet
    at a small angle are shaded round (`smooth`: the cosine from which on)."""
    pts = [Vector((p[0], p[1])) for p in poly]; n = len(pts)
    if sum(pts[i].x * pts[(i + 1) % n].y - pts[(i + 1) % n].x * pts[i].y for i in range(n)) < 0.0: pts.reverse()
    en = []
    for i in range(n):
        d = (pts[(i + 1) % n] - pts[i]).normalized(); en.append(Vector((d.y, -d.x)))
    if y1 < y0: y0, y1 = y1, y0
    c = min(c, 0.45 * (y1 - y0))
    ins = [pts[i] - (en[i - 1] + en[i]) * (c / max(0.35, 1.0 + en[i - 1].dot(en[i]))) for i in range(n)]
    def vn(i, e):                                                       # the normal of corner i as edge e sees it
        o = en[i - 1] if e == i else en[i % n]
        return (en[e] + o).normalized() if en[e].dot(o) > smooth else en[e]
    for i in range(n):
        j = (i + 1) % n; a, b = pts[i], pts[j]; na, nb = vn(i, i), vn(j, i)
        pquad(fr, g, (a.x, y0 + c, a.y), (b.x, y0 + c, b.y), (b.x, y1 - c, b.y), (a.x, y1 - c, a.y), [(na.x, 0, na.y), (nb.x, 0, nb.y), (nb.x, 0, nb.y), (na.x, 0, na.y)])
        for ye, yi, sg in ((y0, y0 + c, -1), (y1, y1 - c, 1)):
            if c > 0.0:
                p, q = ins[i], ins[j]
                pquad(fr, g, (a.x, yi, a.y), (b.x, yi, b.y), (q.x, ye, q.y), (p.x, ye, p.y), [(en[i].x, sg, en[i].y)] * 4)
    for a, b, d in tessellate_polygon([[Vector((p.x, p.y, 0.0)) for p in ins]]):
        for ye, sg in ((y0, -1), (y1, 1)): ptri(fr, g, [(ins[k].x, ye, ins[k].y) for k in (a, b, d)], [(0, sg, 0)] * 3)


def turned(fr, g, ctr, prof, seg=28, axis='y', sharp=0.75):
    """A profile of (radius, along) turned about an axis through ctr; going along the axis its outside is outward."""
    n = len(prof); sn = []
    for i in range(n - 1):
        dr, da = prof[i + 1][0] - prof[i][0], prof[i + 1][1] - prof[i][1]
        l = math.hypot(dr, da) or 1.0; sn.append((da / l, -dr / l))
    def vn(i, s):
        o = s - 1 if i == s else s + 1
        if o < 0 or o >= n - 1 or sn[s][0] * sn[o][0] + sn[s][1] * sn[o][1] < sharp: return sn[s]
        a, b = sn[s][0] + sn[o][0], sn[s][1] + sn[o][1]; l = math.hypot(a, b) or 1.0
        return (a / l, b / l)
    def at(r, a, t, o=ctr):
        u, v = r * math.cos(t), r * math.sin(t)
        q = (u, a, v) if axis == 'y' else (u, v, a) if axis == 'z' else (a, u, v)
        return (q[0] + o[0], q[1] + o[1], q[2] + o[2])
    Z = (0.0, 0.0, 0.0)
    for s in range(n - 1):
        (r0, a0), (r1, a1) = prof[s], prof[s + 1]; n0, n1 = vn(s, s), vn(s + 1, s)
        for k in range(seg):
            t0, t1 = TAU * k / seg, TAU * (k + 1) / seg
            pquad(fr, g, at(r0, a0, t0), at(r0, a0, t1), at(r1, a1, t1), at(r1, a1, t0),
                  [at(n0[0], n0[1], t0, Z), at(n0[0], n0[1], t1, Z), at(n1[0], n1[1], t1, Z), at(n1[0], n1[1], t0, Z)])


def bend(pts, rd, n=4):
    """The inner corners of a polyline made round."""
    P = [Vector(p) for p in pts]; out = [P[0]]
    for i in range(1, len(P) - 1):
        d1, d2 = P[i - 1] - P[i], P[i + 1] - P[i]; l1, l2 = d1.length, d2.length
        t = min(rd, 0.45 * l1, 0.45 * l2); a, b = P[i] + d1 * (t / l1), P[i] + d2 * (t / l2)
        for k in range(n + 1): s = k / n; out.append(a * (1 - s) ** 2 + P[i] * 2 * s * (1 - s) + b * s * s)
    return out + [P[-1]]


def hose(fr, g, pts, r, seg=8, rd=0.0):
    """A round tube along a polyline (its corners rounded by rd), its shading continuous."""
    P = bend(pts, rd) if rd > 0.0 else [Vector(p) for p in pts]; n = len(P)
    T = [(P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized() for i in range(n)]
    u = T[0].cross(Vector((0, 0, 1)))
    if u.length < 1e-3: u = T[0].cross(Vector((1, 0, 0)))
    R = []
    for t in T:
        u = (u - t * u.dot(t)).normalized(); v = t.cross(u)
        R.append([u * math.cos(TAU * k / seg) + v * math.sin(TAU * k / seg) for k in range(seg)])
    for i in range(n - 1):
        for k in range(seg):
            a, b, c, d = R[i][k], R[i][(k + 1) % seg], R[i + 1][(k + 1) % seg], R[i + 1][k]
            pquad(fr, g, P[i] + a * r, P[i] + b * r, P[i + 1] + c * r, P[i + 1] + d * r, [a, b, c, d])
    for i, sg in ((0, -1.0), (n - 1, 1.0)):
        for k in range(seg): ptri(fr, g, (P[i], P[i] + R[i][k] * r, P[i] + R[i][(k + 1) % seg] * r), [T[i] * sg] * 3)


def arc(cx, cz, r, a0, a1, n):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def band(path_out, path_in): return list(path_out) + list(reversed(path_in))


class near:
    """with near(40): what is made inside is drawn only that near (metres)."""
    def __init__(self, m): self.m = m
    def __enter__(self): self.old = KEY['near']; KEY['near'] = self.m
    def __exit__(self, *a): KEY['near'] = self.old


def bolts(fr, g, a, b, n, out, r=0.014):
    a, b, o = Vector(a), Vector(b), Vector(out)
    for i in range(n):
        p = a.lerp(b, (i + 0.5) / n); fr.cyl(g, p, p + o * 0.012, r, 6)


# ------------------------------------------------------------------ wheels and tracks
def big_tyre(fr, c, R, w, out, rim='q_yellow', lugs=18):
    """An earth-mover's tyre: round shoulders, a deep chevron tread, a dished rim with its lock ring and nuts.
    out: +1 / -1, the side the dish faces."""
    h = w * 0.5; ri = R * 0.56
    turned(fr, 'q_tyre', c, [(ri, -h * 0.80), (R * 0.70, -h * 0.98), (R * 0.84, -h), (R * 0.93, -h * 0.88), (R * 0.965, -h * 0.55), (R * 0.97, 0.0),
                             (R * 0.965, h * 0.55), (R * 0.93, h * 0.88), (R * 0.84, h), (R * 0.70, h * 0.98), (ri, h * 0.80)], 32, sharp=0.5)
    for k in range(lugs):
        for s in (-1, 1):
            a = TAU * (k + (0.5 if s > 0 else 0.0)) / lugs
            def L(t, v, r): return (c[0] + r * math.cos(a + t), c[1] + s * v, c[2] + r * math.sin(a + t))
            v0, v1, v2 = -0.04 * w, h * 0.62, h * 1.0
            t0, t1, t2, dw = 0.0, 0.13, 0.20, 0.075
            ro, r1, r2 = R * 1.025, R * 1.02, R * 0.90
            A = [L(t0 - dw, v0, ro), L(t0 + dw, v0, ro), L(t1 + dw, v1, r1), L(t1 - dw, v1, r1)]
            B = [L(t1 - dw, v1, r1), L(t1 + dw, v1, r1), L(t2 + dw, v2, r2), L(t2 - dw, v2, r2)]
            Ai = [L(t0 - dw * 1.3, v0, R * 0.95), L(t0 + dw * 1.3, v0, R * 0.95), L(t1 + dw * 1.3, v1, R * 0.94), L(t1 - dw * 1.3, v1, R * 0.94)]
            Bi = [Ai[3], Ai[2], L(t2 + dw * 1.3, v2 * 0.97, R * 0.82), L(t2 - dw * 1.3, v2 * 0.97, R * 0.82)]
            up = (math.cos(a + 0.08), 0.0, math.sin(a + 0.08)); sd = (-math.sin(a), 0.0, math.cos(a)); si = (math.sin(a), 0.0, -math.cos(a))
            so = (up[0] * 0.5, s * 0.85, up[2] * 0.5)
            pquad(fr, 'q_tyre', *A, [up] * 4); pquad(fr, 'q_tyre', *B, [so] * 4)
            pquad(fr, 'q_tyre', A[1], A[2], Ai[2], Ai[1], [sd] * 4); pquad(fr, 'q_tyre', A[0], A[3], Ai[3], Ai[0], [si] * 4)
            pquad(fr, 'q_tyre', B[1], B[2], Bi[2], Bi[1], [sd] * 4); pquad(fr, 'q_tyre', B[0], B[3], Bi[3], Bi[0], [si] * 4)
            pquad(fr, 'q_tyre', A[0], A[1], Ai[1], Ai[0], [(0, -s, 0)] * 4); pquad(fr, 'q_tyre', B[3], B[2], Bi[2], Bi[3], [(0, s, 0)] * 4)
    # the rim, from the outer lock ring down into the dish and up over the hub; the inner side a plain disc
    d = [(0.0, 0.42), (0.10, 0.42), (0.16, 0.36), (0.20, 0.10), (0.36, 0.06), (0.44, 0.20), (0.50, 0.66), (0.535, 0.72), (0.57, 0.80), (0.575, 0.76)]
    prof = [(R * r, h * a) for r, a in d]
    if out > 0: turned(fr, rim, c, list(reversed(prof)), 28)
    else: turned(fr, rim, c, [(r, -a) for r, a in prof], 28)
    turned(fr, 'q_black', c, [(0.0, -out * h * 0.5 - 0.001), (ri, -out * h * 0.5 - 0.001)] if out > 0 else [(ri, h * 0.5), (0.0, h * 0.5)], 20)
    with near(70):
        for k in range(12):
            a = TAU * k / 12; p = (c[0] + R * 0.28 * math.cos(a), c[1] + out * h * 0.07, c[2] + R * 0.28 * math.sin(a))
            fr.cyl('q_steel', p, (p[0], p[1] + out * 0.035, p[2]), 0.022, 6)


def crawler(fr, x0, x1, y0, y1, r, z0=0.0):
    """A crawler track between two wheel centres: the pads on their chain, idler, sprocket, rollers, the side frame."""
    L = x1 - x0; per = 2 * L + TAU * r; n = int(per / 0.17); zc = z0 + r
    def at(s, rr):
        s %= per
        if s < L: return (x0 + s, zc - rr), (0.0, -1.0)
        s -= L
        if s < math.pi * r: a = -0.5 * math.pi + s / r; return (x1 + rr * math.cos(a), zc + rr * math.sin(a)), (math.cos(a), math.sin(a))
        s -= math.pi * r
        if s < L: return (x1 - s, zc + rr), (0.0, 1.0)
        a = 0.5 * math.pi + (s - L) / r; return (x0 + rr * math.cos(a), zc + rr * math.sin(a)), (math.cos(a), math.sin(a))
    for k in range(n):
        s0, s1 = per * (k + 0.06) / n, per * (k + 0.94) / n
        (a, na), (b, nb) = at(s0, r), at(s1, r); (ai, _), (bi, _) = at(s0, r - 0.05), at(s1, r - 0.05)
        N = [(na[0], 0, na[1]), (nb[0], 0, nb[1]), (nb[0], 0, nb[1]), (na[0], 0, na[1])]
        pquad(fr, 'q_tyre', (a[0], y0, a[1]), (b[0], y0, b[1]), (b[0], y1, b[1]), (a[0], y1, a[1]), N)
        t = (b[0] - a[0], 0, b[1] - a[1]); m = (-t[0], 0, -t[2])
        pquad(fr, 'q_tyre', (b[0], y0, b[1]), (b[0], y1, b[1]), (bi[0], y1, bi[1]), (bi[0], y0, bi[1]), [t] * 4)
        pquad(fr, 'q_tyre', (a[0], y0, a[1]), (a[0], y1, a[1]), (ai[0], y1, ai[1]), (ai[0], y0, ai[1]), [m] * 4)
        for y, sg in ((y0, -1), (y1, 1)): pquad(fr, 'q_tyre', (a[0], y, a[1]), (b[0], y, b[1]), (bi[0], y, bi[1]), (ai[0], y, ai[1]), [(0, sg, 0)] * 4)
    for y, sg in ((y0 + 0.05, -1), (y1 - 0.05, 1)):
        for x, rr in ((x0, r - 0.07), (x1, r - 0.07)):
            prof = [(0.0, 0.05), (rr * 0.3, 0.05), (rr * 0.35, 0.0), (rr * 0.75, 0.0), (rr * 0.8, 0.03), (rr, 0.03), (rr, -0.06)]
            if sg > 0: turned(fr, 'q_steel', (x, y, zc), list(reversed(prof)), 20)
            else: turned(fr, 'q_steel', (x, y, zc), [(q, -a) for q, a in prof], 20)
        nr = max(2, int(L / 0.42))
        for k in range(nr): fr.cyl('q_steel', (x0 + L * (k + 0.5) / nr, y, z0 + 0.15), (x0 + L * (k + 0.5) / nr, y + sg * 0.03, z0 + 0.15), 0.10, 14)
    prism(fr, 'q_paint_k', [(x0 + r * 0.55, zc - 0.06), (x1 - r * 0.55, zc - 0.06), (x1 - r * 0.55, zc + 0.10), (x0 + r * 0.55, zc + 0.10)], y0 + 0.02, y1 - 0.02)


def beacon(fr, x, y, z):
    turned(fr, 'q_paint_k', (x, y, z), [(0.075, 0.0), (0.075, 0.03), (0.06, 0.04)], 14, 'z')
    turned(fr, 'q_lamp_a', (x, y, z), [(0.06, 0.04), (0.06, 0.13), (0.045, 0.16), (0.0, 0.17)], 14, 'z')


def lamp_unit(fr, x, y, z, s=1, r=0.07, g='q_lamp_w'):
    """A round work lamp looking along s * x."""
    p = [(0.0, -0.09), (r * 0.7, -0.07), (r * 1.1, -0.01), (r * 1.1, 0.02), (r, 0.02)]
    turned(fr, 'q_paint_k', (x, y, z), p if s > 0 else [(a, -b) for a, b in reversed(p)], 14, 'x')
    fr.cyl(g, (x, y, z), (x + s * 0.012, y, z), r, 14)


def grab_rail(fr, g, pts, r=0.016): hose(fr, g, pts, r, 7, 0.08)


# ------------------------------------------------------------------ THE WHEEL LOADER
def wheel_loader(x, y, ang, lift=0.3, s=0.8):
    """An articulated wheel loader, 9 units long before its scale: rear frame, sloping hood and counterweight, the cab
    over the joint, Z-bar arms and a curved bucket."""
    fr = Frame(x, y, TOP, ang, s); Y = 'q_yellow'; R = 0.95
    for xx in (-1.6, 1.6):
        for sd in (-1, 1): big_tyre(fr, (xx, sd * 1.12, R), R, 0.66, sd)
        fr.cyl('q_paint_k', (xx, -0.95, R), (xx, 0.95, R), 0.17, 12)
        turned(fr, 'q_paint_k', (xx, 0.0, R), [(0.17, -0.42), (0.36, -0.22), (0.38, 0.22), (0.17, 0.42)], 16)
    # the rear frame, the hood, the counterweight
    prism(fr, 'q_paint_k', [(-3.7, 0.95), (-0.35, 0.95), (-0.35, 1.45), (-3.7, 1.45)], -0.52, 0.52)
    hood = [(-3.95, 1.25)] + arc(-3.55, 2.02, 0.42, 180, 97, 6) + [(-1.12, 2.62), (-1.05, 2.55), (-1.05, 1.42)]
    prism(fr, Y, hood, -0.84, 0.84, 0.07)
    prism(fr, 'q_paint_k', [(-4.12, 0.72), (-4.22, 0.95), (-4.22, 1.50), (-4.08, 1.72), (-3.35, 1.72), (-3.05, 1.35), (-3.05, 0.72)], -1.12, 1.12, 0.06)
    with near(120):
        for sd in (-1, 1):
            cbox(fr, 'q_black', (-3.45, sd * 0.842, 1.75), (-2.35, sd * 0.852, 2.28), 0.004)
            for k in range(8): prism(fr, Y, [(-3.42, 1.79 + 0.06 * k), (-2.38, 1.79 + 0.06 * k), (-2.38, 1.805 + 0.06 * k), (-3.42, 1.82 + 0.06 * k)], sd * 0.845, sd * 0.872, 0.0)
            fr.beam('q_black', (-2.2, sd * 0.846, 1.5), (-2.2, sd * 0.846, 2.42), 0.012, 0.012)              # the hood's side door
            fr.beam('q_black', (-1.2, sd * 0.846, 1.5), (-1.2, sd * 0.846, 2.5), 0.012, 0.012)
            fr.box('q_paint_k', (-1.42, sd * 0.845, 1.9), (-1.3, sd * 0.87, 2.0))
            grab_rail(fr, 'q_paint_k', [(-3.4, sd * 0.72, 2.46), (-3.4, sd * 0.72, 2.72), (-1.3, sd * 0.72, 2.90), (-1.3, sd * 0.72, 2.60)])
        for k in range(9): fr.box('q_black', (-3.975, -0.62, 1.42 + 0.075 * k), (-3.95, 0.62, 1.46 + 0.075 * k))            # the radiator's grille
    hose(fr, 'q_steel', [(-2.0, 0.42, 2.45), (-2.0, 0.42, 3.05), (-2.12, 0.42, 3.22)], 0.062, 12, 0.12)
    turned(fr, 'q_paint_k', (-2.75, -0.40, 2.40), [(0.09, 0.0), (0.09, 0.22), (0.17, 0.26), (0.17, 0.42), (0.13, 0.47), (0.0, 0.48)], 18, 'z')
    for sd in (-1, 1):
        lamp_unit(fr, -4.06, sd * 0.85, 1.58, -1, 0.06, 'q_lamp_r')
        # the fenders: curved sheets over the wheels, their edges turned down
        prism(fr, Y, band(arc(-1.6, R, 1.13, 22, 150, 10), arc(-1.6, R, 1.085, 22, 150, 10)), sd * 0.80, sd * 1.47, 0.0)
        prism(fr, Y, band(arc(1.6, R, 1.13, 48, 158, 9), arc(1.6, R, 1.085, 48, 158, 9)), sd * 0.80, sd * 1.47, 0.0)
        # the ladder to the cab: strings, treads, hand rails, the platform
        for xx in (-0.52, -0.02): fr.beam('q_paint_k', (xx, sd * 1.24, 0.52), (xx, sd * 1.12, 1.62), 0.05, 0.05)
        for k in range(4): fr.box('q_grate', (-0.52, sd * (1.25 - 0.034 * k) - 0.13, 0.56 + 0.32 * k), (-0.02, sd * (1.25 - 0.034 * k) + 0.13, 0.595 + 0.32 * k))
        cbox(fr, 'q_paint_k', (-1.05, sd * 0.72, 1.60), (0.42, sd * 1.32, 1.67), 0.01)
        with near(90): grab_rail(fr, 'q_paint_y', [(0.02, sd * 1.26, 1.0), (0.10, sd * 1.30, 1.9), (0.10, sd * 0.86, 2.7)], 0.02)
    # the joint and the front frame with the arms' tower
    for zz in (0.95, 1.45): turned(fr, 'q_paint_k', (0.0, 0.0, zz), [(0.0, -0.09), (0.26, -0.09), (0.26, 0.09), (0.0, 0.09)], 18, 'z')
    for sd in (-1, 1):
        prism(fr, Y, [(0.28, 0.82), (2.55, 0.82), (2.60, 1.10), (1.95, 1.50), (1.55, 2.42), (1.30, 2.55), (1.02, 2.45), (0.85, 1.65), (0.28, 1.45)], sd * 0.36, sd * 0.46, 0.015)
        fr.cyl('q_steel', (1.30, sd * 0.34, 2.32), (1.30, sd * 0.82, 2.32), 0.085, 14)
        # the arm, the lift ram
        Zb = 0.42 + lift
        prism(fr, Y, [(1.12, 2.46), (1.42, 2.50), (2.55, 1.86), (3.42, Zb + 0.18), (3.50, Zb - 0.04), (3.36, Zb - 0.12), (3.15, Zb + 0.02), (2.32, 1.42), (1.15, 2.16)], sd * 0.60, sd * 0.76, 0.02)
        fr.cyl('q_steel', (3.38, sd * 0.56, Zb + 0.02), (3.38, sd * 0.80, Zb + 0.02), 0.075, 12)
        fr.cyl(Y, (0.75, sd * 0.68, 1.15), (1.75, sd * 0.68, 1.45), 0.095, 14); fr.cyl('q_chrome', (1.75, sd * 0.68, 1.45), (2.42, sd * 0.68, 1.66), 0.05, 12)
        with near(60): hose(fr, 'q_rubber', [(0.5, sd * 0.50, 1.6), (0.9, sd * 0.62, 1.95), (1.6, sd * 0.64, 1.62), (2.1, sd * 0.62, 1.70)], 0.022, 7, 0.2)
        # the lamps in their guards
        fr.beam('q_paint_k', (2.05, sd * 0.42, 1.55), (2.10, sd * 0.98, 2.30), 0.06, 0.06); cbox(fr, 'q_paint_k', (1.96, sd * 0.84, 2.22), (2.14, sd * 1.16, 2.52), 0.02); lamp_unit(fr, 2.15, sd * 1.0, 2.37, 1, 0.10)
    cbox(fr, Y, (0.95, -0.40, 1.95), (1.62, 0.40, 2.12), 0.02); cbox(fr, Y, (0.32, -0.40, 0.86), (2.50, 0.40, 0.98), 0.02)
    # the cross tube, the bell crank, the tilt ram and the link to the bucket
    fr.cyl(Y, (2.42, -0.62, 1.62), (2.42, 0.62, 1.62), 0.13, 16)
    prism(fr, Y, [(2.26, 2.42), (2.44, 2.46), (2.62, 1.70), (2.66, 1.00), (2.48, 0.96), (2.30, 1.62)], -0.09, 0.09, 0.015)
    fr.cyl(Y, (1.38, 0.0, 2.20), (1.95, 0.0, 2.32), 0.105, 14); fr.cyl('q_chrome', (1.95, 0.0, 2.32), (2.35, 0.0, 2.38), 0.055, 12)
    prism(fr, 'q_paint_k', [(2.52, 0.94), (3.36, 0.98 + lift * 0.4), (3.38, 1.10 + lift * 0.4), (2.56, 1.08)], -0.06, 0.06, 0.01)
    # the bucket: a rolled shell between two cheeks, ribs behind, the cutting edge with its teeth
    bx, bz = 3.52, 0.02 + lift
    shell = [(bx + 1.42, bz), (bx + 0.45, bz + 0.03)] + arc(bx + 0.45, bz + 0.52, 0.49, 268, 178, 7) + [(bx + 0.02, bz + 0.95), (bx + 0.20, bz + 1.30), (bx + 0.42, bz + 1.42)]
    inner = [(p[0] + 0.045, p[1] + 0.03) for p in shell]
    prism(fr, Y, band(shell, inner), -1.52, 1.52, 0.0, 0.7)
    cheek = [(bx + 1.38, bz + 0.02), (bx + 0.45, bz + 0.02)] + arc(bx + 0.45, bz + 0.52, 0.5, 268, 178, 7) + [(bx + 0.0, bz + 0.95), (bx + 0.18, bz + 1.32), (bx + 0.44, bz + 1.44), (bx + 0.98, bz + 0.72)]
    for sd in (-1, 1): prism(fr, Y, cheek, sd * 1.52, sd * 1.57, 0.0); prism(fr, 'q_steel', [(bx + 1.42, bz), (bx + 0.55, bz), (bx + 0.60, bz + 0.12), (bx + 1.32, bz + 0.12)], sd * 1.57, sd * 1.60, 0.0)
    prism(fr, 'q_steel', [(bx + 1.58, bz - 0.015), (bx + 1.05, bz - 0.03), (bx + 1.05, bz + 0.045), (bx + 1.50, bz + 0.03)], -1.60, 1.60, 0.0)
    for k in range(8):
        v = -1.42 + 2.84 * k / 7
        prism(fr, 'q_steel', [(bx + 1.86, bz + 0.0), (bx + 1.45, bz - 0.045), (bx + 1.38, bz + 0.075), (bx + 1.56, bz + 0.085)], v - 0.055, v + 0.055, 0.01)
    for v in (-0.68, 0.0, 0.68): prism(fr, Y, [(bx - 0.18, bz + 0.25), (bx + 0.02, bz + 0.12), (bx + 0.05, bz + 1.1), (bx - 0.12, bz + 0.95)], v - 0.13, v + 0.13, 0.01)
    # THE CAB: a sill, slim posts, panes, the roof with its lamps; a seat, a column and a wheel, levers inside
    zf, zt = 1.67, 3.72
    prism(fr, Y, [(-1.02, zf), (0.40, zf), (0.52, zf + 0.55), (-1.02, zf + 0.55)], -0.74, 0.74, 0.03)
    A, B = (0.52, zf + 0.55), (0.30, zt); C, D = (-1.0, zf + 0.55), (-0.92, zt)
    for sd in (-1, 1):
        fr.beam('q_paint_k', (A[0] - 0.03, sd * 0.70, A[1]), (B[0] - 0.03, sd * 0.66, B[1]), 0.07, 0.07); fr.beam('q_paint_k', (C[0] + 0.03, sd * 0.70, C[1]), (D[0] + 0.03, sd * 0.66, D[1]), 0.08, 0.08)
        fr.beam('q_paint_k', (-0.38, sd * 0.72, C[1]), (-0.36, sd * 0.68, zt), 0.05, 0.05)
        fr.quad2('q_glass', (C[0] + 0.06, sd * 0.71, C[1]), (A[0] - 0.06, sd * 0.71, A[1]), (B[0] - 0.06, sd * 0.665, B[1]), (D[0] + 0.06, sd * 0.665, D[1]))
        with near(60): fr.box('q_paint_k', (-0.52, sd * 0.72, 2.32), (-0.44, sd * 0.78, 2.36))
        # mirrors on their arms
        hose(fr, 'q_paint_k', [(0.40, sd * 0.68, 3.45), (0.62, sd * 1.10, 3.45), (0.62, sd * 1.10, 3.30)], 0.014, 6, 0.06); cbox(fr, 'q_paint_k', (0.59, sd * 1.02, 2.95), (0.64, sd * 1.20, 3.32), 0.012)
        fr.box('q_chrome', (0.584, sd * 1.035, 2.97), (0.59, sd * 1.185, 3.30))
    fr.quad2('q_glass', (A[0], -0.68, A[1]), (A[0], 0.68, A[1]), (B[0], 0.64, B[1]), (B[0], -0.64, B[1])); fr.quad2('q_glass', (C[0], -0.68, C[1]), (C[0], 0.68, C[1]), (D[0], 0.64, D[1]), (D[0], -0.64, D[1]))
    prism(fr, Y, [(-1.12, zt), (0.48, zt), (0.52, zt + 0.06), (0.36, zt + 0.17), (-1.0, zt + 0.17), (-1.14, zt + 0.08)], -0.82, 0.82, 0.04)
    cbox(fr, 'q_paint_k', (-0.75, -0.42, zt + 0.17), (-0.15, 0.42, zt + 0.28), 0.03)                               # the air conditioner
    beacon(fr, 0.12, -0.5, zt + 0.17)
    for v in (-0.55, 0.55): lamp_unit(fr, 0.52, v, zt + 0.08, 1, 0.06); lamp_unit(fr, -1.15, v, zt + 0.08, -1, 0.06)
    prism(fr, 'q_seat', [(-0.60, zf + 0.42), (-0.05, zf + 0.42), (-0.03, zf + 0.54), (-0.48, zf + 0.56), (-0.62, zf + 1.20), (-0.74, zf + 1.18)], -0.26, 0.26, 0.03)
    cbox(fr, 'q_paint_k', (-0.50, -0.20, zf), (-0.12, 0.20, zf + 0.42), 0.02); fr.beam('q_paint_k', (0.34, 0.0, zf + 0.1), (0.18, 0.0, zf + 0.80), 0.08, 0.08)
    with near(60):
        c0 = Vector((0.17, 0.0, zf + 0.82)); ring = [c0 + Vector((0.10 * math.cos(TAU * k / 16), 0.19 * math.sin(TAU * k / 16), 0.10 * math.cos(TAU * k / 16) * 0.9)) for k in range(17)]
        hose(fr, 'q_black', ring, 0.014, 6); cbox(fr, 'q_paint_k', (-0.55, 0.32, zf + 0.35), (0.05, 0.50, zf + 0.72), 0.02)
        for k in range(3): fr.cyl('q_black', (-0.1 - 0.12 * k, 0.41, zf + 0.72), (-0.08 - 0.12 * k, 0.41, zf + 0.88), 0.014, 6)
        hose(fr, 'q_paint_k', [(0.44, 0.1, zf + 0.62), (0.42, -0.35, zf + 1.25)], 0.012, 6)
    fr.collide((-4.1, -1.5, 0.0), (4.9, 1.5, 3.7))


# ------------------------------------------------------------------ THE PAVER (in the shed's second bay)
def paver(x, y, ang):
    """A tracked asphalt paver: the hopper with its wings and push rollers in front, tracks, the operator's platform
    under a canopy, the augers and the screed behind. Front = local +x; 6.4 m long, 2.6 m wide."""
    fr = Frame(x, y, TOP, ang); Y = 'q_yellow'
    for sd in (-1, 1): crawler(fr, -1.25, 1.45, sd * 0.98 - 0.16, sd * 0.98 + 0.16, 0.36)
    prism(fr, 'q_paint_k', [(-1.7, 0.42), (2.0, 0.42), (2.0, 0.78), (-1.7, 0.78)], -0.80, 0.80)
    body = [(-1.75, 0.72), (0.95, 0.72), (0.95, 1.62), (0.75, 1.78), (-1.55, 1.78), (-1.75, 1.60)]
    prism(fr, Y, body, -1.24, 1.24, 0.05)
    with near(90):
        for sd in (-1, 1):
            for k in range(2):
                x0 = -1.55 + 1.22 * k
                cbox(fr, 'q_black', (x0 + 0.08, sd * 1.241, 1.16), (x0 + 1.0, sd * 1.25, 1.58), 0.003)
                for j in range(6): prism(fr, Y, [(x0 + 0.1, 1.19 + 0.066 * j), (x0 + 0.98, 1.19 + 0.066 * j), (x0 + 0.98, 1.205 + 0.066 * j), (x0 + 0.1, 1.225 + 0.066 * j)], sd * 1.245, sd * 1.268, 0.0)
                fr.box('q_paint_k', (x0 + 0.48, sd * 1.24, 0.98), (x0 + 0.62, sd * 1.265, 1.02))
    # the hopper: two wings folded half up, the apron, the slat conveyor's floor, the rollers a lorry's wheels push on
    for sd in (-1, 1):
        fr.quad2(Y, (0.95, sd * 0.45, 0.78), (2.55, sd * 0.45, 0.70), (2.72, sd * 1.32, 1.42), (0.95, sd * 1.32, 1.52))
        fr.beam(Y, (2.72, sd * 1.32, 1.42), (0.95, sd * 1.32, 1.52), 0.06, 0.09); fr.beam(Y, (2.55, sd * 0.45, 0.70), (2.72, sd * 1.32, 1.42), 0.05, 0.07)
        for t in (0.25, 0.6): fr.beam(Y, (0.95 + 1.65 * t, sd * 0.50, 0.70), (0.95 + 1.72 * t, sd * 1.30, 1.42), 0.05, 0.08)
        fr.cyl('q_paint_k', (1.7, sd * 0.62, 0.52), (1.75, sd * 1.05, 0.98), 0.05, 10); fr.cyl('q_chrome', (1.75, sd * 1.05, 0.98), (1.77, sd * 1.18, 1.14), 0.03, 10)
        fr.cyl('q_steel', (2.86, sd * 0.15, 0.50), (2.86, sd * 1.05, 0.50), 0.11, 16)
        lamp_unit(fr, 0.98, sd * 1.05, 1.68, 1, 0.07)
    prism(fr, 'q_paint_k', [(1.95, 0.40), (2.72, 0.42), (2.72, 0.58), (1.95, 0.62)], -1.0, 1.0, 0.02)
    fr.box('q_steel', (0.95, -0.45, 0.70), (2.55, 0.45, 0.74)); fr.quad2('q_rubber', (2.55, -1.2, 0.98), (2.55, 1.2, 0.98), (2.64, 1.2, 0.62), (2.64, -1.2, 0.62))
    for k in range(9): fr.box('q_paint_k', (1.02 + 0.17 * k, -0.42, 0.74), (1.06 + 0.17 * k, 0.42, 0.77))
    # the platform, its rail, two seats, the console, the canopy on four posts
    cbox(fr, 'q_grate', (-2.05, -1.26, 1.78), (0.25, 1.26, 1.83), 0.01)
    for sd in (-1, 1):
        prism(fr, 'q_seat', [(-1.35, 2.18), (-0.85, 2.18), (-0.83, 2.28), (-1.24, 2.30), (-1.36, 2.88), (-1.48, 2.86)], sd * 0.78 - 0.24, sd * 0.78 + 0.24, 0.03); cbox(fr, 'q_paint_k', (-1.25, sd * 0.78 - 0.16, 1.83), (-0.95, sd * 0.78 + 0.16, 2.18), 0.02)
        for xx in (-1.95, 0.12): hose(fr, 'q_paint_k', [(xx, sd * 1.16, 1.80), (xx, sd * 1.16, 3.45)], 0.035, 10)
        grab_rail(fr, 'q_paint_y', [(-1.95, sd * 1.18, 2.72), (-0.35, sd * 1.18, 2.72), (-0.35, sd * 1.18, 1.83)], 0.02); grab_rail(fr, 'q_paint_y', [(-1.95, sd * 1.18, 2.30), (-0.35, sd * 1.18, 2.30)], 0.016)
        for k in range(3): fr.box('q_grate', (-1.98, sd * 1.12 - 0.16, 0.62 + 0.38 * k), (-1.72, sd * 1.12 + 0.16, 0.65 + 0.38 * k))
    prism(fr, 'q_paint_k', [(-0.55, 1.83), (-0.25, 1.83), (-0.22, 2.55), (-0.50, 2.72), (-0.58, 2.60)], -1.0, 1.0, 0.03)
    with near(50):
        for v in (-0.7, 0.7): fr.quad2('q_screen', (-0.585, v - 0.16, 2.36), (-0.585, v + 0.16, 2.36), (-0.56, v + 0.16, 2.58), (-0.56, v - 0.16, 2.58))
        for k in range(10): fr.cyl(('q_lamp_g', 'q_lamp_a', 'q_paint_r')[k % 3], (-0.42, -0.45 + 0.1 * k, 2.66), (-0.42, -0.45 + 0.1 * k, 2.70), 0.018, 8)
    prism(fr, Y, [(-2.25, 3.45), (0.45, 3.45), (0.50, 3.52), (0.30, 3.62), (-2.10, 3.62), (-2.28, 3.54)], -1.30, 1.30, 0.04); beacon(fr, -0.2, 0.8, 3.62)
    hose(fr, 'q_steel', [(0.62, 0.9, 1.75), (0.62, 0.9, 2.5), (0.72, 0.9, 2.68)], 0.055, 10, 0.1)
    # the tow arms, the augers, the screed with its end plates, walkway and gas burners' box
    for sd in (-1, 1):
        prism(fr, Y, [(0.2, 0.86), (0.2, 1.02), (-2.1, 1.02), (-2.75, 0.72), (-2.75, 0.45), (-2.45, 0.45), (-2.0, 0.84)], sd * 1.30, sd * 1.38, 0.01)
        fr.cyl('q_paint_k', (-1.72, sd * 1.1, 1.55), (-2.15, sd * 1.25, 1.15), 0.05, 10); fr.cyl('q_chrome', (-2.15, sd * 1.25, 1.15), (-2.4, sd * 1.32, 0.92), 0.03, 10)
        prism(fr, Y, [(-3.35, 0.04), (-1.95, 0.04), (-1.90, 0.35), (-2.2, 0.62), (-3.35, 0.62)], sd * 1.42, sd * 1.46, 0.0)
    fr.cyl('q_steel', (-2.05, -1.2, 0.36), (-2.05, 1.2, 0.36), 0.05, 10)
    for sd in (-1, 1):
        for k in range(34):
            t0, t1 = k / 34.0, (k + 1) / 34.0; a0, a1 = TAU * 4 * t0 * sd, TAU * 4 * t1 * sd
            def H(t, a, r): return (-2.05 + r * math.cos(a), sd * (0.1 + 1.08 * t), 0.36 + r * math.sin(a))
            fr.quad2('q_steel', H(t0, a0, 0.05), H(t0, a0, 0.19), H(t1, a1, 0.19), H(t1, a1, 0.05))
    prism(fr, Y, [(-3.05, 0.06), (-2.45, 0.06), (-2.40, 0.40), (-2.55, 0.66), (-3.05, 0.66)], -1.40, 1.40, 0.02); prism(fr, 'q_steel', [(-3.10, 0.02), (-2.42, 0.02), (-2.42, 0.07), (-3.10, 0.07)], -1.40, 1.40, 0.0)
    cbox(fr, 'q_grate', (-3.45, -1.36, 0.42), (-3.06, 1.36, 0.46), 0.008); cbox(fr, 'q_paint_k', (-2.95, -0.35, 0.66), (-2.6, 0.35, 0.90), 0.02)
    with near(80):
        for k in range(5): fr.box('q_paint_r' if k % 2 else 'q_paint_w', (-3.458, -1.36 + 0.55 * k, 0.40), (-3.45, -0.84 + 0.55 * k, 0.47))
        for v in (-0.9, -0.3, 0.3, 0.9): hose(fr, 'q_rubber', [(-1.75, v, 1.3), (-2.05, v * 1.05, 0.95), (-2.5, v * 1.05, 0.72)], 0.02, 6, 0.15)
    fr.collide((-3.45, -1.46, 0.0), (2.97, 1.46, 3.6))


# ------------------------------------------------------------------ towed things
def road_wheel(fr, x, y, r, w, out):
    turned(fr, 'q_tyre', (x, y, r), [(r * 0.6, -w * 0.45), (r * 0.9, -w * 0.5), (r, -w * 0.32), (r, w * 0.32), (r * 0.9, w * 0.5), (r * 0.6, w * 0.45)], 22, sharp=0.5)
    p = [(0.0, 0.40), (r * 0.18, 0.40), (r * 0.22, 0.2), (r * 0.42, 0.16), (r * 0.52, 0.34), (r * 0.62, 0.45)]
    turned(fr, 'q_galv', (x, y, r), [(a, b * w) for a, b in reversed(p)] if out > 0 else [(a, -b * w) for a, b in p], 18)


def chassis(fr, L, W, tow=1.35, r=0.34, z=0.50):
    """A single-axle trailer's frame: rails, axle, wheels, mudguards, the A-frame, coupling, jockey wheel, tail lamps."""
    h = 0.5 * W
    for sd in (-1, 1):
        cbox(fr, 'q_steel', (-L / 2, sd * (h - 0.06) - 0.03, z - 0.05), (L / 2, sd * (h - 0.06) + 0.03, z + 0.05), 0.008)
        fr.beam('q_steel', (L / 2 - 0.2, sd * (h - 0.06), z), (L / 2 + tow, 0.0, z), 0.06, 0.09)
        road_wheel(fr, 0.0, sd * (h + 0.14), r, 0.19, sd)
        prism(fr, 'q_paint_k', band(arc(0, r, r + 0.09, 10, 170, 9), arc(0, r, r + 0.07, 10, 170, 9)), sd * (h + 0.02), sd * (h + 0.28), 0.0)
        cbox(fr, 'q_lamp_r', (-L / 2 - 0.02, sd * (h - 0.12) - 0.09, z - 0.05), (-L / 2, sd * (h - 0.12) + 0.09, z + 0.04), 0.005)
    for xx in (-L / 2 + 0.05, 0.0, L / 2 - 0.05): fr.beam('q_steel', (xx, -h + 0.05, z), (xx, h - 0.05, z), 0.06, 0.08)
    cbox(fr, 'q_steel', (L / 2 + tow - 0.06, -0.05, z - 0.05), (L / 2 + tow + 0.24, 0.05, z + 0.06), 0.02); fr.cyl('q_steel', (L / 2 + tow + 0.2, 0, z - 0.07), (L / 2 + tow + 0.2, 0, z + 0.03), 0.05, 10)
    jx = L / 2 + tow - 0.35
    fr.cyl('q_galv', (jx, 0.14, 0.20), (jx, 0.14, z + 0.32), 0.028, 10); fr.beam('q_steel', (jx, 0.14, z + 0.32), (jx + 0.16, 0.14, z + 0.32), 0.02); fr.cyl('q_tyre', (jx, 0.11, 0.10), (jx, 0.17, 0.10), 0.10, 14)


def compressor(x, y, ang):
    fr = Frame(x, y, TOP, ang); chassis(fr, 2.5, 1.36)
    prism(fr, 'q_paint_y', [(-1.25, 0.56), (1.25, 0.56), (1.25, 1.05), (1.05, 1.42), (0.86, 1.52), (-1.02, 1.52), (-1.20, 1.40), (-1.27, 1.12)], -0.70, 0.70, 0.07, 0.6)
    with near(80):
        for sd in (-1, 1):
            for x0 in (-1.02, 0.12):
                fr.box('q_black', (x0, sd * 0.701, 0.72), (x0 + 0.78, sd * 0.708, 1.22))
                for k in range(7): prism(fr, 'q_paint_y', [(x0, 0.74 + 0.068 * k), (x0 + 0.78, 0.74 + 0.068 * k), (x0 + 0.78, 0.755 + 0.068 * k), (x0, 0.775 + 0.068 * k)], sd * 0.704, sd * 0.722, 0.0)
            fr.box('q_paint_k', (-0.14, sd * 0.70, 0.98), (0.0, sd * 0.725, 1.02)); fr.beam('q_black', (-0.07, sd * 0.702, 0.6), (-0.07, sd * 0.702, 1.44), 0.012)
        for k in range(3): fr.cyl('q_galv', (-1.27, -0.3 + 0.16 * k, 0.72), (-1.36, -0.3 + 0.16 * k, 0.72), 0.03, 8)
        hose(fr, 'q_rubber', [(-1.36, -0.3, 0.72), (-1.62, -0.35, 0.5), (-1.7, -0.6, 0.04), (-1.35, -1.0, 0.04), (-0.7, -1.15, 0.04), (-0.3, -1.35, 0.04)], 0.025, 7, 0.25)
        fr.cyl('q_steel', (0.0, -1.38, 0.06), (0.62, -1.42, 0.06), 0.02, 8); cbox(fr, 'q_paint_k', (-0.28, -1.46, 0.0), (0.02, -1.30, 0.15), 0.03); fr.cyl('q_steel', (-0.22, -1.62, 0.10), (-0.22, -1.14, 0.10), 0.017, 8)
    hose(fr, 'q_steel', [(-0.6, 0.35, 1.5), (-0.6, 0.35, 1.72), (-0.72, 0.35, 1.80)], 0.035, 9, 0.06); hose(fr, 'q_steel', [(-0.05, -0.12, 1.52), (-0.05, 0.0, 1.66), (-0.05, 0.12, 1.52)], 0.018, 7, 0.05)
    fr.collide((-1.5, -1.05, 0.0), (2.85, 1.05, 1.6))


def arrow_trailer(x, y, ang):
    """The lane-closure trailer: a tall yellow panel with an arrow of amber lamps, striped below."""
    fr = Frame(x, y, TOP, ang); chassis(fr, 2.0, 1.4, 1.1)
    fr.box('q_plate', (-1.0, -0.66, 0.55), (1.0, 0.66, 0.58)); cbox(fr, 'q_paint_k', (0.2, -0.4, 0.58), (0.85, 0.4, 0.95), 0.03)
    for sd in (-1, 1):
        cbox(fr, 'q_galv', (-0.80, sd * 0.62 - 0.04, 0.55), (-0.72, sd * 0.62 + 0.04, 3.1), 0.01); fr.beam('q_galv', (-0.74, sd * 0.62, 1.9), (0.5, sd * 0.62, 0.6), 0.05)
    cbox(fr, 'q_paint_y', (-0.86, -1.09, 1.41), (-0.80, 1.09, 3.29), 0.015); cbox(fr, 'q_paint_k', (-0.87, -1.05, 1.45), (-0.85, 1.05, 3.25), 0.004)
    pts = [(0.0, -0.62 + 0.248 * k) for k in range(6)] + [(0.22, 0.38), (0.44, 0.14), (-0.22, 0.38), (-0.44, 0.14)]
    for (dz, v) in pts:
        turned(fr, 'q_paint_k', (-0.87, v, 2.42 + dz), [(0.085, 0.0), (0.105, -0.05), (0.115, 0.0)], 14, 'x'); fr.cyl('q_lamp_a', (-0.87, v, 2.42 + dz), (-0.885, v, 2.42 + dz), 0.08, 14)
    for v in (-0.8, 0.8): turned(fr, 'q_paint_k', (-0.87, v, 3.04), [(0.12, 0.0), (0.14, -0.05), (0.15, 0.0)], 16, 'x'); fr.cyl('q_lamp_a', (-0.87, v, 3.04), (-0.89, v, 3.04), 0.115, 16)
    for k in range(7):
        a = -1.05 + 0.3 * k
        fr.quad('q_paint_r' if k % 2 == 0 else 'q_paint_w', (-0.875, a, 1.02), (-0.875, a + 0.3, 1.02), (-0.875, a + 0.3, 1.38), (-0.875, a, 1.38)) if False else fr.box('q_paint_r' if k % 2 == 0 else 'q_paint_w', (-0.86, a, 1.02), (-0.82, a + 0.3, 1.38))
    fr.collide((-1.1, -1.05, 0.0), (2.3, 1.05, 3.2))


def light_tower(x, y, ang):
    """A folding light tower for night work, its mast down on its rest."""
    fr = Frame(x, y, TOP, ang); chassis(fr, 1.9, 1.2, 1.0)
    prism(fr, 'q_paint_w', [(-0.85, 0.56), (0.75, 0.56), (0.75, 1.1), (0.55, 1.34), (-0.70, 1.34), (-0.85, 1.2)], -0.52, 0.52, 0.05)
    with near(70):
        for sd in (-1, 1):
            for k in range(6): fr.box('q_black', (-0.6, sd * 0.521, 0.75 + 0.07 * k), (0.2, sd * 0.526, 0.785 + 0.07 * k))
    cbox(fr, 'q_galv', (0.62, -0.07, 0.6), (0.76, 0.07, 1.75), 0.01)
    for k, w in enumerate((0.13, 0.10, 0.07)): cbox(fr, 'q_galv', (-1.35 - 0.25 * k, -w / 2, 1.62 - w / 2), (0.7, w / 2, 1.62 + w / 2), 0.008)
    fr.beam('q_galv', (-1.8, -0.62, 1.62), (-1.8, 0.62, 1.62), 0.06)
    for v in (-0.5, -0.17, 0.17, 0.5): cbox(fr, 'q_paint_k', (-1.96, v - 0.14, 1.36), (-1.84, v + 0.14, 1.60), 0.02); fr.box('q_glass', (-1.966, v - 0.12, 1.38), (-1.96, v + 0.12, 1.58))
    for sx in (-0.75, 0.6):
        for sd in (-1, 1): fr.beam('q_galv', (sx, sd * 0.5, 0.5), (sx, sd * 1.0, 0.5), 0.05); fr.cyl('q_galv', (sx, sd * 1.0, 0.05), (sx, sd * 1.0, 0.8), 0.025, 8); fr.cyl('q_galv', (sx, sd * 1.0, 0.0), (sx, sd * 1.0, 0.04), 0.10, 12)
    fr.collide((-2.0, -1.05, 0.0), (2.2, 1.05, 1.8))


def skip(x, y, ang):
    """A builder's skip: sloped ends, folded rims and ribs, lugs, broken paving in it."""
    fr = Frame(x, y, TOP, ang); Y = 'q_paint_y'
    side = [(-1.10, 0.06), (1.10, 0.06), (1.88, 1.22), (-1.88, 1.22)]
    for sd in (-1, 1):
        prism(fr, Y, side, sd * 0.86, sd * 0.90, 0.0); cbox(fr, Y, (-1.95, sd * 0.86, 1.18), (1.95, sd * 0.97, 1.28), 0.015)
        for u in (-1.0, -0.35, 0.35, 1.0): prism(fr, Y, [(u - 0.05, 0.1), (u + 0.05, 0.1), (u + 0.05 + 0.1 * u, 1.19), (u - 0.05 + 0.1 * u, 1.19)], sd * 0.90, sd * 0.96, 0.012)
        for u in (-0.95, 0.95): fr.cyl('q_steel', (u, sd * 0.94, 0.92), (u, sd * 1.06, 0.92), 0.05, 12); fr.cyl('q_steel', (u, sd * 1.06, 0.92), (u, sd * 1.08, 0.92), 0.08, 12)
        cbox(fr, 'q_paint_k', (-1.0, sd * 0.55 - 0.05, 0.0), (1.0, sd * 0.55 + 0.05, 0.06), 0.01)
    for s in (-1, 1):
        fr.quad2(Y, (s * 1.10, -0.88, 0.06), (s * 1.10, 0.88, 0.06), (s * 1.88, 0.88, 1.22), (s * 1.88, -0.88, 1.22)); fr.beam(Y, (s * 1.9, -0.94, 1.23), (s * 1.9, 0.94, 1.23), 0.09, 0.09)
    fr.quad2(Y, (-1.1, -0.88, 0.06), (1.1, -0.88, 0.06), (1.1, 0.88, 0.06), (-1.1, 0.88, 0.06))
    R = random.Random(3)
    fr.quad('w_millings', (-1.55, -0.86, 0.74), (1.55, -0.86, 0.74), (1.55, 0.86, 0.74), (-1.55, 0.86, 0.74))
    for k in range(34):                                          # slabs broken out of a road, at all angles
        c = Vector((R.uniform(-1.25, 1.25), R.uniform(-0.55, 0.55), R.uniform(0.76, 1.06))); n = R.randrange(5, 8); r = R.uniform(0.14, 0.36); t = R.uniform(0.05, 0.11)
        ax = Vector((R.uniform(-0.6, 0.6), R.uniform(-0.6, 0.6), 1.0)).normalized(); u = ax.cross(Vector((0, 1, 0))).normalized(); v = ax.cross(u)
        rim = [u * (r * R.uniform(0.7, 1.1) * math.cos(TAU * i / n)) + v * (r * R.uniform(0.7, 1.1) * math.sin(TAU * i / n)) for i in range(n)]
        g = R.choice(('w_millings', 'w_millings', 'q_concrete'))
        for i in range(n):
            a, b = rim[i], rim[(i + 1) % n]
            ptri(fr, g, (c + ax * t, c + ax * t + a, c + ax * t + b), [ax] * 3); ptri(fr, g, (c, c + a, c + b), [-ax] * 3)
            pquad(fr, g, c + a, c + b, c + b + ax * t, c + a + ax * t, [(a + b).normalized()] * 4)
    fr.collide((-1.85, -0.9, 0.0), (1.85, 0.9, 1.3))


# ------------------------------------------------------------------ THE BUILDINGS' DRESSING
def ribs(g, o, u, v, n, W, H, pitch=0.32, d=0.035, skipf=None):
    """The ribs of a profiled sheet standing on a flat face: o its corner, u across (W long), v up it (H a number or a
    function of the way along u), n outward."""
    o, u, v, n = Vector(o), Vector(u).normalized(), Vector(v).normalized(), Vector(n).normalized()
    k = 0
    while (k + 1) * pitch <= W + 1e-4:
        a = k * pitch + 0.30 * pitch; q = (a, a + 0.12 * pitch, a + 0.42 * pitch, a + 0.54 * pitch); k += 1
        if skipf and skipf(q[1]): continue
        hh = [H(x) if callable(H) else H for x in q]
        lo = [o + u * q[0], o + u * q[1] + n * d, o + u * q[2] + n * d, o + u * q[3]]
        hi = [p + v * h for p, h in zip(lo, hh)]
        for i, nn in ((0, n - u), (1, n), (2, n + u)): pquad(W0, g, lo[i], lo[i + 1], hi[i + 1], hi[i], [nn.normalized()] * 4)
        for e, s in ((lo, -1), (hi, 1)): pquad(W0, g, e[0], e[1], e[2], e[3], [v * s] * 4)


def window_dress(axis, plane, out, u0, u1, za, zb):
    """A window's outside: a deep aluminium surround, a sloping sill with drips, a transom, a blind behind the glass."""
    def B(g, a, b, z0, z1, d0, d1, c=0.008):
        p, q = plane + out * d0, plane + out * d1
        cbox(W0, g, (a, p, z0) if axis == 'x' else (p, a, z0), (b, q, z1) if axis == 'x' else (q, b, z1), c)
    B('w_frame', u0 - 0.09, u0 + 0.02, za - 0.03, zb + 0.09, -0.02, 0.075); B('w_frame', u1 - 0.02, u1 + 0.09, za - 0.03, zb + 0.09, -0.02, 0.075); B('w_frame', u0 - 0.09, u1 + 0.09, zb - 0.02, zb + 0.09, -0.02, 0.085)
    B('q_concrete', u0 - 0.16, u1 + 0.16, za - 0.11, za - 0.03, -0.02, 0.14, 0.02)
    if zb - za > 0.7: B('q_paint_w', u0 + 0.05, u1 - 0.05, zb - 0.34, zb - 0.30, -0.06, 0.012, 0.004)
    with near(45):
        n = 9 if zb - za > 0.7 else 4
        for k in range(n): B('q_paint_w', u0 + 0.06, u1 - 0.06, zb - 0.08 - 0.032 * k, zb - 0.074 - 0.032 * k, -0.125, -0.10, 0.0)


def conduit(pts, r=0.02, g='q_galv'):
    hose(W0, g, pts, r, 7, 0.06)


def rooftop_unit(fr):
    cbox(fr, 'w_unit', (-0.55, -0.42, 0.12), (0.55, 0.42, 0.95), 0.03)
    for sd in (-1, 1): cbox(fr, 'q_galv', (-0.6, sd * 0.32 - 0.04, 0.0), (0.6, sd * 0.32 + 0.04, 0.12), 0.01)
    turned(fr, 'q_paint_k', (0.0, 0.0, 0.95), [(0.36, 0.0), (0.36, 0.05), (0.33, 0.05), (0.33, 0.01), (0.0, 0.01)], 24, 'z')
    with near(90):
        for r in (0.11, 0.18, 0.25, 0.32): hose(fr, 'q_galv', [(r * math.cos(TAU * k / 20), r * math.sin(TAU * k / 20), 1.0) for k in range(21)], 0.006, 4)
        for k in range(4): a = math.pi * k / 4; fr.beam('q_galv', (-0.35 * math.cos(a), -0.35 * math.sin(a), 1.004), (0.35 * math.cos(a), 0.35 * math.sin(a), 1.004), 0.012)
        for k in range(12): fr.box('q_black', (-0.48, -0.426, 0.22 + 0.055 * k), (0.48, -0.42, 0.245 + 0.055 * k))


def office_dress():
    x0, x1, y0, y1 = OX0, OX1, OY0, OY1; dm = DOOR_X + 0.48; za, zb = FL + 0.85, FL + 2.0
    # a brick plinth round it (open at the door), its concrete coping
    def plinth(a, b, axis, plane, out):
        lo, hi = ((a, plane, TOP - 0.05), (b, plane + out * 0.07, 0.80)) if axis == 'x' else ((plane, a, TOP - 0.05), (plane + out * 0.07, b, 0.80))
        box('w_brick', lo, hi)
        c = 0.10
        cbox(W0, 'q_concrete', (a - 0.02, plane, 0.80) if axis == 'x' else (plane, a - 0.02, 0.80), (b + 0.02, plane + out * c, 0.86) if axis == 'x' else (plane + out * c, b + 0.02, 0.86), 0.015)
    plinth(x0 - 0.07, DOOR_X - 0.06, 'x', y0, -1); plinth(DOOR_X + 1.02, x1 + 0.07, 'x', y0, -1); plinth(x0 - 0.07, x1 + 0.07, 'x', y1, 1); plinth(y0, y1, 'y', x0, -1); plinth(y0, y1, 'y', x1, 1)
    for a, b in ((-31.0, -29.4), (-25.5, -24.1), (-22.8, -21.4)): window_dress('x', y0, -1, a, b, za, zb)
    window_dress('x', y0, -1, -19.7, -19.0, FL + 1.55, zb)
    for a, b in ((-30.8, -29.2), (-27.3, -25.7), (-21.8, -20.2)): window_dress('x', y1, 1, a, b, za, zb)
    window_dress('y', x0, -1, 14.6, 15.8, za, zb); window_dress('y', x1, 1, 16.8, 18.4, za, zb)
    # quoins: render strips at the corners; the fascia and the soffit's shadow line
    for (x, sx) in ((x0, -1), (x1, 1)):
        for (y, sy) in ((y0, -1), (y1, 1)): cbox(W0, 'q_concrete', (x - 0.32 * sx, y - 0.32 * sy, 0.86), (x + 0.03 * sx, y + 0.03 * sy, EV - 0.02 if sy < 0 else 3.5), 0.01)
    o = 0.45; sl = 0.55 / (y1 - y0)
    def rz(y): return EV + (y - y0) * sl + 0.14                              # the roof's top
    for (x, sx) in ((x0 - o, -1), (x1 + o, 1)): beam('w_frame', (x + 0.02 * sx, y0 - o, rz(y0 - o) - 0.06), (x + 0.02 * sx, y1 + o, rz(y1 + o) - 0.06), 0.04, 0.26)
    cbox(W0, 'w_frame', (x0 - o, y1 + o, rz(y1 + o) - 0.19), (x1 + o, y1 + o + 0.04, rz(y1 + o) + 0.07), 0.01)
    # the standing seams
    n = int((x1 - x0 + 2 * o) / 0.45)
    for k in range(n + 1):
        x = x0 - o + (x1 - x0 + 2 * o) * k / n
        beam('w_roof', (x, y0 - o, rz(y0 - o) + 0.02), (x, y1 + o, rz(y1 + o) + 0.02), 0.028, 0.055)
    # the gutter's brackets, hopper and second pipe
    with near(90):
        for k in range(16): box('q_galv', (x0 - o + 0.3 + 0.95 * k, y0 - o - 0.13, rz(y0 - o) - 0.21), (x0 - o + 0.33 + 0.95 * k, y0 - o, rz(y0 - o) - 0.08))
        for z in (0.7, 1.6, 2.5): cbox(W0, 'q_galv', (x1 + 0.02, y0 - 0.14, z), (x1 + 0.14, y0 - 0.02, z + 0.04), 0.004)
    # on the roof: two units, vents, a mast with aerials, a rank of solar panels, the lightning strap
    for (x, y) in ((-20.3, 17.6), (-21.9, 17.6)): rooftop_unit(Frame(x, y, rz(y) + 0.02, 0.0))
    for (x, y, r) in ((-19.0, 14.6, 0.07), (-22.6, 14.2, 0.11), (-25.0, 18.9, 0.07)):
        turned(W0, 'q_galv', (x, y, rz(y)), [(r * 2.0, 0.0), (r * 1.1, 0.08), (r, 0.1), (r, 0.42), (r * 1.8, 0.44), (r * 1.7, 0.52), (0.0, 0.60)], 16, 'z')
    mx_, my_ = -30.9, 19.2; hose(W0, 'q_galv', [(mx_, my_, rz(my_)), (mx_, my_, rz(my_) + 3.4)], 0.03, 8)
    for z, l in ((3.3, 0.5), (2.9, 0.7), (2.5, 0.9)): beam('q_galv', (mx_ - l / 2, my_, rz(my_) + z), (mx_ + l / 2, my_, rz(my_) + z), 0.014)
    beam('q_galv', (mx_, my_ - 0.5, rz(my_) + 2.9), (mx_, my_ + 0.5, rz(my_) + 2.9), 0.02)
    for a in (0.5, 2.6, 4.7): beam('q_steel', (mx_, my_, rz(my_) + 2.0), (mx_ + 1.1 * math.cos(a), my_ + 0.9 * math.sin(a) - 0.4, rz(my_ - 0.4) + 0.02), 0.01)
    for i in range(6):
        for j in range(2):
            u, v = -30.2 + 1.1 * i, 12.6 + 2.0 * j; tilt = 0.34
            P = lambda a, b, d=0.0: (u + a, v + b * math.cos(tilt) - d * math.sin(tilt), rz(v) + 0.16 + b * math.sin(tilt) + d * math.cos(tilt))
            hexa('q_galv', [P(0, 0), P(1.04, 0), P(1.04, 1.7), P(0, 1.7), P(0, 0, 0.035), P(1.04, 0, 0.035), P(1.04, 1.7, 0.035), P(0, 1.7, 0.035)])
            quad('w_solar', P(0.025, 0.025, 0.038), P(1.015, 0.025, 0.038), P(1.015, 1.675, 0.038), P(0.025, 1.675, 0.038))
            with near(70):
                for k in range(1, 6): quad('q_galv', P(0.17 * k + 0.008, 0.025, 0.040), P(0.17 * k + 0.014, 0.025, 0.040), P(0.17 * k + 0.014, 1.675, 0.040), P(0.17 * k + 0.008, 1.675, 0.040))
                for k in range(1, 10): quad('q_galv', P(0.025, 0.17 * k, 0.040), P(1.015, 0.17 * k, 0.040), P(1.015, 0.17 * k + 0.006, 0.040), P(0.025, 0.17 * k + 0.006, 0.040))
            for a in (0.1, 0.94): beam('q_galv', P(a, 1.6), (u + a, v + 1.6 * math.cos(tilt), rz(v + 1.6) + 0.0), 0.03)
    # the porch: a steel canopy hung on two rods, a lamp under it, a camera, a letter box, number plate
    prism(Frame(dm, y0, 0.0, -0.5 * math.pi), 'w_frame', [(0.0, 2.52), (1.45, 2.44), (1.45, 2.56), (0.0, 2.68)], -1.35, 1.35, 0.015)
    for u in (-1.1, 1.1): beam('q_steel', (dm + u, y0 - 1.3, 2.55), (dm + u, y0 - 0.02, 2.96), 0.022)
    cbox(W0, 'q_paint_b', (dm - 0.95, y0 - 1.52, 2.42), (dm + 0.95, y0 - 1.46, 2.80), 0.01); text('q_paint_w', 'OFFICE', 0.28, (dm, y0 - 1.525, 2.51), 'S')
    box('q_lamp_w', (dm - 0.3, y0 - 0.8, 2.455), (dm + 0.3, y0 - 0.66, 2.47))
    with near(60):
        for (x, y, sx) in ((x0 + 0.5, y0 - 0.03, 1), (x1 - 0.5, y0 - 0.03, -1)):
            cbox(W0, 'q_paint_w', (x - 0.05, y - 0.12, 2.60), (x + 0.05, y, 2.70), 0.01); fr = Frame(x, y - 0.14, 2.58, -0.5 * math.pi + 0.5 * sx); cbox(fr, 'q_paint_w', (-0.05, -0.045, -0.045), (0.22, 0.045, 0.045), 0.012); fr.cyl('q_black', (0.22, 0, 0), (0.235, 0, 0), 0.035, 12)
        cbox(W0, 'q_paint_r', (dm + 0.72, y0 - 0.12, 1.2), (dm + 1.08, y0, 1.5), 0.015)
        # the east wall: the meter cupboard with its pipes, a hose reel, a tap; the north side's outdoor unit
        cbox(W0, 'w_unit', (x1, 14.4, 1.0), (x1 + 0.22, 15.2, 2.0), 0.015); conduit([(x1 + 0.1, 14.6, 1.0), (x1 + 0.1, 14.6, TOP)]); conduit([(x1 + 0.1, 14.8, 2.0), (x1 + 0.1, 14.8, 2.75), (x1 + 0.05, 13.5, 2.75), (x1 + 0.05, 13.5, 2.45)])
        turned(W0, 'q_paint_r', (x1 + 0.17, 16.1, 1.35), [(0.0, -0.08), (0.30, -0.08), (0.30, -0.05), (0.16, -0.05), (0.16, 0.05), (0.30, 0.05), (0.30, 0.08), (0.0, 0.08)], 22, 'x')
        for k in range(4): hose(W0, 'q_rubber', [(x1 + 0.135 + 0.024 * k, 16.1 + 0.19 * math.cos(TAU * j / 18), 1.35 + 0.19 * math.sin(TAU * j / 18)) for j in range(19)], 0.013, 5)
    # by the front: a bicycle stand, planters of clipped box, bollards that keep the lorries off the wall
    for k in range(4): hose(W0, 'q_steel', [(-20.6 + 0.55 * k, y0 - 0.95, TOP), (-20.6 + 0.55 * k, y0 - 0.95, 0.85), (-20.6 + 0.55 * k, y0 - 0.30, 0.85), (-20.6 + 0.55 * k, y0 - 0.30, TOP)], 0.024, 9, 0.18)
    collide((-20.7, y0 - 1.0, 0.0), (-18.9, y0 - 0.25, 0.85))
    for x in (x0 - 0.35, x1 + 0.75):
        turned(W0, 'q_paint_y', (x, y0 - 0.75, TOP), [(0.09, 0.0), (0.09, 0.95), (0.07, 1.0), (0.0, 1.02)], 16, 'z'); turned(W0, 'q_paint_k', (x, y0 - 0.75, TOP), [(0.0925, 0.62), (0.0925, 0.80)], 16, 'z')
        collide((x - 0.09, y0 - 0.84, 0.0), (x + 0.09, y0 - 0.66, 1.05))


def shed_dress():
    x0, x1, y0, y1 = SX0, SX1, SY0, SY1; ym = 0.5 * (y0 + y1); slope = (RIDGE - EAVE) / (ym - y0); ov = 0.6
    zf = EAVE - ov * slope + 0.17
    sky = lambda x: any(abs(x - 0.15 - (6.0 * k + 3.0)) < 0.62 for k in range(4))           # (four light strips a slope)
    v = Vector((0, 1, slope)); n = Vector((0, -slope, 1))
    ribs('q_clad', (x0 - 0.15, y0 - ov, zf), (1, 0, 0), v, n, x1 - x0 + 0.3, math.hypot(ym - y0 + ov, RIDGE + 0.17 - zf), skipf=sky)
    zb = EAVE + 0.14; sb = (RIDGE + 0.17 - zb) / (y1 + 0.15 - ym)
    vb = Vector((0, -1, sb)); nb = Vector((0, sb, 1))
    ribs('q_clad', (x0 - 0.15, y1 + 0.15, zb), (1, 0, 0), vb, nb, x1 - x0 + 0.3, math.hypot(y1 + 0.15 - ym, RIDGE + 0.17 - zb), skipf=sky)
    for k in range(4):
        xm = x0 + 3.0 + 6.0 * k
        for (ya, za_, yb, zb_) in ((y0 - ov + 0.5, zf + 0.5 * slope, ym - 0.5, RIDGE + 0.17 - 0.5 * slope), (y1 - 0.4, zb + 0.55 * sb, ym + 0.5, RIDGE + 0.17 - 0.5 * sb)):
            beam('w_sky', (xm, ya, za_ + 0.02), (xm, yb, zb_ + 0.02), 1.0, 0.045)
            for s in (-0.52, 0.52): beam('q_galv', (xm + s, ya, za_ + 0.03), (xm + s, yb, zb_ + 0.03), 0.05, 0.06)
    # turbine vents on the ridge
    for x in (x0 + 6.0, x0 + 12.0, x0 + 18.0):
        turned(W0, 'q_galv', (x, ym, RIDGE + 0.2), [(0.30, 0.0), (0.22, 0.12), (0.22, 0.30), (0.34, 0.38), (0.38, 0.52), (0.33, 0.66), (0.18, 0.75), (0.0, 0.77)], 20, 'z')
        with near(140):
            for k in range(20):
                a = TAU * k / 20; e = (math.cos(a), math.sin(a)); f = (math.cos(a + 0.22), math.sin(a + 0.22))
                quad2('q_steel', (x + 0.33 * e[0], ym + 0.33 * e[1], RIDGE + 0.59), (x + 0.43 * f[0], ym + 0.43 * f[1], RIDGE + 0.72), (x + 0.38 * f[0], ym + 0.38 * f[1], RIDGE + 0.85), (x + 0.24 * e[0], ym + 0.24 * e[1], RIDGE + 0.9))
    # the walls' ribs: back, the two gables, the fascia; corner flashings
    top = lambda y: EAVE + min(y - y0, y1 - y) * slope + 0.06
    ribs('q_clad', (x1, y1, 1.2), (-1, 0, 0), (0, 0, 1), (0, 1, 0), x1 - x0, EAVE - 1.2)
    ribs('q_clad', (x0, y1, 1.2), (0, -1, 0), (0, 0, 1), (-1, 0, 0), y1 - y0, lambda t: top(y1 - t) - 1.2); ribs('q_clad', (x1, y0, 1.2), (0, 1, 0), (0, 0, 1), (1, 0, 0), y1 - y0, lambda t: top(y0 + t) - 1.2)
    ribs('q_clad', (x0, y0 - 0.02, 4.62), (1, 0, 0), (0, 0, 1), (0, -1, 0), x1 - x0, EAVE - 4.62, 0.24, 0.025, lambda t: abs((t % 6.0) - 3.0) < 0.42)
    for (x, sx) in ((x0, -1), (x1, 1)):
        for (y, sy) in ((y0, -1), (y1, 1)): cbox(W0, 'q_paint_b', (x - 0.16 * sx, y - 0.0 * sy, 1.2), (x + 0.05 * sx, y + 0.05 * sy, EAVE), 0.01)
        beam('q_paint_b', (x + 0.03 * sx, y0 - ov, EAVE - ov * slope + 0.12), (x + 0.03 * sx, ym, RIDGE + 0.13), 0.20, 0.16); beam('q_paint_b', (x + 0.03 * sx, ym, RIDGE + 0.13), (x + 0.03 * sx, y1 + 0.15, EAVE + 0.10), 0.20, 0.16)
    # the columns made into rolled sections: flanges front and back, base bolts, striped feet
    for k in range(5):
        xi = min(max(x0 + 6.0 * k, x0 + 0.13), x1 - 0.13)
        for y in (y0 + 0.16, y1 - 0.16):
            for s in (-1, 1): box('q_paint_b', (xi - 0.17, y + s * 0.15, TOP), (xi + 0.17, y + s * 0.175, EAVE - 0.1))
            with near(50): bolts(W0, 'q_galv', (xi - 0.17, y - 0.19, TOP + 0.03), (xi + 0.17, y - 0.19, TOP + 0.03), 2, (0, 0, 1), 0.018)
        for j in range(5): box('q_paint_y' if j % 2 == 0 else 'q_paint_k', (xi - 0.175, y0 - 0.02, TOP + 0.03 + 0.2 * j), (xi + 0.175, y0 - 0.012, TOP + 0.23 + 0.2 * j))
        turned(W0, 'q_paint_k', (xi, y0 - 0.25, TOP), [(0.083, 0.55), (0.083, 0.75)], 12, 'z')
    # a crane rail along the workshop bay with its hoist, cable trays and pipes under the eaves, a compressor's air line
    beam('q_paint_y', (12.3, 21.6, 4.35), (17.7, 21.6, 4.35), 0.16, 0.28)
    for x in (12.25, 17.6): beam('q_paint_b', (x, 21.6, 4.5), (x, 21.6, 5.6), 0.12)
    cbox(W0, 'q_paint_r', (14.9, 21.35, 3.85), (15.5, 21.85, 4.18), 0.04); hose(W0, 'q_steel', [(15.2, 21.6, 3.85), (15.2, 21.6, 2.75)], 0.012, 6)
    hose(W0, 'q_steel', [(15.2, 21.6, 2.75), (15.2, 21.6, 2.62), (15.29, 21.6, 2.55), (15.25, 21.6, 2.45), (15.13, 21.6, 2.47)], 0.024, 8, 0.04)
    beam('q_galv', (x0 + 0.3, y1 - 0.42, 4.2), (x1 - 0.3, y1 - 0.42, 4.2), 0.24, 0.05)
    with near(70):
        for k, g in enumerate(('q_black', 'q_paint_b', 'q_black', 'q_paint_r')): hose(W0, g, [(x0 + 0.3, y1 - 0.5 + 0.05 * k, 4.245), (x1 - 0.3, y1 - 0.5 + 0.05 * k, 4.245)], 0.016, 6)
        for k in range(3): conduit([(x0 + 3.0 + 6.0 * k, y1 - 0.40, 4.2), (x0 + 3.0 + 6.0 * k, y1 - 0.28, 4.05), (x0 + 3.0 + 6.0 * k, y1 - 0.28, 1.6)]); cbox(W0, 'w_unit', (x0 + 2.85 + 6.0 * k, y1 - 0.34, 1.35), (x0 + 3.15 + 6.0 * k, y1 - 0.22, 1.65), 0.01)
        for (x, yy) in ((0.4, y1 - 0.30), (6.4, y1 - 0.30)):
            turned(W0, 'q_paint_r', (x, yy, 1.35), [(0.0, 0.0), (0.075, 0.02), (0.08, 0.05), (0.08, 0.42), (0.05, 0.48), (0.02, 0.50), (0.02, 0.56), (0.0, 0.56)], 14, 'z'); cbox(W0, 'q_paint_r', (x - 0.14, y1 - 0.235, 2.1), (x + 0.14, y1 - 0.225, 2.38), 0.0)
        # the west gable's meter board and a rain butt
        cbox(W0, 'w_unit', (x0 - 0.28, 23.2, 1.3), (x0 - 0.03, 24.2, 2.5), 0.02); conduit([(x0 - 0.12, 23.5, 2.5), (x0 - 0.12, 23.5, 4.6)], 0.03); conduit([(x0 - 0.12, 23.9, 1.3), (x0 - 0.12, 23.9, TOP)], 0.03)


def plant_dress():
    """What a real plant hangs on its steel: pipe runs with valves and flanges, a walkway round the dryer's head, ribs on
    the bins and the filter, bolted seams, cables, lamps."""
    BX = 31.0; SX, SY = 24.6, 19.6
    # the plinths as one slab with a kerb
    box('q_concrete', (22.2, 8.9, TOP - 0.02), (35.6, 23.2, TOP + 0.012), bottom=False)
    # the bins: ribs down every hopper, number plates, a vibrator on each
    for k in range(4):
        y = -14.2 + 2.5 * (k + 0.5)
        for u in (-0.7, 0.0, 0.7):
            for s in (-1, 1): beam('q_paint_g', (BX + s * 0.42, y + u * 0.26, 1.60), (BX + s * 1.60, y + u, 3.66), 0.05, 0.08)
            for s in (-1, 1): beam('q_paint_g', (BX + u * 0.4, y + s * 0.32, 1.60), (BX + u * 1.5, y + s * 1.22, 3.66), 0.05, 0.08)
        cbox(W0, 'q_paint_w', (BX - 1.66, y - 0.32, 3.35), (BX - 1.60, y + 0.32, 3.95), 0.01); text('q_paint_k', str(k + 1), 0.46, (BX - 1.665, y, 3.48), 'W')
        fr = Frame(BX - 1.02, y, 2.35, 0.0); fr.cyl('q_paint_b', (0, -0.2, 0), (0, 0.2, 0), 0.10, 14)
    # the dryer: rolled seams, lagging bands, a walkway with a rail on its west side and a stair
    p0, p1 = Vector((BX, 9.6, 3.95)), Vector((BX, 16.4, 3.45)); ax = (p1 - p0).normalized()
    for t in (0.06, 0.36, 0.64, 0.94): c = p0 + (p1 - p0) * t; cyl('q_steel', c - ax * 0.03, c + ax * 0.03, 1.135, 32)
    for k in range(3): c = p0 + (p1 - p0) * 0.5; cyl('q_steel', c - ax * (0.10 + 0.03 * k), c + ax * (0.10 + 0.03 * k), 1.27 - 0.04 * k, 36)
    beam('q_grate', (BX - 1.85, 9.4, 2.55), (BX - 1.85, 16.9, 2.55), 0.8, 0.05)
    for y in (9.5, 11.95, 14.4, 16.8):
        beam('q_steel_y', (BX - 2.2, y, TOP), (BX - 2.2, y, 3.65), 0.07); beam('q_steel_y', (BX - 2.2, y, 2.45), (BX - 1.1, y, 2.45), 0.08, 0.12)
    for z in (3.1, 3.65): beam('q_paint_y', (BX - 2.2, 9.5, z), (BX - 2.2, 16.8, z), 0.045)
    beam('q_paint_y', (BX - 2.2, 9.5, 2.66), (BX - 2.2, 16.8, 2.66), 0.02, 0.12)
    for s in (-0.38, 0.38): beam('q_steel_y', (BX - 1.85 + s, 9.4, 2.55), (BX - 1.85 + s, 7.1, TOP), 0.05, 0.2)
    for k in range(10): t = (k + 0.5) / 10; box('q_grate', (BX - 2.2, 7.1 + 2.3 * t - 0.12, 0.06 + 2.49 * t), (BX - 1.5, 7.1 + 2.3 * t + 0.12, 0.09 + 2.49 * t))
    for s in (-0.38, 0.38):
        beam('q_paint_y', (BX - 1.85 + s, 9.4, 3.6), (BX - 1.85 + s, 7.1, 1.05), 0.045); beam('q_paint_y', (BX - 1.85 + s, 7.1, TOP), (BX - 1.85 + s, 7.1, 1.05), 0.045)
    collide((BX - 2.25, 7.0, 0.0), (BX - 1.4, 9.4, 2.6))
    # the filter: stiffeners, a door, compressed-air header and its valves, an access ladder
    fx0, fx1, fy0, fy1 = 32.9, 35.2, 10.6, 15.4
    for k in range(9):
        y = fy0 + (fy1 - fy0) * k / 8
        for x in (fx0, fx1): box('q_clad', (x - 0.05, y - 0.03, 3.6), (x + 0.05, y + 0.03, 7.2))
    for z in (4.4, 5.6, 6.8): box('q_clad', (fx0 - 0.055, fy0 - 0.055, z), (fx1 + 0.055, fy1 + 0.055, z + 0.06))
    hose(W0, 'q_paint_b', [(fx0 - 0.25, fy0 + 0.2, 7.0), (fx0 - 0.25, fy1 - 0.2, 7.0)], 0.09, 12)
    with near(120):
        for k in range(8): y = fy0 + 0.5 + 0.55 * k; hose(W0, 'q_galv', [(fx0 - 0.25, y, 7.05), (fx0 - 0.25, y, 7.42), (fx0 + 0.3, y, 7.42)], 0.03, 7, 0.1); cbox(W0, 'q_paint_k', (fx0 - 0.31, y - 0.06, 7.14), (fx0 - 0.19, y + 0.06, 7.28), 0.01)
    # pipes: bitumen (lagged, twin) from the tank to the mixer, fuel to the burner, with flanges, valves and stands
    for d in (0.0, 0.22):
        P = [(27.45, 12.9 + d, 0.9), (28.3, 12.9 + d, 0.9), (28.3, 17.6 + d, 0.9), (30.0, 17.6 + d, 0.9), (30.0, 17.6 + d, 2.4), (30.5, 17.2, 2.6 + d)]
        hose(W0, 'q_galv', P, 0.075, 12, 0.18)
        for (x, y) in ((28.3, 14.2 + d), (28.3, 16.2 + d)): cyl('q_steel', (x, y - 0.03, 0.9), (x, y + 0.03, 0.9), 0.125, 14)
        turned(W0, 'q_paint_r', (28.3, 15.2 + d * 3, 1.14), [(0.10, 0.0), (0.12, 0.012), (0.10, 0.024), (0.08, 0.012), (0.10, 0.0)], 16, 'z'); cyl('q_steel', (28.3, 15.2 + d * 3, 0.9), (28.3, 15.2 + d * 3, 1.15), 0.02, 8)
    for y in (13.4, 15.6, 17.6): box('q_steel_y', (28.2, y - 0.04, TOP), (28.4, y + 0.04, 0.82))
    # the bitumen tank: lagging seams, a gauge board, a manhole and a rail on its roof, a hazard plate
    tx, ty = 26.4, 12.6
    for k in range(10): a = TAU * k / 10; beam('q_steel', (tx + 1.152 * math.cos(a), ty + 1.152 * math.sin(a), 0.5), (tx + 1.152 * math.cos(a), ty + 1.152 * math.sin(a), 6.2), 0.03, 0.012)
    turned(W0, 'q_galv', (tx, ty, 6.2), [(1.16, 0.0), (0.4, 0.22), (0.32, 0.22), (0.32, 0.38), (0.0, 0.40)], 24, 'z')
    hose(W0, 'q_paint_y', [(tx + 1.05 * math.cos(TAU * k / 24), ty + 1.05 * math.sin(TAU * k / 24), 7.2) for k in range(25)], 0.022, 6)
    for k in range(8): a = TAU * k / 8; beam('q_paint_y', (tx + 1.05 * math.cos(a), ty + 1.05 * math.sin(a), 6.2), (tx + 1.05 * math.cos(a), ty + 1.05 * math.sin(a), 7.2), 0.035)
    cbox(W0, 'q_paint_w', (tx - 0.62, ty - 1.22, 2.5), (tx + 0.62, ty - 1.16, 3.05), 0.01); text('q_paint_k', 'BITUMEN', 0.22, (tx, ty - 1.225, 2.78), 'S'); text('q_paint_r', 'HOT 160 C', 0.17, (tx, ty - 1.225, 2.56), 'S')
    # the silo: plate seams and stiffeners, a level board, lamps under it for the lorry, hazard stripes on the legs
    for k in range(12): a = TAU * k / 12 + 0.13; beam('q_galv', (SX + 1.905 * math.cos(a), SY + 1.905 * math.sin(a), 6.05), (SX + 1.905 * math.cos(a), SY + 1.905 * math.sin(a), 12.9), 0.05, 0.02)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for j in range(6): box('q_paint_k' if j % 2 else 'q_paint_y', (SX + sx * 1.368 - 0.146, SY + sy * 1.368 - 0.146, 0.3 + 0.22 * j), (SX + sx * 1.368 + 0.146, SY + sy * 1.368 + 0.146, 0.52 + 0.22 * j))
    cbox(W0, 'q_paint_b', (SX - 1.3, SY - 2.02, 9.1), (SX + 1.3, SY - 1.88, 10.3), 0.02); text('q_paint_w', 'HOT MIX', 0.5, (SX, SY - 2.03, 9.72), 'S'); text('q_paint_y', '80 T', 0.36, (SX, SY - 2.03, 9.24), 'S')
    # the elevator's angle frame and its inspection doors; cables from the control cabin along a tray
    for (dx, dy) in ((-0.45, -0.4), (0.45, -0.4), (-0.45, 0.4), (0.45, 0.4)): beam('q_steel', (28.6 + dx, 19.6 + dy, TOP), (28.6 + dx, 19.6 + dy, 14.9), 0.09)
    for z in (1.0, 6.2, 11.0): cbox(W0, 'q_steel_y', (28.35, 19.6 - 0.44, z), (28.85, 19.6 - 0.40, z + 0.7), 0.01)
    cbox(W0, 'q_galv', (25.2, 5.35, 2.35), (28.95, 5.6, 2.42), 0.005); cbox(W0, 'q_galv', (28.72, 5.35, 2.35), (28.95, 13.2, 2.42), 0.005)
    for (x, y) in ((27.0, 5.47), (28.83, 5.5), (28.83, 9.0), (28.83, 12.9)): cbox(W0, 'q_steel_y', (x - 0.05, y - 0.05, TOP), (x + 0.05, y + 0.05, 2.35), 0.008)
    with near(70):
        for k in range(4): hose(W0, ('q_black', 'q_paint_b', 'q_black', 'q_paint_r')[k], [(25.2, 5.40 + 0.05 * k, 2.44), (28.90 - 0.05 * k, 5.40 + 0.05 * k, 2.44), (28.90 - 0.05 * k, 13.2, 2.44)], 0.018, 6, 0.1)
    # the control cabin: corner posts, a roof rail, an air conditioner, a step rail
    cx0, cx1, cy0, cy1 = 22.0, 25.2, 3.2, 5.8
    for x in (cx0, cx1):
        for y in (cy0, cy1): cbox(W0, 'q_paint_b', (x - 0.05, y - 0.05, TOP), (x + 0.05, y + 0.05, 2.75), 0.01)
    for z in (0.16, 2.62): cbox(W0, 'q_paint_b', (cx0 - 0.07, cy0 - 0.07, z), (cx1 + 0.07, cy0 - 0.02, z + 0.12), 0.01); cbox(W0, 'q_paint_b', (cx0 - 0.07, cy1 + 0.02, z), (cx1 + 0.07, cy1 + 0.07, z + 0.12), 0.01)
    rooftop_unit(Frame(24.2, 4.5, 2.74, 0.0))


def bays_dress():
    """The material bays: a coping of steel angle on the dividing walls' ends, painted height marks, name boards."""
    xa, xb, yf = -33.8, -13.6, -17.0; pitch = (xb - xa) / 3
    for k in range(4):
        x = xa + pitch * k
        for sx in (-1, 1): cbox(W0, 'q_steel_y', (x + sx * 0.30 - 0.02 * sx, yf - 0.12, TOP), (x + sx * 0.335, yf + 0.035, 2.44), 0.008)
        for j in range(8): box('q_paint_y' if j % 2 == 0 else 'q_paint_k', (x - 0.28, yf + 0.0, TOP + 0.02 + 0.16 * j), (x + 0.28, yf + 0.012, TOP + 0.18 + 0.16 * j))
    for k, nm in enumerate(('SAND 0-4', 'GRAVEL 8-16', 'MILLINGS')):
        x = xa + pitch * (k + 0.5); y = -25.32
        for u in (-1.3, 1.3): cbox(W0, 'q_galv', (x + u - 0.04, y - 0.04, 2.4), (x + u + 0.04, y + 0.04, 3.9), 0.006)
        cbox(W0, 'q_paint_b', (x - 1.6, y + 0.04, 3.05), (x + 1.6, y + 0.08, 3.85), 0.012); text('q_paint_w', nm, 0.42, (x, y + 0.085, 3.3), 'N')


# ------------------------------------------------------------------ THE YARD ITSELF: kerbs, drains, worn asphalt, stores
def yard_dress():
    R = random.Random(77); z = TOP
    # the kerb round the paving, in one-metre stones with a gap at the gate
    def kerb(xa, ya, xb, yb):
        L = math.hypot(xb - xa, yb - ya); fr = Frame(xa, ya, 0.0, math.atan2(yb - ya, xb - xa)); n = int(round(L / 1.5))
        for k in range(n): prism_k(fr, L * k / n + 0.006, L * (k + 1) / n - 0.006)
    def prism_k(fr, a, b):
        P = [(-0.075, -0.05), (0.075, -0.05), (0.075, 0.16), (0.045, 0.19), (-0.075, 0.19)]
        for i in range(1, 5):
            p, q = P[i], P[(i + 1) % 5]; d = (q[1] - p[1], -(q[0] - p[0]))
            pquad(fr, 'q_concrete', (a, p[0], p[1]), (b, p[0], p[1]), (b, q[0], q[1]), (a, q[0], q[1]), [(0, d[0], d[1])] * 4)
    e = 0.62
    for a in ((-PX + e, -PY + e, PX - e, -PY + e), (PX - e, -PY + e, PX - e, PY - e), (PX - e, PY - e, -PX + e, PY - e), (-PX + e, PY - e, -PX + e, 5.6), (-PX + e, -5.2, -PX + e, -PY + e)): kerb(*a)
    # between the kerb and the fence: gravel
    for (a, b, c, d) in ((-PX, -PY, PX, -PY + e), (-PX, PY - e, PX, PY), (PX - e, -PY + e, PX, PY - e), (-PX, 5.6, -PX + e, PY - e), (-PX, -PY + e, -PX + e, -5.2)):
        box('q_gravel', (a, b, z), (c, d, z + 0.05), bottom=False)
    # the drainage channel across the yard with its cast gratings; gullies; manhole covers
    def channel(xa, xb, y):
        box('q_concrete', (xa, y - 0.19, z), (xb, y + 0.19, z + 0.006), bottom=False); box('q_black', (xa + 0.02, y - 0.11, z + 0.006), (xb - 0.02, y + 0.11, z + 0.007), bottom=False)
        n = int((xb - xa) / 0.5)
        for k in range(n):
            u = xa + 0.02 + 0.5 * k
            with near(45):
                for j in range(9): box('q_plate', (u + 0.054 * j, y - 0.105, z + 0.007), (u + 0.054 * j + 0.03, y + 0.105, z + 0.014), bottom=False)
            for s in (-1, 1): box('q_plate', (u, y + s * 0.12 - 0.015, z + 0.006), (u + 0.49, y + s * 0.12 + 0.015, z + 0.015), bottom=False)
    channel(-12.0, 12.0, -14.9); channel(-6.0, 18.0, 13.55)
    for (x, y) in ((-3.0, 2.0), (9.0, -8.0), (-19.0, 6.4), (18.6, 9.2)):
        turned(W0, 'q_concrete', (x, y, z), [(0.46, 0.0), (0.44, 0.008), (0.34, 0.008)], 28, 'z'); turned(W0, 'q_plate', (x, y, z), [(0.335, 0.008), (0.33, 0.014), (0.0, 0.014)], 28, 'z')
        with near(35):
            for i in range(-4, 5):
                for j in range(-4, 5):
                    if math.hypot(i, j) < 4.1: box('q_plate', (x + 0.07 * i - 0.018, y + 0.07 * j - 0.018, z + 0.014), (x + 0.07 * i + 0.018, y + 0.07 * j + 0.018, z + 0.018), bottom=False)
    # the asphalt's age: trenches made good, patches, sealed cracks, oil under the bays, millings swept off the lorries
    def patch(x, y, w, d, a, g='w_asph_new'):
        fr = Frame(x, y, z, a); fr.quad(g, (-w / 2, -d / 2, 0.004), (w / 2, -d / 2, 0.004), (w / 2, d / 2, 0.004), (-w / 2, d / 2, 0.004))
        for (p, q) in (((-w / 2, -d / 2), (w / 2, -d / 2)), ((w / 2, -d / 2), (w / 2, d / 2)), ((w / 2, d / 2), (-w / 2, d / 2)), ((-w / 2, d / 2), (-w / 2, -d / 2))): seal([fr((p[0], p[1], 0))[:2], fr((q[0], q[1], 0))[:2]], 0.045)
    def seal(P, w):
        Q = []
        for (a, b) in zip(P[:-1], P[1:]):
            n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 0.35))
            for k in range(n): Q.append((a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n))
        Q.append(P[-1]); E = []
        for i, q in enumerate(Q):
            a, b = Q[max(i - 1, 0)], Q[min(i + 1, len(Q) - 1)]; d = Vector((b[0] - a[0], b[1] - a[1])).normalized(); hw = 0.5 * w * R.uniform(0.6, 1.3); j = R.uniform(-0.012, 0.012)
            E.append(((q[0] - d.y * (hw + j), q[1] + d.x * (hw + j), z + 0.006), (q[0] + d.y * (hw - j), q[1] - d.x * (hw - j), z + 0.006)))
        for a, b in zip(E[:-1], E[1:]): pquad(W0, 'w_seal', a[0], a[1], b[1], b[0], [(0, 0, 1)] * 4)
    with near(160):
        for p in ((-3.2, 5.2, 27.0, 0.9, 0.0), (10.4, -0.9, 0.9, 11.4, 0.0), (-24.0, -8.5, 4.2, 2.6, 0.0), (-9.5, -6.0, 3.0, 2.2, 0.06), (17.0, -5.5, 3.6, 5.0, 0.0), (3.0, 9.8, 5.2, 2.4, -0.03), (-17.5, 3.0, 2.2, 1.6, 0.1), (-26.0, 3.4, 1.4, 1.4, 0.0)): patch(*p)
        for k in range(26):
            x, y, a = R.uniform(-30, 26), R.uniform(-13, 11), R.choice((0.0, 0.5 * math.pi, 0.3, 1.9, 2.6)) + R.uniform(-0.25, 0.25); P = [(x, y)]
            for i in range(R.randrange(5, 15)):
                a += R.uniform(-0.45, 0.45); x += 0.6 * math.cos(a); y += 0.6 * math.sin(a)
                if not (-34 < x < 21 and -14.2 < y < 11.0): break
                P.append((x, y))
            if len(P) > 2: seal(P, 0.05)
        def spill(x, y, r, g, h=0.003):
            n = 18; ph = [R.uniform(0, TAU) for _ in range(3)]
            rim = [(x + r * (1 + 0.2 * math.sin(2 * t + ph[0]) + 0.13 * math.sin(3 * t + ph[1]) + 0.08 * math.sin(7 * t + ph[2])) * math.cos(t), y + 0.8 * r * (1 + 0.2 * math.sin(2 * t + ph[0]) + 0.13 * math.sin(3 * t + ph[1])) * math.sin(t), z + h) for t in (TAU * i / n for i in range(n))]
            for i in range(n): ptri(W0, g, ((x, y, z + h), rim[i], rim[(i + 1) % n]), [(0, 0, 1)] * 3)
        for k in range(6):
            for j in range(3): spill(-10.0 + 4.0 * k + R.uniform(-0.7, 0.7), R.uniform(-23.5, -17.5), R.uniform(0.12, 0.42), 'w_oil')
        for (x, y) in ((-1.5, 14.2), (4.0, 13.9), (9.5, 14.3), (28.0, -19.2), (27.3, -19.6), (20.0, -14.4)): spill(x, y, R.uniform(0.25, 0.6), 'w_oil')
    with near(60):
        for k in range(420):                                       # loose stone by the bays and under the bins
            if k < 280: x, y = R.uniform(-33.2, -14.0), -16.9 + abs(R.gauss(0, 1.1))
            else: x, y = 29.0 + R.gauss(0, 1.3), R.uniform(-14.5, -3.0)
            r = R.uniform(0.012, 0.045); ball(('q_gravel', 'w_millings')[0 if x < -20.5 or x > 20 else 1], (x, y, z + r * 0.5), r, 1.0, 0.75, 5, 3)
    # wheel stops at the heads of the bays (behind where the axles come to rest), a bollard between each two
    for k in range(6):
        x = -10.0 + 4.0 * k
        prism(Frame(x, -24.62, z, 0.5 * math.pi), 'q_concrete', [(-0.09, 0.0), (0.09, 0.0), (0.06, 0.13), (-0.06, 0.13)], -0.9, 0.9, 0.02)
        with near(60):
            for u in (-0.6, 0.0, 0.6): box('q_paint_y', (x + u - 0.12, -24.71, z + 0.131), (x + u + 0.12, -24.53, z + 0.134))
    # behind the office: a store container, precast rings, drain pipes in their cradle, cable drums, a site toilet
    container(-28.2, 22.9, 0.0); pipes(-21.5, 23.1)
    rings(-33.0, 22.6)
    toilet(-24.35, 23.3)
    # along the south fence, east of the bays: concrete barriers stacked, a stack of trench plates
    for (u, lv) in ((0, 0), (1, 0), (0.5, 1)): safety_barrier(19.6 + 0.0 * u, -25.0 + 0.66 * u, z + 0.82 * lv)
    # the fence's straining posts with their braces, three strands of wire over it all round
    for (xa, ya, xb, yb) in ((-FX, -FY, FX, -FY), (FX, -FY, FX, FY), (FX, FY, -FX, FY), (-FX, FY, -FX, 4.75), (-FX, -4.75, -FX, -FY)):
        L = math.hypot(xb - xa, yb - ya); ux, uy = (xb - xa) / L, (yb - ya) / L; ox, oy = uy, -ux; n = max(1, int(round(L / 3.0)))
        for i in range(n + 1):
            x, y = xa + ux * L * i / n, ya + uy * L * i / n
            beam('q_galv', (x, y, FENCE_H + 0.04), (x + ox * 0.26, y + oy * 0.26, FENCE_H + 0.36), 0.035)
            if i % 4 == 0 and i < n: beam('q_galv', (x + ux * 0.03, y + uy * 0.03, FENCE_H - 0.25), (x + ux * 1.5, y + uy * 1.5, TOP + 0.02), 0.04)
        with near(110):
            for t in (0.33, 0.66, 0.98): beam('q_galv', (xa + ox * 0.26 * t, ya + oy * 0.26 * t, FENCE_H + 0.05 + 0.31 * t), (xb + ox * 0.26 * t, yb + oy * 0.26 * t, FENCE_H + 0.05 + 0.31 * t), 0.008)
    # the gate: a post with the call box and card reader, a camera on the lamp-side post
    x, y = -FX - 0.55, 5.1
    hose(W0, 'q_paint_k', [(x, y, TOP - 0.1), (x, y, 1.15), (x - 0.12, y - 0.02, 1.25)], 0.04, 10, 0.1); cbox(W0, 'w_unit', (x - 0.24, y - 0.13, 1.12), (x - 0.10, y + 0.13, 1.50), 0.02)
    with near(40): cbox(W0, 'q_screen', (x - 0.245, y - 0.08, 1.36), (x - 0.24, y + 0.08, 1.45), 0.0); [box('q_black', (x - 0.246, y - 0.08, 1.16 + 0.03 * k), (x - 0.24, y + 0.08, 1.175 + 0.03 * k)) for k in range(5)]


def container(x, y, ang):
    """A twenty-foot store container: corrugated sides, corner castings, doors with their bars."""
    fr = Frame(x, y, TOP, ang); L, W, H = 3.03, 1.22, 2.59; g = 'q_cont'
    cbox(fr, g, (-L + 0.05, -W + 0.06, 0.12), (L - 0.05, W - 0.06, H - 0.04), 0.01)
    for sx in (-1, 1):
        for sy in (-1, 1):
            cbox(fr, 'q_cont_d', (sx * L, sy * W, 0.0), (sx * (L - 0.12), sy * (W - 0.12), H), 0.01)
            for z0 in (0.0, H - 0.13): cbox(fr, 'q_steel', (sx * (L + 0.005), sy * (W + 0.005), z0), (sx * (L - 0.17), sy * (W - 0.15), z0 + 0.13), 0.012)
    for sy in (-1, 1):
        for z0, z1 in ((0.03, 0.17), (H - 0.11, H - 0.01)): cbox(fr, 'q_cont_d', (-L + 0.1, sy * W, z0), (L - 0.1, sy * (W - 0.07), z1), 0.008)
        k = 0
        while -L + 0.2 + 0.28 * k < L - 0.4:
            u = -L + 0.2 + 0.28 * k; k += 1
            a, b = sy * (W - 0.062), sy * (W - 0.022)
            Q = [(u, a), (u + 0.06, b), (u + 0.14, b), (u + 0.20, a)]
            for (p, q), nn in zip(zip(Q[:-1], Q[1:]), ((-0.55, sy * 0.83, 0), (0, sy, 0), (0.55, sy * 0.83, 0))): pquad(fr, g, (p[0], p[1], 0.17), (q[0], q[1], 0.17), (q[0], q[1], H - 0.11), (p[0], p[1], H - 0.11), [nn] * 4)
    fr.box('q_black', (L - 0.048, -0.006, 0.18), (L - 0.044, 0.006, H - 0.12))
    for v in (-0.85, -0.32, 0.32, 0.85):
        fr.cyl('q_galv', (L - 0.0, v, 0.12), (L - 0.0, v, H - 0.08), 0.017, 8); fr.beam('q_galv', (L + 0.02, v, 1.15), (L + 0.02, v + (0.3 if v < 0 else -0.3), 1.15), 0.02, 0.04)
        for z0 in (0.3, 1.15, 2.2): cbox(fr, 'q_galv', (L - 0.05, v - 0.04, z0 - 0.03), (L + 0.025, v + 0.04, z0 + 0.03), 0.005)
    fr.collide((-L, -W, 0.0), (L, W, H))


def pipes(x, y):
    """Drain pipes, six and five and four, chocked on timbers, ends open."""
    r = 0.225; L = 1.35
    for u in (-0.9, 0.9): cbox(W0, 'q_wood', (x + u - 0.06, y - 1.5, TOP), (x + u + 0.06, y + 1.45, TOP + 0.1), 0.006); [cbox(W0, 'q_wood', (x + u - 0.06, y + s * 1.42 - 0.05, TOP + 0.1), (x + u + 0.06, y + s * 1.42 + 0.05, TOP + 0.32), 0.006) for s in (-1, 1)]
    for row, n in enumerate((6, 5, 4)):
        for k in range(n):
            c = (x, y - (n - 1) * r + 2 * r * k, TOP + 0.1 + r + row * r * 1.732)
            turned(W0, 'w_pipe', c, [(r * 0.84, -L), (r * 0.97, -L), (r * 0.97, L - 0.25), (r * 1.0, L - 0.22), (r * 1.0, L), (r * 0.86, L), (r * 0.84, -L)], 20, 'x')
    collide((x - L, y - 1.5, 0.0), (x + L, y + 1.5, 1.4))


def rings(x, y):
    """Precast manhole rings, two high, and their covers."""
    for (dx, dy, n) in ((0.0, 0.0, 2), (0.05, 1.45, 3)):
        for k in range(n): turned(W0, 'q_concrete', (x + dx + 0.02 * k, y + dy, TOP + 0.52 * k), [(0.52, 0.0), (0.66, 0.0), (0.67, 0.02), (0.67, 0.47), (0.64, 0.50), (0.52, 0.50), (0.52, 0.0)], 28, 'z')
    collide((x - 0.7, y - 0.7, 0.0), (x + 0.75, y + 2.15, 1.5))


def toilet(x, y):
    fr = Frame(x, y, TOP, -0.5 * math.pi)
    cbox(fr, 'q_paint_k', (-0.58, -0.58, 0.0), (0.58, 0.58, 0.14), 0.03); cbox(fr, 'q_cont', (-0.55, -0.55, 0.14), (0.55, 0.55, 2.1), 0.05)
    turned(fr, 'q_paint_w', (0, 0, 2.1), [(0.60, 0.0), (0.56, 0.06), (0.30, 0.20), (0.0, 0.24)], 4, 'z'); cbox(fr, 'w_unit', (0.55, -0.40, 0.18), (0.575, 0.40, 2.0), 0.01)
    fr.cyl('q_paint_k', (-0.4, 0.4, 2.1), (-0.4, 0.4, 2.45), 0.045, 10); fr.box('q_paint_g', (0.575, 0.26, 1.05), (0.60, 0.34, 1.17)); fr.box('q_paint_w', (0.575, -0.14, 1.45), (0.58, 0.14, 1.75))
    fr.collide((-0.58, -0.58, 0.0), (0.6, 0.58, 2.2))


def safety_barrier(x, y, z, L=2.6):
    """A concrete safety barrier, lifting slots at its foot, reflectors on its flanks."""
    prism(Frame(x, y, z, 0.5 * math.pi), 'q_concrete', [(-0.30, 0.0), (0.30, 0.0), (0.30, 0.08), (0.15, 0.33), (0.10, 0.81), (-0.10, 0.81), (-0.15, 0.33), (-0.30, 0.08)], -L / 2, L / 2, 0.02)
    collide((x - L / 2, y - 0.3, max(0.0, z - TOP)), (x + L / 2, y + 0.3, z + 0.81))


def barriers_and_trailers():
    arrow_trailer(8.6, 18.6, math.radians(90.0)); light_tower(-2.6, 18.0, math.radians(-90.0)); paver(3.0, 20.4, math.radians(-90.0))


def write_paint(path):
    """The yard's markings are paint (engine/paint.h), in game space: x east, z south."""
    y = TOP; L = []
    def line(x0, z0, x1, z1, w, c, more=''): L.append('line %.3f %.3f %.3f  %.3f %.3f %.3f  %.3f %s %s' % (x0, y, z0, x1, y, z1, w, c, more))
    for k in range(7): line(-12.0 + 4.0 * k, 16.0, -12.0 + 4.0 * k, 25.0, 0.12, 'white', 'wear 0.35')
    line(-12.06, 25.0, 12.06, 25.0, 0.12, 'white', 'wear 0.35'); line(-12.0, 15.95, 12.0, 15.95, 0.12, 'yellow', 'dash 0.4 0.4 wear 0.4')
    for k in range(6): L.append('text %.3f %.3f %.3f  0.0 1.30 white wear 0.35 "%d"' % (-10.0 + 4.0 * k, y, 17.6, k + 1))
    line(-34.15, -4.0, -34.15, 4.0, 0.30, 'white', 'wear 0.35')
    for s in (-1, 1): line(-33.0, s * 4.0, -10.0, s * 4.0, 0.10, 'yellow', 'dash 1.2 1.2 wear 0.4')
    L.append('arrow -29.5 %.3f 2.0  1.5708 ahead 2.6 white wear 0.35' % y); L.append('arrow -29.5 %.3f -2.0  -1.5708 ahead 2.6 white wear 0.35' % y)
    L.append('text -25.6 %.3f 2.0  1.5708 1.30 white wear 0.4 "10"' % y); L.append('text -21.8 %.3f 2.0  1.5708 1.10 white wear 0.4 "SLOW"' % y)
    # the walkway from the office along the stores to the shed, and its crossing
    L.append('fill green wear 0.45 n 4  -17.6 %.3f -13.6  -6.6 %.3f -13.6  -6.6 %.3f -12.3  -17.6 %.3f -12.3' % (y, y, y, y))
    for zz in (-13.6, -12.3): line(-17.6, zz, -6.6, zz, 0.10, 'white', 'wear 0.35 order 1')
    L.append('zebra -26.72 %.3f -7.4  1.5708  3.0 4.4 0.5 0.5 white wear 0.35' % y)
    # keep clear: before the shed's workshop bay, the plant's side, the fuel pump
    for (x0, z0, x1, z1) in ((12.4, -13.0, 17.6, -10.6), (26.2, 18.0, 30.4, 20.2)):
        L.append('hatch 0.14 0.80 45 yellow wear 0.4 n 4  %.3f %.3f %.3f  %.3f %.3f %.3f  %.3f %.3f %.3f  %.3f %.3f %.3f' % (x0, y, z0, x1, y, z0, x1, y, z1, x0, y, z1))
        for a in ((x0, z0, x1, z0), (x1, z0, x1, z1), (x1, z1, x0, z1), (x0, z1, x0, z0)): line(*a, 0.12, 'yellow', 'wear 0.4 order 1')
    line(21.6, -8.6, 21.6, 14.0, 0.12, 'yellow', 'wear 0.4'); L.append('text 20.2 %.3f 2.0  0.0 0.80 yellow wear 0.4 "PLANT"' % y)
    with open(path, 'w', newline='\n') as f: f.write('vibe-paint 1\nwear_seed 1204\n# the road works depot\'s yard (tools/works/depot_detail.py write_paint)\n' + '\n'.join(L) + '\n')

# The pavilion's furniture (2026-12-23; the owner: "work on making objects higher quality in various buildings"): real shapes for what
# was built of plain boxes - padded seats, a mesh back that follows the spine, thin screens, keyboards with keys, sofas with crowned
# cushions, turned mugs - and the small things people leave on a desk. Run by make_office.py (exec, after its own helpers): the names
# below REPLACE its simple ones. Places, seat heights, colliders and the number of screens are the old ones: the people's seats
# (office.nav) and the screens' pictures go by them. The disorder has a generator of its own (KR): RNG's draws stay as they were.
KR = random.Random(23)


def lump(g, c, h, r, face=0.0, crown=(0, 0, 0, 0, 0, 0), seg=2, mid=3, tilt=0.0, faces='xXyYzZ', shape=None):
    """A rounded block: centre c, half sizes h, corner radius r, turned by face about the vertical (and leant back by tilt first).
    crown: how far the middle of each side (-x +x -y +y -z +z) swells. shape(p): bends the finished point (its own frame)."""
    r = min(r, min(h) * 0.999)
    if r < 0.0155: seg = 1; mid = min(mid, 3)      # (a rounding of a few millimetres: one chamfer, its shading round)
    cf, sf, ct, st = math.cos(face), math.sin(face), math.cos(tilt), math.sin(tilt)
    def ticks(e, bend):
        a = [-e + r - r * math.tan(math.pi / 4 * (1 - k / seg)) for k in range(seg + 1)]
        n = mid if bend else 1
        m = [-(e - r) + 2 * (e - r) * k / n for k in range(1, n)]
        return a + m + [-v for v in reversed(a)]
    def put(p):
        p = shape(p) if shape else p
        y, z = p[1] * ct + p[2] * st, -p[1] * st + p[2] * ct
        return Vector((c[0] + p[0] * cf - y * sf, c[1] + p[0] * sf + y * cf, c[2] + z))
    sides = {'x': (0, -1), 'X': (0, 1), 'y': (1, -1), 'Y': (1, 1), 'z': (2, -1), 'Z': (2, 1)}
    for si, key in enumerate('xXyYzZ'):
        if key not in faces: continue
        ax, sg = sides[key]; u, v = (ax + 1) % 3, (ax + 2) % 3
        bend = crown[si] != 0 or shape is not None
        tu, tv = ticks(h[u], bend), ticks(h[v], bend)
        P, core = [], []
        for a in tu:
            row = []
            for b in tv:
                q = [0, 0, 0]; q[ax], q[u], q[v] = sg * h[ax], a, b
                inner = [max(-(h[k] - r), min(h[k] - r, q[k])) for k in range(3)]
                d = Vector([q[k] - inner[k] for k in range(3)]).normalized()
                p = [inner[k] + r * d[k] for k in range(3)]
                p[ax] += sg * crown[si] * (1 - (a / h[u]) ** 2) * (1 - (b / h[v]) ** 2)
                row.append(put(p))
            P.append(row)
        na, nb = len(tu), len(tv)
        def nor(i, j):
            i0, i1, j0, j1 = max(i - 1, 0), min(i + 1, na - 1), max(j - 1, 0), min(j + 1, nb - 1)
            return ((P[i1][j] - P[i0][j]).cross(P[i][j1] - P[i][j0]) * sg).normalized()
        # (at a face's edge the two faces' normals meet at 45 degrees: the rounded direction itself)
        N = [[nor(i, j) for j in range(nb)] for i in range(na)]
        if shape is None:
            for i in range(na):
                for j in range(nb):
                    if min(i, na - 1 - i) <= seg or min(j, nb - 1 - j) <= seg:
                        q = [0, 0, 0]; q[ax], q[u], q[v] = sg * h[ax], tu[i], tv[j]
                        d = Vector([q[k] - max(-(h[k] - r), min(h[k] - r, q[k])) for k in range(3)]).normalized()
                        y, z = d.y * ct + d.z * st, -d.y * st + d.z * ct
                        N[i][j] = Vector((d.x * cf - y * sf, d.x * sf + y * cf, z))
        for i in range(na - 1):
            for j in range(nb - 1):
                a, b, c2, d = (i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)
                if sg < 0: b, d = d, b
                A, B, C, D = [P[k[0]][k[1]] for k in (a, b, c2, d)]; na_, nb_, nc_, nd_ = [N[k[0]][k[1]] for k in (a, b, c2, d)]
                tri(g, A, B, C, (na_, nb_, nc_)); tri(g, A, C, D, (na_, nc_, nd_))


def rbox(g, lo, hi, r=0.008, crown=(0, 0, 0, 0, 0, 0), seg=2):
    """An upright block with worn, rounded edges (what box() is, touched by a cabinet maker)."""
    lo2 = [min(a, b) for a, b in zip(lo, hi)]; hi2 = [max(a, b) for a, b in zip(lo, hi)]
    lump(g, [(a + b) / 2 for a, b in zip(lo2, hi2)], [(b - a) / 2 for a, b in zip(lo2, hi2)], r, 0.0, crown, seg)


def tube(g, pts, r, seg=8, close=False):
    """A round bar along the points, its joints mitred; r: one radius or one a point."""
    pts = [Vector(p) for p in pts]; n = len(pts); rr = r if isinstance(r, (list, tuple)) else [r] * n
    rings, up = [], None
    for i, p in enumerate(pts):
        a = pts[(i - 1) % n] if close or i > 0 else p; b = pts[(i + 1) % n] if close or i < n - 1 else p
        t = (b - a).normalized()
        if up is None: up = t.cross(Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))).normalized()
        up = (up - t * up.dot(t)).normalized(); w = t.cross(up)
        rings.append([(p + (up * math.cos(TAU * k / seg) + w * math.sin(TAU * k / seg)) * rr[i], up * math.cos(TAU * k / seg) + w * math.sin(TAU * k / seg)) for k in range(seg)])
    for i in range(n if close else n - 1):
        A, B = rings[i], rings[(i + 1) % n]
        for k in range(seg):
            a, b, c, d = A[k], A[(k + 1) % seg], B[(k + 1) % seg], B[k]
            tri(g, a[0], b[0], c[0], (a[1], b[1], c[1])); tri(g, a[0], c[0], d[0], (a[1], c[1], d[1]))
    if not close:
        for ring, s in ((rings[0], -1), (rings[-1], 1)):
            m = sum((q[0] for q in ring), Vector()) / seg
            for k in range(seg):
                a, b = ring[k][0], ring[(k + 1) % seg][0]
                tri(g, m, a, b) if s > 0 else tri(g, m, b, a)


def lathe(g, x, y, z, prof, seg=20):
    """A turned shape: prof = (radius, height) from the bottom up on the outside (and back down on the inside)."""
    m = len(prof)
    def nrm(i, a):
        p, q = prof[max(i - 1, 0)], prof[min(i + 1, m - 1)]
        dr, dz = q[0] - p[0], q[1] - p[1]; L = math.hypot(dr, dz) or 1.0
        return Vector((dz / L * math.cos(a), dz / L * math.sin(a), -dr / L))
    for i in range(m - 1):
        for k in range(seg):
            a0, a1 = TAU * k / seg, TAU * (k + 1) / seg
            P = lambda j, a: (x + prof[j][0] * math.cos(a), y + prof[j][0] * math.sin(a), z + prof[j][1])
            tri(g, P(i, a0), P(i, a1), P(i + 1, a1), (nrm(i, a0), nrm(i, a1), nrm(i + 1, a1)))
            tri(g, P(i, a0), P(i + 1, a1), P(i + 1, a0), (nrm(i, a0), nrm(i + 1, a1), nrm(i + 1, a0)))


def chair(x, y, face, g_seat='o_fabric', zf=None):
    """A task chair: a cast star on twin castors, gas lift, tilt housing with its levers, a padded seat that falls away under the
    knees, a woven back in a bent frame, arms on posts. (Seat top: 0.495 over the floor, as office.nav has it.)"""
    z = F if zf is None else zf
    CHAIRS.append((x, y, z, face))
    P = lambda a, b, c: opt(x, y, face, a, b, z + c)
    for k in range(5):
        a = TAU * k / 5 + 0.3; ca, sa = math.cos(a), math.sin(a)
        tube('o_metal', [P(0.03 * ca, 0.03 * sa, 0.105), P(0.16 * ca, 0.16 * sa, 0.092), P(0.30 * ca, 0.30 * sa, 0.066)], [0.026, 0.021, 0.014], 8)
        cyl('o_black', P(0.30 * ca, 0.30 * sa, 0.045), P(0.30 * ca, 0.30 * sa, 0.075), 0.010, 6)
        turn = a + 0.9 * k
        for s in (-1, 1):
            ox, oy = 0.30 * ca + s * 0.013 * math.cos(turn), 0.30 * sa + s * 0.013 * math.sin(turn)
            cyl('o_black', P(ox - 0.008 * math.cos(turn), oy - 0.008 * math.sin(turn), 0.027), P(ox + 0.008 * math.cos(turn), oy + 0.008 * math.sin(turn), 0.027), 0.027, 7)
    cx, cy, cz = P(0, 0, 0)
    lathe('o_black', cx, cy, cz, [(0.0, 0.07), (0.042, 0.07), (0.045, 0.12), (0.031, 0.14), (0.029, 0.26), (0.0, 0.265)], 14)
    cyl('o_metal', P(0, 0, 0.26), P(0, 0, 0.40), 0.015, 10, False)
    lump('o_black', P(0, -0.02, 0.405), (0.095, 0.125, 0.025), 0.018, face)
    tube('o_black', [P(0.09, 0.03, 0.40), P(0.20, 0.03, 0.395), P(0.235, 0.035, 0.392)], [0.005, 0.005, 0.010], 6)
    # the seat: a shell and its pad, the front edge rolled down
    roll = lambda p: (p[0], p[1], p[2] - 0.55 * max(0.0, p[1] - 0.10) ** 1.6 - 0.10 * abs(p[0]) ** 2)
    lump('o_black', P(0, 0.01, 0.438), (0.235, 0.225, 0.011), 0.010, face, seg=2, shape=roll)
    lump(g_seat, P(0, 0.01, 0.468), (0.243, 0.235, 0.025), 0.022, face, (0, 0, 0, 0, 0, 0.007), 2, 4, shape=roll)
    # the back: its line follows the spine (forward at the loins, back at the shoulders)
    line = lambda t: (-0.262 + 0.045 * math.sin(math.pi * min(1.0, t * 1.25)) - 0.075 * t * t, 0.60 + 0.46 * t)
    half = lambda t: 0.218 * (0.86 + 0.20 * math.sin(math.pi * (0.15 + 0.75 * t))) * (1.0 - 0.16 * max(0.0, t - 0.75) * 4)
    nu, nv = 6, 7
    for sgn in (1, -1):
        Q = [[Vector(P(half(j / nv) * (2 * i / nu - 1), line(j / nv)[0] + 0.045 * (2 * i / nu - 1) ** 2 + sgn * 0.004, line(j / nv)[1])) for j in range(nv + 1)] for i in range(nu + 1)]
        def nn(i, j):
            i0, i1, j0, j1 = max(i - 1, 0), min(i + 1, nu), max(j - 1, 0), min(j + 1, nv)
            return ((Q[i1][j] - Q[i0][j]).cross(Q[i][j1] - Q[i][j0]) * -sgn).normalized()
        for i in range(nu):
            for j in range(nv):
                q = [(i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)]
                if sgn < 0: q.reverse()
                V, M = [Q[a][b] for a, b in q], [nn(a, b) for a, b in q]
                tri(g_seat, V[0], V[1], V[2], M[:3]); tri(g_seat, V[0], V[2], V[3], (M[0], M[2], M[3]))
    rim = [P(s * half(t), line(t)[0] + 0.045, line(t)[1]) for s, ts in ((-1, [k / 7 for k in range(8)]), (1, [1 - k / 7 for k in range(8)])) for t in ts]
    top = [P(half(1) * (2 * i / 5 - 1), line(1)[0] + 0.045 * (2 * i / 5 - 1) ** 2, line(1)[1] + 0.006) for i in range(1, 5)]
    bot = [P(half(0) * (1 - 2 * i / 5), line(0)[0] + 0.045 * (2 * i / 5 - 1) ** 2, line(0)[1] - 0.006) for i in range(1, 5)]
    tube('o_black', rim[:8] + top + rim[8:] + bot, 0.0105, 5, True)
    tube('o_black', [P(0, -0.10, 0.41), P(0, -0.25, 0.42), P(0, -0.305, 0.50), P(0, line(0.12)[0] - 0.012, 0.65), P(0, line(0.55)[0] - 0.016, 0.85)], [0.020, 0.022, 0.021, 0.016, 0.010], 8)
    for s in (-1.0, 1.0):
        tube('o_black', [P(s * 0.13, -0.02, 0.425), P(s * 0.245, -0.02, 0.43), P(s * 0.272, -0.02, 0.47), P(s * 0.272, -0.02, 0.655)], [0.013, 0.014, 0.014, 0.012], 8)
        lump('o_black', P(s * 0.268, 0.0, 0.667), (0.042, 0.125, 0.013), 0.012, face, (0, 0, 0, 0, 0, 0.003), 2)


KEYS = ((15, 0.0), (14, 0.25), (13, 0.5), (12, 0.75))


def keyboard(x, y, face, z):
    lump('o_black', opt(x, y, face, 0.0, 0.305, z + 0.006), (0.215, 0.066, 0.006), 0.005, face, seg=2)
    def key(px, py, w):
        # (a cap: its top and four slanted sides)
        q = [opt(x, y, face, px + a * w, py + b * 0.0128, z + 0.0115) for a, b in ((-.5, -.5), (.5, -.5), (.5, .5), (-.5, .5))]
        t = [opt(x, y, face, px + a * (w - 0.004), py + b * 0.0095, z + 0.0165) for a, b in ((-.5, -.5), (.5, -.5), (.5, .5), (-.5, .5))]
        quad('o_metal', *t)
        for k in (0, 2): quad('o_metal', q[k], q[(k + 1) % 4], t[(k + 1) % 4], t[k])      # (the two long sides: what is between two keys of a row is not seen)
    # (it lies turned to who sits there: rows run from the far one, +0.24, to the near one, +0.37)
    for r, (n, off) in enumerate(KEYS):
        w = 0.402 / 15.0
        for k in range(n): key(0.201 - (k + 0.5 + off) * w, 0.262 + 0.0195 * r, w - 0.0035)
    for px, w in ((0.16, 0.06), (0.09, 0.03), (0.0, 0.13), (-0.09, 0.03), (-0.16, 0.06)): key(px, 0.340, w)


def monitor(x, y, face, zf=None, extras=True):
    """A thin screen on a bent stand; before it a keyboard, a mouse on its mat, and what its user left there."""
    z = (F + 0.75) if zf is None else zf
    P = lambda a, b, c: opt(x, y, face, a, b, z + c)
    lump('o_metal', P(0, -0.03, 0.005), (0.125, 0.085, 0.005), 0.0048, face, seg=2)                 # foot
    tube('o_metal', [P(0, -0.075, 0.008), P(0, -0.072, 0.16), P(0, -0.055, 0.29), P(0, -0.012, 0.315)], [0.019, 0.017, 0.016, 0.014], 10)
    lump('o_black', P(0, -0.018, 0.315), (0.315, 0.009, 0.187), 0.008, face, seg=2)                # panel
    lump('o_black', P(0, -0.036, 0.305), (0.17, 0.016, 0.10), 0.015, face, (0, 0, 0.004, 0, 0, 0), 2)     # its works behind
    a, b, c, d = P(-0.306, -0.0085, 0.139), P(0.306, -0.0085, 0.139), P(0.306, -0.0085, 0.494), P(-0.306, -0.0085, 0.494)
    screen(b, a, d, c)
    if not extras: return
    KEYBOARDS.append(P(0.0, 0.305, 0.014))
    keyboard(x, y, face, z)
    lump('o_rug', P(0.31, 0.30, 0.0012), (0.085, 0.10, 0.0012), 0.001, face, seg=1)
    lump('o_white', P(0.30, 0.31, 0.017), (0.029, 0.052, 0.015), 0.0145, face, (0, 0, 0, 0, 0, 0.004), 3)
    k = KR.random()
    if k < 0.45:                                     # papers, never quite square on each other, and a pen
        for i in range(3):
            lump('o_white' if i != 1 else 'o_wall', P(-0.36 + KR.uniform(-.015, .015), 0.27 + KR.uniform(-.015, .015), 0.0015 + 0.003 * i), (0.105, 0.148, 0.0014), 0.001, face + KR.uniform(-.2, .2), seg=1)
        tube('o_orange' if KR.random() < .4 else 'o_black', [P(-0.42, 0.22, 0.0135), P(-0.33, 0.31, 0.0135)], 0.004, 6)
    elif k < 0.8:                                    # a notebook with its band, a telephone lying on its back
        f2 = face + KR.uniform(-.35, .35)
        lump('o_orange' if KR.random() < .4 else 'o_fabric', P(-0.35, 0.29, 0.008), (0.074, 0.105, 0.008), 0.004, f2, seg=2)
        lump('o_black', P(-0.35, 0.29, 0.0165), (0.003, 0.106, 0.0008), 0.0006, f2, seg=1)
        lump('o_black', P(-0.25, 0.42, 0.0045), (0.036, 0.075, 0.0042), 0.004, face + 0.3, seg=2)
    if KR.random() < 0.3:                            # a headset hung over the screen's corner
        hx = 0.22 if KR.random() < .5 else -0.22
        tube('o_black', [P(hx, -0.018 + 0.075 * math.sin(t), 0.44 + 0.085 * math.cos(t)) for t in [math.pi * (k / 8 - 0.5) * 1.1 for k in range(9)]], 0.006, 4)
        for s in (-1, 1): lump('o_black', P(hx, -0.018 + s * 0.076, 0.415), (0.028, 0.013, 0.034), 0.012, face, seg=2)


def mug(x, y, z, g='o_white'):
    lathe(g, x, y, z, [(0.0, 0.002), (0.033, 0.0), (0.0385, 0.005), (0.040, 0.05), (0.0405, 0.092), (0.0385, 0.0945), (0.0365, 0.092), (0.036, 0.05), (0.035, 0.012)], 18)
    lathe('o_black', x, y, z, [(0.0362, 0.074), (0.0, 0.0742)], 18)
    a = KR.uniform(0, TAU)
    tube(g, [(x + (0.038 + 0.026 * math.sin(math.pi * k / 7)) * math.cos(a), y + (0.038 + 0.026 * math.sin(math.pi * k / 7)) * math.sin(a), z + 0.020 + 0.054 * k / 7) for k in range(8)], 0.0055, 7)


def laptop(x, y, face, z):
    lump('o_metal', opt(x, y, face, 0, 0, z + 0.008), (0.160, 0.112, 0.0075), 0.006, face, seg=2)
    lump('o_black', opt(x, y, face, 0, -0.022, z + 0.0157), (0.142, 0.048, 0.0006), 0.0005, face, seg=1)
    lump('o_black', opt(x, y, face, 0, 0.066, z + 0.0157), (0.050, 0.032, 0.0005), 0.0004, face, seg=1)
    for r in range(5):
        for k in range(12):
            lump('o_metal', opt(x, y, face, -0.126 + 0.0229 * k, -0.060 + 0.0185 * r, z + 0.0175), (0.0098, 0.0078, 0.0012), 0.0011, face, seg=1, faces='xXyYZ')
    tilt = math.atan2(0.06, 0.208)
    lump('o_metal', opt(x, y, face, 0, -0.1435, z + 0.119), (0.160, 0.0045, 0.108), 0.004, face, seg=2, tilt=-tilt)
    e, f2, g2, h = opt(x, y, face, -0.150, -0.1115, z + 0.026), opt(x, y, face, 0.150, -0.1115, z + 0.026), opt(x, y, face, 0.150, -0.1665, z + 0.216), opt(x, y, face, -0.150, -0.1665, z + 0.216)
    screen(e, f2, g2, h)


def bench_desk(xa, xb, y, seats):
    """The long shared desk: an oak top with rounded edges on welded trestles, a cable tray under it, a felt screen along its middle,
    drawers on castors between the seats."""
    rbox(WOOD, (xa, y - 0.8, F + 0.712), (xb, y + 0.8, F + 0.75), 0.012, seg=2)
    # (the tray: a folded sheet, the cables lying in it)
    for dy0, dy1, z0, z1 in ((-0.14, 0.14, 0.545, 0.552), (-0.14, -0.133, 0.545, 0.64), (0.133, 0.14, 0.545, 0.64)): box(STEEL, (xa + 0.35, y + dy0, F + z0), (xb - 0.35, y + dy1, F + z1))
    for k in range(4):
        tube('o_black', [(xa + 0.5 + (xb - xa - 1.0) * t / 24, y - 0.09 + 0.055 * k + 0.018 * math.sin(t * 1.3 + k * 2.1), F + 0.560 + 0.006 * (k % 2)) for t in range(25)], 0.006, 4)
    rbox('o_black', (xa + 0.3, y - 0.05, F + 0.749), (xb - 0.3, y + 0.05, F + 0.772), 0.008)
    rbox('o_fabric', (xa + 0.45, y - 0.014, F + 0.772), (xb - 0.45, y + 0.014, F + 1.02), 0.012, seg=2)
    for x in (xa + 0.16, (xa + xb) * 0.5, xb - 0.16):
        tube(STEEL, [(x, y - 0.70, F + 0.03), (x, y - 0.64, F + 0.70)], 0.022, 10); tube(STEEL, [(x, y + 0.70, F + 0.03), (x, y + 0.64, F + 0.70)], 0.022, 10)
        rbox(STEEL, (x - 0.022, y - 0.72, F + 0.672), (x + 0.022, y + 0.72, F + 0.712), 0.006)
        tube(STEEL, [(x, y - 0.69, F + 0.16), (x, y + 0.69, F + 0.16)], 0.014, 8)
        for s in (-1, 1): cyl('o_black', (x, y + s * 0.70, F), (x, y + s * 0.70, F + 0.03), 0.028, 12)
    collide((xa, y - 0.8, F), (xb, y + 0.8, F + 0.78))
    pitch = (xb - xa) / seats
    for i in range(1, seats):
        if i == seats // 2: continue
        x, s = xa + pitch * i, 1 if i % 2 else -1
        yc = y + s * 0.44
        rbox('o_white', (x - 0.20, yc - 0.27, F + 0.07), (x + 0.20, yc + 0.27, F + 0.60), 0.010)
        for q, (za, zb) in enumerate(((0.085, 0.33), (0.337, 0.455), (0.462, 0.58))):
            rbox('o_white', (x - 0.19, yc + s * 0.262, F + za), (x + 0.19, yc + s * 0.282, F + zb), 0.005)
            tube('o_metal', [(x - 0.06, yc + s * 0.282, F + zb - 0.035), (x - 0.055, yc + s * 0.302, F + zb - 0.035), (x + 0.055, yc + s * 0.302, F + zb - 0.035), (x + 0.06, yc + s * 0.282, F + zb - 0.035)], 0.004, 6)
        for a in (-0.16, 0.16):
            for b in (-0.22, 0.22): cyl('o_black', (x + a - 0.012, yc + b, F + 0.035), (x + a + 0.012, yc + b, F + 0.035), 0.035, 12)
    for i in range(seats):
        x = xa + (xb - xa) * (i + 0.5) / seats
        monitor(x, y - 0.26, math.pi); monitor(x, y + 0.26, 0.0)
        if RNG.random() < 0.55: mug(x + 0.42, y - 0.5 - 0.1 * RNG.random(), F + 0.75, 'o_orange' if RNG.random() < 0.3 else 'o_white')
        if RNG.random() < 0.55: mug(x - 0.42, y + 0.5 + 0.1 * RNG.random(), F + 0.75)
        chair(x + RNG.uniform(-0.12, 0.12), y - 1.12 - 0.4 * RNG.uniform(0.0, 0.25), RNG.uniform(-0.35, 0.35), 'o_orange' if i % 4 == 1 else 'o_fabric')
        chair(x + RNG.uniform(-0.12, 0.12), y + 1.12 + 0.4 * RNG.uniform(0.0, 0.25), math.pi + RNG.uniform(-0.35, 0.35), 'o_orange' if i % 4 == 2 else 'o_fabric')


def sofa(xa, xb, ya, yb, back, zf=None, seat=0.44, loose=True):
    """A sofa (or, short, an armchair): an oak plinth on turned legs, crowned seat cushions with a seam, soft back cushions leaning on
    a padded frame, rolled arms, a throw cushion with its corners pulled out."""
    z = F if zf is None else zf
    turn = {'N': 0.0, 'S': math.pi, 'E': -math.pi / 2, 'W': math.pi / 2}[back]      # (built with its back to +Y)
    along_x = back in ('N', 'S')
    cx, cy = (xa + xb) / 2, (ya + yb) / 2
    L, D = ((xb - xa), (yb - ya)) if along_x else ((yb - ya), (xb - xa))
    P = lambda a, b, c: opt(cx, cy, turn, a, b, z + c)
    H = seat - 0.44
    arm = 0.15 if L > 1.0 else 0.11
    lump(WOOD, P(0, 0, 0.145), (L / 2 - 0.03, D / 2 - 0.03, 0.025), 0.012, turn, seg=2)
    for a in (-L / 2 + 0.10, L / 2 - 0.10):
        for b in (-D / 2 + 0.10, D / 2 - 0.10): tube(WOOD, [P(a * 1.03, b * 1.04, 0.0), P(a, b, 0.125)], [0.013, 0.022], 10)
    lump('o_fabric', P(0, 0, 0.215 + H * .5), (L / 2 - 0.02, D / 2 - 0.02, 0.05), 0.03, turn)
    lump('o_fabric', P(0, D / 2 - 0.075, 0.46 + H), (L / 2 - 0.01, 0.065, 0.27), 0.05, turn, seg=4, tilt=0.07)
    for s in (-1, 1): lump('o_fabric', P(s * (L / 2 - arm / 2), -0.01, 0.40 + H), (arm / 2, D / 2 - 0.01, 0.21), min(0.06, arm * 0.46), turn, (0, 0, 0, 0, 0, 0.008), 4)
    n = max(1, int(round((L - 2 * arm) / 0.78)))
    w = (L - 2 * arm) / n
    for i in range(n):
        a = -L / 2 + arm + w * (i + 0.5)
        lump('o_fabric', P(a, -0.09, 0.345 + H), (w / 2 - 0.006, D / 2 - 0.10, 0.082), 0.035, turn, (0.004, 0.004, 0.012, 0, 0, 0.016), 4, 6)
        tube('o_fabric', [P(a + sx * (w / 2 - 0.012), -0.09 + sy * (D / 2 - 0.106), 0.350 + H) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], 0.0045, 6, True)
        lump('o_fabric', P(a + KR.uniform(-.008, .008), D / 2 - 0.215, 0.60 + H), (w / 2 - 0.012, 0.075, 0.185), 0.05, turn + KR.uniform(-.02, .02), (0.006, 0.006, 0.035, 0.0, 0, 0.012), 4, 6, tilt=0.20)
    if loose:
        def corners(p):
            k = 1.0 + 0.10 * (abs(p[0]) * abs(p[2]) / (0.19 * 0.19)) ** 2
            return (p[0] * k, p[1] * (1.0 - 0.55 * max(abs(p[0]), abs(p[2])) / 0.2), p[2] * k)
        lump('o_orange', P(-L / 2 + arm + 0.20, D / 2 - 0.36, 0.615 + H), (0.19, 0.062, 0.19), 0.03, turn + 0.25, (0, 0, 0.03, 0.03, 0, 0), 3, 8, tilt=0.35, shape=corners)
    collide((xa, ya, z), (xb, yb, z + 0.86))


def bar_stool(x, y, z):
    lathe('o_metal', x, y, z, [(0.0, 0.0), (0.205, 0.0), (0.21, 0.006), (0.19, 0.014), (0.06, 0.026), (0.028, 0.05), (0.024, 0.10), (0.024, 0.66), (0.09, 0.675), (0.0, 0.676)], 28)
    tube('o_metal', [(x + 0.155 * math.cos(TAU * k / 24), y + 0.155 * math.sin(TAU * k / 24), z + 0.28) for k in range(24)], 0.010, 8, True)
    for k in range(3): tube('o_metal', [(x, y, z + 0.28), (x + 0.155 * math.cos(TAU * k / 3), y + 0.155 * math.sin(TAU * k / 3), z + 0.28)], 0.008, 6)
    lathe('o_orange', x, y, z, [(0.0, 0.672), (0.165, 0.674), (0.188, 0.690), (0.190, 0.712), (0.170, 0.728), (0.08, 0.732), (0.0, 0.730)], 28)
    tube('o_black', [(x + 0.190 * math.cos(TAU * k / 28), y + 0.190 * math.sin(TAU * k / 28), z + 0.700) for k in range(28)], 0.003, 5, True)


def low_table(x0, y0, x1, y1, z):
    """The lounge's table: a rounded oak top on bent steel, magazines and a bowl on it."""
    rbox(WOOD, (x0, y0, z + 0.345), (x1, y1, z + 0.38), 0.014, seg=3)
    for y in (y0 + 0.14, y1 - 0.14):
        tube(STEEL, [(x0 + 0.16, y, z + 0.345), (x0 + 0.10, y, z + 0.03), (x0 + 0.13, y, z + 0.012), (x1 - 0.13, y, z + 0.012), (x1 - 0.10, y, z + 0.03), (x1 - 0.16, y, z + 0.345)], 0.012, 8)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    for i, (g, a) in enumerate((('o_white', 0.3), ('o_fabric', 0.42), ('o_orange', 0.16))):
        lump(g, (cx + 0.02 * i, cy - 0.12, z + 0.3845 + 0.009 * i), (0.105 - 0.004 * i, 0.145 - 0.004 * i, 0.0042), 0.003, a, seg=1)
    lathe('o_white', cx + 0.42, cy + 0.14, z + 0.38, [(0.0, 0.0), (0.05, 0.0), (0.055, 0.006), (0.12, 0.045), (0.145, 0.078), (0.141, 0.080), (0.115, 0.050), (0.05, 0.014), (0.0, 0.012)], 28)
    for k in range(5):
        a = TAU * k / 5; r = 0.055 if k < 4 else 0.0
        ball('o_orange', (cx + 0.42 + r * math.cos(a), cy + 0.14 + r * math.sin(a), z + 0.38 + 0.058 + (0.03 if k == 4 else 0)), 0.036, 1.0, 0.94, 14, 9)


def kitchen_things(y_back):
    """On the kitchen's worktop: a kettle, a coffee machine with its cup, a knife block, a board, jars."""
    z = F + 0.94
    lathe('o_metal', 5.02, y_back - 0.40, z + 0.012, [(0.0, 0.0), (0.082, 0.0), (0.086, 0.01), (0.078, 0.13), (0.062, 0.185), (0.030, 0.20), (0.0, 0.203)], 24)
    ball('o_black', (5.02, y_back - 0.40, z + 0.222), 0.013, 1, 1, 10, 6)
    tube('o_black', [(5.02 + 0.060, y_back - 0.40, z + 0.19), (5.02 + 0.125, y_back - 0.40, z + 0.185), (5.02 + 0.135, y_back - 0.40, z + 0.11), (5.02 + 0.085, y_back - 0.40, z + 0.045)], 0.010, 8)
    tube('o_metal', [(5.02 - 0.072, y_back - 0.40, z + 0.12), (5.02 - 0.125, y_back - 0.40, z + 0.19)], [0.017, 0.010], 8)
    # (the coffee machine beside the sink)
    rbox('o_black', (4.56, y_back - 0.52, z), (4.80, y_back - 0.18, z + 0.03), 0.010); rbox('o_black', (4.56, y_back - 0.32, z + 0.03), (4.80, y_back - 0.18, z + 0.27), 0.012)
    rbox('o_black', (4.56, y_back - 0.52, z + 0.25), (4.80, y_back - 0.18, z + 0.36), 0.018, seg=3); rbox('o_metal', (4.575, y_back - 0.505, z + 0.03), (4.785, y_back - 0.34, z + 0.038), 0.003)
    tube('o_metal', [(4.68, y_back - 0.43, z + 0.25), (4.68, y_back - 0.43, z + 0.205)], [0.030, 0.026], 12); tube('o_black', [(4.68, y_back - 0.45, z + 0.222), (4.68, y_back - 0.60, z + 0.215)], 0.011, 8)
    mug(4.68, y_back - 0.43, z + 0.038)
    lump(WOOD, (3.72, y_back - 0.17, z + 0.17), (0.11, 0.010, 0.17), 0.009, 0.0, seg=2, tilt=0.12)
    for k, (r, h) in enumerate(((0.045, 0.15), (0.045, 0.12), (0.045, 0.09))):
        lathe('o_white', 5.68 - 0.0 * k, y_back - 0.18 - 0.105 * k, z, [(0.0, 0.0), (r, 0.0), (r + 0.002, 0.004), (r + 0.002, h), (r - 0.006, h + 0.006), (0.0, h + 0.006)], 20)
        lathe(WOOD, 5.68, y_back - 0.18 - 0.105 * k, z + h + 0.006, [(r - 0.004, 0.0), (r - 0.002, 0.014), (0.0, 0.017)], 20)

# Floor 33: THE CORNER SALON of apartment 3304 (2026-12-25). The room in the tower's north-east corner, beside the flat: eight
# more bays of real glass that turn from north to east (the open sea), joined to the flat by an opening along the window.
# Executed by tower_inside.py with the tower's geometry helpers.
#   salon_shell()   the walls, floor, ceiling, sill and colliders: in tower.mesh / tower.col (what the glass shows from outside)
#   build_salon()   everything in it: salon.mesh / salon.col, a file of its own (make_tower.py -- --salon-only makes only that)
# Frame as the flat's: P(ax, ay, z) - metres east of the flat's west wall, north of its south wall, over the finished floor.
# The evidence wall's pictures are one sheet: levels/city/places/tower/tex/case.jpg, tools/tower/make_case_tex.py; case_cells.json
# says where each lies on it.
import json
SAL_K0, SAL_K1 = 9, 17                       # the facade's posts it runs from and to (17 = the flat's own post 1)
SAL_AY0 = 0.50                               # its south wall's face
SAL_OPEN = 7.95                              # the opening to the flat: from here to the glass
SAL_T = 0.20                                 # the partition's thickness
SAL_DOOR = 3.00                              # the opening's height


def SP(ax, ay, z=0.0): return (XA0 + ax, 13.8 + ay, FLZ + z)


def sal_edge(z, d):
    """The glass line at world height z, d metres inside it, from the south wall round to the flat: world (x, y)."""
    ring = plan(z, -d)
    pts = [(ring[k][0].x, ring[k][0].y) for k in range(SAL_K0, SAL_K1)] + [(XA1, fy(XA1, z) - d)]
    ys = 13.8 + SAL_AY0
    a, b = pts[0], pts[1]
    t = (ys - a[1]) / (b[1] - a[1])
    return [(a[0] + t * (b[0] - a[0]), ys)] + pts[1:]


def salon_shell():
    x1, ys, ay0 = XA1, 13.8 + SAL_AY0, 13.8
    xw = x1 + SAL_T
    yo = ay0 + SAL_OPEN
    # floor and ceiling: fans from the south-west corner
    for (g, z, up) in (('g_a_floor', FLZ, True), ('g_a_ceil', APT_TOP, False)):
        e = sal_edge(z, 0.0)
        c = (x1, ys, z)
        for a, b in zip(e, e[1:]):
            tri(g, c, (*a, z), (*b, z)) if up else tri(g, c, (*b, z), (*a, z))
    # the south wall; the partition's two faces, its end and the header over the opening
    e0, e1 = sal_edge(FLZ, 0.0)[0], sal_edge(APT_TOP, 0.0)[0]
    quad('g_a_wall', (e0[0], ys, FLZ), (xw, ys, FLZ), (xw, ys, APT_TOP), (e1[0], ys, APT_TOP))
    quad('g_a_wall', (xw, ys, FLZ), (xw, yo, FLZ), (xw, yo, APT_TOP), (xw, ys, APT_TOP))
    zh = FLZ + SAL_DOOR
    yn = fy(x1, zh) - 0.02
    quad('g_a_wall', (xw, yo, zh), (xw, yn, zh), (xw, yn, APT_TOP), (xw, yo, APT_TOP))
    quad('g_a_wall', (x1, yn, zh), (x1, yo, zh), (x1, yo, APT_TOP), (x1, yn, APT_TOP))
    # the opening's lining: dark veneer, a hand's width proud of the plaster, a line of light in its head
    p = 0.035
    box('g_a_veneer', (x1 - p, yo - 0.005, FLZ), (xw + p, yo + 0.05, zh + 0.05))
    box('g_a_veneer', (x1 - p, yo + 0.05, zh), (xw + p, yn, zh + 0.05))
    box('g_h_cove', (x1 + 0.09, yo + 0.12, zh - 0.004), (x1 + 0.11, yn - 0.35, zh))
    box('g_t_brass', (x1 - 0.01, yo + 0.05, FLZ), (xw + 0.01, fy(x1, FLZ) - 0.30, FLZ + 0.0045))
    # the sill round the glass, as the flat's: a lining 30 cm in, a ledge of oak on it, the strip over the ceiling
    zs = Z0 + 0.97
    foot, lip, edge = sal_edge(FLZ, 0.30), sal_edge(zs, 0.30), sal_edge(zs, -0.02)
    t0, t1 = sal_edge(APT_TOP, 0.03), sal_edge(Z0 + FLOOR, 0.03)
    for i in range(len(foot) - 1):
        j = i + 1
        quad2('g_a_wall', (*foot[i], FLZ), (*foot[j], FLZ), (*lip[j], zs), (*lip[i], zs))
        quad2('g_a_wood', (*lip[i], zs), (*lip[j], zs), (*edge[j], zs), (*edge[i], zs))
        quad2('g_t_spandrel', (*t0[i], APT_TOP), (*t0[j], APT_TOP), (*t1[j], Z0 + FLOOR), (*t1[i], Z0 + FLOOR))
    # what one stands on and walks into: strips square to the world
    e = sal_edge(Z0 + 2.0, 0.0)
    def top(x):
        for a, b in zip(e, e[1:]):
            if b[0] <= x <= a[0]: return a[1] + (b[1] - a[1]) * (a[0] - x) / max(a[0] - b[0], 1e-6)
        return ys
    n = 20
    for i in range(n):
        xa, xb = x1 + (e[0][0] - x1) * i / n, x1 + (e[0][0] - x1) * (i + 1) / n
        collide((xa, ys - T_, Z0 - 0.3), (xb, max(top(xa), top(xb)) + 0.05, FLZ))
    for a, b in zip(e, e[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1]); m = max(int(L / 0.42), 1)
        for i in range(m):
            t = (i + 0.5) / m
            cx, cy = a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])
            collide((cx - 0.27, cy - 0.27, FLZ), (cx + 0.27, cy + 0.27, APT_TOP))
    collide((x1, ys - T_, FLZ), (e[0][0] + 0.3, ys, APT_TOP))
    collide((x1, ay0 - T_, FLZ), (xw, yo + 0.05, APT_TOP))
    collide((x1, yo, zh), (xw, yn, APT_TOP))
    collide((x1, ys - T_, APT_TOP), (e[0][0] + 0.3, max(q[1] for q in e) + 0.3, APT_TOP + 0.2))
T_ = 0.2


def clip_poly(poly, a, b):
    """The part of a polygon left of the line a -> b (2D)."""
    out = []
    def side(p): return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
    for p, q in zip(poly, poly[1:] + poly[:1]):
        s, t = side(p), side(q)
        if s >= 0: out.append(p)
        if (s > 0) != (t > 0) and abs(s - t) > 1e-12:
            k = s / (s - t); out.append((p[0] + k * (q[0] - p[0]), p[1] + k * (q[1] - p[1])))
    return out


def herringbone(A, P, room, rnd):
    """Oak blocks of 75 x 12.5 cm laid in herringbone, cut at the convex outline `room` (counter-clockwise, the flat's metres),
    3 mm over the shell's floor. One origin for every room: the pattern runs through the opening from the flat to the salon."""
    W_, N_ = 0.125, 6
    c45 = math.sqrt(0.5); ox, oy = 12.0, 5.5; gap = 0.0012 / W_; up = Vector((0, 0, 1))
    bx0, bx1, by0, by1 = min(p[0] for p in room), max(p[0] for p in room), min(p[1] for p in room), max(p[1] for p in room)
    def to_room(u, v): return (ox + (u - v) * c45 * W_, oy + (u + v) * c45 * W_)
    def board(u0, v0, u1, v1, along_u):
        poly = [to_room(u0 + gap, v0 + gap), to_room(u1 - gap, v0 + gap), to_room(u1 - gap, v1 - gap), to_room(u0 + gap, v1 - gap)]
        if max(p[0] for p in poly) < bx0 or min(p[0] for p in poly) > bx1 or max(p[1] for p in poly) < by0 or min(p[1] for p in poly) > by1: return
        for a, b in zip(room, room[1:] + room[:1]):
            poly = clip_poly(poly, a, b)
            if len(poly) < 3: return
        g = rnd.choice(('g_a_plank', 'g_a_plank', 'g_a_plank2', 'g_a_plank3')); s, t = rnd.uniform(0, 7), rnd.uniform(0, 7)
        d = (c45, c45) if along_u else (-c45, c45); L = G.setdefault(A + g, [])
        pts = [(Vector(P(x, y, 0.003)), up, (x * d[0] + y * d[1] + s, -(-x * d[1] + y * d[0]) + t)) for (x, y) in poly]
        for k in range(1, len(pts) - 1): L.extend((pts[0], pts[k], pts[k + 1]))
    span = 168
    for r in range(-span, span):
        for m in range(-span // (2 * N_) - 1, span // (2 * N_) + 2):
            u = r + 2 * N_ * m; v = r - 2 * N_ + 1 + 2 * N_ * m
            if abs(u) <= span: board(u, r, u + N_, r + 1, True)
            if abs(v) <= span: board(r, v, r + 1, v + N_, False)


def build_salon():
    A = 'salon.'
    P = SP
    I = Fr(Matrix.Translation(P(0, 0, 0)))
    with open(os.path.join(HERE, 'case_cells.json'), encoding='utf-8') as f: CELLS = json.load(f)
    lamps = []
    rnd = random.Random(3307)
    walnut, steel, stone, brass, bronze, leather, cream = 'g_s_walnut', 'g_a_steel', 'g_s_trav', 'g_t_brass', 'g_s_bronze', 'g_s_cognac', 'g_a_canvas'
    def rot(a, ax='Z'): return Matrix.Rotation(math.radians(a), 4, ax)
    def fr(ax, ay, z=0.0, yaw=0.0): return Fr(Matrix.Translation(P(ax, ay, z)) @ rot(yaw))
    def rb(g, lo, hi, r=0.004, n=2, F=I): rbx(A + g, F, lo, hi, r, n)
    def bx(g, lo, hi, F=I): bxf(A + g, F, lo, hi)
    def lt(g, prof, c=(0, 0, 0), seg=24, F=I, sy=1.0): lat(A + g, F, prof, seg, c, sy)
    def tb(g, pts, r, seg=8, r1=None, F=I, caps=True, closed=False): tub(A + g, F, pts, r, seg, r1, caps, closed)
    def sb(g, lo, hi, rc=0.05, puff=0.015, lean=(0.0, 0.0), crown=0.0, level=2, F=I): softbox(A + g, F, lo, hi, rc, puff, lean, crown, level)
    def disc(g, x, y, z, r, h, seg=32, F=I): lt(g, [(r, 0.0), (r, 0.0), (r, h - 0.002), (r - 0.002, h), (r - 0.002, h), (0.0, h)], (x, y, z), seg, F)
    def solid(lo, hi): collide(P(*lo), P(*hi))
    def light(p, s, d, inner, outer, *words):
        v = Vector(d).normalized()
        lamps.append('lightin %.3f %.3f %.3f %.2f spot %.3f %.3f %.3f %g %g%s' % (p[0], p[2], -p[1], s, v.x, v.z, -v.y, inner, outer, ''.join(' ' + w for w in words)))
    def decal(cell, F, w, curl=0.0, nx=1, ny=1, g='g_s_case', h=None, mirror=False):
        """A picture of the sheet lying in the frame's x - y plane, its middle at the origin; curl: how far its corners lift."""
        u0, v0, u1, v1, pw, ph = CELLS[cell]
        if mirror: u0, u1 = u1, u0
        h = h or w * ph / pw
        def pt(i, j):
            s, t = i / nx - 0.5, j / ny - 0.5
            return Vector((s * w, t * h, curl * (2 * abs(s)) ** 3 * (2 * abs(t)) ** 2 + 0.35 * curl * (2 * abs(t)) ** 3))
        def nn(i, j):
            if curl == 0.0: return Vector((0, 0, 1))
            a, b = pt(min(i + .1, nx), j) - pt(max(i - .1, 0), j), pt(i, min(j + .1, ny)) - pt(i, max(j - .1, 0))
            return a.cross(b).normalized()
        def uv(i, j): return (u0 + (u1 - u0) * i / nx, v1 + (v0 - v1) * j / ny)
        L = G.setdefault(A + g, [])
        for i in range(nx):
            for j in range(ny):
                for (a, b) in ((i, j), (i + 1, j), (i + 1, j + 1), (i, j), (i + 1, j + 1), (i, j + 1)):
                    L.append((F.p(pt(a, b)), F.n(nn(a, b)), uv(a, b)))
        return h
    MARK = [0, []]
    def mark(name):
        t = sum(len(v) // 3 for v in G.values()); MARK[1].append((name, t - MARK[0])); MARK[0] = t

    # ------------------------------------------------------------------ THE FLOOR: oak laid in herringbone, cut at the walls and the sill
    edge = [(x - XA0, y - 13.8) for (x, y) in sal_edge(FLZ, 0.28)]
    room = [(XA1 - XA0 + SAL_T, SAL_AY0)] + edge[:-1] + [(XA1 - XA0 + SAL_T, edge[-1][1])]
    herringbone(A, P, room, rnd)
    mark('floor')

    # ------------------------------------------------------------------ THE LIBRARY: the whole west wall (the back of the flat's bed wall)
    WX = XA1 - XA0 + SAL_T
    LF = Fr(Matrix.Translation(P(WX, 7.86, 0.0)) @ rot(-90))             # x along the wall to the south, y into the room
    LW, BAYS, BW = 7.30, 7, 7.30 / 7
    bx(steel, (0.02, 0.0, 0.0), (LW - 0.02, 0.40, 0.08), LF)              # the plinth
    rb(stone, (0.0, 0.0, 0.80), (LW, 0.47, 0.835), 0.004, 2, LF)          # the counter
    bx(walnut, (0.0, 0.0, 0.08), (LW, 0.44, 0.80), LF)
    for i in range(BAYS):                                                 # its doors, with a finger's gap and a slim pull
        rb(walnut, (i * BW + 0.004, 0.44, 0.085), ((i + 1) * BW - 0.004, 0.458, 0.795), 0.002, 1, LF)
        rb(brass, ((i + 0.5) * BW - 0.09, 0.458, 0.74), ((i + 0.5) * BW + 0.09, 0.468, 0.746), 0.002, 1, LF)
    quad2(A + 'g_s_back', *[LF.p(q) for q in ((LW, 0.012, 0.83), (0, 0.012, 0.83), (0, 0.012, 3.32), (LW, 0.012, 3.32))])
    for i in range(BAYS + 1):
        x = min(max(i * BW, 0.018), LW - 0.018)
        rb(walnut, (x - 0.018, 0.0, 0.835), (x + 0.018, 0.34, 3.32), 0.003, 1, LF)
    rb(walnut, (0.0, 0.0, 3.32), (LW, 0.37, 3.575), 0.003, 1, LF)          # the crown, up to the ceiling
    levels = [0.835, 1.24, 1.63, 2.02, 2.41, 2.80, 3.32]
    NICHE = (2, 3, 4)                                                    # these bays are open from the counter to 2.02: the music
    COVERS = ('g_a_art1', 'g_a_art2', 'g_glaze', 'g_a_throw', 'g_a_rug2', 'g_s_oxblood', 'g_s_kraft', 'g_a_head', 'g_s_navy', 'g_a_planter', 'g_s_oxblood', 'g_s_navy', 'g_a_linen', 'g_s_olive', 'g_a_planter', 'g_s_kraft')
    def lit(x0, x1, z):                                                  # the line of light under a shelf, at its back
        bx('g_h_cove', (x0 + 0.03, 0.02, z - 0.008), (x1 - 0.03, 0.032, z), LF)
    for i in range(BAYS):
        x0, x1 = i * BW + 0.018, (i + 1) * BW - 0.018
        for k, z in enumerate(levels[1:-1]):
            if i in NICHE and z < 2.0: continue
            rb(walnut, (x0, 0.012, z - 0.026), (x1, 0.33, z), 0.002, 1, LF); lit(x0, x1, z - 0.026)
        lit(x0, x1, 3.32)
        for k in range(6):
            z, top = levels[k], levels[k + 1] - 0.03
            if i in NICHE and z < 2.0: continue
            what = rnd.random()
            x = x0 + 0.012
            stop = x1 - 0.02 if what < 0.45 else x0 + (x1 - x0) * rnd.uniform(0.45, 0.72)
            hue = rnd.choice(COVERS); run = 0
            while x < stop - 0.02:
                t = rnd.uniform(0.018, 0.050); h = min(rnd.uniform(0.20, 0.31), top - z - 0.02); d = rnd.uniform(0.16, 0.23)
                if run <= 0: hue = rnd.choice(COVERS); run = rnd.choice((1, 1, 2, 3, 5)); hr = h
                run -= 1
                if x + t > stop: break
                yb = 0.30 - rnd.uniform(0.0, 0.02)
                rbx(A + hue, LF, (x, yb - d, z), (x + t - 0.001, yb, z + h), 0.004, 1)
                for (za, zb) in ((0.12, 0.128), (0.80, 0.808)) if rnd.random() < 0.55 else ():
                    bx(brass, (x + 0.001, yb - 0.004, z + h * za), (x + t - 0.002, yb + 0.0006, z + h * zb), LF)
                x += t
            if stop < x1 - 0.1:                                          # the rest of the shelf: a thing or two
                xm = 0.5 * (x + x1); pick = rnd.randrange(6)
                if pick == 0:
                    lt(rnd.choice(('g_a_pot', 'g_glaze', 'g_a_planter')), [(0.04, 0.0), (0.045, 0.004), (0.075, 0.09), (0.066, 0.15), (0.03, 0.21), (0.036, 0.235), (0.036, 0.235), (0.028, 0.235), (0.024, 0.20)], (xm, 0.19, z), 22, LF)
                elif pick == 1:                                          # a stack lying down, a stone on it
                    for q in range(3): rbx(A + rnd.choice(COVERS), LF, (xm - 0.13 + 0.01 * q, 0.10, z + 0.034 * q), (xm + 0.12, 0.29, z + 0.034 * q + 0.032), 0.004, 1)
                    lt(stone, [(0.0, 0.0), (0.05, 0.004), (0.062, 0.03), (0.045, 0.058), (0.0, 0.066)], (xm, 0.19, z + 0.102), 18, LF, 0.8)
                elif pick == 2:                                          # a globe on a brass foot
                    lt(brass, [(0.055, 0.0), (0.057, 0.008), (0.012, 0.018), (0.008, 0.05)], (xm, 0.19, z), 20, LF)
                    ball(A + 'g_s_navy', LF.p((xm, 0.19, z + 0.145)), 0.092, seg=24, rings=14)
                    tb(brass, [(xm + 0.104 * math.cos(t), 0.19, z + 0.145 + 0.104 * math.sin(t)) for t in (math.radians(-80 + 16 * q) for q in range(11))], 0.0035, 6, F=LF)
                elif pick == 3:                                          # a small framed picture
                    F = Fr(LF.M @ Matrix.Translation((xm, 0.13, z)) @ rot(90 - 9, 'X') @ rot(0))
                    w_ = min(0.24, x1 - x - 0.05)
                    F = Fr(LF.M @ Matrix.Translation((xm, 0.16, z + 0.10)) @ rot(180) @ rot(81, 'X'))
                    rbx(A + 'g_black', F, (-w_ / 2 - 0.012, -0.088, -0.016), (w_ / 2 + 0.012, 0.088, -0.001), 0.003, 1)
                    decal(rnd.choice(('sea', 'castle', 'harbour', 'cabin')), F, w_ - 0.01, h=0.15)
                elif pick == 4:                                          # a bronze: two leaning rings
                    for (a_, r_) in ((0.3, 0.085), (1.2, 0.062)):
                        tb(bronze, [(xm + r_ * math.cos(t) * math.cos(a_), 0.19 + r_ * math.cos(t) * math.sin(a_) * 0.8, z + 0.022 + 0.09 + r_ * math.sin(t)) for t in (TAU * q / 28 for q in range(28))], 0.009, 8, F=LF, closed=True)
                    rb('g_a_stone', (xm - 0.06, 0.14, z), (xm + 0.06, 0.24, z + 0.022), 0.002, 1, LF)
                else:
                    rb('g_s_box', (xm - 0.13, 0.05, z), (xm + 0.13, 0.30, z + 0.16), 0.006, 2, LF); bx(brass, (xm - 0.03, 0.30, z + 0.09), (xm + 0.03, 0.303, z + 0.115), LF)
    # the music: a turntable, an amplifier with its valves alight, two loudspeakers, records under and beside
    n0, n1 = 2 * BW, 5 * BW; nm = 0.5 * (n0 + n1); zc = 0.835
    lit(n0 + 0.02, n1 - 0.02, 1.994)
    rb(walnut, (nm - 0.98, 0.06, zc + 0.012), (nm - 0.50, 0.42, zc + 0.085), 0.006, 2, LF)
    for (dx, dy) in ((-0.94, 0.10), (-0.54, 0.10), (-0.94, 0.38), (-0.54, 0.38)): disc(steel, nm + dx, dy, zc, 0.022, 0.013, 16, LF)
    disc('g_metal', nm - 0.77, 0.24, zc + 0.085, 0.158, 0.018, 48, LF); disc('g_black', nm - 0.77, 0.24, zc + 0.103, 0.150, 0.004, 48, LF)
    for q in range(5): lt('g_a_planter', [(0.066 + q * 0.018, 0.0), (0.067 + q * 0.018, 0.0008), (0.068 + q * 0.018, 0.0)], (nm - 0.77, 0.24, zc + 0.107), 48, LF)
    disc('g_a_art1', nm - 0.77, 0.24, zc + 0.107, 0.05, 0.001, 32, LF); disc('g_metal', nm - 0.77, 0.24, zc + 0.107, 0.004, 0.012, 10, LF)
    disc('g_metal', nm - 0.56, 0.12, zc + 0.085, 0.026, 0.045, 20, LF)
    tb('g_metal', [(nm - 0.56, 0.09, zc + 0.125), (nm - 0.56, 0.20, zc + 0.127), (nm - 0.575, 0.30, zc + 0.122), (nm - 0.64, 0.345, zc + 0.116)], 0.0045, 8, F=LF)
    rb('g_black', (nm - 0.665, 0.33, zc + 0.108), (nm - 0.635, 0.36, zc + 0.12), 0.002, 1, LF)
    rb('g_a_steel', (nm - 0.24, 0.08, zc + 0.014), (nm + 0.24, 0.42, zc + 0.10), 0.006, 2, LF)
    rb(walnut, (nm - 0.255, 0.07, zc + 0.012), (nm - 0.24, 0.425, zc + 0.105), 0.003, 1, LF); rb(walnut, (nm + 0.24, 0.07, zc + 0.012), (nm + 0.255, 0.425, zc + 0.105), 0.003, 1, LF)
    for (dx, r_) in ((-0.17, 0.018), (-0.10, 0.018), (0.15, 0.030)):
        F = Fr(LF.M @ Matrix.Translation((nm + dx, 0.42, zc + 0.057)) @ rot(-90, 'X')); lat(A + brass, F, [(r_, 0.0), (r_, 0.018), (r_ - 0.002, 0.02), (0.0, 0.02)], 24)
    bx('g_s_dial', (nm - 0.05, 0.4195, zc + 0.036), (nm + 0.09, 0.4212, zc + 0.078), LF)
    for q in range(4):
        x = nm - 0.15 + 0.10 * q
        lt('g_metal', [(0.021, 0.0), (0.021, 0.016), (0.016, 0.018)], (x, 0.21, zc + 0.10), 16, LF)
        lt('g_s_valve', [(0.015, 0.018), (0.019, 0.045), (0.019, 0.075), (0.008, 0.092), (0.0, 0.095)], (x, 0.21, zc + 0.10), 16, LF)
    for s in (-1, 1):                                                    # the loudspeakers
        cx = nm + s * 1.27
        rb(walnut, (cx - 0.13, 0.05, zc + 0.01), (cx + 0.13, 0.40, zc + 0.46), 0.006, 2, LF)
        rb('g_black', (cx - 0.118, 0.40, zc + 0.022), (cx + 0.118, 0.408, zc + 0.448), 0.004, 1, LF)
        for (dz, r_) in ((0.15, 0.092), (0.345, 0.032)):
            F = Fr(LF.M @ Matrix.Translation((cx, 0.408, zc + dz)) @ rot(-90, 'X'))
            lat(A + 'g_a_steel', F, [(r_ + 0.012, 0.0), (r_ + 0.010, 0.005), (r_, 0.006), (r_ * 0.9, 0.001), (r_ * 0.35, -0.006 + 0.001), (0.0, 0.006)], 36)
            lat(A + brass, F, [(r_ + 0.016, 0.0), (r_ + 0.015, 0.003), (r_ + 0.012, 0.003)], 36)
    for q in range(34):
        x = nm + 0.40 + q * 0.0115
        bx(rnd.choice(COVERS), (x, 0.09, zc), (x + 0.0085, 0.40, zc + 0.315 - rnd.random() * 0.004), LF)
    F = Fr(LF.M @ Matrix.Translation((nm + 0.0, 0.035, 1.53)) @ rot(180) @ rot(90, 'X'))
    rbx(A + 'g_black', F, (-0.86, -0.355, -0.02), (0.86, 0.355, -0.003), 0.004, 1); decal('volcano', F, 1.68, h=0.67)
    # the ladder on its rail
    tb(brass, [(0.05, 0.40, 2.74), (LW - 0.05, 0.40, 2.74)], 0.011, 10, F=LF)
    for i in range(BAYS + 1): tb(brass, [(min(max(i * BW, 0.05), LW - 0.05), 0.34, 2.74), (min(max(i * BW, 0.05), LW - 0.05), 0.40, 2.74)], 0.008, 8, F=LF)
    lx, foot_y = 5.95, 1.02
    def rail(t): return (foot_y + (0.43 - foot_y) * t, 0.03 + (2.80 - 0.03) * t)
    for s in (-0.21, 0.21):
        a, b = rail(0.0), rail(1.0)
        tb(walnut, [(lx + s, a[0], a[1]), (lx + s, b[0], b[1])], 0.019, 10, F=LF); disc(steel, lx + s, a[0], 0.0, 0.026, 0.035, 14, LF)
        tb(brass, [(lx + s, b[0], b[1] - 0.02), (lx + s, 0.40, 2.765)], 0.010, 8, F=LF)
    for q in range(8):
        y_, z_ = rail(0.10 + q * 0.108); rb(walnut, (lx - 0.20, y_ - 0.035, z_ - 0.011), (lx + 0.20, y_ + 0.035, z_ + 0.011), 0.004, 1, LF)
    solid((WX, 0.5, 0.0), (WX + 0.47, 7.87, 3.4)); solid((WX + 0.45, 1.68, 0.0), (WX + 1.05, 2.14, 1.6))
    for y in (1.7, 4.2, 6.7): light(P(WX + 1.25, y, 3.45), 0.34, (-0.62, 0, -1), 34, 62, 'night', 'wash')
    mark('library')

    # ------------------------------------------------------------------ THE EVIDENCE WALL (south wall): cork in a steel frame, the case on it
    CX, BW2, BZ0, BZ1 = 17.70, 6.00, 0.98, 2.98
    V = Fr(Matrix.Translation(P(CX, SAL_AY0, 0.0)) @ rot(180))            # x to the right as one looks at the wall, -y into the room
    VM = V.M
    rb(steel, (-BW2 / 2 - 0.05, -0.035, BZ0 - 0.05), (BW2 / 2 + 0.05, 0.0, BZ1 + 0.05), 0.004, 1, V)
    for k in range(3):
        F = Fr(VM @ Matrix.Translation((-2.0 + 2.0 * k, -0.0365, 0.5 * (BZ0 + BZ1))) @ rot(90, 'X')); decal('cork', F, 1.994, h=2.0, mirror=k == 1)
    for (a, b, c, d) in ((-BW2 / 2 - 0.05, BZ0 - 0.05, BW2 / 2 + 0.05, BZ0), (-BW2 / 2 - 0.05, BZ1, BW2 / 2 + 0.05, BZ1 + 0.05), (-BW2 / 2 - 0.05, BZ0, -BW2 / 2, BZ1), (BW2 / 2, BZ0, BW2 / 2 + 0.05, BZ1)):
        rb(steel, (a, -0.058, b), (c, -0.034, d), 0.003, 1, V)
    PINS = {}
    def pin(x, z, g='g_s_pin', y=0.040):
        F = Fr(VM @ Matrix.Translation((x, -y, z)) @ rot(90, 'X'))
        lat(A + g, F, [(0.0055, 0.0), (0.0048, 0.006), (0.0038, 0.012), (0.0068, 0.017), (0.0064, 0.021), (0.0, 0.0225)], 10)
    def pic(cell, x, z, w, turn=0.0, layer=0, curl=0.012, tape=False, name=None, two=False):
        lift = 0.0385 + 0.0032 * layer
        F = Fr(VM @ Matrix.Translation((x, -lift, z)) @ rot(90, 'X') @ rot(turn))
        h = decal(cell, F, w, curl, 6, 5)
        t = math.radians(turn)
        def at(u, v): return (x + u * math.cos(t) - v * math.sin(t), z + u * math.sin(t) + v * math.cos(t))
        if tape:
            for s in (-1, 1):
                q = at(s * w * 0.40, h * 0.5); T = Fr(VM @ Matrix.Translation((q[0], -lift - curl * 0.55 - 0.0015, q[1])) @ rot(90, 'X') @ rot(turn + s * 35))
                bxf(A + 'g_s_tape', T, (-0.045, -0.011, 0.0), (0.045, 0.011, 0.0004))
        elif two:
            for s in (-1, 1): q = at(s * w * 0.42, h * 0.44); pin(*q, y=lift + 0.004)
        else:
            q = at(0.0, h * 0.5 - 0.016); pin(*q, y=lift + 0.003)
        if name: PINS[name] = at(0.0, h * 0.5 - 0.016)
        return h
    # the middle: the island, the places marked; round it the people, the night, the papers
    pic('map', 0.0, 1.98, 1.20, 0.0, 0, 0.004, two=True)
    pic('laura', -1.42, 2.42, 0.42, -1.5, 2, name='laura'); pic('tag', -1.02, 2.62, 0.30, 5.0, 3, name='tag')
    pic('report', -2.62, 2.35, 0.50, 1.2, 1, name='report'); pic('orders', -2.10, 2.28, 0.44, -2.4, 2, name='orders')
    pic('night1', -1.55, 1.78, 0.46, 3.0, 1, name='night1'); pic('night2', -1.02, 1.98, 0.36, -4.0, 2, name='night2'); pic('night3', -1.12, 1.52, 0.42, 1.5, 3, name='night3')
    pic('shoes', -2.02, 1.62, 0.40, -3.0, 2, name='shoes'); pic('sketch', -2.60, 1.55, 0.56, 2.0, 1, tape=True, name='sketch')
    pic('news', -2.35, 1.20, 0.50, -1.0, 3, tape=True); pic('note_who', -1.72, 1.22, 0.19, 6.0, 3)
    pic('note_22', -0.74, 2.80, 0.17, -5.0, 3); pic('note_casing', -1.42, 1.20, 0.19, -7.0, 2); pic('receipt', -0.76, 1.30, 0.15, 3.0, 3, name='receipt')
    pic('base', 1.02, 2.62, 0.46, 2.0, 1, name='base'); pic('gate', 1.50, 2.30, 0.42, -3.5, 2, name='gate')
    pic('general', 2.02, 2.62, 0.34, 1.0, 2, name='general'); pic('man1', 2.46, 2.60, 0.32, -2.5, 2, name='man1'); pic('man2', 2.80, 2.42, 0.30, 3.0, 3, name='man2')
    pic('woman1', 2.10, 2.08, 0.32, -2.0, 1, name='woman1'); pic('unknown', 2.58, 1.98, 0.34, 2.0, 2, name='unknown')
    pic('power', 1.02, 1.98, 0.44, -2.0, 1, name='power'); pic('port', 1.52, 1.78, 0.44, 3.0, 2, name='port'); pic('quarry', 1.02, 1.50, 0.42, 2.0, 2, name='quarry')
    pic('phone', 2.12, 1.50, 0.42, 1.0, 1, name='phone'); pic('calendar', 2.68, 1.44, 0.46, -1.5, 1, tape=True)
    pic('note_unit', 1.52, 1.30, 0.19, 5.0, 3); pic('note_lied', 2.34, 2.34, 0.17, -6.0, 4); pic('note_boat', 1.86, 1.18, 0.18, -4.0, 3)
    pic('note_car', 0.44, 1.14, 0.18, 4.0, 2); pic('note_trust', 2.84, 2.12, 0.16, 7.0, 4); pic('photo_strip', 0.05, 1.12, 0.34, -1.0, 1)
    # where the threads end on the map (x, z on the wall; map 1.20 m wide: make_case_tex.py marks the same spots)
    mc = CELLS['_marks']; mw, mh = 1.20, 1.20 * CELLS['map'][5] / CELLS['map'][4]
    for nm_, (mu, mv) in mc.items():
        PINS['m_' + nm_] = (mu * mw - mw / 2, 1.98 + mh / 2 - mv * mh); pin(*PINS['m_' + nm_], y=0.042)
    def thread(a, b, sag=0.012):
        (xa, za), (xb, zb) = PINS[a], PINS[b]
        tb('g_s_thread', [(xa + (xb - xa) * t, -0.0585 - 0.006 * math.sin(math.pi * t), za + (zb - za) * t - sag * math.sin(math.pi * t)) for t in (q / 8 for q in range(9))], 0.0026, 5, F=V)
    for a, b in (('laura', 'm_castle'), ('night1', 'm_castle'), ('night2', 'm_castle'), ('laura', 'tag'), ('laura', 'orders'), ('orders', 'report'), ('night3', 'shoes'), ('shoes', 'sketch'),
                 ('base', 'm_base'), ('gate', 'm_base'), ('base', 'general'), ('general', 'man1'), ('man1', 'man2'), ('general', 'woman1'), ('woman1', 'unknown'), ('power', 'm_power'),
                 ('port', 'm_port'), ('quarry', 'm_quarry'), ('unknown', 'port'), ('unknown', 'phone'), ('receipt', 'm_fuel'), ('m_castle', 'm_base'), ('m_castle', 'm_port')): thread(a, b)
    # its light: a black track under the ceiling with four spots (two throw real light), a warm wash along the cork
    rb(steel, (-2.9, -1.30, 3.535), (2.9, -1.262, 3.575), 0.003, 1, V)
    for x in (-2.25, -0.75, 0.75, 2.25):
        a = Vector((0.0, 0.55, -0.83)).normalized()
        F = Fr(VM @ Matrix.Translation((x, -1.281, 3.44)) @ Vector((0, 0, 1)).rotation_difference(a).to_matrix().to_4x4())
        lat(A + steel, F, [(0.0, -0.09), (0.034, -0.09), (0.036, -0.086), (0.036, 0.07), (0.036, 0.07), (0.030, 0.07), (0.028, 0.045)], 22)
        lat(A + 'g_l_ceil', F, [(0.028, 0.045), (0.0, 0.045)][::-1], 18); lat(A + 'g_l_ceil', F, [(0.028, 0.045), (0.0, 0.046)], 18)
        tb(steel, [(x, -1.281, 3.44), (x, -1.281, 3.54)], 0.008, 8, F=V)
    for x in (-1.5, 1.5): light(V.p((x, -1.42, 3.40)), 0.40, (0.0, -0.62, -0.78), 30, 50); light(V.p((x, -1.43, 3.40)), 0.62, (0.0, -0.62, -0.78), 30, 50, 'night')
    # the sideboard under it: files, boxes, the police radio
    rb(walnut, (-2.9, -0.46, 0.14), (2.9, -0.02, 0.66), 0.004, 2, V); rb(stone, (-2.92, -0.48, 0.66), (2.92, -0.0, 0.685), 0.003, 1, V)
    for k in range(6):
        x = -2.9 + k * 5.8 / 6
        rb(walnut, (x + 0.004, -0.477, 0.146), (x + 5.8 / 6 - 0.004, -0.46, 0.654), 0.002, 1, V); rb(brass, (x + 0.40, -0.486, 0.60), (x + 0.566, -0.477, 0.606), 0.002, 1, V)
    for x in (-2.7, -0.95, 0.95, 2.7):
        for y in (-0.40, -0.08): tb(steel, [(x, y, 0.0), (x, y, 0.14)], 0.012, 8, F=V)
    solid((CX - 2.95, 0.5, 0.0), (CX + 2.95, 0.99, 0.70)); solid((CX - 3.05, 0.5, 0.9), (CX + 3.05, 0.56, 3.03))
    zt = 0.685
    for (x, turn, lab) in ((-2.52, 3, 'label1'), (-2.10, -2, 'label2'), (2.42, -4, 'label3')):
        F = Fr(VM @ Matrix.Translation((x, -0.235, zt)) @ rot(turn))
        rbx(A + 'g_s_kraft', F, (-0.17, -0.20, 0.0), (0.17, 0.20, 0.20), 0.003, 1); rbx(A + 'g_s_kraft', F, (-0.175, -0.205, 0.18), (0.175, 0.205, 0.252), 0.003, 1)
        decal(lab, Fr(F.M @ Matrix.Translation((0, -0.2008, 0.09)) @ rot(90, 'X')), 0.17); tb('g_black', [(-0.035, -0.2015, 0.152), (0.035, -0.2015, 0.152)], 0.011, 8, F=F)
    F = Fr(VM @ Matrix.Translation((-1.42, -0.23, zt)) @ rot(-6))         # a pile of folders
    for q in range(6):
        Q = Fr(F.M @ Matrix.Translation((0.008 * math.sin(q * 2.1), 0.006 * math.cos(q * 1.7), 0.0125 * q)) @ rot(4 * math.sin(q * 3.3)))
        rbx(A + ('g_s_kraft' if q % 3 else 'g_s_navy'), Q, (-0.16, -0.115, 0.0), (0.16, 0.115, 0.0025), 0.001, 1); bxf(A + cream, Q, (-0.15, -0.105, 0.0025), (0.152, 0.108, 0.010)); rbx(A + ('g_s_kraft' if q % 3 else 'g_s_navy'), Q, (-0.16, -0.115, 0.010), (0.16, 0.115, 0.0122), 0.001, 1)
    F = Fr(VM @ Matrix.Translation((1.60, -0.25, zt)) @ rot(4))           # the radio scanner
    rbx(A + 'g_a_steel', F, (-0.17, -0.11, 0.012), (0.17, 0.11, 0.135), 0.006, 2); bxf(A + 'g_s_dial', F, (-0.14, -0.1108, 0.075), (0.02, -0.109, 0.118))
    for (x, z, r_) in ((0.07, 0.095, 0.017), (0.125, 0.095, 0.017), (0.07, 0.045, 0.010), (0.105, 0.045, 0.010), (0.14, 0.045, 0.010)):
        lat(A + 'g_metal', Fr(F.M @ Matrix.Translation((x, -0.11, z)) @ rot(90, 'X')), [(r_, 0.0), (r_, 0.014), (0.0, 0.015)], 18)
    for q in range(7): bxf(A + 'g_black', F, (-0.135 + q * 0.022, -0.1106, 0.030), (-0.123 + q * 0.022, -0.109, 0.062))
    tb('g_metal', [(0.14, 0.08, 0.13), (0.16, 0.10, 0.62)], 0.003, 6, r1=0.0015, F=F)
    F = fr(CX - 0.55, SAL_AY0 + 0.24, zt)                                  # a lamp with a linen shade at the middle
    lt(brass, [(0.085, 0.0), (0.087, 0.012), (0.03, 0.022), (0.012, 0.05), (0.010, 0.30), (0.0, 0.31)], F=F, seg=28)
    lt('g_a_shade', [(0.17, 0.20), (0.125, 0.42), (0.125, 0.42), (0.122, 0.42), (0.166, 0.20)], F=F, seg=36)
    light(P(CX - 0.55, SAL_AY0 + 0.24, zt + 0.30), 0.20, (0, 0.2, -1), 50, 80, 'night', 'wash')
    mark('evidence wall')

    # ------------------------------------------------------------------ THE WORKING TABLE before it
    TX_, TY_ = CX, 2.80
    F = fr(TX_, TY_)
    rb(walnut, (-1.35, -0.55, 0.715), (1.35, 0.55, 0.755), 0.012, 3, F)
    for s in (-1, 1):
        x = s * 1.02
        tb(steel, [(x, -0.44, 0.012), (x, -0.44, 0.70), (x, 0.44, 0.70), (x, 0.44, 0.012)], 0.016, 8, F=F, closed=True)
    tb(steel, [(-1.02, 0.0, 0.70), (1.02, 0.0, 0.70)], 0.016, 8, F=F)
    solid((TX_ - 1.35, TY_ - 0.55, 0.0), (TX_ + 1.35, TY_ + 0.55, 0.75))
    zt = 0.755
    N = Fr(F.M @ rot(180) @ Matrix.Translation((0, 0, zt)))               # (as read from the chair on the north side)
    def flat(cell, x, y, w, turn, layer=0, curl=0.004): return decal(cell, Fr(N.M @ Matrix.Translation((x, y, 0.0008 + 0.0011 * layer)) @ rot(turn)), w, curl, 4, 3)
    flat('sketch', -0.05, 0.02, 0.62, 3, 0); flat('night1', -0.62, 0.12, 0.20, -12, 1); flat('night3', -0.50, -0.10, 0.20, 9, 2); flat('shoes', -0.72, -0.14, 0.19, -4, 3)
    flat('orders', 0.62, 0.05, 0.215, -6, 1); flat('phone', 0.50, 0.12, 0.215, 8, 0); flat('note_who', 0.30, -0.30, 0.08, -8, 3); flat('unknown', -0.95, 0.10, 0.17, 14, 2); flat('general', -0.98, -0.18, 0.15, -9, 1)
    Q = Fr(N.M @ Matrix.Translation((0.92, -0.10, 0.0)) @ rot(-9))         # an open folder
    rbx(A + 'g_s_kraft', Q, (-0.24, -0.16, 0.0), (0.0, 0.16, 0.003), 0.001, 1); rbx(A + 'g_s_kraft', Q, (0.0, -0.16, 0.0), (0.24, 0.16, 0.003), 0.001, 1)
    decal('report', Fr(Q.M @ Matrix.Translation((0.12, 0.0, 0.0045)) @ rot(1)), 0.21, 0.003, 3, 3); decal('laura', Fr(Q.M @ Matrix.Translation((-0.12, 0.045, 0.0045)) @ rot(-3)), 0.13, 0.003, 3, 3)
    Q = Fr(N.M @ Matrix.Translation((-0.28, -0.24, 0.0)) @ rot(28))        # the magnifier
    tb(brass, [(0.045 * math.cos(TAU * q / 28), 0.045 * math.sin(TAU * q / 28), 0.012) for q in range(28)], 0.0045, 8, F=Q, closed=True)
    tb(brass, [(0.048, 0, 0.012), (0.066, 0, 0.012)], 0.005, 8, F=Q); tb(walnut, [(0.066, 0, 0.012), (0.10, 0, 0.012), (0.155, 0, 0.012)], 0.0085, 10, F=Q)
    Q = Fr(N.M @ Matrix.Translation((1.12, 0.33, 0.0)) @ rot(12))          # a mug
    lat(A + 'g_a_pot', Q, [(0.034, 0.0), (0.036, 0.003), (0.041, 0.045), (0.041, 0.092), (0.041, 0.092), (0.037, 0.092), (0.036, 0.075), (0.0, 0.074)], 24); tub(A + 'g_a_pot', Q, [(0.040 + 0.026 * math.sin(t), 0.0, 0.046 + 0.027 * math.cos(t)) for t in (math.pi * q / 8 for q in range(9))], 0.0048, 6)
    Q = Fr(N.M @ Matrix.Translation((0.12, 0.40, 0.0)) @ rot(-4))          # the tape recorder that plays her last call
    rbx(A + 'g_a_steel', Q, (-0.13, -0.085, 0.0), (0.13, 0.085, 0.048), 0.006, 2); rbx(A + 'g_metal', Q, (-0.118, -0.03, 0.048), (0.118, 0.074, 0.051), 0.002, 1)
    for s in (-0.056, 0.056):
        lat(A + 'g_a_planter', Q, [(0.040, 0.0), (0.040, 0.005), (0.0, 0.0055)], 28, (s, 0.022, 0.051)); lat(A + brass, Q, [(0.012, 0.0), (0.011, 0.004), (0.0, 0.0045)], 14, (s, 0.022, 0.0565))
    for q in range(6): rbx(A + ('g_s_pin' if q == 4 else cream), Q, (-0.108 + q * 0.037, -0.074, 0.048), (-0.079 + q * 0.037, -0.046, 0.056), 0.002, 1)
    for (x, y, a_) in ((0.24, -0.16, 20), (0.36, -0.12, -35)):             # two pens
        Q = Fr(N.M @ Matrix.Translation((x, y, 0.0055)) @ rot(a_)); tub(A + 'g_black', Q, [(0, 0, 0), (0.11, 0, 0)], 0.0045, 8); tub(A + brass, Q, [(0.11, 0, 0), (0.135, 0, 0)], 0.0045, 8, 0.001)
    def anglepoise(F, reach=0.42):                                       # a jointed lamp; its head looks down at (reach, 0)
        lat(A + steel, F, [(0.09, 0.0), (0.092, 0.014), (0.086, 0.022), (0.014, 0.026), (0.012, 0.05)], 30)
        k0, k1, k2 = (0, 0, 0.05), (-0.16, 0, 0.40), (reach - 0.05, 0, 0.62)
        for s in (-0.011, 0.011):
            tub(A + brass, F, [(k0[0], s, k0[2]), (k1[0], s, k1[2])], 0.0042, 8); tub(A + brass, F, [(k1[0], s, k1[2]), (k2[0], s, k2[2])], 0.0042, 8)
        for k in (k1, k2): tub(A + steel, F, [(k[0], -0.02, k[2]), (k[0], 0.02, k[2])], 0.013, 12)
        H = Fr(F.M @ Matrix.Translation((reach, 0, 0.60)) @ rot(-10, 'Y'))
        lat(A + steel, H, [(0.095, -0.10), (0.090, -0.06), (0.055, 0.0), (0.024, 0.03), (0.022, 0.07), (0.0, 0.075)], 32); lat(A + 'g_a_shade', H, [(0.02, 0.0), (0.052, -0.002), (0.087, -0.062), (0.092, -0.10)], 32)
        ball(A + 'g_a_lampw', H.p((0, 0, -0.045)), 0.030, seg=14, rings=8)
        return H.p((0, 0, -0.13))
    p = anglepoise(fr(TX_ + 1.12, TY_ + 0.02, zt, 180), 0.44)
    light(p, 0.55, (-0.12, 0, -1), 32, 54, 'night')
    # his chair: a padded leather shell on a swivel foot, pushed back a little
    def swivel(F, g=leather):
        for q in range(5):
            a = TAU * q / 5 + 0.3; tub(A + 'g_metal', F, [(0.02 * math.cos(a), 0.02 * math.sin(a), 0.10), (0.27 * math.cos(a), 0.27 * math.sin(a), 0.065)], 0.016, 8, 0.011); ball(A + 'g_black', F.p((0.27 * math.cos(a), 0.27 * math.sin(a), 0.030)), 0.030, seg=12, rings=8)
        tub(A + 'g_metal', F, [(0, 0, 0.09), (0, 0, 0.40)], 0.022, 14)
        def S(u, v):                                                      # u across, v from the seat's front over its bend up the back
            k = 1.0 - v; s = 2 * u - 1
            f = 0.25 * k ** 3 + 3 * -0.20 * k * k * v + 3 * -0.32 * k * v * v + -0.34 * v ** 3
            z = 0.455 * k ** 3 + 3 * 0.40 * k * k * v + 3 * 0.42 * k * v * v + 0.92 * v ** 3
            w = 0.255 - 0.035 * v
            return Vector((s * w, -f + -0.10 * s * s * v * (1.2 - v) * 1.0, z + 0.035 * s * s * k))
        shellpad(A + g, F, S, 0.50, 0.95, 0.055, 10, 18, relief=lambda u, v: -0.006 * max(0.0, 1.0 - abs(((v * 7.0) % 1.0) - 0.5) * 14.0 + 6.0 - 6.0) if 0.05 < v < 0.95 else 0.0)
        for s in (-1, 1):
            tub(A + 'g_metal', F, [(s * 0.20, -0.02, 0.41), (s * 0.29, -0.02, 0.45), (s * 0.30, -0.05, 0.62), (s * 0.30, 0.16, 0.655)], 0.011, 8); rbx(A + g, F, (s * 0.30 - 0.026, -0.12, 0.645), (s * 0.30 + 0.026, 0.17, 0.672), 0.012, 2)
    swivel(fr(TX_ + 0.10, TY_ + 0.98, 0.0, 8))
    mark('working table')

    # ------------------------------------------------------------------ THE ROUND: a curved sofa that looks out over the sea, stone tables, a round rug
    SX, SY = 19.75, 7.05
    C = fr(SX, SY)
    lt('g_a_rug', [(2.30, 0.0), (2.305, 0.006), (2.295, 0.014), (2.27, 0.017), (0.0, 0.017)], F=C, seg=96)
    lt('g_a_rug2', [(2.20, 0.0174), (2.17, 0.0178), (2.14, 0.0174)], F=C, seg=96)
    def arc(g, r0, r1, z0, z1, a0, a1, rc=0.05, n=8, crown=0.0, level=2):
        """An upholstered block bent round the middle: r0..r1 out from it, a0..a1 degrees."""
        def sec(a, k, cr):
            a = math.radians(a); rm, zm, hr, hz = 0.5 * (r0 + r1), 0.5 * (z0 + z1), 0.5 * (r1 - r0) * k, 0.5 * (z1 - z0) * k
            e = min(rc, 0.45 * hr, 0.45 * hz); out = []
            for (dr, dz) in rrect(hr, hz, e): out.append(((rm + dr) * math.cos(a), (rm + dr) * math.sin(a), zm + dz + (cr if dz > 0 else 0.0)))
            return out
        e = math.degrees(rc / r1)
        st = [(a0, 0.90, 0.0), (a0 + e * 0.35, 0.985, 0.0), (a0 + e, 1.0, crown * 0.3)] + [(a0 + e + (a1 - a0 - 2 * e) * q / n, 1.0, crown * math.sin(math.pi * (0.1 + 0.8 * q / n))) for q in range(1, n)] + [(a1 - e, 1.0, crown * 0.3), (a1 - e * 0.35, 0.985, 0.0), (a1, 0.90, 0.0)]
        cage(A + g, C, [sec(*s) for s in st], level)
    B0, B1 = 148.0, 308.0
    for q in range(48):                                                  # the plinth, set back
        a, b = (math.radians(B0 + 2 + (B1 - B0 - 4) * k / 48) for k in (q, q + 1))
        for (r_, sgn) in ((1.62, -1), (2.42, 1)):
            q4 = [(r_ * math.cos(a), r_ * math.sin(a), 0.0), (r_ * math.cos(b), r_ * math.sin(b), 0.0), (r_ * math.cos(b), r_ * math.sin(b), 0.13), (r_ * math.cos(a), r_ * math.sin(a), 0.13)]
            quad(A + steel, *[C.p(v) for v in (q4 if sgn > 0 else q4[::-1])])
    arc('g_a_boucle', 1.52, 2.50, 0.11, 0.30, B0, B1, 0.06, 20)
    k = (B1 - B0) / 4
    for q in range(4): arc('g_a_boucle', 1.49, 2.26, 0.285, 0.455, B0 + q * k + 0.25, B0 + (q + 1) * k - 0.25, 0.065, 6, 0.018)
    arc('g_a_boucle', 2.17, 2.52, 0.26, 0.74, B0, B1, 0.13, 20)
    for (a, g, w, tilt) in ((160, 'g_s_rust', 0.46, 62), (171, 'g_a_cushion2', 0.40, 66), (232, 'g_a_linen', 0.48, 64), (289, 'g_s_rust', 0.42, 63), (299, 'g_a_linen', 0.46, 60)):
        t = math.radians(a)
        Q = Fr(C.M @ Matrix.Translation((2.06 * math.cos(t), 2.06 * math.sin(t), 0.455 + 0.215)) @ rot(a + 90) @ rot(180 - 0) @ rot(-tilt - 0, 'X') @ rot(180, 'Y')); pillow(A + g, Q, w, w, 0.15, 12, 12)
    # a throw over one end
    def th(u, v):
        a = math.radians(300 - 13 * u + 1.2 * math.sin(v * 5)); s = v * 1.55
        if s < 0.34: r_, z = 2.575, 0.42 + s
        elif s < 0.72: q = (s - 0.34) / 0.38; r_, z = 2.575 - 0.42 * q, 0.76 + 0.030 * math.sin(math.pi * q)
        elif s < 0.98: q = (s - 0.72) / 0.26; r_, z = 2.155 - 0.02 * q, 0.76 - 0.285 * q
        else: q = (s - 0.98) / 0.57; r_, z = 2.135 - 0.57 * q, 0.482 + 0.012 * math.sin(math.pi * q)
        return Vector((r_ * math.cos(a), r_ * math.sin(a), z + 0.006 * math.sin(u * 21)))
    sheet(A + 'g_a_throw', C, th, 16, 34, double=True)
    # the tables: a drum of pale stone, a smaller one of bronze, set close
    lt(stone, [(0.50, 0.0), (0.50, 0.0), (0.50, 0.018), (0.56, 0.030), (0.565, 0.05), (0.565, 0.29), (0.555, 0.312), (0.53, 0.32), (0.53, 0.32), (0.0, 0.32)], (0.12, 0.10, 0.017), 72, C)
    lt(bronze, [(0.24, 0.0), (0.245, 0.01), (0.06, 0.035), (0.032, 0.09), (0.032, 0.36), (0.07, 0.40), (0.285, 0.418), (0.29, 0.428), (0.285, 0.438), (0.0, 0.438)], (0.80, -0.42, 0.017), 48, C)
    solid((SX - 0.38, SY - 0.40, 0.0), (SX + 0.62, SY + 0.60, 0.34)); solid((SX + 0.60, SY - 0.62, 0.0), (SX + 1.0, SY - 0.22, 0.45))
    Q = fr(SX + 0.02, SY + 0.12, 0.338, 24)
    for q, g in enumerate(('g_s_navy', 'g_a_canvas', 'g_s_rust')): rbx(A + g, Fr(Q.M @ Matrix.Translation((-0.06, -0.03, 0.026 * q)) @ rot(9 * q)), (-0.16, -0.12, 0.0), (0.16, 0.12, 0.024), 0.004, 1)
    lt('g_a_planter', [(0.05, 0.0), (0.09, 0.016), (0.15, 0.055), (0.155, 0.062), (0.155, 0.062), (0.145, 0.058), (0.08, 0.02), (0.0, 0.014)], (0.42, 0.28, 0.337), 40, C)
    for (x, y) in ((0.38, 0.27), (0.45, 0.24), (0.44, 0.32)): ball(A + 'g_s_lemon', C.p((x, y, 0.337 + 0.050)), 0.036, sz=0.86, seg=14, rings=10)
    lt('g_glaze', [(0.05, 0.0), (0.055, 0.004), (0.085, 0.09), (0.07, 0.16), (0.03, 0.22), (0.034, 0.25), (0.034, 0.25), (0.027, 0.25), (0.024, 0.2)], (0.80, -0.42, 0.455), 28, C)
    for q in range(11):                                                  # dry stems in it
        a = q * 2.4; l = 0.34 + 0.04 * (q % 4); tipx, tipy = 0.80 + 0.17 * math.cos(a) * (0.5 + 0.05 * (q % 5)), -0.42 + 0.17 * math.sin(a) * (0.5 + 0.05 * (q % 5))
        tb('g_a_throw', [(0.80, -0.42, 0.66), (0.5 * (0.80 + tipx), 0.5 * (-0.42 + tipy), 0.72 + 0.6 * l), (tipx, tipy, 0.70 + l)], 0.0018, 4, F=C)
        lt('g_a_throw', [(0.0, -0.05), (0.010, -0.02), (0.012, 0.01), (0.005, 0.045), (0.0, 0.055)], (tipx, tipy, 0.72 + l), 8, C)
    for q in range(9):                                                   # the sofa's boxes along its arc
        a = math.radians(B0 + (q + 0.5) * (B1 - B0) / 9); cx, cy = SX + 2.02 * math.cos(a), SY + 2.02 * math.sin(a)
        solid((cx - 0.40, cy - 0.40, 0.0), (cx + 0.40, cy + 0.40, 0.45))
    # over it: a ring of plaster in the ceiling with a line of light behind its lip, three slim bronze rings hung in it
    lt('g_a_ceil', [(1.95, 3.56), (1.95, 3.44), (1.95, 3.44), (2.55, 3.44), (2.55, 3.44), (2.55, 3.50), (2.55, 3.50)], F=C, seg=96)
    lt('g_h_cove', [(2.53, 3.505), (2.50, 3.505)], F=C, seg=96); lt('g_h_cove', [(1.975, 3.505), (1.952, 3.505)], F=C, seg=96)
    lt('g_a_ceil', [(2.55, 3.50), (2.49, 3.503), (2.49, 3.503), (2.49, 3.56)], F=C, seg=96)
    for q in range(8):
        a = TAU * q / 8; light(C.p((2.75 * math.cos(a), 2.75 * math.sin(a), 2.95)), 0.13, (0.25 * math.cos(a), 0.25 * math.sin(a), 1), 40, 78, 'night', 'wash')
    for (r_, z, dx, dy) in ((0.78, 2.72, 0.0, 0.0), (0.56, 2.52, 0.16, -0.10), (0.36, 2.34, -0.10, 0.08)):
        lt(bronze, [(r_, 0.0), (r_, 0.0), (r_ + 0.012, 0.002), (r_ + 0.012, 0.046), (r_, 0.048), (r_ - 0.012, 0.046), (r_ - 0.012, 0.002), (r_ - 0.009, 0.0), (r_ - 0.009, 0.0)], (dx, dy, z), 72, C)
        lt('g_s_ring', [(r_ - 0.009, 0.0005), (r_, 0.0005)][::1], (dx, dy, z), 72, C); lt('g_s_ring', [(r_, 0.0005), (r_ - 0.009, 0.0005)], (dx, dy, z), 72, C)
        for q in range(3):
            a = TAU * q / 3 + r_ * 5; tb(steel, [(dx + r_ * math.cos(a), dy + r_ * math.sin(a), z + 0.045), (0.0, 0.0, 3.57)], 0.0012, 4, F=C)
    disc(bronze, 0, 0, 3.55, 0.09, 0.03, 32, C)
    light(C.p((0.0, 0.0, 2.28)), 1.05, (0, 0, -1), 44, 70, 'night')
    mark('the round')

    # ------------------------------------------------------------------ AT THE GLASS: a telescope in the corner; a reading chair, its lamp
    Q = fr(21.25, 9.05, 0.0, 40)
    for q in range(3):
        a = TAU * q / 3 + 0.5
        tb(walnut, [(0.05 * math.cos(a), 0.05 * math.sin(a), 1.18), (0.42 * math.cos(a), 0.42 * math.sin(a), 0.03)], 0.017, 10, 0.013, Q); lt(brass, [(0.0, 0.0), (0.016, 0.004), (0.017, 0.05), (0.0, 0.055)], (0.424 * math.cos(a), 0.424 * math.sin(a), 0.0), 12, Q)
        b = a + TAU / 3; tb(brass, [(0.235 * math.cos(a), 0.235 * math.sin(a), 0.605), (0.235 * math.cos(b), 0.235 * math.sin(b), 0.605)], 0.004, 6, F=Q)
    lt(brass, [(0.0, 1.14), (0.07, 1.15), (0.075, 1.20), (0.03, 1.215), (0.024, 1.32), (0.0, 1.33)], F=Q, seg=24)
    H = Fr(Q.M @ Matrix.Translation((0, 0, 1.37)) @ rot(90 + 5, 'Y'))
    lat(A + brass, H, [(0.0, -0.42), (0.017, -0.42), (0.019, -0.40), (0.019, -0.34), (0.026, -0.335), (0.026, -0.18), (0.036, -0.17), (0.040, -0.16)], 28)
    lat(A + 'g_s_navy', H, [(0.040, -0.16), (0.040, -0.16), (0.040, 0.34), (0.040, 0.34)], 32)
    lat(A + brass, H, [(0.040, 0.34), (0.047, 0.345), (0.049, 0.36), (0.049, 0.50), (0.052, 0.505), (0.052, 0.52), (0.052, 0.52), (0.045, 0.52), (0.043, 0.45), (0.0, 0.44)], 32)
    for z in (-0.08, 0.14): lat(A + brass, H, [(0.040, z), (0.045, z + 0.004), (0.045, z + 0.024), (0.040, z + 0.028)], 28)
    tub(A + brass, H, [(-0.056, 0.0, -0.10), (-0.056, 0.0, 0.10)], 0.010, 12)
    solid((20.95, 8.75, 0.0), (21.55, 9.35, 1.4))
    # the reading chair: a walnut shell with leather cushions on a swivel foot, its stool before it, turned to the sea
    RX, RY, RT = 22.15, 3.55, -66
    Q = fr(RX, RY, 0.0, RT)                                              # (it faces the frame's +y)
    def lounger(F):
        for q in range(4):
            a = TAU * q / 4 + TAU / 8; tub(A + steel, F, [(0.0, 0.0, 0.10), (0.18 * math.cos(a), 0.18 * math.sin(a), 0.07), (0.33 * math.cos(a), 0.33 * math.sin(a), 0.014)], 0.016, 8, 0.012)
        tub(A + steel, F, [(0, 0, 0.09), (0, 0, 0.27)], 0.026, 14)
    lounger(Q)
    T = Fr(Q.M @ Matrix.Translation((0, 0, 0.30)) @ rot(13, 'X'))         # the seat, tipped back
    def seat(u, v): s, t = 2 * u - 1, 2 * v - 1; return Vector((0.33 * s, 0.30 * t, 0.055 * s * s + 0.02 * t * t))
    shellpad(A + walnut, T, seat, 0.68, 0.62, 0.016, 10, 8); softbox(A + leather, T, (-0.28, -0.27, 0.025), (0.28, 0.29, 0.135), 0.07, 0.02, crown=0.02)
    for (z0, h, y0, a_, w) in ((0.36, 0.33, -0.30, 27, 0.32), (0.66, 0.27, -0.465, 21, 0.29)):      # the back in two shells
        T = Fr(Q.M @ Matrix.Translation((0, y0, z0)) @ rot(a_, 'X') @ rot(90, 'X'))
        def back(u, v, w=w, h=h): s = 2 * u - 1; return Vector((w * s, h * v, 0.075 * s * s))
        shellpad(A + walnut, T, lambda u, v, b=back: Vector((b(1 - u, v).x, b(u, v).y, -b(u, v).z - 0.0)), 2 * w, h, 0.016, 10, 6)
        softbox(A + leather, Fr(T.M @ rot(180, 'Y')), (-w * 0.86, 0.012, 0.015), (w * 0.86, h - 0.012, 0.115), 0.06, 0.018, crown=0.015)
    for s in (-1, 1):
        tub(A + steel, Q, [(s * 0.29, -0.10, 0.33), (s * 0.355, -0.10, 0.42), (s * 0.36, -0.06, 0.50)], 0.010, 8); softbox(A + leather, Q, (s * 0.36 - 0.045, -0.24, 0.49), (s * 0.36 + 0.045, 0.16, 0.545), 0.03, 0.006)
    O = Fr(Q.M @ Matrix.Translation((0.03, 0.80, 0.0)) @ rot(-7)); lounger(O)
    T = Fr(O.M @ Matrix.Translation((0, 0, 0.29)))
    shellpad(A + walnut, T, lambda u, v: Vector((0.31 * (2 * u - 1), 0.25 * (2 * v - 1), 0.045 * (2 * u - 1) ** 2)), 0.62, 0.5, 0.016, 8, 6); softbox(A + leather, T, (-0.26, -0.22, 0.022), (0.26, 0.22, 0.125), 0.07, 0.02, crown=0.02)
    solid((RX - 0.38, RY - 0.38, 0.0), (RX + 0.38, RY + 0.38, 0.5)); q = O.p((0, 0, 0)); collide((q[0] - 0.27, q[1] - 0.25, FLZ), (q[0] + 0.27, q[1] + 0.25, FLZ + 0.4))
    S_ = fr(21.55, 2.62)                                                 # the small table, a book open on it, a glass
    lt('g_a_stone', [(0.17, 0.0), (0.172, 0.02), (0.03, 0.03), (0.022, 0.05), (0.022, 0.49), (0.05, 0.505), (0.235, 0.51), (0.24, 0.518), (0.235, 0.527), (0.0, 0.527)], F=S_, seg=40)
    Q = Fr(S_.M @ Matrix.Translation((-0.02, 0.03, 0.527)) @ rot(-35)); rbx(A + 'g_s_oxblood', Q, (-0.10, -0.075, 0.0), (0.10, 0.075, 0.028), 0.003, 1); decal('sea', Fr(Q.M @ Matrix.Translation((0.0, 0.0, 0.0284))), 0.16, h=0.11)
    solid((21.40, 2.47, 0.0), (21.70, 2.77, 0.53))
    F = fr(21.35, 3.98)                                                  # the lamp behind his shoulder
    lt(brass, [(0.15, 0.0), (0.152, 0.018), (0.02, 0.028), (0.011, 0.05)], F=F, seg=36)
    tb(brass, [(0, 0, 0.03), (0, 0, 1.30)] + [(0.26 * (1 - math.cos(t)), -0.05 * (1 - math.cos(t)), 1.30 + 0.24 * math.sin(t)) for t in (math.pi / 2 * q / 10 for q in range(1, 11))] + [(0.40, -0.077, 1.525)], 0.0085, 10, F=F)
    lt(brass, [(0.105, 1.36), (0.100, 1.42), (0.06, 1.49), (0.02, 1.515), (0.0, 1.52)], (0.42, -0.08, 0.0), 36, F); lt('g_a_shade', [(0.018, 1.508), (0.058, 1.484), (0.097, 1.418), (0.102, 1.36)], (0.42, -0.08, 0.0), 36, F)
    ball(A + 'g_a_lampw', F.p((0.42, -0.08, 1.42)), 0.034, seg=14, rings=8)
    light(F.p((0.42, -0.08, 1.33)), 0.55, (0.1, -0.15, -1), 36, 60, 'night'); solid((21.23, 3.86, 0.0), (21.47, 4.10, 1.3))
    mark('at the glass')

    # ------------------------------------------------------------------ GREEN: an olive tree in the south-east corner, sword leaves at the north glass
    def pot(x, y, r, h, g):
        lt(g, [(r * 0.72, 0.0), (r * 0.74, 0.006), (r * 0.97, h * 0.72), (r, h - 0.02), (r * 0.99, h), (r * 0.99, h), (r * 0.90, h), (r * 0.88, h - 0.06)], (x, y, 0.0), 48); lt('g_soil', [(r * 0.89, h - 0.055), (0.0, h - 0.04)], (x, y, 0.0), 32)
        solid((x - r * 0.8, y - r * 0.8, 0.0), (x + r * 0.8, y + r * 0.8, h))
    ox_, oy_ = 23.45, 1.45
    pot(ox_, oy_, 0.36, 0.52, 'g_s_clay')
    def leaves(p, d, n, size):
        for q in range(n):
            t = (q + 0.5) / n; a = q * 2.4 + rnd.random(); v = (d.cross(Vector((0.3, 0.1, 1)))).normalized(); w = d.cross(v).normalized()
            out = (v * math.cos(a) + w * math.sin(a) + d * 0.7 + Vector((0, 0, 0.15))).normalized()
            F = Fr(Matrix.Translation(P(*(p + d * (0.26 * t)))) @ Vector((1, 0, 0)).rotation_difference(out).to_matrix().to_4x4() @ Matrix.Rotation(a, 4, 'X'))
            leafblade(A + ('g_s_olive' if q % 3 else 'g_s_olive2'), F, size * rnd.uniform(0.8, 1.2), size * 0.26, 0.12, 0.10, 3, 2, 0.8)
    trunk = [Vector((ox_, oy_, 0.44)), Vector((ox_ - 0.03, oy_ + 0.03, 0.80)), Vector((ox_ + 0.02, oy_ + 0.05, 1.15)), Vector((ox_ - 0.04, oy_ + 0.08, 1.50))]
    tb('g_s_bark', trunk, 0.034, 10, 0.020)
    for q in range(13):
        a = q * 2.4 + 0.3; b0 = trunk[2].lerp(trunk[3], (q % 5) / 4.0) if q < 9 else trunk[3]
        d = Vector((math.cos(a) * 0.8, math.sin(a) * 0.8, 0.75 + 0.5 * rnd.random())).normalized(); l = 0.42 + 0.25 * rnd.random()
        m = b0 + d * l * 0.55 + Vector((0, 0, 0.03)); e = b0 + d * l + Vector((0, 0, 0.05))
        if e.x > ox_ + 0.62: e.x = ox_ + 0.62
        if e.y < 0.75: e.y = 0.75
        tb('g_s_bark', [b0, m, e], 0.011, 6, 0.005)
        for (p, dd) in ((m, d), (e, d)):
            for s in range(3):
                t = a + s * 2.1; tw = (dd + Vector((math.cos(t), math.sin(t), 0.35)) * 0.8).normalized(); tb('g_s_bark', [p, p + tw * 0.26], 0.0035, 4, 0.0015, caps=False); leaves(p, tw, 13, 0.085)
    px, py = 15.35, 10.75
    pot(px, py, 0.24, 0.44, 'g_a_planter')
    for q in range(19):
        a = q * 2.4; L_ = 0.60 + 0.62 * rnd.random(); lean_ = 0.08 + 0.24 * rnd.random(); r0 = 0.02 + 0.007 * q
        def blade(u, v, a=a, L_=L_, lean_=lean_, r0=r0, q=q):
            w = 0.040 * (1.0 - u) ** 0.55 * (0.5 + min(u * 6.0, 0.5)); s = 2.0 * v - 1.0; out = r0 + lean_ * u * u; tw = a + 1.57 + 0.5 * u + 0.3 * q
            return Vector((px + out * math.cos(a) + s * w * math.cos(tw), py + out * math.sin(a) + s * w * math.sin(tw), 0.38 + L_ * u + 0.008 * abs(s)))
        sheet(A + ('g_plant_d' if q % 3 == 0 else 'g_plant'), I, blade, 8, 2, double=True)
    mark('green')

    # ------------------------------------------------------------------ PICTURES: the volcano over the reading corner's wall, the skirting, linen at the south end
    F = Fr(Matrix.Translation(P(22.35, SAL_AY0, 1.72)) @ rot(180) @ rot(90, 'X'))
    rbx(A + walnut, F, (-1.03, -0.655, 0.0), (1.03, 0.655, 0.035), 0.004, 2); decal('panorama', Fr(F.M @ Matrix.Translation((0, 0, 0.0362))), 2.0, h=1.25)
    light(P(22.35, SAL_AY0 + 1.15, 3.50), 0.45, (0, -0.60, -0.80), 26, 44, 'night')
    for (lx_, ly_, g) in ((22.35, 1.65, 'g_a_lensn'), (14.2, 9.3, 'g_a_lensn'), (16.6, 9.9, 'g_a_lensn'), (22.9, 5.6, 'g_a_lensn')):
        lt('g_black', [(0.05, 3.576), (0.05, 3.572), (0.040, 3.572), (0.036, 3.578)], (lx_, ly_, 0.0), 24); lt(g, [(0.0, 3.5755), (0.037, 3.5755)][::1], (lx_, ly_, 0.0), 20); lt(g, [(0.037, 3.5755), (0.0, 3.5755)], (lx_, ly_, 0.0), 20)
    light(P(14.6, 9.4, 3.5), 0.60, (0, 0, -1), 26, 50, 'night')
    for (a, b) in (((WX + 0.48, SAL_AY0), (CX - 3.1, SAL_AY0 + 0.012)), ((CX + 3.1, SAL_AY0), (24.3, SAL_AY0 + 0.012))): bx('g_a_veneer', (a[0], a[1], 0.003), (b[0], b[1], 0.073))
    ea, eb = [(x - XA0, y - 13.8) for (x, y) in sal_edge(FLZ + 1.8, 0.45)][:2]
    dv = Vector((eb[0] - ea[0], eb[1] - ea[1], 0.0)).normalized(); nv = Vector((-dv.y, dv.x, 0.0))
    def linen(u, v):
        s = 0.06 + 0.72 * u; z = 0.02 + 3.53 * v; amp = 0.055 + (0.024 - 0.055) * v ** 0.6; w = math.sin(TAU * 7 * u) + 0.28 * math.sin(TAU * 14 * u + 1.7) * (1 - v)
        q = Vector((ea[0], ea[1], 0)) + dv * s + nv * (amp * w); return Vector((q.x, q.y, z))
    sheet(A + 'g_a_curtain', I, linen, 56, 6, double=True)
    tr = [(x - XA0, y - 13.8, 3.572) for (x, y) in sal_edge(APT_TOP, 0.44)]; tb('g_black', tr, 0.010, 6)
    # on the sill: a brass ship's clock, books, a shell of bronze
    sl = [(x - XA0, y - 13.8) for (x, y) in sal_edge(Z0 + 0.97, 0.16)]
    def onsill(k, t): a, b = sl[k], sl[k + 1]; return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, 0.752, math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])))
    x, y, z, a = onsill(1, 0.5); Q = fr(x, y, z, a)
    for q, g in enumerate(('g_a_art2', 'g_a_throw', 'g_s_oxblood')): rbx(A + g, Fr(Q.M @ Matrix.Translation((0, 0, 0.027 * q)) @ rot(6 * q - 5)), (-0.13, -0.09, 0.0), (0.13, 0.09, 0.025), 0.003, 1)
    x, y, z, a = onsill(6, 0.55); lt('g_a_pot', [(0.05, 0.0), (0.055, 0.004), (0.095, 0.12), (0.08, 0.20), (0.036, 0.27), (0.04, 0.30), (0.04, 0.30), (0.032, 0.30), (0.028, 0.25)], (x, y, z), 28)
    mark('pictures')

    # ------------------------------------------------------------------ DAYLIGHT: the sky through eight bays (as the flat's: tower_inside.py "DAYLIGHT")
    mid = sal_edge(FLZ + 1.8, 0.40); mid = mid[::2] + ([] if len(mid) % 2 else [mid[-1]])      # (one pair of sprites for two bays: they overlap, and each costs)
    for i in range(len(mid) - 1):
        (xa, ya), (xb, yb) = mid[i], mid[i + 1]
        if math.hypot(xb - xa, yb - ya) < 0.8: continue
        t = Vector((xb - xa, yb - ya, 0)).normalized(); n_ = Vector((-t.y, t.x, 0))
        c_ = (0.5 * (xa + xb), 0.5 * (ya + yb))
        light((c_[0], c_[1], FLZ + 2.98), 0.55, (n_.x * 0.24, n_.y * 0.24, -0.97), 12, 60, 'sky')
        light((c_[0], c_[1], FLZ + 1.0), 0.31, (n_.x * 0.53, n_.y * 0.53, 0.85), 22, 38, 'sky')
    light(P(21.0, 8.6, 3.3), 0.95, (-0.55, -0.48, -0.78), 32, 60, 'sky', 'cast')

    print('SALON', MARK[1], 'all', sum(len(v) // 3 for v in G.values()), 'triangles')
    if sum(len(v) // 3 for v in G.values()) > 260000: sys.exit('the salon is over its 260,000 triangles')
    export_mesh('salon.mesh')
    e = sal_edge(Z0 + 2.0, 0.0)
    with open(os.path.join(OUT, 'salon.col'), 'w', newline='\n') as f:
        f.write('# salon.mesh: the corner salon of apartment 3304 (tools/tower/salon.py) - colliders, lamps, the zone it is drawn in\n')
        for a, b in COL: f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' % (a[0], a[2], -b[1], b[0], b[2], -a[1]))
        for line in lamps: print(line, file=f)
        f.write('zone salon %.3f %.3f %.3f %.3f %.3f %.3f 70\n' % (XA1, Z0, -max(q[1] for q in e), max(q[0] for q in e), APT_TOP, -(13.8 + SAL_AY0)))
    print('SALON', len(COL), 'colliders,', len(lamps), 'lights')
    G.clear(); COL.clear()

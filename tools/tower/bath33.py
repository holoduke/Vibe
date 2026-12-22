# Floor 33: the bathroom of apartment 3304. Executed by tower_inside.py with the tower geometry helpers.
#
# A real room in the flat's south-east corner (3.2 x 2.8 m, ceiling 2.60 m) behind a door that opens with the Use key:
# large warm-grey porcelain on the floor and three walls, a deep green tiled wall behind a walk-in shower with one
# fixed glass pane, a floating vanity with a countertop basin under a back-lit mirror, a wall-hung toilet on a tiled
# ledge, a towel ladder. Frame: P(ax, ay, z) as in apartment_floor - metres east of the flat's west wall, north of its
# south wall, over the finished floor.

BATH_DOOR = ('flush_v', '#b1aa9e')      # the door kit's design and the leaf's paint (`flush`: painted; `flush_v`: dark veneer on both faces)


def _tri_n(g, a, b, c, na, nb, nc):
    """A triangle with given corner normals, wound so that its front is the side the normals point to."""
    a, b, c = Vector(a), Vector(b), Vector(c)
    if (b - a).cross(c - a).dot(Vector(na) + Vector(nb) + Vector(nc)) < 0.0: b, c, nb, nc = c, b, nc, nb
    tri(g, a, b, c, (na, nb, nc))


def lathe(g, profile, at, seg=24, sy=1.0):
    """A turned solid: `profile` is (radius, height) pairs walked with the solid's outside on the right (up the outer
    side, down the inner side of a bowl); `at` its foot in the model's frame; sy squeezes it to an oval."""
    at = Vector(at)
    nr = []
    for k in range(len(profile)):
        a = profile[max(k - 1, 0)]; b = profile[min(k + 1, len(profile) - 1)]
        d = Vector((b[1] - a[1], -(b[0] - a[0])))
        nr.append(d.normalized() if d.length > 1e-9 else Vector((0.0, 1.0)))
    def pt(k, i):
        t = TAU * i / seg
        return at + Vector((profile[k][0] * math.cos(t), profile[k][0] * math.sin(t) * sy, profile[k][1]))
    def nm(k, i):
        t = TAU * i / seg
        return Vector((nr[k].x * math.cos(t), nr[k].x * math.sin(t) / sy, nr[k].y)).normalized()
    for k in range(len(profile) - 1):
        for i in range(seg):
            a, b, c, d = pt(k, i), pt(k, i + 1), pt(k + 1, i + 1), pt(k + 1, i)
            na, nb, nc, nd = nm(k, i), nm(k, i + 1), nm(k + 1, i + 1), nm(k + 1, i)
            if (b - a).length > 1e-6: _tri_n(g, a, b, c, na, nb, nc)
            if (c - d).length > 1e-6: _tri_n(g, a, c, d, na, nc, nd)


def bathroom(A, P, fb, soft, shell, W):
    o = P(0.0, 0.0, 0.0)
    BX, BY, CZ = 9.10, 2.78, 2.60                 # the room: its west wall's inner face, its north wall's, its ceiling
    E = W - 0.012                                 # the east wall's tiled face
    rnd = random.Random(33)
    def bx(g, a, b): box(A + g, P(*a), P(*b))
    def rod(g, a, b, r, n=12, r1=None): cyl(A + g, P(*a), P(*b), r, n, r1=r1)
    def face(g, pts, n, off=(0.0, 0.0)):
        """A flat four-sided face looking along n, its texture shifted by `off` (every tile its own piece of stone)."""
        a, b, c, d = [Vector(P(*p)) for p in pts]
        n = Vector(n)
        if (b - a).cross(c - a).dot(n) < 0.0: b, d = d, b
        uv = [planar_uv(p, n) for p in (a, b, c, d)]
        quv(A + g, (a, b, c, d), [(u + off[0], v + off[1]) for (u, v) in uv], n)
    def cut(r, h):
        """The rectangle r = (u0, v0, u1, v1) without the hole h: up to four rectangles."""
        u0, v0, u1, v1 = r; a0, b0, a1, b1 = h
        if a0 >= u1 or a1 <= u0 or b0 >= v1 or b1 <= v0: return [r]
        out = []
        if a0 > u0: out.append((u0, v0, a0, v1))
        if a1 < u1: out.append((a1, v0, u1, v1))
        if b0 > v0: out.append((max(u0, a0), v0, min(u1, a1), b0))
        if b1 < v1: out.append((max(u0, a0), b1, min(u1, a1), v1))
        return out
    def tiled(M, n, u0, u1, v0, v1, tw, th, hole=None, g='g_b_tile'):
        """Large tiles on a face: M(u, v, d) is the point at (u, v), d metres proud. Each tile is ONE quad, 3 mm joints,
        over a dark backing 2 mm behind (the grout)."""
        J = 0.0015
        for r in (cut((u0, v0, u1, v1), hole) if hole else [(u0, v0, u1, v1)]):
            face('g_b_grout', [M(r[0], r[1], 0.010), M(r[2], r[1], 0.010), M(r[2], r[3], 0.010), M(r[0], r[3], 0.010)], n)
        nu, nv = math.ceil((u1 - u0) / tw - 1e-6), math.ceil((v1 - v0) / th - 1e-6)
        for i in range(nu):
            for j in range(nv):
                r = (u0 + i * tw + J, v0 + j * th + J, min(u0 + (i + 1) * tw, u1) - J, min(v0 + (j + 1) * th, v1) - J)
                off = (rnd.uniform(0.0, 9.0), rnd.uniform(0.0, 9.0))
                for q in (cut(r, hole) if hole else [r]):
                    if q[2] - q[0] < 0.02 or q[3] - q[1] < 0.02: continue
                    face(g, [M(q[0], q[1], 0.012), M(q[2], q[1], 0.012), M(q[2], q[3], 0.012), M(q[0], q[3], 0.012)], n, off)

    # ---- THE SHELL. Two new walls (west, with the doorway; north, which the wardrobe stands on), a ceiling at 2.60.
    # The drawn west wall is 8 cm thick inside a 12 cm collider, so the door's frame stands 2 cm proud of the paint.
    D0, D1, DH = 1.68, 2.72, 2.11                 # the doorway: the leaf's 0.92 m and the kit frame's two 6 cm jambs; its head
    for (a, b, za) in ((0.0, D0, 0.0), (D1, 2.90, 0.0), (D0, D1, DH)):
        face('g_a_wall', [(9.02, a, za), (9.02, b, za), (9.02, b, 3.58), (9.02, a, 3.58)], (-1, 0, 0))
        collide(P(9.0, a, za), P(9.12, b, 3.58))
    face('g_a_wall', [(9.02, 2.90, 0.0), (W, 2.90, 0.0), (W, 2.90, 3.58), (9.02, 2.90, 3.58)], (0, 1, 0))
    collide(P(9.0, BY, 0.0), P(W + 0.04, 2.90, 3.58))
    collide(P(9.12, 0.0, CZ), P(W, BY, 3.58))
    # the door: the kit's interior leaf in its frame. Hinged at the north jamb, the shut leaf runs south; it swings INTO
    # the bathroom and parks flat along the north wall - it never sweeps the main room. Not locked.
    # (2026-12-21: the leaf is painted the walls' greige and hangs in a slim flush casing of the same colour, drawn here -
    #  the kit's white moulded frame is not used. The leaf and its casing recede into the wall.)
    # (2026-12-22: the kit's FLUSH leaf - a flat leaf, a slim black lever - in a casing with a shadow gap: a slim liner in
    #  the wall's paint and a black recess of 12 mm between it and the leaf)
    put_door(BATH_DOOR[0], 's', 0, (o[0] + 9.06, o[1] + 2.66, o[2]), 270.0, 0.92, 2.05, 90.0, 0.9, 0.0, BATH_DOOR[1], 0)
    for (a, b, za, zb) in ((D0, D0 + 0.044, 0.0, DH), (D1 - 0.044, D1, 0.0, DH), (D0 + 0.044, D1 - 0.044, 2.066, DH)):
        box(A + 'g_a_trim', P(8.998, a, za), P(9.122, b, zb))
    for (a, b, za, zb) in ((D0 + 0.044, D0 + 0.056, 0.0, 2.066), (D1 - 0.056, D1 - 0.044, 0.0, 2.066), (D0 + 0.056, D1 - 0.056, 2.054, 2.066)):
        box(A + 'g_black', P(9.010, a, za), P(9.110, b, zb))                                                # (the shadow gap)
    for (a, b, za, zb) in ((D0 + 0.056, D0 + 0.068, 0.0, 2.054), (D1 - 0.068, D1 - 0.056, 0.0, 2.054), (D0 + 0.056, D1 - 0.056, 2.042, 2.054)):
        box(A + 'g_black', P(9.022, a, za), P(9.038, b, zb))                                                # (the stop the leaf shuts against)
    box(A + 'g_metal', P(9.005, D0 + 0.056, 0.0), P(9.115, D1 - 0.056, 0.006))                              # (the threshold)
    # ---- THE FINISHES. Porcelain 0.60 x 1.20 on the floor, 0.60 x 1.30 upright on three walls; deep green tile on the
    # shower's wall; a pale plaster ceiling that stops 10 cm short of the green wall: a slot of light runs down it.
    tiled(lambda u, v, d: (u, v, d - 0.008), (0, 0, 1), BX, E, 0.0, BY, 1.20, 0.60)
    tiled(lambda u, v, d: (u, d, v), (0, 1, 0), BX, E, 0.0, CZ, 0.60, 1.30)
    tiled(lambda u, v, d: (u, BY - d, v), (0, -1, 0), BX, E, 0.0, CZ, 0.60, 1.30)
    tiled(lambda u, v, d: (BX + d, u, v), (1, 0, 0), 0.0, BY, 0.0, CZ, 0.60, 1.30, hole=(D0, 0.0, D1, DH))
    face('g_b_green', [(E, 0.0, 0.0), (E, BY, 0.0), (E, BY, 2.85), (E, 0.0, 2.85)], (-1, 0, 0))
    face('g_b_ceil', [(BX, 0.0, CZ), (W - 0.10, 0.0, CZ), (W - 0.10, BY, CZ), (BX, BY, CZ)], (0, 0, -1))
    # (the slot's lit diffuser lies flush in it: from the room one looked into a 25 cm deep slot and saw its dark side;
    #  even 3 cm up it hid behind the ceiling's edge from the doorway)
    SZ = CZ + 0.004
    face('g_b_ceil', [(W - 0.10, 0.0, CZ), (W - 0.10, BY, CZ), (W - 0.10, BY, SZ), (W - 0.10, 0.0, SZ)], (1, 0, 0))
    face('g_h_cove', [(W - 0.10, 0.0, SZ), (E, 0.0, SZ), (E, BY, SZ), (W - 0.10, BY, SZ)], (0, 0, -1))
    for (a, b) in ((0.0, 0.012), (BY - 0.012, BY)):      # (the slot's two ends)
        face('g_b_ceil', [(W - 0.10, a, CZ), (E, a, CZ), (E, a, SZ), (W - 0.10, a, SZ)], (0, 1, 0) if a < 1.0 else (0, -1, 0))
    def lens(lx, ly):
        cyl(A + 'g_black', P(lx, ly, CZ - 0.004), P(lx, ly, CZ), 0.05, 20)
        cyl(A + 'g_l_ceil', P(lx, ly, CZ - 0.006), P(lx, ly, CZ - 0.004), 0.038, 20)
    for (lx, ly) in ((9.7, 1.45), (10.3, 1.45), (10.9, 1.45), (11.84, 1.6)): lens(lx, ly)
    # its light: ONE real lamp (a narrow pool, so that it takes nothing from the main room behind the shut door) and two
    # sprites - one grazes down the green wall from the slot, one washes the floor from under the vanity. A sprite has
    # no shadow and the corridor lies behind the south wall: both are aimed NORTH of straight down and narrow, so that
    # their cones end before that wall's foot.
    LAMPS_IN.append(P(10.30, 1.45, 2.50) + (1.00, 'spot 0 -1 0 38 70'))
    LAMPS_IN.append(P(10.65, 0.42, 0.47) + (0.22, 'spot 0 -1 -1.2 30 52', 'wash'))
    LAMPS_IN.append(P(12.20, 0.95, 2.56) + (0.70, 'spot -0.1 -1 -0.5 30 52', 'wash'))
    # ventilation: a louvred grille over the toilet (the black slot in the shower's ceiling is gone: it read as a fault)
    bx('g_metal', (9.495, 0.375, CZ - 0.008), (9.745, 0.625, CZ))
    for k in range(5): bx('g_black', (9.515, 0.40 + k * 0.045, CZ - 0.010), (9.725, 0.42 + k * 0.045, CZ - 0.008))

    # ---- THE TOILET, south-west: a tiled duct ledge with a flush plate, a wall-hung pan (the floor runs on under it)
    fb('g_b_tile', (BX + 0.012, 0.012, 0.0), (10.00, 0.20, 1.15)); fb('g_a_stone', (BX + 0.012, 0.012, 1.15), (10.02, 0.22, 1.175))
    collide(P(BX, 0.0, 0.0), P(10.00, 0.20, 1.175))
    bx('g_metal', (9.50, 0.20, 0.92), (9.74, 0.208, 1.08))
    for cx in (9.575, 9.665): rod('g_l_mirror', (cx, 0.208, 1.0), (cx, 0.212, 1.0), 0.034, 20)
    pcx, pcy = 9.62, 0.46
    def ring(z, hx, hy, r, sh): return (o[2] + z, [(px, py + sh) for (px, py) in rrect(hx, hy, r)])
    sculpt(A + 'g_b_white', [ring(0.10, 0.09, 0.15, 0.07, -0.12), ring(0.15, 0.14, 0.21, 0.10, -0.07), ring(0.25, 0.178, 0.275, 0.13, 0.0),
                             ring(0.38, 0.18, 0.28, 0.135, 0.0), ring(0.405, 0.18, 0.28, 0.135, 0.0), ring(0.41, 0.172, 0.272, 0.13, 0.0)],
           at=(o[0] + pcx, o[1] + pcy), level=2)
    sculpt(A + 'g_b_white', [ring(0.414, 0.176, 0.272, 0.13, 0.0), ring(0.418, 0.18, 0.276, 0.135, 0.0), ring(0.436, 0.18, 0.276, 0.135, 0.0), ring(0.442, 0.165, 0.26, 0.12, 0.0)],
           at=(o[0] + pcx, o[1] + pcy + 0.004), level=2)                                                 # the seat and lid
    collide(P(9.42, 0.20, 0.0), P(9.82, 0.76, 0.45))
    # the paper on the west wall; a small plant on the ledge
    wx_ = BX + 0.012
    rod('g_l_mirror', (wx_, 0.56, 0.72), (wx_ + 0.07, 0.56, 0.72), 0.007); rod('g_l_mirror', (wx_ + 0.07, 0.56, 0.72), (wx_ + 0.07, 0.42, 0.72), 0.007)
    rod('g_a_canvas', (wx_ + 0.07, 0.43, 0.72), (wx_ + 0.07, 0.54, 0.72), 0.052, 18)
    lathe(A + 'g_a_planter', [(0.035, 0.0), (0.05, 0.004), (0.058, 0.085), (0.052, 0.085), (0.046, 0.07), (0.0, 0.07)], P(9.28, 0.11, 1.175), 14)
    for k in range(9):
        ang = k * 2.4; d = Vector((math.cos(ang) * 0.55, math.sin(ang) * 0.55, 0.8)).normalized()
        foliage(A, Vector(P(9.28, 0.11, 1.245)), d, Vector((-math.sin(ang), math.cos(ang), 0.0)), 0.13 + 0.04 * (k % 3), 0.05, k)

    # ---- THE VANITY on the south wall: a floating cabinet of two drawers, a stone top, an oval countertop basin, a wall
    # mixer; over it a mirror standing off the wall on a lit backing (the halo); a line of light under the cabinet
    fb('g_a_veneer', (10.05, 0.012, 0.50), (11.25, 0.50, 0.84)); fb('g_t_marble', (10.03, 0.012, 0.84), (11.27, 0.52, 0.88))
    collide(P(10.05, 0.0, 0.0), P(11.25, 0.50, 0.90))
    bx('g_black', (10.07, 0.498, 0.806), (11.23, 0.502, 0.826))                                          # the finger pull: a shadow line
    bx('g_black', (10.647, 0.498, 0.52), (10.653, 0.502, 0.806))                                         # between the two drawers
    bx('g_h_cove', (10.10, 0.05, 0.488), (11.20, 0.07, 0.50))
    bcx, bcy = 10.65, 0.28
    lathe(A + 'g_b_white', [(0.10, 0.0), (0.17, 0.008), (0.225, 0.05), (0.25, 0.118), (0.245, 0.124), (0.237, 0.117), (0.205, 0.05), (0.12, 0.02), (0.0, 0.014)],
          P(bcx, bcy, 0.88), 28, sy=0.68)
    rod('g_l_mirror', (bcx, bcy, 0.894), (bcx, bcy, 0.897), 0.022, 16)                                   # its waste
    bx('g_l_mirror', (bcx - 0.09, 0.012, 1.085), (bcx + 0.09, 0.020, 1.145))                             # the mixer: a plate, a spout, a lever
    rod('g_l_mirror', (bcx - 0.035, 0.02, 1.115), (bcx - 0.035, 0.19, 1.115), 0.011, 14); rod('g_l_mirror', (bcx - 0.035, 0.19, 1.115), (bcx - 0.035, 0.19, 1.09), 0.011, 14)
    rod('g_l_mirror', (bcx + 0.045, 0.02, 1.115), (bcx + 0.045, 0.05, 1.115), 0.018, 16); rod('g_l_mirror', (bcx + 0.045, 0.042, 1.115), (bcx + 0.045, 0.048, 1.175), 0.005, 8)
    # the mirror: a bright silvered pane standing off the wall, a frosted band of light let into it down each side
    bx('g_black', (10.13, 0.012, 1.28), (11.17, 0.037, 2.12))
    bx('g_b_mirror', (10.10, 0.037, 1.25), (11.20, 0.043, 2.15))
    for xa in (10.15, 11.12):
        face('g_h_cove', [(xa, 0.0436, 1.30), (xa + 0.03, 0.0436, 1.30), (xa + 0.03, 0.0436, 2.10), (xa, 0.0436, 2.10)], (0, 1, 0))
    # on the top: a soap bottle, a tumbler, a folded towel
    rod('g_a_planter', (10.22, 0.20, 0.88), (10.22, 0.20, 1.0), 0.03, 16); rod('g_l_mirror', (10.22, 0.20, 1.0), (10.22, 0.20, 1.035), 0.007, 8)
    rod('g_l_mirror', (10.22, 0.20, 1.035), (10.22, 0.245, 1.03), 0.005, 8)
    lathe(A + 'g_a_pot', [(0.026, 0.0), (0.032, 0.003), (0.034, 0.095), (0.030, 0.095), (0.028, 0.012), (0.0, 0.012)], P(10.35, 0.14, 0.88), 16)
    soft('g_b_towel', (10.96, 0.14, 0.88), (11.20, 0.42, 0.925), rc=0.03, puff=0.006); soft('g_b_towel2', (10.965, 0.145, 0.922), (11.195, 0.415, 0.962), rc=0.03, puff=0.006)

    # ---- THE WALK-IN SHOWER along the east wall, level with the floor: one fixed glass pane, a rain head, a mixer and a
    # hand shower on a rail, a shelf frame with two bottles, a stone bench, a line drain
    GX = 11.35
    quad2(A + 'g_b_glass', P(GX, 0.013, 0.022), P(GX, 1.80, 0.022), P(GX, 1.80, 2.10), P(GX, 0.013, 2.10))
    collide(P(GX - 0.03, 0.0, 0.0), P(GX + 0.03, 1.80, 2.10))
    # (a slim black channel all round it and a faint grey tint in the pane, so that it reads as glass)
    bx('g_black', (GX - 0.011, 0.012, 0.004), (GX + 0.011, 1.80, 0.022)); bx('g_black', (GX - 0.011, 0.012, 0.022), (GX + 0.011, 0.026, 2.10))
    bx('g_black', (GX - 0.011, 0.012, 2.10), (GX + 0.011, 1.812, 2.118)); bx('g_black', (GX - 0.008, 1.80, 0.004), (GX + 0.008, 1.812, 2.10))
    rod('g_black', (GX, 1.81, 2.109), (GX, BY - 0.012, 2.109), 0.008, 10)
    bx('g_l_mirror', (11.69, 0.75, 2.505), (11.99, 1.05, 2.52)); rod('g_l_mirror', (11.84, 0.90, 2.52), (11.84, 0.90, CZ), 0.014, 12)
    bx('g_l_mirror', (E - 0.022, 0.78, 1.10), (E, 1.02, 1.15))
    for py in (0.84, 0.96): rod('g_l_mirror', (E - 0.022, py, 1.125), (E - 0.05, py, 1.125), 0.02, 14)
    rod('g_l_mirror', (E - 0.05, 1.18, 1.10), (E - 0.05, 1.18, 1.90), 0.009, 10)
    for z in (1.12, 1.88): rod('g_l_mirror', (E, 1.18, z), (E - 0.05, 1.18, z), 0.008, 8)
    rod('g_l_mirror', (E - 0.05, 1.18, 1.74), (E - 0.14, 1.18, 1.80), 0.011, 10); rod('g_l_mirror', (E - 0.13, 1.18, 1.80), (E - 0.15, 1.18, 1.78), 0.045, 16)
    for (a, b) in (((1.60, 1.20), (2.20, 1.22)), ((1.60, 1.48), (2.20, 1.50)), ((1.60, 1.22), (1.62, 1.48)), ((2.18, 1.22), (2.20, 1.48))):
        bx('g_a_stone', (E - 0.10, a[0], a[1]), (E, b[0], b[1]))
    rod('g_a_pot', (E - 0.05, 1.76, 1.22), (E - 0.05, 1.76, 1.38), 0.03, 14); rod('g_black', (E - 0.05, 1.76, 1.38), (E - 0.05, 1.76, 1.41), 0.014, 10)
    rod('g_a_cushion2', (E - 0.05, 1.90, 1.22), (E - 0.05, 1.90, 1.34), 0.034, 14); rod('g_black', (E - 0.05, 1.90, 1.34), (E - 0.05, 1.90, 1.37), 0.014, 10)
    fb('g_a_stone', (GX + 0.05, 0.012, 0.0), (E, 0.40, 0.45)); collide(P(GX + 0.05, 0.0, 0.0), P(W, 0.40, 0.45))
    face('g_metal', [(12.215, 0.6, 0.0052), (12.295, 0.6, 0.0052), (12.295, 2.4, 0.0052), (12.215, 2.4, 0.0052)], (0, 0, 1))
    face('g_black', [(12.24, 0.62, 0.0058), (12.27, 0.62, 0.0058), (12.27, 2.38, 0.0058), (12.24, 2.38, 0.0058)], (0, 0, 1))

    # ---- THE REST: a towel ladder on the north wall (clear of the parked door), a hand towel on a rail, two mats, a basket
    ty = BY - 0.012 - 0.055
    for tx in (10.25, 10.85):
        rod('g_l_mirror', (tx, ty, 0.75), (tx, ty, 1.75), 0.012, 10)
        for z in (0.80, 1.70): rod('g_l_mirror', (tx, ty, z), (tx, BY - 0.012, z), 0.008, 8)
    for k in range(7): rod('g_l_mirror', (10.25, ty, 0.83 + k * 0.14), (10.85, ty, 0.83 + k * 0.14), 0.009, 10)
    # (the towels are folded over the bars and hang in soft folds: apt_furniture.py `hung_towel`; they were padded slabs)
    hung_towel(A + 'g_b_towel', Fr(Matrix.Translation(P(10.56, ty, 1.67))), 0.44, 0.44, 0.30, seed=0.4)
    hung_towel(A + 'g_b_towel2', Fr(Matrix.Translation(P(10.53, ty, 1.11))), 0.40, 0.30, 0.20, seed=2.2)
    # (a hand towel over a short rail on the west wall)
    rod('g_l_mirror', (wx_ + 0.06, 0.92, 1.45), (wx_ + 0.06, 1.38, 1.45), 0.009, 10)
    for hy in (0.95, 1.35): rod('g_l_mirror', (wx_, hy, 1.45), (wx_ + 0.06, hy, 1.45), 0.008, 8)
    hung_towel(A + 'g_b_towel', Fr(Matrix.Translation(P(wx_ + 0.06, 1.15, 1.45)) @ Matrix.Rotation(math.radians(90), 4, 'Z')), 0.34, 0.50, 0.34, seed=1.1)
    rug(A, P, 10.10, 0.56, 11.20, 1.05, 'g_b_towel2', 'g_b_towel', 0.014)
    rug(A, P, 10.55, 1.92, 11.25, 2.68, 'g_b_towel2', 'g_b_towel', 0.014)
    lathe(A + 'g_a_throw', [(0.15, 0.0), (0.16, 0.006), (0.185, 0.46), (0.17, 0.46)], P(9.47, 1.20, 0.004), 20)
    lathe(A + 'g_a_veneer', [(0.0, 0.455), (0.19, 0.455), (0.192, 0.49), (0.0, 0.50)], P(9.47, 1.20, 0.004), 20)
    collide(P(9.29, 1.02, 0.0), P(9.65, 1.38, 0.5))                                                      # (the laundry basket)

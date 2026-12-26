# THE SHOP'S INTERIOR, made again (2026-12-26; the owner: "make it much nicer. different setup. make all objects high quality"):
# a coffee bar and pay counter under a walnut soffit, a wall of lit glass-door fridges, a bakery and kitchen wall, low gondolas,
# a cafe at the window, slatted ceiling rafts, warm spots.
#
# Run twice (exec) as forecourt_kit.py is, after it: LAYER 'main' by make_gasstation.py (bodies, colliders, shelves, lamps, seats
# and places for people), 'fine' by make_station_detail.py (what one sees only from near). Every function makes ONE thing for both.
#
# The room (Blender: x east, y north): x -25.7 .. -8.3, y -21.7 .. -2.12, the floor FL, the deck CEIL. The entrance is at x -8.3,
# y -13.2 .. -10.8; the way to the diner at x -14.2 .. -12.6 in the party wall; the steel back door in the west wall at y -9 .. -7.8.
# A thing stands in a frame of its own: x along it, its FRONT toward -y, z up from the floor.
WX, EX, SY, NY = BX0 + 0.3, BX1 - 0.3, BY0 + 0.3, PARTY - 0.12
WALN, OAK, STONE, MARB, TILE, DARK, BRASS, STEEL = 'k_walnut', 'k_oak', 'k_granite', 'k_marble', 'k_tile', 'k_dark', 'g_brass', 'g_brushed_u'
LED, LEDC, BULB, SKIN = 'k_led', 'k_ledc', 'k_bulb', 'k_leather'
S0 = Frame(0.0, 0.0, 0.0, 0.0)
# (small round things get as many sides as their size shows: a cup 14, a berry 5 - the shop is 160 000 triangles that way, not 240 000)
def sspin(fr, g, x, y, prof, n=16, smooth=0.75, **k):
    r = max(p[0] for p in prof); return spin(fr, g, x, y, prof, min(n, 7 if r < 0.012 else 9 if r < 0.02 else 11 if r < 0.032 else 13 if r < 0.05 else 16 if r < 0.08 else 40), smooth, **k)
def sball(g, p, r, seg=12, rings=8, **k): return ball(g, p, r, seg=min(seg, 5 if r < 0.012 else 8 if r < 0.035 else 16), rings=min(rings, 3 if r < 0.012 else 5 if r < 0.035 else 10), **k)
def spipe(fr, g, P, r, n=8, *a): return pipe(fr, g, P, r, min(n, 5 if r < 0.007 else 6 if r < 0.012 else 8), *a)
def at(x, y, side='S', z=FL): return Frame(x, y, z, {'S': 0.0, 'E': 0.5 * math.pi, 'N': math.pi, 'W': -0.5 * math.pi}[side])      # `side`: the way its front looks
def kcol(fr, lo, hi):
    if M: fr.collide(lo, hi)
def goods(kind, fr, x0, x1, y, z, depth, h):
    if not M: return
    a, b, o = fr((x0, y, z)), fr((x1, y, z)), Vector(fr((0, -1, 0))) - Vector(fr((0, 0, 0)))
    shelf(kind, tuple(a), tuple(b), (round(o.x, 4), round(o.y, 4)), depth, h)
def bx(fr, g, x0, x1, y0, y1, z0, z1, c=0.004): cbox(fr, g, (x0, y0, z0), (x1, y1, z1), c)
def fbx(fr, g, x0, x1, y0, y1, z0, z1): fr.box(g, (x0, y0, z0), (x1, y1, z1))
def letters(g, body, size, fr, x, y, z, depth=0.012):
    """Raised letters on the front of a thing (the four ways a frame can look)."""
    d = Vector(fr((0, -1, 0))) - Vector(fr((0, 0, 0))); f = 'S' if d.y < -0.5 else 'N' if d.y > 0.5 else 'E' if d.x > 0.5 else 'W'
    text(g, body, size, tuple(fr((x, y, z))), f, depth=depth, space=1.2)
def flutes(fr, g, x0, x1, y, z0, z1, pitch=0.062, r=0.024):
    """Half-round battens side by side on a front: each a prism of six faces, shaded round."""
    n = max(1, int(round((x1 - x0) / pitch))); p = (x1 - x0) / n
    for k in range(n):
        cx = x0 + (k + 0.5) * p; P = [(cx + r * math.cos(math.pi * i / 5), y - r * math.sin(math.pi * i / 5)) for i in range(6)]
        for i in range(5):
            a, b = P[i], P[i + 1]; na, nb = ((a[0] - cx) / r, (a[1] - y) / r, 0), ((b[0] - cx) / r, (b[1] - y) / r, 0)
            pquad(fr, g, (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1), [na, nb, nb, na])
def slats(fr, g, x0, x1, y0, y1, z0, z1, pitch=0.10, w=0.05):
    n = max(1, int(round((x1 - x0) / pitch))); p = (x1 - x0) / n
    for k in range(n): cx = x0 + (k + 0.5) * p; bx(fr, g, cx - w / 2, cx + w / 2, y0, y1, z0, z1, 0.004)
def glass(fr, a, b, c, d): fr.quad2('k_glass', a, b, c, d)
def worktop(fr, g, x0, x1, y0, y1, z, t=0.036): bx(fr, g, x0, x1, y0, y1, z - t, z, 0.006)
def ticket(fr, cell, x, y, z, w=0.10, h=0.05):
    """A small card in a steel holder."""
    fr.cyl('g_metal', (x, y, z), (x, y, z + 0.03), 0.004, 6); bx(fr, 'k_dark', x - w / 2 - 0.004, x + w / 2 + 0.004, y, y + 0.006, z + 0.026, z + 0.034 + h, 0.002); py(fr, cell, y - 0.001, x - w / 2, x + w / 2, z + 0.030, z + 0.030 + h)
def strip_light(fr, x0, x1, y, z, g=LED, w=0.014): fr.box(g, (x0, y - w / 2, z - 0.006), (x1, y + w / 2, z))


# ------------------------------------------------------------------ what is eaten
def croissant(fr, x, y, z, a=0.0, s=1.0):
    f = Frame(*fr((x, y, z)), math.atan2(fr.s, fr.c) + a); n = 7
    for i in range(n):
        t = 2.0 * i / (n - 1) - 1.0; r = s * (0.034 - 0.019 * abs(t) ** 1.5) * (1.0 + 0.10 * (i % 2)); th = 1.15 * t
        p = (s * 0.070 * math.sin(th), s * 0.055 * (1 - math.cos(th))); q = f((p[0], p[1], r * 0.86)); sball('k_crust', q, r, sz=0.86, seg=9, rings=5)
def bun(fr, x, y, z, r=0.045, g='k_crust', h=0.7): sspin(fr, g, x, y, [(0.0, z), (r * 0.80, z), (r, z + r * h * 0.45), (r * 0.86, z + r * h * 0.95), (r * 0.5, z + r * h * 1.25), (0.0, z + r * h * 1.34)], 14, 0.3)
def muffin(fr, x, y, z, top='k_crust'):
    sspin(fr, 'k_paper', x, y, [(0.026, z), (0.036, z + 0.042)], 16); sspin(fr, top, x, y, [(0.036, z + 0.040), (0.046, z + 0.052), (0.040, z + 0.070), (0.020, z + 0.082), (0.0, z + 0.084)], 14, 0.3)
    for k in range(4): a = 2.4 * k; q = fr((x + 0.022 * math.cos(a) * (0.5 + 0.1 * k), y + 0.022 * math.sin(a) * (0.5 + 0.1 * k), z + 0.078 - 0.002 * k)); sball('k_berry', q, 0.0065, seg=6, rings=4)
def ring_(fr, x, y, z, top='k_pink', R=0.034, r=0.016):
    pr = [(R + r * math.cos(t), z + r + r * math.sin(t)) for t in [TAU * i / 7 for i in range(8)]]
    sspin(fr, 'k_crumb', x, y, pr, 18, 0.2); sspin(fr, top, x, y, [(R + (r + 0.0025) * math.cos(t), z + r + (r + 0.0025) * math.sin(t)) for t in [0.25 + 2.65 * i / 4 for i in range(5)]], 18, 0.2)
def knot(fr, x, y, z):
    P = [(x + (0.008 + 0.0042 * i) * math.cos(0.75 * i), y + (0.008 + 0.0042 * i) * math.sin(0.75 * i), z + 0.022 + 0.0011 * (10 - i)) for i in range(12)]
    spipe(fr, 'k_crust', P, 0.0155, 7); spipe(fr, 'k_cream', [(p[0], p[1], p[2] + 0.0125) for p in P[2:11]], 0.005, 5)
def loaf(fr, x, y, z, a=0.0, l=0.26, w=0.12, h=0.10, g='k_crust', seed=1):
    f = Frame(*fr((x, y, z)), math.atan2(fr.s, fr.c) + a); pillow(f, g, (0, 0, 0), l, w, h, seed, 10, 7)
    for k in range(3): u = l * (-0.24 + 0.24 * k); spipe(f, 'k_crumb', [(u - 0.022, -w * 0.30, h * 0.80), (u, 0, h * 1.00), (u + 0.022, w * 0.30, h * 0.80)], 0.0055, 5)
def cake(fr, x, y, z, g='k_choc', ice='k_cream', r=0.12):
    """A cake with a slice out of it: two layers and the icing's border."""
    n = 26; a0 = 0.55
    for (z0, z1, gg, rr) in ((0.0, 0.030, g, r), (0.030, 0.036, ice, r - 0.001), (0.036, 0.066, g, r), (0.066, 0.078, ice, r + 0.003)):
        for i in range(n):
            t0, t1 = a0 + (TAU - a0 - 0.05) * i / n, a0 + (TAU - a0 - 0.05) * (i + 1) / n; c0, s0, c1, s1 = math.cos(t0), math.sin(t0), math.cos(t1), math.sin(t1)
            pquad(fr, gg, (x + rr * c0, y + rr * s0, z + z0), (x + rr * c1, y + rr * s1, z + z0), (x + rr * c1, y + rr * s1, z + z1), (x + rr * c0, y + rr * s0, z + z1), [(c0, s0, 0), (c1, s1, 0), (c1, s1, 0), (c0, s0, 0)])
            ptri(fr, gg, ((x, y, z + z1), (x + rr * c0, y + rr * s0, z + z1), (x + rr * c1, y + rr * s1, z + z1)), [(0, 0, 1)] * 3)
        for t in (a0, TAU - 0.05): fr.quad2(gg, (x, y, z + z0), (x + rr * math.cos(t), y + rr * math.sin(t), z + z0), (x + rr * math.cos(t), y + rr * math.sin(t), z + z1), (x, y, z + z1))
    for i in range(12): t = a0 + 0.2 + (TAU - a0 - 0.4) * i / 11; q = fr((x + (r - 0.018) * math.cos(t), y + (r - 0.018) * math.sin(t), z + 0.084)); sball(ice if i % 2 else 'k_berry', q, 0.0105, seg=7, rings=4)
def tray(fr, x0, x1, y0, y1, z, g='k_dark'):
    bx(fr, g, x0, x1, y0, y1, z, z + 0.006, 0.002); [fr.box(g, (a, y0, z), (a + 0.006, y1, z + 0.018)) for a in (x0, x1 - 0.006)]; [fr.box(g, (x0, b, z), (x1, b + 0.006, z + 0.018)) for b in (y0, y1 - 0.006)]
def bake(fr, kind, x0, x1, y0, y1, z, seed=0):
    """A tray of one kind of pastry, set out by hand: rows, a little askew, a gap where some were sold."""
    R = random.Random(seed); tray(fr, x0, x1, y0, y1, z); z += 0.007
    px_, py_ = {'croissant': (0.150, 0.100), 'muffin': (0.100, 0.100), 'ring': (0.108, 0.108), 'knot': (0.118, 0.118), 'bun': (0.105, 0.105), 'loaf': (0.150, 0.29), 'cake': (0.28, 0.28)}[kind]
    nx, ny = max(1, int((x1 - x0 - 0.03) / px_)), max(1, int((y1 - y0 - 0.02) / py_))
    for i in range(nx):
        for j in range(ny):
            if kind not in ('cake', 'loaf') and R.random() < 0.10: continue
            x = 0.5 * (x0 + x1) + (i - (nx - 1) / 2) * px_ + R.uniform(-0.006, 0.006); y = 0.5 * (y0 + y1) + (j - (ny - 1) / 2) * py_ + R.uniform(-0.006, 0.006)
            if kind == 'croissant': croissant(fr, x, y, z, R.uniform(-0.25, 0.25))
            elif kind == 'muffin': muffin(fr, x, y, z, 'k_choc' if j % 2 else 'k_crust')
            elif kind == 'ring': ring_(fr, x, y, z, ('k_pink', 'k_choc', 'k_cream')[i % 3])
            elif kind == 'knot': knot(fr, x, y, z)
            elif kind == 'bun': bun(fr, x, y, z)
            elif kind == 'loaf': loaf(fr, x, y, z, 0.5 * math.pi + R.uniform(-0.05, 0.05), seed=i + seed)
            elif kind == 'cake': cake(fr, x, y, z, ('k_choc', 'k_crumb')[(i + seed) % 2], ('k_cream', 'k_pink')[(i + seed) % 2])
def paper_cup(fr, x, y, z, h=0.11, lid=True, n=16):
    r0, r1 = 0.030 * h / 0.11, 0.041 * h / 0.11
    sspin(fr, 'k_paper', x, y, [(0.0, z), (r0, z), (r1, z + h), (r1 + 0.002, z + h + 0.003)], n); sspin(fr, 'k_pine', x, y, [(r0 + (r1 - r0) * 0.25 + 0.0015, z + h * 0.25), (r0 + (r1 - r0) * 0.70 + 0.0015, z + h * 0.70)], n)
    if lid: sspin(fr, 'f_black', x, y, [(r1 + 0.003, z + h - 0.004), (r1 + 0.004, z + h + 0.006), (r1 - 0.004, z + h + 0.014), (0.0, z + h + 0.013)], n)
def cup_stack(fr, x, y, z, n=9, h=0.10):
    for k in range(n): zz = z + 0.012 * k; sspin(fr, 'k_paper', x, y, [(0.029, zz), (0.0395, zz + h), (0.0415, zz + h + 0.002), (0.0385, zz + h)] if k == n - 1 else [(0.0385, zz + h - 0.010), (0.0395, zz + h), (0.0415, zz + h + 0.002)] if k else [(0.0, zz), (0.029, zz), (0.0395, zz + h), (0.0415, zz + h + 0.002)], 14)
def china(fr, x, y, z, saucer=True, g='k_china'):
    if saucer: sspin(fr, g, x, y, [(0.0, z), (0.040, z), (0.072, z + 0.012), (0.071, z + 0.014), (0.0, z + 0.005)], 20); z += 0.006
    sspin(fr, g, x, y, [(0.0, z), (0.022, z), (0.034, z + 0.018), (0.041, z + 0.060), (0.0385, z + 0.060), (0.031, z + 0.020), (0.0, z + 0.012)], 20)
    spipe(fr, g, [(x + 0.038, y, z + 0.050), (x + 0.060, y, z + 0.046), (x + 0.056, y, z + 0.022), (x + 0.034, y, z + 0.020)], 0.0042, 6, 0.012)


# ------------------------------------------------------------------ machines
def screen(fr, cell, x, y, z, w, h, lean=0.25, g='f_printlit'):
    """A flat screen on a stalk, leaning back: a rounded black case, the picture, an edge of glass."""
    s, c = math.sin(lean), math.cos(lean); P = lambda u, v, d: (x + u, y + v * s - d * c, z + v * c + d * s)
    b = 0.012
    for (u0, u1, v0, v1, d0, d1, gg) in ((-w / 2 - b, w / 2 + b, -b, h + b, -0.022, 0.0, 'f_black'),):
        q = [P(u0, v0, d0), P(u1, v0, d0), P(u1, v1, d0), P(u0, v1, d0), P(u0, v0, d1), P(u1, v0, d1), P(u1, v1, d1), P(u0, v1, d1)]
        for (i, j, k, l) in ((0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)): fr.quad2(gg, q[i], q[j], q[k], q[l])
    printed(fr, cell, P(-w / 2, 0, 0.0012), P(w / 2, 0, 0.0012), P(w / 2, h, 0.0012), P(-w / 2, h, 0.0012), g)


def till(fr, x, y, z):
    """The pay point on a counter top. The customer is toward -y, the cashier toward +y."""
    b = Frame(*fr((x, y, z)), math.atan2(fr.s, fr.c)); r = Frame(*fr((x, y, z)), math.atan2(fr.s, fr.c) + math.pi)
    if M:
        bx(b, 'f_black', -0.21, 0.21, -0.10, 0.30, 0.0, 0.10, 0.008); b.cyl('f_black', (0, 0.05, 0.10), (0, 0.05, 0.30), 0.022, 12); screen(r, 's_pos', 0.0, -0.09, 0.20, 0.34, 0.24, 0.30)
    if F:
        bx(b, 'g_metal', -0.19, 0.19, 0.300, 0.304, 0.015, 0.085, 0.002); b.cyl('g_chrome', (0.0, 0.304, 0.05), (0.0, 0.310, 0.05), 0.010, 12)
        sspin(b, 'f_black', 0.0, 0.05, [(0.0, 0.10), (0.08, 0.10), (0.075, 0.112), (0.022, 0.118)], 20)
        bx(b, 'f_black', -0.085, 0.085, -0.075, -0.055, 0.22, 0.32, 0.004); py(b, 's_pay', -0.0765, -0.075, 0.075, 0.228, 0.312, -1, 'f_printlit', (0, 0, 1, 0.34)); b.cyl('f_black', (0, -0.05, 0.10), (0, -0.060, 0.24), 0.011, 8)
        # the card reader on its cradle, toward the customer
        c = Frame(*b((0.36, -0.20, 0.0)), math.atan2(b.s, b.c)); sspin(c, 'f_black', 0, 0, [(0.0, 0.0), (0.055, 0.0), (0.05, 0.010), (0.014, 0.014), (0.012, 0.06), (0.0, 0.06)], 16)
        prism(Frame(*c((0, 0, 0)), math.atan2(c.s, c.c) + 0.5 * math.pi), 'f_black', [(-0.085, 0.055), (0.085, 0.115), (0.078, 0.142), (-0.090, 0.080)], -0.041, 0.041, 0.007)
        printed(c, 's_pay', (-0.034, -0.030, 0.1025), (0.034, -0.030, 0.1025), (0.034, 0.073, 0.1395), (-0.034, 0.073, 0.1395), 'f_printlit'); printed(c, 'keypad', (-0.034, -0.082, 0.0835), (0.034, -0.082, 0.0835), (0.034, -0.034, 0.1010), (-0.034, -0.034, 0.1010))
        # receipt printer with its paper, scanner on a stand
        bx(b, 'f_black', -0.42, -0.28, -0.02, 0.18, 0.0, 0.13, 0.014); b.box('f_white', (-0.385, 0.04, 0.128), (-0.315, 0.042, 0.19)); b.box('g_neon_g', (-0.30, -0.022, 0.09), (-0.292, -0.020, 0.096))
        sspin(b, 'f_black', -0.33, -0.17, [(0.0, 0.0), (0.05, 0.0), (0.045, 0.012), (0.010, 0.016), (0.010, 0.14), (0.0, 0.14)], 14); prism(b, 'f_black', [(-0.365, 0.13), (-0.295, 0.13), (-0.300, 0.185), (-0.36, 0.185)], -0.21, -0.135, 0.010); b.box('g_neon_r', (-0.352, -0.2115, 0.145), (-0.308, -0.2105, 0.170))


def espresso_machine(fr, x, z, w=0.98):
    """Three groups under a chrome hood: side panels in walnut, a cup rail with warming cups, portafilters, steam arms, gauges, a drip tray."""
    f = Frame(*fr((x, 0.0, z)), math.atan2(fr.s, fr.c)); h = w / 2
    prof = [(-0.30, 0.10), (-0.30, 0.13), (-0.18, 0.15), (-0.16, 0.30), (-0.27, 0.36), (-0.29, 0.47), (-0.25, 0.50), (0.24, 0.50), (0.26, 0.46), (0.26, 0.10)]
    e = Frame(*f((0, 0, 0)), math.atan2(f.s, f.c) + 0.5 * math.pi)                            # (outline in depth: the frame's x is -> +y)
    if M:
        prism(e, 'g_brushed', prof, -h + 0.03, h - 0.03, 0.01)
        for s in (-1, 1): prism(e, WALN, [(p[0] * 1.03 + 0.0, p[1] + (0.012 if p[1] > 0.4 else -0.0)) for p in prof], *sorted((s * h, s * (h - 0.03))), 0.008)
        for ux in (-h + 0.08, h - 0.08):
            for uy in (-0.22, 0.20): sspin(f, 'f_black', ux, uy, [(0.0, 0.0), (0.028, 0.0), (0.024, 0.10), (0.0, 0.10)], 12)
    if F:
        bx(f, 'g_metal', -h + 0.05, h - 0.05, -0.315, -0.155, 0.130, 0.140, 0.003)
        for k in range(26): u = -h + 0.07 + (w - 0.14) * k / 25; f.box('f_black', (u - 0.006, -0.305, 0.1395), (u + 0.006, -0.17, 0.1415))
        for k in range(3):
            u = -0.29 + 0.29 * k
            sspin(f, 'g_chrome', u, -0.215, [(0.0, 0.290), (0.030, 0.290), (0.041, 0.300), (0.041, 0.335), (0.048, 0.345), (0.048, 0.372), (0.0, 0.375)], 22)
            sspin(f, 'g_chrome', u, -0.215, [(0.020, 0.252), (0.036, 0.262), (0.037, 0.292)], 20); spipe(f, 'f_black', [(u, -0.250, 0.278), (u, -0.305, 0.274), (u, -0.385, 0.262)], 0.0125, 10)
            for d in (-0.012, 0.012): spipe(f, 'g_chrome', [(u + d * 0.3, -0.215, 0.256), (u + d, -0.215, 0.246), (u + d, -0.215, 0.228)], 0.005, 6)
            if k != 1: china(f, u, -0.215, 0.1415, False)
            for b_ in range(4): sspin(Frame(*f((u - 0.045 + 0.03 * b_, -0.292, 0.43)), math.atan2(f.s, f.c)), 'g_chrome', 0, 0, [(0.0, -0.0)] * 2, 4); f.cyl('g_chrome' if b_ % 2 else 'k_china', (u - 0.045 + 0.03 * b_, -0.278, 0.42), (u - 0.045 + 0.03 * b_, -0.291, 0.42), 0.009, 12)
        for s in (-1, 1):
            u = s * (h - 0.075); spipe(f, 'g_chrome', [(u, -0.20, 0.36), (u, -0.30, 0.34), (u + s * 0.015, -0.33, 0.22), (u, -0.30, 0.165)], 0.0058, 8, 0.05); f.cyl('f_black', (u, -0.28, 0.425), (u, -0.315, 0.425), 0.021, 14); f.cyl(BRASS, (u, -0.315, 0.425), (u, -0.318, 0.425), 0.013, 12)
        for u in (-0.145, 0.145): f.cyl('g_chrome', (u, -0.270, 0.405), (u, -0.288, 0.405), 0.029, 20); f.cyl('k_china', (u, -0.288, 0.405), (u, -0.2895, 0.405), 0.024, 20); f.beam('g_neon_r', (u, -0.291, 0.405), (u + 0.012, -0.291, 0.418), 0.002)
        for (a, b_) in (((-h + 0.05, -0.24), (h - 0.05, -0.24)), ((-h + 0.05, 0.22), (h - 0.05, 0.22)), ((-h + 0.05, -0.24), (-h + 0.05, 0.22)), ((h - 0.05, -0.24), (h - 0.05, 0.22))): f.cyl('g_chrome', (a[0], a[1], 0.555), (b_[0], b_[1], 0.555), 0.006, 8)
        for ux in (-h + 0.05, 0.0, h - 0.05):
            for uy in (-0.24, 0.22): f.cyl('g_chrome', (ux, uy, 0.50), (ux, uy, 0.56), 0.005, 6)
        R = random.Random(5)
        for i in range(9):
            for j in range(4):
                if R.random() < 0.8: china(f, -0.38 + 0.094 * i + R.uniform(-0.004, 0.004), -0.17 + 0.105 * j, 0.502, False)
        letters(BRASS, 'GULL & GRAIN', 0.034, f, 0.0, -0.296, 0.447, 0.002)


def grinder(fr, x, y, z):
    f = Frame(*fr((x, y, z)), math.atan2(fr.s, fr.c))
    if M: bx(f, 'f_black', -0.085, 0.085, -0.11, 0.13, 0.0, 0.05, 0.012); bx(f, 'g_brushed', -0.07, 0.07, -0.03, 0.12, 0.05, 0.36, 0.02); sspin(f, 'k_smoke', 0, 0.045, [(0.045, 0.36), (0.055, 0.40), (0.085, 0.50), (0.088, 0.58), (0.0, 0.58)], 20)
    if F:
        sspin(f, 'f_black', 0, 0.045, [(0.091, 0.575), (0.091, 0.592), (0.03, 0.600), (0.0, 0.600)], 20); sspin(f, 'k_bean', 0, 0.045, [(0.0, 0.49), (0.080, 0.488), (0.050, 0.40), (0.0, 0.40)], 16)
        prism(Frame(*f((0, 0, 0)), math.atan2(f.s, f.c) + 0.5 * math.pi), 'g_chrome', [(-0.03, 0.26), (-0.10, 0.235), (-0.10, 0.205), (-0.03, 0.21)], -0.022, 0.022, 0.004); spipe(f, 'g_chrome', [(-0.045, -0.03, 0.15), (-0.045, -0.12, 0.145), (0.045, -0.12, 0.145), (0.045, -0.03, 0.15)], 0.005, 6, 0.02); f.box('g_lcd', (-0.03, -0.0315, 0.29), (0.03, -0.0305, 0.32))


def brewer(fr, x, y, z):
    """The coffee machine one serves oneself: a tall rounded case, a lit panel with the drinks, two spouts, a lit niche, a drip tray, a bean hopper."""
    f = Frame(*fr((x, y, z)), math.atan2(fr.s, fr.c))
    if M:
        slab(f, 'f_black', rounded(0.20, 0.25, 0.045), 0.0, 0.05, 0.008)
        for s in (-1, 1): slab(Frame(*f((s * 0.178, 0, 0)), math.atan2(f.s, f.c)), 'g_brushed', rounded(0.022, 0.25, 0.018), 0.05, 0.72, 0.004)
        bx(f, 'f_black', -0.158, 0.158, 0.0, 0.24, 0.05, 0.72, 0.004); bx(f, 'f_black', -0.158, 0.158, -0.245, 0.02, 0.38, 0.72, 0.012); py(f, 's_brew', -0.2465, -0.135, 0.135, 0.405, 0.700, -1, 'f_printlit', (0, 0, 1, 0.94))
        sspin(f, 'k_smoke', -0.075, 0.09, [(0.060, 0.72), (0.072, 0.86), (0.0, 0.86)], 18); sspin(f, 'k_smoke', 0.085, 0.09, [(0.060, 0.72), (0.072, 0.86), (0.0, 0.86)], 18)
    if F:
        for u in (-0.075, 0.085): sspin(f, 'k_bean', u, 0.09, [(0.0, 0.83), (0.066, 0.828), (0.058, 0.725), (0.0, 0.725)], 14); sspin(f, 'f_black', u, 0.09, [(0.075, 0.855), (0.075, 0.870), (0.0, 0.876)], 18)
        bx(f, 'g_metal', -0.14, 0.14, -0.235, -0.01, 0.050, 0.060, 0.003); [f.box('f_black', (-0.13 + 0.02 * k, -0.225, 0.0598), (-0.121 + 0.02 * k, -0.02, 0.0612)) for k in range(14)]
        bx(f, 'g_chrome', -0.055, 0.055, -0.165, -0.095, 0.315, 0.385, 0.008); [f.cyl('g_chrome', (d, -0.13, 0.285), (d, -0.13, 0.32), 0.007, 10) for d in (-0.022, 0.022)]
        strip_light(f, -0.14, 0.14, -0.03, 0.379); paper_cup(f, 0.0, -0.13, 0.061, 0.11, False); f.box('k_led', (-0.158, -0.2468, 0.392), (0.158, -0.2460, 0.396))


def cup_tower(fr, x, y, z):
    """Cups in three spring tubes, lids beside them."""
    f = Frame(*fr((x, y, z)), math.atan2(fr.s, fr.c))
    if M: slab(f, WALN, rounded(0.17, 0.11, 0.02), 0.0, 0.30, 0.006)
    if F:
        for k in range(3): sspin(f, 'g_chrome', -0.105 + 0.105 * k, 0, [(0.047, 0.298), (0.048, 0.306), (0.043, 0.306)], 20); cup_stack(f, -0.105 + 0.105 * k, 0, 0.21, 9)
        for k in range(3): [sspin(f, 'f_black', -0.105 + 0.105 * k, -0.17, [(0.043, 0.004 + 0.0075 * i), (0.044, 0.010 + 0.0075 * i), (0.036, 0.0115 + 0.0075 * i)] + ([(0.0, 0.0115 + 0.0075 * i)] if i == 8 else []), 16) for i in range(9)]


def pastry_case(fr, x0, x1, y0, y1, z0, z1, seed=0, curved=True, kinds=('croissant', 'knot', 'muffin', 'ring', 'bun', 'cake'), levels=2):
    """A lit glass case: a floor of stone, a bowed front pane, glass shelves on brass pins, trays with what was baked today."""
    n = 6; d = y1 - y0; Rr = min(0.20, d * 0.5)
    prof = [(y0, z0), (y0, z1 - Rr)] + [(y0 + Rr - Rr * math.cos(0.5 * math.pi * i / n), z1 - Rr + Rr * math.sin(0.5 * math.pi * i / n)) for i in range(1, n + 1)] + [(y1, z1)] if curved else [(y0, z0), (y0, z1), (y1, z1)]
    if M:
        for a, b in zip(prof[:-1], prof[1:]): fr.quad2('k_glass', (x0, a[0], a[1]), (x1, a[0], a[1]), (x1, b[0], b[1]), (x0, b[0], b[1]))
        for x in (x0, x1):
            for a, b in zip(prof[1:-1], prof[2:]): fr.tri('k_glass', (x, y1, z0), (x, a[0], a[1]), (x, b[0], b[1])); fr.tri('k_glass', (x, y1, z0), (x, b[0], b[1]), (x, a[0], a[1]))
            fr.tri('k_glass', (x, y1, z0), (x, y0, z0), (x, prof[1][0], prof[1][1])); fr.tri('k_glass', (x, y1, z0), (x, prof[1][0], prof[1][1]), (x, y0, z0))
        strip_light(fr, x0 + 0.02, x1 - 0.02, y1 - 0.05, z1 - 0.012, LED, 0.024); bx(fr, DARK, x0, x1, y1 - 0.075, y1, z1 - 0.012, z1 + 0.012, 0.003)
    if F:
        for x in (x0, x1): bx(fr, BRASS, x - 0.004, x + 0.004, y0 - 0.002, y0 + 0.008, z0, z1 - Rr, 0.001)
        m = max(1, int(round((x1 - x0) / 0.62))); w = (x1 - x0) / m; hh = (z1 - z0) / levels
        for l in range(levels):
            zz = z0 + 0.004 + hh * l; dd = 0.02 + 0.07 * l
            if l:
                bx(fr, 'k_glass', x0 + 0.01, x1 - 0.01, y0 + dd, y1 - 0.03, zz - 0.008, zz, 0.001); strip_light(fr, x0 + 0.02, x1 - 0.02, y0 + dd + 0.01, zz - 0.008, LED, 0.008)
                for x in (x0, x1): fr.cyl(BRASS, (x - 0.012 if x == x1 else x, 0.5 * (y0 + y1), zz - 0.014), (x if x == x1 else x + 0.012, 0.5 * (y0 + y1), zz - 0.014), 0.006, 8)
            for k in range(m):
                a, b = x0 + w * k + 0.02, x0 + w * (k + 1) - 0.02; kind = kinds[(k + l * m + seed) % len(kinds)]
                bake(fr, kind, a, b, y0 + dd + 0.045, y1 - 0.05, zz + 0.002, seed * 7 + l * 3 + k); ticket(fr, 's_card%d' % (1 + (k + l * m + seed) % 6), 0.5 * (a + b), y0 + dd + 0.024, zz, 0.085, 0.043)


# ------------------------------------------------------------------ the counters
KX0, KX1, KY0, KY1 = -23.20, -15.00, -5.40, -4.55          # the long counter: its front (KY0) toward the hall
KT = 1.04                                                  # its top over the floor
TILLS = (-15.95, -17.55)
def counter_base(fr, x0, x1, y0, y1, h, g=WALN, top=MARB, over=0.03):
    """A counter: a stone kick, fluted walnut, a brass line, a stone top with a shadow gap and light under its edge."""
    if M:
        bx(fr, STONE, x0 + 0.03, x1 - 0.03, y0 + 0.05, y1, 0.0, 0.11, 0.004); bx(fr, g, x0 + 0.01, x1 - 0.01, y0 + 0.03, y1, 0.11, h - 0.07, 0.003)
        flutes(fr, g, x0 + 0.02, x1 - 0.02, y0 + 0.030, 0.13, h - 0.10); bx(fr, DARK, x0 + 0.02, x1 - 0.02, y0 + 0.045, y1, h - 0.07, h - 0.036, 0.0)
        worktop(fr, top, x0 - over, x1 + over, y0 - over, y1, h); strip_light(fr, x0 + 0.03, x1 - 0.03, y0 + 0.020, h - 0.037)
        for (xx, s) in ((x0 + 0.010, 1), (x1 - 0.010, -1)): e = Frame(*fr((xx, 0.0, 0.0)), math.atan2(fr.s, fr.c) - s * 0.5 * math.pi); flutes(e, g, *( (-y1 + 0.02, -y0 - 0.04) if s > 0 else (y0 + 0.04, y1 - 0.02)), 0.0, 0.13, h - 0.10)
    if F: bx(fr, BRASS, x0 + 0.008, x1 - 0.008, y0 + 0.006, y0 + 0.030, 0.112, 0.128, 0.003); bx(fr, BRASS, x0 + 0.008, x1 - 0.008, y0 + 0.006, y0 + 0.030, h - 0.100, h - 0.088, 0.003)


def coffee_counter():
    fr = S0k; x0, x1, y0, y1 = KX0, KX1, KY0, KY1
    counter_base(fr, x0, x1, y0, y1, KT); kcol(fr, (x0 - 0.03, y0 - 0.03, 0.0), (x1 + 0.03, y1, 1.42))
    # from the west: the pastry case, the place where cups are handed over, two tills
    px0, px1 = x0 + 0.12, x0 + 3.02
    pastry_case(fr, px0, px1, y0 + 0.05, y1 - 0.06, KT, KT + 0.46, 1)
    hx = px1 + 1.0
    if M: bx(fr, WALN, hx - 0.52, hx + 0.52, y0 + 0.16, y0 + 0.60, KT, KT + 0.030, 0.006)
    if F:
        for k, u in enumerate((-0.36, -0.20, 0.02)): paper_cup(fr, hx + u, y0 + 0.36 + 0.05 * (k % 2), KT + 0.030, (0.11, 0.13, 0.11)[k])
        china(fr, hx + 0.28, y0 + 0.36, KT + 0.030); sspin(fr, 'k_bean', hx + 0.28, y0 + 0.36, [(0.036, KT + 0.082), (0.0, KT + 0.082)], 18)
        bx(fr, DARK, hx + 0.70, hx + 0.95, y0 + 0.22, y0 + 0.235, KT, KT + 0.36, 0.004); py(fr, 's_promo1', y0 + 0.219, hx + 0.71, hx + 0.94, KT + 0.03, KT + 0.335); bx(fr, WALN, hx + 0.67, hx + 0.98, y0 + 0.18, y0 + 0.28, KT, KT + 0.025, 0.005)
        # a jar for tips, a small plant in a glazed pot
        sspin(fr, 'k_glass', hx - 0.68, y0 + 0.30, [(0.045, KT), (0.050, KT + 0.02), (0.050, KT + 0.11), (0.040, KT + 0.125)], 18); [sspin(fr, BRASS, hx - 0.68 + 0.02 * math.cos(2.1 * k), y0 + 0.30 + 0.02 * math.sin(2.1 * k), [(0.0, KT + 0.004 + 0.004 * k), (0.011, KT + 0.004 + 0.004 * k), (0.011, KT + 0.006 + 0.004 * k), (0.0, KT + 0.006 + 0.004 * k)], 10) for k in range(9)]
    for t in TILLS: till(fr, t, y0 + 0.36, KT)
    if M:           # sweets before the tills: a rack of dark steel hung on the counter's front, at the hand's height
        for (a, b) in ((TILLS[1] - 0.62, TILLS[1] + 0.10), (TILLS[0] - 0.85, TILLS[0] - 0.30)):
            bx(fr, DARK, a, b, y0 - 0.035, y0 - 0.027, 0.34, 0.92, 0.002)
            for zz in (0.36, 0.55, 0.74): bx(fr, DARK, a, b, y0 - 0.125, y0 - 0.03, zz - 0.006, zz, 0.002); bx(fr, BRASS, a, b, y0 - 0.129, y0 - 0.123, zz - 0.006, zz + 0.030, 0.001); goods('rack', fr, a + 0.02, b - 0.02, y0 - 0.12, zz, 0.075, 0.16)
    if F:
        fr2 = S0k
        for t in TILLS: bx(fr2, STONE, t - 0.30, t + 0.10, y0 + 0.02, y0 + 0.17, KT, KT + 0.008, 0.003)      # the place to put things down
    kcol(fr, (TILLS[1] - 0.62, y0 - 0.13, 0.30), (TILLS[1] + 0.10, y0, 0.95)); kcol(fr, (TILLS[0] - 0.85, y0 - 0.13, 0.30), (TILLS[0] - 0.30, y0, 0.95))


S0k = Frame(0.0, 0.0, FL, 0.0)
def back_bar():
    """Behind the counter, on the party wall: cabinets under a stone top, green tiles, the espresso machine, two grinders, shelves of
    cups and coffee, the locked cabinet behind the tills, the lit menu boards."""
    fr = Frame(0.0, NY, FL, 0.0); x0, x1, d, h = -23.40, -14.95, 0.66, 0.94
    if M:
        bx(fr, STONE, x0, x1, -d + 0.08, 0.0, 0.0, 0.10, 0.003); bx(fr, DARK, x0, x1, -d + 0.04, 0.0, 0.10, h - 0.04, 0.002); worktop(fr, MARB, x0 - 0.02, x1 + 0.0, -d, 0.0, h)
        bx(fr, TILE, x0, -17.05, -0.022, 0.0, h, 2.16, 0.0); bx(fr, WALN, x0 - 0.02, x1, -0.05, 0.0, 2.16, CEIL - FL, 0.004)
        for k in range(4):                                                                  # the menu boards: lit, in one black frame
            u = -22.55 + 0.60 * k; bx(fr, "f_black", u - 0.29, u + 0.29, -0.075, -0.022, 1.62, 2.44, 0.006); py(fr, "s_menu%d" % (k + 1), -0.0765, u - 0.265, u + 0.265, 1.635, 2.425, -1, "f_printlit")
        # the cabinet for what is kept locked: sliding panels of smoked glass, dark inside
        bx(fr, WALN, -17.02, x1, -0.42, 0.0, h + 0.02, 2.16, 0.008); bx(fr, DARK, -16.96, x1 - 0.06, -0.43, -0.40, h + 0.10, 2.10, 0.004)
        for (a, z) in ((-19.65, 1.42), (-19.65, 1.80)): bx(fr, WALN, a, -17.15, -0.27, -0.02, z, z + 0.032, 0.005); strip_light(fr, a + 0.03, -17.18, -0.24, z)
    n = 9; w = (x1 - x0) / n
    if F:
        for k in range(n):                                                                  # the cabinets' doors: a gap round each, a brass pull; two of glass with bottles behind
            a, b = x0 + w * k + 0.006, x0 + w * (k + 1) - 0.006
            if k in (3, 4):
                for (u0, u1, v0, v1) in ((a, b, 0.115, 0.155), (a, b, 0.845, 0.885), (a, a + 0.04, 0.155, 0.845), (b - 0.04, b, 0.155, 0.845)): bx(fr, 'f_black', u0, u1, -d + 0.015, -d + 0.04, v0, v1, 0.004)
                fr.quad2('k_glass', (a + 0.04, -d + 0.02, 0.155), (b - 0.04, -d + 0.02, 0.155), (b - 0.04, -d + 0.02, 0.845), (a + 0.04, -d + 0.02, 0.845)); strip_light(fr, a + 0.05, b - 0.05, -d + 0.038, 0.84, LEDC)
            else: bx(fr, WALN, a, b, -d + 0.018, -d + 0.04, 0.115, 0.885, 0.004)
            m = 0.5 * (a + b); fr.cyl(BRASS, (m - 0.09, -d - 0.012, 0.80), (m + 0.09, -d - 0.012, 0.80), 0.0055, 8); [fr.cyl(BRASS, (m + s * 0.075, -d + 0.02, 0.80), (m + s * 0.075, -d - 0.012, 0.80), 0.004, 6) for s in (-1, 1)]
        for k in range(3): u = -16.96 + 0.65 * k; bx(fr, 'k_smoke', u + 0.01, u + 0.64, -0.438 - 0.006 * (k % 2), -0.432, h + 0.11, 2.09, 0.002); fr.cyl(BRASS, (u + 0.05, -0.452, 1.45), (u + 0.05, -0.452, 1.70), 0.006, 8)
        bx(fr, 'k_dark', -16.35, -15.95, -0.456, -0.446, 1.78, 1.98, 0.002); py(fr, 's_age', -0.4565, -16.34, -15.96, 1.79, 1.97)
        # bags of coffee, jars, cups on the two shelves
        R = random.Random(3)
        for i in range(11):
            u = -19.52 + 0.125 * i; c = 1 + i % 3; z = 1.452
            prism(Frame(*fr((u, -0.14, 0)), 0.5 * math.pi), ('k_pine', 'k_clay', 'k_oat')[c - 1], [(-0.036, z), (0.036, z), (0.030, z + 0.17), (0.006, z + 0.205), (-0.006, z + 0.205), (-0.030, z + 0.17)], -0.052, 0.052, 0.006); py(fr, 's_bag%d' % c, -0.1775, u - 0.048, u + 0.048, z + 0.02, z + 0.145)
        for i in range(7): u = -18.02 + 0.125 * i; sspin(fr, 'k_glass', u, -0.14, [(0.046, 1.452), (0.048, 1.46), (0.048, 1.585), (0.040, 1.60)], 18); sspin(fr, ('k_bean', 'k_oat', 'k_choc', 'k_crumb')[i % 4], u, -0.14, [(0.0, 1.455), (0.044, 1.455), (0.044, 1.54 + 0.01 * (i % 3)), (0.0, 1.55 + 0.01 * (i % 3))], 16); sspin(fr, WALN, u, -0.14, [(0.043, 1.598), (0.046, 1.602), (0.046, 1.618), (0.0, 1.622)], 16)
        for i in range(18):
            if R.random() < 0.88: u = -19.50 + 0.10 * i; china(fr, u, -0.10, 1.832, False); (china(fr, u, -0.19, 1.832, False) if R.random() < 0.7 else None); (china(fr, u, -0.10, 1.893, False) if i % 3 == 0 else None)
        for u in (-17.55, -17.32): sspin(fr, 'k_clay' if u < -17.4 else 'k_pine', u, -0.14, [(0.0, 1.832), (0.050, 1.832), (0.062, 1.90), (0.066, 1.935), (0.058, 1.935), (0.0, 1.925)], 20); fern(fr, u, -0.14, 1.92, 0.16, 11 if u < -17.4 else 14)
        # a sink with its tap, a folded cloth, a knock box
        bx(fr, 'g_metal', -18.78, -18.34, -0.50, -0.16, h - 0.002, h + 0.004, 0.002); bx(fr, 'g_steel', -18.75, -18.37, -0.47, -0.19, h + 0.0035, h + 0.0045, 0.0); spipe(fr, 'g_chrome', [(-18.56, -0.12, h), (-18.56, -0.12, h + 0.30), (-18.56, -0.30, h + 0.30), (-18.56, -0.30, h + 0.22)], 0.011, 10, 0.07); fr.cyl('g_chrome', (-18.48, -0.12, h), (-18.48, -0.12, h + 0.05), 0.012, 10)
        sspin(fr, 'f_black', -19.72, -0.36, [(0.0, h), (0.075, h), (0.075, h + 0.10), (0.068, h + 0.10), (0.066, h + 0.03), (0.0, h + 0.03)], 20); fr.cyl(WALN, (-19.79, -0.36, h + 0.085), (-19.65, -0.36, h + 0.085), 0.011, 10); pillow(fr, 'f_cloth_w', (-18.12, -0.36, h), 0.24, 0.16, 0.03, 8, 6, 5)
        for k in range(3): sspin(fr, 'g_chrome', -22.98 + 0.13 * k, -0.40, [(0.0, h), (0.045, h), (0.048, h + 0.05), (0.038, h + 0.10 + 0.01 * k), (0.041, h + 0.12 + 0.01 * k), (0.037, h + 0.12 + 0.01 * k), (0.0, h + 0.04)], 20); spipe(fr, 'g_chrome', [(-22.98 + 0.13 * k, -0.355, h + 0.10), (-22.98 + 0.13 * k, -0.315, h + 0.09), (-22.98 + 0.13 * k, -0.315, h + 0.03), (-22.98 + 0.13 * k, -0.355, h + 0.03)], 0.004, 6, 0.02)
        sspin(fr, WALN, -17.38, -0.42, [(0.0, h)] * 2, 6)
    espresso_machine(Frame(0.0, NY - 0.34, FL, 0.0), -21.55, h); grinder(fr, -20.72, -0.34, h); grinder(fr, -20.44, -0.34, h)
    radio(fr, -17.55, -0.30, h)
    kcol(fr, (x0 - 0.02, -d, 0.0), (x1, 0.0, h)); kcol(fr, (-17.02, -0.42, h), (x1, 0.0, 2.16)); kcol(fr, (x0, -0.36, h), (-17.02, 0.0, 2.16))


def fern(fr, x, y, z, s, seed, g='k_leaf'):
    """A small house plant: leaves of three pieces that arch over."""
    R = random.Random(seed)
    for k in range(18):
        a = 2.4 * k + R.uniform(-0.3, 0.3); L = s * R.uniform(0.7, 1.15); w = s * R.uniform(0.10, 0.16); up = R.uniform(0.35, 1.0); c, q = math.cos(a), math.sin(a)
        P = [(0.0, 0.0), (0.38 * L, 0.55 * up * L), (0.75 * L, 0.68 * up * L), (1.05 * L, 0.45 * up * L)]; W = (0.25 * w, w, 0.8 * w, 0.0)
        for i in range(3):
            (r0, h0), (r1, h1) = P[i], P[i + 1]; A = lambda r, h, o: (x + r * c - o * q, y + r * q + o * c, z + h); n = (-(h1 - h0) * c, -(h1 - h0) * q, r1 - r0)
            pquad(fr, g, A(r0, h0, -W[i]), A(r0, h0, W[i]), A(r1, h1, W[i + 1]), A(r1, h1, -W[i + 1]), [n] * 4); m = tuple(-v for v in n); pquad(fr, g, A(r0, h0 - 0.0006, -W[i]), A(r0, h0 - 0.0006, W[i]), A(r1, h1 - 0.0006, W[i + 1]), A(r1, h1 - 0.0006, -W[i + 1]), [m] * 4)


def radio(fr, x, y, z):
    """The shop's radio (its sound: station_detail.cpp): a walnut case with rounded ends, cloth, a dial, two knobs."""
    if F:
        slab(Frame(*fr((x, y, z)), 0.0), WALN, rounded(0.17, 0.06, 0.03), 0.0, 0.17, 0.006); bx(fr, 'k_oat', x - 0.14, x + 0.03, y - 0.064, y - 0.058, z + 0.025, z + 0.145, 0.002)
        [fr.box(BRASS, (x - 0.135, y - 0.066, z + 0.035 + 0.0145 * k), (x + 0.025, y - 0.0635, z + 0.038 + 0.0145 * k)) for k in range(8)]
        fr.box('g_neon_y', (x + 0.045, y - 0.0625, z + 0.095), (x + 0.145, y - 0.0610, z + 0.135)); [fr.cyl(BRASS, (x + 0.07 + 0.05 * k, y - 0.060, z + 0.055), (x + 0.07 + 0.05 * k, y - 0.080, z + 0.055), 0.016, 16) for k in range(2)]
        fr.cyl('g_chrome', (x + 0.12, y + 0.03, z + 0.17), (x + 0.20, y + 0.03, z + 0.46), 0.003, 5); SOUNDS.append(('radio',) + tuple(fr((x, y, z + 0.1))))


def soffit():
    """Over the counter: a box of walnut hung from the deck, light along its lower edge, the name in brass, five glass pendants."""
    fr = S0k; x0, x1, y0, y1, z0, z1 = -23.40, -14.95, -5.75, -4.55, 2.56, 3.02
    if M:
        bx(fr, WALN, x0, x1, y0, y0 + 0.03, z0, z1, 0.006); bx(fr, WALN, x0, x1, y1 - 0.03, y1, z0, z1, 0.006); bx(fr, WALN, x0, x0 + 0.03, y0, y1, z0, z1, 0.006); bx(fr, WALN, x1 - 0.03, x1, y0, y1, z0, z1, 0.006); fbx(fr, DARK, x0 + 0.03, x1 - 0.03, y0 + 0.03, y1 - 0.03, z0 + 0.05, z0 + 0.07)
        strip_light(fr, x0 + 0.05, x1 - 0.05, y0 + 0.06, z0 + 0.05, LED, 0.03); strip_light(fr, x0 + 0.05, x1 - 0.05, y1 - 0.06, z0 + 0.05, LED, 0.03)
        letters('k_sign', 'GULL & GRAIN', 0.23, fr, -20.75, y0 - 0.018, z0 + 0.085, 0.016); letters('k_sign', 'PAY', 0.23, fr, 0.5 * (TILLS[0] + TILLS[1]) + 0.35, y0 - 0.018, z0 + 0.085, 0.016)
    if F: bx(fr, BRASS, x0 - 0.004, x1 + 0.004, y0 - 0.006, y0 + 0.004, z0 - 0.006, z0 + 0.010, 0.002)
    for x in (-22.3, -20.9, -19.5, -18.3): glass_pendant(x, -5.10, FL + 2.02, z0 + FL + 0.05)


def glass_pendant(x, y, z, top):
    """A dome of smoked glass on a brass neck, the bulb's light in it."""
    f = Frame(x, y, z, 0.0)
    if M: sspin(f, 'k_smoke', 0, 0, [(0.135, 0.0), (0.130, 0.06), (0.100, 0.13), (0.050, 0.17), (0.026, 0.18)], 24); sspin(f, 'k_smoke', 0, 0, [(0.026, 0.178), (0.048, 0.168), (0.098, 0.128), (0.128, 0.06), (0.133, 0.0)], 24); sball(BULB, f((0, 0, 0.075)), 0.034, seg=12, rings=8); f.cyl('f_black', (0, 0, 0.23), (0, 0, top - z), 0.004, 6)
    if F: sspin(f, BRASS, 0, 0, [(0.0, 0.10), (0.017, 0.10), (0.017, 0.17), (0.028, 0.176), (0.026, 0.21), (0.010, 0.235), (0.0, 0.235)], 18); sspin(f, BRASS, 0, 0, [(0.136, -0.002), (0.139, 0.0), (0.136, 0.004)], 24); sspin(Frame(x, y, top, 0.0), BRASS, 0, 0, [(0.05, 0.0), (0.045, -0.018), (0.0, -0.022)], 18)


def queue_unit():
    """Between the queue and the hall: a low unit of dark steel with walnut ends, small things for the way to the till on both sides."""
    x0, x1, y = -20.5, -17.0, -7.62; fr = Frame(0.0, y, FL, 0.0); h = 1.02
    if M:
        bx(fr, STONE, x0 + 0.04, x1 - 0.04, -0.18, 0.18, 0.0, 0.09, 0.004); bx(fr, DARK, x0 + 0.02, x1 - 0.02, -0.012, 0.012, 0.09, h, 0.002); bx(fr, WALN, x0 - 0.02, x1 + 0.02, -0.24, 0.24, h, h + 0.035, 0.008)
        for x in (x0, x1): bx(fr, WALN, x - 0.02, x + 0.02, -0.23, 0.23, 0.0, h, 0.006)
        for s in (-1, 1):
            f = Frame(0.0, y, FL, 0.0 if s < 0 else math.pi); a, b = (x0, x1) if s < 0 else (-x1, -x0)
            for l, z in enumerate((0.13, 0.42, 0.71)):
                bx(f, DARK, a + 0.02, b - 0.02, -0.21, -0.012, z - 0.014, z, 0.003); strip_light(f, a + 0.04, b - 0.04, -0.17, z - 0.0145 if l else z - 0.013); goods('snacks' if l < 2 else 'rack', f, a + 0.05, b - 0.05, -0.20, z, 0.17, 0.26)
    if F:
        for s in (-1, 1):
            f = Frame(0.0, y, FL, 0.0 if s < 0 else math.pi); a, b = (x0, x1) if s < 0 else (-x1, -x0)
            for l, z in enumerate((0.13, 0.42, 0.71)): price_rail(f, a + 0.02, b - 0.02, -0.213, z, l)
        for u in (x0 + 0.45, x0 + 1.75, x1 - 0.45):                                                  # small pots on its top, a tray of fruit
            sspin(fr, 'k_clay' if u < -19 else 'k_pine', u, 0.0, [(0.0, h + 0.035), (0.075, h + 0.035), (0.095, h + 0.15), (0.100, h + 0.155), (0.090, h + 0.16), (0.085, h + 0.13), (0.0, h + 0.13)], 22); fern(fr, u, 0.0, h + 0.13, 0.24, int(-u * 10))
    kcol(fr, (x0 - 0.02, -0.24, 0.0), (x1 + 0.02, 0.24, h + 0.05))
    if F: g = Frame(-21.15, -6.9, FL, 0.0); printed(g, 's_wait', (-0.30, -0.30, 0.0022), (0.30, -0.30, 0.0022), (0.30, 0.30, 0.0022), (-0.30, 0.30, 0.0022))


def price_rail(fr, x0, x1, y, z, seed=0, h=0.034):
    """The ticket rail on a shelf's edge: a clear strip in a steel lip, prices behind it every 13 cm."""
    bx(fr, 'k_dark', x0, x1, y - 0.004, y + 0.004, z - h - 0.004, z + 0.002, 0.001)
    n = max(1, int(round((x1 - x0) / 1.04))); w = (x1 - x0) / n
    for k in range(n): py(fr, 's_tags' if (k + seed) % 2 else 's_tags2', y - 0.0052, x0 + w * k, x0 + w * (k + 1), z - h, z, -1)


# ------------------------------------------------------------------ the hall
GOND = ((-21.75, 'grocery', 'snacks'), (-18.55, 'snacks', 'snacks'), (-15.35, 'grocery', 'auto')); GY0, GY1 = -19.05, -12.05
def gondola_(x, west, east):
    """A low double shelf along y: walnut ends with rounded shoulders, black shelves with light under each, a top one can look over."""
    c = Frame(x, 0.0, FL, 0.0); lv = ((0.15, 0.44), (0.50, 0.38), (0.82, 0.33), (1.12, 0.27)); hh = 1.36
    if M:
        bx(c, STONE, -0.40, 0.40, GY0 + 0.05, GY1 - 0.05, 0.0, 0.11, 0.004); bx(c, DARK, -0.012, 0.012, GY0 + 0.03, GY1 - 0.03, 0.11, hh - 0.06, 0.002)
        for y, s in ((GY0, 1), (GY1 - 0.045, 1)): prism(c, WALN, [(-0.47, 0.0), (0.47, 0.0), (0.47, 1.14)] + arc(0.37, 1.14, 0.10, 0, 90, 5)[1:] + [(0.33, 1.24), (0.29, hh)] + [(-0.29, hh), (-0.33, 1.24)] + arc(-0.37, 1.14, 0.10, 90, 180, 5) + [], y, y + 0.045, 0.006)
        for side, kind in (('W', west), ('E', east)):
            f = Frame(x, 0.0, FL, -0.5 * math.pi if side == 'W' else 0.5 * math.pi); a, b = (-GY1 + 0.05, -GY0 - 0.05) if side == 'W' else (GY0 + 0.05, GY1 - 0.05)
            for l, (z, d) in enumerate(lv):
                bx(f, DARK, a, b, -d, -0.012, z - 0.022, z, 0.003)
                if l: strip_light(f, a + 0.02, b - 0.02, -d + 0.03, z - 0.0225)
                goods(kind, f, a + 0.03, b - 0.03, -d + 0.010, z, d - 0.05, (0.31, 0.28, 0.26, 0.24)[l])
    if F:
        for side in 'WE':
            f = Frame(x, 0.0, FL, -0.5 * math.pi if side == 'W' else 0.5 * math.pi); a, b = (-GY1 + 0.05, -GY0 - 0.05) if side == 'W' else (GY0 + 0.05, GY1 - 0.05)
            for l, (z, d) in enumerate(lv): price_rail(f, a, b, -d - 0.004, z, l)
            for k in range(1, 6): u = a + (b - a) * k / 6; [bx(f, DARK, u - 0.014, u + 0.014, -0.030, -0.010, 0.12, hh - 0.07, 0.003)]
    # both ends: three shelves of one thing on offer, a card over it
    for (y, side, k) in ((GY0, 'S', 0), (GY1, 'N', 1)):
        f = at(x, y, side); d = 0.30
        if M:
            bx(f, STONE, -0.36, 0.36, -d + 0.03, 0.0, 0.0, 0.10, 0.003)
            for z in (0.13, 0.48, 0.80): bx(f, DARK, -0.38, 0.38, -d, 0.0, z - 0.020, z, 0.003); goods('endcap', f, -0.35, 0.35, -d + 0.01, z, d - 0.05, 0.29)
            for s in (-1, 1): bx(f, DARK, s * 0.385 - 0.006, s * 0.385 + 0.006, -d, 0.0, 0.0, 1.06, 0.002)
        if F:
            for l, z in enumerate((0.13, 0.48, 0.80)): price_rail(f, -0.38, 0.38, -d - 0.004, z, l)
            bx(f, 'k_dark', -0.135, 0.135, -0.016, -0.004, 1.02, 1.345, 0.003); py(f, 's_promo%d' % (1 + int(abs(x) + k) % 4), -0.0168, -0.12, 0.12, 1.025, 1.340)
        kcol(f, (-0.39, -d, 0.0), (0.39, 0.0, 1.06))
    kcol(c, (-0.47, GY0, 0.0), (0.47, GY1, hh))


def fridge_wall():
    """Six pairs of glass doors along the west wall: black frames, white lit insides, five shelves of bottles and cans, a walnut head with the name."""
    fr = at(WX, 0.0, 'E'); y0, w, n, d, h = -21.45, 2.02, 6, 0.74, 2.14                      # (in the frame: x is the world's y)
    x0, x1 = y0, y0 + w * n
    if M:
        bx(fr, 'f_black', x0, x1, -d + 0.05, 0.0, 0.0, 0.13, 0.004); bx(fr, 'f_black', x0, x1, -d + 0.05, 0.0, h - 0.10, h, 0.004); fbx(fr, 'g_fridge', x0 + 0.02, x1 - 0.02, -0.06, -0.02, 0.13, h - 0.10)
        bx(fr, WALN, x0 - 0.03, x1 + 0.03, -d - 0.02, 0.0, h, CEIL - FL - 0.02, 0.006); strip_light(fr, x0, x1, -d + 0.02, h - 0.001, LED, 0.02)
        letters('k_sign', 'CHILLED', 0.27, fr, x0 + 3.4, -d - 0.030, h + 0.36, 0.014); letters('k_sign', 'WATER   JUICE   SODA', 0.12, fr, x0 + 8.0, -d - 0.030, h + 0.42, 0.010)
        for k in range(n + 1): u = x0 + w * k; bx(fr, 'f_black', u - 0.022, u + 0.022, -d + 0.03, 0.0, 0.0, h, 0.004)
        for k in range(n):
            a, b = x0 + w * k + 0.022, x0 + w * (k + 1) - 0.022
            for s in (a + 0.012, b - 0.012): fr.box(LEDC, (s - 0.010, -d + 0.075, 0.16), (s + 0.010, -d + 0.095, h - 0.12))
            for l in range(5):
                z = 0.165 + 0.365 * l; bx(fr, 'g_white', a + 0.015, b - 0.015, -d + 0.12, -0.06, z - 0.014, z, 0.003); goods('fridge', fr, a + 0.03, b - 0.03, -d + 0.125, z, 0.52, 0.32)
            for j in range(2): u0, u1 = a + (b - a) * 0.5 * j + 0.004, a + (b - a) * 0.5 * (j + 1) - 0.004; fr.quad2('k_glass', (u0 + 0.04, -d + 0.020, 0.18), (u1 - 0.04, -d + 0.020, 0.18), (u1 - 0.04, -d + 0.020, h - 0.14), (u0 + 0.04, -d + 0.020, h - 0.14)); [bx(fr, 'f_black', p, q, -d, -d + 0.034, r, t, 0.005) for (p, q, r, t) in ((u0, u1, 0.135, 0.18), (u0, u1, h - 0.14, h - 0.10), (u0, u0 + 0.042, 0.18, h - 0.14), (u1 - 0.042, u1, 0.18, h - 0.14))]
    if F:
        for k in range(n):
            a, b = x0 + w * k + 0.022, x0 + w * (k + 1) - 0.022; m = 0.5 * (a + b)
            for s in (-1, 1): u = m + s * 0.030; fr.cyl(STEEL, (u, -d - 0.042, 0.78), (u, -d - 0.042, 1.52), 0.0095, 12); [fr.cyl(STEEL, (u, -d, z), (u, -d - 0.042, z), 0.006, 8) for z in (0.84, 1.46)]
            for l in range(5): price_rail(fr, a + 0.015, b - 0.015, -d + 0.114, 0.165 + 0.365 * l, l + k, 0.030)
            for q in range(6): bx(fr, 'k_dark', a + 0.03, b - 0.03, -d + 0.042, -d + 0.052, 0.022 + 0.017 * q, 0.031 + 0.017 * q, 0.001)
            bx(fr, 'f_black', m - 0.06, m + 0.06, -d + 0.012, -d + 0.03, h - 0.078, h - 0.022, 0.003); py(fr, 's_temp', -d + 0.0112, m - 0.045, m + 0.045, h - 0.074, h - 0.028, -1, 'f_printlit')
    kcol(fr, (x0 - 0.03, -d - 0.02, 0.0), (x1 + 0.03, 0.0, h))


def kitchen_wall():
    """The south wall: fluted panels, a counter with two coffee machines one serves oneself, milk and sugar, a case of pastries, a warm case of rolls."""
    fr = at(0.0, SY, 'N'); X = lambda x: -x                          # (in the frame x runs west: the world's -x)
    a, b, d, h = X(-17.75), X(-24.55), 0.72, 0.94
    if M:
        bx(fr, STONE, a + 0.03, b, -d + 0.07, 0.0, 0.0, 0.10, 0.003); bx(fr, DARK, a + 0.01, b, -d + 0.03, 0.0, 0.10, h - 0.04, 0.002); worktop(fr, MARB, a - 0.02, b, -d - 0.02, 0.0, h)
        bx(fr, TILE, a, b, -0.020, 0.0, h, 1.86, 0.0); fbx(fr, DARK, a, b, -0.014, 0.0, 1.86, CEIL - FL); slats(fr, WALN, a, b, -0.050, -0.014, 1.88, CEIL - FL, 0.085, 0.045); bx(fr, WALN, a, b, -0.30, 0.0, 1.84, 1.88, 0.005); strip_light(fr, a + 0.03, b - 0.03, -0.27, 1.84)
        letters('k_sign', 'BAKERY + KITCHEN', 0.25, fr, 0.5 * (a + b), -0.062, 2.42, 0.016)
        n = 8; w = (b - a) / n
        for k in range(n): bx(fr, WALN, a + w * k + 0.005, a + w * (k + 1) - 0.005, -d + 0.008, -d + 0.03, 0.115, h - 0.075, 0.004)
    if F:
        n = 8; w = (b - a) / n
        for k in range(n): m = a + w * (k + 0.5); fr.cyl(BRASS, (m - 0.10, -d - 0.020, 0.79), (m + 0.10, -d - 0.020, 0.79), 0.0055, 8); [fr.cyl(BRASS, (m + s * 0.085, -d + 0.01, 0.79), (m + s * 0.085, -d - 0.020, 0.79), 0.004, 6) for s in (-1, 1)]
    for x in (-23.85, -23.25): brewer(fr, X(x), -0.34, h)
    cup_tower(fr, X(-22.72), -0.30, h)
    if F:           # milk and sugar: glass bottles in a steel tray of ice, jars, wooden stirrers, napkins
        u = X(-22.10); bx(fr, 'g_metal', u - 0.17, u + 0.17, -0.42, -0.20, h, h + 0.055, 0.006)
        for k in range(3): sspin(fr, 'k_milk' if k < 2 else 'k_crumb', u - 0.10 + 0.10 * k, -0.31, [(0.0, h + 0.02), (0.036, h + 0.02), (0.038, h + 0.15), (0.016, h + 0.19), (0.016, h + 0.21), (0.0, h + 0.21)], 18); sspin(fr, BRASS, u - 0.10 + 0.10 * k, -0.31, [(0.018, h + 0.205), (0.018, h + 0.222), (0.0, h + 0.224)], 14)
        for k in range(2): sspin(fr, 'k_glass', u - 0.27, -0.24 - 0.13 * k, [(0.042, h), (0.044, h + 0.10), (0.034, h + 0.115)], 18); sspin(fr, ('k_milk', 'k_crumb')[k], u - 0.27, -0.24 - 0.13 * k, [(0.0, h + 0.003), (0.040, h + 0.003), (0.040, h + 0.075), (0.0, h + 0.08)], 16); sspin(fr, 'g_chrome', u - 0.27, -0.24 - 0.13 * k, [(0.036, h + 0.112), (0.036, h + 0.125), (0.010, h + 0.15), (0.0, h + 0.15)], 16)
        sspin(fr, 'k_clay', u + 0.27, -0.26, [(0.0, h), (0.034, h), (0.038, h + 0.10), (0.034, h + 0.10), (0.0, h + 0.02)], 18); R = random.Random(9)
        for k in range(16): t = 2.4 * k; fr.beam('k_crumb', (u + 0.27 + 0.014 * math.cos(t), -0.26 + 0.014 * math.sin(t), h + 0.03), (u + 0.27 + 0.030 * math.cos(t), -0.26 + 0.030 * math.sin(t), h + 0.17 + R.uniform(-0.01, 0.01)), 0.005, 0.0015)
        bx(fr, WALN, u + 0.19, u + 0.35, -0.55, -0.40, h, h + 0.07, 0.005); [bx(fr, 'k_paper', u + 0.205, u + 0.335, -0.535, -0.415, h + 0.012 + 0.006 * k, h + 0.0175 + 0.006 * k, 0.001) for k in range(12)]
        py(fr, 's_chalk', -0.0215, X(-22.05) - 0.24, X(-22.05) + 0.24, 1.22, 1.70)
    pastry_case(fr, X(-20.05), X(-21.75), -0.60, -0.12, h, h + 0.62, 4, True, ('loaf', 'croissant', 'bun', 'knot', 'muffin', 'cake'), 2)
    # the warm case: a steel frame, lamps of its own, rolls in paper on two slanted shelves
    p, q = X(-18.02), X(-19.55)
    if M:
        bx(fr, 'g_brushed', p, q, -0.60, -0.10, h, h + 0.07, 0.006); bx(fr, 'g_brushed', p, q, -0.60, -0.10, h + 0.66, h + 0.74, 0.010); [bx(fr, 'g_brushed', u - 0.014, u + 0.014, v - 0.014, v + 0.014, h + 0.07, h + 0.66, 0.003) for u in (p + 0.014, q - 0.014) for v in (-0.586, -0.114)]
        for (z, y) in ((0.10, -0.57), (0.38, -0.50)): bx(fr, 'g_metal', p + 0.03, q - 0.03, y, -0.13, h + z, h + z + 0.010, 0.002); strip_light(fr, p + 0.04, q - 0.04, -0.34, h + z + (0.262 if z > 0.2 else 0.278), 'k_heat', 0.05)
        fr.quad2('k_glass', (p, -0.602, h + 0.07), (q, -0.602, h + 0.07), (q, -0.602, h + 0.66), (p, -0.602, h + 0.66)); [fr.quad2('k_glass', (u, -0.60, h + 0.07), (u, -0.10, h + 0.07), (u, -0.10, h + 0.66), (u, -0.60, h + 0.66)) for u in (p, q)]
    if F:
        for l, (z, y) in enumerate(((0.112, -0.54), (0.392, -0.47))):
            for k in range(9):
                u = p + 0.12 + 0.162 * k; v = y + 0.13
                if l == 0: pillow(fr, 'k_paper' if k % 3 else 'k_foil', (u, v, h + z), 0.125, 0.20, 0.062, k, 7, 5); bun(fr, u, v - 0.095, h + z + 0.012, 0.032)
                else: bun(fr, u, v, h + z, 0.055, 'k_crust', 0.6); slab(Frame(*fr((u, v, 0)), 0.0), 'k_choc', rounded(0.052, 0.052, 0.03), h + z + 0.012, h + z + 0.024, 0.004); fr.quad2('k_leaf', (u - 0.055, v - 0.045, h + z + 0.026), (u + 0.055, v - 0.05, h + z + 0.020), (u + 0.055, v + 0.04, h + z + 0.028), (u - 0.055, v + 0.045, h + z + 0.026))
            price_rail(fr, p + 0.03, q - 0.03, y - 0.004, h + z, l)
        py(fr, 's_offer', -0.6125, 0.5 * (p + q) - 0.14, 0.5 * (p + q) + 0.14, h + 0.665, h + 0.735); py(fr, 's_deli', -0.0215, X(-20.90) - 0.16, X(-20.90) + 0.16, 1.60, 1.83, -1, 'f_print', (0, 0.15, 1, 0.85)) if False else None
    kcol(fr, (a - 0.02, -d - 0.02, 0.0), (b, 0.0, h)); kcol(fr, (a, -0.60, h), (b, 0.0, h + 0.75))


def chiller():
    """The open chiller of things to take away: rounded cheeks, a lit canopy, four shelves - rolls in card, pots, salads, bottles."""
    fr = at(0.0, SY, 'N'); a, b = 13.35, 17.55; d, h = 0.86, 2.06; e = lambda u: Frame(*fr((u, 0.0, 0.0)), math.atan2(fr.s, fr.c) + 0.5 * math.pi)
    lv = ((0.42, 0.72, 0.30), (0.78, 0.60, 0.28), (1.10, 0.52, 0.28), (1.42, 0.45, 0.28))
    if M:
        for u in (a, b - 0.05): prism(e(u), 'k_pine', [(-d, 0.0), (0.0, 0.0), (0.0, h), (-0.50, h)] + arc(-0.50, h - 0.12, 0.12, 90, 160, 5) + [(-0.60, 1.60), (-0.62, 1.0), (-d, 0.62)], *sorted((0.0, -0.05)), 0.01)
        bx(fr, 'k_pine', a + 0.05, b - 0.05, -d, -0.0, 0.10, 0.40, 0.008); bx(fr, 'f_black', a + 0.05, b - 0.05, -d + 0.06, 0.0, 0.0, 0.10, 0.003); bx(fr, 'f_black', a + 0.05, b - 0.05, -0.10, 0.0, 0.40, h, 0.003); bx(fr, 'k_pine', a + 0.05, b - 0.05, -0.56, 0.0, h - 0.18, h, 0.012)
        strip_light(fr, a + 0.07, b - 0.07, -0.50, h - 0.18, LEDC, 0.05); letters('k_sign', 'TO GO', 0.115, fr, 0.5 * (a + b), -0.572, h - 0.135, 0.008)
        for l, (z, dd, hh) in enumerate(lv): bx(fr, 'k_dark', a + 0.06, b - 0.06, -dd - 0.10, -0.10, z - 0.018, z, 0.003); (strip_light(fr, a + 0.08, b - 0.08, -dd - 0.05, z - 0.018, LEDC, 0.012) if l else None)
        goods('fridge', fr, a + 0.10, b - 0.10, -lv[3][1] - 0.09, lv[3][0], 0.30, 0.28)
        bx(fr, WALN, a, b, -0.05, 0.0, h, CEIL - FL, 0.004)
    if F:
        R = random.Random(21); n = 26
        for l in range(3):
            z, dd, _ = lv[l]; price_rail(fr, a + 0.06, b - 0.06, -dd - 0.104, z, l); k = 0; u = a + 0.16
            while u < b - 0.12:
                sort = (int((u - a) / 1.05) + l) % 4
                for row in range(2 if l else 3):
                    y = -dd - 0.02 + 0.155 * row
                    if R.random() < 0.09 and row == 0: continue
                    if sort in (0, 2):                       # a roll cut across, in a card wedge with a window
                        T = Frame(*fr((u, y, z)), math.atan2(fr.s, fr.c) + 0.5 * math.pi + R.uniform(-0.04, 0.04)); c = 1 + (k // 3) % 3
                        prism(T, 'f_card', [(-0.066, 0.0), (0.066, 0.0), (-0.066, 0.128)], -0.036, 0.036, 0.003); printed(fr, 's_sand%d' % c, (u - 0.035, y - 0.0672, z + 0.004), (u + 0.035, y - 0.0672, z + 0.004), (u + 0.035, y - 0.0672, z + 0.050), (u - 0.035, y - 0.0672, z + 0.050))
                        for q, gg in enumerate(('k_crumb', 'k_leaf', 'k_pinkham', 'k_crumb')): fr.box(gg, (u - 0.030 + 0.0155 * q, y - 0.0675, z + 0.054), (u - 0.0165 + 0.0155 * q, y - 0.0665, z + 0.112))
                    elif sort == 1:                          # a pot in layers
                        sspin(fr, 'k_milk', u, y, [(0.0, z), (0.030, z), (0.034, z + 0.045)], 14); sspin(fr, 'k_berry', u, y, [(0.0342, z + 0.045), (0.0362, z + 0.068)], 14); sspin(fr, 'k_crumb', u, y, [(0.0363, z + 0.068), (0.038, z + 0.088), (0.0, z + 0.092)], 14); sspin(fr, 'k_glass', u, y, [(0.041, z + 0.088), (0.041, z + 0.096), (0.030, z + 0.108), (0.0, z + 0.110)], 14)
                        py(fr, 's_pot1', y - 0.0372, u - 0.022, u + 0.022, z + 0.012, z + 0.036)
                    else:                                    # a bowl of salad under a clear lid
                        sspin(fr, 'f_black', u, y, [(0.0, z), (0.040, z), (0.062, z + 0.045), (0.065, z + 0.047)], 16); [sball(('k_leaf', 'k_leaf', 'k_berry', 'k_leaf', 'k_crumb', 'k_leaf')[q], fr((u + 0.034 * math.cos(1.1 * q), y + 0.034 * math.sin(1.1 * q), z + 0.050)), 0.021, sz=0.7, seg=7, rings=4) for q in range(6)]; sspin(fr, 'k_glass', u, y, [(0.064, z + 0.048), (0.054, z + 0.076), (0.0, z + 0.080)], 16)
                u += 0.092 if sort in (0, 2) else 0.098 if sort == 1 else 0.145; k += 1
    kcol(fr, (a, -d, 0.0), (b, 0.0, h))


def reading_wall():
    """Magazines on the south wall: five tiers of walnut, the covers standing in steel lips, papers lying below, a lit head."""
    fr = at(0.0, SY, 'N'); a, b = 10.35, 13.05; h = 2.06
    if M:
        bx(fr, WALN, a, b, -0.05, 0.0, 0.0, CEIL - FL, 0.005); [bx(fr, WALN, u - 0.018, u + 0.018, -0.46, 0.0, 0.0, h, 0.006) for u in (a + 0.018, b - 0.018)]; bx(fr, WALN, a, b, -0.46, 0.0, 0.0, 0.34, 0.006); bx(fr, WALN, a, b, -0.30, 0.0, h - 0.06, h, 0.006)
        strip_light(fr, a + 0.05, b - 0.05, -0.26, h - 0.06); letters('k_sign', 'READS', 0.24, fr, 0.5 * (a + b), -0.062, h + 0.36, 0.014)
        for t in range(4): z = 0.42 + 0.37 * t; y = -0.40 + 0.075 * t; bx(fr, WALN, a + 0.03, b - 0.03, y, -0.05, z - 0.02, z, 0.004)
    if F:
        n = 12; w = (b - a - 0.12) / n; R = random.Random(4)
        for t in range(4):
            z = 0.42 + 0.37 * t; y = -0.40 + 0.075 * t; bx(fr, BRASS, a + 0.03, b - 0.03, y - 0.008, y - 0.002, z - 0.02, z + 0.055, 0.001)
            for k in range(n):
                u = a + 0.06 + w * (k + 0.5); c = (t * 3 + k) // 2 % 8
                for q in range(R.randrange(2, 4)):          # (a few copies one behind another, the front one leaning back)
                    y0 = y + 0.012 + 0.010 * q; yy = y0 + 0.060; A = [(u - 0.098, y0, z), (u + 0.098, y0, z), (u + 0.098, yy, z + 0.27), (u - 0.098, yy, z + 0.27)]
                    if q == 0: printed(fr, 's_mag%d' % c, *A)
                    B = [(p[0], p[1] + 0.006, p[2]) for p in A]; fr.quad2('k_paper', *B); fr.quad2('k_paper', A[3], A[2], B[2], B[3]); [fr.quad2('k_paper', A[i], B[i], B[j], A[j]) for (i, j) in ((0, 3), (1, 2))]
        for k in range(4): u = a + 0.36 + 0.64 * k; [bx(fr, 'k_paper', u - 0.19, u + 0.19, -0.42, -0.12, 0.34 + 0.007 * q, 0.346 + 0.007 * q, 0.001) for q in range(5 + k % 3)]; zz = 0.347 + 0.007 * (4 + k % 3); printed(fr, 'news%d' % (1 + k % 3), (u - 0.18, -0.415, zz), (u + 0.18, -0.415, zz), (u + 0.18, -0.125, zz), (u - 0.18, -0.125, zz), 'f_print', (0, 0, 1, 0.55))
    kcol(fr, (a, -0.46, 0.0), (b, 0.0, h))


def cash_point():
    fr = at(-9.62, SY, 'N')
    if M:
        bx(fr, 'k_pine', -0.42, 0.42, -0.62, 0.0, 0.0, 2.06, 0.02); bx(fr, 'f_black', -0.34, 0.34, -0.625, -0.55, 0.78, 1.62, 0.01); py(fr, 's_cash', -0.6215, -0.40, 0.40, 1.64, 2.03, -1, 'f_printlit')
        screen(fr, 's_locker', 0.0, -0.632, 1.12, 0.46, 0.25, 0.12); prism(Frame(*fr((0, 0, 0)), math.atan2(fr.s, fr.c) + 0.5 * math.pi), 'g_brushed', [(-0.78, 0.90), (-0.62, 0.84), (-0.62, 1.02), (-0.77, 0.935)], -0.30, 0.30, 0.008)
    if F:
        printed(fr, 'keypad', (-0.16, -0.768, 0.9395), (0.02, -0.768, 0.9395), (0.02, -0.640, 1.0110), (-0.16, -0.640, 1.0110)); bx(fr, 'g_chrome', 0.08, 0.20, -0.650, -0.62, 1.00, 1.03, 0.004); fr.box('g_neon_g', (0.09, -0.652, 1.012), (0.19, -0.650, 1.018))
        bx(fr, 'g_metal', -0.24, 0.24, -0.640, -0.62, 0.66, 0.74, 0.006); fr.box('f_black', (-0.20, -0.642, 0.685), (0.20, -0.640, 0.715)); [bx(fr, 'f_black', s * 0.33 - 0.012, s * 0.33 + 0.012, -0.80, -0.62, 1.05, 1.62, 0.006) for s in (-1, 1)]; bx(fr, BRASS, -0.425, 0.425, -0.626, -0.61, 0.10, 0.115, 0.002)
    kcol(fr, (-0.42, -0.78, 0.0), (0.42, 0.0, 2.06))


def chest_rim(fr, l, d, r, z0, z1):
    """The chest's wall above its floor: the rounded outline outside, one 3 cm smaller inside."""
    for (O, g, s) in ((rounded(l, d, r), 'g_white', 1), (rounded(l - 0.03, d - 0.03, r - 0.02), 'g_fridge', -1)):
        n = len(O)
        for i in range(n):
            a, b = O[i], O[(i + 1) % n]; nx, ny = b[1] - a[1], a[0] - b[0]; m = math.hypot(nx, ny)
            if m < 1e-6: continue
            N = (s * nx / m, s * ny / m, 0.0); pquad(fr, g, (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1), [N] * 4)


def ice_chest():
    """The ice-cream chest at the front window: a rounded body with its picture, a bumper, two bowed lids of glass that slide, baskets."""
    fr = at(EX - 0.62, -18.85, 'W'); l, d, h = 0.96, 0.36, 0.80
    if M:
        slab(fr, 'g_white', rounded(l, d, 0.07), 0.09, h - 0.26, 0.02); chest_rim(fr, l, d, 0.07, h - 0.30, h); slab(fr, 'f_black', rounded(l - 0.05, d - 0.04, 0.05), 0.0, 0.09, 0.0); fr.box('g_fridge', (-l + 0.03, -d + 0.03, h - 0.256), (l - 0.03, d - 0.03, h - 0.250)); strip_light(fr, -l + 0.06, l - 0.06, d - 0.035, h - 0.01, LEDC)
        goods('chest', fr, -l + 0.08, l - 0.08, -d + 0.07, h - 0.22, 2 * d - 0.14, 0.20)
        slab(fr, 'g_brushed', rounded(l + 0.012, d + 0.012, 0.08), h - 0.02, h + 0.02, 0.006) if False else None
        for s in (-1, 1): bx(fr, 'g_brushed', -l, l, s * (d - 0.018) - 0.018, s * (d - 0.018) + 0.018, h, h + 0.035, 0.008); bx(fr, 'g_brushed', s * (l - 0.018) - 0.018, s * (l - 0.018) + 0.018, -d, d, h, h + 0.035, 0.008)
        n = 6
        for j, (a, b, up) in enumerate(((-l + 0.03, 0.04, 0.0), (-0.04, l - 0.03, 0.018))):
            Q = [(-d + 0.03 + (2 * d - 0.06) * i / n, h + 0.036 + up + 0.055 * math.sin(math.pi * i / n)) for i in range(n + 1)]; [fr.quad2('k_glass', (a, p[0], p[1]), (b, p[0], p[1]), (b, q[0], q[1]), (a, q[0], q[1])) for p, q in zip(Q[:-1], Q[1:])]
        py(fr, 's_ice', -d - 0.0015, -0.86, 0.86, 0.28, 0.71)
    if F:
        for (a, b, up) in ((-l + 0.03, 0.04, 0.0), (-0.04, l - 0.03, 0.018)):
            for u in (a, b): spipe(fr, 'g_brushed', [(u, -d + 0.03 + (2 * d - 0.06) * i / 8, h + 0.036 + up + 0.055 * math.sin(math.pi * i / 8)) for i in range(9)], 0.008, 6)
            bx(fr, 'f_black', 0.5 * (a + b) - 0.12, 0.5 * (a + b) + 0.12, -d + 0.05, -d + 0.075, h + 0.050 + up, h + 0.075 + up, 0.006)
        slab(fr, 'k_sea', rounded(l + 0.014, d + 0.014, 0.08), 0.13, 0.19, 0.008); [bx(fr, 'g_metal', u - 0.003, u + 0.003, -d + 0.06, d - 0.06, h - 0.20, h - 0.02, 0.0) for u in (-0.48, 0.0, 0.48)]
    kcol(fr, (-l, -d, 0.0), (l, d, h + 0.08))


def fruit_table():
    """The island one meets first: two tables of oak on steel legs, one a step lower - crates of fruit, loaves, jam, a chalk card."""
    fr = Frame(-11.55, -16.35, FL, math.pi)      # (its lower step and its cards toward the door)
    if M:
        for (x0, x1, y0, y1, h) in ((-0.95, 0.95, -0.30, 0.55, 0.82), (-0.70, 0.70, -0.95, -0.32, 0.52)):
            bx(fr, OAK, x0, x1, y0, y1, h - 0.045, h, 0.010); [bx(fr, DARK, x - 0.022, x + 0.022, y - 0.022, y + 0.022, 0.0, h - 0.045, 0.004) for x in (x0 + 0.06, x1 - 0.06) for y in (y0 + 0.06, y1 - 0.06)]
            [bx(fr, DARK, x0 + 0.08, x1 - 0.08, y - 0.012, y + 0.012, 0.10, 0.125, 0.003) for y in (y0 + 0.06, y1 - 0.06)]
    def crate(x, y, z, w, d, what, seed, lean=0.0):
        """A slatted crate with fruit heaped in it."""
        for s in (-1, 1):
            for k in range(3): bx(fr, 'k_crate', x - w / 2, x + w / 2, y + s * d / 2 - 0.005, y + s * d / 2 + 0.005, z + 0.012 + 0.052 * k, z + 0.055 + 0.052 * k, 0.002); bx(fr, 'k_crate', x + s * w / 2 - 0.005, x + s * w / 2 + 0.005, y - d / 2, y + d / 2, z + 0.012 + 0.052 * k, z + 0.055 + 0.052 * k, 0.002)
        [bx(fr, 'k_crate', x + a * (w / 2 - 0.014) - 0.011, x + a * (w / 2 - 0.014) + 0.011, y + b * (d / 2 - 0.014) - 0.011, y + b * (d / 2 - 0.014) + 0.011, z, z + 0.17, 0.002) for a in (-1, 1) for b in (-1, 1)]; fr.box('k_crate', (x - w / 2, y - d / 2, z + 0.004), (x + w / 2, y + d / 2, z + 0.012))
        fr.box("k_bean", (x - w / 2 + 0.01, y - d / 2 + 0.01, z + 0.012), (x + w / 2 - 0.01, y + d / 2 - 0.01, z + 0.095)); R = random.Random(seed); r = 0.037 if what != 'k_lemon' else 0.031
        nx, ny = int((w - 0.03) / (2 * r)), int((d - 0.03) / (2 * r))
        for l in range(2):
            for i in range(nx - l):
                for j in range(ny - l):
                    if l and R.random() < 0.25: continue
                    cx, cy, cz = x - (nx - 1 - l) * r + 2 * r * i + R.uniform(-0.004, 0.004), y - (ny - 1 - l) * r + 2 * r * j + R.uniform(-0.004, 0.004), z + 0.128 + l * 1.35 * r; q = R.uniform(0.92, 1.04) * r; g = what if what != 'k_apple' or R.random() < 0.7 else 'k_lime'
                    sspin(Frame(*fr((cx, cy, cz)), R.uniform(0, 6)), g, 0, 0, [(0.55 * q, -0.80 * q), (0.95 * q, -0.30 * q), (0.95 * q, 0.32 * q), (0.50 * q, 0.88 * q), (0.0, 0.72 * q)], 10, 0.2); (fr.cyl('k_bean', (cx, cy, cz + 0.7 * q), (cx + 0.004, cy, cz + 1.12 * q), 0.0018, 4) if what == 'k_apple' else None)
    if F:
        crate(-0.62, -0.02, 0.82, 0.50, 0.36, 'k_apple', 1); crate(-0.05, -0.02, 0.82, 0.50, 0.36, 'k_orange', 2); crate(0.55, -0.02, 0.82, 0.50, 0.36, 'k_lemon', 3)
        for k in range(4): loaf(fr, -0.50 + 0.17 * k, 0.36, 0.822, 0.5 * math.pi, 0.25, 0.13, 0.11, 'k_crust', k)
        bx(fr, WALN, -0.60, 0.10, 0.22, 0.50, 0.820, 0.826, 0.002)
        for i in range(6):
            for j in range(2): u, v = 0.30 + 0.095 * i, 0.30 + 0.10 * j; sspin(fr, ('k_berry', 'k_orange', 'k_plum')[i // 2], u, v, [(0.0, 0.822), (0.036, 0.822), (0.038, 0.84), (0.038, 0.895), (0.031, 0.906)], 16); sspin(fr, 'k_oat', u, v, [(0.0345, 0.904), (0.0345, 0.922), (0.0, 0.925)], 16)
        for i in range(6): crate(-0.45 + 0.90 * i, -0.63, 0.52, 0.44, 0.40, ('k_lemon', 'k_apple')[i % 2], 5 + i) if i < 2 else None
        ticket(fr, 's_promo4', 0.0, -0.90, 0.52, 0.15, 0.20); ticket(fr, 's_promo2', 0.86, 0.46, 0.82, 0.13, 0.17)
    kcol(fr, (-0.95, -0.30, 0.0), (0.95, 0.55, 1.05)); kcol(fr, (-0.70, -0.95, 0.0), (0.70, -0.30, 0.75))


def baskets(x, y):
    """A stack of baskets by the door: tapered, slotted sides, a rolled rim, the wire handles folded down."""
    f = Frame(x, y, FL, 0.0)
    if M: slab(f, 'f_black', rounded(0.24, 0.17, 0.03), 0.0, 0.05, 0.006)
    if F:
        for k in range(7):
            z = 0.06 + 0.075 * k; pr = [(0.21, 0.14, z), (0.235, 0.165, z + 0.21)]
            for q in range(5):
                t0, t1 = q / 5 + 0.03, (q + 1) / 5 - 0.04; [slab(f, 'k_pine', rounded(0.21 + 0.025 * t1, 0.14 + 0.025 * t1, 0.03, 2), z + 0.21 * t0, z + 0.21 * t1, 0.002) for _ in (0,) if q in (0, 4) or k == 6]
            slab(f, 'k_pine', rounded(0.245, 0.175, 0.035, 3), z + 0.205, z + 0.222, 0.005); [spipe(f, 'g_chrome', [(-0.235, s * 0.05, z + 0.225), (-0.20, s * 0.13, z + 0.232), (0.20, s * 0.13, z + 0.232), (0.235, s * 0.05, z + 0.225)], 0.004, 6, 0.03) for s in (-1, 1) if k == 6]
    kcol(f, (-0.25, -0.18, 0.0), (0.25, 0.18, 0.75))


def lockers():
    """Parcel lockers in the north-west corner: doors of three sizes, a screen."""
    fr = at(WX, 0.0, 'E'); a, b = -7.35, -4.95; w = (b - a) / 5; h = 1.98
    if M: bx(fr, 'f_black', a, b, -0.52, 0.0, 0.0, 0.10, 0.003); bx(fr, 'k_dark', a, b, -0.55, 0.0, 0.10, h, 0.006); bx(fr, WALN, a - 0.03, b + 0.03, -0.60, 0.0, h, h + 0.05, 0.006); letters('k_sign', 'PARCELS', 0.17, fr, 0.5 * (a + b), -0.01, h + 0.30, 0.010)
    if F or M:
        for i in range(5):
            u = a + w * i; z = 0.11
            for hh in ((0.62, 0.62, 0.61), (0.30, 0.30, 0.30, 0.47, 0.48), None, (0.47, 0.30, 0.30, 0.30, 0.48), (0.62, 0.62, 0.61))[i] or ():
                if M: bx(fr, 'k_pine', u + 0.006, u + w - 0.006, -0.570, -0.548, z + 0.005, z + hh - 0.005, 0.006)
                if F: bx(fr, 'g_metal', u + w - 0.055, u + w - 0.040, -0.576, -0.570, z + hh / 2 - 0.03, z + hh / 2 + 0.03, 0.002); fr.box('g_neon_g', (u + 0.03, -0.5712, z + hh - 0.035), (u + 0.040, -0.5700, z + hh - 0.028))
                z += hh
        u = a + 2 * w
        if M: bx(fr, 'k_pine', u + 0.006, u + w - 0.006, -0.570, -0.548, 0.115, 0.80, 0.006); bx(fr, 'k_pine', u + 0.006, u + w - 0.006, -0.570, -0.548, 1.50, h - 0.005, 0.006); bx(fr, 'f_black', u + 0.006, u + w - 0.006, -0.570, -0.548, 0.81, 1.49, 0.006); screen(fr, 's_locker', u + w / 2, -0.585, 1.12, w - 0.10, 0.22, 0.10)
    kcol(fr, (a, -0.60, 0.0), (b, 0.0, h + 0.05))


# ------------------------------------------------------------------ the cafe at the window
BARX, STOOLX = EX - 0.02, -9.42
BAR_Y = (-9.45, -8.35, -7.25, -6.15, -5.05)      # (none by the last bistro table: its chair needs the room to get up)
def window_bar():
    """A board of oak along the glass on steel brackets, five stools of leather and walnut, sockets, a shelf's light."""
    fr = at(BARX, 0.0, 'W'); a, b = 3.30, 10.05                     # (in the frame x is the world's -y)
    if M:
        slab(Frame(*fr((0.5 * (a + b), -0.23, 0.0)), math.atan2(fr.s, fr.c)), OAK, rounded(0.5 * (b - a), 0.23, 0.03), 1.045, 1.09, 0.008); strip_light(fr, a + 0.06, b - 0.06, -0.40, 1.045)
        for k in range(5): u = a + 0.25 + (b - a - 0.5) * k / 4; bx(fr, DARK, u - 0.02, u + 0.02, -0.40, -0.02, 1.015, 1.045, 0.003); bx(fr, DARK, u - 0.02, u + 0.02, -0.06, -0.02, 0.0, 1.03, 0.003); fr.beam(DARK, (u, -0.36, 1.02), (u, -0.05, 0.70), 0.026)
    if F:
        for k, y in enumerate(BAR_Y[:-1]): u = -y - 0.55; bx(fr, BRASS, u - 0.055, u + 0.055, -0.13, -0.06, 1.090, 1.094, 0.001); [sspin(fr, 'f_black', u - 0.025 + 0.05 * q, -0.095, [(0.017, 1.0942), (0.0, 1.0944)], 14) for q in range(2)]
        china(fr, -BAR_Y[1] + 0.12, -0.27, 1.09); fr.box('k_paper', (-BAR_Y[3] - 0.30, -0.33, 1.0905), (-BAR_Y[3] - 0.10, -0.12, 1.0925)); paper_cup(fr, -BAR_Y[4] + 0.16, -0.22, 1.09)
        for u in (a + 0.35, 0.5 * (a + b), b - 0.35): sspin(fr, 'k_pine', u, -0.11, [(0.0, 1.09), (0.045, 1.09), (0.055, 1.17), (0.048, 1.17), (0.0, 1.16)], 18); fern(fr, u, -0.11, 1.16, 0.13, int(u * 10))
    kcol(fr, (a, -0.46, 0.98), (b, 0.0, 1.09))
    for y in BAR_Y: stool_(STOOLX, y)
def stool_(x, y):
    f = Frame(x, y, FL, 0.0)
    if M:
        sspin(f, DARK, 0, 0, [(0.0, 0.0), (0.205, 0.0), (0.205, 0.008), (0.19, 0.016), (0.05, 0.030), (0.026, 0.05), (0.024, 0.66), (0.0, 0.66)], 26); sspin(f, SKIN, 0, 0, [(0.0, 0.715), (0.175, 0.715), (0.190, 0.728), (0.192, 0.752), (0.178, 0.772), (0.12, 0.782), (0.0, 0.778)], 28, 0.4)
        sspin(f, WALN, 0, 0, [(0.0, 0.66), (0.10, 0.665), (0.178, 0.690), (0.180, 0.715), (0.0, 0.715)], 28)
    if F: sspin(f, BRASS, 0, 0, [(0.150 + 0.009 * math.cos(TAU * i / 8), 0.30 + 0.009 * math.sin(TAU * i / 8)) for i in range(9)], 26, 0.2); [f.cyl(BRASS, (0.024 * math.cos(a), 0.024 * math.sin(a), 0.30), (0.145 * math.cos(a), 0.145 * math.sin(a), 0.30), 0.006, 6) for a in (0.5, 2.6, 4.7)]; sspin(f, SKIN, 0, 0, [(0.176, 0.713), (0.182, 0.712), (0.184, 0.720)], 28)
    kcol(f, (-0.19, -0.19, 0.0), (0.19, 0.19, 0.78))


SOFA = (-12.10, -9.45); CTAB = ((-11.62, -3.42), (-9.86, -3.42)); ARM = ((-11.56, -6.15), (-11.56, -8.15))
def lounge():
    """A bench of channelled leather along the party wall, two marble tables with chairs, two armchairs by the planter, pictures and lamps on walnut."""
    fr = Frame(0.0, NY, FL, 0.0); a, b = SOFA
    if M:
        bx(fr, WALN, -12.45, -8.50, -0.035, 0.0, 0.0, 1.22, 0.004); bx(fr, BRASS, -12.45, -8.50, -0.040, 0.0, 1.22, 1.232, 0.002)
        bx(fr, WALN, a, b, -0.56, -0.05, 0.0, 0.16, 0.005); slab(Frame(0.5 * (a + b), NY - 0.33, FL, 0.0), SKIN, rounded(0.5 * (b - a), 0.27, 0.05), 0.20, 0.46, 0.035); fbx(fr, DARK, a + 0.03, b - 0.03, -0.53, -0.08, 0.16, 0.20)
        flutes(fr, SKIN, a + 0.01, b - 0.01, -0.125, 0.44, 0.90, 0.115, 0.055); bx(fr, SKIN, a, b, -0.135, -0.035, 0.42, 0.88, 0.02); slab(Frame(0.5 * (a + b), NY - 0.115, FL, 0.0), SKIN, rounded(0.5 * (b - a), 0.075, 0.05), 0.87, 0.935, 0.025)
        for k, u in enumerate((-11.95, -10.90, -9.85)): bx(fr, 'f_black', u - 0.27, u + 0.27, -0.030, 0.0, 1.42, 2.20, 0.004); py(fr, 's_art%d' % (k + 1), -0.0215, u - 0.25, u + 0.25, 1.44, 2.18) if False else py(fr, 's_art%d' % (k + 1), -0.0312, u - 0.25, u + 0.25, 1.44, 2.18)
    if F:
        for u in (-11.42, -10.38): f = Frame(*fr((u, 0.0, 0.0)), 0.0); f.cyl(BRASS, (0, 0, 1.80), (0, -0.02, 1.80), 0.045, 20); spipe(f, BRASS, [(0, -0.01, 1.80), (0, -0.10, 1.80), (0, -0.10, 1.88)], 0.006, 8, 0.03); sball(BULB, f((0, -0.10, 1.93)), 0.050, seg=16, rings=10)
        for (u, g) in ((-11.88, 'k_pine'), (-9.94, 'k_clay')): q = Frame(*fr((u, -0.24, 0.62)), 0.0); prism(q, g, [(-0.19, -0.16), (0.19, -0.16), (0.20, 0.17), (-0.20, 0.17)], -0.05, 0.05, 0.045)
    for (x, y) in CTAB:
        f = Frame(x, y, FL, 0.0)
        if M: sspin(f, DARK, 0, 0, [(0.0, 0.0), (0.23, 0.0), (0.23, 0.008), (0.05, 0.022), (0.030, 0.05), (0.030, 0.69), (0.10, 0.705), (0.0, 0.705)], 26); sspin(f, MARB, 0, 0, [(0.0, 0.705), (0.305, 0.705), (0.318, 0.716), (0.318, 0.728), (0.310, 0.736), (0.0, 0.736)], 40)
        if F: sspin(f, BRASS, 0, 0, [(0.3185, 0.712), (0.3205, 0.718), (0.3185, 0.724)], 40); china(f, 0.12, 0.12, 0.736); sspin(f, 'k_milk', 0.12, 0.12, [(0.036, 0.79), (0.0, 0.79)], 16); sspin(f, 'k_glass', -0.10, 0.02, [(0.024, 0.736), (0.028, 0.80), (0.020, 0.83)], 14); fern(f, -0.10, 0.02, 0.80, 0.07, 3); ticket(f, 's_card1', -0.02, -0.16, 0.736, 0.08, 0.04)
        kcol(f, (-0.32, -0.32, 0.0), (0.32, 0.32, 0.74)); cafe_chair(x, y - 0.68, 0.0)
    kcol(fr, (a, -0.60, 0.0), (b, 0.0, 0.46)); kcol(fr, (a, -0.18, 0.46), (b, 0.0, 0.94))
    for (x, y) in ARM: armchair(x, y)
    f = Frame(ARM[0][0] - 0.05, 0.5 * (ARM[0][1] + ARM[1][1]), FL, 0.0)
    if M: sspin(f, DARK, 0, 0, [(0.0, 0.0), (0.17, 0.0), (0.17, 0.008), (0.02, 0.02), (0.016, 0.45), (0.0, 0.45)], 24); sspin(f, WALN, 0, 0, [(0.0, 0.45), (0.23, 0.45), (0.24, 0.46), (0.24, 0.475), (0.232, 0.482), (0.0, 0.482)], 32)
    if F: china(f, 0.06, -0.06, 0.482); printed(f, 's_mag3', (-0.17, -0.02, 0.4835), (-0.02, 0.02, 0.4835), (-0.07, 0.20, 0.4835), (-0.21, 0.16, 0.4835))
    kcol(f, (-0.24, -0.24, 0.0), (0.24, 0.24, 0.48))


def cafe_chair(x, y, ang):
    """A chair of bent wood: a round seat in leather, four splayed legs, a bow for the back, spindles. It looks along +y (ang 0)."""
    f = Frame(x, y, FL, ang)
    if M:
        sspin(f, SKIN, 0, 0, [(0.0, 0.43), (0.19, 0.43), (0.202, 0.442), (0.198, 0.458), (0.12, 0.468), (0.0, 0.464)], 28, 0.4); sspin(f, WALN, 0, 0, [(0.0, 0.405), (0.200, 0.405), (0.208, 0.415), (0.206, 0.432), (0.0, 0.432)], 28)
        for (sx, sy) in ((-1, 1), (1, 1)): spipe(f, WALN, [(sx * 0.13, sy * 0.13, 0.41), (sx * 0.19, sy * 0.19, 0.0)], 0.014, 8)
        P = [(-0.205, -0.215, 0.0), (-0.165, -0.155, 0.41), (-0.170, -0.195, 0.62)] + [(0.170 * math.cos(math.pi * (1 - i / 8)), -0.195 - 0.05 * math.sin(math.pi * i / 8), 0.70 + 0.13 * math.sin(math.pi * i / 8)) for i in range(9)] + [(0.170, -0.195, 0.62), (0.165, -0.155, 0.41), (0.205, -0.215, 0.0)]; spipe(f, WALN, P, 0.0135, 8, 0.05)
    if F:
        for u in (-0.09, -0.03, 0.03, 0.09): spipe(f, WALN, [(u, -0.165, 0.43), (u * 1.05, -0.21, 0.64), (u * 1.08, -0.235, 0.80 - abs(u) * 0.45)], 0.0075, 6, 0.06)
        sspin(f, BRASS, 0, 0, [(0.148 + 0.007 * math.cos(TAU * i / 8), 0.24 + 0.007 * math.sin(TAU * i / 8)) for i in range(9)], 24, 0.2)
    kcol(f, (-0.20, -0.24, 0.0), (0.20, 0.20, 0.47))


def armchair(x, y):
    """A tub chair that looks east: a round shell in velvet, a loose cushion, turned legs."""
    f = Frame(x, y, FL, 0.5 * math.pi); n = 16                                             # (its front is the frame's -y: the world's +x)
    if M:
        for i in range(n):
            t0, t1 = math.pi * (-0.12 + 1.24 * i / n), math.pi * (-0.12 + 1.24 * (i + 1) / n); hh = lambda t: 0.62 + 0.16 * max(0.0, math.sin(t)) ** 1.5
            for (r, inn) in ((0.36, 0), (0.27, 1)):
                A, B, C, D = [(r * math.cos(t), r * math.sin(t), z) for (t, z) in ((t0, 0.16 if not inn else 0.38), (t1, 0.16 if not inn else 0.38), (t1, hh(t1)), (t0, hh(t0)))]; s = -1 if inn else 1; N = lambda t: (s * math.cos(t), s * math.sin(t), 0.15); pquad(f, 'k_velvet', A, B, C, D, [N(t0), N(t1), N(t1), N(t0)])
            A, B = (0.36 * math.cos(t0), 0.36 * math.sin(t0), hh(t0)), (0.36 * math.cos(t1), 0.36 * math.sin(t1), hh(t1)); C, D = (0.27 * math.cos(t1), 0.27 * math.sin(t1), hh(t1)), (0.27 * math.cos(t0), 0.27 * math.sin(t0), hh(t0)); m = lambda P, u: ((P[0]) * 0.875 if u else P[0], P[1] * 0.875 if u else P[1], P[2] + 0.030)
            Mt0, Mt1 = m(A, 1), m(B, 1); no0, no1, ni0, ni1 = [(k * math.cos(t), k * math.sin(t), 0.6) for (k, t) in ((1, t0), (1, t1), (-1, t0), (-1, t1))]; up = (0, 0, 1); pquad(f, 'k_velvet', A, B, Mt1, Mt0, [no0, no1, up, up]); pquad(f, 'k_velvet', Mt0, Mt1, C, D, [up, up, ni1, ni0])
        for t in (math.pi * -0.12, math.pi * 1.12): q = Frame(*f((0.315 * math.cos(t), 0.315 * math.sin(t), 0.0)), 0.0); sspin(q, 'k_velvet', 0, 0, [(0.0, 0.16), (0.045, 0.16), (0.045, 0.62), (0.030, 0.645), (0.0, 0.650)], 14)
        slab(f, 'k_velvet', rounded(0.30, 0.30, 0.10), 0.15, 0.33, 0.02); slab(Frame(*f((0, -0.03, 0)), 0.5 * math.pi), 'k_velvet', rounded(0.265, 0.28, 0.09), 0.32, 0.46, 0.045)
    if F: [sspin(f, WALN, sx * 0.20, sy * 0.20, [(0.0, 0.0), (0.010, 0.0), (0.019, 0.15), (0.0, 0.15)], 12) for sx in (-1, 1) for sy in (-1, 1)]
    kcol(f, (-0.37, -0.32, 0.0), (0.37, 0.37, 0.80))


def planter_(x0, y0, x1, y1):
    """The divider between the hall and the cafe: walnut slats round a trough; its plants are the game's (a `planter` line)."""
    fr = S0k; h = 0.62
    if M:
        fbx(fr, DARK, x0 + 0.03, x1 - 0.03, y0 + 0.03, y1 - 0.03, 0.0, h - 0.03); bx(fr, WALN, x0, x1, y0, y0 + 0.03, h - 0.03, h + 0.02, 0.005); bx(fr, WALN, x0, x1, y1 - 0.03, y1, h - 0.03, h + 0.02, 0.005); bx(fr, WALN, x0, x0 + 0.03, y0, y1, h - 0.03, h + 0.02, 0.005); bx(fr, WALN, x1 - 0.03, x1, y0, y1, h - 0.03, h + 0.02, 0.005)
        for side in 'WE': f = Frame(x0 + 0.03 if side == 'W' else x1 - 0.03, 0.0, FL, -0.5 * math.pi if side == 'W' else 0.5 * math.pi); a, b = (-y1, -y0) if side == 'W' else (y0, y1); slats(f, WALN, a, b, -0.028, 0.0, 0.05, h - 0.03, 0.075, 0.042)
        for side, y in (('S', y0 + 0.03), ('N', y1 - 0.03)): f = Frame(0.5 * (x0 + x1), y, FL, 0.0 if side == 'S' else math.pi); slats(f, WALN, -0.5 * (x1 - x0), 0.5 * (x1 - x0), -0.028, 0.0, 0.05, h - 0.03, 0.075, 0.042)
        fr.box('g_soil', (x0 + 0.03, y0 + 0.03, h - 0.03), (x1 - 0.03, y1 - 0.03, h - 0.02)); PLANTERS.append((x0 + 0.05, y0 + 0.05, x1 - 0.05, y1 - 0.05, FL + h - 0.02, True, 'mixed')); collide((x0, y0, FL), (x1, y1, FL + h))


# ------------------------------------------------------------------ the room itself
def room():
    """The floor of large stone tiles, oak in the cafe, the mat at the door; walls of plaster and walnut; the rafts, tracks and ducts under the dark deck."""
    fr = S0k
    if M:
        stone_floor(); fr.box('k_oakfloor', (-12.36, -10.15, 0.0), (EX, NY, 0.004)); [fr.box(BRASS, a, b) for a, b in (((-12.372, -10.162, 0.0), (EX, -10.150, 0.0048)), ((-12.372, -10.162, 0.0), (-12.360, NY, 0.0048)))]
        fbx(fr, 'k_dark', EX - 2.0, EX - 0.05, -13.1, -10.9, 0.0, 0.006); fbx(fr, 'k_dark', -14.2, -12.6, NY, PARTY + 0.15, 0.0, 0.004)
        # the walls: warm plaster, a walnut portal round the way to the diner, a skirting
        fbx(fr, 'k_plaster', WX, WX + 0.012, SY, -9.0, 0.0, CEIL - FL); fbx(fr, 'k_plaster', WX, WX + 0.012, -7.8, NY, 0.0, CEIL - FL); fbx(fr, 'k_plaster', WX, WX + 0.012, -9.0, -7.8, 2.12, CEIL - FL); fbx(fr, 'k_plaster', WX, EX, SY, SY + 0.012, 0.0, CEIL - FL); fbx(fr, 'k_plaster', WX, -14.2, NY - 0.012, NY, 0.0, CEIL - FL); fbx(fr, 'k_plaster', -12.6, EX, NY - 0.012, NY, 0.0, CEIL - FL); fbx(fr, 'k_plaster', -14.2, -12.6, NY - 0.012, NY, 2.08, CEIL - FL)
        for (a, b) in ((-14.28, -14.19), (-12.61, -12.52)): bx(fr, WALN, a, b, NY - 0.07, PARTY + 0.10, 0.0, 2.10, 0.006)
        bx(fr, WALN, -14.28, -12.52, NY - 0.07, PARTY + 0.10, 2.07, 2.17, 0.006); letters('k_sign', 'DINER', 0.20, fr, -13.4, NY - 0.024, 2.34, 0.012)
        [bx(fr, WALN, a, b, NY - 0.030, NY, 0.0, 0.10, 0.003) for (a, b) in ((-14.95, -14.28), (-12.52, -12.45))]
        # the rafts: battens of walnut on black carriers, light in the gaps between them
        for (x0, x1, y0, y1) in ((-24.6, -12.9, -11.35, -6.85), (-12.2, -8.75, -10.0, -2.5)):
            n = int((y1 - y0) / 0.145)
            for k in range(n): y = y0 + (y1 - y0) * (k + 0.5) / n; bx(fr, 'k_batten', x0, x1, y - 0.021, y + 0.021, 2.80, 2.89, 0.004)
            for k in range(4): x = x0 + 0.5 + (x1 - x0 - 1.0) * k / 3; fbx(fr, 'f_black', x - 0.02, x + 0.02, y0, y1, 2.89, 2.92); [fr.cyl('f_black', (x, y, 2.92), (x, y, CEIL - FL), 0.004, 5) for y in (y0 + 0.5, y1 - 0.5)]
        for (x0, x1, y) in ((-24.4, -13.1, -9.85), (-24.4, -13.1, -7.50)): bx(fr, 'f_black', x0, x1, y - 0.045, y + 0.045, 2.775, 2.80, 0.003); strip_light(fr, x0 + 0.02, x1 - 0.02, y, 2.775, LED, 0.060)
        # lines of light over the aisles between the shelves, hung from the deck
        for x in (-23.35, -20.15, -16.95, -13.55): bx(fr, 'f_black', x - 0.035, x + 0.035, -20.2, -12.2, 2.72, 2.80, 0.004); strip_light(fr, x - 0.024, x + 0.024, -16.2, 2.72, LED, 7.9) if False else fr.box(LED, (x - 0.024, -20.15, 2.716), (x + 0.024, -12.25, 2.722)); [fr.cyl('f_black', (x, y, 2.80), (x, y, CEIL - FL), 0.003, 5) for y in (-19.6, -16.2, -12.8)]
        for x in (-19.0,): fr.cyl('f_black', (x, SY + 0.02, 3.06), (x, -11.5, 3.06), 0.15, 18)
        for x in (-11.0,): bx(fr, 'f_black', x - 0.02, x + 0.02, -20.8, -10.4, 2.90, 2.94, 0.002)
    if F:
        for x, y0, y1, n in ((-11.0, -20.4, -10.8, 7),):                                    # heads on the track
            for k in range(n): track_head(x, y0 + (y1 - y0) * k / (n - 1), 2.90, 0.7 * (1 if k % 2 else -1))
        for k in range(22): y = -13.02 + 0.095 * k; fbx(fr, 'g_metal', EX - 1.98, EX - 0.07, y, y + 0.012, 0.006, 0.009)
        for k in range(16): y = SY + 0.3 + 0.62 * k; sspin(Frame(*fr((-19.0, y, 3.06)), 0.0), 'k_dark', 0, 0, [(0.0, 0.0)] * 2, 6); prism(fr, 'k_dark', [(-19.0 + 0.156 * math.cos(TAU * i / 18), 3.06 + 0.156 * math.sin(TAU * i / 18)) for i in range(18)], y, y + 0.02, 0.0)
        for (x, y) in ((-17.4, -9.0), (-10.4, -11.9), (-24.6, -12.6), (-13.4, -18.0)): camera(x, y, CEIL)
        exit_sign(EX - 0.26, -12.0, 2.62, 'W')
        # posters behind the front glass, seen from the forecourt
        for (y, c) in ((-19.3, 1), (-15.0, 2), (-9.9, 3)): px(fr, 's_promo%d' % c, EX + 0.128, y - 0.36, y + 0.36, 1.05, 2.00, 1)


def stone_floor():
    """Slabs of polished stone, 1.2 x 0.6 m in running bond, a dark joint round each; every slab is cut from another part of the
    block (its own piece of the picture, turned or not), so the veins stop at the joints as they do in a real floor."""
    R = random.Random(12); fr = S0k; fr.box('k_dark', (WX, SY, -0.02), (EX, NY, 0.0006)); j = 0.0022; row = 0; y = SY
    while y < NY - 0.01:
        y1 = min(y + 0.6, NY); x = WX - 0.4 * (row % 3); row += 1
        while x < EX - 0.01:
            x0, x1 = max(x, WX), min(x + 1.2, EX); x += 1.2
            if x1 - x0 < 0.02 or (x0 > -12.4 and y > -10.2): continue
            P = [(x0 + j, y + j), (x1 - j, y + j), (x1 - j, y1 - j), (x0 + j, y1 - j)]; u, v = R.uniform(0, 9), R.uniform(0, 9); s = R.choice((-1, 1)); t = R.choice((-1, 1)); uv = [(u + s * (p[0] - x0), v + t * (p[1] - y)) for p in P]
            for k in ((0, 1, 2), (0, 2, 3)): UVQ.extend(uv[i] for i in k); tri('k_floor', *[fr((P[i][0], P[i][1], 0.0015)) for i in k])
        y = y1


def track_head(x, y, z, lean):
    f = Frame(x, y, FL + z, 0.0); f.cyl('f_black', (0, 0, 0), (0, 0, -0.07), 0.012, 8); d = Vector((math.sin(lean) * 0.55, 0, -math.cos(lean))).normalized(); p = Vector((0, 0, -0.085)); f.cyl('f_black', p - d * 0.05, p + d * 0.10, 0.038, 18); f.cyl(BULB, p + d * 0.0985, p + d * 0.101, 0.030, 16)


def shop_lamps():
    """The room's lamps (lines `lightin` of gasstation.col): an even soft light from round ones under the deck, and over it spots of a
    warm white with a pool each - on the shelves' faces, the counters, the tables."""
    L = SHOPLAMPS
    def spot(x, y, z, s, i=22, o=60, d=(0, 0, -1)): L.append((x, y, FL + z, s, d, i, o))
    for (x, y) in ((-23.4, -18.0), (-18.5, -18.0), (-13.4, -18.0), (-23.4, -13.0), (-18.5, -13.0), (-13.4, -13.0), (-22.0, -8.4), (-17.0, -8.4), (-12.4, -8.0), (-19.2, -3.7)): L.append((x, y, FL + 2.30, SOFT, None, 0, 0))
    for x in (-23.35, -20.15, -16.95, -13.55):
        for y in (-18.2, -14.0): spot(x, y, 2.70, 0.50)
    for x in (-22.3, -20.9, -19.5, -18.3): spot(x, -5.10, 2.07, 0.22, 25, 60)
    for t in TILLS: spot(t, -5.15, 2.58, 0.40, 22, 52)
    for x in (-21.6, -18.4): spot(x, -4.4, 2.60, 0.45, 28, 64, (0, 0.55, -0.8))
    for y in (-19.4, -16.3): spot(-11.2, y, 2.86, 0.55, 24, 56)
    for (x, y) in ((-10.7, -3.7), (-10.6, -7.1)): spot(x, y, 2.74, 0.50, 26, 62)
    for x in (-23.0, -20.0, -15.4, -11.7): spot(x, SY + 1.5, 2.70, 0.50, 26, 60, (0, -0.55, -0.8))
SHOPLAMPS = []; SOFT = 0.42


def shop_kit():
    room(); fridge_wall(); kitchen_wall(); chiller(); reading_wall(); cash_point(); ice_chest(); fruit_table(); baskets(-8.72, -14.0); lockers()
    for (x, w, e) in GOND: gondola_(x, w, e)
    coffee_counter(); back_bar(); soffit(); queue_unit(); window_bar(); lounge(); planter_(-12.36, -9.55, -12.02, -4.90)
    for y in (-8.90, -6.70, -4.50): glass_pendant(BARX - 0.25, y, FL + 1.98, CEIL)
    if M: shop_lamps()


def shop_nav(node, link, spot):
    """Where the shop's people walk, look, queue, pay, work and sit (src/npc/npc_shop.cpp). spot(kind, x, y, z, fx, fy, aim)."""
    def seat(kind, x, y, h, fx, fy, aim=None): SEATS.append((kind, x, y, FL + h, fx, fy) + ((aim,) if aim else ()))
    node('m_door', -8.15, -12.0); node('m_in', -8.95, -12.0); node('m_x', -12.9, -11.0); link('w_mart', 'm_door', 'm_in', 'm_x')
    ax = (-23.45, -20.15, -16.95, -13.55)
    for i, x in enumerate(ax): node('a%ds' % i, x, -19.95); node('a%dn' % i, x, -11.0); link('a%ds' % i, 'a%dn' % i)
    link('a0s', 'a1s', 'a2s', 'a3s'); link('a0n', 'a1n', 'a2n', 'a3n', 'm_x')
    node('m_n', -15.1, -8.6); node('pd_s', -13.4, -5.0); node('pd_m', -13.4, -3.0); node('pd_n', -13.4, -1.0); link('m_x', 'm_n', 'pd_s', 'pd_m', 'pd_n'); link('a3n', 'm_n')
    node('q_in', -21.95, -8.7); node('q_w', -21.95, -6.45); node('till_c', -15.9, -6.3); link('a1n', 'q_in', 'q_w', 'till_c', 'pd_s')
    node('st_w', -24.35, -5.4); node('st_a', -24.0, -3.65); node('st_b', -19.0, -3.65); node('st_c', -15.9, -3.65); link('q_w', 'st_w', 'st_a', 'st_b', 'st_c')
    node('c_a', -10.45, -9.3); node('c_b', -10.45, -7.15); node('c_c', -10.45, -5.1); node('c_t', -10.73, -4.85); node('c_u', -10.73, -3.62); node('e_n', -10.7, -10.7); link('m_in', 'e_n', 'c_a', 'c_b', 'c_c', 'c_t', 'c_u'); link('e_n', 'm_x')
    # ---- at the shelves: 45 cm off them, what is looked at half a metre in
    def look(x, y, fx, fy, r=0.80, h=1.05): spot('browse', x, y, FL, fx, fy, (x + fx * r, y + fy * r, FL + h))
    R = random.Random(8)
    for i, (x, _, _) in enumerate(GOND):
        for k, y in enumerate((-17.7, -15.5, -13.3)): look(x - 0.92, y + 0.4 * (i % 2), 1.0, 0.0, 0.72, (1.0, 0.72, 1.25)[k]); look(x + 0.92, y - 0.5, -1.0, 0.0, 0.72, (1.25, 1.0, 0.72)[(k + i) % 3])
        look(x, GY1 + 0.84, 0.0, -1.0, 0.75, 0.95)
    for k, y in enumerate((-20.4, -18.4, -16.4, -14.4, -12.4, -10.6)): look(-24.38, y, -1.0, 0.0, 0.85, (1.25, 1.0, 1.4)[k % 3])
    for x in (-20.5, -18.8, -16.6, -14.6, -12.3, -11.2): look(x, SY + (1.42 if x > -17.6 else 1.30), 0.0, -1.0, 0.85, 1.15)
    look(-11.4, -14.85, 0.0, -1.0, 0.8, 0.70); look(-12.0, -17.45, 0.0, 1.0, 0.8, 0.95); look(-9.95, -18.85, 1.0, 0.0, 0.8, 0.85); look(-24.4, -6.2, -1.0, 0.0, 0.8, 1.2); look(-18.8, -8.45, 0.0, 1.0, 0.7, 0.8)
    for x in (-23.85, -23.25): spot('brew', x, SY + 1.27, FL, 0.0, -1.0, (x, SY + 0.48, FL + 1.10))
    # ---- the queue, its head at the till; who stands behind the counter
    spot('queue', TILLS[0], -5.95, FL, 0.0, 1.0, (TILLS[0] + 0.25, KY0 + 0.20, FL + KT + 0.10))
    for x in (-16.95, -17.80, -18.65, -19.50, -20.35): spot('queue', x, -6.50, FL, 1.0, 0.0, (TILLS[0], -5.0, FL + 1.4))
    spot('cashier', TILLS[0], -4.08, FL, 0.0, -1.0, (TILLS[0], KY0 + 0.36, FL + KT + 0.15))
    for (x, y, fy, h) in ((-21.55, -3.32, 1.0, 1.10), (-20.55, -3.32, 1.0, 1.10), (-19.2, -4.02, -1.0, 1.12), (-18.55, -3.32, 1.0, 1.0), (-22.0, -4.02, -1.0, 1.15)): spot('barista', x, y, FL, 0.0, fy, (x, y + fy * 0.55, FL + h))
    # ---- the cafe's seats: the stools (what stands before one: the board's edge), the bench, the chairs, the tubs
    for y in BAR_Y: seat('cafe', STOOLX, y, 0.78, 1.0, 0.0, (STOOLX + 0.50, y, FL + 1.09))
    seat('lounge', -10.73, NY - 0.32, 0.46, 0.0, -1.0)
    for (x, y) in CTAB: seat('bistro', x, y - 0.68, 0.465, 0.0, 1.0)
    for (x, y) in ARM: seat('lounge', x + 0.02, y, 0.46, 1.0, 0.0)

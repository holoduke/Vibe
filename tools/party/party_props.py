# The things of Afterglow: furniture, planting, lamps, bowling pins and balls, bottles and plates. Fronts look to -y.
def arcp(cx, cz, r, a0, a1, n, y=0.0): return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), y, cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
def _cush(t, g, x0, y0, z0, x1, y1, z1, r=.045): M.rbox(t.m(g), (x0, y0, z0), (x1, y1, z1), r, 4)


# ---- outdoors
@tmpl
def t_palm(t, k):
    rng = random.Random(k); H = 6.4 + 1.5 * rng.random(); lean = .5 * rng.random(); a = rng.random() * TAU; m = t.m('bark'); n = 16
    P = lambda u: (math.cos(a) * lean * u * u, math.sin(a) * lean * u * u, H * u); R = lambda u: .20 - .085 * u + .10 * max(0, .08 - u) / .08
    for i in range(n):                                          # the trunk's rings of old leaf scars
        p, q = P(i / n), P((i + 1) / n); M.cyl(m, p, q, R(i / n) + .012, 10, False, R((i + 1) / n) - .008)
    c = P(1.0); M.ellip(t.m('bark'), (c[0], c[1], c[2] - .1), .2, .2, .34, 12, 8)
    for i in range(19):
        az = TAU * i / 19 * 2.618 + rng.random() * .3; up = 1.25 - 1.9 * (i / 19); L = 2.5 + .7 * rng.random(); pts = []; x = 0; z = 0; e = up
        for s in range(11): pts.append((c[0] + math.cos(az) * x, c[1] + math.sin(az) * x, c[2] + z)); x += math.cos(e) * L / 10; z += math.sin(e) * L / 10; e -= .19
        M.tube(t.m('stalk'), pts, .016, 5); sx, sy = -math.sin(az), math.cos(az); g = t.m('leaf' if i % 5 else 'leaf_y')
        for s in range(1, 27):
            u = s / 27 * 10; j = min(9, int(u)); f = u - j; b = tuple(pts[j][q] * (1 - f) + pts[j + 1][q] * f for q in range(3)); w = .62 * math.sin(math.pi * min(1, .12 + .9 * s / 27)) ** .7 + .05; d = tuple(pts[j + 1][q] - pts[j][q] for q in range(3)); dl = M.v_len(d); d = tuple(q / dl for q in d)
            for sd in (-1, 1):
                tip = (b[0] + sx * sd * w + d[0] * w * .55, b[1] + sy * sd * w + d[1] * w * .55, b[2] + d[2] * w * .5 - w * .42); mid = tuple((b[q] * .5 + tip[q] * .5) + (0, 0, .05)[q] for q in range(3)); o = tuple(q * .031 for q in d)
                for (A, B, ow) in ((b, mid, 1.0), (mid, tip, .0)):
                    p0 = tuple(A[q] - o[q] for q in range(3)); p1 = tuple(A[q] + o[q] for q in range(3)); q0 = tuple(B[q] - o[q] * ow for q in range(3)); q1 = tuple(B[q] + o[q] * ow for q in range(3))
                    g.tri(p0, p1, q1); g.tri(q1, p1, p0)
                    if ow: g.tri(p0, q1, q0); g.tri(q0, q1, p0)
def palm(x, y, z):
    with zone('p', 260): stamp(W, t_palm(int(abs(x) * 3 + abs(y)) % 5), x, y, z, RNG.random() * TAU)
def mast(x, y):
    """A slim double-headed lantern on a tapering post."""
    with zone('p', 300):
        W.cyl('dark', (x, y, .1), (x, y, 7.4), .075, 14, .045); W.lathe('dark', [(.17, 0), (.17, .05), (.12, .12), (.09, .5), (.075, .55)], x, y, .15, 16); W.solid(x - .12, y - .12, 0, x + .12, y + .12, 7)
        for s in (-1, 1): W.tube('dark', [(x, y, 6.9), (x + s * .35, y, 7.3), (x + s * 1.0, y, 7.42), (x + s * 1.2, y, 7.42)], .028, 8); W.r('dark', x + s * .95, y - .16, 7.36, x + s * 1.75, y + .16, 7.45, .03); W.r('lamp_l', x + s * 1.02, y - .12, 7.345, x + s * 1.68, y + .12, 7.365, .004)
    OUTL.append((x, y, 6.9))
def fountain(x, y):
    f = Fr(x, y, .18); R = 3.1
    f.lathe('stone_k', [(R + .42, 0), (R + .45, .38), (R + .41, .46), (R - .02, .46), (R - .05, .42), (R - .05, .05)], seg=64); f.lathe('tile', [(0.0, .06), (R - .04, .06)], seg=48)
    f.lathe('water', [(0.0, .36), (R - .04, .36)], seg=48); f.ring('lamp_v', 0, 0, .30, R - .1, .015, 64, 6)
    # a sculpture: three bronze ribbons that turn into a flame round a glass ball
    for k in range(3):
        pts = [((.95 - .72 * (i / 40)) * math.cos(TAU * k / 3 + i / 40 * 4.6), (.95 - .72 * (i / 40)) * math.sin(TAU * k / 3 + i / 40 * 4.6), .3 + 3.4 * (i / 40)) for i in range(41)]
        m = M.Mesh()
        for a, b in zip(pts, pts[1:]):
            w0, w1 = [.26 * math.sin(math.pi * min(1, .08 + (p[2] - .3) / 3.4 * .92)) for p in (a, b)]
            for s in (1, -1): q = [(a[0], a[1], a[2] - w0), (b[0], b[1], b[2] - w1), (b[0], b[1], b[2] + w1), (a[0], a[1], a[2] + w0)]; m.quad(*(q if s > 0 else q[::-1]))
        f.add('bronze_p', m); f.tube('bronze_p', [(p[0], p[1], p[2] + .26 * math.sin(math.pi * min(1, .08 + (p[2] - .3) / 3.4 * .92))) for p in pts], .018, 8)
    f.ball('globe', 0, 0, 1.7, .34, seg=28, rings=18); f.cyl('bronze_p', (0, 0, .3), (0, 0, 1.4), .05, 14)
    f.solid(-R - .3, -R * .75, 0, R + .3, R * .75, .46); f.solid(-R * .75, -R - .3, 0, R * .75, R + .3, .46); OUTL.append((x, y, 2.2)); RIG.append('fountain %.3f %.3f %.3f' % (x, .54, -y))
    for a in range(8): t = TAU * a / 8; f.lathe('steel', [(.03, .3), (.03, .44), (.018, .5)], 2.1 * math.cos(t), 2.1 * math.sin(t), 0, 10); RIG.append('jet %.3f %.3f %.3f' % (x + 2.1 * math.cos(t), .7, -(y + 2.1 * math.sin(t))))
def planter_box(x, y, w, d):
    f = Fr(x, y, .18); f.r('render_d', -w / 2, -d / 2, 0, w / 2, d / 2, .52, .04, 3); f.r('soil', -w / 2 + .09, -d / 2 + .09, .4, w / 2 - .09, d / 2 - .09, .47, .02)
    f.r('lamp_l', -w / 2 + .1, -d / 2 - .004, .02, w / 2 - .1, -d / 2 + .01, .035, .003); f.solid(-w / 2, -d / 2, 0, w / 2, d / 2, .52); planter(x - w / 2 + .15, y - d / 2 + .15, x + w / 2 - .15, y + d / 2 - .15, .65)
def bench(x, y, a):
    f = Fr(x, y, .18, a)
    for i in range(7): f.r('walnut', -1.1, -.24 + i * .068, .42, 1.1, -.18 + i * .068, .462, .008)
    for s in (-.8, .8): f.tube('dark', [(s, -.2, 0), (s, -.22, .40), (s, .2, .41), (s, .18, 0)], .02, 8)
    f.solid(-1.1, -.25, 0, 1.1, .25, .46)
def bollard(x, y): W.lathe('steel', [(.075, .16), (.075, .95), (.07, .985), (.0, 1.0)], x, y, 0, 18); W.lathe('refl', [(.077, .74), (.077, .84)], x, y, 0, 18); W.solid(x - .08, y - .08, 0, x + .08, y + .08, 1)
def bollard_light(x, y): W.lathe('dark', [(.07, .16), (.07, .78)], x, y, 0, 16); W.lathe('lamp_l', [(.06, .78), (.06, .88)], x, y, 0, 16); W.lathe('dark', [(.075, .88), (.075, .94), (.0, .96)], x, y, 0, 16)
def bike_rack(x, y):
    for i in range(6): W.tube('steel', [(x - .0, y + i * .8, .18)] + [(x, y + i * .8 + .3 - .3 * math.cos(a * math.pi / 8), .75 + .22 * math.sin(a * math.pi / 8)) for a in range(9)] + [(x, y + i * .8 + .6, .18)], .024, 10)
    W.solid(x - .05, y, 0, x + .05, y + 4.6, .9)
def bin_(x, y): f = Fr(x, y, .18); f.r('dark', -.22, -.22, .03, .22, .22, .95, .03, 3); f.r('steel', -.24, -.24, .95, .24, .24, 1.0, .012); f.r('hole', -.14, -.225, .68, .14, -.215, .84, .004); f.solid(-.22, -.22, 0, .22, .22, 1)
def menu_stand(x, y): f = Fr(x, y, .18, .3); f.cyl('bronze', (0, 0, 0), (0, 0, 1.35), .02, 12); f.lathe('bronze', [(.19, 0), (.19, .02), (.03, .035)], seg=24); f.r('bronze', -.26, -.03, 1.1, .26, .0, 1.75, .01); pic(f, 'cells_lit', -.24, .24, 1.12, 1.73, -.034, cell_uv(2))
def totem(x, y):
    """The sign by the road: a tall blade of dark metal, the name up it in light."""
    f = Fr(x, y, -.3, 0); f.r('stone_k', -1.6, -.6, -1.2, 1.6, .6, .55, .04); f.r('dark', -1.15, -.22, .5, 1.15, .22, 8.6, .05, 3)
    for s in (0, math.pi):
        q = f.sub(0, 0, 0, s); pic(q, 'mural_lit', -1.0, 1.0, .9, 2.5, -.226, (.08, 0, .62, 1755 / A4)); q.r('neon_o', -1.05, -.24, 2.66, 1.05, -.222, 2.70, .005); q.r('neon_v', -1.05, -.24, 8.3, 1.05, -.222, 8.34, .005)
        for i, ch in enumerate('AFTERGLOW'): text(q, 'sign_face', ch, .72, 0, -.235, 7.62 - i * .58, .012); neon(q, 'neon_o', ch, .72, 0, -.262, 7.62 - i * .58, .010)
    f.solid(-1.6, -.6, 0, 1.6, .6, 8.6); OUTL.append((x, y - 1.6, 2.6))
def parasol(x, y):
    f = Fr(x, y, .18); f.lathe('stone_k', [(.34, 0), (.34, .06), (.05, .09)], seg=24); f.cyl('walnut', (0, 0, .05), (0, 0, 2.75), .025, 12); m = M.Mesh(); n = 8; R = 1.55
    for i in range(n):
        a, b = TAU * i / n, TAU * (i + 1) / n; A, B, C = (R * math.cos(a), R * math.sin(a), 2.15), (R * math.cos(b), R * math.sin(b), 2.15), (0, 0, 2.72); m.tri(A, B, C); m.tri(C, B, A); D, E = (A[0], A[1], 1.99), (B[0], B[1], 1.99); m.quad(D, E, B, A); m.quad(A, B, E, D); f.cyl('walnut', (0, 0, 2.62), (A[0] * .98, A[1] * .98, 2.12), .009, 6)
    f.add('canvas', m)
def skip_bin(x, y): f = Fr(x, y, TOP); f.r('bin_g', -.62, -.5, .14, .62, .5, 1.05, .05, 3); f.r('dark', -.66, -.54, 1.05, .66, .54, 1.14, .03); [f.cyl('dark', (sx * .5, sy * .38, .08), (sx * .5 + .05, sy * .38, .08), .08, 14) for sx in (-1, 1) for sy in (-1, 1)]; f.solid(-.62, -.5, 0, .62, .5, 1.1)
def charger(x, y): 
    with zone('p', 120): f = Fr(x, y, TOP, math.pi); f.r('white', -.17, -.10, 0, .17, .10, 1.45, .05, 3); f.r('glass_k', -.12, -.106, 1.0, .12, -.098, 1.32, .01); f.r('led_g', -.12, -.106, .92, .12, -.099, .94, .003); f.tube('dark', [(.17, 0, 1.1), (.27, -.05, .8), (.26, -.08, .35), (.2, -.12, .75)], .014, 8); f.solid(-.17, -.1, 0, .17, .1, 1.45)


# ---- seats and tables
@tmpl
def t_chair_out(t):
    for sx in (-.2, .2): M.tube(t.m('dark'), [(sx, -.2, 0), (sx, -.19, .43), (sx, .18, .44), (sx, .24, .86)], .012, 8); M.tube(t.m('dark'), [(sx, .22, 0), (sx, .17, .44)], .012, 8)
    M.rbox(t.m('wicker'), (-.22, -.22, .44), (.22, .2, .475), .015, 3); M.rbox(t.m('wicker'), (-.22, .20, .56), (.22, .235, .88), .015, 3)
@tmpl
def t_chair(t, cloth):
    """A dining chair: an ash frame with a padded shell."""
    for sx in (-1, 1): M.cyl(t.m('oak'), (sx * .22, -.21, 0), (sx * .17, -.16, .43), .013, 10, True, .018); M.cyl(t.m('oak'), (sx * .23, .25, 0), (sx * .17, .16, .43), .013, 10, True, .018)
    _cush(t, cloth, -.235, -.235, .40, .235, .21, .49); m = t.m(cloth); n = 14
    for i in range(n):                                          # the back: a bowed shell, thick at the middle
        q = []
        for a in (-1.05 + 2.1 * i / n, -1.05 + 2.1 * (i + 1) / n):
            for r in (.25, .30): q.append((r * math.sin(a) * .98, -.02 + r * math.cos(a) * .92))
        z = [.47, .80 - .05 * abs(i - n / 2) / n * 2]; (a, b, c, d) = q; m.quad((c[0], c[1], z[0]), (a[0], a[1], z[0]), (a[0], a[1], z[1]), (c[0], c[1], z[1])); m.quad((b[0], b[1], z[0]), (d[0], d[1], z[0]), (d[0], d[1], z[1]), (b[0], b[1], z[1])); m.quad((a[0], a[1], z[1]), (b[0], b[1], z[1]), (d[0], d[1], z[1]), (c[0], c[1], z[1]))
@tmpl
def t_table_round(r_, *a):
    pass
def _table(t, r_, top, h=.75):
    M.lathe(t.m(top), [(0, h - .0), (r_ - .01, h), (r_, h - .008), (r_, h - .025), (r_ - .02, h - .03), (0, h - .03)][::-1], 36); M.lathe(t.m('dark'), [(.24, 0), (.24, .012), (.04, .035), (.026, .08), (.026, h - .08), (.10, h - .03)], 24)
@tmpl
def t_table_round(t, r_): _table(t, r_, 'walnut')
@tmpl
def t_table_stone(t, r_): _table(t, r_, 'marble')
@tmpl
def t_stool(t, cloth):
    M.lathe(t.m('bronze'), [(.21, 0), (.21, .012), (.05, .04), (.024, .09), (.024, .68)], 24); M.torus(t.m('bronze'), (0, 0, .28), .17, .011, 28, 8); [M.cyl(t.m('bronze'), (0, 0, .28), (.165 * math.cos(a), .165 * math.sin(a), .28), .007, 6) for a in (0, TAU / 3, 2 * TAU / 3)]
    M.lathe(t.m(cloth), [(.05, .67), (.18, .68), (.205, .71), (.205, .75), (.18, .785), (0, .79)], 28); M.tube(t.m(cloth), [(.19 * math.sin(a), .19 * math.cos(a), .90) for a in [-1.2 + 2.4 * i / 14 for i in range(15)]], .03, 10, True); [M.cyl(t.m('bronze'), (s * .13, .14, .74), (s * .13, .145, .9), .008, 8) for s in (-1, 1)]
def booth(f, L, cloth='velvet', depth=.62, h=1.12, ends=(True, True)):
    """A straight upholstered bench L long along x, its front to -y, buttoned back, a plinth with a line of light."""
    f.r('dark', -L / 2 + .03, -depth + .1, 0, L / 2 - .03, 0, .13, .01); f.r(cloth + '_s', -L / 2, -depth, .12, L / 2, -.02, .47, .05, 4)
    f.add(cloth, M.rbox(M.Mesh(), (-L / 2, -.17, .42), (L / 2, .0, h), .05, 4)); f.r('walnut', -L / 2 - .01, -.02, .1, L / 2 + .01, .04, h + .04, .012)
    for e, on in zip((-1, 1), ends):
        if on: f.r(cloth + '_s', e * L / 2 - (.12 if e > 0 else 0), -depth, .12, e * L / 2 + (0 if e > 0 else .12), 0, .68, .05, 4)
    f.solid(-L / 2, -depth, 0, L / 2, .04, .47); f.solid(-L / 2, -.17, 0, L / 2, .04, h)
@tmpl
def t_lounge(t, cloth):
    _cush(t, cloth, -.40, -.40, .24, .40, .30, .44, .06); _cush(t, cloth, -.42, .20, .24, .42, .42, .80, .08)
    for s in (-1, 1): _cush(t, cloth, s * .42 - .07, -.40, .20, s * .42 + .07, .36, .60, .06); [M.cyl(t.m('oak'), (s * .33, y, 0), (s * .33, y, .24), .016, 10, True, .024) for y in (-.32, .32)]
@tmpl
def t_sofa(t, cloth, L):
    n = max(2, round(L / .8)); _cush(t, cloth, -L / 2, -.42, .16, L / 2, .42, .30, .04); _cush(t, cloth, -L / 2, .22, .26, L / 2, .46, .78, .08)
    for i in range(n): _cush(t, cloth, -L / 2 + .12 + (L - .24) * i / n, -.44, .28, -L / 2 + .12 + (L - .24) * (i + 1) / n - .01, .22, .46, .055); _cush(t, 'cush_a' if i % 2 else 'cush_b', -L / 2 + .2 + (L - .24) * i / n, .10, .47, -L / 2 + .2 + (L - .24) * i / n + .42, .22, .80, .055)
    for s in (-1, 1): _cush(t, cloth, s * (L / 2 - .06) - .07, -.42, .16, s * (L / 2 - .06) + .07, .42, .58, .06); M.rbox(t.m('oak'), (s * (L / 2 - .2) - .03, -.36, 0), (s * (L / 2 - .2) + .03, .36, .17), .008)
def seat_col(f, x, y, r=.2, h=.46): f.solid(x - r, y - r, 0, x + r, y + r, h)


# ---- small things
@tmpl
def t_bottle(t, k):
    r, h, n = ((.036, .20, .10), (.041, .17, .07), (.032, .23, .09), (.046, .14, .11), (.034, .19, .12))[k % 5]
    M.lathe(t.m(('btl_g', 'btl_a', 'btl_c', 'btl_b', 'btl_r')[k % 5]), [(r * .9, 0), (r, .008), (r, h), (r * .8, h + .025), (.013, h + .055), (.013, h + n), (.016, h + n + .003), (.016, h + n + .016)], 10)
    M.lathe(t.m(('lab_w', 'lab_y', 'lab_k')[k % 3]), [(r + .0008, h * .25), (r + .0008, h * .78)], 10); M.lathe(t.m(('dark', 'bronze', 'steel')[k % 3]), [(.0165, h + n), (.0165, h + n + .03), (.0, h + n + .032)], 10)
def bottles(f, x0, x1, y, z, seed=0, step=.092):
    x = x0 + .05; k = seed
    while x < x1 - .03: stamp(f, t_bottle((k * 7 + k // 3) % 5), x, y + .02 * math.sin(k * 2.3), z); x += step + .012 * math.sin(k * 1.7); k += 1
@tmpl
def t_wine(t, full):
    M.lathe(t.m('glass_t'), [(.034, 0), (.034, .002), (.004, .008), (.0035, .09), (.02, .10), (.038, .13), (.036, .17), (.030, .20)], 18)
    if full: M.lathe(t.m('wine'), [(0, .106), (.022, .106), (.036, .13), (0, .131)], 16)
@tmpl
def t_tumbler(t, k): M.lathe(t.m('glass_t'), [(.034, 0), (.038, .10)], 16, cap0=True); M.lathe(t.m(('drink_a', 'drink_g', 'drink_r')[k % 3]), [(.032, .008), (.036, .068), (0, .069)], 14)
@tmpl
def t_beer(t): M.lathe(t.m('glass_t'), [(.03, 0), (.041, .16)], 16, cap0=True); M.lathe(t.m('drink_a'), [(.028, .006), (.038, .132)], 14); M.lathe(t.m('foam'), [(.038, .132), (.0385, .150), (0, .154)], 14)
@tmpl
def t_plate(t, k):
    M.lathe(t.m('china'), [(.075, 0), (.085, .004), (.125, .016), (.132, .021), (.131, .024), (.09, .012), (0, .011)], 20)
    if k >= 0:
        u0, v0, u1, v1 = cell_uv(18 + k % 7); m = t.m('cells'); n = 16; cu, cv, ru, rv = (u0 + u1) / 2, (v0 + v1) / 2, (u1 - u0) * .36, (v1 - v0) * .36; R = .108
        for i in range(n):                                    # the food: the picture domed up from the plate
            for j in range(3):
                P = lambda a, q: ((R * q * math.cos(a), R * q * math.sin(a), .0135 + .020 * (1 - q * q) ** .7 * (1 + .25 * math.sin(3 * a + k))), (cu + ru * q * math.cos(a), cv - rv * q * math.sin(a)))
                a0, a1, q0, q1 = TAU * i / n, TAU * (i + 1) / n, j / 3, (j + 1) / 3; A, B, C, D = P(a0, q0), P(a0, q1), P(a1, q1), P(a1, q0); m.quad(A[0], B[0], C[0], D[0], t=[A[1], B[1], C[1], D[1]])
@tmpl
def t_cutlery(t):
    for s in (-1, 1): M.rbox(t.m('steel'), (s * .165 - .006, -.09, .001), (s * .165 + .006, .02, .004), .0015, 1); M.rbox(t.m('steel'), (s * .165 - .011, .02, .001), (s * .165 + .011, .085, .004), .0015, 1)
    M.rbox(t.m('napkin'), (.19, -.08, .001), (.25, .08, .009), .003, 2)
@tmpl
def t_candle(t): M.lathe(t.m('glass_t'), [(.03, 0), (.04, .03), (.036, .09)], 16, cap0=True); M.lathe(t.m('wax'), [(.028, .004), (.032, .05), (0, .05)], 14); M.ellip(t.m('flame'), (0, 0, .068), .006, .006, .016, 8, 6)
def laid(f, x, y, z, seat_as, k=0, r_=.27):
    """A round table laid for its guests: a plate, a glass, cutlery before each; a candle in the middle."""
    stamp(f, t_candle(), x, y, z)
    for i, a in enumerate(seat_as):
        q = f.sub(x, y, z, a); stamp(q, t_plate((k + i * 5) % 8), 0, r_ * 0 + .27); stamp(q, t_cutlery(), 0, .27); stamp(q, t_wine((k + i) % 2 == 0) if (k + i) % 3 else t_tumbler(k + i), -.13, .12)
@tmpl
def t_pendant(t, k):
    if k == 0: M.lathe(t.m('bronze'), [(.24, 0), (.235, .02), (.16, .12), (.05, .20), (.03, .24)], 32); M.lathe(t.m('shade_in'), [(.03, .235), (.05, .195), (.155, .118), (.23, .018)], 32); M.ellip(t.m('bulb'), (0, 0, .07), .05, .05, .05, 16, 10)
    elif k == 1: M.ellip(t.m('globe'), (0, 0, 0), .15, .15, .15, 24, 16); M.lathe(t.m('bronze'), [(.05, .13), (.04, .19), (.01, .2)], 16)
    else: M.lathe(t.m('rattan'), [(.34, 0), (.36, .05), (.30, .22), (.12, .32), (.03, .34)], 28); M.lathe(t.m('shade_in'), [(.03, .335), (.12, .31), (.295, .215), (.355, .05)], 28); M.ellip(t.m('bulb'), (0, 0, .12), .05, .05, .05, 16, 10)
def pendant(f, x, y, z, top, k=0): stamp(f, t_pendant(k), x, y, z); f.cyl('dark', (x, y, z + .2), (x, y, top), .004, 6)
@tmpl
def t_plant(t, k):
    rng = random.Random(k); h = .42 + .1 * (k % 3); M.lathe(t.m('pot' if k % 2 else 'render_d'), [(.15, 0), (.20, .05), (.23, h - .05), (.235, h), (.21, h), (.2, h - .05), (0, h - .05)], 24)
    for i in range(16):
        a = TAU * i * .382 + rng.random() * .4; up = .9 + .5 * rng.random(); L = .75 + .7 * rng.random(); pts = []; r_, z, e = .03, h - .05, up + .35
        for s in range(7): pts.append((r_ * math.cos(a), r_ * math.sin(a), z)); r_ += math.cos(e) * L / 7; z += math.sin(e) * L / 7; e -= .13
        M.tube(t.m('stalk'), pts[:5], .008, 5); g = t.m('leaf'); w = .10 + .05 * rng.random(); sx, sy = -math.sin(a), math.cos(a)
        for s in range(2, 6):
            w0, w1 = [w * math.sin(math.pi * (q - 1.7) / 4.4) for q in (s, s + 1)]; A, B = pts[s], pts[min(6, s + 1)]
            for sd in (-1, 1): q = [A, B, (B[0] + sx * sd * w1, B[1] + sy * sd * w1, B[2] + .03 * w1 / .1), (A[0] + sx * sd * w0, A[1] + sy * sd * w0, A[2] + .03 * w0 / .1)]; g.quad(*q); g.quad(*q[::-1])
def speaker(f, x, y, z, h=1.3, w=.62): f.r('dark', x - w / 2, y - .3, z, x + w / 2, y + .3, z + h, .02); f.r('mesh_k', x - w / 2 + .03, y - .312, z + .03, x + w / 2 - .03, y - .30, z + h - .03, .008); f.lathe('dark', [(.0, 0), (.1, 0)], x, y, z + h, 16)


# ---- bowling
PIN = [(.0258, 0), (.0286, .008), (.034, .03), (.047, .072), (.0562, .1143), (.0606, .149), (.0572, .184), (.047, .216), (.034, .2445), (.0252, .270), (.0232, .288), (.0245, .310), (.0290, .333), (.0322, .348), (.0304, .364), (.0218, .3765), (.0105, .381), (.0, .3815)]
def pin_mesh(seg): m = M.lathe(M.Mesh(), PIN, seg, cap0=True); return m
def pin_stripes(seg):
    m = M.Mesh(); M.lathe(m, [(.0296, .2560), (.0263, .2660)], seg); M.lathe(m, [(.0246, .2745), (.0240, .2825)], seg); return m
BALL_R = .1085
def ball_with_holes(f, g, x=0.0, y=0.0, z=0.0):
    f.ball(g, x, y, z, BALL_R, seg=22, rings=14)
    for dx, dy in ((-.014, .012), (.014, .012), (0, -.03)): n = M.v_norm((dx, dy, .1)); p = (x + n[0] * BALL_R, y + n[1] * BALL_R, z + n[2] * BALL_R); f.cyl('hole', (p[0] - n[0] * .002, p[1] - n[1] * .002, p[2] - n[2] * .002), (p[0] + n[0] * .0006, p[1] + n[1] * .0006, p[2] + n[2] * .0006), .0105, 8)
def pin_sign(x, y, z):
    """The corner's sign: a bowling pin 3 m high and a ball in glass tubes on a dark back."""
    f = Fr(x, y, z); s = 8.4; out = [(r * s, h * s) for r, h in PIN]; full = [(-a, b) for a, b in out] + [(a, b) for a, b in out[::-1]]
    f.sub(0, .12).add('dark', _flat(full)); f.tube('neon_w', [(a, 0, b) for a, b in full], .026, 10, True)
    for h0 in (.262, .280): f.tube('neon_r', [(-.026 * s, -.03, h0 * s), (.026 * s, -.03, h0 * s)], .026, 10)
    c = [(1.35 + .85 * math.cos(TAU * i / 40), .95 + .85 * math.sin(TAU * i / 40)) for i in range(40)]; f.sub(0, .12).add('dark', _flat(c)); f.tube('neon_v', [(a, 0, b) for a, b in c], .026, 10, True)
    for dx, dz in ((-.18, .30), (.12, .34), (0, .02)): f.tube('neon_v', [(1.3 + dx + .09 * math.cos(TAU * i / 16), -.01, 1.1 + dz + .09 * math.sin(TAU * i / 16)) for i in range(16)], .018, 8, True)
    for k in range(3): f.tube('neon_o', [(2.45 + .1 * k, 0, .55 + .4 * k), (3.5 + .25 * (k % 2), 0, .55 + .4 * k)], .022, 8)
    f.solid(-.6, -.1, 0, 3.6, .2, 3.2)
def _flat(pts):
    """An outline in xz as a thin plate (a fan from its middle)."""
    m = M.Mesh(); cx, cz = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
    for a, b in zip(pts, pts[1:] + pts[:1]):
        for y, d in ((0, 1), (.05, -1)):
            q = [(cx, y, cz), (a[0], y, a[1]), (b[0], y, b[1])]; m.tri(*q); m.tri(*q[::-1])
        m.quad((a[0], 0, a[1]), (b[0], 0, b[1]), (b[0], .05, b[1]), (a[0], .05, a[1])); m.quad((a[0], .05, a[1]), (b[0], .05, b[1]), (b[0], 0, b[1]), (a[0], 0, a[1]))
    return m

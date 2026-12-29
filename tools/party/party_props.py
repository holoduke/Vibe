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
# THE BOTTLES are the beach bar's (2026-12-23, the owner: "use the same ones in the club"): its brands, its labels in the goods atlas (material
# `label`, texture slot 47), the glass, cap and drink of each - tools/beach/labels.py is the one table of them.
exec(open(os.path.join(ROOT, 'tools', 'beach', 'labels.py'), encoding='utf-8').read())
SHAPE_NAMES = ('wine', 'squat', 'tall', 'round', 'square', 'beer')
BRANDS = [(i, sh) for sh in SHAPE_NAMES for i, L in enumerate(LABELS) if sh in L[5]]
_PROF = { 'wine': [(.034, .0), (.0375, .006), (.038, .17), (.034, .192), (.018, .222), (.0142, .240), (.0135, .302), (.0162, .305), (.0162, .32)],
          'squat': [(.043, .0), (.0465, .006), (.047, .140), (.043, .156), (.026, .176), (.0145, .198), (.014, .262), (.017, .265), (.017, .28)],
          'tall': [(.029, .0), (.0315, .005), (.032, .20), (.029, .222), (.015, .258), (.0122, .275), (.012, .332), (.015, .335), (.015, .35)],
          'round': [(.047, .0), (.0515, .008), (.052, .125), (.047, .146), (.028, .172), (.0155, .190), (.015, .232), (.018, .235), (.018, .25)],
          'beer': [(.027, .0), (.0298, .005), (.030, .118), (.026, .140), (.0135, .168), (.0118, .180), (.0115, .196), (.0132, .198), (.0132, .205)] }
def _drink(name):
    x, y = liquid_tile(name); return ((x + 32) / LABEL_ATLAS, (y + 32) / LABEL_ATLAS)
def _liquid(m, name, prof, fill, seg=10, inset=.93):
    pts = []; tile = _drink(name)
    for k, (r, z) in enumerate(prof):
        if z >= fill: r0, z0 = prof[k - 1]; pts.append(((r0 + (r - r0) * (fill - z0) / (z - z0)) * inset, fill)); break
        pts.append((r * inset, max(z, .004)))
    if name == 'clear': pts = [(pts[-1][0], pts[-1][1] - .004), pts[-1]]
    M.lathe(m, pts + [(0, pts[-1][1])], seg, uvf=lambda i, k: tile)
@tmpl
def t_bottle(t, k):
    """Bottle k: every brand in every shape it is sold in. Its label to -y."""
    i, sh = BRANDS[k % len(BRANDS)]; name, _, _, gl, cap, _, drink = LABELS[i]; u0, v0, u1, v1 = label_uv(i); rng = random.Random(k * 7 + 1); m = t.m('label')
    if sh == 'square':
        M.rbox(t.m(gl), (-.040, -.040, 0), (.040, .040, .186), .009, 3); M.lathe(t.m(gl), [(.036, .184), (.030, .196), (.0142, .214), (.013, .265)], 14); w, z0 = .030, .046; z1 = z0 + 2 * w / LABEL_ASPECT
        M.rbox(m, (-.0355, -.0355, .004), (.0355, .0355, .178 if rng.random() > .3 else rng.uniform(.06, .15)), .008, 2, uvf=lambda p, n: _drink(drink)) if drink != 'clear' else None
        m.quad((-w, -.0408, z0), (w, -.0408, z0), (w, -.0408, z1), (-w, -.0408, z1), t=[(u0, v1), (u1, v1), (u1, v0), (u0, v0)]); M.lathe(t.m(cap), [(.0165, .254), (.0165, .286), (.0150, .290), (0, .291)], 14); return
    prof = _PROF[sh]; M.lathe(t.m(gl), prof, 14); R_ = prof[2][0] + .0012
    fill = prof[2][1] + .7 * (prof[-3][1] - prof[2][1]) if sh in ('wine', 'beer') or rng.random() > .3 else rng.uniform(.3, .95) * prof[2][1]
    _liquid(m, drink, prof, fill, 10 if sh != 'beer' else 8)
    top = prof[-1][1]; M.lathe(t.m(cap), [(prof[-1][0] + .0018, top - .014), (prof[-1][0] + .0018, top + .009), (prof[-1][0] - .001, top + .012), (0, top + .0125)], 12)
    if sh == 'wine': M.lathe(t.m(cap), [(prof[5][0] + .0012, prof[5][1] + .002), (prof[6][0] + .0012, prof[6][1])], 12)
    z0, h = { 'wine': (.045, .095), 'squat': (.028, .098), 'tall': (.060, .105), 'round': (.026, .088), 'beer': (.030, .072) }[sh]; ang = min(h * LABEL_ASPECT / R_, 2.7); n = 8
    for q in range(n):
        a0, a1 = -math.pi / 2 + ang * (q / n - .5), -math.pi / 2 + ang * ((q + 1) / n - .5); A, B = (math.cos(a0), math.sin(a0), 0), (math.cos(a1), math.sin(a1), 0); ua, ub = u0 + (u1 - u0) * q / n, u0 + (u1 - u0) * (q + 1) / n
        m.quad((A[0] * R_, A[1] * R_, z0), (B[0] * R_, B[1] * R_, z0), (B[0] * R_, B[1] * R_, z0 + h), (A[0] * R_, A[1] * R_, z0 + h), n=[A, B, B, A], t=[(ua, v1), (ub, v1), (ub, v0), (ua, v0)])
SPIRITS = [k for k, (i, sh) in enumerate(BRANDS) if sh not in ('wine', 'beer')]; WINES = [k for k, (i, sh) in enumerate(BRANDS) if sh == 'wine']; BEERS = [k for k, (i, sh) in enumerate(BRANDS) if sh == 'beer']
def bottles(f, x0, x1, y, z, seed=0, step=.104, kinds=None):
    """A row on a shelf, its labels to -y: twos and threes of a brand together, as a bar has them."""
    x = x0 + .06; k = seed; kinds = kinds or SPIRITS; b = kinds[(seed * 5) % len(kinds)]; left = 1 + seed % 3
    while x < x1 - .04:
        stamp(f, t_bottle(b), x, y + .012 * math.sin(k * 2.3), z, .35 * math.sin(k * 3.1)); x += step + .010 * math.sin(k * 1.7); k += 1; left -= 1
        if left <= 0: b = kinds[(b * 3 + k * 5 + 2) % len(kinds)]; left = 1 + (k * 7) % 3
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
def ball_with_holes(f, g, x=0.0, y=0.0, z=0.0):      # (drilled for a hand: middle finger, ring finger, thumb - people/bowler_pose.h kHole)
    f.ball(g, x, y, z, BALL_R, seg=22, rings=14)
    for n in ((-0.0948, 0.3454, 0.9336), (0.0948, 0.5223, 0.8475), (0.0000, -0.4380, 0.8990)): p = (x + n[0] * BALL_R, y + n[1] * BALL_R, z + n[2] * BALL_R); f.cyl('hole', (p[0] - n[0] * .002, p[1] - n[1] * .002, p[2] - n[2] * .002), (p[0] + n[0] * .0006, p[1] + n[1] * .0006, p[2] + n[2] * .0006), .0105, 8)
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


# ---- behind and on a bar (2026-12-23): each stands on z 0, its front to -y
@tmpl
def t_cocktail(t, k):
    """0 a coupe, 1 a highball with ice, a straw and a slice, 2 a short one with a block of ice, 3 a martini with an olive."""
    g, m = t.m('glass_t'), t.m('label')
    if k == 0: M.lathe(g, [(.034, 0), (.033, .002), (.004, .008), (.0035, .085), (.018, .095), (.046, .125), (.048, .145)], 20); tile = _drink('pink'); M.lathe(m, [(.004, .092), (.040, .122), (.044, .134), (0, .134)], 18, uvf=lambda i, q: tile); M.ellip(t.m('foam'), (0, 0, .134), .030, .030, .003, 14, 6)
    elif k == 1:
        M.lathe(g, [(.029, 0), (.031, .004), (.034, .150)], 20, cap0=True); tile = _drink('orange'); M.lathe(m, [(.028, .005), (.0315, .125), (0, .125)], 16, uvf=lambda i, q: tile)
        for q in range(4): M.rbox(t.m('ice'), (-.018 + .010 * (q % 2), -.016 + .009 * (q // 2), .100 + .012 * q), (.004 + .010 * (q % 2), .006 + .009 * (q // 2), .120 + .012 * q), .003)
        M.tube(t.m('neon_p'), [(.010, .0, .02), (.026, .006, .205)], .0025, 7); M.torus(t.m('orange'), (-.036, 0, .150), .018, .0045, 18, 8, 'xz'); M.cyl(t.m('drink_a'), (-.036, -.002, .150), (-.036, .002, .150), .016, 16)
    elif k == 2: M.lathe(g, [(.036, 0), (.038, .004), (.040, .088)], 20, cap0=True); tile = _drink('amber'); M.lathe(m, [(.034, .008), (.036, .044), (0, .044)], 16, uvf=lambda i, q: tile); M.rbox(t.m('ice'), (-.020, -.020, .018), (.020, .020, .060), .005)
    else: M.lathe(g, [(.036, 0), (.035, .002), (.004, .008), (.0035, .10), (.054, .165)], 22); tile = _drink('lime'); M.lathe(m, [(.004, .102), (.044, .152), (0, .152)], 18, uvf=lambda i, q: tile); M.cyl(t.m('steel'), (-.050, 0, .176), (.018, .004, .128), .0012, 6); M.ellip(t.m('drink_g'), (.004, .003, .138), .009, .009, .009, 12, 8)
@tmpl
def t_bucket(t, n):
    """Champagne on ice: a hammered bucket with rings, n bottles leaning in it."""
    M.lathe(t.m('chrome'), [(.080, 0), (.084, .004), (.108, .19), (.116, .198), (.116, .205), (.108, .204), (.080, .02)], 32)
    for s in (-1, 1): M.torus(t.m('chrome'), (s * .118, 0, .150), .022, .004, 18, 8, 'xz')
    for i in range(22): a = i * 2.4; r = .088 * math.sqrt((i + .5) / 22); M.rbox(t.m('ice'), (r * math.cos(a) - .013, r * math.sin(a) - .013, .165 + .008 * (i % 3)), (r * math.cos(a) + .013, r * math.sin(a) + .013, .190 + .008 * (i % 3)), .004)
    for i in range(n):
        dx = (.030, -.034)[i % 2]; ax = (dx, 0, .07); tip = (dx * 2.3, .0, .40); P = lambda u: tuple(ax[q] + (tip[q] - ax[q]) * u for q in range(3))
        M.cyl(t.m('glass_g'), P(0), P(.42), .042, 18); M.cyl(t.m('glass_g'), P(.42), P(.66), .042, 18, False, .015); M.cyl(t.m('neon_a' if i else 'brass'), P(.60), P(1.0), .0165, 16, True, .0150); M.cyl(t.m('lab_y'), P(.12), P(.36), .0428, 18, False)
@tmpl
def t_espresso(t):
    """A two-group machine: body, drip tray, group heads with handles, steam wands, cups on top."""
    M.rbox(t.m('steel_k'), (-.38, -.20, .08), (.38, .24, .44), .025, 4); M.rbox(t.m('chrome'), (-.39, -.24, .40), (.39, .25, .455), .012, 3); M.rbox(t.m('chrome'), (-.36, -.28, .05), (.36, -.02, .085), .008); M.rbox(t.m('hole'), (-.34, -.265, .083), (.34, -.04, .088), .002, 1)
    for i in range(16): M.cyl(t.m('steel'), (-.32 + i * .0427, -.26, .089), (-.32 + i * .0427, -.045, .089), .0022, 6)
    for x in (-.32, .32): [M.cyl(t.m('dark'), (x, y, 0), (x, y, .06), .022, 14) for y in (-.18, .18)]
    for x in (-.16, .16):
        M.lathe(t.m('chrome'), [(.036, .245), (.040, .25), (.040, .30), (.030, .32), (.03, .36)], 24, (x, -.235, 0)); M.lathe(t.m('chrome'), [(.030, .222), (.036, .226), (.036, .246)], 24, (x, -.235, 0)); M.tube(t.m('dark'), [(x, -.265, .234), (x, -.32, .230), (x, -.40, .218)], .013, 10)
        M.tube(t.m('chrome'), [(x - .008, -.235, .224), (x - .012, -.235, .205)], .004, 6); M.tube(t.m('chrome'), [(x + .008, -.235, .224), (x + .012, -.235, .205)], .004, 6); M.lathe(t.m('china'), [(.018, .090), (.030, .115), (.034, .145), (.031, .145), (.02, .10)], 18, (x, -.235, 0))
    for s in (-1, 1): M.tube(t.m('chrome'), [(s * .335, -.21, .34), (s * .35, -.27, .32), (s * .345, -.29, .15)], .005, 8); M.cyl(t.m('dark'), (s * .30, -.20, .34), (s * .30, -.235, .34), .022, 16)
    M.rbox(t.m('screen_g'), (-.05, -.205, .33), (.05, -.200, .37), .002, 1); M.tube(t.m('chrome'), [(-.37, -.22, .455), (-.37, -.22, .50), (.37, -.22, .50), (.37, -.22, .455)], .006, 8)
    for i in range(16): M.lathe(t.m('china'), [(.034, .457), (.030, .487), (.018, .512), (0, .512)], 14, (-.30 + .085 * (i % 8), -.12 + .13 * (i // 8), 0))
@tmpl
def t_till(t):
    M.rbox(t.m('dark'), (-.17, -.16, 0), (.17, .17, .085), .010); M.tube(t.m('steel'), [(0, .06, .08), (0, .08, .18)], .018, 10); p = [(-.17, -.06, .16), (.17, -.06, .16), (.17, .05, .37), (-.17, .05, .37)]
    n = M.v_norm((0, -.21, .11)); m = M.Mesh(); q = [tuple(a[i] - n[i] * .018 for i in range(3)) for a in p]; m.quad(*p); m.quad(q[1], q[0], q[3], q[2]); [m.quad(p[(i + 1) % 4], p[i], q[i], q[(i + 1) % 4]) for i in range(4)]; t.m('dark').extend(m)
    e = lambda u, v: tuple(p[0][i] + (p[1][i] - p[0][i]) * u + (p[3][i] - p[0][i]) * v + n[i] * .0015 for i in range(3)); t.m('screen_g').quad(e(.05, .06), e(.95, .06), e(.95, .94), e(.05, .94))
    for i in range(4):
        for j in range(3): a = lambda u, v: tuple(c + n[k] * .001 for k, c in enumerate(e(.09 + .21 * i + u * .18, .12 + .26 * j + v * .21))); t.m(('neon_b', 'neon_p', 'neon_v', 'screen')[(i * 2 + j) % 4]).quad(a(0, 0), a(1, 0), a(1, 1), a(0, 1))
@tmpl
def t_garnish(t):
    """A tray of cut fruit under a lid, bar spoons and tongs in a tin, straws in a glass."""
    M.rbox(t.m('steel'), (-.24, -.08, 0), (.24, .08, .055), .008); cols = ('drink_g', 'orange', 'drink_r', 'btn_y', 'leaf_y', 'drink_r')
    for i in range(6):
        x = -.20 + .08 * i; M.rbox(t.m('hole'), (x - .034, -.065, .054), (x + .034, .065, .0562), .001, 1)
        for q in range(9): M.ellip(t.m(cols[i]), (x - .020 + .020 * (q % 3), -.040 + .040 * (q // 3) + .006 * math.sin(q * 2.1), .060), .013, .016, .009, 10, 6)
    M.lathe(t.m('steel'), [(.036, 0), (.037, .12), (.034, .12), (.034, .01)], 22, (.33, 0, 0)); [M.cyl(t.m('chrome'), (.33 + .012 * math.cos(a), .012 * math.sin(a), .01), (.33 + .034 * math.cos(a), .034 * math.sin(a), .27), .0022, 6) for a in (.3, 1.5, 2.9, 4.4)]
    M.lathe(t.m('glass_t'), [(.030, 0), (.034, .11)], 18, (.43, 0, 0), cap0=True); [M.cyl(t.m(('neon_p', 'white', 'neon_b', 'neon_a')[i % 4]), (.43 + .010 * math.cos(i), .010 * math.sin(i), .004), (.43 + .028 * math.cos(i), .028 * math.sin(i), .20), .0026, 6) for i in range(14)]
@tmpl
def t_tools(t):
    """On a rubber mat: two shakers, a mixing glass, jigger, strainer, muddler."""
    M.rbox(t.m('rug_k'), (-.26, -.10, 0), (.26, .10, .010), .004); [M.rbox(t.m('dark'), (-.25 + i * .026, -.09, .009), (-.238 + i * .026, .09, .013), .002, 1) for i in range(20)]
    for x, y in ((-.19, .02), (-.08, .045)): M.lathe(t.m('chrome'), [(.036, .012), (.038, .016), (.046, .145), (.0465, .149), (.044, .152), (.040, .188), (.026, .212), (.0255, .218), (.0245, .246), (.018, .254), (0, .256)], 26, (x, y, 0))
    M.lathe(t.m('glass_t'), [(.046, .012), (.048, .016), (.049, .160)], 24, (.03, .01, 0), cap0=True); tile = _drink('red'); M.lathe(t.m('label'), [(.044, .018), (.046, .075), (0, .075)], 18, (.03, .01, 0), uvf=lambda i, k: tile); M.cyl(t.m('chrome'), (.035, .015, .02), (.060, .035, .30), .0025, 6)
    M.lathe(t.m('brass'), [(.021, .012), (.008, .055), (.026, .11)], 20, (.12, -.03, 0)); M.cyl(t.m('walnut'), (.18, -.05, .026), (.19, .08, .026), .013, 14); M.torus(t.m('chrome'), (.215, .0, .016), .030, .0035, 22, 6); M.cyl(t.m('chrome'), (.215, 0, .014), (.215, 0, .017), .028, 22); M.rbox(t.m('chrome'), (.209, -.09, .013), (.221, -.03, .016), .001, 1)
@tmpl
def t_glasses(t, k):
    """Clean glasses upside down on a cloth, or stacked tumblers."""
    M.rbox(t.m('white'), (-.20, -.11, 0), (.20, .11, .005), .002, 1)
    for i in range(5):
        for j in range(3):
            x, y = -.16 + .08 * i, -.07 + .07 * j
            if k % 2 == 0: M.lathe(t.m('glass_t'), [(.0385, .005), (.034, .105), (0, .107)], 14, (x, y, 0))
            else: [M.lathe(t.m('glass_t'), [(.034, .005 + .045 * q), (.0385, .095 + .045 * q)], 14, (x, y, 0), cap0=(q == 0)) for q in range(2)]
@tmpl
def t_fruit(t):
    M.lathe(t.m('bronze'), [(.05, 0), (.055, .008), (.03, .03), (.09, .055), (.135, .105), (.138, .108), (.128, .105), (.085, .062), (0, .05)], 30)
    for i, (x, y, z, r, g) in enumerate(((-.05, -.03, .10, .037, 'orange'), (.035, -.045, .10, .036, 'orange'), (.0, .045, .10, .037, 'orange'), (.07, .035, .105, .029, 'drink_g'), (-.075, .035, .105, .029, 'drink_g'), (.0, .0, .150, .036, 'btn_y'), (.05, .0, .145, .028, 'drink_g'), (-.04, .02, .150, .031, 'btn_y'))): M.ellip(t.m(g), (x, y, z), r, r, r * .96, 16, 10)
def fridge(f, x0, x1, y, z0, z1, seed=0):
    """An under-bar fridge: glass doors, a cold light, two shelves of beer and wine. y its front."""
    f.r('steel_k', x0, y, z0, x1, y + .40, z1, .006); f.r('hole', x0 + .03, y - .003, z0 + .04, x1 - .03, y + .002, z1 - .05, .001, 1); f.r('lamp_v', x0 + .05, y - .012, z1 - .075, x1 - .05, y - .006, z1 - .066, .002)
    for r_ in range(2):
        z = z0 + .06 + r_ * (z1 - z0 - .10) / 2; f.r('steel', x0 + .035, y - .070, z - .008, x1 - .035, y - .004, z, .002); bottles(f, x0 + .02, x1 - .02, y - .038, z, seed + r_ * 3, .070, BEERS)
    f.r('glass_s', x0 + .03, y - .088, z0 + .03, x1 - .03, y - .080, z1 - .03, .002)
    for a, b, c, d in ((x0, z0, x1, z0 + .035), (x0, z1 - .035, x1, z1), (x0, z0, x0 + .035, z1), (x1 - .035, z0, x1, z1), ((x0 + x1) / 2 - .018, z0, (x0 + x1) / 2 + .018, z1)): f.r('steel_k', a, y - .094, b, c, y - .076, d, .004)
    for s in (-1, 1): f.tube('chrome', [((x0 + x1) / 2 + s * .035, y - .094, z0 + .12), ((x0 + x1) / 2 + s * .035, y - .118, z0 + .14), ((x0 + x1) / 2 + s * .035, y - .118, z1 - .14), ((x0 + x1) / 2 + s * .035, y - .094, z1 - .12)], .006, 8)
def glass_rail(f, x0, x1, y, z, top, seed=0):
    """A brass rack over the counter with stemmed glasses hanging in it."""
    for s in (-.11, 0, .11): f.tube('brass', [(x0, y + s, z), (x1, y + s, z)], .006, 8)
    for x in (x0, (x0 + x1) / 2, x1): f.tube('brass', [(x, y - .14, z), (x, y + .14, z)], .008, 8); f.cyl('brass', (x, y, z), (x, y, top), .006, 8)
    n = int((x1 - x0) / .115)
    for i in range(n):
        for j, s in enumerate((-.055, .055)):
            if (i * 5 + j * 3 + seed) % 7 == 0: continue
            f.lathe('glass_t', [(.036, -.200), (.041, -.165), (.036, -.125), (.018, -.100), (.0035, -.090), (.0035, -.012), (.033, -.004), (.034, 0)][::1], x0 + .06 + i * .115, y + s, z, 14)

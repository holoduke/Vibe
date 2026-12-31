# Afterglow's later rooms (2026-12-22): the wall pictures (tex/gallery.jpg), the club's way in at the street, and in the cellar the
# lobby with its cloakroom and the toilets on both sides of the stair.
WAYS_THROUGH = [                                                # (check_layout.py: nothing may stand here: x0 y0 x1 y1, the floor)
    ('the front door', -5.6, 14.3, -2.2, 17.0, FL), ('lobby to lanes', -13.0, 16.0, -9.9, 19.6, FL), ('lobby to arcade', 3.3, 15.6, 6.4, 17.2, FL), ('arcade to pool room', 6.6, 31.6, 10.9, 36.8, FL),
    ('the club door', 22.9, 14.4, 25.1, 18.4, FL), ('the foot of the stair', 22.5, 28.9, 25.9, 32.0, LOW), ('lobby to club', 16.0, 32.4, 20.5, 35.6, LOW), ('ladies', 19.4, 27.9, 20.3, 30.2, LOW), ('gents', 27.7, 27.9, 28.6, 30.2, LOW),
    ('the head of the stair, upstairs', 0.2, 27.8, 3.0, 30.4, UP), ('to the terrace', -12.0, 30.7, -9.6, 34.1, UP), ('the stage steps', 11.7, 45.0, 13.4, 47.4, LOW)]
LOW_START = (24.2, 30.0)


def art(f, k, w, z, x=0.0, light=True):
    """A painting of the gallery on a wall: the frame's back at y = 0, its picture to -y; k 0..7 upright 2:3, 8 and 9 wide 2:1."""
    q = f.sub(x, 0); h = w * (.5 if k > 7 else 1.5); uv = ((k - 8) * .5, .75, (k - 7) * .5, 1.0) if k > 7 else ((k % 4) * .25, (k // 4) * .375, (k % 4 + 1) * .25, (k // 4 + 1) * .375)
    for a in ((-w / 2 - .05, z - .05, w / 2 + .05, z), (-w / 2 - .05, z + h, w / 2 + .05, z + h + .05), (-w / 2 - .05, z, -w / 2, z + h), (w / 2, z, w / 2 + .05, z + h)): q.r('bronze', a[0], -.06, a[1], a[2], -.002, a[3], .008)
    pic(q, 'gallery', -w / 2, w / 2, z, z + h, -.035, uv)
    if light:
        L = min(.5 * w, .9); q.tube('bronze', [(0, -.01, z + h + .10), (0, -.16, z + h + .17), (0, -.22, z + h + .15)], .010, 8); q.cyl('bronze', (-L / 2, -.22, z + h + .14), (L / 2, -.22, z + h + .14), .022, 14); q.r('lamp_c', -L / 2 + .02, -.232, z + h + .113, L / 2 - .02, -.208, z + h + .121, .002)
def pleats(f, g, x0, x1, z0, z1, depth=.07, pitch=.13):
    """A heavy curtain hung in folds, seen from both sides."""
    m = M.Mesh(); n = max(8, int((x1 - x0) / pitch * 8)); P = [(x0 + (x1 - x0) * i / n, depth * math.sin(TAU * (x1 - x0) / pitch * i / n)) for i in range(n + 1)]
    for (a, b), (c, d) in zip(P, P[1:]): q = [(a, b, z0), (c, d, z0), (c, d, z1), (a, b, z1)]; m.quad(*q); m.quad(*q[::-1])
    f.add(g, m)
def club_street():
    """Behind the steel doors: a small foyer, and one mouth in its back wall that the stair goes down through."""
    x0, x1, y = 18.0, 29.6, 18.2
    with zone('l'):
        wall('wall_v', 'wall_v', x0, y, x1, y, FL, 5.3, .2, holes=((CS[0] - x0, CS[1] - x0, FL, 3.3),), g_rev='bronze')
        f = Fr(24.2, y, FL)
        for s in (-1, 1): f.r('bronze', s * 1.86 - .06, -.05, 0, s * 1.86 + .06, .0, 3.06, .01); f.r('neon_v', s * 1.94 - .008, -.03, .1, s * 1.94 + .008, -.012, 3.1, .004)
        f.r('bronze', -1.92, -.05, 3.0, 1.92, .0, 3.12, .01); f.r('neon_v', -1.94, -.03, 3.135, 1.94, -.012, 3.151, .004); neon(f, 'neon_p', 'UNDERTOW', .5, 0, -.05, 3.5, .014)
        W.quad('ceil_k', (CS[0], CS[3], CH), (CS[1], CS[3], CH), (CS[1], CS[2], 3.3), (CS[0], CS[2], 3.3))      # the stair's ceiling goes down with it
        W.quad('ceil_k', (CS[0], CS[2], 3.3), (CS[1], CS[2], 3.3), (CS[1], y, 3.3), (CS[0], y, 3.3))
        art(Fr(18.0, 16.15, FL, math.pi / 2), 9, 2.8, 1.25); art(Fr(29.6, 16.15, FL, -math.pi / 2), 8, 2.8, 1.25)
        art(f, 0, 1.35, 1.0, -4.1); art(f, 5, 1.35, 1.0, 3.7)
        for x, k in ((18.6, 1), (29.0, 4)): stamp(W, t_plant(k), x, 14.75, FL, k); W.solid(x - .2, 14.55, FL, x + .2, 14.95, FL + 1)
        W.r('carpet_r', 23.3, 14.2, FL, 25.1, 18.3, FL + .012, .004)
    with zone('c'):                                              # down the shaft: pictures each side, hung with the steps
        for (yy, k), (y2, k2) in zip(((21.4, 6), (24.8, 2)), ((21.4, 3), (24.8, 7))):
            z = lambda q: FL - 5.7 * (q - CS[2]) / (CS[3] - CS[2]) + 1.15
            art(Fr(CS[0], yy, z(yy), math.pi / 2), k, .95, 0, 0, False); art(Fr(CS[1], y2, z(y2), -math.pi / 2), k2, .95, 0, 0, False)


# ---- the toilets
def wc(f):
    """A wall-hung bowl before a boxed cistern; the wall at y = 0, the bowl to -y."""
    f.r('tile_w', -.48, -.16, 0, .48, 0, 1.12, .006); f.r('stone_k', -.48, -.17, 1.12, .48, 0, 1.145, .006)
    f.lathe('white', [(.0, .13), (.07, .13), (.13, .20), (.172, .32), (.185, .395), (.18, .405), (.135, .405), (.125, .385), (.105, .30), (.05, .24), (0, .235)], 0, -.44, 0, 32, sy=1.42); f.r('white', -.15, -.36, .18, .15, -.15, .40, .05, 4)
    f.lathe('hole', [(.09, .262), (0, .262)], 0, -.45, 0, 20, sy=1.3); f.lathe('dark', [(.20, .405), (.203, .418), (.195, .428), (.125, .428), (.118, .416), (.12, .406)], 0, -.45, 0, 36, sy=1.38); f.r('chrome', -.12, -.168, .92, .12, -.158, 1.07, .004); f.r('steel', -.105, -.171, .935, -.005, -.166, 1.055, .003); f.r('steel', .005, -.171, .935, .105, -.166, 1.055, .003)
    f.cyl('chrome', (.36, -.17, .70), (.36, -.26, .70), .008, 8); f.cyl('chrome', (.30, -.26, .70), (.43, -.26, .70), .009, 8); f.cyl('white', (.31, -.26, .70), (.42, -.26, .70), .052, 18); f.cyl('chrome', (-.38, -.24, 0), (-.38, -.24, .34), .045, 16); f.cyl('chrome', (-.38, -.24, .34), (-.38, -.24, .44), .006, 6)
    f.solid(-.19, -.72, 0, .19, -.16, .43); f.solid(-.48, -.16, 0, .48, 0, 1.14)
def cubicles(f, n, w=1.0, d=1.55, ajar=()):
    """n cubicles along x from 0, their back at y = 0, the doors at -d; panels off the floor on steel feet."""
    for i in range(n + 1):
        x = i * w; f.r('cab_d', x - .015, -d, .14, x + .015, 0, 2.12, .004); f.cyl('chrome', (x, -d + .05, 0), (x, -d + .05, .14), .014, 10); f.solid(x - .02, -d, 0, x + .02, 0, 2.12)
    f.r('chrome', -.02, -d - .02, 2.12, n * w + .02, -d + .02, 2.16, .006)
    for i in range(n):
        wc(f.sub((i + .5) * w, 0)); f.r('cab_d', i * w + .015, -d - .012, .14, i * w + .17, -d + .014, 2.12, .004); f.r('cab_d', (i + 1) * w - .17, -d - .012, .14, (i + 1) * w - .015, -d + .014, 2.12, .004)
        q = f.sub(i * w + .17, -d, 0, 1.15 if i in ajar else 0.0); q.r('wall_v', .004, -.010, .16, w - .348, .012, 2.10, .004); q.cyl('chrome', (w - .42, -.012, 1.02), (w - .42, -.05, 1.02), .010, 10); q.r('chrome', w - .47, -.058, 1.01, w - .39, -.046, 1.03, .004); q.r('led_g' if i % 2 or i in ajar else 'btn_r', w - .45, -.0125, 1.09, w - .41, -.0095, 1.105, .001)
        if i not in ajar: f.solid(i * w, -d - .02, 0, (i + 1) * w, -d + .02, 2.12)
def basins(f, n, w=1.1):
    """A stone counter with bowls let into its top, a mirror along the whole wall between two lines of light."""
    L = n * w; f.r('stone_k', -L / 2, -.56, .80, L / 2, 0, .88, .008); f.r('walnut', -L / 2 + .04, -.52, .52, L / 2 - .04, -.02, .80, .008); f.r('tile_w', -L / 2, -.02, .88, L / 2, 0, 1.12, .003); f.r('lamp_c', -L / 2 + .06, -.50, .508, L / 2 - .06, -.46, .519, .002)
    f.r('bronze', -L / 2, -.045, 1.12, L / 2, 0, 2.24, .006); f.r('mirror', -L / 2 + .02, -.050, 1.14, L / 2 - .02, -.046, 2.22, .001, 1); f.r('lamp_c', -L / 2 + .02, -.062, 2.25, L / 2 - .02, -.02, 2.28, .003); f.r('lamp_c', -L / 2 + .02, -.05, 1.095, L / 2 - .02, -.022, 1.113, .002)
    for i in range(n):
        x = -L / 2 + (i + .5) * w; f.lathe('white', [(.0, .885), (.12, .885), (.19, .93), (.215, 1.0), (.22, 1.005), (.21, 1.008), (.18, .945), (.11, .905), (0, .90)], x, -.30, 0, 36); f.lathe('chrome', [(.022, .906), (0, .908)], x, -.30, 0, 16)
        f.tube('chrome', [(x, -.055, .88), (x, -.055, 1.08), (x, -.075, 1.12), (x, -.12, 1.135), (x, -.22, 1.13), (x, -.225, 1.10)], .012, 12); f.cyl('chrome', (x + .09, -.055, .88), (x + .09, -.055, .95), .014, 12); f.cyl('chrome', (x + .09, -.055, .955), (x + .09, -.12, .97), .006, 8)
        if i % 2 == 0: f.lathe('btl_a', [(.032, 0), (.034, .10), (.012, .125), (.012, .15)], x + .33, -.16, .88, 16); f.cyl('dark', (x + .33, -.16, 1.03), (x + .33, -.21, 1.035), .006, 8)
        else: f.r('napkin', x + .27, -.22, .88, x + .40, -.10, .96, .008)
    f.solid(-L / 2, -.56, 0, L / 2, 0, 1.0)
def urinals(f, n, w=.82):
    for i in range(n):
        x = (i - (n - 1) / 2) * w; f.r('white', x - .18, -.09, .62, x + .18, 0, 1.42, .06, 5); f.lathe('white', [(.03, .52), (.10, .55), (.165, .66), (.18, .78), (.178, .80), (.158, .80), (.14, .70), (.06, .62), (0, .61)], x, -.17, 0, 30, sy=1.05); f.lathe('hole', [(.022, .622), (0, .622)], x, -.17, 0, 12); f.cyl('chrome', (x, -.092, 1.24), (x, -.10, 1.24), .028, 18)
        if i < n - 1: f.r('glass_k', x + w / 2 - .012, -.42, .62, x + w / 2 + .012, 0, 1.52, .008)
        f.solid(x - .18, -.36, 0, x + .18, 0, 1.4)
def dryer(f): f.r('steel', -.15, -.17, 1.05, .15, 0, 1.42, .04, 4); f.r('dark', -.10, -.172, 1.06, .10, -.10, 1.07, .003); f.r('led_g', .09, -.173, 1.36, .11, -.169, 1.37, .001)
def toilets():
    F, y0, y1, T = LOW, 18.4, 28.6, 2.95                         # inner faces: the back wall, the front wall; the ceiling's height
    for x0, x1, a, b, name, col in ((18.2, CS[0] - .16, 19.3, 20.4, 'LADIES', 'neon_p'), (CS[1] + .16, 29.8, 27.6, 28.7, 'GENTS', 'neon_b')):
        mid = (x0 + x1) / 2; door = (a + b) / 2
        wall('tile_g', 'wall_v', x0, y1, x1, y1, F, CH, .2, holes=((a - x0, b - x0, F, F + 2.25),), g_rev='bronze'); wall('wall_v', 'tile_g', x0, y0 - .2, x1, y0 - .2, F, CH, .2)
        W.quad('terrazzo', (x0, y0, F + .004), (x1, y0, F + .004), (x1, y1 + .2, F + .004), (x0, y1 + .2, F + .004)); ceil_quad('ceil_w', x0, y0, x1, y1, F + T); W.solid(x0, y0, F + T, x1, y1, F + T + .1)
        W.quad('tile_w', (x0 + .012, y0, F), (x0 + .012, y1, F), (x0 + .012, y1, F + T), (x0 + .012, y0, F + T)); W.quad('tile_w', (x1 - .012, y1, F), (x1 - .012, y0, F), (x1 - .012, y0, F + T), (x1 - .012, y1, F + T))
        g = Fr(door, y1 + .2, F, math.pi)                       # over the door, seen from the lobby
        for s in (-1, 1): g.r('bronze', s * .60 - .05, -.035, 0, s * .60 + .05, 0, 2.35, .008)
        g.r('bronze', -.65, -.035, 2.25, .65, 0, 2.36, .008); neon(g, col, name, .34, 0, -.045, 2.62, .011)
    # the ladies': six cubicles along the west wall, four basins opposite
    x0, x1 = 18.212, CS[0] - .172
    wall('tile_w', 'tile_w', x0, 27.05, 20.85, 27.05, F, F + T, .1); cubicles(Fr(x0, y0 + .03, F, math.pi / 2), 6, ajar=(1, 4))
    basins(Fr(x1, 22.2, F, -math.pi / 2), 4); dryer(Fr(x1, 25.2, F, -math.pi / 2)); dryer(Fr(x1, 25.8, F, -math.pi / 2)); art(Fr(19.5, 27.05, F), 1, .8, 1.0, 0, False); art(Fr(21.0, y0, F, math.pi), 4, 1.1, .85, 0, False)
    stamp(W, t_plant(5), 18.6, 26.6, F, .4); W.solid(18.4, 26.4, F, 18.8, 26.8, F + 1)
    # the gents': three cubicles, five urinals, three basins
    x0, x1 = CS[1] + .172, 29.788
    wall('tile_w', 'tile_w', 27.25, 27.05, x1, 27.05, F, F + T, .1); cubicles(Fr(x1, y0 + 3.03, F, -math.pi / 2), 3, ajar=(1,))
    urinals(Fr(x1, 24.1, F, -math.pi / 2), 5); basins(Fr(x0, 22.4, F, math.pi / 2), 3); dryer(Fr(x0, 24.8, F, math.pi / 2)); art(Fr(28.5, 27.05, F), 3, .8, 1.0, 0, False); art(Fr(27.3, y0, F, math.pi), 2, 1.1, .85, 0, False)
    for x in (20.8, 27.2):
        for y in (19.8, 22.3, 24.8): W.lathe('dark', [(.09, 0), (.09, -.03), (.075, -.03)], x, y, F + T, 24); W.lathe('lamp_c', [(.075, -.012), (0, -.012)][::-1], x, y, F + T, 24)
        W.r('lamp_c', x - .5, 27.7, F + T - .02, x + .5, 27.78, F + T - .004, .003)
    # who is here: at a basin's mirror, at the dryers
    for x, y, a, i in ((21.05, 21.6, math.pi / 2, 0), (21.05, 23.8, math.pi / 2, 1), (27.3, 22.4, -math.pi / 2, 2), (28.95, 24.92, math.pi / 2, 3)): Fr(x, y, F, a).who('fresh', 0, 0, 0, 0, None, i)


def cellar_lobby():
    """At the foot of the stair: the cloakroom to the north, the way to the floor in the west, seats and pictures round it."""
    F = LOW
    f = Fr(21.6, 41.6, F, 0); f.r('velvet', -2.3, -.3, .1, 2.35, .3, 1.02, .03); f.r('stone_k', -2.4, -.38, 1.02, 2.36, .36, 1.08, .012); f.r('dark', -2.3, -.24, 0, 2.3, .3, .1, .004); f.solid(-2.4, -.36, 0, 2.36, .34, 1.08); f.r('neon_p', -2.2, -.31, .06, 2.3, -.30, .08, .003); f.who('clerk', .4, .8, 0, 0, (.4, -.8, 1.5))
    f.r('stone_k', -3.4, -.30, 1.03, -2.42, .28, 1.07, .010); f.r('velvet', -3.36, -.03, .12, -2.44, .03, 1.03, .012); f.solid(-3.4, -.1, 0, -2.4, .1, 1.07)      # the flap the staff come through
    wall('wall_v', 'wall_v', 24.15, 41.2, 24.15, 45.0, F, CH, .18); f.r('bronze', 2.36, -.42, 0, 2.56, -.38, 3.1, .008)
    f.r('dark', -3.4, -.34, 2.62, 2.37, -.30, 3.06, .01); neon(f, 'neon_p', 'cloakroom', .34, -.5, -.36, 2.74, .010)
    for r_ in (0, 1):
        y = 1.8 + r_ * .9; f.tube('chrome', [(-3.1, y, 1.75), (2.2, y, 1.75)], .016, 8); [f.cyl('chrome', (x, y, 0), (x, y, 1.75), .014, 8) for x in (-3.1, -.45, 2.2)]; f.solid(-3.1, y - .2, 0, 2.2, y + .2, 1.75)
        for i in range(27):
            x = -2.95 + i * .19
            if (i * 5 + r_) % 7 == 0: continue
            g = ('coat_a', 'coat_b', 'coat_c', 'coat_d', 'coat_e')[(i * 3 + r_) % 5]; w = .045 + .012 * math.sin(i); f.add(g, M.lathe(M.Mesh(), [(w * .8, .55 + .2 * ((i * 7) % 3) / 3), (w * 1.05, .9), (w, 1.35), (w * .9, 1.50), (.02, 1.60)], 10, (x, y, 0), True, False, None, 4.6)); f.tube('steel', [(x, y - .17, 1.52), (x, y, 1.62), (x, y, 1.77)], .004, 4)
    # the way to the floor: a bronze portal, a pelmet, a curtain drawn to each side of it
    p = Fr(18.2, 34.0, F, math.pi / 2)
    for s in (-1, 1):
        p.r('bronze', s * 1.86 - .06, -.06, 0, s * 1.86 + .06, -.001, 3.02, .01); p.r('neon_v', s * 1.94 - .008, -.045, .1, s * 1.94 + .008, -.02, 3.0, .004); a, b = sorted((s * 1.98, s * 2.75)); pleats(p.sub(0, -.13), 'velvet_s', a, b, .02, 3.0); p.solid(a, -.2, 0, b, 0, 2.9)
    p.r('bronze', -1.92, -.06, 2.9, 1.92, -.001, 3.02, .01); p.r('dark', -2.85, -.24, 3.0, 2.85, -.002, 3.22, .012); neon(p, 'neon_o', 'the floor', .46, 0, -.06, 3.5, .013)
    # seats along the east wall and in the north-east corner, pictures over them
    e = Fr(29.76, 34.0, F, -math.pi / 2); booth(e, 4.6, 'velvet'); n = Fr(27.05, 44.96, F); booth(n, 4.2, 'velvet'); stamp(n, t_table_stone(.44), 0, -1.25); n.solid(-.4, -1.65, 0, .4, -.85, .75); [stamp(n, t_wine(i % 2 == 0), .2 * math.cos(i * 2.1), -1.25 + .2 * math.sin(i * 2.1), .75) for i in range(3)]
    for x, y, k in ((29.3, 31.1, 5), (29.3, 36.9, 6), (24.7, 44.5, 4)): stamp(W, t_plant(k), x, y, F, k); W.solid(x - .2, y - .2, F, x + .2, y + .2, F + 1)
    e = Fr(29.8, 34.0, F, -math.pi / 2); [art(e, k, 1.2, 1.45, x) for k, x in ((0, -1.6), (4, 0), (7, 1.6))]; art(Fr(29.8, 39.6, F, -math.pi / 2), 6, 1.5, 1.05); art(Fr(27.05, 45.0, F), 8, 3.6, 1.45)
    w = Fr(18.2, 34.0, F, math.pi / 2); art(w, 2, 1.25, 1.1, -3.95); art(w, 5, 1.25, 1.1, 4.0)
    n.who('sit', -.9, -.36, .54, 0, (.2, -1.2, 1.1), 1); n.who('dine', .8, -.36, .54, 0, (.2, -1.25, .82), 2); Fr(29.76, 34.0, F, -math.pi / 2).who('sit', -1.2, -.36, .54, 0, (-.2, -.8, 1.1), 3); Fr(29.76, 34.0, F, -math.pi / 2).who('sit', .1, -.36, .54, 0, (-1.0, -.7, 1.1), 4)


def who_comes():
    """The lobby's own guests, and WHO COMES AND GOES (src/engine/party_comers.h): alone or in twos, each with a place on the plaza, one in
    the lobby and one in the hall. Last of all in the rig: how somebody looks and dances follows from his number in it."""
    def yaw(p, q): return math.atan2(q[0] - p[0], q[1] - p[1])            # (the way from p to q as the game has it: 0 looks north)
    def stands(role, p, q, z, *extra): RIG.append('cast %s %.3f %.3f %.3f %.4f %.3f %.3f %.3f%s' % (role, p[0], z, -p[1], yaw(p, q), q[0], z + 1.45, -q[1], ''.join(' %g' % e for e in extra)))
    trio = ((26.55, 38.75), (27.45, 39.05), (26.85, 39.65)); mid = (26.95, 39.15)
    for p in trio: stands('sway', p, mid, LOW)                            # three who talk under the great ball
    stands('view', (19.75, 38.0), (18.2, 38.0), LOW)                      # ... and one before a picture
    # the plaza (z .18), the lobby and how long, the hall and how long; in a pair each half turned to the other
    P = ((((28.60, 5.20), (28.20, 4.50)), ((22.35, 40.72), (21.60, 40.72)), 9, ((16.30, 29.60), (17.00, 29.30)), 78),
         (((31.00, 8.20),), ((24.70, 37.30),), 11, ((12.70, 32.95),), 84),
         (((27.05, -.35), (26.30, -.60)), ((25.35, 37.60), (24.60, 36.95)), 12, ((15.95, 36.75), (15.40, 36.20)), 76),
         (((19.90, 1.60), (20.05, 2.38)), ((22.35, 40.72), (21.60, 40.72)), 10, ((13.90, 27.75), (14.60, 27.35)), 72),
         (((17.20, 6.30),), ((24.70, 37.30),), 9, ((12.80, 38.40),), 80),
         (((15.60, 2.40),), ((22.35, 40.72),), 9, ((27.40, 34.30),), 66),
         (((23.90, -2.60), (23.15, -2.40)), ((25.35, 37.60), (24.60, 36.95)), 10, ((15.00, 31.20), (15.70, 30.60)), 75))
    for k, (out, lobby, s1, hall, s2) in enumerate(P):
        two = len(out) == 2
        def turned(p, i, towards):                                        # (half to the friend beside him, half to what they came for)
            if not two: return towards
            f = p[1 - i]; a, b = (f[0] - p[i][0], f[1] - p[i][1]), (towards[0] - p[i][0], towards[1] - p[i][1]); la, lb = math.hypot(*a), math.hypot(*b)
            return (p[i][0] + a[0] / la + b[0] / lb, p[i][1] + a[1] / la + b[1] / lb)
        for i in range(len(out)):
            stands('come', out[i], turned(out, i, (24.0, 9.0)), TOP + .12, k, i)
            at_desk = lobby[i][1] > 39.5
            for which, p, q, s in ((1, lobby[i], (lobby[i][0], 43) if at_desk else (24.0, 36.2), s1), (2, hall[i], turned(hall, i, (3.0, 33.6) if hall[i][0] < 18 else (29.8, 34.0)), s2)):
                RIG.append('stop %d %d %d %.3f %.3f %.3f %.4f %g' % (k, i, which, p[0], LOW, -p[1], yaw(p, q), s))


def beer_tap(f, x, y, z):
    """A chrome column with two levers on the counter, worked from +y."""
    f.lathe('chrome', [(.055, 0), (.055, .015), (.028, .03), (.026, .30), (.034, .32), (.034, .36), (0, .372)], x, y, z, 24); f.cyl('chrome', (x - .10, y, z + .335), (x + .10, y, z + .335), .022, 16)
    for s in (-1, 1): f.tube('chrome', [(x + s * .07, y + .015, z + .335), (x + s * .07, y + .08, z + .325), (x + s * .07, y + .095, z + .27)], .009, 10); f.cyl('walnut', (x + s * .07, y, z + .355), (x + s * .07, y + .03, z + .50), .012, 12, .016)
def barman(f, x, y, i, z=0.0):
    """Somebody who works a stretch of the bar .8 m to each side of x (engine/party_centre.h barman_at), a beer tap at his right hand, x - .8."""
    f.who('shake', x, y, z, 0, (x, y - .75, z + 1.2), i)

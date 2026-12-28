# The plot, the building's outside, its floors and stairs.
TOP, FL, UP, LOW = 0.06, 0.30, 5.90, -5.40                      # paving; the ground floor, the top floor, the cellar's floor
BX0, BX1, BY0, BY1 = -34.0, 30.0, 14.0, 50.0                    # the building
UX0 = -11.0                                                     # west of it the top floor is the roof terrace
GATE = -45.0      # (the way in: where the road from the coast road comes down nearly straight - afterglow.roads)
ST = (0.0, 3.2, 17.4, 27.6)                                     # the lobby's stair, up to the north: x0 x1 y0 y1
CS = (22.4, 26.0, 18.4, 28.8)                                   # the club's, down to the north


def floor_box(g, x0, y0, x1, y1, z, t=0.3, col=True):
    W.quad(g, (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z))
    if col: W.solid(x0, y0, z - t, x1, y1, z)
def ceil_quad(g, x0, y0, x1, y1, z): W.quad(g, (x0, y1, z), (x1, y1, z), (x1, y0, z), (x0, y0, z))
def ring4(x0, y0, x1, y1, hx0, hy0, hx1, hy1):
    """The rectangle without the hole: four pieces."""
    return [(x0, y0, x1, hy0), (x0, hy1, x1, y1), (x0, hy0, hx0, hy1), (hx1, hy0, x1, hy1)]
def wall(g_out, g_in, x0, y0, x1, y1, z0, z1, t=0.3, col=True, holes=(), g_rev=None):
    """An upright wall along x or y between two points, t thick to its left; holes: (a0, a1, z0, z1) along it."""
    L = math.hypot(x1 - x0, y1 - y0); f = Fr(x0, y0, 0, math.atan2(y1 - y0, x1 - x0))
    xs = sorted(set([0, L] + [h[0] for h in holes] + [h[1] for h in holes])); zs = sorted(set([z0, z1] + [h[2] for h in holes] + [h[3] for h in holes]))
    open_ = lambda a, b: any(h[0] - 1e-6 <= a and b[0] <= h[1] + 1e-6 and h[2] - 1e-6 <= b[1] and b[2] <= h[3] + 1e-6 for h in holes)
    for a, b in zip(xs, xs[1:]):
        run = None
        for lo, hi in list(zip(zs, zs[1:])) + [(None, None)]:
            solid_ = lo is not None and not open_(a, (b, lo, hi))
            if solid_: run = (run[0], hi) if run else (lo, hi)
            if (not solid_) and run:
                lo_, hi_ = run; run = None
                f.quad(g_out, (a, 0, lo_), (b, 0, lo_), (b, 0, hi_), (a, 0, hi_)); f.quad(g_in, (b, t, lo_), (a, t, lo_), (a, t, hi_), (b, t, hi_))
                if col: f.solid(a, 0, lo_, b, t, hi_)
    r = g_rev or g_out
    for a, b, lo, hi in holes:
        f.quad(r, (a, 0, lo), (a, t, lo), (a, t, hi), (a, 0, hi)); f.quad(r, (b, t, lo), (b, 0, lo), (b, 0, hi), (b, t, hi))
        f.quad(r, (a, t, hi), (b, t, hi), (b, 0, hi), (a, 0, hi))
        if lo > z0 + .01: f.quad(r, (a, 0, lo), (b, 0, lo), (b, t, lo), (a, t, lo))
    f.quad(g_out, (0, 0, z1), (L, 0, z1), (L, t, z1), (0, t, z1)); f.quad(g_out, (0, t, z0), (0, 0, z0), (0, 0, z1), (0, t, z1)); f.quad(g_out, (L, 0, z0), (L, t, z0), (L, t, z1), (L, 0, z1))
def glazing(x0, y0, x1, y1, z0, z1, pitch=1.9, mids=(), col=True, skip=(), lit=None):
    """A curtain wall between two points: glass in one sheet, bronze posts and rails with their caps outside (its right)."""
    L = math.hypot(x1 - x0, y1 - y0); f = Fr(x0, y0, 0, math.atan2(y1 - y0, x1 - x0)); n = max(1, round(L / pitch))
    segs = [(0, L)]
    for s in skip: segs = [q for a, b in segs for q in ((a, max(a, min(b, s[0]))), (min(b, max(a, s[1])), b)) if q[1] - q[0] > .02]
    for a, b in segs:
        f.quad('glass', (a, 0, z0), (b, 0, z0), (b, 0, z1), (a, 0, z1), both=True)
        if col: f.solid(a, -.05, z0, b, .05, z1)
        f.r('frame', a, -.06, z0, b, .09, z0 + .09, .008); 
        for z in mids: f.r('frame', a, -.045, z - .03, b, .07, z + .03, .006)
    for s in skip: f.quad('glass', (s[0], 0, s[2]), (s[1], 0, s[2]), (s[1], 0, z1), (s[0], 0, z1), both=True)
    f.r('frame', 0, -.06, z1 - .09, L, .09, z1, .008)
    for i in range(n + 1):
        a = L * i / n
        if any(s[0] + .05 < a < s[1] - .05 for s in skip): f.r('frame', a - .03, -.07, max(s[2] for s in skip), a + .03, .10, z1, .008); continue
        f.r('frame', a - .03, -.09, z0, a + .03, .12, z1, .008)
    if lit is not None:
        with zone('m'): f.quad('win_far', (0, .5, z0), (L, .5, z0), (L, .5, z1), (0, .5, z1))
def rail_glass(pts, z, h=1.08):
    """A frameless balustrade: laminated glass in a bronze shoe, a timber rail on top."""
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        L = math.hypot(bx - ax, by - ay); f = Fr(ax, ay, z, math.atan2(by - ay, bx - ax)); n = max(1, round(L / 1.6))
        f.r('bronze', 0, -.05, 0, L, .05, .11, .01); f.r('walnut', 0, -.035, h - .02, L, .035, h + .025, .015)
        for i in range(n): f.quad('glass_i', (L * i / n + .012, 0, .1), (L * (i + 1) / n - .012, 0, .1), (L * (i + 1) / n - .012, 0, h - .01), (L * i / n + .012, 0, h - .01), both=True)
        f.solid(0, -.06, 0, L, .06, h)
def stair(x0, x1, y0, y1, z0, z1, g='terrazzo', nose='bronze', rails=(True, True), glow=None):
    """Steps up (or down) toward +y with a landing half way: solid treads, nosings, a lit line under each if asked."""
    n = round(abs(z1 - z0) / .172); half = n // 2; land = 1.3; run = (y1 - y0 - land) / (n - 1); h = (z1 - z0) / n; y = y0; up = h > 0
    pts = []
    for i in range(1, n):
        z = z0 + h * i; d = land + run if i == half else run
        W.r(g, x0, y, z - .05, x1, y + d + .02, z, .012); W.r(nose, x0 + .02, y - .004 if up else y + d, z - .012, x1 - .02, y + .03 if up else y + d + .03, z + .003, .004)
        lo = z - abs(h); a = y if up else y + d
        W.quad(g, (x0, a, lo), (x1, a, lo), (x1, a, z), (x0, a, z)) if up else W.quad(g, (x1, a, lo), (x0, a, lo), (x0, a, z), (x1, a, z))
        if glow and i % 2 == 0: W.r(glow, x0 + .1, a - .012, z - .075, x1 - .1, a + .012, z - .058, .004)
        W.solid(x0, y, z - .22, x1, y + d, z); pts.append((y, z)); pts.append((y + d, z)); y += d
    if up: W.quad(g, (x0, y, z1 - h), (x1, y, z1 - h), (x1, y, z1), (x0, y, z1))
    for side, on in zip((x0, x1), rails):
        if not on: continue
        s = .05 if side == x0 else -.05
        line = [(side + s, y0 - .1, z0 + .95)] + [(side + s, a, z + .95) for a, z in pts[1::2][::4]] + [(side + s, y1, z1 + .95)]
        W.tube('bronze', line, .022, 10)
        for a, z in pts[::4]: W.cyl('bronze', (side + s, a + .1, z), (side + s, a + .1, z + .95), .012, 8)
    return pts


def site():
    with zone('s'):
        # the slab: the car park's asphalt round the plaza and the building
        H = [(-70, -60, 70, -6), (-70, -6, -38, 60), (34, -6, 70, 60), (-38, 54, 34, 60)]
        for x0, y0, x1, y1 in H: W.quad('asph', (x0, y0, TOP), (x1, y0, TOP), (x1, y1, TOP), (x0, y1, TOP)); PADS.append((x0, y0, x1, y1, TOP))
        W.solid(-38, 50, -.5, 34, 60, TOP); W.solid(-38, -6, -.5, 34, 14.1, .18); W.solid(30, 14, -.5, 34.2, 50, .18); W.solid(-38, 14, -.5, -34, 50, .18)
        W.r('kerb', -70.3, -60.3, -1.4, GATE - 6.4, -59.95, .20, .03); W.r('kerb', GATE + 6.4, -60.3, -1.4, 70.3, -59.95, .20, .03)
        W.r('kerb', -70.3, -60, -1.4, -69.95, 60, .20, .03); W.r('kerb', 69.95, -60, -1.4, 70.3, 60, .20, .03); W.r('kerb', -70.3, 59.95, -1.4, 70.3, 60.3, .20, .03)
        for a in ((-70.3, -60.3, GATE - 6.4, -59.95), (GATE + 6.4, -60.3, 70.3, -59.95), (-70.3, -60, -69.95, 60), (69.95, -60, 70.3, 60), (-70.3, 59.95, 70.3, 60.3)): W.solid(a[0], a[1], -.4, a[2], a[3], .20)
        # the plaza: large pavers, bands of dark stone, a dropped edge to the drive
        Z = .18
        for x0, y0, x1, y1 in ((-38, -6, 34, 14.05), (-38, 14.05, -34, 54), (30, 14.05, 34, 54), (-34, 50, 30, 54)): W.quad('paver', (x0, y0, Z), (x1, y0, Z), (x1, y1, Z), (x0, y1, Z))
        W.r('kerb', -38.15, -6.15, -.1, 34.15, -5.9, Z + .003, .02)
        for x in (-38.15, 33.9): W.r('kerb', x, -6, -.1, x + .25, 54, Z + .003, .02)
        W.r('kerb', -38, 53.9, -.1, 34, 54.15, Z + .003, .02)
        for x in (-22, -14, 6, 14): W.r('stone_k', x - .3, -5.8, .1, x + .3, 13.8, Z + .006, .004)
        W.r('stone_k', -14, -2.3, .1, 6, -1.7, Z + .006, .004)
    # ---- the car park: rows along x, two halves beside the way in
    BW, BL = 2.6, 5.0
    halves = [(-61.0, 3), (GATE + 7.6, 36)]
    order = 0
    rows = [(-56.8, 1, 0), (-39.4, -1, 1), (-37.4, 1, 1), (-20.0, -1, 2), (-18.0, 1, 2)]
    for y, s, isl in rows:
        for hx, n in halves:
            x1 = hx + n * BW
            for i in range(n + 1): p_line(pnt_b((hx + i * BW, y, TOP)), pnt_b((hx + i * BW, y + s * BL, TOP)), .11, 'white', wear=.25)
            for i in range(n):
                near = 1.0 if y > -21 else .45 if y > -40 else 0.0; dis = y == -18.0 and hx > GATE and i < 4
                BAYS.append((hx + (i + .5) * BW, y + s * BL * .5, TOP, 0.0 if s < 0 else math.pi, near))
                if dis: p_symbol(pnt_b((hx + (i + .5) * BW, y + 2.6, TOP)), math.pi, 1.5, 'wheelchair', 'white'); 
                elif y == -18.0 and hx > GATE and i < 10:
                    p_rect(hx + i * BW + .1, -(y + 4.8), hx + (i + 1) * BW - .1, -(y + .1), TOP, 'green', order=-1, wear=.3); p_symbol(pnt_b((hx + (i + .5) * BW, y + 3.4, TOP)), math.pi, 1.2, 'ev', 'white')
    # islands between back-to-back rows and at the ends, with trees and lamps
    def island(x0, y0, x1, y1, trees=(), lamps=()):
        with zone('s'):
            W.r('kerb', x0, y0, 0, x1, y1, .20, .05); W.r('soil', x0 + .16, y0 + .16, .1, x1 - .16, y1 - .16, .235, .03)
        W.solid(x0, y0, -.2, x1, y1, .20)
        for t in trees: palm(t, (y0 + y1) / 2, .2) ; W.solid(t - .16, (y0 + y1) / 2 - .16, 0, t + .16, (y0 + y1) / 2 + .16, 3)
        for l in lamps: mast(l, (y0 + y1) / 2)
        if x1 - x0 > 4: planter(x0 + .3, y0 + .3, x1 - .3, y1 - .3, .235, 'out', 'mixed')
    for y in (-39.4, -20.0):
        for hx, n in halves:
            x1 = hx + n * BW; k = max(1, n // 9)
            island(hx - 1.6, y, x1 + 1.6, y + 2.0, [hx + (x1 - hx) * (i + .5) / k for i in range(k)], [hx + (x1 - hx) * i / k for i in range(0, k + 1, 2 if n > 12 else 1)])
    for y in (-59.6,):
        for x0, x1 in ((-66, GATE - 7.2), (GATE + 7.2, 66)): island(x0, y, x1, y + 2.4, [x0 + 4 + 9.2 * i for i in range(int((x1 - x0 - 6) / 9.2) + 1)], ())
    for hx, n in halves:
        for y, s in ((-56.8, 1), (-18.0, 1)):
            for x in (hx - 1.6, hx + n * BW + .1): island(x, y, x + 1.5, y + BL)
    # charging posts, arrows, the way in, stop line, crossings
    for i in range(4, 10): charger(GATE + 7.6 + (i + .5) * BW, -18.35)
    for y in (-48.1, -28.7): 
        for x in (-50, -5, 30): p_arrow(pnt_b((x, y, TOP)), math.pi / 2, 'ahead', 3.2, 'white', wear=.3)
    p_arrow(pnt_b((GATE + 1.8, -52, TOP)), 0.0, 'ahead', 3.6, 'white', wear=.3); p_arrow(pnt_b((GATE - 1.8, -52, TOP)), math.pi, 'ahead', 3.6, 'white', wear=.3)
    p_line(pnt_b((GATE, -59, TOP)), pnt_b((GATE, -20, TOP)), .12, 'white', dash=(2.0, 2.0), wear=.3); p_line(pnt_b((GATE - 3.4, -58.6, TOP)), pnt_b((GATE - .2, -58.6, TOP)), .35, 'white', wear=.25)
    p_zebra(pnt_b((-4, -9.6, TOP)), math.pi / 2, 5.0, 6.6, .5, .5, 'white', wear=.25); p_text(pnt_b((24, -9.2, TOP)), 0.0, 1.0, 'yellow', 'TAXI'); p_line(pnt_b((16, -7.3, TOP)), pnt_b((32, -7.3, TOP)), .12, 'yellow', wear=.2)
    # ---- the plaza's things
    with zone('p', 170):
        fountain(-4, 2.6)
        for x in (-30, -18, 10, 17): planter_box(x, -1.5, 5.4, 1.7)
        for x in (-30, -18, 10): bench(x, 1.0, 0); 
        for x in (-34.6, -26, -10.5, 2.5, 31): bollard_light(x, -4.6)
        for i in range(9): bollard(-12 + i * 2.0, -5.2)
        for x in (28.6, 32.4): palm(x, 1.5, .2); palm(x - 61, 5, .2)
        bike_rack(-35.8, 20)
        bin_(-13, 9.5); bin_(6.2, 9.5); bin_(18.8, 9.8)
        menu_stand(4.6, 10.6)
        totem(GATE + 11.4, -63.0)
        # outside tables under parasols before the arcade
        for i, x in enumerate((8.4, 12.2, 16.0)):
            parasol(x, 8.6); stamp(W, t_table_round(.44), x, 8.6, .18)
            for k in range(3): a = .5 + k * TAU / 3 + i; stamp(W, t_chair_out(), x + .82 * math.sin(a), 8.6 - .82 * math.cos(a), .18, a + math.pi)
            W.solid(x - .44, 8.16, .18, x + .44, 9.04, .95)
            for k in range(2): a = .5 + k * TAU / 3 + i; Fr(x + .82 * math.sin(a), 8.6 - .82 * math.cos(a), .18, a + math.pi).who('dine', 0, 0, .53, 0, (0, -.46, .82), 0)
    # the service side: bins behind a screen, the plant yard's fence
    with zone('p', 120):
        for i in range(3): skip_bin(-28 + i * 2.6, 57)
        for i in range(5): W.r('clad_d', -31 + i * 2.4, 55.0, .06, -28.7 + i * 2.4, 55.08, 1.9, .01)
        W.solid(-31, 54.9, 0, -19, 55.1, 1.9)
    for x, y in ((-66, 20), (66, 20), (66, -10), (-66, -10), (-10, 57), (24, 57), (50, 30)): mast(x, y)


def shell():
    with zone('s'):
        WHITE, CON = 'render', 'conc_b'
        g0, g1 = FL, 5.30
        # ---- south front, ground floor: the hall's glass behind timber fins, the entrance, the club's portal
        glazing(BX0 + .4, BY0, -8.6, BY0, g0, g1, 1.9, (3.3,), lit=1)
        glazing(-8.6, BY0, .8, BY0, g0, g1, 1.88, (3.1,), skip=((3.0, 6.4, 3.1),), lit=1)
        glazing(.8, BY0, 18.0, BY0, g0, g1, 1.9, (3.3,), lit=1)
        W.r('stone_k', BX0, BY0 - .18, 0, -5.6, BY0 + .12, FL + .02, .01); W.r('stone_k', -2.2, BY0 - .18, 0, 18, BY0 + .12, FL + .02, .01)
        for i in range(27): 
            x = BX0 + .7 + i * .95
            if x < -9.2: W.r('walnut', x - .035, BY0 - .52, FL + .1, x + .035, BY0 - .16, g1, .012)
        for i in range(18):
            x = 1.4 + i * .95
            if x < 17.6: W.r('walnut', x - .035, BY0 - .52, FL + .1, x + .035, BY0 - .16, g1, .012)
        # the entrance's canopy and its ramp of light
        W.r('bronze', -9.0, BY0 - 4.2, 3.55, 1.2, BY0 + .05, 3.85, .03); W.r('soffit', -8.8, BY0 - 4.0, 3.52, 1.0, BY0 - .05, 3.56, .005); W.solid(-9, BY0 - 4.2, 3.5, 1.2, BY0, 3.9)
        for i in range(9): W.r('lamp_l', -8.2 + i * 1.1, BY0 - 3.8, 3.505, -8.16 + i * 1.1, BY0 - .3, 3.525, .004)
        for x in (-8.6, .8): W.cyl('bronze', (x, BY0 - 3.8, .18), (x, BY0 - 3.8, 3.56), .06, 20); W.solid(x - .07, BY0 - 3.87, 0, x + .07, BY0 - 3.73, 3.5); OUTL.append((x * .6 - 1.6, BY0 - 2.4, 3.2))
        neon(W, 'neon_w', 'BOWLING   ARCADE   ROOFTOP', .42, -3.9, BY0 - 4.27, 3.95, .012)
        # the ramp up to the door's level: the plaza is .12 lower
        W.quad('stone_k', (-5.8, BY0 - 1.7, .185), (-2.0, BY0 - 1.7, .185), (-2.0, BY0 + .1, FL), (-5.8, BY0 + .1, FL)); W.solid(-5.8, BY0 - .8, 0, -2.0, BY0 + .1, FL - .02)
        put_pair('slide_tall', 'l', 10, (-3.9, BY0 - .02, FL), 0.0, 1.68, 2.75, 1.60, .9, 3.0, '#1a1613', 0)
        # ---- the club's portal: board-marked concrete, a mouth in violet light
        wall(CON, 'wall_d', 18.0, BY0 - .3, 30.0, BY0 - .3, 0, g1, .35, holes=((3.6, 8.4, .18, 3.4),), g_rev='stone_k')
        for k in range(5):
            o = .28 * k; y = BY0 - .55 - .34 * k; x0, x1, z1 = 21.35 - o, 26.65 + o, 3.62 + o * .8; m = 'conc_b' if k % 2 else 'stone_k'
            for a in ((x0 - .28, y - .34, .1, x0, y + .02, z1 + .28), (x1, y - .34, .1, x1 + .28, y + .02, z1 + .28), (x0, y - .34, z1, x1, y + .02, z1 + .28)): W.r(m, *a, .012)
            for a in ((x0 - .015, y - .2, .2, x0 + .012, y - .17, z1), (x1 - .012, y - .2, .2, x1 + .015, y - .17, z1), (x0, y - .2, z1 - .012, x1, y - .17, z1 + .015)): W.r('neon_v', *a, .004)
            W.solid(x0 - .28, y - .34, 0, x0, y + .02, z1); W.solid(x1, y - .34, 0, x1 + .28, y + .02, z1)
        W.r('stone_k', 20.0, BY0 - 2.6, .1, 28.0, BY0 + .1, FL, .01); W.solid(20, BY0 - 2.6, 0, 28, BY0 + .1, FL)
        W.r('stone_k', 20.0, BY0 - 2.95, .1, 28.0, BY0 - 2.55, .24, .01); W.solid(20, BY0 - 2.95, 0, 28, BY0 - 2.55, .24)
        text(W, 'neon_p', 'UNDERTOW', .62, 24.0, BY0 - 2.22, 4.98, .03); neon(W, 'neon_v', 'UNDERTOW', .62, 24.0, BY0 - 2.27, 4.98, .010)
        put_pair('steel', 's', 8, (24.0, BY0 + .06, FL), 0.0, 1.2, 2.5, 95.0, 1.0, 0.0, '#120a18', 0)
        W.r('stone_k', 21.6, BY0 - .28, FL, 22.78, BY0 + .05, 3.4, .01); W.r('stone_k', 25.22, BY0 - .28, FL, 26.4, BY0 + .05, 3.4, .01); W.r('stone_k', 22.7, BY0 - .28, 2.82, 25.3, BY0 + .05, 3.4, .01)
        W.solid(21.6, BY0 - .3, 0, 22.78, BY0 + .05, 3.4); W.solid(25.22, BY0 - .3, 0, 26.4, BY0 + .05, 3.4)
        # ---- west, north and east walls
        wall(CON, 'wall_d', BX0, BY1, BX0, BY0, 0, g1, .4, holes=((25.0, 35.0, 1.0, 4.4),), g_rev='bronze')
        glazing(BX0 + .2, 25.0, BX0 + .2, 15.0, 1.0, 4.4, 2.0, col=False)
        wall('clad_d', 'wall_d', BX1, BY1, BX0, BY1, 0, g1, .4)
        wall(CON, 'wall_d', BX1, BY0 - .3, BX1, BY1, 0, g1, .4)
        for i in range(12): W.r('walnut', BX1 + .02, 16 + i * 2.8, .5, BX1 + .12, 17.6 + i * 2.8, 5.0, .02) if i % 3 else None
        for k, (y, z) in enumerate(((22.0, 2.7), (30.4, 2.7), (38.8, 2.7))):            # lit poster cases on the east wall
            f = Fr(BX1, y, 0, math.pi / 2); f.r('bronze', -1.5, -.16, z - 1.6, 1.5, 0, z + 1.6, .03); pic(f, 'cells_lit', -1.4, 1.4, z - 1.5, z + 1.5, -.165, cell_uv((0, 4, 3)[k]))
        # ---- the floor between: a white band with a line of light under its lip, all the way round
        for x0, y0, x1, y1 in ((BX0 - 1.0, BY0 - 1.1, 18.0, BY0 + .3), (18.0, BY0 - 1.1, BX1 + 1.0, BY0 + .3), (BX0 - 1.0, BY1 - .3, BX1 + 1.0, BY1 + 1.0), (BX0 - 1.0, BY0 + .3, BX0 + .3, BY1 - .3), (BX1 - .3, BY0 + .3, BX1 + 1.0, BY1 - .3)):
            W.r(WHITE, x0, y0, 5.30, x1, y1, 5.90, .03); W.solid(x0, y0, 5.3, x1, y1, 5.9)
        for a in ((BX0 - .8, BY0 - .95, 5.285, BX1 + .8, BY0 - .90, 5.305), (BX0 - .8, BY1 + .85, 5.285, BX1 + .8, BY1 + .9, 5.305), (BX0 - .85, BY0 - .8, 5.285, BX0 - .8, BY1 + .8, 5.305), (BX1 + .8, BY0 - .8, 5.285, BX1 + .85, BY1 + .8, 5.305)): W.r('lamp_l', *a, .004)
        # ---- the top floor: glass on three sides, the kitchen's wall to the north, the long roof
        u0, u1 = UP, 9.50
        glazing(UX0, 17.0, 29.4, 17.0, u0, u1, 1.95, (8.5,), lit=1); glazing(29.4, 17.0, 29.4, 43.0, u0, u1, 2.0, (8.5,), lit=1)
        glazing(UX0, 49.6, UX0, 17.0, u0, u1, 1.92, (8.5,), skip=((15.4, 19.0, 8.5),), lit=1)
        wall('clad_d', 'wall_t', 29.4, 49.6, UX0, 49.6, u0, u1, .3); wall('clad_d', 'wall_t', 29.4, 43.0, 29.4, 49.6, u0, u1, .3)
        put_pair('slide_tall', 'l', 10, (UX0, 32.4, UP), 90.0, 1.8, 2.60, 1.70, .9, 3.0, '#1a1613', 0)
        W.r(WHITE, UX0 - 3.4, 14.2, 9.62, 32.2, 52.0, 10.06, .05); W.r('soffit', UX0 - 3.2, 14.4, 9.59, 32.0, 51.8, 9.63, .004); W.solid(UX0 - 3.4, 14.2, 9.6, 32.2, 52, 10.06)
        for a in ((UX0 - 3.25, 14.35, 9.575, 32.05, 14.40, 9.60), (UX0 - 3.25, 14.35, 9.575, UX0 - 3.2, 51.8, 9.60), (32.0, 14.35, 9.575, 32.05, 51.8, 9.60)): W.r('lamp_l', *a, .004)
        for x in (-13.6, -2.8, 8.0, 18.8, 31.2): W.cyl('bronze', (x, 14.9, 5.9), (x, 14.9, 9.62), .09, 24); W.solid(x - .1, 14.8, 5.9, x + .1, 15.0, 9.6)
        W.r('roof', UX0 - 3.0, 14.6, 10.05, 31.8, 51.6, 10.10, .01)
        for x, y, w, d, h in ((4, 44, 4.4, 2.2, 1.5), (11, 44, 3.0, 2.2, 1.9), (18, 43, 5, 3, 1.4)):          # machines on the roof behind a screen
            W.r('steel', x, y, 10.1, x + w, y + d, 10.1 + h, .04)
            for i in range(int(w / .9)): W.add('dark', M.placed(M.lathe(M.Mesh(), [(.0, .0), (.36, .0), (.38, .05), (.36, .08), (.0, .06)], 20), (x + .6 + i * .95, y + d / 2, 10.1 + h)))
        for i in range(28): W.r('clad_d', 1.6 + i * .86, 41.4, 10.1, 1.62 + i * .86 + .5, 41.46, 12.2, .01)
        # solar panels
        for i in range(9):
            for j in range(3): W.add('solar', M.placed(M.rbox(M.Mesh(), (-.85, -.5, 0), (.85, .5, .035), .008, 1), (-8 + i * 1.8, 22 + j * 4.4, 10.35)))
        # the balcony along the south front and the terrace's rail
        rail_glass([(BX1 + .8, 49.8), (BX1 + .8, BY0 - .85), (BX0 - .8, BY0 - .85), (BX0 - .8, BY1 + .8), (UX0, BY1 + .8)], UP)
        # ---- the great sign on the roof's edge, a pin and a ball in tubes over the terrace's corner
        for x in range(-9, 31, 4): W.r('dark', x - .04, 14.9, 10.06, x + .04, 14.98, 11.0, .01)
        W.r('dark', -10.6, 14.86, 10.42, 30.6, 14.96, 10.50, .01); W.r('dark', -10.6, 14.86, 12.32, 30.6, 14.96, 12.40, .01)
        text(W, 'sign_face', 'AFTERGLOW', 3.0, 10.0, 14.84, 10.55, .10, 5); neon(W, 'neon_o', 'AFTERGLOW', 3.0, 10.0, 14.70, 10.55, .034, 1.0)
        pin_sign(BX0 + 3.4, BY0 - .5, 5.95)
        SHEL.append((BX0, BY0, UX0, BY1, 5.3)); SHEL.append((UX0, 14.2, 32.2, 52.0, 9.6)); SHEL.append((-9, BY0 - 4.2, 1.2, BY0, 3.5))
        # ---- floors and ceilings
        for q in ring4(18.0, BY0 + .05, BX1 - .4, BY1 - .4, CS[0], CS[2], CS[1], CS[3]): floor_box('stone_k' if q[1] < 30 else 'conc_f', *q, FL, .9)
        floor_box('terrazzo', -11.0, BY0 + .12, 5.0, 34.0, FL, .9); floor_box('carpet', 5.0, BY0 + .12, 18.0, 34.0, FL, .9); floor_box('carpet', -11.0, 34.0, 18.0, BY1 - .4, FL, .9)
        floor_box('carpet', BX0 + .4, BY0 + .12, -11.0, 24.0, FL, .9); W.solid(BX0 + .4, 24.0, -.6, -11.0, BY1 - .4, FL)
        ceil_quad('ceil_k', BX0 + .4, BY0, UX0, BY1 - .4, 5.29)
        for q in ring4(UX0, BY0, BX1 - .4, BY1 - .4, ST[0], ST[2] + 1.4, ST[1], ST[3]): ceil_quad('ceil_w' if q[1] < 34 else 'ceil_k', *q, 5.29)
        for q in ring4(UX0, 15.0, 29.4, 49.6, ST[0], ST[2] + 1.4, ST[1], ST[3]): floor_box('oak_floor', *q, UP, .3)
        W.quad('deck', (BX0, 14.2, UP), (UX0, 14.2, UP), (UX0, BY1, UP), (BX0, BY1, UP)); W.solid(BX0, 14.2, UP - .3, UX0, BY1, UP); W.quad('deck', (UX0, 14.2, UP), (30, 14.2, UP), (30, 17.0, UP), (UX0, 17.0, UP))
        ceil_quad('ceil_w', UX0, 17.0, 29.4, 49.6, 9.5)
        for x0, y0, x1, y1 in ((ST[0], ST[2] + 1.4, ST[0], ST[3]), (ST[1], ST[3], ST[1], ST[2] + 1.4)): wall('render', 'render', x0, y0, x1, y1, 5.29, UP, .02, False)
        W.quad('render', (ST[0], ST[2] + 1.4, 5.29), (ST[0], ST[2] + 1.4, UP), (ST[1], ST[2] + 1.4, UP), (ST[1], ST[2] + 1.4, 5.29))
        rail_glass([(ST[0] - .06, ST[3]), (ST[0] - .06, ST[2] + 1.34), (ST[1] + .06, ST[2] + 1.34), (ST[1] + .06, ST[3])], UP)


def moving():
    """What the game moves or lights by the beat: each group round its own origin (levels/city/code/party_centre.cpp)."""
    with zone('d'):
        W.add('pin', pin_mesh(18)); W.add('pin_r', pin_stripes(18))
        for k, g in enumerate(('ball_a', 'ball_b', 'ball_c', 'ball_d')): ball_with_holes(W, g)
        # the pin setter's sweep bar, one for a lane
        W.r('sweep', -.60, -.05, .02, .60, .05, .30, .02); W.r('sweep_l', -.5, -.056, .12, .5, -.049, .2, .002)
        # a moving head: yoke fixed, the lamp round its middle, its light leaving along -z
        W.r('headbox', -.13, -.13, -.20, .13, .13, .17, .05, 3); W.lathe('headbox', [(.10, -.24), (.115, -.20)], seg=20); 
        W.lathe('head_lens', [(.0, -.225), (.09, -.225), (.10, -.215)], seg=20)
        for a in range(6): t = TAU * a / 6; W.ball('head_lens', .055 * math.cos(t), .055 * math.sin(t), -.226, .02, seg=8, rings=6)
        # the mirror ball: facets
        m = M.Mesh(); R = .55; rings = 22
        for j in range(rings):
            t0, t1 = math.pi * j / rings, math.pi * (j + 1) / rings; tm = (t0 + t1) / 2; n = max(6, int(2 * rings * math.sin(tm)))
            for i in range(n):
                a0, a1 = TAU * i / n + .010 / max(.2, math.sin(tm)), TAU * (i + 1) / n - .010 / max(.2, math.sin(tm)); q = [(R * math.sin(t) * math.cos(a), R * math.sin(t) * math.sin(a), R * math.cos(t)) for t, a in ((t1 - .008, a0), (t1 - .008, a1), (t0 + .008, a1), (t0 + .008, a0))]
                am = (a0 + a1) / 2; m.quad(*q, n=[(math.sin(tm) * math.cos(am), math.sin(tm) * math.sin(am), math.cos(tm))] * 4)
        W.add('mirror', m); W.ball('core', 0, 0, 0, R * .985, seg=32, rings=20)


def moving_bar():
    """What a barman has in his hands (engine/vk_engine/people/party_play.h bar): the shaker, a glass of beer; each stands on its origin."""
    with zone('d'):
        W.lathe('shaker', [(0, 0), (.036, 0), (.038, .004), (.045, .13), (.0455, .135), (.044, .138), (.040, .175), (.026, .20), (.0255, .205), (.0245, .232), (.018, .24), (0, .242)], seg=32)
        W.lathe('glass_beer', [(0, 0), (.030, 0), (.031, .004), (.039, .132), (0, .133)], seg=24); W.lathe('glass_foam', [(.039, .132), (.040, .150), (.034, .157), (0, .160)], seg=24)

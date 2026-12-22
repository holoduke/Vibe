# THE PIER, made again (2026-12-22; the owner: "make the pier much higher quality. textures, wear etc"). Run by make_beach.py:
# pier(y0) keeps what the plain pier declares - colliders, the people's nodes and seats, the lamps, the footprint, its share of
# the random stream - and puts these shapes in the place of its geometry. Timber: pier_* (place.pkg, shaders/timber_finish.glsl).
_hk = dict(globals())
exec(open(os.path.join(os.path.dirname(_here), 'harbor', 'harbor_kit.py'), encoding='utf8').read(), _hk)      # (gulls, coils, cleats, pots, boxes, tubes along a path)
_pier_plain = pier
PR = random.Random(20261222)

def board(g, lo, hi, along, skew=0.0, r=0.007):
    """A sawn board that no longer lies quite true."""
    c = [(a + b)/2 for a, b in zip(lo, hi)]; h = [(b - a)/2 for a, b in zip(lo, hi)]
    with at(c[0], c[1], c[2], skew): cbox(g, tuple(-v for v in h), tuple(h), r, along=along)
def pile(x, y, z0, z1, r, lean=(0.0, 0.0), head=True):
    """A driven trunk: out of round, tapering, leaning a little, its head cut and split, a worn band and growth at the water."""
    seg, n = 18, 9; ph = [PR.uniform(0, 6.28) for _ in range(3)]
    def P(i, k):
        t = k/n; a = TAU*i/seg; q = r*(1.10 - .16*t)*(1 + .045*math.sin(2*a + ph[0]) + .03*math.sin(3*a + ph[1] + t*2) + .012*math.sin(7*a + ph[2]))
        return Vector((x + lean[0]*t + q*math.cos(a), y + lean[1]*t + q*math.sin(a), lerp_(z0, z1, t)))
    for k in range(n):
        for i in range(seg):
            a, b, c, d = P(i, k), P(i + 1, k), P(i + 1, k + 1), P(i, k + 1); m = [Vector((math.cos(TAU*j/seg), math.sin(TAU*j/seg), .02)) for j in (i, i + 1)]
            u = [r*TAU*i/seg, r*TAU*(i + 1)/seg]; o = x*3.1 + y
            tri('pier_dk', a, b, c, (m[0], m[1], m[1]), uv=[(a.z + o, u[0]), (b.z + o, u[1]), (c.z + o, u[1])]); tri('pier_dk', a, c, d, (m[0], m[1], m[0]), uv=[(a.z + o, u[0]), (c.z + o, u[1]), (d.z + o, u[0])])
    top = Vector((x + lean[0], y + lean[1], z1 + .012))
    for i in range(seg): tri('pier_a', top, P(i, n), P(i + 1, n))
    if z0 < SEA:
      with zone('d40_pier'):
        for k in range(40):                               # (barnacles, thickest at the middle of the tide)
            a = PR.uniform(0, 6.28); z = SEA + PR.gauss(.12, .22); t = (z - z0)/(z1 - z0); q = r*(1.10 - .16*t)
            c = (x + lean[0]*t + q*math.cos(a), y + lean[1]*t + q*math.sin(a), z); s = PR.uniform(.010, .024)
            tube('barnacle', c, (c[0] + s*.9*math.cos(a), c[1] + s*.9*math.sin(a), z), s, s*.45, 5)
def nail(x, y, z):
    P = [(x + .0075*math.cos(k*TAU/6), y + .0075*math.sin(k*TAU/6), z) for k in range(6)]
    for k in range(1, 5): tri('pier_rust', P[0], P[k], P[k + 1])
def lerp_(a, b, t): return a + (b - a)*t
def bolt(p, d, r=.017):
    p = Vector(p); d = Vector(d); tube('pier_rust', p, p + d*.006, r*1.9, seg=10); tube('pier_rust', p + d*.006, p + d*.024, r, seg=6)

def pier(y0):
    global G
    keep = G; G = {}
    zt = _pier_plain(y0)
    own = G; G = keep
    gone = {'wood_w', 'wood_d', 'weed', 'rope', 'steel', 'steel_d', 'p_orange', 'p_white'}
    for g, v in own.items():
        z, m = g.split('.', 1)
        if not (z in ('pier', 'd40_pier') and m in gone): G.setdefault(g, []).extend(v)
    boxes, lights = len(BOXES), len(LIGHTS)
    x0, x1, w, hx1, hw = 22.5, 82.0, 2.4, 86.4, 3.0; edge = w/2 - .2
    shade = lambda: PR.choices(('pier_a', 'pier_b', 'pier_c', 'pier_new'), (40, 34, 22, 4))[0]
    with zone('pier'):
        # the deck: boards of uneven width, a few cupped, slewed or renewed; ends that never line up
        def deck(xa, xb, half):
            x = xa
            while x < xb - .03:
                b = min(PR.uniform(.125, .165), xb - x); e0, e1 = PR.uniform(-.035, .02), PR.uniform(-.02, .035); dz = PR.uniform(-.006, .0)
                board(shade(), (x + .006, y0 - half + e0, zt - .05 + dz), (x + b - .006, y0 + half + e1, zt + dz), (0, 1, 0), PR.gauss(0, .22)); x += b
        deck(x0, x1, w/2); deck(x1, hx1, hw)
        # what carries it: three stringers in lengths that overlap, doubled cap beams with their bolts, braces both ways
        for k, s in enumerate((-edge, 0.0, edge)):
            x = x0 - .1
            while x < hx1:
                b = min(x + 7.0 + .5*k, hx1 + .05); cbox('pier_dk', (x, y0 + s - .06, zt - .29), (b, y0 + s + .06, zt - .052), .012, along=(1, 0, 0)); x = b
        for s in (-hw + .15, hw - .15): cbox('pier_dk', (x1 + .02, y0 + s - .06, zt - .29), (hx1, y0 + s + .06, zt - .052), .012, along=(1, 0, 0))
        bents = [x0 + 2.0 + 3.5*k for k in range(18)]
        for k, x in enumerate(bents):
            if x >= hx1: break
            g0 = ground(x); tall = x < x1
            for s in (-1, 1):
                pile(x, y0 + s*edge, g0 - 1.2, zt - .06, .125, (PR.gauss(0, .015), PR.gauss(0, .015)))
                cbox('pier_dk', (x + s*.13 - .035, y0 - w/2 - .10, zt - .50), (x + s*.13 + .035, y0 + w/2 + .10, zt - .29), .012, along=(0, 1, 0))
                for t in (-1, 1): bolt((x + s*.165, y0 + t*edge, zt - .39), (s, 0, 0))
                if tall:                                   # the rail's posts: sawn, bolted to the stringer, their tops bevelled
                    a = y0 + s*edge; cbox('pier_dk', (x - .055, a - .055, zt - .34), (x + .055, a + .055, zt + 1.03), .010, along=(0, 0, 1))
                    P = [(x - .055, a - .055), (x + .055, a - .055), (x + .055, a + .055), (x - .055, a + .055)]
                    for (ax, ay), (bx, by) in zip(P, P[1:] + P[:1]): tri('pier_a', (ax, ay, zt + 1.03), (bx, by, zt + 1.03), (x, a, zt + 1.062))
                    for z in (.20, .27): bolt((x, a + s*.055, zt - z), (0, s, 0), .013)
            if zt - g0 > 1.5:
                lo = max(g0 + .35, zt - 2.7)
                for s in (-1, 1): beam('pier_dk', (x + s*.17, y0 - s*edge, zt - .58), (x + s*.17, y0 + s*edge, lo), .05, .15); bolt((x + s*.197, y0 - s*edge, zt - .60), (s, 0, 0)); bolt((x + s*.197, y0 + s*edge, lo + .02), (s, 0, 0))
            if zt - g0 > 2.2 and k % 3 == 0 and k + 1 < len(bents) and bents[k + 1] < x1:
                for s in (-1, 1): beam('pier_dk', (x, y0 + s*(edge + .15), zt - .62), (bents[k + 1], y0 + s*(edge + .15), max(ground(bents[k + 1]) + .4, zt - 2.5)), .05, .14)
        for px, py in ((x1 + .15, -hw + .15), (hx1 - .15, -hw + .15), (x1 + .15, hw - .15), (hx1 - .15, hw - .15), (hx1 - .15, 0.0)):
            pile(px, y0 + py, ground(px) - 1.2, zt + 1.10, .135, (PR.gauss(0, .02), 0)); lathe('pier_lead', (px, y0 + py, zt + 1.09), [(.142, -.05), (.146, .015), (.09, .05), (0, .075)], 18, False, False)
            _hk['loop']('rope', (px, y0 + py, zt + .40), .145, .017, 'z', 18, 6); _hk['loop']('rope', (px, y0 + py, zt + .755), .143, .017, 'z', 18, 6)
        # the rails: a broad top board scarfed over every post, hung ropes in two sags, worn and dark where hands go
        def railing(P):
            for (ax, ay), (bx, by) in zip(P, P[1:]):
                L = math.hypot(bx - ax, by - ay); t = math.degrees(math.atan2(by - ay, bx - ax))
                with at((ax + bx)/2, y0 + (ay + by)/2, zt + 1.075 + PR.uniform(-.004, .004), t + PR.gauss(0, .12)): cbox(shade(), (-L/2 - .02, -.075, -.022), (L/2 - .012, .075, .022), .010, along=(1, 0, 0)); [bolt((e*(L/2 - .06), d, .022), (0, 0, 1), .007) for e in (-1, 1) for d in (-.03, .03)]
                for z, dr in ((.75, .085), (.40, .11)): _hk['path']('rope', sag((ax, y0 + ay, zt + z), (bx, y0 + by, zt + z), dr*PR.uniform(.7, 1.2), 10), .0155, 7)
        posts = [x for x in bents if x < x1]
        for s in (-edge, edge): railing([(x, s) for x in posts] + [(x1 + .15, s)])
        railing([(x1 + .15, -hw + .15), (hx1 - .15, -hw + .15)]); railing([(x1 + .15, hw - .15), (hx1 - .15, hw - .15)]); railing([(hx1 - .15, -hw + .15), (hx1 - .15, 0), (hx1 - .15, hw - .15)]); railing([(x1 + .15, -hw + .15), (x1 + .15, -edge)]); railing([(x1 + .15, hw - .15), (x1 + .15, edge)])
        for s in (-1, 1): cbox('pier_dk', (x0 + 2, y0 + s*(w/2 - .05) - .035, zt + .02), (x1 - .1, y0 + s*(w/2 - .05) + .035, zt + .09), .012, along=(1, 0, 0))
        # the ladder, tyres against the head, the lamps' posts, the bench
        _hk['ladder'](x1 + 2.4, y0 - hw + .05, SEA - 1.3, zt + .02, 0, False, 'steel', .5)
        for s in (-.25, .25): _hk['path']('steel', [(x1 + 2.4 + s, y0 - hw - .13, zt), (x1 + 2.4 + s, y0 - hw - .13, zt + .92), (x1 + 2.4 + s, y0 - hw + .35, zt + .92), (x1 + 2.4 + s, y0 - hw + .35, zt)], .021, 8)
        for a in (x1 + .9, x1 + 3.6):
            for s in (-1, 1): _hk['loop']('pier_rubber', (a, y0 + s*(hw + .16), zt - .75), .30, .11, 'y', 22, 12); _hk['path']('rope', [(a, y0 + s*(hw + .16), zt - .44), (a, y0 + s*(hw + .04), zt - .02), (a, y0 + s*(hw - .1), zt + .012)], .014, 6)
        for px, py, z in ((hx1 - .3, -hw + .3, 0), (x0 + 16.0, edge, 1.0), (x0 + 40.0, -edge, 1.0)):
            cbox('pier_dk', (px - .05, y0 + py - .05, zt + z), (px + .05, y0 + py + .05, zt + 2.8), .010, along=(0, 0, 1)); lathe('steel_d', (px, y0 + py, zt + 2.59), [(.065, .19), (.13, .205), (.02, .28)], 14); _hk['path']('steel_d', [(px, y0 + py, zt + 2.3), (px + .16, y0 + py, zt + 2.36), (px + .16, y0 + py, zt + 2.62)], .010, 6)
        with at(x1 + 2.0, y0 + hw - .75, zt, 0.0):
            for s in (-.78, .78): cbox('steel_d', (s - .03, -.24, 0), (s + .03, .22, .40), .02); beam('steel_d', (s, .19, .38), (s, .27, .88), .05, .04)
            for k in range(4): board(shade(), (-.9, -.27 + .125*k, .405), (.9, -.155 + .125*k, .45), (1, 0, 0), PR.gauss(0, .3))
            for k in range(2): board(shade(), (-.9, .20 + .02*k, .56 + .16*k), (.9, .235 + .02*k, .69 + .16*k), (1, 0, 0), 0)
    with zone('d40_pier'):
        # nails with their rust, two at every end; a steel plate over a rotten spot; what fishermen leave
        for i in range(int((x1 - x0)/.145)):
            for s in (-edge, 0, edge):
                for d in (.035, .105): x = x0 + .145*i + d; nail(x, y0 + s + PR.uniform(-.02, .02), zt + .0015)
        with at(x0 + 27.3, y0 + .35, zt, 4):
            cbox('pier_rust', (-.32, -.26, 0), (.32, .26, .006), .003); [tube('steel', (a, b, .006), (a, b, .011), .012, seg=8) for a in (-.27, 0, .27) for b in (-.21, .21)]
        for cx in (x0 + 20.0, x0 + 34.0, x0 + 48.0): _hk['cleat'](cx, y0 + w/2 - .30, zt); _hk['cleat'](cx + 1.2, y0 - w/2 + .30, zt)
        _hk['coil'](x1 + .85, y0 - hw + .95, zt, .27, .016, 5, 'rope'); _hk['coil'](x0 + 34.8, y0 + .72, zt, .20, .013, 4, 'rope')
        _hk['buoyring'](hx1 - .20, y0 + 1.5, zt - .55, -90, False)
        cbox('pier_new', (hx1 - .22, y0 + 1.12, zt + .36), (hx1 - .19, y0 + 1.88, zt + 1.05), .01)
        _hk['pot'](x1 + 3.4, y0 - 1.75, zt); _hk['pot'](x1 + 3.42, y0 - 1.77, zt + .44); _hk['fishbox'](x1 + 3.5, y0 + .55, zt, 'pblue', True); _hk['fishbox'](x1 + 3.5, y0 + 1.42, zt, 'p_white', False)
        # the bait board on the rail with its knife and stains, a bucket, two rods in their holders, their lines out
        with at(hx1 - .32, y0 - .85, zt + 1.10):
            board('pier_new', (-.20, -.45, 0), (.20, .45, .035), (0, 1, 0)); cbox('steel', (-.08, -.12, .036), (-.055, .10, .039), .001); cbox('p_black', (-.085, .10, .036), (-.05, .22, .055), .006); blob('fish', (.05, .1, .055), .035, .15, .02, 4, 12, 7, .04, -1)
        lathe('p_white', (x1 + 2.9, y0 - 2.35, zt), [(.105, 0), (.14, .27), (.147, .275), (.135, .27), (.10, .02)], 22, True, False); _hk['loop']('steel', (x1 + 2.9, y0 - 2.35, zt + .27), .14, .004, 'y', 14, 5, 20, 160)
        for a, b in ((-1.6, .9), (.7, 1.3)):
            tube('p_black', (hx1 - .25, y0 + a, zt + .55), (hx1 - .02, y0 + a + .02, zt + 1.35), .022, .016, 10); tube('steel_d', (hx1 - .02, y0 + a + .02, zt + 1.35), (hx1 + 1.0, y0 + a + .1*b, zt + 3.4), .008, .002, 6); cyl_reel(hx1 - .10, y0 + a - .05, zt + 1.02); _hk['path']('p_white', sag((hx1 + 1.0, y0 + a + .1*b, zt + 3.4), (hx1 + 7.5, y0 + a + b, SEA + .02), .5, 10), .0011, 3)
        # gulls on the head's posts; wrack caught on the braces
        _hk['gull'](hx1 - .15, y0 + hw - .15, zt + 1.165, 200); _hk['gull'](x1 + .15, y0 - hw + .15, zt + 1.165, 75); _hk['gull'](bents[9], y0 + edge, zt + 1.097, 20)
        for k in range(26):
            x = PR.choice(bents[8:17]) + PR.uniform(-.2, .2); s = PR.choice((-1, 1)); z = SEA + PR.uniform(.1, .7); L = PR.uniform(.2, .55)
            sheet('wrack', [[(x + d + .03*math.sin(j*1.7 + k), y0 + s*(edge + .14) + .02*math.sin(j + k), z - L*j/4) for d in (-.018, .018)] for j in range(5)])
    del BOXES[boxes:]; del LIGHTS[lights:]                 # (the plain pier's own were kept: nothing that people walk by moves)
    return zt
def cyl_reel(x, y, z): tube('steel', (x, y - .03, z), (x, y + .03, z), .032, seg=14); tube('p_black', (x, y - .04, z), (x, y - .03, z), .042, seg=14); tube('steel', (x, y + .03, z), (x + .05, y + .06, z - .03), .005, seg=6)

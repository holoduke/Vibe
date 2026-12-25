# THE WEATHER DECKS (run by make_cargo_ship.py): the plating, the forecastle, the cranes, the cargo and its lashings, the flight deck.
def deck_edge(x, z, off=.06): return max(0.0, width(min(x, stem(z) - .02), z) - off - (.10 if x > 38 else 0))
def deck_plate(g, x0, x1, z, holes=(), under='white', step=1.0, fn=deck_edge):
    """A deck between the ship's sides, following them; holes (x0, x1, y0, y1)."""
    n = int(math.ceil((x1 - x0)/step)); X = sorted({x0 + (x1 - x0)*i/n for i in range(n + 1)} | {v for h in holes for v in h[:2]})
    for a, b in zip(X, X[1:]):
        wa, wb = fn(a, z), fn(b, z); H = [h for h in holes if h[0] - 1e-6 <= a and b <= h[1] + 1e-6]
        Y = sorted({-1e9, 1e9} | {v for h in H for v in h[2:]})
        for c, d in zip(Y, Y[1:]):
            if any(h[2] - 1e-6 <= c and d <= h[3] + 1e-6 for h in H): continue
            a, b = [min(v, stem(z) - .06) for v in (a, b)]; p = [(a, max(-wa, c), z), (b, max(-wb, c), z), (b, min(wb, d), z), (a, min(wa, d), z)]
            quad(g, *p); quad(under, *[(q[0], q[1], z - .1) for q in reversed(p)])
            BOX((a, max(-min(wa, wb), c), z - .1), (b, min(min(wa, wb), d), z))
STAIR1 = (-29.0, -22.6, -6.3, -5.0)         # the hole over the stair out of the hold (x0 x1 y0 y1)
def plates():
    deck_plate('nonskid', -48, 28, DECK, [STAIR1], step=4)
    deck_plate('nonskid', 28, 47.4, FORE, step=.8)
    # the forecastle's break: a bulkhead across, a door each side, two stairs up
    w = deck_edge(28, 8); wall((28, w), (28, -w), DECK, FORE - .1, out='haze', inn=None)
    with at(28, 0, 0, -90):
        for s in (-1, 1): door_(s*5.9, DECK, 0, label=('PAINT STORE', 'BOSUN STORE')[s > 0])
        with zone('d120_break'):
            for s in (-1, 1): wirebox(s*4.6, 0, DECK + .9); lampstrip(s*5.9, -.12, FORE - .2, 'x', .7, None, 'tube')
            words('white', 'DANGER   WINCHES', (0, -.012, 8.4), (1, 0, 0), (0, 0, 1), .30)
    for s in (-1, 1): stairs(24.6, 28.05, s*3.0 - .45, s*3.0 + .45, DECK, FORE)
    rails([(28.05, -7.6), (28.05, -3.5)], FORE); rails([(28.05, -2.5), (28.05, 2.5)], FORE); rails([(28.05, 3.5), (28.05, 7.6)], FORE)
    # the side rails of the weather deck, gaps for the boarding places
    for s in (-1, 1):
        e = s*(deck_edge(0, DECK) - .06)
        with zone('d420_rails'):
            rails([(-34.5, e), (-13.6, e)], DECK, step=1.7); rails([(-12.3, e), (24, e), (26.2, s*(deck_edge(26.2, DECK) - .06))], DECK, step=1.7)
            rails([(-47.8, s*(deck_edge(-47.8, DECK) - .06)), (-43, s*(deck_edge(-43, DECK) - .06)), (-39, s*(deck_edge(-39, DECK) - .06)), (-34.5, e)], DECK, h=1.0)
    with zone('d420_rails'): rails([(-47.85, -7.6), (-47.85, 7.6)], DECK, h=1.0)
    with zone('d420_rails'):
        for s in (-1, 1):
            tube('chain', (-13.6, s*(B - .12), 7.95), (-12.3, s*(B - .12), 7.95), .014, seg=5)
    # the bulwark's inside, its brackets
    F = [27 + .7*i for i in range(30)]
    for s in (-1, 1):
        for a, b in zip(F, F[1:]):
            za, zb = max(DECK if a < 28 else FORE, 0), DECK if a < 28 else FORE
            ta, tb = top(a), top(b); wi = lambda x, z: s*max(0, width(min(x, stem(z) - .12), z) - .09)
            P = [(min(x, stem(z) - .14), wi(x, z), z) for x, z in ((a, za), (b, zb), (b, tb), (a, ta))]; quad('haze', *(P if s < 0 else P[::-1])[::-1])
        with zone('d150_bulwark'):
            for x in [28.8 + 1.4*i for i in range(12)]:
                w = width(x, FORE) - .10
                if w > .8: tri2('haze', (x, s*w, FORE), (x, s*(w - .45), FORE), (x, s*(width(x, top(x) - .1) - .10), top(x) - .1))
def forecastle():
    for s in (-1, 1):
        # the windlass of each side with its chain from the locker to the hawse
        with at(37.2, s*2.0, FORE):
            cbox('dark', (-1.2, -1.0, 0), (1.3, 1.0, .10), .02); tube('haze2', (0, -.75, .75), (0, .75, .75), .26, seg=22); tube('dark2', (0, -.14, .75), (0, .14, .75), .52, seg=20)
            for k in range(10): a = k*TAU/10; beam('dark2', (.44*math.cos(a), -.16, .75 + .44*math.sin(a)), (.60*math.cos(a), -.16, .75 + .60*math.sin(a)), .32, .10, .01)
            for q in (-.55, .55): cbox('haze2', (-.35, q - .08, .10), (.35, q + .08, 1.05), .04)
            tube('haze2', (0, s*.75, .75), (0, s*1.25, .75), .22, .27, 22); tube('haze2', (0, s*1.25, .75), (0, s*1.29, .75), .36, seg=24); cbox('haze2', (-1.05, -.5, .1), (-.42, .35, .95), .06); tube('grey', (-.75, -.45, .55), (-.75, -.95, .55), .20, seg=18)
            loop('red', (.62, -s*.3, 1.05), .20, .016, 'x', 18, 6); BOX((-1.1, -.9, 0), (.7, .9, 1.1))
        links = sag((37.5, s*2.0, FORE + 1.20), (40.0, s*2.35, FORE + .22), .10, 14)
        for i, (a, b) in enumerate(zip(links, links[1:])): beam('dark2', a, b, .17 if i % 2 else .06, .06 if i % 2 else .17, .02)
        tube('haze2', (40.1, s*2.4, FORE), (40.35, s*2.55, FORE + .28), .34, .30, 20); tube('black', (40.32, s*2.53, FORE + .26), (40.36, s*2.555, FORE + .285), .25, seg=18); cbox('haze2', (38.6, s*2.17 - .22, FORE), (39.0, s*2.17 + .22, FORE + .34), .03)
        for x, y, t in ((31.2, 5.8, 0), (36, 4.75, -14), (42.0, 1.75, -35)): bitts(x, s*y, FORE, s*t)
        for x in (33.6, 39.2, 43.4):                              # fairleads in the bulwark
            w = width(x, 9.8); t = math.degrees(math.atan2(-(width(x + .3, 9.8) - width(x - .3, 9.8)), .6)); loop('haze2', (x, s*(w - .03), 9.95), .26, .085, 'y', 20, 10); tube('black', (x, s*(w - .14), 9.95), (x, s*(w + .05), 9.95), .20, seg=16)
        with zone('d110_fore'): coil(33.2, s*3.9, FORE, .46, .035, 5); coil(43.8, s*.9, FORE, .30, .028, 4); goose(30.0, s*6.4, FORE, .7); vent(29.3, s*5.0, FORE, .19, 1.0)
    # the remote gun on its platform: a round base, a cradle, one barrel, a sight; a splinter shield's low coaming
    lathe('haze', (33.2, 0, FORE), [(1.55, 0), (1.55, .55), (1.45, .60), (0, .60)], 40, False, False); lathe('haze2', (33.2, 0, FORE + .6), [(.62, 0), (.60, .22), (.45, .30), (.42, .70), (0, .70)], 28, False, False)
    for s in (-1, 1): cbox('haze2', (32.75, s*.42 - .09, 10.65), (33.65, s*.42 + .09, 11.75), .07); cbox('haze2', (32.70, s*.78 - .24, 11.0), (33.45, s*.78 + .24, 11.55), .05)
    cbox('haze2', (32.5, -.30, 11.10), (34.0, .30, 11.62), .08); tube('dark2', (33.9, 0, 11.38), (34.6, 0, 11.40), .10, .075, 16); tube('dark2', (34.6, 0, 11.40), (36.4, 0, 11.47), .046, seg=14); tube('dark2', (36.25, 0, 11.464), (36.62, 0, 11.478), .075, .068, 14)
    cbox('haze2', (33.0, -.98, 11.62), (33.45, -.62, 11.98), .05); tube('window', (33.45, -.88, 11.84), (33.462, -.88, 11.84), .075, seg=14); tube('window', (33.45, -.72, 11.76), (33.462, -.72, 11.76), .05, seg=12); BOX((31.7, -1.5, FORE), (34.7, 1.5, 11.9))
    with zone('d260_gunring'):
        for i in range(48): a, b = i*TAU/48, (i + .62)*TAU/48; quad('yellow', *[(33.2 + r*math.cos(t), r*math.sin(t), FORE + .004) for r, t in ((2.35, a), (2.5, a), (2.5, b), (2.35, b))])
    # the fore mast with the masthead light, floods, a bell; the jackstaff
    lathe('haze2', (30.1, 0, FORE), [(.24, 0), (.24, .3), (.17, .34), (.09, 7.2), (0, 7.24)], 18, False, False); BOX((29.9, -.2, FORE), (30.3, .2, 16.4)); tube('haze2', (30.1, -1.1, 15.2), (30.1, 1.1, 15.2), .05, seg=8); tube('navwhite', (30.28, 0, 16.0), (30.28, 0, 16.26), .10, seg=14); cbox('haze2', (30.05, -.14, 15.92), (30.42, .14, 15.99), .01)
    ladder(30.1, -.16, FORE + .3, 16.2, 0, False, 'haze2', .34)
    for s in (-1, 1): flood(30.0, s*.9, 15.05, 90, 50); LAMP((29.8, s*.9, 15.0), 26, 'warm', 1.5, 'deck', (-.72, 0, -.7), 62)
    tube('haze2', (46.0, 0, FORE), (46.3, 0, 13.2), .035, .02, 10)
def crane(x, turn, jib=17.0):
    """A stiff-boom deck crane: pedestal, slewing ring, house with the cab at its side, a tapered box jib, wire, block and hook."""
    lathe('haze', (x, 0, DECK), [(1.25, 0), (1.25, .10), (.92, .35), (.88, 3.5), (1.05, 3.72), (1.05, 3.9), (0, 3.9)], 36, False, False)
    for k in range(8): a = k*TAU/8; c, s = math.cos(a), math.sin(a); tri2('haze2', (x + .9*c, .9*s, DECK + .9), (x + 1.32*c, 1.32*s, DECK + .02), (x + .9*c, .9*s, DECK + .02))
    BOX((x - 1.0, -1.0, DECK), (x + 1.0, 1.0, 14)); tube('dark2', (x, 0, 10.9), (x, 0, 11.08), 1.02, seg=40)
    with at(x, 0, 0, turn):
        for k in range(28): a = k*TAU/28; tube('steel', (.96*math.cos(a), .96*math.sin(a), 11.08), (.96*math.cos(a), .96*math.sin(a), 11.13), .035, seg=6)
        cbox('haze', (-1.5, -1.02, 11.08), (1.05, 1.02, 11.35), .04)
        for s in (-1, 1):                                    # the two cheek plates that carry the jib and the head sheaves
            P = [(-1.45, 11.3), (1.0, 11.3), (1.0, 12.3), (-.1, 14.6), (-.75, 14.6), (-1.45, 12.6)]; y0, y1 = s*.92, s*.80
            for i in range(1, len(P) - 1):
                for y, w in ((y0, s), (y1, -s)): t = [(p[0], y, p[1]) for p in (P[0], P[i], P[i + 1])]; tri('haze', *(t if w < 0 else t[::-1]))
            for a, b in zip(P, P[1:] + P[:1]): q = [(a[0], y0, a[1]), (b[0], y0, b[1]), (b[0], y1, b[1]), (a[0], y1, a[1])]; quad2('haze2', *q)
        cbox('haze2', (-1.4, -.78, 11.4), (-.35, .78, 12.7), .05); tube('wire', (-.42, -.7, 14.35), (-.42, .7, 14.35), .16, seg=18)
        for y in (-.45, -.15, .15, .45): tube('dark2', (-.42, y - .03, 14.35), (-.42, y + .03, 14.35), .34, seg=24)
        with at(.35, -1.55, 11.2):                           # the cab: glass to the feet on the side of the work
            cbox('haze', (-.75, -.52, 0), (.75, .52, .35), .05); cbox('haze', (-.75, -.52, 1.75), (.78, .52, 1.95), .06)
            for a, b in ((-.72, -.49), (.72, -.49), (.72, .49), (-.72, .49)): beam('haze', (a, b, .3), (a, b, 1.8), .07, .07)
            cbox('window', (-.70, -.485, .33), (.715, .485, 1.77), .02); tube('light', (.7, -.4, 1.98), (.78, -.4, 1.98), .07, seg=12)
        h, e = Vector((.75, 0, 11.75)), Vector((jib, 0, 11.35))
        n = 5
        for i in range(n):                                    # the jib: a tapered box with flanges and stiffeners
            a, b = h.lerp(e, i/n), h.lerp(e, (i + 1)/n); wa, wb = lerp(1.0, .42, i/n), lerp(1.0, .42, (i + 1)/n); ha, hb = [lerp(.55, 1.0, min(1, t*4)) if t < .25 else lerp(1.0, .40, (t - .25)/.75) for t in (i/n, (i + 1)/n)]
            A = [a + Vector((0, y*wa/2, z*ha/2)) for y, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; C = [b + Vector((0, y*wb/2, z*hb/2)) for y, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            for k in range(4): quad('buff', A[(k + 1) % 4], A[k], C[k], C[(k + 1) % 4])
            for z in (-1, 1): beam('buff', a + Vector((0, 0, z*ha/2)), b + Vector((0, 0, z*hb/2)), wa + .08, .035, .003)
            for s in (-1, 1): beam('buff', b + Vector((0, s*wb/2, -hb/2)), b + Vector((0, s*wb/2, hb/2)), .05, .06, .003)
        for y in (-.16, .16): tube('dark2', e + Vector((.05, y - .03, 0)), e + Vector((.05, y + .03, 0)), .27, seg=24)
        words('black', 'SWL 25 t', (jib*.42, -.50, 11.72), (1, 0, 0), (0, 0, 1), .42)
        for y in (-.15, .15): tube('wire', (-.42, y, 14.68), e + Vector((-.1, y, .28)), .016, seg=5, caps=False)
        for y in (-.45, .45): tube('wire', (-.42, y, 14.68), h.lerp(e, .72) + Vector((0, y*.5, .32)), .02, seg=5, caps=False)
        hk = e + Vector((.18, 0, 0)); [tube('wire', hk + Vector((0, y, -.1)), (hk.x, y, 10.25), .014, seg=5, caps=False) for y in (-.1, .1)]
        cbox('yellow', (hk.x - .14, -.22, 9.72), (hk.x + .14, .22, 10.28), .05); [box('black', (hk.x - .145, -.2 + k*.15, 9.8), (hk.x + .145, -.13 + k*.15, 10.2)) for k in range(3)]
        path('dark2', [(hk.x, 0, 9.72), (hk.x, 0, 9.50)] + [(hk.x, .13*math.sin(t) - .0, 9.38 + .13*math.cos(t)) for t in (0, .8, 1.6, 2.4, 3.2, 4.0)], .035, 10)
        # the crutch the jib rests in
        c = jib*.80; cz = lerp(11.75, 11.35, .78) - .32
        for s in (-1, 1): beam('haze2', (c, s*.95, DECK), (c, s*.36, cz), .13, .13, .01)
        beam('haze2', (c, -.5, cz), (c, .5, cz), .16, .12, .01); beam('haze2', (c, -.7, 9.0), (c, .7, 9.0), .09, .09, .01); BOX((c - .15, -.95, DECK), (c + .15, .95, 9.0))
        with zone('d90_crane'): ladder(-1.55, 0, DECK + .1, 11.0, -90, False, 'haze2', .4); cbox('haze2', (-1.52, -.45, 11.5), (-1.4, .45, 12.5), .02); words('black', 'KEEP CLEAR', (-.2, -.935, 12.0), (1, 0, 0), (0, 0, 1), .17)
def iso(x, y, z, g='olive', turn=0, mark='', doors=True):
    """A twenty-foot steel box: corner castings, corrugated sides and roof, its doors with their bars."""
    with at(x, y, z, turn):
        L, w, h = 6.06, 2.44, 2.59
        for a in (-1, 1):
            for b in (-1, 1):
                cbox(g, (a*(L/2 - .09) - .09, b*(w/2 - .08) - .08, .1), (a*(L/2 - .09) + .09, b*(w/2 - .08) + .08, h - .1), .01)
                for c in (0, h - .13): cbox('dark2', (a*(L/2 - .085) - .09, b*(w/2 - .08) - .085, c), (a*(L/2 - .085) + .09, b*(w/2 - .08) + .085, c + .13), .012)
            for c, t in ((.05, .15), (h - .14, .12)): cbox(g, (-L/2 + .1, a*(w/2 - .05) - .05, c), (L/2 - .1, a*(w/2 - .05) + .05, c + t), .008)
        n = 20; p = (L - .36)/n
        for s in (-1, 1):
            def P(u, d, z_): return (-L/2 + .18 + u*p, s*(w/2 - .015 - d), z_)
            for i in range(n):
                R = [(i, 0), (i + .30, 0), (i + .5, .036), (i + .80, .036), (i + 1, 0)]
                for (a, d), (b, e) in zip(R, R[1:]): q = [P(a, d, .2), P(b, e, .2), P(b, e, h - .14), P(a, d, h - .14)]; quad(g, *(q if s < 0 else q[::-1]))
        for i in range(n):
            R = [(i, 0), (i + .30, 0), (i + .5, .02), (i + .80, .02), (i + 1, 0)]
            for (a, d), (b, e) in zip(R, R[1:]): x0, x1 = -L/2 + .18 + a*p, -L/2 + .18 + b*p; quad(g, (x0, -w/2 + .1, h - .02 - d), (x1, -w/2 + .1, h - .02 - e), (x1, w/2 - .1, h - .02 - e), (x0, w/2 - .1, h - .02 - d))
        box(g, (-L/2 + .02, -w/2 + .1, .1), (-L/2 + .08, w/2 - .1, h - .1)); box(g, (-L/2 + .1, -w/2 + .05, .12), (L/2 - .1, w/2 - .05, .16)); box(g, (L/2 - .10, -w/2 + .1, .12), (L/2 - .045, w/2 - .1, h - .12))
        for s in (-1, 1):
            for y0 in (.28, .82): tube('steel', (L/2 - .01, s*y0, .12), (L/2 - .01, s*y0, h - .12), .018, seg=8); beam('steel', (L/2 + .015, s*y0, 1.15), (L/2 + .015, s*(y0 - .32 if y0 > .5 else y0 + .3), 1.12), .02, .035)
            for z0 in (.4, 1.2, 2.0): box('dark2', (L/2 - .045, s*(w/2 - .16) - .06, z0), (L/2 - .02, s*(w/2 - .16) + .06, z0 + .11))
        box('dark2', (L/2 - .046, -.012, .14), (L/2 - .04, .012, h - .14))
        if mark:
            words('white', mark, (0, -w/2 - .002, 2.05), (1, 0, 0), (0, 0, 1), .26); words('white', mark, (0, w/2 + .002, 2.05), (-1, 0, 0), (0, 0, 1), .26); words('white', mark, (L/2 - .038, .6, 2.2), (0, 1, 0), (0, 0, 1), .15)
        BOX((-L/2, -w/2, 0), (L/2, w/2, h))
def lash(p, q):
    """A chain with its tensioner from a lug on the deck to the cargo."""
    p, q = Vector(p), Vector(q); d = q - p; tube('chain', p, q, .013, seg=5, caps=False); tube('yellow', p + d*.25, p + d*.45, .024, seg=6); tube('dark2', p - Vector((0, 0, .02)), p + Vector((0, 0, .03)), .07, seg=10)
def tyre(x, y, z, R=.58, w=.40):
    wheel('rubber', (x, y, z), R, w, 'y', 'olive', 24)
    for k in range(18):
        q = k*TAU/18; o = Vector((math.cos(q), 0, math.sin(q))); c = Vector((x, y, z)) + o*(R*.99)
        for s in (-1, 1): beam('rubber', c + Vector((0, s*w*.05, 0)), c + Vector((0, s*w*.47, 0)), .075, .05, 0)
def lorry(x, y, z, turn=0, cover=True, cargo=None):
    """A six-wheeled army lorry of nobody's make: a forward cab of flat plates, a drop-side bed, a canvas tilt on hoops."""
    with at(x, y, z, turn):
        for s in (-1, 1): beam('dark2', (-3.6, s*.42, .92), (3.3, s*.42, .92), .09, .22)
        for a in (2.35, -1.35, -2.65):
            tube('dark2', (a, -.85, .58), (a, .85, .58), .09, seg=12); ball('dark2', (a, 0, .58), .24, 14, 8)
            for s in (-1, 1): tyre(a, s*1.02, .58)
        P = [(1.30, .95), (3.62, .95), (3.70, 1.55), (3.36, 2.52), (3.22, 2.62), (1.30, 2.62)]      # the cab's outline from the side
        for i in range(len(P)):
            a, b = P[i], P[(i + 1) % len(P)]; quad('olive', (b[0], -1.20, b[1]), (a[0], -1.20, a[1]), (a[0], 1.20, a[1]), (b[0], 1.20, b[1]))
        for s in (-1, 1):
            for i in range(1, len(P) - 1): t = [(p[0], s*1.20, p[1]) for p in (P[0], P[i], P[i + 1])]; tri('olive', *(t if s < 0 else t[::-1]))
            q = [(2.05, 1.62), (3.28, 1.62), (3.02, 2.40), (2.05, 2.40)]; quad('window', *[(a, s*1.212, b) for a, b in (q if s < 0 else q[::-1])])
            beam('black', (2.0, s*1.22, 1.6), (3.32, s*1.22, 1.6), .03, .05); beam('black', (2.0, s*1.22, .98), (2.0, s*1.22, 2.45), .02, .03); beam('dark2', (2.12, s*1.23, 1.42), (2.34, s*1.23, 1.42), .03, .04)
            path('dark2', [(3.35, s*1.2, 2.3), (3.55, s*1.45, 2.3), (3.55, s*1.45, 1.8)], .016, 6); cbox('black', (3.52, s*1.36, 1.75), (3.58, s*1.56, 2.15), .02)
            tube('light0', (3.70, s*.86, 1.20), (3.745, s*.86, 1.20), .115, seg=18); loop('black', (3.74, s*.86, 1.2), .125, .018, 'x', 18, 6); cbox('amber', (3.69, s*1.08 - .05, 1.12), (3.73, s*1.08 + .05, 1.28), .01); path('dark2', [(3.70, s*1.05, 1.05), (3.84, s*1.05, 1.08), (3.84, s*.66, 1.32), (3.70, s*.66, 1.38)], .012, 5)
            q = [(1.32, .55), (1.32, .98), (3.1, .98), (3.1, .55)]; box('olive', (1.55, s*1.22 - .18*(s > 0), 1.10), (3.15, s*1.22 + .18*(s < 0), 1.18)); cbox('olive', (.25, s*1.02 - .22, .62), (1.1, s*1.02 + .22, 1.12), .06); tube('dark2', (.68, s*1.02, 1.12), (.68, s*1.02, 1.17), .06, seg=12)
            box('black', (3.0, s*1.05 - .16, .5), (3.03, s*1.05 + .16, 1.0)); box('black', (-3.42, s*1.02 - .2, .32), (-3.40, s*1.02 + .2, .95)); cbox('sigred', (-3.72, s*1.0 - .12, .95), (-3.68, s*1.0 + .12, 1.05), .01)
        quad('window', (3.655, -1.02, 1.68), (3.655, 1.02, 1.68), (3.405, 1.02, 2.40), (3.405, -1.02, 2.40)); beam('olive', (3.665, 0, 1.64), (3.40, 0, 2.43), .05, .03)
        for i in range(6): box('dark2', (3.672 - .004*i, -.62, 1.02 + i*.075), (3.70, .62, 1.055 + i*.075))
        cbox('dark2', (3.62, -1.22, .62), (3.88, 1.22, .88), .04); [path('dark2', [(3.88, s*.7, .75), (3.98, s*.7, .75), (3.98, s*.62, .75), (3.88, s*.62, .75)], .02, 6) for s in (-1, 1)]
        for s in (-.4, .4): beam('black', (3.52, s, 1.70), (3.45, s + .32, 1.98), .012, .02)
        cbox('olive', (-3.7, -1.22, 1.12), (1.12, 1.22, 1.26), .02)                         # the bed, its drop sides and hoops
        for s in (-1, 1):
            cbox('olive', (-3.7, s*1.22 - .03, 1.26), (1.12, s*1.22 + .03, 1.72), .01)
            for k in range(6): beam('olive', (-3.6 + k*.92, s*1.262, 1.15), (-3.6 + k*.92, s*1.262, 1.72), .05, .03, .004)
        cbox('olive', (-3.73, -1.2, 1.26), (-3.68, 1.2, 1.72), .01); cbox('olive', (1.07, -1.2, 1.26), (1.12, 1.2, 1.9), .01); tube('dark2', (1.22, -.8, 1.0), (1.22, -.8, 2.95), .07, seg=12); cbox('black', (1.14, .1, 1.0), (1.26, 1.05, 1.95), .03)
        if cover:
            prof = [(-1.25, 1.66), (-1.25, 2.2), (-1.23, 2.62), (-1.12, 2.86), (-.80, 3.00), (0, 3.06), (.80, 3.00), (1.12, 2.86), (1.23, 2.62), (1.25, 2.2), (1.25, 1.66)]; N = 21
            sheet('canvas', [[(1.10 - 4.8*i/(N - 1), (y_*(1 - .018*(1 - abs(math.cos(math.pi*i/4))))), z_ - (.035*(1 - abs(math.cos(math.pi*i/4))) if z_ > 2.7 else 0)) for y_, z_ in prof] for i in range(N)])
            for x_, d in ((1.10, 1), (-3.70, -1)):
                for i in range(1, len(prof) - 1): t = [(x_, *p) for p in (prof[0], prof[i], prof[i + 1])]; tri('canvas', *(t if d > 0 else t[::-1]))
            for i in range(0, 13):
                for s in (-1, 1): tube('rope', (1.0 - i*.38, s*1.262, 1.72), (1.0 - i*.38, s*1.268, 1.52), .007, seg=4, caps=False)
        elif cargo: cargo()
        words('white', '417-%02d' % (int(abs(x*7 + y*3)) % 90 + 10), (2.7, -1.225, 1.3), (1, 0, 0), (0, 0, 1), .15); words('white', '417-%02d' % (int(abs(x*7 + y*3)) % 90 + 10), (2.7, 1.225, 1.3), (-1, 0, 0), (0, 0, 1), .15)
        for a in (3.2, -3.3):
            for s in (-1, 1): lash((a + (.7 if a > 0 else -.7), s*1.45, .02), (a, s*.45, .9)); lash((a - (.5 if a > 0 else -.5), s*1.62, .02), (a, s*.45, .9))
        BOX((-3.75, -1.25, .3), (3.85, 1.25, 2.62)); BOX((-3.75, -1.2, 2.6), (1.1, 1.2, 3.0)) if cover else None
def jeep_(x, y, z, turn=0, soft=True):
    """The game's own jeep (assets/jeep), thinned for cargo, lashed down."""
    with at(x, y, z, turn):
        for g, tris in jeep_model():
            for t in tris: _tri(g, *[(p[0], p[1], p[2]) for p, n in t], [n for p, n in t])
        for a in (1.7, -1.7):
            for s in (-1, 1): lash((a*1.35, s*1.15, .02), (a, s*.4, .5))
        BOX((-2.0, -.85, .3), (2.0, .85, 1.3))
_jeep = []
def jeep_model():
    if _jeep: return _jeep
    name = {'j_paint': 'olive', 'j_paint_dark': 'olive', 'j_metal': 'dark2', 'j_dash': 'black', 'j_rubber': 'rubber', 'j_steel': 'dark2', 'j_light_lens': 'light0', 'j_light': 'light0', 'j_seat': 'canvas', 'j_tyre': 'rubber', 'j_rim': 'olive', 'j_light_red': 'sigred', 'j_glass': 'window'}
    def read(f):
        out = {}; g = None
        for line in open(ROOT/'assets/jeep'/f, encoding='utf8'):
            w = line.split()
            if not w: continue
            if w[0] == 'mesh': g = out.setdefault(w[1], [])
            elif g is not None and len(w) >= 6: g.append(tuple(map(float, w[:6])))
        return out
    body, wh = read('body.mesh'), read('wheel.mesh'); sets = [(body, Vector((0, 0, 0)), 1)]
    import json; J = json.load(open(ROOT/'assets/jeep/jeep.json', encoding='utf8'))
    for src, off, mir in sets + [(wh, Vector(o), m) for o, m in jeep_wheels(J)]:
        for g, v in src.items():
            if g not in name: continue
            me = bpy.data.meshes.new(g); idx = {}; F = []; V = []
            for i in range(0, len(v) - 2, 3):
                f = []
                for q in v[i:i + 3]:
                    k = tuple(round(c, 4) for c in q[:3])
                    if k not in idx: idx[k] = len(V); V.append(k)
                    f.append(idx[k])
                if len(set(f)) == 3: F.append(f)
            me.from_pydata(V, [], F); o = bpy.data.objects.new(g, me); bpy.context.collection.objects.link(o)
            m = o.modifiers.new('d', 'DECIMATE'); m.ratio = min(1.0, max(.22, 260/len(F))); dg = bpy.context.evaluated_depsgraph_get(); e = o.evaluated_get(dg).to_mesh(); e.calc_loop_triangles(); T = []
            for t in e.loop_triangles:
                P = [Vector(e.vertices[i].co) for i in t.vertices]; fn = t.normal; N = [Vector(e.vertices[i].normal) if Vector(e.vertices[i].normal).dot(fn) > .75 else Vector(fn) for i in t.vertices]
                # (the game's frame: x right, y up, z back -> the ship's: x forward, y to port, z up)
                c = lambda p, o_=Vector((0, 0, 0)): Vector((-(p.z + o_.z), -(p.x*mir + o_.x), p.y + o_.y)); T.append([(c(p, off), c(n)) for p, n in zip(P, N)] if mir > 0 else [(c(p, off), c(n)) for p, n in reversed(list(zip(P, N)))])
            _jeep.append((name[g], T)); bpy.data.objects.remove(o, do_unlink=True)
    lo = min(p.z for g, T in _jeep for t in T for p, n in t)
    for g, T in _jeep:
        for t in T:
            for p, n in t: p.z -= lo
    return _jeep
def jeep_wheels(J):
    return [(tuple(p), 1 if p[0] > 0 else -1) for p in J['wheels'].values()]
def crates(x, y, z, turn, n=(3, 2, 2), size=(1.15, .85, .72), net=True, seed=1):
    """Wooden cases with battens on pallets, a cargo net drawn over them and down to the deck."""
    r = random.Random(seed)
    with at(x, y, z, turn):
        L, w, h = n[0]*size[0], n[1]*size[1], n[2]*size[2]
        for i in range(n[0]):
            for j in range(n[1]):
                a, b = -L/2 + i*size[0], -w/2 + j*size[1]
                for q in range(3): box('timber', (a + .05, b + .06 + q*(size[1] - .22)/2, 0), (a + size[0] - .05, b + .16 + q*(size[1] - .22)/2, .12))
                for k in range(n[2] - (1 if r.random() < .22 and n[2] > 1 else 0)):
                    e = r.uniform(-.015, .015); c = .12 + k*size[2]; g = r.choice(('timber', 'timber', 'olive')); lo, hi = (a + .02 + e, b + .02, c), (a + size[0] - .02 + e, b + size[1] - .02, c + size[2] - .02); cbox(g, lo, hi, .008)
                    for s, y0 in ((-1, lo[1]), (1, hi[1])):
                        for x0 in (lo[0] + .07, hi[0] - .07): box(g, (x0 - .045, y0 - .016, lo[2]), (x0 + .045, y0 + .016, hi[2]))
                        for z0 in (lo[2] + .06, hi[2] - .06): box(g, (lo[0], y0 - .012, z0 - .04), (hi[0], y0 + .012, z0 + .04))
                    if r.random() < .7: words('black', r.choice(('417', 'SPARES', 'RATIONS', 'THIS WAY UP', 'TENTS', 'MEDICAL')), ((lo[0] + hi[0])/2, lo[1] - .018, (lo[2] + hi[2])/2), (1, 0, 0), (0, 0, 1), .13)
        BOX((-L/2, -w/2, 0), (L/2, w/2, h + .1))
        if net:
            H = h + .16; Q = [(-w/2 - .42, .02), (-w/2 - .10, H*.5), (-w/2 - .04, H), (0, H + .05), (w/2 + .04, H), (w/2 + .10, H*.5), (w/2 + .42, .02)]; m = int(L/.42) + 1
            def pt(u, k): i = min(5, int(k)); f = k - i; return Vector((-L/2 - .05 + (L + .1)*u, lerp(Q[i][0], Q[i + 1][0], f), lerp(Q[i][1], Q[i + 1][1], f)))
            with zone('d130_net'):
                for i in range(m + 1): path('net', [pt(i/m, k) for k in (0, 1, 2, 3, 4, 5, 6)], .011, 3)
                for k in range(1, 18): path('net', [pt(0, k/3), pt(1, k/3)], .010, 3)
def cargo_deck():
    # hatch: a raised folding cover between the cranes with its cleats
    cbox('haze', (-8.6, -6.0, DECK), (22.2, 6.0, DECK + .02), .004)
    for x in range(-8, 23, 3):
        for s in (-1, 1):
            with zone('d120_cleats'): cbox('haze2', (x - .10, s*6.0 - .06, DECK), (x + .10, s*6.0 + .06, DECK + .12), .02)
    for i, y in enumerate((-4.5, -1.75, 1.75, 4.5)):
        iso(17.4, y, DECK + .02, ('olive', 'olive', 'sand', 'olive')[i], (0, 180, 0, 180)[i], '417 %03d' % (208 + 37*i))
    iso(17.4, -4.5, DECK + 2.61, 'olive2', 180, '417 611'); iso(17.4, 4.5, DECK + 2.61, 'olive', 0, '417 094')
    iso(-5.2, -4.5, DECK + .02, 'olive', 180, '417 330'); iso(-5.2, 4.5, DECK + .02, 'whitebox', 0, 'MEDICAL 417'); box('red', (-5.55, 5.722, 7.75), (-4.85, 5.728, 7.98)); box('red', (-5.315, 5.722, 7.515), (-5.085, 5.728, 8.215))
    lorry(9.4, -4.3, DECK + .02, 0); lorry(9.2, 4.3, DECK + .02, 180); lorry(1.2, 4.3, DECK + .02, 180, False, lambda: crates(-1.3, 0, 1.26, 0, (3, 2, 1), (1.4, 1.05, .8), True, 9))
    jeep_(2.6, -4.6, DECK + .02, 0); jeep_(-.2+.0, -1.9, DECK + .02, 0) ; jeep_(-5.2, -1.6, DECK + .02, 0)
    crates(9.6, 0, DECK + .02, 0, (4, 2, 2), seed=3); crates(4.9, .1, DECK + .02, 90, (2, 2, 2), seed=4); crates(-5.2, 1.6, DECK + .02, 0, (4, 1, 2), seed=5)
    with zone('d160_deckmarks'):
        for s in (-1, 1):
            for x in range(-14, 24, 2): box('yellow', (x, s*6.55 - .05, DECK + .001), (x + 1.3, s*6.55 + .05, DECK + .004))
    with zone('d100_deckgear'):
        for x in range(-7, 23, 3):
            for y in (-5.9, -3.1, 3.1, 5.9): tube('dark2', (x + .5, y, DECK + .02), (x + .5, y, DECK + .035), .10, seg=12); beam('steel', (x + .42, y, DECK + .04), (x + .58, y, DECK + .04), .02, .02, .002)
        for s in (-1, 1):
            for d in (0, .14, .28): tube(('red', 'haze2', 'haze2')[int(d*7.2)], (-14, s*(7.05 - d), DECK + .16), (26, s*(7.05 - d), DECK + .16), .05, seg=8, caps=False)
            for x in range(-13, 26, 3): cbox('haze2', (x - .04, s*6.92 - .28, DECK), (x + .04, s*6.92 + .22, DECK + .10), .01)
            for x in (-10, 3, 16): goose(x, s*7.35, DECK, .75, .06, 90*s); tube('red', (x + 1, s*7.05, DECK + .1), (x + 1, s*7.05, DECK + .85), .05, seg=10); loop('red', (x + 1, s*7.05, DECK + .92), .10, .013, 'z', 14, 5)
            for x in (-9, 9): coil(x, s*7.55 - s*.1, DECK, .30, .024, 4)
    for s in (-1, 1):
        for x in (-15.0, 23.0): bitts(x, s*7.15, DECK)
        for x in (-14.2, 26.7): vent(x, s*5.6, DECK, .26, 1.4)
def flight_deck():
    """The clear deck aft: a landing circle for loads by helicopter, nets round it, tie-downs, the capstans, the ensign staff."""
    c = (-41.2, 0); z = DECK + .004
    with zone('d600_flight'):
        for r0, r1, n, g in ((3.9, 4.15, 72, 'yellow'), (1.6, 1.75, 40, 'white')):
            for i in range(n): a, b = i*TAU/n, (i + 1)*TAU/n; quad(g, *[(c[0] + r*math.cos(t), r*math.sin(t), z) for r, t in ((r0, a), (r1, a), (r1, b), (r0, b))])
        for y0 in (-1.02, .82): box('white', (c[0] - 1.1, y0, DECK), (c[0] + 1.1, y0 + .2, z + .001))
        box('white', (c[0] - .1, -.9, DECK), (c[0] + .1, .9, z + .001)); box('white', (-46.6, -.07, DECK), (-45.5, .07, z)); box('white', (-36.9, -.07, DECK), (-35.8, .07, z))
        for s in (-1, 1): box('white', (-47.2, s*5.6 - .06, DECK), (-35.0, s*5.6 + .06, z))
        words('white', 'WINCH ONLY', (-45.95, 0, z + .001), (0, -1, 0), (1, 0, 0), .55)
    with zone('d90_flight'):
        for i in range(4):
            for j in range(-2, 3): tube('dark2', (-46 + i*3.2, j*2.0, DECK), (-46 + i*3.2, j*2.0, DECK + .006), .11, seg=14); beam('steel', (-46.09 + i*3.2, j*2.0, DECK + .01), (-45.91 + i*3.2, j*2.0, DECK + .01), .02, .015, .002)
        for s in (-1, 1): coil(-46.7, s*4.6, DECK, .42, .034, 5); goose(-36, s*7.1, DECK, .7)
    for s in (-1, 1):
        for x in (-46.4, -40.6): bitts(x, s*6.7, DECK)
        with at(-44.0, s*6.55, DECK): lathe('haze2', (0, 0, 0), [(.42, 0), (.42, .12), (.24, .18), (.20, .55), (.30, .78), (.30, .86), (0, .88)], 24, False, False); BOX((-.4, -.4, 0), (.4, .4, .9))
        flood(-35.0, s*4.6, 12.1, -90, 48); LAMP((-35.3, s*4.6, 12.0), 24, 'warm', 1.2, 'deck', (-.6, 0, -.8), 65)
    tube('haze2', (-47.6, 0, DECK), (-48.3, 0, 11.4), .045, .028, 12); tube('navwhite', (-47.7, 0, 9.0), (-47.9, 0, 9.0), .09, seg=12)
    sheet('ensign', [[(-48.05 - .14*k/6 - .22*j - .06*math.sin(j*.9), .16*math.sin(j*1.1 + k*.35)*(j/8), 11.2 - .22*k - .05*j*j/8) for j in range(9)] for k in range(6)])

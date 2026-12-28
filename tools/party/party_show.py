# UNDERTOW'S LIGHT SHOW: the lamps one sees and what the black light makes glow. The game moves nothing here; it only lights the groups
# `strobeN` (a strobe's face), `uvt` (black light tubes) and `uva` .. `uvc` (fluorescent cord, tape and paint) - levels/city/code/party_centre.cpp.
def club_show():
    F = LOW; UV = ('uva', 'uvb', 'uvc')
    # strobes: long bars under the trusses, a frame with a reflector's cells behind the glass
    for i, (x, y) in enumerate(((-.3, 30.2), (8.3, 30.2), (-.3, 37.0), (8.3, 37.0))):
        z = CH - 1.02
        with zone('c'):
            W.r('dark', x - .52, y - .13, z, x + .52, y + .13, z + .16, .02, 3)
            for s in (-1, 1): W.r('steel_k', x + s * .54 - .012, y - .03, z + .04, x + s * .54 + .012, y + .03, CH - .73, .004); W.cyl('steel_k', (x + s * .52, y, z + .08), (x + s * .575, y, z + .08), .03, 14)
            for k in range(11): W.r('chrome', x - .5 + k * .1 - .003, y - .11, z - .018, x - .5 + k * .1 + .003, y + .11, z, .001)
            for k in (-1, 0, 1): W.r('chrome', x - .5, y + k * .105 - .003, z - .018, x + .5, y + k * .105 + .003, z, .001)
        with zone('d'): W.r('strobe%d' % i, x - .495, y - .105, z - .008, x + .495, y + .105, z + .001, .001)
        W.rig('strobe', x, y, z - .06)
    # black light: tubes in battens at the ceiling, round the floor and over the booths
    for x, y, a in ((-4.0, 19.9, 0), (4.0, 19.9, 0), (12.0, 19.9, 0), (17.3, 28.0, 1), (17.3, 40.6, 1), (-2.0, 33.6, 1), (10.0, 33.6, 1), (4.0, 43.7, 0)):
        f = Fr(x, y, CH - .56, a * math.pi / 2)
        with zone('c'):
            f.r('dark', -.72, -.07, 0, .72, .07, .07, .012); [f.cyl('steel_k', (s * .6, 0, .07), (s * .6, 0, .56), .008, 8) for s in (-1, 1)]; [f.r('dark', s * .69 - .02, -.03, -.075, s * .69 + .02, .03, 0, .006) for s in (-1, 1)]
        with zone('d'): f.cyl('uvt', (-.67, 0, -.045), (.67, 0, -.045), .019, 14)
        W.rig('tube', x, y, CH - .7)
    # lasers: four boxes behind the DJ, looking over the heads at the far wall
    for x, z in ((-3.4, CH - 1.0), (11.4, CH - 1.0), (1.0, CH - .78), (7.0, CH - .78)):
        y = 46.6
        with zone('c'):
            W.r('dark', x - .16, y - .2, z - .09, x + .16, y + .2, z + .09, .014, 3); W.r('chrome', x - .055, y - .206, z - .035, x + .055, y - .198, z + .035, .002); W.r('led_g', x + .09, y - .203, z + .04, x + .105, y - .199, z + .055, .001)
            for k in range(9): W.r('steel_k', x - .162, y - .12 + k * .03, z - .06, x + .162, y - .108 + k * .03, z + .06, .002)
            for s in (-1, 1): W.r('steel_k', x + s * .185 - .008, y - .025, z - .02, x + s * .185 + .008, y + .025, CH, .003)
        W.rig('laser', x, y - .22, z, (4.0 - x) * .06, -.05, 1.0)
    # two fog machines at the lip of the stage
    for x, s in ((-.1, 1), (8.1, -1)):
        f = Fr(x, 44.62, F + .55)
        with zone('c'):
            f.r('dark', -.17, -.25, .03, .17, .25, .25, .02, 3); f.tube('steel_k', [(-.15, 0, .24), (-.15, 0, .36), (.15, 0, .36), (.15, 0, .24)], .012, 8); f.cyl('chrome', (0, -.25, .15), (0, -.31, .15), .035, 18); f.cyl('dark', (0, -.312, .15), (0, -.30, .15), .022, 14)
            [f.r('steel_k', -.172, -.16 + k * .04, .07, .172, -.145 + k * .04, .2, .002) for k in range(9)]; f.r('btn_r', .08, .245, .18, .11, .255, .21, .002); f.tube('dark', [(-.1, .25, .1), (-.1, .4, .02), (-.3 * s, .8, .012), (-.2 * s, 1.6, .012)], .009, 6)
        W.rig('fog', x, 44.28, F + .70, .16 * s, .02, 1.0)
    # ---- what glows: cords stretched under the ceiling in twisted planes, tape on the columns and round the floor, a sun on the east wall
    with zone('d'):
        def cords(a0, a1, b0, b1, n, c):
            for i in range(n):
                t = i / (n - 1); a = [a0[k] + (a1[k] - a0[k]) * t for k in range(3)]; b = [b0[k] + (b1[k] - b0[k]) * t for k in range(3)]; W.tube(UV[(c + (i * 3) // n) % 3], [a, b], .0045, 6)
        T, D = CH - .12, CH - 1.25
        cords((-9.6, 18.4, D), (-9.6, 27.4, T), (-.2, 18.4, T), (-9.4, 18.4, D), 34, 0); cords((17.8, 18.4, D), (17.8, 27.4, T), (8.2, 18.4, T), (17.6, 18.4, D), 34, 1)
        cords((17.8, 49.0, D), (17.8, 40.6, T), (12.8, 49.0, T), (17.6, 49.0, D), 24, 2); cords((-9.6, 49.0, D), (-9.6, 42.6, T), (-4.8, 49.0, T), (-9.4, 49.0, D), 24, 1)
        cords((-2.2, 30.4, T), (-2.2, 36.8, T - .5), (.6, 36.8, T - .5), (.6, 30.4, T), 26, 2); cords((10.2, 30.4, T), (10.2, 36.8, T - .5), (7.4, 36.8, T - .5), (7.4, 30.4, T), 26, 0)
        for j, (x, y) in enumerate(((-2.6, 27.0), (-2.6, 40.2), (10.6, 27.0), (10.6, 40.2))):
            for q in range(3): W.tube(UV[(j + q) % 3], [(x + .368 * math.cos(q * TAU / 3 + t * .16), y + .368 * math.sin(q * TAU / 3 + t * .16), F + 1.25 + t * .052) for t in range(21)] if 1 else [], .011, 6); W.tube(UV[(j + q) % 3], [(x + .368 * math.cos(q * TAU / 3 - t * .16), y + .368 * math.sin(q * TAU / 3 - t * .16), F + 3.2 + t * .05) for t in range(21)], .011, 6)
        x0, y0, x1, y1 = DF[0] - .30, DF[2] - .30, DF[1] + .30, DF[3] + .30
        for k in range(26):
            u = x0 + (x1 - x0) * k / 26; v = y0 + (y1 - y0) * k / 26; c = UV[k % 3]
            for y in (y0, y1): W.r(c, u, y - .025, F + .001, u + .24, y + .025, F + .004, .001)
            for x in (x0, x1): W.r(c, x - .025, v, F + .001, x + .025, v + .24, F + .004, .001)
        def ring_yz(c, y, z, R, r=.012, a0=0.0, a1=TAU, n=72): W.tube(c, [(17.965, y + R * math.cos(a0 + (a1 - a0) * i / n), z + R * math.sin(a0 + (a1 - a0) * i / n)) for i in range(n + 1)], r, 6)
        y, z = 29.0, F + 2.35
        for i, R in enumerate((.22, .40, .58, .78, 1.0, 1.24)): ring_yz(UV[i % 3], y, z, R, .012 if i % 2 else .02)
        for i in range(36): a = TAU * i / 36; R = 1.62 + .22 * (i % 2) + .16 * (i % 3 == 0); W.tube(UV[i % 3], [(17.965, y + 1.32 * math.cos(a), z + 1.32 * math.sin(a)), (17.965, y + R * math.cos(a), z + R * math.sin(a))], .012, 6)
        for i in range(9):                                       # waves running on past the passage
            W.tube(UV[i % 3], [(17.965, 36.15 + 1.9 * t / 30, F + 1.0 + i * .30 + .13 * math.sin(t * .55 + i * .6)) for t in range(31)], .012, 6)

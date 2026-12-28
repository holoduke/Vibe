# The DJ's desk and what makes the club's hall rich (2026-12-22). The gear stands where src/engine/party_dj.h says (his feet 0.68 behind the
# desk's middle, the gear's middle 0.62 ahead of them, its top 1.15 over the stage): change both together. What moves - platters, knobs, faders,
# the level meters - is in the dynamic model (moving_dj), each built on its own pivot.
DJ_Y, DJ_BACK, DJ_TOP = .68, .62, 1.15
DECK_X, OUTER_X = .415, .825            # the turntables' and the media players' middles to each side of the mixer
def dj_p(x, y, z): return (-x, DJ_Y + z, y)                  # (his frame: x right, y up, z behind -> the desk's)
def _screen(q, g, x0, x1, y0, z0, y1, z1, frame=.012):
    """A tilted display: its lower edge at y0, z0 (nearer the DJ, +y), the upper at y1, z1; seen from +y."""
    q.quad('dark', (x1 + frame, y0 + .004, z0 - frame), (x0 - frame, y0 + .004, z0 - frame), (x0 - frame, y1 + .004, z1 + frame), (x1 + frame, y1 + .004, z1 + frame), both=True)
    q.quad(g, (x1, y0 + .007, z0), (x0, y0 + .007, z0), (x0, y1 + .007, z1), (x1, y1 + .007, z1))
RECORD_R, ARM = .150, (.150, -.150)      # (a record's rim; the tone arm's pivot from the platter's middle, x to the crowd's right, y ahead)
def _turntable(f, x, k):
    """A direct-drive turntable: a heavy plinth on four feet, the strobed rim, the arm with its weight and head, a pitch slider. The platter
    and its record turn: moving_dj. Seen from the DJ (+y) the arm is at his right."""
    T = 1.05; q = f.sub(x, DJ_Y - DJ_BACK, T); top = DJ_TOP - T - .022
    q.r('steel_k', -.225, -.190, .016, .225, .185, top - .020, .014, 4); q.r('steel', -.222, -.187, top - .022, .222, .182, top, .010, 4)
    q.r('dark', -.2262, -.1912, .044, .2262, .1862, .050, .001, 1)
    for sx in (-.185, .185):
        for sy in (-.150, .145): q.lathe('dark', [(.026, 0), (.030, .006), (.030, .014), (.022, .020)], sx, sy, 0, 20); q.lathe('chrome', [(.031, .007), (.0315, .010), (.031, .013)], sx, sy, 0, 20)
    px, py = .040, -.005                                            # the platter's middle in the plinth
    q.lathe('hole', [(.170, top + .0005), (.172, top + .0012), (.160, top + .0012), (0, top + .0012)], px, py, 0, 64); q.lathe('chrome', [(.1725, top), (.1735, top + .0022), (.1705, top + .0022)], px, py, 0, 64)
    # the arm at his right: base, gimbal, S-shaped tube, counterweight, head with its finger lift, the needle on the record, rest and lift lever
    bx, by = -.178, -.118
    q.lathe('steel_k', [(.036, top), (.036, top + .006), (.030, top + .009), (.030, top + .020), (.022, top + .023), (0, top + .023)], bx, by, 0, 32); q.lathe('chrome', [(.0362, top + .001), (.037, top + .004), (.0355, top + .007)], bx, by, 0, 32)
    for i in range(28): a = TAU * i / 28; q.r('white', bx + .0325 * math.cos(a) - .0006, by + .0325 * math.sin(a) - .0006, top + .0068, bx + .0325 * math.cos(a) + .0006, by + .0325 * math.sin(a) + .0006, top + .0084, .0002, 1)
    z = top + .052; q.r('chrome', bx - .013, by - .010, top + .022, bx - .009, by + .010, z + .010, .002); q.r('chrome', bx + .009, by - .010, top + .022, bx + .013, by + .010, z + .010, .002); q.cyl('steel', (bx - .012, by, z), (bx + .012, by, z), .004, 12)
    path = [(bx + .004, by - .030, z), (bx, by, z), (bx + .012, by + .060, z), (bx + .030, by + .105, z - .001), (bx + .062, by + .140, z - .004), (bx + .095, by + .160, z - .008), (bx + .118, by + .175, z - .0115)]
    q.tube('chrome', M_spline(path), .0042, 12); q.cyl('steel_k', (bx + .005, by - .034, z), (bx + .010, by - .068, z), .0155, 24); q.cyl('chrome', (bx + .006, by - .040, z), (bx + .0065, by - .044, z), .0165, 24)
    hx, hy = path[-1][0], path[-1][1]; h = q.sub(hx, hy, z - .0115, -.75); h.r('dark', -.008, -.004, -.004, .008, .036, .004, .002); h.r(('neon_a', 'neon_p')[k % 2], -.0065, .010, -.013, .0065, .034, -.004, .0015); h.cyl('chrome', (0, .027, -.013), (0, .030, -.019), .0008, 6, .0002); h.tube('chrome', [(.008, .026, .001), (.016, .028, .003), (.022, .031, .009)], .0012, 6)
    q.tube('steel_k', [(bx - .026, by + .070, top), (bx - .026, by + .070, top + .042), (bx + .010, by + .070, top + .046)], .003, 8); q.tube('chrome', [(bx + .030, by + .020, top + .018), (bx + .044, by + .030, top + .024)], .0022, 8)
    # the pitch slider in its bay, start and stop, speeds, the strobe's lamp, the record light on its post
    sx = -.192; q.r('dark', sx - .016, .012, top - .001, sx + .016, .168, top + .0015, .001, 1); q.r('hole', sx - .0025, .022, top + .001, sx + .0025, .158, top + .0022, .0004, 1); y = .090 + (.012, -.016)[k % 2]
    q.r('steel', sx - .011, y - .007, top + .003, sx + .011, y + .007, top + .013, .002); q.r('white', sx - .0112, y - .0007, top + .0128, sx + .0112, y + .0007, top + .0134, .0002, 1)
    for i in range(17): L = .006 if i % 4 == 0 else .0035; q.r('white', sx + .0135 - L, .026 + i * .008 - .0004, top + .0014, sx + .0135, .026 + i * .008 + .0004, top + .0019, .0001, 1)
    q.r('neon_g', sx + .010, .0895, top + .0014, sx + .0135, .0925, top + .0026, .0005, 1)
    q.r('chrome', .172, .122, top - .001, .212, .162, top + .0055, .003, 3); q.r('steel', .1745, .1245, top + .005, .2095, .1595, top + .0072, .002)
    for i in range(2): q.r('steel_k', .110 + i * .026, .146, top - .001, .130 + i * .026, .158, top + .0035, .0015); q.r('btn_r', .118 + i * .026, .1405, top, .122 + i * .026, .1435, top + .002, .0006, 1)
    q.lathe('steel_k', [(.014, top), (.014, top + .017), (.0125, top + .020), (0, top + .020)], .196, .095, 0, 24); q.r('neon_r', .180, .088, top + .010, .1835, .102, top + .016, .0008, 1)
    q.tube('steel', [(.196, -.150, top), (.196, -.150, top + .045)], .003, 8); q.tube('chrome', [(.196, -.150, top + .045), (.180, -.120, top + .062), (.150, -.090, top + .060)], .0022, 8); q.lathe('lamp_v', [(.0045, -.002), (0, -.004)], .150, -.090, top + .060, 12)
def M_spline(p, n=6):
    """Points of a curve through p (Catmull-Rom)."""
    out = []
    for i in range(len(p) - 1):
        a, b, c, d = p[max(i - 1, 0)], p[i], p[i + 1], p[min(i + 2, len(p) - 1)]
        for k in range(n): t = k / n; out.append(tuple(.5 * (2 * b[e] + (c[e] - a[e]) * t + (2 * a[e] - 5 * b[e] + 4 * c[e] - d[e]) * t * t + (3 * b[e] - a[e] - 3 * c[e] + d[e]) * t ** 3) for e in range(3)))
    return out + [p[-1]]
def _deck(f, x, k):
    """A media player beyond each turntable: a jog wheel, a display, pads."""
    T = 1.05; q = f.sub(x, DJ_Y - DJ_BACK, T); top = DJ_TOP - T
    q.r('steel_k', -.165, -.215, .012, .165, .205, top - .012, .012, 3); q.r('dark', -.162, -.212, top - .014, .162, .202, top - .004, .006)
    for sx in (-.13, .13):
        for sy in (-.18, .17): q.lathe('dark', [(.016, 0), (.018, .012)], sx, sy, 0, 14)
    # the platter's bed: two rings and a line of light (the platter itself turns: the dynamic model)
    q.lathe('chrome', [(.114, top - .006), (.118, top + .001), (.111, top + .003), (.108, top - .004)], 0, -.02, 0, 56); q.ring(('neon_a', 'neon_b', 'neon_p', 'neon_v')[k], 0, -.02, top + .001, .120, .0016, 64, 6)
    # the display on its raised back, the waveform on it
    q.r('dark', -.13, -.213, top - .01, .13, -.150, top + .035, .006); q.quad('screen_g', (.118, -.148, top + .004), (-.118, -.148, top + .004), (-.118, -.208, top + .040), (.118, -.208, top + .040))
    rng = random.Random(40 + k)
    for i in range(46):
        h = .003 + .011 * abs(math.sin(i * .9 + k)) * (.4 + .6 * rng.random()); x_ = .108 - i * .0048; y_, z_ = -.177, top + .0222; q.r('neon_a' if i % 4 == 0 else 'neon_b', x_ - .0014, y_ - h, z_ + h * .6 - .0002, x_ + .0014, y_ + h, z_ - h * .6 + .0016, .0003, 1)
    # play and cue, lit rings; the row of pads; the tempo slider and its scale; small buttons and a browse knob
    for y_, g in ((.185, 'led_g'), (.140, 'neon_a')): q.lathe('chrome', [(.017, top - .004), (.017, top + .003), (.014, top + .005), (0, top + .005)], .135, y_ - .01, 0, 24); q.ring(g, .135, y_ - .01, top + .003, .0185, .0014, 28, 6)
    for i in range(8): q.r(('neon_p', 'neon_b', 'led_g', 'neon_a', 'neon_v', 'btn_r', 'btn_y', 'neon_b')[(i + k) % 8], .098 - i * .024, .168, top - .004, .098 - i * .024 - .018, .184, top + .002, .002)
    q.r('hole', -.147, .010, top - .004, -.141, .150, top - .003, .0005); q.r('chrome', -.153, .072, top - .003, -.135, .086, top + .009, .002)
    for i in range(9): q.r('white', -.131, .015 + i * .016, top - .004, -.125, .0157 + i * .016, top - .0032, .0002, 1)
    for i in range(5): q.r('btn_y' if i == 2 else 'white', .150, .070 - i * .030, top - .004, .134, .080 - i * .030, top + .0015, .002)
    q.lathe('dark', [(.012, top - .004), (.012, top + .012), (.010, top + .014), (0, top + .014)], -.137, -.115, 0, 20)
def _mixer(f):
    T = 1.05; q = f.sub(0, DJ_Y - DJ_BACK, T); top = DJ_TOP - T
    q.r('steel_k', -.170, -.225, .012, .170, .210, top - .010, .012, 3); q.r('dark', -.166, -.221, top - .012, .166, .206, top - .003, .006)
    for c in range(4):
        x = .105 - .07 * c
        q.r('hole', x - .003, .048, top - .004, x + .003, .132, top - .0025, .0005)
        for i in range(8): q.r('white', x + .010, .052 + i * .0105, top - .004, x + .016, .0526 + i * .0105, top - .0024, .0002, 1)
        for r_ in range(3): q.ring('white', x, -.115 + .055 * r_, top - .003, .0155, .0006, 24, 4)
        q.r(('neon_a', 'neon_b', 'neon_p', 'led_g')[c], x - .009, .030, top - .004, x + .009, .038, top + .001, .0015)
        q.r('chrome', x - .010, -.175, top - .004, x + .010, -.160, top + .003, .002); q.lathe('chrome', [(.008, top - .003), (.007, top + .010), (0, top + .011)], x, -.192, 0, 16)
    q.r('hole', -.055, .1655, top - .004, .055, .1705, top - .0025, .0005)
    for s in (-1, 1): q.lathe('chrome', [(.011, top - .003), (.010, top + .012), (0, top + .013)], s * .148, -.06, 0, 18); q.lathe('chrome', [(.011, top - .003), (.010, top + .012), (0, top + .013)], s * .148, .02, 0, 18); q.r('neon_v', s * .148 - .009, .09, top - .004, s * .148 + .009, .10, top + .001, .0015)
    text(q, 'white', 'UNDERTOW', .016, 0, .19, top - .002)
def dj_booth(F):
    """The desk on the stage: gear, screens, cables, his monitors, the things one puts down while playing."""
    f = Fr(4.0, 45.9, F + .55)
    f.r('dark', -1.8, -.42, 0, 1.8, .42, 1.0, .03); f.r('walnut', -1.92, -.50, 1.0, 1.92, .47, 1.05, .014, 3); f.r('bronze', -1.93, -.512, 1.012, 1.93, -.498, 1.038, .004); f.solid(-1.85, -.45, 0, 1.85, .45, 1.05)
    for k in range(9): f.r(('neon_v', 'neon_p', 'neon_b')[k % 3], -1.7 + k * .4, -.428, .12, -1.7 + k * .4 + .22, -.42, .9, .004)
    for k in range(10): f.r('bronze', -1.76 + k * .4 - .008, -.436, .06, -1.76 + k * .4 + .008, -.418, .96, .003)
    f.r('neon_v', -1.80, -.47, .985, 1.80, -.455, .993, .002)
    for k, x in enumerate((DECK_X, -DECK_X)): _turntable(f, x, k)
    for k, x in enumerate((OUTER_X, -OUTER_X)): _deck(f, x, k + 2)
    _mixer(f)
    # behind the gear a rail with two screens and a lamp on a bent neck; a computer on its stand
    f.tube('steel_k', [(-1.0, -.30, 1.05), (-1.0, -.32, 1.30), (1.0, -.32, 1.30), (1.0, -.30, 1.05)], .012, 10)
    for x, g in ((.36, 'screen_g'), (-.36, 'screen_g')): _screen(f, g, x - .15, x + .15, -.30, 1.225, -.335, 1.395)
    for s, x0 in ((1, .36), (-1, -.36)):
        for i in range(30): h = .004 + .040 * abs(math.sin(i * .55 + s)) * (.35 + .65 * abs(math.sin(i * 2.3))); x = x0 - .135 + i * .0093; Y = lambda z: -.291 - .035 * (z - 1.225) / .17; f.quad('neon_p' if i % 5 == 0 else 'neon_b', (x + .003, Y(1.31 - h), 1.31 - h), (x - .003, Y(1.31 - h), 1.31 - h), (x - .003, Y(1.31 + h), 1.31 + h), (x + .003, Y(1.31 + h), 1.31 + h))
    f.tube('dark', [(0, -.32, 1.30), (0, -.33, 1.46), (0, -.26, 1.58), (0, -.16, 1.60)], .007, 8); f.lathe('steel_k', [(.0, 1.605), (.018, 1.60), (.030, 1.575), (.028, 1.572)], 0, -.145, 0, 20); f.lathe('lamp_v', [(.026, 1.574), (0, 1.572)], 0, -.145, 0, 18)
    c = f.sub(-1.30, -.02, 1.05, .35); [c.tube('steel', [(s * .13, .10, 0), (s * .13, -.08, .16), (s * .13, .06, .165)], .007, 8) for s in (-1, 1)]; c.r('steel', -.17, -.10, .165, .17, .13, .180, .006); c.r('dark', -.15, -.02, .180, .15, .08, .182, .001); _screen(c, 'screen_g', -.155, .155, -.105, .19, -.155, .39, .008)
    for i in range(5): z0, z1 = .222 + .032 * i, .236 + .032 * i; Y = lambda z: -.097 - .05 * (z - .19) / .20; c.quad(('neon_b', 'neon_p', 'white')[i % 3], (.14 - .03 * (i % 2), Y(z0), z0), (-.10 + .02 * i, Y(z0), z0), (-.10 + .02 * i, Y(z1), z1), (.14 - .03 * (i % 2), Y(z1), z1))
    # effects box, a stack of record sleeves, a bottle, a glass, a towel, the headphones' hook
    e = f.sub(1.16, .14, 1.05); e.r('dark', -.12, -.14, 0, .12, .14, .055, .008); [e.lathe('chrome', [(.013, .055), (.011, .072), (0, .073)], -.075 + .05 * i, -.08, 0, 16) for i in range(4)]; [e.r(('neon_p', 'neon_b', 'neon_a', 'led_g')[(i + j) % 4], -.095 + .05 * i, -.02 + .045 * j, .054, -.055 + .05 * i, .015 + .045 * j, .060, .004) for i in range(4) for j in range(3)]
    for i, g in enumerate(('dark', 'velvet', 'white', 'rug', 'dark')): f.sub(1.52, .06, 1.05 + i * .006, .06 * (i - 2)).r(g, -.155, -.155, 0, .155, .155, .005, .001, 1)
    stamp(f, t_bottle(SPIRITS[4]), 1.44, -.28, 1.05); stamp(f, t_tumbler(1), 1.62, -.26, 1.05); f.r('white', -1.72, .16, 1.05, -1.52, .40, 1.075, .012, 3)
    # cables: from every box down behind the desk, a loom along the stage
    for i, x in enumerate((.825, .415, .06, -.06, -.415, -.825, 1.16, -1.30)): f.tube('dark', [(x, -.17, 1.09), (x + .01, -.36, 1.075), (x * .97, -.53, 1.02), (x * .9, -.54, .5), (x * .8, -.50, .02), (x * .8 + .3, -.62, .012)], .006, 6)
    # his own monitors on poles, turned to him
    for s in (-1, 1):
        q = f.sub(s * 1.95, .35, 0, math.pi - s * .75); q.lathe('steel_k', [(.20, 0), (.20, .015), (.03, .03), (.022, .05), (.022, 1.35), (.0, 1.35)], seg=28); speaker(q, 0, 0, 1.35, .62, .38); q.ring('neon_v', 0, -.318, 1.60, .125, .004, 40, 6)
    f.who('dj', 0, DJ_Y, 0, 0, (0, -.1, 1.15))
def vip_deck(F):
    """BEHIND THE DJ (2026-12-23, the owner: "put VIP people behind the DJ"): two sofas before the wall of light, low tables with champagne on ice,
    a brass rail with a rope to each side; six on the sofas, five standing with a glass. (Cast lines with a group number from 40 on are guests of
    the house: engine/party_centre.h there, levels/city/code/party_centre.cpp gives them evening clothes.)"""
    z = F + .55; W.r('carpet_r', -.9, 47.35, z, 8.9, 48.95, z + .012, .004)
    for s, x in enumerate((1.15, 6.85)):
        q = Fr(x, 48.50, z); stamp(q, t_sofa('velvet', 2.5)); q.solid(-1.25, -.42, 0, 1.25, .46, .78); q.r('neon_a', -1.2, -.425, .05, 1.2, -.415, .062, .002)
        t = Fr(x, 47.62, z); t.r('marble', -.60, -.24, .38, .60, .24, .41, .008, 3); t.r('bronze', -.61, -.25, .372, .61, .25, .384, .004); [t.r('bronze', a - .012, b - .012, 0, a + .012, b + .012, .375, .003) for a in (-.55, .55) for b in (-.19, .19)]; t.solid(-.60, -.24, 0, .60, .24, .41)
        stamp(t, t_bucket(2), -.12, 0, .41); stamp(t, t_bottle(SPIRITS[7 + 9 * s]), .14, .05, .41, .3); stamp(t, t_bottle(SPIRITS[2 + 9 * s]), .27, -.02, .41, -.2); stamp(t, t_candle(), .44, .10, .41); [stamp(t, (t_cocktail(i % 4) if i % 2 else t_wine(True)), -.48 + .235 * i, (-.16, .15)[i % 2], .41) for i in range(5)]; stamp(t, t_fruit(), .46, -.10, .41)
        for i, (dx, a) in enumerate(((-.82, .25), (0.02, -.15), (.80, -.35))): q.who('dine' if i != 1 else 'sit', dx, -.14, .46, a, (dx * .4, -1.6, 1.0), 40 + s)
    for x0, x1 in ((-.95, .15), (7.85, 8.95)):
        for x in (x0, x1): W.lathe('bronze', [(.15, 0), (.15, .015), (.03, .045), (.020, .1), (.020, .90), (.036, .93), (.028, .97), (0, .98)], x, 47.15, z, 22)
        W.tube('rope_r', [(x0 + (x1 - x0) * i / 12, 47.15, z + .90 - .20 * math.sin(math.pi * i / 12)) for i in range(13)], .020, 10)
    # standing: two at each side of him with a glass, looking over the floor and at each other, one beside the far sofa
    for i, (x, y, a, ax) in enumerate(((1.75, 46.75, .35, .6), (1.05, 46.45, -.5, -.5), (6.35, 46.80, -.45, -.6), (7.05, 46.45, .4, .5), (4.05, 48.30, .1, .3))): Fr(x, y, z, a).who('sway', 0, 0, 0, 0, (ax, -.9, 1.5), 42 + i // 2)
def moving_dj():
    with zone('d'):
        # the media players' wheel (built on its own pivot, as everything here)
        W.lathe('dj_plate', [(0, .006), (.030, .006), (.034, .010), (.098, .010), (.104, .007), (.106, .001), (.106, -.004)][::-1], seg=64)
        for i in range(24): a = TAU * i / 24; W.lathe('dj_dot', [(.0062, .0095), (.005, .0115), (0, .0115)], .088 * math.cos(a), .088 * math.sin(a), 0, 10)
        W.r('dj_mark', -.003, .036, .0098, .003, .080, .0112, .0004, 1); W.lathe('dj_mark', [(.024, .0055), (.024, .0068), (0, .0068)], 0, 0, 0, 28)
        # the turntable's platter (its rim with four rows of strobe dots), the slip mat, the record: bands of groove, the gaps between the tracks, a label
        z = -.022; W.lathe('dj_rim', [(.166, z + .003), (.168, z + .006), (.168, z + .016), (.165, z + .018), (.152, z + .018)], seg=96)
        for r_ in range(3):
            for i in range(60): a = TAU * (i + .5 * (r_ % 2)) / 60; c, d = math.cos(a), math.sin(a); W.quad('dj_dots', *[(.1684 * math.cos(a + u) , .1684 * math.sin(a + u), z + .0068 + .0032 * r_ + v) for u, v in ((-.018, 0), (.018, 0), (.018, .0018), (-.018, .0018))])
        W.lathe('dj_mat', [(.1530, z + .018), (.1530, z + .0195), (.150, z + .0195)], seg=80)
        prof = [(RECORD_R, z + .0195), (RECORD_R + .0006, z + .0206), (RECORD_R - .001, z + .0216)]; r = RECORD_R - .004
        for band in (.021, .017, .023, .015): prof += [(r, z + .0212), (r - band, z + .0212)]; r -= band + .0026
        W.lathe('dj_vinyl', prof + [(.0515, z + .0212)], seg=96)
        W.lathe('dj_label', [(.0515, z + .0214), (.0510, z + .0218), (.0036, z + .0218)], seg=64); W.lathe('dj_spin', [(.0034, z + .018), (.0034, z + .030), (0, z + .031)], seg=16)
        for i, (r0, r1, a0, a1) in enumerate(((.030, .044, .2, 2.2), (.034, .040, 3.4, 5.2))):
            for n in range(12): b0, b1 = a0 + (a1 - a0) * n / 12, a0 + (a1 - a0) * (n + 1) / 12; W.quad('dj_ink', *[(R_ * math.cos(b), R_ * math.sin(b), z + .0221) for R_, b in ((r0, b0), (r1, b0), (r1, b1), (r0, b1))])
        W.r('dj_ink', -.022, .010, z + .0216, .022, .016, z + .0222, .0002, 1); W.r('dj_sticker', .096, -.006, z + .0211, .126, .006, z + .0219, .0002, 1)      # (a strip of tape: how he sees where the beat is)
        W.lathe('dj_knob', [(.0125, 0), (.0118, .004), (.0095, .0055), (.0088, .021), (.0075, .0225), (0, .0225)], seg=20); W.r('dj_knobm', -.0009, .003, .0215, .0009, .0092, .0232, .0002, 1)
        W.r('dj_fader', -.008, -.0065, .001, .008, .0065, .016, .002); W.r('dj_faderm', -.0082, -.0009, .0155, .0082, .0009, .0166, .0002, 1)
        for c in range(4):
            x, y = 4.0 + .105 - .07 * c - .020, 45.9 + DJ_Y - DJ_BACK
            for i in range(10): W.r('dj_vu%d' % (c * 10 + i), x - .003, y + .046 - .0135 * i, LOW + .55 + DJ_TOP - .004, x + .003, y + .046 - .0135 * i - .010, LOW + .55 + DJ_TOP - .001, .0004, 1)


# ---- the hall's own richness
def _slats(fr, x0, x1, z0, z1, g='walnut', step=.055):
    """Upright battens on dark felt, a line of light behind the lower edge."""
    fr.r('curtain', x0, -.02, z0, x1, 0, z1, .003); n = int((x1 - x0) / step)
    for i in range(n): x = x0 + (i + .5) * (x1 - x0) / n; fr.r(g, x - .016, -.062, z0, x + .016, -.018, z1, .003, 1)
    fr.r('bronze', x0 - .015, -.07, z1, x1 + .015, 0, z1 + .025, .004); fr.r('neon_v', x0, -.05, z0 - .028, x1, -.035, z0 - .018, .002)
def _wedges(fr, x0, x1, z0, z1, s=.30):
    """Sound panels: pyramids of felt, two sizes, in a bronze frame."""
    nx, nz = max(1, round((x1 - x0) / s)), max(1, round((z1 - z0) / s)); dx, dz = (x1 - x0) / nx, (z1 - z0) / nz; m = M.Mesh()
    for i in range(nx):
        for j in range(nz):
            a, b, c, d = (x0 + i * dx, 0, z0 + j * dz), (x0 + (i + 1) * dx, 0, z0 + j * dz), (x0 + (i + 1) * dx, 0, z0 + (j + 1) * dz), (x0 + i * dx, 0, z0 + (j + 1) * dz); k = (i + j) % 2; p = (x0 + (i + .35 + .3 * k) * dx, -.10 - .05 * k, z0 + (j + .65 - .3 * k) * dz)
            for u, v in ((a, b), (b, c), (c, d), (d, a)): m.tri(u, v, p)
    fr.add('rug_k', m); [fr.r('bronze', *q, .003) for q in ((x0 - .02, -.03, z0 - .02, x1 + .02, 0, z0), (x0 - .02, -.03, z1, x1 + .02, 0, z1 + .02), (x0 - .02, -.03, z0, x0, 0, z1), (x1, -.03, z0, x1 + .02, 0, z1))]
def _table_high(x, y, k):
    """A standing table with its drinks: what a group stands round."""
    f = Fr(x, y, LOW, k * .7); f.lathe('bronze', [(.23, 0), (.23, .014), (.05, .04), (.028, .10), (.028, 1.04), (.10, 1.06)], seg=32); f.lathe('marble', [(0, 1.06), (.29, 1.06), (.30, 1.072), (.30, 1.086), (.29, 1.095), (0, 1.095)], seg=44); f.solid(-.22, -.22, 0, .22, .22, 1.09)
    f.lathe('bronze', [(.302, 1.068), (.306, 1.078), (.302, 1.090)], seg=44); f.ball('globe_v', .0, .02, 1.15, .048, seg=18, rings=12)
    for i in range(3 + k % 2): a = 1.1 + i * TAU / (3 + k % 2); stamp(f, (t_wine(i % 2 == 0), t_tumbler(i), t_beer())[(i + k) % 3], .20 * math.cos(a), .20 * math.sin(a), 1.095)
def _sub_stack(x, y, z):
    f = Fr(x, y, z)
    for j in range(2):
        for i in range(2):
            a, c = -.62 + i * .63, j * .66; f.r('dark', a, -.40, c, a + .61, .30, c + .64, .02, 3); f.r('mesh_k', a + .035, -.412, c + .035, a + .575, -.398, c + .605, .006); f.lathe
            f.ring('steel_k', a + .305, -.414, c + .32, .235, .012, 44, 8, 'xz'); f.ring('neon_v' if (i + j) % 2 else 'neon_b', a + .305, -.416, c + .32, .252, .0035, 48, 6, 'xz')
            for px, pz in ((.05, .05), (.56, .05), (.05, .59), (.56, .59)): f.ball('chrome', a + px, -.414, c + pz, .007, seg=8, rings=5)
    f.solid(-.62, -.40, 0, .62, .30, 1.30)
def _light_bar(x, y, z, L, a=0.0):
    f = Fr(x, y, z, a); f.r('dark', -L / 2, -.05, 0, L / 2, .05, .10, .01); [f.lathe(('neon_p', 'neon_b', 'neon_a')[i % 3], [(.030, -.004), (0, -.007)], -L / 2 + .1 + i * (L - .2) / 9, 0, 0, 14) for i in range(10)]
def club_rich(F):
    # walls: battens and sound panels between the pictures; a rail to lean on with a shelf for glasses
    n = Fr(0, CY1 - .01, F); _slats(n, -9.9, -5.0, .22, 3.9); _slats(n, 12.7, 17.6, .22, 3.9)
    s = Fr(0, CY0 + .01, F, math.pi)
    for x0, x1 in ((-17.6, -13.9), (6.2, 9.8)): _wedges(s, x0, x1, 2.65, 4.05)
    e = Fr(CX1 - .02, 0, F, -math.pi / 2)
    for y0, y1 in ((19.0, 20.6), (27.4, 30.9), (36.2, 37.5), (44.4, 47.6)): _slats(e, -y1, -y0, .22, 3.6)
    for y0, y1 in ((28.0, 31.2),):          # (the way in from the lobby is at y 32.2 - 35.8)
        q = Fr(CX1 - .30, (y0 + y1) / 2, F, -math.pi / 2); w = (y1 - y0) / 2; q.r('walnut', -w, -.14, 1.06, w, .22, 1.10, .012, 3); q.r('neon_a', -w, -.10, 1.05, w, -.09, 1.058, .002); q.tube('bronze', [(-w, -.12, .22), (w, -.12, .22)], .018, 10)
        [q.tube('bronze', [(x, .22, .75), (x, .02, .98), (x, -.08, 1.06)], .012, 8) for x in (-w + .2, 0, w - .2)]; [stamp(q, t_tumbler(i), -w + .5 + .8 * i, .06, 1.10) for i in range(3)]; q.solid(-w, -.14, 0, w, .22, 1.10)
    # by the stage: stacks of bass, a floor monitor each side, a kick rail, hazard edge, the lamp bars at the wall's top
    for x in (-2.35, 10.35): _sub_stack(x, 43.75, F)
    for x in (.6, 7.4): q = Fr(x, 44.75, F + .55, math.pi); m = M.Mesh(); [m.quad(*v) for v in (((-.28, -.18, 0), (.28, -.18, 0), (.28, -.02, .30), (-.28, -.02, .30)), ((.28, .20, 0), (-.28, .20, 0), (-.28, .20, .30), (.28, .20, .30)), ((-.28, -.02, .30), (.28, -.02, .30), (.28, .20, .30), (-.28, .20, .30)))]; m.tri((-.28, .20, 0), (-.28, -.18, 0), (-.28, .20, .30)); m.tri((-.28, -.18, 0), (-.28, -.02, .30), (-.28, .20, .30)); m.tri((.28, -.18, 0), (.28, .20, 0), (.28, .20, .30)); m.tri((.28, -.18, 0), (.28, .20, .30), (.28, -.02, .30)); q.add('mesh_k', m)
    W.r('bronze', -3.02, 44.17, F + .535, 11.02, 44.22, F + .556, .005)
    for i in range(35): W.r('steel_k', -2.8 + i * .4, 44.188, F + .14, -2.8 + i * .4 + .30, 44.2, F + .48, .006)
    for x in (-4.0, -1.0, 9.0, 12.0): _light_bar(x, CY1 - .5, CH - .30, 1.6)
    # ceiling: rows of felt baffles over the sitting corners, pipes with their heads, the ways out
    for x0, x1, y0, y1 in ((-9.4, -6.2, 19.0, 23.8), (11.2, 17.4, 19.0, 23.8), (11.2, 17.4, 38.0, 42.2)):
        k = int((y1 - y0) / .42)
        for i in range(k): y = y0 + i * .42; W.r('rug_k', x0, y, CH - .46, x1, y + .05, CH - .10, .012); W.cyl('steel_k', (x0 + .3, y + .025, CH - .10), (x0 + .3, y + .025, CH), .003, 4); W.cyl('steel_k', (x1 - .3, y + .025, CH - .10), (x1 - .3, y + .025, CH), .003, 4)
    for x in (-4.2, 12.5): W.cyl('copper', (x, CY0 + .1, CH - .18), (x, CY1 - .1, CH - .18), .022, 10); [W.lathe('chrome', [(.018, 0), (.010, -.03), (.022, -.045), (0, -.048)][::-1], x, 20.0 + i * 3.4, CH - .20, 12) for i in range(9)]
    for x, y, a in ((17.94, 34.0, -math.pi / 2),): q = Fr(x, y, F + 3.15, a); q.r('dark', -.32, -.06, 0, .32, 0, .20, .01); q.r('neon_g', -.29, -.066, .03, .29, -.058, .17, .004); text(q, 'dark', 'EXIT', .12, 0, -.068, .055, .002)
    # people stand together: tables to stand at, and groups round them and beside the floor (looking at each other)
    for k, (x, y, n, R, a0) in enumerate(((12.9, 30.2, 3, .66, .4), (13.2, 35.6, 4, .70, .9), (-4.5, 26.0, 2, .62, 1.9), (6.6, 25.4, 4, .68, .2), (1.2, 24.9, 3, .64, 2.0))):
        _table_high(x, y, k)
        for i in range(n): a = a0 + TAU * i / n + .25 * math.sin(i * 2.7 + k); px, py = x + R * math.cos(a), y + R * math.sin(a); Fr(px, py, F, math.atan2(x - px, -(y - py)) + .25 * math.sin(i * 5.1 + k)).who('sway', 0, 0, 0, 0, (0, -R, 1.5), k)
    for k, (x, y, n, R, a0) in enumerate(((-4.4, 38.6, 3, .55, .5), (13.2, 40.6, 2, .45, 1.2))):
        for i in range(n): a = a0 + TAU * i / n; px, py = x + R * math.cos(a), y + R * math.sin(a); Fr(px, py, F, math.atan2(x - px, -(y - py))).who('sway', 0, 0, 0, 0, (0, -R, 1.5), 10 + k)

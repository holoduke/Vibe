# The film's planned moves, read by moves.py: name -> (the car's track) -> film(..). Frames count from the run's first.
def river_race(t):
    # One take, no cut: down into the valley, low over the station river, up over Northbank's last corner, down the start straight into the
    # field, locked behind the red car, round it through the first corners, and away over the Basin. R + 149: he is 50 m from the grid.
    R = int(t.f[np.argmax(t.raw[:, 0] > 714)]) - 149      # (the field has just got away)
    river = River(course(), [(R - 575, 5905, 0, 62, 260, -8, 74), (R - 470, 6060, 0, 34, 230, -2, 76), (R - 385, 6240, 0, 6.5, 170, 3, 84), (R - 300, 6460, 5, 4.6, 150, 3.5, 88),
                              (R - 215, 6700, -5, 4.4, 140, 4, 88), (R - 130, 6950, 5, 5.0, 130, 5, 88), (R - 40, 7200, 0, 7.5, 120, 9, 86), (R + 40, 7400, 0, 14, 110, 14, 82)])
    up = Fly([(R - 130, -330, 40, -3966, 40, 0, 86), (R - 40, -75, 46, -3900, 44, 6, 84), (R + 30, 0, 70, -3775, 46, 2, 80), (R + 95, 85, 82, -3668, 50, -3, 78), (R + 160, 205, 77, -3608, 60, -3, 74),
              (R + 235, 370, 68, -3600, 70, -2, 72), (R + 330, 590, 63.6, -3600, 70, 0, 70), (R + 420, 780, 62, -3600, 70, 0, 70)])
    fall_in = Orbit(t, [(R + 150, 0, 330, 14, 0, 1.0, 10, 72, 0), (R + 250, 0, 175, 8, 0, .9, 8, 70, 0), (R + 330, 2, 60, 4.2, 0, .8, 6, 68, 0), (R + 395, 4, 13, 2.0, 0, .8, 6, 70, 0), (R + 440, 3, 5.6, 1.25, 0, .85, 7, 76, 0),
                        (R + 640, 2, 5.0, 1.05, 0, .85, 7, 78, 0), (R + 715, -14, 5.3, .9, 0, .7, 3, 74, 0), (R + 770, -48, 5.0, .8, 0, .6, .9, 70, -1), (R + 840, -98, 4.5, .75, .2, .55, .1, 66, -2), (R + 930, -148, 6.2, .95, .4, .6, -.5, 58, 0), (R + 1010, -152, 6.6, 1.1, .5, .6, -1, 56, 0),
                        (R + 1130, -85, 5.0, 1.5, .4, .6, .5, 64, 2), (R + 1230, -8, 5.6, 1.5, 0, .8, 5, 74, 0), (R + 1400, 0, 5.2, 1.1, 0, .8, 7, 76, 0)])
    away = Orbit(t, [(R + 1360, 0, 5.2, 1.1, 0, .8, 7, 76, 0), (R + 1450, -10, 13, 7, 0, .5, 6, 72, 0), (R + 1560, -30, 34, 24, 0, 0, 4, 66, 0), (R + 1700, -62, 62, 46, 0, 0, 0, 58, 0)], soft=24)
    by = Watch(t, [(R + 1560, 968, 97, -3722, 0, 0, 0, 58, 0), (R + 1690, 902, 90, -3738, 0, 0, 0, 56, 0), (R + 1810, 838, 66, -3796, 0, .3, 0, 58, 0), (R + 1900, 813, 49.5, -3847, 0, .6, 0, 62, 0),
                    (R + 1960, 810.8, 45.0, -3861, 0, .7, 0, 64, 0), (R + 2050, 810.4, 44.85, -3867, 0, .7, 0, 60, 0), (R + 2190, 808, 51, -3873, 0, .5, 0, 48, 0)], late=8)
    return film(t, R - 570, 2700, [(river, None), (up, (R - 125, R + 20)), (fall_in, (R + 160, R + 330)), (away, (R + 1370, R + 1440)), (by, (R + 1490, R + 1660))], shake=.6)

# The sea cliffs: the wall faces east, so all of it in the morning. Each a flight of its own, in one run (nothing is drawn between them).
CLIFF = 700
def cliffs(t):
    f = CLIFF
    low = World([(f, 1748, 24.2, -1400, 1668, 34, -1560, 82, 0), (f + 70, 1726, 23.6, -1500, 1660, 38, -1660, 84, 0), (f + 140, 1708, 24.0, -1600, 1652, 42, -1760, 86, 0), (f + 210, 1700, 26.5, -1700, 1640, 50, -1850, 86, 0),
                 (f + 280, 1702, 37, -1790, 1622, 62, -1930, 84, 0), (f + 350, 1700, 60, -1868, 1604, 70, -1985, 80, 0), (f + 420, 1678, 88, -1930, 1570, 66, -2060, 76, 0), (f + 490, 1636, 106, -1985, 1500, 58, -2160, 74, 0)])
    return film(t, f, 480, [(low, None)], shake=.4, lean=.4)
def raven(t):
    """Round the lookout that sticks out of the wall."""
    f = CLIFF; c = np.array([1608, 71, -1977]); k = []
    for i, (deg, r, up, fov) in enumerate([(50, 100, -32, 58), (32, 76, -15, 60), (15, 55, 0, 62), (0, 42, 6, 64), (-17, 39, 12, 64), (-36, 46, 23, 62)]):
        a = math.radians(deg); k.append((f + 72 * i, c[0] + r * math.cos(a), c[1] + up, c[2] - r * math.sin(a), *c, fov, 0))
    return film(t, f, 360, [(World(k), None)], shake=.3, lean=.3)
def cliffs_raven(t):
    """In one: low over the sea along the wall, up past the lookout that sticks out of it, round behind it, and the sea is there again."""
    f = CLIFF; c = (1608, 71, -1977)
    return film(t, f, 780, [(World([(f, 1748, 24.2, -1400, 1668, 34, -1560, 82, 0), (f + 70, 1726, 23.6, -1500, 1660, 38, -1660, 84, 0), (f + 140, 1708, 24.0, -1600, 1652, 42, -1760, 86, 0), (f + 210, 1701, 26.0, -1700, 1638, 50, -1850, 86, 0),
        (f + 280, 1700, 34, -1785, 1622, 60, -1922, 82, 0), (f + 350, 1692, 49, -1858, 1612, 69, -1965, 76, 0), (f + 430, 1676, 65, -1922, *c, 70, 0), (f + 510, 1662, 77, -1974, *c, 66, 0), (f + 590, 1644, 90, -2016, *c, 64, 0),
        (f + 680, 1612, 103, -2038, 1610, 70, -1978, 62, 0), (f + 780, 1572, 112, -2030, 1614, 66, -1972, 62, 0)]), None)], shake=.4, lean=.4)
def surf(t):
    """Straight down on the breakers, turning."""
    f = CLIFF; k = []
    for i in range(6): x, y, z = 1675 + i * .6, 92 - i * 7, -1880 - i * 17; k.append((f + 60 * i, x, y, z, x - 1.5, 20.9, z - 6.0, 62, -28 + 13 * i))
    return film(t, f, 300, [(World(k), None)], shake=.2)

# The mountain road and its tunnel. P: the car is under the portal. (To its right there are 2.4 m to the tunnel's wall, to its left 5.6; an eye in the wall is out in the daylight.)
def tunnel_dive(t):
    """From over the valley down behind the car, with it into the dark, and there once round it, close along its wheels."""
    P = int(t.f[np.argmax(t.raw[:, 0] < -11312)])
    k = [(P - 530, 122, 112, 64, 0, 0, 6, 58, 0), (P - 420, 100, 84, 46, 0, 0, 6, 60, 0), (P - 310, 68, 52, 26, 0, 0, 6, 64, 0), (P - 215, 32, 26, 10, 0, .4, 7, 68, 0), (P - 130, 8, 11, 3.0, 0, .8, 8, 72, 0), (P - 60, 0, 6.4, 1.3, 0, .9, 9, 76, 0),
         (P + 60, 0, 5.6, 1.1, 0, .9, 9, 78, 0), (P + 120, -14, 5.3, 1.0, 0, .75, 5, 76, 0), (P + 200, -80, 4.6, .8, 0, .55, .6, 74, 3), (P + 290, -152, 5.4, .75, 0, .6, 0, 66, 2), (P + 370, -186, 5.4, .7, 0, .6, 0, 66, -1),
         (P + 418, -234, 3.2, .62, 0, .55, .2, 80, -4), (P + 446, -270, 2.5, .6, 0, .55, .4, 86, -5), (P + 474, -308, 3.2, .7, 0, .6, 1.2, 84, -3), (P + 530, -354, 5.4, 1.0, 0, .8, 6, 78, 0), (P + 620, -360, 6.0, 1.2, 0, .9, 9, 76, 0)]
    return film(t, P - 500, 1110, [(Orbit(t, k, turn=10, wall=2.0), None)], shake=.5)
def tunnel_out(t):
    """Before the car, towards the light; outside it goes past, and the camera is up over the valley."""
    P = int(t.f[np.argmax(t.raw[:, 0] < -12781)])
    k = [(P - 210, -176, 5.6, .62, 0, .6, 0, 62, 0), (P - 60, -172, 6.0, .7, 0, .6, 0, 66, 0), (P + 30, -160, 7.0, 1.2, 0, .6, 0, 70, 0), (P + 80, -112, 7.6, 2.6, 0, .6, 1, 74, 3), (P + 130, -48, 11, 7, 0, .4, 5, 74, 2), (P + 200, -14, 24, 16, 0, 2, 22, 72, 0), (P + 290, 4, 46, 29, 0, 8, 62, 68, 0), (P + 380, 12, 62, 38, 0, 14, 110, 66, 0)]
    return film(t.upto(P + 245), P - 180, 430, [(Orbit(t, k, turn=14), None)], shake=.4)

def tunnel_through(t):
    """One take: with the car into the dark, once round it, then over its roof and down the tube as if shot out of it, into the light and up over the valley."""
    c = [[float(v) for v in l.split()] for l in open('tools/video/tunnel.route')]; a = np.array(c); s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(a[:, [0, 2]], axis=0).T))])
    into, out = s[np.argmax(a[:, 0] < -11221)], s[np.argmax(a[:, 0] < -12662)]      # (metres along the route to its two mouths)
    P = int(t.f[np.argmax(t.raw[:, 0] < -11221)])
    k = [(P - 330, 118, 60, 30, 0, 0, 6, 62, 0), (P - 215, 40, 26, 10, 0, .4, 7, 68, 0), (P - 130, 8, 11, 3.0, 0, .8, 8, 72, 0), (P - 60, 0, 6.4, 1.3, 0, .9, 9, 76, 0),
         (P + 60, 0, 5.6, 1.1, 0, .9, 9, 78, 0), (P + 120, -14, 5.3, 1.0, 0, .75, 5, 76, 0), (P + 200, -80, 4.6, .8, 0, .55, .6, 74, 3), (P + 290, -152, 5.4, .75, 0, .6, 0, 66, 2), (P + 370, -186, 5.4, .7, 0, .6, 0, 66, -1),
         (P + 418, -234, 3.2, .62, 0, .55, .2, 80, -4), (P + 446, -270, 2.5, .6, 0, .55, .4, 86, -5), (P + 474, -308, 3.2, .7, 0, .6, 1.2, 84, -3), (P + 530, -354, 5.4, 1.0, 0, .8, 6, 78, 0), (P + 700, -360, 6.0, 1.2, 0, .9, 9, 76, 0)]
    # over the roof and away: from the car's speed to twenty times that, and off again in the open
    b = P + 545; g = np.arange(0, 420); at = into + np.interp(b, t.f, np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(t.raw, axis=0), axis=1))])) - np.interp(P, t.f, np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(t.raw, axis=0), axis=1))]))
    v = 26 + 30 * smooth(g / 50) + 560 * smooth((g - 30) / 95); m = at - 6 + np.cumsum(v) / FPS; over = int(np.argmax(m > out - 60))
    v = v - (v - 150) * smooth((g - over) / 80); m = at - 6 + np.cumsum(v) / FPS
    up = 1.2 + .95 * smooth((g - 4) / 40) + np.interp(m - out, [0, 40, 110, 220, 380, 560], [0, 1.5, 16, 58, 120, 175]); keys = [(b + i, m[i], np.interp(i, [0, 40], [0, -1.6]), up[i], np.interp(m[i] - out, [-400, 0, 200, 500], [120, 70, 90, 140]), np.interp(m[i] - out, [-60, 60, 260, 520], [up[i], up[i] + 1, up[i] - 18, up[i] - 60]), np.interp(i, [0, 60, 130], [76, 84, 96]) if m[i] < out else 92 - 14 * float(smooth((m[i] - out) / 350))) for i in range(0, 420, 5)]
    n = int(b + np.argmax(m > out + 430)) - (P - 330)
    return film(t, P - 330, n, [(Orbit(t, k, turn=10, wall=2.0), None), (River(c, keys, cut=26.0, soft=4), (b + 4, b + 34))], shake=.5)

cut = lambda f: (f - .9, f - .1)      # (no going over: the next frame is the next rig's)
def coast_road(t):
    """Down from over the hill, the sea behind the car, to its nose; from straight above, turning; from the verge as it comes past."""
    a = Orbit(t, [(540, 60, 112, 60, 0, 0, 10, 58, 0), (640, 78, 82, 50, 0, 0, 8, 58, 0), (730, 96, 44, 27, 0, 0, 4, 60, 0), (810, 122, 18, 5.5, 0, .4, 1, 66, 0), (880, 154, 7.6, 1.2, 0, .6, .2, 66, 0), (960, 188, 6.0, .8, 0, .6, 0, 62, 0), (1010, 210, 6.4, .85, 0, .6, 0, 62, 0)], turn=20)
    b = Orbit(t, [(1000, -8, 5, 27, 0, 0, 3, 58, -40), (1160, -8, 5, 40, 0, 0, 5, 58, 28)], turn=20)
    c = Watch(t, [(1150, 1605.9, 66.75, 160, 0, .6, 0, 40, 0), (1330, 1605.9, 66.75, 160.6, 0, .6, 0, 66, 0)], late=3)
    return film(t, 560, 810, [(a, None), (b, cut(1010)), (c, cut(1160))], shake=.4)
def night_road(t):
    """Low before its lamps, round its flank to the tail lights, and it goes."""
    a = Orbit(t, [(740, -168, 7.5, .55, 0, .5, 0, 52, 0), (850, -140, 5.4, .5, 0, .5, 0, 60, 0), (930, -84, 4.4, .7, 0, .5, .3, 70, 2), (1000, -24, 5.4, 1.0, 0, .6, 3, 70, 0), (1070, -4, 9, 2.4, 0, .6, 6, 62, 0), (1150, 0, 24, 9, 0, 0, 10, 56, 0)])
    return film(t, 750, 390, [(a, None)], shake=.5)
JP = 725
def jet_mountain(t):
    """Beside its nose with the volcano behind, over its back, and in behind the engines."""
    k = [(JP - 10, -150, 34, -5, 0, 0, 0, 52, 0), (JP + 80, -118, 25, 0, 0, 0, 1, 58, 5), (JP + 160, -72, 20, 6.5, 0, 0, 3, 64, 12), (JP + 230, -24, 21, 6.5, 0, 0, 10, 70, 8), (JP + 300, -2, 27, 4.5, 0, 0, 20, 72, 0)]
    return film(t, JP, 270, [(Orbit(t, k, turn=10), None)], shake=.6)

MOVES = {'riverRace': river_race, 'cliffs': cliffs, 'cliffsRaven': cliffs_raven, 'tunThrough': tunnel_through, 'raven': raven, 'surf': surf, 'tunDive': tunnel_dive, 'tunOut2': tunnel_out, 'coastRoad': coast_road, 'nightRoad': night_road, 'jetVolcano': jet_mountain}

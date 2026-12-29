# The film's planned moves, read by moves.py: name -> (the car's track) -> film(..). Frames count from the run's first.
def river_race(t):
    # One take, no cut: down into the valley, low over the station river, up over Northbank's last corner, down the start straight into the
    # field, locked behind the red car, round it through the first corners, and away over the Basin. R + 149: he is 50 m from the grid.
    R = int(t.f[np.argmax(t.raw[:, 0] > 714)]) - 149      # (the field has just got away)
    river = River(course(), [(R - 575, 5905, 0, 62, 260, -8, 74), (R - 470, 6060, 0, 34, 230, -2, 76), (R - 385, 6240, 0, 6.5, 170, 3, 84), (R - 300, 6460, 5, 4.6, 150, 3.5, 88),
                              (R - 215, 6700, -5, 4.4, 140, 4, 88), (R - 130, 6950, 5, 5.0, 130, 5, 88), (R - 40, 7200, 0, 7.5, 120, 9, 86), (R + 40, 7400, 0, 14, 110, 14, 82)])
    up = Fly([(R - 130, -330, 40, -3966, 40, 0, 86), (R - 40, -75, 46, -3900, 44, 6, 84), (R + 30, 0, 70, -3775, 46, 2, 80), (R + 95, 85, 82, -3668, 50, -3, 78), (R + 160, 205, 77, -3608, 60, -3, 74),
              (R + 235, 370, 66, -3600, 70, -2, 72), (R + 330, 590, 62.4, -3600, 70, 0, 70), (R + 420, 780, 62, -3600, 70, 0, 70)])
    fall_in = Orbit(t, [(R + 150, 0, 330, 14, 0, 1.0, 10, 72, 0), (R + 250, 0, 175, 4.6, 0, .9, 8, 70, 0), (R + 330, 2, 60, 3.0, 0, .8, 6, 68, 0), (R + 395, 4, 13, 2.0, 0, .8, 6, 70, 0), (R + 440, 3, 5.6, 1.25, 0, .85, 7, 76, 0),
                        (R + 640, 2, 5.0, 1.05, 0, .85, 7, 78, 0), (R + 715, -14, 5.3, .9, 0, .7, 3, 74, 0), (R + 770, -48, 5.0, .8, 0, .6, .9, 70, -1), (R + 840, -98, 4.5, .75, .2, .55, .1, 66, -2), (R + 930, -148, 6.2, .95, .4, .6, -.5, 58, 0), (R + 1010, -152, 6.6, 1.1, .5, .6, -1, 56, 0),
                        (R + 1130, -85, 5.0, 1.5, .4, .6, .5, 64, 2), (R + 1230, -8, 5.6, 1.5, 0, .8, 5, 74, 0), (R + 1400, 0, 5.2, 1.1, 0, .8, 7, 76, 0)])
    away = Orbit(t, [(R + 1360, 0, 5.2, 1.1, 0, .8, 7, 76, 0), (R + 1450, -10, 13, 7, 0, .5, 6, 72, 0), (R + 1560, -30, 34, 24, 0, 0, 4, 66, 0), (R + 1700, -62, 62, 46, 0, 0, 0, 58, 0)], soft=24)
    by = Watch(t, [(R + 1560, 968, 97, -3722, 0, 0, 0, 58, 0), (R + 1690, 902, 90, -3738, 0, 0, 0, 56, 0), (R + 1810, 838, 66, -3796, 0, .3, 0, 58, 0), (R + 1900, 813, 49.5, -3847, 0, .6, 0, 62, 0),
                    (R + 1960, 810.8, 45.0, -3861, 0, .7, 0, 64, 0), (R + 2050, 810.4, 44.85, -3867, 0, .7, 0, 60, 0), (R + 2190, 808, 51, -3873, 0, .5, 0, 48, 0)], late=8)
    return film(t, R - 570, 2700, [(river, None), (up, (R - 125, R + 20)), (fall_in, (R + 160, R + 330)), (away, (R + 1370, R + 1440)), (by, (R + 1490, R + 1660))], shake=.6)

# The sea cliffs: the wall faces east, so all of it in the morning.
CLIFF = 700
def cliffs_raven(t):
    """In one: low over the sea along the wall, up past the lookout that sticks out of it, round behind it over the pines, and the sea is there again."""
    f = CLIFF
    return film(t, f, 675, [(World([(f, 1748, 24.2, -1400, 1668, 34, -1560, 82, 0), (f + 62, 1726, 23.6, -1500, 1660, 38, -1660, 84, 0), (f + 124, 1708, 24.0, -1600, 1652, 42, -1760, 86, 0), (f + 185, 1701, 26.0, -1700, 1638, 50, -1850, 86, 0), (f + 246, 1700, 34, -1785, 1622, 60, -1922, 82, 0),
        (f + 306, 1692, 49, -1858, 1612, 69, -1965, 76, 0), (f + 374, 1676, 66, -1922, 1608, 71, -1977, 70, 0), (f + 440, 1663, 83, -1974, 1608, 71, -1977, 66, 0), (f + 510, 1646, 100, -2015, 1608, 71, -1977, 64, 0), (f + 590, 1612, 115, -2040, 1610, 70, -1978, 62, 0), (f + 675, 1572, 122, -2032, 1614, 66, -1972, 62, 0)]), None)], shake=.4, lean=.4)

# The mountain road and its tunnel. P: the car is under the portal. (To its right there are 2.4 m to the tunnel's wall, to its left 5.6; an eye in the wall is out in the daylight.)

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
    v0 = float(np.interp(b, t.f, t.speed)); v = v0 + 30 * smooth(g / 50) + 560 * smooth((g - 30) / 95); m = at - 6 + np.cumsum(v) / FPS; over = int(np.argmax(m > out - 60))
    v = v - (v - 150) * smooth((g - over) / 80); m = at - 6 + np.cumsum(v) / FPS
    up = 1.2 + .95 * smooth((g - 4) / 40) + np.interp(m - out, [0, 40, 110, 220, 380, 560], [0, 1.5, 16, 58, 120, 175]); keys = [(b + i, m[i], np.interp(i, [0, 40], [0, -1.6]), up[i], np.interp(m[i] - out, [-400, 0, 200, 500], [120, 70, 90, 140]), np.interp(m[i] - out, [-60, 60, 260, 520], [up[i], up[i] + 1, up[i] - 18, up[i] - 60]), np.interp(i, [0, 60, 130], [76, 84, 96]) if m[i] < out else 92 - 14 * float(smooth((m[i] - out) / 350))) for i in range(0, 420, 5)]
    n = int(b + np.argmax(m > out + 430)) - (P - 330)
    return film(t, P - 330, n, [(Orbit(t, k, turn=10, wall=2.0), None), (River(c, keys, cut=26.0, soft=4), (b + 4, b + 34))], shake=.5)

cut = lambda f: (f - .9, f - .1)      # (no going over: the next frame is the next rig's)
def night_road(t):
    """Low before its lamps, round its flank to the tail lights, and it goes."""
    a = Orbit(t, [(740, -168, 7.5, .55, 0, .5, 0, 52, 0), (850, -140, 5.4, .5, 0, .5, 0, 60, 0), (930, -84, 4.4, .7, 0, .5, .3, 70, 2), (1000, -24, 5.4, 1.0, 0, .6, 3, 70, 0), (1070, -4, 9, 2.4, 0, .6, 6, 62, 0), (1150, 0, 24, 9, 0, 0, 10, 56, 0)])
    return film(t, 750, 390, [(a, None)], shake=.5)
JP = 725
def jet_mountain(t):
    """Beside its nose with the volcano behind, over its back, and in behind the engines."""
    k = [(JP - 10, -150, 34, -5, 0, 0, 0, 52, 0), (JP + 80, -118, 25, 0, 0, 0, 1, 58, 5), (JP + 160, -72, 20, 6.5, 0, 0, 3, 64, 12), (JP + 230, -24, 21, 6.5, 0, 0, 10, 70, 8), (JP + 300, -2, 27, 4.5, 0, 0, 20, 72, 0)]
    return film(t, JP, 270, [(Orbit(t, k, turn=10), None)], shake=.6)

# ---- the one take's scenes (one_take_cut.py): each a move in one, so that a flight can come in at its beginning and go on from its end
def apartment(t):
    """From before the tower through the window of floor 33, past the bed and round the wall's end to what hangs on the hero's wall, and out backwards by the next window."""
    f = 700
    return film(t, f, 345, [(World([(f, 1712.0, 209, 4022, 1716, 200, 4076, 58, 0), (f + 40, 1713.8, 202.6, 4048, 1717.0, 199.5, 4078, 66, 0), (f + 70, 1714.9, 200.3, 4063, 1719, 199.3, 4080, 76, 0), (f + 95, 1715.7, 199.8, 4071.2, 1721.6, 199.3, 4079.5, 80, 0),
        (f + 122, 1717.6, 199.75, 4074.6, 1726.0, 199.4, 4075.8, 80, 2), (f + 150, 1720.0, 199.75, 4073.7, 1728.5, 199.45, 4076.5, 78, 2), (f + 170, 1721.6, 199.75, 4073.0, 1729.0, 199.5, 4080.0, 76, 0), (f + 196, 1723.7, 199.75, 4073.5, 1728.4, 199.55, 4081.7, 70, 0),
        (f + 232, 1725.0, 199.75, 4074.7, 1727.8, 199.55, 4081.7, 62, 0), (f + 288, 1725.6, 199.75, 4075.2, 1727.8, 199.55, 4081.7, 58, 0),
        (f + 310, 1725.0, 199.8, 4072.6, 1727.4, 199.5, 4081.0, 70, 0), (f + 327, 1723.6, 200.7, 4064.0, 1726.0, 199.4, 4080, 80, 0), (f + 345, 1719.0, 204.8, 4038.0, 1721, 199.4, 4078, 80, 0)]), None)], shake=.3)
def sports(t):
    """Down over the football pitch, and round the rally next door."""
    f = 1400
    return film(t, f, 450, [(World([(f, 1596, 112, 4014, 1566, 66, 4086, 64, 0), (f + 70, 1584, 86, 4042, 1568, 66, 4086, 68, 0), (f + 140, 1586, 73.5, 4060, 1602, 66.5, 4078, 74, 0), (f + 210, 1602, 72.0, 4058, 1632, 66.8, 4066, 72, 0),
        (f + 280, 1621, 71.2, 4056, 1635, 66.9, 4066, 64, 0), (f + 360, 1636, 70.6, 4049, 1635, 66.8, 4066, 60, 0), (f + 450, 1650, 73.0, 4053, 1634.6, 66.7, 4067, 58, 0)]), None)], shake=.4, lean=.3)
def harbour(t):
    """Over the stacks, down under the crane, to the people on the quay."""
    f = 700
    return film(t, f, 340, [(World([(f, 2078, 78, 4330, 2205, 32, 4456, 64, 0), (f + 80, 2136, 52, 4386, 2222, 28, 4452, 68, 0), (f + 160, 2184, 36, 4428, 2229, 28, 4442, 72, 0), (f + 230, 2209, 28.4, 4449, 2229, 28.6, 4440, 70, 0),
        (f + 290, 2219.5, 26.4, 4458, 2229, 28.4, 4438, 62, 0), (f + 340, 2223.2, 25.9, 4461.2, 2229, 28.4, 4438, 56, 0)]), None)], shake=.4, lean=.3)
def bowling(t):
    """Over the players' heads and down the lane with the ball."""
    f = 1120
    return film(t, f, 300, [(World([(f, 488.4, 59.6, 1652.6, 483.2, 58.0, 1642, 70, 0), (f + 90, 486.2, 58.7, 1650.4, 483.2, 57.9, 1638, 68, 0), (f + 180, 484.4, 57.95, 1645.6, 483.1, 57.7, 1630, 72, 0), (f + 300, 483.6, 57.8, 1635.6, 483.1, 57.7, 1627, 76, 0)]), None)], shake=.3)
def boarding(t):
    """Down along the aircraft to the people on its stairs."""
    f = 860
    return film(t, f, 270, [(World([(f, 1330, 84, -556, 1304, 68, -517, 62, 0), (f + 70, 1320, 73.5, -543, 1303, 67.8, -516, 62, 0), (f + 150, 1312.6, 68.7, -531.5, 1303, 67.6, -515, 60, 0), (f + 270, 1306.4, 68.1, -526.6, 1302.6, 67.7, -514.6, 56, 0)]), None)], shake=.4)
def coast_one(t):
    """Down from over the hill, the sea behind the car, round to its nose, up over its roof and away."""
    a = Orbit(t, [(540, 60, 112, 60, 0, 0, 10, 58, 0), (640, 78, 82, 50, 0, 0, 8, 58, 0), (730, 96, 44, 27, 0, 0, 4, 60, 0), (810, 122, 13.5, 4.6, 0, .4, 1, 66, 0), (880, 154, 7.6, 1.2, 0, .6, .2, 66, 0), (950, 188, 6.0, .8, 0, .6, 0, 64, -1),
                  (1000, 224, 6.4, 1.6, 0, .5, 0, 66, -4), (1050, 276, 8.4, 5.6, 0, .3, 0, 68, -5), (1110, 330, 13, 14, 0, 0, 3, 66, -2), (1180, 356, 24, 26, 0, 0, 12, 64, 0)])
    return film(t, 600, 560, [(a, None)], shake=.4)
class Log:
    """A camera a first run wrote down (VIBE_FILM_EYE)."""
    hold = 0.0
    def __init__(self, path, far=40.0): self.a = np.array([[float(v) for v in l.split()[1:]] for l in open(path) if l.startswith('v ') and len(l.split()) == 14]); self.far = far
    def __call__(self, f):
        c = lambda k: np.interp(f, self.a[:, 0], self.a[:, k]); e = np.stack([c(1), c(2), c(3)], 1); return e, e + unit(np.stack([c(4), c(5), c(6)], 1)) * self.far, c(10), np.zeros(len(f))
def rocket(t):
    """Low towards the pad as it lights, up with it, and beside it over the evening land."""
    f = 640
    pad = World([(f, 1372, 108, 996, 1500, 86, 830, 70, 0), (f + 90, 1398, 60, 960, 1500, 88, 830, 74, 0), (f + 170, 1412, 53, 944, 1500, 100, 830, 78, 0), (f + 235, 1420, 54, 934, 1500, 138, 830, 84, 0), (f + 290, 1426, 62, 926, 1500, 196, 830, 86, 0)])
    return film(t, f, 480, [(pad, None), (Log('build/trshot/video/take/rocketRide.eye', 90.0), (f + 215, f + 330))], shake=.5)

MOVES = {'apartment': apartment, 'sports': sports, 'harbour': harbour, 'bowling': bowling, 'boarding': boarding, 'coastOne': coast_one, 'rocket': rocket, 'riverRace': river_race, 'cliffsRaven': cliffs_raven, 'tunThrough': tunnel_through, 'nightRoad': night_road, 'jetVolcano': jet_mountain}

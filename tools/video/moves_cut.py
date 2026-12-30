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
                        (R + 1130, -85, 5.0, 1.5, .4, .6, .5, 64, 2), (R + 1230, -8, 5.6, 1.5, 0, .8, 5, 74, 0)])
    away = Orbit(t, [(R + 1020, -152, 6.6, 1.1, .5, .6, -1, 58, 0), (R + 1100, -104, 7.6, 2.6, 0, .7, 1, 64, 0), (R + 1180, -52, 14, 4.8, 0, .8, 5, 70, 0), (R + 1260, -24, 27, 8.5, 0, .8, 10, 72, 0), (R + 1340, -14, 44, 13, 0, .8, 16, 70, 0)], soft=20)
    return film(t, R + 90, 1040, [(up, None), (fall_in, (R + 160, R + 330)), (away, (R + 1025, R + 1085))], shake=.6)      # (from above the start straight; with `river` before it, over (R - 125, R + 20), from R - 570 on it came up the valley)

# The sea cliffs: the wall faces east, so all of it in the morning.
CLIFF = 700
def cliffs_raven(t):
    """In one: low over the sea along the wall, up past the lookout that sticks out of it, round behind it, well over the pines, and the sea is there again."""
    f = CLIFF
    return film(t, f, 675, [(World([(f, 1748, 24.2, -1400, 1668, 34, -1560, 82, 0), (f + 62, 1726, 23.6, -1500, 1660, 38, -1660, 84, 0), (f + 124, 1708, 24.0, -1600, 1652, 42, -1760, 86, 0), (f + 185, 1701, 26.0, -1700, 1638, 50, -1850, 86, 0), (f + 246, 1700, 34, -1785, 1622, 60, -1922, 82, 0),
        (f + 306, 1692, 49, -1858, 1612, 69, -1965, 76, 0), (f + 374, 1676, 66, -1922, 1608, 71, -1977, 70, 0), (f + 440, 1660, 87, -1974, 1608, 75, -1977, 70, 0), (f + 510, 1636, 106, -2014, 1612, 82, -1968, 72, 0), (f + 590, 1598, 114, -2034, 1648, 92, -1930, 74, 0), (f + 675, 1556, 118, -2024, 1730, 101, -1880, 74, 0)]), None)], shake=.4, lean=.4)

# The mountain road and its tunnel. P: the car is under the portal. (To its right there are 2.4 m to the tunnel's wall, to its left 5.6; an eye in the wall is out in the daylight.)

MOUTHS = (-11241, -12678)      # (the tunnel's two mouths, x: tools/video/routes.py says them)
BEYOND = 930                   # (m of mountain road he is followed for beyond it)
def tunnel_through(t):
    """With the race car into the dark and once round it; close behind its pipes as he lifts, brakes and goes down through the gears; flat out down the tube; and out
    of the far end over its roof and along the mountain road for a kilometre, up from the land. (tunnel.route: what he drives, x y z and how fast;
    tunnel.road: the camera's own way, 317 m before the near mouth on: x, up, z, how fast its bends can be taken. The lamps go by in streaks: `ramp` in one_take_cut.py.)"""
    at = lambda x: int(t.f[np.argmax(t.raw[:, 0] < x)]); P, E = at(MOUTHS[0]), at(MOUTHS[1]); d = np.diff(t.speed); L = int(t.f[P - t.first + 120 + np.argmax(gaussian_filter1d(d, 4)[P - t.first + 120:] < -.05)])      # (under the near portal; under the far one; he lifts)
    S = int(t.f[L - t.first + np.argmin(t.speed[L - t.first:L - t.first + 320])]); print(f'  tunnel: in at {P}, lifts at {L}, slowest at {S}, out at {E}')
    k = [(P - 100, 22, 21, 5.2, 0, .7, 9, 66, 0), (P - 45, 7, 9.5, 2.5, 0, .8, 8, 72, 0), (P, 0, 6.2, 1.3, 0, .9, 9, 76, 0), (P + 32, -4, 5.6, 1.1, 0, .9, 8, 78, 0), (P + 78, -44, 5.0, .95, 0, .7, 3, 76, 1), (P + 128, -98, 4.5, .8, 0, .55, .5, 72, 3),
         (P + 176, -142, 5.0, .74, 0, .6, 0, 67, 1), (P + 222, -182, 5.0, .7, 0, .6, 0, 68, -1), (P + 264, -224, 3.9, .64, 0, .55, .1, 76, -4), (L - 28, -264, 3.2, .6, 0, .52, .4, 82, -4), (L + 6, -304, 3.7, .58, 0, .48, .5, 74, -2), (L + 44, -338, 5.0, .56, 0, .5, -.5, 64, 0), (L + 100, -362, 5.6, .56, 0, .56, -.8, 56, 1),
         (S - 40, -369, 5.5, .56, 0, .56, -.6, 56, 1), (S + 30, -367, 5.4, .6, 0, .6, 1.6, 66, 0), (S + 100, -363, 5.6, .7, 0, .7, 6, 80, 0), (S + 190, -360, 6.6, .95, 0, .8, 9, 84, 0), (E - 160, -360, 5.6, 1.05, 0, .9, 10, 88, 0), (E + 60, -360, 6.2, 1.5, 0, .9, 12, 80, 0)]
    r = np.loadtxt('tools/video/tunnel.road'); m = np.r_[0, np.cumsum(np.hypot(*np.diff(r[:, [0, 2]], axis=0).T))]; b = E + 2; g = np.arange(0, 1400); q = t.at(np.array([b]))[0][0]
    out = m[np.argmax(r[:, 0] < MOUTHS[1])]; x = [m[np.argmin(np.hypot(r[:, 0] - q[0], r[:, 2] - q[2]))] - 6]; v = float(np.interp(b, t.f, t.speed))
    for i in g[1:]: v += np.clip(np.interp(x[-1] + v * .35, m, r[:, 3]) - v, -170 / FPS, (60 + 150 * float(smooth(i / 50))) / FPS); x.append(x[-1] + v / FPS)      # (as fast as the bends let it, and gently to that)
    x = np.array(x); n = int(np.argmax(x > out + BEYOND)); up = 1.35 + 1.6 * smooth((g - 2) / 34) + np.interp(x - out, [30, 140, BEYOND - 300, BEYOND], [0, 6, 10, 60]); keys = [(b + i, x[i], 0, up[i], np.interp(x[i] - out, [0, 120, 400], [40, 80, 100]), np.interp(x[i] - out, [0, 120, 400, BEYOND - 300, BEYOND], [up[i] - .5, up[i] - 1, up[i] - 9, up[i] - 11, up[i] - 26]), np.interp(i, [0, 60, 200], [80, 88, 84])) for i in range(0, n + 60, 4)]
    return film(t, P - 70, b + n - (P - 70), [(Orbit(t, k, turn=10, wall=2.0), None), (River(r[:, :3], keys, cut=6.0, soft=4), (b + 4, b + 40))], shake=.5)

cut = lambda f: (f - .9, f - .1)      # (no going over: the next frame is the next rig's)
def night_road(t):
    """Low before its lamps, round its flank to the tail lights, and it goes."""
    a = Orbit(t, [(740, -168, 7.5, .55, 0, .5, 0, 52, 0), (850, -140, 5.4, .5, 0, .5, 0, 60, 0), (930, -84, 4.4, .7, 0, .5, .3, 70, 2), (1000, -24, 5.4, 1.0, 0, .6, 3, 70, 0), (1070, -4, 9, 2.4, 0, .6, 6, 62, 0), (1150, 0, 24, 9, 0, 0, 10, 56, 0)])
    return film(t, 750, 390, [(a, None)], shake=.5)
def jet_lake(t):
    """It comes at us over the woods; round its wing to the engines, the lake and the mountain before it, and with it into the bend over the water."""
    f = 800; k = [(f, 150, 42, 5, 0, 0, 0, 56, 0), (f + 70, 108, 24, 2.5, 0, 0, 2, 62, 4), (f + 140, 50, 22, 4.0, 0, 0, 4, 68, 8), (f + 210, 30, 25, 5.5, 0, 0, 7, 70, 10), (f + 290, 36, 24, 5.0, 0, 0, 6, 72, 8), (f + 360, 18, 27, 5, 0, 0, 12, 70, 4), (f + 470, 4, 40, 6, 0, 0, 24, 68, 0)]
    return film(t, f, 460, [(Orbit(t, k, turn=14), None)], shake=.6)
def dirt_race(t):
    """Head on into the pack on the start straight, down beside its wheels, in behind it through the first bend, and over the drop with it."""
    f = 1500; k = [(f, 168, 52, 10, 0, .5, 0, 60, 0), (f + 70, 160, 19, 2.6, 0, .6, 0, 66, 0), (f + 130, 118, 5.8, 1.05, 0, .6, 0, 74, 3), (f + 162, 90, 4.4, .95, 0, .65, .6, 78, 3), (f + 194, 60, 4.9, .95, 0, .7, 1.5, 78, 2), (f + 250, 16, 6.2, 1.25, 0, .9, 7, 78, 0), (f + 330, -16, 6.4, 1.2, 0, .9, 6, 78, 0),
                    (f + 410, -30, 7.2, 1.5, 0, .8, 5, 76, 0), (f + 480, -8, 8.6, 2.7, 0, .9, 8, 76, 0), (f + 560, 0, 14, 6.0, 0, .9, 14, 74, 0)]
    return film(t, f, 540, [(Orbit(t, k, turn=26), None)], shake=.9, lean=.2)

# ---- the one take's scenes (one_take_cut.py): each a move in one, so that a flight can come in at its beginning and go on from its end
def apartment(t):
    """From before the tower through the window of floor 33, past the bed and round the wall's end to what hangs on the hero's wall, and out backwards by the next window."""
    f = 700
    return film(t, f, 345, [(World([(f, 1712.0, 209, 4022, 1716, 200, 4076, 58, 0), (f + 40, 1713.8, 202.6, 4048, 1717.0, 199.5, 4078, 66, 0), (f + 70, 1714.9, 200.3, 4063, 1719, 199.3, 4080, 76, 0), (f + 95, 1715.7, 199.8, 4071.2, 1721.6, 199.3, 4079.5, 80, 0),
        (f + 122, 1717.6, 199.75, 4074.6, 1726.0, 199.4, 4075.8, 80, 2), (f + 150, 1720.0, 199.75, 4073.7, 1728.5, 199.45, 4076.5, 78, 2), (f + 170, 1721.6, 199.75, 4073.0, 1729.0, 199.5, 4080.0, 76, 0), (f + 196, 1723.7, 199.75, 4073.5, 1728.4, 199.55, 4081.7, 70, 0),
        (f + 232, 1725.0, 199.75, 4074.7, 1727.8, 199.55, 4081.7, 62, 0), (f + 288, 1725.6, 199.75, 4075.2, 1727.8, 199.55, 4081.7, 58, 0),
        (f + 310, 1725.0, 199.8, 4072.6, 1727.4, 199.5, 4081.0, 70, 0), (f + 327, 1723.6, 200.7, 4064.0, 1726.0, 199.4, 4080, 80, 0), (f + 345, 1719.0, 204.8, 4038.0, 1721, 199.4, 4078, 80, 0)]), None)], shake=.3)
def sports(t):
    """Down to the match, low over the grass with the ball, along with the pass, and over the benches to the rally next door."""
    f = 1400
    ball = Ball(t, [(f, 96, 34, 11, .6, 64), (f + 45, 134, 10.5, 2.2, .45, 68), (f + 85, 172, 5.0, .75, .3, 70), (f + 135, 216, 4.6, .62, .35, 74), (f + 185, 254, 6.4, 1.2, .5, 76), (f + 260, 272, 13, 4.5, .5, 72)])
    rally = World([(f + 130, 1580, 71.5, 4064, 1600, 68, 4072, 74, 0), (f + 210, 1603, 71.6, 4058, 1632, 67.2, 4066, 72, 0), (f + 280, 1621, 70.2, 4055, 1635, 67.2, 4066, 66, 0), (f + 360, 1636, 69.4, 4049, 1635, 67.2, 4066, 62, 0), (f + 450, 1650, 70.4, 4052, 1634.6, 67.8, 4067, 62, 0)])
    return film(t, f, 450, [(ball, None), (rally, (f + 168, f + 262))], shake=.5, lean=.2)
def harbour(t):
    """Over the stacks, down under the crane, to the people on the quay."""
    f = 700
    return film(t, f, 340, [(World([(f, 2078, 78, 4330, 2205, 32, 4456, 64, 0), (f + 80, 2136, 52, 4386, 2222, 28, 4452, 68, 0), (f + 160, 2184, 36, 4428, 2229, 28, 4442, 72, 0), (f + 230, 2209, 28.4, 4449, 2229, 28.6, 4440, 70, 0),
        (f + 290, 2219.5, 26.4, 4458, 2229, 28.4, 4438, 62, 0), (f + 340, 2223.2, 25.9, 4461.2, 2229, 28.4, 4438, 56, 0)]), None)], shake=.4, lean=.3)
def bowling(t):
    """In behind the one who throws, and down the lane after the ball, into the pins. (It leaves the hand at f + 95 and is there at f + 260: VIBE_TEST_PARTY_ROLL.)"""
    f = 1120; k = [(0, 488.0, 59.7, 1654.8, 483.2, 58.1, 1644, 70), (60, 485.7, 58.95, 1652.3, 483.0, 58.1, 1644, 68), (95, 484.75, 58.6, 1650.6, 483.0, 57.95, 1644, 68), (130, 484.2, 58.2, 1647.6, 483.1, 57.7, 1639, 72), (170, 483.7, 57.95, 1643.2, 483.1, 57.65, 1634, 74),
        (215, 483.35, 57.85, 1638.0, 483.1, 57.65, 1629.5, 76), (260, 483.2, 57.8, 1634.0, 483.1, 57.7, 1628.8, 76), (300, 483.15, 57.85, 1632.5, 483.1, 57.8, 1628.6, 74)]
    return film(t, f, 300, [(World([(f + a[0], *a[1:], 0) for a in k]), None)], shake=.3)
def boarding(t):
    """Down along the aircraft to the people on its stairs."""
    f = 860
    return film(t, f, 270, [(World([(f, 1334, 74.5, -566, 1304, 69.5, -517, 66, 0), (f + 70, 1322, 70.6, -546, 1303, 68.6, -516, 64, 0), (f + 150, 1312.6, 68.7, -531.5, 1303, 67.6, -515, 60, 0), (f + 270, 1306.4, 68.1, -526.6, 1302.6, 67.7, -514.6, 56, 0)]), None)], shake=.4)
def coast_one(t):
    """Down from over the hill, the sea behind the car, round to its nose, up over its roof and away."""
    a = Orbit(t, [(540, 10, 124, 25, 0, 0, 30, 62, 0), (640, 10, 58, 11.5, 0, .2, 22, 66, 0), (680, 4, 38, 7.4, 0, .35, 17, 67, 0), (715, 1, 22, 4.2, 0, .5, 12, 68, 0), (757, 16, 12, 2.4, 0, .55, 6, 70, 1), (787, 64, 9.4, 1.95, 0, .6, 3, 70, 3), (835, 118, 9.5, 1.7, 0, .6, 1, 70, 2), (880, 154, 7.6, 1.2, 0, .6, .2, 66, 0), (950, 188, 6.0, .8, 0, .6, 0, 64, -1),
                  (1000, 224, 6.4, 1.6, 0, .5, 0, 66, -4), (1050, 276, 7.6, 2.6, 0, .6, 2, 70, -5), (1110, 330, 10, 3.4, 0, .9, 9, 72, -3), (1180, 356, 19, 7.5, 0, 1.2, 22, 72, 0)])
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

class Ball:
    """With the ball on the pitch: where it lies is where an operator looks, late; he runs after it by his own way. keys: (frame, degrees: 0 the camera south of it, 90 east, metres off, metres up, look up, lens)."""
    hold = 1.0
    def __init__(self, track, keys, run=36.0, look=20.0): self.t, self.k, self.run, self.see = track, keys, run, look
    def __call__(self, f):
        i = np.clip(f - self.t.first, 0, len(self.t.f) - 1); late = lambda s: gaussian_filter1d(self.t.raw, s, axis=0)[i]; v = curve(self.k, f, 22); a = np.radians(v[:, 0]); p, q = late(self.run), late(self.see); g = np.min(self.t.raw[i, 1])
        eye = np.stack([p[:, 0] + np.sin(a) * v[:, 1], g + v[:, 2], p[:, 2] + np.cos(a) * v[:, 1]], 1); at = q.copy(); at[:, 1] = g + .5 * (q[:, 1] - g) + v[:, 3]
        return eye, at, v[:, 4], np.zeros(len(f))
def crater(t):
    """Over the rim and down to the pool, low round it with the smoke standing over us, and out into the evening."""
    f = 860; k = [(0, -3040, 1030, 2640, -3113, 958, 2944, 72), (70, -3028, 1013, 2768, -3113, 935, 2944, 74), (135, -2998, 963, 2866, -3113, 924, 2944, 76), (200, -2994, 922, 2950, -3113, 922, 2946, 76), (262, -3020, 911, 3014, -3113, 934, 2952, 78),
        (318, -3062, 932, 3058, -3124, 968, 2950, 80), (372, -3104, 984, 3104, -3190, 992, 2950, 80), (440, -3150, 1050, 3170, -3400, 1040, 2990, 78)]
    return film(t, f, 440, [(World([(f + a[0], *a[1:], 0) for a in k]), None)], shake=.4, lean=.25)
def bar(t):
    """In from the sea, over the rail, between the dancers to the lights, and round to the bar."""
    f = 760; k = [(0, 35, 5.0, 49, 9, 1.8, 31, 66), (90, 23.5, 2.75, 37.5, 8, 1.75, 32, 68), (150, 17.2, 1.95, 33.0, 6.6, 1.7, 32.8, 72), (205, 14.0, 1.62, 32.05, 6.4, 1.65, 32.4, 76), (262, 12.72, 1.55, 31.05, 7.5, 1.6, 28.5, 78), (312, 12.05, 1.6, 29.7, 9.2, 1.75, 22, 76), (365, 11.8, 1.95, 27.0, 8.0, 2.6, 16, 72), (420, 12.6, 3.4, 24.0, 6.0, 3.4, 8, 70)]
    return film(t, f, 420, [(World([(f + a[0], 2018 + a[1], 23 + a[2], 2667 + a[3], 2018 + a[4], 23 + a[5], 2667 + a[6], a[7], 0) for a in k]), None)], shake=.5, lean=.3)

# (the cargo ship's way over the sea, by the world's clock: second, east, south)
SHIP = np.array([(460, 2651, 4607), (480, 2758, 4669), (500, 2876, 4737), (520, 2993, 4805), (540, 3120, 4850), (560, 3246, 4807), (580, 3315, 4693)], float)
def ship(t):
    """Once round the great ship at sea: over her stern, down along her side to the water, before her bow and away."""
    F, n, c0 = 900, 8 * 60, 469.0
    if os.path.exists(f'{T}/take.json'): c0 = next((CLOCK + q['scene'] / FPS for q in json.load(open(f'{T}/take.json'))['seq'] if q['clip'] == 'ship'), c0)      # (planned twice: where she is goes by when the film comes to her)
    K = [(0, 205, 210, 78, 0, 32, 60), (1.6, 162, 118, 48, -14, 33, 62), (3.4, 112, 80, 29, -4, 31, 66), (5.0, 62, 76, 25, 18, 30, 68), (6.6, 18, 108, 30, 14, 31, 64), (8.0, -22, 165, 50, 0, 30, 62)]      # second, round her (0 off her bow, 90 off her right side), off, up, look: along her, up, lens
    f = np.arange(F, F + n); s = (f - F) / FPS; v = CubicSpline([k[0] for k in K], np.array([k[1:] for k in K], float), bc_type='natural')(s); w = CubicSpline(SHIP[:, 0], SHIP[:, 1:]); p, h = w(c0 + s), w(c0 + s, 1); h = h / np.linalg.norm(h, axis=1)[:, None]
    r = np.column_stack([-h[:, 1], h[:, 0]]); a = np.radians(v[:, 0:1]); q = p + (h * np.cos(a) + r * np.sin(a)) * v[:, 1:2]; l = p + h * v[:, 3:4]
    return f, np.column_stack([q[:, 0], v[:, 2], q[:, 1]]), np.column_stack([l[:, 0], v[:, 4], l[:, 1]]), v[:, 5], np.zeros(n), np.zeros(n)

NEO = np.array([-22700.0, 49.6, -2257.0])
NEO_FIRST, NEO_LONG = 900, 24.0      # (the picture of its run it begins on, and how long it is, seconds)
def neo_hill(t):
    """Up the hill with the race car, close behind it and low: nothing but the road and the ridge before them. Over the top there is all of Neo City; it runs on down to it and the camera
    stays behind, higher and higher."""
    TOP = np.array([-22139.0, -3811.0]); C = int(t.f[np.argmin(np.hypot(t.raw[:, 0] - TOP[0], t.raw[:, 2] - TOP[1]))]); print(f'  hill: over its top at {C}, at {t.speed[C - t.first]:.0f} m/s')
    a = Orbit(t, [(C - 200, 26, 9.5, 1.5, 0, .8, 5, 62, 0), (C - 150, 14, 7.6, 1.2, 0, .8, 8, 66, 0), (C - 100, 4, 6.4, 1.1, 0, .8, 12, 72, 0), (C - 45, -3, 6.4, 1.7, 0, 1.0, 16, 76, 0), (C, -9, 7.6, 3.0, -2, 1.6, 24, 76, 0)])
    k = lambda f, e, m: (f, *(np.array(e) + NEO), *(np.array(m) + NEO), 70, 0)
    w = World([k(C - 60, (612, 72.5, -1596), (240, 66, -900)), k(C, (585, 75.5, -1570), (120, 66, -560)), k(C + 70, (556, 82, -1540), (70, 62, -430)), k(C + 150, (527, 93, -1502), (50, 58, -380)), k(C + 220, (505, 104, -1470), (40, 56, -350))])
    return film(t, C - 200, 390, [(a, None), (w, (C - 10, C + 75))], shake=.45)

def neo_city(t):
    """Round all of the city as the sun goes down; in from the south past the tower with the ring, over the train's station and through the building like a picture's frame, down to
    the streets, through the passage, past the dragon, up between the towers and over the lantern quarter as the sun comes up."""
    f = NEO_FIRST
    K = [(0, 742, 212, -905, 60, 70, -240, 66), (1.02, 868, 206, -480, 50, 66, -170, 68), (2.09, 850, 192, 60, 40, 62, -60, 69), (3.12, 640, 168, 560, 20, 60, 60, 70),
         (4.05, 330, 124, 800, 0, 60, 200, 72), (4.95, 120, 84, 735, -4, 52, 330, 74), (5.8, 50, 55, 606, 4, 36, 380, 76), (6.2, 38, 43, 552, 5, 33, 355, 78), (6.55, 30, 31, 498, 6, 30, 330, 80),
         (7.15, 14, 19.5, 428, 10, 22, 300, 84), (7.75, 13, 15.5, 374, 26, 13, 270, 82), (8.35, 25, 11.8, 322, 18, 12, 246, 80), (9, 36.5, 10, 277, -16, 11.5, 234, 78),
         (9.7, 33, 6.4, 250, 0, 8, 215, 80), (10.2, 23.5, 4.9, 236, 6, 5.4, 206, 82), (10.98, 11.2, 4, 226, -2, 4.7, 194, 82), (11.86, 3.6, 3.6, 208, -13, 4.7, 176, 82),
         (12.74, -9.4, 3.5, 188, -15.5, 4.8, 158, 82), (13.53, -17, 3.5, 170, -9, 5, 143, 82), (13.91, -15, 3.5, 161.5, -5, 5.1, 134, 82), (14.21, -11.2, 3.45, 154, 0, 5.2, 128, 82),
         (14.49, -8.6, 3.4, 147, 4, 5.2, 122, 82), (15.29, 1, 3.2, 128, 2, 7, 92, 80), (15.8, -1.6, 3.2, 116, 1, 10, 50, 78), (16.3, -2.6, 4.9, 98, 8, 17, 0, 76),
         (16.85, -7.6, 11, 70, 18, 26, -34, 74), (17.45, -9.5, 17, 24, 28, 33, -52, 72), (18.25, -6, 28, -22, 27, 43, -68, 72), (18.9, -4, 41, -52, 13, 52, -132, 72),
         (19.65, -4, 64, -112, -30, 62, -240, 73), (20.31, 2, 90, -196, -120, 66, -420, 74), (20.93, 10, 108, -312, -200, 58, -560, 74), (21.54, 22, 118, -448, -236, 46, -604, 74),
         (22.16, 30, 128, -600, -202, 48, -562, 74), (22.77, 18, 146, -775, -188, 50, -588, 73), (23.35, -22, 172, -950, -128, 56, -440, 72), (24, -90, 206, -1130, -20, 60, -260, 70)]      # (seconds, the eye, what it looks at, lens; 12 - 16 s: slowly through the passage, between its birches)
    return film(None, f, int(NEO_LONG * 60) + 1, [(World([(f + FPS * k[0], *(np.array(k[1:4]) + NEO), *(np.array(k[4:7]) + NEO), k[7], 0) for k in K], soft=14), None)], shake=.4, lean=.2)

MOVES = {'ship': ship, 'neoHill': neo_hill, 'neoCity': neo_city, 'crater': crater, 'barEve': bar, 'apartment': apartment, 'sports': sports, 'harbour': harbour, 'bowling': bowling, 'boarding': boarding, 'coastOne': coast_one, 'rocket': rocket, 'riverRace': river_race, 'cliffsRaven': cliffs_raven, 'tunThrough': tunnel_through, 'nightRoad': night_road, 'jetLake': jet_lake, 'dirtRace': dirt_race}

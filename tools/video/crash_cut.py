# THE CRASHES, one after the other (the owner: "Add more crash scenes ... at least 5. Quick action shots"): one_take_cut.py reads this. Each is staged by
# vehicles/film_stunts.cpp (VIBE_FILM_THROW, VIBE_FILM_CARS) - the crash itself is the game's own - and the camera is thrown round from each to the next.
THROW = 640      # the picture of its run at which the car is set on its way
def frame_at(T, deg):      # a place told from what is hit: (along the car's way, to its right, up)
    a = math.radians(deg); f, r = np.array([math.sin(a), 0, -math.cos(a)]), np.array([math.cos(a), 0, math.sin(a)]); return lambda p: np.array(T, float) + f * p[0] + r * p[1] + np.array([0, p[2], 0])
def crash(name, T, deg, car, kmh, run, cam, cut, follow=((0, 0),), off=0, slide=0, roll=0, lift=0, lead=6, hour=16.0, more='VIBE_NO_NPC=1;', cars=(), **o):
    """T: what is hit (x, the ground, z); deg: the way it comes; run: how far off it is set down; it is held at its speed until `lead` before T; off: so far to the right of T.
    cam: (picture after the throw, eye (along, right, up), look (along, right, up), lens); follow: (picture, how far it looks after the car instead: 0..1);
    cars: (number, where, turned from the way)."""
    w = frame_at(T, deg); s = w((-run, off, 0))
    def move(t):
        f = np.arange(THROW - 60, THROW + 240); k = np.array([c[0] for c in cam], float); K = np.array([np.r_[w(c[1]), w(c[2]), c[3]] for c in cam]); v = CubicSpline(k, K, bc_type='clamped')(np.clip(f - THROW, k[0], k[-1]))
        if t: c = gaussian_filter1d(t.raw, 5, axis=0)[np.clip(f - t.first, 0, len(t.f) - 1)] + [0, .5, 0]; k = np.array(follow, float); u = gaussian_filter1d(np.interp(f - THROW, k[:, 0], k[:, 1]), 6)[:, None]; v[:, 3:6] = v[:, 3:6] * (1 - u) + c * u
        low = v[::10, 1] - ground(v[::10][:, [0, 2]]); v[:, 1] += np.interp(np.arange(len(f)), np.arange(len(f))[::10], np.maximum(.6 - low, 0)); return f, v[:, :3], v[:, 3:6], v[:, 6], np.zeros(len(f)), np.zeros(len(f))      # (never in the ground)
    MOVES[name] = move; q = [(n, frame_at(T, deg)(p), (deg + turn) % 360) for n, p, turn in cars]
    more = (f'VIBE_TEST_CAR={car};VIBE_TEST_JEEP=0,0;VIBE_TEST_JEEP_AT={s[0]:.2f},{s[2]:.2f},{-math.radians(deg):.4f};VIBE_TEST_JEEP_VIEW=0;VIBE_FILM_THROW={THROW}:{s[0]:.2f},{s[2]:.2f},{deg},{kmh},{run - lead},{slide},{roll},{lift};'
            + ('VIBE_FILM_CARS=' + '|'.join(f'{n}:{p[0]:.2f},{p[2]:.2f},{h:.1f}' for n, p, h in q) + ';' if q else '') + more).rstrip(';')
    return dict(name=name, move=name, drive=1, cut=(THROW + cut[0], THROW + cut[1]), hour=hour, held=0, far=9, under=1, at=(float(T[0]), float(T[1]) + 1, float(T[2]), 0, 0), more=more, **o)
CRASHES = [
 crash('cStop', (1693.2, 35.9, 770.3), 4.5, 2, 92, 30, [(0, (12, -6.2, .9), (-16, -3, .9), 58), (80, (12.6, -6.0, 1.0), (-1, 0, 1.4), 58), (130, (13.6, -6.2, 1.1), (3, 0, 1.4), 66), (229, (15.5, -7.5, 1.7), (3, 0, 1.0), 62)],
       (22, 116), [(70, 0), (96, .55), (140, .6)], slide=-48, lead=4, hour=9.6, more='VIBE_NO_COMMUTE=1;VIBE_NO_BUS_RIDERS=1;'),      # sideways into a bus shelter (nobody waits there)
 crash('cHead', (1604, 67.1, 2333), 147, 8, 118, 30, [(0, (-3, 6.5, 1.0), (-8, 0, .8), 62), (70, (.5, 7.0, 1.1), (0, 0, .8), 58), (229, (6, 8, 1.6), (5, 0, .8), 58)],
       (16, 126), [(50, 0), (76, .7), (140, .85)], lead=5, off=.3, cars=[(9, (1.5, 0, 0), 186)]),                                      # head on into another
 crash('cLamp', (1053.2, 55.2, 1588.6), 108, 9, 92, 24, [(0, (8, -5, .9), (-12, 0, 1.0), 62), (90, (8.6, -5.4, 1.0), (0, 0, 2.0), 64), (229, (10, -7, 1.6), (2, 0, 1.1), 60)], (12, 102), [(56, 0), (90, .4)], lead=3, hour=15.0),      # a lamp post
 crash('cGate', (1433, 66.0, -437.2), 270, 16, 125, 34, [(0, (13, 5.6, .8), (-12, 0, 1.0), 48), (66, (13.4, 5.7, .8), (2, 0, 1.1), 52), (120, (14.5, 6.0, .9), (30, 0, .9), 60), (229, (17, 7, 1.2), (56, 0, .8), 52)],
       (20, 112), [(56, 0), (74, .9), (150, .95)], lead=5, more=''),                                                                      # through the barrier of the airbase
 crash('cRoll', (1662, 36.0, 955), 196, 10, 105, 26, [(0, (24, 6, .9), (-14, 0, .9), 56), (120, (27, 6.6, 1.1), (8, 0, 1.0), 58), (229, (30, 7, 1.5), (18, 0, .8), 58)], (24, 154), [(20, 0), (50, .9), (150, .95)], slide=62, roll=5.6, lift=.3, lead=8),      # over and over
 crash('cDirt', (1389.0, 75.7, 2274.0), 180, 19, 88, 24, [(0, (15, 4.2, .9), (-10, 0, 1.0), 58), (110, (17, 4.8, 1.1), (2, 0, 1.0), 60), (229, (19, 6.5, 1.6), (8, 0, .8), 60)], (16, 131), [(40, 0), (66, .8), (150, .9)], lead=4),      # the dirt track's bales and awning
 crash('cWall', (1516.5, 58.4, 1382.1), 53.6, 4, 150, 30, [(0, (12, -12.5, -.2), (-10, 0, 1.2), 54), (50, (12.3, -12.6, -.2), (2, -1, .5), 56), (110, (13, -13, 0), (30, -12, -1.6), 62), (229, (15, -14, .4), (50, -21, -3), 54)], (18, 118), [(30, 0), (50, .95), (150, .98)], lead=4),      # along a wall, in its own sparks
]

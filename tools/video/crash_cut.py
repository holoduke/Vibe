# THE CRASHES, one after the other (the owner: "Add more crash scenes ... at least 5. Quick action shots"; 2026-12-31: "fly towards the crash scenes also between. Create newer better
# ones"): one_take_cut.py reads this. Each is staged by vehicles/film_stunts.cpp (VIBE_FILM_THROW, VIBE_FILM_CARS) - the crash itself is the game's own - and the camera never stops: it
# comes on from the one, is there when it happens, and is on its way to the next. The five lie so that one leads to the other: the dirt track's south bend, its last one, the alley between
# the gardens of Shoreside, its street, and over the edge down to the beach.
THROW = 640      # the picture of its run at which the car is set on its way
FINE = 2         # the run's pictures are a 120th of a second apart: two of them make one of the film's, and where it happens each is one of its own - half as fast
def crash(name, at, deg, car, kmh, run, cam, cut, slow, slide=0, roll=0, lift=0, steady=0, hour=16.0, more='VIBE_NO_NPC=1;VIBE_NO_COMMUTE=1;', cars=(), y=48.5, **o):
    """at: where it is set down (x, z); deg: the way it goes; run: how far it is held at its speed, then it is let go. Times are 60ths of a second after that.
    cam: (when, eye x y z, look x y z, lens, how much it looks after the car instead: 0..1); cut: from when to when; slow: from when to when at half its speed; cars: (number, x, z, heading)."""
    F = lambda t: int(THROW + FINE * t)
    def move(t):
        f = np.arange(F(cut[0]) - 20, F(cut[1]) + 20); k = np.array([F(c[0]) for c in cam], float); K = np.array([c[1:8] for c in cam], float); v = CubicSpline(k, K, bc_type='natural')(f)
        if t: c = gaussian_filter1d(t.raw, 6, axis=0)[np.clip(f - t.first, 0, len(t.f) - 1)] + [0, .5, 0]; u = gaussian_filter1d(np.interp(f, k, [c_[8] for c_ in cam]), 14, mode='nearest')[:, None]; v[:, 3:6] = v[:, 3:6] * (1 - u) + c * u
        low = v[::10, 1] - ground(v[::10][:, [0, 2]]); v[:, 1] += np.interp(np.arange(len(f)), np.arange(len(f))[::10], np.maximum(.7 - low, 0)); return f, v[:, :3], v[:, 3:6], v[:, 6], np.zeros(len(f)), np.zeros(len(f))      # (never in the ground)
    MOVES[name] = move
    more = (f'VIBE_TEST_CAR={car};VIBE_TEST_JEEP=0,0;VIBE_TEST_JEEP_AT={at[0]:.2f},{at[1]:.2f},{-math.radians(deg):.4f};VIBE_TEST_JEEP_VIEW=0;VIBE_FILM_THROW={THROW}:{at[0]:.2f},{at[1]:.2f},{deg},{kmh},{run},{slide},{roll},{lift},{steady};'
            + ('VIBE_FILM_CARS=' + '|'.join(f'{n}:{x:.2f},{z:.2f},{h:.1f}' for n, x, z, h in cars) + ';' if cars else '') + more).rstrip(';')
    a, b = F(slow[0]), F(slow[1]); hit = f'{(slow[0] - cut[0]) / 60 + .1:.2f}'
    return dict(name=name, move=name, drive=1, fine=FINE, ramp=[(a - 1, FINE), (a, 1), (b, 1), (b + 1, FINE)], cut=(F(cut[0]), F(cut[1])), hour=hour, held=0, far=9, under=1, at=(float(at[0]), y + 1, float(at[1]), 0, 0), more=more, **o)
CRASHES = [
 # out of the west in behind him into the south bend: over the hump and into the straw (2026-12-31, "first crash can be a bit faster": hardly held up, it was half a second of the straw at half its speed)
 crash('cBales', (1050.0, 2512.0), 104.5, 21, 132, 34, [(24, 1036, 56, 2484, 1070, 49, 2516, 76, .5), (52, 1060, 51.8, 2507.5, 1088, 49, 2521, 74, .9), (81, 1083, 50.6, 2515.5, 1104, 49, 2526, 70, .95), (107, 1099, 50.4, 2519, 1113, 48.5, 2527.5, 66, .9), (142, 1112, 56.0, 2513, 1127, 48.6, 2527, 68, .8), (172, 1124, 77, 2502, 1174, 68, 2478, 76, .05)],
       (30, 164), (98, 122), lift=1.0, y=47.8, hour=14.5, engine='banger', loud=-3),
 # up the climb after the next, over the crest, and he does not make the last bend: through the tyres and up the slope behind them
 crash('cTyres', (1262.0, 2414.0), 72.3, 20, 108, 80, [(40, 1251, 89.0, 2424, 1281, 76, 2408, 78, .6), (80, 1284, 82.0, 2410, 1301, 75.5, 2401.5, 74, .9), (120, 1309, 79.2, 2402.5, 1321, 76.8, 2395.5, 70, .95), (165, 1331, 79.6, 2396, 1342, 77, 2389, 68, .95), (195, 1341, 80.6, 2394, 1352, 77.6, 2386, 68, .95), (232, 1354, 84.0, 2394, 1366, 81, 2384, 70, .7), (270, 1376, 91, 2402, 1420, 86, 2424, 76, .05)],
       (46, 262), (168, 228), y=71.5, hour=14.5, engine='banger', loud=-3),
 # along the alley between the gardens, through the fence at its end and in among the parked cars; after him through the hole
 crash('cAlley', (1866.0, 2649.6), 90, 17, 104, 64, [(56, 1853, 62.5, 2646, 1893, 49.5, 2649.6, 78, .6), (92, 1888, 51.4, 2649, 1911, 49.4, 2649.6, 76, .9), (138, 1919, 50.3, 2649.3, 1934, 49.6, 2649.6, 72, .9), (172, 1928, 50.9, 2649.4, 1944, 49.4, 2649.6, 70, .8), (206, 1935, 52.0, 2650.4, 1948, 49.2, 2652, 72, .6), (240, 1942, 54.2, 2657, 1945, 50, 2690, 78, .05)],
       (62, 234), (134, 188), cars=[(8, 1943.6, 2648.4, 8), (7, 1949.6, 2646.6, 268), (11, 1950.2, 2651.8, 272), (2, 1949.4, 2656.4, 270)], engine='muscle', loud=-2),
 # beside the fire engine down the street, and through the queue at its end
 crash('cQueue', (1941.6, 2618.0), 180, 27, 92, 74, [(100, 1945.6, 54.0, 2669, 1942, 50.0, 2697, 78, .1), (140, 1946.2, 51.8, 2682, 1941.6, 50, 2698, 72, .5), (176, 1945.9, 51.0, 2690.5, 1941.6, 49.8, 2702, 68, .5), (222, 1944.8, 52.6, 2701, 1941.4, 49.6, 2712, 68, .5), (244, 1945.8, 55.2, 2706.5, 1944, 50, 2722, 72, .2), (264, 1949.6, 58.4, 2711, 1970, 52, 2714, 76, 0)],
       (106, 258), (162, 222), cars=[(8, 1941.0, 2697.6, 180), (7, 1941.6, 2704.0, 176), (11, 1940.8, 2710.6, 183), (58, 1945.4, 2700.6, 2)], engine='muscle pitch=.55', loud=-2),
 # and off the edge of the hill, past the beach bar, down between the parasols; over him and out to sea
 crash('cLeap', (1868.0, 2681.9), 88.9, 1, 134, 104, [(170, 1970, 58.6, 2700, 1974, 49, 2680, 74, .9), (196, 1983, 54.6, 2691.5, 1990, 49, 2679, 72, 1), (232, 1999, 50.4, 2685.5, 2010, 45, 2679, 70, 1), (272, 2023, 39.6, 2683.5, 2034, 34, 2679, 68, 1), (302, 2039, 29, 2683, 2052, 21.8, 2679, 68, 1), (340, 2053, 25.4, 2681.6, 2061, 21, 2678, 70, .85), (380, 2073, 28.6, 2681, 2110, 24, 2690, 76, .1)],
       (176, 372), (186, 262), lift=5.0, steady=2.4, engine='comet27 pitch=.8', loud=-4),
]

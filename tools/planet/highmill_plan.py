# HIGHMILL'S PLAN (docs/systems/highmill.md): where its streets bend, where its buildings stand, how far its paving goes. The other parts of the
# generator (highmill_*.py) read it; `make_highmill.py streets` writes the streets into highmill.roads, whose middle lines - as
# `vibe_sectors roads` lays them (roads.ways) - the ground is cut round.
# Metres from the middle of the first square: x east, z south.
import math, os

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'assets', 'sectors', 'highmill')

# THE STREETS. A line runs smoothly through its points.
LOOP = [(0, -121), (44, -118), (84, -109), (111, -84), (121, -44), (117, 0), (110, 44), (115, 86), (129, 124), (138, 162), (133, 201), (112, 235), (80, 262), (46, 285),
        (5, 297), (-38, 291), (-73, 268), (-99, 236), (-125, 203), (-137, 163), (-128, 122), (-114, 84), (-110, 44), (-118, 0), (-121, -44), (-108, -86), (-80, -111), (-42, -120)]
AVENUE = [(-51.8, -211.2), (-45.5, -197.5), (-35, -178), (-21, -161), (-12, -146), (-8, -132), (-4, -120.9)]
CROSS = [(-122.2, 105), (-104, 113), (-72, 121), (-38, 122), (-4, 117), (28, 111), (62, 111), (94, 114), (122.6, 107)]
SOUTH = [(28, 291.6), (34, 305), (36, 322), (32, 342)]

# THE BUILDINGS: design, where, mirrored, which colours, quarter turns (as place.pkg has them: `make_highmill.py plots` writes them there), and half the ground it covers
# (before its quarter turns).
PLOTS = [
    ('twist',   (-46.0, 44.0), 0, 0, 0, (24.0, 24.0)),
    ('lattice', (54.0, 44.0), 0, 0, 0, (26.0, 19.0)),
    ('lantern', (52.0, -52.0), 0, 0, 0, (26.0, 26.0)),
    ('waves',   (-50.0, -58.0), 0, 0, 0, (31.0, 15.0)),
    ('needle',  (8.0, 260.0), 0, 0, 0, (19.0, 19.0)),
    ('blade',   (-86.0, 160.0), 0, 0, 0, (23.0, 20.0)),
    ('stack',   (86.0, 162.0), 0, 0, 0, (23.0, 23.0)),
    ('gate',    (172.0, -28.0), 0, 0, 0, (17.0, 50.0)),
    ('loop',    (-170.0, -30.0), 0, 0, 0, (14.0, 42.0)),
    ('capsule', (60.0, 222.0), 0, 0, 0, (15.0, 15.0)),
    ('lattice', (-58.0, 221.0), 0, 1, 1, (26.0, 19.0)),
    ('stack',   (-172.0, 72.0), 1, 2, 1, (23.0, 23.0)),
    ('blade',   (170.0, 82.0), 1, 3, 2, (23.0, 20.0)),
    ('twist',   (182.0, 180.0), 1, 4, 0, (24.0, 24.0)),
    ('waves',   (-184.0, 172.0), 0, 5, 1, (31.0, 15.0)),
    ('arcade',  (0.0, 0.0), 0, 0, 0, None),               # (in the plan's own coordinates: PASSAGE below)
]
# WHAT STANDS ABOUT in the streets and squares (highmill_street.py): name, (x, z), turned by quarters (0: its front to the south, 1: east, 2: north, 3: west)
STREET = [
    ('stall', (-132, 60), 1), ('stall', (16, 78), 1), ('stall', (140, 62), 2), ('stall', (-18, 66), 3), ('stall', (34, -20), 3), ('stall', (42, 200), 2),
    ('terrace', (28, 78), 0), ('terrace', (146, 50), 0), ('terrace', (18, -24), 0), ('terrace', (-126, 50), 0), ('terrace', (32, 192), 0), ('terrace', (-126, 72), 1),
    ('shelter', (-144, 160), 1), ('shelter', (8, -128), 0), ('shelter', (0, 290), 0), ('shelter', (-114, -30), 3),
    ('pods', (-6, -112), 2), ('pods', (130, -50), 3), ('pods', (-101, 52), 3),
    ('bikes', (-162, 188), 1), ('bikes', (-150, -12), 1), ('bikes', (-144, 88), 1), ('bikes', (-70, 135), 0), ('bikes', (-36, -38), 0), ('bikes', (-32, 14), 0), ('bikes', (64, -22), 0), ('bikes', (69, 20), 0), ('bikes', (74, 203), 0),
    ('corner', (14, 238), 0), ('corner', (2, 98), 0), ('corner', (-20, -114), 0), ('corner', (8, 304), 0), ('corner', (-128, -20), 1), ('corner', (124, 4), 1), ('corner', (112, -56), 1), ('corner', (-144, 170), 1), ('corner', (104, 70), 1),
]
SIZE = {'stall': (3.3, 4.4), 'terrace': (5.0, 4.6), 'shelter': (4.0, 1.9), 'pods': (6.4, 3.2), 'bikes': (4.1, 1.1), 'corner': (3.7, 0.6)}      # (half of what each takes, as it stands with its front to the south)
PLOTS += [(n, (float(x), float(z)), i % 2 if n in ('terrace', 'bikes', 'pods') else 0, 0, t, SIZE[n]) for i, (n, (x, z), t) in enumerate(STREET)]
# THE GREAT SCREENS (highmill_screens.py): on a tower's wall, their foot in the air: design, (x, y, z), turn
HANG = [
    ('scr_dragon', (27.6, 13.0, -52.0), 3),               # on the lantern, over the first square
    ('scr_whale',  (54.0, 22.0, 61.4), 0),                # on the lattice, over the cross street
    ('scr_oracle', (-58.0, 14.0, 245.4), 0),              # on the other lattice (it stands a quarter turn round), over the ring street's southern bend
    ('scr_skull',  (-40.6, 14.0, 221.0), 1),              # ... and round its corner, toward the landmark's square
    ('scr_whale',  (-75.4, 24.0, 221.0), 3),              # ... and to the west, over the ring street
    ('scr_racer',  (52.0, 16.0, -27.5), 0),               # on the lantern, over the first square's south side
    ('shops',      (0.0, 0.0, 0.0), 0),                   # (no screen: the passage's thirty shops, highmill_shops.py - at the origin, as the passage)
]
# THE PASSAGE: its middle line, from the cross street to the landmark's square; half its width, and how deep the houses on either side are
PASSAGE = [(3, 127), (-9, 146), (-16, 168), (-9, 190), (5, 208), (11, 228)]
PASS_HALF, PASS_DEEP = 5.0, 17.0

# THE PAVING'S OUTER EDGE: a smooth line round everything
EDGE = [(-78, -141), (-65, -154), (-59, -170), (-48, -181), (-29, -181), (-17, -171), (-7, -156), (18, -146), (70, -142), (118, -130), (172, -108), (204, -64), (212, -8), (206, 50), (214, 104), (228, 160), (214, 214), (170, 246), (126, 272), (84, 300), (36, 318),
        (-20, 320), (-74, 306), (-112, 276), (-150, 238), (-206, 218), (-222, 172), (-214, 120), (-208, 66), (-206, 8), (-212, -44), (-196, -92), (-158, -116), (-112, -130)]


def spline(P, closed=False, step=2.0):
    """A line through the points (centripetal Catmull-Rom: no loops, no overshoot at uneven steps), `step` metres apart."""
    n = len(P)
    if closed: Q = [P[i % n] for i in range(-1, n + 2)]
    else: Q = [(2 * P[0][0] - P[1][0], 2 * P[0][1] - P[1][1])] + list(P) + [(2 * P[-1][0] - P[-2][0], 2 * P[-1][1] - P[-2][1])]
    out = []
    for i in range(1, len(Q) - 2):
        p0, p1, p2, p3 = Q[i - 1:i + 3]
        t = [0.0]
        for a, b in ((p0, p1), (p1, p2), (p2, p3)): t.append(t[-1] + max(math.dist(a, b), 1e-6) ** 0.5)
        k = max(1, round(math.dist(p1, p2) / step))
        for j in range(k):
            u = t[1] + (t[2] - t[1]) * j / k
            def mix(a, b, ta, tb): return tuple(a[q] + (b[q] - a[q]) * (u - ta) / (tb - ta) for q in (0, 1))
            A1, A2, A3 = mix(p0, p1, t[0], t[1]), mix(p1, p2, t[1], t[2]), mix(p2, p3, t[2], t[3])
            B1, B2 = mix(A1, A2, t[0], t[2]), mix(A2, A3, t[1], t[3])
            out.append(mix(B1, B2, t[1], t[2]))
    if not closed: out.append(tuple(map(float, P[-1])))
    return out


def seg_dist(p, a, b):
    d = (b[0] - a[0], b[1] - a[1]); q = d[0] * d[0] + d[1] * d[1]
    t = max(0.0, min(1.0, ((p[0] - a[0]) * d[0] + (p[1] - a[1]) * d[1]) / q)) if q > 0 else 0.0
    return math.hypot(p[0] - a[0] - d[0] * t, p[1] - a[1] - d[1] * t)


class Near:
    """How far a point is from a set of lines, each with its half width: distance - half (cells of 16 m, exact within `reach`)."""
    def __init__(s, lines, reach=40.0, cell=16.0):
        s.c = cell; s.reach = reach; s.G = {}
        for P, H in lines:
            for i in range(len(P) - 1):
                a, b, ha, hb = P[i], P[i + 1], H[i], H[i + 1]
                far = reach + max(ha, hb)
                for x in range(int((min(a[0], b[0]) - far) // cell), int((max(a[0], b[0]) + far) // cell) + 1):
                    for z in range(int((min(a[1], b[1]) - far) // cell), int((max(a[1], b[1]) + far) // cell) + 1):
                        m = ((x + 0.5) * cell, (z + 0.5) * cell)
                        if seg_dist(m, a, b) < reach + cell * 0.71 + max(ha, hb): s.G.setdefault((x, z), []).append((a, b, ha, hb))
    def __call__(s, p):
        m = s.reach
        for a, b, ha, hb in s.G.get((int(p[0] // s.c), int(p[1] // s.c)), ()):
            m = min(m, seg_dist(p, a, b) - 0.5 * (ha + hb))
        return m


def area(P):
    """Of a closed line, with a sign: more than nothing when it goes round as highmill_lib.rounded does (from the south by the east)."""
    return 0.5 * sum(a[1] * b[0] - a[0] * b[1] for a, b in zip(P, P[1:] + P[:1]))


def inside(P, p):
    """Whether p is inside a closed line."""
    c = False; n = len(P); x, z = p
    for i in range(n):
        a, b = P[i], P[(i + 1) % n]
        if (a[1] > z) != (b[1] > z) and x < a[0] + (z - a[1]) / (b[1] - a[1]) * (b[0] - a[0]): c = not c
    return c


def ways(folder=None):
    """The streets as they lie (roads.ways): name -> (points (x, y, z), half widths)."""
    out = {}; cur = None
    for l in open(os.path.join(folder or OUT, 'roads.ways')):
        w = l.split()
        if not w: continue
        if w[0] == 'road': cur = out[w[1]] = ([], [])
        elif w[0] == 'p' and cur: cur[0].append((float(w[1]), float(w[2]), float(w[3]))); cur[1].append(float(w[4]))
    return out


def streets():
    """highmill.roads, from the lines above."""
    def via(P):
        t = ['%.1f %.1f' % p for p in P]
        return '\n'.join('  via  ' + '  '.join(t[i:i + 6]) for i in range(0, len(t), 6))
    s = '''# HIGHMILL'S STREETS (what these lines are: docs/systems/hosting-a-sector.md "Its roads"). Metres from the middle of the first square:
# x east, z south. Written by `tools/planet/make_highmill.py streets` from the plan (highmill_plan.py); made into roads by
# `vibe_sectors roads assets/sectors/highmill`; then `make_highmill.py ground nav`: the paving is cut round them.

meets ../city-old-mill/26        # the road from home and the mill's hill lie there already
meets ../old-mill

# the winding street round the city
road ring
  loop
%s
  width 9
  cars 12 limit 40
  marks both
  wear none

# the avenue: from the road that comes from home (it joins that road at its height)
road avenue
%s
  width 8
  marks both
  wear none

# between the square and the houses with the passage
road cross
%s
  width 8
  marks both
  wear none

# south: where the road to Brook Farm begins (`vibe_sectors link assets/sectors highmill:south:last brook-farm`)
road south
%s
  width 8
  marks both
  wear used
''' % (via(spline(LOOP, True, 9.0)), via(spline(AVENUE, False, 6.0)), via(spline(CROSS, False, 9.0)), via(spline(SOUTH, False, 8.0)))
    open(os.path.join(OUT, 'highmill.roads'), 'w', newline='\n').write(s)
    print('streets    highmill.roads')


def between(path, a, b, text):
    """A file's lines between two marks, made again."""
    s = open(path).read(); i = s.index(a) + len(a); i = s.index('\n', i) + 1; j = s.index(b, i)
    open(path, 'w', newline='\n').write(s[:i] + text + s[j:])


def write_plots():
    """The plots of place.pkg, and in highmill.places the outline of the levelled ground: the paving's edge and a few metres, in strips."""
    t = ''.join('plot %-8s %d %d %d  %.0f 0 %.0f %d\n' % (n, m, c, q, x, z, i + 1) for i, (n, (x, z), m, c, q, _) in enumerate(PLOTS))
    t += ''.join('plot %-8s 0 0 %d  %.1f %.1f %.1f %d\n' % (n, q, x, y, z, len(PLOTS) + i + 1) for i, (n, (x, y, z), q) in enumerate(HANG))
    between(os.path.join(OUT, 'place.pkg'), '# --- the plots', '# --- to here (plots)', t)
    E = spline(EDGE, True); z0 = min(p[1] for p in E); z1 = max(p[1] for p in E); m = 60; h = (z1 - z0) / m; rows = []
    for i in range(m):
        a, b = z0 + i * h, z0 + (i + 1) * h; X = [p[0] for p in E if a - 1.5 <= p[1] <= b + 1.5]; r = [a, b, min(X) - 2, max(X) + 2]
        if rows and abs(rows[-1][2] - r[2]) < 6 and abs(rows[-1][3] - r[3]) < 6: rows[-1][1] = b; rows[-1][2] = min(rows[-1][2], r[2]); rows[-1][3] = max(rows[-1][3], r[3])
        else: rows.append(r)
    n = len(rows); t = ''.join('  shape rect %.0f %.0f %.0f %.0f\n' % (-22700 + r[2], -2257 + r[0], -22700 + r[3], -2257 + r[1]) for r in rows)
    between(os.path.join(OUT, 'highmill.places'), '# --- the outline', '# --- to here (outline)', t)
    print('plots      %d, screens %d, the outline %d strips' % (len(PLOTS), len(HANG), n))

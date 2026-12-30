# NEO CITY'S TRAIN (docs/systems/highmill.md "The train"): a line on piers, once round through all four quarters - past the towers of the valley, over the lakes, along the lantern
# streets, over the road from home and through the park on the Heights - and from the lakes out over the country to the airport, where it goes under the ground, and back. Seven stops, seven
# trains of three cars, all on one closed track. Four places: assets/sectors/neo-line (the trains, the platforms' doors, who waits there), neo-viaduct (the line through the city),
# neo-rail (two tracks side by side over the country) and neo-metro (what lies under the airport: tools/planet/neo_metro.py).
#   python tools/planet/neo_line.py check      its bends, how steep it is, and what stands in its way (every box of every sidecar of the city)
#   python tools/planet/neo_line.py            makes it
# Everything in the city's frame: metres from the middle of the first square, x east, z south, y over the valley's streets. The trains follow the clock alone
# (sector_logic.h `track`): no rule runs for them, and every machine of a game sees them in the same place.
import glob, math, os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, poly, move, solid, cyl, part
import highmill_plan as plan, highmill_neon as neon, highmill_street as street, highmill_air as air
import neo_plan as neo, neo_train as train

ID = 'neo-line'
OUT = os.path.join(neo.ROOT, 'assets', 'sectors', ID)
MID = (60.0, -130.0)                                        # where the viaduct's place stands
OWN = (-360.0, 1140.0)                                      # ... and the trains' own: between the city and the airport
COUNTRY = (-560.0, 1500.0)
UNDER = {'airport': 1, 'airport2': -1}                      # (the platform under the airport, its two sides: neo_metro.py)
SPEED, WAIT, CAR, TRAINS = 13.0, 20, 11.6, 7                # m/s; s at a station; m from car to car; how many go round
FAST, SLOW = 26.0, 8.0                                      # m/s over the country; round the loop under the airport
PHASE = 0.10                                              # their clock's offset, of the time between two of them: the film's camera meets one (tools/video/moves_cut.py neo_city)
AIR = (-970.0, 9.94, 2657.0)                                # the airport's quarter (neo_plan.py Airport): its middle in the city's frame
LAKES = (10.0, 458.0, 9.0)
# Out of the city and over the country: the middle between the two tracks, with the radius of each bend; the one out lies to the left of the one back, seen the way out (TWIN m either side).
# West of the lakes the hills round the city are lowest: there it climbs over them, and then it flies over the valleys. Under the airport the two part (APART).
ROUTE = [(-12, 455.8), (-50, 455.8, 130), (-135, 468.0, 130), (-318, 468.0, 165), (-981.0, 1800, 450), (-981.0, 2477)]
TWIN, APART = 2.2, 6.6
RISE = [(-12, 455.8, 9.0), (-30, 455.8, 9.0), (-184, 468, 22.6), (-232, 468, 22.6), (-420, 660, 20.0), (-700, 1230, 17.0), (-940, 1740, 15.6), (-981, 2150, 13.6), (-981, 2215, 13.0), (-981, 2454, 4.5), (-981, 2477, 4.25)]      # how high the rails lie on the way: x, z, y
PORTAL, HALL = -202.0, 33.0                                 # in the airport's frame: where they go in; the hall reaches so far north and south of its middle
# x, z, how high the rails lie; a station's name where one is (its middle). (From (62, 375) to (-66, 392) it goes out to the airport now: line().)
LINE = [
    (143, -78, 9.4), (141, -45, 9), (141, 8, 9, 'east'), (141, 62, 9), (142, 100, 9), (148, 140, 9), (149, 175, 9), (143, 212, 9), (122, 250, 9), (92, 281, 9), (68, 308, 9), (58, 340, 9),
    (62, 375, 9), (64, 408, 9), (54, 438, 9), (30, 455, 9), (0, 458, 9, 'lakes'), (-30, 455, 9), (-54, 438, 9), (-66, 408, 9), (-66, 375, 9), (-74, 338, 9), (-93, 305, 9), (-120, 272, 9), (-143, 236, 9), (-154, 200, 9),
    (-154, 165, 9), (-148, 130, 9), (-143, 96, 9), (-142, 70, 9), (-142, 38, 9, 'west'), (-142, 0, 9), (-141, -38, 9), (-136, -78, 9.6), (-121, -120, 10.6), (-107, -155, 11.6), (-99, -195, 12.6), (-90, -235, 15.2), (-72, -272, 16.6), (-60, -312, 15.8),
    (-68, -355, 14), (-82, -400, 12), (-90, -450, 12.4), (-101, -500, 10.0), (-122, -540, 7.6), (-140, -574, 5.6), (-146, -602, 5.5), (-146, -632, 5.5, 'lanterns'), (-146, -664, 5.9), (-145, -694, 7.6), (-134, -721, 10.0), (-110, -735, 12.6), (-76, -737, 15.6), (-48, -718, 18.6),
    (-30, -684, 22.2), (-20, -640, 25.4), (-13, -594, 28.8), (-5, -552, 32), (14, -520, 34.8), (46, -505, 35), (84, -502, 34.4), (122, -504, 33.6), (164, -510, 33), (204, -512, 33), (242, -510, 33), (272, -504, 33), (293, -486, 33), (299, -455, 33, 'heights'),
    (298, -424, 33), (287, -400, 33), (264, -386, 33), (243, -372, 32.8), (235, -348, 31.6), (234, -312, 28.4), (231, -272, 24.6), (222, -232, 20.6), (205, -192, 16.6), (182, -154, 13), (160, -114, 10.4)]
EDGE_X = -178.0                                            # west of here it is the country's
SIDE = {'east': 1, 'lakes': -1, 'airport': -1, 'airport2': -1, 'west': 1, 'lanterns': 1, 'heights': -1}      # where the platform lies: 1 to the left of the way it drives, -1 to the right
ground_ = None


# ------------------------------------------------------------------------------------------------ the line
def round_city(step=2.0):
    """The line as it went before there was an airport: once round the city."""
    P = [(p[0], p[1]) for p in LINE]; Q = plan.spline(P, True, 1.0); S = [0.0]
    for a, b in zip(Q, Q[1:] + Q[:1]): S.append(S[-1] + math.dist(a, b))
    L = S[-1]; n = round(L / step); out = []; j = 0
    for i in range(n):
        s = L * i / n
        while S[j + 1] < s: j += 1
        t = (s - S[j]) / (S[j + 1] - S[j]); a, b = Q[j], Q[(j + 1) % len(Q)]; out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    at = [min(range(n), key=lambda i: math.dist(out[i], p)) for p in P]
    Y = [0.0] * n
    for k, i in enumerate(at):
        e = at[(k + 1) % len(at)]; m = (e - i) % n
        for q in range(m): Y[(i + q) % n] = LINE[k][2] + (LINE[(k + 1) % len(LINE)][2] - LINE[k][2]) * q / m
    level = {i: LINE[k][2] for k, i in enumerate(at) if len(LINE[k]) > 3}
    for _ in range(3): Y = [sum(Y[(i + d) % n] for d in range(-7, 8)) / 15.0 for i in range(n)]
    for i, y in level.items():                              # (a station is level, and what leads to it runs into that)
        for d in range(-19, 20): w = min(1.0, max(0.0, (19 - abs(d)) / 8.0)); w = w * w * (3 - 2 * w); q = (i + d) % n; Y[q] = Y[q] * (1 - w) + y * w
    return [(x, y, z) for (x, z), y in zip(out, Y)], {LINE[k][3]: i for k, i in enumerate(at) if len(LINE[k]) > 3}


def bends(C, step=1.0):
    """A way of straight lines with a round bend at each corner (x, z, radius): points about `step` metres apart."""
    out = [C[0][:2]]
    def go(q):
        a = out[-1]; k = max(1, round(math.dist(a, q) / step)); out.extend((a[0] + (q[0] - a[0]) * i / k, a[1] + (q[1] - a[1]) * i / k) for i in range(1, k + 1))
    for a, c, b in zip(C, C[1:], C[2:]):
        u, v = [(c[k] - a[k]) / math.dist(a[:2], c[:2]) for k in (0, 1)], [(b[k] - c[k]) / math.dist(b[:2], c[:2]) for k in (0, 1)]
        turn = math.atan2(u[0] * v[1] - u[1] * v[0], u[0] * v[0] + u[1] * v[1]); r = c[2]; t = r * math.tan(abs(turn) / 2); s = 1 if turn > 0 else -1; m = max(2, round(r * abs(turn) / step)); o = (c[0] - u[0] * t, c[1] - u[1] * t); go(o)
        for i in range(1, m + 1):
            w = abs(turn) * i / m; f, h = r * math.sin(w), s * r * (1 - math.cos(w)); out.append((o[0] + u[0] * f - u[1] * h, o[1] + u[1] * f + u[0] * h))
    go(C[-1][:2]); return out


def beside(P, d):
    """The line `d(p)` metres to the left of the way P goes; what else its points hold goes along."""
    out = []
    for i, p in enumerate(P):
        a, b = P[max(i - 1, 0)], P[min(i + 1, len(P) - 1)]; l = math.dist(a[:2], b[:2]); q = d(p); out.append((p[0] + (b[1] - a[1]) / l * q, p[1] - (b[0] - a[0]) / l * q, *p[2:]))
    return out


_middle = None
def middle():
    """The middle between the two tracks over the country: x, z and how high the rails lie."""
    global _middle
    if _middle: return _middle
    C = bends(ROUTE); S = [0.0]
    for a, b in zip(C, C[1:]): S.append(S[-1] + math.dist(a, b))
    K_ = [(S[min(range(len(C)), key=lambda i: math.dist(C[i], (x, z)))], y) for x, z, y in RISE]
    def h(s):
        for (a, p), (b, q) in zip(K_, K_[1:]):
            if s <= b: return p + (q - p) * min(1.0, max(0.0, (s - a) / (b - a)))
        return K_[-1][1]
    H = [h(s) for s in S]
    for _ in range(3): V = [H[0]] * 10 + H + [H[-1]] * 10; H = [sum(V[i:i + 21]) / 21 for i in range(len(H))]
    _middle = [(x, z, y) for (x, z), y in zip(C, H)]; return _middle


_line = None
def line(step=2.0):
    """The line as points about `step` metres apart: x, y, z; the index of each station's middle; and the step."""
    global _line
    if _line: return _line
    P, at = round_city(step); n = len(P); near_ = lambda q: min(range(n), key=lambda i: math.dist(P[i][::2], q)); a, b = near_((-66, 392)), near_((62, 375)); A, B = P[a], P[b]
    u = (B[0] - P[b - 3][0], B[2] - P[b - 3][2]); w = (P[a + 3][0] - A[0], P[a + 3][2] - A[2]); X, Y, Z = AIR; low = Y - 7.42
    apart = lambda z: TWIN + (APART - TWIN) * (lambda t: t * t * (3 - 2 * t))(min(1.0, max(0.0, (z - Z + 180.0) / 140.0)))
    C = middle(); z0, y0 = C[-1][1:]; C = C + [(X - 11.0, z0 + k, max(low, y0 + (low - y0) * k / (Z - 40 - z0))) for k in range(1, round(Z + 28 - z0) + 1)]
    out = [(*p, B[1]) for p in bends([(B[0], B[2]), (B[0] + u[0] / u[1] * (LAKES[1] - B[2]), LAKES[1], 35), (-11.0, LAKES[1])])]
    far = beside(C, lambda p: apart(p[1])) + [(X + x, Z + z, low) for x, z in bends([(-4.4, 28), (-4.4, 132, 27), (-60, 132, 27), (-60, 88, 40), (-17.6, 45.6, 40), (-17.6, 28)])]
    back = beside(C, lambda p: -apart(p[1]))[::-1]; k = next(i for i, p in enumerate(back) if p[0] > -116 and p[1] < 600); p, q = back[k], back[k + 6]; back = back[:k + 1]
    # (where the way it comes meets the old line's, prolonged)
    d = (q[0] - p[0], q[1] - p[1]); s = ((A[0] - p[0]) * w[1] - (A[2] - p[1]) * w[0]) / (d[0] * w[1] - d[1] * w[0]); home = bends([p[:2], (p[0] + d[0] * s, p[1] + d[1] * s, 42), (A[0], A[2])]); m = len(home) - 1
    home = [(x, z, p[2] + (A[1] - p[2]) * i / m) for i, (x, z) in enumerate(home)]
    Q = []
    for p in out + far + back + home:
        if not Q or math.dist(Q[-1][:2], p[:2]) > 0.05: Q.append(p)
    # as even as the rest of it
    S = [0.0]
    for p, q in zip(Q, Q[1:]): S.append(S[-1] + math.dist(p[:2], q[:2]))
    m = round(S[-1] / step); new = []; j = 0
    for i in range(1, m):
        s = S[-1] * i / m
        while S[j + 1] < s: j += 1
        t = (s - S[j]) / (S[j + 1] - S[j]); new.append([Q[j][k] + (Q[j + 1][k] - Q[j][k]) * t for k in range(3)])
    keep = P[a:] + P[:b + 1]; full = keep + [(p[0], p[2], p[1]) for p in new]; N = len(full); Y = [p[1] for p in full]
    for _ in range(3): Y = [sum(Y[(i + e) % N] for e in range(-4, 5)) / 9.0 if i >= len(keep) - 4 or i < 8 else y for i, y in enumerate(Y)]
    full = [(p[0], y, p[2]) for p, y in zip(full, Y)]; where = {k: (i - a) % n for k, i in at.items() if k != 'lakes'}
    for name, q in (('lakes', LAKES[:2]), ('airport', (X - 4.4, Z)), ('airport2', (X - 17.6, Z))): where[name] = min(range(len(full)), key=lambda i: math.dist(full[i][::2], q))
    _line = full, dict(sorted(where.items(), key=lambda kv: kv[1])), step
    return _line


def part_of(i):
    """Whose a point of the line is: the city's, the country's, or the airport's (under the ground)."""
    x, _, z = points()[i % len(points())]; return 'metro' if z > AIR[2] + PORTAL else 'rail' if z > 540.0 or x < EDGE_X else 'city'


def runs(which):
    """The stretches of the line that are `which` (part_of): from point to point."""
    n = len(points()); W = [part_of(i) == which for i in range(n)]; out = []
    if all(W): return [(0, n)]
    s = next(i for i in range(n) if not W[i]); i = s
    while i < s + n:
        if W[i % n]:
            j = i
            while W[j % n]: j += 1
            out.append((i, j)); i = j
        else: i += 1
    return out


def points(): return line()[0]


def overhead(x, z, top):
    """Whether something so high would stand in the train's way (for the trees of the quarters' grounds)."""
    return any(abs(p[0] - x) < 6 and abs(p[2] - z) < 6 and math.hypot(p[0] - x, p[2] - z) < 4.2 and top > p[1] - 2.0 for p in points() if p[2] < AIR[2] + PORTAL)      # (not where it goes under the ground)


def aside(x, z):
    """How far from the line's middle, seen from above (for the lamps: one right beside a pier burns it white)."""
    return min(math.hypot(p[0] - x, p[2] - z) for p in points() if p[2] < AIR[2] + PORTAL)


def way(i):
    P = points(); a, b = P[(i - 2) % len(P)], P[(i + 2) % len(P)]; l = math.hypot(b[0] - a[0], b[2] - a[2]); return (b[0] - a[0]) / l, (b[2] - a[2]) / l


# ------------------------------------------------------------------------------------------------ what there is round it
def inside(p, E):
    c = False
    for a, b in zip(E, E[1:] + E[:1]):
        if (a[1] > p[1]) != (b[1] > p[1]) and p[0] < (b[0] - a[0]) * (p[1] - a[1]) / (b[1] - a[1]) + a[0]: c = not c
    return c


class Round:
    def __init__(s):
        s.edges = [(0.0, plan.spline(plan.EDGE, True, 4.0))] + [(q.at[1], [(q.at[0] + p[0], q.at[2] + p[1]) for p in plan.spline(q.edge, True, 4.0)]) for q in neo.QUARTERS.values()]
        s.ways = []                                         # streets and roads: a, b, height, half
        for f, o in [(plan.OUT, (0, 0, 0))] + [(q.folder, q.at) for q in neo.QUARTERS.values()]: s.road(f, 'roads.ways', o)
        for d in glob.glob(os.path.join(neo.ROOT, 'assets', 'sectors', 'city-old-mill', '*')) + [os.path.join(neo.ROOT, 'assets', 'sectors', 'old-mill')]:
            f = [f for f in glob.glob(os.path.join(d, '*.places'))][0]; at = next(l.split() for l in open(f) if l.split()[:1] == ['at'])
            s.road(d, 'roads.ways', (float(at[1]) - neo.CITY[0], float(at[2]) - neo.CITY[1], float(at[3]) - neo.CITY[2]))
        t = subprocess.run([neo_tool(), 'land', os.path.join(neo.ROOT, 'assets/sectors/highmill'), '1700', '20'], cwd=neo.ROOT, capture_output=True, text=True).stdout
        rows = [l for l in t.splitlines() if l.strip() and 'INFO' not in l]; s.X = [float(v) for v in rows[0].split()[3:]]
        s.H = [[0.0 if v == '~' else float(v) for v in re.findall(r'-?\d+\.\d|~', l)[-len(s.X):]] for l in rows[1:]]
        s.boxes = []                                        # everything solid in the city: lo, hi, whose
        for f, o in [(plan.OUT, (0, 0, 0))] + [(q.folder, q.at) for q in neo.QUARTERS.values()]:
            cols = {}
            for l in open(os.path.join(f, 'place.pkg')):
                w = l.split()
                if w[:1] == ['design']: cols[w[1]] = w[w.index('col') + 1].replace('pkg:neo_kit/', neo.KIT + '/')
                if w[:1] == ['plot'] and w[1] in cols: s.read(cols[w[1]] if os.path.isabs(cols[w[1]]) else os.path.join(f, cols[w[1]]), int(w[2]), int(w[4]), [float(v) + o[i] for i, v in enumerate(w[5:8])], w[1])
            s.read(os.path.join(f, 'ground.col'), 0, 0, o, 'ground of ' + os.path.basename(f))

    def road(s, folder, name, o):
        f = os.path.join(folder, name); half = 4.0; P = []
        if not os.path.exists(f): return
        for l in list(open(f)) + ['way']:
            w = l.split()
            if w[:1] == ['p']: P.append((float(w[1]) + o[0], float(w[2]) + o[1], float(w[3]) + o[2], float(w[4]) if len(w) > 4 and re.match(r'^[\d.]+$', w[4]) else half))
            elif P: s.ways += [(a, b) for a, b in zip(P, P[1:]) if abs(a[0]) < 900 and abs(a[2]) < 1200]; P = []

    def read(s, f, mirror, turn, at, who):
        c, n = [(1, 0), (0, 1), (-1, 0), (0, -1)][turn % 4]
        for l in open(f):
            w = l.split()
            if w[:1] != ['box']: continue
            v = list(map(float, w[1:7])); q = []
            for x, z in ((v[0], v[2]), (v[3], v[5])): x = -x if mirror else x; q.append((c * x + n * z + at[0], -n * x + c * z + at[2]))
            s.boxes.append(((min(q[0][0], q[1][0]), v[1] + at[1], min(q[0][1], q[1][1])), (max(q[0][0], q[1][0]), v[4] + at[1], max(q[0][1], q[1][1])), who))

    def ground(s, x, z):
        for y, E in s.edges:
            if inside((x, z), E): return y
        i, j = (x - s.X[0]) / 20.0, (z - s.X[0]) / 20.0; a, b = int(i), int(j); u, v = i - a, j - b; H = s.H
        return (H[b][a] * (1 - u) + H[b][a + 1] * u) * (1 - v) + (H[b + 1][a] * (1 - u) + H[b + 1][a + 1] * u) * v

    def street(s, x, z):
        """The nearest street: how far from its kerb, and how high it lies."""
        best = (1e9, 0.0)
        for a, b in s.ways:
            if abs(a[0] - x) > 40 or abs(a[2] - z) > 40: continue
            dx, dz = b[0] - a[0], b[2] - a[2]; l = dx * dx + dz * dz
            if l < 1e-9: continue
            t = min(1.0, max(0.0, ((x - a[0]) * dx + (z - a[2]) * dz) / l)); d = math.hypot(a[0] + dx * t - x, a[2] + dz * t - z) - a[3]
            if d < best[0]: best = (d, a[1] + (b[1] - a[1]) * t)
        return best

    def hit(s, x0, y0, z0, x1, y1, z1): return next((w for lo, hi, w in s.boxes if lo[0] < x1 and hi[0] > x0 and lo[1] < y1 and hi[1] > y0 and lo[2] < z1 and hi[2] > z0), None)


def neo_tool(): return next(p for p in (os.path.join(neo.ROOT, b, 'vibe_sectors.exe') for b in ('build_snowedge', 'build')) if os.path.exists(p))


# ------------------------------------------------------------------------------------------------ piers: where they can stand
def piers(R):
    P, at, step = line(); n = len(P); out = []; (i, end), = runs('city')
    def free(i):
        x, y, z = P[i % n]
        if both(x, z): return False
        return R.street(x, z)[0] > 1.5 and not R.hit(x - 1.0, R.ground(x, z) + 0.02, z - 1.0, x + 1.0, y - 1.6, z + 1.0)
    while i < end:
        for d in [0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6, 6]:
            if i + d < end and free(i + d): out.append((i + d) % n); i += d; break
        i += round(26 / step)
    return sorted(set(out))


_feet = None
def pier_near(x, z, e):
    """Whether a pier stands within `e` metres of there (for the ways of who walks under the line)."""
    global _feet
    if _feet is None: R = Round(); N = land(); P = points(); _feet = [(P[i][0], P[i][2], 0.75) for i in piers(R)] + [(t[0], t[1], 1.70) for t in twins(R, lambda x, z: ground(R, N, x, z))]
    return any(abs(a - x) < r + e and abs(b - z) < r + e and math.hypot(a - x, b - z) < r + e for a, b, r in _feet)


# ------------------------------------------------------------------------------------------------ the viaduct
def ribbon(g, i0, i1, k, a, b, up=None):
    """A strip along the line between two points of its cross-section (to the left of the way, over the rails); its front lies to the left of a -> b, as one looks along the line."""
    P = points(); n = len(P); i = i0
    while i < i1:
        j = min(i + k, i1); q = []
        for m in (i, j): (dx, dz), p = way(m % n), P[m % n]; q.append([(p[0] + dz * s, p[1] + h, p[2] - dx * s) for s, h in (a, b)])
        (dx, dz) = way((i + j) // 2 % n); f = (-dz * (b[1] - a[1]), b[0] - a[0], dx * (b[1] - a[1]))
        poly(g, [q[0][0], q[1][0], q[1][1], q[0][1]], f); i = j


def deck(which):
    """A trough of pale concrete, narrow underneath: the two strips the wheels run on, a guide rail between them, a line of light along either side."""
    for i0, i1 in runs(which): trough(i0, i1)


def trough(i0, i1):
    k = (4, 4, 12)[K.LOD]; r = lambda g, a, b, kk=k: ribbon(g, i0, i1, kk, a, b); n = len(points())
    for s in (1, -1):
        e = lambda a, b: (a, b) if s > 0 else ((b[0], b[1]), (a[0], a[1]))
        f = lambda g, a, b: r(g, *e((s * a[0], a[1]), (s * b[0], b[1])))
        f('beam', (1.62, 0.38), (1.62, -0.45)); f('stone', (1.62, -0.45), (0.85, -1.40))
        if K.LOD < 2:
            f('beam', (1.42, 0.38), (1.62, 0.38)); f('stone', (1.42, 0.02), (1.42, 0.38)); ribbon('neon_c' if s > 0 else 'neon_v', i0, i1, k, *e((s * 1.635, -0.05), (s * 1.635, -0.13)))
            f('band_l', (0.60, 0.07), (1.12, 0.07)); f('stone', (0.60, 0.0), (0.60, 0.07))
    r('metal_d', (-1.42, 0.02), (1.42, 0.02)); r('stone', (0.85, -1.40), (-0.85, -1.40))
    if K.LOD == 0:
        r('metal_l', (-0.09, 0.22), (0.09, 0.22)); r('metal_l', (0.09, 0.22), (0.09, 0.02)); r('metal_l', (-0.09, 0.02), (-0.09, 0.22))
        P = points()
        for i in range(i0, i1, 2): a, b = P[i % n], P[(i + 2) % n]; solid((min(a[0], b[0]) - 1.2, min(a[1], b[1]) - 1.4, min(a[2], b[2]) - 1.2), (max(a[0], b[0]) + 1.2, max(a[1], b[1]) + 0.05, max(a[2], b[2]) + 1.2))


def pier(R, i):
    P = points(); x, y, z = P[i]; dx, dz = way(i); g = R.ground(x, z)
    if K.LOD == 2: box('pier', (x - 0.55, g - 2.0, z - 0.55), (x + 0.55, y - 1.4, z + 0.55)); return
    with move(x, 0, z, math.degrees(math.atan2(-dz, dx))):
        s = 14 if K.LOD == 0 else 6; cyl('pier', (0, g - 2.5, 0), (0, y - 2.5, 0), 0.62, s, 0.50, caps=False); cyl('pier', (0, y - 2.5, 0), (0, y - 1.55, 0), 0.50, s, 0.95, caps=False); box('stone', (-0.7, y - 1.60, -1.05), (0.7, y - 1.38, 1.05))
        if K.LOD == 0: cyl('neon_c', (0, y - 2.62, 0), (0, y - 2.54, 0), 0.545, s, caps=False); cyl('metal_d', (0, g, 0), (0, g + 0.30, 0), 0.70, s, 0.66); solid((-0.6, g, -0.6), (0.6, y - 1.4, 0.6))


# ------------------------------------------------------------------------------------------------ over the country
SPAN = 36.0
SEA = 20.9                                                  # (that tool counts from the sea, which lies so high: tools/planet/sectors_main.cpp kWl)
def land():
    """The land over the country, a height every 10 m (home coordinates): what the piers stand on. Asked once (`vibe_sectors heights`), kept beside the build."""
    X, Z = [p[0] + neo.CITY[0] for p in middle()], [p[1] + neo.CITY[2] for p in middle()]; w = [math.floor(min(X) / 10) * 10 - 60, math.floor(min(Z) / 10) * 10 - 60, math.ceil(max(X) / 10) * 10 + 60, math.ceil(max(Z) / 10) * 10 + 60]
    f = os.path.join(neo.ROOT, 'build', 'neo_rail_%d_%d_%d_%d.txt' % tuple(w))
    if not os.path.exists(f):
        t = subprocess.run([neo_tool(), 'heights'] + [str(v) for v in w] + ['10'], cwd=neo.ROOT, capture_output=True, text=True).stdout; os.makedirs(os.path.dirname(f), exist_ok=True); open(f, 'w').write(t)
    H = [list(map(float, l.split())) for l in open(f) if re.match(r'^[-\d. ]+$', l.strip() or 'x')]
    def at(x, z):
        i, j = (x + neo.CITY[0] - w[0]) / 10, (z + neo.CITY[2] - w[1]) / 10; a, b = int(i), int(j); u, v = i - a, j - b
        return (H[b][a] * (1 - u) + H[b][a + 1] * u) * (1 - v) + (H[b + 1][a] * (1 - u) + H[b + 1][a + 1] * u) * v + SEA - neo.CITY[1]
    return at


def ground(R, N, x, z):
    """The land anywhere on the way: round the city with its quarters and hills as they were made, beyond as it is by nature."""
    return R.ground(x, z) if abs(x) < 760 and abs(z) < 760 else N(x, z)


def both(x, z): return x < -112.0 and 440.0 < z < 500.0 or x < EDGE_X      # (where the two tracks lie side by side: one pier for both)


def twins(R, ground):
    """Where the piers under both tracks stand: x, z, the way there, the rails' height."""
    C = middle(); I = [i for i, p in enumerate(C) if both(p[0], p[1]) and p[1] < AIR[2] + PORTAL - 9]; L = I[-1] - I[0]; k = round(L / SPAN); out = []
    for j in range(k + 1):
        for e in (0, 2, -2, 4, -4, 6, -6, 8, -8, 10, -10):
            i = min(max(I[0] + round(L * j / k) + e, 2), len(C) - 3); x, z, y = C[i]
            if x < -400 or R.street(x, z)[0] > 2.6 and not R.hit(x - 2.0, ground(x, z) + 0.02, z - 2.0, x + 2.0, y - 1.6, z + 2.0): break
        a, b = C[i - 2], C[i + 2]; l = math.dist(a[:2], b[:2]); out.append((x, z, (b[0] - a[0]) / l, (b[1] - a[1]) / l, y))
    return [p for p in out if p[4] - 1.4 - ground(p[0], p[1]) > 1.2]      # (over the crest it lies on the ground)


def calyx(ground, x, z, dx, dz, y):
    """A pier for both tracks: a blade of concrete that opens upward like a flower's cup, a beam in it under the two troughs."""
    g = ground(x, z); top = y - 1.40; low = g - 2.5; H = top - g; m, R = ((28, 11), (10, 6), (4, 3))[K.LOD]; w0 = 1.15 + 0.020 * H; d0 = 0.62 + 0.010 * H
    def at(t, a):
        h = top - 7.5 * (1 - t) if H > 9.5 else low + (top - low) * t; q = max(0.0, t); f = q ** 2.6; w = w0 + (3.55 - w0) * f; d = d0 + (0.95 - d0) * f; c, s = math.cos(a), math.sin(a); e = 0.72; u, v = math.copysign(abs(c) ** e, c) * w, math.copysign(abs(s) ** e, s) * d
        return (x - dz * u + dx * v, h, z + dx * u + dz * v)
    T = [i / R for i in range(R + 1)]
    def nn(t, a):                                           # (round, not fluted: a normal a corner)
        t0, t1 = max(0.0, t - 0.03), min(1.0, t + 0.03); p, q = at(t, a - 0.06), at(t, a + 0.06); r, s = at(t0, a), at(t1, a); n = K.norm(K.cross(K.sub(q, p), K.sub(s, r))); return n if n[0] * (at(t, a)[0] - x) + n[2] * (at(t, a)[2] - z) > 0 else K.mul(n, -1)
    def skin(A, B, C, D, na, nb, nc, nd):
        for (p, q, r), (u, v, w) in (((A, B, C), (na, nb, nc)), ((A, C, D), (na, nc, nd))):
            f = K.cross(K.sub(q, p), K.sub(r, p)); K.tri('pier', *((p, q, r) if K.dot(f, u) + K.dot(f, w) > 0 else (p, r, q)), (u, v, w) if K.dot(f, u) + K.dot(f, w) > 0 else (u, w, v))
    for i in range(m):
        a, b = math.tau * i / m, math.tau * (i + 1) / m; o = lambda t: (at(t, 0.5 * (a + b))[0] - x, 0, at(t, 0.5 * (a + b))[2] - z)
        if H > 9.5: p, q = at(0, a), at(0, b); skin((p[0], low, p[2]), (q[0], low, q[2]), q, p, nn(0, a), nn(0, b), nn(0, b), nn(0, a))
        for t0, t1 in zip(T, T[1:]): skin(at(t0, a), at(t0, b), at(t1, b), at(t1, a), nn(t0, a), nn(t0, b), nn(t1, b), nn(t1, a))
        poly('stone', [(x, top, z), at(1, a), at(1, b)], (0, 1, 0))
    if K.LOD < 2:                                         # (a thread of light up either edge of the cup)
        for s, n in ((0.0, 'neon_c'), (math.pi, 'neon_v')):
            for t0, t1 in zip(T, T[1:]):
                p, q = at(t0, s), at(t1, s); o = (p[0] - x, 0, p[2] - z); l = math.hypot(o[0], o[2]); o = (o[0] / l, 0, o[2] / l); f = lambda r, k: (r[0] + o[0] * 0.02 + dx * k, r[1], r[2] + o[2] * 0.02 + dz * k); poly(n, [f(p, -0.05), f(p, 0.05), f(q, 0.05), f(q, -0.05)], o)
    if K.LOD == 0: solid((x - w0, low, z - w0), (x + w0, top - 3, z + w0))


# ------------------------------------------------------------------------------------------------ a station
LONG = 19.0
def station(R, name, i, number):
    """A platform on one side of the line under one long roof, glass behind it; a stair in two flights and a lift down to the street."""
    x, y, z = points()[i]; dx, dz = way(i); g = R.ground(x, z) - y; F = 0.92; full = K.LOD == 0; m = SIDE[name]
    # (its frame: x the way it drives, z to the platform's side; `m`: which side that is)
    with move(x, y, z, math.degrees(math.atan2(-dz, dx))):
        B = lambda gr, x0, y0, z0, x1, y1, z1, **k: box(gr, (x0, y0, min(-m * z0, -m * z1)), (x1, y1, max(-m * z0, -m * z1)), **k)
        face = lambda gr, x0, x1, y0, y1, z0, out: poly(gr, [(x0, y0, -m * z0), (x1, y0, -m * z0), (x1, y1, -m * z0), (x0, y1, -m * z0)], (0, 0, -m * out))
        if full: B('metal_d', -LONG, F - 0.10, 1.36, LONG, F - 0.004, 1.61, col=True)      # (its edge, a hand's breadth from the train)
        B('floor_d', -LONG, F - 0.40, 1.60, LONG, F, 5.5, col=full); B('white', -LONG - 0.1, F - 0.62, 1.75, LONG + 0.1, F - 0.36, 5.6)
        B('black', -LONG - 0.8, 4.42, -1.9, LONG + 0.8, 4.62, 6.0); B('neon_c', -LONG - 0.8, 4.48, 6.0, LONG + 0.8, 4.55, 6.03); B('neon_v', -LONG - 0.8, 4.48, -1.93, LONG + 0.8, 4.55, -1.9)
        for q in range(6):
            X = -LONG + 0.6 + q * (2 * LONG - 1.2) / 5; B('black', X - 0.09, F, 5.22, X + 0.09, 4.42, 5.42)
            if full: B('black', X - 0.07, 4.20, -1.7, X + 0.07, 4.42, 5.42)
        for X in (-13.0, 0.0, 13.0):
            p = K.xp((X, 0, -m * 3.6))
            if R.street(p[0], p[2])[0] > 1.2: B('pier', X - 0.34, g - (0 if full else 0.5), 3.2, X + 0.34, F - 0.6, 3.9, col=full)
        if not full:
            for a, b in ((-LONG, LONG),): face('glass_far', a, b, F, 3.6, 5.36, 1); return
        B('soffit', -LONG - 0.6, 4.40, 1.4, LONG + 0.6, 4.42, 5.8); B('led', -LONG + 0.5, 4.38, 2.6, LONG - 0.5, 4.40, 2.68); B('band_l', -LONG, F, 1.95, LONG, F + 0.012, 2.35); B('neon_c', -LONG, F, 1.62, LONG, F + 0.015, 1.68)
        for q in range(5):
            X0 = -LONG + 0.7 + q * (2 * LONG - 1.2) / 5; X1 = X0 + (2 * LONG - 1.2) / 5 - 0.2
            if q == 4: X1 = LONG - 2.65                       # (the lift's door is there)
            for o in (1, -1): face('rail_glass', X0, X1, F + 0.05, 3.5, 5.32, o)
            B('black', X0, 3.5, 5.27, X1, 3.62, 5.37)
        solid((-LONG, F, min(-m * 5.24, -m * 5.4)), (LONG - 2.65, 4.4, max(-m * 5.24, -m * 5.4)), see=True)
        edge_glass(m, -LONG, LONG)
        for q in (-9.0, 1.0, 11.0):
            B('desk', q - 1.5, F + 0.43, 4.55, q + 1.5, F + 0.50, 5.05); B('metal_d', q - 1.2, F, 4.7, q - 1.1, F + 0.43, 4.9); B('metal_d', q + 1.1, F, 4.7, q + 1.2, F + 0.43, 4.9); B('neon_c', q - 1.4, F + 0.39, 4.56, q + 1.4, F + 0.42, 4.59)
            p0, p1 = -m * 4.55, -m * 5.05; solid((q - 1.5, F, min(p0, p1)), (q + 1.5, F + 0.5, max(p0, p1)))
        # screens: when the next one comes, over the platform; the station's name in light on the roof's edge, toward the street and toward the line
        for q in (-8.0, 8.0):
            B('black', q - 1.3, 3.30, 3.30, q + 1.3, 3.95, 3.42); B('black', q - 0.03, 3.95, 3.34, q + 0.03, 4.42, 3.38)
            for s in (1, -1): w = max(-m * 3.30, -m * 3.42) + 0.012 if s > 0 else min(-m * 3.30, -m * 3.42) - 0.012; street.panel('script_a', q - 1.2, q + 1.2, 3.36, 3.89, w, 40 + number, 9.0, 2.0, s)
        for s in (1, -1):
            w = (max(m * 1.95, -m * 6.05) + 0.02) if s > 0 else (min(m * 1.95, -m * 6.05) - 0.02); B2 = 'script_m' if s > 0 else 'script_c'
            box('black', (-5.4, 4.66, w - 0.10 * s - 0.08), (5.4, 6.0, w - 0.10 * s + 0.08)); street.panel(B2, -5.2, 5.2, 4.74, 5.92, w, 30 + number, 8.0, 1.0, s)
        for q in (-14.0, -4.7, 4.7, 14.0): K.room_light(q, 4.2, -m * 3.4, 0.55, down=True)
        # the stair: down to a landing and back beside itself
        H = F - g; steps = max(4, round(H / 0.172)); half = steps // 2; rise = H / steps; run = 0.29; X = -LONG
        B('floor_d', X - 1.7, F - 0.25, 2.0, X, F, 5.5, col=True)
        for q in range(half): t = X - 1.7 - q * run; B('band_l', t - run, F - (q + 1) * rise - 0.20, 2.0, t, F - (q + 1) * rise, 3.7, col=True)
        t = X - 1.7 - half * run; y1 = F - half * rise; B('floor_d', t - 1.8, y1 - 0.25, 2.0, t, y1, 5.7, col=True)
        for q in range(steps - half - 1): a = t + q * run; B('band_l', a, y1 - (q + 1) * rise - 0.20, 3.9, a + run, y1 - (q + 1) * rise, 5.7, col=True)
        for z0 in (1.98, 3.76): poly_rail(m, X - 1.7, F, t, y1, z0)
        for z0 in (3.84, 5.72): poly_rail(m, t + (steps - half - 1) * run, y1 - (steps - half - 1) * rise, t, y1, z0)
        for a, b in ((X - 1.6, F), (t - 1.7, y1)):
            p = K.xp((a, 0, -m * 3.8))
            if R.street(p[0], p[2])[0] > 0.8: B('pier', a, g, 3.62, a + 0.24, b - 0.2, 3.98, col=True)
        # the lift: a shaft of glass, and in it, level with the platform, its cabin: half its front is its door, open. Who comes up here steps out of it, who goes home stands
        # behind the other half
        a, b = LONG - 2.6, LONG - 0.4
        for u, v in ((a, 5.55), (b - 0.12, 5.55), (a, 7.55), (b - 0.12, 7.55)): B('black', u, g, v, u + 0.12, F + 2.9, v + 0.12)
        B('black', a, F + 2.9, 5.5, b, F + 3.05, 7.72); B('neon_v', a, F + 3.05, 5.5, b, F + 3.10, 7.72)
        c = 0.5 * (a + b); B('floor_d', a + 0.12, F - 0.12, 5.4, b - 0.12, F, 7.5); B('soffit', a + 0.12, F + 2.42, 5.4, b - 0.12, F + 2.54, 7.5); B('led', a + 0.4, F + 2.40, 6.3, b - 0.4, F + 2.42, 6.42)
        for u0, v0, u1, v1 in ((a + 0.12, 7.38, b - 0.12, 7.46), (a + 0.12, 5.6, a + 0.20, 7.46), (b - 0.20, 5.6, b - 0.12, 7.46), (c, 5.36, b, 5.46)):
            B('metal_l', u0, F, v0, u1, F + 2.42, v1); solid((u0, F, min(-m * v0, -m * v1)), (u1, F + 2.4, max(-m * v0, -m * v1)))
        B('metal_d', a, F + 2.42, 5.34, b, 3.5, 5.48); B('neon_c', a + 0.1, F + 2.44, 5.32, c - 0.05, F + 2.49, 5.34)
        for o in (1, -1): face('rail_glass', a + 0.1, b - 0.1, g + 0.1, F + 2.9, 7.62, o)
        for u, o in ((a + 0.05, -1), (b - 0.05, 1)):
            for s in (1, -1): poly('rail_glass', [(u, g + 0.1, -m * 5.6), (u, g + 0.1, -m * 7.6), (u, F + 2.9, -m * 7.6), (u, F + 2.9, -m * 5.6)], (o * s, 0, 0))
        solid((a, g, min(-m * 5.5, -m * 7.7)), (b, F - 0.12, max(-m * 5.5, -m * 7.7)), see=True); solid((a, F - 0.12, min(-m * 5.4, -m * 7.7)), (b, F, max(-m * 5.4, -m * 7.7)))


def edge_pane(m, a, b, F=0.92):
    """A pane of the wall of glass along a platform's edge (the station's frame: x the way, the platform on the side `m`)."""
    for o in (1, -1): poly('rail_glass', [(a, F, -m * 1.84), (b, F, -m * 1.84), (b, F + 2.05, -m * 1.84), (a, F + 2.05, -m * 1.84)], (0, 0, -m * o))
    lo, hi = min(-m * 1.80, -m * 1.88), max(-m * 1.80, -m * 1.88); box('black', (a, F + 2.05, lo), (b, F + 2.13, hi)); box('neon_c', (a, F + 2.13, lo + 0.02), (b, F + 2.15, hi - 0.02)); solid((a, F, lo), (b, F + 2.1, hi), see=True)


def edge_glass(m, a, end):
    """That wall with its doorways: open where the train's are."""
    for q in doorways() + [end + 0.95]:
        if q - 0.95 - a > 0.3: edge_pane(m, a, q - 0.95)
        a = q + 0.95


def poly_rail(m, x0, y0, x1, y1, z):
    """A pane beside a flight of stairs, a hand rail on it."""
    for s in (1, -1): poly('rail_glass', [(x0, y0 - 0.1, -m * z), (x1, y1 - 0.1, -m * z), (x1, y1 + 0.95, -m * z), (x0, y0 + 0.95, -m * z)], (0, 0, s))
    import highmill_lib as lib
    lib.beam('metal_l', (x0, y0 + 0.98, -m * z), (x1, y1 + 0.98, -m * z), (0, 1, 0), 0.06, 0.05, back=True)
    n = 6
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n; u, v = y0 + (y1 - y0) * i / n, y0 + (y1 - y0) * (i + 1) / n
        solid((min(a, b), min(u, v), -m * z - 0.04), (max(a, b), max(u, v) + 0.95, -m * z + 0.04), see=True)


# ------------------------------------------------------------------------------------------------ the trains (one car: neo_train.py), and the platforms' own doors
PAINT = [('fly_w', 'fly_c'), ('fly_k', 'fly_m'), ('fly_w', 'fly_m'), ('fly_k', 'fly_c')]
GAP, EDGE = 0.95, 1.84                                      # half a doorway in the platform's wall of glass; where that wall stands
def cars():
    if K.LOD: return
    for t in range(TRAINS):
        for c, kind in enumerate(('head', 'middle', 'tail')): train.parts('t%d%s' % (t, 'abc'[c]), kind, *PAINT[t % len(PAINT)])
    P, at, step = line()
    with move(-OWN[0], 0, -OWN[1]):
        for j, (name, i) in enumerate(at.items()):
            x, y, z = P[i]; dx, dz = way(i); m = SIDE[name]; F = 0.92
            with move(x, y, z, math.degrees(math.atan2(-dz, dx))):
                for to, k in (('f', 1), ('b', -1)):
                    with part('g%d%s' % (j, to)):
                        for q in doorways():
                            a, b = (q + 0.004, q + GAP) if k > 0 else (q - GAP, q - 0.004); w = -m * (EDGE + 0.07)
                            for o in (1, -1): poly('rail_glass@260', [(a, F + 0.05, w), (b, F + 0.05, w), (b, F + 2.02, w), (a, F + 2.02, w)], (0, 0, o))
                            for y0, y1 in ((F + 0.02, F + 0.08), (F + 2.0, F + 2.06)): box('metal_d@260', (a, y0, w - 0.02), (b, y1, w + 0.02))
                            for u in (a, b - 0.05): box('metal_d@260', (u, F + 0.08, w - 0.02), (u + 0.05, F + 2.0, w + 0.02))
                            solid((a, F, w - 0.05), (b, F + 2.1, w + 0.05), see=True); K.P.col[-1] += ' prop g%d%s' % (j, to)


def doorways(): return sorted(c * CAR + e for c in (-1, 0, 1) for e in train.DOORS)


def sparse(P):
    """Every sixth metre in a bend, less often where it runs straight."""
    n = len(P); out = [0]; i = 0
    while i < n - 3:
        k = 3
        while k < 15 and i + k + 3 < n:
            a, b = P[i], P[i + k + 3]; l = math.dist(a, b)
            if any(math.dist(P[i + q], [a[c] + (b[c] - a[c]) * q / (k + 3) for c in range(3)]) > 0.03 for q in range(1, k + 3)): break
            k += 3
        i += k; out.append(i)
    return [i for i in out if i < n]


def paces():
    """Where the trains may go faster, or are to go slower, from which point on: fast over the country (from the end of its first bend), slowly round under the airport."""
    P, at, step = line(); n = len(P); (a, b), (c, d) = runs('rail'); Z = AIR[2]; first = lambda I, f: next(i % n for i in I if f(P[i % n]))
    return {first(range(a, b), lambda p: p[2] > 640): FAST, first(range(a, b), lambda p: p[2] > Z + PORTAL - 60): SPEED, first(range(b, c), lambda p: p[2] > Z + 26): SLOW,
            first(range(at['airport2'] - 14, c), lambda p: True): SPEED, first(range(c, d), lambda p: p[2] < Z + PORTAL - 10): FAST, first(range(c, d), lambda p: p[2] < 690): SPEED}


def write_logic():
    PACES = paces(); P, at, step = line(); n = len(P); stops = {(i + round(CAR / step)) % n: 'left' if SIDE[name] > 0 else 'right' for name, i in at.items()}; k = 3; T = []      # (its middle car stands at the platform's middle: the first one a car further)
    I = sorted(set(sparse(P)) | set(stops) | set(PACES)); global STOP; STOP = {name: sorted(stops).index((i + round(CAR / step)) % n) for name, i in at.items()}      # (which of the track's stops each is)
    for i in I: T.append('%.2f %.2f %.2f%s%s' % (P[i][0] - OWN[0], P[i][1], P[i][2] - OWN[1], ' pace %g' % PACES[i] if i in PACES else '', ' stop ' + stops[i] if i in stops else ''))
    s = 'vibe-logic 1\n# NEO CITY\'S TRAIN (made by tools/planet/neo_line.py; what these lines are: src/engine/sector_logic.h). Metres from its place\'s middle.\nwake 2600\n\ntrack line speed %g wait %d\n' % (SPEED, WAIT)
    s += ''.join('  via  ' + '  '.join(T[i:i + 6]) + '\n' for i in range(0, len(T), 6)) + '\n'
    for t in range(TRAINS): s += ''.join(train.props('t%d%s' % (t, c), 'on line start %.4f behind %.1f reach 3.6' % ((t + PHASE) / TRAINS, CAR * j)) for j, c in enumerate('abc'))
    for j, (name, i) in enumerate(at.items()): s += ''.join('prop g%d%s at 0 0 0 by line stop %d slide %.3f 0 %.3f\n' % (j, to, STOP[name], q * way(i)[0], q * way(i)[1]) for to, q in (('f', GAP - 0.03), ('b', 0.03 - GAP)))
    open(os.path.join(OUT, ID + '.logic'), 'w', newline='\n').write(s); print('trains     %d points, %d stops, %d trains' % (len(T), len(stops), TRAINS))


def write_people():
    """Who waits for the train: each platform is a part of its own (a `nav` for each: nobody walks from one to the next). They come out of the lift, wait - by a doorway, on
    a bench, looking over the city -, take the train and get off at another (npc/npc_train_ride.cpp)."""
    P, at, step = line(); F = 0.92; files = []
    for k, (name, i) in enumerate(at.items()):
        x, y, z = P[i]; dx, dz = way(i); m = SIDE[name]; y += F
        A = lambda u, v: (x + dx * u + dz * v * m - OWN[0], z + dz * u - dx * v * m - OWN[1])
        look = lambda u, v: math.atan2(dx * u + dz * v * m, -(dz * u - dx * v * m))      # (which way: 0 is north, a quarter turn is east)
        L = ['# Who waits at the station "%s" (made by tools/planet/neo_line.py). Metres from the place\'s middle; the platform lies at %.2f.' % (name, y)]
        if name in UNDER:
            import neo_metro; L += neo_metro.waiting(A, look, y, STOP[name]); open(os.path.join(OUT, name + '.nav'), 'w', newline='\n').write('\n'.join(L) + '\n'); files.append(name + '.nav'); continue
        N = {'n%d' % j: (u, 3.2) for j, u in enumerate((-16.2, -12.6, -9.0, -5.0, -2.0, 1.0, 4.6, 8.0, 11.0, 15.6))}; N.update({'lift': (17.0, 4.5), 'in': (17.0, 6.3)})
        for n, p in N.items(): L.append('node %s %.2f %.2f %.2f' % (n, A(*p)[0], y, A(*p)[1]))
        for j in range(9): L.append('link n%d n%d' % (j, j + 1))
        L += ['link n9 lift', 'link lift in', 'station %d' % STOP[name], 'riders 18', 'nightlife 0.4', 'spot porch0 %.2f %.2f %.2f %.2f' % (A(17.98, 6.7)[0], y, A(17.98, 6.7)[1], look(-1, -0.3))]
        for u in (-17.6, -11.6, 0.0, 6.0, 11.6): p, q = A(u, 2.45), A(u - 26, -1.0); L.append('spot terrace %.2f %.2f %.2f %.2f  %.1f %.1f %.1f' % (p[0], y, p[1], look(-0.8, -1), q[0], y + 0.6, q[1]))
        for u, v, a, b in ((-5.2, 3.9, 1, 0), (-4.2, 3.9, -1, 0), (6.2, 4.0, 1, 0), (7.2, 4.0, -1, 0)): p = A(u, v); L.append('spot group %.2f %.2f %.2f %.2f' % (p[0], y, p[1], look(a, b)))
        for q in doorways():      # (either side of a doorway: who gets off goes between them)
            for e in (-0.95, 0.95): p = A(q + e, 2.75); L.append('spot trainside %.2f %.2f %.2f %.2f' % (p[0], y, p[1], look(0, -1)))
        for q in (-9.0, 1.0, 11.0):
            for e in (-0.75, 0.75): p = A(q + e, 4.80); L.append('seat bench %.2f %.2f %.2f %.2f' % (p[0], y + 0.50, p[1], look(0, -1)))
        open(os.path.join(OUT, name + '.nav'), 'w', newline='\n').write('\n'.join(L) + '\n'); files.append(name + '.nav')
    return files


# ------------------------------------------------------------------------------------------------ the package
def check(R):
    P, at, step = line(); n = len(P); bad = []; steep = max((abs(P[(i + 5) % n][1] - P[i][1]) / (5 * step), i) for i in range(n)); tight = []
    for i in range(n):
        a, b, c = P[i - 6], P[i], P[(i + 6) % n]; A, B, C = math.dist(a[::2], b[::2]), math.dist(b[::2], c[::2]), math.dist(a[::2], c[::2]); k = abs((b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2])); tight.append((A * B * C / max(2 * k, 1e-6), i))
        x, y, z = b
        if part_of(i) != 'city': continue
        w = R.hit(x - 2.1, y - 1.4, z - 2.1, x + 2.1, y + 4.0, z + 2.1)
        if w: bad.append((i, w))
        d, h = R.street(x, z)
        if d < 1.6 and y - 1.4 - h < 4.8: bad.append((i, 'a street %.1f m under it' % (y - 1.4 - h)))
        if y - 1.4 - R.ground(x, z) < 3.2 and x > -160: bad.append((i, 'the land, %.1f m under it' % (y - 1.4 - R.ground(x, z))))
    r, j = min(tight); print('the line   %.0f m, steepest %.1f in 100 at (%.0f, %.0f), tightest bend %.0f m at (%.0f, %.0f)' % (n * step, 100 * steep[0], P[steep[1]][0], P[steep[1]][2], r, P[j][0], P[j][2]))
    for name, i in at.items():
        if name in UNDER: continue
        x, y, z = P[i]; dx, dz = way(i); m = SIDE[name]; seen = set()
        for u in range(-31, 21):
            for v in (2, 3, 4, 5, 6, 7):
                if v > 5.8 and not 15 < u < 20: continue
                p = (x + dx * u + dz * v * m, z + dz * u - dx * v * m); lo = y - 1 if u > -19 else R.ground(*p) + 0.1; w = R.hit(p[0] - 0.4, lo, p[1] - 0.4, p[0] + 0.4, y + 4.6, p[1] + 0.4)
                if w: seen.add(w)
                if u < -20 and R.street(*p)[0] < 0.6: seen.add('a street under its stair')
        if seen: bad.append((i, 'station %s: %s' % (name, ', '.join(sorted(seen)))))
    last = None
    for i, w in bad:
        if w.split(' ')[0:3] != last: print('  in its way at (%.0f, %.0f) y %.0f: %s' % (P[i][0], P[i][2], P[i][1], w))
        last = w.split(' ')[0:3]
    I = piers(R); gaps = [(b - a) * step for a, b in zip(I, I[1:]) if b > a]; print('piers      %d, the widest span %.0f m at (%.0f, %.0f)' % (len(I), max(gaps), P[I[gaps.index(max(gaps))]][0], P[I[gaps.index(max(gaps))]][2]))
    N = land(); G = lambda x, z: ground(R, N, x, z); C = middle(); low = sorted((y - 1.4 - G(x, z), round(x), round(z)) for x, z, y in C if z < AIR[2] + PORTAL)[::40][:4]; T = twins(R, G); high = max((p[4] - 1.4 - G(p[0], p[1]), p[0], p[1]) for p in T)
    print('country    %d piers, the highest %.0f m at (%.0f, %.0f); the land comes as near as' % (len(T), *high), ', '.join('%.1f m at (%d, %d)' % v for v in low))
    return I


def write(id_, mid, text, what, rows, mk_, groups, extra=''):
    """A place's two files: `rows` its land, `text` what is drawn of it and when; what: a line that says what it is."""
    import make_neo as mn
    folder = os.path.join(neo.ROOT, 'assets', 'sectors', id_); os.makedirs(folder, exist_ok=True); X, Y, Z = neo.CITY[0] + mid[0], neo.CITY[1], neo.CITY[2] + mid[1]
    open(os.path.join(folder, id_ + '.places'), 'w', newline='\n').write('# %s (tools/planet/neo_line.py): its land.\nplace %s\n%s  at %.0f %.3f %.0f\n%s' % (what, id_, ''.join(rows), X, Y, Z, extra))
    f = os.path.join(folder, 'place.pkg'); v = re.search(r'^version (\d+)', open(f).read(), re.M) if os.path.exists(f) else None; have = materials()
    want = dict.fromkeys(g.split('@')[0] for n in groups for g in mn.groups(os.path.join(folder, n + '.mesh'))); lost = [g for g in want if g not in have]
    if lost: sys.exit('neo_line.py: no material for ' + ' '.join(lost))
    open(f, 'w', newline='\n').write('# %s (tools/planet/neo_line.py; docs/systems/highmill.md "The train").\nvibe-place 2\nid %s\nversion %s\nplaces %s.places\n%s\n' % (what, id_, v.group(1) if v else '1', id_, text) + '\n'.join(have[g] for g in want) + '\n')
    print('package    %s: %d squares of land' % (id_, len(rows)))


def materials():
    have = {l.split()[1]: l.rstrip('\n') for l in open(os.path.join(plan.OUT, 'place.pkg')) if l.startswith('material ')}
    have['train_win'] = 'material train_win       -2 0.022 0.028 0.036 glow 1.7 1.35 0.90 night lamp 0 1 untraced'
    have.update({m: 'material %-15s %s' % (m, v) for m, v in train.MATERIALS.items()})
    have['pier'] = 'material pier            -1 0.44 0.44 0.43'; have['beam'] = 'material beam            -1 0.60 0.60 0.585'; have['stone'] = 'material stone           -1 0.52 0.52 0.51'      # (concrete, not paint: under a street lamp white burns)
    return have


def boxed(P, mid): return min(p[0] for p in P) - mid[0] - 6, min(p[2] for p in P) - mid[1] - 6, max(p[0] for p in P) - mid[0] + 6, max(p[2] for p in P) - mid[1] + 6


def make(what=()):
    import make_highmill as mk
    P, at, step = line(); n = len(P); of = lambda w: [P[i % n] for a, b in runs(w) for i in range(a, b)]; S = lambda f: os.path.join(neo.ROOT, 'assets', 'sectors', f); want = lambda k: not what or k in what
    k = round(24 / step); row = lambda Q, e: '  shape rect %.0f %.0f %.0f %.0f\n' % (neo.CITY[0] + min(q[0] for q in Q) - e, neo.CITY[2] + min(q[2] for q in Q) - e, neo.CITY[0] + max(q[0] for q in Q) + e, neo.CITY[2] + max(q[2] for q in Q) + e); keep = '  clear rocks 1\n  clear props 2\n  clear trees 5\n'
    if want('city'):
        os.makedirs(S('neo-viaduct'), exist_ok=True); R = Round(); I = check(R)
        def model():
            with move(-MID[0], 0, -MID[1]):
                deck('city')
                for i in I: pier(R, i)
                for j, (name, i) in enumerate(at.items()):
                    if name not in UNDER: station(R, name, i, j)
        mk.make('line', model, S('neo-viaduct')); rows = []; (a, b), = runs('city')
        for i in range(a, b, k):
            Q = [P[(i + d) % n] for d in range(k + 1)]
            if any(not any(inside(q[::2], E) for _, E in R.edges) for q in Q): rows.append(row(Q, 2))
        write('neo-viaduct', MID, 'box plot %.0f %.0f %.0f %.0f top 46\nstream line line.mesh read 5400 free 6200\ncol line.col\nlevel near in 700 out 760 draw line:s\nlevel plain in 1600 out 1750 draw line:l1\nlevel far draw line:l2\nroomlights 230 330\n' % boxed(of('city'), MID), "The viaduct of Neo City's train through the city, and its stations", rows, mk, ['line'], keep)
    if want('rail'):
        os.makedirs(S('neo-rail'), exist_ok=True); R = Round(); N = land(); G = lambda x, z: ground(R, N, x, z)
        def country():
            with move(-COUNTRY[0], 0, -COUNTRY[1]):
                deck('rail')
                for p in twins(R, G): calyx(G, *p)
        mk.make('rail', country, S('neo-rail')); rows = [row([P[(i + d) % n] for d in range(k + 1)], 5) for i in range(runs('rail')[0][0], runs('rail')[0][1] - k, k)]
        write('neo-rail', COUNTRY, 'box plot %.0f %.0f %.0f %.0f top 40\nstream rail rail.mesh read 5400 free 6200\ncol rail.col\nlevel near in 900 out 1000 draw rail:s\nlevel plain in 2600 out 2800 draw rail:l1\nlevel far draw rail:l2\n' % boxed(of('rail'), COUNTRY), "Neo City's train over the country, from the city to the airport", rows, mk, ['rail'], keep)
    if want('line'):
        os.makedirs(OUT, exist_ok=True); mk.make('cars', cars, OUT); write_logic(); navs = write_people()
        x0, z0, x1, z1 = boxed(P, OWN); x, z = neo.CITY[0] + OWN[0], neo.CITY[2] + OWN[1]
        write(ID, OWN, 'city neo\nbox plot %.0f %.0f %.0f %.0f top 46\nlogic %s.logic\n%scol cars.col\nstream cars cars.mesh read 3000 free 3400\nlevel near in 1600 out 1750 draw cars:*\nlevel far\nroomlights 230 330\n' % (x0, z0, x1, z1, ID, ''.join('nav %s\n' % q for q in navs)), "Neo City's train: its cars, the platforms' doors and who waits there", ['  shape disc %.0f %.0f 1\n' % (x, z)], mk, ['cars'], '')


if __name__ == '__main__':
    if sys.argv[1:] == ['check']: check(Round())
    else: make(sys.argv[1:])

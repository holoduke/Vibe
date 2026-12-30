# THE LOOKOUT OVER NEO CITY (docs/systems/highmill.md "The lookout"; the owner, 2026-12-30: "when you approach Neo City the road goes uphill, then on the top you have a
# great view on the city itself"; and: "must be higher, so you really have a good view; the road must remain straight"): a hill across the road from home, two kilometres north-east
# of the city, that hides it until one is on the crest, the road dead straight up it, over it and down toward the city, and a terrace up there.
#   python tools/planet/neo_lookout.py hill      its ground -> assets/sectors/neo-lookout (then: the road again, over it; the command is in place.pkg)
#   python tools/planet/neo_lookout.py [terrace] what stands on it, and its package
# Its frame: metres from the terrace's middle, x east, z south; heights over the terrace. The city's middle is at (-CX, -CZ).
import math, os, random, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
import highmill_lib as lib, highmill_neon as neon, highmill_street as street
import neo_plan as neo

ID = 'neo-lookout'
OUT = os.path.join(neo.ROOT, 'assets', 'sectors', ID)
# THE WAY OVER IT, in the city's frame: one straight line from its foot by the city (FOOT) up to the crest and down again behind it, on the way DEG from there (0 north, 90 east: where the
# road from home comes from by itself). Its height by the metre along it: as steep as STEEP on the city's side, BACK on the other, rounded where it turns.
FOOT, DEG, CREST = (136.0, -769.0, 24.0), 40.4, 1140.0       # x, z, height over the streets; the crest: metres from there
STEEP, BACK, END = 0.115, 0.108, 2290.0                      # END: where it is down again on the other side
UP = (math.sin(math.radians(DEG)), -math.cos(math.radians(DEG)))
def rise(step=10.0):
    """(metres along it, x, z, height) every so many metres, from the foot to behind the hill."""
    def g(s):      # (how steep it is there)
        r = lambda a, b: (lambda t: t * t * (3 - 2 * t))(min(1.0, max(0.0, (s - a) / (b - a))))
        return STEEP * r(10, 190) - (STEEP + BACK) * r(CREST - 125, CREST + 115) + BACK * r(END - 190, END)
    out = []; h = FOOT[2]; s = 0.0
    while s <= END + 60: out.append((s, FOOT[0] + UP[0] * s, FOOT[1] + UP[1] * s, h)); h += sum(g(s + (k + .5) * step / 10) for k in range(10)) * step / 10; s += step
    return out
LINE = rise(); TIP = min(LINE, key=lambda p: abs(p[0] - CREST))
LEFT = (-UP[1], UP[0])                                       # to the left of who drives to the city: the terrace's side, and the city's
CX, CZ = round(TIP[1] + 46.0 * LEFT[0]), round(TIP[2] + 46.0 * LEFT[1]); TOP = round(TIP[3] - 0.5, 1)      # where the terrace stands in the city's frame; its height over the streets
AT = (neo.CITY[0] + CX, neo.CITY[1] + TOP, neo.CITY[2] + CZ)
WAY = [p[1:] for p in LINE[::4]]
KEEP = (2010.0, -2772.0)                                     # the road over the mountains stays as it is up to here: x, z
LAST = (49.0, -650.0, 205.0)                                 # and one more point at the hill's foot, between the quarters: x, z, the way it runs there
OPEN = [(CX, CZ + 14, TOP - 3.5), (TIP[1] - 30 * UP[0], TIP[2] - 30 * UP[1], TIP[3] - 1.5)]      # from here nothing of the hill stands before the city: x, z, how high it may be there; from there down with the eye
# (shoulders: metres behind the crest, to the left of the road, how much higher than it would be, how wide: a hill, not a wall with a road on it)
SHOULDERS = [(480, -330, 26, 150), (420, 230, 20, 130), (700, -240, 14, 150)]
# THE VIEW DOWN: whoever drives down keeps the city before him. No trees within 60 m of these lines beside the road (metres along it, to its left), and few on the whole of that side
VIEW = [((1210, 0), (260, 0)), ((1180, 75), (420, 75)), ((1130, 150), (560, 150)), ((1080, 225), (700, 225))]
THIN = 170, 1150, 1000                                       # so far from the terrace the woods are whole again: behind it, to the south, to the west
GREEN = 1450, 58                                             # so far round it is as green as land of that height (engine/green_land.h: old snow lies from 122 m on)
ACROSS, SHIFT = 1980.0, (29.0, -81.0)                       # m of land it reshapes, round a point so far east and south of the terrace
HALF = (17.0, 19.0)                                         # half the terrace
ease = lambda t: (lambda v: v * v * (3.0 - 2.0 * v))(min(1.0, max(0.0, t)))


def places(flat, y=AT[1]):
    x, _, z = AT; a, b = HALF
    at = lambda p: '%.0f %.0f' % (neo.CITY[0] + FOOT[0] + UP[0] * p[0] + LEFT[0] * p[1], neo.CITY[2] + FOOT[1] + UP[1] * p[0] + LEFT[1] * p[1])
    line = lambda p, q: '  road 0.5 ' + ' '.join(at((p[0] + (q[0] - p[0]) * k / 8, p[1] + (q[1] - p[1]) * k / 8)) for k in range(9)) + '\n'
    s = '''# The lookout over Neo City (tools/planet/neo_lookout.py): the terrace's ground, level; the hill under it is `ground/`.
place %s
  shape rect %.0f %.0f %.0f %.0f
  at %.0f %.3f %.0f
  clear rocks 14
  clear props 12
  clear trees 60
  ground flat %.3f blend 26
  woods 60 %d south %d west %d
%s''' % (ID, x - a, z - b, x + a, z + b, x, y, z, flat, *THIN, ''.join(line(*v) for v in VIEW))
    open(os.path.join(OUT, ID + '.places'), 'w', newline='\n').write(s)


def tool(*a): return subprocess.run([os.path.join(neo.ROOT, 'build_snowedge' if os.path.exists(os.path.join(neo.ROOT, 'build_snowedge')) else 'build', 'vibe_sectors.exe'), *a], cwd=neo.ROOT, capture_output=True, text=True)


def way(step=4.0, W=None):
    """A line (WAY) as smooth points a few metres apart."""
    W = W or WAY; P = [(2 * W[0][k] - W[1][k]) for k in range(3)], *W, [(2 * W[-1][k] - W[-2][k]) for k in range(3)]; out = []
    for a, b, c, d in zip(P, P[1:], P[2:], P[3:]):
        n = max(1, round(math.dist(b[:2], c[:2]) / step))
        for i in range(n):
            t = i / n; out.append(tuple(0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t ** 3) for k in range(3)))
    return out + [W[-1]]


def over():
    """Where the road has to go through, for the planner: home coordinates and the way it runs there. As it was to KEEP, into the line behind the hill, straight to the crest, straight to the foot."""
    at = lambda p: '%.1f %.1f' % (neo.CITY[0] + p[0], neo.CITY[2] + p[1]); end = (FOOT[0] + UP[0] * END, FOOT[1] + UP[1] * END)
    return 'keep %s via %s %s %.2f straight %s %s straight %s %s via - %s %.1f' % (at(KEEP), ID, at(end), (DEG + 180.0) % 360.0, ID, at(TIP[1:]), ID, at(FOOT), at(LAST), LAST[2])


def hill():
    """The land's own heights are asked first, without it; then a long back is laid over them round WAY."""
    import numpy as np
    from PIL import Image
    from scipy.spatial import cKDTree
    os.makedirs(OUT, exist_ok=True)
    open(os.path.join(OUT, 'place.pkg'), 'w', newline='\n').write('vibe-place 2\nid %s\nversion 1\nplaces %s.places\nclimate %d %d\nlevel near\n' % (ID, ID, *GREEN)); places(neo.CITY[1], neo.CITY[1])
    s = tool('land', 'assets/sectors/' + ID, '%d' % (ACROSS + 2 * max(SHIFT) + 40), '20'); rows = [l.split() for l in s.stdout.splitlines() if l.strip() and 'INFO' not in l]
    X = np.array(list(map(float, rows[0][3:]))); N = np.array([[0.0 if v == '~' else float(v) for v in r[1:]] for r in rows[1:]])      # (over the city's streets)
    g = np.hypot(*np.meshgrid(X, X)); ring = (g > 60) & (g < 110); here = float(N[ring].mean()); N[g < 60] = here      # (the terrace is in it, level: those squares from round it)
    n = 991; c = np.linspace(-ACROSS / 2, ACROSS / 2, n); U, V = np.meshgrid(c + SHIFT[0], c + SHIFT[1])      # (from the terrace's middle)
    def on(w):
        i = np.clip((w - X[0]) / (X[1] - X[0]), 0, len(X) - 1.001); a = i.astype(int); return a, i - a
    (a, f), (b, h) = on(c + SHIFT[0]), on(c + SHIFT[1])
    L = (N[np.ix_(b, a)] * (1 - f) + N[np.ix_(b, a + 1)] * f) * (1 - h)[:, None] + (N[np.ix_(b + 1, a)] * (1 - f) + N[np.ix_(b + 1, a + 1)] * f) * h[:, None]
    E = lambda t: (lambda v: v * v * (3 - 2 * v))(np.clip(t, 0, 1))
    def noise(size, seed):
        r = np.random.default_rng(seed); m = int(ACROSS / size) + 4; A = r.uniform(0, 2 * math.pi, (m, m)); p = (U - U[0, 0]) / size, (V - V[0, 0]) / size
        x0, z0 = p[0].astype(int), p[1].astype(int); fx, fz = p[0] - x0, p[1] - z0; w = lambda t: t * t * t * (t * (t * 6 - 15) + 10)
        d = lambda i, j: np.cos(A[z0 + j, x0 + i]) * (fx - i) + np.sin(A[z0 + j, x0 + i]) * (fz - j)
        return (d(0, 0) * (1 - w(fx)) + d(1, 0) * w(fx)) * (1 - w(fz)) + (d(0, 1) * (1 - w(fx)) + d(1, 1) * w(fx)) * w(fz)
    # how far from a line, and how high the line is there (of the points near by, the nearer the more: no fold where two stretches are as near)
    def beside(P):
        W = np.array(P); d, k = cKDTree(W[:, :2]).query(np.stack([U + CX, V + CZ], -1).reshape(-1, 2), k=24)
        q = 1.0 / (d - d[:, :1] + 9.0) ** 2; return d[:, 0].reshape(U.shape), ((W[k, 2] * q).sum(1) / q.sum(1)).reshape(U.shape)
    def back(P, flat, round_, slope):
        """A long back under a line: level for `flat` metres to either side, then rounding off to `slope` over `round_`."""
        d, Y = beside(P); w = d + 26 * noise(170, 6) * E((d - 30) / 120); t = np.maximum(w - flat, 0); return d, Y - slope * np.where(t < round_, t * t / (2 * round_), t - round_ / 2)
    d, T = back(way(6.0), 16.0, 120.0, 0.34)
    for m, o, up, w in SHOULDERS:
        x, z = TIP[1] + UP[0] * m + LEFT[0] * o, TIP[2] + UP[1] * m + LEFT[1] * o; T = T + up * np.exp(-(np.hypot(U + CX - x, V + CZ - z) / w) ** 2) * E((d - 16) / 70)
    S = (U + CX - FOOT[0]) * UP[0] + (V + CZ - FOOT[1]) * UP[1]; ahead = E((CREST + 330 - S) / 170) * E((420 - d) / 260)      # (beside the road on the city's side: gentle, nothing that stands up before the view)
    T = T + (26 * noise(260, 1) + 11 * noise(110, 2) + 4 * noise(43, 3)) * E((d - 18) / 110) * (1 - 0.72 * ahead) - 7 * ahead * E((d - 14) / 60)
    for x, z, y in OPEN:      # (what faces the city falls away before whoever looks at it: a soft lid, 7 in 100 down, over the third of the round that looks its way)
        a, b = U + CX - x, V + CZ - z; q = np.hypot(a, b); c0 = math.hypot(x, z); along = (a * -x + b * -z) / (np.maximum(q, 1.0) * c0); lid = y - 0.07 * q + 60.0 * E((0.80 - along) / 0.28) + 9.0 * E((26.0 - q) / 26.0)
        T = T + (-3.0 * np.logaddexp(-T / 3.0, -lid / 3.0) - T) * E((d - 9) / 22)      # (the road's own bed stays: it goes down before the eye by itself)
    s = 4.0; H = s * np.logaddexp(0.0, (T - L) / s); H = H * E(np.minimum(H, 6.0) / 6.0)      # (over the land, and into it without an edge)
    for q in neo.QUARTERS.values():      # (it keeps off the quarters: their ground is levelled, and this would come on top of it)
        P = np.array([(q.at[0] + p[0], q.at[2] + p[1]) for p in neo.plan.spline(q.edge, True, 4.0)]); H = H * E((cKDTree(P).query(np.stack([U + CX, V + CZ], -1).reshape(-1, 2))[0].reshape(U.shape) - 48) / 50)
    m = E(np.hypot(np.maximum(np.abs(U) - HALF[0], 0), np.maximum(np.abs(V) - HALF[1], 0)) / 26); H = (TOP - here) * (1 - m) + H * m
    lo, hi = float(H.min()), float(H.max()) + 1
    if '-v' in sys.argv: look(c, L, L + H)
    png = os.path.join(neo.ROOT, 'build', 'neo_lookout.png'); os.makedirs(os.path.dirname(png), exist_ok=True)
    Image.fromarray(np.round((H - lo) / (hi - lo) * 65535).astype(np.uint16)).save(png)
    places(neo.CITY[1] + here)
    x, y, z = AT; import re; w = re.search(r'2-14-\d+-\d+', tool('where', '%.0f' % x, '%.0f' % z).stdout).group(0)      # (its line in the register: the square it stands in)
    f = os.path.join(neo.ROOT, 'assets', 'sectors', 'root.sectors'); t = open(f).read(); open(f, 'w', newline='\n').write(re.sub(r'^place \S+ %s ' % ID, 'place %s %s ' % (w, ID), t, 1, re.M))
    r = tool('ground', 'assets/sectors/' + ID, png, '%.0f' % ACROSS, '%.3f' % lo, '%.3f' % hi, '%.1f' % SHIFT[0], '%.1f' % SHIFT[1])
    print('hill       %.0f .. %.0f m laid on the land (which is %.0f m under the terrace)\n%s%s' % (lo, hi, here, '\n'.join(l for l in r.stdout.splitlines() if 'INFO' not in l)[:600], r.stderr[-300:]))
    print('the road   build/vibe_sectors link assets/sectors home:mountain_road/west old-mill city-old-mill ' + over())


def look(c, L, G):
    """What it became: a map of it from above, and the way over it (build/neo_hill.png)."""
    import numpy as np
    from PIL import Image, ImageDraw
    d = c[1] - c[0]; gx, gz = np.gradient(G, d)[1], np.gradient(G, d)[0]; k = 1 / np.sqrt(1 + gx * gx + gz * gz); lit = np.clip((0.55 * -gx * -1 + 0.45 * gz + 0.7) * k, 0, 1.3)
    f = np.clip(G / 150, 0, 1)[..., None]; rgb = (np.array([70, 110, 50]) * (1 - f) + np.array([190, 170, 120]) * f) * lit[..., None]; rgb[(G % 20) < 1.2] *= 0.6
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im); px = lambda x, z: ((x - CX - SHIFT[0] - c[0]) / d, (z - CZ - SHIFT[1] - c[0]) / d)
    D.line([px(*p[1:3]) for p in LINE], fill=(255, 60, 40), width=3); D.ellipse([*[v - 6 for v in px(CX, CZ)], *[v + 6 for v in px(CX, CZ)]], outline=(255, 255, 0))
    im.save(os.path.join(neo.ROOT, 'build', 'neo_hill.png')); on = lambda A, p: A[int(np.clip(round(px(*p)[1]), 0, len(c) - 1)), int(np.clip(round(px(*p)[0]), 0, len(c) - 1))]
    for p in LINE[::8]: print('  %5.0f m  %6.0f %6.0f   the line %5.1f   land before %5.1f   ground now %5.1f' % (*p[:1], *p[1:3], p[3], on(L, p[1:3]), on(G, p[1:3])))


# ------------------------------------------------------------------------------------------------ the terrace
def terrace():
    """Paving with a round front, glass before the drop, a great frame of light with the city in it, a table with the city's plan, telescopes, benches."""
    P = lib.rounded(HALF[0], HALF[1], 9.0, 10); n = len(P); full = K.LOD == 0
    lib.lid('pave', P, 0.0); r = lib.offset(P, -1.1); q = lib.offset(P, -1.45)
    for i in range(n):
        a, b = P[i], P[(i + 1) % n]; o = lib.outward(P, i); K.poly('stone', [(a[0], -4.5, a[1]), (b[0], -4.5, b[1]), (b[0], 0.0, b[1]), (a[0], 0.0, a[1])], (o[0], 0, o[1]))
        if full: K.poly('band', [(r[i][0], 0.012, r[i][1]), (r[(i + 1) % n][0], 0.012, r[(i + 1) % n][1]), (q[(i + 1) % n][0], 0.012, q[(i + 1) % n][1]), (q[i][0], 0.012, q[i][1])], (0, 1, 0))
    if full:
        for x in (-9.0, 0.0, 9.0): K.box('band', (x - 0.09, 0, -17.4), (x + 0.09, 0.012, 17.4), skip='xXyzZ')
        for z in (-9.0, 0.0): K.box('band', (-15.4, 0, z - 0.09), (15.4, 0.013, z + 0.09), skip='xXyzZ')
    # the rail before the drop: panes between slim posts, a line of light under its hand rail
    R = [p for p in lib.resample(lib.offset(P, -0.30), 56)]; south = [i for i in range(56) if min(R[i][1], R[(i + 1) % 56][1]) > 1.0]
    for i in south:
        a, b = R[i], R[(i + 1) % 56]; o = lib.outward(R, i); f = (o[0], 0, o[1]); A = lambda p, y: (p[0], y, p[1])
        lib.beam('metal_l', A(a, 1.10), A(b, 1.10), f, 0.06, 0.07, back=True); lib.beam('neon_c', A(a, 1.055), A(b, 1.055), (-f[0], 0, -f[2]), 0.02, 0.05)
        if full:
            lib.beam('black', A(a, 0.0), A(a, 1.10), f, 0.05, 0.06, back=True)
            for s in (1, -1): K.poly('rail_glass', [A(lib.lerp2(a, b, .03), .09), A(lib.lerp2(a, b, .97), .09), A(lib.lerp2(a, b, .97), 1.0), A(lib.lerp2(a, b, .03), 1.0)], (f[0] * s, 0, f[2] * s))
            K.solid((min(a[0], b[0]) - .05, 0, min(a[1], b[1]) - .05), (max(a[0], b[0]) + .05, 1.1, max(a[1], b[1]) + .05), see=True)
    # the hedge behind, open to the lay-by in the north-west
    G = lib.offset(P, -0.25); I = lib.offset(P, -1.05); k = 0
    for i in range(n):
        j = (i + 1) % n
        if max(P[i][1], P[j][1]) > 1.0 or (max(P[i][0], P[j][0]) < -7.0 and max(P[i][1], P[j][1]) > -17.6): continue
        for L, s in ((G, 1), (I, -1)): o = lib.outward(P, i); K.poly('planter', [(L[i][0], 0, L[i][1]), (L[j][0], 0, L[j][1]), (L[j][0], .55, L[j][1]), (L[i][0], .55, L[i][1])], (o[0] * s, 0, o[1] * s))
        K.poly('moss', [(G[i][0], .52, G[i][1]), (G[j][0], .52, G[j][1]), (I[j][0], .52, I[j][1]), (I[i][0], .52, I[i][1])], (0, 1, 0))
        if full:
            d = math.dist(P[i], P[j]); K.solid((min(G[i][0], I[j][0], I[i][0], G[j][0]), 0, min(G[i][1], I[j][1], I[i][1], G[j][1])), (max(G[i][0], I[j][0], I[i][0], G[j][0]), .55, max(G[i][1], I[j][1], I[i][1], G[j][1])))
            for t in range(max(1, int(d / 0.9))): p = lib.lerp2(lib.lerp2(G[i], I[i], .5), lib.lerp2(G[j], I[j], .5), (t + .5) / max(1, int(d / 0.9))); k += 1; K.P.col.append('plant %s %.2f 0.50 %.2f %.2f out' % (('juniper', 'gorse', 'dwarf_pine')[k % 3], *p, 0.7 + 0.25 * (k * 7 % 5) / 4))
    # THE FRAME: whoever stands before it has the whole city in it
    X, Y, D, z = 9.0, 9.6, 0.42, 9.0
    for a, b in (((-X - .55, 0, z - D), (-X, Y + .55, z + D)), ((X, 0, z - D), (X + .55, Y + .55, z + D)), ((-X, Y, z - D), (X, Y + .55, z + D)), ((-X, 0, z - D), (X, .40, z + D))): K.box('black', a, b)
    for s in (1, -1): K.box('neon_m' if s < 0 else 'neon_c', (s * X - (.05 if s > 0 else 0), .40, z - .06), (s * X + (0 if s > 0 else .05), Y, z + .06))
    K.box('neon_v', (-X, Y - .05, z - .06), (X, Y, z + .06)); K.box('neon_v', (-X, .40, z - .06), (X, .45, z + .06))
    if full:
        for s in (1, -1): K.solid((min(s * X, s * (X + .55)), 0, z - D), (max(s * X, s * (X + .55)), Y + .5, z + D))
        K.solid((-X, 0, z - D), (X, .40, z + D)); K.solid((-X, Y, z - D), (X, Y + .55, z + D))
        for x in (-6.0, 0.0, 6.0): neon.glow_lamp((x, 6.0, z - 2.5), (0, -1, .1), .35, 40, 80, 10, 'v')
        # the plan of the city, a table that shines; telescopes; benches
        K.box('black', (-1.7, 0, 14.6), (1.7, .82, 15.5)); K.poly('black', [(-1.8, .82, 15.6), (1.8, .82, 15.6), (1.8, 1.12, 14.5), (-1.8, 1.12, 14.5)][::-1], (0, 1, -.27)); neon.media('screen_lines', (1.7, .855, 15.52), (-1.7, .855, 15.52), (-1.7, 1.125, 14.55), (1.7, 1.125, 14.55), 9, 34.0, 11.0)
        K.solid((-1.8, 0, 14.5), (1.8, 1.1, 15.6))
        for x in (-10.5, -6.0, 6.0, 10.5):
            z1 = 16.2 if abs(x) < 8 else 14.2; K.cyl('metal_d', (x, 0, z1), (x, 1.18, z1), .07, 12, .045); K.cyl('metal_d', (x, 0, z1), (x, .03, z1), .22, 16)
            for s in (1, -1): K.cyl('white', (x + s * .075, 1.36, z1 - .24), (x + s * .075, 1.32, z1 + .26), .062, 12); K.cyl('glass_d' if False else 'black', (x + s * .075, 1.322, z1 + .255), (x + s * .075, 1.319, z1 + .28), .052, 12)
            K.box('neon_c', (x - .03, 1.20, z1 - .05), (x + .03, 1.29, z1 + .05)); K.solid((x - .16, 0, z1 - .2), (x + .16, 1.45, z1 + .25))
        for x in (-6.2, 0.0, 6.2):
            K.box('desk', (x - 1.7, .43, 3.4), (x + 1.7, .50, 3.95)); K.box('neon_c', (x - 1.6, .40, 3.42), (x + 1.6, .425, 3.45))
            for s in (1, -1): K.box('metal_d', (x + s * 1.3 - .06, 0, 3.5), (x + s * 1.3 + .06, .43, 3.85))
            K.solid((x - 1.7, 0, 3.4), (x + 1.7, .5, 3.95))
        for x, z2, s in ((14.4, -12.4, -1), (-9.6, -17.0, 1), (-15.8, 1.2, 1)):      # lamps: two by the way in
            a, b = sorted((x + s * .9, x - s * .07)); K.box('black', (x - .07, 0, z2 - .07), (x + .07, 4.6, z2 + .07)); K.box('black', (a, 4.5, z2 - .08), (b, 4.6, z2 + .08)); a, b = sorted((x + s * .85, x + s * .15)); K.box('led', (a, 4.485, z2 - .05), (b, 4.50, z2 + .05)); K.light(x + s * .5, 4.2, z2); K.solid((x - .1, 0, z2 - .1), (x + .1, 4.6, z2 + .1))
    # the little house at the back (wash rooms, the stair to the car park below): people come out of it and go into it, round a wall
    x0, x1, z0, z1 = 6.5, 11.3, -17.5, -14.2
    K.box('black', (x0 - .25, 2.75, z0 - .1), (x1 + .25, 2.95, z1 + .75)); K.box('neon_c', (x0 - .2, 2.70, z1 + .70), (x1 + .2, 2.74, z1 + .74))
    for a, b in (((x0, 0, z0), (x0 + .16, 2.75, z1)), ((x1 - .16, 0, z0), (x1, 2.75, z1)), ((x0, 0, z0), (x1, 2.75, z0 + .16)), ((x0, 0, z1 - .16), (7.2, 2.75, z1)), ((8.8, 0, z1 - .16), (x1, 2.75, z1))): K.box('metal_d' if full else 'black', a, b, col=full)
    if full:
        K.box('white', (x0 + .16, 0, -16.06), (9.75, 2.75, -15.94), col=True); K.box('soffit', (x0 + .16, 2.72, z0 + .16), (x1 - .16, 2.75, z1 - .16)); K.box('band', (x0 + .16, 0, z0 + .16), (x1 - .16, .012, z1 - .16), skip='xXyzZ')
        K.box('led', (x0 + .4, 2.70, -15.1), (x1 - .4, 2.72, -15.03)); K.box('led', (x0 + .4, 2.70, -16.75), (x1 - .4, 2.72, -16.68)); K.room_light(9.0, 2.55, -15.1, .35, down=True)
        street.panel('script_w', 9.1, 11.0, 1.35, 2.3, z1 + .012, 12, 6.0, 3.0)
    # a mast with a ring of light on it: the hill's own mark, seen from the road and from the city
    if K.LOD < 2:
        x, z2 = 12.0, -14.8; K.cyl('black', (x, 0, z2), (x, 13.0, z2), .16, 12 if full else 5, .09)
        neon.sign((x - .14, z2), (-1.0, 0.0), 6.2, 11.6, 1.0, 'script_c', 5)
        if full: K.solid((x - .2, 0, z2 - .2), (x + .2, 13, z2 + .2))


def make():
    """The package: its model, its lay-by (a road that leaves the one from home before the crest and comes back to it after), what the kit gives, who stands about."""
    import make_highmill as mk
    mk.make('ground', terrace, OUT)
    f = os.path.join(OUT, 'place.pkg'); old = open(f).read(); here = os.path.join(OUT, ID + '.places'); s = open(here).read()
    import re
    s = re.sub(r'^  at .*$', '  at %.0f %.3f %.0f' % (AT[0], AT[1] + 0.30, AT[2]), s, 1, re.M); open(here, 'w', newline='\n').write(s)      # (its paving 30 cm over the ground)
    piece = nearest()
    open(os.path.join(OUT, ID + '.roads'), 'w', newline='\n').write("""# The lay-by on the crest (tools/planet/neo_lookout.py).
%s

road bay
  via  %s
  width 5
  wear none
""" % ('\n'.join('meets ../city-old-mill/' + n for n in piece[0]), '  '.join('%.1f %.1f' % p for p in piece[1])))
    kit = [('stall', 9.5, -10.0, 0), ('terrace', 0.4, -11.0, 0), ('bikes', 2.0, -16.8, 0), ('corner', 15.3, -1.6, 3)]
    have = dict(l.split(None, 2)[1:2] + [l.rstrip()] for l in open(os.path.join(neo.plan.OUT, 'place.pkg')) if l.startswith('material '))
    want = {}
    for d in [k[0] for k in kit]:
        for g in neo_groups(os.path.join(neo.KIT, d + '.mesh')): want[g] = 1; want['%s.%s' % (d, g)] = 1
    want.update(dict.fromkeys(neo_groups(os.path.join(OUT, 'ground.mesh')), 1)); lost = [g for g in want if '.' not in g and g not in have and not any(('%s.%s' % (k[0], g)) in have for k in kit)]
    if lost: sys.exit('neo_lookout.py: no material for ' + ' '.join(lost))
    tiles = re.findall(r'^heights .*\n', old, re.M); i = old.find('# --- the roads'); roads = old[i:old.index('\n', old.index('# --- to here', i)) + 1] if i >= 0 else ''; v = re.search(r'^version (\d+)', old, re.M)
    r = ' roads:s' if roads else ''
    t = '# THE LOOKOUT OVER NEO CITY (tools/planet/neo_lookout.py; docs/systems/highmill.md "The lookout"). The road over it is made by\n#   vibe_sectors link assets/sectors home:mountain_road/west old-mill city-old-mill %s\n' % over()
    t += 'vibe-place 2\nid %s\nversion %s\nplaces %s.places\nclimate %d %d\n%sbox plot -18 -20 18 20 top 14\nroads %s.roads\nnav %s.nav\n\n' % (ID, v.group(1) if v else '1', ID, *GREEN, ''.join(tiles), ID, ID)
    t += ''.join('design %-7s model pkg:neo_kit/%s.mesh col pkg:neo_kit/%s.col\n' % (d[0], d[0], d[0]) for d in kit) + ''.join('plot %-7s 0 0 %d  %g 0 %g %d\n' % (d[0], d[3], d[1], d[2], j + 1) for j, d in enumerate(kit))
    t += 'plots read 1500 free 1800 shell s 430 480 props p 120 140 untraced plain l1 1100 1250 box l2\n\nstream ground ground.mesh read 2600 free 3000\ncol ground.col\n' + roads
    t += 'level near in 300 out 340 plots draw ground:s%s\nlevel plain in 1100 out 1250 plots draw ground:l1%s\nlevel far plots draw ground:l2%s\n\n' % (r, r, r.replace(':s', ':l2'))
    t += '\n'.join(l for n, l in have.items() if n in want and n not in ROADS) + '\n'
    open(f, 'w', newline='\n').write(t)
    # who is there: they come up from behind the hedge, look at the city, sit down, stand about
    L = ['# Who looks out here (tools/planet/neo_lookout.py).']; node = lambda n, x, z: L.append('node %s %.2f 0 %.2f' % (n, x, z)); link = lambda a, b: L.append('link %s %s' % (a, b))
    N = {'gate': (-14.4, -11.4), 'e1': (-12.0, -7.0), 'e2': (-12.6, 6.8), 'm1': (-3.1, 1.6), 'm2': (3.1, 1.6), 'm0': (-9.3, 1.6), 'w1': (9.3, 1.6), 'w0': (13.2, -4.4), 'n1': (4.4, -5.4), 'n2': (-6.5, -5.8), 'w2': (12.6, 6.8), 'f1': (12.4, 12.0), 'f2': (-12.4, 12.0), 's1': (4.0, 13.2), 's2': (-4.0, 13.2), 's3': (8.2, 13.6), 's4': (-8.2, 13.6), 'k': (9.5, -5.2), 'h0': (5.95, -13.1), 'h1': (8.0, -13.1), 'h2': (8.0, -15.1), 'h3': (10.4, -15.3), 'h4': (10.4, -16.7), 'b1': (-6.2, 2.55), 'b2': (0.0, 2.55), 'b3': (6.2, 2.55)}
    for m, p in N.items(): node(m, *p)
    for w in 'gate-e1 e1-n2 n2-n1 n1-k k-w0 w0-w1 w1-m2 m2-m1 m1-m0 m0-n2 n1-m2 n2-m1 w1-w2 w2-f1 f1-s3 s3-s1 s1-s2 s2-s4 s4-f2 f2-e2 e2-m0 e1-m0 n1-h0 h0-h1 h1-h2 h2-h3 h3-h4 b1-m0 b1-m1 b2-m1 b2-m2 b3-m2 b3-w1'.split(): link(*w.split('-'))
    L += ['villagers 9', 'nightlife 0.6', 'spot porch0 8.1 0 -16.75 1.57']
    for x, z in ((-4.6, 14.6), (3.4, 14.4), (-8.4, 14.9), (8.0, 14.9), (-12.6, 11.2), (12.8, 11.4)): L.append('spot terrace %.2f 0 %.2f %.2f  %.1f -60 %.1f' % (x, z, math.pi, -CX, -CZ))
    for x in (-6.9, -5.5, -0.7, 0.7, 5.5, 6.9): L.append('seat bench %.2f 0.50 3.68 3.14' % x)
    for a in (0.3, 2.4, 4.5): L.append('spot group %.2f 0 %.2f %.2f' % (-9.2 + .65 * math.sin(a), -3.2 - .65 * math.cos(a), a + math.pi))
    open(os.path.join(OUT, ID + '.nav'), 'w', newline='\n').write('\n'.join(L) + '\n')
    print('terrace    beside city-old-mill/%s; then: vibe_sectors roads assets/sectors/%s, and `neo_lookout.py` once more' % (' and '.join(piece[0]), ID))


def nearest():
    """Which pieces of the road from home go over the crest, and the line of the lay-by: off it before the crest and onto it again after, in this place's frame."""
    W = []; root = os.path.join(neo.ROOT, 'assets', 'sectors', 'city-old-mill')
    for n in sorted(os.listdir(root), key=int):
        at = next(l.split() for l in open(os.path.join(root, n, 'road.places')) if l.split()[:1] == ['at']); ox, oz = float(at[1]) - AT[0], float(at[3]) - AT[2]
        Q = [(float(w[1]) + ox, float(w[3]) + oz, n) for w in (l.split() for l in open(os.path.join(root, n, 'roads.ways'))) if w[:1] == ['p']]
        W += Q[1:] if W and math.dist(W[-1][:2], Q[0][:2]) < 0.1 else Q
    # (toward the city it lies on the road's left: off it 60 m before the point nearest to the terrace, on it again 60 m after; it leaves it at a clear angle: two edges that run on side by side would meet in a splinter)
    m = min(range(len(W)), key=lambda i: math.hypot(*W[i][:2])); out = []; pieces = {W[m][2]: 1}
    def at(s):
        i = m; r = 0.0; k = 1 if s > 0 else -1
        while 0 < i < len(W) - 1 and r < abs(s): r += math.dist(W[i][:2], W[i + k][:2]); i += k
        a, b = W[max(i - 1, 0)][:2], W[min(i + 1, len(W) - 1)][:2]; pieces[W[i][2]] = 1; l = math.dist(a, b); return W[i], ((b[1] - a[1]) / l, -(b[0] - a[0]) / l)
    side = 1 if at(0)[1][0] * W[m][0] + at(0)[1][1] * W[m][1] < 0 else -1
    for s, o in ((-60, 0), (-55.5, 5.5), (-47, 10.5), (-34, 13.4), (-17, 14.5), (0, 14.8), (17, 14.5), (34, 13.4), (47, 10.5), (55.5, 5.5), (60, 0)): p, v = at(s); out.append((p[0] + v[0] * o * side, p[1] + v[1] * o * side))
    return list(pieces), out


ROADS = 'r_asphalt r_dirt r_verge r_paint r_rail r_post r_black r_red r_glint'.split()
def neo_groups(path): return {l.split()[1].split('.', 1)[1] for l in open(path) if l.startswith('mesh ')}


if __name__ == '__main__':
    for s in [a for a in sys.argv[1:] if a != '-v'] or ['terrace']: {'hill': hill, 'terrace': make}[s]()

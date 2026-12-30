# WHAT FLIES OVER HIGHMILL (make_highmill.py; docs/systems/highmill.md "What flies"): small craft in lanes between the towers and round them.
#
# A LANE IS A CIRCLE, and all its craft are one part of the model that turns about the circle's middle (highmill.logic: `prop <lane> .. spin`).
# So a hundred craft are eight matrices a frame, no rule runs for them, and where each one is follows from the clock alone.
#
# The lanes were looked for where walls stand near on both sides and nothing in the way: `python tools/planet/highmill_air.py` measures how
# far each stays from every tower, screen and bridge (CLEAR metres at least) - after a new building, or a new lane.
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import tri, box, poly, move, part, add, sub, mul, norm, cross, dot
import highmill_plan as plan

CLEAR = 7.0
BIG = 1.3      # (a little larger than life: they are seen from hundreds of metres)
# name, the circle's middle (x, z), its height, its radius, metres a second (minus: the other way round), craft, paint, the colour underneath, buses among them
LANES = [
    ('air1', (90, 140), 34, 62, 13, 7, 'fly_y', 'fly_c', 0),
    ('air2', (-65, -5), 46, 86, -16, 9, 'fly_k', 'fly_m', 0),
    ('air3', (65, -5), 58, 86, 17, 10, 'fly_w', 'fly_c', 1),
    ('air4', (-5, 140), 66, 148, -22, 16, 'fly_y', 'fly_m', 2),
    ('air5', (-50, -40), 84, 50, 13, 6, 'fly_r', 'fly_c', 0),
    ('air6', (-5, 20), 96, 136, 24, 15, 'fly_k', 'fly_c', 2),
    ('air7', (85, 40), 122, 68, -18, 7, 'fly_w', 'fly_m', 0),
    ('air8', (10, 140), 136, 142, 26, 13, 'fly_r', 'fly_c', 2),
]


def loft(g, S, n=12):
    """A hull through sections (x, middle y, half width, half height, how square), its nose toward +x; smooth, closed at both ends."""
    def ring(s):
        x, yc, w, h, q = s; e = 2.0 / q
        f = lambda v: math.copysign(abs(v) ** e, v)
        return [(x, yc + h * f(math.sin(K.TAU * i / n)), w * f(math.cos(K.TAU * i / n))) for i in range(n)]
    R = [ring(s) for s in S]
    def nn(i, j):
        a, b = R[max(i - 1, 0)][j], R[min(i + 1, len(R) - 1)][j]
        c = cross(sub(R[i][(j + 1) % n], R[i][j - 1]), sub(b, a))
        o = (0.0, R[i][j][1] - S[i][1], R[i][j][2])
        return norm(c if dot(c, o) >= 0 else mul(c, -1.0))
    N = [[nn(i, j) for j in range(n)] for i in range(len(R))]
    for i in range(len(R) - 1):
        for j in range(n):
            k = (j + 1) % n
            for t in ((i, j), (i, k), (i + 1, k)), ((i, j), (i + 1, k), (i + 1, j)):
                p = [R[a][b] for a, b in t]; m = [N[a][b] for a, b in t]
                f = cross(sub(p[1], p[0]), sub(p[2], p[0]))
                if dot(f, add(m[0], add(m[1], m[2]))) < 0: p, m = [p[0], p[2], p[1]], [m[0], m[2], m[1]]
                tri(g, *p, tuple(m))
    poly(g, R[0], (-1, 0, 0)); poly(g, R[-1], (1, 0, 0))


def pod(x, z, r, l, paint, under):
    """What carries it: a ring in a short nacelle, alight underneath."""
    with move(0, 0, z):
        loft(paint, [(x - l, 0.10, r * 0.55, 0.10, 2.4), (x - l * 0.6, 0.10, r, 0.20, 2.8), (x + l * 0.6, 0.10, r, 0.20, 2.8), (x + l, 0.12, r * 0.5, 0.09, 2.4)], 8)
        poly(under, [(x - l * 0.62, -0.125, -r * 0.66), (x + l * 0.62, -0.125, -r * 0.66), (x + l * 0.62, -0.125, r * 0.66), (x - l * 0.62, -0.125, r * 0.66)], (0, -1, 0))


def craft(paint, under):
    """A small one, 5.6 m before BIG: a low hull with a glass canopy, four pods, a bar of light before and behind."""
    loft(paint, [(-2.75, 0.62, 0.62, 0.16, 3.0), (-2.45, 0.60, 0.86, 0.30, 3.2), (-1.2, 0.55, 0.98, 0.42, 3.0), (0.6, 0.50, 0.98, 0.42, 3.0), (1.9, 0.42, 0.88, 0.33, 2.8), (2.6, 0.36, 0.66, 0.20, 2.6), (2.85, 0.34, 0.40, 0.09, 2.4)])
    loft('fly_glass', [(-1.75, 0.86, 0.46, 0.10, 2.4), (-0.95, 0.96, 0.72, 0.36, 2.4), (0.15, 0.98, 0.74, 0.42, 2.3), (1.05, 0.84, 0.64, 0.26, 2.3), (1.75, 0.66, 0.42, 0.08, 2.2)], 10)
    for x, l in ((1.45, 0.72), (-1.65, 0.80)):
        for z in (1.18, -1.18): pod(x, z, 0.40, l, paint, under)
    poly(paint, [(-2.7, 0.80, 0.0), (-1.9, 0.90, 0.0), (-2.75, 1.42, 0.0), (-2.95, 1.42, 0.0)], (0, 0, 1)); poly(paint, [(-2.7, 0.80, -0.03), (-1.9, 0.90, -0.03), (-2.75, 1.42, -0.03), (-2.95, 1.42, -0.03)], (0, 0, -1))
    for z in (0.52, -0.52): box('fly_head', (2.42, 0.36, z - 0.24), (2.83, 0.50, z + 0.24))
    box('fly_tail', (-2.80, 0.58, -0.62), (-2.68, 0.74, 0.62))
    poly(under, [(-1.7, 0.118, -0.10), (1.6, 0.075, -0.10), (1.6, 0.075, 0.10), (-1.7, 0.118, 0.10)], (0, -1, 0))


def bus(paint, under):
    """A long one, 13 m, its windows lit."""
    loft(paint, [(-6.4, 1.30, 0.95, 0.70, 4.0), (-6.1, 1.25, 1.22, 1.05, 4.5), (4.6, 1.25, 1.22, 1.05, 4.5), (6.0, 1.10, 1.10, 0.80, 3.4), (6.6, 0.95, 0.70, 0.40, 2.8)], 16)
    for s in (1, -1):
        z = s * 1.235
        poly('fly_win', [(-5.6, 1.30, z), (4.3, 1.30, z), (4.3, 1.88, z), (-5.6, 1.88, z)], (0, 0, s))
        for i in range(8): box(paint, (-5.7 + 1.42 * i, 1.26, z - 0.02), (-5.6 + 1.42 * i, 1.92, z + 0.02))
        poly(under, [(-5.8, 0.62, z), (4.8, 0.62, z), (4.8, 0.70, z), (-5.8, 0.70, z)], (0, 0, s))
        for x in (4.0, -4.4): pod(x, s * 1.75, 0.62, 1.15, paint, under)
        box('fly_head', (6.05, 0.86, s * 0.55 - 0.32), (6.52, 1.04, s * 0.55 + 0.32))
    box('fly_tail', (-6.46, 1.52, -0.86), (-6.36, 1.70, 0.86))


def air():
    if K.LOD: return
    with part('dragon'): dragon()
    for name, (cx, cz), y, R, v, n, paint, under, buses in LANES:
        q = random.Random(name)
        gaps = [1.0 + 1.6 * q.random() ** 2 for _ in range(n)]; a = q.random() * 360.0
        with part(name):
            for i in range(n):
                off, up = q.uniform(-1.7, 1.7), q.uniform(-1.1, 1.1)
                with move(cx, y + up, cz, a), move(0, 0, R + off, 0.0 if v > 0 else 180.0):
                    p = list(K.P.G.items()); at = {g: len(v) for g, v in p}; c = K.xp((0, 0, 0))
                    (bus if i * buses // n != (i + 1) * buses // n else craft)(paint, under)
                    for g, t in K.P.G.items(): t[at.get(g, 0):] = [(add(c, mul(sub(q_[0], c), BIG)), q_[1], q_[2]) for q_ in t[at.get(g, 0):]]
                a += 360.0 * gaps[i] / sum(gaps)


# THE DRAGON: a swarm of drones with a lamp each, that flies round the needle at night (hidden by day: highmill.logic). It follows its own body, so
# that turning the whole of it about the needle is flying. Its middle, height, radius, metres a second.
DRAGON = ((8, 260), 194, 56, 13)


def dragon():
    if K.LOD: return
    (cx, cz), Y, R, v = DRAGON
    S = 0.42      # (a lamp's half size)
    def lamp(g, p, k=1.0):
        a = [add(p, mul(d, S * k)) for d in ((1, 0, 0), (0, 0, 1), (-1, 0, 0), (0, 0, -1))]; t, b = add(p, (0, S * k, 0)), add(p, (0, -S * k, 0))
        for i in range(4): tri(g, a[i], a[(i + 1) % 4], t); tri(g, a[(i + 1) % 4], a[i], b)
    # its back's line: m metres behind the head, on the circle, up and down and in and out in waves
    def back(m):
        a = -m / R; r = R + 4.5 * math.sin(m / 17.0 + 0.6) * min(m / 30.0, 1.0)
        return (cx + r * math.sin(a), Y + 8.5 * math.sin(m / 21.0) * min(m / 26.0, 1.0), cz + r * math.cos(a))
    def frame(m):
        f = norm(sub(back(m - 0.5), back(m + 0.5))); o = norm(cross((0, 1, 0), f)); return back(m), f, o, cross(f, o)
    def at(m, fwd, side, up):
        p, f, o, u = frame(m); return add(p, add(mul(f, fwd), add(mul(o, side), mul(u, up))))
    LEN = 262.0
    thick = lambda m: 3.0 + 1.5 * math.sin(math.pi * min(m / 150.0, 1.0)) if m < 75 else 4.5 * max(1.0 - (m - 75) / (LEN - 75), 0.0) ** 0.8 + 0.25
    tone = lambda m: 'dr_gold' if m < 58 else 'dr_red' if m < 128 else 'dr_violet' if m < 196 else 'dr_cyan'
    n = 0; m = 0.0
    while m < LEN:      # its scales: rings, each turned half a step from the last
        r = thick(m); k = max(int(round(K.TAU * r / 2.5)), 3)
        for i in range(k):
            w = K.TAU * (i + 0.5 * (n % 2)) / k; lamp('dr_belly' if math.sin(w) < -0.8 and m < 210 else tone(m), at(m, 0.0, r * math.cos(w), r * math.sin(w)))
        if n % 2 == 0:      # the comb on its back
            h = 1.2 + 0.55 * r
            for j in range(1, 3): lamp('dr_belly', at(m, -0.7 * j, 0.0, r + h * j / 2))
        m += 2.1; n += 1
    for i in range(7):      # the tail's brush
        for j in range(1, 7): lamp('dr_cyan', at(LEN, -1.5 * j, 0.55 * j * math.sin((i - 3) * 0.42), 0.75 * j * math.cos((i - 3) * 0.42) * (1 if i % 2 else -1)))
    for m0, s in ((44, 1), (47, -1), (126, 1), (129, -1)):      # four legs, their claws spread
        r = thick(m0)
        for j in range(8): lamp(tone(m0), at(m0, -0.35 * j, s * (r + 0.75 * j), -0.6 * r - 1.0 * j + 0.13 * j * j))
        for c in range(-1, 3):
            for j in range(1, 4): lamp('dr_belly', at(m0, -2.6 + 1.1 * j, s * (r + 5.6 + 0.35 * j) + 1.0 * c, -0.6 * r - 1.2 - 0.55 * j))
    # the head: the skull, two jaws, nostrils, eyes, horns, beard and whiskers (metres forward of the neck, aside, up)
    H = lambda f, s, u, g='dr_gold', k=1.0: lamp(g, at(0.0, f, s, u), k)
    for i in range(6):
        x = 0.6 + 1.9 * i; w = [3.2, 3.5, 3.2, 2.5, 2.1, 1.6][i]; h = [3.0, 3.3, 2.8, 1.9, 1.7, 1.3][i]
        for j in range(9):
            q = math.pi * j / 8; H(x, w * math.cos(q), 0.9 + h * math.sin(q))
    for i in range(6):      # (the lower jaw hangs open)
        for s in (-1, 0, 1): H(1.2 + 1.8 * i, s * (2.5 - 0.24 * i), -1.4 - 0.52 * i, 'dr_red' if s == 0 else 'dr_gold')
    for i in range(5):
        for s in (-1, 1): H(3.4 + 1.6 * i, s * (2.1 - 0.16 * i), 0.0, 'dr_white', 0.6); H(3.0 + 1.6 * i, s * (1.9 - 0.16 * i), -1.6 - 0.45 * i, 'dr_white', 0.6)
    for s in (-1, 1):
        H(5.0, s * 2.5, 3.1, 'dr_white', 2.0); H(4.2, s * 2.6, 3.6, 'dr_white', 1.2); H(10.6, s * 0.8, 2.6, 'dr_red', 1.3)
        for j in range(9): H(0.6 - 1.25 * j, s * (1.6 + 0.42 * j), 4.0 + 0.95 * j - 0.055 * j * j, 'dr_belly')
        for j in range(3): H(-4.6 + 0.9 * j, s * (3.5 + 0.7 * j), 7.6 + 0.9 * j, 'dr_belly')      # (a horn's branch)
        for j in range(17): H(10.0 - 1.05 * j, s * (2.0 + 5.2 * math.sin(j / 7.5)), 1.4 + 2.3 * math.sin(j / 3.1), 'dr_cyan', 0.85)
        for j in range(1, 8): H(-1.2 * j, s * (3.0 + 0.62 * j), 1.6 - 0.10 * j, 'dr_red')      # (its mane)
        for j in range(1, 8): H(-1.1 * j, s * (2.5 + 0.40 * j), 3.4 + 0.50 * j, 'dr_red')
        for j in range(1, 7): H(-0.9 * j, s * (2.3 + 0.50 * j), -1.2 - 0.65 * j, 'dr_red')
    for j in range(7): H(9.0 - 0.9 * j, 0.0, -4.0 - 0.85 * j + 0.05 * j * j, 'dr_belly')


def write_logic():
    """highmill.logic's lanes: the middle of each and how fast it goes round."""
    L = ['prop %-5s at %g %g %g axis y spin %.4f' % (n, c[0], y, c[1], math.degrees(v / R)) for n, c, y, R, v, *_ in LANES]
    c, y, R, v = DRAGON; L.append('prop dragon at %g %g %g axis y hidden spin %.4f' % (c[0], y, c[1], math.degrees(v / R)))
    plan.between(os.path.join(plan.OUT, 'highmill.logic'), '# --- the lanes', '# --- to here (lanes)', '\n'.join(L) + '\n')


def check():
    import numpy as np
    from scipy import ndimage
    S, X0, Z0, NX, NZ = 2.0, -300, -300, 300, 340
    ALL = [(l[0], l[1], l[2], l[3], 6.0) for l in LANES] + [('dragon', *DRAGON[:3], 18.0)]      # (name, middle, height, radius, how far it reaches up and down)
    Y = {l[2]: l[4] for l in ALL}; occ = {y: np.zeros((NZ, NX), bool) for y in Y}
    seen = {}
    for l in open(os.path.join(plan.OUT, 'place.pkg')):
        w = l.split()
        if not w or w[0] != 'plot': continue
        n, mir, turn, x, y, z = w[1], int(w[2]), int(w[4]), float(w[5]), float(w[6]), float(w[7])
        if n not in seen:
            V = []; use = False
            f = os.path.join(plan.OUT, n + '.mesh')
            for m in open(f if os.path.exists(f) else os.path.join(plan.OUT, '..', '..', 'kits', 'neo', n + '.mesh')):
                if m[0] == 'm': use = m.split()[1].split('.')[0] in ('s', 'l1')
                elif use: V.append(m.split()[:3])
            seen[n] = np.array(V, float).reshape(-1, 3, 3)
        T = seen[n] * np.array([-1.0 if mir else 1.0, 1, 1]); c, s = [(1, 0), (0, 1), (-1, 0), (0, -1)][turn]
        P = np.stack([c * T[..., 0] + s * T[..., 2] + x, T[..., 1] + y, -s * T[..., 0] + c * T[..., 2] + z], -1)
        for h in Y:
            Q = P[(P[..., 1].min(1) < h + Y[h]) & (P[..., 1].max(1) > h - Y[h])]
            if not len(Q): continue
            e = np.linalg.norm(Q - np.roll(Q, 1, 1), axis=2).max(1); K_ = np.minimum(np.ceil(e / 1.6), 220).astype(int)
            for k in np.unique(K_):
                q = Q[K_ == k]; i, j = np.meshgrid(np.arange(k + 1), np.arange(k + 1)); m = i + j <= k; i, j = i[m] / max(k, 1), j[m] / max(k, 1)
                for f in range(0, len(q), 2000):
                    r = q[f:f + 2000]; p = (r[:, None, 0] + (r[:, None, 1] - r[:, None, 0]) * i[None, :, None] + (r[:, None, 2] - r[:, None, 0]) * j[None, :, None]).reshape(-1, 3)
                    p = p[abs(p[:, 1] - h) < Y[h]]; ix, iz = ((p[:, 0] - X0) / S).astype(int), ((p[:, 2] - Z0) / S).astype(int)
                    g = (ix >= 0) & (ix < NX) & (iz >= 0) & (iz < NZ); occ[h][iz[g], ix[g]] = True
    ok = True
    for name, (cx, cz), y, R, _ in ALL:
        d = ndimage.distance_transform_edt(~occ[y]) * S; a = np.linspace(0, 2 * math.pi, 2000)
        D = d[((cz + R * np.cos(a) - Z0) / S).astype(int), ((cx + R * np.sin(a) - X0) / S).astype(int)]
        print('%s %.0f m high: nothing nearer than %.0f m' % (name, y, D.min())); ok &= bool(D.min() >= (CLEAR if name != 'dragon' else 14.0))      # (the dragon winds 5 m in and out, and has legs)
    for i, a in enumerate(LANES):
        for b in LANES[:i]:
            if abs(a[2] - b[2]) < 7 and abs(a[3] - b[3]) - 5 < math.dist(a[1], b[1]) < a[3] + b[3] + 5: print('%s and %s cross %d m apart in height' % (a[0], b[0], abs(a[2] - b[2]))); ok = False
    return ok


if __name__ == '__main__': sys.exit(0 if check() else 'highmill_air.py: a lane is too near')

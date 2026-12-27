# THE WALKING TRAILS (levels/city/world/home.trails -> levels/city/world/home.trailnet). numpy + scipy; run from the project root:
#   python tools/trails/make_trails.py [<build folder with vibe_roadbake.exe>] [--picture <folder>]
# After home.trails' own it takes the footpaths the world found by itself (home.trails.found, find_trails.py): the same three steps.
# 1. THE WAY: the cheapest walk over the land's own heights (4 m stations, 32 directions; a metre costs more the steeper it
#    is, so bends come by themselves on a steep face), smoothed.
# 2. THE FEET: a tread, wider where it is steep or wet, with a second line beside it in stretches; the sod gone, the earth
#    pressed a few centimetres.
# 3. THE RAIN: drops run over the strip (4 m either side, the land's real slope with the tread in it), more of them from
#    the uphill side. A drop carries what its speed and the slope allow: it cuts where it runs fast - bare earth many times
#    sooner than sod -, and drops it where the slope eases: gullies down the steep tread, fans of silt below them. Banks
#    steeper than earth holds slump.
# THE FILE is what the shaders read (shaders/trails.glsl; the CPU's reader: src/engine/trails.h), little-endian 32-bit words:
#   0 'TRL1'  1 cells x  2 cells z  3 segments  4 x0 (float)  5 z0  6 a cell's side  7 first word of the cells
#   8 of the lists  9 of the segments  10 of the strips  11 texels across  12 metres a texel across  13 along  14 rows  15 words
#   a cell: first entry << 8 | how many; an entry: a segment's number; a segment (8 words, floats): a.xz, b.xz, row at a,
#   row at b, trail's number, what lies round it (bytes: woods at a, at b, mud at a, at b); a texel: r bare earth, g height (-0.36 .. +0.12 m), b stones washed clean, a silt
import sys, os, subprocess, tempfile, numpy as np
from concurrent.futures import ProcessPoolExecutor
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates, distance_transform_edt

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
args = sys.argv[1:]
PIC = None
if '--picture' in args:
    i = args.index('--picture'); PIC = args[i + 1]; del args[i:i + 2]
EXE = os.path.join(ROOT, args[0] if args else 'build', 'vibe_roadbake.exe')
DS, DD, NA, SEG = 0.25, 0.125, 64, 2.0
LO, HI = -0.36, 0.12
POSTS, CAIRNS, BENCHES, THINGS, CAMPS = [], [], [], [], []; CAMPS_WANTED = [0]

def near(p):
    """At points: height, then find_trails.py ground()'s: metres to a stream's edge, its surface, half width, flow x, z, metres across, river, woods."""
    fd, f = tempfile.mkstemp(); os.close(fd); np.savetxt(f, p, fmt='%.3f')
    o = subprocess.run([EXE, '--baked', '--at', f, '--near'], capture_output=True, text=True, cwd=ROOT).stdout; os.remove(f)
    v = np.array([l.split()[3:4] + l.split()[5:] for l in o.splitlines() if l.count(' ') == 12 and l[0] in '-0123456789'], float); assert len(v) == len(p)
    return v

def heights(x, z, avoid=False):
    fd, f = tempfile.mkstemp(); os.close(fd)
    np.savetxt(f, np.column_stack([x.ravel(), z.ravel()]), fmt='%.3f')
    o = subprocess.run([EXE, '--baked', '--at', f] + ['--avoid'] * avoid, capture_output=True, text=True, cwd=ROOT).stdout
    os.remove(f)
    k = 4 if avoid else 3
    v = np.array([l.split()[3:] for l in o.splitlines() if l.count(' ') == k and l[0] in '-0123456789'], float)
    assert len(v) == x.size, 'vibe_roadbake --at answered %d of %d' % (len(v), x.size)
    return (v[:, 0].reshape(x.shape), v[:, 1].astype(int).reshape(x.shape)) if avoid else v[:, 0].reshape(x.shape)

def read(path):
    out = []; rule = False
    for l in open(path):
        w = l.split('#')[0].split()
        if not w: continue
        if w[0] == 'find': rule = True; continue        # (find_trails.py's rules, up to the next block)
        if w[0] in ('trail', 'post', 'cairn', 'bench', 'camps'): rule = False
        if rule: continue
        if w[0] == 'trail': out.append(dict(name=w[1], grade=.14, use=.7, above=-1e9, box=120., cairns=0., stone=0., found=0., river=0., at=[], over=[]))
        elif w[0] == 'post': POSTS.append(dict(name=w[1], at=(float(w[2]), float(w[3])), side=float(w[4]), arms=[]))
        elif w[0] == 'camps': CAMPS_WANTED[0] = int(w[1])
        elif w[0] == 'arm': POSTS[-1]['arms'].append((w[1], 1 if w[2] == '+' else -1, float(w[3]), ' '.join(w[4:])))
        elif w[0] == 'bench': BENCHES.append(tuple(map(float, w[1:5])))
        elif w[0] == 'cairn': CAIRNS.append(tuple(map(float, w[1:4])))
        elif w[0] == 'at': out[-1]['at'].append((float(w[1]), float(w[2])))
        elif w[0] == 'over': out[-1]['over'].append((len(out[-1]['at']), *map(float, w[1:7]), w[7])); out[-1]['at'] += [(float(w[1]), float(w[2])), (float(w[3]), float(w[4]))]
        elif w[0] in ('grade', 'use', 'above', 'box', 'cairns', 'stone', 'found', 'river'): out[-1][w[0]] = float(w[1])
        else: raise SystemExit('home.trails: ' + l)
    return out

def built():
    """The places' outlines (home.places and the packages'), for the found ones: they were not laid by hand round what stands there."""
    out = []; import glob
    for f in [os.path.join(ROOT, 'levels/city/world/home.places')] + sorted(glob.glob(os.path.join(ROOT, 'levels/city/places/*/*.places'))):
        name = ''
        for l in open(f, encoding='utf8'):
            w = l.split('#')[0].split()
            if len(w) > 1 and w[0] == 'place': name = w[1]
            if name == 'home_tile' or w[:1] != ['shape']: continue
            if w[1] == 'rect': a = list(map(float, w[2:6])); out.append((min(a[0], a[2]), min(a[1], a[3]), max(a[0], a[2]), max(a[1], a[3])))
            elif w[1] == 'disc': x, z, q = map(float, w[2:5]); out.append((x - q, z - q, x + q, z + q))
    return out

def vn(x, seed):       # value noise along a line
    r = np.random.default_rng(seed).random(4096); i = np.floor(x).astype(int); f = x - i; f = f * f * (3 - 2 * f)
    return r[i % 4096] * (1 - f) + r[(i + 1) % 4096] * f

def way(T):
    P = np.array(T['at']); st = 4.0
    lo, hi = P.min(0) - T['box'], P.max(0) + T['box']
    xs, zs = np.arange(lo[0], hi[0], st), np.arange(lo[1], hi[1], st)
    h, no = heights(*np.meshgrid(xs, zs), True); bar = 1 + 60. * (no & 11 > 0) + 25. * (no & 4 > 0)
    if T['found']:
        for a, b, c, d in built(): bar[np.ix_((zs > b - 3) & (zs < d + 3), (xs > a - 3) & (xs < c + 3))] = 60.
    if T['river']:
        bar[no & 2 > 0] = 900.                     # (a riverside walk keeps to the water, but not in the wet of its edge)
        gx, gz = np.meshgrid(xs, zs); D = near(np.column_stack([gx.ravel(), gz.ravel()]))[:, 1].reshape(h.shape)
        bar *= np.where(D < 1.6, 4., np.where(D < 13, .45, np.where(D < 26, .7, 1.)))
        for _, ax, az, bx, bz, *_r in T['over']:      # (... but down to a way over, on its own bank, and nowhere else)
            for x, z, tx, tz in ((ax, az, bx, bz), (bx, bz, ax, az)):
                mine = (np.hypot(gx - x, gz - z) < 9) & ((gx - x) * (tx - x) + (gz - z) * (tz - z) < 1.5 * np.hypot(tx - x, tz - z)); bar[mine] = np.where(np.abs(h - _r[1])[mine] < 4, 1., bar[mine])
    nz, nx = h.shape; idx = np.arange(nx * nz).reshape(nz, nx)
    rows, cols, cost = [], [], []
    for dz in range(-3, 4):
        for dx in range(-3, 4):
            if (dx, dz) == (0, 0) or np.gcd(dx, dz) != 1: continue
            a = (slice(max(0, -dz), nz - max(0, dz)), slice(max(0, -dx), nx - max(0, dx)))
            b = (slice(max(0, dz), nz - max(0, -dz)), slice(max(0, dx), nx - max(0, -dx)))
            L = st * np.hypot(dx, dz); g = np.abs(h[b] - h[a]) / L
            c = L * (1 + (g / T['grade']) ** 2 + 12 * np.maximum(g - 1.6 * T['grade'], 0) / T['grade'])
            c = c * np.where((h[a] < T['above']) | (h[b] < T['above']), 60, 1); most = np.maximum(bar[a], bar[b])
            if T['found'] and max(abs(dx), abs(dz)) > 1:         # (what a long step goes over counts too: a brook is narrower than three stations)
                j0, i0 = np.mgrid[a[0], a[1]]
                for u in (.25, .5, .75): most = np.maximum(most, bar[np.rint(j0 + u * dz).astype(int), np.rint(i0 + u * dx).astype(int)])
            c = c * most
            rows.append(idx[a].ravel()); cols.append(idx[b].ravel()); cost.append(c.ravel())
    G = coo_matrix((np.concatenate(cost), (np.concatenate(rows), np.concatenate(cols))), shape=(nx * nz,) * 2).tocsr()
    node = lambda p: int(round((p[1] - lo[1]) / st)) * nx + int(round((p[0] - lo[0]) / st))
    line = []
    straight = {o[0] for o in T['over']}
    for i_, (a, b) in enumerate(zip(P[:-1], P[1:])):
        if i_ in straight: line += [tuple(a + (b - a) * u) for u in np.linspace(0, 1, 9)[:-1]]; continue
        _, pred = dijkstra(G, indices=node(a), return_predecessors=True)
        n, leg = node(b), []
        while n >= 0 and n != node(a): leg.append((xs[n % nx], zs[n // nx])); n = pred[n]
        line += [tuple(a)] + leg[::-1][:-1]
    line = np.array(line + [tuple(P[-1])])
    def even(p, step):
        s = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]
        t = np.linspace(0, s[-1], max(2, int(round(s[-1] / step)) + 1))
        return np.column_stack([np.interp(t, s, p[:, 0]), np.interp(t, s, p[:, 1])])
    # (a bend smoothed over something it went round: pushed back by smoothing less there)
    p = even(line, 1.0); q = np.column_stack([gaussian_filter1d(p[:, k], 4.5, mode='nearest') for k in (0, 1)])
    e = np.minimum(1, np.minimum(np.arange(len(p)), np.arange(len(p))[::-1]) / 12)[:, None]
    c = heights(q[:, 0], q[:, 1], True)[1] & 11 > 0
    if c.any(): k = np.clip(gaussian_filter1d(c.astype(float), 10) * 4, 0, 1)[:, None]; q = q * (1 - k) + k * np.column_stack([gaussian_filter1d(p[:, j], 1.5, mode='nearest') for j in (0, 1)])
    if T['found']:                               # (up a slope the turns stay tight, as people tread them: smoothed away they were one lazy curve)
        g = np.abs(gaussian_filter1d(np.gradient(heights(p[:, 0], p[:, 1])), 8)); k = np.clip(gaussian_filter1d(np.clip((g - .10) / .06, 0, 1), 5), 0, 1)[:, None]
        q = q * (1 - k) + k * np.column_stack([gaussian_filter1d(p[:, c_], 1.7, mode='nearest') for c_ in (0, 1)])
    p = q * e + p * (1 - e)
    # (nobody walks a drawn curve: half a metre this way and that)
    t = np.gradient(p, axis=0); t /= np.hypot(*t.T)[:, None] + 1e-9; s = np.arange(len(p))
    w = (vn(s / 11, 5) - .5) * 1.5 + (vn(s / 4.3, 6) - .5) * .45
    p = p + np.column_stack([-t[:, 1], t[:, 0]]) * (gaussian_filter1d(w, 1.2) * e[:, 0])[:, None]
    for _, ax, az, bx, bz, *_r in T['over']:    # (over a brook: straight, from bank to bank)
        a, b = np.array([ax, az]), np.array([bx, bz]); i, j = np.argmin(np.hypot(*(p - a).T)), np.argmin(np.hypot(*(p - b).T)); u = (b - a) / np.hypot(*(b - a)); off = a + np.outer((p - a) @ u, u) - p
        off[:i] = (a - p[i]); off[j:] = (b - p[j]); off[i] = a - p[i]; off[j] = b - p[j]; k = np.arange(len(p)); p = p + off * np.clip(1 - np.maximum(i - k, k - j) / 6, 0, 1)[:, None]
    p = even(p, DS); c = heights(p[8:-8:4, 0], p[8:-8:4, 1], True)[1]
    for bit, what in ((1, 'lava'), (2, 'water'), (4, 'a road'), (8, 'a giant boulder')):
        if (c & bit).any(): i = np.nonzero(c & bit)[0]; print('  !! %s: %d m over %s, first at %.0f %.0f' % (T['name'], i.size, what, *p[8 + 4 * i[0]]))
    n = (len(p) - 1) // int(SEG / DS) * int(SEG / DS) + 1
    return p[:n]

def cuts(T, p):
    """The short cuts: at a sharp turn on a slope those in a hurry go straight from leg to leg, and rain follows them."""
    out = []; r = np.random.default_rng(int(abs(p[0, 0])) + 3); w = int(8 / DS); i = 2 * w; g = lambda a, b: np.subtract(*heights(np.array([b[0], a[0]]), np.array([b[1], a[1]])))
    while i < len(p) - 2 * w and len(out) < 7:
        a, b = p[i] - p[i - w], p[i + w] - p[i]; c = (a @ b) / (np.hypot(*a) * np.hypot(*b) + 1e-9)
        if c > -.25: i += 4; continue
        j = i + int(np.argmin([((p[k] - p[k - w]) @ (p[k + w] - p[k])) for k in range(i, min(i + w, len(p) - w))])); i = j + 2 * w     # (the turn itself)
        l0, l1 = int(r.uniform(6.5, 11) / DS), int(r.uniform(6.5, 11) / DS)
        if j - l0 < 8 or j + l1 > len(p) - 9 or r.random() < .2: continue
        A, B = p[j - l0], p[j + l1]; L = np.hypot(*(B - A))
        if not 4.5 < L < 18 or not .19 < abs(g(A, B)) / L < .80: continue
        u = (B - A) / L; m = np.array([-u[1], u[0]]); t = np.linspace(.35 / L, 1 - .35 / L, max(3, int((L - .7) / DS) + 1)); q = A + np.outer(t, B - A) + np.outer(np.sin(np.pi * t) * r.uniform(-.6, .6) + (vn(t * L / 2.1, 9 + j % 90) - .5) * .5 * np.sin(np.pi * t), m)
        n = (len(q) - 1) // int(SEG / DS) * int(SEG / DS) + 1
        if n < 17: continue
        out.append((dict(T, name='%s_c%d' % (T['name'], len(out)), use=float(r.uniform(.16, .34)), cairns=0., over=[], cut=1), q[:n]))
    return out

def camps(TR, W, n):
    """Where hikers pitch their tents: level dry ground a little off a trail, in the edge of a wood, by water if there is any, far from
    the road's end and from each other. Each gets its own trodden ground - a way in and round the fire - as one more (short) trail."""
    C = []; every = np.concatenate([p[::4] for p in W]); B = built(); a8 = np.arange(8) * np.pi / 4; ring = np.column_stack([np.cos(a8), np.sin(a8)])
    for ti, (T, p) in enumerate(zip(TR, W)):
        if T.get('cut') or T['cairns'] or len(p) * DS < 300: continue
        for s in np.arange(130, len(p) * DS - 130, 9):
            i = int(s / DS); t = p[i + 12] - p[i - 12]; t /= np.hypot(*t)
            for side in (-1, 1):
                for off in (11.5, 15., 19.):
                    q = p[i] + np.array([-t[1], t[0]]) * side * off
                    if np.hypot(*(every - q).T).min() < 9.5 or any(b[0] - 25 < q[0] < b[2] + 25 and b[1] - 25 < q[1] < b[3] + 25 for b in B): continue
                    C.append((ti, i, *q))
    C = np.array(C); Q = C[:, 2:4]; v = near(Q); X = np.concatenate([Q[:, None], Q[:, None] + ring * 3.2, Q[:, None] + ring * 6.2], 1)
    H = heights(X[..., 0], X[..., 1]); _, no = heights(X[:, 1:, 0], X[:, 1:, 1], True)
    e3, e6 = np.ptp(H[:, :9], axis=1), np.ptp(H, axis=1); wet = v[:, 0] - v[:, 2]
    ok = (e3 < .55) & (e6 < 1.5) & (no.max(1) == 0) & (v[:, 1] > 9) & ((v[:, 1] > 90) | (wet > 1.2)) & (v[:, 8] < .8)
    score = 1.6 * (v[:, 1] < 45) + .8 * (v[:, 1] < 25) + 1.2 * np.exp(-((v[:, 8] - .42) / .25) ** 2) - e3 - .5 * e6; score[~ok] = -9; got = []
    while len(got) < n and score.max() > -5:
        k = int(np.argmax(score)); ti, i = int(C[k, 0]), int(C[k, 1]); q = Q[k]; got.append(k); score[np.hypot(*(Q - q).T) < 1100] = -9
        f = W[ti][i] - q; L = np.hypot(*f); f /= L; m = np.array([-f[1], f[0]]); r = np.random.default_rng(int(abs(q[0])) + 11)
        u = np.linspace(0, 1, 40)[:, None]; way_ = W[ti][i] + (q + f * 2.0 - W[ti][i]) * u + m * np.sin(u * 2 * np.pi) * r.uniform(-.5, .5)
        h = np.linspace(0, 2 * np.pi * 1.04, 60)[1:, None]; loop = q + (f * np.cos(h) + m * np.sin(h)) * (2.0 + .15 * np.sin(3 * h + 1))
        l = np.concatenate([way_, loop]); d = np.r_[0, np.cumsum(np.hypot(*np.diff(l, axis=0).T))]; c = np.arange(0, int(d[-1] / SEG) * int(SEG / DS) + 1) * DS
        TR.append(dict(TR[ti], name='camp_%d' % len(CAMPS), use=.75, over=[], cairns=0., cut=1, camp=float(L))); W.append(np.column_stack([np.interp(c, d, l[:, 0]), np.interp(c, d, l[:, 1])]))
        CAMPS.append((q, f, m, float(H[k, 0]))); print('  camp by %s at %.0f %.0f: level within %.2f m, water %.0f m off, wood %.2f' % (TR[ti]['name'], *q, e6[k], v[k, 1], v[k, 8]))

def camp_things():
    """The fire, the logs round it with who sits there (`seat`: x z, the way he looks), the tents behind them with their doors to the fire."""
    out = []
    for k, (q, f, m, _) in enumerate(CAMPS):
        r = np.random.default_rng(300 + k); at = lambda a, d: q + (f * np.cos(a) + m * np.sin(a)) * d; yaw = lambda d: float(np.arctan2(-d[0], -d[1]))
        out += ['camp %.3f %.3f' % tuple(q), ('camp_fire', *q, r.uniform(0, 6.28), 1, 0)]
        for a in (np.pi + r.uniform(-.15, .15), np.pi * .5 + r.uniform(-.2, .1), -np.pi * .5 + r.uniform(-.1, .2)):
            c = at(a, 1.95); d = (q - c) / np.hypot(*(q - c)); e = np.array([-d[1], d[0]]); out.append(('camp_seat_%d' % r.integers(2), *c, yaw(d), 1, 0))
            for o in (-.42, .42): out.append('seat %.3f %.3f %.4f' % (*(c + e * o), np.arctan2(d[0], -d[1])))
        kinds = [0, 1, 2]; r.shuffle(kinds)
        for j, a in enumerate((np.pi * .78, -np.pi * .80, np.pi * .33)[:3 if k % 2 == 0 else 2]):
            a += r.uniform(-.1, .1); c = at(a, r.uniform(5.0, 5.5)); d = q - c; d = d / np.hypot(*d); out.append(('camp_tent_%d' % kinds[j], *c, yaw(d) + r.uniform(-.25, .25), 1, 0))
        out.append(('camp_wood', *at(-np.pi * .36, 3.4), r.uniform(0, 6.28), 1, 0)); out.append(('camp_kit', *at(np.pi, 3.35), yaw(f) + r.uniform(-.4, .4), 1, 0))
    return out

def rain(H, bare, per, side, rng):
    # H: heights (rows along at DS, columns across at DD); returns what was cut (-) and laid (+), and the water that ran
    n, m = H.shape; H0 = H.copy(); flow = np.zeros_like(H); cell = DS * DD
    soft = 0.05 + 0.95 * bare
    for batch in range(per):
        k = int(n * m * cell * 2.2)
        s = rng.random(k) * (n - 1.01); d = rng.random(k) * (m - 1.01)
        up = rng.random(k) < side        # (the slope above sends its water in over the uphill edge)
        i0 = s[up].astype(int); d[up] = np.where(H[i0, 0] > H[i0, -1], 0.5 + rng.random(i0.size) * 4, m - 6 + rng.random(i0.size) * 4)
        gs, gd = np.gradient(gaussian_filter(H, (.5, 1.)), DS, DD)
        vs = np.zeros(k); vd = np.zeros(k); sp = np.full(k, .3); load = np.zeros(k); water = np.ones(k); live = np.ones(k, bool)
        for it in range(110):
            j = np.nonzero(live)[0]
            if j.size == 0: break
            c = np.array([s[j], d[j]])
            a, b = map_coordinates(gs, c, order=1, mode='nearest'), map_coordinates(gd, c, order=1, mode='nearest')
            vs[j] = vs[j] * .55 - a * .45; vd[j] = vd[j] * .55 - b * .45
            L = np.hypot(vs[j], vd[j]) + 1e-6; us, ud = vs[j] / L, vd[j] / L
            step = .16; si, di = np.rint(s[j]).astype(int), np.rint(d[j]).astype(int)
            slope = np.clip(-(a * us + b * ud), 0, 1.2)
            sp[j] = np.sqrt(np.maximum(sp[j] ** 2 * .86 + 2.4 * slope * step, 0))
            cap = 0.0052 * sp[j] * np.maximum(slope - .035, 0) * water[j] * 6
            x = cap - load[j]
            dz = np.where(x > 0, -np.minimum(x * .30 * soft[si, di], .0022), -x * .22)
            load[j] -= dz
            np.add.at(H, (si, di), dz * .5)
            for o, w in ((-1, .125), (1, .125)):
                np.add.at(H, (np.clip(si + o, 0, n - 1), di), dz * w); np.add.at(H, (si, np.clip(di + o, 0, m - 1)), dz * w)
            np.add.at(flow, (si, di), water[j] * step)
            s[j] += us * step / DS; d[j] += ud * step / DD; water[j] *= .985
            live[j] = (s[j] > 0) & (s[j] < n - 1.01) & (d[j] > 0) & (d[j] < m - 1.01) & (sp[j] > .02)
        # slumping: a bank steeper than earth holds
        E = H - H0
        for _ in range(3):
            for ax, w in ((0, DS), (1, DD)):
                q = np.diff(E, axis=ax); over = np.sign(q) * np.maximum(np.abs(q) - .95 * w, 0) * .25
                pad = [(0, 0), (0, 0)]; pad[ax] = (0, 1); E += np.pad(over, pad); pad[ax] = (1, 0); E -= np.pad(over, pad)
        H[:] = H0 + np.clip(E, LO + .06, .10)
    return H - H0, flow

def around(p, T, line, dry, seed):
    """What the trail lies in, a row each: how much of a wood (needles and leaves on it), how muddy (by water, in a hollow)."""
    k = np.arange(0, len(p), int(SEG / DS)); v = near(p[k]); s = np.arange(len(p)) * DS; at = lambda c: np.interp(np.arange(len(p)), k, c); st = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
    wood = gaussian_filter1d(at(st(.22, .62, v[:, 8])), 12)
    by = st(17., 5., v[:, 1]) * st(3.6, 1.2, v[:, 0] - v[:, 2]); low = line - gaussian_filter1d(line, 14 / DS, mode='nearest'); hollow = st(-.05, -.26, low) * st(.15, .06, np.abs(gaussian_filter1d(np.gradient(line, DS), 6))) * (.35 + .65 * wood)
    mud = np.maximum(at(by), .8 * hollow) * st(.28, .58, .6 * vn(s / 7.5, seed + 21) + .4 * vn(s / 2.2, seed + 22) + .22 * at(by))
    if T['over']: mud = np.maximum(mud, st(3.2, .4, distance_transform_edt(dry > .5) * DS))
    return np.column_stack([wood, gaussian_filter1d(mud, 3)])

def roots(p, nrm, rel, bare, lie, dry, along, seed):
    """Roots the feet have laid bare: over the tread, a few near each other, where trees stand close."""
    r = np.random.default_rng(seed + 90); s = r.uniform(3, 12); c = NA // 2; n0 = len(THINGS); taken = np.array([t[1:3] for t in THINGS] or [(1e9, 1e9)], float)
    while s < len(p) * DS - 4:
        for _ in range(r.choice((1, 1, 2, 3))):
            i = int(s / DS); s += r.uniform(.55, 1.5)
            if i > len(p) - 16 or r.random() > (lie[i, 0] - .35) * 1.5 or dry[max(i - 8, 0):i + 8].min() < 1 or bare[i, c - 2:c + 2].max() < .3 or along[i] > .30: continue
            q = p[i] + nrm[i] * r.uniform(-.25, .25)
            if np.hypot(*(taken - q).T).min() < .55: continue
            t = p[min(i + 2, len(p) - 1)] - p[max(i - 2, 0)]; yaw = np.arctan2(-t[0], -t[1]) + r.uniform(-.6, .6) + (np.pi if r.random() < .5 else 0)
            THINGS.append(('root_%d' % r.integers(6), *q, yaw, r.uniform(.7, 1.2), float(rel[max(i - 1, 0):i + 2, c - 4:c + 4].mean()) + .004))
        s += r.uniform(3.5, 15)
    if len(THINGS) > n0: print('  %d roots' % (len(THINGS) - n0))

def overs(T):
    """A brook's planks or stones. These stand at a height of their own (metres), not at the ground's. `over`: the walkers' floor (engine/trails.h)."""
    out = []; r = np.random.default_rng(71)
    for _, ax, az, bx, bz, w, h, how in T['over']:
        a, b = np.array([ax, az]), np.array([bx, bz]); L = np.hypot(*(b - a)); u = (b - a) / L; m = np.array([-u[1], u[0]]); yaw = np.arctan2(-u[0], -u[1])
        if how == 'bridge':
            top = h + .10; n = int(np.ceil((L + .9) / .5)); f = (L + .9) / (n * .5)
            for k in range(n):
                x = -.45 + (k + .5) * .5 * f; q = a + u * x; y = top - .05 * np.sin(np.pi * (k + .5) / n); out.append(('deck_%d' % r.integers(5), *q, yaw, f, y)); out.append(('rail_%d' % (1 if k % 4 == 1 or k == n - 1 else 0), *q, yaw, f, y))
            out.append('over %.3f %.3f %.3f %.3f %.2f %.3f' % (*(a - u * .45), *(b + u * .45), .55, top - .02))
        else:
            top = w + .11; n = int(round((L - .5) / .74))
            for k in range(n): q = a + u * (.25 + (k + .5) * (L - .5) / n) + m * (.10 if k % 2 else -.10) + r.uniform(-.05, .05, 2); out.append(('ford_%d' % r.integers(5), *q, r.uniform(0, 6.28), r.uniform(.88, 1.12), top + r.uniform(-.03, .03)))
            out.append('over %.3f %.3f %.3f %.3f %.2f %.3f' % (*a, *b, .5, top))
    return out

def logs(p, nrm, H, press, bare, half, use, seed, stone, dry, riv=0):      # riv: 1 a found trail, 2 a riverside one - nobody lays a log where it would hang out of the bank
    """Logs laid across the steep parts, before the rain: they hold the earth above them and the drops scour below them."""
    c = NA // 2; line = H[:, c - 1:c + 1].mean(1); g = gaussian_filter1d(np.gradient(line, DS), 5, mode='nearest')
    tilt = gaussian_filter1d((H[:, c + 5] - H[:, c - 6]) / (11 * DD), 2, mode='nearest')
    r = np.random.default_rng(seed + 70); i = int(8 / DS); n0 = len(THINGS); x = np.arange(len(p)) * DS; press = press.copy()
    long_ = gaussian_filter1d((np.abs(g) > .19).astype(float), 10)          # (a flight, never one log by itself)
    while i < len(p) - int(8 / DS):
        if abs(g[i]) < .19 or long_[i] < .6 or abs(tilt[i]) > (.36, .30, .20)[riv] or (riv and abs(g[i]) > .46) or dry[max(i - 3, 0):i + 4].min() < 1: i += 1; continue
        o = i // int(SEG / DS) * int(SEG / DS); e = p[min(o + int(SEG / DS), len(p) - 1)] - p[o]; q = p[i] - p[o]
        if abs(e[0] * q[1] - e[1] * q[0]) / (np.hypot(*e) + 1e-9) > .15: i += 1; continue      # (not in a hairpin, where the drawn tread cuts the corner)
        up = np.sign(g[i]); gap = float(np.clip(.34 / abs(g[i]), .95, 1.9)) * (1.3 if stone else 1) * r.uniform(.88, 1.14)
        u = (x - x[i]) * up                                                   # metres uphill of the log
        fill = np.where(u >= 0, .070 * np.clip(1 - u / gap, 0, 1), -.045 * np.exp(-((u + .22) / .22) ** 2) * (u < -.05))
        press += fill[:, None] * np.clip(bare * 1.2, 0, 1)
        a = nrm[i] * r.uniform(.98, 1.02); t = (p[i + 1] - p[i - 1]); t = t / np.hypot(*t) * up; yaw = np.arctan2(-t[0], -t[1]) + r.uniform(-.09, .09)
        ax = np.array([np.cos(yaw), -np.sin(yaw)]); lean = tilt[i] * np.sign(ax @ nrm[i])
        k = int(np.clip(round(lean / .15), -2, 2)) + 2
        THINGS.append((('sill_%d' if stone else 'log_%d') % k, *(p[i] + nrm[i] * r.uniform(-.06, .06)), yaw, float(np.clip((2 * half[i] + .35) / 1.4, .72, 1.05)), .005 if stone else .055))
        i += max(1, int(gap / DS))
    print('  %d steps' % (len(THINGS) - n0)); return press

def things(shown):
    """The posts at the trails' heads and meetings, and the cairns: beside the tread. All of it, with the logs, into home.trailthings."""
    P = {T['name']: p for T, p, _, _ in shown}; out = []      # (kinds deck, rail, ford: the last number is a height, not over the ground)
    def spot(p, q, side, off):
        i = int(np.argmin(np.hypot(*(p - q).T))); j, k = max(i - 6, 0), min(i + 6, len(p) - 1); t = (p[k] - p[j]) / np.hypot(*(p[k] - p[j]))
        return i, p[i] + np.array([-t[1], t[0]]) * side * off
    every = np.concatenate(list(P.values())); free = lambda q, r: np.hypot(*(every - q).T).min() > r
    for o in POSTS:
        i, q = spot(P[o['arms'][0][0]], np.array(o['at']), o['side'], 1.35); out.append(('pole', *q, 0, 1, 0)); out.append(('arms_' + o['name'], *q, 0, 1, 0))
        for name, sg, extra, text in o['arms']:
            p = P[name]; i = int(np.argmin(np.hypot(*(p - q).T))); j = int(np.clip(i + sg * 28 / DS, 0, len(p) - 1)); d = p[j] - q
            m = (len(p) - 1 - i if sg > 0 else i) * DS + extra; m = round(m / 50) * 50
            out.append('arm %s %.4f %s | %s' % (o['name'], np.arctan2(d[1], d[0]), text, '%d m' % m if m < 1000 else '%.1f km' % (m / 1000)))
    r = np.random.default_rng(5); used = [np.array(q[1:3]) for q in out if not isinstance(q, str)]
    def cairn(q, s):
        if all(np.hypot(*(q - u)) > 9 for u in used) and free(q, .95): used.append(q); out.append(('cairn_%d' % r.integers(3), *q, r.uniform(0, 6.28), s, 0))
    for x, z, lx, lz in BENCHES:             # (behind the tread, looking over it)
        n = min(P, key=lambda n: np.hypot(*(P[n] - (x, z)).T).min()); f = np.array([lx - x, lz - z]) / np.hypot(lx - x, lz - z)
        i = int(np.argmin(np.hypot(*(P[n] - (x, z)).T))); b = P[n][i] - f * 1.55
        while not free(b, 1.25): b = b - f * .1
        used.append(b); out.append(('bench', *b, np.arctan2(-f[0], -f[1]), 1, 0))
    for x, z, s in CAIRNS: cairn(np.array([x, z]), s)
    for T, p, _, _ in shown:
        if not T['cairns']: continue
        for s in np.arange(T['cairns'] * .6, len(p) * DS - 10, T['cairns']):
            i = int((s + r.uniform(-8, 8)) / DS); cairn(spot(p, p[i], r.choice([-1, 1]), 1.35)[1], r.uniform(.75, 1.05))
    out += camp_things()
    with open(os.path.join(ROOT, 'levels/city/world/home.trailthings'), 'w', newline='\n') as f:
        f.write('# Written by tools/trails/make_trails.py. What stands on the trails: kind x z yaw scale over-the-ground; `arm` lines are for make_things.py.\n')
        for T, *_ in shown: out += overs(T)
        for q in out + THINGS: f.write(q + '\n' if isinstance(q, str) else '%s %.3f %.3f %.4f %.3f %.3f\n' % tuple(q))
    print('home.trailthings: %d steps, %d posts, %d cairns' % (len(THINGS), len(POSTS), sum(1 for q in out if q[0].startswith('cairn'))))

def strip(p, T, seed):
    n = len(p); t = np.gradient(p, axis=0); t = gaussian_filter1d(t, 3, axis=0, mode='nearest'); t /= np.hypot(*t.T)[:, None]
    nrm = np.column_stack([-t[:, 1], t[:, 0]]); d = (np.arange(NA) + .5 - NA / 2) * DD; s = np.arange(n) * DS
    X = p[:, :1] + nrm[:, :1] * d; Z = p[:, 1:] + nrm[:, 1:] * d
    H = heights(X, Z); wood = np.interp(np.arange(n), np.arange(0, n, 8), near(p[::8])[:, 8]) if T['found'] else np.zeros(n)
    along = np.abs(gaussian_filter1d(np.gradient(H[:, NA // 2 - 1:NA // 2 + 1].mean(1), DS), 12)); use = T['use']
    # the feet
    half = .25 + .18 * use + 1.3 * np.clip(along - .08, 0, .28) + .26 * (vn(s / 6, seed) - .5)
    half = half + .10 * np.clip((wood - .3) / .3, 0, 1)      # (in the dark of a wood people walk less exactly)
    # (each side frays on its own: bays where a foot stepped wide, tongues of sod where none did)
    side_ = lambda L, a, k: np.where(d[None] < 0, vn(s / L, seed + k)[:, None], vn(s / L, seed + k + 40)[:, None]) * a - a / 2
    edge = np.maximum(half[:, None] + side_(2.7, .34, 1) + side_(.9, .24, 2) + side_(.45, .10, 6), .12)
    bare = 1 / (1 + np.exp((np.abs(d) - edge) / .06))
    k = np.clip((vn(s / 23, seed + 3) - .60) / .16, 0, 1)[:, None] * use; off = .62 + .55 * (vn(s / 17, seed + 4)[:, None])
    sgn = np.where(vn(s / 60, seed + 5) > .5, 1, -1)[:, None]
    bare = np.maximum(bare, .72 * k / (1 + np.exp((np.abs(d - sgn * off) - .15) / .05)))
    ends = np.clip(np.minimum(s, s[-1] - s) / 2.5, .0, 1)[:, None]
    bare *= (.45 + .55 * min(1, use + .25)) * np.maximum(ends, .75)
    press = -bare * (.030 + .035 * use) * (1 - .35 * np.exp(-(d / .5) ** 2)[None] * 0)
    # (between the feet and the sod the kicked-out earth lies a finger high)
    press += .012 * np.exp(-((np.abs(d) - half[:, None] - .16) / .09) ** 2)
    dry = np.ones(n)                             # (0 where a brook is gone over: no tread there)
    for _, ax, az, bx, bz, *_r in T['over']:
        i, j = np.argmin(np.hypot(*(p - (ax, az)).T)), np.argmin(np.hypot(*(p - (bx, bz)).T)); dry = np.minimum(dry, np.clip(np.maximum(i - np.arange(n), np.arange(n) - j) * DS / .7, 0, 1))
    if T.get('camp'): half = np.where(s > T['camp'] - 2.6, .85 + .3 * vn(s / 1.7, seed), half); edge = np.maximum(half[:, None] + side_(1.9, .4, 1) + side_(.6, .2, 2), .12); bare = .92 / (1 + np.exp((np.abs(d) - edge) / .12)); press = -bare * .03
    if not T.get('cut'): press = logs(p, nrm, H, press, bare, half, use, seed, T['stone'], dry, 2 if T['river'] else 1 if T['found'] else 0)
    cut, flow = rain(H + press, bare, 22, .55, np.random.default_rng(seed))
    rel = press + cut
    wash = np.clip((-cut - .015) / .075, 0, 1); silt = np.clip((cut - .005) / .022, 0, 1)
    bare = np.clip(np.maximum(bare, np.maximum(1.15 * np.clip(-cut / .07, 0, 1), .70 * silt)), 0, 1)
    taper = np.clip((3.9 - np.abs(d) - .9 * vn(s / 1.3, seed + 9)[:, None]) / 1.1, 0, 1)      # (nothing ends in a ruled line)
    rel *= taper; bare *= taper; wash *= taper; silt *= taper
    if T['over']: k = dry[:, None]; rel *= k; bare *= k; wash *= k; silt *= k
    lie = around(p, T, H[:, NA // 2 - 1:NA // 2 + 1].mean(1), dry, seed)
    if not T.get('cut'): roots(p, nrm, rel, bare, lie, dry, along, seed)
    q = np.stack([bare, (np.clip(rel, LO, HI) - LO) / (HI - LO), wash, silt], -1)
    print('  %-6s %5.0f m, climbs %4.0f m, steepest 6 m %.0f %%, deepest gully %.0f cm, thickest silt %.0f cm' % (T['name'], s[-1], H[:, NA // 2].max() - H[:, NA // 2].min(), 100 * along.max(), -100 * rel.min(), 100 * rel.max()))
    return (q * 255 + .5).astype(np.uint8), H, lie

def join(p, q):
    """A way back whose ends lie on the way out: both drawn onto its middle over their last 15 m."""
    s = np.arange(len(p)) * DS
    for e, w in ((0, np.clip(1 - s / 15, 0, 1)), (-1, np.clip(1 - s[::-1] / 15, 0, 1))):
        o = q[np.argmin(np.hypot(*(q - p[e]).T))] - p[e]; p = p + o * (w * w * (3 - 2 * w))[:, None]
    return p

def one(ti, T, p):
    THINGS.clear(); q, H, lie = strip(p, T, 100 * ti + 7); return T, p, q, H, list(THINGS), lie

def main():
    TR = read(os.path.join(ROOT, 'levels/city/world/home.trails')); f = os.path.join(ROOT, 'levels/city/world/home.trails.found')
    if os.path.exists(f): TR += read(f)
    segs, texels, row = [], [], 0; shown = []; LIES = []
    with ProcessPoolExecutor(5) as ex:
        W = list(ex.map(way, TR)); by = {T['name']: p for T, p in zip(TR, W)}
        W = [join(p, by[T['name'][:-2]]) if T['found'] and T['name'].endswith('_b') else p for T, p in zip(TR, W)]
        for T, p in [x for x in zip(TR, W) if x[0]['found'] and not x[0]['river']]:
            for t, q in cuts(T, p): TR.append(t); W.append(q)
        camps(TR, W, CAMPS_WANTED[0])
        made = list(ex.map(one, range(len(TR)), TR, W))
    THINGS[:] = [t for r in made for t in r[4]]
    for ti, (T, p, q, H, _, lie) in enumerate(made):
        k = int(SEG / DS)
        for i in range(0, len(p) - 1, k): segs.append([*p[i], *p[i + k], row + i, row + i + k, ti, 0]); by = np.clip([lie[i, 0], lie[i + k, 0], lie[i, 1], lie[i + k, 1]], 0, 1) * 255 + .5; LIES.append(int(by[0]) | int(by[1]) << 8 | int(by[2]) << 16 | int(by[3]) << 24)
        texels.append(q); row += len(p); shown.append((T, p, q, H))
    S = np.array(segs, np.float32); SW = S.view(np.uint32).copy(); SW[:, 7] = np.array(LIES, np.uint32); C, R = 16.0, NA * DD / 2 + .1
    lo = np.floor((np.minimum(S[:, :2], S[:, 2:4]).min(0) - 8) / C) * C; hi = np.maximum(S[:, :2], S[:, 2:4]).max(0) + 8
    nx, nz = (np.ceil((hi - lo) / C)).astype(int); cells = [[] for _ in range(nx * nz)]
    for i, g in enumerate(S):
        a = np.floor((np.minimum(g[:2], g[2:4]) - R - lo) / C).astype(int); b = np.floor((np.maximum(g[:2], g[2:4]) + R - lo) / C).astype(int)
        for z in range(max(a[1], 0), min(b[1], nz - 1) + 1):
            for x in range(max(a[0], 0), min(b[0], nx - 1) + 1): cells[z * nx + x].append(i)
    first = np.r_[0, np.cumsum([len(c) for c in cells])]; assert max(map(len, cells)) < 256
    grid = (first[:-1] << 8 | [len(c) for c in cells]).astype(np.uint32); lst = np.array([i for c in cells for i in c], np.uint32)
    tex = np.concatenate(texels).reshape(-1, 4).copy().view(np.uint32).ravel()
    o = [16, 16 + grid.size, 16 + grid.size + lst.size]; o.append(o[2] + S.size); total = o[3] + tex.size
    fl = lambda v: np.array([v], np.float32).view(np.uint32)[0]
    head = np.array([0x314c5254, nx, nz, len(S), fl(lo[0]), fl(lo[1]), fl(C), *o, NA, fl(DD), fl(DS), row, total], np.uint32)
    np.concatenate([head, grid, lst, SW.ravel(), tex]).astype('<u4').tofile(os.path.join(ROOT, 'levels/city/world/home.trailnet'))
    print('home.trailnet: %.1f MB, %.2f km, %d cells of which %d with a trail, at most %d segments in one' % (total * 4 / 1e6, row * DS / 1000, nx * nz, sum(1 for c in cells if c), max(map(len, cells))))
    things(shown)
    if PIC: picture(shown)

def picture(shown):
    from PIL import Image
    for T, p, q, H in shown:
        c = q / 255.; rel = c[..., 1] * (HI - LO) + LO; g0, g1 = np.gradient(rel, DS, DD)
        lit = np.clip(.75 - .9 * g1 - .5 * g0, .2, 1.4)[..., None]
        col = np.array([.30, .40, .18]) * (1 - c[..., :1]) + np.array([.45, .34, .22]) * c[..., :1]
        col = col * (1 - c[..., 2:3]) + np.array([.52, .50, .47]) * c[..., 2:3]; col = col * (1 - .7 * c[..., 3:]) + .7 * np.array([.62, .54, .40]) * c[..., 3:]
        im = np.repeat(np.clip(col * lit, 0, 1), 2, 0); L = 1000; rows = [im[i:i + L] for i in range(0, min(len(im), 6 * L), L)]
        rows = [np.pad(r, ((0, L - len(r)), (0, 4), (0, 0))).transpose(1, 0, 2) for r in rows]
        Image.fromarray((np.concatenate(rows) * 255).astype(np.uint8)).save(os.path.join(PIC, 'trail_%s.png' % T['name']))
        np.save(os.path.join(PIC, 'trail_%s.npy' % T['name']), p)

if __name__ == '__main__': main()

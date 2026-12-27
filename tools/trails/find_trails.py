# FOOTPATHS THE WORLD FINDS BY ITSELF (2026-12-26; docs/systems/terrain.md "Walking trails"). numpy + scipy; from the project root:
#   python tools/trails/find_trails.py [<build folder with vibe_roadbake.exe>] [--picture <file.png>]      then make_trails.py
# The `find` block of levels/city/world/home.trails says from where, how many and how far apart. This script looks for walks that are
# worth it and writes them, in home.trails' own words, to levels/city/world/home.trails.found; make_trails.py wears both files' trails.
# 1. STARTS: beside the places people park at (`from`), and on the verge of the roads named by `road` where it is level with the
#    road (not at a bridge, a cutting, a junction). A car park is worth more than a verge.
# 2. GOALS: tops that stand over the land round them, and banks from which one looks out over water; the wider the look the better.
# 3. THE WALK: the cheapest way over the land's heights (16 m stations; a metre costs more the steeper), never over water, lava, a
#    road, a giant boulder or through a place. A second way back that keeps off the first makes a round, where there is a fair one.
# 4. THE CHOICE: the best walk first; no other near it or near a trail that is there already.
# 5. ALONG THE WATER (2026-12-26): after those, as many riverside walks as `river` says. On them a metre near a bank costs little, so
#    the way keeps to the stream; where a brook is narrow and its banks are level it may go over, by stones or a plank bridge (`over`).
# Nothing is drawn by lot: the same land and the same rules give the same paths.
import sys, os, re, glob, subprocess, tempfile, numpy as np
from concurrent.futures import ProcessPoolExecutor
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from scipy.ndimage import maximum_filter, uniform_filter, binary_dilation, map_coordinates
from scipy.spatial import cKDTree

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..')); args = sys.argv[1:]; PIC = None
if '--picture' in args: i = args.index('--picture'); PIC = args[i + 1]; del args[i:i + 2]
EXE = os.path.join(ROOT, args[0] if args else 'build', 'vibe_roadbake.exe'); ST = 16.0

def rules():
    R = dict(paths=8, apart=900., clear=350., length=(350., 1500.), climb=.13, places=[], roads=[], river=0, river_from=[], river_road=[]); on = False
    for l in open(os.path.join(ROOT, 'levels/city/world/home.trails')):
        w = l.split('#')[0].split()
        if not w: continue
        if w[0] == 'find': on = True; continue
        if w[0] in ('trail', 'post', 'cairn', 'bench'): on = False
        if not on: continue
        if w[0] == 'from': R['places'].append((w[1], ' '.join(w[2:])))
        elif w[0] == 'road': R['roads'].append((w[1], ' '.join(w[2:])))
        elif w[0] in ('river_from', 'river_road'): R[w[0]].append((w[1], ' '.join(w[2:])))
        elif w[0] in ('paths', 'river'): R[w[0]] = int(w[1])
        elif w[0] in ('length', 'area', 'river_area', 'river_length'): R[w[0]] = tuple(map(float, w[1:]))
        else: R[w[0]] = float(w[1])
    return R

def ground(x, z, near=False):
    # near: also (metres to a stream's edge, its surface, half width, flow x, z, metres across, river, woods), last axis
    # (VIBE_TRAILS_CACHE=<folder>: big questions' answers are kept there, by the points and the tool's age - for trying out rules)
    keep = os.environ.get('VIBE_TRAILS_CACHE') if x.size > 50000 else None
    if keep:
        import hashlib; m = hashlib.md5(x.tobytes() + z.tobytes() + str((near, os.path.getmtime(EXE))).encode()).hexdigest(); keep = os.path.join(keep, 'ground_%s.npy' % m)
        if os.path.exists(keep): v = np.load(keep)
    if not keep or not os.path.exists(keep): v = ask(x, z, near)
    if keep and not os.path.exists(keep): np.save(keep, v)
    a = v[:, 0].reshape(x.shape), v[:, 1].astype(int).reshape(x.shape)
    return (*a, v[:, 2:].reshape(*x.shape, 8)) if near else a

def ask(x, z, near):
    # (a big question in four parts at once)
    if x.size > 50000:
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(4) as ex: return np.vstack(list(ex.map(lambda q: ask1(q[0], q[1], near), zip(np.array_split(x.ravel(), 4), np.array_split(z.ravel(), 4)))))
    return ask1(x, z, near)

def ask1(x, z, near):
    fd, f = tempfile.mkstemp(); os.close(fd); np.savetxt(f, np.column_stack([x.ravel(), z.ravel()]), fmt='%.3f')
    o = subprocess.run([EXE, '--baked', '--at', f, '--near' if near else '--avoid'], capture_output=True, text=True, cwd=ROOT).stdout; os.remove(f)
    v = np.array([l.split()[3:] for l in o.splitlines() if l.count(' ') == (12 if near else 4) and l[0] in '-0123456789'], float); assert len(v) == x.size
    return v

def courses():
    """The streams as the game lays them (home.streams.laid: VIBE_DUMP_STREAMS): x z surface half-width a point."""
    o = []
    for l in open(os.path.join(ROOT, 'levels/city/world/home.streams.laid')):
        if l.startswith('course'): o.append([])
        else: o[-1].append([float(v) for v in l.split()])
    return [np.array(q) for q in o]

def crossings():
    """Where a brook can be gone over: narrow, both banks level with each other and a little over the water."""
    C = []; K = []      # (bank x z, other bank x z, water, bank's height, course, how)
    for ci, q in enumerate(courses()):
        for k in range(4, len(q) - 5):
            hw = abs(q[k, 3])
            if hw > 3.6 or abs(q[k + 1, 2] - q[k - 1, 2]) > .30: continue
            d = q[k + 1, :2] - q[k - 1, :2]; d /= np.hypot(*d); m = np.array([-d[1], d[0]]); c = .5 * (q[k, :2] + q[k + 1, :2]); r = np.linspace(0, hw + 5, 64)
            K.append((ci, m, c, r, max(q[k, 2], q[k + 1, 2]), hw))
    a = np.vstack([c + m * (sd * r)[:, None] for _, m, c, r, *_ in K for sd in (-1, 1)]); H = ground(a[:, 0], a[:, 1])[0].reshape(-1, 2, 64)
    for (ci, m, c, r, w, hw), h in zip(K, H):
        # (a shallow one by stones that stand in it, foot to foot from the water's edge; a deeper one on planks, laid higher up the banks)
        stones = w - h[:, 0].mean() < .70 and hw < 2.85; up = .28 if stones else .62; e = []
        for sd in (0, 1):
            over = np.nonzero(h[sd] > w + up)[0]
            if over.size and over[0]: k = over[0]; u = (w + up - h[sd, k - 1]) / (h[sd, k] - h[sd, k - 1]); e.append((r[k - 1] + u * (r[1] - r[0]), np.interp(r[k] + 2.4, r, h[sd])))
        if len(e) < 2 or max(e[0][1], e[1][1]) > w + 3.7 or e[0][0] + e[1][0] > (9.4 if stones else 12.5): continue
        C.append((*(c - m * e[0][0]), *(c + m * e[1][0]), w, w + up, ci, 'stones' if stones else 'bridge'))
    return C

def places():
    P = {}
    for f in [os.path.join(ROOT, 'levels/city/world/home.places')] + sorted(glob.glob(os.path.join(ROOT, 'levels/city/places/*/*.places'))):
        name = None
        for l in open(f, encoding='utf8'):
            w = l.split('#')[0].split()
            if not w: continue
            if w[0] == 'place': name = w[1]
            elif w[0] == 'shape' and w[1] == 'rect': a = list(map(float, w[2:6])); P.setdefault(name, []).append((min(a[0], a[2]), min(a[1], a[3]), max(a[0], a[2]), max(a[1], a[3])))
            elif w[0] == 'shape' and w[1] == 'disc': x, z, r = map(float, w[2:5]); P.setdefault(name, []).append((x - r, z - r, x + r, z + r))
    P.pop('home_tile'); return P

def roads():
    o = subprocess.run([EXE, '--print'], capture_output=True, text=True, cwd=ROOT).stdout; R = {}; J = []; cur = None
    for l in o.splitlines():
        w = l.split()
        if not w: continue
        if w[0] == 'road': cur = R[w[1]] = dict(width=float(w[3]), p=[])
        elif w[0] == 'junction': J.append((float(w[2]), float(w[3])))
        elif cur is not None and re.match(r'-?\d', w[0]) and len(w) == 4: cur['p'].append(tuple(map(float, w[:3])))
    for r in R.values(): r['p'] = np.array(r['p'])
    return R, np.array(J)

def old_trails():
    b = np.fromfile(os.path.join(ROOT, 'levels/city/world/home.trailnet'), '<u4'); f = b.view('<f4')
    names = [l.split()[1] for l in open(os.path.join(ROOT, 'levels/city/world/home.trails')) if l.startswith('trail ')]
    s = f[b[9]:b[9] + 8 * b[3]].reshape(-1, 8); return s[s[:, 6] < len(names)][:, :2]        # (without the ones found last time)

def main():
    R = rules(); A = R['area']; B = R.get('river_area', A); x0, z0 = min(A[0], B[0]), min(A[1], B[1]); x1, z1 = max(A[2], B[2]), max(A[3], B[3]); X, Z = np.meshgrid(np.arange(x0, x1, ST), np.arange(z0, z1, ST)); H, no, NR = ground(X, Z, True)
    own = lambda x, z: A[0] <= x < A[2] and A[1] <= z < A[3]
    nz, nx = H.shape; P = places(); RD, J = roads(); old = old_trails()
    inside = np.zeros(H.shape, bool)
    for rs in P.values():
        for a, b, c, d in rs: inside |= (X > a - 6) & (X < c + 6) & (Z > b - 6) & (Z < d + 6)
    # (a road is narrower than a station is wide: every station its line comes near is shut, so no step goes over it)
    lines = np.vstack([r['p'][:, [0, 2]] for r in RD.values()]); tarmac = cKDTree(lines).query(np.column_stack([X.ravel(), Z.ravel()]))[0].reshape(H.shape) < .8 * ST
    # (... and the roads that are not in that list, the volcano's pass: asked for between the stations)
    fx, fz = np.meshgrid(np.arange(nx * 3) * ST / 3 + x0 - ST / 3, np.arange(nz * 3) * ST / 3 + z0 - ST / 3); fn = ground(fx, fz)[1]; on = fn & 5 > 0
    tarmac |= on.reshape(nz, 3, nx, 3).any((1, 3)); D = NR[..., 0]
    sea = (no & 2) > 0; stream = (fn & 2 > 0).reshape(nz, 3, nx, 3).any((1, 3)) & (NR[..., 0] < 24); shut = (no > 0) | inside | tarmac | stream
    # --- what a look round is worth: how much of the land 150..1200 m off lies lower, and whether water lies in it
    look = np.zeros(H.shape); wet = np.zeros(H.shape); iz, ix = np.mgrid[0:nz, 0:nx]; dirs = 24
    for a in np.arange(dirs) * 2 * np.pi / dirs:
        top = np.full(H.shape, -9.); seen = np.zeros(H.shape); w_ = np.zeros(H.shape)
        for r in (32, 64, 112, 176, 272, 400, 600, 900, 1300):
            j = np.clip(np.rint(iz + np.sin(a) * r / ST).astype(int), 0, nz - 1); i = np.clip(np.rint(ix + np.cos(a) * r / ST).astype(int), 0, nx - 1)
            e = (H[j, i] - H - 1.7) / r; v = e > top; top = np.maximum(top, e); seen += v * (r > 150); w_ += v * sea[j, i]
        look += seen / 5 / dirs; wet += np.minimum(w_, 1) / dirs
    # --- goals
    land = ~shut & ~binary_dilation(shut, iterations=1); rise = H - uniform_filter(H, 25)
    tops = (H >= maximum_filter(H, 17)) & (rise > 14) & land & (look > .35)
    near = binary_dilation(sea, iterations=3) & ~binary_dilation(sea, iterations=1); g = np.hypot(*np.gradient(H, ST))
    bank = near & land & (g < .30) & (wet > .22)
    bv = np.where(bank, wet + .4 * look, 0); bank &= bv >= maximum_filter(bv, 15)
    goals = [(j, i, 'top', 1.0 * look[j, i] + min(rise[j, i], 60) / 90 + .35 * wet[j, i]) for j, i in np.argwhere(tops)] + [(j, i, 'water', .25 + .8 * wet[j, i] + .3 * look[j, i]) for j, i in np.argwhere(bank)]
    # --- starts
    trees = {n: cKDTree(r['p'][:, [0, 2]]) for n, r in RD.items()}
    tarmac_other = lambda name, q: any(t.query(q)[0] < 40 for n, t in trees.items() if n != name)
    def starts(places_, roads_, every=100, by=None):
        """(all their points are asked for at once; by: only within so many metres of a stream)"""
        S = []; Q = []; T = cKDTree(np.vstack([c[:, :2] for c in courses()])) if by else None; wet_ = lambda q: not by or T.query(q)[0].min() < by
        for name, says in places_:
            for a, b, c, d in P[name]:
                t = np.arange(0, 1, .05); q = np.concatenate([np.column_stack([a + (c - a) * t, 0 * t + b - 4]), np.column_stack([a + (c - a) * t, 0 * t + d + 4]), np.column_stack([0 * t + a - 4, b + (d - b) * t]), np.column_stack([0 * t + c + 4, b + (d - b) * t])])
                if wet_(q): Q.append((name, says, q, None, None))
        for name, says in roads_:
            p = RD[name]['p']; half = RD[name]['width'] / 2; k = max(1, int(round(every / np.hypot(*(p[1] - p[0])[[0, 2]])))); t = np.gradient(p[:, [0, 2]], axis=0); t /= np.hypot(*t.T)[:, None] + 1e-9
            for i in range(k, len(p) - k, k):
                for sd in (-1, 1):
                    m = np.array([-t[i, 1], t[i, 0]]) * sd; q = p[i, [0, 2]] + m[None] * (half + np.array([2.2, 6., 11.]))[:, None]
                    if wet_(q): Q.append((name, says, q, m, p[i, 1]))
        a = np.vstack([q[2] for q in Q]); hs, ns = ground(a[:, 0], a[:, 1]); at = 0
        for name, says, q, m, y in Q:
            h, n = hs[at:at + len(q)], ns[at:at + len(q)]; at += len(q)
            if m is None:
                for (x, z), o in zip(q, n == 0):        # (beside the paving, whichever of the place's outlines that is)
                    if o and not any(a_ - 1 < x < c_ + 1 and b_ - 1 < z < d_ + 1 for rs in P.values() for a_, b_, c_, d_ in rs): S.append((x, z, name, says, .55, 0., 0.))
            elif not (np.abs(h - y).max() > 1.6 or (n & 11).any() or tarmac_other(name, q[2]) or np.hypot(*(J - q[0]).T).min() < 70): S.append((*q[0], 'road:' + name, says, .0, *m))
        return S
    S = starts(R['places'], R['roads'])
    free = cKDTree(old); S = [s for s in S if x0 + 40 < s[0] < x1 - 40 and z0 + 40 < s[1] < z1 - 40 and free.query(s[:2])[0] > R['clear']]
    S1 = [s for s in S if own(*s[:2])]; goals = [g_ for g_ in goals if own(X[0, g_[1]], Z[g_[0], 0])]
    print('%d places to start at, %d tops, %d banks' % (len(S1), tops.sum(), bank.sum()))
    # --- the land as a net of ways
    idx = np.arange(nx * nz).reshape(nz, nx); rows, cols, cost, lens = [], [], [], []
    for dz in range(-2, 3):
        for dx in range(-2, 3):
            if (dx, dz) == (0, 0) or np.gcd(dx, dz) != 1: continue
            a = (slice(max(0, -dz), nz - max(0, dz)), slice(max(0, -dx), nx - max(0, dx))); b = (slice(max(0, dz), nz - max(0, -dz)), slice(max(0, dx), nx - max(0, -dx)))
            L = ST * np.hypot(dx, dz); s = np.abs(H[b] - H[a]) / L; ok = ~shut[a] & ~shut[b] & (s < .55)
            if max(abs(dx), abs(dz)) == 2:       # (what lies between the two)
                m0 = (slice(a[0].start + dz // 2, a[0].start + dz // 2 + ok.shape[0]), slice(a[1].start + dx // 2, a[1].start + dx // 2 + ok.shape[1])); m1 = (slice(m0[0].start + dz % 2, m0[0].stop + dz % 2), slice(m0[1].start + dx % 2, m0[1].stop + dx % 2)); ok &= ~shut[m0] & ~shut[m1]
            c = L * (1 + (s / .17) ** 2 + 12 * np.maximum(s - .28, 0) / .17)
            rows.append(idx[a][ok]); cols.append(idx[b][ok]); cost.append(c[ok])
    r_, c_, w_ = map(np.concatenate, (rows, cols, cost)); G = coo_matrix((w_, (r_, c_)), shape=(nx * nz,) * 2).tocsr()
    xy = np.column_stack([X.ravel(), Z.ravel()]); node = lambda x, z: int(np.clip(round((z - z0) / ST), 0, nz - 1)) * nx + int(np.clip(round((x - x0) / ST), 0, nx - 1))
    # --- every start's best walk of each kind (the starts shared out over four processes)
    env = dict(R=R, G=G, xy=xy, H=H.ravel(), shut=shut, goals=sorted(goals, key=lambda g: -g[3]), old=old, nx=nx, nz=nz, x0=x0, z0=z0)
    with ProcessPoolExecutor(4, initializer=begin, initargs=(env,)) as ex: walks = [w for ws in ex.map(best_walks, S1, chunksize=8) for w in ws]
    print('%d walks to choose from' % len(walks)); ol = free; hi = R['length'][1]
    # --- the choice
    took = []; count = {}
    while walks and len(took) < R['paths']:           # (views and water by turns: each one taken makes the next of its kind worth less)
        w = max(walks, key=lambda w: (w[0] - .22 * count.get(w[5], 0), -w[1], -w[2])); walks.remove(w)
        pts = np.vstack([[w[1:3]], xy[w[8]]])
        if any(np.hypot(w[1] - t[1], w[2] - t[2]) < R['apart'] or cKDTree(t[10]).query(pts)[0].min() < R['clear'] for t in took): continue
        if count.get(w[3], 0) >= (2 if w[3].startswith('road:') else 1): continue          # (one from a car park, three from one road)
        # the way back
        G2 = G.copy(); d = cKDTree(xy[w[8]]).query(xy)[0]; k = np.minimum(d[r_], 200); ends = np.minimum(np.hypot(*(xy[r_] - pts[0]).T), np.hypot(*(xy[r_] - pts[-1]).T))
        f = np.where((k < 90) & (ends > 100), 5., 1.); G2 = coo_matrix((w_ * f, (r_, c_)), shape=(nx * nz,) * 2).tocsr()
        D, pred = dijkstra(G2, indices=w[7], return_predecessors=True); back = path(pred, w[6], w[7]); loop = None
        if back:
            L = length_of(xy[back]); off = (cKDTree(xy[w[8]]).query(xy[back])[0] > 60).mean()
            if L < 1.55 * w[9] and L < hi and off > .55 and ol.query(xy[back])[0].min() > R['clear'] * .6: loop = back
        w = (*w, np.vstack([pts, xy[loop]]) if loop else pts, loop); took.append(w); 
        for k in (w[3], w[5]): count[k] = count.get(k, 0) + 1
    took += riverside(R, starts(R['river_from'], R['river_road'], 40, 500), took, dict(H=H, NR=NR, shut=shut, G=(r_, c_, w_), xy=xy, old=old, nx=nx, nz=nz, x0=x0, z0=z0, X=X, Z=Z))
    write(R, took, xy, H)
    if PIC: picture(PIC, H, no, inside, RD, old, took, xy, goals, X, Z)

def riverside(R, S, took, e):
    """The walks along the water: see 5. at the top."""
    if not R['river']: return []
    H, NR, shut, xy, nx, nz = e['H'], e['NR'], e['shut'], e['xy'], e['nx'], e['nz']; D = NR[..., 0].ravel(); r_, c_, w_ = e['G']; free = np.nonzero(~shut.ravel())[0]; T = cKDTree(xy[free])
    f = np.where((D > 1.8) & (D < 30), .42, 1.); X = []
    for c in crossings():                       # (a way over: from a free station on one bank to one on the other)
        a, b = np.array(c[:2]), np.array(c[2:4]); m = (b - a) / np.hypot(*(b - a)); n = []
        for p, sg in ((a, -1), (b, 1)):
            k = [q for q in free[T.query_ball_point(p, 34)] if (xy[q] - p) @ m * sg > 0 and abs(H.ravel()[q] - c[5]) < 6]
            if k: n.append(min(k, key=lambda q: np.hypot(*(xy[q] - p))))
        if len(n) == 2: X.append((*n, c))
    old = cKDTree(np.vstack([e['old']] + [t[10] for t in took])); oldd = old.query(xy)[0]
    over = {}
    for a, b, c in X:
        L = np.hypot(*(xy[a] - xy[b]))
        if (a, b) not in over or L < over[a, b][0]: over[a, b] = (L, c); over[b, a] = (L, (*c[2:4], *c[:2], *c[4:]))
    ka = np.array([k[0] for k in over], int); kb = np.array([k[1] for k in over], int); kw = np.array([v[0] + 25. for v in over.values()])
    G = coo_matrix((np.r_[w_ * .5 * (f[r_] + f[c_]), kw], (np.r_[r_, ka], np.r_[c_, kb])), shape=(nx * nz,) * 2).tocsr()
    lo, hi = R['river_length']; h = H.ravel(); bank = free[(D[free] > 2.) & (D[free] < 26)][::2]; walks = []
    S = [s for s in S if e['x0'] + 40 < s[0] < xy[-1, 0] - 40 and e['z0'] + 40 < s[1] < xy[-1, 1] - 40]
    print('along the water: %d places to start at, %d banks, %d ways over a brook' % (len(S), bank.size, len(over) // 2)); why = np.zeros(6, int)
    for s in S:
        x, z, name, says, worth, mx, mz = s
        if old.query((x, z))[0] < 40: continue
        near = [q for q in free[T.query_ball_point((x, z), 40)] if (xy[q][0] - x) * mx + (xy[q][1] - z) * mz >= 0]
        if not near: continue
        a = min(near, key=lambda q: np.hypot(*(xy[q] - (x, z)))); dist, pred = dijkstra(G, indices=a, return_predecessors=True, limit=hi * 1.6)
        for g in bank[np.isfinite(dist[bank])]:
            if not .5 * lo < np.hypot(*(xy[g] - xy[a])) < hi: continue
            w = path(pred, g, a)
            if len(w) < 8: why[0] += 1; continue
            q = xy[w]; d = np.hypot(*np.diff(q, axis=0).T); L = d.sum()
            if not lo <= L <= hi or oldd[w].min() < 40: why[1 if lo <= L <= hi else 2] += 1; continue
            wet = (d * (D[w[1:]] < 30)).sum(); o = [over[i, j] for i, j in zip(w[:-1], w[1:]) if (i, j) in over]; climb = np.abs(np.diff(h[w])).sum() / L
            if wet < .45 * L or wet < 220 or len(o) > 2: why[3 if len(o) < 3 else 4] += 1; continue
            v = worth * .5 + .7 * min(wet, 650) / 650 + .4 * wet / L + (.8 if o else 0) + .25 * NR[..., 7].ravel()[w].mean() - 1.2 * max(0, climb - .10) - .9 * max(0, L - wet - 150) / 600
            walks.append((v, x, z, name, says, 'river', a, g, w, L, q, None, [(w.index(i), over[i, j][1]) for i, j in zip(w[:-1], w[1:]) if (i, j) in over], D[g], wet))
    print('%d walks along the water to choose from (not: short %d, by another %d, length %d, not by the water %d, over it often %d)' % (len(walks), *why[:5])); out = []; seen = {}
    while walks and len(out) < R['river']:
        w = max(walks, key=lambda w: (w[0], -w[1], -w[2])); walks.remove(w)
        if any(cKDTree(t[10]).query(w[10])[0].min() < 90 or np.hypot(w[1] - t[1], w[2] - t[2]) < 350 for t in out) or seen.get(w[3], 0) >= 2: continue
        seen[w[3]] = seen.get(w[3], 0) + 1; out.append(w)
    return out

def path(pred, n, a):
    o = [n]
    while n >= 0 and n != a: n = pred[n]; o.append(n)
    return o[::-1] if n == a else None

def begin(env): globals().update(E=env, OLD=cKDTree(env['old']))

def best_walks(s):
    x, z, name, says, worth, mx, mz = s; nx, nz, xy, H = E['nx'], E['nz'], E['xy'], E['H']; lo, hi = E['R']['length']; clear, climb = E['R']['clear'], E['R']['climb']
    # (the first station: a free one near, on the start's own side of the road)
    j, i = int(round((z - E['z0']) / ST)), int(round((x - E['x0']) / ST)); o = []
    for jj in range(max(j - 2, 0), min(j + 3, nz)):
        for ii in range(max(i - 2, 0), min(i + 3, nx)):
            q = xy[jj * nx + ii]
            if not E['shut'][jj, ii] and (q[0] - x) * mx + (q[1] - z) * mz >= 0: o.append((np.hypot(q[0] - x, q[1] - z), jj * nx + ii))
    if not o: return []
    a = min(o)[1]; D, pred = dijkstra(E['G'], indices=a, return_predecessors=True, limit=hi * 2.2); best = {}
    for j, i, kind, v in E['goals']:
        n = j * nx + i; b = best.get(kind)
        if not np.isfinite(D[n]) or (b and v + worth <= b[0]): continue
        far = np.hypot(xy[n][0] - x, xy[n][1] - z)
        if not .5 * lo < far < hi: continue
        w = path(pred, n, a)
        if len(w) < 6: continue
        L = length_of(xy[w])
        if not lo <= L <= hi or L > 1.9 * far or OLD.query(xy[w])[0].min() < clear * .6: continue
        c = v + worth - .25 * abs(L - .45 * (lo + hi)) / hi - .5 * max(0, abs(H[n] - H[a]) / L - climb) / .1
        if not b or c > b[0]: best[kind] = (c, x, z, name, says, kind, a, n, w, L)
    return list(best.values())

def write(R, took, xy, H):
    word = lambda s: re.sub(r'[^a-z0-9]+', '_', s.lower()).strip('_')
    out = ['# Written by tools/trails/find_trails.py from the `find` block of home.trails: the footpaths the world found by itself.', '# Same words as home.trails; read after it by make_trails.py. Do not edit: change the rules, or give a trail of your own there.']
    seen = {}
    for n, w in enumerate(took):
        s, x, z, name, says, kind, a, g, o, L, _, loop = w[:12]; riv = kind == 'river'; base = word(says)
        while len(base) > 11 and '_' in base: base = base.rsplit('_', 1)[0]      # (arms_f_<name>2.letters@45 has to fit the model file's 31 letters)
        base = base[:11]; seen[base] = seen.get(base, 0) + 1; nm = 'f_%s%s' % (base, seen[base] if seen[base] > 1 else '')
        park = not name.startswith('road:'); use = .62 if park else .42; goal = xy[g]; G_ = H.ravel()
        via = lambda q: [q[i] for i in range(8, len(q) - 5, 14)]                     # (enough to keep it to the walk that was found)
        out += ['', '# %s, %s: %.0f m, climbs %.0f m' % (says, 'a round' if loop else 'there and back', L + (0), np.ptp(G_[o])), 'trail ' + nm, '  found 1', '  use %.2f' % use, '  grade 0.17', '  box 60', '  at %.1f %.1f' % (x, z)]
        if riv:                                     # (it keeps to the water: more points, and the ways over where they come)
            out.insert(-1, '  river 1'); ov = dict(w[12]); last = 0
            for i in range(1, len(o) - 1):
                if i - 1 in ov: out += ['  over %.2f %.2f %.2f %.2f %.3f %.3f %s' % (*ov[i - 1][:6], ov[i - 1][7])]; last = i
                elif i - last >= 5 and i not in ov and i + 1 not in ov: out += ['  at %.1f %.1f' % tuple(xy[o[i]])]; last = i
            out += ['  at %.1f %.1f' % tuple(goal)]
        else: out += ['  at %.1f %.1f' % tuple(xy[q]) for q in via(o)] + ['  at %.1f %.1f' % tuple(goal)]
        if loop:                                    # (it leaves the goal and comes in on the first way a little before the start)
            f = xy[o[min(3, len(o) - 1)]]
            out += ['trail %s_b' % nm, '  found 1', '  use %.2f' % (use - .12), '  grade 0.17', '  box 60', '  at %.1f %.1f' % tuple(goal)] + ['  at %.1f %.1f' % tuple(xy[q]) for q in via(loop)[:]] + ['  at %.1f %.1f' % tuple(f)]
        if park or kind == 'top' or riv: out += ['post %s %.1f %.1f 1' % (nm, *(np.array([x, z]) + (xy[o[1]] - [x, z]) * .25)), '  arm %s + 0 %s' % (nm, ('Viewpoint' if kind == 'top' else 'River walk' if riv else 'Water\'s edge'))]
        if kind == 'top': out += ['cairn %.1f %.1f 1.4' % (goal[0] + 2.2, goal[1] + .6)]
        print('%-22s %-28s %-5s %5.0f m climbs %3.0f  %s  score %.2f  from %.0f %.0f to %.0f %.0f' % (nm, name, kind, L, np.ptp(G_[o]), 'round %.0f m' % length_of(xy[loop]) if loop else '%.0f m by the water, %d ways over' % (w[14], len(w[12])) if riv else '', s, x, z, *goal))
    open(os.path.join(ROOT, 'levels/city/world/home.trails.found'), 'w', newline='\n').write('\n'.join(out) + '\n')

def length_of(p): return np.hypot(*np.diff(p, axis=0).T).sum()

def picture(f, H, no, inside, RD, old, took, xy, goals, X, Z):
    from PIL import Image, ImageDraw
    gz, gx = np.gradient(H, ST); lit = np.clip(.7 - 1.1 * gx - .8 * gz, .15, 1.3)[..., None]; c = np.array([.42, .5, .32]) + np.clip(H, 0, 700)[..., None] / 700 * np.array([.35, .22, .3])
    c = np.where((no & 2)[..., None] > 0, [.25, .42, .62], c * lit); c = np.where((no & 1)[..., None] > 0, [.8, .25, .1], c); c = np.where(inside[..., None], c * .5 + .25, c)
    im = Image.fromarray((np.clip(c, 0, 1) * 255).astype(np.uint8)).resize((H.shape[1] * 3, H.shape[0] * 3)); d = ImageDraw.Draw(im); at = lambda p: [((q[0] - X[0, 0]) / ST * 3, (q[1] - Z[0, 0]) / ST * 3) for q in p]
    for r in RD.values(): d.line(at(r['p'][:, [0, 2]]), fill=(40, 40, 40), width=2)
    for q in at(old[::3]): d.point(q, fill=(255, 255, 0)); d.ellipse([q[0] - 1, q[1] - 1, q[0] + 1, q[1] + 1], fill=(255, 230, 0))
    for w in took:
        if w[11]: d.line(at(xy[w[11]]), fill=(255, 150, 255), width=3)
        d.line(at(np.vstack([[w[1:3]], xy[w[8]]])), fill=(255, 0, 200), width=3); q = at([w[1:3]])[0]; d.ellipse([q[0] - 5, q[1] - 5, q[0] + 5, q[1] + 5], fill=(255, 255, 255))
    im.save(f)

if __name__ == '__main__': main()

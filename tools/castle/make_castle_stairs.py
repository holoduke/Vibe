# THE STONE STAIRCASE FROM THE CASTLE'S CAR PARK DOWN TO THE STONE BRIDGE (2027-01-01) - the place package levels/city/places/castle_stairs.
#
#   python tools/castle/make_castle_stairs.py <home ground> [<a sheet to look at>.jpg]        (ten seconds; numpy, Pillow)
#
# The owner: "from the castle carpark make stone staircase to the bridge. Same kind of stones. Really make it nice and realistic."
# <home ground>: the home tile's stored heights, as the game writes them (VIBE_DUMP_HOME_GROUND=<file>; engine/home_ground_dump.h) - ONE FROM
# BEFORE THE STAIRS WERE CUT INTO IT (VIBE_NO_PLACE=castle_stairs with it).
#   its line     from the bridge's end round to the car park's lane between the bays (PTS), 2.6 m wide between two low walls;
#   its steps    (31 of 16.5 cm in three flights, a cobbled landing between two) each laid of three or four blocks: every one a stone of the bridge's own
#                wall photograph, one picked whole for it (`stones`), its edges worn round and chipped, hollowed where everybody walks;
#   its walls    the bridge's masonry (materials `stone`, `dressed`, `cobbles` as castle_grounds has them), a coping of single blocks that climbs with the
#                steps, a pillar with a cap at either side of its upper end;
#   the ground   stairs.col's `stair <x> <y> <z> <half>` marks: the steps' level along the line. The game cuts the ground down to them and keeps grass and trees
#                off (engine/stone_stairs.h); so what is no wall here is nobody's gap there.
import math, os, struct, sys
import numpy as np
from PIL import Image
Image.MAX_IMAGE_PIXELS = None
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..", ".."); OUT = os.path.join(ROOT, "levels", "city", "places", "castle_stairs")

AT = np.array([86.0, 42.0, 328.0])                               # the place's `at`
A, B, LEVEL = (74.3703, 327.2765), (0.719296, 0.694704), 39.3050      # the bridge's end, its way, its deck there (castle_grounds/grounds.col `stone_bridge`)
TOP = 44.46                                                      # the car park's slab (home.places castle_car_park `at`)
PTS = [(78.1, 330.25), (82.0, 330.45), (86.0, 329.5), (90.0, 328.9), (93.6, 329.4), (96.5, 330.45), (98.3, 330.9), (100.0, 331.0)]
HALF, WALL, BRIDGE = 1.30, 0.50, 2.30                            # m: half the stairs' width; a wall; half the bridge's deck
RISE_N, GOING, LANDING, FIRST = 31, 0.375, 1.35, 4.1              # steps; a step's depth; a landing's extra length; where the first one rises
FLIGHTS = (10, 21)                                               # a landing after so many
PAR = 0.56                                                       # the walls' height over the line of the steps' edges, without their coping
K = 0.19                                                         # the masonry's picture, twice as wide as high: 5.3 m along the wall


def value(p, seed):
    """Smooth noise in space, -1 .. 1, a cell a unit."""
    i = np.floor(p).astype(np.int64); f = p - i; f = f * f * (3 - 2 * f); out = 0.0
    for c in range(8):
        o = np.array([c & 1, c >> 1 & 1, c >> 2 & 1]); q = i + o; k = (q[..., 0] * 374761393 + q[..., 1] * 668265263 + q[..., 2] * 2147483647 + seed * 974711) & 0xFFFFFFFF
        k = ((k ^ (k >> 13)) * 1274126177) & 0xFFFFFFFF; h = ((k ^ (k >> 16)) & 0xFFFFFF) / float(0xFFFFFF) * 2 - 1
        w = np.prod(np.where(o == 1, f, 1 - f), axis=-1); out = out + h * w
    return out
def ease(a, b, t): t = np.clip((t - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)


class Ground:
    def __init__(self, path):
        b = open(path, "rb").read(); magic, self.dim, self.cell, self.x0, self.z0 = struct.unpack_from("<Iifff", b, 0); assert magic == 0x31474856
        self.h = np.frombuffer(b, np.float32, (self.dim + 1) ** 2, 20).reshape(self.dim + 1, self.dim + 1)
    def __call__(self, x, z):
        u, v = (np.asarray(x) - self.x0) / self.cell, (np.asarray(z) - self.z0) / self.cell; i, j = np.floor(u).astype(int), np.floor(v).astype(int); a, c = u - i, v - j; h = self.h
        return (h[j, i] * (1 - a) + h[j, i + 1] * a) * (1 - c) + (h[j + 1, i] * (1 - a) + h[j + 1, i + 1] * a) * c


class Line:
    """The stairs' middle by the metre: a smooth curve through the bridge's end and PTS."""
    def __init__(self):
        P = np.array([(A[0] - B[0] * 2.5, A[1] - B[1] * 2.5), A] + PTS + [(102.4, 331.0)]); t = np.r_[0, np.cumsum(np.sqrt(np.linalg.norm(np.diff(P, axis=0), axis=1)))]; out = []
        for i in range(1, len(P) - 2):      # (centripetal Catmull-Rom: no loops, no overshoot)
            u = np.linspace(t[i], t[i + 1], 200, endpoint=False)[:, None]; p0, p1, p2, p3 = P[i - 1:i + 3]; t0, t1, t2, t3 = t[i - 1:i + 3]
            a1 = (t1 - u) / (t1 - t0) * p0 + (u - t0) / (t1 - t0) * p1; a2 = (t2 - u) / (t2 - t1) * p1 + (u - t1) / (t2 - t1) * p2; a3 = (t3 - u) / (t3 - t2) * p2 + (u - t2) / (t3 - t2) * p3
            b1 = (t2 - u) / (t2 - t0) * a1 + (u - t0) / (t2 - t0) * a2; b2 = (t3 - u) / (t3 - t1) * a2 + (u - t1) / (t3 - t1) * a3; out.append((t2 - u) / (t2 - t1) * b1 + (u - t1) / (t2 - t1) * b2)
        q = np.concatenate(out + [P[-2:-1]]); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]; self.L = s[-1]
        self.s = np.arange(0, self.L + 0.02, 0.02); self.p = np.stack([np.interp(self.s, s, q[:, k]) for k in (0, 1)], 1); d = np.gradient(self.p, axis=0); d /= np.linalg.norm(d, axis=1, keepdims=True); self.d = d
    def at(self, s):
        return np.stack([np.interp(s, self.s, self.p[:, k]) for k in (0, 1)], -1), np.stack([np.interp(s, self.s, self.d[:, k]) for k in (0, 1)], -1)
    def put(self, s, e, y):
        """(metres along, to the right-hand side as the bridge has it, height) -> the world. Before its beginning and behind its end it goes on straight."""
        s, e, y = np.broadcast_arrays(np.asarray(s, float), np.asarray(e, float), np.asarray(y, float)); p, d = self.at(np.clip(s, 0, self.L)); d = d / np.linalg.norm(d, axis=-1, keepdims=True); over = s - np.clip(s, 0, self.L)
        return np.stack([p[..., 0] + d[..., 0] * over - d[..., 1] * e, y, p[..., 1] + d[..., 1] * over + d[..., 0] * e], -1)
    def find(self, x, z):
        """The other way round: metres along and across."""
        q = np.stack([x, z], -1); d2 = ((q[..., None, :] - self.p[::5]) ** 2).sum(-1); i = np.argmin(d2, -1) * 5; r = q - self.p[i]; d = self.d[i]; a = (r * d).sum(-1)
        return self.s[i] + a, r[..., 1] * d[..., 0] - r[..., 0] * d[..., 1]


L = Line()
RISE = (TOP - LEVEL) / RISE_N
EDGE = []                                                        # where each step rises
_s = FIRST
for _i in range(RISE_N):
    EDGE.append(_s); _s += GOING + (LANDING if _i + 1 in FLIGHTS else 0.0)
EDGE = np.array(EDGE); END = L.L
def level(s): return LEVEL + RISE * np.searchsorted(EDGE, np.asarray(s, float), side="right")      # the steps' tops
_n = np.arange(0, END + 0.05, 0.05)
# (the line of the steps' edges, its corners at the landings taken off over a metre: what walls and coping follow)
_knots = np.r_[0.0, EDGE[0] - GOING, np.array([v for i in range(RISE_N) for v in ((EDGE[i], ) if i + 1 not in FLIGHTS else (EDGE[i], EDGE[i] + LANDING))]), END]
_levels = np.r_[LEVEL, LEVEL, np.array([v for i in range(RISE_N) for v in ((LEVEL + RISE * (i + 1), ) if i + 1 not in FLIGHTS else (LEVEL + RISE * (i + 1), ) * 2)]), TOP]
_g = np.exp(-0.5 * (np.arange(-24, 25) * 0.05 / 0.40) ** 2); _g /= _g.sum()
_ramp = np.convolve(np.pad(np.interp(_n, _knots, _levels), 24, mode="edge"), _g, mode="valid")
def ramp(s): return np.interp(s, _n, _ramp)
def half(s): return HALF + (BRIDGE - HALF) * (1.0 - ease(0.4, 7.0, np.asarray(s, float)))


# ---- the stones of the bridge's wall photograph, each a rectangle that lies inside one of them -------------------------------------------------
def stones():
    """Rectangles (middle u, v, half width, half height in metres of a picture 1 x 0.5) of single stones, the largest of each stone for three shapes."""
    im = Image.open(os.path.join(ROOT, "assets", "tex", "Bricks078", "Bricks078_SSDM.png")).convert("L").resize((1600, 800), Image.BOX); h = np.asarray(im).astype(float) / 255; ok = (h > 0.33).astype(np.int64)
    I = np.pad(ok.cumsum(0).cumsum(1), ((1, 0), (1, 0))); out = []; taken = np.zeros_like(ok, bool)
    for shape in (2.4, 1.7, 1.2):
        for hw in range(96, 26, -4):
            hh = int(hw / shape); H, W = ok.shape
            if hh < 14: continue
            y, x = np.mgrid[hh:H - hh:3, hw:W - hw:3]; full = (I[y + hh, x + hw] - I[y - hh, x + hw] - I[y + hh, x - hw] + I[y - hh, x - hw]) >= 0.985 * (4 * hw * hh)
            for j, i in zip(y[full], x[full]):
                if taken[j - hh:j + hh, i - hw:i + hw].mean() > 0.35: continue
                taken[j - hh:j + hh, i - hw:i + hw] = True; out.append((i / 1600, j / 1600, hw / 1600, hh / 1600))
        taken[:] = False
    return out
STONES = stones()


# ---- the mesh -----------------------------------------------------------------------------------------------------------------------------------
MESH = {"stone": [], "dressed": [], "tread": [], "cobbles": []}
def add(g, P, N, UV):
    """Triangles (n, 3, ..), turned so that each faces along its normals."""
    P, N, UV = P.reshape(-1, 3, 3), N.reshape(-1, 3, 3), UV.reshape(-1, 3, 2); turn = (np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]) * N.mean(1)).sum(1) < 0
    for a in (P, N, UV): a[turn] = a[turn][:, ::-1]
    big = np.linalg.norm(np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]), axis=1) > 1e-7; MESH[g].append(np.concatenate([P[big], N[big], UV[big]], 2))
def quad(g, a, b, c, d, n, ua, ub, uc, ud):
    n = [np.broadcast_to(np.asarray(n, float), (3,))] * 6 if np.ndim(n) == 1 else [n[k] for k in (0, 1, 2, 0, 2, 3)]
    add(g, np.array([a, b, c, a, c, d]), np.array(n), np.array([ua, ub, uc, ua, uc, ud]))

def block(g, size, put, r, seed, step=0.16, chip=0.018, rough=0.005, skip="", wear=None, k=None):
    """A cut stone, `size` (along, across, up) m, its origin at its lower corner: edges worn round by `r` and broken here and there; put(a, b, c) says where its points lie."""
    rng = np.random.default_rng(seed); S = np.array(size, float); ax = []
    for d in range(3):
        m = max(int(round((S[d] - 2 * r) / (step if d < 2 else max(step, 0.12)))), 1); ax.append(np.r_[0.0, np.linspace(r, S[d] - r, m + 1), S[d]])
    V, T, F, key = [], [], [], {}
    for d in range(3):
        u, v = [q for q in range(3) if q != d]
        for side in (0, 1):
            if ("-+"[side] + "abc"[d]) in skip: continue
            def vid(i, j):
                c = [0, 0, 0]; c[d] = 0 if side == 0 else len(ax[d]) - 1; c[u] = i; c[v] = j; c = tuple(c)
                if c not in key: key[c] = len(V); V.append([ax[0][c[0]], ax[1][c[1]], ax[2][c[2]]])
                return key[c]
            for i in range(len(ax[u]) - 1):
                for j in range(len(ax[v]) - 1):
                    q = [vid(i, j), vid(i + 1, j), vid(i + 1, j + 1), vid(i, j + 1)]; n = np.zeros(3); n[d] = 1 if side else -1
                    for t in ((q[0], q[1], q[2]), (q[0], q[2], q[3])): T.append(t); F.append((d, *n))
    V = np.array(V); T = np.array(T); F = np.array(F); off = rng.random(3) * 50
    # (round at its edges, more where the noise says a corner is gone; and no face of it flat)
    R = r * (1.0 + 0.5 * value(V * 7.0 + off, 3)); near = np.minimum(V, S - V); R = np.where((near < 1e-6).sum(1) >= 2, R + chip * np.clip(value(V * 4.3 + off, 5) * 2.2 - 0.5, 0, 1.4), R)[:, None]
    inner = np.clip(V, np.minimum(r, S / 2), S - np.minimum(r, S / 2)); d = V - inner; l = np.linalg.norm(d, axis=1, keepdims=True); W = np.where(l > 1e-9, inner + d / np.maximum(l, 1e-9) * (2 * r - R), V)
    W = np.where((l > r * 1.01), W, V); out = np.where(near < 1e-6, np.where(V < S / 2, -1.0, 1.0), 0.0); W = W + out * (rough * (value(V * 3.1 + off, 7) + 0.5 * value(V * 9.0 + off, 9)))[:, None]
    if wear is not None: W[:, 2] -= wear(V[:, 0], V[:, 1]) * (V[:, 2] > S[2] - 1e-6)
    Q = put(W[:, 0], W[:, 1], W[:, 2]); n = np.cross(Q[T[:, 1]] - Q[T[:, 0]], Q[T[:, 2]] - Q[T[:, 0]])
    want = put(W[T].mean(1)[:, 0] + 0.01 * F[:, 1], W[T].mean(1)[:, 1] + 0.01 * F[:, 2], W[T].mean(1)[:, 2] + 0.01 * F[:, 3]) - Q[T].mean(1); n = np.where(((n * want).sum(1) < 0)[:, None], -n, n)
    N = np.zeros_like(Q)
    for c in range(3): np.add.at(N, T[:, c], n)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
    # its picture: one stone of the wall's, large enough for its longest side and as near to life size as that allows
    la, lb = max(S[0], S[1]), max(min(S[0], S[1]), S[2]); fit = []
    for (cu, cv, hw, hh) in STONES: fit.append(max(la / (2 * hw), lb / (2 * hh)))      # (metres a picture would be wide)
    fit = np.array(fit); order = np.argsort(fit); w = k or 9.0; good = order[fit[order] <= max(w * 1.45, fit[order[5]])]; pick = good[int(rng.random() * len(good))]; m = max(fit[pick], 6.5); cu, cv = STONES[pick][:2]
    flip = rng.integers(0, 2, 2) * 2 - 1; long = 0 if S[0] >= S[1] else 1; d = F[:, 0].astype(int); X = W[T] - S / 2
    a = np.where((d == 2)[:, None], X[:, :, long], np.where((d == long)[:, None], X[:, :, 1 - long], X[:, :, long])); b = np.where((d == 2)[:, None], X[:, :, 1 - long], X[:, :, 2])
    add(g, Q[T], N[T], np.stack([cu + flip[0] * a / m, (cv + flip[1] * b / m) * 2.0], 2))


def steps(rng):
    for i, s0 in enumerate(EDGE):
        y = LEVEL + RISE * (i + 1); w = float(half(s0)) + 0.05; n = 3 if rng.random() < 0.45 else 4; cut = np.cumsum(0.75 + 0.5 * rng.random(n)); cut = np.r_[0, cut / cut[-1]] * 2 * w - w
        for k in range(n):
            e0, e1 = cut[k] + 0.004, cut[k + 1] - 0.004; dy, da = 0.008 * (rng.random() - 0.5), 0.016 * (rng.random() - 0.5); lean = 0.006 * (rng.random() - 0.5); long = GOING + 0.075; thick = RISE + 0.05
            put = lambda a, b, c, s0=s0, e0=e0, y=y, dy=dy, da=da, lean=lean: L.put(s0 - 0.03 + da + a, e0 + b, y - thick + c + dy + lean * (b - 0.3))
            # (hollowed by feet: most at its front edge, in the middle of the stairs)
            wear = lambda a, b, e0=e0: 0.020 * np.exp(-((e0 + b) / 0.62) ** 2) * (0.55 + 0.45 * np.exp(-a / 0.14)) + 0.004 * np.exp(-a / 0.05)
            block("tread", (long, e1 - e0, thick), put, 0.018, 1000 + 10 * i + k, step=0.17, skip="-c +a" + ("" if k else "") , wear=wear)
        # (between and under them: the dark of the joints)
        a, b = s0 + 0.03, s0 + GOING + 0.05; q = [L.put(s, e, h) for s, e, h in ((a, -w, y - RISE - 0.05), (a, w, y - RISE - 0.05), (a, w, y - 0.035), (a, -w, y - 0.035), (b, w, y - 0.035), (b, -w, y - 0.035))]; d = L.at(a)[1]
        quad("stone", q[0], q[1], q[2], q[3], (-d[0], 0, -d[1]), (0.10, 0.1), (0.102, 0.1), (0.102, 0.102), (0.10, 0.102)); quad("stone", q[3], q[2], q[4], q[5], (0, 1, 0), (0.10, 0.1), (0.102, 0.1), (0.102, 0.102), (0.10, 0.102))

def cobbled(s0, s1, y):
    n = max(int(math.ceil((s1 - s0) / 0.4)), 1); s = np.linspace(s0, s1, n + 1)
    for a, b in zip(s[:-1], s[1:]):
        for k in range(4):
            f0, f1 = k / 2 - 1, (k + 1) / 2 - 1; c = [(a, f0), (b, f0), (b, f1), (a, f1)]; P = [L.put(x, f * (half(x) + 0.04), y) for x, f in c]
            quad("cobbles", *P, (0, 1, 0), *[(f * float(half(x)) / 2.5, x / 2.5) for x, f in c])

def walls(g, rng):
    s = np.r_[np.arange(0.28, END - 0.62, 0.45), END - 0.62]
    for sg in (-1.0, 1.0):
        inn, outw = lambda x: sg * half(x), lambda x: sg * (half(x) + WALL)
        for a, b in zip(s[:-1], s[1:]):
            for f, n, foot in ((inn, -sg, lambda x: level(x) - 0.45 - RISE), (outw, sg, lambda x: min(float(g(*L.put(x, f(x), 0)[[0, 2]])), float(ramp(x)) - 0.4) - 0.7)):
                q = [(a, foot(a)), (b, foot(b)), (b, float(ramp(b)) + PAR), (a, float(ramp(a)) + PAR)]; P = [L.put(x, f(x), y) for x, y in q]
                nn = [np.array([-L.at(x)[1][1] * n, 0, L.at(x)[1][0] * n]) for x, _ in q]; quad("stone", *P, np.array(nn), *[(x * K + (0.37 if sg > 0 else 0.0), -y * 2 * K) for x, y in q])
        # the coping: one block after the other up the wall, each a little its own
        x = 0.42; k = 0
        while x < END - 0.66:
            n = min(0.62 + 0.55 * rng.random(), END - 0.64 - x)
            if END - 0.64 - x - n < 0.35: n = END - 0.64 - x
            h, ov, sh = 0.17 + 0.05 * rng.random(), 0.045 + 0.025 * rng.random(), 0.02 * (rng.random() - 0.5); w = WALL + 2 * ov; tip = 0.012 * (rng.random() - 0.5)
            put = lambda a, b, c, x=x, ov=ov, sh=sh, tip=tip, w=w: L.put(x + 0.004 + a, sg * (half(x + a) + WALL / 2) + (b - w / 2) + sh, ramp(x + a) + PAR - 0.03 + c + tip * (a - 0.4))
            block("dressed", (n - 0.008, w, h + 0.03), put, 0.030, 5000 + int(sg) * 700 + k, step=0.24, chip=0.022, rough=0.008, skip="-c", k=9.0); x += n; k += 1
        # the pillar by the car park, with its cap
        e = sg * (HALF + WALL / 2 + 0.02); f = float(min(g(*L.put(END - 0.3, e, 0)[[0, 2]]), TOP - 0.4)) - 0.5; y = TOP + PAR + 0.30
        # (courses of two blocks, laid the one way and the other in turn; the cap one stone)
        n = int(round((y - f) / 0.29)); hc = (y - f) / n
        for i in range(n):
            part = 0.34 + 0.34 * rng.random()
            for j, (b0, b1) in enumerate(((0.0, part), (part, 0.72))):
                sh = 0.012 * (rng.random(2) - 0.5); size = (0.72, b1 - b0 - 0.006, hc - 0.006) if i % 2 else (b1 - b0 - 0.006, 0.72, hc - 0.006)
                put = lambda a, b, h, i=i, b0=b0, sh=sh: L.put(END - 0.33 - 0.36 + a + sh[0] + (0 if i % 2 else b0), e - 0.36 + b + sh[1] + (b0 if i % 2 else 0), f + i * hc + h)
                block("dressed", size, put, 0.020, 9000 + int(sg) * 400 + 10 * i + j, step=0.24, chip=0.020, rough=0.007, skip="")
        put = lambda a, b, h: L.put(END - 0.33 - 0.43 + a, e + b - 0.43, y - 0.005 + h); block("dressed", (0.86, 0.86, 0.19), put, 0.045, 9900 + int(sg), step=0.2, chip=0.024, rough=0.008, k=9.0)


def colliders(path):
    """Boxes of a quarter of a metre, those of one height side by side as one: the steps, and the walls."""
    q = 0.25; p = L.p; x0, z0 = np.floor(p.min(0) - 3.5); x1, z1 = np.ceil(p.max(0) + 3.5); nx, nz = int((x1 - x0) / q), int((z1 - z0) / q); Z, X = np.mgrid[0:nz, 0:nx]; cx, cz = x0 + (X + 0.5) * q, z0 + (Z + 0.5) * q; s, e = L.find(cx, cz); e = np.abs(e); h = half(s)
    inside = (s > 0.06) & (s < END - 0.02); floor = inside & (e < h + 0.12); wall = (s > 0.3) & (s < END) & (e >= h + 0.12) & (e < h + WALL - 0.02); top = np.where(floor, np.round(level(s), 4), np.where(wall, np.round((ramp(s) + PAR + 0.17) * 10) / 10, -1e9)); out = []
    for i in range(nx):
        j = 0
        while j < nz:
            t = top[j, i]; k = j
            while k < nz and top[k, i] == t: k += 1
            if t > -1e8: lo = t - (0.75 if floor[j, i] else 1.9); out.append((x0 + i * q - AT[0], lo - AT[1], z0 + j * q - AT[2], x0 + (i + 1) * q - AT[0], t - AT[1], z0 + k * q - AT[2]))
            j = k
    # (columns with the same boxes side by side: one)
    done, res = {}, []
    for b in out:
        key = (b[1], b[2], b[4], b[5])
        if key in done and abs(res[done[key]][3] - b[0]) < 1e-6: r = res[done[key]]; res[done[key]] = r[:3] + (b[3],) + r[4:]
        else: done[key] = len(res); res.append(b)
    return res


def main():
    g = Ground(sys.argv[1]); os.makedirs(OUT, exist_ok=True); rng = np.random.default_rng(1327)
    s = np.arange(0, END, 1.0); p = L.at(s)[0]; gy = g(p[:, 0], p[:, 1]); print("%.1f m long, %d steps of %.1f cm, the last at %.1f m; %d stones in the photograph" % (END, RISE_N, 100 * RISE, EDGE[-1], len(STONES)))
    print("the ground over the steps (m): " + " ".join("%.1f" % v for v in gy - ramp(s)))
    steps(rng); walls(g, rng); low = 0.045      # (the cobbles' joints and tops lie round their plane)
    cobbled(-0.02, EDGE[0] + 0.03, LEVEL)
    for f in FLIGHTS: cobbled(EDGE[f - 1] + GOING + 0.03, EDGE[f] + 0.03, LEVEL + RISE * f - 0.012)
    cobbled(EDGE[-1] + GOING + 0.03, END - 0.33, TOP - 0.012)
    # (a sill of three stones where the car park's asphalt begins)
    for k in range(3):
        w = 2 * (HALF + 0.03) / 3; put = lambda a, b, c, k=k: L.put(END - 0.35 + a, -HALF - 0.03 + k * w + 0.004 + b, TOP + 0.004 - 0.25 + c); block("tread", (0.35, w - 0.008, 0.25), put, 0.014, 7000 + k, step=0.2, skip="-c")
    n = 0
    with open(os.path.join(OUT, "stairs.mesh"), "w", newline="\n") as f:
        for name, parts in MESH.items():
            T = np.concatenate(parts); T[:, :, :3] -= AT; n += len(T); f.write("mesh main.%s %d\n" % (name, len(T))); np.savetxt(f, T.reshape(-1, 8), fmt="%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f"); print("%-8s %6d triangles" % (name, len(T)))
    boxes = colliders(OUT)
    with open(os.path.join(OUT, "stairs.col"), "w", newline="\n") as f:
        f.write("# the castle stairs' sidecar (engine/place_package.h), from the place's `at`. Written by tools/castle/make_castle_stairs.py: do not edit.\n# the steps and the walls\n")
        for b in boxes: f.write("box %.3f %.3f %.3f %.3f %.3f %.3f\n" % b)
        f.write("# no grass on it\n"); x = np.arange(L.p[0, 0] - 1.5, L.p[-1, 0], 1.0); z = np.arange(L.p[:, 1].min() - 3.5, L.p[:, 1].max() + 3.5, 0.05)
        for a in x:      # (strips of a metre, a hand past the walls' outer face: the land's grass is cut by the metre, and blades came up between the steps)
            ok = np.zeros(len(z), bool)
            for b in (0.1, 0.5, 0.9): s, e = L.find(np.full(len(z), a + b), z); ok |= (np.abs(e) < half(s) + WALL + 0.35) & (s > -0.5)
            if ok.any(): f.write("nograss %.2f %.2f %.2f %.2f\n" % (a - AT[0], z[ok].min() - AT[2], min(a + 1.0, 100.0) - AT[0], z[ok].max() - AT[2]))
        f.write("# marks (the loader skips them; engine/stone_stairs.h reads them), from `at`:\n#   stair <x> <y> <z> <half>: a point of its middle line, the steps' level there, half its width with its walls\n#   lamp_post <x> <y> <z> <arm x> <arm z> <seed> <snap>: as castle_grounds' (places/world.cpp castle_grounds_marks)\n")
        for x in np.r_[np.arange(0, END, 0.5), END]: q = L.put(x, 0, min(float(ramp(x)), float(level(x + 0.2)))) - AT; f.write("stair %.3f %.3f %.3f %.3f\n" % (*q, float(half(x)) + WALL))
        i = EDGE[FLIGHTS[1] - 1] + 0.8; q = L.put(i, HALF + WALL + 0.55, 0) - AT; d = L.at(i)[1]; f.write("lamp_post %.3f 0 %.3f %.4f %.4f 186767077 1\n" % (q[0], q[2], d[1], -d[0]))
    lo, hi = L.p.min(0) - 3.0, L.p.max(0) + 3.0
    open(os.path.join(OUT, "castle_stairs.places"), "w", newline="\n").write("# THE STONE STAIRCASE from the castle's car park down to the stone bridge.\n# Written by tools/castle/make_castle_stairs.py: home coordinates.\nplace castle_stairs\n  shape rect %.2f %.2f %.2f %.2f\n  at %.3f %.3f %.3f\n  clear rocks 2\n" % (lo[0], lo[1], min(hi[0], 99.9), hi[1], *AT))
    print("%d triangles, %d boxes; outline %.1f %.1f .. %.1f %.1f" % (n, len(boxes), *lo, *hi))
    if len(sys.argv) > 2: sheet(sys.argv[2])


def sheet(path, W=1500, H=900):
    """A view up the stairs and one from above, each point in its stone's colour."""
    tex = np.asarray(Image.open(os.path.join(ROOT, "assets", "tex", "Bricks078", "Bricks078_8K-JPG_Color.jpg")).resize((2048, 1024), Image.BOX)).astype(float) / 255; sun = np.array([-0.5, 0.75, -0.45]); sun /= np.linalg.norm(sun); out = Image.new("RGB", (W, 2 * H))
    for v, (eye, to) in enumerate((((73.2, 41.0, 325.9), (86.0, 41.3, 328.5)), ((79.0, 48.0, 318.0), (86.0, 42.0, 328.0)))):
        eye, to = np.array(eye), np.array(to); f = to - eye; f /= np.linalg.norm(f); r = np.cross(f, (0, 1, 0)); r /= np.linalg.norm(r); u = np.cross(r, f); img = np.zeros((H, W, 3)) + (0.45, 0.55, 0.7); Z = np.full((H, W), 1e9)
        for name, parts in MESH.items():
            T = np.concatenate(parts); T = T[((T[:, 0, :3] - eye) * T[:, :, 3:6].mean(1)).sum(1) < 0]; ar = np.linalg.norm(np.cross(T[:, 1, :3] - T[:, 0, :3], T[:, 2, :3] - T[:, 0, :3]), axis=1) / 2; far = np.linalg.norm(T[:, :, :3].mean(1) - eye, axis=1); n = np.clip((ar * (900 / np.maximum(far, 0.5)) ** 2 * 1.6).astype(int), 3, 60000); idx = np.repeat(np.arange(len(T)), n); rng = np.random.default_rng(1)
            a = rng.random((len(idx), 2)); a = np.where(a.sum(1, keepdims=True) > 1, 1 - a, a); w = np.stack([1 - a.sum(1), a[:, 0], a[:, 1]], 1)[:, :, None]; q = (T[idx] * w).sum(1); p = q[:, :3] - eye; z = p @ f; ok = z > 0.2; q, p, z = q[ok], p[ok], z[ok]; X = (W / 2 + 900 * (p @ r) / z).astype(int); Y = (H / 2 - 900 * (p @ u) / z).astype(int); ok = (X >= 0) & (X < W) & (Y >= 0) & (Y < H); q, z, X, Y = q[ok], z[ok], X[ok], Y[ok]
            c = tex[(np.mod(q[:, 7], 1) * 1023).astype(int), (np.mod(q[:, 6], 1) * 2047).astype(int)] if name != "cobbles" else np.full((len(q), 3), 0.42); c = c * (0.35 + 0.75 * np.clip(q[:, 3:6] @ sun, 0, 1))[:, None]; o = np.argsort(-z); X, Y, z, c = X[o], Y[o], z[o], c[o]; np.minimum.at(Z, (Y, X), z); near = z <= Z[Y, X] + 0.02; img[Y[near], X[near]] = c[near]
        out.paste(Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)), (0, v * H))
    out.save(path, quality=92)


if __name__ == "__main__": main()

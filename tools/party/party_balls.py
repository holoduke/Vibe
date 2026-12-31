# THE RIVER OF MIRROR BALLS (2026-12-31, the owner: "Put lots of balls on ceiling ... in lobby of disco add many ball ceiling", "very artistic ceiling"):
# some thirteen hundred mirror balls, from a fist to a metre and a quarter, under a ceiling of black mirror. It rises in the foyer as an eddy, runs down
# over the stair as two strands that wind round each other, and at the foot turns into a spiral round the one great ball that turns (the dynamic model's,
# levels/city/code/party_centre.cpp). Gold at the street, then rose, violet, silver. Small bulbs hang between them: every ball shows them all.
# Its own mesh (afterglow_balls.mesh, set v): a ball is flat panes, each a hair out of true, as the panes of a real one are.
LOBBY_BALL = (24.0, 36.2, CH - 1.42, .64)                       # x, y, z, radius: the great ball (KEEP IN STEP: party_centre.cpp kLobbyBall)
_SIZES = ((.055, 5), (.085, 7), (.125, 9), (.18, 11), (.26, 14), (.36, 18), (.46, 22))


@tmpl
def t_mirror_ball(t, k, var, g):
    """A mirror ball of size k: its panes (material g), and from a hand's size up the dark ball they are glued to."""
    r, rings = _SIZES[k]; rng = random.Random(977 * k + 31 * var); m = t.m(g); gap = .0016 if r > .1 else 0.0
    for j in range(rings):
        t0, t1 = math.pi * j / rings, math.pi * (j + 1) / rings; tm = (t0 + t1) / 2; n = max(5, round(2 * rings * math.sin(tm))); off = rng.random()
        gt, ga = gap / r, gap / r / max(.25, math.sin(tm))
        for i in range(n):
            a0, a1 = TAU * (i + off) / n + ga, TAU * (i + 1 + off) / n - ga; am = (a0 + a1) / 2
            q = [(r * math.sin(b) * math.cos(a), r * math.sin(b) * math.sin(a), r * math.cos(b)) for b, a in ((t1 - gt, a0), (t1 - gt, a1), (t0 + gt, a1), (t0 + gt, a0))]
            tt, ta = tm + rng.gauss(0, .022), am + rng.gauss(0, .022) / max(.3, math.sin(tm)); m.quad(*q, n=[(math.sin(tt) * math.cos(ta), math.sin(tt) * math.sin(ta), math.cos(tt))] * 4)
    if gap: M.ellip(t.m('dark'), (0, 0, 0), r * .975, r * .975, r * .96, 10, 6)


class River:
    """Balls thrown in, the big ones first, none touching another; each hangs `drop` under the ceiling at its place."""
    def __init__(self, seed): self.rng = random.Random(seed); self.at = {}; self.n = 0; self.big = .0
    def clear(self, p, r, gap):
        cx, cy = int(p[0] // .5), int(p[1] // .5)
        for i in range(cx - 2, cx + 3):
            for j in range(cy - 2, cy + 3):
                for q, s in self.at.get((i, j), ()):
                    if (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2 + (q[2] - p[2]) ** 2 < (r + s + gap) ** 2: return False
        return True
    def put(self, p, r): self.at.setdefault((int(p[0] // .5), int(p[1] // .5)), []).append((p, r))
    def throw(self, box, ceil, place, colour, counts, bulbs, inside=lambda x, y, r: True):
        """box: x0 y0 x1 y1; ceil(x, y): the ceiling; place(x, y) -> strength 0 .. 1 of the stream there, the farthest a ball hangs there; colour(x, y, rng) -> material;
        counts: tries for each size, the smallest first."""
        rng = self.rng
        for k in reversed(range(len(_SIZES))):
            r = _SIZES[k][0]
            for _ in range(counts[k]):
                x, y = rng.uniform(box[0] + r, box[2] - r), rng.uniform(box[1] + r, box[3] - r); s, far = place(x, y)
                if not inside(x, y, r): continue
                want = (0.0, 0.0, .12, .30, .48, .62, .74)[k]                                     # (the bigger, the nearer the heart of the stream)
                if s < want or rng.random() > .35 + .65 * s: continue
                h = far * (rng.random() ** 1.6 if k < 4 else .25 + .5 * rng.random()); z = max(ceil(x, y) - .03 - r - max(0.0, h - r), _tread(y - r) + 2.42 + r)      # (over everybody's head)
                if z > ceil(x, y) - r - .02: continue
                if not self.clear((x, y, z), r, .012): continue
                self.put((x, y, z), r); self.n += 1; stamp(W, t_mirror_ball(k, rng.randrange(3), colour(x, y, rng)), x, y, z, rng.uniform(0, TAU))
                if ceil(x, y) - z - r > .05: W.cyl('dark', (x, y, z + r - .004), (x, y, ceil(x, y)), .0022 + .004 * r, 4, None, False)
        done = 0
        for _ in range(bulbs * 6):                                                               # the bulbs, on their wires
            if done == bulbs: break
            x, y = rng.uniform(box[0] + .1, box[2] - .1), rng.uniform(box[1] + .1, box[3] - .1); s, far = place(x, y)
            if not inside(x, y, .05): continue
            z = max(ceil(x, y) - .10 - (far + .12) * rng.random(), _tread(y) + 2.45)
            if not self.clear((x, y, z), .02, .03): continue
            self.put((x, y, z), .02); done += 1; W.ball('bulb', x, y, z, .013, seg=7, rings=5); W.cyl('dark', (x, y, z + .012), (x, y, ceil(x, y)), .0018, 3, None, False)


def _tread(y):
    """The floor under y on the way down (party_shell.py stair): 33 risers, a landing half way."""
    run = (CS[3] - CS[2] - 1.3) / 32; e = CS[2]
    if y <= e: return FL
    for i in range(1, 33):
        e += run + 1.3 if i == 16 else run
        if y < e: return FL - (FL - LOW) / 33 * i
    return LOW


def _pick(rng, *w):
    """One of (material, weight) ..."""
    x = rng.random() * sum(b for _, b in w)
    for g, b in w:
        x -= b
        if x <= 0: return g
    return w[-1][0]


def river_of_balls():
    mid = (CS[0] + CS[1]) / 2; bx, by, bz, br = LOBBY_BALL
    with zone('v'):
        # ---- the foyer: an eddy over the way in, thinning out to the walls
        F0, F1, FY0, FY1, FC = 18.1, 29.5, 14.5, 18.1, 5.27
        def eddy(x, y):
            u, v = (x - mid) / 1.55, y - 16.3; p = math.hypot(u, v); a = math.atan2(v, u); s = .5 + .5 * math.cos(2 * a - 3.2 * p + .6); s *= max(0.0, 1 - max(0.0, p - 1.2) / 2.8); return max(0.0, min(1.0, s + .55 * math.exp(-p * p / .5))), .16 + .62 * math.exp(-p * p / 1.6)
        gold = lambda x, y, rng: _pick(rng, ('mirror_g', .50), ('mirror_r', .22), ('mirror', .28))
        a = River(5); a.throw((F0, FY0, F1, FY1), lambda x, y: FC, eddy, gold, (170, 230, 240, 200, 140, 60, 14), 40); print('PARTY balls in the foyer', a.n)
        # ---- the stair: two strands that wind round each other down the slope
        ceil = lambda x, y: 3.3 if y < CS[2] else 3.3 + (CH - 3.3) * min(1.0, (y - CS[2]) / (CS[3] - CS[2]))
        def strands(x, y):
            t = max(0.0, min(1.0, (y - 18.3) / (CS[3] - 18.3))); w = TAU * (y - 18.3) / 5.2; best = 0.0; far = .10
            for side in (0.0, math.pi):
                c = mid + 1.02 * math.sin(w + side); d = abs(x - c); s = math.exp(-(d / .62) ** 2); low = .5 + .5 * math.cos(w + side)
                if s > best: best = s
                far = max(far, s * (.16 + (.30 + .62 * t) * low))
            return best, far
        def dusk(x, y, rng):
            t = (y - 18.3) / (CS[3] - 18.3) + rng.gauss(0, .12)
            return _pick(rng, ('mirror_g', max(0.0, .50 - 1.3 * t)), ('mirror_r', max(0.02, .42 - 1.1 * abs(t - .40))), ('mirror_v', max(0.0, .85 * t - .30)), ('mirror', .42))
        b = River(11); b.throw((CS[0] + .03, 18.35, CS[1] - .03, CS[3] + .05), ceil, strands, dusk, (420, 620, 700, 600, 420, 200, 60), 70); print('PARTY balls over the stair', b.n)
        # ---- the lobby: three arms wound round the great ball; the strands come in along one of them
        def galaxy(x, y):
            u, v = x - bx, y - by; p = math.hypot(u, v); a = math.atan2(v, u); arm = .5 + .5 * math.cos(3 * (a + math.pi / 2) + 2.6 * math.log(max(p, .3) / 6.0)); arm = arm ** 1.3
            edge = max(0.0, 1 - max(0.0, p - 5.2) / 1.6); heart = math.exp(-((p - 1.15) / .55) ** 2)
            return max(0.0, min(1.0, arm * (.45 + .55 * edge) + .75 * heart)), .10 + arm * edge * (.28 + .75 * math.exp(-p / 2.4)) + .55 * heart
        def night(x, y, rng):
            p = math.hypot(x - bx, y - by) / 5.8 + rng.gauss(0, .10)
            return _pick(rng, ('mirror_v', max(0.05, .62 - 1.0 * abs(p - .45))), ('mirror_r', max(0.0, .70 * p - .30)), ('mirror_g', max(0.0, .5 * p - .34)), ('mirror', .55))
        c = River(23); c.put((bx, by, bz), br)
        for z in (bz + br, CH - .2): c.put((bx, by, z), .05)
        c.throw((18.35, 30.15, 29.65, 41.1), lambda x, y: CH, galaxy, night, (620, 950, 1100, 950, 700, 400, 170), 120); print('PARTY balls in the lobby', c.n)
        W.cyl('dark', (bx, by, bz + br - .01), (bx, by, CH), .012, 8); W.lathe('bronze', [(0, 0), (.09, 0), (.10, .02), (.10, .05), (0, .05)], bx, by, CH - .05, 28)
        # the black mirror they hang from, a finger under the plain ceiling
        W.quad('mirror_k', (CS[0], CS[3], CH - .012), (CS[1], CS[3], CH - .012), (CS[1], CS[2], 3.288), (CS[0], CS[2], 3.288)); W.quad('mirror_k', (CS[0], CS[2], 3.288), (CS[1], CS[2], 3.288), (CS[1], 18.2, 3.288), (CS[0], 18.2, 3.288))
        for q in ((18.21, 30.1, 29.79, 44.98), (CS[0], CS[3], CS[1], 30.1)): ceil_quad('mirror_k', *q, CH - .012)

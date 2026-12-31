# The film's planned moves, read by moves.py: name -> (the car's track) -> film(..). Frames count from the run's first.
def river_race(t):
    # One take, no cut: down into the valley, low over the station river between its banks, up over Northbank's last corner and the stands, down into the first corners behind the red car,
    # once along its side and away over the Basin. (The owner: "Before race track scene with F1 fly over river close up a bit. Show only a short part of the race.") R + 149: he is 50 m from the grid.
    R = int(t.f[np.argmax(t.raw[:, 0] > 714)]) - 149; Q = R + 150      # (Q: the camera leaves the river; the field has just got away)
    river = River(course(), [(Q - 520, 5700, 0, 66, 250, -10, 72), (Q - 440, 5880, 6, 33, 220, -3, 76), (Q - 370, 6060, 6, 11, 170, 2, 82), (Q - 300, 6250, 3, 4.4, 150, 3, 88), (Q - 230, 6450, 3, 3.6, 140, 3.2, 90),
                              (Q - 160, 6670, -3, 3.4, 135, 3.6, 90), (Q - 100, 6870, 0, 5, 130, 6, 88), (Q - 40, 7080, 0, 12, 125, 9, 86), (Q + 20, 7290, 0, 24, 115, 14, 82), (Q + 80, 7480, 0, 40, 110, 16, 80)])
    up = Fly([(Q - 120, -420, 36, -3950, 40, 0, 86), (Q - 40, -200, 46, -3945, 44, 6, 84), (Q + 25, 4, 70, -3840, 46, 0, 80), (Q + 90, 215, 86, -3705, 46, -6, 78), (Q + 155, 465, 84, -3625, 40, -8, 74), (Q + 220, 710, 76, -3600, 40, -5, 72), (Q + 300, 960, 68, -3600, 40, 0, 72)])
    fall_in = Orbit(t, [(Q + 60, 0, 640, 24, 0, 1.0, 10, 72, 0), (Q + 120, 1, 440, 22, 0, 1.0, 10, 72, 0), (Q + 180, 2, 255, 15, 0, .9, 8, 70, 0), (Q + 240, 4, 104, 8.0, 0, .8, 6, 70, 0), (Q + 290, 5, 27, 3.2, 0, .8, 6, 71, 0), (Q + 325, 4, 8.5, 1.5, 0, .85, 7, 74, 0), (Q + 355, 3, 5.3, 1.15, 0, .85, 7, 77, 0), (Q + 420, 2, 5.0, 1.05, 0, .85, 7, 78, 0),
                        (Q + 480, -14, 5.3, .9, 0, .7, 3, 74, 0), (Q + 530, -52, 5.0, .8, 0, .6, .9, 70, -1), (Q + 585, -108, 4.6, .8, .2, .55, .1, 66, -2), (Q + 640, -146, 6.0, 1.1, .4, .6, -.4, 62, 0), (Q + 720, -150, 7, 1.5, .5, .6, -1, 60, 0)])
    away = Orbit(t, [(Q + 600, -128, 5.6, 1.0, .4, .6, -.4, 62, 0), (Q + 680, -96, 7.6, 2.9, 0, .7, 1, 66, 0), (Q + 750, -52, 9.6, 6.2, 0, .8, 9, 72, 0), (Q + 820, -30, 9.0, 11.5, 0, .8, 32, 76, 0), (Q + 900, -24, 8.0, 19, 0, .8, 60, 78, 0)], soft=20)
    return film(t, Q - 440, 1300, [(river, None), (up, (Q - 95, Q + 25)), (fall_in, (Q + 120, Q + 250)), (away, (Q + 610, Q + 680))], shake=.6)

# The sea cliffs: the wall faces east, so all of it in the morning.
CLIFF = 700
def cliffs_raven(t):
    """In one: low over the sea along the wall, up past the lookout that sticks out of it, round behind it, well over the pines, and the sea is there again."""
    f = CLIFF
    return film(t, f, 675, [(World([(f, 1748, 24.2, -1400, 1668, 34, -1560, 82, 0), (f + 62, 1726, 23.6, -1500, 1660, 38, -1660, 84, 0), (f + 124, 1708, 24.0, -1600, 1652, 42, -1760, 86, 0), (f + 185, 1701, 26.0, -1700, 1638, 50, -1850, 86, 0), (f + 246, 1700, 34, -1785, 1622, 60, -1922, 82, 0),
        (f + 306, 1692, 49, -1858, 1612, 69, -1965, 76, 0), (f + 374, 1676, 66, -1922, 1608, 71, -1977, 70, 0), (f + 440, 1660, 87, -1974, 1608, 75, -1977, 70, 0), (f + 510, 1636, 106, -2014, 1612, 82, -1968, 72, 0), (f + 590, 1598, 114, -2034, 1648, 92, -1930, 74, 0), (f + 675, 1556, 118, -2024, 1730, 101, -1880, 74, 0)]), None)], shake=.4, lean=.4)

# The mountain road and its tunnel. P: the car is under the portal. (To its right there are 2.4 m to the tunnel's wall, to its left 5.6; an eye in the wall is out in the daylight.)

MOUTHS = (-11241, -12678)      # (the tunnel's two mouths, x: tools/video/routes.py says them)
def tunnel_through(t):
    """With the race car into the dark and once round it, to its pipes; there it lifts, goes down through the gears and is off with the camera on its tail, faster and faster, out into the
    light. There it has to brake for the bend and the camera does not: over it and on along the road, bend after bend, till it takes off (the owner: "when behind the car the camera should go faster,
    then the car go out of the tunnel, continue following the road quickly, then fly to the new city"). (tunnel.route: what he drives, x y z and how fast; tunnel.road: the camera's own way.
    All of it at the speed it goes; the long middle, where nothing changes behind him, is left out: `jump` in one_take_cut.py.)"""
    at = lambda x: int(t.f[np.argmax(t.raw[:, 0] < x)]); P, E = at(MOUTHS[0]), at(MOUTHS[1]); v = gaussian_filter1d(t.speed, 4); i = P - t.first + 240; L = int(t.f[i + np.argmax(np.diff(v)[i:] < -.05)])      # (under the near portal; under the far one; he lifts)
    S = int(t.f[L - t.first + np.argmin(v[L - t.first:L - t.first + 200])]); A = S + 215; B = at(MOUTHS[1] + 325); print(f'  tunnel: in at {P}, lifts at {L}, slowest at {S}, out at {E} , left out {A} - {B}: TUN in one_take_cut.py; {v[A - t.first]:.0f}, {v[B - t.first]:.0f} m/s there, {v[E - t.first]:.0f} out'); q = (L - P) / 232
    k = [(P - 100, 22, 21, 5.2, 0, .7, 9, 66, 0), (P - 45, 7, 9.5, 2.5, 0, .8, 8, 72, 0), (P, 0, 6.2, 1.3, 0, .9, 9, 76, 0)] + [(P + int(j * q), *r) for j, *r in [(48, -44, 5.0, .95, 0, .7, 3, 76, 1), (92, -98, 4.5, .8, 0, .55, .5, 72, 3), (130, -142, 5.0, .74, 0, .6, 0, 67, 1),
         (164, -184, 5.0, .7, 0, .6, 0, 68, -1), (194, -226, 3.9, .64, 0, .55, .1, 76, -4), (222, -268, 3.2, .6, 0, .52, .4, 82, -4), (248, -308, 3.7, .58, 0, .48, .5, 74, -2)]] + [
         (L + 44, -346, 4.6, .56, 0, .5, -.4, 64, 0), (S + 4, -362, 4.8, .56, 0, .56, 0, 60, 0), (S + 50, -364, 6.6, .62, 0, .62, 2, 72, 0), (S + 120, -362, 7.4, .72, 0, .7, 5, 84, 0), (A - 25, -360, 5.8, .9, 0, .8, 8, 92, 0), (B + 20, -360, 5.8, 1.0, 0, .8, 8, 92, 0), (B + 60, -360, 5.8, 1.0, 0, .8, 8, 92, 0), (B + 140, -360, 5.8, 1.0, 0, .8, 8, 92, 0)]
    r = Road(t, B + PAST); print(f'  he is passed at {B + PAST}, the camera is out at {r.mouth}, {(r.mouth - B) / FPS:.1f} s after the splice'); return film(t, P - 63, r.mouth + TAKE_OFF - (P - 63), [(Orbit(t, k, turn=10, wall=2.0), None), (r, (B + PAST - 60, B + PAST - 12))], shake=.45)

TAKE_OFF = 430      # (pictures along the road beyond)
PAST = 74           # (pictures after the splice at which the camera pulls out and goes by him)
class Road:
    """Behind the car, past it on the other lane, out of the tunnel and on along the road by itself (tunnel.road): faster every moment, as fast as the bends let it, higher and higher."""
    hold = 0.0
    def __init__(self, track, start):
        R = np.array([[float(v) for v in l.split()] for l in open('tools/video/tunnel.road')]); self.p = R[:, :3]; self.s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(self.p, axis=0), axis=1))]; self.i0 = i0 = start
        m = np.argmin(abs(self.p[:, 0] - MOUTHS[1])); lim = np.where(np.arange(len(R)) < m + 30, 400.0, gaussian_filter1d(R[:, 3], 30)); t = track; tr = gaussian_filter1d(t.raw, 5, axis=0); near_ = lambda p: float(self.s[np.argmin(np.linalg.norm((self.p - p)[:, [0, 2]], axis=1))])
        self.a = i0 - 200; car = gaussian_filter1d(np.array([near_(tr[j - t.first]) for j in range(self.a, i0 + 1)]), 6, mode='nearest') - 5.8; s = car[-1]; v = (car[-1] - car[-9]) / 8 * FPS; S = list(car[:-1])
        for j in range(1200): S.append(s); on = (s - self.s[m]) / 700; want = min(92 + 118 * smooth(on), max(np.interp(s + .3 * v, self.s, lim) * 1.15, 150 * smooth(on - .3))); v += np.clip(want - v, -50 / FPS, (46 if on < 0 else 24) * min(1, .25 + j / 40) / FPS); s += v / FPS
        self.S = np.array(S); self.mouth = self.a + int(np.argmax(self.S > self.s[m]))
    def __call__(self, f):
        more = 60; e = self.ride(np.r_[f, f[-1] + 1 + np.arange(more)]); return tuple(v[:-more] for v in e)      # (a second more: what is smoothed has no end in the picture)
    def ride(self, f):
        S = self.S[np.clip(f - self.a, 0, len(self.S) - 1)]; u = (f - self.i0) / FPS; o = (f - self.mouth) / FPS; T = (self.mouth - self.i0) / FPS
        # (at first on the road, a car's height over it; the higher, the less it cares for the bends: the road rounded over 60 m, over 220)
        g = np.arange(0, self.s[-1], 5.0); P = np.stack([np.interp(g, self.s, self.p[:, k]) for k in range(3)], 1); W = [P] + [gaussian_filter1d(P, m / 5.0, axis=0, mode='nearest') for m in (60, 220)]; a, b = smooth((o - .8) / 2.6)[:, None], smooth((o - 2.6) / 3.8)[:, None]
        on = lambda m: (lambda q: (q[0] * (1 - a) + q[1] * a) * (1 - b) + q[2] * b)([np.stack([np.interp(m, g, w[:, k]) for k in range(3)], 1) for w in W])
        # (as fast as it is to go over the ground, whatever the bends it cuts: from the car's speed to the flight's)
        go = np.gradient(gaussian_filter1d(S, 4)) * FPS; go = np.where(o > 0, go[np.argmax(o >= 0)] + 112 * smooth((o - .6) / 6.8), go)
        for _ in range(12): V = np.linalg.norm(np.gradient(gaussian_filter1d(on(S), 3, axis=0), axis=0), axis=1) * FPS; S = np.r_[S[0], S[0] + np.cumsum(np.diff(S) * np.where(o > 0, np.clip(gaussian_filter1d(go / np.maximum(V, 5), 5), .6, 1.7), 1)[1:])]
        up = gaussian_filter1d(np.interp(o, [-T, -T + .5, -.3, .4, 1.2, 2.2, 3.2, 4.2, 5.2, 6.2, 7.2], [1.0, 1.15, 1.7, 2.2, 2.7, 3.8, 6.5, 12, 22, 38, 62]), 12); aside = gaussian_filter1d(np.interp(u, [-.35, .15, .75, T], [0, 2.5, 2.7, 0]), 8)
        d = unit(on(S + 6) - on(S - 6)); eye = on(S) + np.stack([d[:, 2], 0 * u, -d[:, 0]], 1) * aside[:, None]; y = gaussian_filter1d(eye[:, 1], 5) + up
        if 'ground' in globals(): i = np.r_[np.arange(0, len(f), 6), len(f) - 1]; y = y + gaussian_filter1d(np.where(o > .6, np.maximum(np.interp(np.arange(len(f)), i, ground(eye[i][:, [0, 2]])) + .8 * up - y, 0), 0), 16)      # (and where it cuts a bend, over the slope there)
        eye[:, 1] = y; far = np.clip(np.maximum(V * .55, up * 4.6), 14, 190); at = on(S + far); at[:, 1] += np.interp(o, [0, 1, 4, 7], [1.1, 1.4, 3, 14]); q = f >= self.i0
        at = gaussian_filter1d(at, 9, axis=0, mode='nearest'); print(f'  road: {S[-1] - S[q][0]:.0f} m of it in {u[-1]:.1f} s, up to {V.max():.0f} m/s, {V[f == self.mouth][0]:.0f} at the mouth, ends at {np.round(eye[-1])}'); return eye, at, np.interp(u, [0, 1, 1.6 + T, 3 + T], [94, 97, 90, 80]), bank(eye, .3)

cut = lambda f: (f - .9, f - .1)      # (no going over: the next frame is the next rig's)
class Chase:
    """A second aircraft behind it: it flies the same way so many pictures later, so what it does is seen as one who follows sees it - it tips over, only then it goes off to that side, and he
    after it. keys: (frame, pictures behind, right, up, look right, look up, look ahead, lens)."""
    hold = 1.0
    def __init__(self, track, keys, soft=18): self.t, self.k, self.soft = track, keys, soft
    def __call__(self, f):
        v = curve(self.k, f, self.soft); p, r, u, h = self.t.at(f, pos=3, turn=22); raw = gaussian_filter1d(self.t.raw, 5, axis=0); late = f - v[:, 0]
        q = np.stack([np.interp(late, self.t.f, raw[:, i]) for i in range(3)], 1); w = np.stack([np.interp(late, self.t.f, gaussian_filter1d(self.t.fwd[:, i], 16)) for i in range(3)], 1); s = unit(np.cross(unit(w * [1, 0, 1]), [0, 1.0, 0]))
        return q + s * v[:, 1:2] + [0, 1.0, 0] * v[:, 2:3], p + s * v[:, 3:4] + [0, 1.0, 0] * v[:, 4:5] + h * v[:, 5:6], v[:, 6], bank(q, .5, 30, 26)
def jet_lake(t):
    """It comes at us over the woods and by; there it rolls into the bend - the bank first, then the nose comes round -, one who flies behind it goes with it over the lake, and as it rolls out
    it pulls up and is away into the sky. (The owner: "The plane turns too abrupt. No real flight dynamics visible": engine/flown_path.h flies it.)"""
    f = 740; k = [(f, 156, 60, 6, 0, 0, 0, 54, 0), (f + 60, 134, 34, 3.4, 0, 0, 1, 60, 0), (f + 110, 96, 23, 3.0, 0, 0, 2, 66, 0), (f + 160, 52, 22, 5.0, 0, 0, 4, 68, 0), (f + 220, 24, 26, 6.0, 0, 0, 7, 68, 0), (f + 300, 10, 30, 6.0, 0, 0, 8, 68, 0)]
    c = [(f + 100, 13, 4, 6.0, 0, 0, 8, 68), (f + 220, 13, -3, 6.0, 0, 0, 9, 68), (f + 330, 11, -5, 5.0, 0, .5, 9, 66), (f + 450, 11.5, -2, 5.0, 0, 0, 9, 68), (f + 540, 13, 3, 2.5, 0, 1, 10, 70), (f + 610, 18, 4, -1.5, 0, 2, 14, 72), (f + 700, 26, 3, -4, 0, 2, 20, 74)]
    return film(t, f, 700, [(Orbit(t, k, turn=20), None), (Chase(t, c), (f + 120, f + 250))], shake=.6)
def dirt_race(t):
    """Head on into the pack on the start straight, down beside its wheels, in behind it through the first bend, and over the drop with it."""
    f = 1500; k = [(f, 168, 52, 10, 0, .5, 0, 60, 0), (f + 70, 160, 19, 2.6, 0, .6, 0, 66, 0), (f + 130, 118, 5.8, 1.05, 0, .6, 0, 74, 3), (f + 162, 90, 4.4, .95, 0, .65, .6, 78, 3), (f + 194, 60, 4.9, .95, 0, .7, 1.5, 78, 2), (f + 250, 16, 6.2, 1.25, 0, .9, 7, 78, 0), (f + 330, -16, 6.4, 1.2, 0, .9, 6, 78, 0),
                    (f + 410, -30, 7.2, 1.5, 0, .8, 5, 76, 0), (f + 470, -10, 7.4, 3.2, 0, .9, 9, 76, 0), (f + 510, -4, 4.0, 6.2, 0, 1.0, 22, 78, 0), (f + 560, 180, 6.0, 12.0, 0, 2.0, 70, 78, 0)]
    return film(t, f, 540, [(Orbit(t, k, turn=26), None)], shake=.9, lean=.2)

# ---- the one take's scenes (one_take_cut.py): each a move in one, so that a flight can come in at its beginning and go on from its end
def apartment(t):
    """From before the tower through the window of floor 33, past the bed and round the wall's end to what hangs on the hero's wall; there it turns to the next window and is out."""
    f = 700
    return film(t, f, 396, [(World([(f, 1712.0, 209, 4022, 1716, 200, 4076, 58, 0), (f + 40, 1713.8, 202.6, 4048, 1717.0, 199.5, 4078, 66, 0), (f + 70, 1714.9, 200.3, 4063, 1719, 199.3, 4080, 76, 0), (f + 95, 1715.7, 199.8, 4071.2, 1721.6, 199.3, 4079.5, 80, 0),
        (f + 122, 1717.6, 199.75, 4074.6, 1726.0, 199.4, 4075.8, 80, 2), (f + 150, 1720.0, 199.75, 4073.7, 1728.5, 199.45, 4076.5, 78, 2), (f + 170, 1721.6, 199.75, 4073.0, 1729.0, 199.5, 4080.0, 76, 0), (f + 196, 1723.7, 199.75, 4073.5, 1728.4, 199.55, 4081.7, 70, 0),
        (f + 232, 1725.0, 199.75, 4074.7, 1727.8, 199.55, 4081.7, 62, 0), (f + 268, 1725.8, 199.75, 4074.9, 1728.4, 199.55, 4081.3, 60, 0), (f + 292, 1726.4, 199.8, 4074.2, 1732.4, 199.6, 4077.4, 66, 0),
        (f + 314, 1726.2, 199.9, 4072.4, 1732.0, 199.5, 4067.6, 74, -3), (f + 334, 1725.1, 200.1, 4068.8, 1725.6, 199.3, 4058.0, 80, -5), (f + 354, 1723.4, 200.5, 4063.0, 1719.6, 197.6, 4050.0, 80, -6), (f + 374, 1719.8, 200.9, 4052.5, 1709.0, 194.0, 4036.0, 80, -8), (f + 396, 1711.5, 199.5, 4036.0, 1692.0, 187.0, 4024.0, 80, -10)]), None)], shake=.3)
def sports(t):
    """Down to the match, low over the grass with the ball, along with the pass, and over the benches to the rally next door."""
    f = 1400
    ball = Ball(t, [(f, 146, 40, 15, .6, 66), (f + 45, 156, 14, 3.4, .45, 68), (f + 85, 176, 5.0, .85, .3, 70), (f + 135, 216, 4.6, .62, .35, 74), (f + 185, 254, 6.4, 1.2, .5, 76), (f + 260, 272, 13, 4.5, .5, 72)])
    rally = World([(f + 130, 1580, 71.5, 4064, 1600, 68, 4072, 74, 0), (f + 210, 1603, 73.0, 4057, 1632, 67.0, 4066, 72, 0), (f + 280, 1621, 72.6, 4053, 1635, 66.9, 4066, 66, 0), (f + 345, 1634.0, 74.6, 4050, 1635.6, 66.9, 4066, 64, 0), (f + 392, 1646, 77.3, 4047.5, 1657, 67.6, 4066, 68, 0), (f + 430, 1664, 79.0, 4043.5, 1700, 71.0, 4060, 72, 0), (f + 460, 1684, 81, 4038, 1740, 71.0, 4052, 74, 0)])      # (up over the floodlight, not through it)
    return film(t, f, 460, [(ball, None), (rally, (f + 168, f + 262))], shake=.5, lean=.2)
def harbour(t):
    """Over the stacks, down under the crane, to the people on the quay."""
    f = 700
    return film(t, f, 340, [(World([(f, 2078, 78, 4330, 2205, 32, 4456, 64, 0), (f + 80, 2136, 52, 4386, 2222, 28, 4452, 68, 0), (f + 160, 2184, 36, 4428, 2229, 28, 4442, 72, 0), (f + 230, 2209, 28.4, 4449, 2229, 28.6, 4440, 70, 0),
        (f + 290, 2219.5, 26.4, 4458, 2229, 28.4, 4438, 62, 0), (f + 340, 2223.2, 25.9, 4461.2, 2229, 28.4, 4438, 56, 0)]), None)], shake=.4, lean=.3)
def bowling(t):
    """In behind the one who throws, and down the lane after the ball, into the pins. (It leaves the hand at f + 95 and is there at f + 260: VIBE_TEST_PARTY_ROLL.)"""
    f = 1120; k = [(0, 488.0, 59.7, 1654.8, 483.2, 58.1, 1644, 70), (60, 485.7, 58.95, 1652.3, 483.0, 58.1, 1644, 68), (95, 484.75, 58.6, 1650.6, 483.0, 57.95, 1644, 68), (130, 484.2, 58.2, 1647.6, 483.1, 57.7, 1639, 72), (170, 483.7, 57.95, 1643.2, 483.1, 57.65, 1634, 74),
        (215, 483.35, 57.85, 1638.0, 483.1, 57.65, 1629.5, 76), (260, 483.2, 57.8, 1634.0, 483.1, 57.7, 1628.8, 76), (300, 483.15, 57.85, 1632.5, 483.1, 57.8, 1628.6, 74)]
    return film(t, f, 300, [(World([(f + a[0], *a[1:], 0) for a in k]), None)], shake=.3)
def boarding(t):
    """Down along the aircraft to the people on its stairs."""
    f = 860
    return film(t, f, 270, [(World([(f, 1334, 74.5, -566, 1304, 69.5, -517, 66, 0), (f + 70, 1322, 70.6, -546, 1303, 68.6, -516, 64, 0), (f + 150, 1312.6, 68.7, -531.5, 1303, 67.6, -515, 60, 0), (f + 270, 1306.4, 68.1, -526.6, 1302.6, 67.7, -514.6, 56, 0)]), None)], shake=.4)
def coast_one(t):
    """Down from over the hill, the sea behind the car, round to its nose, up over its roof and away."""
    a = Orbit(t, [(540, 10, 124, 25, 0, 0, 30, 62, 0), (640, 10, 58, 11.5, 0, .2, 22, 66, 0), (680, 4, 38, 7.4, 0, .35, 17, 67, 0), (715, 1, 22, 4.2, 0, .5, 12, 68, 0), (757, 16, 12, 2.4, 0, .55, 6, 70, 1), (787, 64, 9.4, 1.95, 0, .6, 3, 70, 3), (835, 118, 9.5, 1.7, 0, .6, 1, 70, 2), (880, 154, 7.6, 1.2, 0, .6, .2, 66, 0), (950, 188, 6.0, .8, 0, .6, 0, 64, -1),
                  (1000, 224, 6.4, 1.6, 0, .5, 0, 66, -4), (1050, 276, 7.6, 2.6, 0, .6, 2, 70, -5), (1110, 330, 10, 3.4, 0, .9, 9, 72, -3), (1180, 356, 19, 7.5, 0, 1.2, 22, 72, 0)])
    return film(t, 600, 560, [(a, None)], shake=.4)
class Log:
    """A camera a first run wrote down (VIBE_FILM_EYE)."""
    hold = 0.0
    def __init__(self, path, far=40.0): self.a = np.array([[float(v) for v in l.split()[1:]] for l in open(path) if l.startswith('v ') and len(l.split()) == 14]); self.far = far
    def __call__(self, f):
        c = lambda k: np.interp(f, self.a[:, 0], self.a[:, k]); e = np.stack([c(1), c(2), c(3)], 1); return e, e + unit(np.stack([c(4), c(5), c(6)], 1)) * self.far, c(10), np.zeros(len(f))
def rocket(t):
    """Low towards the pad as it lights, up with it, and beside it over the evening land."""
    f = 640
    pad = World([(f, 1372, 108, 996, 1500, 86, 830, 70, 0), (f + 90, 1398, 60, 960, 1500, 88, 830, 74, 0), (f + 170, 1412, 53, 944, 1500, 100, 830, 78, 0), (f + 235, 1420, 54, 934, 1500, 138, 830, 84, 0), (f + 290, 1426, 62, 926, 1500, 196, 830, 86, 0)])
    return film(t, f, 480, [(pad, None), (Log(f'{T}/rocketRide.eye', 90.0), (f + 215, f + 330))], shake=.5)

class Ball:
    """With the ball on the pitch: where it lies is where an operator looks, late; he runs after it by his own way. keys: (frame, degrees: 0 the camera south of it, 90 east, metres off, metres up, look up, lens)."""
    hold = 1.0
    def __init__(self, track, keys, run=36.0, look=20.0): self.t, self.k, self.run, self.see = track, keys, run, look
    def __call__(self, f):
        i = np.clip(f - self.t.first, 0, len(self.t.f) - 1); late = lambda s: gaussian_filter1d(self.t.raw, s, axis=0)[i]; v = curve(self.k, f, 22); a = np.radians(v[:, 0]); p, q = late(self.run), late(self.see); g = np.min(self.t.raw[i, 1])
        eye = np.stack([p[:, 0] + np.sin(a) * v[:, 1], g + v[:, 2], p[:, 2] + np.cos(a) * v[:, 1]], 1); at = q.copy(); at[:, 1] = g + .5 * (q[:, 1] - g) + v[:, 3]
        return eye, at, v[:, 4], np.zeros(len(f))
def crater(t):
    """Over the rim and down to the pool, low round it with the smoke standing over us, and out into the evening."""
    f = 860; k = [(0, -3040, 1030, 2640, -3113, 958, 2944, 72), (70, -3028, 1013, 2768, -3113, 935, 2944, 74), (135, -2998, 963, 2866, -3113, 924, 2944, 76), (200, -2994, 922, 2950, -3113, 922, 2946, 76), (262, -3020, 911, 3014, -3113, 934, 2952, 78),
        (318, -3062, 932, 3058, -3124, 968, 2950, 80), (372, -3104, 984, 3104, -3190, 992, 2950, 80), (440, -3150, 1050, 3170, -3400, 1040, 2990, 78)]
    return film(t, f, 440, [(World([(f + a[0], *a[1:], 0) for a in k]), None)], shake=.4, lean=.25)
def bar(t):
    """In from the sea, over the rail, between the dancers to the lights, and round to the bar."""
    f = 760; k = [(0, 35, 5.0, 49, 9, 1.8, 31, 66), (90, 23.5, 2.75, 37.5, 8, 1.75, 32, 68), (150, 17.2, 1.95, 33.0, 6.6, 1.7, 32.8, 72), (205, 14.0, 1.62, 32.05, 6.4, 1.65, 32.4, 76), (262, 12.72, 1.55, 31.05, 7.5, 1.6, 28.5, 78), (312, 12.05, 1.6, 29.7, 9.2, 1.75, 22, 76), (365, 11.8, 1.95, 27.0, 8.0, 2.6, 16, 72), (420, 12.6, 3.4, 24.0, 6.0, 3.4, 8, 70)]
    return film(t, f, 420, [(World([(f + a[0], 2018 + a[1], 23 + a[2], 2667 + a[3], 2018 + a[4], 23 + a[5], 2667 + a[6], a[7], 0) for a in k]), None)], shake=.5, lean=.3)

# (the cargo ship's way over the sea, by the world's clock: second, east, south)
SHIP = np.array([(460, 2651, 4607), (480, 2758, 4669), (500, 2876, 4737), (520, 2993, 4805), (540, 3120, 4850), (560, 3246, 4807), (580, 3315, 4693)], float)
def ship(t):
    """Once round the great ship at sea: over her stern, down along her side to the water, before her bow and away."""
    F, n, c0 = 900, 8 * 60, 469.0
    if os.path.exists(f'{T}/take.json'): c0 = next((CLOCK + q['scene'] / FPS for q in json.load(open(f'{T}/take.json'))['seq'] if q['clip'] == 'ship'), c0)      # (planned twice: where she is goes by when the film comes to her)
    K = [(0, 205, 210, 78, 0, 32, 60), (1.6, 162, 118, 48, -14, 33, 62), (3.4, 112, 80, 29, -4, 31, 66), (5.0, 62, 76, 25, 18, 30, 68), (6.6, 18, 108, 30, 14, 31, 64), (8.0, -22, 165, 50, 0, 30, 62)]      # second, round her (0 off her bow, 90 off her right side), off, up, look: along her, up, lens
    f = np.arange(F, F + n); s = (f - F) / FPS; v = CubicSpline([k[0] for k in K], np.array([k[1:] for k in K], float), bc_type='natural')(s); w = CubicSpline(SHIP[:, 0], SHIP[:, 1:]); p, h = w(c0 + s), w(c0 + s, 1); h = h / np.linalg.norm(h, axis=1)[:, None]
    r = np.column_stack([-h[:, 1], h[:, 0]]); a = np.radians(v[:, 0:1]); q = p + (h * np.cos(a) + r * np.sin(a)) * v[:, 1:2]; l = p + h * v[:, 3:4]
    return f, np.column_stack([q[:, 0], v[:, 2], q[:, 1]]), np.column_stack([l[:, 0], v[:, 4], l[:, 1]]), v[:, 5], np.zeros(n), np.zeros(n)

NEO = np.array([-22700.0, 49.6, -2257.0])
NEO_FIRST, NEO_LONG = 900, 24.0      # (the picture of its run it begins on, and how long it is, seconds)
def neo_city(t):
    """Round all of the city as the sun goes down; in from the south past the tower with the ring, over the train's station and through the building like a picture's frame, down to
    the streets, through the passage, past the dragon, up between the towers and over the lantern quarter as the sun comes up."""
    f = NEO_FIRST
    K = [(0, 742, 212, -905, 60, 70, -240, 66), (1.02, 868, 206, -480, 50, 66, -170, 68), (2.09, 850, 192, 60, 40, 62, -60, 69), (3.12, 640, 168, 560, 20, 60, 60, 70),
         (4.05, 330, 124, 800, 0, 60, 200, 72), (4.95, 120, 84, 735, -4, 52, 330, 74), (5.8, 50, 55, 606, 4, 36, 380, 76), (6.2, 38, 43, 552, 5, 33, 355, 78), (6.55, 30, 31, 498, 6, 30, 330, 80),
         (7.15, 14, 19.5, 428, 10, 22, 300, 84), (7.75, 13, 15.5, 374, 26, 13, 270, 82), (8.35, 25, 11.8, 322, 18, 12, 246, 80), (9, 36.5, 10, 277, -16, 11.5, 234, 78),
         (9.7, 33, 6.4, 250, 0, 8, 215, 80), (10.2, 23.5, 4.9, 236, 6, 5.4, 206, 82), (10.98, 11.2, 4, 226, -2, 4.7, 194, 82), (11.86, 3.6, 3.6, 208, -13, 4.7, 176, 82),
         (12.74, -9.4, 3.5, 188, -15.5, 4.8, 158, 82), (13.53, -17, 3.5, 170, -9, 5, 143, 82), (13.91, -15, 3.5, 161.5, -5, 5.1, 134, 82), (14.21, -11.2, 3.45, 154, 0, 5.2, 128, 82),
         (14.49, -8.6, 3.4, 147, 4, 5.2, 122, 82), (15.29, 1, 3.2, 128, 2, 7, 92, 80), (15.8, -1.6, 3.2, 116, 1, 10, 50, 78), (16.3, -2.6, 4.9, 98, 8, 17, 0, 76),
         (16.85, -7.6, 11, 70, 18, 26, -34, 74), (17.45, -9.5, 17, 24, 28, 33, -52, 72), (18.25, -6, 28, -22, 27, 43, -68, 72), (18.9, -4, 41, -52, 13, 52, -132, 72),
         (19.65, -4, 64, -112, -30, 62, -240, 73), (20.31, 2, 90, -196, -120, 66, -420, 74), (20.93, 10, 108, -312, -200, 58, -560, 74), (21.54, 14, 119, -444, -236, 46, -604, 74),
         (22.16, -8, 131, -588, -250, 50, -602, 74), (22.77, -78, 146, -714, -330, 62, -640, 74), (23.35, -196, 160, -770, -520, 84, -620, 74), (24, -372, 172, -748, -800, 110, -460, 74)]      # (seconds, the eye, what it looks at, lens; 12 - 16 s: slowly through the passage, between its birches)
    return film(None, f, int(NEO_LONG * 60) + 1, [(World([(f + FPS * k[0], *(np.array(k[1:4]) + NEO), *(np.array(k[4:7]) + NEO), k[7], 0) for k in K], soft=14), None)], shake=.4, lean=.2)

# ---- the film of 2026-12-31 (the owner: from space to a satellite and down; low over the car park; round the power station; the walker and his mountain; the airport; "a few quick fly overs"; "camera
# movements a bit more fluent. I like the parabolic movement to the airplane")
SAT = np.array([2400.0, 64000.0, 4700.0])      # (tools/planet/satellite.py)
class Round:
    """Round a point, as near as the logarithm says: keys (seconds, degrees: 0 south of it, 90 east, degrees over its horizon, metres off, look at (east, up, south) of it, lens, roll). A fall of any height is one even move."""
    hold = 0.0
    def __init__(self, first, at, keys): self.a, self.at, self.k = first, np.array(at, float), np.array(keys, float)
    def __call__(self, f):
        s = np.clip((f - self.a) / FPS, self.k[0, 0], self.k[-1, 0]); y = self.k[:, 1:].copy(); y[:, 2] = np.log(y[:, 2]); v = CubicSpline(self.k[:, 0], y, bc_type='clamped')(s); a, e, d = np.radians(v[:, 0]), np.radians(np.clip(v[:, 1], -89.6, 89.6)), np.exp(v[:, 2])
        eye = self.at + np.stack([np.sin(a) * np.cos(e), np.sin(e), np.cos(a) * np.cos(e)], 1) * d[:, None]; return eye, self.at + v[:, 3:6], v[:, 6], v[:, 7]
def space(t):
    """From nine thousand kilometres up down upon a satellite over our coast, round it past its dish and its wing, the edge of the world behind it, and head first on down."""
    f = 600
    near_ = Round(f, SAT, [(0, 150, 88, 9e6, 0, 0, 0, 52, 0), (1.5, 122, 86, 7e5, 0, 0, 0, 56, 0), (3.0, 96, 76, 3200, 0, 0, 0, 60, 0), (4.3, 76, 48, 125, 0, 0, 0, 62, 0), (5.4, 60, 25, 56, 0, .5, 0, 62, 0), (6.8, 36, 15, 42, 0, 1, 0, 62, 2), (8.2, 6, 11, 34, 0, 1, 2, 64, 4), (9.6, -26, 7, 29, 0, 0, 2, 68, 4), (10.8, -52, 1, 27, 0, -3, 0, 72, 2)])
    e = near_(np.array([f + int(9.4 * FPS)]))[0][0]; s = lambda u: f + int(u * FPS)
    down = World([(s(8.6), *(SAT + [-6, 5, 34]), *(SAT + [0, -2, 0]), 70, 0), (s(9.6), *(SAT + [-13, 2, 29]), *(SAT + [-5, -12, 12]), 72, 0), (s(10.6), *(SAT + [-22, -9, 22]), *(SAT + [-26, -42, 2]), 76, 0), (s(11.4), *(SAT + [-34, -46, 12]), *(SAT + [-52, -92, -8]), 80, 0)])
    return film(None, f, int(11.0 * FPS), [(near_, None), (down, (s(8.9), s(10.5)))], shake=0)
def car_park(t):
    """Over the plaza's trees down to the lane beside the row of vans, low along their noses, round the last one and over all the others toward the sea."""
    f = 700; k = [(0, 1749, 78, 4030, 1777, 67.0, 4069, 64), (.9, 1762.5, 72.4, 4045.5, 1777.8, 67.0, 4075, 68), (1.7, 1770.4, 69.1, 4057.5, 1777.6, 67.4, 4081, 74), (2.5, 1772.6, 68.15, 4071, 1778.4, 67.45, 4089, 78), (3.3, 1772.9, 68.1, 4085.5, 1779.5, 67.5, 4099, 78), (4.0, 1775.0, 68.7, 4098, 1787, 67.3, 4103, 77),
         (4.7, 1783.6, 70.0, 4105.6, 1804, 66.8, 4095, 76), (5.5, 1800.5, 71.2, 4104, 1826, 66.6, 4078, 75), (6.3, 1821, 72.8, 4090, 1848, 66.6, 4052, 74), (7.1, 1841, 76.5, 4066, 1872, 64, 4014, 74), (7.7, 1857, 82, 4042, 1902, 58, 3966, 74)]
    return film(None, f, int(7.6 * FPS), [(World([(f + FPS * a[0], *a[1:], 0) for a in k], soft=14), None)], shake=.35, lean=.5)
def power_round(t):
    """In over the sea, up round the cooling towers, between the two of them under their steam and away toward the mountain."""
    f = 700; k = [(0, 2030, 38, -3500, 1735, 92, -3960, 62), (1.4, 1955, 46, -3760, 1742, 100, -3978, 66), (2.7, 1882, 74, -3965, 1746, 112, -3985, 72), (3.9, 1812, 108, -4075, 1716, 122, -3996, 76), (5.0, 1722, 134, -4058, 1702, 134, -3950, 80), (5.9, 1701, 148, -3962, 1684, 144, -3820, 82), (6.8, 1674, 172, -3850, 1560, 160, -3660, 80), (7.8, 1596, 214, -3736, 1300, 190, -3400, 76)]
    return film(None, f, int(7.8 * FPS), [(World([(f + FPS * a[0], *a[1:], 0) for a in k], soft=16), None)], shake=.4, lean=.45)
SEA = 20.9      # (the sea's height)
LETS_GO = 1300      # (the picture of its run at which the camera stops following the speedboat; the megalodon: one_take_cut.py)
class Sink:
    """The camera lets the boat go: what way it has on runs out, the boat gets away from it, and it goes down through the wake, slowly, on the way it had; there it looks after the boat's
    hull and then to what comes up out of the dark ahead."""
    hold = 0.0
    def __init__(self, track, rig, start, deep, turn): self.t, self.rig, self.g, self.deep, self.turn = track, rig, start, deep, turn
    def __call__(self, f):
        e, l, v, r = self.rig(f); g = self.g; p, _, _, h = self.t.at(f, pos=16, turn=60); h = unit(h * [1, 0, 1]); i = g - f[0]; go = np.gradient(gaussian_filter1d(e, 8, axis=0), axis=0); go[i:] = np.gradient(p, axis=0)[i:] * .5 + go[i] * .5
        w = smooth((f - g) / 170)[:, None]; way = go * (1 - w) + h * (1.5 / FPS) * w; q = e.copy(); q[i:] = e[i] + np.r_[np.zeros((1, 3)), np.cumsum(way[i:-1], axis=0)]
        q[:, 1] = curve(self.deep, f, 16)[:, 0] + SEA; k = curve(self.turn, f, 22); yaw = np.arctan2(h[:, 0], -h[:, 2]) + np.radians(k[:, 0]); y = np.radians(k[:, 1])
        d = np.stack([np.sin(yaw) * np.cos(y), np.sin(y), -np.cos(yaw) * np.cos(y)], 1); m = k[:, 3:4]; d = unit(unit(p + [0, 1.0, 0] - q) * m + d * (1 - m)); return q, q + d * 12, k[:, 2], np.zeros(len(f))
def boat(t):
    """Up to the speedboat at full speed, low along its side, before its bow, round past its other side and in behind it; there the camera stops following, sinks under water - and is not
    alone. (The owner: "Maybe do shot with speedboat last and then at some point camera stops following boat and goes under water. Then big megalodon comes.")"""
    f = 1000; g = LETS_GO; n = 800; a = Orbit(t, [(f, 34, 27, 7.2, 0, .9, 2, 62, 0), (f + 60, 58, 13, 3.0, 0, 1.0, 2, 62, 0), (f + 115, 96, 7.4, 1.4, 0, 1.0, 1.2, 62, 0), (f + 165, 142, 7.6, 1.15, 0, 1.05, .5, 62, 0), (f + 210, 192, 8.2, 1.3, 0, 1.05, .2, 62, 0), (f + 255, 250, 7.8, 1.5, 0, 1.0, .6, 64, 0),
        (f + 300, 312, 8.2, 1.5, 0, 1.0, 1.4, 66, 0), (f + 340, 346, 8.8, 1.5, 0, 1.0, 2, 68, 0), (f + 390, 356, 9.4, 1.5, 0, 1.0, 2, 70, 0)], turn=40, level=1.0)
    s = Sink(t, a, g + 20, [(g, .35), (g + 60, .8), (g + 110, .5), (g + 145, 0), (g + 185, -1.1), (g + 250, -3.3), (g + 340, -5.6), (g + 392, -6.2), (g + 422, -7.5), (g + 450, -8.6)],      # (when, how high over the sea)
             [(g + 60, 0, -2, 70, 1), (g + 130, 0, -1, 74, 1), (g + 200, 0, 4, 78, .8), (g + 270, 3, -3, 80, .25), (g + 330, 7, -9, 80, 0), (g + 385, 6, -11, 79, 0), (g + 425, 4, -20, 76, 0), (g + 460, 4, -24, 76, 0)])      # (when, right of his way, up, lens, how much it looks after the boat)
    return film(t, f, n, [(a, None), (s, (g + 20, g + 70))], shake=.5, lean=.1)
def hike(t):
    """Up to the walker from behind, his mountain before him, round to his face; and from there straight up, slowly and then not, till he is small in the wide land, and on over him down
    the valley: forwards all the way, and round to the left to where the flight goes next."""
    t.fwd = unit(np.gradient(gaussian_filter1d(t.raw * [1, 0, 1], 24, axis=0), axis=0) + [0, 0, 1e-9])      # (a walker's heading is where he goes; his place is his middle, 1.1 m over his feet)
    f = 800; a = Orbit(t, [(f, 14, 15, 3.2, 0, .5, 2, 62, 0), (f + 60, 40, 5.8, 1.0, 0, .35, .6, 60, 0), (f + 125, 84, 3.2, .5, 0, .42, .2, 56, 0), (f + 195, 126, 2.7, .5, 0, .46, 0, 54, 0), (f + 265, 160, 2.6, .5, 0, .46, 0, 56, 0), (f + 330, 178, 2.7, .55, 0, .46, 0, 60, 0), (f + 400, 180, 3.0, 1.1, 0, .3, 0, 68, 0), (f + 440, 180, 3.2, 2.4, 0, .2, 0, 74, 0)], turn=40)
    n = 640; F = np.arange(f, f + n); p, r, u, h = t.at(np.array([f + 410]), turn=60); m = -unit(h[0] * [1, 0, 1]); R = np.array([-m[2], 0, m[0]]); q = t.at(F, pos=8)[0]
    K = np.array([(370, -2.8, 0, .7, -4, 0), (420, -3.1, 0, 1.7, -14, 0), (465, -3.4, 0, 5.4, -28, 0), (505, -2.0, 0, 13.5, -31, -2), (545, 8, -1, 30, -21, -7), (590, 46, -8, 56, -13, -18), (640, 146, -46, 92, -9, -34)], float); k = CubicSpline(K[:, 0], K[:, 1:], bc_type='natural')(np.clip(F - f, 370, 640))
    class Over:
        hold = .5
        def __call__(self, g):
            e = q + m * k[:, :1] + R * k[:, 1:2] + [0, 1.0, 0] * k[:, 2:3]; w, y = np.radians(k[:, 4:5]), np.radians(k[:, 3:4]); return e, e + ((m * np.cos(w) + R * np.sin(w)) * np.cos(y) + [0, 1.0, 0] * np.sin(y)) * 20, np.interp(F - f, [380, 480, 640], [66, 80, 76]), np.zeros(n)
    s = film(t, f, n, [(a, None), (Over(), (f + 365, f + 430))], shake=.35, lean=.3); g = ground(s[1][::8][:, [0, 2]]); low = np.interp(np.arange(n), np.arange(n)[::8], np.maximum(g + .7 - s[1][::8, 1], 0)); up = gaussian_filter1d(maximum_filter1d(low, 21), 9)[:, None] * [0, 1.0, 0]; print(f'  hike: lifted {up.max():.1f} m over the slope'); s[1][:] += up; s[2][:] += up * .6; return s
def neo_air(t):
    """Neo City's airport: past the hall's white shells and its tower and down onto the runway, beside the aircraft as it takes its weight on its wings, and it goes and we stay."""
    v = t.speed; O = int(t.f[np.argmax(t.raw[:, 1] > t.raw[0, 1] + 1.2)]); print(f'  airport: it is off the ground at {O}, {v[O - t.first]:.0f} m/s'); a = O - 262; x, y, z = t.at(np.array([O - 60]))[0][0]; s = np.sign(t.raw[O - t.first, 2] - t.raw[O - 60 - t.first, 2])      # (which way it goes)
    N = np.array([-23940.0, 59.54, 400.0]); W = World([(a, *(N + [306, 128, -440]), *(N + [250, 30, -40]), 68, 0), (a + 62, *(N + [318, 92, -160]), *(N + [226, 16, 90]), 68, 0), (a + 122, *(N + [286, 48, 96]), *(N + [150, 8, 190]), 70, 0), (a + 172, *(N + [186, 20, 238]), *(N + [40, 5, 170]), 72, 0), (a + 222, *(N + [60, 5, 236]), *(N + [10, 4, 110]), 72, 0)])      # (the tower stands at 214, -164, the hall from 144 to 256)
    r = Orbit(t, [(a, 74, 60, 14, 0, 1.6, 0, 62, 0), (O - 90, 66, 34, 3.4, 0, 1.6, 2, 62, 0), (O - 35, 52, 24, 1.6, 0, 2.0, 3, 66, 0), (O + 25, 38, 25, .9, 0, 2.6, 3, 70, 0), (O + 90, 24, 40, -1.5, 0, 2.0, 2, 66, 0), (O + 160, 16, 70, -6, 0, 0, 0, 60, 0)], turn=20)
    return film(t, a, 262 + 120, [(W, None), (r, (a + 92, a + 232))], shake=.5, lean=.25)
def over_harbour(t):
    f = 700; k = [(0, 2062, 78, 4170, 2190, 30, 4440, 70), (.9, 2092, 54, 4345, 2212, 28, 4470, 72), (1.7, 2166, 44, 4486, 2262, 26, 4478, 76), (2.5, 2290, 50, 4552, 2420, 34, 4470, 76), (3.2, 2420, 64, 4520, 2620, 48, 4260, 74)]
    return film(None, f, int(3.0 * FPS), [(World([(f + FPS * a[0], *a[1:], 0) for a in k], soft=14), None)], shake=.4, lean=.5)
def over_island(t):
    f = 700; k = [(0, 3452, 26, 1130, 3494, 44, 850, 68), (.8, 3520, 44, 990, 3500, 52, 826, 70), (1.6, 3560, 74, 836, 3488, 58, 800, 74), (2.4, 3500, 92, 706, 3400, 72, 720, 76), (3.2, 3376, 104, 664, 3180, 80, 640, 76)]
    return film(None, f, int(3.0 * FPS), [(World([(f + FPS * a[0], *a[1:], 0) for a in k], soft=14), None)], shake=.4, lean=.5)
def over_castle(t):
    f = 700; k = [(0, 160, 110, -76, 0, 36, 0, 68), (.9, 78, 79, -66, -14, 34, 6, 70), (1.8, 4, 54, -40, -22, 32, 26, 76), (2.6, -44, 52, 10, 10, 30, 60, 76), (3.4, -34, 62, 74, 90, 34, 170, 74)]
    return film(None, f, int(3.2 * FPS), [(World([(f + FPS * a[0], *a[1:], 0) for a in k], soft=14), None)], shake=.4, lean=.5)

MOVES = {'space': space, 'boat': boat, 'carPark': car_park, 'powerRound': power_round, 'hike': hike, 'neoAir': neo_air, 'overHarbour': over_harbour, 'overIsland': over_island, 'overCastle': over_castle, 'ship': ship, 'neoCity': neo_city, 'crater': crater, 'barEve': bar, 'apartment': apartment, 'sports': sports, 'harbour': harbour, 'bowling': bowling, 'boarding': boarding, 'coastOne': coast_one, 'rocket': rocket, 'riverRace': river_race, 'cliffsRaven': cliffs_raven, 'tunThrough': tunnel_through, 'jetLake': jet_lake, 'dirtRace': dirt_race}

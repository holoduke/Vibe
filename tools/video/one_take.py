# THE FILM AS ONE TAKE (2026-12-29, the owner: "do the entire promo as one shot, with the camera quickly moving to new locations in a super cool film
# style way. When the time of day needs to change we do that also sped up. Up and then down"). docs/systems/build-and-release.md "The trailer".
#   python tools/video/one_take.py scout                     the first runs: where cars and the game's own cameras go (SHOTS=build/trshot/video/take/scout.shots, small)
#   python tools/video/one_take.py plan  [<first> <last> | <a>,<b>,..]    the camera's whole way: build/trshot/video/take/<run>.path, take.shots, take.json
#   python tools/video/one_take.py runs                      what has to be filmed, in order (names for tools/video/capture.sh, SHOTS=.../take.shots)
#   python tools/video/one_take.py film <out.mp4> [<first> <last>] [<WxH>]   lays the clips over each other to one
# A SCENE (tools/video/one_take_cut.py) is a run of the game with something going on: its camera is one of moves.py's, or what a first run wrote
# down (VIBE_FILM_EYE). A FLIGHT goes from the last picture of a scene to the first of the next: out, up, over the land and down (the way of van Wijk
# and Nuij, "smooth and efficient zooming and panning": as fast as the eye can follow, all the way), the sun running ahead meanwhile. Its first
# and last half second belong to the scenes' own runs, so what goes on there goes on; between them it is a run of its own whose pictures are made of PARTS
# (engine/film_path.h). All runs have one clock: the clouds and the waves of the one are those of the other where they meet.
import json, math, os, re, subprocess, sys
import numpy as np
from scipy.ndimage import gaussian_filter1d, maximum_filter1d
from scipy.linalg import solveh_banded
sys.argv, ARGS = sys.argv[:1] + ['', '-', ''], sys.argv[1:]
exec(open('tools/video/moves.py', encoding='utf8').read().split("if __name__ == '__main__':")[0])

T = os.environ.get('TAKE', 'build/trshot/video/take')
PARTS, OVER, CLOCK, BEAT = int(os.environ.get('PARTS', 8)), 8, 440.0, 30      # parts of a flight's picture; pictures two runs are laid over each other; the score's beat, in pictures; the film's first second on the world's clock
ease = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1))
ang = lambda a: (a + math.pi) % (2 * math.pi) - math.pi
def way(yaw, pitch): return np.stack([np.sin(yaw) * np.cos(pitch), np.sin(pitch), -np.cos(yaw) * np.cos(pitch)], -1)

TILT = .55      # (the horizon: the scenes' cameras lean 14 degrees into their bends, one after the other to the left and to the right; so much of that)
class Core:
    """A scene's own pictures: where the camera is in each (a row a picture), which picture of its run is the first."""
    def __init__(self, s):
        self.s = s; self.name = s['name']; self.track = t = Track(f"{T}/{s['name']}.trk") if s.get('drive') else None      # (who is filmed, where he went)
        if 'move' in s:
            f, eye, look, fov, roll, hold = MOVES[s['move']](t); d = look - eye; far = np.linalg.norm(d, axis=1)
            self.car = t.at(f, pos=.01)[0] if t else np.zeros((len(f), 3)); fwd = unit(d)
        else:
            a = np.array([[float(v) for v in l.split()[1:]] for l in open(f"{T}/{s['name']}.eye") if l.startswith('v ') and len(l.split()) == 14])
            f = a[:, 0].astype(int); eye, fwd, up, fov = a[:, 1:4], a[:, 4:7], a[:, 7:10], a[:, 10]; far = np.full(len(f), 15.0); hold = np.zeros(len(f)); self.car = np.zeros((len(f), 3))
            if t: self.car = t.at(f, pos=.01)[0]; hold = np.ones(len(f))      # (held to what it is written down with: a boat goes otherwise over other waves)
            r = unit(np.cross(fwd, [0, 1.0, 0])); u = np.cross(r, fwd); roll = np.degrees(np.arctan2(-(up * r).sum(1), (up * u).sum(1)))
        if s.get('nudge'): k, wide, m = s['nudge']; eye = eye + fwd * (m * np.cos(np.clip((f - k) / wide, -1, 1) * math.pi / 2) ** 2)[:, None]
        a, b = s['cut'] or (f[0], f[-1] + 1); b -= s.get('trim', 0); i = slice(int(a - f[0]), int(b - f[0]))      # (its run's pictures a .. b)
        self.f, self.eye, self.fwd, self.fov, self.roll, self.hold, self.car = f[i], eye[i], fwd[i], fov[i], roll[i] * TILT, hold[i], self.car[i]
        self.far = far[i] if 'far' not in s else np.full(len(self.f), float(s['far']))
        h = s['hour']; self.hour = np.full(len(self.f), float(h)) if np.ndim(h) == 0 else np.interp(np.linspace(0, 1, len(self.f)), *np.array(h, float).T)      # (one, or [(how far along, hour) ..])
        assert len(self.f) == b - a, f"{self.name}: {len(self.f)} pictures of {b - a}"
        # TIME THAT RUNS FASTER for a while: ramp [(picture of its run, how many of them go into one of the film's) ..]
        self.parts = [1] * len(self.f)
        if s.get('ramp'):
            k = np.array(s['ramp'], float); self.parts = []; i = 0
            while i < len(self.f): m = min(max(1, int(round(float(np.interp(self.f[i], k[:, 0], k[:, 1]))))), len(self.f) - i); self.parts.append(m); i += m
        self.pics = len(self.parts); self.pic = np.concatenate([q + (np.arange(m) + .5) / m - .5 for q, m in enumerate(self.parts)])      # (which picture of the film each of its run's is in)
        # A STRETCH LEFT OUT, seen by nobody (a long tunnel, the car before the lens, all as it was): jump (from this picture of its run, to that one), laid over each other there - by ten pictures, or as many as a third number says
        self.jump = None
        if s.get('jump'): a, b = (int(v - self.f[0]) for v in s['jump'][:2]); n = len(self.f) - (b - a); self.jump, self.pics, self.parts = (a, b), n, [1] * n; self.pic = np.r_[np.arange(a), np.full(b - a, a), np.arange(a, n)].astype(float)
    def end(self, last):
        """How it is at that end, and how it changes there (a second)."""
        i, g = (-1, slice(-9, None)) if last else (0, slice(0, 9)); far = self.s.get('far_out' if last else 'far_in', self.far[i])
        F = self.eye + self.fwd * np.where(np.arange(len(self.far))[:, None] >= 0, far, 0); yaw = np.unwrap(np.arctan2(self.fwd[:, 0], -self.fwd[:, 2])); pit = np.arcsin(np.clip(self.fwd[:, 1], -1, 1))
        rate = lambda v: np.polyfit(self.pic[g] / FPS, v[g], 1)[0]      # (a second of the film's)
        return dict(F=F[i], w=float(far), yaw=float(yaw[i]), pitch=float(pit[i]), fov=float(self.fov[i]), roll=float(self.roll[i]), hour=float(self.hour[i]),
                    vF=np.array([rate(F[:, k]) for k in range(3)]), eye=self.eye[i], vE=np.array([rate(self.eye[:, k]) for k in range(3)]), vyaw=rate(yaw), vpitch=rate(pit), vfov=rate(self.fov), vroll=rate(self.roll))

def arc(w0, w1, D, W):
    """Out from w0 to about W, over D, in to w1: u and w along it, and how long it is."""
    def at(rho):
        b0 = (w1 * w1 - w0 * w0 + rho ** 4 * D * D) / (2 * w0 * rho * rho * D); b1 = (w1 * w1 - w0 * w0 - rho ** 4 * D * D) / (2 * w1 * rho * rho * D)
        r0, r1 = -math.asinh(b0), -math.asinh(b1); return r0, r1, (r1 - r0) / rho, w0 * math.cosh(r0)
    lo, hi = max(1e-3, (abs(w0 * w0 - w1 * w1) / (D * D)) ** .25 * 1.001), 4.0      # (below that it does not go out at all, it only comes nearer)
    hi = max(hi, lo * 1.01)
    for _ in range(80): m = math.sqrt(lo * hi); lo, hi = (lo, m) if at(m)[3] > W else (m, hi)
    rho = math.sqrt(lo * hi); r0, r1, S, _ = at(rho)
    return S, lambda s: w0 / rho ** 2 * (math.cosh(r0) * np.tanh(rho * s + r0) - math.sinh(r0)), lambda s: w0 * math.cosh(r0) / np.cosh(rho * s + r0)

def ground(p):
    """The land, the water and the roads under those points."""
    q = f'{T}/ground_{os.getpid()}.pts'; open(q, 'w', newline='\n').write('\n'.join(f'{x:.2f} {z:.2f}' for x, z in p) + '\n')
    r = subprocess.run([os.path.abspath(os.environ.get('ROADBAKE', 'build_snowedge/vibe_roadbake.exe')), '--baked', '--rivers', '--at', q], capture_output=True, text=True); os.remove(q)
    v = [[float(x) for x in l.split()[:5]] for l in r.stdout.splitlines() if len(l.split()) >= 5 and l.lstrip()[0] in '-0123456789']
    assert len(v) == len(p), (len(v), len(p), r.stderr[-300:]); return np.maximum(np.array(v)[:, 3:5].max(1), 20.0)      # (as the roads and the rivers made it: their cuttings are open)

def sun(h0, h1, x):
    """From the one hour to the other: slowly while there is something to see of it, at dusk and at dawn, and the black of the night in no time."""
    if h1 - h0 < .05: return h0 + (h1 - h0) * x
    h = np.linspace(h0, h1, 2001); d = h % 24; near = lambda c, w: np.exp(-((d - c) / w) ** 2)
    c = np.cumsum(np.where((d > 20.3) | (d < 3.9), .13, 1.0) + 2.2 * near(18.9, 1.0) + 2.2 * near(6.3, 1.0)); return np.interp(x, (c - c[0]) / (c[-1] - c[0]), h)

def fall(A, B, o):
    """Down out of space (o['fall']): out, over and in, as the eye follows best (van Wijk and Nuij). Its camera backs away from what it leaves: for nothing else since 2026-12-31."""
    n = int(round(o['s'] * FPS)); D = float(np.linalg.norm((B['F'] - A['F'])[[0, 2]])); W = o.get('w', min(max(.32 * D, 60.0), 2600.0)); W = max(W, 1.05 * max(A['w'], B['w']))
    S, U, Z = arc(A['w'], B['w'], max(D, 1.0), W); soft = o.get('soft', .27); one = np.linspace(0, 1, 241)
    # (WHERE IT LOOKS IS NOT WHERE IT HANGS: `down` is how steep it hangs over where it goes, `look` how it looks - over the land, the horizon in the picture,
    #  or up at the sky and down again: degrees, or [(how far along, degrees) ..]. The owner: "not always pointed downwards")
    pa, pb = math.degrees(A['pitch']), math.degrees(B['pitch']); k = o.get('look', -8); k = [(.36, k), (.6, k)] if np.ndim(k) == 0 else k
    gaze = PchipInterpolator(*np.array([(0, pa)] + list(k) + [(1, pb)], float).T)(one)
    gaze = gaussian_filter1d(gaze, 11, mode='nearest'); gaze += (pa - gaze[0]) * (1 - ease(one / .2)) + (pb - gaze[-1]) * ease((one - .8) / .2)
    sway = o.get('sway', 0.0)      # (a bend to its right, that far of the way: out in the first half, back in the second; it looks into it and leans, as a bird)
    head = o.get('yaw'); head = math.atan2(B['F'][0] - A['F'][0], -(B['F'][2] - A['F'][2])) if head is None else math.radians(head)
    turn0, turn1 = ang(head - A['yaw']) + 2 * math.pi * o.get('spin_out', 0), ang(B['yaw'] - head) + 2 * math.pi * o.get('spin_in', 0); down = math.radians(o.get('down', -34))
    def path(t):
        t = np.asarray(t, float); x = np.clip(t / n, 0, 1); sec = t / FPS; back = (n - t) / FPS
        # (as a car: away with all it has, over at an even speed, on the brakes)
        g = np.linspace(0, 1, 4001); v = ease(g / soft) * ease((1 - g) / soft); q = np.cumsum(v); q = (q - q[0]) / (q[-1] - q[0]); s = np.interp(x, g, q) * S
        tau = o.get('tau', .22); d0, d1 = tau * (1 - np.exp(-sec / tau)) * (1 - ease(x / .7)), -tau * (1 - np.exp(-back / tau)) * (1 - ease((1 - x) / .7))
        rest = lambda k: (d0[:, None] * A[k] + d1[:, None] * B[k]) if np.ndim(A[k]) else d0 * A[k] + d1 * B[k]
        u = np.clip(U(s) / max(D, 1.0), 0, 1); F = A['F'] + (B['F'] - A['F']) * u[:, None] + rest('vF'); w = Z(s) + o.get('out', 0) * np.sin(math.pi * x) ** 2      # (`out`: farther out than so short a way asks for)
        h0, h1 = ease(x / o.get('turn_out', .66)), ease((x - 1 + o.get('turn_in', .66)) / o.get('turn_in', .66)); yaw = A['yaw'] + turn0 * h0 + turn1 * h1 + rest('vyaw')
        p0, p1 = ease(x / o.get('tip_out', .34)), ease((x - 1 + o.get('tip_in', .42)) / o.get('tip_in', .42)); pitch = A['pitch'] + (down - A['pitch']) * p0 + (B['pitch'] - down) * p1 + rest('vpitch')
        wide = o.get('fov', 78); fov = A['fov'] + (wide - A['fov']) * ease(x / .3) + (B['fov'] - wide) * ease((x - .7) / .3) + rest('vfov')
        lean = o.get('roll', 0) * np.sin(math.pi * x) ** 2; roll = A['roll'] * (1 - ease(x / .35)) + B['roll'] * ease((x - .65) / .35) + rest('vroll') + lean
        eye = F - way(yaw, pitch) * w[:, None]; go = B['F'] - A['F']; b = o.get('side_at', .4); aside = o.get('side', 0) * ease(x / b) * ease((1 - x) / (1 - b))      # (round what stands in the way, to its right)
        eye[:, [0, 2]] += aside[:, None] * np.array([-go[2], go[0]]) / max(D, 1.0); eye[:, 1] += o.get('up', 0) * ease(x / .2) * ease((1 - x) / .6)      # (`up`: straight up first, over the trees it stands between)
        eye[:, [0, 2]] += (sway * np.sin(math.pi * u) ** 2)[:, None] * np.array([-go[2], go[0]]); see = yaw + o.get('into', .8) * np.arctan(sway * math.pi * np.sin(2 * math.pi * u))
        f = way(see, np.radians(np.interp(x, one, gaze)) + rest('vpitch')); roll = roll + np.interp(x, one, leans)
        h = sun(A['hour'], A['hour'] + ((B['hour'] - A['hour']) % 24 if o.get('hours') is None else o['hours']), ease((x - .08) / .8))
        return eye, f, fov, roll, h, w
    # (never into the land: what lies in the way lifts it, a second before and after. How far it has to stay off: the more, the further out it is, and
    #  nothing at either end, where the scene's own camera knows its way. The lift itself comes and goes as slowly as the flight allows)
    deg = lambda a: round(math.degrees(a)); print(f"  {o['name']}: turns {deg(turn0)} to its way ({deg(head) % 360}), {deg(turn1)} out of it")
    leans = np.zeros(241); t = np.linspace(0, n, 241); f = path(t)[1]; turn = np.gradient(gaussian_filter1d(np.unwrap(np.arctan2(f[:, 0], -f[:, 2])), 5)) * 240 / n * FPS      # (radians a second)
    leans = gaussian_filter1d(o.get('lean', 17.0) * np.tanh(turn / 1.4), 7) * ease(np.minimum(one, 1 - one) / .16)
    eye, f, *_, w = path(t); g = ground(eye[:, [0, 2]]); x = t / n; out = w - (A['w'] * (1 - ease((x - .3) / .4)) + B['w'] * ease((x - .3) / .4))
    clear = np.clip(.45 * out, 0, o.get('clear', 30.0)); need = np.where(out > .25 * min(A['w'], B['w']), np.maximum(g + clear - eye[:, 1], 0), 0); lift = np.zeros(241); fade = ease(np.minimum(x, 1 - x) / .24)
    for _ in range(40):
        short = np.maximum(need - lift, 0) * np.minimum(fade * 4, 1)
        if short.max() < 1: break
        lift = lift + gaussian_filter1d(maximum_filter1d(short, 9), 9) * fade
    def whole(tt):
        if o.get('skip'):      # (a little slower to it and from it, over it in no time)
            q = np.linspace(0, .6 * n, 4001); y = path(q)[0][:, 1] + np.interp(q, t, lift); a, b = (float(q[np.argmax(y > h)]) for h in o['skip']); tt = np.asarray(tt, float); m = math.floor((a + b) / 2) + .5; tt = np.where(tt < m, np.interp(tt, [0, a - 14, m], [0, a - 14, a]), np.interp(tt, [m, b + 14, n], [b, b + 14, n]))
        e, f, fov, roll, h, w = path(tt); up = np.interp(tt, t, lift); e = e.copy(); e[:, 1] += up; return e, f, fov, roll, h, w
    speed = np.linalg.norm(np.diff(eye, axis=0), axis=1).max() / (n / 240 / FPS)
    print(f"  {o['name']}: {D:.0f} m in {n / FPS:.1f} s, up to {eye[:, 1].max() - 20:.0f} m over the sea at {speed:.0f} m/s, over land {(eye[:, 1] + lift - g)[12:-12].min():.0f} m or more, lifted {lift.max():.0f} m, at most {np.abs(np.diff(lift)).max() / (n / 240):.2f} a picture, hour {A['hour']:.1f} -> {(A['hour'] + ((B['hour'] - A['hour']) % 24 if o.get('hours') is None else o['hours'])):.1f}")
    return n, whole

QUICK, SLOW = 3.4, 8.0      # (a flight's speed grows by e to this a second at most, and by steps as of 8 m/s: from a place where the camera all but stood still it was 500 times as fast a second later)
def long_enough(A, B, o):
    """How long it has to take for that (seconds), if more than it is given."""
    s = o['s']; sa, sb = (max(float(np.linalg.norm(E['vE'])), SLOW) for E in (A, B)); D = 1.05 * float(np.linalg.norm(B['eye'] - A['eye'])); t = np.linspace(0, 1, 801); up, dn = o.get('up', .5), o.get('dn', .5)
    for _ in range(60):
        lo, hi = 0.0, 14.0; f = lambda top: np.exp(top - (top - math.log(sa)) * (1 - ease(t / up)) - (top - math.log(sb)) * (1 - ease((1 - t) / dn)))
        for _ in range(40): m = (lo + hi) / 2; lo, hi = (m, hi) if f(m).mean() * s < D else (lo, m)
        if np.abs(np.diff(np.log(f(lo)))).max() * 800 / s <= QUICK: break
        s += .1
    return s

def flight(A, B, o):
    """From the end A to the beginning B in o['s'] seconds, ALL ONE WAY (2026-12-31, the owner: "in a lot of cases the camera shortly moves backwards and then suddenly fast forwards to
    the new location. Not nice. Move in one dir action"): the camera goes on as the scene left it, over the land as a ball that is thrown, and comes in as the next one begins; its speed grows
    and falls by the same share every moment, so nothing jumps; and it is the head that turns, from what it leaves to where it goes to what comes. A function of the time in pictures."""
    n = int(round(o['s'] * FPS)); a, b = A['eye'], B['eye']; sa, sb = (float(np.linalg.norm(E['vE'])) for E in (A, B)); to = unit(b - a); D = float(np.linalg.norm((b - a)[[0, 2]])); X = np.linspace(0, 1, 241)
    da, db = (unit(E['vE']) if v > 1 else to for E, v in ((A, sa), (B, sb))); off = lambda d: math.degrees(math.acos(np.clip(d @ to, -1, 1)))
    da, db = (way(*np.radians(o[k])) if k in o else d for k, d in (('leave', da), ('come', db)))      # (told: the way it sets off, comes in: heading and pitch, degrees; where a scene all but stands still)
    def line(ka, kb, high, m):
        P = np.array([a, *[np.array(v, float) for v in o.get('via', [])], b]); c = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; g = np.linspace(0, 1, m)
        W = CubicSpline(c, P, bc_type=((1, da * ka), (1, db * kb)))(g * c[-1]); r0, r1 = o.get('rise', (0, 1)); W[:, 1] += high * np.sin(math.pi * np.clip((g - r0) / (r1 - r0), 0, 1)) ** o.get('steep', 1.5)
        return W, np.r_[0, np.cumsum(np.linalg.norm(np.diff(W, axis=0), axis=1))]
    # HOW LONG IT HOLDS ON to the way it leaves and the way it comes in: as long as makes the calmest curve of it (2027-01-01: where a scene begins the other way round, a flight
    # went hundreds of metres past it and came back; what the eye minds is how fast its way bends or its speed grows, as a share of how fast it goes)
    o = dict(o)
    if 'ka' not in o or 'kb' not in o:
        T_ = n / FPS; t = np.linspace(0, 1, 1201); v0, v1 = max(sa, SLOW), max(sb, SLOW); best = None
        for ka in ([o['ka']] if 'ka' in o else (.1, .2, .35, .55, .8, 1.0, 1.3)):
            for kb in ([o['kb']] if 'kb' in o else (.1, .2, .35, .55, .8, 1.0, 1.3)):
                W, s = line(ka, kb, o.get('high', min(max(.15 * D, 12.0), 1300.0)), 1201); lo, hi = 0.0, 14.0; f = lambda top: np.exp(top - (top - math.log(v0)) * (1 - ease(t / o.get('up', .5))) - (top - math.log(v1)) * (1 - ease((1 - t) / o.get('dn', .5))))
                for _ in range(30): m = (lo + hi) / 2; lo, hi = (m, hi) if f(m).mean() * T_ < s[-1] else (lo, m)
                q = np.r_[0, np.cumsum(f(lo))[:-1]]; q *= s[-1] / q[-1]; e = np.stack([np.interp(np.interp(t, t, q), s, W[:, k]) for k in range(3)], -1); e = gaussian_filter1d(e, 8, axis=0, mode='nearest')
                V = np.gradient(e, axis=0) * 1200 / T_; A_ = np.linalg.norm(np.gradient(V, axis=0), axis=1) * 1200 / T_; w = (A_ / (np.linalg.norm(V, axis=1) + 15))[30:-30]; c = float(np.mean(w ** 4) ** .25 + .25 * w.max() + .4 * abs(math.log(ka)) * .3 + .4 * abs(math.log(kb)) * .3)
                if best is None or c < best[0]: best = (c, ka, kb, w.max())
        o['ka'], o['kb'] = best[1:3]; print(f"    {o['name']}: holds on {best[1]:g}, {best[2]:g}; bends at most {best[3]:.1f} of its speed a second")
    for high in o.get('high', min(max(.15 * D, 12.0), 1300.0)) * np.array([v for v in (1, 1.2, 1.45, 1.75, 2.1, 2.6) if v <= o.get('most', 9)]):      # (a hill in its way: the ball is thrown higher, not lifted over it on the way)
        # the way: through `via` if it has to pass somewhere, leaving and arriving as the scenes go; `ka`, `kb`: how long it holds on to that
        P = np.array([a, *[np.array(v, float) for v in o.get('via', [])], b]); c = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; g = np.linspace(0, 1, 6001)
        W = CubicSpline(c, P, bc_type=((1, da * o.get('ka', 1.0)), (1, db * o.get('kb', 1.0))))(g * c[-1]); r0, r1 = o.get('rise', (0, 1)); u = np.clip((g - r0) / (r1 - r0), 0, 1)
        W[:, 1] += high * np.sin(math.pi * u) ** o.get('steep', 1.5); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(W, axis=0), axis=1))]
        # how fast: from the one's speed up to a top and down to the other's
        t = np.linspace(0, 1, 6001); up, dn = o.get('up', .5), o.get('dn', .5); v0, v1 = max(sa, SLOW), max(sb, SLOW); T_ = n / FPS
        def speed(top): return np.exp(top - (top - math.log(v0)) * (1 - ease(t / up)) - (top - math.log(v1)) * (1 - ease((1 - t) / dn))) - (v0 - sa) * (1 - ease(t * T_ / 1.0)) - (v1 - sb) * (1 - ease((1 - t) * T_ / 1.0))
        lo, hi = 0.0, 14.0
        for _ in range(60): m = (lo + hi) / 2; lo, hi = (m, hi) if np.maximum(speed(m), 0).mean() * T_ < s[-1] else (lo, m)
        v = np.maximum(speed(lo), 0); q = np.r_[0, np.cumsum((v[1:] + v[:-1]) / 2)]; q *= s[-1] / q[-1]; at = lambda x: np.stack([np.interp(np.interp(x, t, q), s, W[:, k]) for k in range(3)], -1)
        E = at(t)
        def path(p):
            x = np.clip(np.asarray(p, float) / n, 0, 1); h_ = sun(A['hour'], A['hour'] + ((B['hour'] - A['hour']) % 24 if o.get('hours') is None else o['hours']), ease((x - .08) / .8)); z = np.zeros(len(x))
            return at(x), np.zeros((len(x), 3)), z, z, h_, np.interp(x, t, v)      # (where it looks: steer)
        # what lies in the way lifts it (never at its ends: there the scenes know their way)
        p = np.linspace(0, n, 241); e = at(X); land = ground(e[:, [0, 2]]); gone = np.interp(X, t, q); clear = np.minimum(o.get('clear', 30.0), o.get('rim', .12) * np.minimum(gone, s[-1] - gone)); need = np.maximum(land + clear - e[:, 1], 0); lift = np.zeros(241); fade = ease(np.minimum(X, 1 - X) / .24)
        for _ in range(40):
            short = np.maximum(need - lift, 0) * np.minimum(fade * 4, 1)
            if short.max() < 1: break
            lift = lift + gaussian_filter1d(maximum_filter1d(short, 9), 9) * fade
        if lift.max() < 12 or high == 0: break
    def whole(tt):
        if o.get('skip'):      # (a little slower to it and from it, over it in no time)
            j = np.linspace(0, .6 * n, 4001); y = path(j)[0][:, 1] + np.interp(j, p, lift); c0, c1 = (float(j[np.argmax(y > q_)]) for q_ in o['skip']); tt = np.asarray(tt, float); m = math.floor((c0 + c1) / 2) + .5; tt = np.where(tt < m, np.interp(tt, [0, c0 - 14, m], [0, c0 - 14, c0]), np.interp(tt, [m, c1 + 14, n], [c1, c1 + 14, n]))
        e, f, fov, roll, h_, w = path(tt); e = e.copy(); e[:, 1] += np.interp(tt, p, lift); return e, f, fov, roll, h_, w
    grow = np.abs(np.diff(np.log(np.maximum(v, SLOW)))).max() * 6000 / T_
    print(f"  {o['name']:26s} {s[-1]:6.0f} m in {T_:.1f} s: {sa:4.0f} .. {v.max():5.0f} .. {sb:4.0f} m/s, x{math.exp(grow):.0f} a second at most; leaves {off(da):3.0f} and comes in {off(db):3.0f} degrees off its way; up to {(e[:, 1] + lift).max() - 20:5.0f} m, over land {(e[:, 1] + lift - land)[12:-12].min():4.0f} m or more, lifted {lift.max():.0f}")
    return n, whole

def swings(v, least):
    """How many times that goes back by more than `least`."""
    k = side = 0; lo = hi = v[0]
    for x in v[1:]:
        lo, hi = min(lo, x), max(hi, x)
        if side >= 0 and hi - x > least: k += side > 0; side = -1; lo = hi = x
        elif side <= 0 and x - lo > least: k += side < 0; side = 1; lo = hi = x
    return k

def calm(y, w):
    """The curve that turns least abruptly of all (the least third difference) and goes by y where w is large, hardly minds it where w is small."""
    n = len(y); D = np.zeros((4, n)); c = (-1.0, 3.0, -3.0, 1.0)      # (its normal equations, banded)
    for k in range(4):
        for j in range(4 - k): D[3 - k, k + j:n - 3 + k + j] += c[j] * c[j + k]
    D[3] += w; return solveh_banded(D, w * y)

def steer(ca, cb, n, path, o):
    """WHERE A FLIGHT LOOKS (2026-12-31, the owner: "the fast camera movements between locations are not super fluent. Contains too many weird corrections"). Before, turning out of the one
    scene, looking along the way, turning into the next, leaning into bends and looking up or down were rules of their own laid on top of each other: 45 times it went back on itself in yaw, 40 in
    pitch, 54 in roll, in 26 flights. Now each is ONE curve, the one that turns least abruptly of all, from the last pictures of the one scene into the first of the next: those give way to it
    (`give`, `take`: how many; a car that passes the lens swings a camera that is tied to it round at 360 degrees a second), and it is drawn to its way only as far as that brings no turning back."""
    ka, kb = min(int(o.get('give', 34)) + 18, ca.pics // 2), min(int(o.get('take', 26)) + 18, cb.pics // 2); more = 14; T0, T1 = -(ka + more), n + kb + more; t = np.arange(T0, T1 + 1); x = np.clip(t / n, 0, 1); m = len(t)
    if ca.s.get('stiff'): ka = 0
    if cb.s.get('then_own') or cb.s.get('stiff'): kb = 0
    seen = lambda c, v, k: np.interp(k, c.pic, v); ya, yb = (np.unwrap(np.arctan2(c.fwd[:, 0], -c.fwd[:, 2])) for c in (ca, cb)); pa, pb = (np.degrees(np.arcsin(np.clip(c.fwd[:, 1], -1, 1))) for c in (ca, cb))
    A, B = t <= 0, t >= n; mid = ~A & ~B; ia, ib = ca.pics - 1 + t[A], t[B] - n
    hold = np.zeros(m); hold[A] = np.clip((18 - ka - t[A]) / 18, 0, 1); hold[B] = np.clip((t[B] - n - kb + 18) / 18, 0, 1);      # (nothing of the pictures it is given counts; before them, 18 in which it lets go)
    hold = 10.0 ** (-10 + 12 * np.where(ka == 0, A, 0) + 12 * np.where(kb == 0, B, 0) + 12 * np.where(((ka > 0) & A) | ((kb > 0) & B), hold, 0))
    # (and its place: some pictures either side of where it leaves and comes in, so that how fast it goes, and where to, changes there as evenly)
    sa, sb = min(int(o.get('soft_out', 20)), max(ka - 4, 0)), min(int(o.get('soft_in', 20)), max(kb - 4, 0)); T_ = np.arange(-ca.pics + 1 if ca.pics < 90 else -90, n + min(cb.pics, 91)); I, O = T_ <= 0, T_ >= n
    P = np.empty((len(T_), 3)); P[I] = np.stack([seen(ca, ca.eye[:, k], ca.pics - 1 + T_[I]) for k in range(3)], -1); P[O] = np.stack([seen(cb, cb.eye[:, k], T_[O] - n) for k in range(3)], -1); P[~I & ~O] = path(T_[~I & ~O])[0]; was = P.copy()
    for at_, s_ in ((0, sa), (n, sb)):
        if s_ < 4: continue
        j = np.abs(T_ - at_) <= s_ + 12; P[j] = np.stack([calm(P[j, k], 10.0 ** (-11 + 13 * np.clip((np.abs(T_[j] - at_) - s_) / 10, 0, 1))) for k in range(3)], -1)
    Q = CubicSpline(T_, P - was); path0 = path
    def path(p): r = path0(p); return (r[0] + Q(np.asarray(p, float)), *r[1:])
    for c_, i, d in ((ca, ca.pic - ca.pics + 1 > -89, ca.pics - 1), (cb, cb.pic < 89, -n)):
        if (sa if c_ is ca else sb) >= 4: c_.eye = c_.eye.copy(); c_.eye[i] += Q(np.clip(c_.pic[i] - d, T_[0], T_[-1]))
    e = path(np.clip(t, 0, n))[0]; go = np.gradient(gaussian_filter1d(e, 2, axis=0), axis=0); h = np.arctan2(go[:, 0], -go[:, 2]); far = np.linalg.norm(go[:, [0, 2]], axis=1) * FPS; h = np.unwrap(np.where(mid, h, h[mid][0])); g = ease(x / .35) * ease((1 - x) / .35) * mid * np.clip(far / 20, 0, 1)
    fast = mid * np.log1p(far / 25); fast /= fast.sum()
    def line(va, vb, target, pull): y = np.zeros(m); y[A], y[B], y[mid] = seen(ca, va, ia), seen(cb, vb, ib), target[mid]; w = np.where(mid, pull * (2 * math.pi / (1.5 * n)) ** 6 * g, hold); return calm(y, w)
    rate = lambda y: np.gradient(y) * FPS; hard = lambda y: np.percentile(np.abs(np.gradient(rate(y)) * FPS)[8:-8], 95)
    best = None; turn = 2 * math.pi; a1 = seen(ca, ya, ca.pics - 1); b0 = seen(cb, yb, 0); hm = h[m // 2]
    for i in (-1, 0, 1):      # (which way round, and how much it minds its way: what brings the least turning back, the least abrupt)
        H = h + turn * (i + round((a1 - hm) / turn))
        for j in (-1, 0, 1):
            Y = yb + turn * (j + round((a1 - b0) / turn))
            for pull in o.get('pulls', (0, .03, .3, 1, 3, 10, 40)):
                y = np.degrees(line(ya, Y, H, pull)); off = np.abs(y - np.degrees(H))      # (looking back while it dashes on: the worst of all)
                if o.get('short') and abs(y[-1] - y[0]) > 185: continue      # (the short way round, whatever it does on the way)
                c = hard(y) / 160 + np.abs(rate(y)).max() / 160 + .7 * swings(y, 2.0) + (fast * np.clip(off - o.get('aside', 45), 0, 130)).sum() / 25 + max(0, abs(y[-1] - y[0]) - 200) / 120
                if best is None or c < best[0]: best = (c, y, pull, H)
    c, yaw, pull, H = best; best = None; k = o.get('look', -8); k = k if np.ndim(k) == 0 else float(np.mean([v for _, v in k])); 
    for pp in (0, .1, 1, 5, 20):
        y = line(pa, pb, np.full(m, float(k)), pp); q = np.abs(y - k)[mid]; c = hard(y) / 80 + .6 * swings(y, 1.5) + np.mean(np.clip(q - 9, 0, 60)) / 12
        if best is None or c < best[0]: best = (c, y, pp)
    pit = best[1]; lean = o.get('lean', 7.0) * np.tanh(np.radians(rate(yaw)) / 1.1); best = None
    for pr in (.3, 2, 8, 30, 120):
        y = line(ca.roll, cb.roll, lean, pr); c = hard(y) / 80 + .5 * swings(y, 1.5) + np.abs(y).max() / 12
        if best is None or c < best[0]: best = (c, y, pr)
    roll = best[1]; fov = line(ca.fov, cb.fov, np.full(m, float(o.get('fov', 76))), 1.0); V = CubicSpline(t, np.stack([yaw, pit, roll, fov], -1))
    for c_, side, off_, turned in ((ca, -ka, ca.pics - 1, 0), (cb, kb, 0, n)):      # (the scenes' own last and first pictures)
        if not side: continue
        q = c_.pic - off_ + turned; i = (q >= side) & (q <= .5) if side < 0 else (q <= n + side) & (q >= n - .5); v = V(q[i]); c_.fwd = c_.fwd.copy(); c_.roll = c_.roll.copy(); c_.fov = c_.fov.copy()
        u = np.abs(q[i] - turned) / abs(side); u = ease((1 - u) / .15)[:, None]; f = way(np.radians(v[:, 0]), np.radians(v[:, 1])); c_.fwd[i] = unit(c_.fwd[i] * (1 - u) + f * u); c_.roll[i] += (v[:, 2] - c_.roll[i]) * u[:, 0]; c_.fov[i] += (v[:, 3] - c_.fov[i]) * u[:, 0]
    def whole(tt): e, _, _, _, h_, w = path(tt); v = V(np.asarray(tt, float)); return e, way(np.radians(v[:, 0]), np.radians(v[:, 1])), v[:, 3], v[:, 2], h_, w
    print(f"    looks: {yaw[-1] - yaw[0]:5.0f} degrees round, at most {np.abs(rate(yaw)).max():3.0f} a second; back {swings(yaw, 2.0)} / {swings(pit, 1.5)} / {swings(roll, 1.5)} times (yaw, pitch, roll); its pull {pull}"); return whole

def whip(A, B, o):
    """From one place to another without a way between them: the head thrown round, and where it comes to rest it is elsewhere (o['whip']: degrees to the right).
    Both halves are pictures of the scenes' own runs; the streaks they are made of are laid on in film_it."""
    n = int(round(o['s'] * FPS)); half = math.radians(o['whip']) / 2; tau = .2
    def side(E, last):
        def path(t):
            t = np.asarray(t, float); sec = (t if last else t - n) / FPS; d = np.sign(sec) * tau * (1 - np.exp(-np.abs(sec) / tau)); x = np.clip(t / n if last else 1 - t / n, 0, 1); a = half * (2 * x) ** 3 * (1 if last else -1)
            yaw = E['yaw'] + d * E['vyaw'] + a; pitch = E['pitch'] + d * E['vpitch']
            return E['eye'] + d[:, None] * E['vE'], way(yaw, pitch), E['fov'] + d * E['vfov'], E['roll'] + d * E['vroll'], np.full(len(t), E['hour']), np.full(len(t), E['w'])
        return path
    out, into = side(A, True), side(B, False)
    def path(t):
        t = np.asarray(t, float); a, b = out(t), into(t); k = t <= n / 2; return tuple(np.where(k[:, None] if np.ndim(u) == 2 else k, u, v) for u, v in zip(a, b))
    path.out, path.into = out, into; print(f"  {o['name']}: thrown round in {n / FPS:.2f} s"); return n, path

exec(open('tools/video/one_take_cut.py', encoding='utf8').read())      # SCENES, FLIGHTS, EVERY

HELD = None      # (while a plan is made: what its runs are told, kept until the whole camera has been evened out: even.py)
def rows(name, first, cols, parts=1, own=False, then=False):
    if HELD is not None: HELD[name] = [first, cols, parts, own, then]; return
    f = f'{T}/{name}.path'; s = (f'# parts {parts}\n' if parts > 1 else '') + ('# own\n' if own else '') + ('# then own\n' if then else '')
    s += ''.join(f'{first + i} ' + ' '.join(f'{v:.5f}' for c in r for v in np.atleast_1d(c)) + '\n' for i, r in enumerate(zip(*cols)))
    if not os.path.exists(f) or open(f, newline='').read() != s: open(f, 'w', newline='').write(s)      # (one that is as it was stays filmed)

SCENE = {s['name']: s for s in SCENES}
def told(s): return s['more'] + ';' if s.get('more') else ''
def scout(names=None):
    os.makedirs(T, exist_ok=True); L = []; at = {}
    if os.path.exists(f'{T}/take.json'): at = {q['clip']: (q['first'], q['start']) for q in json.load(open(f'{T}/take.json'))['seq'] if 'first' in q and SCENE.get(q['clip'], {}).get('waves')}
    for s in SCENES:
        if (names and s['name'] not in names) or not (s.get('drive') or s.get('cam') or 'move' not in s): continue
        e = [f"VIBE_FILM_TRACK={T}/{s['name']}.trk"] if s.get('drive') else []
        if 'move' not in s or s.get('eye'): e.append(f"VIBE_FILM_EYE={T}/{s.get('eye', s['name'])}.eye")
        h = s['hour'] if np.ndim(s['hour']) == 0 else s['hour'][0][1]; planned = f"{T}/{s['name']}.path"
        if s['name'] in at and os.path.exists(planned):      # (planned before: that very path - its clock and its hours, by which the wind goes: the same waves)
            h = float(next(l for l in open(planned) if l[0] != '#').split()[13]) % 24; e.append(f'VIBE_FILM_PATH={planned}')
        elif s['name'] in at:      # (the clock its run in the film will have)
            f0, c0 = at[s['name']]; rows('s_' + s['name'], 5, [np.array([s['at'][:3]]), np.array([s['at'][:3]]) + [0, 0, 30.0], [70.0], [0.0], [0.0], np.zeros((1, 3)), [float(s['hour'])], [CLOCK + (c0 + 5 - f0) / FPS]], own=True, then=True); e.append(f"VIBE_FILM_PATH={T}/s_{s['name']}.path")
        elif s.get('fine'): rows('s_' + s['name'], 5, [np.array([s['at'][:3]]), np.array([s['at'][:3]]) + [0, 0, 30.0], [70.0], [0.0], [0.0], np.zeros((1, 3)), [float(s['hour'])], [CLOCK]], s['fine'], own=True, then=True); e.append(f"VIBE_FILM_PATH={T}/s_{s['name']}.path")
        last = s.get('till') or s['cut'][1] + 60
        L.append(f"s_{s['name']} {' '.join(f'{v:g}' for v in s['at'])} {last} 4 {s.get('held', 1)} {told(s)}{s['cam'].lstrip('=') + ';' if s.get('cam') else ''}{';'.join(e)};cfg:time_of_day={h}")
    open(f'{T}/scout.shots', 'w', newline='\n').write('every ' + EVERY + '\n' + '\n'.join(L) + '\n'); print(' '.join(l.split()[0] for l in L))

def plan(names=None):
    global HELD; HELD = {}; os.makedirs(T, exist_ok=True); S = [s for s in SCENES if not names or s['name'] in names]; C = [Core(s) for s in S]; shots, seq, air = [], [], []; at = 0
    F = []
    for i in range(len(S) - 1):
        o = dict(FLIGHTS.get((S[i]['name'], S[i + 1]['name']), {})); o.setdefault('s', 2.6); o['name'] = f"{S[i]['name']} -> {S[i + 1]['name']}"
        if not (o.get('whip') or o.get('fall')): o['s'] = long_enough(C[i].end(True), C[i + 1].end(False), o)
        at += C[i].pics; m = round((at - 1 + o['s'] * FPS) / BEAT) * BEAT - at + 1; o['s'] = m / FPS; at += m - 1      # (every scene begins on the score's beat)
        if o.get('whip'): o['tail'], o['lead'] = m // 2, m - m // 2
        n, path = (whip if o.get('whip') else fall if o.get('fall') else flight)(C[i].end(True), C[i + 1].end(False), o); F.append((o, n, path if o.get('whip') else steer(C[i], C[i + 1], n, path, o)))
    at = 0
    for i, (s, c) in enumerate(zip(S, C)):
        n = len(c.f); pre, post = 0, 0; cols = [[c.eye], [c.fwd], [c.fov], [c.roll], [c.hold], [c.car], [c.hour]]
        def add(path, t, car, hold, front):
            path = getattr(path, 'into' if front else 'out', path); e, f, fov, roll, h, w = path(t); new = [e, f, fov, roll, hold, car, h]
            for k, v in zip(cols, new): k.insert(0, v) if front else k.append(v)
        q0, q1 = c.parts[0], c.parts[-1]; P0 = P1 = 0; w0 = w1 = np.zeros(0)      # (how many of the run's pictures make one of the film's there)
        if i:
            o, m, path = F[i - 1]; pre = min(int(o.get('lead', 34)), m - m // 2) + OVER; P0 = pre * q0; w0 = (np.arange(P0) + .5) / q0 - .5
            car = c.track.at(np.arange(int(c.f[0]) - P0, int(c.f[0])), pos=.01)[0] if c.track else np.repeat(c.car[:1], P0, 0); add(path, m - pre + w0, car, c.hold[0] * ease((np.arange(P0) + 1) / P0), True)
        if i < len(F):
            o, m, path = F[i]; post = min(int(o.get('tail', 30)), m // 2) + OVER; P1 = post * q1; w1 = (np.arange(P1) + .5) / q1 - .5
            car = c.track.at(int(c.f[-1]) + np.arange(1, P1 + 1), pos=.01)[0] if c.track else np.zeros((P1, 3)); add(path, 1 + w1, car, c.hold[-1] * (1 - ease(np.arange(1, P1 + 1) / P1)), False)
        eye, fwd, fov, roll, hold, car, hour = [np.concatenate(k) for k in cols]; first = int(c.f[0]) - P0; N = len(eye); start = at - pre; when = np.concatenate([w0, pre + c.pic, pre + c.pics + w1])
        a, b = P0 + n - 20 if s.get('own') else 0, P0 + 1 if s.get('then_own') else N      # (the pictures its path has: the rest are the game's own camera's)
        rows(s['name'], first + a, [k[a:b] for k in (eye, eye + fwd * np.maximum(30, eye[:, 1:2] / 50), fov, roll, hold, car, hour, CLOCK + (start + when) / FPS)], s.get('fine', 1), own=bool(s.get('own')), then=bool(s.get('then_own')))
        held = s.get('held', 1); p = s.get('at') or (eye[P0][0], eye[P0][1], eye[P0][2], 0, 0); more = told(s) + (s['cam'][1:] + ';' if s.get('cam', '')[:1] == '=' else '')
        more = re.sub(r'\{clock:(\d+)\}', lambda m: f'{CLOCK + (start + (when[int(m[1]) - first] if int(m[1]) >= first else int(m[1]) - first)) / FPS:.3f}', more)
        gotten = f"VIBE_FILM_TRACK={T}/{s['name']}.got;" if s.get('drive') else ''      # (`check` lays it beside the plan)
        shots.append(f"{s['name']} {' '.join(f'{v:g}' for v in p)} {first} {N} {held} {more}{gotten}VIBE_FILM_PATH={T}/{s['name']}.path;cfg:time_of_day={float(hour[0]) % 24:.3f}")
        seq.append(dict(clip=s['name'], start=start, frames=pre + c.pics + post, parts=[q0] * pre + c.parts + [q1] * post if s.get('ramp') else 1, scene=at, core=c.pics, first=first, **({'jump': [P0 + c.jump[0], P0 + c.jump[1]], 'over': (*s['jump'], 10)[2]} if c.jump else {}))); at += c.pics
        if i < len(F):
            o, m, path = F[i]; a, b = min(int(o.get('tail', 30)), m // 2), m - min(int(o.get('lead', 34)), m - m // 2); t = np.arange((b - a) * PARTS) / PARTS + a + 1 - .5 + .5 / PARTS      # (picture k: what the shutter saw round the time k)
            if b > a:
                e, f, fov, roll, h, w = path(t); name = f'fly_{s["name"]}'; z = np.zeros((len(t), 3))
                rows(name, FLY, [e, e + f * np.maximum(30, e[:, 1:2] / 50), fov, roll, np.zeros(len(t)), z, h, CLOCK + (at - 1 + t) / FPS], PARTS)
                shots.append(f"{name} {e[0][0]:.2f} {e[0][1]:.2f} {e[0][2]:.2f} 0 0 {FLY} {len(t)} 1 {o['more'] + ';' if o.get('more') else ''}VIBE_FILM_PATH={T}/{name}.path;cfg:time_of_day={float(h[0]) % 24:.3f};cfg:motion_blur=1")
                seq.append(dict(clip=name, start=at + a, frames=(b - a), parts=PARTS))
            t = np.arange(m + 1); e, f, fov, roll, h, w = path(t); yaw = np.unwrap(np.arctan2(f[:, 0], -f[:, 2]))      # (how fast the picture goes: one_take_sound.py)
            pace = np.linalg.norm(np.diff(e, axis=0), axis=1) * FPS; pace = 3 * (pace / pace.max()) ** .45 + .5 * np.abs(np.diff(yaw)) * FPS
            air.append(dict(name=o['name'], start=at - 1, frames=m, pace=[round(float(v), 3) for v in pace], turn=[round(float(v), 3) for v in np.diff(yaw) * FPS], **({'streak': [round(float(v), 4) for v in np.abs(np.diff(np.unwrap(np.r_[np.arctan2(path.out(t[:m // 2 + 1])[1][:, 0], -path.out(t[:m // 2 + 1])[1][:, 2])]))).tolist() + np.abs(np.diff(np.unwrap(np.arctan2(path.into(t[m // 2:])[1][:, 0], -path.into(t[m // 2:])[1][:, 2])))).tolist()], 'fov': 62} if o.get('whip') else {}))); at += m - 1
    told_, HELD = HELD, None
    if os.environ.get('EVEN') != '0':
        import even; flat = {k: np.column_stack([v[0] + np.arange(len(v[1][0])), *[np.asarray(c, float) for c in v[1]]]) for k, v in told_.items()}
        d = even.even(flat, seq, at, ground, {s['name']: s['tight'] for s in S if 'tight' in s}, {s['name']: s['open'] for s in S if 'open' in s})
        for v in told_.values():
            if v[3] or v[4]: continue      # (the game's own camera: as it is)
            c = v[1]; c[0], c[1], c[3], c[2] = even.add(d, c[0], c[1], np.asarray(c[3], float), np.asarray(c[2], float), (np.asarray(c[7], float) - CLOCK) * FPS)
        print(f"  evened out: at most {np.linalg.norm(d[:, :3], axis=1).max():.1f} m, {np.abs(d[:, 3]).max():.1f} / {np.abs(d[:, 4]).max():.1f} / {np.abs(d[:, 5]).max():.1f} degrees; half the time under {np.median(np.linalg.norm(d[:, :3], axis=1)):.2f} m, {np.median(np.abs(d[:, 3])):.1f} degrees")
    for k, v in told_.items(): rows(k, *v)
    open(f'{T}/take.shots', 'w', newline='\n').write('every ' + EVERY + '\n' + '\n'.join(shots) + '\n'); json.dump(dict(frames=at, seq=seq, flights=air), open(f'{T}/take.json', 'w'), indent=1)
    g = ground(np.concatenate([c.eye[:, [0, 2]] for c in C])); k = 0
    for s, c in zip(S, C):      # (a camera under the hill sees the world from below)
        d = c.eye[:, 1] - g[k:k + len(c.f)]; k += len(c.f)
        if d.min() < .3 and not s.get('under'): print(f"  {s['name']}: its camera is UNDER THE LAND: {d.min():.1f} m over it at picture {int(c.f[d.argmin()])}, {(d < .3).sum()} pictures")
    print(f"{len(S)} scenes, {len(F)} flights, {at / FPS:.1f} s")

FLY = 520
def check(names=None):
    """After the filming: was who is filmed where the plan had him? The camera flies on by itself when he sets off late."""
    bad = 0
    for s in SCENES:
        if not s.get('drive') or (names and s['name'] not in names): continue
        try: got = {int(l.split()[1]): [float(v) for v in l.split()[2:5]] for l in open(f"{T}/{s['name']}.got") if l.startswith('c ')}
        except FileNotFoundError: got = {}
        if not got or os.path.getmtime(f"{T}/{s['name']}.got") < os.path.getmtime(f"{T}/{s['name']}.path"): print(f"  {s['name']}: not filmed since it was planned"); bad += 1; continue
        rows = [l.split() for l in open(f"{T}/{s['name']}.path") if l[0] != '#']; held = [r for r in rows if float(r[9]) > .02] or rows      # (while the camera is with him)
        want = {int(r[0]): [float(v) for v in r[10:13]] for r in held}
        both = sorted(set(got) & set(want)); d = np.linalg.norm(np.array([got[f] for f in both]) - np.array([want[f] for f in both]), axis=1) if both else np.array([1e9])
        ok = d.max() < 6 and len(both) > .98 * len(want); bad += not ok
        print(f"  {s['name']}: at most {d.max():.2f} m off, half the time under {np.median(d):.2f} m, {len(both)} of {len(want)} frames{'' if ok else '      <- WRONG'}")
    print('all where they belong' if not bad else f'{bad} to film again')

def frames_of(clip, parts, W, H, jump=None, over=10):
    """A clip's pictures, its parts laid over each other as light adds up; `jump`: from this one on to that one, laid over each other."""
    if jump:
        keep = []
        for i, a in enumerate(frames_of(clip, parts, W, H)):
            if i < jump[0]: yield a
            elif i < jump[0] + over: keep.append(a.copy())
            elif jump[1] <= i < jump[1] + over: x = (i - jump[1] + 1) / (over + 1); yield GAMMA[np.minimum((LIN[keep[i - jump[1]]] * (1 - x) + LIN[a] * x) * 4095 + .5, 4095).astype(np.uint16)]
            elif i >= jump[1]: yield a
        return
    p = subprocess.Popen(['ffmpeg', '-nostdin', '-loglevel', 'error', '-i', f'build/trshot/video/clips/{clip}.mp4', '-vf', f'scale={W}:{H}:flags=area,format=rgb24', '-f', 'rawvideo', '-'], stdout=subprocess.PIPE); size = W * H * 3; acc = None; k = 0; q = 0
    while True:
        b = p.stdout.read(size)
        if len(b) < size: break
        a = np.frombuffer(b, np.uint8)
        m = parts if isinstance(parts, int) else parts[min(q, len(parts) - 1)]      # (a list: time runs faster here and there)
        if m == 1: q += 1; yield a.reshape(H, W, 3); continue
        v = LIN[a]; acc = v if acc is None else acc + v; k += 1
        if k == m: q += 1; yield GAMMA[np.minimum(acc / m * 4095 + .5, 4095).astype(np.uint16)].reshape(H, W, 3); acc = None; k = 0
    p.wait()
LIN = ((np.arange(256) / 255.0) ** 2.2).astype(np.float32); GAMMA = np.round((np.arange(4096) / 4095.0) ** (1 / 2.2) * 255).astype(np.uint8)

def film_it(out, size='1920x1080'):
    W, H = map(int, size.split('x')); j = json.load(open(f'{T}/take.json')); seq = j['seq']; total = j['frames']
    enc = subprocess.Popen(['ffmpeg', '-nostdin', '-loglevel', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', size, '-r', '60', '-i', '-', '-c:v', 'libx264', '-preset', 'fast', '-crf', '12', '-pix_fmt', 'yuv420p', out], stdin=subprocess.PIPE)
    n = 0; live = []; k = 0; last = None
    streak = {q['start'] + i: v for q in j.get('flights', []) for i, v in enumerate(q.get('streak', []))}      # (a head thrown round: radians a picture)
    def smear(a, wide):
        wide = int(wide) | 1; c = np.cumsum(LIN[np.pad(a, ((0, 0), (wide // 2 + 1, wide // 2), (0, 0)), 'edge')], axis=1, dtype=np.float64); return GAMMA[np.clip((c[:, wide:] - c[:, :-wide]) / wide * 4095 + .5, 0, 4095).astype(np.uint16)]
    while n < total:
        while k < len(seq) and seq[k]['start'] <= n: live.append((seq[k], frames_of(seq[k]['clip'], seq[k]['parts'], W, H, seq[k].get('jump'), seq[k].get('over', 10)), max(0, n - seq[k]['start']))); k += 1
        pic = None; keep = []
        for q, g, skip in live:
            for _ in range(skip): next(g, None)
            a = next(g, None)
            if a is None: continue
            keep.append((q, g, 0))
            if pic is None: pic = a
            else: x = min(1.0, (n - q['start'] + 1) / (OVER + 1)); pic = a if x >= 1 else (pic * (1 - x) + a * x + .5).astype(np.uint8)
        live = keep; pic = last if pic is None else pic
        if pic is None: pic = np.zeros((H, W, 3), np.uint8)
        px = streak.get(n, 0) * W / (2 * math.tan(math.radians(62) / 2) * 16 / 9) * .8
        if px > 6: pic = smear(pic, min(px, W / 3))
        enc.stdin.write(pic.tobytes()); last = pic; n += 1
    enc.stdin.close(); enc.wait(); print(f'{out}: {n} pictures, {n / FPS:.1f} s')

if __name__ == '__main__' or True:
    if ARGS and ARGS[0] == 'plan':
        n = [s['name'] for s in SCENES]; plan(ARGS[1].split(',') if len(ARGS) == 2 else n[n.index(ARGS[1]):n.index(ARGS[2]) + 1] if len(ARGS) > 2 else None)
    elif ARGS and ARGS[0] == 'scout': scout(ARGS[1:])
    elif ARGS and ARGS[0] == 'runs': print(' '.join(l.split()[0] for l in open(f'{T}/take.shots') if not l.startswith('every')))
    elif ARGS and ARGS[0] == 'check': check(ARGS[1:])
    elif ARGS and ARGS[0] == 'film': film_it(ARGS[1], *ARGS[2:3])

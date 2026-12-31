# THE FILM CAMERA'S MOVES, worked out beforehand (docs/systems/build-and-release.md "The trailer").
#   python tools/video/moves.py <move> <track> <out.path>
# <track>: what a run with VIBE_FILM_TRACK=<track> wrote down - where the driven car (or the aircraft) went, a line a frame.
# <out.path>: what VIBE_FILM_PATH=<out.path> flies in a second run of the same - a row a frame (src/engine/film_path.h).
# A move is made of RIGS that go over into each other: one stands or flies in the world (World, River), one goes with the car (Car: right,
# up, ahead of it, in its own eased heading). Each rig goes through its keys on a smooth curve in time, so the car can be anywhere.
import math, sys
import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator
from scipy.ndimage import gaussian_filter1d

FPS = 60.0
smooth = lambda x: np.clip(x, 0, 1) ** 3 * (np.clip(x, 0, 1) * (np.clip(x, 0, 1) * 6 - 15) + 10)
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)

class Track:
    """The car's way, a row a frame; still before the first line and after the last."""
    def __init__(self, path):
        rows = [l.split() for l in open(path) if l.startswith('c ')]
        a = np.array([[float(v) for v in r[1:]] for r in rows])
        self.first, n = int(a[0, 0]), int(a[-1, 0] - a[0, 0]) + 1
        f = np.arange(n) + self.first; self.f = f
        col = lambda i: np.interp(f, a[:, 0], a[:, i])
        self.raw = np.stack([col(1), col(2), col(3)], 1)
        self.fwd = np.stack([col(4), col(5), col(6)], 1); self.speed = col(10)
        self.others = {}
        for l in open(path):
            if l.startswith('o '):
                r = l.split(); self.others.setdefault(int(r[2]), []).append([float(v) for v in (r[1], *r[3:7])])
    def upto(self, frame):
        """From that frame on it goes straight on as it goes then (what it does later - into the barrier - is not to pull at the camera before)."""
        i = frame - self.first; n = len(self.f) - i; v = (self.raw[i] - self.raw[i - 10]) / 10
        self.raw[i:] = self.raw[i] + np.arange(n)[:, None] * v; self.fwd[i:] = self.fwd[i]; return self
    def at(self, frames, pos=2.0, turn=14.0):
        """Its place and its axes (right, up, ahead) in those frames: the road's shake is taken out, the heading follows late like a hand."""
        i = np.clip(frames - self.first, 0, len(self.f) - 1)
        p = gaussian_filter1d(self.raw, pos, axis=0)[i]
        h = unit(gaussian_filter1d(unit(self.fwd), turn, axis=0))[i]
        r = unit(np.cross(h, [0.0, 1.0, 0.0])); u = np.cross(r, h)
        return p, r, u, h

def curve(keys, t, soft=10):
    """Through (time, values ..) keys without a bump: never past a key, its corners rounded over `soft` frames."""
    k = np.array(keys, float)
    if len(k) == 1: return np.repeat(k[:, 1:], len(t), 0)
    pad = int(4 * soft); tt = np.concatenate([t[0] - np.arange(pad, 0, -1), t, t[-1] + np.arange(1, pad + 1)])
    y = PchipInterpolator(k[:, 0], k[:, 1:])(np.clip(tt, k[0, 0], k[-1, 0]))
    return gaussian_filter1d(y, soft, axis=0)[pad:pad + len(t)]

class Car:
    """Goes with the car. keys: (frame, right, up, ahead, look right, look up, look ahead, lens, roll); `level`: its up is the world's."""
    hold = 1.0
    def __init__(self, track, keys, soft=14, turn=14.0, level=0.6): self.t, self.k, self.soft, self.turn, self.level = track, keys, soft, turn, level
    def __call__(self, f):
        p, r, u, h = self.t.at(f, turn=self.turn); v = curve(self.k, f, self.soft)
        u = unit(u * (1 - self.level) + np.array([0, 1.0, 0]) * self.level)
        put = lambda c: p + r * v[:, c:c + 1] + u * v[:, c + 1:c + 2] + h * v[:, c + 2:c + 3]
        return put(0), put(3), v[:, 6], v[:, 7]

class Orbit:
    """Round the car. keys: (frame, degrees: 0 behind it, 90 its right, 180 before it, metres off, metres up, look right, look up, look ahead, lens, roll). `wall`: never further to its right. `level`: as many seconds of its heaving and pitching (a boat's) are averaged out."""
    hold = 1.0
    def __init__(self, track, keys, soft=14, turn=16.0, wall=None, level=0.0): self.t, self.k, self.soft, self.turn, self.wall, self.level = track, keys, soft, turn, wall, level
    def __call__(self, f):
        p, r, u, h = self.t.at(f, turn=self.turn); v = curve(self.k, f, self.soft); a = np.radians(v[:, 0:1]); g = unit(h * [1, 0, 1]); s = np.cross(g, [0.0, 1.0, 0.0])
        if self.level: p = p.copy(); p[:, 1] = self.t.at(f, pos=self.level * FPS)[0][:, 1]; h = g
        x = np.sin(a) * v[:, 1:2]
        if self.wall: x = x - .18 * np.logaddexp(0, (x - self.wall) / .18)
        eye = p + s * x - h * np.cos(a) * v[:, 1:2] + np.array([0, 1.0, 0]) * v[:, 2:3]
        return eye, p + s * v[:, 3:4] + np.array([0, 1.0, 0]) * v[:, 4:5] + h * v[:, 5:6], v[:, 6], v[:, 7]

class Fly:
    """A flyer who looks where it goes. keys: (frame, x, y, z, look so many frames ahead, look so many metres higher, lens); `lean` as River."""
    hold = 0.0
    def __init__(self, keys, lean=0.5, soft=16): self.k, self.lean, self.soft = keys, lean, soft
    def __call__(self, f):
        k = np.array(self.k, float); s = CubicSpline(k[:, 0], k[:, 1:4], bc_type="natural"); v = curve(np.delete(k, [1, 2, 3], 1), f, self.soft)
        eye = s(f); look = s(f + v[:, 0]); look[:, 1] += v[:, 1]
        return eye, look, v[:, 2], bank(eye, self.lean)

class Watch:
    """Flies or stands in the world and looks at the car. keys: (frame, x, y, z, look right, look up, look ahead (of the car), lens, roll)."""
    hold = 0.0
    def __init__(self, track, keys, soft=16, turn=24.0, late=0.0): self.t, self.k, self.soft, self.turn, self.late = track, keys, soft, turn, late
    def __call__(self, f):
        p, r, u, h = self.t.at(f, pos=6.0, turn=self.turn); k = np.array(self.k, float)
        eye = CubicSpline(k[:, 0], k[:, 1:4], bc_type='natural')(np.clip(f, k[0, 0], k[-1, 0])) if len(k) > 1 else np.repeat(k[:, 1:4], len(f), 0)
        v = curve(np.delete(k, [1, 2, 3], 1), f, self.soft)
        at = p + r * v[:, 0:1] + np.array([0, 1.0, 0]) * v[:, 1:2] + h * v[:, 2:3]
        if self.late: at = gaussian_filter1d(at, self.late, axis=0)      # (an operator who follows with his arms)
        return eye, at, v[:, 3], v[:, 4]

class World:
    """keys: (frame, x, y, z, look x, y, z, lens, roll)."""
    hold = 0.0
    def __init__(self, keys, soft=10): self.k, self.soft = keys, soft
    def __call__(self, f):
        k = np.array(self.k, float); g = np.clip(f, k[0, 0], k[-1, 0])
        s = CubicSpline(k[:, 0], k[:, 1:7], bc_type='natural')(g); v = curve(np.delete(k, range(1, 7), 1), f, self.soft)
        return s[:, :3], s[:, 3:6], v[:, 0], v[:, 1]

class River:
    """Down a river's course. keys: (frame, metres along, to its right, over the water, look so many metres ahead, look over the water, lens); `lean`: how far it banks."""
    hold = 0.0
    def __init__(self, course, keys, lean=0.55, cut=45.0, soft=12): self.c, self.k, self.lean, self.cut, self.soft = course, keys, lean, cut, soft
    def __call__(self, f):
        c = np.array(self.c, float); d = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(c[:, [0, 2]], axis=0).T))])
        s = np.arange(0, d[-1], 2.0); q = np.stack([gaussian_filter1d(np.interp(s, d, c[:, i]), self.cut / 2.0) for i in range(3)], 1)
        k = np.array(self.k, float); along = CubicSpline(k[:, 0], k[:, 1], bc_type='natural')(f); v = curve(np.delete(k, 1, 1), f, self.soft)
        at = lambda m: np.stack([np.interp(m, s, q[:, i]) for i in range(3)], 1)
        w = at(along + 1) - at(along - 1); w[:, 1] = 0; w = unit(w); r = np.cross(w, [0.0, 1.0, 0.0])
        eye = at(along) + r * v[:, 0:1]; eye[:, 1] += v[:, 1]
        look = at(along + v[:, 2]); look[:, 1] += v[:, 3]
        return eye, look, v[:, 4], bank(eye, self.lean)

def bank(eye, k, most=26.0, over=22):
    """How far a flyer leans into the bend it flies: degrees."""
    v = np.gradient(eye, axis=0) * FPS; a = np.unwrap(np.arctan2(v[:, 0], -v[:, 2])); w = np.gradient(gaussian_filter1d(a, 8)) * FPS
    lean = np.degrees(np.arctan2(w * np.hypot(v[:, 0], v[:, 2]), 9.8)) * k
    return gaussian_filter1d(most * np.tanh(lean / most), over)

def film(track, first, frames, rigs, shake=0.0, lean=0.0):
    """rigs: [(rig, None), (rig, (from frame, to frame)) ..]: each goes over into the next between those frames."""
    f = np.arange(first, first + frames); eye = look = None; hold = np.zeros(frames)
    for rig, over in rigs:
        e, l, v, r = rig(f); d = l - e; far = np.linalg.norm(d, axis=1, keepdims=True); d = d / np.maximum(far, 1e-6)
        if eye is None: eye, way, dist, fov, roll = e, d, far, v, r; hold = hold + rig.hold; continue
        w = smooth((f - over[0]) / (over[1] - over[0]))[:, None]
        eye, way, dist = eye * (1 - w) + e * w, unit(way * (1 - w) + d * w), dist * (1 - w) + far * w
        w = w[:, 0]; fov, roll, hold = fov * (1 - w) + v * w, roll * (1 - w) + r * w, hold * (1 - w) + rig.hold * w
    if lean: roll = roll + bank(eye, lean, 14.0, 20)
    if shake:      # (the rig's own trembling, by its speed: millimetres, and hundredths of a degree)
        rng = np.random.default_rng(3); n = lambda s: gaussian_filter1d(rng.standard_normal((frames, 3)), s, axis=0) * math.sqrt(2 * math.sqrt(math.pi) * s)
        eye = eye + n(5) * .006 * shake; way = unit(way + n(4) * .0011 * shake); roll = roll + n(6)[:, 0] * .12 * shake
    return f, eye, eye + way * np.maximum(dist, 1.0), fov, roll, hold

def write(out, track, shot):
    f, eye, look, fov, roll, hold = shot
    car = track.at(f, pos=.01)[0] if track else np.zeros((len(f), 3))
    with open(out, 'w', newline='\n') as h:
        for i in range(len(f)): h.write(f'{f[i]} ' + ' '.join(f'{v:.4f}' for v in (*eye[i], *look[i], fov[i], roll[i], hold[i], *car[i])) + '\n')
    v = np.linalg.norm(np.diff(eye, axis=0), axis=1) * FPS; w = unit(look - eye)
    turn = np.degrees(np.arccos(np.clip((w[1:] * w[:-1]).sum(1), -1, 1))) * FPS; jolt = np.linalg.norm(np.diff(eye, 3, axis=0), axis=1) * FPS ** 3
    print(f'{out}: frames {f[0]}..{f[-1]}, {len(f) / FPS:.1f} s; eye {v.min():.0f}..{v.max():.0f} m/s, turns up to {turn.max():.0f} deg/s (frame {f[turn.argmax()]}), roll {roll.min():.0f}..{roll.max():.0f}, jerk {np.percentile(jolt, 99):.0f} (most at {f[jolt.argmax()]})')

def course(name='station_river', path='levels/city/world/home.streams'):
    """A river's points: x, the water's height, z."""
    out, on = [], False
    for l in open(path, encoding='utf8'):
        w = l.split()
        if not w: continue
        if w[0] in ('river', 'stream'): on = w[1] == name
        elif on and w[0] == 'at': out.append([float(w[1]), float(w[3]), float(w[2])])
    return out

exec(open('tools/video/moves_cut.py', encoding='utf8').read())      # MOVES: name -> (track) -> film(..)

if __name__ == '__main__':
    name, trk, out = sys.argv[1:4]; t = Track(trk) if trk != '-' else None
    write(out, t, MOVES[name](t))

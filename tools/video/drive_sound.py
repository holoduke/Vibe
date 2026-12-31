# THE SOUND OF A PLANNED TAKE (docs/systems/build-and-release.md "The trailer"): what a microphone on the film camera hears.
#   python tools/video/drive_sound.py <take> <track> <path> <engine> [tunnel=<from>,<to>] [bang=<frame>,<size>:..] [gear=<from>,<to>,<which>:..] [whine=<loud>] [pitch=<times>] [near=<m>]     -> build/trshot/video/clips/<take>.wav
# gear: between those frames the driven car is held in that gear (0 the first): a cruise in the highest, then the kick-down. whine: its straight-cut gears sing, higher with the revs, and it screams near the red line. near: how far off it is half as loud.
# <track>, <path>: as moves.py reads and writes them. Every car of the track plays the game's own engine loops (assets/sounds/engines) at the revs its
# speed gives, from where it is: as loud as it is near, from its side, its pitch falling as it goes by. The wind is the camera's own speed, the water
# is heard low over it. tunnel: the frames between which car and camera are in a tunnel. cut.py plays it with the picture: '=<take> <dB>'.
import glob, math, os, re, sys
import numpy as np
from scipy.io import wavfile
from scipy.ndimage import gaussian_filter1d
from scipy.signal import butter, fftconvolve, sosfilt

SR = 48000; FPS = 60.0
def wav(p):
    r, x = wavfile.read(p); x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == 'i' else 1.0)
    if x.ndim > 1: x = x.mean(1)
    return x if r == SR else np.interp(np.arange(int(len(x) * SR / r)) * r / SR, np.arange(len(x)), x)
def loops(kind, on):
    out = []
    for p in sorted(glob.glob(f'assets/sounds/engines/{kind}_*_{"on" if on else "off"}.wav')): out.append((float(re.search(r'_(\d+)_o', p)[1]), wav(p)))
    return out

TOP = np.array([15.0, 23.0, 32.0, 42.0, 53.0, 66.0])      # m/s at the red line, gear by gear
TOPS = {'comet27': np.array([17.0, 26.0, 35.0, 45.0, 56.0, 67.0, 80.0]), 'apex8': np.array([30.6, 39.5, 49.0, 58.8, 69.2, 81.1, 94.1])}      # (its seven gears: src/engine/northbank_cars.h race_tune)
def revs(v, red, TOP=TOP, held=()):
    """The engine's speed for the car's, a value a frame: a box that changes up near the red line and down below the middle."""
    g, out = 0, np.zeros(len(v))
    for i, s in enumerate(v):
        while g < len(TOP) - 1 and s / TOP[g] > .965: g += 1
        while g > 0 and s / TOP[g] < .60 and s / TOP[g - 1] < .93: g -= 1
        for a, b, w in held: g = int(w) if a <= i < b else g
        out[i] = red * max(s / TOP[g], .17 if s > 1 else .14)
    return gaussian_filter1d(out, 2.2)

def engine(kind, v, seed, held=(), whine=0.0, pitch=1.0):
    """Its sound by itself for speeds a frame: the two loops nearest to its revs, faster or slower played, throttle on or off."""
    n = int(len(v) / FPS * SR); f = np.arange(n) * FPS / SR; on, off = loops(kind, True), loops(kind, False)
    red = on[-1][0]; rpm = np.interp(f, np.arange(len(v)), revs(v, red, TOPS.get(kind, TOP), held)); a = np.gradient(gaussian_filter1d(v, 5)) * FPS
    gas = np.interp(f, np.arange(len(v)), gaussian_filter1d((a > -.6).astype(float), 4)); rng = np.random.default_rng(seed); out = np.zeros(n)
    rpm = rpm * (1 + .004 * (seed % 7 - 3)); R = np.array([r for r, _ in on])
    for k, ((r, x), (_, y)) in enumerate(zip(on, off)):
        lo = np.log(R[k - 1]) if k else -9.0; hi = np.log(R[k + 1]) if k + 1 < len(R) else 99.0; l = np.log(rpm); c = np.log(r)
        w = np.where(l < c, np.clip((l - lo) / (c - lo), 0, 1), np.clip((hi - l) / (hi - c), 0, 1))
        if not (w > 0).any(): continue
        p = np.cumsum(rpm / r) * pitch + rng.uniform(0, len(x)); s = lambda q: np.interp(p % len(q), np.arange(len(q)), q)
        out += np.sqrt(w) * (s(x) * gas + .55 * s(y) * (1 - gas))
    if whine:      # (its intake opens as the revs climb: the upper voices come forward, a scream near the red line. And two pairs of teeth, a fifth apart, and their overtone; louder with the revs and under load)
        top = sosfilt(butter(2, (900, 5200), 'band', fs=SR, output='sos'), out); out = out + top * np.clip((rpm / red - .5) / .45, 0, 1) ** 1.5 * gas * 3.2 * whine
        a = np.cumsum(rpm * pitch) / 60 / SR * 2 * math.pi; w = np.clip(rpm / red - .35, 0, 1) ** 1.3 * (.25 + .75 * gas); y = np.sin(a * 17) + .7 * np.sin(a * 25.5) + .35 * np.sin(a * 34 + .6 * np.sin(a * .5))
        out += y * w * whine * np.sqrt((out ** 2).mean())
    return out

def ear(path):
    a = np.array([[float(v) for v in l.split()] for l in open(path) if l[0] != '#']); eye, look = a[:, 1:4], a[:, 4:7]
    d = look - eye; d /= np.linalg.norm(d, axis=1, keepdims=True); r = np.cross(d, [0, 1.0, 0]); r /= np.linalg.norm(r, axis=1, keepdims=True)
    return int(a[0, 0]), eye, d, r

def from_there(x, at, eye, look, right, near, doppler):
    """`x` as it is heard from the camera: nearness, side, the way it takes to come."""
    n = len(x); f = np.arange(n) * FPS / SR; d = at - eye; far = np.linalg.norm(d, axis=1); side = (d * right).sum(1) / np.maximum(far, .5); ahead = (d * look).sum(1) / np.maximum(far, .5)
    up = lambda v: np.interp(f, np.arange(len(v)), v)
    late = up(gaussian_filter1d(far, 4)) / 343.0 * SR * doppler; y = np.interp(np.arange(n) - late, np.arange(n), x)
    dull = sosfilt(butter(1, 900, 'low', fs=SR, output='sos'), y); m = up(np.clip(far / 170.0, 0, 1)); y = y * (1 - m) + dull * m
    g = up(1 / (1 + (far / near) ** 1.45) * (1 - .18 * np.clip(-ahead, 0, 1))); s = up(gaussian_filter1d(side, 3)) * .8
    a = (s + 1) * math.pi / 4
    return np.stack([y * g * np.cos(a), y * g * np.sin(a)], 1) * 1.3

def noise(n, seed, lo, hi):
    return sosfilt(butter(2, (lo, hi), 'band', fs=SR, output='sos'), np.random.default_rng(seed).standard_normal(n + SR))[SR:]

def main(take, track, path, kind, *more):
    opt = dict(m.split('=') for m in more); first, eye, look, right = ear(path); N = len(eye); n = int(N / FPS * SR); F = np.arange(N) + first; f = np.arange(n) * FPS / SR
    up = lambda v: np.interp(f, np.arange(N), v); cars = {}; ground = {}
    for l in open(track):
        w = l.split()
        if w[0] == 'c': cars.setdefault(-1, []).append([float(w[1]), *map(float, w[2:5]), float(w[11])])
        elif w[0] == 'o': cars.setdefault(int(w[2]), []).append([float(w[1]), *map(float, w[3:7])])
    out = np.zeros((n, 2))
    for i, (k, rows) in enumerate(sorted(cars.items())):
        a = np.array(rows); at = np.stack([np.interp(F, a[:, 0], a[:, c]) for c in (1, 2, 3)], 1); v = np.interp(F, a[:, 0], a[:, 4])
        if np.linalg.norm(at - eye, axis=1).min() > 260: continue
        x = engine(kind, v, i + 1, [tuple(float(q) - (first if j < 2 else 0) for j, q in enumerate(g.split(','))) for g in opt.get('gear', '').split(':') if g], float(opt.get('whine', 0)), float(opt.get('pitch', 1))) if k < 0 else engine(kind, v, i + 1); out += from_there(x, at, eye, look, right, float(opt.get('near', 7.0)) if k < 0 else 7.0, .7) * (1.0 if k < 0 else .8)
        # the tyres: a hiss with the speed, a squeal when it corners hard
        h = np.gradient(np.unwrap(np.arctan2(*np.gradient(gaussian_filter1d(at, 6, axis=0), axis=0)[:, [0, 2]].T))) * FPS; pull = np.abs(gaussian_filter1d(h, 6)) * v
        roll = wav('assets/sounds/tyre_roll.wav'); roll = np.tile(roll, n // len(roll) + 1)[:n]; sq = wav('assets/sounds/tyre_squeal.wav'); sq = np.tile(sq, n // len(sq) + 1)[(i * 7000) % len(sq):][:n]; sq = np.pad(sq, (0, n - len(sq)))
        out += from_there(roll * up(np.clip(v / 45, 0, 1)) * .55 + sq * up(np.clip((pull - 13) / 9, 0, 1) * (v > 8)) * .16, at, eye, look, right, 5.0, .7)
    if 'bang' in opt:      # the driven car's flames, each with its crack
        x = np.zeros(n); a = np.array(cars[-1]); at = np.stack([np.interp(F, a[:, 0], a[:, c]) for c in (1, 2, 3)], 1)
        for i, q in enumerate(opt['bang'].split(':')):
            w, s = (float(v) for v in q.split(',')); j = int((w - first) / FPS * SR); m = int(.34 * SR); t = np.arange(m) / SR
            if j < 0 or j + m > n: continue
            z = noise(m, 400 + i, 160, 1500); z /= np.sqrt((z ** 2).mean()); y = noise(m, 500 + i, 1200, 6500); y /= np.sqrt((y ** 2).mean())
            x[j:j + m] += s ** 1.3 * np.minimum(1, t / .0012) * (z * np.exp(-t / .034) * 1.0 + y * np.exp(-t / .012) * .55 + np.sin(2 * math.pi * (95 * t - 60 * t * t)) * np.exp(-t / .06) * 1.5)
        out += from_there(x * 1.5, at, eye, look, right, 7.0, .7)
    if 'tunnel' in opt:      # between its walls: the sound and the noise of its thousand echoes, dying away over two seconds
        a, b = (float(q) for q in opt['tunnel'].split(',')); t = np.arange(int(2.2 * SR)) / SR; r = np.random.default_rng(5).standard_normal((len(t), 2)) * (np.exp(-t / .5) * np.minimum(1, t / .012))[:, None]
        h = .5 * r * np.exp(-t / .12)[:, None] + sosfilt(butter(2, (140, 2600), 'band', fs=SR, output='sos'), r, axis=0); h /= np.sqrt((h ** 2).sum(0)); inside = up(gaussian_filter1d(((F >= a) & (F <= b)).astype(float), 7))[:, None]
        out = out * (1 - .4 * inside) + .8 * np.stack([fftconvolve((out * inside)[:, c], h[:, c])[:n] for c in (0, 1)], 1)
    peak = np.percentile(np.abs(out), 99.7); out *= .42 / max(peak, 1e-6)
    # the wind of the camera's own flight, but not when it is a car's: over 25 m/s, and the more the faster
    v = np.linalg.norm(np.gradient(gaussian_filter1d(eye, 4, axis=0), axis=0), axis=1) * FPS; blow = np.clip((v - 25) / 150, 0, 1) ** .8
    if 'wind' in opt: blow = blow * float(opt['wind'])
    gust = up(1 + .25 * gaussian_filter1d(np.random.default_rng(8).standard_normal(N), 14) * 5)
    for c in (0, 1): out[:, c] += .30 * up(blow) * gust * (noise(n, 11 + c, 90, 420) * 1.6 + noise(n, 21 + c, 500, 2600) * up(blow) * .8)
    if 'water' in opt:      # <frame until it is heard>
        w = wav('assets/sounds/river_loop.wav'); w = np.tile(w, n // len(w) + 2); b = float(opt['water']); g = up(gaussian_filter1d((F < b).astype(float), 25) * np.interp(F, [first, first + 170], [.25, 1]))
        out += np.stack([w[:n], w[SR // 3:SR // 3 + n]], 1) * g[:, None] * .16
    lim = .7; p = np.abs(out); o = p > lim; out[o] = np.sign(out[o]) * (lim + .25 * np.tanh((p[o] - lim) / .25))
    wavfile.write(f'build/trshot/video/clips/{take}.wav', SR, out.astype(np.float32)); print(f'{take}.wav: {n / SR:.1f} s, {len(cars)} cars, level {20 * math.log10(np.sqrt((out ** 2).mean()) + 1e-9):.1f} dB')

if __name__ == '__main__': main(*sys.argv[1:])

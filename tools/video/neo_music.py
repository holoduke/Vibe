# Neo City's own music in the film (2026-12-30): eight bars of dark synthesizers at the score's 120 a minute, in D minor, ending on A so that the
# score's D major falls in after it. Made here from nothing (numpy), like the rest of the game's synthesized sounds.
#   python tools/video/neo_music.py      -> tools/video/neo.ogg: LEAD s of rising noise, 16 s of music, its echo dying away
# cut.py SCORE says where in the film it comes in (the first beat is LEAD s into the file).
import subprocess
import numpy as np
from scipy.signal import butter, fftconvolve, sosfilt

SR = 48000; STEP = .125; BAR = 16 * STEP; LEAD = 2.0; BARS = 8; TAIL = 3.5
N = int((LEAD + BARS * BAR + TAIL) * SR); rng = np.random.default_rng(29)
hz = lambda n: 440.0 * 2 ** ((n - 69) / 12)               # (midi note)
# the chords, a bar each: Dm Dm Bb C  Dm F Bb A: the bass's note, the chord's
CH = [(38, (50, 57, 62, 65, 72)), (38, (50, 57, 60, 65, 69)), (34, (46, 58, 62, 65, 69)), (36, (48, 55, 62, 64, 67)),
      (38, (50, 57, 62, 65, 72)), (41, (53, 57, 60, 64, 69)), (34, (46, 58, 62, 65, 74)), (33, (45, 57, 61, 64, 69))]


def saw(f, n, ph=0.0):
    """A sawtooth without the harsh mirror tones (its jumps rounded over a sample). f: hertz, a number or one a sample."""
    d = np.broadcast_to(np.asarray(f, float) / SR, (n,)); p = (ph + np.cumsum(d)) % 1.0; y = 2 * p - 1
    a = p < d; t = p[a] / d[a]; y[a] -= 2 * t - t * t - 1
    a = p > 1 - d; t = (p[a] - 1) / d[a]; y[a] -= t * t + 2 * t + 1
    return y


CUTS = np.geomspace(120, 15000, 9)
def sweep(x, cut, res=.25):
    """A low pass whose edge moves: between nine that stand still. cut: hertz, one a sample."""
    k = np.clip(np.log(np.asarray(cut) / CUTS[0]) / np.log(CUTS[1] / CUTS[0]), 0, len(CUTS) - 1.001); i = k.astype(int); w = k - i; y = np.zeros_like(x)
    for j in range(len(CUTS)):
        g = np.where(i == j, 1 - w, 0) + np.where(i + 1 == j, w, 0)
        if g.any(): y += g * (sosfilt(butter(4, CUTS[j], fs=SR, output='sos'), x) + res * sosfilt(butter(1, (CUTS[j] * .8, min(CUTS[j] * 1.25, SR * .49)), 'band', fs=SR, output='sos'), x))
    return y


def put(out, x, t, g=1.0, pan=0.0):
    i = int(round(t * SR)); x = x[:max(N - i, 0)]
    for c, q in ((0, 1 - max(pan, 0)), (1, 1 + min(pan, 0))): out[i:i + len(x), c] += x * g * q


def env(n, a, d):
    t = np.arange(n) / SR; return np.minimum(1, t / a) * np.exp(-np.maximum(t - a, 0) / d)


def noise(n): return rng.standard_normal(n)
def band(x, lo=None, hi=None, o=2):
    if lo and hi: return sosfilt(butter(o, (lo, hi), 'band', fs=SR, output='sos'), x, axis=0)
    return sosfilt(butter(o, lo or hi, 'high' if lo else 'low', fs=SR, output='sos'), x, axis=0)


def room(x, seconds, wet, lo=250, hi=9000):
    n = int(seconds * 1.6 * SR); h = noise((n, 2)) * np.exp(-np.arange(n) / SR / (seconds / 3))[:, None]; h = band(h, lo, hi); h /= np.sqrt((h ** 2).sum(0))
    return x + wet * np.stack([fftconvolve(x[:, c], h[:, c])[:len(x)] for c in (0, 1)], 1)


def pingpong(x, seconds, back=.46, wet=.5):
    y = x.copy(); d = int(seconds * SR); t = x.mean(1); g = wet
    for k in range(1, 7): y[k * d:, k % 2] += g * band(t, 300, 5200)[:len(x) - k * d]; g *= back
    return y


bass, pad, arp, lead, drums, air = (np.zeros((N, 2)) for _ in range(6)); beat0 = lambda bar, step=0.0: LEAD + bar * BAR + step * STEP
kicks = []
# ---- the bass: sixteenths that bounce between two octaves, each with a snap of its filter
ROLL = [0, 0, 12, 0, 0, 12, 0, 0, 12, 0, 0, 12, 0, 12, 7, 12]
for b, (root, _) in enumerate(CH):
    for s, o in enumerate(ROLL):
        n = int(.118 * SR); f = hz(root + o); t = np.arange(n) / SR; loud = 1.0 if s % 4 == 2 or s % 8 == 0 else .74
        x = .5 * saw(f * 1.004, n, .1) + .5 * saw(f * .996, n, .6) + .35 * np.sign(np.sin(2 * np.pi * f * .5 * t + .3))
        top = (900 + 260 * b) * (1.35 if s % 4 == 2 else 1.0)
        put(bass, sweep(x, 170 + top * np.exp(-t / .045), .5) * np.minimum(1, np.minimum(t / .002, (n / SR - t) / .012)), beat0(b, s), .50 * loud)
        put(bass, np.sin(2 * np.pi * hz(root) * t) * np.minimum(1, np.minimum(t / .004, (n / SR - t) / .012)), beat0(b, s), .30 * loud)      # (what one feels of it)
# ---- the brass: wide, slow to open
for b, (_, notes) in enumerate(CH):
    n = int((BAR + .55) * SR); t = np.arange(n) / SR; v = np.minimum(1, t / .22) * np.minimum(1, np.maximum(BAR + .5 - t, 0) / .5); bright = 420 + (900 + 330 * b) * (1 - np.exp(-t / .55)) * np.exp(-np.maximum(t - 1.2, 0) / .9)
    for c in (0, 1):
        x = np.zeros(n)
        for q in notes:
            for k in range(3): x += saw(hz(q) * 2 ** ((rng.uniform(-9, 9)) / 1200) * (1 + .0016 * np.sin(2 * np.pi * 4.7 * t + q)), n, rng.random())
        i = int(beat0(b) * SR); y = sweep(x, bright, .15) * v; pad[i:i + n, c] += .034 * y[:max(N - i, 0)]
# ---- glass drops that run up and down the chord (from the third bar)
UP = [0, 2, 4, 1, 3, 5, 2, 4, 6, 3, 5, 7, 4, 6, 3, 5]
for b, (_, notes) in enumerate(CH):
    L = sorted(set(notes[1:]) | {q + 12 for q in notes[1:]})
    for s in range(16):
        if b < 2 and (b == 0 or s % 2): continue
        n = int(.30 * SR); f = hz(L[UP[s] % len(L)] + 12); t = np.arange(n) / SR
        x = .6 * saw(f, n) + .4 * np.sign(np.sin(2 * np.pi * f * 1.003 * t)); put(arp, sweep(x, 500 + (2200 + 500 * b) * np.exp(-t / .07), .4) * env(n, .002, .085), beat0(b, s), .115 * (1 if s % 4 == 0 else .72), .55 * (-1) ** s)
# ---- the voice: a long line over the last four bars (step, note, steps)
LINE = [(0, 74, 6), (6, 77, 2), (8, 76, 4), (12, 72, 4), (16, 69, 6), (22, 72, 2), (24, 77, 6), (30, 76, 2), (32, 74, 8), (40, 82, 4), (44, 81, 4), (48, 81, 6), (54, 76, 2), (56, 73, 8)]
n = int(4 * BAR * SR); t = np.arange(n) / SR; f = np.zeros(n); v = np.zeros(n)
for s, q, l in LINE:
    i, j = int(s * STEP * SR), int((s + l) * STEP * SR); f[i:j] = np.log2(hz(q)); v[i:j] = np.minimum(1, np.minimum((np.arange(j - i) / SR + .02) / .03, (j - i - np.arange(j - i)) / SR / .05))
k = int(.045 * SR); f = np.convolve(np.pad(f, (k, 0), 'edge'), np.ones(k) / k, 'valid')[:n]; f = 2 ** f * (1 + .005 * np.sin(2 * np.pi * 5.4 * t) * np.clip((t % .75) / .4, 0, 1))
x = sum(saw(f * 2 ** (c / 1200), n, p) for c, p in ((-8, .1), (0, .5), (7, .8))) / 3; x = sweep(x, 1500 + 1900 * v, .3) * v; put(lead, x, beat0(4), .20)
# ---- the drums
def kick():
    n = int(.34 * SR); t = np.arange(n) / SR; return np.tanh(1.7 * np.sin(2 * np.pi * (47 * t + 118 * .032 * (1 - np.exp(-t / .032)))) * np.exp(-t / .13)) + .25 * band(noise(n), 2500) * np.exp(-t / .004)
def snare():      # (a big hall behind it, shut off)
    n = int(.42 * SR); t = np.arange(n) / SR; hall = band(noise(n), 500, 7000) * np.where(t < .23, .55, .55 * np.exp(-(t - .23) / .015)) * np.minimum(1, t / .006)
    return .8 * np.sin(2 * np.pi * (186 * t + 40 * .02 * (1 - np.exp(-t / .02)))) * np.exp(-t / .07) + .8 * band(noise(n), 1400) * np.exp(-t / .055) + hall
def hat(d): n = int(d * 6 * SR); return band(noise(n), 7600, o=4) * np.exp(-np.arange(n) / SR / d)
def crash(): n = int(2.2 * SR); return band(noise(n), 3800) * np.exp(-np.arange(n) / SR / .55)
def tom(q): n = int(.36 * SR); t = np.arange(n) / SR; f = hz(q); return np.sin(2 * np.pi * (f * t + f * .5 * .05 * (1 - np.exp(-t / .05)))) * np.exp(-t / .12) + .1 * band(noise(n), 900, 5000) * np.exp(-t / .03)
for b in range(BARS):
    for s in range(0, 16, 4):
        if b == BARS - 1 and s >= 12: continue
        put(drums, kick(), beat0(b, s), .86); kicks.append(beat0(b, s))
    if b >= 1:
        for s in (4, 12):
            if b == BARS - 1 and s == 12: continue
            put(drums, snare(), beat0(b, s), .60)
    for s in range(16):
        if b >= 2 or s % 4 == 2: put(drums, hat(.05 if s % 4 == 2 else .018), beat0(b, s), .34 if s % 4 == 2 else .17 + .06 * rng.random(), .25 * (-1) ** s)
for b in (0, 2, 4, 6): put(drums, crash(), beat0(b), .34, .2 * (-1) ** (b // 2))
for i, (s, q) in enumerate(((12, 57), (12.5, 57), (13, 53), (13.5, 53), (14, 48), (14.5, 48), (15, 43), (15.5, 43))): put(drums, tom(q), beat0(7, s), .5 + .03 * i, .6 - .17 * i)
# ---- what comes before the first beat and before the end: air that rises; and the blow it ends in
for at, l, g in ((0.0, LEAD, .30), (LEAD + 7 * BAR, BAR, .24)):
    n = int(l * SR); t = np.arange(n) / n; f = 260 * (34 ** t)
    for c in (0, 1): i = int(at * SR); air[i:i + n, c] += g * t ** 2.2 * (sweep(noise(n), f, .2) - sweep(noise(n), f * .45, 0))
    put(air, t ** 2 * sweep(saw(hz(38) * 2 ** (2 * t), n), 200 + f * .6), at, .10)
n = int(1.6 * SR); t = np.arange(n) / SR; put(air, np.sin(2 * np.pi * (31 * t + 60 * .12 * (1 - np.exp(-t / .12)))) * np.exp(-t / .5), LEAD, .60)
# ---- together: everything but the drums gives way to each kick
t = np.arange(N) / SR; way = np.ones(N)
for k in kicks: i = int(k * SR); way[i:] = np.minimum(way[i:], 1 - .72 * np.exp(-(t[i:] - k) / .085))
bass *= .60; pad *= 1.9; arp *= 6.5; lead *= 3.0; drums *= .50; air *= .8      # (balanced by measure: the lowest octaves hold two thirds of it, as in the score)
mix = room(bass * way[:, None], .6, .05) + room(pad * (.35 + .65 * way)[:, None], 2.8, .55) + room(pingpong(arp, 3 * STEP) * way[:, None], 2.0, .35) + room(pingpong(lead, 3 * STEP, .4, .35), 2.6, .40) + room(drums, 1.1, .09) + room(air, 2.6, .5)
mix = band(mix, 28); mix = np.tanh(.95 * mix); end = int((LEAD + BARS * BAR) * SR); mix[end:] *= np.exp(-np.arange(N - end) / SR / .8)[:, None] * np.minimum(1, (N - np.arange(end, N)) / (.3 * SR))[:, None]
subprocess.run(['ffmpeg', '-nostdin', '-v', 'fatal', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '2', '-i', '-', '-c:a', 'libvorbis', '-q:a', '6', 'tools/video/neo.ogg'], input=mix.astype(np.float32).tobytes(), check=True)
for name, x in dict(bass=bass, pad=pad, arp=arp, lead=lead, drums=drums, air=air, mix=mix).items(): y = x[int(LEAD * SR):end]; print('%-6s %6.1f dB, peak %.2f' % (name, 10 * np.log10((y ** 2).mean() + 1e-12), np.abs(x).max()))

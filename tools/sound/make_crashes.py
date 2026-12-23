# The car's crash sounds (2026-12-23): layered from real recordings of struck, bent and dragged sheet metal.
#   python tools/sound/make_crashes.py <folder of recordings> [out folder]        (numpy, scipy, ffmpeg on PATH)
# The recordings (CC0; assets/sounds/crash/LICENSE.md says where from): dull_metal_collision_*, wobble_*, metal_grit_*,
# rapid_clangs_*, bing / bong / clink / thud, crash.ogg - any wav or ogg below the folder.
# Writes assets/sounds/crash/: light_1..8, mid_1..8, heavy_1..8 (picked by speed: engine/crash_bank.h), knock_1..6, scrape_1..4.
# A crash is, in this order: THE BLOW (a falling thump and a big slack hit played slow), THE CRUMPLE (hits and buckling
# sheets at many pitches, dense at first), GRIT under it, GLASS (more often the harder), and WHAT FALLS after it.
import sys, os, glob, subprocess, tempfile
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt, resample_poly
SR = 48000
src = sys.argv[1]; out = sys.argv[2] if len(sys.argv) > 2 else 'assets/sounds/crash'
os.makedirs(out, exist_ok=True)

def load(p):
    t = tempfile.mktemp(suffix='.wav')
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', p, '-ac', '1', '-ar', str(SR), '-c:a', 'pcm_f32le', t], check=True)
    x = wavfile.read(t)[1].astype(np.float64); os.remove(t)
    k = np.nonzero(np.abs(x) > 0.02 * np.abs(x).max())[0]
    x = x[max(0, k[0] - 40):]
    return x / np.abs(x).max()

S = {}
for p in sorted(glob.glob(os.path.join(src, '**', '*.*'), recursive=True)):
    if p.lower().endswith(('.wav', '.ogg')): S[os.path.basename(p).split('_44k')[0].split('.')[0]] = load(p)
have = lambda *n: [k for k in S if k.startswith(n)]
HITS, SHEETS, GRIT = have('dull_', 'thud', 'crash'), have('wobble'), have('metal_grit')
SMALL = have('clink', 'bing', 'dull_metal_collision_01', 'dull_metal_collision_03', 'dull_metal_collision_09')
GLASS = [load('assets/sounds/' + n + '.wav') for n in ('glass_shatter', 'glass_crack_1', 'glass_crack_2')]

def at_pitch(x, k):                       # played k times as fast
    n = int(len(x) / k); return np.interp(np.arange(n) * k, np.arange(len(x)), x)
def filt(x, kind, hz, order=2): return sosfilt(butter(order, hz, kind, fs=SR, output='sos'), x)
def put(o, x, t, a):
    i = int(t * SR); n = min(len(x), len(o) - i)
    if n > 0: o[i:i + n] += a * x[:n]
def fade(x, tau): return x * np.exp(-np.arange(len(x)) / (tau * SR))
def thump(r, f0, f1, tau):
    t = np.arange(int(tau * 7 * SR)) / SR
    f = f1 + (f0 - f1) * np.exp(-t / 0.03)
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / tau) * np.minimum(1, t / 0.001)

def finish(o, peak, drive, name, bright=0.0):
    o = filt(o, 'highpass', 32); o = o + bright * filt(o, 'highpass', 700, 1)       # (the sheet over the thump)
    o = np.tanh(o / np.abs(o).max() * drive) / np.tanh(drive)
    # out of doors: the ground and one far wall, faint
    e = np.copy(o); put(e, filt(o, 'lowpass', 2600), 0.021, 0.16); put(e, filt(o, 'lowpass', 1200), 0.087, 0.08)
    n = int(0.12 * SR); e[-n:] *= np.linspace(1, 0, n) ** 2
    e *= peak / np.abs(e).max()
    t = tempfile.mktemp(suffix='.wav'); wavfile.write(t, SR, (e * 32767).astype(np.int16))
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', t, '-c:a', 'libvorbis', '-q:a', '6', os.path.join(out, name + '.ogg')], check=True)
    os.remove(t)

def crash(r, hard):                       # hard: 0 light, 1 mid, 2 heavy
    o = np.zeros(int((1.3, 2.0, 2.9)[hard] * r.uniform(0.9, 1.15) * SR))
    # each has a character of its own: how deep, how much sheet, how much grit
    deep, sheet, grit = r.uniform(0.6, 1.0), r.uniform(0.3, 1.0), r.uniform(0.2, 1.0)
    put(o, thump(r, r.uniform(110, 170), r.uniform(38, 62), (0.05, 0.08, 0.13)[hard]), 0, (0.7, 1.0, 1.35)[hard] * deep)
    big = S[r.choice(HITS)]
    put(o, filt(at_pitch(big, r.uniform(0.38, 0.6)), 'lowpass', r.uniform(1500, 3500)), 0, (0.8, 1.0, 1.2)[hard])
    put(o, S[r.choice(HITS)] if hard == 0 else at_pitch(S[r.choice(HITS)], r.uniform(0.6, 0.85)), r.uniform(0, 0.012), 0.7)
    span = (0.16, 0.34, 0.62)[hard] * r.uniform(0.8, 1.3)
    for _ in range(int((5, 11, 20)[hard] * r.uniform(0.8, 1.25))):
        t = span * r.random() ** 1.7
        x = S[r.choice(SHEETS if r.random() < 0.55 * sheet + 0.1 else HITS)]
        x = fade(at_pitch(x, r.uniform(0.5, 1.15)), r.uniform(0.05, 0.22))
        put(o, x, t, r.uniform(0.22, 0.6) * (1 - 0.6 * t / span))
    g = fade(at_pitch(S[r.choice(GRIT)], r.uniform(0.55, 0.95)), span * 0.9)
    put(o, filt(g, 'highpass', 250), r.uniform(0.01, 0.05), grit * (0.25, 0.4, 0.55)[hard])
    if hard == 2 and r.random() < 0.6:    # a second blow: the car comes round, or down
        t = r.uniform(0.35, 0.8)
        put(o, thump(r, 95, 48, 0.08), t, 0.6); put(o, at_pitch(S[r.choice(HITS)], r.uniform(0.45, 0.7)), t, 0.65)
    if r.random() < (0.15, 0.6, 0.85)[hard]:
        x = GLASS[0] if hard and r.random() < 0.75 else GLASS[int(r.integers(1, 3))]
        put(o, filt(at_pitch(x, r.uniform(0.85, 1.2)), 'highpass', 900), r.uniform(0.02, 0.12), (0.18, 0.28, 0.36)[hard])
    for _ in range(int(r.integers(*((0, 3), (2, 5), (4, 9))[hard]))):   # bits that land and roll
        t = span + r.uniform(0.1, 0.8) * (len(o) / SR - span)
        put(o, fade(at_pitch(S[r.choice(SMALL)], r.uniform(0.6, 1.3)), 0.12), t, r.uniform(0.05, 0.17))
    return o

for h, name in enumerate(('light', 'mid', 'heavy')):
    for i in range(8): finish(crash(np.random.default_rng(7100 + 100 * h + i), h), 0.93, (1.3, 1.7, 2.2)[h], f'{name}_{i + 1}', (0.8, 1.6, 2.6)[h])
for i in range(6):
    r = np.random.default_rng(7500 + i); o = np.zeros(int(0.55 * SR))
    put(o, thump(r, 130, r.uniform(60, 85), 0.035), 0, 0.7)
    put(o, fade(filt(at_pitch(S[r.choice(HITS)], r.uniform(0.5, 0.8)), 'lowpass', 2800), 0.12), 0, 0.9)
    if i % 2: put(o, fade(at_pitch(S[r.choice(SHEETS)], r.uniform(0.6, 0.9)), 0.1), 0.02, 0.35)
    finish(o, 0.75, 1.1, f'knock_{i + 1}')
for i in range(4):                        # dragged metal, 0.6 s under a Hann window: played again every 0.3 s it adds up to an even sound
    r = np.random.default_rng(7600 + i); n = int(0.6 * SR)
    x = at_pitch(S[GRIT[i % len(GRIT)]], r.uniform(0.55, 0.9)); k = int(r.uniform(0.1, 0.5) * max(1, len(x) - n)); x = np.resize(x[k:], n)
    x = filt(x, 'highpass', 180); x = x / np.maximum(np.sqrt(np.convolve(x * x, np.ones(2400) / 2400, 'same')), 1e-3) * 0.25   # (even: no blow stands out)
    e = np.tanh(x) * np.hanning(n); e *= 0.7 / np.abs(e).max()
    t = tempfile.mktemp(suffix='.wav'); wavfile.write(t, SR, (e * 32767).astype(np.int16))
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', t, '-c:a', 'libvorbis', '-q:a', '6', os.path.join(out, f'scrape_{i + 1}.ogg')], check=True); os.remove(t)

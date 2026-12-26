# The car's crash sounds (2026-12-26, second make): real car crashes, slammed bonnets and boots, crushed car bodies.
#   python tools/sound/make_crashes.py <folder of recordings> [out folder]        (numpy, scipy, ffmpeg on PATH)
#   python tools/sound/make_crashes.py --fetch <folder of recordings>             gets them first (public preview files, no login)
# The recordings are the table SOURCES (page: https://freesound.org/s/<number>/); credits in assets/sounds/crash/LICENSE.md.
# They stay out of the repository.
# Writes assets/sounds/crash/: light_1..8, mid_1..8, heavy_1..8 (picked by speed: engine/crash_bank.h), knock_1..6, scrape_1..4.
#
# The first make was layered from struck pipes and plates and sounded like BOTTLES: a few long narrow tones, single bits that
# clink at the end, glass as separate notes. A car is damped sheet: a crash is broadband, dense and short. So here:
#   BLOW     a recorded crash or slam as it is, plus a modelled thump under 120 Hz
#   CRUMPLE  crushed bodywork, whole and cut into many short grains, thinning out within 0.2 .. 0.6 s
#   PLASTIC  bumper and lamp housings cracking; GLASS only for mid and heavy, a faint hiss of crumbs, never a note
#   TAIL     scraping to a stop and rubbish settling, short and quiet for light (without it: a slammed door); no single piece that rings
#   DE-RING  what still stands out of its neighbours as a tone for longer than 0.1 s is taken down to them
import sys, os, re, subprocess, tempfile, urllib.request
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt, stft, istft
from scipy.ndimage import uniform_filter1d
SR = 48000
SOURCES = {   # number: (what is taken from it)
    346299: 'two cars collide, outside', 346300: 'the same crash, inside', 449062: 'a car hit from behind, inside',
    746501: 'car and motorcycle collide in a street', 751198: 'a passing car hits a road sign',
    675850: 'side swipes and metal crashes', 675256: 'car crashes into a metal sign', 675849: 'two cars crash',
    487143: 'large metal vehicle crashes', 438335: 'truck crashes into a car', 675480: 'car body crushed by a machine',
    329516: 'bonnet slammed in a car park', 636499: 'bonnet closing', 86236: 'bonnet slammed', 643124: 'bonnet closing',
    271555: 'car door', 276271: 'car door', 23085: 'car door', 154751: 'car door', 340539: 'car door hit', 433591: 'car boot', 404297: 'old boot',
    798843: 'an empty car body struck by hand', 859154: 'metal dropped in a skip', 573581: 'rubbish thrown in a skip',
    321486: 'plastic crunch', 869580: 'plastic snapped', 504585: 'plastic parts breaking', 688307: 'plastic snapping', 385940: 'plastic hit',
    877216: 'headlamp smashed', 452647: 'oil drum dragged over concrete', 453367: 'sheet metal dragged over a floor',
}
UA = {'User-Agent': 'Mozilla/5.0'}

def fetch(folder):
    for k in SOURCES:
        p = os.path.join(folder, f'fs{k}', 'p.mp3')
        if os.path.exists(p): continue
        os.makedirs(os.path.dirname(p), exist_ok=True)
        page = urllib.request.urlopen(urllib.request.Request(f'https://freesound.org/s/{k}/', headers=UA)).read().decode('utf8', 'replace')
        u = re.search(r'https://cdn\.freesound\.org/previews/\d+/%d_\d+-[hl]q\.mp3' % k, page)[0].replace('-lq', '-hq')
        open(p, 'wb').write(urllib.request.urlopen(urllib.request.Request(u, headers=UA)).read()); print('got', k)

args = sys.argv[1:]
if args[0] == '--fetch': args = args[1:]; fetch(args[0])
src = args[0]; out = args[1] if len(args) > 1 else 'assets/sounds/crash'
os.makedirs(out, exist_ok=True)

_cache = {}
def load(k):
    if k not in _cache:
        r = subprocess.run(['ffmpeg', '-v', 'error', '-i', os.path.join(src, f'fs{k}', 'p.mp3'), '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True)
        _cache[k] = np.frombuffer(r.stdout, np.float32).astype(np.float64)
    return _cache[k]

def filt(x, kind, hz, order=2): return sosfilt(butter(order, hz, kind, fs=SR, output='sos'), x)
def at_pitch(x, k):                       # played k times as fast
    if k > 1: x = filt(x, 'lowpass', 0.45 * SR / k, 4)
    n = int(len(x) / k); return np.interp(np.arange(n) * k, np.arange(len(x)), x)
def loud(x, ms=30): n = min(len(x), int(ms * SR / 1000)); return np.sqrt(np.convolve(x * x, np.ones(n) / n, 'valid').max() + 1e-12)
def put(o, x, t, a):
    i = int(t * SR); n = min(len(x), len(o) - i)
    if n > 0: o[i:i + n] += a * x[:n]
def edges(x, a, b):                       # faded in over a s, out over b s
    na, nb = max(1, int(a * SR)), max(1, int(min(b, len(x) / SR * 0.8) * SR)); x = np.copy(x)
    x[:na] *= np.linspace(0, 1, na); x[-nb:] *= np.cos(np.linspace(0, np.pi / 2, nb)) ** 2; return x

def dering(x, ms=100, over=2.5):          # a tone = a bin that stands over its neighbours for longer than `ms`: down to them
    N, H = 2048, 256
    f, _, Z = stft(x, SR, nperseg=N, noverlap=N - H, boundary='zeros'); P = np.abs(Z) ** 2 + 1e-14
    P = uniform_filter1d(P, 11, axis=1); lf = np.log2(np.maximum(f, 20)); g = np.ones_like(P)
    M = np.empty_like(P)                  # the neighbours' level: the median over +-1/3 octave (at least 5 bins)
    for i in range(len(f)):
        w = max(3, int(i * 0.26)); M[i] = np.median(P[max(0, i - w):i + w + 1:max(1, w // 12)], 0)
    hot = P > over * M; need = max(1, int(ms / 1000 * SR / H))
    for i in range(5, len(f)):
        h = np.concatenate([[0], hot[i].astype(int), [0]]); d = np.diff(h); a, b = np.nonzero(d == 1)[0], np.nonzero(d == -1)[0]
        for s, e in zip(a, b):
            if e - s >= need: g[i, s:e] = np.sqrt(np.minimum(1, 1.2 * M[i, s:e] / P[i, s:e]))
    g = uniform_filter1d(np.minimum(g, np.minimum(np.roll(g, 1, 0), np.roll(g, -1, 0)) ** 0.5), 3, axis=1)
    y = istft(Z * g, SR, nperseg=N, noverlap=N - H, boundary=True)[1]
    y = np.pad(y, (0, max(0, len(x) - len(y))))[:len(x)]; return y

def hit(k, t, dur, pitch=1.0, tau=0.0):   # a recorded blow: from its first real sample, as loud as 1
    x = load(k)[max(0, int(t * SR)):int((t + dur) * SR)]; pk = np.abs(x).max(); i = np.nonzero(np.abs(x) > 0.18 * pk)[0][0]
    x = at_pitch(x[max(0, i - 120):], pitch); x = edges(x, 0.0015, 0.35 * len(x) / SR)
    if tau: x = x * np.exp(-np.maximum(0, np.arange(len(x)) / SR - 0.03) / tau)
    return x / loud(x)
def bed(k, t, dur, pitch=1.0, tau=0.3):   # crushing metal out of the middle of a recording: starts at once, dies away
    x = at_pitch(load(k)[int(t * SR):int((t + dur * pitch) * SR)], pitch); x = edges(x, 0.003, 0.3 * dur); x = x / loud(x, 60)
    return x * np.exp(-np.arange(len(x)) / SR / tau)

def thump(r, f0, f1, tau):                # the mass: a falling tone with a rough edge, over within three cycles
    t = np.arange(int(tau * 6 * SR)) / SR; f = f1 + (f0 - f1) * np.exp(-t / 0.025)
    n = filt(r.standard_normal(len(t)), 'lowpass', 130, 2); n /= np.abs(n).max()
    return (0.75 * np.sin(2 * np.pi * np.cumsum(f) / SR) + 0.6 * n) * np.exp(-t / tau) * np.minimum(1, t / 0.002)

BEDS = [(675850, 0.0, 2.2), (675850, 6.5, 2.4), (675480, 5.9, 0.9), (675256, 6.35, 1.6), (487143, 8.0, 3.0), (487143, 16.6, 3.2), (675849, 6.4, 1.8), (346299, 3.62, 0.45), (449062, 0.65, 0.45)]
PLASTIC = [(321486, 0.18, 0.39), (869580, 0.03, 0.3), (504585, 20.62, 0.3), (504585, 24.0, 0.32), (504585, 22.2, 0.3), (688307, 6.45, 0.3), (688307, 6.85, 0.25), (385940, 0.1, 0.35)]

def crumple(r, span, n, pool):            # buckling sheet: many short pieces, dense at first, none of them alone
    o = np.zeros(int((span + 0.35) * SR))
    for _ in range(n):
        k, t0, d = BEDS[pool[int(r.integers(len(pool)))]]; ln = r.uniform(0.025, 0.11); p = r.uniform(0.7, 1.35)
        x = load(k)[int((t0 + r.uniform(0, d - ln * p)) * SR):][:int(ln * p * SR)]; x = at_pitch(x, p); x = x / loud(x, 20)
        x *= np.minimum(1, np.arange(len(x)) / 48) * np.exp(-np.arange(len(x)) / SR / r.uniform(0.012, 0.045))
        t = span * r.random() ** 1.8; put(o, edges(x, 0.0005, 0.01), t, r.uniform(0.3, 1.0) * (1 - 0.75 * t / span))
    return o / loud(o)
def crumbs(r, span):                      # tempered glass: hundreds of grains, a hiss with a rough surface
    n = int((span + 0.1) * SR); o = np.zeros(n)     # (thins out to nothing: cut off at the end it was heard as a gate)
    for _ in range(int(900 * span)):
        i = int(r.exponential(span * 0.35) % span * SR); m = int(r.uniform(0.0006, 0.003) * SR); put(o, r.standard_normal(m) * np.hanning(m), i / SR, r.uniform(0.2, 1) ** 2)
    o = edges(filt(filt(o, 'highpass', 3800), 'lowpass', 11000, 1), 0.0005, 0.75 * n / SR); o *= np.linspace(1, 0, n); return o / loud(o)

def tone(x, hz, db):                      # a broad lift, an octave to each side: the size and the place of the panel that was hit
    return x + (10 ** (db / 20) - 1) * filt(x, 'bandpass', [hz * 0.55, min(hz * 1.8, 20000)], 1)
def finish(o, name, length, peak, level, drive_max, bright=0.0):   # level: the loudest 50 ms, dB, as in the first make
    o = filt(o, 'highpass', 30); o = o + bright * filt(o, 'highpass', 900, 1); o = dering(dering(o)); on = np.nonzero(np.abs(o) > 0.1 * np.abs(o).max())[0][0]; o = o[max(0, on - 96):]
    o = np.pad(o, (0, max(0, int(length * SR) - len(o))))[:int(length * SR)]
    e = np.copy(o); put(e, filt(o, 'lowpass', 2200), 0.019, 0.13); put(e, filt(o, 'lowpass', 1100), 0.083, 0.07)   # the ground and one far wall
    lim = lambda d: (lambda y: y * peak / np.abs(y).max())(np.tanh(e / np.abs(e).max() * d))
    lo, hi = 0.3, drive_max
    for _ in range(14):
        d = (lo * hi) ** 0.5
        if 20 * np.log10(loud(lim(d), 50)) < level: lo = d
        else: hi = d
    y = dering(lim(lo)); y *= peak / np.abs(y).max(); n = int(0.3 * length * SR); y[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2; write(y, name)
def write(y, name):
    t = tempfile.mktemp(suffix='.wav'); wavfile.write(t, SR, (np.clip(y, -1, 1) * 32767).astype(np.int16))
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', t, '-c:a', 'libvorbis', '-q:a', '6', os.path.join(out, name + '.ogg')], check=True); os.remove(t)

# Each crash by hand, so that no two share their blow. blow / body / tail: (recording, from s, length s, pitch, gain, at s, decay s)
# second: another blow later (same fields). more: thump (gain, from Hz, to Hz, decay), crumple (gain, span, grains, which beds), plastic (gain, which, at), glass gain, eq (lift at Hz, dB), length
LIGHT = [
 dict(blow=[(271555, 0.58, 0.5, 0.85, 1.0, 0, 0.10)], body=[(346300, 3.62, 0.4, 1.15, 0.45, 0.004, 0.16)], th=(0.8, 120, 62, .05), cr=(0.40, 0.14, 26, (0, 5)), pl=(0.40, 0, 0.012), tail=(675256, 7.2, 1.0, 1.1, 0.42, 0.11, 0.24), eq=(500, 5), n=1.26),
 dict(blow=[(636499, 1.68, 0.6, 1.05, 1.0, 0, 0.12)], body=[(449062, 0.62, 0.35, 1.25, 0.5, 0.006, 0.09)], th=(0.6, 140, 70, .04), cr=(0.60, 0.20, 34, (2, 6)), pl=(0.35, 2, 0.030), second=(154751, 1.45, 0.4, 0.8, 0.6, 0.23, 0.08), tail=(573581, 9.9, 1.0, 1.1, 0.34, 0.20, 0.24), eq=(260, 4), n=1.25),
 dict(blow=[(346299, 3.64, 0.60, 1.25, 1.0, 0, 0.12)], body=[(433591, 4.30, 0.5, 1.3, 0.8, 0, 0.10)], th=(0.5, 130, 66, .04), cr=(0.30, 0.11, 20, (3, 7)), pl=(0.70, 1, 0.020), tail=(675480, 5.95, 0.9, 1.2, 0.40, 0.11, 0.24), eq=(2600, 5), n=1.26),
 dict(blow=[(86236, 1.02, 0.5, 0.8, 1.0, 0, 0.08), (340539, 0.08, 0.3, 0.8, 0.7, 0.055, 0.08)], body=[], th=(0.8, 110, 58, .05), cr=(0.60, 0.30, 50, (1, 4)), pl=(0.45, 5, 0.040), tail=(675850, 7.0, 0.9, 1.1, 0.28, 0.16, 0.25), eq=(1100, 5), n=1.22),
 dict(blow=[(23085, 1.46, 0.5, 0.8, 1.0, 0, 0.11)], body=[(746501, 18.18, 0.35, 1.1, 0.6, 0.003, 0.10)], th=(0.6, 125, 64, .045), cr=(0.70, 0.36, 60, (5, 3)), pl=(0.70, 3, 0.10), tail=(487143, 9.5, 1.0, 1.1, 0.26, 0.24, 0.22), eq=(1700, 4), n=1.32),
 dict(blow=[(404297, 0.18, 0.5, 1.0, 1.0, 0, 0.10), (276271, 0.02, 0.4, 0.9, 0.7, 0.085, 0.09)], body=[], th=(0.5, 105, 56, .05), cr=(0.55, 0.22, 40, (0, 2)), pl=(0.35, 7, 0.0), second=(271555, 1.71, 0.4, 0.75, 0.5, 0.36, 0.08), tail=(675850, 8.0, 0.9, 1.0, 0.24, 0.30, 0.24), eq=(180, 4), n=1.40),
 dict(blow=[(449062, 0.62, 0.45, 0.95, 1.0, 0, 0.15)], body=[(643124, 2.97, 0.4, 0.9, 0.7, 0.012, 0.08)], th=(0.4, 135, 72, .04), cr=(0.45, 0.12, 24, (1, 8)), pl=(0.60, 4, 0.025), tail=(675849, 7.3, 0.9, 1.1, 0.46, 0.12, 0.26), eq=(3200, 5), n=1.30),
 dict(blow=[(859154, 0.0, 0.4, 1.3, 1.0, 0, 0.08)], body=[(154751, 1.45, 0.4, 0.9, 0.7, 0.0, 0.09)], th=(0.6, 115, 60, .05), cr=(0.65, 0.42, 60, (4, 6)), pl=(0.40, 6, 0.050), tail=(452647, 2.8, 0.8, 1.0, 0.25, 0.30, 0.25), eq=(700, 5), n=1.32),
]
MID = [
 dict(blow=[(346299, 3.64, 0.9, 1.0, 1.0, 0, 0.35)], body=[(675850, 40.15, 1.0, 1.0, 0.55, 0.02, 0.22)], th=(0.9, 115, 52, .07), cr=(0.45, 0.30, 60, (0, 5, 7)), pl=(0.35, 0, 0.03), gl=0.05, tail=(675850, 6.6, 1.2, 0.9, 0.16, 0.35, 0.35), eq=(900, 3), n=2.15),
 dict(blow=[(746501, 18.18, 1.4, 1.0, 1.0, 0, 0.30), (329516, 0.24, 0.6, 0.85, 0.8, 0.0, 0.12)], body=[], th=(0.9, 125, 56, .07), cr=(0.40, 0.36, 60, (3, 6)), pl=(0.40, 1, 0.05), gl=0.07, tail=(675256, 7.2, 1.0, 1.0, 0.14, 0.45, 0.30), eq=(2400, 3), n=2.05),
 dict(blow=[(449062, 0.62, 0.9, 1.0, 1.0, 0, 0.30)], body=[(675256, 6.32, 0.9, 1.1, 0.7, 0.0, 0.22)], th=(0.4, 110, 50, .06), cr=(0.55, 0.28, 60, (1, 4)), pl=(0.45, 3, 0.02), gl=0.05, tail=(487143, 9.5, 1.2, 1.0, 0.12, 0.30, 0.35), eq=(300, 4), n=2.05),
 dict(blow=[(859154, 0.0, 0.8, 0.95, 1.0, 0, 0.18), (86236, 1.02, 0.5, 0.65, 0.7, 0.03, 0.10)], body=[(487143, 7.98, 0.8, 1.0, 0.65, 0.01, 0.25)], th=(0.7, 120, 54, .07), cr=(0.40, 0.33, 55, (2, 5)), pl=(0.40, 4, 0.06), gl=0.0, tail=(452647, 1.45, 1.0, 1.0, 0.14, 0.40, 0.30), eq=(600, 4), n=1.95),
 dict(blow=[(346300, 3.62, 0.8, 1.0, 1.0, 0, 0.18), (675850, 42.86, 0.9, 1.05, 0.8, 0.0, 0.20)], body=[], th=(0.4, 130, 58, .06), cr=(0.60, 0.40, 70, (6, 3)), pl=(0.40, 2, 0.04), gl=0.05, tail=(675849, 7.3, 0.9, 0.9, 0.16, 0.42, 0.28), eq=(200, 4), n=2.03),
 dict(blow=[(636499, 1.68, 0.6, 0.7, 1.0, 0, 0.14), (346299, 3.64, 0.6, 0.8, 1.0, 0.09, 0.20)], body=[(675480, 5.95, 0.8, 0.9, 0.35, 0.09, 0.22)], th=(0.9, 112, 48, .07), cr=(0.40, 0.42, 60, (2, 7)), pl=(0.45, 5, 0.02), gl=0.06, tail=(573581, 9.9, 1.2, 1.0, 0.16, 0.45, 0.35), eq=(1300, 3), n=1.83),
 dict(blow=[(329516, 0.24, 0.8, 0.7, 1.0, 0, 0.15), (751198, 15.9, 0.9, 0.9, 0.35, 0.0, 0.25)], body=[(675849, 6.42, 0.8, 1.1, 0.7, 0.01, 0.22)], th=(0.8, 118, 55, .07), cr=(0.50, 0.25, 55, (0, 1)), pl=(0.55, 6, 0.03), gl=0.0, tail=(675850, 8.0, 1.0, 1.0, 0.14, 0.35, 0.30), eq=(3000, 4), n=1.98),
 dict(blow=[(449062, 0.62, 0.5, 0.8, 1.0, 0, 0.16), (746501, 18.18, 1.2, 0.8, 0.9, 0.06, 0.28)], body=[], th=(0.5, 108, 50, .07), cr=(0.50, 0.38, 65, (4, 5)), pl=(0.35, 7, 0.05), gl=0.06, tail=(453367, 7.0, 0.6, 0.8, 0.12, 0.45, 0.30), eq=(400, 3), n=1.94),
]
HEAVY = [
 dict(blow=[(346299, 3.64, 1.9, 0.92, 1.0, 0, 0.60)], body=[(675256, 6.32, 1.8, 0.9, 0.65, 0.03, 0.40), (329516, 0.24, 0.7, 0.6, 0.6, 0, 0.15)], th=(1.1, 110, 44, .11), cr=(0.45, 0.50, 110, (0, 4, 7)), pl=(0.35, 0, 0.05), gl=0.07, tail=(675850, 6.6, 2.0, 0.85, 0.20, 0.55, 0.60), eq=(1500, 3), n=2.80),
 dict(blow=[(746501, 18.18, 1.6, 0.85, 1.0, 0, 0.50), (346300, 3.62, 0.6, 0.8, 1.0, 0, 0.16)], body=[(487143, 16.6, 1.6, 0.9, 0.5, 0.02, 0.40)], th=(0.9, 120, 47, .10), cr=(0.45, 0.55, 110, (3, 5)), pl=(0.35, 3, 0.04), gl=0.09, tail=(573581, 9.3, 2.2, 1.0, 0.22, 0.60, 0.60), eq=(700, 3), n=3.20, second=(449062, 0.62, 0.7, 0.75, 0.55, 0.62, 0.16)),
 dict(blow=[(449062, 0.62, 1.2, 0.85, 1.0, 0, 0.40)], body=[(675850, 0.0, 2.0, 0.95, 0.65, 0.01, 0.45)], th=(0.6, 105, 45, .10), cr=(0.55, 0.60, 120, (1, 6, 8)), pl=(0.40, 4, 0.06), gl=0.07, tail=(675256, 6.9, 1.4, 0.8, 0.20, 0.70, 0.55), eq=(250, 3), n=3.00, second=(346299, 3.64, 0.6, 0.75, 0.55, 0.48, 0.18)),
 dict(blow=[(675850, 40.15, 1.2, 0.8, 1.0, 0, 0.35), (859154, 0.0, 0.8, 0.75, 1.0, 0, 0.20)], body=[(438335, 13.0, 1.5, 0.9, 0.5, 0.05, 0.40)], th=(1.0, 115, 42, .12), cr=(0.50, 0.48, 100, (5, 3)), pl=(0.35, 2, 0.04), gl=0.08, tail=(487143, 18.4, 1.9, 0.9, 0.18, 0.55, 0.60), eq=(2200, 4), n=3.10),
 dict(blow=[(346300, 3.62, 1.2, 0.85, 1.0, 0, 0.25), (346299, 3.64, 0.8, 0.7, 0.8, 0.035, 0.22)], body=[(675849, 6.42, 1.6, 0.85, 0.7, 0.02, 0.45)], th=(0.6, 125, 48, .09), cr=(0.50, 0.44, 100, (0, 2)), pl=(0.40, 6, 0.05), gl=0.05, tail=(452647, 1.42, 1.6, 0.85, 0.20, 0.50, 0.38), eq=(450, 3), n=2.70),
 dict(blow=[(329516, 0.24, 1.0, 0.55, 1.0, 0, 0.18), (675850, 42.86, 1.0, 0.85, 0.9, 0.0, 0.28)], body=[(675480, 5.95, 1.0, 0.8, 0.35, 0.02, 0.35)], th=(1.0, 108, 43, .11), cr=(0.60, 0.65, 130, (4, 1)), pl=(0.40, 5, 0.03), gl=0.06, tail=(675850, 7.4, 1.8, 0.8, 0.18, 0.65, 0.50), eq=(1000, 3), n=2.63, second=(746501, 18.18, 0.9, 0.75, 0.7, 0.40, 0.22)),
 dict(blow=[(346299, 3.64, 1.4, 0.78, 1.0, 0, 0.45), (636499, 1.68, 0.8, 0.55, 0.6, 0, 0.15)], body=[(487143, 7.98, 1.7, 0.85, 0.6, 0.03, 0.42)], th=(1.0, 118, 46, .11), cr=(0.45, 0.52, 110, (3, 6)), pl=(0.45, 1, 0.07), gl=0.07, tail=(573581, 9.7, 2.0, 0.9, 0.22, 0.60, 0.60), eq=(1800, 3), n=3.00, second=(859154, 0.0, 0.7, 0.65, 0.5, 0.80, 0.20)),
 dict(blow=[(449062, 0.62, 1.0, 0.75, 1.0, 0, 0.30), (751198, 15.9, 1.2, 0.8, 0.35, 0.0, 0.40)], body=[(746501, 18.18, 1.5, 0.72, 0.8, 0.05, 0.45)], th=(0.7, 112, 45, .10), cr=(0.55, 0.58, 120, (5, 0)), pl=(0.40, 7, 0.02), gl=0.08, tail=(675849, 6.9, 1.3, 0.75, 0.22, 0.75, 0.55), eq=(3000, 3), n=3.20, second=(86236, 1.02, 0.7, 0.5, 0.5, 0.70, 0.18)),
]

def crash(r, c, hard):
    o = np.zeros(int((c['n'] + 0.2) * SR)); lay = lambda q, kind: put(o, (hit if kind else bed)(*q[:4], q[6]), q[5], q[4])
    for q in c['blow']: lay(q, 1)
    for q in c['body']: lay(q, q[0] in (346300, 346299, 449062, 746501, 433591, 643124, 154751, 329516))
    a, f0, f1, tau = c['th']; put(o, thump(r, f0, f1, tau), 0.001, a * 1.6)
    a, span, n, pool = c['cr']; put(o, filt(crumple(r, span, n, pool), 'highpass', 160), 0.006, a * (0.8, 1.0, 1.1)[hard])
    a, w, t = c['pl']; k, t0, d = PLASTIC[w]; x = hit(k, t0, d, r.uniform(0.7, 0.95), 0.08); put(o, filt(x, 'lowpass', 5200), t, a * 0.6)
    if hard and r.random() < 0.8: k, t0, d = PLASTIC[(w + 3) % len(PLASTIC)]; put(o, filt(hit(k, t0, d, r.uniform(0.6, 0.9), 0.07), 'lowpass', 4500), t + span * r.uniform(0.3, 0.6), a * 0.4)
    if c.get('gl'):
        put(o, crumbs(r, 0.40 + 0.20 * hard), 0.03, c['gl'])
        put(o, filt(hit(877216, 10.1, 0.5, r.uniform(0.85, 1.05), 0.10), 'highpass', 1500), 0.02, c['gl'] * 1.5)
    if 'second' in c: lay(c['second'], 1); put(o, thump(r, 90, 46, 0.07 if hard else 0.04), c['second'][5], c['second'][4] * 0.8)
    if 'tail' in c:                       # scraping to a stop: rough, no louder than a fifth of the blow
        k, t0, d, p, a, at, tau = c['tail']; x = at_pitch(load(k)[int(t0 * SR):int((t0 + d) * SR)], p); x = edges(x, 0.12, 0.4); x /= loud(x, 60)
        put(o, filt(x, 'lowpass', 3800, 1) * np.exp(-np.arange(len(x)) / SR / tau), at - 0.1, a)
    return tone(o, *c['eq'])

for h, (name, rows) in enumerate((('light', LIGHT), ('mid', MID), ('heavy', HEAVY))):
    for i, c in enumerate(rows): finish(crash(np.random.default_rng(8100 + 100 * h + i), c, h), f'{name}_{i + 1}', c['n'], 0.93, (-8.6, -7.4, -6.6)[h], (3.0, 4.0, 5.0)[h], (0.0, 0.35, 0.45)[h])

# A knock: bodywork struck once, dull. (door / boot / car body, from s, pitch, what it is laid over)
KNOCK = [((798843, 23.34), 0.95, (276271, 0.02)), ((433591, 4.30), 0.8, (340539, 0.08)), ((798843, 17.66), 1.1, (154751, 1.45)),
         ((23085, 1.46), 0.7, (798843, 24.70)), ((798843, 1.42), 0.85, (404297, 0.18)), ((271555, 1.71), 0.75, (385940, 0.10))]
for i, (a, p, b) in enumerate(KNOCK):
    r = np.random.default_rng(8500 + i); o = np.zeros(int(0.8 * SR))
    put(o, filt(hit(*a, 0.45, p, 0.07), 'lowpass', 2600), 0, 1.0); put(o, filt(hit(*b, 0.4, r.uniform(0.75, 0.95), 0.06), 'lowpass', 2200), 0.002, 0.6)
    put(o, thump(r, 125, r.uniform(60, 82), 0.032), 0, 0.6); put(o, filt(crumple(r, 0.06, 8, (0, 3)), 'lowpass', 3000), 0.004, 0.22); o = tone(o, (380, 160, 900, 550, 230, 1300)[i], 6)
    if i in (1, 4): put(o, filt(hit(*b, 0.35, 0.8, 0.05), 'lowpass', 1800), (0.075, 0.13)[i // 4], 0.45)       # (it comes back once)
    finish(o, f'knock_{i + 1}', 0.55, 0.75, -8.8, 2.0)

# Dragged bodywork, 0.6 s under a Hann window: played again every 0.3 s it adds up to an even sound. (two layers: from s, pitch)
SCRAPE = [((675850, 6.7, 0.9), (452647, 2.75, 1.0)), ((675850, 8.1, 0.75), (453367, 7.05, 0.9)), ((675849, 6.5, 1.0), (452647, 1.6, 0.8)), ((487143, 17.7, 1.1), (675850, 7.4, 0.65))]
for i, two in enumerate(SCRAPE):
    n = int(0.6 * SR); o = np.zeros(n)
    for (k, t, p), a in zip(two, (1.0, 0.7)):
        x = at_pitch(load(k)[int(t * SR):int(t * SR) + int(n * p) + 4], p); x = np.pad(x, (0, max(0, n - len(x))))[:n]; put(o, x / (np.sqrt((x * x).mean()) + 1e-9), 0, a)
    o = np.pad(o, 4096, mode='reflect'); o = dering(dering(filt(o, 'highpass', 190))); o = o / np.maximum(np.sqrt(np.convolve(o * o, np.ones(2400) / 2400, 'same')), 1e-3) * 0.25   # (even: no blow stands out)
    e = np.tanh(o[4096:4096 + n]) * np.hanning(n); write(e * 0.6 / np.abs(e).max(), f'scrape_{i + 1}')

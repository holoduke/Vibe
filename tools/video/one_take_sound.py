# THE ONE TAKE'S OWN SOUND: build/trshot/video/clips/take.wav, as long as the take (docs/systems/build-and-release.md "The trailer").
#   python tools/video/one_take_sound.py          (after one_take.py plan; cut.py lays the scenes' other sounds and the score with it)
# The driven scenes as drive_sound.py hears them, from the flight in to the flight out; and every flight: the air that goes by, the higher the
# faster the picture goes, from the side it comes from, a rush as it leaves and one as it lands, and what it lands with.
import json, math, os, subprocess, sys
import numpy as np
from concurrent.futures import ThreadPoolExecutor
from scipy.io import wavfile
from scipy.ndimage import gaussian_filter1d
from scipy.signal import butter, sosfilt

T = os.environ.get('TAKE', 'build/trshot/video/take'); C = 'build/trshot/video/clips/'; SR = 48000; FPS = 60
sun = lambda a, b, x: x; MOVES = {}      # (the hours and the camera are the pictures' affair)
exec(open('tools/video/one_take_cut.py', encoding='utf8').read())
J = json.load(open(f'{T}/take.json')); N = int(J['frames'] / FPS * SR) + SR; out = np.zeros((N, 2))
band = lambda x, lo, hi: sosfilt(butter(2, (lo, hi), 'band', fs=SR, output='sos'), x)
def noise(n, seed, lo, hi):
    x = band(np.random.default_rng(seed).standard_normal(n + SR), lo, hi)[SR:]; return x / np.sqrt((x ** 2).mean())
def lay(x, frame, fi=.4, fo=.4):
    i = int(frame / FPS * SR); a, b = int(fi * SR), int(fo * SR); x = x.copy(); x[:a] *= np.linspace(0, 1, a)[:, None] ** 2; x[-b:] *= np.linspace(1, 0, b)[:, None] ** 2
    j = max(-i, 0); m = min(len(x), N - i); out[i + j:i + m] += x[j:m]

def air(q, seed):
    if 'streak' in q: q = dict(q, pace=q['streak'], turn=np.array(q['streak']) * np.sign(sum(q['turn'][:len(q['turn']) // 3])) * FPS)      # (a head thrown round: a whoosh from side to side)
    n = int(q['frames'] / FPS * SR); f = np.arange(n) / SR * FPS; up = lambda v: np.interp(f, np.arange(len(v)), v)
    pace = gaussian_filter1d(np.array(q['pace']), 4); turn = gaussian_filter1d(np.array(q['turn']), 6); a = up(np.clip(pace / max(pace.max(), 1e-6), 0, 1)); x = f / q['frames']
    side = np.tanh(up(turn) * .8) * .55
    # (seven bands, half an octave wide and more; which of them are heard goes with the pace)
    at = np.log2(170) + 3.1 * a ** .8; y = np.zeros((n, 2))
    for k, c in enumerate(np.arange(7.0, 12.6, .8)):
        lo, hi = 2 ** (c - .55), 2 ** (c + .55); g = np.exp(-((c - at) / .95) ** 2) * (1 - .055 * k)
        for s in (0, 1): y[:, s] += noise(n, seed * 31 + k * 2 + s, lo, min(hi, 15000)) * g
    y *= (a ** 1.35)[:, None] * .16
    y += (noise(n, seed + 900, 38, 120) * a ** 1.6 * .15)[:, None]
    for mid, w, g in ((.17, .085, .20), (.86, .075, .24)):      # away, and there
        e = np.exp(-((x - mid) / w) ** 2); z = noise(n, seed + int(mid * 100), 260, 1100) * e * .55 + noise(n, seed + 7 + int(mid * 100), 900, 4200) * e ** 2 * .45
        y += (z * g)[:, None]
    y = np.stack([y[:, 0] * np.sqrt(1 - side), y[:, 1] * np.sqrt(1 + side)], 1)
    lay(y * .72, q['start'], .05, .12)      # (under the score: the owner wants the effects low)
    if 'streak' in q: return
    m = int(1.1 * SR); t = np.arange(m) / SR; low = np.sin(2 * math.pi * (41 * t + 46 * .09 * (1 - np.exp(-t / .09)))) * np.exp(-t / .26) * np.minimum(1, t / .004)
    lay(np.repeat((low * .20)[:, None], 2, 1), q['start'] + q['frames'] - 5, .002, .3)

def quicker(x, parts):
    """A sound whose time runs faster where `parts` pictures of it go into one: its pitch stays, what happens in it goes by."""
    at = np.r_[0, np.cumsum(parts)] / FPS * SR; n = int(len(parts) / FPS * SR); g = int(.09 * SR); h = g // 2; w = np.hanning(g + 1)[:g, None]; y = np.zeros((n + g, 2)); x = np.pad(x, ((0, 2 * g), (0, 0)))
    for i in range(-h, n, h):
        k = int(np.interp((i + h) / SR * FPS, np.arange(len(at)), at)) - h; a = max(-i, 0, -k); m = min(g, len(x) - k, len(y) - i)
        if m > a: y[i + a:i + m] += x[k + a:k + m] * w[a:m]
    return y[:n]

def without(x, jump, over=.35):
    """A sound with a stretch left out (one_take.py `jump`), the one laid over the other there."""
    a, b, n = int(jump[0] / FPS * SR), int(jump[1] / FPS * SR), int(over * SR); w = np.sin(np.linspace(0, math.pi / 2, n))[:, None]; y = np.r_[x[:a], x[b:]]; y[a:a + n] = x[a:a + n] * w[::-1] + x[b:b + n] * w; return y
def drive(s):
    """Its run's cars, as the camera hears them."""
    if 'engine' not in s: return
    subprocess.run([sys.executable, 'tools/video/drive_sound.py', '_' + s['name'], f"{T}/{s['name']}.trk", f"{T}/{s['name']}.path", *s['engine'].split()], check=True)

if __name__ == '__main__':
    with ThreadPoolExecutor(4) as p: list(p.map(drive, SCENES))
    by = {s['name']: s for s in SCENES}
    for q in J['seq']:
        s = by.get(q['clip'])
        if s and 'engine' in s: x = wavfile.read(f"{C}_{q['clip']}.wav")[1].astype(np.float64); x = quicker(x, q['parts']) if isinstance(q['parts'], list) else without(x, q['jump']) if 'jump' in q else x; lay(x * 10 ** (s.get('loud', 0) / 20), q['start'], .6, .6)
    for i, q in enumerate(J['flights']): air(q, i + 1)
    p = np.abs(out); lim = .7; o = p > lim; out[o] = np.sign(out[o]) * (lim + .25 * np.tanh((p[o] - lim) / .25))
    wavfile.write(C + 'take.wav', SR, out[:int(J['frames'] / FPS * SR)].astype(np.float32)); print(f"take.wav: {J['frames'] / FPS:.1f} s, {len(J['flights'])} flights")

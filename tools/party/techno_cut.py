# AFTERGLOW'S TECHNO (2026-12-22): four generated tracks, cut to whole bars. Each came with its kicks exactly on its stated beat, but with a
# breakdown that fades to silence: here the breakdown is shortened to a few bars, brought up to a level one hears in a club, and led into the
# drop by a rising noise and a snare roll. The bars written below are what engine/party_centre.h kRecords says: the light show follows them.
#   <blender's python> tools/party/techno_cut.py <folder with t1.mp3 .. t4.mp3> assets/music
import subprocess, sys, numpy as np
R = 44100
TRACKS = {  # name: file, bpm, pieces in beats of the source, the breakdown's among them
    'techno1': ('t1', 132, [(0, 144), (144, 176), (208, 320)], (1,)),
    'techno2': ('t2', 136, [(0, 192), (208, 240), (240, 336)], (1,)),
    'techno3': ('t3', 126, [(0, 160), (160, 176), (208, 224), (224, 288)], (1, 2)),
    'techno4': ('t4', 140, [(0, 224), (224, 232), (248, 256), (256, 320)], (1, 2)),
}
def load(p): return np.frombuffer(subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-ac', '2', '-ar', str(R), '-f', 'f32le', '-'], capture_output=True, check=True).stdout, np.float32).reshape(-1, 2).astype(np.float64)
def band(x, lo, hi):
    S = np.fft.rfft(x, axis=0); f = np.fft.rfftfreq(len(x), 1 / R); S[(f < lo) | (f > hi)] = 0; return np.fft.irfft(S, len(x), axis=0)
def first_beat(a, drop, B):         # where beat 0 lies: the drop's kick is the clearest edge of the whole track
    t0 = int((drop * B - .25) * R); s = band(a[t0:t0 + int(.5 * R)], 35, 6000); e = np.convolve(np.abs(s).sum(1), np.ones(64) / 64, 'same')
    return (t0 + int(np.argmax(e > .35 * e.max()))) / R - drop * B
def level(x, B, want=.15, most=30.0):    # the breakdown at an even level, beat by beat
    n = int(B * R); k = max(len(x) // n, 1); g = [min(want / max(np.sqrt(np.mean(x[i * n:(i + 1) * n] ** 2)), 1e-6), 10 ** (most / 20)) for i in range(k)]
    return x * np.interp(np.arange(len(x)), (np.arange(k) + .5) * n, g)[:, None]
def build(n, B, seed):      # the last bars before the drop: noise that rises and opens, a snare roll that halves its step; half a beat of air at the end
    r = np.random.default_rng(seed); t = np.arange(n) / R; u = t / t[-1]; w = r.standard_normal((n, 2))
    out = np.zeros((n, 2)); prev = 0.0
    for lo, hi, a, b in ((300, 900, .0, .5), (900, 2600, .25, .8), (2600, 7000, .5, 1.0), (7000, 15000, .7, 1.1)): out += band(w, lo, hi) * (np.clip((u - a) / (b - a), 0, 1) ** 2)[:, None]
    out *= .10 / max(np.abs(out).std(), 1e-6) * (.2 + .8 * u)[:, None]
    beats = n / R / B; k = 0.0
    m = int(.16 * R); e = np.arange(m) / R; hit = (band(r.standard_normal((m, 2)), 900, 9000) * np.exp(-e * 26)[:, None] * .5 + (np.sin(2 * np.pi * (190 * e + 2.2 * (1 - np.exp(-e * 60)))) * np.exp(-e * 30) * .5)[:, None])
    while k < beats - .5:
        i = int(k * B * R); v = .10 + .34 * (k / beats) ** 1.5; j = min(m, n - i); out[i:i + j] += hit[:j] * v
        k += 1.0 if k < beats * .5 else .5 if k < beats * .75 else .25
    out[int((beats - .5) * B * R):] *= np.linspace(1, 0, n - int((beats - .5) * B * R))[:, None] ** 2
    return out
src, dst = sys.argv[1], sys.argv[2]
for name, (f, bpm, pieces, soft) in TRACKS.items():
    a = load(f'{src}/{f}.mp3'); B = 60 / bpm; drop = pieces[-1][0]; z = first_beat(a, drop, B); x = int(.012 * R); total = sum(q[1] - q[0] for q in pieces)
    out = np.zeros((int(round(total * B * R)) + x, 2)); at = 0
    quiet = [i for i in soft]; first_soft = sum(q[1] - q[0] for q in pieces[:soft[0]]); n_soft = sum(pieces[i][1] - pieces[i][0] for i in soft)
    for i, (b0, b1) in enumerate(pieces):
        s = int(round((z + b0 * B) * R)) ; n = int(round((at + b1 - b0) * B * R)) - int(round(at * B * R)); p = np.zeros((n + x, 2))
        lo = max(s, 0); q = a[lo:s + n + x]; p[lo - s:lo - s + len(q)] = q
        if i in soft: p = level(p, B)
        w = np.ones(n + x); w[:x] = np.linspace(0, 1, x) if i else 1.0; w[-x:] = np.linspace(1, 0, x); o = int(round(at * B * R)); out[o:o + n + x] += p * w[:, None]; at += b1 - b0
    nb = min(n_soft, 16); o = int(round((first_soft + n_soft - nb) * B * R)); e = int(round((first_soft + n_soft) * B * R)); out[o:e] += build(e - o, B, bpm)
    out = out[:int(round(total * B * R))]; out *= .89 / np.abs(out).max(); pcm = out.astype(np.float32).tobytes()
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(R), '-ac', '2', '-i', '-', '-c:a', 'libvorbis', '-q:a', '4', f'{dst}/afterglow_{name}.ogg'], input=pcm, check=True)
    print(f'{name}: {bpm} bpm, first beat {z * 1000:.1f} ms, {total // 4} bars; break at bar {first_soft // 4}, build {(first_soft + n_soft - nb) // 4}, drop {(first_soft + n_soft) // 4}; {total * B:.1f} s')

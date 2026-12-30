# python tools/sound/city_sounds.py [name ...]      -> assets/sectors/highmill/sound/<name>.ogg (mono, 32 kHz, seamless loops)
# What Neo City sounds like, every sample made here (no recordings): `passage` the music under the glass roof (64 s, 90 bpm), `bar` a slower tune for
# the bars (68.6 s, 84 bpm), `city` the hum of streets and high traffic (48 s), `kitchen` woks, a ladle, bowls (24 s), `games` an arcade's machines (32 s),
# `water` the long pool (20 s), `neon` a sign's transformer (8 s). Each is laid out on a circle (what rings past the end is heard at the beginning), so that a loop has no seam.
import numpy as np, os, subprocess, sys, tempfile, wave
SR = 32000
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'sectors', 'highmill', 'sound')
hz = lambda m: 440.0 * 2.0 ** ((m - 69) / 12.0)


class Loop:
    def __init__(s, seconds, seed): s.n = int(round(seconds * SR)); s.x = np.zeros(s.n); s.r = np.random.default_rng(seed); s.f = np.fft.rfftfreq(s.n, 1 / SR)
    def add(s, at, y, g=1.0):
        i = (int(at * SR) + np.arange(len(y))) % s.n
        np.add.at(s.x, i, y * g)
    def noise(s, lo, hi, tilt=0.0, steep=4):
        a = np.exp(1j * s.r.uniform(0, 2 * np.pi, s.f.size)) / (1 + (lo / np.maximum(s.f, 1e-3)) ** steep) / (1 + (s.f / hi) ** steep) * np.maximum(s.f, 20) ** tilt
        a[0] = 0; y = np.fft.irfft(a, s.n); return y / y.std()
    def slow(s, rate, depth, low=0.0): return np.clip(1 + depth * s.noise(0.01, rate, 0, 2), low, 3)
    def filt(s, y, lo, hi, steep=4): return np.fft.irfft(np.fft.rfft(y) / (1 + (lo / np.maximum(s.f, 1e-3)) ** steep) / (1 + (s.f / hi) ** steep), s.n)
    def room(s, y, tail, wet, lo=250, hi=5000):          # a hall: noise dying away, on the circle
        m = min(s.n, int(tail * 3 * SR)); k = np.zeros(s.n); k[:m] = s.r.standard_normal(m) * np.exp(-np.arange(m) / SR / (tail / 2.2)); k[:int(.012 * SR)] = 0
        k = s.filt(k, lo, hi, 2); k /= np.sqrt((k ** 2).sum())
        return y + wet * np.fft.irfft(np.fft.rfft(y) * np.fft.rfft(k), s.n)


def env(n, a, d, hold=0.0):
    t = np.arange(n) / SR
    return np.minimum(t / a, 1) * np.where(t > a + hold, np.exp(-(t - a - hold) / d), 1) * np.minimum((n - np.arange(n)) / (0.02 * SR), 1)
def saw(f, n, top=5000.0, ph=0.0):                       # band-limited: no harsh edge at any pitch
    t = np.arange(n) / SR; y = np.zeros(n)
    for k in range(1, int(min(top / f, 40)) + 1): y += np.sin(2 * np.pi * k * f * t + ph * k) / k / (1 + (k * f / (top * .45)) ** 2)
    return y
def keys(f, n, bright=1.0):                              # an electric piano: a sine rung by another
    t = np.arange(n) / SR; m = np.exp(-t / .35) * 1.3 * bright
    return (np.sin(2 * np.pi * f * t + m * np.sin(2 * np.pi * f * t)) + .10 * bright * np.exp(-t / .06) * np.sin(2 * np.pi * f * 14 * t)) * env(n, .004, .9)
def bell(f, n): t = np.arange(n) / SR; return sum(a * np.sin(2 * np.pi * f * q * t) * np.exp(-t / d) for q, a, d in ((1, 1, 1.1), (2.0, .35, .6), (3.01, .18, .3), (5.4, .06, .12))) * env(n, .002, 3)
def kick(n=int(.34 * SR)): t = np.arange(n) / SR; return np.sin(2 * np.pi * (46 * t + 60 * .035 * (1 - np.exp(-t / .035)))) * env(n, .003, .11)
def hiss(L, d, lo, hi, n=None):
    n = n or int(d * 6 * SR); q = np.fft.rfft(L.r.standard_normal(n)); g = np.fft.rfftfreq(n, 1 / SR); y = np.fft.irfft(q / (1 + (lo / np.maximum(g, 1)) ** 4) / (1 + (g / hi) ** 4), n)
    return y / (np.abs(y).max() + 1e-9) * env(n, .001, d)


def duck(L, beats, depth, back):                         # everything soft gives way a little to the beat
    g = np.ones(L.n); m = int(back * 4 * SR); d = 1 - depth * np.exp(-np.arange(m) / SR / back)
    for b in beats: i = (int(b * SR) + np.arange(m)) % L.n; g[i] = np.minimum(g[i], d)
    return L.filt(g, 0, 60, 2)


def passage():
    beat = 60 / 90; L = Loop(96 * beat, 3); r = L.r
    # two bars to a chord: Am9 | Fmaj9 | Cmaj9 | Em7   and the second half ends higher: Am9 | Fmaj9 | Dm9 | G6
    chords = [(45, (60, 64, 67, 71)), (41, (60, 64, 67, 69)), (48, (59, 62, 64, 67)), (40, (59, 62, 64, 67)), (45, (60, 64, 67, 71)), (41, (60, 64, 67, 69)), (38, (60, 64, 65, 69)), (43, (59, 62, 64, 67))]
    chords = chords + chords[:4]                         # 12 chords x 8 beats = 96 beats
    pad = Loop(96 * beat, 4); bass = Loop(96 * beat, 5); arp = Loop(96 * beat, 6); drum = Loop(96 * beat, 7); lead = Loop(96 * beat, 8)
    beats = []
    for c, (root, notes) in enumerate(chords):
        t0 = c * 8 * beat; n = int((8 * beat + 1.6) * SR)
        w = np.minimum(np.arange(n) / SR / 1.3, 1) * np.minimum((n - np.arange(n)) / SR / 1.6, 1); w = w * w * (3 - 2 * w)
        for m in notes:
            for d in (-.05, .06): pad.add(t0, saw(hz(m + d), n, 1900, r.uniform(0, 6)) * w, .11)
        pad.add(t0, saw(hz(root + 12), n, 700, 0) * w, .16)
        for b, l in ((0, 1.4), (1.5, .4), (3, .9), (4, 1.4), (5.5, .4), (6.5, .5), (7, .8)):
            k = int(l * beat * SR + .08 * SR); f = hz(root if root >= 40 else root); t = np.arange(k) / SR
            bass.add(t0 + b * beat, (np.sin(2 * np.pi * f * t) + .35 * np.sin(4 * np.pi * f * t)) * env(k, .012, .5, l * beat * .5), .55 if b in (0, 4) else .40)
        order = (0, 2, 1, 3, 2, 3, 1, 2) if c % 2 == 0 else (3, 1, 2, 0, 1, 3, 2, 1)
        for i in range(16):
            if (c < 2 and i % 2) or r.random() < .10: continue
            m = notes[order[i % 8]] + (12 if i % 5 == 4 else 0)
            arp.add(t0 + i * .5 * beat + r.uniform(0, .008), keys(hz(m), int(1.3 * SR), 1.25), .17 * r.uniform(.7, 1.05) * (1.15 if i % 4 == 0 else 1))
        for b in range(8):
            if c in (0, 11): continue                    # (it breathes: no beat round the seam)
            if b % 4 == 0 or (b % 8 == 6 and c % 2): beats.append(t0 + b * beat + (.5 * beat if b == 6 else 0)); drum.add(beats[-1], kick(), .85)
            if b % 4 == 2: drum.add(t0 + b * beat, hiss(L, .085, 900, 5200), .30); drum.add(t0 + b * beat + .011, hiss(L, .06, 1400, 5200), .13)
            for h in (0, .5): drum.add(t0 + (b + h) * beat + (.022 if h else 0), hiss(L, .016 if h == 0 else .03, 6000, 12000), .16 * r.uniform(.6, 1))
    # a slow line over it, sparse, in the scale of the chords
    for at, m, l in ((16, 76, 3), (19, 79, 1), (20, 74, 3.5), (24, 71, 5), (32, 76, 2), (34, 79, 2), (36, 83, 3.5), (40, 81, 5), (48, 77, 3), (51, 76, 1), (52, 72, 3.5), (56, 74, 2), (58, 71, 5), (68, 76, 3), (72, 72, 4), (80, 79, 3), (84, 74, 5)):
        k = int((l * beat + .5) * SR); t = np.arange(k) / SR; f = hz(m); v = 1 + .004 * np.sin(2 * np.pi * 4.6 * t) * np.minimum(t / .8, 1)
        lead.add(at * beat, (np.sin(2 * np.pi * np.cumsum(f * v) / SR) + .22 * np.sin(4 * np.pi * np.cumsum(f * v) / SR)) * env(k, .09, .45, max(0, l * beat - .3)), .13)
    d = int(.75 * beat * SR); e = arp.x + .38 * np.roll(arp.x, d) + .16 * np.roll(arp.x, 2 * d) + .07 * np.roll(arp.x, 3 * d)
    le = lead.x + .34 * np.roll(lead.x, d) + .14 * np.roll(lead.x, 2 * d)
    g = duck(L, beats, .38, .16); sweep = pad.filt(pad.x, 120, 1100, 2) * .8 + pad.filt(pad.x, 900, 2600, 2) * (.8 + .5 * np.sin(2 * np.pi * np.arange(L.n) / L.n * 3 - 1.2))
    return L, L.room(sweep * g * .9 + e * .9 + le, 2.4, .42) + bass.x * (.5 + .5 * g) * .75 + L.room(drum.x, .7, .12) * .72 + .004 * L.noise(1500, 7000)


def bar():
    beat = 60 / 84; N = 96; L = Loop(N * beat, 21); r = L.r; swing = .12 * beat
    # Dm9 | G13 | Cmaj9 | A7#5   four beats each, six times round with small changes
    ch = [(38, (53, 60, 64, 69)), (43, (53, 59, 64, 69)), (36, (52, 59, 62, 67)), (45, (55, 61, 65, 71))]
    alt = [(41, (52, 57, 60, 67)), (40, (55, 59, 62, 66)), (38, (53, 60, 64, 69)), (43, (53, 57, 59, 64))]
    seq = ch * 2 + alt + ch + ch + alt[:2] + ch[2:]
    ep = Loop(N * beat, 22); bs = Loop(N * beat, 23); dr = Loop(N * beat, 24); vb = Loop(N * beat, 25)
    for c, (root, notes) in enumerate(seq):
        t0 = c * 4 * beat
        for at, g in ((0, .22), (2.5, .13)) if c % 2 == 0 else ((.5, .19), (3, .12)):
            for i, m in enumerate(notes): ep.add(t0 + at * beat + (swing if at % 1 else 0) + i * .009 + r.uniform(0, .006), keys(hz(m), int(2.6 * SR), .55), g * r.uniform(.85, 1.05))
        nxt = seq[(c + 1) % len(seq)][0]
        walk = [root, root + 7 if c % 3 else root + 12, root + (4 if c % 4 == 2 else 3), nxt + (1 if c % 2 else -1)]
        for b, m in enumerate(walk):
            m = m + 12 if m < 33 else m; k = int(beat * 1.02 * SR); t = np.arange(k) / SR; f = hz(m)
            bs.add(t0 + b * beat + r.uniform(0, .008), (np.sin(2 * np.pi * f * t) + .45 * np.exp(-t / .12) * np.sin(4 * np.pi * f * t) + .15 * np.exp(-t / .03) * np.sin(6 * np.pi * f * t)) * env(k, .006, .38, .12), .5)
        for b in range(4):
            dr.add(t0 + b * beat, hiss(L, .11 if b % 2 == 0 else .05, 3800, 9000), .085)
            if b % 2: dr.add(t0 + (b + .5) * beat + swing, hiss(L, .05, 4200, 9500), .065); dr.add(t0 + b * beat, hiss(L, .10, 700, 3300), .075)
        if c % 4 == 0: dr.add(t0, kick(), .40)
    scale = [62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79, 81]; k = 6; at = 16.0
    while at < N - 6:                                    # a vibraphone thinks aloud: short phrases, long rests
        for _ in range(int(r.integers(3, 7))):
            k = int(np.clip(k + r.choice([-2, -1, -1, 1, 1, 2]), 0, len(scale) - 1)); m = scale[k]; root = seq[int(at // 4) % len(seq)][0]; m += (m % 12 == 0 and root == 45) or (m % 12 == 5 and root == 40)      # (C sharp over A7, F sharp over E minor)
            vb.add(at * beat + (swing if at % 1 else 0), bell(hz(m), int(1.6 * SR)), .085 * r.uniform(.7, 1.1)); at += float(r.choice([.5, .5, 1, 1.5]))
        at = np.ceil(at) + float(r.choice([2, 3, 4]))
    tr = 1 + .22 * np.sin(2 * np.pi * np.arange(L.n) / L.n * round(L.n / SR * 5.2))
    return L, L.room(ep.x * tr + vb.x, 1.3, .30) + bs.x * .8 + L.room(dr.x, .6, .15) + .003 * L.noise(900, 6000)


def city():
    L = Loop(48, 31); r = L.r; t = np.arange(L.n) / SR; w = lambda f: round(f * 48) / 48       # (whole turns in the loop)
    x = .080 * L.noise(35, 170, -.4) * L.slow(.12, .25, .4) + .022 * L.noise(180, 900, -.5) * L.slow(.2, .4, .3) + .008 * L.noise(1500, 5200) * L.slow(.3, .3, .3)
    for f, g in ((55, .012), (82.5, .008), (110, .006), (164.8, .003)): x += g * np.sin(2 * np.pi * w(f) * t + 1.3 * np.sin(2 * np.pi * t / 48 * (2 + f % 3))) * (1 + .5 * np.sin(2 * np.pi * t / 48 * (1 + int(f) % 4)))
    for _ in range(9):                                   # flying cars go over: a turbine's whine falling as it passes, air behind it
        d = r.uniform(5, 9); n = int(d * SR); u = np.linspace(-1, 1, n); lo = np.exp(-(u / .33) ** 2); f = r.uniform(260, 520) * (1 - .10 * np.tanh(u * 5)); p = 2 * np.pi * np.cumsum(f) / SR
        q = np.fft.rfft(r.standard_normal(n)); g = np.fft.rfftfreq(n, 1 / SR); air = np.fft.irfft(q / (1 + (200 / np.maximum(g, 1)) ** 4) / (1 + (g / 1300) ** 2), n); air /= air.std()
        L.x[:] = 0; L.add(r.uniform(0, 48), (.5 * np.sin(p) + .22 * np.sin(2.01 * p) + .1 * np.sin(3.0 * p) + .9 * air) * lo, r.uniform(.012, .028)); x = x + L.x
    L.x[:] = 0
    for at in (6.5, 29.0):                               # far off, a tram stop's three notes
        for i, m in enumerate((74, 78, 81)): L.add(at + i * .34, bell(hz(m), int(2.2 * SR)), .010)
    return L, L.room(x + L.x, 3.0, .28, 120, 3000)


def kitchen():
    L = Loop(24, 41); r = L.r; x = .020 * L.noise(2200, 8500, .1) * L.slow(1.5, .45, .15) + .014 * L.noise(90, 420, -.3) * L.slow(.8, .3, .4)
    for t0 in np.arange(0, 24, 6.0) + r.uniform(0, 2, 4):                      # something goes into the wok
        n = int(3.2 * SR); L.add(t0, hiss(L, .8, 1800, 9000, n), .16)
        for k in range(int(r.integers(4, 7))): L.add(t0 + .5 + k * .21 + r.uniform(0, .04), hiss(L, .02, 1500, 6000) , .10); L.add(t0 + .5 + k * .21, sum(np.sin(2 * np.pi * f * np.arange(int(.25 * SR)) / SR) * env(int(.25 * SR), .001, d) for f, d in ((1130, .05), (2710, .03), (4350, .02))), .035)
    for _ in range(150): f = r.uniform(280, 900); n = int(.05 * SR); t = np.arange(n) / SR; L.add(r.uniform(0, 24), np.sin(2 * np.pi * (f * t + f * 4 * t * t)) * env(n, .004, .012), .018 * r.lognormal(0, .5))     # broth
    for _ in range(11): b = r.uniform(1900, 3400); n = int(.7 * SR); t = np.arange(n) / SR; L.add(r.uniform(0, 24), sum(a * np.sin(2 * np.pi * b * q * t) * np.exp(-t / d) for q, a, d in ((1, 1, .13), (2.32, .5, .07), (3.9, .25, .04))) * env(n, .001, 1), .030 * r.uniform(.5, 1.2))      # bowls
    for _ in range(520): L.add(r.uniform(0, 24), hiss(L, r.uniform(.001, .003), 2500, 9000), .040 * r.lognormal(0, .6))
    return L, L.room(x + L.x, .5, .18)


def games():
    L = Loop(32, 51); r = L.r
    def sq(f, n, duty=.5): p = np.cumsum(np.broadcast_to(f, (n,))) / SR % 1; return np.tanh(7 * (np.sin(2 * np.pi * p) + (duty - .5)))
    scales = [(0, 3, 5, 7, 10), (0, 2, 4, 7, 9), (0, 2, 3, 7, 8)]
    for m in range(5):                                   # five machines, each with its own little tune now and then
        base, sc, tempo, g = 57 + m * 5, scales[m % 3], r.uniform(.09, .14), .030 * r.uniform(.7, 1.1); at = r.uniform(0, 5)
        while at < 31:
            ph = [int(r.choice(sc)) + 12 * int(r.integers(0, 2)) for _ in range(4)]
            for i in range(int(r.choice([8, 12, 16]))):
                n = int(tempo * .92 * SR); L.add(at, sq(hz(base + ph[i % 4] + (5 if (i // 4) % 4 == 2 else 0)), n, .5 + .1 * m) * env(n, .002, .07), g); at += tempo
            at += r.uniform(3, 8)
    for _ in range(13):                                  # shots, coins, a power-up, a crash
        k, at = int(r.integers(0, 4)), r.uniform(0, 32)
        if k == 0: n = int(.22 * SR); L.add(at, sq(np.geomspace(1700, 190, n), n) * env(n, .001, .08), .030)
        if k == 1:
            for i, f in enumerate((988, 1319)): n = int((.08, .42)[i] * SR); L.add(at + i * .08, sq(f, n) * env(n, .001, (.2, .12)[i]), .030)
        if k == 2:
            for i in range(9): n = int(.055 * SR); L.add(at + i * .05, sq(hz(60 + i * 3), n) * env(n, .001, .05), .024)
        if k == 3: L.add(at, hiss(L, .18, 120, 1600), .09)
    return L, L.room(L.filt(L.x, 180, 4200, 2) + .006 * L.noise(90, 400, -.3), .6, .30)


def water():
    L = Loop(20, 71); r = L.r; x = .020 * L.noise(300, 1500, -.4) * L.slow(.7, .35, .3) + .010 * L.noise(1500, 6500, -.2) * L.slow(1.2, .4, .2)
    for _ in range(620):                                 # each drop closes a bubble: a tone that rises
        f = r.uniform(420, 2300); n = int(r.uniform(.03, .09) * SR); t = np.arange(n) / SR; L.add(r.uniform(0, 20), np.sin(2 * np.pi * (f * t + f * r.uniform(1, 4) * t * t)) * env(n, .002, .014 * (900 / f) ** .4), .030 * r.lognormal(0, .7) * (900 / f) ** .3)
    return L, L.room(x + L.x, .6, .15)


def neon():
    L = Loop(8, 61); r = L.r; t = np.arange(L.n) / SR; x = sum(a * np.sin(2 * np.pi * 100 * k * t + k * k) for k, a in ((1, .6), (2, .35), (3, .3), (4, .16), (6, .12), (9, .06), (14, .035), (22, .02)))
    x = x * L.slow(3, .10, .6) + .05 * L.noise(2500, 7000) * (1 + np.sin(2 * np.pi * 100 * t))
    for at in (1.7, 1.83, 5.6): n = int(.09 * SR); L.add(at, hiss(L, .02, 900, 7000, n), 1.6)
    return L, x + L.x


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    level = {'passage': .125, 'bar': .125, 'city': .10, 'kitchen': .09, 'games': .09, 'water': .08, 'neon': .09}          # (RMS each is brought to; a peak over .8 is rounded off)
    bright = {'passage': 2.0, 'bar': 1.6, 'city': .6}
    for name in sys.argv[1:] or level:
        L, x = globals()[name](); x = L.filt(x, 28, 12500); x = x + L.filt(x, 1400, 14000, 2) * bright.get(name, 0)      # (a little air over the music)
        x *= level[name] / x.std(); x = np.where(np.abs(x) > .55, np.sign(x) * (.55 + .33 * np.tanh((np.abs(x) - .55) / .33)), x)
        x = np.roll(x, -(np.argmin(np.convolve(np.abs(x[:SR // 2]), np.ones(64), 'same'))))      # (the file begins at a quiet sample)
        wav = os.path.join(tempfile.gettempdir(), 'city_sound_%s.wav' % name)
        with wave.open(wav, 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype('<i2').tobytes())
        out = os.path.join(OUT, name + '.ogg'); subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-y', '-i', wav, '-c:a', 'libvorbis', '-q:a', '4', out], check=True); os.remove(wav)
        s = np.abs(np.fft.rfft(x)) ** 2; part = lambda a, b: 100 * s[(L.f >= a) & (L.f < b)].sum() / s.sum()
        print('%-8s %5.1f s  rms %.3f  peak %.2f  <200 Hz %2.0f %%  200-2k %2.0f %%  >2k %2.0f %%  seam %.4f  %d KB' % (name, L.n / SR, x.std(), np.abs(x).max(), part(0, 200), part(200, 2000), part(2000, 16000), abs(x[0] - x[-1]), os.path.getsize(out) // 1024))

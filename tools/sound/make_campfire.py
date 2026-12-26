# python tools/sound/make_campfire.py      -> assets/sounds/campfire_loop.wav (14 s, mono, seamless)
# A small wood fire: a soft breathing rush, fine crackle, now and then a pop with a ring of the wood in it. Made of noise only.
import numpy as np, wave, os
SR, S = 32000, 14; n = SR * S; r = np.random.default_rng(12)
f = np.fft.rfftfreq(n, 1 / SR)
def band(lo, hi, tilt=0.):       # noise made in the spectrum goes round without a seam
    a = np.exp(1j * r.uniform(0, 2 * np.pi, f.size)) / (1 + (lo / np.maximum(f, 1)) ** 4) / (1 + (f / hi) ** 4) * np.maximum(f, 20) ** tilt
    x = np.fft.irfft(a, n); return x / x.std()
slow = lambda hz: np.clip(band(.05, hz, 0) * .35 + 1, .2, 2)
x = .050 * band(60, 340, -.5) * slow(1.4) + .012 * band(900, 5200, -.3) * slow(3.)
def hit(at, amp, tau, lo, hi, ring=0.):
    m = int(tau * 9 * SR); t = np.arange(m) / SR; q = np.fft.rfft(r.standard_normal(m)); g = np.fft.rfftfreq(m, 1 / SR)
    y = np.fft.irfft(q / (1 + (lo / np.maximum(g, 1)) ** 4) / (1 + (g / hi) ** 4), m); y = y / (np.abs(y).max() + 1e-9) * np.exp(-t / tau)
    if ring: y += .5 * np.sin(2 * np.pi * ring * t) * np.exp(-t / (tau * 1.6))
    np.add.at(x, (int(at * SR) + np.arange(m)) % n, y * amp)
t = 0.
while t < S:                     # crackle comes in flurries
    for _ in range(r.integers(1, 9)): hit(t + r.exponential(.10), .05 * r.lognormal(0, .7), r.uniform(.0008, .003), 1200, 9000)
    t += r.exponential(.23)
for _ in range(15): hit(r.uniform(0, S), r.uniform(.18, .42), r.uniform(.004, .010), 350, 5000, r.uniform(420, 1300))
x = np.tanh(x * 1.6) ; x *= .72 / np.abs(x).max()
out = os.path.join(os.path.dirname(__file__), '..', '..', 'assets', 'sounds', 'campfire_loop.wav')
with wave.open(out, 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype('<i2').tobytes())
print('campfire_loop.wav: rms %.3f' % x.std())

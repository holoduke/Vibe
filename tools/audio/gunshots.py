"""The gunshots from generated field-style takes (2026-12-23, the owner: "better gun sound effects, I don't like the machine gun sound").

  python gunshots.py <folder with rifle_<n>.wav pistol_<n>.wav mid_<n>.wav shotgun_<n>.wav> <assets/sounds>

The takes come from a text-to-sound model (single shots with silence between them); TAKES lists where the usable ones start. A round
is one take's body with another take's crack over it, so four files of one gun are four different shots of the SAME gun. What was
wrong with the old ones, made in code: next to nothing over 2 kHz - a row of thumps, no crack. Each file is brought to the old files'
loudness (the loudest 20 ms), so every level in player/gun_audio.cpp stands.
"""
import sys, wave, numpy as np
R = 48000
src, out = sys.argv[1], sys.argv[2]
TAKES = {'rifle': [('rifle_0', 3.91), ('rifle_1', 5.18), ('rifle_2', 1.38), ('rifle_0', 6.55), ('rifle_3', .72)],
         'pistol': [('pistol_0', 5.93), ('pistol_1', 7.63)], 'mid': [('mid_0', 1.48), ('mid_1', 2.23)], 'shotgun': [('shotgun_0', 1.07)]}

def read(p):
    w = wave.open(p); n, sw = w.getnchannels(), w.getsampwidth(); b = w.readframes(w.getnframes()); r = w.getframerate()
    if sw == 2: a = np.frombuffer(b, '<i2') / 32768.
    elif sw == 3: a = np.frombuffer(b, 'u1').reshape(-1, 3) @ np.array([1, 256, 65536]); a = np.where(a >= 1 << 23, a - (1 << 24), a) / float(1 << 23)
    else: a = np.frombuffer(b, '<i4') / 2. ** 31
    a = a.reshape(-1, n).mean(1); return a if r == R else np.interp(np.arange(int(len(a) * R / r)) * r / R, np.arange(len(a)), a)
def write(p, a): 
    w = wave.open(p, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes((np.clip(a, -1, 1) * 32767).astype('<i2').tobytes()); w.close()
def eq(a, pts):                                   # gain in dB over log frequency, linear phase kept short by the shot's own length
    n = 2 * len(a); f = np.fft.rfftfreq(n, 1 / R); g = np.interp(np.log2(np.maximum(f, 10)), [np.log2(p[0]) for p in pts], [p[1] for p in pts])
    # (minimum phase: nothing rings before the crack)
    mag = np.log(10) * np.concatenate([g, g[-2:0:-1]]) / 20; c = np.fft.ifft(mag).real; w = np.zeros(n); w[0] = 1; w[1:n // 2] = 2; w[n // 2] = 1
    return np.fft.ifft(np.fft.fft(a, n) * np.exp(np.fft.fft(c * w))).real[:len(a)]
def cut(name, t, length):                         # from just before the crack's own first rise
    a = read(f'{src}/{name}.wav'); i = int(t * R); z = a[max(0, i - 1200):i + 2400]; k = int(np.argmax(np.abs(z) > .18 * np.abs(z).max())); s = max(0, max(0, i - 1200) + k - 60)
    b = np.zeros(int(length * R)); q = a[s:s + len(b)]; b[:len(q)] = q; b[:48] *= np.linspace(0, 1, 48); return b
def pitch(a, r): return np.interp(np.arange(len(a)) * r, np.arange(len(a)), a, right=0.)
def tail(a, hold, end):                           # full until `hold`, silent at `end`
    t = np.arange(len(a)) / R; return a * np.clip((end - t) / (end - hold), 0, 1) ** 1.6
def loud(a):
    h = 960; e = np.convolve(a * a, np.ones(h) / h, 'valid'); return np.sqrt(e.max())
def finish(a, rms):
    for _ in range(6):                            # (a soft knee takes the very first spike, not the punch behind it)
        a = a * (rms / loud(a)); x = np.abs(a); a = np.sign(a) * np.where(x > .6, .6 + .35 * np.tanh((x - .6) / .35), x)
    return a
def like(name): return loud(read(f'{out}/{name}'))
def shot(kind, i, j, length, body, crack, r=1.):
    T = TAKES[kind]; a, b = cut(*T[i % len(T)], length), cut(*T[j % len(T)], length)
    return pitch(eq(a / loud(a), body) + eq(b / loud(b), crack), r)

BODY = [(20, -8), (45, 0), (110, 2), (260, -1.5), (500, -2.5), (1500, 0), (4000, 4), (9000, 5), (16000, 2)]
CRACK = [(20, -60), (700, -38), (1800, -5), (3500, 2), (9000, 3), (16000, -3)]
MUFFLED = [(20, -8), (50, 0), (1200, 0), (3000, -7), (8000, -22), (16000, -40)]
done = {}
level = {k: like(k) for k in ['weapons/rifle_close_1.wav', 'weapons/pistol_close_1.wav', 'weapons/rifle_mid_1.wav', 'weapons/pistol_mid_1.wav', 'weapons/far_open_1.wav', 'rook_blast.wav', 'npc_reports/0.wav', 'npc_reports/25.wav']}
for i, (a, b, r) in enumerate([(0, 4, 1.), (1, 0, 1.03), (2, 3, 1.015), (3, 2, .99)]):
    done[f'weapons/rifle_close_{i+1}.wav'] = finish(tail(shot('rifle', a, b, .9, BODY, CRACK, r), .22, .86), level['weapons/rifle_close_1.wav'])
for i, (a, b, r) in enumerate([(0, 1, 1.), (1, 0, 1.02), (0, 1, 1.045)]):
    done[f'weapons/pistol_close_{i+1}.wav'] = finish(tail(shot('pistol', a, b, .7, BODY, CRACK, r), .2, .66), level['weapons/pistol_close_1.wav'])
for i, (a, b, r) in enumerate([(0, 1, 1.), (1, 0, 1.), (0, 1, .965)]):
    done[f'weapons/rifle_mid_{i+1}.wav'] = finish(tail(shot('mid', a, b, 1.6, [(20, -6), (60, 0), (1200, 1), (4000, 4), (16000, 0)], CRACK, r), .5, 1.55), level['weapons/rifle_mid_1.wav'])
for i, r in enumerate([1.12, 1.16]):
    done[f'weapons/pistol_mid_{i+1}.wav'] = finish(tail(shot('mid', 1 - i, i, 1.4, [(20, -14), (120, -4), (400, 0), (4000, 3), (16000, 0)], CRACK, r), .4, 1.35), level['weapons/pistol_mid_1.wav'])
for i, r in enumerate([.93, .9]):
    done[f'weapons/far_open_{i+1}.wav'] = finish(tail(pitch(eq(cut(*TAKES['mid'][i], 1.2), MUFFLED), r), .35, 1.15), level['weapons/far_open_1.wav'])
b = cut(*TAKES['shotgun'][0], 1.94); done['rook_blast.wav'] = finish(tail(pitch(eq(b, BODY), 1.) + .25 * eq(cut(*TAKES['rifle'][2], 1.94), CRACK) * loud(b) * 2, .7, 1.9), level['rook_blast.wav'])
for k in range(25):                               # other people's, near: police (0..24) with the pistol, soldiers (25..49) with the rifle
    r = 1 + .045 * np.sin(2.4 * k)
    done[f'npc_reports/{k}.wav'] = finish(tail(shot('pistol', k, k // 2 + 1, .7, BODY, CRACK, r), .2, .66), level['npc_reports/0.wav'])
    done[f'npc_reports/{k+25}.wav'] = finish(tail(shot('rifle', k, k + 1 + k // 5 % 4, .7, BODY, CRACK, r), .2, .66), level['npc_reports/25.wav'])
for k, a in done.items():
    f = np.abs(np.fft.rfft(a)) ** 2; q = np.fft.rfftfreq(len(a), 1 / R); write(f'{out}/{k}', a)
    if 'npc' not in k: print(f'{k:32s} {len(a)/R:.2f} s  peak {np.abs(a).max():.2f} rms {loud(a):.2f}  <150 Hz {f[q<150].sum()/f.sum():.2f}  >2 kHz {f[q>2000].sum()/f.sum():.2f}')

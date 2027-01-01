# IS EVERY MOVEMENT OF THE CAMERA FLUENT? (2027-01-01, the owner: "really make sure all camera movements are fluent"). The whole take as it was planned, picture by picture (one_take.py plan
# writes it; nothing has to be filmed), and every place the eye would stumble over, with its time in the film:
#   jolt    the camera's head is turned or its speed changed all at once (degrees a second, a second; or the speed's share)
#   back    it turns one way and straight back again: a correction
#   stop    its speed falls away and comes again: stop and go
#   TAKE=<folder> python tools/video/fluent.py [<how many of each>] [<from s> <to s>: that stretch, picture by picture]
#   python tools/video/fluent.py eye <file> [<many>]        the same of what the game's own camera did in a run that was told VIBE_FILM_EYE=<file> (a story, a VIBE_FILM_CAM): shot by shot, cuts left alone
import json, math, os, sys
import numpy as np
from scipy.ndimage import gaussian_filter1d, minimum_filter1d, maximum_filter1d
sys.stdout.reconfigure(encoding='utf-8')
if sys.argv[1:2] == ['eye']:
    a = np.array([[float(v) for v in l.split()[1:]] for l in open(sys.argv[2]) if l.startswith('v ') and len(l.split()) == 14]); many = int(sys.argv[3]) if len(sys.argv) > 3 else 20
    E, D, F = a[:, 1:4], a[:, 4:7], a[:, 10]; step = np.linalg.norm(np.diff(E, axis=0), axis=1); bend = np.degrees(np.arccos(np.clip((D[1:] * D[:-1]).sum(1), -1, 1))); mid = lambda v: np.array([np.median(v[max(0, i - 6):i + 7]) for i in range(len(v))])
    cuts = [0] + [i + 1 for i in np.where((step > 1.0 + 6 * mid(step)) | (bend > 4 + 6 * mid(bend)))[0]] + [len(a)]; cuts = [c for k, c in enumerate(cuts) if k == 0 or c - cuts[k - 1] > 3]; print(f'{len(a)} pictures, {len(cuts) - 1} shots')
    for c0, c1 in zip(cuts, cuts[1:]):
        if c1 - c0 < 20: print(f'  {c0 / 60:6.2f} s: only {c1 - c0} pictures'); continue
        g = lambda v: gaussian_filter1d(v[c0:c1], 2, axis=0, mode='nearest'); r = lambda v: np.gradient(v, axis=0) * 60; e, d = g(E), D[c0:c1]; y = g(np.r_[np.zeros(c0), np.degrees(np.unwrap(np.arctan2(d[:, 0], -d[:, 2])))]) if c0 == 0 else gaussian_filter1d(np.degrees(np.unwrap(np.arctan2(d[:, 0], -d[:, 2]))), 2, mode='nearest')
        p = gaussian_filter1d(np.degrees(np.arcsin(np.clip(d[:, 1], -1, 1))), 2, mode='nearest'); V = r(e); w = np.stack([r(y) * np.cos(np.radians(p)), r(p)], -1); A = np.linalg.norm(r(V), axis=1)[6:-6]; J = np.linalg.norm(r(w), axis=1)[6:-6]; v = np.linalg.norm(V, axis=1); i, k = A.argmax(), J.argmax()
        n = lambda x, m: int(sum(1 for a_, b_ in zip(*(lambda s: (s[:-1], s[1:]))([q for q in np.split(x, np.where(np.diff(np.sign(x)) != 0)[0] + 1) if np.abs(q).max() > m])) if np.sign(a_[0]) != np.sign(b_[0])))
        print(f'  {c0 / 60:6.2f} .. {c1 / 60:6.2f} s: {v.min():5.1f} .. {v.max():5.1f} m/s, hardest {A[i]:5.1f} m/s2 at {(c0 + 6 + i) / 60:6.2f}; looks round at most {np.linalg.norm(w, axis=1).max():4.0f} deg/s, hardest {J[k]:5.0f} deg/s2 at {(c0 + 6 + k) / 60:6.2f}; turns back {n(w[:, 0], 3)} / {n(w[:, 1], 3)} times')
    sys.exit()
T = os.environ.get('TAKE', 'build/trshot/video/take'); FPS = 60; j = json.load(open(f'{T}/take.json')); N = j['frames']
import even; paths = {}
for q in j['seq']: paths[q['clip']] = np.array([[float(v) for v in (l.split() + ['0'] * 13)[:13]] for l in open(f"{T}/{q['clip']}.path") if l[0] != '#'])
E, Y, P, R, F, who, _ = even.timeline(paths, j['seq'], N); ix = np.arange(N)
# how near what it sees is: its height over the land, as much of it as it looks down to; 3 m at least
sys.argv, ARGS = sys.argv[:1] + ['none'], sys.argv[1:]
src = open('tools/video/one_take.py', encoding='utf8').read(); i = src.index('def ground(p):'); import subprocess; exec(src[i:src.index('\ndef ', i + 5)])
k = np.arange(0, N, 6); H = np.interp(ix, k, E[k, 1] - ground(E[k][:, [0, 2]])); H = np.maximum(gaussian_filter1d(H, 8), 3.0)
g = lambda v, s=2.0: gaussian_filter1d(v, s, axis=0); rate = lambda v: np.gradient(v, axis=0) * FPS
c = np.cos(np.radians(P)); wy, wp, wr = rate(g(Y)) * c, rate(g(P)), rate(g(R)); V = rate(g(E)); v = np.linalg.norm(V, axis=1); wide = F / 70.0
flow = V / H[:, None] * 57.3      # (what goes by under it, degrees a second)
turn = np.stack([wy, wp, .5 * wr], -1) / wide[:, None]; jt = np.linalg.norm(rate(turn), axis=1); jv = np.linalg.norm(rate(V), axis=1) / H * 57.3; pace = np.hypot(np.linalg.norm(flow, axis=1), np.linalg.norm(turn, axis=1)); js = jt / (40 + pace); jm = jv / (40 + pace)
def peaks(x, least, apart=45): m = maximum_filter1d(x, 2 * apart + 1); return [i for i in np.where((x == m) & (x > least))[0]]
most = int(ARGS[0]) if ARGS else 12; at_ = lambda n: f'{int(n / FPS) // 60}:{n / FPS % 60:05.2f} {who[n]:16s}'
if len(ARGS) == 2:      # (one clip's speed and how fast it looks round, four times a second)
    k = [n for n in range(N) if ARGS[1] in who[n]][::15]; print(' '.join(f'{n / FPS:.1f}:{v[n]:.0f}/{math.hypot(wy[n], wp[n]):.0f}' for n in k)); sys.exit()
if len(ARGS) > 2:
    for n in range(int(float(ARGS[1]) * FPS), int(float(ARGS[2]) * FPS), 4): print(at_(n), f'eye {E[n][0]:9.1f} {E[n][1]:7.1f} {E[n][2]:9.1f}  over {H[n]:6.1f}  {v[n]:6.1f} m/s  yaw {Y[n]:7.1f} ({wy[n]:6.1f}/s)  pitch {P[n]:6.1f} ({wp[n]:6.1f}/s)  roll {R[n]:5.1f} ({wr[n]:5.1f}/s)  fov {F[n]:4.1f}  jolt {js[n]:4.1f} {jm[n]:4.1f}')
    sys.exit()
def show(name, x, L, tell): L = sorted(L, key=lambda i: -x[i]); print(f'{name}: {len(L)}'); [print('  ', at_(i), tell(i)) for i in sorted(L[:most])]
show('JOLT of the head', js, peaks(js, 2.5), lambda i: f'{jt[i]:5.0f} deg/s2 at {np.linalg.norm(turn[i]):4.0f} deg/s ({js[i]:.1f})')
show('JOLT of its way', jm, peaks(jm, 3.0), lambda i: f'{v[i]:5.0f} m/s, {np.linalg.norm(rate(V)[i]):5.0f} m/s2, {H[i]:4.0f} m over the land ({jm[i]:.1f})')
def backs(a, w, name, big):      # one way and back: both more than `big` degrees a second within 1.5 s
    L = []; s = np.sign(np.where(np.abs(w) > .6, w, 0)); last = None; i = 0
    while i < N:
        if s[i] == 0: i += 1; continue
        e = i
        while e < N and s[e] == s[i]: e += 1
        seg = (i, e, np.abs(w[i:e]).max(), abs(a[e - 1] - a[i]), s[i])
        if last and last[4] != seg[4] and min(last[2], seg[2]) > big and min(last[3], seg[3]) > .8 and (i - last[1]) < 40 and min(e - i, last[1] - last[0]) < 75: L.append((i, min(last[2], seg[2]), last, seg))
        if seg[3] > .3: last = seg
        i = e
    print(f'BACK in {name}: {len(L)}')
    for i, m, a_, b_ in sorted(sorted(L, key=lambda l: -l[1])[:most]): print('  ', at_(i), f'{a_[3]:5.1f} deg at {a_[2]:3.0f}/s, then back {b_[3]:5.1f} at {b_[2]:3.0f}/s')
backs(Y, wy, 'yaw', 5); backs(P, wp, 'pitch', 4); backs(R, wr, 'roll', 4)
f = g(np.log(np.linalg.norm(flow, axis=1) + 4), 6); W = 120; L = []
for i in range(W, N - W):
    if f[i] == f[i - 30:i + 31].min():
        d = min(f[i - W:i].max(), f[i + 1:i + W].max()) - f[i]
        if d > .55: L.append((i, d))
print(f'STOP and go: {len(L)}'); [print('  ', at_(i), f'down to {v[i]:4.0f} m/s, 1/{math.exp(d):.1f} of before and after') for i, d in sorted(sorted(L, key=lambda l: -l[1])[:most])]

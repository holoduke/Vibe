"""real_gait.py: how the game's people move against how real people moved when they were recorded.

  real_gait.py real <out.json> [--mocap=<dir>] [--lafan=<lafan1.zip>]     measure the recordings (100STYLE, CMU, Bandai, LaFAN1)
  real_gait.py game <real.json> <bodies.csv> [--who=player|people] [-v]     measure VIBE_DUMP_BODIES=<bodies.csv> and set them side by side

Both sides go through the same measure, from the places of 17 joints only: two seconds at a time where the pace and the way are even, sorted by
the pace. Lengths are for a leg (hip to ankle) of 0.86 m. A number of the game's that lies outside what 80 of 100 recorded windows had is
marked: `<<` under it, `>>` over it. Nothing of a recording leaves this machine but these averages (docs/animation/real_people.md).
"""
import csv, glob, io, json, os, sys, zipfile
import numpy as np

J = ['neck', 'head', 'lsh', 'rsh', 'lel', 'rel', 'lwr', 'rwr', 'lhip', 'rhip', 'lkn', 'rkn', 'lan', 'ran', 'lto', 'rto', 'hips']
LEG = 0.86
FPS = 60.0
NAMES = {
    'lafan': 'Neck Head LeftArm RightArm LeftForeArm RightForeArm LeftHand RightHand LeftUpLeg RightUpLeg LeftLeg RightLeg LeftFoot RightFoot LeftToe RightToe Hips',
    '100style': 'Neck Head LeftShoulder RightShoulder LeftElbow RightElbow LeftWrist RightWrist LeftHip RightHip LeftKnee RightKnee LeftAnkle RightAnkle LeftToe RightToe Hips',
    'bandai': 'Neck Head UpperArm_L UpperArm_R LowerArm_L LowerArm_R Hand_L Hand_R UpperLeg_L UpperLeg_R LowerLeg_L LowerLeg_R Foot_L Foot_R Toes_L Toes_R Hips',
    'cmu': 'Neck Head LeftArm RightArm LeftForeArm RightForeArm LeftHand RightHand LeftUpLeg RightUpLeg LeftLeg RightLeg LeftFoot RightFoot LeftToeBase RightToeBase Hips',
}
STYLED = {91, 104, 105, 111, 113, 114, 120, 132, 136, 137, 139, 141, 143, 144}      # (CMU's acted walks: a robot's, a drunk's)
BINS = [('stroll', .6, 1.1), ('walk', 1.1, 1.6), ('brisk', 1.6, 2.2), ('jog', 2.5, 3.5), ('run', 3.5, 5.0), ('sprint', 5.0, 8.5)]


def read_bvh(text):
    """-> names, positions [frames, joints, 3] in the file's unit, fps"""
    head, tail = text.split('MOTION', 1)
    names, parents, offsets, chans, stack, end = [], [], [], [], [], False
    for line in head.splitlines():
        w = line.split()
        if not w: continue
        if w[0] in ('ROOT', 'JOINT'):
            names.append(w[1]); parents.append(stack[-1] if stack else -1); offsets.append((0, 0, 0)); chans.append([])
        elif w[0] == 'End': end = True
        elif w[0] == '{':
            stack.append(-2 if end else len(names) - 1)
        elif w[0] == '}':
            if stack.pop() == -2: end = False
        elif w[0] == 'OFFSET' and not end: offsets[-1] = tuple(float(x) for x in w[1:4])
        elif w[0] == 'CHANNELS' and not end: chans[-1] = w[2:]
    lines = tail.strip().splitlines()
    fps = 1.0 / float(lines[1].split(':')[1])
    data = np.array(' '.join(lines[2:]).split(), dtype=np.float32).reshape(int(lines[0].split(':')[1]), -1)
    n = len(data); R = [None] * len(names); P = np.zeros((n, len(names), 3), np.float32); c = 0
    for j, nm in enumerate(names):
        t = np.tile(np.array(offsets[j], np.float32), (n, 1)); r = np.tile(np.eye(3, dtype=np.float32), (n, 1, 1))
        for ch in chans[j]:
            v = data[:, c]; c += 1
            a = 'XYZ'.index(ch[0])
            if ch.endswith('position'): t[:, a] = v
            else:
                s, k = np.sin(np.radians(v)), np.cos(np.radians(v)); m = np.zeros((n, 3, 3), np.float32); u, w = (a + 1) % 3, (a + 2) % 3
                m[:, a, a] = 1; m[:, u, u] = k; m[:, w, w] = k; m[:, u, w] = -s; m[:, w, u] = s
                r = r @ m
        p = parents[j]
        if p < 0: P[:, j], R[j] = t, r
        else: P[:, j] = P[:, p] + np.einsum('nij,nj->ni', R[p], t); R[j] = R[p] @ r
    return names, P, fps


def pick(names, P, fps, src):
    """the 17 joints, 60 a second, metres for a leg of LEG"""
    X = P[:, [names.index(x) for x in NAMES[src].split()]].astype(np.float64)
    return fit(X, fps)


def fit(X, fps):
    leg = np.median(np.linalg.norm(X[:, 8] - X[:, 10], axis=1) + np.linalg.norm(X[:, 10] - X[:, 12], axis=1))
    X = X * (LEG / leg)
    n = int(len(X) / fps * FPS)
    if n < 20: return X[:0]
    t = np.arange(n) * fps / FPS; i = np.clip(t.astype(int), 0, len(X) - 2); f = np.clip(t - i, 0, 1)[:, None, None]
    return X[i] * (1 - f) + X[i + 1] * f


def smooth(v, s):
    from scipy.ndimage import gaussian_filter1d
    return gaussian_filter1d(v, s * FPS, axis=0, mode='nearest')


def bend(a, b, c):
    u, w = a - b, c - b
    return 180 - np.degrees(np.arccos(np.clip((u * w).sum(-1) / np.maximum(np.linalg.norm(u, axis=-1) * np.linalg.norm(w, axis=-1), 1e-6), -1, 1)))


def measure(X, fwd):
    """one window of even movement: {name: number}"""
    g = lambda j: X[:, J.index(j)]
    f = np.array([fwd[0], 0, fwd[1]]); s = np.array([-fwd[1], 0, fwd[0]]); up = np.array([0, 1.0, 0])      # (ahead, his right, up)
    hip = (g('lhip') + g('rhip')) / 2; out = {}
    pitch = lambda v: np.degrees(np.arctan2(v @ f, np.maximum(v @ up, 1e-6)))
    out['trunk forward, deg'] = np.mean(pitch(g('neck') - hip))
    out['trunk rocks, deg'] = np.ptp(pitch(g('neck') - hip))
    out['head over neck, deg'] = np.mean(pitch(g('head') - g('neck')))
    # steps: the ankles pass each other
    d = (g('lan') - g('ran')) @ f; d = d - np.mean(d); z = np.where(np.sign(d[1:]) != np.sign(d[:-1]))[0]; z = [q for m, q in enumerate(z) if m == 0 or q - z[m - 1] > .1 * FPS]
    if len(z) < 3: return None
    rate = (len(z) - 1) / ((z[-1] - z[0]) / FPS); v = np.linalg.norm((hip[-1] - hip[0])[[0, 2]]) / (len(X) / FPS)
    out['steps a second'] = rate; out['step length, m'] = v / rate
    low = min(np.percentile(g('lto')[:, 1], 5), np.percentile(g('rto')[:, 1], 5))
    st = []
    for an, to in (('lan', 'lto'), ('ran', 'rto')):
        sp = np.minimum(np.linalg.norm(np.gradient(g(an), axis=0), axis=1), np.linalg.norm(np.gradient(g(to), axis=0), axis=1)) * FPS
        st.append(sp < .22 * v + .12)
    out['foot on the ground, %'] = 100 * np.mean(st)
    hw = lambda a: np.degrees(np.arctan2((g(a + 'kn') - g(a + 'hip')) @ f, -((g(a + 'kn') - g(a + 'hip')) @ up)))
    out['thigh ahead, deg'] = np.mean([np.percentile(hw(a), 97) for a in 'lr']); out['thigh behind, deg'] = np.mean([np.percentile(hw(a), 3) for a in 'lr'])
    kn = [bend(g(a + 'hip'), g(a + 'kn'), g(a + 'an')) for a in 'lr']
    out['knee bent most, deg'] = np.mean([np.percentile(k, 97) for k in kn]); out['knee straightest, deg'] = np.mean([np.percentile(k, 3) for k in kn])
    out['knee under load, deg'] = np.mean([k[q].mean() for k, q in zip(kn, st) if q.any()] or [np.nan])
    out['toe lifted, cm'] = 100 * np.mean([np.percentile(g(a + 'to')[:, 1], 97) for a in 'lr']) - 100 * low
    out['heel lifted, cm'] = 100 * np.mean([np.ptp(g(a + 'an')[:, 1]) for a in 'lr'])
    out['feet apart, cm'] = 100 * abs(np.mean((g('ran') - g('lan')) @ s))
    out['hips up and down, cm'] = 100 * np.mean([np.ptp(hip[z[i]:z[i + 2], 1]) for i in range(len(z) - 2)])
    line = lambda y: y - np.linspace(y[0], y[-1], len(y)); out['hips side to side, cm'] = 100 * (np.percentile(line(hip @ s), 95) - np.percentile(line(hip @ s), 5))
    out['hips height, leg'] = np.mean(hip[:, 1] - low) / LEG
    tk = (g('neck') - hip); tk = tk / np.linalg.norm(tk, axis=1)[:, None]
    for a, nm in (('l', 'left'), ('r', 'right')):
        u = g(a + 'el') - g(a + 'sh'); ah = (u @ f) - (u * tk).sum(1) * (tk @ f); dn = -(u * tk).sum(1); w = np.degrees(np.arctan2(ah, np.maximum(dn, 1e-6)))
        out[nm + ' arm swings, deg'] = np.percentile(w, 97) - np.percentile(w, 3); out[nm + ' arm middle, deg'] = np.mean(w)
        e = bend(g(a + 'sh'), g(a + 'el'), g(a + 'wr')); out[nm + ' elbow bent, deg'] = np.mean(e); out[nm + ' elbow opens, deg'] = np.percentile(e, 97) - np.percentile(e, 3)
        sd = s if a == 'r' else -s; out[nm + ' hand out from hip, cm'] = 100 * np.mean((g(a + 'wr') - g(a + 'hip')) @ sd)
    yaw = lambda a, b: np.unwrap(np.arctan2((g(b) - g(a)) @ f, (g(b) - g(a)) @ s)); ys, yh = np.degrees(yaw('lsh', 'rsh')), np.degrees(yaw('lhip', 'rhip'))
    sw = lambda y: np.percentile(y, 96) - np.percentile(y, 4)
    out['shoulders turn, deg'] = sw(ys); out['pelvis turns, deg'] = sw(yh); out['shoulders against pelvis, deg'] = sw(ys - yh)
    roll = lambda a, b: np.degrees(np.arcsin(np.clip((g(b) - g(a)) @ up / np.linalg.norm(g(b) - g(a), axis=1), -1, 1)))
    out['pelvis drops, deg'] = sw(roll('lhip', 'rhip'))
    hd = g('head'); hh = hd - smooth(hd, .5); out['head up and down, cm'] = 100 * (np.percentile(hh[:, 1], 97) - np.percentile(hh[:, 1], 3))
    # left and right: how alike two steps are (1: a machine's)
    a, b = np.diff(z)[::2], np.diff(z)[1::2]
    if len(a) and len(b): out['left / right step time'] = max(np.mean(a), np.mean(b)) / min(np.mean(a), np.mean(b))
    out['speed'] = v
    return out


def windows(X):
    """even movement: two seconds of a walk, 1.3 of a run (a hall is short)"""
    for m in windows_of(X, 2.0, .5):
        if m['speed'] < 2.4: yield m
    for m in windows_of(X, 1.3, .3):
        if m['speed'] >= 2.4: yield m


def windows_of(X, secs, hop):
    if len(X) < secs * FPS: return
    hip = smooth((X[:, 8] + X[:, 9]) / 2, .25)[:, [0, 2]]; vel = np.gradient(hip, axis=0) * FPS; sp = np.linalg.norm(vel, axis=1)
    lr = (X[:, 9] - X[:, 8])[:, [0, 2]]; n = int(secs * FPS)
    for i in range(0, len(X) - n, int(hop * FPS)):
        q = sp[i:i + n]
        if q.mean() < .5 or np.ptp(q) > .25 * q.mean() + .1: continue
        h = np.unwrap(np.arctan2(vel[i:i + n, 1], vel[i:i + n, 0]))
        if np.ptp(smooth(h, .2)) > .30: continue
        f = vel[i:i + n].mean(0); f = f / np.linalg.norm(f); side = np.array([-f[1], f[0]])      # (x ahead, z his right when y is up: right = f x up)
        r = lr[i:i + n].mean(0); r = r / np.linalg.norm(r)
        if r @ side < .9: continue                                                                    # (backwards, sideways: not here)
        m = measure(X[i:i + n], f)
        if m: yield m


def hands_on_gun(X):
    """aiming: both hands ahead of the chest, near each other, not far under the shoulders"""
    f = np.cross(X[:, 3] - X[:, 2], [0, 1.0, 0]); f = -f / np.linalg.norm(f, axis=1)[:, None]; sh = (X[:, 2] + X[:, 3]) / 2; w = (X[:, 6] + X[:, 7]) / 2 - sh
    if np.mean(((X[:, 14] + X[:, 15] - X[:, 12] - X[:, 13]) * f).sum(1)) < 0: f = -f
    return ((w * f).sum(1) > .22) & (w[:, 1] > -.22) & (np.linalg.norm(X[:, 6] - X[:, 7], axis=1) < .55)


def real(out, mocap, lafan):
    res = {}
    def add(person, src, text):
        for m in windows(pick(*read_bvh(text), src)):
            for nm, lo, hi in BINS:
                if lo <= m['speed'] < hi: res.setdefault(nm, {}).setdefault(person, []).append(m)
    for n in ('Neutral_FW', 'Neutral_FR', 'StartStop_FW', 'StartStop_FR'):
        add('100style', '100style', open(f"{mocap}/100style/100STYLE/{n.split('_')[0]}/{n}.bvh").read())
    for p in sorted(glob.glob(mocap + '/cmu/bvh/*.bvh')) + sorted(glob.glob(mocap + '/cmu_gait/*.bvh')):
        if int(os.path.basename(p)[:-4].split('_')[0]) not in STYLED: add('cmu' + os.path.basename(p).split('_')[0], 'cmu', open(p).read())
    for k in ('run_normal', 'walk_normal', 'walk_masculine', 'run_masculine', 'walk_feminine', 'run_feminine'):
        for p in sorted(glob.glob(mocap + '/bandai/**/dataset-2_%s_*.bvh' % k, recursive=True))[:30]: add('bandai_' + k.split('_')[1], 'bandai', open(p).read())
    with zipfile.ZipFile(lafan) as z:
        for nm in sorted(z.namelist()):
            if nm.startswith(('walk1', 'walk3', 'run1', 'run2', 'sprint1')): add('lafan' + nm[-5], 'lafan', z.read(nm).decode())
    table = {}
    for b, by in res.items():
        allm = [m for ms in by.values() for m in ms]; t = {}
        for k in allm[0]:
            # everybody weighs the same: a long take of one person is not ten people
            v = np.concatenate([np.array([m[k] for m in ms if k in m and np.isfinite(m[k])]) for ms in by.values()]); w = np.concatenate([np.full(sum(1 for m in ms if k in m and np.isfinite(m[k])), 1 / max(len(ms), 1)) for ms in by.values()])
            o = np.argsort(v); c = np.cumsum(w[o]) / w.sum(); t[k] = [float(v[o][np.searchsorted(c, q)]) for q in (.1, .5, .9)]
        table[b] = {'n': {s: len(ms) for s, ms in by.items()}, 'm': t, 'each': {s: {k: float(np.median([m[k] for m in ms if k in m])) for k in allm[0]} for s, ms in by.items()}}
    json.dump(table, open(out, 'w'), indent=1)
    for b in [x[0] for x in BINS]:
        if b in table: print(f"{b}: {sum(table[b]['n'].values())} windows of {len(table[b]['n'])} people")


def game(real_json, path, who, verbose):
    table = json.load(open(real_json)); by = {}
    with open(path, newline='') as fh:
        r = csv.reader(fh)
        for row in r:
            try: by.setdefault(row[1], []).append((float(row[0]), [float(x) for x in row[5:5 + 51]], row[2], row[3]))
            except (ValueError, IndexError): pass
    got = {}; people = {}
    for who_id, rows in by.items():
        if who_id.startswith('player') != (who == 'player'): continue
        t = np.array([x[0] for x in rows]); X = np.array([x[1] for x in rows if len(x[1]) == 51]); t = t[:len(X)]; X = X.reshape(len(X), 17, 3)
        for seg in np.split(np.arange(len(t)), np.where(np.diff(t) > .12)[0] + 1):
            if len(seg) < 60: continue
            n = int((t[seg[-1]] - t[seg[0]]) * FPS); g = t[seg[0]] + np.arange(n) / FPS; i = np.clip(np.searchsorted(t[seg], g, 'right') - 1, 0, len(seg) - 2)
            a, b = t[seg][i], t[seg][i + 1]; f = np.clip((g - a) / np.maximum(b - a, 1e-6), 0, 1)[:, None, None]; Y = X[seg][i] * (1 - f) + X[seg][i + 1] * f
            for m in windows(fit(Y, FPS)):
                for nm, lo, hi in BINS:
                    if lo <= m['speed'] < hi: got.setdefault(nm, []).append(m); people.setdefault(nm, set()).add(who_id)
    for b in [x[0] for x in BINS]:
        if b not in got or b not in table: continue
        print(f"\n== {b}: {len(got[b])} windows of {len(people[b])} of the game's, recorded {sum(table[b]['n'].values())} of {len(table[b]['n'])} people\n{'':32s} {'recorded (10 - 50 - 90 %)':>28s}   {'the game':>22s}")
        for k, (lo, mid, hi) in table[b]['m'].items():
            v = np.array([m[k] for m in got[b] if k in m and np.isfinite(m[k])])
            if not len(v): continue
            q = np.percentile(v, [10, 50, 90]); mark = '<<' if q[1] < lo else '>>' if q[1] > hi else '  '
            if verbose or mark != '  ': print(f"{k:32s} {lo:8.2f} {mid:8.2f} {hi:8.2f}   {q[0]:8.2f} {q[1]:8.2f} {q[2]:8.2f} {mark}")


if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if not x.startswith('-')]; o = dict(x[2:].split('=', 1) for x in sys.argv[1:] if x.startswith('--') and '=' in x)
    if a[:1] == ['real']: real(a[1], o.get('mocap', 'C:/Users/gillis/dev/mocap'), o.get('lafan', 'assets/lafan/lafan1.zip'))
    elif a[:1] == ['game']: game(a[1], a[2], o.get('who', 'people'), '-v' in sys.argv)
    else: print(__doc__)

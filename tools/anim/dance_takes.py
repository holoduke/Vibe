# REAL DANCERS ON THE BAR'S FLOOR (2026-12-31, the owner: "animations in dance bar scene beach are like drunk zombies"): takes of the AIST++ dance motions
# (professional dancers to music of a known tempo; annotations by Google LLC, CC BY 4.0: docs/credits.md) made into loops of whole bars, a BVH each, which
# `vibe_animcook --dance-pack <dir> assets/character/soldier.qanim assets/character/dance_motion.qanim` cooks (docs/animation/actions.md "Real dancers").
#   python -I tools/anim/dance_takes.py survey <motions.zip> [<genre letters>]       every take: tempo, arms up, how low, how far, how even, its best loops
#   python -I tools/anim/dance_takes.py sheet <motions.zip> <out.png> <take>[:<first beat>:<beats>] ..      stick figures, a row a take
#   python -I tools/anim/dance_takes.py make <motions.zip> <out dir>                 the chosen ones (CHOSEN)
import io, math, os, pickle, sys, zipfile
import numpy as np
from scipy.ndimage import gaussian_filter1d

class Tables(pickle.Unpickler):      # (a pickle can run anything: only numpy's own tables are let in)
    OK = {('numpy.core.multiarray', '_reconstruct'), ('numpy._core.multiarray', '_reconstruct'), ('numpy', 'ndarray'), ('numpy', 'dtype'), ('numpy.core.multiarray', 'scalar'), ('numpy._core.multiarray', 'scalar')}
    def find_class(self, m, n):
        if (m, n) not in self.OK: raise pickle.UnpicklingError(f'{m}.{n} in a take')
        return super().find_class(m, n)

# (the 22 joints of the body: name, parent, place from it in the rest pose, metres; +y up, +z forward, +x the body's left)
J = [('Hips', -1, (0, 0, 0)), ('L_Hip', 0, (.082372, -.089938, -.003102)), ('R_Hip', 0, (-.078782, -.089938, -.003102)), ('Spine1', 0, (.001795, .094186, .003507)), ('L_Knee', 1, (.019260, -.377317, -.010454)), ('R_Knee', 2, (-.017276, -.377413, -.010454)),
     ('Spine2', 3, (0, .122622, -.002541)), ('L_Ankle', 4, (.001238, -.398138, -.052122)), ('R_Ankle', 5, (.000855, -.398139, -.052122)), ('Spine3', 6, None), ('L_Foot', 7, (.012558, -.071640, .142706)), ('R_Foot', 8, (-.012182, -.071705, .142706)),
     ('Neck', 9, None), ('L_Collar', 9, None), ('R_Collar', 9, None), ('Head', 12, None), ('L_Shoulder', 13, None), ('R_Shoulder', 14, None), ('L_Elbow', 16, None), ('R_Elbow', 17, None), ('L_Wrist', 18, None), ('R_Wrist', 19, None)]
def body(bvh):
    """The rest pose of the body the cook reads: from one of its own files."""
    name = None; off = {}; end = False
    for l in open(bvh):
        w = l.split()
        if not w: continue
        if w[0] in ('ROOT', 'JOINT'): name = w[1]; end = False
        elif w[0] == 'End': end = True
        elif w[0] == 'OFFSET' and not end: off[name] = tuple(float(v) for v in w[1:4])
        elif w[0] == 'MOTION': break
    return off
BODY = body(os.environ.get('BODY_BVH', 'C:/Users/gillis/dev/mocap/hy_dance/twist.bvh')); OFF = np.array([BODY[n] for n, *_ in J]); PAR = [p for _, p, _ in J]; IX = {n: i for i, (n, *_) in enumerate(J)}

def rot(v):
    a = np.linalg.norm(v, axis=-1, keepdims=True); k = v / np.maximum(a, 1e-9); a = a[..., None]; z = np.zeros(v.shape[:-1])
    K = np.stack([z, -k[..., 2], k[..., 1], k[..., 2], z, -k[..., 0], -k[..., 1], k[..., 0], z], -1).reshape(*v.shape[:-1], 3, 3); return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * (K @ K)
def aa(R):
    q = np.empty(R.shape[:-2] + (4,)); t = np.trace(R, axis1=-2, axis2=-1); q[..., 0] = np.sqrt(np.maximum(1 + t, 0)) / 2
    for i, (a, b) in enumerate([(2, 1), (0, 2), (1, 0)]): q[..., i + 1] = np.copysign(np.sqrt(np.maximum(1 + 2 * R[..., i, i] - t, 0)) / 2, R[..., a, b] - R[..., b, a])
    return q / np.linalg.norm(q, axis=-1, keepdims=True)
def places(R, root):
    """Every joint's place and turn in the world."""
    n = len(R); W = np.empty((n, 22, 3, 3)); P = np.empty((n, 22, 3))
    for j in range(22):
        p = PAR[j]
        if p < 0: W[:, j] = R[:, j]; P[:, j] = root
        else: W[:, j] = W[:, p] @ R[:, j]; P[:, j] = P[:, p] + (W[:, p] @ OFF[j])
    return P, W
HOUSE = [110, 115, 120, 125, 130, 135]
def tempo(name): m = name.split('_')[4]; k = int(m[3]); return HOUSE[k] if m[1:3] == 'HO' else 80 + 10 * k
def take(z, name):
    d = Tables(io.BytesIO(z.read(f'motions/{name}.pkl'))).load(); v = d['smpl_poses'].reshape(-1, 24, 3)[:, :22]; t = d['smpl_trans'] / np.ravel(d['smpl_scaling'])[0]
    return rot(v), t
def names(z): return sorted(n[8:-4] for n in z.namelist() if n.startswith('motions/') and n.endswith('.pkl'))
FPS = 60.0
def loops(P, bpm, lens=(8, 16)):
    """Where in it a loop of whole beats comes back to itself best: (seam in cm: the largest joint's jump, first beat, beats)."""
    per = 60 * FPS / bpm; n = len(P); h = P[:, 0].copy(); L = []
    face = np.unwrap(np.arctan2(*(P[:, IX['L_Hip'], [2, 0]] - P[:, IX['R_Hip'], [2, 0]]).T)) if False else None
    for b in lens:
        for a in range(0, 17 - b):
            i, j = int(round(a * per)), int(round((a + b) * per)); j = min(j, n - 1)
            if j - i < b * per - 4 or i >= n: continue
            A, B = P[i] - P[i, 0] * [1, 0, 1], P[j] - P[j, 0] * [1, 0, 1]; L.append((100 * np.linalg.norm(A - B, axis=1).max(), a, b, 100 * np.linalg.norm((h[j] - h[i])[[0, 2]])))
    return sorted(L)
# (name in the game, its take, the beat it begins on, how many beats; how hard and at what pace each is danced: engine/bar_crowd.h kDances. None that waves its arms in the
#  air - the owner, 2026-12-09 - none that goes down on the floor, none that turns its back on the others)
CHOSEN = [
 ('dancer_cross_slow', 'gLH_sBM_cAll_d16_mLH0_ch02', 1, 8), ('dancer_easy', 'gPO_sBM_cAll_d10_mPO0_ch02', 5, 8), ('dancer_hands', 'gPO_sBM_cAll_d11_mPO1_ch05', 5, 8), ('dancer_house_easy', 'gHO_sBM_cAll_d20_mHO5_ch05', 7, 8),
 ('dancer_house_walk', 'gHO_sBM_cAll_d20_mHO5_ch06', 2, 8), ('dancer_hips', 'gLH_sBM_cAll_d17_mLH4_ch08', 2, 8),
 ('dancer_step', 'gLH_sBM_cAll_d16_mLH1_ch01', 3, 8), ('dancer_bounce', 'gHO_sBM_cAll_d19_mHO0_ch01', 4, 8), ('dancer_cross', 'gHO_sBM_cAll_d19_mHO0_ch02', 3, 8), ('dancer_house_side', 'gHO_sBM_cAll_d20_mHO4_ch02', 3, 8),
 ('dancer_sway', 'gHO_sBM_cAll_d21_mHO2_ch01', 4, 8), ('dancer_two', 'gLO_sBM_cAll_d13_mLO2_ch05', 5, 8), ('dancer_side', 'gPO_sBM_cAll_d11_mPO5_ch02', 6, 8),
 ('dancer_swing', 'gHO_sBM_cAll_d20_mHO5_ch03', 5, 8), ('dancer_knee', 'gMH_sBM_cAll_d23_mMH4_ch02', 5, 8), ('dancer_lunge', 'gMH_sBM_cAll_d24_mMH3_ch02', 3, 8), ('dancer_skate', 'gLO_sBM_cAll_d13_mLO2_ch07', 3, 8),
 ('dancer_wide', 'gLH_sBM_cAll_d18_mLH3_ch02', 5, 8), ('dancer_party', 'gMH_sBM_cAll_d24_mMH2_ch01', 6, 8)]
LATE = .15      # (the music's beat falls so much of a beat after a take's first picture: where the hips of the house and hip-hop takes are lowest and their limbs slowest, taken together)
def calm(R, s=1.3):
    """The trembling of a body worked out from video taken off: every turn averaged over some hundredths of a second."""
    q = aa(R)
    for i in range(1, len(q)): q[i] *= np.where((q[i] * q[i - 1]).sum(-1, keepdims=True) < 0, -1, 1)
    q = gaussian_filter1d(q, s, axis=0, mode='nearest'); q /= np.linalg.norm(q, axis=-1, keepdims=True); w, x, y, z = np.moveaxis(q, -1, 0)
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)], -1).reshape(*q.shape[:-1], 3, 3)
def upright(R):
    """A dancer on a stage bends over his steps and looks at the floor; a guest at a bar stands up straight and looks at the others: the trunk's mean lean down to
    some 6 degrees, the head's mean look a little below the horizon. What the back and the head do about that mean stays."""
    turn = lambda d: rot(np.array([[math.radians(d), 0, 0]]))[0]
    def lean(R):
        P, W = places(R, np.zeros((len(R), 3))); f = W[:, 0] @ [0, 0, 1.0]; f[:, 1] = 0; f /= np.linalg.norm(f, axis=1)[:, None]; u = P[:, IX['Neck']] - P[:, 0]; h = W[:, IX['Head']] @ [0, 0, 1.0]
        return np.degrees(np.arctan2((u * f).sum(1), u[:, 1])).mean(), np.degrees(np.arctan2(h[:, 1], (h * f).sum(1))).mean()
    R = R.copy(); a, _ = lean(R); d = max(0.0, .8 * (a - 6))
    for j, w in (('Spine1', .4), ('Spine2', .35), ('Spine3', .25)): R[:, IX[j]] = R[:, IX[j]] @ turn(-d * w)
    _, h = lean(R); k = float(np.clip(h + 4, -40, 40))
    for j in ('Neck', 'Head'): R[:, IX[j]] = R[:, IX[j]] @ turn(k * .5)
    b, h2 = lean(R); print(f'   lean {a:.0f} -> {b:.0f} degrees, the head looks {h:.0f} -> {h2:.0f}'); return R
def loose(R, g=.22):
    """The takes know no hands (the wrists never turn): a hand hangs a little from its forearm, up to some 12 degrees, instead of being a board on it."""
    R = R.copy(); P, W = places(R, np.zeros((len(R), 3)))
    for s in 'LR':
        e, w = IX[s + '_Elbow'], IX[s + '_Wrist']; f = P[:, w] - P[:, e]; f /= np.linalg.norm(f, axis=1)[:, None]; h = f - [0, g, 0]; h /= np.linalg.norm(h, axis=1)[:, None]
        ax = np.cross(f, h); sn = np.linalg.norm(ax, axis=1); by = rot(ax / np.maximum(sn, 1e-9)[:, None] * np.arctan2(sn, (f * h).sum(1))[:, None]); R[:, w] = np.swapaxes(W[:, e], 1, 2) @ by @ W[:, e] @ R[:, w]
    return R
# (which way a limb's last piece goes on: the cook lays the game's hand along it. It was "forward" for all of them, and every dancer's hand stood across his arm - the
#  owner, 2026-12-31: "check hands of dancing people. The wrists are weird")
ENDS = {'L_Wrist': (.09, 0, 0), 'R_Wrist': (-.09, 0, 0), 'Head': (0, .12, 0)}
def write_bvh(out, R, t):
    kids = {j: [k for k in range(22) if PAR[k] == j] for j in range(22)}; order = []; L = ['HIERARCHY']
    def put(j, d):
        order.append(j); tab = '\t' * d; o = OFF[j]; L.append(f"{tab}{'ROOT' if j == 0 else 'JOINT'} {J[j][0]}\n{tab}{{\n{tab}\tOFFSET {o[0]:.6f} {o[1]:.6f} {o[2]:.6f}\n{tab}\tCHANNELS " + ('6 Xposition Yposition Zposition ' if j == 0 else '3 ') + 'Zrotation Yrotation Xrotation')
        for k in kids[j]: put(k, d + 1)
        if not kids[j]: x = ENDS.get(J[j][0], (0, 0, .08)); L.append(f'{tab}\tEnd Site\n{tab}\t{{\n{tab}\t\tOFFSET {x[0]:g} {x[1]:g} {x[2]:g}\n{tab}\t}}')
        L.append(tab + '}')
    put(0, 0); y = np.arcsin(np.clip(-R[..., 2, 0], -1, 1)); e = np.degrees(np.stack([np.arctan2(R[..., 1, 0], R[..., 0, 0]), y, np.arctan2(R[..., 2, 1], R[..., 2, 2])], -1))
    L += ['MOTION', f'Frames: {len(R)}', f'Frame Time: {1 / FPS:.7f}']; open(out, 'w', newline='\n').write('\n'.join(L) + '\n' + '\n'.join(' '.join(f'{v:.5f}' for v in t[f]) + ' ' + ' '.join(f'{v:.4f}' for j in order for v in e[f, j]) for f in range(len(R))) + '\n')

if __name__ == '__main__':
    what, z = sys.argv[1], zipfile.ZipFile(sys.argv[2])
    if what == 'survey':
        print('take                                 bpm  s     hands-up  hips-low  roams  speed  jitter  loops (seam cm, first beat, beats, drift cm)')
        for n in names(z):
            if len(sys.argv) > 3 and n[1:3] not in sys.argv[3].split(','): continue
            R, t = take(z, n); P, W = places(R, t); up = np.maximum(P[:, IX['L_Wrist'], 1] - P[:, IX['L_Shoulder'], 1], P[:, IX['R_Wrist'], 1] - P[:, IX['R_Shoulder'], 1]); floor = np.percentile(np.minimum(P[:, IX['L_Ankle'], 1], P[:, IX['R_Ankle'], 1]), 5) - .07
            v = np.linalg.norm(np.diff(P - P[:, :1] * [1, 0, 1], axis=0), axis=2) * FPS; hf = P - gaussian_filter1d(P, 2, axis=0); q = loops(P, tempo(n))[:3]
            print(f"{n:36s} {tempo(n):3d} {len(P) / FPS:5.1f}  {(up > .05).mean() * 100:4.0f} %   {P[:, 0, 1].min() - floor:5.2f}  {np.ptp(P[:, 0, [0, 2]], axis=0).max():5.2f}  {v.mean():5.2f}  {np.sqrt((hf ** 2).sum(2)).mean() * 1000:5.1f}   " + '  '.join(f'{s:.0f}/{a}+{b}/{d:.0f}' for s, a, b, d in q))
    elif what == 'make':
        os.makedirs(sys.argv[3], exist_ok=True); L = []
        for name, n, a, b in CHOSEN:
            R, t = take(z, n); bpm = tempo(n); print(name); write_bvh(f'{sys.argv[3]}/{name}.bvh', loose(upright(calm(R))), gaussian_filter1d(t, 1.3, axis=0, mode='nearest')); L.append(f'{name} {bpm} {a + LATE:g} {b} {n}')
        open(f'{sys.argv[3]}/list.txt', 'w', newline='\n').write('\n'.join(L) + '\n'); print(len(L), 'takes in', sys.argv[3])
    elif what == 'sheet':
        from PIL import Image, ImageDraw
        rows = sys.argv[4:]; N, S = 16, 118; O = Image.new('RGB', (N * S + 220, len(rows) * S * 2), (18, 18, 22)); D = ImageDraw.Draw(O)
        bones = [(j, PAR[j]) for j in range(1, 22)]
        for r, s in enumerate(rows):
            n, *w = s.split(':'); a, b = (float(w[0]), float(w[1])) if w else (0, 16); bpm = tempo(n); R, t = take(z, n); P, W = places(R, t); per = 60 * FPS / bpm; f = np.clip(np.round((a + np.arange(N) * b / N) * per).astype(int), 0, len(P) - 1); D.text((4, r * S * 2 + 6), n + f'\n{bpm} bpm\nbeats {a:g}+{b:g}', fill=(255, 220, 90))
            y0 = np.percentile(P[:, [IX['L_Foot'], IX['R_Foot']], 1], 3); fw = W[f, 0] @ [0, 0, 1.0]; h = math.atan2(fw[:, 0].mean(), fw[:, 2].mean()); c, sn = math.cos(h), math.sin(h); m = P[f, 0].mean(0)
            for k, i in enumerate(f):
                q = P[i] - [m[0], y0, m[2]]; x, zz = q[:, 0] * c - q[:, 2] * sn, q[:, 0] * sn + q[:, 2] * c; hx, hz = x[0], zz[0]
                for v, (u, o) in enumerate(((x, hx * .6), (zz, hz * .6))):
                    X = 200 + k * S + S / 2 + (u - o) * 58; Y = r * S * 2 + (v + 1) * S - 6 - q[:, 1] * 58
                    for j, p in bones: D.line((X[j], Y[j], X[p], Y[p]), fill=(120, 200, 255) if 'L_' in J[j][0] else (255, 150, 110) if 'R_' in J[j][0] else (235, 235, 235), width=2)
                    D.ellipse((X[15] - 5, Y[15] - 11, X[15] + 5, Y[15] + 1), outline=(235, 235, 235))
        O.save(sys.argv[3]); print(sys.argv[3], O.size)

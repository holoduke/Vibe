"""What somebody does, from a table: where the hips go, where the shoes stand, where the hands are. The generator makes the rest of the body move like one.
    python kimodo_act.py --set cars --kimodo <repo> --textenc <text encoders> --out <dir> [--only a,b] [--seeds 0,1] [--count 6]
The tables: acts_<set>.py beside this file (`ACTS`: name -> dict). Everything is in the person's own frame at the start: r to his right, u up, f ahead, metres;
yaw in degrees, + to the right; 30 pictures a second.
  text    a sentence, or [(sentence, frames), ...]
  n       frames
  hips    [(frame, r, u, f, yaw, pitch, side)]    the hip joint; the trunk's lean forward and to the right in degrees. Smooth between the keys, held all along
  L, R    [(from, to, r, u, f, yaw)]              an ankle: standing there from .. to (from = to: passing there). Toes on the ground when u < .1, else level
  LH, RH  [(from, to, r, u, f)] or [(frame, r, u, f)]   a wrist: held there; four numbers: a point of a path the hand runs smoothly
  LK, RK  [(from, to, r, u, f)]                   a knee held there (kneeling)
  loop    True: the end is the beginning (the table's too)
  legs    "R", "L" or "LR": that leg solved to the ankle of the table (the generator keeps a leg that trails behind bent)
  back    how much of the table's back is put on the take afterwards (0 .. 1; class Body), grip: the same for the hands; elbows="down": they hang under a hand that is at the face
The tables count a standing person's hips at .94; this body's are at .99 with its knees at ease (.94 bent them by 50 degrees). `Act` adds what is missing by how high the hips are over the lower foot.
Writes <name>_<seed><a, b ..>.bvh, `count` takes a seed made in one go (soma_to_smplh.pl, then vibe_animcook --kimodo-pack), and prints how well each take kept to the table; `best.txt` has the best take of each."""
import argparse, importlib, os, sys, time
from pathlib import Path
import numpy as np
ap = argparse.ArgumentParser()
for k, v in dict(set='', kimodo='', textenc='', out='', only='', seeds='0', count='6', cfg='2.0,3.0', steps='100', back='.9').items(): ap.add_argument('--' + k, default=v)
TOE_F, TOE_Y, TRUNK = .135, .022, .44
gen = lambda v: np.array([-v[0], v[1], v[2]], float)
def smooth_track(keys):
    from scipy.interpolate import PchipInterpolator
    K = np.asarray(keys, float); return PchipInterpolator(K[:, 0], K[:, 1:], extrapolate=False) if len(K) > 1 else (lambda f: K[0, 1:])
def turn(v, yaw):
    c, s = np.cos(np.radians(yaw)), np.sin(np.radians(yaw)); return np.array([v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c])      # (r, u, f): + to the right
STOOP = -4.      # degrees: a back that stands easy, the neck over the hips (a table's 3 is that)
def trunk(h):
    p, s = np.radians(h[4] + STOOP * max(0., np.cos(np.radians(h[4])))), np.radians(h[5]); return h[:3] + turn(np.array([np.sin(s) * np.cos(p), np.cos(p) * np.cos(s), np.sin(p)]) * TRUNK, h[3])
def smooth(x, s):
    from scipy.ndimage import gaussian_filter1d
    return gaussian_filter1d(x, s, axis=0, mode='nearest')
def rot_between(a, b, w):
    """the shortest turn from a to b, w of it, as rotations"""
    from scipy.spatial.transform import Rotation as R
    a, b = a / np.linalg.norm(a, axis=-1, keepdims=True), b / np.linalg.norm(b, axis=-1, keepdims=True); c = np.cross(a, b); s = np.linalg.norm(c, axis=-1, keepdims=True)
    return R.from_rotvec(c / np.maximum(s, 1e-9) * np.arctan2(s, (a * b).sum(-1, keepdims=True)) * w)
class Body:
    """THE TABLE'S BACK AND HANDS PUT ON A TAKE. The generator keeps the feet and the hips' way, but it bends over whatever the hands do - twice as far as asked. So the back is turned
    upright again from the hips, the neck to its place (`back` of the way), the head half as much, and the arms are solved anew: the wrists where the table has them, else where they were."""
    def __init__(self, sk): self.names = list(sk.bone_order_names); self.J = {n: k for k, n in enumerate(self.names)}; self.par = [int(v) for v in sk.joint_parents]
    def under(self, j):
        out = {j}
        for k in range(len(self.par)):
            if self.par[k] in out: out.add(k)
        return out
    def put(self, o, act, back):
        J, par = self.J, self.par; P, G = o['posed_joints'].astype(float).copy(), o['global_rot_mats'].astype(float).copy(); T = len(P); P0 = P.copy()
        L = np.stack([np.zeros((T, 3)) if par[j] < 0 else np.einsum('tji,tj->ti', G[:, par[j]], P[:, j] - P[:, par[j]]) for j in range(len(par))], 1)
        want = np.stack([gen(trunk(h) - h[:3]) for h in act.h[:T]]); have = P[:, J['Neck1']] - P[:, J['Hips']]; chain = ['Spine1', 'Spine2', 'Chest']; share = {'Spine1': .4, 'Spine2': .75, 'Chest': 1.}
        full = rot_between(have, want, back).as_rotvec(); full = smooth(full, 2)
        from scipy.spatial.transform import Rotation as R
        head = self.under(J['Head']); chest = self.under(J['Chest'])
        for j in range(len(par)):
            n = self.names[j]; w = share.get(n, .5 if j in head else 1. if j in chest else 0.)
            if w: G[:, j] = R.from_rotvec(full * w).as_matrix() @ G[:, j]
        def fk(js):
            for j in js:
                if par[j] >= 0: P[:, j] = P[:, par[j]] + np.einsum('tij,tj->ti', G[:, par[j]], L[:, j])
        fk(range(len(par)))
        for side in ('Left', 'Right'):
            a, b, c = J[side + 'Arm'], J[side + 'ForeArm'], J[side + 'Hand']; goal = P0[:, c].copy(); w = np.zeros(T); at = np.zeros((T, 3)); pts = act.points.get(side + 'Hand', {})
            for f in range(T):
                if pts: g = min(pts, key=lambda q: abs(q - f)); w[f] = np.clip(1 - max(0, abs(g - f) - 2) / 9., 0, 1); at[f] = gen(pts[g])
            if pts:      # (between two points of a path: along it)
                ks = sorted(pts); v = np.array([gen(pts[k]) for k in ks]); near = np.array([min(abs(k - f) for k in ks) for f in range(T)]) <= 2
                for i in range(3): at[near, i] = np.interp(np.arange(T)[near], ks, v[:, i])
            w = smooth(w * w * (3 - 2 * w), 2)[:, None] * act.d.get('grip', .85); goal = goal * (1 - w) + smooth(at, 1) * w
            la, lb = np.linalg.norm(P[:, b] - P[:, a], axis=1), np.linalg.norm(P[:, c] - P[:, b], axis=1); d = goal - P[:, a]; D = np.linalg.norm(d, axis=1); far = np.minimum(D, .985 * (la + lb)); u = d / D[:, None]; goal = P[:, a] + u * far[:, None]
            pole = P[:, b] - P[:, a]; pole -= u * (pole * u).sum(1, keepdims=True); pole /= np.maximum(np.linalg.norm(pole, axis=1, keepdims=True), 1e-6); pole = smooth(pole, 2)
            if act.d.get('elbows') == 'down':      # (a hand at the face: the elbow hangs under it, a little out - the generator holds it level with the shoulder)
                hi = np.clip((goal[:, 1] - P[:, a, 1] + .40) / .30, 0, 1)[:, None]; pole = smooth(pole * (1 - hi) + (.3 + hi) * np.array([.38 if side == 'Left' else -.38, -1., .0]), 4)
            pole -= u * (pole * u).sum(1, keepdims=True); pole /= np.maximum(np.linalg.norm(pole, axis=1, keepdims=True), 1e-6)
            x = np.clip((la ** 2 - lb ** 2 + far ** 2) / (2 * far), -la, la); y = np.sqrt(np.maximum(la ** 2 - x ** 2, 0)); el = P[:, a] + u * x[:, None] + pole * y[:, None]
            r1 = rot_between(P[:, b] - P[:, a], el - P[:, a], 1.); arm = self.under(a); fore = self.under(b)
            old = P[:, c] - P[:, b]; r2 = rot_between(r1.apply(old), goal - el, 1.)
            for j in arm: G[:, j] = r1.as_matrix() @ G[:, j]
            for j in fore: G[:, j] = r2.as_matrix() @ G[:, j]
            fk(sorted(arm - {a}))
        for side in act.d.get('legs', ''):      # (a leg the generator does not stretch as far as the table asks: solved to its ankle, the foot's own turn kept)
            from scipy.interpolate import PchipInterpolator
            side = {'L': 'Left', 'R': 'Right'}[side]; a, b, c = J[side + 'Leg'], J[side + 'Shin'], J[side + 'Foot']; pts = act.points[side + 'Foot']; ks = sorted(pts); v = np.array([gen(pts[k]) for k in ks])
            goal = smooth(PchipInterpolator(ks, v)(np.clip(np.arange(T), ks[0], ks[-1])), .7); la, lb = np.linalg.norm(P[:, b] - P[:, a], axis=1), np.linalg.norm(P[:, c] - P[:, b], axis=1)
            d = goal - P[:, a]; D = np.linalg.norm(d, axis=1); far = np.minimum(D, .992 * (la + lb)); u = d / D[:, None]; goal = P[:, a] + u * far[:, None]
            pole = P[:, b] - P[:, a]; pole -= u * (pole * u).sum(1, keepdims=True); pole = smooth(pole, 2); pole -= u * (pole * u).sum(1, keepdims=True); pole /= np.maximum(np.linalg.norm(pole, axis=1, keepdims=True), 1e-6)
            x = np.clip((la ** 2 - lb ** 2 + far ** 2) / (2 * far), -la, la); y = np.sqrt(np.maximum(la ** 2 - x ** 2, 0)); el = P[:, a] + u * x[:, None] + pole * y[:, None]
            r1 = rot_between(P[:, b] - P[:, a], el - P[:, a], 1.); r2 = rot_between(P[:, c] - P[:, b], goal - el, 1.)
            G[:, a] = r1.as_matrix() @ G[:, a]; G[:, b] = r2.as_matrix() @ G[:, b]; fk(sorted(self.under(a) - {a}))
        self.still(P, G, L, bool(act.d.get('loop'))); fk(range(len(par)))
        return dict(o, posed_joints=P.astype(np.float32), global_rot_mats=G.astype(np.float32))
    def still(self, P, G, L, loop):
        """The generator follows a path given every third picture in small jerks: the hips shook 2 - 4 mm a picture, a captured person's 0.3.
        And a hand came out turned right round on its forearm: past 50 degrees the forearm turns along, past what both can do it stops."""
        from scipy.spatial.transform import Rotation as R
        T = len(P); J = self.J; F = lambda x, s: smooth(np.concatenate([x[:-1]] * 3 if loop else [x]), s)[T - 1 if loop else 0:][:T]      # (a loop: over its seam)
        for side in ('Left', 'Right'):
            b, c = J[side + 'ForeArm'], J[side + 'Hand']; ax = L[:, c] / np.linalg.norm(L[:, c], axis=1, keepdims=True)
            q = (R.from_matrix(G[:, b]).inv() * R.from_matrix(G[:, c])).as_quat(); t = np.unwrap(2 * np.arctan2((q[:, :3] * ax).sum(1), q[:, 3])); t -= 2 * np.pi * np.round(np.median(t) / (2 * np.pi))
            soft = lambda x, m: m * np.tanh(x / m); keep = soft(t, np.radians(50)); fore = soft(t - keep, np.radians(75)); w = np.einsum('tij,tj->ti', G[:, b], ax)
            for j in self.under(b): G[:, j] = (R.from_rotvec(w * (fore if j == b else keep + fore - t)[:, None])).as_matrix() @ G[:, j]
        P[:, 0] = F(P[:, 0], 2.)
        for j in range(G.shape[1]):
            q = R.from_matrix(G[:, j]).as_quat(); q *= np.cumprod(np.concatenate([[1.], np.where((q[1:] * q[:-1]).sum(1) < 0, -1., 1.)]))[:, None]
            q = F(q, 1.4); G[:, j] = R.from_quat(q / np.linalg.norm(q, axis=1, keepdims=True)).as_matrix()
class Act:
    def __init__(self, d):
        self.d, self.n = d, d['n']; ks = d['hips']; f0, f1 = ks[0][0], ks[-1][0]; tr = smooth_track(ks); self.h = np.stack([np.asarray(tr(min(max(f, f0), f1))) for f in range(self.n)])
        self.points = {}      # joint -> {frame: place}
        for side in 'LR':
            J = 'Left' if side == 'L' else 'Right'
            for a, b, *p in d.get(side, ()):
                yaw = p[3] if len(p) > 3 else self.h[min(a, self.n - 1), 3]; ground = p[1] < .1
                for f in range(a, b + 1):
                    if 0 <= f < self.n and (f - a) % 2 == 0 or f == b:
                        self.points.setdefault(J + 'Foot', {})[f] = np.array(p[:3])
                        if a != b: self.points.setdefault(J + 'ToeBase', {})[f] = np.array(p[:3]) + turn(np.array([0, (TOE_Y if ground else p[1] - .046) - p[1], TOE_F]), yaw)
            path = [k for k in d.get(side + 'H', ()) if len(k) == 4]
            for a, b, *p in [k for k in d.get(side + 'H', ()) if len(k) == 5]:
                for f in range(a, b + 1, 2): self.points.setdefault(J + 'Hand', {})[f] = np.array(p)
            if path:
                t = smooth_track(path)
                for f in range(path[0][0], min(path[-1][0], self.n - 1) + 1, 2): self.points.setdefault(J + 'Hand', {})[f] = np.asarray(t(f))
            for a, b, *p in d.get(side + 'K', ()):
                for f in range(a, b + 1, 3): self.points.setdefault(J + 'Shin', {})[f] = np.array(p)
        low = np.full(self.n, np.inf)
        for J in ('LeftFoot', 'RightFoot'):
            pts = self.points.get(J, {}); ks = sorted(pts)
            if ks: low = np.minimum(low, np.interp(np.arange(self.n), ks, [pts[k][1] - .075 for k in ks]))
        w = np.clip((self.h[:, 1] - np.where(np.isfinite(low), low, 0) - .62) / .28, 0, 1); self.h[:, 1] += smooth(.05 * w * w * (3 - 2 * w), 2)
        for f in range(0, self.n, 3): self.points.setdefault('Neck1', {})[f] = trunk(self.h[f])
        # (the generator's motions begin over the origin and look ahead: a table that begins elsewhere is moved there. The game counts a clip's way from its first picture anyhow)
        o, yaw = self.h[0, :3] * [1, 0, 1], -self.h[0, 3]; self.h[:, :3] = [turn(p - o, yaw) for p in self.h[:, :3]]; self.h[:, 3] += yaw
        for pts in self.points.values():
            for f in pts: pts[f] = turn(pts[f] - o, yaw)
    def missed(self, P, J):
        """how far a take is from the table: the mean and the worst of each kind (cm)"""
        out = {}
        for j, pts in self.points.items():
            e = [np.linalg.norm(P[f, J[j]] - gen(p)) * 100 for f, p in pts.items() if f < len(P)]; k = 'feet' if 'Foot' in j or 'Toe' in j or 'Shin' in j else 'hands' if 'Hand' in j else 'neck'
            out.setdefault(k, []).extend(e)
        return {k: (np.mean(v), np.max(v)) for k, v in out.items()}
def main():
    a = ap.parse_args(); here = Path(__file__).parent; sys.path[:0] = [a.kimodo, str(here)]
    import torch
    from kimodo.sanitize import sanitize_texts
    from kimodo_text import features
    from vibe_cmp import PosCon, save_bvh
    from kimodo import load_model
    from kimodo.tools import seed_everything
    class Con(PosCon):
        def crop_move(self, s, e):
            k = (self.frames >= s) & (self.frames < e); c = object.__new__(Con); c.frames = self.frames[k] - s; c.joints = self.joints
            for n in ('pos', 'root2d', 'root_y', 'heading'): v = getattr(self, n); setattr(c, n, None if v is None else v[k])
            return c
    acts = {n: Act(d) for n, d in importlib.import_module('acts_' + a.set).ACTS.items() if not a.only or n in a.only.split(',')}
    out = Path(a.out); out.mkdir(parents=True, exist_ok=True)
    seg = {n: [(t, x.n)] if isinstance(t := x.d['text'], str) else t for n, x in acts.items()}
    F = features([s for g in seg.values() for s, _ in g and [(sanitize_texts([t])[0], k) for t, k in g]], out / 'text.pt', a.textenc)
    look = lambda ts: (torch.stack([F[t] for t in sanitize_texts(ts)]).to('cuda:0'), [1] * len(ts))
    model = load_model('Kimodo-SOMA-RP-v1.2', device='cuda:0', default_family='Kimodo', text_encoder=look)
    sk = model.skeleton; sk77 = sk.somaskel77; J = {n: k for k, n in enumerate(sk.bone_order_names)}; J77 = {n: k for k, n in enumerate(sk77.bone_order_names)}; SEL = [J77[n] for n in sk.bone_order_names]
    body = Body(sk77); head = lambda yaw: np.stack([np.cos(np.radians(-yaw)), np.sin(np.radians(-yaw))], -1).astype(np.float32); best = []
    for name, x in acts.items():
        H = np.stack([gen(h[:3]) for h in x.h]).astype(np.float32); at = lambda f: (H[f][:, [0, 2]], H[f][:, 1], head(x.h[f, 3]))
        fr = np.arange(0, x.n, 3); r2, ry, hd = at(fr); cl = [Con(fr, [J['Hips']], H[fr][:, None], r2, ry, hd)]
        by = {}
        for j, pts in x.points.items():
            for f, p in pts.items(): by.setdefault(f, []).append((j, p))
        for f, js in by.items():
            fa = np.array([f]); r2, ry, hd = at(fa); cl.append(Con(fa, [J['Hips']] + [J[j] for j, _ in js], np.stack([H[f]] + [gen(p) for _, p in js]).astype(np.float32)[None], r2, ry, hd))
        res = []
        for seed in map(int, a.seeds.split(',')):
            def make(c, count):      # -> the takes, each a dict of its own
                seed_everything(seed); many = len(seg[name]) > 1; o = []
                for part in range(count if many else 1):
                    q = model([t for t, _ in seg[name]] if many else [seg[name][0][0]] * count, [k for _, k in seg[name]] if many else x.n, num_denoising_steps=int(a.steps), constraint_lst=c, post_processing=False, return_numpy=True, cfg_weight=[float(v) for v in a.cfg.split(',')], progress_bar=lambda q: q, **(dict(multi_prompt=True, num_samples=1) if many else {}))
                    o += [{k: v[i] for k, v in q.items() if hasattr(v, 'shape') and len(v.shape) > 1} for i in range(1 if many else count)]
                return o
            t0 = time.time(); takes = make(cl, int(a.count))
            def judge(P):
                m = x.missed(P, J77); jerk = np.linalg.norm(np.diff(P, 2, axis=0), axis=2).max() * 100
                return m, jerk, sum(v[0] for v in m.values()) + .15 * max(v[1] for v in m.values()) + max(0, jerk - 6)
            tags = [chr(97 + i) for i in range(len(takes))]
            if x.d.get('loop'):      # (the last two pictures lead into the first two; the two best takes only)
                order = sorted(range(len(takes)), key=lambda i: judge(takes[i]['posed_joints'])[2])[:2]; takes, tags = [takes[i] for i in order], [tags[i] for i in order]
                for i, o in enumerate(takes):
                    P = o['posed_joints']; pose = np.stack([P[0, SEL] * 2 - P[1, SEL], P[0, SEL], P[0, SEL], P[1, SEL]]).astype(np.float32); f = np.array([x.n - 2, x.n - 1, 0, 1]); hip = pose[:, SEL.index(J77['Hips'])]
                    takes[i] = make(cl + [Con(f, list(range(len(SEL))), pose, hip[:, [0, 2]], hip[:, 1], at(f)[2])], 1)[0]
            print(f'{name}: {time.time() - t0:.0f} s', flush=True)
            for i, o in enumerate(takes):
                o = body.put(o, x, float(x.d.get('back', a.back))); tag = f'{seed}{tags[i]}'; save_bvh(str(out / f'{name}_{tag}.bvh'), o, sk77, model.fps); m, jerk, score = judge(o['posed_joints'])
                res.append((score, tag)); print(f'  {name:16} {tag}  ' + '  '.join(f'{k} {v[0]:.1f} ({v[1]:.0f}) cm' for k, v in m.items()) + f'  jerk {jerk:.1f}  score {score:.1f}', flush=True)
        best.append((name, min(res)[1]))
    old = dict(l.split() for l in open(out / 'best.txt')) if (out / 'best.txt').exists() else {}
    old.update({n: str(s) for n, s in best}); open(out / 'best.txt', 'w').write(''.join(f'{n} {s}\n' for n, s in old.items()))
if __name__ == '__main__': main()

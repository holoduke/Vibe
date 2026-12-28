"""Ways of walking, as loops: a sentence, a pace along a straight line and, where a hand is somewhere, where it is. The generator walks eight seconds; the
two or three strides in it whose end is most like their beginning are cut out and joined.
    python kimodo_walks.py --kimodo <repo> --textenc <text encoders> --out <dir> [--only a,b] [--seeds 0,1] [--count 8] [--steps 60]
WALKS: name -> (sentence, metres a second, {wrist or 'Neck1': (right, up, ahead of the hips' way)} or None, how upright: the neck over the hips, metres ahead).
Writes <name>_<seed><a, b ..>.bvh (soma_to_smplh.pl, then vibe_animcook --kimodo-pack) and best.txt; prints per take the slip of the standing foot (cm/s), the
seam (cm, the joints' mean), the neck's lead over the hips, the wrists from their place (cm)."""
import argparse, os, sys, time
from pathlib import Path
import numpy as np
WALKS = {
 'brisk':   ('A person walks briskly forward with purpose, upright, looking ahead, the arms swinging naturally at the sides.', 1.55, None),
 'easy':    ('A person walks forward at an easy relaxed pace, the shoulders loose, the arms hanging and swinging gently.', 1.20, None),
 'light':   ('A woman walks forward confidently with light steps, the hips swaying a little, the arms swinging loosely.', 1.25, None),
 'wide':    ('A big heavy man walks forward with a broad heavy gait, the feet apart, the arms a little away from the body.', 1.10, None),
 'behind':  ('A person strolls slowly forward with both hands held together behind the back.', .95, dict(LeftHand=(-.05, .92, -.17), RightHand=(.05, .94, -.19))),
 'pockets': ('A person walks forward relaxed with both hands in the trouser pockets.', 1.20, dict(LeftHand=(-.205, .87, .05), RightHand=(.205, .87, .05))),
 'pocket':  ('A person walks forward relaxed with the left hand in the trouser pocket, the right arm swinging.', 1.25, dict(LeftHand=(-.205, .87, .05))),
 'phone':   ('A person walks forward while talking on a phone held to the right ear, the left arm swinging a little.', 1.15, dict(RightHand=(.14, 1.45, .19))),
 'text':    ('A person walks slowly forward looking down at a phone held in the right hand before the chest.', .95, dict(RightHand=(.09, 1.18, .30))),
 'old':     ('An elderly person walks slowly forward with short careful steps, upright, looking ahead.', .80, None),
 'tired':   ('A tired person trudges forward slowly, the shoulders hanging, the arms limp, looking at the ground.', .90, None),
}
N, FPS = 240, 30.
ap = argparse.ArgumentParser()
for k, v in dict(kimodo=None, textenc=None, out=None, only='', seeds='0', count='8', steps='60', cfg='2,2').items(): ap.add_argument('--' + k, default=v, required=v is None)
def slip(P, J):
    """the speed of the lower foot over the ground while it stands: the median, cm/s"""
    v = []
    for f in range(1, len(P)):
        lo = min(('Left', 'Right'), key=lambda s: P[f, J[s + 'ToeBase'], 1] + P[f, J[s + 'Foot'], 1]); d = P[f, J[lo + 'ToeBase']] - P[f - 1, J[lo + 'ToeBase']]; v.append(np.hypot(d[0], d[2]) * FPS * 100)
    return float(np.mean(v))
def cut(P, G):
    """where the loop is: (start, period), its last pictures blended into what comes before its first; -> places, rotations of period + 1 pictures"""
    from scipy.spatial.transform import Rotation as R
    fade = 8; C = P - P[:, :1] * [1, 0, 1]; V = np.gradient(C, axis=0); best = (1e9, 0, 0)
    for p in range(44, 111):      # (one stride is 30 to 40 pictures; one, two or three)
        for a in range(30 + fade, N - 12 - p):
            e = np.linalg.norm(C[a + p - fade:a + p + 1] - C[a - fade:a + 1], axis=2).mean() + 2. * np.linalg.norm(V[a + p] - V[a], axis=1).mean() + (.004 if p < 60 else 0)
            if e < best[0]: best = (e, a, p)
    e, a, p = best; go = P[a + p, 0] - P[a, 0]; go[1] = 0
    Q, H = P[a:a + p + 1].copy(), G[a:a + p + 1].copy()
    for i in range(fade + 1):      # (the hands over from the take's own end to the pictures before its start, moved on by the way made)
        t = i / fade; w = t * t * (3 - 2 * t); k = p - fade + i
        Q[k] = (1 - w) * P[a + k] + w * (P[a - fade + i] + go)
        r0, r1 = R.from_matrix(G[a + k]), R.from_matrix(G[a - fade + i]); H[k] = (r0 * R.from_rotvec(w * (r0.inv() * r1).as_rotvec())).as_matrix()
    Q -= Q[0, 0] * [1, 0, 1]; yaw = -np.arctan2(go[0], go[2]); T = R.from_euler('y', yaw).as_matrix(); return Q @ T.T, T @ H, e, a, p
def main():
    a = ap.parse_args(); here = Path(__file__).parent; sys.path[:0] = [a.kimodo, str(here)]
    import torch
    from kimodo.sanitize import sanitize_texts
    from kimodo_text import features
    from vibe_cmp import PosCon, save_bvh
    from kimodo import load_model
    from kimodo.constraints import Root2DConstraintSet
    from kimodo.tools import seed_everything
    out = Path(a.out); out.mkdir(parents=True, exist_ok=True); names = [n for n in WALKS if not a.only or n in a.only.split(',')]
    F = features([sanitize_texts([WALKS[n][0]])[0] for n in names], out / 'text.pt', a.textenc)
    model = load_model('Kimodo-SOMA-RP-v1.2', device='cuda:0', default_family='Kimodo', text_encoder=lambda ts: (torch.stack([F[t] for t in sanitize_texts(ts)]).to('cuda:0'), [1] * len(ts)))
    sk = model.skeleton; sk77 = sk.somaskel77; J = {n: k for k, n in enumerate(sk.bone_order_names)}; J77 = {n: k for k, n in enumerate(sk77.bone_order_names)}; best = []
    from kimodo_act import Body, rot_between
    for name in names:
        text, v, hands = WALKS[name]; z = v * np.arange(N) / FPS; root = np.stack([np.zeros(N), z], 1).astype(np.float32); ahead = np.tile(np.array([1., 0.], np.float32), (N, 1))
        cl = [Root2DConstraintSet(sk, torch.arange(N, device='cuda:0'), torch.tensor(root, device='cuda:0'), global_root_heading=torch.tensor(ahead, device='cuda:0'))]
        res = []
        for seed in map(int, a.seeds.split(',')):
            seed_everything(seed); t0 = time.time(); n = int(a.count)
            q = model([text] * n, N, num_denoising_steps=int(a.steps), constraint_lst=cl, post_processing=True, return_numpy=True, cfg_weight=[float(c) for c in a.cfg.split(',')])
            print(f'{name}: {time.time() - t0:.0f} s', flush=True)
            for i in range(n):
                P, G = q['posed_joints'][i].astype(float), q['global_rot_mats'][i].astype(float); P, G, e, at, p = cut(P, G); far = 0.; idle = max([0.] + [float(np.mean(P[:, J77[h], 1])) - float(np.mean(P[:, J77['Hips'], 1])) - .02 for h in ('LeftHand', 'RightHand') if h not in (hands or {})])
                if hands: P, G, far = place(Body(sk77), P, G, hands, rot_between)
                s, lead = slip(P, J77), float(np.mean(P[:, J77['Neck1'], 2] - P[:, J77['Hips'], 2])); w = np.concatenate([np.abs(P[:, J77[h + 'Hand'], 0] - P[:, J77['Hips'], 0]) for h in ('Left', 'Right')]).mean(); jerk = np.linalg.norm(np.diff(P, 2, axis=0), axis=2).max() * 100
                sc = s * .5 + e * 100 + max(0, jerk - 4) * .7 + abs(lead - (.09 if name in ('old', 'tired', 'text') else .035)) * 60 + far * 25 + idle * 100      # (a hand with nothing to do hangs)
                tag = f'{seed}{chr(97 + i)}'; save_bvh(str(out / f'{name}_{tag}.bvh'), dict(posed_joints=P.astype(np.float32), global_rot_mats=G.astype(np.float32)), sk77, model.fps); res.append((sc, tag))
                print(f'  {name:9} {tag}  from {at} for {p}  slip {s:.1f} cm/s  seam {e * 100:.1f} cm  neck {lead * 100:.0f} cm  wrists {w * 100:.0f} cm out, off by {far * 100:.1f}  jerk {jerk:.1f}  score {sc:.1f}', flush=True)
        best.append((name, min(res)[1]))
    old = dict(l.split() for l in open(out / 'best.txt')) if (out / 'best.txt').exists() else {}
    old.update({n: str(s) for n, s in best}); open(out / 'best.txt', 'w').write(''.join(f'{n} {s}\n' for n, s in old.items()))
def place(body, P, G, hands, rot_between):
    """the wrists where they belong, from the hips as they are in each picture (a hand in a pocket goes with them); the arm solved, the elbow on its side"""
    J, par = body.J, body.par; T = len(P); L = np.stack([np.zeros((T, 3)) if par[j] < 0 else np.einsum('tji,tj->ti', G[:, par[j]], P[:, j] - P[:, par[j]]) for j in range(len(par))], 1); far = 0.
    mid = P[:, J['Hips']]; lo = mid[:, 1].mean(); chest = P[:, J['Chest']]
    for h, (r, u, f) in hands.items():
        s = h[:-4]; a, b, c = J[s + 'Arm'], J[s + 'ForeArm'], J[h]; base = mid if u < 1.1 else chest; goal = np.stack([base[:, 0] - r, base[:, 1] - base[:, 1].mean() + u + (lo - .99), base[:, 2] - (0 if u < 1.1 else float(np.mean(chest[:, 2] - mid[:, 2]))) + f], 1); far = max(far, float(np.linalg.norm(goal - P[:, c], axis=1).mean()))
        la, lb = np.linalg.norm(P[:, b] - P[:, a], axis=1), np.linalg.norm(P[:, c] - P[:, b], axis=1); d = goal - P[:, a]; D = np.linalg.norm(d, axis=1); reach = np.clip(D, .1, .985 * (la + lb)); w = d / D[:, None]; goal = P[:, a] + w * reach[:, None]
        out = np.array([-np.sign(r) * (.42 if f > 0 else .8), -.2, -.9 if f > 0 else -.55]) if u < 1.1 else np.array([-np.sign(r) * .28, -1., .12]); pole = (.5 if u < 1.1 else .1) * (P[:, b] - P[:, a]) / la[:, None] + out / np.linalg.norm(out); pole -= w * (pole * w).sum(1, keepdims=True); pole /= np.linalg.norm(pole, axis=1, keepdims=True)
        x = np.clip((la ** 2 - lb ** 2 + reach ** 2) / (2 * reach), -la, la); el = P[:, a] + w * x[:, None] + pole * np.sqrt(np.maximum(la ** 2 - x ** 2, 0))[:, None]
        r1 = rot_between(P[:, b] - P[:, a], el - P[:, a], 1.); r2 = rot_between(r1.apply(P[:, c] - P[:, b]), goal - el, 1.); arm, fore = body.under(a), body.under(b)
        for j in arm: G[:, j] = r1.as_matrix() @ G[:, j]
        for j in fore: G[:, j] = r2.as_matrix() @ G[:, j]
        for j in sorted(arm - {a}): P[:, j] = P[:, par[j]] + np.einsum('tij,tj->ti', G[:, par[j]], L[:, j])
    return P, G, far
if __name__ == '__main__': main()

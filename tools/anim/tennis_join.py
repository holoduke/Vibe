"""The strokes of kimodo_tennis.py -> one 12 s loop per player: the best take of each is chosen by its numbers, the racket is brought
exactly to the ball at the contact (eased in and out), the ends meet in the shared split step, and the six players are written as BVH.
    <kimodo>/.venv/Scripts/python.exe tools/anim/tennis_join.py --kimodo <dir> --takes <dir> --ready <ready.npz> [--score] [--use ct_n0=ct_n0_1c,..] [--out <dir>]
First: kimodo_tennis.py --only ready, tennis_join.py --ready ready.npz --make-ready ready_4a.npz:30, kimodo_tennis.py --ready ready.npz (seeds 1,2,3, 8 of each).
Then: soma_to_smplh.pl on each, vibe_animcook --kimodo-pack <dir> assets/character/soldier.qanim assets/character/tennis_motion.qanim,
VIBE_WRITE_TENNIS_PATHS=1 vibe_anim_tests "[tennismotion]" (npc/tennis_paths.inl), build."""
import argparse, glob, os, re, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).parent))
import kimodo_tennis as K
from scipy.spatial.transform import Rotation as Ro, Slerp
from scipy.ndimage import gaussian_filter1d, minimum_filter1d, maximum_filter1d
ap = argparse.ArgumentParser(); ap.add_argument('--kimodo', required=True); ap.add_argument('--takes', default=''); ap.add_argument('--ready', required=True)
ap.add_argument('--make-ready', default='', help='<take of `kimodo_tennis.py --only ready`>:<frame>: write that pose, in the air of a small hop, as the joining pose --ready')
ap.add_argument('--real', default='', help='npz with the recorded strokes (tennis_real.py)'); ap.add_argument('--score', action='store_true'); ap.add_argument('--use', default=''); ap.add_argument('--out', default='')
FINGERS = [a + b for a, bs in (('Thumb', '123E'), ('Index', '1234E'), ('Middle', '1234E'), ('Ring', '1234E'), ('Pinky', '1234E')) for b in bs]
SIDE = lambda s: [s + n for n in ('Shoulder', 'Arm', 'ForeArm', 'Hand')] + [s + 'Hand' + f.replace('E', 'End') for f in FINGERS]
N = ['Hips', 'Spine1', 'Spine2', 'Chest', 'Neck1', 'Neck2', 'Head', 'HeadEnd', 'Jaw', 'LeftEye', 'RightEye'] + SIDE('Left') + SIDE('Right') + [s + n for s in ('Left', 'Right') for n in ('Leg', 'Shin', 'Foot', 'ToeBase', 'ToeEnd')]
I = {n: i for i, n in enumerate(N)}
def parent(n):
    fixed = dict(Spine1='Hips', Spine2='Spine1', Chest='Spine2', Neck1='Chest', Neck2='Neck1', Head='Neck2', HeadEnd='Head', Jaw='Head', LeftEye='Head', RightEye='Head')
    if n == 'Hips': return None
    if n in fixed: return fixed[n]
    s = 'Left' if n.startswith('Left') else 'Right'; m = n[len(s):]
    leg = dict(Shoulder='Chest', Arm=s + 'Shoulder', ForeArm=s + 'Arm', Hand=s + 'ForeArm', Leg='Hips', Shin=s + 'Leg', Foot=s + 'Shin', ToeBase=s + 'Foot', ToeEnd=s + 'ToeBase')
    if m in leg: return leg[m]
    f = FINGERS.index(m[4:].replace('End', 'E')); return s + 'Hand' if FINGERS[f][-1] == '1' else s + 'Hand' + FINGERS[f - 1].replace('E', 'End')
PAR = [-1 if parent(n) is None else I[parent(n)] for n in N]
RW, LW, RE, LE, RS, LS = (I[n] for n in ('RightHand', 'LeftHand', 'RightForeArm', 'LeftForeArm', 'RightArm', 'LeftArm'))
FORE = ('topspin', 'drive', 'volley_f', 'smash', 'serve')
FEET = [I[n] for n in ('LeftFoot', 'LeftToeBase', 'RightFoot', 'RightToeBase')]

class Clip:
    """root [T,3], world rotations [T,77,3,3], bone offsets"""
    def __init__(s, p, r):
        s.r = r.astype(float).copy(); s.root = p[:, 0].astype(float).copy()
        s.off = np.array([np.zeros(3) if q < 0 else np.median(np.einsum('tji,tj->ti', s.r[:, q], (p[:, j] - p[:, q]).astype(float)), 0) for j, q in enumerate(PAR)])
    def fk(s, a=0, b=None):
        P = np.zeros((len(s.root[a:b]), 77, 3)); P[:, 0] = s.root[a:b]
        for j, q in enumerate(PAR):
            if q >= 0: P[:, j] = P[:, q] + s.r[a:b, q] @ s.off[j]
        return P
def slerp1(a, b, w): return Ro.from_rotvec(Ro.from_matrix(b @ a.T).as_rotvec() * w).as_matrix() @ a
def shortest(a, b):
    a, b = K.unit(a), K.unit(b); v = np.cross(a, b); n = np.linalg.norm(v); return np.eye(3) if n < 1e-9 else Ro.from_rotvec(v / n * np.arctan2(n, a @ b)).as_matrix()
def basis(d, n): x = K.unit(d); z = K.unit(n - x * (n @ x)); return np.stack([x, z, np.cross(x, z)], 1)
def two_bones(c, f, P, a, b, w, target, pole, down=.12):
    """the end of a two-bone limb to `target`; the bones roll with the plane they bend in"""
    s, e, q = P[a], P[b], P[w]; was = e - s; was = was - K.unit(q - s) * (was @ K.unit(q - s)); was = was if np.linalg.norm(was) > .02 else pole; l, h = np.linalg.norm(e - s), np.linalg.norm(q - e)
    d = target - s; D = np.clip(np.linalg.norm(d), down, l + h - .002); d = d / np.linalg.norm(d)
    n = K.unit(pole - d * (pole @ d)); m = (l * l + D * D - h * h) / (2 * D); e2 = s + d * m + n * np.sqrt(max(l * l - m * m, 0)); q2 = s + d * D
    c.r[f, a] = basis(e2 - s, n) @ basis(e - s, was).T @ c.r[f, a]; c.r[f, b] = basis(q2 - e2, n) @ basis(q - e, was).T @ c.r[f, b]
def poles(c, P, right, wrist):
    """where each frame's elbow points with the wrist at `wrist`: its angle about the line shoulder - wrist, from where an elbow hangs (down, out, back from the chest). A straight
    arm's says nothing (its weight is how far the elbow is off the line), the angle keeps inside what a shoulder does, and it is smoothed: an elbow never flips over"""
    S, E, W = (RS, RE, RW) if right else (LS, LE, LW); side = -1 if right else 1; T = len(P); phi, wt, ref, own = np.zeros(T), np.zeros(T), [], np.zeros((T, 3))
    for t in range(T):
        d = K.unit(P[t, W] - P[t, S]); n = K.unit(wrist[t] - P[t, S]); v = P[t, E] - P[t, S]; v = v - d * (v @ d); wt[t] = max(np.linalg.norm(v), .01) ** 2; v = shortest(d, n) @ v
        h = c.r[t, I['Chest']] @ np.array([.8 * side, -1.0, -.4]); h = K.unit(h - n * (h @ n)); k = np.cross(n, h); ref.append((h, k)); own[t] = v + .06 * h; phi[t] = np.arctan2(v @ k, v @ h)
    if right: return gaussian_filter1d(own, 1.5, axis=0, mode='nearest')      # (the racket arm goes every way: only smoothed)
    phi = side * np.clip((side * phi + np.radians(120)) % (2 * np.pi) - np.radians(120), np.radians(-20), np.radians(100)); w = lambda x: gaussian_filter1d(x, 2.5, mode='nearest'); phi = w(phi * wt) / w(wt)
    return np.array([h * np.cos(a) + k * np.sin(a) for a, (h, k) in zip(phi, ref)])
def arm_to(c, f, P, right, target, R, pole):
    """the wrist to `target` with the hand turned to R at frame f. Fingers go with the hand."""
    S, E, W = (RS, RE, RW) if right else (LS, LE, LW); two_bones(c, f, P, S, E, W, target, pole)
    turn = R @ c.r[f, W].T
    for j in range(W, W + 24): c.r[f, j] = turn @ c.r[f, j]
def about(R, x):
    """the turn of each rotation about its own axis x, -180 .. 180"""
    q = Ro.from_matrix(R).as_quat(); return (2 * np.arctan2(q[:, :3] @ x, q[:, 3]) + np.pi) % (2 * np.pi) - np.pi
def forearm(want, most):
    """the turns nearest to the wanted ones (a loop, radians) that a forearm can make: inside +-most, no more than 30 degrees from one picture to the next. Clipped alone, a turn that passes
    behind the range jumped from its one end to the other in a single picture"""
    s = np.radians(np.arange(-np.degrees(most), np.degrees(most) + 1, 5)); n = len(want); w = np.concatenate([want] * 3); step = np.abs(np.arange(len(s))[:, None] - np.arange(len(s)))
    move = np.where(step > 6, 1e9, .004 * step ** 2); cost = np.zeros(len(s)); back = np.zeros((len(w), len(s)), int)
    for t, a in enumerate(w): q = cost[None] + move; back[t] = q.argmin(1); cost = q.min(1) + 1 - np.cos(s - a)
    way = np.zeros(len(w), int); way[-1] = cost.argmin()
    for t in range(len(w) - 1, 0, -1): way[t - 1] = back[t, way[t]]
    return s[way[n:2 * n]]
def pronate(c):
    """arms as an arm is built: the upper arm rolled so that the elbow is a hinge, a hand's turn about the forearm mostly the forearm's own (the radius goes round), the rest the wrist's"""
    P = c.fk(); T = len(P)
    for S, E, W, side in ((RS, RE, RW, -1.0), (LS, LE, LW, 1.0)):
        x = np.array([side, 0, 0]); roll, wt = np.zeros(T), np.zeros(T)
        for t in range(T):
            u = K.unit(P[t, E] - P[t, S]); d = K.unit(P[t, W] - P[t, S]); v = P[t, E] - P[t, S]; v = v - d * (v @ d); wt[t] = np.linalg.norm(v) ** 2; v = K.unit(v - u * (v @ u)); h = c.r[t, S] @ [0, 0, -1.0]; roll[t] = np.arctan2(np.cross(h, v) @ u, h @ v)
        z = gaussian_filter1d(np.exp(1j * roll) * wt, 1.0, mode='wrap'); roll = np.angle(z) * np.clip(np.abs(z) / .003, 0, 1)
        for t in range(T):
            u = K.unit(P[t, E] - P[t, S]); c.r[t, S] = Ro.from_rotvec(u * roll[t]).as_matrix() @ c.r[t, S]; l = K.unit(P[t, W] - P[t, E]); c.r[t, E] = shortest(c.r[t, S] @ x, l) @ c.r[t, S]
        # (from the palm down in front of him: a right hand goes a half turn round to palm up, and a little the other way)
        mid, most = np.radians(-23 * side), np.radians(117); wrap = lambda: (about(c.r[:, E].transpose(0, 2, 1) @ c.r[:, W], x) - mid + np.pi) % (2 * np.pi) - np.pi
        over = lambda a, m: np.sign(a) * np.maximum(np.abs(a) - m, 0); more = gaussian_filter1d(over(wrap(), np.radians(80)) * (1 - np.clip(wt / .004, 0, 1)), 1.0, mode='wrap')      # (a straight arm turns in the shoulder too)
        for t in range(T): l = K.unit(P[t, W] - P[t, E]); c.r[t, S] = c.r[t, S] @ Ro.from_rotvec(more[t] * x).as_matrix(); c.r[t, E] = shortest(c.r[t, S] @ x, l) @ c.r[t, S]
        tw = wrap(); can = forearm(tw, most); mask = gaussian_filter1d(maximum_filter1d((np.abs(can - tw) > np.radians(8)).astype(float), 5, mode='wrap'), 1.5, mode='wrap'); lim = tw + (gaussian_filter1d(can, 1.0, mode='wrap') - tw) * np.clip(mask * 1.6, 0, 1)
        print('   hand about the forearm', 'right' if side < 0 else 'left', np.degrees(np.percentile(tw + mid, [0, 5, 50, 95, 100])).round(), 'over', [int(t) for t in np.where(np.abs(tw) > most)[0]])
        turn = np.einsum('tij,tjk,tlk->til', c.r[:, E], Ro.from_rotvec(np.outer(lim - tw, x)).as_matrix(), c.r[:, E])
        c.r[:, W:W + 24] = turn[:, None] @ c.r[:, W:W + 24]; tw = lim + mid
        c.r[:, E] = c.r[:, E] @ Ro.from_rotvec(np.outer(gaussian_filter1d(tw - np.clip(.3 * tw, -.9, .9), 1.0, mode='wrap'), x)).as_matrix()
def sixty(R, X, off):
    """30 pictures a second to 60, the shoes on their own way in between (a leg turned halfway does not put the foot halfway: it would tremble on the ground)"""
    c, n = Clip.__new__(Clip), len(R); P = (setattr(c, 'r', R), setattr(c, 'root', X), setattr(c, 'off', off), c.fk())[-1]; T = 2 * n - 1; r = np.zeros((T, 77, 3, 3)); r[::2] = R
    for j in range(77): r[1::2, j] = (Ro.from_matrix(R[:-1, j]) * Ro.from_rotvec((Ro.from_matrix(R[:-1, j]).inv() * Ro.from_matrix(R[1:, j])).as_rotvec() / 2)).as_matrix()
    c.r, c.root = r, np.stack([np.interp(np.arange(T) / 2, np.arange(n), X[:, k]) for k in range(3)], 1); Q = c.fk()
    for side in ('Left', 'Right'):
        hip, knee, ank, toe = (I[side + s] for s in ('Leg', 'Shin', 'Foot', 'ToeBase'))
        for t in range(1, T, 2):
            ball = (P[t // 2, toe] + P[t // 2 + 1, toe]) / 2; d = K.unit(Q[t, ank] - Q[t, hip]); v = Q[t, knee] - Q[t, hip]; two_bones(c, t, Q[t], hip, knee, ank, ball - (Q[t, toe] - Q[t, ank]), v - d * (v @ d) + 1e-4 * (r[t, hip] @ [0, 0, 1.0]), .3)
    return c.r, c.root
TOE, HEEL = .022, .075      # (the joints' heights in a shoe flat on the court)
def plant(c, seams):
    """shoes that stand, stand: a foot low and slow is held where it is by its ball and on the ground, the swing between carries the difference; at each split step both are off the ground"""
    T = len(c.root); f = np.arange(T); far = np.min([np.abs((f - s + T // 2) % T - T // 2) for s in seams], 0); c.root[:, 1] += .045 * np.clip(1 - (far / 3.2) ** 2, 0, 1)
    P = c.fk(); total = 0
    for hip, knee, ank, toe in ((I[s + 'Leg'], I[s + 'Shin'], I[s + 'Foot'], I[s + 'ToeBase']) for s in ('Left', 'Right')):
        p = P[:, toe]; v = np.linalg.norm(np.roll(p, -1, 0)[:, [0, 2]] - np.roll(p, 1, 0)[:, [0, 2]], axis=1) * 15; low = np.minimum(p[:, 1] - TOE, P[:, ank, 1] - HEEL)
        down = (v < 1.0) & (low < .05) & (far > 2)
        for t in f:      # (a gap of a frame or two is no step)
            if not down[t] and far[t] > 2 and down[t - 1] and (down[(t + 1) % T] or down[(t + 2) % T]): down[t] = True
        spans = []
        for t in [t for t in f if down[t] and not down[t - 1]]:
            n = 1
            while down[(t + n) % T] and n < T: n += 1
            if n >= 3: spans.append((t, n)); total += n
        # a heel that lands comes down flat in two frames, no toes in the air through a stance
        flat = np.arctan2(c.off[toe][1], c.off[toe][2]); tip = np.zeros(T)
        for t, n in spans:
            for i in range(n): q = (t + i) % T; d = p[q] - P[q, ank]; e = np.arctan2(d[1], np.hypot(d[0], d[2])) - flat; tip[q] = max(e, 0) * min(1, i / 2)
        tip = gaussian_filter1d(tip, .7, mode='wrap')
        for t in f:
            if tip[t] > .01:
                d = p[t] - P[t, ank]; R = Ro.from_rotvec(K.unit(np.array([d[2], 0, -d[0]])) * tip[t]).as_matrix(); 
                for j in (ank, toe, toe + 1): c.r[t, j] = R @ c.r[t, j]
        P = c.fk(); p = P[:, toe]; go = np.full((T, 3), np.nan)
        for t, n in spans:
            run = [(t + i) % T for i in range(n)]; at = np.median(p[run][:, [0, 2]], axis=0)
            go[run, 0], go[run, 2] = at[0] - p[run, 0], at[1] - p[run, 2]; go[run, 1] = TOE - p[run, 1]
        for (t, n), (t2, _) in zip(spans, spans[1:] + spans[:1]):
            a, m = (t + n - 1) % T, (t2 - t - n + 1) % T
            for i in range(1, m): u = i / m; u = u * u * (3 - 2 * u); go[(a + i) % T] = go[a] * (1 - u) + go[t2 % T] * u
            spot = lambda q: (p[q % T] + go[q % T])[[0, 2]]
            for i in range(1, m):      # (a step is lifted, not dragged: as high as it is still far from where it stood and where it lands)
                q = (a + i) % T; far_ = min(np.linalg.norm(spot(q) - spot(a)), np.linalg.norm(spot(q) - spot(t2))); go[q, 1] += max(0, min(.045, .008 + .4 * far_) - (min(p[q, 1] - TOE, P[q, ank, 1] - HEEL) + go[q, 1]))
        c.want = getattr(c, 'want', []); c.want.append((hip, knee, ank, toe, go))
    sink = np.zeros(T); goal = []
    for hip, knee, ank, toe, go in c.want:
        g = P[:, ank] + go; under = np.maximum(TOE - (P[:, toe, 1] + go[:, 1]), 0); g[:, 1] = np.maximum(g[:, 1] + under, HEEL); goal.append(g)
        L = np.linalg.norm(P[0, knee] - P[0, hip]) + np.linalg.norm(P[0, ank] - P[0, knee]) - .006; d = P[:, hip] - g
        sink = np.maximum(sink, d[:, 1] - np.sqrt(np.maximum(L * L - d[:, 0] ** 2 - d[:, 2] ** 2, .01)))
    c.root[:, 1] -= np.maximum(gaussian_filter1d(sink, 2.0, mode='wrap'), sink); P = c.fk()
    for (hip, knee, ank, toe, _), g in zip(c.want, goal):
        for t in f:
            d = K.unit(P[t, ank] - P[t, hip]); v = P[t, knee] - P[t, hip] + .05 * (c.r[t, hip] @ [0, 0, 1.0]); two_bones(c, t, P[t], hip, knee, ank, g[t], v - d * (v @ d), .3)
    return total / 2 / T
def racket(c_r, P, grip):
    ax, fc = K.racket_of(c_r[RW], grip); f1, _, n = K.hand_frame(True); return P[RW] + c_r[RW] @ (K.PALM * f1 + K.BACK * n), ax, fc
def contact(name): return K.TAKES[name]['frames'][0]
def ball_at(name): t = K.TAKES[name]; b = K.ball_of(name); return K.gen((t['r'], b[1], t['step'] + b[2]))
FLEX = lambda c, P, W, E: np.degrees(np.arccos(np.clip(np.einsum('ti,ti->t', (P[:, W] - P[:, E]) / np.linalg.norm(P[:, W] - P[:, E], axis=1)[:, None], np.einsum('tij,j->ti', c.r[:, W], K.hand_frame(W == RW)[0])), -1, 1)))

def score(name, f):
    z = np.load(f); P = z['p'].astype(float); c = Clip(P, z['r']); k = contact(name); s = K.STROKES[K.TAKES[name]['stroke']]; b = ball_at(name)
    g, ax, fc = racket(c.r[k], P[k], s['grip']); hit = np.linalg.norm(g + ax * K.SWEET - b); face = np.degrees(np.arccos(np.clip(fc @ np.array([0, 0, 1.0 if K.TAKES[name]['stroke'] in FORE else -1.0]), -1, 1)))
    v = np.linalg.norm(np.diff(P[:, FEET][:, :, [0, 2]], axis=0), axis=2) * 30; y = P[1:, FEET, 1]; low = y < np.array([.105, .035, .105, .035]); slide = (v * low).sum() / max(low.sum(), 1)
    under = max(0, -(P[:, FEET, 1].min() - .0))
    body = [I[n] for n in ('Hips', 'Chest', 'Head', 'LeftHand', 'RightHand', 'LeftForeArm', 'RightForeArm', 'LeftFoot', 'RightFoot', 'LeftShin', 'RightShin')]
    acc = np.linalg.norm(np.diff(P[:, body], 3, axis=0), axis=2) * 27000; jerk = np.sqrt((acc ** 2).mean()); seam = max(np.abs(P[0] - P[-1]).max(), 0)
    Rr = Ro.from_matrix(c.r[:, RW]); spin = np.degrees((Rr[1:] * Rr[:-1].inv()).magnitude()).max()
    wr = np.percentile(FLEX(c, P, RW, RE), 97); wl = np.percentile(FLEX(c, P, LW, LE), 97)
    head = np.degrees(np.arccos(np.clip(np.einsum('tij,j->ti', c.r[:, I['Head']], [0, 0, 1.0])[:, 2], -1, 1)))[k + 14:].max()
    lean = np.degrees(np.arccos(np.clip(((P[:, I['Neck1']] - P[:, 0]) / np.linalg.norm(P[:, I['Neck1']] - P[:, 0], axis=1)[:, None])[:, 1], -1, 1))).max()
    # crossing legs: the ankles through one another
    fx = np.linalg.norm(P[:, I['LeftFoot']] - P[:, I['RightFoot']], axis=1).min(); kn = np.linalg.norm(P[:, I['LeftShin']] - P[:, I['RightShin']], axis=1).min()
    # the swing's shape: how far the grip and the racket are from the keys of the take-back, the drop and the finish
    if K.real(name) is not None:      # (a recorded stroke: how far the body is from it, and the hand's turn)
        S = K.real(name); at = K.gen((K.TAKES[name]['r'] - K.ball_of(name)[0], 0, K.TAKES[name]['step'])); d = np.arange(-14, 11); e = np.linalg.norm(P[k + d][:, [I[n] for n in K.JOINTS]] - (S[d - K.FIRST] + at), axis=2) * 100
        # (what counts is the running before and after it: the swing itself is laid on)
        out_ = np.r_[0:k + K.swing_window(name)[0] + 6, k + K.swing_window(name)[1] - 5:len(P)]; ch, hd = c.r[out_, I['Chest']][:, :, 2], c.r[out_, I['Head']][:, :, 2]; gaze = np.degrees(np.arccos(np.clip((ch * hd).sum(1), -1, 1))).max()
        return max(0, gaze - 45) * 1.5 + e.mean() * 4 + slide * 35 + jerk / 60 + max(0, wl - 70) * .3 + max(0, .11 - fx) * 300 + max(0, .10 - kn) * 300 + under * 150, dict(gaze=gaze, off=e.mean(), hand=e[:, 8].mean(), slide=slide * 100, jerk=jerk, fx=fx * 100, kn=kn * 100, lean=lean)
    keys = [q for q in (s['frames'](K.TAKES[name]['u']) if 'frames' in s else s['keys'](K.TAKES[name]['u'])) if (-26 if 'frames' in s else -15) <= q['d'] <= 13 and q['d']]; off, bend = [], []
    for q in keys:
        t = k + q['d']; g, ax, _ = racket(c.r[t], P[t], s['grip']); bend.append(np.degrees(np.arccos(np.clip(ax @ K.unit(K.gen(q['axis'])), -1, 1)))); off.append(np.linalg.norm(g - P[t, 0] * [1, 0, 1] - K.gen(q['at'])) * 100)
    tot = hit * 100 * 1.0 + face * .25 + slide * 100 * .35 + jerk / 60 + max(0, spin - 45) * .3 + max(0, wr - 65) * .5 + max(0, wl - 70) * .3 + max(0, lean - 40) * .8 + max(0, .11 - fx) * 300 + max(0, .10 - kn) * 300 + under * 150 + np.mean(off) * .5 + max(off) * .3 + np.mean(bend) * .35 + max(bend) * .2
    return tot, dict(hit=hit * 100, face=face, slide=slide * 100, jerk=jerk, spin=spin, wr=wr, wl=wl, lean=lean, fx=fx * 100, kn=kn * 100, keys=np.mean(off), turn=np.mean(bend), worst=max(bend))
def best(takes, name): return sorted(((*score(name, f), f) for f in glob.glob(f'{takes}/{name}_[0-9]*.npz')), key=lambda x: x[0])


def smooth_rot(R, sig, wrap=False):
    """a low pass over rotations: the rotation vectors against a running mean, twice"""
    q = Ro.from_matrix(R).as_quat()
    for i in range(1, len(q)):
        if q[i] @ q[i - 1] < 0: q[i] = -q[i]
    q = gaussian_filter1d(q, sig, axis=0, mode='nearest'); return Ro.from_quat(q / np.linalg.norm(q, axis=1)[:, None]).as_matrix()
def bump(d, a0, a1, b0, b1):      # 0 before a0, 1 from a1 to b0, 0 after b1
    e = lambda u: (lambda u: u * u * (3 - 2 * u))(np.clip(u, 0, 1)); return e((d - a0) / (a1 - a0)) * e((b1 - d) / (b1 - b0))
def grip_at(name, f):
    """how far the hand is round the handle (degrees): the stroke's own, neutral at both ends (npc tennis_pose.h grip)"""
    n = sum(K.TAKES[name]['frames']); return K.STROKES[K.TAKES[name]['stroke']]['grip'] * bump(f, 0, 12, n - 12, n)
def on_racket(kind, d, real=False):
    """the left hand on the racket: how much, and how far up the handle (tennis_pose.h left_hold)"""
    if kind == 'backhand': return 1.0, .27 - .16 * bump(d, -30, -18, 15, 25)
    off, on = dict(topspin=(-24, 24), drive=(-24, 24), slice=(-9, 22), volley_f=(-18, 12), volley_b=(-7, 13), smash=(-24, 20), serve=(-110, 24)).get(kind)
    if real and kind == 'slice': return 1 - bump(d, -9, -1, 22, 35), .27      # (players let go as the racket comes down, and that arm comes back from far behind)
    return 1 - bump(d, off - 5, off + 3, on - 2, on + 7), .27
WRIST = 58.0
def lay(c, name, k0):
    """a recorded stroke laid on the body: the generator is told of it but keeps to it only within a hand's breadth or two, and the reach of the arm is what makes a swing a player's.
    Hips, trunk, limbs and shoes go where the recording has them, eased in over the last steps to the ball and out after the finish"""
    S = K.real(name); t_ = K.TAKES[name]; at = K.gen((t_['r'] - K.ball_of(name)[0], 0, t_['step'])); d0, d1 = K.swing_window(name); j = {n: i for i, n in enumerate(K.JOINTS)}
    for t in range(max(0, k0 + d0), min(len(c.root), k0 + d1 + 1)):
        d = t - k0; w = bump(d, d0, d0 + 7, d1 - 6, d1); wl = bump(d, d0 + 2, d0 + 9, 5, 12); p = S[d - K.FIRST] + at; keep = c.fk(t, t + 1)[0]
        if w <= 0: continue
        up = K.unit(p[j['Neck1']] - p[0]); hips = basis(p[j['LeftLeg']] - p[j['RightLeg']], up)
        chest = basis(p[j['LeftArm']] - p[j['RightArm']], up)
        c.root[t] += (p[0] - c.root[t]) * w; was = c.r[t, I['Chest']].copy(); c.r[t, 0] = slerp1(c.r[t, 0], hips, w); c.r[t, I['Chest']] = slerp1(was, chest, w)
        for n, u in (('Spine1', .35), ('Spine2', .7)): c.r[t, I[n]] = slerp1(c.r[t, I[n]], slerp1(c.r[t, 0], c.r[t, I['Chest']], u), w)
        P = c.fk(t, t + 1)[0]; lean = Ro.from_rotvec(Ro.from_matrix(shortest(P[I['Neck1']] - P[0], p[j['Neck1']] - p[0])).as_rotvec() * w).as_matrix()
        for n in ('Spine1', 'Spine2', 'Chest'): c.r[t, I[n]] = lean @ c.r[t, I[n]]
        body = w
        for side, right in (('Left', False), ('Right', True)):
            w = body if right else min(body, bump(d, d0, d0 + 7, d1 - 14, d1))      # (the free arm goes back to the generated one in half a second: they may be far apart)
            sh, a, e, h = (I[side + n] for n in ('Shoulder', 'Arm', 'ForeArm', 'Hand')); P = c.fk(t, t + 1)[0]
            c.r[t, sh] = Ro.from_rotvec(Ro.from_matrix(shortest(P[a] - P[sh], p[j[side + 'Arm']] - P[sh])).as_rotvec() * w).as_matrix() @ c.r[t, sh]; P = c.fk(t, t + 1)[0]
            s_, e_, h_ = (p[j[side + n]] for n in ('Arm', 'ForeArm', 'Hand')); q = K.unit(h_ - s_); bend = e_ - s_; bend = bend - q * (bend @ q)
            q0 = K.unit(keep[h] - keep[a]); b0 = keep[e] - keep[a]; b0 = b0 - q0 * (b0 @ q0); R = c.r[t, h]
            if right: R = slerp1(R, K.real_hand(name, d), w)
            else:      # (the free hand goes with its forearm, straight on where the arm is the recorded one)
                was_, fore = K.unit(keep[h] - keep[e]), K.unit(K.unit(keep[h] - keep[e]) * (1 - w) + K.unit(h_ - e_) * w); R = shortest(was_, fore) @ R; f1 = R @ K.hand_frame(False)[0]; R = shortest(f1, K.unit(f1 * (1 - w) + fore * w)) @ R
            arm_to(c, t, P, right, P[a] + (keep[h] - keep[a]) * (1 - w) + (h_ - s_) * w, R, K.unit(b0 * (1 - w) + bend * w + 1e-6))
        w = body
        # the eyes: on the ball from the turn to the blow, on its place a moment longer, then after it; no further round than a neck goes
        P = c.fk(t, t + 1)[0]; ch = c.r[t, I['Chest']]; b = ball_at(name); far = b + [0, .5, 9.0]; early = 24 if K.REAL[name][:2] == 'up' else 0; see = b if -early <= d <= 3 else b + (far - b) * min(1, (-d - early if d < 0 else d - 3) / 9)
        f, fc = K.unit(see - P[I['Head']]), K.unit(ch[:, 2] + .25 * hips[:, 2]); a = np.arccos(np.clip(f @ fc, -1, 1)); f = shortest(fc, f) if a > 1e-3 else np.eye(3); f = Ro.from_rotvec(Ro.from_matrix(f).as_rotvec() * min(1, np.radians(68) / max(a, 1e-3))).as_matrix() @ fc
        look = basis(np.cross([0, 1.0, 0], f) + .25 * ch[:, 0], np.cross(f, np.cross([0, 1.0, 0], f))); at_, now = I['Head'], c.r[t, I['Head']].copy(); turn = slerp1(now, look, w) @ now.T
        for n in ('Head', 'HeadEnd', 'Jaw', 'LeftEye', 'RightEye'): c.r[t, I[n]] = turn @ c.r[t, I[n]]
        for n, u in (('Neck1', .3), ('Neck2', .65)): c.r[t, I[n]] = slerp1(c.r[t, I[n]], slerp1(ch, c.r[t, at_], u), w)
        P = c.fk(t, t + 1)[0]
        for side in ('Left', 'Right'):
            hip, knee, ank, toe = (I[side + n] for n in ('Leg', 'Shin', 'Foot', 'ToeBase')); g = p[j[side + 'Foot']]; q = K.unit(g - p[j[side + 'Leg']]); bend = p[j[side + 'Shin']] - p[j[side + 'Leg']]; bend = bend - q * (bend @ q)
            q0 = K.unit(keep[ank] - keep[hip]); b0 = keep[knee] - keep[hip]; b0 = b0 - q0 * (b0 @ q0); foot = c.r[t, ank].copy()
            two_bones(c, t, P, hip, knee, ank, keep[ank] + (g - keep[ank]) * wl, K.unit(b0 * (1 - wl) + bend * wl + 1e-6), .3)
            turn = Ro.from_rotvec(Ro.from_matrix(shortest(foot @ c.off[toe], p[j[side + 'ToeBase']] - g)).as_rotvec() * wl).as_matrix()
            for n in (ank, toe, toe + 1): c.r[t, n] = turn @ (foot if n == ank else c.r[t, n])
def bend(c, P, W, E):
    """a wrist inside what a wrist does: past WRIST degrees off the forearm's line only a quarter of the rest is kept"""
    T = len(P); f1 = K.hand_frame(W == RW)[0]; fix = np.zeros((T, 3))
    for t in range(T):
        a = K.unit(P[t, W] - P[t, E]); b = c.r[t, W] @ f1; ang = np.degrees(np.arccos(np.clip(a @ b, -1, 1)))
        if ang > WRIST: fix[t] = K.unit(np.cross(b, a)) * np.radians((ang - WRIST) * .75)
    fix = gaussian_filter1d(fix, 1.0, axis=0, mode='nearest')
    for t in range(T): c.r[t, W:W + 24] = Ro.from_rotvec(fix[t]).as_matrix() @ c.r[t, W:W + 24]
def finish(name, f, rp, rr):
    z = np.load(f); c = Clip(z['p'].astype(float), z['r']); T = len(c.root); kind = K.TAKES[name]['stroke']; k0 = contact(name); s = K.STROKES[kind]
    d = np.arange(T) - k0
    # what the model leaves of a tremble taken out; the blow itself hardly
    c.root = gaussian_filter1d(c.root, .8, axis=0, mode='nearest')
    keep = bump(d, -9, -5, 5, 9)[:, None]
    for j in range(77):
        if j in range(LW + 1, LW + 24) or j in range(RW + 1, RW + 24): continue
        arm = j in (RS, RE, RW); slow, fast = smooth_rot(c.r[:, j], 1.7 if arm or j in (LS, LE, LW) else 1.0), smooth_rot(c.r[:, j], .5)
        turn = np.stack([slerp1(a, b, w) for a, b, w in zip(slow, fast, keep[:, 0] if arm else np.zeros(T))])
        if j in (RW, LW): d_ = turn @ c.r[:, j].transpose(0, 2, 1); c.r[:, j:j + 24] = d_[:, None] @ c.r[:, j:j + 24]
        else: c.r[:, j] = turn
    if K.real(name) is not None: lay(c, name, k0)
    P = c.fk()
    for W, E in ((RW, RE), (LW, LE)): bend(c, P, W, E)
    # both ends into the shared split step
    for t in range(9):
        w = (lambda u: u * u * (3 - 2 * u))(1 - t / 9)
        for q, m in ((t, 3 + t), (T - 1 - t, 2 - t)):
            m = int(np.clip(m, 0, 6)); w_ = w if t else 1.0
            for i, n in enumerate(SK30): c.r[q, I[n]] = slerp1(c.r[q, I[n]], rr[m, i], w_)
            for h in (LW, RW):
                for j in range(h + 1, h + 24): c.r[q, j] = c.r[q, h]
            if t < 3: c.root[q] += (rp[m, 0] - c.root[q]) * w_
            else: c.root[q, [0, 2]] += (rp[3, 0, [0, 2]] - c.root[q, [0, 2]]) * w_ * .3
    for h in (LW, RW): c.r[:, h + 1:h + 24] = c.r[:, h:h + 1]
    # the racket to the ball: the face to the net, the middle of the strings on the ball; eased in and out
    P = c.fk(); g, ax, fc = racket(c.r[k0], P[k0], grip_at(name, k0)); b = ball_at(name)
    fore = kind in FORE; tilt = dict(topspin=-.06, drive=0, backhand=0, slice=.22, volley_f=.12, volley_b=.12, smash=-.2, serve=-.14)[kind]
    n = K.unit((.10 * np.sign(b[0] - c.root[k0, 0]) * (kind not in ('smash', 'serve')), tilt, 1.0)) * (1 if fore else -1)
    turn = Ro.from_matrix(shortest(fc, n)).as_rotvec(); R1 = Ro.from_rotvec(turn).as_matrix() @ c.r[k0, RW]; ax1 = K.racket_of(R1, grip_at(name, k0))[0]
    f1, _, pn = K.hand_frame(True); want = b - n * (1 if fore else -1) * .034 - ax1 * K.SWEET - R1 @ (K.PALM * f1 + K.BACK * pn); go = want - P[k0, RW]; pole = poles(c, P, True, P[:, RW] + go * bump(d, -11, -1, 1, 12)[:, None])
    for t in range(T):
        w = bump(d[t], -11, -1, 1, 12)
        if w > 0: arm_to(c, t, P[t], True, P[t, RW] + go * w, Ro.from_rotvec(turn * w).as_matrix() @ c.r[t, RW], pole[t])
    # the left hand onto the handle or the throat where it belongs
    P = c.fk(); lf1, _, ln = K.hand_frame(False); goal, turned = P[:, LW].copy(), c.r[:, LW].copy()
    holds = []
    for t in range(T):
        w, up = on_racket(kind, d[t], K.real(name) is not None); g, ax, fc = racket(c.r[t], P[t], grip_at(name, t)); hold = g + ax * up
        # (not while the racket is wrapped round the shoulder: the hand would go through the chest)
        at = c.r[t, I['Chest']].T @ (hold - P[t, LS]); holds.append((w * bump(at[2], .10, .24, 9, 10) * bump(np.linalg.norm(at), .20, .30, 9, 10), ax, hold))
    weight = np.array([h[0] for h in holds]); weight = np.minimum(gaussian_filter1d(minimum_filter1d(weight, 5), 2.0, mode='nearest'), 1)
    for t, (_, ax, hold) in enumerate(holds):
        w = weight[t]; q = c.r[t, LW] @ lf1; q = K.unit(q - ax * (q @ ax) * .6)
        cur = c.r[t, LW]; R = shortest(cur @ lf1, q) @ cur; turned[t] = slerp1(cur, R, w); goal[t] += (hold - R @ (K.PALM * lf1 + K.BACK * ln) - P[t, LW]) * w
    goal = P[:, LW] + gaussian_filter1d(goal - P[:, LW], 1.2, axis=0, mode='nearest')      # (no nearer to the shoulder than a hand comes)
    for t in range(T): v = goal[t] - P[t, LS]; l = np.linalg.norm(v); goal[t] += v / l * max(0, .30 - l) * .85
    if kind == 'serve':      # (the ball lies in a hand that everybody can bring there: with the arm straight a short player's stayed 10 cm behind it. Straight from the toss on, npc/sports.h release)
        arm = np.linalg.norm(P[0, LE] - P[0, LS]) + np.linalg.norm(P[0, LW] - P[0, LE])
        for t in range(T): v = goal[t] - P[t, LS]; l = np.linalg.norm(v); goal[t] -= v / l * max(0, l - .885 * arm) * (1 - bump(d[t], -32, -25, 999, 1000))
    pole = poles(c, P, False, goal)
    for t in range(T): arm_to(c, t, P[t], False, goal[t], turned[t], pole[t])
    bend(c, c.fk(), LW, LE)      # (an arm on its way to the handle or away from it has turned under its hand)
    return c, np.linalg.norm(go), np.degrees(np.linalg.norm(turn))
SK30 = ['Hips', 'Spine1', 'Spine2', 'Chest', 'Neck1', 'Neck2', 'Head', 'Jaw', 'LeftEye', 'RightEye', 'LeftShoulder', 'LeftArm', 'LeftForeArm', 'LeftHand', 'LeftHandThumbEnd', 'LeftHandMiddleEnd', 'RightShoulder', 'RightArm', 'RightForeArm',
        'RightHand', 'RightHandThumbEnd', 'RightHandMiddleEnd', 'LeftLeg', 'LeftShin', 'LeftFoot', 'LeftToeBase', 'RightLeg', 'RightShin', 'RightFoot', 'RightToeBase']
# a player's loop: his takes in order, the first beginning at the split step that opens the file (npc/sports.h kClipFrom)
PLAYERS = dict(court_near=['ct_n0', 'ct_n1', 'ct_n2', 'ct_n3'], court_far=['ct_f0', 'ct_f1', 'ct_f2', 'ct_f3'], serve_near=['sv_n0', 'sv_n1', 'sv_n2'], serve_far=['sv_f0', 'sv_f1', 'sv_f2'],
               net_near=['nt_n0', 'nt_n1', 'nt_n2', 'nt_n3', 'nt_n4'], net_far=['nt_f0', 'nt_f1', 'nt_f2', 'nt_f3', 'nt_f4'])

if __name__ == '__main__':
    a = ap.parse_args(); sys.path.insert(0, a.kimodo); a.real and K.load_real(a.real); use = dict(x.split('=') for x in a.use.split(',') if x)
    if a.make_ready:
        f, at = a.make_ready.rsplit(':', 1); z = np.load(f); sel = [I[n] for n in SK30]; p = z['p'][int(at), sel].copy(); p[:, [0, 2]] -= p[0, [0, 2]]; p[:, 1] -= .03
        hop = np.repeat(p[None], 7, 0); hop[..., 1] -= (4.9 * (np.arange(-3, 4) / 30.) ** 2)[:, None]; np.savez(a.ready, p=hop, r=np.repeat(z['r'][int(at), sel][None], 7, 0)); sys.exit()
    if a.score:
        for n in K.TAKES:
            for t, m, f in best(a.takes, n)[:4]: print(f'{os.path.basename(f)[:-4]:10s} {t:6.1f}  ' + ' '.join(f'{k} {v:.0f}' for k, v in m.items()))
    if a.out:
        out = Path(a.out); out.mkdir(parents=True, exist_ok=True); z = np.load(a.ready); done = {}
        for n in [n for v in PLAYERS.values() for n in v]:
            if not best(a.takes, n) and n not in use: continue
            f = f'{a.takes}/{use[n]}.npz' if n in use else best(a.takes, n)[0][-1]
            c, off, deg = finish(n, f, z['p'].astype(float), z['r'].astype(float)); P = c.fk(); done[n] = c, P
            k = contact(n); print(f'{os.path.basename(f)[:-4]:10s} brought {off * 100:.0f} cm {deg:.0f} deg   wrist {np.percentile(FLEX(c, P, RW, RE), 95):.0f} at contact {FLEX(c, P, RW, RE)[k]:.0f}  left {np.percentile(FLEX(c, P, LW, LE), 95):.0f}')
            np.savez_compressed(out / f'{n}.npz', p=P.astype(np.float32), r=c.r.astype(np.float32))
        if len(done) == sum(map(len, PLAYERS.values())):
            import torch; from kimodo.skeleton import SOMASkeleton30, global_rots_to_local_rots; from kimodo.exports.bvh import save_motion_bvh
            sk = SOMASkeleton30().somaskel77
            for name, parts in PLAYERS.items():
                R = np.concatenate([done[n][0].r for n in parts]); X = np.concatenate([done[n][0].root for n in parts]); assert len(R) == 360, (name, len(R))
                whole = Clip.__new__(Clip); whole.r, whole.root, whole.off = R.astype(float), X.astype(float), done[parts[0]][0].off
                lens = np.cumsum([0] + [len(done[n][0].r) for n in parts[:-1]]); share = plant(whole, lens); pronate(whole); R, X = whole.r, whole.root; print(f'{name}: a shoe down {share:.0%}')
                np.savez_compressed(out / f'{name}.npz', p=whole.fk().astype(np.float32), r=R.astype(np.float32))
                R, X = R[np.r_[:360, 0]], X[np.r_[:360, 0]]      # (12 s from the first picture to the first again)
                R, X = sixty(R, X, whole.off)
                L = global_rots_to_local_rots(torch.from_numpy(R).float(), sk)
                save_motion_bvh(str(out / f'kimodo_tennis_{name}.bvh'), L, torch.from_numpy(X).float(), skeleton=sk, fps=60, standard_tpose=True); print('wrote', name)

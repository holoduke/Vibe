"""Techno dances that land on the beat: feet, hips, head and hands are given on the beat's quarters, the model makes the rest.
    .venv\\Scripts\\python.exe vibe_techno.py --out <dir> [--seeds 11,23,37] [--only a,b]
16 frames a beat; 18 beats made, beats 1..17 kept (256 frames = 16 beats, a loop). x: + is the dancer's left, z: forward, metres."""
import argparse, os, time
import numpy as np, torch
from vibe_cmp import save_bvh
from vibe_beach2 import Con
from kimodo import load_model
from kimodo.tools import seed_everything
FB, NB = 16, 18
ANK, TOE_F, TOE_Y = 0.072, 0.132, 0.021
def wave(u): return 0.5 - 0.5 * np.cos(2 * np.pi * u)           # 0 on the beat, 1 between
def lerp(keys, b, P):                                            # keys (beat, value..) round a loop of P beats, eased
    b = b % P; k = [(-P + keys[-1][0],) + tuple(keys[-1][1:])] + list(keys) + [(P + keys[0][0],) + tuple(keys[0][1:])]
    for p, q in zip(k, k[1:]):
        if p[0] <= b <= q[0]:
            u = (b - p[0]) / max(q[0] - p[0], 1e-6); u = u * u * (3 - 2 * u)
            return np.array(p[1:], float) * (1 - u) + np.array(q[1:], float) * u
# a foot: list of (beat it lands, x, z, lift on its way there); it stands from landing until 0.5 beat before the next landing
def foot(keys, b, P, fly=0.5):
    b = b % P; n = len(keys)
    for i, (t, x, z, l) in enumerate(keys):
        d = (b - t) % P; nx = keys[(i + 1) % n]; gap = (nx[0] - t) % P or P
        if d < gap:
            u = max(0.0, (d - (gap - fly)) / fly); s = u * u * (3 - 2 * u)
            return np.array([x + (nx[1] - x) * s, z + (nx[2] - z) * s, nx[3] * np.sin(np.pi * u) if u > 0 else 0.0]), u == 0 or u == 1
W = 0.19
STAND_L, STAND_R = [(0, W, 0.02, 0)], [(0, -W, -0.02, 0)]
C = {
 # weight thrown from leg to leg, a knee up between, the fists working like pistons before the belly
 "stomp": dict(P=4, t="A raver dances hard techno in a dark club, stomping from one leg to the other on every beat, knees bent, chest leaning forward, fists low and pumping, head nodding hard.",
    L=[(0, W, .03, .20), (2, W, -.02, .20)], R=[(1, -W, .03, .20), (3, -W, -.02, .20)], hip=lambda b: (.09 * np.cos(np.pi * b), .0, .88 + .055 * wave(b)), lean=.09, nod=.05,
    LH=lambda b: (.17, 1.08 + .15 * np.cos(np.pi * b), .36 + .07 * np.cos(np.pi * b)), RH=lambda b: (-.17, 1.08 - .15 * np.cos(np.pi * b), .36 - .07 * np.cos(np.pi * b))),
 # the running man: a knee comes up, the standing foot slides back under him
 "running": dict(P=2, t="A person dances the running man shuffle to techno, knees lifting in turn, the standing foot sliding back, arms bent and swinging low.",
    L=[(0, .11, .20, .24), (1, .11, -.16, .02)], R=[(1, -.11, .20, .24), (2, -.11, -.16, .02)], hip=lambda b: (0, .02, .91 + .05 * wave(b)), lean=.03, nod=.035,
    LH=lambda b: (.20, 1.08 - .10 * np.cos(np.pi * b), .26 - .15 * np.cos(np.pi * b)), RH=lambda b: (-.20, 1.08 + .10 * np.cos(np.pi * b), .26 + .15 * np.cos(np.pi * b))),
 # feet wide and nailed down, deep knees: the whole body falls on every kick, one forearm chops time
 "pound": dict(P=8, t="A raver stands wide with bent knees and pounds the beat with the whole body, head down, one forearm chopping the air in time in front of the chest, the other hand low.",
    L=[(0, .27, .03, 0)], R=[(0, -.27, -.03, 0)], hip=lambda b: (.05 * np.sin(np.pi * b / 4), -.03, .86 + .075 * wave(b)), lean=.12, nod=.06,
    LH=lambda b: (.26, 0.98 + .05 * wave(b), .22), RH=lambda b: (-.17, 1.19 + .17 * wave(b), .40)),
 # two steps left, two right, the shoulders rolling against the hips
 "sidestep": dict(P=8, t="A person dances at a techno party stepping to the side and back with bent knees, shoulders rolling, elbows close to the body, hands moving in front of the belly, relaxed and cool.",
    L=[(0, .42, .02, .06), (2, .56, .02, .06), (5, .22, .02, .06), (7, .06, .02, .06)], R=[(1, .04, -.02, .06), (3, .20, -.02, .06), (4, -.18, -.02, .06), (6, -.32, -.02, .06)],
    hip=lambda b: (.12 + .19 * np.sin(np.pi * (b - .9) / 4), 0, .90 + .045 * wave(b)), lean=.06, nod=.04,
    LH=lambda b: (.12 + .19 * np.sin(np.pi * (b - .9) / 4) + .20, 1.10 + .07 * np.sin(np.pi * b), .28 + .07 * np.cos(np.pi * b)), RH=lambda b: (.12 + .19 * np.sin(np.pi * (b - .9) / 4) - .20, 1.10 - .07 * np.sin(np.pi * b), .28 - .07 * np.cos(np.pi * b))),
 # heels kicked out low before him, one a beat, the arms cross and open
 "kick": dict(P=4, t="A raver dances fast hardcore techno, hopping and kicking the feet low forward one after the other, arms bent, fists swinging across the body.",
    L=[(0, .13, .30, .10), (1, .13, -.04, .06)], R=[(1, -.13, .30, .10), (2, -.13, -.04, .06), (3, -.13, .30, .10), (4, -.13, -.04, .06)], L2=1, hip=lambda b: (.05 * np.cos(np.pi * b) * -1, -.05, .92 + .05 * wave(b)), lean=.03, nod=.035,
    LH=lambda b: (.16 - .10 * np.cos(np.pi * b), 1.06, .30), RH=lambda b: (-.16 - .10 * np.cos(np.pi * b), 1.06, .30)),
 # lost in it: slow weight from side to side, the hands float before the face and part
 "trance": dict(P=8, t="A person dances slowly with eyes closed to hypnotic techno, swaying the weight from leg to leg, both hands floating and weaving in front of the chest and face, head rolling.",
    L=[(0, .22, .02, .03), (4, .24, .0, .03)], R=[(2, -.22, -.02, .03), (6, -.24, .02, .03)], hip=lambda b: (.11 * np.sin(np.pi * b / 2), 0, .92 + .03 * wave(b)), lean=.03, nod=.03,
    LH=lambda b: (.15 + .12 * np.sin(np.pi * b / 4), 1.36 + .15 * np.sin(np.pi * b / 4 + .6), .36), RH=lambda b: (-.15 + .12 * np.sin(np.pi * b / 4 + 1.2), 1.36 - .15 * np.sin(np.pi * b / 4 + .6), .36)),
 # low, twisting: the knees go one way, the shoulders the other
 "low": dict(P=4, t="A person dances low to dark techno in a half squat, twisting the knees and hips against the shoulders, elbows out, fists together in front of the chest, head bobbing.",
    L=[(0, .25, .05, .05), (2, .25, -.05, .05)], R=[(1, -.25, .05, .05), (3, -.25, -.05, .05)], hip=lambda b: (.07 * np.sin(np.pi * b / 2), -.05, .80 + .06 * wave(b)), lean=.14, nod=.05,
    LH=lambda b: (.13 + .10 * np.sin(np.pi * b / 2), 1.08 + .05 * wave(b), .36), RH=lambda b: (-.13 + .10 * np.sin(np.pi * b / 2), 1.08 + .05 * wave(b), .36)),
 # the drop: off both feet on every beat, a fist up
 "jump": dict(P=4, t="A raver jumps up and down on the beat at the drop of a techno track, one fist pumping in the air above the head, the other arm bent, ecstatic.",
    L=[(0, .15, .02, 0)], R=[(0, -.15, -.02, 0)], hop=.11, hip=lambda b: (0, 0, .88 + .19 * wave(b)), lean=.08, nod=.04,
    LH=lambda b: (.24, 1.14 + .10 * wave(b), .24), RH=lambda b: (-.22, 1.68 + .24 * wave(b), .22)),
}
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--out", required=True); ap.add_argument("--seeds", default="11,23,37"); ap.add_argument("--only", default=""); a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
    model = load_model("Kimodo-SOMA-RP-v1.2", device="cuda:0", default_family="Kimodo"); sk30 = model.skeleton; sk77 = sk30.somaskel77
    j30 = {n: k for k, n in enumerate(sk30.bone_order_names)}; j77 = {n: k for k, n in enumerate(sk77.bone_order_names)}; sel = [j77[n] for n in sk30.bone_order_names]; NF = FB * NB
    print(sk30.bone_order_names)
    if "kick" in C: C["kick"]["L"] = [(0, .13, .30, .10), (1, .13, -.04, .06), (2, .13, .30, .10), (3, .13, -.04, .06)]
    for name, c in C.items():
        if a.only and name not in a.only.split(","): continue
        hip = lambda f: np.array([c["hip"](x / FB) for x in np.atleast_1d(f)], np.float32)
        def con(f, js, pos):
            f = np.asarray(f); h = hip(f); q = np.stack([h[:, 0], h[:, 2], h[:, 1]], 1)[:, None]
            return Con(f, [j30["Hips"]] + [j30[j] for j in js], np.concatenate([q, np.asarray(pos, np.float32)], 1) if js else q, h[:, :2], h[:, 2], np.tile(np.array([[1.0, 0.0]], np.float32), (len(f), 1)))
        qf = np.arange(0, NF, FB // 4); feet = []
        for f in qf:
            b = f / FB; l, _ = foot(c["L"], b, c["P"]); r, _ = foot(c["R"], b, c["P"]); up = c.get("hop", 0) * max(0.0, 2 * wave(b) - 1) * 1.0
            feet.append([(p[0], ANK + p[2] + up, p[1]) for p in (l, r)] + [(p[0] * 1.12, TOE_Y + .75 * p[2] + up, p[1] + TOE_F) for p in (l, r)])
        cl = [con(qf, ["LeftFoot", "RightFoot", "LeftToeBase", "RightToeBase"], feet)]
        hf = np.arange(0, NF, FB // 4)
        head = [[(hip(f)[0, 0] * .6, hip(f)[0, 2] + .590 - .8 * c["lean"] ** 2 - .35 * c["nod"] * (1 - wave(f / FB)), hip(f)[0, 1] + .028 + c["lean"] + c["nod"] * (1 - wave(f / FB)))] for f in hf]
        cl.append(con(hf, ["Head"], head)); arms = []
        for f in hf:
            b = f / FB; h = hip(f)[0]; row = []
            for sd, k in ((1, "LH"), (-1, "RH")):
                S = np.array([h[0] + sd * .165, h[2] + .425 - .5 * c["lean"] ** 2 - .25 * c["nod"] * (1 - wave(b)), h[1] + .7 * c["lean"] + .4 * c["nod"] * (1 - wave(b))]); T = np.array(c[k](b), float); D = T - S; l = np.linalg.norm(D); U, L_ = .288, .271
                if l > .52: T = S + D * (.52 / l); l = .52
                n = (T - S) / l; x = (U * U - L_ * L_ + l * l) / (2 * l); q = np.sqrt(max(U * U - x * x, 1e-6)); pole = np.array([sd * c.get("wing", .45), -1.0, -.35]); pole -= n * pole.dot(n); pole /= np.linalg.norm(pole)
                row += [tuple(T), tuple(S + n * x + pole * q)]
            arms.append(row)
        cl.append(con(hf, ["LeftHand", "LeftForeArm", "RightHand", "RightForeArm"], arms))
        for seed in map(int, a.seeds.split(",")):
            def gen(cs):
                seed_everything(seed); o = model(c["t"], NF, num_denoising_steps=60, constraint_lst=cs, return_numpy=True, num_samples=1, cfg_weight=[2.0, 2.0])
                return {k: (v[0] if hasattr(v, "shape") and len(v.shape) > 0 and v.shape[0] == 1 else v) for k, v in o.items()}
            t0 = time.time(); P = gen(cl)["posed_joints"]; s = FB; e = s + 16 * FB
            ff = np.array([s, s + 1, s + 2, e, e + 1, e + 2]); pose = P[[s, s + 1, s + 2] * 2][:, sel]; h = pose[:, 0]
            o = gen(cl + [Con(ff, list(range(len(sel))), pose, h[:, [0, 2]], h[:, 1], np.tile(np.array([[1.0, 0.0]], np.float32), (6, 1)))])
            for k, v in list(o.items()):
                if hasattr(v, "shape") and len(v.shape) and v.shape[0] == NF: o[k] = v[s:e + 1]
            P = o["posed_joints"]; n = len(P); save_bvh(os.path.join(a.out, f"{name}_s{seed}.bvh"), o, sk77, model.fps)
            y = P[:, j77["Hips"], 1]; want = np.array([c["hip"]((k + s) / FB)[2] for k in range(n)]); lh = np.array([arms[(k + s) // 4][0] for k in range(0, n, 8)])
            print(name, seed, f"{time.time()-t0:.0f}s seam {np.abs(P[-1]-P[0]).max()*100:.1f} cm; hips off {np.abs(y-want).mean()*100:.1f} cm, range {y.min():.2f}..{y.max():.2f}; hand off {np.linalg.norm(P[::8, j77['LeftHand']]-lh, axis=1).mean()*100:.0f} cm; ankle min {P[:, j77['LeftFoot'], 1].min():.3f} toe {P[:, j77['LeftToeBase'], 1].min():.3f}; head {P[:, j77['Head'], 1].mean():.2f}", flush=True)
if __name__ == "__main__": main()

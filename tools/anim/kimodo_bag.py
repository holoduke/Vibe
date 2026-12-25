"""John Vibe off the bus with a heavy bag in the left hand, and his walk with it (the intro).
    (copied to the generator's folder as vibe_bag.py: it uses vibe_cmp.py and vibe_beach2.py there) .venv\\Scripts\\python.exe vibe_bag.py --out <dir> [--seeds ..] [--only off,walk]
x: + is his left, z: forward, metres, 30 frames a second. `off`: from the bus's floor (0.41 m up, its edge at z 0.75) down onto the pavement."""
import argparse, os, time
import numpy as np
from vibe_cmp import save_bvh
from vibe_beach2 import Con
from kimodo import load_model
from kimodo.tools import seed_everything
ANK, TOE_F, TOE_Y, W = 0.065, 0.135, 0.022, 0.105
UP = 0.41
T = {
 "off": ([("A tired soldier stands still, upright and relaxed, holding a heavy duffel bag in his left hand, left arm hanging straight down, right arm hanging loose, breathing, shifting his weight.", 58),
          ("A man carrying a heavy bag in his left hand walks calmly forward and steps down from a bus onto the pavement, leaning a little away from the weight, looking where he steps, right arm swinging a little.", 78),
          ("A man with a heavy bag in his left hand comes to a stop, stands upright and relaxed and lifts his head to look ahead.", 44)], 180,
   # hips: frame, x, z, y over the pavement
   [(0,-.02,0,1.395),(26,-.045,.0,1.388),(50,-.02,.02,1.395),(62,-.04,.12,1.385),(74,-.02,.42,1.365),(84,-.01,.74,1.265),(92,.0,.97,1.09),(98,.03,1.12,.945),(106,.02,1.32,.962),(116,-.03,1.60,.965),(128,.01,1.90,.970),(140,-.01,2.10,.975),(152,-.02,2.18,.982),(179,-.03,2.20,.986)],
   # feet: landed frame, x, z, height, lift on the way, leaves at
   dict(L=[(0,W,-.02,UP,0,0),(93,W+.01,1.05,0,.05,72),(131,W,2.06,0,.08,112)], R=[(0,-W-.02,.06,UP,0,0),(72,-W,.52,UP,.07,55),(112,-W,1.60,0,.06,94),(149,-W-.03,2.24,0,.06,132)])),
}
def smooth(u): u = np.clip(u, 0, 1); return u * u * (3 - 2 * u)
def track(K, f, c):
    K = np.asarray(K, float); f = np.asarray(f); from scipy.interpolate import PchipInterpolator; return PchipInterpolator(K[:, 0], K[:, c])(f)
def foot_at(keys, f):
    cur = keys[0]
    for a, b in zip(keys, keys[1:]):
        if f >= b[0]: cur = b
        elif f > b[5]:
            u = (f - b[5]) / (b[0] - b[5]); s = smooth(u); y0, y1 = a[3], b[3]
            return np.array([a[1] + (b[1] - a[1]) * s, y0 + (y1 - y0) * smooth((u - .35) / .65) + b[4] * np.sin(np.pi * u), a[2] + (b[2] - a[2]) * s]), False
        else: break
    return np.array([cur[1], cur[3], cur[2]]), True
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--out", required=True); ap.add_argument("--seeds", default="11,23,37,51"); ap.add_argument("--only", default="off,walk"); a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
    model = load_model("Kimodo-SOMA-RP-v1.2", device="cuda:0", default_family="Kimodo"); sk30 = model.skeleton; sk77 = sk30.somaskel77
    j30 = {n: k for k, n in enumerate(sk30.bone_order_names)}; j77 = {n: k for k, n in enumerate(sk77.bone_order_names)}; sel = [j77[n] for n in sk30.bone_order_names]
    face = lambda n: np.tile(np.array([[1.0, 0.0]], np.float32), (n, 1))
    def run(name, seg, NF, hipf, footf, handf, seed, step=None, free=None):
        def con(fr, joints, fn):
            fr = np.asarray(fr); h = np.stack([hipf(f) for f in fr]).astype(np.float32); p = np.stack([np.stack([h[i]] + [np.asarray(q, np.float32) for q in fn(f)]) for i, f in enumerate(fr)]).astype(np.float32)
            return Con(fr, [j30["Hips"]] + [j30[j] for j in joints], p, h[:, [0, 2]], h[:, 1], face(len(fr)))
        cl = [con(range(0, NF, 6), [], lambda f: [])]
        for S in "LR":
            J = "Left" if S == "L" else "Right"; fr = [f for f in range(0, NF, 3) if footf(S, f)[1]]
            cl.append(con(fr, [J + "Foot", J + "ToeBase"], lambda f: [footf(S, f)[0] + [0, ANK, 0], footf(S, f)[0] + [0, TOE_Y, TOE_F]]))
        cl.append(con(range(2, NF, 8), ["LeftHand"], lambda f: [handf(f)]) if free is None else con(range(1, NF, 4), ["LeftHand", "RightHand"], lambda f: [handf(f), free(f)]))
        def gen(c):
            seed_everything(seed)
            o = model([t for t, _ in seg], [n for _, n in seg], num_denoising_steps=100, multi_prompt=len(seg) > 1, constraint_lst=c, return_numpy=True, num_samples=1, cfg_weight=[2.0, 2.0])
            return {k: (v[0] if hasattr(v, "shape") and len(v.shape) > 0 and v.shape[0] == 1 else v) for k, v in o.items()}
        t0 = time.time(); o = gen(cl); P = o["posed_joints"]
        if step is not None:
            d = np.array([0, 0, step], np.float32); A = P[NF // 2 % 1 + 0, sel], P[1, sel]          # the end is the beginning, a loop further on
            pose = np.stack([A[0], A[1], A[0] + d, A[1] + d]).astype(np.float32); f = np.array([0, 1, NF - 2, NF - 1]); h = np.stack([hipf(k) for k in f]).astype(np.float32)
            o = gen(cl + [Con(f, list(range(len(sel))), pose, h[:, [0, 2]], h[:, 1], face(4))]); P = o["posed_joints"]
        save_bvh(os.path.join(a.out, f"{name}_s{seed}.bvh"), o, sk77, model.fps); np.save(os.path.join(a.out, f"{name}_s{seed}.npy"), P)
        e = []; sl = []
        for S in "LR":
            J = j77[("Left" if S == "L" else "Right") + "Foot"]
            for f in range(1, len(P)):
                (q, on), on0 = footf(S, f), footf(S, f - 1)[1]
                if on: e.append(np.linalg.norm(P[f, J] - q - [0, ANK, 0]))
                if on and on0: sl.append(np.linalg.norm((P[f, J] - P[f - 1, J])[[0, 2]]) * 3000)
        ac = np.linalg.norm(np.diff(P, 2, axis=0), axis=2).max(1)
        print(f"{name} s{seed}: {time.time()-t0:.0f}s feet off {np.mean(e)*100:.1f} cm (max {np.max(e)*100:.0f}), slide {np.mean(sl):.1f} cm/s, jerk max {ac.max()*100:.1f} cm at {ac.argmax()}", flush=True)
    for seed in map(int, a.seeds.split(",")):
        if "off" in a.only:
            seg, NF, H, F = T["off"]; hy = lambda f: float(track(H, f, 3)); hipf = lambda f: np.array([track(H, f, 1), hy(f), track(H, f, 2)])
            run("off", seg, NF, hipf, lambda s, f: foot_at(F[s], f), lambda f: hipf(f) + [.26, -.175, .06], seed)
        if "walk" in a.only:
            V, CY = 1.67, 29.25; NF = 119; n = 117; L = V * CY / 30        # four cycles, the frames 0, 1 come again at 117, 118
            hipf = lambda f: np.array([.022 * np.sin(2*np.pi*(f/CY + .02)) - .015, 0.955 + .016 * np.cos(4*np.pi*(f/CY + .12)), V * f / 30.0])
            def footf(S, f):      # stands from 0 to 0.60 of its own cycle; the left lands at 0
                x = (W * .75 if S == "L" else -W * .75); c = f / CY + (0 if S == "L" else .5); k = np.floor(c); u = c - k; z0 = (k - (0 if S == "L" else .5)) * L + .30 * L
                return np.array([x, 0.0, z0]), .06 < u < .46
            run("walk", [("A soldier walks forward at a steady pace carrying a heavy duffel bag in his left hand, left arm hanging straight down with the weight, leaning slightly to the right, right arm swinging naturally, looking ahead.", NF)], NF, hipf, footf, lambda f: hipf(f) + [.255, -.175, .05], seed, step=V * n / 30,
                free=lambda f: hipf(f) + [-.245 + .03 * np.cos(2*np.pi*f/CY), -.165 + .035 * np.cos(2*np.pi*f/CY), .055 + .17 * np.cos(2*np.pi*f/CY)])      # the free arm swings with the other foot
if __name__ == "__main__": main()

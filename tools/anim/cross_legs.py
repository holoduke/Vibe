"""Crosses the legs of a seated take: cross_legs.py <in.bvh> <out.bvh> knee|ankle
The generator does not get a knee over the other (it stops 10 - 15 cm short), so the two leg bones are placed here: each leg from its hip
to a knee and an ankle that are given, the foot at rest on the shin, a slow small swing of the free foot. The rest of the take is kept.
BVH after soma_to_smplh.pl, +x the body's left, facing +z. Needs numpy and scipy."""
import sys
import numpy as np
from scipy.spatial.transform import Rotation as Ro

src, dst, how = sys.argv[1:4]
head, motion = open(src).read().split('MOTION')
name, parent, offset, chan, stack, end = [], [], [], [], [], False
for w in (l.split() for l in head.splitlines()):
    if not w: continue
    if w[0] in ('ROOT', 'JOINT'): name.append(w[1]); parent.append(stack[-1] if stack else -1)
    elif w[0] == 'End': end = True
    elif w[0] == '{': stack.append(stack[-1] if end else len(name) - 1)
    elif w[0] == '}': stack.pop(); end = False
    elif w[0] == 'OFFSET' and not end: offset.append(np.array([float(x) for x in w[1:4]]))
    elif w[0] == 'CHANNELS': chan.append(w[2:])
lines = [l for l in motion.splitlines() if l.strip()]
F = np.array([[float(x) for x in l.split()] for l in lines[2:]]); T = len(F)
first = np.cumsum([0] + [len(c) for c in chan])
def order(i): return ''.join(c[0] for c in chan[i] if c.endswith('rotation')), [first[i] + k for k, c in enumerate(chan[i]) if c.endswith('rotation')]
J = {n: i for i, n in enumerate(name)}
def find(*names): return next(J[n] for n in names if n in J)
R, P = [None] * len(name), [None] * len(name)
for i in range(len(name)):
    o, q = order(i); r = Ro.from_euler(o, F[:, q], degrees=True); t = np.tile(offset[i], (T, 1))
    for k, c in enumerate(chan[i]):
        if c.endswith('position'): t[:, 'XYZ'.index(c[0])] = F[:, first[i] + k]
    p = parent[i]
    R[i], P[i] = (r, t) if p < 0 else (R[p] * r, P[p] + R[p].apply(t))

unit = lambda v: v / np.linalg.norm(v, axis=-1, keepdims=True)
def frame(d, h):                      # columns: along the bone, the hinge, the third
    h = unit(h - d * (h * d).sum(-1, keepdims=True)); return np.stack([d, h, np.cross(d, h)], -1)
def put(i, glob):                     # a joint's turn in the world -> its channels
    o, q = order(i); F[:, q] = (R[parent[i]].inv() * glob).as_euler(o, degrees=True); R[i] = glob
def leg(side, knee, ankle, toes):
    """knee, ankle: from the middle of the hips (cm); the bones keep their lengths"""
    up, lo, ft = find(side + 'UpLeg', side + '_hip', side[0] + '_Hip', side + 'Leg' if side + 'Shin' in J else side + 'UpLeg'), None, None
    lo = next(i for i in range(len(name)) if parent[i] == up); ft = next(i for i in range(len(name)) if parent[i] == lo)
    a, b = np.linalg.norm(offset[lo]), np.linalg.norm(offset[ft]); mid = P[0] * [1, 1, 1]
    hip = P[up]; to = mid + ankle - hip; far = np.minimum(np.linalg.norm(to, axis=1, keepdims=True), (a + b) * .995); along = unit(to)
    c = (a * a + far * far - b * b) / (2 * far); out = mid + knee - hip; out = unit(out - along * (out * along).sum(1, keepdims=True))
    k = hip + along * c + out * np.sqrt(np.maximum(a * a - c * c, 0)); d1, d2 = unit(k - hip), unit(hip + along * far - k); h = np.cross(d1, d2)
    x = np.array([1.0, 0, 0]); turn = lambda d, o: Ro.from_matrix(frame(d, h) @ np.linalg.inv(frame(unit(o)[None], x[None])))
    put(up, turn(d1, offset[lo])); put(lo, turn(d2, offset[ft])); put(ft, R[lo] * Ro.from_euler('x', toes, degrees=True))
    print(f'{side}: thigh {a:.2f} shin {b:.2f}  knee {(k - mid).mean(0).round(2)}  ankle {(k + d2 * b - mid).mean(0).round(2)}')
s = 2 * np.pi * np.arange(T)[:, None] / T      # (whole swings: the take stays a loop)
unit_cm = 1.0 if np.abs(np.array(offset)).max() > 3 else 0.01      # (soma_to_smplh.pl writes metres)
A = lambda v: np.array(v) * unit_cm
if how == 'knee':
    leg('Left', A([6., -2, 48]), A([4., -44, 40]), 0)
    leg('Right', A([9., 14, 40]), A([19., -21, 47]) + np.sin(3 * s) * A([.6, .3, 1.4]), 22)
else:
    leg('Left', A([15., 0, 48]), A([14., -44, 42]), 0)
    leg('Right', A([-42., 9, 26]), A([14., 12, 37]) + np.sin(2 * s) * A([.3, .2, .2]), 8)
open(dst, 'w').write(head + 'MOTION\n' + '\n'.join(lines[:2]) + '\n' + '\n'.join(' '.join(f'{v:.4f}' for v in r) for r in F) + '\n')

"""blender -b --factory-startup --python-exit-code 1 --python tools/track/make_racing_line.py -- build/vibe_roadbake.exe

Where Northbank's tyres run: the lap's path of least curvature between the kerbs, and what the tyres leave on it.
Writes shaders/northbank_line.glsl, a table over the lap (circuit_wear.glsl draws the rubber with it):
the line's place across the road, how hard the cars brake there and how hard they lean on the tyres.
Run it again after baking a changed northbank.track.
"""
import pathlib
import subprocess
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
BAKER = ROOT / (sys.argv[sys.argv.index("--")+1] if "--" in sys.argv else "build/vibe_roadbake.exe")
START = 205000
HALF = 4.05         # metres from the centre line that the middle of a car reaches (the kerbs begin at 5.2)
STEP = 4.0          # metres between the solver's points
CELLS = 312         # entries in the table (16 m each)

rows = subprocess.check_output([str(BAKER), "--baked", "--print"], cwd=ROOT).decode(errors="replace").splitlines()
i = next(i for i, row in enumerate(rows) if row.startswith("road northbank/loop "))
road = np.array([list(map(float, row.split())) for row in rows[i+1:i+1+int(rows[i].split()[-1])]])
xz, s = road[:, [0, 2]], road[:, 3]-START
s[-1] = s[-2]+np.linalg.norm(xz[-1]-xz[-2])
lap = s[-1]

n = int(round(lap/STEP))
at = np.arange(n)*lap/n
mid = np.stack([np.interp(at, s, xz[:, k]) for k in (0, 1)], 1)
ahead = np.roll(mid, -1, 0)-np.roll(mid, 1, 0)
ahead /= np.linalg.norm(ahead, axis=1)[:, None]
right = np.stack([-ahead[:, 1], ahead[:, 0]], 1)        # (x east, z south: right of the way they drive)


def bend(p):
    return np.roll(p, -1, 0)-2*p+np.roll(p, 1, 0)


# The least squared bend: accelerated projected gradient, coarse to fine through the momentum.
e = np.zeros(n)
look, t = e.copy(), 1.0
for _ in range(60000):
    p = mid+right*look[:, None]
    grad = 2*(bend(bend(p))*right).sum(1)
    new = np.clip(look-grad/34, -HALF, HALF)
    tn = .5*(1+np.sqrt(1+4*t*t))
    if ((look-new)*(new-e)).sum() > 0: tn, t = 1.0, 1.0
    look = new+(t-1)/tn*(new-e)
    e, t = new, tn

p = mid+right*e[:, None]
seg = np.linalg.norm(np.roll(p, -1, 0)-p, axis=1)
d1 = (np.roll(p, -1, 0)-np.roll(p, 1, 0))/2
b = bend(p)
curve = np.abs(d1[:, 0]*b[:, 1]-d1[:, 1]*b[:, 0])/np.maximum((d1**2).sum(1)**1.5, 1e-9)
curve = np.mean([np.roll(curve, k) for k in range(-3, 4)], 0)

# How a GT goes round it: as fast as the tyres hold in the bends, braking for them, pulling out of them.
SIDE, BRAKE, PULL, TOP = 17.0, 13.0, 6.5, 76.0
v = np.minimum(np.sqrt(SIDE/np.maximum(curve, 1e-5)), TOP)
for _ in range(2):
    for k in range(2*n-1, -1, -1):
        k %= n
        v[k] = min(v[k], np.sqrt(v[(k+1) % n]**2+2*BRAKE*seg[k]))
    for k in range(2*n):
        k %= n
        v[(k+1) % n] = min(v[(k+1) % n], np.sqrt(v[k]**2+2*PULL*(1-(v[k]/92)**2)*seg[k]))
along = (np.roll(v, -1)**2-np.roll(v, 1)**2)/(2*(seg+np.roll(seg, 1)))
brake = np.clip(-along/BRAKE, 0, 1)
lean = np.clip(v*v*curve/SIDE, 0, 1)

where = np.arange(CELLS)*lap/CELLS
table = lambda q: np.interp(where, np.append(at, lap), np.append(q, q[0]))
soft = lambda q: np.mean([np.roll(q, k) for k in (-1, 0, 1)], 0)
place = np.round(127.5+127.5*table(e)/HALF).astype(int)
marks = np.round(15*table(soft(brake))).astype(int)*16+np.round(15*table(soft(lean))).astype(int)
cell = place+256*marks
ref = np.floor((START+.5*lap)/12+.5)*12-START
words = [f"{cell[k] | (int(cell[k+1]) << 16):#010x}u" for k in range(0, CELLS, 2)]
out = ROOT/"shaders/northbank_line.glsl"
out.write_text(f"""// Made by tools/track/make_racing_line.py: do not edit. Northbank's racing line, {lap/CELLS:.2f} m an entry, two entries a word:
// 8 bits the line's place across the road (+ right), 4 bits how hard they lean on the tyres there, 4 bits how hard they brake.
const float NBL_LAP = {lap:.3f}, NBL_HALF = {HALF}, NBL_REF = {ref:.1f};      // (the road field counts from the road's middle, highway.cpp own_reference: NBL_REF metres into the lap)
const uint NBL_CELLS = {CELLS}u;
const uint NBL[{CELLS//2}] = uint[{CELLS//2}](
"""+",\n".join("    "+", ".join(words[k:k+12]) for k in range(0, len(words), 12))+");\n", newline="\n")

print(f"lap {lap:.1f} m, driven {seg.sum():.1f} m, {(seg/v).sum():.1f} s; widest {np.abs(e).max():.2f} m, "
      f"steepest move {np.abs(np.diff(e)).max()/STEP:.3f} m a metre")
for k in range(0, n, n//40):
    print(f"  s {at[k]:6.0f}  place {e[k]:+.2f}  speed {v[k]*3.6:5.0f} km/h  brake {brake[k]:.2f}  lean {lean[k]:.2f}")

"""THE THIGH GAP (2026-12-14, agent "legs"; docs/ARCHITECTURE.md "MetaHuman people", docs/animation/lafan.md "Motion, round 8").

Seen from behind, a run read as a tightrope walk: the joints were apart (gait rounds 6 and 7), but the trouser legs touched
from the crotch to the knee. Measured on the player's body (mh_hero, hip joints 18.7 cm apart - a normal man's), legs
straight under the hips: 0.4 cm between the thighs 8 cm below the crotch, 2.5 cm at mid-thigh, 3.6 cm above the knee. The
anatomy is right and the joints stay where they are (moving them would change every animation); the INNER half of each
thigh is drawn in toward the thigh's axis instead, from the crotch down to the knee.

One field over every vertex of a body file - skin and every garment alike, so layers keep their order and nothing new
shows through (the clip rule still runs after it):
  - only the leg's side of the body (x < 0 the left, x > 0 the right) and only where the vertex is on the INNER side of
    the line from the hip joint to the knee joint (the outer side and the buttocks keep their shape);
  - lateral only (x): the vertex moves k of its way toward the thigh's line;
  - by height: nothing down to TOP below the garment's crotch (the crotch seam stays closed, the tops of the thighs touch
    as in loose trousers), full RAMP further down, back to nothing at the knee joint (no bow legs, the knee and the calf as made);
  - by weight: times the vertex's weight on that leg's thigh and calf joints (the pelvis' skin, a hand at the thigh in
    the rest pose: untouched).
Pure numpy: positions in, positions out, and the numbers for the log.
"""
import numpy as np

K = 0.2           # how far of its way to the thigh's line an inner vertex moves at full strength
TOP = 0.02        # m below the crotch where it begins (the top of the thighs touch as in loose trousers)
RAMP = 0.06       # m from there to full strength
KNEE_FADE = 0.12  # m above the knee joint where it starts fading out (zero at the joint)


def crotch_y(P, tris, hips_y, floor=0.55):
    """The lowest triangle that crosses the middle plane (x = 0) between the floor and the hip joints: the crotch as drawn."""
    x = P[tris, 0]
    y = P[tris, 1].mean(1)
    c = (x.min(1) < 0.0) & (x.max(1) > 0.0) & (y > floor) & (y < hips_y)
    return float(y[c].min()) if c.any() else None


def fit(P, tris, bones, weights, joints, legs, k=K, crotch=None):
    """P (n, 3) game rest frame, metres (x the body's left -, y up); tris (m, 3); bones / weights (n, 4) rows and 0..255;
    joints {name: (x, y, z)} with Hips, LeftUpLeg, LeftLeg, RightUpLeg, RightLeg; legs {"Left"/"Right": set of rows of that
    leg (thigh, calf and their twist joints)}; crotch: the crotch's height to use (the nearest level's - a far level's
    coarse triangles cross the middle lower down; None: this mesh's own). Returns (new P, info dict)."""
    P = np.asarray(P, np.float64)
    out = P.copy()
    cy = crotch if crotch is not None else crotch_y(P, np.asarray(tris), joints["Hips"][1])
    if cy is None or k <= 0.0:
        return out, {"crotch": cy, "moved": 0, "most": 0.0}
    W = np.asarray(weights, np.float64) / 255.0
    Bn = np.asarray(bones)
    moved, most = 0, 0.0
    for side, sgn in (("Left", -1.0), ("Right", 1.0)):
        hip, knee = np.array(joints[side + "UpLeg"]), np.array(joints[side + "Leg"])
        rows = np.array(sorted(legs[side]))
        w = (W * np.isin(Bn, rows)).sum(1)
        y = P[:, 1]
        # height: 0 above the crotch, 1 from RAMP below it, fading to 0 at the knee joint
        h = np.clip((cy - TOP - y) / RAMP, 0.0, 1.0) * np.clip((y - knee[1]) / KNEE_FADE, 0.0, 1.0)
        t = (hip[1] - y) / (hip[1] - knee[1])
        ax = hip[0] + t * (knee[0] - hip[0])               # the thigh's line at this height
        inner = sgn * (ax - P[:, 0])                       # > 0: between the line and the middle
        sel = (sgn * P[:, 0] > 0.0) & (inner > 0.0) & (h > 0.0) & (w > 0.0)
        d = k * h[sel] * w[sel] * (ax[sel] - P[sel, 0])
        out[sel, 0] += d
        moved += int(sel.sum())
        if sel.any():
            most = max(most, float(np.abs(d).max()))
    return out, {"crotch": cy, "moved": moved, "most": most}

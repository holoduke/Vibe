"""The tennis players of West Court (npc/sports.h): one take per stroke, split step to split step, from text plus key places.
    <kimodo>/.venv/Scripts/python.exe tools/anim/kimodo_tennis.py --kimodo <dir> --textenc <dir> --out <dir> [--only ct_n0,..] [--seeds 0,1] [--n 8]
A stroke's choreography is a handful of keys (below): where the hips are and face, where the wrists and the racket are at the turn,
the take-back, the drop, the contact and the finish, and where the feet stand while the ball is hit. The model makes the rest.
Design frame, for a right-hander who looks at the net: r right, u up, f forward, metres; d = frames from the contact (30 a second).
Every take begins and ends in the same full pose (a split step in the air as the opponent hits), so that they join: tennis_join.py."""
import argparse, os, sys, time
from pathlib import Path
import numpy as np
ap = argparse.ArgumentParser()
ap.add_argument('--kimodo', required=True); ap.add_argument('--textenc', required=True); ap.add_argument('--out', required=True)
ap.add_argument('--only', default=''); ap.add_argument('--seeds', default='0'); ap.add_argument('--n', type=int, default=8)
ap.add_argument('--steps', type=int, default=100); ap.add_argument('--cfg', default='2.0,3.0'); ap.add_argument('--ready', default='', help='npz with the joining pose (made by --only ready)'); ap.add_argument('--real', default='', help='npz with the recorded strokes (tennis_real.py)')
T45 = np.radians(45.0)
def unit(v): v = np.asarray(v, float); return v / np.linalg.norm(v)
def gen(v): v = np.asarray(v, float); return v * np.array([-1.0, 1.0, 1.0])      # design (r,u,f) -> the generator's (x: the body's left, y, z)
def rot(ax, t):
    ax = unit(ax); K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]]); return np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * K @ K
# THE GRIP. The handle runs across the palm 45 degrees between the thumb's side and the fingers. `grip` (degrees) is how far the hand has
# gone round it: + under the handle (semi-western, a topspin forehand), - on top (continental, slices and serves).
def hand_frame(right):
    # MEASURED in the game (2026-12-28): the hand of the cooked clips, as people/tennis_pose.h reads it (rest fingers and knuckles), in the generator's hand - 144 moments,
    # the same within 3 degrees. Taken for the generator's own axes it was 37 degrees off, and every racket stood 25 to 30 degrees from where it was meant.
    f1, a = (unit((-.951, .006, .309)), np.array((.263, .541, .799))) if right else (unit((.946, .106, .307)), np.array((-.318, .496, .808)))
    a = unit(a - f1 * (a @ f1)); return f1, a, np.cross(a, f1) if right else np.cross(f1, a)
def hand_rot(axis, face, grip, right=True):
    """axis: butt to tip, face: where the palm's side of the strings looks (both in the generator's frame) -> the hand's world rotation"""
    f1, a, n = hand_frame(right)
    yl = np.sin(T45) * f1 + np.cos(T45) * a; g = np.radians(grip) * (1 if right else -1)
    zl = rot(yl, -g) @ n; y = unit(axis); z = np.asarray(face, float); z = unit(z - y * (z @ y))
    return np.stack([y, z, np.cross(y, z)], 1) @ np.stack([yl, zl, np.cross(yl, zl)], 1).T
PALM, BACK = 0.085, 0.02
def forearm(hips, head, hip, w, right=True):
    """about where a relaxed arm's forearm points with the wrist at w: the elbow hangs down and out"""
    s = 1 if right else -1; h = np.radians(head); side = np.array([-np.cos(h), 0, -np.sin(h)]) * s; fwd = np.array([-np.sin(h), 0, np.cos(h)])
    sh = np.array([hips[0], hip + .43, hips[2]]) + side * .17 + fwd * .08; d = np.asarray(w) - sh; D = np.clip(np.linalg.norm(d), .15, .54); d = d / np.linalg.norm(d)
    pole = np.array([0, -1.0, 0]) + side * .55 - fwd * .25; pole = unit(pole - d * (pole @ d)); return unit(np.asarray(w) - (sh + d * D / 2 + pole * np.sqrt(max(.28 ** 2 - D * D / 4, 0))))
def easy_rot(axis, along, right=True):
    """the hand on a handle along `axis` with the wrist as straight as it goes: the fingers toward the forearm's line"""
    f1, a, n = hand_frame(right); yl = np.sin(T45) * f1 + np.cos(T45) * a; ql = unit(f1 - yl * (f1 @ yl)); y = unit(axis); q = unit(np.asarray(along) - y * (np.asarray(along) @ y))
    return np.stack([y, q, np.cross(y, q)], 1) @ np.stack([yl, ql, np.cross(yl, ql)], 1).T
def wrist(grip_at, R, right=True):
    f1, _, n = hand_frame(right); return np.asarray(grip_at) - R @ (PALM * f1 + BACK * n)
def racket_of(R, grip, right=True):
    f1, a, n = hand_frame(right); yl = np.sin(T45) * f1 + np.cos(T45) * a; g = np.radians(grip) * (1 if right else -1)
    return R @ yl, R @ (rot(yl, -g) @ n)
SWEET = 0.485

# ---- the strokes. K: d, hips' heading (degrees, + right), hips' height, the right hand's grip place, the racket's axis and the palm side's face
# (relative to the hips), the left wrist or None; 'on' = the left hand on the racket. feet: ankles (r, f, toes out to the right in degrees) at contact.
def key(d, head, hip, at=None, axis=None, face=None, left=None, lean=13): return dict(f=None, d=d, head=head, hip=hip, at=at, axis=axis, face=face, left=left, lean=lean)
FH = 'semi'
STROKES = {
 'topspin': dict(grip=52, ball=(.88, None, .42), feet=((-.12, .26, 25), (.24, -.26, 60)), keys=lambda h: [
   key(-32, 42, .86, (.24, 1.18, .30), (-.05, .90, .20), (-.35, 0, 1), 'on'),
   key(-15, 72, .82, (.50, 1.28, -.26), (.05, .93, -.30), (.75, .1, .5), (.42, 1.24, .46)),
   key(-5, 52, .80, (.58, h - .16, -.24), (.40, -.38, -.83), (.35, -.80, .45), (.05, 1.16, .52)),
   key(0, 20, .84, None, (.97, -.20, -.06), (0, -.05, 1), (-.26, 1.14, .30)),
   key(4, 2, .87, (.14, 1.26, .56), (.05, .80, .60), (-.75, -.35, .45), (-.30, 1.18, .20)),
   key(9, -14, .88, (-.17, 1.40, .26), (-.62, .22, -.68), (-.45, -.75, -.3), (-.32, 1.22, .24)),
   key(13, -14, .88, (-.18, 1.38, .22), (-.58, .10, -.78), (-.45, -.75, -.3), (-.30, 1.24, .26)),
   key(24, -2, .88, (-.02, 1.12, .38), (-.42, .66, .55), (-.3, 0, 1), 'on')]),
 'drive': dict(grip=42, ball=(.86, None, .44), feet=((-.10, .28, 25), (.22, -.28, 65)), keys=lambda h: [
   key(-32, 42, .87, (.24, 1.18, .30), (-.05, .90, .20), (-.35, 0, 1), 'on'),
   key(-15, 74, .84, (.52, 1.26, -.28), (.10, .90, -.40), (.80, .1, .5), (.44, 1.22, .44)),
   key(-5, 52, .83, (.58, h - .08, -.24), (.45, -.18, -.87), (.50, -.55, .60), (.05, 1.16, .52)),
   key(0, 20, .86, None, (.98, -.12, -.06), (0, 0, 1), (-.26, 1.12, .28)),
   key(4, 2, .88, (.18, 1.16, .62), (.10, .55, .82), (-.85, -.15, .40), (-.30, 1.14, .18)),
   key(9, -12, .88, (-.18, 1.36, .30), (-.66, .30, -.60), (-.55, -.65, -.3), (-.32, 1.20, .24)),
   key(13, -14, .88, (-.18, 1.38, .22), (-.58, .10, -.78), (-.45, -.75, -.3), (-.30, 1.24, .26)),
   key(24, -2, .88, (-.02, 1.12, .38), (-.42, .66, .55), (-.3, 0, 1), 'on')]),
 'backhand': dict(grip=-60, two=True, ball=(-.80, None, .42), feet=((-.26, -.24, -60), (.06, .26, -30)), keys=lambda h: [
   key(-32, -42, .87, (-.18, 1.12, .30), (-.10, .90, .15), (.45, 0, -1), 'on'),
   key(-15, -72, .83, (-.42, 1.14, -.16), (-.28, .72, -.60), (.80, -.2, -.55), 'on'),
   key(-5, -52, .81, (-.46, h - .12, -.08), (-.42, -.30, -.85), (.45, .55, -.70), 'on'),
   key(0, -20, .85, None, (-.97, -.10, -.02), (0, .04, -1), 'on'),
   key(4, -4, .87, (-.02, 1.20, .52), (-.10, .62, .74), (.85, .25, -.40), 'on'),
   key(9, 14, .88, (.20, 1.38, .24), (.60, .25, -.72), (.50, .70, .35), 'on'),
   key(13, 14, .88, (.22, 1.36, .20), (.56, .12, -.80), (.50, .70, .35), 'on'),
   key(24, 2, .88, (.05, 1.12, .38), (-.28, .70, .55), (-.3, 0, 1), 'on')]),
 'slice': dict(grip=-35, ball=(-.70, None, .46), feet=((-.30, -.26, -70), (.04, .32, -40)), keys=lambda h: [
   key(-32, -45, .87, (-.12, 1.20, .28), (-.15, .93, .05), (.45, 0, -1), 'on'),
   key(-14, -78, .83, (-.30, 1.38, .02), (-.20, .76, -.62), (.85, -.35, -.40), 'on'),
   key(-5, -66, .81, (-.38, h + .28, .14), (-.62, .45, -.62), (.52, -.45, -.72), (-.34, 1.26, -.08)),
   key(0, -48, .80, None, (-.96, .16, .02), (.05, -.30, -.95), (-.52, 1.12, -.22)),
   key(5, -36, .82, (-.10, .84, .68), (-.55, .38, .74), (.70, -.60, -.35), (-.66, 1.08, -.28)),
   key(11, -22, .86, (.26, 1.02, .58), (.25, .62, .74), (.75, -.62, .15), (-.50, 1.02, -.16)),
   key(22, 0, .88, (.06, 1.12, .38), (-.30, .82, .45), (-.3, 0, 1), 'on')]),
 'volley_f': dict(grip=45, ball=(.64, None, .56), feet=((.10, .36, 10), (.20, -.26, 50)), keys=lambda h: [
   key(-20, 24, .85, (.22, 1.20, .34), (.10, .93, .15), (-.15, 0, 1), (-.05, 1.20, .36)),
   key(-8, 42, .83, (.42, h + .02, .16), (.42, .88, -.18), (.35, -.12, .92), (-.06, 1.20, .42)),
   key(0, 28, .81, None, (.72, .68, .08), (0, .14, .98), (-.22, 1.14, .26)),
   key(5, 18, .82, (.26, h - .28, .62), (.55, .66, .50), (-.25, .28, .92), (-.26, 1.10, .22)),
   key(15, 4, .87, (.10, 1.14, .38), (-.15, .88, .40), (-.3, 0, 1), 'on')]),
 'volley_b': dict(grip=-52, ball=(-.58, None, .56), feet=((-.20, -.26, -50), (-.06, .36, -10)), keys=lambda h: [
   key(-20, -26, .85, (-.06, 1.20, .32), (-.20, .93, .10), (.20, 0, -1), 'on'),
   key(-8, -48, .83, (-.22, h + .04, .18), (-.35, .88, -.25), (.45, -.12, -.88), 'on'),
   key(0, -34, .81, None, (-.72, .68, .06), (0, -.14, -.98), (-.42, 1.18, -.02)),
   key(5, -24, .82, (-.10, h - .28, .64), (-.55, .66, .50), (.30, -.28, -.90), (-.48, 1.12, -.06)),
   key(15, -4, .87, (.06, 1.14, .38), (-.25, .88, .35), (-.3, 0, 1), 'on')]),
 'smash': dict(grip=0, ball=(.16, None, .30), feet=((-.10, .24, 30), (.12, -.26, 75)), keys=lambda h: [
   key(-20, 62, .87, (.30, 1.36, .02), (.10, .95, -.10), (.60, 0, .80), (.10, 1.62, .36)),
   key(-10, 74, .83, (.34, 1.52, -.18), (-.05, .90, .20), (.70, 0, .70), (.06, 1.90, .26)),
   key(-4, 50, .86, (.30, 1.62, -.12), (.25, -.72, -.62), (.85, .35, .20), (-.12, 1.46, .34)),
   key(0, 22, .96, None, (-.02, .98, .16), (0, -.18, .98), (-.20, 1.16, .20)),
   key(5, -4, .88, (-.02, 1.22, .62), (-.25, -.55, .80), (-.55, -.60, -.55), (-.20, 1.08, .16)),
   key(11, -18, .86, (-.26, .92, .34), (-.60, -.60, -.45), (-.35, .30, -.85), (-.22, 1.10, .18)),
   key(24, 0, .88, (.02, 1.12, .36), (-.30, .82, .45), (-.3, 0, 1), 'on')]),
}
# THE SERVE'S TURN (6 s): the last return is caught in the free hand, he walks to his mark, sets up side on, tosses and serves. Frames from the
# start; the feet stand still from the set-up to the push. The contact with the ball in the air is frame 135.
def serve_keys(u, mark=((-.02, .22, 45), (.14, -.24, 85))):
    k = lambda f, *a, **o: dict(key(*a, **o), f=f)
    out = [k(45, -90, 8, .90, (.36, .98, .26), (.35, .45, .82), (-.8, 0, .4), (-.24, 1.00, .34)),
           k(62, -73, 35, .92, (.30, .94, .30), (.10, .42, .90), (-.8, 0, .2), (-.10, 1.02, .40)),
           k(84, -51, 72, .93, (.14, 1.06, .36), (-.12, .28, .95), (-.7, .1, -.1), (.02, 1.08, .56)),
           k(96, -39, 74, .92, (.14, 1.03, .36), (-.12, .22, .96), (-.7, .1, -.1), (.02, 1.05, .56)),
           k(106, -29, 74, .93, (.15, 1.08, .34), (-.12, .28, .95), (-.7, .1, -.1), (.02, 1.10, .54)),
           k(111, -24, 76, .92, (.26, .84, .16), (.18, -.55, .60), (.4, .2, .3), (.06, .92, .46)),
           k(115, -20, 77, .90, (.42, .92, -.16), (.42, -.55, -.60), (.6, -.2, .4), (.02, 1.52, .40), lean=4),
           k(123, -12, 80, .80, (.38, 1.42, -.24), (-.10, .97, .12), (.80, 0, .5), (-.02, 1.84, .22), lean=-6),
           k(130, -5, 50, .93, (.27, 1.62, -.10), (.20, -.88, -.36), (.80, .30, -.20), (-.14, 1.40, .32), lean=4),
           k(135, 0, 20, 1.00, None, (-.04, .985, .12), (0, -.14, .99), (-.20, 1.14, .16), lean=14),
           k(141, 6, -8, .88, (-.06, 1.14, .66), (-.30, -.60, .74), (-.55, -.55, -.50), (-.18, 1.04, .16), lean=26),
           k(147, 12, -20, .85, (-.30, .84, .32), (-.60, -.62, -.42), (-.35, .30, -.85), (-.20, 1.10, .18), lean=24),
           k(162, 27, -2, .88, (.02, 1.10, .38), (-.30, .82, .45), (-.3, 0, 1), 'on')]
    for q in out: q['feet'] = mark if 84 <= q['f'] <= 128 else ((-.06, .34, 20), None) if q['f'] == 141 else None
    return out
STROKES['serve'] = dict(grip=-5, ball=(.10, None, .34), feet=None, frames=serve_keys)
OUT = 30      # frames a second
# ---- the takes: name -> stroke, the ball's place at the contact, the hips' way (from the middle and back), how far he steps in, frames before and after
def T(stroke, ball_r, ball_u, step=0., frames=(45, 45)): return dict(stroke=stroke, r=ball_r, u=ball_u, step=step, frames=frames)
TAKES = {
 'ct_n0': T('topspin', 2.86, .94), 'ct_n1': T('slice', -2.30, .80, .34), 'ct_n2': T('drive', 1.62, 1.22, .15), 'ct_n3': T('backhand', -3.08, 1.03),
 'ct_f0': T('backhand', -1.94, 1.08), 'ct_f1': T('drive', 2.95, 1.00), 'ct_f2': T('topspin', 2.08, .85), 'ct_f3': T('slice', -2.68, .89, .20),
 'sv_n1': T('backhand', -1.66, 1.06), 'sv_n2': T('topspin', 1.83, 1.01),
 'sv_f0': T('drive', 2.03, 1.04), 'sv_f1': T('slice', -2.30, .83, .25),
 'sv_f2': T('backhand', -1.17, 1.12, 0, (45, 135)), 'sv_n0': T('serve', 1.14, 2.26, .12, (135, 45)),
 'nt_n0': T('drive', 1.89, .92, 0, (36, 36)), 'nt_n1': T('slice', -1.82, .86, .31, (36, 36)), 'nt_n2': T('topspin', 2.65, .91, 0, (36, 36)),
 'nt_n3': T('backhand', -2.10, 1.13, 0, (36, 36)), 'nt_n4': T('drive', 1.66, 1.06, 0, (36, 36)),
 'nt_f0': T('volley_b', -1.58, 1.24, .62, (36, 36)), 'nt_f1': T('volley_f', 1.78, 1.03, .43, (36, 36)), 'nt_f2': T('smash', .50, 2.23, -.80, (36, 36)),
 'nt_f3': T('volley_b', -1.87, 1.11, .48, (36, 36)), 'nt_f4': T('volley_f', 1.27, 1.36, .73, (36, 36)),
}
# THE GROUND STROKES ARE REAL PLAYERS' (2026-12-28; tennis_real.py). Typed keys made an arm with the elbow at the ribs, the ball 36 cm from the hips and a hand
# at 5 m/s; players hit it 50 to 70 cm out at 9 to 11. So the whole body through the swing - every joint, the feet, the hips' way - is a recorded
# stroke's, and only the racket's axis is laid down here (nobody recorded it), kept within what the recorded forearm's wrist can do.
REAL = dict(ct_n0='fh_low', ct_n2='fh_high', ct_f1='fh_flat', ct_f2='fh_low2', sv_n2='fh_run', sv_f0='fh_step', nt_n0='fh_deep', nt_n2='fh_calm', nt_n4='fh_full',
            ct_n3='bh_low', ct_f0='bh_turn', sv_n1='bh_step', sv_f2='bh_calm', nt_n3='bh_open',
            ct_n1='sl_long', ct_f3='sl_reach', sv_f1='sl_deep', nt_n1='sl_low', sv_n0='up_serve', nt_f2='up_serve')      # (a smash is a serve from the raised arm on)
SWUNG, FIRST, LAST = {}, 0, 0      # name -> the joints' places [frames, joints, 3], the generator's axes, the hips over the origin at the contact; its first and last frame from it
JOINTS = ['Hips', 'Neck1', 'Head', 'LeftArm', 'LeftForeArm', 'LeftHand', 'RightArm', 'RightForeArm', 'RightHand', 'LeftLeg', 'LeftShin', 'LeftFoot', 'LeftToeBase', 'RightLeg', 'RightShin', 'RightFoot', 'RightToeBase']
def load_real(path):
    global FIRST, LAST
    z = np.load(path); assert list(z['names']) == JOINTS; FIRST = int(z['first'])
    for n in z.files:
        if n[2] == '_': SWUNG[n] = z[n].astype(float)
    LAST = FIRST + len(next(iter(SWUNG.values()))) - 1
def real(name): return SWUNG.get(REAL.get(name))
def swing_window(name): return (-40 if TAKES[name]['stroke'] == 'serve' else -14 if TAKES[name]['stroke'] == 'smash' else -20 if TAKES[name]['frames'][0] >= 45 else -16), 14      # (what is taken from the recording, in frames from the contact)
AXES = dict(fh=((-24, (0, .92, .30)), (-19, (.10, .96, .12)), (-14, (.18, .95, -.10)), (-9, (.30, .62, -.72)), (-6, (.36, .05, -.93)), (-4, (.48, -.36, -.80)), (-2, (.78, -.36, -.50)), (0, (.985, -.10, -.06)),
        (1, (.80, .32, .46)), (2, (.36, .74, .56)), (4, (-.48, .82, .10)), (7, (-.62, .28, -.72)), (11, (-.48, -.20, -.85)), (15, (-.46, -.05, -.88)), (20, (-.42, .50, .60))),
    bh=((-24, (-.05, .92, .30)), (-19, (-.15, .95, .10)), (-14, (-.25, .85, -.45)), (-9, (-.20, .25, -.95)), (-6, (-.25, -.25, -.93)), (-4, (-.45, -.42, -.78)), (-2, (-.82, -.32, -.48)), (0, (-.985, -.12, 0)),
        (1, (-.88, .12, .46)), (2, (-.62, .48, .62)), (4, (.10, .92, .38)), (7, (.62, .45, -.64)), (11, (.52, -.05, -.85)), (15, (.45, .10, -.88)), (20, (.10, .75, .60))),
    sl=((-24, (-.05, .93, .25)), (-19, (-.15, .96, -.10)), (-14, (-.10, .84, -.52)), (-9, (-.08, .74, -.67)), (-6, (-.25, .66, -.70)), (-4, (-.52, .52, -.68)), (-2, (-.84, .34, -.42)), (0, (-.97, .16, .02)),
        (1, (-.92, .12, .36)), (2, (-.80, .10, .60)), (4, (-.48, .14, .87)), (7, (-.10, .34, .94)), (11, (.20, .58, .79)), (15, (.12, .76, .64)), (20, (-.15, .85, .50))),
    up=((-42, (.05, .15, .98)), (-36, (.05, -.10, .99)), (-31, (.20, -.70, .68)), (-27, (.45, -.80, -.40)), (-23, (.60, -.25, -.76)), (-19, (.50, .50, -.70)), (-15, (.25, .95, -.20)), (-11, (-.10, .98, .15)), (-8, (-.30, .80, -.50)), (-6, (-.10, -.10, -.99)),
        (-4, (.25, -.60, -.76)), (-3, (.45, -.45, -.77)), (-2, (.30, .05, -.95)), (-1, (-.10, .80, -.58)), (0, (-.40, .89, .22)), (1, (-.44, .64, .62)), (2, (-.38, .20, .90)), (4, (-.30, -.62, .73)), (7, (-.45, -.88, .10)), (11, (-.58, -.66, -.48)),
        (15, (-.55, -.45, -.70)), (20, (-.45, .30, .20))))
def racket_way(name):
    """the racket's axis through a recorded stroke, frames FIRST .. LAST: the table's, 25 to 88 degrees off the forearm (as far as a wrist goes; a serve's nearly in line with it), always on the thumb's side - so where
    the table passes along the forearm the forearm rolls round, over some frames: its angle about itself is held to the table's by how plainly the table says it, and is smooth"""
    if name in WAY: return WAY[name]
    S, A = real(name), AXES[REAL[name][:2]]; n = len(S); ds = np.arange(n) + FIRST; al = unit_rows(S[:, 8] - S[:, 7]); T_ = unit_rows(np.stack([np.interp(ds, [a for a, _ in A], [gen(b)[k] for _, b in A]) for k in range(3)], 1))
    e = np.zeros((n, 3)); e[0] = unit(np.cross(al[0], [.3, .8, .5]))
    for k in range(1, n): e[k] = unit(e[k - 1] - al[k] * (e[k - 1] @ al[k]))      # (carried along the forearm's way without a roll of its own)
    e2 = np.cross(al, e); x, y = (T_ * e).sum(1), (T_ * e2).sum(1); psi = np.unwrap(np.arctan2(y, x)); w = x * x + y * y; w[-FIRST] = 100.
    D = np.diff(np.eye(n), axis=0); C = 2.0 * D.T @ D; best = None; thin = [k for k in range(-FIRST - 16, -FIRST + 12) if w[k] < .25 and w[k] == w[k - 1:k + 2].min()]
    for way in np.ndindex(*[3] * len(thin)):      # (round one side or the other, where the table does not say: the way that rolls least)
        p = psi + sum(((o - 1) * 2 * np.pi * (np.arange(n) >= k) for o, k in zip(way, thin)), np.zeros(n)); q = np.linalg.solve(np.diag(w) + C, w * p); cost = (w * (q - p) ** 2).sum() + q @ C @ q
        if best is None or cost < best[0]: best = cost, q
    psi = best[1]; th = np.clip(np.arccos(np.clip((T_ * al).sum(1), -1, 1)), np.radians(10 if REAL[name][:2] == 'up' else 25), np.radians(88))
    WAY[name] = al * np.cos(th)[:, None] + (e * np.cos(psi)[:, None] + e2 * np.sin(psi)[:, None]) * np.sin(th)[:, None]; return WAY[name]
WAY, unit_rows = {}, lambda v: v / np.linalg.norm(v, axis=1, keepdims=True)
def real_hand(name, d):
    """the hand's turn at frame d of a recorded stroke; at the ball the strings look to the net, and what that wants of the hand - a turn about the handle - comes in and goes over five frames"""
    k = int(round(d)) - FIRST; S = real(name); g = STROKES[TAKES[name]['stroke']]['grip']; easy = lambda k: easy_rot(racket_way(name)[k], unit(S[k][8] - S[k][7])); hit = racket_way(name)[-FIRST]
    C = hand_rot(hit, gen(dict(fh=(-.05, -.05, 1), bh=(0, .04, -1), sl=(.05, -.22, -.97), up=(0, -.14, .99))[REAL[name][:2]]), g) @ easy(-FIRST).T; near = max(0, 1 - abs(d) / 6)
    roll = np.arctan2((np.array([C[2, 1] - C[1, 2], C[0, 2] - C[2, 0], C[1, 0] - C[0, 1]]) / 2) @ hit, (np.trace(C) - 1) / 2); return rot(racket_way(name)[k], roll * near * near * (3 - 2 * near)) @ easy(k)
def ball_of(name):
    """the ball at the contact from the hips (r, u, f)"""
    s = STROKES[TAKES[name]['stroke']]; S = real(name)
    if S is None: return np.array([s['ball'][0], TAKES[name]['u'], s['ball'][2]])
    R = real_hand(name, 0); f1, _, n = hand_frame(True); return gen(S[-FIRST][8] + R @ (PALM * f1 + BACK * n) + racket_of(R, s['grip'])[0] * SWEET)
WORDS = dict(
 topspin='A tennis player lands a split step, turns and runs to the right with quick steps, loads on the right leg, hits a powerful topspin forehand with the racket in the right hand, follows through over the left shoulder and shuffles sideways back to the middle.',
 drive='A tennis player lands a split step, turns the shoulders, moves to the right with quick steps, steps in and hits a forehand drive with the racket in the right hand, follows through over the left shoulder and shuffles sideways back to the middle.',
 backhand='A right-handed tennis player lands a split step, turns and runs to the left, steps forward with the right foot, hits a two-handed backhand with both hands on the racket, follows through over the right shoulder and shuffles sideways back to the middle.',
 slice='A right-handed tennis player lands a split step, turns and moves to the left, bends the knees, steps forward with the right foot and hits a one-handed backhand slice from high to low, the left arm stretching back, then shuffles back to the middle.',
 volley_f='A tennis player at the net lands a split step, turns the shoulders, steps forward with the left foot and punches a forehand volley with a short swing of the right hand, then steps back to a ready stance.',
 volley_b='A tennis player at the net lands a split step, turns the shoulders to the left, steps forward with the right foot and punches a one-handed backhand volley with a short swing, then steps back to a ready stance.',
 serve='A tennis player catches a ball with the left hand, walks a step, stands sideways behind the baseline, tosses the ball up with the straight left arm, bends the knees and hits a powerful tennis serve overhead with the right hand, lands on the left foot and gets ready.',
 smash='A tennis player turns sideways and moves back with crossover steps, points up at the ball with the left hand, and hits an overhead smash with the right hand, then moves forward to a ready stance.')
WORDS['wait'] = WORDS['backhand'][:-1] + ', stands relaxed, shifting the weight from foot to foot, then crouches into a ready stance.'
READY = 'A tennis player waits in an athletic ready stance facing the net, back upright, knees slightly bent, feet wide apart side by side, both hands holding the racket in front, bouncing lightly on the balls of the feet, then does a small split step hop.'

if __name__ == '__main__':
    a = ap.parse_args()
    sys.path[:0] = [a.kimodo, str(Path(__file__).parent)]
    import torch
    from kimodo.sanitize import sanitize_texts
    from kimodo_text import features
    from vibe_cmp import PosCon
    from kimodo import load_model
    from kimodo.tools import seed_everything
    out = Path(a.out); out.mkdir(parents=True, exist_ok=True)

    class Con(PosCon):
        """places and world rotations of joints at one frame each (vibe_cmp.PosCon with rotations)"""
        def __init__(self, frames, joints=(), pos=None, root=None, y=None, head=None, rots=None, rot_joints=()):
            super().__init__(frames, list(joints), pos, root, y, head)
            self.rots = None if rots is None else torch.as_tensor(np.asarray(rots), dtype=torch.float32).to(self.frames.device)      # [T, J, 3, 3]
            self.rot_joints = torch.as_tensor(list(rot_joints), dtype=torch.long).to(self.frames.device)
        def update_constraints(self, d, i):
            super().update_constraints(d, i)
            if self.rots is not None:
                pairs = torch.stack((self.frames[:, None].expand(-1, len(self.rot_joints)), self.rot_joints.expand(len(self.frames), -1)), -1).reshape(-1, 2)
                d['global_joints_rots'].append(self.rots.reshape(-1, 3, 3)); i['global_joints_rots'].append(pairs)
    todo = [n for n in ['ready'] + list(TAKES) if (not a.only and n != 'ready') or n in a.only.split(',')]
    text = {n: READY if n == 'ready' else WORDS['wait' if n == 'sv_f2' else TAKES[n]['stroke']] for n in todo}
    clean = {n: sanitize_texts([t])[0] for n, t in text.items()}
    F = features(list(clean.values()), out / 'text.pt', a.textenc)
    look = lambda ts: (torch.stack([F[t] for t in sanitize_texts(ts)]).to('cuda:0'), [1] * len(ts))
    model = load_model('Kimodo-SOMA-RP-v1.2', device='cuda:0', default_family='Kimodo', text_encoder=look)
    sk = model.skeleton; sk77 = sk.somaskel77
    J = {n: k for k, n in enumerate(sk.bone_order_names)}; J77 = {n: k for k, n in enumerate(sk77.bone_order_names)}; SEL = [J77[n] for n in sk.bone_order_names]
    heading = lambda deg: np.array([np.cos(np.radians(-deg)), np.sin(np.radians(-deg))], np.float32)
    ease = lambda u: u * u * (3 - 2 * u)
    ready = np.load(a.ready) if a.ready else None
    if a.real: load_real(a.real)

    def hands(k, grip, hips, on=True):
        """a key's hands: joints, places, rotations"""
        ax, fc = gen(k['axis']), gen(k['face']); g = hips + gen(k['at']); easy = lambda at, right: easy_rot(ax, forearm(hips, k['head'], k['hip'], at, right), right)
        R = hand_rot(ax, fc, grip) if k['d'] == 0 and k['f'] else easy(g, True)      # (the face counts at the ball; else the wrist is at ease)
        js, ps, rj, rs = ['RightHand'], [wrist(g, R)], ['RightHand'], [R]
        if isinstance(k['left'], str):      # on the throat (one-handed strokes) or on the handle above the right hand
            at = g + unit(ax) * (.11 if k.get('two') else .27)
            L = easy(at, False); js.append('LeftHand'); ps.append(wrist(at, L, False)); rj.append('LeftHand'); rs.append(L)
        elif k['left'] is not None: js.append('LeftHand'); ps.append(hips + gen(k['left']))
        return js, ps, rj, rs

    def trunk(k, hips):
        """the neck's place: an upright back leaning `lean` degrees to where the hips face"""
        h, l = np.radians(k['head']), np.radians(k['lean']); return hips * [1, 0, 1] + np.array([-np.sin(h) * np.sin(l) * .46, k['hip'] + .46 * np.cos(l), np.cos(h) * np.sin(l) * .46])

    def build(name):
        if name == 'ready':
            NF = 60; cl = []
            grid = np.arange(0, NF, 3); up = np.where((grid >= 27) & (grid <= 33), .90, .84)
            cl.append(Con(grid, [], None, np.zeros((len(grid), 2), np.float32), None, np.tile(heading(0), (len(grid), 1))))
            for f, h, lift in ((3, .85, 0), (10, .84, 0), (18, .82, 0), (24, .86, 0), (30, .91, .05), (37, .81, 0), (44, .83, 0), (50, .85, 0), (56, .85, 0)):
                k = key(0, 0, h, (.09, .98 + (h - .85) * .8, .42), (-.36, .58, .73), (-.30, 0, 1), 'on')
                js, ps, rj, rs = hands(k, 0, np.zeros(3))
                js += ['Hips', 'LeftFoot', 'RightFoot', 'Neck1']; ps += [np.array([0, h, -.02]), np.array([.29, .09 + lift, -.02]), np.array([-.29, .09 + lift, -.02]), trunk(k, np.zeros(3))]
                w = np.arange(-1, 2) if 25 < f < 40 else np.arange(-3, 4); n = len(w)
                cl.append(Con(f + w, [J[j] for j in js], np.repeat(np.array(ps, np.float32)[None], n, 0), np.zeros((n, 2), np.float32), np.full(n, h, np.float32), np.repeat(heading(0)[None], n, 0), np.repeat(np.array(rs)[None], n, 0), [J[j] for j in rj]))
            return NF, cl
        t = TAKES[name]; s = STROKES[t['stroke']]; before, after = t['frames']; NF = before + after; serve = t['stroke'] == 'serve'
        q = min(1.0, before / 45.0); end = min(NF, before + 45)
        S = real(name); ball = ball_of(name)
        at = np.array([t['r'] - ball[0], t['step']])                 # (the hips at the contact: r, f)
        drift = np.array([.10 * np.sign(at[0]), .0])
        if t['stroke'] in ('volley_f', 'volley_b'): drift = np.array([.05 * np.sign(at[0]), .12])
        if t['stroke'] == 'smash': drift = np.array([0, .16])
        ways = [(0, 0 * at), (5 * q, .02 * at), (before - 9 * q, at - drift), (before + 5, at + .35 * drift), (before + 12 * q, at * .97 + .3 * drift), (end - 7, .02 * at), (end, 0 * at)]
        if serve: ways = [(0, 0 * at), (6, .02 * at), (52, .92 * at), (76, at + [0, -.02]), (112, at + [0, .02]), (123, at + [0, -.03]), (135, at + [0, .06]), (143, at + [0, .42]), (152, at * .85 + [0, .45]), (173, .03 * at), (NF, 0 * at)]
        def way(f):
            for (f0, p0), (f1, p1) in zip(ways, ways[1:]):
                if f <= f1: return p0 + (p1 - p0) * ease((f - f0) / (f1 - f0))
            return ways[-1][1]
        if S is not None:      # the recorded hips' way through the swing; to it and from it with its own speed
            d0, d1 = swing_window(name); hip = lambda d: at + np.array([-S[int(d) - FIRST][0][0], S[int(d) - FIRST][0][2]]); run = way
            def bend(p, v, q, w, n, u): return p * (2 * u ** 3 - 3 * u * u + 1) + v * n * (u ** 3 - 2 * u * u + u) + q * (3 * u * u - 2 * u ** 3) + w * n * (u ** 3 - u * u)
            def way(f):
                if serve and f < before + d0: return hip(d0) * ease(np.clip((f - 6) / 64, 0, 1))      # (he walks to his mark and stands)
                d = f - before; a_, b_ = before + d0, before + d1
                if d0 <= d <= d1: return hip(d)
                if d < d0: return bend(0 * at, 0 * at, hip(d0), (hip(d0 + 2) - hip(d0)) / 2, a_ - 3, np.clip((f - 3) / (a_ - 3), 0, 1))
                return bend(hip(d1), (hip(d1) - hip(d1 - 2)) / 2, 0 * at, 0 * at, end - 4 - b_, np.clip((f - b_) / (end - 4 - b_), 0, 1))
        root = lambda fs: np.array([[-way(f)[0], way(f)[1]] for f in fs], np.float32)
        cl = []; used = set()
        if serve and S is not None: stand = [S[d0 - FIRST][k] for k in (11, 12, 15, 16)]; mark = [(-a_[0], a_[2], np.degrees(np.arctan2(-(b_ - a_)[0], (b_ - a_)[2]))) for a_, b_ in (stand[:2], stand[2:])]
        keys = (s['frames'](t['u']) if S is None else s['frames'](t['u'], mark)) if serve else s['keys'](t['u'])
        if S is not None:
            keys = [k for k in keys if not d0 - 6 < k['d'] < d1 + 6]      # (not the head: told where it is, the generator turns the face away to get it there)
            UP, LEGS = [n for n in JOINTS[:9] if n != 'Head'], [n for n in JOINTS[10:] if n[-3:] != 'Leg']
            for d in [d for d in range(d0, d1 + 1) if -7 <= d <= 7 or (d - d0) % 2 == 0]:
                f = before + d; p = S[d - FIRST].copy(); p[:, 0] -= at[0]; p[:, 2] += at[1]; legs = LEGS if (d0 if serve else -11) <= d <= 8 else []
                for n in ('LeftFoot', 'RightFoot'): p[JOINTS.index(n), 1] = max(p[JOINTS.index(n), 1], .078)
                for n in ('LeftToeBase', 'RightToeBase'): p[JOINTS.index(n), 1] = max(p[JOINTS.index(n), 1], .024)
                x = p[JOINTS.index('LeftLeg')] - p[JOINTS.index('RightLeg')]; face = heading(np.degrees(np.arctan2(x[2], x[0])))
                cl.append(Con([f], [J[n] for n in UP + legs], p[None][:, [JOINTS.index(n) for n in UP + legs]].astype(np.float32), root([f]), p[:1, 1].astype(np.float32), face[None], real_hand(name, d)[None, None], [J['RightHand']])); used.add(f)
        for k in keys:
            k = dict(k); k['two'] = s.get('two')
            f = k['f'] if serve else before + (k['d'] if -16 < k['d'] < 14 else int(round(k['d'] * q)))
            k['f'] = f; rt = root([f])[0]; hips = np.array([rt[0], 0, rt[1]])
            if serve and 80 < f < 130 and S is None: hips = np.array([-at[0], 0, at[1]])      # (the feet stand: places go by the mark, not by the sway)
            if k['at'] is None: k['at'] = np.array([t['r'] - way(f)[0], t['u'], s['ball'][2] + t['step'] - way(f)[1]]) - unit(k['axis']) * SWEET
            js, ps, rj, rs = hands(k, s['grip'], hips); js += ['Hips', 'Neck1']; ps += [np.array([rt[0], k['hip'], rt[1]]), trunk(k, np.array([rt[0], 0, rt[1]]))]
            feet = k['feet'] if serve else s['feet'] if -4 <= k['d'] <= 1 else None
            for ft, j in zip(feet or (), ('LeftFoot', 'RightFoot')):
                if ft: js.append(j); ps.append((hips * [1, 0, 1] if S is None else np.array([-at[0], 0, at[1]])) + gen((ft[0], .085 if serve or j == ('LeftFoot' if s['ball'][0] > 0 else 'RightFoot') else .12, ft[1])))
            fs = [f - 1, f, f + 1] if k['d'] == 0 or (serve and k['d'] < -30) else [f]
            if k['d'] == 0:      # (through the ball: the hand goes on along the blow)
                go = gen(np.array([-.10 * np.sign(s['ball'][0]), {'topspin': .55, 'drive': .22, 'backhand': .40, 'slice': -.45, 'smash': -.1, 'serve': .1}.get(t['stroke'], -.25), 1.0]))
                sp = .10 if t['stroke'] not in ('volley_f', 'volley_b') else .05
                P = np.array([[p + (go * sp * o if j == 'RightHand' or (j == 'LeftHand' and s.get('two')) else 0) for j, p in zip(js, ps)] for o in (-1, 0, 1)], np.float32)
            else: P = np.repeat(np.array(ps, np.float32)[None], len(fs), 0)
            cl.append(Con(fs, [J[j] for j in js], P, root(fs), np.full(len(fs), k['hip'], np.float32), np.tile(heading(k['head']), (len(fs), 1)), np.tile(np.array(rs)[None], (len(fs), 1, 1, 1)), [J[j] for j in rj]))
            used |= set(fs)
        if name == 'sv_f2':      # (nobody plays to him for three seconds: a breath, the weight from side to side, down again)
            for f, h, sway in ((100, .90, .03), (118, .93, -.05), (140, .92, .05), (160, .88, 0)):
                cl.append(Con([f], [J['Hips']], np.array([[[-sway, h, 0]]], np.float32), np.array([[-sway, 0]], np.float32), np.array([h], np.float32), heading(0)[None])); used |= set(range(f - 3, f + 4))
        grid = np.array([f for f in range(4, NF - 3, 4) if f not in used]); cl.append(Con(grid, [], None, root(grid)))
        for f, h in ((6, .80), (NF - 6, .84)): cl.append(Con([f], [J['Hips']], np.array([[[root([f])[0][0], h, root([f])[0][1]]]], np.float32), root([f]), np.array([h], np.float32), heading(0)[None]))
        # the joining pose at both ends: two frames on this side of the seam
        P, R = ready['p'], ready['r']; m = len(P) // 2
        for f, i in ((0, m), (1, m + 1), (NF - 2, m - 2), (NF - 1, m - 1)):
            cl.append(Con([f], range(len(SEL)), P[i][None].astype(np.float32), np.zeros((1, 2), np.float32), P[i][:1, 1].astype(np.float32), heading(0)[None], R[i][None], range(len(SEL))))
        return NF, cl
    for name in todo:
        NF, cl = build(name)
        for seed in map(int, a.seeds.split(',')):
            seed_everything(seed); t0 = time.time()
            o = model([text[name]] * a.n, NF, num_denoising_steps=a.steps, constraint_lst=cl, post_processing=False, return_numpy=True, cfg_weight=[float(x) for x in a.cfg.split(',')], progress_bar=lambda x: x)
            for i in range(a.n):
                P, R = o['posed_joints'][i], o['global_rot_mats'][i]
                np.savez_compressed(out / f'{name}_{seed}{chr(97 + i)}.npz', p=P.astype(np.float32), r=R.astype(np.float32))
            print(name, seed, f'{time.time() - t0:.1f}s', flush=True)

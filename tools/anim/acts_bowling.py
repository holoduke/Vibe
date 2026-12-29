"""The bowler's delivery, for kimodo_act.py: four steps and a slide, the ball let go beside the sliding foot. Right-handed, 30 pictures a second, his own frame at the start (r right, u up,
f ahead). The arm is a pendulum from the shoulder: `ARM` has its angle from straight down (+ ahead), everything else hangs on that:
  0.7 s   stands, the ball before the belly on the right, the left hand under it
  R       the ball is pushed out ahead and down with the first step
  L       it falls past the leg, the left hand lets go and goes out to the side
  R       up behind, as high as the hip's height and more - the trunk leans, the shoulders open
  L       the foot lands flat and slides, the knee bends; the arm swings down and through, the right leg sweeps behind to the left on its toes
  RELEASE the ball is laid down half a hand's breadth before the sliding foot's ankle
  after   the arm goes on up before the face, the elbow bends; he holds it, watches, stands up and brings the right foot beside the left
The hand's way and his own way over the floor are what the game needs too: `python acts_bowling.py` prints them."""
import os, sys
import numpy as np
RELEASE, N = 78, 141
HIPS = [      # picture, r, u, f, yaw, pitch, side
 (0, 0, .94, 0, 0, 4, 0), (17, .015, .935, .01, 0, 4, 1), (26, .02, .92, .17, 2, 7, 1), (36, .01, .90, .47, 4, 11, 1), (43, -.01, .90, .76, 7, 15, 1), (50, -.02, .89, 1.08, 10, 20, 2), (57, 0, .87, 1.42, 13, 26, 3),
 (63, .01, .84, 1.76, 13, 32, 4), (69, -.01, .76, 2.12, 9, 38, 7), (74, -.03, .68, 2.42, 4, 46, 10), (78, -.04, .665, 2.60, 1, 49, 11), (83, -.05, .66, 2.71, -1, 45, 10), (92, -.05, .68, 2.75, -2, 37, 8),
 (102, -.05, .70, 2.76, -2, 32, 6), (113, -.05, .78, 2.79, 0, 20, 4), (124, -.03, .91, 2.85, 0, 8, 1), (133, 0, .94, 2.88, 0, 4, 0), (140, 0, .94, 2.88, 0, 3, 0)]
ARM = [(26, 40), (33, 50), (38, 34), (44, 0), (50, -38), (56, -66), (62, -78), (66, -70), (70, -46), (74, -18), (78, 10), (81, 46), (84, 80), (88, 112)]
OUT = [(26, .06), (40, .10), (50, .10), (62, .11), (74, .06), (78, .03), (84, -.01), (88, -.05)]      # how far the hand is to the right of the shoulder
def _track(k):
    from scipy.interpolate import PchipInterpolator
    k = np.asarray(k, float); return PchipInterpolator(k[:, 0], k[:, 1:] if k.shape[1] > 2 else k[:, 1])
def _shoulder(f, side=1):
    r, u, fw, yaw, pitch, lean = _track(HIPS)(f); y, p, s = np.radians([yaw, pitch, lean]); up = np.array([np.sin(s) * np.cos(p), np.cos(p) * np.cos(s), np.sin(p)]); right = np.array([np.cos(s), -np.sin(s), 0.])
    v = .41 * up + side * .18 * right; c, n = np.cos(y), np.sin(y); return np.array([r, u + .045, fw]) + [v[0] * c + v[2] * n, v[1], -v[0] * n + v[2] * c]
def _right():
    a, o, w = _track(ARM), _track(OUT), [(0, .13, 1.07, .27), (12, .13, 1.075, .27), (18, .14, 1.07, .30)]
    for f in range(26, 89, 2):
        t = np.radians(float(a(f))); L = .53 - .05 * max(0., (float(a(f)) - 60) / 60.); s = _shoulder(f); w.append((f, *np.round(s + [float(o(f)), -L * np.cos(t), L * np.sin(t)], 3)))
    h = lambda f: _track(HIPS)(f)[2]
    return w + [(94, .06, 1.36, h(94) + .52), (102, .06, 1.34, h(102) + .48), (112, .14, 1.20, h(112) + .40), (122, .24, .98, h(122) + .20), (132, .27, .86, h(132) + .06), (140, .27, .85, h(140) + .03)]
def _left():
    h = lambda f: _track(HIPS)(f)[2]
    return [(0, -.05, 1.02, .30), (18, -.04, 1.02, .33), (28, .0, .93, h(28) + .45), (36, -.16, .90, h(36) + .40), (46, -.44, .96, h(46) + .16), (56, -.60, 1.02, h(56) + .10), (66, -.64, 1.00, h(66) + .10),
            (78, -.66, .92, h(78) + .10), (88, -.64, .90, h(88) + .04), (102, -.58, .84, h(102) + .06), (114, -.40, .84, h(114) + .08), (126, -.27, .86, h(126) + .05), (140, -.26, .85, h(140) + .03)]
ACTS = {'throw': dict(n=N, back=.85, grip=.95, legs='LR', hips=HIPS, RH=_right(), LH=_left(),
  text='A bowler holding a ball takes four smooth steps forward, swings the straight right arm far back and then low forward, slides on the left foot into a deep lunge with the right leg crossing behind, and holds the right hand up in front after the release.',
  R=[(0, 20, .10, .075, -.02, 6), (27, 27, .10, .13, .24), (34, 47, .10, .075, .50, 4), (54, 54, .12, .16, 1.22), (60, 65, .11, .075, 1.86, 4), (69, 69, .02, .14, 1.94), (74, 74, -.12, .15, 2.02), (79, 79, -.20, .145, 2.08),
     (84, 84, -.23, .14, 2.12), (88, 88, -.235, .14, 2.13), (92, 92, -.235, .14, 2.13), (96, 96, -.235, .14, 2.13), (100, 100, -.23, .14, 2.13), (104, 104, -.21, .145, 2.15), (112, 112, -.10, .18, 2.40), (118, 118, .08, .13, 2.74), (124, 140, .12, .075, 2.88, 6)],
  L=[(0, 33, -.09, .075, 0, -4), (41, 41, -.08, .13, .56), (47, 59, -.05, .075, 1.16, -2), (64, 64, -.05, .12, 1.98), (69, 69, -.05, .077, 2.62, -2), (72, 72, -.05, .075, 2.76, -2), (75, 75, -.05, .075, 2.85, -2), (79, 140, -.05, .075, 2.90, -2)])}
# off the ball return beside the mark: he stands facing it, bends, both hands round the ball, up with it before the belly. The ball on the rack: .47 high, .52 ahead (its middle; engine/party_bowler.h kReturnY, kTakeReach)
TAKE = dict(n=78, back=.85, grip=.97,
  text='A person bends down a little, picks up a heavy bowling ball from a low rack with both hands, lifts it to the belly and stands up straight holding it.',
  hips=[(0, 0, .94, 0, 0, 3, 0), (12, 0, .90, -.03, 0, 20, 0), (24, 0, .775, -.09, 0, 46, 0), (30, 0, .75, -.10, 0, 50, 0), (40, 0, .80, -.075, 0, 40, 0), (54, 0, .91, -.02, 0, 14, 0), (66, 0, .94, 0, 0, 4, 0), (77, 0, .94, 0, 0, 4, 0)],
  R=[(0, 77, .11, .075, 0, 8)], L=[(0, 77, -.11, .075, .02, -8)],
  RH=[(0, .27, .85, .03), (10, .26, .78, .18), (22, .155, .53, .42), (32, .135, .50, .44), (44, .13, .74, .39), (58, .13, 1.04, .29), (66, .13, 1.07, .27), (77, .13, 1.07, .27)],
  LH=[(0, -.26, .85, .03), (10, -.25, .78, .18), (22, -.150, .52, .42), (32, -.13, .49, .44), (44, -.10, .70, .40), (58, -.06, .99, .31), (66, -.05, 1.02, .30), (77, -.05, 1.02, .30)])
ACTS['take'] = TAKE
if __name__ == '__main__':
    for f in (0, 18, 26, 34, 44, 54, 62, 70, 74, 78, 82, 88): print(f, np.round(_shoulder(f), 2), [np.round(q[1:], 2) for q in _right() if q[0] == f])

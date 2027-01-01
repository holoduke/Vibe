"""Over a low barrier without a run-up, for kimodo_act.py: a guard rail (top .71 m, 9 cm thick), a low wall, a fence up to his waist. The barrier's middle lies A metres
ahead of where the take begins; the game plays the take so that its barrier is on the real one (src/game/vault.h `ClimbTake`, the numbers measured from the cooked clips in
src/game/climb.cpp).
Both hands on it, off the ground on the arms, the two legs together past it on his right, down on both feet: from a stand, from a walk, in a hurry, and over a fence."""


def hop(n, t, v_out, text, top=.74, A=.50):
    """both hands on it and over in one hop: the knees bend, off the ground on the arms, the two legs together drawn up and past it on his right, the left hand on it until he is down
    t: the frames of: the hands on it, the deepest of the bend, off the ground, over it, the right foot down, the left foot down"""
    hand, dip, off, mid, down1, down2 = t
    q = (mid - off) / 4.; go = v_out / 30.
    hips = [(0, 0, .94, 0, 0, 3, 0), (hand, 0, .90, .06, 0, 18, 0), (dip, .01, .77, .07, 0, 28, 0), (off, .03, 1.00, .15, 2, 30, -5), (off + 2 * q, .06, top + .45, .30, 8, 33, -15),
            (mid, .07, top + .52, A - .02, 12, 31, -20), (mid + 2 * q, .05, top + .42, A + .16, 9, 24, -13), (down1 - 2, .02, .98, A + .28, 5, 14, -5),
            (down2, 0, .83, A + .37 + .05 * v_out, 1, 18, -1), (down2 + 3, 0, .80, A + .42 + .12 * v_out, 0, 18, 0), (down2 + 10, 0, .90, A + .50 + go * 9, 0, 8, 0), (n - 1, 0, .94, A + .55 + go * (n - 1 - down2), 0, 3, 0)]
    R = [(0, off - 1, .11, .075, .02, 6), (off + 2 * q, off + 2 * q, .36, top - .16, .06), (mid - q, mid - q, .52, top + .25, A - .20), (mid, mid, .57, top + .30, A + .03), (mid + 2 * q, mid + 2 * q, .46, top + .12, A + .28),
         (down1, n - 1 if v_out < .5 else down1 + 9, .13, .075, A + .46, 6)]
    L = [(0, off - 1, -.10, .075, .04, -6), (off + 2 * q, off + 2 * q, .14, top - .18, .02), (mid - q, mid - q, .30, top + .21, A - .22), (mid, mid, .35, top + .28, A + .01), (mid + 2 * q, mid + 2 * q, .24, top + .12, A + .26),
         (down2, n - 1 if v_out < .5 else down2 + 10, -.10, .075, A + .38 + .30 * v_out, -4)]
    R = [(round(a), round(b), *p) for a, b, *p in R]; L = [(round(a), round(b), *p) for a, b, *p in L]
    if v_out >= .5: R.append((down1 + 20, n - 1, .11, .075, A + .46 + .62 * v_out + .25, 4))
    LH = [(0, 1, -.25, .82, .04), (hand, round(mid + 2.6 * q), -.27, top + .07, A), (down2 + 2, down2 + 2, -.32, .98, A + .24 + .1 * v_out), (n - 4, n - 1, -.25, .82, A + .57 + go * (n - 1 - down2))]
    RH = [(0, 1, .25, .82, .04), (hand, round(off + 1.6 * q), .25, top + .07, A), (mid, mid, .42, top + .55, A - .02), (down1, down1, .38, 1.02, A + .36), (n - 4, n - 1, .25, .82, A + .57 + go * (n - 1 - down2))]
    return dict(text=text, n=n, hips=hips, L=L, R=R, LH=LH, RH=RH, legs='LR', back='.8')


HOP = 'A person puts both hands on top of a low guard rail, bends the knees and hops over it sideways with both legs together, lands on both feet on the other side'
ACTS = {
    'hop_stand': hop(60, (9, 14, 18, 26, 34, 35), .1, HOP + ' and stands there.'),
    'hop_walk': hop(56, (6, 10, 13, 20, 27, 30), 1.1, HOP + ' and walks on.'),
    'hop_hurry': hop(46, (4, 7, 10, 16, 22, 25), 2.0, HOP + ' and runs on.'),
    'hop_fence': hop(62, (9, 14, 18, 27, 36, 37), .4, HOP.replace('low guard rail', 'waist high fence') + ' and walks on.', 1.05),
}

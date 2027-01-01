# THE WHOLE TAKE'S CAMERA IN ONE LINE (2027-01-01, the owner: "really make sure all camera movements are fluent"). Every scene's move and every flight is made by itself and laid against the
# next; each is smooth, but the small things add up: a camera tied to a car takes over its every shake, a move's keys give a turn a little back, two that meet change pace at the join. So when all
# is planned, the film's camera is taken as it will be seen, picture by picture, and drawn once more as the curve that changes least abruptly of all (the least third difference) and stays within
# a hand's breadth of the plan: what it may leave it by goes by how near things are (`room`) and how fast it goes. What that moves is added to every run's path by the film's clock, so
# the pictures two runs share move alike.
#   one_take.py plan does it (EVEN=0: not); fluent.py measures it.
import math, os
import numpy as np
from scipy.linalg import solveh_banded
from scipy.ndimage import gaussian_filter1d, minimum_filter1d, maximum_filter1d
FPS = 60

def calm(y, w):
    n = len(y); D = np.zeros((4, n)); c = (-1.0, 3.0, -3.0, 1.0)
    for k in range(4):
        for j in range(4 - k): D[3 - k, k + j:n - 3 + k + j] += c[j] * c[j + k]
    D[3] += w; return solveh_banded(D, w * y)

def within(y, lim, slow):
    """The calmest curve that is nowhere more than `lim` from y (`slow`: pictures; what is quicker than that it irons out where it may)."""
    y0 = y.mean(); base = (2 * math.pi / slow) ** 6; w = np.full(len(y), base); out = None
    for _ in range(40):
        x = calm(y - y0, w) + y0; over = np.abs(x - y) / lim
        if over.max() < 1.02: return x
        w = np.clip(w * np.maximum(over, 1e-9) ** 1.6, base, 1e4); w = np.maximum(w, base); out = x
    return y + np.clip(out - y, -lim, lim) if out is not None else y

def timeline(paths, seq, N):
    """The film's camera: eye, yaw, pitch, roll, fov, whose picture it is, and how far off the one it films is (`paths`: name -> rows picture, eye, aim, fov, roll, hold, him)."""
    E = np.full((N, 3), np.nan); Y = np.full(N, np.nan); P, R, F = Y.copy(), Y.copy(), Y.copy(); near = np.full(N, np.inf); who = [''] * N
    for q in seq:
        r = paths[q['clip']]; first = int(r[0, 0]); parts = q['parts'] if isinstance(q['parts'], list) else [q['parts']] * q['frames']
        if 'jump' in q: a, b = q['jump']; r = np.delete(r, np.s_[a:b], 0)
        at = np.r_[0, np.cumsum(parts)]; k0 = 0 if q['clip'].startswith('fly_') else q.get('first', first) - first
        for i in range(q['frames']):
            a, b, n = at[i] + k0, at[i + 1] + k0, q['start'] + i
            if a < 0 or b > len(r) or n >= N or n < 0: continue
            v = r[a:b].mean(0); d = v[4:7] - v[1:4]; d /= np.linalg.norm(d); E[n] = v[1:4]; Y[n] = math.atan2(d[0], -d[2]); P[n] = math.degrees(math.asin(d[1])); F[n], R[n] = v[7], v[8]; who[n] = q['clip']
            if len(v) > 12 and v[9] > .3: near[n] = np.linalg.norm(v[10:13] - v[1:4])
    ok = ~np.isnan(Y); ix = np.arange(N); Y[ok] = np.degrees(np.unwrap(Y[ok]))
    for v in (Y, P, R, F, *E.T): v[:] = np.interp(ix, ix[ok], v[ok])
    return E, Y, P, R, F, who, near

def over_land(E, ground):
    N = len(E); k = np.arange(0, N, 6); return np.maximum(gaussian_filter1d(np.interp(np.arange(N), k, E[k, 1] - ground(E[k][:, [0, 2]])), 8), 1.0)

def even(paths, seq, N, ground, tight, open_):
    """What to add to the film's camera at every picture: eye (3), yaw, pitch, roll (degrees), fov. `tight`: {clip: metres} where it goes close past things; `open_`:
    {clip: metres}, or {clip: [(from picture of its run, to, metres) ..]}, where nothing stands near and it may cut its corners."""
    E, Y, P, R, F, who, near = timeline(paths, seq, N); H = over_land(E, ground); V = np.gradient(gaussian_filter1d(E, 2, axis=0), axis=0) * FPS; v = np.linalg.norm(V, axis=1)
    room = np.minimum(np.minimum(.06 * H, .06 * v + .03), .05 * near); room = np.minimum(room, [tight.get(w, tight.get(w[4:], 1e9) if w.startswith('fly_') else 1e9) for w in who])
    flat = room.copy()      # (to the sides; up and down never more than a share of how high it is)
    for q in seq:
        o = open_.get(q['clip'])
        if o is None: continue
        for a, b, m in ([(-1e9, 1e9, o)] if np.ndim(o) == 0 else o):
            n = np.array([n for n in range(max(q['start'], 0), min(q['start'] + q['frames'], N)) if who[n] == q['clip'] and a <= q.get('first', 0) + n - q['start'] < b], int); flat[n] = np.maximum(flat[n], np.minimum(m, .12 * near[n]))
    room = np.minimum(np.maximum(room, .3 * flat), np.maximum(.15 * H, .03))
    jump = np.linalg.norm(np.gradient(V, axis=0) * FPS, axis=1) > 2500 + 25 * v      # (where it is meant to be elsewhere at once: a roof it goes through)
    lock = maximum_filter1d(jump.astype(float), 25) > 0; room, flat = (np.where(lock, .01, np.clip(r_, .03, 60)) for r_ in (room, flat)); room, flat = (np.minimum(r_, gaussian_filter1d(minimum_filter1d(r_, 31), 10)) for r_ in (room, flat))
    X = np.stack([within(E[:, k], (room if k == 1 else flat / 1.4), 150) for k in range(3)], -1)
    turn = np.hypot(np.gradient(gaussian_filter1d(Y, 3)) * np.cos(np.radians(P)), np.gradient(gaussian_filter1d(P, 3))) * FPS; wide = F / 70
    look = np.clip(2.2 + .10 * turn, 0, 9) * wide; look = gaussian_filter1d(look, 12); steep = np.clip(np.cos(np.radians(P)), .2, 1)
    y, p = within(Y, look / steep, 170), within(P, look, 170); r = within(R, np.full(N, 2.5) + .12 * np.abs(np.gradient(gaussian_filter1d(R, 3)) * FPS), 170); f = within(F, np.full(N, 2.0), 150)
    return np.column_stack([X - E, y - Y, p - P, r - R, f - F])

def add(d, eye, aim, roll, fov, at):
    """That, laid on a run's pictures at the film's times `at`."""
    u = lambda k: np.interp(at, np.arange(len(d)), d[:, k]); v = aim - eye; L = np.linalg.norm(v, axis=1); yaw = np.arctan2(v[:, 0], -v[:, 2]) + np.radians(u(3)); pit = np.clip(np.arcsin(v[:, 1] / L) + np.radians(u(4)), -1.55, 1.55)
    e = eye + np.stack([u(0), u(1), u(2)], -1); return e, e + np.stack([np.sin(yaw) * np.cos(pit), np.sin(pit), -np.cos(yaw) * np.cos(pit)], -1) * L[:, None], roll + u(5), fov + u(6)

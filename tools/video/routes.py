# The film's drives on the long road, laid on it as it lies now (assets/sectors/city-old-mill; run it again when `vibe_sectors link` made the road anew):
#   python tools/video/routes.py        -> tunnel.route (what the race car drives: x y z and how fast), tunnel.road (the camera's own way there: x y z and how fast its bends can be
#                                          taken, from 400 m before the near mouth), tunnel.push (what the film adds to that)
# Then `one_take.py scout` and its test drives s_tunThrough (one_take_cut.py: the scenes; `plan` names the pictures he is in, lifts, is slowest, is out).
import glob, math, os, subprocess
import numpy as np
from scipy.ndimage import gaussian_filter1d, maximum_filter1d
D = 'assets/sectors/city-old-mill'; LANE, STEP = 1.55, 2.5      # (m to the right of its middle; m from point to point)
LIFT = 300.0      # (m into the tunnel he lifts and goes down through the gears)
def road():
    """Its middle, piece after piece: (piece, x, y, z), and the tunnel's two mouths (metres along it)."""
    out = []; bores = []
    for n in sorted(int(os.path.basename(d)) for d in glob.glob(D + '/*') if os.path.basename(d).isdigit()):
        at = next([float(v) for v in l.split()[1:4]] for f in glob.glob(f'{D}/{n}/*.places') for l in open(f) if l.split()[:1] == ['at']); cur = None
        for l in open(f'{D}/{n}/roads.ways'):
            w = l.split()
            if w[:1] == ['road']: cur = w[1]
            if w[:1] == ['bore'] and cur == 'road': bores.append((n, float(w[1]), float(w[2])))
            if w[:1] == ['p'] and cur == 'road': out.append((n, float(w[1]) + at[0], float(w[2]) + at[1], float(w[3]) + at[2]))
    R = np.array(out); s = np.r_[0, np.cumsum(np.hypot(*np.diff(R[:, [1, 3]], axis=0).T))]; first = {n: s[np.argmax(R[:, 0] == n)] for n, _, _ in bores}
    return R, s, min(first[n] + a for n, a, b in bores), max(first[n] + b for n, a, b in bores)
def lay(R, s, a, b, side=LANE):
    """From a to b metres along it, in the lane: points, and how sharp it bends there."""
    g = np.arange(a, b, STEP); G = np.arange(a - 60, b + 60, STEP); P = np.stack([np.interp(G, s, R[:, k]) for k in (1, 2, 3)], 1); P = gaussian_filter1d(P, 1.5, axis=0); T = np.gradient(P, axis=0)[:, [0, 2]]; T /= np.linalg.norm(T, axis=1)[:, None]
    h = np.unwrap(np.arctan2(T[:, 0], -T[:, 1])); k = np.abs(np.gradient(gaussian_filter1d(h, 1.5))) / STEP; P[:, [0, 2]] += np.stack([-T[:, 1], T[:, 0]], 1) * side
    return g, np.stack([np.interp(g, G, P[:, i]) for i in range(3)], 1), np.interp(g, G, k)
def braked(v, pull=6.5):
    for j in range(len(v) - 2, -1, -1): v[j] = min(v[j], math.sqrt(v[j + 1] ** 2 + 2 * pull * STEP))
    return v
def ground(P):
    """How high the land (or the road on it) is at those points: build/vibe_roadbake."""
    f = 'build/trshot/video/course.pts'; os.makedirs(os.path.dirname(f), exist_ok=True); open(f, 'w', newline='\n').write('\n'.join('%.2f %.2f' % (x, z) for x, z in P) + '\n')
    r = subprocess.run([os.path.abspath(os.environ.get('BUILD', 'build_snowedge') + '/vibe_roadbake.exe'), '--baked', '--rivers', '--at', f], capture_output=True, text=True)
    v = [[float(x) for x in l.split()[:5]] for l in r.stdout.splitlines() if len(l.split()) >= 5 and l.lstrip()[0] in '-0123456789']; assert len(v) == len(P), (len(v), len(P)); return np.array(v)[:, 3:5].max(1)
def course(P, out, sig=28.0, turn=1.2):
    """The camera's way: the road's line, its bends rounded beyond the far mouth (`out`: metres along it), over the highest land 9 m to either side; and how fast its bends can be taken."""
    d = np.r_[0, np.cumsum(np.hypot(*np.diff(P[:, [0, 2]], axis=0).T))]; s = np.arange(0, d[-1], 2.0); p = np.stack([np.interp(s, d, P[:, i]) for i in range(3)], 1)
    w = np.clip((s - out - 20) / 160, 0, 1); w = w * w * (3 - 2 * w); q = np.stack([gaussian_filter1d(p[:, i], 3) * (1 - w) + gaussian_filter1d(p[:, i], sig) * w for i in range(3)], 1)
    k = np.where(s > out + 4)[0][::3]; t = np.gradient(q[:, [0, 2]], axis=0); t /= np.linalg.norm(t, axis=1)[:, None]; n = np.stack([-t[:, 1], t[:, 0]], 1); near_ = s[k] < out + 70; off = np.hypot(q[:, 0] - p[:, 0], q[:, 2] - p[:, 2])
    G = np.max([np.where(near_ & (abs(o) > 3), -1e9, ground(q[k][:, [0, 2]] + n[k] * o)) for o in (-9, -3, 0, 3, 9)], axis=0)
    h = np.where(s > out + 4, np.interp(s, s[k], G), p[:, 1]); m = np.where(s > out + 4, maximum_filter1d(h, 14) + np.clip(off - 4, 0, 14), p[:, 1]); y = gaussian_filter1d(m, 14); w = np.clip((s - out) / 40, 0, 1)
    y = q[:, 1] * (1 - w) + np.maximum(y, h) * w; y = np.where(s > out + 30, gaussian_filter1d(y, 10), y); w = np.clip((s - out - 25) / 60, 0, 1); w = w * w * (3 - 2 * w); y = np.where(s > out + 4, (p[:, 1] + .3) * (1 - w) + y * w, y); b = s > out
    at = lambda m: np.stack([np.interp(m, s, q[:, 0]), np.interp(m, s, q[:, 2])], 1); l = at(s + 90) - at(s); h_ = np.unwrap(np.arctan2(l[:, 0], -l[:, 1])); k_ = np.abs(np.gradient(gaussian_filter1d(h_, 8), s))      # (what lies 90 m ahead turns at most `turn` rad/s)
    v = np.minimum(260, turn / np.maximum(k_, 1e-5)); v = gaussian_filter1d(np.minimum.reduce([np.roll(v, j) for j in range(-15, 16, 3)]), 12)
    print('  the camera is off the road by %.1f m at most, %.1f m over the land at least; %.1f s for the first km beyond' % (off[b].max(), (y - h)[b].min(), (2.0 / v[b][:500]).sum())); return np.c_[q[:, 0], y, q[:, 2]], v, s
def write(name, P, v, f='%.1f'): open('tools/video/' + name, 'w', newline='\n').write(''.join(('%.2f %.2f %.2f ' + f + '\n') % (*p, w) for p, w in zip(P, v)))
if __name__ == '__main__':
    R, s, into, out = road(); print('the road %.0f m; the tunnel from %.0f to %.0f: its mouths at x %.0f and %.0f' % (s[-1], into, out, np.interp(into, s, R[:, 1]), np.interp(out, s, R[:, 1])))
    g, P, k = lay(R, s, into - 135, out + 700); d = g - into; v = np.minimum(np.sqrt(np.where(d < 0, 9.0, 13.0) / np.maximum(k, 1e-5)), 95.0)      # (.9 g in the bends before it, 1.3 beyond: a race car)
    v = np.where((d > -200) & (d < LIFT), np.minimum(v, 58), v); v = np.where((d >= LIFT) & (d < LIFT + 5), 36.0, v); v = braked(v, 13.0); write('tunnel.route', P, v); print('tunnel.route', len(P), 'at its far mouth %.0f m/s' % v[np.argmin(abs(g - out))])      # (the lift, the brakes, two gears down)
    p = lambda a: '%.1f %.1f' % (np.interp(a, d, P[:, 0]), np.interp(a, d, P[:, 2])); L = out - into      # (what the film adds to his engine and brakes, VIBE_FILM_PUSH: a hard kick out of the lift, down again before the light)
    open('tools/video/tunnel.push', 'w', newline='\n').write(f'{p(LIFT - 50)} {p(LIFT + 4)} -7 128\n{p(LIFT + 5)} {p(LIFT + 330)} 16 318\n{p(L - 520)} {p(L - 300)} 17 318\n{p(L - 175)} {p(L + 30)} -8 186\n')
    g, P, k = lay(R, s, into - 400, out + 2700, 0.0); P, v, c = course(P, out - (into - 400)); P, v = P[c < out - into + 2700], v[c < out - into + 2700]; write('tunnel.road', P, v, '%.0f'); print('tunnel.road', len(P))

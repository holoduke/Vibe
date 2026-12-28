"""Real players' ground strokes for the tennis players (kimodo_tennis.py REAL): out of recordings of joints in the common 22-joint body
order (a player's joints per picture, got from video) each stroke is brought into the design's own frame and onto the generator's skeleton.
    <kimodo>/.venv/Scripts/python.exe -I tools/anim/tennis_real.py <folder with *_body.npz> <a take of kimodo_tennis.py> <out.npz>
Written, per stroke, 30 a second, FIRST..LAST frames from the contact, in the generator's axes (x the body's left, y up, z to the net) with
the hips over the origin at the contact: the places of the joints in NAMES. The way he hits is the way of the wrist through the ball."""
import os, sys
import numpy as np
FIRST, LAST = -30, 26
NAMES = ['Hips', 'Neck1', 'Head', 'LeftArm', 'LeftForeArm', 'LeftHand', 'RightArm', 'RightForeArm', 'RightHand',
         'LeftLeg', 'LeftShin', 'LeftFoot', 'LeftToeBase', 'RightLeg', 'RightShin', 'RightFoot', 'RightToeBase']
# name: recording, scene, the picture in which the wrist is fastest
FOREHANDS = dict(fh_low=('5', 'scene_1|body_0', 117), fh_low2=('91', 'scene_8|body_0', 45), fh_run=('47', 'scene_34|body_0', 395), fh_open=('90', 'scene_23|body_0', 279),
                 fh_deep=('5', 'scene_1|body_0', 469), fh_flat=('37', 'scene_58|body_0', 63), fh_calm=('20', 'scene_25|body_0', 441), fh_step=('91', 'scene_5|body_0', 134),
                 fh_high=('90', 'scene_25|body_0', 358), fh_full=('5', 'scene_1|body_0', 52))
unit = lambda v: v / np.linalg.norm(v, axis=-1, keepdims=True)
def frame(x, y):
    """rotations whose x is x and whose y is as near to y as it gets, over time"""
    x = unit(x); z = unit(np.cross(x, y)); return np.stack([x, np.cross(z, x), z], -1)

def main(folder, take, out):
    from scipy.interpolate import CubicSpline
    from scipy.ndimage import gaussian_filter1d
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    z = np.load(take); P, R = z['p'].astype(float), z['r'].astype(float); sys.argv = ['x', '--kimodo', '.', '--ready', '.']
    import tennis_join as J
    off = J.Clip(P, R).off; I = J.I; rest = np.zeros((77, 3))
    for j, q in enumerate(J.PAR):
        if q >= 0: rest[j] = rest[q] + off[j]
    long = lambda a, b: np.linalg.norm(rest[I[a]] - rest[I[b]]); res = {}
    for name, (vid, who, peak) in FOREHANDS.items():
        rec = np.load(os.path.join(folder, vid + '_body.npz'), allow_pickle=False); q = rec[who + '|joints'][:, :22].astype(float); fps = float(np.ravel(rec[who + '|fps'])[0])
        lo, hi = max(0, peak - int(1.4 * fps)), min(len(q), peak + int(1.3 * fps)); q = gaussian_filter1d(q[lo:hi], .014 * fps, axis=0, mode='nearest'); peak -= lo
        cs = CubicSpline((np.arange(len(q)) - peak) / fps, q); hit = .03                     # (the ball a moment after the wrist's fastest)
        t = np.arange(FIRST, LAST + 1) / 30 + hit; t = np.clip(t, -peak / fps, (len(q) - 1 - peak) / fps); s = cs(t)
        go = (cs(hit + .02)[21] - cs(hit - .045)[21]) * [1, 0, 1]; go = unit(go); left = np.cross([0, 1.0, 0], go)
        s = np.stack([s @ left, s[..., 1], s @ go], -1)
        leg = lambda a, b, c: np.median(np.linalg.norm(s[:, a] - s[:, b], axis=1) + np.linalg.norm(s[:, b] - s[:, c], axis=1))
        k = (long('LeftLeg', 'LeftShin') + long('LeftShin', 'LeftFoot')) / ((leg(1, 4, 7) + leg(2, 5, 8)) / 2)      # (our legs to his)
        ground = np.percentile(np.minimum(s[-FIRST - 12:-FIRST + 8, 7, 1], s[-FIRST - 12:-FIRST + 8, 8, 1]), 10)
        s = s - s[-FIRST, 0] * [1, 0, 1]; s[..., 1] -= ground; s *= k; s[..., 1] += .078
        H = frame(s[:, 1] - s[:, 2], (s[:, 3] + s[:, 6]) / 2 - s[:, 0]); o = {}
        mid = (rest[I['LeftLeg']] + rest[I['RightLeg']]) / 2 - rest[0]; o['Hips'] = (s[:, 1] + s[:, 2]) / 2 - H @ mid
        body = np.linalg.norm(s[:, 12] - s[:, 0], axis=1, keepdims=True); o['Neck1'] = o['Hips'] + unit(s[:, 12] - s[:, 0]) * long('Neck1', 'Hips') * np.clip(body / np.percentile(body, 90), .9, 1.0)
        o['Head'] = o['Neck1'] + unit(s[:, 15] - s[:, 12]) * long('Head', 'Neck1')
        for side, (sh, el, wr, hp, kn, an, to) in (('Left', (16, 18, 20, 1, 4, 7, 10)), ('Right', (17, 19, 21, 2, 5, 8, 11))):
            wide = np.median(np.linalg.norm(s[:, sh] - s[:, 12], axis=1)); go_ = lambda a, b, x, y: o[x] + unit(s[:, b] - s[:, a]) * long(x, y)
            o[side + 'Arm'] = o['Neck1'] + (s[:, sh] - s[:, 12]) * long(side + 'Arm', 'Neck1') / wide
            o[side + 'ForeArm'] = go_(sh, el, side + 'Arm', side + 'ForeArm'); o[side + 'Hand'] = go_(el, wr, side + 'ForeArm', side + 'Hand')
            o[side + 'Leg'] = o['Hips'] + H @ (rest[I[side + 'Leg']] - rest[0])
            o[side + 'Shin'] = go_(hp, kn, side + 'Leg', side + 'Shin'); o[side + 'Foot'] = go_(kn, an, side + 'Shin', side + 'Foot'); o[side + 'ToeBase'] = go_(an, to, side + 'Foot', side + 'ToeBase')
        a = np.stack([o[n] for n in NAMES], 1); a -= a[-FIRST, 0] * [1, 0, 1]; res[name] = a.astype(np.float32)
        c = a[-FIRST]; f = unit(a[:, 8] - a[:, 7]); w = np.linalg.norm(np.diff(a[:, 8] - a[:, 0], axis=0), axis=1) * 30
        print(f'{name:8s} wrist at the ball: right {-c[8][0]:.2f} up {c[8][1]:.2f} to the net {c[8][2]:.2f}   {w.max():.1f} m/s   legs x{k:.2f}   start of the recording {-peak / fps:.2f} s')
        print('      forearm (right, up, forward) ' + '  '.join('%d:(%.1f %.1f %.1f)' % (d, -f[d - FIRST][0], f[d - FIRST][1], f[d - FIRST][2]) for d in (-20, -14, -9, -6, -4, -2, 0, 2, 4, 7, 11)))
    np.savez_compressed(out, first=FIRST, names=np.array(NAMES), **res)
if __name__ == '__main__': main(*sys.argv[1:4])

# THE RACE DRIVER'S HELMET: a full-face helmet for whoever sits in an open race car (player_body.cpp "A RACE DRIVER'S HELMET").
#   python tools/character/make_race_helmet.py        -> assets/character/people_race_helmet.qchar, _lod1.qchar      (numpy alone)
# One shell round the origin, which is the HEAD JOINT: x to the side, y up, the face to -z, metres. Every vertex hangs on palette row
# HELMET_ROW, which the game writes itself from the head's row (so it fits every build). Its paint is not in the file: people.glsl
# region 13 draws visor, bands and trim from the place on the shell, in the car's colours.
import struct
import numpy as np

HELMET_ROW, REGION = 95, 13      # (engine/vk_engine/state/people.h kHelmetRow; the rows 93 .. 95 are nobody's: engine/sway.h)
# (measured on all 55 heads: the eyes 3 - 8 cm over the joint, the chin 3 - 9 under it, the crown 14 - 20 over it. The visor's middle is
#  at the eyes, the chin bar under the chin: with the shell 3 cm higher, as it was first, chins and necks looked out from under it)
MID = np.array([0.0, 0.056, -0.022]); HALF = np.array([0.127, 0.154, 0.156])
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))

def shell(az, el):
    """The point in direction az (0 the face, + to +x) and el (-1 the bottom rim .. 1 the crown)."""
    front = np.clip(np.cos(az), 0, 1); up = np.clip(el, 0, 1); low = np.clip(-el, 0, 1)
    r = np.cos(up * np.pi / 2) ** 0.93 * (1 - 0.27 * low ** 2.3)            # (over the middle a dome; below it the shell draws in to the neck)
    s, c = np.sin(az), -np.cos(az); k = (np.abs(s) ** 2.2 + np.abs(c) ** 2.2) ** (-1 / 2.2)
    q = np.stack([s * k * r * HALF[0], np.sin(up * np.pi / 2) ** 0.96 * HALF[1] - low * 0.146, c * k * r * HALF[2]], -1)
    low = smooth(0.15, 0.9, low)
    q[..., 2] -= 0.024 * low * front ** 3                                   # the chin bar stands out,
    q[..., 1] += 0.012 * low * front ** 2                                   # and is cut higher under the chin
    back = np.clip(-np.cos(az), 0, 1)
    q[..., 2] += 0.012 * back ** 2 * np.exp(-((el - 0.30) / 0.16) ** 2)     # a small spoiler at the back
    # the visor lies in the shell, its edge a step of 2.5 mm
    y = q[..., 1]; a = np.abs(az)
    v = smooth(1.36, 1.28, a) * smooth(-0.042, -0.034, y + 0.012 * (a / 1.3) ** 2) * smooth(0.046, 0.038, y - 0.006 * (a / 1.3) ** 2)
    q *= (1 - 0.017 * v)[..., None]
    return q + MID

def build(na, ne):
    # (denser at the visor's edges, where the step is)
    e = np.linspace(-1, 1, ne); a = np.linspace(-np.pi, np.pi, na + 1)
    A, E = np.meshgrid(a, e); P = shell(A, E); h = 1e-3
    N = np.cross(shell(A + h, np.clip(E, -1, .985)) - shell(A - h, np.clip(E, -1, .985)), shell(A, np.clip(E + h, -1, .99)) - shell(A, np.clip(E - h, -1, .985)))
    N /= np.linalg.norm(N, axis=-1, keepdims=True); out = (N * (P - MID)).sum(-1, keepdims=True); N = np.where(out < 0, -N, N); N[-1] = (0, 1, 0)
    v = [(P[j, i], N[j, i]) for j in range(ne) for i in range(na + 1)]; t = []; w = na + 1
    for j in range(ne - 1):
        for i in range(na):
            p, q, r, s = j * w + i, j * w + i + 1, (j + 1) * w + i, (j + 1) * w + i + 1
            t += [(p, q, s)] + [(p, s, r)]
    # the rim turns in under the edge: what is seen from below is its inside, dark
    b = len(v); c = P[0].mean(0)
    for k, (s, up) in enumerate(((1.0, 0.0), (0.90, -0.004), (0.80, 0.010))):
        for i in range(w): p = c + (P[0, i] - c) * [s, 1, s] + [0, up, 0]; v.append((p, np.array([0, -1.0, 0])))
    for k in range(2):
        for i in range(na): p = b + k * w + i; t += [(p + w, p + w + 1, p + 1), (p + w, p + 1, p)]
    v = [(np.asarray(p, float), np.asarray(n, float)) for p, n in v]; t = np.array(t)
    # every triangle faces the way its corners' normals do
    X = np.array([p for p, _ in v]); M = np.array([n for _, n in v]); f = np.cross(X[t[:, 1]] - X[t[:, 0]], X[t[:, 2]] - X[t[:, 0]]); area = np.linalg.norm(f, axis=1)
    flip = (f * M[t].sum(1)).sum(1) < 0; t[flip] = t[flip][:, ::-1]; t = t[area > 1e-9]
    return X, M, t, b

def write(name, na, ne):
    X, M, t, rim = build(na, ne); old = open('assets/character/people_helmet.qchar', 'rb').read(); nb = struct.unpack('<I', old[4:8])[0]
    with open(f'assets/character/{name}.qchar', 'wb') as f:
        f.write(b'QCH1' + struct.pack('<III', nb, len(X), t.size) + old[16:16 + 60 * nb])      # (the soldier's bone table, as every piece of a person has it)
        for i, (p, n) in enumerate(zip(X, M)):
            f.write(struct.pack('<8f4B4B', *p, *n, 4.0 * REGION + (0.75 if i >= rim else 0.25), 0.5, HELMET_ROW, 0, 0, 0, 255, 0, 0, 0))
        f.write(t.astype('<u4').tobytes())
    print(f'{name}: {len(X)} vertices, {len(t)} triangles, {np.ptp(X, 0).round(3)} m')

if __name__ == '__main__':
    write('people_race_helmet', 72, 41); write('people_race_helmet_lod1', 24, 15)

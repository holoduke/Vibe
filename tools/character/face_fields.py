"""THE FACE MIXER'S FILE (2027-01-01; docs/systems/characters.md "A face from many"): assets/people_mh/faces.mix

    python tools/character/face_fields.py [<cooked dir>] [--check]

Every head of the cast has the same picture layout (UV), so a place on one face is known on every other: this reads the cooked
heads (mh_<who>_head_lod0.qchar) and writes, per head, two small fields over the left half of a box round the face (a face is
taken as symmetric here; what is crooked in one stays his own):
  D  at a place of the MEAN face: how far this head's surface lies from it, head size and place taken out (fitted over the skull)
  G  at a place of THIS head: the way to the same place on the mean face
shaders/face_mix.glsl moves a head's vertices by  w (D_other - D_own)  at the mean place: any nose, jaw, brow or cheeks on any
head; lips, teeth, brows and beard cards go along, because they ask the same field. With both fields a place on one head is known on
another: a haircut is carried over from its owner's head to somebody else's the same way.

File: "FMX1", u32 heads, layers, nx ny nz, float box_lo[3], box_hi[3], range_d, range_g; per head char[24] name, u32 layer, u32 woman, float eye[3] (the
left eye's centre), float size, shift[3] (the fit: mean-face place = size x place + shift), u32 scalp[3] (the hair file's indices per
level that are hair of the head; what follows them is beard), u32 hair (1 has hair cards, 2 some of it hangs
on chain bones, or it is braids with a picture of their own: nobody else wears it, 4 has a beard);
then layers x (D, G) x nz ny nx x u32: the coefficients of a quadratic B-spline, x y z in 10 signed bits each (511 = the range in
metres). A spline and not the plain values: its slope has no steps at the texels, and the slope turns the skin's normal."""
import glob, os, struct, sys
import numpy as np
from scipy.ndimage import spline_filter
from scipy.spatial import cKDTree

argv = [a for a in sys.argv[1:] if not a.startswith("--")]
DIR = argv[0] if argv else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "people_mh")
NX, NY, NZ = 16, 46, 35                                   # texels; the first column lies on the midline
LO, HI = np.array([0.0, 1.580, -0.175]), np.array([0.100, 1.915, 0.127])
RD, RG = 0.024, 0.045                                     # metres at 511
GRID = 256                                                # UV samples a side
SMOOTH = 0.0042                                           # metres


def head(path):
    b = open(path, "rb").read()
    nb, nv, ni = struct.unpack("<III", b[4:16])
    o = 16 + nb * 60
    v = np.frombuffer(b, np.uint8, nv * 40, o).reshape(nv, 40)[:, :32].copy().view(np.float32).reshape(nv, 8)
    eye = v[(np.floor(v[:, 6] / 4) == 22) & (v[:, 0] > 0)][:, :3]
    return v, np.frombuffer(b, np.uint32, ni, o + nv * 40).reshape(-1, 3), (eye.min(0) + eye.max(0)) / 2


NOBODYS = {"magnus"}               # (a haircut nobody wears in the game, not its owner either: a fringe, a bun and long side locks over a full beard)


def hair(who):
    """Per level how many indices are the head's own hair (mh_beard.py put the beard's cards last), and what hair it is."""
    n, kind = [0, 0, 0], 0
    for l in range(3):
        p = os.path.join(DIR, f"mh_{who}_hair_lod{l}.qchar")
        if not os.path.exists(p):
            continue
        b = open(p, "rb").read()
        nb, nv, ni = struct.unpack("<III", b[4:16])
        o = 16 + nb * 60
        raw, idx = np.frombuffer(b, np.uint8, nv * 40, o).reshape(nv, 40), np.frombuffer(b, np.uint32, ni, o + nv * 40)
        n[l] = ni
        q = p.replace(".qchar", ".qfb")
        if os.path.exists(q):
            beard = idx.reshape(-1, 3).max(1) >= struct.unpack("<8I", open(q, "rb").read(32))[3]
            if beard.any():
                n[l] = int(np.argmax(beard)) * 3
                kind |= 4
                assert beard[n[l] // 3:].all(), p
        kind |= (1 if n[0] and who not in NOBODYS else 0) | (2 if (raw[:, 32:36][raw[:, 36:40] > 0] > 127).any() or (np.floor(raw[:, 24:28].copy().view(np.float32) / 4) == 25).any() else 0)
    return n, kind


def unfold(v, tri):
    """The head's skin (region 16) as places over a UV grid; nan where there is none."""
    keep = np.floor(v[:, 6] / 4) == 16
    uv, pos = np.stack([v[:, 6] - 64, v[:, 7]], 1) * GRID, v[:, :3]
    out = np.full((GRID, GRID, 3), np.nan, np.float32)
    for t in tri[keep[tri].all(1)]:
        a, b, c = uv[t]
        x0, y0 = np.maximum(np.floor(np.minimum(np.minimum(a, b), c)).astype(int), 0)
        x1, y1 = np.minimum(np.ceil(np.maximum(np.maximum(a, b), c)).astype(int), GRID)
        d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if x1 <= x0 or y1 <= y0 or abs(d) < 1e-9:
            continue
        X, Y = np.meshgrid(np.arange(x0, x1) + .5, np.arange(y0, y1) + .5)
        w1 = ((X - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (Y - a[1])) / d
        w2 = ((b[0] - a[0]) * (Y - a[1]) - (X - a[0]) * (b[1] - a[1])) / d
        s = (w1 >= -1e-4) & (w2 >= -1e-4) & (w1 + w2 <= 1.0001)
        out[Y[s].astype(int), X[s].astype(int)] = pos[t[0]] + w1[s, None] * (pos[t[1]] - pos[t[0]]) + w2[s, None] * (pos[t[2]] - pos[t[0]])
    return out


def field(at, d):
    """Samples (places, ways) on the box's texels: the mean of what is near, both halves of the face folded onto the left."""
    flip = np.array([-1.0, 1.0, 1.0])
    at, d = np.concatenate([at, at * flip]), np.concatenate([d, d * flip])
    g = np.stack(np.meshgrid(*(np.linspace(LO[i], HI[i], n) for i, n in ((2, NZ), (1, NY), (0, NX))), indexing="ij"), -1)[..., ::-1].reshape(-1, 3)
    dist, i = cKDTree(at).query(g, k=96)
    s = np.maximum(SMOOTH, 0.35 * dist[:, :1])            # (away from the skin: smoother)
    w = np.exp(-(dist ** 2 - dist[:, :1] ** 2) / (2 * s * s))
    f = (w[..., None] * d[i]).sum(1) / w.sum(1)[:, None]
    f = f.reshape(NZ, NY, NX, 3)
    f[:, :, 0, 0] = 0.0
    whole = np.concatenate([f[:, :, :0:-1] * flip, f], 2)      # (both halves: the midline is no edge)
    return np.stack([spline_filter(whole[..., c], order=2, mode="nearest") for c in range(3)], -1)[:, :, NX - 1:]


def look(f, p):
    """A field at places p (what shaders/face_mix.glsl and engine/face_mix.cpp work out)."""
    side = np.where(p[:, 0] < 0, -1.0, 1.0)
    n = np.array([NX, NY, NZ])
    t = np.clip((np.stack([np.abs(p[:, 0]), p[:, 1], p[:, 2]], 1) - LO) / (HI - LO), 0, 1) * (n - 1)
    i = np.floor(t + 0.5).astype(int)
    u = t - i
    w = np.stack([0.5 * (0.5 - u) ** 2, 0.75 - u * u, 0.5 * (0.5 + u) ** 2])
    r = 0
    for a in range(3):
        for b in range(3):
            for c in range(3):
                x = i[:, 0] + a - 1
                g = f[np.clip(i[:, 2] + c - 1, 0, NZ - 1), np.clip(i[:, 1] + b - 1, 0, NY - 1), np.minimum(np.abs(x), NX - 1)]
                r = r + (w[a, :, 0] * w[b, :, 1] * w[c, :, 2])[:, None] * g * np.stack([np.where(x < 0, -1.0, 1.0), side * 0 + 1, side * 0 + 1], 1)
    return r * np.stack([side, side * 0 + 1, side * 0 + 1], 1)


def main():
    names = [os.path.basename(p)[3:-16] for p in sorted(glob.glob(os.path.join(DIR, "mh_*_head_lod0.qchar")))]
    sex = {}
    for n in names:
        for l in open(os.path.join(DIR, f"mh_{n}.rig")):
            if l.startswith("sex"):
                sex[n] = l.split()[1].startswith(("f", "w"))
    heads = [head(os.path.join(DIR, f"mh_{n}_head_lod0.qchar")) for n in names]
    U = np.stack([unfold(v, t) for v, t, _ in heads])
    ok = ~np.isnan(U).any((0, 3))
    A = U[:, ok].astype(np.float64)
    layer, first = {}, []
    for i, n in enumerate(names):                          # (one head in two identities - a soldier off duty: one layer)
        same = [k for k, j in enumerate(first) if np.abs(A[i] - A[j]).max() < 2e-4]
        layer[n] = same[0] if same else len(first)
        if not same:
            first.append(i)
    A = A[first]
    M = A.mean(0)
    for _ in range(4):                                     # size and place by the skull: there the hair sits, and it stays
        skull = (M[:, 1] > 1.815) | ((M[:, 2] > -0.01) & (M[:, 1] > 1.70))
        fit = []
        for a in A:
            c, m = a[skull].mean(0), M[skull].mean(0)
            s = ((a[skull] - c) * (M[skull] - m)).sum() / ((a[skull] - c) ** 2).sum()
            fit.append((s, m - s * c))                     # (by layer)
        B = np.stack([s * a + t for a, (s, t) in zip(A, fit)])
        M = B.mean(0)
    near = (M[:, 1] > LO[1] - 0.03) & (M[:, 1] < HI[1] + 0.03)
    D = np.stack([field(M[near], (b - M)[near]) for b in B])
    G = np.stack([field(a[near], (M - a)[near]) for a in A])
    qd, qg = (np.clip(np.round(f / r * 511), -511, 511).astype(np.int32) for f, r in ((D, RD), (G, RG)))
    print(f"the largest coefficient: D {np.abs(D).max() * 1000:.0f} mm of {RD * 1000:.0f}, G {np.abs(G).max() * 1000:.0f} of {RG * 1000:.0f}")
    out = os.path.join(DIR, "faces.mix")
    with open(out, "wb") as f:
        f.write(b"FMX1" + struct.pack("<5I", len(names), len(first), NX, NY, NZ) + struct.pack("<8f", *LO, *HI, RD, RG))
        for n, (_, _, eye) in zip(names, heads):
            f.write(n.encode().ljust(24, b"\0") + struct.pack("<II3f", layer[n], int(sex.get(n, False)), *eye))
            size, shift = fit[layer[n]]
            scalp, kind = hair(n)
            f.write(struct.pack("<4f4I", size, *shift, *scalp, kind))
        for d, g in zip(qd, qg):
            for v in (d, g):
                f.write(((v[..., 0] & 1023) | (v[..., 1] & 1023) << 10 | (v[..., 2] & 1023) << 20).astype(np.uint32).tobytes())
    print(f"{len(names)} heads, {len(first)} of their own -> {out}, {os.path.getsize(out) / 1e6:.1f} MB; women: {sum(sex.values())}")
    print("the farthest from the mean, mm:", ", ".join(f"{names[i]} {np.linalg.norm(b - M, axis=1)[near].max() * 1000:.0f}" for i, b in zip(first, B)))
    if "--check" in sys.argv:                              # one head turned into another wholly: how far from that other it ends
        face = near & (M[:, 1] > 1.63) & (M[:, 1] < 1.82) & (M[:, 2] < -0.05) & (np.hypot(np.abs(M[:, 0]) - 0.031, M[:, 1] - 1.775) > 0.018)
        rng, e, was = np.random.default_rng(1), [], []
        for _ in range(60):
            i, j = rng.choice(len(first), 2, replace=False)
            q = A[i] + look(qg[i] / 511 * RG, A[i])
            p = A[i] + (look(qd[j] / 511 * RD, q) - look(qd[i] / 511 * RD, q)) / fit[i][0]
            want = (B[j] - fit[i][1]) / fit[i][0]
            e.append(np.linalg.norm((p - want)[face], axis=1) * 1000)
            was.append(np.linalg.norm((A[i] - want)[face], axis=1) * 1000)
        e, was = np.concatenate(e), np.concatenate(was)
        print(f"two faces apart {was.mean():.1f} mm (95 of 100 under {np.percentile(was, 95):.1f}); after the mix {e.mean():.2f} (under {np.percentile(e, 95):.2f})")


main()

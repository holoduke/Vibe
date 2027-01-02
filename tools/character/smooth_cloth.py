"""CLOTH WITHOUT CRACKS IN ITS SHADE (2027-01-02; docs/systems/characters.md "Clothes that stay outside"): the normals of the clothes, worked out again.

    python tools/character/smooth_cloth.py [<cooked dir>] [--only=<part of a name>] [--shard=i/n]

A garment came with its normals from a cloth program, split wherever two panels or two pieces of its picture meet: left and right of a seam
the same smooth cloth faced 10 - 30 degrees apart, and after thinning and stitching the normals inside a panel pointed up to 15 degrees past
the surface as well. In the shade that is a jagged line over the chest and a shoulder of creased paper.
Every vertex gets the mean of all triangles at its place (not only its own: a seam is one surface), by the angle of their corner there, as
far as they face within CREASE of its own ones: a hem, a lining and a turned collar keep their edges. Files whose seams agree
already (soldiers' gear, the sewn dresses) stay as they are. Writes the files in place."""
import glob, os, struct, sys
import numpy as np

argv = [a for a in sys.argv[1:] if not a.startswith("--")]
opt = {a[2:].split("=")[0]: a.split("=")[1] for a in sys.argv[1:] if a.startswith("--") and "=" in a}
DIR = argv[0] if argv else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "people_mh")
CLOTH = (18, 19, 26, 28)
CREASE = 60.0
AGREE = 4.0                      # degrees: a file whose seams differ less than this on average is left alone


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def angle(a, b):
    return np.degrees(np.arccos(np.clip((a * b).sum(-1), -1, 1)))


def smooth(P, t):
    """-> a normal per vertex (0 where it has no triangle), the number of its place"""
    _, w = np.unique(np.round(P / 2e-4).astype(np.int64), axis=0, return_inverse=True)
    w = w.reshape(-1)
    E = P[t]
    n = np.cross(E[:, 1] - E[:, 0], E[:, 2] - E[:, 0])
    flat = np.linalg.norm(n, axis=1) < 1e-10
    n = unit(n)
    corner = np.stack([np.radians(angle(unit(E[:, (k + 1) % 3] - E[:, k]), unit(E[:, (k + 2) % 3] - E[:, k]))) for k in range(3)], 1)
    corner[flat] = 0
    own = np.zeros_like(P)
    for k in range(3):
        np.add.at(own, t[:, k], n * corner[:, k:k + 1])
    own = unit(own)
    at, face, much = w[t.reshape(-1)], np.repeat(np.arange(len(t)), 3), corner.reshape(-1)      # (the corners, place by place)
    o = np.argsort(at, kind="stable")
    at, face, much = at[o], face[o], much[o]
    first = np.searchsorted(at, np.arange(w.max() + 2))
    used = np.unique(t)
    count = first[w[used] + 1] - first[w[used]]
    who = np.repeat(used, count)
    i = np.arange(len(who)) - np.repeat(np.cumsum(count) - count, count) + np.repeat(first[w[used]], count)
    ok = (n[face[i]] * own[who]).sum(1) > np.cos(np.radians(CREASE))
    out = np.zeros_like(P)
    np.add.at(out, who[ok], n[face[i[ok]]] * much[i[ok], None])
    return np.where(np.linalg.norm(out, axis=1, keepdims=True) > 1e-9, unit(out), own), w


def work(path):
    b = bytearray(open(path, "rb").read())
    nb, nv, ni = struct.unpack_from("<3I", b, 4)
    at = 16 + nb * 60
    raw = np.frombuffer(b, np.uint8, nv * 40, at).reshape(nv, 40)
    f = raw[:, :32].copy().view("<f4").reshape(nv, 8)
    t = np.frombuffer(b, "<u4", ni, at + nv * 40).reshape(-1, 3).astype(np.int64)
    t = t[np.isin(np.floor(f[t[:, 0], 6] / 4 + 1e-4).astype(int), CLOTH)]
    if not len(t):
        return None
    S, w = smooth(f[:, :3].astype(float), t)
    N = unit(f[:, 3:6].astype(float))
    u = np.unique(t)
    u = u[np.linalg.norm(S[u], axis=1) > 0.5]
    o = u[np.argsort(w[u], kind="stable")]
    a, c = o[:-1], o[1:]
    seam = (w[a] == w[c]) & (angle(S[a], S[c]) < 3)
    apart = float(angle(N[a[seam]], N[c[seam]]).mean()) if seam.any() else 0.0
    if apart < AGREE:
        return None
    f[u, 3:6] = S[u]
    new = raw.copy()
    new[:, 12:24] = f[:, 3:6].copy().view(np.uint8).reshape(nv, 12)
    b[at:at + nv * 40] = new.tobytes()
    open(path, "wb").write(b)
    return apart, float(angle(N[u], S[u]).mean())


def main():
    i, n = (int(x) for x in opt.get("shard", "0/1").split("/"))
    files = sorted(p for p in glob.glob(os.path.join(DIR, "mh_*_body*_lod?.qchar")) if opt.get("only", "") in os.path.basename(p))[i::n]
    got = [r for r in map(work, files) if r]
    if got:
        print(f"{len(got)} of {len(files)} files: seams {np.mean([g[0] for g in got]):.1f} degrees apart before, normals turned {np.mean([g[1] for g in got]):.1f} on average")


main()

# close_holes.py [--write] [<part of a file name> ...]     (2027-01-02; docs/systems/characters.md "Clothes that stay outside")
#
# NO HOLES IN THE CLOTHES. The sewing, the thinning to the coarser levels and the skin taken out from under a garment leave a triangle or
# two missing here and there: a dark spot the size of a fingernail on somebody's belly, through which one looks at the inside of his shirt.
# Finds them in the cooked bodies (assets/people_mh/mh_*_body*_lod*.qchar) - a closed ring of at most MOST edges that belong to one triangle
# only, no wider than WIDE - and closes them between the vertices that are there (the smallest surface over the ring). Left alone: small
# pieces that are open by themselves (a button's back, a patch sewn on), and a ring whose surface would face the other way.
# AND NO FOLDS: the thinning also pulled a corner here and there over its neighbour, and the triangle between them lies inside out - a black
# one on a striped shirt. Such a corner goes back to the middle of those round it, with their normal and its own share of their picture.
# No vertex is added, and what moves goes along the cloth by a centimetre or two; run cloth_room.py after it. Without --write: only says what it found.
#   <python with numpy and scipy> tools/character/close_holes.py --write
import collections, glob, os, struct, sys
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

DIR = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "people_mh")
CLOTH = (18, 19, 26, 28)                  # (uv.x = 4 x region + the picture's own: tools/character/make_mh_people.py)
MOST, WIDE, PIECE = 14, 0.035, 40         # edges; metres; triangles a piece must have to be a garment
FEW, FEW_WIDE = 6, 0.060                  # (a ring of so few edges may be wider: one or two triangles of a trouser leg)


def corners(f):
    """one place is one corner - but the cloth's outside and its lining, where they touch, are two (their normals look apart)"""
    _, first, w = np.unique(np.round(f[:, :3] / 1e-4).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    w = w.reshape(-1)
    return 2 * w + ((f[:, 3:6] * f[first[w], 3:6]).sum(1) < -0.3)


def rings(f, tris):
    """the small holes: (the vertices round it in the order its neighbours run, the triangle beside it)"""
    region = np.floor(f[:, 6] / 4 + 1e-4).astype(int)
    w = corners(f)
    of = np.flatnonzero(np.isin(region[tris[:, 0]], CLOTH))
    W = w[tris[of]]
    good = (W[:, 0] != W[:, 1]) & (W[:, 1] != W[:, 2]) & (W[:, 0] != W[:, 2])
    of, W = of[good], W[good]
    if not len(of):
        return []
    V = tris[of]
    e = np.concatenate([W[:, [0, 1]], W[:, [1, 2]], W[:, [2, 0]]])
    ev = np.concatenate([V[:, 0], V[:, 1], V[:, 2]])
    et = np.concatenate([of, of, of])
    lo, hi = e.min(1).astype(np.int64), e.max(1).astype(np.int64)
    _, back, n = np.unique(lo * (w.max() + 1) + hi, return_inverse=True, return_counts=True)
    single = np.flatnonzero(n[back.reshape(-1)] == 1)
    _, piece = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (w.max() + 1,) * 2), directed=False)
    size = np.bincount(piece[W[:, 0]], minlength=piece.max() + 1)
    after = collections.defaultdict(list)
    for k in single:
        after[e[k, 0]].append((e[k, 1], ev[k], et[k]))
    out, seen = [], set()
    for first in list(after):
        if first in seen:
            continue
        ring, at, tri = [], first, -1
        while len(after.get(at, ())) == 1 and len(ring) <= MOST:
            to, v, t = after[at][0]
            ring.append(v); seen.add(at); tri = max(tri, t); at = to
            if at == first:
                break
        if at != first or not 3 <= len(ring) <= MOST or size[piece[w[ring[0]]]] < PIECE:
            continue
        p = f[ring, :3]
        if np.linalg.norm(p[:, None] - p[None], axis=2).max() < (FEW_WIDE if len(ring) <= FEW else WIDE):
            out.append((ring, tri))
    return out


def closed(f, ring):
    """the smallest surface over the ring, wound as the cloth round it"""
    r = ring[::-1]                        # (the neighbours run along each edge the other way)
    p, n = f[r, :3].astype(np.float64), len(r)
    area = lambda a, b, c: np.linalg.norm(np.cross(p[b] - p[a], p[c] - p[a]))
    best, cut = np.zeros((n, n)), np.zeros((n, n), int)
    for span in range(2, n):
        for a in range(n - span):
            b = a + span
            cost = [best[a, k] + best[k, b] + area(a, k, b) for k in range(a + 1, b)]
            k = int(np.argmin(cost)); best[a, b], cut[a, b] = cost[k], a + 1 + k
    out, todo = [], [(0, n - 1)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        k = cut[a, b]; out.append((r[a], r[k], r[b])); todo += [(a, k), (k, b)]
    t = np.array(out)
    face = np.cross(f[t[:, 1], :3] - f[t[:, 0], :3], f[t[:, 2], :3] - f[t[:, 0], :3]).sum(0)
    look = f[r, 3:6].sum(0)
    d = float(face @ look) / max(np.linalg.norm(face) * np.linalg.norm(look), 1e-12)
    return t, d


def folds(f, tris):
    """the corners that were pulled over an edge beside them: (the vertex, its new eight numbers)"""
    region = np.floor(f[:, 6] / 4 + 1e-4).astype(int)
    w = corners(f)
    used = np.zeros(len(f), bool); used[tris.reshape(-1)] = True
    alone = np.bincount(w[used], minlength=w.max() + 1) == 1                 # (not at a seam: one vertex has the place to itself)
    of = tris[np.isin(region[tris[:, 0]], CLOTH)]
    P = f[:, :3].astype(np.float64)
    n = np.cross(P[of[:, 1]] - P[of[:, 0]], P[of[:, 2]] - P[of[:, 0]])
    a = np.linalg.norm(n, axis=1)
    against = (n * f[of, 3:6].sum(1)).sum(1) < 0.0
    look = np.unique(of[against & (a > 2e-6)])
    fan = collections.defaultdict(list)
    for t in of:
        for k in range(3):
            fan[t[k]].append((t[(k + 1) % 3], t[(k + 2) % 3]))
    out, moved = [], set()
    for v in look:
        if not alone[w[v]]:
            continue
        after = {w[x]: (w[y], x) for x, y in fan[v]}
        if len(after) != len(fan[v]) or not 4 <= len(after) <= 12:
            continue
        ring, at = [], next(iter(after))
        while at in after and len(ring) < len(after):
            ring.append(after[at][1]); at = after[at][0]
        if at != w[ring[0]] or len(ring) != len(after) or any(x in moved for x in ring):
            continue
        q = P[ring]; nx = np.roll(q, -1, 0)
        face = lambda p: np.cross(q - p, nx - p)
        whole = np.cross(q, nx).sum(0); size = np.linalg.norm(whole)
        if size < 1e-6:
            continue
        up = whole / size
        now = face(P[v]) @ up
        if now.min() > -1e-6 or now.min() > -0.02 * size:                  # (nothing of it lies the other way)
            continue
        # the middle of the ring's surface; where that is a corner too sharp, a little toward the ring's own middle
        best = None
        for p in (np.average((q + nx) / 2, axis=0, weights=np.linalg.norm(nx - q, axis=1)), q.mean(0)):
            part = face(p) @ up; flat = np.linalg.norm(face(p), axis=1).sum()
            if part.min() > 0.0 and flat < 1.35 * size and (best is None or part.min() > best[0]):
                best = (part.min(), p)
        if best is None or np.linalg.norm(best[1] - P[v]) > 0.05:
            continue
        p = best[1]; g = 1.0 / np.maximum(np.linalg.norm(q - p, axis=1), 1e-4); g /= g.sum()
        normal = (f[ring, 3:6] * g[:, None]).sum(0); picture = f[ring, 6:8]
        if np.ptp(np.floor(picture[:, 0] / 4)) or np.ptp(picture, axis=0).max() > 0.5 or np.linalg.norm(normal) < 0.3:      # (the picture's edge runs through)
            continue
        new = np.concatenate([p, normal / np.linalg.norm(normal), (picture * g[:, None]).sum(0)]).astype("<f4")
        out.append((v, new)); moved.add(v)
    return out


def main():
    write, want = "--write" in sys.argv, [a for a in sys.argv[1:] if not a.startswith("--")]
    files = holes = flat = 0
    for path in sorted(glob.glob(os.path.join(DIR, "mh_*_body*_lod*.qchar"))):
        if want and not any(x in path for x in want):
            continue
        b = open(path, "rb").read()
        nb, nv, ni = struct.unpack_from("<3I", b, 4)
        at = 16 + nb * 60
        f = np.frombuffer(b, np.uint8, nv * 40, at).reshape(nv, 40)[:, :32].copy().view("<f4").reshape(nv, 8)
        tris = np.frombuffer(b, "<u4", ni, at + nv * 40).reshape(-1, 3)
        back = folds(f, tris)
        for v, new in back:
            f[v] = new
        more = []
        for ring, beside in rings(f, tris):
            t, d = closed(f, ring)
            if d > 0.3:
                more.append((beside, t))
        if not more and not back:
            continue
        files += 1; holes += len(more); flat += len(back)
        print("%-52s %3d holes, %3d triangles; %3d folds" % (os.path.basename(path), len(more), sum(len(t) for _, t in more), len(back)))
        if write:                         # (each beside its neighbour: the file's order is the card's)
            new = tris.astype("<u4")
            if more:
                new = np.insert(tris, np.concatenate([np.full(len(t), k + 1) for k, t in more]), np.concatenate([t for _, t in more]).astype(np.uint32), axis=0).astype("<u4")
            v = np.frombuffer(b, np.uint8, nv * 40, at).reshape(nv, 40).copy()
            v[:, :32] = f.astype("<f4").view(np.uint8).reshape(nv, 32)
            open(path, "wb").write(b[:12] + struct.pack("<I", new.size) + b[16:at] + v.tobytes() + new.tobytes() + b[at + nv * 40 + ni * 4:])
    print("%d holes and %d folds in %d files%s" % (holes, flat, files, "" if write else " (nothing written: --write)"))


if __name__ == "__main__":
    main()

# close_holes.py [--write] [--shard=i/n] [<part of a file name> ...]     (2027-01-02; docs/systems/characters.md "Clothes that stay outside")
#
# NO HOLES IN THE CLOTHES. The sewing, the thinning to the coarser levels and the skin taken out from under a garment leave a triangle or
# two missing here and there: a dark spot the size of a fingernail on somebody's belly, through which one looks at the inside of his shirt.
# Finds them in the cooked bodies (assets/people_mh/mh_*_body*_lod*.qchar) - a closed ring of at most MOST edges that belong to one triangle
# only, no wider than WIDE - and closes them between the vertices that are there (the smallest surface over the ring). Left alone: small
# pieces that are open by themselves (a button's back, a patch sewn on), and a ring whose surface would face the other way.
# AND NO FOLDS: the thinning also pulled a corner here and there over its neighbour, and the triangle between them lies inside out - a black
# one on a striped shirt. Such a corner goes back to the middle of those round it, with their normal and its own share of their picture.
# AND THE SAME POINTS ON BOTH SIDES OF A SEAM (2027-01-02): where two edges lie on each other but one has a point halfway an edge of the other,
# they are closed at rest and open as the cloth bends (the point follows its own bones, the edge runs straight): a dark slit over a hip. Such an
# edge is cut in two there, and the new vertex has the other's place and bones and its own side's picture and shade.
# AND NO OPEN SEAMS (2027-01-02): a garment is made of panels, and here and there the edges of two lie a millimetre or two apart - unseen while he
# stands, a thin dark line as he walks and the two sides go their own way (a white sweater: along the hem's rib, at both armholes). Two open
# edges of one garment that face each other within SEAM get a strip of cloth between them. Each triangle of it keeps to the picture of the side
# it has two corners on: its third corner is a copy of the vertex over there with this side's picture, added at the end of the vertices.
# Stitches (ribbons of a millimetre, free on both sides) are left alone.
# For the holes and the folds no vertex is added, and what moves goes along the cloth by a centimetre or two; run cloth_room.py after it. Without --write: only says what it found.
#   <python with numpy and scipy> tools/character/close_holes.py --write
import collections, glob, os, struct, sys
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

DIR = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "people_mh")
CLOTH = (18, 19, 26, 28)                  # (uv.x = 4 x region + the picture's own: tools/character/make_mh_people.py)
MOST, WIDE, PIECE = 14, 0.035, 40         # edges; metres; triangles a piece must have to be a garment
ON = (0.0012, 0.002, 0.003)               # metres a point may lie beside the edge it is given to, per detail level
SEAM = (0.005, 0.008, 0.012)              # metres two edges may be apart, per detail level
RIBBON = 0.004                            # metres: a piece no wider than this is a stitch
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


def open_edges(f, tris):
    """the edges of the clothes that belong to one triangle only: (its triangle, which of its corners it starts at)"""
    region = np.floor(f[:, 6] / 4 + 1e-4).astype(int)
    w = corners(f)
    of = np.flatnonzero(np.isin(region[tris[:, 0]], CLOTH))
    W = w[tris[of]]
    of = of[(W[:, 0] != W[:, 1]) & (W[:, 1] != W[:, 2]) & (W[:, 0] != W[:, 2])]
    W = w[tris[of]].astype(np.int64)
    a, b = np.concatenate([W[:, 0], W[:, 1], W[:, 2]]), np.concatenate([W[:, 1], W[:, 2], W[:, 0]])
    _, back, n = np.unique(np.minimum(a, b) * (w.max() + 1) + np.maximum(a, b), return_inverse=True, return_counts=True)
    one = np.flatnonzero(n[back.reshape(-1)] == 1)
    return np.concatenate([of, of, of])[one], one // max(len(of), 1), region, w


def together(rows, tris, near=0.0006):
    """points of two edges that lie on each other but for a hair become one place, with the same bones"""
    f = rows[:, :32].copy().view("<f4").reshape(len(rows), 8)
    t, k, region, w = open_edges(f, tris)
    if not len(t):
        return rows
    v = np.unique(np.concatenate([tris[t, k], tris[t, (k + 1) % 3]])); P = f[v, :3].astype(np.float64)
    pairs = cKDTree(P).query_pairs(near, output_type="ndarray")
    if not len(pairs):
        return rows
    a, b = v[pairs[:, 0]], v[pairs[:, 1]]
    ok = (region[a] == region[b]) & ((f[a, 3:6] * f[b, 3:6]).sum(1) > 0.2)
    _, one = connected_components(coo_matrix((np.ones(ok.sum()), (pairs[ok, 0], pairs[ok, 1])), (len(v),) * 2), directed=False)
    first = np.full(one.max() + 1, -1)
    for x in range(len(v)):
        if first[one[x]] < 0: first[one[x]] = v[x]
    far = np.linalg.norm(f[first[one], :3] - f[v, :3], axis=1) < 2 * near  # (not along a whole row of points)
    rows = rows.copy(); place = {tuple(f[x, :3]): first[g] for x, g, o in zip(v, one, far) if o}
    for x in np.unique(tris):                                             # (everything that lay there goes along: the other picture's twin)
        to = place.get(tuple(f[x, :3]))
        if to is not None and region[to] == region[x]: rows[x, :12] = rows[to, :12]; rows[x, 32:40] = rows[to, 32:40]
    return rows


def same_points(rows, tris, on):
    """both sides of a seam get each other's points: (the vertices, the triangles, how many were added)"""
    added = 0
    for _ in range(6):
        f = rows[:, :32].copy().view("<f4").reshape(len(rows), 8)
        t, k, region, w = open_edges(f, tris)
        if not len(t):
            break
        P = f[:, :3].astype(np.float64)
        a, b, c = tris[t, k], tris[t, (k + 1) % 3], tris[t, (k + 2) % 3]
        d = P[b] - P[a]; L = np.linalg.norm(d, axis=1)
        v = np.unique(np.concatenate([a, b])); tree = cKDTree(P[v])
        cut = {}                                                          # (one edge of a triangle at a time; the others in the next round)
        for e, near in enumerate(tree.query_ball_point((P[a] + P[b]) / 2, L / 2 + on)):
            if L[e] < 4 * on or t[e] in cut: continue
            got = {}
            for x in v[near]:
                if w[x] in (w[a[e]], w[b[e]], w[c[e]]) or region[x] != region[a[e]]: continue
                s = (P[x] - P[a[e]]) @ d[e] / L[e] ** 2
                if s * L[e] < 1.5 * on or (1 - s) * L[e] < 1.5 * on or np.linalg.norm(P[x] - P[a[e]] - s * d[e]) > on: continue
                if f[x, 3:6] @ (f[a[e], 3:6] * (1 - s) + f[b[e], 3:6] * s) < 0.2: continue       # (the lining's edge: not this side's)
                got.setdefault(w[x], (s, x))
            if got: cut[t[e]] = (a[e], b[e], c[e], sorted(got.values()))
        if not cut:
            break
        new, more, drop = [], [], []
        for tri, (A, B, C, pts) in cut.items():
            line = [A]
            for s, x in pts:
                q = rows[x].copy(); g = f[x].copy()
                g[3:6] = f[A, 3:6] * (1 - s) + f[B, 3:6] * s; g[3:6] /= max(np.linalg.norm(g[3:6]), 1e-6); g[6:8] = f[A, 6:8] * (1 - s) + f[B, 6:8] * s
                q[:32] = g.astype("<f4").view(np.uint8); line.append(len(rows) + len(new)); new.append(q)
            line.append(B); drop.append(tri); more.append((tri, [(line[i], line[i + 1], C) for i in range(len(line) - 1)]))
        rows = np.concatenate([rows, np.array(new)]); added += len(new)
        at = np.concatenate([np.full(len(s), x) for x, s in more]); s = np.concatenate([np.array(s) for _, s in more]).astype(tris.dtype)
        order = np.argsort(at, kind="stable"); gone = np.ones(len(tris), bool); gone[drop] = False
        key = np.concatenate([np.flatnonzero(gone), at[order]]); every = np.concatenate([tris[gone], s[order]])
        tris = every[np.argsort(key, kind="stable")]                      # (where the cut one was: the file's order is the card's)
    return rows, tris, added


def seams(f, tris, apart):
    """the open seams: [(the triangle beside it, the corners of the strip's triangles, which side each corner is of)]"""
    region = np.floor(f[:, 6] / 4 + 1e-4).astype(int)
    w = corners(f)
    of = np.flatnonzero(np.isin(region[tris[:, 0]], CLOTH))
    W = w[tris[of]]
    good = (W[:, 0] != W[:, 1]) & (W[:, 1] != W[:, 2]) & (W[:, 0] != W[:, 2])
    of, W = of[good], W[good]
    if not len(of):
        return []
    V = tris[of]; P = f[:, :3].astype(np.float64); N = f[:, 3:6].astype(np.float64)
    e = np.concatenate([W[:, [0, 1]], W[:, [1, 2]], W[:, [2, 0]]]); ev = np.concatenate([V[:, [0, 1]], V[:, [1, 2]], V[:, [2, 0]]])
    third = np.concatenate([V[:, 2], V[:, 0], V[:, 1]]); et = np.concatenate([of, of, of])
    lo, hi = e.min(1).astype(np.int64), e.max(1).astype(np.int64)
    _, back, n = np.unique(lo * (w.max() + 1) + hi, return_inverse=True, return_counts=True)
    one = np.flatnonzero(n[back.reshape(-1)] == 1)
    if not len(one):
        return []
    _, piece = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (w.max() + 1,) * 2), directed=False)
    areas = 0.5 * np.linalg.norm(np.cross(P[V[:, 1]] - P[V[:, 0]], P[V[:, 2]] - P[V[:, 0]]), axis=1)
    area = np.bincount(piece[W[:, 0]], areas, minlength=piece.max() + 1); size = np.bincount(piece[W[:, 0]], minlength=piece.max() + 1)
    long_ = np.linalg.norm(P[ev[one, 0]] - P[ev[one, 1]], axis=1)
    free = np.bincount(piece[e[one, 0]], long_, minlength=piece.max() + 1)
    cloth = (size >= PIECE) & (2.0 * area > RIBBON * np.maximum(free, 1e-6))
    one = one[cloth[piece[e[one, 0]]] & (long_ > 1e-5)]
    if len(one) < 2:
        return []
    a, b, c, wa, wb = ev[one, 0], ev[one, 1], third[one], e[one, 0], e[one, 1]
    d = P[b] - P[a]; L = np.linalg.norm(d, axis=1); d /= L[:, None]
    out = (P[a] + P[b]) / 2 - P[c]; out -= d * (out * d).sum(1)[:, None]; out /= np.linalg.norm(out, axis=1)[:, None] + 1e-12
    face = N[a] + N[b]; face /= np.linalg.norm(face, axis=1)[:, None] + 1e-12
    starts = collections.defaultdict(list); ends = collections.defaultdict(list)
    for k in range(len(one)):
        starts[wa[k]].append(k); ends[wb[k]].append(k)
    after = [starts[wb[k]][0] if len(starts[wb[k]]) == 1 and len(ends[wb[k]]) == 1 else -1 for k in range(len(one))]
    before = [-1] * len(one)
    for k, x in enumerate(after):
        if x >= 0: before[x] = k
    # each edge's middle: the nearest point of another edge that faces it
    step = np.maximum(1, np.ceil(L / 0.003).astype(int)); at = np.repeat(np.arange(len(one)), step)
    share = (np.concatenate([np.arange(s) for s in step]) + 0.5) / step[at]
    S = P[a][at] * (1 - share)[:, None] + P[b][at] * share[:, None]
    tree = cKDTree(S); over = np.full(len(one), -1)
    M = (P[a] + P[b]) / 2
    for k, near in enumerate(tree.query_ball_point(M, apart)):
        best = None
        for x in near:
            o = at[x]
            if o == k or region[a[o]] != region[a[k]]: continue
            v = S[x] - M[k]; g = np.linalg.norm(v)
            if (d[o] @ d[k]) > -0.5 or face[o] @ face[k] < 0.5: continue                       # (the two edges run against each other, on one side of the cloth)
            if g > 1e-4 and ((v @ out[k]) < 0.25 * g or (v @ out[o]) > -0.25 * g): continue
            if best is None or g < best[0]: best = (g, o)
        if best: over[k] = best[1]
    used = np.zeros(len(one), bool); found = []
    for k0 in range(len(one)):
        if over[k0] < 0 or used[k0]: continue
        # as far as the edges go on facing the same one
        run = [k0]
        def follow(k, nxt):
            x = nxt[k]
            if x < 0 or used[x] or over[x] < 0 or x in run: return -1
            o, q = over[k], over[x]; back_ = before if nxt is after else after; y = o
            for _ in range(12):
                if y == q: return x
                y = back_[y]
                if y < 0: return -1
            return -1
        k = k0
        while len(run) < 400 and (k := follow(k, after)) >= 0: run.append(k)
        k = k0
        while len(run) < 400 and (k := follow(k, before)) >= 0: run.insert(0, k)
        # the other side, from where the run ends back to where it begins
        y, other = over[run[-1]], []
        while y >= 0 and len(other) < 400:
            if used[y] or y in run: break
            other.append(y)
            if y == over[run[0]]: break
            y = after[y]
        if not other or other[-1] != over[run[0]]: continue
        mine = [a[run[0]]] + [b[x] for x in run]; theirs = [a[other[0]]] + [b[x] for x in other]
        # the ends of the longer side go off: no further than the seam is wide
        while len(theirs) > 2 and np.linalg.norm(P[theirs[1]] - P[mine[-1]]) < np.linalg.norm(P[theirs[0]] - P[mine[-1]]): theirs.pop(0); other.pop(0)
        while len(theirs) > 2 and np.linalg.norm(P[theirs[-2]] - P[mine[0]]) < np.linalg.norm(P[theirs[-1]] - P[mine[0]]): theirs.pop(); other.pop()
        # a strip between the two: always the shorter way across
        i, j, tr = 0, len(theirs) - 1, []
        while i < len(mine) - 1 or j > 0:
            go = j == 0 or (i < len(mine) - 1 and np.linalg.norm(P[mine[i + 1]] - P[theirs[j]]) <= np.linalg.norm(P[mine[i]] - P[theirs[j - 1]]))
            if go: tr.append(((mine[i + 1], mine[i], theirs[j]), (0, 0, 1))); i += 1
            else: tr.append(((theirs[j], theirs[j - 1], mine[i]), (1, 1, 0))); j -= 1
        keep = []
        for v, s in tr:
            x = P[list(v)]; m = np.cross(x[1] - x[0], x[2] - x[0]); z = np.linalg.norm(m)
            if z < 1e-10 or len({w[q] for q in v}) < 3: continue                               # (the two sides meet here)
            if max(np.linalg.norm(x[2] - x[0]), np.linalg.norm(x[2] - x[1])) > 3.0 * apart + 1.2 * np.linalg.norm(x[1] - x[0]): continue
            keep.append((v, s))
        used[run] = True; used[other] = True
        if keep: found.append((int(et[one[run[0]]]), keep))
    return found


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
    i, k = next((map(int, a[8:].split("/")) for a in sys.argv if a.startswith("--shard=")), (0, 1))
    files = holes = flat = strips = strip_tris = cuts = 0
    for path in sorted(glob.glob(os.path.join(DIR, "mh_*_body*_lod*.qchar")))[i::k]:
        if want and not any(x in path for x in want):
            continue
        b = open(path, "rb").read()
        nb, nv, ni = struct.unpack_from("<3I", b, 4)
        at = 16 + nb * 60
        rows = np.frombuffer(b, np.uint8, nv * 40, at).reshape(nv, 40)
        tris = np.frombuffer(b, "<u4", ni, at + nv * 40).reshape(-1, 3)
        level, points, tail = int(path[-7]), 0, b[at + nv * 40 + ni * 4:]
        if "--no-seams" not in sys.argv:
            rows, tris, points = same_points(together(rows, tris), tris, ON[level]); nv = len(rows); cuts += points
        f = rows[:, :32].copy().view("<f4").reshape(nv, 8)
        back = folds(f, tris)
        for v, new in back:
            f[v] = new
        # the seams first: what they leave open may be a hole
        extra, sewn = [], []
        if "--no-seams" not in sys.argv:
            have = {}
            for beside, strip in seams(f, tris, SEAM[level]):
                s = []
                for v, side in strip:                       # (the third corner: over there, with this side's picture - of the nearer of the two)
                    near = min(v[:2], key=lambda q: np.linalg.norm(f[q, :3] - f[v[2], :3])); key = (v[2], near)
                    if key not in have: have[key] = nv + len(extra); extra.append(key)
                    s.append((v[0], v[1], have[key]))
                sewn.append((beside, np.array(s)))
        if extra:
            g = f[[x for x, _ in extra]].copy(); g[:, 6:8] = f[[y for _, y in extra], 6:8]; f = np.concatenate([f, g])
            tris = np.insert(tris, np.concatenate([np.full(len(s), k + 1) for k, s in sewn]), np.concatenate([s for _, s in sewn]).astype(np.uint32), axis=0)
            strips += len(sewn); strip_tris += sum(len(s) for _, s in sewn)
        more = []
        for ring, beside in rings(f, tris):
            t, d = closed(f, ring)
            if d > 0.3:
                more.append((beside, t))
        if not more and not back and not extra and not points:
            continue
        files += 1; holes += len(more); flat += len(back)
        print("%-52s %3d holes, %3d triangles; %3d folds; %3d seams, %4d triangles, %4d vertices; %4d points" % (os.path.basename(path), len(more), sum(len(t) for _, t in more), len(back), len(sewn), sum(len(s) for _, s in sewn), len(extra), points))
        if write:                         # (each beside its neighbour: the file's order is the card's)
            new = tris.astype("<u4")
            if more:
                new = np.insert(tris, np.concatenate([np.full(len(t), k + 1) for k, t in more]), np.concatenate([t for _, t in more]).astype(np.uint32), axis=0).astype("<u4")
            v = np.concatenate([rows, rows[[x for x, _ in extra]]]) if extra else rows.copy()
            v[:, :32] = f.astype("<f4").view(np.uint8).reshape(len(f), 32)
            open(path, "wb").write(b[:8] + struct.pack("<2I", len(v), new.size) + b[16:at] + v.tobytes() + new.tobytes() + tail)
    print("%d holes, %d folds and %d open seams (%d triangles), %d points added to a seam, in %d files%s" % (holes, flat, strips, strip_tris, cuts, files, "" if write else " (nothing written: --write)"))


if __name__ == "__main__":
    main()

# hide_covered.py [--write] [--margin=0.02] <body name ...>     (2026-12-24; docs/ARCHITECTURE.md "People at work and at play")
#
# CLOTH UNDER OTHER CLOTH LEFT OUT. A shirt tucked into shorts, trousers under a shirt worn loose: the hidden layer goes on under
# the other and, when the body bends, comes through it (red cloth through a football player's shorts, dark tears in a sitting pilot's
# white shirt). Of the cooked files (assets/people_mh/mh_<name>_lod{0,1,2}.qchar) every triangle of a garment that lies under another
# one, further than `margin` from where it comes out from under it, is dropped, and what is left of it there is pushed in under the
# other (up to PUSH, from nothing at the edge). The cook
# makes these files anew: recook_bodies.sh runs this on kList afterwards - ONCE for a cooked file: another run pushes further in. Without --write it only tells how much it would drop.
#   <blender's python> tools/character/hide_covered.py --write list
import os, struct, sys
import numpy as np

DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "people_mh")
kList = ["asha_body", "ava_body", "ilse_body", "ilse_body_medic", "trey_body", "finn_body", "grace_body_pilot", "jurgen_body_pilot", "victor_body_pilot"]
kOveralls = [f"{w}_body_overall" for w in ("orlando", "victor", "jurgen", "etta", "sanne")]; kList += kOveralls
VT = np.dtype([("p", "<3f4"), ("n", "<3f4"), ("uv", "<2f4"), ("b", "4u1"), ("w", "4u1")])
TUCKED = { "trey_body": (2, 3), "asha_body": (2, 3), "ava_body": (2, 10), "ilse_body": (10, 3), "ilse_body_medic": (10, 3) }      # a top worn in the trousers: (its region, theirs)
TUCKED.update({ k: (2, 3) for k in kOveralls })
OVER = { k: (2, 3) for k in ("grace_body_pilot", "jurgen_body_pilot", "victor_body_pilot") }      # a shirt worn loose over the trousers: (its region, theirs)
REACH, PUSH, CLOTH = 0.07, 0.012, (2, 3, 10, 12)      # how far outside the other garment may lie; the garments' regions (make_mh_people.py)


def covered(p, n, tri):
    """which points have one of the triangles (facing their way) within REACH along their normal"""
    a, e1, e2 = tri[:, 0], tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]
    face = np.cross(e1, e2)
    out = np.zeros(len(p), bool)
    for i in range(0, len(p), 256):
        q, d = p[i:i + 256, None], n[i:i + 256, None]
        h = np.cross(d, e2[None]); det = (e1[None] * h).sum(-1); ok = np.abs(det) > 1e-12; f = 1.0 / np.where(ok, det, 1.0)
        s = q - a[None]; u = f * (s * h).sum(-1); g = np.cross(s, e1[None]); v = f * (d * g).sum(-1); t = f * (e2[None] * g).sum(-1)
        out[i:i + 256] = (ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0) & (t < REACH) & ((d * face[None]).sum(-1) > 0)).any(1)
    return out


def iron(p, n, tri, reach=0.045, rounds=60):
    """A FOLD PINCHED SHUT in the draped cloth (it opens into a dark slit when the body bends) smoothed out: where two neighbouring triangles
    of the trunk turn their backs on each other. Only SHORT folds: the long ones are sewn (the button strip, the hem, a pocket) and stay put"""
    vi = np.unique(tri); _, w = np.unique(np.round(p[vi] * 1e4).astype(np.int64), axis=0, return_inverse=True); w = w.ravel(); m = w.max() + 1
    back = np.full(len(p), -1); back[vi] = w; T = back[tri]; P = np.zeros((m, 3)); P[w] = p[vi]
    def faces(): return np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    F = faces(); F /= np.maximum(np.linalg.norm(F, axis=1), 1e-12)[:, None]
    e = np.sort(np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), axis=1); of = np.tile(np.arange(len(T)), 3); o = np.lexsort((e[:, 1], e[:, 0])); e, of = e[o], of[o]
    _, at, c = np.unique(e, axis=0, return_index=True, return_counts=True); rim = P[np.unique(e[at[c != 2]])]
    two = at[c == 2]; sharp = (F[of[two]] * F[of[two + 1]]).sum(1) < 0.2; mid = 0.5 * (P[e[two, 0]] + P[e[two, 1]])
    up = {}
    def root(x):
        up.setdefault(x, x)
        while up[x] != x: up[x] = up[up[x]]; x = up[x]
        return x
    for x, y in e[two[sharp]]: up[root(x)] = root(y)
    runs = {}
    for x in list(up): runs.setdefault(root(x), []).append(x)
    sewn = [x for q in runs.values() if np.ptp(P[q], axis=0).max() > 0.10 for x in q]; rim = np.concatenate([rim, P[sewn]]) if sewn else rim
    y = mid[:, 1]; sharp &= (y < 1.30) & (np.abs(mid[:, 0]) < 0.24) & ~np.isin(e[two, 0], sewn)
    s = mid[sharp]; s = s[np.sqrt(((s[:, None] - rim[None]) ** 2).sum(-1)).min(1) > 0.012] if len(s) else s
    if not len(s): return p, n, "no pinched folds"
    k = 1 - np.sqrt(((P[:, None] - s[None]) ** 2).sum(-1)).min(1) / reach; k = np.clip(k * 2, 0, 1) * np.clip(np.sqrt(((P[:, None] - rim[None]) ** 2).sum(-1)).min(1) / 0.02 - 0.2, 0, 1)
    g = np.unique(np.concatenate([e, e[:, ::-1]]), axis=0); deg = np.maximum(np.bincount(g[:, 0], minlength=m), 1); was = P.copy()
    for _ in range(rounds):
        S = np.zeros_like(P); np.add.at(S, g[:, 0], P[g[:, 1]]); P += (0.6 * k)[:, None] * (S / deg[:, None] - P)
    F = faces(); N = np.zeros_like(P); [np.add.at(N, T[:, j], F) for j in range(3)]; N /= np.maximum(np.linalg.norm(N, axis=1), 1e-12)[:, None]
    p, n = p.copy(), n.copy(); on = k[w] > 0; turn = np.sign((N[w][~on] * n[vi][~on]).sum()); q = vi[on]; p[q] = P[w[on]]; h = k[w[on]][:, None]; x = n[q] * (1 - h) + turn * N[w[on]] * h; n[q] = x / np.maximum(np.linalg.norm(x, axis=1), 1e-9)[:, None]
    return p, n, f"ironed {len(s)} creases (moved {np.linalg.norm(P - was, axis=1).max() * 100:.1f} cm at most)"


def even_out(v, p, tri, lo=0.12, hi=0.16, rounds=14):
    """the joint weights of a loose top evened out over its neighbours, from `lo` under to `hi` over where its sway begins"""
    vi = np.unique(tri); _, w = np.unique(np.round(p[vi] * 1e4).astype(np.int64), axis=0, return_inverse=True); w = w.ravel(); n = w.max() + 1
    back = np.full(len(p), -1); back[vi] = w; e = back[np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]])]; e = np.unique(np.concatenate([e, e[:, ::-1]]), axis=0); e = e[e[:, 0] != e[:, 1]]
    W = np.zeros((n, 256)); first = np.zeros(n, int); first[w] = vi; np.add.at(W, (np.repeat(np.arange(n), 4), v["b"][first].ravel()), v["w"][first].ravel() / 255.0)
    y = p[first][:, 1]; sway = W[:, 96:].sum(1)
    def step(): return np.abs(W[e[:, 0]] - W[e[:, 1]]).sum(1).max() if len(e) else 0.0
    a = step()
    if sway.max() < 0.5 or a < 1.0: return f"weights even ({a:.2f})"
    y0 = y[(sway > 0.5) & (np.abs(p[first][:, 0]) < 0.25)].max(); k = np.clip((y - (y0 - lo)) / 0.05, 0, 1) * np.clip(((y0 + hi) - y) / 0.05, 0, 1) * (np.abs(p[first][:, 0]) < 0.24); deg = np.maximum(np.bincount(e[:, 0], minlength=n), 1)
    for _ in range(rounds):
        S = np.zeros_like(W); np.add.at(S, e[:, 0], W[e[:, 1]]); W += (0.7 * k)[:, None] * (S / deg[:, None] - W)
    on = np.where(k > 0)[0]; b = np.argsort(-W[on], axis=1)[:, :4]; q = np.take_along_axis(W[on], b, 1); q = q / q.sum(1, keepdims=True) * 255; f = np.floor(q).astype(int); f[:, 0] += 255 - f.sum(1)
    at = np.full(n, -1); at[on] = np.arange(len(on)); g = at[w] >= 0; v["b"][vi[g]] = b[at[w[g]]]; v["w"][vi[g]] = f[at[w[g]]]
    return f"weights evened round y {y0:.2f} (the largest step {a:.2f} -> {step():.2f}, {g.sum()} points)"


def draw_in(p, shirt, trousers, above=0.045, inside=0.002, n=36):
    """THE WAIST OF AN OVERALL: the upper half drawn in from `above` over the waistband's upper edge until it lies `inside` it, all the way
    round - what is left of its cut edge is behind the band (outside, the cut showed as a row of teeth). Changes p."""
    s = p[trousers]; s = s[s[:, 1] > s[:, 1].max() - 0.12]; c = 0.5 * (s.max(0) + s.min(0))
    way = lambda q: ((np.arctan2(q[:, 0] - c[0], q[:, 2] - c[2]) / (2 * np.pi)) % 1.0) * n
    far = lambda q: np.hypot(q[:, 0] - c[0], q[:, 2] - c[2])
    k = way(s).astype(int) % n; at = np.arange(n) + 0.5
    rim = np.full(n, np.nan); wide = np.full(n, np.nan)
    for i in range(n):
        m = k == i
        if m.any(): rim[i] = s[m, 1].max(); wide[i] = np.median(far(s[m][s[m, 1] > rim[i] - 0.015]))      # (not the folded-in hem's: too far in, a gap stood open)
    ok = ~np.isnan(rim); fill = lambda a, x: np.interp(x, at[ok], a[ok], period=n)
    v = shirt[(np.abs(p[shirt, 0]) < 0.26) & (p[shirt, 1] < rim[ok].max() + above)]; q = p[v]; w = way(q); d = far(q)
    to = fill(wide, w) - inside; b = np.clip((fill(rim, w) + above - q[:, 1]) / (above - 0.008), 0, 1); b = b * b * (3 - 2 * b)
    f = np.where(d > to, 1 + b * (to / np.maximum(d, 1e-6) - 1), 1.0)
    p[v, 0] = c[0] + (q[:, 0] - c[0]) * f; p[v, 2] = c[2] + (q[:, 2] - c[2]) * f
    return f"drawn in at the waist: {(f < 0.999).sum()} points, most {((1 - f) * d).max() * 1000:.0f} mm"


def press(p, n, tri, deep=0.12, rounds=30):
    """THE GATHERS UNDER AN OVERALL'S WAISTBAND pressed flat: one that had folded back on itself showed its dark inside like a hole. The top
    `deep` of the trousers is smoothed (there and back, so the waist does not get narrower), the upper edge stays. Changes p and n."""
    vi = np.unique(tri); _, w = np.unique(np.round(p[vi] * 1e4).astype(np.int64), axis=0, return_inverse=True); w = w.ravel(); m = w.max() + 1
    back = np.full(len(p), -1); back[vi] = w; T = back[tri]; P = np.zeros((m, 3)); P[w] = p[vi]; N0 = np.zeros((m, 3)); np.add.at(N0, w, n[vi])
    def faces(): return np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    sign = np.sign(np.einsum("ij,ij->i", faces(), N0[T].sum(1)).sum())
    c = P[P[:, 1] > P[:, 1].max() - deep].mean(0)
    def turned():
        F = faces() * sign; q = P[T].mean(1); return int(((F[:, 0] * (q[:, 0] - c[0]) + F[:, 2] * (q[:, 2] - c[2]) < 0) & (q[:, 1] > c[1] - 0.05)).sum())
    was = turned(); g = np.sort(np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), axis=1); g, cnt = np.unique(g, axis=0, return_counts=True)
    fixed = np.zeros(m, bool); fixed[g[cnt == 1]] = True
    e = np.concatenate([g, g[:, ::-1]]); deg = np.maximum(np.bincount(e[:, 0], minlength=m), 1)
    k = np.clip((P[:, 1] - (P[:, 1].max() - deep)) / 0.05, 0, 1); k[fixed] = 0; old = P.copy()
    for i in range(2 * rounds):
        S = np.zeros_like(P); np.add.at(S, e[:, 0], P[e[:, 1]]); P += ((0.6 if i % 2 == 0 else -0.61) * k)[:, None] * (S / deg[:, None] - P)
    F = faces() * sign; N = np.zeros_like(P); [np.add.at(N, T[:, j], F) for j in range(3)]; N /= np.maximum(np.linalg.norm(N, axis=1), 1e-12)[:, None]
    s = k[w] > 0; p[vi[s]] = P[w[s]]; n[vi[s]] = N[w[s]]
    return f"pressed under the waistband: faces turned inward {was} -> {turned()}, moved up to {np.linalg.norm(P - old, axis=1).max() * 1000:.0f} mm"


def run(path, margin, write):
    d = open(path, "rb").read()
    _, nb, nv, ni = struct.unpack_from("<4sIII", d, 0)
    a = 16 + nb * 60; b = a + nv * 40
    v = np.frombuffer(d, VT, nv, a); t = np.frombuffer(d, "<u4", ni, b).reshape(-1, 3)
    p, n = v["p"].astype(np.float64), v["n"].astype(np.float64); n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
    r = (np.floor(v["uv"][:, 0] / 4).astype(int) - 16)[t[:, 0]]
    drop = np.zeros(len(t), bool); move = np.zeros_like(p); said = []
    here = [k for k in CLOTH if (r == k).sum() > 50]
    turn = np.sign(np.einsum("ij,ij->i", np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), n[t].sum(1)).sum())      # (which way round the file's triangles go)
    if os.path.basename(path)[3:].rsplit("_lod", 1)[0] in kOveralls: said.append(press(p, n, t[r == 3], rounds=30 if "_lod0" in path else 3 if "_lod1" in path else 0)); said.append(draw_in(p, np.unique(t[r == 2]), np.unique(t[r == 3])))
    top, low_ = TUCKED.get(os.path.basename(path)[3:].rsplit("_lod", 1)[0], (0, 0))
    if top and (r == top).any() and (r == low_).any():      # (nothing of it is left below the waistband, by the way round; the sleeves stay)
        way = lambda q: ((np.arctan2(q[:, 0], q[:, 2]) / (2 * np.pi) + 0.5) * 24).astype(int) % 24
        s = p[np.unique(t[r == low_])]; band = np.full(24, -9.0); np.maximum.at(band, way(s), s[:, 1]); band = np.where(band < 0, band.max(), band)
        low = p[:, 1] < np.minimum(band, np.minimum(np.roll(band, 1), np.roll(band, -1)))[way(p)] - (0.055 if "_overall" in path else 0.012)      # (an overall's reaches deeper: a fold of the trousers under the band can stand open)
        gone = (r == top) & (low & (np.abs(p[:, 0]) < 0.25))[t].all(1); drop |= gone; said.append(f"tucked in: {gone.sum()}")
    top, low_ = OVER.get(os.path.basename(path)[3:].rsplit("_lod", 1)[0], (0, 0))
    if top and (r == top).any() and (r == low_).any():      # (nothing of the trousers is left further up than 2.5 cm inside the shirt's hem: sitting, the fold at the hip brings it through)
        way = lambda q: ((np.arctan2(q[:, 0], q[:, 2]) / (2 * np.pi) + 0.5) * 24).astype(int) % 24
        s = p[np.unique(t[r == top])]; s = s[np.abs(s[:, 0]) < 0.25]; hem = np.full(24, 9.0); np.minimum.at(hem, way(s), s[:, 1])
        up = p[:, 1] > np.maximum(hem, np.maximum(np.roll(hem, 1), np.roll(hem, -1)))[way(p)] + 0.025
        gone = (r == low_) & (up & (p[:, 1] < 1.3))[t].all(1); drop |= gone; said.append(f"under the loose shirt: {gone.sum()} (hem {hem.min():.2f}..{hem[hem < 9].max():.2f})")
    for k in here:
        for o in here:
            if o == k: continue
            vi = np.unique(t[r == k]); tri = p[t[(r == o) & ~drop]]
            if turn < 0: tri = tri[:, ::-1]
            c = covered(p[vi], n[vi], tri) & (p[vi][:, 1] < 1.35)      # (not a pilot's shoulder boards)
            if not c.any() or c.all(): continue
            free = p[vi[~c]]; far = np.zeros(nv)
            for i in range(0, len(vi), 512):
                w = vi[i:i + 512]; far[w] = np.sqrt(((p[w][:, None] - free[None]) ** 2).sum(-1).min(1))
            deep = far > margin; by = PUSH * np.clip(far / 0.015, 0, 1)
            _, same = np.unique(np.round(p[vi] * 1e5).astype(np.int64), axis=0, return_inverse=True); same = same.ravel()      # (a seam's twins go the same way)
            way = np.stack([np.bincount(same, n[vi, x]) for x in range(3)], 1)[same]; way /= np.maximum(np.linalg.norm(way, axis=1), 1e-9)[:, None]
            move[vi] -= (by[vi] * c)[:, None] * way
            gone = (r == k) & deep[t].all(1) & ~drop
            if gone.any(): drop |= gone; said.append(f"{k} under {o}: {gone.sum()} (y {p[t[gone]][..., 1].min():.2f}..{p[t[gone]][..., 1].max():.2f})")
    v = v.copy()
    if "_overall" in path: v["n"] = n.astype(np.float32)
    if top and "_pilot" in path:      # (A SLIT AT THE WAIST, sitting: the loose shirt went over from the body's joints to its sway bones within one row of points. Its weights are spread out there; once: a file's second run finds them even)
        said.append(even_out(v, p, t[r == top])); q, n2, how = iron(p + move, n, t[r == top]); said.append(how); move = q - p; v["n"] = n2.astype(np.float32)
    print(os.path.basename(path), f"{len(t)} triangles;", "; ".join(said) or "nothing hidden", flush=True)
    if write and (drop.any() or move.any() or top):
        v["p"] = (p + move).astype(np.float32)
        keep = t[~drop].astype("<u4")
        with open(path, "wb") as f: f.write(d[:12] + struct.pack("<I", keep.size) + d[16:a] + v.tobytes() + keep.tobytes() + d[b + ni * 4:])


if __name__ == "__main__":
    write = "--write" in sys.argv; margin = next((float(x[9:]) for x in sys.argv if x.startswith("--margin=")), 0.02)
    names = [x for x in sys.argv[1:] if not x.startswith("--")]
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(6) as pool:
        list(pool.map(lambda f: run(f, margin, write), [os.path.join(DIR, f"mh_{who}_lod{l}.qchar") for who in (kList if names == ["list"] else names) for l in range(3)]))

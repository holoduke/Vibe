# THE MOUNTAINS' GROUND (2026-12-31): one picture, 48 x 48 m, of the photographed cliff walls as they are seen from straight in front - for the steep slopes
# of the mountains themselves, which wear the same rock as the walls that stand on them (shaders/mountain_face.glsl).
#
#   python tools/rocks/mountain_face.py <vibe_texpack.exe> <work folder>        (half a minute; numpy, scipy, Pillow)
#
# The walls' own photographs cannot be laid on a slope: they are peeled off a surface with ledges, and flat on the ground every ledge is a smear. Here the
# walls themselves (assets/cliffs/scans.rockf, bent and ragged by vary_cliffs.py's Bend) are laid over one another on a sheet that goes on at its
# borders, and looked at along its normal: colour (scans_photo.bin) with the dark of the hollows in it, and the scan's normal. Written:
#   assets/cliffs/face_photo.bin    "RKP1" of one picture, the size of the walls': colour round a mean of 0.22 (BC1), normal from the front (BC5)
import io, os, struct, subprocess, sys
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, distance_transform_edt, map_coordinates

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vary_cliffs import DIR, N0, UP, Bend, ease, noise, read_kit

M, S = 48.0, 2048; K = S / M      # metres, texels, texels a metre
# (which wall, seen in its mirror, where its middle lies, its size, how far it stands out, seed of its bend: large ones over the whole sheet, medium ones over their borders)
rng = np.random.default_rng(7)
LAID = [(("scan_l1", "scan_l2", "scan_l3", "scan_l4")[(i + 2 * j) % 4], (i + j) % 2, (i + 0.5 * (j % 2) + 0.16 * rng.uniform(-1, 1)) * M / 2, (j + 0.16 * rng.uniform(-1, 1)) * M / 3, rng.uniform(0.95, 1.2), rng.uniform(-0.8, 0.4), 200 + 10 * j + i)
        for j in range(3) for i in range(2)]
LAID += [(("scan_m1", "scan_m3", "scan_m4", "scan_m5", "scan_m2")[k % 5], k % 2, rng.uniform(0, M), rng.uniform(0, M), rng.uniform(0.9, 1.3), rng.uniform(-0.2, 1.0), 300 + k) for k in range(11)]


def photographs(names):
    """The walls' photographs (colour over its mean, linear) and normals from the front, at full size."""
    b = open(os.path.join(DIR, "scans_photo.bin"), "rb").read(); size, mips, layers, pieces, own = struct.unpack_from("<5I", b, 4)
    side = lambda m: max(size >> m, 4); c1, c5 = sum((side(m) // 4) ** 2 * 8 for m in range(mips)), sum((side(m) // 4) ** 2 * 16 for m in range(mips)); out = {}
    for l, name in names.items():
        o = 24 + c1 * l; head = b"DDS " + struct.pack("<7I", 124, 0x1007, size, size, size * size // 2, 0, 1) + b"\0" * 44 + struct.pack("<2I4s5I", 32, 4, b"DXT1", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
        c = np.asarray(Image.open(io.BytesIO(head + b[o:o + (size // 4) ** 2 * 8])).convert("RGB"), np.float32) / 255.0; c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4) / 0.22
        q = np.frombuffer(b, np.uint8, (size // 4) ** 2 * 16, 24 + c1 * layers + c5 * l).reshape(-1, 2, 8); e = []
        for k in range(2):
            hi, lo = q[:, k, 0].astype(np.float32), q[:, k, 1].astype(np.float32); bits = sum(q[:, k, 2 + i].astype(np.uint64) << np.uint64(8 * i) for i in range(6))
            seven = np.stack([hi, lo] + [((7 - i) * hi + i * lo) / 7 for i in range(1, 7)], 1); five = np.stack([hi, lo] + [((5 - i) * hi + i * lo) / 5 for i in range(1, 5)] + [0 * hi, 0 * hi + 255], 1)
            pal = np.where((hi > lo)[:, None], seven, five); ix = ((bits[:, None] >> (3 * np.arange(16, dtype=np.uint64))[None]) & np.uint64(7)).astype(np.int64)
            e.append((np.take_along_axis(pal, ix, 1) / 255.0).reshape(size // 4, size // 4, 4, 4).transpose(0, 2, 1, 3).reshape(size, size))
        e = (np.stack(e, 2) * 2 - 1) / 0.75; r = (e ** 2).sum(2, keepdims=True); out[name] = (c, np.concatenate([2 * e, 1 - r], 2) / (1 + r))
    return out


def main():
    texpack, work = os.path.abspath(sys.argv[1]), sys.argv[2]; os.makedirs(work, exist_ok=True)
    kit = {P["name"]: P for P in read_kit(os.path.join(DIR, "scans.rockf"))}; order = list(kit); used = sorted({l[0] for l in LAID}, key=order.index); photo = photographs({order.index(n): n for n in used})
    Z = np.full(S * S, -1e9); C = np.zeros((S * S, 3), np.float32); N = np.zeros((S * S, 3), np.float32)
    for name, over, x0, y0, size, out, seed in LAID:
        v, t = kit[name]["lod"][0]; lo, hi = v[:, :3].min(0), v[:, :3].max(0); W, L = hi[0] - lo[0], hi[1] / N0[2]; sx = -1.0 if over else 1.0
        p = Bend(W, L, seed, 0.9)(v[:, :3] * [sx, 1.0, 1.0]); x, y, h = (x0 + size * p[:, 0]) * K, (y0 + size * (0.5 * L - p @ UP)) * K, size * (p @ N0) + out; uv = v[:, 6:8]
        a, b, c = t.T; edge = np.maximum.reduce([np.hypot(x[i] - x[j], y[i] - y[j]) for i, j in ((a, b), (b, c), (c, a))]); steps = np.clip(np.ceil(edge * 1.35), 1, 160).astype(int); keep = h[t].max(1) > -2.5
        for lo_n, hi_n in ((1, 3), (4, 6), (7, 10), (11, 16), (17, 26), (27, 44), (45, 80), (81, 160)):
            q = t[keep & (steps >= lo_n) & (steps <= hi_n)]
            if not len(q): continue
            i, j = np.mgrid[0:hi_n + 1, 0:hi_n + 1]; k = i + j <= hi_n; w1, w2 = i[k] / hi_n, j[k] / hi_n; w0 = 1 - w1 - w2
            for r in range(0, len(q), max(1, 4000000 // len(w0))):
                T = q[r:r + max(1, 4000000 // len(w0))]; at = lambda f: (f[T[:, 0]][:, None] * w0 + f[T[:, 1]][:, None] * w1 + f[T[:, 2]][:, None] * w2).ravel()
                X, Y, H = at(x), at(y), at(h); cell = (np.floor(Y).astype(np.int64) % S) * S + np.floor(X).astype(np.int64) % S
                near = np.where(H >= Z[cell])[0]; cell, H = cell[near], H[near]; np.maximum.at(Z, cell, H); top = H >= Z[cell]; near, cell = near[top], cell[top]
                col, nor = photo[name]; u, w = np.clip((at(uv[:, 0])[near] * col.shape[1]).astype(int), 0, col.shape[1] - 1), np.clip((at(uv[:, 1])[near] * col.shape[0]).astype(int), 0, col.shape[0] - 1)
                C[cell] = col[w, u]; n = nor[w, u].copy(); n[:, 0] *= sx; N[cell] = n
        print("%s at %.0f, %.0f: %.1f %% of the sheet covered" % (name, x0 % M, y0 % M, 100 * (Z > -1e8).mean()), flush=True)
    Z, C, N = Z.reshape(S, S), C.reshape(S, S, 3), N.reshape(S, S, 3); hole = Z < -1e8; tile = lambda a: np.pad(a, [(256, 256), (256, 256)] + [(0, 0)] * (a.ndim - 2), mode="wrap"); cut = lambda a: a[256:-256, 256:-256]
    ix = distance_transform_edt(tile(hole), return_distances=False, return_indices=True); Z, C, N = [cut(tile(a)[ix[0], ix[1]]) for a in (Z, C, N)]
    # the dark of the hollows: how far a place lies under what is round it, on three scales
    dark = np.ones((S, S))
    for r, k in ((0.25, 0.9), (0.8, 0.55), (2.4, 0.22)): dark *= np.exp(-k * np.maximum(gaussian_filter(Z, r * K, mode="wrap") - Z, 0.0) / (r * 2.0))
    # (the photographs' normals know their own wall; where one wall ends over another the sheet's own slope joins in)
    s = gaussian_filter(Z, 0.08 * K, mode="wrap"); gx, gy = (np.roll(s, -1, 1) - np.roll(s, 1, 1)) * K / 2, (np.roll(s, -1, 0) - np.roll(s, 1, 0)) * K / 2; f = np.maximum(np.hypot(gx, gy) / 2.0, 1.0)
    own = np.stack([-gx / f, gy / f, np.ones_like(gx)], 2); own /= np.linalg.norm(own, axis=2, keepdims=True); N = 0.6 * N + 0.4 * own; N[..., 2] = np.maximum(N[..., 2], 0.1); N /= np.linalg.norm(N, axis=2, keepdims=True)
    lum = C.mean(2); slow = gaussian_filter(lum, 5.0 * K, mode="wrap"); C = C / np.maximum(slow, 0.2)[..., None] ** 0.8; g = C.mean(2, keepdims=True); C = g + 0.55 * (C - g)      # (no place of it known again by its brightness from afar; the greens and browns calmer)
    C = C * (0.25 + 0.75 * dark[..., None]); C = C / C.mean((0, 1)) * 0.22; C = np.clip(C, 0, 1); C = np.where(C <= 0.0031308, 12.92 * C, 1.055 * C ** (1 / 2.4) - 0.055)
    e = N[..., :2] / (1 + N[..., 2:]) * 0.75; e3 = np.dstack([0.5 + 0.5 * e, np.ones((S, S))]); body = b""
    for what, a, flag, fmt, block in (("colour", C, "--srgb", 3, 8), ("normal", e3, "--linear", 5, 16)):
        png = os.path.join(work, "face_%s.png" % what); Image.fromarray(np.clip(np.rint(a * 255), 0, 255).astype(np.uint8)).save(png)
        r = subprocess.run([texpack, "--max", str(S), flag, "--force", str(fmt), png, png + ".vtex"], capture_output=True, text=True)
        v = open(png + ".vtex", "rb").read(); magic, w, h, mips, got = struct.unpack_from("<4s4I", v, 0); assert magic == b"VTX1" and w == h == S and got == fmt, (r.stdout, r.stderr)
        o = 48
        for m in range(mips):
            q = max(S >> m, 1); nb = ((q + 3) // 4) ** 2 * block
            if q >= 4: body += v[o:o + nb]
            o += nb
    open(os.path.join(DIR, "face_photo.bin"), "wb").write(b"RKP1" + struct.pack("<5I", S, int(np.log2(S)) - 1, 1, 1, 1) + body); print("face_photo.bin %.1f MB, heights %.1f .. %.1f m" % (len(body) / 1e6, Z.min(), Z.max()))
    sun = np.array([-0.55, 0.60, 0.58]); lit = np.clip(N @ sun, 0, 1)[..., None] * 1.2 + 0.25; Image.fromarray(np.clip(255 * np.clip(C ** 2.2 * lit * 2.2, 0, 1) ** (1 / 2.2), 0, 255).astype(np.uint8)).resize((1200, 1200), Image.LANCZOS).save(os.path.join(work, "face_look.png"))


main()

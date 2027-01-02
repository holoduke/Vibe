"""The strands on the hair cards, made anew into the wardrobe's hair tiles (2027-01-02; docs/systems/characters.md "Strands").

    python tools/character/hair_tiles.py <raw root> [--people=assets/people_mh] [--only=<part of a name>] [--write] [--sheet=<png>]

A groom's own card picture (CardsAtlas_Attribute, 2048) has a dozen to a hundred strands a card, each a texel or two wide. Cooked down to
1024 and spread until no background showed through (make_mh_people.py make_hair_tile), every one of them became a soft worm a
millimetre wide: short hair was bent wire, a lock was cut out of paper, and all its strands had one shade and one direction.

Here the strands drawn in the groom say only where hair is and which way it runs. Along that way fine hairs are grown over the whole lock
(noise smeared along the direction field), so that there is hair between the drawn strands too, and at the sides, the roots and
the tips a lock ends hair by hair.

  colour r  the strand's shade (2 x the hair's colour, mean 0.5): strands on top lighter, those between and the roots darker
         g  a number of its own per strand, 0..1 (people.glsl: how far its cuticle tilts the highlight, and its pigment)
         b  how far out of the lock it lies, 0 deep .. 1 on top
         a  coverage
  normal rg the strand's direction, root to tip, x right / y down the picture
         b  0.4 (not read)
         a  the place from root (0) to tip (1)

The cook took the first card picture in a person's folder for the hair's (make_mh_people.py `hp`), which is the goatee's or the brows' where
there is one: five haircuts lay on a beard's strands or an eyebrow's. A tile is made from the picture of its own name.

Only the cells of hair, beards and moustaches are written; everything else in the atlas stays as it is, texel for texel."""
import glob, json, os, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import torch
import torch.nn.functional as F
from PIL import Image
from scipy.ndimage import gaussian_filter

Image.MAX_IMAGE_PIXELS = None
ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
OPT = dict((a[2:].split("=", 1) + ["1"])[:2] for a in sys.argv[1:] if a.startswith("--"))
RAW = ARGS[0]
PEOPLE = OPT.get("people", "assets/people_mh")
DEV = "cuda" if torch.cuda.is_available() else "cpu"


ALL = [p.replace("\\", "/") for p in glob.glob(f"{RAW}/*/fbx/build/**/*_CardsAtlas_*.png", recursive=True) if "_bak" not in p]


def raw_picture(name, what):
    """a style's own picture, whoever wears it (two exports of a style have the same one)"""
    found = sorted(p for p in ALL if p.endswith(f"/{name}_CardsAtlas_{what}.png"))
    return found[0] if found else None


def smooth(a, s):
    return gaussian_filter(a, s, mode="nearest")


def even(a, mask):
    """a's rank among the values under the mask: 0..1, each as often as any other"""
    v = np.sort(a[mask])
    return np.searchsorted(v, a, side="left").astype(np.float32) / max(len(v), 1) if len(v) else a


def direction(cov):
    """the way the strands run (unit, root to tip = down the picture), out of their edges; where there are none, of those near by"""
    c = smooth(cov, 1.0)
    gy, gx = np.gradient(c)
    j = [0.0, 0.0, 0.0]
    for s, k in ((4.0, 1.0), (14.0, 0.06), (45.0, 0.004)):
        for i, g in enumerate((gx * gx, gy * gy, gx * gy)):
            j[i] = j[i] + k * smooth(g, s)
    ang = 0.5 * np.arctan2(2.0 * j[2], j[0] - j[1]) + 0.5 * np.pi
    dx, dy = np.cos(ang), np.sin(ang)
    f = np.where(dy < 0.0, -1.0, 1.0)
    return (dx * f).astype(np.float32), (dy * f).astype(np.float32)


def along(noise, dx, dy, steps, stride):
    """noise averaged along the direction field, `steps` of `stride` texels both ways (a line integral convolution)"""
    h, w = dx.shape
    d = torch.from_numpy(np.stack([dx, dy])).to(DEV)[None]
    n = torch.from_numpy(noise.astype(np.float32)).to(DEV)[None, None]
    ys, xs = torch.meshgrid(torch.arange(h, device=DEV, dtype=torch.float32), torch.arange(w, device=DEV, dtype=torch.float32), indexing="ij")
    start = torch.stack([xs, ys], -1)[None]
    size = torch.tensor([w, h], device=DEV, dtype=torch.float32)
    take = lambda t, p, mode: F.grid_sample(t, (p + 0.5) / size * 2.0 - 1.0, mode=mode, padding_mode="border", align_corners=False)
    total = take(n, start, "bilinear") * 1.0
    weight = 1.0
    for way in (1.0, -1.0):
        p = start.clone()
        last = take(d, p, "nearest").permute(0, 2, 3, 1) * way
        for i in range(steps):
            p = p + last * stride
            v = take(d, p, "nearest").permute(0, 2, 3, 1)
            last = torch.where((v * last).sum(-1, keepdim=True) < 0.0, -v, v)
            k = 0.5 + 0.5 * np.cos(np.pi * (i + 1) / (steps + 1))
            total = total + take(n, p, "bilinear") * k
            weight += k
    return (total[0, 0] / weight).cpu().numpy()


def bands(cov):
    """root to tip where the groom has no picture of it: each run of rows with hair in a column, 0 at its top"""
    occ = smooth(cov, (3.0, 6.0)) > 0.004
    t = np.zeros(cov.shape, np.float32)
    top = np.zeros(cov.shape[1], np.int64); inside = np.zeros(cov.shape[1], bool)
    for y in range(cov.shape[0] + 1):
        row = occ[y] if y < cov.shape[0] else np.zeros(cov.shape[1], bool)
        for x in np.where(row & ~inside)[0]: top[x] = y
        for x in np.where(~row & inside)[0]: t[top[x]:y, x] = np.linspace(0.0, 1.0, y - top[x])
        inside = row
    return t


def half(a):
    h, w = a.shape[0] // 2, a.shape[1] // 2
    return a[:h * 2, :w * 2].reshape(h, 2, w, 2, -1).mean((1, 3))


def srgb(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.power(np.maximum(x, 1e-9), 1 / 2.4) - 0.055)


def tile(name, size, kind, path):
    a = np.asarray(Image.open(path).convert("RGBA"), np.float32) / 255.0
    cov = a[..., 0]
    h, w = cov.shape
    k = w / 2048.0                                                  # (sizes below are texels of a 2048 picture)
    thin = k * max(w / size / 2.0, 1.0) ** 0.8                       # (a hair's width goes by the texels of the tile it ends up in)
    rng = np.random.default_rng(sum(map(ord, name)))
    dx, dy = direction(cov)
    # where hair is: the drawn strands spread over what lies between them. Measured against the most there is near by, so that a card drawn
    # with few strands is a lock as well
    spread = {"hair": 7.0, "beard": 4.0, "brow": 2.5}[kind] * k
    near_ = smooth(cov, spread)
    most = smooth(torch.nn.functional.max_pool2d(torch.from_numpy(near_)[None, None], int(31 * k) | 1, 1, int(31 * k) // 2)[0, 0].numpy(), 8.0 * k)
    lock = np.clip(near_ / np.maximum(most, 0.012) * 1.45, 0.0, 1.0) * np.clip(most / 0.02, 0.0, 1.0)
    mask = lock > 0.05
    # the hairs: three widths of noise smeared along the way they run
    def hairs(width, steps, stride):
        n = smooth(rng.standard_normal((h, w)), width) if width > 0.0 else rng.standard_normal((h, w))
        return even(along(along(n, dx, dy, steps, stride), dx, dy, steps // 2, stride), mask)
    fine = hairs(0.55 * thin, int(56 * k), 1.5)
    own = hairs(0.70 * thin, int(56 * k), 1.5)
    wisp = hairs(3.5 * k, int(60 * k), 2.0)
    fine = even(0.78 * fine + 0.22 * wisp + 0.25 * smooth(cov, 0.6 * thin), mask)            # (strands lie in wisps; those the groom drew are on top)
    tp = raw_picture(name, "Tangent")
    if tp:
        t = np.asarray(Image.open(tp).convert("RGBA").resize((w, h), Image.BICUBIC), np.float32)[..., 3] / 255.0
        lo, hi = np.percentile(t[mask], [1.0, 99.0]) if mask.any() else (0.0, 1.0)
        t = np.clip((smooth(t, 3.0 * k) - lo) / max(hi - lo, 1e-3), 0.0, 1.0)
    else:
        t = smooth(bands(cov), 2.0 * k)
    # coverage: whole in the middle of a lock, hair by hair at its sides; every hair begins and ends at a place of its own
    full, loose = {"hair": (1.30, 0.95), "beard": (1.05, 1.10), "brow": (0.95, 1.15)}[kind]
    alpha = np.clip(lock * full + (fine - 0.55) * loose, 0.0, 1.0) * np.clip((lock - 0.06) / 0.16, 0.0, 1.0)
    tip = np.clip((1.02 - t - 0.26 * own ** 1.5) / 0.07, 0.0, 1.0)
    alpha *= 0.12 + 0.88 * tip
    if kind == "hair":
        alpha *= np.clip((t - 0.11 * (1.0 - fine)) / 0.05, 0.0, 1.0) * 0.55 + 0.45 * np.clip(t / 0.10, 0.0, 1.0)
    alpha = np.maximum(alpha, smooth(cov, 0.5 * thin) * (0.85 if kind == "hair" else 0.6))
    # shade: the strands on top lit, those between them in their shadow, the roots darkest and the tips worn a little lighter
    shade = (0.44 + 0.98 * fine ** 1.2) * (0.80 + 0.40 * wisp) * (0.58 + 0.42 * np.clip(t / 0.30, 0.0, 1.0)) * (1.0 + 0.14 * np.clip((t - 0.6) / 0.4, 0.0, 1.0))
    shade *= 0.5 / max((shade * alpha).sum() / max(alpha.sum(), 1e-6), 1e-6)
    top = np.clip(0.55 * fine + 0.45 * wisp, 0.0, 1.0)
    c = np.stack([shade, own, top, alpha], -1)
    ddx, ddy = smooth(dx, 1.5 * k), smooth(dy, 1.5 * k)
    l = np.maximum(np.hypot(ddx, ddy), 1e-6)
    n = np.stack([0.5 + 0.5 * ddx / l, 0.5 + 0.5 * ddy / l, np.full((h, w), 0.4, np.float32), t], -1)
    while c.shape[0] > size:                                      # (the strand's numbers by how much of it is there: a gap has none)
        m = c[..., 3:4] + 0.02
        c = np.concatenate([half(c[..., :3] * m) / half(m), half(c[..., 3:4])], -1)
    while n.shape[0] > size // 2:
        n = half(n)
    # (where no hair is, nor near it, one even value: the picture packs into half the size)
    empty = smooth(torch.nn.functional.max_pool2d(torch.from_numpy(c[..., 3])[None, None], 9, 1, 4)[0, 0].numpy(), 2.0)[..., None] < 0.004
    c[..., :3] = np.where(empty, 0.5, c[..., :3])
    c[..., :3] = srgb(c[..., :3])
    return (np.clip(c, 0, 1) * 255.0 + 0.5).astype(np.uint8), (np.clip(n, 0, 1) * 255.0 + 0.5).astype(np.uint8)


def made(job):
    key, size, kind, path = job
    return key, *tile(key.split("_", 1)[1], size, kind, path)


if __name__ == "__main__":
    cells = json.load(open(f"{RAW}/_tiles/wardrobe.json"))["cells"]
    pc, pn = (os.path.join(PEOPLE, f"mh_wardrobe_{x}.png") for x in "cn")
    C, N = np.array(Image.open(pc)), np.array(Image.open(pn))
    by = C.shape[1] // N.shape[1]
    jobs, shown = [], []
    for key, (x, y, w, h) in sorted(cells.items()):
        kind = {"hair": "hair", "fhair": "beard", "brow": "brow"}.get(key.split("_", 1)[0])
        if not kind or not any(o in key for o in OPT.get("only", "").split(",")):
            continue
        path = raw_picture(key.split("_", 1)[1], "Attribute")
        if path:
            jobs.append((key, w, kind, path))
        else:
            print(f"{key}: no card picture, left as it is")
    with ProcessPoolExecutor(min(int(OPT.get("jobs", "4")), max(len(jobs), 1))) as pool:
        for key, c, n in pool.map(made, jobs):
            x, y, w, h = cells[key]
            old = C[y:y + h, x:x + w].copy()
            print(f"{key:28s} covered {np.mean(old[..., 3] > 127):.3f} -> {np.mean(c[..., 3] > 127):.3f}", flush=True)
            C[y:y + h, x:x + w] = c
            N[y // by:(y + h) // by, x // by:(x + w) // by] = n
            if len(shown) < 6:
                shown.append(np.concatenate([old[:512, :512, 3], c[:512, :512, 3], c[:512, :512, 0], c[:512, :512, 1]], 1))
    if "sheet" in OPT and shown:
        Image.fromarray(np.concatenate(shown, 0)).save(OPT["sheet"])
    if "write" in OPT:
        Image.fromarray(C).save(pc); Image.fromarray(N).save(pn)
        print("written")

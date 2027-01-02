"""WHERE HAIR GROWS ON A HEAD (2027-01-02; docs/systems/characters.md "Hair on the skin"): assets/people_mh/heads.map

    python tools/character/head_maps.py [<cooked dir>] [--sheet=<png>]

Hair is cards with strands on them. Between a beard's cards the bare cheek shone through; over the forehead the opposite: every cast
head has hair painted on its skin up to a hairline of its own, and under another's haircut (and under many a one's own) that paint came
out from the cards as a strip of strokes or dots. All heads have the same picture layout, so a place on one is known on every other.
And seven men have a stubble painted on that is square below, with grains as big as peas.
Four kinds of map, each a small picture over a box of the head's:
  0  a beard: the share of the skin its cards cover (round a full one a day's growth); "-stubble": a day's growth alone, where beards grow
  1  a haircut: the same on the scalp
  2  a skin: where its picture has hair painted on the scalp
  3  a skin: where its picture has a stubble painted on the chin (only who has one)
cube_skin.vert reads them per vertex; people.glsl takes the paint off where it is, and lays the hair's colour where the hair worn grows.

File: "HDM1", u32 maps, nx, ny, float box_beard[4], box_scalp[4] (u0 v0 u1 v1); per map char[24] name, u32 kind; then maps x ny x nx bytes.
The boxes stand in shaders/face_mix.glsl as well."""
import glob, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, maximum_filter, zoom
from scipy.spatial import cKDTree

Image.MAX_IMAGE_PIXELS = None
argv = [a for a in sys.argv[1:] if not a.startswith("--")]
SHEET = next((a[8:] for a in sys.argv[1:] if a.startswith("--sheet=")), None)
DIR = argv[0] if argv else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "people_mh")
NX, NY = 96, 64
CHIN, SCALP = (0.04, 0.34, 0.46, 0.90), (0.00, 0.00, 0.50, 0.40)
GRAINY = 1.7                     # (a painted chin's grain against the cheek's)
REACH = (0.010, 0.012)           # metres: a strand further from the skin than this shades it no more (a beard, hair)
rng = np.random.default_rng(7)


def qchar(path):
    b = open(path, "rb").read()
    nb, nv, ni = struct.unpack("<III", b[4:16])
    o = 16 + nb * 60
    v = np.frombuffer(b, np.uint8, nv * 40, o).reshape(nv, 40)[:, :32].copy().view(np.float32).reshape(nv, 8)
    return v, np.frombuffer(b, np.uint32, ni, o + nv * 40).reshape(-1, 3)


def scatter(v, tri, n):
    """n places on the triangles, evenly over their surface: place, picture, and the surface one of them stands for"""
    a, b, c = (v[tri[:, k]] for k in range(3))
    area = 0.5 * np.linalg.norm(np.cross(b[:, :3] - a[:, :3], c[:, :3] - a[:, :3]), axis=1)
    t = rng.choice(len(tri), n, p=area / area.sum())
    r = rng.random((n, 2)); r[r.sum(1) > 1] = 1 - r[r.sum(1) > 1]
    s = a[t] + (b[t] - a[t]) * r[:, :1] + (c[t] - a[t]) * r[:, 1:]
    return s[:, :3], s[:, 6:8], area.sum() / n


def cells(box, uv, w=None):
    x = np.floor((uv[:, 0] - box[0]) / (box[2] - box[0]) * NX).astype(int); y = np.floor((uv[:, 1] - box[1]) / (box[3] - box[1]) * NY).astype(int)
    ok = (x >= 0) & (x < NX) & (y >= 0) & (y < NY)
    return np.bincount((y * NX + x)[ok], weights=None if w is None else w[ok], minlength=NX * NY).reshape(NY, NX).astype(float)


def grown(box, reach, h, tri, near, skin, suv, each, atlas):
    """the share of the skin that the cards `tri` cover, over the box"""
    p, uv, share = scatter(h, tri, 500000)
    u, part = np.mod(uv[:, 0], 4.0), np.floor(uv[:, 0] / 4)
    a = np.where(part == 20, atlas[np.clip((uv[:, 1] * 8192).astype(int), 0, atlas.shape[0] - 1), np.clip((u * 8192).astype(int), 0, 8191)] / 255.0, 1.0)      # (v counts in the atlas' width; a braid is solid)
    d, i = near.query(p, workers=-1, distance_upper_bound=reach)
    ok = np.isfinite(d)
    got = cells(box, suv[i[ok]], np.clip(a[ok] * 1.2, 0, 1) * np.clip(1.5 - 1.5 * d[ok] / reach, 0, 1) * share)
    have = cells(box, suv) * each
    have, got = gaussian_filter(have, 0.9), gaussian_filter(got, 0.9)
    return np.where(have > 1e-9, 1.0 - np.exp(-1.6 * got / np.maximum(have, 1e-9)), 0.0)


def hairlines(roots):
    """from the brows up, the row where each haircut's hair starts to lie ON the skin, every column of the map: a fringe hangs off it, 4 - 10 mm"""
    line = {}
    for n, m in roots.items():
        m = gaussian_filter(m, (1.0, 1.8))
        hit = m[::-1] > 0.30
        line[n] = np.where(hit.any(0), NY - 1 - hit.argmax(0), 0).astype(float)
    usual = np.median(list(line.values()), 0); usual = 0.5 * (usual + usual[::-1])
    return {n: gaussian_filter(np.clip(l, usual - 9, usual + 5), 1.6) for n, l in line.items()}, usual      # (a curl that touches the brow, a parting: not further than that from the usual line)


def painted(tile):
    """how much hair is painted at each place of the scalp: how far the colour has gone from the forehead's to the crown's"""
    lin = np.power(tile.astype(np.float32) / 255.0, 2.2)
    S, H = (np.median(lin[int(v0 * 1024):int(v1 * 1024), int(u0 * 2048):int(u1 * 2048)].reshape(-1, 3), 0) for (u0, v0, u1, v1) in ((0.20, 0.235, 0.30, 0.275), (0.15, 0.06, 0.35, 0.13)))
    way = S - H
    if np.linalg.norm(way) < 0.02:
        return np.zeros((NY, NX))
    m = np.clip(((S - lin) @ way) / (way @ way), 0, 1)
    m = gaussian_filter(m, 5.0)[:int(SCALP[3] * 1024)]
    m = zoom(m, (NY / m.shape[0], NX / m.shape[1]), order=1)
    yy, xx = np.mgrid[0:NY, 0:NX]; u = SCALP[0] + (xx + 0.5) / NX * (SCALP[2] - SCALP[0]); v = SCALP[1] + (yy + 0.5) / NY * (SCALP[3] - SCALP[1])
    end = np.interp(np.abs(u - 0.25), [0.0, 0.13, 0.165, 0.25], [0.245, 0.255, 0.33, 0.36])      # (below: brows, eyes, ears)
    m = np.clip((m - 0.18) / 0.35, 0, 1) * (v < end)
    return gaussian_filter(maximum_filter(m, (5, 7)), 0.8) * (v < end + 0.02)      # (and the loose strokes round it)


PLAIN = "finn"                   # a chin with nothing painted on it: its picture, in the colour of his own cheek, goes where a stubble is taken off (people.glsl kPlainChin: his tile)


def chin_paint(tiles, of):
    """who has a stubble painted on, and where (they all have it at the same place): darker and grainier than the plain chin"""
    lin = lambda i: np.power(np.asarray(tiles.crop((i % 4 * 2048, i // 4 * 1024, i % 4 * 2048 + 1024, i // 4 * 1024 + 1024)))[..., :3].astype(np.float32) / 255.0, 2.2)
    cheek = lambda a: np.median(a[375:425, 290:380].reshape(-1, 3), 0)
    lum = np.array([0.2126, 0.7152, 0.0722], np.float32)
    plain = lin(of[PLAIN]); plain = plain / cheek(plain)
    grain = {}
    for n, i in of.items():
        a = lin(i); a = a / cheek(a)
        g = a @ lum; g = np.abs(g - gaussian_filter(g, 2.0))
        grain[n] = (float(g[680:760, 440:580].mean() / g[375:425, 290:380].mean()), a @ lum)
    who = [n for n, (g, _) in grain.items() if g > GRAINY]
    print("painted chins:", ", ".join(f"{n} {grain[n][0]:.1f}" for n in who), "| the next", max(((g, n) for n, (g, _) in grain.items() if n not in who)))
    most = sorted(who, key=lambda n: -grain[n][0])[:3]      # (the three that show it best: where all of them are darker than the plain one)
    dark = np.min([gaussian_filter(np.clip(1.0 - grain[n][1] / (plain @ lum), 0, 1), 6.0) for n in most], 0)
    x0, y0, x1, y1 = (int(c * k) for c, k in zip(CHIN, (2048, 1024, 2048, 1024)))
    m = zoom(dark[y0:y1, x0:x1], (NY / (y1 - y0), NX / (x1 - x0)), order=1)
    m = np.clip((m - 0.10) / 0.12, 0, 1); m = np.maximum(m, m[:, ::-1])
    yy, xx = np.mgrid[-4:5, -4:5]                        # (1.5 - 2 cm further on: its loose dots)
    lips = np.zeros_like(m); lips[int((0.545 - CHIN[1]) / 0.56 * NY):int((0.60 - CHIN[1]) / 0.56 * NY), int((0.212 - CHIN[0]) / 0.42 * NX):int((0.288 - CHIN[0]) / 0.42 * NX) + 1] = 1
    return who, gaussian_filter(np.maximum(maximum_filter(m, footprint=xx * xx + yy * yy <= 17), lips), 0.9)


def main():
    out = []
    atlas = np.asarray(Image.open(os.path.join(DIR, "mh_wardrobe_c.png")))[..., 3]
    tiles = Image.open(os.path.join(DIR, "mh_skin_c.png"))
    done, of = set(), {}
    for line in open(os.path.join(DIR, "cast.txt")):
        f = line.split()
        if len(f) >= 4 and f[0] == "mh" and f[3] not in done:
            done.add(f[3]); i = of[f[2]] = int(f[3])
            out.append((f[2], 2, painted(np.asarray(tiles.crop((i % 4 * 2048, i // 4 * 1024, i % 4 * 2048 + 1024, i // 4 * 1024 + 1024)))[..., :3])))
    zone = np.clip(gaussian_filter(maximum_filter(np.max([m for _, _, m in out], 0), 3), 1.0) * 1.3, 0, 1)      # (where hair of the head can grow at all: a fringe's shade is not painted on the brow)
    roots = {}
    for p in sorted(glob.glob(os.path.join(DIR, "mh_*_hair_lod0.qchar"))):
        name = os.path.basename(p)[3:-len("_hair_lod0.qchar")]
        if not os.path.exists(os.path.join(DIR, f"mh_{name}_head_lod0.qchar")):
            continue                                     # (an outfit's own hair file)
        h, ht = qchar(p)
        s, st = qchar(os.path.join(DIR, f"mh_{name}_head_lod0.qchar"))
        st = st[(np.floor(s[st][:, :, 6] / 4) == 16).all(1)]
        skin, suv, each = scatter(s, st, 400000)
        suv[:, 0] -= 64.0
        near = cKDTree(skin)
        q = p.replace(".qchar", ".qfb")
        first = struct.unpack("<8I", open(q, "rb").read(32))[3] if os.path.exists(q) else len(h)
        for kind, tri in ((0, ht[ht.min(1) >= first]), (1, ht[ht.max(1) < first])):
            if len(tri):
                m = grown((CHIN, SCALP)[kind], REACH[kind], h, tri, near, skin, suv, each, atlas)
                if kind:                             # (behind the hairline hair may stand off the head - a bun, a quiff's root, braids: still no bare scalp under it)
                    far = grown(SCALP, 0.05, h, tri, near, skin, suv, each, atlas)
                    behind = np.maximum.accumulate((m > 0.5)[::-1], 0)[::-1]
                    m = np.maximum(m, gaussian_filter(far * behind, 0.7))
                    roots[name] = grown(SCALP, 0.003, h, tri, near, skin, suv, each, atlas)
                out.append((name, kind, m * zone if kind else m))
    # (2027-01-02: and no further down than the haircut's own hairline: under a fringe the whole forehead was brown down to a step above the brows)
    lines, usual = hairlines(roots)
    row, col = np.mgrid[0:NY, 0:NX]; face = np.clip((0.115 - np.abs(SCALP[0] + (col + 0.5) / NX * (SCALP[2] - SCALP[0]) - 0.25)) / 0.02, 0, 1)
    out = [(n, k, m * (1 - face * np.clip((row - lines[n][None]) / 2.5 + 0.2, 0, 1)) if k == 1 else m) for n, k, m in out]
    print("hairline, rows from the crown:", usual[20:76:8].round(0).tolist())
    who, zone = chin_paint(tiles, of)
    glsl = open(os.path.join(DIR, "..", "..", "shaders", "people.glsl"), encoding="utf-8").read()
    assert f"kPlainChin = {of[PLAIN]};" in glsl, f"shaders/people.glsl: kPlainChin must be {of[PLAIN]}, {PLAIN}'s tile"
    out += [(n, 3, zone) for n in who]
    # (a day's growth: where the full beards and the moustaches of the cast grow, thin at its edges)
    beards = {n: m for n, k, m in out if k == 0}
    day = np.maximum(np.mean([beards[n] for n in beards if (beards[n] > 0.5).mean() > 0.12], 0), 0.9 * gaussian_filter(np.max([beards[n] for n in ("theo", "orlando")], 0), 1.5))
    day = np.clip(gaussian_filter(maximum_filter(np.maximum(day, day[:, ::-1]), 3), 2.0) * 1.1, 0, 1)
    yy, xx = np.mgrid[0:NY, 0:NX]; u = CHIN[0] + (xx + 0.5) / NX * (CHIN[2] - CHIN[0]); v = CHIN[1] + (yy + 0.5) / NY * (CHIN[3] - CHIN[1])
    day *= np.clip((np.hypot((u - 0.25) / 0.042, (v - 0.572) / 0.030) - 0.85) / 0.35, 0, 1)      # (not on the lips)
    out = [(n, k, np.maximum(m, 0.45 * day) if k == 0 and (m > 0.5).mean() > 0.045 else m) for n, k, m in out] + [("-stubble", 0, 0.80 * day)]
    with open(os.path.join(DIR, "heads.map"), "wb") as f:
        f.write(b"HDM1" + struct.pack("<3I8f", len(out), NX, NY, *CHIN, *SCALP))
        for n, k, _ in out:
            f.write(n.encode().ljust(24, b"\0") + struct.pack("<I", k))
        for _, _, m in out:
            f.write((np.clip(m, 0, 1) * 255 + 0.5).astype(np.uint8).tobytes())
    print(f"{sum(k == 0 for _, k, _ in out)} beards, {sum(k == 1 for _, k, _ in out)} haircuts, {sum(k == 2 for _, k, _ in out)} skins, {sum(k == 3 for _, k, _ in out)} painted chins")
    if SHEET:
        W = 14
        im = Image.new("L", (W * (NX + 4), (len(out) + W - 1) // W * (NY + 14))); d = ImageDraw.Draw(im)
        for i, (n, k, m) in enumerate(out):
            x, y = i % W * (NX + 4), i // W * (NY + 14)
            im.paste(Image.fromarray((np.clip(m, 0, 1) * 255).astype(np.uint8)), (x, y + 12)); d.text((x, y), f"{'bhsc'[k]} {n}", fill=255)
        im.save(SHEET)


main()

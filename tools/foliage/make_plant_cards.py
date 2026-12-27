"""THE PLANT CARDS: leaves and flowers photographed from real plants, cut out and packed into one picture.

  python -I tools/foliage/make_plant_cards.py <folder with the scans>

The scans are Poly Haven's plants (polyhaven.com, CC0), one folder an asset as its glTF download lays it out:
<asset>/<asset>.gltf + .bin, <asset>/textures/<asset>_diff_1k.jpg and <asset>_alpha_1k.png.

Writes  assets/foliage/plant_cards.png   1024 x 1024 RGBA: the right half of texture slot 18 (world_textures.cpp)
        src/engine/plant_cards.h         where each card lies and its outline, for the meshes (scatter_photo_meshes.inl)
        shaders/plant_cards_cut.glsl     the cut that keeps a mip's cover (scatter.frag)

A scan's picture has stretched filling between its leaves that its alpha map calls solid: only what the model's own
triangles use is taken (its UVs are drawn as the mask), and of that the one connected piece round the leaf's middle.
A LEAF is turned upright (foot at the bottom, tip at the top) by its two ends; a FLOWER keeps its middle in the middle.
"""
import json, math, struct, sys, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SRC = sys.argv[1]
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
N = 1024            # the scans' size and the picture's
SIZE = 0.90          # texels: all cards together
G = 1024 / 640.0    # the points below were read off a 640 px picture

def scan(asset):
    d = os.path.join(SRC, asset)
    rgb = np.asarray(Image.open(f'{d}/textures/{asset}_diff_1k.jpg').convert('RGB').resize((N, N)), np.float32) / 255
    al = np.asarray(Image.open(f'{d}/textures/{asset}_alpha_1k.png').convert('L').resize((N, N)), np.float32) / 255
    g = json.load(open(f'{d}/{asset}.gltf', encoding='utf8'))
    blob = open(f'{d}/{g["buffers"][0]["uri"]}', 'rb').read()
    S = 2
    im = Image.new('L', (N * S, N * S), 0)
    dr = ImageDraw.Draw(im)
    def acc(i):
        a = g['accessors'][i]; bv = g['bufferViews'][a['bufferView']]
        o = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        t = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}[a['componentType']]
        k = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
        assert bv.get('byteStride', 0) in (0, np.dtype(t).itemsize * k)
        return np.frombuffer(blob, t, a['count'] * k, o).reshape(-1, k)
    for m in g['meshes']:
        for p in m['primitives']:
            uv = acc(p['attributes']['TEXCOORD_0']) * (N * S); ix = acc(p['indices']).reshape(-1, 3)
            for t in ix:
                dr.polygon([tuple(uv[k]) for k in t], fill=255, outline=255)
    used = np.asarray(im.resize((N, N), Image.BOX), np.float32) / 255
    return rgb, al * np.clip(used * 1.5, 0, 1), al

def piece(mask, seeds):
    """the connected piece(s) of mask > 0.3 the seeds lie in"""
    from collections import deque
    ok = mask > 0.3; out = np.zeros_like(ok)
    for sx, sy in seeds:
        x, y = int(sx), int(sy)
        if not ok[y, x]:       # the nearest solid texel
            ys, xs = np.nonzero(ok[max(y-20, 0):y+21, max(x-20, 0):x+21])
            if len(xs) == 0: continue
            k = np.argmin((xs - 20)**2 + (ys - 20)**2); x, y = xs[k] + max(x-20, 0), ys[k] + max(y-20, 0)
        q = deque([(x, y)]); out[y, x] = True
        while q:
            x, y = q.popleft()
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                a, b = x + dx, y + dy
                if 0 <= a < N and 0 <= b < N and ok[b, a] and not out[b, a]: out[b, a] = True; q.append((a, b))
    grown = np.asarray(Image.fromarray((out * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3))) > 0
    return mask * grown

def box(x, r):
    """a box blur of a picture of floats, 2 r + 1 texels wide"""
    for ax in (0, 1):
        q = np.pad(x, [(r + 1, r) if k == ax else (0, 0) for k in (0, 1)], 'edge').cumsum(ax, dtype=np.float64)
        n = x.shape[ax]; x = (np.take(q, np.arange(2*r+1, n+2*r+1), ax) - np.take(q, np.arange(0, n), ax)) / (2*r + 1)
    return x.astype(np.float32)

def cropped(rgb, m, s):
    """colour carried out and both filtered for the reduction s - worked out round the piece only"""
    ys, xs = np.nonzero(m > 0.05); q = 40
    y0, y1, x0, x1 = max(ys.min() - q, 0), min(ys.max() + q, N), max(xs.min() - q, 0), min(xs.max() + q, N)
    c = np.zeros_like(rgb); a = np.zeros_like(m); sl = (slice(y0, y1), slice(x0, x1))
    c[sl] = shrink(pad_colour(rgb[sl], m[sl]), s); a[sl] = shrink(m[sl], s)
    return c, a

def pad_colour(rgb, a):
    """the leaf's own colour carried out over its edge, so that no mip mixes the scan's black in"""
    inner = np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(3)), np.float32) / 255
    w = np.clip((inner - 0.6) / 0.3, 0, 1) + 1e-3 * np.clip((a - 0.6) / 0.3, 0, 1)      # (the scans' outermost texels are dark: only where nothing else is)
    acc = rgb * w[..., None]; ws = w.copy(); out = acc.copy(); have = ws.copy()
    for r in (2, 4, 8, 16, 32, 64, 128):
        def blur(x): return box(x, r)
        b = np.stack([blur(acc[..., k]) for k in range(3)], -1); bw = blur(ws)
        c = b / np.maximum(bw, 1e-6)[..., None]
        fill = np.clip(bw * 400, 0, 1) * (1 - np.clip(have, 0, 1))
        out = out + c * fill[..., None]; have = have + fill
    return np.where(have[..., None] > 1e-4, out / np.maximum(have, 1e-4)[..., None], 0)

def bilinear(img, x, y):
    x = np.clip(x, 0, N - 1.001); y = np.clip(y, 0, N - 1.001)
    x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int); fx = x - x0; fy = y - y0
    if img.ndim == 3: fx = fx[..., None]; fy = fy[..., None]
    return (img[y0, x0] * (1-fx) + img[y0, x0+1] * fx) * (1-fy) + (img[y0+1, x0] * (1-fx) + img[y0+1, x0+1] * fx) * fy

def shrink(img, s):          # area filter before a strong reduction
    return img if s <= 1.2 else np.asarray(Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(float(0.35 * s))), np.float32) / 255

SC = {}
def get(asset):
    if asset not in SC: SC[asset] = scan(asset)
    return SC[asset]

def leaf(asset, foot, tip, length, seeds=None, raw=False):
    length = int(length * SIZE)
    """upright: foot at the bottom middle, tip at the top middle; `length` texels foot to tip; `raw`: a part the model does not use"""
    rgb, al = get(asset)[0], get(asset)[2 if raw else 1]
    f = np.array(foot, float) * G; t = np.array(tip, float) * G
    seeds = [(p[0] * G, p[1] * G) for p in (seeds or [((foot[0] + tip[0]) / 2, (foot[1] + tip[1]) / 2)])]
    m = piece(al, seeds)
    ys, xs = np.nonzero(m > 0.3)
    ax = (t - f); L = np.hypot(*ax); ax /= L; sd = np.array([-ax[1], ax[0]])
    half = np.abs((xs - f[0]) * sd[0] + (ys - f[1]) * sd[1]).max() + 3
    s = L / length; W = int(math.ceil(2 * half / s)); H = int(length)
    c, m2 = cropped(rgb, m, s)
    v, u = np.mgrid[0:H, 0:W]
    a = (H - 0.5 - v) * s * 1.02 - 0.01 * L; b = (u + 0.5 - W / 2) * s
    x = f[0] + ax[0] * a + sd[0] * b; y = f[1] + ax[1] * a + sd[1] * b
    return np.dstack([bilinear(c, x, y), bilinear(m2, x, y)])

def disc(asset, mid, r, size, seeds=None, gap=0.0, turn=0.0, raw=False):
    size = int(size * SIZE)
    """a flower or a trefoil from above: its middle in the middle; `gap`: a hole at the middle that is closed up"""
    rgb, al = get(asset)[0], get(asset)[2 if raw else 1]
    cx, cy = mid[0] * G, mid[1] * G; R = r * G
    m = piece(al, [(p[0] * G, p[1] * G) for p in (seeds or [mid])])
    s = 2 * R / size; c, m2 = cropped(rgb, m, s)
    v, u = np.mgrid[0:size, 0:size]
    dx = (u + 0.5 - size / 2) * s; dy = (v + 0.5 - size / 2) * s
    if gap > 0:
        d = np.hypot(dx, dy) + 1e-6; k = (gap * G + d * (R - gap * G) / R) / d; dx, dy = dx * k, dy * k
    ca, sa = math.cos(turn), math.sin(turn)
    x = cx + dx * ca - dy * sa; y = cy + dx * sa + dy * ca
    return np.dstack([bilinear(c, x, y), bilinear(m2, x, y) * np.clip((1.0 - np.hypot(dx, dy) / R) * 30, 0, 1)])

def white_daisy(c):
    """the scan's orange petals white, the dark ring gone: an ox-eye daisy, a mayweed"""
    rgb = c[..., :3]; lum = rgb @ np.array([0.30, 0.59, 0.11]); n = c.shape[0]
    sat = rgb.max(-1) - rgb.min(-1)
    petal = np.clip((sat - 0.25) / 0.25, 0, 1)
    if c.shape[0] == c.shape[1]:
        v, u = np.mgrid[0:n, 0:n]; r = np.hypot(u + 0.5 - n/2, v + 0.5 - n/2) / (n / 2)
    else: r = np.ones(lum.shape)
    wl = np.clip(0.52 + 0.62 * lum, 0, 0.95)
    w = wl[..., None] * np.array([1.0, 0.99, 0.95])
    core = np.clip((0.30 - r) / 0.04, 0, 1)
    if c.shape[0] == c.shape[1]: petal = np.clip((r - 0.24) / 0.05, 0, 1) * np.maximum(petal, 0.85)
    out = rgb * (1 - petal[..., None]) + w * petal[..., None]
    rng = np.random.default_rng(3); grain = np.asarray(Image.fromarray((rng.random((n, c.shape[1])) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.1)), np.float32) / 255
    yel = np.stack([0.88 + 0 * grain, 0.62 + 0.0 * grain, 0.05 + 0 * grain], -1) * (0.45 + 1.1 * grain[..., None]) * (0.72 + 0.5 * np.clip(r / 0.27, 0, 1))[..., None]
    out = out * (1 - core[..., None]) + np.clip(yel, 0, 0.95) * core[..., None]
    a = np.maximum(c[..., 3], core)
    return np.dstack([out, a])

def straw(c):
    """a grass's seed head: thinner than the scan's texels, so its own shades on a straw colour, and a little stouter"""
    lum = c[..., :3] @ np.array([0.30, 0.59, 0.11]); a = np.clip(box(c[..., 3], 1) * 1.9, 0, 1)
    m = (lum * c[..., 3]).sum() / max(c[..., 3].sum(), 1e-3); k = np.clip(0.62 + 0.38 * box(lum, 1) / m, 0.55, 1.35)
    return np.dstack([np.array([0.66, 0.57, 0.38]) * k[..., None], a])

def over(dst, src, x, y, scale, ang, shade=1.0):
    """src pasted into dst (premultiplied over), middle at x, y"""
    h, w = src.shape[:2]; im = Image.fromarray((np.clip(np.dstack([np.clip(src[..., :3] * shade, 0, 1), src[..., 3]]), 0, 1) * 255).astype(np.uint8), 'RGBA')
    im = im.resize((max(2, int(w * scale)), max(2, int(h * scale))), Image.LANCZOS).rotate(ang, expand=True, resample=Image.BICUBIC)
    dst.alpha_composite(im, (int(round(x - im.width / 2)), int(round(y - im.height / 2)))) if x - im.width/2 >= 0 and y - im.height/2 >= 0 else None

def raceme(fl, bud, W, H, seed, n, stem=(96, 118, 44)):
    """a spike of small yellow flowers with their buds at the top (charlock, rape): the photographed blossoms set round a stem"""
    rng = np.random.default_rng(seed); S = 2
    im = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    top, foot = 0.07 * H * S, H * S * 0.995; cx = W * S / 2
    d.line([(cx, foot), (cx + 1, top)], fill=stem + (255,), width=int(0.022 * W * S) + 1)
    items = []
    for k in range(n):
        f = (k + rng.random()) / n                       # 0 the top .. 1 the foot of the head
        spread = (0.07 + 0.31 * f ** 0.6) * W * S; y = top + f * 0.70 * H * S
        x = cx + spread * math.sin(k * 2.39996) * (0.75 + 0.4 * rng.random())
        items.append((f, x, y + 0.03 * H * S * rng.random()))
    for f, x, y in items: d.line([(cx, y + 0.07 * H * S), (x, y)], fill=tuple(int(c * 0.9) for c in stem) + (255,), width=3)
    rng.shuffle(items)
    for f, x, y in items:
        if f < 0.20: over(im, bud, x, y, (0.10 + 0.10 * f) * W * S / bud.shape[0], rng.random() * 360, 0.95)
        else:
            q = fl[rng.integers(len(fl))]
            sq = q[::1, :, :]; h = 0.55 + 0.45 * rng.random()          # seen a little from the side
            sq = np.asarray(Image.fromarray((np.clip(sq, 0, 1) * 255).astype(np.uint8), 'RGBA').resize((q.shape[1], max(4, int(q.shape[0] * h)))), np.float32) / 255
            over(im, sq, x, y, (0.27 + 0.06 * rng.random()) * W * S / q.shape[1], rng.random() * 50 - 25, 0.80 + 0.28 * rng.random())
    a = np.asarray(im.resize((W, H), Image.LANCZOS), np.float32) / 255
    rgb = pad_small(a[..., :3], a[..., 3]); return np.dstack([rgb, a[..., 3]])

def pad_small(rgb, a):
    w = np.clip((a - 0.5) / 0.4, 0, 1); acc = rgb * w[..., None]; out = acc.copy(); have = w.copy()
    for r in (1, 2, 4, 8, 16, 32, 64):
        def blur(x): return box(x, r)
        b = np.stack([blur(acc[..., k]) for k in range(3)], -1); bw = blur(w); c = b / np.maximum(bw, 1e-6)[..., None]
        fill = np.clip(bw * 400, 0, 1) * (1 - np.clip(have, 0, 1)); out = out + c * fill[..., None]; have = have + fill
    return out / np.maximum(have, 1e-4)[..., None]

def clover_ball(size, seed):
    """a white clover's round head: rows of narrow florets round a ball, the lowest browned and hanging"""
    rng = np.random.default_rng(seed); S = 4; n = size * S; im = Image.new('RGBA', (n, n), (0, 0, 0, 0)); c = n / 2; d = ImageDraw.Draw(im)
    rows = 9; d.ellipse([c - 0.33 * n, c - 0.31 * n, c + 0.33 * n, c + 0.31 * n], fill=(176, 184, 152, 255))
    for r in range(rows):                      # from the outline inward: the front ones over the back ones
        q = 1 - r / rows; R = 0.36 * n * math.sin(q * math.pi / 2); m = max(3, int(24 * q))
        for k in range(m):
            a = 2 * math.pi * (k + 0.5 * (r % 2)) / m + 0.12 * (rng.random() - 0.5); up = math.sin(a)
            low = max(0.0, -up - 0.25) * q; ln = (0.075 + 0.065 * q) * n; w = 0.021 * n
            x, y = c + math.cos(a) * R, c - up * R * 0.95; dx, dy = math.cos(a) * ln, -(up * ln) + 0.6 * low * ln
            f = (0.74 + 0.26 * rng.random()) * (0.80 + 0.20 * (1 - q) + 0.12 * up)
            col = np.clip(np.array([246, 240, 232]) * f - np.array([4, 26, 16]) * rng.random() - np.array([30, 80, 110]) * low, 0, 255); L = math.hypot(dx, dy) + 1e-6; px, py = -dy / L * w, dx / L * w
            pts = [(x - dx * .5 - px * .5, y - dy * .5 - py * .5), (x + dx * .35 - px, y + dy * .35 - py), (x + dx * .75, y + dy * .75), (x + dx * .35 + px, y + dy * .35 + py), (x - dx * .5 + px * .5, y - dy * .5 + py * .5)]
            d.polygon(pts, fill=tuple(int(v) for v in col) + (255,), outline=tuple(int(v * 0.72) for v in col) + (255,))
    a = np.asarray(im.resize((size, size), Image.LANCZOS), np.float32) / 255
    return np.dstack([pad_small(a[..., :3], a[..., 3]), a[..., 3]])

D, K, T, S_, F, C_, U, H3, GM = 'dandelion_01', 'weed_plant_02', 'nettle_plant', 'shrub_sorrel_01', 'fern_02', 'celandine_01', 'flower_ursinia', 'shrub_03', 'grass_medium_01'
cards = []       # name, kind (0 leaf, 1 disc), picture
def add(name, kind, img): cards.append((name, kind, np.clip(img, 0, 1)))
add('dandelion_a', 0, leaf(D, (88, 598), (60, 140), 280))
add('dandelion_b', 0, leaf(D, (196, 122), (240, 494), 260, [(190, 320)]))
add('dandelion_c', 0, leaf(D, (632, 598), (204, 578), 270, [(320, 570)]))
add('dandelion_flower', 1, disc(D, (437, 86), 72, 150, raw=True))
add('dandelion_bud', 0, leaf(D, (572, 408), (586, 288), 96, [(604, 350)], raw=True))
add('dock_a', 0, leaf(K, (548, 92), (155, 88), 270, [(300, 90)]))
add('dock_b', 0, leaf(K, (580, 470), (556, 104), 250, [(555, 230)]))
add('dock_c', 0, leaf(K, (636, 562), (220, 608), 270, [(420, 560)]))
add('dock_brown', 0, leaf(K, (76, 20), (84, 366), 210, [(85, 220)]))
add('nettle_a', 0, leaf(T, (318, 606), (305, 402), 190, [(305, 480)]))
add('nettle_b', 0, leaf(T, (338, 212), (374, 364), 160, [(366, 305)]))
add('nettle_c', 0, leaf(T, (206, 238), (26, 254), 170, [(80, 250)]))
add('trefoil_a', 1, disc(S_, (120, 116), 128, 150, [(60, 80), (180, 80), (120, 180)]))
add('trefoil_b', 1, disc(S_, (138, 388), 134, 150, [(70, 330), (200, 330), (140, 450)]))
add('sorrel_flower', 1, disc(S_, (410, 380), 110, 110, [(395, 310), (470, 340), (470, 425), (385, 450), (345, 380)], gap=20))
add('fern_a', 0, leaf(F, (105, 604), (115, 70), 430, [(105, 400)]))
add('fern_b', 0, leaf(F, (262, 484), (237, 18), 390, [(255, 300)]))
add('fern_c', 0, leaf(F, (508, 568), (497, 72), 410, [(500, 300)]))
add('round_leaf_a', 0, leaf(C_, (71, 196), (70, 8), 170, [(72, 80)]))
add('round_leaf_b', 0, leaf(C_, (540, 262), (556, 80), 170, [(545, 140)]))
_yel = [disc(C_, (83, 571), 44, 96, raw=True), disc(C_, (221, 516), 42, 96, raw=True)]
add('yellow_flower', 1, _yel[0])
add('daisy_flower', 1, white_daisy(disc(U, (400, 228), 100, 170, raw=True)))
add('daisy_side', 0, white_daisy(leaf(U, (160, 392), (214, 262), 110, [(210, 330)])))
add('feather_leaf_a', 0, leaf(U, (16, 606), (152, 566), 190, [(90, 585)]) * np.array([0.78, 1.02, 0.72, 1.0]))
add('feather_leaf_b', 0, leaf(U, (376, 82), (506, 42), 190, [(440, 60)]) * np.array([0.90, 1.04, 0.72, 1.0]))
add('herb_leaf_a', 0, leaf(H3, (118, 408), (105, 196), 210, [(105, 300)]) * np.array([0.72, 0.86, 0.80, 1.0]))      # (its light was yellow)
add('herb_leaf_b', 0, leaf(H3, (400, 602), (377, 386), 210, [(393, 500)]) * np.array([0.72, 0.86, 0.80, 1.0]))
add('herb_spike', 0, leaf(H3, (532, 420), (500, 164), 240, [(505, 260)]))
add('grass_head_a', 0, straw(leaf(GM, (549, 104), (560, 10), 200, [(555, 50)])))
add('grass_head_b', 0, straw(leaf(GM, (608, 354), (616, 142), 230, [(615, 230)])))
_bud = leaf(D, (572, 408), (586, 288), 96, [(604, 350)], raw=True)
_flr = [np.dstack([np.clip(q[..., :3] * [1.02, 0.98, 0.8], 0, 1), q[..., 3]]) for q in _yel]
_green = np.zeros((40, 40, 4), np.float32); yy, xx = np.mgrid[0:40, 0:40]; _r = np.hypot(xx - 19.5, (yy - 19.5) * 0.8) / 17
_green[..., 3] = np.clip((1 - _r) * 8, 0, 1); _green[..., :3] = np.array([0.62, 0.66, 0.20]) * (1.1 - 0.5 * _r[..., None])
add('raceme_a', 0, raceme(_flr, _green, 130, 260, 5, 46))
add('raceme_b', 0, raceme(_flr, _green, 130, 260, 11, 38))
add('clover_head', 1, clover_ball(96, 4))

# ---- packing: each in the lowest place it fits, highest first; 4 texels of the card's own colour round it ----
P = 4; order = sorted(range(len(cards)), key=lambda i: -cards[i][2].shape[0])
W = 1024; at = {}; sky = np.zeros(W, int)
for i in order:
    h, w = cards[i][2].shape[0] + 2 * P, cards[i][2].shape[1] + 2 * P
    tops = np.array([sky[x:x + w].max() for x in range(W - w + 1)]); x = int(tops.argmin()); y = int(tops[x])
    at[i] = (x + P, y + P); sky[x:x + w] = y + h
HH = int(sky.max())
print('packed height', HH, 'of 1024;', len(cards), 'cards,', sum(c[2].shape[0] * c[2].shape[1] for c in cards) / 1024**2, 'of the picture')
assert HH <= 1024
pic = np.zeros((1024, 1024, 4), np.float32); pic[..., :3] = np.array([0.22, 0.27, 0.11])
for i, (n, k, im) in enumerate(cards):
    X, Y = at[i]; h, w = im.shape[:2]
    q = np.pad(im, ((P, P), (P, P), (0, 0)), 'edge'); q[:P, :, 3] = q[-P:, :, 3] = 0; q[:, :P, 3] = q[:, -P:, 3] = 0
    pic[Y - P:Y + h + P, X - P:X + w + P] = q
out = os.path.join(ROOT, 'assets', 'foliage', 'plant_cards.png')
Image.fromarray((np.clip(pic, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA').save(out, optimize=True)

# ---- the outlines: a leaf's edges at 9 heights, a disc's reach in 12 directions (what the meshes follow) ----
ST = 9; lines = []
for i, (n, k, im) in enumerate(cards):
    X, Y = at[i]; h, w = im.shape[:2]; a = im[..., 3] > 0.35
    prof = []
    if k == 0:
        for s in range(ST):
            c = (1 - s / (ST - 1)) * (h - 1); half = 0.5 * (h - 1) / (ST - 1)
            rows = a[max(0, int(c - half)):min(h, int(c + half) + 2)]; xs = np.nonzero(rows.any(0))[0]
            lo, hi = (xs[0], xs[-1] + 1) if len(xs) else (w / 2 - 1, w / 2 + 1)
            prof += [max(lo - 1.0, 0) / w, min(hi + 1.0, w) / w]
    else:
        yy, xx = np.nonzero(a); dx, dy = xx + 0.5 - w / 2, h / 2 - (yy + 0.5)
        for s in range(12):
            t = 2 * math.pi * s / 12; pr = []
            along = dx * math.cos(t) + dy * math.sin(t); across = np.abs(-dx * math.sin(t) + dy * math.cos(t))
            sel = (along > 0) & (across < along * math.tan(math.pi / 12) + 1); r = along[sel].max() if sel.any() else w / 4
            prof.append(min(1.0, (r + 2) / (w / 2) / math.cos(math.pi / 12)))
        prof += [0.0] * (2 * ST - 12)
    u0, v0, u1, v1 = X / 2048 + 0.5, Y / 1024, (X + w) / 2048 + 0.5, (Y + h) / 1024
    lines.append('    { %.6ff, %.6ff, %.6ff, %.6ff, %.4ff, { %s } },      // %s' % (u0, v0, u1, v1, w / h, ', '.join('%.3ff' % p for p in prof), n))
with open(os.path.join(ROOT, 'src', 'engine', 'plant_cards.h'), 'w', newline='\n') as f:
    f.write('''#pragma once
// WRITTEN BY tools/foliage/make_plant_cards.py - do not edit. Where each photographed leaf and flower lies in texture
// slot 18 (its right half: assets/foliage/plant_cards.png) and its outline: a leaf's left and right edge at nine heights,
// foot to tip (shares of its width); a flower's reach in twelve directions (shares of half its width).
namespace vibe::cards {
struct Card { float u0, v0, u1, v1, aspect; float edge[18]; };      // (v0 the tip's side; aspect = width / length)
enum Id { ''' + ', '.join('k_' + c[0] for c in cards) + ''', kCount };
constexpr Card kCard[kCount] = {
''' + '\n'.join(lines) + '''
};
}  // namespace vibe::cards
''')
# ---- the cut that keeps the cover, mip by mip ----
a = pic[..., 3]; full = (a > 0.5).mean(); cuts = []
for m in range(8):
    if m: a = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2).mean((1, 3))
    cuts.append(float(np.clip(np.quantile(a, 1 - full), 0.12, 0.5)))
with open(os.path.join(ROOT, 'shaders', 'plant_cards_cut.glsl'), 'w', newline='\n') as f:
    f.write('// WRITTEN BY tools/foliage/make_plant_cards.py - do not edit. The cut at which a mip of the plant cards leaves as much standing as\n'
            '// the full picture cut at one half (%.3f of it). Index = the mip.\nconst float kPlantCut[8] = float[8](%s);\n' % (full, ', '.join('%.3f' % c for c in cuts)) +
            '// The two spikes of yellow flowers in slot 18: u0, v0 (its tip), u1, v1.\nconst vec4 kPlantRaceme[2] = vec4[2](%s);\n' % ', '.join('vec4(%.6f, %.6f, %.6f, %.6f)' % (at[i][0] / 2048 + 0.5, at[i][1] / 1024, (at[i][0] + cards[i][2].shape[1]) / 2048 + 0.5, (at[i][1] + cards[i][2].shape[0]) / 1024) for i in range(len(cards)) if cards[i][0].startswith('raceme')))
print('cover', full, cuts, os.path.getsize(out))

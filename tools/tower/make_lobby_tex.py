"""The hotel lobby's five pictures (texture slots kTexTower + 0..4, world_textures.cpp):
  blender -b --python tools/tower/make_lobby_tex.py -- <folder with the source pictures>
Sources (4096 px, made with an image model as evenly lit, straight-on material scans; not in the repository):
marble (ivory slab, grey-gold veins), verde (dark green slab, white veins), walnut (crown-cut veneer, grain upright),
onyx (honey, lit from behind), rug and art (4:3).
Output, levels/city/places/tower/tex: the four stones and woods 2048 x 2048, seamless (each is crossfaded with itself
shifted by half); lounge.jpg 2736 x 4096: the rug over the painting, each 2736 x 2048."""
import bpy, os, sys
import numpy as np
SRC = sys.argv[sys.argv.index('--') + 1]
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'levels', 'city', 'places', 'tower', 'tex')


def load(n):
    im = bpy.data.images.load(os.path.join(SRC, n + '.png')); w, h = im.size
    a = np.empty(w * h * 4, np.float32); im.pixels.foreach_get(a)
    return a.reshape(h, w, 4)[::-1, :, :3]


def fit(a, w, h):
    """Averaged down (area) to w x h."""
    def ax(a, n):
        e = np.linspace(0, a.shape[0], n + 1); c = np.concatenate([np.zeros((1,) + a.shape[1:], np.float64), np.cumsum(a, 0, dtype=np.float64)])
        i = np.minimum(e.astype(int), a.shape[0] - 1); f = (e - i).reshape((-1,) + (1,) * (a.ndim - 1)); v = c[i] + (c[i + 1] - c[i]) * f
        return ((v[1:] - v[:-1]) / (a.shape[0] / n)).astype(np.float32)
    return ax(ax(a, h).swapaxes(0, 1), w).swapaxes(0, 1)


def seamless(a, m=0.10):
    """Near its edges the picture gives way to itself shifted by half (whose middle lies there)."""
    for axis in (0, 1):
        n = a.shape[axis]; t = np.minimum(np.arange(n), n - 1 - np.arange(n)) / (m * n); k = np.clip(t, 0, 1); k = k * k * (3 - 2 * k)
        k = k.reshape((-1, 1, 1) if axis == 0 else (1, -1, 1)); a = a * k + np.roll(a, n // 2, axis) * (1 - k)
    return a


def save(a, name):
    h, w = a.shape[:2]; px = np.ones((h, w, 4), np.float32); px[..., :3] = np.clip(a[::-1], 0, 1)
    im = bpy.data.images.new(name, w, h); im.pixels.foreach_set(px.ravel()); im.file_format = 'JPEG'
    im.filepath_raw = os.path.abspath(os.path.join(OUT, name + '.jpg')); im.save(quality=93); print('TEX', name, w, h, a.mean((0, 1)))


for n in ('marble', 'verde', 'walnut', 'onyx'): save(seamless(fit(load(n), 2048, 2048)), n)
r = load('rug'); on = r.min(2) < 0.86; ys = np.where(on.mean(1) > 0.5)[0]; xs = np.where(on.mean(0) > 0.5)[0]; r = r[ys[0] + 14:ys[-1] - 14, xs[0] + 14:xs[-1] - 14]
p = load('art'); c = 60; save(np.concatenate([fit(r, 2736, 2048), fit(p[c:-c, c:-c], 2736, 2048)]), 'lounge')

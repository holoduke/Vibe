# make_verge_scan.py <download folder> - the roadside's soil (assets/terrain_pbr/grass_path_2; slot kTexVerge) from the
# scan "Grass Path 2" of polyhaven.com (CC0; Diffuse, nor_gl, Displacement, AO as 1K jpg in the folder given).
# Colour, normal and occlusion as they are. The height only from its fine part: the scan's own slow humps (a fifth of
# the tile across) would lift whole patches of soil over the stones beside them when two grounds are laid over each
# other by height - what counts there is which pebble and which tuft stands out.
import os, sys
import numpy as np
from PIL import Image

def blur(a, r):                      # a box blur three times over, the picture repeating at its edges
    for _ in range(3):
        for ax in (0, 1):
            n = 2 * r + 1
            p = np.concatenate([np.take(a, range(-r - 1, 0), ax), a, np.take(a, range(0, r), ax)], ax)
            c = np.cumsum(p, ax)
            a = (np.take(c, range(n, c.shape[ax]), ax) - np.take(c, range(0, c.shape[ax] - n), ax)) / n
    return a

src, name = sys.argv[1], 'grass_path_2'
out = os.path.join(os.path.dirname(__file__), '..', '..', 'assets', 'terrain_pbr', name)
os.makedirs(out, exist_ok=True)
to = lambda k: os.path.join(out, f'{name}_1K-JPG_{k}.jpg')
for a, b in (('Diffuse', 'Color'), ('nor_gl', 'NormalGL'), ('AO', 'AmbientOcclusion')):
    Image.open(os.path.join(src, a + '.jpg')).convert('RGB').save(to(b), quality=92, subsampling=0)
d = np.asarray(Image.open(os.path.join(src, 'Displacement.jpg')).convert('L'), np.float64) / 255.0
f = d - blur(d, 24)
s = np.percentile(np.abs(f), 99.0)
h = np.clip(0.42 + 0.50 * f / s, 0.0, 1.0)
Image.fromarray((h * 255 + 0.5).astype(np.uint8)).save(to('Displacement'), quality=92)
c = np.asarray(Image.open(to('Color')), np.float64) / 255.0
lin = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
print('mean colour (linear)', lin.reshape(-1, 3).mean(0).round(3), 'height', h.mean().round(3), h.std().round(3))

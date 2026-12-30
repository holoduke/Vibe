# make_forest_scans.py <Ground023_1K-JPG.zip> <folder with forest_leaves_04's diff, nor_gl, disp, ao .jpg> - the floor of a wood:
# fallen leaves under broadleaf trees (assets/terrain_pbr/Ground023, slot kTexWoodFloor) from the scan "Ground 023" of ambientcg.com,
# needles, bark and twigs under conifers (assets/terrain_pbr/forest_leaves_04, slot kTexWoodFloor + 1) from "Forest Leaves 04" of
# polyhaven.com (both CC0).
# What repeats every tile is taken out: the scan's slow light and dark, and the slow humps of its height - what counts there is which
# leaf and which twig stands out (shaders/wood_floor.glsl lays them against moss and earth by height). The colour's hue is pulled in:
# the shader gives each floor its own mean tone and takes only how a place differs from it.
import io, os, sys, zipfile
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

z = zipfile.ZipFile(sys.argv[1])
leaf = lambda k: Image.open(io.BytesIO(z.read(f'Ground023_1K-JPG_{k}.jpg')))
folder = sys.argv[2]
pine = lambda k: Image.open(os.path.join(folder, {'Color': 'diff', 'NormalGL': 'nor_gl', 'Displacement': 'disp', 'AmbientOcclusion': 'ao'}[k] + '.jpg'))
for name, pic, keep in (('Ground023', leaf, 0.85), ('forest_leaves_04', pine, 0.62)):
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'terrain_pbr', name)
    os.makedirs(out, exist_ok=True)
    save = lambda im, k, q=92: im.save(os.path.join(out, f'{name}_1K-JPG_{k}.jpg'), quality=q, subsampling=0)
    c = np.asarray(pic('Color').convert('RGB'), np.float64) / 255.0
    lin = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    grey = lin @ np.array([0.2126, 0.7152, 0.0722])
    slow = blur(grey[..., None], 60)[..., 0]
    lin *= ((slow.mean() / slow) ** 0.7)[..., None]
    grey = (lin @ np.array([0.2126, 0.7152, 0.0722]))[..., None]
    mean = lin.reshape(-1, 3).mean(0)
    hue = grey * mean / (mean @ np.array([0.2126, 0.7152, 0.0722]))      # (the place's light in the scan's mean hue)
    lin = np.clip(hue + keep * (lin - hue), 0.0, 1.0)
    s = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * lin ** (1 / 2.4) - 0.055)
    save(Image.fromarray((np.clip(s, 0, 1) * 255 + 0.5).astype(np.uint8)), 'Color')
    save(pic('NormalGL').convert('RGB'), 'NormalGL')
    save(pic('AmbientOcclusion').convert('L'), 'AmbientOcclusion')
    d = np.asarray(pic('Displacement').convert('L'), np.float64) / 255.0
    f = d - blur(d, 28)
    h = np.clip(0.42 + 0.50 * f / np.percentile(np.abs(f), 98.5), 0.0, 1.0)
    save(Image.fromarray((h * 255 + 0.5).astype(np.uint8)), 'Displacement')
    print(name, 'mean colour (linear)', lin.reshape(-1, 3).mean(0).round(3), 'spread', (grey.std() / grey.mean()).round(3), 'height', h.mean().round(3), h.std().round(3))

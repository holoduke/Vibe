"""The cargo ship's eight pictures (texture slots kTexShip + 0..7, world_textures.cpp; shaders/naval_finish.glsl):
  blender -b --python tools/harbor/make_ship_tex.py -- <folder with the source pictures>
Sources (2048 px, made with an image model as evenly lit, straight-on material scans; not in the repository): paint (grey
ship's paint), rust (light plating with rust that runs down), deck (non-skid), foul (red antifouling), lining (wall laminate),
floor (flecked linoleum), canvas, and five 4:3 pictures without a letter on them: console, board, radar, mimic, chart.
Output, levels/city/places/cargo_ship/tex: seven seamless ones, and sheet.jpg 2048 x 2048 - the cells of cargo_ship_kit.py SHEET."""
import bpy, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, '..', 'tower', 'make_lobby_tex.py'), encoding='utf-8').read().split("\nfor n in (")[0]
exec(compile(src.replace("'places', 'tower', 'tex'", "'places', 'cargo_ship', 'tex'"), 'make_lobby_tex.py', 'exec'))


def even(a, share):
    """Its large blotches taken down: they are what shows a tile repeating."""
    n = a.shape[0]; low = fit(np.concatenate([np.concatenate([a, a], 1)]*2), 32, 32)[:16, :16]
    t = (np.arange(n) + .5) / n * 16 - .5; i = np.floor(t).astype(int); f = (t - i)[:, None, None]; f = f * f * (3 - 2 * f)
    up = low[i % 16] * (1 - f) + low[(i + 1) % 16] * f; up = up.swapaxes(0, 1); up = (up[i % 16] * (1 - f) + up[(i + 1) % 16] * f).swapaxes(0, 1)
    return a * (1 - share + share * a.mean((0, 1)) / np.maximum(up, .02))


for n, size, share in (('paint', 2048, .75), ('rust', 2048, .3), ('deck', 2048, .7), ('foul', 1024, .3), ('lining', 1024, .8), ('floor', 1024, .8), ('canvas', 1024, .3)):
    save(even(seamless(fit(load(n), size, size), 0.08), share), n)
p = np.zeros((2048, 2048, 3), np.float32)
def put(n, x, y, w, h, crop=0.0, part=1.0):
    a = load(n); c = int(a.shape[1] * crop); a = a[c:a.shape[0] - c, c:a.shape[1] - c]; a = a[:int(a.shape[0] * part)]; p[y:y + h, x:x + w] = fit(a, w, h)
put('console', 0, 0, 1024, 768, .006); put('radar', 1024, 0, 1024, 768); put('mimic', 0, 768, 1024, 768); put('chart', 1024, 768, 1024, 768, .004)
put('board', 0, 1536, 1365, 512, .02, .5); put('chart', 1365, 1536, 683, 512, .2)
save(p, 'sheet')

"""Afterglow's seven pictures (texture slots kTexParty + 0..6, world_textures.cpp):
  blender -b --python tools/party/make_party_tex.py -- <folder with the source pictures>
Sources (made with an image model; not in the repository): lane, carpet, tile, velvet (4096 px, evenly lit material scans),
mural and club (6122 x 2624, the bowling hall's and the club's wall paintings), posters, games and food (3 x 3 cells).
Output, levels/city/places/afterglow/tex: lane, carpet, tile, velvet 2048 x 2048, seamless; murals.jpg 4096 x 4096: the bowling
hall's painting (0 .. 1755), the club's (1755 .. 3510), a dusk gradient (3510 .. 4096); cells.jpg 4000 x 4000: 5 x 5 cells of
800 px - 0..8 posters, 9..17 arcade screens (12 and 15 are left dark: not used), 18..24 plates of food; gallery.jpg 4096 x 4096: art0 .. art7 upright (1024 x 1536, four a row), art8 and art9 wide
(2048 x 1024) - the framed pictures of party_rooms.py art()."""
import bpy, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, '..', 'tower', 'make_lobby_tex.py'), encoding='utf-8').read().split("\nfor n in (")[0]
exec(compile(src.replace("'places', 'tower', 'tex'", "'places', 'afterglow', 'tex'"), 'make_lobby_tex.py', 'exec'))

for n in ('lane', 'carpet', 'tile', 'velvet'): save(seamless(fit(load(n), 2048, 2048), 0.06), n)
m = load('mural'); h, w = m.shape[:2]; cx, cy = int(w * 0.018), int(h * 0.042); m = m[cy:-cy, cx:-cx]
g = np.linspace(0, 1, 586)[:, None, None]; stops = np.array([[.10, .05, .25], [.45, .10, .42], [.95, .30, .30], [1.0, .62, .22], [1.0, .85, .50]], np.float32)
grad = np.stack([np.interp(g[:, 0, 0], np.linspace(0, 1, 5), stops[:, k]) for k in range(3)], 1)[:, None, :].repeat(4096, 1).astype(np.float32)
save(np.concatenate([fit(m, 4096, 1755), fit(load('club'), 4096, 1755), grad]), 'murals')
cells = []
for name, inset in (('posters', .045), ('games', .012), ('food', 0.0)):
    a = load(name); s = a.shape[0] / 3
    for k in range(9):
        y, x = divmod(k, 3); d = int(s * inset); c = a[int(y * s) + d:int((y + 1) * s) - d, int(x * s) + d:int((x + 1) * s) - d]
        cells.append(fit(c, 800, 800))
for k in (12, 15): cells[k] = np.zeros((800, 800, 3), np.float32) + .02
cells = cells[:25]
save(np.concatenate([np.concatenate(cells[r * 5:r * 5 + 5], 1) for r in range(5)]), 'cells')
up = [fit(load('art%d' % k), 1024, 1536) for k in range(8)]; wide = [fit(load('art%d' % k), 2048, 1024) for k in (8, 9)]
save(np.concatenate([np.concatenate(up[:4], 1), np.concatenate(up[4:], 1), np.concatenate(wide, 1)]), 'gallery')

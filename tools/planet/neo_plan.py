# NEO CITY'S OTHER QUARTERS: THE PLAN (docs/systems/highmill.md "The quarters on the hills"). The valley floor is highmill_plan.py's; here are the
# lake quarter south of it, the lantern quarter in the basin behind the mill's hill and the Heights on the plateau in the north-east. Each is a place of its
# own (assets/sectors/<id>) on ground of its own height, made by make_neo.py; `city neo` in their place.pkg makes them one city to the people in it.
#
# Every quarter has its own frame: metres from its middle (`at`, in the city's frame: metres from the middle of the first square), x east, z south.
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import highmill_plan as plan
import highmill_ground as ground_
import highmill_street as street_

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
KIT = os.path.join(ROOT, 'assets', 'kits', 'neo')          # the towers and what stands about: `pkg:neo_kit/<design>.mesh`
CITY = (-22700.0, 49.6, -2257.0)                           # the middle of the first square, in home coordinates
# half the ground a design covers (before its quarter turns)
HALF = {'twist': (24, 24), 'lattice': (26, 19), 'lantern': (26, 26), 'waves': (31, 15), 'needle': (19, 19), 'blade': (23, 20), 'stack': (23, 23), 'gate': (17, 50), 'loop': (14, 42), 'capsule': (15, 15),
        'bloom': (26, 25), 'sail': (23, 14.5), 'honey': (21, 19), 'terra': (42, 29), 'arena': (64, 49), 'spiral': (22, 22), 'halo': (12, 12), 'frame': (47, 11), 'pagoda': (22, 22), 'cocoon': (21, 21),
        'hive': (34.5, 13.2), 'rowa': (22.4, 8.2), 'rowb': (20.4, 8.2), 'rowc': (16.4, 8.2)}


# what the valley has no word for; and what a design wears where it stands in another colour (P(.., colours): the numbers of `colour`)
MATERIALS = ['material lake            -87 0.010 0.022 0.022']
COLOURS = [l.rstrip('\n') for l in open(os.path.join(plan.OUT, 'place.pkg')) if l.startswith('colour ')]


class Street:
    def __init__(s, name, points, why, loop=False, width=8, more='', step=9.0): s.name, s.points, s.why, s.loop, s.width, s.more, s.step = name, points, why, loop, width, more, step


def P(name, x, z, colours=0, turns=0, mirror=0): return (name, (float(x), float(z)), mirror, colours, turns, HALF[name])


class Neo(ground_.Quarter):
    """A quarter: what highmill_ground.py cuts and plants its ground after, and what make_neo.py writes its files from."""
    passage = pool = garden = sculpture = strung = None
    beds, ovals, islands, holes, air, meets = (), (), (), (), (), ()
    lines = ((6.0, -4.825), 0.0)
    paves = ('pave_d', 'band_l', 'line_v', 'neon_c')       # paving, bands, their crossings, the streets' edge
    villagers, night = 70, 0.6
    blend = '40'                                           # m, over which its level goes into the land round it; less on a side where a road lies near
    materials = []                                         # its own, over the valley's (place.pkg `material` lines)
    want = (('stall', 3), ('terrace', 3), ('shelter', 2), ('pods', 2), ('bikes', 4), ('corner', 4))      # what stands about (furnish)

    def __init__(s):
        s.folder = os.path.join(ROOT, 'assets', 'sectors', s.id); s.towers = list(s.plots); s.street_furniture = []
        s.islands = tuple(o for o in s.ovals if o[2] * o[3] > 40)
    def zone(s, p): return s.paves
    def art(s): pass
    def home(s, x, z): return CITY[0] + s.at[0] + x, CITY[2] + s.at[2] + z


class Lake(Neo):
    """South of the valley floor, on its level: two still waters in the hollows, and between them a building like a picture's frame with the hills in it."""
    id, title, at, tile = 'neo-lake', 'Neo City, the lakes', (5.0, 0.0, 405.0), 14
    meets, blend = ('../highmill',), '40 north 14'
    streets = [
        Street('ring', [(0, -44), (60, -42), (112, -34), (136, -4), (126, 34), (88, 58), (40, 68), (-20, 68), (-76, 60), (-120, 38), (-136, 2), (-116, -34), (-64, -42)], 'round the two lakes', True, 9, 'cars 8 limit 40\n  '),
        Street('north', [(27, -63), (26.5, -54), (25, -43.5)], "from the valley's south street", step=5.0),
        Street('south', [(24, 68.2), (28, 84), (33, 102), (36, 128)], 'to Brook Farm (`vibe_sectors link assets/sectors neo-lake:south:last brook-farm highmill-brook-farm`)', step=7.0)]
    edge = [(-150, -68), (-60, -70), (0, -70), (24, -70), (60, -70), (150, -70), (190, -58), (200, -20), (198, 36), (178, 74), (132, 100), (80, 112), (20, 119), (-50, 116), (-110, 100), (-160, 78), (-192, 40), (-200, -10), (-190, -56)]
    holes = ([(-86, -26), (-62, -18), (-56, 6), (-60, 30), (-80, 44), (-104, 36), (-120, 14), (-112, -14)], [(84, -26), (108, -16), (118, 6), (106, 28), (84, 42), (62, 34), (55, 8), (62, -18)])
    plots = [P('frame', -2, 14), P('hive', -166, 22, 1, 1), P('spiral', -168, -40), P('honey', 168, -32), P('cocoon', 162, 40, 1), P('sail', -72, 91), P('halo', -8, 95, 1), P('capsule', 66, 91, 2, 0)]
    ovals = ((-30, -16, 9, 4, 12, 'mixed'), (28, -17, 9, 4, -14, 'grass'), (-28, 43, 8, 4, -8, 'grass'), (30, 43, 8, 4, 10, 'mixed'), (-140, -54, 9, 5, 8, 'mixed'), (140, 76, 13, 7, 32, 'mixed'), (104, -56, 10, 5, 0, 'grass'), (-128, 70, 12, 6, -34, 'mixed'), (-36, -58, 9, 4, 0, 'mixed'), (72, -58, 9, 4, 0, 'mixed'))
    paves = ('pave', 'band', 'line_v', 'neon_c')
    treed, lit = (('ring', 17.0),), (('ring', 30.0), ('south', 26.0))
    cross = (('ring', (-2, -44)), ('ring', (-8, 69)), ('ring', (-134, 4)), ('ring', (134, 2)), ('ring', (76, 62)), ('ring', (-90, 55)))
    villagers = 50


class North(Neo):
    """In the basin behind the mill's hill: the arena, and streets of narrow houses under lanterns. (The hill itself, x -480 .. -220, z -480 .. -230, is the mill's own ground.)"""
    id, title, at, tile = 'neo-north', 'Neo City, the lantern quarter', (-240.0, -5.0, -655.0), 14
    meets, blend = ('../city-old-mill/26', '../old-mill'), '40'
    streets = [
        Street('ring', [(0, -92), (50, -90), (92, -80), (112, -50), (108, -10), (112, 30), (100, 66), (62, 84), (20, 88), (-30, 84), (-75, 90), (-112, 74), (-124, 36), (-116, -4), (-124, -44), (-108, -80), (-60, -94)], 'round the arena and the lantern streets', True, 9, 'cars 10 limit 40\n  '),
        Street('gate', [(166.6, 463.2), (167, 440), (165, 405), (155, 355), (140, 305), (128, 255), (124, 205), (112, 155), (90, 115), (68, 82.5)], 'up the valley between the hill and the ridge, from the road that comes from home', step=8.0)]
    edge = [(0, -137), (70, -135), (132, -130), (164, -94), (172, -40), (170, 30), (160, 76), (136, 106), (108, 124), (60, 133), (0, 135), (-50, 136), (-108, 134), (-150, 108), (-178, 68), (-186, 10), (-186, -50), (-174, -100), (-130, -130), (-70, -137)]
    plots = [P('arena', -38, -2), P('rowa', 46, -58, 0, 1), P('rowc', 46, -11, 1, 1), P('rowb', 46, 34, 2, 1), P('rowb', 78, -50, 1, 3), P('rowa', 78, -1, 2, 3), P('rowc', 78, 46, 0, 3),
             P('pagoda', -157, -46), P('cocoon', -154, 14), P('capsule', -150, 62, 1), P('hive', -52, -117), P('sail', 24, -116, 1), P('blade', 100, -112, 3), P('honey', 144, -40, 1), P('loop', 143, 28, 2),
             P('lattice', -22, 112, 3), P('waves', -88, 114, 2), P('capsule', 30, 113, 2)]
    ovals = ((-86, 62, 9, 4.5, 8, 'mixed'), (-52, 66, 8, 4, -4, 'grass'), (-16, 64, 9, 4.5, 6, 'mixed'), (-92, -68, 8, 4, -20, 'grass'), (-30, -71, 9, 4, 0, 'mixed'), (62, 72, 8, 3.6, -14, 'mixed'), (148, -84, 11, 7, -50, 'mixed'), (-122, 96, 11, 6, -34, 'mixed'), (-150, -96, 13, 8, 46, 'mixed'), (146, 88, 10, 6, 36, 'grass'), (62, 118, 8, 4.5, 0, 'grass'))
    paves = ('pave_d', 'band_l', 'line_v', 'neon_a')
    treed, lit = (('ring', 17.0),), (('ring', 30.0), ('gate', 24.0))
    cross = (('ring', (62, 85)), ('ring', (62, -88)), ('ring', (-36, 85)), ('ring', (-36, -94)), ('ring', (-117, -8)), ('ring', (109, -14)), ('ring', (106, 54)), ('ring', (-119, 52)))
    villagers = 80


class Heights(Neo):
    """On the plateau where the road from home comes over the hill: the bloom in its park, and the tallest towers round it."""
    id, title, at, tile = 'neo-heights', 'Neo City, the Heights', (236.0, 23.0, -456.0), 14
    meets, blend = ('../city-old-mill/26',), '40 west 22'
    streets = [
        Street('ring', [(0, -86), (46, -82), (80, -56), (86, -10), (82, 34), (58, 74), (10, 88), (-36, 82), (-74, 60), (-84, 14), (-86, -30), (-66, -70), (-30, -86)], 'round the park', True, 9, 'cars 10 limit 40\n  '),
        Street('gate', [(-223.4, -100.6), (-206, -97.3), (-185, -93), (-166, -89), (-140, -85), (-112, -82), (-88, -76), (-73, -61)], 'from the road that comes from home, where it crosses the hill', step=8.0)]
    edge = [(0, -150), (60, -148), (108, -134), (144, -98), (160, -50), (160, 10), (150, 64), (126, 112), (80, 142), (20, 154), (-40, 146), (-92, 136), (-128, 104), (-144, 56), (-150, 0), (-148, -50), (-146, -98), (-138, -119), (-124, -142), (-88, -150), (-40, -151)]
    holes = ([(24, 32), (46, 34), (60, 44), (48, 58), (22, 62), (-4, 58), (-12, 48), (0, 36)],)
    plots = [P('bloom', 4, -14), P('spiral', -45, 32, 1), P('twist', 16, -121, 2), P('halo', -27, -117), P('loop', -84, -123, 1, 1), P('cocoon', 68, -113, 2), P('terra', 125, -30, 0, 1), P('stack', 120, 46, 1), P('honey', 92, 106, 2),
             P('lantern', 31, 123, 1), P('sail', -31, 116, 2), P('pagoda', -86, 106, 1), P('capsule', -114, 58, 3), P('blade', -120, 4, 1)]
    ovals = ((-44, -46, 12, 6, 30, 'mixed'), (44, -50, 11, 5.5, -28, 'mixed'), (4, -62, 11, 5, 0, 'grass'), (54, -4, 6, 10, 0, 'mixed'), (-60, -8, 5, 9, 0, 'grass'), (112, -92, 13, 8, -42, 'mixed'), (-122, -46, 9, 6, 0, 'mixed'), (62, 118, 7, 5, 30, 'grass'), (-126, 92, 9, 6, 50, 'grass'))
    paves = ('pave', 'band', 'line_v', 'led')
    treed, lit = (('ring', 17.0),), (('ring', 30.0), ('gate', 26.0))
    cross = (('ring', (2, -87)), ('ring', (6, 88)), ('ring', (-85, -14)), ('ring', (85, 4)), ('ring', (-58, 72)), ('ring', (62, -70)))
    villagers = 60


QUARTERS = {q.id: q for q in (Lake(), North(), Heights())}

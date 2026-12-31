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
import neo_purple

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
KIT = os.path.join(ROOT, 'assets', 'kits', 'neo')          # the towers and what stands about: `pkg:neo_kit/<design>.mesh`
CITY = (-22700.0, 49.6, -2257.0)                           # the middle of the first square, in home coordinates
# half the ground a design covers (before its quarter turns)
HALF = {'twist': (24, 24), 'lattice': (26, 19), 'lantern': (26, 26), 'waves': (31, 15), 'needle': (19, 19), 'blade': (23, 20), 'stack': (23, 23), 'gate': (17, 50), 'loop': (14, 42), 'capsule': (15, 15),
        'bloom': (26, 25), 'sail': (23, 14.5), 'honey': (21, 19), 'terra': (42, 29), 'arena': (64, 49), 'spiral': (22, 22), 'halo': (12, 12), 'frame': (47, 11), 'pagoda': (22, 22), 'cocoon': (21, 21),
        'hive': (34.5, 13.2), 'rowa': (22.4, 8.2), 'rowb': (20.4, 8.2), 'rowc': (16.4, 8.2), 'airhall': (56, 140), 'airtower': (10.5, 10.5),
        # NO HOUSE TWICE (neo_more.py, neo_more2.py): every tower and every row of the city is a design of its own; one more plot is one more design
        'weave': (26, 19), 'bamboo': (23, 23), 'fan': (23, 20), 'deco': (24, 24), 'forest': (31, 15), 'vase': (15, 15), 'origami': (21, 21), 'rack': (15, 15), 'arches': (34.5, 13.2), 'moongate': (23, 14.5),
        'shards': (23, 20), 'drum': (21, 19), 'ladder': (14, 42), 'cubes': (26, 19), 'fold': (31, 15), 'tulip': (15, 15), 'canala': (22.4, 8.2), 'canalb': (20.4, 8.2), 'canalc': (16.4, 8.2), 'shells': (22, 22),
        'trio': (24, 24), 'thread': (12, 12), 'harp': (14, 42), 'flame': (21, 21), 'plates': (23, 23), 'coral': (21, 19), 'wells': (26, 26), 'book': (23, 14.5), 'pearl': (22, 22), 'helix': (15, 15), 'drape': (23, 20)}


# what the valley has no word for; and what a design wears where it stands in another colour (P(.., colours): the numbers of `colour`)
MATERIALS = ['material lake            -87 0.010 0.022 0.022']
COLOURS = [l.rstrip('\n') for l in open(os.path.join(plan.OUT, 'place.pkg')) if l.startswith('colour ')]


class Street:
    def __init__(s, name, points, why, loop=False, width=8, more='', step=9.0): s.name, s.points, s.why, s.loop, s.width, s.more, s.step = name, points, why, loop, width, more, step


def P(name, x, z, colours=0, turns=0, mirror=0): return (name, (float(x), float(z)), mirror, colours, turns, HALF[name])


class Neo(ground_.Quarter):
    """A quarter: what highmill_ground.py cuts and plants its ground after, and what make_neo.py writes its files from."""
    passage = pool = garden = sculpture = strung = None
    beds, ovals, islands, holes, wells, air, meets = (), (), (), (), (), (), ()
    lines = ((6.0, -4.825), 0.0)
    paves = ('pave_d', 'band_l', 'line_v', 'neon_c')       # paving, bands, their crossings, the streets' edge
    villagers, night = 70, 0.6
    blend = '40'                                           # m, over which its level goes into the land round it; less on a side where a road lies near
    rooms = (230, 330)                                     # m: its rooms' lamps fade out between the two
    stands = ()                                            # what stands about at a place of its own choice: (design, (x, z), quarter turns)
    reach = 26                                             # m from a door the pavement is looked for
    materials = []                                         # its own, over the valley's (place.pkg `material` lines)
    want = (('stall', 3), ('terrace', 3), ('shelter', 2), ('pods', 2), ('bikes', 4), ('corner', 4))      # what stands about (furnish)

    def __init__(s):
        s.folder = os.path.join(ROOT, 'assets', 'sectors', s.id); s.towers = list(s.plots); s.street_furniture = []
        s.islands = tuple(o for o in s.ovals if o[2] * o[3] > 40)
    def zone(s, p): return s.paves
    def art(s): pass
    def heath(s): return ''                                 # place.pkg `heath` lines
    def people(s, node, link, out): pass                    # ways, seats and spots of its own (indoors), over what `nav` finds in the streets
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
    plots = [P('frame', -2, 14), P('hive', -166, 22, 1, 1), P('spiral', -168, -40), P('honey', 168, -32), P('cocoon', 162, 40, 1), P('sail', -72, 91), P('halo', -8, 95, 1), P('vase', 66, 91)]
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
    plots = [P('arena', -38, -2), P('rowa', 46, -58, 0, 1), P('rowc', 46, -11, 1, 1), P('rowb', 46, 34, 2, 1), P('canalb', 78, -50, 0, 3), P('canala', 78, -1, 0, 3), P('canalc', 78, 46, 0, 3),
             P('pagoda', -157, -46), P('origami', -154, 14), P('rack', -150, 62), P('arches', -52, -117), P('moongate', 24, -116), P('shards', 100, -112), P('drum', 144, -40), P('ladder', 143, 28),
             P('cubes', -22, 112), P('fold', -88, 114), P('tulip', 30, 113)]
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
    plots = [P('bloom', 4, -14), P('shells', -45, 32), P('trio', 16, -121), P('thread', -27, -117), P('harp', -84, -123, 0, 1), P('flame', 68, -113), P('terra', 125, -30, 0, 1), P('plates', 120, 46), P('coral', 92, 106),
             P('wells', 31, 123), P('book', -31, 116, 0, 2), P('pearl', -86, 106), P('helix', -114, 58), P('drape', -120, 4)]
    ovals = ((-44, -46, 12, 6, 30, 'mixed'), (44, -50, 11, 5.5, -28, 'mixed'), (4, -62, 11, 5, 0, 'grass'), (54, -4, 6, 10, 0, 'mixed'), (-60, -8, 5, 9, 0, 'grass'), (112, -92, 13, 8, -42, 'mixed'), (-122, -46, 9, 6, 0, 'mixed'), (62, 118, 7, 5, 30, 'grass'), (-126, 92, 9, 6, 50, 'grass'))
    paves = ('pave', 'band', 'line_v', 'led')
    treed, lit = (('ring', 17.0),), (('ring', 30.0), ('gate', 26.0))
    cross = (('ring', (2, -87)), ('ring', (6, 88)), ('ring', (-85, -14)), ('ring', (85, 4)), ('ring', (-58, 72)), ('ring', (62, -70)))
    villagers = 60


class Airport(Neo):
    """Three kilometres south of the city, on the terrace of its airfield (neo_airport.py; docs/systems/charter.md "The airport"): the hall and the tower of neo_airhall.py, and before them a
    ring road round a garden. Its frame's middle lies 270 m east of the airfield's, on the same level; its west edge is the glass before the apron."""
    id, title, at, tile = 'neo-airport', 'Neo City Airport', (-970.0, 9.94, 2657.0), 14
    meets, blend = (), '12 west 2'
    streets = [
        Street('ring', [(10, -70), (10, 0), (10, 70), (17, 95), (35, 107), (58, 105), (76, 91), (84, 64), (84, 0), (84, -64), (76, -91), (58, -105), (35, -107), (17, -95)], 'past the doors and round the garden', True, 9, 'cars 5 limit 30\n  '),
        Street('gate', [(84, -30), (100, -31), (126, -32), (160, -32), (196, -31)], 'to the road between Neo City and Brook Farm (`vibe_sectors link assets/sectors neo-airport:gate:last neo-fork:stub:last neo-airport-road`)', step=7.0)]
    edge = [(-84, -150), (-84, -186), (-68, -204), (-46, -206), (-28, -203.4), (-11, -202.5), (5, -200), (18, -186), (29, -160), (46, -143), (82, -134), (112, -112), (128, -72), (133, -34), (133, 4), (128, 62), (110, 112), (76, 136), (32, 142), (-20, 146), (-62, 153), (-79, 151), (-84, 140), (-84, 100), (-84, 50), (-84, 0), (-84, -50), (-84, -100)]
    plots = [P('airhall', -54, 0), P('airtower', -56, -164)]
    ovals = ((46, -66, 19, 10, 82, 'mixed'), (46, 66, 19, 10, 98, 'mixed'), (110, 28, 16, 6.5, 84, 'mixed'), (104, -92, 11, 6, 58, 'grass'), (98, 98, 12, 6.5, 128, 'mixed'), (28, 124, 14, 6, 4, 'grass'), (-18, -176, 13, 7, -42, 'mixed'), (62, -120, 13, 5, -8, 'mixed'), (24, -136, 10, 5, -26, 'grass'), (-40, 146, 9, 3.4, -6, 'grass'))
    # (where the forecourt is open to the train's platform below: neo_metro.py)
    wells = tuple([(-11.0 + 6.0 * math.copysign(abs(math.cos(a)) ** 0.625, math.cos(a)), s * 20.9 + 12.4 * math.copysign(abs(math.sin(a)) ** 0.625, math.sin(a))) for a in [math.tau * i / 24 for i in range(24)]] for s in (1, -1))
    paves = ('pave', 'band', 'band', 'led')
    treed, lit = (('ring', 15.0),), (('ring', 26.0), ('gate', 26.0))
    cross = (('ring', (10, 3.1)), ('ring', (10, -3.1 - 8)), ('ring', (10, 62)), ('ring', (10, -62)), ('ring', (84, 10)), ('ring', (47, 107)), ('ring', (47, -107)))
    villagers, night = 70, 0.8
    want = (('stall', 0), ('terrace', 0), ('shelter', 0), ('pods', 0), ('bikes', 3), ('corner', 4))
    stands = [('pods', (18.7, z), 3) for z in (-44.0, -30.0, 30.0, 44.0)] + [('pods', (75.3, z), 1) for z in (-64.0, -50.0, 44.0, 58.0)] + [('shelter', (16.9, 15.0), 3), ('shelter', (16.9, -18.0), 3), ('shelter', (91.0, 12.0), 3), ('stall', (97.0, 0.0), 3), ('terrace', (99.0, -11.0), 3)]
    lines, reach = ((3.6, -7.225), 0.0), 34
    rooms = (400, 460)                                     # (the hall shines out over its apron: as long as its near model is drawn)
    materials = [l for l in """material moss            -1 0.082 0.056 0.118
material skin            -6 0.86 0.86 0.85
material skin_c          -1 0.80 0.80 0.79 night room 0.10 0.085 0.06
material soffit          26 1.35 1.13 0.86 tile 2.6 night room 0.15 0.095 0.045
material soffit_far      -1 0.52 0.37 0.22 night room 0.26 0.155 0.07
material hall_far        -1 0.075 0.10 0.125 night window 0.80 0.50 0.24
material floor_h         67 0.80 0.78 0.75 tile 2.6 own 0.020 0.019 0.017 night room 0.10 0.072 0.040
material lens_far        -1 0.34 0.40 0.45 night room 0.40 0.27 0.15
material sofa_n          29 0.20 0.36 0.50 tile 0.6
material carpet_n        29 0.17 0.30 0.37 tile 1.1
material sign_y          -1 0.95 0.62 0.03 glow 0.42 0.25 0.012 day
material sign_w          -1 0.030 0.032 0.036 glow 1.5 1.55 1.65 night lamp 0 1
material ink             -1 0.012 0.012 0.014
material ink_w           -1 0.92 0.93 0.95 glow 0.42 0.44 0.47 day""".split('\n')]

    def art(s):
        """The garden's middle: three ribbons that leave the ground one after another and go up round each other, as what takes off here does."""
        import highmill_lib as lib, highmill_neon as neon, kit_lib as K
        n = (90, 30, 12)[K.LOD]; cx, cz = 46.0, 0.0; T = math.tau
        for k in range(3):
            P_, O = [], []
            for i in range(n + 1):
                t = i / n; a = T * (k / 3 + 0.78 * t); r = 13.0 - 10.2 * t ** 0.85 + 5.5 * max(0.0, t - 0.72) ** 1.2 * 3; y = 0.05 + (17.0 + 2.2 * k) * t ** 1.9; P_.append((cx + r * math.sin(a), y, cz + r * math.cos(a))); O.append(K.norm((math.sin(a), 0.55 * t, math.cos(a))))
            neon.ribbon('skin', P_, O, 1.5, 0.16, ('neon_c', 'neon_w', 'neon_v')[k], 0.16)
            for i in range(0, n + 1, 9):
                p = P_[i]
                if K.LOD == 0 and p[1] < 2.4: K.solid((p[0] - 0.7, 0, p[2] - 0.7), (p[0] + 0.7, p[1] + 0.6, p[2] + 0.7))
        if K.LOD == 0:
            K.nograss(-87, -152, 34, 152)                          # (the hall's floor: nothing grows through it)
            K.P.col += neo_purple.copses()
        with K.move(cx, 0, cz): neon.revolve('band_l', ((14.6, 0.0), (14.55, 0.10), (14.2, 0.12)), (72, 30, 14)[K.LOD]); lib.lid('water', neon.circle(14.2, (72, 30, 14)[K.LOD]), 0.06); lib.lid('black', neon.circle(14.2, (40, 20, 10)[K.LOD]), 0.02)
        if K.LOD == 0:
            for k in range(6): a = T * k / 6; lib.up_light((cx + 11 * math.sin(a), 0.4, cz + 11 * math.cos(a)), (-0.6 * math.sin(a), 1, -0.6 * math.cos(a)), 3.0, 18, 46, 34)
            # stone posts before the hall, where nobody is to drive in
            for z in [-73.5 + 7.0 * i for i in range(22)]:
                if min(abs(z - c) for c in (3.1, -3.1, 62, -62)) < 2.2: continue
                K.cyl('band_l', (4.2, 0, z), (4.2, 0.78, z), 0.16, 14); K.cyl('neon_w', (4.2, 0.70, z), (4.2, 0.73, z), 0.163, 14, caps=False); K.solid((4.05, 0, z - 0.16), (4.35, 0.78, z + 0.16))

    # its violet trees, lavender and heath
    def tone(s, x, z, kind): return neo_purple.tone(x, z, kind)
    def shrub(s, R, x, z, rim, k, y): return neo_purple.shrub(R, x, z, rim, k, y)
    def heath(s): return neo_purple.heath()

    def people(s, node, link, out):
        import neo_airhall
        neo_airhall.people(s, node, link, out)


QUARTERS = {q.id: q for q in (Lake(), North(), Heights(), Airport())}

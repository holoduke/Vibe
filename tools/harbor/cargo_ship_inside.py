# INSIDE (run by make_cargo_ship.py): the vehicle deck, the stairs, the corridor, mess and galley, a cabin, the engine control
# room, the wheelhouse. Every zone is `d<metres>_...`: drawn only from near by.
WARM, COOL = 'warm', 'cool'
def side_in(x): return min(width(x, HOLD + .2), width(x, 6.6)) - .42
def hold():
    x0, x1 = -47.4, 27.0
    with fine('hold', 70):
        deck_plate('nonskid', x0, x1, HOLD, step=2, fn=lambda x, z: side_in(x), under='dark')
        X = sorted(set([x0] + [-46 + 2*i for i in range(37)] + [7, 13, x1])); X = [x for x in X if x <= x1]
        for a, b in zip(X, X[1:]):
            for s in (-1, 1):
                if s > 0 and a >= 7 and b <= 13: continue
                P = [(a, s*side_in(a), HOLD), (b, s*side_in(b), HOLD), (b, s*side_in(b), DECK - .1), (a, s*side_in(a), DECK - .1)]; P = P if s > 0 else P[::-1]
                quad('white', *P)
        for x in [x for x in X if x not in (x0, x1) and abs(x - 7) > .1 and abs(x - 13) > .1]:
            w = side_in(x); beam('white', (x, -w, DECK - .36), (x, w, DECK - .36), .10, .50, .01); beam('white', (x, -w, DECK - .60), (x, w, DECK - .60), .26, .03, .003)
            for s in (-1, 1):
                if s > 0 and 7 < x < 13: continue
                cbox('white', (x - .05, min(s*w, s*(w - .26)), HOLD), (x + .05, max(s*w, s*(w - .26)), DECK - .2), .008); cbox('white', (x - .11, s*(w - .27) - .015, HOLD), (x + .11, s*(w - .27) + .015, DECK - .3), .004)
                tri2('white', (x, s*(w - .2), DECK - .6), (x, s*(w - 1.0), DECK - .6), (x, s*(w - .2), DECK - 1.4))
        for y in (-2.4, 2.4): beam('white', (x0, y, DECK - .40), (x1, y, DECK - .40), .12, .6, .01)
        wall((x1, side_in(x1)), (x1, -side_in(x1)), HOLD, DECK - .1, out='white', inn=None); quad('white', (x0, -7.3, HOLD), (x0, 7.3, HOLD), (x0, 7.3, DECK - .1), (x0, -7.3, DECK - .1)); BOX((x0 - .2, -7.4, HOLD), (x0, 7.4, DECK))
        with at(x1, 0, 0, -90): words('grey', '417', (0, -.012, 5.3), (1, 0, 0), (0, 0, 1), 1.0); words('grey', 'NO SMOKING', (0, -.012, 4.35), (1, 0, 0), (0, 0, 1), .42); door_(-4.4, HOLD, 0, label='FORE PEAK'); wirebox(3.6, 0, HOLD + .9)
        with at(x0, 0, 0, 90):                                   # the stern door from inside: frames, rams, a notice
            cbox('haze2', (-3.4, -.12, HOLD), (3.4, 0, 6.6), .02)
            for x in range(-3, 4): cbox('white', (x*1.0 - .06, -.26, HOLD), (x*1.0 + .06, -.1, 6.5), .015)
            for s in (-1, 1): tube('steel', (s*3.7, -.4, 3.0), (s*3.7, -.4, 4.6), .07, seg=14); tube('haze2', (s*3.7, -.4, 4.4), (s*3.7, -.4, 6.4), .13, seg=16)
            words('sigred', 'STERN DOOR', (0, -.27, 5.4), (1, 0, 0), (0, 0, 1), .4)
        # lane marks, lashing pots, lamps, trays and pipes along her length
        for y in (-3.3, 3.3):
            for i in range(24): a = -46 + i*3; box('yellow', (a, y - .05, HOLD + .002), (a + 1.9, y + .05, HOLD + .004)) if not (a > 5 and a < 13 and y > 0) else None
        for i in range(8): quad('yellow' if i % 2 else 'black', (7.0 + i*.75, 5.6, HOLD + .003), (7.75 + i*.75, 5.6, HOLD + .003), (7.75 + i*.75, 7.7, HOLD + .003), (7.0 + i*.75, 7.7, HOLD + .003))
        for k, x in enumerate(range(-44, 27, 5)):
            for y in (-3.6, 3.6): lampstrip(x, y, DECK - .62, 'x', 1.5, None, 'tube')
            if x < 24: LAMP((x, 0, 6.05), 11.5, COOL, 13)
        for y, g, r in ((-6.0, 'red', .09), (-5.7, 'haze2', .06), (-5.5, 'haze2', .045), (5.9, 'haze2', .08)): tube(g, (x0 + .1, y, DECK - .75), (17, y, DECK - .75), r, seg=10, caps=False)
        for x in range(-42, 17, 6): beam('haze2', (x, -6.15, DECK - .86), (x, -5.4, DECK - .86), .04, .03); tube('red', (x + 2, -6.0, DECK - .78), (x + 2, -6.0, DECK - 1.0), .02, seg=6); lathe('brass', (x + 2, -6.0, DECK - 1.06), [(.05, 0), (.05, .02), (.015, .05)], 10, True, False)
        cabletray((x0 + .2, 5.35, DECK - .70), (20, 5.35, DECK - .70), .4, 6)
        for x in (-38, -10, 20): wirebox(x + .6, -side_in(x) + .28 if x < 0 else -side_in(x + 1) + .28, HOLD + .9, 180)
        for x in (-14, 2, 16.5):
            with at(x, -(side_in(x) - .28), 0, 180): lathe('red', (.9, -.16, HOLD), [(.09, 0), (.09, .5), (.03, .56), (.03, .64)], 14, True, True); box('white', (.55, -.012, 4.2), (1.25, 0, 4.6)); words('sigred', 'EXTINGUISHER', (.9, -.014, 4.4), (1, 0, 0), (0, 0, 1), .08)
    with fine('pots', 24):
        for x in range(-44, 25, 3):
            for y in (-2.3, 0, 2.3): tube('dark2', (x, y, HOLD), (x, y, HOLD + .008), .10, seg=12); beam('steel', (x - .08, y, HOLD + .012), (x + .08, y, HOLD + .012), .02, .02, .002)
        for x in range(-45, 26, 2):
            for s in (-1, 1): w = side_in(x) - .28; path('chain', [(x, s*w, 3.9), (x + .1, s*(w - .03), 3.2), (x + .2, s*w, 3.9)], .013, 5) if (x % 4) == 3 and not (s > 0 and 4 < x < 15) else None
    with fine('holdcargo', 95):
        lorry(-3.5, -.1 - 0, HOLD, 0); lorry(-13.5, -1.4, HOLD, 0); lorry(-14.2, 5.0, HOLD, 180, False, lambda: crates(-1.3, 0, 1.26, 0, (3, 2, 1), (1.4, 1.05, .8), True, 11))
        jeep_(-4.4, 5.3, HOLD, 180); jeep_(1.3, 5.3, HOLD, 180); iso(-40.6, 4.7, HOLD, 'olive', 0, '417 150'); iso(-40.6, -4.7, HOLD, 'sand', 0, '417 151'); lorry(-41.2, 0, HOLD, 0)
        crates(-3.6, -5.6, HOLD, 0, (4, 2, 3), seed=21); crates(3.2, -5.6, HOLD, 0, (4, 2, 2), seed=22); crates(18.2, -4.6, HOLD, 0, (4, 2, 3), seed=23); crates(18.2, 4.4, HOLD, 0, (4, 2, 2), seed=24); crates(23.4, 0, HOLD, 90, (4, 2, 3), seed=25); crates(-14.0, -5.7, HOLD, 0, (3, 2, 2), seed=26)
        for i in range(5):
            for j in range(2): drum(10.2 + i*.64, -6.6 + j*.64, HOLD, 'olive')
        BOX((9.9, -6.95, HOLD), (13.1, -5.6, HOLD + .9))
    # the casings each side of the lane: the stair, the engine control room
    with fine('casing', 80):
        z1 = DECK - .1
        wall((-30, -4.4), (-21.2, -4.4), HOLD, z1, [(7.35, 8.35, HOLD, HOLD + 2.05, 'door')], out='white'); wall((-21.2, -7.75), (-21.2, -4.4), HOLD, z1, out='white'); wall((-30, -4.4), (-30, -7.75), HOLD, z1, out='white')
        with at(-30, -4.4): door_(7.0, HOLD, 0, label='STAIR', open_=160); words('navy', 'STAIR  TO  DECK', (5.2, -.012, 5.0), (1, 0, 0), (0, 0, 1), .24)
        quad('lining', (-21.3, -7.6, HOLD), (-30, -7.6, HOLD), (-30, -7.6, z1), (-21.3, -7.6, z1))
        stairs(-22.75, -28.75, -6.25, -5.05, HOLD, DECK); lampstrip(-25.4, -7.45, 6.3, 'x', 1.0, (6, WARM, 5)); lampstrip(-22.0, -5.7, z1, 'y', 1.0, (6, WARM, 5))
    ecr()
def panel_desk(x0, x1, y, z, turn=0, cell='console', part=(0, 0, 1, 1), h=.92, g='desk'):
    """A sloping console that looks to -y, its panel from the sheet; it stands from x0 to x1 with its front at y = 0."""
    with at((x0 + x1)/2, y, z, turn):
        w = (x1 - x0)/2; P = [(0, 0), (0, h - .18), (.10, h - .12), (.52, h + .16), (.62, h + .16), (.62, 0)]
        for a, b in zip(P[1:], P[2:]): quad(g, (-w, a[0], a[1]), (w, a[0], a[1]), (w, b[0], b[1]), (-w, b[0], b[1]))
        quad('desk2', (-w, .06, 0), (w, .06, 0), (w, .06, h - .2), (-w, .06, h - .2)); quad(g, (-w, 0, h - .2), (w, 0, h - .2), (w, 0, h - .12), (-w, 0, h - .12)); quad(g, (-w, 0, h - .12), (w, 0, h - .12), (w, .10, h - .115), (-w, .10, h - .115))
        for s in (-1, 1):
            for i in range(1, len(P) - 1): t = [(s*w, *p) for p in (P[0], P[i], P[i + 1])]; tri(g, *(t if s > 0 else t[::-1]))
        n = max(1, round((x1 - x0)/.62))
        for i in range(n):
            u0, u1 = i/n, (i + 1)/n; X0, X1 = -w + .03 + (2*w - .06)*u0, -w + .03 + (2*w - .06)*u1; k = i % 2
            pic(cell, (X0, .125, h - .10), (X1, .125, h - .10), (X1, .505, h + .152), (X0, .505, h + .152), part=(k*.5, part[1] + (i % 3)/3*(part[3] - part[1]) if cell == 'console' else part[1], (k + 1)*.5, part[1] + ((i % 3) + 1)/3*(part[3] - part[1]) if cell == 'console' else part[3]))
        BOX((-w, 0, 0), (w, .62, h + .1))
def screen(cell, c, w, h, face, tilt=12, g='screen'):
    """A flat screen, its middle at c, that looks along `face` (degrees about z from -y), leaning back by tilt."""
    with at(*c, face):
        t = math.radians(tilt); u = Vector((0, math.sin(t), math.cos(t))); r = Vector((1, 0, 0)); n = r.cross(u)
        a = [r*(x*(w/2 + .025)) + u*(y*(h/2 + .025)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; b = [p - n*.05 for p in a]
        quad('black', *a); quad('black', *b[::-1]); [quad('black', b[i], b[(i + 1) % 4], a[(i + 1) % 4], a[i]) for i in range(4)]
        pic(cell, *[r*(x*w/2) + u*(y*h/2) + n*.003 for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))], g=g)
        beam('black', -n*.05, Vector((0, .10, -h*.62)), .06, .04)
def chair(x, y, z, turn=0, arms=True):
    """A pedestal chair that faces +x (before the turn)."""
    with at(x, y, z, turn):
        lathe('steel', (0, 0, 0), [(.24, 0), (.24, .02), (.05, .05), (.04, .50)], 20, False, False); cbox('seat', (-.24, -.24, .50), (.24, .24, .60), .045); beam('seat', (-.24, 0, .58), (-.34, 0, 1.18), .44, .09, .04)
        if arms: [cbox('black', (-.20, s*.27 - .03, .72), (.16, s*.27 + .03, .76), .012) or tube('steel', (-.05, s*.27, .55), (-.05, s*.27, .73), .015, seg=8) for s in (-1, 1)]
        BOX((-.25, -.25, 0), (.25, .25, .6))
def ecr():
    x0, x1, y0, y1, z1 = -32.0, -22.0, 3.6, 7.5, DECK - .1
    with fine('casing', 80):
        wall((x0, y0), (x1, y0), HOLD, z1, [(8.05, 9.0, HOLD, HOLD + 2.05, 'door'), (2.2, 4.4, 3.75, 4.85, 'win'), (4.7, 6.9, 3.75, 4.85, 'win')], out='white')
        wall((x1, y0), (x1, y1 + .2), HOLD, z1, out='white'); wall((x0, y1 + .2), (x0, y0), HOLD, z1, out='white')
        with at(x0, y0): door_(7.7, HOLD, 0, label='CONTROL', open_=160); words('navy', 'ENGINE CONTROL ROOM', (4.6, -.012, 5.3), (1, 0, 0), (0, 0, 1), .22)
    with fine('ecr', 40):
        slab('lino', None, x0 + .1, y0 + .1, x1 - .1, y1, HOLD + .012, .01, edge=None, solid_=False); quad2('lining', (x0, y1, HOLD), (x1, y1, HOLD), (x1, y1, z1), (x0, y1, z1)); BOX((x0, y1, HOLD), (x1, y1 + .2, z1)); slab(None, 'panel', x0 + .1, y0 + .1, x1 - .1, y1, 5.35, .04, edge=None)
        # switchboards along the ship's side, the desk in front of the windows, two screens, the mimic on the after wall
        with at(-27.0, y1 - .55):
            cbox('cabinet', (-3.6, 0, HOLD + .06), (3.6, .55, 4.85), .02); box('dark2', (-3.6, .02, HOLD), (3.6, .5, HOLD + .06)); BOX((-3.6, 0, HOLD), (3.6, .55, 4.85))
            for i in range(3): pic('board', (-3.55 + i*2.4, -.004, 2.75), (-1.20 + i*2.4, -.004, 2.75), (-1.20 + i*2.4, -.004, 4.78), (-3.55 + i*2.4, -.004, 4.78))
            for i in range(13): box('steel', (-3.6 + i*.6 - .006, -.012, 2.7), (-3.6 + i*.6 + .006, 0, 4.82))
            box('rubber', (-3.6, -.9, HOLD + .013), (3.6, -.05, HOLD + .022))
        with at(-27.3, 4.35, HOLD, 180): panel_desk(-1.9, 1.9, -.0, 0)
        for i, c in enumerate(('mimic', 'mimic', 'radar')): screen(c, (-28.4 + i*1.1, 3.98, 3.95), .56, .42, 180)
        with at(x0 + .12, 5.4, 0, 90): box('black', (-1.02, -.05, 3.55), (1.02, 0, 5.05)); pic('mimic', (-.98, -.054, 3.6), (.98, -.054, 3.6), (.98, -.054, 5.0), (-.98, -.054, 5.0), g='screen')
        chair(-28.1, 5.1, HOLD, -90); chair(-26.4, 5.2, HOLD, -75); cbox('desk2', (-23.3, 6.2, HOLD), (-22.2, 7.4, HOLD + .75), .02); BOX((-23.3, 6.2, HOLD), (-22.2, 7.4, HOLD + .75)); mug(-22.7, 6.6, HOLD + .75); binders(-22.35, 6.4, HOLD + .75, 6)
        for x in (-29.6, -24.6): lampstrip(x, 5.4, 5.31, 'x', 1.2, (5.5, WARM, 5))
def mug(x, y, z, g='ivory'): lathe(g, (x, y, z), [(.036, 0), (.040, .09), (.035, .09), (.032, .012), (0, .012)], 14, True, False); loop(g, (x + .05, y, z + .045), .026, .006, 'y', 10, 5)
def binders(x, y, z, n, turn=90):
    with at(x, y, z, turn):
        for i in range(n): cbox(('navy', 'sigred', 'black', 'ivory', 'green')[i % 5], (i*.075, 0, 0), (i*.075 + .068, .26, .30), .006); box('ivory', (i*.075 + .012, -.002, .15), (i*.075 + .056, 0, .25))
def table(x, y, z, L, w, turn=0):
    with at(x, y, z, turn):
        cbox('laminate', (-L/2, -w/2, .72), (L/2, w/2, .76), .012); beam('steel', (-L/2, -w/2, .755), (L/2, -w/2, .755), .02, .03); beam('steel', (-L/2, w/2, .755), (L/2, w/2, .755), .02, .03)
        for a in (-L/2 + .3, L/2 - .3): tube('steel', (a, 0, 0), (a, 0, .72), .04, seg=14); tube('steel', (a, 0, 0), (a, 0, .02), .20, seg=20)
        BOX((-L/2, -w/2, 0), (L/2, w/2, .76))
def bench(x, y, z, L, turn=0):
    with at(x, y, z, turn): cbox('desk2', (-L/2, -.20, 0), (L/2, .20, .38), .01); cbox('seat', (-L/2, -.22, .38), (L/2, .22, .47), .03); BOX((-L/2, -.22, 0), (L/2, .22, .45))
def living():
    z, top = D2, D3 - .1; f = z + .012
    with fine('house', 60):
        # the corridor and its doors; the stair hall opens to it, the mess and the cabin too
        slab('lino', None, -33.88, -6.38, -28.95, 6.38, f, .01, edge=None, solid_=False); slab('lino', None, -22.6, -6.38, -16.12, 6.38, f, .01, edge=None, solid_=False); slab('lino', None, -28.95, -5.0, -22.6, 6.38, f, .01, edge=None, solid_=False); slab('lino', None, -28.95, -6.38, -22.6, -6.3, f, .01, edge=None, solid_=False)
        wall((-16.12, -.74), (-33.88, -.74), z, top, [(14.0, 15.05, z, z + 2.1, 'door'), (3.6, 4.55, z, z + 2.05, 'door')], out='lining', t=.08)
        wall((-33.88, .74), (-16.12, .74), z, top, [(13.2, 14.15, z, z + 2.05, 'door')], out='lining', t=.08)
        with at(-33.88, .74):
            for x, n in ((2.4, 'STORE'), (5.4, 'SICK BAY'), (8.6, 'WORKSHOP')): cabin_door(x, z, 0, n)
            cabin_door(12.8, z, 0, 'CREW 1', 150)
        with at(-16.12, -.74, 0, 180): cabin_door(7.2, z, 0, 'DRY STORE'); cabin_door(4.96, z, 0, 'MESS', 150)
        for x in (-31.5, -27.2, -23.0, -18.6): lampstrip(x, 0, top, 'x', 1.1, (5.2, WARM, 4.0))
        for s in (-1, 1): tube('steel', (-33.6, s*.66, 7.95), (-31.3 if s < 0 else -21.0, s*.66, 7.95), .018, seg=8); tube('steel', (-30.0 if s < 0 else -19.4, s*.66, 7.95), (-21.0 if s < 0 else -16.4, s*.66, 7.95), .018, seg=8)
        for y, r, g in ((-.5, .045, 'red'), (-.38, .03, 'white'), (.5, .05, 'white')): tube(g, (-33.8, y, 9.58), (-16.2, y, 9.58), r, seg=8, caps=False)
        cabletray((-33.8, .28, 9.60), (-16.2, .28, 9.60), .24, 5)
        for x in (-25.6,): wirebox(x, .74, z + .9)
        with at(-29.2, .74): box('ivory', (0, -.012, 8.2), (.8, 0, 9.1)); pic('coast', (.05, -.014, 8.5), (.75, -.014, 8.5), (.75, -.014, 9.05), (.05, -.014, 9.05)); words('navy', 'YOU ARE HERE', (.4, -.015, 8.35), (1, 0, 0), (0, 0, 1), .08)
        # ---- the stair hall
        wall((-23.0, -6.38), (-23.0, -.82), z, top, out='lining', t=.08)
        with zone('d60_house'): rails([(-29.0, -4.98), (-22.65, -4.98)], z, 1.0, 'steel'); rails([(-22.62, -4.98), (-22.62, -6.3)], z, 1.0, 'steel')
        stairs(-28.75, -24.55, -4.62, -3.48, z, D3); lampstrip(-31.6, -3.2, top, 'y', 1.2, (6.5, WARM, 6)); lampstrip(-25.4, -2.0, top, 'x', 1.2, (6.5, WARM, 6))
        with at(-23.08, -2.2, 0, -90): words('navy', 'BRIDGE UP', (0, -.012, 8.8), (1, 0, 0), (0, 0, 1), .17)
        with at(-33.86, -3.6, 0, 90):                         # life jackets on their hooks
            for i in range(5): tube('steel', (-1.2 + i*.55, 0, 8.72), (-1.2 + i*.55, -.08, 8.74), .012, seg=6); cbox('orange', (-1.38 + i*.55, -.16, 8.10), (-1.02 + i*.55, -.02, 8.70), .05); box('ivory', (-1.36 + i*.55, -.163, 8.44), (-1.04 + i*.55, -.158, 8.50)); tube('black', (-1.38 + i*.55, -.165, 8.28), (-1.02 + i*.55, -.165, 8.28), .012, seg=6)
        # ---- D3: the hall round the stair, its doors shut
        z3 = D3; slab('lino', None, -31.88, -5.48, -28.95, -.85, z3 + .012, .01, edge=None, solid_=False); slab('lino', None, -24.45, -5.48, -23.2, -.85, z3 + .012, .01, edge=None, solid_=False); slab('lino', None, -28.95, -5.48, -24.45, -4.68, z3 + .012, .01, edge=None, solid_=False); slab('lino', None, -28.95, -3.42, -24.45, -.85, z3 + .012, .01, edge=None, solid_=False)
        wall((-31.88, -.82), (-23.1, -.82), z3, D4 - .1, out='lining', inn=None, t=.08); wall((-23.1, -.82), (-23.1, -5.48), z3, D4 - .1, out='lining', inn=None, t=.08)
        with at(-31.88, -.82): cabin_door(1.4, z3, 0, 'CAPTAIN'); cabin_door(4.2, z3, 0, 'CHIEF ENG'); cabin_door(7.0, z3, 0, 'MATE'); box('ivory', (5.1, -.012, 11.1), (6.0, 0, 11.75)); pic('chart', (5.13, -.014, 11.13), (5.97, -.014, 11.13), (5.97, -.014, 11.72), (5.13, -.014, 11.72))
        rails([(-28.9, -4.72), (-24.5, -4.72)], z3, 1.0, 'steel'); rails([(-28.9, -3.38), (-24.5, -3.38)], z3, 1.0, 'steel') ; stairs(-28.75, -24.55, -4.62, -3.48, z3, D4); lampstrip(-30.4, -3.0, D4 - .1, 'y', 1.2, (6, WARM, 5)); lampstrip(-25.4, -2.0, D4 - .1, 'x', 1.2, (6, WARM, 5))
    mess(z, top); cabin(z, top)
def mess(z, top):
    x0, x1, y0, y1 = -22.92, -16.12, -6.38, -.82
    with fine('mess', 45):
        slab(None, 'panel', x0, y0, x1, y1, top - .12, .03, edge=None, solid_=False)
        for x, y in ((-21.4, -4.9), (-19.2, -4.9)):
            table(x, y, z, 1.5, .8, 90)
            for s in (-1, 1): bench(x + s*.72, y, z, 1.6, 90)
            mug(x + .1, y + .3, z + .76); mug(x - .15, y - .4, z + .76, 'navy'); lathe('steel', (x, y, z + .76), [(.10, 0), (.10, .012), (.02, .02), (.02, .10), (0, .11)], 14, False, False)
            for d in (-.45, .5): lathe('ivory', (x - .12, y + d, z + .76), [(.06, 0), (.12, .018), (.118, .022), (.05, .006), (0, .006)], 20, False, False)
            for k in range(3): lathe(('sigred', 'yellow', 'ivory')[k], (x + .05 + k*.06, y, z + .86), [(.022, 0), (.022, .10), (.009, .13), (0, .135)], 10, True, False)
        # the galley: a serving counter, behind it range, sink, shelves with pans, the refrigerator
        cx = -17.75
        cbox('steel', (cx - .3, y0, z + .86), (cx + .3, -2.2, z + .91), .01); cbox('laminate', (cx - .24, y0, z), (cx + .24, -2.2, z + .86), .01); BOX((cx - .3, y0, z), (cx + .3, -2.2, z + .91)); [tube('steel', (cx - .42, y0 + .05, z + h), (cx - .42, -2.25, z + h), .014, seg=8) for h in (.80, .84)]
        for k in range(4): cbox('steel', (cx - .2, y0 + .35 + k*.75, z + .91), (cx + .2, y0 + .95 + k*.75, z + .93), .008); lathe('steel', (cx, y0 + .65 + k*.75, z + .93), [(.15, 0), (.16, .12), (.17, .125), (.02, .16), (0, .17)], 20, False, False)
        with at(x1, -3.8, 0, -90):
            for i, (a, b) in enumerate(((-2.5, -1.5), (-1.48, -.5), (-.48, .7), (.72, 1.7))): cbox('steel', (a, -.62, z + .08), (b, 0, z + .9), .012); box('dark2', (a, -.56, z), (b, 0, z + .08)); beam('steel', (a + .15, -.65, z + .74), (b - .15, -.65, z + .74), .02, .025)
            box('steel', (-2.5, -.02, z + .9), (1.7, 0, z + 1.35)); BOX((-2.5, -.62, z), (1.7, 0, z + .9))
            for i in range(4): a, b = -1.23 + (i % 2)*.46, -.44 + (i//2)*.27; lathe('dark2', (a, b, z + .9), [(.10, 0), (.10, .012), (.03, .012), (0, .012)], 20, False, False)
            lathe('steel', (-1.23, -.44, z + .912), [(.13, 0), (.13, .20), (.125, .2), (.12, .02), (0, .02)], 22, True, False); lathe('dark2', (-.77, -.17, z + .912), [(.12, 0), (.14, .05), (.135, .05), (.11, .01), (0, .01)], 22, True, False); beam('dark2', (-.65, -.2, z + .95), (-.36, -.32, z + .97), .025, .015)
            cbox('dark2', (-.3, -.5, z + .895), (.5, -.12, z + .905), .01); path('steel', [(.1, -.08, z + .9), (.1, -.08, z + 1.16), (.1, -.26, z + 1.18), (.1, -.28, z + 1.10)], .014, 8)
            cbox('steel', (-1.65, -.7, z + 1.95), (-.35, 0, z + 2.25), .03); box('tube', (-1.4, -.5, z + 1.94), (-.6, -.3, z + 1.95))
            for i in range(6): tube('steel', (-.05 + i*.26, -.10, z + 1.72), (-.05 + i*.26, -.10, z + 1.5), .008, seg=5); lathe('steel', (-.05 + i*.26, -.10, z + 1.30), [(.06 + .01*(i % 3), 0), (.08 + .01*(i % 3), .12), (.075, .12), (.05, .01), (0, .01)], 16, True, False)
            box('steel', (-.2, -.14, z + 1.72), (1.6, -.10, z + 1.74))
        cbox('white', (x1 - .75, -1.75, z), (x1 - .05, -.90, z + 1.85), .03); beam('steel', (x1 - .78, -1.62, z + .8), (x1 - .78, -1.62, z + 1.4), .02, .03); BOX((x1 - .75, -1.75, z), (x1, -.9, z + 1.85))
        with at(-20.2, -.82):                                  # the notice board, the clock, the television
            pass
        with at(-21.0, -.83): cbox('corkboard', (-1.2, -.025, z + 1.05), (.2, 0, z + 1.85), .008); [box(('ivory', 'yellow', 'ivory', 'flagb')[k % 4], (-1.1 + k*.30, -.028, z + 1.2 + .22*(k % 2)), (-.88 + k*.30, -.024, z + 1.48 + .22*(k % 2))) for k in range(4)]
        with at(x0, -4.6, 0, 90): box('black', (-.62, -.07, z + 1.35), (.62, -.01, z + 2.05)); pic('coast', (-.6, -.073, z + 1.37), (.6, -.073, z + 1.37), (.6, -.073, z + 2.03), (-.6, -.073, z + 2.03), g='screen2')
        tube('ivory', (x0 + .01, -2.6, z + 2.15), (x0 + .05, -2.6, z + 2.15), .16, seg=26); beam('black', (x0 + .055, -2.6, z + 2.15), (x0 + .055, -2.5, z + 2.2), .012, .008); beam('black', (x0 + .055, -2.6, z + 2.15), (x0 + .055, -2.62, z + 2.28), .010, .008)
        for x in (-21.6, -19.2, -17.0): lampstrip(x, -3.8, top - .15, 'y', 1.3, (6.0, WARM, 3.6))
def cabin(z, top):
    x0, x1, y0, y1 = -22.92, -16.12, .82, 6.38
    with fine('cabin', 40):
        wall((-23.0, .82), (-23.0, 6.38), z, top, out='lining', inn='lining', t=.08); slab(None, 'panel', x0, y0, x1, y1, top - .12, .03, edge=None, solid_=False)
        for bx, turn in ((-22.42, 0), (-16.62, 0)):
            for y in (5.35, 3.25) if bx < -20 else (5.35, 3.25):
                for h in (.42, 1.42):
                    cbox('leaf', (bx - .46, y - 1.0, z + h - .10), (bx + .46, y + 1.0, z + h), .015); cbox('mattress', (bx - .42, y - .96, z + h), (bx + .42, y + .96, z + h + .13), .04); cbox('blanket', (bx - .43, y - .97, z + h + .05), (bx + .43, y + .42, z + h + .16), .035); cbox('ivory', (bx - .28, y + .52, z + h + .12), (bx + .28, y + .90, z + h + .22), .05)
                    s = 1 if bx < -20 else -1; beam('leaf', (bx + s*.45, y - .95, z + h + .13), (bx + s*.45, y + .45, z + h + .13), .025, .20, .006); cbox('tube', (bx - .1, y + .985, z + h + .62), (bx + .1, y + .995, z + h + .67), .004)
                for a in (-1.0, 1.0): cbox('leaf', (bx - .46, y + a - .02, z), (bx + .46, y + a + .02, z + 2.05), .006)
                [tube('steel', ((bx + (.52 if bx < -20 else -.52)), y - .9 + q*.34, z + .3), ((bx + (.52 if bx < -20 else -.52)), y - .9 + q*.34, z + 1.7), .014, seg=8) for q in (0, 1)]; [tube('steel', ((bx + (.52 if bx < -20 else -.52)), y - .9, z + .5 + k*.28), ((bx + (.52 if bx < -20 else -.52)), y - .56, z + .5 + k*.28), .011, seg=6) for k in range(4)]
                BOX((bx - .47, y - 1.02, z), (bx + .47, y + 1.02, z + 1.7))
        for i in range(3): a = -22.7 + i*.62; cbox('cabinet', (a, .86, z + .06), (a + .60, 1.38, z + 1.95), .012); [box('black', (a + .18, 1.38, z + 1.6 + k*.05), (a + .42, 1.383, z + 1.62 + k*.05)) for k in range(4)]; tube('steel', (a + .52, 1.38, z + 1.05), (a + .52, 1.41, z + 1.05), .02, seg=10)
        BOX((-22.75, .84, z), (-20.8, 1.4, z + 2))
        table(-19.5, 5.7, z, 1.3, .7, 0); chair(-19.5, 4.95, z, 90, False); binders(-19.9, 5.95, z + .76, 4, 0); mug(-19.2, 5.7, z + .76); pic('chart', (-19.7, 5.42, z + .764), (-19.25, 5.42, z + .764), (-19.25, 5.75, z + .764), (-19.7, 5.75, z + .764))
        cbox('white', (-16.7, .95, z + .72), (-16.15, 1.6, z + .88), .04); lathe('steel', (-16.42, 1.28, z + .80), [(.16, .082), (.12, .02), (0, .02)], 20, False, False); path('steel', [(-16.2, 1.28, z + .88), (-16.2, 1.28, z + 1.05), (-16.32, 1.28, z + 1.05)], .012, 8); box('mirror', (-16.13, .95, z + 1.2), (-16.125, 1.6, z + 1.85)); BOX((-16.7, .9, z), (-16.12, 1.65, z + .88))
        for y in (2.2, 4.6): lampstrip(-19.5, y, top - .15, 'x', 1.2, (5.5, WARM, 4.5))
def bridge():
    z = D4 + .012; f, r = -16.72, -29.48; H = ROOF - .12
    with fine('bridge', 75):
        slab('lino', None, r, -5.68, -28.95, 5.68, z, .01, edge=None, solid_=False); slab('lino', None, -24.45, -5.68, f, 5.68, z, .01, edge=None, solid_=False); slab('lino', None, -28.95, -3.42, -24.45, 5.68, z, .01, edge=None, solid_=False); slab('lino', None, -28.95, -5.68, -24.45, -4.68, z, .01, edge=None, solid_=False)
        rails([(-28.9, -3.38), (-24.5, -3.38)], D4, 1.0, 'steel'); rails([(-28.9, -4.72), (-24.5, -4.72)], D4, 1.0, 'steel'); rails([(-28.95, -4.7), (-28.95, -3.4)], D4, 1.0, 'steel')
        # the front console: two wings and the middle, screens standing on it
        for a, b in ((-4.7, -1.7), (-1.5, 1.5), (1.7, 4.7)):
            with at(-17.95, (a + b)/2, D4, -90): panel_desk(-(b - a)/2, (b - a)/2, 0, 0)
        for y, c in ((-4.0, 'mimic'), (-2.6, 'radar'), (2.6, 'radar'), (4.0, 'chart')): screen(c, (-17.55, y, D4 + 1.42), .62, .47, -90, 8, 'screen2' if c == 'chart' else 'screen')
        for y in (-.75, .75): screen('mimic' if y < 0 else 'radar', (-17.5, y, D4 + 1.34), .46, .35, -90, 8)
        # the helm: a pedestal with a small wheel, the compass above, the telegraph levers beside it
        with at(-19.35, 0, D4, 0):
            cbox('desk', (-.30, -.38, 0), (.30, .38, .95), .04); quad('desk', (-.30, -.38, .95), (.30, -.38, 1.12), (.30, .38, 1.12), (-.30, .38, .95)); pic('console', (-.28, .34, .965), (-.28, -.34, .965), (.27, -.34, 1.118), (.27, .34, 1.118), part=(.5, 0, .75, .34)); BOX((-.45, -.4, 0), (.32, .4, 1.1))
            loop('rubber', (-.42, 0, 1.0), .24, .020, 'x', 36, 10); tube('steel', (-.30, 0, 1.0), (-.44, 0, 1.0), .045, seg=16)
            for k in range(5): a = k*TAU/5 + .3; tube('steel', (-.42, 0, 1.0), (-.42, .23*math.cos(a), 1.0 + .23*math.sin(a)), .011, seg=8)
        lathe('dark2', (-18.9, 0, ROOF - .42), [(0, 0), (.13, .02), (.15, .14), (.10, .30)], 22, False, False)
        with at(-18.65, -.95, D4 + .95):
            for s in (-.06, .06): beam('steel', (0, s, 0), (-.06, s, .20), .018, .03); ball('sigred' if s > 0 else 'black', (-.065, s, .22), .032, 14, 8)
        chair(-19.9, -2.6, D4, 0); chair(-19.9, 2.6, D4, 0)
        # the overhead panel with dials and handsets, the flag locker, the chart corner behind its curtain rail
        with at(-17.05, 0, 0, -90):
            for x in (-3.4, 0, 3.4): cbox('desk', (x - 1.3, -.42, 14.86), (x + 1.3, -.10, 15.2), .02); pic('board', (x - 1.25, -.424, 14.88), (x + 1.25, -.424, 14.88), (x + 1.25, -.424, 15.18), (x - 1.25, -.424, 15.18), part=(0, .05, 1, .27))
            for x in (-1.9, 1.9): cbox('black', (x - .04, -.40, 14.55), (x + .04, -.34, 14.78), .012); path('black', [(x + .03*math.sin(k*1.2), -.36 + .03*math.cos(k*1.2), 14.86 - k*.012) for k in range(26)], .005, 4)
        with at(-26.6, 4.9, D4):
            cbox('timber2', (-1.6, -.65, .90), (1.6, .65, .95), .012); cbox('timber2', (-1.55, -.58, 0), (1.55, .60, .90), .012); BOX((-1.6, -.65, 0), (1.6, .65, .95))
            for k in range(5): box('dark2', (-1.5, -.592, .10 + k*.155), (1.5, -.58, .112 + k*.155)); [beam('brass', (s*.7 - .09, -.60, .18 + k*.155), (s*.7 + .09, -.60, .18 + k*.155), .015, .02) for s in (-1, 1)]
            pic('chart', (-.75, -.52, .953), (.45, -.52, .953), (.45, .38, .953), (-.75, .38, .953)); beam('steel', (-.3, -.1, .958), (.25, .12, .958), .04, .006, .001); tube('brass', (.6, -.2, .958), (.75, .1, .958), .007, seg=6); mug(1.1, .2, .95); path('dark2', [(-1.3, .5, .95), (-1.3, .5, 1.35), (-1.05, .2, 1.45)], .014, 8); lathe('dark2', (-1.03, .18, 1.34), [(.09, 0), (.05, .10), (.02, .13)], 16, False, False); LAMP((-1.0, .15, 1.3), 2.4, 'warm', .8)
        with at(-29.46, 3.9, 0, 90): cbox('timber2', (-1.2, -.3, D4 + 1.0), (1.4, 0, D4 + 1.03), .006); binders(-1.1, -.28, D4 + 1.03, 9, 0)
        tube('steel', (-24.6, 3.4, 14.95), (-24.6, 5.7, 14.95), .014, seg=8); sheet('curtain', [[(-24.6 + .05*math.sin(i*1.9), 4.6 + i*.055, 14.93 - j*.62) for i in range(20)] for j in range(4)])
        with at(-23.6, 5.66, 0, 180): pass
        with at(-29.46, -1.4, 0, 90):                          # the flag locker, a chronometer pair
            cbox('timber2', (-.1, -.32, D4), (1.5, 0, D4 + 1.2), .01); BOX((-.1, -.32, D4), (1.5, 0, D4 + 1.2))
            for i in range(5):
                for j in range(4): cbox(('flagr', 'flagb', 'flagw', 'flagy')[(i*3 + j) % 4], (-.02 + i*.30, -.325, D4 + .1 + j*.27), (.22 + i*.30, -.29, D4 + .30 + j*.27), .02)
            for q in (.35, .95): tube('brass', (q, -.05, 14.25), (q, 0, 14.25), .15, seg=26); tube('ivory', (q, -.054, 14.25), (q, -.05, 14.25), .13, seg=26); beam('black', (q, -.058, 14.25), (q + .06, -.058, 14.31), .010, .004); beam('black', (q, -.058, 14.25), (q - .02, -.058, 14.36), .008, .004)
        for s in (-1, 1): tube('steel', (-18.12, s*1.6 - .7*s*0, D4 + 1.0), (-18.12, s*4.8, D4 + 1.0), .016, seg=8)
        for x, y in ((-26.6, 1.0), (-22.6, -3.2), (-22.6, 3.2)): lampstrip(x, y, H, 'x', 1.1, None, 'tubedim')
        LAMP((-26.4, .8, H - .3), 6, WARM, 3.0); LAMP((-21.5, 0, H - .3), 6.5, WARM, 2.4); LAMP((-18.2, 0, D4 + 1.9), 3.2, 'screen', .8)

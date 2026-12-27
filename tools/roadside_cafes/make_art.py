"""Blender -b --python tools/roadside_cafes/make_art.py, after baking the base places.

Local coordinates in metres, +Z up. A visitor looks along +Y at each display.
The art sheet is levels/city/places/roadside.jpg, four rows of four framed prints.
"""
import sys
from contextlib import contextmanager
from math import cos, sin, pi, tau
from pathlib import Path
from random import Random

from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'gasstation'))
import make_gasstation as g

ROOT = Path(g.PKG).parent
box, tube, ball = g.box, g.cyl, g.ball
MAT = {
    'print': '54 1 1 1 own .065 .055 .05 nolod clean',
    'brass': '-2 .87 .49 .15', 'chrome': '-4 .85 .88 .9',
    'coal': '-5 .024 .031 .043', 'wood': '26 .69 .38 .19 tile .76',
    'cream': '-1 1 .85 .57', 'cocoa': '-1 .12 .035 .019',
    'berry': '-1 .91 .048 .098', 'pink': '-1 1 .36 .48',
    'amber': '-1 .98 .38 .032', 'lime': '-1 .47 .78 .07',
    'mint': '-1 .063 .68 .62', 'ocean': '-1 .015 .102 .16',
    'pine': '-1 .019 .094 .063', 'basalt': '7 .27 .27 .29 tile .83',
    'copper': '-2 .74 .28 .1', 'lava': '-1 1 .16 .011 glow 2.2 .22 .016 day',
    'ice': '-1 .16 .88 .89 glow .17 1.32 1.4 day',
    'bulb': '-1 1 .74 .34 glow 2.1 1.13 .41 day',
    'type': '-1 1 .85 .58 own .39 .25 .1 nolod clean',
}


@contextmanager
def at(x, y, z, angle=0, tilt=0, scale=1):
    """Instance a local model. Only the outer cardinal frames carry solids."""
    streams, solids = g.G, g.COL
    g.G, g.COL = {}, []
    rot = Matrix.Rotation(angle, 3, 'Z') @ Matrix.Rotation(tilt, 3, 'X')
    pos = Vector((x, y, z))
    try:
        yield
        for key, verts in g.G.items():
            streams.setdefault(key, []).extend((pos + scale*(rot @ p), rot @ n, uv) for p, n, uv in verts)
        for a, b in g.COL:
            assert scale == 1 and not tilt and abs(sin(2*angle)) < .0001
            pair = list(zip(pos + rot @ Vector(a), pos + rot @ Vector(b)))
            solids.append(([min(t) for t in pair], [max(t) for t in pair]))
    finally:
        g.G, g.COL = streams, solids


def label(body, x, y, z, size, key='type'):
    g.text(key, body, size, (x, y, z), 'S', .008)


def rod(key, pts, radii, seg=9):
    for i, (a, b) in enumerate(zip(pts, pts[1:])):
        tube(key, a, b, radii[i], seg, r1=radii[i+1])
        if i:
            ball(key, a, radii[i], seg=seg, rings=5)


def disc(key, x, y, z, r, depth=.028, seg=32):
    tube(key, (x, y+depth, z), (x, y, z), r, seg)


CORNERS = ((0, 1), (1, 1), (1, 0), (0, 1), (1, 0), (0, 0))


def art_uv(index, s, t):
    return ((512*(index % 4)+6+500*s)/2048, (512*(index//4)+6+500*t)/2048)


def print_tile(index, x, y, z, width):
    # The six-pixel extruded border keeps the neighbours out of the filtered edge.
    verts = g.G.setdefault('print', [])
    for s, t in CORNERS:
        p = Vector((x + width*(s-.5), y, z + width*(.5-t)))
        uv = art_uv(index, s, t)
        verts.append((p, Vector((0, -1, 0)), uv))


def frame(index, x, y, z, width, rim, lining='cream'):
    h = width/2
    for extra, dy, mat in ((.077, .062, rim), (.046, .022, lining)):
        r = h+extra
        box(mat, (x-r, y+dy, z-r), (x+r, y+dy+.052, z+r))
    print_tile(index, x, y+.018, z, width)
    for s in (-1, 1):
        for t in (-1, 1):
            disc('brass', x+s*(h+.022), y+.012, z+t*(h+.022), .013, .013, 8)


def ring(key, radius, thickness, slices=28, steps=9, icing=None):
    """A torus, optionally with an irregular raised shell of poured icing."""
    for glaze in ([False, True] if icing else [False]):
        prev = None
        for i in range(slices+1):
            a = tau*i/slices
            edge = .24 - .68*max(0, cos(7*a+.4))**6 - .15*sin(11*a)
            strip = []
            for j in range(steps+1):
                b = edge+(pi-edge-.26)*j/steps if glaze else tau*j/steps
                n = Vector((cos(a)*cos(b), sin(a)*cos(b), sin(b)))
                h = 1.075 if glaze and 0 < j < steps else .98 if glaze else 1
                strip.append((radius*Vector((cos(a), sin(a), 0)) + h*thickness*n, n))
            if prev:
                for j in range(steps):
                    corners = (prev[j], strip[j], strip[j+1], prev[j+1])
                    for ids in ((0, 1, 2), (0, 2, 3)):
                        g.tri(icing if glaze else key, *(corners[k][0] for k in ids),
                              n=[corners[k][1] for k in ids])
            prev = strip


def donut(r, flavor, seed, big=False):
    rng = Random(seed)
    ring('amber', .65*r, .35*r, 64 if big else 16, 16 if big else 7, flavor)
    for i in range(76 if big else 9):
        a, b, c = rng.random()*tau, rng.uniform(.47, 2.65), rng.random()*tau
        with at(0, 0, 0, a):
            with at(r*(.65+.38*cos(b)), 0, r*.38*sin(b), pi/2, b-pi/2):
                tube(('cream', 'mint', 'berry', 'amber')[i % 4],
                     (-.057*r*cos(c), -.057*r*sin(c), 0), (.057*r*cos(c), .057*r*sin(c), 0),
                     .022*r, 6)


def gallery(left, right, tile, trim):
    shop_labels(left)
    # Two hanging prints in the outer bays. The central entrance stays open.
    for side, index in ((-1, left), (1, right)):
        x = side*4.44
        frame(index, x, -1.285, 2.017, 1.36, trim)
        for dx in (-.58, .58):
            tube('brass', (x+dx, -1.212, 2.73), (x+dx, -1.212, 3.18), .012)
        for j in range(6):
            if trim == 'ocean' or j in (0, 5):
                print_tile(tile, x+(j-2.5)*.566, -1.154, .568, .556)
        if trim != 'ocean':
            box(trim, (x-1.11, -1.163, .293), (x+1.11, -1.115, .861))
            names = ('HAND   GLAZED', 'DAILY   BAKES') if trim == 'berry' else ('WOOD   FIRED', 'HOUSE   ALE')
            label(names[side > 0], x, -1.173, .487, .228)
        for z in (.274, .855):
            box('brass', (x-1.72, -1.158, z), (x+1.72, -1.11, z+.02))
    for j in range(12):
        if trim == 'ocean' or j in (0, 1, 5, 6, 10, 11):
            print_tile(tile, (j-5.5)*.7, 2.717, .737, .693)
    # A guest seated inside sees a second print on the back of each frame.
    for side, index in ((1, left), (-1, right)):
        with at(side*4.44, -1.163, 2.017, pi):
            print_tile(index, 0, -.002, 0, 1.36)
    for z in (.37, 1.096):
        box(trim, (-4.246, 2.71, z), (4.246, 2.768, z+.025))


def shop_labels(first):
    # The three back bars share the shelf positions from make_cafes.backbar.
    # Fit the band within the label on even the shortest and tallest bottles.
    for side in (-1, 1):
        for j in range(3):
            for i in range(13):
                x = side*(2.33+.271*i)
                h = 1.792+j*.63
                index = first + (i//3+j) % 3
                if first == 0 and j == 1:
                    print_tile(index, x, 5.924, h+.155, .112)
                    box('brass', (x-.104, 5.922, h+.267), (x+.104, 5.946, h+.283))
                else:
                    # Three curved strips follow the face of the bottle.
                    for k in range(3):
                        for u, t in CORNERS:
                            s = (k+u)/3
                            a = 1.53*(s-.5)
                            n = Vector((sin(a), -cos(a), 0))
                            p = Vector((x, 6, h+.143-t*.062)) + .066*n
                            g.G.setdefault('print', []).append((p, n, art_uv(index, s, t)))
    # Small enamelled table cards inside the foot of a brass stand.
    for x, y, z, index in ((-4.44, -4.03, .971, first), (4.44, -4.03, .971, first+1),
                            (-3.86, .42, .986, first+2)):
        with at(x, y+.187, z):
            box('brass', (-.131, -.063, 0), (.131, .063, .028))
            box('wood', (-.128, -.012, .028), (.128, .012, .274))
            print_tile(index, 0, -.015, .147, .218)
            with at(0, .015, .147, pi):
                print_tile(index, 0, 0, 0, .218)


def grinder():
    box('wood', (-.171, -.174, 0), (.171, .171, .246))
    box('brass', (-.161, -.18, .032), (.161, -.157, .206))
    box('wood', (-.144, -.187, .046), (.144, -.171, .19))
    disc('brass', 0, -.223, .12, .028, .04)
    tube('berry', (0, 0, .24), (0, 0, .328), .181, 24, r1=.095)
    tube('brass', (0, 0, .323), (0, 0, .554), .086, 24, r1=.197)
    tube('cocoa', (0, 0, .54), (0, 0, .555), .18, 24)
    rng = Random(31)
    for i in range(42):
        r, a = .146*rng.random()**.5, i*2.4
        with at(r*cos(a), r*sin(a), .587-r*.19, a):
            ball('cocoa' if i % 4 else 'wood', (0, 0, 0), .021, sx=1.6, sz=.75, seg=6, rings=4)
    rod('brass', [(0, 0, .542), (0, 0, .677), (.249, -.065, .697)], [.016]*3)
    tube('wood', (.249, -.065, .683), (.249, -.065, .779), .023, r1=.036)


def fruit_bowl():
    tube('ocean', (0, 0, 0), (0, 0, .036), .158, 22)
    tube('mint', (0, 0, .036), (0, 0, .179), .157, 26, r1=.297)
    with at(0, 0, .178):
        ring('cream', .291, .016)
    for i in range(12):
        a = i*tau/8
        r = .203 if i < 8 else .091
        x, y, z = r*cos(a), r*sin(a), .193 if i < 8 else .297
        ball(('lime', 'amber', 'amber', 'berry')[i % 4], (x, y, z), .076, sz=1.1)
        tube('pine', (x, y, z+.068), (x+.013, y-.014, z+.108), .007, 6)
        ball('pine', (x+.036, y-.014, z+.097), .011, sx=2.7, sz=.69, seg=7, rings=4)


def poppy():
    gallery(0, 1, 2, 'berry')
    with at(-1.875, 3.243, 1.258):
        grinder()
    for s in (-1, 1):
        disc('berry', 4.82*s, -1.405, 4.22, .566, .23)
        with at(4.82*s, -1.58, 4.22, 0, pi/2):
            donut(.786, 'pink' if s > 0 else 'cocoa', 14+s, True)
    # A two-tier pastry case above the croissants.
    for x in (2.51, 4.05):
        for y in (2.91, 3.58):
            tube('brass', (x, y, 1.306), (x, y, 2.179), .016)
            ball('brass', (x, y, 2.181), .031)
    for k in range(2):
        z = 1.53 + .29*k
        box('cream', (2.465, 2.87, z), (4.095, 3.62, z+.027))
        box('berry', (2.454, 2.846, z-.034), (4.106, 2.87, z+.033))
        for i in range(5):
            for j in range(2):
                with at(2.664+.308*i, 3.074+.341*j, z+.075):
                    donut(.14, ('pink', 'cream', 'cocoa', 'berry')[(i+2*k+j) % 4], i+13*j+7*k)
    box('berry', (2.465, 2.843, 2.002), (4.095, 2.934, 2.166))
    label('FRESH   DONUTS', 3.28, 2.835, 2.042, .132)


def pine():
    gallery(3, 4, 5, 'pine')
    # Cast bronze antlers growing out of the lit pine medallion.
    for s in (-1, 1):
        def p(x, h, y=0):
            return s*x, -1.445+y, 5.38+h
        rod('brass', [p(.39, -.36, .088), p(.84, -.36), p(1.34, -.21),
                      p(1.86, .05), p(2.24, .24)], [.09, .074, .057, .033, .004])
        for i, (x, h) in enumerate(((.86, -.34), (1.3, -.225), (1.76, .0))):
            rod('brass', [p(x, h), p(x-.11, h+.26, -.05), p(x-.08, .55-.061*i)],
                [.049, .029, .004])
        # Two coopered oak casks on the back counter, clear of the menu.
        x = s*4.73
        with at(x, 5.638, 1.68, 0, pi/2):
            box('wood', (-.347, -.39, -.18), (.347, -.265, .17))
            for a, b, r, r1 in ((-.18, 0, .282, .334), (0, .252, .334, .287)):
                tube('wood', (0, 0, a), (0, 0, b), r, 22, r1=r1)
            for h, r in ((-.13, .31), (.08, .33), (.214, .308)):
                tube('coal', (0, 0, h), (0, 0, h+.026), r, 22)
            with at(0, 0, .256):
                ring('brass', .263, .013)
            tube('brass', (0, -.13, .24), (0, -.13, .35), .044)
            tube('brass', (0, -.206, .34), (0, -.063, .34), .02)
    # A sampler paddle with fluted ale glasses and separate heads.
    box('wood', (-2.23, 2.85, 1.26), (-1.023, 3.2, 1.294))
    for j in range(4):
        x = -2.081+j*.297
        for mat, z, z1, r, r1 in (('brass', 1.294, 1.31, .092, .092),
                                  (('amber', 'copper', 'cocoa', 'berry')[j], 1.31, 1.53, .057, .091),
                                  ('cream', 1.53, 1.572, .091, .093)):
            tube(mat, (x, 3.03, z), (x, 3.03, z1), r, 16, r1=r1)
        for k in range(5):
            a = tau*k/5
            ball('cream', (x+.055*cos(a), 3.03+.055*sin(a), 1.569), .037, sz=.42, seg=7, rings=4)


def tide():
    gallery(6, 7, 8, 'ocean')
    with at(.062, 3.16, 1.258):
        fruit_bowl()
    # The octopus illustrated in the left window escapes over the parapet.
    with at(4.41, -3.48, 5.28):
        disc('ocean', 0, .058, 0, .69, .258)
        with at(0, 0, 0, 0, pi/2):
            ring('brass', .653, .042, 42)
        ball('berry', (0, -.078, .132), .397, sz=1.28, seg=24, rings=16)
        for s in (-1, 1):
            ball('cream', (s*.175, -.405, .057), .109, sz=1.15)
            ball('ocean', (s*.155, -.499, .068), .052)
            for k in range(4):
                points, widths = [], []
                for i in range(14):
                    t = i/13
                    a = .35*k + t*1.87 + .21
                    x = .109*k + t*(.44+.27*k) + .114*sin(t*tau)
                    z = -.16 + .153*k - (.69+.07*k)*sin(a*1.39) - .24*t
                    y = -.176 - .137*cos(a*3.4) - k*.037
                    points.append((s*x, y, z))
                    widths.append(.123*(1-t)**.81+.009)
                    if i % 2:
                        disc('pink', s*x, y-widths[-1], z, widths[-1]*.58, .049, 9)
                rod('berry', points, widths, 10)
    # Garnished drinks at the pickup end.
    for i, fruit in enumerate(('amber', 'lime', 'berry')):
        with at(-1.945+.334*i, 3.095, 1.26):
            tube('mint', (0, 0, 0), (0, 0, .04), .092)
            tube(fruit, (0, 0, .04), (0, 0, .293), .056, 14, r1=.096)
            tube('cream', (0, 0, .293), (0, 0, .303), .097)
            tube('ocean', (.02, 0, .24), (.096, 0, .489), .009)
            disc('lime', -.083, -.046, .307, .067)
            disc('cream', -.083, -.051, .307, .058, .009)
            for j in range(7):
                a = tau*j/7
                tube(fruit, (-.083, -.055, .307), (-.083+.053*cos(a), -.055, .307+.053*sin(a)), .004, 5)


def gauge(x, y, z, r, angle):
    disc('brass', x, y, z, r, .058)
    disc('cream', x, y-.006, z, r*.82, .015)
    for i in range(11):
        a = i*.44-.63
        tube('coal', (x+.63*r*cos(a), y-.009, z+.63*r*sin(a)),
             (x+.76*r*cos(a), y-.009, z+.76*r*sin(a)), .004, 5)
    tube('berry', (x, y-.014, z), (x+.66*r*cos(angle), y-.014, z+.66*r*sin(angle)), .007)
    disc('coal', x, y-.02, z, .014, .022)


def espresso():
    box('coal', (-.64, -.32, 0), (.64, .28, .082))
    box('copper', (-.64, .117, .08), (.64, .29, .669))
    box('coal', (-.647, -.28, .404), (.647, .29, .632))
    for j in range(24):
        x = -.59+.051*j
        box('chrome', (x, -.29, .082), (x+.017, .11, .089))
    for j in range(3):
        x = (j-1)*.412
        gauge(x, -.301, .519, .087, 1.1+j*.53)
        tube('chrome', (x, -.098, .309), (x, -.098, .412), .092, 16)
        tube('coal', (x, -.098, .336), (x+.12, -.349, .336), .023)
        tube('brass', (x, -.098, .283), (x, -.098, .314), .024)
        tube('cream', (x, -.098, .087), (x, -.098, .208), .049, 14, r1=.081)
        tube('cocoa', (x, -.098, .206), (x, -.098, .211), .07, 16)
        with at(x+.079, -.098, .155, 0, pi/2):
            ring('cream', .033, .009, 14, 6)
    for i in range(6):
        x = -.495+i*.198
        for j in range(2+i % 3):
            z = .635+.047*j
            tube('cream' if i % 2 else 'copper', (x, 0, z), (x, 0, z+.123), .054, r1=.079)


def caldera():
    # A basalt and folded copper kiosk in the west margin of Bruna's paved apron.
    box('basalt', (-3.68, 1.58, 0), (3.68, 1.78, 3.67), True)
    box('coal', (-3.73, -.31, 2.79), (3.73, 1.79, 3.055), True)
    box('coal', (-3.68, .01, 3.03), (3.68, 1.775, 3.872), True)
    box('copper', (-3.77, -.052, 3.855), (3.77, 1.825, 3.923))
    for i in range(35):
        x = (i-17)*.212
        box('copper', (x-.012, -.022, 3.069), (x+.012, .04, 3.86))
    label('C A L D E R A', 0, -.098, 3.28, .678, 'bulb')
    for s in (-1, 1):
        box('basalt', (s*1.875, .072, 0), (s*3.68, 1.603, 2.806), True)
        frame(9 if s < 0 else 10, s*2.761, -.097, 1.669, 1.543, 'copper', 'coal')
        with at(s*3.806, .923, 1.62, s*pi/2):
            frame(12, 0, 0, 0, 1.462, 'coal', 'copper')
        for x in (1.865, 3.628):
            tube('copper', (s*x, .043, 0), (s*x, .043, 2.8), .058)
        # A pair of glowing contour lines on the fascia.
        for j in range(2):
            pts = [(s*(2.245+.119*i), -.06, 3.29+j*.091+.223*sin(i*.36)**4) for i in range(12)]
            rod('lava', pts, [.018]*12)
        for i in range(3):
            x = s*(.48+i*.518)
            tube('coal', (x, .283, 2.688), (x, .283, 2.83), .011)
            tube('copper', (x, .283, 2.588), (x, .283, 2.745), .138, 18, r1=.039)
            ball('bulb', (x, .283, 2.581), .087, sz=.7)
    box('basalt', (-1.89, .067, 0), (1.89, .746, 1.064), True)
    box('wood', (-1.89, -.143, 1.04), (1.89, .823, 1.128), True)
    box('copper', (-1.9, -.155, .986), (1.9, .22, 1.047))
    for i in range(4):
        print_tile(12, (i-1.5)*.902, .052, .506, .895)
    # Black rock skirting with thin molten seams.
    rng = Random(340)
    for s in (-1, 1):
        for i in range(11):
            x = s*(2.021+i*.145)
            h = rng.uniform(.26, .648)
            tube('basalt', (x, -.035, 0), (x, -.035, h), .111, 6)
            tube('lava', (x, -.035, h), (x, -.035, h+.015), .101, 6)
            if i % 3 == 2:
                rod('lava', [(x, -.133, h), (x+.023, -.133, h*.78),
                             (x-.012, -.133, h*.52), (x+.047, -.133, h*.19)],
                    [.014, .011, .008, .002], 6)
    with at(-1.057, .339, 1.128):
        espresso()
    box('wood', (-1.881, 1.273, 1), (1.881, 1.58, 1.109))
    frame(11, -1.079, 1.45, 1.999, 1.212, 'copper', 'coal')
    box('wood', (-.276, 1.456, 1.26), (1.732, 1.58, 2.671))
    box('coal', (-.222, 1.441, 1.314), (1.678, 1.456, 2.617))
    label('BRUNA  ROAST', .718, 1.426, 2.317, .21, 'lava')
    for j, name in enumerate(('BASALT  BLACK      3', 'EMBER  LATTE        4', 'LAVA  CAKE           5')):
        label(name, .717, 1.422, 2.014-j*.248, .151)
    for j in range(4):
        x = .768+j*.255
        h = 1.396+.061*cos(j*1.82)
        tube('copper', (x, .324, 1.125), (x, .324, h), .113, 18)
        tube('coal', (x, .324, h), (x, .324, h+.031), .117, 18)
        ball('brass', (x, .324, h+.049), .036)
        disc('cream', x, .203, 1.253, .052)
        disc('cocoa', x, .196, 1.253, .029)
    # Backlit geological section visible from the mountain side.
    with at(0, 1.803, 0, pi):
        for i in range(3):
            frame((10, 11, 9)[i], (i-1)*2.344, -.117, 1.735, 2.108, 'copper', 'coal')
        label('M O N T E    B R U N A', 0, -.094, 3.199, .415, 'bulb')


def lookout():
    # A cutaway at one end and a scale relief model of the mountain at the other.
    for s in (-1, 1):
        box('coal', (s*1.14-.06, -.068, 0), (s*1.14+.06, .058, 2.118))
        box('brass', (s*1.14-.14, -.144, 0), (s*1.14+.14, .138, .071))
    box('wood', (-1.382, -.093, .743), (1.382, .108, 2.16))
    box('coal', (-1.394, -.138, .628), (1.394, -.093, 2.158))
    box('copper', (-1.46, -.24, 2.14), (1.46, .16, 2.185))
    box('wood', (-1.401, -.576, .699), (1.401, -.098, .786))
    g.COL.append(((-1.407, -.575, 0), (1.407, .116, 2.18)))
    label('M O N T E    B R U N A', 0, -.157, 1.953, .18)
    for s in (-1, 1):
        frame(11 if s < 0 else 13, s*.758, -.256, 1.348, .968, 'copper', 'cream')
    # Stacked contour layers offset around the summit vent.
    for i in range(12):
        r = .21-.0142*i
        with at(.748-.003*i, -.369, .786+i*.018, i*.052):
            tube('copper' if i in (3, 7, 11) else 'basalt', (0, 0, 0), (0, 0, .018), r, 13)
    with at(.715, -.369, 1.003):
        ring('lava', .038, .006, 16, 6)
    for j in range(3):
        x = -1.046+.299*j
        box('brass', (x-.126, -.487, .786), (x+.126, -.263, .8))
        ball(('basalt', 'coal', 'copper')[j], (x, -.377, .856), .091, sx=1.19, sz=.89, seg=7, rings=5)
    label('LAVA    /    OBSIDIAN    /    COPPER', -.751, -.583, .721, .071)
    label('CRATER   RELIEF', .738, -.583, .721, .071)


def diner():
    # The coffee print and a wall-mounted chrome turntable flank the jukebox.
    frame(14, .776, -.12, 1.831, .546, 'mint')
    for i in range(4):
        for s in (-1, 1):
            tube('ice' if i % 2 else 'berry', (s*(.44+.043*i), -.034, 2.258+.123*i),
                 (s*1.096, -.034, 2.258+.123*i), .021)
    # Fit the record player between the existing wall posters.
    with at(-.777, -.016, 1.831, scale=.493):
        with at(1.537, 0, -1.757):
            turntable()


def turntable():
    box('berry', (-2.237, -.083, 1.06), (-.834, .027, 2.447))
    box('mint', (-2.174, -.106, 1.119), (-.897, -.047, 2.383))
    disc('chrome', -1.537, -.154, 1.757, .574, .087, 56)
    disc('coal', -1.537, -.167, 1.757, .529, .024, 56)
    disc('berry', -1.537, -.179, 1.757, .17)
    disc('cream', -1.537, -.187, 1.757, .036)
    for r in (.216, .293, .38, .463, .516):
        with at(-1.537, -.166, 1.757, 0, pi/2):
            ring('chrome', r, .004, 48, 4)
    disc('chrome', -1.013, -.196, 2.274, .078, .12)
    rod('chrome', [(-1.013, -.207, 2.274), (-1.027, -.207, 1.985),
                   (-1.233, -.207, 1.63)], [.024]*3)
    box('cream', (-1.282, -.228, 1.556), (-1.189, -.18, 1.693))


def surfboard(color, stripe):
    # Foiled rails, curved nose, central stringer and a swept fin.
    prev = None
    for i in range(33):
        t = i/32
        r = .32*(.03+.97*sin(pi*t)**.54)*(1.12-.33*t)
        rail = []
        for j in range(25):
            a = tau*j/24
            rail.append((r*cos(a), .058*sin(a)+.11*t**5, 2.18*t))
        if prev:
            for j in range(24):
                mat = 'cream' if j % 12 in (5, 6) else stripe if i in (6, 8, 24, 25) else color
                g.quad(mat, prev[j], prev[j+1], rail[j+1], rail[j])
        prev = rail
    g.quad2('ocean', (0, 0, .471), (0, -.18, .301), (0, -.21, .229), (0, 0, .313))


def beach():
    # Rack on the short south return of the bar, facing the pier.
    for s in (-1, 1):
        box('wood', (s*1.212-.044, -.025, 0), (s*1.212+.044, .079, 2.81))
        with at(s*1.212, -.122, .176):
            surfboard('mint' if s > 0 else 'amber', 'berry')
    for z in (.181, .66, 1.874, 2.439):
        box('wood', (-1.539, -.052, z), (1.539, .046, z+.061))
    frame(15, 0, -.162, 1.453, 1.586, 'ocean', 'cream')
    box('ocean', (-1.572, -.241, .135), (1.572, .089, .482))
    label('T I D E L I N E    /    S U R F', 0, -.254, .228, .203, 'ice')
    for x in (-1.215, 1.215):
        for dx in (-.194, .194):
            rod('brass', [(x+dx, .012, .322), (x+dx, -.23, .322),
                          (x+dx, -.23, .448)], [.021]*3)
    g.COL.append(((-1.545, -.24, 0), (1.545, .108, 2.75)))


def install(ident, read, free):
    folder = ROOT / ident
    # The package material names share a namespace with all of its base meshes.
    keys = sorted(g.G)
    total = sum(len(v)//3 for v in g.G.values())
    g.G = {'ra_'+key: g.G[key] for key in keys}
    g.write_mesh(folder/'craft.mesh')
    g.G.clear()
    print(ident, total, 'triangles')
    if g.COL:
        with (folder/'craft.col').open('w', newline='\n') as f:
            for (x, y, z), (u, v, w) in g.COL:
                f.write('box '+' '.join(f'{a:.4f}' for a in (x, z, -v, u, w, -y))+'\n')
    path = folder / 'place.pkg'
    lines = []
    first = True
    for line in path.read_text(encoding='utf8').splitlines():
        if line.startswith(('material ra_', 'stream craft ', 'col craft.col', 'detail craft ')):
            continue
        line = line.replace(' craft:*', '')
        if line.startswith('level ') and first:
            lines.append(f'stream craft craft.mesh read {read} free {free}')
            if g.COL:
                lines.append('col craft.col')
            first = False
        if ident == 'beach':
            if line.startswith('level far '):
                lines.extend([line, 'detail craft in 150 out 180 with near draw craft:*'])
                continue
        elif ident == 'service_station':
            if line.startswith('detail fine '):
                line += ' craft:*'
        elif line.startswith('level near ') or (ident == 'bruna_fuel' and line.startswith('level middle ')):
            line = line.replace(' cars', '')+' craft:*'+(' cars' if ' cars' in line else '')
        lines.append(line)
    assert any(' craft:*' in line for line in lines), ident
    lines.extend('material ra_'+key+' '+MAT[key] for key in keys)
    path.write_text('\n'.join(lines)+'\n', encoding='utf8', newline='\n')
    g.COL.clear()


if __name__ == '__main__':
    for ident, model, anchor, read, free in (
        ('poppy_cafe', poppy, (0, 0, 0, -pi/2), 164, 210),
        ('pine_ember', pine, (0, 0, 0, pi/2), 164, 210),
        ('tide_club', tide, (0, 0, 0, -pi/2), 164, 210),
        ('bruna_fuel', caldera, (-4.92, 6.85, .06, pi/2), 580, 680),
        ('bruna_lookout', lookout, (12.52, -8.65, .098, -pi/2), 330, 385),
        ('service_station', diner, (-16.5, g.PARTY+.13, 0, pi), 170, 230),
        ('beach', beach, (7.94, -26.704, .35, 0), 215, 265),
    ):
        with at(*anchor):
            model()
        install(ident, read, free)

"""RAVEN POINT (its files are called russet_point), the viewpoint on the black sea cliffs north-east of home: car park, path, kiosk, terrace, skywalk.
blender -b --python tools/clifftop/make_viewpoint.py     then: vibe_navbake, vibe_roadbake (docs/systems/places.md)
X east (to the sea), Y north, Z up; the origin is the terrace's paving at home (1610, 73.2, -1977). The cliff's lip is
at X 33 - 35, the sea 52 m below. Writes the model, colliders, people's places, paint and the ground's shapes."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
records, paint = [], []
exec((ROOT/'tools/clifftop/kit.py').read_text(encoding='utf8'))
OUT = ROOT/'levels/city/places/russet_point'
OUT.mkdir(exist_ok=True, parents=True)
AT = (1610.0, 73.2, -1977.0)
PARK, PLAZA = 1.60, 1.00                             # the car park's and the plaza's level over the terrace
CX0, CX1, CY = -62.0, -34.0, 8.9                      # the car park
GATE = 4.0                                            # half its open side to the road
PX = (-28.5, -21.0, -8.0, 8.0)                        # the path from the car park: level to here, ramp, plaza, ramp
HALF = 1.6
PLAZA_Y = (-7.2, 9.6)
TER = [(8, -9), (14, -13), (24, -13), (31, -6.5), (31, 6.5), (24, 13), (14, 13), (8, 9)]
SKY, NOSE = 1.9, 41.0
BAY, AISLE = 2.7, 3.4


def level(x, y=0):
    if x <= PX[0]: return PARK
    if x < PX[1]: return PARK+(PLAZA-PARK)*(x-PX[0])/(PX[1]-PX[0])
    if x <= PX[2]: return PLAZA
    if x < PX[3]: return PLAZA*(1-(x-PX[2])/(PX[3]-PX[2]))
    return 0.0


def pad(x0, y0, x1, y1, h0, h1=None): records.append('pad %.3f %.3f %.3f %.3f %.3f %.3f' % (x0, -y1, x1, -y0, h0, h0 if h1 is None else h1))
def pline(a, b, w=.10, c='white', wear=.25, z=PARK): paint.append('line %.3f %.3f %.3f  %.3f %.3f %.3f  %.3f %s wear %.2f' % (a[0], z, -a[1], b[0], z, -b[1], w, c, wear))


# ---------------------------------------------------------------- the car park
def kerb(a, b, z=PARK, low=False):
    a, b = Vector((*a, 0)), Vector((*b, 0))
    L = (b-a).length; d = (b-a)/L; n = max(1, round(L/.92))
    h = .022 if low else .12
    for i in range(n):
        p = a+d*(L*(i+.5)/n)
        with at(p.x, p.y, z, math.degrees(math.atan2(d.y, d.x))): block('kerb', 0, 0, -.3, L/n-.008, .15, .3+h, .018 if h > .1 else .008)
    if not low: BOX((min(a.x, b.x)-.075, min(a.y, b.y)-.075, z-.3), (max(a.x, b.x)+.075, max(a.y, b.y)+.075, z+h))


BAYS = []
def car_park():
    # Asphalt in strips, a hair higher along the aisle's middle: rain runs to the kerbs. (Thickness: it lies on the ground.)
    ys = [-CY+.05, -AISLE, 0, AISLE, CY-.05]
    n = 14
    for i in range(n):
        a, b = CX0+(CX1-CX0)*i/n, CX0+(CX1-CX0)*(i+1)/n
        if i == 0:                                     # (the first two metres between the gate's ends are the lip's)
            for s in (-1, 1): quad('asphalt', *[(x, y, PARK) for x, y in (((a, GATE), (b, GATE), (b, CY-.05), (a, CY-.05)) if s > 0 else ((a, -CY+.05), (b, -CY+.05), (b, -GATE), (a, -GATE)))], along=(1, 0, 0))
            continue
        for j in range(4): quad('asphalt', (a, ys[j], PARK), (b, ys[j], PARK), (b, ys[j+1], PARK), (a, ys[j+1], PARK), along=(1, 0, 0))
    for s in (-1, 1): quad2('kerb', (CX0, s*GATE, PARK-.5), (CX0, s*CY, PARK-.5), (CX0, s*CY, PARK), (CX0, s*GATE, PARK))
    lip, low = CX0-.60, PARK-.125                       # the paving falls 12 cm over its first two metres to the road's own end
    quad('asphalt', (lip, -GATE, low), (CX0+2, -GATE, PARK), (CX0+2, GATE, PARK), (lip, GATE, low), along=(1, 0, 0))
    quad('asphalt', (lip, GATE, low-.3), (lip, -GATE, low-.3), (lip, -GATE, low), (lip, GATE, low))
    for s in (-1, 1):                                  # the wedge beside it
        h = low+(PARK-low)*.6/2.6; p, q, r = (CX0, s*GATE, h-.02), (CX0+2, s*GATE, PARK), (CX0, s*GATE, PARK)
        tri('kerb', *((p, q, r) if s > 0 else (q, p, r)))
    pad(CX0+2, -CY, CX1, CY, PARK); pad(CX0-.6, -GATE, CX0+2, GATE, low, PARK)
    kerb((CX0, CY), (CX1, CY)); kerb((CX0, -CY), (CX1, -CY))
    for s in (-1, 1):
        kerb((CX0, s*GATE), (CX0, s*CY)); kerb((CX1, s*(HALF+.1)), (CX1, s*CY))
    kerb((CX1, -HALF-.1), (CX1, HALF+.1), low=True)
    # Thirteen bays: seven on the north side; four and two wide ones (nearest the path) on the south.
    x = -57.4
    north = [(x+BAY*i, x+BAY*(i+1)) for i in range(7)]
    south = [(x+BAY*i, x+BAY*(i+1)) for i in range(4)]+[(x+BAY*4+3.6*i, x+BAY*4+3.6*(i+1)) for i in range(2)]
    for s, row in ((1, north), (-1, south)):
        for i, (a, b) in enumerate(row):
            pline((a, s*AISLE), (a, s*(CY-.35)))
            if i == len(row)-1: pline((b, s*AISLE), (b, s*(CY-.35)))
            m = (a+b)/2
            wide = b-a > 3
            BAYS.append((m, s*5.95, s, wide))
            records.append('bay %.3f %.3f %.3f %.4f %.2f' % (m, PARK, -s*5.95, 0 if s > 0 else pi, .9 if wide else .5))
            if wide:
                paint.append('symbol %.3f %.3f %.3f 3.1416 1.5 wheelchair white wear 0.2' % (m, PARK, 5.6))
                pline((a+.1, -AISLE), (b-.1, -AISLE), .10, 'blue')
            with at(m, s*8.0, PARK, 0):
                # a timber stop on two steel feet
                block('post', 0, 0, .02, 1.8, .15, .13, .02)
                for t in (-.7, .7): block('iron', t, 0, 0, .09, .19, .03, .004)
                BOX((-.9, -.08, 0), (.9, .08, .15))
    a, b = north[-1][1], CX1-.4
    P = [(a+.15, AISLE), (b, AISLE), (b, CY-.35), (a+.15, CY-.35)]
    # the corners by the path stay free: hatched; the north one holds the bicycles
    paint.append('hatch 0.12 0.75 45 white wear 0.3 n 4 '+' '.join('%.3f %.3f %.3f' % (px, PARK, -py) for px, py in [(south[-1][1]+.15, -AISLE), (b, -AISLE), (b, -CY+.35), (south[-1][1]+.15, -CY+.35)]))
    paint.append('arrow -57.8 %.3f 1.7 1.5708 ahead 2.4 white wear 0.35' % PARK)
    paint.append('arrow -57.8 %.3f -1.7 -1.5708 ahead 2.4 white wear 0.35' % PARK)
    pline((CX0+2.2, .3), (CX0+2.2, GATE-.4), .3, 'white', .3)
    # Gullies in the gutters, with cast gratings.
    with close():
        for x in (-52, -41):
            for s in (-1, 1):
                block('ink', x, s*(CY-.36), PARK-.06, .46, .34, .064)
                block('iron', x, s*(CY-.36-.18), PARK-.02, .50, .03, .028, .003); block('iron', x, s*(CY-.36+.18), PARK-.02, .50, .03, .028, .003)
                for k in range(8): block('iron', x-.21+k*.06, s*(CY-.36), PARK-.02, .026, .34, .027)
    # A knee-high rail of round timber keeps cars and people off the turf.
    def knee(pts):
        for a, b in zip(pts[:-1], pts[1:]):
            a, b = Vector((*a, PARK)), Vector((*b, PARK)); L = (b-a).length; n = max(1, round(L/2.3))
            for i in range(n+1):
                p = a.lerp(b, i/n)
                tube('post', p-UP*.5, p+UP*.60, .075, seg=10); lathe('post', p+UP*.60, [(.075, 0), (.05, .035)], 10)
            tube('post', a+UP*.45, b+UP*.45, .052, seg=10)
            solid_line(a, b, 0, .62, .08)
    knee([(CX0+.3, CY+.75), (CX1+.1, CY+.75)]); knee([(CX0+.3, -CY-.75), (CX1+.7, -CY-.75), (CX1+.7, -HALF-1.2)])
    # Bicycles by the path: five steel hoops on flags, two of them in use.
    X0, X1, Y0, Y1 = -37.7, -34.5, 3.75, 8.4
    paving([(X0, Y0), (X1, Y0), (X1, Y1), (X0, Y1)], lambda x, y: PARK+.05, 5, ('sand', 'sand_c'))
    for a, b in (((X0, Y0), (X1, Y0)), ((X1, Y1), (X0, Y1)), ((X0, Y1), (X0, Y0)), ((X1, Y0), (X1, Y1))):
        c, d = Vector((*a, PARK)), Vector((*b, PARK)); beam('kerb', c+UP*.0, d+UP*.0, .1, .11, .01)
    BOX((X0, Y0, PARK-.2), (X1, Y1, PARK+.05))
    for i in range(5):
        y = Y0+.55+i*.88
        rope('steel', [(-36.6, y, PARK+.04), (-36.6, y, PARK+.70), (-36.54, y, PARK+.80), (-36.42, y, PARK+.85), (-35.78, y, PARK+.85), (-35.66, y, PARK+.80), (-35.6, y, PARK+.70), (-35.6, y, PARK+.04)], .024, 10)
        for x in (-36.6, -35.6): lathe('steel', (x, y, PARK+.05), [(.06, 0), (.06, .008)], 14)
        BOX((-36.65, y-.05, PARK), (-35.55, y+.05, PARK+.88))
    with close():
        bicycle(-36.1, Y0+.68, PARK+.05, 90, 'red', 3); bicycle(-36.1, Y0+.68+1.76, PARK+.05, -90, 'teal', 4)
    # The place's name, cut in a standing stone where the road comes in, and the parking sign.
    with at(-63.6, -6.3, PARK, -90+14):
        cbox('sand', (-1.75, -.22, -.7), (1.75, .22, 1.18), .06); cbox('sand_c', (-1.95, -.36, -.7), (1.95, .36, .16), .04)
        raised('RAVEN POINT', 'bronze', .33, lambda u, v: Vector((u, -.226, .80+v)), Vector((0, -1, 0)), .018, 3.1)
        raised('CLIFF VIEW  ·  SKYWALK  ·  CAFE', 'bronze', .125, lambda u, v: Vector((u, -.226, .42+v)), Vector((0, -1, 0)), .016, 3.0)
        BOX((-1.95, -.36, -.3), (1.95, .36, 1.18))
    with at(-60.6, CY+.35, PARK, -90):
        tube('zinc', (0, 0, -.4), (0, 0, 2.75), .032, seg=12)
        block('white', 0, -.04, 2.05, .62, .012, .62, .004); block('blue', 0, -.048, 2.075, .57, .008, .57, .004)
        text('P', 'white', .46, lambda u, v: Vector((u, -.0535, 2.36+v)))
        block('white', 0, -.04, 1.70, .62, .012, .28, .004)
        text('FREE', 'ink', .09, lambda u, v: Vector((u, -.047, 1.89+v))); text('MAX 3 H', 'ink', .075, lambda u, v: Vector((u, -.047, 1.765+v)))
        BOX((-.05, -.05, 0), (.05, .05, 2.7))
    for x in (-48.7, -37.4): bollard(x, -CY-.35, PARK)


# ---------------------------------------------------------------- the path
def path():
    rnd = random.Random(3)
    z = lambda x, y: level(x)
    for a, b, s in ((CX1+.08, PX[0], 10), (PX[0], PX[1], 11), (PX[2], PX[3], 12)):
        paving([(a, -HALF), (b, -HALF), (b, HALF), (a, HALF)], z, s, ('sand', 'sand', 'sand_c', 'sand_b'), course=(.42, .66), turn=0)
        for t in (-1, 1):
            if s == 10 and t > 0: continue               # (the toilets' forecourt lies against it)
            n = round((b-a)/.8)
            for i in range(n):
                u, v = a+(b-a)*i/n+.005, a+(b-a)*(i+1)/n-.005
                beam('sand_b', (u, t*(HALF+.07), level(u)-.09), (v, t*(HALF+.07), level(v)-.09), .13, .24, .015)
    x0, x1, (y0, y1) = PX[1], PX[2], PLAZA_Y
    paving([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], lambda x, y: PLAZA, 13, ('sand', 'sand', 'sand_c', 'sand_b'), course=(.5, .8), stone=(.6, 1.3), turn=90)
    pad(CX1, -HALF-.13, PX[0], HALF+.13, PARK); pad(PX[0], -HALF-.13, PX[1], HALF+.13, PARK, PLAZA); pad(PX[1], y0-.15, PX[2], y1+.15, PLAZA); pad(PX[2], -HALF-.13, PX[3], HALF+.13, PLAZA, 0)
    # The walk map reads boxes and level pads only: each ramp also as low treads just under its surface.
    for a, b in ((PX[0], PX[1]), (PX[2], PX[3])):
        n = round((b-a)/.4)
        for i in range(n):
            u, v = a+(b-a)*i/n, a+(b-a)*(i+1)/n
            BOX((u, -HALF-.1, -.7), (v, HALF+.1, level(v)-.005))
    P = [(x0, -HALF-.14), (x0, y0), (x1, y0), (x1, -HALF-.14)]
    Q = [(x1, HALF+.14), (x1, y1), (x0, y1), (x0, HALF+.14)]
    for L in (P, Q):
        for a, b in zip(L[:-1], L[1:]):
            c, d = Vector((*a, PLAZA-.09)), Vector((*b, PLAZA-.09)); n = max(1, round((d-c).length/.85))
            for i in range(n): beam('sand_b', c.lerp(d, i/n)+(d-c).normalized()*.004, c.lerp(d, (i+1)/n)-(d-c).normalized()*.004, .15, .24, .015)
    for y in (-.62, .62):                                # no car past here: one drove over the terrace onto the skywalk
        bollard(CX1+.7, y, PARK, False)
    for x, s in ((-28, 1), (-3.5, -1), (3.8, 1)): bollard(x, s*(HALF+.45), level(x))
    for x, y, r, k in ((-24.2, -3.6, .75, 1), (-23.2, -4.9, .45, 2), (-6.3, 3.3, .62, 3), (-5.0, 4.2, .9, 4), (2.0, -3.9, .8, 5), (3.6, -3.1, .42, 6), (5.3, 5.4, .7, 7), (-32.2, -4.0, .55, 8)): boulder(x, y, level(x)-.12, r, 40+k)


# ---------------------------------------------------------------- the toilets and the kiosk
def toilets():
    # A small house of the cliff's stone with two open doorways to the south, under a turf-brown metal roof.
    x0, x1, y0, y1, z = -33.4, -28.8, 4.6, 8.6, PARK
    h = 2.55
    cbox('sand_b', (x0-.12, y0-.9, z-.7), (x1+.12, y1+.12, z+.03), .02)
    doors = ((-32.65, -31.65), (-30.45, -29.45))
    wall((x1, y1), (x0, y1), z, z+h+.35, 21); wall((x0, y1), (x0, y0), z, z+h+.1, 22); wall((x1, y0), (x1, y1), z, z+h+.1, 23)
    cuts = [x0, doors[0][0], doors[0][1], doors[1][0], doors[1][1], x1]
    for i in (0, 2, 4): wall((cuts[i], y0), (cuts[i+1], y0), z, z+2.15, 24+i, stone=(.35, .7)); BOX((cuts[i], y0, z), (cuts[i+1], y0+.3, z+h))
    wall((x0, y0), (x1, y0), z+2.33, z+h, 30, course=(.2, .24)); cbox('post', (x0-.02, y0-.03, z+2.15), (x1+.02, y0+.25, z+2.33), .012)
    box('mortar', (x0+.03, y0+.05, z+2.1), (x1-.03, y1-.05, z+2.14))
    for a, b in (((x0, y1-.3), (x1, y1)), ((x0, y0), (x0+.3, y1)), ((x1-.3, y0), (x1, y1))): BOX((*a, z), (*b, z+h))
    for k, (a, b) in enumerate(doors):
        # the lobby seen through the opening: tiled walls, a closed green door behind, a lamp over the lintel
        quad('tile', (a-.1, y0+1.3, z), (b+.1, y0+1.3, z), (b+.1, y0+1.3, z+2.15), (a-.1, y0+1.3, z+2.15))
        quad('tile', (a, y0+.03, z), (a, y0+1.3, z), (a, y0+1.3, z+2.15), (a, y0+.03, z+2.15)) if 0 else quad2('tile', (a, y0+.03, z), (a, y0+1.3, z), (a, y0+1.3, z+2.15), (a, y0+.03, z+2.15))
        quad2('tile', (b, y0+.03, z), (b, y0+1.3, z), (b, y0+1.3, z+2.15), (b, y0+.03, z+2.15))
        cbox('teal', (a+.06, y0+1.24, z+.05), (b-.06, y0+1.29, z+2.02), .008); tube('steel', (b-.18, y0+1.23, z+.95), (b-.18, y0+1.23, z+1.2), .012, seg=8)
        BOX((a, y0+1.24, z), (b, y0+1.4, z+2.1))
        c = (a+b)/2
        cbox('lampbody', (c-.16, y0-.09, z+2.19), (c+.16, y0-.025, z+2.28), .01)
        # a figure on an enamel plate beside each doorway
        s = b+.32
        block('teal', s, y0-.035, z+1.45, .26, .014, .34, .004)
        lathe('white', (s, y0-.0425, z+1.70), [(.0, 0)], 8) if 0 else None
        text('i' if 0 else ('M' if k == 0 else 'W'), 'white', .2, lambda u, v, s=s: Vector((s+u, y0-.0435, z+1.62+v)))
    LIGHT(((x0+x1)/2, y0-.35, z+2.2))
    # the roof: one slope to the back, standing seams
    lo, hi, e = z+h+.10, z+h+.42, .38
    q = [(x0-e, y0-.75, hi), (x1+e, y0-.75, hi), (x1+e, y1+e, lo), (x0-e, y1+e, lo)]
    quad('roof', *q, along=(0, 1, 0)); quad('soffit', *[(a, b, c-.10) for a, b, c in q[::-1]], along=(1, 0, 0))
    for i in range(4):
        a, b = Vector(q[i]), Vector(q[(i+1) % 4]); beam('iron', a-UP*.05, b-UP*.05, .03, .12, .004)
    for i in range(1, 12):
        x = x0-e+(x1-x0+2*e)*i/12; beam('roof', (x, y0-.75, hi+.013), (x, y1+e, lo+.013), .012, .028, 0)
    BOX((x0-e, y0-.75, z+h), (x1+e, y1+e, z+h+.4))
    SHELTERS.append((x0-e, y0-.75, x1+e, y1+e, hi))
    paving([(CX1+.08, HALF), (PX[0], HALF), (PX[0], y0-.9), (CX1+.08, y0-.9)], lambda x, y: PARK, 31, ('sand', 'sand_c'), turn=90)
    beam('sand_b', (PX[0]+.05, HALF+.14, PARK-.12), (PX[0]+.05, y0-.9, PARK-.12), .12, .26, .015)
    BOX((CX1, HALF, PARK-.7), (PX[0]+.1, y0-.8, PARK))
    BOX((x0-.12, y0-.9, PARK-.7), (x1+.12, y1+.1, PARK+.03))


def cup(x, y, z, m='cream', r=.04, h=.075):
    lathe(m, (x, y, z), [(r*.7, 0), (r, h), (r*.88, h), (r*.62, .012)], 12, cap1=True)


def kiosk():
    # THE LEDGE: larch boards on a stone base, a flap on gas struts over the counter, a warm room behind it.
    cx, y0, y1, hw, z = -14.6, 5.9, 8.8, 2.3, PLAZA
    f, h = z+.18, 2.42
    x0, x1 = cx-hw, cx+hw
    ox0, ox1 = x0+.42, x1-1.0                          # the hatch
    for a, b, k in (((x0, y0), (x1, y0), 41), ((x1, y0), (x1, y1), 42), ((x1, y1), (x0, y1), 43), ((x0, y1), (x0, y0), 44)): wall(a, b, z-.2, z+.36, k, course=(.16, .2), stone=(.3, .6))
    box('boardfloor', (x0+.05, y0+.05, f-.06), (x1-.05, y1-.05, f), along=(1, 0, 0))
    rnd = random.Random(8)
    def boards(a, b, za, zb, nrm):
        # upright boards with a shadow gap, each its own tone
        a, b = Vector((*a, 0)), Vector((*b, 0)); L = (b-a).length; d = (b-a)/L; n = max(1, round(L/.118))
        for i in range(n):
            p, q = a+d*(L*i/n+.003), a+d*(L*(i+1)/n-.003); o = nrm*(.022+rnd.uniform(0, .004))
            quad(rnd.choice(('larch', 'larch', 'larch_b')), *[p+o+UP*za, q+o+UP*za, q+o+UP*zb, p+o+UP*zb], along=(0, 0, 1))
            for e, w in ((p, -d), (q, d)):
                qq = [e+UP*za, e+o+UP*za, e+o+UP*zb, e+UP*zb]
                quad2('larch_b', *qq, along=(0, 0, 1))
        quad('ink', a+UP*za+nrm*.004, b+UP*za+nrm*.004, b+UP*zb+nrm*.004, a+UP*zb+nrm*.004)
    top = lambda y: z+h+.52-(y-y0)*.13
    S, N, E, Wn_ = Vector((0, -1, 0)), Vector((0, 1, 0)), Vector((1, 0, 0)), Vector((-1, 0, 0))
    zc, zt = z+1.02, z+2.18
    boards((x0, y0), (ox0, y0), z+.36, top(y0), S); boards((ox1, y0), (x1, y0), z+.36, top(y0), S)
    boards((ox0, y0), (ox1, y0), z+.36, zc-.05, S); boards((ox0, y0), (ox1, y0), zt+.06, top(y0), S)
    boards((x1, y1), (x0, y1), z+.36, top(y1), N); boards((x0, y1), (x0, y0), z+.36, top(y1), Wn_)
    boards((x1, y0), (x1, y1), z+.36, top(y1), E)
    for x, y in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)): cbox('post', (x-.055, y-.055, z+.34), (x+.055, y+.055, top(y)), .01)
    for a, b in (((ox0-.04, y0-.05, zc-.05), (ox0+.03, y0+.12, zt+.06)), ((ox1-.03, y0-.05, zc-.05), (ox1+.04, y0+.12, zt+.06)), ((ox0-.04, y0-.05, zt), (ox1+.04, y0+.12, zt+.07))): cbox('post', a, b, .008)
    # inside: painted boards, a lit back wall
    for q in ([(x1-.05, y1-.05, f), (x0+.05, y1-.05, f), (x0+.05, y1-.05, z+h+.1), (x1-.05, y1-.05, z+h+.1)], [(x0+.04, y0+.02, f), (x0+.04, y1-.05, f), (x0+.04, y1-.05, z+h+.1), (x0+.04, y0+.02, z+h+.1)][::-1],
              [(x1-.04, y0+.02, f), (x1-.04, y1-.05, f), (x1-.04, y1-.05, z+h+.1), (x1-.04, y0+.02, z+h+.1)], [(x0, y0, z+h+.1), (x1, y0, z+h+.1), (x1, y1, z+h+.1), (x0, y1, z+h+.1)]): quad2('inside', *q)
    # the counter goes through the wall; a shelf below it outside
    cbox('oak', (ox0-.06, y0-.36, zc-.045), (ox1+.06, y0+.55, zc), .012)
    for x in (ox0+.25, (ox0+ox1)/2, ox1-.25): beam('iron', (x, y0-.03, zc-.32), (x, y0-.31, zc-.06), .03, .02, .003)
    cbox('larch_b', (ox0, y0+.10, f), (ox1, y0+.5, zc-.05), .008)
    # the flap, two struts, a strip of light under it
    a, b = Vector((0, y0-.06, zt+.05)), Vector((0, y0-1.22, zt+.44))
    beam_y = (b-a); nn = Vector((0, -beam_y.z, beam_y.y)).normalized()*-1
    k = 14
    for i in range(k):
        xa, xb = ox0+(ox1-ox0)*i/k+.003, ox0+(ox1-ox0)*(i+1)/k-.003
        P = [Vector((xa, 0, 0))+a, Vector((xb, 0, 0))+a, Vector((xb, 0, 0))+b, Vector((xa, 0, 0))+b]
        quad2('larch', *P, along=beam_y); quad2('larch_b', *[p+nn*.03 for p in P], along=beam_y)
    for x in (ox0, ox1): beam('post', a+Vector((x, 0, .015)), b+Vector((x, 0, .015)), .045, .07, .006)
    beam('post', Vector((ox0, 0, .015))+b, Vector((ox1, 0, .015))+b, .045, .07, .006)
    for x in (ox0+.06, ox1-.06):
        p, q = Vector((x, y0-.05, zt-.62)), a.lerp(b, .62)+Vector((x, 0, -.02)); m = p.lerp(q, .55)
        tube('ink', p, m, .014, seg=10); tube('steel', m, q, .007, seg=8)
    cbox('strip', (ox0+.15, y0-.60, zt+.155), (ox1-.15, y0-.56, zt+.175), .003)
    LIGHT((cx-.3, y0-.75, zt-.05))
    # the roof
    e, r0, r1 = .32, top(y0-.75)+.02, top(y1+.35)+.02
    q = [(x0-e, y0-.75, r0+.12), (x1+e, y0-.75, r0+.12), (x1+e, y1+.35, r1+.12), (x0-e, y1+.35, r1+.12)]
    quad('roof', *q, along=(0, 1, 0)); quad('soffit', *[(a_, b_, c_-.12) for a_, b_, c_ in q[::-1]], along=(1, 0, 0))
    for i in range(4): beam('iron', Vector(q[i])-UP*.06, Vector(q[(i+1) % 4])-UP*.06, .03, .14, .004)
    for i in range(1, 11):
        x = x0-e+(x1-x0+2*e)*i/11; beam('roof', (x, y0-.75, r0+.133), (x, y1+.35, r1+.133), .012, .028, 0)
    SHELTERS.append((x0-e, y0-1.2, x1+e, y1+.35, r0+.1))
    # its name on the front, over the flap
    raised('THE LEDGE', 'cream', .30, lambda u, v: Vector((cx+u, y0-.70, z+3.42+v)), S, .04, 3.6)
    for t in (-1.0, -.35, .35, 1.0): beam('iron', (cx+t, y0-.69, z+3.12), (cx+t, y0-.69, z+3.48), .03, .02, 0)
    # the door at the side
    cbox('teal', (x1+.02, y0+.75, f), (x1+.065, y0+1.6, f+2.05), .008); tube('steel', (x1+.09, y0+.86, f+1.0), (x1+.09, y0+.86, f+1.22), .012, seg=8)
    block('sand_b', x1+.35, y0+1.17, z-.1, .6, 1.05, .19, .02, True)
    BOX((x0, y0-.02, z-.2), (x1, y0+.12, zc-.02)); BOX((ox0-.06, y0-.36, zc-.06), (ox1+.06, y0+.5, zc)); BOX((x0, y0-.02, z), (ox0, y0+.12, z+3)); BOX((ox1, y0-.02, z), (x1, y0+.12, z+3))
    BOX((x0, y1-.12, z-.2), (x1, y1, z+3)); BOX((x0, y0, z-.2), (x0+.12, y1, z+3)); BOX((x1-.12, y0, z-.2), (x1, y1, z+3)); BOX((x0-e, y0-.75, z+h+.3), (x1+e, y1+.35, z+h+.6)); BOX((x0, y0, z-.2), (x1, y1, f))
    records.append('lightin %.3f %.3f %.3f 0.45' % (cx-.2, z+h-.15, -(y0+1.6)))
    SPOT('vendor', (cx-.35, y0+1.05, f), (0, -1))
    for i, x in enumerate((cx-1.25, cx-.35, cx+.6)): SPOT('counter', (x, y0-.95, z), (0, 1))
    with close():
        # on the counter: a till, a cake dome, cups to take away, sugar
        block('ink', ox1-.38, y0+.12, zc, .30, .26, .05, .012)
        with at(ox1-.38, y0+.16, zc+.05, 0): beam('ink', (0, .05, 0), (0, .09, .24), .28, .02, .006)
        lathe('steel', (ox0+.42, y0+.05, zc), [(.05, 0), (.02, .02), (.02, .07), (.17, .075), (.17, .085)], 22)
        for i in range(5):
            a_ = TAU*i/5; lathe('cake', (ox0+.42+.09*cos(a_), y0+.05+.09*sin(a_), zc+.085), [(.034, 0), (.043, .035), (.047, .045), (.03, .068), (.0, .075)], 12)
        for i in range(3):
            for j in range(4): cup(ox0+1.0+i*.1, y0+.18, zc+.03*j, 'cream' if i else 'teal', .042, .10)
        for i in range(3): lathe(('cake', 'cream', 'red')[i], (ox0+1.45+i*.09, y0-.12, zc), [(.03, 0), (.03, .10), (.012, .13), (.012, .15)], 12)
        # the back bench: the machine, a grinder, jars, a fridge of drinks, two shelves
        cbox('larch_b', (x0+.08, y1-.68, f), (x1-1.0, y1-.06, f+.88), .008); cbox('oak', (x0+.06, y1-.70, f+.88), (x1-.98, y1-.06, f+.92), .008)
        bz = f+.92; mx = cx-.75
        cbox('steel', (mx-.36, y1-.58, bz+.06), (mx+.36, y1-.14, bz+.46), .03); cbox('ink', (mx-.38, y1-.62, bz+.02), (mx+.38, y1-.12, bz+.08), .01)
        cbox('red', (mx-.36, y1-.60, bz+.36), (mx+.36, y1-.56, bz+.45), .008)
        for s in (-1, 1):
            tube('ink', (mx+s*.17, y1-.66, bz+.26), (mx+s*.17, y1-.80, bz+.25), .015, seg=8); tube('steel', (mx+s*.17, y1-.64, bz+.22), (mx+s*.17, y1-.64, bz+.31), .035, seg=14)
            tube('steel', (mx+s*.31, y1-.62, bz+.33), (mx+s*.33, y1-.68, bz+.12), .006, seg=6)
        for i in range(6): cup(mx-.28+i*.11, y1-.36, bz+.46, 'cream', .036, .065)
        lathe('ink', (mx+.62, y1-.36, bz), [(.10, 0), (.10, .05), (.06, .08), (.07, .30)], 16); lathe('lens', (mx+.62, y1-.36, bz+.30), [(.06, 0), (.10, .17), (.10, .18)], 16)
        for i in range(4): lathe(('cake', 'coffee', 'cream', 'coffee')[i], (mx+.90+i*.16, y1-.30, bz), [(.055, 0), (.06, .02), (.06, .15), (.045, .17), (.045, .20)], 14)
        for j in range(2):
            zz = f+1.62+j*.34; cbox('oak', (x0+.12, y1-.30, zz), (x1-1.05, y1-.06, zz+.028), .005)
            for i in range(17):
                x = x0+.24+i*.185; m = ('cream', 'teal', 'red', 'coffee', 'blue')[(i*3+j) % 5]
                if (i+j) % 3: lathe(m, (x, y1-.18, zz+.028), [(.032, 0), (.034, .01), (.034, .15), (.014, .20), (.014, .235)], 10)
                else: cbox(m, (x-.05, y1-.24, zz+.028), (x+.05, y1-.12, zz+.20), .005)
        cbox('ink', (x1-.88, y1-.72, f), (x1-.14, y1-.06, f+1.9), .02); quad('strip', (x1-.82, y1-.725, f+.12), (x1-.20, y1-.725, f+.12), (x1-.20, y1-.725, f+.15), (x1-.82, y1-.725, f+.15))
        for j in range(4):
            zz = f+.2+j*.41; box('steel', (x1-.83, y1-.735, zz-.012), (x1-.19, y1-.725, zz))
            for i in range(8): lathe(('teal', 'red', 'cake', 'blue', 'cream')[(i//2+j) % 5], (x1-.79+i*.08, y1-.765, zz), [(.028, 0), (.03, .01), (.03, .15), (.012, .21), (.012, .24)], 9)
        # the menu beside the hatch, and a board on the plaza
        block('ink', x1-.52, y0-.04, z+1.15, .62, .02, 1.05, .006)
        for i, (n_, p_) in enumerate((('COFFEE', '3'), ('TEA', '2'), ('HOT CHOCOLATE', '3'), ('LEMONADE', '2'), ('SOUP', '4'), ('CLIFF BUN', '3'), ('ICE CREAM', '2'))):
            text(n_, 'cream', .058, lambda u, v, i=i: Vector((x1-.78+u, y0-.0515, z+2.02-i*.115+v)), .42, 'LEFT'); text(p_, 'cream', .058, lambda u, v, i=i: Vector((x1-.27+u, y0-.0515, z+2.02-i*.115+v)))
    with at(cx-3.3, y0-1.0, z, 18):
        for s in (-1, 1):
            c = lambda u, v, t=0: Vector((u, s*(-.26+.24*(v/1.0))-s*t, v))
            for u in (-.31, .31): beam('oak', c(u, 0), c(u, 1.05), .035, .045, .005)
            quad2('ink', c(-.29, .2), c(.29, .2), c(.29, .98), c(-.29, .98))
            for i, w in enumerate(('HOT', 'COFFEE', 'WITH A', 'VIEW')): text(w, 'cream', .13, lambda u, v, i=i: c(s*-u if s < 0 else u, .84-i*.16+v, .004), .5)
        BOX((-.34, -.3, 0), (.34, .3, 1.05))


# ---------------------------------------------------------------- the terrace
def terrace():
    sand = ('sand', 'sand', 'sand_c', 'sand_b')
    z = lambda x, y: 0.0
    # Two sizes of flags: the middle runs to the sea, the wings across; a ring of dark stone with a compass between.
    mid = [(8, -4.5), (31, -4.5), (31, 4.5), (8, 4.5)]
    paving(mid, z, 51, sand, course=(.5, .9), stone=(.7, 1.5))
    paving(clip(TER, (8, 4.5), (31, 4.5)), z, 52, sand, course=(.5, .8), turn=90)
    paving(clip(TER, (31, -4.5), (8, -4.5)), z, 53, sand, course=(.5, .8), turn=90)
    c, e = Vector((17, 0, .004)), .004
    pol = lambda r, a, u=0: c+Vector((r*cos(a), r*sin(a), u))
    def ring(m, r0, r1, u, n=72):
        for i in range(n): quad(m, pol(r0, TAU*i/n, u), pol(r1, TAU*i/n, u), pol(r1, TAU*(i+1)/n, u), pol(r0, TAU*(i+1)/n, u))
    ring('slate', 0, 2.5, 0); ring('bronze', 2.42, 2.5, e); ring('sand_c', 1.70, 1.74, e); ring('bronze', .30, .34, 2*e)
    for i in range(8):
        a = TAU*i/8; l, w = (2.2, .33) if i % 2 == 0 else (1.45, .24)
        for s, m in ((-1, 'sand_c'), (1, 'sand')):
            q = [c+UP*e*1.5, pol(w*1.35, a+s*pi/8, e*1.5), pol(l, a, e*1.5)]
            tri(m, *(q if s > 0 else (q[0], q[2], q[1]))) if s < 0 else tri(m, *(q[0], q[2], q[1]))
    for n_, a in (('N', pi/2), ('E', 0), ('S', -pi/2), ('W', pi)):
        text(n_, 'bronze', .24, lambda u, v, a=a: pol(2.29 if n_ in 'NS' else 2.29, a, e*2)+Vector((sin(a), -cos(a), 0))*u*.7+Vector((cos(a), sin(a), 0))*v*.7)
    # The retaining wall: coursed stone down into the cliff's turf, a broad coping under the railing.
    n = len(TER)
    for i in range(n-1):
        a, b = TER[i], TER[i+1]
        wall(a, b, -3.6, -.10, 60+i)
        A, B = Vector((*a, 0)), Vector((*b, 0)); d = (B-A).normalized(); o = Vector((d.y, -d.x, 0)); L = (B-A).length
        gap = (6.5-SKY, 6.5+SKY) if i == 3 else None
        k = max(1, round(L/.95))
        for j in range(k):
            s0, s1 = L*j/k+.004, L*(j+1)/k-.004
            m = A+d*(s0+s1)/2+o*.0
            with at(m.x, m.y, 0, math.degrees(math.atan2(d.y, d.x))): block('sand_c' if j % 3 else 'sand', 0, 0, -.12, s1-s0, .44, .128 if gap and gap[0]-.3 < (s0+s1)/2 < gap[1]+.3 else .20, .018)
        solid_line(A, B, -3.4, .08, .2)
        r = lambda s: A+d*s+UP*.08
        if gap: bar_rail(r(0), r(gap[0]), True, True); bar_rail(r(gap[1]), r(L), True, True)
        else: bar_rail(r(0), r(L), True, i == n-2 or i in (2,) )
    # Buttresses of bigger stone where the wall turns to the sea.
    for x, y in ((31.0, -6.5), (31.0, 6.5), (24, -13), (24, 13)):
        for k in range(8): block(('sand', 'sand_b', 'sand_c')[k % 3], x, y, -3.6+.435*k, .98-.02*k+.03*(k % 2), .98-.02*k, .428, .035)
    # Floor colliders in strips, following the slanting sides.
    for k in range(26):
        y0 = -13+k; ym = min(abs(y0), abs(y0+1))
        x0 = 8 if ym <= 9 else 8+(ym-9)*1.5; x1 = 31 if ym <= 6.5 else 31-(ym-6.5)*(7/6.5)
        BOX((x0, y0, -.9), (x1, y0+1, 0))
        DECK(x0, y0, x1, y0+1)
    # Benches in two bows, facing the water; one at the back wall of plants.
    bench(23.2, -7.2, 0, 90-14, 2.0); bench(23.6, -3.7, 0, 90-5, 2.0); bench(23.6, 3.7, 0, 90+5, 2.0); bench(23.2, 7.2, 0, 90+14, 2.0)
    bench(12.6, 10.4, 0, 180-34, 1.9)
    telescope(30.15, -3.3, 0, -90); telescope(30.15, -5.6, 0, -90-10); telescope(27.0, 9.45, 0, -43)
    litter_bin(21.7, -11.9, 0); litter_bin(9.2, 7.6, 0)
    planter(9.0, -7.9, 11.6, -5.0, 0, 70); planter(9.0, 3.4, 11.6, 6.3, 0, 71)
    panorama(30.25, 4.25)
    photo_frame()
    for y in (-10.5, 10.5): bollard(16.5, y*1.13, 0)
    # A mast with the point's own pennant.
    x, y = 12.9, -11.1
    lathe('sand_c', (x, y, -.02), [(.34, 0), (.34, .16), (.28, .2)], 20); tube('white', (x, y, .15), (x, y, 7.6), .062, .034, 16); ball('bronze', (x, y, 7.66), .065, 14, 8)
    BOX((x-.3, y-.3, 0), (x+.3, y+.3, .2)); BOX((x-.07, y-.07, 0), (x+.07, y+.07, 7.6))
    for m, za, zb in (('sway_flag_r', 7.45, 7.02), ('sway_flag_c', 7.02, 6.86), ('sway_flag_b', 6.86, 6.43)):
        g = [[(x+.05+t*.2, y+.05*sin(t*1.1), v+(6.94-v)*t*.03) for t in range(9)] for v in (zb, (za+zb)/2, za)]
        sheet(m, g, sway=lambda j, i: (.075*i, .55))


def skywalk():
    """A steel platform out past the lip: panes of glass in the floor down its middle, ribbed plate beside them."""
    out = [(31.0, -SKY), (39.2, -SKY), (NOSE, -.85), (NOSE, .85), (39.2, SKY), (31.0, SKY)]
    for s in (-1, 1):
        # two deep girders that run back under the terrace, and their raking struts
        for z0, w, t in ((-.20, .20, .022), (-.62, .20, .022)): cbox('red_lead', (30.6, s*1.35-w/2, z0-t), (39.3, s*1.35+w/2, z0), .003)
        cbox('red_lead', (30.6, s*1.35-.008, -.62), (39.3, s*1.35+.008, -.2), 0)
        for x in (31.6, 33.1, 34.6, 36.1, 37.6, 39.1):
            for t in (-1, 1): box('red_lead', (x-.006, s*1.35, -.62), (x+.006, s*1.35+t*.095, -.21))
        a, b = Vector((31.35, s*1.35, -3.35)), Vector((36.6, s*1.35, -.66))
        tube('red_lead', a, b, .095, seg=18)
        for p, q in ((a, a+(b-a).normalized()*.05), (b-(b-a).normalized()*.05, b)): tube('red_lead', p, q, .15, seg=18)
        block('conc', 31.35, s*1.35, -4.4, .8, .8, 1.05, .04)
        block('red_lead', 31.35, s*1.35, -3.37, .5, .5, .035, .004)
    for x in (31.2, 33.0, 35.0, 37.0, 39.0): cbox('red_lead', (x-.05, -SKY+.03, -.20), (x+.05, SKY-.03, -.06), .003)
    tube('red_lead', (33.4, -1.35, -2.3), (33.4, 1.35, -2.3), .055, seg=14)
    # the edge beam round the platform
    for a, b in zip(out[:-1], out[1:]): beam('steel', (*a, -.10), (*b, -.10), .05, .20, .006)
    # ribbed plates at the sides and in the nose; glass panes down the middle, each in its frame
    for s in (-1, 1):
        q = [(31.0, .72), (39.0, .72), (39.0, SKY), (31.0, SKY)]
        for i in range(4):
            a, b = 31+2*i+.004, 33+2*i-.004
            cbox('plate', (a, min(s*.72, s*(SKY-.02)), -.05), (b, max(s*.72, s*(SKY-.02)), 0), .003)
            with close():
                for k in range(11): cbox('zinc', (a+.05, s*(.80+k*.10)-.012, 0), (b-.05, s*(.80+k*.10)+.012, .004), 0)
    nose = [(39.0, -SKY+.02), (39.2, -SKY+.02), (NOSE-.02, -.84), (NOSE-.02, .84), (39.2, SKY-.02), (39.0, SKY-.02)]
    P = [Vector((x, y, 0)) for x, y in nose]
    for i in range(1, 5): tri('plate', P[0], P[i], P[i+1]); tri('plate', P[0]-UP*.05, P[i+1]-UP*.05, P[i]-UP*.05)
    for i in range(4):
        a, b = 31+2*i, 33+2*i
        for u, v in (((a, -.72, -.06), (a+.05, .72, .001)), ((b-.05, -.72, -.06), (b, .72, .001)), ((a, -.72, -.06), (b, -.67, .001)), ((a, .67, -.06), (b, .72, .001))): cbox('steel', u, v, .002)
        quad('glass_f', (a+.05, -.67, -.003), (b-.05, -.67, -.003), (b-.05, .67, -.003), (a+.05, .67, -.003))
        quad('glass_f', (a+.05, .67, -.045), (b-.05, .67, -.045), (b-.05, -.67, -.045), (a+.05, -.67, -.045))
    glass = [(x, y, 0) for x, y in ((31.15, -SKY+.05), (39.18, -SKY+.05), (NOSE-.06, -.85), (NOSE-.06, .85), (39.18, SKY-.05), (31.15, SKY-.05))]
    for i in range(5): glass_rail(glass[i], glass[i+1], i == 0, True)
    for k in range(10): 
        x0 = 31+k; w = SKY if x0 < 39 else 1.35
        BOX((x0, -w, -.4), (x0+1, w, 0))
    DECK(31, -SKY, NOSE, SKY)
    with close():
        block('steel', 31.62, -SKY+.13, .62, .36, .012, .24, .003)
        text('MAX 20', 'ink', .07, lambda u, v: Vector((31.62-u, -SKY+.1375, .80+v)), .32); text('PERSONS', 'ink', .05, lambda u, v: Vector((31.62-u, -SKY+.1375, .70+v)), .32)


SIGHTS = (('POWER STATION', 1765, -3560, .225), ('GANNET ROCK', None, None, .13), ('PORT SHORESIDE', 2160, 4470, .225))


def panorama(x, y):
    """The view drawn and named: a lectern 3.4 m long at the rail, compass bearings under a drawn horizon."""
    with at(x, y, 0, -90):                               # (the reader looks along +y, his right hand is +x: south)
        w = 3.4
        for s in (-1, 1): block('sand', s*1.25, .1, -.1, .34, .30, .88, .03)
        n, u = Vector((0, -.60, .80)).normalized(), Vector((0, .80, .60)).normalized()
        c = Vector((0, .05, .93))
        beam('iron', c-Vector((w/2+.03, 0, 0))-n*.03, c+Vector((w/2+.03, 0, 0))-n*.03, .72, .05, .008) if 0 else None
        P = lambda a, b, h=0: c+Vector((a, 0, 0))+u*b+n*h
        for lo, hi, m, h in ((-.36, .36, 'iron', 0),):
            q = [P(-w/2-.03, lo, h), P(w/2+.03, lo, h), P(w/2+.03, hi, h), P(-w/2-.03, hi, h)]
            quad(m, *q); quad(m, *[p-n*.045 for p in q[::-1]])
            for i in range(4): quad(m, q[i]-n*.045, q[(i+1) % 4]-n*.045, q[(i+1) % 4], q[i])
        def strip(m, f0, f1, h, k=68):
            for i in range(k):
                a, b = -w/2+w*i/k, -w/2+w*(i+1)/k
                quad(m, P(a, f0(a), h), P(b, f0(b), h), P(b, f1(b), h), P(a, f1(a), h))
        strip('pan_sky', lambda t: -.33, lambda t: .33, .002)
        hz = .02
        strip('pan_far', lambda t: -.33, lambda t: hz, .003); strip('pan_sea', lambda t: -.33, lambda t: -.09+.012*sin(t*9), .004)
        strip('pan_near', lambda t: -.33, lambda t: -.235+.018*sin(t*13+1)+.012*sin(t*31), .005)
        deg = lambda b: -w/2+w*(b+5)/190                 # bearings -5 .. 185 from north by east
        # land at both ends: the north shore with the towers, the cliffs running south
        for a, b, hgt in ((-5, 34, .05), (150, 185, .11)):
            for i in range(24):
                p, q = a+(b-a)*i/24, a+(b-a)*(i+1)/24
                f = lambda t: hz+hgt*max(0, (1-(t-a)/(b-a)) if a < 0 else (t-a)/(b-a))*(.8+.2*sin(t*.9))
                quad('pan_land', P(deg(p), hz-.004, .0055), P(deg(q), hz-.004, .0055), P(deg(q), f(q), .0055), P(deg(p), f(p), .0055))
        gx, gz = GANNET
        for name, sx, sz, up in SIGHTS:
            if sx is None: sx, sz = gx, gz
            dx, dy = sx-AT[0], -(sz-AT[2])
            b = math.degrees(math.atan2(dx, dy)); km = math.hypot(dx, dy)/1000
            t = deg(max(-3, min(183, b)))
            quad('ink', P(t-.0015, hz, .007), P(t+.0015, hz, .007), P(t+.0015, up+.02, .007), P(t-.0015, up+.02, .007))
            off = .02 if t < w/2-.6 else -.02
            text(name, 'ink', .040, lambda a, v: P(t+off+a, up+v, .007), .55, 'LEFT' if off > 0 else 'RIGHT'); text('%.1f km' % km, 'ink', .030, lambda a, v: P(t+off+a, up-.045+v, .007), .4, 'LEFT' if off > 0 else 'RIGHT')
            if name == 'GANNET ROCK':
                for i in range(12):
                    p, q = -.10+.2*i/12, -.10+.2*(i+1)/12; f = lambda s: hz+.045*math.sqrt(max(0, 1-(s/.1)**2))
                    quad('pan_land', P(t+p, hz-.004, .006), P(t+q, hz-.004, .006), P(t+q, f(q), .006), P(t+p, f(p), .006))
                quad('white', P(t+.02, hz+.035, .0065), P(t+.030, hz+.035, .0065), P(t+.028, hz+.10, .0065), P(t+.022, hz+.10, .0065))
            if name == 'POWER STATION':
                for k in (0, .06): quad('white', P(t-.03+k, hz+.03, .0065), P(t+.01+k, hz+.03, .0065), P(t+.004+k, hz+.12, .0065), P(t-.024+k, hz+.12, .0065))
        for i in range(0, 181, 15):
            t = deg(i); l = .03 if i % 45 == 0 else .016
            quad('white', P(t-.0014, -.33, .007), P(t+.0014, -.33, .007), P(t+.0014, -.33+l, .007), P(t-.0014, -.33+l, .007))
        for i, nm in ((0, 'N'), (45, 'NE'), (90, 'E'), (135, 'SE'), (180, 'S')): text(nm, 'white', .045, lambda a, v: P(deg(i)+a, -.268+v, .007))
        text('RAVEN POINT  -  52 METRES ABOVE THE SEA', 'white', .05, lambda a, v: P(a, -.165+v, .007), 2.0)
        BOX((-w/2, -.25, 0), (w/2, .38, 1.12))


def info(x, y, turn):
    """The board at the start of the path: the way, the cliffs' story, how to behave here."""
    with at(x, y, level(x), turn):
        for s in (-1, 1): cbox('post', (s*1.02-.06, -.06, -.5), (s*1.02+.06, .06, 2.15), .012); BOX((s*1.02-.07, -.07, 0), (s*1.02+.07, .07, 2.1))
        cbox('post', (-1.3, -.36, 2.13), (1.3, .36, 2.19), .01); cbox('roof', (-1.33, -.39, 2.19), (1.33, .39, 2.215), .004)
        cbox('iron', (-.97, -.03, .75), (.97, .03, 1.98), .006); BOX((-.97, -.05, .75), (.97, .05, 1.98))
        for s in (-1, 1):                                    # (the same print on both sides)
            P = lambda a, b, h=0: Vector((s*a, -s*(.031+h), b))
            q = lambda m, a0, b0, a1, b1, h: quad(m, P(a0, b0, h), P(a1, b0, h), P(a1, b1, h), P(a0, b1, h))
            q('print', -.94, .78, .94, 1.95, .001); q('teal', -.94, 1.74, .94, 1.95, .002)
            text('RAVEN POINT', 'white', .13, lambda u, v: P(u-.88, 1.845+v, .003), 1.2, 'LEFT')
            for i, l in enumerate(('These cliffs are black basalt: lava that ran', 'to the sea and cooled. Each band is one', 'flow; the pale lines are ash between them.', '', 'The sea takes a hand of rock a year. The', 'stacks offshore were headlands once.')): text(l, 'ink', .052, lambda u, v: P(u-.88, 1.64-i*.075+v, .003), 1.02, 'LEFT') if l else None
            for i, l in enumerate(('Stay on the path and behind the rail.', 'Keep dogs on a lead. Take litter home.', 'No drones: birds nest in the face.')): text(l, 'red', .048, lambda u, v: P(u-.88, 1.06-i*.075+v, .003), 1.02, 'LEFT')
            # the cliff in section: flows of lava, the sea, the skywalk
            for k in range(8):
                b0, b1 = .90+k*.085, .90+(k+1)*.085
                q(('band_a', 'band_b', 'band_c', 'band_b')[k % 4], .28, b0, .62+.018*((k*5) % 3)-k*.004, b1, .002)
            q('pan_far', .28, .82, .90, .905, .0025); q('ink', .50, 1.58, .74, 1.592, .003)
            for k in range(6): q('ink', .55+k*.037, 1.592, .554+k*.037, 1.63, .003)
            text('52 m', 'ink', .05, lambda u, v: P(.78+u, 1.24+v, .003))


def photo_frame():
    """A frame of rusted plate to be photographed in, with the cliffs to the south behind."""
    with at(20.0, -11.2, 0, 14):
        w, h, z = 2.5, 1.65, .55
        for s in (-1, 1): cbox('corten', (s*w/2-(.0 if s > 0 else .14), -.14, .0), (s*w/2+(.14 if s > 0 else 0), .14, z+h+.14), .006); block('corten', s*(w/2+.07), 0, 0, .34, .46, .014, .003); BOX((s*(w/2+.07)-.09, -.15, 0), (s*(w/2+.07)+.09, .15, z+h))
        for b in (z-.32, z+h): cbox('corten', (-w/2, -.14, b), (w/2, .14, b+(.32 if b < 1 else .14)), .006)
        for s in (-1, 1): raised('RAVEN POINT', 'cream', .19, lambda u, v: Vector((-s*u, s*.1405, z-.16+v)), Vector((0, s, 0)), .014, 2.2)
        BOX((-w/2, -.15, z-.32), (w/2, .15, z)); BOX((-w/2, -.15, z+h), (w/2, .15, z+h+.14))


def people():
    NODE('in', (-48, 0, PARK)); NODE('exit', (-35, 0, PARK), 'in'); NODE('p1', (-22.5, 0, level(-22.5)), 'exit'); NODE('plaza', (-15, 1.5, PLAZA), 'p1')
    NODE('hatch', (-15, 3.9, PLAZA), 'plaza'); NODE('tables', (-15, -1.6, PLAZA), 'plaza'); NODE('p2', (-7.5, 0, level(-7.5)), 'plaza'); NODE('ter', (8.4, 0, 0), 'p2')
    NODE('mid', (18.5, 0, 0), 'ter'); NODE('front', (27, 0, 0), 'mid'); NODE('fn', (27, 6.5, 0), 'front'); NODE('fs', (27, -6.5, 0), 'front')
    NODE('north', (18, 9.5, 0), 'fn', 'mid'); NODE('south', (17.5, -8.6, 0), 'fs', 'mid'); NODE('sky', (32, 0, 0), 'front'); NODE('nose', (38.6, 0, 0), 'sky')
    far = lambda x, y, dx, dy: (x+dx*200, y+dy*200, -30)
    def look(kind, x, y, dx, dy): SPOT(kind, (x, y, 0), (dx, dy), far(x, y, dx, dy))
    look('spotter_hi', 40.1, .25, 1, .1); look('spotter_hi', 37.4, -1.35, .15, -1)
    for x, y, dx, dy in ((36.0, 1.35, .2, 1), (30.4, -2.45, 1, -.1), (28.7, -8.1, .75, -.66), (27.0, -9.6, .6, -.8), (29.0, 7.8, .8, .6), (25.4, 11.1, .5, .86), (18.4, 12.4, .1, 1), (15.9, 12.4, -.1, 1), (24.0, -12.3, .2, -1), (30.4, 6.35, 1, .2)): look('spotter', x, y, dx, dy)
    # somebody at a telescope, somebody before the frame with a camera, a reader at the panorama
    look('spotter', 29.4, -3.3, 1, 0); look('spotter', 19.3, -8.2, .24, -.97)
    for x, y in ((14.0, 5.6), (21.0, -9.0), (-18.6, -.2)):
        z = level(x)
        for k in range(3):
            a = TAU*k/3+.4; SPOT('group', (x+.62*cos(a), y+.62*sin(a), z), (-cos(a), -sin(a)))


GANNET = [tuple(map(float, l.split()[1::2])) for l in ''.join(p.read_text() for p in (ROOT/'levels/city/places/gannet').glob('*.places')).splitlines() if l.strip().startswith('at ')][0]
car_park(); path(); toilets(); kiosk(); terrace(); skywalk()
info(-23.2, 2.75, 0)
bench(-19.6, 7.9, PLAZA, -28, 1.9); picnic(-18.4, -5.0, PLAZA, 6); picnic(-11.2, -4.9, PLAZA, -8); litter_bin(-9.0, 5.0, PLAZA); litter_bin(-33.4, 2.9, PARK)
for s in (-1, 1): bench(-1.5, s*2.35, level(-1.5)-.05, 0 if s > 0 else 180, 1.8)
people()
# Warnings on the turf outside the rail: the way to the edge is not a way.
for x, y, t in ((9.5, 14.6, 20), (9.5, -14.6, 160)):
    with at(x, y, -1.2, t):
        for s in (-1, 1): cbox('post', (s*.36-.04, -.04, -.5), (s*.36+.04, .04, 1.65), .008)
        block('yellow', 0, 0, .98, .9, .03, .62, .006)
        for s in (-1, 1): text('CLIFF EDGE', 'ink', .13, lambda u, v: Vector((s*u, -s*.0165, 1.42+v)), .8); text('KEEP BACK', 'ink', .11, lambda u, v: Vector((s*u, -s*.0165, 1.18+v)), .8)
        BOX((-.45, -.06, 0), (.45, .06, 1.65))


def save(name): print(name, write_mesh(str(OUT/(name+'.mesh'))), 'triangles in', len(G), 'parts', flush=True)
save('viewpoint')
G = fine
save('fittings')
for x, z, x1, z1, w in DECKS: records.append('deck %.3f %.3f %.3f %.3f %.3f' % (x, z, x1, z1, w))
records.append('nograss %.2f %.2f %.2f %.2f' % (CX0-.5, -CY-.2, CX1+.2, CY+.2)); records.append('nograss %.2f %.2f %.2f %.2f' % (CX1, -HALF-.25, PX[3], HALF+.25))
records.append('nograss %.2f %.2f %.2f %.2f' % (PX[1]-.2, -PLAZA_Y[1]-.2, PX[2]+.2, -PLAZA_Y[0]+.2)); records.append('nograss -34.0 -9.0 -28.2 -1.6')
for x0, y0, x1, y1, top in SHELTERS: records.append('shelter %.3f %.3f %.3f %.3f %.3f' % (x0, -y1, x1, -y0, top))
for x, y, z, a, b, c in BOXES: records.append('box %.3f %.3f %.3f %.3f %.3f %.3f' % (x, z, -b, a, c, -y))
for x, y, z, _ in LIGHTS: records.append('lightin %.3f %.3f %.3f %.2f night' % (x, z, -y, 1.0 if z < level(x)+1.2 else 0.7))
HEAD = '# %s of Raven Point (engine/place_package.h), from its `at`; written by tools/clifftop/make_viewpoint.py\n'
def put(name, what, lines): (OUT/name).write_text(HEAD % what+'\n'.join(lines)+'\n', newline='\n')
put('viewpoint.col', 'the sidecar', records)
(OUT/'viewpoint.paint').write_text('vibe-paint 1\nwear_seed 1977\n'+HEAD % 'the paint'+'\n'.join(paint)+'\n', newline='\n')
g = lambda p: '%.3f %.3f %.3f' % (p[0], p[2], -p[1])
nav = ['# kinds: spotter / spotter_hi (at the rail, on the skywalk), vendor (in the kiosk), counter (before it), spotseat, group', 'late']
for k, p, yaw, aim in SEATS: nav.append('seat %s %s %.4f' % (k, g(p), yaw))
for k, p in NODES.items(): nav.append('node %s %s' % (k, g(p)))
for a, b in LINKS: nav.append('link %s %s' % (a, b))
for k, p, yaw, aim in SPOTS: nav.append('spot %s %s %.4f' % (k, g(p), yaw)+(' '+g(aim) if aim else ''))
put('russet_point.nav', "the people's places", nav)


# ---------------------------------------------------------------- the ground
def rect(x0, y0, x1, y1): return '  shape rect %.2f %.2f %.2f %.2f\n' % (AT[0]+x0, AT[2]-y1, AT[0]+x1, AT[2]-y0)
T = AT[1]
(OUT/'viewpoint.places').write_text(HEAD % 'the ground'+f'''# The levels - car park, plaza, terrace and the ramps between them - are in the sea cliffs' rule (engine/russet_point.h:
# the clifftop is stored in levels/city/regions, vibe_placeauthor sea_cliffs). Here is what stands clear of the
# place, the dip under its paving, and the car park's level once more: the road's shelf ends in it, and where the shelf
# stops the tiles must have nothing to add.
place russet_point
  order 340
{rect(CX0-.4, -CY-1.2, CX1+.4, CY+1.2)}{rect(CX1-.5, -HALF-.5, PX[0], CY+1.0)}  clear rocks 6
  clear props 3
  clear trees 9
  at {AT[0]:.1f} {T:.2f} {AT[2]:.1f}
  tag roadside
  ground flat {T+PARK-.08:.2f} blend 18
  woods 8 26
place russet_point_ramp
  order 341
{rect(PX[0], -HALF-.5, PX[1], HALF+.5)}  clear trees 9
  clear props 2
  clear rocks 3
  tag roadside
place russet_point_plaza
  order 342
{rect(PX[1], PLAZA_Y[0]-.4, PX[2], PLAZA_Y[1]+.4)}  clear trees 9
  clear props 2
  clear rocks 3
  tag roadside
place russet_point_walk
  order 343
{rect(PX[2], -HALF-.5, PX[3], HALF+.5)}  clear trees 9
  clear props 2
  clear rocks 3
  tag roadside
place russet_point_terrace
  order 344
{rect(8, -8.8, 24, 8.8)}{rect(13.5, -12.6, 24, 12.6)}  clear trees 14
  clear props 2
  clear rocks 3
  tag roadside
# (`clear rocks 0`: no loose stone on the paving, and the cliff's rock walls still stand right below the rim)
place russet_point_rim
  order 345
{rect(24, -9.0, 28, 9.0)}{rect(28, -6.6, 30.8, 6.6)}  clear trees 14
  clear props 2
  clear rocks 0
  tag roadside
# ... and under the paving the ground lies 35 cm lower
place russet_point_paving
  order 346
{rect(CX0+.2, -CY+.1, CX1, CY-.1)}{rect(CX1-.1, -HALF-.25, PX[1]+.1, HALF+.25)}{rect(PX[1]-.25, PLAZA_Y[0]-.25, PX[2]+.25, PLAZA_Y[1]+.25)}{rect(PX[2]-.1, -HALF-.25, 8.6, HALF+.25)}{rect(-33.9, HALF, PX[0], 8.5)}{rect(8.2, -8.3, 27.4, 8.3)}{rect(27.2, -5.8, 30.6, 5.8)}{rect(30.5, -1.6, 33, 1.6)}{rect(14.6, -12.2, 23.2, 12.2)}{rect(11.6, -10, 25.2, 10)}  tag roadside
  tag paving
  ground sink 0.35 feather -0.4 0.0
''', newline='\n')
print(len(BOXES), 'colliders,', len(LIGHTS), 'lights,', len(BAYS), 'bays,', len(SEATS), 'seats,', len(SPOTS), 'spots')


# ---------------------------------------------------------------- the far view
# The same place built again from plain shapes: whole floors for flags, whole faces for blocks, posts and rails without bars.
def paving(poly, z, *a, **k):
    P = [Vector((x, y, z(x, y))) for x, y in poly]
    for i in range(1, len(P)-1): tri('sand', P[0], P[i], P[i+1])
def wall(a, b, z0, z1, seed, thick=.34, **k): quad('sand', (*a, z0), (*b, z0), (*b, z1), (*a, z1))
def cbox(m, lo, hi, r=0, along=None): box(m, lo, hi)
def text(*a, **k): pass
def raised(*a, **k): pass
def bicycle(*a, **k): pass
def planter(x0, y0, x1, y1, z, seed): box('sand', (x0, y0, z), (x1, y1, z+.5))
def telescope(x, y, z, turn): box('blue', (x-.08, y-.08, z), (x+.08, y+.08, z+1.3))
def litter_bin(x, y, z, turn=0): box('iron', (x-.25, y-.25, z), (x+.25, y+.25, z+1))
def bollard(x, y, z, light=True): box('iron', (x-.07, y-.07, z), (x+.07, y+.07, z+.87))
def boulder(x, y, z, r, seed): blob('rock', (x, y, z+r*.18), r*1.2, r*.95, r*.78, seed, 8, 5, .2)
_tube = tube
def tube(g, a, b, r0, r1=None, seg=12, caps=True):
    if r0 > .03: _tube(g, a, b, r0, r1, min(seg, 5), False)
def bar_rail(a, b, first=True, last=True):
    a, b = Vector(a), Vector(b)
    beam('oak', a+UP*1.105, b+UP*1.105, .145, .058, 0)
    n = max(1, round((b-a).length/1.85))
    for i in range(n+1): p = a.lerp(b, i/n); box('iron', p-Vector((.04, .04, 0)), p+Vector((.04, .04, 1.08)))
def glass_rail(a, b, first=True, last=True):
    a, b = Vector(a), Vector(b)
    beam('steel', a+UP*1.115, b+UP*1.115, .05, .05, 0)
    quad2('glass', a, b, b+UP*1.05, a+UP*1.05)
class close:
    """Nothing of what is only drawn from near by."""
    def __enter__(self):
        global G
        self.old, G = G, {}
    def __exit__(self, *a):
        global G
        G = self.old


G = {}
car_park(); path(); toilets(); kiosk(); terrace(); skywalk(); info(-23.2, 2.75, 0)
G = {'far.'+g.split('.', 1)[1]: v for g, v in G.items()}
save('distant')

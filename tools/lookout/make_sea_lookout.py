"""The sea lookout beside Shoreside's car park. Run headless in Blender. X east, Y north, Z up.
The origin is the middle of the round deck on the terrace (home 1976, 48.5, 2646)."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
OUT = ROOT/'levels/city/places/sea_lookout'
OUT.mkdir(exist_ok=True, parents=True)
cos, sin, pi = math.cos, math.sin, math.pi
HOME = (1976.0, 2646.0)
R, TOP, WALK = 7.6, .62, 1.15           # the deck's radius and height, half the width of the walk to it
SIDES = 16
START = -21.0                           # where the walk leaves the footpath along the parking bays
GATE = START+.55
records, glyphs, fine = [], {}, {}


class close:
    def __enter__(self):
        global G
        self.old, G = G, fine
    def __exit__(self, *a):
        global G
        G = self.old


def pol(r, a, z=0.0): return Vector((r*cos(a), r*sin(a), z))


def block(m, x, y, z, w, d, h, r=0, solid=False):
    a, b = (x-w/2, y-d/2, z), (x+w/2, y+d/2, z+h)
    cbox(m, a, b, r) if r else box(m, a, b)
    if solid: BOX(a, b)


def text(body, m, size, place, limit=99, align='CENTER'):
    """Flat lettering; `place` maps its (across, up) to a point."""
    key = body, size, limit, align
    if key not in glyphs:
        c = bpy.data.curves.new('Type', 'FONT')
        c.body, c.align_x, c.align_y, c.size, c.resolution_u = body, align, 'CENTER', size, 3
        o = bpy.data.objects.new('Type', c)
        bpy.context.collection.objects.link(o)
        bpy.context.view_layer.update()
        k = min(1, limit/max(o.dimensions.x, .01))
        me = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        me.calc_loop_triangles()
        glyphs[key] = [[(me.vertices[i].co.x*k, me.vertices[i].co.y*k) for i in t.vertices] for t in me.loop_triangles]
        bpy.data.objects.remove(o, do_unlink=True)
    for t in glyphs[key]:
        tri(m, *[place(u, v) for u, v in t])


def deck():
    # Sixteen sections; the boards run round the middle, mitred on a joist at every corner.
    step = TAU/SIDES
    board, gap = .142, .007
    for s in range(SIDES):
        a, b = (s-.5)*step, (s+.5)*step
        r, i = 1.02, 0
        while r+board < R:
            m = 'plank' if (s*7+i*5) % 9 else 'plank_b'
            o = r+board-gap
            along = pol(1, b)-pol(1, a)
            quad(m, pol(r, a, TOP), pol(o, a, TOP), pol(o, b, TOP), pol(r, b, TOP), along=along)
            r += board; i += 1
        quad('shade', pol(.9, a, TOP-.03), pol(R, a, TOP-.03), pol(R, b, TOP-.03), pol(.9, b, TOP-.03))
        quad('shade', pol(.2, b, TOP-.06), pol(R, b, TOP-.06), pol(R, a, TOP-.06), pol(.2, a, TOP-.06))
        # A stainless strip covers the mitre; a double rim beam closes the boards' ends.
        beam('beamwood', pol(R-.03, a, TOP-.12), pol(R-.03, b, TOP-.12), .09, .25, .012)
        beam('beamwood', pol(R-.42, a, TOP-.23), pol(R-.42, b, TOP-.23), .14, .24, .012)
        with close():
            beam('steel', pol(1.05, a, TOP+.001), pol(R-.05, a, TOP+.001), .028, .006, 0)
        beam('beamwood', pol(.5, a, TOP-.17), pol(R-.1, a, TOP-.17), .09, .2, 0)
        for r in (3.4, R-.42):
            p = pol(r, a)
            tube('beamwood', (p.x, p.y, -5.5), (p.x, p.y, TOP-.3), .12, seg=10)
            lathe('stone', (p.x, p.y, -.14), [(.24, 0), (.24, .12), (.17, .2)], 12)
        with close():
            p, q = pol(R-.42, a), pol(R-.42, b)
            tube('steel', (p.x, p.y, -2.0), (q.x, q.y, TOP-.38), .012, seg=6)
            tube('steel', (q.x, q.y, -2.0), (p.x, p.y, TOP-.38), .012, seg=6)
    # Coarse colliders for the round floor: strips across it.
    for k in range(-7, 8):
        half = math.sqrt(max(.3, R*R-(abs(k)+.3)**2))-.12
        BOX((-half, k-.5, -.6), (half, k+.5, TOP))
    records.append('deck %.3f 0 %.3f 0 %.3f' % (-R, R, 2*R))


def rail(a, b, seat=False):
    # Between two posts: an oak hand rail, a steel rail under it and five cables with their tensioners.
    a, b = Vector(a), Vector(b)
    up = Vector((0, 0, 1))
    beam('oak', a+up*1.09, b+up*1.09, .135, .05, .016)
    beam('dark', a+up*1.045, b+up*1.045, .05, .025, 0)
    with close():
        for i in range(5):
            z = .15+i*.175
            tube('steel', a+up*z, b+up*z, .0048, seg=5, caps=False)
            d = (b-a).normalized()
            for p, s in ((a, 1), (b, -1)):
                tube('steel', p+d*s*.05+up*z, p+d*s*.17+up*z, .0105, seg=7)


def railpost(p, turn):
    with at(p[0], p[1], p[2], turn):
        block('dark', 0, 0, -.28, .055, .085, 1.315, .01)
        block('steel', 0, 0, .0, .13, .15, .012)
        with close():
            for s in (-1, 1):
                tube('steel', (s*.045, .05, .012), (s*.045, .05, .024), .011, seg=6)
                tube('steel', (s*.045, -.05, .012), (s*.045, -.05, .024), .011, seg=6)


def railings():
    n = 36
    gate = math.asin((WALK+.12)/(R-.12))
    span = TAU-2*gate
    pts = [pol(R-.12, pi+gate+span*i/n, TOP) for i in range(n+1)]
    for i, p in enumerate(pts):
        railpost(p, math.degrees(math.atan2(p.y, p.x))+90)
        if i:
            q = pts[i-1]
            rail(q, p)
            lo = (min(p.x, q.x)-.05, min(p.y, q.y)-.05, TOP)
            BOX(lo, (max(p.x, q.x)+.05, max(p.y, q.y)+.05, TOP+1.12))
    # ... and down the walk, following its ramp.
    x1 = -math.sqrt((R-.12)**2-(WALK+.12)**2)
    m = 9
    for s in (-1, 1):
        old = None
        for i in range(m+1):
            x = x1+(START+1.6-x1)*i/m
            p = Vector((x, s*(WALK+.12), ramp(x)))
            railpost(p, 0)
            if old is not None:
                rail(old, p)
                BOX((p.x, p.y-.05, p.z), (old.x, p.y+.05, old.z+1.12))
            old = p


def ramp(x):
    t = max(0, min(1, (x-START)/(-R-.2-START)))
    return .07+(TOP-.07)*t


def walk():
    x, i = START, 0
    while x < -R+.12:
        a, b = x, x+.138
        m = 'plank' if i*5 % 8 else 'plank_b'
        za, zb = ramp(a), ramp(b)
        w = WALK+.10
        quad(m, (a, -w, za), (b, -w, zb), (b, w, zb), (a, w, za), along=(0, 1, 0))
        for s in (-1, 1):
            q = [(a, s*w, za), (b, s*w, zb), (b, s*w, zb-.035), (a, s*w, za-.035)]
            quad(m, *(q if s > 0 else q[::-1]))
            quad(m, *(q[::-1] if s > 0 else q))
        x += .145; i += 1
    quad('shade', (START, -WALK, .035), (-R+.3, -WALK, TOP-.035), (-R+.3, WALK, TOP-.035), (START, WALK, .035))
    for s in (-1, 1):
        beam('beamwood', (START, s*(WALK-.05), -.07), (-R+.4, s*(WALK-.05), TOP-.15), .09, .2, .01)
        for k in range(6):
            x = START+1.2+k*2.3
            tube('beamwood', (x, s*(WALK-.05), -2.5), (x, s*(WALK-.05), ramp(x)-.15), .085, seg=8)
    n = 14
    for k in range(n):
        a, b = START+(-R+.2-START)*k/n, START+(-R+.2-START)*(k+1)/n
        BOX((a, -WALK-.1, -.6), (b, WALK+.1, ramp((a+b)/2)))
    records.append('deck %.3f 0 %.3f 0 %.3f' % (START-1.5, -R, 2*WALK+.6))
    # A threshold of paving joins the footpath.
    for i in range(3):
        for j in range(4):
            block('paver', START-1.27+.5*i, -1.05+.7*j, -.35, .485, .685, .395+.012*((i+j) % 2), .01)
    BOX((START-1.55, -1.42, -.35), (START, 1.42, .055))


def curved_bench(a0, a1, r=4.75):
    # Slatted seat and back, bent to the deck. It looks across the middle to the water.
    n = 9
    def arc(m, rr, z, w, h, r_=.008):
        for i in range(n):
            a, b = a0+(a1-a0)*i/n, a0+(a1-a0)*(i+1)/n
            beam(m, pol(rr, a, TOP+z), pol(rr, b, TOP+z), w, h, r_)
    for i in range(5): arc('oak', r-.02+i*.098, .455-.006*i, .084, .038)
    for i in range(4): arc('oak', r+.475+.034*i, .60+.105*i, .03, .085)
    for i in range(n+1):
        a = a0+(a1-a0)*i/n
        p = pol(r+.2, a)
        with at(p.x, p.y, TOP, math.degrees(a)):
            block('dark', 0, 0, .405, .5, .045, .035, .008)
            beam('dark', (-.17, 0, 0), (-.2, 0, .41), .045, .05, .006)
            beam('dark', (.19, 0, 0), (.21, 0, .41), .045, .05, .006)
            beam('dark', (.235, 0, .40), (.40, 0, 1.0), .045, .035, .006)
            if i in (0, 3, 6, n):
                beam('oak', (-.21, 0, .66), (.27, 0, .68), .06, .035, .01)
                beam('dark', (-.19, 0, .43), (-.19, 0, .65), .035, .035, 0)
        if i < n:
            c = pol(r+.22, a+(a1-a0)/n/2)
            BOX((c.x-.33, c.y-.33, TOP), (c.x+.33, c.y+.33, TOP+.47))
    # Warm light under the seat.
    arc('strip', r+.02, .39, .018, .014, 0)


def pergola():
    # Eight radial frames over the benches with slats closer together toward the back: shade where one sits.
    A = [pi+s*(.36+.29*i) for s in (-1, 1) for i in range(5)]
    for a in A:
        p, q = pol(5.95, a, TOP), pol(3.55, a, TOP+3.02)
        block_at = Vector((p.x, p.y, TOP))
        with at(p.x, p.y, TOP, math.degrees(a)):
            for s in (-1, 1):
                block('oak', 0, s*.065, 0, .16, .055, 2.86, .012)
            block('dark', 0, 0, 0, .19, .21, .09, .012)
            BOX((-.1, -.1, 0), (.1, .1, 2.85))
        beam('oak', pol(6.7, a, TOP+2.62), q, .07, .19, .014)
        beam('oak', pol(5.95, a, TOP+1.95), pol(5.0, a, TOP+2.72), .055, .1, .01)
    for s in (-1, 1):
        for i in range(17):
            r = 3.62+.183*i
            z = TOP+3.13-(r-3.55)*(.40/3.15)
            for k in range(4):
                a, b = pi+s*(.36+.29*k), pi+s*(.36+.29*(k+1))
                over = .04 if k == 0 else 0
                beam('slat', pol(r, a-s*over, z), pol(r, b+s*(.04 if k == 3 else 0), z), .045, .075, .006)
        # Lamps on a cable below the front edge.
        with close():
            for k in range(4):
                a, b = pi+s*(.36+.29*k), pi+s*(.36+.29*(k+1))
                line = sag(pol(3.7, a, TOP+2.93), pol(3.7, b, TOP+2.93), .13, 8)
                rope('dark', line, .006, 5)
                for p in line[1:-1:2]:
                    tube('dark', p, p-Vector((0, 0, .05)), .012, seg=6)
                    ball('bulb', p-Vector((0, 0, .082)), .034, 9, 6)
        c = pol(4.6, pi+s*.94, TOP+2.55)
        LIGHT(c)


def viewer(a):
    # A coin viewer: a cast pedestal, a yoke and the big pair of glasses, turned a little down to the water.
    p = pol(6.55, a)
    with at(p.x, p.y, TOP, math.degrees(a)-90):
        lathe('teal', (0, 0, 0), [(.23, 0), (.23, .035), (.13, .10), (.075, .2), (.062, .84), (.09, .92), (.09, .98), (.05, 1.0)], 20)
        for i in range(6):
            q = pol(.19, TAU*i/6)
            tube('steel', (q.x, q.y, .034), (q.x, q.y, .052), .014, seg=6)
        block('teal', 0, 0, .98, .20, .15, .07, .02)
        for s in (-1, 1):
            beam('teal', (s*.15, 0, 1.02), (s*.17, 0, 1.36), .035, .10, .012)
            tube('steel', (s*.18, 0, 1.33), (s*.205, 0, 1.33), .032, seg=12)
        beam('teal', (-.15, 0, 1.04), (.15, 0, 1.04), .10, .04, .012)
        d, u = Vector((0, .985, -.17)), Vector((0, .17, .985))
        c = Vector((0, 0, 1.34))
        for s in (-1, 1):
            o = c+Vector((s*.072, 0, 0))
            tube('teal', o-d*.16, o+d*.13, .052, .066, 18)
            tube('teal', o+d*.13, o+d*.27, .074, .078, 18)
            tube('steel', o+d*.268, o+d*.276, .080, seg=18)
            tube('lens', o+d*.277, o+d*.2785, .067, seg=18)
            tube('dark', o-d*.24, o-d*.16, .036, .044, 14)
            tube('rubber', o-d*.27, o-d*.24, .041, .036, 14)
        beam('teal', c-d*.13+u*.03, c+d*.18+u*.03, .10, .09, .02)
        block('steel', 0, -.085, 1.08, .085, .02, .11, .008)
        block('dark', 0, -.097, 1.135, .004, .004, .035)
        BOX((-.2, -.2, 0), (.2, .25, 1.45))
        block('steel', 0, -.42, .13, .44, .28, .02, .006)
        for s in (-1, 1): block('dark', s*.18, -.42, 0, .03, .24, .13)


# Bearings and distances are worked out from where things stand on the map.
SIGHTS = [('CASTLE', 0, 0), ('AIRFIELD', 1290, -500), ('WEST COURT', 1606, 4096), ('MOUNT BRUNA', -2900, 2900),
          ('POWER STATION', 1705, -3760), ('TIDELINE BEACH', 2055, 2690)]


def table():
    # The orientation table: a stone drum with an engraved bronze plate, a true compass.
    lathe('stone', (0, 0, -.6), [(.98, 0), (.98, TOP+.60+.02), (.70, TOP+.6+.1), (.62, TOP+.6+.72), (.80, TOP+.6+.84), (.80, TOP+.6+.92)], 40)
    z = TOP+.92
    lathe('bronze', (0, 0, z), [(.77, 0), (.77, .016), (.74, .024)], 48)
    z += .0255
    def ring(r, w, m='engrave', n=72):
        for i in range(n):
            a, b = TAU*i/n, TAU*(i+1)/n
            quad(m, pol(r-w/2, a, z), pol(r+w/2, a, z), pol(r+w/2, b, z), pol(r-w/2, b, z))
    ring(.70, .006); ring(.44, .005); ring(.20, .005)
    for i in range(72):
        a = TAU*i/72
        l = .035 if i % 6 == 0 else .018
        t = Vector((-sin(a), cos(a), 0))*.0016
        quad('engrave', pol(.70-l, a, z)-t, pol(.70, a, z)-t, pol(.70, a, z)+t, pol(.70-l, a, z)+t)
    for i in range(8):
        a = TAU*i/8
        l, w = (.41, .058) if i % 2 == 0 else (.27, .04)
        for s, m in ((-1, 'engrave'), (1, 'brass')):
            side = pol(w*1.5, a+s*pi/4, z+.001)
            q = [Vector((0, 0, z+.001)), side, pol(l, a, z+.001)]
            tri(m, *(q if s < 0 else (q[0], q[2], q[1])))
    def radial(body, a, r, size, limit):
        flip = cos(a) < -.01
        def place(u, v):
            if flip: u, v = -u, -v
            return pol(r+u, a, z)+Vector((-sin(a), cos(a), 0))*v
        text(body, 'engrave', size, place, limit)
    for name, a in (('E', 0), ('N', pi/2), ('W', pi), ('S', 1.5*pi)):
        def place(u, v, a=a):
            return pol(.475, a, z)+Vector((sin(a), -cos(a), 0))*u+pol(v, a)
        text(name, 'engrave', .062, place)
    for name, x, hz in SIGHTS:
        dx, dy = x-HOME[0], HOME[1]-hz
        km = math.hypot(dx, dy)/1000
        a = math.atan2(dy, dx)
        t = Vector((-sin(a), cos(a), 0))
        tri('brass', pol(.735, a, z), pol(.70, a, z)+t*.014, pol(.70, a, z)-t*.014)
        radial('%s  %.1f km' % (name, km) if km > .3 else name, a, .60, .031, .165)
    BOX((-.8, -.8, TOP), (.8, .8, TOP+.94))


def board(x, y, turn, title, lines, big=False):
    with at(x, y, ramp(x) if x < -R else TOP, turn):
        w = 1.24
        for s in (-1, 1): beam('dark', (s*.48, .10, 0), (s*.48, .04, .86), .05, .05, .008)
        n, u = Vector((0, -.56, .83)).normalized(), Vector((0, .83, .56)).normalized()
        c = Vector((0, 0, .98))
        q = [c+Vector((sx*w/2, 0, 0))+u*sy*.36 for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        beam('oak', c-u*.39-n*.03, c+u*.39-n*.03, w+.08, .05, .012)
        quad('print', *[p+n*.004 for p in q])
        def put(ox, oy): return lambda a, b: c+n*.0055+Vector((ox+a, 0, 0))+u*(oy+b)
        text(title, 'ink', .10, put(-.56, .26), 1.1, 'LEFT')
        for i, l in enumerate(lines): text(l, 'ink', .046, put(-.56, .125-.072*i), 1.1, 'LEFT')
        # A drawn horizon: bluff, sand, sea.
        for k in range(24):
            a, b = -.56+k*.0467, -.56+(k+1)*.0467
            for j, m in enumerate(('wave_a', 'wave_b')):
                f = lambda t: -.245-.035*j+.014*sin(t*19+j*2)
                quad(m, *[c+n*(.006+.001*j)+Vector((s, 0, 0))+u*h for s, h in ((a, -.345), (b, -.345), (b, f(b)), (a, f(a)))])
        BOX((-.64, -.24, 0), (.64, .3, 1.15))


def gate_sign():
    # At the parking bays, where people get out of their cars.
    for s in (-1, 1):
        x, y = GATE, s*1.72
        block('stone', x, y, -.3, .46, .46, .86, .03, True)
        for dx in (-.075, .075): block('oak', x+dx, y, .56, .07, .17, 2.55, .012)
        block('dark', x, y, .56, .25, .22, .07, .01)
        BOX((x-.12, y-.12, .5), (x+.12, y+.12, 3.1))
        block('lampbody', x-.0, y, 3.11, .2, .2, .20, .02)
        LIGHT((x-.1, y, 2.9))
    beam('oak', (GATE, -2.2, 2.86), (GATE, 2.2, 2.86), .09, .22, .014)
    beam('oak', (GATE, -1.62, 2.32), (GATE, 1.62, 2.32), .06, .10, .012)
    block('teal', GATE, 0, 2.38, .05, 3.0, .36, .012)
    for s in (-1, 1):
        text('SEA  LOOKOUT', 'letters', .25, lambda u, v, s=s: Vector((GATE+s*.0275, s*u, 2.56+v)), 2.7)
    # Waves cut in steel on the head beam.
    for s in (-1, 1):
        for k in range(40):
            a, b = -1.9+k*.095, -1.9+(k+1)*.095
            f = lambda t: 2.86+.04*sin(t*8.3)
            q = [(GATE+s*.0465, s*t, h) for t, h in ((a, f(a)-.011), (b, f(b)-.011), (b, f(b)+.011), (a, f(a)+.011))]
            quad('steel', *q)


def garden():
    # Raised stone beds of dune plants on both sides of the walk, with boulders and low lamps between.
    for x, y, w, d in ((-15.8, 3.05, 7.4, 1.7), (-15.8, -3.05, 7.4, 1.7), (-9.4, 6.3, 3.2, 1.6), (-9.4, -6.3, 3.2, 1.6)):
        n = round(w/.62)
        for layer in range(2):
            for i in range(n):
                for s in (-1, 1):
                    block('stone' if (i+layer) % 3 else 'stone_b', x-w/2+(i+.5)*w/n, y+s*(d/2-.13), -.3+.30*layer, w/n-.012, .26, .29, .02)
            for s in (-1, 1):
                for j in range(2):
                    block('stone_b' if j else 'stone', x+s*(w/2-.13), y+(j-.5)*(d-.52)/2, -.3+.30*layer, .26, (d-.52)/2-.01, .29, .02)
        block('stone', x, y+d/2-.13, .285, w+.05, .32, .055, .012); block('stone', x, y-d/2+.13, .285, w+.05, .32, .055, .012)
        for s in (-1, 1): block('stone', x+s*(w/2-.13), y, .285, .32, d-.5, .055, .012)
        block('soil', x, y, .20, w-.5, d-.5, .06)
        BOX((x-w/2, y-d/2, -.3), (x+w/2, y+d/2, .34))
        records.append('planter %.2f %.2f %.2f %.2f .27 out mixed' % (x-w/2+.3, -y-d/2+.3, x+w/2-.3, -y+d/2-.3))
    for i, (x, y, r) in enumerate(((-11.3, 4.3, .55), (-10.9, -4.5, .62), (-20.2, 4.9, .7), (-19.8, -5.1, .5), (-7.7, 8.3, .8), (-8.1, -8.0, .66))):
        blob('rock', (x, y, .1), r*1.2, r, r*.8, 40+i, 14, 9, .2)
        BOX((x-r, y-r*.8, 0), (x+r, y+r*.8, r*.6))
    for x in (-18.4, -13.6, -9.0):
        for s in (-1, 1):
            y = s*1.62
            tube('dark', (x, y, -.2), (x, y, .74), .05, seg=12)
            tube('lampglass', (x, y, .74), (x, y, .86), .046, seg=12)
            lathe('dark', (x, y, .86), [(.075, 0), (.08, .02), (.03, .05)], 14)
    LIGHT((-13.6, 0, .95))


def picnic(x, y, turn):
    with at(x, y, 0, turn):
        for i in range(6): block('oak', 0, -.36+i*.145, .72, 1.9, .135, .042, .008)
        for s in (-1, 1):
            for j in range(3): block('oak', 0, s*(.72+(j-1)*.125), .43, 1.9, .115, .04, .008)
            for t in (-1, 1):
                beam('beamwood', (s*.66, t*.68, -.1), (s*.66, t*.20, .72), .05, .10, .01)
            beam('beamwood', (s*.66, -.86, .405), (s*.66, .86, .405), .05, .09, .008)
            beam('beamwood', (s*.66, -.42, .695), (s*.66, .42, .695), .05, .07, .008)
        BOX((-.95, -.9, 0), (.95, .9, .76))


def loose():
    # A life ring on its post, a bin and stands for a few bicycles.
    x, y = -20.6, -3.4
    block('white', x, y, -.2, .10, .10, 1.85, .012)
    block('red', x-.06, y, .95, .03, .82, .82, .02)
    with close():
        n = 28
        for i in range(n):
            a, b = TAU*i/n, TAU*(i+1)/n
            f = lambda t: Vector((x-.13, y+.27*cos(t), 1.36+.27*sin(t)))
            tube('white' if i % 7 > 1 else 'red', f(a), f(b), .058, seg=10, caps=False)
    BOX((x-.2, y-.42, 0), (x+.1, y+.42, 1.8))
    x, y = -20.5, 3.5
    lathe('dark', (x, y, 0), [(.22, 0), (.25, .75), (.265, .76), (.265, .80), (.17, .80), (.16, .6)], 18, cap1=False)
    for i in range(18):
        a = TAU*i/18
        beam('oak', (x+.245*cos(a), y+.245*sin(a), .08), (x+.268*cos(a), y+.268*sin(a), .72), .055, .05, 0)
    BOX((x-.26, y-.26, 0), (x+.26, y+.26, .8))
    for i in range(4):
        y = 5.4+i*.8
        rope('steel', [(-20.95, y, 0), (-20.95, y, .62), (-20.88, y, .76), (-20.76, y, .82), (-20.24, y, .82), (-20.12, y, .76), (-20.05, y, .62), (-20.05, y, 0)], .024, 9)
    BOX((-21.0, 5.3, 0), (-20.0, 7.9, .84))


deck(); railings(); walk()
curved_bench(pi-1.42, pi-.40); curved_bench(pi+.40, pi+1.42)
pergola(); table(); gate_sign(); garden(); loose()
for a in (-.52, .52): viewer(a)
picnic(-13.6, 6.1, 8); picnic(-14.2, -6.2, -6)
with at(0, 0, 0): board(3.7, 5.05, 53.7-90, 'THE BAY', ('A long crescent of sand below the bluff,', 'sheltered by a shelf that falls away to deep water.', 'Swim between the flags. Mind the stairs when wet.'))
board(3.7, -5.05, -53.7-90, 'WIND AND TIDE', ('The marram on the dunes holds the sand in place.', 'Please keep to the boards and the stairs.', 'Lights along this walk dim after midnight.'))


def save(name):
    print(name, write_mesh(str(OUT/(name+'.mesh'))), 'triangles in', len(G), 'parts', flush=True)


save('lookout')
G = fine
save('fittings')
G = {}
# From far off: the round deck, its rail as a band, the pergola and the walk.
for s in range(SIDES):
    a, b = TAU*(s-.5)/SIDES, TAU*(s+.5)/SIDES
    tri('plank', (0, 0, TOP), pol(R, a, TOP), pol(R, b, TOP))
    quad2('beamwood', pol(R, a, -1.5), pol(R, b, -1.5), pol(R, b, TOP), pol(R, a, TOP))
    if s != SIDES//2: beam('oak', pol(R-.12, a, TOP+1.07), pol(R-.12, b, TOP+1.07), .14, .08, 0)
for s in (-1, 1):
    for k in range(4):
        a, b = pi+s*(.36+.29*k), pi+s*(.36+.29*(k+1))
        quad2('slat', pol(3.6, a, TOP+3.1), pol(3.6, b, TOP+3.1), pol(6.6, b, TOP+2.7), pol(6.6, a, TOP+2.7))
block('plank', (START-R)/2, 0, -.2, -R-START, 2.5, .5)
for x, y, w, d in ((-15.8, 3.05, 7.4, 1.7), (-15.8, -3.05, 7.4, 1.7)): block('stone', x, y, -.3, w, d, .62)
block('teal', GATE, 0, 2.3, .1, 4.2, .6)
save('distant')
records.append('nograss %.2f -9 %.2f 9' % (START-1.5, START))
for x, y, z, a, b, c in BOXES: records.append('box %.3f %.3f %.3f %.3f %.3f %.3f' % (x, z, -b, a, c, -y))
for x, y, z, _ in LIGHTS: records.append('light %.3f %.3f %.3f' % (x, z, -y))
(OUT/'lookout.col').write_text('# the sea lookout\'s sidecar (engine/place_package.h), from its `at`; written by tools/lookout/make_sea_lookout.py\n'+'\n'.join(records)+'\n', newline='\n')
print(len(BOXES), 'colliders,', len(LIGHTS), 'lights')

# THE HARBOUR'S THINGS, made again (2026-12-22; the owner: "upgrade the entire harbour, much more realistic and alive, better
# models, more details"). Run by make_harbor.py (exec, after beach_lib.py and site_details.py): every function makes one thing.
# East is x, north y, the quay's top z = 0; the sea stands at z = -4.18, 0.3 m up and down with the tide. What one sees only close by goes in `with fine('<zone>', metres):` - a second mesh
# (detail.mesh, streamed near the harbour, each zone drawn within that many metres). Paint: place.pkg, -73 ... -76 are the
# worn finishes of shaders/forecourt_finish.glsl.
FINE, SHOW = {}, {}
rnd = random.Random(20261222)

class fine:
    """with fine('crane', 60): what is made inside goes to detail.mesh, drawn within 60 m of its zone's box."""
    def __init__(self, name, m): self.n, self.m = name, m
    def __enter__(self):
        global G
        self.g, G = G, FINE; ZONE.append(self.n); SHOW[self.n] = self.m
    def __exit__(self, *a):
        global G
        G = self.g; ZONE.pop()

def lerp(a, b, t): return a + (b - a)*t
def path(g, pts, r, seg=8):
    for a, b in zip(pts, pts[1:]): tube(g, a, b, r, seg=seg, caps=False)
def loop(g, c, R, r, ax='z', n=20, seg=8, a0=0.0, a1=360.0, g2=None):
    """A ring (or a part of it) about c, its axis x, y or z; every fourth piece in g2."""
    c = Vector(c)
    def P(i):
        a = math.radians(a0 + (a1 - a0)*i/n); u, v = R*math.cos(a), R*math.sin(a)
        return c + Vector({'z': (u, v, 0), 'x': (0, u, v), 'y': (u, 0, v)}[ax])
    for i in range(n): tube(g2 if g2 and i % 5 == 0 else g, P(i), P(i + 1), r, seg=seg, caps=False)
def rail(pts, h=1.1, step=1.6, g='yellow', r=.022, mid=True, toe=None):
    """A handrail along a line of floor points."""
    for a, b in zip(pts, pts[1:]):
        a, b = Vector(a), Vector(b); n = max(1, int(round((b - a).length/step))); up = Vector((0, 0, h))
        for i in range(n + 1): p = a.lerp(b, i/n); tube(g, p, p + up, r, seg=6)
        tube(g, a + up, b + up, r*1.15, seg=6, caps=False)
        if mid: tube(g, a + up*.52, b + up*.52, r*.8, seg=6, caps=False)
        if toe: beam(toe, a + Vector((0, 0, .06)), b + Vector((0, 0, .06)), .012, .12)
def ladder(x, y, z0, z1, turn=0, cage=True, g='yellow', w=.42):
    """Rungs against a wall that looks to -y (before the turn)."""
    with at(x, y, 0, turn):
        for s in (-1, 1): tube(g, (s*w/2, -.18, z0), (s*w/2, -.18, z1 + (1.05 if cage else 0)), .022, seg=6)
        n = int((z1 - z0)/.29)
        for i in range(1, n + 1): tube(g, (-w/2, -.18, z0 + i*.29), (w/2, -.18, z0 + i*.29), .013, seg=6, caps=False)
        for k in range(int((z1 - z0)/2.4) + 1):
            z = min(z0 + .5 + 2.4*k, z1 - .2)
            for s in (-1, 1): box(g, (s*w/2 - .02, -.18, z), (s*w/2 + .02, .02, z + .05))
        if cage and z1 - z0 > 3:
            for k in range(int((z1 + .9 - z0 - 2.3)/.95) + 1): loop(g, (0, -.42, z0 + 2.3 + .95*k), .38, .013, 'z', 10, 5, 145, 395)
            for a in (190, 230, 270, 310, 350):
                q = math.radians(a); tube(g, (.38*math.cos(q), -.42 + .38*math.sin(q), z0 + 2.3), (.38*math.cos(q), -.42 + .38*math.sin(q), z1 + .95), .009, seg=5)
def girder(g, p0, p1, w, h, step=2.0, lip=.07):
    """A welded box girder: its web, two flanges that stand proud, stiffeners between them."""
    p0, p1 = Vector(p0), Vector(p1); d = p1 - p0; L = d.length; d.normalize()
    up = Vector((0, 0, 1)) if abs(d.z) < .8 else Vector((0, 1, 0)); side = d.cross(up).normalized(); up = side.cross(d).normalized()
    beam(g, p0, p1, w, h)
    for s in (-1, 1): beam(g, p0 + up*(s*(h/2 - .02)), p1 + up*(s*(h/2 - .02)), w + 2*lip, .045)
    n = max(1, int(L/step))
    for i in range(1, n):
        c = p0.lerp(p1, i/n)
        for s in (-1, 1): beam(g, c + side*(s*(w/2 + lip*.45)) - up*(h/2 - .03), c + side*(s*(w/2 + lip*.45)) + up*(h/2 - .03), lip*.9 if abs(d.x) < .5 else .02, .02 if abs(d.x) < .5 else lip*.9)
def wheel(g, c, R, w, ax='x', rim='steel', seg=26, tread=0):
    """A tyre with its shoulders, a dished rim and a hub, about the axis x (or y)."""
    a = Vector((1, 0, 0)) if ax == 'x' else Vector((0, 1, 0)); c = Vector(c)
    for lo, hi, r0, r1 in ((-.5, -.36, .90, 1), (-.36, .36, 1, 1), (.36, .5, 1, .90)): tube(g, c + a*w*lo, c + a*w*hi, R*r0, R*r1, seg, caps=False)
    for s in (-1, 1):
        tube(g, c + a*(s*w*.5), c + a*(s*w*.505), R*.90, R*.62, seg)
        tube(rim, c + a*(s*w*.42), c + a*(s*w*.52), R*.62, R*.56, seg); tube('iron', c + a*(s*w*.5), c + a*(s*w*.60), R*.22, R*.18, 14)
        for k in range(6):
            q = k*TAU/6; o = Vector((0, math.cos(q), math.sin(q))) if ax == 'x' else Vector((math.cos(q), 0, math.sin(q)))
            tube('iron', c + a*(s*w*.51) + o*R*.36, c + a*(s*w*.56) + o*R*.36, R*.035, seg=6)
    for k in range(tread):
        q = k*TAU/tread; o = Vector((0, math.cos(q), math.sin(q))) if ax == 'x' else Vector((math.cos(q), 0, math.sin(q)))
        for s in (-1, 1): beam(g, c + o*(R*.985) + a*(s*w*.06), c + o*(R*.985) + a*(s*w*.46), .035*R/.4, .045*R/.4)
def corr(g, x0, x1, y, z0, z1, pitch=.25, d=.045, skip=()):
    """Trapezoid sheeting on a wall that looks to -y: ribs standing d proud. skip: (x0, x1, z) openings from the ground to z."""
    n = int(round((x1 - x0)/pitch)); p = (x1 - x0)/n
    for i in range(n):
        x = x0 + i*p; lo = z0
        for a, b, z in skip:
            if x + p > a and x < b: lo = max(lo, z)
        if lo >= z1: continue
        A = [(x + p*.30, y), (x + p*.42, y - d), (x + p*.78, y - d), (x + p*.90, y)]
        for (a, b), (c, e) in zip(A, A[1:]): quad(g, (a, b, lo), (c, e, lo), (c, e, z1), (a, b, z1))
def cone_(x, y, z=0):
    with at(x, y, z, rnd.uniform(0, 90)):
        cbox('plastic', (-.19, -.19, 0), (.19, .19, .035), .02); lathe('orange', (0, 0, 0), [(.145, .03), (.10, .27), (.072, .45), (.035, .70), (.0, .71)], 18, False, False)
        lathe('ivory', (0, 0, 0), [(.107, .27), (.078, .45)], 18, False, False)
def drum(x, y, z=0, g='blue'):
    with at(x, y, z, rnd.uniform(0, 360)):
        lathe(g, (0, 0, 0), [(.27, 0), (.292, .012), (.285, .03), (.285, .28), (.298, .295), (.285, .31), (.285, .58), (.298, .595), (.285, .61), (.285, .86), (.292, .875), (.272, .885), (.268, .865)], 26, True, True)
        tube('steel', (.16, 0, .86), (.16, 0, .89), .035, seg=10); tube('steel', (-.17, .05, .86), (-.17, .05, .88), .02, seg=8)
def pallet_(x, y, z=0, turn=0):
    with at(x, y, z, turn):
        for i in range(7): cbox('timber', (-.60, -.40 + i*.117, .122), (.60, -.302 + i*.117, .144), .004)
        for a in (-.53, 0, .53):
            cbox('timber', (a - .07, -.40, .10), (a + .07, .40, .122), .004)
            for b in (-.35, 0, .35): cbox('timber', (a - .07, b - .05, .02), (a + .07, b + .05, .10), .005)
        for b in (-.35, 0, .35): cbox('timber', (-.60, b - .05, 0), (.60, b + .05, .02), .004)
def goods(x, y, z, turn, kind):
    """A loaded pallet: 0 cartons under film straps, 1 sacks, 2 drums, 3 crates of fish."""
    pallet_(x, y, z, turn)
    with at(x, y, z + .144, turn):
        if kind == 0:
            for k in range(4):
                for i in range(3):
                    for j in range(2): e = rnd.uniform(-.008, .008); cbox('card', (-.59 + i*.395 + e, -.39 + j*.392, k*.28), (-.20 + i*.395 + e, -.005 + j*.392, k*.28 + .275), .012)
            for s in (-.3, .3): box('plastic', (s - .008, -.402, 0), (s + .008, .402, 1.128))
        elif kind == 1:
            for k in range(5):
                for i in range(3):
                    for j in range(2): blob('cloth', (-.39 + i*.39 + (k % 2)*.03, -.2 + j*.4, .06 + k*.125), .215, .215, .085, k*7 + i*3 + j, 14, 7, .06, -1)
        elif kind == 2:
            for a, b in ((-.29, -.05), (.30, -.05)): drum(a, b, 0, rnd.choice(('blue', 'orange', 'green')))
        else:
            for k in range(4):
                for i in range(2): fishbox(-.30 + i*.6, 0, k*.21, rnd.choice(('pblue', 'ivory', 'pblue')), k == 3)
def fishbox(x, y, z, g='pblue', fish=False, w=.56, d=.76, h=.20):
    with at(x, y, z):
        cbox(g, (-w/2, -d/2, 0), (w/2, d/2, .02), .006)
        for s in (-1, 1):
            cbox(g, (s*w/2 - .012, -d/2, 0), (s*w/2 + .012, d/2, h), .005); cbox(g, (-w/2, s*d/2 - .012, 0), (w/2, s*d/2 + .012, h), .005)
            cbox(g, (s*w/2 - .022, -d/2 - .012, h - .025), (s*w/2 + .022, d/2 + .012, h), .006); cbox(g, (-w/2, s*d/2 - .022, h - .025), (w/2, s*d/2 + .022, h), .006)
        if fish:
            blob('ice', (0, 0, .08), w*.46, d*.46, .06, 5, 14, 6, .3, -.2)
            for i in range(7): blob('fish', (rnd.uniform(-.17, .17), rnd.uniform(-.24, .24), .145), .13, .032, .024, i, 10, 6, .04, -1)
def coil(x, y, z, R=.32, r=.022, turns=5, g='rope'):
    pts = [(x + (R - .012*(i % 24)/24 - .05*(i//72))*math.cos(i*TAU/24), y + (R - .05*(i//72))*math.sin(i*TAU/24), z + r + 2*r*.86*(i/24.0)) for i in range(24*turns)]
    path(g, pts, r, 7); path(g, [pts[0], (x + R*1.5, y + .1, z + r), (x + R*2.1, y - .12, z + r), (x + R*2.6, y + .05, z + r)], r, 7)
def buoyring(x, y, z, turn=0, post=True):
    """A lifebuoy on its board; it looks to -y."""
    with at(x, y, z, turn):
        if post:
            tube('ivory', (0, .05, 0), (0, .05, 1.95), .04, seg=10); cbox('red', (-.40, -.0, .85), (.40, .03, 1.85), .02); cbox('ivory', (-.36, -.006, 1.70), (.36, .0, 1.81), .003); BOX((-.4, -.1, 0), (.4, .1, 1.9))
        loop('orange', (0, -.07, 1.28), .27, .062, 'y', 25, 12, g2='ivory'); loop('rope', (0, -.07, 1.28), .345, .008, 'y', 20, 5)
        box('steel', (-.03, -.10, 1.53), (.03, 0, 1.56))
def bollard(x, y, turn=0):
    """A cast mooring bollard: a skirt with its bolts, a waist, a mushroom that leans to the land."""
    with at(x, y, 0, turn):
        cbox('concrete', (-.52, -.52, 0), (.52, .52, .05), .03)
        lathe('black', (0, 0, 0), [(.40, .05), (.40, .10), (.30, .14), (.225, .24), (.205, .42), (.235, .53), (.345, .58), (.375, .64), (.35, .71), (.22, .755), (0.0, .77)], 28, False, False)
        blob('black', (-.18, 0, .63), .30, .20, .085, 1, 18, 8, .01, -1)
        for k in range(8): q = (k + .5)*TAU/8; tube('steel', (.345*math.cos(q), .345*math.sin(q), .10), (.345*math.cos(q), .345*math.sin(q), .135), .03, seg=6)
        lathe('yellow', (0, 0, 0), [(.209, .33), (.207, .41)], 28, False, False)
        BOX((-.4, -.4, 0), (.4, .4, .76))
def cleat(x, y, z, turn=0):
    with at(x, y, z, turn):
        cbox('steel', (-.13, -.05, 0), (.13, .05, .015), .006)
        for s in (-1, 1): tube('steel', (s*.055, 0, .012), (s*.05, 0, .075), .022, .018, 10)
        path('steel', [(-.20, 0, .098), (-.12, 0, .086), (.12, 0, .086), (.20, 0, .098)], .019, 10)
def flood(x, y, z, turn, tip=35):
    """A flood light on a bracket: it looks to -y and down."""
    with at(x, y, z, turn):
        a = math.radians(tip); d = Vector((0, -math.cos(a), -math.sin(a))); beam('grey', Vector((0, 0, 0)) - d*.02, Vector((0, 0, 0)) + d*.13, .46, .34); beam('light', Vector((0, 0, 0)) + d*.131, Vector((0, 0, 0)) + d*.139, .40, .28)
        for s in (-1, 1): beam('steel', (s*.25, 0, 0), (s*.25, .06, .28), .012, .05)

# ------------------------------------------------------------------ the quay
def quay_edge():
    # the coping: a steel nosing along the edge, joints, weep pipes, the weed band, ladders down to the water
    for y0 in range(-80, 100, 6):
        box('edge', (39.86, y0 + .01, -.10), (40.05, min(y0 + 5.99, 100), .012))
        box('concrete', (40.0, y0 + .02, -.62), (40.09, min(y0 + 5.98, 100), -.10))
    box('weed', (40.0, -80, -4.9), (40.035, 100, -3.45))
    for y in range(-77, 98, 6):
        if min(abs(y - q) for q in (-60, -39, -18)) < 2.2: continue
        tube('iron', (40.0, y, -1.5), (40.17, y, -1.52), .07, .07, 12); box('weed', (40.0, y - .05, -4.2), (40.02, y + .06, -1.58))
    for y in (-70.5, -29.5, -8.5, 6.5, 26.5, 71.5, 91.5):
        ladder(40.02, y, -5.2, -.05, 90, False, 'yellow', .46)
        for s in (-1, 1): path('yellow', [(40.2, y + s*.23, -.05), (40.16, y + s*.23, .50), (39.86, y + s*.23, .62), (39.55, y + s*.23, .50), (39.5, y + s*.23, 0)], .024, 8)
    # the berth's fenders: a rubber drum hung on chains before every bollard's bay
    for y in range(3, 95, 5):
        tube('rubber', (40.47, y - .85, -1.55), (40.47, y + .85, -1.55), .43, seg=26); tube('iron', (40.47, y - .862, -1.55), (40.47, y + .862, -1.55), .17, seg=16)
        for s in (-1, 1):
            tube('iron', (40.47, y + s*.92, -1.55), (40.47, y + s*.86, -1.55), .08, seg=12)
            P = [Vector((40.47, y + s*.90, -1.52)).lerp(Vector((40.06, y + s*1.05, -.34)), i/9) for i in range(10)]
            for i, (a, b) in enumerate(zip(P, P[1:])): beam('iron', a, b, .062 if i % 2 else .02, .02 if i % 2 else .062)
    for i, y in enumerate(range(1, 95, 5)): bollard(39.2, y + .0, 0)
    for y in (-13, -24, -33, -45, -54, -66, -75): bollard(39.2, y, 0)
    # tyres hung along the small craft's side
    for y in (-11, -26, -31, -46, -52, -67, -73):
        loop('rubber', (40.2, y, -1.35), .34, .13, 'x', 20, 12); path('rope', [(40.2, y, -1.0), (40.1, y, -.3), (39.9, y, .02), (39.3, y + .1, .04)], .014, 6)
    with fine('quayside', 55):
        for y in range(6, 95, 10): coil(38.35, y + rnd.uniform(-.6, .6), 0, .36, .026, 4, rnd.choice(('rope', 'ropeb', 'rope')))
        for y in (-14.5, 13.5, 33.5, 60, 88): buoyring(38.6, y, 0, 90)
        for y in range(-72, 96, 24): cover_plate(33.0, y + 9)
def cover_plate(x, y):
    """A chequered steel cover let into the paving: two lids with their lifting eyes."""
    for s in (0, 1):
        cbox('steel', (x + s*.71, y, .002), (x + s*.71 + .70, y + .9, .012), .004)
        for i in range(6):
            for j in range(8): a, b = x + s*.71 + .07 + i*.105, y + .07 + j*.105; box('steel', (a, b, .012), (a + (.05 if (i + j) % 2 else .012), b + (.012 if (i + j) % 2 else .05), .0155))
        for b in (.06, .84): tube('iron', (x + s*.71 + .35, y + b, .010), (x + s*.71 + .35, y + b, .016), .03, seg=10)
def lamp_mast(x, y):
    """A harbour mast: a tapering pole on a plinth, two arms with flat lanterns, a hatch, a number."""
    cbox('concrete', (x - .36, y - .36, 0), (x + .36, y + .36, .42), .04)
    lathe('grey', (x, y, 0), [(.23, .42), (.23, .46), (.135, .47), (.125, 1.6), (.068, 8.6), (0, 8.63)], 18, False, False)
    for k in range(4): q = (k + .5)*TAU/4; tube('steel', (x + .19*math.cos(q), y + .19*math.sin(q), .46), (x + .19*math.cos(q), y + .19*math.sin(q), .53), .022, seg=6)
    cbox('grey', (x - .055, y - .145, .75), (x + .055, y - .11, 1.25), .01)
    for s in (-1, 1):
        path('grey', [(x, y, 8.35), (x + s*.5, y, 8.62), (x + s*1.25, y, 8.68)], .035, 8)
        cbox('grey', (x + s*1.55 - .42, y - .17, 8.63), (x + s*1.55 + .42, y + .17, 8.73), .03); box('light', (x + s*1.55 - .36, y - .13, 8.612), (x + s*1.55 + .36, y + .13, 8.632))
        LIGHT((x + s*1.55, y, 8.4))
    BOX((x - .3, y - .3, 0), (x + .3, y + .3, 6))

# ------------------------------------------------------------------ the crane
def crane():
    LEG = (35.0, 55.0)                          # (wider than the box is long: 37 .. 49, it goes between them)
    for x in (20, 34):
        for s in (-.42, .42): box('concrete', (x + s - .10, 6, .004), (x + s + .10, 90, .014))
        box('iron', (x - .30, 6, .002), (x + .30, 90, .008)); box('steel', (x - .035, 6, .008), (x + .035, 90, .10)); box('steel', (x - .085, 6, .008), (x + .085, 90, .03))
        for y in (6.2, 89.8):
            cbox('yellow', (x - .45, y - .35, 0), (x + .45, y + .35, 1.15), .03); cbox('rubber', (x - .2, y - .6 if y > 50 else y + .35, .75), (x + .2, y - .35 if y > 50 else y + .6, 1.05), .03); BOX((x - .45, y - .5, 0), (x + .45, y + .5, 1.15))
        for y in LEG:
            # a corner's bogies: two trucks of four wheels, a balance beam, the motors, the rail clamp and storm pin
            for t in (-1.55, 1.55):
                cbox('yellow', (x - .40, y + t - 1.32, .42), (x + .40, y + t + 1.32, .98), .05)
                for w in (-.95, -.32, .32, .95):
                    tube('steel', (x - .13, y + t + w, .40), (x + .13, y + t + w, .40), .285, seg=24); tube('steel', (x - .17, y + t + w, .40), (x - .13, y + t + w, .40), .33, seg=24)
                    for s in (-1, 1): tube('iron', (x + s*.40, y + t + w, .55), (x + s*.47, y + t + w, .55), .12, seg=14)
                tube('blue', (x + .42, y + t - .3, .78), (x + .98, y + t - .3, .78), .17, seg=18); tube('iron', (x + .98, y + t - .3, .78), (x + 1.06, y + t - .3, .78), .185, seg=18); cbox('grey', (x + .40, y + t - .52, .52), (x + .62, y + t - .08, 1.04), .03)
            cbox('yellow', (x - .52, y - 2.1, .98), (x + .52, y + 2.1, 1.62), .10)
            tube('iron', (x - .60, y, 1.30), (x + .60, y, 1.30), .20, seg=20)
            for s in (-1, 1):
                box('black', (x - .53, y + s*2.10 - .02, 1.02), (x + .53, y + s*2.10 + .02, 1.58))
                for k in range(3): quad2('ivory', (x - .53 + k*.36, y + s*2.125, 1.02), (x - .35 + k*.36, y + s*2.125, 1.02), (x - .17 + k*.36, y + s*2.125, 1.58), (x - .35 + k*.36, y + s*2.125, 1.58))
            girder('yellow', (x, y, 1.55), (x, y, 19.0), 1.05, 1.15, 2.9, .06)
            BOX((x - .62, y - 2.95, 0), (x + .62, y + 2.95, 1.6)); BOX((x - .55, y - .6, 0), (x + .55, y + .6, 6))
            for z in (6.4, 12.6): box('yellow', (x - .66, y - .70, z), (x + .66, y + .70, z + .05))
        girder('yellow', (x, LEG[0], 6.0), (x, LEG[1], 6.0), .80, 1.05, 2.0)
        girder('yellow', (x, LEG[0] - .6, 19.35), (x, LEG[1] + .6, 19.35), 1.0, 1.25, 2.0)
        for a, b in ((LEG[0], 39.2), (LEG[1], 50.8)): beam('yellow', (x, a, 14.6), (x, b, 18.8), .5, .5)
    for y in LEG:
        girder('yellow', (20, y, 13.4), (34, y, 13.4), .7, .9, 2.0)
        beam('yellow', (20.4, y, 7.0), (33.4, y, 13.0), .38, .38); beam('yellow', (20.4, y, 18.6), (33.4, y, 13.9), .34, .34)
        for x, z in ((20.6, 7.1), (33.4, 13.2)): cbox('yellow', (x - .7, y - .06, z - .6), (x + .7, y + .06, z + .6), .02)
    # the boom: twin girders with the trolley's rail, a tie between them, a walkway with its rails down the outside
    for y, s in ((42, -1), (48, 1)):
        girder('yellow', (10, y, 19.85), (66, y, 19.85), .95, 1.55, 2.0, .08)
        box('steel', (10, y - .04, 20.63), (66, y + .04, 20.72))
        o = y + s*1.06
        for x in range(10, 66, 2):
            beam('yellow', (x + .2, y + s*.45, 19.70), (x + .2, y + s*1.52, 20.05), .06, .10)
            for k in range(5): box('grey', (x + .02, y + s*(.62 + k*.19) - .015, 20.08), (x + 1.98, y + s*(.62 + k*.19) + .015, 20.11))
            box('grey', (x + .98, min(y + s*.55, y + s*1.5), 20.06), (x + 1.02, max(y + s*.55, y + s*1.5), 20.10))
        rail([(10.1, y + s*1.52, 20.1), (65.9, y + s*1.52, 20.1)], step=2.0, toe='yellow')
        # the A frame over the water-side legs and its ties
        girder('yellow', (34, y, 20.6), (33, y - s*1.2, 33.4), .62, .70, 3.0); beam('yellow', (20, y, 20.4), (32.7, y - s*1.2, 33.0), .36, .36)
        for x in (48, 63.5):
            tube('steel', (33.2, y - s*1.0, 33.2), (x, y, 20.9), .075, seg=10); cbox('yellow', (x - .35, y - .10, 20.6), (x + .35, y + .10, 21.4), .04); tube('iron', (x, y - .2, 21.1), (x, y + .2, 21.1), .10, seg=12)
        tube('steel', (33.0, y - s*1.0, 33.2), (11.5, y, 20.9), .075, seg=10)
    girder('yellow', (33, 42.4, 33.4), (33, 47.6, 33.4), .8, .8, 2.0); rail([(32.5, 42.6, 33.8), (32.5, 47.4, 33.8)], step=1.6); rail([(33.5, 42.6, 33.8), (33.5, 47.4, 33.8)], step=1.6)
    for y in (43.2, 46.8): tube('signalred', (33, y, 33.8), (33, y, 34.15), .13, seg=16)
    for x in (10.3, 65.7): girder('yellow', (x, 42, 19.85), (x, 48, 19.85), .8, 1.3, 2.0)
    for y in (42, 48): cbox('rubber', (64.6, y - .22, 20.75), (65.2, y + .22, 21.2), .04)
    # the machine house on the land end: sheeting, louvres, a door, the hoist's drums' ropes going out
    cbox('ivory', (11.0, 42.2, 21.15), (18.2, 47.8, 24.3), .05); cbox('blue', (10.8, 42.0, 24.3), (18.4, 48.0, 24.5), .05); box('grey', (10.7, 41.9, 21.0), (18.5, 48.1, 21.16))
    with at(14.6, 42.2): corr('ivory', -3.6, 3.6, 0, 21.2, 24.3, .3, .05, ((-3.0, -2.0, 23.4), (.8, 2.8, 22.9)))
    with at(14.6, 47.8, 0, 180): corr('ivory', -3.6, 3.6, 0, 21.2, 24.3, .3, .05)
    cbox('blue', (11.7, 42.15, 21.2), (12.6, 42.22, 23.25), .02); cbox('steel', (12.4, 42.1, 22.2), (12.5, 42.16, 22.3), .01)
    for k in range(9): beam('grey', (15.5, 42.14, 21.5 + k*.15), (17.3, 42.14, 21.5 + k*.15), .10, .025)
    tube('grey', (14.6, 45, 24.5), (14.6, 45, 24.95), .45, .5, 20); tube('iron', (14.6, 45, 24.95), (14.6, 45, 25.0), .55, seg=20)
    with at(14.6, 41.97): letters('SHORESIDE', 0, .0, 23.7, .62)
    for y in (44.2, 45.0, 45.8): tube('iron', (18.2, y, 22.0), (62.5, y, 21.3), .022, seg=5, caps=False)
    tube('iron', (62.6, 43.6, 21.3), (62.6, 46.4, 21.3), .36, seg=22)
    # the stairs up the land-side legs, the electric house, the cable reel, the number, the floods, the horn
    ladder(20.0, 34.42, 1.7, 6.4, 0); ladder(20.0, 34.42, 6.5, 13.4, 0); ladder(20.0, 34.42, 13.5, 19.9, 0)
    for z in (6.5, 13.8):
        box('grey', (19.2, 33.2, z), (20.8, 34.4, z + .05)); rail([(19.2, 34.4, z), (19.2, 33.2, z), (20.8, 33.2, z), (20.8, 34.4, z)], step=.8)
    cbox('grey', (19.2, 55.6, 1.9), (20.8, 57.4, 4.2), .04); cbox('yellow', (19.35, 57.38, 2.1), (20.0, 57.44, 4.0), .015); cbox('yellow', (20.05, 57.38, 2.1), (20.7, 57.44, 4.0), .015); beam('yellow', (20, 55.5, 1.75), (20, 57.4, 1.75), .3, .3)
    for s in (-1, 1): tube('yellow', (35.0, 55 + 0, 3.2), (35.0 + .02, 55, 3.2), .10, seg=10); loop('yellow', (34.95 + s*.17, 55, 3.2), 1.15, .035, 'x', 28, 7)
    tube('black', (34.80, 55, 3.2), (35.10, 55, 3.2), .92, seg=30); tube('yellow', (34.75, 55, 3.2), (35.15, 55, 3.2), .30, seg=18)
    with at(27, 34.62): cbox('ivory', (-2.6, -.03, 12.98), (2.6, .0, 13.82), .01); letters_in('blue', 'BERTH 02   32 t', 0, -.045, 13.4, .58)
    for x in (22, 32):
        for y, t in ((34.6, 0), (55.4, 180)): flood(x, y, 12.8, t, 55); LIGHT((x, y, 12))
    for x in (40, 52, 62): flood(x, 40.6, 19.4, 0, 60); flood(x, 49.4, 19.4, 180, 60)
    with zone('trolley'):
        # the trolley: a frame on four wheels, two rope drums, sheaves, the operator's cab hung at its north side
        for x in (45.15, 48.75): beam('grey', (x, 41.4, 21.1), (x, 48.6, 21.1), .28, .42)
        for y in (42, 48):
            beam('grey', (45.0, y, 21.1), (48.9, y, 21.1), .3, .42)
            for x in (45.6, 48.3): tube('steel', (x, y - .12, 20.98), (x, y + .12, 20.98), .27, seg=22); tube('yellow', (x, y - .2, 20.98), (x, y - .12, 20.98), .12, seg=12)
        for x in (46.0, 47.9):
            tube('grey', (x, 43.2, 21.35), (x, 46.8, 21.35), .32, seg=24)
            for k in range(22): loop('iron', (x, 43.4 + k*.15, 21.35), .325, .016, 'y', 16, 4)
            for y in (43.15, 46.85): tube('yellow', (x, y - .04, 21.35), (x, y + .04, 21.35), .42, seg=24)
            for y in (38, 48): tube('steel', (x - .05, y, 18.35), (x + .05, y, 18.35), .33, seg=22); cbox('yellow', (x - .12, y - .14, 18.2), (x + .12, y + .14, 18.95), .02)
        cbox('blue', (46.4, 44.6, 21.3), (47.5, 45.4, 21.95), .06); box('grey', (45.0, 42.4, 20.86), (48.9, 47.6, 20.9))
        for x in (45.3, 48.6): beam('grey', (x, 37.6, 18.85), (x, 48.6, 18.85), .22, .30); beam('grey', (x, 41.0, 18.9), (x, 41.0, 21.0), .16, .16)
        for x in (45.3, 48.6): beam('grey', (x, 48.95, 18.7), (x, 48.95, 21.0), .14, .14)
        for y in (38, 48): beam('grey', (45.2, y, 18.78), (48.7, y, 18.78), .18, .24)
        # the cab: a steel tub, glass all round and in the floor, the seat, two consoles, a lamp
        X0, X1, Y0, Y1, Z0, Z1 = 45.7, 48.2, 49.7, 51.7, 15.7, 17.95
        for x in (X0 + .12, X1 - .12): beam('yellow', (x, 50.6, Z1), (x, 49.1, 18.75), .12, .16)
        cbox('yellow', (X0, Y0, Z1), (X1, Y1, Z1 + .14), .04); cbox('yellow', (X0, Y0, Z0), (X0 + 1.35, Y1, Z0 + .10), .02); box('glass', (X0 + 1.35, Y0 + .1, Z0 + .03), (X1 - .06, Y1 - .1, Z0 + .05))
        for x in (X0 + .04, X0 + 1.30, X1 - .04):
            for y in (Y0 + .04, Y1 - .04): cbox('yellow', (x - .04, y - .04, Z0), (x + .04, y + .04, Z1), .01)
        for y in (Y0, Y1 - .03):
            cbox('yellow', (X0, y, Z0), (X1, y + .03, Z0 + .55), .008); box('glass', (X0 + .08, y + .005, Z0 + .55), (X0 + 1.26, y + .02, Z1)); box('glass', (X0 + 1.34, y + .005, Z0 + .55), (X1 - .08, y + .02, Z1))
        cbox('yellow', (X0, Y0, Z0), (X0 + .03, Y1, Z0 + 1.0), .008); box('glass', (X0 + .005, Y0 + .08, Z0 + 1.0), (X0 + .02, Y1 - .08, Z1)); box('glass', (X1 - .03, Y0 + .08, Z0 + .10), (X1 - .015, Y1 - .08, Z1))
        cbox('grey', (X0 + .55, 50.45, Z0 + .10), (X0 + .95, 50.95, Z0 + .34), .03); cbox('plastic', (X0 + .48, 50.42, Z0 + .34), (X0 + 1.0, 50.98, Z0 + .46), .04); cbox('plastic', (X0 + .36, 50.44, Z0 + .44), (X0 + .48, 50.96, Z0 + 1.12), .04)
        for y in (50.18, 51.22):
            cbox('grey', (X0 + .55, y - .11, Z0 + .10), (X0 + 1.15, y + .11, Z0 + .72), .03); tube('plastic', (X0 + .95, y, Z0 + .72), (X0 + .97, y, Z0 + .92), .018, seg=8); ball('black', (X0 + .97, y, Z0 + .94), .032, 10, 6)
            for k in range(3): tube(('signalred', 'signalgreen', 'yellow')[k], (X0 + .66 + k*.07, y, Z0 + .72), (X0 + .66 + k*.07, y, Z0 + .735), .014, seg=8)
        box('light', (X0 + .5, 50.4, Z1 - .02), (X0 + 1.1, 51.0, Z1 - .005))
    with zone('hoist'):
        for x in (46, 47.9):
            for y in (38, 48):
                for d in (-.09, .09): tube('iron', (x, y + d, 18), (x, y + d, 10.48), .024, seg=8)
    with zone('freight'):
        container(46.95, 43, 7.38, 'red', moving=True)
        # the spreader: a centre box, telescoping arms, twist locks and flippers at the corners, the head block and its sheaves
        cbox('yellow', (46.35, 39.4, 10.06), (47.55, 46.6, 10.42), .04)
        for x in (46.55, 47.35):
            for a, b in ((37.0, 39.6), (46.4, 49.0)): cbox('grey', (x - .13, a, 10.10), (x + .13, b, 10.36), .02)
        for y, s in ((37.05, -1), (48.95, 1)):
            cbox('yellow', (45.76, y - .16, 10.0), (48.14, y + .16, 10.34), .03)
            for x, t in ((45.86, -1), (48.04, 1)):
                tube('steel', (x, y, 9.93), (x, y, 10.0), .06, seg=10); cbox('iron', (x - .10, y - .12, 10.3), (x + .10, y + .12, 10.52), .02)
                quad2('orange', (x + t*.10, y - .13, 10.1), (x + t*.10, y + .13, 10.1), (x + t*.26, y + .10, 9.62), (x + t*.26, y - .10, 9.62))
            for k in range(6): box('black', (45.80 + k*.4, y + s*.165, 10.02), (46.0 + k*.4, y + s*.17, 10.32))
        for x in (46, 47.9):
            for y in (38, 48): tube('steel', (x - .06, y, 10.55), (x + .06, y, 10.55), .22, seg=20); cbox('yellow', (x - .11, y - .10, 10.3), (x + .11, y + .10, 10.62), .02); beam('grey', (x, y, 10.3), (46.95, y, 10.3), .16, .16)
        cbox('blue', (46.55, 42.4, 10.42), (47.35, 43.6, 10.86), .04); coil(46.95, 44.6, 10.42, .42, .03, 4, 'black')
    # the landing: the boxes it stacks on, the painted square, cones, the lashing gear's cage
    for j in range(3): container(27, 43, j*2.59, ('red', 'green', 'blue')[j])
    for a, b, c, d in ((25.4, 36.6, 25.52, 49.4), (28.48, 36.6, 28.6, 49.4), (25.4, 36.6, 28.6, 36.72), (25.4, 49.28, 28.6, 49.4)): box('yellow', (a, b, .008), (c, d, .014))
    with fine('crane', 60):
        for p in ((25.0, 36.2), (29.0, 36.2), (25.0, 49.8), (29.0, 49.8)): cone_(*p)
        with at(28.6, 53.6, 0, 8):
            for x in (-.6, .6):
                for y in (-.45, .45): tube('blue', (x, y, 0), (x, y, .95), .025, seg=8)
            for z in (.12, .5, .93):
                for s in (-1, 1): tube('blue', (-.6, s*.45, z), (.6, s*.45, z), .018, seg=6); tube('blue', (s*.6, -.45, z), (s*.6, .45, z), .018, seg=6)
            box('steel', (-.6, -.45, .1), (.6, .45, .12))
            for i in range(26): a = Vector((rnd.uniform(-.5, .5), rnd.uniform(-.35, .35), .15 + i*.017)); b = a + Vector((rnd.uniform(-.25, .25), rnd.uniform(-.2, .2), .03)); tube('rust' if i % 3 else 'steel', a, b, .026, seg=6)
        BOX((27.9, 53.0, 0), (29.3, 54.2, .95))

def letters_in(g, body, x, y, z, size):
    """letters() in another paint."""
    global tri
    old = tri
    def tri(m, *a, **k): old(g if m == 'ivory' else m, *a, **k)
    globals()['tri'] = tri
    try: letters(body, x, y, z, size)
    finally: globals()['tri'] = old

# ------------------------------------------------------------------ the forklift (lane i): `lift` its body and mast, `pallet` the forks and the load
def forklift(i, paint_):
    with zone('lift' + str(i)):
        # the counterweight (round at the back), the frame, the step, the bonnet under the seat
        for k, (z0, z1, e) in enumerate(((.20, .46, .04), (.46, .82, 0), (.82, 1.02, .05))):
            P = [(-.52 + e, -.78), (-.52 + e, -1.10), (-.40, -1.33 + e), (-.18, -1.42 + e), (.18, -1.42 + e), (.40, -1.33 + e), (.52 - e, -1.10), (.52 - e, -.78)]
            for a, b in zip(P, P[1:]): quad(paint_, (*a, z0), (*b, z0), (*b, z1), (*a, z1))
            for a, b in zip(P[1:], P[2:]): tri(paint_, (*P[0], z1), (*a, z1), (*b, z1)); tri(paint_, (*P[0], z0), (*b, z0), (*a, z0))
        box('grey', (-.16, -1.44, .30), (.16, -1.40, .42)); tube('steel', (0, -1.46, .30), (0, -1.46, .44), .02, seg=8)
        cbox(paint_, (-.55, -.80, .24), (.55, .95, .44), .03); cbox(paint_, (-.40, -.82, .44), (.40, .02, .84), .06); box('plastic', (-.54, .02, .44), (.54, .72, .455)); cbox('grey', (-.60, .10, .20), (-.52, .50, .26), .01); cbox('grey', (.52, .10, .20), (.60, .50, .26), .01)
        # the seat, its belt; the dash, the wheel, three levers
        cbox('plastic', (-.25, -.58, .84), (.25, -.08, .95), .045); cbox('plastic', (-.24, -.68, .92), (.24, -.55, 1.42), .05)
        for s in (-1, 1): cbox('plastic', (s*.28 - .035, -.52, 1.06), (s*.28 + .035, -.18, 1.12), .02); box('orange', (s*.255 - .004, -.50, .94), (s*.255 + .004, -.40, .97))
        cbox(paint_, (-.46, .70, .44), (.46, .92, 1.05), .04); cbox('plastic', (-.40, .62, .98), (.40, .84, 1.10), .03); tube('plastic', (0, .66, 1.02), (0, .38, 1.17), .024, seg=10)
        c, n = Vector((0, .37, 1.175)), Vector((0, -.88, .47)); u, v = Vector((1, 0, 0)), Vector((0, .47, .88))
        W_ = [c + u*(.165*math.cos(q*TAU/22)) + v*(.165*math.sin(q*TAU/22)) for q in range(23)]; path('plastic', W_, .014, 7)
        for q in (3, 11, 18): tube('plastic', c, W_[q], .010, seg=6)
        for k in range(3): tube('steel', (.20 + k*.06, .68, 1.09), (.20 + k*.06, .60, 1.24), .007, seg=6); ball('black', (.20 + k*.06, .597, 1.25), .018, 8, 5)
        box('window', (-.12, .625, 1.03), (.10, .619, 1.09))
        # the overhead guard, lamps, the beacon, a mirror, a fire bottle
        for s in (-1, 1):
            path('black', [(s*.47, .82, 1.0), (s*.46, .70, 2.10), (s*.46, .60, 2.16), (s*.46, -.72, 2.16), (s*.46, -.84, 2.08), (s*.44, -.92, 1.0)], .030, 8)
            tube('grey', (s*.50, .86, 1.72), (s*.50, .95, 1.72), .075, .085, 16); tube('light', (s*.50, .95, 1.72), (s*.50, .955, 1.72), .075, seg=16)
            tube('signalred', (s*.42, -.955, 1.55), (s*.42, -.97, 1.55), .035, seg=12); cbox('black', (s*.42 - .05, -.955, 1.48), (s*.42 + .05, -.92, 1.68), .01)
        for k in range(9): beam('black', (-.46, -.66 + k*.155, 2.16), (.46, -.66 + k*.155, 2.16), .045, .02)
        tube('black', (0, -.80, 2.16), (0, -.80, 2.20), .07, seg=14); lathe('beacon', (0, -.80, 2.2), [(.055, 0), (.055, .08), (.03, .115), (0, .12)], 14, False, False)
        tube('red', (-.50, -.55, 1.1), (-.50, -.55, 1.46), .055, seg=14)
        # the wheels: big ones before, the steered pair behind
        for s in (-1, 1):
            wheel('rubber', (s*.54, .66, .33), .33, .22, 'x', 'ivory', 26, 18); wheel('rubber', (s*.45, -.86, .26), .26, .17, 'x', 'ivory', 24, 14)
            for a0 in range(20, 160, 20): q, r = math.radians(a0), math.radians(a0 + 20); quad2(paint_, (s*.42, .66 + .40*math.cos(q), .33 + .40*math.sin(q)), (s*.66, .66 + .40*math.cos(q), .33 + .40*math.sin(q)), (s*.66, .66 + .40*math.cos(r), .33 + .40*math.sin(r)), (s*.42, .66 + .40*math.cos(r), .33 + .40*math.sin(r)))
        # the mast: outer and inner channels, cross ties, the lift ram, two chains over their wheels, hoses
        for s in (-1, 1):
            for x, y, z1 in ((.43, 1.00, 2.16), (.35, 1.03, 2.24)):
                box('black', (s*x - .012, y - .055, .10), (s*x + .012, y + .055, z1)); box('black', (s*x - (.05 if s > 0 else 0), y - .055, .10), (s*x + (0 if s > 0 else .05), y - .04, z1)); box('black', (s*x - (.05 if s > 0 else 0), y + .04, .10), (s*x + (0 if s > 0 else .05), y + .055, z1))
            tube('steel', (s*.25, .98, .15), (s*.25, .98, 2.05), .022, seg=10); tube('black', (s*.25, .98, .12), (s*.25, .98, 1.15), .036, seg=12)
            tube('steel', (s*.14 - .015, 1.06, 2.12), (s*.14 + .015, 1.06, 2.12), .06, seg=14); box('iron', (s*.14 - .012, 1.115, .62), (s*.14 + .012, 1.122, 2.12)); path('plastic', [(s*.07, 1.06, 2.18), (s*.07, 1.10, 1.4), (s*.07, 1.10, .8)], .010, 6)
            tube('steel', (s*.40, .55, .36), (s*.42, .97, .78), .026, seg=10)
        for z in (.14, 1.18, 2.10): cbox('black', (-.44, .93, z), (.44, .96, z + .09), .01)
        cbox('black', (-.36, 1.02, 2.18), (.36, 1.08, 2.25), .01)
    with zone('pallet' + str(i)):
        for z in (.12, .50): cbox('black', (-.48, 1.10, z), (.48, 1.15, z + .09), .01)
        for x in (-.46, -.23, 0, .23, .46): box('black', (x - .015, 1.09, .5), (x + .015, 1.12, 1.18))
        cbox('black', (-.48, 1.09, 1.16), (.48, 1.12, 1.20), .008)
        for s in (-1, 1):
            cbox('grey', (s*.30 - .055, 1.15, .06), (s*.30 + .055, 1.19, .60), .008)
            quad('grey', (s*.30 - .055, 1.15, .10), (s*.30 + .055, 1.15, .10), (s*.30 + .055, 2.25, .085), (s*.30 - .055, 2.25, .085)); cbox('grey', (s*.30 - .055, 1.15, .055), (s*.30 + .055, 2.25, .085), .006)
        goods(0, 1.83, .02, 90, i)

# ------------------------------------------------------------------ the coaster MAREA
def half_beam(y, z, B=7.7, y0=-36.0, y1=42.0, mid=26.0, low=-1.9, top=2.2):
    """Half the hull's width at y and height z: a full square stern, a bow that flares from a sharp foot."""
    t = max(0.0, min(1.0, (z - low)/(top - low)))
    stem = y1 - 4.2*(1 - t)**1.4
    if y >= stem: return 0.0
    w = B*(.955 + .045*t)
    if y < y0 + 5: w *= .90 + .10*math.sin(min(1.0, (y - y0)/5)*math.pi/2)
    if y > mid: u = (y - mid)/(stem - mid); w *= max(0.0, 1 - u**(1.7 + 1.1*t))**(1.0 - .22*t)
    return w
def hull_band(g, z0, z1, n=3, lo=-36.0, hi=42.0, dx=0.0, stern=True, fn=half_beam, seg=70):
    ys = [lo + (hi - lo)*(1 - (1 - i/seg)**1.35) for i in range(seg + 1)]
    for s in (-1, 1):
        for k in range(n):
            a, b = lerp(z0, z1, k/n), lerp(z0, z1, (k + 1)/n)
            def nn(y, z):
                e = .2; dy = (fn(min(y + e, hi), z) - fn(max(y - e, lo), z))/(min(y + e, hi) - max(y - e, lo)); dz = (fn(y, z + .1) - fn(y, z - .1))/.2
                return Vector((s, -s*0 - dy, -dz)).normalized() if True else None
            for y, w in zip(ys, ys[1:]):
                P = [(s*(fn(y, a) + dx), y, a), (s*(fn(w, a) + dx), w, a), (s*(fn(w, b) + dx), w, b), (s*(fn(y, b) + dx), y, b)]; N = [nn(y, a), nn(w, a), nn(w, b), nn(y, b)]
                if s < 0: P.reverse(); N.reverse()
                tri(g, P[0], P[1], P[2], N[:3]); tri(g, P[0], P[2], P[3], (N[0], N[2], N[3]))
    if stern: a, b = fn(lo, z0), fn(lo, z1); quad(g, (-a, lo, z0), (a, lo, z0), (b, lo, z1), (-b, lo, z1))
def window_(fr_g, x0, x1, z0, z1, y, g='window'):
    """A framed window in a wall that looks to -y."""
    box(g, (x0, y - .012, z0), (x1, y + .02, z1))
    for a, b, c, d in ((x0 - .05, x1 + .05, z0 - .05, z0), (x0 - .05, x1 + .05, z1, z1 + .05), (x0 - .05, x0, z0, z1), (x1, x1 + .05, z0, z1)): box(fr_g, (a, y - .035, c), (b, y + .01, d))
def ship_door(x, z, y, g='blue'):
    cbox(g, (x - .38, y - .06, z + .22), (x + .38, y, z + 2.0), .05); tube('window', (x, y - .065, z + 1.55), (x, y - .055, z + 1.55), .14, seg=16); loop('steel', (x, y - .065, z + 1.55), .15, .018, 'y', 16, 6)
    for a, b in ((-.28, .5), (.28, .5), (-.28, 1.7), (.28, 1.7)): beam('steel', (x + a - .05, y - .08, z + b), (x + a + .05, y - .08, z + b + .05), .02, .02)
    tube('iron', (x - .2, y - .16, z + 2.12), (x + .2, y - .16, z + 2.12), .06, seg=10); box('bulb', (x - .17, y - .2, z + 2.03), (x + .17, y - .12, z + 2.06))
def coaster():
    ys = shell_plating()
    bul = lambda y, z: half_beam(y, 2.2) + (z - 2.2)*.16
    hull_band('hull', 2.2, 3.35, 1, 28.5, 42.0, 0, False, bul, 26)
    for s in (-1, 1):
        for y, w in zip(ys, ys[1:]):
            if y < 28.5: continue
            quad2('ivory', (s*(bul(y, 2.2) - .05), y, 2.2), (s*(bul(w, 2.2) - .05), w, 2.2), (s*(bul(w, 3.35) - .05), w, 3.35), (s*(bul(y, 3.35) - .05), y, 3.35)); tube('ivory', (s*bul(y, 3.35), y, 3.36), (s*bul(w, 3.35), w, 3.36), .07, seg=8, caps=False)
        for z, r in ((1.92, .10), (.55, .07)): path('iron', [(s*(half_beam(y, z) + .02), y, z) for y in ys if y < 33], r, 8)
        hull_outfit(s)
        deck_services(s)
        with at(s*7.665, 17, 1.22, 90*s): letters('M A R E A', 0, -.023, 0, 1.18)
        # mooring bitts, fairleads, the ropes to the quay's side
        for y in (-34, -22, 5, 21, 33):
            x = s*(half_beam(y, 2.2) - 1.0)
            cbox('black', (x - .20, y - .55, 2.2), (x + .20, y + .55, 2.26), .02)
            for d in (-.32, .32): lathe('black', (x, y + d, 2.26), [(.13, 0), (.12, .40), (.155, .44), (.155, .49), (.10, .53), (0, .535)], 18, False, False)
            loop('steel', (s*(half_beam(y, 2.2) - .22), y, 2.45), .17, .05, 'x', 16, 8)
        for y0 in (-18, -3, 14, 25): loop('rescue', (s*7.30, y0, 2.95), .36, .075, 'x', 20, 10, g2='ivory')
        for y0 in range(-20, 28, 2): box('yellow', (s*6.4 - .05, y0, 2.206), (s*6.4 + .05, y0 + 1.3, 2.214))
        for y0 in range(-19, 28, 6):              # (ventilators and the ballast pipes along the coaming)
            lathe('ivory', (s*6.05, y0, 2.2), [(.10, 0), (.10, .62), (.20, .66), (.20, .78), (.06, .86), (0, .87)], 16, False, False)
        for d in (.12, .28): tube('grey', (s*5.75, -22, 2.2 + d), (s*5.75, 28, 2.2 + d), .055, seg=8)
        rescue_boat(s)
    # Each line runs to a bollard on the quay. The hull, house and stack
    # collisions belong to the moving body in engine/harbor_ship.h.
    for i, (y, post) in enumerate(((-22,16),(-22,31),(21,61),(21,76))):
        # Lead from each bitt through the port fairlead and clear the rubbing
        # strake before the unsupported section starts to sag.
        side = -1 if i%2==0 else 1
        eye = (-7.95, y+side*.055, 2.45)
        rope('rope', [(-6.7, y+side*.32, 2.62), (-7.48, y+side*.055, 2.45), eye], .040)
        with zone('marea_line%d'%i):
            rope('rope', sag(eye, (-11.8, post-46, .60), .8 if i%2==0 else .9, 24), .040)
    with at(0, -36.03): letters('M A R E A', 0, 0, 1.05, 1.0); letters('SHORESIDE', 0, 0, .10, .44)
    # the windlass, the fore mast, the breakwater
    for s in (-1, 1): tube('green', (s*.5, 34.2, 2.75), (s*1.6, 34.2, 2.75), .36, seg=22); tube('iron', (s*1.6, 34.2, 2.75), (s*1.7, 34.2, 2.75), .5, seg=22); cbox('green', (s*1.05 - .75, 33.8, 2.2), (s*1.05 + .75, 34.6, 2.42), .03)
    cbox('green', (-.42, 33.7, 2.2), (.42, 34.7, 3.15), .08); beam('ivory', (-4.6, 30.0, 2.75), (0, 32.0, 2.75), .06, 1.1); beam('ivory', (4.6, 30.0, 2.75), (0, 32.0, 2.75), .06, 1.1)
    lathe('ivory', (0, 37.6, 2.2), [(.20, 0), (.11, 7.4), (0, 7.42)], 16, False, False); tube('light', (0, 37.6, 9.62), (0, 37.6, 9.9), .11, seg=12); ladder(0, 37.45, 2.4, 9.2, 0, False, 'ivory', .3); flood(0, 37.4, 8.4, 0, 45)
    # the hatches: coamings and covers under the boxes
    for y0 in (-22.6, -9.6, 3.4): cbox('grey', (-5.6, y0, 2.2), (5.6, y0 + 12.4, 2.206), .002)
    # THE HOUSE: four floors with proud deck edges and rails, framed windows, doors, outside stairs, the bridge with raked glass
    box('ivory', (-5, -33, 2.2), (5, -24, 8))
    for z in (4.95, 7.9):
        cbox('ivory', (-5.75, -33.7, z), (5.75, -23.3, z + .12), .03); rail([(-5.7, -23.35, z + .12), (-5.7, -33.65, z + .12), (5.7, -33.65, z + .12), (5.7, -23.35, z + .12), (-5.7, -23.35, z + .12)], 1.05, 1.45, 'ivory', .02)
    with at(0, -24, 0, 180):
        for z in (3.45, 5.95):
            for k in range(5): window_('grey', -4.2 + k*1.8, -3.4 + k*1.8, z, z + .78, 0)
    with at(0, -33):
        for z in (3.45, 5.95):
            for k in (0, 1, 3, 4): window_('grey', -4.2 + k*1.8, -3.4 + k*1.8, z, z + .78, 0)
        ship_door(0, 2.2, 0); ship_door(0, 5.07, 0)
    for s in (-1, 1):
        with at(s*5, -28.5, 0, 90*s):
            for z in (3.45, 5.95):
                for k in (-1, 0, 1): window_('grey', k*1.7 - .33, k*1.7 + .33, z, z + .66, 0)
            ship_door(3.55*s, 2.2, 0)
        for k in range(12): box('grey', (s*5.12 - (0 if s > 0 else .6), -33.2 + k*.27 + .5, 2.4 + k*.215), (s*5.12 + (.6 if s > 0 else 0), -32.98 + k*.27 + .5, 2.43 + k*.215))
        for e in (.02, .6): beam('ivory', (s*(5.12 + e), -32.75, 2.3), (s*(5.12 + e), -29.6, 4.95), .03, .16); tube('ivory', (s*(5.12 + e), -32.75, 3.3), (s*(5.12 + e), -29.6, 5.95), .018, seg=6)
    cbox('ivory', (-6.35, -32.1, 8.02), (6.35, -22.9, 8.95), .05)
    G0 = [(-6.3, -32), (6.3, -32), (6.3, -23), (-6.3, -23)]
    for (a, b), (c, d) in zip(G0, G0[1:] + G0[:1]):
        L = math.hypot(c - a, d - b); n = int(round(L/1.25)); ex, ey = (c - a)/L, (d - b)/L; ox, oy = ey, -ex
        for i in range(n):
            p, q = L*i/n + .05, L*(i + 1)/n - .05
            quad('window', (a + ex*p, b + ey*p, 8.95), (a + ex*q, b + ey*q, 8.95), (a + ex*q + ox*.28, b + ey*q + oy*.28, 10.22), (a + ex*p + ox*.28, b + ey*p + oy*.28, 10.22))
        for i in range(n + 1): p = L*i/n; beam('ivory', (a + ex*p, b + ey*p, 8.95), (a + ex*p + ox*.28, b + ey*p + oy*.28, 10.24), .10, .10)
    cbox('ivory', (-6.85, -32.55, 10.22), (6.85, -22.45, 10.58), .06); box('grey', (-6.2, -31.9, 8.9), (6.2, -23.1, 8.96))
    rail([(-6.6, -32.3, 10.58), (6.6, -32.3, 10.58), (6.6, -22.7, 10.58), (-6.6, -22.7, 10.58), (-6.6, -32.3, 10.58)], 1.0, 1.65, 'ivory', .02)
    for s in (-1, 1):
        cbox('ivory', (s*6.9 - .75, -27.5, 7.95), (s*6.9 + .75, -23.2, 8.07), .03); rail([(s*6.3, -27.5, 8.07), (s*7.6, -27.5, 8.07), (s*7.6, -23.2, 8.07), (s*6.3, -23.2, 8.07)], 1.1, 1.1, 'ivory', .02)
        cbox('signalgreen' if s > 0 else 'signalred', (s*7.62 - .05, -24.4, 8.6), (s*7.62 + .05, -24.0, 8.85), .02); cbox('black', (s*7.5 - .05, -24.75, 8.5), (s*7.5 + .05, -23.6, 8.95), .02)
        # the funnel's pair: louvres, a painted band, the pipes
        cbox('blue', (s*3 - .85, -31.6, 10.58), (s*3 + .85, -29.6, 13.2), .16); cbox('ivory', (s*3 - .86, -31.61, 12.1), (s*3 + .86, -29.59, 12.55), .16); cbox('black', (s*3 - .88, -31.63, 13.0), (s*3 + .88, -29.57, 13.25), .15)
        for d in (-.4, .05, .45): tube('iron', (s*3 + d, -30.6, 13.2), (s*3 + d, -30.7, 13.85), .13, seg=14)
        for k in range(8): beam('grey', (s*3 - .6, -29.58, 10.95 + k*.12), (s*3 + .6, -29.58, 10.95 + k*.12), .06, .02)
        ball('ivory', (s*3.8, -25, 11.75), .66, seg=26, rings=14); tube('steel', (s*3.8, -25, 10.58), (s*3.8, -25, 11.3), .30, seg=16)
        tube('grey', (s*5.6, -23.6, 10.58), (s*5.6, -23.6, 11.5), .04, seg=8); tube('grey', (s*5.6, -23.6, 11.5), (s*5.6, -23.3, 11.45), .16, .18, 16); tube('light', (s*5.6, -23.3, 11.45), (s*5.6, -23.29, 11.45), .165, seg=16)
    # the mast: a lattice foot, yards, two radars, aerials, halyards with flags
    for x, y in ((-.5, -27.4), (.5, -27.4), (0, -26.5)): tube('ivory', (x, y, 10.58), (0, -27, 16.6), .075, .05, 10)
    for k in range(6): z = 11.2 + k*.9; f = 1 - (z - 10.58)/6.4; path('ivory', [(-.5*f, -27 - .4*f, z), (.5*f, -27 - .4*f, z), (0, -27 + .5*f, z), (-.5*f, -27 - .4*f, z)], .022, 6)
    for z, w in ((13.2, 1.5), (15.2, 2.2)): tube('ivory', (-w, -27, z), (w, -27, z), .05, seg=8)
    for z, y in ((13.7, -26.4), (16.7, -27)): cbox('ivory', (-.22, y - .22, z), (.22, y + .22, z + .28), .05); cbox('ivory', (-1.35, y - .09, z + .30), (1.35, y + .09, z + .52), .05)
    for x in (-2.0, 2.0, -1.2): tube('ivory', (x, -27, 15.2), (x, -27, 18.6), .014, .006, 6)
    tube('signalred', (0, -27, 17.25), (0, -27, 17.5), .09, seg=12)
    for k, m in enumerate(('red', 'ivory', 'blue', 'yellow')): z = 14.6 - k*.55; sheet({'red': 'flagr', 'ivory': 'cloth', 'blue': 'flagb', 'yellow': 'flagy'}[m], [[(1.55 + i*.13, -27 + .05*math.sin(i*1.4 + k + j*.6), z - j*.11) for i in range(6)] for j in range(4)])
    tube('iron', (1.52, -27, 10.8), (1.52, -27, 15.2), .008, seg=4)
    for i in range(4):
        for j in range(3):
            tiers = 1 + (i + j) % 2
            x, y = i*2.7 - 4.05, j*13 - 16
            for k in range(tiers):
                colour = paint[(i + j*2 + k) % 4]
                container(x, y, 2.2 + 2.59*k, colour, moving=True)
            if (i,j) != (0,1):  # leave the landing clear under the crane load
                with at(x,y,2.2 + 2.59*(tiers-1)):
                    container_roof(colour)
    wheelhouse()
    forecastle()
    # lashing rods across the ends, the gangway down to the quay
    for j in range(3):
        for i in range(4):
            for s in (-1, 1):
                y = j*13 - 16 + s*6.12; x = i*2.7 - 4.05; tube('steel', (x - 1.1, y, 2.3), (x + .9, y, 4.7), .016, seg=5); tube('steel', (x + 1.1, y, 2.3), (x - .9, y, 4.7), .016, seg=5)

def ship_gangway():
    a, b = Vector((-7.3, -14.5, 2.32)), Vector((-12.2, -14.5, .10))
    for s in (-1, 1):
        o = Vector((0, s*.45, 0)); beam('steel', a + o, b + o, .05, .16)
        for k in range(7): p = a.lerp(b, k/6) + o; tube('steel', p, p + Vector((0, 0, 1.05)), .018, seg=6)
        for h in (.55, 1.05): tube('steel', a + o + Vector((0, 0, h)), b + o + Vector((0, 0, h)), .018, seg=6)
    for k in range(18): p = a.lerp(b, (k + .5)/18); cbox('timber', (p.x - .12, p.y - .43, p.z - .01), (p.x + .12, p.y + .43, p.z + .015), .004)
    # Pier rollers, hinge cheeks and serrated yellow nosings on the accommodation ladder.
    for sign in (-1,1):
        for p in (a,b):
            tube('grey',p+Vector((0,sign*.40,0)),p+Vector((0,sign*.52,0)),.109,seg=16)
            tube('iron',p+Vector((0,sign*.52,0)),p+Vector((0,sign*.54,0)),.051,seg=10)
        for k in range(7):
            p=a.lerp(b,k/6)+Vector((0,sign*.45,0))
            tube('yellow',p,p+Vector((0,0,.205)),.036,seg=8)
        # Safety net hung from the stringers.
        for k in range(18):
            def corner(j,h):
                t=j/18
                return a.lerp(b,t)+Vector((0,sign*(.45-h*.25),-h*(.55+.12*math.sin(math.pi*t))))
            for h in (0,1):
                tube('rope',corner(k,h),corner(k+1,1-h),.01,seg=5,caps=False)
            tube('rope',corner(k,1),corner(k+1,1),.018,seg=5,caps=False)
    for k in range(18):
        p=a.lerp(b,(k+.5)/18)
        box('yellow',(p.x-.123,p.y-.43,p.z+.011),(p.x-.087,p.y+.43,p.z+.022))
        for x in (-.03,.032,.094):
            box('iron',(p.x+x,p.y-.39,p.z+.014),(p.x+x+.013,p.y+.39,p.z+.02))
    sheet('net', [[(lerp(a.x,b.x,i/18), a.y + .2 - .4*j,
                    lerp(a.z,b.z,i/18) - .55 - .12*math.sin(i*math.pi/18))
                   for i in range(19)] for j in range(2)])

# ------------------------------------------------------------------ the shed
def shed():
    solid('blue', (-34, 13, 0), (-22, 85, 8.6))
    doors = [(y - 5.15, y + 5.15, 6.5) for y in (24, 47, 70)]
    with at(-22, 49, 0, 90):
        corr('blue', -36, 36, 0, .55, 8.35, .30, .055, [(a - 49, b - 49, z) for a, b, z in doors]); box('concrete', (-36.05, -.075, 0), (36.05, 0, .55))
        for k in range(24):
            x = -35.2 + k*3.06
            if not any(a - 50.6 < x < b - 47.0 for a, b, _ in doors) or True: window_('ivory', x, x + 2.0, 7.2, 8.0, -.06)
        for x in (-35.7, -19.6, 3.6 - 6.4, 3.6 + 6.5, 16.2 + 0, 35.7):
            tube('grey', (x, -.16, .35), (x, -.16, 8.45), .07, seg=12); tube('grey', (x, -.16, .35), (x, -.36, .16), .07, seg=12)
            for z in (1.5, 3.6, 5.7, 7.8): box('grey', (x - .10, -.24, z), (x + .10, 0, z + .04))
        path('grey', [(-36.3, -.30, 8.52), (36.3, -.30, 8.52)], .11, 10)
        for x, t in ((-13.6, 0), (9.6, 1), (33.2, 2)):       # personnel doors: a frame, a glass pane, a canopy, a lamp, steps
            cbox('ivory', (x - .55, -.10, .02), (x + .55, -.02, 2.2), .02); cbox('grey', (x - .46, -.13, .04), (x + .46, -.09, 2.12), .01); box('window', (x - .16, -.14, 1.2), (x + .16, -.125, 1.85)); tube('steel', (x + .36, -.18, 1.0), (x + .36, -.18, 1.16), .014, seg=8)
            cbox('ivory', (x - .8, -.95, 2.42), (x + .8, 0, 2.48), .02); cbox('grey', (x - .14, -.2, 2.62), (x + .14, 0, 2.8), .03); box('bulb', (x - .11, -.17, 2.60), (x + .11, -.03, 2.62))
        for x in (-31, -8.2, 14.4): cbox('grey', (x - .35, -.32, 1.1), (x + .35, 0, 2.1), .02); path('grey', [(x, -.14, 2.1), (x, -.14, 8.3)], .03, 7); box('yellow', (x - .09, -.326, 1.6), (x + .09, -.319, 1.78))
        for x in (-31.5, -19, -8.8, 10.6, 14.8, 33.5): flood(x, -.42, 6.6, 0, 60); LIGHT((x, -.6, 6.2)); beam('grey', (x, 0, 6.7), (x, -.42, 6.7), .06, .06)
    for y, t in ((13, 0), (85, 180)):
        with at(-28, y, 0, t): corr('blue', -6, 6, 0, .55, 8.35, .30, .055); box('concrete', (-6.05, -.075, 0), (6.05, 0, .55))
    with at(-34, 49, 0, -90): corr('blue', -36, 36, 0, .55, 8.35, .45, .055); box('concrete', (-36.05, -.075, 0), (36.05, 0, .55))
    with at(-28, 12.9): letters('PORT SHORESIDE', 0, -.05, 7.0, 1.15); letters('FREIGHT  HALL  1', 0, -.05, 5.9, .55)
    # the roof: a low pitch of sheeting, its verge, ridge ventilators, rooflights
    for s in (-1, 1):
        quad('ivory', (-28 + s*6.5, 12.5 if s > 0 else 85.5, 8.6), (-28 + s*6.5, 85.5 if s > 0 else 12.5, 8.6), (-28, 85.5 if s > 0 else 12.5, 9.7), (-28, 12.5 if s > 0 else 85.5, 9.7))
        for k in range(49): y = 13 + k*1.5; beam('ivory', (-28 + s*6.5, y, 8.62), (-28, y, 9.72), .10, .07)
        for k in range(5): y = 20 + k*14; beam('window', (-28 + s*5.0, y, 8.90), (-28 + s*1.6, y, 9.47), 1.2, .05)
    for y, n in ((12.5, -1), (85.5, 1)):
        a, b, c = (-34.5, y, 8.6), (-21.5, y, 8.6), (-28, y, 9.7)
        tri('blue', *((a, b, c) if n < 0 else (b, a, c)))
    for k in range(6): y = 19 + k*12; lathe('steel', (-28, y, 9.6), [(.34, 0), (.34, .30), (.52, .42), (.56, .62), (.42, .84), (0, .92)], 20, False, False)
    for i, y in enumerate((24, 47, 70)):
        with at(-22, y, 0, 90):
            box('iron', (-4.4, -.17, 0), (4.4, .02, 6))
            for j in range(20): cbox('steel', (-3.75, -.215, .92 + j*.25), (3.75, -.15, 1.155 + j*.25), .02)
            for x in (-1.9, 1.9): box('window', (x - .55, -.222, 2.45), (x + .55, -.21, 2.75))
            solid('concrete', (-5, -2, 0), (5, 0, .9)); box('yellow', (-5, -2.02, .72), (5, -2, .89)); box('edge', (-5, -2.03, .87), (5, -1.9, .905))
            for s in (-1, 1):
                cbox('rubber', (s*3.95 - .22, -.50, .95), (s*3.95 + .22, -.12, 5.6), .05); cbox('rubber', (s*3.2 - .15, -2.16, .35), (s*3.2 + .15, -2.0, .85), .03); cbox('rubber', (s*1.3 - .15, -2.16, .35), (s*1.3 + .15, -2.0, .85), .03)
                box('yellow', (s*3 - .06, -11, .01), (s*3 + .06, -2, .018)); tube('yellow', (s*2.1, -8.6, .16), (s*2.1, -3.0, .16), .09, seg=12)
                for k in range(4): a = s*4.5 + (-.22 if s < 0 else .22)*0; box('concrete', (s*4.6 - .4, -2 - .28*(k + 1), 0), (s*4.6 + .4, -2 - .28*k, .9 - .2*(k + 1)))
                tube('signalred' if s < 0 else 'signalgreen', (4.55, -.14, 3.0 + (.18 if s < 0 else 0)), (4.55, -.17, 3.0 + (.18 if s < 0 else 0)), .07, seg=14)
            cbox('black', (4.42, -.14, 2.88), (4.68, -.06, 3.30), .02); cbox('rubber', (-3.95, -.5, 5.45), (3.95, -.12, 5.95), .06)
            cbox('slate', (-5, -2.4, 6.12), (5, 0, 6.28), .03); box('ivory', (-5, -2.41, 6.1), (5, -2.38, 6.32))
            for x in (-4.6, 0, 4.6): beam('ivory', (x, -2.3, 6.3), (x, -.05, 7.0), .05, .05)
            letters('BAY 0' + str(i + 1), 0, -.10, 6.75, .72)

# ------------------------------------------------------------------ small craft
def sail_boat(x, y, m, name):
    with at(x, y, -2.62):
        def hb(q, z): t = max(0, min(1, (z + .9)/1.9)); f = (q + 6)/12.3; return 1.78*(.55 + .45*t**.6)*max(0.0, 1 - abs((f - .42)/.58)**2.3 if f > .42 else 1 - .24*((.42 - f)/.42)**2)
        for g, a, b, n in (('red' if m == 'blue' else 'blue', -1.2, -.52, 2), ('ivory', -.52, -.40, 1), (m, -.40, .80, 4), ('ivory', .80, 1.0, 1)): hull_band(g, a, b, n, -6, 6.3, 0, True, hb, 40)
        ys = [-6 + 12.3*i/40 for i in range(41)]
    # (the hull above runs along y; the boat lies along x: turned)
def yacht(x, y, m, name):
    """A 12 m sloop, bow to the east: a round hull, a teak deck, a coach roof with its windows, winches, rails, sail covers."""
    with at(x, y, -3.70, -90):
        def hb(q, z): t = max(0.0, min(1.0, (z + 1.2)/2.2)); f = (q + 6)/12.3; w = 1 - ((f - .42)/.58)**2.4 if f > .42 else 1 - .26*((.42 - f)/.42)**2; return 1.80*(t**.45)*max(0.0, w)**(1.15 - .2*t) + .0
        for g, a, b, n in (('blue' if m == 'red' else 'red', -1.15, -.54, 3), ('ivory', -.54, -.44, 1), (m, -.44, .84, 5), ('ivory', .84, 1.0, 1)): hull_band(g, a, b, n, -6, 6.3, 0, True, hb, 44)
        ys = [-6 + 12.3*i/44 for i in range(45)]
        for a, b in zip(ys, ys[1:]): quad('deck', (-hb(a, 1), a, 1), (hb(a, 1), a, 1), (hb(b, 1), b, 1), (-hb(b, 1), b, 1), along=(0, 1, 0))
        for s in (-1, 1):
            path('ivory', [(s*hb(q, 1), q, 1.03) for q in ys], .035, 6)
            P = [q for q in (-5.6, -4.2, -2.6, -1.0, .6, 2.2, 3.8)]
            for q in P: tube('steel', (s*(hb(q, 1) - .06), q, 1.0), (s*(hb(q, 1) - .06), q, 1.62), .013, seg=6)
            for h in (1.32, 1.60): path('steel', [(s*(hb(q, 1) - .06), q, h) for q in P + [4.9]], .005, 4)
            path('steel', [(s*(hb(3.8, 1) - .06), 3.8, 1.0), (s*(hb(4.2, 1) - .05), 4.3, 1.62), (s*.14, 6.0, 1.68)], .014, 6); path('steel', [(s*1.25, -5.8, 1.0), (s*1.25, -5.9, 1.62), (0, -5.95, 1.62)], .014, 6)
            for q in (-3.9, -2.95): lathe('steel', (s*1.18, q, 1.12), [(.085, 0), (.06, .06), (.06, .14), (.075, .16), (.05, .185), (0, .19)], 16, False, False)
            for q in (-2.2, -1.0, .2): box('window', (s*.80 - .02, q, 1.22), (s*.80 + .02, q + .85, 1.44))
            tube('steel', (s*(hb(.8, 1) - .1), .8, 1.0), (0, 1.1, 13.4), .006, seg=5); tube('steel', (s*(hb(1.4, 1) - .1), 1.5, 1.0), (s*.7, 1.1, 7.6), .006, seg=5); tube('steel', (s*.7, 1.1, 7.6), (0, 1.1, 13.4), .006, seg=5); tube('ivory', (0, 1.1, 7.6), (s*.7, 1.1, 7.6), .02, seg=6)
            for q in (-4.6, 4.6): cleat(s*(hb(q, 1) - .14), q, 1.0, 90)
            for q in (-3, 0, 3): lathe('ivory', (s*(hb(q, .5) + .13), q, .02), [(.02, 0), (.11, .08), (.12, .3), (.11, .55), (.02, .64)], 14); tube('ropeb', (s*(hb(q, .5) + .13), q, .64), (s*(hb(q, 1) - .06), q, 1.32), .006, seg=5)
        cbox('ivory', (-.80, -2.6, 1.0), (.80, 1.9, 1.52), .10); cbox('ivory', (-.55, 1.6, 1.0), (.55, 3.0, 1.26), .10); cbox('window', (-.28, 2.1, 1.25), (.28, 2.65, 1.29), .02); cbox('deck', (-.34, -2.62, 1.5), (.34, -1.7, 1.555), .02); box('window', (-.28, -2.63, 1.08), (.28, -2.60, 1.46))
        for s in (-1, 1): cbox('ivory', (s*1.05 - .22, -5.2, 1.0), (s*1.05 + .22, -2.7, 1.14), .05); cbox('cloth', (s*1.05 - .19, -5.1, 1.14), (s*1.05 + .19, -2.8, 1.20), .03)
        cbox('ivory', (-.14, -4.75, 1.0), (.14, -4.45, 1.55), .04); loop('steel', (0, -4.85, 1.75), .42, .014, 'y', 26, 6)
        for k in range(6): q = k*TAU/6; tube('steel', (0, -4.85, 1.75), (.42*math.cos(q), -4.85, 1.75 + .42*math.sin(q)), .007, seg=5)
        lathe('ivory', (0, 1.1, 1.5), [(.085, 0), (.075, 8), (.05, 12.0), (0, 12.02)], 14, False, False); tube('ivory', (0, 1.0, 2.55), (0, -4.0, 2.60), .062, seg=12)
        blob('flagb' if m == 'blue' else 'flagr', (0, -1.5, 2.80), .15, 2.45, .17, 9, 26, 12, .10, -1)
        for q in (-3.4, -2.2, -1.0, .1): loop('rope', (0, q, 2.78), .175, .008, 'y', 12, 4)
        tube('cloth', (0, 6.05, 1.25), (0, 1.25, 12.9), .055, .02, 10); tube('steel', (0, -5.95, 1.0), (0, 1.1, 13.4), .006, seg=5); tube('steel', (0, -4.0, 2.6), (0, 1.05, 13.3), .005, seg=4); rope('ropeb', sag((0, -3.7, 2.55), (.3, -4.2, 1.1), .1), .008)
        tube('ivory', (.35, 1.1, 13.4), (-.35, 1.1, 13.4), .012, seg=5); tube('steel', (.3, 1.1, 13.4), (.3, 1.1, 13.9), .004, seg=4)
        with at(0, -6.03): letters_in('blue' if m == 'red' else 'ivory', name, 0, 0, .62, .30)
        # The hull and cabin collide through the moving compound in engine/gannet_boats.h.
def trawler(x, y):
    """An inshore fishing boat, bow to the east: a high flared bow, a wheelhouse forward, a net drum and gantry aft, boxes of fish."""
    with at(x, y, -3.90, -90):
        def hb(q, z):
            t = max(0.0, min(1.0, (z + 1.2)/2.6)); st = 6.9 - 1.3*(1 - t); f = (q + 6.4)/(st + 6.4)
            if f >= 1: return 0.0
            w = 1 - ((f - .55)/.45)**2.2 if f > .55 else 1 - .10*((.55 - f)/.55)**2
            return 2.15*(t**.32)*max(0.0, w)**(1.1 - .35*t)
        sheer = lambda q: 1.0 + .75*max(0.0, (q + .5)/7.4)**1.8
        for g, a, b, n in (('red', -1.15, -.36, 3), ('ivory', -.36, -.24, 1), ('green', -.24, .95, 5)): hull_band(g, a, b, n, -6.4, 6.9, 0, True, hb, 46)
        ys = [-6.4 + 13.3*i/46 for i in range(47)]
        for s in (-1, 1):
            for a, b in zip(ys, ys[1:]):
                P = [(s*hb(a, .95), a, .95), (s*hb(b, .95), b, .95), (s*(hb(b, .95) + .16*(sheer(b) - .4)), b, sheer(b) + .55), (s*(hb(a, .95) + .16*(sheer(a) - .4)), a, sheer(a) + .55)]
                if hb(a, .95) <= 0: continue
                quad('green', *(P if s > 0 else P[::-1])); quad('ivory', *[(p[0] - s*.05, p[1], p[2]) for p in (P[::-1] if s > 0 else P)]); tube('timber', P[3], P[2], .055, seg=8, caps=False)
            path('rubber', [(s*(hb(q, .8) + .05), q, .8) for q in ys if q < 5.2], .07, 8)
            loop('rubber', (s*2.42, -1.2, .25), .30, .11, 'x', 18, 10); loop('rubber', (s*2.42, -4.4, .25), .30, .11, 'x', 18, 10)
            cbox('black', (s*1.75 - .1, -5.6, 1.0), (s*1.75 + .1, -5.1, 1.35), .03)
            path('steel', [(s*1.6, -5.4, .95), (s*1.5, -5.6, 3.6), (0, -5.6, 3.75)], .065, 10); tube('steel', (s*1.45, -5.6, 3.6), (s*.9, -2.6, 1.0), .045, seg=8)
            tube('iron', (s*.9 - .06, -5.6, 3.42), (s*.9 + .06, -5.6, 3.42), .14, seg=16); tube('iron', (s*.9, -5.6, 3.3), (s*.55, -4.3, 1.5), .010, seg=5)
            for q in (-3.0, 4.4): cleat(s*1.55, q, .97, 90)
            tube('orange', (s*1.0, 1.0, 3.62), (s*1.0, 1.0, 3.9), .16, .13, 14); cbox('signalgreen' if s > 0 else 'signalred', (s*1.36 - .04, 1.9, 3.35), (s*1.36 + .04, 2.1, 3.5), .02)
        for a, b in zip(ys, ys[1:]): quad('timber', (-hb(a, .95), a, .95), (hb(a, .95), a, .95), (hb(b, .95), b, .95), (-hb(b, .95), b, .95), along=(0, 1, 0))
        quad2('green', (-2.2, -6.4, .95), (2.2, -6.4, .95), (2.3, -6.42, 1.5), (-2.3, -6.42, 1.5))
        with at(0, -6.43): letters('LINNEA', 0, 0, .55, .42); letters('SH 114', 0, 0, .08, .26)
        # the wheelhouse
        cbox('ivory', (-1.35, .3, .95), (1.35, 3.0, 2.35), .06); cbox('ivory', (-1.35, .3, 3.2), (1.35, 3.1, 3.3), .04); cbox('red', (-1.5, .15, 3.3), (1.5, 3.25, 3.42), .05)
        for a, b, y0, y1 in ((-1.35, -1.35, .3, 3.0), (1.35, 1.35, .3, 3.0)):
            for k in range(4): q = lerp(y0, y1, k/3); cbox('ivory', (a - .05, q - .05, 2.3), (a + .05, q + .05, 3.25), .01)
            for k in range(3): box('glass', (a - .012, lerp(y0, y1, k/3) + .05, 2.35), (a + .012, lerp(y0, y1, (k + 1)/3) - .05, 3.2))
        for q in (.3, 3.0):
            for k in range(4): xx = lerp(-1.35, 1.35, k/3); cbox('ivory', (xx - .05, q - .05, 2.3), (xx + .05, q + .05, 3.25), .01)
            for k in range(3): box('glass', (lerp(-1.35, 1.35, k/3) + .05, q - .012, 2.35), (lerp(-1.35, 1.35, (k + 1)/3) - .05, q + .012, 3.2))
        cbox('grey', (-1.2, 2.3, 2.0), (1.2, 2.9, 2.42), .04); loop('timber', (.35, 2.24, 2.4), .24, .02, 'y', 22, 7); cbox('blue', (-.95, .24, 1.05), (-.25, .32, 2.95), .02); box('window', (-.80, .22, 2.3), (-.40, .24, 2.75))
        for k in range(5): tube('steel', (.95, .22, 1.2 + k*.35), (1.25, .22, 1.2 + k*.35), .013, seg=6)
        lathe('ivory', (0, 1.0, 3.4), [(.07, 0), (.045, 3.4), (0, 3.42)], 12, False, False); tube('ivory', (-.9, 1.0, 5.6), (.9, 1.0, 5.6), .025, seg=6); cbox('ivory', (-.75, .92, 4.7), (.75, 1.08, 4.88), .04); tube('light', (0, 1.0, 6.82), (0, 1.0, 7.0), .06, seg=10)
        for a in (-.8, .8): tube('ivory', (a, 1.0, 5.6), (a, 1.0, 7.6), .008, seg=5); flood(a, .2, 3.55, 0, 40)
        # the net drum with its net, the winch, boxes, floats
        for s in (-1, 1): tube('blue', (s*.95, -3.9, 1.65), (s*1.0, -3.9, 1.65), .58, seg=26); cbox('blue', (s*1.05 - .05, -4.1, .95), (s*1.05 + .05, -3.7, 1.7), .02)
        blob('net', (0, -3.9, 1.65), .95, .50, .50, 11, 30, 16, .16, -1); path('rope', [(.9*math.sin(k*1.9), -3.9 + .46*math.cos(k*.7), 1.65 + .46*math.sin(k*.7)) for k in range(40)], .016, 5)
        for k in range(14): q = k*.45; ball('netor', (-.8 + .125*k, -3.9 + .50*math.cos(q), 1.65 + .50*math.sin(q)), .062, 10, 6)
        for i in range(2):
            for k in range(3): fishbox(-1.35 + i*2.7, -1.6, .96 + k*.21, ('pblue', 'ivory')[(i + k) % 2], k == 2); fishbox(-1.35 + i*2.7, -2.5, .96 + k*.21, ('ivory', 'pblue')[(i + k) % 2], k == 2 and i == 0)
        coil(0, -1.3, .96, .34, .024, 5, 'ropeb'); buoyring(0, .24, 1.55, 0, False)
        BOX((-2.1, -6.4, -1), (2.1, 5.0, .96)); BOX((-1.35, .3, .95), (1.35, 3.0, 3.3)); BOX((-1.1, -4.4, .95), (1.1, -3.4, 2.1))
    for a, b in ((-6.0, 1.4), (5.0, 1.2)): rope('rope', sag((x + a, y + b, -2.75), (x + a + 1.0, y + 2.65, .08), .22), .020)

# ------------------------------------------------------------------ the pontoons
def pontoon(y):
    """A pile jetty, 4.2 m over the water: braced bents, stringers, a planked deck, fender timbers, ladders at the berths."""
    BOX((40, y - 1.6, -.24), (87, y + 1.6, 0))
    for x in (41.2, 45.7, 50.2, 54.7, 59.2, 63.7, 68.2, 72.7, 77.2, 81.7, 86.2):
        cbox('timber', (x - .16, y - 1.55, -.62), (x + .16, y + 1.55, -.30), .02)
        for s in (-1, 1):
            tube('bark', (x, y + s*1.22, -9), (x, y + s*1.22, -.30), .17, .155, 18); tube('weed', (x, y + s*1.22, -5.3), (x, y + s*1.22, -3.45), .178, seg=18)
            beam('timber', (x + .19, y - s*1.22, -.75), (x + .19, y + s*1.22, -3.3), .07, .20) if s > 0 else beam('timber', (x - .19, y - s*1.22, -.75), (x - .19, y + s*1.22, -3.3), .07, .20)
            for z in (-.85, -3.2): tube('iron', (x - .24, y + s*1.22, z), (x + .24, y + s*1.22, z), .018, seg=6)
    for a in (-1.2, 0, 1.2): beam('timber', (40.05, y + a, -.17), (87, y + a, -.17), .14, .22)
    for s in (-1, 1):
        for z in (-1.15, -2.45, -3.65):
            for q in range(8): cbox('timber' if z > -3 else 'bark', (40.1 + q*5.85, y + s*1.60 - .08, z - .12), (40.1 + q*5.85 + 5.83, y + s*1.60 + .08, z + .12), .02)
        for x in range(42, 87, 3): cbox('rubber', (x - .10, y + s*1.74 - .06, -4.5), (x + .10, y + s*1.74 + .06, -.06), .025)
        BOX((40.1, y + s*1.6 - .1, -4.6), (87, y + s*1.6 + .1, -.3))
    for x in ((47.5, 56.5, 66.5) if y != -39 else ()): ladder(x, y + 1.80, -5.0, -.02, 180, False, 'yellow', .46); [path('yellow', [(x + d, y + 1.98, -.05), (x + d, y + 1.95, .85), (x + d, y + 1.45, .85), (x + d, y + 1.40, 0)], .022, 8) for d in (-.23, .23)]
    for j in range(94):
        x = 40 + j*.5
        for s in (-1, 1): e = rnd.uniform(-.003, .003); cbox('deck', (x, min(0, s*1.52) + y, -.05 + e), (x + .488, max(0, s*1.52) + y, e), .008, along=(0, 1, 0))
        for s in (-.9, .9): tube('steel', (x + .24, y + s, .0), (x + .24, y + s, .004), .012, seg=6)
    for s in (-1, 1):
        cbox('timber', (40, y + s*1.56 - .05, -.24), (87, y + s*1.56 + .05, .0), .015); cbox('rubber', (40, y + s*1.63 - .03, -.17), (87, y + s*1.63 + .03, -.05), .015)
    for x in range(42, 88, 9):
        for s in (-1, 1):                                    # the guide piles: steel, a cone on top, roller collars
            if x == 42 and s == 1 and y == -39: continue      # (the marina's platform)
            a = y + s*1.86; tube('rust', (x, a, -6), (x, a, 1.55), .16, seg=20); tube('weed', (x, a, -5.2), (x, a, -3.5), .165, seg=20); tube('ivory', (x, a, 1.55), (x, a, 1.86), .19, .02, 20)
            loop('steel', (x, a, .9), .175, .02, 'z', 16, 6); loop('rope', (x, a, .62), .19, .028, 'z', 16, 6); loop('rope', (x, a, .56), .19, .028, 'z', 16, 6)
            BOX((x - .16, a - .16, -.2), (x + .16, a + .16, 1.6))
    with fine('pontoon%d' % (-y), 55):
        for x in range(44, 87, 4):
            for s in (-1, 1): cleat(x + .25, y + s*1.36, .0)
        for x in (51.5, 61.5, 71.5, 82.0):                  # the shore power and water post
            cbox('ivory', (x - .13, y - .11, 0), (x + .13, y + .11, 1.02), .035); cbox('blue', (x - .135, y - .115, .72), (x + .135, y + .115, .80), .03); lathe('light', (x, y, 1.02), [(.09, 0), (.09, .10), (.0, .13)], 14, False, False)
            for s in (-1, 1):
                for k in (-.06, .06): cbox('pblue', (x + k - .035, y + s*.115 - .02, .50), (x + k + .035, y + s*.115 + .02, .60), .01)
                tube('steel', (x + s*.13, y, .35), (x + s*.19, y, .35), .014, seg=8)
            BOX((x - .14, y - .14, 0), (x + .14, y + .14, 1.1)); LIGHT((x, y, 1.1))
            coil(x + .55, y - .15, 0, .22, .014, 4, 'pgreen'); path('yellow', [(x, y + .13, .55), (x + .1, y + .3, .10), (x + .4, y + .9, .02), (x + .9, y + 1.40, .02), (x + 1.0, y + 1.60, -.05)], .012, 6)
        buoyring(44.6, y + .95, 0, 90); buoyring(86.2, y, 0, -90)
        tube('red', (44.6, y - .95, .0), (44.6, y - .95, .9), .03, seg=8); tube('red', (44.55, y - 1.05, .38), (44.55, y - 1.05, .86), .075, seg=14)
        with at(43.0, y - 1.2): tube('grey', (0, 0, 0), (0, 0, 2.3), .03, seg=8); cbox('blue', (-.3, -.03, 1.6), (.3, .0, 2.25), .01); letters_in('ivory', {60: 'C', 39: 'B', 18: 'A'}[-y], 0, -.035, 1.93, .5)
        BOX((42.9, y - 1.3, 0), (43.1, y - 1.1, 2.3))
        # a gull or two on the piles
        for k, x in enumerate((60, 78)): gull(x, y + (1.86 if k else -1.86), 1.84, rnd.uniform(0, 360))
    # the bridge from the quay: a hinged plate with rails
    cbox('steel', (39.2, y - 1.1, .004), (41.2, y + 1.1, .03), .01)
    for s in (-1, 1): rail([(39.6, y + s*1.25, 0), (42.2, y + s*1.25, 0)], 1.05, 1.3, 'steel', .024)
# ------------------------------------------------------------------ the floating stages (the owner: "smaller entry structures for the smaller boats")
FLOAT = -3.62                                  # their deck: half a metre over the mean sea
def ship_jetty():
    """Berth 03, for the military cargo ship: a brow down from the quay, a jetty on steel piles along her port side, 1.3 m under the
    quay's level (engine/cargo_ship.h kJettyTop, kJettyEdge), dolphins with fenders, lamps, and a gap in the rail where her ramp lands."""
    T, y0, y1, X0, X1 = -1.30, -4.2, -1.2, 52.0, 112.0
    n = 26                                                  # the brow: twelve metres, one in nine
    for k in range(n):
        a, b = 40 + 12*k/n, 40 + 12*(k + 1)/n; z = T*(k + .5)/n; BOX((a, y0, z - .3), (b, y1, z))
        if k % 2 == 0: beam('yellow' if k in (0, 24) else 'iron', (a + .23, y0 + .15, z + .012), (a + .23, y1 - .15, z + .012), .05, .018, .003)
    quad('concrete', (40, y0, 0), (52, y0, T), (52, y1, T), (40, y1, 0)); quad('concrete', (40, y1, -.35), (52, y1, T - .35), (52, y0, T - .35), (40, y0, -.35))
    for s, y in ((-1, y0), (1, y1)): beam('grey', (40, y, -.2), (52, y, T - .2), .14, .42)
    for i in range(15):
        a = X0 + 4*i; cbox('concrete', (a + .008, y0, T - .38), (a + 3.992, y1, T), .02)
        for y in (y0 - .02, y1 + .02): cbox('grey', (a, y - .05, T - .34), (a + 4, y + .05, T + .06), .012)
    BOX((X0, y0, T - .38), (X1, y1, T))
    cbox('concrete', (94, y0 - 2.2, T - .38), (X1, y0 - .01, T), .02); BOX((94, y0 - 2.2, T - .38), (X1, y0, T))          # the head, where lorries turn
    for x in (53, 60.5, 68, 75.5, 83, 90.5, 97, 104, 110.8):
        cbox('concrete', (x - .4, y0 - .1, T - .95), (x + .4, y1 + .1, T - .38), .04)
        for y in (y0 + .45, y1 - .45) + ((y0 - 1.8,) if x > 95 else ()):
            tube('rust', (x, y, -13), (x, y, T - .9), .30, seg=22); tube('weed', (x, y, -5.4), (x, y, -3.5), .306, seg=22); BOX((x - .25, y - .25, -12), (x + .25, y + .25, T - .4))
    for x in (66, 78, 92, 100, 108):                         # fender dolphins on her side: a pile pair, a frame, a panel
        for d in (-.8, .8): tube('rust', (x + d, y1 + .55, -13), (x + d, y1 + .55, T - .1), .24, seg=20); tube('weed', (x + d, y1 + .55, -5.4), (x + d, y1 + .55, -3.5), .246, seg=20)
        if x != 100: cbox('rubber', (x - 1.1, y1 + .82, -4.6), (x + 1.1, y1 + 1.35, T - .25), .08); [cbox('steel', (x - 1.05, y1 + 1.30, z), (x + 1.05, y1 + 1.37, z + .5), .01) for z in (-4.3, -3.3, -2.3)]
        BOX((x - 1.1, y1 + .3, -9), (x + 1.1, y1 + 1.37, T - .25))
    for x in (56, 72, 88, 111):
        with at(x, y0 + .9 if x < 94 else y0 - 1.4, T): lathe('black', (0, 0, 0), [(.40, 0), (.40, .05), (.30, .09), (.205, .37), (.235, .48), (.375, .59), (.35, .66), (0, .72)], 26, False, False); lathe('yellow', (0, 0, 0), [(.225, .26), (.212, .34)], 26, False, False); BOX((-.4, -.4, 0), (.4, .4, .72))
    R = lambda pts, **k: (rail([(x, y, T) for x, y in pts], 1.1, 2.0, 'yellow', .024), [BOX((min(a[0], b[0]) - .04, min(a[1], b[1]) - .04, T), (max(a[0], b[0]) + .04, max(a[1], b[1]) + .04, T + 1.1)) for a, b in zip(pts, pts[1:])])
    R([(X0, y0 + .08), (93.9, y0 + .08), (93.9, y0 - 2.1), (X1 - .08, y0 - 2.1), (X1 - .08, y1 - .08), (105.8, y1 - .08)]); R([(98.2, y1 - .08), (X0, y1 - .08)])
    for y in (y0 + .08, y1 - .08): rail([(40.2, y, 0), (X0, y, T)], 1.1, 2.0, 'yellow', .024); [BOX((40.2 + k*2, y - .04, T*(k + 1)/6), (42.2 + k*2, y + .04, T*k/6 + 1.1)) for k in range(6)]
    for i in range(10): box('yellow' if i % 2 else 'black', (98.4 + i*.72, y1 - .5, T + .001), (99.12 + i*.72, y1 - .12, T + .005))
    for x in (62, 82, 103):
        y = y0 + .3 if x < 94 else y0 - 1.9; tube('grey', (x, y, T), (x, y, T + 5.2), .065, .045, 14); beam('grey', (x, y, T + 5.15), (x, y + 1.0, T + 5.35), .06, .06); cbox('grey', (x - .16, y + .7, T + 5.26), (x + .16, y + 1.35, T + 5.38), .03); box('bulb', (x - .12, y + .75, T + 5.235), (x + .12, y + 1.3, T + 5.262)); LIGHT((x, y + 1.0, T + 5.1)); BOX((x - .08, y - .08, T), (x + .08, y + .08, T + 5))
    with fine('berth03', 60):
        with at(53.2, y0 + .3, T, 0): tube('grey', (0, 0, 0), (0, 0, 2.4), .03, seg=8); cbox('blue', (-.55, -.03, 1.75), (.55, 0, 2.3), .01); letters_in('ivory', 'BERTH 03', 0, -.035, 2.05, .19)
        for x in (74, 107): buoyring(x, y0 + .22 if x < 94 else y0 - 1.95, T, 180)
        for x in (58, 90, 110): coil(x, y0 + 1.0, T, .36, .03, 4)
        for x in (70, 94.5): ladder(x, y1 + .12, -5.2, T, 180, False, 'yellow', .46)
        for x, y in ((109.6, y0 - 1.1), (108.7, y0 - 1.2)): drum(x, y, T, 'green'); BOX((x - .3, y - .3, T), (x + .3, y + .3, T + .9))
        pallet_(96.4, y0 - 1.2, T, 4); pallet_(96.4, y0 - 1.2, T + .144, -3)
def float_deck(x0, y0, x1, y1, planks_x, bump=(1, 1, 1, 1)):
    """A floating pontoon: grey float boxes, an aluminium frame, a planked deck, a rubber D round it (sides W, E, S, N)."""
    lx, ly = x1 - x0, y1 - y0; n = max(1, int(round((lx if lx > ly else ly)/2.4)))
    for k in range(n):
        a, b = k/n, (k + 1)/n
        lo, hi = ((x0 + lx*a + .10, y0 + .10), (x0 + lx*b - .10, y1 - .10)) if lx > ly else ((x0 + .10, y0 + ly*a + .10), (x1 - .10, y0 + ly*b - .10))
        cbox('concrete', (*lo, FLOAT - 1.0), (*hi, FLOAT - .17), .06); cbox('weed', (lo[0] - .004, lo[1] - .004, FLOAT - .98), (hi[0] + .004, hi[1] + .004, FLOAT - .50), .06)
    for a, b, c, d in ((x0, y0, x1, y0 + .06), (x0, y1 - .06, x1, y1), (x0, y0, x0 + .06, y1), (x1 - .06, y0, x1, y1)): cbox('alu', (a, b, FLOAT - .20), (c, d, FLOAT + .004), .008)
    for on, a, b in zip(bump, ((x0 - .05, y0), (x1 + .05, y0), (x0, y0 - .05), (x0, y1 + .05)), ((x0 - .05, y1), (x1 + .05, y1), (x1, y0 - .05), (x1, y1 + .05))):
        if on: tube('rubber', (*a, FLOAT - .07), (*b, FLOAT - .07), .062, seg=12)
    m = int(round((lx if planks_x else ly)/.145)); p = ((lx if planks_x else ly) - .13)/m
    for i in range(m):
        e = rnd.uniform(-.003, .001)
        if planks_x: cbox('deck', (x0 + .065 + i*p, y0 + .065, FLOAT - .035), (x0 + .065 + (i + 1)*p - .008, y1 - .065, FLOAT + e), .005, along=(0, 1, 0))
        else: cbox('deck', (x0 + .065, y0 + .065 + i*p, FLOAT - .035), (x1 - .065, y0 + .065 + (i + 1)*p - .008, FLOAT + e), .005, along=(1, 0, 0))
    BOX((x0, y0, FLOAT - 1.0), (x1, y1, FLOAT))
def gangway(x0, x1, y0, y1, steps=20):
    """An aluminium gangway from the jetty's deck (x0, z 0) down to a stage (x1): two trusses with a handrail, a ribbed walk, a
    hinge above, rollers on a plate below - they roll as the tide lifts the stage. Walked as a flight of low steps."""
    A = lambda t, h: (lerp(x0, x1, t), lerp(.02, FLOAT + .10, t) + h); n = 9
    for y in (y0, y1):
        (a, za), (b, zb) = A(0, 0), A(1, 0)
        for h, r in ((0, .038), (.56, .020), (1.05, .030)): tube('alu', (a, y, za + h), (b, y, zb + h), r, seg=10)
        for k in range(n + 1):
            x, z = A(k/n, 0); tube('alu', (x, y, z), (x, y, z + 1.05), .021, seg=8)
            if k < n: u, v = A((k + 1)/n, 0); tube('alu', (x, y, z + (1.05 if k % 2 else 0)), (u, y, v + (0 if k % 2 else 1.05)), .015, seg=7)
        tube("rubber", (b + .02, y - .05, zb - .01), (b + .02, y + .05, zb - .01), .09, seg=16)
        for k in range(steps):
            u0, u1 = A(k/steps, 0), A((k + 1)/steps, 0); BOX((min(u0[0], u1[0]), y - .03, u1[1]), (max(u0[0], u1[0]), y + .03, u0[1] + 1.05))
    for k in range(steps*2):
        (a, za), (b, zb) = A(k/steps/2, 0), A((k + .92)/steps/2, 0); quad2('grey', (a, y0 + .04, za), (b, y0 + .04, zb), (b, y1 - .04, zb), (a, y1 - .04, za)); beam('alu', (a, y0 + .04, za + .012), (a, y1 - .04, za + .012), .025, .024)
    for k in range(steps): (a, za), (b, zb) = A(k/steps, 0), A((k + 1)/steps, 0); BOX((min(a, b), y0, zb - .10), (max(a, b), y1, (za + zb)/2))
    cbox('steel', (min(x1, x1 + .5*(1 if x1 > x0 else -1)), y0 - .05, FLOAT + .001), (max(x1, x1 + .5*(1 if x1 > x0 else -1)), y1 + .05, FLOAT + .010), .003); tube('alu', (x0, y0 - .06, .0), (x0, y1 + .06, .0), .045, seg=12)
def pile_guide(x, y, s):
    """The collar a stage rides its pile with: a frame, four rollers."""
    for a, b in (((x - .30, y + .30*s), (x - .30, y - .30*s)), ((x - .30, y - .30*s), (x + .30, y - .30*s)), ((x + .30, y - .30*s), (x + .30, y + .30*s))): beam('alu', (*a, FLOAT - .02), (*b, FLOAT - .02), .06, .10)
    for a, b in ((-.23, 0), (.23, 0), (0, -.23)): tube('rubber', (x + a - (.0 if a else .07), y + b*s - (.07 if a else 0), FLOAT + .05), (x + a + (.0 if a else .07), y + b*s + (.07 if a else 0), FLOAT + .05), .055, seg=14)
def finger_berths(y):
    """The small boats' marina at the jetty's north side: a floating walk, four fingers, three berths (speedboat.h kBerth)."""
    e = y + 1.6
    cbox('steel', (41.3, e, -.16), (43.1, e + 1.75, -.02), .01); BOX((41.3, e, -.2), (43.1, e + 1.75, 0)); quad('grey', (41.3, e, .0), (43.1, e, .0), (43.1, e + 1.75, .0), (41.3, e + 1.75, .0))
    for a in (41.5, 42.9): beam('steel', (a, e + 1.6, -.12), (a, e + .05, -1.4), .08, .10)
    rail([(41.35, e + .1, 0), (41.35, e + 1.7, 0), (43.0, e + 1.7, 0)], 1.05, .8, 'alu', .024); BOX((41.3, e, 0), (41.4, e + 1.75, 1.05)); BOX((41.3, e + 1.68, 0), (43.1, e + 1.75, 1.05))
    gangway(43.1, 54.1, e + .48, e + 1.62)
    float_deck(53.4, e + .45, 77.0, e + 2.25, True, (1, 1, 0, 0))
    for x in (60, 69): pile_guide(x, y + 1.86, -1)
    for k, x in enumerate((57.0, 61.2, 65.4, 69.6)):
        float_deck(x - .5, e + 2.25, x + .5, e + 8.75, False, (1, 1, 0, 1))
        for s in (-1, 1):                                   # knees where a finger meets the walk
            P = [(x + s*.5, e + 2.25), (x + s*1.05, e + 2.25), (x + s*.5, e + 2.85)]; tri('alu', *[(*p, FLOAT + .002) for p in (P if s > 0 else (P[0], P[2], P[1]))]); beam('alu', (*P[1], FLOAT - .06), (*P[2], FLOAT - .06), .05, .10)
            for q in (3.0, 5.4, 8.1): cleat(x + s*.36, e + q, FLOAT, 90)
        tube('rubber', (x - .42, e + 8.86, FLOAT - .02), (x + .42, e + 8.86, FLOAT - .02), .15, seg=18); tube('bark', (x, e + 9.25, -9), (x, e + 9.25, -1.5), .15, seg=18); tube('weed', (x, e + 9.25, -5.3), (x, e + 9.25, -3.8), .156, seg=18); tube('ivory', (x, e + 9.25, -1.5), (x, e + 9.25, -1.2), .175, .02, 18); BOX((x - .15, e + 9.1, -6), (x + .15, e + 9.4, -1.3))
    with fine('marina', 60):
        for k, x in enumerate((59.1, 63.3, 67.5)):
            with at(x - 1.6, e + 2.05, FLOAT):
                cbox('ivory', (-.10, -.09, 0), (.10, .09, .78), .03); cbox('blue', (-.105, -.095, .52), (.105, .095, .60), .02); lathe('light', (0, 0, .78), [(.07, 0), (.07, .08), (0, .10)], 14, False, False); LIGHT((0, 0, .85))
                with at(0, -.10): letters_in('blue', str(k + 1), 0, -.004, .36, .16)
            coil(x + 1.45, e + 1.95, FLOAT, .19, .011, 4, 'ropeb')
        ladder(69.6 + .62, e + 7.4, FLOAT - 1.3, FLOAT, 90, False, 'alu', .42)
        with at(76.4, e + 2.1, FLOAT): cbox('red', (-.24, -.12, 0), (.24, .12, 1.0), .04); box('ivory', (-.17, -.127, .62), (.17, -.119, .86))
        cbox('ivory', (74.3, e + .55, FLOAT), (75.5, e + 1.05, FLOAT + .48), .05); cbox('grey', (74.27, e + .52, FLOAT + .48), (75.53, e + 1.08, FLOAT + .53), .02)
        gull(57.0, e + 9.25, -1.2, 160); gull(69.6, e + 9.25, -1.2, 40)
        buoyring(76.7, e + 1.3, FLOAT, -90)
    BOX((74.3, e + .55, FLOAT), (75.5, e + 1.05, FLOAT + .5))
def landing(y, x0, x1):
    """A narrow floating stage between a jetty and the yacht at its north side, with its own steep gangway."""
    e = y + 1.6; cbox('steel', (x0 - 7.2, e, -.14), (x0 - 6.0, e + 1.25, 0), .01); BOX((x0 - 7.2, e, -.2), (x0 - 6.0, e + 1.25, 0))
    rail([(x0 - 7.15, e + .1, 0), (x0 - 7.15, e + 1.2, 0), (x0 - 6.05, e + 1.2, 0)], 1.05, .7, 'alu', .024); BOX((x0 - 7.2, e, 0), (x0 - 7.1, e + 1.25, 1.05)); BOX((x0 - 7.2, e + 1.18, 0), (x0 - 6.0, e + 1.25, 1.05))
    gangway(x0 - 6.0, x0 + .5, e + .42, e + 1.14, 20); float_deck(x0, e + .36, x1, e + 1.20, True)
    for q in range(int(x0) + 2, int(x1), 3): cleat(q, e + 1.08, FLOAT)
def gull(x, y, z, turn):
    with at(x, y, z, turn):
        blob('gullw', (0, 0, .20), .075, .17, .078, 3, 16, 9, .02, -1); blob('gullg', (0, -.06, .235), .080, .19, .055, 5, 16, 8, .02, -1); blob('gullw', (0, .17, .315), .042, .055, .044, 6, 12, 8, .01, -1)
        tube('gullw', (0, .12, .24), (0, .165, .30), .045, .036, 10); tube('yellow', (0, .215, .31), (0, .275, .295), .012, .004, 8); box('black', (-.03, -.32, .22), (.03, -.18, .232))
        for s in (-1, 1): tube('yellow', (s*.03, 0, 0), (s*.03, .01, .14), .006, seg=5); box('yellow', (s*.03 - .018, -.01, 0), (s*.03 + .018, .05, .006)); ball('black', (s*.037, .19, .325), .006, 6, 4)

# ------------------------------------------------------------------ vehicles that stand
def reach_stacker(x, y, turn):
    """The big container handler, parked, its boom down and a spreader before it."""
    with at(x, y, 0, turn):
        for s in (-1, 1):
            for d in (0, .62): wheel('rubber', (s*(1.45 + d), 2.1, .82), .82, .52, 'x', 'yellow', 30, 22)
            wheel('rubber', (s*1.55, -2.6, .78), .78, .55, 'x', 'yellow', 30, 20); cbox('orange', (s*1.15 - .12, -3.4, .75), (s*1.15 + .12, 2.9, 1.35), .04)
            for a0 in range(10, 170, 20): q, r = math.radians(a0), math.radians(a0 + 20); quad2('orange', (s*1.15, 2.1 + 1.0*math.cos(q), .82 + 1.0*math.sin(q)), (s*2.45, 2.1 + 1.0*math.cos(q), .82 + 1.0*math.sin(q)), (s*2.45, 2.1 + 1.0*math.cos(r), .82 + 1.0*math.sin(r)), (s*1.15, 2.1 + 1.0*math.cos(r), .82 + 1.0*math.sin(r)))
            for k in range(3): cbox('grey', (s*1.62 - .3, -.6 + k*.0, .45 + k*.35), (s*1.62 + .3, .3, .48 + k*.35), .01)
            cbox('orange', (s*1.65 - .35, -1.7, .7), (s*1.65 + .35, .2, 1.45), .06); beam('orange', (s*.55, -2.9, 1.4), (s*.55, -2.9, 3.3), .22, .9); tube('steel', (s*.55, .9, 1.5), (s*.42, 1.9, 3.15), .09, seg=14); tube('orange', (s*.55, .0, .95), (s*.5, 1.2, 2.0), .15, seg=16)
        cbox('orange', (-1.35, -4.2, .65), (1.35, -2.0, 1.75), .16); cbox('black', (-1.0, -4.23, .8), (1.0, -4.18, 1.5), .02)
        for k in range(7): beam('orange', (-.95, -4.25, .87 + k*.09), (.95, -4.25, .87 + k*.09), .02, .02)
        beam('orange', (0, -2.9, 3.2), (0, 3.7, 3.9), .74, .86); beam('grey', (0, 3.4, 3.86), (0, 5.3, 4.06), .56, .66); beam('grey', (0, 5.1, 4.1), (0, 5.5, 2.95), .5, .5)
        cbox('orange', (-2.9, 5.15, 2.45), (2.9, 5.75, 2.85), .05)
        for s in (-1, 1):
            cbox('grey', (s*3.6 - .8, 5.25, 2.5), (s*3.6 + .8, 5.65, 2.8), .03); cbox('orange', (s*4.45 - .16, 4.3, 2.40), (s*4.45 + .16, 6.6, 2.74), .04)
            for q in (4.35, 6.55): tube('steel', (s*4.45, q, 2.32), (s*4.45, q, 2.42), .06, seg=10)
        # the cab
        cbox('orange', (-.8, -1.35, 1.45), (.8, .55, 2.1), .05)
        for a in (-.78, .78):
            for q in (-1.3, .5): beam('black', (a, q, 2.1), (a*.92, q - .08*(q > 0), 3.02), .08, .08)
            box('glass', (a*.97 - .012, -1.25, 2.12), (a*.97 + .012, .42, 2.98))
        box('glass', (-.72, .46, 2.12), (.72, .485, 2.98)); box('glass', (-.72, -1.31, 2.12), (.72, -1.29, 2.98)); cbox('orange', (-.82, -1.4, 3.0), (.82, .55, 3.1), .04); cbox('plastic', (-.26, -.85, 2.0), (.26, -.35, 2.3), .05); cbox('plastic', (-.26, -1.0, 2.25), (.26, -.85, 2.85), .05); lathe('beacon', (.6, -1.2, 3.1), [(.07, 0), (.07, .10), (.03, .15), (0, .155)], 14, False, False)
        for s in (-1, 1): flood(s*.65, .5, 3.2, 180, 30)
        with at(1.36, -3.1, 0, 90): letters_in('ivory', 'RS 45', 0, .0, 1.2, .5)
        BOX((-2.4, -4.2, 0), (2.4, 3.1, 3.1)); BOX((-4.6, 4.3, 2.3), (4.6, 6.6, 2.9)); BOX((-.4, 3.0, 2.3), (.4, 5.6, 4.4))
def yard_tractor(x, y, turn):
    """A terminal tractor before a skeleton trailer with a box on it."""
    with at(x, y, 0, turn):
        for s in (-1, 1):
            wheel('rubber', (s*1.0, 3.2, .5), .5, .30, 'x', 'ivory', 26, 0); wheel('rubber', (s*.98, .4, .5), .5, .52, 'x', 'ivory', 26, 0); beam('grey', (s*.42, -.6, .82), (s*.42, 4.3, .82), .10, .26)
            for q in (-9.2, -7.9): wheel('rubber', (s*1.0, q, .5), .5, .48, 'x', 'ivory', 26, 0)
            beam('blue', (s*.5, -10.2, 1.12), (s*.5, 1.2, 1.12), .16, .30); cbox('grey', (s*.85 - .06, -3.2, .3), (s*.85 + .06, -3.05, 1.0), .02); cbox('steel', (s*.85 - .14, -3.25, .26), (s*.85 + .14, -3.0, .30), .01)
            cbox('signalred', (s*.9 - .16, -10.38, .92), (s*.9 + .16, -10.35, 1.02), .01); tube('light', (s*.85, 4.52, .95), (s*.85, 4.54, .95), .10, seg=14); cbox('black', (s*1.18 - .02, 2.5, .95), (s*1.18 + .16, 3.9, 1.05), .02)
        for q in (-10.2, -6.5, -3.0, 1.1): beam('blue', (-1.2, q, 1.2), (1.2, q, 1.2), .20, .22)
        cbox('ivory', (-1.2, 2.2, .75), (1.2, 4.5, 1.3), .08); cbox('black', (-1.15, 4.45, .45), (1.15, 4.62, .80), .04); tube('black', (0, .4, 1.0), (0, .4, 1.10), .45, seg=24); cbox('ivory', (-1.18, 2.2, 1.25), (.42, 3.6, 1.95), .06)
        for a in (-1.16, .40):
            for q in (2.24, 3.56): beam('ivory', (a, q, 1.95), (a, q - .1*(q > 3), 2.85), .08, .08)
            box('glass', (a - .012, 2.32, 1.95), (a + .012, 3.44, 2.8))
        box('glass', (-1.10, 3.48, 1.95), (.34, 3.50, 2.8)); box('glass', (-1.10, 2.22, 1.95), (.34, 2.24, 2.8)); cbox('ivory', (-1.22, 2.15, 2.82), (.46, 3.6, 2.94), .05); lathe('beacon', (-.4, 2.6, 2.94), [(.07, 0), (.07, .10), (0, .15)], 14, False, False); cbox('plastic', (-.62, 2.4, 1.9), (-.12, 2.85, 2.05), .04); cbox('plastic', (-.62, 2.3, 2.0), (-.12, 2.42, 2.6), .04); tube('grey', (.85, 2.6, 1.3), (.85, 2.6, 3.0), .07, seg=12)
        container(0, -4.55, 1.35, 'green', moving=True); BOX((-1.25, -10.6, 0), (1.25, 4.6, 2.9)); BOX((-1.25, -10.6, 2.9), (1.25, 1.5, 3.95))

# ------------------------------------------------------------------ the workplaces
def office(x, y, turn):
    """The harbour office: two cabins with a stair, windows with blinds and a lit room, a notice board, a bench, a bicycle rack."""
    with at(x, y, 0, turn):
        for k, g in enumerate(('ivory', 'ivory')):
            z = .18 + k*2.72; cbox(g, (-3.4, -1.25, z), (3.4, 1.25, z + 2.66), .03)
            for (a, b, t) in ((-3.4, 3.4, 0),):
                corr(g, a + .1, b - .1, -1.25, z + .16, z + 2.5, .22, .02, ((-2.9, -1.0, 9), (-.62, .42, 9), (.9, 2.9, 9)) if True else ()); box('blue', (a, -1.275, z + 2.5), (b, -1.24, z + 2.66)); box('blue', (a, -1.275, z), (b, -1.24, z + .14))
            for a, b in ((-2.7, -1.2), (1.1, 2.7)):
                window_('grey', a, b, z + 1.0, z + 2.0, -1.26)
                for j in range(9): beam('ivory', (a + .03, -1.285, z + 1.93 - j*.045), (b - .03, -1.285, z + 1.93 - j*.045), .012, .02)
            cbox('blue', (-.50, -1.30, z + .02), (.30, -1.24, z + 2.12), .02); window_('grey', -.32, .12, z + 1.2, z + 1.85, -1.30); tube('steel', (.20, -1.34, z + 1.0), (.20, -1.34, z + 1.18), .014, seg=8); cbox('grey', (-.25, -1.42, z + 2.22), (.05, -1.26, z + 2.32), .02); box('bulb', (-.22, -1.40, z + 2.205), (.02, -1.28, z + 2.22)); LIGHT((-.1, -1.7, z + 2.1))
        box('grey', (-3.4, -2.25, 2.86), (3.4, -1.28, 2.92)); rail([(-3.4, -2.22, 2.92), (3.4, -2.22, 2.92), (3.4, -1.3, 2.92)], 1.05, 1.2, 'yellow', .02)
        for a in (-3.3, 0, 3.3): cbox('grey', (a - .04, -2.24, 0), (a + .04, -2.16, 2.86), .01)
        for k in range(13): box('grey', (-3.4 - .28*(13 - k), -2.2, .22*k + .05), (-3.4 - .28*(12 - k), -1.4, .22*k + .08))
        for q in (-2.22, -1.38): beam('yellow', (-7.05, q, .05), (-3.4, q, 2.9), .04, .20); tube('yellow', (-7.05, q, 1.05), (-3.4, q, 3.95), .02, seg=7); tube('yellow', (-7.05, q, .05), (-7.05, q, 1.05), .02, seg=7)
        cbox('grey', (1.4, -.3, 5.56), (2.4, .5, 6.1), .05); tube('ivory', (-2.6, .6, 5.5), (-2.6, .6, 8.6), .03, .015, 8); sheet('flagb', [[(-2.57 + i*.16, .6 + .07*math.sin(i*1.2 + j*.5), 8.5 - j*.16 - i*.01) for i in range(8)] for j in range(5)])
        with at(0, -1.29): letters_in('blue', 'HARBOUR OFFICE', 0, -.0, 5.44 - .02, .13)
        with at(0, -2.27): cbox('blue', (-2.2, .0, 3.12), (2.2, .03, 3.62), .01); letters('HARBOUR  OFFICE', 0, -.02, 3.37, .36)
        cbox('timber', (.9, -1.62, .42), (2.5, -1.30, .47), .01)
        for a in (1.05, 2.35): cbox('grey', (a - .03, -1.6, 0), (a + .03, -1.32, .42), .01)
        BOX((-3.4, -1.3, 0), (3.4, 1.25, 5.6)); BOX((-7.1, -2.25, 0), (-3.4, -1.35, 1.3)); BOX((.9, -1.65, 0), (2.5, -1.3, .47))
        for a in (-3.3, 0, 3.3): BOX((a - .05, -2.25, 0), (a + .05, -2.15, 2.8))
def weld_place(x, y, turn):
    """A fabrication corner: a steel frame on trestles, plates, the welding set and its cable, gas bottles, screens, a vice bench.
    The welder kneels at the frame's near corner (0, -.62 before the turn), looking to +y."""
    with at(x, y, 0, turn):
        for a in (-1.5, 1.5):
            for s in (-1, 1): beam('orange', (a, .75 + s*.38, 0), (a, .75 + s*.08, .52), .05, .05)
            beam('orange', (a, .35, .54), (a, 1.15, .54), .07, .09)
        for q in (.42, 1.06): girder('rust', (-2.1, q, .72), (2.1, q, .72), .10, .24, .9, .05)
        for a in (-1.9, -.65, .65, 1.9): beam('rust', (a, .42, .72), (a, 1.06, .72), .08, .20)
        cbox('rust', (-.55, .08, 0), (.55, .30, .34), .008); cbox('steel', (-.30, .10, .34), (.30, .26, .352), .003)
        for k in range(4): cbox('rust', (2.6 + k*.06, -.7, .02 + k*.03), (4.0 - k*.05, .5, .045 + k*.03), .004)
        for k in range(5): tube('rust', (2.5, .8 + k*.13, .065), (4.2, .8 + k*.13 + .02, .065), .06, seg=14)
        # the set
        with at(-2.5, -.6, 0, 20):
            cbox('red', (-.30, -.24, .16), (.30, .24, .80), .04); cbox('black', (-.26, -.255, .55), (.26, -.235, .76), .01); tube('plastic', (.08, -.255, .65), (.08, -.285, .65), .04, seg=12); box('signalgreen', (-.15, -.262, .64), (-.12, -.255, .67)); path('black', [(-.25, 0, .8), (-.25, 0, .92), (.25, 0, .92), (.25, 0, .8)], .016, 7)
            for a in (-.25, .25): wheel('rubber', (a*1.3, .16, .12), .12, .05, 'x', 'steel', 16)
        path('black', [(-2.35, -.86, .5), (-2.0, -1.2, .03), (-1.3, -1.0, .02), (-.7, -1.35, .02), (-.1, -1.0, .02), (.25, -.75, .02)], .014, 7); path('black', [(-2.5, -.86, .5), (-2.6, -.9, .03), (-2.3, .1, .02), (-1.9, .38, .50)], .012, 7)
        for k, g in enumerate(('blue', 'red')):
            with at(-3.35 + k*.27, .15): lathe(g, (0, 0, .10), [(.115, 0), (.115, 1.12), (.09, 1.22), (.045, 1.29), (.045, 1.36), (0, 1.37)], 18); lathe('ivory', (0, 0, .10), [(.117, 1.0), (.117, 1.12)], 18, False, False); tube('steel', (0, 0, 1.44), (0, -.12, 1.52), .025, seg=8); tube('steel', (.05, -.10, 1.50), (.05, -.13, 1.50), .035, seg=12)
        path('grey', [(-3.52, .32, .08), (-3.52, .34, 1.25), (-2.90, .34, 1.25), (-2.90, .32, .08)], .018, 7); cbox('grey', (-3.52, -.02, .07), (-2.90, .34, .10), .01); loop('iron', (-3.21, .15, .85), .30, .012, 'z', 16, 5)
        for s, t in ((-1, 12), (1, -14)):                     # the screens, an orange curtain in a tube frame
            with at(s*1.55, 1.9, 0, t):
                path('grey', [(-1.15, 0, 0), (-1.15, 0, 1.95), (1.15, 0, 1.95), (1.15, 0, 0)], .020, 8)
                for a in (-1.15, 1.15): tube('grey', (a, -.3, .02), (a, .3, .02), .018, seg=7)
                sheet('screen', [[(-1.1 + i*.11, .035*math.sin(i*1.35), 1.90 - j*.42) for i in range(21)] for j in range(5)])
                BOX((-1.15, -.05, 0), (1.15, .05, 1.95))
        BOX((-2.1, .35, 0), (2.1, 1.15, .85)); BOX((-3.55, -.05, 0), (-2.9, .36, 1.5)); BOX((-2.85, -.9, 0), (-2.15, -.3, .85)); BOX((2.5, -.7, 0), (4.2, 1.4, .15))
def bench_(x, y, turn):
    """A fitter's bench: he stands at (0, -.55) looking to +y; a vice, a bracket in it, tools, a drawer cabinet, a shadow board."""
    with at(x, y, 0, turn):
        cbox('timber', (-1.1, -.10, .86), (1.1, .62, .93), .01)
        for a in (-1.0, 1.0):
            for q in (-.03, .55): cbox('green', (a - .04, q - .04, 0), (a + .04, q + .04, .86), .01)
        box('green', (-1.0, -.02, .25), (1.0, .56, .28)); cbox('green', (.25, -.08, .42), (.95, .55, .86), .02)
        for k in range(3): cbox('grey', (.28, -.095, .45 + k*.135), (.92, -.08, .57 + k*.135), .006); tube('steel', (.5, -.11, .52 + k*.135), (.7, -.11, .52 + k*.135), .008, seg=6)
        cbox('blue', (-.12, .02, .93), (.12, .24, 1.05), .02); cbox('blue', (-.09, -.10, 1.05), (.09, .0, 1.17), .02); cbox('blue', (-.09, .06, 1.03), (.09, .2, 1.17), .02); tube('steel', (0, -.28, 1.08), (0, -.05, 1.08), .015, seg=10); tube('steel', (-.12, -.27, 1.08), (.12, -.27, 1.08), .008, seg=6); cbox('rust', (-.03, .0, 1.05), (.03, .06, 1.42), .004); cbox('rust', (-.03, .0, 1.38), (.03, .30, 1.43), .004)
        cbox('timber', (-1.1, .62, .93), (1.1, .65, 1.75), .01)
        for k in range(9): a = -.95 + k*.23; tube('steel', (a, .61, 1.2 + .02*(k % 3)), (a, .61, 1.45 + .04*(k % 2)), .010 + .002*(k % 3), seg=6); cbox(('red', 'blue', 'yellow')[k % 3], (a - .018, .59, 1.45), (a + .018, .62, 1.60), .006)
        for k in range(12): tube('steel', (rnd.uniform(-1, -.25), rnd.uniform(.05, .5), .935), (rnd.uniform(-1, -.25), rnd.uniform(.05, .5), .94), .008, seg=6)
        cbox('red', (-.95, .15, .28), (-.35, .45, .55), .02); tube('steel', (-.8, .3, .60), (-.5, .3, .60), .010, seg=6); BOX((-1.1, -.12, 0), (1.1, .66, 1.75))
def boat_ashore(x, y):
    """An 8 m launch on its cradle, half painted: bare grey primer aft, the new red forward; a trestle scaffold, tins, a ladder.
    The painters stand at x + 2.15 and x - 2.15, looking at the hull."""
    with at(x, y, 1.55):
        def hb(q, z): t = max(0.0, min(1.0, (z + .95)/1.75)); st = 4.2 - .8*(1 - t); f = (q + 3.9)/(st + 3.9); return 0.0 if f >= 1 else 1.42*(t**.5)*max(0.0, 1 - (max(0, f - .45)/.55)**2.3)**(1.1 - .3*t)*(.92 + .08*min(1, f*4))
        hull_band('primer', -.95, -.10, 4, -3.9, .3, 0, True, hb, 18); hull_band('red', -.95, -.10, 4, .3, 4.2, 0, False, hb, 20); hull_band('ivory', -.10, .0, 1, -3.9, 4.2, 0, True, hb, 36); hull_band('blue', .0, .80, 3, -3.9, 4.2, 0, True, hb, 36)
        ys = [-3.9 + 8.1*i/36 for i in range(37)]
        for a, b in zip(ys, ys[1:]): quad('deck', (-hb(a, .8), a, .72), (hb(a, .8), a, .72), (hb(b, .8), b, .72), (-hb(b, .8), b, .72), along=(0, 1, 0))
        for s in (-1, 1): path('timber', [(s*(hb(q, .8) + .01), q, .82) for q in ys], .035, 8)
        cbox('ivory', (-.75, -.6, .72), (.75, 1.5, 1.75), .08); cbox('ivory', (-.85, -.8, 1.75), (.85, 1.6, 1.83), .04)
        for s in (-1, 1): box('window', (s*.755 - .008, -.35, 1.2), (s*.755 + .008, 1.2, 1.62))
        box('window', (-.6, 1.49, 1.2), (.6, 1.51, 1.62)); tube('steel', (0, -4.05, -.62), (0, -3.6, -.58), .035, seg=10)
        for k in range(3): q = k*TAU/3 + .4; blob('steel', (.17*math.cos(q), -4.02, -.62 + .17*math.sin(q)), .10, .025, .10, k, 12, 7, .02, -1)
        cbox('primer', (-.03, -4.3, -.9), (.03, -4.05, .1), .01)
    for q in (-2.4, 0, 2.2):
        cbox('timber', (x - 1.2, y + q - .13, 0), (x + 1.2, y + q + .13, .24), .015); cbox('timber', (x - .3, y + q - .13, .24), (x + .3, y + q + .13, .56), .015)
        for s in (-1, 1): beam('orange', (x + s*1.15, y + q, .24), (x + s*.98, y + q, 1.22), .09, .09); cbox('rubber', (x + s*.93 - .1, y + q - .16, 1.14), (x + s*.93 + .1, y + q + .16, 1.28), .02)
    ladder(x - .55, y - 4.35, 0, 2.4, 180, False, 'steel', .4)
    for dx, dy, g in ((1.95, 1.75, 'red'), (2.25, 2.02, 'grey'), (-1.9, -1.4, 'primer'), (-2.2, -1.75, 'ivory')):
        lathe('steel', (x + dx, y + dy, 0), [(.125, 0), (.13, .25), (.136, .26)], 18, True, False); lathe(g, (x + dx, y + dy, 0), [(.12, .22), (0, .221)], 18, False, False); loop('steel', (x + dx, y + dy, .25), .13, .004, 'y', 12, 4, 0, 180)
    sheet('cloth', [[(x + 1.15 + i*.2, y + .3 + j*.4, .012 + .010*math.sin(i*2.2 + j*1.7)) for i in range(8)] for j in range(8)]); sheet('cloth', [[(x - 2.65 + i*.2, y - 2.6 + j*.4, .012 + .010*math.sin(i*1.9 + j*2.1)) for i in range(8)] for j in range(8)])
    BOX((x - 1.25, y - 4.0, 0), (x + 1.25, y + 4.2, 2.4))
def net_place(x, y):
    """The fishermen's corner: nets over a rack and in heaps, floats, stacked pots, fish boxes, a table, dan buoys, an ice bin."""
    for a in (-2.0, 2.0):
        for q in (-1, 1): beam('timber', (x + a, y + q*.55, 0), (x + a, y + q*.05, 1.75), .08, .08)
    tube('timber', (x - 2.4, y, 1.78), (x + 2.4, y, 1.78), .055, seg=12)
    with fine('nets', 80):
        for s in (-1, 1):
            N = [[(x - 2.2 + i*.11 + .05*math.sin(j*.8 + i*.3), y + s*(.06 + .055*j + .05*math.sin(i*.55 + j*.5)), 1.82 - j*.118 + .07*math.sin(i*.45)) for i in range(41)] for j in range(16)]
            for j in range(15):
                for i in range(41):
                    for d in (-1, 1):
                        if (i + j) % 2 == 0 and 0 <= i + d < 41: tube('net', N[j][i], N[j + 1][i + d], .0055, seg=3, caps=False)
            path('rope', N[15], .016, 5)
    for k in range(11): ball('netor', (x - 2.1 + k*.42, y - .16 + .08*math.sin(k), 1.60 - .10*(k % 3)), .075, 12, 7)
    for dx, dy, g, r in ((3.4, -1.6, 'net', 1.0), (3.3, .2, 'netor', .75), (-3.3, -1.7, 'net', .85)):
        blob(g, (x + dx, y + dy, .16), r, r*.8, .46, int(r*9), 26, 12, .30, -.25); path('rope', [(x + dx + r*.8*math.cos(k*.8)*(1 - k*.02), y + dy + r*.62*math.sin(k*.8), .42 + .07*math.sin(k*2.3)) for k in range(18)], .018, 6)
        for k in range(9): q = k*.7; ball('orange', (x + dx + r*.72*math.cos(q), y + dy + r*.56*math.sin(q), .42), .07, 10, 6)
    for i in range(3):
        for k in range(3 - i % 2): pot(x - 3.4 + i*.95, y + 2.1, k*.46)
    for k in range(5): fishbox(x + 1.4, y + 2.2, k*.21, ('pblue', 'ivory')[k % 2], k == 4); fishbox(x + 2.05, y + 2.25, k*.21 if k < 3 else .42, 'pblue', k == 2) if k < 3 else None
    cbox('pblue', (x + 2.9, y + 1.8, .12), (x + 4.1, y + 2.7, .95), .06); cbox('ivory', (x + 2.86, y + 1.76, .95), (x + 4.14, y + 2.74, 1.02), .03)
    for k in range(3):
        q = x - 4.4 + k*.28; tube('timber', (q, y + 1.0 + k*.15, 0), (q + .25, y + 1.0 + k*.15, 2.6), .018, seg=8); ball('orange', (q + .11, y + 1.0 + k*.15, 1.05), .15, 14, 8); sheet('flagr', [[(q + .24 + i*.08, y + 1.0 + k*.15 + .03*math.sin(i*1.6 + k), 2.55 - j*.1) for i in range(5)] for j in range(4)])
    BOX((x - 2.3, y - .6, 0), (x + 2.3, y + .6, 1.8)); BOX((x - 3.9, y + 1.7, 0), (x - 1.0, y + 2.5, 1.4)); BOX((x + 1.1, y + 1.8, 0), (x + 4.15, y + 2.75, 1.05)); BOX((x + 2.6, y - 2.3, 0), (x + 4.3, y + .7, .55)); BOX((x - 4.0, y - 2.3, 0), (x - 2.6, y - 1.1, .5))
def pot(x, y, z):
    """A crab pot: a weighted base, hoops, netting, a rope handle."""
    with at(x, y, z, rnd.uniform(-8, 8)):
        cbox('timber', (-.42, -.28, 0), (.42, .28, .04), .01)
        for a in (-.40, 0, .40): loop('timber', (a, 0, .04), .27, .014, 'x', 12, 6, 0, 180)
        for q in range(0, 181, 30): r = math.radians(q); tube('net', (-.40, .27*math.cos(r), .04 + .27*math.sin(r)), (.40, .27*math.cos(r), .04 + .27*math.sin(r)), .007, seg=4, caps=False)
        for k in range(7): a = -.36 + k*.12; loop('net', (a, 0, .04), .272, .005, 'x', 10, 4, 0, 180)
        path('ropeb', [(-.2, 0, .31), (0, .03, .38), (.2, 0, .31)], .012, 6)
def fuel_quay(x, y):
    """The boats' fuel post by the pontoons: a cabinet, a hose reel, a spill kit, the painted square."""
    cbox('concrete', (x - .8, y - .6, 0), (x + .8, y + .6, .12), .03); cbox('red', (x - .40, y - .28, .12), (x + .40, y + .28, 1.62), .05); cbox('ivory', (x - .41, y - .29, 1.18), (x + .41, y + .29, 1.52), .05); box('window', (x + .402, y - .18, 1.24), (x + .415, y + .18, 1.46)); loop('black', (x + .48, y, .72), .24, .05, 'x', 22, 9); loop('black', (x + .56, y, .72), .22, .05, 'x', 22, 9)
    path('black', [(x + .5, y + .24, .72), (x + .55, y + .32, 1.0), (x + .45, y + .32, 1.15)], .018, 7); cbox('green', (x + .40, y + .27, 1.05), (x + .52, y + .37, 1.28), .02); cbox('yellow', (x - .3, y + .9, 0), (x + .3, y + 1.35, .75), .04); cbox('black', (x - .32, y + .88, .75), (x + .32, y + 1.37, .82), .03)
    BOX((x - .8, y - .6, 0), (x + .8, y + .6, 1.6)); BOX((x - .32, y + .88, 0), (x + .32, y + 1.37, .82))
def reefer_tower(x, y):
    """The cold boxes' sockets on a steel stand."""
    for a in (-1.6, 1.6): cbox('grey', (x + a - .08, y - .08, 0), (x + a + .08, y + .08, 3.4), .02)
    for z in (.7, 1.6, 2.5):
        beam('grey', (x - 1.6, y, z + .5), (x + 1.6, y, z + .5), .08, .12)
        for k in range(4): a = x - 1.2 + k*.8; cbox('ivory', (a - .15, y - .20, z - .10), (a + .15, y - .02, z + .40), .02); tube('red', (a, y - .28, z + .08), (a, y - .20, z + .08), .055, .06, 14); box('signalgreen', (a - .02, y - .205, z + .30), (a + .02, y - .2, z + .34))
    path('black', [(x - 1.2, y - .28, .78), (x - 1.25, y - .5, .3), (x - 1.9, y - .8, .02), (x - 3.1, y - .9, .02)], .022, 7); BOX((x - 1.7, y - .25, 0), (x + 1.7, y + .1, 3.4))
def bin_skip(x, y, turn):
    with at(x, y, 0, turn):
        for s in (-1, 1): quad2('green', (-1.5, s*.85, .15), (1.5, s*.85, .15), (1.9, s*.9, 1.25), (-1.9, s*.9, 1.25)); quad2('green', (s*1.5, -.85, .15), (s*1.5, .85, .15), (s*1.9, .9, 1.25), (s*1.9, -.9, 1.25)); tube('green', (-1.9, s*.9, 1.25), (1.9, s*.9, 1.25), .045, seg=8); tube('green', (s*1.9, -.9, 1.25), (s*1.9, .9, 1.25), .045, seg=8); [beam('green', (a, s*.87, .2), (a*1.2, s*.93, 1.2), .07, .05) for a in (-1, 0, 1)]
        blob('card', (0, 0, .85), 1.5, .72, .34, 8, 18, 8, .5, -.4)
        for k in range(16): a = Vector((rnd.uniform(-1.3, 1.3), rnd.uniform(-.6, .6), 1.0)); b = a + Vector((rnd.uniform(-.7, .7), rnd.uniform(-.3, .3), rnd.uniform(.02, .3))); beam(rnd.choice(('timber', 'timber', 'rust', 'pblue')), a, b, .09, .025)
        BOX((-1.9, -.9, 0), (1.9, .9, 1.25))

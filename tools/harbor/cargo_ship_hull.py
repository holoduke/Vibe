# THE HULL (run by make_cargo_ship.py): lines, shell with its openings, what is fixed to it, and what is under water.
B, KEEL, DECK, FORE, HOLD = 8.2, -4.6, 7.0, 9.4, 2.6          # half beam; heights of the keel, the weather deck, the forecastle, the vehicle deck
KNUCKLE = 4.7
def smooth(a, b, x): t = max(0.0, min(1.0, (x - a)/(b - a))); return t*t*(3 - 2*t)
def keel(x): return KEEL + 4.15*smooth(-29, -49, x)**1.15 + .25*smooth(30, 42, x)
def stem(z): return 41.6 + 2.0*smooth(-4.6, 1.0, z) + 3.85*max(0.0, (z - .2)/10.2)**1.12
def top(x): return DECK + 3.45*smooth(25.6, 30.4, x) + .35*smooth(30, 48, x)
def width(x, z, bilge=True):
    """Half the ship's breadth at x and height z: a full square stern, long parallel sides, a fine entrance that flares."""
    f = smooth(-1.5, KNUCKLE, z) if z < KNUCKLE else 1 + .10*(z - KNUCKLE)/5
    run = 13 + 9*f; s = stem(z)
    if x >= s: return 0.0
    w = B
    if x > run: u = (x - run)/(s - run); w *= max(0.0, 1 - u**(1.75 + .95*f))**(1.06 - .26*min(1, f))
    if x < -36: w *= 1 - .055*smooth(-36, -48, x) - .10*smooth(-36, -48, x)*(1 - smooth(-1.5, 3.5, z))
    if bilge:
        k = keel(x); r = min(2.0, w*.8)
        if z < k + r: t = min(1.0, (k + r - z)/r); w -= r*(1 - math.sqrt(max(0.0, 1 - t*t)))
    return max(0.0, w)
def normal_(x, z, s):
    e = .12; dx = (width(x + e, z) - width(x - e, z))/(2*e); dz = (width(x, z + e) - width(x, z - e))/(2*e)
    return Vector((-dx, s, -dz)).normalized()
DOOR = (7.0, 13.0, HOLD, 6.4)                                # the vehicle door in the port side: x0 x1 z0 z1
XS = sorted(set([-48 + i for i in range(0, 13)] + [-36 + 2*i for i in range(0, 26)] + [7, 13] + [14 + i for i in range(0, 14)] + [28 + .5*i for i in range(0, 41)]))
def shell():
    ZL = [-4.6, -4.45, -4.2, -3.8, -3.2, -2.6, -1.8, -1.0, -.4]            # antifouling, the black boot topping, then grey
    ZU = [.42, 1.2, 1.9, HOLD, 3.4, 4.1, KNUCKLE, 5.2, 5.8, 6.4]
    levels = lambda x: [max(keel(x), z) for z in ZL] + ZU + [6.4 + (top(x) - 6.4)*k for k in (.25, .5, .75, 1)]
    for s in (-1, 1):
        for x0, x1 in zip(XS, XS[1:]):
            L0, L1 = levels(x0), levels(x1)
            for k in range(len(L0) - 1):
                g = 'foul' if k < 8 else 'boot' if k == 8 else 'haze'
                if s > 0 and x0 >= DOOR[0] - .01 and x1 <= DOOR[1] + .01 and L0[k] > DOOR[2] - .01 and L0[k + 1] < DOOR[3] + .01: continue
                q = [(x0, L0[k]), (x1, L1[k]), (x1, L1[k + 1]), (x0, L0[k + 1])]
                def at_(x, z): xx = min(x, stem(z)); return Vector((xx, s*width(xx - 1e-4, z), z))
                P = [at_(*p) for p in q]; N = [normal_(min(p[0], stem(p[1]) - .15), p[1], s) for p in q]; U = [(p.x, -p.z) for p in P]
                if s > 0: P.reverse(); N.reverse(); U.reverse()
                for i in ((0, 1, 2), (0, 2, 3)):
                    if (P[i[1]] - P[i[0]]).cross(P[i[2]] - P[i[0]]).length > 1e-5: tri(g, *[P[j] for j in i], [N[j] for j in i], [U[j] for j in i])
    for x0, x1 in zip(XS, XS[1:]):                        # the flat of the bottom, its rise aft
        a, b = width(x0, keel(x0) + .001), width(min(x1, 41.5), keel(x1) + .001)
        if x0 < 41: quad('foul', (x0, a, keel(x0)), (x1, b, keel(x1)), (x1, -b, keel(x1)), (x0, -a, keel(x0)))
    # the transom, flat, its corners rounded by the last frames; the stem's bar
    Z = [z for z in levels(-48) if z >= keel(-48)]
    for a, b in zip(Z, Z[1:]):
        if b - a > .001: quad('haze' if a > .4 else 'boot' if a > -.45 else 'foul', (-48, width(-48, a), a), (-48, -width(-48, a), a), (-48, -width(-48, b), b), (-48, width(-48, b), b))
    P = [Vector((stem(z) - .01, 0, z)) for z in [-4.0 + .6*i for i in range(25)] + [10.78]]
    for a, b in zip(P, P[1:]): tube('foul' if b.z < -.3 else 'boot' if b.z < .5 else 'haze', a, b, .085, seg=12, caps=False)
    # the bulb: a drop drawn forward under the waterline
    n, m = 22, 20
    def bulb(i, j): t = i/n; a = TAU*j/m; r = math.sin(math.pi*min(1, .10 + .90*t))**.62 if t < 1 else 0; return Vector((38.4 + 8.7*t, 1.12*r*math.sin(a)*(1 if math.cos(a) < 0 else .82), -2.75 + 1.42*r*math.cos(a) + .30*t))
    for i in range(n):
        for j in range(m):
            q = [bulb(i, j), bulb(i, j + 1), bulb(i + 1, j + 1), bulb(i + 1, j)]; c = Vector((0, 0, -2.75 + .30*i/n)); N = [Vector((.12 + (i + d)/n*.5, p.y, p.z - c.z)) for p, d in zip(q, (0, 0, 1, 1))]
            tri('foul', q[0], q[2], q[1], (N[0], N[2], N[1]), [(p.x, p.z) for p in (q[0], q[2], q[1])]); tri('foul', q[0], q[3], q[2], (N[0], N[3], N[2]), [(p.x, p.z) for p in (q[0], q[3], q[2])])
def on_hull(x, z, s, off=.012): w = width(x, z); return Vector((x, s*w, z)) + normal_(x, z, s)*off
def hull_words(g, body, x, z, s, size, bold=.02):
    """Lettering laid on the plating, following its curve; read from outside."""
    def put(P, off=.034 if g == "white" and size > 1 else .02):
        if max((P[i] - P[i - 1]).length for i in range(3)) > .34:
            a, b, c = P; ab, bc, ca = (a + b)/2, (b + c)/2, (c + a)/2
            for t in ((a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)): put(list(t))
            return
        q = [on_hull(x - s*p.x, z + p.y, s, off) for p in P]
        if (q[1] - q[0]).cross(q[2] - q[0]).y*s < 0: q.reverse()
        tri(g, *q)
    for t in text2d(body, bold): put([Vector((u*size, v*size, 0)) for u, v in t])
def marks():
    for s in (-1, 1):
        hull_words('shade', 'L 417', 33.0 - .10*s, 5.42, s, 3.3, .035); hull_words('white', 'L 417', 33.0, 5.50, s, 3.3, .025)
        for x, zz in ((40.0, (4, 8)), (0.0, (4, 9)), (-43.5, (4, 8))):              # draught marks in decimetres above the keel
            for d in range(int((-KEEL - 1.2)*5), int((-KEEL + 1.9)*5)):
                z = KEEL + d*.2 + .05
                if z > keel(x) + .3 and x < stem(z) - .4: hull_words('white', '%d%s' % (d//5, ('M', '2', '4', '6', '8')[d % 5]) if d % 5 == 0 else '%d' % (2*(d % 5)), x, z, s, .13, .01)
        with zone('d160_loadline'):                    # the freeboard disc
            c = [(2.0 + .16*math.cos(i*TAU/28), 1.0 + .16*math.sin(i*TAU/28)) for i in range(29)]
            for a, b in zip(c, c[1:]): tube('white', on_hull(*a, s, .004), on_hull(*b, s, .004), .014, seg=5)
            box('white', (1.76, s*(B - .005), .99), (2.24, s*(B + .012), 1.012))
            for k in range(5): box('white', (1.25, s*(B - .005), .80 + k*.09), (1.48, s*(B + .012), .815 + k*.09))
            box('white', (1.25, s*(B - .005), .80), (1.265, s*(B + .012), 1.18))
    words('shade', 'STANNARD', (-48.012, -.03, 5.17), (0, -1, 0), (0, 0, 1), .92, .03); words('white', 'STANNARD', (-48.02, 0, 5.2), (0, -1, 0), (0, 0, 1), .92, .02)
def shell_fittings():
    for s in (-1, 1):
        # the half-round rubbing strakes, the bilge keels, the sheer's round bar
        X = [x for x in XS if x <= 27]
        for z, r in ((6.92, .09), (1.95, .11)):
            for a, b in zip(X, X[1:]):
                if s > 0 and z < 3 and DOOR[0] - .6 < (a + b)/2 < DOOR[1] + .6: continue
                tube('haze2', on_hull(a, z, s, 0), on_hull(b, z, s, 0), r, seg=8, caps=a in (-48, 13, 14))
        for a, b in zip([-24 + 2*i for i in range(21)], [-22 + 2*i for i in range(20)]):
            p, q = [Vector((x, s*(width(x, -3.95) - .02), -3.95)) for x in (a, b)]; o = Vector((0, s*.42, -.42)); quad2('foul', p, q, q + o, p + o)
        F = [x for x in XS if x >= 26]
        for a, b in zip(F, F[1:]): tube('haze2', (min(a, stem(top(a)) - .02), s*width(min(a, stem(top(a)) - .02), top(a)), top(a)), (min(b, stem(top(b)) - .02), s*width(min(b, stem(top(b)) - .02), top(b)), top(b)), .065, seg=8, caps=False)
        # hawse: a doubled plate, the pipe's lip, the anchor home in it
        x, z = 40.6, 6.9; c = on_hull(x, z, s, 0); n = normal_(x, z, s); turn = math.degrees(math.atan2(n.y, n.x)) + 90
        for r, d in ((.72, .03), (.46, .10)): tube('haze2', c - n*.1, c + n*d, r, r*.94, 28)
        tube('black', c, c + n*.106, .33, seg=22)
        with at(c.x, c.y, c.z): pass
        anchor('dark2', c.x + n.x*.1, c.y + n.y*.1, c.z + .05, turn)
        with zone('d170_shell'):
            # scuppers with their streaks' lips, overboard valves, sea chests' gratings, zinc blocks, pilot ladder marks
            for x in range(-44, 27, 7): p = on_hull(x, 6.55, s, 0); n = normal_(x, 6.55, s); tube('haze2', p, p + n*.07, .085, .10, 12); tube('black', p, p + n*.074, .06, seg=10)
            for x, z in ((-31, 1.1), (-29.5, .9), (-27.5, 1.3), (-12, 1.0), (4, .9), (18, 1.2)): p = on_hull(x, z, s, 0); tube('haze2', p, p + Vector((0, s*.05, 0)), .12, seg=14); tube('black', p, p + Vector((0, s*.054, 0)), .08, seg=12)
            for x in (-30, -22, -14, -6, 2, 10, 18):
                if width(x, -2.2) > 5: cbox('steel', (x - .22, s*(width(x, -2.2) - .02), -2.25), (x + .22, s*(width(x, -2.2) + .05), -2.12), .02)
            for x, z in ((38.6, 1.6), (-41, 1.6)):                       # the bow thruster's and the propellers' signs
                loop('white', on_hull(x, z, s, .01), .30, .018, 'y', 24, 5)
                for k in range(3): a = k*TAU/3 + .5; q = on_hull(x, z, s, .012); beam('white', q, q + Vector((.26*math.cos(a), 0, .26*math.sin(a))), .02, .11, .002)
            for x in range(-46, 27, 8):                             # weld-on steps and pad eyes under the deck edge
                p = on_hull(x, 6.2, s, 0); loop('haze2', p + Vector((0, s*.05, -.06)), .055, .014, 'x', 10, 5)
        # the pilot station's ladder rungs, let into the side
        for k in range(18): p = on_hull(-13.0, .5 + k*.33, s, .02); box('black', (-13.24, p.y - .012, p.z), (-12.76, p.y + .012, p.z + .16)); tube('white', (-13.24, p.y + s*.03, p.z + .02), (-12.76, p.y + s*.03, p.z + .02), .016, seg=6)
        # the propellers, their shafts and brackets, the rudders
        y = s*3.4
        tube('foul', (-31, y, -3.4), (-40.6, y, -3.0), .30, .22, 16); tube('brass', (-40.6, y, -3.0), (-42.0, y, -2.95), .26, .10, 16); beam('foul', (-39.6, y, -3.0), (-39.2, y*.7, -1.4), .10, .5); beam('foul', (-39.6, y, -3.0), (-39.2, y*1.25, -1.4), .10, .5)
        for k in range(5):
            a = k*TAU/5; P = [[(-41.1 + (r/1.35)*.05 + t*.42*math.cos(.5 + r*.5), y + r*math.cos(a + t*.55*(1.2 - r*.4)), -2.98 + r*math.sin(a + t*.55*(1.2 - r*.4))) for t in (-.5, -.2, .1, .4)] for r in (.22, .55, .9, 1.2, 1.38)]; sheet('brass', P)
        cbox('foul', (-45.4, y - .13, -4.0), (-43.3, y + .13, -1.0), .09); tube('foul', (-44.2, y, -1.1), (-44.2, y, -.3), .16, seg=12)
    # colliders: the side in short lengths as it curves, the transom; a step below the deck they are solid
    X = [-48, -44, -40, -36, -28, -18, -8, 2, 7, 13, 20] + [20 + 2*i for i in range(1, 14)]
    for a, b in zip(X, X[1:]):
        for s in (-1, 1):
            lo = min(width(a, 3.0), width(min(b, stem(3.0) - .1), 3.0)); w = min(width(a, 6.6), width(min(b, stem(6.6) - .05), 6.6)); door = s > 0 and a == 7
            if lo > .5: BOX((a, s*(max(0, lo - .55)), KEEL + .4), (b, s*lo, HOLD))
            if w > .5 and not door: BOX((a, s*max(0, w - .5), HOLD), (b, s*w, DECK - .1))
            if door: BOX((a, s*(B - .3), 6.4), (b, s*B, DECK - .1))
            if a >= 26: t = min(width(a, 9.6), width(min(b, stem(9.6) - .02), 9.6)); BOX((a, s*max(0, t - .3), DECK - .1), (b, s*(t + .08), top((a + b)/2)))
    BOX((-48, -7.7, 0), (-47.6, 7.7, DECK - .1)); BOX((44.5, -.8, 5), (46.6, .8, 10.4))
def ramp():
    """The vehicle door in the port side: hinged at its sill, a plate with cleats inside and stiffeners outside. Modelled
    LYING OUT, level, its hinge at the origin and its tip at +y; the game folds it up (cargo_ship.h ramp)."""
    with zone('ramp'):
        L, w = 3.74, 2.96
        cbox('nonskid', (-w, .02, -.05), (w, L, .0), .01, along=(1, 0, 0)); cbox('haze', (-w, .02, -.17), (w, L, -.05), .02)
        for x in range(-2, 3): cbox('haze2', (x*1.28 - .05, .05, -.27), (x*1.28 + .05, L - .10, -.15), .02)
        for y in (.9, 1.9, 2.9): cbox('haze2', (-w + .05, y - .04, -.25), (w - .05, y + .04, -.15), .02)
        for i in range(12): box('dark2', (-w + .25, .30 + i*.29, 0), (w - .25, .335 + i*.29, .022))
        for s in (-1, 1): box('yellow', (s*(w - .14) - .05, .1, .001), (s*(w - .14) + .05, L - .05, .005)); tube('steel', (s*(w - .3), 3.3, 0), (s*(w - .3), 3.3, .06), .07, seg=12)
        for i in range(9): beam('dark2', (-w + .35 + i*.66, L - .01, -.05), (-w + .35 + i*.66, L + .05, -.10), .34, .03, .004)
        for i in range(8): tube('steel', (-w + .3 + i*.75, 0, -.06), (-w + .7 + i*.75, 0, -.06), .055, seg=12)
def door_frame():
    a, b, c, d = DOOR
    for x in (a, b):
        s = 1 if x == b else -1
        cbox('haze', (x - (.0 if s > 0 else .30), B - .55, c), (x + (.30 if s > 0 else .0), B - .02, d + .25), .02)
        for k in range(12): box('yellow' if k % 2 else 'black', (x + s*.012 - .012, B - .5, c + k*.317), (x + s*.012 + .012, B - .02, c + k*.317 + .317))
    quad('haze', (a, B - .55, d), (a, B, d), (b, B, d), (b, B - .55, d)); cbox('haze', (a - .3, B - .55, d), (b + .3, B - .02, d + .25), .02)
    quad('haze', (a, B, c), (b, B, c), (b, B - .55, c), (a, B - .55, c)); box('rubber', (a + .02, B - .10, d - .06), (b - .02, B - .02, d))
    for x in (a + .5, b - .5): tube('steel', (x, B - .35, d - .1), (x, B - .35, d + .2), .10, seg=14)

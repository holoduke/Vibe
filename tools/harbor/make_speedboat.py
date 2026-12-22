# blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_speedboat.py
# THE SPEEDBOAT (2026-12-22): a 6.9 m open runabout with twin outboards -> assets/boats/speedboat.mesh.
# Blender: X right, Y AHEAD, Z up, the origin on the waterline (engine/speedboat.h: x right, y up, -z ahead).
# Zones (engine/vk_engine/vehicles/speedboat.cpp): hull, motorL/R (each turns at its mount), propL/R (on their shafts), wheel,
# lever (the throttle), d40_fine (small parts, drawn within 40 m).
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
out = ROOT/'assets/boats'; out.mkdir(parents=True, exist_ok=True)

def mix(a, b, t): return a + (b - a)*t
def ease(t): t = max(0.0, min(1.0, t)); return t*t*(3 - 2*t)

# ---- the hull's lines: along it (y) the keel, the chine, the knuckle and the sheer
def lines(y):
    t = (y + 3.45)/6.9                        # 0 the transom .. 1 the stem
    f = max(0.0, (t - .42)/.58)               # how far into the bow
    full = (1 - f**2.35)
    sheer = 1.18*full*mix(.955, 1, ease(t*3))
    chine = 1.0*max(0.0, 1 - f**1.75)*mix(.97, 1, ease(t*3))
    knuck = mix(chine, sheer, .72) + .02*full
    zs = .60 + .30*ease(f*1.05)*f + .02*math.cos(t*3)
    zk = -.42 + .06*f + .92*max(0, (f - .60)/.40)**2.1
    zc = -.13 + .16*f + .55*f**3
    zn = mix(zc, zs, .60)
    return (0.0, zk), (chine, min(zc, zs - .05)), (max(knuck, .0), zn), (sheer, zs)
YS = [-3.45 + 6.9*(1 - (1 - i/54.0)**1.22) for i in range(55)]

def strip(g, a, b, flip=False, uvz=1.0):
    """a, b: two lines along the boat (lists of points). Shaded round along it, creased at both edges."""
    a = [Vector(p) for p in a]; b = [Vector(p) for p in b]
    n = []
    for i in range(len(a)):
        i0, i1 = max(i - 1, 0), min(i + 1, len(a) - 1)
        al = (a[i1] - a[i0]) + (b[i1] - b[i0]); ac = b[i] - a[i]
        if ac.length < 1e-5: ac = b[max(i - 1, 0)] - a[max(i - 1, 0)]
        v = al.cross(ac); v = v.normalized() if v.length > 1e-9 else Vector((0, 0, 1))
        n.append(-v if flip else v)
    for i in range(len(a) - 1):
        q = [a[i], a[i + 1], b[i + 1], b[i]]; m = [n[i], n[i + 1], n[i + 1], n[i]]
        if flip: q.reverse(); m.reverse()
        quad(g, *q, along=(0, 1, 0), n=m)

def sm(g, fn, ys, flip): strip(g, [fn(y)[0] for y in ys], [fn(y)[1] for y in ys], flip)

with zone('hull'):
    for s in (-1, 1):
        fl = s > 0
        P = lambda q, y, dx=0.0, dz=0.0: (s*max(q[0] + dx, 0.0), y, q[1] + dz)
        # the bottom in four strakes, each with its spray rail
        for j in range(4):
            u0, u1 = j/4, (j + 1)/4
            def B(y, u):
                k, c, _, _ = lines(y)
                return (s*mix(k[0], c[0], u), y, mix(k[1], c[1], u) - .012*math.sin(math.pi*u))
            strip('bottom', [B(y, u0) for y in YS], [B(y, u1) for y in YS], not fl)
            if j < 3:
                ys = [y for y in YS if y < 2.35]
                r = [B(y, u1) for y in ys]
                strip('bottom', [(p[0], p[1], p[2]) for p in r], [(p[0] + s*.035, p[1], p[2] - .022) for p in r], not fl)
                strip('bottom', [(p[0] + s*.035, p[1], p[2] - .022) for p in r], [(p[0] + s*.036, p[1], p[2] + .008) for p in r], not fl)
        C = [lines(y)[1] for y in YS]; K = [lines(y)[2] for y in YS]; S = [lines(y)[3] for y in YS]
        ln = lambda L, dx=0, dz=0: [P(q, y, dx, dz) for q, y in zip(L, YS)]
        # the chine flat, the boot stripe, the lower side, the accent, the upper side
        strip('gel', ln(C), ln(C, .035, .004), not fl)
        def M(u, dx=0.0): return [(s*max(mix(c[0] + .035, k[0], u) + dx, 0), y, mix(c[1] + .004, k[1], u)) for c, k, y in zip(C, K, YS)]
        strip('trim', M(0), M(.14), not fl)
        strip('paint', M(.14), M(1), not fl)
        def U(u): return [(s*max(mix(k[0], q[0], u), 0), y, mix(k[1], q[1], u)) for k, q, y in zip(K, S, YS)]
        strip('accent', U(0), U(.16), not fl)
        strip('gel', U(.16), U(1), not fl)
        # the rubbing strake: a rubber D with a steel band on it
        for g, dx, r in (('rubber', .006, .036), ('steel', .038, .012)):
            pts = [P(q, y, dx, -.035) for q, y in zip(S, YS)]
            for a, b in zip(pts, pts[1:]): tube(g, a, b, r, seg=10, caps=False)
        # the side deck: the sheer in to the coaming, rolled over its edge
        def coam(y):                                  # half the cockpit's width
            return min(.86, max(0.0, lines(y)[3][0] - .24)) if y < .55 else max(0.0, min(.80, lines(y)[3][0] - .25))
        yc = [y for y in YS if y <= .62]
        def D(y, u):
            q = lines(y)[3]
            return (s*mix(q[0], coam(y), u), y, q[1] + .055*math.sin(u*math.pi/2))
        for u0, u1 in ((0, .3), (.3, .65), (.65, 1)):
            strip('gel', [D(y, u0) for y in yc], [D(y, u1) for y in yc], not fl)
        strip('vinyl', [D(y, 1) for y in yc], [(D(y, 1)[0] - s*.06, y, D(y, 1)[2] - .035) for y in yc], not fl)
        strip('vinyl', [(D(y, 1)[0] - s*.06, y, D(y, 1)[2] - .035) for y in yc], [(D(y, 1)[0] - s*.055, y, .36) for y in yc], not fl)
        strip('gel', [(D(y, 1)[0] - s*.055, y, .36) for y in yc], [(s*.76, y, -.02) for y in yc], not fl)
        # the foredeck, crowned
        yf = [y for y in YS if y >= .56]
        def F(y, u):
            q = lines(y)[3]
            return (s*q[0]*(1 - u), y, q[1] + .055*math.sin(min(1, u*1.6)*math.pi/2) + .09*math.sin(u*math.pi/2)*min(1, (3.45 - y)/1.2))
        for j in range(8): strip('gel', [F(y, j/8) for y in yf], [F(y, (j + 1)/8) for y in yf], not fl)
        # non-slip panels on it
        yn = [y for y in yf if .95 < y < 2.55]
        for j in (2, 3, 4): strip('grip', [(F(y, j/8 + .02)[0], y, F(y, j/8 + .02)[2] + .004) for y in yn], [(F(y, (j + 1)/8)[0], y, F(y, (j + 1)/8)[2] + .004) for y in yn], not fl)
        # the transom
        k, c, kn, sh = lines(YS[0]); y = YS[0]
        poly = [(0, y, k[1]), (s*c[0], y, c[1]), (s*(c[0] + .035), y, c[1] + .004), (s*kn[0], y, kn[1]), (s*sh[0], y, sh[1])]
        for a, b in zip(poly, poly[1:]): (tri('gel', (0, y, .3), a, b) if s > 0 else tri('gel', (0, y, .3), b, a))
        a, b = poly[-1], (0, y, sh[1]); (tri('gel', (0, y, .3), a, b) if s > 0 else tri('gel', (0, y, .3), b, a))
        # the trim tabs
        cbox('steel', (s*.50, y - .28, -.24), (s*.88, y, -.225), .004)
        tube('steel', (s*.69, y - .20, -.22), (s*.69, y - .01, .02), .016, seg=8)
    # the sole: teak planks with dark caulking, the inner transom, the bulkhead under the foredeck
    for j in range(15):
        x = -.76 + j*.1014
        cbox('teak', (x + .004, -2.62, -.05), (x + .0975, .60, -.02), .004, along=(0, 1, 0))
    box('trim', (-.77, -2.64, -.07), (.77, .60, -.035))
    quad('gel', (.80, .60, -.05), (-.80, .60, -.05), (-.80, .60, .70), (.80, .60, .70))
    cbox('gel', (-.92, -3.44, .36), (.92, -2.98, .655), .04)            # the engine well's deck
    cbox('gel', (-.90, -3.0, -.04), (.90, -2.90, .62), .03)
    cbox('teak', (-.86, -3.40, .656), (.86, -3.02, .672), .006, along=(1, 0, 0))
    # the aft bench: a base, six stitched cushions and their backs
    cbox('gel', (-.78, -2.90, -.04), (.78, -2.38, .22), .03)
    def cushion(g, lo, hi, n, axis=0):
        """A padded panel in n rolls, piping round it."""
        a = [mix(lo[axis], hi[axis], i/n) for i in range(n + 1)]
        for i in range(n):
            l, h = list(lo), list(hi); l[axis], h[axis] = a[i] + .003, a[i + 1] - .003
            cbox(g, l, h, .028)
    for i in range(3):
        x = -.77 + i*.5167
        cushion('vinyl', (x, -2.88, .22), (x + .505, -2.36, .335), 4)
        with at(0, -2.87, .34):
            cushion('vinyl', (x, -.10, 0), (x + .505, .02, .40), 4)
        cbox('accent', (x + .01, -2.855, .66), (x + .495, -2.84, .71), .006)
    # two bolster seats at the helm and beside it
    for x in (-.36, .36):
        tube('steel', (x, -.42, -.02), (x, -.42, .36), .05, seg=18); tube('steel', (x, -.42, -.02), (x, -.42, .01), .15, seg=22)
        cbox('trim', (x - .24, -.62, .36), (x + .24, -.16, .40), .015)
        cushion('vinyl', (x - .235, -.60, .40), (x + .235, -.13, .53), 4)
        for s in (-1, 1): cbox('accentvinyl', (x + s*.26 - .035, -.60, .42), (x + s*.26 + .035, -.16, .60), .03)
        with at(x, -.62, .50):
            for i in range(4): cbox('vinyl', (-.235 + i*.1175 + .003, -.055 - .0*i, 0), (-.235 + (i + 1)*.1175 - .003, .055, .52), .03)
            for s in (-1, 1): cbox('accentvinyl', (s*.262 - .034, -.05, .02), (s*.262 + .034, .10, .46), .03)
            cbox('accentvinyl', (-.17, -.045, .53), (.17, .05, .68), .035)
            cbox('trim', (-.24, -.075, .02), (.24, -.05, .50), .012)
    # the console: a raked dash, a hood, dials and switches
    def wedge(g, x0, x1, prof):
        n = len(prof)
        for i in range(n):
            (y0, z0), (y1, z1) = prof[i], prof[(i + 1) % n]
            quad(g, (x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1))
        cy = sum(p[0] for p in prof)/n; cz = sum(p[1] for p in prof)/n
        for i in range(n):
            (y0, z0), (y1, z1) = prof[i], prof[(i + 1) % n]
            tri(g, (x1, cy, cz), (x1, y0, z0), (x1, y1, z1)) if False else None
            tri(g, (x0, cy, cz), (x0, y0, z0), (x0, y1, z1)); tri(g, (x1, cy, cz), (x1, y1, z1), (x1, y0, z0))
    dash = [(.20, .42), (.15, .84), (.31, 1.02), (.66, 1.03), (.90, .82), (.90, .42)]
    dash = dash[::-1]
    wedge('gel', -.82, -.08, dash); wedge('gel', .06, .82, dash)
    wedge('trim', .10, .64, [(.30, 1.035), (.145, .86), (.138, .87), (.20, 1.06), (.40, 1.07)][::-1])
    # the screen: a curved band of glass in a steel frame
    N = 28
    def scr(i, h):
        a = math.pi*(i/N); x = -.93*math.cos(a)*(1 - .10*h); yy = .42 + .60*math.sin(a)**.8 - .26*h
        return (x, yy, .69 + .16*math.sin(a) + .40*h*(.55 + .45*math.sin(a)))
    for i in range(N):
        a, b, c, d = scr(i, 0), scr(i + 1, 0), scr(i + 1, 1), scr(i, 1)
        quad2('glass', a, b, c, d)
        tube('steel', a, b, .014, seg=8, caps=False); tube('steel', d, c, .016, seg=8, caps=False)
    for i in (0, 9, 19, N): tube('steel', scr(i, 0), scr(i, 1), .015, seg=8)
    # the ski arch with its lamp
    arch = [(-1.0, -1.75, .62), (-.99, -1.72, 1.2), (-.86, -1.70, 1.62), (-.60, -1.69, 1.80), (0, -1.69, 1.86), (.60, -1.69, 1.80), (.86, -1.70, 1.62), (.99, -1.72, 1.2), (1.0, -1.75, .62)]
    def curve(p, n=6):
        p = [Vector(q) for q in p]; o = []
        for i in range(len(p) - 1):
            a, b, c, d = p[max(i - 1, 0)], p[i], p[i + 1], p[min(i + 2, len(p) - 1)]
            for k in range(n):
                t = k/n; o.append(.5*((2*b) + (c - a)*t + (2*a - 5*b + 4*c - d)*t*t + (3*b - a - 3*c + d)*t**3))
        return o + [p[-1]]
    def pipe(g, pts, r, seg=12):
        pts = [Vector(q) for q in pts]
        for a, b in zip(pts, pts[1:]): tube(g, a, b, r, seg=seg, caps=True)
    pipe('steel', curve(arch), .028); pipe('steel', [Vector(p) + Vector((-.05*p[0], .22, -.06*ease((p[2] - .62)/.6))) for p in curve(arch)], .022)
    for s in (-1, 1):
        tube('steel', (s*1.0, -1.75, .60), (s*1.0, -1.75, .63), .06, seg=16)
        # the bow rail on its stanchions
        rail = [(s*(lines(y)[3][0]*.86), y, lines(y)[3][1] + .33 - .10*ease((1.5 - y)/.6)) for y in (.95, 1.3, 1.8, 2.3, 2.75, 3.08)]
        rail = [(rail[0][0], .86, lines(.86)[3][1] + .06)] + rail
        pipe('steel', curve(rail), .0145, 10)
        if s > 0: pipe("steel", curve([(-rail[-1][0], rail[-1][1], rail[-1][2]), (0, 3.30, rail[-1][2] + .02), rail[-1]], 8), .0145, 10)
        for y in (1.55, 2.15, 2.70): tube('steel', (s*lines(y)[3][0]*.86, y, lines(y)[3][1] + .05), (s*lines(y)[3][0]*.86, y, lines(y)[3][1] + .31), .011, seg=8)
        # the navigation lamps and the cleats
        cbox("navgreen" if s > 0 else "navred", (s*.34 - .05, 2.72, lines(2.76)[3][1] + .05), (s*.34 + .05, 2.82, lines(2.76)[3][1] + .10), .014)
        for y in (2.55, .10, -2.75):
            x, z = s*(lines(y)[3][0] - .10), lines(y)[3][1] + .03
            for d in (-.035, .035): tube('steel', (x, y + d, z), (x, y + d, z + .045), .012, seg=8)
            pipe('steel', curve([(x, y - .11, z + .058), (x, y - .05, z + .047), (x, y + .05, z + .047), (x, y + .11, z + .058)], 3), .011, 8)
        # fenders on their lanyards: a zone of their own, taken in when she is under way
        with zone("fender"):
            for y in (-1.9, .3):
                x = s*(lines(y)[3][0] + .13)
                lathe("fender", (x, y, .02), [(.02, 0), (.07, .02), (.095, .07), (.10, .20), (.10, .36), (.085, .44), (.04, .49), (.02, .54)], 18)
                pipe("rope", [(x, y, .55), (s*(lines(y)[3][0] + .02), y, .64), (s*(lines(y)[3][0] - .08), y, .665)], .008, 6)
        # the boarding ladder, the swim platforms beside the engines
        cbox('gel', (s*.62, -3.86, .02), (s*1.06, -3.42, .07), .02); cbox('teak', (s*.65, -3.83, .071), (s*1.03, -3.46, .083), .005, along=(0, 1, 0))
    tube('steel', (0, -1.69, 1.86), (0, -1.69, 2.02), .012, seg=8); tube('navwhite', (0, -1.69, 2.02), (0, -1.69, 2.085), .026, seg=14)
    for s in (-1, 1): tube('trim', (s*.42, -1.60, 1.70), (s*.42, -1.46, 1.70), .062, seg=20); tube('lamp', (s*.42, -1.46, 1.70), (s*.42, -1.452, 1.70), .052, seg=20)
    # the anchor locker, the bow eye, the towing eye, the fuel filler
    cbox('gel', (-.17, 2.60, .985), (.17, 2.92, 1.012), .012); cbox('steel', (-.03, 2.62, 1.012), (.03, 2.66, 1.02), .004)
    pipe('steel', curve([(0, 3.36, .52), (0, 3.52, .50), (0, 3.53, .44), (0, 3.40, .40)], 5), .013, 8)
    tube('steel', (1.02, -2.45, .655), (1.02, -2.45, .672), .042, seg=18)
with zone('d40_fine'):
    # the dials on the dash: bezel, face with its marks, needle; the plotter; two rows of switches
    nrm = Vector((0, -.747, .665)); up = Vector((0, .665, .747))
    def on(x, h, lift): return Vector((x, .15 + .16*h, .84 + .18*h)) + nrm*lift
    for x, r in ((.22, .050), (.36, .066), (.50, .050)):
        c = on(x, .58, .012)
        tube('steel', c, c + nrm*.012, r + .008, r + .003, seg=28); tube('dial', c + nrm*.0121, c + nrm*.013, r, seg=28)
        for k in range(11):
            a = math.radians(220 - 26*k); d = Vector((1, 0, 0))*math.cos(a) + up*math.sin(a)
            tube('mark', c + nrm*.0135 + d*r*.74, c + nrm*.0135 + d*r*.92, .0016, seg=5)
        a = math.radians(150); d = Vector((1, 0, 0))*math.cos(a) + up*math.sin(a)
        tube('needle', c + nrm*.015 - d*r*.15, c + nrm*.015 + d*r*.8, .002, .0008, seg=6); tube('trim', c + nrm*.013, c + nrm*.018, .006, seg=10)
    q = [on(-.62, .16, .008), on(-.28, .16, .008), on(-.28, .92, .008), on(-.62, .92, .008)]
    quad('screen', *q)
    for a, b in zip(q, q[1:] + q[:1]): tube('trim', a, b, .010, seg=8)
    for i in range(6):
        c = on(.62 + .025*(i % 2), .12 + .28*(i//2), 0); cbox('trim', c - Vector((.009, .008, .008)), c + Vector((.009, .008, .014)), .003)
        tube('steel', c + nrm*.008, c + nrm*.028 + up*.006, .003, seg=6)
    # drink holders, speakers, screw heads along the strake, a coiled line and a fire extinguisher
    for x in (-.12, .0): pass
    for s in (-1, 1):
        for y in (-1.4, -.2):
            x = s*.795; c = Vector((x, y, .20)); d = Vector((-s, 0, .12)).normalized()
            tube('trim', c, c + d*.012, .082, seg=26); tube('grille', c + d*.0121, c + d*.014, .068, seg=26)
            for k in range(4):
                pts = [c + d*.016 + (Vector((0, math.cos(a), math.sin(a)))*(.015 + .014*k)) for a in [TAU*j/18 for j in range(19)]]
                pipe('trim', pts, .0018, 4)
        for y in YS[2:-6:2]:
            x, z = lines(y)[3]; tube('steel', (s*(x + .048), y, z - .035), (s*(x + .054), y, z - .035), .005, seg=6)
        lathe('trim', (s*.80, -2.55, .655), [(.045, .0), (.045, .012), (.036, .014), (.034, -.08)], 20, True, False)
    for k in range(5):
        r = .13 - .012*k
        pipe('rope', [(-.45 + r*math.cos(a), 1.9 + r*math.sin(a), 1.02 + .02*k) for a in [TAU*j/20 for j in range(21)]], .010, 6)
    lathe('red', (-.70, .48, .0), [(.055, 0), (.055, .30), (.03, .345), (.02, .37)], 18); cbox('trim', (-.735, .455, .37), (-.665, .505, .40), .006)
    for x in (-.36, .36):                              # piping on the seats, the stitches
        for z in (.62, .80):
            for i in range(12): cbox('mark', (x - .215 + i*.037, -.563, z), (x - .200 + i*.037, -.560, z + .003), .0005)
with zone('wheel'):
    tilt = .62; ax = Vector((0, -math.cos(tilt), math.sin(tilt))); hub = Vector((.36, .17, 1.12))
    u = Vector((1, 0, 0)); v = ax.cross(u).normalized()
    R = .185
    pts = [hub + (u*math.cos(a) + v*math.sin(a))*R for a in [TAU*j/40 for j in range(41)]]
    pipe('trim', pts, .0155, 12)
    for j in range(3):
        a = math.radians(90 + 120*j); d = u*math.cos(a) + v*math.sin(a)
        beam('steel', hub + d*.03 - ax*.012, hub + d*(R - .008), .034, .006, .002)
    tube('trim', hub - ax*.03, hub + ax*.012, .042, .036, seg=22); tube('accent', hub + ax*.0121, hub + ax*.014, .024, seg=22)
    tube('steel', hub - ax*.17, hub - ax*.02, .02, seg=14)
with zone('lever'):
    p = Vector((.735, .06, .72))
    tube('steel', p, p + Vector((0, .01, .15)), .010, seg=10); cbox('trim', p + Vector((-.045, -.012, .14)), p + Vector((.03, .032, .172)), .012)
with zone('hull'):
    cbox('trim', (.66, -.04, .62), (.80, .17, .735), .02)          # the lever's box
# ---- the outboards: a loft of rounded rectangles for the cowl, the leg, the cavitation plate, the propeller
def outboard(side, x):
    def rrect(w, l, z, y, n=28, p=3.2):
        o = []
        for i in range(n):
            a = TAU*i/n; c, s = math.cos(a), math.sin(a)
            o.append(Vector((w*math.copysign(abs(c)**(2/p), c), y + l*math.copysign(abs(s)**(2/p), s), z)))
        return o
    def loft(g, rings, x, cap0=True, cap1=True):
        R = [[q + Vector((x, 0, 0)) for q in r] for r in rings]; n = len(R[0])
        def nor(j, i):
            a = R[j][(i + 1) % n] - R[j][(i - 1) % n]; b = R[min(j + 1, len(R) - 1)][i] - R[max(j - 1, 0)][i]
            v = a.cross(b); return v.normalized() if v.length > 1e-9 else Vector((0, 0, 1))
        for j in range(len(R) - 1):
            for i in range(n):
                k = (i + 1) % n
                quad(g, R[j][i], R[j][k], R[j + 1][k], R[j + 1][i], n=(nor(j, i), nor(j, k), nor(j + 1, k), nor(j + 1, i)))
        for r, up, on_ in ((R[0], -1, cap0), (R[-1], 1, cap1)):
            if on_:
                c = sum(r, Vector((0, 0, 0)))/n
                for i in range(n):
                    a, b = r[i], r[(i + 1) % n]
                    tri(g, c, a, b) if up > 0 else tri(g, c, b, a)
    Y = -3.80
    with zone('mount'):
        # Fixed transom clamp and loom. The pin under each cowl is its own steering axis.
        cbox('trim', (x - .12, Y + .20, .02), (x + .12, Y + .36, .50), .03)
        tube('steel', (x, -3.60, .12), (x, -3.60, .52), .052, seg=16)
        pipe('rubber', curve([(x, -3.60, .46), (x*.8, Y + .46, .60), (x*.5, Y + .60, .60), (x*.4, Y + .80, .50)], 6), .024, 10)
    with zone('motor' + side):
        loft('cowl', [rrect(.17, .27, .52, Y), rrect(.205, .33, .56, Y), rrect(.212, .345, .72, Y - .01), rrect(.208, .335, .90, Y - .02), rrect(.19, .30, 1.04, Y - .03), rrect(.15, .24, 1.12, Y - .035), rrect(.08, .14, 1.155, Y - .04)], x)
        loft('accent', [rrect(.2135, .3465, .70, Y - .009), rrect(.2140, .3470, .735, Y - .01), rrect(.2132, .3455, .77, Y - .012)], x, False, False)
        for s in (-1, 1):
            for k in range(5): cbox('trim', (x + s*.20 - .012, Y - .27 + .03*k, .86 + .012*k), (x + s*.20 + .012, Y - .252 + .03*k, .985), .003)
        loft('leg', [rrect(.036, .13, -.49, Y - .02, p=2.2), rrect(.055, .16, -.20, Y, p=2.2), rrect(.08, .17, .10, Y + .02, p=2.4), rrect(.14, .23, .40, Y, p=2.8), rrect(.17, .27, .53, Y)], x)
        cbox('leg', (x - .13, Y - .30, -.235), (x + .13, Y + .10, -.222), .004)
        # Rear intake with raised louvres makes the steering visible from the chase view.
        for i in range(4):
            cbox('trim', (x - .116, Y - .360 + .002*i, .81 + .024*i),
                         (x + .116, Y - .321, .823 + .024*i), .004)
        g = Vector((x, Y + .05, -.50))                      # the gear case and the skeg
        rr = [(.0, .20), (.03, .19), (.055, .12), (.062, .02), (.058, -.12), (.045, -.22)]
        for (r0, y0), (r1, y1) in zip(rr, rr[1:]): tube('leg', g + Vector((0, y0, 0)), g + Vector((0, y1, 0)), max(r0, .001), r1, seg=18, caps=False)
        loft('leg', [rrect(.006, .06, -.74, Y - .07, p=2), rrect(.012, .12, -.55, Y - .01, p=2)], x)
    with zone('prop' + side):
        # Mirrored pitch for counter-rotation. Both hubs lie at z=4.025 in game space.
        h = Vector((x, -4.025, -.50))
        def axial(y): return h + Vector((0, y, 0))
        tube('steel', axial(.055), axial(-.055), .046, .038, seg=20)
        tube('steel', axial(-.055), axial(-.073), .023, .017, seg=6)
        hand = 1 if x > 0 else -1
        for b in range(3):
            def blade(t, u):
                r = .037 + .128*t
                chord = (.041 + .037*t) * math.sqrt(max(.004, 1-t**4))
                skew = .54*t*t + u*chord/r
                a = TAU*b/3 + hand*skew
                depth = .012 - .030*t - u*chord*(1.07 - .55*t) + .008*(1-u*u)
                return h + Vector((math.cos(a)*r, depth, math.sin(a)*r))
            for i in range(9):
                for j in range(5):
                    t, v = i/9, (i+1)/9
                    u, w = j*.4-1, (j+1)*.4-1
                    quad2('steel', blade(t,u), blade(v,u), blade(v,w), blade(t,w))
outboard('L', -.31)
outboard('R', .31)
print(write_mesh(str(out/'speedboat.mesh')), 'triangles')
for g in sorted(G): print('  %-22s %d' % (g, len(G[g])//3))

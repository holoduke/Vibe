# THE SPEEDBOAT'S INSIDE (2026-12-23, the owner: "improve model of speedboat, specially the inside"). Exec'd by
# make_speedboat.py, in its space: X right, Y ahead, Z up, metres, the origin on the waterline.
#   floor()     teak strips in a margin board, a flush hatch          liner()    the sides: bolsters, map pockets, speakers, rails
#   helm_seat() a bucket seat on its pedestal                         lounge()   the U of cushions aft and its table
#   dash()      the moulded dashboard, its instruments and switches   screen()   the windscreen
#   wheel(), lever()                                                  sunpad()   on the foredeck
# The driver's body is placed by engine/speedboat.h: kHelm (hips .36, -.30, .72), kWheel, and the feet in speedboat.cpp boat_seat.
# Zones named d<metres>_<name> are drawn within that distance.
V3 = Vector
INNER = .70                      # half the floor's width inside its margin

def grid(g, P, us, vs, flip=False, close=False):
    """A smooth surface P(u, v) over the samples us x vs. Its front looks along dP/du x dP/dv (flip: the other way)."""
    pts = [[V3(P(u, v)) for u in us] for v in vs]
    nu, nv = len(us), len(vs)
    def nm(j, i):
        a = pts[j][min(i + 1, nu - 1)] - pts[j][max(i - 1, 0)]
        b = pts[min(j + 1, nv - 1)][i] - pts[max(j - 1, 0)][i]
        n = a.cross(b)
        if n.length < 1e-10:
            jj = min(max(j, 1), nv - 2); ii = min(max(i, 1), nu - 2)
            n = (pts[jj][ii + 1] - pts[jj][ii - 1]).cross(pts[jj + 1][ii] - pts[jj - 1][ii])
        n = n.normalized() if n.length > 1e-12 else V3((0, 0, 1))
        return -n if flip else n
    N = [[nm(j, i) for i in range(nu)] for j in range(nv)]
    along = (pts[nv//2][-1] - pts[nv//2][0])
    along = along if along.length > 1e-4 else V3((1, 0, 0))
    for j in range(nv - 1):
        for i in range(nu - 1):
            q = [pts[j][i], pts[j][i + 1], pts[j + 1][i + 1], pts[j + 1][i]]; m = [N[j][i], N[j][i + 1], N[j + 1][i + 1], N[j + 1][i]]
            if flip: q.reverse(); m.reverse()
            quad(g, *q, n=m, along=along)

def lin(n): return [i/n for i in range(n + 1)]
def bump(x, w): return math.exp(-(x/w)**2)

def pad(g, o, ex, ey, ez, lx, ly, h, seams=(), rows=(), corner=.05, roll=.045, crown=.10, lift=None, bend=None, plan=None, pipe_=None, K=9, crease=.42, stitch_=None):
    """An upholstered panel lying on the plane (o, ex, ey), its padding along ez: rolled edges, rounded corners, a sewn
    crease at each of `seams` (across, 0..1) and `rows` (along). lift(u, v): more padding (a bucket's wings);
    bend(p): the finished point moved. Returns the surface P(u, v, off)."""
    o, ex, ey, ez = V3(o), V3(ex).normalized(), V3(ey).normalized(), V3(ez).normalized()
    flip = ex.cross(ey).dot(ez) < 0
    r = min(roll, .46*min(lx, ly))
    def side(t, l):
        d = min(t, 1 - t)*l
        return 1.0 if d >= r else math.sqrt(max(0.0, 1 - (1 - d/r)**2))
    def P(u, v, off=0.0):
        d = min(v, 1 - v)*ly
        c = corner - math.sqrt(max(0.0, corner**2 - (corner - d)**2)) if d < corner else 0.0
        x, y = c + u*(lx - 2*c), v*ly
        if plan: x, y = plan(u, v, x, y)
        hh = h*(1 + crown*(1 - (2*u - 1)**2)*(1 - (2*v - 1)**2))
        if lift: hh += lift(u, v)
        for s in seams: hh *= 1 - crease*bump((u - s)*lx, .0075)
        for s in rows: hh *= 1 - crease*bump((v - s)*ly, .0075)
        p = o + ex*x + ey*y + ez*(hh*side(u, lx)*side(v, ly) + off)
        return bend(p) if bend else p
    def samples(l, seams):
        s = {0.0, 1.0}
        for k in range(1, 6): t = r/l*(1 - math.cos(math.pi/2*k/5)); s |= {t, 1 - t}
        s |= {k/K for k in range(1, K)}
        for q in seams: s |= {q + d/l for d in (-.018, -.009, -.004, 0, .004, .009, .018)}
        s = sorted(t for t in s if 0 <= t <= 1); o_ = [s[0]]
        for t in s[1:]:
            if (t - o_[-1])*l > .0021 or t == 1.0: o_.append(t)
        return o_
    grid(g, P, samples(lx, seams), samples(ly, rows), flip)
    if pipe_:
        e = corner/ly; end = [e*(1 - math.cos(math.pi/2*k/6)) for k in range(7)]
        vs = end + [mix(e, 1 - e, k/8) for k in range(1, 8)] + [1 - t for t in end[::-1]]
        ring = [(t, 0.0) for t in lin(8)] + [(1.0, t) for t in vs[1:]] + [(t, 1.0) for t in lin(8)[::-1][1:]] + [(0.0, t) for t in vs[::-1][1:]]
        pts = [P(u, v, .0035) for u, v in ring]
        hoop(pipe_, pts[:-1], .0042, 6)
    if stitch_:
        with zone('d12_stitch'):
            for s in list(seams):
                for d in (-.011, .011): stitches(stitch_, [P(s + d/lx, v, .0012) for v in lin(26)[2:-2]])
    return P

def hoop(g, pts, r, seg=8):
    """A closed tube through pts, its rings shared (no notches at the bends); r a number or r(i)."""
    n = len(pts); pts = [V3(p) for p in pts]; c = sum(pts, V3((0, 0, 0)))/n
    rings = []
    for i in range(n):
        t = (pts[(i + 1) % n] - pts[i - 1]).normalized(); o = pts[i] - c; o = (o - t*o.dot(t)).normalized(); b = t.cross(o); q = r(i) if callable(r) else r
        rings.append([(o*math.cos(TAU*k/seg) + b*math.sin(TAU*k/seg), q) for k in range(seg + 1)])
    for i in range(n):
        j = (i + 1) % n
        for k in range(seg):
            (a, ra), (b, rb), (d, rd), (e, re) = rings[i][k], rings[i][k + 1], rings[j][k + 1], rings[j][k]
            quad(g, pts[i] + a*ra, pts[i] + b*rb, pts[j] + d*rd, pts[j] + e*re, n=(a, b, d, e), along=pts[j] - pts[i])

def stitches(g, pts, step=.012, r=.0011):
    pts = [V3(p) for p in pts]; left = 0.0
    for a, b in zip(pts, pts[1:]):
        L = (b - a).length
        if L < 1e-5: continue
        t = left
        while t + step*.6 < L: tube(g, a.lerp(b, t/L), a.lerp(b, (t + step*.6)/L), r, seg=3, caps=False); t += step
        left = max(0.0, t - L)

def text(g, s, o, ex, ey, size, align='CENTER'):
    """Flat lettering in the plane (ex, ey) about o."""
    ex, ey = V3(ex).normalized(), V3(ey).normalized(); o = V3(o)
    d = bpy.data.curves.new('t', 'FONT'); d.body = s; d.align_x = align; d.align_y = 'CENTER'; d.size = size; d.resolution_u = 2
    ob = bpy.data.objects.new('t', d); bpy.context.collection.objects.link(ob); bpy.context.view_layer.update()
    m = ob.to_mesh(); m.calc_loop_triangles()
    for t in m.loop_triangles:
        q = [o + ex*m.vertices[i].co.x + ey*m.vertices[i].co.y for i in t.vertices]
        if (q[1] - q[0]).cross(q[2] - q[0]).dot(ex.cross(ey)) < 0: q.reverse()
        tri(g, *q)
    ob.to_mesh_clear(); bpy.data.objects.remove(ob)

def rounded(w, h, r, n=5):
    """A rectangle's outline with round corners, about 0, anticlockwise."""
    o = []
    for cx, cy, a0 in ((w/2 - r, -h/2 + r, -90), (w/2 - r, h/2 - r, 0), (-w/2 + r, h/2 - r, 90), (-w/2 + r, -h/2 + r, 180)):
        for k in range(n + 1): a = math.radians(a0 + 90*k/n); o.append((cx + r*math.cos(a), cy + r*math.sin(a)))
    return o

def plate(g, o, ex, ey, w, h, r, t, edge=None):
    """A flat panel with round corners, t thick, facing ex x ey."""
    o, ex, ey = V3(o), V3(ex).normalized(), V3(ey).normalized(); n = ex.cross(ey)
    q = [o + ex*x + ey*y for x, y in rounded(w, h, r)]; b = min(.0025, t*.5)
    top = [o + ex*x*(1 - 2*b/w) + ey*y*(1 - 2*b/h) + n*t for x, y in rounded(w, h, r)]
    c = o + n*t; k = len(q)
    for i in range(k):
        j = (i + 1) % k
        tri(g, c, top[i], top[j])
        e0, e1 = (q[i] - o).normalized(), (q[j] - o).normalized()
        quad(edge or g, q[i], q[j], top[j], top[i], n=(e0, e1, (e1 + n), (e0 + n)))

def bar(g, pts, r, seg=10): pipe(g, curve(pts, 6), r, seg)

# ------------------------------------------------------------------------------------------------ the floor
def floor():
    box('caulk', (-.80, -2.64, -.07), (.80, .60, -.030))
    n = 13; w = 2*INNER/n
    hx, hy0, hy1 = w*2.5, -1.40, -.86                      # the hatch, on the planks' own lines
    for j in range(n):
        x0, x1 = -INNER + j*w + .0028, -INNER + (j + 1)*w - .0028
        inside = abs((x0 + x1)/2) < hx
        # (each strip in two or three lengths, the butts staggered)
        cuts = [-2.56, -2.56 + .55 + .37*(j % 4), -.62 + .21*(j % 3), .52]
        if inside: cuts = [-2.56, hy0 - .006, hy0 + .006, hy1 - .006, hy1 + .006, .52]
        for k in range(len(cuts) - 1):
            a, b = cuts[k], cuts[k + 1]
            if b - a < .05: continue
            cbox('teak', (x0, a + .0015, -.045), (x1, b - .0015, -.0195), .0035, along=(0, 1, 0))
    for s in (-1, 1): cbox('teak', (s*(INNER + .003), -2.62, -.045), (s*.80, .60, -.018), .0045, along=(0, 1, 0))
    for y in (-2.62, .523): cbox('teak', (-INNER, y, -.045), (INNER, y + .074, -.018), .0045, along=(1, 0, 0))
    with zone('d40_floor'):
        for x in (-.09, .09): plate('steel', (x, hy0 + .035, -.0195), (1, 0, 0), (0, 1, 0), .055, .038, .006, .0025)
        c = V3((0, hy1 - .07, -.0195)); plate('steel', c, (1, 0, 0), (0, 1, 0), .075, .060, .012, .002)
        ring = [c + V3((.021*math.cos(a), .021*math.sin(a), .004)) for a in [TAU*i/20 for i in range(21)]]
        pipe('satin', ring, .0032, 6)
        # the drains in the corners
        for s in (-1, 1): tube('steel', (s*.745, -2.50, -.0175), (s*.745, -2.50, -.0155), .032, seg=22); tube('caulk', (s*.745, -2.50, -.0155), (s*.745, -2.50, -.0150), .022, seg=18)

# ------------------------------------------------------------------------------------------------ the sides
def wall(y, z):                                             # how far out the side stands (make_speedboat.py D and the liner under it)
    x = coam(y) - .055
    return x if z >= .36 else mix(.76, x, (z + .02)/.38)
def liner():
    for s in (-1, 1):
        # the padded bolster under the coaming, in lengths, each with upright creases
        for y0, y1 in ((-1.62, -.80), (-.78, .10)):
            P = pad('vinyl', (0, y0, .375), (0, 1, 0), (0, 0, 1), (-s, 0, 0), y1 - y0, .235, .045, seams=[k/6 for k in range(1, 6)], corner=.035, roll=.035, crown=.05, K=6,
                    bend=lambda p: V3((p.x + s*(wall(p.y, p.z) - .002), p.y, p.z)), pipe_='accentvinyl', stitch_='stitchdark')
        # a light under it, along the floor's edge
        pts = [(s*(wall(y, .355) - .006), y, .352) for y in (-1.60, -1.0, -.4, .08)]
        pipe('led', pts, .0045, 6); pipe('satin', [(p[0] + s*.004, p[1], p[2] + .008) for p in pts], .006, 6)
        # the map pocket: a moulded bin on the side, its lip in steel
        y0, y1, z0, z1 = -1.42, -.34, .045, .205
        def out(z): return wall(-.9, z)
        for a, b in ((y0, y1),):
            deep = .085
            q = lambda y, z, d: (s*(out(z) - d), y, z)
            grid('liner', lambda u, v: q(mix(a, b, u), mix(z0, z1, v), deep*(.72 + .28*v)*(1 - (abs(2*u - 1))**26)), [0, .01, .03, .06, .2, .5, .8, .94, .97, .99, 1], lin(4), s > 0)
            grid('liner', lambda u, v: q(mix(a, b, u), z0 - .0*v, deep*.72*v*(1 - (abs(2*u - 1))**26)), [0, .01, .03, .06, .5, .94, .97, .99, 1], lin(1), s > 0)
            grid('caulk', lambda u, v: q(mix(a, b, u), z1 - .035, deep*.97*v*(1 - (abs(2*u - 1))**26)), [0, .01, .03, .06, .5, .94, .97, .99, 1], lin(1), s < 0)
            pipe('satin', [q(mix(a, b, u), z1, deep*(1 - (abs(2*u - 1))**26)) for u in (0, .01, .03, .06, .5, .94, .97, .99, 1)], .006, 8)
        # the grab rail on the coaming beside each seat
        X = lambda y: s*(coam(y) + .055); Z = lambda y: lines(y)[3][1] + .054
        bar('steel', [(X(-.62), -.62, Z(-.62)), (X(-.60), -.60, Z(-.6) + .035), (X(-.50), -.50, Z(-.5) + .048), (X(-.22), -.22, Z(-.22) + .048), (X(-.12), -.12, Z(-.12) + .035), (X(-.10), -.10, Z(-.1))], .0095, 10)
        for y in (-.62, -.10): tube('steel', (X(y), y, Z(y) - .004), (X(y), y, Z(y) + .004), .020, seg=16)
        with zone('d40_liner'):
            # cup holders sunk in the coaming, a speaker aft of the pocket
            for y in (-1.02, -1.34):
                lathe('steel', (X(y), y, Z(y) - .012), [(.043, .010), (.047, .016), (.043, .021), (.036, .019), (.034, .004)], 26, False, False)
                tube('caulk', (X(y), y, Z(y) - .004), (X(y), y, Z(y) + .001), .035, seg=24)
            for y in (.27,):
                c = V3((s*(wall(y, .20) + .002), y, .22)); d = V3((-s, 0, .13)).normalized()
                t = V3((0, 1, 0)); b = d.cross(t)
                tube('satin', c, c + d*.012, .088, .082, seg=36); tube('grille', c + d*.0121, c + d*.013, .076, seg=34)
                for k in range(1, 6): pipe('satin', [c + d*.0145 + (t*math.cos(a) + b*math.sin(a))*(.013*k) for a in [TAU*j/24 for j in range(25)]], .0013, 4)
                for k in range(3): a = TAU*k/3; e = t*math.cos(a) + b*math.sin(a); tube('satin', c + d*.0145, c + d*.0145 + e*.076, .0016, seg=4)
                tube('satin', c + d*.013, c + d*.019, .014, .010, seg=16)
            # one switch, one light on each side
            c = V3((s*(wall(-1.75, .30) - .001), -1.70, .30)); tube('satin', c, c - V3((s*.006, 0, 0)), .024, seg=20); tube('led', c - V3((s*.006, 0, 0)), c - V3((s*.0065, 0, 0)), .016, seg=16)

# ------------------------------------------------------------------------------------------------ the helm's seats
def helm_seat(x):
    # the pedestal: a flared foot, the column in its sleeve, the slide with its handle
    lathe('steel', (x, -.33, -.018), [(.158, 0), (.160, .006), (.150, .013), (.090, .022), (.062, .048), (.055, .085)], 34, True, False)
    tube('steel', (x, -.33, .066), (x, -.33, .25), .052, seg=26); tube('gloss', (x, -.33, .235), (x, -.33, .272), .066, .062, seg=26); tube('steel', (x, -.33, .272), (x, -.33, .40), .042, seg=24)
    cbox('satin', (x - .15, -.52, .385), (x + .15, -.12, .405), .006)
    for s in (-1, 1): cbox('gloss', (x + s*.115 - .016, -.56, .403), (x + s*.115 + .016, -.08, .430), .005)
    bar('steel', [(x + .16, -.16, .412), (x + .20, -.12, .412), (x + .215, -.03, .405)], .007, 8); tube('trim', (x + .214, -.045, .4055), (x + .216, .012, .403), .011, seg=10)
    # the shell under and behind it, in the boat's own colour
    w = .53
    pad('paint', (x - w/2, -.575, .470), (1, 0, 0), (0, 1, 0), (0, 0, -1), w, .555, .046, corner=.10, roll=.046, crown=.0, K=6)
    cbox('gloss', (x - .20, -.50, .424), (x + .20, -.10, .440), .008)
    # the cushion: a pleated middle, raised wings either side, its front rolled over
    def wing(t): return ease((abs(2*t - 1) - .56)/.22)
    m = .25                                      # (where the middle meets the wings, across)
    def drop(p): return V3((p.x, p.y, p.z - .055*ease((p.y + .13)/.13)**2))
    pad('vinyl', (x - w/2 + .02 + (w - .04)*.19, -.555, .468), (1, 0, 0), (0, 1, 0), (0, 0, 1), (w - .04)*.62, .535, .118, seams=(.25, .5, .75), corner=.03, roll=.05, bend=drop, stitch_='stitchdark')
    for s in (-1, 1):
        x0 = x + s*(w/2 - .062)
        pad('accentvinyl', (x0 - .062, -.565, .468), (1, 0, 0), (0, 1, 0), (0, 0, 1), .124, .552, .152, corner=.05, roll=.052, crown=.14, bend=drop, pipe_='stitch', K=8)
    # the back: leaning seven degrees, waisted at the top
    lean = math.radians(8); up = V3((0, -math.sin(lean), math.cos(lean))); fwd = V3((0, math.cos(lean), math.sin(lean)))
    O = V3((x, -.560, .505)); H = .60
    def waist(v): return 1 - .16*ease((v - .35)/.65)
    def back(u, v, px, py): c = .5*w; return ((px - c)*waist(v) + c, py)
    pad('paint', O - V3((w/2, 0, 0)) - fwd*.012, (1, 0, 0), up, -fwd, w, H, .052, corner=.12, roll=.052, crown=.35, plan=back, K=8)
    mw = w*.62
    def mid(u, v, px, py): return ((px - mw/2)*waist(v) + mw/2, py)
    pad('vinyl', O - V3((mw/2, 0, 0)) - fwd*.016, (1, 0, 0), up, fwd, mw, H - .03, .085, seams=(.25, .5, .75), rows=(.70,), corner=.04, roll=.045, plan=mid, lift=lambda u, v: .020*bump(v - .30, .22), stitch_='stitchdark')
    for s in (-1, 1):
        ww = .122; off = s*(w/2 - ww/2)
        def side_(u, v, px, py, off=off): return ((px - ww/2 + off)*waist(v), py)
        pad('accentvinyl', O - fwd*.016, (1, 0, 0), up, fwd, ww, H - .012, .118, corner=.05, roll=.054, plan=side_, lift=lambda u, v: .028*bump(v - .38, .26), pipe_='stitch', K=9)
    # the headrest on its two posts
    T = O + up*H
    for s in (-1, 1): tube('steel', T + V3((s*.075, 0, 0)) - up*.05 + fwd*.012, T + V3((s*.075, 0, 0)) + up*.09 + fwd*.012, .0085, seg=12)
    hw, hh = .285, .155
    B = T + up*.028 + fwd*.010
    pad('accentvinyl', B - V3((hw/2, 0, 0)), (1, 0, 0), up, fwd, hw, hh, .062, seams=(.22, .78), corner=.05, roll=.05, pipe_='stitch', K=8)
    pad('gloss', B - V3((hw/2, 0, 0)), (1, 0, 0), up, -fwd, hw, hh, .030, corner=.05, roll=.03, K=6)
    # behind: a grab bar and a net pocket
    A = O - fwd*.072
    bar('steel', [A + V3((-.15, 0, 0)) + up*.44 + fwd*.022, A + V3((-.14, 0, 0)) + up*.445 - fwd*.028, A + V3((0, 0, 0)) + up*.447 - fwd*.036, A + V3((.14, 0, 0)) + up*.445 - fwd*.028, A + V3((.15, 0, 0)) + up*.44 + fwd*.022], .0095, 10)
    with zone('d12_stitch'):
        for i in range(9):
            a = A + V3((-.16 + .04*i, 0, 0)); tube('stitchdark', a + up*.05 - fwd*.004, a + up*.23 - fwd*.016, .0014, seg=4)
        for i in range(6): z_ = .05 + .036*i; tube('stitchdark', A + V3((-.16, 0, 0)) + up*z_ - fwd*(.004 + .012*i/5), A + V3((.16, 0, 0)) + up*z_ - fwd*(.004 + .012*i/5), .0014, seg=4)
    tube('satin', A + V3((-.165, 0, 0)) + up*.232 - fwd*.016, A + V3((.165, 0, 0)) + up*.232 - fwd*.016, .0045, seg=8)

# ------------------------------------------------------------------------------------------------ the lounge aft
def lounge():
    zt = .285                                       # the cushions' underside
    # the boxes under it: gel, a teak toe rail, locker doors with their latches
    cbox('gel', (-.79, -2.90, -.03), (.79, -2.36, zt), .02)
    for s in (-1, 1): cbox('gel', (s*.40, -2.40, -.03), (s*.79, -1.80, zt), .02)
    for x in (-.17, .17):
        plate('gel', (x, -2.360, .135), (-1, 0, 0), (0, 0, 1), .30, .20, .022, .006)
        with zone('d40_lounge'):
            tube('steel', (x*.35, -2.354, .135), (x*.35, -2.349, .135), .020, seg=20); cbox('gloss', (x*.35 - .013, -2.350, .131), (x*.35 + .013, -2.346, .139), .001)
            for k in range(5): cbox('caulk', (x - .10, -2.3545, .17 + .010*k), (x + .10, -2.353, .174 + .010*k), .0005)
    for s in (-1, 1):
        plate('gel', (s*.400, -2.08, .135), (0, s*1, 0), (0, 0, 1), .44, .20, .022, .006)
        with zone('d40_lounge'):
            tube('steel', (s*.394, -1.93, .135), (s*.389, -1.93, .135), .020, seg=20)
    cbox('teak', (-.40, -2.352, -.018), (.40, -2.338, .030), .004)
    # the seats: three across, one along each side
    P = lambda x0, y0, lx, ly, n, across=True: pad('vinyl', (x0, y0, zt), (1, 0, 0), (0, 1, 0), (0, 0, 1), lx, ly, .125, seams=[k/n for k in range(1, n)] if across else (), rows=() if across else [k/n for k in range(1, n)],
                                            corner=.045, roll=.05, pipe_='accentvinyl', K=7, stitch_='stitchdark')
    P(-.785, -2.86, .385, .50, 3); P(-.395, -2.86, .79, .52, 6); P(.400, -2.86, .385, .50, 3)
    for s in (-1, 1): P(-.785 if s < 0 else .400, -2.352, .385, .555, 4, False)
    # the backs: aft against the engine well, and round both sides under the coaming
    up = V3((0, -.12, 1)).normalized(); fw = V3((0, 1, .12)).normalized()
    for x0, lx, n in ((-.765, .50, 4), (-.255, .51, 4), (.265, .50, 4)):
        pad('vinyl', (x0, -2.865, zt + .105), (1, 0, 0), up, fw, lx, .355, .085, seams=[k/n for k in range(1, n)], corner=.05, roll=.05, pipe_='accentvinyl', K=7, stitch_='stitchdark', lift=lambda u, v: .018*bump(v - .3, .25))
        pad('accentvinyl', V3((x0, -2.865, zt + .105)) + up*.362, (1, 0, 0), up, fw, lx, .115, .085, corner=.045, roll=.048, crown=.12, K=6)
    for s in (-1, 1):
        pad('vinyl', (0, -2.80, zt + .10), (0, 1, 0), (0, 0, 1), (-s, 0, 0), 1.01, .245, .062, seams=[k/7 for k in range(1, 7)], corner=.04, roll=.042, K=7, pipe_='accentvinyl', stitch_='stitchdark',
            bend=lambda p: V3((p.x + s*(wall(p.y, p.z) - .002), p.y, p.z)))
        # the side seat's end: a teak-topped arm with a cup holder
        cbox('gel', (s*.40, -1.80, -.03), (s*.785, -1.70, .40), .022); cbox('teak', (s*.395, -1.805, .40), (s*.790, -1.695, .418), .006, along=(1, 0, 0))
    # the table: a steel leg in its socket, a rounded teak top with a dark inlay
    x, y, z = 0, -1.96, .52
    lathe('steel', (x, y, -.018), [(.085, 0), (.085, .006), (.045, .014), (.032, .03)], 28, True, False); tube('steel', (x, y, 0), (x, y, z - .02), .026, seg=22); tube('steel', (x, y, z - .035), (x, y, z - .004), .032, .075, seg=26)
    plate('gloss', (x, y, z - .004), (1, 0, 0), (0, 1, 0), .56, .36, .09, .006)
    plate('teak', (x, y, z + .002), (1, 0, 0), (0, 1, 0), .57, .37, .092, .020)
    with zone('d40_lounge'):
        for k in range(1, 6): xx = -.285 + .095*k; e = .185 if abs(xx) < .19 else .13; box('caulk', (xx - .0016, y - e + .012, z + .0215), (xx + .0016, y + e - .012, z + .0226))
        for s in (-1, 1):
            lathe('steel', (x + s*.205, y + .085, z + .020), [(.041, 0), (.044, .004), (.041, .006), (.036, .004), (.034, -.02)], 26, False, False); tube('caulk', (x + s*.205, y + .085, z + .0205), (x + s*.205, y + .085, z + .0225), .035, seg=22)
        # a folded towel left on the side seat
        for k in range(3): cbox('towel' if k != 1 else 'mark', (-.70 + .004*k, -2.20 + .003*k, zt + .137 + .024*k), (-.47 - .003*k, -1.92 - .004*k, zt + .160 + .024*k), .010)

# ------------------------------------------------------------------------------------------------ the dashboard
NRM = V3((0, -.747, .665)); UPF = V3((0, .665, .747)); XR = V3((1, 0, 0))
def on(x, h, lift=0.0): return V3((x, .15 + .16*h, .84 + .18*h)) + NRM*lift      # a place on the instruments' face
def dash():
    # one moulding from side to side: knee edge, face, top. The face is flat (the instruments), its top edge stands higher
    # before the two seats and lower between them.
    def hump(x): return .020*(bump(x - .36, .24) + .75*bump(x + .36, .26)) - .012*bump(x - .02, .10)
    prof = [(.60, .44), (.42, .455), (.30, .470), (.225, .490), (.185, .520), (.165, .570), (.155, .640), (.150, .720), (.147, .790), (.150, .84), (.190, .885), (.230, .930), (.270, .975), (.310, 1.020)]
    top = [(.310, 1.020), (.325, 1.034), (.350, 1.044), (.40, 1.050), (.48, 1.046), (.58, 1.028), (.68, .998), (.78, .955), (.86, .915), (.95, .860), (.955, .70)]
    xs = [-.81 + 1.62*i/44 for i in range(45)]
    def front(x):                           # how far ahead the top may reach there: it stays inside the raked glass (screen())
        s = min(1.0, (abs(x)/.925)**(1/.92)); k = math.asin(s)/(math.pi/2)
        return .42 + .56*math.sqrt(max(0.0, 1 - s*s))**.8 - .025 - .13*(1 - k**3)
    def S(p, k0):
        def f(u, v):
            i = min(int(v*(len(p) - 1)), len(p) - 2); t = v*(len(p) - 1) - i
            y, z = mix(p[i][0], p[i + 1][0], t), mix(p[i][1], p[i + 1][1], t)
            x = mix(-.81, .81, u)
            if k0: z += hump(x)*(1 - ease((y - .45)/.4)); y = .31 + (y - .31)*min(1.0, (front(x) - .31)/.645)
            elif z > .98: z += hump(x)*(z - .98)/.04
            return (x, y, z)
        return f
    us = [(x + .81)/1.62 for x in xs]
    grid('gel', S(prof[:9], False), us, lin(8*2))
    grid('gloss', S(prof[8:], False), us, lin(5*2))
    grid('dashpad', S(top, True), us, lin(10*2))
    for s in (-1, 1):                       # its two ends
        u = (s + 1)/2; ring = [V3(S(prof, False)(u, k/26)) for k in range(27)] + [V3(S(top, True)(u, k/20)) for k in range(1, 21)]
        c = V3((s*.81, .50, .72))
        for a, b in zip(ring, ring[1:] + ring[:1]): tri('gloss', c, a, b) if (a - c).cross(b - c).x*s > 0 else tri('gloss', c, b, a)
    with zone('d12_stitch'):
        for v in (.117, .14): stitches('stitch', [V3(S(top, True)(u, v)) + V3((0, 0, .001)) for u in us], .013)
    # the padded lip along the top edge, thicker over the helm: it shades the instruments
    def lip(x): return .016 + .012*bump(x - .36, .22) + .006*bump(x + .36, .24)
    R = []
    for x in xs:
        c = V3(S(top, True)((x + .81)/1.62, .10)); r = lip(x); R.append([c + V3((0, -.010 - r*.35, .004)) + V3((0, 1.75*r*math.cos(a), .72*r*math.sin(a))) for a in [TAU*k/16 for k in range(17)]])
    grid('dashpad', lambda u, v: R[int(round(u*44))][int(round(v*16))], lin(44), lin(16), True)
    # knee pads: upholstery on the moulding's lower face, before either seat
    for x, w in ((.36, .56), (-.36, .56)):
        pad('accentvinyl', (x - w/2, .163, .575), (1, 0, 0), (0, -.04, 1), (0, -1, -.04), w, .19, .026, seams=[k/6 for k in range(1, 6)], corner=.035, roll=.026, pipe_='stitch', K=6)
    # under it: the dark of the footwell, the bulkhead with its door, the sloped teak footrests
    quad2('trim', (.80, .60, -.03), (-.80, .60, -.03), (-.80, .60, .46), (.80, .60, .46))
    plate('gel', (0, .598, .215), (-1, 0, 0), (0, 0, 1), .37, .43, .035, .010)
    for k in range(7): cbox('teak', (-.135, .578, .075 + .040*k), (.135, .589, .103 + .040*k), .004, along=(1, 0, 0))
    tube('steel', (.150, .588, .22), (.150, .570, .22), .015, seg=16)
    for x in (.36, -.36):
        a, b = V3((0, .452, .004)), V3((0, .592, .185))
        for k in range(5):
            p, q = a.lerp(b, k/5 + .012), a.lerp(b, (k + 1)/5 - .012)
            quad('teak', (x - .17, p.y, p.z), (x + .17, p.y, p.z), (x + .17, q.y, q.z), (x - .17, q.y, q.z), along=(1, 0, 0))
        for s in (-1, 1): quad2('satin', (x + s*.178, a.y - .008, a.z - .02), (x + s*.178, .598, -.02), (x + s*.178, .598, b.z + .01), (x + s*.178, a.y - .008, a.z + .006))
        quad('caulk', (x - .178, a.y + .006, a.z), (x + .178, a.y + .006, a.z), (x + .178, b.y + .006, b.z), (x - .178, b.y + .006, b.z))
    # ---- the instruments
    with zone('d40_dash'):
        def dial(x, h, r, marks, label, at_):
            c = on(x, h, .001)
            tube('steel', c, c + NRM*.013, r + .010, r + .0045, seg=40); tube('dial', c + NRM*.0131, c + NRM*.0137, r + .003, seg=36)
            for k in range(marks*2 + 1):
                a = math.radians(220 - 260*k/(marks*2)); d = XR*math.cos(a) + UPF*math.sin(a); big = k % 2 == 0
                tube('needle' if k >= marks*2 - 2 else 'mark', c + NRM*.0145 + d*r*(.80 if big else .88), c + NRM*.0145 + d*r*.96, .0013 if big else .0008, seg=5)
                if big and r > .045: text('mark', str(k//2*(10 if marks > 6 else 1)), c + NRM*.0143 + d*r*.64, XR, UPF, r*.20)
            text('mark', label, c + NRM*.0143 - UPF*r*.42, XR, UPF, r*.17)
            a = math.radians(220 - 260*at_); d = XR*math.cos(a) + UPF*math.sin(a)
            tube('needle', c + NRM*.0165 - d*r*.18, c + NRM*.0165 + d*r*.82, .0021, .0007, seg=6); tube('gloss', c + NRM*.0137, c + NRM*.0205, r*.12, r*.09, seg=14)
        dial(.245, .60, .054, 6, 'RPM x1000', .0); dial(.475, .60, .054, 7, 'KNOTS', .0)
        dial(.36, .80, .030, 4, 'FUEL', .72); dial(.360, .33, .030, 4, 'TRIM', .35)
        # the plotter: a chart with the coast, the shoals, a course; depth, speed and heading down its side
        cx, w, h_ = -.035, .285, .185; c = on(cx, .52, .001)
        plate('gloss', c, XR, UPF, w + .030, h_ + .030, .016, .014)
        O = c + NRM*.0146; Q = lambda x, y, k=0: O + XR*x + UPF*y + NRM*.0003*k
        quad('screen', Q(-w/2, -h_/2), Q(w/2, -h_/2), Q(w/2, h_/2), Q(-w/2, h_/2))
        xr = w/2 - .070
        def fan(g, pts, k):
            m = (sum(p[0] for p in pts)/len(pts), sum(p[1] for p in pts)/len(pts))
            for a, b in zip(pts, pts[1:] + pts[:1]): tri(g, Q(*m, k), Q(*a, k), Q(*b, k))
        coast = [(-w/2, -.050), (-.118, -.046), (-.100, -.030), (-.104, -.008), (-.088, .010), (-.092, .034), (-.070, .050), (-.060, .072), (-.044, h_/2), (-w/2, h_/2)]
        fan('scrshoal', [(x + (.020 if x > -w/2 else 0), y - (.012 if y < h_/2 - .001 else 0)) for x, y in coast], 1); fan('scrland', coast, 2)
        isle = [(.018 + .017*math.cos(a)*(1 + .25*math.sin(3*a)), .046 + .012*math.sin(a)) for a in [TAU*k/16 for k in range(16)]]
        fan('scrshoal', [(.018 + (x - .018)*1.6, .046 + (y - .046)*1.7) for x, y in isle], 1); fan('scrland', isle, 2)
        way = [(-.030, -.066), (-.012, -.030), (-.022, .006), (.004, .020), (.046, .024), (.058, .060)]
        def line(g, a, b, t, k): d = (b[0] - a[0], b[1] - a[1]); L = math.hypot(*d); nx, ny = -d[1]/L*t, d[0]/L*t; quad(g, Q(a[0] - nx, a[1] - ny, k), Q(b[0] - nx, b[1] - ny, k), Q(b[0] + nx, b[1] + ny, k), Q(a[0] + nx, a[1] + ny, k))
        for a, b in zip(way, way[1:]): line('scrline', a, b, .0009, 3)
        tri('scrtext', Q(-.036, -.074, 4), Q(-.024, -.074, 4), Q(-.030, -.058, 4))
        quad('scrbar', Q(xr, -h_/2, 3), Q(w/2, -h_/2, 3), Q(w/2, h_/2, 3), Q(xr, h_/2, 3))
        for k, (n, v) in enumerate((('DEPTH m', '6.4'), ('SPEED kn', '0.0'), ('HEADING', '084'))):
            y = h_/2 - .020 - .062*k; text('scrshoal', n, Q((xr + w/2)/2, y, 4), XR, UPF, .0085); text('scrtext', v, Q((xr + w/2)/2, y - .021, 4), XR, UPF, .024)
        for k in range(5): p = c - UPF*(h_/2 + .0085) + XR*(-.05 + .025*k); tube('satin', p + NRM*.013, p + NRM*.0165, .0045, seg=10)
        # eight rockers with their pilot lights, the engines' two start buttons, the lanyard's red clip
        for k in range(8):
            x = .600 + .040*(k % 4); p = on(x, .70 - .34*(k//4), .001)
            plate('gloss', p, XR, UPF, .032, .050, .005, .004); plate('trim', p + UPF*.004 + NRM*.004, XR, (UPF + NRM*.22), .022, .032, .003, .005)
            q = p - UPF*.0195 + NRM*.0042; quad('led' if k in (0, 1, 4) else 'mark', q - XR*.005 - UPF*.001, q + XR*.005 - UPF*.001, q + XR*.005 + UPF*.001, q - XR*.005 + UPF*.001)
        text('mark', 'NAV    ANCH   BILGE   DECK', on(.660, .90, .0008), XR, UPF, .0085)
        for x in (.625, .675):
            p = V3((x, .1475, .785)); f = V3((0, -1, -.02)).normalized(); tube('steel', p, p + f*.008, .0165, seg=22); tube('ledred', p + f*.008, p + f*.0085, .0135, seg=20); tube('gloss', p + f*.0085, p + f*.011, .0115, seg=20)
        # before the passenger: the glove box, a handle over it, the boat's name on a plate
        p = on(-.50, .42, .0005); plate('gloss', p, XR, UPF, .36, .150, .020, .006); plate('steel', p + UPF*.048 + NRM*.006, XR, UPF, .050, .018, .006, .005)
        text('steel', 'PELAGO 690', p - UPF*.030 + NRM*.0063, XR, UPF, .030)
    a = [on(-.71, .93, 0), on(-.70, .93, .030), on(-.66, .94, .042), on(-.50, .95, .044), on(-.34, .94, .042), on(-.30, .93, .030), on(-.29, .93, 0)]
    bar('steel', a, .010, 12)
    # the compass on the dash's top, before the helm: a black bowl, its card under a dome
    c = V3((.36, .455, 1.064)); lathe('gloss', c, [(.060, -.01), (.058, .012), (.050, .026), (.046, .028)], 30, False, False); tube('steel', c + V3((0, 0, .026)), c + V3((0, 0, .030)), .049, .046, seg=30)
    ball('tinted', c + V3((0, 0, .026)), .043, 26, 14, .85)
    with zone('d40_dash'):
        for k in range(12): a_ = TAU*k/12; d = V3((math.cos(a_), math.sin(a_), 0)); tube('mark', c + V3((0, 0, .043)) + d*.0385, c + V3((0, 0, .050)) + d*.0365, .0012, seg=4)

# ------------------------------------------------------------------------------------------------ the windscreen
def screen():
    N = 56
    def plan(a, h):                                         # a 0..1 port to starboard; h 0..1 up the glass, raked aft
        t = 2*a - 1; s = 1 if t > 0 else -1; q = abs(t)
        # the front's arc, then the wings straight aft beside the cockpit
        k = min(1.0, q/.70); ang = k*math.pi/2
        x = .925*math.sin(ang)**.92; y = .42 + .56*math.cos(ang)**.80
        if q > .70: y = .42 - (q - .70)/.30*.62; x = .925 + .012*(q - .70)/.30
        zb = lines(min(y, 3.0))[3][1] + (.055 if q > .55 else .055 + .115*ease((.55 - q)/.5))
        tall = .40*(1 - .86*ease((q - .66)/.34)**1.3)
        lean_ = (.30*(1 - k**3))
        return V3((s*(x - .055*h*k), y - lean_*h, zb + tall*h - .012*h*h))
    us = lin(N); vs = lin(4)
    grid('glass', plan, us, vs, False); grid('glass', plan, us, vs, True)
    top = [plan(u, 1) for u in us]; bot = [plan(u, 0) for u in us]
    for a, b in zip(top, top[1:]): tube('steel', a, b, .0125, seg=10, caps=False)
    for p in (top[0], top[-1]): ball('steel', p, .0125, 10, 6)
    for a, b in zip(bot, bot[1:]): tube('rubber', a, b, .013, seg=8, caps=False); tube('steel', a + V3((0, 0, .012)), b + V3((0, 0, .012)), .0075, seg=8, caps=False)
    for u in (0, .15, .385, .615, .85, 1):                  # the uprights; the middle pane opens on its hinges
        for j in range(4): tube('steel', plan(u, j/4), plan(u, (j + 1)/4), .0095, seg=10, caps=False)
    with zone('d40_screen'):
        for h in (.25, .75): p = plan(.385, h); tube('steel', p - V3((0, 0, .022)), p + V3((0, 0, .022)), .014, seg=12)
        p = plan(.615, .5); cbox('steel', p - V3((.016, .012, .010)), p + V3((.012, .012, .010)), .004)
        # the wiper before the helm
        a, b = plan(.70, .02) + V3((0, .02, .01)), plan(.655, .80) + V3((0, .012, .012)); tube('gloss', a - V3((0, 0, .02)), a + V3((0, .0, .015)), .016, seg=14); tube('gloss', a, a.lerp(b, .62), .005, seg=8); tube('rubber', a.lerp(b, .30), b, .0045, seg=6)

# ------------------------------------------------------------------------------------------------ what moves
def wheel():
    tilt = .62; ax = V3((0, -math.cos(tilt), math.sin(tilt))); hub = V3((.36, .17, 1.12))
    u = V3((1, 0, 0)); v = ax.cross(u).normalized(); R = .185
    def rim(a, r=0.0): return hub + (u*math.cos(a) + v*math.sin(a))*(R + r)
    n = 72                                                 # leather, thicker where the hands lie
    hoop('dashpad', [rim(TAU*i/n) for i in range(n)], lambda i: .0158 + .0026*bump(math.sin(TAU*i/n)*R, .06), 16)
    with zone('wheel'):
        for i in range(12): a = TAU*(i + .5)/12; stitches('stitch', [rim(a + d) - (u*math.cos(a) + v*math.sin(a))*.0168 for d in (-.24, -.12, 0, .12, .24)], .014, .0012)
        for i in (0, 1): a = math.pi*i; tube('stitch', rim(a - .012), rim(a + .012), .0188, seg=14)
    for a0 in (0, 180, 270):                               # three spokes, each a pair of bars with a web between
        a = math.radians(a0); d = u*math.cos(a) + v*math.sin(a); e = ax.cross(d)
        for s in (-1, 1): beam('steel', hub + d*.036 + e*s*.022 - ax*.010, hub + d*(R - .010) + e*s*.012, .011, .007, .002)
        beam('gloss', hub + d*.036 - ax*.014, hub + d*.092 - ax*.011, .046, .004, .001)
    tube('gloss', hub - ax*.034, hub + ax*.006, .050, .046, seg=32); tube('steel', hub + ax*.006, hub + ax*.010, .046, .043, seg=32); tube('gloss', hub + ax*.010, hub + ax*.013, .039, .034, seg=30)
    tube('accent', hub + ax*.0131, hub + ax*.0145, .017, seg=24)
    tube('gloss', hub - ax*.16, hub - ax*.03, .034, .028, seg=22); tube('gloss', hub - ax*.235, hub - ax*.15, .058, .036, seg=26)
def lever():
    # one lever an engine, side by side; they swing about (.735, .06, .72) (speedboat.cpp Rig::Lever)
    p = V3((.735, .06, .72))
    for s in (-1, 1):
        a = p + V3((s*.017, 0, .02)); b = a + V3((0, .012, .115)); tube('steel', a, b, .0085, .0070, seg=12)
        cbox('gloss', b + V3((-.0145, -.020, -.006)), b + V3((.0145, .022, .034)), .009); cbox('satin', b + V3((-.0148, -.004, .010)), b + V3((.0148, .006, .016)), .001)
    q = p + V3((-.034, -.004, .148)); tube('ledred', q, q - V3((.0045, 0, 0)), .006, seg=12)
def lever_box():
    c = V3((.735, .06, .705))
    cbox('gloss', (.672, -.035, .640), (.798, .165, .712), .014)
    for s in (-1, 1): tube('gloss', c + V3((s*.003, 0, 0)), c + V3((s*.030, 0, 0)), .050, seg=36); tube('steel', c + V3((s*.030, 0, 0)), c + V3((s*.0325, 0, 0)), .046, .040, seg=34)
    tube('steel', c - V3((.0028, 0, 0)), c + V3((.0028, 0, 0)), .0515, seg=36)

# ------------------------------------------------------------------------------------------------ outside, over the cabin
def sunpad():
    def deck(x, y):
        q = lines(y)[3]; u = 1 - abs(x)/max(q[0], .05)
        return q[1] + .055*math.sin(min(1, u*1.6)*math.pi/2) + .09*math.sin(u*math.pi/2)*min(1, (3.45 - y)/1.2)
    # the anchor locker's lid and the coiled line lie on the deck's slope
    a, b = V3((0, 2.62, deck(0, 2.62))), V3((0, 2.92, deck(0, 2.92))); ey = (b - a).normalized(); m = a.lerp(b, .5); n = V3((1, 0, 0)).cross(ey)
    low = min(deck(.16, y) - deck(0, y) for y in (2.62, 2.92))
    plate('gel', m + n*(low - .004), (1, 0, 0), ey, .32, .30, .04, .016 - low); plate('steel', m - ey*.115 + n*.012, (1, 0, 0), ey, .06, .035, .008, .003)
    for k in range(5):
        r = .125 - .012*k; hoop('rope', [V3((x, y, deck(x, y) + .009 + .019*k)) for x, y in [(.27 + r*math.cos(t), 2.40 + r*math.sin(t)) for t in [TAU*j/28 for j in range(28)]]], .0095, 7)
    def lay(p): return V3((p.x, p.y, p.z + deck(p.x, p.y) - .004))
    for s in (-1, 1):
        def taper(u, v, px, py, s=s): f = 1 - .30*ease((v - .25)/.75); return ((px + .006)*f if s > 0 else -(.50 + .006 - px)*f, py)
        pad('vinyl', (0, 1.18, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1), .50, 1.06, .060, rows=[k/7 for k in range(1, 7)], corner=.06, roll=.045, plan=taper, bend=lay, pipe_='accentvinyl', K=8, stitch_='stitchdark')
    # the cabin's lights: a long dark window in each topside, in a steel frame
    for s in (-1, 1):
        def U(y, u):
            _, _, k, q = lines(y); return V3((s*(mix(k[0], q[0], u) + .004), y, mix(k[1], q[1], u)))
        a, b = .70, 1.95
        def win(t, v): y = mix(a, b, t); e = math.sqrt(max(0.0, 1 - abs(2*t - 1)**5)); return U(y + .10*(v - .5), .56 + (v - .5)*.44*e)
        ts = [0, .005, .02, .05, .1] + [k/10 for k in range(2, 9)] + [.9, .95, .98, .995, 1]
        grid('tinted', win, ts, lin(3), s < 0)
        ring = [win(t, 0) for t in ts] + [win(t, 1) for t in ts[::-1]]
        for p, q in zip(ring, ring[1:] + ring[:1]): tube('steel', p, q, .0065, seg=8, caps=False)
        # louvres for the engine well, aft
        for k in range(6):
            y = -2.98 + .062*k; p, q = U(y, .40), U(y + .035, .80); tube('trim', p, q, .009, seg=8)

with zone('hull'): floor()
with zone('d160_inside'):
    liner(); lounge(); dash()
    for x in (-.36, .36): helm_seat(x)
    lever_box()
with zone('hull'): screen(); sunpad()
with zone('wheel'): wheel()
with zone('lever'): lever()

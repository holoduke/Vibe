"""Shapes for the clifftop viewpoint: flags cut to any outline, masonry, railings, street furniture, a bicycle.
Executed by make_viewpoint.py after tools/beach/beach_lib.py. X east, Y north, Z up, metres."""
cos, sin, pi = math.cos, math.sin, math.pi
glyphs, fine, base = {}, {}, G
UP = Vector((0, 0, 1))


class close:
    """What is only drawn from near by: its own model file."""
    def __enter__(self):
        global G
        self.old, G = G, fine
    def __exit__(self, *a):
        global G
        G = self.old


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
    for t in glyphs[key]: tri(m, *[place(u, v) for u, v in t])


def raised(body, m, size, place, out, depth=.02, limit=99):
    """Cut-out letters standing `depth` off a face: the front, and sides along every free edge."""
    text(body, m, size, lambda u, v: place(u, v)+out*depth, limit)
    edges = {}
    for t in glyphs[(body, size, limit, 'CENTER')]:
        for i in range(3):
            a, b = t[i], t[(i+1) % 3]
            ka, kb = tuple(round(c, 4) for c in a), tuple(round(c, 4) for c in b)
            if (kb, ka) in edges: del edges[(kb, ka)]
            else: edges[(ka, kb)] = (a, b)
    for a, b in edges.values(): quad(m, place(*a), place(*b), place(*b)+out*depth, place(*a)+out*depth)


# ---------------------------------------------------------------- paving
def clip(poly, a, b):
    """The part of a convex outline left of the line a -> b (all outlines run anticlockwise)."""
    out, n = [], len(poly)
    side = lambda p: (b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0])
    for i in range(n):
        p, q = poly[i], poly[(i+1) % n]
        sp, sq = side(p), side(q)
        if sp >= 0: out.append(p)
        if (sp > 0) != (sq > 0) and abs(sp-sq) > 1e-9:
            t = sp/(sp-sq)
            out.append((p[0]+(q[0]-p[0])*t, p[1]+(q[1]-p[1])*t))
    clean = []
    for p in out:
        if not clean or math.dist(p, clean[-1]) > .004: clean.append(p)
    if len(clean) > 1 and math.dist(clean[0], clean[-1]) < .004: clean.pop()
    return clean


def area(p): return sum(p[i][0]*p[(i+1) % len(p)][1]-p[(i+1) % len(p)][0]*p[i][1] for i in range(len(p)))/2


def inset(poly, d):
    n, out = len(poly), []
    for i in range(n):
        a, b, c = Vector(poly[i-1]), Vector(poly[i]), Vector(poly[(i+1) % n])
        u, v = (b-a).normalized(), (c-b).normalized()
        nu, nv = Vector((-u.y, u.x)), Vector((-v.y, v.x))
        m = nu+nv
        if m.length < .2: return None
        m = m.normalized()
        out.append(tuple(b+m*(d/max(m.dot(nu), .35))))
    return out if area(out) > .002 else None


def flag(m, poly, z, drop=.03, edge=.007):
    """One flagstone: its top, a rounded edge and short sides down into the joint. z(x, y) the level."""
    top = inset(poly, edge)
    if not top: return
    n = len(poly)
    P = [Vector((x, y, z(x, y))) for x, y in top]
    Q = [Vector((x, y, z(x, y)-edge*.75)) for x, y in poly]
    for i in range(1, n-1): tri(m, P[0], P[i], P[i+1])
    for i in range(n):
        j = (i+1) % n
        e = (Q[j]-Q[i]); o = Vector((e.y, -e.x, 0)).normalized()
        quad(m, Q[i], Q[j], P[j], P[i], n=[o+UP*.4, o+UP*.4, UP, UP])
        quad(m, Q[i]-UP*drop, Q[j]-UP*drop, Q[j], Q[i])


def paving(poly, z, seed, mats, course=(.45, .75), stone=(.55, 1.25), joint=.011, turn=0, holes=()):
    """Random flags in level courses inside a convex outline; `turn`: the courses' direction in degrees."""
    rnd = random.Random(seed)
    a = math.radians(turn)
    to = lambda p: (p[0]*cos(a)+p[1]*sin(a), -p[0]*sin(a)+p[1]*cos(a))
    fro = lambda p: (p[0]*cos(a)-p[1]*sin(a), p[0]*sin(a)+p[1]*cos(a))
    L = [to(p) for p in poly]
    x0, x1 = min(p[0] for p in L), max(p[0] for p in L)
    y, y1 = min(p[1] for p in L), max(p[1] for p in L)
    while y < y1-.02:
        h = rnd.uniform(*course)
        if y1-y-h < .22: h = y1-y
        x = x0-rnd.uniform(0, .8)
        while x < x1:
            w = rnd.uniform(*stone)
            cell = [(x+joint/2, y+joint/2), (x+w-joint/2, y+joint/2), (x+w-joint/2, y+h-joint/2), (x+joint/2, y+h-joint/2)]
            for i in range(len(L)): 
                if len(cell) > 2: cell = clip(cell, L[i], L[(i+1) % len(L)])
            if len(cell) > 2 and area(cell) > .012:
                lift = rnd.uniform(-.0025, .0025)
                flag(rnd.choice(mats), [fro(p) for p in cell], lambda u, v, l=lift: z(u, v)+l)
            x += w
        y += h
    # the bed under the joints
    P = [Vector((px, py, z(px, py)-.018)) for px, py in poly]
    for i in range(1, len(P)-1): tri('joint', P[0], P[i], P[i+1])


# ---------------------------------------------------------------- masonry
def wall(a, b, z0, z1, seed, thick=.34, mats=('sand', 'sand', 'sand_b', 'sand_c'), course=(.24, .38), stone=(.38, .95)):
    """A wall of coursed blocks from a to b; its face is on the right of the way a -> b."""
    rnd = random.Random(seed)
    a, b = Vector((a[0], a[1], 0)), Vector((b[0], b[1], 0))
    d = (b-a); L = d.length; d.normalize()
    o = Vector((d.y, -d.x, 0))
    z = z1
    while z > z0+.02:
        h = min(rnd.uniform(*course), z-z0)
        s = 0
        while s < L-.01:
            w = rnd.uniform(*stone)
            if L-s-w < .25: w = L-s
            e, g = rnd.uniform(-.012, .022), .006
            q = [a+d*(s+g)+UP*(z-h+g), a+d*(s+w-g)+UP*(z-h+g), a+d*(s+w-g)+UP*(z-g), a+d*(s+g)+UP*(z-g)]
            m, c = rnd.choice(mats), (q[0]+q[2])/2
            f = [p+(c-p).normalized()*.028+o*e for p in q]
            back = [p-o*.05 for p in q]
            # the dressed face stands a little proud; two tilts so that no two catch the sun alike
            t = Vector((rnd.uniform(-.05, .05), rnd.uniform(-.05, .05), rnd.uniform(-.05, .05)))
            quad(m, *f, n=[o+t]*4)
            for i in range(4):
                j = (i+1) % 4
                side = ((q[i]+q[j])/2-c).normalized()
                quad(m, q[i], q[j], f[j], f[i], n=[side+o*.7, side+o*.7, o, o])
                quad(m, back[i], back[j], q[j], q[i])
            s += w
        z -= h
    p = [a-o*.035+UP*z0, b-o*.035+UP*z0, b-o*.035+UP*z1, a-o*.035+UP*z1]
    quad('mortar', *p)


def solid_line(a, b, z0, z1, half=.12, step=.9):
    """Colliders along a slanting line: a row of short boxes."""
    a, b = Vector(a), Vector(b)
    if abs(a.x-b.x) < .02 or abs(a.y-b.y) < .02: n = 1
    else: n = max(1, math.ceil((b-a).length/step))
    for i in range(n):
        p, q = a.lerp(b, i/n), a.lerp(b, (i+1)/n)
        BOX((min(p.x, q.x)-half, min(p.y, q.y)-half, min(p.z, q.z)+z0), (max(p.x, q.x)+half, max(p.y, q.y)+half, max(p.z, q.z)+z1))


# ---------------------------------------------------------------- railings
def bar_rail(a, b, first=True, last=True):
    """A steel railing with upright bars 11 cm apart (nothing to climb on) under a broad oak rail to lean on."""
    a, b = Vector(a), Vector(b)
    d = b-a; L = Vector((d.x, d.y, 0)).length; d = d/L
    n = max(1, round(L/1.85))
    turn = math.degrees(math.atan2(d.y, d.x))
    for i in range(n+1):
        if (i == 0 and not first) or (i == n and not last): continue
        p = a+d*(L*i/n)
        with at(p.x, p.y, p.z, turn):
            block('steel', 0, 0, 0, .13, .11, .012, .003)
            block('iron', 0, 0, .01, .022, .07, 1.07, .004)
            block('iron', 0, 0, 1.06, .16, .06, .012)
            with close():
                for sx in (-.045, .045):
                    for sy in (-.036, .036): tube('zinc', (sx, sy, .012), (sx, sy, .024), .010, seg=6)
    for z, w, h in ((.095, .042, .014), (1.0, .042, .014)): beam('iron', a+UP*z, b+UP*z, w, h, .002)
    beam('oak', a+UP*1.105, b+UP*1.105, .145, .058, .014)
    k = max(2, round(L/.112))
    for i in range(1, k):
        p = a+d*(L*i/k)
        tube('iron', p+UP*.10, p+UP*.995, .0065, seg=5, caps=False)
    solid_line(a, b, -.05, 1.16)


def glass_rail(a, b, first=True, last=True):
    """The skywalk's railing: laminated panes between slim posts under a steel handrail."""
    a, b = Vector(a), Vector(b)
    d = b-a; L = d.length; d = d/L
    o = Vector((d.y, -d.x, 0))
    n = max(1, round(L/1.45))
    turn = math.degrees(math.atan2(d.y, d.x))
    for i in range(n+1):
        if (i == 0 and not first) or (i == n and not last): continue
        p = a+d*(L*i/n)
        with at(p.x, p.y, p.z, turn):
            block('steel', 0, 0, -.16, .016, .085, 1.27, .003)
            with close():
                for z in (.16, .94):
                    for s in (-1, 1): block('zinc', s*.032, 0, z, .05, .042, .045, .006)
    for i in range(n):
        p, q = a+d*(L*i/n+.045), a+d*(L*(i+1)/n-.045)
        for s in (-1, 1):
            f = [p+o*s*.0085+UP*.07, q+o*s*.0085+UP*.07, q+o*s*.0085+UP*1.03, p+o*s*.0085+UP*1.03]
            quad('glass', *(f if s > 0 else f[::-1]))
        box_top = [p+o*.0085+UP*1.03, q+o*.0085+UP*1.03, q-o*.0085+UP*1.03, p-o*.0085+UP*1.03]
        quad('rim', *box_top)
    tube('steel', a+UP*1.115, b+UP*1.115, .024, seg=12)
    ball('steel', b+UP*1.115, .024, 12, 6)
    solid_line(a, b, -.05, 1.16)


# ---------------------------------------------------------------- furniture
def bench(x, y, z, turn, w=1.9, kind='spotseat'):
    """Oak slats on two sandstone cheeks, a raked back. Its front looks to the frame's -y."""
    with at(x, y, z, turn):
        for s in (-1, 1):
            block('sand', s*(w/2-.28), .02, -.12, .22, .46, .53, .018)
            block('iron', s*(w/2-.28), .02, .41, .05, .50, .012, .002)
            beam('iron', (s*(w/2-.28), .20, .41), (s*(w/2-.28), .36, .90), .05, .018, .003)
        for i in range(5): block('oak', 0, -.20+i*.098, .422, w, .086, .038, .007)
        for i in range(3):
            t = (.16+i*.17)
            beam('oak', (-w/2, .215+t*.327-.02, .43+t), (w/2, .215+t*.327-.02, .43+t), .034, .125, .007)
        for s in (-1, 1): 
            with close(): block('zinc', s*(w/2-.28), -.235, .462, .03, .012, .003)
        BOX((-w/2, -.25, 0), (w/2, .30, .46)); BOX((-w/2, .22, .46), (w/2, .42, .95))
        k = 2 if w < 2.1 else 3
        for i in range(k): SEAT(kind, (((i-(k-1)/2)*.68), -.02, .46), (0, -1))


def picnic(x, y, z, turn):
    with at(x, y, z, turn):
        for i in range(6): block('oak', 0, -.36+i*.145, .72, 1.9, .135, .042, .008)
        for s in (-1, 1):
            for j in range(3): block('oak', 0, s*(.72+(j-1)*.125), .43, 1.9, .115, .04, .008)
            for t in (-1, 1): beam('post', (s*.66, t*.68, 0), (s*.66, t*.20, .72), .05, .10, .01)
            beam('post', (s*.66, -.86, .405), (s*.66, .86, .405), .05, .09, .008)
            beam('post', (s*.66, -.42, .695), (s*.66, .42, .695), .05, .07, .008)
        beam('post', (-.63, 0, .44), (-.1, 0, .69), .045, .07, .006); beam('post', (.63, 0, .44), (.1, 0, .69), .045, .07, .006)
        BOX((-.95, -.45, 0), (.95, .45, .76)); BOX((-.95, -.92, 0), (.95, .92, .46))
        for s in (-1, 1):
            for u in (-.45, .45): SEAT('spotseat', (u, s*.72, .47), (0, -s))


def telescope(x, y, z, turn):
    """A coin telescope: a cast column with a coin box, a fork and one long tube that tilts. It looks to +y."""
    with at(x, y, z, turn):
        lathe('blue', (0, 0, 0), [(.215, 0), (.215, .03), (.20, .045), (.10, .085), (.078, .16), (.066, .22), (.060, .78), (.074, .80), (.074, .84), (.060, .86), (.060, .93), (.105, .985), (.105, 1.03), (.045, 1.05)], 26)
        for i in range(6):
            q = Vector((.165*cos(TAU*i/6), .165*sin(TAU*i/6), .04))
            with close(): tube('zinc', q, q+UP*.016, .013, seg=6)
        block('blue', 0, -.115, .74, .17, .13, .27, .02)
        with close():
            block('steel', 0, -.183, .86, .10, .008, .10, .002)
            block('ink', 0, -.188, .905, .005, .003, .034)
            block('ink', 0, -.183, .775, .07, .006, .045)
            text('1', 'white', .035, lambda u, v: Vector((u-.03, -.1885, .945+v)))
        block('step', 0, -.52, 0, .52, .36, .20, .012)
        with close():
            for k in range(6): block('rubber', 0, -.66+k*.055, .20, .46, .022, .004)
        for s in (-1, 1):
            beam('blue', (s*.055, 0, 1.03), (s*.125, 0, 1.13), .05, .035, .008)
            beam('blue', (s*.125, 0, 1.10), (s*.125, 0, 1.36), .05, .03, .008)
            tube('steel', (s*.10, 0, 1.33), (s*.165, 0, 1.33), .038, seg=16)
        d, u = Vector((0, .978, -.207)), Vector((0, .207, .978))
        c = Vector((0, .02, 1.33))
        tube('cream', c-d*.27, c+d*.24, .072, .088, 26)
        tube('cream', c+d*.24, c+d*.43, .098, .100, 26)
        for t in (-.27, -.02, .235): tube('brass', c+d*t, c+d*(t+.018), .080+.018*(t+.27)/.5+.004, seg=26)
        tube('brass', c+d*.425, c+d*.44, .104, seg=26)
        tube('lens', c+d*.441, c+d*.4425, .088, seg=26)
        tube('ink', c-d*.36, c-d*.27, .034, .052, 18)
        tube('rubber', c-d*.40, c-d*.36, .045, .036, 18)
        tube('blue', c+u*.105-d*.12, c+u*.105+d*.10, .016, seg=12)
        BOX((-.2, -.2, 0), (.2, .25, 1.45)); BOX((-.26, -.70, 0), (.26, -.34, .20))


def litter_bin(x, y, z, turn=0):
    with at(x, y, z, turn):
        lathe('iron', (0, 0, 0), [(.20, 0), (.20, .05), (.235, .06), (.25, .78), (.262, .79), (.262, .83), (.245, .84)], 24, cap1=False)
        for i in range(22):
            a = TAU*i/22
            beam('oak', (.252*cos(a), .252*sin(a), .09), (.268*cos(a), .268*sin(a), .74), .056, .02, .004)
        lathe('iron', (0, 0, .84), [(.245, 0), (.17, .012), (.165, -.10)], 24, False, False)
        for a in (pi/4, 3*pi/4, 5*pi/4, 7*pi/4): tube('iron', (.23*cos(a), .23*sin(a), .82), (.23*cos(a), .23*sin(a), 1.0), .009, seg=6)
        lathe('iron', (0, 0, .99), [(.29, 0), (.29, .015), (.22, .05), (.05, .075)], 24)
        text('LITTER', 'cream', .06, lambda u, v: Vector((.2725*sin(u/.27), -.2725*cos(u/.27), .44+v)))
        BOX((-.26, -.26, 0), (.26, .26, 1.05))


def bollard(x, y, z, light=True):
    lathe('iron', (x, y, z-.2), [(.085, 0), (.085, .22), (.065, .225), (.065, .92)], 18)
    lathe('lampglass', (x, y, z+.72), [(.058, 0), (.058, .10)], 18, False, False)
    for i in range(4):
        a = TAU*(i+.5)/4
        tube('iron', (x+.061*cos(a), y+.061*sin(a), z+.71), (x+.061*cos(a), y+.061*sin(a), z+.83), .006, seg=6)
    lathe('iron', (x, y, z+.82), [(.078, 0), (.082, .012), (.078, .03), (.02, .045)], 18)
    BOX((x-.08, y-.08, z), (x+.08, y+.08, z+.87))
    if light: LIGHT((x, y, z+.95))


def boulder(x, y, z, r, seed):
    blob('rock', (x, y, z+r*.18), r*1.2, r*.95, r*.78, seed, 18, 11, .2)
    BOX((x-r, y-r*.8, z-.2), (x+r, y+r*.8, z+r*.62))


def planter(x0, y0, x1, y1, z, seed):
    """A dry-stone bed of clifftop plants."""
    h = .46
    P = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    for i in range(4): wall(P[i], P[(i+1) % 4], z-.15, z+h, seed+i, course=(.13, .2), stone=(.25, .55))
    t = .3
    for a, b in (((x0-.02, y0-.02), (x1+.02, y0+t)), ((x0-.02, y1-t), (x1+.02, y1+.02)), ((x0-.02, y0+t), (x0+t, y1-t)), ((x1-t, y0+t), (x1+.02, y1-t))):
        n = max(1, round(max(b[0]-a[0], b[1]-a[1])/.8)); lx = b[0]-a[0] > b[1]-a[1]
        for i in range(n):
            p = [a[0]+(b[0]-a[0])*i/n+.005, a[1]+.0] if lx else [a[0], a[1]+(b[1]-a[1])*i/n+.005]
            q = [a[0]+(b[0]-a[0])*(i+1)/n-.005, b[1]] if lx else [b[0], a[1]+(b[1]-a[1])*(i+1)/n-.005]
            cbox('sand_c' if (i+seed) % 3 else 'sand', (p[0], p[1], z+h), (q[0], q[1], z+h+.07), .014)
    box('soil', (x0+t-.02, y0+t-.02, z), (x1-t+.02, y1-t+.02, z+h-.03))
    BOX((x0, y0, z-.2), (x1, y1, z+h+.05))
    records.append('planter %.2f %.2f %.2f %.2f %.2f out mixed' % (x0+t, -y1+t, x1-t, -y0-t, z+h-.03))


def torus(m, c, axis, R, r, n=30, k=7):
    axis = Vector(axis).normalized(); u, v = _frame(axis); c = Vector(c)
    P = lambda i, j: (lambda e: (c+e*(R+r*cos(TAU*j/k))+axis*r*sin(TAU*j/k), e*cos(TAU*j/k)+axis*sin(TAU*j/k)))(u*cos(TAU*i/n)+v*sin(TAU*i/n))
    for i in range(n):
        for j in range(k):
            q = [P(i, j), P(i+1, j), P(i+1, j+1), P(i, j+1)]
            f = (q[1][0]-q[0][0]).cross(q[2][0]-q[0][0])
            if f.dot(q[0][1]) < 0: q.reverse()
            quad(m, *[a for a, _ in q], n=[b for _, b in q])


def bicycle(x, y, z, turn, paint, lean=6):
    """A touring bicycle; its front to the frame's +y."""
    with at(x, y, z, turn):
        XF.append(XF[-1] @ Matrix.Rotation(math.radians(lean), 4, 'Y'))
        R, rear, front, bb = .335, Vector((0, -.51, .35)), Vector((0, .53, .35)), Vector((0, -.08, .29))
        for w in (rear, front):
            torus('rubber', w, (1, 0, 0), R, .019, 34, 6); torus('zinc', w, (1, 0, 0), R-.024, .010, 34, 5)
            tube('zinc', w-Vector((.035, 0, 0)), w+Vector((.035, 0, 0)), .017, seg=10)
            for i in range(16):
                a = TAU*i/16
                tube('zinc', w+Vector((.02*(-1)**i, .015*cos(a), .015*sin(a))), w+Vector((0, (R-.03)*cos(a+.2*(-1)**i), (R-.03)*sin(a+.2*(-1)**i))), .0011, seg=3, caps=False)
        seat, head, crown = Vector((0, -.25, .80)), Vector((0, .36, .84)), Vector((0, .41, .70))
        for a, b, r in ((bb, seat, .016), (bb, crown, .019), (seat-Vector((0, .01, .04)), head, .015), (head+Vector((0, -.02, .05)), crown, .019)): tube(paint, a, b, r, seg=10)
        for s in (-1, 1):
            e = Vector((s*.05, 0, 0))
            tube(paint, bb+e*.5, rear+e, .009, seg=8); tube(paint, seat+e*.3-UP*.03, rear+e, .008, seg=8)
            tube(paint, crown+e*.8, front+e, .012, .009, 8)
        tube('zinc', seat, seat+Vector((0, -.045, .14)), .013, seg=10)
        beam('ink', seat+Vector((0, -.19, .155)), seat+Vector((0, .0, .16)), .135, .045, .015); beam('ink', seat+Vector((0, 0, .16)), seat+Vector((0, .11, .155)), .05, .035, .012)
        tube('zinc', head+Vector((0, -.02, .05)), head+Vector((0, -.045, .15)), .013, seg=10)
        h = head+Vector((0, .02, .16))
        tube('zinc', head+Vector((0, -.045, .15)), h, .013, seg=8)
        for s in (-1, 1):
            tube('zinc', h, h+Vector((s*.20, .01, .015)), .012, seg=8); tube('zinc', h+Vector((s*.20, .01, .015)), h+Vector((s*.30, -.06, .02)), .012, seg=8)
            tube('ink', h+Vector((s*.235, -.015, .017)), h+Vector((s*.31, -.067, .02)), .017, seg=8)
        tube('zinc', bb-Vector((.045, 0, 0)), bb-Vector((.05, 0, 0)), .095, seg=22); tube('zinc', rear-Vector((.045, 0, 0)), rear-Vector((.05, 0, 0)), .038, seg=14)
        for s in (-1, 1):
            tube('ink', bb+Vector((-.047, 0, s*.092)), rear+Vector((-.047, 0, s*.037)), .005, seg=4)
            tube('zinc', bb+Vector((s*.055, 0, 0)), bb+Vector((s*.065, s*.12, -s*.12)), .010, seg=6); block('ink', s*.11, bb.y+s*.12, bb.z-s*.12-.01, .085, .06, .022, .004)
        for k in range(4): beam('zinc', rear+Vector((-.06+k*.04, -.12, .39)), rear+Vector((-.06+k*.04, .24, .39)), .009, .009, 0)
        XF.pop()
        BOX((-.3, -.85, 0), (.3, .87, 1.0))

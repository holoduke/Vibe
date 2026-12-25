# THE CARGO SHIP'S TOOLS (run by make_cargo_ship.py after beach_lib.py and harbor_kit.py). The ship's own frame, in metres:
# x forward (bow +48, transom -48), y to port, z up from the waterline she floats at. All paint is laid by the ship's own
# metres: u along her, v downward from the waterline (shaders/naval_finish.glsl puts plates, welds, runs of rust and the
# waterline's stain by them), so nothing swims when she moves.
SHIP = ('haze', 'foul', 'nonskid', 'dark', 'lining', 'lino')
_tri = tri
def tri(g, a, b, c, n=None, uv=None, along=None):
    if uv is None and g in SHIP:
        P = [W(p) for p in (a, b, c)]; f = (P[1] - P[0]).cross(P[2] - P[0])
        if f.length < 1e-12: return
        f.normalize()
        if abs(f.z) > .8: uv = [(p.x, p.y) for p in P]
        elif abs(f.y) > abs(f.x): uv = [(p.x, -p.z) for p in P]
        else: uv = [(p.y, -p.z) for p in P]
    _tri(g, a, b, c, n, uv, along)

def BOX(lo, hi):
    """A collider of the ship (not cut up, as the places' are: she is small)."""
    cs = [W((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
    BOXES.append(tuple(f(c[i] for c in cs) for f in (min, max) for i in range(3)))
LAMPS = []
def LAMP(p, reach, col, power, kind='room', d=(0, 0, -1), cone=0):
    """A lamp of the ship: kind room (burns by day too), deck (at night)."""
    q = W(p); e = (XF[-1].to_3x3() @ Vector(d)).normalized(); LAMPS.append((kind, q.x, q.y, q.z, reach, col, power, e.x, e.y, e.z, cone))
def fine(name, m): return zone('d%d_%s' % (m, name))

# ---- the printed sheet (make_ship_tex.py): x0 y0 x1 y1 of 2048
SHEET = {'console': (0, 0, 1024, 768), 'radar': (1024, 0, 2048, 768), 'mimic': (0, 768, 1024, 1536), 'chart': (1024, 768, 2048, 1536), 'board': (0, 1536, 1365, 2048), 'coast': (1365, 1536, 2048, 2048)}
def pic(cell, a, b, c, d, g='sheet', part=(0, 0, 1, 1)):
    """A cell on a quad: a lower left, b lower right, c upper right, d upper left as one looks at it."""
    x0, y0, x1, y1 = [(v + (3 if i < 2 else -3))/2048 for i, v in enumerate(SHEET[cell])]; w, h = x1 - x0, y1 - y0
    x0, y0, x1, y1 = x0 + w*part[0], y0 + h*part[1], x0 + w*part[2], y0 + h*part[3]
    tri(g, a, b, c, uv=[(x0, y1), (x1, y1), (x1, y0)]); tri(g, a, c, d, uv=[(x0, y1), (x1, y0), (x0, y0)])

_text = {}
def text2d(body, bold=.0):
    if (body, bold) not in _text:
        d = bpy.data.curves.new('t', 'FONT'); d.body = body; d.align_x = 'CENTER'; d.align_y = 'CENTER'; d.size = 1; d.offset = bold; d.resolution_u = 3
        o = bpy.data.objects.new('t', d); bpy.context.collection.objects.link(o); bpy.context.view_layer.update(); m = o.to_mesh(); m.calc_loop_triangles()
        _text[body, bold] = [[tuple(m.vertices[i].co[:2]) for i in t.vertices] for t in m.loop_triangles]
        o.to_mesh_clear(); bpy.data.objects.remove(o, do_unlink=True)
    return _text[body, bold]
def words(g, body, o, right, up, size, bold=.012):
    """Lettering on a plane: o its middle, `right` and `up` as the reader sees them."""
    o, r, u = Vector(o), Vector(right).normalized(), Vector(up).normalized(); n = r.cross(u)
    for t in text2d(body, bold):
        P = [o + r*(x*size) + u*(y*size) for x, y in t]
        if (P[1] - P[0]).cross(P[2] - P[0]).dot(n) < 0: P.reverse()
        tri(g, *P)

# ---- walls and decks with holes in them
def cuts(lo, hi, holes, i):
    return sorted({lo, hi} | {min(max(h[k], lo), hi) for h in holes for k in (i, i + 1)})
def in_hole(a, b, holes): return any(h[0] - 1e-6 < a < h[1] + 1e-6 and h[2] - 1e-6 < b < h[3] + 1e-6 for h in holes)
def wall(a, b, z0, z1, holes=(), out='haze', inn='lining', t=.12, lean=0.0, sill=0.0, glass='glass', solid_=True, frame='grey'):
    """A bulkhead from a to b (seen from outside it runs to the right; outside is on its right hand going a -> b, local -y).
    holes: (x0, x1, z0, z1, kind) along it - 'win' a window with its glass, 'door' an open doorway, 'gap' nothing."""
    a, b = Vector((a[0], a[1], 0)), Vector((b[0], b[1], 0)); L = (b - a).length; turn = math.degrees(math.atan2(b.y - a.y, b.x - a.x))
    y = lambda z: -lean*max(0.0, z - sill)
    with at(a.x, a.y, 0, turn):
        X, Z = cuts(0, L, holes, 0), cuts(z0, z1, holes, 2)
        if lean and z0 < sill < z1: Z = sorted(set(Z) | {sill})
        for x0, x1 in zip(X, X[1:]):
            for c, d in zip(Z, Z[1:]):
                if in_hole((x0 + x1)/2, (c + d)/2, holes): continue
                if out: quad(out, (x0, y(c), c), (x1, y(c), c), (x1, y(d), d), (x0, y(d), d))
                if inn: quad(inn, (x1, y(c) + t, c), (x0, y(c) + t, c), (x0, y(d) + t, d), (x1, y(d) + t, d))
        for x0, x1, c, d, kind in holes:                     # the reveals, the frames, the glass
            g = out or inn
            quad(g, (x0, y(c), c), (x0, y(d), d), (x0, y(d) + t, d), (x0, y(c) + t, c)); quad(g, (x1, y(c), c), (x1, y(c) + t, c), (x1, y(d) + t, d), (x1, y(d), d))
            quad(g, (x0, y(d), d), (x1, y(d), d), (x1, y(d) + t, d), (x0, y(d) + t, d))
            if c > z0 + .01: quad(g, (x0, y(c), c), (x0, y(c) + t, c), (x1, y(c) + t, c), (x1, y(c), c))
            w = .045 if kind == 'win' else .06
            if kind != 'gap':
                for f, s in ((0, -1), (t, 1)):
                    P = [(x0, c), (x1, c), (x1, d), (x0, d)] if kind == 'win' else [(x1, c), (x1, d), (x0, d), (x0, c)]
                    for (p, q), (r, u) in zip(P, P[1:] + (P[:1] if kind == 'win' else [])):
                        beam(frame, (p, y(q) + f + s*.012, q), (r, y(u) + f + s*.012, u), w, .03, .004) if p == r else beam(frame, (p, y(q) + f + s*.012, q), (r, y(u) + f + s*.012, u), .03, w, .004)
            if kind == 'win': quad2(glass, (x0, y(c) + t*.5, c), (x1, y(c) + t*.5, c), (x1, y(d) + t*.5, d), (x0, y(d) + t*.5, d))
        if solid_:
            D = sorted([h for h in holes if h[4] in ('door', 'gap')]); x = 0.0; lo, hi = min(0, y(z1)), max(t, t + y(z1))
            for h in D:
                if h[0] > x + .01: BOX((x, lo, z0), (h[0], hi, z1))
                if h[3] < z1 - .02: BOX((h[0], lo, h[3]), (h[1], hi, z1))
                if h[2] > z0 + .5: BOX((h[0], lo, z0), (h[1], hi, h[2]))
                x = h[1]
            if x < L - .01: BOX((x, lo, z0), (L, hi, z1))
def slab(top, under, x0, y0, x1, y1, z, t=.1, holes=(), edge='haze', solid_=True):
    """A deck: its top at z, t thick, with holes (x0, x1, y0, y1)."""
    X, Y = cuts(x0, x1, holes, 0), cuts(y0, y1, holes, 2)
    for a, b in zip(X, X[1:]):
        for c, d in zip(Y, Y[1:]):
            if in_hole((a + b)/2, (c + d)/2, holes): continue
            if top: quad(top, (a, c, z), (b, c, z), (b, d, z), (a, d, z))
            if under: quad(under, (a, d, z - t), (b, d, z - t), (b, c, z - t), (a, c, z - t))
            if solid_: BOX((a, c, z - t), (b, d, z))
    if edge:
        for x, y, u, v in ((x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)): quad(edge, (x, y, z - t), (u, v, z - t), (u, v, z), (x, y, z))
        for h in holes:
            for x, y, u, v in ((h[0], h[3], h[1], h[3]), (h[1], h[3], h[1], h[2]), (h[1], h[2], h[0], h[2]), (h[0], h[2], h[0], h[3])): quad(edge, (x, y, z - t), (u, v, z - t), (u, v, z), (x, y, z))
def rails(pts, z, h=1.1, g='haze2', step=1.5, solid_=True, wires=3, chain=False):
    """A ship's guard rail: stanchions, a top rail, wires; and what one leans on."""
    P = [Vector((x, y, z)) for x, y in pts]; up = Vector((0, 0, h))
    for a, b in zip(P, P[1:]):
        n = max(1, int(round((b - a).length/step)))
        for i in range(n + 1):
            p = a.lerp(b, i/n); tube(g, p, p + up, .024, .019, 6)
            if i % 2 == 0: beam('haze2', p, p + up*.05, .11, .11, .004)
        tube(g, a + up, b + up, .026, seg=6, caps=False)
        for k in range(1, wires): tube(g, a + up*(k/wires), b + up*(k/wires), .012, seg=5, caps=False)
        if solid_:
            lo, hi = [min(a[i], b[i]) for i in range(2)], [max(a[i], b[i]) for i in range(2)]; m = max(1, int((b - a).length/2)) if min(hi[0] - lo[0], hi[1] - lo[1]) > .3 else 1
            for k in range(m): q, r = a.lerp(b, k/m), a.lerp(b, (k + 1)/m); BOX((min(q.x, r.x) - .04, min(q.y, r.y) - .04, z), (max(q.x, r.x) + .04, max(q.y, r.y) + .04, z + h))
def stairs(x0, x1, y0, y1, z0, z1, hand=True):
    """A ship's stair from (x0, z0) up to (x1, z1): plate treads with yellow nosings between two strings; each tread is walked on."""
    n = int(round((z1 - z0)/.205)); d = (x1 - x0)/n; s = 1 if x1 > x0 else -1
    for i in range(1, n):
        x, z = x0 + d*(i - 1), z0 + (z1 - z0)*i/n
        cbox('dark', (x, y0 + .03, z - .035), (x + d*1.12, y1 - .03, z), .005); box('yellow', (x, y0 + .03, z - .02), (x + s*.035, y1 - .03, z + .002)); BOX((x, y0, z - .2), (x + d*1.05, y1, z))
    for y in (y0, y1):
        beam('haze2', (x0, y, z0 + .08), (x1, y, z1 - .02), .03, .24)
        if hand:
            for h in (.55, 1.0): tube('steel', (x0, y, z0 + h), (x1, y, z1 + h), .021, seg=8)
            for i in range(0, n + 1, 4): x, z = x0 + d*i, z0 + (z1 - z0)*i/n; tube('steel', (x, y, z), (x, y, z + 1.0), .018, seg=6)
        for i in range(0, n, 3): x, z = x0 + d*i, z0 + (z1 - z0)*i/n; BOX((x, y - .03, z), (x + d*3, y + .03, z + 1.3))

# ---- small ship's things
def door_(x, z, y=0, g='haze2', label=None, open_=0, w=.80, h=1.95):
    """A weathertight door in a wall that looks to -y: rounded, six dogs, a wheel, a port; open_ degrees swung about its left edge."""
    with at(x - w/2, y - .02, z, -open_):
        with at(w/2):
            cbox(g, (-w/2, -.05, .06), (w/2, 0, h), .025); cbox(g, (-w/2 + .10, -.075, .18), (w/2 - .10, -.05, h - .12), .02)
            loop('steel', (0, -.085, 1.05), .16, .014, 'y', 16, 6); tube('steel', (0, -.05, 1.05), (0, -.12, 1.05), .03, seg=10)
            for q in range(3): a = q*TAU/3 + .5; tube('steel', (0, -.085, 1.05), (.16*math.cos(a), -.085, 1.05 + .16*math.sin(a)), .010, seg=5)
            for s in (-1, 1):
                for k in (.32, 1.05, 1.75): beam('steel', (s*(w/2 - .10), -.09, k), (s*(w/2 + .03), -.09, k), .03, .045); tube('steel', (s*(w/2 - .09), -.05, k), (s*(w/2 - .09), -.105, k), .02, seg=8)
            tube('black', (0, -.078, 1.52), (0, -.092, 1.52), .135, seg=18); tube('window', (0, -.079, 1.52), (0, -.096, 1.52), .108, seg=18)
            if label: words('ivory', label, (0, -.082, .62), (1, 0, 0), (0, 0, 1), .085)
def cabin_door(x, z, y=0, label=None, open_=0, w=.78, h=2.0):
    """An inside door: a laminate leaf in its steel frame, a lever, a kick plate, a vent, its name."""
    with at(x - w/2, y - .012, z, -open_):
        cbox('leaf', (0, -.04, .02), (w, 0, h), .006); box('steel', (.03, -.044, .04), (w - .03, -.04, .22)); tube('steel', (w - .07, -.04, 1.0), (w - .07, -.09, 1.0), .011, seg=8); beam('steel', (w - .07, -.09, 1.0), (w - .20, -.09, 1.0), .018, .022)
        for k in range(5): box('steel', (.18, -.046, .30 + k*.045), (w - .18, -.04, .322 + k*.045))
        if label: box('navy', (w/2 - .19, -.045, 1.60), (w/2 + .19, -.04, 1.70)); words('ivory', label, (w/2, -.0465, 1.65), (1, 0, 0), (0, 0, 1), .062)
def bitts(x, y, z, turn=0, r=.15, h=.62):
    with at(x, y, z, turn):
        cbox('black', (-.68, -.28, 0), (.68, .28, .07), .02)
        for s in (-1, 1): lathe('black', (s*.40, 0, .07), [(r*1.2, 0), (r, .05), (r, h*.75), (r*1.28, h*.82), (r*1.28, h*.92), (r*.8, h), (0, h)], 18, False, False)
        BOX((-.68, -.25, 0), (.68, .25, h))
def vent(x, y, z, r=.22, h=1.2, turn=0, g='haze2'):
    """A mushroom ventilator."""
    lathe(g, (x, y, z), [(r*1.35, 0), (r*1.35, .03), (r, .04), (r, h*.72), (r*1.9, h*.76), (r*1.95, h*.86), (r*1.5, h*.97), (0, h)], 18, False, False); BOX((x - r*1.6, y - r*1.6, z), (x + r*1.6, y + r*1.6, z + h))
def goose(x, y, z, h=.8, r=.055, turn=0):
    with at(x, y, z, turn): path('haze2', [(0, 0, 0), (0, 0, h)] + [(.13 - .13*math.cos(a), 0, h + .13*math.sin(a)) for a in (.5, 1.0, 1.57, 2.2, 2.8, 3.14)] + [(.26, 0, h - .1)], r, 10)
def raft(x, y, z, turn=0):
    """A life raft in its canister on a sloping cradle."""
    with at(x, y, z, turn):
        for s in (-.42, .42): beam('haze2', (s, -.35, 0), (s, -.28, .42), .05, .05); beam('haze2', (s, .35, 0), (s, .28, .52), .05, .05); beam('haze2', (s, -.36, .40), (s, .36, .50), .06, .06)
        a, b = Vector((-.74, 0, .78)), Vector((.74, 0, .78)); u = Vector((1, 0, 0))
        tube('white', a, b, .33, seg=22); tube('white', a - u*.07, a, .24, .33, 22); tube('white', b, b + u*.07, .33, .24, 22)
        for s in (-.45, 0, .45): tube('white', (s - .03, 0, .78), (s + .03, 0, .78), .345, seg=22); tube('orange', (s - .015, 0, .78), (s + .015, 0, .78), .35, seg=22)
        words('black', 'LIFE RAFT', (0, -.336, .80), (1, 0, 0), (0, 0, 1), .11); BOX((-.8, -.35, 0), (.8, .35, 1.1))
def winch(x, y, z, turn=0, g='haze2', w=1.1):
    with at(x, y, z, turn):
        cbox('dark', (-w*.75, -.55, 0), (w*.95, .55, .08), .02); tube('wire', (-w*.45, 0, .55), (w*.45, 0, .55), .28, seg=26, caps=False)
        for s in (-1, 1): tube(g, (s*w*.45, 0, .55), (s*w*.49, 0, .55), .46, seg=28); cbox(g, (s*w*.55 - .05, -.25, .06), (s*w*.55 + .05, .25, .66), .02)
        for k in range(9): loop('wire', (-w*.4 + k*w*.1, 0, .55), .285, .022, 'x', 22, 5)
        cbox(g, (w*.62, -.24, .10), (w*.93, .24, .92), .05); tube('grey', (w*.70, .24, .5), (w*.70, .75, .5), .19, seg=20); tube(g, (-w*.60, 0, .55), (-w*.95, 0, .55), .16, .20, 20); tube(g, (-w*.95, 0, .55), (-w*.98, 0, .55), .26, seg=20)
        beam('red', (w*.55, -.3, .5), (w*.55, -.42, 1.15), .03, .03); BOX((-w, -.5, 0), (w, .5, 1.0))
def anchor(g, x, y, z, turn, tip=0):
    """A stockless anchor drawn up against the hull: its shank goes in at the hawse (0, 0, 0), it looks to -y."""
    with at(x, y, z, turn):
        beam(g, (0, -.05, .1), (0, -.22, -1.25), .19, .16, .03); beam(g, (-.62, -.25, -1.32), (.62, -.25, -1.32), .34, .30, .06)
        for s in (-1, 1): beam(g, (s*.52, -.28, -1.35), (s*.60, -.33, -.62), .17, .20, .03); tri2(g, (s*.38, -.42, -.75), (s*.84, -.42, -.75), (s*.61, -.36, -.22)); beam(g, (s*.60, -.33, -.75), (s*.61, -.34, -.28), .30, .07, .02)
def wirebox(x, y, z, turn=0):
    """A fire hose cabinet on a wall that looks to -y."""
    with at(x, y, z, turn): cbox('red', (-.33, -.22, 0), (.33, 0, .72), .02); words('ivory', 'FIRE', (0, -.224, .5), (1, 0, 0), (0, 0, 1), .13); beam('steel', (.22, -.235, .25), (.22, -.235, .38), .03, .02); tube('red', (-.5, -.1, -.9), (-.5, -.1, .5), .035, seg=8); tube('brass', (-.5, -.1, .2), (-.5, -.28, .2), .04, seg=10); loop('red', (-.5, -.31, .2), .09, .012, 'y', 14, 5)
def lampstrip(x, y, z, along='x', L=1.3, room=None, g='tube'):
    """A caged strip lamp under a deckhead."""
    a = Vector((L/2, 0, 0)) if along == 'x' else Vector((0, L/2, 0)); c = Vector((x, y, z)); s = Vector((0, .1, 0)) if along == 'x' else Vector((.1, 0, 0))
    lo, hi = c - a - s, c + a + s; box('white', (lo.x, lo.y, z - .05), (hi.x, hi.y, z)); lo, hi = c - a*.94 - s*.7, c + a*.94 + s*.7; box(g, (lo.x, lo.y, z - .085), (hi.x, hi.y, z - .049))
    if room: LAMP((x, y, z - .18), room[0], room[1], room[2])
def cabletray(p0, p1, w=.3, n=5):
    p0, p1 = Vector(p0), Vector(p1); d = (p1 - p0).normalized(); s = Vector((0, 0, 1)).cross(d); beam('steel', p0, p1, w, .015)
    for i in range(n): o = s*(-w*.4 + w*.8*i/max(1, n - 1)) + Vector((0, 0, .025)); tube(('black', 'cable', 'black', 'cable', 'white')[i % 5], p0 + o, p1 + o, .016, seg=6, caps=False)

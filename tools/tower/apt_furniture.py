# Floor 33: the furniture and decor of apartment 3304 (2026-12-21). Executed by tower_inside.py with the tower
# geometry helpers; apartment_floor() calls apt_furniture() once the shell, the kitchen and the bathroom stand.
#
# Everything here is MODELLED, not stacked from boxes: hard pieces have rounded edges (`rbx`), turned pieces are
# lathed (`lat`), upholstery is a subdivided cage (`cage`, `softbox`) or a padded sheet with rolled edges
# (`shellpad`), cloth is a sheet from a height function with its own normals (`sheet`, `drape`). A piece is built
# in its OWN frame (`Fr`: a place and a turn in the flat), so a chair can stand at any angle.
# Frame of the flat: P(ax, ay, z) - metres east of the west wall, north of the south wall, over the finished floor.

from mathutils import Matrix


class Fr:
    """A frame: where a piece stands and how it is turned. p() places a point, n() turns a normal."""
    def __init__(s, M): s.M = M; s.R = M.to_3x3()
    def p(s, v): return s.M @ Vector(v)
    def n(s, v): return s.R @ Vector(v)


def _emit(g, F, a, b, c, na, nb, nc):
    _tri_n(g, F.p(a), F.p(b), F.p(c), F.n(na), F.n(nb), F.n(nc))


def bxf(g, F, lo, hi):
    """A plain box (12 triangles) in a frame: for small things nobody sees from close by."""
    x0, y0, z0 = [min(a, b) for a, b in zip(lo, hi)]; x1, y1, z1 = [max(a, b) for a, b in zip(lo, hi)]
    for (n, q) in (((0, 0, 1), ((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))), ((0, 0, -1), ((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0))),
                   ((1, 0, 0), ((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1))), ((-1, 0, 0), ((x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1))),
                   ((0, 1, 0), ((x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1))), ((0, -1, 0), ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)))):
        _emit(g, F, q[0], q[1], q[2], n, n, n); _emit(g, F, q[0], q[2], q[3], n, n, n)


def rbx(g, F, lo, hi, r=0.004, n=2):
    """A box with ALL its edges rounded by r (n steps a quarter): one closed skin with true normals, so an edge
    catches a line of light instead of ending in a razor."""
    x0, y0, z0 = [min(a, b) for a, b in zip(lo, hi)]; x1, y1, z1 = [max(a, b) for a, b in zip(lo, hi)]
    r = max(min(r, 0.49 * (x1 - x0), 0.49 * (y1 - y0), 0.49 * (z1 - z0)), 1e-5)
    cx, cy, cz = 0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1)
    hx, hy, hz = 0.5 * (x1 - x0) - r, 0.5 * (y1 - y0) - r, 0.5 * (z1 - z0) - r
    lon = []
    for q, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for j in range(n + 1):
            ph = (q + j / n) * TAU / 4
            lon.append((sx, sy, math.cos(ph), math.sin(ph)))
    lat_ = [(1, TAU / 4 * k / n) for k in range(n + 1)] + [(-1, TAU / 4 * k / n) for k in range(n, -1, -1)]
    rings = []
    for (sz, th) in lat_:
        ring = []
        for (sx, sy, c, s) in lon:
            d = Vector((math.sin(th) * c, math.sin(th) * s, sz * math.cos(th)))
            ring.append((Vector((cx + sx * hx, cy + sy * hy, cz + sz * hz)) + r * d, d))
        rings.append(ring)
    L = len(lon)
    for a, b in zip(rings[:-1], rings[1:]):
        for i in range(L):
            j = (i + 1) % L
            _emit(g, F, a[i][0], a[j][0], b[j][0], a[i][1], a[j][1], b[j][1]); _emit(g, F, a[i][0], b[j][0], b[i][0], a[i][1], b[j][1], b[i][1])
    for (ring, nz) in ((rings[0], 1), (rings[-1], -1)):
        q = [ring[k * (n + 1)][0] for k in range(4)]; nn = (0, 0, nz)
        _emit(g, F, q[0], q[1], q[2], nn, nn, nn); _emit(g, F, q[0], q[2], q[3], nn, nn, nn)


def lat(g, F, prof, seg=24, c=(0.0, 0.0, 0.0), sy=1.0):
    """A TURNED solid in a frame: `prof` is (radius, height) pairs walked with the outside on the right (up the outer
    side, down the inside of a bowl). A point given twice makes a crisp edge. c: its axis' foot in the frame."""
    nr = []
    for k in range(len(prof)):
        a = prof[max(k - 1, 0)]; b = prof[min(k + 1, len(prof) - 1)]
        if k > 0 and prof[k - 1] == prof[k]: a = prof[k]
        if k + 1 < len(prof) and prof[k + 1] == prof[k]: b = prof[k]
        d = Vector((b[1] - a[1], -(b[0] - a[0])))
        nr.append(d.normalized() if d.length > 1e-9 else Vector((0.0, 1.0)))
    def pt(k, i):
        t = TAU * i / seg
        return Vector((c[0] + prof[k][0] * math.cos(t), c[1] + prof[k][0] * math.sin(t) * sy, c[2] + prof[k][1]))
    def nm(k, i):
        t = TAU * i / seg
        return Vector((nr[k].x * math.cos(t), nr[k].x * math.sin(t) / sy, nr[k].y)).normalized()
    for k in range(len(prof) - 1):
        if prof[k] == prof[k + 1]: continue
        for i in range(seg):
            a, b, cc, d = pt(k, i), pt(k, i + 1), pt(k + 1, i + 1), pt(k + 1, i)
            na, nb, nc, nd = nm(k, i), nm(k, i + 1), nm(k + 1, i + 1), nm(k + 1, i)
            if (b - a).length > 1e-6: _emit(g, F, a, b, cc, na, nb, nc)
            if (cc - d).length > 1e-6: _emit(g, F, a, cc, d, na, nc, nd)


def tub(g, F, pts, r, seg=8, r1=None, caps=True, closed=False):
    """A bent rod through the points: one skin, the joints share their normals (no kinks, no balls)."""
    pts = [Vector(p) for p in pts]
    n = len(pts)
    if r1 is None: r1 = r
    def tan(i):
        if closed: return (pts[(i + 1) % n] - pts[i - 1]).normalized()
        return (pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)]).normalized()
    t0 = tan(0)
    u = t0.cross(Vector((0, 0, 1)))
    if u.length < 1e-4: u = t0.cross(Vector((1, 0, 0)))
    u.normalize()
    rings = []
    for i in range(n):
        t = tan(i)
        u = (u - t * u.dot(t)).normalized()
        v = t.cross(u)
        ri = r + (r1 - r) * i / max(n - 1, 1)
        rings.append([(pts[i] + (u * math.cos(TAU * k / seg) + v * math.sin(TAU * k / seg)) * ri, u * math.cos(TAU * k / seg) + v * math.sin(TAU * k / seg)) for k in range(seg)])
    pairs = list(zip(rings[:-1], rings[1:])) + ([(rings[-1], rings[0])] if closed else [])
    for a, b in pairs:
        for k in range(seg):
            j = (k + 1) % seg
            _emit(g, F, a[k][0], a[j][0], b[j][0], a[k][1], a[j][1], b[j][1]); _emit(g, F, a[k][0], b[j][0], b[k][0], a[k][1], b[j][1], b[k][1])
    if caps and not closed:
        for (ring, p, t) in ((rings[0], pts[0], -tan(0)), (rings[-1], pts[-1], tan(n - 1))):
            for k in range(seg): _emit(g, F, p, ring[k][0], ring[(k + 1) % seg][0], t, t, t)


def _fdn(fn, u, v, e=1e-3):
    u0, u1 = max(u - e, 0.0), min(u + e, 1.0); v0, v1 = max(v - e, 0.0), min(v + e, 1.0)
    n = (fn(u1, v) - fn(u0, v)).cross(fn(u, v1) - fn(u, v0))
    return n.normalized() if n.length > 1e-14 else Vector((0.0, 0.0, 1.0))


def sheet(g, F, fn, nu, nv, double=False, flip=False, us=None, vs=None):
    """A sheet from a function fn(u, v) -> point (u, v in 0..1), with its own smooth normals (finite differences).
    double: both sides are drawn (cloth, leaves). flip: the other side is the front."""
    us = us or [i / nu for i in range(nu + 1)]; vs = vs or [j / nv for j in range(nv + 1)]
    sg = -1.0 if flip else 1.0
    pts = [[fn(u, v) for v in vs] for u in us]
    nrm = [[_fdn(fn, u, v) * sg for v in vs] for u in us]
    for i in range(len(us) - 1):
        for j in range(len(vs) - 1):
            a, b, c, d = pts[i][j], pts[i + 1][j], pts[i + 1][j + 1], pts[i][j + 1]
            na, nb, nc, nd = nrm[i][j], nrm[i + 1][j], nrm[i + 1][j + 1], nrm[i][j + 1]
            _emit(g, F, a, b, c, na, nb, nc); _emit(g, F, a, c, d, na, nc, nd)
            if double: _emit(g, F, a, b, c, -na, -nb, -nc); _emit(g, F, a, c, d, -na, -nc, -nd)


def _edge_steps(n, a):
    """n + 1 parameters 0..1 with three extra close to each end (inside the rolled edge of width a)."""
    a = min(a, 0.2)
    return [0.0, a * 0.3, a * 0.7, a] + [a + (1.0 - 2.0 * a) * k / n for k in range(1, n)] + [1.0 - a, 1.0 - a * 0.7, 1.0 - a * 0.3, 1.0]


def shellpad(g, F, fn, su, sv, T, nu, nv, lift=0.0, relief=None, back=True, roll=None):
    """A PADDED SHELL: the surface fn(u, v) given a thickness T that rolls off to nothing at its border, so it has a
    soft round edge all the way round (a bent plywood shell, a seat pad, a leather mat). su, sv: its size in metres
    along u and v. lift: moved off the surface. relief(u, v): metres added to the front (channel seams)."""
    roll = roll or 0.5 * T
    def h(u, v):
        e = min(u * su, (1.0 - u) * su, v * sv, (1.0 - v) * sv)
        k = 1.0 - min(1.0, e / roll)
        return 0.5 * T * math.sqrt(max(0.0, 1.0 - k * k))
    def front(u, v): return fn(u, v) + _fdn(fn, u, v) * (lift + h(u, v) + (relief(u, v) if relief else 0.0))
    def rear(u, v): return fn(u, v) + _fdn(fn, u, v) * (lift - h(u, v))
    us, vs = _edge_steps(nu, roll / su), _edge_steps(nv, roll / sv)
    sheet(g, F, front, 0, 0, us=us, vs=vs)
    if back: sheet(g, F, rear, 0, 0, flip=True, us=us, vs=vs)


def cage(g, F, rings, level=2, cap=True):
    """A cage of rings (each a list of points in the frame, all the same count) under a subdivision: what Blender
    makes of it, with its smooth normals. Rings close together keep an edge, rings far apart let it swell."""
    bm = bmesh.new()
    vs = [[bm.verts.new(tuple(p)) for p in ring] for ring in rings]
    n = len(vs[0])
    for a, b in zip(vs[:-1], vs[1:]):
        for k in range(n): bm.faces.new((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]))
    if cap: bm.faces.new(tuple(reversed(vs[0]))); bm.faces.new(tuple(vs[-1]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new('cg'); bm.to_mesh(me); bm.free()
    for p in me.polygons: p.use_smooth = True
    ob = bpy.data.objects.new('cg', me); bpy.context.scene.collection.objects.link(ob)
    if level > 0:
        md = ob.modifiers.new('sub', 'SUBSURF'); md.levels = level; md.render_levels = level
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
    em = ev.to_mesh(); em.calc_loop_triangles()
    V = em.vertices
    for t in em.loop_triangles:
        i0, i1, i2 = t.vertices
        _emit(g, F, V[i0].co, V[i1].co, V[i2].co, V[i0].normal, V[i1].normal, V[i2].normal)
    ev.to_mesh_clear()
    bpy.data.objects.remove(ob); bpy.data.meshes.remove(me)


def softbox(g, F, lo, hi, rc=0.05, puff=0.015, lean=(0.0, 0.0), crown=0.0, level=2):
    """An upholstered block in a frame: round corners rc, faces that swell by puff, a top shifted by lean (a cushion
    leaning on a backrest) and domed by crown (a seat cushion that is fuller in its middle)."""
    cx, cy = 0.5 * (lo[0] + hi[0]), 0.5 * (lo[1] + hi[1]); hx, hy = 0.5 * abs(hi[0] - lo[0]), 0.5 * abs(hi[1] - lo[1])
    z0, z1 = min(lo[2], hi[2]), max(lo[2], hi[2]); h = z1 - z0
    e = min(rc, 0.45 * hx, 0.45 * hy)
    rings = []
    for (t, s) in ((0.0, puff), (0.2, 0.0), (0.5, -0.6 * puff), (0.8, 0.0), (1.0, puff)):
        rings.append([(cx + lean[0] * t + px, cy + lean[1] * t + py, z0 + h * t) for (px, py) in rrect(max(hx - s, 0.01), max(hy - s, 0.01), e)])
    if crown > 0.0:
        for (k, dz) in ((0.72, 0.55), (0.36, 1.0)):
            rings.append([(cx + lean[0] + px * k, cy + lean[1] + py * k, z1 + crown * dz) for (px, py) in rrect(max(hx - puff, 0.01), max(hy - puff, 0.01), e)])
    cage(g, F, rings, level)


def pillow(g, F, w, h, t, nu=10, nv=8, sag=0.0):
    """A loose cushion lying in the frame's x - y plane: fat in the middle, pinched along its seam, its sides drawn
    in a little between the corners. sag: its middle sinks (a pillow somebody leaned on)."""
    def side(sg):
        def fn(u, v):
            a, b = 2.0 * u - 1.0, 2.0 * v - 1.0
            fa, fb_ = max(0.0, 1.0 - a * a), max(0.0, 1.0 - b * b)
            th = 0.5 * t * (fa ** 0.34) * (fb_ ** 0.34)
            x = 0.5 * w * a * (1.0 - 0.07 * fb_); y = 0.5 * h * b * (1.0 - 0.07 * fa)
            return Vector((x, y, sg * th - sag * fa * fb_))
        return fn
    sheet(g, F, side(1.0), nu, nv); sheet(g, F, side(-1.0), nu, nv, flip=True)


def drape(g, F, x0, x1, y0, y1, top, R, hang, nu, nv, ridge=None, wave=0.010, seed=0.0, double=False):
    """CLOTH LAID OVER A BLOCK: flat on the rectangle (x0..x1, y0..y1) at `top`, rolled over each edge with radius R and
    hanging down by hang = (west, east, south, north) metres of cloth; the hanging part waves in and out more and
    more toward its hem, a corner hangs lower as a real one does. ridge(x, y): the height of folds on the flat part."""
    ax0, ax1, ay0, ay1 = x0 + R, x1 - R, y0 + R, y1 - R
    U0, U1, V0, V1 = ax0 - hang[0], ax1 + hang[1], ay0 - hang[2], ay1 + hang[3]
    def fn(u, v):
        px, py = U0 + (U1 - U0) * u, V0 + (V1 - V0) * v
        qx, qy = min(max(px, ax0), ax1), min(max(py, ay0), ay1)
        dx, dy = px - qx, py - qy
        s = math.hypot(dx, dy)
        z = top
        if ridge:
            d_in = min(px - ax0, ax1 - px, py - ay0, ay1 - py)
            f = min(max((d_in + R) / 0.16, 0.0), 1.0); f = f * f * (3.0 - 2.0 * f)
            z += ridge(qx, qy) * f
        if s < 1e-9: return Vector((px, py, z))
        ox, oy = dx / s, dy / s
        if abs(dx) > 1e-9 and abs(dy) > 1e-9:                 # (AT A CORNER the cloth's square corner is drawn in to a round hem, level
            hx_, hy_ = hang[0] if dx < 0 else hang[1], hang[2] if dy < 0 else hang[3]      # with the sides' hems: it hung to a point. Scaled, never
            s *= (hx_ * ox * ox + hy_ * oy * oy) / max(min(hx_ / abs(ox), hy_ / abs(oy)), 1e-6)   # clamped - a clamp left a patch without a slope, its normals up)
        if s < R * TAU / 4: hh = R * math.sin(s / R); drop = R * (1.0 - math.cos(s / R))
        else: hh = R; drop = R + (s - R * TAU / 4)
        k = wave * min(1.0, max(0.0, s - R) / 0.14) * (1.0 - min(1.0, 4.0 * abs(ox * oy)))
        a = qx * abs(oy) - qy * abs(ox) + 0.35 * math.atan2(oy, ox)
        hh += k * (math.sin(a * 13.0 + seed) + 0.45 * math.sin(a * 29.0 + 1.3 * seed))
        return Vector((qx + ox * hh, qy + oy * hh, z - drop))
    sheet(g, F, fn, nu, nv, double=double)


def leafblade(g, F, L, W, droop=0.25, cup=0.2, nu=6, nv=4, point=0.6):
    """A leaf along the frame's +x from its stalk: a pointed blade that droops along its length and is folded up
    a little along its rib. Both sides are drawn."""
    def fn(u, v):
        s = 2.0 * v - 1.0
        half = 0.5 * W * math.sin(math.pi * u ** point) * (1.0 - 0.25 * u)
        return Vector((L * u, s * half, -droop * L * u * u + cup * abs(s) * half))
    sheet(g, F, fn, nu, nv, double=True)


def hung_towel(g, F, w, front, rear, R=0.022, T=0.024, seed=0.0):
    """A towel folded over a bar: the bar runs along the frame's x through its origin, the towel hangs `front` metres
    down the -y side and `rear` down the +y side, with a few soft folds and a thick rolled edge."""
    total = rear + math.pi * R + front
    def fn(u, v):
        s = total * v
        x = w * (u - 0.5)
        k = 0.010 * (math.sin(u * 9.0 + seed) + 0.6 * math.sin(u * 17.0 + 2.0 * seed))
        hem = 0.012 * math.sin(u * 5.0 + seed) + 0.007 * math.sin(u * 13.0 + 3.0 * seed)      # (the hems are not level)
        if s < rear: y, z, grow = R, -(rear - s), (rear - s) / max(rear, 1e-3)
        elif s < rear + math.pi * R:
            a = (s - rear) / R; y, z, grow = R * math.cos(a), R * math.sin(a), 0.0
        else: d = s - rear - math.pi * R; y, z, grow = -R, -d, d / max(front, 1e-3)
        return Vector((x * (1.0 - 0.03 * grow), y + (k * grow if y > 0 else -k * grow), z - hem * grow * grow))
    shellpad(g, F, fn, w, total, T, 12, 22)


def apt_furniture(A, P, soft, dyy, W, x0w):
    """The flat's furniture and decor. dyy: the desk's south edge (ay); W: the flat's width; x0w: the west wall's x."""
    I = Fr(Matrix.Translation(P(0.0, 0.0, 0.0)))
    WORLD = Fr(Matrix.Identity(4))
    def fr(ax, ay, z=0.0, yaw=0.0, ry=0.0, rx=0.0):
        return Fr(Matrix.Translation(P(ax, ay, z)) @ Matrix.Rotation(yaw, 4, 'Z') @ Matrix.Rotation(ry, 4, 'Y') @ Matrix.Rotation(rx, 4, 'X'))
    def aim(ax, ay, z, d):
        """A frame at a point whose +z looks along d."""
        return Fr(Matrix.Translation(P(ax, ay, z)) @ Vector((0, 0, 1)).rotation_difference(Vector(d).normalized()).to_matrix().to_4x4())
    def rb(g, lo, hi, r=0.004, n=2, F=I): rbx(A + g, F, lo, hi, r, n)
    def bx(g, lo, hi, F=I): bxf(A + g, F, lo, hi)
    def lt(g, prof, c=(0, 0, 0), seg=24, F=I, sy=1.0): lat(A + g, F, prof, seg, c, sy)
    def tb(g, pts, r, seg=8, r1=None, F=I, caps=True, closed=False): tub(A + g, F, pts, r, seg, r1, caps, closed)
    def sb(g, lo, hi, rc=0.05, puff=0.015, lean=(0.0, 0.0), crown=0.0, level=2, F=I): softbox(A + g, F, lo, hi, rc, puff, lean, crown, level)
    def qd(g, a, b, c, d, n, F=I):
        _emit(A + g, F, a, b, c, n, n, n); _emit(A + g, F, a, c, d, n, n, n)
    rnd = random.Random(3304)
    steel, ven, stone, leather = 'g_a_steel', 'g_a_veneer', 'g_a_stone', 'g_a_leather'
    MARK = [0, []]
    def mark(name):
        t = sum(len(v) // 3 for k, v in G.items() if k.startswith(A))
        MARK[1].append((name, t - MARK[0])); MARK[0] = t
    mark('before')

    # ------------------------------------------------------------------ shared small things
    def book_up(x, yf, z, t, d, h, g):
        """A book standing on a shelf, its spine at yf looking north: the cover, and the page block seen from above."""
        bx(g, (x, yf - d, z), (x + t, yf, z + h))
        qd('g_a_canvas', (x + 0.003, yf - d + 0.002, z + h + 0.0006), (x + t - 0.003, yf - d + 0.002, z + h + 0.0006), (x + t - 0.003, yf - 0.004, z + h + 0.0006), (x + 0.003, yf - 0.004, z + h + 0.0006), (0, 0, 1))
    def book_flat(F, w, d, t, g):
        """A book lying in a frame (its corner at the origin): two boards and a spine round a block of pages."""
        rbx(A + g, F, (0, 0, 0), (w, d, 0.003), 0.001, 1); rbx(A + g, F, (0, 0, t - 0.003), (w, d, t), 0.001, 1); rbx(A + g, F, (0, 0, 0), (0.004, d, t), 0.001, 1)
        bxf(A + 'g_a_canvas', F, (0.004, 0.004, 0.003), (w - 0.004, d - 0.004, t - 0.003))
    COVERS = ('g_a_art1', 'g_a_art2', 'g_glaze', 'g_a_throw', 'g_a_rug2', 'g_a_cushion', 'g_a_canvas', 'g_a_head', 'g_a_cushion2')
    def vase(F, h, r, g, neck=0.45, seg=20):
        """A turned vase: a foot, a belly, a neck, a lip, and its inside a little way down."""
        lat(A + g, F, [(r * 0.55, 0.0), (r * 0.62, 0.004), (r, h * 0.36), (r * 0.9, h * 0.58), (r * neck, h * 0.86), (r * neck * 1.12, h), (r * neck * 1.12, h),
                       (r * neck * 0.92, h), (r * neck * 0.8, h * 0.84)], seg)
    def mug(F, g, r=0.04, h=0.09):
        lat(A + g, F, [(r * 0.8, 0.0), (r * 0.86, 0.003), (r, h * 0.5), (r, h), (r, h), (r * 0.9, h), (r * 0.88, h * 0.35), (0.0, h * 0.3)], 16)
        tub(A + g, F, [(r * 0.97 + 0.028 * math.sin(t), 0.0, h * 0.5 + 0.03 * math.cos(t)) for t in (math.pi * k / 8 for k in range(9))], 0.005, 6)
    def shoe(F, g, sole='g_a_canvas'):
        """A low leather shoe pointing along the frame's +x: a pale sole, an upper that rises to the ankle's opening."""
        # (2026-12-22: ONE modelled shoe, used for every pair - a sole with a waist and a round toe, an upper that falls
        #  from a padded collar round the dark opening to a toe cap, three laces. It was a box under a low hump.)
        prof = ((-0.138, 0.018), (-0.130, 0.031), (-0.105, 0.037), (-0.055, 0.035), (-0.005, 0.036), (0.045, 0.043), (0.095, 0.043), (0.128, 0.033), (0.146, 0.014))      # (x, half width)
        cage(A + sole, F, [[(x, -hw, 0.0), (x, -hw, 0.019), (x, hw, 0.019), (x, hw, 0.0)] for (x, hw) in prof], 1)
        def ring(x, hw, z, z0=0.017): return [(x, -hw, z0), (x, -hw * 0.94, z0 + (z - z0) * 0.62), (x, -hw * 0.45, z), (x, hw * 0.45, z), (x, hw * 0.94, z0 + (z - z0) * 0.62), (x, hw, z0)]
        cage(A + g, F, [ring(-0.132, 0.017, 0.060), ring(-0.122, 0.029, 0.072), ring(-0.095, 0.034, 0.070), ring(-0.040, 0.033, 0.068), ring(-0.005, 0.034, 0.072), ring(0.040, 0.040, 0.056),
                        ring(0.090, 0.040, 0.040), ring(0.122, 0.031, 0.034), ring(0.140, 0.013, 0.026)], 1)
        oc, oa, ob, oz = -0.070, 0.050, 0.024, 0.071                                                   # the opening: its middle, half axes, height
        tub(A + g, F, [(oc + oa * math.cos(TAU * k / 14), ob * math.sin(TAU * k / 14), oz + 0.006 * math.cos(TAU * k / 14)) for k in range(14)], 0.0065, 6, closed=True)
        for k in range(14):
            p0 = (oc, 0.0, oz - 0.004); t0, t1 = TAU * k / 14, TAU * (k + 1) / 14
            _emit(A + 'g_black', F, Vector(p0), Vector((oc + oa * math.cos(t0), ob * math.sin(t0), oz + 0.001)), Vector((oc + oa * math.cos(t1), ob * math.sin(t1), oz + 0.001)), Vector((0, 0, 1)), Vector((0, 0, 1)), Vector((0, 0, 1)))
        for (lx, lz) in ((0.000, 0.073), (0.022, 0.066), (0.044, 0.058)):                              # the laces
            tub(A + sole, F, [(lx, -0.020, lz - 0.003), (lx + 0.004, 0.0, lz + 0.0015), (lx, 0.020, lz - 0.003)], 0.0028, 5)
    def garment(F, L, g, wide=0.21, thick=0.045, sleeve=True):
        """A shirt or a jacket on a hanger, in a frame whose origin is the hanger's neck: shoulders along x, hanging
        down -z. A flattened body with sloping shoulders that gathers in soft folds toward its hem."""
        def ring(z, wx, ty, k=0.0):
            return [(wx * math.cos(TAU * i / 10) * (1.0 + k * math.sin(i * 2.4)), ty * math.sin(TAU * i / 10) * (1.0 + 2.0 * k * math.cos(i * 3.7)), z) for i in range(10)]
        cage(A + g, F, [ring(-L, wide * 0.90, thick * 0.55, 0.10), ring(-L + 0.006, wide * 0.93, thick * 0.9, 0.10), ring(-L * 0.7, wide * 0.94, thick, 0.07), ring(-0.32, wide * 0.97, thick * 1.1, 0.03), ring(-0.13, wide, thick),
                        ring(-0.06, wide * 0.80, thick * 0.8), ring(-0.02, wide * 0.30, thick * 0.6), ring(0.0, 0.05, 0.02)], 2)
        if sleeve:
            for sx in (-1, 1):
                def sl(z, off, r): return [(sx * (wide * 0.93 + off) + r * math.cos(TAU * i / 6), r * 0.8 * math.sin(TAU * i / 6), z) for i in range(6)]
                cage(A + g, F, [sl(-0.62 if L > 0.7 else -0.30, 0.05, 0.036), sl(-0.36 if L > 0.7 else -0.22, 0.045, 0.045), sl(-0.14, 0.02, 0.05), sl(-0.07, -0.03, 0.04)], 1)
    def hanger(F, g=steel):
        tub(A + g, F, [(-0.20, 0, -0.065), (-0.03, 0, -0.005), (0.03, 0, -0.005), (0.20, 0, -0.065)], 0.005, 6)
        tub(A + g, F, [(0, 0, -0.005)] + [(0.022 * math.sin(t) - 0.0, 0, 0.045 - 0.022 * math.cos(t)) for t in (math.pi * 1.5 * k / 8 for k in range(9))], 0.0025, 5)

    def framed(F, w, h, art, frame_g='g_black', f=0.02, d=0.03):
        """A framed print in a frame whose x runs along the wall, z up from the picture's foot, +y into the room: a slim
        deep frame, a white mount, the print inside it."""
        hw = 0.5 * w
        for (a, b) in (((-hw - f, 0, -f), (hw + f, d, 0.0)), ((-hw - f, 0, h), (hw + f, d, h + f)), ((-hw - f, 0, 0.0), (-hw, d, h)), ((hw, 0, 0.0), (hw + f, d, h))):
            rbx(A + frame_g, F, a, b, 0.003, 1)
        ym = d * 0.45
        qd('g_a_canvas', (hw, ym, 0), (-hw, ym, 0), (-hw, ym, h), (hw, ym, h), (0, 1, 0), F)
        m = 0.11 * w
        art(lambda u, v, dd: F.p((0.5 * (w - 2 * m) - u, ym + 0.002 + dd, m + v)), w - 2 * m, h - 2 * m)
    def coast(variant):
        return lambda point, pw, ph: island_print(A, point, pw, ph, variant, 48, 32)
    def arches(kind):
        """An abstract print: soft arches and a low sun in the flat's own colours. No figures."""
        pal = [('g_a_art1', 'g_a_art3', 'g_a_throw', 'g_glaze'), ('g_glaze', 'g_a_throw', 'g_a_art1', 'g_a_art3'), ('g_a_art3', 'g_a_head', 'g_glaze', 'g_a_art1')][kind % 3]
        def art(point, pw, ph):
            def rect(g, a, b, c, d, k): quad(A + g, point(a * pw, b * ph, k * 0.0012), point(c * pw, b * ph, k * 0.0012), point(c * pw, d * ph, k * 0.0012), point(a * pw, d * ph, k * 0.0012))
            def arch(g, cx, base, r, top, k, n=20):
                rect(g, cx - r, base, cx + r, top, k)
                for i in range(n):
                    t0, t1 = math.pi * i / n, math.pi * (i + 1) / n
                    tri(A + g, point(cx * pw, top * ph, k * 0.0012), point((cx + r * math.cos(t0)) * pw, top * ph + r * pw * math.sin(t0), k * 0.0012), point((cx + r * math.cos(t1)) * pw, top * ph + r * pw * math.sin(t1), k * 0.0012))
            def disc(g, cx, cy, r, k, n=28):
                for i in range(n):
                    t0, t1 = TAU * i / n, TAU * (i + 1) / n
                    tri(A + g, point(cx * pw, cy * ph, k * 0.0012), point(cx * pw + r * pw * math.cos(t0), cy * ph + r * pw * math.sin(t0), k * 0.0012), point(cx * pw + r * pw * math.cos(t1), cy * ph + r * pw * math.sin(t1), k * 0.0012))
            rect('g_a_canvas', 0, 0, 1, 1, 0)
            if kind % 2 == 0:
                arch(pal[0], 0.40, 0.0, 0.30, 0.42, 1); arch(pal[2], 0.40, 0.0, 0.17, 0.36, 2); disc(pal[1], 0.74, 0.76, 0.13, 1); rect(pal[3], 0.0, 0.0, 1.0, 0.07, 3)
            else:
                disc(pal[1], 0.34, 0.70, 0.19, 1); arch(pal[0], 0.64, 0.0, 0.24, 0.30, 2); arch(pal[3], 0.26, 0.0, 0.16, 0.20, 3); rect(pal[2], 0.0, 0.0, 1.0, 0.06, 4)
        return art

    def seat_shell(g, F, cp, w0, w1, T, wrap0, wrap1, nu, nv, vr=(0.0, 1.0), sr=1.0, lift=0.0, relief=None, back=True, roll=None):
        """A one-piece seat-and-back shell in a chair's frame (it faces -y): the side view is the cubic through cp
        ((forward, height) x 4, from the seat's front edge to the back's top); half width w0 at the front, w1 at the
        top; the seat's sides rise by wrap0, the back's wings come forward by wrap1."""
        def bez(t):
            k = 1.0 - t
            return tuple(k * k * k * cp[0][i] + 3 * k * k * t * cp[1][i] + 3 * k * t * t * cp[2][i] + t * t * t * cp[3][i] for i in (0, 1))
        def S(u, v):
            t = vr[0] + (vr[1] - vr[0]) * v; s = (2.0 * u - 1.0) * sr
            f, z = bez(t)
            return Vector((s * (w0 + (w1 - w0) * t), -(f + wrap1 * s * s * t), z + wrap0 * s * s * (1.0 - t)))
        length = sum((Vector(bez((k + 1) / 12)) - Vector(bez(k / 12))).length for k in range(12)) * (vr[1] - vr[0])
        shellpad(A + g, F, S, 2.0 * w0 * sr, length, T, nu, nv, lift, relief, back, roll)

    # ------------------------------------------------------------------ THE SOFA with its chaise (faces west)
    # A low deep sofa in boucle: a plinth on black steel runners, one slim arm at its south end, the back, two seat
    # cushions and a chaise cushion that reaches further into the room, three back cushions leaning, two scatter
    # cushions and a throw over the arm. Its north end is open: the chaise.
    for (xa, xb, ya) in ((3.40, 4.20, 3.76), (3.40, 4.20, 5.20), (2.62, 4.20, 5.90)):
        rb(steel, (xa, ya - 0.015, 0.0), (xb, ya + 0.015, 0.008), 0.003, 1)
        for xx in (xa, xb - 0.03): rb(steel, (xx, ya - 0.015, 0.0), (xx + 0.03, ya + 0.015, 0.135), 0.003, 1)
    bq = 'g_a_boucle'
    sb(bq, (3.31, 3.61, 0.13), (4.29, 5.99, 0.29), 0.04, 0.004)
    sb(bq, (2.56, 5.31, 0.13), (3.36, 5.99, 0.29), 0.04, 0.004)
    sb(bq, (3.30, 3.60, 0.14), (4.30, 3.745, 0.60), 0.05, 0.007)                                       # the arm
    sb(bq, (4.14, 3.60, 0.14), (4.30, 6.00, 0.72), 0.05, 0.008)                                        # the back
    for (ya, yb) in ((3.75, 4.52), (4.525, 5.295)): sb(bq, (3.31, ya, 0.28), (4.15, yb, 0.435), 0.06, 0.016, crown=0.022)
    sb(bq, (2.57, 5.30, 0.28), (4.15, 5.985, 0.435), 0.06, 0.016, crown=0.022)                         # the chaise cushion
    for (ya, yb) in ((3.76, 4.515), (4.53, 5.29), (5.305, 5.975)): sb(bq, (3.90, ya, 0.42), (4.09, yb, 0.82), 0.08, 0.03, lean=(0.075, 0.0))
    pillow(A + 'g_a_cushion', fr(3.80, 4.02, 0.635, 0.18, math.radians(-68)), 0.44, 0.44, 0.15)
    pillow(A + 'g_a_cushion2', fr(3.79, 5.66, 0.635, -0.22, math.radians(-66)), 0.44, 0.44, 0.15)
    pillow(A + 'g_a_linen', fr(3.72, 5.36, 0.60, 0.10, math.radians(-58)), 0.30, 0.50, 0.12)
    # (the throw over the arm is gone: a sheet of stepped lumps; the bed has the flat's throw)
    collide(P(3.3, 3.6, 0.0), P(4.3, 6.0, 0.44)); collide(P(2.55, 5.3, 0.0), P(3.3, 6.0, 0.44))
    mark('sofa')

    # ------------------------------------------------------------------ THE LOUNGE CHAIR (turned toward the screen)
    # A bent veneer shell, leather pads with channel seams, a four-spoke swivel foot of black steel.
    LC = fr(2.05, 6.60, 0.0, math.radians(-22))
    lc_cp = ((0.30, 0.415), (-0.06, 0.36), (-0.26, 0.33), (-0.46, 0.90))
    seat_shell(ven, LC, lc_cp, 0.31, 0.27, 0.018, 0.07, 0.07, 10, 22)
    def chan(n, d=0.007):
        return lambda u, v: -d * (abs(math.cos(math.pi * n * v)) ** 10)
    seat_shell(leather, LC, lc_cp, 0.31, 0.27, 0.05, 0.07, 0.07, 10, 28, vr=(0.03, 0.47), sr=0.88, lift=0.008, relief=chan(3), back=False, roll=0.03)
    seat_shell(leather, LC, lc_cp, 0.31, 0.27, 0.05, 0.07, 0.07, 10, 28, vr=(0.53, 0.97), sr=0.86, lift=0.008, relief=chan(3), back=False, roll=0.03)
    rbx(A + steel, LC, (-0.11, -0.10, 0.315), (0.11, 0.12, 0.332), 0.005, 1)
    lat(A + steel, LC, [(0.028, 0.05), (0.028, 0.30), (0.05, 0.318)], 14, (0.0, 0.01, 0.0))
    lat(A + steel, LC, [(0.0, 0.085), (0.05, 0.075), (0.05, 0.075), (0.045, 0.04), (0.0, 0.04)], 14, (0.0, 0.01, 0.0))
    for k in range(4):
        a = TAU * (k + 0.5) / 4
        tub(A + steel, LC, [(0.03 * math.cos(a), 0.01 + 0.03 * math.sin(a), 0.058), (0.20 * math.cos(a), 0.01 + 0.20 * math.sin(a), 0.035), (0.33 * math.cos(a), 0.01 + 0.33 * math.sin(a), 0.016)], 0.016, 8, r1=0.011)
        lat(A + steel, LC, [(0.0, 0.0), (0.02, 0.0), (0.02, 0.006), (0.0, 0.006)], 8, (0.33 * math.cos(a), 0.01 + 0.33 * math.sin(a), 0.0))
    pillow(A + 'g_a_cushion2', Fr(LC.M @ Matrix.Translation((0.0, 0.22, 0.56)) @ Matrix.Rotation(math.radians(68), 4, 'X')), 0.42, 0.26, 0.11)
    collide(P(1.6, 6.25, 0.0), P(2.5, 7.1, 0.42))
    mark('lounge chair')

    # ------------------------------------------------------------------ THE LOW TABLES (two round ones, nested)
    def round_table(cx, cy, r, h, g, th=0.024):
        lt(g, [(0.0, h - th), (r - 0.016, h - th), (r - 0.004, h - th * 0.78), (r, h - th * 0.5), (r - 0.004, h - th * 0.22), (r - 0.016, h), (0.0, h)], (cx, cy, 0.0), 40)
        for k in range(3):
            a = TAU * k / 3 + 0.5
            tb(steel, [(cx + r * 0.62 * math.cos(a), cy + r * 0.62 * math.sin(a), h - th), (cx + r * 0.84 * math.cos(a), cy + r * 0.84 * math.sin(a), 0.0)], 0.0065, 8)
        zr = h * 0.42; rr = r * (0.62 + 0.22 * (1.0 - zr / (h - th)))
        tb(steel, [(cx + rr * math.cos(TAU * k / 28), cy + rr * math.sin(TAU * k / 28), zr) for k in range(28)], 0.005, 6, closed=True)
    round_table(2.15, 4.72, 0.42, 0.36, stone)
    round_table(2.28, 5.14, 0.23, 0.46, ven, 0.02)
    for k, g_ in enumerate(('g_a_art2', 'g_a_canvas', 'g_a_art1')):                                    # three magazines, fanned
        F = fr(2.00, 4.56, 0.361 + k * 0.0065, 0.35 + k * 0.22)
        rbx(A + g_, F, (0.0, 0.0, 0.0), (0.21, 0.28, 0.006), 0.002, 1)
        bxf(A + ('g_a_canvas' if g_ != 'g_a_canvas' else 'g_a_throw'), F, (0.02, 0.19, 0.0061), (0.19, 0.26, 0.0064))
    mug(fr(2.36, 4.62, 0.36, 2.1), 'g_a_pot')
    rbx(A + 'g_black', fr(2.20, 4.92, 0.36, -0.5), (0.0, 0.0, 0.0), (0.045, 0.17, 0.014), 0.005, 2)    # the remote
    lt('g_a_planter', [(0.07, 0.0), (0.11, 0.035), (0.115, 0.05), (0.115, 0.05), (0.105, 0.05), (0.09, 0.02), (0.0, 0.012)], (2.02, 4.93, 0.36), 20)      # a shallow bowl
    vase(fr(2.28, 5.14, 0.46), 0.19, 0.055, 'g_a_pot', 0.32)
    for k in range(7):                                                                                 # dry stems in it
        a = k * 2.4; l = 0.26 + 0.05 * (k % 3)
        tip = (2.28 + 0.10 * math.cos(a) * (0.6 + 0.1 * k), 5.14 + 0.10 * math.sin(a) * (0.6 + 0.1 * k), 0.63 + l)
        tb('g_a_throw', [(2.28, 5.14, 0.60), (2.28 + 0.4 * (tip[0] - 2.28), 5.14 + 0.4 * (tip[1] - 5.14), 0.63 + 0.55 * l), tip], 0.0022, 5)
        lt('g_a_art3' if k % 2 else 'g_a_throw', [(0.0, -0.012), (0.006, -0.004), (0.007, 0.012), (0.0, 0.034)], tip, 6)
    collide(P(1.73, 4.30, 0.0), P(2.57, 5.37, 0.46))
    mark('low tables')

    # ------------------------------------------------------------------ THE MEDIA WALL (on the slatted west wall)
    # A wall-hung sideboard: a veneer carcass under a stone top, four push fronts of fine upright reeds; the screen
    # above it (off: a black pane), two small speakers, a few books.
    rb(ven, (0.035, 3.70, 0.22), (0.47, 5.90, 0.56), 0.004, 1)
    rb(stone, (0.035, 3.69, 0.56), (0.495, 5.91, 0.58), 0.005, 2)
    for k in range(4):
        ya = 3.705 + k * 0.5475; yb = ya + 0.5425
        nrd = 60; pw = (yb - ya) / nrd
        for i in range(nrd):
            y = ya + i * pw
            p = [(0.47, y), (0.476, y + pw * 0.28), (0.476, y + pw * 0.72), (0.47, y + pw)]
            for (a, b, n) in ((p[0], p[1], (0.5, -0.87, 0)), (p[1], p[2], (1, 0, 0)), (p[2], p[3], (0.5, 0.87, 0))):
                qd(ven, (a[0], a[1], 0.225), (b[0], b[1], 0.225), (b[0], b[1], 0.555), (a[0], a[1], 0.555), n)
    rb('g_a_planter', (0.058, 4.075, 0.80), (0.090, 5.525, 1.62), 0.007, 2)                            # the screen: a dark grey housing, a black pane
    qd('g_a_screen', (0.0905, 4.083, 0.808), (0.0905, 5.517, 0.808), (0.0905, 5.517, 1.612), (0.0905, 4.083, 1.612), (1, 0, 0))
    for y in (3.94, 5.66):                                                                             # the speakers
        rb(steel, (0.14, y - 0.085, 0.58), (0.36, y + 0.085, 0.86), 0.012, 2)
        for (z, r) in ((0.68, 0.058), (0.80, 0.026)):
            Fs = aim(0.36, y, z, (1, 0, 0))
            lat(A + 'g_black', Fs, [(r, 0.0), (r, 0.004), (r * 0.9, 0.004), (r * 0.35, -0.008 + 0.004), (0.0, 0.004)], 18)
            lat(A + 'g_metal', Fs, [(r * 1.08, 0.0), (r * 1.08, 0.002), (r, 0.002)], 18)
    for k, (g_, w_, d_) in enumerate((('g_a_rug2', 0.30, 0.23), ('g_a_canvas', 0.27, 0.21), ('g_a_art1', 0.24, 0.19))):
        book_flat(fr(0.13 + k * 0.012, 4.30 + k * 0.01, 0.58 + k * 0.03, 0.05 * k), w_, d_, 0.03, g_)
    lt('g_glaze', [(0.05, 0.0), (0.085, 0.03), (0.09, 0.06), (0.09, 0.06), (0.082, 0.06), (0.07, 0.025), (0.0, 0.015)], (0.27, 5.10, 0.58), 20)
    collide(P(0.03, 3.7, 0.12), P(0.5, 5.9, 0.6))
    mark('media wall')

    # ------------------------------------------------------------------ DINING: a round table, two upholstered chairs, a pendant
    TXc, TYc = 6.45, 4.35
    lt(ven, [(0.0, 0.712), (0.49, 0.712), (0.54, 0.727), (0.55, 0.733), (0.548, 0.74), (0.548, 0.74), (0.0, 0.74)], (TXc, TYc, 0.0), 48)
    lt(steel, [(0.29, 0.0), (0.29, 0.010), (0.29, 0.010), (0.12, 0.028), (0.05, 0.10), (0.04, 0.40), (0.045, 0.60), (0.09, 0.69), (0.20, 0.712)], (TXc, TYc, 0.0), 28)
    def dining_chair(cx, cy, yaw):
        F = fr(cx, cy, 0.0, yaw)
        cp = ((0.22, 0.455), (-0.06, 0.435), (-0.21, 0.42), (-0.27, 0.83))
        seat_shell('g_a_chair', F, cp, 0.235, 0.20, 0.055, 0.05, 0.09, 8, 16)
        for (sx, f0, f1) in ((-1, 0.14, 0.21), (1, 0.14, 0.21), (-1, -0.15, -0.26), (1, -0.15, -0.26)):
            tub(A + steel, F, [(sx * 0.16, -f0, 0.425), (sx * 0.215, -f1, 0.0)], 0.008, 8, r1=0.006)
        tub(A + steel, F, [(-0.165, -0.14, 0.40), (0.165, -0.14, 0.40), (0.165, 0.15, 0.39), (-0.165, 0.15, 0.39)], 0.006, 6, closed=True)
    dining_chair(TXc, 3.50, math.pi); dining_chair(TXc, 5.20, 0.0)
    # the pendant: one spun dome of black steel, pale inside, a lit disc up in it; a cord to a cup on the ceiling
    lt(steel, [(0.275, 2.05), (0.272, 2.10), (0.245, 2.17), (0.175, 2.235), (0.08, 2.268), (0.02, 2.275), (0.02, 2.275), (0.02, 2.31), (0.0, 2.31)], (TXc, TYc, 0.0), 36)
    # (every dome and shade is lined with `g_a_shade`, which glows warm at night, and holds a lit bulb one can see from
    #  the room: the fittings were dark objects with light round them)
    lt('g_a_shade', [(0.02, 2.266), (0.08, 2.259), (0.172, 2.227), (0.24, 2.165), (0.266, 2.10), (0.269, 2.05), (0.269, 2.05), (0.275, 2.05)], (TXc, TYc, 0.0), 36)
    lt(steel, [(0.0, 2.268), (0.022, 2.268), (0.022, 2.268), (0.020, 2.13), (0.0, 2.13)], (TXc, TYc, 0.0), 10)
    ball(A + 'g_a_lensn', P(TXc, TYc, 2.085), 0.05, seg=12, rings=8)                                    # (its foot shows under the rim; the real lamp hangs just under it)
    tb(steel, [(TXc, TYc, 2.31), (TXc, TYc, 3.56)], 0.004, 6)
    lt(steel, [(0.0, 3.54), (0.055, 3.545), (0.06, 3.58)], (TXc, TYc, 0.0), 18)
    LAMPS_IN.append(P(TXc, TYc, 2.015) + (0.69, 'spot 0 -1 0 30 58', 'night'))                             # (night only since 2026-12-22: by day the window lights the table - tower_inside.py "DAYLIGHT")
    collide(P(5.9, 3.8, 0.0), P(7.0, 4.9, 0.75))
    mark('dining')

    # ------------------------------------------------------------------ THE DESK at the glass
    # A veneer top on two black steel sled frames, a slim drawer, a task lamp on two arms, headphones on a stand.
    rb(ven, (4.60, dyy, 0.73), (6.20, dyy + 0.75, 0.76), 0.005, 2)
    for xx in (4.70, 6.10):
        rb(steel, (xx - 0.02, dyy + 0.05, 0.0), (xx + 0.02, dyy + 0.70, 0.010), 0.003, 1); rb(steel, (xx - 0.02, dyy + 0.05, 0.72), (xx + 0.02, dyy + 0.70, 0.73), 0.003, 1)
        for yy in (dyy + 0.05, dyy + 0.69): rb(steel, (xx - 0.02, yy, 0.0), (xx + 0.02, yy + 0.01, 0.73), 0.003, 1)
    rb(ven, (5.42, dyy + 0.04, 0.64), (6.04, dyy + 0.70, 0.729), 0.004, 1)
    bx('g_black', (5.44, dyy + 0.036, 0.712), (6.02, dyy + 0.04, 0.722))                                # (the drawer's finger groove)
    lb = (4.80, dyy + 0.60); j1 = (4.72, dyy + 0.66, 1.10); hd = (4.93, dyy + 0.47, 1.21)
    ldir = Vector((0.38, -0.38, -1.0)).normalized()
    lt(steel, [(0.075, 0.76), (0.075, 0.772), (0.075, 0.772), (0.068, 0.778), (0.012, 0.782), (0.012, 0.80)], (lb[0], lb[1], 0.0), 24)
    tb(steel, [(lb[0], lb[1], 0.79), j1], 0.0055, 8); tb(steel, [j1, hd], 0.0055, 8)
    for q in ((lb[0], lb[1], 0.80), j1, hd):
        lat(A + steel, aim(q[0], q[1], q[2], (0.7, 0.7, 0.0)), [(0.0, -0.012), (0.016, -0.012), (0.016, -0.012), (0.016, 0.012), (0.016, 0.012), (0.0, 0.012)], 12)
    Fh = aim(hd[0] + ldir.x * 0.025, hd[1] + ldir.y * 0.025, hd[2] + ldir.z * 0.025, -ldir)
    lat(A + steel, Fh, [(0.066, -0.105), (0.056, -0.05), (0.028, -0.005), (0.022, 0.02), (0.022, 0.02), (0.0, 0.024)], 20)
    lat(A + 'g_a_shade', Fh, [(0.026, -0.006), (0.053, -0.05), (0.063, -0.105), (0.063, -0.105), (0.066, -0.105)], 20)
    lat(A + 'g_a_lampw', Fh, [(0.0, -0.10), (0.022, -0.092), (0.03, -0.07), (0.022, -0.048), (0.0, -0.04)], 10)
    lp = Vector(hd) + ldir * 0.16
    LAMPS_IN.append(P(lp.x, lp.y, lp.z) + (0.5, 'spot 0.38 -1 0.38 26 42', 'night'))      # (2026-12-22: 26/42, was 35/70 - its light ran level across the room and laid the dining table's and chairs' shadows metres long over the floor)
    hx_, hy_ = 5.02, dyy + 0.22                                                                         # the headphones on their stand
    lt(steel, [(0.05, 0.76), (0.05, 0.768), (0.05, 0.768), (0.008, 0.772)], (hx_, hy_, 0.0), 18); tb(steel, [(hx_, hy_, 0.77), (hx_, hy_, 0.985)], 0.006, 8)
    tb(steel, [(hx_, hy_ - 0.03, 0.985), (hx_, hy_ + 0.03, 0.985)], 0.011, 8)
    tb('g_black', [(hx_ + 0.082 * math.cos(t), hy_, 0.905 + 0.09 * math.sin(t)) for t in (math.pi * (-0.12 + 1.24 * k / 16) for k in range(17))], 0.008, 6)
    for sx in (-1, 1):
        Fc = aim(hx_ + sx * 0.074, hy_, 0.875, (-sx, 0, 0.12))
        lat(A + 'g_black', Fc, [(0.0, -0.022), (0.036, -0.022), (0.042, -0.012), (0.042, 0.004), (0.042, 0.004), (0.0, 0.004)], 16)
        lat(A + leather, Fc, [(0.044, 0.002), (0.046, 0.012), (0.038, 0.022), (0.026, 0.016), (0.024, 0.004)], 16)
    collide(P(4.6, dyy, 0.0), P(6.2, dyy + 0.75, 0.76))
    # the desk chair's pads (its five-star foot and arms are floor33.py's and suite.py's): leather with five channels
    DC = fr(5.42, dyy - 0.41, 0.0, 0.0)
    def flat(w, d, z, slope=0.0): return lambda u, v: Vector(((2 * u - 1) * w, (2 * v - 1) * d, z + slope * (2 * v - 1) + 0.012 * (2 * u - 1) ** 2))
    shellpad(A + leather, DC, flat(0.245, 0.235, 0.475), 0.49, 0.47, 0.075, 8, 20, relief=lambda u, v: -0.006 * abs(math.cos(math.pi * 5 * v)) ** 10, roll=0.04)
    def dback(u, v): return Vector(((1 - 2 * u) * (0.225 - 0.03 * v), -0.24 - 0.05 * v + 0.035 * math.sin(math.pi * v) + 0.035 * (2 * u - 1) ** 2, 0.58 + 0.38 * v))
    shellpad(A + leather, DC, dback, 0.47, 0.45, 0.06, 8, 20, relief=lambda u, v: -0.006 * abs(math.cos(math.pi * 5 * v)) ** 10, roll=0.03)
    mark('desk')

    # ------------------------------------------------------------------ THE BED (its head to the slatted east wall)
    # A veneer platform that floats on a recessed base, a headboard of six upholstered upright channels, a mattress, a
    # linen duvet that hangs over three sides with long soft folds, its top turned back, pillows in two rows, a
    # lumbar cushion, a throw across the foot.
    E = W - 0.034                                                                                      # (the slats' face)
    rb(steel, (10.27, 5.21, 0.0), (E, 6.79, 0.20), 0.004, 1)
    rb(ven, (10.12, 5.06, 0.20), (E, 6.94, 0.28), 0.008, 2)
    # (2026-12-22: ONE upholstered board as wide as the bed and its two night stands, 4.35 .. 7.65, with twelve even
    #  channels pressed into it - it was six separate pads whose seams read as uneven)
    HB0, HB1, HBN = 4.35, 7.65, 12
    def hb(u, v): return Vector((E - 0.003, HB1 - (HB1 - HB0) * u, 0.30 + 1.10 * v))      # (on the slats' face; the padding stands 10 cm off it)
    def hb_seam(u, v):
        d = abs(u * HBN - round(u * HBN)) * (HB1 - HB0) / HBN      # metres to the nearest seam
        return -0.012 * math.exp(-(d / 0.011) ** 2)
    hb_us = sorted(set([0.0, 1.0] + [min(1.0, max(0.0, (k + s) / HBN)) for k in range(HBN + 1) for s in (-0.22, -0.09, -0.045, -0.02, 0.0, 0.02, 0.045, 0.09, 0.22, 0.5) if 0.0 <= (k + s) / HBN <= 1.0]
                       + [0.004, 0.008, 0.992, 0.996]))
    hb_vs = [0.0, 0.008, 0.02, 0.035, 0.5, 0.965, 0.98, 0.992, 1.0]
    def hb_h(u, v):
        e = min(u * (HB1 - HB0), (1.0 - u) * (HB1 - HB0), v * 1.10, (1.0 - v) * 1.10); k = 1.0 - min(1.0, e / 0.035)
        return 0.10 * math.sqrt(max(0.0, 1.0 - k * k))
    sheet(A + 'g_a_head', I, lambda u, v: hb(u, v) + Vector((-1.0, 0.0, 0.0)) * (hb_h(u, v) + hb_seam(u, v) * min(1.0, hb_h(u, v) / 0.10)), 0, 0, us=hb_us, vs=hb_vs)
    soft('g_a_linen', (10.17, 5.09, 0.28), (E - 0.10, 6.91, 0.51), rc=0.06, puff=0.01)
    def ridges(x, y):
        d1 = 0.62 * x + 0.78 * y; d2 = 0.85 * x - 0.52 * y
        return 0.035 + 0.016 * math.sin(d1 * 5.2 + 1.0) ** 2 + 0.010 * math.sin(d2 * 7.9 + 0.4) * math.sin(d1 * 2.1) + 0.006 * math.sin(d1 * 13.0)
    drape(A + 'g_a_linen', I, 10.145, 11.50, 5.075, 6.925, 0.515, 0.075, (0.22, 0.0, 0.22, 0.22), 46, 52, ridge=ridges, wave=0.011, seed=0.7)
    drape(A + 'g_a_linen', I, 11.30, 11.66, 5.068, 6.932, 0.572, 0.05, (0.0, 0.0, 0.19, 0.19), 8, 40, ridge=lambda x, y: 0.012 + 0.006 * math.sin(y * 9.0), wave=0.007, seed=2.1)      # the turned-back top
    drape(A + 'g_a_throw', I, 10.38, 10.98, 5.03, 6.97, 0.578, 0.085, (0.0, 0.0, 0.33, 0.33), 14, 60, ridge=lambda x, y: 0.008 * math.sin(y * 11.0 + x * 6.0) + 0.012 * math.sin(x * 23.0) ** 2, wave=0.013, seed=4.0)
    for (py, g_) in ((5.56, 'g_a_chair'), (6.44, 'g_a_chair')):                                         # two square cushions against the headboard
        pillow(A + g_, fr(E - 0.19, py, 0.80, 0.0, math.radians(-80)), 0.58, 0.60, 0.17)
    for (py, yw) in ((5.52, 0.05), (6.48, -0.04)):                                                      # two sleeping pillows leaning on them
        pillow(A + 'g_a_linen', fr(E - 0.40, py, 0.70, yw, math.radians(-58)), 0.48, 0.72, 0.19, 12, 10)
    pillow(A + 'g_a_cushion', fr(E - 0.63, 6.0, 0.655, 0.03, math.radians(-50)), 0.26, 0.52, 0.13)
    collide(P(10.15, 5.1, 0.0), P(W - 0.03, 6.9, 0.34))
    for ny in (4.65, 7.35): collide(P(11.77, ny - 0.26, 0.15), P(12.33, ny + 0.26, 0.54))      # (the two night stands suite.py hangs on the wall)
    # on the night stands: a paperback and a glass; a small succulent and a book
    book_flat(fr(11.80, 4.46, 0.538, 0.25), 0.13, 0.19, 0.022, 'g_a_art1')
    lt('g_glaze', [(0.03, 0.0), (0.034, 0.10), (0.034, 0.10), (0.031, 0.10), (0.028, 0.006), (0.0, 0.006)], (11.87, 4.82, 0.538), 14)
    book_flat(fr(11.80, 7.42, 0.538, -0.15), 0.14, 0.20, 0.026, 'g_a_cushion2')
    lt('g_a_pot', [(0.035, 0.0), (0.048, 0.05), (0.048, 0.05), (0.042, 0.05), (0.0, 0.042)], (11.88, 7.16, 0.538), 14)
    for k in range(14):
        a = k * 2.4; rr_ = 0.012 + 0.0022 * k
        leafblade(A + 'g_plant', Fr(Matrix.Translation(P(11.88 + rr_ * math.cos(a) * 0.4, 7.16 + rr_ * math.sin(a) * 0.4, 0.58)) @ Matrix.Rotation(a, 4, 'Z') @ Matrix.Rotation(math.radians(-62 + 3.4 * k), 4, 'Y')), 0.034 + 0.002 * k, 0.022, 0.5, 0.5, 3, 2)
    mark('bed')

    # ------------------------------------------------------------------ THE WARDROBE (on the bathroom's north wall)
    # Three tall lacquered doors with black finger pulls from floor to top, and an OPEN bay at its west end lined in
    # veneer: a rail with shirts and a jacket, a shelf of folded knitwear, a box, shoes.
    rb(steel, (9.03, 2.92, 0.0), (12.17, 3.46, 0.08), 0.003, 1)
    rb(steel, (9.82, 2.90, 0.08), (12.18, 3.478, 2.50), 0.003, 1)
    rb('g_a_lacq', (9.0, 2.90, 2.50), (12.2, 3.50, 2.55), 0.004, 1); rb('g_a_lacq', (12.18, 2.90, 0.08), (12.2, 3.50, 2.50), 0.003, 1)
    rb('g_a_lacq', (9.0, 2.90, 2.556), (12.2, 3.488, 3.58), 0.003, 1)                                    # (a filler panel to the ceiling, 12 mm back: a shadow line, no gap)
    for k in range(3):
        xa = 9.80 + k * 0.80
        rb('g_a_lacq', (xa + 0.0015, 3.478, 0.085), (xa + 0.7985, 3.498, 2.495), 0.003, 1)
        px_ = xa + (0.05 if k != 1 else 0.732)                                                           # (bar pulls 18 mm thick, standing off the door)
        rb(steel, (px_, 3.516, 0.92), (px_ + 0.018, 3.534, 1.58), 0.004, 1)
        for z_ in (0.98, 1.50): bx(steel, (px_ + 0.004, 3.498, z_), (px_ + 0.014, 3.517, z_ + 0.012))
    for (a, b) in (((9.0, 2.90, 0.08), (9.02, 3.50, 2.50)), ((9.78, 2.90, 0.08), (9.80, 3.50, 2.50)), ((9.02, 2.90, 0.08), (9.78, 2.915, 2.50)), ((9.02, 2.915, 0.08), (9.78, 3.49, 0.10)),
                   ((9.02, 2.915, 0.46), (9.78, 3.47, 0.48)), ((9.02, 2.915, 2.08), (9.78, 3.47, 2.10))):
        rb(ven, a, b, 0.003, 1)
    tb('g_metal', [(9.02, 3.20, 1.96), (9.78, 3.20, 1.96)], 0.011, 10)
    for (xx, g_, L_, sl_) in ((9.14, 'g_a_head', 0.74, True), (9.27, 'g_a_cushion2', 0.76, True), (9.41, 'g_a_chair', 0.72, True), (9.60, 'g_a_jacket', 0.86, True)):
        Fg = fr(xx, 3.20, 1.905, math.radians(90 + rnd.uniform(-5, 5)))
        hanger(Fg); garment(Fg, L_, g_, 0.20, 0.04 if g_ != 'g_a_jacket' else 0.055, sl_)
    for k, g_ in enumerate(('g_a_throw', 'g_a_cushion', 'g_a_head')):                                    # folded knitwear
        sb(g_, (9.07, 2.96 + 0.01 * k, 0.48 + k * 0.065), (9.39, 3.40 - 0.01 * k, 0.54 + k * 0.065), 0.04, 0.008, level=1)
    sb('g_a_linen', (9.46, 2.97, 0.48), (9.74, 3.38, 0.60), 0.03, 0.006, level=1); sb('g_a_linen', (9.46, 2.97, 0.61), (9.74, 3.38, 0.72), 0.03, 0.006, level=1)
    rb('g_a_throw', (9.08, 2.96, 2.10), (9.44, 3.42, 2.34), 0.01, 1); bx(leather, (9.22, 3.42, 2.19), (9.30, 3.423, 2.25))
    rb('g_a_rug2', (9.48, 2.96, 2.10), (9.74, 3.40, 2.28), 0.01, 1)
    for (xx, yaw_) in ((9.20, 0.0), (9.33, 0.04)): shoe(fr(xx, 3.22, 0.10, math.radians(90) + yaw_), leather, 'g_a_rug2')
    for (xx, yaw_) in ((9.55, -0.03), (9.67, 0.02)): shoe(fr(xx, 3.24, 0.10, math.radians(90) + yaw_), 'g_a_chair', 'g_a_throw')
    collide(P(9.0, 2.9, 0.0), P(12.2, 3.5, 3.58))
    mark('wardrobe')

    # ------------------------------------------------------------------ THE ENTRY: a bench, a jacket and a bag on the pegs
    for xx in (5.92, 6.78):
        rb(steel, (xx - 0.012, 0.05, 0.0), (xx + 0.012, 0.37, 0.008), 0.003, 1); rb(steel, (xx - 0.012, 0.05, 0.39), (xx + 0.012, 0.37, 0.40), 0.003, 1)
        for yy in (0.05, 0.362): rb(steel, (xx - 0.012, yy, 0.0), (xx + 0.012, yy + 0.008, 0.40), 0.003, 1)
    for k in range(6): rb(ven, (5.85, 0.032 + k * 0.061, 0.40), (6.85, 0.084 + k * 0.061, 0.425), 0.004, 1)
    shellpad(A + leather, fr(6.13, 0.21, 0.425), lambda u, v: Vector(((2 * u - 1) * 0.26, (2 * v - 1) * 0.165, 0.0)), 0.52, 0.33, 0.07, 10, 6, roll=0.035)
    shoe(fr(6.52, 0.20, 0.0, math.radians(92)), leather, 'g_a_rug2'); shoe(fr(6.64, 0.21, 0.0, math.radians(86)), leather, 'g_a_rug2')
    Fj = fr(6.14, 0.105, 1.66, 0.0); garment(Fj, 0.80, 'g_a_jacket', 0.19, 0.05, True)
    tb('g_a_jacket', [(6.14, 0.105, 1.655), (6.14, 0.13, 1.70)], 0.012, 6)                              # (its loop over the peg)
    sb('g_a_throw', (6.46, 0.045, 1.04), (6.74, 0.125, 1.38), 0.03, 0.012, level=1)                     # a canvas tote on the fourth peg
    for sx in (-1, 1):
        tb('g_a_throw', [(6.60 + sx * 0.09, 0.085, 1.37), (6.60 + sx * 0.06, 0.10, 1.56), (6.60, 0.125, 1.685), (6.60 - sx * 0.02, 0.10, 1.60)], 0.007, 5)
    collide(P(5.85, 0.0, 0.0), P(6.85, 0.40, 0.45))
    mark('entry')

    # ------------------------------------------------------------------ THE SHELF UNIT (south wall, east of the entry panels)
    # A black steel ladder frame, five veneer shelves. On them: books (no titles), vases, boxes, a leaning print, a
    # trailing plant.
    SZ = (0.18, 0.60, 1.02, 1.44, 1.86)
    for xx in (6.96, 7.90, 8.84):
        for yy in (0.035, 0.345):
            rb(steel, (xx - 0.01, yy - 0.01, 0.0), (xx + 0.01, yy + 0.01, 2.10), 0.002, 1)
        rb(steel, (xx - 0.01, 0.035, 2.08), (xx + 0.01, 0.345, 2.10), 0.002, 1)
        for z in SZ: bx(steel, (xx - 0.008, 0.045, z - 0.012), (xx + 0.008, 0.335, z))
    for z in SZ: rb(ven, (6.95, 0.02, z), (8.85, 0.36, z + 0.025), 0.004, 1)
    def books(xa, xb, z, lean_last=True):
        x = xa
        while x < xb - 0.05:
            t = rnd.uniform(0.02, 0.046); h = rnd.uniform(0.19, 0.275); d = rnd.uniform(0.15, 0.21)
            if x + t > xb: break
            book_up(x, 0.31 + rnd.uniform(-0.012, 0.012), z, t, d, h, rnd.choice(COVERS))
            x += t + 0.0015
        if lean_last and x + 0.09 < xb + 0.12:
            F = Fr(Matrix.Translation(P(x + 0.004, 0.11, z)) @ Matrix.Rotation(math.radians(-17), 4, 'Y'))
            rbx(A + rnd.choice(COVERS), F, (0.0, 0.0, 0.0), (0.03, 0.19, 0.24), 0.002, 1)
    def stack(x, y, z, n, yaw=0.0):
        for k in range(n):
            w_ = rnd.uniform(0.24, 0.29); t = rnd.uniform(0.022, 0.04)
            book_flat(fr(x + rnd.uniform(-0.01, 0.01), y + rnd.uniform(-0.008, 0.008), z, yaw + rnd.uniform(-0.12, 0.12)), w_, w_ * 0.72, t, rnd.choice(COVERS)); z += t
        return z
    def linen_box(xa, xb, z, h=0.24, g='g_a_throw'):
        rb(g, (xa, 0.05, z), (xb, 0.34, z + h), 0.012, 1); bx(leather, (0.5 * (xa + xb) - 0.035, 0.34, z + h * 0.55), (0.5 * (xa + xb) + 0.035, 0.343, z + h * 0.78))
    z = SZ[0] + 0.025; linen_box(7.02, 7.42, z); linen_box(7.46, 7.86, z); zt = stack(7.98, 0.07, z, 4); books(8.33, 8.80, z, False)
    z = SZ[1] + 0.025; books(6.99, 7.62, z); vase(fr(7.76, 0.20, z), 0.26, 0.07, 'g_a_planter', 0.38); books(7.94, 8.42, z); zt = stack(8.50, 0.08, z, 2, 0.2)
    lt('g_a_art3', [(0.045, 0.0), (0.06, 0.03), (0.06, 0.03), (0.052, 0.03), (0.0, 0.012)], (8.64, 0.19, zt), 14)
    z = SZ[2] + 0.025; vase(fr(7.10, 0.19, z), 0.30, 0.075, 'g_glaze', 0.30); zt = stack(7.24, 0.07, z, 3, 0.05); vase(fr(7.38, 0.17, zt), 0.11, 0.05, 'g_a_pot', 0.6)
    books(7.58, 7.86, z, False); books(7.94, 8.66, z)
    z = SZ[3] + 0.025
    framed(Fr(Matrix.Translation(P(7.30, 0.075, z + 0.022)) @ Matrix.Rotation(math.radians(9), 4, 'X')), 0.30, 0.30, coast(2), ven, 0.016, 0.02)
    vase(fr(7.66, 0.20, z), 0.17, 0.06, 'g_a_art1', 0.5); books(7.94, 8.40, z); vase(fr(8.62, 0.20, z), 0.22, 0.05, 'g_a_pot', 0.35)
    z = SZ[4] + 0.025; zt = stack(7.02, 0.07, z, 2); books(8.20, 8.62, z, False)
    # the trailing plant on the top shelf: a pot, vines that fall over the shelf's edge, small leaves along them
    lt('g_a_pot', [(0.07, 0.0), (0.095, 0.13), (0.10, 0.14), (0.10, 0.14), (0.088, 0.14), (0.0, 0.125)], (7.62, 0.20, z), 18)
    for k in range(9):
        a = -0.4 + k * 0.42 + rnd.uniform(-0.15, 0.15); L_ = rnd.uniform(0.30, 0.75)
        dx, dy = math.cos(a), abs(math.sin(a)) * 0.8 + 0.25
        pts = [(7.62, 0.20, z + 0.13)]
        for i in range(1, 9):
            s = i / 8
            out = min(s * 3.0, 1.0)
            pts.append((7.62 + dx * 0.11 * out + 0.02 * math.sin(s * 9 + k), 0.20 + dy * 0.16 * out, z + 0.13 + 0.05 * math.sin(min(s * 3.0, 1.0) * math.pi) - L_ * max(0.0, s - 0.3) / 0.7))
        tb('g_plant_d', pts, 0.0025, 4, caps=False)
        for i in range(2, 9):
            p = pts[i]; sd = 1 if (i + k) % 2 else -1
            leafblade(A + ('g_plant' if (i + k) % 3 else 'g_plant_d'), Fr(Matrix.Translation(P(*p)) @ Matrix.Rotation(a + sd * 1.2 + 0.3 * i, 4, 'Z') @ Matrix.Rotation(math.radians(35), 4, 'Y')), 0.055, 0.04, 0.3, 0.3, 3, 2)
    collide(P(6.95, 0.0, 0.0), P(8.85, 0.38, 2.10))
    mark('shelf unit')

    # ------------------------------------------------------------------ PLANTS
    def planter(cx, cy, r, h, g='g_a_planter'):
        lt(g, [(r * 0.72, 0.0), (r * 0.76, 0.006), (r, h - 0.012), (r + 0.004, h), (r + 0.004, h), (r - 0.012, h), (r - 0.02, h - 0.05), (0.0, h - 0.05)], (cx, cy, 0.0), 28)
        lt('g_soil', [(0.0, h - 0.045), (r - 0.018, h - 0.045)], (cx, cy, 0.0), 16)
    # the tall one in the living corner: three bending stems, broad leaves on stalks all the way up
    px, py = 0.42, 6.28
    planter(px, py, 0.20, 0.44)
    li = 0
    for s_ in range(3):
        a0 = 0.9 + s_ * 2.2; top = (1.85, 1.55, 1.25)[s_]; lean_ = (0.16, 0.30, 0.24)[s_]
        def stem(t): return Vector((px + 0.05 * math.cos(a0) + lean_ * t * t * math.cos(a0), py + 0.05 * math.sin(a0) + lean_ * t * t * math.sin(a0), 0.40 + (top - 0.40) * t))
        tb('g_plant_d', [stem(k / 10) for k in range(11)], 0.012, 6, r1=0.005)
        for k in range((11, 9, 8)[s_]):
            t = 0.28 + 0.72 * (k + 0.5) / (11, 9, 8)[s_]
            ang = li * 2.4 + rnd.uniform(-0.3, 0.3); li += 1
            p0 = stem(t); out = Vector((math.cos(ang), math.sin(ang), 0.0))
            if p0.x + out.x * 0.45 < 0.10: out.x = abs(out.x)                                         # (not into the wall)
            if p0.y + out.y * 0.45 > 6.72: out.y = -abs(out.y)                                        # (nor into the glass)
            p1 = p0 + out * (0.10 + 0.05 * rnd.random()) + Vector((0, 0, 0.07))
            tb('g_plant_d', [p0, 0.5 * (p0 + p1) + Vector((0, 0, 0.025)), p1], 0.004, 5, caps=False)
            L_ = (0.30 + 0.12 * rnd.random()) * (1.0 - 0.25 * t)
            F = Fr(Matrix.Translation(P(*p1)) @ Matrix.Rotation(math.atan2(out.y, out.x), 4, 'Z') @ Matrix.Rotation(math.radians(rnd.uniform(-18, 8)), 4, 'Y') @ Matrix.Rotation(rnd.uniform(-0.25, 0.25), 4, 'X'))
            leafblade(A + ('g_plant_d' if li % 3 == 0 else 'g_plant'), F, L_ * 1.15, L_ * 0.62, 0.30, 0.16, 7, 4, 0.55)
    collide(P(px - 0.2, py - 0.2, 0.0), P(px + 0.2, py + 0.2, 0.47))
    # the second, by the bed at the glass: upright sword leaves in a round planter
    px, py = 10.7, 9.55
    planter(px, py, 0.17, 0.40, 'g_a_pot')
    for k in range(15):
        a = k * 2.4; L_ = 0.55 + 0.5 * rnd.random(); lean_ = 0.10 + 0.22 * rnd.random(); r0 = 0.02 + 0.006 * k
        def blade(u, v, a=a, L_=L_, lean_=lean_, r0=r0, k=k):
            w = 0.036 * (1.0 - u) ** 0.55 * (0.5 + min(u * 6.0, 0.5)); s = 2.0 * v - 1.0
            out = r0 + lean_ * u * u; tw = a + 1.57 + 0.5 * u + 0.3 * k
            return Vector((px + out * math.cos(a) + s * w * math.cos(tw), py + out * math.sin(a) + s * w * math.sin(tw), 0.35 + L_ * u + 0.008 * abs(s)))
        sheet(A + ('g_plant_d' if k % 3 == 0 else 'g_plant'), I, blade, 7, 2, double=True)
    collide(P(10.45, 9.3, 0.0), P(10.95, 9.8, 0.5))
    # a herb pot on the worktop
    lt('g_a_pot', [(0.05, 0.92), (0.065, 1.02), (0.065, 1.02), (0.057, 1.02), (0.0, 1.005)], (1.05, 0.30, 0.0), 16)
    for k in range(22):
        a = k * 2.4; r_ = 0.008 + 0.0022 * k
        leafblade(A + ('g_plant' if k % 4 else 'g_plant_d'), Fr(Matrix.Translation(P(1.05 + r_ * math.cos(a), 0.30 + r_ * math.sin(a), 1.02 + 0.004 * (22 - k))) @ Matrix.Rotation(a, 4, 'Z') @ Matrix.Rotation(math.radians(-70 + 2.6 * k), 4, 'Y')), 0.07 + 0.002 * k, 0.045, 0.6, 0.3, 3, 2)
    mark('plants')

    # ------------------------------------------------------------------ ART (landscapes and abstract fields: no people)
    for (cy, kind) in ((5.24, 0), (6.0, 2), (6.76, 1)):                                                 # three over the bed, as wide as the bed
        framed(Fr(Matrix.Translation(P(E - 0.001, cy, 1.56)) @ Matrix.Rotation(math.radians(90), 4, 'Z')), 0.60, 0.86, arches(kind), 'g_black')
    # on the bathroom block: one wide coastal print over a slim console (a vase of dry stems, books, a bowl)
    framed(Fr(Matrix.Translation(P(9.019, 0.96, 1.22)) @ Matrix.Rotation(math.radians(90), 4, 'Z')), 1.16, 0.80, coast(1), ven, 0.022)
    rb(ven, (8.70, 0.46, 0.775), (8.995, 1.46, 0.80), 0.005, 2)
    for yy in (0.54, 1.38):
        rb(steel, (8.72, yy - 0.01, 0.0), (8.98, yy + 0.01, 0.010), 0.003, 1); rb(steel, (8.72, yy - 0.01, 0.765), (8.98, yy + 0.01, 0.775), 0.003, 1)
        for xx in (8.72, 8.97): rb(steel, (xx, yy - 0.01, 0.0), (xx + 0.01, yy + 0.01, 0.775), 0.003, 1)
    vase(fr(8.85, 0.66, 0.80), 0.24, 0.065, 'g_a_pot', 0.34)
    for k in range(5):
        a = k * 2.4 + 0.6; l = 0.14 + 0.04 * (k % 3)
        tip = (8.85 + 0.07 * math.cos(a) * 0.6, 0.66 + 0.09 * math.sin(a), 1.04 + l)
        tb('g_a_throw', [(8.85, 0.66, 1.0), (8.85 + 0.4 * (tip[0] - 8.85), 0.66 + 0.4 * (tip[1] - 0.66), 1.04 + 0.55 * l), tip], 0.0022, 5)
        lt('g_a_art3' if k % 2 else 'g_a_throw', [(0.0, -0.012), (0.006, -0.004), (0.007, 0.012), (0.0, 0.034)], tip, 6)
    for k, (g_, w_) in enumerate((('g_a_rug2', 0.27), ('g_a_canvas', 0.24))):
        book_flat(fr(8.74 + 0.01 * k, 0.98 + 0.012 * k, 0.80 + k * 0.03, 0.04 * k), 0.20, w_, 0.03, g_)
    lt('g_a_planter', [(0.05, 0.0), (0.085, 0.03), (0.09, 0.055), (0.09, 0.055), (0.082, 0.055), (0.07, 0.022), (0.0, 0.014)], (8.85, 1.30, 0.80), 18)
    collide(P(8.70, 0.46, 0.0), P(9.0, 1.46, 0.80))
    # on the east wall between the slats and the glass
    framed(Fr(Matrix.Translation(P(W - 0.002, 8.80, 1.40)) @ Matrix.Rotation(math.radians(90), 4, 'Z')), 0.56, 0.78, arches(3), 'g_black')
    # ON THE SILL along the glass (the ledge 0.75 m up, 17 cm inside the panes), clear of the desk and of the fourth
    # bay where he stands: books, a small plant and a candle in the west bays; a vase and books in the east one
    oy = P(0.0, 0.0, 0.0)[1]
    def sill(ax, d=0.17): return (ax, fy(x0w + ax, FLZ + 0.75) - oy - d, 0.752)
    for k, (g_, w_) in enumerate((('g_a_art2', 0.26), ('g_a_throw', 0.24), ('g_a_art1', 0.21))):
        q = sill(2.95); book_flat(fr(q[0] - 0.12 + 0.01 * k, q[1] - 0.10, q[2] + k * 0.028, 0.32 + 0.06 * k), w_, 0.18, 0.027, g_)
    q = sill(3.55)
    lt('g_a_pot', [(0.045, 0.0), (0.06, 0.09), (0.06, 0.09), (0.052, 0.09), (0.0, 0.078)], q, 14)
    for k in range(12):
        a = k * 2.4; rr_ = 0.008 + 0.002 * k
        leafblade(A + ('g_plant' if k % 3 else 'g_plant_d'), Fr(Matrix.Translation(P(q[0] + rr_ * math.cos(a), q[1] + rr_ * math.sin(a), q[2] + 0.09)) @ Matrix.Rotation(a, 4, 'Z') @ Matrix.Rotation(math.radians(-72 + 3.0 * k), 4, 'Y')), 0.09 + 0.004 * k, 0.04, 0.45, 0.35, 3, 2)
    q = sill(4.05)
    lt('g_a_planter', [(0.055, 0.0), (0.06, 0.012), (0.06, 0.012), (0.0, 0.012)], q, 16); lt('g_a_canvas', [(0.034, 0.012), (0.034, 0.095), (0.034, 0.095), (0.0, 0.09)], q, 14)
    lt('g_black', [(0.0015, 0.09), (0.0015, 0.105), (0.0, 0.105)], q, 4)
    vase(Fr(Matrix.Translation(P(*sill(11.25)))), 0.25, 0.065, 'g_glaze', 0.34)
    for k, (g_, w_) in enumerate((('g_a_canvas', 0.25), ('g_a_cushion', 0.22))):
        q = sill(10.75); book_flat(fr(q[0] - 0.10, q[1] - 0.10 + 0.01 * k, q[2] + k * 0.03, -0.2 + 0.1 * k), w_, 0.17, 0.03, g_)
    mark('art')

    # ------------------------------------------------------------------ LAMPS: the arc lamp over the sofa, the island's three pendants
    bx_, by_ = 4.50, 6.40; tx_, ty_ = 3.75, 5.60
    lt(stone, [(0.15, 0.0), (0.16, 0.008), (0.16, 0.052), (0.152, 0.06), (0.152, 0.06), (0.0, 0.06)], (bx_, by_, 0.0), 32)
    lt(steel, [(0.02, 0.06), (0.02, 0.09), (0.011, 0.10)], (bx_, by_, 0.0), 12)
    dh = Vector((tx_ - bx_, ty_ - by_, 0.0)); reach = dh.length; dh.normalize()
    arc_pts = [(bx_, by_, 0.09), (bx_, by_, 0.70)] + [(bx_ + dh.x * reach * (1.0 - math.cos(t)), by_ + dh.y * reach * (1.0 - math.cos(t)), 1.20 + 0.80 * math.sin(t)) for t in (TAU / 4 * k / 18 for k in range(19))]
    tb(steel, arc_pts, 0.0075, 8)
    tb(steel, [(tx_, ty_, 2.0), (tx_, ty_, 1.925)], 0.004, 6)
    lt(steel, [(0.18, 1.70), (0.178, 1.75), (0.16, 1.82), (0.11, 1.885), (0.05, 1.918), (0.012, 1.925), (0.0, 1.925)], (tx_, ty_, 0.0), 32)
    lt('g_a_shade', [(0.012, 1.917), (0.05, 1.91), (0.108, 1.878), (0.156, 1.815), (0.173, 1.75), (0.175, 1.70), (0.175, 1.70), (0.18, 1.70)], (tx_, ty_, 0.0), 32)
    lt(steel, [(0.0, 1.918), (0.018, 1.918), (0.018, 1.918), (0.016, 1.715), (0.0, 1.715)], (tx_, ty_, 0.0), 10)
    ball(A + 'g_a_lampw', P(tx_, ty_, 1.67), 0.05, seg=12, rings=8)                                    # (half of it under the rim: seen from the room)
    LAMPS_IN.append(P(tx_, ty_, 1.60) + (0.6, 'spot 0 -1 0 38 58', 'night'))      # (2026-12-22: 38/58, was 50/82 - as the desk lamp: from 1.6 m it threw a second long shadow of the dining set)
    collide(P(4.38, 6.28, 0.0), P(4.62, 6.52, 1.0))
    for k in range(3):                                                                                  # over the island: three slim black cylinders, brass inside
        cx_ = 1.95 + k * 0.55
        lt(steel, [(0.045, 2.05), (0.045, 2.33), (0.045, 2.33), (0.006, 2.335), (0.006, 2.36)], (cx_, 2.22, 0.0), 20)
        lt('g_a_shade', [(0.006, 2.325), (0.041, 2.32), (0.041, 2.05), (0.041, 2.05), (0.045, 2.05)], (cx_, 2.22, 0.0), 20)
        lt('g_a_lampw', [(0.0, 2.058), (0.024, 2.064), (0.032, 2.085), (0.032, 2.11)], (cx_, 2.22, 0.0), 12)
        tb(steel, [(cx_, 2.22, 2.36), (cx_, 2.22, 3.56)], 0.003, 5)
        lt(steel, [(0.0, 3.545), (0.045, 3.548), (0.05, 3.58)], (cx_, 2.22, 0.0), 14)
    mark('lamps')

    # ------------------------------------------------------------------ CURTAINS (stacked at both ends of the glass; the bays stay open)
    # Linen in soft pleats: tight under the pelmet, opening toward the hem, 2 cm clear of the floor; a sheer beside each.
    def curtain(g, xa, xb, folds, depth, a_top, a_hem, ph):
        za, zb = FLZ + 0.02, APT_TOP - 0.02
        def fn(u, v):
            x = xa + (xb - xa) * u; z = za + (zb - za) * v
            amp = a_hem + (a_top - a_hem) * v ** 0.6
            wv = math.sin(TAU * folds * u + ph) + 0.28 * math.sin(TAU * folds * 2.0 * u + 1.7 + ph) * (1.0 - v)
            return Vector((x + 0.012 * math.cos(TAU * folds * u + ph) * (1.0 - v), fy(x, z) - depth - amp * wv, z))
        sheet(A + g, WORLD, fn, int(folds * 8), 6, double=True)
    curtain('g_a_curtain', x0w + 0.05, x0w + 1.0, 8, 0.445, 0.022, 0.058, 0.0); curtain('g_a_curtain', x0w + W - 1.0, x0w + W - 0.05, 8, 0.445, 0.022, 0.058, 1.1)
    curtain('g_a_sheer', x0w + 0.98, x0w + 1.40, 5, 0.40, 0.012, 0.030, 0.6); curtain('g_a_sheer', x0w + W - 1.40, x0w + W - 0.98, 5, 0.40, 0.012, 0.030, 2.0)
    mark('curtains')
    print('APT FURNITURE', MARK[1][1:])

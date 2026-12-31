# The kit of tools/party/*.py: what a triangle is filed under, shapes (tools/mall/mall_geo.py) stamped in a turned frame,
# text and neon from Blender's own font, colliders, lamps, people, and the writers. Script frame: X east, Y north, Z up.
import bpy, math, os, random, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
for d in ('mall', 'mesh', 'paint'): sys.path.insert(0, os.path.join(ROOT, 'tools', d))
import mall_geo as M
from mesh_parts import MeshParts
exec(open(os.path.join(ROOT, 'tools', 'doors', 'door_lib.py')).read())
exec(open(os.path.join(ROOT, 'tools', 'paint', 'paint_lib.py'), encoding='utf-8').read())
TAU = 2 * math.pi
OUT = os.path.join(ROOT, 'levels', 'city', 'places', 'afterglow'); os.makedirs(OUT, exist_ok=True)
RNG = random.Random(61)
G, COL, OUTL, INL, SHEL, PADS, TXT, BAYS, RIG = {}, [], [], [], [], [], [], [], []
SET = ['s']; NEAR = [0]
A4 = 4096.0; C4 = 800.0 / 4000.0


class zone:
    """with zone('b', 60): what follows goes to set b, drawn within 60 m."""
    def __init__(self, s=None, near=None): self.s, self.n = s, near
    def __enter__(self): SET.append(self.s or SET[-1]); NEAR.append(NEAR[-1] if self.n is None else self.n)
    def __exit__(self, *a): SET.pop(); NEAR.pop()


def gname(g): return '%s.%s%s' % (SET[-1], g, '@%d' % NEAR[-1] if NEAR[-1] else '')


class Fr:
    """A frame: x, y, z and a turn (radians, counter-clockwise; at 0 the thing's front looks to -Y, south)."""
    def __init__(self, x=0.0, y=0.0, z=0.0, a=0.0): self.o = (x, y, z); self.a = a; self.c, self.s = math.cos(a), math.sin(a)
    def P(self, x, y, z=0.0): return (self.o[0] + x * self.c - y * self.s, self.o[1] + x * self.s + y * self.c, self.o[2] + z)
    def add(self, g, m):
        o, c, s = self.o, self.c, self.s; out = G.setdefault(gname(g), [])
        for (p, n, t) in m.c:
            out.append(((o[0] + p[0] * c - p[1] * s, o[1] + p[0] * s + p[1] * c, o[2] + p[2]), (n[0] * c - n[1] * s, n[0] * s + n[1] * c, n[2]), t))
    def sub(self, x, y, z=0.0, a=0.0): p = self.P(x, y, z); return Fr(p[0], p[1], p[2], self.a + a)
    def r(self, g, x0, y0, z0, x1, y1, z1, r=0.012, seg=2, uvf=None): self.add(g, M.rbox(M.Mesh(), (x0, y0, z0), (x1, y1, z1), r, seg, uvf))
    def b(self, g, x0, y0, z0, x1, y1, z1): self.add(g, M.pbox(M.Mesh(), (x0, y0, z0), (x1, y1, z1)))
    def cyl(self, g, p, q, r, seg=12, r1=None, caps=True): self.add(g, M.cyl(M.Mesh(), p, q, r, seg, caps, r1))
    def tube(self, g, pts, r, seg=8, closed=False): self.add(g, M.tube(M.Mesh(), pts, r, seg, not closed, closed))
    def lathe(self, g, prof, x=0, y=0, z=0, seg=20, c0=False, c1=False, sy=1.0): self.add(g, M.lathe(M.Mesh(), prof, seg, (x, y, z), c0, c1, None, sy))
    def ball(self, g, x, y, z, rx, ry=None, rz=None, seg=16, rings=10): self.add(g, M.ellip(M.Mesh(), (x, y, z), rx, ry or rx, rz or rx, seg, rings))
    def ring(self, g, x, y, z, R, r, seg=28, sides=8, plane='xy'): self.add(g, M.torus(M.Mesh(), (x, y, z), R, r, seg, sides, plane))
    def quad(self, g, a, b, c, d, t=None, both=False):
        m = M.Mesh(); m.quad(a, b, c, d, t=t)
        if both: m.quad(d, c, b, a, t=None if t is None else [t[3], t[2], t[1], t[0]])
        self.add(g, m)
    def poly(self, g, pts, z, up=True):
        """A flat convex outline."""
        m = M.Mesh()
        for i in range(1, len(pts) - 1):
            a, b, c = pts[0], pts[i], pts[i + 1]
            if ((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0) != up: b, c = c, b
            m.tri((a[0], a[1], z), (b[0], b[1], z), (c[0], c[1], z))
        self.add(g, m)
    def prism(self, g, pts, z0, z1, top=True, bottom=True, g2=None):
        """An outline (counter-clockwise from above) pulled up from z0 to z1."""
        m = M.Mesh(); n = len(pts)
        for i in range(n):
            a, b = pts[i], pts[(i + 1) % n]; m.quad((a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1))
        self.add(g, m)
        if top: self.poly(g2 or g, pts, z1)
        if bottom: self.poly(g2 or g, pts, z0, False)
    def solid(self, x0, y0, z0, x1, y1, z1):
        p = [self.P(x, y) for x in (x0, x1) for y in (y0, y1)]
        COL.append((min(q[0] for q in p), min(q[1] for q in p), self.o[2] + z0, max(q[0] for q in p), max(q[1] for q in p), self.o[2] + z1))
    def lamp(self, x, y, z, k=0.8, col=None, spot=None): p = self.P(x, y, z); INL.append((p, k, spot))
    def who(self, role, x, y, z=0.0, look=0.0, aim=None, *extra):
        """Somebody: the way he looks is the frame's front turned by `look` (radians, counter-clockwise)."""
        p = self.P(x, y, z); a = self.a + look; d = (math.sin(a), -math.cos(a)); q = self.P(*aim) if aim else (p[0] + d[0], p[1] + d[1], p[2] + 1.2)
        RIG.append('cast %s %.3f %.3f %.3f %.4f %.3f %.3f %.3f%s' % (role, p[0], p[2], -p[1], math.atan2(d[0], d[1]), q[0], q[2], -q[1], ''.join(' %g' % e for e in extra)))
    def rig(self, kind, x, y, z, *extra): p = self.P(x, y, z); RIG.append('%s %.3f %.3f %.3f%s' % (kind, p[0], p[2], -p[1], ''.join(' %g' % e for e in extra)))


W = Fr()                                                       # the plot itself
def cell_uv(k, inset=0.0):
    x, y = (k % 5) * C4, (k // 5) * C4; i = inset * C4; return (x + i, y + i, x + C4 - i, y + C4 - i)
def pic(fr, g, x0, x1, z0, z1, y, uv, face=1):
    """An upright picture in the frame's xz plane at y, seen from -y (face 1) or +y (-1). uv = (u0, v0, u1, v1), v0 its top."""
    u0, v0, u1, v1 = uv
    if face > 0: fr.quad(g, (x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1), [(u0, v1), (u1, v1), (u1, v0), (u0, v0)])
    else: fr.quad(g, (x1, y, z0), (x0, y, z0), (x0, y, z1), (x1, y, z1), [(u0, v1), (u1, v1), (u1, v0), (u0, v0)])


# ---- text
def _curve(body, size, **kw):
    cu = bpy.data.curves.new('t', 'FONT'); cu.body = body; cu.size = size; cu.align_x = 'CENTER'
    for k, v in kw.items(): setattr(cu, k, v)
    ob = bpy.data.objects.new('t', cu); bpy.context.scene.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get())); me.calc_loop_triangles()
    m = M.Mesh()
    for t in me.loop_triangles:
        q = [me.vertices[i].co for i in t.vertices]; m.tri(*[(v.x, -v.z, v.y) for v in q])
    bpy.data.objects.remove(ob); bpy.data.meshes.remove(me); bpy.data.curves.remove(cu); return m
def text(fr, g, body, size, x, y, z, depth=0.0, res=3):
    """Letters standing on z, seen from -y; the middle of the baseline at x."""
    fr.sub(x, y, z).add(g, _curve(body, size, extrude=depth, resolution_u=res))
def neon(fr, g, body, size, x, y, z, r=0.022, space=1.06):
    """The letters' outlines as glass tubes, on stand-offs of their own colour."""
    fr.sub(x, y, z).add(g, _curve(body, size, fill_mode='NONE', bevel_depth=r, bevel_resolution=2, resolution_u=5, space_character=space))


# ---- templates: built once, stamped often
_T = {}
class Tmpl:
    def __init__(self): self.g = {}
    def m(self, g): return self.g.setdefault(g, M.Mesh())
def tmpl(fn):
    def get(*a):
        k = (fn.__name__,) + a
        if k not in _T: t = Tmpl(); fn(t, *a); _T[k] = t
        return _T[k]
    return get
def stamp(fr, t, x=0.0, y=0.0, z=0.0, a=0.0):
    f = fr.sub(x, y, z, a)
    for g, m in t.g.items(): f.add(g, m)
    return f


# ---- writers
def gp(p): return (p[0], p[2], -p[1])
def write_mesh(name, pred, origin=(0, 0, 0)):
    n = 0; k = 0
    with MeshParts(os.path.join(OUT, name)) as f:
        for g in sorted(G):
            if not pred(g): continue
            v = G[g]; f.group(g, len(v) // 3); n += len(v) // 3; k += 1
            f.write(''.join('%.4f %.4f %.4f %.3f %.3f %.3f %.5g %.5g\n' % (p[0] - origin[0], p[2] - origin[2], -(p[1] - origin[1]), q[0], q[2], -q[1], t[0], t[1]) for p, q, t in v))
    print('PARTY %-22s %8d triangles %4d groups' % (name, n, k)); return n
def write_sidecars():
    with open(os.path.join(OUT, 'afterglow.col'), 'w', newline='\n') as f:
        f.write('# Afterglow (tools/party/make_party.py), game space from the plot\'s middle: colliders, lamps, roofs, pads, bays, planting\n')
        for x0, y0, z0, x1, y1, z1 in COL: f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' % (x0, z0, -y1, x1, z1, -y0))
        for p in OUTL: f.write('light %.3f %.3f %.3f\n' % gp(p))
        for p, k, s in INL:
            f.write('lightin %.3f %.3f %.3f %.2f%s\n' % (gp(p) + (k, '' if s is None else ' spot %.3f %.3f %.3f %g %g' % (s[0], s[2], -s[1], s[3], s[4]))))
        for x0, y0, x1, y1, t in SHEL: f.write('shelter %.3f %.3f %.3f %.3f %.3f 1.5\n' % (x0, -y1, x1, -y0, t))
        for x0, y0, x1, y1, h in PADS: f.write('pad %.3f %.3f %.3f %.3f %.3f %.3f\n' % (x0, -y1, x1, -y0, h, h))
        f.write('deck -70 0 70 0 120\n')      # (the whole paved plot: no grass, flower or pebble on it - engine/ground_cover.h)
        for t in TXT: f.write(t + '\n')
        for x, y, z, yaw, k in BAYS: f.write('bay %.3f %.3f %.3f %.4f %.2f\n' % (x, z, -y, yaw, k))
    with open(os.path.join(OUT, 'afterglow.rig'), 'w', newline='\n') as f:
        f.write('# Afterglow: its people, show lamps and speakers (engine/party_centre.h reads it; tools/party/make_party.py wrote it),\n# game space from the plot\'s middle\n')
        for t in RIG: f.write(t + '\n')
def plant(kind, x, y, z, h, where='out'): TXT.append('plant %s %.3f %.3f %.3f %.3f %s' % (kind, x, z, -y, h, where))
def planter(x0, y0, x1, y1, z, where='out', style='mixed'): TXT.append('planter %.3f %.3f %.3f %.3f %.3f %s %s' % (x0, -y1, x1, -y0, z, where, style))

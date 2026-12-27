# Traffic lights (2026-12-02): run in Blender -  blender -b --python tools/signal/make_signal.py
# Writes levels/city/signal/signal.mesh (the pole, its mast arm, two heads with dark lenses) and
# lamp_r.mesh / lamp_y.mesh / lamp_g.mesh (the lit lenses of both heads: the engine draws the one
# that is on - vk_engine/signals.cpp), and signal.blend.
# Origin: the pole's foot, on the right-hand verge. The traffic it faces drives toward +Y; the
# arm reaches over the lane (-X); the lenses look back at the drivers (-Y).
# Game coordinates: x = X, y = Z, z = -Y (as every model here).
import bpy, bmesh, math, os
from mathutils import Vector, Matrix

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'levels', 'city', 'signal')
os.makedirs(OUT, exist_ok=True)
TAU = 2.0 * math.pi
G = {}
BLACK, STEEL, WHITE, YELLOW, OFF = 'g_black', 'g_metal', 'g_white', 'g_yellow', 'g_sig_off'

def planar_uv(p, n):
    if abs(n.z) > 0.95: t, b = Vector((1, 0, 0)), Vector((0, 1, 0))
    else:
        t = Vector((0, 0, 1)).cross(n).normalized()
        b = n.cross(t).normalized()
    return (p.dot(t), -p.dot(b))


def tri(g, a, b, c, n=None):
    a, b, c = Vector(a), Vector(b), Vector(c)
    fn = (b - a).cross(c - a)
    if fn.length < 1e-10: return
    fn.normalize()
    N = [fn, fn, fn] if n is None else [Vector(x).normalized() for x in n]
    G.setdefault(g, []).extend([(a, N[0], planar_uv(a, fn)), (b, N[1], planar_uv(b, fn)), (c, N[2], planar_uv(c, fn))])


def quad(g, a, b, c, d): tri(g, a, b, c); tri(g, a, c, d)
def quad2(g, a, b, c, d): quad(g, a, b, c, d); quad(g, d, c, b, a)


def box(g, lo, hi):
    x0, y0, z0 = [min(a, b) for a, b in zip(lo, hi)]; x1, y1, z1 = [max(a, b) for a, b in zip(lo, hi)]
    quad(g, (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)); quad(g, (x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0))
    quad(g, (x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)); quad(g, (x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1))
    quad(g, (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)); quad(g, (x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1))


def rbox(g, lo, hi, r=0.05, seg=3, M=None):
    """A box with rounded edges: Blender's bevel modifier on a cube, evaluated - smooth normals.
    M (a 4x4 Matrix) places it, about the box's own middle, when given."""
    x0, y0, z0 = [min(a, b) for a, b in zip(lo, hi)]; x1, y1, z1 = [max(a, b) for a, b in zip(lo, hi)]
    r = min(r, 0.49 * min(x1 - x0, y1 - y0, z1 - z0))
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector((x0 + (v.co.x + 0.5) * (x1 - x0), y0 + (v.co.y + 0.5) * (y1 - y0), z0 + (v.co.z + 0.5) * (z1 - z0)))
    me = bpy.data.meshes.new('rb'); bm.to_mesh(me); bm.free()
    for p in me.polygons: p.use_smooth = True
    ob = bpy.data.objects.new('rb', me); bpy.context.scene.collection.objects.link(ob)
    md = ob.modifiers.new('bev', 'BEVEL'); md.width = r; md.segments = seg; md.limit_method = 'NONE'
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()); em = ev.to_mesh(); em.calc_loop_triangles()
    V = em.vertices
    if M is not None:
        c = Vector((0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1)))
        R3 = M.to_3x3()
        P = lambda p: M @ (p - c) + c
        Nf = lambda n: (R3 @ n).normalized()
    else:
        P = lambda p: p
        Nf = lambda n: n
    for t in em.loop_triangles:
        i0, i1, i2 = t.vertices
        tri(g, P(V[i0].co), P(V[i1].co), P(V[i2].co), (Nf(V[i0].normal), Nf(V[i1].normal), Nf(V[i2].normal)))
    ev.to_mesh_clear(); bpy.data.objects.remove(ob); bpy.data.meshes.remove(me)


def cyl(g, p0, p1, r, seg=14, caps=True):
    p0, p1 = Vector(p0), Vector(p1)
    ax = (p1 - p0).normalized()
    u = ax.cross(Vector((0, 0, 1)))
    if u.length < 1e-4: u = ax.cross(Vector((1, 0, 0)))
    u.normalize(); v = ax.cross(u)
    ring = [(u * math.cos(TAU * i / seg) + v * math.sin(TAU * i / seg)) for i in range(seg)]
    for i in range(seg):
        a, b = ring[i], ring[(i + 1) % seg]
        tri(g, p0 + a * r, p0 + b * r, p1 + b * r, (a, b, b)); tri(g, p0 + a * r, p1 + b * r, p1 + a * r, (a, b, a))
        if caps:
            tri(g, p0, p0 + b * r, p0 + a * r, (-ax, -ax, -ax)); tri(g, p1, p1 + a * r, p1 + b * r, (ax, ax, ax))



def write(name):
    with open(os.path.join(OUT, name), 'w', newline='\n') as f:
        for g, v in G.items():
            f.write('mesh %s %d\n' % (g, len(v) // 3))
            for p, n, uv in v:
                f.write('%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f\n' % (p.x, p.z, -p.y, n.x, n.z, -n.y, uv[0], uv[1]))
    return sum(len(v) for v in G.values()) // 3


def to_blend(col_name):
    col = bpy.data.collections.new(col_name); bpy.context.scene.collection.children.link(col)
    for g, v in G.items():
        me = bpy.data.meshes.new(col_name + '_' + g)
        me.from_pydata([tuple(p) for p, _, _ in v], [], [(i, i + 1, i + 2) for i in range(0, len(v), 3)]); me.update()
        col.objects.link(bpy.data.objects.new(col_name + '_' + g, me))


# The heads: (x, z of the middle lens). Lens spacing 0.33, radius 0.105. Keep in step with signals.cpp kHead.
HEADS = ((-3.3, 5.25), (-0.42, 3.05))
STEP, LR = 0.33, 0.105
ARM_Z = 5.95


def optical_face(material, x, y, z, r):
    # Convex glass faces traffic (-Y). A shallow crown catches the sky.
    n=24
    for i in range(n):
        def rim(j):
            a=TAU*j/n
            return Vector((math.cos(a),0,math.sin(a)))
        a,b=rim(i),rim(i+1)
        p=Vector((x,y,z))
        front=Vector((0,-1,0))
        tri(material,p+front*.012,p+r*a,p+r*b,(front,front+a*.34,front+b*.34))


def head(hx, hz):
    w, d, h = 0.40, 0.26, 1.12
    # The outer edge remains white against dark trees. The central shell
    # has a removable front cover, hinge tabs and a cable trunk behind it.
    box(WHITE, (hx-.36,.045,hz-.72), (hx+.36,.065,hz+.72))
    box(BLACK, (hx-.33,.035,hz-.69), (hx+.33,.069,hz+.69))
    rbox(BLACK, (hx-w/2,-.20,hz-h/2), (hx+w/2,.04,hz+h/2), .035, 2)
    box(OFF, (hx-.17,-.213,hz-.514), (hx+.17,-.198,hz+.514))
    box(BLACK, (hx-.045,.069,hz-.49), (hx+.045,.113,hz+.49))
    for k in (1,0,-1):
        z=hz+k*STEP
        for sign in (-1,1):
            u=hx+sign*.181
            box(BLACK,(u-.012,-.218,z-.066),(u+.012,-.172,z+.066))
        # Stepped lens retainer with a rolled visor tapering down both sides.
        cyl(BLACK,(hx,-.203,z),(hx,-.237,z),.137,24)
        optical_face(OFF,hx,-.240,z,LR)
        for i in range(12):
            def lip(j):
                a=math.pi*j/12
                u,v=math.cos(a),math.sin(a)
                q=-.33-.124*v
                return [(hx+u*r, y, z+v*r) for r,y in
                        ((.134,-.221),(.134,q),(.141,q),(.141,q+.013))]
            a,b=lip(i),lip(i+1)
            quad2(BLACK,a[0],a[1],b[1],b[0])
            quad(BLACK,a[1],a[2],b[2],b[1])
            quad(OFF,a[2],a[3],b[3],b[2])
    for dx in (-.287,.287):
        for dz in (-.62,.62):
            cyl(STEEL,(hx+dx,.036,hz+dz),(hx+dx,.026,hz+dz),.013,6)


def signal():
    cyl(STEEL, (0, 0, 0.0), (0, 0, 0.5), 0.15, 16)                                    # the base
    box(YELLOW, (-0.152, -0.152, 0.5), (0.152, 0.152, 0.56))
    cyl(STEEL, (0, 0, 0.5), (0, 0, ARM_Z + 0.25), 0.085, 16)                          # the pole
    cyl(STEEL, (0.0, 0, ARM_Z), (-3.75, 0, ARM_Z + 0.12), 0.06, 12)                   # the mast arm, a little rise
    cyl(STEEL, (0, 0, 4.6), (-1.6, 0, ARM_Z + 0.03), 0.03, 8)                         # its stay
    hx, hz = HEADS[0]
    cyl(STEEL, (hx, 0.05, hz + 0.72), (hx, 0.05, ARM_Z + 0.1), 0.03, 8)               # the hanger
    head(hx, hz)
    hx, hz = HEADS[1]
    cyl(STEEL, (hx, 0.06, hz + 0.3), (0.0, 0.06, hz + 0.3), 0.025, 8)                 # the brackets
    cyl(STEEL, (hx, 0.06, hz - 0.3), (0.0, 0.06, hz - 0.3), 0.025, 8)
    head(hx, hz)
    # Pole flange, anchor nuts, slip joints and saddle clamps for the arm.
    cyl(STEEL,(0,0,.002),(0,0,.068),.227,16)
    for k in range(6):
        a=TAU*k/6
        x,y=.188*math.cos(a),.188*math.sin(a)
        cyl(STEEL,(x,y,.067),(x,y,.115),.022,6)
    for z in (.57,2.75,3.35,4.6,ARM_Z):
        cyl(STEEL,(0,0,z-.045),(0,0,z+.045),.108,12)
    # Weatherproof cabinet with recessed access panel, rain cap, louvres,
    # lock and two hinges. It stays within the roadside service footprint.
    box(BLACK,(.361,-.19,0),(.839,.19,.102))
    rbox(STEEL,(.35,-.19,.088),(.85,.2,1.121),.013,2)
    box(BLACK,(.367,-.197,.141),(.833,-.189,1.089))
    box(STEEL,(.376,-.207,.152),(.824,-.197,1.079))
    box(STEEL,(.34,-.227,1.115),(.86,.216,1.15))
    for z in (.274,.91):
        cyl(STEEL,(.366,-.205,z-.043),(.366,-.205,z+.043),.011,8)
    for k in range(6):
        z=.224+.036*k
        box(BLACK,(.437,-.209,z),(.763,-.207,z+.012))
        quad(STEEL,(.426,-.223,z+.008),(.774,-.223,z+.008),
             (.774,-.207,z+.024),(.426,-.207,z+.024))
    box(BLACK,(.748,-.211,.578),(.796,-.207,.707))
    cyl(STEEL,(.772,-.211,.674),(.772,-.236,.674),.016,10)
    box(STEEL,(.763,-.239,.602),(.781,-.222,.675))
    box(YELLOW,(.541,-.209,.806),(.659,-.207,.914))
    tri(BLACK,(.59,-.211,.824),(.64,-.211,.878),(.583,-.211,.866))
    tri(BLACK,(.61,-.211,.898),(.561,-.211,.844),(.618,-.211,.853))


def lamp(mat, k):
    for hx, hz in HEADS:
        optical_face(mat,hx,-.248,hz+k*STEP,LR*.97)


def stats(name, n): print('%-16s %6d triangles' % (name, n))


signal(); stats('signal.mesh', write('signal.mesh')); to_blend('signal'); G.clear()
for mat, k, nm in (('g_sig_r', 1, 'lamp_r'), ('g_sig_y', 0, 'lamp_y'), ('g_sig_g', -1, 'lamp_g')):
    lamp(mat, k); stats(nm + '.mesh', write(nm + '.mesh')); to_blend(nm); G.clear()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'signal.blend'))

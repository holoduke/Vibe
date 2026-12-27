# WHAT IS LEFT OF HER: Lieutenant Laura's identity tags on their ball chain, lying where she fell (the intro's flashback,
# 2026-12-23; instead of a covered shape on the ground). Run in Blender:
#   blender -b --python tools/story/make_tag.py            (TAG_PREVIEW=<file.png>: a look at it)
# Writes levels/city/story/tag/tag.mesh (groups `g_brushed` the two plates with their stamped lines, `g_brushed_u` the balls).
# THE FRAME: the origin on the ground under the upper plate's middle; x along the plate (its lines read left to right), y up,
# z down the plate (toward the reader). Metres: a plate is 50 x 29 mm.
import bpy, math, os, random
from mathutils import Vector, Matrix
bpy.ops.wm.read_factory_settings(use_empty=True)
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
exec(open(os.path.join(ROOT, 'tools', 'power', 'power_lib.py')).read())      # (tri, zone and the groups)
L, W, T, R = 0.050, 0.029, 0.0011, 0.0135
LINES = [('LT. LAURA', 0.0062), ('31 04 17 22', -0.0002), ('O POS', -0.0066)]
random.seed(5)

def outline(l, w, r, n=14):
    p = []
    for cx, cy, a0 in ((l / 2 - r, w / 2 - r, 0), (-l / 2 + r, w / 2 - r, 90), (-l / 2 + r, -w / 2 + r, 180), (l / 2 - r, -w / 2 + r, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n); p.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return p

def plate(M, words):
    obs = []
    # the blank with a rolled rim: rings from the middle outward
    prof = [(0.0030, T), (0.0021, T), (0.0014, T + 0.0006), (0.0006, T + 0.0006), (0.0, T * 0.8), (0.0, T * 0.3), (0.0006, 0.0)]
    rings = [[(x, y, z) for x, y in outline(L - 2 * d, W - 2 * d, R - d)] for d, z in prof]
    V = [v for r in rings for v in r]; n = len(rings[0]); F = []
    for a in range(len(rings) - 1):
        for k in range(n): F.append((a * n + k, (a + 1) * n + k, (a + 1) * n + (k + 1) % n, a * n + (k + 1) % n))
    F.append(tuple(range(n))); F.append(tuple(reversed(range((len(rings) - 1) * n, len(rings) * n))))
    me = bpy.data.meshes.new('plate'); me.from_pydata(V, [], F); obs.append(me)
    if words:
        for s, y in LINES:
            c = bpy.data.curves.new('t', 'FONT'); c.body = s; c.size = 0.0062; c.align_x = 'CENTER'; c.align_y = 'CENTER'
            c.extrude = 0.00028; c.bevel_depth = 0.00010; c.bevel_resolution = 1; c.resolution_u = 4; c.space_character = 1.12
            ob = bpy.data.objects.new('t', c); bpy.context.scene.collection.objects.link(ob); bpy.context.view_layer.update()
            m = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
            m.transform(Matrix.Translation((-0.001, y, T + 0.00022))); obs.append(m)
    for k, me in enumerate(obs):          # (the stamped lines filled dark, as a worn tag's are: they read in the rain)
        me.transform(M); o = bpy.data.objects.new('plate', me); bpy.context.scene.collection.objects.link(o)
        tris_of(o, 'steel_dark' if k else 'g_brushed')

def tris_of(o, group):
    me = o.data; me.calc_loop_triangles()
    for t in me.loop_triangles:
        P = [o.matrix_world @ me.vertices[i].co for i in t.vertices]
        tri(group, *P)

def sphere(c, r):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=12, ring_count=8, radius=r, location=c); o = bpy.context.object
    bpy.context.view_layer.update(); me = o.data; me.calc_loop_triangles()
    for t in me.loop_triangles:
        P = [o.matrix_world @ me.vertices[i].co for i in t.vertices]; tri('g_brushed_u', *P, n=[p - Vector(c) for p in P])

zone('t')
under = Matrix.Translation((0.010, -0.013, 0.0)) @ Matrix.Rotation(math.radians(-24), 4, 'Z')
plate(under, False)
over = Matrix.Translation((0, 0, 0.0021)) @ Matrix.Rotation(math.radians(2.2), 4, 'X') @ Matrix.Rotation(math.radians(-1.6), 4, 'Y')
plate(over, True)
# the chain: from the plate's hole out and round in a loose loop, broken open - its two ends apart
ctl = [(-0.0215, 0.000, 0.0042), (-0.034, 0.004, 0.0014), (-0.055, 0.020, 0.0012), (-0.060, 0.048, 0.0012), (-0.030, 0.062, 0.0012), (0.004, 0.050, 0.0012), (0.036, 0.058, 0.0012),
       (0.070, 0.046, 0.0012), (0.088, 0.016, 0.0012), (0.112, 0.004, 0.0012), (0.131, 0.018, 0.0012)]
def cr(p0, p1, p2, p3, t): return tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for a, b, c, d in zip(p0, p1, p2, p3))
pts = []
for i in range(len(ctl) - 1):
    q = [ctl[max(0, i - 1)], ctl[i], ctl[i + 1], ctl[min(len(ctl) - 1, i + 2)]]
    for k in range(60): pts.append(Vector(cr(*q, k / 60)))
d, last = 0.0, pts[0]; sphere(pts[0], 0.0012)
for p in pts[1:]:
    d += (p - last).length; last = p
    if d >= 0.0031: sphere(p, 0.0012); d = 0.0
out = os.path.join(ROOT, 'levels', 'city', 'story', 'tag'); os.makedirs(out, exist_ok=True)
# (written here, to a hundredth of a millimetre: power_lib's writer rounds to whole ones)
with open(os.path.join(out, 'tag.mesh'), 'w', newline='\n') as fo:
    for g, v in G.items():
        fo.write('mesh %s %d\n' % (g, len(v) // 3))
        fo.write(''.join('%.5f %.5f %.5f %.2f %.2f %.2f %.3f %.3f\n' % (p.x, p.z, -p.y, n.x, n.z, -n.y, uv[0], uv[1]) for (p, n, uv) in v))
    print('triangles', sum(len(v) for v in G.values()) // 3)
if os.environ.get('TAG_PREVIEW'):
    s = bpy.context.scene; s.render.engine = 'CYCLES'; s.cycles.samples = 32; s.render.resolution_x, s.render.resolution_y = 1000, 600
    m = bpy.data.materials.new('m'); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']; b.inputs['Metallic'].default_value = 1; b.inputs['Roughness'].default_value = 0.35
    for o in s.objects:
        if o.type == 'MESH': o.data.materials.append(m)
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(cam); s.camera = cam
    cam.location = (0.02, -0.17, 0.12); cam.rotation_euler = (Vector((0.012, 0.012, 0)) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    l = bpy.data.objects.new('l', bpy.data.lights.new('l', 'AREA')); l.data.energy = 0.6; l.data.size = 0.2; l.location = (-0.2, 0.3, 0.25); l.rotation_euler = (-l.location).to_track_quat('-Z', 'Y').to_euler(); s.collection.objects.link(l)
    s.world = bpy.data.worlds.new('w'); s.world.use_nodes = True; s.world.node_tree.nodes['Background'].inputs[0].default_value = (0.05, 0.06, 0.08, 1)
    s.render.filepath = os.environ['TAG_PREVIEW']; bpy.ops.render.render(write_still=True)

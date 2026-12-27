# A look at the village kit without the game: every piece from its front corner on one sheet.
#   blender -b -t 6 --python tools/planet/kit_preview.py -- <out.png> [<piece> ..] [--set s|l1|l2] [--yaw <deg>] [--up <deg>]
import bpy, math, os, sys
from mathutils import Vector
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
KIT = os.environ.get('KIT_DIR') or os.path.join(ROOT, 'assets', 'kits', 'village')      # (KIT_DIR: another folder of models)
a = sys.argv[sys.argv.index('--') + 1:]
out = a.pop(0); want = 's'; yaw, up = 32.0, 22.0
def opt(n, d):
    if n in a: i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return v
    return d
want = opt('--set', 's'); yaw = float(opt('--yaw', yaw)); up = float(opt('--up', up)); size = int(opt('--size', 640))
names = a or sorted(f[:-5] for f in os.listdir(KIT) if f.endswith('.mesh') and not f.endswith('_far.mesh'))
TINT = {}
for l in open(os.path.join(KIT, 'kit.txt')) if os.path.exists(os.path.join(KIT, 'kit.txt')) else []:
    w = l.split()
    if len(w) > 5 and w[0] == 'material': TINT[w[1]] = tuple(float(x) for x in w[3:6])
    if len(w) > 6 and w[0] == 'colour' and w[1] == '0': TINT[w[2]] = tuple(float(x) for x in w[4:7])
FALL = dict(mud=(.62, .42, .27), mud_top=(.55, .38, .25), mud_in=(.72, .55, .4), stone=(.5, .48, .44), roof=(.5, .2, .12), planks=(.42, .33, .25), planks_b=(.4, .12, .08), logs=(.36, .22, .13), render=(.85, .84, .8), paint=(.1, .25, .42), cloth=(.7, .25, .12), rug=(.5, .12, .1), beam=(.25, .17, .11), wood=(.35, .24, .15), door=(.2, .32, .36), straw=(.7, .55, .25), leafy=(.16, .32, .08), leafy2=(.25, .42, .12), soil=(.18, .11, .07), water=(.05, .12, .14), dark=(.03, .03, .03), frame=(.85, .84, .8))
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; mats = {}
def mat(n):
    if n in mats: return mats[n]
    m = bpy.data.materials.new(n); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
    c = FALL.get(n) or TINT.get(n) or ((.06, .09, .11) if 'win' in n else (.5, .5, .5)); b.inputs['Base Color'].default_value = (min(c[0], 1), min(c[1], 1), min(c[2], 1), 1); b.inputs['Roughness'].default_value = .25 if 'win' in n or n == 'water' else .85
    mats[n] = m; return m
cols = math.ceil(math.sqrt(len(names) * 1.4)); step = 26.0
for i, nm in enumerate(names):
    g = None; tri = {}
    for l in open(os.path.join(KIT, nm + '.mesh')):
        if l.startswith('mesh'): g = l.split()[1]; tri[g] = []
        else: v = l.split(); tri[g].append((float(v[0]), -float(v[2]), float(v[1])))
    ox, oy = (i % cols) * step, (i // cols) * step * 1.5
    for g, vs in tri.items():
        s, m = g.split('.')
        if not (s == want or (want == 's' and s not in ('l1', 'l2'))): continue
        me = bpy.data.meshes.new(g); me.from_pydata([(x + ox, y - oy, z) for x, y, z in vs], [], [(k, k + 1, k + 2) for k in range(0, len(vs), 3)]); me.materials.append(mat(m))
        sc.collection.objects.link(bpy.data.objects.new(g, me))
me = bpy.data.meshes.new('ground'); e = 400; me.from_pydata([(-e, -e, 0), (e, -e, 0), (e, e, 0), (-e, e, 0)], [], [(0, 1, 2, 3)]); gm = bpy.data.materials.new('gr'); gm.use_nodes = True; gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.42, .36, .27, 1); me.materials.append(gm)
sc.collection.objects.link(bpy.data.objects.new('ground', me))
sun = bpy.data.lights.new('sun', 'SUN'); sun.energy = 4; sun.angle = .02; so = bpy.data.objects.new('sun', sun); so.rotation_euler = (math.radians(48), 0, math.radians(-38)); sc.collection.objects.link(so)
w = bpy.data.worlds.new('w'); w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.55, .68, .85, 1); w.node_tree.nodes['Background'].inputs[1].default_value = .8; sc.world = w
rows = math.ceil(len(names) / cols); c = Vector(((min(len(names), cols) - 1) * step / 2, -(rows - 1) * step * .75 + 5.5, 2.0))
cam = bpy.data.cameras.new('c'); cam.type = 'ORTHO'; cam.ortho_scale = max(min(len(names), cols) * step * .98, 18); co = bpy.data.objects.new('c', cam); y, u = math.radians(yaw), math.radians(up)
d = Vector((math.sin(y) * math.cos(u), -math.cos(y) * math.cos(u), math.sin(u))); co.location = c + d * 200; co.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler(); cam.clip_end = 1000; sc.collection.objects.link(co); sc.camera = co
sc.render.engine = 'CYCLES'; sc.cycles.samples = 12; sc.cycles.use_denoising = True; sc.cycles.max_bounces = 3; sc.render.resolution_x = size * 2; sc.render.resolution_y = int(size * 2 * min(1.0, max(.6, rows * 1.0 / cols * 1.1))); sc.render.filepath = os.path.abspath(out)
sc.view_settings.view_transform = 'Standard'
bpy.ops.render.render(write_still=True)

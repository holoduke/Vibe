# blender -b -t 4 --python tools/mesh/preview_mesh.py -- model.mesh out.png [size] ["x,y,z,tx,ty,tz,lens;..."]
# A quick look at a .mesh outside the game: every view beside the others, colours by the material's name. Game axes in the file.
import bpy, sys, math, zlib, colorsys
from mathutils import Vector
a = sys.argv[sys.argv.index('--') + 1:]
size = int(a[2]) if len(a) > 2 else 640
import os; a[1] = os.path.abspath(a[1])
views = [[float(q) for q in v.split(',')] for v in (a[3] if len(a) > 3 else '6,-7,3,0,0,.4,35').split(';')]
COL = dict(gel=(.86,.87,.86), paint=(.03,.10,.24), accent=(.75,.10,.04), bottom=(.05,.06,.08), trim=(.03,.03,.035), steel=(.6,.62,.65), teak=(.42,.24,.12), vinyl=(.80,.76,.68), accentvinyl=(.45,.10,.06),
           glass=(.1,.2,.25), rubber=(.03,.03,.03), cowl=(.05,.055,.06), leg=(.30,.31,.33), grip=(.45,.47,.48), fender=(.8,.8,.78), rope=(.7,.65,.5), navred=(1,0,0), navgreen=(0,1,.2), yellow=(.9,.5,.03), red=(.6,.08,.04), iron=(.10,.11,.12), ivory=(.8,.78,.7), blue=(.05,.15,.27), green=(.03,.3,.25), hull=(.05,.17,.29), black=(.03,.03,.035), grey=(.27,.29,.31), orange=(.8,.25,.04), rust=(.22,.10,.05), pave=(.45,.45,.44), concrete=(.42,.4,.37), cargo=(.45,.16,.1), deck=(.42,.28,.16), timber=(.5,.38,.24), window=(.06,.12,.16), net=(.04,.2,.14), netor=(.6,.22,.04), plastic=(.03,.03,.03), rescue=(.9,.16,.03), deckplate=(.33,.36,.35), weed=(.06,.08,.04), rock=(.5,.48,.45), slate=(.4,.4,.42), primer=(.35,.35,.36), cloth=(.7,.68,.6), card=(.42,.29,.17), screen=(.03,.13,.24), pblue=(.04,.16,.42),
           gloss=(.018,.019,.021), satin=(.5,.52,.54), caulk=(.02,.02,.02), liner=(.42,.43,.43), dashpad=(.03,.031,.034), stitch=(.75,.7,.6), stitchdark=(.12,.11,.10), tinted=(.01,.014,.018), towel=(.15,.35,.45), dial=(.01,.01,.012), mark=(.9,.9,.88), needle=(.95,.2,.04), grille=(.1,.1,.11),
           scrshoal=(.10,.34,.46), scrland=(.46,.38,.17), scrline=(.9,.1,.6), scrtext=(.85,.95,1), scrbar=(.015,.022,.032), led=(.5,.85,1), ledred=(.9,.08,.03))
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
groups = {}; name = None
for line in open(a[0]):
    t = line.split()
    if not t: continue
    try: v = [float(x) for x in t]
    except ValueError: name = [w for w in t if not w.isdigit()][-1]; groups.setdefault(name, []); continue
    if len(v) >= 6 and name: groups[name].append(v)
for g, v in groups.items():
    if not v: continue
    me = bpy.data.meshes.new(g); me.from_pydata([(p[0], -p[2], p[1]) for p in v], [], [(i, i+1, i+2) for i in range(0, len(v) - 2, 3)])
    me.normals_split_custom_set([(p[3], -p[5], p[4]) for p in v[:len(me.loops)]])
    m = bpy.data.materials.new(g); m.use_nodes = True; b = m.node_tree.nodes.get('Principled BSDF'); k = g.split('.')[-1]
    c = COL.get(k) or colorsys.hsv_to_rgb((zlib.crc32(k.encode()) % 360)/360, .35, .55)
    b.inputs['Base Color'].default_value = (*c, 1); b.inputs['Roughness'].default_value = .3; b.inputs['Metallic'].default_value = 1.0 if k in ('steel',) else 0.0
    if k == 'glass': b.inputs['Alpha'].default_value = .3
    m.use_backface_culling = True; me.materials.append(m); bpy.context.collection.objects.link(bpy.data.objects.new(g, me))
w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.55,.65,.8,1); w.node_tree.nodes['Background'].inputs[1].default_value = .8
s = bpy.data.lights.new('s', 'SUN'); s.energy = 3.5; s.angle = .02; o = bpy.data.objects.new('s', s); o.rotation_euler = (.8, .25, .6); bpy.context.collection.objects.link(o)
sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
sc.render.resolution_x = int(size*1.5); sc.render.resolution_y = size
for i, v in enumerate(views):
    cd = bpy.data.cameras.new('c'); cd.lens = v[6] if len(v) > 6 else 35; co = bpy.data.objects.new('c', cd); co.location = v[:3]
    co.rotation_euler = (Vector(v[3:6]) - Vector(v[:3])).to_track_quat('-Z', 'Y').to_euler(); bpy.context.collection.objects.link(co)
    sc.camera = co; sc.render.filepath = a[1].replace('.png', '_%d.png' % i); bpy.ops.render.render(write_still=True)

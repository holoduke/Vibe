# A look at the shop's interior alone (shop_kit.py), without the game: both layers built, rough materials from place.pkg, the
# room's own lamps, one picture a view.
#   blender -b --python tools/gasstation/preview_shop.py -- <out folder> [view ...]
import bpy, math, os, sys
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); ARG = sys.argv[sys.argv.index('--') + 1:]
_src = open(os.path.join(HERE, 'make_gasstation.py')).read()
exec(compile(_src.split('# ------------------------------------------------------------------ the ground')[0], 'make_gasstation.py', 'exec'), globals())
_det = open(os.path.join(HERE, 'make_station_detail.py')).read(); _i = _det.index('def pbox('); exec(compile(_det[_i:_det.index('# ------------------------------------------------------------------ the diner')], 'make_station_detail.py', 'exec'), globals())
SOUNDS = []; SHELVES = []; HERE_KIT = HERE
def shelf(*a): SHELVES.append(a)
for LAYER in ('main', 'fine'):
    if LAYER == "fine": planar_uv = _plain_uv
    for k in ('forecourt_kit.py', 'shop_kit.py'): exec(compile(open(os.path.join(HERE, k)).read(), k, 'exec'), globals())
    shop_kit(); L_ = list(SHOPLAMPS) if LAYER == 'main' else L_
if len(ARG) > 1 and ARG[1] == 'count':
    n = {}
    print('TRIS', sum(len(v) // 3 for v in G.values())); print(sorted(((len(v) // 3, g) for g, v in G.items()), reverse=True)[:14]); sys.exit()
for (x0, x1, y0, y1, z0, z1, g) in ((BX0, BX1, BY0, PARTY, 0.0, FL, 'k_floor'), (BX0, BX1, BY0, PARTY, CEIL, CEIL + 0.1, 'g_ceiling'), (BX0, WX, BY0, PARTY, 0, CEIL, 'k_plaster'), (BX0, BX1, BY0, SY, 0, CEIL, 'k_plaster')): box(g, (x0, y0, z0), (x1, y1, z1))
R_ = random.Random(1)
for (k, a, b, o, d, h) in SHELVES:                       # (stand-ins for the goods)
    A, B, O = Vector(a), Vector(b), Vector((o[0], o[1], 0)); l = (B - A).length; t = 0.0; c = R_.choice(PRODUCTS)
    while t < l - 0.08:
        w = R_.uniform(0.06, 0.12); p = A + (B - A) * ((t + w / 2) / l) - O * d * 0.5; hh = min(h * 0.92, R_.uniform(0.14, 0.27)); G.setdefault(c, []); s = Vector((abs((B - A).x) / l * w * 0.46 + abs(o[0]) * d * 0.45, abs((B - A).y) / l * w * 0.46 + abs(o[1]) * d * 0.45, 0)); cbox(S0, c, p - s, p + s + Vector((0, 0, hh)), 0.006); t += w; c = R_.choice(PRODUCTS) if R_.random() < 0.3 else c
MAT = {}
for l in open(os.path.join(PKG, 'place.pkg')):
    w = l.split()
    if w[:1] == ['material']: MAT[w[1]] = w
IMG = bpy.data.images.load(os.path.join(PKG, 'tex', 'forecourt.png')); BASE = {26: (.42, .27, .15), 57: (.03, .03, .032), 67: (.86, .84, .79), 69: (.22, .115, .06), 75: (.5, .55, .5), 48: (.85, .84, .8), 50: (.8, .8, .8), 36: (.5, .5, .5)}
def mat(g):
    m = bpy.data.materials.new(g); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']; w = MAT.get(g, ['', g, '-1', '.5', '.5', '.5']); s = int(w[2]); c = [float(v) for v in w[3:6]]; k = BASE.get(s, (1, 1, 1)); c = [min(1, a * q) for a, q in zip(c, k)]; b.inputs['Base Color'].default_value = (*c, 1)
    b.inputs['Roughness'].default_value = {-1: .35, -2: .25, -3: .03, -4: .05, 57: .12, 67: .2, 69: .35, 26: .45, 75: .12}.get(s, .3 if s <= -20 and s > -24 else .55); b.inputs['Metallic'].default_value = 1.0 if s in (-2, -4, -21, -22, -23) else 0.0
    if s == -3: b.inputs['Transmission Weight'].default_value = 1.0; b.inputs['Base Color'].default_value = (.95, .97, .97, 1) if g != 'k_smoke' else (.5, .4, .3, 1); b.inputs['IOR'].default_value = 1.02; m.surface_render_method = 'BLENDED'; b.inputs['Alpha'].default_value = 0.16 if g != 'k_smoke' else .45
    if 'glow' in w: i = w.index('glow'); b.inputs['Emission Color'].default_value = (*c, 1); b.inputs['Emission Strength'].default_value = max(float(v) for v in w[i + 1:i + 4]) or 0.9
    if s == 72:
        n = m.node_tree.nodes.new('ShaderNodeTexImage'); n.image = IMG; m.node_tree.links.new(n.outputs[0], b.inputs['Base Color'])
        if 'glow' in w: m.node_tree.links.new(n.outputs[0], b.inputs['Emission Color'])
    return m
bpy.ops.wm.read_factory_settings(use_empty=True) if False else [bpy.data.objects.remove(o) for o in list(bpy.data.objects)]
for g, v in G.items():
    if not v: continue
    me = bpy.data.meshes.new(g); me.from_pydata([tuple(p) for p, _, _ in v], [], [(i, i + 1, i + 2) for i in range(0, len(v), 3)]); uv = me.uv_layers.new(); uv.data.foreach_set('uv', [q for _, _, t in v for q in (t[0], 1.0 - t[1])]); me.materials.append(mat(g)); me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); me.normals_split_custom_set([tuple(n) for _, n, _ in v]); bpy.context.scene.collection.objects.link(bpy.data.objects.new(g, me))
for (x, y, z, s, d, i, o) in [l for l in L_ if l[4]]:
    l = bpy.data.lights.new('l', 'SPOT'); l.energy = 170 * s; l.color = (1, .87, .70); l.spot_size = math.radians(2 * o); l.spot_blend = 0.6; l.shadow_soft_size = 0.06; ob = bpy.data.objects.new('l', l); ob.location = (x, y, z); ob.rotation_euler = Vector(d).to_track_quat('-Z', 'Y').to_euler(); bpy.context.scene.collection.objects.link(ob)
S = bpy.context.scene; S.world = bpy.data.worlds.new('w'); S.world.use_nodes = True; S.world.node_tree.nodes['Background'].inputs[0].default_value = (.55, .66, .8, 1); S.world.node_tree.nodes['Background'].inputs[1].default_value = 0.35
S.render.engine = 'BLENDER_EEVEE'; S.eevee.taa_render_samples = 24; S.eevee.use_raytracing = True; S.render.resolution_x, S.render.resolution_y = 1280, 720; S.view_settings.view_transform = 'AgX'
cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); S.collection.objects.link(cam); S.camera = cam; cam.data.lens = 21; cam.data.clip_start = 0.02
VIEWS = {'door': ((-8.9, -12.0, 1.85), (-20, -10.6, 1.35)), 'counter': ((-14.0, -9.9, 1.85), (-20.0, -4.6, 1.35)), 'till': ((-14.3, -6.6, 1.8), (-17.8, -4.2, 1.3)), 'pastry': ((-22.0, -6.9, 1.75), (-21.4, -4.2, 1.35)), 'south': ((-19.8, -11.0, 1.9), (-19.8, -21.7, 1.45)), 'kitchen': ((-22.2, -18.6, 1.8), (-20.6, -21.7, 1.3)),
         'fridge': ((-22.9, -10.8, 1.8), (-25.4, -19.0, 1.3)), 'cafe': ((-12.8, -10.6, 1.85), (-9.6, -2.5, 1.0)), 'lounge': ((-9.4, -7.9, 1.75), (-11.6, -2.2, 0.95)), 'table': ((-9.2, -13.6, 1.75), (-12.4, -18.4, 0.8)), 'reads': ((-12.8, -18.2, 1.8), (-12.4, -21.7, 1.2)), 'aisle': ((-13.6, -11.2, 1.75), (-15.8, -19.5, 0.8)), 'machine': ((-21.0, -4.0, 1.75), (-21.5, -2.3, 1.25))}
for n in ARG[1:] or VIEWS:
    a, b = VIEWS[n]; cam.location = a; cam.rotation_euler = (Vector(b) - Vector(a)).to_track_quat('-Z', 'Y').to_euler(); S.render.filepath = os.path.abspath(os.path.join(ARG[0], 'pv_%s.png' % n)); bpy.ops.render.render(write_still=True)
print('PREVIEW DONE')

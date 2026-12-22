"""Bake the two coastal show cars to Vibe's grouped, metre-scale car meshes.
Run from the root with blender -b --factory-startup --python tools/coastal_vans/make_vans.py
or pass -- Bries.blend Storm.blend to use the standalone design files elsewhere.
The studio, other wheels and hidden detail never enter the exported meshes.
"""
from collections import Counter, defaultdict
from math import atan, degrees
from pathlib import Path
import json
import re
import sys

import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]


def label(ob):
    return re.sub(r'\.\d+$', '', ' '.join(ob.name.split())).replace(' / ', '/')


# Small trim, etching, interior stitching and hardware are too small to read at
# chase-camera distance. Keep the actual glass openings, lamp optics and graphics.
OMIT = ('Fastener', 'Bolt', 'Fender/', 'Ribbed insert', 'Headrest/', 'Head rest post',
        'Step/anti-slip', 'Contrast stitching', 'Lens etch', 'Needle', 'Clock', 'Grab handle',
        'Vent', 'Rear demister', 'Rotor/', 'Lamp/flute', 'Indicator/flute', 'Hinge/',
        'Sidewall/', 'Radial/shoulder', 'Radial/moulded', 'Beadlock/insert', 'Beadlock/bolt',
        'Guard/fixing', 'Tailgate/step tread', 'Headlamp/fixing', 'Parking sensor',
        'Half shafts', 'DLO/', 'Seat belt buckle', 'Wiper/hinge', 'Wiper/cap', 'Air foil/catch',
        'Inlet/spacer', 'Sill/metal', 'Armrest', 'Vertical cooler vane', 'Seat pad',
        'Highlands/skyline', 'Optic/shroud', 'Shoulder belt', 'Projector eyeliner',
        'Compass/inner', 'Moon cap/keyline', 'Horn ring', 'Wheel/inlay', 'Horn chrome',
        'Rear camera', 'Steering column', 'Rearview stem', 'Riser', 'Wiper/spar',
        'Lug/', 'Forge/insert', 'Forge/edge', 'Forge/recessed', 'Beadlock/inner',
        'Caliper', 'Hub/collar', 'Hub/burnished', 'Inner dish', 'Machined relief',
        'AT radial/staggered', 'Polished vent return', 'Raised centre', 'Brake drum',
        'Mirror/chrome seam', 'Wiper/spindle', 'Side scoop/glint', 'Tailgate/bright edge',
        'Air intake/fins', 'High stop rim', 'Sight line', 'Handle/bright edge')


def material(ob, name, wheel, storm):
    raw = ob.active_material.name
    if wheel:
        if 'Tyres' in raw and 'ivory' not in raw:
            return 'tyre'
        if 'ivory' in raw:
            return 'ivory'
        if name.startswith(('Forge/', 'Beadlock/copper', 'Hub/centre', 'Moon cap/core')):
            return 'bronze' if storm else 'rim'
        if 'chrome' in raw or 'alloy' in raw or 'titanium' in raw:
            return 'rim'
        if 'Petrol' in raw:
            return 'fjord'
        return 'carbon'
    if raw.startswith('Glass '):
        return 'glass'
    if raw.startswith('01 '):
        return 'paint'
    if raw.startswith(('03 ', '04 ')):
        return 'ivory'
    if raw.startswith(('02 ', '17 ', '19 ', '20 ')):
        if not storm:
            return 'fjord'
        return ('canyon' if raw.startswith('19 ') else 'umber' if raw.startswith('02 ') else 'carbon')
    if 'LED  |  ice' in raw or 'linen' in raw:
        return 'light'
    # Reuse the two low bumper lenses on Bries. On Storm the silver
    # LED inserts are the reverse lights and their surrounds stay dark.
    if name in ('LED/reverse', 'Rear reflector'):
        return 'light_rev'
    if name in ('High stop LED', 'Roof/LED'):
        return 'light_brake'
    if 'Stop ' in raw:
        return 'light_red'
    if 'ruby' in raw:
        return 'light_brake'
    if 'Indicator' in raw or 'honey' in raw:
        return 'light_amber'
    if raw.startswith('06 '):
        return 'saffron'
    if raw.startswith('07 '):
        return 'vermilion'
    if raw.startswith(('05 ', '12 ')):
        return 'ember'
    if 'champagne' in raw or 'bronze' in raw:
        return 'bronze'
    if 'chrome' in raw or 'alloy' in raw or 'Mirror ' in raw or 'titanium' in raw:
        return 'rim'
    if 'Upholstery' in raw:
        return 'umber' if 'brandy' in raw else ('bronze' if storm else 'ivory')
    if 'Basalt' in raw or 'Tungsten' in raw or 'satin' in raw:
        return 'titanium'
    return 'carbon'


def budget(ob, name, part, mat):
    if part == 'wheel':
        if name.startswith(('AT radial/', 'Radial •')):
            return 840
        if name.startswith('Turbine'):
            return 320
        if name == 'Radial/salt white sidewall':
            return 164
        if name.startswith(('Alloy barrel', 'Rolled rim', 'Tungsten rim', 'Beadlock/', 'Painted outer')):
            return 144
        if name.startswith('Forge/'):
            return 30
        return 84
    if part == 'steering':
        return 256 if name.startswith('Wheel/') else 44
    if mat == 'glass':
        return 175
    if ob.users_collection[0].name.startswith('01') and 'return' not in name:
        return 1580 if name.startswith(('Cab over', 'Shoulder', 'Flank')) else 1040
    if name.startswith(('Highlands/', '01 vanilla', '02 sun', '03 tangerine', '04 vermilion')):
        return 230 if max(ob.dimensions) > 1.5 else 110
    if name.startswith(('Salt white/', 'Panoramic roof')):
        return 530
    if name.startswith(('Bumper/full', 'Rear bumper/upper', 'Front bumper', 'Rear bumper')):
        return 165
    if name.startswith(('Pressed arch', 'Flare/cheek', 'Arch/', 'Flare/shadow')):
        return 115
    if name.startswith(('Glass ', 'Heated', 'Panoramic windscreen/', 'Cab glazing', 'Visor/')):
        return 166
    if name.startswith(('Halo/LED', 'Tail lamp/night', 'Mirror/cap')):
        return 118
    if name.startswith(('Metal bezel', 'Porthole/', 'Gasket')):
        return 68
    if name.startswith(('Side window', 'LED/lightguide')):
        return 104
    if mat == 'light':
        return 70
    if 'LED/' in name:
        return 34
    if ob.users_collection[0].name.startswith('09'):
        return 36 if max(ob.dimensions) > .3 else 14
    d = max(ob.dimensions)
    return 102 if d > 1.4 else 52 if d > .44 else 32 if d > .165 else 18


def export(path, storm):
    bpy.ops.wm.open_mainfile(filepath=str(path), load_ui=False)
    col = next(c for c in bpy.context.scene.collection.children
               if c.name.startswith('STORM 02' if storm else 'BRIES 01'))
    directory = ROOT / 'assets' / ('storm' if storm else 'bries')
    directory.mkdir(exist_ok=True)
    axle = next(o for o in col.all_objects if o.name == 'As  /  RV')
    rear = next(o for o in col.all_objects if o.name == 'As  /  RA')
    mid = (axle.location.y + rear.location.y) * .5
    wheelbase = rear.location.y - axle.location.y
    track, radius = axle.location.x, axle.location.z
    steer = Vector((-.48, -1.49, 1.467) if storm else (-.48, -1.53, 1.338))
    tilt = atan(.56)
    # The source noses face -Y. Reflect the axes and reverse the triangle
    # winding once so the driver's side and all the original normals agree.
    def xyz(v):
        return v.x, v.z, v.y
    def body(v):
        return xyz(Vector(v) - Vector((0, mid, 0)))
    items = []
    for ob in col.all_objects:
        if ob.type not in ('MESH', 'CURVE') or ob.parent and ob.parent != axle:
            continue
        name = label(ob)
        if name.startswith(OMIT) or max(ob.dimensions) < .029:
            continue
        if name.endswith(('/glint', '/ceramic trim', '/lock strip', '/flute')):
            continue
        if ob.parent == axle:
            part = 'wheel'
        elif name.startswith(('Wheel/', 'Spoke', 'Horn ')):
            part = 'steering'
        else:
            part = 'body'
        mat = material(ob, name, part == 'wheel', storm)
        if ob.type == 'CURVE':
            ob.data.bevel_resolution = 0
            ob.data.resolution_u = 1
        items.append((ob, name, part, mat, budget(ob, name, part, mat)))

    graph = bpy.context.evaluated_depsgraph_get()
    sizes = []
    for ob, name, part, mat, target in items:
        mesh = ob.evaluated_get(graph).to_mesh()
        mesh.calc_loop_triangles()
        sizes.append(len(mesh.loop_triangles))
        ob.evaluated_get(graph).to_mesh_clear()
    for (ob, name, part, mat, target), size in zip(items, sizes):
        if size > target:
            mod = ob.modifiers.new('Driving view', 'DECIMATE')
            mod.ratio = target / size
            mod.use_collapse_triangulate = True

    graph = bpy.context.evaluated_depsgraph_get()
    groups = {p: defaultdict(list) for p in ('body', 'wheel', 'steering')}
    counts = Counter()
    bounds = []
    for ob, name, part, mat, target in items:
        obj = ob.evaluated_get(graph)
        mesh = obj.to_mesh()
        mesh.calc_loop_triangles()
        transform = ob.matrix_world.copy()
        if part == 'wheel':
            # Keep the right hub's half-turn. Vibe expects the visible rim
            # on +X and rotates this mesh itself for the two left wheels.
            transform = Matrix.Translation(-axle.matrix_world.translation) @ transform
        else:
            transform = Matrix.Translation((0, -mid, 0)) @ transform
        normals = transform.to_3x3().inverted().transposed()
        corners = mesh.corner_normals
        group = groups[part][mat]
        for tri in mesh.loop_triangles:
            data = []
            for loop in reversed(tri.loops):
                p = Vector(xyz(transform @ mesh.vertices[mesh.loops[loop].vertex_index].co))
                n = Vector(xyz(normals @ corners[loop].vector)).normalized()
                if part == 'steering':
                    rot = Matrix.Rotation(tilt, 3, 'X')
                    p = rot @ (p - Vector(body(steer)))
                    n = rot @ n
                elif part == 'wheel' and storm and mat == 'tyre':
                    # Replace individual tread blocks with the tyre envelope.
                    p.y *= .493/.481
                    p.z *= .493/.481
                data.append((p, n))
            a, b, c = (v[0] for v in data)
            if (b-a).cross(c-a).length < .0000006:
                continue
            if part == 'body':
                bounds.extend([a, b, c])
            counts[name] += 1
            for p, n in data:
                group.append('%.4f %.4f %.4f %.3f %.3f %.3f 0 0\n' % (*p, *n))
        obj.to_mesh_clear()
    for part, materials in groups.items():
        total = sum(len(lines)//3 for lines in materials.values())
        print(directory.name, part, total, 'triangles', len(materials), 'groups')
        with (directory / (part+'.mesh')).open('w', newline='\n') as f:
            for mat, lines in sorted(materials.items()):
                f.write('mesh s_%s %d\n' % (mat, len(lines)//3))
                f.writelines(lines)
    print(counts.most_common(20))
    def point(v):
        return [round(x, 4) for x in v]
    def pair(x, y, z):
        return [point((-x, y, z)), point((x, y, z))]
    def box(name, w, low, high, start, end):
        return dict(name=name, center=point((0, (high+low)/2, (start+end)/2)),
                    half_extents=point((w, (high-low)/2, (end-start)/2)))
    if storm:
        hip = (-.48, 1.19, -.99)
        boxes = [box('nose', 1.07, .35, 1.41, -2.52, -1.78),
                 box('bumper', 1.10, .41, .765, -2.58, -2.52),
                 box('cabin', 1.062, .34, 2.10, -1.78, 1.86),
                 box('windscreen', .974, 1.41, 1.78, -2.10, -1.78),
                 box('tail', 1.035, .36, 1.57, 1.86, 2.34)]
    else:
        hip = (-.48, 1.057, -1.098)
        boxes = [box('nose', .99, .27, 1.25, -2.38, -1.92),
                 box('cabin', .999, .26, 2.1, -1.92, 1.97),
                 box('windscreen', .96, 1.25, 1.76, -2.12, -1.92),
                 box('tail', .976, .26, 1.83, 1.97, 2.22)]
    floor = hip[1] - .455
    info = dict(wheel_radius=round(radius, 4), wheel_width=.324 if storm else .255,
                wheelbase=round(wheelbase, 4), track=round(2*track, 4),
                wheels=dict(zip(['front_left','front_right','rear_left','rear_right'],
                                pair(track, radius, -.5*wheelbase)+pair(track, radius, .5*wheelbase))),
                hip_driver=hip, seat_driver=point((hip[0], hip[1]+.52, hip[2])),
                seat_back_deg=10, eye_up=.675, floor_y=round(floor,4),
                foot_rest=point((-.635,hip[2]-.56)), pedal_gas=point((-.336,floor+.1,hip[2]-.64)),
                steering_hub=point(body(steer)), steering_tilt_deg=round(degrees(tilt),4), doors=1,
                headlights=pair(.775,.985,-2.485) if storm else pair(.772,.71,-2.375),
                tail_lights=pair(.76,1.22,2.312) if storm else pair(.887,.835,2.214),
                exit_left=[-2.1,0,-.64],exit_right=[2.1,0,-.64],
                bounds_min=point(map(min, zip(*bounds))), bounds_max=point(map(max, zip(*bounds))),
                collision_boxes=boxes)
    (directory/'car.json').write_text(json.dumps(info,indent=2)+'\n',encoding='utf-8')


files = (sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else
         ['out/Bries/Bries.blend','out/Bries-Storm/Storm.blend'])
for i, source in enumerate(files):
    export(Path(source).resolve(), i == 1)

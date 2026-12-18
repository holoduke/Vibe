"""Blender -b -P tools/police/response_fleet.py. Equipment for the SUV and van chassis."""
from pathlib import Path

source = Path(__file__).resolve().parents[1] / "pickup" / "make_pickup.py"
exec(source.read_text(encoding="utf8").split("# ================================================================== build, check, write")[0])
OUT = os.path.join(ROOT, "assets", "fleet")
os.makedirs(OUT, exist_ok=True)


def label(text, origin, axis, size, material="s_light_lens"):
    face = bpy.data.curves.new("stencil", "FONT")
    face.body = text
    face.align_x = "CENTER"
    face.size = size
    face.offset = size * .009
    obj = bpy.data.objects.new("stencil", face)
    bpy.context.scene.collection.objects.link(obj)
    graph = bpy.context.evaluated_depsgraph_get()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(graph))
    mesh.calc_loop_triangles()
    normal = Vector(axis).cross(Vector((0, 0, 1)))
    for t in mesh.loop_triangles:
        pts = [mesh.vertices[v].co for v in t.vertices]
        tri(material, [Vector(origin)+Vector(axis)*p.x+Vector((0, 0, p.y)) for p in pts], [normal]*3)
    bpy.data.objects.remove(obj, do_unlink=True)


def fittings(heavy):
    nose, roof = (2.59, 2.30) if heavy else (2.32, 1.73)
    high = 1.08 if heavy else .92
    # Brush guard, headlamp protection, recovery loops and skid plate
    cbox(CARBON, (-.91, nose-.15, .41), (.91, nose+.115, .58), .046)
    cbox(DARK, (-.56, nose-.22, .30), (.56, nose+.09, .43), .034)
    for z in (.62, high):
        cyl(CARBON, (-.90, nose+.035, z), (.90, nose+.035, z), .035)
    for s in (-1, 1):
        for x in (.46, .88):
            cyl(CARBON, (s*x, nose+.035, .54), (s*x, nose+.035, high), .035)
        for z in (.725, .795, .865):
            cyl(CARBON, (s*.475, nose+.036, z), (s*.88, nose+.036, z), .009, 8)
        for x in (.23, .32):
            cyl(METAL, (s*x, nose+.10, .485), (s*x, nose+.17, .485), .017)
        cyl(METAL, (s*.23, nose+.17, .485), (s*.32, nose+.17, .485), .017)
        # Roof radio and whip
        x, y = s*.60, -1.60
        cbox(CARBON, (x-.07, y-.08, roof-.16), (x+.07, y+.08, roof+.045))
        cyl(RUBBER, (x,y,roof+.04), (x,y,roof+.16), .029, 12, True, .017)
        cyl(CARBON, (x,y,roof+.15), (x+s*.035,y-.19,roof+.82), .009, 8, True, .005)
    for i in range(-4, 5):
        box(CARBON, (i*.092-.022,nose-.006,.57), (i*.092+.022,nose+.032,high))


def save(name):
    parts = take()
    assert parts and all(len(v)%3 == 0 for v in parts.values())
    write_mesh(name, parts)
    print(name, sum(len(v)//3 for v in parts.values()), "triangles", bounds(parts))


fittings(False)
for s in (-1, 1):
    # Rear quarter placards clear the opening front doors
    cbox(CARBON, (s*.82,-1.85,.85), (s*.975,-.39,1.135), .028)
    box("s_yellow", (s*.974,-1.8,.87), (s*.979,-.43,.896))
    label("MILITARY POLICE", (s*.982,-1.12,.933), (0,s,0), .144)
    cbox(CARBON, (s*.87,-.98,.275), (s*1.04,.98,.372))
    cyl(METAL, (s*1.03,-.87,.345), (s*1.03,.86,.345), .024)
    for y in (-1.35,-.65):
        cbox(CARBON, (-.76,y-.038,1.71), (.76,y+.038,1.82))
    cbox(DARK, (s*.04,-1.45,1.82), (s*.65,-.57,1.99), .04)
    for y in (-1.30,-.72):
        cbox(RUBBER, (s*.03,y,1.825), (s*.66,y+.047,2.0))
label("MP", (0,2.442,.449), (-1,0,0), .133)
save("military_police")

fittings(True)
# A bolted double skin with recessed vision ports on the troop compartment.
for s in (-1, 1):
    cbox(CARBON, (s*.84,-2.53,.81), (s*1.01,-.51,2.18), .067)
    for i in range(3):
        y = -.887-i*.636
        cbox(PAINT, (s*.994,y-.309,.85), (s*1.068,y+.309,2.115), .034)
        cbox(CARBON, (s*1.06,y-.225,1.55), (s*1.081,y+.225,1.825))
        cbox("s_navy", (s*1.076,y-.188,1.61), (s*1.084,y+.188,1.76))
        for z in (1.584,1.782):
            cbox(DARK, (s*1.079,y-.24,z), (s*1.118,y+.24,z+.038))
        for dy in (-.248,.248):
            for z in (.918,1.45,2.04):
                cyl(CARBON, (s*1.066,y+dy,z), (s*1.083,y+dy,z), .017, 6)
        if i==1:
            label("A  07", (s*1.074,y,1.154), (0,s,0), .159)
        else:
            for z in (1.13,1.21,1.29):
                cbox(DARK, (s*1.064,y-.177,z), (s*1.096,y+.177,z+.034))
    # Raised wheel arch guards, side steps and corner protection
    for cy in (-1.65,1.65):
        for a,b,h,k in ((-.55,-.33,.58,.86),(-.33,.33,.86,.86),(.33,.55,.86,.58)):
            obox(CARBON,(s*.98,cy+a,h),(s*.98,cy+b,k),.21,.082,c=.012)
    cbox(CARBON, (s*.91,-1.12,.29), (s*1.125,1.12,.39))
    for i in range(12):
        box(DARK,(s*1.01,-1.04+i*.181,.39),(s*1.116,-1.002+i*.181,.405))
    cbox(DARK,(s*.70,-2.61,.62),(s*.90,-2.69,1.95),.038)
    for z in (.73,1.26,1.79):
        cbox(CARBON,(s*.66,-2.68,z),(s*.91,-2.735,z+.065))
    for y in (-2.03,-1.34,-.51):
        cbox(CARBON,(s*.64,y,2.125),(s*.745,y+.08,2.386))
    cyl(CARBON,(s*.699,-2.12,2.371),(s*.699,-.39,2.371), .035)
    for i in range(5):
        y = -.28 - .079*i
        obox(CARBON,(s*.31,2.12+y,1.03),(s*.67,2.12+y,1.03),.041,.051)
# Protected observation hatch, sight blocks and roof-mounted searchlight
cyl(CARBON, (0,-1.08,2.23), (0,-1.08,2.37), .59, 40)
cyl(PAINT, (0,-1.08,2.37), (0,-1.08,2.56), .54, 32, True, .41)
cyl(DARK, (0,-1.08,2.56), (0,-1.08,2.603), .43, 40)
for i in range(8):
    a = TAU*i/8
    p = Vector((math.cos(a),math.sin(a),0))
    q = Vector((-p.y,p.x,0))
    c = Vector((0,-1.08,2.47))+p*.488
    obox(CARBON,c-q*.117,c+q*.117,.083,.086)
    obox("s_navy",c+p*.045-q*.095,c+p*.045+q*.095,.014,.056)
cbox(CARBON,(-.13,-1.19,2.59),(.13,-.94,2.688))
cyl(DARK, (0,-1.19,2.77), (0,-.912,2.77), .132, 20)
cyl("s_light_lens", (0,-.909,2.77), (0,-.893,2.77), .111, 20)
save("armoured")

"""Build the Bruna Lookout package with Blender in background mode.

Local game axes are east, up and south. Origin and level are the terrace in
Bruna.cs. The asphalt and the flared entrance are part of the ground field.
"""
import math
import random
from collections import defaultdict
from pathlib import Path

import bpy
import bmesh
from mathutils import Vector

OUT = Path(__file__).resolve().parents[2] / "levels" / "city" / "places" / "bruna_lookout"
OUT.mkdir(parents=True, exist_ok=True)
rng = random.Random(1837)
geometry = defaultdict(list)
collision = []
paint = ["vibe-paint 1", "wear_seed 1652"]


def emit(mat, points, normal=None):
    a, b, c = map(Vector, points)
    n = (b-a).cross(c-a)
    if n.length_squared < 1e-14:
        return
    n.normalize()
    if normal is not None and n.dot(normal) < 0:
        n.negate()
        b, c = c, b
    up = max(range(3), key=lambda k: abs(n[k]))
    for p in (a, b, c):
        u, v = (p.x if up != 0 else p.z), (p.z if up == 1 else p.y)
        geometry[mat].append("%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f" %
                             (*p, *n, u, v))


def quad(mat, a, b, c, d, normal):
    emit(mat, (a, b, c), normal)
    emit(mat, (a, c, d), normal)


def collider(x0, y0, z0, x1, y1, z1):
    collision.append("box %.3f %.3f %.3f %.3f %.3f %.3f" % (x0, y0, z0, x1, y1, z1))


def box(mat, x0, y0, z0, x1, y1, z1, bevel=0, solid=False):
    if solid:
        collider(x0, y0, z0, x1, y1, z1)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    for vertex in bm.verts:
        vertex.co = Vector(((x0+x1)/2+vertex.co.x*(x1-x0),
                            (y0+y1)/2+vertex.co.y*(y1-y0),
                            (z0+z1)/2+vertex.co.z*(z1-z0)))
    if bevel:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=1, affect="EDGES")
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    for f in bm.faces:
        emit(mat, [v.co for v in f.verts])
    bm.free()


def tube(mat, a, b, r, sides=10, end=None):
    a, b = Vector(a), Vector(b)
    axis = (b-a).normalized()
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    for j in range(sides):
        t = 2*math.pi*j/sides
        t1 = 2*math.pi*(j+1)/sides
        m, n = u*math.cos(t)+v*math.sin(t), u*math.cos(t1)+v*math.sin(t1)
        p, q = a+r*m, a+r*n
        k, l = b+(end or r)*m, b+(end or r)*n
        quad(mat, p, q, l, k, m+n)
        emit(mat, (a, q, p), -axis)
        emit(mat, (b, k, l), axis)


def label(text, centre, width, height, normal, mat="ivory"):
    # Outlined font triangles stay on the face even on distant signs.
    font = bpy.data.curves.new("lettering", type="FONT")
    font.body = text
    font.align_x = "CENTER"
    font.align_y = "CENTER"
    font.resolution_u = 4
    obj = bpy.data.objects.new("sign", font)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.update()
    mesh = obj.to_mesh()
    mesh.calc_loop_triangles()
    normal = Vector(normal).normalized()
    right = Vector((0, 1, 0)).cross(normal).normalized()
    vertical = normal.cross(right)
    verts = [v.co.copy() for v in mesh.vertices]
    lo = Vector((min(v.x for v in verts), min(v.y for v in verts)))
    hi = Vector((max(v.x for v in verts), max(v.y for v in verts)))
    mid = (lo+hi)*.5
    def pos(p):
        return Vector(centre) + right*((p.x-mid.x)*width/(hi.x-lo.x)) + vertical*((p.y-mid.y)*height/(hi.y-lo.y))
    for tri in mesh.loop_triangles:
        emit(mat, [pos(verts[i]) for i in tri.vertices], normal)
    obj.to_mesh_clear()
    bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.curves.remove(font)


def write(name):
    with (OUT / (name+".mesh")).open("w", newline="\n") as out:
        for material, rows in geometry.items():
            out.write("mesh main.%s %d\n" % (material, len(rows)//3))
            out.write("\n".join(rows)+"\n")
    print(name, sum(len(v)//3 for v in geometry.values()), "triangles")
    geometry.clear()


# Dressed volcanic stone, iron uprights and a timber handrail. The low
# wall becomes a solid parapet along the two turning heads.
def wall(x, z, length, along_z, height, rail):
    def pt(s, y, d=0):
        return (x+d, y, z+s) if along_z else (x+s, y, z+d)
    def block(mat, a, b, y0, y1, depth, bevel=0):
        box(mat, *pt(a, y0, -depth), *pt(b, y1, depth), bevel)
    collider(*pt(0, -.25, -.215), *pt(length, 1.13 if rail else height+.06, .215))
    block("mortar", 0, length, -.25, height, .185)
    for k in range(round(height/.21)):
        a = 0
        while a < length-.04:
            b = min(a+rng.uniform(.39, .87), length)
            block(rng.choice(["lava", "slate", "umber", "slate"]), a+.008, b-.008,
                  -.14 if not k else k*.21+.008, k*.21+.203, rng.uniform(.199, .229))
            a = b
    count = math.ceil(length/1.53)
    for j in range(count):
        block("cap", j*length/count, (j+1)*length/count-.009, height, height+.075, .254, .013)
    if rail:
        count = math.ceil(length/2)
        for j in range(count+1):
            s = .08+(length-.16)*j/count
            block("iron", s-.082, s+.082, height+.075, height+.1, .081)
            block("iron", s-.031, s+.031, height+.10, 1.09, .038)
        for y in (.70, .88, 1.04):
            tube("iron", pt(0, y), pt(length, y), .018, 6)
        block("oak", 0, length, 1.06, 1.146, .065, .014)


wall(13.45, -20.6, 41.2, True, .42, True)
for side in (-1, 1):
    wall(-9.45, 20.86*side, 22.9, False, .63, False)
    wall(-9.45, 6 if side > 0 else -20.6, 14.6, True, .42, False)

# East promenade, lowered in the middle for the accessible crossings.
for side in (-1, 1):
    a, b = sorted((2.1*side, 20.55*side))
    box("cap", 9.16, -.09, a, 13.2, .098, b, .02, True)
    for i in range(12):
        start = a+i*(b-a)/12
        box("kerb", 9.07, -.06, start, 9.30, .143, start+(b-a)/12-.012, .015)
    for i in range(19):
        z = a+.5+i*.97
        box("paver", 9.32, .097, z-.48, 13.19, .104, z+.48)

# Two rows facing out of the aisle. Preserve a clear centre line of sight.
for side in (-1, 1):
    for bank in (-1, 1):
        count = 5 if side > 0 else 3
        start = 2.1 if side > 0 else 7.7
        for j in range(count+1):
            z = bank*(start+2.8*j)
            paint.append("line %.2f 0 %.2f %.2f 0 %.2f 0.115 white wear 0.24" %
                         (side*3.46, z, side*8.98, z))
            if j == count:
                continue
            z += bank*1.4
            x = side*7.99
            box("kerb", x-.105, -.01, z-.85, x+.105, .118, z+.85, .027, True)
            for d in (-.57, .57):
                box("amber", x-.109, .022, z+d-.12, x+.109, .094, z+d+.12)
            if side > 0 and not j:
                paint.append("fill blue wear 0.20 n 4 4.65 0 %.2f 6.77 0 %.2f 6.77 0 %.2f 4.65 0 %.2f" %
                             (z-1.06, z-1.06, z+1.06, z+1.06))
                paint.append("symbol 5.71 0 %.2f 1.5708 1.8 wheelchair white order 1" % z)
            else:
                collision.append("bay %.3f 0 %.3f %.5f 0" % (side*6.21, z, side*math.pi*.5))
paint += ["hatch .12 .64 45 yellow n 4 3.46 0 -2.02 9 0 -2.02 9 0 2.02 3.46 0 2.02",
          "arrow -9 0 2.15 1.5708 ahead 2.5 white",
          "arrow -9 0 -2.15 -1.5708 ahead 2.5 white",
          "line -12 0 0 -4.1 0 0 .11 white dash 1.1 .7",
          "line -11.8 0 -.19 -11.8 0 -4.36 .29 white"]

# The road sign is read from both directions on the pass.
for z in (-8.8, 8.8):
    x = -14.7
    base = .2 if z < 0 else -.10
    for d in (-1.25, 1.25):
        tube("zinc", (x+d, base-.65, z), (x+d, base+2.49, z), .055)
        collider(x+d-.06, base-.65, z-.06, x+d+.06, base+2.5, z+.06)
    box("ivory", x-1.79, base+1.23, z-.065, x+1.79, base+2.64, z+.065, .035)
    collider(x-1.79, base+1.23, z-.065, x+1.79, base+2.64, z+.065)
    for s in (-1, 1):
        a,b = sorted((z+.064*s, z+.081*s))
        box("pine", x-1.75, base+1.27, a, x+1.75, base+2.60, b)
        a,b = sorted((z+.080*s, z+.097*s))
        px=x-1.10*s
        box("blue", px-.53, base+1.39, a, px+.53, base+2.48, b)
        face=(0, 0, s)
        label("P", (px, base+1.93, z+.105*s), .58, .81, face)
        label("BRUNA", (x+.56*s, base+2.15, z+.09*s), 1.91, .42, face)
        label("830 m", (x+.56*s, base+1.60, z+.09*s), 1.24, .25, face, "gold")

# Two low cut-off luminaires at the turning heads.
for z in (-20.14, 20.14):
    sign = 1 if z>0 else -1
    tube("iron", (0, -.1, z), (0, .45, z), .128, end=.095)
    tube("iron", (0, .44, z), (0, 4.9, z), .082, end=.06)
    tube("iron", (0, 4.64, z), (0, 4.92, z-sign*.76), .052)
    sz = z-sign*.87
    box("iron", -.178, 4.84, sz-.39, .178, 4.96, sz+.39, .036)
    box("lamp", -.132, 4.815, sz-.32, .132, 4.84, sz+.32)
    collider(-.12, -.16, z-.12, .12, 4.96, z+.12)
    collision.append("light 0 4.72 %.2f" % sz)
# Leave irregular pockets of the original scoria around the engineered
# apron. Sample the same compressed survey as the wheels for each outcrop.
def shoulders():
    import zlib
    pixels = zlib.decompress((OUT.parents[1] / "world" / "bruna.vgeo").read_bytes(), -15)
    def ground(x, z):
        i, u = divmod((4620+x)/3, 1)
        j, v = divmod((3087+z)/3, 1)
        def h(dx, dz):
            k = 4*((int(j)+dz)*2305+int(i)+dx)
            return (pixels[k]*256+pixels[k+1])/32-851.03125
        return ((1-u)*h(0, 0)+u*h(1, 0))*(1-v)+((1-u)*h(0, 1)+u*h(1, 1))*v

    def fragment(x, z, span):
        y = ground(x, z)
        dx, dz = span*rng.uniform(.65, 1.15), span*rng.uniform(.52, 1)
        height = span*rng.uniform(.51, .97)
        slope = rng.uniform(-.24, .24)
        material = rng.choice(("lava", "slate", "lava", "umber", "basalt"))
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=2 if span>.59 else 1, radius=1)
        for vert in bm.verts:
            p = vert.co*rng.uniform(.88, 1.13)
            vert.co = (x+dx*(p.x+.12*p.y), y+height*(min(.81, p.y)+slope*p.z-.12), z+dz*p.z)
        for f in bm.faces:
            emit(material, [v.co for v in f.verts])
        bm.free()
        if span>.49:
            collider(x-dx*.63, y-.32, z-dz*.63, x+dx*.63, y+height*.55, z+dz*.63)

    for s in (-1, 1):
        for x, z, scale in ((-13.25, 13.45, .91), (-12.85, 18.5, 1.23),
                             (-8.4, 23.9, 1.42), (-4.2, 24.7, .74), (5.9, 24, 1.21),
                             (10.4, 23.1, .77), (14.84, 19.35, .79), (15.5, 15.4, .57)):
            fragment(x, s*z, scale)
            for k in range(13):
                angle = rng.uniform(0, math.tau)
                r = rng.uniform(.72, 2.3)*scale
                fragment(x+math.cos(angle)*r, s*z+math.sin(angle)*r,
                         scale*rng.uniform(.12, .53)*min(1, scale/r))


shoulders()
write("lookout")

# Timber seats face east across the valley. Keep the centre accessible.
for z in (-11.55, -5.8, 5.8, 11.55):
    for dz in (-.77, .77):
        box("slate", 10.02, .087, z+dz-.128, 10.6, .463, z+dz+.128, .024)
        box("iron", 10, .45, z+dz-.066, 10.67, .49, z+dz+.066)
        box("iron", 9.935, .42, z+dz-.05, 9.98, 1, z+dz+.05)
    for j in range(5):
        x=10.034+j*.126
        box("oak", x, .49, z-1.08, x+.112, .548, z+1.08, .008)
    for j in range(3):
        y=.63+.124*j
        box("oak", 9.97, y, z-1.08, 10.035, y+.108, z+1.08, .008)
    collider(9.945, .1, z-1.08, 10.63, .975, z+1.08)

# A pair of pedestal binocular viewers with a cast yoke and bronze trim.
for z in (-2.95, 2.95):
    x=12.46
    tube("iron", (x, .1, z), (x, .18, z), .265, 16, .238)
    tube("zinc", (x, .18, z), (x, .32, z), .16, 16, .095)
    tube("iron", (x, .32, z), (x, 1.38, z), .076, 12, .065)
    for y in (.37, 1.23):
        tube("gold", (x, y, z), (x, y+.04, z), .082)
    tube("iron", (x, 1.37, z-.18), (x, 1.37, z+.18), .047)
    for side in (-1,1):
        p=z+side*.157
        tube("iron", (x, 1.36, p), (x, 1.626, p), .036)
        tube("zinc", (x, 1.61, p-.044), (x, 1.61, p+.044), .068)
        p=z+side*.072
        tube("iron", (x-.163, 1.625, p), (x+.19, 1.565, p), .056, 14, .077)
        tube("gold", (x+.19, 1.565, p), (x+.216, 1.561, p), .078, 14)
        tube("lens", (x+.215, 1.561, p), (x+.219, 1.56, p), .058, 14)
        tube("zinc", (x-.235, 1.637, p*.5+z*.5), (x-.13, 1.62, p), .031, 12, .046)
        tube("iron", (x-.27, 1.644, p*.5+z*.5), (x-.23, 1.637, p*.5+z*.5), .036)
    collider(x-.137, .10, z-.177, x+.137, 1.706, z+.177)

# Enamel panorama with an elevation profile, set low enough to see over.
for z in (-.94,.94):
    box("iron", 12.30, -.15, z-.045, 12.43, .97, z+.045)
box("oak", 12.25, .48, -1.32, 12.43, 1.15, 1.32, .034, True)
box("pine", 12.226, .516, -1.28, 12.25, 1.114, 1.28)
label("MONTE BRUNA", (12.213, 1.004, -.59), 1.15, .111, (-1, 0, 0))
label("830 m", (12.20, 1.004, .835), .64, .11, (-1, 0, 0))
profile=[.60,.64,.65,.71,.69,.74,.759,.845,.803,.822,.74,.702,.716,.645,.655,.622,.682,.607]
for i in range(len(profile)-1):
    a=-1.18+2.36*i/(len(profile)-1)
    b=a+2.36/(len(profile)-1)
    quad("gold", (12.216, .574, a), (12.216, .574, b),
         (12.216, profile[i+1], b), (12.216, profile[i], a), (-1,0,0))
for i in range(5):
    z=(i-2)*.49
    box("ivory", 12.208, .58, z-.006, 12.212, .875, z+.006)
write("fittings")

# Simplified silhouette for distant switchbacks.
box("slate", -9.48, -.6, -20.88, 13.57, -.025, 20.88)
box("cap", 13.21, -.19, -20.59, 13.69, .52, 20.59)
box("oak", 13.37, 1.04, -20.59, 13.53, 1.15, 20.59)
for s in (-1, 1):
    box("slate", -9.62, -.16, 20.86*s-.22, 13.63, .67, 20.86*s+.22)
    box("pine", -16.49, 1.23, s*8.8-.065, -12.91, 2.64, s*8.8+.065)
    box("iron", -.085, -.05, 20.14*s-.085, .085, 4.94, 20.14*s+.085)
write("distant")
(OUT / "lookout.col").write_text("\n".join(collision)+"\n", encoding="ascii", newline="\n")
(OUT / "lookout.paint").write_text("\n".join(paint)+"\n", encoding="ascii", newline="\n")

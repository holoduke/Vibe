"""Blender 5.3 - the Rook side by side. Coordinates in millimetres from the trigger palm.
Run from the root with blender -b --python tools/weapons/make_rook.py.
GLB material prefixes are the pivots used by game/break_action.h.
"""
import bpy, bmesh, math, sys
from pathlib import Path
from math import sin, cos, pi, tau
from mathutils import Vector
bpy.ops.wm.read_factory_settings(use_empty=True)
palette = {
  'walnut':(.26,.085,.029,.42,0), 'ebony':(.027,.018,.014,.61,0),
  'blue':(.068,.086,.117,.29,.8), 'steel':(.24,.26,.29,.26,.77),
  'ink':(.012,.015,.022,.49,.5), 'gold':(.77,.43,.135,.26,.84),
  'brass':(.74,.37,.075,.29,.78), 'primer':(.58,.55,.44,.28,.8),
  'oxblood':(.51,.025,.014,.41,0), 'bead':(.98,.26,.024,.23,.22)
}
mats={}
def v(p):
    x,y,z=p
    return Vector((x,-z,y))*.001
def mesh(name,verts,faces,bevel=0,soft=True):
    data=bpy.data.meshes.new(name)
    data.from_pydata([v(p) for p in verts],[],faces)
    data.update()
    bm=bmesh.new()
    bm.from_mesh(data)
    if bevel:
        edges=[e for e in bm.edges if e.is_manifold and e.calc_face_angle(0)>.48]
        if edges:
            bmesh.ops.bevel(bm,geom=edges,offset=bevel*.001,segments=3,affect='EDGES',clamp_overlap=True)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    for f in bm.faces: f.smooth=soft
    for e in bm.edges: e.smooth=e.calc_face_angle(0)<.58
    bm.to_mesh(data)
    bm.free()
    obj=bpy.data.objects.new(name,data)
    bpy.context.collection.objects.link(obj)
    if name not in mats:
        _,colour=name.split('_')
        r,g,b,rough,metal=palette[colour]
        mat=bpy.data.materials.new(name)
        mat.diffuse_color=(r,g,b,1)
        mat.roughness=rough
        mat.metallic=metal
        mat.use_nodes=True
        bs=mat.node_tree.nodes.get('Principled BSDF')
        bs.inputs['Base Color'].default_value=(r,g,b,1)
        bs.inputs['Roughness'].default_value=rough
        bs.inputs['Metallic'].default_value=metal
        mats[name]=mat
    data.materials.append(mats[name])
    return obj

def loft(m,rows,axis=2,n=36,closed=False,bevel=0):
    # Rows are station, width and height radii, centreline offsets and superellipse exponent.
    vv=[]; ff=[]
    for z,rx,ry,cx,cy,p in rows:
        signed=lambda x: math.copysign(abs(x)**p,x)
        for k in range(n):
            t=tau*k/n
            x=cx+rx*signed(cos(t));y=cy+ry*signed(sin(t))
            vv.append([(z,x,y),(y,z,x),(x,y,z)][axis])
    for i in range(len(rows) if closed else len(rows)-1):
        a,b=i*n,((i+1)%len(rows))*n
        for j in range(n):
            k=(j+1)%n
            ff.append((a+j,a+k,b+k,b+j))
    if not closed:ff.extend([tuple(reversed(range(n))),tuple(range(len(vv)-n,len(vv)))])
    mesh(m,vv,ff,bevel)
def lathe(m,c,profile,axis=2,n=40,closed=False):
    a,b=c
    loft(m,[(z,r,r,a,b,1) for z,r in profile],axis,n,closed)
def rod(m,a,b,r,n=10):
    d=(Vector(b)-Vector(a)).normalized()
    x=d.orthogonal().normalized()*r;y=d.cross(x)
    vv=[Vector(p)+x*cos(tau*j/n)+y*sin(tau*j/n) for p in (a,b) for j in range(n)]
    ff=[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]+[tuple(range(n)),tuple(range(n,2*n))]
    mesh(m,vv,ff)
def line(m,ps,r,n=8):
    for a,b in zip(ps,ps[1:]):rod(m,a,b,r,n)
def block(m,c,s,b=0):
    x,y,z=c;w,h,l=[a*.5 for a in s]
    vv=[(x+i*w,y+j*h,z+k*l) for i in (-1,1) for j in (-1,1) for k in (-1,1)]
    mesh(m,vv,[(0,1,3,2),(4,6,7,5),(0,4,5,1),(2,3,7,6),(0,2,6,4),(1,5,7,3)],b)
def sheet(m,rows,p=.74,n=36):
    loft(m,[(z,x,h,0,y,p) for z,y,x,h in rows],n=n)
# Sculpted comb, raised cheek piece, pistol wrist and inlaid recoil pad.
sheet('F_walnut',[(-43,44,16,19),(-35,41,20,23),(-24,32,20,26),(-14,21,18,29),
    (-3,10,17,28),(8,1,17,27),(20,-6,18,31),(24,-6,19,32),(29,-6,19,32),(32,-4,19,31),(35,-1,18,29),(39,1,18,26),
    (54,16,16,21),(66,23,16,20),(76,26,17,21),(87,26,18,26),(96,26,19,32),
    (115,24,20,38),(161,19,21,44),(234,10,22,51),(265,5,22,54),(268,5,21,53)],.86,48)
for z,w,mat in [(268,2,'F_gold'),(270,3,'F_ebony'),(273,1.3,'F_gold'),(274,16,'F_ink')]:
    sheet(mat,[(z,5,22,54),(z+w*.8,5,22,54),(z+w,5,21,53)],.83)
for z in range(276,289,3):
    sheet('F_ebony',[(z,5,22.2,54.3),(z+.75,5,22.2,54.3)],.83)
# Case-hardened action, scalloped fences, top tang, trigger plate.
sheet('F_blue',[(-169,36,19,8),(-163,35,27,12),(-118,33,28,12),(-116,45,29,30),
   (-114,51,30,34),(-109,51,30,35),(-81,51,29,34),(-60,51,27,32),(-40,48,23,28),(-30,43,19,23)],.4)
sheet('F_steel',[(-116,53,28,31),(-114,54,30,31),(-112,54,30,31)],.44)
sheet('F_blue',[(-87,77,13,9),(-56,75,11,8),(-26,61,9,7),(4,37,8,6),(15,30,5,5)],.68)
for s in (-1,1):
    x=s*15
    lathe('F_blue',(x,72),[(-116,14),(-108,15),(-99,15),(-82,13),(-72,10)],n=48)
    lathe('F_gold',(x,72),[(-108,15.2),(-106.6,15.2)],n=48)
    # Hinge pin and indexed screws, concentric rosettes.
    for y,z,r in [(41,-157,10),(46,-90,8),(52,-60,4)]:
        h=28 if z==-157 else 29 if z==-90 else 27
        lathe('F_steel',(y,z),[(s*(h-5),r),(s*h,r),(s*(h+1),r*.86)],0,40)
        lathe('F_gold',(y,z),[(s*(h+1.1),r*.78),(s*(h+1.1),r*.64),(s*(h+.9),r*.63),(s*(h+.9),r*.79)],0,36,True)
        rod('F_ink',(s*(h+1.1),y-.23*r,z-.43*r),(s*(h+1.1),y+.23*r,z+.43*r),.55)
    for k in (0,1):
        ps=[]
        for i in range(22):
            t=i/21
            ps.append((s*(30-.043*i),34+k*25+sin(t*pi*3)*2,-111+t*34))
        line('F_gold',ps,.37,6)
    for k in range(6):
        t=tau*k/6
        rod('F_gold',(s*29.8,46+10*sin(t),-90+10*cos(t)),(s*29.8,46+12*sin(t+.35),-90+12*cos(t+.35)),.55,7)
# Two scalloped side plates with a climbing leaf motif.
for s in (-1,1):
    for j in range(3):
        z=-83+j*9
        y=63+sin(j*2.7)*1.5
        x=(29.45-j*.74)*s
        for sign in (-1,1):
            line('F_gold',[(x,y+sign*(1.8*sin(pi*t/8)),z+t*.89) for t in range(9)],.31,6)
    lathe('F_gold',(-76,s*17),[(81,3.8),(86,3.6),(87.2,3)],1,20)
    lathe('F_ink',(-76,s*17),[(87.2,2),(87.6,1.9)],1,18)
    line('F_gold',[(s*14.5,83,-100),(s*14.5,84,-86),(s*9,82,-66)],.44,7)
# Twin triggers, formed guard and articulated top key.
line('F_blue',[(0,24,-95),(0,11,-93),(0,0,-87),(0,-5,-78),(0,-7,-49),(0,-4,-34),(0,5,-25),(0,17,-20)],3.3,14)
for z in [-66,-48]:
    line('F_gold',[(0,21,z),(0,14,z+1),(0,8,z+4),(0,4,z+9)],2.3,14)
lathe('L_steel',(-93,0),[(82,8),(87,8),(90,6.8)],1)
lathe('L_gold',(-93,0),[(89,5.5),(90.5,5.5),(91,4.7)],1)
sheet('L_blue',[(-96,87,6,3),(-78,87,5,3),(-57,84,5,3),(-49,84,9,4),(-32,81,9,4),(-28,80,6,3)],.7,24)
for z in range(-48,-30,3):rod('L_steel',(-7,88-(z+48)*.18,z),(7,88-(z+48)*.18,z),.7,8)
# Twin open bores, counterbores, extractor, blued tubes and ventilated rib.
for s in (-1,1):
    x=15*s
    lathe('B_blue',(x,72),[(-620,11.9),(-619,12.4),(-596,12.5),(-288,13),(-230,13.7),(-194,14.4),(-125,14.9),(-116,14.8),
        (-116,11.7),(-191,11.6),(-214,9.7),(-620,9.7)],2,64,True)
    lathe('B_ink',(x,72),[(-619,9.8),(-619,9.35),(-211,9.35),(-191,11.3),(-117,11.3),(-117,11.73)],2,48,True)
    lathe('B_steel',(x,72),[(-620.3,11.8),(-619.6,12.05),(-619.6,9.32),(-620.3,9.6)],2,64,True)
    lathe('B_steel',(x,72),[(-116.3,14.3),(-115.6,14),(-115.6,11.55),(-116.3,11.45)],2,60,True)
    for z,r in [(-610,12.55),(-606,12.55),(-229,13.98),(-218,14.12),(-131,15.05),(-127.5,15.05)]:
        lathe('B_gold',(x,72),[(z-.6,r),(z+.6,r),(z+.6,r-.32),(z-.6,r-.32)],2,48,True)
    for j in range(6):
        z=-142-12*j
        rod('B_gold',(x-4,86.55-j*.18,z),(x+3,86.55-j*.18,z-6),.54)
        rod('B_gold',(x+3,86.55-j*.18,z-6),(x-4,86.55-j*.18,z-10),.54)
block('B_blue',(0,70,-369),(8,10,500),1.6)
block('B_blue',(0,87,-370),(9,3,498),.55)
for z in range(-613,-118,29):block('B_blue',(0,79,z),(7,15,12),.9)
for x in (-2.4,0,2.4):rod('B_ink',(x,88.4,-613),(x,88.4,-119),.48)
lathe('B_gold',(-601,0),[(88,3),(90,3),(93,2)],1,24)
lathe('B_bead',(-601,0),[(91,1.7),(93,2.25),(94.6,1.5)],1,20)
sheet('B_walnut',[(-444,51,15,8),(-438,50,24,13),(-424,49,26,16),(-388,49,26,17),(-341,48,26,17),(-272,48,26,18),(-215,49,27,18),(-192,51,26,15),(-181,53,23,12)],.66,44)
for z,l,m in [(-446,6,'B_blue'),(-441,2,'B_gold'),(-194,2,'B_gold'),(-192,19,'B_blue')]:
    sheet(m,[(z,50,26,16),(z+l,50,26,16)],.65)
block('B_blue',(0,49,-152),(45,21,65),3)
for s in (-1,1):
    block('B_steel',(s*22,52,-151),(3,15,62),1)
    for i in range(4):
        z=-322-22*i
        line('B_gold',[(s*25.55,45,z),(s*26.23,49,z-10),(s*25.55,53,z-20)],.42,6)
block('B_steel',(0,32,-274),(15,4,55),1.7)
# A single rimmed shell is instanced twice. Origin at the rear face.
lathe('S_oxblood',(0,0),[(-64,8),(-63,9.95),(-61,10.15),(-15,10.15),(-14,10)],n=40)
lathe('S_brass',(0,0),[(-18,10.3),(-17.7,10.55),(-3,10.55),(-2.6,11.1),(-.7,11.1),(0,10.4)],n=48)
lathe('S_primer',(0,0),[(0,4.7),(.35,4.6),(.6,3.8)],n=28)
for i in range(14):
    x,y=cos(i*tau/14),sin(i*tau/14)
    rod('S_ink',(x*7,y*7,.1),(x*8.9,y*8.9,.1),.29,6)
for i in range(8):
    rod('S_ink',(0,0,-64),(cos(i*pi/4)*8,sin(i*pi/4)*8,-63.9),.29,6)
bpy.ops.object.select_all(action='SELECT')
bpy.context.view_layer.objects.active=bpy.context.selected_objects[0]
bpy.ops.object.join()
obj=bpy.context.object
obj.name='Rook Double'
obj.data.calc_loop_triangles()
print('Rook',len(obj.data.loop_triangles),'triangles',len(obj.data.materials),'materials')
out=Path(__file__).resolve().parents[2]/'assets'/'rook.glb'
bpy.ops.export_scene.gltf(filepath=str(out), export_format='GLB', export_yup=True, export_animations=False, export_texcoords=False, export_normals=True, export_materials='EXPORT',use_selection=True)

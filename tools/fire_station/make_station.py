"""Blender 5.3, background mode. West-facing South Highway fire and rescue house.
All dimensions are metres, X east, Y up, Z south. The apron is at Y zero.
"""
from pathlib import Path
from collections import defaultdict
from math import sin, cos, pi
import bpy
from mathutils import Vector

OUT = Path(__file__).resolve().parents[2] / "assets/places/fire_station"
bpy.ops.wm.read_factory_settings(use_empty=True)
groups = defaultdict(list)
cols = []


def face(m, pts):
    a,b,c = map(Vector,pts[:3])
    n=(b-a).cross(c-a).normalized()
    if n.length < .5:
        return
    u,v = (0,2) if abs(n.y)>.65 else (2,1) if abs(n.x)>.65 else (0,1)
    for k in range(1,len(pts)-1):
        for p in (pts[0],pts[k],pts[k+1]):
            groups[m].append('%.4f %.4f %.4f %.4f %.4f %.4f %.3f %.3f\n' %
                             (*p,*n,p[u],p[v]))


def solid(x,y,z,w,h,d):
    cols.append('box %.3f %.3f %.3f %.3f %.3f %.3f' %
                (x-w/2,y-h/2,z-d/2,x+w/2,y+h/2,z+d/2))


def box(m,x,y,z,w,h,d,collision=False):
    a,b=x-w/2,x+w/2
    c,e=y-h/2,y+h/2
    f,g=z-d/2,z+d/2
    p=((a,c,f),(b,c,f),(b,c,g),(a,c,g),(a,e,f),(b,e,f),(b,e,g),(a,e,g))
    for ids in ((0,1,2,3),(4,7,6,5),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)):
        face(m,[p[i] for i in ids])
    if collision:
        solid(x,y,z,w,h,d)


def tube(m,a,b,r,n=16):
    a,b=Vector(a),Vector(b)
    axis=(b-a).normalized()
    u=axis.cross(Vector((1,0,0) if abs(axis.x)<.8 else (0,1,0))).normalized()
    v=axis.cross(u)
    ring=[(u*cos(2*pi*i/n)+v*sin(2*pi*i/n))*r for i in range(n)]
    for i,p in enumerate(ring):
        q=ring[(i+1)%n]
        face(m,[a+p,a+q,b+q,b+p])
    face(m,[b+p for p in ring])
    face(m,[a+p for p in reversed(ring)])


def sign(text,x,y,z,size,m="white"):
    # Blender's font outlines are tessellated with counters and a small raised lip.
    curve=bpy.data.curves.new('station','FONT')
    curve.body=text
    curve.align_x=curve.align_y='CENTER'
    curve.size=size
    curve.extrude=.016
    curve.bevel_depth=.003
    curve.bevel_resolution=1
    curve.resolution_u=4
    obj=bpy.data.objects.new('lettering',curve)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.update()
    shape=obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    mesh=shape.to_mesh()
    mesh.calc_loop_triangles()
    pts=[(x-p.co.z,y+p.co.y,z+p.co.x) for p in mesh.vertices]
    for tri in mesh.loop_triangles:
        face(m,[pts[i] for i in tri.vertices])
    shape.to_mesh_clear()
    bpy.data.objects.remove(obj,do_unlink=True)


def arch(x,z,width,depth,base,rise,material,thickness):
    def point(dx,a,t):
        return (x+dx,base+(rise+t)*sin(a),z+(width/2+t)*cos(a))
    for i in range(20):
        a,b=i*pi/20,(i+1)*pi/20
        ps=[point(dx,angle,t) for t in (0,thickness) for angle in (a,b) for dx in (0,depth)]
        for idx in ((0,2,3,1),(4,5,7,6),(0,4,6,2),(1,3,7,5)):
            face(material,[ps[j] for j in idx])


def hydrant(x,z):
    for y,h,r,m in ((0,.17,.24,"fascia"),(.17,.79,.153,"paint"),(.79,.86,.20,"brass"),(.86,.95,.155,"paint")):
        tube(m,(x,y,z),(x,h,z),r,24)
    tube("paint",(x,.57,z-.26),(x,.57,z+.26),.107)
    for side in (-1,1):
        tube("brass",(x,.57,z+side*.24),(x,.57,z+side*.31),.117,10)
    tube("brass",(x,.95,z),(x,1.02,z),.052,6)
    solid(x,.5,z,.45,1,.62)


def build(near):
    box("floor",0,-.4,0,48,.8,48,True)
    # The box supports the simulated car. Traffic and feet sample the pad
    # instead of the lowered landscape under the apron. No second collider.
    cols.append("pad -24 -24 24 24 0 0 open")
    # The east retaining wall and the cornice step out over the slope.
    for x,w in ((0,47.94),(23.43,.95)):
        if w>1:
            box("pier",x,-4.05,0,w,6.52,47.92,True)
        else:
            for z in range(-23,24,4):
                box("fascia",x,-3.48,z,1.38,6.2,.46)
    for z in (-23.72,23.72):
        box("pier",0,.23,z,47.9,.46,.43,True)
        box("fascia",0,.49,z,48,.08,.51)
    box("pier",23.72,.47,0,.46,.94,47.2,True)
    for z in (-14,14):
        box("pier",-23.72,.24,z,.48,.48,18,True)
        box("paint",-23.72,1.18,5.31*(z/14),.52,2.38,.67,True)
    # Two tall, open apparatus bays with barrel roofs and recessed doors.
    for z in (-10,-2,6):
        box("pier",10.9,3.15,z,20.2,6.3,.44,True)
        box("wall",.91,3.37,z,1.2,6.74,.72,True)
        box("fascia",.25,.62,z,.19,1.24,.81)
    box("wall",20.8,3.12,-2,.42,6.24,16,True)
    for i,z in enumerate((-6,2)):
        arch(.45,z,8,20.7,6.24,1.05,'fascia',.20)
        box("paint",1.02,5.82,z,1.16,.93,7.3,True)
        box("glass",1.06,6.55,z,.22,.52,6.85)
        box("fascia",20.85,6.61,z,.35,.86,6.72)
        box("amber",.42,5.31,z,.12,.08,6.2)
        solid(10.9,6.76,z,20.3,1.05,7.98)
        cols.extend(['shelter 1 %.2f 21 %.2f 6.25 10'%(z-4,z+4),
                     'lightin 6 5.4 %d 1.15'%z,'lightin 16 5.4 %d 1.15'%z,
                     'light -1 5.0 %d'%z,'bay 9 0 %d -1.570796'%z])
        if near:
            sign('0%d'%(i+1),.408,5.87,z,1.03)
            for x in (1.7,5.4,9.1,12.8,16.5,20.2):
                arch(x,z,7.5,.16,6.01,1.06,'steel',.12)
                for side in (-1,1):
                    box("fascia",x,3,z+side*3.68,.17,6,.17)
                    box("amber",x,5.92,z+side*2.7,1.7,.08,.19)
            for side in (-1,1):
                at=z+side*3.19
                box("steel",.74,2.67,at,.15,5.34,.12)
                tube("gold",(-.38,0,at),(-.38,1.03,at),.095)
                tube("joint",(-.38,.65,at),(-.38,.84,at),.102)
                solid(-.38,.53,at,.19,1.06,.19)
                box("white",6,.005,z+side*2.25,22,.01,.095)
                for j in range(5):
                    box("gold",-7.5-2*j,.005,z+side*2.25,1.16,.01,.1)
            for j in range(9):
                box("steel",.92,6.56,z+(j-4)*.83,.08,.52,.06)
                box("joint",2+j*.45,5.32,z,.031,.11,6.7)
            # Kit lockers, breathing cylinders and stacked reels on the rear wall.
            for j in range(7):
                at=z-3+j
                box("fascia",19.96,1.14,at,.82,2.28,.96)
                box("paint",19.52,1.16,at,.08,2.13,.91)
                box("steel",19.46,1.05,at+.31,.055,.32,.045)
                for h in range(4):
                    box("joint",19.47,1.84+.047*h,at,.03,.021,.5)
                for h in range(4):
                    tube('gold' if j%2 else 'clay',(19.91,2.3+h*.11,at),(19.91,2.397+h*.11,at),.38,24)
                tube("joint",(19.91,2.74,at),(19.91,2.76,at),.115)
            solid(19.95,1.39,z,.94,2.78,7.05)
    # North watchtower, ribbed brickwork and a glazed lantern.
    box("clay",5.5,8.35,-14.5,8,16.7,8.6,True)
    box("fascia",5.5,16.8,-14.5,8.8,.4,9.3)
    box("glass",5.5,18.3,-14.5,7.6,2.7,8.25,True)
    box("paint",5.5,19.86,-14.5,9.55,.44,9.88,True)
    box("amber",5.5,19.58,-14.5,8.95,.13,9.35)
    tube("steel",(5.5,20,-14.5),(5.5,25,-14.5),.09)
    tube("beacon",(5.5,25,-14.5),(5.5,25.32,-14.5),.16)
    box("paint",1.33,10.4,-14.5,.4,9.15,4.35)
    if near:
        for i,c in enumerate('FIRE'):
            sign(c,1.095,13.55-i*2.08,-14.5,2.19)
        for side in (-1,1):
            for i in range(-4,5):
                box("fascia",5.5+3.83*side,18.32,-14.5+i, .18,2.54,.12)
                box("fascia",5.5+i*.94,18.32,-14.5+4.16*side,.13,2.54,.16)
            for i in range(5):
                box("ochre",1.37,8.3,-14.5+side*(2.5+.39*i),.32,16.6,.18)
            for i in range(19):
                box("wall",1.63+i*.42,8.25,-14.5+4.34*side,.22,16.5,.2)
        for h in range(1,6):
            box("glass",5.5,h*2.48,-18.95,4.5,1.3,.28)
            for j in range(7):
                box("fascia",3.31+j*.73,h*2.48,-19.11,.07,1.32,.09)
        sign("SOUTH",1.44,4.32,-14.5,1.07,"brass")
        sign("03",1.44,2.46,-14.5,2.85)
    # A two-storey operations wing with an open, sheltered public lobby.
    box("wall",12.5,4.35,20,17,8.7,.37,True)
    box("wall",20.8,4.3,13,.44,8.6,14,True)
    box("pier",12.5,4.02,13,17,.4,14,True)
    box("fascia",12.1,8.64,13,18.6,.43,15.2,True)
    box("glass",4.4,6.35,13,.27,4.12,13.7,True)
    box("wall",4.15,4.55,13,.52,.86,13.7,True)
    box("paint",2.5,3.83,13,4.3,.43,13.9,True)
    box("amber",1.25,3.55,13,.18,.08,12)
    box("glass",4.4,1.8,9,.2,3.6,5.7,True)
    box("glass",4.4,1.8,17,.2,3.6,5.7,True)
    box("fascia",4.04,3.18,13,.68,.78,13.91,True)
    box("pier",14,1.89,13,.26,3.82,14,True)
    cols.extend(['shelter 4 6 21 20 3.8 10','lightin 8 3.1 13 1.2','light 0 3.4 13','light 0 6 -14'])
    if near:
        sign("FIRE  +  RESCUE",3.671,3.18,13,.84)
        for j in range(21):
            z=6.3+j*.67
            box("ochre" if j%3 else "clay",3.95,6.68,z,.87,3.42,.15)
            if abs(z-13)>1.08:
                box("fascia",4.2,1.38,z,.28,2.76,.072)
        for side in (-1,1):
            box("steel",4.13,1.4,13+1.14*side,.3,2.8,.15,True)
            for i in range(4):
                z=13+side*(2.35+i)
                box("fascia",6.4,.31,z,.82,.22,.93,True)
                box("paint",6.4,.51,z,.75,.19,.88)
                box("paint",6.78,.87,z,.15,.69,.88)
            tube("steel",(.7,0,13+side*6.37),(.7,3.62,13+side*6.37),.14)
            solid(.7,1.8,13+side*6.37,.3,3.6,.3)
        box("clay",10,.53,13,1.23,1.06,5.05,True)
        box("pier",10,1.12,13,1.39,.14,5.3)
        sign("DISPATCH",13.82,2.52,13,.6,"joint")
        for z in (11.4,14.6):
            box("steel",10.18,1.32,z,.15,.34,.15)
            box("fascia",10.18,1.61,z,.09,.51,.86)
        for z in (9,13,17):
            box("amber",8,3.78,z,2.1,.07,.17)
        for z in (-19,21):
            for i in range(6):
                box("white",-18+2.67*i,.005,z,.085,.01,4.95)
        for z in (-11.6,8.3):
            hydrant(-4.3,z)
            hydrant(-20.4,z)
        # Recessed trench drains and the test tower's roof ladder.
        for z in (-6,2):
            box("joint",-1.27,.005,z,.32,.01,5.86)
            for j in range(55):
                box("steel",-1.27,.013,z-2.85+j*.105,.305,.01,.037)
        for z in (-16,-15.31):
            tube("steel",(9.85,0,z),(9.85,17.92,z),.045)
        for j in range(55):
            tube("steel",(9.85,.29+j*.32,-16),(9.85,.29+j*.32,-15.31),.027,10)
        for z in (-20,20):
            tube("fascia",(-20,0,z),(-20,7.9,z),.103,16)
            box("fascia",-20,7.88,z,1.1,.18,1.03)
            box("amber",-20,7.77,z,.97,.07,.92)
            solid(-20,4,z,.24,8,.24)
            cols.append('light -20 7.65 %d'%z)
        cols.extend(['nograss -24.4 -24.4 24.4 24.4','gate -24 0 0'])
    else:
        for z in (-6,2):
            box("joint",19.8,2.52,z,.2,5,7.55)
        box("white",1.09,12,-14.5,.08,.56,2.85)
        box("white",1.09,12,-14.5,.08,2.85,.56)


for near in (False,True):
    groups.clear()
    cols.clear()
    build(near)
    with (OUT/('station.mesh' if near else 'station_far.mesh')).open('w',newline='\n') as f:
        for name,rows in groups.items():
            f.write('mesh fd_%s %d\n'%(name,len(rows)//3))
            f.writelines(rows)
    print("Station",near,"triangles",sum(len(rows)//3 for rows in groups.values()),"parts",len(groups))
(OUT/'station.col').write_text('\n'.join(cols)+'\n',newline='\n')

"""Blender 5.3, background mode. West-facing South Highway fire and rescue house.
All dimensions are metres, X east, Y up, Z south. The apron is at Y zero.
"""
from pathlib import Path
from collections import defaultdict
from math import sin, cos, pi
import bpy
from mathutils import Vector

OUT = Path(__file__).resolve().parents[2] / "levels/city/places/fire_station"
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


def watch_deck(near):
    # Projecting service balcony around the radio room.
    box('fascia',5.5,16.9,-14.5,10.28,.22,10.86)
    for side in (-1,1):
        x,z=5.5+side*5,-14.5+side*5.31
        for y in (17.18,17.57,18.05):
            tube('steel',(x,y,-19.81),(x,y,-9.19),.038,8)
            tube('steel',(.5,y,z),(10.5,y,z),.038,8)
        for j in range(9):
            tube('fascia',(x,17,-19.81+1.3275*j),(x,18.09,-19.81+1.3275*j),.051,8)
            tube('fascia',(.5+1.25*j,17,z),(.5+1.25*j,18.09,z),.051,8)
            if near and j%2:
                tube('fascia',(5.5+side*3.93,15.46,-19.81+1.3275*j),(x,16.86,-19.81+1.3275*j),.093,8)
                tube('fascia',(.5+1.25*j,15.46,-14.5+side*4.22),(.5+1.25*j,16.86,z),.093,8)
        for i in range(3):
            tube('steel',(5.5,21+i*1.3,-14.5),(5.5+1.17*side,21+i*1.3,-14.5),.041,8)
            tube('steel',(5.5+1.17*side,20.56+i*1.3,-14.5),(5.5+1.17*side,21.44+i*1.3,-14.5),.028,8)
        tube('steel',(5.5,23.72,-14.5),(5.5+3.9*side,20.06,-14.5+3.82*side),.019,6)
    if not near:
        return
    for y in (1.42,3.98,6.54,9.1,11.66,14.22):
        for z in (-17.64,-11.36):
            box('fascia',1.17,y,z,.11,1.29,.98)
            for j in range(9):
                box('steel',1.08,y-.55+j*.133,z,.18,.059,.91)
    # A caged service ladder. Stand-off hoops stop below the balcony.
    for i in range(9):
        y=2.66+i*1.69
        def hoop(a): return (9.85+.65*sin(a),y,-15.655+.508*cos(a))
        for j in range(12):
            tube('steel',hoop(j*pi/12),hoop((j+1)*pi/12),.027,6)
        if i==0:
            for j in (1,3,6,9,11):
                x,_,z=hoop(pi*j/12)
                tube('steel',(x,y,z),(x,16.68,z),.019,6)


def bay_equipment(z):
    # Suspended exhaust reels run along the walls clear of the engine envelope.
    for side in (-1,1):
        a=z+side*3.47
        for h in (3.77,4.14):
            tube('paint',(1.66,h,a),(20.5,h,a),.077,12)
            for j in range(7):
                x=2.44+j*2.85
                tube('steel',(x,h,a),(x+.078,h,a),.101,12)
                box('fascia',x,h,a+side*.11,.045,.36,.25)
        box('steel',10.8,5.67,z+side*3.03,18.8,.164,.179)
        for i in range(4):
            x=3.33+i*4.55
            tube('steel',(x,5.54,a),(x,6.4,a-side*.73),.061,8)
            box('fascia',x,4.87,a,.93,.58,.082)
            box('gold',x,4.87,a-side*.05,.82,.039,.037)
        x=15.64
        for dz in (-.166,.166):
            tube('paint',(x,4.86,a+dz),(x,4.86,a+dz+.05),.543,32)
        tube('joint',(x,4.86,a-.164),(x,4.86,a+.162),.482,32)
        tube('steel',(x,4.86,a-.215),(x,4.86,a+.241),.106,16)
        for j in range(15):
            p=4.83-j*.196
            tube('joint',(x-.429,p,a),(x-.429,p-.196,a),.105,12)
            tube('gold',(x-.429,p,a),(x-.429,p-.028,a),.114,12)
        tube('steel',(x-.429,1.89,a),(x-.429,1.66,a),.145,16)
        # Roller guides, open door panels, stops, traffic lamps.
        t=z+side*3.38
        for j in range(10):
            box('fascia',.575,.28+j*.52,t,.18,.153,.17)
            tube('steel',(.462,.28+j*.52,t),(.535,.28+j*.52,t),.041,8)
        for j in range(2):
            box('joint',.103,4.42+j*.31,z+side*3.76,.21,.33,.352)
            tube('beacon' if j else 'amber',(-.061,4.42+j*.31,z+side*3.76),
                 (.034,4.42+j*.31,z+side*3.76),.113,20)
    for j in range(5):
        box('steel',2.52+j*.62,5.405,z,.57,.036,6.63)
    for j in (1,3,5):
        # Open turnout racks with jackets, shoulder reflectors, helmets and boots.
        a=z-3+j
        box('joint',19.49,1.13,a,.055,2.095,.84)
        for h in (.155,1.727,2.124):
            box('steel',19.352,h,a,.287,.04,.858)
        box('fascia',19.341,1.157,a,.221,.885,.428)
        for side in (-1,1):
            for m,y0,y1 in (('fascia',1.52,1.14),('gold',1.14,1.067),('joint',1.067,.82)):
                def sleeve(y): return (19.338,y,a+side*(.21+.125*(1.52-y)))
                tube(m,sleeve(y0),sleeve(y1),.101,12)
            tube('joint',(19.324,.182,a+side*.12),(19.324,.555,a+side*.12),.098,12)
            box('joint',19.252,.242,a+side*.12,.301,.127,.192)
            tube('gold',(19.324,.491,a+side*.12),(19.324,.535,a+side*.12),.103,12)
        for h in (.799,1.231):
            box('gold',19.224,h,a,.02,.078,.426)
            box('white',19.211,h,a,.011,.029,.426)
        box('joint',19.19,1.16,a,.022,.871,.033)
        tube('gold',(19.337,1.753,a),(19.337,1.778,a),.191,24)
        for i in range(6):
            tube('gold',(19.337,1.778+i*.024,a),(19.337,1.802+i*.024,a),.15*cos(i*.212),20)
        box('glass',19.207,1.82,a,.052,.086,.214)


def operations(near):
    # Rooftop air handlers with paired fan cowls.
    for z in (9.4,16.65):
        box('fascia',14.1,8.994,z,4.62,.29,2.62)
        box('steel',14.1,9.568,z,4.49,.89,2.48)
        for x in (13.04,15.16):
            tube('fascia',(x,9.985,z),(x,10.114,z),.944,24)
            if near:
                tube('steel',(x,10.106,z),(x,10.209,z),.241,16)
                for i in range(12):
                    a=i*pi/6
                    tube('steel',(x,10.184,z),(x+.956*cos(a),10.184,z+.956*sin(a)),.026,6)
        if near:
            for i in range(9):
                box('joint',11.846,9.205+.087*i,z,.062,.047,2.28)
    if not near:
        return
    # Dispatcher consoles, wall maps and a station status board.
    for z in (11.4,14.6):
        box('glass',10.128,1.61,z,.017,.436,.79)
        box('fascia',10.45,1.208,z,.223,.037,.578)
        for j in range(5):
            box('steel',10.381+.038*j,1.231,z,.016,.018,.481)
        tube('joint',(10.16,1.19,z-.735),(10.16,1.29,z-.735),.093)
        tube('joint',(10.16,1.29,z-.735),(10.16,1.653,z-.735),.016)
        box('paint',10.16,1.676,z-.735,.073,.105,.061)
    for z in (8.85,17.17):
        box('fascia',13.79,1.951,z,.159,1.82,3.198)
        box('glass',13.701,1.951,z,.03,1.651,3.022)
        for i in range(7):
            box('steel',13.666,1.316+i*.178,z,.012,.018,2.697)
            box('gold' if i%3 else 'paint',13.661,1.386+i*.178,z-1.153,.016,.071,.282)
            for j in range(3):
                box('white',13.661,1.386+i*.178,z-.637+.731*j,.016,.036,.34+.146*((i+j)%2))
    for x in (1.18,2.25,3.32):
        for j in range(15):
            box('steel',x,3.585,6.74+.894*j,.725,.046,.09)
    for z in (6.98,19.02):
        box('paint',3.971,1.46,z,.292,.97,.664)
        box('glass',3.815,1.46,z,.036,.76,.519)
        tube('steel',(3.773,1.35,z+.271),(3.773,1.57,z+.271),.021,10)
        sign('+',3.775,1.46,z,.476)


def build(near):
    watch_deck(near)
    operations(near)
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
            bay_equipment(z)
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
        box("fascia",.366,3.947,13,.19,.813,9.82)
        sign("FIRE  +  RESCUE",.244,3.963,13,.791)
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


if __name__ == "__main__":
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

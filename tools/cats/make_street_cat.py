"""Blender 5.3 -b --factory-startup --python-exit-code 1 --python tools/cats/make_street_cat.py

Build the domestic shorthair in metres. Editable cages and final weighted
meshes in build/trshot/street_cat.blend, runtime meshes in assets/character.
Author coordinates are right, up, rear, converted to Blender's Z up on export.
"""
import bpy
import bmesh
import math
import random
import struct
from math import sin, cos, pi, exp, sqrt
from mathutils import Vector
from pathlib import Path

root = Path(__file__).resolve().parents[2]
work = root / 'build/trshot'
work.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
cages = bpy.data.collections.new('Sculpt • subdivision cages')
scene.collection.children.link(cages)
V = Vector
def blender(p):
    return p[0], -p[2], p[1]

def clamp(x):
    return min(1., max(0., x))

def mix(a, b, t):
    return a + (b-a)*clamp(t)

def grad(a, b, x):
    t = clamp((x-a)/(b-a))
    return t*t*(3-2*t)

def joint(a, b, w):
    return a, b, round(255*clamp(w))

# Indexed consistently with cat_rig.h.
bones = ['Pelvis','Withers','Neck','Skull','Ear.L','Ear.R','Blink']
for leg in ('Front.L','Front.R','Hind.L','Hind.R'):
    bones.extend(leg+'.'+part for part in ('Upper','Lower','Paw'))
bones += ['Tail.%02d'%i for i in range(10)] + ['Hock.L','Hock.R']

def weights(part, p):
    if isinstance(part, int):
        return part,part,0
    x,y,z = p
    if part=='trunk':
        if y>.17 and z<-.172:
            return weights('throat',p)
        leg=int(x>0)+2*int(z>0)
        b=7+3*leg
        # The shoulder blade and haunch glide under the skin. Blend back
        # into the spine at the top and the rib cage along the inside.
        back=z>0.
        center=mix(.09,.148,grad(.137,.254,y)) if back else mix(-.116,-.14,grad(.145,.254,y))
        along=grad(.099,.045,abs(z-center))
        side=grad(.010,.043,abs(x))
        match=along*side
        # The hock extends well behind the stifle below the belly.
        influence=grad(.294,.154,y)*mix(match,1.,grad(.167,.112,y))
        if y<.125 or (y<.144 and influence>.92):
            return weights((leg,),p)
        if influence>.04:
            return joint(0 if back else 1,b,influence)
        return weights('body',p)
    if part=='body':
        if z < -.144:
            return joint(1,2,grad(-.145,-.212,z)*grad(.15,.295,y))
        return joint(0,1,grad(.117,-.131,z))
    if part=='throat':
        return joint(1,2,grad(.17,.267,y)) if y<.267 else joint(2,3,grad(.267,.325,y))
    if part=='tail':
        t = min(9.,max(0.,(z-.18)/.034-.5))
        return joint(19+int(t), min(28,20+int(t)), t-int(t))
    bone = 7+3*part[0]
    if y>.205:
        return joint(bone, 1 if bone<13 else 0, grad(.205,.299,y))
    if y>.099:
        return joint(bone,bone+1,grad(.144,.102,y))
    if bone>=13:
        hock = 29 + part[0]-2
        if y>.055:
            return joint(bone+1,hock,grad(.098,.063,y))
        return joint(hock,bone+2,grad(.053,.020,y))
    return joint(bone+1,bone+2,grad(.054,.019,y))

# Three markings on the same groom. Pigment here is approximately sRGB.
palettes = [
    (V((.885,.560,.286)), V((.48,.208,.084)), V((.992,.921,.788))),
    (V((.548,.506,.455)), V((.122,.094,.084)), V((.904,.885,.814))),
    (V((.145,.14,.153)), V((.061,.052,.059)), V((.918,.922,.91)))]
def pigment(kind, p, k):
    if type(kind)!=str:
        return V(kind)
    x,y,z = p
    x=abs(x)
    base,dark,white = palettes[k]
    if kind=='white': return white
    if kind=='paw':
        return mix(white*.69,white*.95,grad(.001,.019,y))
    if kind=='muzzle':
        if z<-.298 and y<.287: return white
        return mix(white,pigment('face',p,k),grad(.282,.299,y))
    if kind=='orbit':
        # Vertex colours for a continuous curved cornea, limbal ring and eyelids.
        u,v=(x-.029)/.0136,(y-.313-.19*(x-.029))/.0099
        r=sqrt(u*u+(v/(1.-.19*u*u))**2)
        if r>1.10: return mix(dark*.88,white*.59,grad(.15,-.68,v))
        if r>.963: return V((.057,.032,.018))
        pupil=grad(.80,1.18,(u/.309)**2+(v*1.085)**2)
        iris=pigment('iris',p,k)
        flake=.88+.093*sin(41*math.atan2(v,u)+2*r)+.062*cos(91*math.atan2(v,u))
        return mix(V((.017,.026,.027)),iris*flake*(1.20-.32*v)*mix(1.04,.38,grad(.65,.97,r)),pupil)
    if kind=='rim': return dark*.72
    if kind=='iris': return V(((.67,.743,.413),(.858,.58,.194),(.525,.754,.609))[k])
    if kind=='skin': return mix(V((.39,.182,.13)),V((.96,.625,.548)),grad(.339,.403,y))
    ripple = .07*sin(229*x+sin(170*y))+ .08*sin(241*y+164*z)
    mask=0.
    if kind=='face':
        # Brow M, eyeliner, two raked cheek stripes and a pale tear line.
        freq=233*x+sin(71*(y-.31)+x*63)*.8+sin(175*x+33*y)*.5
        freq+=grad(.363,.325,y)*1.24*sin(x*160+2.2)
        band=grad(.16,.97,cos(freq+ripple))*grad(.317,.349,y)
        chevron=abs(y-.329-x*.69)
        band=max(band,grad(.005,.001,chevron)*grad(.022,.014,x)*grad(-.269,-.292,z))
        cheek=sin(308*(y+.032)+110*z+2.6*x+ripple)
        band=max(band,grad(.3,.96,cheek)*grad(.033,.06,x)*grad(.327,.30,y))
        eyering=sqrt(((x-.029)/.020)**2+((y-.314)/.014)**2)
        band=max(band,.42*grad(1.12,.98,eyering)*grad(-.25,-.278,z))
        mask=max(grad(.295,.261,y),grad(.016,.000,x)*grad(.333,.286,y)*(.4 if k!=2 else 1.))
        if k!=2: mask=max(mask,.6*grad(1.8,1.3,eyering)*grad(.94,1.25,eyering)*grad(-.258,-.28,z))
    elif kind=='tail':
        band=max(grad(.04,.85,cos(116*z+ripple)),grad(.485,.508,z))
        if k==2: mask=grad(.477,.494,z)
    elif kind=='leg':
        band=grad(.26,.92,cos(157*y+31*z+sin(79*x)+ripple))
        mask=grad(.052,.031,y+.008*sin(83*z+43*x)-(.017 if k==2 else 0))
    elif kind=='ear':
        band=.15+.75*grad(.36,.408,y)
    else:
        phase=97*z+41*y+1.29*sin(36*y+21*z)+1.55*sin(53*z+9*y)+ripple
        band=max(grad(.13,.96,cos(phase))*grad(.163,.221,y),.7*grad(.039,.012,x)*grad(.252,.305,y))
        mask=max(.66*grad(.20,.137,y),grad(-.12,-.219,z)*grad(.297,.215,y))
        if k==2: mask=max(grad(-.131,-.19,z)*grad(.304,.227,y),grad(.19,.134,y))
    fur=mix(base,dark,band * (.34 if k==2 else .91))
    return mix(fur,white,mask)*(.965+.035*sin(505*y+812*z+sin(319*x)))

def pack(c, gloss):
    rgb=[round(clamp(a)*255) for a in c]
    return rgb[0] | rgb[1]<<8 | rgb[2]<<16 | round(100*gloss)<<24

def point(p, n, w, kind, value, rough):
    colors=[pigment(kind,p,k)*value for k in range(3)]
    vertices.append((p,n,w,colors,rough))

def groom(p, n, part, length):
    x,y,z=p
    if part=='face' and z<-.269 and ((abs(x)-.029)/.017)**2+((y-.313)/.011)**2<1: return
    if part=='face' and y<.29 and z<-.293:
        length*=.48
        part='muzzle'
    if part=='paw': flow=V((x*.97,-.42,-.75))
    elif part=='tail': flow=V((0,-.17,1))
    elif part in ("face","muzzle"): flow=V((x*22,(y-.302)*18,.77))
    elif part=='ear': flow=V((x*6,1,.1))
    elif part=='leg': flow=V((0,-1,.18))
    else: flow=V((x*3,-.56 if z>-.145 else -1.35,1))
    tangent=flow-n*n.dot(flow)
    if tangent.length<.05: tangent=n.orthogonal()
    tangent.normalize()
    side=tangent.cross(n)
    length*=rng.uniform(.61,1.38)
    direction=tangent+side*rng.uniform(-.24,.24)
    width=length*rng.uniform(.024,.052)
    a=p-n*.00043
    tip=p+(direction+n*rng.uniform(.29,.57))*length
    value=rng.uniform(.75,1.16)
    v=len(vertices)
    w=weights(groom.bind,p)
    for pt,factor in ((a-side*width,.75),(a+side*width,.80),(tip,1.13)):
        point(pt,n,w,part,value*factor,.91)
    triangles.append((v,v+1,v+2))

def shape(name,verts,faces,bind,kind,sub=1,hair=0,rough=.85,gain=1.):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    obj=bpy.data.objects.new(name,mesh)
    cages.objects.link(obj)
    levels=max(0,sub-lod)
    if levels:
        mod=obj.modifiers.new('Smooth','SUBSURF')
        mod.levels=mod.render_levels=levels
    ev=obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    geo=ev.to_mesh()
    if name in ('Cranium','Jaw','Bridge','Whisker pad','Cheek'):
        offset=len(cranium[0])
        cranium[0].extend(v.co.copy() for v in geo.vertices)
        cranium[1].extend([i+offset for i in f.vertices] for f in geo.polygons)
        ev.to_mesh_clear()
    elif name in ('Rib cage + loin','Scapula','Haunch','Ruff'):
        offset=len(trunk[0])
        trunk[0].extend(v.co.copy() for v in geo.vertices)
        trunk[1].extend([i+offset for i in f.vertices] for f in geo.polygons)
        ev.to_mesh_clear()
    else:
        emit(geo,bind,kind,hair,rough,gain)
        ev.to_mesh_clear()
    if lod:
        bpy.data.objects.remove(obj,do_unlink=True)
    else:
        for v in mesh.vertices: v.co=blender(v.co)
        obj['region']=str(bind)

def sculpt(surface,face):
    mesh=bpy.data.meshes.new("Unified")
    mesh.from_pydata(surface[0],[],surface[1])
    obj=bpy.data.objects.new("Unified",mesh)
    scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj
    mesh.remesh_voxel_size=((.0025,.0048,.009) if face else (.0044,.0076,.012))[lod]
    bpy.ops.object.voxel_remesh()
    mod=obj.modifiers.new('Cheek blend','SMOOTH')
    mod.factor=.77
    mod.iterations=(13,5,2)[lod] if face else (10,4,2)[lod]
    obj.modifiers.new('Retopology','DECIMATE').ratio=(.49,.42,.29)[lod] if face else (.35,.24,.14)[lod]
    ev=obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    geo=ev.to_mesh()
    if face: emit(geo,3,'face',.006,.88,1.)
    else: emit(geo,'trunk','body',.010,.89,1.)
    ev.to_mesh_clear()
    bpy.data.objects.remove(obj,do_unlink=True)

def emit(geo,bind,kind,hair,rough,gain):
    start=len(vertices)
    for v in geo.vertices:
        p=v.co.copy()
        region='muzzle' if kind=='face' and p[2]<-.285 and p[1]<.3 else kind
        if bind=='trunk' and p[1]<.121 and abs(p[2])>.044: region='leg'
        point(p,v.normal.copy(),weights(bind,p),region,gain,rough)
    strand_samples=[]
    for f in geo.loop_triangles:
        i,j,k=(start+q for q in f.vertices)
        triangles.append((i,j,k))
        if hair and lod<2:
            strand_samples.append((i,j,k,f.area*(3 if kind=='face' else 1)))
    groom.bind=bind
    for i,j,k,area in strand_samples:
        for _ in range(int(rng.random()+area*(32600 if lod==0 else 2800))):
            a,b=rng.random(),rng.random()
            if a+b>1: a,b=1-a,1-b
            p,n=[vertices[i][q]*(1-a-b)+vertices[j][q]*a+vertices[k][q]*b for q in (0,1)]
            if p.y>.012:
                region='leg' if bind=='trunk' and p.y<.121 and abs(p.z)>.044 else kind
                groom(p,n.normalized(),region,hair)

def loft(name,rings,bind,kind,*,axis=1,sides=12,**opts):
    # Ring = centre xyz and two radii. Closed end caps round under subdivision.
    m=max(6,sides>>max(0,lod-1))
    verts=[]
    for x,y,z,u,v in rings:
        for i in range(m):
            a=2*pi*i/m
            verts.append((x+u*cos(a), y+(v*sin(a) if axis==2 else 0), z+(v*sin(a) if axis==1 else 0)))
    shell(name,verts,m,bind,kind,**opts)

def shell(name,verts,m,bind,kind,**opts):
    faces=[]
    for i in range(0,len(verts)-m,m):
        for j in range(m):
            k=(j+1)%m
            faces.append((i+j,i+k,i+m+k,i+m+j))
    faces.extend((tuple(range(m)),tuple(range(len(verts)-m,len(verts)))))
    shape(name,verts,faces,bind,kind,**opts)

def oval(name,c,r,bind,kind,tilt=0,**opts):
    x,y,z=c
    rx,ry,rz=r
    m=12 if lod<2 else 7
    pts=[]
    for lat in (-1.47,-1.02,-.51,0,.51,1.02,1.47):
        for j in range(m):
            a=j*2*pi/m
            u,v=rx*1.094*cos(lat)*cos(a),ry*1.094*sin(lat)
            pts.append((x+u*cos(tilt)-v*sin(tilt),y+u*sin(tilt)+v*cos(tilt),z+rz*1.094*cos(lat)*sin(a)))
    shell(name,pts,m,bind,kind,**opts)

def thread(name,points,radius,bind,color,**opts):
    pts=[]
    m=5
    for i,(p,r) in enumerate(zip(points,radius)):
        n=(V(points[min(i+1,len(points)-1)])-V(points[max(i-1,0)])).normalized()
        u=n.cross(V((0,0,1)) if abs(n.z)<.95 else V((0,1,0))).normalized()
        v=n.cross(u)
        for j in range(m):
            a=j*2*pi/m
            pts.append(V(p)+r*(u*cos(a)+v*sin(a)))
    shell(name,pts,m,bind,color,**opts)

def build():
    loft('Rib cage + loin',[
        (0,.215,-.225,.021,.036),(0,.214,-.208,.055,.073),
        (0,.213,-.155,.076,.094),(0,.218,-.092,.075,.094),
        (0,.217,-.032,.073,.092),(0,.224,.042,.062,.080),
        (0,.221,.111,.074,.093),(0,.219,.164,.081,.099),
        (0,.219,.205,.073,.085),(0,.230,.238,.037,.045),
        (0,.239,.242,.010,.018)],'body','body',axis=2,sub=2,hair=.010,sides=16)
    loft('Ruff',[(0,.149,-.167,.052,.044),(0,.186,-.177,.066,.059),
         (0,.248,-.189,.071,.073),(0,.283,-.203,.062,.066),
         (0,.317,-.219,.053,.048),(0,.342,-.213,.034,.028)],'throat','body',hair=.012,sub=2)
    loft('Vertebrae',[(0,.259,.175+i*.017,min(.0215,.023-i*.0005),min(.022,.024-i*.00054)) for i in range(20)]+
         [(0,.259,.511,.010,.010),(0,.259,.518,.005,.005)],'tail','tail',axis=2,sub=1,hair=.013)
    # Skull narrows at the bridge of the nose, fans out at the zygoma.
    loft('Cranium',[(0,.295,-.307,.012,.014),(0,.303,-.297,.036,.034),
        (0,.305,-.283,.055,.048),(0,.304,-.262,.071,.060),
        (0,.304,-.234,.076,.068),(0,.307,-.202,.070,.062),
        (0,.311,-.177,.050,.045),(0,.310,-.163,.015,.016)],
        3,'face',axis=2,sides=20,sub=2,hair=.006)
    oval('Jaw',(0,.265,-.282),(.032,.015,.029),3,'white')
    oval('Bridge',(0,.302,-.298),(.016,.022,.015),3,'face')
    ink=(.076,.042,.038)
    loft('Nose leather',[(0,.283,-.319,.002,.001),(0,.287,-.321,.007,.003),
        (0,.292,-.320,.012,.0045),(0,.295,-.317,.011,.003),
        (0,.2955,-.315,.008,.001)],3,(.729,.353,.302),rough=.41)
    if lod<2:
        thread('Philtrum',[(0,.287,-.322),(0,.281,-.321),(0,.273,-.318)],
               [.00081,.0006,.0007],3,ink)
    for i,side in enumerate((-1,1)):
        def pt(x,y,z):
            return side*x,y,z
        oval('Whisker pad',pt(.016,.281,-.299),(.023,.017,.023),3,'white',tilt=side*.19)
        if lod<2:
            oval('Nostril',pt(.006,.290,-.324),(.0023,.0012,.00067),3,ink,tilt=side*.38)
            thread('Mouth',[pt(0,.274,-.318),pt(.007,.269,-.317),pt(.022,.266,-.311),pt(.031,.271,-.304)],
                   [.00075,.00076,.00081,.00022],3,ink)
        # Slanted almond socket, luminous limbus, recessed iris and cornea highlights.
        oval('Cheek',pt(.036,.289,-.274),(.028,.026,.026),3,'face')
        rings=(29,16,6)[lod]
        m=(88,32,12)[lod]
        eye=[]
        for j in range(rings+1):
            t=1.20*j/rings+.001
            for l in range(m):
                a=l*2*pi/m
                u,v=t*cos(a),t*sin(a)
                w=max(0.,1.-.19*u*u)
                x=.029+.0136*u
                y=.313+.0099*v*w+.19*(x-.029)
                z=-.304+.0058*t*t+.0042*u
                eye.append(pt(x,y,z))
        shell('Orbit',eye,m,6,'orbit',rough=.22,sub=0)
        if lod<2:
            for x,y,z,r in ((.029+side*.0021,.316,-.3038,.00121),(.029+side*.004,.314,-.3034,.00056)):
                oval('Catchlight',pt(x,y,z),(r,r,.0008),6,(.98,.996,1.),rough=.13)
            thread('Eye corner',[pt(.013,.309,-.299),pt(.019,.305,-.298),pt(.029,.302,-.294)],
                   [.001,.0017,.0004],3,ink)
        # Pinnae have a concave interior, rolled rim, sparse inner tufts and a dark back.
        ear=4+i
        outline=[(.018,.346,-.257),(.049,.329,-.250),(.075,.335,-.237),
                 (.081,.358,-.226),(.075,.394,-.216),(.072,.407,-.213),
                 (.064,.404,-.218),(.036,.375,-.244)]
        for inner in [False,True]:
            pts=[]
            for scale,depth in ([(.035,-.002),(.52,-.003),(.824,-.005),(.838,.004),(.2,.006)]
                              if inner else [(.10,.003),(.61,.002),(1.08,-.003),(1.1,.008),(.83,.023),(.1,.031)]):
                for x,y,z in outline:
                    pts.append(pt(mix(.057,x,scale) if scale<=1 else .057+(x-.057)*scale,
                                  .36+(y-.36)*scale,-.235+(z+.235)*scale+depth))
            shell('Concha' if inner else 'Pinna',pts,len(outline),ear,'skin' if inner else 'ear',
                  sub=2,hair=0 if inner else .006)
        if lod==0:
            for j in range(15):
                x=.041+.025*rng.random()
                y=.341+.007*rng.random()
                z=-.256+(.015*(x-.041)/.025)
                thread('Ear furnishings',[pt(x,y,z),pt(x+.002,y+.006,z-.004),
                    pt(x+rng.uniform(-.004,.012),y+rng.uniform(.010,.023),z+.001)], [.00032,.00027,.000045],ear,'white',sub=0)
            for j in range(13):
                x=.012+(j%5)*.0045+rng.uniform(-.0014,.0014)
                y=.277+(j//5)*.0042+rng.uniform(-.0013,.0013)
                z=-.299-.023*sqrt(1-((x-.016)/.021)**2-((y-.281)/.017)**2)
                oval('Follicle',pt(x,y,z),(.00049,.00057,.00066),3,'rim',sub=0)
                reach=rng.uniform(.063,.107)
                lift=.011*(j//5-1)+rng.uniform(-.012,.013)
                thread('Vibrissa',[pt(x,y,z),pt(x+.014,y+.003,z-.010),
                    pt(x+reach*.56,y+.005+lift*.6,z-.019),pt(x+reach,y+lift-.009,z+.004)],
                    [.00036,.00028,.00022,.000048],3,'white')
            for j in range(4):
                thread('Supraorbital whisker',[pt(.026+j*.004,.331,-.281),pt(.034+j*.005,.354,-.299),
                    pt(.051+j*.005,.374+j*.004,-.293)], [.00029,.00017,.00003],3,'white')
        for hind in (False,True):
            leg=i+(2 if hind else 0)
            x=side*.046
            if hind:
                rings=[(.284,.146,.019,.036),(.258,.145,.036,.057),(.217,.138,.047,.07),
                       (.172,.112,.045,.066),(.140,.084,.036,.044),(.124,.09,.032,.039),
                       (.108,.126,.024,.044),(.092,.161,.018,.032),(.080,.172,.016,.024),
                       (.064,.158,.014,.017),(.036,.133,.014,.016),(.017,.13,.017,.018)]
            else:
                rings=[(.291,-.14,.015,.018),(.266,-.14,.031,.038),(.216,-.14,.038,.049),
                       (.176,-.126,.034,.044),(.143,-.11,.025,.032),(.119,-.121,.021,.025),
                       (.075,-.145,.016,.019),(.04,-.162,.014,.016),(.013,-.162,.016,.018)]
            loft('Haunch' if hind else 'Scapula', [(x,y,z,rx,rz) for y,z,rx,rz in rings],
                 (leg,),'leg',hair=.009,sub=2)
            z=.133 if hind else -.162
            paw=9+leg*3
            # Single paw envelope, knuckles and four shallow interdigital furrows.
            m=(40,24,10)[lod]
            pts=[]
            for dz,rx,h,ry in [(.016,.006,.015,.006),(.009,.016,.018,.016),
                    (-.006,.021,.018,.018),(-.019,.022,.015,.0155),
                    (-.029,.023,.012,.012),(-.038,.021,.010,.0095),
                    (-.044,.015,.009,.006),(-.046,.009,.009,.003)]:
                for j in range(m):
                    a=2*pi*j/m
                    u=rx*cos(a)
                    groove=grad(-.017,-.042,dz)*(.5+.5*cos(u*pi/.0055))**3
                    pts.append((x+u,h+ry*sin(a)*(1-.29*groove),
                                z+dz+.004*groove+u*u*6*grad(-.01,-.041,dz)))
            shell('Paw',pts,m,paw,'paw',hair=.0037)
    sculpt(cranium,True)
    sculpt(trunk,False)

def armature(obj):
    # Editable rig for the artist file. The runtime solves the same bind
    # landmarks against the ground instead of baking foot motion in place.
    data=bpy.data.armatures.new('Shorthair skeleton')
    rig=bpy.data.objects.new('Street cat • control rig',data)
    scene.collection.objects.link(rig)
    rig.select_set(True)
    bpy.context.view_layer.objects.active=rig
    bpy.ops.object.mode_set(mode='EDIT')
    def bone(index,head,tail,parent=None):
        b=data.edit_bones.new(bones[index])
        b.head=blender(head)
        b.tail=blender(tail)
        if parent is not None: b.parent=data.edit_bones[bones[parent]]
    bone(0,(0,.226,.139),(0,.224,.015))
    bone(1,(0,.224,.015),(0,.23,-.145),0)
    bone(2,(0,.23,-.145),(0,.306,-.234),1)
    bone(3,(0,.306,-.234),(0,.29,-.316),2)
    bone(6,(0,.313,-.292),(0,.328,-.292),3)
    for i,side in enumerate((-1,1)):
        x=side*.046
        bone(4+i,(x,.344,-.235),(side*.071,.397,-.219),3)
        f=7+3*i
        bone(f,(x,.23,-.145),(x,.143,-.11),1)
        bone(f+1,(x,.143,-.11),(x,.04,-.162),f)
        bone(f+2,(x,.04,-.162),(x,.012,-.196),f+1)
        bone(f+6,(x,.226,.139),(x,.14,.084),0)
        bone(f+7,(x,.14,.084),(x,.08,.172),f+6)
        bone(29+i,(x,.08,.172),(x,.036,.133),f+7)
        bone(f+8,(x,.036,.133),(x,.012,.099),29+i)
    for i in range(10):
        bone(19+i,(0,.259,.18+i*.034),(0,.259,.214+i*.034),18+i if i else 0)
    bpy.ops.object.mode_set(mode='OBJECT')
    data.display_type='STICK'
    obj.modifiers.new('31 joints','ARMATURE').object=rig
    obj.parent=rig
    # A looping idle for inspection in Blender. In-game the timing, gaze
    # and tail carriage depend on speed, turning, rest and individual phase.
    scene.render.fps=30
    scene.frame_start=1
    scene.frame_end=120
    for frame in range(1,122,3):
        t=(frame-1)*pi/60
        for i in (2,3,4,5,6,*range(19,29)):
            b=rig.pose.bones[bones[i]]
            b.rotation_mode='XYZ'
            if i>=19:
                j=i-19
                b.rotation_euler=((.32 if not j else .157)-.029*sin(t*2-.45*j),0,.085*cos(t*2-.5*j))
            elif i==6:
                b.scale.y=1-.94*exp(-((frame-79)/2.75)**2)
                b.keyframe_insert('scale',frame=frame)
                continue
            elif i>=4:
                side=1 if i==4 else -1
                b.rotation_euler=(.11*sin(t*3+side),.25*side*exp(-((frame-34-i*5)/5.)**2),0)
            else:
                b.rotation_euler=(.043*sin(2*t),.024*cos(t),(.07 if i==2 else .26)*sin(t)**3)
            b.keyframe_insert('rotation_euler',frame=frame)
    scene.frame_set(1)
    rig.select_set(False)
    bpy.context.view_layer.objects.active=obj

def preview():
    mesh=bpy.data.meshes.new('Shorthair')
    mesh.from_pydata([blender(v[0]) for v in vertices],[],triangles)
    mesh.update()
    obj=bpy.data.objects.new('Domestic shorthair',mesh)
    scene.collection.objects.link(obj)
    for name in bones: obj.vertex_groups.new(name=name)
    for i,(_,n,(a,b,w),_,_) in enumerate(vertices):
        if w<255: obj.vertex_groups[a].add([i],1-w/255.,'REPLACE')
        if w: obj.vertex_groups[b].add([i],w/255.,'REPLACE')
    for k,name in enumerate(('Marmalade','Mackerel','Tuxedo')):
        col=mesh.color_attributes.new(name,'BYTE_COLOR','POINT')
        for d,(_,_,_,colors,_) in zip(col.data,vertices):
            d.color_srgb=(*colors[k],1.)
    mesh.normals_split_custom_set_from_vertices([blender(v[1]) for v in vertices])
    for f in mesh.polygons: f.use_smooth=True
    mat=bpy.data.materials.new('Groom • select coat in Color Attribute')
    if mat.node_tree is None:
        mat.use_nodes=True
    attr=mat.node_tree.nodes.new('ShaderNodeVertexColor')
    attr.layer_name='Marmalade'
    attr.location=(-430,310)
    bsdf=mat.node_tree.nodes.get('Principled BSDF')
    mat.node_tree.links.new(attr.outputs['Color'],bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value=.79
    mesh.materials.append(mat)
    bpy.context.view_layer.objects.active=obj
    obj.select_set(True)
    armature(obj)

out=root/'assets/character/street_cat.bin'
with out.open('wb') as stream:
    stream.write(b'CAT2')
    for lod in range(3):
        rng=random.Random(1442)
        vertices,triangles=[],[]
        cranium=([],[])
        trunk=([],[])
        build()
        print('LOD',lod,len(vertices),'vertices',len(triangles),'triangles',flush=True)
        stream.write(struct.pack('<II',len(vertices),3*len(triangles)))
        for p,n,w,colors,r in vertices:
            stream.write(struct.pack('<6f4B3I',*p,*n,*w,0,*(pack(c,r) for c in colors)))
        for f in triangles:
            stream.write(struct.pack('<3I',*f))
        if not lod:
            preview()
cages.hide_viewport=cages.hide_render=True
for area in bpy.context.screen.areas:
    if area.type=='VIEW_3D':
        area.spaces.active.shading.color_type='VERTEX'
        area.spaces.active.region_3d.view_distance=1.2
        area.spaces.active.region_3d.view_location=(0,0,.2)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(work/'street_cat.blend'),compress=True)

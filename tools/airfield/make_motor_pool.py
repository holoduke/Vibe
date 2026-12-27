"""Blender 5.3 -b --python tools/airfield/make_motor_pool.py from the project root.
Original parked scenery, in metres. Blender +X is east and +Y is north.
"""
import bpy, math, random, os
from math import sin, cos, pi
from mathutils import Vector as V, Matrix as M, noise
from collections import defaultdict
from pathlib import Path

random.seed(375)
noise.seed_set(375)
bpy.ops.wm.read_factory_settings(use_empty=True)
groups=defaultdict(list)
pose=M.Identity(4)
paint='mp_green'
colors={
'mp_green':(.155,.185,.092),'mp_sage':(.235,.248,.16),'mp_shade':(.072,.086,.049),
'mp_edge':(.26,.26,.18),'mp_steel':(.105,.092,.078),'mp_rubber':(.019,.022,.021),
'mp_hub':(.055,.058,.046),'mp_lens':(.053,.133,.16),'mp_white':(.78,.74,.56),
'mp_black':(.009,.013,.012),'mp_canvas':(.29,.215,.116),'mp_red':(.46,.036,.014),
'mp_yellow':(.85,.51,.039),'mp_track':(.082,.069,.061),
'ox_dark':(.082,.031,.013),'ox_mid':(.254,.072,.022),'ox_hot':(.41,.148,.037),
'ox_green':(.089,.206,.184),'ox_dust':(.29,.32,.245),'ox_soot':(.025,.018,.014),
'ox_steel':(.116,.083,.061),'ox_red':(.17,.019,.012)}
X,Y,Z=V((1,0,0)),V((0,1,0)),V((0,0,1))
def tri(m,a,b,c):
    a,b,c=[pose@V(q) for q in (a,b,c)]
    n=(b-a).cross(c-a)
    if n.length<1e-8: return
    groups[m].append((a,b,c,n.normalized()))
def quad(m,a,b,c,d):
    tri(m,a,b,c);tri(m,a,c,d)
def shell(m,loops):
    for a,b in zip(loops,loops[1:]):
        for i in range(len(a)): quad(m,a[i-1],a[i],b[i],b[i-1])
    for loop in (loops[0][::-1],loops[-1]):
        for i in range(2,len(loop)):tri(m,loop[0],loop[i-1],loop[i])
def plate(m,rows):
    def ring(x,y,z,l,w,k):
        return [(x+u,y+v,z) for u,v in ((l-k,w),(-l+k,w),(-l,w-k),(-l,k-w),(k-l,-w),(l-k,-w),(l,k-w),(l,w-k))]
    shell(m,[ring(*r) for r in rows])
def box(m,p,size,rot=0,axis='Y'):
    r=M.Rotation(rot,3,axis);x,y,z=[a*.5 for a in size]
    shell(m,[[V(p)+r@V((i*x,j*y,h)) for i,j in ((1,1),(-1,1),(-1,-1),(1,-1))] for h in (-z,z)])
def cyl(m,p,r,d,ax=Z,n=14,r2=None):
    a=V(ax).normalized()
    u=a.cross(Z if abs(a.z)<.9 else X).normalized()
    v=a.cross(u)
    shell(m,[[V(p)+a*h+(u*cos(i*2*pi/n)+v*sin(i*2*pi/n))*rad for i in range(n)]
             for h,rad in ((-.5*d,r),(.5*d,r if r2 is None else r2))])
def rod(m,a,b,r=.018,n=7):
    a,b=V(a),V(b);cyl(m,(a+b)*.5,r,(a-b).length,b-a,n)
def grip(p,w=.29):
    p=V(p)
    for s in (-1,1):rod('mp_steel',p+s*X*w*.5,p+s*X*w*.5+Z*.075)
    rod('mp_edge',p-X*w*.5+Z*.075,p+X*w*.5+Z*.075)
def hatch(x,y,z,r):
    cyl('mp_shade',(x,y,z),r,.08,Z,18)
    cyl(paint,(x,y,z+.055),r*.92,.065,Z,18)
    grip((x,y,z+.09))
    box('mp_edge',(x-r,y,z+.1),(.09,.22,.07))
def stores(x,y,z):
    cyl('mp_canvas',(x,y,z),.152,.86,X,10)
    for s in (-1,1):
        cyl('mp_shade',(x+s*.28,y,z),.162,.056,X,10)
        cyl('mp_hub',(x+s*.434,y,z),.079,.012,X,10)
def mark(x,y,z,num):
    # Stencilled fleet numbers on both sides.
    for i,c in enumerate(str(num)):
        for j in {'0':'012345','1':'12','2':'01643','3':'01623','4':'5612','5':'05623','6':'056423','7':'012','8':'0123456','9':'501623'}[c]:
            a,b=[(0,1),(1,.5),(1,-.5),(0,-1),(-1,-.5),(-1,.5),(0,0)][int(j)]
            box('mp_white',(x+(-1 if y>0 else 1)*((i-1)*.18+a*.06),y,z+b*.12),(.119 if not a else .024,.008,.024 if not a else .105))
def tracks(s):
    y=s*1.345
    # Continuous segmented shoes around the end wheels.
    for sign in (-1,1):
        for i in range(25):
            x=(i-12)*.212
            box('mp_track',(x,y,.62+sign*.566),(.205,.59,.096))
            if sign<0:box('mp_hub',(x,y,.068),(.09,.62,.074))
        for i in range(10):
            t=pi*((i+.5)/10-.5)+(0 if sign==1 else pi)
            box('mp_track',(sign*2.65+.568*cos(t),y,.62+.568*sin(t)),(.18,.595,.095),pi*.5-t)
    for i in range(8):
        x=(i-3.5)*.753
        z=.616 if i in (0,7) else .467
        r=.475 if i in (0,7) else .369
        cyl('mp_rubber',(x,y,z),r,.445,Y,20)
        cyl('mp_shade',(x,y+s*.23,z),r*.88,.04,Y,18)
        cyl(paint,(x,y+s*.26,z),r*.72,.05,Y,18)
        cyl('mp_hub',(x,y+s*.30,z),.114,.07,Y,12)
        for k in range(6):
            t=k*pi/3
            cyl('mp_edge',(x+.16*cos(t),y+s*.29,z+.16*sin(t)),.026,.024,Y,6)
    box('mp_shade',(0,y,1.255),(6.48,.70,.14))
    for k in range(7):
        x=(k-3)*.894
        box(paint,(x,s*1.68,1.117),(.87,.098,.493),.045 if k==3 else 0)
        box('mp_shade',(x,s*1.735,1.28),(.36,.03,.067))
        for a in (-1,1):cyl('mp_edge',(x+a*.345,s*1.736,1.223),.028,.03,Y,6)
    for x in (-3.15,3.15):box('mp_rubber',(x,y,1.001),(.081,.63,.54),-.12 if x>0 else .12)
def common(s,x,y,z):
    for i in range(2):
        cyl('mp_black',(x,s*y+i*.20*s,z),.102,.1,X,12)
        cyl('mp_white' if not i else 'mp_yellow',(x+.06,s*y+i*.20*s,z),.073,.028,X,12)
    box('mp_shade',(x,s*(y+.1),z+.138),(.24,.57,.046))
    for i in range(3):box('mp_steel',(x+.111,s*(y-.084+i*.19),z),(.025,.022,.24))
def tank(num):
    plate('mp_shade',[(0,0,.32,2.52,1.02,.16),(0,0,.93,3.24,1.13,.14)])
    plate(paint,[(0,0,.90,3.25,1.18,.15),(-.24,0,1.57,2.9,1.47,.31)])
    for s in (-1,1):
        tracks(s); common(s,2.91,.944,1.323)
        box('mp_red',(-3.23,s*1.22,1.30),(.055,.216,.11))
        for k in range(4):box('mp_steel',(-3.153,s*.67,1.12+k*.075),(.17,.6,.038))
    for i in range(13):box('mp_hub',(-2.87+i*.075,0,1.593),(.045,1.75,.038))
    cyl('mp_hub',(0,0,1.603),1.14,.20,Z,24)
    plate(paint,[(-.07,0,1.67,1.81,1.25,.36),(-.05,0,1.98,1.94,1.36,.40),
                 (-.10,0,2.36,1.49,1.05,.34)])
    for s in (-1,1):
        box('mp_shade',(-.69,s*1.29,2.078),(1.01,.22,.395))
        box(paint,(-.69,s*1.302,2.079),(.96,.225,.36))
        mark(-.69,s*1.421,2.07,num)
        for i in range(3):
            box('mp_sage',(.19+i*.398,s*1.238,2.095),(.38,.178,.40),-.115)
        stores(-1.39,s*.91,2.36)
        for i in range(3):grip((-1.02+i*.64,s*1.09,2.286))
    # Sculpted, fixed silhouette for the parked display.
    box('mp_shade',(1.72,0,2.03),(.57,.74,.57))
    for x,r,d,m in ((2,.253,.57,paint),(2.47,.17,.48,'mp_hub'),(3.55,.124,2.13,paint),
                    (3.17,.179,.46,'mp_shade'),(4.76,.152,.39,paint),(4.97,.105,.02,'mp_black')):
        cyl(m,(x,0,2.034),r,d,X,16)
    hatch(-.38,-.51,2.4,.39);hatch(-.35,.49,2.39,.33)
    box('mp_shade',(.65,-.50,2.43),(.36,.41,.19))
    box('mp_lens',(.837,-.50,2.43),(.018,.343,.122))
    rod('mp_hub',(-1.18,.61,2.4),(-1.34,.59,3.69),.012)
    for s in (-1,1):box('mp_white',(2.329,s*.611,1.584),(.48,.114,.036))
def carrier(num):
    plate('mp_shade',[(-.16,0,.49,2.77,.75,.22),(0,0,1.19,3.319,1.27,.20)])
    plate(paint,[(0,0,1.19,3.319,1.27,.20),(-.12,0,1.64,3.26,1.36,.18),
                 (-.58,0,2.22,2.72,1.12,.24)])
    for s in (-1,1):
        for x in (-2.35,-1.045,1.045,2.35):
            y=s*1.25
            cyl('mp_rubber',(x,y,.584),.536,.421,Y,22)
            for i in range(20):
                a=pi*i/10
                box('mp_hub',(x+.548*cos(a),y,.584+.548*sin(a)),(.127,.45,.074),pi*.5-a)
            for m,r,d in [('mp_hub',.361,.215),(paint,.32,.249),('mp_shade',.206,.271),('mp_steel',.116,.31)]:
                cyl(m,(x,y+s*d,.584),r,.065,Y,16)
            for i in range(8):
                t=i*pi/4
                cyl('mp_edge',(x+.245*cos(t),y+s*.298,.584+.245*sin(t)),.023,.04,Y,6)
        for x in (-1.71,1.71):
            box('mp_shade',(x,s*1.282,1.222),(2.65,.54,.128))
            for end in (-1,1): box('mp_rubber',(x+end*1.285,s*1.289,.865),(.062,.47,.696))
        box('mp_hub',(0,s*1.26,.997),(.79,.34,.65))
        box(paint,(0,s*1.43,1.001),(.73,.04,.57))
        for i in range(3):box('mp_edge',(0,s*1.462,.858+.09*i),(.53,.033,.026))
        for i in range(4):
            x=-2.46+i*.84
            box('mp_shade',(x,s*1.31,1.876),(.55,.147,.216))
            box('mp_lens',(x,s*1.39,1.876),(.413,.021,.132))
            grip((x,s*1.11,2.21))
        box(paint,(1.17,s*1.36,1.623),(.92,.07,.409))
        mark(1.17,s*1.4,1.641,num)
        common(s,3.16,.83,1.492)
        for i in range(2):box('mp_red',(-3.384,s*.995,1.323+i*.17),(.041,.15,.121))
        hatch(-1.77,s*.56,2.25,.373)
        stores(-.68,s*.89,2.37)
        rod('mp_steel',(2.30,s*1.02,2.08),(2.13,s*1.58,2.33),.028)
        box('mp_hub',(2.13,s*1.58,2.334),(.085,.179,.28))
    for i in range(3):
        box('mp_black',(2.52,(i-1)*.605,2.01),(.09,.583,.38),.99)
        box('mp_lens',(2.56,(i-1)*.605,2.04),(.082,.492,.304),.99)
    box('mp_hub',(-3.358,0,1.55),(.12,1.58,1.345))
    for s in (-1,1):
        box(paint,(-3.43,s*.382,1.55),(.062,.735,1.28))
        for h in (1.21,1.89):box('mp_edge',(-3.483,s*.691,h),(.086,.203,.076))
    for i in range(8):box('mp_hub',(.14+i*.104,.49,2.256),(.068,.78,.061))
    hatch(1.28,-.48,2.255,.403)
    rod('mp_hub',(-2.78,-.606,2.23),(-2.91,-.61,3.58),.012)
    box('mp_steel',(3.24,0,1.128),(.225,2.25,.195))
    for s in (-1,1):box('mp_white',(3.363,s*.82,1.128),(.028,.168,.162))
def wreck():
    # Reuse the game's coupe, leaving the window apertures, lamps and
    # a torn roof corner open. Corrosion follows a continuous 3D field.
    def bend(q):
        x,y,z=q
        f=max(0.,x-1.28)
        a=max(0.,z-.86)*max(0.,1-abs(x+.26)*.76)
        return V((x-.51*f*f,y+.13*f*f+.11*a,z-.164-.052*x+.052*y
                  -.41*a+.174*sin(7*f)*f+.038*sin(11*y+x*9)*f))
    def skin(a,b,c,depth):
        mid=(a+b+c)/3
        if depth and max((a-b).length,(a-c).length,(b-c).length)>.26:
            h=(a+b)*.5;k=(b+c)*.5;j=(c+a)*.5
            for t in ((a,h,j),(b,k,h),(c,j,k),(h,k,j)):skin(*t,depth-1)
            return
        x,y,z=mid
        # Clip each patch at the paint/rust boundary. Adjacent triangles
        # share the field and the intersection of each edge.
        def corrosion(q):
            return noise.noise(q*2.7)+.42*noise.noise(q*12)+.19*noise.noise(q*29)+.40*(q.z-.84)
        poly=[(bend(q),corrosion(q)) for q in (a,b,c)]
        def clip(source,h,lower):
            out=[]
            for j,(p,v) in enumerate(source):
                q,w=source[j-1]
                if (w<h)!=(v<h):out.append((q.lerp(p,(h-w)/(v-w)),h))
                if (v<h)==lower:out.append((p,v))
            return out
        if z>1.17 or z<.52 or x>1.66:poly=clip(poly,-.52,False)
        for h,m in ((-.29,'ox_dark'),(.01,'ox_mid'),(.094,'ox_hot'),(.135,'ox_dust'),(9.,'ox_green')):
            layer=clip(poly,h,True)
            for i in range(2,len(layer)):tri(m,layer[0][0],layer[i-1][0],layer[i][0])
            poly=clip(poly,h,False)
            if not poly:break
    with open('assets/banger/body.mesh') as f:
        for line in f:
            if not line.startswith('mesh '):continue
            _,m,count=line.split()
            for i in range(int(count)):
                pts=[]
                for _ in range(3):
                    x,y,z=map(float,next(f).split()[:3])
                    pts.append(V((-z,-x,y)))
                if m=='s_glass' or m.startswith('s_seg') or 'lens' in m:continue
                if m in ('s_paint','s_paint_dark','s_primer','s_rust'): skin(*pts,2)
                else:
                    mat='ox_red' if m=='s_light_red' else 'ox_steel' if m in ('s_metal','s_brake') else 'ox_soot'
                    tri(mat,*[bend(q) for q in pts])
    for s in (-1,1):
        for x in (-1.31,1.31):
            y=s*.724
            z=.163+(.05 if x<0 else -.043)
            cyl('ox_dark',(x,y,z),.132,.18,Y,18)
            cyl('ox_mid',(x,y+s*.096,z),.096,.04,Y,14)
            for i in range(5):cyl('ox_steel',(x+.061*cos(i*2*pi/5),y+s*.127,z+.061*sin(i*2*pi/5)),.013,.028,Y,6)
            if x<0 and s==1:
                cyl('ox_steel',(x,y,z),.217,.174,Y,18)
                cyl('ox_dark',(x,y+s*.121,z),.158,.032,Y,18)
        rod('ox_dark',(-.81,s*.778,.171),(.812,s*.778,.11),.034)
    # A rim pitched into the dirt and a detached tyre lying beside the shell.
    for i in range(28):
        t=i*pi/14
        box('ox_soot',(-1.46+.263*cos(t),-1.256+.263*sin(t),.082),(.122,.085,.176),t,'Z')
    cyl('ox_mid',(-1.46,-1.256,.089),.214,.157,Z,20)
    cyl('ox_dark',(-1.46,-1.256,.15),.16,.064,Z,20)
    for i in range(5):
        a=i*2*pi/5
        cyl('ox_soot',(-1.46+.112*cos(a),-1.256+.112*sin(a),.18),.03,.02,Z,8)
    for i in range(14):
        box('ox_mid' if i%2 else 'ox_dark',(random.uniform(1.83,2.435),random.uniform(-.88,.8),.013),
            (random.uniform(.045,.197),random.uniform(.035,.117),.028),random.uniform(0,pi),'Z')
def save(place,name,boxes):
    path=Path('levels/city/places')/place
    with (path/(name+'.mesh')).open('w',newline='\n') as f:
        for m,tris in groups.items():
            f.write(f'mesh {m} {len(tris)}\n')
            for a,b,c,n in tris:
                for p in (a,b,c):
                    f.write('%.4f %.4f %.4f %.3f %.3f %.3f %.3f %.3f\n'%(p.x,p.z,-p.y,n.x,n.z,-n.y,p.x,p.y+p.z))
    with (path/(name+'.col')).open('w',newline='\n') as f:
        for b in boxes:f.write('box '+' '.join('%.3f'%v for v in b)+'\n')
    print(name,sum(map(len,groups.values())),list(groups))
def preview(name,target,eye,span):
    if not os.getenv('POOL_PREVIEW'):return
    scene=bpy.context.scene
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete()
    for m,tris in groups.items():
        mesh=bpy.data.meshes.new(m)
        mesh.from_pydata([q for t in tris for q in t[:3]],[],[(3*i,3*i+1,3*i+2) for i in range(len(tris))])
        obj=bpy.data.objects.new(m,mesh)
        scene.collection.objects.link(obj)
        mat=bpy.data.materials.new(m);mat.diffuse_color=(*colors[m],1)
        mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=mat.diffuse_color
        mesh.materials.append(mat)
    bpy.ops.mesh.primitive_plane_add(size=200,location=(target[0],target[1],0))
    mat=bpy.data.materials.new('floor');mat.diffuse_color=(.19,.18,.16,1)
    mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=mat.diffuse_color
    bpy.context.object.data.materials.append(mat)
    bpy.ops.object.camera_add(location=eye)
    cam=scene.camera=bpy.context.object
    cam.rotation_euler=(V(target)-V(eye)).to_track_quat('-Z','Y').to_euler()
    cam.data.type='ORTHO';cam.data.ortho_scale=span
    bpy.ops.object.light_add(type='SUN',location=(0,0,10))
    bpy.context.object.rotation_euler=(.56,.41,-.35)
    bpy.context.object.data.energy=3
    scene.world=bpy.data.worlds.new('sky');scene.world.color=(.49,.56,.63)
    scene.render.engine='CYCLES';scene.cycles.samples=6;scene.cycles.use_denoising=True
    scene.render.resolution_x=1440;scene.render.resolution_y=900;scene.render.resolution_percentage=100
    scene.render.filepath=str(Path('build/trshot',name+'.png').resolve())
    bpy.ops.render.render(write_still=True)

if __name__ == '__main__':
    boxes=[]
    for i in range(4):
        x,y=-121.0,55.0-7*i
        pose=M.Translation((x,y,.04))
        paint='mp_green' if i in (0,3) else 'mp_sage'
        if i<2:
            tank(214+i)
            boxes.extend([(x-3.23,.04,-y-1.715,x+3.23,1.58,-y+1.715),
                          (x-1.94,1.58,-y-1.29,x+1.725,2.52,-y+1.29),
                          (x+1.725,1.90,-y-.15,x+5.,2.23,-y+.15)])
        else:
            carrier(320+i)
            boxes.extend([(x-3.38,.04,-y-1.455,x+3.31,1.66,-y+1.455),
                          (x-3.25,1.66,-y-1.19,x+2.35,2.32,-y+1.19)])
        for s in (-1,1):
            box('mp_white',(x,y+s*2.35,.061),(8.3,.092,.009))
        box('mp_white',(x-4.1,y,.061),(.095,4.7,.009))
        for s in (-1,1):
            box('mp_yellow',(x-3.66,y+s*1.23,.142),(.25,.79,.19))
            for a in (-1,1): box('mp_black',(x-3.66,y+s*1.23+a*.21,.143),(.255,.13,.195))
    save('airfield','motor_pool',boxes)
    # Preview a pair on adjacent stands.
    preview('motor_pool',(-121,44.5,1),(-107,37,8),27.2)
    groups.clear()
    # Beside the castle road where it reaches the mainland, 7 m from its middle. The ground there is 24.0 m high (the place
    # stands at 22) and falls 4 cm a metre to the east: the wreck leans with it. (Until 2026-12-26 it stood where the lake is.)
    pose=M.Translation((-54.4,-64.4,2.09))@Z.rotation_difference(V((.041,.016,1))).to_matrix().to_4x4()@M.Rotation(1.42,4,'Z')
    wreck()
    save('castle_grounds','rusted_coupe',[(-55.45,1.76,62.35,-53.40,2.75,66.45),(-55.25,2.75,63.3,-53.6,3.13,65.2)])
    preview('rusted_coupe',(-54.4,-64.4,2.45),(-49.9,-68.1,4.34),5.78)

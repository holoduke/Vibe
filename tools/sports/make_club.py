"""West Court. Run headless in Blender. X east, Y north, Z up, origin on the hotel terrace."""
from pathlib import Path
from contextlib import contextmanager
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
OUT = ROOT / 'levels/city/places/sports'
OUT.mkdir(exist_ok=True, parents=True)
cos, sin, pi = math.cos, math.sin, math.pi
records = ['nograss -80 -72 80 72', 'pad -80 -72 80 72 0 0', 'gate 80 0 27']
fine = {}


@contextmanager
def close():
    global G
    old, G = G, fine
    try:
        yield
    finally:
        G = old


def block(m,x,y,z,w,d,h,r=0,solid=False):
    a,b = (x-w/2,y-d/2,z), (x+w/2,y+d/2,z+h)
    if r:
        cbox(m,a,b,r)
    else:
        box(m,a,b)
    if solid:
        BOX(a,b)


def flat(m,x,y,w,d,z=.012,scale=None):
    a,b,c,e = x-w/2,x+w/2,y-d/2,y+d/2
    pts = [(a,c,z),(b,c,z),(b,e,z),(a,e,z)]
    if scale:
        uv = [(p[0]/scale[0],p[1]/scale[1]) for p in pts]
        for t in ((0,1,2),(0,2,3)):
            tri(m,*(pts[i] for i in t),uv=[uv[i] for i in t])
    else:
        quad(m,*pts)


def stripe(x1,y1,x2,y2,width=.1,m='paint',z=.024):
    d = math.hypot(x2-x1,y2-y1)
    dx,dy = (y1-y2)*width/(2*d), (x2-x1)*width/(2*d)
    quad(m,(x1-dx,y1-dy,z),(x2-dx,y2-dy,z),(x2+dx,y2+dy,z),(x1+dx,y1+dy,z))


def border(x,y,w,d,t=.1,m='paint',z=.024):
    for s in (-1,1):
        flat(m,x+s*w/2,y,t,d+t,z)
        flat(m,x,y+s*d/2,w-t,t,z)


def arc(x,y,r,width=.1,start=0,end=TAU,m='paint',z=.025,n=64):
    def p(i,k):
        a = start+(end-start)*i/n
        return (x+cos(a)*(r+k*width/2),y+sin(a)*(r+k*width/2),z)
    for i in range(n):
        quad(m,p(i,-1),p(i,1),p(i+1,1),p(i+1,-1))


def sign(body,x,y,z,size,m='letters',turn=0,limit=99,depth=.014,ground=False):
    # Front faces south at zero degrees. Reuse the evaluated outlines for repeated signs.
    key = body,size,limit,depth
    if key not in glyphs:
        curve = bpy.data.curves.new('Club type','FONT')
        curve.body, curve.align_x, curve.align_y = body, 'CENTER','CENTER'
        curve.size,curve.extrude,curve.resolution_u = size,depth,4
        obj = bpy.data.objects.new('Lettering',curve)
        bpy.context.collection.objects.link(obj)
        bpy.context.view_layer.update()
        k = min(1,limit/max(obj.dimensions.x,.01))
        shape = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        mesh = shape.to_mesh()
        mesh.calc_loop_triangles()
        pts = [(p.co.x*k,-p.co.z,p.co.y) for p in mesh.vertices]
        glyphs[key] = [[pts[i] for i in t.vertices] for t in mesh.loop_triangles]
        shape.to_mesh_clear()
        bpy.data.objects.remove(obj,do_unlink=True)
        bpy.data.curves.remove(curve)
    with at(x,y,z,turn):
        for face in glyphs[key]:
            if ground:
                tri(m,*[(a,c,-b) for a,b,c in face])
            else:
                tri(m,*face)


glyphs = {}


def room(x,y,z,power,night=False):
    a,b,c = W((x,y,z))
    records.append(f'lightin {a:.3f} {c:.3f} {-b:.3f} {power} spot 0 -1 0 37 63'+(' night' if night else ''))


def post(m,x,y,h,r=.05,z=0,n=12):
    tube(m,(x,y,z),(x,y,z+h),r,seg=n)


def bench(x,y,turn=0,l=2.7):
    with at(x,y,0,turn):
        BOX((-l/2,-.33,0),(l/2,.33,.79))
        for s in (-1,1):
            block('iron',s*l*.36,0,0,.105,.56,.395,.016)
            beam('iron',(s*l*.36,.21,.23),(s*l*.36,.36,.91),.06,.06)
        for i in range(5):
            block('honey',0,-.26+.124*i,.403,l,.112,.062,.007)
        for i in range(3):
            block('honey',0,.23+.027*i,.54+i*.128,l,.058,.11,.006)


def planter(x,y,w,d):
    block('limestone',x,y,0,w,d,.46,.045,True)
    block('stone',x,y,.46,w+.1,d+.1,.085,.014)
    block('soil',x,y,.546,w-.36,d-.36,.016)
    records.append(f'planter {x-w/2+.18:.2f} {-y-d/2+.18:.2f} {x+w/2-.18:.2f} {-y+d/2-.18:.2f} .56 out mixed')


def mast(x,y,h,flood=None):
    block('stone',x,y,0,.64,.64,.42,.035,True)
    tube('iron',(x,y,.42),(x,y,h),.17,.085,seg=16)
    BOX((x-.14,y-.14,.42),(x+.14,y+.14,h))
    if flood:
        dx,dy,reach,power = flood
        # Turn both the lighting cone and its louvred mounting towards the pitch.
        with at(x,y,h,math.degrees(math.atan2(dy,dx))-90):
            angle = math.atan2(math.hypot(dx,dy),h)
            normal = Vector((0,sin(angle),-cos(angle)))
            up = Vector((0,cos(angle),sin(angle)))
            block('iron',0,0,-.061,2.52,.184,.174)
            for i in (-1,0,1):
                p = Vector((i*.824,.32,0))
                tube('iron',(p.x,0,0),p,.084)
                beam('steel',p-.47*up,p+.47*up,.771,.169,.018)
                p += normal*.093
                beam('lamp',p-.429*up,p+.429*up,.685,.033,0)
                with close():
                    for j in range(-2,3):
                        q = p+up*(j*.162)+normal*.035
                        block('iron',q.x,q.y,q.z,.693,.062,.024)
            a,b,c = W(Vector((0,.32,0))+normal*.32)
            u,v,w = Wn(normal)
            records.append(f'lightin {a:.3f} {c:.3f} {-b:.3f} {power} spot {u:.4f} {w:.4f} {-v:.4f} 27 64 night reach {reach}')
        return
    block('iron',x,y,h-.05,2.1,.19,.16)
    for i in (-1,0,1):
        block('steel',x+i*.68,y,h-.21,.61,.8,.15,.035)
        block('lamp',x+i*.68,y,h-.24,.54,.71,.036)
    LIGHT((x,y,h-.36))


def mesh_net(x1,x2,z1,z2,y,step,m):
    # Thin, double-sided tapes carry the weave at close range. No alpha-sort or invisible wall.
    for i in range(1,round((x2-x1)/step)):
        x = x1+(x2-x1)*i/round((x2-x1)/step)
        quad2(m,(x-.005,y,z1),(x+.005,y,z1),(x+.005,y,z2),(x-.005,y,z2))
    for j in range(1,round((z2-z1)/step)):
        z = z1+(z2-z1)*j/round((z2-z1)/step)
        quad2(m,(x1,y,z-.005),(x2,y,z-.005),(x2,y,z+.005),(x1,y,z+.005))


def fence(x,y,length,h,angle=0):
    with at(x,y,0,angle):
        BOX((-length/2,-.055,0),(length/2,.055,h))
        count = math.ceil(length/3)
        for i in range(count+1):
            block('iron',length*(i/count-.5),0,0,.075,.075,h+.05)
        for z in (.12,h/2,h):
            block('wire',0,0,z,length,.045,.045)
        with close():
            mesh_net(-length/2,length/2,.12,h,0,.185,'wire')


def goal(width,h,d):
    # The mouth faces the positive Y half of the pitch.
    for s in (-1,1):
        x = s*width/2
        post('paint',x,0,h,.06,n=16)
        BOX((x-.06,-d,0),(x+.06,.06,h))
        for z in (.08,h):
            tube('steel',(x,0,z),(x,-d,z),.033)
        post('steel',x,-d,h,.031)
        with close():
            hung_net('net',(x,0,.04),(0,-d,0),(0,0,h-.04),(s,0,0),belly=.07)
    tube('paint',(-width/2,0,h),(width/2,0,h),.06,seg=16)
    tube('steel',(-width/2,-d,.08),(width/2,-d,.08),.035)
    BOX((-width/2,-d-.035,0),(width/2,-d+.035,h))
    with close():
        # Knotted diamonds: the back bellies out behind the goal, the roof hangs between its rails.
        hung_net('net',(-width/2,-d,.04),(width,0,0),(0,0,h-.04),(0,-1,0),belly=.2)
        hung_net('net',(-width/2,0,h),(width,0,0),(0,-d,0),(0,0,-1),belly=.13)
        for s in (-1,1):
            tube('steel',(s*width/2,-d,h-.05),(s*width/2,-d*.62,h-.01),.016,seg=8)
            block('ink',s*width*.3,-d+.02,.02,.62,.17,.16,.03)
        for i in range(round(width/.4)+1):
            x = -width/2+i*width/round(width/.4)
            tube('ink',(x,-.055,h-.035),(x,-.02,h-.062),.008,seg=5)


def football(small=False):
    w,l = (27,52) if small else (60,96)
    r,p,b,pen,gw = (4,8,17,6,4.2) if small else (9.15,16.5,40.32,11,7.32)
    bands = 12 if small else 16
    flat('edge',0,0,w+4,l+8,.01,(3.4,3.4))
    for i in range(bands):
        flat(('practice' if small else 'stripe') if i%2 else 'turf',0,l*((i+.5)/bands-.5),w,l/bands,.016,(3.4,3.4))
    border(0,0,w,l,.115)
    stripe(-w/2,0,w/2,0,.11)
    arc(0,0,r,.11)
    arc(0,0,.085,.17,n=22)
    for side in (-1,1):
        with at(0,-side*l/2,0,0 if side==1 else 180):
            goal(gw,2.05 if small else 2.44,1.3 if small else 2.06)
            boxes = [(b,p)] if small else [(b,p),(18.32,5.5)]
            for bw,bh in boxes:
                for s in (-1,1):
                    stripe(s*bw/2,0,s*bw/2,bh,.11)
                stripe(-bw/2,bh,bw/2,bh,.11)
            arc(0,pen,.082,.164,n=18)
            a = math.asin((p-pen)/r)
            arc(0,pen,r,.11,a,pi-a,n=32)
            for s in (-1,1):
                x = s*w/2
                arc(x,0,.89,.1,0 if s<0 else pi/2,pi/2 if s<0 else pi,n=12)
                post('paint',x,0,1.58,.018,n=8)
                flag(x,0,1.27,18)
            fence(0,-3.3,17 if small else 32,4 if small else 5.4)
    for s in (-1,1):
        for j in (-1,1):
            if small:
                mast(s*15.35,j*23,8,(-10*s,-11*j,42,1.35))
            else:
                mast(s*31.55,j*45,13.6,(-19*s,-9*j,60,1.55))
                mast(s*31.55,j*13.35,13.6,(-20*s,-2*j,60,1.55))


def tennis(clay):
    flat('aqua',0,0,18,36,.014,(2.3,1.15))
    flat('redclay' if clay else 'lagoon',0,0,10.97,23.77,.019,(2.3,1.15))
    border(0,0,10.97,23.77,.066)
    for s in (-1,1):
        flat('paint',s*4.115,0,.057,23.72,.026)
        flat('paint',0,s*6.4,8.23,.057,.027)
        flat('paint',0,s*11.805,.056,.16,.026)
        fence(0,s*17.98,18,3.68)
        with at(0,s*17.98,0,0 if s==1 else 180):
            windscreen(17.7,.3,2.42,'W E S T   C O U R T')
        # Gaps either side of the umpire position allow access to both halves.
        for j in (-1,1):
            fence(s*8.98,j*10.15,15.7,2.05,90)
        post('iron',s*6.4,0,1.13,.052)
        post('bronze',s*6.4,0,.08,.063,1.04)
    flat('paint',0,0,.056,12.76,.027)
    BOX((-6.46,-.04,0),(6.46,.04,1.02))
    for i in range(16):
        a,b = (i-8)*.8,(i-7)*.8
        u,v = .914+.156*(a/6.4)**2,.914+.156*(b/6.4)**2
        beam('paint',(a,0,u),(b,0,v),.036,.068,0)
        with close():
            mesh_net(a,b,.048,min(u,v),0,.072,'cord')
    block('paint',0,0,.022,.045,.04,.90)
    with close():
        bench(-7.75,-1,90,1.94)
        block('blue',-7.73,1.18,.03,.44,.74,.43,.042,True)
        block('paint',-7.73,1.18,.46,.47,.77,.07,.017)
        for x,y in ((-6.7,-1.34),(-6.48,-1.46),(4.1,-7.3)):
            ball('lemon',(x,y,.052),.034,12,8)
        # Umpire's high chair with handrails and ladder.
        for s in (-1,1):
            for j in (-1,1):
                beam('paint',(7.61+j*.49,s*.39,.02),(7.61+j*.31,s*.31,2.1),.052,.052)
            beam('steel',(7.31,s*.31,2.1),(7.31,s*.31,2.54),.039,.039)
        for i in range(7):
            block('steel',7.12+i*.024,0,.24+i*.265,.12,.72,.035)
        block('blue',7.61,0,2.1,.68,.78,.105,.03)
        block('blue',7.92,0,2.18,.078,.78,.54,.04)
        # The umpire's writing board, foot rest and arms.
        for s in (-1,1):
            beam('honey',(7.36,s*.41,2.42),(7.93,s*.41,2.42),.065,.03)
        beam('honey',(7.38,-.40,2.45),(7.38,.40,2.45),.24,.02)
        block('steel',7.17,0,1.62,.2,.7,.03,.01)
        BOX((7.07,-.44,0),(8.12,.44,2.74))
        parasol(-8.2,-2.9)
        cooler(-7.73,1.3,.53)
        towel('paint',-8.06,-1.35,.9,turn=90)
        bag('blue',-7.62,-3.0,80,.74)
        bag('orange',-7.1,.25,12,.62)
        hopper(6.9,-13.6,15)
        hopper(-6.7,14.2,-25)
        racket(-7.74,-.62,.48,70)
        for i in range(3):
            bottle(('teal','paint','orange')[i],-7.42+.05*i,-.22+.14*i,.0)
        for i,(x,y) in enumerate(((7.8,-15.9),(-3.1,17.2),(2.4,-17.1),(-7.9,9.2),(5.2,16.6),(-5.7,-16.4))):
            ball('lemon',(x,y,.052),.034,12,8)
        # Net winder, and the strap that holds the middle at 0.914 m.
        tube('steel',(-6.47,0,.74),(-6.60,0,.74),.012,seg=8)
        tube('steel',(-6.60,0,.74),(-6.60,.09,.68),.009,seg=8)
        block('steel',0,0,.0,.07,.07,.025,.008)


def save(name):
    print(name, write_mesh(str(OUT/(name+'.mesh'))),'triangles in',len(G),'parts',flush=True)


for script in ('fittings','pavilion','training','grounds','sidelines'):
    path = Path(__file__).with_name(script+'.py')
    exec(compile(path.read_text(encoding='utf8'),str(path),'exec'))

far_view()
save('skyline')
G.clear()
block('pave',0,0,-1.05,160,144,1.05)
with at(-44,12), zone('pitch'):
    football()
with at(-44,-55.5,0,90), zone('training'):
    football(True)
with zone('pitch'):
    sidelines()
court_yard()
walk()
with zone('arena'):
    shell()
    with at(15,-27):
        hardwood()
    with at(24,-32,0,-90), close():
        trolley()
with zone('gym'):
    wing()
save('club')
G = fine
save('equipment')
for x,y,z,a,b,c in BOXES:
    records.append('box %.3f %.3f %.3f %.3f %.3f %.3f'%(x,z,-b,a,c,-y))
for x,y,z,_ in LIGHTS:
    records.append('light %.3f %.3f %.3f'%(x,z,-y))
(OUT/'club.col').write_text('\n'.join(records)+'\n',newline='\n')
print(len(BOXES),'colliders,',len(LIGHTS),'outdoor lights')

# blender -b -t 4 --python tools/harbor/make_harbor.py
# East is X, north is Y, quay top is zero. Keep the shipping channel between the two heads clear.
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
out=ROOT/'assets/places/harbor'
out.mkdir(parents=True,exist_ok=True)

exec((ROOT/'tools/mesh/site_details.py').read_text(encoding='utf8'))
exec((ROOT/'tools/harbor/harbor_kit.py').read_text(encoding='utf8'))
exec((ROOT/'tools/harbor/marea.py').read_text(encoding='utf8'))

# Reclaimed land, with a drive-through freight aisle to the north.
box('pave',(-40,-80,-7),(40,100,0))
for x in (-30,-18,-6,6,18,30):
    box('seam',(x,-80,.002),(x+.024,100,.004))
for i in range(-7,10):
    box('seam',(-40,i*10,.002),(40,i*10+.025,.004))
for x in range(-40,16,6):
    box('ivory',(x,-.08,.009),(x+3,.08,.013))
for y in range(8,94,6):
    box('ivory',(10,y,.01),(10.13,y+3,.014))
for y in range(-72,96,24):
    lamp_mast(36,y)
    if y: lamp_mast(-36,y)

# Paired navigation beacons on battered granite walls. Stone face and coping courses.
def mole(x,y,turn,n):
    with at(x,y,0,turn):
        L=4*n
        solid('rock',(0,-3,-14),(L,3,.34))
        # the boulders along its foot stop a boat too
        for s in (-1,1): BOX((0,min(s*3,s*4.5),-9),(L,max(s*3,s*4.5),-1.2))
        for i in range(n):
            a=4*i
            cbox('pave',(a+.015,-3.18,.34),(a+3.985,3.18,.81),.075)
            for s in (-1,1):
                for j in range(3):
                    z=-3.27+j*1.19
                    b=a+(.9 if j==1 else 0)
                    cbox('rock' if (i+j)%3 else 'slate',(b,s*3-.24,z),(min(L,b+3.97),s*3+.24,z+1.16),.065)
                if i%2==0:
                    blob('slate',(a+1,s*3.4,-2.36),2.3,1.3,1.63,i+31,seg=7,rings=4)
mole(40,97,0,40)
mole(40,-77,0,40)
mole(197,94,-90,16)
mole(197,-74,90,16)
for y,m in ((32,'red'),(-12,'green')):
    tube('slate',(197,y,.8),(197,y,1.6),2,1.75,20)
    for i in range(5):
        tube('ivory' if i%2 else m,(197,y,1.6+1.44*i),(197,y,3.04+1.44*i),1.6-i*.16,1.44-i*.16,20)
    tube('iron',(197,y,8.8),(197,y,9),1.6,1.6,20)
    tube('signal'+m,(197,y,9),(197,y,10.3),.69,.69,16)
    tube('iron',(197,y,10.3),(197,y,10.95),1.07,.05,16)
    BOX((195.6,y-1.4,.8),(198.4,y+1.4,10))
quay_edge()
for y in (-60,-39,-18): pontoon(y)

def container(x,y,z,m,moving=False):
    with at(x,y,z):
        # Profiled steel folded continuously through the printed artwork.
        band={'red':0,'blue':1,'ivory':2,'green':3}[m]
        (box if moving else solid)(m,(-1.165,-6,0),(1.165,6,2.58))
        for s in (-1,1):
            def point(u,z,r):
                return (s*r,s*(u-.5)*11.88,z)
            def uv(u,v):
                return (.01+.98*u,(band+.024+.95*v)/4)
            for j in range(24):
                profile=((0,1.18),(.22,1.18),(.35,1.224),(.86,1.224),(1,1.18))
                for (u,r),(v,t) in zip(profile,profile[1:]):
                    a,b=(j+u)/24,(j+v)/24
                    A,B,C,D=point(a,.09,r),point(b,.09,t),point(b,2.49,t),point(a,2.49,r)
                    tri('cargo',A,B,C,uv=[uv(a,1),uv(b,1),uv(b,0)])
                    tri('cargo',A,C,D,uv=[uv(a,1),uv(b,0),uv(a,0)])
            p=W((0,0,0))
            gear = fine('marea_gear', 60) if ZONE[-1]=='marea' else (at() if moving else fine('boxes%d_%d'%((p.x+60)//24,(p.y+100)//24),60))
            with gear:      # the door gear: close by only
                for u in (-.97,-.24,.24,.97):
                    tube('steel',(u,6.055*s,.09),(u,6.055*s,2.49),.034,seg=8)
                    for h in (.3,1.9,2.3):
                        box('iron',(u-.065,s*6.045-.052,h),(u+.065,s*6.045+.052,h+.066))
                    box('steel',(u-.145,s*6.09-.024,.88),(u+.145,s*6.09+.024,.93))
            for u in (-.56,.56):
                box(m,(u-.545,6*s-.018,.07),(u+.545,6*s+.018,2.51))
                box('ivory',(u-.195,6.027*s-.01,1.53),(u+.195,6.027*s+.01,1.71))
            for h in (.06,2.52):
                box('iron',(s*1.185-.052,-6,h-.06),(s*1.185+.052,6,h+.06))
            for y0 in (-5.95,5.95):
                box(m,(s*1.175-.06,y0-.066,.01),(s*1.175+.06,y0+.066,2.57))
                for z in (0,2.46):
                    box('steel',(s*1.16-.089,y0-.085,z),(s*1.16+.089,y0+.085,z+.12))
paint=['red','green','blue','ivory']
for row in range(3):
    for i in range(5):
        for j in range(1+(row+i)%3):
            container(-9+2.7*row,20+i*13,2.59*j,paint[(3*row+i+j)%4])
# Berth 02: the coaster.
with zone('marea'), at(51,46): coaster()
with zone('marea_gangway'), at(51,46): ship_gangway()
# The gantry crane; its groups trolley, hoist and freight are moved by engine/harbor_crane.h.
crane()
shed()

for i in range(20):
    y=-72+i*3
    box('ivory',(-36,y,.008),(-30,y+.1,.017))
    box('yellow',(-35.6,y+.37,0),(-35.36,y+2.7,.16))
for x in range(-19,32,2):
    box('ivory',(x,5,.008),(x+1,7,.018))
with at(-39,12,0,-90):
    solid('blue',(-6,-.25,0),(6,.25,3.8))
    letters('PORT  SHORESIDE',0,-.31,2.22,1.1)

# Refrigerated trailer on its landing legs at the central dock.
with at(-19.87,47):
    solid('iron',(0,-1.23,.91),(9.98,1.23,1.25))
    solid('ivory',(.05,-1.18,1.25),(9.85,1.18,4.08))
    for s in (-1,1):
        for x in (1,2.12,3.24):
            tube('rubber',(x,.72*s,.51),(x,1.21*s,.51),.51,seg=24)
            tube('steel',(x,1.21*s,.51),(x,1.24*s,.51),.32,seg=18)
            tube('iron',(x,1.24*s,.51),(x,1.28*s,.51),.13)
        solid('steel',(7.1,s*.87-.11,0),(7.35,s*.87+.11,.98))
        for x in range(10):
            box('yellow',(x,-.01+s*1.24,1.01),(x+.74,.01+s*1.24,1.16))
        box('blue',(0,s*1.18-.02,1.98),(9.86,s*1.18+.02,2.94))
    letters('SHORESIDE   COLD   STORAGE',5,-1.22,2.46,.51)
    box('steel',(9.85,-.7,2.27),(10.32,.7,3.95))
    for j in range(10): box('iron',(10.32,-.6,2.4+.14*j),(10.39,.6,2.47+.14*j))
    BOX((.45,-1.2,0),(3.8,1.2,.95))

# South yard. Keep the two marked walkways to the pontoon fingers open.
for bank,centre in enumerate((-11, 3, 21)):
    for row,y in enumerate((-27,-49,-69)):
        for lane in range(3):
            x=centre+(lane-1)*2.84
            for k in range(1+(bank+lane+row*2)%3):
                container(x,y,.01+2.59*k,paint[(3*bank+2*lane+row+k)%len(paint)])
        for side in (-1,1):
            box('yellow',(centre+side*4.6-.06,y-6.4,.009),(centre+side*4.6+.06,y+6.4,.017))
for y in (-18,-39,-60):
    for x in range(-19,39,2):
        box('ivory',(x,y-1.1,.008),(x+.7,y+1.1,.014))
for x in (-19,14,32):
    for y in range(-75,-11,5):
        box('yellow',(x,y,.011),(x+.12,y+2.7,.019))
for y in (-7.7,-79.2):
    for x in range(-19,39,3):
        tube('iron',(x,y,0),(x,y,.76),.094)
        tube('ivory',(x,y,.65),(x,y,.71),.104)
        BOX((x-.1,y-.1,0),(x+.1,y+.1,.75))

# The small craft. Three speedboats lie between the floating fingers at the middle jetty (engine/speedboat.h kBerth): keep the water north of them clear.
# Each boat is a rigid assembly, including its mast, sail cover and fenders.
with zone('alba'): yacht(63,-55.15,'red','ALBA')
with zone('solveig'): yacht(63,-13.15,'blue','SOLVEIG')
# One segment instanced along each of the four simulated mooring lines.
with zone('hawser'): tube('rope', (0,0,0), (0,0,.25), .016, seg=8)
finger_berths(-39)
landing(-60,56.5,69)
landing(-18,56.5,69)
trawler(56,-64.35)

# Electric pallet shuttles in two dedicated lanes. The split between
# chassis and carriage lets the pallet settle before each reversal.
for lane,x in enumerate((2,15)):
    for s in (-1,1):
        a=x+1.65*s
        box('yellow',(a-.06,16,.012),(a+.06,76,.02))
        for y in range(16,77,5):
            solid('yellow',(a-.09,y-.09,0),(a+.09,y+.09,1))
            box('iron',(a-.1,y-.1,.72),(a+.1,y+.1,.87))
        solid('steel',(a-.06,16,.51),(a+.06,76,.64))
    with at(x,20): forklift(lane,('orange','blue')[lane])

# Shallow-draft feeder runs bow first through the breakwater opening.
with zone('feeder'), at(84,10,0,90):
    hull=[(-5,-19),(5,-19),(5,13),(3,17),(0,20),(-3,17),(-5,13)]
    for i,(x,y) in enumerate(hull):
        a,b=hull[i-1]
        quad('red',(a,b,-6),(x,y,-6),(x,y,-3.6),(a,b,-3.6))
        quad('hull',(a,b,-3.6),(x,y,-3.6),(x,y,.9),(a,b,.9))
        tri('deckplate',(0,0,.9),(a,b,.9),(x,y,.9))
        tube('ivory',(a,b,.93),(x,y,.93),.13)
    for x in (-2.62,0,2.62):
        for j,y in enumerate((-4,8)): container(x,y,.91,paint[(int(x)+j)%4],moving=True)
    box('ivory',(-4,-18,.9),(4,-11,5.1))
    box('window',(-4.2,-18.22,5.1),(4.2,-10.78,6.6))
    box('ivory',(-4.5,-18.5,6.6),(4.5,-10.5,6.94))
    tube('iron',(0,-14,6.9),(0,-14,11),.14)
    tube('light',(0,-14,11),(0,-14,11.31),.22)
    for s in (-1,1):
        tube('iron',(s*2.7,-17,6.9),(s*2.7,-17,8.3),.55)
        tube('signalgreen' if s>0 else 'signalred',(s*4,-11,6.95),(s*4,-11,7.3),.19)
    letters('COVE',0,-18.04,3.54,1.05)
# The workplaces on the promenade (x 26 .. 39) and the lanes; the people's places in harbor.nav stand by them.
office(9,87.5,0)
weld_place(30,-28.5,0)
bench_(27.5,66,0)
boat_ashore(30,-49.5)
net_place(29.9,-69.5)
reach_stacker(12,-68.5,0)
yard_tractor(12,-45.5,0)
fuel_quay(36.6,-28)
reefer_tower(-15,14.5)
bin_skip(-16.5,88,0)
for k,(x,y,t) in enumerate(((-17.6,30,0),(-17.6,32.2,4),(-17.5,56.5,0),(-17.6,63,2),(9.5,79.6,90),(28.7,60.0,0),(28.6,62.2,3),(36.8,75.5,0))): goods(x,y,0,t,(0,1,3,0,2,3,1,0)[k]); BOX((x-.6,y-.6,0),(x+.6,y+.6,1.2))
for k,(x,y) in enumerate(((-16.4,36),(-15.8,36.2),(-16.2,36.7),(26.8,-33.2),(27.4,-33.4),(35.6,-31.2))): drum(x,y,0,('blue','orange','green')[k%3]); BOX((x-.3,y-.3,0),(x+.3,y+.3,.9))
with fine('yard',55):
    for p in ((17.4,14),(12.6,14),(4.6,14),(-.6,14),(26.4,-24.2),(26.4,-26.4),(33.8,-24.4)): cone_(*p)
    for i in range(5): pallet_(-17.6,59.6,i*.144,rnd.uniform(-4,4))
    for x,y,t in ((-21.8,34.4,90),(26.2,-44.0,-90),(35.4,-65.6,0)): coil(x+.6,y,0,.34,.02,4,'ropeb')

print(write_mesh(str(out/'harbor.mesh')),'triangles')
main_groups,G=G,FINE
print(write_mesh(str(out/'detail.mesh')),'triangles close by')
with (out/'detail.col').open('w',newline='\n') as f:
    f.write('# detail.mesh (tools/harbor/harbor_kit.py `fine`): zone <name> <x0 y0 z0 x1 y1 z1> <shown within this many metres of the box>\n')
    for name in sorted(SHOW):
        P=[q[0] for g,v in FINE.items() if g.startswith(name+'.') for q in v]
        lo,hi=[min(p[i] for p in P) for i in range(3)],[max(p[i] for p in P) for i in range(3)]
        f.write('zone %s %.3f %.3f %.3f %.3f %.3f %.3f %.0f\n'%(name,lo[0],lo[2],-hi[1],hi[0],hi[2],-lo[1],SHOW[name]))
G=main_groups
per={}
for g,v in G.items(): per[g]=len(v)//3
print('largest',sorted(((n,g) for g,n in per.items()),reverse=True)[:14])
with (out/'harbor.col').open('w',newline='\n') as f:
    f.write('nograss -40.5 -100.5 40.5 80.5\npad -40 -100 40 80 0 0\n')
    for j in range(19):
        f.write('bay -32.9 0 %.2f 1.5708 0\n'%(70.5-j*3))
    for x,y,z,a,b,c in BOXES:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,_ in LIGHTS:
        f.write('light %.3f %.3f %.3f\n'%(x,z,-y))


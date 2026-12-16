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

def lamp(x,y):
    tube('iron',(x,y,0),(x,y,5.25),.11,.056)
    tube('iron',(x,y,0),(x,y,.6),.21,.145)
    tube('light',(x,y,5.16),(x,y,5.42),.21,.35,16)
    tube('iron',(x,y,5.42),(x,y,5.62),.44,.09,16)
    LIGHT((x,y,5))
    BOX((x-.13,y-.13,0),(x+.13,y+.13,5))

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
    lamp(36,y)
    if y: lamp(-36,y)

# Paired navigation beacons on battered granite walls. Stone face and coping courses.
def mole(x,y,turn,n):
    with at(x,y,0,turn):
        L=4*n
        solid('rock',(0,-3,-14),(L,3,.34))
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
# Pontoon fingers with timber decking, fenders and mooring cleats.
for y in (-60,-39,-18):
    solid('iron',(40,y-1.6,-4.8),(87,y+1.6,-.19))
    BOX((40,y-1.6,-.2),(87,y+1.6,0))
    for j in range(94):
        x=40+j*.5
        box('deck',(x,y-1.6,-.2),(x+.493,y+1.6,0))
    for x in range(42,88,7):
        for s in (-1,1):
            a=y+s*1.49
            tube('iron',(x,a,-4),(x,a,.32),.165)
            tube('ivory',(x,a,.32),(x,a,.39),.18)
            tube('iron',(x-.29,a,.2),(x+.29,a,.2),.061)
            tube('rubber',(x,a+s*.24,-2.9),(x,a+s*.24,-.2),.21)
for y in range(1,95,5):
    tube('yellow',(39.2,y,0),(39.2,y,.57),.22,.19)
    tube('iron',(39.2,y,.57),(39.2,y,.68),.3)
    box('rubber',(40,y-.38,-3.4),(40.43,y+.38,-.16))
    box('yellow',(39.67,y,.005),(40,y+2.55,.015))

def container(x,y,z,m,moving=False):
    with at(x,y,z):
        (box if moving else solid)(m,(-1.22,-6,0),(1.22,6,2.58))
        for s in (-1,1):
            for j in range(24):
                a=-5.87+j*.5
                box(m,(s*1.22-.044,a,.13),(s*1.22+.044,a+.16,2.45))
            for u in (-.97,-.24,.24,.97):
                tube('steel',(u,6*s,.08),(u,6*s,2.5),.05,seg=6)
            for h in (.06,2.52):
                box('iron',(s*1.22-.06,-6,h-.06),(s*1.22+.06,6,h+.06))
paint=['red','green','blue','yellow','ivory']
for row in range(3):
    for i in range(5):
        for j in range(1+(row+i)%3):
            container(-9+2.7*row,20+i*13,2.59*j,paint[(3*row+i+j)%5])
# Berth 02. Coaster with a flared bow, painted waterline, wheelhouse, radar and lifelines.
with at(51,46):
    profile=[(-7,-36),(7,-36),(7.7,-30),(7.7,27),(6,34),(3,39),(0,42),(-3,39),(-6,34),(-7.7,27),(-7.7,-30)]
    for h,k,m,r,r1 in [(-6,-1.9,'red',.82,.96),(-1.9,1.9,'blue',.96,1),(1.9,2.2,'ivory',1,1)]:
        for i,(x,y) in enumerate(profile):
            a,b=profile[i-1]
            quad(m,(a*r,b*r,h),(x*r,y*r,h),(x*r1,y*r1,k),(a*r1,b*r1,k))
            if k==2.2: tri('slate',(0,0,k),(a,b,k),(x,y,k))
    BOX((-7.55,-36,-5),(7.55,28,2.2))
    for j in range(3):
        BOX((-6+2*j,28+j*4,-5),(6-2*j,32+j*4,2.2))
    for x in (-7.35,7.35):
        for y in range(-30,28,3):
            tube('ivory',(x,y,2.2),(x,y,3.28),.046,seg=6)
        for z in (2.76,3.25): tube('ivory',(x,-30,z),(x,27,z),.045)
    solid('ivory',(-5,-33,2.2),(5,-24,8))
    solid('iron',(-6.3,-32,8),(6.3,-23,10.5))
    for i in range(10):
        for y in (-32.06,-22.94):
            box('window',(-6.12+i*1.24,y-.09,8.6),(-5+i*1.24,y+.09,10.15))
    for x in (-6.35,6.35):
        for i in range(6):
            box('window',(x-.08,-31.85+1.47*i,8.6),(x+.08,-30.5+1.47*i,10.15))
    box('ivory',(-6.6,-32.3,10.5),(6.6,-22.7,10.85))
    tube('ivory',(0,-27,10.85),(0,-27,17),.25,.1)
    for h in (13,15,16): tube('ivory',(-2,-27,h),(2,-27,h),.085)
    tube('signalred',(0,-27,17),(0,-27,17.4),.16)
    for i in range(4):
        for j in range(3):
            for k in range(1+(i+j)%2):
                container(i*2.7-4.05,j*13-16,2.2+2.59*k,paint[(i+j*2+k)%5])
# Rail-mounted gantry crane with an elevated cab and suspended spreader.
for x in (20,34):
    box('steel',(x-.11,6,.01),(x+.11,90,.105))
    for y in (39,51):
        solid('yellow',(x-.81,y-1.6,0),(x+.81,y+1.6,1.5))
        beam('yellow',(x,y,1.5),(x,45+(y-45)*.57,19),1.2,1.2)
        BOX((x-.65,y-.7,0),(x+.65,y+.7,5))
    beam('yellow',(x,39,6),(x,51,6),.66,.68)
    beam('yellow',(x,41,19),(x,49,19),1,1)
for y in (42,48):
    beam('yellow',(12,y,19),(64,y,19),1.1,1.4)
    for x in range(12,64,4):
        beam('yellow',(x,y,19.5),(x+2,y,21.8),.22,.22)
        beam('yellow',(x+2,y,21.8),(x+4,y,19.5),.22,.22)
    beam('yellow',(12,y,21.8),(64,y,21.8),.45,.45)
    beam('yellow',(34,y,19),(34,y,32),.93,.93)
    for x in (13,50,62):
        tube('iron',(34,y,32),(x,y,22),.085)
    tube('signalred',(34,y,32),(34,y,32.4),.21)
# Separate rigid groups keep the trolley, four winch cables and load aligned.
# The transfer clears the two support frames and lands on the third container.
for j in range(3):
    container(27,43,j*2.59,paint[j])
box('window',(36,34,15.2),(39,37,18.75))
box('yellow',(35.8,33.8,15),(39.2,37.2,15.5))
beam('steel',(37,36,18.6),(37,42,19),.7,.7)
with zone('trolley'):
    box('iron',(44.95,37.5,18),(48.95,48.6,18.7))
    for x in (45.55,48.35):
        for y in (42,48):
            tube('yellow',(x-.4,y,18.52),(x+.4,y,18.52),.52,seg=20)
with zone('hoist'):
    for x in (46,47.9):
        for y in (38,48): tube('iron',(x,y,18),(x,y,10.48),.056)
with zone('freight'):
    container(46.95,43,7.38,'red',moving=True)
    for x in (46,47.9):
        box('yellow',(x-.15,37,9.96),(x+.15,49,10.48))
    for y in (37.2,43,48.8):
        box('yellow',(45.7,y-.18,9.96),(48.2,y+.18,10.48))
        for x in (46,47.9): tube('steel',(x-.18,y,10.29),(x+.18,y,10.29),.23,seg=16)
# Freight shed and three recessed truck doors.
solid('blue',(-34,13,0),(-22,85,8.6))
box('ivory',(-34.5,12.5,8.6),(-21.5,85.5,9))
for i,y in enumerate((24,47,70)):
    with at(-22,y,0,90):
        box('iron',(-4.4,-.17,0),(4.4,.02,6))
        for j in range(18):
            box('steel',(-3.75,-.21,.85+j*.25),(3.75,-.15,1.08+j*.25))
        solid('pave',(-5,-2,0),(5,0,.9))
        box('yellow',(-5,-2.02,.72),(5,-2,.89))
        box('slate',(-5,-3,6.06),(5,0,6.36))
        letters('BAY 0'+str(i+1),0,-.08,7.4,1.09)
        for s in (-1,1): box('yellow',(s*3,-11,.01),(s*3+.12,-2,.02))

# Sea-facing arcade. Open counters and room to walk between the tables.
for i,(title,m) in enumerate(zip(('PORT MARKET','CAFE MARE','TIDE BAR','CHANDLERY'),paint)):
    with at(-9,-16-16*i,0,90):
        solid('ivory',(-7.4,0,0),(7.4,10,6.6))
        box('iron',(-7.6,-.45,6.6),(7.6,10.4,6.91))
        box(m,(-7.35,-.2,3.8),(7.35,0,5.75))
        letters(title,0,-.27,4.76,1.31)
        for j in range(7):
            x=-7+j*2
            box('window',(x,-.15,.45),(x+1.91,.01,3.65))
            box('deck',(x,-.24,.38),(x+.09,0,3.78))
        for j in range(24):
            x=-7.2+j*.6
            cloth=m if j%2 else 'ivory'
            quad2(cloth,(x,0,3.95),(x+.6,0,3.95),(x+.6,-3.3,3.18),(x,-3.3,3.18))
            box(cloth,(x,-3.36,2.95),(x+.6,-3.28,3.2))
        solid('deck',(-4.75,-2.8,0),(4.75,-1.98,1.08))
        cbox('ivory',(-4.92,-2.93,1.08),(4.92,-1.9,1.17))
        for j in range(17):
            x=-4+j*.48
            tube('green',(x,-2.23,1.17),(x,-2.23,1.42),.052)
            tube('green',(x,-2.23,1.42),(x,-2.23,1.53),.025)
        for x in (-6.6,6.6):
            tube('iron',(x,-3.22,0),(x,-3.22,3.2),.08)
            ball('bulb',(x,-2.8,2.74),.16,seg=14)
            if x>0: LIGHT((0,-4,4.7))
        for x in (-4.2,0,4.2):
            for y in (-7,-12):
                tube('iron',(x,y,0),(x,y,.78),.12)
                tube('deck',(x,y,.77),(x,y,.86),.83,seg=20)
                BOX((x-.59,y-.59,0),(x+.59,y+.59,.86))
                for s in (-1,1):
                    a=x+s*1.25
                    cbox(m,(a-.26,y-.27,.43),(a+.26,y+.27,.49))
                    BOX((a-.25,y-.25,0),(a+.25,y+.25,.79))
                    for u in (-.22,.22):
                        for v in (-.22,.22):
                            tube('iron',(a+u,y+v,0),(a+u,y+v,.46),.029,seg=6)
                    box(m,(a+s*.23-.04,y-.26,.49),(a+s*.23+.04,y+.26,.91))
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

# Waterfront paving, wind screens and bollards.
solid('tile',(-20,-79,.001),(39,-8,.075))
for j in range(10):
    y=-73+j*7
    solid('slate',(14,y-.62,.1),(15.55,y+.62,.76))
    for k in range(3):
        blob('leaf',(14.28+.47*k,y,.92),.57,.57,.53,j+k,seg=13,rings=8)
    for x in (8,21):
        tube('iron',(x,y,.1),(x,y,3.8),.05)
    rope('iron',sag((8,y,3.71),(21,y,3.71),.58,12))
    for p in sag((8,y,3.71),(21,y,3.71),.58,12)[1:-1]:
        ball('bulb',p,.062,seg=10,rings=5)
for y in (-7.7,-79.2):
    for x in range(-19,39,3):
        tube('iron',(x,y,0),(x,y,.76),.094)
        tube('ivory',(x,y,.65),(x,y,.71),.104)
        BOX((x-.1,y-.1,0),(x+.1,y+.1,.75))

# Two small moored sailboats. Topsides narrow at the bow and keel.
for y,m in ((-55,'red'),(-34,'blue')):
    with at(63,y,-2.62):
        outline=[(-6,-1.55),(1,-1.78),(4,-1.1),(6.3,0),(4,1.1),(1,1.78),(-6,1.55)]
        for i,(x,a) in enumerate(outline):
            u,b=outline[i-1]
            quad(m,(u*.75,b*.57,-1.4),(x*.75,a*.57,-1.4),(x,a,1.01),(u,b,1.01))
            tri('deck',(0,0,1.01),(u,b,1.01),(x,a,1.01))
            tube('ivory',(u,b,1.04),(x,a,1.04),.064)
            tube('iron',(u,b,1),(u,b,1.56),.031)
            tube('iron',(u,b,1.56),(x,a,1.56),.018)
        solid('ivory',(-3,-1.14,1),(1.6,1.14,1.75))
        BOX((-5.9,-1.52,-1),(4,1.52,1.01))
        for s in (-1,1):
            for x in (-2.4,-1.1,.2): box('window',(x,s*1.14-.03,1.31),(x+.88,s*1.14+.03,1.61))
            tube('iron',(0,s*1.66,1.06),(1,0,12.4),.024)
        tube('ivory',(1,0,1),(1,0,12.6),.105,.056)
        tube('ivory',(1,0,3.23),(-4.3,0,3.23),.084)
        tube('deck',(1,0,3.47),(-4.25,0,3.47),.24,.13)
        for x in (-5.85,6.12): tube('iron',(x,0,1.13),(1,0,12.5),.027)
        for x in (-5,4): rope('deck',sag((x,-1.4,1.22),(x,-3.52,2.85),.26),.036)

# Explicit walkable deck and collision sidecar in game coordinates.
print(write_mesh(str(out/'harbor.mesh')),'triangles')
with (out/'harbor.col').open('w',newline='\n') as f:
    f.write('nograss -40.5 -100.5 40.5 80.5\npad -40 -100 40 80 0 0\n')
    for j in range(19):
        f.write('bay -32.9 0 %.2f 1.5708 0\n'%(70.5-j*3))
    for x,y,z,a,b,c in BOXES:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,_ in LIGHTS:
        f.write('light %.3f %.3f %.3f\n'%(x,z,-y))


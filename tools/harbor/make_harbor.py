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
            for u in (-.97,-.24,.24,.97):
                tube('steel',(u,6.055*s,.09),(u,6.055*s,2.49),.034,seg=8)
                for z in (.3,1.9,2.3):
                    box('iron',(u-.065,s*6.045-.052,z),(u+.065,s*6.045+.052,z+.066))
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
# Berth 02. Coaster with a flared bow, painted waterline, wheelhouse, radar and lifelines.
with at(51,46):
    profile=[(-7,-36),(7,-36),(7.7,-30),(7.7,27),(6,34),(3,39),(0,42),(-3,39),(-6,34),(-7.7,27),(-7.7,-30)]
    for h,k,m,r,r1 in [(-6,-1.9,'red',.82,.96),(-1.9,1.9,'hull',.96,1),(1.9,2.2,'ivory',1,1)]:
        for i,(x,y) in enumerate(profile):
            a,b=profile[i-1]
            quad(m,(a*r,b*r,h),(x*r,y*r,h),(x*r1,y*r1,k),(a*r1,b*r1,k))
            if k==2.2: tri('deckplate',(0,0,k),(a,b,k),(x,y,k))
    BOX((-7.55,-36,-5),(7.55,28,2.2))
    for j in range(3):
        BOX((-6+2*j,28+j*4,-5),(6-2*j,32+j*4,2.2))
    # Reinforced gunwales, draft scales, mooring lines and stern lettering.
    letters('M A R E A',0,-36.055,1.05,1.12)
    letters('SHORESIDE',0,-36.045,.04,.48)
    for side in (-1,1):
        with at(side*7.735,17,.94,90*side):
            letters('M A R E A',0,-.01,0,1.19)
        tube('iron',(side*7.68,-30,1.86),(side*7.68,27,1.86),.114,seg=10)
        for j in range(15):
            h=-1.52+j*.211
            x=side*7.7*(.96+.04*(h+1.9)/3.8)
            box('ivory',(x-.048,-27,h),(x+.048,-26.44-(j%2)*.24,h+.05))
        for y in range(-28,27,4):
            box('iron',(side*7.65-.09,y,1.57),(side*7.65+.09,y+.19,2.18))
        # Two long survival craft in cradles either side of the wheelhouse.
        x=side*5.96
        for y in (-30,-26):
            beam('steel',(side*5,y,6.83),(side*6.92,y,6.84),.16,.19)
            tube('iron',(x,y,5.31),(x,y,6.76),.041)
        blob('rescue',(x,-28,4.93),.88,3.55,.76,42,seg=32,rings=14,rough=.016,bottom=-1)
        blob('ivory',(x,-28,5.51),.64,1.71,.42,17,seg=24,rings=10,rough=.01,bottom=-1)
        for y in (-28.72,-28,-27.28):
            box('window',(x+side*.54-.06,y-.22,5.49),(x+side*.54+.06,y+.22,5.71))
        for y in (-22,-10,5,21):
            tube('steel',(side*6.96,y,2.2),(side*6.96,y,2.62),.146,seg=16)
            tube('iron',(side*6.96,y,2.59),(side*6.96,y,2.7),.226,seg=16)
    for y in (-22,21):
        rope('deck',sag((-6.96,y,2.64),(-11.8,y-6,.64),.8,20),.068)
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
    # Bridge wings, exhaust uptake, twin stacks and working deck.
    for side in (-1,1):
        for h in (8.0,10.76):
            box('deckplate',(side*6.7-.64,-32.8,h),(side*6.7+.64,-22.2,h+.13))
            for y0 in range(-32,-21):
                tube('ivory',(side*7.26,y0,h),(side*7.26,y0,h+1.16),.032)
            for z in (.49,1.12): tube('ivory',(side*7.26,-32,h+z),(side*7.26,-22,h+z),.03)
        for y0 in range(-31,-24):
            for h in (4.1,6.4):
                tube('steel',(side*4.99,y0,h),(side*5.09,y0,h),.33,seg=20)
                tube('window',(side*5.09,y0,h),(side*5.11,y0,h),.256,seg=20)
        for y0 in (-18,-3,14,25):
            for j in range(18):
                def ring(a): return (side*7.45,y0+.36*math.cos(a),3+.36*math.sin(a))
                tube('ivory' if j%5==0 else 'rescue',ring(j*math.tau/18),ring((j+1)*math.tau/18),.092)
        for x in (2.8,4.7):
            tube('steel',(side*x,30,2.24),(side*x,30,3.21),.34,seg=20)
            tube('iron',(side*x,30,3.12),(side*x,30,3.26),.45,seg=20)
        rope('deck',sag((side*2.8,30,3.07),(side*4.7,30,3.07),.13),.082)
        for z in (11,11.58,12.15):
            tube('rescue',(side*3,-30,z),(side*3,-30,z+.55),.66,seg=24)
        tube('iron',(side*3,-30,12.7),(side*3,-30,13.4),.71,seg=24)
        for y0 in range(-20,28,2):
            box('yellow',(side*6.4-.06,y0,2.208),(side*6.4+.06,y0+1.3,2.22))
    for j in range(18):
        tube('steel',(-.4,-27.32,11+j*.31),(.4,-27.32,11+j*.31),.027)
    for x in (-.4,.4): tube('steel',(x,-27.32,10.81),(x,-27.32,16.42),.037)
    for x in (-3.8,3.8):
        ball('ivory',(x,-25,11.73),.71,seg=24,rings=12)
        tube('steel',(x,-25,10.8),(x,-25,11.4),.36,seg=16)
    for i in range(4):
        for j in range(3):
            for k in range(1+(i+j)%2):
                container(i*2.7-4.05,j*13-16,2.2+2.59*k,paint[(i+j*2+k)%4])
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
    with at(x,20):
        with zone('lift'+str(lane)):
            box('yellow',(-.81,-1.34,.34),(.81,1.08,1.05))
            box('iron',(-.74,-1.4,.53),(.74,-1.31,.86))
            box('window',(-.62,-.91,1),(.62,.55,2.25))
            for s in (-1,1):
                for y in (-.88,.51):
                    box('iron',(s*.64-.045,y-.045,.92),(s*.64+.045,y+.045,2.34))
                for y in (-.83,.77):
                    tube('rubber',(s*.61,y,.37),(s*.93,y,.37),.37,seg=22)
                    tube('steel',(s*.93,y,.37),(s*.95,y,.37),.21,seg=18)
                box('steel',(s*.54-.054,1,.12),(s*.54+.054,1.14,2.89))
                box('light',(s*.61,.54,1.91),(s*.78,.62,2.08))
            box('yellow',(-.76,-1,2.26),(.76,.7,2.39))
            tube('signalred',(0,-.8,2.39),(0,-.8,2.58),.097)
        with zone('pallet'+str(lane)):
            for s in (-1,1):
                box('iron',(s*.39-.08,1.07,.08),(s*.39+.08,2.65,.17))
                box('iron',(s*.39-.08,1.08,.12),(s*.39+.08,1.17,.92))
            for j in range(6):
                box('deck',(-.73,1.22+j*.24,.17),(.73,1.43+j*.24,.27))
            box('ivory',(-.68,1.25,.27),(.68,2.6,1.35))
            for s in (-1,1):
                box('blue',(s*.48-.04,1.24,.26),(s*.48+.04,2.61,1.36))

# Shallow-draft feeder runs bow first through the breakwater opening.
with zone('feeder'), at(84,10,0,90):
    hull=[(-5,-19),(5,-19),(5,13),(3,17),(0,20),(-3,17),(-5,13)]
    for i,(x,y) in enumerate(hull):
        a,b=hull[i-1]
        quad('hull',(a,b,-6),(x,y,-6),(x,y,.9),(a,b,.9))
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


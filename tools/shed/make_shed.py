# blender -b -t 4 --python tools/shed/make_shed.py
# THE OLD SHED (2026-12-24, the owner: "on my saved location add a small wooden building. it's in the middle of nowhere. a shed. a bit
# old"): one room of grey boards on a hilltop west of the volcano's foot. Blender X east, Y north (the door), Z above its floor.
# It stands on field stones, so the ground is left alone. Nothing on it is quite straight; the same seed gives the same shed.
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
from math import sin, cos, pi
bpy.ops.wm.read_factory_settings(use_empty=True)
out = ROOT/'assets/places/old_shed'
rng = random.Random(1924)
X, Y = 2.1, 1.6                 # half the floor
EAVE, RIDGE = 2.12, 3.02        # (the ridge runs north to south: the gable is the front)
GREY = ('board','board','board2','board2','board3')
def roof(x): return RIDGE-(RIDGE-EAVE)*abs(x)/X

def board(a, b, w, t, n, m=None, tilt=.012):
    # One weathered board from a to b, w wide, t thick, its face along n, a little off the true.
    a,b,n = Vector(a),Vector(b),Vector(n)
    d = (b-a).normalized(); s = d.cross(n).normalized()
    a += s*rng.uniform(-tilt,tilt)*.4; b += s*rng.uniform(-tilt,tilt)
    a += n*rng.uniform(0,.007); b += n*rng.uniform(0,.012)
    m = m or rng.choice(GREY)
    p = [q+s*u*w*.5+n*v for q in (a,b) for u,v in ((-1,0),(1,0),(1,t),(-1,t))]
    for f in ((0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7),(3,2,1,0),(4,5,6,7)):
        q = [p[i] for i in f]
        c = sum(q,Vector())/4; mid = sum(p,Vector())/8
        if (q[1]-q[0]).cross(q[2]-q[0]).dot(c-mid) < 0: q.reverse()
        quad(m,*q,along=d)
    for q in (a+d*.09,b-d*.09):                                   # rusty nail heads
        for u in (-.28,.28): ball('rust',q+s*u*w+n*(t+.001),.0065,5,3)

def wall(along, at_, n, holes, gone=()):
    # Upright boards with gaps one can look through; the holes are (from, to, bottom, top).
    lo,hi = (-X,X) if along == 0 else (-Y,Y)
    k,u = 0,lo
    while u < hi-.03:
        w = min(rng.uniform(.13,.19),hi-u); c = u+w/2
        top = (roof(c) if along == 0 else EAVE)-.03
        spans = [(-.16+rng.uniform(-.04,.03),top)]
        for h0,h1,z0,z1 in holes:
            if h0 < c < h1: spans = [(spans[0][0],z0),(z1,top)] if z0 > 0 else [(z1,top)]
        if k in gone: spans = [(1.05,top)]
        for z0,z1 in spans:
            if z1-z0 < .08: continue
            p,q = ((c,at_,z0),(c,at_,z1)) if along == 0 else ((at_,c,z0),(at_,c,z1))
            board(p,q,w-rng.uniform(.006,.02),.024,n)
        u += w; k += 1

with zone('shed'):
    # Field stones, sills, floor. The ground falls 70 cm to the back.
    for x in (-X+.1,0,X-.1):
        for y in (-Y+.1,0,Y-.1):
            z = -.15
            while z > -1.25:
                h = rng.uniform(.14,.24)
                blob('stone',(x+rng.uniform(-.04,.04),y+rng.uniform(-.04,.04),z-h*.5),.25,.22,h*.62,rng.randrange(9999),10,6,.2,-.9); z -= h
    for y in (-Y+.07,0,Y-.07): beam('post',(-X,y,-.1),(X,y,-.1),.13,.13)
    u = -X
    while u < X-.02:
        w = min(rng.uniform(.16,.22),X-u)
        board((u+w/2,-Y,-.028),(u+w/2,Y,-.028),w-.008,.026,(0,0,1),rng.choice(('board2','board3','floor')),.004); u += w
    BOX((-X,-Y,-.6),(X,Y,0))
    # The frame.
    for x in (-X+.06,X-.06):
        for y in (-Y+.06,0,Y-.06): beam('post',(x,y,0),(x+rng.uniform(-.012,.012),y,EAVE),.1,.1)
        beam('post',(x,-Y,EAVE-.05),(x,Y,EAVE-.05),.1,.1)
        beam('post',(x,-Y+.1,.12),(x,-.05,1.9),.07,.05)
    for y in (-Y+.06,Y-.06):
        beam('post',(-X,y,EAVE-.05),(X,y,EAVE-.05),.1,.1)
        beam('post',(0,y,EAVE),(0,y,RIDGE-.1),.09,.09)
    beam('post',(-X,0,EAVE-.05),(X,0,EAVE-.05),.1,.1)
    # The walls: the door in the north gable, a window to the east, two boards gone on the west side.
    door = (-1.02,-.06)
    wall(0,Y,(0,1,0),[(door[0],door[1],0,1.93)])
    wall(0,-Y,(0,-1,0),[],gone=(17,))
    wall(1,X,(1,0,0),[(-.42,.42,1.0,1.68)])
    wall(1,-X,(-1,0,0),[],gone=(5,6))
    BOX((-X,-Y-.04,0),(X,-Y+.03,EAVE)); BOX((X-.03,-Y,0),(X+.04,Y,EAVE)); BOX((-X-.04,-Y,0),(-X+.03,Y,EAVE))
    BOX((-X,Y-.03,0),(door[0],Y+.04,EAVE)); BOX((door[1],Y-.03,0),(X,Y+.04,EAVE)); BOX((door[0],Y-.03,1.93),(door[1],Y+.04,2.8))
    for x in door: beam('post',(x,Y+.03,-.12),(x,Y+.03,1.97),.08,.05)
    beam('post',(door[0]-.09,Y+.035,1.97),(door[1]+.09,Y+.035,1.955),.05,.1)
    # The door, half open, hanging in its lower hinge.
    with at(door[0]+.02,Y+.05,.02,62):
        for i in range(6): board((.075+.149*i,0,.03-.004*i),(.075+.149*i,0,1.86-.006*i),.142,.024,(0,1,0))
        for z0,z1 in ((.32,.32),(1.5,1.5)): board((.04,-.022,z0),(.86,-.022,z1),.12,.022,(0,-1,0),'board3')
        board((.08,-.022,.38),(.82,-.022,1.42),.11,.022,(0,-1,0),'board3')
        for z in (.32,1.5): box('rust',(-.02,.026,z-.02),(.34,.032,z+.02))
        tube('rust',(.8,.03,.92),(.8,.075,.92),.01,seg=6); tube('rust',(.8,.075,.86),(.8,.075,1.0),.009,seg=6)
        BOX((0,-.03,0),(.9,.05,1.86))
    # The window: a cross of slats, one pane left whole, one broken, two gone.
    for y in (-.44,.44): beam('paint',(X+.03,y,.95),(X+.03,y,1.73),.06,.05)
    for z in (.98,1.70): beam('paint',(X+.03,-.47,z),(X+.03,.47,z),.06,.055)
    beam('paint',(X+.02,0,1.0),(X+.02,0,1.7),.03,.03); beam('paint',(X+.02,-.42,1.34),(X+.02,.42,1.34),.03,.03)
    quad2('pane',(X+.02,-.41,1.0),(X+.02,-.01,1.0),(X+.02,-.01,1.33),(X+.02,-.41,1.33))
    for t in (((.01,1.0),(.40,1.0),(.35,1.13)),((.01,1.0),(.09,1.09),(.01,1.27)),((-.41,1.68),(-.41,1.45),(-.30,1.68))):
        tri2('pane',*((X+.02,y,z) for y,z in t))
    # Rafters, battens, sheets of rusted iron: one slipped down, one corner lifted by the wind.
    O = .24
    for y in (-Y-.16,-Y+.55,0,Y-.55,Y+.16):
        for s in (-1,1): beam('post',(0,y,RIDGE-.04),(s*(X+O),y,roof(X+O)-.04),.05,.09)
    for s in (-1,1):
        for f in (.12,.5,.9): beam('board3',(s*(X+O)*f,-Y-.2,roof((X+O)*f)+.02),(s*(X+O)*f,Y+.2,roof((X+O)*f)+.02),.07,.03)
        L = Vector((s*(X+O+.06),0,roof(X+O+.06)-RIDGE)); run = L.normalized(); up = Vector((-run.z*s*s,0,abs(run.x))) if s > 0 else Vector((run.z,0,abs(run.x)))
        N = 5; w = 2*(Y+.26)/N
        for i in range(N):
            m = rng.choice(('iron','iron','rusty','rusty2')); y0 = -Y-.26+w*i
            slip = .17 if (s,i) == (1,3) else rng.uniform(-.015,.03); lift = .16 if (s,i) == (-1,4) else 0
            A = Vector((0,y0,RIDGE+.055+.008*(i%2)))+run*slip; n = 28
            row = lambda q,b: [A+run*(L.length*q)+Vector((0,(w+.05)*j/n,0))+up*(.011*cos(j/n*TAU*7)+b*(j/n)**2) for j in range(n+1)]
            rows = [row(q,lift*max(q-.6,0)*2.5) for q in (0,.35,.7,1)]
            for r0,r1 in zip(rows,rows[1:]):
                for j in range(n): quad2(m,r0[j],r0[j+1],r1[j+1],r1[j],along=run)
    for i in range(12):                                        # the ridge cap
        a,b = -Y-.28+i*(2*Y+.56)/12,-Y-.28+(i+1)*(2*Y+.56)/12
        for s in (-1,1): quad2('rusty',(0,a,RIDGE+.1),(0,b,RIDGE+.1),(s*.19,b,RIDGE+.022),(s*.19,a,RIDGE+.022))
    for k in range(4):
        BOX((-X-O+k*.6,-Y-.26,roof(X+O-k*.6)-.02),(-X-O+(k+1)*.6,Y+.26,roof(X+O-(k+1)*.6)+.06)); BOX((X+O-(k+1)*.6,-Y-.26,roof(X+O-k*.6)-.02),(X+O-k*.6,Y+.26,roof(X+O-(k+1)*.6)+.06))
    # A step at the door: two planks on stones.
    for dx in (-.32,.32): blob('stone',(-.54+dx,Y+.32,-.36),.2,.2,.24,int(90+dx*10),10,6,.2,-.9)
    for i in range(2): board((-1.0,Y+.21+.2*i,-.15),(-.08,Y+.2+.2*i,-.152),.19,.035,(0,0,1),'board3')
    BOX((-1.0,Y+.1,-.7),(-.08,Y+.52,-.115))
with zone('d120_things'):
    # Inside: a bench under the window with what was left on it, shelves, tools on the wall, a lantern.
    for i in range(3): board((X-.62+.2*i,-1.45,.84),(X-.62+.2*i,.95,.84),.19,.035,(0,0,1),'floor')
    for y in (-1.38,.88):
        for x in (X-.66,X-.14): beam('post',(x,y,0),(x,y,.84),.07,.07)
        beam('post',(X-.66,y,.3),(X-.14,y,.3),.05,.05)
    BOX((X-.74,-1.47,0),(X-.05,.97,.875))
    with at(X-.42,-.95,.875,14):                                 # a vice
        cbox('iron_old',(-.09,-.07,0),(.09,.07,.05),.01); cbox('iron_old',(-.06,-.05,.05),(.06,.05,.15),.012)
        cbox('iron_old',(-.15,-.045,.06),(-.08,.045,.16),.01); tube('iron_old',(-.24,0,.1),(-.1,0,.1),.012,seg=8); tube('iron_old',(-.24,-.08,.1),(-.24,.08,.1),.006,seg=6)
    for x,y,r,h,m in ((X-.25,.62,.05,.13,'rusty'),(X-.2,.48,.042,.1,'paint'),(X-.33,.52,.038,.12,'rusty2')): tube(m,(x,y,.875),(x,y,.875+h),r,seg=16); tube('dark',(x,y,.876+h),(x,y,.878+h),r*.9,seg=16)
    lathe('glass',(X-.2,.15,.875),[(.035,0),(.036,.13),(.014,.18),(.014,.23)],12)
    board((X-.55,-.35,.892),(X-.3,.1,.892),.05,.02,(0,0,1),'floor')
    for z in (1.0,1.45):                                         # shelves on the back wall
        board((-1.5,-Y+.17,z),(.35,-Y+.17,z-.015),.24,.025,(0,0,1),'board2')
        for x in (-1.4,.2): beam('post',(x,-Y+.05,z-.18),(x,-Y+.26,z-.02),.03,.03)
        for i in range(6):
            x = -1.35+i*.27+rng.uniform(-.05,.05); m = rng.choice(('rusty','paint','rusty2','glass','clay')); h = rng.uniform(.09,.19)
            if rng.random() < .8: tube(m,(x,-Y+.17,z+.026),(x,-Y+.17,z+.026+h),rng.uniform(.035,.06),seg=14)
    for x,h,kind in ((-1.55,1.5,0),(-1.3,1.45,1),(-1.05,1.42,2)):       # a spade, a fork, a rake leaning by the west wall
        y0 = x+1.2; a = Vector((-X+.42,y0,.03)); b = Vector((-X+.09,y0+.05,h)); d = (a-b).normalized(); s = Vector((0,1,0))
        tube('handle',a-d*.28,b,.016,.015,8)
        if kind == 0: quad2('iron_old',a-d*.28+s*.1,a-d*.28-s*.1,a-s*.085,a+s*.085)
        elif kind == 1:
            for j in (-.09,-.03,.03,.09): tube('iron_old',a-d*.27+s*j,a+s*j,.006,seg=5)
            tube('iron_old',a-d*.27-s*.09,a-d*.27+s*.09,.009,seg=6)
        else:
            tube('iron_old',a-d*.25-s*.19,a-d*.25+s*.19,.01,seg=6)
            for j in range(9): tube('iron_old',a-d*.25+s*(-.18+j*.045),a-d*.25+s*(-.18+j*.045)+Vector((.06,0,-.02)),.004,seg=4)
    # A coil of rope and a saw on the wall.
    rope('rope',[(-X+.05+.012*(i%3),.95+.17*cos(i*TAU/16),1.45+.2*sin(i*TAU/16)) for i in range(65)],.011,6)
    with at(.95,-Y+.045,1.75): quad2('iron_old',(-.3,0,-.02),(.28,0,-.06),(.28,0,.05),(-.3,0,.02)); cbox('handle',(.26,-.012,-.09),(.38,.012,.08),.01)
    cbox('board2',(-1.7,-1.35,0),(-1.05,-.85,.42),.008); BOX((-1.7,-1.35,0),(-1.05,-.85,.42))      # a chest
    for z in (.1,.32): box('rust',(-1.71,-1.36,z),(-1.04,-.84,z+.03))
    with at(-.15,0,1.72):                                        # the lantern on the tie beam
        tube('rust',(0,0,.0),(0,0,.32),.004,seg=5); tube('iron_old',(0,0,-.24),(0,0,-.2),.075,.06,14); tube('iron_old',(0,0,-.05),(0,0,.0),.055,.03,14)
        tube('lamp',(0,0,-.19),(0,0,-.07),.034,.022,12)
        for i in range(4): tube('iron_old',(.062*cos(i*pi/2),.062*sin(i*pi/2),-.2),(.05*cos(i*pi/2),.05*sin(i*pi/2),-.04),.004,seg=4)
        LIGHT((0,0,-.13),.55)
    # Outside: firewood under the eave, a chopping block with its axe, a rain barrel, a wheel, fallen boards.
    for row in range(6):
        for i in range(12-(row%2)):
            r = rng.uniform(.045,.068); y = -1.3+.125*i+.06*(row%2); z = -.62+.115*row; x = X+.08+rng.uniform(0,.05)
            tube('bark',(x,y,z),(x+.42,y+rng.uniform(-.01,.01),z),r,seg=8,caps=False); tube('endgrain',(x+.419,y,z),(x+.424,y,z),r,seg=8)
    BOX((X+.05,-1.4,-1),(X+.55,.15,.08))
    with at(1.35,Y+1.35,-.42):
        tube('bark',(0,0,-.35),(0,0,.34),.23,.21,16,caps=False); tube('endgrain',(0,0,.335),(0,0,.342),.21,seg=16); BOX((-.2,-.2,-.35),(.2,.2,.34))
        tube('handle',(.0,.02,.47),(.42,.3,.72),.016,.014,8)
        with at(0,0,.33,34): quad2('iron_old',(-.05,-.012,0),(.06,-.012,.02),(.055,.0,.19),(-.03,.0,.2)); quad2('iron_old',(-.05,.012,0),(.06,.012,.02),(.055,.0,.19),(-.03,.0,.2))
        for i in range(16):
            a = rng.uniform(0,TAU); q = rng.uniform(.3,.9); board((q*cos(a),q*sin(a),.015),(q*cos(a)+rng.uniform(-.14,.14),q*sin(a)+rng.uniform(-.14,.14),.02),.045,.012,(0,0,1),'endgrain')
    with at(-X-.36,Y-.42,.12):
        prof = [(.24,-.4),(.27,-.1),(.29,.2),(.27,.5),(.25,.68)]
        lathe('board3',(0,0,0),prof,20,cap0=True,cap1=False); tube('water',(0,0,.585),(0,0,.59),.255,seg=20)
        for z,r in ((-.02,.284),(.42,.283)): tube('rust',(0,0,z),(0,0,z+.05),r,seg=20,caps=False)
        BOX((-.26,-.26,-.4),(.26,.26,.66))
    with at(-X-.12,-.55,-.18):                                   # an old cart wheel against the wall
        c = Vector((0,0,0)); T = lambda a,r: Vector((-.05-.12*sin(a)*r,cos(a)*r,sin(a)*r))
        rope('board3',[T(i*TAU/28,.46) for i in range(29)],.032,6); rope('rust',[T(i*TAU/28,.5) for i in range(29)],.012,5)
        for i in range(10): tube('board3',T(i*TAU/10,.06),T(i*TAU/10,.45),.018,.014,6)
        tube('board3',(-.14,0,0),(.04,0,0),.075,seg=12)
    for a,b in (((-1.0,-Y-.5,-.86),(.6,-Y-.9,-.88)),((-.2,-Y-.35,-.84),(1.3,-Y-.62,-.86))): board(a,b,.16,.025,(0,0,1))
print('old_shed',write_mesh(str(out/'old_shed.mesh')),'triangles')
with (out/'old_shed.col').open('w',newline='\n') as f:
    f.write('# Written by tools/shed/make_shed.py.\nnograss -2.3 -1.8 2.3 1.8\n')
    for x,y,z,a,b,c in BOXES: f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,k in LIGHTS: f.write('lightin %.3f %.3f %.3f %.2f\n'%(x,z,-y,k))
print(len(BOXES),'boxes')

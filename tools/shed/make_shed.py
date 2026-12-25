# python tools/shed/sheet.py ; blender -b -t 4 --python tools/shed/make_shed.py
# THE OLD CABIN (2026-12-24, the owner: "on my saved location add a small wooden building ... a shed. a bit old", then "further improve
# quality and lighting of the cabin. make it super detailed. also make high quality objects inside"): one room of grey boards on a
# hilltop west of the volcano's foot, and what the one who lived in it left behind. Blender X east, Y north (the door), Z above its
# floor. It stands on field stones, so the ground is left alone. The same seed gives the same cabin. Shapes: cabin_kit.py.
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'tools/mesh'),str(ROOT/'tools/shed')]
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/shed/cabin_kit.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
out = ROOT/'assets/places/old_shed'
rng = random.Random(1924)
X, Y = 2.1, 1.6                 # half the floor
EAVE, RIDGE = 2.12, 3.02        # (the ridge runs north to south: the gable is the front)
GREY = ('board','board','board2','board2','board3')
SLOPE = (RIDGE-EAVE)/X
def roof(x): return RIDGE-SLOPE*abs(x)
FOOT, STEP = .09, .92           # a nailed board's nails (shaders/cabin_finish.glsl draws their stain): from its foot, and up it
NAILS = []

def wallboard(p, q, w, n, g, cut=(0,0,0)):
    p,q,n = Vector(p),Vector(q),Vector(n)
    plank(p,q,w,.024,n,g,'in_board',nailed=True,seg=6,bow=.004,cup=.002,foot=.010,tip=.002,rough=.0012,cut=cut)
    L = (q-p).length; s = (q-p).normalized().cross(n); d = FOOT
    while d < L-.02:
        for v in (-.045,.045):
            if abs(v) < w/2-.012: NAILS.append((p+(q-p).normalized()*d+s*v+n*.0255,n))
        d += STEP

def wall(along, at_, n, holes, broken={}):
    # Upright boards; the light comes in between them. holes: (from, to, bottom, top); broken: a board's number -> where its stump begins.
    lo,hi = (-X,X) if along == 0 else (-Y,Y); k,u = 0,lo
    while u < hi-.03:
        w = min(rng.uniform(.125,.185),hi-u); c = u+w/2; top = roof(c)-.004 if along == 0 else EAVE-.03
        spans = [(-.16+rng.uniform(-.02,.02),top)]
        for h0,h1,z0,z1 in holes:
            if h0 < c < h1: spans = [(spans[0][0],z0),(z1,top)] if z0 > 0 else [(z1,top)]
        if k in broken: spans = [(broken[k],top)]
        for z0,z1 in spans:
            if z1-z0 < .08: continue
            p,q = ((c,at_,z0),(c,at_,z1)) if along == 0 else ((at_,c,z0),(at_,c,z1))
            wallboard(p,q,w-rng.uniform(.001,.0065),n,rng.choice(GREY),[(roof(c-k_*n[1]*w/2)-roof(c)) if along == 0 and z1 == top else 0 for k_ in (-1,0,1)])
        u += w; k += 1

with zone('shed'):
    # Field stones, sills, floor. The ground falls 70 cm to the back.
    for x in (-X+.1,-.7,.7,X-.1):
        for y in (-Y+.1,0,Y-.1):
            z = -.15
            while z > -1.25:
                h = rng.uniform(.13,.22); blob('stone',(x+rng.uniform(-.04,.04),y+rng.uniform(-.04,.04),z-h*.5),.25,.22,h*.62,rng.randrange(9999),14,9,.24,-.9); z -= h
    for y in (-Y+.07,0,Y-.07): timber((-X,y,-.1),(X,y,-.1),.13,.13)
    for x in (-X+.07,X-.07): timber((x,-Y,-.1),(x,Y,-.1),.12,.12)
    u = -X
    while u < X-.02:
        w = min(rng.uniform(.15,.21),X-u); plank((u+w/2,-Y,-.026),(u+w/2,Y,-.026),w-.005,.026,(0,0,1),'floor',nailed=True,seg=6,bow=.0015,cup=.0014); u += w
    BOX((-X,-Y,-.6),(X,Y,0))
    # The frame: posts, plates, braces, the girts the boards are nailed to.
    for x in (-X+.06,X-.06):
        for y in (-Y+.06,0,Y-.06):
            if not (x > 0 and y == 0): timber((x,y,0),(x+rng.uniform(-.008,.008),y,EAVE-.1),.1,.1)
        timber((x,-Y,EAVE-.05),(x,Y,EAVE-.05),.1,.1)
        for a,b in ((-Y+.11,-Y+.55),(Y-.11,Y-.55)): timber((x,a,1.50),(x,b,EAVE-.10),.07,.06)
    for y in (-Y+.06,Y-.06):
        timber((-X,y,EAVE-.05),(X,y,EAVE-.05),.1,.1); timber((0,y,EAVE),(0,y,RIDGE-.1),.09,.09)
    timber((-X,0,EAVE-.05),(X,0,EAVE-.05),.1,.1)
    for z in (.85,1.77):
        for x in (-X+.03,X-.03):
            for a,b in ((-Y+.11,-.05),(.05,Y-.11)): timber((x,a,z),(x,b,z),.05,.06)
        timber((-X+.11,-Y+.03,z),(X-.11,-Y+.03,z),.05,.06)
        for a,b in ((-X+.11,-1.06),(-.02,X-.11)): timber((a,Y-.03,z),(b,Y-.03,z),.05,.06)
    # The walls: the door in the north gable, a window to the east, a board broken off in the west.
    door = (-1.02,-.06)
    wall(0,Y,(0,1,0),[(door[0],door[1],0,1.93)]); wall(0,-Y,(0,-1,0),[]); wall(1,X,(1,0,0),[(-.42,.42,1.0,1.68)]); wall(1,-X,(-1,0,0),[],{4: .47})
    BOX((-X,-Y-.04,0),(X,-Y+.03,EAVE)); BOX((X-.03,-Y,0),(X+.04,Y,EAVE)); BOX((-X-.04,-Y,0),(-X+.03,Y,EAVE))
    BOX((-X,Y-.03,0),(door[0],Y+.04,EAVE)); BOX((door[1],Y-.03,0),(X,Y+.04,EAVE)); BOX((door[0],Y-.03,1.93),(door[1],Y+.04,2.8))
    for x in (-X-.012,X+.012):                                    # corner boards
        for y,ny in ((-Y-.02,-1),(Y+.02,1)): wallboard((x,y,-.15),(x,y,EAVE-.02 if ny > 0 else EAVE-.03),.11,(0,ny,0),'board2')
    for x in door: timber((x,Y+.03,-.12),(x,Y+.03,1.97),.055,.08)
    timber((door[0]-.09,Y+.035,1.97),(door[1]+.09,Y+.035,1.955),.05,.1)
    plank((door[0]-.02,Y-.02,.0),(door[1]+.02,Y-.02,.0),.13,.022,(0,0,1),'floor')      # the threshold, worn
    # The door, wide open (half open, 62 degrees, it left 47 cm of the doorway and nobody could go in: 2026-12-24), hanging a little in its lower hinge: strap hinges, a latch, a turned pull, a ledge and a brace.
    with at(door[0]+.01,Y+.05,.02,112):
        for i in range(6): plank((.075+.149*i,0,.03-.004*i),(.075+.149*i,0,1.86-.006*i),.144,.024,(0,1,0),rng.choice(GREY),'in_board',nailed=False,seg=6,bow=.003,foot=.008)
        for z in (.30,1.50): plank((.03,-.024,z),(.87,-.024,z-.004),.125,.024,(0,-1,0),'in_board',seg=4)
        plank((.10,-.024,.37),(.80,-.024,1.42),.11,.024,(0,-1,0),'in_board',seg=4)
        for z in (.30,1.50):
            with fr((0,.028,z)): plate_tool('iron_old',[(-.03,-.022),(.10,-.024),(.36,-.012),(.40,-.024),(.43,0),(.40,.024),(.36,.012),(.10,.024),(-.03,.022)],.006)
            hose('iron_old',[(-.03,.034,z-.045),(-.03,.034,z+.045)],.011,10); [nailhead((q,.031,z),(0,1,0),.008) for q in (.05,.17,.29)]
        hose('handle',[(.80,.028,.80),(.80,.062,.82),(.80,.074,.90),(.80,.062,.98),(.80,.028,1.0)],[.013,.012,.013,.012,.013],10)
        hose('iron_old',[(.76,-.030,.93),(.90,-.030,.93),(.93,-.030,.925)],.0065,8); hose('iron_old',[(.80,-.050,.93),(.80,-.026,.93)],.012,10)
        for z in (.33,.27,1.53,1.47): [nailhead((q,-.049,z),(0,-1,0)) for q in (.11,.26,.41,.56,.70,.84)]
        BOX((0,-.05,0),(.9,.05,1.86))
    # The window: one pane whole and dirty, one cracked, one broken, one gone and half boarded.
    for y in (-.445,.445): timber((X+.03,y,.95),(X+.03,y,1.73),.05,.07)
    timber((X+.03,-.47,1.70),(X+.03,.47,1.70),.055,.07); plank((X+.03,-.50,.965),(X+.03,.50,.965),.13,.028,(.12,0,1),'paint')
    plank((X-.05,-.49,.985),(X-.05,.49,.985),.13,.022,(0,0,1),'in_board')
    timber((X+.02,0,.99),(X+.02,0,1.68),.03,.034,'paint'); timber((X+.02,-.42,1.34),(X+.02,.42,1.34),.03,.034,'paint')
    for a in (-.42,.42): timber((X+.02,a,.99),(X+.02,a,1.68),.03,.034,'paint')
    for z in (1.0,1.668): timber((X+.02,-.42,z),(X+.02,.42,z),.03,.034,'paint')
    quad2('pane',(X+.02,-.41,1.01),(X+.02,-.01,1.01),(X+.02,-.01,1.33),(X+.02,-.41,1.33)); quad2('pane',(X+.02,.01,1.35),(X+.02,.41,1.35),(X+.02,.41,1.66),(X+.02,.01,1.66))
    for t in (((.01,1.01),(.40,1.01),(.35,1.13)),((.01,1.01),(.12,1.10),(.03,1.20),(.01,1.27)),((.40,1.01),(.41,1.33),(.37,1.22)),((-.41,1.66),(-.41,1.42),(-.36,1.50),(-.27,1.66)),((-.01,1.66),(-.12,1.66),(-.01,1.49))):
        for i in range(1,len(t)-1): tri2('pane',*((X+.02,y,z) for y,z in (t[0],t[i],t[i+1])))
    # Rafters, battens, sheets of rusted iron: one slipped down, one corner lifted by the wind; the stove's pipe through them.
    O = .24; PX,PY = .78,-1.24
    for y in (-Y-.16,-Y+.55,0,Y-.55,Y+.16):
        for s in (-1,1): timber((0,y,RIDGE-.045),(s*(X+O),y,roof(X+O)-.045),.05,.09,'post' if abs(y) < Y else 'board3')
    timber((0,-Y-.2,RIDGE-.05),(0,Y+.2,RIDGE-.05),.035,.12)
    for s in (-1,1):
        n = V(s*SLOPE,0,1).normalized()
        for f in (.10,.32,.54,.76,.96): plank((s*(X+O)*f,-Y-.2,roof((X+O)*f)+.004),(s*(X+O)*f,Y+.2,roof((X+O)*f)+.004),.08,.026,n,'in_board',seg=5)
        for y in (-Y-.20,Y+.20): plank((s*.02,y,roof(0)-.055),(s*(X+O+.02),y,roof(X+O+.02)-.055),.13,.022,(0,1 if y > 0 else -1,0),'board2')      # barge boards
        run = V(s,0,-SLOPE); L = (X+O+.06)*run.length; run.normalize(); N = 5; w = 2*(Y+.26)/N; m = 60
        for i in range(N):
            y0 = -Y-.26+w*i; slip = .17 if (s,i) == (1,3) else rng.uniform(-.015,.03); lift = .17 if (s,i) == (-1,4) else 0; q0 = 0 if slip < .1 else -.0
            A = V(0,y0,RIDGE+.047+.007*(i%2))+run*slip; ph = rng.uniform(0,.4); dents = [(rng.uniform(.1,.95),rng.uniform(.1,.9),rng.uniform(.004,.013)) for _ in range(5)]
            def pt(q,t):
                h = .0105*cos(t*TAU*8+ph)+lift*max(q-.55,0)*2.2*t*t*t
                for a,b,c in dents: h -= c*exp(-((q-a)**2)*220-((t-b)**2)*60)
                return A+run*(L*q)+V(0,(w+.055)*t,0)+n*h
            P = [[pt(q,j/m) for j in range(m+1)] for q in (0,.08,.18,.30,.42,.54,.66,.76,.85,.93,1)]
            g = rng.choice(('iron','iron','iron2','rusty')); grid(g,P,down=True)
            back = [[p-n*.0012 for p in r] for r in P]; grid('iron_in',[r[::-1] for r in back],down=True)
            for f in (.10,.32,.54,.76,.96):
                for t in (.03,.28,.53,.78): p = pt(f*(X+O)*hypot(1,SLOPE)/L,t); NAILS.append((p+n*.003,n))
    capr = [(-.21,-.052),(-.12,-.012),(-.03,.030),(0,.040),(.03,.030),(.12,-.012),(.21,-.052)]
    for i in range(3):                                         # the ridge cap in three lengths
        a,b = -Y-.29+i*(2*Y+.58)/3,-Y-.29+(i+1)*(2*Y+.58)/3+.04
        grid('rusty',[[(x,lerp(a,b,t),RIDGE+.075+z+.004*i+.006*sin(9*t+i)) for x,z in capr] for t in (0,.2,.4,.6,.8,1)],two=True)
    for x,z0 in ((PX,0),):                                     # the pipe outside: flashing, a collar, its cap on three legs
        z = roof(PX)
        with fr((PX,PY,z+.03),ry=math.degrees(math.atan(SLOPE))): block('iron2',(-.19,-.19,.014),(.19,.19,.020))
        with fr((PX,PY,z)): turn('iron_old',[(.105,.0),(.085,.10),(.066,.13)],22,caps=False); turn('rusty',[(.060,-.10),(.060,.55),(.063,.555),(.063,.57),(.050,.57)],22,caps=False); turn('rusty',[(.12,.63),(.125,.635),(.06,.68),(0,.70)],22)
        for a in range(3): hose('iron_old',[(PX+.058*cos(a*TAU/3),PY+.058*sin(a*TAU/3),z+.5),(PX+.075*cos(a*TAU/3),PY+.075*sin(a*TAU/3),z+.64)],.004,5)
    for k in range(4):
        BOX((-X-O+k*.6,-Y-.26,roof(X+O-k*.6)-.02),(-X-O+(k+1)*.6,Y+.26,roof(X+O-(k+1)*.6)+.06)); BOX((X+O-(k+1)*.6,-Y-.26,roof(X+O-k*.6)-.02),(X+O-k*.6,Y+.26,roof(X+O-(k+1)*.6)+.06))
    # A step at the door: two planks on stones. Antlers over the door.
    for dx in (-.32,.32): blob('stone',(-.54+dx,Y+.32,-.36),.2,.2,.24,int(90+dx*10),14,9,.24,-.9)
    for i in range(2): plank((-1.0,Y+.21+.2*i,-.15),(-.08,Y+.2+.2*i,-.152),.19,.035,(0,0,1),'board3',cup=.004)
    BOX((-1.0,Y+.1,-.7),(-.08,Y+.52,-.115))
    with fr((-.54,Y+.045,2.30)):
        plate_tool('board3',[(-.07,-.10),(.07,-.10),(.10,.03),(.06,.10),(-.06,.10),(-.10,.03)],.022); lump('bone',(0,.03,.0),.035,.03,.05)
        for s in (-1,1):
            hose('bone',[(s*.02,.04,.03),(s*.10,.08,.05),(s*.20,.12,.13),(s*.25,.13,.25),(s*.23,.14,.37),(s*.17,.15,.45)],[.017,.015,.013,.012,.009,.002],10)
            for a,b in (((s*.10,.08,.05),(s*.09,.17,.17)),((s*.20,.12,.13),(s*.30,.20,.20)),((s*.25,.13,.25),(s*.35,.18,.33))): c = (Vector(a)+Vector(b))/2+V(s*.02,.01,-.02); hose('bone',[a,c,b],[.012,.009,.0015],8)

with zone('d30_nails'):
    for p,n in NAILS: nailhead(p,n,.0055 if n.z > .5 else .0046)

with zone('d140_yard'):
    # Firewood under the eave, a chopping block with its axe, a rain barrel, a wheel, fallen boards.
    for row in range(7):
        for i in range(12-(row%2)):
            r = rng.uniform(.045,.068); y = -1.32+.125*i+.06*(row%2); z = -.62+.108*row; x = X+.09+rng.uniform(0,.06)
            log_piece((x,y,z),(x+.40,y+rng.uniform(-.015,.015),z+rng.uniform(-.006,.006)),r*rng.choice((1,1,1.2)),rng.choice((0,0,2,4)))
    BOX((X+.05,-1.4,-1),(X+.56,.15,.10))
    with at(1.35,Y+1.35,-.42):
        log_piece((0,0,-.35),(0,0,.34),.225); BOX((-.2,-.2,-.35),(.2,.2,.34))
        with fr((0,.02,.40),rx=0,ry=-24,rz=34):                 # the axe, its edge in the block
            plate_tool('tool',[(-.055,-.085),(.058,-.095),(.064,-.04),(.030,.010),(.036,.055),(-.036,.055),(-.032,.0),(-.052,-.03)],.007); block('tool',(-.034,-.014,-.0),(.034,.014,.056))
            hose('handle',[(-.06,0,.03),(.04,0,.032),(.20,0,.040),(.40,0,.026),(.58,0,.030),(.64,0,.014),(.66,0,.008)],[.013,.0135,.012,.012,.0135,.0165,.013],12,flat=.72)
        for i in range(26):
            a = rng.uniform(0,TAU); q = rng.uniform(.28,1.0); p = V(q*cos(a),q*sin(a),.012); plank(p,p+V(rng.uniform(-.07,.07),rng.uniform(-.07,.07),.006),rng.uniform(.018,.05),rng.uniform(.004,.013),(rng.uniform(-.2,.2),0,1),'split',seg=1)
    with at(-X-.36,Y-.42,.12):                                  # the barrel: staves, hoops, the water in it
        zs = (-.40,-.25,-.05,.14,.35,.54,.68); R_ = lambda z: .292-.055*((z-.14)/.54)**2; n = 18
        for i in range(n):
            a0,a1 = TAU*(i+.008)/n,TAU*(i+.992)/n; am = (a0+a1)/2; e = rng.uniform(-.006,.006)
            grid(rng.choice(('board2','board3')),[[((R_(z)+d)*cos(a),(R_(z)+d)*sin(a),z+(e if z > .6 else 0)) for z in zs] for a,d in ((a0,-.012),(a0+.012,0),(am,.002),(a1-.012,0),(a1,-.012))])
            grid('board3',[[((R_(z)-.022)*cos(a),(R_(z)-.022)*sin(a),z+(e if z > .6 else 0)) for z in zs[::-1]] for a in (a0,a1)])
            tri('board3',V(R_(.68)*cos(a0),R_(.68)*sin(a0),.68+e),V(R_(.68)*cos(a1),R_(.68)*sin(a1),.68+e),V((R_(.68)-.022)*cos(am),(R_(.68)-.022)*sin(am),.68+e))
        turn('dark',[(R_(z)-.012,z) for z in zs[:-1]],24,.2,caps=False)
        tube('water',(0,0,.575),(0,0,.58),R_(.58)-.015,seg=24)
        for z in (-.30,-.02,.30,.60): turn('rusty',[(R_(z)+.001,z-.020),(R_(z)+.005,z-.018),(R_(z)+.005,z+.018),(R_(z)+.001,z+.020)],36,caps=False)
        BOX((-.26,-.26,-.4),(.26,.26,.66))
    with at(-X-.12,-.30,-.18):                                   # an old cart wheel against the wall
        T = lambda a,r,o=0: V(-.05-.12*sin(a)*r-o,cos(a)*r,sin(a)*r); n = 36
        for g,r0,r1,hw in (('board3',.415,.485,.026),('rusty',.486,.494,.029)):
            for i in range(6):
                A = [TAU*(i+j/6)/6+(.006 if g == 'board3' and j == 0 else 0) for j in range(7)]
                for a_,b_ in (((r0,-hw),(r0,hw)),((r0,hw),(r1,hw)),((r1,hw),(r1,-hw)),((r1,-hw),(r0,-hw))): grid(g,[[T(a,a_[0],a_[1]) for a in A],[T(a,b_[0],b_[1]) for a in A]],two=False); grid(g,[[T(a,b_[0],b_[1]) for a in A],[T(a,a_[0],a_[1]) for a in A]])
        for i in range(12):
            if i != 4: hose('board3',[T(i*TAU/12,.06),T(i*TAU/12,.16),T(i*TAU/12,.42)],[.021,.016,.014],8)
        hose('board3',[(-.17,0,0),(-.14,0,0),(-.05,0,0),(.03,0,0)],[.045,.062,.078,.066],16); hose('rusty',[(-.160,0,0),(-.135,0,0)],.066,16); hose('rusty',[(-.18,0,0),(-.16,0,0)],.030,12)
    for a,b in (((-1.0,-Y-.5,-.86),(.6,-Y-.9,-.88)),((-.2,-Y-.35,-.84),(1.3,-Y-.62,-.86))): plank(a,b,.16,.025,(0,0,1),'board3',foot=.05,tip=.04)
    with fr((.55,Y+.34,-.36),rz=20):                             # a zinc tub by the step
        turn('iron2',[(.20,0),(.205,.004),(.255,.21),(.262,.215),(.262,.228),(.250,.226),(.198,.012),(0,.012)],28,.8)
        for s in (-1,1): hose('iron_old',[(-.05,s*.238,.16),(-.045,s*.275,.175),(.045,s*.275,.175),(.05,s*.238,.16)],.0045,6)

# ------------------------------------------------------------------ inside: a model of its own, read and drawn from close by
with zone('room'):
    # The bench under the window.
    BZ = .90
    for i in range(3): plank((X-.64+.205*i,-1.46,BZ-.045),(X-.64+.205*i,.98,BZ-.045),.200,.045,(0,0,1),'bench',seg=8,bow=.003,cup=.0025,c=.006)
    for y in (-1.36,.88):
        for x in (X-.68,X-.14): timber((x,y,0),(x,y,BZ-.045),.075,.075,'in_board')
        for z in (.18,BZ-.10): timber((X-.72,y,z),(X-.10,y,z),.045,.09,'in_board')
    plank((X-.715,-1.40,BZ-.10),(X-.715,.92,BZ-.10),.11,.03,(-1,0,0),'in_board'); plank((X-.50,-1.42,.225),(X-.50,.92,.225),.20,.022,(0,0,1),'in_board'); plank((X-.28,-1.42,.225),(X-.28,.92,.225),.20,.022,(0,0,1),'in_board')
    BOX((X-.75,-1.47,0),(X-.05,.99,BZ))
    # The bunk along the back wall: posts, rails, a ticking mattress, a wool blanket thrown back, a pillow.
    BX0,BX1,BY1 = -2.02,-.10,-.80
    for x in (BX0+.05,BX1-.05):
        for y in (-Y+.13,BY1): timber((x,y,0),(x,y,.72 if y < -1 else .60),.075,.075,'in_board')
        plank((x,-Y+.17,.62),(x,BY1-.04,.62),.13,.024,(1 if x > -1 else -1,0,0),'in_board',seg=3)
    plank((BX0+.09,BY1+.022,.34),(BX1-.09,BY1+.022,.34),.17,.028,(0,1,0),'in_board',seg=6)
    for i in range(12): plank((BX0+.12+.152*i,-Y+.10,.36),(BX0+.12+.152*i,BY1,.36),.10,.02,(0,0,1),'in_board',seg=1)
    BOX((BX0,-Y,0),(BX1,BY1+.04,.50))
    def mat(x,y):                                              # the mattress's top: tufted, dipped where the sleeper lay
        ex = min(x-(BX0+.09),BX1-.09-x)/.10; ey = min(y+Y-.10,BY1-.02-y)/.10; e = max(0,1-min(1,max(0,ex)))**2+max(0,1-min(1,max(0,ey)))**2
        return .515-.075*min(1,e)-.022*exp(-((y+1.2)/.2)**2)+.006*sin(x*17)*sin(y*21)
    xs = [BX0+.09+(BX1-BX0-.18)*i/40 for i in range(41)]; ys = [-Y+.10+(BY1-.02+Y-.10)*j/18 for j in range(19)]
    grid('ticking',[[(x,y,mat(x,y)) for x in xs] for y in ys])
    P0 = [(x,ys[-1],mat(x,ys[-1])) for x in xs]; grid('ticking',[[(x,y+d,.38+t*(z-.38)) for x,y,z in P0] for t,d in ((0,0),(.35,.016),(.7,.014),(1,0))])
    for x,s in ((xs[0],-1),(xs[-1],1)): grid('ticking',[[(x+s*d,y,.38+t*(mat(x,y)-.38)) for y in (ys if s > 0 else ys[::-1])] for t,d in ((0,0),(.5,.014),(1,0))])
    with fr((BX0+.32,-1.20,.555),rz=8,ry=-7): pillow('linen',.20,.28,.075)
    # the blanket: one repeat of the check is .46 m; folded back in a roll at the sleeper's chest, hanging over the rail
    WC = cell('wool',0); nx,ny,rep = 48,40,8
    def bl(i,j):
        s,t = i/nx,j/ny; x = lerp(-1.22+.10*sin(t*5),BX1-.10+.02*sin(t*9),s); d = t*1.02; y = -Y+.12+d; over = d-(BY1+.035+Y-.12)
        w = .012*sin(x*23+3*sin(y*7))+.009*sin(y*31+x*12)+.007*sin(x*47-y*19)
        z = mat(x,min(max(y,ys[0]+.02),ys[-1]-.06))+.036+w+(.050*exp(-((s-.035)/.045)**2))
        if over > 0:
            hem = min(over,.03); y = BY1+.045+hem*.9+.020*sin(x*21+1.3)*min(1,over*7); z = .475+w*.3-max(0,over-.02)*1.0
        return V(x,y,z)
    grid('sheet',[[bl(i,j) for i in range(nx+1)] for j in range(ny+1)],uv=lambda b,a,j,i: WC(((i%rep)+(a-i))/rep,((j%rep)+(b-j))/rep),two=True)
    # The stove on its iron plate, its pipe up through the roof.
    block('iron2',(.44,-1.55,.001),(1.14,-.62,.006))
    with at(PX,-1.10,0):
        for sx in (-1,1):
            for sy in (-1,1): hose('cast',[(sx*.13,sy*.21,.20),(sx*.17,sy*.25,.17),(sx*.165,sy*.25,.09),(sx*.18,sy*.265,.03),(sx*.20,sy*.285,.008)],[.022,.024,.015,.013,.019],10)
        block('cast',(-.175,-.27,.19),(.175,.27,.215),.008); block('cast',(-.155,-.25,.215),(.155,.25,.53),.014); block('cast',(-.185,-.285,.53),(.185,.285,.555),.010)
        for s in (-1,1):                                        # raised panels and a bead on its sides
            for a,b in ((-.225,-.015),(.015,.225)): block('cast',(s*.150,a,.245),(s*.161,b,.50),.006); block('cast',(s*.158,a+.03,.275),(s*.166,b-.03,.47),.006)
        for y in (-.10,.13):
            with fr((0,y,.555)): turn('cast',[(.098,0),(.098,.004),(.094,.007),(.086,.007),(.085,.004),(.082,.004),(.081,.008),(.03,.009),(.0,.009)],30,.8); block('cast',(-.008,-.05,.008),(.008,-.02,.014))
        block('cast',(-.115,.245,.27),(.115,.268,.47),.010); block('cast',(-.085,.262,.30),(.085,.274,.44),.008)      # the door, its hinges and latch, the draught slide
        for z in (.31,.43): hose('cast',[(-.128,.262,z-.022),(-.128,.262,z+.022)],.009,10)
        hose('tool',[(.105,.27,.37),(.105,.292,.37),(.112,.300,.355),(.112,.303,.30)],[.007,.007,.006,.009],8)
        block('cast',(-.09,.248,.222),(.09,.262,.258),.004); [hose('dark',[(q,.255,.240),(q,.2635,.240)],.010,12) for q in (-.055,-.018,.018,.055)]
        block('cast',(-.14,.25,.196),(.14,.36,.208),.006); [block('cast',(a,b,.200),(c,d,.226),.004) for a,b,c,d in ((-.14,.25,-.128,.36),(.128,.25,.14,.36),(-.14,.348,.14,.36))]
        lump('ash',(0,.31,.206),.10,.035,.012,2.5,14,6,.12)
        with fr((0,PY+1.10-.0,0)):
            turn('cast',[(.074,.555),(.074,.575),(.063,.585)],24,caps=False)
            z0 = .575
            for q in (.62,.62,.62,.35): turn('pipe',[(.060,z0),(.060,z0+q-.02),(.0625,z0+q-.016),(.0625,z0+q)],26,.9,caps=False); z0 += q
            hose('tool',[(.0,.058,1.0),(0,.085,1.0)],.004,6); hose('tool',[(-.022,.088,1.012),(0,.088,1.0),(.022,.088,.988)],[.004,.005,.004],8)
        BOX((-.19,-.30,0),(.19,.36,.56)); BOX((-.07,-.20,.5),(.07,-.07,2.6))
        with fr((.0,.13,.566),rz=-35):                           # the kettle
            turn('enamel_b',[(.092,0),(.100,.006),(.104,.03),(.096,.075),(.075,.108),(.050,.122),(.050,.128),(.046,.131),(.020,.139),(.0,.140)],30,.7); turn('dark',[(.006,.138),(.008,.150),(.013,.158),(.010,.168),(0,.170)],14)
            hose('enamel_b',[(.085,0,.045),(.120,0,.070),(.140,0,.108),(.158,0,.128)],[.022,.016,.012,.010],14); hose('tool',[(-.062,0,.112),(-.066,0,.175),(-.035,0,.222),(.035,0,.222),(.066,0,.175),(.062,0,.112)],.0035,7); hose('handle',[(-.036,0,.222),(0,0,.226),(.036,0,.222)],[.008,.010,.008],10)
    # The table by the west wall and its stool.
    with at(-1.66,.30,0):
        for i in range(3): plank((-.19+.19*i,-.44,.715),(-.19+.19*i,.44,.715),.187,.028,(0,0,1),'table',cup=.002,c=.005,seg=6)
        for sx in (-1,1):
            for sy in (-1,1): timber((sx*.235,sy*.38,0),(sx*.225,sy*.37,.715),.052,.052,'in_board',seg=3)
            plank((sx*.252,-.36,.645),(sx*.252,.36,.645),.11,.02,(sx,0,0),'in_board',seg=3)
        for sy in (-1,1): plank((-.21,sy*.392,.645),(.21,sy*.392,.645),.11,.02,(0,sy,0),'in_board',seg=2)
        BOX((-.30,-.45,0),(.29,.45,.745))
    with at(-1.05,.42,0,18):
        turn('table',[(.150,.410),(.160,.416),(.163,.432),(.158,.443),(.10,.440),(0,.437)],28,.8); LG = [V(.10*cos(a),.10*sin(a),.415) for a in (.5,.5+TAU/3,.5+2*TAU/3)]; FT = [V(p.x*1.65,p.y*1.65,0) for p in LG]
        for a,b in zip(LG,FT): hose('in_board',[a,a.lerp(b,.35),a.lerp(b,.5),a.lerp(b,.65),b],[.013,.018,.0195,.0175,.0125],12)
        for i in range(3): hose('in_board',[LG[i].lerp(FT[i],.62),LG[(i+1)%3].lerp(FT[(i+1)%3],.62)],.008,8)
        BOX((-.15,-.15,0),(.15,.15,.44))
    # Shelves over the bunk, on iron brackets.
    for z in (1.30,1.67):
        plank((-1.85,-Y+.145,z),(.30,-Y+.145,z-.008),.21,.024,(0,0,1),'in_board',seg=9,bow=.006)
        for x in (-1.6,-.72,.10): hose('iron_old',[(x,-Y+.062,z-.17),(x,-Y+.062,z-.010),(x,-Y+.24,z-.010)],.006,6); hose('iron_old',[(x,-Y+.064,z-.15),(x,-Y+.12,z-.08),(x,-Y+.20,z-.012)],.005,6)
    # The chest in the corner, iron-bound, its lid not quite shut.
    with at(-1.72,1.22,0,0):
        for i in range(3):
            z = .025+.118*i
            for sy in (-1,1): plank((-.31,sy*.185,z+.058),(.31,sy*.185,z+.058),.115,.018,(0,sy,0),'in_board',seg=3)
            for sx in (-1,1): plank((sx*.30,-.185,z+.058),(sx*.30,.185,z+.058),.115,.018,(sx,0,0),'in_board',seg=2)
        with fr((0,.20,.385),rx=-4):
            for i in range(3): plank((-.325,-.066-.135*i,.0),(.325,-.066-.135*i,0),.132,.020,(0,0,1),'in_board',seg=3)
            for x in (-.22,.22): block('iron_old',(x-.018,-.425,.0205),(x+.018,.006,.0245))
        for x in (-.22,.22):
            for sy in (-1,1): block('iron_old',(x-.018,min(sy*.2045,sy*.2085),.02),(x+.018,max(sy*.2045,sy*.2085),.385))
        for sx in (-1,1): hose('rope',[(sx*.322,-.07,.24),(sx*.345,-.06,.19),(sx*.352,0,.165),(sx*.345,.06,.19),(sx*.322,.07,.24)],.009,8)
        block('brass',(-.035,-.212,.30),(.035,-.206,.375)); hose('brass',[(-.018,-.215,.30),(-.018,-.222,.262),(.018,-.222,.262),(.018,-.215,.30)],.004,8); block('dark',(-.004,-.2135,.325),(.004,-.2125,.345))
        BOX((-.33,-.22,0),(.33,.21,.41)); BOX((-.26,-.17,.41),(.26,.17,.65))      # (on it the metal box: make_box.py)
    # The wood box by the stove.
    with at(.21,-1.28,0,4):
        for i in range(3):
            for sy in (-1,1): plank((-.17,sy*.21,.05+.095*i),(.17,sy*.21,.05+.095*i),.085,.014,(0,sy,0),'in_board',seg=1)
            for sx in (-1,1): plank((sx*.17,-.21,.05+.095*i),(sx*.17,.21,.05+.095*i),.085,.014,(sx,0,0),'in_board',seg=1)
        plank((0,-.2,.01),(0,.2,.01),.32,.012,(0,0,1),'in_board',seg=1)
        for i in range(11): z = .07+.075*(i//4); x = -.115+.075*(i%4)+.02*(i//4); log_piece((x,-.19+rng.uniform(-.01,.03),z),(x+rng.uniform(-.02,.02),.17+rng.uniform(-.03,.04),z+rng.uniform(-.008,.02)),rng.uniform(.034,.046),rng.choice((0,2,4)))
        for i in range(9): p = V(rng.uniform(-.12,.12),-.15,.30+rng.uniform(0,.02)); plank(p,p+V(rng.uniform(-.05,.05),rng.uniform(.24,.34),rng.uniform(-.01,.02)),.016,.010,(0,0,1),'split',seg=1)
        BOX((-.18,-.22,0),(.18,.22,.33))
    # The lantern on the tie beam: base, burner, globe in its wire guard, chimney, bail. Lit at night only (place.pkg).
    with at(-.15,.02,1.60):
        turn('lantern',[(.074,-.02),(.080,-.014),(.080,.030),(.072,.040),(.046,.048),(.040,.054),(.040,.066),(.050,.070),(.0505,.076),(.034,.078)],28,.75)
        turn('brass',[(.022,.074),(.026,.082),(.026,.094),(.014,.104),(.012,.112)],18); turn('lamp',[(.006,.110),(.0125,.124),(.0105,.142),(.0045,.162),(0,.176)],14,.2,caps=False)
        turn('globe',[(.036,.078),(.050,.098),(.056,.125),(.052,.152),(.038,.180),(.032,.190)],26,.3,caps=False)
        turn('lantern',[(.036,.188),(.052,.194),(.053,.200),(.036,.212),(.034,.236),(.044,.240),(.044,.246),(.022,.258),(0,.262)],28,.75)
        for s in (-1,1): hose('lantern',[(s*.070,0,.036),(s*.086,0,.055),(s*.088,0,.120),(s*.084,0,.190),(s*.060,0,.226),(s*.036,0,.230)],.0075,10)
        for z in (.100,.150): turn('tool',[(.0585,z-.0014),(.0600,z),(.0585,z+.0014)],28,-1,caps=False)
        for a in (.8,2.35,3.95,5.5): hose('tool',[(.040*cos(a),.040*sin(a),.074),(.059*cos(a),.059*sin(a),.100),(.060*cos(a),.060*sin(a),.150),(.040*cos(a),.040*sin(a),.190)],.0013,5)
        hose('tool',[(-.088,0,.18),(-.094,0,.25),(-.060,0,.325),(0,0,.352),(.060,0,.325),(.094,0,.25),(.088,0,.18)],.0022,7); hose('iron_old',[(0,0,.352),(0,0,.40),(0,-.012,.425)],.005,8)
        LIGHT((0,0,.135),.55)
    # A rag rug, trodden flat.
    rag = ('rag_a','rag_b','rag_c','rag_d','rag_b','rag_e')
    for i in range(15):
        r0,r1 = i/15,(i+1)/15; f = lambda r,a: (.02+.60*r*cos(a),.36+.37*r*sin(a),.004+.007*sin(pi*((r*15)%1))+.0035*sin(4*a+9*r)+(.012*max(0,cos(a-.7))**8 if r > .9 else 0)); ring = [r0+(r1-r0)*q for q in (0,.25,.5,.75,.999)]
        grid(rag[i%6],[[f(r,TAU*j/44) for j in range(44,-1,-1)] for r in ring],closed=True)

with zone('d18_small'):
    exec((ROOT/'tools/shed/cabin_things.py').read_text(encoding='utf8'))

ALL = dict(G); INSIDE = {g: v for g,v in ALL.items() if g.split('.')[0] in ('room','d18_small')}
def put(path, groups): G.clear(); G.update(groups); print(path,write_mesh(str(out/path)),'triangles')
put('old_shed.mesh',{g: v for g,v in ALL.items() if g not in INSIDE}); put('inside.mesh',INSIDE)
with (out/'old_shed.col').open('w',newline='\n') as f:
    f.write('# Written by tools/shed/make_shed.py.\nnograss -2.3 -1.8 2.3 1.8\n')
    for x,y,z,a,b,c in BOXES: f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,k in LIGHTS: f.write('lightin %.3f %.3f %.3f %.2f night\n'%(x,z,-y,k))
    # The sky at the window, at the door and through the open eaves, by day only: a soft light just inside each, as bright as the day.
    f.write('lightin 1.95 1.42 0 .34 spot -1 -.35 0 40 80 sky\nlightin -.50 1.35 -1.50 .40 spot .12 -.35 1 40 80 sky cast\nlightin 0 2.80 0 .10 spot 0 -1 0 50 85 sky\n')
print(len(BOXES),'boxes',KN[0],'pieces')
for g in sorted(ALL, key=lambda g: -len(ALL[g]))[:14]: print('  ',g,len(ALL[g])//3)

# THE GENERAL'S HOUSE (2026-12-24, the owner: "the house of the general is not nice. make it different: modern materials, realistic
# interior and rooms. restart it"). Loaded by make_gannet.py after residence.py. In the house's frame -Y faces the harbour, X points
# south and z is above the terrace; F0..ROOF are its levels.
#   ground floor   board-marked concrete and glass: hall with the stairs, living room, kitchen with dining table, study, briefing room
#   upper floor    a box of charred timber pushed out over the front: landing, bedroom, dressing room, bathroom, guest room, gym,
#                  and a roof terrace behind and beside it; the helipad on the roof
# house_shell() is walls, floors, stairs and glass (the streams `far` and `main`); house_rooms() is what stands in it (`trim`).
F0,C0,F1,C1,ROOF = .45,3.55,3.95,7.0,7.35
DOOR = 2.35

DOWN = []
def down(x,y,z,s):
    # The light of a room's ceiling lamps: a wide cone from the ceiling, and a soft one back up at it (an all-round lamp there burns a white spot into it).
    DOWN.append((*W((x,y,z-.04)),s*1.15,-1,12,84,'')); DOWN.append((*W((x,y,z-1.7)),s*.14,1,10,84,' wash'))

def partition(ax,c,a0,a1,z0,z1,t,lo,hi,holes=()):
    # A wall along ax ('x' or 'y') round its middle line c: material `lo` on the side of the smaller coordinate, `hi` on the other. holes: (from, to, bottom, top).
    def piece(a,b,p,q):
        if b-a < .01 or q-p < .01: return
        for m,u,v in ((lo,c-t/2,c),(hi,c,c+t/2)):
            box(m,*(((a,u,p),(b,v,q)) if ax == 'x' else ((u,a,p),(v,b,q))))
        BOX(*(((a,c-t/2,p),(b,c+t/2,q)) if ax == 'x' else ((c-t/2,a,p),(c+t/2,b,q))))
    k = a0
    for h0,h1,p,q in sorted(holes):
        piece(k,h0,z0,z1); piece(h0,h1,z0,p); piece(h0,h1,q,z1)
        if not far and p <= z0+.01 and q < z1-.2 and t < .2:           # a door's frame
            for u,v,s,e in ((h0,h0+.05,z0,q),(h1-.05,h1,z0,q),(h0,h1,q-.05,q)):
                box('black',*(((u,c-t/2-.012,s),(v,c+t/2+.012,e)) if ax == 'x' else ((c-t/2-.012,u,s),(c+t/2+.012,v,e))))
        k = h1
    piece(k,a1,z0,z1)

def window(side,c,a,b,z0,z1,opened=None,bay=2.4,floor=17):
    # Glass in the wall on that side of the house; opened: (from, to) stands open, its pane slid behind the next one.
    def run(u,v):
        if v-u < .05: return
        p,q = {'w':((u,c),(v,c)),'e':((v,c),(u,c)),'n':((c,v),(c,u)),'s':((c,u),(c,v))}[side]
        glazing(p,q,z0,z1,'clear',bay,floor=floor)
        BOX(*(((u,c-.05,z0),(v,c+.05,z1)) if side in 'we' else ((c-.05,u,z0),(c+.05,v,z1))))
    if opened and not far:
        run(a,opened[0]); run(opened[1],b)
        i = .09 if side in 'wn' else -.09; w = opened[1]-opened[0]; u,v = opened[1],min(opened[1]+w,b)
        p,q = {'w':((u,c+i),(v,c+i)),'e':((v,c+i),(u,c+i)),'n':((c+i,v),(c+i,u)),'s':((c+i,u),(c+i,v))}[side]
        glazing(p,q,z0+.02,z1-.05,'clear',9)
    else: run(a,b)

def clad(side,c,a,b,z0,z1):
    # Charred boards, upright, each a little different in depth.
    if far: return
    rng = random.Random(int(c*13+a*7)+5); n = max(1,round((b-a)/.17)); w = (b-a)/n; s = -1 if side in 'wn' else 1
    for i in range(n):
        d = rng.choice((.022,.03,.038)); u,v = a+w*i+.006,a+w*(i+1)-.006; p,q = sorted((c,c+s*d))
        box(rng.choice(('charred','charred','charred2')),*(((u,p,z0),(v,q,z1)) if side in 'we' else ((p,u,z0),(q,v,z1))),along=(0,0,1))

def house_shell():
    X0,X1,Y0,Y1 = -17,17,-7,9                    # the ground floor
    U0,U1,V0,V1 = -12,18,-9.5,6                  # the upper box
    with zone('residence'), at(46,0,22,-90):
        # The plinth, the terrace before the house and its steps.
        solid('concrete',(X0-.2,Y0-3.4,0),(X1+1,Y1+2,F0-.03)); box('tile',(X0-.2,Y0-3.4,F0-.03),(X1+1,Y1+2,F0)); BOX((X0-.2,Y0-3.4,F0-.05),(X1+1,Y1+2,F0))
        for k in range(2):
            solid('concrete',(-7,-10.4-.45*(2-k),0),(7,-10.4-.45*(1-k),.15*(k+1)))
            solid('concrete',(-4,11+.45*(1-k),0),(4,11+.45*(2-k),.15*(k+1)))
            if not far: box('lamp',(-6.9,-10.41-.45*(1-k),.15*(k+1)+.05),(6.9,-10.395-.45*(1-k),.15*(k+1)+.075))
        # Ground floor, outside walls.
        W = 'boardmark'
        partition('x',Y0,X0,X1,F0,C0,.3,W,'plaster',[(-16.2,-5.4,F0,C0),(-1.7,1.7,F0,C0),(4.2,16.2,F0,C0)])
        window('w',Y0,-16.2,-5.4,F0,C0); window('w',Y0,4.2,16.2,F0,C0,(9,11.4))
        partition('x',Y1,X0,X1,F0,C0,.3,'plaster',W,[(-15.6,-6,2.55,3.3),(-1.2,2.7,F0,C0),(4.2,11.4,F0,C0)])
        window('e',Y1,-15.6,-6,2.55,3.3,floor=19); window('e',Y1,-1.2,2.7,F0,C0,(.3,1.6)); window('e',Y1,4.2,11.4,F0,C0,(6.6,9),floor=18)
        partition('y',X0,Y0+.15,Y1-.15,F0,C0,.3,W,'plaster',[(-6,-.4,F0,C0)]); window('n',X0,-6,-.4,F0,C0,floor=20)
        partition('y',X1,Y0+.15,Y1-.15,F0,C0,.3,'plaster',W,[(-6,.6,F0,C0),(3.6,8.2,1.5,2.7)]); window('s',X1,-6,.6,F0,C0,floor=21); window('s',X1,3.6,8.2,1.5,2.7)
        # The front door: a tall leaf of walnut that turns on a pivot, glass on both sides of it.
        window('w',Y0,-1.7,-.75,F0,C0,bay=9); window('w',Y0,.75,1.7,F0,C0,bay=9)
        if not far:
            box('black',(-.75,Y0-.08,3.02),(.75,Y0+.08,3.12)); quad('clear',(-.75,Y0,3.12),(.75,Y0,3.12),(.75,Y0,C0),(-.75,Y0,C0))
            with at(.5,Y0,F0,-82):
                cbox('walnut',(-.95,-.04,.02),(.25,.04,2.56),.01,along=(0,0,1)); BOX((-.95,-.04,0),(.25,.04,2.56))
                for s in (-1,1): tube('brass',(-.78,s*.09,.55),(-.78,s*.09,1.95),.016,seg=8); tube('brass',(-.78,0,.7),(-.78,s*.09,.7),.01,seg=6); tube('brass',(-.78,0,1.8),(-.78,s*.09,1.8),.01,seg=6)
        # Inside walls: hall between x -3 and 3.
        partition('y',-3,Y0+.15,Y1-.15,F0,C0,.16,'plaster','plaster',[(-4.6,-3.5,F0,F0+DOOR),(7.3,8.4,F0,F0+DOOR)])
        partition('y',3,Y0+.15,Y1-.15,F0,C0,.16,'plaster','plaster',[(-5.2,-2.4,F0,F0+2.7),(5.4,6.8,F0,F0+2.7)])
        partition('x',1.2,X0+.15,-3.08,F0,C0,.16,'sage','plaster',[(-5.6,-4.5,F0,F0+DOOR)])
        partition('x',2.4,9.2,13.4,F0,C0,.5,'boardmark','boardmark',[(10.2,12.4,F0+.35,F0+1.05)])
        # The slab between the floors, open over the stairs.
        for x0,y0,x1,y1 in ((X0-.15,Y0-.15,-2.92,Y1+.15),(-1.5,Y0-.15,U1,Y1+.15),(-2.92,Y0-.15,-1.5,1),(-2.92,6,-1.5,Y1+.15),(U0,V0,U1,Y0-.15)):
            box('concrete',(x0,y0,C0+.02),(x1,y1,F1-.02)); BOX((x0,y0,C0),(x1,y1,F1))
            if not far:
                box('ceil',(x0,y0,C0),(x1,y1,C0+.02)) if y0 != V0 else [box('cedar',(x0+.02,y0+.02+i*.156,C0-.02),(x1-.02,y0+.168+i*.156,C0+.02),along=(1,0,0)) for i in range(15)]
        box('tile',(X0,V1,F1-.02),(X1,Y1,F1)); box('tile',(X0,Y0,F1-.02),(U0,V1,F1))
        # The stairs: oak treads let into the wall, glass beside them.
        n = 20
        for i in range(n):
            y,z = 6.6-(i+1)*.28,F0+(i+1)*(F1-F0)/n
            BOX((-2.92,y,max(F0,z-.32)),(-1.55,y+.28,z))
            if not far: cbox('oakfloor',(-2.92,y-.02,z-.06),(-1.55,y+.28,z),.006,along=(1,0,0)); box('black',(-2.92,y+.1,z-.14),(-1.6,y+.16,z-.06))
        if not far:
            for i in range(0,20,5):
                y,z = 6.6-i*.28,F0+i*(F1-F0)/n
                e = 1.4; r = (F1-F0)/n/.28*e
                quad2('clear',(-1.53,y,z+.02),(-1.53,y-e,z+r+.02),(-1.53,y-e,z+r+1.0),(-1.53,y,z+1.0))
            tube('brass',(-1.53,6.6,F0+1.02),(-1.53,1,F1+1.02),.02,seg=8)
        balustrade([(-1.53,1.05),(-1.53,5.85)],F1)
        # The upper box.
        partition('x',V0,U0,U1,F1,C1,.24,'charred','plaster',[(-11,-4,F1+.1,C1-.12),(-2.4,2.4,F1+.1,C1-.12),(4,17,F1+.1,C1-.12)])
        for a,b,k in ((-11,-4,22),(-2.4,2.4,23),(4,17,24)): window('w',V0,a,b,F1+.1,C1-.12,floor=k)
        partition('x',V1,U0,U1,F1,C1,.24,'plaster','charred',[(-10.8,-4.2,F1,C1-.4),(-.9,2.4,F1,C1-.4),(4.2,8.8,F1+1.5,C1-.5)])
        window('e',V1,-10.8,-4.2,F1,C1-.4,floor=25); window('e',V1,-.9,2.4,F1,C1-.4,(.6,1.8)); window('e',V1,4.2,8.8,F1+1.5,C1-.5)
        partition('y',U0,V0+.12,V1-.12,F1,C1,.24,'charred','plaster',[(-8.6,-3.4,F1+.1,C1-.4)]); window('n',U0,-8.6,-3.4,F1+.1,C1-.4,floor=26)
        partition('y',U1,V0+.12,V1-.12,F1,C1,.24,'plaster','charred',[(-8.6,-2.6,F1+.1,C1-.12),(2,3.6,F1+.1,C1-.4)]); window('s',U1,-8.6,-2.6,F1+.1,C1-.12,floor=27); window('s',U1,2,3.6,F1+.1,C1-.4)
        for side,c,parts in (('w',V0-.12,((-12.12,-11),(-4,-2.4),(2.4,4),(17,18.12))),('e',V1+.12,((-12.12,-10.8),(-4.2,-.9),(2.4,4.2),(8.8,18.12))),
                             ('n',U0-.12,((-9.62,-8.6),(-3.4,6.12))),('s',U1+.12,((-9.62,-8.6),(-2.6,2),(3.6,6.12)))):
            for a,b in parts: clad(side,c,a,b,F1-.38 if side == 'w' or side == 's' else F1,C1)
        partition('y',-3,V0+.12,V1-.12,F1,C1,.16,'plaster','plaster',[(-3.7,-2.6,F1,F1+DOOR),(-.9,.2,F1,F1+DOOR)])
        partition('y',3,V0+.12,V1-.12,F1,C1,.16,'plaster','plaster',[(-4.2,-3.0,F1,F1+DOOR)])
        partition('x',-1.5,U0+.12,-3.08,F1,C1,.16,'plaster','plaster')
        partition('x',-.8,3.08,U1-.12,F1,C1,.16,'sage','plaster',[(5,6.1,F1,F1+DOOR),(12.4,13.6,F1,F1+DOOR)])
        partition('y',10,-.72,V1-.12,F1,C1,.16,'stonetile','plaster')
        # The roof, the terraces' glass, the helipad on short legs.
        BOX((-12.8,-10.4,C1),(18.8,6.8,ROOF)); box('ceil',(-12,-9.5,C1),(18,6,C1+.02)); cbox('concrete',(-12.8,-10.4,C1+.02),(18.8,6.8,ROOF),.03)
        if not far:
            for i in range(5): box('cedar',(-12.7,-10.34+i*.145,C1-.005),(18.7,-10.2+i*.145,C1+.022),along=(1,0,0))
        balustrade([(U0-.12,-7.05),(-17.05,-7.05),(-17.05,9.05),(17.9,9.05),(17.9,6.12)],F1)
        with at(9.5,-1.8,ROOF+1.1):
            disc('concrete',0,0,-.34,-.06,6.2,6.6); disc('tarmac',0,0,-.06,0,6.6,6.6)
            for a,b in ((1,.40),(.92,.72),(.72,.92),(.40,1)): BOX((-6.6*a,-6.6*b,-.34),(6.6*a,6.6*b,0))
            for a in range(8): tube('black',(4.6*cos(a*pi/4),4.6*sin(a*pi/4),-1.1),(4.6*cos(a*pi/4),4.6*sin(a*pi/4),-.3),.12,seg=10)
            for r0,r1,m in ((5.9,6.15,'white'),(3.6,3.8,'amber')):
                for i in range(48):
                    p,q = TAU*i/48,TAU*(i+1)/48
                    quad(m,*(Vector((R*cos(t),R*sin(t),.012)) for R,t in ((r0,p),(r1,p),(r1,q),(r0,q))))
            for s in (-1,1): box('white',(s*1.15-.24,-1.7,0),(s*1.15+.24,1.7,.013))
            box('white',(-1.1,-.24,0),(1.1,.24,.013))
            if not far:
                for i in range(12): ball('starboard' if i%3 else 'lamp',(6.4*cos(i*TAU/12),6.4*sin(i*TAU/12),.05),.075,8,5)
                for i in range(32):
                    t,q = TAU*i/32,TAU*(i+1)/32
                    p = [Vector((R*cos(w),R*sin(w),h)) for R,h,w in ((6.6,-.15,t),(7.5,.02,t),(7.5,.02,q))]
                    tube('steel',p[0],p[1],.025,seg=5); tube('steel',p[1],p[2],.022,seg=5)
        # The standard.
        tube('steel',(-15.6,7.6,F1),(-15.6,7.6,15.5),.08,.04,10); BOX((-15.7,7.5,F1),(-15.5,7.7,F1+3))
        if far: return
        for k in range(12):
            f = lambda i,v: (-15.55+i*.19,7.6+.2*sin(i*.68),15.3-v*.8-i*.02+.08*sin(i*.73))
            for j,m in enumerate(('navy','red')): quad2(m,f(k,j),f(k,j+1),f(k+1,j+1),f(k+1,j))
        box('lamp',(-12.6,-10.42,C1+.05),(18.6,-10.4,C1+.08))
        box('lamp',(-11.8,-9.3,C0-.035),(17.8,-9.26,C0-.02))

# ---------------------------------------------------------------- furniture. Each stands on z 0 with its back to +Y, unless it says otherwise.
def dining_chair(m='charcoal'):
    cbox(m,(-.23,-.23,.42),(.23,.23,.5),.03)
    pts = [[(-.23+.46*i/6,.2+.05*(1-((i-3)/3)**2)+.05*j/3,.5+.34*j/3) for i in range(7)] for j in range(4)]
    sheet(m,pts); sheet(m,[[Vector(p)+Vector((0,.035,0)) for p in r] for r in pts])
    for a in (-1,1):
        for b in (-1,1): tube('black',(a*.17,b*.17,.43),(a*.22,b*.22,0),.013,.009,8)

def table(w,d,h,top='oakfloor',leg='black'):
    cbox(top,(-w/2,-d/2,h-.045),(w/2,d/2,h),.01); BOX((-w/2,-d/2,h-.3),(w/2,d/2,h))
    for s in (-1,1):
        x = s*(w/2-.32); box(leg,(x-.03,-d/2+.12,0),(x+.03,d/2-.12,.03)); box(leg,(x-.03,-d/2+.12,h-.075),(x+.03,d/2-.12,h-.045))
        for t in (-1,1): box(leg,(x-.03,t*(d/2-.15)-.03,.03),(x+.03,t*(d/2-.15)+.03,h-.075))

def books(x0,x1,y,z,seed,h=.3):
    rng = random.Random(seed); x = x0
    while x < x1-.05:
        if rng.random() < .13: x += rng.uniform(.06,.25); continue
        w = rng.uniform(.018,.05); k = h*rng.uniform(.62,.95); d = rng.uniform(.14,.2)
        box(rng.choice(('navy','teal','ivory','leather','claret','charcoal','linen','sage','black','amber') if rng.random() < .93 else ('red',)),(x,y-d,z),(x+w-.002,y,z+k)); x += w

def shelves(w,h,rows,seed,m='walnut'):
    BOX((-w/2,-.34,0),(w/2,0,h)); box(m,(-w/2,-.02,0),(w/2,0,h)); n = max(1,round(w/.95)); rng = random.Random(seed)
    for i in range(n+1): x = -w/2+(w-.035)*i/n; box(m,(x,-.34,0),(x+.035,-.02,h),along=(0,0,1))
    for r in range(rows+1): z = (h-.035)*r/rows; box(m,(-w/2,-.335,z),(w/2,-.02,z+.035),along=(1,0,0))
    for r in range(rows):
        for i in range(n):
            a = -w/2+.045+(w-.035)*i/n; b = a+(w-.035)/n-.05; z = (h-.035)*r/rows+.036; k = rng.random()
            if k < .72: books(a,b if k < .5 else a+(b-a)*.6,-.05,z,seed*97+r*13+i,h/rows-.07)
            if .5 <= k < .86: lathe(rng.choice(('clay','ivory','black','teal')),(b-.16,-.18,z),[(.05,0),(.09,.07),(.075,.15),(.03,.2),(.04,.23)],14)
            elif k >= .86:
                box('black',(a+.12,-.12,z),(a+.42,-.1,z+.24)); box('ivory',(a+.15,-.124,z+.03),(a+.39,-.12,z+.21))

def bed(w=1.9,m='linen',spread='charcoal'):
    a = w/2; cbox('walnut',(-a-.08,-2.12,.1),(a+.08,.0,.28),.015); cbox('charcoal',(-a-.35,-.02,.1),(a+.35,.09,1.12),.04); box('black',(-a+.2,-1.9,0),(a-.2,-.2,.1))
    cbox('white',(-a,-2.05,.28),(a,0,.5),.05); BOX((-a-.08,-2.12,0),(a+.08,.09,.55))
    ny,nx = 16,18; pts = []
    for j in range(ny+1):                         # the cover, falling over the sides
        y = -2.1+1.5*j/ny; row = []
        for i in range(nx+1):
            u = -1+2*i/nx; x = u*(a+.09); drop = max(0,abs(u)-.9)*2.6
            row.append((x,y,.555-drop+.012*sin(x*9+y*5)*cos(y*7-x*3)))
        pts.append(row)
    sheet(m,pts); foot = [[(-(a+.09)+(2*a+.18)*i/nx,-2.1-.03*(j > 0),.55-.26*j/3-(.26 if abs(2*i/nx-1) > .95 else 0)*(1-j/3)) for i in range(nx+1)] for j in range(4)]; sheet(m,foot)
    cbox(spread,(-a-.1,-1.95,.5),(a+.1,-1.4,.585),.03); cbox(m,(-a+.02,-.72,.52),(a-.02,-.56,.6),.035)
    for s in (-1,1):
        for y,t,q in ((-.18,.2,'white'),(-.36,.05,spread)):
            with at(s*a*.5,y,.74): cbox(q,(-a*.42,-.09,-.2),(a*.42,.09,.2-t*.3),.08)
        with at(s*(a+.5),-.22): cbox('walnut',(-.24,-.22,.2),(.24,.22,.5),.012); cbox('black',(-.2,-.18,0),(.2,.18,.2),.005); BOX((-.24,-.22,0),(.24,.22,.5)); table_lamp(0,0,.5)

def table_lamp(x,y,z):
    lathe('clay',(x,y,z),[(.06,0),(.085,.08),(.05,.2),(.012,.24)],16); tube('brass',(x,y,z+.24),(x,y,z+.33),.008,seg=6); tube('shade',(x,y,z+.29),(x,y,z+.5),.15,.11,20)

def floor_lamp(x,y,z=0):
    tube('black',(x,y,z),(x,y,z+.025),.15,seg=20); tube('black',(x,y,z),(x,y,z+1.45),.012,seg=8); tube('shade',(x,y,z+1.38),(x,y,z+1.68),.22,.17,24)

def curtain(a,b,z0,z1,m='curtain'):
    a,b = Vector((*a,0)),Vector((*b,0)); d = (b-a); L = d.length; d.normalize(); n = Vector((-d.y,d.x,0)); k = max(8,int(L/.035))
    sheet(m,[[a+d*(L*i/k)+n*(.045*sin(i*1.05)*(.75+.25*t))+Vector((0,0,z1-(z1-z0)*t)) for i in range(k+1)] for t in (0,.5,1)])
    tube('black',a+Vector((0,0,z1+.015)),b+Vector((0,0,z1+.015)),.014,seg=6)

def picture(w,h,seed):
    rng = random.Random(seed); box('black',(-w/2,-.035,-h/2),(w/2,0,h/2)); box('ivory',(-w/2+.03,-.038,-h/2+.03),(w/2-.03,-.035,h/2-.03))
    x = -w/2+.12
    for k in range(5):                              # bands of colour, as a sea and its sky
        z0 = -h/2+.1+(h-.2)*k/5; box(rng.choice(('navy','teal','sage','clay','linen','amber')),(x,-.041,z0),(w/2-.12,-.038,z0+(h-.2)/5*rng.uniform(.7,1)))

def plant(x,y,z,h,seed):
    rng = random.Random(seed); lathe('black' if seed%2 else 'concrete',(x,y,z),[(.17,0),(.22,.36),(.2,.36)],20); tube('soil',(x,y,z+.32),(x,y,z+.33),.2,seg=16); BOX((x-.2,y-.2,z),(x+.2,y+.2,z+.5))
    for i in range(15):                             # broad leaves on bent stalks
        a = i*2.4+rng.uniform(-.2,.2); t = h*rng.uniform(.5,1); o = t*rng.uniform(.2,.42); d = Vector((cos(a),sin(a),0)); s = Vector((-d.y,d.x,0))
        p = Vector((x,y,z+.33)); q = p+d*o*.5+Vector((0,0,t*.75)); e = p+d*o+Vector((0,0,t*.9)); tube('leaf',p,q,.008,.006,5); tube('leaf',q,e,.006,.004,5)
        L = h*.24; up = Vector((0,0,1)); prev = None
        for j in range(5):
            u = j/4; c = e+d*L*u-up*L*.55*u*u; w = s*L*.36*sin(pi*(u*.86+.1)); row = (c-w+up*.02,c,c+w+up*.02)
            if prev:
                for k in (0,1): quad2('leaf',prev[k],prev[k+1],row[k+1],row[k])
            prev = row

def screen(w,h):
    cbox('black',(-w/2,-.05,0),(w/2,0,h),.008); box('screen',(-w/2+.015,-.053,.015),(w/2-.015,-.05,h-.015))

def spots(x0,y0,x1,y1,z,nx,ny):
    for i in range(nx):
        for j in range(ny):
            x,y = x0+(x1-x0)*(i+.5)/nx,y0+(y1-y0)*(j+.5)/ny; tube('black',(x,y,z-.012),(x,y,z),.055,seg=14); tube('lamp',(x,y,z-.014),(x,y,z-.011),.036,seg=12)

def pendant(x,y,z,top,r=.16,m='black'):
    tube('black',(x,y,z+.18),(x,y,top),.005,seg=5); lathe(m,(x,y,z),[(r,0),(r*.9,.08),(r*.35,.17),(.02,.19)],20,cap0=False); ball('lamp',(x,y,z+.05),.05,10,6)

def leaf_door(hinge,z,turn,w=1.0):
    with at(*hinge,z,turn):
        cbox('walnut',(0,-.02,.01),(w,.02,DOOR-.06),.005,along=(0,0,1))
        for s in (-1,1): tube('brass',(w-.08,0,1.02),(w-.08,s*.055,1.02),.009,seg=6); tube('brass',(w-.08,s*.055,1.02),(w-.2,s*.055,1.02),.009,seg=6)

def fronts(x0,x1,z0,z1,y,n,m,gap=.004):
    w = (x1-x0)/n
    for i in range(n): cbox(m,(x0+w*i+gap,y-.02,z0+gap),(x0+w*(i+1)-gap,y,z1-gap),.003)

def oakboards(x0,y0,x1,y1,z,seed=3):
    # Boards of three widths, their ends staggered.
    rng = random.Random(seed); y = y0
    while y < y1-.005:
        w = min(.2,y1-y); x = x0-rng.uniform(0,2)
        while x < x1:
            l = rng.uniform(1.6,2.6); a,b = max(x,x0),min(x+l,x1)
            if b-a > .01: quad(rng.choice(('oakfloor','oakfloor','oakfloor2')),(a+.0015,y+.0015,z),(b-.0015,y+.0015,z),(b-.0015,y+w-.0015,z),(a+.0015,y+w-.0015,z),along=(1,0,0))
            x += l
        y += w

def skirting(x0,y0,x1,y1,z,doors=()):
    for ax,c,a,b in (('x',y0,x0,x1),('x',y1,x0,x1),('y',x0,y0,y1),('y',x1,y0,y1)):
        k = a; s = .014 if c in (x0,y0) and not (ax == 'x' and c == y1) and not (ax == 'y' and c == x1) else -.014
        for h0,h1 in [d[2:] for d in sorted(doors) if d[0] == ax and abs(d[1]-c) < .02]+[(b,b)]:
            p,q = sorted((c,c+s))
            if h0-k > .02: box('white',*(((k,p,z),(h0,q,z+.09)) if ax == 'x' else ((p,k,z),(q,h0,z+.09))))
            k = max(k,h1)

def house_rooms():
    f,g = F0+.012,F1+.012
    with zone('salon'), at(46,0,22,-90):
        # ---- floors
        box('tile',(-2.92,-6.85,F0),(2.92,8.85,f)); oakboards(3.08,-6.85,16.85,8.85,f,3); oakboards(-16.85,-6.85,-3.08,1.12,f,4); box('carpet',(-16.85,1.28,F0),(-3.08,8.85,f))
        oakboards(-1.5,-9.38,2.92,5.88,g,5); oakboards(-2.92,-9.38,-1.5,1,g,6); oakboards(3.08,-9.38,17.88,-.88,g,7); oakboards(10.08,-.72,17.88,5.88,g,8); oakboards(-11.88,-9.38,-3.08,-1.58,g,9)
        box('stonetile',(3.08,-.72,F1),(9.92,5.88,g)); box('rubber',(-11.88,-1.42,F1),(-3.08,5.88,g))
        skirting(-16.85,-6.85,-3.08,1.12,f,[('x',-6.85,-16.2,-5.4),('y',-16.85,-6,-.4),('y',-3.08,-4.6,-3.5),('x',1.12,-5.6,-4.5)])
        skirting(-2.92,-6.85,2.92,8.85,f,[('x',-6.85,-1.7,1.7),('x',8.85,-1.2,2.7),('y',-2.92,-4.6,-3.5),('y',-2.92,7.3,8.4),('y',2.92,-5.2,-2.4),('y',2.92,5.4,6.8)])
        skirting(3.08,-9.38,17.88,-.88,g,[('y',3.08,-4.2,-3),('x',-.88,5,6.1),('x',-.88,12.4,13.6),('y',17.88,-8.6,-2.6),('x',-9.38,4,17)])
        skirting(-11.88,-9.38,-3.08,-1.58,g,[('y',-3.08,-3.7,-2.6),('x',-9.38,-11,-4),('y',-11.88,-8.6,-3.4)])
        # ---- doors, all standing open
        leaf_door((-3.12,-4.55),f,178,1.0); leaf_door((-5.55,1.3),f,92,1.0); leaf_door((-3.12,7.35),f,176); leaf_door((-3.12,-3.65),g,178); leaf_door((-3.12,-.85),g,176,1.0)
        leaf_door((3.12,-4.15),g,-88,1.1); leaf_door((6.05,-.7),g,88,1.0)
        # ---- hall
        spots(-1.3,-6.6,2.7,8.6,C0,2,5); down(.6,-4,C0,1.1); down(.7,4.6,C0,1.1)
        cbox('rug2',(-1.1,-5.6,f),(1.5,-1.6,f+.014),.005)
        with at(2.9,1.2,f,-90):
            cbox('walnut',(-1.0,-.4,.62),(1.0,0,.72),.01); BOX((-1,-.4,.3),(1,0,.72))
            for s in (-1,1): box('brass',(s*.85-.02,-.36,0),(s*.85+.02,-.04,.62))
            table_lamp(-.7,-.2,.72); lathe('teal',(.55,-.2,.72),[(.07,0),(.13,.1),(.1,.25),(.04,.33),(.06,.36)],20); books(-.35,.1,-.1,.72,5,.24)
            with at(0,0,1.75): tube('brass',(0,-.03,0),(0,0,0),.5,seg=40); tube('mirror',(0,-.034,0),(0,-.03,0),.47,seg=40)
        plant(2.5,-6.3,f,1.7,3); plant(2.45,7.9,f,1.5,6)
        with at(-2.92,-1.2,f+1.65,90): picture(1.5,1.1,21)
        for k in range(5): pendant(-.2+.28*(k%2),1.6+k*.8,3.1+.5*((k*3)%5)/2,C1,.11,'brass')
        # ---- living room
        spots(3.3,-6.6,16.7,1.6,C0,5,3); down(6.6,-3,C0,1.3); down(13,-3,C0,1.3)
        cbox('greige',(7.2,-5.2,f),(14.8,.6,f+.02),.008)
        with at(11.2,-4.95,f,180): sofa(4.6,'linen')
        with at(14.6,-2.2,f,-90): sofa(3.0,'linen')
        for y in (-3.3,-1.2):
            with at(7.4,y,f,90): sofa(1.05,'leather')
        with at(11,-2.3,f): cbox('stonetop',(-.95,-.5,.3),(.95,.5,.35),.01); cbox('walnut',(-.6,-.3,0),(.6,.3,.3),.01); BOX((-.95,-.5,0),(.95,.5,.35)); books(-.7,-.45,.1,.35,8,.1); lathe('ivory',(.45,.05,.35),[(.06,0),(.16,.05),(.17,.08)],20,cap1=False); lathe('glass',(.1,-.2,.35),[(.05,0),(.055,.16),(.04,.2)],14)
        fire(11.3,2.4,F0+.37,1.0,.13); LIGHT((11.3,.9,1.0),.3)
        for y in (2.12,2.68): box('black',(10.15,y-.012,F0+.33),(12.45,y+.012,F0+.36)); quad2('clear',(10.2,y,F0+.36),(12.4,y,F0+.36),(12.4,y,F0+1.04),(10.2,y,F0+1.04))
        with at(11.3,2.13,F0+1.35): screen(2.5,1.4)
        cbox('concrete',(8.8,1.7,F0+.12),(13.8,2.15,F0+.3),.01); BOX((8.8,1.7,F0),(13.8,2.15,F0+.3))
        with at(14.6,2.15,f): lathe('black',(0,0,0),[(.22,0),(.24,.4),(.23,.4)],18); [tube('bark',(-.13,-.1+k*.05,.3),(.12+.02*k,-.05+k*.04,.62),.035,seg=7) for k in range(4)]
        with at(3.1,.0,f,90): shelves(3.4,2.5,6,41)
        floor_lamp(8.4,-5.3,f); floor_lamp(16.2,.9,f); plant(16.2,-6.2,f,1.9,7); plant(3.7,-6.3,f,1.5,8)
        for a,b in (((4.2,-6.72),(5.3,-6.72)),((15.2,-6.72),(16.3,-6.72)),((16.72,-.4),(16.72,.6))): curtain(a,b,f+.01,C0-.06)
        # ---- kitchen and dining table
        spots(3.3,3.2,16.7,8.6,C0,5,2); down(7.4,6,C0,1.2); down(13.8,6,C0,1.3)
        with at(16.85,5.9,f,-90):                          # counter under the window
            BOX((-2.8,-.64,0),(2.8,0,.92)); box('black',(-2.8,-.56,0),(2.8,0,.1)); box('kitchen',(-2.8,-.6,.1),(2.8,0,.88)); fronts(-2.8,2.8,.12,.62,-.6,8,'kitchen'); fronts(-2.8,2.8,.64,.86,-.6,4,'kitchen')
            cbox('stonetop',(-2.82,-.65,.88),(2.82,0,.92),.006); box('stonetop',(-2.8,-.015,.92),(2.8,0,1.5))
            box('steel',(-.5,-.52,.921),(.3,-.12,.924)); box('black',(-.46,-.48,.924),(.26,-.16,.926)); rope('brass',[(-.1,-.1,.92),(-.1,-.1,1.22),(-.1,-.14,1.28),(-.1,-.22,1.29),(-.1,-.29,1.24)],.014,8)
            for k in range(3): lathe(('clay','ivory','teal')[k],(1.0+k*.22,-.2,.92),[(.06,0),(.07,.13),(.05,.15),(.055,.17)],14)
            cbox('oakfloor',(-1.5,-.3,.92),(-1.1,-.02,.945),.01); cbox('black',(-2.3,-.36,.92),(-1.95,-.08,1.16),.03); box('steel',(-2.26,-.365,1.0),(-1.99,-.36,1.12))
        with at(14.7,8.85,f):                              # tall units: ovens and fridge
            BOX((-2.1,-.64,0),(1.3,0,2.5)); box('kitchen',(-2.1,-.6,.1),(1.3,0,2.5)); box('black',(-2.1,-.56,0),(1.3,0,.1)); fronts(-2.1,-.7,.12,2.48,-.6,2,'kitchen'); fronts(.0,1.3,.12,2.48,-.6,2,'kitchen'); fronts(-.7,0,.12,.7,-.6,1,'kitchen'); fronts(-.7,0,1.95,2.48,-.6,1,'kitchen')
            for z in (.72,1.34):
                cbox('black',(-.68,-.625,z),(-.02,-.6,z+.59),.004); box('screen',(-.58,-.628,z+.05),(-.12,-.625,z+.4)); tube('steel',(-.6,-.665,z+.47),(-.1,-.665,z+.47),.01,seg=6)
            for x in (-1.36,-1.44,.61,.69): tube('brass',(x,-.65,1.0),(x,-.65,1.6),.008,seg=6)
        with at(13.6,5.6,f):                               # the island
            BOX((-1.6,-.55,0),(1.6,.55,.92)); box('walnut',(-1.45,-.4,.0),(1.45,.4,.86),along=(0,0,1)); cbox('stonetop',(-1.6,-.55,.86),(1.6,.55,.92),.006)
            for s in (-1,1): box('stonetop',(s*1.57-.03,-.55,0),(s*1.57+.03,.55,.87))
            box('black',(.35,-.27,.921),(1.15,.27,.925))
            for a,b in ((.55,-.1),(.95,-.1),(.55,.13),(.95,.13)): tube('steel',(a,b,.9255),(a,b,.9262),.085,seg=20)
            lathe('oakfloor',(-.7,0,.92),[(.1,0),(.19,.06),(.2,.09)],20,cap1=False); [ball(m,(-.7+x,y,1.0),.04,10,7) for m,x,y in (('amber',-.06,.02),('amber',.05,.06),('red',.04,-.05),('leaf',-.03,-.07))]
            for x in (-1.0,-.2,.6):
                with at(x,-.95,0,180): cbox('leather',(-.19,-.19,.62),(.19,.19,.69),.03); [tube('black',(a*.12,b*.12,.62),(a*.19,b*.19,0),.011,seg=6) for a in (-1,1) for b in (-1,1)]; [tube('black',(a*.17,-.17,.2),(a*.17,.17,.2),.008,seg=5) for a in (-1,1)]
            for x in (-.9,0,.9): pendant(x,0,1.75,C0-f)
        with at(7.4,5.9,f):
            table(3.4,1.1,.75); [pendant(x,0,1.55,C0-f,.2,'brass') for x in (-1,0,1)]
            for i in range(4):
                for s in (-1,1):
                    with at(-1.2+i*.8,s*.72,0,0 if s > 0 else 180): dining_chair()
                    x,y = -1.2+i*.8,s*.36; tube('ivory',(x,y,.75),(x,y,.762),.13,seg=24); tube('white',(x,y,.762),(x,y,.768),.09,seg=20); [box('steel',(x+q-.006,y-.1,.75),(x+q+.006,y+.1,.754)) for q in (-.18,.17)]
                    lathe('glass',(x+.2,y-s*.16,.75),[(.03,0),(.004,.01),(.004,.09),(.035,.13),(.03,.2)],12)
            lathe('clay',(0,0,.75),[(.06,0),(.12,.09),(.1,.2),(.05,.24)],20); leaves((0,0,1.2),.24,180,77,'leaf',.05)
        for y in (3.4,):
            with at(3.1,3.9,f,90): cbox('walnut',(-1.1,-.45,.12),(1.1,0,.8),.01); BOX((-1.1,-.45,0),(1.1,0,.8)); fronts(-1.08,1.08,.14,.78,-.45,4,'walnut'); table_lamp(-.8,-.22,.8); [lathe('glass',(.3+k*.14,-.2,.8),[(.04,0),(.042,.16),(.016,.23),(.016,.3)],12) for k in range(4)]
            with at(3.09,3.9,f+1.6,90): picture(1.7,1.0,12)
        for a,b in (((4.25,8.72),(5.2,8.72)),((10.4,8.72),(11.35,8.72))): curtain(a,b,f+.01,C0-.06)
        # ---- the General's study
        spots(-16.6,-6.6,-3.3,.9,C0,5,2); down(-7,-2.9,C0,1.0); down(-13,-2.9,C0,1.2)
        with at(-11.2,1.1,f): shelves(7.6,2.75,6,57)
        cbox('rug2',(-14.6,-4.6,f),(-8.6,-.8,f+.014),.005)
        with at(-11.6,-2.2,f):
            cbox('walnut',(-1.2,-.5,.71),(1.2,.5,.77),.012); BOX((-1.2,-.5,0),(1.2,.5,.77)); box('walnut',(-1.15,-.46,.1),(-.55,.44,.71)); box('walnut',(.55,-.46,.1),(1.15,.44,.71)); box('walnut',(-.55,-.44,.25),(.55,-.41,.71))
            cbox('leather',(-.45,.0,.77),(.45,.42,.775),.002); with_screen = at(-.55,-.12,.77,195); with_screen.__enter__(); tube('black',(0,0,0),(0,0,.02),.1,seg=16); tube('black',(0,0,0),(0,0,.16),.015,seg=6)
            with at(0,.0,.14): screen(.62,.36)
            with_screen.__exit__(); table_lamp(.85,-.2,.77); books(.35,.6,-.2,.77,19,.2); cbox('black',(-.2,.1,.775),(.22,.24,.79),.004); tube('brass',(.9,.25,.77),(.9,.25,.8),.05,seg=14)
            with at(0,.95,0): cbox('leather',(-.31,-.28,.42),(.31,.28,.54),.05); cbox('leather',(-.29,.2,.54),(.29,.31,1.24),.05); [cbox('leather',(s*.33-.04,-.2,.62),(s*.33+.04,.2,.68),.02) for s in (-1,1)]; [tube('black',(s*.33,0,.5),(s*.33,0,.62),.015,seg=6) for s in (-1,1)]; tube('steel',(0,0,.08),(0,0,.42),.03); [tube('black',(0,0,.09),(.3*cos(k*TAU/5),.3*sin(k*TAU/5),.05),.02,seg=6) for k in range(5)]
            for s in (-1,1):
                with at(s*.7,-1.35,0,180+s*8): sofa(.95,'leather')
            for s in (-1,1): tube('brass',(s*2.0,1.4,0),(s*2.0,1.4,2.5),.018,seg=8); tube('black',(s*2,1.4,0),(s*2,1.4,.05),.16,seg=18); sheet('navy' if s < 0 else 'red',[[(s*2.0+.05*sin(i*1.3)*(1-j*.1),1.4-.02-.42*i/8*(1-.25*(j/5)),2.4-1.6*j/5) for i in range(9)] for j in range(6)])
        with at(-3.09,-1.2,f+1.65,-90): picture(1.8,1.2,31)
        with at(-4.1,.4,f): lathe('walnut',(0,0,0),[(.2,0),(.03,.06),(.03,.6),(.3,.7),(.32,.72)],20,cap1=False); ball('sea',(0,0,.95),.3,28,18); [blob('sage',(.27*cos(a)*cos(b),.27*sin(a)*cos(b),.95+.27*sin(b)),.09,.09,.08,int(a*9),9,6,.2,-1) for a,b in ((.3,.3),(1.6,-.2),(2.9,.6),(4.2,.1),(5.3,-.5))]
        plant(-16.2,-6.2,f,1.9,9); plant(-3.7,-6.2,f,1.4,10)
        for a,b in (((-16.1,-6.72),(-15,-6.72)),((-6.6,-6.72),(-5.5,-6.72)),((-16.72,-.5),(-16.72,-1.5))): curtain(a,b,f+.01,C0-.06)
        # ---- the briefing room
        spots(-16.6,1.6,-3.3,8.6,C0,4,2); down(-7,5,C0,1.0); down(-13,5,C0,1.0)
        with at(-10,5.1,f):
            table(5.2,1.5,.75,'walnut'); box('screen',(-1.3,-.5,.751),(1.3,.5,.753))      # a map of the coast lit from below
            for x,y,r in ((-.5,.1,.3),(.1,-.12,.42),(.7,.2,.2)): blob('sage',(x,y,.745),r,r*.7,.025,int(x*9+20),18,6,.3,-1)
            for i in range(5):
                for s in (-1,1):
                    with at(-2+i*1.0,s*1.05,0,0 if s > 0 else 180): dining_chair('leather')
            for x in (-1.6,0,1.6): pendant(x,0,1.7,C0-f,.22)
        for y in (3.1,5.1,7.1):
            with at(-16.84,y,f+1.0,90): screen(1.85,1.05)
        with at(-10.5,8.84,f): cbox('kitchen',(-3,-.45,0),(3,0,.8),.01); BOX((-3,-.45,0),(3,0,.8)); fronts(-2.98,2.98,.06,.78,-.45,6,'kitchen'); cbox('black',(1.6,-.36,.8),(2.0,-.05,1.2),.03); [tube('white',(1.0+k*.11,-.25,.8),(1.0+k*.11,-.25,.89),.035,.042,14) for k in range(4)]
        with at(-12.5,1.29,f+1.7,180): box('ivory',(-2.4,-.02,-.8),(2.4,0,.8)); box('sea',(-2.3,-.024,-.7),(2.3,-.02,.7)); [box('sage',(-2+x,-.03,-.5+z),(-2+x+w,-.024,-.5+z+h)) for x,z,w,h in ((.2,.3,1.2,.5),(1.2,.1,.9,.45),(2.3,.5,1.1,.4),(3.1,.05,.5,.3))]; [ball('red',(x,-.03,z),.025,8,5) for x,z in ((-1.1,.2),(.3,.3),(1.4,-.2))]
    with zone('upper'), at(46,0,22,-90):
        # ---- landing
        spots(-1.3,-9.2,2.7,5.6,C1,1,5); down(.8,-6,C1,1.0); down(.8,2.4,C1,1.0)
        for x in (-1.2,1.3):
            with at(x,-7.4,g,90 if x < 0 else -90): sofa(1.05,'sagecloth')
        with at(0,-7.4,g): tube('walnut',(0,0,.0),(0,0,.42),.05,.05,12); tube('stonetop',(0,0,.42),(0,0,.45),.33,seg=28); lathe('ivory',(0,0,.45),[(.04,0),(.08,.07),(.03,.16)],14)
        with at(2.9,1.6,g,-90): shelves(3.6,2.3,6,71)
        with at(-2.9,-6.4,g+1.6,90): picture(1.6,1.1,41)
        plant(-2.1,-8.7,g,1.15,12)
        # ---- the bedroom
        spots(3.3,-9.2,17.6,-1.1,C1,5,2); down(7.2,-5,C1,1.0); down(13.5,-5,C1,1.1)
        box('walnut',(7.2,-.92,g),(11.8,-.885,C1),along=(0,0,1)); [box('black',(7.2+k*.46,-.925,g),(7.206+k*.46,-.92,C1)) for k in range(11)]
        cbox('greige',(7.2,-4.4,g),(11.8,-1.5,g+.02),.008)
        with at(9.5,-1.02,g): bed(2.0)
        with at(9.5,-3.6,g): cbox('leather',(-.8,-.24,.3),(.8,.24,.46),.05); [box('black',(s*.65-.02,-.2,0),(s*.65+.02,.2,.3)) for s in (-1,1)]; BOX((-.8,-.24,0),(.8,.24,.46))
        with at(15.6,-7,g,-40): sofa(1.1,'sagecloth')
        with at(14.3,-7.9,g,140): sofa(1.1,'sagecloth')
        floor_lamp(16.9,-8.6,g); plant(17.2,-1.6,g,1.7,14)
        with at(3.1,-6.8,g,90): cbox('walnut',(-1.2,-.42,.2),(1.2,0,.62),.01); BOX((-1.2,-.42,0),(1.2,0,.62)); fronts(-1.18,1.18,.22,.6,-.42,3,'walnut'); tube('black',(0,-.2,0),(0,-.2,.2),.3,seg=16)
        with at(3.09,-6.8,g+1.0,90): screen(1.7,.96)
        for a,b in (((4.1,-9.25),(5.4,-9.25)),((15.7,-9.25),(16.9,-9.25)),((17.75,-3.7),(17.75,-2.7))): curtain(a,b,g+.01,C1-.05)
        # ---- the bathroom
        spots(3.3,-.5,9.7,5.7,C1,3,2); down(6.5,2.8,C1,1.3)
        for z in range(4): box('black',(9.905,-.72,F1+.75*z+.0),(9.915,5.88,F1+.75*z+.004))
        with at(6.5,4.7,g):                                # a bath that stands free under the window
            prof = [(.0,.12),(.62,.12),(.72,.2),(.8,.56),(.84,.58),(.86,.58),(.8,.3),(.7,.0),(.0,.0)]
            XF.append(XF[-1] @ Matrix.Diagonal((1.05,.5,1,1))); lathe('porcelain',(0,0,0),prof[:5],36,False,False); lathe('porcelain',(0,0,0),[(r,z) for r,z in reversed(prof[4:])],36,False,False); tube('water',(0,0,.4),(0,0,.402),.76,seg=36); XF.pop(); BOX((-.88,-.42,0),(.88,.42,.58))
            rope('brass',[(1.1,0,0),(1.1,0,.95),(1.05,0,1.0),(.85,0,1.0),(.8,0,.95)],.017,8)
        with at(9.9,1.4,g,-90):
            cbox('walnut',(-1.3,-.5,.45),(1.3,0,.8),.01); BOX((-1.3,-.5,0),(1.3,0,.85)); cbox('stonetop',(-1.32,-.52,.8),(1.32,0,.84),.006); fronts(-1.28,1.28,.47,.78,-.5,4,'walnut')
            for s in (-1,1): lathe('porcelain',(s*.65,-.26,.84),[(.12,0),(.21,.1),(.215,.12),(.19,.11),(.1,.02)],28,True,True); rope('brass',[(s*.65,-.05,1.1),(s*.65,-.2,1.1),(s*.65,-.24,1.06)],.013,8)
            box('mirror',(-1.2,-.02,1.05),(1.2,-.005,2.0)); box('lamp',(-1.2,-.03,2.0),(1.2,-.005,2.025)); lathe('clay',(0,-.15,.84),[(.035,0),(.04,.12),(.015,.15)],12)
        with at(3.1,1.7,g,90):
            cbox('porcelain',(-.19,-.56,.2),(.19,0,.4),.08); cbox('porcelain',(-.2,-.57,.4),(.2,-.04,.435),.015); box('stonetile',(-.5,-.02,0),(.5,.0,1.15)); box('steel',(-.12,-.03,.95),(.12,-.02,1.08)); BOX((-.2,-.57,0),(.2,0,.43))
        for u in ((3.12,3.3),):                            # the shower behind a sheet of glass
            quad2('clear',(3.1,3.2,g),(4.9,3.2,g),(4.9,3.2,g+2.1),(3.1,3.2,g+2.1)); BOX((3.1,3.17,g),(4.9,3.23,g+2.1)); box('steel',(3.1,3.19,g+2.1),(4.9,3.21,g+2.12)); box('black',(3.4,4.5,g),(4.4,4.55,g+.004))
            tube('brass',(3.1,4.6,g+2.2),(3.6,4.6,g+2.2),.012,seg=8); tube('brass',(3.6,4.6,g+2.18),(3.6,4.6,g+2.2),.15,seg=24); tube('brass',(3.12,4.6,g+1.0),(3.12,4.6,g+2.2),.01,seg=6); tube('brass',(3.1,4.6,g+1.05),(3.17,4.6,g+1.05),.035,seg=12)
        cbox('rug2',(5.4,3.1,g),(7.6,3.9,g+.015),.005)
        with at(8.4,4.9,g): tube('steel',(-.3,0,0),(-.3,0,1.0),.012,seg=6); tube('steel',(.3,0,0),(.3,0,1.0),.012,seg=6); [tube('steel',(-.3,0,z),(.3,0,z),.01,seg=6) for z in (.45,.72,1.0)]; [box('white',(-.25,s*.012-.008,z),(.25,s*.012+.008,1.01)) for s,z in ((-1,.55),(1,.62))]
        # ---- the dressing room
        spots(10.3,-.5,17.7,5.7,C1,3,2); down(14,2.6,C1,1.1)
        with at(14,5.86,g):
            BOX((-3.6,-.6,0),(3.6,0,2.6)); box('walnut',(-3.6,-.03,0),(3.6,0,2.6)); rng = random.Random(8)
            for i in range(7):
                x = -3.6+i*1.194; box('walnut',(x,-.6,0),(x+.035,-.03,2.6),along=(0,0,1))
                if i == 6: break
                for z in (0,.42,2.25,2.565): box('walnut',(x,-.6,z),(x+1.19,-.03,z+.035))
                box('lamp',(x+.05,-.05,2.2),(x+1.15,-.04,2.215))
                if i%3 != 2:
                    tube('brass',(x+.04,-.3,2.05),(x+1.18,-.3,2.05),.012,seg=8); q = x+.1
                    while q < x+1.08:
                        w = rng.uniform(.05,.09); l = rng.uniform(.8,1.25); cbox(rng.choice(('drab','drab','navy','white','charcoal','linen','black')),(q,-.53,2.0-l),(q+w*.75,-.08,2.0),.02); tube('steel',(q+w*.35,-.3,2.0),(q+w*.35,-.3,2.06),.003,seg=4); q += w
                    for k in range(4): cbox('black',(x+.14+k*.26,-.5,.036),(x+.23+k*.26,-.2,.12),.03)
                else:
                    for z in (.8,1.15,1.5,1.85): box('walnut',(x,-.6,z),(x+1.19,-.03,z+.025)); [cbox(rng.choice(('linen','white','navy','drab','sagecloth')),(x+.08+k*.37,-.48,z+.026),(x+.4+k*.37,-.12,z+rng.uniform(.1,.24)),.02) for k in range(3)]
        with at(14,2.4,g): cbox('walnut',(-.9,-.45,0),(.9,.45,.86),.01); cbox('stonetop',(-.92,-.47,.86),(.92,.47,.89),.005); fronts(-.88,.88,.04,.84,-.45,3,'walnut'); BOX((-.92,-.47,0),(.92,.47,.89)); box('drab',(-.4,-.2,.89),(-.05,.1,.96)); star(.4,0,.905,.09)
        with at(17.86,-.0,g+.05,-90): box('mirror',(-.45,-.03,0),(.45,-.02,2.1)); box('brass',(-.47,-.02,-.02),(.47,0,2.12))
        # ---- the guest room
        spots(-11.6,-9.2,-3.3,-1.8,C1,3,2); down(-7.5,-5.4,C1,1.1)
        cbox('rug2',(-9.6,-5.2,g),(-5.6,-2,g+.014),.005)
        with at(-7.6,-1.68,g): bed(1.6,'white','sagecloth')
        with at(-7.6,-1.6,g+1.75): picture(1.4,.7,51)
        with at(-10.9,-8.2,g,140): sofa(1.05,'linen')
        with at(-3.1,-6.9,g,-90): cbox('oakfloor',(-.8,-.55,.72),(.8,0,.76),.008); [box('black',(s*.75-.02,-.5,0),(s*.75+.02,-.04,.72)) for s in (-1,1)]; BOX((-.8,-.55,.4),(.8,0,.76)); table_lamp(-.55,-.2,.76); books(.2,.6,-.05,.76,33,.24)
        with at(-3.95,-6.9,g,90): dining_chair('sagecloth')
        with at(-11.86,-2.5,g,90): cbox('walnut',(-.8,-.6,0),(.8,0,2.3),.01); fronts(-.78,.78,.05,2.28,-.6,3,'walnut'); BOX((-.8,-.6,0),(.8,0,2.3))
        for a,b in (((-10.9,-9.25),(-9.9,-9.25)),((-5.1,-9.25),(-4.1,-9.25)),((-11.75,-3.6),(-11.75,-4.5))): curtain(a,b,g+.01,C1-.05)
        # ---- the gym
        spots(-11.6,-1.2,-3.3,5.7,C1,3,2); down(-7.5,2.4,C1,1.2)
        box('mirror',(-11.875,.2,g+.2),(-11.865,5.2,g+2.3))
        for x in (-9.4,-7.6):
            with at(x,3.6,g,180):                           # treadmills that look out to sea
                cbox('black',(-.4,-.95,.02),(.4,.95,.2),.03); box('rubber',(-.27,-.85,.2),(.27,.7,.206)); BOX((-.4,-.95,0),(.4,.95,.21)); [tube('steel',(s*.38,-.8,.15),(s*.38,-.62,1.2),.025,seg=8) for s in (-1,1)]; [tube('black',(s*.38,-.64,1.12),(s*.38,-.1,1.0),.022,seg=8) for s in (-1,1)]
                with at(0,-.66,1.15): cbox('black',(-.42,-.05,0),(.42,.03,.32),.03); box('screen',(-.3,.031,.05),(.3,.034,.28))
        with at(-5.2,2.2,g): cbox('leather',(-.15,-.65,.4),(.15,.65,.5),.04); [box('black',(-.2,y-.03,0),(.2,y+.03,.4)) for y in (-.5,.5)]; [tube('steel',(s*.55,.55,0),(s*.55,.55,1.1),.03,seg=8) for s in (-1,1)]; tube('steel',(-1.05,.52,1.1),(1.05,.52,1.1),.014,seg=8); [tube('black',(s*(.8+.05*k),.52,1.1),(s*(.84+.05*k),.52,1.1),.22-.05*k,seg=26) for s in (-1,1) for k in range(3)]; BOX((-.2,-.65,0),(.2,.65,.5))
        with at(-7.4,-1.4,g,180):
            for r,z in enumerate((.35,.75)):
                box('black',(-1.1,-.42+.1*r,z),(1.1,-.12+.1*r,z+.03))
                for i in range(7): x = -.95+i*.31; tube('steel',(x-.07,-.27+.1*r,z+.09),(x+.07,-.27+.1*r,z+.09),.014,seg=6); [tube('black',(x+s*.06,-.27+.1*r,z+.09),(x+s*.12,-.27+.1*r,z+.09),.055+.003*i,seg=8) for s in (-1,1)]
            for s in (-1,1): box('black',(s*1.08-.02,-.42,0),(s*1.08+.02,-.02,.85))
            BOX((-1.1,-.42,0),(1.1,0,.85))
        for k,m in enumerate(('teal','amber')): tube(m,(-4.0-k*.25,5.4,g),(-4.0-k*.25,5.4,g+.62),.07,seg=16)
    with zone('salon'), at(46,0,22,-90):
        # ---- outside: chairs under the overhang, the roof terrace with its fire
        with at(12.6,-8.7,F0): table(1.8,.8,.72)
        for x in (12.0,13.2):
            for s in (-1,1):
                with at(x,-8.7+s*.75,F0,0 if s > 0 else 180): dining_chair('linen')
        down(12.6,-8.7,C0,.8); down(0,-8.7,C0,.9); down(-9,-8.7,C0,.7)
        with at(-14.5,.2,F1):
            solid('concrete',(-.9,-.6,0),(.9,.6,.36)); cbox('black',(-.7,-.4,.36),(.7,.4,.39),.01); fire(0,0,.42,.55,.28); LIGHT((0,0,1.2),.5)
            with at(0,2.3): sofa(3.4)
            with at(0,-2.3,0,180): sofa(3.4)
        for y in (-5.8,):
            solid('concrete',(-16.8,y-.45,F1),(-12.6,y+.45,F1+.5)); [tuft(-16.5+i*.19,y+.2*sin(i*2.1),F1+.5,.7,500+i,n=9) for i in range(20)]
        solid('concrete',(3.2,8.2,F1),(17.4,8.85,F1+.5)); [tuft(3.4+i*.21,8.5+.15*sin(i*2.7),F1+.5,.65,560+i,n=9) for i in range(66)]
        for x in (6,8.2,13,15.2):                           # loungers behind the house
            with at(x,7.1,F1,0): cbox('cedar',(-.33,-.6,.2),(.33,.75,.26),.01); cbox('linen',(-.31,-.58,.26),(.31,.3,.34),.03); quad2('linen',(-.31,.3,.33),(.31,.3,.33),(.31,.78,.72),(-.31,.78,.72)); [box('black',(a*.28-.02,b-.02,0),(a*.28+.02,b+.02,.2)) for a in (-1,1) for b in (-.5,.6)]; BOX((-.33,-.6,0),(.33,.75,.34))

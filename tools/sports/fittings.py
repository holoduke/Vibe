"""Moulded seats, hanging nets, cloth and the loose things a club has standing about. Executed by make_club.py."""


def shell_seat(m, x, y, z, w=.5):
    # A blow-moulded stadium seat: rolled front lip, dished pan, back curved round the sitter. Faces -Y.
    prof = [(-.225,-.055),(-.225,.0),(-.03,-.016),(.12,-.004),(.182,.06),(.212,.2),(.245,.352)]
    grid = []
    for k,(b,h) in enumerate(prof):
        row = []
        for i in range(5):
            s = (i-2)/2
            back = max(0,min(1,(k-3)/2))
            side = s*w/2*(1-.10*(k==0)-.13*max(0,k-5))
            row.append((x+side, y+b-.055*back*s*s, z+h+(.030*(1-back)*s*s if k else 0)))
        grid.append(row)
    sheet(m,grid)
    beam('iron',(x,y+.03,z-.022),(x,y+.215,z+.21),.05,.022,0)


def strand(m, pts, face, w=.007):
    # One cord of a net: a two-sided tape that lies in the net's own surface.
    face = Vector(face)
    P = [Vector(p) for p in pts]
    for a,b in zip(P[:-1],P[1:]):
        d = b-a
        if d.length < 1e-4:
            continue
        s = d.cross(face).normalized()*w/2
        quad2(m,a-s,b-s,b+s,a+s)


def hung_net(m, o, u, v, face, step=.17, belly=.1, w=.007, seg=.42):
    # A diamond mesh over the parallelogram o + s*u + t*v, bellied along `face` and still tied at its edges.
    o,u,v,face = Vector(o),Vector(u),Vector(v),Vector(face)
    U,V = u.length,v.length
    def at_(a,b):
        s,t = a/U,b/V
        return o+u*s+v*t+face*(belly*4*s*(1-s)*4*t*(1-t)*.5+belly*.18*sin(3.1*a)*sin(pi*t))
    n = math.ceil((U+V)/step)
    for side in (0,1):
        for i in range(1,n):
            c = (U+V)*i/n
            a0,a1 = max(0,c-V),min(U,c)
            if a1-a0 < .02:
                continue
            k = max(1,math.ceil((a1-a0)/seg))
            pts = []
            for j in range(k+1):
                a = a0+(a1-a0)*j/k
                b = c-a
                pts.append(at_(U-a if side else a,b))
            strand(m,pts,face,w)


def flag(x, y, z, turn):
    # A corner flag caught by the sea wind.
    with at(x,y,z,turn):
        grid = [[(.018+.44*i/6,.05*sin(i*1.15+j*.35)*i/6,.31*(1-j/3)-.055*(i/6)**2) for i in range(7)] for j in range(4)]
        sheet('orange',grid)


def windscreen(length, z0, z1, words=None):
    # Woven screen laced to the inside of a fence. It hangs a little between its ties.
    n = max(4,round(length/1.5))
    grid = [[(length*(i/n-.5),-.07-.03*(i%2)*(1-abs(j-1)),z0+(z1-z0)*j/2-(.018*(i%2) if j==2 else 0)) for i in range(n+1)] for j in range(3)]
    sheet('screenet',grid)
    if words:
        sign(words,0,-.125,(z0+z1)/2-.18,.52,'paint',depth=.002)
    with close():
        for i in range(n+1):
            for z in (z0,z1):
                tube('steel',(length*(i/n-.5),-.078,z-.02),(length*(i/n-.5),-.078,z+.02),.011,seg=6)


def bag(m, x, y, turn=0, l=.68):
    # A slumped holdall with end pockets, webbing and two carrying straps.
    with at(x,y,.0,turn):
        grid = []
        for i in range(9):
            t = i/4-1
            r = 1-.16*t**4
            grid.append([(t*l/2, .165*r*cos(a)*(1+.05*sin(4*t+a)), .15+(.15*r if sin(a)>0 else .147)*sin(a)-.022*(1-t*t)*max(0,sin(a)))
                         for a in [TAU*j/12 for j in range(13)]])
        sheet(m,grid,False)
        for s in (-1,1):
            ring = grid[0 if s<0 else 8]
            for j in range(12):
                a,b = (ring[j],ring[j+1]) if s>0 else (ring[j+1],ring[j])
                tri('ink',(s*l*.51,0,.15),a,b)
            rope('ink',[(-.13,s*.155,.17),(-.12,s*.15,.30),(-.05,s*.06,.40),(.05,s*.06,.40),(.12,s*.15,.30),(.13,s*.155,.17)],.011,5)


def bottle(m, x, y, z, h=.23):
    lathe(m,(x,y,z),[(.030,0),(.036,.01),(.036,h*.36),(.031,h*.46),(.036,h*.56),(.036,h*.74),(.017,h*.87)],10)
    lathe('ink',(x,y,z),[(.019,h*.87),(.019,h*.95),(.009,h*.96),(.009,h)],8)


def cooler(x, y, z=0):
    lathe('orange',(x,y,z),[(.17,0),(.19,.025),(.19,.42),(.182,.44)],20)
    lathe('paint',(x,y,z),[(.196,.44),(.2,.47),(.196,.52),(.05,.545)],20)
    block('ink',x,y-.2,z+.07,.045,.05,.055,.008)
    for i in range(4):
        lathe('paint',(x+.31+.0*i,y,z+.035*i),[(.026,0),(.036,.095)],9,cap1=False)


def towel(m, x, y, z, w=.46, turn=0):
    # Thrown over a rail or the back of a bench, one end longer than the other.
    with at(x,y,z,turn):
        path = [(-.032,-.41),(-.041,-.2),(-.036,-.03),(0,.016),(.036,-.03),(.045,-.16),(.036,-.29)]
        sheet(m,[[(w*(i/6-.5)*(1+.02*sin(j*2)),b+.012*sin(i*1.9+j),h) for i in range(7)] for j,(b,h) in enumerate(path)])


def hopper(x, y, turn=0):
    # A wire ball basket on folding legs, full of practice balls.
    with at(x,y,0,turn):
        for s in (-1,1):
            for j in (-1,1):
                tube('steel',(s*.17,j*.13,.86),(s*.19,j*.15,.02),.009,seg=6)
                tube('steel',(s*.17,j*.13,.86),(-s*.17,j*.13,.86),.007,seg=6)
        for z in (.46,.56,.66,.76):
            for s in (-1,1):
                tube('steel',(-.17,s*.13,z),(.17,s*.13,z),.004,seg=5)
                tube('steel',(s*.17,-.13,z),(s*.17,.13,z),.004,seg=5)
        for i in range(7):
            for s in (-1,1):
                tube('steel',(-.17+i*.0567,s*.13,.46),(-.17+i*.0567,s*.13,.76),.003,seg=4,caps=False)
        flat('steel',0,0,.34,.26,.462)
        rnd = random.Random(7)
        for k in range(3):
            for i in range(4):
                for j in range(3):
                    if k==2 or i in (0,3) or j in (0,2):
                        ball("lemon",(-.12+i*.08+rnd.uniform(-.01,.01),-.075+j*.075+rnd.uniform(-.008,.008),.5+k*.062),.033,7,5)


def parasol(x, y, h=2.95, r=1.35):
    tube('honey',(x,y,.1),(x,y,h),.026,seg=10)
    lathe('stone',(x,y,0),[(.27,0),(.27,.05),(.22,.09),(.05,.1)],18)
    n = 16
    rings = []
    for k in range(5):
        t = k/4
        rings.append([(x+cos(TAU*i/n)*r*t*(1-.035*(i%2)*t),y+sin(TAU*i/n)*r*t*(1-.035*(i%2)*t),h-.46*t**1.35-.035*(i%2)*t) for i in range(n+1)])
    rings.append([(p[0],p[1],p[2]-.13) for p in rings[-1]])
    for i in range(0,n,4):
        for part in range(2):
            sheet('canvas' if part else 'green',[row[i+2*part:i+2*part+3] for row in rings])
    for i in range(0,n,2):
        a = TAU*i/n
        tube('honey',(x,y,h-.06),(x+cos(a)*r*.97,y+sin(a)*r*.97,h-.47),.009,seg=5)


def racket(x, y, z, turn=0):
    # Flat on its side, strings and all.
    with at(x,y,z,turn):
        ring = [(.13*cos(TAU*i/20),.17*sin(TAU*i/20),0) for i in range(21)]
        rope('blue',ring,.009,6)
        for i in range(-5,6):
            a = i*.022
            e = .165*math.sqrt(max(0,1-(a/.13)**2))
            strand('paint',[(a,-e,0),(a,e,0)],(0,0,1),.003)
        for i in range(-6,7):
            b = i*.025
            e = .126*math.sqrt(max(0,1-(b/.17)**2))
            strand('paint',[(-e,b,0),(e,b,0)],(0,0,1),.003)
        for s in (-1,1):
            tube('blue',(s*.06,-.15,0),(0,-.29,0),.008,seg=6)
        tube('ink',(0,-.28,0),(0,-.51,0),.016,seg=8)


def kettlebell(x, y, z, r):
    ball('ink',(x,y,z+r*.93),r,14,8)
    rope('steel',[(x-.6*r,y,z+1.55*r),(x-.68*r,y,z+2.15*r),(x-.36*r,y,z+2.5*r),(x+.36*r,y,z+2.5*r),(x+.68*r,y,z+2.15*r),(x+.6*r,y,z+1.55*r)],.16*r,8)


def cable_station():
    # Two weight stacks, guide rods, pulleys and a pull-down seat.
    for s in (-1,1):
        x = s*1.02
        for j in (-1,1):
            block('iron',x,j*.29,.0,.075,.09,2.28,.012)
            block('rubber',x,j*.29,0,.17,.16,.03,.008)
            tube('steel',(x-.07*j,0,.08),(x-.07*j,0,2.14),.012,seg=8)
        block('iron',x,0,2.2,.085,.68,.09,.012)
        for i in range(17):
            block('ink',x,0,.1+i*.045,.2,.36,.041,.006)
            block('paint',x-s*.102,0,.112+i*.045,.004,.06,.016)
        tube('orange',(x-s*.1,0,.60),(x-s*.17,0,.60),.012,seg=8)
        tube('steel',(x-s*.16,-.33,1.72),(x-s*.16,.33,1.72),.012,seg=8)
        with at(x-s*.09,-.3,0,90):
            tube('ink',(0,-.02,2.12),(0,.02,2.12),.062,seg=16)
        tube('ink',(x-s*.09,-.3,2.06),(x-s*.09,-.34,1.12),.005,seg=5)
        # The handle: a stirrup on its cable.
        c = (x-s*.09,-.34,1.0)
        rope('steel',[(c[0]-.055,c[1],1.0),(c[0]-.045,c[1],1.08),(c[0],c[1],1.13),(c[0]+.045,c[1],1.08),(c[0]+.055,c[1],1.0)],.006,6)
        tube('rubber',(c[0]-.06,c[1],1.0),(c[0]+.06,c[1],1.0),.016,seg=10)
    block('iron',0,.02,2.24,2.1,.09,.09,.012)
    rope('steel',[(-.62,-.16,1.90),(-.46,-.16,1.99),(.46,-.16,1.99),(.62,-.16,1.90)],.014,8)
    tube('ink',(0,-.16,1.99),(0,-.02,2.22),.005,seg=5)
    block('blue',0,-.18,.47,.33,.37,.08,.03)
    block('iron',0,-.05,.0,.08,.9,.06,.01)
    block('iron',0,-.12,.06,.075,.075,.42,.01)
    BOX((-1.13,-.36,0),(1.13,.36,2.3))


def bell_rack():
    for z in (.32,.72):
        block('ink',0,0,z,1.9,.36,.035,.008)
        block('orange',0,-.18,z,1.9,.012,.036)
    for s in (-1,1):
        beam('iron',(s*.93,-.12,0),(s*.93,.12,1.02),.055,.06)
    for i in range(7):
        kettlebell(-.78+i*.26,0,.355,.072+.006*i)
    for i in range(6):
        ball(('orange','teal','ink')[i%3],(-.75+i*.3,0,.755+.13),.13,16,10)
    BOX((-.96,-.22,0),(.96,.22,1.05))


def officials():
    # The scorer's table with its cloth, monitors, shot-clock box and chairs for both benches.
    block('ink',0,0,.70,3.2,.62,.035,.01)
    grid = [[(3.2*(i/24-.5),-.315-.014*(i%2)*(j/2),.70-.62*j/2) for i in range(25)] for j in range(3)]
    sheet('green',grid)
    sign('WEST COURT',0,-.338,.31,.24,'paint',depth=.002)
    for s in (-1,1):
        block('iron',s*1.45,.1,0,.06,.4,.7)
        block('ink',s*.82,.02,.735,.22,.16,.012,.004)
        beam('iron',(s*.82,.04,.74),(s*.82,.04,.86),.04,.02,0)
        block('ink',s*.82,.03,.82,.5,.028,.3,.01)
        block('screen',s*.82,.047,.835,.47,.004,.27)
    block('timer',0,-.1,.735,.26,.1,.13,.012)
    for i in range(3):
        bottle(('teal','orange','blue')[i],-.3+i*.13,.12,.735)
    for i in range(4):
        shell_seat('ink',-1.2+i*.8,.72,.46)
        for s in (-1,1):
            for j in (-1,1):
                tube('steel',(-1.2+i*.8+s*.17,.72+j*.13,.45),(-1.2+i*.8+s*.21,.72+j*.2,0),.011,seg=6)
    BOX((-1.62,-.34,0),(1.62,.34,.74))


def team_row(m):
    for i in range(8):
        x = (i-3.5)*.62
        shell_seat(m,x,0,.45)
        tube('steel',(x,.0,.44),(x,.0,.19),.02,seg=8)
    block('iron',0,0,.13,5.1,.075,.06,.01)
    for s in (-1,1):
        block('iron',s*1.8,0,0,.07,.5,.13,.01)
    BOX((-2.55,-.25,0),(2.55,.28,.82))


def pennant(x, y, z, turn, m, words, h=3.0, w=1.35):
    with at(x,y,z,turn):
        tube('bronze',(-w*.54,0,0),(w*.54,0,0),.02,seg=8)
        grid = [[(w*(i/8-.5),.05*sin(i*.9+j*.5)*j/6,-h*j/6-(.32*(1-abs(i/4-1)) if j==6 else 0)) for i in range(9)] for j in range(7)]
        sheet(m,grid)
        for k,word in enumerate(words):
            for f in (0,180):
                with at(0,0,0,f):
                    sign(word,0,-.066,-.86-.55*k,.36 if k else .5,'paint',depth=.002,limit=w*.8)


def bike_rack(n=6):
    for i in range(n):
        x = (i-(n-1)/2)*.8
        rope('steel',[(x,-.38,0),(x,-.38,.62),(x,-.33,.76),(x,-.22,.82),(x,.22,.82),(x,.33,.76),(x,.38,.62),(x,.38,0)],.024,10)
        for s in (-1,1):
            lathe('steel',(x,s*.38,0),[(.062,0),(.062,.012),(.027,.02)],12)
    BOX((-n*.4,-.4,0),(n*.4,.4,.84))


def bin_(x, y):
    lathe('iron',(x,y,0),[(.2,0),(.2,.06),(.235,.07),(.25,.78),(.262,.79),(.262,.83),(.17,.83),(.165,.6)],20,cap1=False)
    for i in range(20):
        a = TAU*i/20
        beam('honey',(x+.243*cos(a),y+.243*sin(a),.12),(x+.258*cos(a),y+.258*sin(a),.74),.05,.05,0)
    BOX((x-.26,y-.26,0),(x+.26,y+.26,.84))


def fountain(x, y, turn):
    with at(x,y,0,turn):
        block('basalt',0,0,0,.36,.34,.86,.04)
        lathe('steel',(0,-.03,.86),[(.12,0),(.2,.05),(.215,.075),(.2,.075),(.11,.02),(.02,.012)],24)
        rope('steel',[(.13,.05,.92),(.13,.05,1.03),(.09,.03,1.07),(.04,.0,1.05)],.011,8)
        block('bronze',0,-.172,.62,.12,.02,.05,.008)
        block('steel',0,-.2,.3,.24,.12,.025,.01)
        BOX((-.22,-.26,0),(.22,.2,.95))

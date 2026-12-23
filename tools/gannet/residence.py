# Blender procedures shared by the three Gannet Rock streams.
# See make_gannet.py for the export. Coordinates here are metres above the
# quay. Inside villa(), local -Y faces the harbour and X points south.
# The house, its walls and towers are modern since 2026-12-23: the classical villa of before is in the history.
def lit_room(seed,floor,on):
    # Which rooms the shader lights at night goes by their number (interior_window.glsl iw_hash): take one that is lit, or not.
    def h(x,y):
        q = [(x*.1031)%1,(y*.1030)%1,(x*.0973)%1]
        d = q[0]*(q[1]+33.33)+q[1]*(q[2]+33.33)+q[2]*(q[0]+33.33)
        q = [v+d for v in q]
        return ((q[0]+q[1])*q[2])%1
    k = seed%60
    while (h(k,floor) < .3) != on or .3 <= h(k,floor) < .4: k += 1
    return k

def glazing(a,b,z0,z1,m,bay=1.8,frame=True,floor=17):
    # A wall of glass from a to b (seen from outside: left to right). `rooms` has furnished rooms behind it that the
    # shader draws, one per 5.4 m; `clear` is looked through.
    a,b = Vector((a[0],a[1],0)),Vector((b[0],b[1],0))
    d = b-a
    L = d.length
    d.normalize()
    n = Vector((d.y,-d.x,0))
    up = Vector((0,0,1))
    A,B,C,D = a+up*z0,b+up*z0,b+up*z1,a+up*z1
    if far: m = 'rooms'
    if m == 'rooms':
        r = max(1,round(L/5.4))
        for i in range(r):
            k = lit_room(int(a.x*3+a.y*7+z0)+11*i,floor,(i+int(z0)+floor)%3 != 1)
            p,q = A+d*(L*i/r),A+d*(L*(i+1)/r)
            t = up*(z1-z0)
            uv = ((k+.01,floor+.03),(k+.99,floor+.03),(k+.99,floor+.97),(k+.01,floor+.97))
            tri(m,p,q,q+t,uv=(uv[0],uv[1],uv[2]))
            tri(m,p,q+t,p+t,uv=(uv[0],uv[2],uv[3]))
    else:
        quad(m,A,B,C,D)
    if far or not frame: return
    c = max(1,round(L/bay))
    for i in range(c+1):
        p = a+d*(L*i/c)
        beam('bronze',p+up*z0+n*.02,p+up*z1+n*.02,.055,.13,0)
    for z in (z0+.04,z1-.05): beam('bronze',a+up*z+n*.02,b+up*z+n*.02,.13,.09,0)

def balustrade(pts,z):
    for a,b in zip(pts,pts[1:]):
        a,b = Vector((*a,z)),Vector((*b,z))
        lo = Vector((min(a.x,b.x)-.04,min(a.y,b.y)-.04,z))
        BOX(lo,(max(a.x,b.x)+.04,max(a.y,b.y)+.04,z+1.05))
        if far: continue
        quad('clear',a,b,b+Vector((0,0,1.02)),a+Vector((0,0,1.02)))
        beam('bronze',a+Vector((0,0,1.04)),b+Vector((0,0,1.04)),.07,.045,.01)
        beam('bronze',a+Vector((0,0,.03)),b+Vector((0,0,.03)),.09,.07,.01)

def slab(x0,y0,x1,y1,z0,z1,soffit=True):
    # A thin roof or floor of fair-faced concrete with a shadow gap, timber boards under it and a line of light.
    BOX((x0,y0,z0),(x1,y1,z1))
    cbox('concrete',(x0,y0,z0+.09),(x1,y1,z1),.03)
    box('bronze',(x0+.13,y0+.13,z0+.02),(x1-.13,y1-.13,z0+.1))
    if far or not soffit: return
    n = max(1,round((y1-y0-.3)/.31))
    w = (y1-y0-.3)/n
    for i in range(n):
        y = y0+.15+w*i
        box('soffit',(x0+.15,y+.008,z0-.015),(x1-.15,y+w-.008,z0+.025),along=(1,0,0))

def stone(lo,hi):
    # A core of split stone: courses of uneven height, a few of them standing proud.
    BOX(lo,hi)
    box('fieldstone',lo,hi)
    if far: return
    rng = random.Random(int(lo[0]*31+lo[1]*17+lo[2]*3)+99)
    for face in range(4):
        horizontal = face < 2
        a0,a1 = (lo[0],hi[0]) if horizontal else (lo[1],hi[1])
        z = lo[2]+.02
        while z < hi[2]-.2:
            h = min(rng.choice((.22,.3,.38,.5)),hi[2]-z)
            a = a0+.01
            while a < a1-.1:
                w = min(rng.uniform(.5,1.7),a1-a)
                if a1-a-w < .3: w = a1-a
                p = rng.uniform(.012,.075)
                m = rng.choice(('fieldstone','fieldstone','fieldstone2'))
                u0,u1 = a+.008,a+w-.008
                if horizontal:
                    y = lo[1] if face == 0 else hi[1]
                    s = -1 if face == 0 else 1
                    box(m,(u0,min(y,y+s*p),z+.008),(u1,max(y,y+s*p),z+h-.008))
                else:
                    x = lo[0] if face == 2 else hi[0]
                    s = -1 if face == 2 else 1
                    box(m,(min(x,x+s*p),u0,z+.008),(max(x,x+s*p),u1,z+h-.008))
                a += w
            z += h

def disc(m,x,y,z0,z1,r0,r1,n=None):
    tube(m,(x,y,z0),(x,y,z1),r0,r1,n or (20 if far else 48))

def helipad(x,y,z,r):
    disc('concrete',x,y,z-.42,z-.08,r-.55,r)
    disc('tarmac',x,y,z-.08,z,r,r)
    disc('concrete',x,y,z-4.8,z-.4,1.5,1.9)
    for a in range(4):
        with at(x,y,0,a*90+45): beam('concrete',(1.2,0,z-2.6),(r-1.2,0,z-.5),.42,.5)
    for a,b in ((1,.40),(.92,.72),(.72,.92),(.40,1)): BOX((x-r*a,y-r*b,z-.42),(x+r*a,y+r*b,z))
    BOX((x-1.5,y-1.5,z-4.8),(x+1.5,y+1.5,z-.4))
    def band(m,r0,r1,h):
        n = 24 if far else 56
        for i in range(n):
            p,q = TAU*i/n,TAU*(i+1)/n
            quad(m,*(Vector((x+R*cos(t),y+R*sin(t),z+h)) for R,t in ((r0,p),(r1,p),(r1,q),(r0,q))))
    band('white',r-.75,r-.45,.012)
    band('amber',r*.60,r*.60+.22,.012)
    for s in (-1,1): box('white',(x+s*1.25-.27,y-1.9,z),(x+s*1.25+.27,y+1.9,z+.013))
    box('white',(x-1.2,y-.27,z),(x+1.2,y+.27,z+.013))
    if far: return
    for i in range(16):
        t = TAU*i/16
        ball('starboard' if i%4 else 'lamp',(x+(r-.25)*cos(t),y+(r-.25)*sin(t),z+.05),.085,8,5)
    # The safety net round it.
    for i in range(32):
        t,q = TAU*i/32,TAU*(i+1)/32
        p = [Vector((x+R*cos(w),y+R*sin(w),z+h)) for R,h,w in ((r,-.2,t),(r+1.1,.02,t),(r+1.1,.02,q))]
        tube('steel',p[0],p[1],.03,seg=5)
        tube('steel',p[1],p[2],.026,seg=5)

def star(x,y,z,r):
    pts=[]
    for i in range(10):
        a=i*pi/5
        w=r*(.45 if i%2 else 1)
        pts.append((x+w*sin(a),y,z+w*cos(a)))
    for i in range(10):
        tri('brass',(x,y-r*.27,z),pts[(i+1)%10],pts[i])

# The levels of the house, above its terrace: ground floor, its ceiling, upper floor, its ceiling, the roof.
F0,C0,F1,C1,ROOF = .72,5.2,5.8,9.35,9.85

def villa():
    # The General's house (2026-12-23): two long floors of glass between slabs of concrete, held by stone cores that run
    # through all of it. The upper floor hangs out over the court and, to the north, over an open terrace with a fire.
    with zone('residence'), at(46,0,22,-90):
        solid('travertine',(-18,-9,0),(17.6,9,F0-.06))
        box('concrete',(-18.1,-9.1,F0-.06),(17.7,9.1,F0))
        BOX((-18.1,-9.1,F0-.07),(17.7,9.1,F0))
        for k in range(4):
            solid('concrete',(-6,-11.4+k*.6,0),(6,-10.8+k*.6+(.6 if k == 3 else 0),.18*(k+1)))
            solid('concrete',(-3,10.8-k*.6-(.6 if k == 3 else 0),0),(3,11.4-k*.6,.18*(k+1)))
            if not far: box('lamp',(-5.9,-11.38+k*.6,.18*k+.1),(5.9,-11.36+k*.6,.18*k+.125)) if k else None
        # The cores: the chimney tower, the south wing and the wall behind the salon.
        stone((-9.7,-3,F0),(-6.6,2.6,14.9))
        cbox('concrete',(-9.95,-3.25,14.9),(-6.35,2.85,15.2),.03)
        stone((9,-8.2,F0),(17.4,8.2,C0))
        stone((-6.6,7.3,F0),(-1.7,7.9,C0))
        cbox('concrete',(8.9,-8.7,C0),(17.9,8.7,C0+.32),.03); BOX((8.9,-8.7,C0),(17.9,8.7,C0+.32))
        # South wing: a framed window to the harbour, a slot of light on each other side.
        for s,x0,x1 in ((-1,10.6,16),(1,11,16)):
            y = 8.2*s
            for lo,hi in (((x0-.3,1.35),(x1+.3,1.65)),((x0-.3,4.45),(x1+.3,4.75)),((x0-.3,1.35),(x0,4.75)),((x1,1.35),(x1+.3,4.75))):
                box('concrete',(lo[0],min(y-.1*s,y+.5*s),lo[1]),(hi[0],max(y-.1*s,y+.5*s),hi[1]))
            p,q = ((x0,y-.12),(x1,y-.12)) if s < 0 else ((x1,y+.12),(x0,y+.12))
            glazing(p,q,1.65,4.45,'rooms')
        for y0 in (-6.4,-1.2,4):
            box('concrete',(17.3,y0-.2,1.3),(17.65,y0+2.6,4.7))
            glazing((17.67,y0),(17.67,y0+2.4),1.5,4.5,'rooms')
        # The salon, glass on both long sides, open in the middle.
        for y,s in ((-5.2,-1),(7.6,1)):
            spans = ((-6.6,-1.5),(1.5,9)) if s < 0 else ((1.5,9),)
            for x0,x1 in spans:
                glazing(*(((x0,y),(x1,y)) if s < 0 else ((x1,y),(x0,y))),F0,C0,'clear')
                BOX((x0,y-.06,F0),(x1,y+.06,C0))
            if not far:
                for t in (-1,1): beam('bronze',(t*1.5,y,F0),(t*1.5,y,C0),.16,.2,0)
                box('bronze',(-1.5,y-.1,3.55),(1.5,y+.1,3.75))
                quad('clear',(-1.5,y,3.75),(1.5,y,3.75),(1.5,y,C0),(-1.5,y,C0))
        box('oak',(-6.62,-5.2,F0),(-6.52,-3,C0)); BOX((-6.7,-5.2,F0),(-6.5,-3,C0))
        box('oak',(-6.62,2.6,F0),(-6.52,7.4,C0)); BOX((-6.7,2.6,F0),(-6.5,7.4,C0))
        # North: rooms behind glass at the back, the covered terrace in front of them.
        solid('concrete',(-17.4,-.6,F0),(-17.1,7.9,C0))
        glazing((-17.1,-.5),(-9.7,-.5),F0,C0,'rooms',floor=18)
        glazing((-6.6,7.9),(-17.1,7.9),F0,C0,'rooms',floor=19)
        BOX((-17.1,-.5,F0),(-6.7,7.9,C0))
        for x,y in ((-17.2,-9.3),(-12.6,-9.3)):
            for t in (-1,1):
                beam('bronze',(x+.1*t,y,F0),(x+1.15*t,y,C0+.05),.17,.24,.02)
            BOX((x-.25,y-.15,F0),(x+.25,y+.15,C0))
        # Upper floor.
        slab(-19.6,-11.3,10.2,8.6,C0,F1)
        glazing((-18,-9.6),(1.4,-9.6),F1,C1,'rooms',floor=21)
        glazing((-18,6.2),(-18,-9.6),F1,C1,'rooms',floor=22)
        glazing((8.6,6.2),(-18,6.2),F1,C1,'rooms',floor=23)
        box('soffit',(1.4,-9.6,F1),(8.6,-9.45,C1),along=(0,0,1))
        solid('concrete',(8.4,-9.6,F1),(8.7,6.2,C1))
        BOX((-18,-9.6,F1),(8.6,6.2,C1))
        if not far:
            for i in range(30):                    # timber fins before the bedrooms
                x = 1.5+i*.245
                box('soffit',(x,-9.86,F1+.02),(x+.07,-9.58,C1-.02),along=(0,0,1))
        slab(-19.2,-11,9.6,7.4,C1,ROOF)
        balustrade([(-19.45,8.45),(-19.45,-11.15),(10.05,-11.15),(10.05,8.45),(-19.45,8.45)],F1)
        # The roof: a glass pavilion, a planted edge and the pad on its own stem over the south wing.
        glazing((-4.5,-5),(4.5,-5),ROOF,12.7,'rooms',floor=25)
        glazing((4.5,-5),(4.5,3),ROOF,12.7,'rooms',floor=26)
        glazing((4.5,3),(-6.6,3),ROOF,12.7,'rooms',floor=27)
        glazing((-4.5,-3),(-4.5,-5),ROOF,12.7,'rooms',frame=False)
        BOX((-6.6,-5,ROOF),(4.5,3,12.7))
        slab(-7.2,-7,6,4.4,12.7,13.1)
        solid('concrete',(-18.6,-10.4,ROOF),(-10.6,-9.2,ROOF+.55))
        solid('concrete',(-18.6,-9.2,ROOF),(-17.4,5.8,ROOF+.55))
        helipad(12.6,1.2,10.6,7.2)
        # The mast on the tower with the standard.
        tube('steel',(-8.6,-1.8,15.2),(-8.6,-1.8,21.5),.09,.04,10)
        if far: return
        for z,w in ((16.6,.9),(17.6,.7),(18.6,.5)): tube('steel',(-8.6-w,-1.8,z),(-8.6+w,-1.8,z),.022,seg=5)
        ball('port',(-8.6,-1.8,21.55),.1,8,5)
        disc('ivory',-7.6,1.4,15.2,15.6,.35,.3,14)
        ball('ivory',(-7.6,1.4,16.1),.62,16,10)
        for k in range(14):
            def flagpoint(i,v):
                return (-8.55+i*.19,-1.8+.2*sin(i*.68),21.3-v*.8-i*.02+.08*sin(i*.73))
            for j,m in enumerate(('navy','red')):
                quad2(m,flagpoint(k,j),flagpoint(k,j+1),flagpoint(k+1,j+1),flagpoint(k+1,j))
        for i in range(34): tuft(-18.3+i*.225,-9.8,ROOF+.5,.55,200+i)
        for i in range(52): tuft(-18,-8.9+i*.28,ROOF+.5,.5,300+i)
        # The name over the door, and light in the slabs' edges.
        with at(0,-5.35,4.35): letters('G A N N E T',0,0,0,.36)
        for y in (-11.32,): box('lamp',(-19.4,y,C0+.03),(10,y+.02,C0+.065))
        box('lamp',(-19.0,-11.02,C1+.03),(9.4,-11.0,C1+.065))

def tuft(x,y,z,h,seed,m='sedge',n=11):
    # A clump of tall grass: bent blades, seen from both sides.
    rng = random.Random(seed)
    for i in range(n):
        a = rng.uniform(0,TAU); l = h*rng.uniform(.6,1.15); o = l*rng.uniform(.15,.6); w = .016+.012*rng.random()
        d = Vector((cos(a),sin(a),0)); s = Vector((-d.y,d.x,0))*w
        p = Vector((x+rng.uniform(-.1,.1),y+rng.uniform(-.1,.1),z))
        q = p+d*o*.35+Vector((0,0,l*.7)); t = p+d*o+Vector((0,0,l*.92))
        quad2(m,p-s,p+s,q+s*.8,q-s*.8)
        tri2(m,q-s*.8,q+s*.8,t)

def wall(length):
    # Split stone with a concrete coping; slim black bars on it lean outward.
    solid('ashlar',(0,-.38,-1.2),(length,.38,2.45))
    cbox('concrete',(-.05,-.5,2.45),(length+.05,.5,2.62),.03)
    BOX((0,-.096,2.62),(length,.096,3.55))
    if far: return
    n=round(length/4.2)
    for k in range(n+1):
        x=min(max(length*k/n,.1),length-.1)
        beam('iron',(x,0,2.6),(x,0,3.6),.07,.12,0)
        if k < n: box('lamp',(x+1.6,-.392,.62),(x+2.4,-.38,.68)); box('lamp',(x+1.6,.38,.62),(x+2.4,.392,.68))
    for z in (2.85,3.08,3.31,3.54): tube('steel',(0,0,z),(length,0,z),.017,seg=5)

def watchtower():
    # A stone shaft, a glass cabin with slanted panes under a thin roof.
    solid('ashlar',(-1.7,-1.7,-2),(1.7,1.7,4.2))
    cbox('concrete',(-2.6,-2.6,4.2),(2.6,2.6,4.5),.04)
    BOX((-2.6,-2.6,4.2),(2.6,2.6,4.5))
    for a in range(0,360,90):
        with at(turn=a):
            box('concrete',(-2.2,-2.2,4.5),(2.2,-2.05,5.35))
            quad('glass',(-2.15,-2.15,5.35),(2.15,-2.15,5.35),(2.45,-2.45,6.95),(-2.45,-2.45,6.95))
            beam('bronze',(-2.17,-2.17,5.3),(-2.47,-2.47,7),.12,.12,0)
            if far: continue
            for x in (-.72,.72): beam('bronze',(x,-2.16,5.35),(x*1.12,-2.46,6.95),.05,.08,0)
            beam('bronze',(-2.15,-2.17,5.36),(2.15,-2.17,5.36),.08,.06,0)
            cbox('iron',(-.4,-2.85,4.62),(.4,-2.5,5.0),.05)
            box('lamp',(-.32,-2.862,4.68),(.32,-2.85,4.94))
            box('soffit',(-2.95,-2.95,6.94),(2.95,-2.3,6.98))
    BOX((-2.2,-2.2,4.5),(2.2,2.2,7))
    cbox('concrete',(-3.05,-3.05,6.98),(3.05,3.05,7.2),.04)
    tube('iron',(1,1,7.2),(1,1,9.9),.06,.02,seg=8)
    ball('port',(1,1,9.95),.1,8,4)
    if far: return
    for z in (8,8.7,9.3): tube('steel',(1,.5,z),(1,1.5,z),.02,seg=5)

def entry():
    # The lower gate faces the quay and leaves the public north path open.
    for s in (-1,1):
        with at(-26.66,3.95*s):
            solid('ashlar',(-.59,-.57,-.27),(.59,.57,4.57))
            cbox('concrete',(-.72,-.72,4.57),(.72,.72,4.8),.03)
            box('lamp',(-.6,-.3,.6),(-.59,.3,3.4))
            # Guard cabins set back into the cut on either side.
        with at(-26.57,6.57*s):
            solid('drab',(-1.51,-1.57,-.53),(1.51,1.57,1.18))
            solid('glass',(-1.44,-1.48,1.18),(1.44,1.48,2.52))
            box('iron',(-1.8,-1.87,2.52),(1.8,1.87,2.86))
            for t in (-1,1):
                for i in (-1,0,1):
                    box('drab',(1.44*t-.063,1.47*i-.064,1.16),(1.44*t+.063,1.47*i+.064,2.54))
                box('ivory',(-1.54,t*1.52-.071,1.04),(1.54,t*1.52+.071,1.17))
            box('amber',(-1.534,-1.56,.68),(-1.506,1.56,.87))
    box('navy',(-27.04,-3.97,3.61),(-26.27,3.97,4.71))
    for z in (3.61,4.68):
        box('brass',(-27.11,-4,z),(-27.03,4,z+.047))
    if far:
        for i in range(20): box('concrete',(-26+2*i,-3.7,1.1*i-1.5),(-24+2*i,3.7,1.1*(i+1)))
        return
    with at(-27.08,0,4.14,-90):
        letters('MILITARY  ZONE',0,0,0,.633)
        for t in (-1,1): star(2.98*t,0,0,.32)
    # Continuous ascent from the quay. The tops of the steps are 20 cm
    # or more above the sloping terrain but flush at each landing.
    n=128
    for i in range(n):
        x=-26+i*40/n
        z=(i+1)*22/n
        solid('concrete' if (i%8)==0 else 'paving',(x,-3.4,z-.81),(x+40/n,3.4,z))
    for s in (-1,1):
        y=s*3.47
        for i in range(32):
            x=-26+i*1.25
            z=(i+1)*.6875
            solid('ashlar',(x,y-.295,z-2.61),(x+1.25,y+.295,z+.12))
            box('concrete',(x,y-.34,z+.12),(x+1.25,y+.34,z+.23))
            tube('iron',(x+.66,y,z+.23),(x+.66,y,z+.94),.062,seg=7)
            if i%4==0:
                box('lamp',(x+.21,y-.36,z-.23),(x+.63,y+.36,z-.12))
        tube('iron',(-26,y,1.29),(14,y,23.29),.088,seg=9)
        tube('steel',(-26,y,1.03),(14,y,23.03),.033,seg=7)

def residence():
    with zone('defence'):
        entry()
        # The wall rests on a battered stone plinth with a flight cut into its west face.
        with at(z=22):
            solid('paving',(14,-25,-.68),(66,25,0))
            with at(65.42,-24.3,0,90): wall(48.6)
            for s in (-1,1):
                with at(14.55,s*4.87,0,s*90): wall(19.43)
                with at(14.55,s*24.3): wall(50.87)
                for x in (18,62):
                    with at(x,s*21): watchtower()
                with at(14.55,s*4.26):
                    solid('ashlar',(-.72,-.68,0),(.72,.68,4.3))
                    box('lamp',(-.73,-.3,.6),(-.72,.3,3.9))
                    # Wrought iron gate leaves opened into the court.
                    with at(0,-s*.59,0,s*12):
                        for z in (.29,2.5,2.8):
                            box('iron',(0,-.057,z),(3.3,.057,z+.13))
                        if not far:
                            for i in range(16):
                                x=i*.213
                                box('iron',(x-.039,-.04,.18),(x+.039,.04,3.13))
                                tube('brass',(x,0,3.13),(x,0,3.34),.091,.001,6)
                        BOX((0,-.06,.12),(3.3,.06,3.15))
                for y in (5,13,21):
                    box('wall',(14.03,y*s-.033,0),(65.11,y*s+.033,.014))
            for x in range(18,65,4):
                box('wall',(x-.033,-24,0),(x+.033,24,.013))
            solid('concrete',(13.5,-6.4,4.3),(15.6,6.4,4.95))
            box('soffit',(13.7,-6.2,4.27),(15.4,6.2,4.31))
            if not far:
                with at(13.47,0,4.62,-90): letters("GENERAL'S  RESIDENCE",0,0,0,.42)
    villa()

def sandbags(n):
    rng=random.Random(741+n)
    for k in range(4):
        for i in range(n-(k%2)):
            x=(i-(n-1-k%2)*.5)*.81
            with at(x,rng.uniform(-.041,.041),.14+k*.249,rng.uniform(-6,6)):
                cbox('sandbag',(-.423,-.304,-.14),(.423,.304,.14),.125)
                cbox('drab',(-.416,-.311,-.012),(.416,.311,.012),.008)
    BOX((-.4*n,-.29,0),(.4*n,.29,1.03))

def supply():
    cbox('drab',(-.68,-.46,0),(.68,.46,.74),.069)
    cbox('drab',(-.72,-.49,.74),(.72,.49,.87),.057)
    BOX((-.68,-.46,0),(.68,.46,.87))
    for s in (-1,1):
        for z in (.14,.33,.52):
            box('drab',(-.61,.456*s-.033,z),(.61,.456*s+.033,z+.081))
        cbox('iron',(.48*s-.059,-.51,0),(.48*s+.059,.51,.89),.024)
        cbox('steel',(.48*s-.079,-.53,.59),(.48*s+.079,-.51,.789),.017)
        tube('iron',(.697*s,-.22,.47),(.697*s,.22,.47),.033,seg=6)
    star(0,-.512,.43,.251)

def camera(x,y,z,turn):
    with at(x,y,z,turn):
        cbox('iron',(-.154,-.103,-.2),(.154,.092,.2))
        beam('iron',(0,0,0),(0,-.59,.094),.104,.097)
        tube('iron',(0,-.58,.08),(0,-.58,.302),.092)
        beam('ivory',(0,-.19,.464),(0,-1.03,.276),.34,.285,.051)
        beam('wall',(0,-.16,.625),(0,-1.177,.39),.405,.051)
        tube('iron',(0,-.98,.275),(0,-1.12,.245),.114,seg=14)
        tube('glass',(0,-1.12,.245),(0,-1.147,.238),.081,seg=14)
        ball('port',(.13,-1.059,.208),.014,7,4)

def bollard(x,y,h=1.05):
    # A slab of dark metal that lights the paving.
    with at(x,y):
        cbox('iron',(-.09,-.16,0),(.09,.16,h),.015)
        for s in (-1,1): box('lamp',(s*.092-.004,-.12,h-.2),(s*.092+.004,.12,h-.1))
        BOX((-.09,-.16,0),(.09,.16,h))
        LIGHT((0,0,h-.1))

def leaves(c,r,n,seed,m='olive',size=.085):
    # Small narrow leaves in a loose ball, denser to its outside.
    rng = random.Random(seed)
    for i in range(n):
        d = Vector((rng.gauss(0,1),rng.gauss(0,1),rng.gauss(0,1))).normalized()
        p = Vector(c)+d*r*rng.uniform(.45,1)**.6
        a = Vector((rng.gauss(0,1),rng.gauss(0,1),rng.gauss(0,.7)+.3)).normalized()*size*rng.uniform(.8,1.5)
        b = a.cross(d+Vector((.01,.02,.03))).normalized()*size*.34
        nn = (d+Vector((0,0,.4))).normalized()
        for q in ((p-a*.5,p+b,p+a),(p-a*.5,p+a,p-b)):
            tri(m,*q,(nn,nn,nn)); tri(m,q[0],q[2],q[1],(nn,nn,nn))

def olive(x,y,h,seed):
    # An old olive tree in a bed of split stone: a twisted trunk, a few limbs, silver leaves.
    rng = random.Random(seed)
    with at(x,y):
        solid('fieldstone',(-1.35,-1.35,0),(1.35,1.35,.5))
        cbox('concrete',(-1.42,-1.42,.5),(1.42,1.42,.58),.02)
        box('soil',(-1.15,-1.15,.58),(1.15,1.15,.6))
        BOX((-.25,-.25,.5),(.25,.25,h*.6))
        for i in range(16): tuft(rng.uniform(-1,1),rng.uniform(-1,1),.58,.34,seed*37+i,n=7)
        p = Vector((0,0,.5)); r = .27
        for k in range(4):
            q = p+Vector((rng.uniform(-.16,.16),rng.uniform(-.16,.16),h*.1))
            tube('bark',p,q,r,r*.86,9); p,r = q,r*.86
        for k in range(6):
            a = k*TAU/6+rng.uniform(-.3,.3)
            o = h*rng.uniform(.16,.27)
            m = p+Vector((cos(a)*o*.5,sin(a)*o*.5,h*.16)); e = p+Vector((cos(a)*o,sin(a)*o,h*rng.uniform(.27,.42)))
            tube('bark',p,m,r*.6,r*.42,7); tube('bark',m,e,r*.42,r*.14,6)
            for j in range(3):
                c = e+Vector((rng.gauss(0,.3),rng.gauss(0,.3),rng.uniform(-.25,.35)))
                leaves(c,h*rng.uniform(.10,.15),250,seed*91+k*7+j)

def agave(x,y,z,r,seed):
    rng = random.Random(seed)
    for i in range(24):
        a = i*2.39996; u = i/24
        up = .25+1.1*u; l = r*(1.05-.35*u)*rng.uniform(.9,1.1)
        d = Vector((cos(a),sin(a),0)); s = Vector((-d.y,d.x,0))*r*.12
        b = Vector((x,y,z)); m = b+d*l*.5*cos(up)+Vector((0,0,l*.55*sin(up)+.02)); t = b+d*l*cos(up*.85)+Vector((0,0,l*sin(up*.9)))
        for g,w in ((s,1),(-s,-1)):
            quad2('agave',b,b+g*.6,m+g,m-Vector((0,0,.03*r)))
            tri2('agave',m-Vector((0,0,.03*r)),m+g,t)

def planter(x0,y0,x1,y1,h,seed):
    solid('concrete',(x0,y0,0),(x1,y1,h))
    box('soil',(x0+.09,y0+.09,h),(x1-.09,y1-.09,h+.012))
    rng = random.Random(seed)
    L = max(x1-x0,y1-y0)
    for i in range(int(L*7)):
        tuft(rng.uniform(x0+.2,x1-.2),rng.uniform(y0+.2,y1-.2),h,.62,seed*41+i,n=9)
    for i in range(int(L/2.2)):
        u = (i+.5)/int(L/2.2)
        agave(x0+(x1-x0)*(u if x1-x0 > y1-y0 else .5),y0+(y1-y0)*(u if y1-y0 >= x1-x0 else .5),h,.62,seed+i)

def sofa(w=3.6,m='linen'):
    # Low and deep: a plinth, a back, loose cushions.
    a = w/2
    cbox('bronze',(-a+.1,-.45,.04),(a-.1,.45,.12),.01)
    cbox(m,(-a,-.55,.12),(a,.55,.3),.05)
    cbox(m,(-a,.3,.3),(a,.55,.74),.08)
    for s in (-1,1): cbox(m,(s*(a-.12)-.12,-.55,.3),(s*(a-.12)+.12,.35,.56),.06)
    n = max(1,round((w-.5)/1.0)); c = (w-.5)/n
    for i in range(n):
        x = -a+.25+c*i
        cbox(m,(x+.01,-.55,.3),(x+c-.01,.3,.45),.06)
        cbox(m,(x+.03,.1,.45),(x+c-.03,.32,.86),.08)
    cbox('rug',(-a+.35,-.02,.46),(-a+.82,.14,.84),.06)
    BOX((-a,-.55,0),(a,.55,.6))

def fire(x,y,z,w,d):
    # Flames as crossed sheets over a bed of stones.
    rng = random.Random(int(x*7+y))
    for i in range(26):
        ball('basaltstone',(x+rng.uniform(-w,w)*.85,y+rng.uniform(-d,d)*.85,z),.07+.05*rng.random(),7,5)
    for i in range(22):
        px,py = x+rng.uniform(-w,w)*.75,y+rng.uniform(-d,d)*.75
        h = rng.uniform(.25,.62); a = rng.uniform(0,pi); q = Vector((cos(a),sin(a),0))*rng.uniform(.05,.1)
        p = Vector((px,py,z+.02)); m = p+Vector((rng.uniform(-.04,.04),0,h*.45)); t = p+Vector((rng.uniform(-.08,.08),rng.uniform(-.05,.05),h))
        quad2('flame',p-q*.6,p+q*.6,m+q,m-q); tri2('flame',m-q,m+q,t)

def salon():
    with zone('salon'), at(46,0,22,-90):
        f = F0
        box('floor',(-6.5,-5.1,f),(8.95,7.55,f+.02))
        for x in (-4.6,-.6,3.2,7): LIGHT((x,-2.6,C0-.5),1.5); LIGHT((x,4.4,C0-.5),1.5)
        n = 34
        for i in range(n):                         # a timber ceiling between two lines of light
            y = -5+12.4*i/n
            box('ceiling',(-6.45,y,C0-.2),(8.9,y+.3,C0-.12),along=(1,0,0))
        for y in (-3.1,5.6): box('lamp',(-6.2,y,C0-.215),(8.7,y+.05,C0-.2))
        # The fireplace in the stone core.
        box('iron',(-6.62,-1.5,f+.25),(-6.5,1.1,f+1.15))
        cbox('concrete',(-6.62,-2.4,f+1.15),(-6.1,2.0,f+1.35),.02)
        cbox('concrete',(-6.62,-2.4,f),(-5.9,2.0,f+.25),.02)
        fire(-6.25,-.2,f+.27,.2,1.0)
        LIGHT((-5.4,-.2,f+.8),.9)
        # Sitting round it.
        cbox('rug',(-5.4,-3.4,f+.02),(.2,3.0,f+.045),.008)
        with at(-2.6,-2.6,f+.03,180): sofa(3.8)
        with at(-2.6,2.3,f+.03): sofa(3.8)
        with at(-.3,-.15,f+.03,-90): sofa(1.5,'leather')
        cbox('oak',(-3.6,-.75,f+.3),(-1.7,.45,f+.38),.02)
        cbox('marble',(-3.3,-.5,f+.03),(-2.0,.2,f+.3),.02)
        BOX((-3.6,-.75,f),(-1.7,.45,f+.38))
        # The long table with a row of lamps over it.
        cbox('oak',(3.2,-1.1,f+.70),(7.6,.3,f+.77),.02)
        BOX((3.2,-1.1,f),(7.6,.3,f+.77))
        for x in (3.9,6.9): cbox('bronze',(x-.05,-.9,f+.02),(x+.05,.1,f+.7),.01)
        for i in range(5):
            x = 3.75+i*.83
            for s in (-1,1):
                with at(x,-.4+s*1.0,f,0 if s > 0 else 180):
                    cbox('leather',(-.24,-.24,.42),(.24,.24,.5),.03)
                    cbox('leather',(-.24,.2,.5),(.24,.26,.92),.025)
                    for a in (-.2,.2):
                        for b in (-.2,.2): tube('bronze',(a,b,.02),(a,b,.43),.014,seg=6)
            tube('iron',(x,-.4,f+2.1),(x,-.4,C0-.2),.008,seg=5)
            tube('brass',(x,-.4,f+1.85),(x,-.4,f+2.12),.13,.05,16)
            ball('lamp',(x,-.4,f+1.87),.06,8,6)
        LIGHT((5.4,-.4,f+1.7),1.1)
        # The General's desk before the oak wall, his arms and the two standards.
        with at(-4.1,5.7,f):
            cbox('oak',(-1.2,-.5,.7),(1.2,.5,.78),.015); BOX((-1.2,-.5,0),(1.2,.5,.78))
            for s in (-1,1): cbox('bronze',(s*1.05-.05,-.45,.02),(s*1.05+.05,.45,.7),.01)
            cbox('iron',(-.4,-.02,.8),(.35,.04,1.18),.01); box('lantern',(-.37,.041,.83),(.32,.044,1.15))
            with at(0,.95,0,0): cbox('leather',(-.32,-.28,.42),(.32,.28,.54),.05); cbox('leather',(-.3,.22,.54),(.3,.32,1.28),.05); tube('steel',(0,0,.04),(0,0,.42),.04); tube('steel',(0,0,.02),(0,0,.06),.3)
            star(0,1.52,2.7,.62)
            for s in (-1,1):
                tube('brass',(s*1.75,1.25,.02),(s*1.75,1.25,2.9),.022,seg=8); tube('iron',(s*1.75,1.25,.02),(s*1.75,1.25,.09),.17)
                box('navy' if s < 0 else 'red',(s*1.75-.03,1.0,1.3),(s*1.75+.03,1.28,2.85))
        for x,y in ((8.2,-4.3),(8.2,6.7),(-5.8,-4.4)):
            lathe('concrete',(x,y,f+.02),[(.24,0),(.34,.5),(.31,.5)],16)
            agave(x,y,f+.5,.6,int(x*5+y))
        # Two paintings on the stone of the south wing.
        for y in (-2.4,2.6):
            box('iron',(8.86,y-1.15,f+1.2),(8.93,y+1.15,f+2.9))
            for k,m in enumerate(('navy','teal','linen','amber','ivory')): box(m,(8.85,y-1.05+k*.42,f+1.3),(8.862,y-1.05+(k+1)*.42,f+2.8-.22*((k*7)%4)))
        # Under the overhang: a sunken fire with benches.
        with at(-13.6,-5,F0):
            solid('fieldstone',(-1.1,-.7,0),(1.1,.7,.38)); cbox('concrete',(-1.2,-.8,.38),(1.2,.8,.46),.02)
            fire(0,0,.48,.8,.4); LIGHT((0,0,1.1))
            with at(0,2.5): sofa(4.4)
            with at(-2.9,0,0,90): sofa(2.4)
            with at(2.7,0,0,-90): sofa(2.4)
        LIGHT((-10.8,-10.2,C0-.4))

def pool():
    # A long dark mirror of water in the court, its far edge level with the rim.
    x0,y0,x1,y1 = 24.6,9.8,35.2,16.2
    for lo,hi in (((x0,y0),(x1,y0+.4)),((x0,y1-.4),(x1,y1)),((x0,y0),(x0+.4,y1)),((x1-.4,y0),(x1,y1))):
        solid('concrete',(*lo,0),(*hi,.42))
    box('basaltstone',(x0+.4,y0+.4,.0),(x1-.4,y1-.4,.05))
    quad('water',(x0+.4,y0+.4,.37),(x1-.4,y0+.4,.37),(x1-.4,y1-.4,.37),(x0+.4,y1-.4,.37))
    for x in (26.2,28.4,30.6,32.8): box('lamp',(x,y0+.402,.12),(x+.6,y0+.41,.2))
    LIGHT(((x0+x1)/2,y0+3,.6))
    for k in range(3):                              # stepping stones over it
        cbox('concrete',(27+k*2.4,y0+.7,.05),(28.3+k*2.4,y1-.7,.44),.03)
        BOX((27+k*2.4,y0+.7,0),(28.3+k*2.4,y1-.7,.44))

def estate_detail():
    salon()
    with zone('security'):
        for s in (-1,1):
            with at(-31.71,s*3.44,0,90): sandbags(4)
            with at(-28.5,s*6.57):
                camera(.38,0,2.52,-90)
            with at(-31.54,s*5.87,0,-90):
                for x in (-.98,.98):
                    box('iron',(x-.044,-.061,0),(x+.044,.06,2.34))
                cbox('ivory',(-1.24,-.08,1.13),(1.24,.104,2.33),.066)
                box('red',(-1.17,-.094,1.21),(1.17,-.08,2.25))
                letters('RESTRICTED',0,-.117,1.932,.345)
                letters('KEEP OUT',0,-.117,1.488,.279)
                BOX((-1.23,-.09,0),(1.23,.09,2.31))
            with at(-44.1,s*9.2,0,-90): supply()
            with at(-48.72,s*11.86,0,90): sandbags(4)
            with at(-26.6,s*3.94): LIGHT((0,0,5.25))
            for i in range(2):
                with at(-31.93,s*(1.64-i*.41)):
                    tube('iron',(0,0,0),(0,0,.78),.096)
                    tube('amber',(0,0,.58),(0,0,.71),.104)
                    BOX((-.1,-.1,0),(.1,.1,.78))
            # Keep the middle of the approach clear for the player.
            for k in range(10):
                x=-32.7-k*.97
                box('ivory',(x-.59,s*1.97,.007),(x,s*1.97+.077,.017))
            with at(z=22):
                camera(13.81,4.28*s,4.48,-90)
                camera(65.93,15.92*s,3.22,90)
                for x in (20.1,32.15):
                    bollard(x,s*4.81)
                bollard(58.5,s*9.54)
                with at(21.54,s*16.1,0,90): sandbags(5)
                for j in range(2):
                    with at(20+j*1.68,s*11,0,8*s): supply()
                planter(22.6,6.1*s-.55,31.6,6.1*s+.55,.5,11+s)
                for y in (4,9,14): planter(57.0,s*y-1.4,58.0,s*y+1.4,.55,int(31+y*s))
                # Honour standards on either side of the main steps.
                with at(33,8.82*s):
                    tube('travertine',(0,0,0),(0,0,.74),.596,.422)
                    tube('brass',(0,0,.74),(0,0,9.78),.095,.055)
                    ball('brass',(0,0,9.91),.164)
                    beam('brass',(0,-1.13,9.47),(0,1.13,9.47),.074,.074)
                    box('navy',(-.081,-.97,5.36),(.056,.97,9.42))
                    box('red',(-.09,-.973,5.34),(.061,.973,5.74))
                    with at(-.1,0,7.8,-90): star(0,0,0,.746)
                    BOX((-.41,-.41,0),(.41,.41,1.12))
        with at(z=22):
            pool()
            for x,y,h in ((26.2,-11.2,5.2),(32.6,-13.6,5.8),(26.8,-17.2,4.6)): olive(x,y,h,int(x*3-y))
        for x in (-21,-11,-1,9):
            for s in (-1,1):
                LIGHT((x,3.19*s,.55*(x+26)+.53))

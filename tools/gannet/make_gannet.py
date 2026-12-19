# blender -b -t 4 --python tools/gannet/make_gannet.py
# Blender X east, Y north, Z above the quay. Game origin (3500,22.2,830).
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/mesh/site_details.py').read_text(encoding='utf8'))
from mathutils import noise
from math import sin, cos, pi
bpy.ops.wm.read_factory_settings(use_empty=True)
out = ROOT/'assets/places/gannet'
out.mkdir(parents=True, exist_ok=True)
sea = -2.30

# Generate the same tilted beds in both silhouettes. Sample the joints in
# local space so coarser rings still have the same faults and strike.
def crag(x,y,base,top,rx,ry,angle,seed,large=True,collide=True):
    rng = random.Random(seed)
    n = (8 if far else 16) if large else (6 if far else 8)
    lean = rng.uniform(-.24,.17)
    slope = rng.uniform(.26,.68)
    seam = rng.uniform(.48,.71)
    phi = rng.uniform(0,6)
    mat = rng.choice(['granite','basalt','basalt','slate','granite'])
    cap = rng.choice(['granite','lichen',mat,mat])
    h = top-base
    profile = [(0,.95),(.19,1.05),(seam,.88),(.95,.83),(1,.64)]
    if not far and large:
        profile = [(0,.95),(.19,1.05),(.34,1.01),(.37,.925),(.395,.976),
                   (seam-.031,.965),(seam,.88),(seam+.028,.94),(.81,.899),(.95,.83),(1,.64)]
    elif not large:
        profile = [(0,.97),(.55,1),(.93,.79),(1,.56)]
    with at(x,y,base,angle):
        rows = []
        for u,w in profile:
            ring=[]
            for i in range(n):
                t = TAU*i/n
                a,b = cos(t),sin(t)
                dx,dy = math.copysign(abs(a)**.56,a), math.copysign(abs(b)**.56,b)
                fault = .105*sin(3*t+phi)+.065*sin(5*t-phi)+.048*sin(8*t+2*u)
                stone = noise.fractal(Vector((dx*1.6+seed,dy*1.6,u*2.7)),1.0,2.1,3)
                q = w*(1+fault+.163*stone)
                dz = slope*dx*q*min(rx,h)*.83 + (.093*stone+.049*sin(2*t+phi))*min(rx,ry,h)
                ring.append(Vector((rx*(dx*q+lean*(u-.5)),ry*dy*q,h*u+dz)))
            rows.append(ring)
        # Keep the SAME formations in both streams. Leave room for the
        # residence and stair before writing either triangles or collision.
        if large or top > 0:
            dx = rx*abs(math.cos(math.radians(angle))) + ry*abs(math.sin(math.radians(angle)))
            dy = ry*abs(math.cos(math.radians(angle))) + rx*abs(math.sin(math.radians(angle)))
            if x+dx*1.3 > -26 and x-dx*1.3 < 14 and abs(y) < 5+dy*1.25: return
            if top+rx*.48 > 21.7 and x+dx*1.25 > 14 and x-dx*1.25 < 66 and abs(y) < 25+dy*1.23: return
        # Shared vertex normals softened on the broad faces, flat at faults.
        def normal(j,i):
            s = rows[j][(i+1)%n]-rows[j][(i-1)%n]
            v = rows[min(j+1,len(rows)-1)][i]-rows[max(j-1,0)][i]
            return s.cross(v).normalized()
        normals=[[normal(j,i) for i in range(n)] for j in range(len(rows))]
        for j in range(len(rows)-1):
            for i in range(n):
                k=(i+1)%n
                corners=[(j,i),(j,k),(j+1,k),(j+1,i)]
                pts=[rows[u][v] for u,v in corners]
                ns=[normals[u][v] for u,v in corners]
                around = pi*(rx+ry)/n
                uv=[((i+(v==k))*around*.88, -rows[u][v].z+seed*.82) for u,v in corners]
                m = mat
                if base+sum(p.z for p in pts)*.25 < sea+.65: m='wet'
                elif j == len(rows)-2: m=cap
                elif large and not far and j in (2,5): m='slate' if (seed+j)%5 else 'vein'
                elif large and not far and j == 6 and seed%3 == 1: m='basalt'
                for ids in ((0,1,2),(0,2,3)):
                    a,b,c = (pts[f] for f in ids)
                    fn=(b-a).cross(c-a).normalized()
                    # Near-horizontal fractured shelves need plan UVs. Mapping
                    # by height here stretched the strata into radial lines.
                    tex = None if abs(fn.z) > .63 else [uv[f] for f in ids]
                    tri(m,a,b,c,[fn.lerp(ns[f],.49) for f in ids],tex)
        for i in range(n):
            k=(i+1)%n
            tri(cap,(0,0,h*1.02),rows[-1][i],rows[-1][k])
            tri(mat,(0,0,0),rows[0][k],rows[0][i])
        if collide and not far:
            # Solid interior columns, beneath the sloping cap. The terrain
            # carries the inland parts of the formation.
            count = 3 if large else 1
            for i in range(count):
                u=(i+.5)/count*2-1
                cx=u*rx*.74
                ztop=h*(.96-.08*abs(u))+slope*cx*.83
                BOX((cx-rx*.63/count,-ry*.54,0),(cx+rx*.63/count,ry*.54,ztop))

def geology():
    # Coordinates are independent of stream resolution. Negative heights put
    # the broken foot of each sea stack below the lowest trough.
    ridges=[
        # crown and east escarpment
        (57,47,19,57,15,12,22),(43,49,15,48,13,16,12),(74,55,12,43,12,19,30),
        (77,47,10,42,12,14,26),(86,26,8,35,15,13,22),(85,6,0,29,15,18,24),
        (32,39,4,36,11,7,9),(16,37,4,31,9,7,11),(2,26,0,18,7,8,26),
        (87,10,6,36,11,9,10),(87,-8,3,33,12,12,12),(64,-38,3,26,11,8,8),
        (106,-18,-9,21,17,18,25),(110,-47,-10,11,17,10,19),(96,66,-10,14,13,16,28),
        # north coast and the two detached stacks
        (60,78,-7,31,20,15,14),(37,96,-10,22,18,13,18),(14,87,-8,24,16,14,12),
        (-17,82,-10,21,15,13,12),(-42,73,-9,22,11,12,36),(-48,56,-8,18,10,13,8),
        (-55,47,-9,11,11,10,25),(-69,68,-9,17,8,9,32),(-83,78,-8,7,9,6,22),
        (-93,80,-7,3,6,5,12),(8,60,2,23,14,12,28),(23,63,5,32,12,17,31),
        (-12,38,-2,18,9,10,14),(-4,30,0,17,9,10,13),
        # south headland beside the fishing wharf
        (1,-13,0,19,10,11,22),(-11,-28,-2,14,10,9,26),(-23,-43,-4,14,11,9,27),
        (-41,-49,-8,12,14,11,29),(-53,-61,-8,9,13,10,17),(-69,-77,-10,5,14,8,21),
        (-22,-71,-7,17,14,13,23),(6,-69,-6,25,18,12,27),(24,-53,1,29,13,11,21),
        (39,-77,-6,25,17,12,29),(30,-94,-10,13,16,10,28),(62,-64,-9,15,11,15,20),
        (70,-81,-11,6,6,8,25),(18,-29,1,22,17,10,26),
        # Exposed ledges above the quay and broken cliffs at the waterline
        (-13,2,-3,10,7,15,12),(-16,15,-3,9,6,7,9),(-14,-14,-4,12,8,9,11),
        (-46,42,-7,11,8,9,27),(-55,64,-8,13,9,13,29),(-38,84,-9,11,15,9,25),
        (-60,-49,-8,7,11,8,16),(-41,-71,-10,11,12,8,31),(-12,-83,-9,12,15,10,17),
        (3,-89,-8,11,18,8,14),(56,-84,-11,13,11,9,32),(81,-62,-10,11,16,11,20),
        (96,-42,-10,17,13,12,17),(114,7,-8,14,12,21,31),(104,40,-9,18,12,14,24)]
    for i,rec in enumerate(ridges):
        with zone('ridge'+str(i//8)):
            crag(*rec,157+i)
            rng=random.Random(822+i)
            x,y,z,t,a,b,r=rec
            for k in range(2 if far else 4):
                th = k*1.7+rng.uniform(-.5,.5)
                X,Y=x+cos(th)*a*.95,y+sin(th)*b
                if -56 < X < -16 and -31 < Y < 83: continue
                if -31 < Y < 31 and X < -12: continue
                crag(X,Y,z,z+(t-z)*rng.uniform(.44,.9),a*rng.uniform(.36,.72),
                     b*rng.uniform(.38,.72),r+rng.uniform(-18,24),531+i*8+k,False)
    if far: return
    # Long fractured ledges point down the bedding, with smaller fallen blocks.
    rng=random.Random(1863)
    for i in range(295):
        x,y,z,t,a,b,r=rng.choice(ridges)
        if z>0: continue
        th=rng.random()*TAU
        x+=cos(th)*a*rng.uniform(1,1.77)
        y+=sin(th)*b*rng.uniform(1,1.76)
        if x < -19 and -34 < y < 36: continue
        if -40 < x < -16 and 12 < y < 84: continue
        size=rng.uniform(1.7,5.6)
        crag(x,y,-7,rng.uniform(-1.7,3.8),size,.62*size,r+rng.uniform(-12,12),981+i,False)

def ring(m,x,y,z,r,thick=.035,n=24):
    rope(m,[(x+r*cos(TAU*i/n),y+r*sin(TAU*i/n),z) for i in range(n+1)],thick,6)

def beacon(x,y,col,glow):
    with at(x,y):
        tube('wall',(0,0,0),(0,0,.4),1.25,1.1,12)
        for k in range(3):
            tube(col if k!=1 else 'white',(0,0,.4+k*1.09),(0,0,1.49+k*1.09),.78-.14*k,.64-.14*k,12)
        tube('iron',(0,0,3.67),(0,0,3.81),.61,seg=12)
        tube(glow,(0,0,3.81),(0,0,4.63),.28,seg=10)
        tube(col,(0,0,4.63),(0,0,4.95),.39,.04,10)
        BOX((-.62,-.62,0),(.62,.62,3.8))

def breakwater(length,seed):
    solid('wall',(0,-2.1,-13),(length,2.1,-.23))
    if far:
        box('paving',(0,-2.2,-.23),(length,2.2,0))
        return
    rng=random.Random(seed)
    for i in range(length//4):
        x=i*4
        cbox('paving',(x+.01,-2.22,-.23),(x+3.99,2.22,0),.046)
        for s in (-1,1):
            for k in range(3):
                z=-.23-1.11*(k+1)
                q=x+(.71 if k==1 else 0)
                cbox('basalt' if (i+k)%4 else 'granite',(q+.01,s*2.1-.12,z),(min(length,q+3.98),s*2.1+.12,z+1.09),.055)
        for k in range(2):
            crag(x+k*2,3.3+rng.uniform(-.47,.74),-6,rng.uniform(-2.2,-.17),rng.uniform(1.65,2.47),1.64,rng.randrange(160),seed+4*i+k,False)
    BOX((0,-2.2,-.24),(length,2.2,0))

def stonework():
    with zone('moles'):
        with at(-108,26): breakwater(64,277)
        with at(-44,-26,0,180): breakwater(56,381)
        with at(-106,28,0,-90): breakwater(16,445)
        with at(-98,-28,0,90): breakwater(16,535)
        beacon(-106,14,'red','port')
        beacon(-98,-14,'teal','starboard')
        for s in (-1,1):
            with at(-47,21.5*s):
                solid('paving',(-3,-3,-12),(3,3,0))
        # Massive seawall, a recessed rock shelf underneath, stone coping.
        solid('paving',(-51,-19,-12),(-26,19,0))
        if far: return
        for i in range(19):
            y=i*2-19
            cbox('chalk',(-51.27,y+.012,-.37),(-50.23,y+1.99,.054),.038)
            for k in range(3):
                z=-1.42-1.05*k
                cbox('granite' if i%3 else 'basalt',(-51.17,y+.01,z),(-50.95,y+1.99,z+1.037),.05)
        for i in range(1,6):
            box('wall',(-50+i*4,-19,.001),(-49.977+i*4,19,.004))
        for i in range(-4,5):
            box('wall',(-50,i*4,.001),(-26,i*4+.022,.004))

def pier(y,length):
    with at(-51,y):
        solid('oak',(-length,-1.7,-1.2),(0,1.7,-.92))
        if far: return
        # The boards sit on two stringers and pairs of visible piles.
        n=length*4
        for k in range(n):
            x=-k*.25
            box('wood' if k%5 else 'oak',(x-.246,-1.77,-.92),(x-.003,1.77,-.79))
        BOX((-length,-1.77,-.93),(0,1.77,-.79))
        for k in range(4):
            x=-.38*k
            solid('wood',(x-.38,-1.6,-.8),(x,1.6,-.15-.16*k))
        for s in (-1,1):
            box('oak',(-length,s*1.47-.16,-1.55),(0,s*1.47+.16,-1.16))
            for x in range(-length+1,0,4):
                tube('oak',(x,s*1.76,-11),(x,s*1.76,-.28),.19,.166,9)
                tube('iron',(x,s*1.76,-.46),(x,s*1.76,-.27),.18,seg=9)
                BOX((x-.16,s*1.76-.16,-11),(x+.16,s*1.76+.16,-.27))

def stairs():
    # From the quay across the terrain ramp to the light, 18 cm risers.
    start=19
    for i in range(120):
        y=start+38*i/120
        z=(i+1)*21.3/120+.04
        if not far:
            solid('granite' if i%4==0 else 'paving',(-29.62,y,z-.57),(-26.38,y+38/120,z))
    for s in (-1,1):
        x=-28+s*1.6
        if not far:
            for i in range(16):
                y=start+38*i/15
                z=.26+21.3*i/15
                tube('iron',(x,y,z-.36),(x,y,z+1),.056,seg=8)
        tube('oak',(x,19,1.26),(x,57,22.56),.084,seg=8)
        if not far: tube('iron',(x,19,.66),(x,57,21.96),.034,seg=8)
    if not far:
        for i in range(6):
            y=57+i
            solid('granite',(-29.64,y,21.12),(-26.36,y+.98,21.36))

def lighthouse():
    with zone('light'), at(-28,65,21.3):
        n=14 if far else 36
        def drum(m,z,t,r,q):
            tube(m,(0,0,z),(0,0,t),r,q,n)
        drum('wall',-1,.17,4.6,4.5)
        drum('zinc',.17,1.08,3.98,3.82)
        drum('chalk',1.08,6.6,3.82,3.28)
        drum('red',6.6,10.8,3.28,2.88)
        drum('chalk',10.8,15.7,2.88,2.4)
        drum('zinc',15.7,16.29,2.45,3.15)
        drum('ivory',16.29,16.56,3.19,3.19)
        drum('red',16.56,17.48,1.95,1.95)
        drum('lantern',17.48,19.74,1.65,1.65)
        drum('iron',19.74,19.95,2,2)
        drum('red',19.95,21.24,2.01,.36)
        drum('iron',21.24,23.14,.097,.03)
        for i in range(12):
            with at(turn=i*30):
                tube('iron',(1.66,0,17.48),(1.66,0,19.75),.081,seg=6)
        if far: return
        for a,b in ((3.48,1.67),(2.65,2.65),(1.67,3.48)):
            BOX((-a,-b,.17),(a,b,15.7))
        BOX((-3.25,-3.24,-1),(3.25,3.24,.17))
        for z,r in ((1.08,3.83),(15.6,2.42),(17.51,1.88),(18.56,1.68),(19.74,1.92)):
            drum('iron',z-.073,z+.073,r+.05,r+.05)
        for z in (16.98,17.53): ring('iron',0,0,z,3.08,.044)
        for i in range(24):
            with at(turn=15*i):
                tube('iron',(3.08,0,16.54),(3.08,0,17.56),.042,seg=6)
        for i in range(9):
            with at(turn=90*i):
                z=2.24+i*1.48
                y=-3.93+z*.098
                if i==0:
                    cbox('ivory',(-.96,y-.29,.17),(.96,y+.22,3.23),.09)
                    box('teal',(-.78,y-.31,.17),(.78,y-.29,3.01))
                    cbox('lamp',(-.26,y-.32,2.37),(.26,y-.31,2.87))
                    LIGHT((0,y-.48,2.63))
                else:
                    box('iron',(-.41,y-.11,z-.69),(.41,y+.22,z+.69))
                    box('glass',(-.33,y-.12,z-.61),(.33,y-.11,z+.61))
                    box('ivory',(-.53,y-.25,z-.78),(.53,y+.19,z-.65))
                    box('ivory',(-.034,y-.14,z-.64),(.034,y-.12,z+.64))
                    box('ivory',(-.39,y-.14,z-.07),(.39,y-.12,z+.01))

def chandlery():
    with zone('shed'), at(-37,-10.85,0,-90):
        solid('claret',(-7,-4,0),(7,4,4.7))
        for s in (-1,1):
            tri2('claret',(7*s,-4,4.7),(7*s,4,4.7),(7*s,0,6.62))
            beam('zinc',(0,0,6.73),(0,4.54*s,4.55),15.04,.16,0)
            box('ivory',(-7.55,4.54*s-.06,4.39),(7.55,4.54*s+.06,4.58))
            box('teal',(-2.44,4*s-.09,0),(2.44,4*s+.09,3.34))
        tube('iron',(4,1,6.1),(4,1,7.88),.24)
        if far: return
        for s in (-1,1):
            for i in range(39):
                x=-7.5+15*i/38
                tube('steel',(x,0,6.82),(x,4.53*s,4.64),.034,seg=5)
            for i in range(45):
                x=-6.93+.315*i
                box('claret',(x-.021,4*s-.047,.23),(x+.021,4*s+.047,4.65))
            for t in (-1,1):
                beam('ivory',(7.54*s,0,6.76),(7.54*s,4.57*t,4.56),.15,.18)
                box('ivory',(7*s-.087,4*t-.087,.1),(7*s+.087,4*t+.087,4.6))
            for x in (-4.74,4.74):
                box('ivory',(x-1.6,s*4-.09,1.22),(x+1.6,s*4+.09,3.19))
                for i in range(4):
                    for j in range(2):
                        a=x-1.47+.75*i
                        z=1.34+.87*j
                        box('glass',(a,4*s-.112,z),(a+.683,4*s+.112,z+.81))
            cbox('wall',(-7.07,4*s-.14,-.07),(7.07,4*s+.14,.29),.032)
            box('iron',(-4.76,s*4-.19,3.31),(4.76,s*4+.19,3.41))
            for i in range(21):
                x=-2.4+i*.237
                box('teal' if i!=10 else 'iron',(x,4*s-.136,.01),(x+.048,4*s+.136,3.28))
        cbox('navy',(-3.76,-4.23,3.46),(3.76,-4,4.37),.061)
        letters('GANNET ROCK',0,-4.245,3.91,.81)
        for x in (-2.82,2.82):
            tube('iron',(x,-3.96,3.05),(x,-4.43,3.05),.046)
            tube('iron',(x,-4.43,2.97),(x,-4.43,3.12),.22,.075)
            ball('lamp',(x,-4.43,2.95),.12)
            LIGHT((x,-4.53,2.87))

def boat(paint,workboat):
    # Bow faces +x. Keel, chine, waterline, bulwark and rubbing strip all
    # follow the same stations. The smaller launch has an open stern.
    ends=[(-6.6,1.64,1.43),(-5.3,2.01,1.36),(-2.3,2.24,1.31),(1.6,2.21,1.39),
          (3.4,1.88,1.51),(5.4,1.15,1.87),(6.4,.51,2.18),(6.98,.034,2.37)]
    scale=1 if workboat else .76
    rows=[]
    for x,w,h in ends:
        x*=scale
        w*=scale
        h*=scale
        rows.append([(x*.89,-.035,-1.3),(x*.96,-w*.82,-.77),(x*.99,-w*.91,.26),
                     (x,-w,h-.2),(x,-w,h),(x,w,h),(x,w,h-.2),
                     (x*.99,w*.91,.26),(x*.96,w*.82,-.77),(x*.89,.035,-1.3)])
    for a,b in zip(rows,rows[1:]):
        for j,m in enumerate(('iron','red',paint,'ivory','wood','ivory',paint,'red','iron')):
            quad(m,a[j],b[j],b[j+1],a[j+1])
        if not far:
            for j in (4,5): tube('iron',a[j],b[j],.084,seg=8)
    for r in (rows[0],rows[-1][::-1]):
        for j in range(4): quad(paint,r[j],r[j+1],r[-2-j],r[-1-j])
    d=scale*1.35
    BOX((-6.4*scale,-1.82*scale,-1.27),(3.8*scale,1.82*scale,d))
    BOX((3.8*scale,-1.05*scale,-1.04),(5.83*scale,1.05*scale,1.68*scale))
    with at(1 if workboat else .5,0,d):
        a,b=(1.87,1.62) if workboat else (1.42,1.27)
        solid('ivory',(-a,-b,-.24),(a,b,1.17))
        solid('glass',(-a+.09,-b+.08,1.17),(a-.09,b-.08,2.27))
        cbox(paint,(-a-.23,-b-.23,2.27),(a+.23,b+.23,2.49),.079)
        for t in (-1,1):
            for i in range(-2,3):
                x=(a-.09)*i/2
                box('ivory',(x-.048,(b-.08)*t-.067,1.15),(x+.048,(b-.08)*t+.067,2.28))
            for y in (-b/3,b/3):
                box('ivory',((a-.09)*t-.07,y-.055,1.15),((a-.09)*t+.07,y+.055,2.28))
        tube('ivory',(0,0,2.48),(0,0,5.92),.094,.045,10)
        tube('ivory',(0,-1.34,4.84),(0,1.34,4.84),.062,seg=8)
        if far: return
        for s in (-1,1):
            ball('port' if s==1 else 'starboard',(0,1.28*s,4.9),.105)
            rope('iron',[(0,1.34*s,4.84),(0,(b-.13)*s,2.44)],.018)
            tube('steel',(-a,1.03*s,2.39),(-a-.22,1.03*s,4.18),.021,seg=6)
            tube('navy',(-a-.025,s*.67,.51),(a+.025,s*.67,.51),.052)
        tube('iron',(-a+.06,-.6,2.43),(-a+.06,-.6,3.54),.157)
        tube('iron',(-a+.06,-.6,3.51),(-a-.34,-.6,3.73),.15)
        tube('lamp',(0,0,5.89),(0,0,6.12),.098)
        for i in range(3):
            y=(i-1)*.84
            tube('ivory',(.84,y,2.6),(1.17,y,2.6),.146)
            tube('lamp',(1.16,y,2.6),(1.19,y,2.6),.121)
        cbox('teal',(-a-.089,-.48,.01),(-a,.48,1.96))
        cbox('glass',(-a-.11,-.37,1.24),(-a-.08,.37,1.83))
    for j in (4,5):
        rail=[(x,y,z+.59) for x,y,z in (r[j] for r in rows)]
        rope('steel',rail,.037)
        for k,r in enumerate(rows):
            tube('steel',r[j],rail[k],.032,seg=6)
        for k in (1,2,3):
            x,y,z=rows[k][j]
            y+=math.copysign(.13,y)
            rope('rope',[rail[k],(x,y,z-.41)],.027)
            ball('rubber' if k==1 else 'amber',(x,y,z-.69),.23,sz=1.48)
    if workboat:
        for s in (-1,1):
            tube('amber',(-4.3,1.46*s,d),(-5.8,1.46*s,5.76),.113)
            rope('iron',[(-5.8,1.46*s,5.76),(-1,1.46*s,d)],.034)
        tube('amber',(-5.8,-1.59,5.76),(-5.8,1.59,5.76),.121)
        tube('zinc',(-4.5,-1,2.14),(-4.5,1,2.14),.53,seg=18)
        for i in range(19):
            y=-.93+i*.1
            tube('rope',(-4.5,y,2.14),(-4.5,y+.088,2.14),.61,seg=16)
    else:
        cbox('navy',(-4.32,-1.15,d),(-2.12,1.15,d+.56),.12)
    # Both boats berth to starboard. Line ends wrap the piles at the piers.
    for i,x in (((1,-5),(5,7)) if workboat else ((1,-6),(5,6))):
        rope('rope',sag(rows[i][4],(x,-3.44 if workboat else -3.04,1.92),.42),.044)

def slipway():
    for k in range(24):
        x=-51.23-k*.39
        z=-.158*(k+1)
        solid('granite',(x-.39,-2.61,-6),(x,2.61,z))
        if k%4==0:
            for s in (-1,1):
                tube('iron',(x,2.5*s,z-.31),(x,2.5*s,z+.96),.061,seg=8)
    for s in (-1,1):
        tube('iron',(-51.23,s*2.5,.81),(-59.03,s*2.5,-2.35),.061,seg=8)

def details():
    with zone('wharf'):
        for s in (-1,1):
            for x in (-97,-78,-58):
                with at(x,s*25.03):
                    cbox('iron',(-.34,-.32,0),(.34,.32,.11))
                    lathe('amber',(0,0,0),[(.25,.11),(.19,.62),(.33,.66),(.32,.79)],12)
            for x,y in ((-48,s*5.45),(-75,s*27),(-47,s*24)):
                tube('iron',(x,y,0),(x,y,4.23),.089,.061)
                tube('zinc',(x,y,0),(x,y,.61),.22,.13)
                tube('lamp',(x,y,4.21),(x,y,4.76),.18,.242)
                tube('iron',(x,y,4.76),(x,y,4.99),.33,.06)
                LIGHT((x,y,4.2))
                BOX((x-.11,y-.11,0),(x+.11,y+.11,4.7))
            for k in range(4):
                y=s*(4.15+2.6*k)
                for t in (-1,1):
                    rope('rope',[(-50.85,y,0),(-51.35,y+.27*t,-.14),(-51.45,y+.23*t,-1.11)],.037)
                rope('rubber',[(-51.44,y+.48*cos(i*TAU/22),-1.42+.48*sin(i*TAU/22)) for i in range(23)],.154,9)
            for i in range(4):
                ring('rope',-58.6,s*16.88,-.752+i*.069,.41-i*.016,.038,16)
        # Sorting table and a small lean-to on the north side.
        with at(-37,10):
            for x in (-3.5,3.5):
                for y in (-4.2,4.2):
                    solid('oak',(x-.13,y-.13,0),(x+.13,y+.13,3.82+.13*x))
                    beam('oak',(x,y,2.58),(x-.38*x,y,3.77+.08*x),.17,.17)
                box('wood',(x-.15,-4.43,3.49+.13*x),(x+.15,4.43,3.78+.13*x))
            for i in range(19):
                y=i*.52-4.68
                beam('zinc',(-4.04,y,3.29),(4.04,y,4.34),.527,.121)
            solid('oak',(-2.51,-3.7,0),(-1.6,3.7,.98))
            cbox('wood',(-2.67,-3.85,.98),(-1.49,3.85,1.12),.048)
        for k,(x,y,count) in enumerate(((-43,-14,2),(-43,-12.7,1),(-44.5,-13.6,3),
                                         (-36,7,2),(-34.5,7.3,1),(-35,8.6,3),(-36,13,2))):
            with at(x,y,0,(k*17)%40-15):
                BOX((-.62,-.48,0),(.62,.48,.68*count))
                for i in range(count):
                    with at(z=i*.68):
                        box('oak',(-.62,-.48,0),(.62,.48,.11))
                        for s in (-1,1):
                            for j in range(4):
                                z=.11+j*.143
                                box('wood',(-.62,s*.44-.04,z),(.62,s*.44+.04,z+.127))
                                box('wood',(s*.58-.04,-.41,z),(s*.58+.04,.41,z+.127))
                            for t in (-1,1):
                                box('oak',(s*.5-.05,t*.34-.05,0),(s*.5+.05,t*.34+.05,.68))
        for x,y in ((-43.6,12),(-44.5,11),(-43.8,10)):
            with at(x,y):
                BOX((-.51,-.51,0),(.51,.51,1.5))
                for i in range(3):
                    z=.52*i
                    for h in (z+.04,z+.47): ring('iron',0,0,h,.52,.034,14)
                    for j in range(14):
                        with at(turn=j*360/14):
                            rope('oak',[(.52,0,z),(.52,0,z+.46),(.23,0,z+.46),(.17,0,z+.21)],.024)

exec((ROOT/'tools/gannet/residence.py').read_text(encoding='utf8'))
for far,name in ((True,'headland'),(False,'island')):
    G.clear()
    BOXES.clear()
    LIGHTS.clear()
    geology()
    stonework()
    lighthouse()
    chandlery()
    residence()
    with zone('jetty'):
        pier(16,32)
        pier(-16,36)
        if not far:
            slipway()
            stairs()
    with zone('fleet'):
        with at(-71,10.8,sea,180): boat('teal',True)
        with at(-76,-11.2,sea): boat('navy',False)
    print(name,write_mesh(str(out/(name+'.mesh'))),'triangles')
# Near trim extends the main collision and light list.
G.clear()
details()
estate_detail()
print('harbour',write_mesh(str(out/'harbour.mesh')),'triangles')
with (out/'island.col').open('w',newline='\n') as f:
    f.write('nograss -52 -20 -25 20\nnograss -31 -66 -25 -18\n')
    f.write('nograss -26 -4 14 4\nnograss 14 -25 66 25\n')
    for x,y,z,a,b,c in BOXES:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,_ in LIGHTS:
        f.write('light %.3f %.3f %.3f\n'%(x,z,-y))
print(len(BOXES),'collision boxes,',len(LIGHTS),'lights')

"""Roadside dining rooms. From the repo root, run
blender -b --python tools/roadside_cafes/make_cafes.py
then run make_art.py in the same folder and bake navigation for each package with vibe_navbake.
Model in metres facing south. Rotate every layer, box, light and seat together
to face the road. Z=0 is the terrace height in the package's terrace.places.
"""
import math
import random
import sys
from pathlib import Path
from math import sin, cos, pi
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'gasstation'))
import make_gasstation as g

ROOT = Path(g.PKG).parent
box, tube, quad, text = g.box, g.cyl, g.quad, g.text
F = .19                       # finished floor, one kerb above the parking bays
MAT = {
    'pavers': '41 .97 .93 .86 tile 1.8',
    'asphalt': '38 .82 .81 .79 tile 3.2',
    'concrete': '28 .90 .86 .79 tile 2.8',
    'oak': '26 1.12 .89 .67 tile 1.45',
    'walnut': '26 .54 .34 .24 tile 1.8',
    'brick': '37 .88 .85 .78 tile 1.6',
    'plaster': '48 1 .90 .72 tile 2.2',
    'tile': '42 .80 .94 .94 tile 1.3 own .07 .06 .05',
    'slate': '-5 .055 .071 .079',
    'iron': '-2 .083 .091 .087',
    'brass': '-2 .81 .52 .22',
    'steel': '-22 .65 .67 .65',
    'linen': '-1 .99 .82 .56 nolod',
    'cup': '-1 .94 .92 .87',
    'coal': '-1 .023 .029 .032',
    'wine': '-1 .46 .033 .042',
    'terra': '-1 .60 .19 .084',
    'green': '-1 .055 .21 .064',
    'sage': '-1 .24 .41 .094',
    'gold': '-1 .97 .51 .075',
    'letter': '-1 1 .87 .61 glow 1.6 1.23 .76 day',
    'bulb': '-1 1 .8 .49 glow 3 1.72 .64 night lamp .4 2',
    'lens': '-1 1 .83 .58 glow 2.1 1.49 .71 day',
}
# The longitudinal road survey is relative to each driveway, in metres.
# Rows give local x, distance forward to the asphalt edge and its elevation.
# These profiles stay independent of the bake of the level that uses them.
SITES = [
    ('poppy_cafe', -1, 'POPPY', 'COFFEE   &   DONUTS', '.57 .028 .047', '.24 .025 .032', '1 .21 .12',
     [(-12,16.91,-.069),(-8,16.88,-.034),(-4,16.83,-.006),(0,16.78,.015),
      (4,16.72,.021),(8,16.65,.010),(12,16.57,-.028)]),
    ('pine_ember', 1, 'PINE & EMBER', 'GRILL   /   TAPROOM', '.046 .17 .125', '.02 .061 .045', '1 .46 .10',
     [(-12,16.81,.005),(-8,16.69,.004),(-4,16.58,.002),(0,16.56,-.001),
      (4,16.57,-.003),(8,16.60,-.006),(12,16.67,-.006)]),
    ('tide_club', -1, 'TIDE CLUB', 'BAR   /   FRESH JUICE', '.029 .39 .38', '.019 .103 .138', '.11 .94 .89',
     [(-12,16.98,.06),(-8,16.79,.021),(-4,16.62,-.005),(0,16.46,-.019),
      (4,16.30,-.020),(8,16.15,-.007),(12,16.02,.021)]),
]
g.STRUCT.update(('oak','walnut','asphalt','concrete','tile','plaster','pavers','brick','slate','linen'))
SIDES = (-1, 1)


def world(x, y, z):
    return -side*y, z, -side*x


def bounds(x0, y0, x1, y1):
    a, _, b = world(x0,y0,0)
    c, _, d = world(x1,y1,0)
    return min(a,c), min(b,d), max(a,c), max(b,d)


def save(file, content):
    with (out/file).open('w', encoding='ascii', newline='\n') as f:
        f.write(content.rstrip()+'\n')


def mesh(file):
    used.update(g.G)
    def rotate(p):
        return Vector((-side*p.y, side*p.x, p.z))
    for k, verts in g.G.items():
        g.G[k] = [(rotate(p),rotate(n),uv) for p,n,uv in verts]
    g.write_mesh(out / file)
    print(out.name, file, sum(len(v)//3 for v in g.G.values()), 'triangles')
    g.G.clear()


def distant():
    box('asphalt', (-11,-16,0), (11,8,.06))
    box(wall, (-6.5,-1,.06),(6.5,6.6,3.8))
    box('shade',(-5.95,-1.03,F),(5.95,-1,3.0))
    if pine:
        box('brick',(4,3,3.8),(5,4,6.42))
        for s in SIDES:
            g.quad2('slate',(0,-2,6.67),(7*s,-2,3.62),(7*s,7,3.62),(0,7,6.67))
        g.tri('walnut',(-7,-1,3.7),(7,-1,3.7),(0,-1,6.6))
        g.tri('walnut',(7,6.6,3.7),(-7,6.6,3.7),(0,6.6,6.6))
    elif tide:
        box('shade',(-7,-3.3,3.7),(7,7,4.14))
        box('accent',(-7,-3.36,3.87),(7,-3.3,4))
        box('oak',(-6.9,-6.2,3.23),(6.9,-3.3,3.42))
    else:
        box('plaster',(-6.7,-1.3,3.8),(6.7,6.75,4.86))
        box('accent',(-6.5,-2.9,2.95),(6.5,-1,3.25))
        box('shade',(-3.3,-1.4,3.7),(3.3,-1.3,4.9))
    mesh('far.mesh')


def nums(row):
    return ' '.join(f'{v:.4f}' for v in row)


def mark(x0,y0,x1,y1):
    paint.append('line '+nums((*world(x0,y0,.06),*world(x1,y1,.06)))+' .095 white wear .21')


def site():
    box('asphalt',(-11,-11,-.54),(11,8,.06))
    col.append('pad '+nums((*bounds(-11,-11,11,8),.06,.06)))
    # Lay the last six metres in short runs to follow the road camber.
    def verge(x):
        for (u,d,h),(v,e,k) in zip(profile,profile[1:]):
            if u <= x <= v:
                t = (x-u)/(v-u)
                return x, -(d+(e-d)*t+.18), h+(k-h)*t-.018

    for i in range(-11,11):
        a,b = verge(i), verge(i+1)
        quad('asphalt',(i,-11,.06),a,b,(i+1,-11,.06))
        quad('asphalt',a,(i,a[1]-.31,a[2]-.1),(i+1,b[1]-.31,b[2]-.1),b)
        x0,z0,x1,z1 = bounds(i,-11,i+1,(a[1]+b[1])/2)
        h = (a[2]+b[2])/2
        heights = (.06,h) if side>0 else (h,.06)
        col.append('pad '+nums((x0,z0,x1,z1,*heights)))
        if i in (-11,10):
            x,y,z = a if i<0 else b
            g.quad2('concrete',(x,-11,.06),(x,y,z),(x,y,-.55),(x,-11,-.55))
    col.append('nograss '+nums(bounds(-11,-17.35,11,8)))
    col.append('shelter '+nums((*bounds(-6.5,-1,6.5,6.55),6.65 if pine else 4.65,1)))
    box('pavers',(-11,-6.8,-.25),(11,8,F),True)
    box('tile' if not pine else 'oak',(-6.3,-1,F),(6.3,6.3,F+.015))
    # Wheel stops and four striped parking spaces leave the centre open.
    for s in SIDES:
        for x in (3.15,6.38,9.61):
            mark(x*s,-7.03,x*s,-11.78)
        mark(s*3.15,-7.03,s*9.61,-7.03)
        for x in (4.76*s,8*s):
            box('concrete',(x-.87,-7.77,.06),(x+.87,-7.54,.21),True)
        box('concrete',(s*1.52,-6.82,.06),(s*10.99,-6.69,F+.017))
        # Raised borders along the outside edges.
        box('concrete',(s*10.65,-6.62,F),(s*11,7.99,.43),True)
    box('concrete',(-10.65,7.72,F),(10.65,8,.43),True)
    # Keep the centre bays free for the player.
    for s in SIDES:
        occupied = (s==1 if pine else s==-1) or tide
        if occupied:
            col.append('bay '+nums((*world(s*8,-9.85,.06),-side*pi/2,1)))
    for x in (-1.48,1.48):
        tube('iron',(x,-6.45,F),(x,-6.45,1.08),.084)
        tube('bulb',(x,-6.45,.90),(x,-6.45,1.02),.086)
        g.collide((x-.09,-6.54,F),(x+.09,-6.36,1.08))


def pot(x,y,r,h,scale):
    if pine:
        # Coopered barrel tubs with steel hoops and dwarf conifers.
        tube('oak',(x,y,F),(x,y,F+h),r*.89,16,r1=r)
        for t in (.1,.86):
            tube('iron',(x,y,F+h*t),(x,y,F+h*t+.064),r*(.918+.11*t),16)
        tube('walnut',(x,y,F+h),(x,y,F+h+1.53*scale),.054,9,r1=.018)
        for k in range(8):
            z = F+h+(.16+k*.173)*scale
            for i in range(10):
                a = i*pi/5+2.4*k
                r0 = (.54-.055*k)*scale*rng.uniform(.8,1.12)
                def tip(t,angle,h0):
                    return (x+t*r0*cos(a+angle), y+t*r0*sin(a+angle), z+h0*scale)
                color = 'green' if rng.random()<.78 else 'sage'
                for s in SIDES:
                    g.quad2(color,(x,y,z+.23*scale),tip(.67,.46*s,-.05),
                            tip(1,0,rng.uniform(-.1,.02)),tip(.6,0,.1))
        g.collide((x-r,y-r,F),(x+r,y+r,F+h+1.3*scale))
        return
    if tide:
        box('concrete',(x-r,y-r,F),(x+r,y+r,F+h),True)
        box('walnut',(x-r*.94,y-r*.94,F+h),(x+r*.94,y+r*.94,F+h+.016))
        scale *= 1.35
    else:
        tube('terra',(x,y,F),(x,y,F+h),r*.67,18,r1=r)
        tube('terra',(x,y,F+h-.065),(x,y,F+h+.01),r+.028,18)
        tube('walnut',(x,y,F+h),(x,y,F+h+.017),r*.904,18)
        g.collide((x-r*.86,y-r*.86,F),(x+r*.86,y+r*.86,F+h))
    # Fan of curved leaves with a folded midrib.
    z = F+h+.02
    for i in range(23):
        a = i*2.4
        reach = rng.uniform(.26,.65)*scale
        height = rng.uniform(.42,1.13)*scale
        w = rng.uniform(.028,.095)*scale
        dx,dy = cos(a),sin(a)
        mat = rng.choice(['green','green','sage'])
        def point(d,k=0):
            return (x+dx*reach*d-dy*w*k,y+dy*reach*d+dx*w*k,
                    z+height*(1.9*d-d*d*1.16)-.038*abs(k))
        for sign in SIDES:
            g.quad2(mat,point(0),point(.45,sign),point(1),point(.56))
        if not tide and i%3==0:
            tip = (x+dx*.32,y+dy*.32,z+.64*scale+.04*(i%4))
            tube('green',(x,y,z),tip,.014,5)
            tube('wine' if i%2 else 'gold',tip,(tip[0],tip[1],tip[2]+.115),.04,8,r1=.083)


def post_sign():
    # A two-sided blade, high enough to be read from either approach.
    x,y = (9.32 if tide else -9.32),-5.04
    for a in (-1.22,1.22):
        box('walnut',(x-.09,y+a-.085,F),(x+.09,y+a+.085,3.98),True)
        box('brass',(x-.11,y+a-.10,.35),(x+.11,y+a+.10,.52))
    box('shade',(x-.14,y-1.28,1.38),(x+.14,y+1.28,3.85),True)
    box('accent',(x-.18,y-1.35,3.76),(x+.18,y+1.35,3.96))
    for s,face in ((-1,'W'),(1,'E')):
        for h in (1.48,2.38,3.69):
            box('brass',(x+s*.144,y-1.19,h),(x+s*.16,y+1.19,h+.034))
        text('letter', 'BAR' if tide else 'GRILL' if pine else 'CAFE',
             .63,(x+s*.16,y,2.81),face,.014)
        text('neon','OPEN',.45,(x+s*.16,y,1.78),face,.013)


def pendant(x,y,z,drop):
    bot = z-drop
    tube('iron',(x,y,bot+.12),(x,y,z),.015,7)
    tube('brass',(x,y,bot),(x,y,bot+.27),.30,20,r1=.084)
    tube('lens',(x,y,bot-.045),(x,y,bot+.01),.19,16)
    col.append('lightin '+nums(world(x,y,bot-.13))+' .23')


def festival(a,b,z,sag,n):
    last = (*a,z)
    for i in range(1,n+1):
        k = i/n
        x,y = a[0]+k*(b[0]-a[0]),a[1]+k*(b[1]-a[1])
        h = z-4*sag*k*(1-k)
        tube('iron',last,(x,y,h),.012,5)
        last = x,y,h
        if i==n:
            continue
        tube('iron',(x,y,h),(x,y,h-.098),.033,7)
        tube('bulb',(x,y,h-.095),(x,y,h-.18),.043,9,r1=.068)
        tube('bulb',(x,y,h-.18),(x,y,h-.232),.068,9,r1=.018)


def room():
    # Open frontage. Bays on the sides admit daylight and frame views through
    # the room. Keep two side aisles to get behind the counter.
    box(wall,(-6.5,6.32,F),(6.5,6.6,3.8),True)
    box('oak',(-6.48,-1.23,3.64),(6.48,6.39,3.8),True)
    for s in SIDES:
        x = 6.37*s
        box(wall,(x-.13,-1,F),(x+.13,6.32,1.14),True)
        box('oak',(x-.20,-1,1.14),(x+.20,6.31,1.24),True)
        box(wall,(x-.13,4.27,1.14),(x+.13,6.33,3.67),True)
        box('shade',(x-.13,-1,3.14),(x+.13,4.35,3.67),True)
        for y in (-.87,1.64,4.15):
            box('walnut',(x-.14,y-.116,1.23),(x+.14,y+.116,3.16),True)
        for x in (2.31*s,6.33*s):
            box(wall,(x-.18,-1.16,F),(x+.18,-.78,3.62),True)
            box('shade',(x-.218,-1.2,F),(x+.218,-.74,.61))
            box('brass',(x-.19,-1.18,.61),(x+.19,-.75,.65))
        box('walnut',(2.4*s,-1.1,F),(6.35*s,-.80,.91),True)
        box('oak',(2.4*s,-1.15,.91),(6.35*s,-.74,.99),True)
        for i in range(13):
            x = s*(2.62+.285*i)
            box('oak',(x-.08,-1.126,F+.02),(x+.08,-1.1,.895))
    box(wall,(-6.53,-1.19,3.12),(6.53,-.75,3.83),True)
    for x in (-5.32,-2.62,0,2.62,5.32):
        box('walnut',(x-.095,-.91,3.47),(x+.095,6.4,3.65))
    for x in (-3.82,0,3.82):
        pendant(x,2.81,3.62,.98)
    for x in (-4.2,4.2):
        pendant(x,-.15,3.62,.92)
        col.append('lightin '+nums(world(x,-4.12,2.56))+' .28 night')
    # Fluted bar front, kick plate, foot rail and continuous worktop.
    box('shade',(-4.3,2.8,F),(4.3,3.72,F+.974),True)
    for i in range(-39,40):
        x = i*.108
        box('oak' if not tide else 'accent',(x-.034,2.756,F+.105),(x+.034,2.81,F+.95))
    box('walnut',(-4.42,2.62,F+.97),(4.42,3.86,F+1.068),True)
    box('brass',(-4.4,2.645,F+.935),(4.4,2.68,F+.973))
    tube('brass',(-4.21,2.51,.45),(4.21,2.51,.45),.031)
    for i in range(-4,5,2):
        tube('brass',(i,2.51,.45),(i,2.8,.45),.026)
    box(wall,(-5.96,5.55,F),(5.96,6.31,1.23),True)
    box('oak',(-6,5.51,1.23),(6,6.32,1.29))
    box('tile',(-6,6.23,1.29),(6,6.32,3.53))
    for s in SIDES:
        for h in (1.72,2.35,2.98):
            box('walnut',(s*2.08,5.83,h),(s*5.96,6.26,h+.071))
            box('lens',(s*2.14,5.93,h-.022),(s*5.94,5.99,h))
        box('oak',(s*2,5.8,1.28),(s*2.10,6.27,3.37))
    box('oak',(-1.97,6.06,1.60),(1.97,6.24,3.36))
    box('coal',(-1.88,6.027,1.68),(1.88,6.06,3.28))
    text('letter',subtitle,.33,(0,6.012,2.91),'S',.009)


def parasol(x,y,r):
    # Radial panels, scalloped edge and ribs under the crown.
    tube('walnut',(x,y,F),(x,y,3.21),.043)
    tube('brass',(x,y,3.2),(x,y,3.31),.063)
    for i in range(12):
        def p(j,dist,h):
            return x+r*dist*cos(j*pi/6),y+r*dist*sin(j*pi/6),h
        mat = 'accent' if i%2 else 'linen'
        a,b = p(i,1,2.54),p(i+1,1,2.54)
        g.quad2(mat,(x,y,3.22),p(i,.46,3.01),p(i+1,.46,3.01),(x,y,3.22))
        g.quad2(mat,p(i,.46,3.01),a,b,p(i+1,.46,3.01))
        g.quad2(mat,a,p(i,1,2.39),p(i+1,1,2.39),b)
        tube('walnut',(x,y,2.92),a,.016,6)
    g.collide((x-r*.66,y-r*.66,2.5),(x+r*.66,y+r*.66,3.1))


def terraces():
    # The cafe parasols are centred on the table pedestals.
    for s in SIDES:
        if not tide and not pine:
            parasol(4.44*s,-4.03,1.94)
        pots = ((8.26,-2.16),(6.37,-5.87),(1.98,-1.56)) if pine else (
                ((6.92,-4.81),(9.26,-.97),(8.86,5.6)) if tide else
                ((7.67,-5.81),(8.09,-1.86),(2.12,-1.86),(9.49,5.84)))
        for x,y in pots:
            pot(s*x,y,.435,.61,1.26 if x>7 else .88)
        # Recessed timber bench with side arms along the outside wall.
        x = 8.67*s
        for y in (-.03,3.57):
            box('iron',(x-.31,y-.066,F),(x+.31,y+.066,.64),True)
        for i in range(5):
            box('oak',(x-.34+i*.14,-.24,.607),(x-.211+i*.14,3.8,.68))
        g.collide((x-.34,-.24,.605),(x+.35,3.8,.68))
        for y in (-.12,3.69):
            tube('iron',(x+s*.32,y,.51),(x+s*.43,y,1.18),.033)
        for z in (.86,1.025):
            box('walnut',(x+s*.35,-.20,z),(x+s*.42,3.75,z+.147),True)
    post_sign()


def poppy():
    # Tiered stucco parapet, deep cornice and two recessed arches.
    box('plaster',(-6.51,-1.19,3.8),(6.51,6.6,4.76),True)
    box('concrete',(-6.67,-1.36,4.63),(6.67,6.73,4.77))
    box('accent',(-6.74,-1.42,4.77),(6.74,6.8,4.84))
    box('shade',(-3.48,-1.54,3.59),(3.48,-1.14,5.08))
    box('brass',(-3.51,-1.56,5.02),(3.51,-1.1,5.13))
    for s in SIDES:
        for i in range(16):
            def v(j,h):
                a = pi*j/16
                return 4.32*s+1.94*cos(a),-1.17,2.24+h*sin(a)
            a,b = v(i,.82),v(i+1,.82)
            g.quad2('plaster',a,(a[0],a[1],3.16),(b[0],b[1],3.16),b)
            tube('accent',a,b,.058,7)
    # Roll-out awning with a scalloped valance and folding arms.
    for s in SIDES:
        tube('iron',(6.28*s,-1,2.11),(6.28*s,-2.81,3.02),.033)
    for i in range(32):
        x = (i-16)*.412
        mat = 'accent' if i%2 else 'linen'
        g.quad2(mat,(x,-1.24,3.62),(x,-2.96,3.04),(x+.412,-2.96,3.04),(x+.412,-1.24,3.62))
        for j in range(6):
            def end(k):
                return x+.206*(1-cos(pi*k/6)),-2.96,2.93-.133*sin(pi*k/6)
            a,b = end(j),end(j+1)
            g.quad2(mat,a,b,(b[0],b[1],3.04),(a[0],a[1],3.04))
    tube('iron',(-6.59,-2.91,3.02),(6.59,-2.91,3.02),.033)
    for i in range(5):
        x,z = -2.42+.269*cos(i*pi*.4),4.37+.269*sin(i*pi*.4)
        tube('neon',(x,-1.55,z),(x,-1.6,z),.217,18)
    tube('letter',(-2.42,-1.60,4.37),(-2.42,-1.632,4.37),.132,18)
    text('letter',title,1.08,(.48,-1.566,4.12),'S',.019, squeeze=1.22)
    text('letter',subtitle,.378,(.49,-1.568,3.71),'S',.014)
    for s in SIDES:
        box('accent',(3.7*s,-1.25,4.11),(6.39*s,-1.2,4.19))
        box('brass',(3.7*s,-1.25,4.28),(6.39*s,-1.2,4.32))


def lodge():
    # High timber gable with a ribbed metal roof and flue.
    for s in SIDES:
        eave = 7.17*s
        g.quad2('slate',(0,-2.48,6.67),(eave,-2.48,3.5),(eave,7.36,3.5),(0,7.36,6.67))
        g.quad2('oak',(0,-2.48,6.5),(eave,-2.48,3.33),(eave,7.36,3.33),(0,7.36,6.5))
        for i in range(16):
            k = i/16
            tube('iron',(eave*k,-2.48,6.68-3.17*k),(eave*k,7.36,6.68-3.17*k),.036,6)
        for y in (-2.47,7.34):
            tube('walnut',(0,y,6.56),(eave,y,3.39),.148,8)
        tube('iron',(eave,-2.56,3.43),(eave,7.36,3.43),.12)
        for y in (-1.84,1.76,5.36):
            tube('oak',(0,y,6.41),(eave,y,3.23),.126,6)
        box('brick',(6.44*s,-1.88,F),(6.96*s,-1.35,1.16),True)
        box('walnut',(6.53*s,-1.8,1.16),(6.88*s,-1.42,3.75),True)
        tube('oak',(6.7*s,-1.61,2.35),(5.5*s,-1.61,3.68),.099,8)
        tube('walnut',(6.69*s,-1.67,2.14),(6.69*s,-1.67,3.67),.085,8)
    for y in (-1.15,6.46):
        g.quad2('walnut',(-6.46,y,3.68),(6.46,y,3.68),(0,y,6.58),(-6.46,y,3.68))
    for k in range(-24,25):
        x = .255*k
        box('oak',(x-.046,-1.204,3.76),(x+.046,-1.15,6.58-.44*abs(x)))
    box('brick',(3.92,2.9,3.76),(4.86,3.82,6.16),True)
    box('concrete',(3.77,2.75,6.16),(5.01,3.96,6.34))
    tube('iron',(4.37,3.31,6.34),(4.37,3.31,6.82),.25)
    box('shade',(-4.46,-1.44,3.3),(4.46,-1.19,4.67))
    for z in (3.3,4.61):
        box('brass',(-4.52,-1.473,z),(4.52,-1.2,z+.065))
    text('letter',title,.91,(0,-1.47,3.89),'S',.016)
    text('neon',subtitle,.375,(0,-1.47,3.46),'S',.012)
    # Pine silhouette cut into a glowing amber disc.
    tube('neon',(0,-1.21,5.38),(0,-1.36,5.38),.639,40)
    for z,w in ((4.98,.49),(5.24,.39),(5.5,.25)):
        g.tri('shade',(-w,-1.38,z),(w,-1.38,z),(0,-1.38,z+.466))
    # A covered side porch over each dining table, open above the entry.
    for s in SIDES:
        a,b = 2.71*s,6.99*s
        g.quad2('slate',(a,-1.79,3.55),(b,-1.79,3.55),(b,-6.12,2.99),(a,-6.12,2.99))
        box('walnut',(a,-6.15,2.79),(b,-5.99,3.03),True)
        for k in range(9):
            x = a+(b-a)*k/8
            tube('iron',(x,-1.79,3.55),(x,-6.12,2.99),.028,6)
            if k%4==0:
                tube('oak',(x,-1.79,3.46),(x,-6.12,2.9),.088,6)
        for x in (2.92*s,6.83*s):
            box('walnut',(x-.084,-6.04,F),(x+.084,-5.85,2.93),True)
            box('iron',(x-.11,-6.06,F),(x+.11,-5.83,.56))
        festival((a,-6.08),(b,-6.08),2.79,.16,9)
    for s in SIDES:
        for i in range(7):
            x = s*(7.64+.41*i)
            for k in range(5-i%2):
                z = .383+k*.34
                y = 5.12+rng.random()*.25
                tube('walnut',(x,y,z),(x,6.47,z),.196,10)
                tube('oak',(x,y-.015,z),(x,y,z),.164,10)
        g.collide((s*7.42,5.08,F),(s*10.36,6.5,1.86))


def club():
    # Long cantilever over the bar, louvred shade and sail fin above it.
    box('shade',(-7,-3.29,3.67),(7,6.9,4.31),True)
    box('accent',(-7.09,-3.38,4.31),(7.09,6.98,4.45))
    box('neon',(-7.05,-3.34,3.78),(7.05,6.95,3.843))
    for s in SIDES:
        x = s*6.86
        box('oak',(x-.114,-6.18,F),(x+.114,-5.95,3.51),True)
        box('oak',(x-.113,-6.36,3.25),(x+.113,6.34,3.53),True)
    box('oak',(-7.08,-6.34,3.23),(7.08,-6.1,3.46),True)
    for i in range(-17,18):
        x = .40*i
        box('walnut',(x-.081,-6.52,3.465),(x+.081,-3.05,3.682))
    for y in (-6.22,-3.24):
        festival((-6.86,y),(6.86,y),3.24,.4,21)
    box('shade',(-4.76,-3.27,4.41),(4.76,-2.95,5.93),True)
    box('oak',(-4.84,-3.34,5.91),(4.84,-2.91,6.02))
    text('letter',title,1.1,(.81,-3.302,4.99),'S',.023)
    text('neon',subtitle,.4,(.81,-3.305,4.53),'S',.015)
    for a,b,h in ((-4.19,-3.51,5.78),(-2.83,-3.39,5.48)):
        g.quad2('letter' if a<-4 else 'neon',(a,-3.33,4.97),(b,-3.33,4.97),
                (b,-3.33,h),(a,-3.33,4.97))
    for j in range(2):
        for i in range(16):
            def wave(k):
                return (-4.35+.111*k,-3.34,4.61+.169*j+.05*sin(.72*k))
            tube('neon',wave(i),wave(i+1),.027,6)
    for s in SIDES:
        for i in range(8):
            x = s*(5.18+.23*i)
            box('oak',(x-.045,-3.34,3.9),(x+.045,-3.30,4.31))


def cup(x,y,z):
    tube('cup',(x,y,z),(x,y,z+.014),.113,16)
    tube('cup',(x,y,z+.014),(x,y,z+.119),.051,16,r1=.075)
    tube('walnut',(x,y,z+.119),(x,y,z+.121),.066,16)
    for i in range(7):
        def rim(j):
            return x+.058+.048*sin(pi*j/7),y,z+.072+.039*cos(pi*j/7)
        tube('cup',rim(i),rim(i+1),.01,6)


def bottle(x,y,z,mat,h):
    tube(mat,(x,y,z),(x,y,z+h*.66),.063,10)
    tube(mat,(x,y,z+h*.66),(x,y,z+h*.82),.063,10,r1=.026)
    tube(mat,(x,y,z+h*.82),(x,y,z+h),.026,10)
    tube('linen',(x,y,z+h*.18),(x,y,z+h*.49),.064,10)
    tube('brass',(x,y,z+h*.97),(x,y,z+h),.029,10)


def table(x,y):
    # A single pedestal with two bentwood chairs.
    floor = F+(.015 if y>0 else 0)
    z = floor+.768
    tube('iron',(x,y,floor),(x,y,floor+.054),.298,16)
    tube('iron',(x,y,floor),(x,y,z-.05),.068)
    tube('walnut',(x,y,z-.075),(x,y,z),.617,32)
    tube('brass',(x,y,z-.032),(x,y,z-.011),.619,32)
    tube('oak',(x,y,z),(x,y,z+.013),.604,32)
    g.collide((x-.48,y-.48,floor),(x+.48,y+.48,z))
    for s in SIDES:
        cx = x+s*1.03
        seat = floor+.47
        for a in SIDES:
            for b in SIDES:
                tube('iron',(cx+a*.247,y+b*.229,floor),(cx+a*.162,y+b*.137,seat),.023,8)
            tube('walnut',(cx+.163*s,y+a*.146,seat),(cx+s*.28,y+a*.213,seat+.4),.024,8)
        tube('walnut',(cx,y,seat-.063),(cx,y,seat-.03),.267,18)
        tube('accent',(cx,y,seat-.03),(cx,y,seat),.249,18)
        def arc(j,h):
            return cx+s*.358*cos(j*.264),y+.35*sin(j*.264),seat+h
        for j in range(-4,4):
            g.quad2('walnut',arc(j,.27),arc(j+1,.27),arc(j+1,.455),arc(j,.455))
            tube('oak',arc(j,.455),arc(j+1,.455),.022,7)
        g.collide((cx-.23,y-.23,floor),(cx+.23,y+.23,seat))
        g.collide((cx+s*.235,y-.21,seat),(cx+s*.34,y+.21,seat+.45))
        nav.append('seat chair '+nums((*world(cx,y,seat),pi if s*side>0 else 0)))
        if tide or (pine and s==1):
            tube('gold' if s>0 else 'terra',(x+s*.399,y,z+.013),(x+s*.399,y,z+.221),.057,14,r1=.077)
            tube('cup',(x+s*.399,y,z+.22),(x+s*.399,y,z+.247),.077,14)
            tube('accent',(x+s*.399,y,z+.23),(x+s*.44,y+.027,z+.35),.007,6)
        else:
            cup(x+s*.401,y-.049,z+.013)
    # A candle in a brass holder, shielded from the wind.
    tube('brass',(x,y-.302,z+.013),(x,y-.302,z+.043),.077)
    tube('bulb',(x,y-.302,z+.043),(x,y-.302,z+.153),.064)


def backbar():
    for s in SIDES:
        for j in range(3):
            for i in range(13):
                x = s*(2.33+.271*i)
                h = 1.792+j*.63
                if not tide and not pine and j==1:
                    box(('wine','green','terra')[i//5],(x-.11,5.94,h),(x+.11,6.17,h+.313))
                    box('linen',(x-.085,5.93,h+.095),(x+.085,5.94,h+.214))
                else:
                    bottle(x,6,h,rng.choice(('green','walnut','gold','wine','accent')),rng.uniform(.29,.446))
    # Receipt printer, customer display and a small stack of saucers.
    box('iron',(-.81,3.16,1.26),(-.49,3.443,1.43))
    box('coal',(-.9,3.09,1.42),(-.4,3.188,1.737))
    box('shade',(-.873,3.076,1.448),(-.427,3.091,1.714))
    text('letter','PAY',.117,(-.65,3.066,1.54),'S',0)
    for j in range(6):
        tube('cup',(.78,3.38,1.26+.021*j),(.78,3.38,1.28+.021*j),.137,16)
    for i in range(3):
        cup(1.37+i*.358,3.28,1.26)
    if tide or pine:
        # Three draught taps with ceramic handles and drip tray.
        for i in range(3):
            x = -3.42+i*.38
            tube('brass',(x,3.32,1.26),(x,3.32,1.882),.063)
            tube('brass',(x,3.32,1.81),(x,3.07,1.81),.037)
            tube('steel',(x,3.09,1.81),(x,3.09,1.74),.021)
            tube(('wine','gold','green')[i],(x,3.25,1.82),(x,3.19,2.079),.039,r1=.067)
        box('steel',(-3.79,2.9,1.26),(-2.31,3.26,1.28))
        for i in range(8):
            bottle(2.41+i*.218,3.36,1.26,rng.choice(('green','walnut','gold')),rng.uniform(.29,.428))
    else:
        # Espresso machine, group heads, dials and croissants.
        box('steel',(-3.76,3.01,1.26),(-2.4,3.67,1.35))
        box('wine',(-3.76,3.49,1.35),(-2.4,3.67,1.95))
        box('accent',(-3.76,3.02,1.71),(-2.4,3.67,1.98))
        for i in range(3):
            x = -3.52+i*.44
            tube('steel',(x,3.23,1.62),(x,3.23,1.71),.097)
            tube('iron',(x,3.23,1.64),(x+.12,2.993,1.64),.023)
            tube('brass',(x,3.02,1.838),(x,2.99,1.838),.089)
            tube('cup',(x,2.99,1.838),(x,2.98,1.838),.067)
            cup(x,3.237,1.35)
        box('walnut',(2.48,2.867,1.258),(4.07,3.64,1.307))
        for i in range(4):
            for j in range(2):
                for k in range(-3,4):
                    x = 2.71+i*.376+k*.037
                    y = 3.09+j*.344-k*k*.011
                    tube('terra' if k%2 else 'gold',(x-.019,y,1.381),(x+.022,y,1.381),
                         .091-abs(k)*.018,10)
    menu = [('ALE','5'),('RIBS','14'),('STEW','9')] if pine else (
            [('MANGO','5'),('LIME','4'),('PUNCH','8')] if tide else
            [('ESPRESSO','3'),('LATTE','4'),('DONUT','5')])
    for i,(name,price) in enumerate(menu):
        z = 2.565-i*.345
        text('letter',name,.29,(-1.59,6.01,z),'S',0,'LEFT')
        text('letter',price,.29,(1.41,6.01,z),'S',0)
        box('brass',(-1.59,6.021,z-.052),(1.6,6.029,z-.044))
    # Pavement menu by the entrance.
    if pine:
        return
    box('oak',(2.03,-5.76,F),(3.05,-5.6,1.51),True)
    box('coal',(2.10,-5.778,F+.18),(2.98,-5.759,1.44))
    for x in (2.12,2.96):
        tube('walnut',(x,-5.17,F),(x,-5.68,1.48),.043)
    text('letter','MENU',.226,(2.54,-5.79,1.16),'S',0)
    for i,(name,price) in enumerate(menu):
        text('letter',name,.123,(2.54,-5.79,.941-i*.219),'S',0)


def people():
    # Keep the fallback graph on the same circulation paths as the navmesh.
    def node(name,x,y,parent=None):
        nav.append('node '+ident+name+' '+nums(world(x,y,F)))
        if parent:
            nav.append('link '+ident+parent+' '+ident+name)

    def spot(kind,x,y,tx,ty,h):
        yaw = math.atan2(side*(y-ty), side*(tx-x))
        nav.append('spot '+kind+' '+nums((*world(x,y,F),yaw,*world(tx,ty,h))))

    node('entry',0,-5.7)
    node('patio',0,-2.61,'entry')
    node('door',0,-.8,'patio')
    node('aisle',0,1.76,'door')
    node('till',0,4.59)
    for i,s in enumerate(SIDES):
        k = str(i)
        node('front'+k,s*4.44,-2.61,'patio')
        node('inner'+k,s*3.86,1.76,'aisle')
        node('end'+k,s*5.31,1.76,'inner'+k)
        node('service'+k,s*5.31,4.59,'end'+k)
        nav.append('link '+ident+'service'+k+' '+ident+'till')
        spot('serve',s*4.44,-2.61,s*4.44,-4.03,.96)
    spot('serve',-3.86,1.76,-3.86,.42,.96)
    spot('clerk',0,4.52,0,3.21,1.3)
    spot('queue',0,1.77,0,3.21,1.3)
    spot('waiter',4.76,1.74,4.32,3.22,1.28)
    spot('window',5.38,.29,7,.29,1.53)
    spot('browse',2.52,1.75,2.52,3.34,1.36)
    save(ident+'.nav','cafe 2\n'+'\n'.join(nav))


def export():
    for a,b in g.COL:
        x0,z0,x1,z1 = bounds(*a[:2],*b[:2])
        col.append('box '+nums((x0,a[2],z0,x1,b[2],z1)))
    save('cafe.col','\n'.join(col))
    save('parking.paint','\n'.join(paint))
    people()
    plot = nums(bounds(-11,-18,11,8))
    save('place.pkg',f"""vibe-place 2
id {ident}
version 1
slab
places terrace.places
box plot {plot} top 7
stream far far.mesh read 1800 free 2040
stream main building.mesh read 590 free 705
stream interior service.mesh read 164 free 210
level near in 125 out 148 draw main:* interior:* cars
level middle in 450 out 518 draw main:* carboxes
level far draw far:*
parked take 1 1 with main within 125 148
col cafe.col
paint parking.paint
nav {ident}.nav
roomlights 54 72 day
"""+'\n'.join('material '+k+' '+MAT[k] for k in sorted(used)))


for ident, side, title, subtitle, accent, shade, neon, profile in SITES:
    out = ROOT / ident
    pine, tide = ident == 'pine_ember', ident == 'tide_club'
    wall = 'walnut' if pine else 'shade' if tide else 'plaster'
    MAT.update(accent='-1 '+accent+' nolod', shade='-1 '+shade,
               neon='-1 '+neon+' glow '+neon+' day')
    rng = random.Random(570)
    used, col, nav = set(), [], []
    paint = ['vibe-paint 1', 'wear_seed 233']
    g.COL.clear()
    distant()
    site()
    room()
    if pine:
        lodge()
    elif tide:
        club()
    else:
        poppy()
    terraces()
    mesh('building.mesh')
    table(-4.44,-4.03)
    table(4.44,-4.03)
    table(-3.86,.42)
    backbar()
    mesh('service.mesh')
    export()

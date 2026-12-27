"""Westvale recovery yard and landfill. Run in Blender 5.3 with -b --python.
Coordinates are metres east, north, up. South gate at (0,-80), weighbridge
then the haul ramp to the east. Service yard to the west, drop-off to the east.
"""
from pathlib import Path
from contextlib import contextmanager
import sys
from mathutils import noise

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/mesh/site_details.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
OUT = ROOT / 'levels/city/places/recycling'
OUT.mkdir(exist_ok=True, parents=True)
noise.seed_set(2316)
rng = random.Random(2316)
sin, cos = math.sin, math.cos
fine_parts = {}
records = ['nograss -98.4 -80.4 98.4 80.4', 'pad -98 -80 98 80 0 0', 'gate 0 0 80']


@contextmanager
def fine(enabled=True):
    global G
    prev, G = G, fine_parts if enabled else G
    try:
        yield
    finally:
        G = prev


def plate(m, x, y, z, w, d, h, r=0, col=False):
    a, b = (x-w/2, y-d/2, z), (x+w/2, y+d/2, z+h)
    if r:
        cbox(m, a, b, r)
    else:
        box(m, a, b)
    if col:
        BOX(a, b)


def decal(m, x, y, w, d, z=.012):
    quad(m,(x-w/2,y-d/2,z),(x+w/2,y-d/2,z),(x+w/2,y+d/2,z),(x-w/2,y+d/2,z))


def post(m,x,y,h,r=.1,z=0,n=12):
    tube(m,(x,y,z),(x,y,z+h),r,seg=n)


def text(body, x, y, z, height, m='letters', width=100):
    # Use real font contours including counters, with a shallow metal return.
    font = bpy.data.curves.new('Wayfinding','FONT')
    font.body = body
    font.align_x = font.align_y = 'CENTER'
    font.resolution_u = 3
    font.extrude = .009
    obj = bpy.data.objects.new('Wayfinding',font)
    bpy.context.collection.objects.link(obj)
    mesh = obj.to_mesh()
    mesh.calc_loop_triangles()
    width0 = max(v.co.x for v in mesh.vertices)-min(v.co.x for v in mesh.vertices)
    scale = min(height/.69,width/max(width0,.1))
    for f in mesh.loop_triangles:
        verts = [mesh.vertices[i].co for i in f.vertices]
        if all(v.z < 0 for v in verts):
            continue
        tri(m, *((x+scale*v.x,y-v.z,z+scale*v.y) for v in verts))
    obj.to_mesh_clear()
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.curves.remove(font)


def recycle(x,y,z,r):
    # Three broad chevron arrows around a triangular void.
    for i in range(3):
        angle = TAU*i/3
        def p(a,b):
            return (x+r*(a*cos(angle)-b*sin(angle)),y,z+r*(b*cos(angle)+a*sin(angle)))
        quad2('citrus',p(-.64,.32),p(.18,.32),p(.18,.65),p(-.46,.65))
        tri2('citrus',p(.14,.14),p(.14,.83),p(.62,.49))


def bollard(x,y):
    with fine():
        post('yellow',x,y,1.08,.112)
        for z in (.64,.86):
            post('black',x,y,.105,.116,z)
        plate('iron',x,y,0,.32,.32,.065,.015)
    BOX((x-.115,y-.115,0),(x+.115,y+.115,1.08))


def pole(x,y):
    post('stained',x,y,.8,.36)
    tube('zinc',(x,y,.75),(x,y,11),.152,.085,12)
    plate('iron',x,y,10.7,2.4,.15,.13)
    for s in (-1,1):
        plate('zinc',x+s,y,10.66,.68,1.06,.22,.035)
        plate('lamp',x+s,y,10.62,.61,.97,.05)
    LIGHT((x,y,10.47))
    BOX((x-.25,y-.25,0),(x+.25,y+.25,10.8))


def barriers(x,y,length,turn=0):
    with at(x,y,0,turn):
        count=round(length/3)
        BOX((0,-.28,0),(length,.28,.96))
        for i in range(count):
            a,b=i*length/count+.022,(i+1)*length/count-.022
            # Cast barrier with a flared foot, chamfered top and lift sockets.
            profile=[(-.36,0),(.36,0),(.36,.2),(.15,.55),(.12,.95),(-.12,.95),(-.15,.55),(-.36,.2)]
            for j,(u,v) in enumerate(profile):
                q,t=profile[(j+1)%len(profile)]
                quad('block',(a,u,v),(a,q,t),(b,q,t),(b,u,v))
                for end in (a,b):
                    pts=[(end,0,.4),(end,u,v),(end,q,t)]
                    tri('stained',*(pts if end==b else pts[::-1]))
            with fine():
                for w in (.3,.7):
                    decal('iron',a+(b-a)*w,0,.15,.09,.953)
                plate('orange',a+.2,0,.958,.14,.08,.105)


def fence(x,y,length,turn):
    with at(x,y,0,turn):
        BOX((0,-.06,0),(length,.06,2.38))
        n=math.ceil(length/4.15)
        plate('stained',length/2,0,0,length,.24,.31)
        for z in (.56,2.12):
            plate('zinc',length/2,0,z,length,.084,.085)
        for i in range(n+1):
            t=i*length/n
            plate('pine',t,0,0,.115,.115,2.42)
            with fine():
                if i < n:
                    for j in range(1,14):
                        plate('zinc',t+j*length/n/14,0,.31,.032,.035,1.99)
                if i%5==1:
                    beam('pine',(t,0,.34),(t+2.75,0,2.11),.08,.075,0)


def entrance():
    # The road bakes at ~4 m intervals and the final sample falls short of
    # the slab. Fan the apron out from the last section of asphalt to the gate.
    with zone('apron'):
        records.extend(['nograss -9 80 9 90.5', 'pad -4.4 80 4.4 90 0 0'])
        def point(i,s,z=0):
            t=i/6
            return (s*(4.4+3.62*t*t*(3-2*t)), -90+10*t, z)
        for i in range(6):
            a,b,c,d=point(i,-1),point(i,1),point(i+1,1),point(i+1,-1)
            quad('apron',a,b,c,d)
            for s in (-1,1):
                u,v=point(i,s),point(i+1,s)
                quad2('stained',u,v,point(i+1,s,-.48),point(i,s,-.48))
                mid=(u[0]+v[0])/2
                if abs(mid)>4.41:
                    BOX((min(mid,s*4.4),u[1],-.5),(max(mid,s*4.4),v[1],0))
                beam('ivory',(u[0]-.36*s,u[1],.012),(v[0]-.36*s,v[1],.012),.144,.012,0)
        quad2('stained',point(0,-1),point(0,1),point(0,1,-.48),point(0,-1,-.48))
        for s in (-1,1):
            decal('ivory',s*.095,-85,.082,9.8)
            for i in (0,2,4):
                x,y,_=point(i,s)
                plate('block',x+s*.36,y,-.55,.56,.63,.57,.035)
                bollard(x+s*.36,y)


def yard():
    # The cast slab conceals the underlying soil. The dirt begins just beyond the mill.
    plate('apron',0,0,-1.45,196,160,1.45)
    plate('haul',0,50.9,.001,194,56.2,.018)
    plate('haul',53,10,.001,87,26,.016)
    # Recess the open gates and the front fence behind the roadside lettering.
    for e in [(-98,-80,64,0),(-34,-80,4,90),(-34,-76,25,0),
              (9,-76,14,0),(23,-80,4,90),(23,-80,75,0),
              (-98,80,196,0),(-98,-80,160,90),(98,-80,160,90)]:
        fence(*e)
    for x,y in [(-93,-32),(-45,-66),(-12,-37),(13,-29),(86,-46),(87,-7),(-84,24),(-35,26),(-13,-12),(12,26),(91,49)]:
        pole(x,y)
    # Paving joints, queue markings and transverse trench drains.
    with fine():
        for i in range(-9,10):
            decal('stained',i*10,-28.5,.034,102,.004)
        for i in range(-9,3):
            decal('stained',0,8*i,195,.032,.004)
        for s in (-1,1):
            decal('ivory',s*7.6,-53,.165,53.7)
            for i in range(11):
                decal('ivory',s*.095,-78+4.9*i,.082,2.35)
            for y in (-72,-35):
                with at(s*3.8,y,0,0 if s==1 else 180):
                    decal('ivory',0,-.84,.36,2.6)
                    tri('ivory',(-1,.4,.013),(1,.4,.013),(0,2.3,.013))
        for y in (-78,-31):
            decal('iron',0,y,15,.29,.019)
            for i in range(120):
                decal('zinc',-7.4+.124*i,y,.065,.26,.025)
        for i in range(16):
            decal('ivory',24+3.45*i,-70,.1,5.75)
            if i<15:
                plate('stained',25.72+3.45*i,-72,.01,2,.19,.15,.03)
        for x in (-7.92,7.92):
            for i in range(7):
                decal('ivory',x,-75+i*.7,.92,.26,.023)
    for i in range(15):
        records.append('bay %.3f 0 69.15 3.14159 0'%(25.72+3.45*i))
    for s in (-1,1):
        plate('block',8.55*s,-75.5,0,.98,1.1,3.8,.07,True)
        plate('lamp',8.55*s,-75.5,3.79,.79,.91,.26)
        for t in (0,1.1,2.2):
            plate('pine',s*15.1,-75.35,.53+t,12.3,.12,.12)
        with fine():
            for j in range(38):
                plate('pine',s*(9.16+.32*j),-75.3,.52,.056,.06,2.45)
    # Gate identity, solid lettering and foundation bolts.
    with zone('gate'):
        plate('block',-22,-77,0,17,.95,.58,.06,True)
        plate('pine',-22,-77,.58,16.75,.71,3.85,.085,True)
        plate('citrus',-22,-77.37,4.14,16.6,.09,.115)
        recycle(-28,-77.42,2.5,1.69)
        text('WESTVALE',-20.1,-77.41,2.98,1.18,width=11.4)
        text('RECYCLING  /  LANDFILL',-20.1,-77.41,1.56,.54,'limeletters',11.35)
        for x in (-27,-21,-16):
            plate('iron',x,-77.62,4.29,1.1,.68,.13)
            plate('lamp',x,-77.8,4.24,.94,.18,.064)
        LIGHT((-22,-78.2,4.18))
        plate('pine',16,-76.9,.43,9,.29,2.6,.04,True)
        text('PUBLIC   07 - 18',16,-77.09,2.24,.48,width=8)
        text('ALL LOADS  >  SCALE',16,-77.09,1.27,.41,'limeletters',8)
        for x in (13,19):
            post('zinc',x,-76.9,.65)
    for x in (-8,8):
        for y in (-73,-58,-43):
            bollard(x,y)


def weighbridge():
    # Modular scale deck and two sets of guide rails.
    plate('iron',3.75,-55,0,5.85,21,.052)
    plate('tin',3.75,-55,.05,5.15,20.78,.036)
    records.append('pad 1.17 44.6 6.33 65.4 .086 .086')
    for x in (.98,6.52):
        plate('yellow',x,-55,.035,.23,21,.26,.028,True)
        with fine():
            for i in range(10):
                plate('iron',x,-64.2+2.06*i,.31,.12,.3,.065)
                for q in (-.086,.086):
                    post('steel',x,-64.2+2.06*i+q,.032,.034,.37,8)
    with fine():
        for i in range(9):
            decal('iron',3.75,-64+i*2.25,5.1,.055,.091)
        for x in (2.68,4.8):
            decal('zinc',x,-55,.56,20.71,.095)
    for x in (7.2,-6.8):
        y=-43 if x>0 else -66
        plate('pine',x,y,0,.69,.66,1.3,.056,True)
        with fine():
            post('steel',x,y,1.24,.057,1.24)
            plate('black',x,y,2.06,.46,.38,1,.04)
            for i,m in enumerate(('go','yellow','red')):
                tube(m,(x,y-.19,2.28+.28*i),(x,y-.248,2.28+.28*i),.096,seg=16)
            for i in range(10):
                beam('red' if i%2 else 'ivory',(x-.08*i,y-.3,1.14+i*.52),
                     (x-.08*(i+1),y-.3,1.14+(i+1)*.52),.12,.12,.004)
    with at(-13.5,-54):
        plate('block',0,0,0,7.4,11,.36,.065,True)
        plate('pine',0,0,.36,6.6,10.35,1.05,.04,True)
        plate('glass',0,0,1.4,6.37,10.2,1.81,0,True)
        plate('pine',0,0,3.16,7.1,10.73,.62,.045,True)
        plate('roof',0,0,3.78,8.35,11.8,.27,.05)
        plate('citrus',0,0,3.79,8.47,11.91,.083)
        text('WEIGH IN',0,-5.398,3.47,.38,width=5.8)
        with fine():
            for x in (-3.21,3.21):
                for i in range(7):
                    plate('iron',x,-5.07+1.69*i,1.35,.105,.106,1.93)
            for x in (-1.6,0,1.6):
                plate('iron',x,-5.14,1.37,.082,.08,1.92)
            for i in range(26):
                plate('cedar',-3.1+i*.25,-5.195,.48,.19,.067,.88,.006)
            plate('tin',0,0,4.06,2.2,1.25,1.1,.08)
            for i in range(7):
                plate('iron',0,-.64,4.21+i*.11,1.96,.07,.042)
            plate('iron',1.68,-5.27,1.61,2.4,.175,.84,.025)
            text('0 0 0 0   kg',1.68,-5.38,2.03,.29,'go',2.2)
            for x in (-2.6,2.6):
                plate('lamp',x,-5.49,3.78,.7,.39,.066)
        LIGHT((0,-5.7,3.67))
    barriers(-18,-61,9)
    barriers(-18,-47,9)


def skip(m, kind, seed):
    # Roll-off skips, with tapered skins, folded ribs, tailgate latches and hook lifts.
    plate(m,0,0,.24,3.55,7.3,.24,.05,True)
    BOX((-1.76,-3.62,.35),(1.76,3.6,2.38))
    for s in (-1,1):
        plate(m,1.72*s,0,.45,.12,7.28,1.98)
        plate(m,0,s*3.59,.48,3.36,.15,1.93)
        plate(m,s*1.72,0,2.4,.22,7.43,.17,.025)
        plate(m,0,3.59*s,2.4,3.32,.21,.17)
    with fine():
        for s in (-1,1):
            plate('iron',s*.99,0,.07,.2,6.6,.24)
            for i in range(7):
                plate(m,s*1.819,-3.42+i*1.14,.36,.13,.145,2.14,.012)
            for y in (-3.21,3.21):
                tube('iron',(.8*s,y,.21),(1.23*s,y,.21),.205,seg=14)
            post('zinc',1.31*s,-3.761,1.73,.048,.54,8)
            for z in (.61,1.53,2.22):
                plate('steel',s*1.33,-3.752,z,.29,.15,.118,.008)
            for i in range(4):
                plate(m,s*(.42+.35*i),-3.68,.54,.088,.084,1.8)
            plate('ivory',1.6*s,-3.74,2.26,.21,.08,.105)
        tube('black',(-.25,-3.88,1.28),(.25,-3.88,1.28),.062,seg=10)
        for s in (-1,1):
            plate('iron',s*.26,-3.793,1.12,.075,.36,.29,.02)
        text('WV  %02d'%seed,0,-3.75,1.98,.275,'ivory',1.65)
    if kind=='EMPTY':
        return
    if kind=='TIMBER':
        for j in range(6):
            with at(rng.uniform(-.7,.7),0,.76+j*.36,rng.uniform(-14,14)):
                tube('cedar',(0,-3,0),(0,3,0),.28,.19,11)
                tube('board',(0,-3.02,0),(0,-3,0),.26,seg=11)
    else:
        mat={'GLASS':'jade','METAL':'zinc','PAPER':'board','PLASTIC':'ivory','RUBBLE':'chip','GREEN':'leaf'}[kind]
        blob(mat,(0,0,1.4),1.69,3.25,1.33,seed,11,6)
        with fine():
            for j in range(24):
                x,y=rng.uniform(-1.28,1.28),rng.uniform(-2.51,2.51)
                h=2.68-.28*x*x-.095*y*y
                with at(x,y,h,rng.randrange(180)):
                    if kind=='METAL':
                        tube(rng.choice(('oxidized','steel','tin')),(-.63,0,-.25),(.71,0,.27),.154,seg=9)
                    elif kind in ('PAPER','PLASTIC'):
                        plate(rng.choice((mat,mat,'fibre','ivory','lagoon')) if kind=='PLASTIC' else mat,
                              0,0,-.45,.63,.53,rng.uniform(.52,.9))
                    else:
                        blob(mat,(0,0,-.11),.39,.45,.43,seed*33+j,6,3)


def public():
    # Clear-span canopy. Deep fascia, gutter, tapered columns and triangulated rafters.
    with zone('dropoff'):
        for i in range(8):
            x=17+i*9.5
            for y in (-32,-20):
                plate('block',x,y,0,.75,.75,.94,.06,True)
                plate('pine',x,y,.9,.29,.29,5.58,0,True)
                with fine():
                    for s in (-1,1):
                        beam('pine',(x,y,4.59),(x+1.6*s,y,6.03),.17,.155,.006)
                        plate('yellow',x,y+.39*s,.62,.61,.09,.13)
            beam('pine',(x,-33.5,6.11),(x,-18.5,6.11),.25,.4,0)
        plate('roof',50.25,-26,6.29,70.2,15,.31)
        plate('pine',50.25,-33.55,5.3,70.3,.21,1.42)
        plate('citrus',50.25,-33.69,6.52,70.25,.07,.13)
        for j,(m,k) in enumerate(zip(('lagoon','orange','jade','blue','red','yellow','pine'),
                                     ('PAPER','TIMBER','GLASS','PLASTIC','METAL','RUBBLE','GREEN'))):
            x=21.75+9.5*j
            with at(x,-25):
                skip(m,k,j+1)
            plate(m,x,-33.7,5.35,9.42,.081,1.075)
            text('%02d   %s'%(j+1,k),x,-33.77,5.9,.56,width=8.35)
            plate('lamp',x,-30,6.16,3.64,.33,.13)
            if j%2==0:
                # Downlights outside the fascia throw light on the bay markings.
                plate('iron',x,-34,5.35,2.4,.74,.12,.021)
                plate('lamp',x,-34.11,5.28,2.18,.43,.075)
                LIGHT((x,-34.16,5.07))
            with fine():
                for s in (-1,1):
                    decal('ivory',x+s*3.75,-37,.11,11)
                    bollard(x+s*2.35,-29.6)
                decal('yellow',x,-33.5,6.31,.2)
                for i in range(18):
                    plate('zinc',x-4.5+.52*i,-26,6.59,.05,14.98,.056)
        records.append('shelter 15 18.5 85 33.5 6.61')
    with zone('bunkers'):
        # Bulk tips face north across the loading yard.
        for j in range(5):
            plate('block',-89+11*j,-64,0,.49,18,3.86,.044,True)
        plate('block',-67,-73,0,44.5,.51,3.86,.04,True)
        for j,m in enumerate(('chip','topsoil','leaf','waste')):
            x=-83.5+11*j
            heap(x,-64,4.8,7.91,4.38,m,14+j,16)
            BOX((x-4.21,-71,0),(x+4.21,-58.1,3.81))
            with fine():
                for i in range(26):
                    blob(m,(x+rng.uniform(-4,4),rng.uniform(-58,-54.1),.065),.22,.25,.19,i,6,3)


def bale(x,y,z,seed):
    # Compacted fibre, uneven torn edges and three binding wires.
    with at(x,y,z,seed%7-3):
        plate('board',0,0,.035,2.4,1.63,1.27,.13)
        with fine():
            for i in range(10):
                plate(('fibre','board','cedar','board')[i%4],rng.uniform(-.13,.13),-.81,.09+.116*i,
                      rng.uniform(1.7,2.4),rng.uniform(.035,.107),rng.uniform(.05,.112))
            for x0 in (-.77,0,.77):
                plate('iron',x0,0,1.3,.037,1.69,.023)
                for s in (-1,1):
                    plate('iron',x0,s*.86,.062,.037,.04,1.25)


def hall():
    # Open sorting shed, three north-light roof monitors, signed intake bays.
    with zone('mill'):
        plate('block',-58,17.4,0,52.4,.56,4.27,.03,True)
        plate('pine',-58,17.36,4.26,52.3,.43,7.88,0,True)
        for x in (-84,-32):
            plate('block',x,-2,0,.54,39,3.54,.035,True)
            plate('pine',x,-2,3.53,.39,39,8.56,0,True)
            with fine():
                for j in range(58):
                    plate('jade',x,-21+j*.66,3.55,.53,.076,8.48)
        for i in range(5):
            x=-84+13*i
            for y in (-21,-8,5,17):
                plate('iron',x,y,0,.36,.41,12.41,0,True)
                with fine():
                    for dx in (-.21,.21):
                        plate('zinc',x+dx,y,0,.075,.59,12.14)
                    plate('yellow',x,y,0,.61,.67,1.51,.045)
                    plate('black',x,y,1.12,.62,.68,.19)
            for j in range(3):
                y=-21.5+13*j
                beam('zinc',(x,y,11.56),(x,y+13,11.56),.18,.18,0)
                with fine():
                    for k in range(8):
                        t=y+13*k/8
                        beam('zinc',(x,t,11.56 if k%2==0 else 12.22+3*k/8),
                             (x,t+13/8,12.22+3*(k+1)/8 if k%2==0 else 11.56),.105,.105,0)
            for j in range(3):
                y=-21.5+13*j
                if i in (0,4):
                    tri2('pine',(x,y,12),(x,y+13,12),(x,y+13,15.46))
        for j in range(3):
            y=-21.5+13*j
            # Sloping standing-seam roof, sawtooth glazing, ridge flashing.
            beam('roof',(-58,y-.52,12.1),(-58,y+13.25,15.36),54.7,.32,0)
            plate('glass',-58,y+12.9,12.05,52,.16,3.31)
            plate('tin',-58,y+13,15.28,54.89,.5,.28)
            for i in range(21):
                plate('iron',-84+2.6*i,y+12.9,12.05,.113,.4,3.3)
            with fine():
                for i in range(82):
                    x=-84.8+.66*i
                    beam('tin',(x,y-.4,12.28),(x,y+13.18,15.52),.044,.064,0)
                for i in range(4):
                    x=-77.5+13*i
                    plate('lamp',x,y+5,10.02,4.3,.48,.12)
                    for dx in (-1.9,1.9):
                        post('iron',x+dx,y+5,3.39,.026,10.12,6)
            if j<2:
                for x in (-68,-44):
                    LIGHT((x,y+5,9.7))
        records.append('shelter -84 -17 -32 21.5 12.3')
        plate('pine',-58,-21.38,7.33,52.35,.49,4.96,0,True)
        plate('citrus',-58,-21.71,7.38,52.6,.25,.29)
        plate('tin',-58,-21.68,12.08,53,1.47,.31)
        text('MATERIALS   RECOVERY',-58,-21.75,10.06,1.69,width=39)
        recycle(-80,-21.76,9.87,1.86)
        for i,s in enumerate(('FIBRE','GLASS','SORT','DISPATCH')):
            x=-77.5+13*i
            plate('roof',x,-21.03,6.42,12.67,.24,1.31)
            text('%02d   /   %s'%(i+1,s),x,-21.24,6.96,.5,'ivory',8)
            with fine():
                for sign in (-1,1):
                    bollard(x+sign*5.56,-22.18)
                    decal('yellow',x+sign*5.44,-17,.105,18)
                for k in range(5):
                    plate('zinc',x,-21.18,6.42+.053*k,12.34,.04,.021)
        for j in range(3):
            for i in range(4):
                for k in range(3-(i+j)%2):
                    bale(-79.85+i*2.7,-8+j*2,k*1.31,i+7*j+3*k)
        BOX((-81.2,-8.92,0),(-70.48,-3.11,3.89))
        for i in range(4):
            for k in range(2):
                bale(-68+2.7*i,11,k*1.31,i*2+k)
        BOX((-69.3,10,0),(-58.6,12,2.61))
        for x in (-64,-50):
            with at(x,-6):
                skip('orange' if x==-64 else 'jade','GLASS' if x==-64 else 'EMPTY',13+int(x)%5)
        for x in (-74,-53):
            plate('pine',x,-22.7,0,1.88,.55,2.3,.025,True)
            with fine():
                plate('zinc',x,-23,1.12,1.69,.16,.99)
                for j in range(4):
                    tube(('stop','go','yellow','black')[j],(x-.56+j*.38,-23.08,1.46),(x-.56+j*.38,-23.18,1.46),.065,seg=10)
        # Covered gas extraction and air-treatment equipment along the end wall.
        for i in range(3):
            x,y=-89,-12+10*i
            lathe('tin',(x,y,0),[(.8,1.6),(2.32,3.8),(2.32,12.5),(1.24,13.55),(.39,13.79)],24)
            BOX((x-2.25,y-2.25,0),(x+2.25,y+2.25,13.6))
            for dx in (-1.4,1.4):
                for dy in (-1.4,1.4):
                    post('iron',x+dx,y+dy,4.22,.13)
            for z in (4,8.33,12.36):
                post('zinc',x,y,.17,2.37,z,24)
            tube('steel',(x,y,12.13),(-82,y,12.13),.44,seg=16)
            with fine():
                for dx in (-.34,.34):
                    post('yellow',x+dx,y-2.47,12.7,.049)
                for k in range(36):
                    tube('steel',(x-.34,y-2.47,.25+k*.345),(x+.34,y-2.47,.25+k*.345),.032,seg=7)


def heap(x,y,w,d,h,material,seed,steps=34,land=False):
    # A deformed superellipse. Sample the actual triangles for debris so it
    # follows every cut on the working face. Retained sides are fenced off.
    rand = random.Random(seed)
    q = .57 if land else .77
    def shape(t):
        return math.copysign(abs(t)**q,t)
    pairs = [(1,-.027),(.92,.17),(.84,.38),(.73,.41),(.64,.62),(.56,.78),
             (.49,.805),(.43,.92),(.29,.98),(.13,1)] if land else [(1,0),(.86,.29),(.55,.65),(.32,.89),(.12,1)]
    rings=[]
    for j,(r,a) in enumerate(pairs):
        ring=[]
        for i in range(steps):
            t=TAU*i/steps
            k=r*(1+.029*cos(4*t+seed)+.021*sin(9*t+j*.22)+rand.uniform(-.027,.027))
            dx,dy=w*k*shape(cos(t)),d*k*shape(sin(t))
            n=noise.noise((dx*.23,dy*.23,seed*.2))
            z=h*(a+(.04*n if j else 0))
            ring.append(Vector((x+dx,y+dy,z)))
        rings.append(ring)
    for j in range(len(rings)):
        for i in range(steps):
            i1=(i+1)%steps
            a,b=rings[j][i],rings[j][i1]
            if j+1==len(rings):
                tri(material,a,b,(x,y,h))
                continue
            c,f=rings[j+1][i1],rings[j+1][i]
            face_mat=material
            if land and material=='waste':
                # Soil covers the compacted lifts. Keep different materials
                # in strata instead of changing the texture at every facet.
                face_mat='topsoil' if j in (2,5) else 'waste'
            elif land and j<7:
                face_mat='topsoil' if j in (0,3,6) else 'cap'
            quad(face_mat,a,b,c,f)
            if land and material=='waste':
                # Reject tiny triangles near the corners. The large faces
                # receive denser, irregular bands of compacted scrap.
                for v0,v1 in ((b,c),(c,f)):
                    e1,e2=v0-a,v1-a
                    normal=e1.cross(e2)
                    area=normal.length*.5
                    if area<.01:
                        continue
                    normal.normalize()
                    u=e1.normalized()
                    v=normal.cross(u)
                    density=.25 if j in (2,5) else rand.uniform(.51,1.52)
                    count=area*density
                    for k in range(int(count*3.1+rand.random())):
                        q1,q2=rand.random(),rand.random()
                        if q1+q2>1:
                            q1,q2=1-q1,1-q2
                        p=a+q1*e1+q2*e2
                        if rand.random()<.196:
                            with fine():
                                refuse(p,rand)
                            continue
                        # Canted splinters and flattened packaging follow
                        # the steep faces. Retain some in the middle LOD.
                        angle=rand.random()*TAU
                        dx=(cos(angle)*u+sin(angle)*v)*rand.uniform(.11,.47)
                        dy=normal.cross(dx)*rand.uniform(.23,.94)
                        col=rand.choice(('film','scrap','tarp','board','soot','oxide','rag','soot','scrap','film','chip'))
                        with fine(k%4!=0):
                            l=p+normal*.037
                            tri(col,l-dx,l-dy,l+dx+normal*.048)
                            tri(col,l-dx,l+dx+normal*.048,l+dy)


def refuse(p,r):
    # Battered domestic waste and soft sacks. Mostly muted, with a few bright fragments.
    x,y,z=p
    n=r.randrange(100)
    size=r.uniform(.16,.54)
    col=r.choice(('soot','tarp','black','film','rag','board','scrap','oxide','soot','tin','zinc','scrap','rubber','blue','red'))
    with at(x,y,z,r.uniform(-180,180)):
        if n<9:
            blob(col,(0,0,.071),size,size*.85,size*1.17,r.randrange(999999),7,4,.26,-.95)
            tube(col,(0,0,.88*size),(0,0,1.43*size),.061,.12,6)
        elif n<15:
            # Rim and empty core of a discarded tyre.
            tire(0,0,.05,.41,.25,10)
        elif n<27:
            tube(col,(-.34,0,-.08),(.44,0,.24),.232,seg=7)
        elif n<36:
            beam(r.choice(('cedar','oxidized','zinc')),(-.81,0,-.15),(.8,0,.25),.15,.095,0)
        elif n<48:
            plate(col,0,0,-.14,size*1.83,size*1.41,size*1.21)
        else:
            # Folded sheets and torn cardboard intersect the compacted strata.
            a=(-size,0,-.15)
            b=(size*.11,-.81*size,.046)
            c=(size,.21*size,.25)
            f=(size*.14,size,.008)
            tri2(col,a,b,c)
            tri2(col,a,c,f)


def tire(x,y,z,r,w,n):
    # Axle along X, with a real hollow core and rounded shoulders.
    profile=[(-.5,.57),(-.49,.86),(-.37,.99),(.36,.99),(.5,.86),(.5,.57)]
    def p(i,k):
        a,b=profile[k]
        return (x+w*a,y+r*b*cos(i*TAU/n),z+r*b*sin(i*TAU/n))
    for k in range(len(profile)):
        t=(k+1)%len(profile)
        for i in range(n):
            quad('rubber',p(i,k),p(i+1,k),p(i+1,t),p(i,t))


def landfill():
    with zone('cells'):
        heap(-48,59,42,16,10.6,'leaf',81,54,True)
        heap(53,57,38,15.7,12.9,'waste',12,58,True)
        heap(51,14,37,12.9,8.35,'waste',73,54,True)
        # Separate the working faces from the public yard. Low retaining toes
        # and a fence around the covered cell, with a maintenance lane behind.
        fence(-94,40,90,0)
        fence(-94,40,36,90)
        fence(-4,40,36,90)
        fence(-94,76,90,0)
        for x,y,w,d,h in [(-48,59,74,25,8),(53,57,68,25,10.6),(51,14,68,20,7.3)]:
            BOX((x-w/2,y-d/2,-.2),(x+w/2,y+d/2,h))
        for x,y,w in [(11,-.5,81),(10,28,83),(14,41,79),(11,75.2,82)]:
            barriers(x,y,w)
        for x,y,d in ((11,0,28),(92,0,28),(12,41,34),(92,41,34)):
            barriers(x,y,d,90)
        for x in (-75,-62,-48,-36,-23):
            h=10.6 if -65<x<-33 else 8.7
            post('iron',x,59,h+1.6,.24)
            post('steel',x,59,.27,.39,h+1.6)
            post('yellow',x,59,.28,.26,h+1.18)
            tube('zinc',(x,59,h+1.94),(x,59,h+2.18),.55,.18,12)
        # Lined drainage channel, gas collection main, inspection chambers.
        tube('black',(-88,38.5,.51),(-34,38.5,.51),.27,seg=16)
        for i in range(13):
            x=-86+i*4.23
            plate('block',x,38.5,0,.41,1.21,.38,.04)
            tube('zinc',(x-.08,38.5,.51),(x+.08,38.5,.51),.32,seg=12)
        BOX((-88,38,0),(-34,39,.79))
        for i in range(3):
            post('stained',-80+i*9,34,.21,1.3,0,20)
            post('iron',-80+i*9,34,.12,.87,.21,20)
    with zone('ramp'):
        # The drive surface and the game's pads share the same two grades.
        for a,b,la,lb in [(-32,14,.022,5.5),(14,79,5.5,5.5),(79,94,5.5,5.5)]:
            records.append('pad %g -40 %g -29 %g %g'%(a,b,la,lb))
            quad('haul',(a,29,la),(b,29,lb),(b,40,lb),(a,40,la))
            for y in (29,40):
                quad2('stained',(a,y,0),(b,y,0),(b,y,lb),(a,y,la))
                beam('block',(a,y,la+.2),(b,y,lb+.2),.36,.41,0)
                for i in range(math.ceil((b-a)/4)):
                    x=a+4*i
                    h=la+(lb-la)*(x-a)/(b-a)
                    post('orange',x,y,1,.087,h,8)
                    post('ivory',x,y,.18,.091,h+.75,8)
                    BOX((x,y-.14,0),(min(b,x+4),y+.14,h+.68))
            with fine():
                for y in (31.7,32.33,36.73,37.36):
                    beam('topsoil',(a,y,la+.012),(b,y,lb+.012),.21,.012,0)
        plate('stained',94,34.5,0,.35,11,6.35,0,True)
        plate('pine',-31,28.25,.04,4.45,.24,2.13,.028,True)
        text('ACTIVE CELL',-31,28.09,1.55,.41,width=4.2)
        text('STAFF ONLY',-31,28.09,.79,.33,'limeletters')


def sorter():
    # Hopper feeds a belt and the rotary screen. Operator platform runs alongside.
    with zone('screen'), at(-19,-8):
        for s in (-1,1):
            beam('orange',(s*1.52,-9,1.3),(s*1.52,10,7.77),.28,.6,0)
            for i in range(5):
                post('iron',1.52*s,-8+i*4.4,1.65+i*1.5,.15)
                beam('zinc',(s*1.52,-8+i*4.4,.15),(s*1.52,-4+i*4.4,2.88+i*1.5),.092,.108,0)
            plate('iron',s*1.76,16,0,.32,13.88,6.99,0,True)
            plate('orange',s*1.76,16,6.96,.5,14.4,.46)
        beam('rubber',(0,-9,1.29),(0,10,7.76),2.85,.21,0)
        BOX((-1.69,-9,0),(1.69,10,5.4))
        for i in range(4):
            with at(0,-8,0,90*i):
                quad2('orange',(-1.75,-1.75,.9),(1.75,-1.75,.9),(3.1,-3.1,4.27),(-3.1,-3.1,4.27))
                plate('iron',0,-3.09,4.23,6.36,.18,.18)
                for x in (-1,1):
                    beam('yellow',(x,-1.83,.9),(x*1.85,-3.16,4.21),.14,.11,0)
        heap(0,-8,2.88,2.9,4.5,'waste',2,14)
        BOX((-2.64,-10.65,0),(2.64,-5.35,4.3))
        tube('iron',(0,10,8.52),(0,22,8.52),2.04,seg=32)
        for i in range(7):
            tube('yellow' if i%3==0 else 'zinc',(0,10+i*1.96,8.52),(0,10.22+i*1.96,8.52),2.16,seg=24)
        plate('orange',0,22.64,4,4.48,2.8,4.48,0,True)
        plate('iron',2.92,16,6.1,1.8,14,.21,0,True)
        with fine():
            for i in range(22):
                t=TAU*i/22
                x=2.04*sin(t)
                z=8.52+2.04*cos(t)
                tube('zinc',(x,10,z),(x,22,z),.053,seg=6)
            for i in range(26):
                y=-8.88+i*.73
                z=1.28+i*.248
                tube('zinc',(-1.66,y,z-.31),(1.66,y,z-.31),.119,seg=10)
                plate('black',0,y,z+.13,2.73,.11,.14)
                if i>5:
                    refuse((rng.uniform(-1,1),y,z+.27),rng)
            for z in (6.91,7.44):
                tube('yellow',(3.72,9,z),(3.72,23,z),.049,seg=7)
            for i in range(9):
                post('yellow',3.72,9+i*1.75,1.14,.055,6.3,7)
            for dx in (2.51,3.35):
                post('yellow',dx,8.72,7.6,.057)
            for i in range(19):
                tube('steel',(2.51,8.72,.34+i*.31),(3.35,8.72,.34+i*.31),.044,seg=7)


def loader(x,y,z,turn,compactor=False):
    # Articulated wheel loader and toothed landfill compactor. Axles are local X.
    with at(x,y,z,turn):
        BOX((-1.83,-5.6,0),(1.83,3.78,2.4))
        BOX((-1.36,-.87,2.4),(1.36,1.85,4.26))
        plate('iron',0,0,.78,2.74,7.1,1.01,.16)
        plate('yellow',0,2.51,1.59,3.12,2.76,1.42,.25)
        plate('iron',0,1.89,2.98,2.98,3.1,.19,.075)
        plate('black',0,.28,1.85,2.45,2.71,2.44,.2)
        plate('glass',0,.26,2.57,2.51,2.76,1.76,.14)
        plate('yellow',0,.26,4.31,2.83,3.18,.24,.085)
        plate('yellow',0,3.83,.98,3.45,.64,1,.17)
        post('iron',.88,2.12,1.41,.148,3.12)
        post('orange',0,.84,.21,.132,4.57)
        for s in (-1,1):
            for y0 in (-1.07,1.58):
                post('iron',s*1.2,y0,1.85,.069,2.52)
            for y0 in (-2.06,2.33):
                tire(s*1.42,y0,1.071,1.08,.86,24)
                tube('yellow',(s*.91,y0,1.071),(s*1.874,y0,1.071),.63,seg=20)
                tube('iron',(s*1.873,y0,1.071),(s*1.934,y0,1.071),.29,seg=16)
                with fine():
                    for i in range(22):
                        a=TAU*i/22
                        p=Vector((s*1.42,y0+1.069*cos(a),1.071+1.069*sin(a)))
                        v=Vector((.35,.105*sin(a),-.105*cos(a)))
                        beam('iron' if compactor else 'rubber',p-v,p+v,.169,.18 if compactor else .09,0)
                    for i in range(8):
                        a=TAU*i/8
                        dy,dz=y0+.433*cos(a),1.071+.433*sin(a)
                        tube('steel',(s*1.87,dy,dz),(s*1.94,dy,dz),.056,seg=6)
            beam('yellow',(.88*s,-1,2.59),(.88*s,-4.63,.93),.36,.48,.045)
            tube('iron',(.89*s,-1.49,1.21),(.89*s,-3.22,1.5),.19)
            tube('steel',(.89*s,-3.22,1.5),(.89*s,-4.41,1.74),.12)
            plate('lamp',1.15*s,-1.31,4.03,.39,.2,.3,.042)
            plate('red',1.33*s,4.18,1.56,.36,.076,.25)
            with fine():
                for j in range(3):
                    plate('zinc',1.54*s,.132,.52+.446*j,.63,1.11,.079)
                tube('iron',(s*1.2,-1,4.1),(s*1.83,-1,3.8),.044)
                plate('iron',s*1.8,-1,3.43,.26,.18,.55,.033)
                for i in range(9):
                    plate('black',s*1.56,2+i*.18,2.15,.067,.088,.63)
        for i in range(6):
            plate('black',0,3.92,2.21+i*.111,2.42,.12,.064)
        # Curled blade, end cheeks and replaceable teeth.
        for j in range(7):
            a,b=j*1.73/7,(j+1)*1.73/7
            beam('oxidized',(0,-5.7+1.12*sin(a),1.24-1.11*cos(a)),(0,-5.7+1.12*sin(b),1.24-1.11*cos(b)),4.27,.13,0)
        for s in (-1,1):
            plate('yellow',s*2.08,-5.19,.28,.16,1.16,1.23,.08)
        for i in range(10):
            plate('steel',-1.83+.41*i,-5.81,.062,.24,.56,.11,.028)


def distant():
    # Silhouettes for the approach from the hills. Match the roof monitors,
    # tipped cells, scale shelter and drum, leaving individual props unloaded.
    plate('apron',0,0,-1.45,196,160,1.45)
    plate('haul',0,50.9,.001,194,56.2,.018)
    plate('pine',-58,-2,0,52.4,39,12.12)
    plate('iron',-58,-21.6,0,51.25,.25,7.44)
    for i in range(3):
        y=-21.5+13*i
        beam('roof',(-58,y-.52,12.1),(-58,y+13.25,15.36),54.7,.32,0)
        plate('glass',-58,y+12.9,12.05,52,.16,3.31)
        post('tin',-89,-12+10*i,12.9,2.32,0,10)
    plate('pine',50.25,-26,5.4,70.3,15,.93)
    for i in range(8):
        plate('pine',17+i*9.5,-26,0,.62,12,5.41)
    plate('pine',-13.5,-54,0,7.4,11,4.04)
    plate('pine',-22,-77,0,17,.75,4.4)
    plate('orange',-19,7,0,4.8,14,7.5)
    tube('iron',(-19,2,8.52),(-19,14,8.52),2.04,seg=10)
    beam('orange',(-19,-16,1.2),(-19,2,7.8),3.7,.79,0)
    for x,y,w,d,h,m in [(-48,59,42,16,10.6,'leaf'),(53,57,38,15.7,12.9,'waste'),(51,14,37,12.9,8.35,'waste')]:
        heap(x,y,w,d,h,m,42,16)
    for i in range(4):
        heap(-83.5+11*i,-64,4.8,7.91,4.38,'topsoil',i,9)
    plate('haul',54,34.5,0,80,11,5.5)
    beam('haul',(-32,34.5,-.05),(14,34.5,5.42),11,.16,0)


def save(name):
    print(name, write_mesh(str(OUT/(name+'.mesh'))), 'triangles,',len(G),'groups')


distant()
save('valley')
G.clear()
entrance()
yard()
weighbridge()
public()
hall()
sorter()
landfill()
with zone('machinery'):
    loader(-31,-38,0,-90)
    loader(61,34.5,5.5,90,True)
save('yard')
G = fine_parts
save('detail')
for x,y,z,a,b,c in BOXES:
    records.append('box %.3f %.3f %.3f %.3f %.3f %.3f'%(x,z,-b,a,c,-y))
for x,y,z,_ in LIGHTS:
    records.append('light %.3f %.3f %.3f'%(x,z,-y))
(OUT/'recycling.col').write_text('\n'.join(records)+'\n',newline='\n')
print('Westvale:',len(BOXES),'colliders,',len(LIGHTS),'lights')

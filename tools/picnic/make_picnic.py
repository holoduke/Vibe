"""Blender -b --python tools/picnic/make_picnic.py

Three interchangeable Lake Bruna picnic designs. The landing is at -Y,
the lake at +Y. Deck height is zero. Plot rotations are in place.pkg.
"""
from pathlib import Path
import sys
from math import sin, cos, pi
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/gasstation'))
import make_gasstation as g

OUT = ROOT/'levels/city/places/bruna_picnic'
box, rod, ball, hit = g.box, g.cyl, g.ball, g.collide
sides = (-1, 1)
g.STRUCT.update(('pine', 'post', 'cedar', 'honey', 'plank', 'linen', 'rose', 'red'))


def beam(mat, a, b, w, h=None):
    a,b = Vector(a),Vector(b)
    d = (b-a).normalized()
    u = d.cross(Vector((0,0,1))).normalized()*(w*.5)
    v = d.cross(u).normalized()*((h or w)*.5)
    pts = [u+v,-u+v,-u-v,u-v]
    g.quad(mat, *(a+p for p in reversed(pts)))
    g.quad(mat, *(b+p for p in pts))
    for p,q in zip(pts,pts[1:]+pts[:1]):
        g.quad(mat,a+p,a+q,b+q,b+p)


def deck(style):
    hit((-3.2,-2.6,-.24),(3.2,2.6,0))
    box('post',(-3.2,-2.6,-.24),(3.2,2.6,-.066))
    for i in range(28):
        y = -2.6+i*5.2/28
        box('cedar' if i%7 in (2,5) else 'plank',(-3.2,y,-.066),(3.2,y+.18,0))
    for x in (-2.96,0,2.96):
        box('post',(x-.105,-2.6,-.38),(x+.105,2.6,-.23))
        for y in (-2.34,0,2.34):
            rod('post',(x,y,-2.15),(x,y,-.33),.17,10)
    for i in range(1,6):
        y,z = -2.6-.33*i,-.165*i
        if style=='open' and i>=3:
            # Broad split stone footings settle into the cross-slope.
            split = .28*(-1)**i
            box('stone',(-1.1,y-.014,z-.31),(split,y+.33,z))
            box('stone',(split+.005,y-.025,z-.31),(1.1,y+.33,z))
            hit((-1.1,y-.02,z-.31),(1.1,y+.33,z))
        else:
            box('cedar',(-1,y,z-.168),(1,y+.327,z),True)
            box('honey',(-1,y-.018,z-.045),(1,y+.04,z+.003))
    for s in sides:
        x = s*3.06
        for y in (-2.4,0,2.4):
            box('post',(x-.07,y-.07,0),(x+.07,y+.07,.99))
            box('honey',(x-.095,y-.095,.99),(x+.095,y+.095,1.04))
        box('cedar',(x-.065,-2.53,.81),(x+.065,2.53,.91))
        hit((x-.08,-2.5,0),(x+.08,2.5,.98))
        for k in sides:
            for i in range(8):
                def knot(t):
                    return (x,2.4*k*t,.61-.58*t*(1-t))
                rod('rope',knot(i/8),knot((i+1)/8),.025,6,False)
        # A half-log bench on the water's edge.
        rod('post',(s*.83,2.02,0),(s*.83,2.02,.35),.17,10)
    box('cedar',(-1.28,1.81,.33),(1.28,2.23,.45))
    hit((-1.28,1.81,0),(1.28,2.23,.45))
    for x in (-1.71,1.71):
        box('post',(x-.085,-2.49,0),(x+.085,-2.32,1.43),True)
    box('cedar',(-2.43,-2.56,.94),(-.99,-2.48,1.35))
    box('pine',(-2.385,-2.575,.981),(-1.035,-2.559,1.309))
    rod('iron',(1.71,-2.405,1.43),(1.71,-2.405,1.5),.135)
    rod('lamp',(1.71,-2.405,1.5),(1.71,-2.405,1.72),.102)
    rod('iron',(1.71,-2.405,1.72),(1.71,-2.405,1.85),.16,8,r1=.023)


def table(x):
    for i in range(5):
        y = -.45+.18*i
        box('honey' if i%2 else 'cedar',(x-1.17,y,.728),(x+1.17,y+.175,.79))
    hit((x-1.17,-.45,0),(x+1.17,.45,.79))
    for s in sides:
        y = .765*s
        for k in sides:
            box('honey',(x-1.17,y+k*.09-.087,.402),(x+1.17,y+k*.09+.087,.457))
        hit((x-1.17,y-.18,0),(x+1.17,y+.18,.457))
        a = x+s*.83
        box('post',(a-.052,-.92,.293),(a+.052,.92,.402))
        box('post',(a-.065,-.44,.63),(a+.065,.44,.73))
        for k in sides:
            beam('cedar',(a,.77*k,.035),(a,.24*k,.69),.096,.126)
            for u,v in ((.53,.35),(.295,.67)):
                rod('steel',(a,u*k,v),(a+s*.072,u*k,v),.025,8)
        beam('post',(a,0,.37),(x+s*.21,0,.72),.081)


def shelter(style, simple=False):
    if style == 'open':
        return
    for s in sides:
        x = 2.27*s
        for k in sides:
            y = 1.53*k
            box('post',(x-.108,y-.108,0),(x+.108,y+.108,2.56),not simple)
            if not simple:
                box('iron',(x-.116,y-.116,.01),(x+.116,y+.116,.23))
                beam('honey',(x,y,1.78),(x-s*.68,y,2.41),.125)
                beam('cedar',(x,y,1.78),(x,y-k*.68,2.41),.125)
        box('post',(x-.11,-2.04,2.34),(x+.11,2.04,2.55))
        box('cedar',(-2.71,1.53*s-.102,2.34),(2.71,1.53*s+.102,2.54))
    if style == 'arbor':
        for i in range(0,15,2 if simple else 1):
            x = -2.52+.36*i
            box('cedar' if i%2 else 'honey',(x-.085,-2.06,2.55),(x+.085,2.06,2.72))
    else:
        for s in sides:
            # Ridge along the shore, with raised seams and exposed verge boards.
            beam('pine',(0,0,3.38),(0,2.12*s,2.59),5.54,.12)
            if not simple:
                for i in range(-9,10):
                    x = .291*i
                    beam('pine',(x,0,3.45),(x,2.12*s,2.66),.038,.052)
                for k in sides:
                    beam('honey',(k*2.775,0,3.36),(k*2.775,2.16*s,2.56),.078,.197)
                box('cedar',(-2.8,2.1*s-.05,2.437),(2.8,2.1*s+.05,2.665))
        box('post',(-2.81,-.082,3.384),(2.81,.082,3.487))
        if not simple:
            hit((-2.77,-2.11,2.54),(2.77,2.11,2.67))


def lunch(style, x):
    # Gingham strip, with a folded edge hanging over both sides of the table.
    for i in range(8):
        for j in range(12):
            m = ('linen','rose','red')[i%2+j%2]
            a,b = x-.3+i*.075,-.45+j*.075
            g.quad(m,(a,b,.795),(a+.075,b,.795),(a+.075,b+.075,.795),(a,b+.075,.795))
        for s in sides:
            box('red' if i%2 else 'linen',(a,s*.454,.565),(a+.075,s*.45,.796))
    # Willow hamper with a bent handle, bound rims and fruit.
    for i in range(9):
        z = .79+.026*i
        r = .157+.006*i
        rod('rope' if i%2 else 'honey',(x-.73,0,z),(x-.73,0,z+.026),r,16,False,r+.005)
    for i in range(16):
        t = i*pi/8
        rod('post',(x-.73+.157*cos(t),.157*sin(t),.79),
            (x-.73+.21*cos(t),.21*sin(t),1.025),.006,5)
    def handle(t):
        return (x-.73+.207*cos(t),0,1.01+.28*sin(t))
    for i in range(12):
        rod('rope',handle(i*pi/12),handle((i+1)*pi/12),.016,6)
    rod('post',(x-.73,0,.98),(x-.73,0,.99),.2,16)
    for i in range(7):
        a,b = x-.73+.13*cos(i*pi/3),.13*sin(i*pi/3)
        if i==6:
            a,b = x-.73,0
        ball('red' if i%3 else 'ocher',(a,b,1.028),.064,seg=8,rings=5)
        rod('post',(a,b,1.08),(a+.006,b,1.113),.005,5)
    for s in sides:
        y = .245*s
        rod('linen',(x,y,.795),(x,y,.818),.102,18,r1=.137)
        rod('teal',(x+.357,y,.79),(x+.357,y,.91),.046)
        rod('iron',(x+.357,y,.91),(x+.357,y,.912),.04)
        for k in sides:
            rod('teal',(x+.39,y,.85+.043*k),(x+.447,y,.85+.043*k),.008,6)
        rod('teal',(x+.447,y,.807),(x+.447,y,.893),.008,6)
    rod('red' if style!='arbor' else 'teal',(x+.72,0,.79),(x+.72,0,1.083),.068)
    rod('steel',(x+.72,0,1.083),(x+.72,0,1.16),.057)
    label = {'open':'BIRCH','cabin':'PINE','arbor':'OAK'}[style]
    g.text('letter',label+'  /  BRUNA',.157 if style=='open' else .178,(-1.71,-2.58,1.083),'S',.004)


def model(style):
    groups = {}
    def collect(level):
        for material, verts in g.G.items():
            groups[level+'.'+material] = verts
        g.G.clear()

    centres = (-1.43,1.43) if style=='open' else (0,)
    deck(style)
    shelter(style)
    for x in centres:
        table(x)
    collect('s')
    lunch(style,centres[0])
    collect('p')
    for level in ('l1','l2'):
        box('plank',(-3.2,-2.6,-.33),(3.2,2.6,0))
        for s in sides:
            box('post',(s*2.9-.11,-2.4,-1.7),(s*2.9+.11,2.4,-.33))
            if level=='l1':
                box('cedar',(s*3-.07,-2.43,.79),(s*3+.07,2.43,.93))
        for x in centres:
            box('cedar',(x-1.17,-.45,.64),(x+1.17,.45,.79))
            for s in sides:
                box('post',(x+s*.82-.06,-.74,0),(x+s*.82+.06,.74,.64))
                box('honey',(x-1.17,s*.76-.18,.35),(x+1.17,s*.76+.18,.455))
        shelter(style,True)
        collect(level)
    g.G.update(groups)
    g.write_mesh(OUT/(style+'.mesh'))
    print(style, sum(len(v)//3 for v in groups.values()), 'triangles')
    lines = ['box %.4f %.4f %.4f %.4f %.4f %.4f' % (a[0],a[2],-b[1],b[0],b[2],-a[1])
             for a,b in g.COL]
    lines += ['nograss -3.46 -2.85 3.46 2.85', 'nograss -1 2.6 1 4.25']
    if style=='cabin':
        lines.append('shelter -2.75 -2.1 2.75 2.1 2.59 1')
    with (OUT/(style+'.col')).open('w',encoding='ascii',newline='\n') as f:
        f.write('\n'.join(lines)+'\n')
    g.G.clear()
    g.COL.clear()


for style in ('open','cabin','arbor'):
    model(style)

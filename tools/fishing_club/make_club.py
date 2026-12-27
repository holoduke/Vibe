"""Run from the root with blender -b --python tools/fishing_club/make_club.py.
Z is up, the pier points north (+Y). One metre per unit, at deck height.
The editable scene goes into build/trshot, the three streams into the package.
"""
from pathlib import Path
import sys
from math import sin, cos, pi
import bpy
import bmesh
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/gasstation'))
import make_gasstation as g

OUT = ROOT/'levels/city/places/bruna_anglers'
OUT.mkdir(exist_ok=True, parents=True)
box, rod, ball, hit = g.box, g.cyl, g.ball, g.collide
sides = (-1, 1)
materials = {
    'cedar': '26 .95 .62 .34 tile 1.65',
    'honey': '26 1.14 .84 .51 tile 2.45',
    'post': '26 .49 .31 .19 tile 1.67',
    'plank': '26 .80 .65 .48 tile 1.83',
    'pine': '26 .075 .38 .335 tile 1.5',
    'batten': '-1 .028 .205 .164',
    'enamel': '-1 .012 .028 .042 nolod',
    'copper': '-1 .95 .245 .052 nolod own .19 .032 .012',
    'ink': '-1 .012 .045 .055',
    'trim': '-1 1 .86 .59',
    'letter': '-1 1 .9 .66 nolod own .48 .37 .21',
    'ocher': '-1 .99 .54 .079 nolod',
    'roof': '-1 .49 .068 .037',
    'seam': '-2 .29 .035 .012',
    'iron': '-2 .056 .069 .075',
    'bronze': '-2 .9 .48 .14',
    'steel': '-22 .69 .74 .76',
    'rope': '-1 .65 .46 .25',
    'red': '-1 1 .092 .029',
    'lime': '-1 .61 .82 .135',
    'porcelain': '-1 .89 .92 .81',
    'stone': '37 .58 .47 .42 tile 1.34',
    'amber': '-1 1 .79 .38 glow 3 1.75 .56 night lamp .35 2',
    'sage': '-1 .26 .51 .41',
    'blue': '-1 .04 .22 .35',
}
g.STRUCT.update(('pine','post','cedar','honey','plank','batten','stone','roof','seam','trim'))
used = set()


def save(file, content):
    with (OUT/file).open('w', encoding='ascii', newline='\n') as f:
        f.write(content.rstrip()+'\n')


def export(name):
    used.update(g.G)
    g.write_mesh(OUT/(name+'.mesh'))
    print(name, sum(len(v)//3 for v in g.G.values()), 'triangles')
    if name != 'far':
        # Keep the actual game geometry and UVs for editing in Blender.
        group = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(group)
        for key, verts in g.G.items():
            me = bpy.data.meshes.new(key)
            me.from_pydata([p for p, _, _ in verts], [], [(i,i+1,i+2) for i in range(0,len(verts),3)])
            uv = me.uv_layers.new()
            for loop, (_, _, coord) in zip(uv.data, verts):
                loop.uv = coord
            bm = bmesh.new()
            bm.from_mesh(me)
            bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=.00005)
            bm.to_mesh(me)
            bm.free()
            mat = bpy.data.materials.get(key) or bpy.data.materials.new(key)
            mat.diffuse_color = [min(1.,float(v)) for v in materials[key].split()[1:4]]+[1.]
            me.materials.append(mat)
            group.objects.link(bpy.data.objects.new(key,me))
    g.G.clear()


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


def deck(x,y0,y1,n):
    box('post',(-x,y0,-.23),(x,y1,-.068))
    hit((-x,y0,-.23),(x,y1,0))
    step = (y1-y0)/n
    for i in range(n):
        y = y0+i*step
        box('plank' if i%7 not in (2,3) else 'cedar',(-x,y,-.069),(x,y+step-.006,0))
    for s in sides:
        box('cedar',(s*(x-.13),y0,-.32),(s*(x+.02),y1,-.035))


def support(x,y,bottom,top):
    rod('post',(x,y,bottom),(x,y,top),.155,12)
    hit((x-.14,y-.14,bottom),(x+.14,y+.14,top))
    if top>0:
        rod('iron',(x,y,top-.09),(x,y,top+.018),.169,12)
        for i in range(4):
            h = top-.32+i*.042
            rod('rope',(x,y,h),(x,y,h+.038),.174,12)


def foundations():
    deck(6.5,-5.5,5.5,52)
    deck(1.34,5.5,17,54)
    deck(4.3,17,20,14)
    for i in range(5):
        edge = -5.5-i*.4
        box('cedar',(-1.85,edge-.4,-1.2),(1.85,edge,-.16*(i+1)),True)
        box('honey',(-1.88,edge-.42,-.16*(i+1)-.055),(1.88,edge-.31,-.16*(i+1)))
    for y in (-5.1,-2,2,5.1):
        for x in (-6.14,-3,0,3,6.14):
            support(x,y,-4,-.23)
    for y in (6,9.5,13,16.7,19.65):
        for s in sides:
            support(s*1.14,y,-7,.69 if y<19 else -.2)
    for s in sides:
        for y in (17.32,19.64):
            support(s*4,y,-7,.69)
        for i in range(3):
            y = 6+i*3.5
            for j in range(6):
                a,b = j/6,(j+1)/6
                def point(t):
                    return (s*1.14,y+3.5*t,.52-.24*sin(t*pi))
                rod('rope',point(a),point(b),.028,8)
        hit((s*1.1,6,0),(s*1.18,16.6,.51))
        for y in (-5.26,5.26):
            for x in (2.1,4.2,6.22):
                box('post',(s*x-.09,y-.09,0),(s*x+.09,y+.09,1))
            for z in (.22,.61,.97):
                box('honey',(2.1*s,y-.075,z),(6.22*s,y+.075,z+.082))
            hit((2.02*s,y-.09,0),(6.31*s,y+.09,1.05))
        for y in (-2.65,0,2.65):
            box('post',(s*6.22-.09,y-.09,0),(s*6.22+.09,y+.09,1))
        for z in (.22,.61,.97):
            box('honey',(6.15*s,-5.28,z),(6.29*s,5.28,z+.08))
        hit((6.14*s,-5.28,0),(6.31*s,5.28,1.05))

def wall(s,side):
    # Local U is the along-wall distance. Cut out real window openings.
    end = 3 if side else 4.5
    def board(m,a,b,lo,hi,d=-.09,e=.09,col=False):
        def p(u,v,z):
            offset = s*((4.5 if side else 3)+v)
            return (offset,u,z) if side else (u,offset,z)
        box(m,p(a,d,lo),p(b,e,hi),col)
    for k in sides:
        a,b = (.93,3.8) if not side else (0,2.1)
        w = 1.52 if not side else .88
        board('pine',k*a,k*end,0,.98,col=True)
        board('pine',k*b,k*end,.96,2.58,col=True)
        if not side:
            board('pine',k*a,k*w,.96,2.58,col=True)
        board('honey',k*a,k*end,.01,.95,-.118,-.09)
        board('trim',k*w,k*b,.92,1.05,-.16,.19)
        for u in (w,(w+b)/2,b):
            board('trim',k*u-.043,k*u+.043,1,2.56,-.11,.14)
            board('post',k*u-.038,k*u+.038,1,2.53,-.115,.08,True)
        if side:
            board('pine',0,k*w,.98,2.54,col=True)
        else:
            board('honey',k*.91,k*1.07,0,2.59,-.14,.16)
        for i in range(1,round(end/.225)):
            u = i*.225
            if u<a: continue
            board('batten',k*(u-.025),k*(u+.025),.02,.92 if w<u<b else 2.56,.09,.13)
    board('pine',-end,end,2.51,3.36,col=True)
    board('trim',-end,end,2.45,2.59,-.145,.16)
    board('post',-end,end,3.18,3.39,-.15,.18)
    board('honey',-end,end,2.6,3.17,-.115,-.09)


def roof(far=False):
    for s in sides:
        # Box-section folded eaves and raised standing seams.
        a,b = (0,-5,5.92),(s*5.5,-5,3.17)
        c,d = (s*5.5,5,3.17),(0,5,5.92)
        g.quad('roof',*([a,b,c,d] if s==1 else [d,c,b,a]))
        box('post',(s*5.37,-5,2.98),(s*5.53,5,3.18))
        g.tri('pine',(-4.7*s,s*3,3.30),(0,s*3,5.86),(4.7*s,s*3,3.30))
        if far: continue
        g.quad('honey',*[(x,y,z-.12) for x,y,z in ([a,b,c,d] if s==-1 else [d,c,b,a])])
        for i in range(21):
            y = -4.96+.496*i
            beam('seam',(0,y,5.93),(s*5.5,y,3.18),.043,.065)
        for y in (-4.94,-4.55,-3,-1.5,0,1.5,3,4.55,4.94):
            beam('trim' if abs(y)>4.8 else 'post',(0,y,5.80),(s*5.55,y,3.025),.16,.26)
        y = 4.55*s
        box('post',(-4.83,y-.13,3.14),(4.83,y+.13,3.40))
        box('cedar',(-.10,y-.10,3.4),(.10,y+.1,5.72))
        for k in sides:
            x = k*4.44
            box('post',(x-.15,y-.15,0),(x+.15,y+.15,3.48),True)
            box('cedar',(x-.13,3*s-.13,0),(x+.13,3*s+.13,3.49))
            for z in (.14,2.54,3.02):
                box('iron',(x-.165,y-.165,z),(x+.165,y+.165,z+.11))
            beam('cedar',(x,y,2.43),(k*3.56,y,3.24),.135)
            beam('honey',(k*.81,y,3.34),(k*2.39,y,4.52),.14)
            box('post',(x-.14,-4.87,3.29),(x+.14,4.87,3.49))
        # Boards on the enclosed gable behind the porch truss.
        g.tri('cedar',(4.5*s,s*2.97,3.3),(0,s*2.97,5.86),(-4.5*s,s*2.97,3.3))
        for i in range(-18,19):
            x = i*.23
            box('batten',(x-.02,s*3,3.36),(x+.02,s*3.05,5.73-.50*abs(x)))
    rod('seam',(0,-5.06,5.9),(0,5.06,5.9),.113)
    if far: return
    for i in range(11):
        x = i-5
        h = 5.84-.5*abs(x)
        hit((x-.5,-5,h-.22),(x+.5,5,h+.16))
    for y in (-2.96,0,2.96):
        box('post',(-4.5,y-.1,3.06),(4.5,y+.1,3.29))
    for s in sides:
        for i in range(2):
            h = 3.32+i*.62
            hit((-4.44+1.25*i,s*3-.07,h),(4.44-1.25*i,s*3+.07,h+.62))
    # Stone chimney with corbelled cap, and black enamel heater indoors.
    box('stone',(-4.39,.96,0),(-3.77,1.96,5.40),True)
    box('post',(-4.5,.87,5.29),(-3.65,2.05,5.5))
    rod('iron',(-4.07,1.46,5.5),(-4.07,1.46,5.92),.225)
    rod('iron',(-4.07,1.46,5.92),(-4.07,1.46,6.05),.34,r1=.085)
    box('iron',(-3.92,1.03,.12),(-3.19,1.88,.97),True)
    box('bronze',(-3.19,1.14,.36),(-3.14,1.77,.84))
    box('ink',(-3.14,1.18,.40),(-3.12,1.73,.80))
    for y in (1.12,1.79):
        for x in (-3.82,-3.3):
            rod('iron',(x,y,0),(x,y,.17),.053)


def lantern(x,y,h):
    rod('iron',(x,y,h+.18),(x,y,3.21),.024)
    rod('batten',(x,y,h+.11),(x,y,h+.26),.31,20,r1=.083)
    rod('amber',(x,y,h-.125),(x,y,h+.105),.115,16)
    rod('iron',(x,y,h-.16),(x,y,h-.12),.144,16)
    for i in range(4):
        a,b = x+.124*cos(i*pi/2),y+.124*sin(i*pi/2)
        rod('iron',(a,b,h-.133),(a,b,h+.112),.012,6)


def trout(s):
    # Painted carved trout above each porch. Both signs read from outside.
    y = s*4.78
    box('ink',(-2.61,y-.074,2.55),(2.61,y+.074,3.34))
    for z in (2.55,3.31):
        box('ocher',(-2.62,y-.083,z),(2.62,y+.083,z+.045))
    g.text('letter','BRUNA  FISHING  CLUB',.452,(0,y+.086*s,2.79),'N' if s>0 else 'S',.015)
    def p(x,z,offset=0):
        return (-s*x,y+s*offset,z+3.99)
    for x in (-1.24,1.24):
        rod('bronze',p(x,-.67),p(x,.15),.032)
    # Matched relief bands along the body, fins and a forked tail.
    xs = [-1.25,-1.03,-.74,-.29,.21,.65,.91,1.20,1.39]
    heights = [.097,.124,.23,.342,.398,.356,.27,.15,.022]
    def arc(i,t):
        r = heights[i]
        return p(xs[i],r*sin(t),.51*r*cos(t))
    for j in range(24):
        a,b = (j-12)*pi/12,(j-11)*pi/12
        h = sin((a+b)*.5)
        m = 'batten' if h>.71 else 'ocher' if h>0 else 'copper' if h>-.30 else 'letter'
        for i in range(len(xs)-1):
            g.quad(m,arc(i,a),arc(i+1,a),arc(i+1,b),arc(i,b))
    for i in (0,-1):
        for j in range(24):
            g.tri('bronze',p(xs[i],0),arc(i,j*pi/12),arc(i,(j+1)*pi/12))
    for a,b,c in (((-1.08,-.075),(-1.69,.36),(-1.54,0)),
                  ((-1.08,.075),(-1.54,0),(-1.69,-.36)),
                  ((-.18,.305),(-.58,.587),(.19,.366)),
                  ((-.13,-.22),(-.49,-.50),(.37,-.29))):
        g.tri('copper',p(*a),p(*b),p(*c))
        g.tri('copper',p(*a),p(*c),p(*b))
    rod('letter',p(.94,.068,.10),p(.94,.068,.158),.108,18)
    rod('enamel',p(.94,.068,.158),p(.94,.068,.179),.068,16)
    for i in range(4):
        t = i*.25
        def gill(u):
            return p(.76-.119*sin(pi*u),.223-.436*u,.147+.039*sin(pi*u))
        rod('enamel',gill(t),gill(t+.25),.02,6)
    for i in range(2,6):
        for t in (.26,.60):
            a = arc(i,t)
            rod('enamel',a,(a[0],a[1]+s*.024,a[2]),.036,9)


def far_model():
    box('cedar',(-6.48,-5.49,-.41),(6.48,5.49,0))
    box('post',(-1.34,5.49,-.36),(1.34,17,0))
    box('post',(-4.3,17,-.36),(4.3,20,0))
    box('pine',(-4.5,-3,0),(4.5,3,3.33))
    box('stone',(-4.41,.97,0),(-3.74,2,5.74))
    roof(True)
    for s in sides:
        box('ink',(-3.79,3*s,1),(3.79,3.05*s,2.54))
        box('trim',(-4.5,s*3,2.54),(4.5,s*3.08,2.71))
        for k in sides:
            box('post',(4.3*k,s*4.5,-1.3),(4.57*k,s*4.74,3.38))
    export('far')

def canoe():
    # Lapstrake hull on a dry rack beside the eastern windows.
    x = 5.61
    def point(t,s,f):
        return (x+s*(.135+.3*f)*(1-t**2)+s*.013,2.38*t,.52+.51*f+.29*t**4)
    for i in range(24):
        a,b = i/12-1,(i+1)/12-1
        g.quad2('honey',point(a,-1,0),point(a,1,0),point(b,1,0),point(b,-1,0))
        for s in sides:
            for j,m in enumerate(('post','roof','red','trim','red')):
                lo,hi = j*.2,(j+1)*.2
                g.quad2(m,point(a,s,lo),point(b,s,lo),point(b,s,hi),point(a,s,hi))
            rod('post',point(a,s,1),point(b,s,1),.033,8)
    for t in (-1,1):
        rod('honey',point(t,1,0),point(t,1,1),.05)
    for y in (-1.32,0,1.32):
        box('honey',(x-.29,y-.118,.93),(x+.29,y+.118,.99))
    for y in (-1.28,1.28):
        box('post',(x-.49,y-.06,.37),(x+.49,y+.06,.57))
        for k in sides:
            box('post',(x+.32*k-.05,y-.06,0),(x+.32*k+.05,y+.06,.82))
    hit((x-.42,-2.36,0),(x+.42,2.36,1.09))
    for k in sides:
        rod('honey',(x+.12*k,-1.65*k,1.02),(x+.12*k,1.29*k,1.02),.026)
        ball('cedar',(x+.12*k,1.32*k,1.04),.086,1,.29,14)
        box('cedar',(x+.12*k-.079,k*1.16,1.005),(x+.12*k+.079,k*1.62,1.04))


def buoy(x,y,z):
    def p(i):
        a = i*pi/16
        return (x+.36*cos(a),y,z+.36*sin(a))
    for i in range(32):
        def ring(j,k):
            a,b = j*pi/16,k*pi/6
            r = .36+.096*cos(b)
            return (x+r*cos(a),y-.096*sin(b),z+r*sin(a))
        for k in range(12):
            g.quad('red' if i%8>1 else 'porcelain',ring(i,k),ring(i+1,k),
                   ring(i+1,k+1),ring(i,k+1))
        if i%8==0:
            rod('rope',p(i),(x+.44*cos(i*pi/16),y,z+.44*sin(i*pi/16)),.022)
    for i in range(16):
        a,b = i*pi/8,(i+1)*pi/8
        rod('rope',(x+.456*cos(a),y,z+.456*sin(a)),(x+.456*cos(b),y,z+.456*sin(b)),.02,6)


def flag():
    x,y = 5.95,-5.24
    rod('steel',(x,y,0),(x,y,5.2),.049)
    ball('bronze',(x,y,5.2),.096)
    def p(t,f):
        return (x+1.79*t,y+.17*sin(t*8)*t,4.63+.04*sin(t*8)+f*.48*(1-t))
    for i in range(15):
        a,b = i/15,(i+1)/15
        for f,m in ((-1,'red'),(-.33,'trim'),(.33,'red')):
            g.quad2(m,p(a,f),p(a,f+.67),p(b,f+.67),p(b,f))


def tackle(x,y,z,lean,length):
    def p(t):
        return (x,y+lean*t,z+length*t-.125*t*t)
    rod('post',p(0),p(.18),.028,10)
    rod('ink',p(.18),p(1),.018,10,r1=.006)
    for a in (.19,.35,.55,.72,.92):
        rod('ocher',p(a),p(a+.024),.02*(1.15-.6*a),8)
    _,b,c = p(.14)
    if lean>1:
        rod('iron',(x,y,0),p(.095),.043)
    rod('iron',(x-.053,b-.064,c),(x+.053,b-.064,c),.067)
    rod('bronze',(x-.056,b-.064,c),(x+.056,b-.064,c),.047)
    rod('iron',(x+.06,b-.064,c),(x+.11,b-.064,c+.046),.014)
    if lean>1:
        tip = p(1)
        rod('rope',tip,(x,y+lean+1.1,-1.19),.004,5)
        ball('red',(x,y+lean+1.1,-1.19),.054,sz=1.6)


def table(x,y,w,d,h):
    box('honey',(x-w/2,y-d/2,h-.078),(x+w/2,y+d/2,h))
    hit((x-w/2,y-d/2,0),(x+w/2,y+d/2,h))
    for i in sides:
        for j in sides:
            a,b = x+i*(w*.5-.088),y+j*(d*.5-.088)
            box('post',(a-.044,b-.044,0),(a+.044,b+.044,h-.068))


def cooler(x,y):
    g.sculpt('blue',[(a,g.rrect(w,d,.043)) for a,w,d in
             ((0,.31,.19),(.03,.31,.19),(.39,.34,.22),(.44,.34,.22))],(x,y))
    box('porcelain',(x-.35,y-.233,.421),(x+.35,y+.233,.495))
    for s in sides:
        box('ink',(x+.22*s-.027,y-.24,.339),(x+.22*s+.027,y-.22,.45))
    hit((x-.33,y-.21,0),(x+.33,y+.21,.495))


def clubroom():
    table(2.44,0,1.12,2.48,.81)
    for x in (1.42,3.46):
        table(x,0,.43,2.15,.45)
        for t in (-.7,0,.7):
            box('sage',(x-.197,t-.31,.45),(x+.197,t+.31,.52))
    for k in sides:
        for i in sides:
            x,y = 2.44+k*.341,i*.753
            rod('porcelain',(x,y,.81),(x,y,.94),.064)
            rod('post',(x,y,.94),(x,y,.942),.057)
            ball('porcelain',(x+.06*k,y,.865),.029,1.55,1.32)
    # Club log book, pencil and a thermos.
    for s in sides:
        box('roof',(2.18,s*.012,.81),(2.62,s*.321,.85))
        box('trim',(2.19,s*.012,.85),(2.6,s*.31,.867))
    rod('ocher',(2.46,.06,.875),(2.26,.196,.875),.009,6)
    rod('batten',(2.41,.63,.81),(2.41,.63,1.10),.075)
    rod('steel',(2.41,.63,1.10),(2.41,.63,1.17),.068)
    table(-3.9,-.99,.84,3.21,.93)
    box('ink',(-4.32,-2.53,.93),(-4.24,-.05,2.32))
    for i in range(10):
        y = -2.37+i*.236
        for j in range(3):
            z = 1.21+j*.31
            m = ('red','lime','ocher','porcelain','sage')[(i+2*j)%5]
            rod('steel',(-4.24,y,z+.08),(-4.13,y,z+.08),.009,6)
            ball(m,(-4.16,y,z),.033,sz=2.43,seg=8,rings=4)
            rod('bronze',(-4.16,y,z-.063),(-4.16,y,z-.122),.006,6)
            rod('bronze',(-4.16,y,z-.122),(-4.16,y+.036,z-.09),.006,6)
    g.text('letter','FLY  PATTERNS',.194,(-4.225,-1.29,2.084),'E',.007)
    for i in range(6):
        x,y = -3.76,-.8+i*.18
        rod('post',(x,y,.93),(x,y,1.04),.062)
        rod(('red','sage','blue')[i%3],(x,y,.948),(x,y,1.025),.067)
    box('post',(-4.2,-2.43,0),(-3.59,-.92,.13))
    for i in range(5):
        box('cedar',(-4.18,-2.4+i*.29,.1),(-3.56,-2.13+i*.29,.79))
        box('bronze',(-3.56,-2.31+i*.29,.6),(-3.515,-2.21+i*.29,.65))
    box('honey',(-3.59,-1.57,.96),(-3.44,-1.32,1.04))
    rod('iron',(-3.52,-1.44,.95),(-3.52,-1.44,1.31),.021)
    rod('steel',(-3.52,-1.56,1.24),(-3.52,-1.23,1.38),.044,r1=.009)
    # Rod rack on the veranda.
    for z in (.12,1.27):
        box('post',(-3.89,-3.56,z),(-1.67,-3.41,z+.115))
    for x in (-3.82,-1.76):
        box('honey',(x-.05,-3.54,0),(x+.05,-3.43,1.47))
    hit((-3.9,-3.57,0),(-1.64,-3.32,1.47))
    for i in range(7):
        tackle(-3.59+i*.282,-3.55,.235,.17,2.13+.14*(i%3))
    # Pier benches leave both the centre and casting edge clear.
    for s in sides:
        table(s*2.85,17.78,1.94,.46,.49)
        tackle(s*2.83,19.32,.19,2.45,1.65)
        rod('steel',(s*2.83,19.65,0),(s*2.83,19.65,.53),.035)
        rod('iron',(s*2.83,19.65,.53),(s*2.83,19.82,.52),.032)
    cooler(1.94,18.42)
    cooler(3.57,-3.72)
    buoy(3.01,-5.39,.74)
    buoy(-3.01,5.39,.74)

far_model()
foundations()
for s in sides:
    wall(s,False)
    wall(s,True)
roof()
flag()
canoe()
export('lodge')
for s in sides:
    trout(s)
    lantern(s*2.52,0,2.38)
    for k in sides:
        lantern(k*3.22,4.55*s,2.57)
clubroom()
export('fittings')

lines = ['box %.4f %.4f %.4f %.4f %.4f %.4f' % (a[0],a[2],-b[1],b[0],b[2],-a[1])
         for a,b in g.COL]
lines += ['shelter -5.38 -5 5.38 5 5.96 1', 'nograss -6.55 -5.5 6.55 5.5',
          'nograss -1.9 5.5 1.9 7.5']
for s in sides:
    lines.append(f'lightin {s*2.52} 2.26 0 .27')
    for k in sides:
        lines.append(f'lightin {k*3.22} 2.39 {s*4.55} .19 night')
save('club.col','\n'.join(lines))
save('place.pkg',"""vibe-place 2
id bruna_anglers
version 1
slab
places bank.places
box plot -7 -20 7 7.5 top 6.1
stream far far.mesh read 1860 free 2070
stream lodge lodge.mesh read 530 free 654
stream fittings fittings.mesh read 155 free 190
level near in 116 out 139 draw lodge:* fittings:*
level middle in 415 out 476 draw lodge:*
level far draw far:*
col club.col
nav bruna_anglers.nav
roomlights 58 76 day
"""+'\n'.join('material '+k+' '+materials[k] for k in sorted(used)))
scene = ROOT/'build/trshot/BrunaFishingClub.blend'
scene.parent.mkdir(parents=True,exist_ok=True)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(scene), compress=True)

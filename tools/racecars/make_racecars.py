"""Blender 5.3, background mode. Build both Northbank racers, including editable
scenes, in one run. Pass -- apex8 or -- comet27 for just one model.
Authoring coordinates are right, forward, up. Dimensions are in metres.
"""
import bpy
import os
import sys
import json
from math import sin, cos, sqrt, pi, radians, exp
from mathutils import Vector as V, Matrix

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
TAU = 2*pi
X, Y, Z = V((1,0,0)), V((0,1,0)), V((0,0,1))
P, C, B, D = 'paint', 'carbon', 'rubber', 'ink'
W, F, L, T, M = 'ice', 'ember', 'lime', 'titanium', 'metal'
A = (-1, 1)
exhausts = []      # (mouths: x, forward, up, the way out, radius - into car.json)
palette = {
    C:(.026,.03,.037), B:(.012,.013,.016), D:(.009,.019,.048),
    W:(.91,.95,1), F:(1,.115,.008), L:(.71,.98,.012),
    T:(.18,.19,.22), M:(.7,.71,.73), 'rim':(.60,.61,.63),
    'bronze':(.48,.23,.088), 'burnt':(.105,.115,.33),
    'tyre':(.015,.016,.018), 'brake':(.4,.4,.43), 'caliper':(.94,.53,.012),
    'glass':(.042,.077,.102), 'dash':(.025,.025,.028), 'red':(.82,.015,.013),
    'light_drl':(.92,.97,1), 'light_red':(.68,.015,.018),
    'light_brake':(.58,.018,.01), 'light_amber':(.95,.36,.01),
    'light_lens':(.8,.87,.94), 'gauge':(.78,.8,.82)
}


def mix(a,b,u):
    return a+(b-a)*u


def sat(v):
    return max(0,min(1,v))


def smooth(x):
    u = sat(x)
    return u*u*(3-2*u)


def spline(keys, x):
    # Cubic Hermite sections with one tangent at each station.
    if x <= keys[0][0]: return keys[0][1:]
    if x >= keys[-1][0]: return keys[-1][1:]
    i = next(i for i in range(len(keys)-1) if x <= keys[i+1][0])
    a,b,c,d = [keys[max(0,min(j,len(keys)-1))] for j in (i-1,i,i+1,i+2)]
    span = c[0]-b[0]
    t = (x-b[0])/span
    return [mix(b[k],c[k],smooth(t))+span*t*(1-t)*(
        (1-t)*(c[k]-a[k])/(c[0]-a[0])-t*(d[k]-b[k])/(d[0]-b[0]))
        for k in range(1,len(a))]


def material(name):
    if name not in mats:
        m = bpy.data.materials.new('s_'+name)
        color = (*palette[name],1)
        m.diffuse_color = color
        bs = m.node_tree.nodes.get('Principled BSDF')
        bs.inputs['Base Color'].default_value = color
        bs.inputs['Roughness'].default_value = .18 if name in (P,D,L,W,F) else .44
        if name in (T,M,'rim','brake','bronze','burnt'):
            bs.inputs['Metallic'].default_value = .86
            bs.inputs['Roughness'].default_value = .27
        if name == 'glass':
            bs.inputs['Transmission Weight'].default_value = .64
            bs.inputs['Roughness'].default_value = .09
        if name.startswith('light'):
            bs.inputs['Emission Color'].default_value = color
            bs.inputs['Emission Strength'].default_value = .6
        mats[name] = m
    return mats[name]


def part(name):
    global bucket
    bucket = parts.setdefault(name, ([],[],[]))


def patch(mat, rows, out=None, wrap=False, caps=False):
    """Sweep a rectangular patch, or closed section rings with end caps."""
    verts,faces,colors = bucket
    start = len(verts)
    n = len(rows[0])
    for row in rows:
        verts.extend(map(V,row))
    flip = False
    if out is not None:
        i = start+((len(rows)-1)//2)*n+(n-2)//2
        flip = (verts[i+1]-verts[i]).cross(verts[i+n]-verts[i]).dot(V(out))<0
    def face(indices):
        faces.append(indices[::-1] if flip else indices)
        colors.append(mat)
    for j in range(len(rows)-1):
        for k in range(n if wrap else n-1):
            a = start+j*n
            i,h = a+k,a+(k+1)%n
            face((i,h,h+n,i+n))
    if caps:
        for j in [0,len(rows)-1]:
            ring = [start+j*n+i for i in range(n)]
            face(ring if j else ring[::-1])


def grid(mat,nu,nv,fn,out):
    patch(mat,[[fn(i/nu,j/nv) for i in range(nu+1)] for j in range(nv+1)],out)


def bevel_ring(w,h,r,n=3):
    r = min(r,w*.98,h*.98)
    return [(cx*(w-r)+r*cos((j+i/n)*pi/2),cy*(h-r)+r*sin((j+i/n)*pi/2))
            for j,(cx,cy) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))) for i in range(n+1)]


def box(mat,p,d,r=.003,rot=None):
    a,b,c = (v*.5 for v in d)
    r = min(a*.85,b*.85,c*.85,r)
    ring = bevel_ring(a,b,r,2) if r else [(a,b),(-a,b),(-a,-b),(a,-b)]
    basis = rot if rot is not None else Matrix.Identity(3)
    patch(mat,[[V(p)+basis@V((x,y,z)) for x,y in ring] for z in (-c,c)],wrap=True,caps=True)


def beam(mat,a,b,w,h=None):
    axis = V(b)-V(a)
    up = Z if abs(axis.normalized().z)<.98 else Y
    u = axis.cross(up).normalized()
    basis = Matrix((u,axis.normalized().cross(u),axis.normalized())).transposed()
    box(mat,(V(a)+V(b))*.5,(w,h or w,axis.length),0,basis)


def tube(mat,path,r,n=10,loop=False):
    pts = list(map(V,path))
    rings = []
    for i,p in enumerate(pts):
        d = (pts[(i+1)%len(pts) if loop else min(i+1,len(pts)-1)]-
             pts[i-1 if loop or i else i]).normalized()
        if not i:
            u = d.orthogonal().normalized()
        u = (u-d*u.dot(d)).normalized()
        v = d.cross(u)
        rings.append([p+r*(u*cos(TAU*j/n)+v*sin(TAU*j/n)) for j in range(n)])
    if loop: rings.append(rings[0])
    patch(mat,rings,wrap=True,caps=not loop)


def cyl(mat,a,b,r,n=12):
    tube(mat,[a,b],r,n)


def tailpipe(p,d,r,length,n=28):
    """An open tailpipe from p along d: a sleeve, a weld, the tip's rolled lip and the black inside a hand deep.
    The heat runs up its colours: titanium, straw, blue at the lip. Returns the mouth's middle."""
    p,d = V(p),V(d).normalized()
    u = (X-d*X.dot(d)).normalized()
    v = d.cross(u)
    e = length
    # (metres along it, radius, what the band from here on is)
    line = [(0,r*.90,T),(e*.40,r*.90,T),(e*.42,r*.97,T),(e*.445,r*.97,T),(e*.465,r*.93,T),(e*.62,r*.965,'bronze'),
            (e-.040,r*.99,'burnt'),(e-.010,r,'burnt'),(e-.003,r*1.012,'burnt'),(e,r*.985,'burnt'),(e-.001,r*.94,'burnt'),
            (e-.012,r*.915,B),(e-.075,r*.87,B),(e-.085,r*.72,B),(e-.17,r*.70,B)]
    rings = [[p+d*s+q*(u*cos(TAU*i/n)+v*sin(TAU*i/n)) for i in range(n)] for s,q,_ in line]
    patch(B,rings+[[p+d*line[-1][0]+.001*(u*cos(TAU*i/n)+v*sin(TAU*i/n)) for i in range(n)]],wrap=True)
    colors = bucket[2]
    first = len(colors)-n*len(line)
    for j,(_,_,mat) in enumerate(line):
        colors[first+j*n:first+(j+1)*n] = [mat]*n
    return p+d*e


def shield(c,w,h,holes,y0,y1,rim=.012):
    """The plate the pipes come out through: a rolled frame round a recess, the pipes' collars in it."""
    x,z = c
    ring = lambda a,b,y: [(x+i,y,z+j) for i,j in bevel_ring(a,b,min(a,b)*.72,5)]
    patch(T,[ring(w,h,y0),ring(w,h,y1),ring(w-rim*.4,h-rim*.4,y1-.005),ring(w-rim,h-rim,y1),ring(w-rim,h-rim,y0+.012)],wrap=True)
    patch(B,[ring(w-rim,h-rim,y0+.012),ring(.001,.001,y0+.012)],wrap=True)
    for hx,hz,r in holes:
        tube(T,[(hx+r*cos(i*TAU/28),y1+.018,hz+r*sin(i*TAU/28)) for i in range(28)],.0055,6,True)
        for i in range(6):
            a = TAU*(i+.5)/6
            if abs(hx+(r+.017)*cos(a)-x)<w-.02 and abs(hz+(r+.017)*sin(a)-z)<h-.014:
                cyl(M,(hx+(r+.017)*cos(a),y0+.012,hz+(r+.017)*sin(a)),(hx+(r+.017)*cos(a),y0+.004,hz+(r+.017)*sin(a)),.0045,6)


def orb(mat,p,r,n=18,m=10):
    def point(u,v):
        a,b = TAU*u, (v-.5)*3.11
        return V(p)+V((r[0]*cos(a)*cos(b),r[1]*sin(a)*cos(b),r[2]*sin(b)))
    patch(mat,[[point(i/n,j/m) for i in range(n)] for j in range(m+1)],wrap=True,caps=True)


def sticker(mat,fn,x0,y0,x1,y1,out,n=1,m=1):
    grid(mat,n,m,lambda u,v: fn(mix(x0,x1,u),mix(y0,y1,v)),out)


def number(digits,fn,out,height,mat):
    # Keep every car's mesh identical. The game paints the seven segments
    # per digit (0 tens, 1 units) and Blender previews the works livery.
    paths = {'8':'abcdefg','2':'abdeg','7':'abc'}
    segs = [(0,.46,.51,.46),(.47,.46,.47,0),(.47,0,.47,-.46),
            (0,-.46,.51,-.46),(.04,0,.04,-.46),(.04,.46,.04,0),(0,0,.51,0)]
    for i,d in enumerate(digits):
        for ch,(x,y,a,b) in zip('abcdefg',segs):
            slot = 'seg'+str(i+2-len(digits))+ch
            palette[slot] = palette[mat if ch in paths[d] else D]
            w,h = (.055,0) if x==a else (0,.056)
            if x==a:
                # Meet the horizontal strokes without coplanar overlap.
                y-=.055
                b+=.055
            base = .63*(i-(len(digits)-1)/2)-.255
            sticker(slot,lambda s,t:fn(height*(s+base+.14*t),height*t),x-w,y-h,a+w,b+h,out,2,2)


def wing(y,z,half,chord,lift,mat=C,sweep=.06):
    # Closed, cambered inverted airfoil with a rolled leading edge.
    rings = []
    for j in range(17):
        x = j/8-1
        ring = []
        for i in range(28):
            a = i*TAU/28
            u = .5-.5*cos(a)
            ring.append((x*half,y+chord*(.5-u)-sweep*x*x,
                         z+lift*u*u-.052*chord*sin(a)*(1+.43*cos(a))+.024*x*x))
        rings.append(ring)
    patch(mat,rings[::-1],wrap=True,caps=True)


def wheel(width,formula):
    part('Slick and sidewall')
    e = width/2
    def lathe(mat,profile,n=64):
        rings = [[(x,r*cos(TAU*i/n),r*sin(TAU*i/n)) for i in range(n)] for x,r in profile]
        patch(mat,rings,wrap=True)
    # Outer wall curves into the slick. A closed barrel hides the axle.
    lathe('tyre',[(-e+.012,.216),(-e-.003,.239),(-e-.006,.292),(-e,.315),
        (-e+.012,.332),(-e+.026,.339),(-e+.044,.34),(e-.044,.34),(e-.026,.339),
        (e-.012,.332),(e,.315),(e+.006,.292),(e+.003,.239),(e-.012,.216)])
    lathe(L if formula else F,[(e+.007,.272),(e+.0062,.264)])
    lathe(B,[(e+.006,.299),(e+.007,.295)])
    for a0 in (0,pi):
        for i in range(7):
            a=a0+(i-3)*.077
            # Repeated compound marks on the two sidewalls.
            patch(W,[[(e+.0075,r*cos(t),r*sin(t)) for t in (a+.28*(r-.278),a+.05+.28*(r-.278))]
                     for r in (.299,.28)])
    part('Forged centre lock')
    lathe(T,[(-e,.191),(-e,.219),(e,.219),(e+.003,.215),(e,.205),(e-.012,.2),(-e,.191)])
    lathe('rim',[(e+.004,.216),(e+.004,.212)])
    cyl(T,(-e-.008,0,0),(e+.008,0,0),.064,36)
    for i in range(10):
        a=TAU*i/10
        for sign in A:
            beam(T if formula else 'rim',(e-.025,.045*cos(a),.045*sin(a)),
                 (e-.008,.21*cos(a+.12*sign),.21*sin(a+.12*sign)),.022,.013)
        cyl(B,(e,.049*cos(a),.049*sin(a)),(e+.009,.049*cos(a),.049*sin(a)),.006,8)
    cyl(M,(e,0,0),(e+.016,0,0),.037,24)
    cyl('red',(e+.016,0,0),(e+.027,0,0),.032,6)
    cyl(B,(e+.027,0,0),(e+.028,0,0),.017,20)
    part('Ventilated rotor')
    cyl('brake',(e-.088,0,0),(e-.061,0,0),.175,56)
    for i in range(24):
        a = TAU*i/24
        for r in (.125,.153):
            t=a+2*r
            cyl(B,(e-.062,r*cos(t),r*sin(t)),(e-.06,r*cos(t),r*sin(t)),.005,6)
    box('caliper',(e-.08,-.132,0),(.075,.067,.165),.021)


def steering():
    part('Carbon yoke')
    box(C,(0,0,0),(.244,.061,.16),.024)
    box(B,(0,-.032,.021),(.127,.01,.084))
    box('glass',(0,-.038,.021),(.117,.006,.074))
    for j in range(9):
        box((L,L,L,L,'red','red','red','light_drl','light_drl')[j],
            ((j-4)*.014,-.038,.07),(.011,.005,.006),0)
    for j in range(3):
        box('gauge',(-.018,-.042,-.005+j*.018),(.064-.013*j,.002,.006),0)
    for s in A:
        tube(B,[(s*x,0,z) for x,z in [(.09,.06),(.123,.078),(.145,.065),(.154,.04),
            (.15,-.04),(.14,-.066),(.112,-.084),(.084,-.06)]],.018)
        for k in range(3):
            p = V((s*.092,-.03,.047-.033*k))
            cyl((F,W,L)[k],p,p-Y*.012,.011)
        cyl(T,(s*.059,-.027,-.048),(s*.059,-.048,-.048),.023)
        box(W,(s*.059,-.049,-.038),(.005,.003,.018),0)
        box(T,(s*.112,.055,0),(.04,.012,.12))


def seat(x,y,z):
    part('Bucket and harness')
    box(B,(x,y+.055,z),(.445,.44,.085),.036)
    box(C,(x,y-.175,z+.29),(.47,.097,.61),.043,Matrix.Rotation(.25,3,'X'))
    box(B,(x,y-.25,z+.61),(.28,.11,.24),.036)
    for s in A:
        box(C,(x+s*.225,y+.038,z+.068),(.055,.432,.168),.024)
        box(B,(x+s*.158,y-.204,z+.602),(.058,.186,.157),.026)
        beam(F,(x+s*.108,y-.172,z+.51),(x+s*.095,y-.054,z+.085),.05,.014)
        beam(F,(x+s*.095,y-.054,z+.085),(x+s*.028,y+.17,z+.048),.05,.013)
    cyl(T,(x,y+.147,z+.03),(x,y+.147,z+.065),.035)


def mirrors(y,h,extent):
    part('Mirror stalks and shells')
    for s in A:
        beam(C,(s*(extent-.204),y,h-.122),(s*(extent-.015),y,h),.027,.023)
        orb(F if extent>1 else L,(s*extent,y,h),(.102,.062,.047))
        orb('rim',(s*extent,y-.042,h),(.085,.012,.036))


def formula():
    part('Survival cell and tapered nose')
    # The cockpit has a real opening. Split the shell into two side beams
    # between the dash and the head restraint, with an inset seat floor.
    keys = [(-2.01,.22,.21,.51),(-1.32,.33,.138,.72),(-.83,.394,.11,.765),
            (-.45,.43,.105,.712),(.02,.406,.109,.64),(.55,.365,.122,.64),
            (.91,.31,.16,.585),(1.54,.246,.222,.521),(2.03,.185,.213,.4),
            (2.31,.153,.187,.307),(2.385,.114,.193,.27),(2.416,.056,.21,.24)]
    def section(y):
        return spline(keys,y)
    def crown(y):
        return section(y)[2]
    def ring(y):
        w,b,t = section(y)
        return [(x,y,(b+t)/2+h) for x,h in bevel_ring(w,(t-b)/2,min(.109,(t-b)*.47),6)]
    for a,b in [(-2.01,-.45),(.55,2.416)]:
        patch(P,[ring(mix(a,b,j/35)) for j in range(36)],-X,True,True)
    for s in A:
        rows=[]
        for i in range(25):
            y = mix(-.45,.55,i/24)
            w,b,t = section(y)
            inner = .269-.075*(abs(y-.05)*2)**5
            rows.append([(s*((w+inner)/2+x),y,(b+t)/2+h)
                         for x,h in bevel_ring((w-inner)/2,(t-b)/2,.048,5)])
        patch(P,rows,-X*s,True,True)
        tube(C,[(s*.274,y,crown(y)) for y in [-.45,-.3,0,.3,.5]],.024)
        # Ink and fluorescent ribbons follow the taper of the chassis.
        for mat,u,v in [(D,.09,.38),(L,.4,.48)]:
            grid(mat,3,36,lambda i,j:(s*mix(u,v,i)*section(.55+1.79*j)[0],
                 .55+1.79*j,crown(.55+1.79*j)+.003),Z)
    grid(D,2,12,lambda i,j:(.28*(i-.5),1.58+.44*j,crown(1.58+.44*j)+.006),Z)
    number('8',lambda x,u:(-x,1.8-u,crown(1.8-u)+.010),Z,.38,W)
    box(C,(0,.02,.132),(.63,1.15,.064))
    seat(0,-.077,.218)
    beam(T,(0,.602,.487),(0,.421,.636),.074)
    part('Cockpit halo')
    # Curved titanium hoop and a single, tapered front pylon.
    tube(D,[(.369*cos(a),.471*sin(a)-.05,.943+.102*sin(a))
            for a in [mix(-.89,pi+.89,i/48) for i in range(49)]],.033,16)
    for s in A:
        beam(D,(s*.262,-.416,.635),(s*.234,-.414,.876),.068)
        tube(L,[(s*.372*cos(a),.471*sin(a)-.05,.973+.102*sin(a))
                for a in [mix(-.84,.76,i/24) for i in range(25)]],.006,8)
    beam(D,(0,.59,.615),(0,.419,1.05),.032,.05)
    # Streamlined dorsal fin with a hollow air intake.
    part('Airbox and engine cover')
    keys_air = [(-2,.07,.63),(-1.56,.127,.795),(-1.14,.18,.94),(-.74,.184,1.128),
                (-.49,.156,1.172),(-.388,.152,1.124)]
    rows=[]
    for i in range(41):
        y=mix(-2,-.388,i/40)
        w,h=spline(keys_air,y)
        rows.append([(x,y,.45+(h-.45)*(.5+v/.8)) for x,v in bevel_ring(w,.4,.137,6)])
    patch(D,rows,-X,True,True)
    orb(B,(0,-.386,1.028),(.129,.018,.087))
    tube(L,[(.132*cos(i*TAU/36),-.362,1.028+.086*sin(i*TAU/36)) for i in range(36)],.011,8,True)
    for s in A:
        tube(P,[(s*(spline(keys_air,y)[0]-.008),y,spline(keys_air,y)[1]-.107)
                for y in [mix(-1.68,-.46,j/20) for j in range(21)]],.021)
    mirrors(.339,.76,.645)
    part('Venturi floor and sidepods')
    box(C,(0,-.37,.103),(1.56,1.69,.041),.045)
    for s in A:
        box(C,(s*.785,-.33,.142),(.029,1.61,.086))
        keys_p = [(-1.43,.487,.356),(-1.02,.593,.414),(-.53,.718,.52),
                  (-.028,.815,.628),(.32,.844,.652),(.525,.797,.619)]
        def pod(y,frac):
            w,h=spline(keys_p,y)
            return (s*(w-.018-.127*(1-frac)**2),y,.184+(h-.184)*frac)
        grid(P,13,35,lambda i,j:pod(mix(-1.43,.525,j),i),X*s)
        grid(P,10,35,lambda i,j:(s*mix(.29,spline(keys_p,(y:=mix(-1.43,.525,j)))[0]-.018,i),
            y,spline(keys_p,y)[1]+.037*sin(pi*i)),Z)
        for mat,a,b in [(D,.09,.47),(L,.47,.525)]:
            grid(mat,4,30,lambda i,j: V(pod(mix(-1.42,.52,j),mix(a,b,i)+.21*(1-j)))+s*X*.004,s*X)
        grid(C,6,9,lambda i,j:mix(V((s*.31,.523,.16+.49*j)),V(pod(.523,j)),i),Y)
        box(B,(s*.566,.531,.473),(.391,.035,.23),.015)
        for k in range(11):
            beam(T,(s*(.406+k*.03),.551,.381),(s*(.42+k*.03),.551,.553),.006,.005)
        box(L,(s*.579,.566,.598),(.417,.129,.024))
        beam(C,(s*.769,.55,.603),(s*.708,.544,.296),.038)
        for i in range(7):
            y=-.208-.087*i
            w,h=spline(keys_p,y)
            beam(D,(s*.402,y,h+.033),(s*(w-.076),y-.044,h+.023),.036,.016)
        # Wheel suspension and upright fairings.
        part('Wishbones and pushrods')
        for axle in A:
            y=axle*1.59
            for top in (False,True):
                for f in A:
                    joint=V((s*.649,y+.033*f,.438 if top else .23))
                    beam(C,(s*.137,y+.295*f,.427 if top else .258),joint,.053,.024)
                    orb(T,joint,(.032,.03,.027),10,6)
            beam(C,(s*.649,y,.207),(s*.649,y,.458),.076,.071)
            cyl(T,(s*.649,y,.22),(s*.142,y-axle*.21,.49),.018)
            cyl(C,(s*.257,y-.092,.365),(s*.698,y-.067,.365),.014)
            cyl(C,(s*.649,y,.34),(s*.837,y,.34),.091,20)
            if axle<0: cyl(T,(s*.48,y,.34),(s*.88,y,.34),.027,14)
            box(B,(s*.662,y+.085,.334),(.085,.14,.133))
        part('Venturi floor and sidepods')
        # Turning vanes roll down from the leading edge of each duct.
        for i in range(3):
            tube(C,[(s*(.831-.06*i),.582,.455),(s*(.822-.061*i),.607,.247),
                    (s*(.781-.069*i),.47,.139),(s*(.763-.071*i),.237,.126)],.013,8)
        grid(D,4,18,lambda i,j:(s*(.489+.106*i),.092-.471*j,
             spline(keys_p,.092-.471*j)[1]+.044),Z)
        for k in range(6):
            beam(C,(s*.491,.061-.074*k,spline(keys_p,.061-.074*k)[1]+.054),
                 (s*.59,.06-.074*k,spline(keys_p,.06-.074*k)[1]+.054),.027,.017)
        for mat,base in [(W,-.075),(L,-.164),(D,-.253)]:
            grid(mat,2,8,lambda u,v:V(pod(base+.043*u+.108*v,.64+.24*v))+s*X*.006,s*X)
    part('Three element front wing')
    for j in range(3):
        wing(2.404-.139*j,.077+.059*j,.987,.226-j*.025,.041,
             (C,P,D)[j],.10)
    wing(2.105,.223,.989,.06,.02,L,.098)
    for s in A:
        box(D,(s*.981,2.194,.194),(.024,.572,.251))
        beam(L,(s*.995,1.93,.222),(s*.995,2.45,.151),.021,.021)
        beam(C,(s*.116,2.209,.233),(s*.124,2.343,.084),.042,.045)
        box(C,(s*.64,2.258,.132),(.018,.317,.1))
    part('Rear wing and exhaust')
    wing(-2.118,.827,.745,.402,.138,D,.026)
    wing(-2.313,.978,.743,.167,.084,P,.025)
    wing(-2.382,1.07,.745,.075,.028,L,.02)
    wing(-2.084,.358,.64,.226,.059)
    for s in A:
        beam(C,(s*.15,-1.89,.423),(s*.245,-2.16,.889),.089,.033)
        box(D,(s*.74,-2.174,.806),(.027,.536,.622))
        grid(P,1,1,lambda u,v:(s*.755,-2.432+.518*u,.551+.113*u+.071*v),X*s)
        number('8',lambda u,v:(s*.757,-2.188+s*u,.888+v),s*X,.29,W)
    box(C,(0,-1.67,.159),(1.23,.99,.063))
    for k in range(-3,4):
        beam(C,(k*.191,-1.691,.089),(k*.191,-2.324,.213),.014,.146)
    # A pipe for each bank of six, out under the wing, strapped to the gearbox.
    exhausts.clear()
    for s in A:
        d = V((s*.035,-1,.15)).normalized()
        exhausts.append((*tailpipe((s*.060,-1.93,.540),d,.054,.37),*d,.049))
    for y,z in [(-2.055,.5585),(-2.155,.5735)]:
        for s in A:
            x = s*(.060+.035*(-y-1.93))
            tube(M,[(x+.0525*cos(i*TAU/24),y,z+.0525*sin(i*TAU/24)) for i in range(24)],.0045,6,True)
        beam(T,(0,y,z-.058),(0,y,z+.012),.030,.007)
    beam(C,(0,-1.985,.47),(0,-2.17,.505),.150,.012)
    box(C,(0,-2.129,.32),(.192,.161,.228))
    box('light_brake',(0,-2.222,.377),(.124,.06,.129))
    box('light_red',(0,-2.254,.4),(.111,.006,.018))
    for s in A:
        box('light_drl',(s*.896,2.482,.218),(.136,.022,.021))
        box('light_red',(s*.745,-2.449,.527),(.022,.014,.118))


def coupe():
    # Longitudinal stations: body half-width, depth of bonnet / rear deck,
    # crown of the arch, tumblehome at the window sill.
    keys = [(-2.218,.918,.788,.746,.748),(-2.05,.985,.838,.804,.763),
            (-1.51,1.044,.872,.873,.778),(-1.23,1.032,.854,.86,.776),
            (-.81,.987,.81,.787,.81),(-.28,.951,.763,.749,.821),
            (.45,.96,.738,.736,.819),(.871,.99,.715,.763,.786),
            (1.34,1.04,.669,.845,.746),(1.699,1.019,.625,.793,.731),
            (2.064,.987,.565,.651,.716),(2.289,.935,.54,.597,.707),
            (2.366,.853,.514,.537,.692)]
    def val(y):
        return spline(keys,y)
    def arch(y):
        dist = abs(abs(y)-1.365)
        return .34+sqrt(max(0,.413**2-dist**2)) if dist<=.41301 else .123
    def top(y,u):
        w,h,f,k = val(y)
        t = smooth((u-.39)/.46)
        return h+(f-h)*t-.074*smooth((u-.858)/.142)+.012*sin(u*pi)
    def bumper(x,y):
        return y-.157*(abs(x)/.95)**4*smooth((y-1.785)/.581)+.114*(abs(x)/.99)**4*smooth((-y-1.787)/.431)
    def skin(s,y,t,lower=None):
        w,h,f,k = val(y)
        bottom = arch(y) if lower is None else lower
        z = mix(bottom,top(y,1),t)
        # A common vertical contour keeps the skin continuous at the arch ends.
        height = (z-.123)/(top(y,1)-.123)
        relief = smooth((abs(abs(y)-1.365)-.406)/.185)
        crease = .022*sin(2*pi*height)-.026*(1-height)
        notch = -.047*exp(-((y+.56)/.48)**2)*sin(height*pi)
        return V((s*(w+relief*(crease+notch)),bumper(w,y),z))
    def side(s,y,z,offset=.003):
        return skin(s,y,sat((z-arch(y))/(top(y,1)-arch(y))))+X*s*offset
    def lift(x,y,d=.004):
        return x,bumper(x,y),top(y,abs(x)/val(y)[0])+d
    # Tops and vertical legs of the arch lips meet at wheel-centre height.
    segments = [(-2.218,-1.778),(-.952,.952),(1.778,2.366)]
    runs = [[mix(a,b,i/24) for i in range(25)] for a,b in segments]
    arcs = [[1.365*s-.413*cos(i*pi/40) for i in range(41)] for s in A]
    stations = sorted(set(y for run in runs+arcs for y in run))
    for s in A:
        part('Wheel cutouts and quarter panels')
        for run in runs+arcs:
            is_arch = len(run)>25
            rows = []
            for y in run:
                rows.append([skin(s,y,i/9,None if is_arch else .123) for i in range(10)])
            patch(P,rows,X*s)
            if is_arch:
                chain = [v[0] for v in rows]
                chain = [V((chain[0].x,chain[0].y,.124))]+chain+[V((chain[-1].x,chain[-1].y,.124))]
                tube(C,chain,.014,9)
                patch(B,[[p,V((s*.621,p.y,p.z+.022))] for p in chain],-Z)
                # Inner wheel tub.
                patch(C,[[V((s*.619,p.y,p.z+.027)),V((s*.619,p.y,.128))]
                         for p in chain[1:-1]],s*X)
        part('Sculpted clamshells')
        # Window sill is the inside of the strip around the driver.
        rows = []
        for y in stations:
            w,h,f,k=val(y)
            rows.append([lift(s*mix(.65,w,i/13),y,0) for i in range(14)])
        patch(P,rows,Z)
        for a,b in [(-2.218,-.956),(.712,2.366)]:
            grid(P,12,30,lambda u,v:lift(s*.65*u,mix(a,b,v),0),Z)
        part('Sills and door relief')
        box(C,(s*.936,.005,.112),(.184,1.91,.068),.035)
        box(F,(s*1.024,.005,.116),(.014,1.87,.031))
        for y in [-.735,.753]:
            tube(B,[side(s,y+.047*sin(t*pi),.159+t*.549,.007) for t in [i/16 for i in range(17)]],.004,6)
        for mat,base,h in [(D,.164,.151),(F,.315,.052)]:
            grid(mat,27,3,lambda u,v:side(s,mix(-.919,.914,u),base+v*h+.235*(1-u)**4),s*X)
        grid(D,10,5,lambda i,j:side(s,-.866+.33*i+.101*j,.278+.335*j-.09*i,.01),s*X)
        for j in range(3):
            y=-.798+.069*j
            beam(C,side(s,y,.306,.022),side(s,y+.069,.55,.026),.019,.024)
        box(T,side(s,-.506,.665,.011),(.021,.164,.03))
        part('Number panels')
        grid(D,12,7,lambda u,v:side(s,.052+.636*u,.288+.4*v,.007),s*X)
        grid(F,12,1,lambda u,v:side(s,.052+.636*u,.644+.044*v,.012),s*X)
        number('27',lambda u,v:side(s,.37+s*u,.474+v,.016),s*X,.274,W)
        for j in range(3):
            grid(F,1,8,lambda u,v:side(s,-2.16+.073*j+.039*u+.087*v,.225+v*.419,.008),s*X)
        part('Heat extractors')
        for i in range(5):
            y=1.16+i*.092
            grid(D,5,1,lambda u,v:lift(s*(.732+.204*u),y+.052*v+.034*u,.006),Z)
            tube(C,[lift(s*(.732+.204*k/7),y+.034*k/7,.012) for k in range(8)],.009,6)
        for k in range(2):
            box(C,(s*.972,2.02,.224+.105*k),(.148,.436,.027),.023,Matrix.Rotation(-.19,3,'X'))
    part('Painted floor and tunnels')
    box(C,(0,.07,.131),(1.255,4.474,.062),.06)
    box(C,(0,0,.149),(1.893,1.856,.047))
    # Recessed greenhouse, curved glass with a separate border and pillars.
    part('Greenhouse')
    roof = [(-1.273,.805,.8),(-1.05,.935,.758),(-.722,1.144,.69),(-.461,1.273,.645),
            (-.29,1.294,.631),(.136,1.278,.638),(.286,1.225,.659),(.581,.996,.726),(.922,.726,.806)]
    def lid(y,u,offset=0):
        h,w=spline(roof,y)
        return V((u*w,y,h-.051*u*u+offset))
    def pane(s,y,t):
        w,h,f,k=val(y)
        return mix(V(lift(s*k,y,.002)),lid(y,s),t)+X*s*.026*sin(t*pi)
    for a,b,mat in [(-1.24,-.542,'glass'),(-.542,.21,P),(.21,.931,'glass')]:
        grid(mat,30,16,lambda u,v:lid(mix(a,b,v),mix(-1,1,u)),Z)
    grid('dash',20,10,lambda i,j:lid(mix(-.549,.22,j),mix(-1,1,i),-.018),-Z)
    grid(D,24,3,lambda i,j:lid(.215+j*.087,mix(-1,1,i),-.01),-Z)
    for s in A:
        for a,b,mat in [(-1.24,-.745,P),(-.745,-.439,'glass'),(-.439,-.379,D),
                        (-.379,.752,'glass'),(.752,.929,P)]:
            grid(mat,10,12,lambda i,j:pane(s,mix(a,b,i),j),s*X)
        tube(D,[lid(mix(-1.24,.925,i/40),s) for i in range(41)],.027)
        tube(B,[pane(s,mix(-1.245,.931,j/32),0) for j in range(33)],.019)
        for y in [-1.17,-.547,.201,.87]:
            tube(B,[lid(y,s*i/15) for i in range(16)],.016)
        # Orange roof stripe and windscreen sunstrip.
        grid(D,3,12,lambda i,j:lid(-.535+.728*j,s*(.069+.18*i),.006),Z)
        grid(F,1,12,lambda i,j:lid(-.535+.728*j,s*(.266+.044*i),.006),Z)
        part('Cage and door bars')
        tube(T,[(s*.728,-.56,.185),(s*.729,-.55,.829),(s*.58,-.442,1.178),
                (s*.572,.173,1.184),(s*.712,.76,.696),(s*.711,.83,.174)],.032)
        for t in A:
            beam(T,(s*.708,-.534,.484+t*.211),(s*.71,.73,.484-t*.211),.038)
        cyl(T,(s*.655,-.48,1.108),(-s*.676,-.751,.369),.028)
        cyl(T,(s*.598,-.48,1.108),(s*.499,-1.331,.449),.031)
    grid(F,24,3,lambda i,j:lid(.221+j*.085,mix(-.99,.99,i),.011),Z)
    part('Cabin trim')
    box(B,(0,.697,.65),(1.54,.386,.175),.068)
    box(C,(-.372,.493,.71),(.393,.14,.164),.028)
    box('dash',(-.372,.409,.716),(.332,.042,.119),.015)
    for k in range(14):
        box((L if k<7 else F if k<11 else W),(-.508+.021*k,.385,.763),(.015,.006,.007),0)
    for k in range(4):
        box('gauge',(-.446,.386,.679+.017*k),(.128-.02*k,.005,.009),0)
    for j in range(2):
        for k in range(5):
            p=V((.042+j*.081,.491,.592+.031*k))
            cyl(T,p,p-Y*.029,.013)
            cyl([F,D,W,L,B][k],p-Y*.029,p-Y*.035,.009)
    box('dash',(0,-.725,.491),(1.607,.158,.51),.031)
    box(C,(0,.135,.316),(.213,1.01,.336),.022)
    box(T,(0,.049,.491),(.149,.25,.023))
    for i in range(5):
        for s in A:
            cyl((F,L,W,C,D)[i],(s*.042,-.031+i*.043,.5),(s*.042,-.031+i*.043,.516),.012)
    seat(-.372,-.239,.306)
    cyl(C,(-.372,.607,.61),(-.372,.263,.733),.049)
    cyl('red',(.407,-.304,.285),(.407,.285,.285),.091,20)
    for y in (-.202,.184):
        cyl(M,(.407,y,.285),(.407,y+.035,.285),.096,20)
    mirrors(.571,.892,1.041)
    tube(B,[lid(.818,-.704,.022),lid(.7,-.187,.023),lid(.688,.224,.02)],.014)
    tube(C,[lid(.677,i*.07,.025) for i in range(-5,12)],.011)
    part('Front bumper')
    def front(x,z):
        return V((x,2.366-.157*(abs(x)/.95)**4,z))
    def rear(x,z):
        return V((x,-2.218+.114*(abs(x)/.99)**4,z))
    for s in A:
        for end,y1,normal in [(front,2.366,Y),(rear,-2.218,-Y)]:
            grid(P,24,7,lambda i,j:end(s*i*val(y1)[0],mix(.107,top(y1,i),j)),normal)
            grid(P,1,9,lambda i,j:mix(skin(s,y1,j),
                 end(s*val(y1)[0],mix(.107,top(y1,1),j)),i),s*X)
        # Lamps, twin stripes, radiator outlets and quarter turn hood pins.
        grid(D,11,12,lambda i,j:lift(s*(.537+.371*i+.055*j),1.793+.47*j-.079*i,.012),Z)
        for j in range(3):
            tube('light_drl',[lift(s*(.586+.293*k/10),2.167-.089*j-.069*k/10,.027)
                              for k in range(11)],.013,8)
        tube('light_amber',[lift(s*.917,1.87+.211*i/6,.021) for i in range(7)],.009)
        for mat,a,b in [(D,.044,.18),(F,.19,.232)]:
            grid(mat,3,32,lambda i,j:lift(s*mix(a,b,i),.904+1.46*j,.007),Z)
            grid(mat,3,10,lambda i,j:lift(s*mix(a,b,i),-2.211+.992*j,.007),Z)
        grid(C,7,12,lambda i,j:lift(s*(.292+.282*i),1.041+.584*j+.062*i,.009),Z)
        for j in range(7):
            tube(T,[lift(s*(.298+.269*i/7),1.062+j*.081+.057*i/7,.018) for i in range(8)],.009,6)
        for y in (1.031,2.178):
            p=V(lift(s*.479,y,.009))
            cyl(T,p,p+Z*.009,.031,18)
            beam(B,p-X*.019+Z*.011,p+X*.019+Z*.011,.008)
        # Recessed brake ducts and front corner planes.
        grid(B,10,5,lambda i,j:front(s*(.602+.287*i-.029*j),.18+j*.239)+Y*.015,Y)
        for j in range(3):
            tube(T,[front(s*(.61+.247*i/7),.222+.069*j)+Y*.025 for i in range(8)],.009,8)
        tube('light_lens',[front(s*(.571+.282*i/8),.486-.045*i/8)+Y*.022 for i in range(9)],.012)
    grid(D,10,8,lambda i,j:lift(.412*(i-.5),1.62+.33*j,.012),Z)
    number('27',lambda u,v:lift(-u,1.785-v,.017),Z,.28,W)
    part('Radiator and splitter')
    def grille(u,v):
        return front(mix(-1,1,u)*(.577-.085*v),.145+.311*v)+Y*.016
    grid(B,20,7,grille,Y)
    for k in range(33):
        beam(T,grille(k/32,.012),grille(k/32,.988),.005,.009)
    for k in range(8):
        cyl(C,grille(0,k/7)+Y*.007,grille(1,k/7)+Y*.007,.008,6)
    tube(F,[grille(0,0),grille(0,1),grille(.5,1),grille(1,1),grille(1,0)],.017)
    box(C,(0,2.118,.096),(2.036,.63,.064),.124)
    box(F,(0,2.432,.097),(1.745,.012,.017))
    for s in A:
        cyl(M,(s*.434,2.395,.135),(s*.341,2.389,.453),.008)
    part('Rear valance and diffuser')
    exhausts.clear()
    box(B,(0,-2.225,.451),(1.706,.031,.379))
    for k in range(-21,22):
        # (behind the pipes' shields only their upper ends are left)
        low = .452 if .26<abs(k*.037)<.62 else .3355
        box(T,(k*.037,-2.244,(low+.5625)/2),(.008,.015,.5625-low),0)
    for i in range(-4,5):
        beam(C,(i*.182,-1.822,.095),(i*.182,-2.333,.188),.021,.151)
    box(C,(0,-2.216,.196),(1.812,.263,.083))
    for s in A:
        shield((s*.440,.347),.168,.094,[(s*u,.347,.070) for u in (.366,.514)],-2.236,-2.272)
        for u in (.366,.514):
            d = V((0,-1,.055)).normalized()
            exhausts.append((*tailpipe((s*u,-2.075,.338),d,.065,.300),*d,.059))
        grid(D,21,5,lambda i,j:rear(s*(.142+.776*i),.633+.138*j+.03*i**3)-Y*.011,-Y)
        for i in range(2):
            tube('light_brake' if i else 'light_red',
                [rear(s*(.191+.694*k/18),.674+.062*i+.033*(k/18)**3)-Y*.023 for k in range(19)],.016)
        tube('light_amber',[rear(s*.905,.67-.086*i/5)-Y*.025 for i in range(6)],.016)
        # Swan necks hook over the mainplane.
        tube(T,[(s*.462,-1.72,.794),(s*.462,-1.871,1.179),
                (s*.462,-1.935,1.233),(s*.462,-2.048,1.206),(s*.462,-2.048,1.154)],.034)
        box(T,(s*.462,-1.737,.833),(.116,.188,.037))
        box(C,(s*.462,-2.048,1.169),(.097,.108,.028))
        box(D,(s*.954,-2.042,1.168),(.022,.476,.271))
        number('27',lambda u,v:(s*.968,-2.042+s*u,1.17+v),s*X,.203,W)
    wing(-2.024,1.116,.954,.374,.108,C,.041)
    wing(-2.204,1.219,.951,.079,.023,F,.033)


def save_part(kind,location=(0,0,0),rotation=(0,0,0),opposite=None):
    """Build named Blender meshes, then use Blender's split normals and
    triangulation for the runtime mesh. Duplicate the opposite wheels as linked instances."""
    collection = bpy.data.collections.new(kind)
    bpy.context.scene.collection.children.link(collection)
    groups = {}
    lo,hi = [1e6]*3,[-1e6]*3
    for name,(verts,faces,colors) in parts.items():
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(verts,[],faces)
        mesh.update()
        slots = list(dict.fromkeys(colors))
        for mat in slots: mesh.materials.append(material(mat))
        for poly,mat in zip(mesh.polygons,colors):
            poly.material_index = slots.index(mat)
            poly.use_smooth = True
        mesh.set_sharp_from_angle(angle=radians(39))
        ob = bpy.data.objects.new(name,mesh)
        collection.objects.link(ob)
        ob.location,ob.rotation_euler = location,rotation
        if opposite is not None:
            other = ob.copy()
            other.location = opposite
            other.rotation_euler.z = pi
            collection.objects.link(other)
        mesh.calc_loop_triangles()
        normals = mesh.corner_normals
        for tri in mesh.loop_triangles:
            if tri.area<1e-9: continue
            group = groups.setdefault(slots[tri.material_index],[])
            for k in tri.loops:
                x,y,z = mesh.vertices[mesh.loops[k].vertex_index].co
                nx,ny,nz = normals[k].vector
                for i,v in enumerate((x,z,-y)):
                    lo[i],hi[i] = min(lo[i],v),max(hi[i],v)
                uv = (x,y) if abs(nz)>.65 else ((y,z) if abs(nx)>.65 else (x,z))
                group.append('%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f\n' %
                             (x,z,-y,nx,nz,-ny,*uv))
    with open(os.path.join(out,kind+'.mesh'),'w',newline='\n') as f:
        for mat,data in groups.items():
            f.write('mesh s_%s %d\n'%(mat,len(data)//3))
            f.writelines(data)
    print(kind,sum(len(g)//3 for g in groups.values()),'triangles')
    parts.clear()
    return [round(x,4) for x in lo],[round(x,4) for x in hi]


def build(model):
    global out, parts, mats
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts,mats = {},{}
    out = os.path.join(ROOT,'assets',model)
    os.makedirs(out,exist_ok=True)
    single = model=='apex8'
    palette[P] = (.008,.63,.50) if single else (.87,.91,.96)
    if single:
        formula()
        half,track,width,rear = 1.59,.841,.31,.375
        seat_pt,hip,hub,tilt = [0,.83,.03],[0,.271,.077],[0,.633,-.412],13
        lights,tail = [.896,.218,-2.482],[.745,.527,2.449]
        boxes = [('wing',0,.17,-2.28,.985,.096,.233),
                 ('nose',0,.354,-1.455,.245,.15,.61),
                 ('cell',0,.39,-.06,.412,.267,.86),
                 ('floor',0,.283,.264,.774,.17,.731),
                 ('airbox',0,.809,.745,.185,.294,.31),
                 ('gearbox',0,.333,1.56,.38,.195,.533),
                 ('rear_wing',0,.813,2.19,.731,.244,.22)]
    else:
        coupe()
        half,track,width,rear = 1.365,.853,.299,.327
        seat_pt,hip,hub,tilt = [-.372,.995,.167],[-.372,.369,.239],[-.372,.733,-.251],16
        lights,tail = [.732,.592,-2.112],[.708,.679,2.193]
        boxes = [('splitter',0,.276,-2.088,.962,.161,.307),
                 ('engine',0,.44,-1.214,.989,.303,.604),
                 ('cell',0,.452,.185,.955,.315,.85),
                 ('roof',0,.982,.225,.696,.255,.71),
                 ('tail',0,.45,1.598,1,.305,.616),
                 ('wing',0,1.135,2.035,.919,.087,.154)]
    lo,hi=save_part('body')
    for s,w,filename in [(1,width,'wheel'),(-1,rear,'wheel_rear')]:
        wheel(w,single)
        save_part(filename,(track,s*half,.34),opposite=(-track,s*half,.34))
    steering()
    save_part('steering',(hub[0],-hub[2],hub[1]),(-radians(tilt),0,0))
    def pair(values):
        x,y,z = values
        return [[-x,y,z],[x,y,z]]
    info = dict(wheel_radius=.34,wheel_width=width,wheel_rear_mesh=1,wheelbase=2*half,track=2*track,
                wheels=dict(zip(['front_left','front_right','rear_left','rear_right'],
                                pair([track,.34,-half])+pair([track,.34,half]))),
                seat_driver=seat_pt,hip_driver=hip,seat_back_deg=17 if single else 14,
                eye_up=.557 if single else .606,
                pedal_gas=[round(hip[0]+.094,3),.25,-.825],floor_y=.162,
                foot_rest=[round(hip[0]-.135,3),-.73],steering_hub=hub,
                steering_tilt_deg=tilt,doors=0 if single else 1,
                headlights=pair(lights),tail_lights=pair(tail),
                flames=1,
                exhausts=[[round(v,4) for v in (x,z,-y,dx,dz,-dy,r)] for x,y,z,dx,dy,dz,r in exhausts],
                exit_left=[-1.74,0,.15],exit_right=[1.74,0,.15],bounds_min=lo,bounds_max=hi,
                collision_boxes=[dict(name=k,center=[x,y,z],half_extents=[a,b,c]) for k,x,y,z,a,b,c in boxes])
    with open(os.path.join(out,'car.json'),'w',newline='\n') as f:
        json.dump(info,f,indent=2)
        f.write('\n')
    # Leave an editable, correctly assembled car in the Blender source.
    bpy.context.preferences.filepaths.save_version=0
    for area in bpy.context.screen.areas:
        if area.type=='VIEW_3D':
            area.spaces.active.region_3d.view_distance = 6.4
            area.spaces.active.shading.color_type = 'MATERIAL'
            area.spaces.active.overlay.show_overlays = False
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(os.path.dirname(__file__),model+'.blend'),compress=True)


if __name__=='__main__':
    for name in (sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else ['apex8','comet27']):
        build(name)

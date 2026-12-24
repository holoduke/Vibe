# Shapes for the old cabin (2026-12-24). Not run by itself: exec'd by make_shed.py after tools/beach/beach_lib.py.
# Every piece is made inside `own(..)`: it gets a number k and its uv become (8 k + metres along, 4 k + metres across), which is what
# shaders/cabin_finish.glsl reads (sixty numbers, over and over: larger ones would round the uv off) - each board, tool and roof sheet its own grain and rust, a nail's stain where its nail is.
from math import sin, cos, pi, hypot, atan2, radians, exp
from sheet import CELLS, W as SW, H as SH
KN = [0]
def V(*a): return Vector(a)
def lerp(a, b, t): return a+(b-a)*t

class own:
    def __init__(self, nailed=False): self.nailed = nailed
    def __enter__(self):
        KN[0] += 1
        while (KN[0] % 2 == 0) != self.nailed: KN[0] += 1
        self.k = 1+(KN[0]-1)%60; self.n = {g: len(v) for g, v in G.items()}
        return self
    def __exit__(self, *a):
        new = {g: v[self.n.get(g, 0):] for g, v in G.items()}
        uv = [q[2] for v in new.values() for q in v]
        if not uv: return
        u0 = min(q[0] for q in uv); v0 = .5*(min(q[1] for q in uv)+max(q[1] for q in uv))
        for g, v in new.items(): G[g][self.n.get(g, 0):] = [(p, n, (t[0]-u0+8*self.k, t[1]-v0+4*self.k)) for p, n, t in v]

class fr:
    """A frame from any matrix, or from an origin and a turn about each axis (degrees, x then y then z)."""
    def __init__(self, o=(0,0,0), rx=0, ry=0, rz=0, m=None):
        self.m = m or Matrix.Translation(o) @ Matrix.Rotation(radians(rz),4,'Z') @ Matrix.Rotation(radians(ry),4,'Y') @ Matrix.Rotation(radians(rx),4,'X')
    def __enter__(self): XF.append(XF[-1] @ self.m)
    def __exit__(self, *a): XF.pop()

def face(g, P, N, U):
    """A quad or triangle with its normals and uv; its winding follows its normals."""
    P = [Vector(p) for p in P]; N = [Vector(n) for n in N]
    ix = [(0,1,2)]+([(0,2,3)] if len(P) == 4 else [])
    for a,b,c in ix:
        if (P[b]-P[a]).cross(P[c]-P[a]).dot(N[a]+N[b]+N[c]) < 0: b,c = c,b
        tri(g,P[a],P[b],P[c],(N[a],N[b],N[c]),uv=[U[a],U[b],U[c]])

def plank(a, b, w, t, n, out='board', back=None, nailed=False, seg=5, bow=.005, cup=.0015, c=.003, foot=0., tip=0., rough=.0015, ends=True, cut=(0,0,0)):
    """A board from its foot a to b, w wide, t thick, its good face along n: broken edges, a little bow, cup and wander, ragged ends."""
    a,b,n = Vector(a),Vector(b),Vector(n).normalized(); back = back or out
    d = (b-a); L = d.length; d.normalize(); s = d.cross(n).normalized(); n = s.cross(d).normalized(); hw = w/2; c = min(c,t*.3,w*.2)
    bw,cu = rng.uniform(-bow,bow),rng.uniform(-cup,cup); tw = rng.uniform(-1,1)*bow*.5
    sec = [(-hw+c,t),(0,t),(hw-c,t),(hw,t-c),(hw,c),(hw-c,0),(0,0),(-hw+c,0),(-hw,c),(-hw,t-c)]
    fa,ti = [rng.uniform(-foot,foot) for _ in range(5)],[rng.uniform(-tip,tip)+cut[i%3] for i in range(5)]
    rows = []
    for i in range(seg+1):
        q = i/seg; wob = [rng.uniform(-rough,rough) for _ in range(2)]; row = []
        for j,(x,z) in enumerate(sec):
            side = -1 if x < -hw*.3 else 1 if x > hw*.3 else 0
            m = a+d*(L*q+(fa[side+1] if i == 0 else ti[side+1] if i == seg else 0))+s*(x+(wob[0] if side < 0 else wob[1] if side > 0 else 0))
            row.append(m+n*(z+bw*4*q*(1-q)+cu*(1 if side == 0 else -.5)+tw*(q-.5)*side))
        rows.append(row)
    with own(nailed):
        vs = [-hw+c,0,hw-c,hw,hw+t-2*c,hw-c,0,-hw+c,-hw-t+2*c,-hw]
        nm = [(n,n),(n,n),(n,s),(s,s),(s,-n),(-n,-n),(-n,-n),(-n,-s),(-s,-s),(-s,n)]
        for i in range(seg):
            for j in range(10):
                k = (j+1)%10; g = back if j in (5,6) else out; v0,v1 = vs[j],vs[k]
                if j in (4,7): v0,v1 = (hw+c,hw) if j == 4 else (-hw,-hw-c)
                face(g,(rows[i][j],rows[i][k],rows[i+1][k],rows[i+1][j]),(nm[j][0],nm[j][1],nm[j][1],nm[j][0]),((L*i/seg,v0),(L*i/seg,v1),(L*(i+1)/seg,v1),(L*(i+1)/seg,v0)))
        if ends:
            for row,dd,u in ((rows[0],-d,0),(rows[-1],d,L)):
                m = sum(row,Vector())/10
                for j in range(10): k = (j+1)%10; face(out,(m,row[j],row[k]),(dd,dd,dd),((u,0),(u+.004,vs[j]*.3),(u+.004,vs[k]*.3)))

def timber(a, b, w, h, g='post', seg=4, n=None):
    """A squared beam, w across and h deep, a little out of true."""
    a,b = Vector(a),Vector(b); d = (b-a).normalized(); n = Vector(n) if n else (V(0,0,1) if abs(d.z) < .8 else V(0,1,0)); n = (n-d*n.dot(d)).normalized()
    plank(a-n*h/2,b-n*h/2,w,h,n,g,seg=seg,bow=.004,cup=0,c=.007,rough=.002)

def turn(g, prof, seg=20, crease=.80, k=True, caps=True):
    """A turned shape about z: prof = [(radius, height)..] from the bottom up its outside; soft where it bends gently."""
    m = len(prof); sn = []
    for (r0,z0),(r1,z1) in zip(prof,prof[1:]): l = hypot(r1-r0,z1-z0) or 1; sn.append(((z1-z0)/l,-(r1-r0)/l))
    def nn(i,j):
        a = sn[i]; o = sn[j] if 0 <= j < m-1 else a
        return (a[0]+o[0],a[1]+o[1]) if a[0]*o[0]+a[1]*o[1] > crease else a
    ctx = own(); k and ctx.__enter__(); u = 0; R = max(p[0] for p in prof)
    for i in range(m-1):
        (r0,z0),(r1,z1) = prof[i],prof[i+1]; l = hypot(r1-r0,z1-z0)
        if l < 1e-6: continue
        a0,a1 = nn(i,i-1),nn(i,i+1)
        for s in range(seg):
            t0,t1 = TAU*s/seg,TAU*(s+1)/seg; P = []; N = []; U = []
            for r,z,q,t,uu in ((r0,z0,a0,t0,u),(r0,z0,a0,t1,u),(r1,z1,a1,t1,u+l),(r1,z1,a1,t0,u+l)):
                P.append((r*cos(t),r*sin(t),z)); N.append((q[0]*cos(t),q[0]*sin(t),q[1])); U.append((uu,R*t))
            if r0 < 1e-5: P,N,U = [P[0],P[2],P[3]],[N[0],N[2],N[3]],[U[0],U[2],U[3]]
            elif r1 < 1e-5: P,N,U = P[:3],N[:3],U[:3]
            face(g,P,N,U)
        u += l
    if caps:
        for (r,z),up in ((prof[0],-1),(prof[-1],1)):
            if r > 1e-4:
                for s in range(seg): t0,t1 = TAU*s/seg,TAU*(s+1)/seg; face(g,((0,0,z),(r*cos(t0),r*sin(t0),z),(r*cos(t1),r*sin(t1),z)),((0,0,up),)*3,((0,0),(r*cos(t0),r*sin(t0)),(r*cos(t1),r*sin(t1))))
    if k: ctx.__exit__()

def hose(g, pts, r, seg=8, k=True, caps=True, flat=1.):
    """A round bar along a line; r one radius or one for each point; flat: squeezed along its second axis."""
    P = [Vector(p) for p in pts]; n = len(P); rr = r if isinstance(r,(list,tuple)) else [r]*n
    T = [(P[min(i+1,n-1)]-P[max(i-1,0)]).normalized() for i in range(n)]; u = _frame(T[0])[0]; rings = []; L = [0]
    for i in range(n):
        u = (u-T[i]*u.dot(T[i])).normalized(); v = T[i].cross(u)
        rings.append([(P[i]+u*cos(TAU*s/seg)*rr[i]+v*sin(TAU*s/seg)*rr[i]*flat,u*cos(TAU*s/seg)*flat+v*sin(TAU*s/seg)) for s in range(seg)])
        if i: L.append(L[-1]+(P[i]-P[i-1]).length)
    ctx = own(); k and ctx.__enter__()
    for i in range(n-1):
        for s in range(seg):
            q = (s+1)%seg; face(g,(rings[i][s][0],rings[i][q][0],rings[i+1][q][0],rings[i+1][s][0]),(rings[i][s][1],rings[i][q][1],rings[i+1][q][1],rings[i+1][s][1]),((L[i],TAU*s/seg*rr[i]),(L[i],TAU*(s+1)/seg*rr[i]),(L[i+1],TAU*(s+1)/seg*rr[i+1]),(L[i+1],TAU*s/seg*rr[i+1])))
    if caps:
        for i,d in ((0,-T[0]),(n-1,T[-1])):
            for s in range(seg): q = (s+1)%seg; face(g,(P[i],rings[i][s][0],rings[i][q][0]),(d,)*3,((L[i],0),(L[i],rr[i]*.7),(L[i]+.002,rr[i]*.7)))
    if k: ctx.__exit__()

def lump(g, c, rx, ry, rz, p=2.5, seg=16, rings=10, wob=.04):
    """A rounded block (p 2 a ball, 6 nearly a box), softly uneven: a pillow, a sack, a carved body."""
    e = 2/p; f = lambda x: (abs(x)**e)*(1 if x >= 0 else -1); a = [rng.uniform(0,TAU) for _ in range(4)]
    def P(i,k):
        th,ph = pi*k/rings-pi/2,TAU*i/seg; q = 1+wob*(sin(3*ph+a[0]+2*th)+.6*sin(5*ph+a[1]-3*th)+.5*sin(4*th+a[2]))
        return Vector(c)+V(rx*f(cos(th))*f(cos(ph))*q,ry*f(cos(th))*f(sin(ph))*q,rz*f(sin(th))*q)
    grid(g,[[P(i,k) for i in range(seg+1)] for k in range(rings+1)],closed=True)

def pillow(g, a, b, h, n=26):
    """A stuffed pillow, 2 a by 2 b, dented in its middle, drawn in at its corners, creased toward its seam."""
    def P(i,j,sd):
        s,t = 2*i/n-1,2*j/n-1; e = max(0,(1-s*s)*(1-t*t)); x = a*s*(1-.07*t*t); y = b*t*(1-.06*s*s)
        z = h*e**.36*(1-.30*exp(-(s*s*3+t*t*4))) if sd > 0 else -h*.62*e**.36
        return (x,y,z+sd*.0022*sin(9*s+5*t*s)*sin(7*t+2)*min(1,e*4))
    for sd in (1,-1): grid(g,[[P(i,j,sd) for i in range(n+1)][::sd] for j in range(n+1)])

def grid(g, P, uv=None, two=False, closed=False, k=True, down=False):
    """A net of points with soft normals: cloth, paper, a moulded face. uv(j, i) gives the place on the sheet."""
    nj,ni = len(P),len(P[0]); P = [[Vector(q) for q in r] for r in P]
    def Nm(j,i):
        a = P[j][(i+1)%(ni-1) if closed else min(i+1,ni-1)]-P[j][(i-1)%(ni-1) if closed else max(i-1,0)]; b = P[min(j+1,nj-1)][i]-P[max(j-1,0)][i]; n = a.cross(b)
        if n.length < 1e-10: n = V(0,0,-1 if j == 0 else 1)
        return n.normalized()
    N = [[Nm(j,i) for i in range(ni)] for j in range(nj)]
    ctx = own(); (k and not uv) and ctx.__enter__()
    lx = [0]; ly = [0]
    for i in range(1,ni): lx.append(lx[-1]+(P[nj//2][i]-P[nj//2][i-1]).length)
    for j in range(1,nj): ly.append(ly[-1]+(P[j][ni//2]-P[j-1][ni//2]).length)
    for j in range(nj-1):
        for i in range(ni-1):
            I = ((j,i),(j,i+1),(j+1,i+1),(j+1,i)); U = [uv(a,b,j,i) if uv else (ly[a],lx[b]) if down else (lx[b],ly[a]) for a,b in I]
            face(g,[P[a][b] for a,b in I],[N[a][b] for a,b in I],U)
            if two: face(g,[P[a][b]-N[a][b]*.0012 for a,b in I],[-N[a][b] for a,b in I],U)
    if k and not uv: ctx.__exit__()

def cell(name, inset=1.):
    x,y,w,h = CELLS[name]; i = inset
    return lambda s,t: ((x+i+(w-2*i)*s)/SW,(y+i+(h-2*i)*(1-t))/SH)       # (s right, t up)

def paper(name, w, h, curl=0., fold=0, nu=8, nv=8, wave=.003, g='sheet'):
    """A picture of the sheet, w by h, lying in the frame's x (right), y (up its page), z (toward the eye)."""
    c = cell(name); a,b = rng.uniform(0,6),rng.uniform(0,6)
    z = lambda s,t: wave*(sin(5*s+a)+sin(4*t+b))+curl*(max(0,s-.72)/.28)**2*(max(0,t-.6)/.4)**1.2+curl*.7*(max(0,.25-s)/.25)**2*(max(0,.3-t)/.3)+fold*.004*abs(((s*4)%1)-.5)
    grid(g,[[(w*(i/nu-.5),h*(j/nv-.5),z(i/nu,j/nv)) for i in range(nu+1)] for j in range(nv+1)],uv=lambda j,i,*_: c(i/nu,j/nv),two=True)

def block(g, lo, hi, c=.004, along=None):
    with own(): cbox(g,lo,hi,max(c,.0062),along)

def picbox(name, lo, hi, side='metal_dk'):
    """A small box with a picture of the sheet on its top."""
    c = cell(name); box(side,lo,(hi[0],hi[1],hi[2]-.0004)); z = hi[2]
    face('sheet',((lo[0],lo[1],z),(hi[0],lo[1],z),(hi[0],hi[1],z),(lo[0],hi[1],z)),(V(0,0,1),)*4,(c(0,0),c(1,0),c(1,1),c(0,1)))

def label(name, r, z0, z1, seg=22, turn_=0.):
    c = cell(name)
    for s in range(seg):
        t0,t1 = TAU*s/seg+turn_,TAU*(s+1)/seg+turn_; p = lambda t,z: (r*cos(t),r*sin(t),z); n = lambda t: (cos(t),sin(t),0)
        face('sheet',(p(t0,z0),p(t1,z0),p(t1,z1),p(t0,z1)),(n(t0),n(t1),n(t1),n(t0)),(c(s/seg,0),c((s+1)/seg,0),c((s+1)/seg,1),c(s/seg,1)))

# ------------------------------------------------------------------ things
def tin(x, y, z, r, h, i=None, g='tinplate', lid=True):
    """A tin with rolled rims; with a label when i is given; open when lid is False."""
    with fr((x,y,z),rz=rng.uniform(0,360)):
        p = [(r*.96,0),(r,.002),(r+.0014,.004),(r,.007),(r*.985,.009),(r*.985,h-.009),(r,h-.007),(r+.0014,h-.004),(r,h-.001)]
        turn(g,p+([(r*.94,h),(r*.93,h-.003),(0,h-.003)] if lid else [(r*.94,h-.001),(r*.94,.01),(0,.01)]),22,.86)
        if i is not None: label(f'label{i}',r*.985+.0008,.012,h-.012)

def jar(x, y, z, r, h, fill=None, lid='tinplate'):
    with fr((x,y,z)):
        turn('glass',[(r*.86,0),(r,.008),(r,h*.74),(r*.90,h*.83),(r*.74,h*.88),(r*.74,h*.93)],20,.7,caps=False)
        turn(lid,[(r*.80,h*.90),(r*.82,h*.905),(r*.82,h*.985),(r*.78,h),(0,h)],20)
        if fill == 'nails':
            for _ in range(46):
                a,q,zz = rng.uniform(0,TAU),r*.6*rng.random()**.5,rng.uniform(.012,h*.42); d = V(rng.uniform(-1,1),rng.uniform(-1,1),rng.uniform(-.35,.35)).normalized()*.022; p0 = V(q*cos(a),q*sin(a),zz); hose('tool',(p0-d,p0+d),.0013,4)
        elif fill: turn(fill,[(r*.90,.006),(r*.93,.012),(r*.93,h*.50),(r*.6,h*.53),(0,h*.52)],16)

def bottle(x, y, z, h=.27, r=.036, g='glass', cork=True):
    with fr((x,y,z)):
        turn(g,[(r*.8,0),(r,.006),(r,h*.56),(r*.86,h*.65),(r*.42,h*.75),(r*.36,h*.80),(r*.36,h*.94),(r*.46,h*.945),(r*.46,h*.98),(r*.36,h)],20,.75,caps=False)
        if cork: turn('cork',[(r*.30,h*.96),(r*.33,h*1.05),(0,h*1.052)],10)

def mug(x, y, z, turn_=0, r=.042, h=.082, g='enamel'):
    with fr((x,y,z),rz=turn_):
        turn(g,[(r*.93,0),(r,.004),(r,h-.003),(r+.0025,h),(r-.002,h+.001),(r*.95,h-.004),(r*.94,.006),(0,.005)],22,.8)
        hose('enamel_b',[(r-.002,0,h*.82),(r+.018,0,h*.86),(r+.029,0,h*.66),(r+.027,0,h*.40),(r+.013,0,h*.2),(r-.002,0,h*.24)],.0036,6)

def book(name, x, y, z, h, d, w, lean=0., page='page'):
    """A book standing on a shelf, its spine toward +y."""
    with fr((x,y,z),ry=lean):
        c = cell(name,2); q = cell('page'); m = 6
        for i in range(m):                                         # a rounded spine
            s0,s1 = i/m,(i+1)/m; f = lambda s: (w*(s-.5),.006*(1-(2*s-1)**2)); n = lambda s: V((2*s-1)*.8,1,0); (x0,y0),(x1,y1) = f(s0),f(s1)
            face('sheet',((x0,y0,0),(x1,y1,0),(x1,y1,h),(x0,y0,h)),(n(s0),n(s1),n(s1),n(s0)),(c(1-s0,0),c(1-s1,0),c(1-s1,1),c(1-s0,1)))
        for sx in (-1,1): X_ = sx*w/2; face('sheet',((X_,0,0),(X_,-d,0),(X_,-d,h),(X_,0,h)),(V(sx,0,0),)*4,(c(.2,.02),c(.7,.02),c(.7,.12),c(.2,.12)))
        a = w/2-.002; face('sheet',((-a,-.002,h-.005),(a,-.002,h-.005),(a,-d+.003,h-.005),(-a,-d+.003,h-.005)),(V(0,0,1),)*4,(q(0,0),q(0,1),q(1,1),q(1,0)))
        for sx in (-1,1): face('sheet',((sx*a,0,h),(sx*w/2,0,h),(sx*w/2,-d,h),(sx*a,-d,h)),(V(0,0,1),)*4,(c(.2,.02),c(.3,.02),c(.3,.12),c(.2,.12)))

def handle(pts, r, g='handle', seg=12, flat=.75): hose(g,pts,r,seg,flat=flat)

def hammer(x=0, y=0, z=0):
    """Hanging by its head: the handle down along -z, the head along y."""
    with fr((x,y,z)):
        handle([(0,0,.02),(0,0,-.06),(0,0,-.16),(0,0,-.24),(0,0,-.29),(0,0,-.30)],[.010,.009,.0095,.0135,.0145,.011])
        hose('tool',[(0,.052,0),(0,.046,0),(0,.040,0),(0,.026,0),(0,.02,0),(0,-.015,0)],[.0135,.0145,.0145,.010,.0125,.0125],14)
        for s in (-1,1): hose('tool',[(s*.004,-.012,0),(s*.007,-.035,.004),(s*.010,-.058,-.004),(s*.012,-.074,-.02)],[.0085,.0078,.006,.002],8,flat=.7)

def plate_tool(g, out, t, holes=()):
    """An outline in (x, z), t thick along y: a saw's blade, a hinge, an axe's cheek."""
    n = len(out); c = sum((V(x,0,z) for x,z in out),Vector())/n
    with own():
        for s in (-1,1):
            for i in range(n): a,b = out[i],out[(i+1)%n]; face(g,(c+V(0,s*t/2,0),(a[0],s*t/2,a[1]),(b[0],s*t/2,b[1])),(V(0,s,0),)*3,((c.x,c.z),a,b))
        for i in range(n):
            a,b = out[i],out[(i+1)%n]; m = V(b[1]-a[1],0,a[0]-b[0]); mid = V((a[0]+b[0])/2-c.x,0,(a[1]+b[1])/2-c.z); m = m if m.dot(mid) > 0 else -m
            face(g,((a[0],-t/2,a[1]),(b[0],-t/2,b[1]),(b[0],t/2,b[1]),(a[0],t/2,a[1])),(m,)*4,((a[0],a[1]),(b[0],b[1]),(b[0],b[1]+t),(a[0],a[1]+t)))

def handsaw():
    """Along x, teeth down, the grip at +x; flat against y = 0."""
    L = .52; low = [(-L/2+L*i/104,-.052 if i%2 else -.047) for i in range(105)]
    plate_tool('blade',[(-L/2,-.012)]+low+[(L/2,.060)],.0014)
    q = [(.225,.055),(.262,.064),(.300,.070),(.345,.054),(.362,.020),(.352,-.028),(.366,-.062),(.345,-.080),(.318,-.066),(.306,-.052),(.268,-.056),(.232,-.040)]
    with fr((0,.0,0)):
        P = q+[q[0]]; hose('handle',[(x,0,z) for x,z in P],.0125,8,flat=.8)
        plate_tool('handle',[(.222,.052),(.268,.060),(.274,-.052),(.228,-.040)],.021)
    for x,z in ((.243,.035),(.246,0),(.25,-.03)): hose('brass',[(x,-.012,z),(x,.012,z)],.0055,10)

def boot(x, y, yaw, fall=0.):
    with fr((x,y,0),rz=yaw), fr((0,0,.055 if fall else 0),rx=fall):
        # toe toward +y
        def ring(cy,cz,rx,ry,rz,tilt): return [(rx*cos(a),cy+ry*sin(a),cz+rz*sin(a)*tilt) for a in (TAU*i/18 for i in range(19))]
        rows = [ring(.062,.018,.046,.138,0,0),ring(.062,.040,.049,.140,.0,0),ring(.052,.062,.048,.128,-.010,1),ring(.028,.088,.045,.098,-.012,1),ring(.0,.115,.043,.066,-.006,1),ring(-.012,.150,.044,.055,0,0),ring(-.016,.200,.050,.060,0,0),ring(-.018,.245,.054,.063,.006,1),ring(-.018,.262,.055,.064,.010,1),ring(-.018,.263,.049,.058,.010,1),ring(-.016,.20,.043,.052,0,0),ring(-.012,.09,.03,.04,0,0)]
        grid('leather',rows)
        turn_rows = [[(p[0]*1.07,(p[1]-.062)*1.05+.062,z) for p in rows[0]] for z in (0,.018)]
        grid('rubber',turn_rows,closed=True); s = turn_rows[1]; c0 = V(0,.062,.018)
        with own():
            for a,b in zip(s,s[1:]): face('rubber',(c0,a,b),(V(0,0,1),)*3,((0,0),(a[0],a[1]),(b[0],b[1])))
        for i in range(6): z = .098+.026*i; yy = .066-.010*i if i < 3 else .044; hose('lace',[(-.020,yy-.002,z),(0,yy+.004,z+.008),(.020,yy-.002,z+.016)],.0022,5); hose('lace',[(.020,yy-.002,z),(0,yy+.004,z+.008),(-.020,yy-.002,z+.016)],.0022,5)

def shaving(x, y, z, r=.011, n=16, w=.022):
    a0 = rng.uniform(0,TAU); tw = rng.uniform(-.03,.03); q = rng.uniform(1.0,2.4)
    with fr((x,y,z+r),rx=rng.uniform(60,120),rz=rng.uniform(0,360)):
        P = [[(r*(1+.35*i/n)*cos(a0+TAU*q*i/n),r*(1+.35*i/n)*sin(a0+TAU*q*i/n),(j-.5)*w+tw*i/n) for i in range(n+1)] for j in range(2)]
        grid('shaving',P,two=True)

def log_piece(a, b, r, seed_split=0, g='bark'):
    """Firewood from a to b: round, or a split half / quarter; its ends are the sheet's sawn wood."""
    a,b = Vector(a),Vector(b); d = (b-a).normalized(); u,v = _frame(d); L = (b-a).length; tw = rng.uniform(0,TAU); c = cell(f'end{rng.randrange(2)}',6)
    arc_ = {0: 1., 2: .5, 4: .25}[seed_split]; n = {0: 12, 2: 7, 4: 5}[seed_split]
    out = [(r*(1+.05*sin(3*TAU*i/n*arc_+tw))*cos(TAU*arc_*i/n),r*(1+.05*sin(3*TAU*i/n*arc_+tw))*sin(TAU*arc_*i/n)) for i in range(n+(arc_ < 1))]
    if arc_ < 1: out += [(0,0)]
    ce = V(*(sum(p[i] for p in out)/len(out) for i in (0,1)),0) if arc_ < 1 else V(0,0,0)
    wp = lambda p,o: o+(u*cos(tw)+v*sin(tw))*(p[0]-ce.x)+(v*cos(tw)-u*sin(tw))*(p[1]-ce.y)
    with own():
        for i in range(len(out)):
            p,q = out[i],out[(i+1)%len(out)]; split = arc_ < 1 and i >= n; P = (wp(p,a),wp(q,a),wp(q,b),wp(p,b)); m = (P[1]-P[0]).cross(d); mid = (P[0]+P[1])/2-a
            m = m if m.dot(mid) > 0 else -m
            N = (m,)*4 if split else [wp(t,Vector())+(u*cos(tw)+v*sin(tw))*ce.x+(v*cos(tw)-u*sin(tw))*ce.y for t in (p,q,q,p)]
            w = hypot(q[0]-p[0],q[1]-p[1]); face('split' if split else g,P,N,((0,i*w),(0,i*w+w),(L,i*w+w),(L,i*w)))
    for o,dd in ((a,-d),(b,d)):
        m = wp((ce.x,ce.y),o); U = lambda p: c(.5+.47*p[0]/r,.5+.47*p[1]/r)
        for i in range(len(out)): p,q = out[i],out[(i+1)%len(out)]; face('sheet',(m,wp(p,o),wp(q,o)),(dd,)*3,(U((ce.x,ce.y)),U(p),U(q)))

def nailhead(p, n, r=.0048):
    n = Vector(n).normalized(); u,v = _frame(n); p = Vector(p); h = r*.55
    ring = [(u*cos(TAU*i/6)+v*sin(TAU*i/6)) for i in range(6)]
    for i in range(6): a,b = ring[i],ring[(i+1)%6]; tri('nail',p+a*r,p+b*r,p+n*h,(a+n*.5,b+n*.5,n),uv=[(8+r,4),(8,4+r),(8,4)])

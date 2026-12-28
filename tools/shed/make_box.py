# blender -b -t 4 --python tools/shed/make_box.py
# THE METAL BOX IN THE OLD CABIN (2026-12-25, the owner: "make a metal box inside. we can open it ... a shot is shown from above, we see
# the contents. in this box is a pistol"): an old steel box, its paint worn to rust, and what lies in it. The game moves the
# lid and the two latches and lays the pistol in (levels/city/code/strongbox.cpp), so they are groups of their own:
#   body.*   lid.*  (about HINGE)   latch.*  (about LATCH; both latches turn on one line)   in.*  what lies in it
# Blender: X along the box, Y toward its hinge, Z up from the floor; the game's box faces +z (its latches). Shapes: cabin_kit.py.
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'tools/mesh'),str(ROOT/'tools/shed')]
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/shed/cabin_kit.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
rng = random.Random(77)
HX, HY, H, T = .235, .150, .190, .0022      # half its length, half its depth, the body's height, the sheet
LID = .045                                  # the lid's height
P, R = 'box_paint', 'rusty'

def shell(g, inner, hx, hy, z0, z1, t, r=.018, up=1):
    """A pressed tray: rounded corners, a floor at z0, its rim at z1 rolled outward. up -1: a lid (its floor is its top)."""
    def ring(hx, hy, rr, n=6):
        P_ = []
        for cx,cy,a in ((hx-rr,hy-rr,0),(-hx+rr,hy-rr,90),(-hx+rr,-hy+rr,180),(hx-rr,-hy+rr,270)):
            for i in range(n+1): q = radians(a+90*i/n); P_.append((cx+rr*cos(q),cy+rr*sin(q),cos(q),sin(q)))
        return P_+P_[:1]
    b = .012*up
    prof = [(-.012,z0,0,-up),(-.004,z0+b*.25,-.7,-up*.7),(0,z0+b,1,0),(0,z1-.010*up,1,0),(.0035,z1-.007*up,.7,-.5*up),(.0045,z1-.003*up,1,0),(.0025,z1,.3,up)]
    n = len(ring(hx,hy,r)); L = [0]
    base = ring(hx,hy,r)
    for i in range(1,n): L.append(L[-1]+hypot(base[i][0]-base[i-1][0],base[i][1]-base[i-1][1]))
    def wall(gg, prof, sgn):
        with own():
            for (o0,za,nr0,nz0),(o1,zb,nr1,nz1) in zip(prof,prof[1:]):
                A,B = ring(hx+o0,hy+o0,max(.002,r+o0)),ring(hx+o1,hy+o1,max(.002,r+o1))
                for i in range(n-1):
                    q = [(A[i],za,nr0,nz0),(A[i+1],za,nr0,nz0),(B[i+1],zb,nr1,nz1),(B[i],zb,nr1,nz1)]
                    face(gg,[(p[0],p[1],z) for p,z,_,_ in q],[Vector((p[2]*a*sgn,p[3]*a*sgn,c*sgn)).normalized() for p,_,a,c in q],[(L[i],za),(L[i+1],za),(L[i+1],zb),(L[i],zb)])
    wall(g,prof,1)
    wall(inner,[(.0025,z1,-.3,-up),(-t,z1-.004*up,1,0),(-t,z0+b+t*up,1,0),(-.013,z0+t*up,.6,-.7*up)],-1)
    # the floors, outside (two ribs pressed into them) and inside
    for gg,z,s,o in ((g,z0,-up,-.012),(inner,z0+t*up,up,-.013)):
        nx,ny = 40,16
        rib = lambda x,y: .0028*(-s)*(-1)*max(exp(-((abs(y)-.052)/.007)**2) if abs(x) < hx-.045 else 0,0)
        w,d = hx+o,hy+o
        def Q(i,j):
            x,y = w*(2*i/nx-1),d*(2*j/ny-1); rr = max(.002,r+o); ex,ey = max(0,abs(x)-(w-rr)),max(0,abs(y)-(d-rr)); l = hypot(ex,ey)
            if l > rr: x -= (1 if x > 0 else -1)*(ex-ex*rr/l); y -= (1 if y > 0 else -1)*(ey-ey*rr/l)
            return (x,y,z+rib(x,y))
        rows = [[Q(i,j) for i in range(nx+1)] for j in range(ny+1)]
        with own(): grid(gg,rows if s > 0 else [r_[::-1] for r_ in rows],k=False)

with zone('body'):
    shell(P,'box_in',HX,HY,.006,H,T)
    for sx in (-1,1):                                    # runners under it, a drop handle at each end
        block(R,(sx*.15-.012,-HY+.02,0),(sx*.15+.012,HY-.02,.0065),.002)
        block(R,(min(sx*HX,sx*(HX+.0025)),-.050,.118),(max(sx*HX,sx*(HX+.0025)),.050,.142),.001)
        for y in (-.040,.040): hose(R,[(sx*(HX+.001),y,.130),(sx*(HX+.009),y,.130)],.0055,10)
        hose('iron_old',[(sx*(HX+.007),-.040,.130),(sx*(HX+.012),-.041,.108),(sx*(HX+.015),-.034,.084),(sx*(HX+.0155),0,.080),(sx*(HX+.015),.034,.084),(sx*(HX+.012),.041,.108),(sx*(HX+.007),.040,.130)],.0042,10)
    for x in (-.13,.13):                                 # the latches' catches, the hinges' lower leaves
        block('iron_old',(x-.016,-HY-.0045,.150),(x+.016,-HY,.182),.001)
        block('iron_old',(x-.028,HY,.140),(x+.028,HY+.0025,H-.003),.001)
    for s in (-1,1): hose('iron_old',[(s*.045,HY+.0045,H-.001),(s*.215,HY+.0045,H-.001)],.0040,10)

with zone('lid'):                                        # shut: its rim on the body's
    with fr((0,0,0)):
        shell(P,'box_in',HX+.0005,HY+.0005,H+LID,H+.0010,T,up=-1)
    hose('iron_old',[(-.055,0,H+LID+.001),(-.050,0,H+LID+.014),(-.034,0,H+LID+.019),(.034,0,H+LID+.019),(.050,0,H+LID+.014),(.055,0,H+LID+.001)],.0045,10)
    for x in (-.055,.055): turn_at = fr((x,0,H+LID-.001)); turn_at.__enter__(); turn(R,[(.013,0),(.013,.002),(.007,.004),(0,.004)],16); turn_at.__exit__()
    for x in (-.13,.13):
        block('iron_old',(x-.028,HY,H+.004),(x+.028,HY+.0025,H+.038),.001)
        block('iron_old',(x-.012,-HY-.006,H+.010),(x+.012,-HY,H+.030),.001)
    # a label pasted in its lid, a strip of webbing that stops it
    with fr((-.07,.0,H+LID-.0046),rx=180): paper('card',.095,.119,0,0,4,4,.0006)

with zone('latch'):                                      # about the line y -HY-.008, z H+.022
    for x in (-.13,.13):
        block('brass',(x-.010,-HY-.0115,H-.030),(x+.010,-HY-.0085,H+.026),.001)
        hose('brass',[(x-.012,-HY-.008,H+.022),(x+.012,-HY-.008,H+.022)],.0034,10)
        hose('brass',[(x-.009,-HY-.0115,H-.028),(x,-HY-.0165,H-.034),(x+.009,-HY-.0115,H-.028)],.0022,8)

with zone('in'):
    # An oiled cloth, bunched at the back and one corner thrown over: the pistol lies on it (the game's own model).
    fold = lambda x,y: .0045*sin(17*x+9*y)+.0035*sin(31*y-13*x+1.3)+.0028*sin(46*x+21*y+.6)
    def cloth(i,j,n=54,m=36):
        x,y = -.218+.436*i/n,-.134+.268*j/m
        e = max(0,abs(y)-.095)/.04; f = max(0,abs(x)-.180)/.04
        flat = max(0,1-((x+.045)/.135)**4-((y+.030)/.085)**4)       # (pressed flat where the pistol lies)
        return (x,y,.013+(fold(x,y)+.0095)*(1-.88*min(1,flat*1.6))+.030*e*e*(.6+.4*sin(23*x))+.024*f*f*(.6+.4*sin(19*y)))
    grid('box_cloth',[[cloth(i,j) for i in range(55)] for j in range(37)])
    # a carton of cartridges, its flap up, five of them out; the lids and what they are called are on the cabin's sheet
    with at(.150,.062,.0235,-7):
        block('card_b',(-.044,-.030,0),(.044,.030,.030),.0012)
        with fr((0,0,.0304)): paper('label6',.080,.030,0,0,3,3,.0002)
        with fr((0,.030,.030),rx=62): grid('card_b',[[(-.044+.088*i/4,.028*j/3,.001*sin(3*j)) for i in range(5)] for j in range(4)],two=True)
    def round_(x, y, z, a):
        with fr((x,y,z),ry=90,rz=a):
            turn('brass',[(.0048,0),(.0049,.0008),(.0041,.0014),(.0049,.0022),(.00485,.0185),(.0046,.0192)],16,.8); turn('box_lead',[(.0045,.0188),(.0043,.0225),(.0034,.0262),(.0015,.0288),(0,.0294)],16,.3,caps=False)
    for x,y,a in ((.098,-.012,24),(.118,-.034,-63),(.142,-.004,95),(.082,-.052,151),(.160,-.040,12)): round_(x,y,.0285,a)
    # a spare magazine
    with fr((.158,-.086,.0265),rz=9):
        block('box_steel',(-.055,-.0165,-.0065),(.050,.0165,.0065),.0016); block('box_steel',(-.060,-.019,-.0085),(-.0545,.019,.0085),.0012)
        for i in range(6): turn_ = fr((-.036+.014*i,-.006,.0062)); turn_.__enter__(); turn('dark',[(.0028,0),(.0028,.0006),(0,.0006)],10); turn_.__exit__()
        with fr((.050,0,0),ry=90): turn('brass',[(.0048,-.003),(.0048,.004),(.0035,.010),(0,.012)],14,.4)
    # letters tied with string, a photograph half under the cloth's edge, a watch without a strap
    with fr((-.125,.082,.026),rz=6):
        for i in range(6):
            with fr((rng.uniform(-.003,.003),rng.uniform(-.002,.002),.0032*i),rz=rng.uniform(-3,3)): block('wax',(-.062,-.040,0),(.062,.040,.0026),.0008)
        for a,b in (((-.064,0),(.064,0)),((0,-.042),(0,.042))): hose('rope',[(a[0],a[1],.002),(a[0]*.99,a[1]*.99,.0200),(b[0]*.99,b[1]*.99,.0200),(b[0],b[1],.002)],.0012,6)
        hose('rope',[(0,0,.0205),(.014,.011,.023),(.022,.002,.0212),(.006,-.004,.0212),(0,0,.021)],.0011,6)
    with fr((-.186,.004,.0335),rx=0,ry=2,rz=81): paper('photo',.084,.063,.002,0,6,5,.0008)
    with fr((.045,.092,.0295),rx=5,ry=-4):
        turn('brass',[(.0190,0),(.0215,.002),(.0215,.006),(.0200,.0085),(.0186,.0092)],34,.7); turn('wax',[(.0186,.0080),(0,.0080)],34,caps=False)
        turn('brass',[(.0028,.0),(.0028,.0)],8) if False else hose('brass',[(0,.021,.004),(0,.0265,.004)],.0030,10)
        for a,l in ((35,.0105),(160,.0150)): hose('dark',[(0,0,.0086),(l*sin(radians(a)),l*cos(radians(a)),.0086)],.0005,5)

print(write_mesh(str(ROOT/'levels/city/places/old_shed/box.mesh')),'triangles')
for g in sorted(G, key=lambda g: -len(G[g])): print('  ',g,len(G[g])//3)

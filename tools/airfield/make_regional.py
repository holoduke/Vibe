"""Island regional jet GH-08. Blender background export, +Y forward, Z up.
Run blender -b --python tools/airfield/make_regional.py from the repo root.

What moves on it is a group of its own, by the first four letters of its name; regional.txt beside the mesh says about which line
(a point and a direction, in the game's axes: x right, y up, z back). Who moves them: src/engine/vk_engine/places/charter_draw.cpp.
  jet_ the body   air_ the stairs   cls_ the door
  fll_ flr_ flaps   spl_ spr_ spoilers   all_ alr_ ailerons   elv_ elevator   rud_ rudder   fnl_ fnr_ the fans
  bay_ the wells the main legs come out of (dark; shut while they are up)
  g0u_ g1u_ g2u_ a leg's upper part (nose, left, right: folds up)   g0s_ .. its lower part (slides in it)   g0w_ .. its wheels
"""
from pathlib import Path
src = Path(__file__).with_name('make_airfield.py')
exec(compile(src.read_text(encoding='utf8').split('\nrunway()\n')[0], str(src), 'exec'))

from math import sin, cos, pi
W, R, B, M, D, A, GLAZE, LINER, BLUE = ['jet_g_'+k for k in (
    'white', 'red', 'black', 'chrome', 'steel', 'brushed', 'glass_t', 'conc', 'door')]
H, RAD, FLIGHT = 2.14, 1.105, 5.62
HALF = pi/2
DOWN, UP = -.745, .897
LOW, HIGH = -.092, .515
WINDOWS = [3.95-.73*k for k in range(8,-1,-1)]


def face(mat, vertices, normals):
    """Match the winding to the outside, also on the mirrored side."""
    a,b,c = vertices[:3]
    flip = (b-a).cross(c-a).dot(normals[0]) < 0
    for i in range(1,len(vertices)-1):
        ids = (0,i+1,i) if flip else (0,i,i+1)
        tri(mat, *(vertices[k] for k in ids), [normals[k] for k in ids])


def headroom(p,n):
    # Raise the crown above the glass and ease it back into the nose and tail.
    # Deform both skins and door hardware together. Normals follow the inverse
    # transpose of the local stretch so the lacquer keeps smooth reflections.
    if p.z <= 2.64 or p.y <= -5.4 or p.y >= 7.4 or abs(p.x) > 1.15:
        return p,n
    def ramp(x,a,b):
        u=max(0.,min(1.,(x-a)/(b-a)))
        return u*u*(3-2*u), 6*u*(1-u)/(b-a)
    w,dy = ramp(p.y,-5.4,-3.) if p.y<0 else ramp(p.y,7.4,5.62)
    rise,dz = ramp(p.z,2.64,2.868)
    h=.525
    nz=n.z/(1+h*w*dz)
    return Vector((p.x,p.y,p.z+h*w*rise)),Vector((n.x,n.y-nz*h*dy*rise,nz)).normalized()


class whole:
    """What is built inside keeps its own shape where headroom() below stretches the crown: it only rises, as much as height z does."""
    def __init__(self,z): self.z = z
    def __enter__(self): self.had = {k:len(v) for k,v in G.items()}
    def __exit__(self,*_):
        up = headroom(Vector((0,0,self.z)),Vector((0,0,1)))[0].z-self.z
        for k,v in G.items():
            for i in range(self.had.get(k,0),len(v)):
                p,n,uv = v[i]; lo,hi = p.z-.6,p.z+up
                for _ in range(40):
                    m = .5*(lo+hi)
                    if headroom(Vector((0,0,m)),n)[0].z < p.z+up: lo = m
                    else: hi = m
                z = .5*(lo+hi); d = headroom(Vector((0,0,z+.0005)),n)[0].z-headroom(Vector((0,0,z-.0005)),n)[0].z
                v[i] = (Vector((p.x,p.y,z)),Vector((n.x,n.y,n.z*d/.001)).normalized(),uv)


def patch(mat, surface, u0, u1, v0, v1, nu, nv):
    prev = None
    for i in range(nu+1):
        row = [surface(u0+(u1-u0)*i/nu, v0+(v1-v0)*k/nv) for k in range(nv+1)]
        if prev:
            for j in range(nv):
                pts,ns = zip(prev[j],row[j],row[j+1],prev[j+1])
                face(mat,pts,ns)
        prev = row


def barrel(s, y, a, depth=0):
    n = Vector((s*cos(a),0,sin(a)))
    return Vector((0,y,H)) + n*(RAD+depth), n


def bow(s, u, a, depth=0):
    # A horizontal ellipse per waterline. Steeper above the radome,
    # tangent to the circular pressure cabin at u = 0.
    c, t = cos(a), sin(a)
    length = 2.22 - .95*t
    p = Vector((s*RAD*c*cos(u), FLIGHT+length*c*sin(u), H+RAD*t))
    tangent = Vector((-s*RAD*sin(u),length*cos(u),0))
    up = Vector((-s*RAD*t*cos(u),-(.95*c*c+length*t)*sin(u),RAD*c))
    n = (s*tangent.cross(up)).normalized()
    return p+n*depth,n


def frame(surface, u0,u1,v0,v1, layers, power, pane, n=8, lining=None):
    """A rectangular piece of skin blends into concentric rounded profiles.
    Each profile describes half extents and radial offset from the skin.
    The skin ends here. There is no white wall behind the glazing.
    """
    square = []
    for side in range(4):
        for i in range(n):
            x = 2*i/n-1
            square.append(((x,-1),(1,x),(-x,1),(-1,-x))[side])
    def ring(w,h,offset,square_edge=False):
        result = []
        for x,y in square:
            r = 1. if square_edge else (abs(x)**power+abs(y)**power)**(-1/power)
            result.append(surface((u0+u1)/2+w*x*r,(v0+v1)/2+h*y*r,offset))
        return result

    def join(mat, outer, inner, bevel):
        if bevel:
            # Smooth around the rim, keeping the crease across each material.
            band = []
            for i,(p,n) in enumerate(outer):
                tangent = outer[(i+1)%len(outer)][0] - outer[i-1][0]
                normal = tangent.cross(inner[i][0]-p).normalized()
                band.append(-normal if normal.dot(n) < 0 else normal)
        for i in range(len(outer)):
            points, ns = zip(outer[i-1],outer[i],inner[i],inner[i-1])
            if bevel:
                ns = (band[i-1],band[i],band[i],band[i-1])
            face(mat,points,ns)

    prev = ring((u1-u0)/2,(v1-v0)/2,0,True)
    rim = None
    for mat,w,h,depth in layers:
        cur = ring(w,h,depth)
        join(mat,prev,cur,mat != W)
        if pane and mat == B: rim = (cur,w,h,depth)
        prev = cur
    if lining:
        back = ring((u1-u0)/2,(v1-v0)/2,-.114,True)
        join(lining, [(p,-n) for p,n in prev], [(p,-n) for p,n in back], False)
    if pane:
        prev,w,h,depth = rim
        for t in (.68,.35):
            cur = ring(w*t,h*t,depth+.003*(1-t*t))
            join(pane,prev,cur,False)
            prev = cur
        p,n0 = surface((u0+u1)*.5,(v0+v1)*.5,depth+.003)
        for i in range(len(prev)):
            (p0,n1),(p1,n2) = prev[i-1],prev[i]
            face(pane,(p,p0,p1),(n0,n1,n2))


def cockpit(s):
    # A swept centre post and two raked mullions on each side.
    def nose(u,a,d=0):
        v = (a-.12)/.65
        phi = u + .109*sin(2*u)*(v-.5)*max(0.,1.-max(0.,abs(v-.5)-.5)*2.)
        lift = .051*sin(u)*max(0.,1.-abs(a-.13)*1.6)
        return bow(s,phi,a+lift,d)
    divs = [0,.391,.914,HALF]
    def inner(u,v):
        p,normal = nose(u,v,-.114)
        return p,-normal
    for l,r in zip(divs,divs[1:]):
        for a,b,n in ((-HALF,DOWN,10),(DOWN,.115,12),(.77,UP,2),(UP,HALF,9)):
            patch(W,nose,l,r,a,b,10,n)
            patch(BLUE,inner,l,r,a,b,5,n)
        w,h = (r-l)*.5,.3275
        frame(nose,l,r,.115,.77,[
            (W,w-.010,h-.014,0),
            (D,w-.018,h-.023,.004),
            (A,w-.025,h-.031,.009),
            (B,w-.041,h-.054,-.004),
            (BLUE,w-.045,h-.061,-.052)], 6,GLAZE,10,BLUE)

    # Parked blades lie on the lower edge of the two main windscreens.
    def point(u,a,d): return nose(u,a,d)[0]
    cyl(D,point(1.40,.061,.012),point(1.40,.061,.054),.027,12)
    cyl(D,point(1.40,.061,.054),point(1.218,.191,.033),.009,8)
    for k in range(9):
        u = 1.025 + k*.051
        cyl(B,point(u,.181,.027),point(u+.051,.181,.027),.009,7,False)
    # Radome joint and two pressure probes.
    for i in range(14):
        a,b = -.88 + .092*i, -.88 + .092*(i+1)
        def joint(t): return point(1.006+.087*cos(t*3),t,.002)
        cyl(LINER,joint(a),joint(b),.005,6,False)
    p = point(.54,-.216,.025)
    cyl(A,p,p+Vector((s*.092,.105,-.026)),.029,12,r1=.014)
    cyl(M,p+Vector((s*.092,.105,-.026)),p+Vector((s*.092,.295,-.026)),.012,10,r1=.008)


def cushion(mat, cx, cy, cz, width, depth, height):
    # Rounded backrest with a rolled edge and a slight aft rake.
    def upholstery(t,a):
        def arc(v): return math.copysign(abs(v)**.47,v)
        x,z = arc(cos(a)),arc(sin(a))
        pos = Vector((cx+x*(width-.022*(1-cos(t))),cy+depth*sin(t)-.084*height*z,
                      cz+z*(height-.022*(1-cos(t)))))
        n = Vector((x**3/width,0,z**3/height)).normalized()*cos(t)
        n.y = sin(t)
        n.z += n.y*.084
        return pos,n.normalized()
    patch(mat,upholstery,-HALF,HALF,0,TAU,4,12)
    for t in (-HALF,HALF):
        ring = [upholstery(t,i*TAU/12) for i in range(12)]
        pts,ns = zip(*ring)
        face(mat,pts,ns)


def cabin(s):
    def shell(y,a,d=0): return barrel(s,y,a,d)
    for y in WINDOWS:
        frame(shell,y-.365,y+.365,LOW,HIGH,[
            (W,.221,.252,0),
            (LINER,.214,.245,-.003),
            (A,.199,.23,.004),
            (M,.194,.225,.002),
            (B,.177,.208,-.008),
            (BLUE,.167,.198,-.059),
            (LINER,.19,.218,-.10)], 2.65,GLAZE,12,BLUE)
    start,end = WINDOWS[0]-.365,WINDOWS[-1]+.365
    patch(W,shell,-3,start,LOW,HIGH,1,12)
    patch(W,shell,end,4.38,LOW,HIGH,1,12)
    for a,b,n in ((-HALF,DOWN,12),(DOWN,-.383,6),(-.383,-.362,1),(-.362,-.315,1),
                  (-.315,-.237,2),(-.237,LOW,3),(HIGH,UP,6),(UP,HALF,11)):
        patch(R if a in (-.383,-.315) else BLUE if a==-.362 else W,
              shell,-3,4.38 if DOWN <= a < UP else FLIGHT,a,b,1,n)
    # A full-height boarding aperture. The closed leaf and the airstair
    # are mutually exclusive in airfield_jet_instances.
    if s > 0:
        frame(shell,4.38,FLIGHT,DOWN,UP,[
            (W,.535,.814,0),(D,.526,.804,-.004),(A,.511,.79,.002),
            (B,.493,.762,-.007),(LINER,.483,.749,-.115)],10,None,16)
        def closed(y,a): return shell(y,a,-.014)
        for a,b,mat in ((-.709,-.383,'white'),(-.383,-.362,'red'),(-.362,-.315,'door'),
                        (-.315,-.237,'red'),(-.237,.855,'white')):
            patch('cls_g_'+mat,closed,4.49,5.51,a,b,1,max(1,round((b-a)*20)))
        box('cls_g_steel',(1.079,4.67,2.035),(1.098,4.92,2.118))
        cyl('cls_g_chrome',(1.104,4.71,2.078),(1.104,4.885,2.078),.019,10)
    else:
        # The cheatline turns up and narrows to a point under the cockpit.
        for a,b,mat in ((DOWN,-.383,W),(-.383,-.362,R),(-.362,-.315,BLUE),(-.315,-.237,R),(-.237,UP,W)):
            def paint(y,v):
                t = (y-4.38)/(FLIGHT-4.38)
                def edge(q):
                    if q in (DOWN,UP): return q
                    return -.31+.099*t*t+(q+.31)*(1-.996*t*t)
                return shell(y,edge(a)*(1-v)+edge(b)*v)
            patch(mat,paint,4.38,FLIGHT,0,1,8,max(1,round((b-a)*16)))
    # The return of each window meets the inner skin here. Inward normals
    # keep the opposite wall visible through the glass and the open door.
    def lining(y,v):
        p,n = shell(y,v,-.114)
        return p,-n
    for a,b in ((-.8,LOW),(HIGH,HALF)):
        patch(LINER if a==HIGH else BLUE,lining,-2.67,4.38,a,b,1,12)
    for a,b in ((-2.67,start),(end,4.38)):
        patch(BLUE,lining,a,b,LOW,HIGH,1,12)
    if s < 0:
        patch('jet_d85.g_table',lining,4.38,5.61,-.8,HALF,1,28)
        box(BLUE,(-.704,4.47,1.44),(-.611,5.50,2.75))
        box('jet_d85.g_table',(-.612,4.5,1.49),(-.59,5.47,2.71))
        box(D,(-.59,4.54,2.27),(-.576,5.43,2.54))
        # A service counter across from the entry guides visitors into the aisle.
        box(BLUE,(-.598,4.47,1.447),(-.38,5.5,2.04))
        box(A,(-.602,4.47,2.04),(-.362,5.5,2.065))
        for y in (4.5,4.99):
            box('jet_d85.g_table',(-.38,y,1.473),(-.37,y+.475,2.02))
            cyl(D,(-.362,y+.16,1.96),(-.362,y+.31,1.96),.009,8)
        cyl(A,(-.545,4.55,2.12),(-.545,5.42,2.12),.019,10)
        for y in (4.55,5.42):
            cyl(A,(-.59,y,2.12),(-.545,y,2.12),.018,10)
        cyl('jet_d85.g_lcd',(-.548,4.52,2.762),(-.548,5.45,2.762),.019,10)
    for i,y in enumerate(WINDOWS):
        # Fabric shades, partly lowered by some who sit there (Regional::cabin_seat); the free seats have their view.
        stop = (.4,.4,.305,.4,.391,.4,.235,.4,.34)[i] if ((8-i)//2)%2==(0 if s>0 else 1) else .4
        if stop < .39:
            patch('jet_d85.g_table',lambda t,a:shell(t,a,-.032),y-.185,y+.185,stop,.443,1,6)
            cyl(LINER,shell(y-.181,stop,-.032)[0],shell(y+.181,stop,-.032)[0],.009,6)
        # Window seats, clear central aisle. Keep the top and the pitch in
        # sync with Regional::cabin, with foot room underneath each pan.
        cx,cy = s*.606,y-.242
        cloth='jet_d85.g_table'
        box(D,(cx-.115,cy+.014,1.445),(cx+.115,cy+.183,1.763))
        box(A,(cx-.184,cy-.025,1.752),(cx+.184,cy+.39,1.785))
        cushion(BLUE,cx,cy,2.111,.201,.056,.29)
        cushion(cloth,cx,cy-.026,2.427,.161,.071,.104)
        # Round leading edge, inset lumbar pad and bright piping.
        box(BLUE,(cx-.196,cy-.03,1.785),(cx+.196,cy+.355,1.906))
        cyl(BLUE,(cx-.196,cy+.355,1.844),(cx+.196,cy+.355,1.844),.062,12)
        cushion(BLUE,cx,cy+.051,2.06,.143,.024,.131)
        for hand in (-1,1):
            edge=cx+.189*hand
            cyl(A,(edge,cy+.015,1.84),(edge,cy+.067,2.045),.017,8)
            cyl(D,(edge,cy+.035,2.045),(edge,cy+.339,2.045),.026,10)
            cyl(LINER,(edge,cy+.035,2.064),(edge,cy+.339,2.064),.011,8)
        box(D,(cx-.151,cy-.079,1.974),(cx+.151,cy-.052,2.192))
        box(cloth,(cx-.139,cy-.088,1.984),(cx+.139,cy-.078,2.177))
        box(A,(cx-.039,cy-.099,2.151),(cx+.039,cy-.084,2.181))
        # A continuous overhead spine carries the individual bin doors
        # and the reading lights, air outlets and call buttons underneath.
        x=s*.502
        box(LINER,(x-.111,y-.35,2.786),(x+.111,y+.35,2.811))
        with whole(2.786):
            for dy,mat,r in ((-.216,D,.054),(-.066,'jet_d85.g_lcd',.028),(.028,BLUE,.016)):
                cyl(A,(x,y+dy,2.780),(x,y+dy,2.787),r+.008,12)
                cyl(mat,(x,y+dy,2.778),(x,y+dy,2.781),r,12)
        box(cloth,(s*.368,y-.353,2.82),(s*.39,y+.353,3.019))
        with whole(2.85):
            box(D,(s*.364,y-.069,2.833),(s*.369,y+.069,2.863))
            cyl(A,(s*.361,y-.057,2.852),(s*.361,y+.057,2.852),.006,8)
    box(BLUE,(s*.383,-2.61,2.8),(s*.62,4.35,2.90))
    box(BLUE,(s*.383,-2.61,2.89),(s*.49,4.35,3.025))
    with whole(2.8):
        cyl('jet_d85.g_lcd',(s*.383,-2.61,2.8),(s*.383,4.35,2.8),.009,8)
        cyl(A,(s*.62,-2.61,2.8),(s*.62,4.35,2.8),.016,8)
    cockpit(s)


for s in (-1,1):
    cabin(s)

# Floor, aft bulkhead, cockpit partition, flight deck, seats and instrument glare shield.
box(BLUE,(-.796,-2.67,1.39),(.796,5.62,1.447))
# A graphite runner, brushed sill and illuminated escape path down both edges.
box(D,(-.369,-2.64,1.447),(.369,4.45,1.451))
for x in (-.35,.35):
    box(A,(x-.013,-2.63,1.451),(x+.013,4.45,1.454))
    for station in WINDOWS:
        box('jet_d85.g_lcd',(x-.007,station-.061,1.454),(x+.007,station+.061,1.456))
for station in (-2.67,5.59):
    cyl(BLUE,(0,station,H),(0,station+.033,H),1.05,42)
# The projecting flight deck door lines up the approach to the stair rail.
box(BLUE,(-.41,5.397,1.447),(.44,5.59,2.838))
box(LINER,(-.345,5.388,1.47),(.377,5.397,2.785))
box(D,(-.149,5.38,2.626),(.188,5.388,2.729))
cyl(A,(.197,5.358,2.297),(.327,5.358,2.297),.016,10)
box(D,(-.73,6.11,2.026),(.73,6.76,2.234))
for s in (-1,1):
    box(B,(.17*s,5.84,1.78),(.656*s,6.017,2.53))
    ball(D,(.415*s,5.945,2.562),.16,1.14,.91,14,8)
    cyl(D,(.49*s,6.49,2.238),(.49*s,6.49,2.31),.117,16)

# Longitudinal loft with smooth normals through the varying radius and centre.
# Each profile entry is (station, radius, height, finish up to the next station).
def loft(cx, rows, segments=48, close=False):
    rings = []
    for i,(y,r,h,mat) in enumerate(rows):
        before = rows[max(0,i-1)]
        after = rows[min(len(rows)-1,i+1)]
        dy,dr,dh = (after[k]-before[k] for k in range(3))
        ring = []
        for j in range(segments):
            c,t = cos(TAU*j/segments),sin(TAU*j/segments)
            p = Vector((cx+r*c,y,h+r*t))
            n = Vector((dy*c,-dr-dh*t,dy*t)).normalized()
            ring.append((p,n))
        if rings:
            prev = rings[-1]
            for k in range(segments):
                pts,ns = zip(prev[k-1],ring[k-1],ring[k],prev[k])
                face(rows[i-1][3],pts,ns)
        rings.append(ring)
    if close:
        for i,k in ((0,-1),(-1,1)):
            y,r,h,mat = rows[i]
            pole = Vector((cx,y,h))
            for j in range(segments):
                face(mat,(pole,rings[i][j-1][0],rings[i][j][0]),[Vector((0,k,0))]*3)


loft(0,[(-8.08,.087,2.88,D),(-8.01,.108,2.88,A),(-7.85,.158,2.87,W),
        (-7.35,.299,2.799,W),(-6.43,.524,2.612,W),(-5.4,.777,2.413,W),
        (-4.65,.939,2.264,W),(-3.85,1.05,2.172,W),(-3.35,1.096,2.144,W),(-3.,RAD,H,W)],80)
cyl(B,(0,-8.085,2.88),(0,-8.08,2.88),.083,24)
# Two thin swept aerials.
for y,ht in ((-1.88,.21),(2.21,.134)):
    for s in (-1,1):
        quad2(W,(s*.016,y,3.239),(s*.016,y+.20,3.239),(s*.006,y+.01,3.245+ht),(s*.006,y-.069,3.245+ht))
    cyl(W,(0,y+.2,3.239),(0,y+.01,3.245+ht),.016,10,r1=.006)
ball('jet_g_neon_r',(0,-.612,3.241),.063,1.,.72,16,6)

# Symmetric aerofoil sections from a rounded leading edge to a thin trailing edge.
def foil(s,rows,mat,segments=32):
    def pt(i,a):
        x,y,z,chord,thickness = rows[i]
        t = .5-.5*cos(a)
        return Vector((s*x,y+chord*(.45-t),z+thickness*sin(a)*(1.-.52*t)+.018*chord*t*(1-t)))
    prev = None
    for i in range(len(rows)):
        ring = []
        for k in range(segments):
            a = k*TAU/segments
            span = pt(min(i+1,len(rows)-1),a)-pt(max(i-1,0),a)
            tangent = pt(i,a+.001)-pt(i,a-.001)
            ring.append((pt(i,a),(s*tangent.cross(span)).normalized()))
        if prev:
            for j in range(segments):
                pts,ns = zip(prev[j-1],prev[j],ring[j],ring[j-1])
                face(A if j in (0,1,2,segments-1) and mat==W else mat,pts,ns)
        prev = ring
    for k in range(1,segments-1):
        face(mat,(prev[0][0],prev[k][0],prev[k+1][0]),[Vector((s,0,0))]*3)


LINES = {}
def line(group,at,along):
    LINES[group] = (Vector(at),Vector(along).normalized())


def turbofan(s):
    x,z = 1.65*s,2.54
    # Tapered pylon, separate nacelle panels and a rolled inlet with a dark return.
    foil(s,[(.62,-4.41,2.36,1.46,.136),(1.54,-4.68,2.56,1.1,.084)],W,20)
    loft(x,[(-6.18,.276,z,D),(-6.11,.316,z,A),(-5.94,.37,z,D),(-5.867,.389,z,A),
            (-5.85,.401,z,R),(-5.64,.494,z,R),(-5.23,.588,z,R),(-4.99,.611,z,D),
            (-4.98,.612,z,R),(-4.72,.623,z,R),(-3.94,.626,z,D),(-3.93,.626,z,R),
            (-3.595,.615,z,A),(-3.54,.612,z,M),(-3.418,.601,z,M),(-3.337,.583,z,M),
            (-3.307,.565,z,M),(-3.3,.541,z,M),(-3.32,.52,z,A),(-3.394,.507,z,D),
            (-3.485,.505,z,D),(-3.64,.496,z,B)],56)
    cyl(B,(x,-3.69,z),(x,-3.655,z),.502,52)
    # Twisted fan blades with swept tips. Leave actual dark gaps between blades.
    fan = 'fnr' if s>0 else 'fnl'
    line(fan,(x,-3.5,z),(0,-1,0))
    for k in range(23):
        angle = TAU*k/23
        def blade(t,b):
            r = .108+t*.385
            q = angle+.35*t*t+.227*b
            return (x+r*cos(q),-3.501-.079*b-.017*t,z+r*sin(q))
        for j in range(4):
            t,u = j/4,(j+1)/4
            quad2(fan+'_g_roof',blade(t,0),blade(u,0),blade(u,1),blade(t,1))
            quad2(fan+'_g_brushed',blade(t,0),blade(u,0),blade(u,.072),blade(t,.072))
    black = fan+'_g_black'
    loft(x,[(-3.62,.144,z,fan+'_g_steel'),(-3.48,.142,z,black),(-3.39,.116,z,black),
            (-3.32,.078,z,black),(-3.285,.026,z,black),(-3.28,.001,z,black)],28)
    # (a white comma on the spinner: one sees it turn)
    for k in range(9):
        a,b = .5*k,.5*(k+1); at = lambda q,r: (x+r*cos(q),-3.372+.34*(.1-r)+.012,z+r*sin(q))
        quad2(fan+'_g_white',at(a,.104-.009*k),at(b,.095-.009*k),at(b,.081-.009*k),at(a,.088-.009*k))
    cyl(B,(x,-6.192,z),(x,-6.182,z),.269,36)
    cyl(D,(x,-6.185,z),(x,-6.33,z),.183,28,r1=.043)
    text(W,'GH-08',.245,(s*2.282,-4.36,2.511),'E' if s>0 else 'W',depth=.002)
    for k in range(3):
        cyl(D,(s*2.266,-4.84+.19*k,2.408),(s*2.269,-4.75+.19*k,2.408),.009,7)


def undercarriage(x,y,r):
    # The upper part folds up (the mains to the middle, the nose leg forward), the chrome piston slides in it with the axle on its end.
    g = 'g%d'%(0 if not x else 1 if x<0 else 2)
    steel,bright,rubber,alloy = (g+q for q in ('u_g_steel','s_g_chrome','w_g_black','u_g_brushed'))
    line(g+'u',(x,y,1.40),(0,1,0) if x else (1,0,0)); line(g+'s',(x,y,r),(0,0,1)); line(g+'w',(x,y,r),(1,0,0))
    cyl(g+'s_g_steel',(x,y,r-.05),(x,y,r+.10),.068,16)
    cyl(bright,(x,y,r+.05),(x,y,1.02),.066,18)
    cyl(steel,(x,y,.76),(x,y,1.40),.094,20)
    cyl(alloy,(x,y,.745),(x,y,.80),.109,20)
    cyl(alloy,(x,y,1.30),(x,y,1.345),.112,20)
    if x: cyl(steel,(x,y,.98),(x*.72,y+.02,1.36),.036,12); cyl(steel,(x,y-.33,1.40),(x,y+.33,1.40),.062,14)      # (its side stay; what it folds about)
    else: cyl(steel,(x,y,.98),(x,y-.52,1.38),.034,12); cyl(steel,(-.24,y,1.40),(.24,y,1.40),.052,14)
    # The scissors that keep the axle straight: one half on each part.
    cyl(steel,(x,y-.09,.80),(x,y-.21,.67),.020,10); cyl(g+'s_g_steel',(x,y-.05,r+.09),(x,y-.21,.645),.020,10)
    cyl(g+'s_g_brushed',(x-.045,y-.21,.657),(x+.045,y-.21,.657),.026,10)
    cyl(g+'s_g_black',(x+.055,y-.04,r+.12),(x+.07,y-.09,.74),.010,8)                                       # (a brake line)
    bright,steel,alloy = (g+'w'+q for q in ('_g_chrome','_g_steel','_g_brushed'))
    width = .17 if x else .127
    for d in (-1,1):
        # Rounded tyre shoulders, separate hub, flange and recessed hub bolts.
        def axle(a): return (x+d*(.058+width*a),y,r)
        for t,u,a,b in ((0,.12,.87,.976),(.12,.26,.976,1),(.26,.73,1,1),(.73,.88,1,.976),(.88,1,.976,.86)):
            cyl(rubber,axle(t),axle(u),r*a,28,False,r*b)
        cyl(rubber,axle(0),axle(1),r*.86,28)
        cyl(bright,axle(.994),axle(1.038),r*.61,26)
        cyl(steel,axle(1.027),axle(1.045),r*.493,26)
        cyl(alloy,axle(1.036),axle(1.091),r*.28,24,r1=r*.24)
        for k in range(8):
            q = TAU*k/8
            shift = Vector((0,.395*r*cos(q),.395*r*sin(q)))
            cyl(bright,Vector(axle(1.04))+shift,Vector(axle(1.087))+shift,r*.066,6)
    cyl(g+'s_g_steel',(x-(.058+width*.5),y,r),(x+(.058+width*.5),y,r),.034,14)
    if x:
        # The leg's own door, outside of it: it closes the wing when the leg is up.
        box(g+'u_g_white',(x*1.066,y-.24,.72),(x*1.082,y+.27,1.395))
        box(g+'u_g_steel',(x*1.03,y-.03,.86),(x*1.066,y+.03,.92))
    else:
        for d in (-1,1):
            box(g+'u_g_white',(.155*d,y-.273,.806),(.183*d,y+.26,1.167))
            box(g+'u_g_steel',(.09*d,y-.02,.95),(.157*d,y+.02,.99))
            cyl(g+'u_g_steel',(.143*d,y+.15,1.02),(.143*d,y+.264,1.02),.062,16)
            cyl(g+'u_g_light',(.143*d,y+.264,1.02),(.143*d,y+.287,1.02),.055,16)


def section(rows,x):
    """A wing's row at a place between two of them."""
    for a,b in zip(rows,rows[1:]):
        if x <= b[0]: return tuple(p+(q-p)*(x-a[0])/(b[0]-a[0]) for p,q in zip(a,b))
    return rows[-1]


def aero(row,t,side):
    """A point of an aerofoil's skin: t from the nose to the tail, side 1 on top, -1 below."""
    x,y,z,chord,thickness = row
    return Vector((x,y+chord*(.45-t),z+side*thickness*2*(max(t*(1-t),0))**.5*(1.-.52*t)+.018*chord*t*(1-t)))


def wing(s,rows,mat,cuts,segments=40):
    """A foil whose tail is cut away over some of its length (from, to, t): there is a wall there, dark, and what moves stands behind it."""
    xs = sorted({r[0] for r in rows}|{x for c in cuts for x in c[:2]})
    for a,b in zip(xs,xs[1:]):
        cut = next((c[2] for c in cuts if c[0]<=a+1e-6 and b<=c[1]+1e-6),None)
        ends = [section(rows,a),section(rows,b)]
        if cut is None:
            foil(s,ends,mat,segments)
            continue
        m = segments//2; prev = None
        for i in range(2):
            ring = []
            for k in range(2*m+1):      # from the wall below, round the nose, to the wall on top
                w = k/m-1; t = cut*(1-cos(HALF*abs(w)))
                p = lambda t,side: Vector((s,1,1))*0+Vector((s*aero(ends[i],t,side).x,*aero(ends[i],t,side)[1:]))
                side = 1 if w>=0 else -1; q = p(t,side); e = .002
                along = (p(t+e,side)-p(max(t-e,0),side))*side if t>e else Vector((0,0,1))
                span = Vector((s*(ends[1][0]-ends[0][0]),*(aero(ends[1],t,side)-aero(ends[0],t,side))[1:]))
                n = along.cross(span); n = n if n.dot(q-p(.4,1)*.5-p(.4,-1)*.5)>0 else -n
                ring.append((q,n.normalized()))
            if prev:
                for j in range(2*m):
                    pts,ns = zip(prev[j],prev[j+1],ring[j+1],ring[j]); mid = abs((j+.5)/m-1)
                    face(A if mid<.12 and mat==W else mat,pts,ns)
                face(D,(prev[0][0],prev[-1][0],ring[-1][0],ring[0][0]),[Vector((0,-1,0))]*4)
            prev = ring


def movable(s,rows,x0,x1,cut,mat,group,down=0.,gap=.012,segments=22):
    """What stands behind such a wall: the tail of the foil with a round nose of its own. It turns about a line just behind that nose."""
    xs = [x0+gap]+[r[0] for r in rows if x0+gap<r[0]<x1-gap]+[x1-gap]; prev = None; rings = []
    for x in xs:
        row = section(rows,x); ring = []
        for k in range(segments):
            a = TAU*k/segments; u = .5-.5*cos(a); t = cut+.006+(1-cut-.006)*u; side = 1 if a<=pi else -1
            nose = min(1.,(u/.16))**.5 if u<.16 else 1.
            top,low = aero(row,t,1),aero(row,t,-1); mid = (top+low)/2
            ring.append(mid+((top if side>0 else low)-mid)*nose*.985)
        rings.append(ring)
    for i,ring in enumerate(rings):
        out = []
        for k,p in enumerate(ring):
            tangent = ring[(k+1)%segments]-ring[k-1]; span = rings[min(i+1,len(rings)-1)][k]-rings[max(i-1,0)][k]
            n = tangent.cross(span); c = sum(ring,Vector())/segments; n = n if n.dot(p-c)>0 else -n
            out.append((Vector((s*p.x,p.y,p.z)),Vector((s*n.x,n.y,n.z)).normalized()))
        if prev:
            for j in range(segments):
                pts,ns = zip(prev[j-1],prev[j],out[j],out[j-1]); face(mat,pts,ns)
        prev = out
        if i in (0,len(rings)-1):
            for k in range(1,segments-1): face(mat,(out[0][0],out[k][0],out[k+1][0]),[Vector((s*(1 if i else -1),0,0))]*3)
    a,b = (aero(section(rows,x),cut+.07*(1-cut)/.27,-1)+Vector((0,0,-down)) for x in (x0,x1))
    line(group,(s*a.x,a.y,a.z),(s*(b.x-a.x),b.y-a.y,b.z-a.z) if s>0 else (-s*(b.x-a.x),a.y-b.y,a.z-b.z))      # (always to the right: one turn, one sense)


WINGS = [(.38,-1.47,1.448,4.23,.24),(1.18,-1.69,1.456,3.5,.205),(3.16,-2.16,1.503,2.61,.156),(6.13,-3.005,1.777,1.54,.101),(7.94,-3.59,1.968,.989,.062)]
TAIL = [(0,-7.305,5.451,1.994,.128),(1.64,-7.737,5.531,1.265,.08),(2.975,-8.057,5.623,.739,.042),(3.054,-8.07,5.626,.645,.029)]
for s in (-1,1):
    lr = 'r' if s>0 else 'l'
    wing(s,WINGS,W,[(1.40,5.05,.74),(5.20,7.62,.74)])
    movable(s,WINGS,1.40,5.05,.74,'fl'+lr+'_g_white','fl'+lr,.05)
    movable(s,WINGS,5.20,7.62,.74,'al'+lr+'_g_white','al'+lr)
    # Three fairings under the flap: its tracks.
    for x in (1.9,3.3,4.7):
        r = section(WINGS,x); at = aero(r,.72,-1)
        ball(W,(s*x,at.y,at.z-.035),.075,1.,.95,12,8); cyl(W,(s*x,at.y+.42,at.z+.012),(s*x,at.y,at.z-.035),.03,12,r1=.072); cyl(W,(s*x,at.y,at.z-.035),(s*x,at.y-.62,at.z-.012),.072,12,r1=.012)
    # Two spoiler plates on top, before the flap; they stand up from their front edge.
    P = 'sp'+lr
    for x0,x1 in ((1.95,3.18),(3.24,4.6)):
        a,b = section(WINGS,x0),section(WINGS,x1); lift = Vector((0,0,.006)); q = [aero(a,.56,1)+lift,aero(b,.56,1)+lift,aero(b,.725,1)+lift,aero(a,.725,1)+lift]
        q = [Vector((s*p.x,p.y,p.z)) for p in q]; low = [p-Vector((0,0,.012)) for p in q]; n = (q[1]-q[0]).cross(q[2]-q[0]); n = (n if n.z>0 else -n).normalized()
        face(P+'_g_white',q,[n]*4); face(P+'_g_red',low,[-n]*4)
        for i in range(4):
            j = (i+1)%4; m = (q[i]+q[j])/2-sum(q,Vector())/4; face(P+'_g_steel',(q[i],q[j],low[j],low[i]),[m.normalized()]*4)
        face(D,[p-Vector((0,0,.0135)) for p in q],[n]*4)      # (what is under it)
    a,b = (aero(section(WINGS,x),.56,1) for x in (1.95,4.6)); line(P,(s*a.x,a.y,a.z),(b.x-a.x,s*(b.y-a.y),s*(b.z-a.z)))
    # The leg's bay under the wing, dark, seen while the leg is down.
    box('bay_g_black',(s*1.02,-2.02,1.262),(s*1.80,-1.42,1.272))
    foil(s,[(7.94,-3.59,1.968,.989,.062),(8.10,-3.67,2.024,.94,.06),
            (8.22,-3.764,2.191,.824,.058),(8.49,-4.169,2.989,.417,.027),
            (8.5,-4.193,3.016,.356,.019)],R,40)
    ball('jet_g_neon_r' if s<0 else 'jet_g_neon_g',(s*8.071,-3.228,2.015),.052,1.2,.72,14,7)
    wing(s,TAIL,W,[(.24,2.86,.68)],32)
    movable(s,TAIL,.24,2.86,.68,'elv_g_white','elv')
    # Fin with a rounded leading edge, tapered trailing edge and inset rudder line.
    def fin(v,a):
        c = 3.78-2.46*v
        y = -4.25-2.471*v-c*(.5-.5*cos(a))
        return Vector((s*(.154-.089*v)*sin(a)*(1.+.45*cos(a)),y,2.68+2.823*v))
    def skin(t,a):
        n = (fin(t+.001,a)-fin(t-.001,a)).cross(fin(t,a+.001)-fin(t,a-.001))
        return fin(t,a),s*n.normalized()
    for j in range(20):
        u,v = pi*j/20,pi*(j+1)/20
        for lo,hi,mat in ((0,.66,R),(.66,.698,W),(.698,.722,R),(.722,.786,W),(.786,1,R)):
            # (behind the gap: the rudder)
            if j == 14:
                patch(D,skin,lo,hi,u,u+.012,1,1)
            patch(mat.replace('jet_','rud_') if j>=14 else mat,skin,lo,hi,u+.012 if j==14 else u,v,1,1)
    turbofan(s)
    undercarriage(s*1.87,-1.72,.34)
undercarriage(0,5.39,.225)
# The rudder's line, and the walls either side of the gap before it.
def spine(v,a=14/20*pi+.012):
    c = 3.78-2.46*v
    return Vector((0,-4.25-2.471*v-c*(.5-.5*cos(a)),2.68+2.823*v)),(.154-.089*v)*sin(a)*(1.+.45*cos(a))
(lo,w0),(hi,w1) = spine(0),spine(1)
line('rud',lo,hi-lo)
for g,k in (('rud_g_steel',1),('jet_g_steel',-1)):
    face(g,[lo+Vector((-w0,0,0)),lo+Vector((w0,0,0)),hi+Vector((w1,0,0)),hi+Vector((-w1,0,0))],[Vector((0,k,0))]*4)
# A smooth belly under the wing's middle: the wheels lie in it.
def belly(u,a):
    # (it comes out of the hull by degrees, is at its fullest where the wheels lie, and goes back into it)
    y = -1.0+3.3*cos(u); f = .5-.5*cos(pi*min(1.,min((2.3-y)/2.6,(y+4.3)/2.1)))
    return Vector(((.40+.91*f)*cos(a),y,1.52+(.12+.455*f)*sin(a)))
def belly_skin(u,a):
    n = (belly(u+.004,a)-belly(u-.004,a)).cross(belly(u,a+.004)-belly(u,a-.004)); p = belly(u,a)
    n = n if n.dot(p-Vector((0,p.y,1.52)))>0 else -n
    return p,(n.normalized() if n.length>1e-9 else Vector((0,0,-1)))
patch(W,belly_skin,.0,pi,-pi,0,48,28)

# Door threshold and rails match npc::Regional::rider.
for k in range(9):
    x,z = .99+.31*k,1.44-k*.16
    box('air_g_steel',(x,4.52,z-.083),(x+.31,5.48,z))
    box('air_g_yellow',(x+.27,4.52,z),(x+.31,5.48,z+.01))
    for y in (4.555,5.445):
        for j in range(3):
            box('air_g_brushed',(x+.06+j*.072,y-.035,z),(x+.083+j*.072,y+.035,z+.004))
for y in (4.52,5.48):
    cyl('air_g_steel',(1,y,1.313),(3.736,y,.033),.061,12)
    for h in (1.84,2.39):
        cyl('air_g_chrome',(1.13,y,h),(3.748,y,h-1.302),.024,14)
    for x,z in [(1.13,1.35),(2.36,.74),(3.745,.042)]:
        cyl('air_g_steel',(x,y,z),(x,y,z+1.046),.022,10)
box('air_g_brushed',(.78,4.52,1.405),(1.175,5.48,1.447))

def number(x):
    return '0' if abs(x) < .00005 else ('%.4f'%x).rstrip('0').rstrip('.')


target = Path(OUT).parents[1]/'airfield'/'regional.mesh'
with target.open('w',newline='\n') as f:
    for name,vertices in G.items():
        f.write('mesh %s %d\n'%(name,len(vertices)//3))
        for p,n,uv in vertices:
            p,n=headroom(p,n)
            f.write(' '.join(map(number,(p.x,p.z,-p.y,n.x,n.z,-n.y,*uv)))+'\n')
with target.with_suffix('.txt').open('w',newline='\n') as f:
    for name,(p,d) in sorted(LINES.items()):
        p,_ = headroom(p,Vector((0,0,1)))
        f.write('line %s %s\n'%(name,' '.join(map(number,(p.x,p.z,-p.y,d.x,d.z,-d.y)))))
print('GH-08:',len(G),'parts,',sum(len(v)//3 for v in G.values()),'triangles')

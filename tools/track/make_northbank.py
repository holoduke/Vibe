"""Blender 5.3 -b -t 4 --python tools/track/make_northbank.py -- build/vibe_roadbake.exe
Bake home.roadnet first. The same road samples position the curbs, safety kit and distance boards.
Local coordinates are metres east, north, up from the timing line.
"""
from pathlib import Path
import bisect
import random
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
exec((ROOT / "tools/power/power_lib.py").read_text(encoding="utf-8"))
DEST = ROOT / "levels/city/places/northbank"
BAKER = ROOT / (sys.argv[sys.argv.index("--")+1] if "--" in sys.argv else "build/vibe_roadbake.exe")
X,Y,Z = Vector((1,0,0)),Vector((0,1,0)),Vector((0,0,1))
origin = (680,60,-3600)
def bake(*args):
    return subprocess.check_output([str(BAKER),"--baked",*args],cwd=ROOT).decode(errors="replace").splitlines()

roads = bake("--print")
i = next(i for i,row in enumerate(roads) if row.startswith("road northbank/loop "))
n = int(roads[i].split()[-1])
line,dist = [],[]
for row in roads[i+1:i+1+n]:
    x,h,z,s = map(float,row.split())
    line.append(Vector((x-origin[0],origin[2]-z,h-origin[1])))
    dist.append(s-205000)
dist[-1] = dist[-2]+(line[-1]-line[-2]).length
assert all(a<b for a,b in zip(dist,dist[1:]))
L = dist[-1]

def at(s):
    s %= L
    j = bisect.bisect_right(dist,s)-1
    return line[j].lerp(line[j+1],(s-dist[j])/(dist[j+1]-dist[j]))

def direction(s):
    a=at(s+2)-at(s-2)
    a.z=0
    return a.normalized()

def side(s):
    return direction(s).cross(Z)

def edge(s,d):
    v=at(s)+side(s)*d
    u=abs(d)/.98
    v.z-=min(u,5.5)*.02+max(0,min(2.5,u-5.5))*.05
    return v

def surface(m,a,b,c,d,show=0):
    if (b-a).cross(c-a).z<0: a,b,c,d=d,c,b,a
    quad(m,a,b,c,d,show=show)

def flush(name):
    count=write_mesh(DEST/(name+".mesh"))
    print(name,count,"triangles",len(G),"groups")
    G.clear()

def panel(m,a,b,h):
    quad2(m,a,b,b+Z*h,a+Z*h)

def tile(m,x0,y0,x1,y1,h):
    quad(m,(x0,y0,h),(x1,y0,h),(x1,y1,h),(x0,y1,h))

def lettering(m,label,p,u,v,h,show=500,weight=.16):
    # Treat a sign face as one two-sided sheet. Losing individual strokes
    # when small parts simplify changes what the drivers read at speed.
    group=G.setdefault(gname(m,show),[])
    first=len(group)
    text(m,label,p,u,v,h,show,weight=weight)
    for i in range(first,len(group),3):
        a,b,c=group[i:i+3]
        tri(m,c[0],b[0],a[0],show=show)

def banner(p,u,label,width,height,bg="navy",fg="white"):
    # Centre of bottom edge, viewed from the side u cross up.
    p=Vector(p)
    panel(bg,p-u*width/2,p+u*width/2,height)
    lettering(fg,label,p+Z*(height*.20),u,Z,min(height*.59,width/(len(label)*.92)))

# Kerbs as cast, with a low bevel on the driver's side, an outer chamfer and a dipped joint every 2 m.
spec=(ROOT/"src/engine/northbank.h").read_text()
def lap_strips(name):
    rows = spec.split("constexpr Strip "+name+"[]={",1)[1].split("};",1)[0]
    return [tuple(map(int,m)) for m in re.findall(r"\{(\d+),(\d+),(-?1)\}",rows)]
strips = lap_strips("kerbs")
assert len(strips)>10
# A lap edit can move a change of direction through a strip. Check every
# metre against the horizontal centreline before writing any meshes.
last_end=0
for a,b,k in strips:
    if not last_end<=a<b<L:
        raise ValueError(f"Overlapping or invalid Northbank kerb at {a}–{b} m")
    last_end=b
    for s in range(a,b+1):
        p=at(s)
        # Both neighbours lie on the inside of the tangent. Average the
        # two offsets to filter small kinks in the two-metre road samples.
        if (at(s-10)+at(s+10)-2*p).dot(side(s))*k<=0:
            raise ValueError(f"Check the kerb side in northbank.h at {s} m")
points={}
def request(s,d):
    points[(s,d)] = edge(s,d)
def heights():
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/"spots.txt"
        path.write_text("".join("%.4f %.4f\n"%(p.x+680,-3600-p.y) for p in points.values()))
        samples=[row.split() for row in bake("--at",str(path)) if re.match(r"^-?\d+\.\d+ ",row)]
        assert len(samples)==len(points)
        for v,row in zip(points.values(),samples):
            v.z=float(row[-1])-60

# Guard rail, Armco posts and gravel traps stand on the actual cut or fill.
rails=[(330,820,1),(858,1194,-1),(1290,1520,-1),(1550,1910,1),
       (2090,2310,1),(2340,2630,-1),(2690,3040,1),(3040,3430,1),
       (3500,3840,-1),(3880,4070,1),(4160,4550,1)]
traps=lap_strips("traps")
boards=[(232,1,150),(282,1,100),(332,1,50),(898,1,100),(948,1,50),
        (1500,1,100),(1550,1,50),(2050,1,100),(2100,1,50),(3410,-1,200),
        (3460,-1,150),(3510,-1,100),(3560,-1,50),(4060,1,100),(4110,1,50)]
for a,b,k in rails:
    for s in range(a,b+1,5): request(s,k*16)
# Follow the cut bank at 2 m intervals and sample both rolled edges.
# The heights go through the same baked ground query as the guard posts.
def gravel_rows(a,b,k):
    for s in [*range(a,b,2),b]:
        lip=.085*math.sin(s*1.17)+.065*math.sin(s*.43)
        tail=.18*math.sin(s*.87)+.09*math.sin(s*.37)
        yield s,[k*d for d in (7.24+lip,7.63+lip,8.06,9.1,10.3,11.55,12.85,14.05,14.88+tail,15.38+tail)]

# Short spills onto the verge. Leave the painted kerb and runoff clear.
spills={}
for a,b,k in traps:
    rng=random.Random(a)
    for s,ds in gravel_rows(a,b,k):
        for d in ds: request(s,d)
        if s<=a+2 or s>=b or any(side_k==k and l-1<s<r+1 for l,r,side_k in strips): continue
        if rng.random()<.30: continue
        centre=s-rng.uniform(.36,1.64)
        for _ in range(rng.randint(3,6)):
            key=(centre+rng.uniform(-.35,.35),ds[0]-k*rng.uniform(.06,.41))
            request(*key)
            spills.setdefault(a,[]).append(key)
stations=[(550,1),(1070,-1),(1720,1),(2200,1),(2490,-1),(2970,1),(3670,-1),(4300,1)]
for s,k in stations:
    request(s,k*19.5)
    for n in range(-13,13): request(s+n*3,k*15.38)
for s,k,_ in boards: request(s,k*8.6)
heights()

for j,(a,b,k) in enumerate(strips):
    zone("apex%02d"%j)
    def profile(s):
        scale=min(1,(s-a)/6,(b-s)/6)
        height=(.064-.016*math.cos((s-a)*math.pi))*scale
        return [edge(s,k*d)+Z*(.036+h) for d,h in
                [(5.20,0),(5.66,height),(6.22,height),(6.52,0),(7.22,0),(7.32,0)]]
    q=profile(a)
    for s in range(a+1,b+1):
        p=profile(s)
        for col in (3,4): surface("runoff" if col==3 else "white",q[col],q[col+1],p[col+1],p[col])
        q=p
    # The cast strip itself: two rows a metre, the corners of its section worn round, one face running into the next.
    # Its foot runs down into the asphalt at the white line's edge.
    lats=[5.10,5.20,5.36,5.62,6.20,6.52]
    def cast(s,d):
        s=min(max(s,a),b)
        scale=min(1,(s-a)/6,(b-s)/6)
        height=(.064-.016*math.cos((s-a)*math.pi))*scale
        r=lambda x,e:(x+math.sqrt(x*x+e*e))/2            # (a rounded max(x,0))
        up,down=(d-5.20)/.46,(6.52-d)/.30
        v=min(1,max(0,1-r(1-up,.16)-r(1-down,.16)+.012))
        return edge(s,k*d)+Z*(.036+height*v-(.066 if d<5.15 else 0))
    def lean(s,d):
        n=(cast(s+.06,d)-cast(s-.06,d)).cross(cast(s,min(d+.03,6.52))-cast(s,max(d-.03,5.10))).normalized()
        return -n if n.z<0 else n
    def row(s): return [(cast(s,d),lean(s,d)) for d in lats]
    q=row(a)
    for i in range(1,2*(b-a)+1):
        s=a+i/2
        p=row(s)
        m="kerb_r" if int(s-.25-a)//2%2==0 else "kerb_w"
        for col in range(len(lats)-1):
            c=[q[col],q[col+1],p[col+1],p[col]]
            if (c[1][0]-c[0][0]).cross(c[2][0]-c[0][0]).dot(c[0][1])<0: c.reverse()
            quad(m,*[v for v,_ in c],[n for _,n in c])
        q=p

def gravel_face(a,b,c):
    # Metres along the bend and from the inner edge. Keep the same
    # diagonal as the loose chips even where the gravel is on the left.
    face=[a,b,c]
    p,q,r=[v[0] for v in face]
    n=(q-p).cross(r-p).normalized()
    if n.z<0:
        n=-n
        face.reverse()
    G.setdefault(gname("gravel"),[]).extend((p,n,uv) for p,uv in face)

def gravel_chip(c,rng,scale=1.):
    # Half-buried fractured chips collect along the edge where tyres
    # scatter the loose top layer. The five faces are only drawn up close.
    radius=scale*rng.uniform(.012,.029)
    angle=rng.uniform(0,TAU)
    x=Vector((math.cos(angle),math.sin(angle),0))*radius
    y=Z.cross(x)*rng.uniform(.62,1.)
    top=c+Z*(radius*rng.uniform(.32,.68))+x*rng.uniform(-.27,.27)
    ring=[]
    for n in range(5):
        t=n*TAU/5+rng.uniform(-.19,.19)
        ring.append(c+(x*math.cos(t)+y*math.sin(t))*rng.uniform(.84,1.19)-Z*.004)
    for n in range(5): tri("chip",ring[n-1],ring[n],top)

for j,(a,b,k) in enumerate(traps):
    zone("escape%02d"%j)
    rng=random.Random(1376+j)
    for key in spills.get(a,[]): gravel_chip(points[key],rng,1.30)
    prev=None
    for s,ds in gravel_rows(a,b,k):
        row=[]
        for i,d in enumerate(ds):
            # A shallow raised bed, gently banked at the edges. Bury
            # the perimeter so it meets the verge without a vertical seam.
            h=.069+.011*math.sin(s*.37+d*2)+rng.uniform(-.009,.009)
            if i in (1,len(ds)-2): h+=.017
            if i in (0,len(ds)-1) or s in (a,b): h=-.045
            row.append((points[s,d]+Z*h,(s-a,abs(d)-7.24)))
        if prev:
            for n in range(len(ds)-1):
                patch=prev[n],prev[n+1],row[n+1],row[n]
                gravel_face(patch[0],patch[1],patch[2])
                gravel_face(patch[0],patch[2],patch[3])
                u,v,w,r=[pt[0] for pt in patch]
                if s<=a+2 or s==b: continue
                count=1 if n in (1,len(ds)-3) else int(2<=n<=6 and rng.random()<.20)
                for _ in range(count):
                    # Barycentric placement on the actual draw triangles.
                    f,g=rng.random(),rng.random()
                    c=u+(v-u)*(f-g)+(w-u)*g if f>=g else u+(r-u)*(g-f)+(w-u)*f
                    gravel_chip(c,rng)
        prev=row

# The runtime builds the folded steel and its collision from the same
# grounded posts. Adjacent runs on the same side share their end post.
walls=[]
for j,(a,b,k) in enumerate(rails):
    joined=j>0 and rails[j-1][1:]==(a,k)
    for s in range(a,b+1,5):
        if joined and s==a: continue
        p=points[s,k*16]
        out=k*side(s)
        walls.append("#rail %.4f %.4f %.4f %.6f %.6f %d %d\n" %
                     (p.x,p.z,-p.y,out.x,-out.y,int(s==a),int((s-a)%30==5)))

for j,(s,k) in enumerate(stations):
    # A covered marshal's station behind the barrier and a run of belted impact blocks.
    zone("post%02d"%j)
    centre=points[s,k*19.5]
    x,y,z=centre
    box("concrete",(x-1.6,y-1.6,z-1.3),(x+1.6,y+1.6,z+.57),True)
    box("orange",(x-1.4,y-1.4,z+.54),(x+1.4,y+1.4,z+1.64),True)
    box("ivory",(x-1.44,y-1.44,z+1.26),(x+1.44,y+1.44,z+1.52))
    for dx in (-1.34,1.34):
        for dy in (-1.34,1.34):
            beam("roof",(x+dx,y+dy,z+1.5),(x+dx,y+dy,z+3.1),.115)
    box("navy",(x-1.72,y-1.72,z+3.06),(x+1.72,y+1.72,z+3.27),True,True)
    box("ivory",(x-1.79,y-1.79,z+3.26),(x+1.79,y+1.79,z+3.4))
    cyl("steel",(x+1.35,y,z+1.4),(x+1.35,y,z+5.23),.045)
    def pennant(t,h):
        return centre+Vector((1.35+1.26*t,t*(.20+.13*math.sin(9*t+h+j)),h-.12*t))
    for i in range(16):
        a,b=i/16,(i+1)/16
        quad2("orange",pennant(a,4.4),pennant(b,4.4),pennant(b,5.15),pennant(a,5.15),200)
    for v in (X,Y,-X,-Y):
        banner(centre+Z*3.47+v.cross(Z)*1.39,v,"%02d"%(j+1),1.26,.95)
    for n in range(-13,13):
        d=s+n*3
        t=-k*direction(d)
        toward=t.cross(Z)
        a=points[d,k*15.38]
        middle=at(d)+side(d)*(15.38*k)
        middle.z=a.z
        p=middle+t*1.50
        q=middle-t*1.50
        m=("red","ivory","navy","turquoise")[(n//3)%4]
        beam(m,p+Z*.46,q+Z*.46,.82,1.29)
        panel(m,q+t*.02+toward*.43-Z*.27,p-t*.02+toward*.43-Z*.27,1.41)
        for f in (-1.37,1.37):
            beam("black",middle+t*f+toward*.46-Z*.14,middle+t*f+toward*.46+Z*1.11,.048,show=200)
        if n%12 in (7,10):
            lettering("white","NORTHBANK",middle+toward*.47+Z*.38,t,Z,.30,200)
        walls.append("#block %.4f %.4f %.4f %.6f %.6f\n" %
                     (middle.x,middle.z,-middle.y,toward.x,-toward.y))

for j,(s,k,num) in enumerate(boards):
    zone("brake%02d"%j)
    p=points[s,k*8.6]
    u=side(s)
    for f in (-.70,.70): beam("steel",p+u*f-Z*.28,p+u*f+Z*1.43,.07)
    for h in (.56,1.48):
        beam("silver",p-u*1.01+direction(s)*.04+Z*h,p+u*1.01+direction(s)*.04+Z*h,.068,show=200)
    banner(p+Z*.54,u,str(num),2.02,.97,"white","navy")
    panel("orange",p+Z*1.51-u*1.01,p+Z*1.51+u*1.01,.12)

# An entrance pylon beside the westbound turn off the power station road.
zone("approach")
# The post foot reaches the hillside below the road shoulder.
for x in (751,758):
    box("steel",(x,-295,-29),(x+.18,-294.77,-19.8),True)
banner((754.6,-295.02,-21.4),X,"NORTHBANK",8.6,1.52)
banner((754.6,-295.02,-22.79),X,"PARKING  /  PITS",8.6,1.32,"turquoise","black")
flush("circuit")

# Home straight. The road surface has a two percent crown.
zone("start")
# The chequered line and the 24 slots are paint, in the asphalt's own shader: circuit_wear.glsl circuit_start.

# Gantry, flanged base, box truss, five double start lamps, race clock and flag panel.
for k in (-1,1):
    y=8.50*k
    box("concrete",(-.88,y-.61,-.55),(.88,y+.61,1.04),True)
    box("navy",(-.73,y-.48,1),(.73,y+.48,7.88),True)
    box("turquoise",(-.76,y-.49,1.46),(.76,y+.49,1.89))
    for x in (-.57,.57):
        beam("silver",(x,y,1.1),(x,y,7.7),.24)
        beam("silver",(x,y,4.4),(x,y*.68,6.6),.17)
        beam("steel",(x,-8.7,6.36),(x,8.7,6.36),.20)
        beam("steel",(x,-8.7,7.92),(x,8.7,7.92),.20)
for n in range(16):
    y=-8+n
    beam("silver",(.53,y,6.4 if n%2 else 7.9),(.53,y+1,7.9 if n%2 else 6.4),.09)
box("navy",(-.74,-9.18,6.26),(-.57,9.18,8.06),bottom=True)
box("turquoise",(-.77,-9.19,6.29),(-.73,9.19,6.42))
text("white","NORTHBANK",(-.75,1.2,6.75),-Y,Z,1.02,weight=.142)
text("mint","PARK",(-.75,-5.7,6.78),-Y,Z,.95)
for k in range(3):
    beam(["turquoise","mint","orange"][k],(-.77,7.9-k*.59,6.66),(-.77,7.22-k*.59,7.83),.31,.04)
for i in range(5):
    y=(i-2)*.80
    box("black",(-.46,y-.36,5.09),(.39,y+.36,6.34),bottom=True)
    for j in range(2):
        z=5.41+.56*j
        cyl("steel",(-.59,y,z),(-.43,y,z),.252,32)
        cyl("black",(-.603,y,z),(-.58,y,z),.215,32)
        cyl("red" if j else "green",(-.615,y,z),(-.60,y,z),.189,32)
        # Curved light visor projecting further above the lens than at its sides.
        def hood(k):
            t=k*math.pi/16
            v=Vector((0,.244*math.cos(t),.244*math.sin(t)))
            return Vector((-.58,y,z))+v,Vector((-.66-.27*math.sin(t),y,z))+v
        for k in range(16):
            a,b=hood(k)
            c,d=hood(k+1)
            quad2("black",a,b,d,c,200)
for y in (-7.15,7.15):
    box("black",(-.52,y-.61,5.32),(.10,y+.61,6.26))
    for k in range(3):
        for r in range(4):
            if (r+k)%2==0:
                panel("white",Vector((-.55,y+.6-.3*r,5.34+.3*k)),Vector((-.55,y+.30-.3*r,5.34+.3*k)),.30)
LIGHTS.extend([(-1,4,6),(-1,-4,6)])

# Cast pit wall with catch fence, tie rails, pit boards and marshal openings.
def pitwall(a,b,y,fence):
    box("concrete",(a,y-.30,-.60),(b,y+.30,.93),True)
    box("ivory",(a,y-.32,.91),(b,y+.32,1.03))
    for i,x in enumerate(range(a,b-1,12)):
        x1=min(b,x+12)
        m=("navy","navy","turquoise","ivory")[i%4]
        box(m,(x,y-.316,.02),(x1,y+.316,.85))
        if i%4==0:
            lettering("white","NORTHBANK",((x+x1)/2,y-math.copysign(.32,y),.224),X if y>0 else -X,Z,.43,260)
    if fence:
        for x in range(a,b+1,4):
            beam("steel",(x,y,1),(x,y,3.54),.086)
            beam("steel",(x,y,3.54),(x,y-.44*math.copysign(1,y),4.08),.068)
        for z in (1.42,1.95,2.52,3.05,3.55,4.05):
            v=y-(math.copysign(.44,y) if z>4 else 0)
            beam("steel",(a,v,z),(b,v,z),.024,show=200)
        collide((a,y-.1,1),(b,y+.1,3.58),True)

for i,(a,b) in enumerate([(-164,-12),(-6,86),(94,166)]):
    zone("pitwall%d"%i)
    pitwall(a,b,-10.65,False)
    for x in range(a+7,b-4,17):
        box("steel",(x-1.7,-12.1,.92),(x+1.7,-11,1.16))
        box("navy",(x-1.7,-12.1,1.16),(x+1.7,-11,1.93))
        for dx in (-1.10,0,1.10):
            box("glass",(x+dx-.49,-12.12,1.25),(x+dx+.49,-12,1.85),show=200)
        for dx in (-1.58,1.58):
            beam("silver",(x+dx,-11.2,.9),(x+dx,-11.2,2.65),.064)
        box("turquoise",(x-1.87,-12.58,2.6),(x+1.87,-10.41,2.73),bottom=True)
    for x in (a-.35,b+.35):
        box("orange",(x-.34,-11.04,-.22),(x+.34,-10.26,1.08),True)
        box("white",(x-.35,-11.05,.34),(x+.35,-10.25,.62))
for i in range(4):
    zone("fence%d"%i)
    pitwall(-240+120*i,-120+120*i,10.5,True)
zone("apron")
# Drivable apron over the sunk base. Transition across the pit lane's shoulder.
box("asphalt",(-165,-84,-.39),(178,-23,.052))
quad("asphalt",(-165,-23,.052),(178,-23,.052),(178,-20.4,-.035),(-165,-20.4,-.035))
for x in range(-162,174,4):
    tile("steel",x,-23.14,x+3.99,-23.01,.066)
    for j in range(10):
        tile("black",x+.4*j,-23.12,x+.4*j+.24,-23.04,.071)
for x in range(-150,160,20):
    tile("yellow",x,-23.34,x+19.96,-23.19,.065)
for y in (-16.35,-20.3):
    tile("yellow",-166,y,166,y+.13,.044-abs(y+18)*.0204)
for x in range(-144,155,12):
    tile("white",x,-28.4,x+.11,-22.5,.069)
    tile("white",x,-22.61,x+9,-22.50,.069)
    tile("yellow",x+5.25,-27.5,x+5.35,-25.5,.07)
    tile("yellow",x+4.4,-25.6,x+6.2,-25.48,.07)
for k in (-1,1):
    for i in range(9):
        x=k*(140+i*2.15)
        beam("yellow",(x,-21.5,-.025),(x-1.6,-19,-.001),.16,.024)
# The garage fronts face north. Twelve open service bays, a deep cantilever and glazed upper deck.
daylight=[]
def wheels(x,y,mark):
    # Racing slicks. Revolve a rounded shoulder, sidewall, bead and open barrel.
    # Normals follow the profile so each wheel can catch light along both edges.
    profile=[(.283,0,0,-1),(.341,.009,.46,-.89),(.36,.036,1,0),
             (.36,.284,1,0),(.35,.309,.67,.74),(.323,.32,0,1),
             (.234,.32,0,1),(.221,.303,-1,0),(.221,.012,-1,0)]
    segments=32
    dirs=[X*math.cos(TAU*i/segments)+Y*math.sin(TAU*i/segments) for i in range(segments)]
    for i in range(4):
        o=Vector((x,y,.114+i*.32))
        for j,u in enumerate(dirs):
            v=dirs[(j+1)%segments]
            for idx,(r,h,n,w) in enumerate(profile):
                if i<3 and idx in (5,6): continue
                R,H,N,W=profile[(idx+1)%len(profile)]
                quad("black" if idx==7 else "rubber",o+u*r+Z*h,o+v*r+Z*h,
                     o+v*R+Z*H,o+u*R+Z*H,(u*n+Z*w,v*n+Z*w,v*N+Z*W,u*N+Z*W),200)
            if i==3 and j%16 not in (0,1,9):
                quad(mark,o+u*.284+Z*.322,o+u*.298+Z*.322,
                     o+v*.298+Z*.322,o+v*.284+Z*.322,show=80)
        cyl(mark,o+Z*.076,o+Z*.087,.362,segments,caps=False,show=90)
    collide((x-.32,y-.32,.11),(x+.32,y+.32,1.394))

def rail(x0,x1,y,z):
    for x in range(x0,x1+1,3): beam("steel",(x,y,z),(x,y,z+1.1),.05,show=240)
    for dz in (.38,.7,1.08): beam("silver",(x0,y,z+dz),(x1,y,z+dz),.05,show=260)

def cabinet(q,y,m):
    # Rolling tool cabinet, castors tucked under its frame, rubber top and
    # a tubular pull handle. Keep the centre of the bay clear for the car.
    box("black",(q-.60,y-.36,.28),(q+.60,y+.36,1.13),True,True)
    box("rubber",(q-.65,y-.40,1.12),(q+.65,y+.4,1.19))
    for k in (-1,1):
        x=q+k*.595
        box(m,(x-.026,y-.37,.31),(x+.026,y+.398,1.14),show=100)
        for d in (-1,1):
            c=Vector((q+k*.49,y+d*.272,.195))
            cyl("rubber",c-X*.04,c+X*.04,.081,16,show=90)
            cyl("silver",c-X*.047,c+X*.047,.042,12,show=90)
            box("steel",c+Vector((-.058,-.043,.014)),c+Vector((.058,.043,.12)),show=90)
    for j in range(5):
        h=.316+j*.161
        box(m,(q-.555,y+.352,h),(q+.555,y+.378,h+.145),show=100)
        box("silver",(q-.50,y+.378,h+.09),(q+.50,y+.402,h+.119),show=100)
        box("ivory",(q+.32,y+.379,h+.036),(q+.48,y+.38,h+.076),show=100)
    o=Vector((q+.731,y,1.01))
    cyl("steel",o-Y*.325,o+Y*.325,.025,12,show=90)
    for k in (-1,1):
        p=o+Y*(.3*k)
        cyl("silver",p-X*.135,p,.025,12,show=90)

def bay_panel(x,i):
    # Circuit diagram from the lap itself. East is right on the wall map.
    box("roof",(x-1.98,-44.68,.54),(x+1.98,-44.48,2.4),show=200)
    box("black",(x-1.88,-44.5,.63),(x+1.88,-44.45,2.31),show=200)
    # Keep the whole diagram in the same unsimplified paint group as the
    # letters. Individual strokes are only a few centimetres long.
    lettering("white","PIT",(x-.95,-44.40,1.89),-X,Z,.235,90)
    lettering("white","%02d"%(i+1),(x-.95,-44.40,.94),-X,Z,.685,90)
    def dot(s):
        p=at(s)
        return Vector((x+.85-(p.x+40)*.00136,-44.39,1.45+(p.y-420)*.00136))
    for j in range(144):
        a,b=dot(L*j/144),dot(L*(j+1)/144)
        n=(b-a).cross(Y).normalized()*.031
        quad2("white",a-n,a+n,b+n,b-n,80)
    for k in (-1,1):
        q=x+k*3.84
        box("silver",(q-1.72,-44.81,.98),(q+1.72,-44.08,1.075),show=100)
        for dx in (-.9,.9):
            box("roof",(q+dx-.034,-44.49,1.22),(q+dx+.034,-44.425,1.69),show=100)
        box("worklight",(q-1.68,-44.51,1.87),(q+1.68,-44.39,1.905),bottom=True,show=100)

for i in range(12):
    zone("garage%02d"%i)
    a=-108+i*12
    x=a+6
    m=("red","orange","turquoise","navy","turquoise","mint")[i//2]
    box("dark",(a,-46,.02),(a+12,-29,.114))
    box("shell",(a,-46,0),(a+12,-45.6,4.85),True)
    box("concrete",(a,-46,0),(a+.36,-29,4.9),True)
    for yp in (-44,-36,-29.4):
        box("steel",(a-.1,yp-.16,0),(a+.46,yp+.16,5.25),True)
    box("concrete",(a,-46,4.55),(a+12,-27.2,5.07),True,True)
    box(m,(a,-29.3,3.9),(a+11.95,-28.7,4.64))
    box("navy",(a,-28.82,3.50),(a+1.96,-28.62,4.66))
    lettering("white","%02d"%(i+1),(a+.98,-28.61,3.74),-X,Z,.66)
    # Roller shutter cassette, open guides, overhead lights, workbenches and lined tool chests.
    for q in (a+.46,a+11.81):
        box("silver",(q-.06,-29.22,.15),(q+.06,-28.86,3.97),show=200)
    for r in range(3):
        box("silver",(a+.48,-29,3.58+.105*r),(a+11.8,-28.93,3.67+.105*r),show=200)
    for yp in (-31,-37,-43):
        for side_x in (x-2.85,x+2.85):
            box("steel",(side_x-1.94,yp-.16,4.41),(side_x+1.94,yp+.16,4.55),bottom=True,show=200)
            box("worklight",(side_x-1.88,yp-.11,4.35),(side_x+1.88,yp+.11,4.42),bottom=True,show=200)
            LIGHTS_IN.append((side_x,yp,4.13,1.08))
    for q in (x-3.85,x,x+3.85):
        daylight.append((q,3.22,28.36))
    box("navy",(a+.4,-45.53,.1),(a+11.98,-44.65,2.46),True)
    box(m,(a+.4,-44.64,1.94),(a+11.98,-44.56,2.31))
    for q in (a+1.3,a+3.1,a+8.9,a+10.7):
        box("steel",(q-.83,-44.62,.24),(q+.83,-44.51,1.83),show=200)
    bay_panel(x,i)
    cabinet(a+1.4,-32,m)
    cabinet(a+10,-37,m)
    for k in (-1,1):
        q=x+k*2.35
        tile("white",q-.048,-43,q+.048,-30,.125)
        for j in range(5):
            yp=-32-j*1.95
            tile("yellow",q-.34,yp,q+.34,yp+.09,.128)
    for dy in (0,-.8): wheels(a+10.75,-30.35+dy,("yellow","red","white")[i%3])
    # Extinguisher by the door, including the pin, pressure hose and wall bracket.
    q=Vector((a+.68,-29,.126))
    cyl("black",q,q+Z*.08,.14,24,show=100)
    cyl("red",q+Z*.07,q+Z*.67,.13,24,show=100)
    cyl("red",q+Z*.67,q+Z*.72,.13,24,r1=.069,show=100)
    cyl("silver",q+Z*.71,q+Z*.79,.04,16,show=100)
    cyl("ivory",q+Z*.38,q+Z*.51,.132,24,caps=False,show=100)
    beam("black",q+Z*.77-X*.075,q+Z*.81+X*.18,.032,show=100)
    beam("black",q+Z*.75,q+Z*.65+X*.19,.027,show=100)
    beam("black",q+Z*.65+X*.19,q+Z*.22+X*.14,.028,show=100)
    beam("steel",q+Z*.26-X*.15,q+Z*.26-Y*.15,.055,show=100)
    SHELTERS.append((a,-46,a+12,-27.2,5.06))
    # Hospitality suite and shaded viewing gallery.
    box("glass",(a,-45.4,5.05),(a+12,-32.22,8.48),True)
    box("shell",(a+.1,-45.34,5.14),(a+11.91,-45.1,8.38))
    box("dark",(a,-45.12,5.08),(a+.22,-32.3,8.44))
    for j in (2,6,10):
        q=a+j
        box("roof",(q-1.42,-34.5,6.03),(q+1.42,-33.5,6.13),show=200)
        beam("silver",(q,-34,5.08),(q,-34,6.09),.125,show=200)
        box("lamp",(q-.98,-36.6,8.33),(q+.98,-36.4,8.41),bottom=True,show=200)
    for b in range(4):
        q=a+3*b
        box("roof",(q,-32.31,5.04),(q+.135,-32.08,8.6))
        box("ivory",(q,-45.6,5.08),(q+.14,-45.35,8.6))
    box("shell",(a,-46,8.46),(a+12,-27.7,8.79),True,True)
    box("navy",(a,-27.73,8.38),(a+12,-27.58,8.82))
    box("turquoise",(a,-27.63,8.33),(a+12,-27.54,8.45))
    beam("silver",(a,-32.15,6.31),(a,-28.1,8.45),.19)
    if i%3==0:
        lettering("white","NORTHBANK",(x,-27.19,4.68),-X,Z,.29,260)
    rail(a,a+12,-27.3,5.07)
    if i%2==0: LIGHTS.append((x,-26.91,4.35))
box("concrete",(36,-46,0),(36.45,-29,4.9),True)

# Offset glass race control overlooking the exit. Suspended timing room on a concrete core.
zone("control")
box("concrete",(41,-43,.05),(52,-30,16.7),True)
box("navy",(42,-30.04,.12),(51,-29.78,15.8))
for i in range(3):
    z=4+i*4.2
    x0=38-i*.9
    box("ivory",(x0,-45,z),(57,-26.6+i*.42,z+.48),True,True)
    box("glass",(x0+.52,-44.48,z+.48),(56.4,-27.26+i*.42,z+3.96))
    for j in range(9):
        x=x0+.61+2.12*j
        box("roof",(x,-27.32+i*.42,z+.48),(x+.12,-27.13+i*.42,z+4))
    for j in range(6):
        box("silver",(x0+.42,-43+j*2.8,z+.48),(x0+.62,-42.86+j*2.8,z+4))
    box("turquoise",(x0,-26.57+i*.42,z+.1),(57,-26.52+i*.42,z+.34))
box("roof",(34,-46,16.32),(59,-25.8,16.91),True,True)
box("ivory",(34,-46,16.87),(59,-25.8,17.1))
for q in range(3):
    cyl("steel",(42+q*4,-38,17),(42+q*4,-38,22+q),.092)
    cyl("led",(42+q*4,-38,22+q),(42+q*4,-38,22.26+q),.14)
box("navy",(38,-28.3,9),(38.2,-24.86,15.9))
for h,v in enumerate("LAP"): lettering("white",v,(37.98,-26.54,13.87-h*1.96),-Y,Z,1.27)

# North grandstand. Hollow catwalk soffit, seating tiers with access aisles, cable-stayed roof.
def seat(m,x,y,z):
    # A shallow bucket, lumbar curve and rolled top, on a pedestal fixed to
    # the row beam. The uprights face both the track and the aisle behind.
    def row(depth,height,width,bow,wing,corner=0):
        return [(x+width*u,y+depth-bow*u*u,z+height+wing*u*u-corner*abs(u)**8)
                for u in (-1,-.73,0,.73,1)]
    rim=row(.14,.265,.255,.045,.045,.02)
    rear=row(.57,.232,.264,.039,.062)
    waist=row(.62,.392,.263,.061,0)
    top=row(.72,.716,.235,.059,0,.068)
    U=(-1,-.73,0,.73,1)
    def skin(a,b,base,sag,back=False):
        norms=[(base-X*(sag*u)).normalized() for u in U]
        for j in range(4):
            n,t=norms[j:j+2]
            quad(m,a[j],a[j+1],b[j+1],b[j],(n,t,t,n),200)
            if back: quad(m,b[j],b[j+1],a[j+1],a[j],(-n,-t,-t,-n),200)
    skin(rim,rear,Z+.09*Y,.39)
    skin(rear,waist,-Y+.31*Z,.34,True)
    skin(waist,top,-Y+.31*Z,.39,True)
    # Turned front lip and top rim of the moulded plastic.
    for j in range(4):
        a,b=Vector(rim[j]),Vector(rim[j+1])
        quad(m,a-Z*.028,b-Z*.028,b,a,show=80)
        a,b=Vector(top[j]),Vector(top[j+1])
        quad(m,a,b,b+Y*.026,a+Y*.026,show=80)
    # Single folded steel mounting plate underneath each pan.
    quad2("roof",(x-.10,y+.405,z+.121),(x+.10,y+.405,z+.121),
          (x+.13,y+.44,z+.241),(x-.13,y+.44,z+.241),80)

for section in range(5):
    zone("stand%d"%section)
    a=-98+section*24
    for i in range(13):
        y=17+i*.92
        z=.48+i*.48
        box("concrete",(a,y,-.44),(a+24,y+.92,z),True)
        if i%2==0:
            box("dark",(a,y,z-.13),(a+24,y+.05,z),show=200)
        beam("steel",(a+1.22,y+.4,z+.098),(a+22.78,y+.4,z+.098),.13,.14,show=200)
        for j in range(33):
            x=a+1.6+j*.65
            m="ivory" if (j+i//2)%12<2 else ("turquoise" if section%2 else "navy")
            seat(m,x,y,z)
        for j in (0,22.94):
            box("concrete",(a+j,y-.38,z-.48),(a+j+1.06,y,z-.24),True)
            tile("yellow",a+j,y-.36,a+j+1.06,y-.29,z-.23)
    box("shell",(a,29,-.5),(a+24,31.5,7.36),True)
    box("navy",(a,16.3,-.25),(a+24,17,1.05),True)
    lettering("white","NORTHBANK" if section%2==0 else "PARK",(a+12,16.28,.19),X,Z,.58)
    rail(a,a+24,16.5,1.06)
    for dx in (0,12,24):
        x=a+dx
        beam("steel",(x,30.5,6.35),(x,30.5,16.4),.37)
        beam("ivory",(x,30.5,16.3),(x,15.2,12.12),.11)
        beam("silver",(x,30.5,16.3),(x,34,.24),.108)
        beam("steel",(x,32.1,10.36),(x,13.4,11.86),.32,.42)
        beam("steel",(x,30.5,8.64),(x,14.58,11.77),.18)
        for j in range(6):
            y=15.6+2.42*j
            beam("silver",(x,y,11.56-j*.47),(x,y+1.4,11.55-j*.20),.09,show=260)
        box("lamp",(x-.78,14.3,11.36),(x+.78,14.5,11.58),bottom=True)
        collide((x-.19,30.31,6.5),(x+.19,30.69,16.4))
    quad2("ivory",(a,13.2,12.1),(a+24,13.2,12.1),(a+24,32.4,10.66),(a,32.4,10.66))
    for j in range(6):
        x=a+j*4
        beam("silver",(x,13.15,12.12),(x,32.39,10.68),.086)
    box("navy",(a,13.04,11.76),(a+24,13.4,12.53),bottom=True)
    box("turquoise",(a,13,11.70),(a+24,13.4,11.85))
    lettering("white","NORTHBANK PARK",(a+12,13.01,11.97),X,Z,.37)
    LIGHTS.append((a+12,15.5,11.32))
    SHELTERS.append((a,13.2,a+24,32.4,11.5))

# Score pylon and marshal post, flags, floodlight banks.
zone("timing")
box("concrete",(66,12.4,-.54),(69,16.6,1),True)
box("roof",(67,13.5,.9),(68,15.5,19.5),True)
box("black",(66.4,12.3,4.0),(68.6,16.7,19.25),True)
banner((66.36,14.5,17.4),-Y,"LAP",4.4,1.94,"turquoise","black")
for i in range(8):
    h=16-i*1.52
    lettering("white",str(i+1),(66.37,15.73,h),-Y,Z,.87)
    lettering("orange","%02d"%[7,22,18,8,67,31,9,15][i],(66.37,13.68,h),-Y,Z,1.03)
for i in range(10):
    x=85+9*i
    cyl("silver",(x,14.5,-.4),(x,14.5,8),.07,18)
    def flag(t,h): return Vector((x+t*2.7,14.5+t*(.28*math.sin(7*t+i)+.06*math.sin(13*t+h)),h-.23*t))
    for j in range(24):
        a,b=j/24,(j+1)/24
        quad2(("turquoise","ivory","orange","navy")[i%4],flag(a,6.1),flag(b,6.1),flag(b,7.8),flag(a,7.8))
for i,(x,y) in enumerate([(-212,15),(-145,15),(35,15),(190,15),(-192,-29),(-120,-29),(102,-29),(152,-29)]):
    zone("masts%d"%i)
    box("concrete",(x-.44,y-.44,-.4),(x+.44,y+.44,.92),True)
    cyl("silver",(x,y,.78),(x,y,15),.194,24,r1=.094)
    collide((x-.18,y-.18,.8),(x+.18,y+.18,15))
    box("steel",(x-1.74,y-.36,14.82),(x+1.74,y+.36,16.45))
    for k in range(4):
        for r in range(2):
            q=x-1.62+k*.84
            v=y-math.copysign(.38,y)
            box("lamp",(q,v-.02,14.94+.74*r),(q+.72,v+.02,15.56+.74*r))
    LIGHTS.append((x,y-math.copysign(.56,y),14.9))

# Pit entry and exit signs.
for x,label in ((-178,"PIT IN"),(170,"PIT OUT")):
    y=-10.91
    box("steel",(x-.12,y-.12,-.32),(x+.12,y+.12,3.8),True)
    banner((x-.16,y,2.1),-Y,label,4.15,1.15,"navy","white")
    banner((x-.16,y,3.25),-Y,"60",2,1.14,"white","red")
    cyl("green",(x-.28,y,1.62),(x-.08,y,1.62),.19)
flush("paddock")

# Keep the public forecourt and its small fittings independently cullable.
exec((ROOT / "tools/track/northbank_parking.py").read_text(encoding="utf-8"))
parking_bays = visitor_parking()
flush("parking")

# Far silhouettes use the same roof lines as the close models.
zone("outline")
box("shell",(-108,-46,0),(36,-29,5))
box("glass",(-108,-45,5),(36,-32,8.6))
box("roof",(-108,-46,8.6),(36,-27.7,9))
box("glass",(36,-45,.02),(57,-27,16.4))
box("ivory",(34,-46,16.34),(59,-25.8,17))
box("navy",(-98,18,0),(22,31,6.9))
quad2("ivory",(-98,13.2,12.1),(22,13.2,12.1),(22,32.4,10.66),(-98,32.4,10.66))
for x in range(-98,23,12): beam("steel",(x,30.5,6.5),(x,30.5,16.4),.38)
box("navy",(-.75,-9,6.3),(.64,9,8))
box("black",(66.4,12.3,0),(68.6,16.7,19.25))
flush("skyline")
with (DEST/"circuit.col").open("w") as f:
    col_lines(f)
    f.writelines(walls)
    f.writelines(parking_bays)
    # Broad daylight through the open shutters, aimed into the garages.
    for q,h,d in daylight:
        f.write("lightin %.3f %.3f %.3f 1.25 spot 0 -0.5 1 43 78 sky\n"%(q,h,d))
    f.write("pad -165 23 178 84 0.052 0.052\n")
    f.write("pad -165 20.4 178 23 -0.035 0.052\n")
    f.write("nograss -245 -38 245 85\n")
    f.write("mown -635 -911 556 87\n")
    # Exclude flowers and litter from the kerbs and gravel. Cover strips
    # follow the turns so the space inside a hairpin can still be planted.
    for a,b,k in traps:
        for i in range(a,b,10):
            p=edge(i,k*11.4)
            q=edge(i+10,k*11.4)
            f.write("deck %.3f %.3f %.3f %.3f 10.3\n"%(p.x,-p.y,q.x,-q.y))
    for a,b,k in strips:
        for i in range(a,b,12):
            p=edge(i,k*6.35)
            q=edge(min(i+12,b),k*6.35)
            f.write("deck %.3f %.3f %.3f %.3f 3.6\n"%(p.x,-p.y,q.x,-q.y))
print("Northbank",L,"m",len(COL),"solids",len(LIGHTS),"lamps")

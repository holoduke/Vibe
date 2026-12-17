"""Blender 5.3 -b -t 4 --python tools/track/make_northbank.py -- build/vibe_roadbake.exe
Bake home.roadnet first. The same road samples position the curbs, safety kit and distance boards.
Local coordinates are metres east, north, up from the timing line.
"""
from pathlib import Path
import bisect
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
exec((ROOT / "tools/power/power_lib.py").read_text(encoding="utf-8"))
DEST = ROOT / "assets/places/northbank"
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
strips = [tuple(map(int,m)) for m in re.findall(r"\{(\d+),(\d+),(-?1)\}",spec)]
assert len(strips)>10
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
       (2090,2310,1),(2340,2630,-1),(2690,3130,1),(3180,3410,1),
       (3500,3840,-1),(3880,4070,1),(4160,4550,1)]
traps=[(445,610,1),(1050,1170,-1),(1640,1800,1),(2160,2320,1),
       (2390,2550,-1),(2900,3020,1),(3570,3780,-1),(4220,4380,1)]
boards=[(232,1,150),(282,1,100),(332,1,50),(898,1,100),(948,1,50),
        (1500,1,100),(1550,1,50),(2050,1,100),(2100,1,50),(3410,-1,150),
        (3460,-1,100),(3510,-1,50),(4060,1,100),(4110,1,50)]
for a,b,k in rails:
    for s in range(a,b+1,5): request(s,k*16)
for a,b,k in traps:
    for s in range(a,b+1,4):
        for d in (7.12,9,11,13,15.2): request(s,k*d)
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
        m="kerb_r" if (s-1-a)//2%2==0 else "kerb_w"
        for col in range(5):
            mat=m if col<3 else "runoff" if col==3 else "white"
            surface(mat,q[col],q[col+1],p[col+1],p[col])
        q=p

for j,(a,b,k) in enumerate(traps):
    zone("escape%02d"%j)
    prev=None
    for s in range(a,b+1,4):
        row=[points[s,k*d]+Z*.05 for d in (7.12,9,11,13,15.2)]
        if prev:
            for n in range(4): surface("gravel",prev[n],prev[n+1],row[n+1],row[n])
        prev=row

for j,(a,b,k) in enumerate(rails):
    zone("barrier%02d"%j)
    prev=None
    for s in range(a,b+1,5):
        p=points[s,k*16]
        beam("steel",p-Z*.43,p+Z*.96,.14,.12,show=260)
        if prev:
            for z0,z1,offset in ((-.12,.2,.11),(.16,.33,.06),(.33,.51,.17),(.51,.68,.06),(.68,.88,.17)):
                start=prev-side(s-5)*k*offset
                end=p-side(s)*k*offset
                panel("silver" if z0>.1 else "dark",start+Z*z0,end+Z*z0,z1-z0)
            # A row of short axis-aligned boxes follows the rail, clear of the driving surface.
            for f in (0,.5):
                c=prev.lerp(p,f)
                e=prev.lerp(p,f+.5)
                collide((min(c.x,e.x)-.12,min(c.y,e.y)-.12,min(c.z,e.z)-.4),
                        (max(c.x,e.x)+.12,max(c.y,e.y)+.12,max(c.z,e.z)+.88))
            if (s-a)%30==5:
                beam("red",p+Z*.90,p+Z*1.04,.18,show=200)
        prev=p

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
    panel("orange",centre+Vector((1.35,0,4.4)),centre+Vector((2.61,.3,4.32)),.75)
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
        collide((min(p.x,q.x)-.5,min(p.y,q.y)-.5,middle.z-.4),
                (max(p.x,q.x)+.5,max(p.y,q.y)+.5,middle.z+1.14))

for j,(s,k,num) in enumerate(boards):
    zone("brake%02d"%j)
    p=points[s,k*8.6]
    u=side(s)
    for f in (-.70,.70): beam("steel",p+u*f-Z*.28,p+u*f+Z*1.43,.07)
    banner(p+Z*.54,u,str(num),2.02,.97,"white","navy")
    panel("orange",p+Z*1.51-u*1.01,p+Z*1.51+u*1.01,.12)

# An entrance pylon beside the westbound turn off the power station road.
zone("approach")
# The post foot reaches the hillside below the road shoulder.
for x in (751,758):
    box("steel",(x,-295,-29),(x+.18,-294.77,-19.8),True)
banner((754.6,-295.02,-21.4),X,"NORTHBANK",8.6,1.52)
banner((754.6,-295.02,-22.79),X,"CIRCUIT  /  PIT",8.6,1.32,"turquoise","black")
flush("circuit")

# Home straight. The road surface has a two percent crown.
zone("start")
def paint_quad(x0,y0,x1,y1,m="white",lift=.045):
    def p(x,y): return Vector((x,y,lift-min(5.5,abs(y)/.98)*.02))
    surface(m,p(x0,y0),p(x1,y0),p(x1,y1),p(x0,y1))

for i in range(32):
    for j in range(3):
        paint_quad((j-1)*.31,-4.96+i*.31,j*.31,-4.96+(i+1)*.31,"white" if (i+j)%2 else "black")
for i in range(24):
    x=-10-6*i
    y=2.5 if i%2==0 else -2.5
    paint_quad(x-.14,y-1.42,x,y+1.42)
    for k in (-1,1):
        paint_quad(x-2.5,y+k*1.35-.055,x,y+k*1.35+.055)
    paint_quad(x-.98,y-.07,x-.3,y+.07,"yellow")
    text("white",str(i+1),(x+.34,y,.043-abs(y)*.02),-Y,X,.45,200)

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
        cyl("steel",(-.59,y,z),(-.43,y,z),.252,16)
        cyl("red" if j else "green",(-.61,y,z),(-.59,y,z),.189,16)
        box("black",(-.88,y-.26,z+.205),(-.43,y+.26,z+.25),bottom=True)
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
box("asphalt",(-165,-67,-.39),(178,-23,.052))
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
def wheels(x,y):
    for i in range(4):
        z=.09+i*.335
        cyl("rubber",(x,y,z),(x,y,z+.314),.358,12,show=190)
        cyl("yellow",(x,y,z+.074),(x,y,z+.091),.360,12,show=90)
    cyl("black",(x,y,1.414),(x,y,1.422),.223,14,show=100)

def rail(x0,x1,y,z):
    for x in range(x0,x1+1,3): beam("steel",(x,y,z),(x,y,z+1.1),.05,show=240)
    for dz in (.38,.7,1.08): beam("silver",(x0,y,z+dz),(x1,y,z+dz),.05,show=260)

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
        box("lamp",(x-2.2,yp-.09,4.44),(x+2.2,yp+.09,4.52),bottom=True,show=260)
    box("navy",(a+.4,-45.53,.1),(a+11.98,-44.65,2.46),True)
    box(m,(a+.4,-44.64,1.94),(a+11.98,-44.56,2.31))
    for q in (a+1.3,a+3.1,a+8.9,a+10.7):
        box("steel",(q-.83,-44.62,.24),(q+.83,-44.51,1.83),show=200)
    for q,yp in ((a+1.4,-32),(a+10,-37)):
        box(m,(q-.63,yp-.38,.12),(q+.63,yp+.38,1.13),True)
        box("black",(q-.65,yp-.40,1.12),(q+.65,yp+.4,1.2))
        for h in range(5): box("silver",(q-.51,yp+.385,.34+h*.17),(q+.51,yp+.405,.38+h*.17),show=100)
    for dy in (0,-.8): wheels(a+10.75,-30.35+dy)
    cyl("red",(a+.7,-29,.16),(a+.7,-29,.91),.13,show=100)
    LIGHTS_IN.append((x,-34,3.96,1.18))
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
for section in range(5):
    zone("stand%d"%section)
    a=-98+section*24
    for i in range(13):
        y=17+i*.92
        z=.48+i*.48
        box("concrete",(a,y,-.44),(a+24,y+.92,z),True)
        if i%2==0:
            box("dark",(a,y,z-.13),(a+24,y+.05,z),show=200)
        for j in range(33):
            x=a+1.6+j*.65
            m="ivory" if (j+i//2)%12<2 else ("turquoise" if section%2 else "navy")
            # Seat pan, folded back and shaped side cheeks, culled as individual rows from far.
            quad(m,(x-.28,y+.16,z+.25),(x+.28,y+.16,z+.25),(x+.28,y+.62,z+.27),(x-.28,y+.62,z+.27),show=260)
            quad2(m,(x-.28,y+.62,z+.27),(x+.28,y+.62,z+.27),(x+.24,y+.73,z+.7),(x-.24,y+.73,z+.7),200)
            for k in (-1,1):
                q=x+k*.275
                quad(m,(q,y+.16,z+.25),(q,y+.62,z+.27),(q,y+.72,z+.57),(q,y+.45,z+.3),show=80)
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
    cyl("silver",(x,14.5,-.4),(x,14.5,8),.07,8)
    for j in range(7):
        a,b=j/7,(j+1)/7
        def flag(t,h): return Vector((x+t*2.7,14.5+.23*math.sin(7*t+i),h-.23*t))
        quad2(("turquoise","ivory","orange","navy")[i%4],flag(a,6.1),flag(b,6.1),flag(b,7.8),flag(a,7.8))
for i,(x,y) in enumerate([(-212,15),(-145,15),(35,15),(190,15),(-192,-29),(-120,-29),(88,-29),(152,-29)]):
    zone("masts%d"%i)
    box("concrete",(x-.44,y-.44,-.4),(x+.44,y+.44,.92),True)
    cyl("silver",(x,y,.78),(x,y,15),.194,10,r1=.094)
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
    f.write("pad -165 23 178 67 0.052 0.052\n")
    f.write("pad -165 20.4 178 23 -0.035 0.052\n")
    f.write("nograss -245 -38 245 68\n")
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
            q=edge(i+12,k*6.35)
            f.write("deck %.3f %.3f %.3f %.3f 3.6\n"%(p.x,-p.y,q.x,-q.y))
print("Northbank",L,"m",len(COL),"solids",len(LIGHTS),"lamps")

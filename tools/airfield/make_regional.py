"""Blender background script for the island's 16 m regional jet."""
from pathlib import Path
src = Path(__file__).with_name('make_airfield.py')
exec(compile(src.read_text(encoding='utf8').split('\nrunway()\n')[0], str(src), 'exec'))
W, R, B, M, D = ['jet_g_'+k for k in ('white','red','black','chrome','steel')]

# Loft around the longitudinal axis. Normals follow the taper along the hull.
def hull(x,z,rows,mat,segments=48):
    def ring(i,k):
        y,r,h=rows[i]
        a=TAU*k/segments
        j,l=max(i-1,0),min(i+1,len(rows)-1)
        slope=(rows[l][1]-rows[j][1])/(rows[l][0]-rows[j][0])
        return (x+r*math.cos(a),y,z+h+r*math.sin(a)), (math.cos(a),-slope,math.sin(a))
    for j in range(len(rows)-1):
        for k in range(segments):
            v=[ring(i,n) for i,n in ((j,k),(j+1,k),(j+1,k+1),(j,k+1))]
            for idx in ((0,1,2),(0,2,3)):
                tri(mat,*(v[i][0] for i in idx),[v[i][1] for i in idx])

hull(0,2.14,[(-8,.02,.72),(-7.3,.28,.59),(-5.4,.74,.28),(-4.4,.94,.13),(-3,1.105,0),
 (5.2,1.105,0),(5.9,1.04,-.04),(6.36,.9,-.15),(7,.68,-.33),(7.7,.34,-.42),(7.92,.025,-.43)],W,64)
for s in (-1,1):
    for k in range(9):
        y=3.95-.73*k
        ball(M,(s*1.125,y,2.35),.218,.27,1.28,20,12)
        ball(B,(s*1.141,y,2.35),.19,.28,1.26,20,12)
    cyl(R,(s*1.067,-3,1.84),(s*1.067,5.25,1.84),.045)
    for k in range(3):
        a,b=k*.48+.02,(k+1)*.48-.02
        def wind(angle,upper):
            radius=.84 if upper else 1.07
            return (s*math.sin(angle)*radius, (6.44 if upper else 7.18)-.98*(1-math.cos(angle)),2.65 if upper else 2.13)
        quad2(B,wind(a,0),wind(b,0),wind(b,1),wind(a,1))
    text(W, 'GH - 08', .24, (s*2.254,-4.32,2.52), 'E' if s>0 else 'W', depth=.008)
    # Swept wings and tailplanes with closed cambered profiles and winglets.
    def foil(rows,material):
        def section(x,y,z,c,h):
            return [(s*x,y+c*(math.cos(k*TAU/24)-.5),z+h*math.sin(k*TAU/24)) for k in range(24)]
        rings=[section(*q) for q in rows]
        for l,r in zip(rings,rings[1:]):
            for k in range(24): quad2(material,l[k-1],r[k-1],r[k],l[k])
        for k in range(1,23): tri(material,rings[-1][0],rings[-1][k],rings[-1][k+1])
    foil([(.45,-1.7,1.38,4,.23),(3,-2.16,1.5,2.65,.16),(8,-3.6,1.96,.97,.055)],W)
    foil([(8,-3.6,1.96,.97,.055),(8.2,-3.78,2.18,.88,.04),(8.5,-4.18,3,.4,.012)],R)
    foil([(.01,-7.22,5.52,2,.095),(3,-8,5.72,.72,.035)],W)
    ball(R if s<0 else 'jet_g_neon_b',(s*8,-3.14,1.98),.067)
    # Aft-mounted turbofans with inlet lips, spinner, fan and exhaust.
    x=1.65*s
    box(W,(s*.75,-5,2.26),(x,-3.72,2.5))
    hull(x,2.54,[(-5.98,.37,0),(-5.6,.53,0),(-4.9,.61,0),(-3.42,.61,0),(-3.3,.55,0)],R)
    cyl(M,(x,-3.4,2.54),(x,-3.27,2.54),.566,40)
    cyl(B,(x,-3.28,2.54),(x,-3.25,2.54),.5,40)
    cyl(D,(x,-6.12,2.54),(x,-5.95,2.54),.32,32,r1=.37)
    for k in range(18):
        a=k*TAU/18
        def fan(r,t): return (x+r*math.cos(a+t),-3.24,2.54+r*math.sin(a+t))
        quad2(D,fan(.1,0),fan(.48,.16),fan(.48,.31),fan(.1,.24))
    cyl(M,(x,-3.24,2.54),(x,-3.11,2.54),.13,24,r1=.02)
    for x,y,r in [(s*1.87,-1.72,.34),(0,5.39,.225)]:
        if s<0 and not x: continue
        cyl('leg_g_steel',(x,y,r),(x,y,1.54),.08)
        cyl('leg_g_chrome',(x,y,r+.09),(x,y,.72),.093)
        cyl('leg_g_steel',(x,y,.55),(x*.69,y+.59,1.37),.049)
        for d in (-1,1):
            cyl('leg_g_black',(x+d*.07,y,r),(x+d*.24,y,r),r,32)
            cyl('leg_g_chrome',(x+d*.24,y,r),(x+d*.25,y,r),r*.55,24)
for s in (-1,1):
    quad2(R,(s*.12,-7.65,2.8),(s*.12,-4.4,2.84),(s*.04,-6.92,5.56),(s*.04,-8.04,5.56))
    cyl(R,(s*.12,-4.4,2.84),(s*.04,-6.92,5.56),.065)
quad2(R,(-.12,-4.4,2.84),(.12,-4.4,2.84),(.04,-6.92,5.56),(-.04,-6.92,5.56))
for k in range(9):
    x=1+.31*k
    box('air_g_steel',(x,4.52,1.36-k*.16),(x+.31,5.48,1.44-k*.16))
    box('air_g_yellow',(x+.27,4.52,1.44-k*.16),(x+.31,5.48,1.453-k*.16))
for y in (4.52,5.48):
    for h in (1.29,2.33): cyl('air_g_chrome',(1,y,h),(3.75,y,h-1.28),.035)
    for x,z in [(1,1.29),(2.36,.66),(3.75,.01)]: cyl('air_g_steel',(x,y,z),(x,y,z+1.04),.026)
box('air_g_black',(.98,4.56,1.44),(1.115,5.44,2.83))
with (Path(OUT).parents[1]/'airfield'/'regional.mesh').open('w',newline='\n') as f:
    for name,vertices in G.items():
        f.write('mesh %s %d\n'%(name,len(vertices)//3))
        for p,n,uv in vertices:
            f.write('%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f\n'%(p.x,p.z,-p.y,n.x,n.z,-n.y,*uv))

"""Blender background build. Two-seat island training biplane, metres, +Y forward."""
from pathlib import Path
src = Path(__file__).parents[1] / 'airfield' / 'make_airfield.py'
exec(compile(src.read_text(encoding="utf8").split('\nrunway()\n')[0], str(src), 'exec'))

linen, ivory, wood, hide = 'rib_d2b77b', 'wing_f4e5b3', 'ash_9c5328', 'seat_643b25'
alloy, rubber, dark, brass = 'cowl_a8afb3', 'tire_211f20', 'iron_43464b', 'trim_c7954c'
stripe = 'stripe'
C, S = math.cos, math.sin

def skin(mat, rings):
    for a,b in zip(rings, rings[1:]):
        for i in range(len(a)):
            quad(mat,a[i-1],b[i-1],b[i],a[i])

def body(mat,rows,n):
    skin(mat,[[(r*C(k*TAU/n),y,z+h*S(k*TAU/n)) for k in range(n)] for y,r,h,z in rows])

def wing(mat,s,span,y,h,c,thick,fine):
    # Round tips, dihedral, arched ribs and an asymmetric aerofoil.
    N = 24 if fine else 10
    rows = []
    for u,w in [(0,1),(.72,.99),(.91,.97),(.96,.88),(.993,.62),(1,.18)]:
        row=[]
        for i in range(N):
            a=s*TAU*i/N
            row.append((s*span*u, y+c*(w*C(a)*.5-.06*u),
                        h+.032*span*u+thick*w*(S(a)*(.92+.26*C(a))+.35*S(a)**2)))
        rows.append(row)
    # The upper surface faces up in Blender and after the game-axis conversion.
    skin(mat,[list(reversed(r)) for r in rows])
    for i in range(1,N-1): tri(mat, rows[-1][0], rows[-1][s*i], rows[-1][s*(i+1)])
    if fine and span>4:
        for i in range(1,14):
            x=.32*i
            for k in range(7):
                def rib(j):
                    a=.25+j*.355
                    return (s*x, y+c*(.498*C(a)-.06*x/span),
                            h+.032*x+thick*(S(a)*(.92+.26*C(a))+.35*S(a)**2))
                cyl(linen,rib(k),rib(k+1),.0055,4,False)
        for x in [3.65,3.8,4.0]:
            a=(s*x,y-.06*c*x/span,h+.032*x)
            cyl(stripe,(a[0],a[1]-.65,a[2]+.051),(a[0],a[1]+.62,a[2]+.077),.031,6)

for fine in [True,False]:
    out = G
    if not fine: G = {}
    n = 40 if fine else 10
    body(linen,[(-4,.028,.08,.08),(-3.52,.115,.21,.03),(-1.38,.405,.41,0),
                (.31,.50,.506,0),(1.38,.525,.528,0),(1.9,.49,.5,0)],n)
    body(stripe,[(-2.66,.25,.30,.017),(-2.40,.292,.335,.014)],n)
    body(alloy,[(1.35,.533,.54,0),(1.54,.56,.56,0),(2.08,.54,.54,0),
                (2.19,.47,.47,0),(2.21,.404,.404,0),(2,.394,.394,0)],n)
    cyl(rubber,(0,1.98,0),(0,2.01,0),.43,n)
    for s in (-1,1):
        wing(ivory,s,4.83,.56,1.38,1.34,.073,fine)
        wing(linen,s,4.41,.2,-.34,1.32,.068,fine)
        wing(stripe,s,1.62,-3.22,.13,.98,.038,False)
        for x in ([1.81,3.68] if fine else [3.6]):
            for d in (-1,1):
                cyl(wood,(s*x,d*.44+.19,-.34+x*.032),(s*x,d*.44+.55,1.38+x*.032),.041,8)
                if fine:
                    cyl(dark,(s*.45,d*.42+.17,.20),(s*.88,d*.42+.55,1.41),.027,8)
                    cyl(dark,(s*x,d*.44+.19,-.34+x*.032),(s*(x-1.42),d*.44+.55,1.38+(x-1.42)*.032),.009,5)
        for y in (-.43,1.12):
            cyl(dark,(s*.32,y,-.33),(s*.85,.6,-1.02),.046,8)
        cyl(rubber,(s*.8,.60,-1.02),(s*.94,.60,-1.02),.34,n)
        if fine:
            cyl(stripe,(s*.795,.6,-1.02),(s*.947,.6,-1.02),.235,28)
            cyl(brass,(s*.79,.6,-1.02),(s*.97,.6,-1.02),.08,16)
            cyl(wood,(s*.085,-3.2,-.105),(0,-3.53,-1.24),.03)
            cyl(brass,(s*.44,.65,-.26),(s*.445,-1.13,-.25),.042)
            text(dark,'ISLAND',.14,(s*.42,-1.44,.02),'E' if s>0 else 'W',depth=.006)
    cyl(dark,(-.84,.6,-1.02),(.84,.6,-1.02),.054,10)
    cyl(rubber,(-.04,-3.53,-1.24),(.04,-3.53,-1.24),.12,16)
    ball(stripe,(0,-3.45,.49),.69,.062,.92,20 if fine else 10,10 if fine else 5)
    if not fine:
        for k,v in G.items():
            key='far_'+('9c4234' if k==stripe else k.split('_')[-1])
            out.setdefault(key,[]).extend(v)
        G=out
        break
    # Twin leather cockpit rims, seat backs and instrument panels.
    for y in [-.88,.1]:
        ball(hide,(0,y-.26,.54),.236,1,.75,24,10)
        cyl(rubber,(0,y,.425),(0,y,.521),.31,36)
        for i in range(32):
            def rim(k): return (.326*C(k*TAU/32),y+.343*S(k*TAU/32),.525)
            cyl(hide,rim(i),rim(i+1),.032,8,False)
        box(wood,(-.289,y+.29,.48),(.289,y+.33,.688))
        for x in [-.183,0,.183]:
            cyl(brass,(x,y+.27,.605),(x,y+.294,.605),.076,20)
            cyl(rubber,(x,y+.261,.605),(x,y+.27,.605),.062,20)
            for i in range(25):
                a = -2.35 + i*4.7/24
                def tick(r): return (x+r*S(a),y+.259,.605+r*C(a))
                cyl(ivory if i<22 else 'warn_dc4526',tick(.043 if i%4==0 else .051),tick(.058),.0025,5)
            if y>0: cyl(ivory,(x,y+.254,.605),(x+.029,y+.254,.646),.003,6)
            cyl(brass,(x,y+.25,.605),(x,y+.261,.605),.008,10)
        for x in (-.269,.269):
            for z in (.509,.666):
                cyl(brass,(x,y+.281,z),(x,y+.293,z),.008,8)
    # A shared needle in local dial coordinates, pivoted by the flight instruments.
    cyl('dial_fff5cc',(0,-.013,0),(0,.047,0),.0033,6,r1=.0017)
    # Pilot seen by spectators and the outside cameras. Flying cap, goggles,
    # leather jacket, scarf and two shoulder straps.
    jacket,cap,goggle='crew_654331','crew_39271e','crew_253241'
    ball(jacket,(0,-.88,.595),.217,1.08,1.21,20,12)
    ball('crew_c08b65',(0,-.85,.927),.118,.86,1.18,20,12)
    ball(cap,(0,-.876,.967),.123,.98,1.05,22,12)
    ball('crew_eadbbb',(0,-.868,.812),.147,1.03,.37,22,10)
    for s in (-1,1):
        ball(cap,(s*.108,-.87,.926),.057,.42,1.13,12,8)
        ball('crew_bc904c',(s*.047,-.748,.951),.051,1,.75,12,8)
        ball(goggle,(s*.047,-.738,.952),.045,1,.72,12,8)
        cyl(jacket,(s*.163,-.86,.703),(s*.22,-.733,.561),.072)
        cyl('crew_bd996e',(s*.09,-1.03,.591),(s*.14,-.917,.77),.022)
    cyl(cap,(-.10,-.762,.95),(.10,-.762,.95),.016,8)
    for k in range(7):
        a=k*TAU/7
        def radial(r,y): return (r*C(a),y,r*S(a))
        cyl(dark,radial(.09,2.086),radial(.409,2.086),.071)
        for j in range(6):
            r=.22+.029*j
            cyl(alloy,radial(r,2.086),radial(r+.011,2.086),.084,10)
    cyl(alloy,(0,2,0),(0,2.35,0),.134,28)
    cyl('prop_c08c48',(0,2.31,0),(0,2.448,0),.117,28,r1=.048)
    for s in [-1,1]:
        rings=[]
        for r,w,pitch in [(.09,.065,.69),(.35,.113,.52),(.75,.094,.36),(.98,.073,.27),(1.083,.055,.23),(1.117,.004,.18)]:
            rings.append([(s*(w*C(a)*C(pitch)-.02*S(a)*S(pitch)),2.366+w*C(a)*S(pitch)+.02*S(a)*C(pitch),s*r)
                          for a in [-TAU*i/12 for i in range(12)]])
        skin('prop_814422',rings[:4])
        skin('prop_e8c052',rings[3:])

path=Path(OUT).parents[1]/'aircraft'/'trainer.mesh'
with path.open('w',newline='\n') as f:
    for name,vertices in G.items():
        f.write('mesh %s %d\n'%(name,len(vertices)//3))
        for p,n,uv in vertices:
            f.write('%.4f %.4f %.4f %.3f %.3f %.3f 0 0\n'%(p.x,p.z,-p.y,n.x,n.z,-n.y))
print('Trainer triangles',sum(map(len,G.values()))//3)

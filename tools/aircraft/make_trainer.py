"""Blender background build. Two-seat island training biplane, metres, +Y forward."""
from pathlib import Path
src = Path(__file__).parents[1] / 'airfield' / 'make_airfield.py'
exec(compile(src.read_text(encoding="utf8").split('\nrunway()\n')[0], str(src), 'exec'))

linen, ivory, wood, hide = 'rib_d2b77b', 'wing_f4e5b3', 'ash_9c5328', 'seat_643b25'
alloy, rubber, dark, brass = 'cowl_a8afb3', 'tire_211f20', 'iron_43464b', 'trim_c7954c'
stripe = 'stripe'
C, S = math.cos, math.sin

def skin(mat, rings):
    # Average around a ring, retaining crisp edges between successive
    # panels. This also keeps reflections continuous across painted bands.
    for a,b in zip(rings, rings[1:]):
        normals=[]
        for i in range(len(a)):
            prev=(Vector(b[i-1])-Vector(a[i-1])).cross(Vector(a[i])-Vector(a[i-1]))
            normals.append(prev.normalized())
        shared=[(normal+normals[(i+1)%len(normals)]).normalized() for i,normal in enumerate(normals)]
        for i in range(len(a)):
            u,v = shared[i-1],shared[i]
            tri(mat,a[i-1],b[i-1],b[i],(u,u,v))
            tri(mat,a[i-1],b[i],a[i],(u,v,v))

def body(mat,rows,n):
    skin(mat,[[(r*C(k*TAU/n),y,z+h*S(k*TAU/n)) for k in range(n)] for y,r,h,z in rows])

def wing(mat,s,span,y,h,c,thick,fine):
    # Round tips, dihedral, arched ribs and an asymmetric aerofoil.
    N = 24 if fine else 10
    rows = []
    # The livery wraps over each wing, continuing the fin colours.
    sections = [(0,1),(.72,.99),(.76,.985),(.79,.982),(.815,.98),(.83,.979),
                (.91,.97),(.96,.88),(.993,.62),(1,.18)]
    for u,w in sections:
        row=[]
        for i in range(N):
            a=s*TAU*i/N
            row.append((s*span*u, y+c*(w*C(a)*.5-.06*u),
                        h+.032*span*u+thick*w*(S(a)*(.92+.26*C(a))+.35*S(a)**2)))
        rows.append(row)
    # The upper surface faces up in Blender and after the game-axis conversion.
    for i,(a,b) in enumerate(zip(rows,rows[1:])):
        skin(stripe if i in (2,4) else mat,[a[::-1],b[::-1]])
    for i in range(1,N-1): tri(mat, rows[-1][0], rows[-1][s*i], rows[-1][s*(i+1)])
    if fine and span>4:
        for i in range(1,14):
            x=.32*i
            u=x/span
            band=next(k for k in range(len(sections)-1) if u <= sections[k+1][0])
            v=(u-sections[band][0])/(sections[band+1][0]-sections[band][0])
            def rib(j):
                return Vector(rows[band][s*j]).lerp(Vector(rows[band+1][s*j]),v)
            for k in range(1,N//2-1):
                cyl(stripe if band in (2,4) else linen,rib(k),rib(k+1),.0055,4,False)

# Depths are measured aft of the origin. The moving parts share their
# pivots with TrainerTail in engine/trainer_tail.h.
FIN_PIN, TAIL_PIN, DECK = 4.34, 3.96, .204

def panel(mat, a, b, c, d, outward):
    if (Vector(b)-Vector(a)).cross(Vector(c)-Vector(a)).dot(Vector(outward)) < 0:
        a,b,c,d = a,d,c,b
    quad(mat,a,b,c,d)

def tail_surface(stations, vertical, moving, side, fine):
    # A closed fabric section, thick at the spar with a rounded leading
    # edge or a fine trailing edge. Both LODs share their outline and paint.
    pin = FIN_PIN if vertical else TAIL_PIN
    pivot = pin + (.012 if moving else -.012)
    part = ('rudder_' if vertical else 'elevator_') if moving and fine else ''
    normal = Vector((1,0,0) if vertical else (0,0,1))
    span = Vector((0,0,1) if vertical else (side,0,0))
    cuts = [0,.38,.76,.88,1] if moving else [0,.60,.84,.93,1]
    if fine:
        cuts = sorted(cuts + ([.16,.54,.97] if moving else [.24,.43,.72,.975,.995]))

    def point(row, t, face):
        a,end = row
        depth = pivot + (end-pivot)*t
        taper = min(1., math.sqrt(abs(end-pivot)/.42))
        r = (.032-.025*t*t) if moving else (.033+.058*t)*math.sqrt(1.-t)
        p = Vector((0,-depth,a) if vertical else (side*a,-depth,DECK))
        return p + normal*(face*r*taper)

    def paint(height,t):
        if vertical:
            if moving:
                if 1.07 < height < 1.13 or 1.19 < height < 1.32: return ivory
                return stripe
            return stripe if t > .93 or height > 1.32 else ivory
        if moving: return ivory if t > .88 else stripe
        if height > 1.82 or t > .93: return stripe
        return linen if height < .30 else ivory

    for a,b in zip(stations,stations[1:]):
        h = (a[0]+b[0])*.5
        for t,u in zip(cuts,cuts[1:]):
            mat = part + paint(h,(t+u)*.5)
            for s in (-1,1):
                panel(mat,point(a,t,s),point(a,u,s),point(b,u,s),point(b,t,s),normal*s)
        # Seal the gap-facing edge and the hem along the trailing edge.
        for t in ([0,1] if moving else [0]):
            panel(part + (dark if t == 0 else ivory),
                  point(a,t,-1),point(a,t,1),point(b,t,1),point(b,t,-1),
                  (0,(1 if moving else -1)*(1-2*t),0))
    for row,sign in [(stations[0],-1),(stations[-1],1)]:
        for t,u in zip(cuts,cuts[1:]):
            panel(part+paint(row[0],(t+u)*.5),
                  point(row,t,-1),point(row,t,1),point(row,u,1),point(row,u,-1),sign*span)

    if fine:
        # Stitched rib tapes follow the surface, even around the nose.
        for row in stations[2:-2:2]:
            if abs(row[1]-pivot) < .24: continue
            for face in ([-1,1] if vertical else [1]):
                for t,u in zip(cuts,cuts[1:]):
                    if u > .93: break
                    cloth = paint(row[0],(t+u)*.5)
                    tape = linen if cloth == ivory else cloth
                    cyl(part+tape,point(row,t,face),point(row,u,face),.004,4,False)

def rudder_badge():
    # Winged compass in enamel, entirely on the moving rudder. Project
    # onto the same tapered cross section as the cloth behind it.
    for side in (-1,1):
        def p(u,v):
            depth=4.738+u
            t=(depth-FIN_PIN-.012)/.814
            return (side*(.036-.025*t*t),-depth,.723+v)
        def fill(mat,a,b,c,d):
            panel('rudder_'+mat,p(*a),p(*b),p(*c),p(*d),(side,0,0))
        for sign in (-1,1):
            for i in range(3):
                y=.043-i*.048
                x=.307-.056*i
                fill(ivory,(sign*.112,y),(sign*x,y+.064),
                     (sign*(x-.033),y+.015),(sign*.112,y-.034))
        def arc(r,j):
            a=TAU*j/32
            return r*C(a),r*S(a)
        for i in range(32):
            # Eight points, with the cardinal ones longer.
            r=.083 if i%8==0 else .058 if i%4==0 else .030
            t=.083 if (i+1)%8==0 else .058 if (i+1)%4==0 else .030
            fill(ivory,arc(.092,i),arc(.107,i),arc(.107,i+1),arc(.092,i+1))
            fill(brass,(0,0),arc(r,i),arc(t,i+1),(0,0))

def empennage(fine):
    # Long dorsal fillet, elliptical rudder, two elevators with a cutout
    # for the rudder to swing through at maximum deflection.
    fin = [(.105,2.52),(.28,2.73),(.355,2.94),(.456,3.15),(.61,3.32),
           (.81,3.43),(1.02,3.52),(1.19,3.61),(1.32,3.71),(1.43,3.83),
           (1.51,3.96),(1.566,4.11),(1.594,4.23),(1.60,4.313)]
    rudder = [(-.215,4.425),(-.19,4.64),(-.105,4.84),(.04,4.99),(.22,5.095),
              (.45,5.153),(.69,5.177),(.9,5.16),(1.07,5.123),(1.13,5.104),
              (1.19,5.08),(1.32,5.01),(1.43,4.916),(1.51,4.804),
              (1.566,4.66),(1.594,4.515),(1.60,4.364)]
    tail = [(0,2.78),(.3,2.791),(.60,2.84),(.9,2.91),(1.2,3.02),
            (1.46,3.14),(1.66,3.255),(1.82,3.39),(1.94,3.556),
            (2.01,3.72),(2.035,3.85),(2.04,3.937)]
    elevator = [(.142,4.225),(.18,4.323),(.30,4.525),(.43,4.59),(.6,4.602),
                (.90,4.575),(1.2,4.522),(1.46,4.45),(1.66,4.37),
                (1.82,4.278),(1.94,4.173),(2.01,4.072),(2.033,3.985)]
    tail_surface(fin,True,False,1,fine)
    tail_surface(rudder,True,True,1,fine)
    for s in (-1,1):
        tail_surface(tail,False,False,s,fine)
        tail_surface(elevator,False,True,s,fine)
        # Lower stabilizer struts and a tension wire to the top of the fin.
        cyl(dark,(s*.10,-3.56,-.107),(s*1.52,-3.52,DECK-.025),.018,7 if fine else 4)
        if fine:
            cyl(dark,(s*.037,-3.928,1.243),(s*1.52,-3.52,DECK+.042),.009,6)
            cyl(brass,(s*1.52,-3.52,DECK-.06),(s*1.52,-3.52,DECK+.062),.034,9)
            for x in [.33,.96,1.6]:
                cyl(brass,(s*(x-.052),-TAIL_PIN,DECK),(s*(x+.052),-TAIL_PIN,DECK),.034,10)
            # Pushrods end on the hinge line. The horns rotate with the controls.
            cyl(dark,(s*.26,-2.62,-.016),(s*.342,-TAIL_PIN,.11),.009,6)
            cyl(brass,(s*.342,-TAIL_PIN,.11),(s*.342,-TAIL_PIN,.21),.019,8)
            cyl('elevator_'+dark,(s*.342,-TAIL_PIN,DECK),(s*.342,-4.18,DECK-.039),.014,8)
            cyl(dark,(s*.324,-2.04,.022),(s*.185,-FIN_PIN,-.028),.008,6)
            cyl('rudder_'+brass,(0,-FIN_PIN,-.028),(s*.185,-FIN_PIN,-.028),.016,8)
            cyl('rudder_'+dark,(0,-4.56,-.028),(s*.185,-FIN_PIN,-.028),.012,7)
    if fine:
        rudder_badge()
        for z in [.02,.38,.865,1.418]:
            cyl(brass,(0,-FIN_PIN,z-.045),(0,-FIN_PIN,z+.045),.035,10)
        # Leading edge of the fin fairs into the turtledeck.
        for s in (-1,1):
            cyl(linen,(s*.057,-2.89,.327),(s*.055,-3.78,.309),.023,8)

def tail_wheel(fine):
    # Sprung tailwheel, with a pivot casting, twin forks and a rounded tyre.
    for s in (-1,1):
        cyl(wood,(s*.125,-3.38,-.085),(s*.047,-3.945,-.81),.035,9 if fine else 5)
        cyl(dark,(s*.063,-4.13,.027),(s*.047,-3.945,-.81),.022,8 if fine else 5)
        cyl(dark,(s*.047,-3.945,-.81),(s*.058,-4.088,-1.194),.028,9 if fine else 5)
        if fine:
            cyl(brass,(s*.043,-4.088,-1.194),(s*.073,-4.088,-1.194),.042,14)
            cyl(dark,(s*.069,-4.088,-1.194),(s*.081,-4.088,-1.194),.021,6)
            cyl(brass,(s*.047,-3.945,-.81),(s*.074,-3.945,-.81),.028,10)
    cyl(alloy,(0,-4.02,-.16),(0,-3.943,-.79),.027,10)
    cyl(dark,(0,-3.99,-.42),(0,-3.94,-.825),.042,10)
    if fine:
        for i in range(7):
            z=-.43-i*.043
            cyl(brass,(0,-4.04-.12*z,z),(0,-4.04-.12*z,z-.017),.053,10)
        rim = [(-.046,.102),(-.044,.14),(-.031,.16),(-.014,.166),
               (.014,.166),(.031,.16),(.044,.14),(.046,.102)]
        for (x,r),(x2,r2) in zip(rim,rim[1:]):
            cyl(rubber,(x,-4.088,-1.194),(x2,-4.088,-1.194),r,24,False,r2)
        cyl(alloy,(-.047,-4.088,-1.194),(.047,-4.088,-1.194),.103,24)
    else:
        cyl(rubber,(-.05,-4.088,-1.194),(.05,-4.088,-1.194),.166,10)

def fuselage(fine,n):
    # Insert the two painted bands directly into the skin to avoid overlapping
    # faces as the body narrows. Stations are (forward, half beam, rise, centre).
    hull = [(-4.33,.034,.128,.088),(-4.23,.089,.169,.087),(-3.78,.149,.229,.071),
            (-3.16,.22,.286,.043),(-2.87,.251,.31,.033),(-2.818,.257,.314,.031),
            (-2.77,.263,.318,.029),(-2.515,.292,.338,.023),(-2.46,.298,.342,.022),
            (-2.408,.304,.346,.020),(-1.38,.405,.41,0),(.31,.50,.506,0),
            (1.38,.525,.528,0),(1.9,.49,.5,0)]
    for i,(a,b) in enumerate(zip(hull,hull[1:])):
        mat = {4:stripe,5:ivory,6:stripe,7:ivory,8:stripe}.get(i,linen)
        body(mat,[a,b],n)
    # Close the rear face seen through the rudder clearance.
    y,r,h,z = hull[0]
    for k in range(n):
        a,b = k*TAU/n,(k+1)*TAU/n
        tri(dark,(0,y,z),(r*C(a),y,z+h*S(a)),(r*C(b),y,z+h*S(b)))
    if not fine: return

    # Conform painted lettering and a concentric flying-club badge to the
    # actual facets of the linen, on both sides of the rear fuselage.
    def decal(s,y,z):
        a,b = next((a,b) for a,b in zip(hull,hull[1:]) if a[0]<=y<=b[0])
        k=(y-a[0])/(b[0]-a[0])
        r,h,centre=[a[i]+(b[i]-a[i])*k for i in range(1,4)]
        v=(z-centre)/h
        angle=math.asin(v)
        mid=(math.floor(angle*n/TAU)+.5)*TAU/n
        return Vector((s*(r*(C(math.pi/n)-v*S(mid))/C(mid)+.005),y,z))
    for s in [-1,1]:
        first=len(G.get(dark,[]))
        text(dark,'ISLAND',.185,(0,-1.525,-.052),'E' if s>0 else 'W',depth=0)
        letters=G[dark][first:]
        del G[dark][first:]
        # Split the long strokes. A chord between projected vertices of
        # a tall letter otherwise disappears inside the curved fuselage.
        def stroke(a,b,c):
            a,b,c=sorted([a,b,c],key=lambda p:p.z)
            if c.z-a.z>.04:
                mid=(a+c)*.5
                stroke(a,b,mid)
                stroke(mid,b,c)
                return
            p,q,r=[decal(s,v.y,v.z) for v in (a,b,c)]
            if (q-p).cross(r-p).x*s<0: q,r=r,q
            tri(dark,p,q,r)
        for i in range(0,len(letters),3):
            stroke(*(p for p,_,_ in letters[i:i+3]))
        def badge(r,i):
            a=TAU*i/32
            return decal(s,-2.131+r*C(a),.02+r*S(a))
        for r0,r1,mat in [(0,.079,brass),(.079,.125,ivory),(.125,.196,stripe),(.196,.21,ivory)]:
            for i in range(32):
                panel(mat,badge(r0,i),badge(r1,i),badge(r1,i+1),badge(r0,i+1),(s,0,0))

def main_wheel(s,n,fine):
    def hub(mat,x,x1,r,seg,r1=None,cap=True):
        cyl(mat,(s*x,.60,-1.02),(s*x1,.60,-1.02),r,seg,cap,r1)
    if not fine:
        hub(rubber,.8,.94,.34,n)
        return
    # Rounded shoulders, raised sidewall bead, painted wheel covers and
    # locknuts. Leave the axle clear so the gear struts meet the hub.
    rim=[(.799,.21),(.79,.273),(.798,.304),(.827,.332),(.852,.34),
         (.888,.34),(.913,.332),(.942,.304),(.95,.273),(.941,.21)]
    for (x,r),(x2,r2) in zip(rim,rim[1:]):
        hub(rubber,x,x2,r,n,r2,False)
    hub(alloy,.797,.943,.223,n)
    hub(stripe,.792,.948,.197,n)
    hub(hide,.783,.957,.087,24)
    hub(brass,.77,.97,.066,20)
    hub(dark,.763,.977,.037,8)
    for k in range(8):
        a=k*TAU/8
        y,z=.60+.148*C(a),-1.02+.148*S(a)
        cyl(brass,(s*.946,y,z),(s*.956,y,z),.011,6)

def cowl(n,fine):
    body(alloy,[(1.35,.533,.54,0),(1.54,.56,.56,0),(2.08,.54,.54,0),
                (2.19,.47,.47,0),(2.21,.404,.404,0),(2,.394,.394,0)],n)
    if not fine: return
    # Rolled nose lip and two bands of fasteners round the radial engine.
    body(brass,[(2.186,.477,.477,0),(2.197,.463,.463,0),(2.21,.422,.422,0)],n)
    body(stripe,[(1.349,.536,.544,0),(1.439,.549,.554,0)],n)
    for i in range(24):
        a=(i+.5)*TAU/24
        for y,r in [(1.51,.558),(2.049,.543)]:
            cyl(dark,((r-.01)*C(a),y,(r-.01)*S(a)),
                ((r+.006)*C(a),y,(r+.006)*S(a)),.009,6)

for fine in [True,False]:
    out = G
    if not fine: G = {}
    n = 40 if fine else 10
    fuselage(fine,n)
    empennage(fine)
    tail_wheel(fine)
    cowl(n,fine)
    cyl(rubber,(0,1.98,0),(0,2.01,0),.43,n)
    for s in (-1,1):
        wing(ivory,s,4.83,.56,1.38,1.34,.073,fine)
        wing(linen,s,4.41,.2,-.34,1.32,.068,fine)
        for x in ([1.81,3.68] if fine else [3.6]):
            for d in (-1,1):
                cyl(wood,(s*x,d*.44+.19,-.34+x*.032),(s*x,d*.44+.55,1.38+x*.032),.041,8)
                if fine:
                    if x==1.81:
                        cyl(dark,(s*.45,d*.42+.17,.20),(s*.88,d*.42+.55,1.41),.027,8)
                    cyl(dark,(s*x,d*.44+.19,-.34+x*.032),(s*(x-1.42),d*.44+.55,1.38+(x-1.42)*.032),.009,5)
        for y in (-.43,1.12):
            cyl(dark,(s*.32,y,-.33),(s*.85,.6,-1.02),.046,8)
        main_wheel(s,n,fine)
        if fine:
            cyl(brass,(s*.44,.65,-.26),(s*.445,-1.13,-.25),.042)
    cyl(dark,(-.84,.6,-1.02),(.84,.6,-1.02),.054,10)
    if not fine:
        for k,v in G.items():
            key='far_'+k.split('_')[-1]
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

# Check the actual geometry in both LODs. A thin vertical rod once
# reached full height but had practically no side area.
for far in [False,True]:
    verts = [p for name,group in G.items() if name.startswith('far_') == far for p,_,_ in group]
    fin = [p for p in verts if p.y < -2.5 and p.z > .65]
    assert max(p.z for p in fin) >= 1.55
    assert max(p.y for p in fin)-min(p.y for p in fin) > 1.55
    assert max(p.length for p in verts) < 5.4  # jet instance bounds
    assert max(p.x for p in verts if p.y < -3.8) > 2
assert 'rudder_stripe' in G and 'elevator_stripe' in G and 'far_stripe' in G

path=Path(OUT).parents[1]/'aircraft'/'trainer.mesh'
with path.open('w',newline='\n') as f:
    for name,vertices in G.items():
        f.write('mesh %s %d\n'%(name,len(vertices)//3))
        for p,n,uv in vertices:
            f.write('%.4f %.4f %.4f %.3f %.3f %.3f 0 0\n'%(p.x,p.z,-p.y,n.x,n.z,-n.y))
print('Trainer triangles',sum(map(len,G.values()))//3)

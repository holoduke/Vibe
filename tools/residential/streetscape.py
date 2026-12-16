"""Shoreside street furniture, in the street generator's Blender frame."""
def welcome_board():
    # Facing the eastbound traffic, beyond the pavement on the north verge.
    import sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'mall'))
    import mall_brand as art
    x,y = -52.9, 40.94
    for side in (-1,1):
        a=y+side*2.52
        box('conc',(x-.29,a-.29,-.42),(x+.29,a+.29,.48),True)
        box('wood_d',(x-.17,a-.17,.48),(x+.17,a+.17,3.98),True)
        for z in (.49,.84,3.69,3.94):
            box('bronze',(x-.19,a-.19,z),(x+.19,a+.19,z+.055))
        for z in (.66,1.42,3.53):
            cyl('bronze',(x-.215,a,z),(x-.166,a,z),.041,12)
        cyl('metal_d',(x,a,4),(x,a,4.15),.12,24)
        cyl('lamp',(x,a,4.15),(x,a,4.32),.095,24)
        cyl('bronze',(x,a,4.32),(x,a,4.37),.125,24)
    box('wood_d',(x-.11,y-2.42,1.20),(x+.11,y+2.42,3.58),True)
    for i in range(13):
        b=y-2.34+i*.36
        box('wood',(x+.11,b,1.29),(x+.139,b+.353,3.49))
    for z in (1.22,3.42):
        box('wood',(x-.208,y-2.42,z),(x+.19,y+2.42,z+.14))
        box('bronze',(x-.223,y-2.41,z+.04),(x-.208,y+2.41,z+.065))
    for b in (-2.21,-1.7,-.85,0,.85,1.7,2.21):
        for z in (1.32,3.52):
            cyl('metal_d',(x-.225,y+b,z),(x-.208,y+b,z),.022,8)
    # Continuous illustration across the sign. Texture v=0 is the top.
    face = M.G.setdefault('s.seaside',[])
    for u,v in [(0,1),(1,1),(1,0),(0,1),(1,0),(0,0)]:
        face.append((Vector((x-.121,y+2.34-4.68*u,3.398-2.006*v)),
                     Vector((-1,0,0)), art.uv(art.SHORESIDE,u,v)))
    for b in (-1.6,0,1.6):
        cyl('bronze',(x,y+b,3.7),(x-.56,y+b,3.7),.027,12)
        cyl('bronze',(x,y+b,3.7),(x,y+b,3.52),.027,12)
        cyl('metal_d',(x-.56,y+b,3.7),(x-.55,y+b,3.57),.107,24)
        cyl('lamp',(x-.55,y+b,3.57),(x-.54,y+b,3.55),.092,24)


def coping(p,q,n):
    # Profiled kerbstones, including recessed joints and a chamfer to the road.
    a,b = Vector((*p,0)), Vector((*q,0))
    t = (b-a).normalized()
    face = Vector(n)
    count=max(1,round((b-a).length/1.16))
    step=(b-a).length/count
    for j in range(count):
        def section(offset):
            return [a+t*offset+face*d+UP*z for d,z in
                    ((-.144,ZP+.009),(-.012,ZP+.009),(.006,ZP-.009),(.006,ZA-.01),(-.144,ZA-.01))]
        l,r=section(j*step+.004),section((j+1)*step-.004)
        for k,normal in enumerate((UP,UP+face,face)):
            opoly('kerb',[l[k],r[k],r[k+1],l[k+1]],normal)
        opoly('kerb',l,-t)
        opoly('kerb',r,t)


def street_asphalt(x0,y0,x1,y1):
    # Split the asphalt at each well so the grate has actual openings.
    def surface(a,b,c,d):
        if c-a>.0001 and d-b>.0001:
            opoly('asph',[(a,b,ZA),(c,b,ZA),(c,d,ZA),(a,d,ZA)],(0,0,1))
    row = y0 in (30,-36) and y1-y0>=.54 and x1-x0>3
    if LOD or not row:
        surface(x0,y0,x1,y1)
        return
    wells = [x for x in (-47,-36,-18,-6,6,18) if x0+.6 < x < x1-.6]
    if not wells:
        surface(x0,y0,x1,y1)
        return
    a=y0+.045
    surface(x0,y0,x1,a)
    surface(x0,a+.43,x1,y1)
    prev=x0
    for x in wells:
        surface(prev,a,x-.39,a+.43)
        prev=x+.39
        box('black',(x-.39,a,ZA-.24),(x+.39,a+.43,ZA-.148))
        for d in (0,.383):
            box('metal_d',(x-.39,a+d,ZA-.15),(x+.39,a+d+.047,ZA+.003))
        for d in (-.39,.343):
            box('metal_d',(x+d,a+.047,ZA-.15),(x+d+.047,a+.383,ZA+.003))
        with part('p'):
            for i in range(14):
                q=x-.329+i*.049
                box('metal_d',(q,a+.047,ZA-.035),(q+.021,a+.383,ZA+.002))
                cyl('frame_d',(q+.0105,a+.047,ZA+.0005),(q+.0105,a+.383,ZA+.0005),.004,8)
            box('metal_d',(x-.343,a+.202,ZA-.06),(x+.343,a+.228,ZA-.008))
            for u in (-.365,.365):
                for v in (.023,.407):
                    cyl('frame_d',(x+u,a+v,ZA+.003),(x+u,a+v,ZA+.007),.012,6)
    surface(prev,a,x1,a+.43)


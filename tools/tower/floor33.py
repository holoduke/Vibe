# Floor 33 joinery and fittings. Executed by tower_inside.py with the tower geometry helpers.
def parquet(A, P, width, north0, north1):
    # WIDE OAK PLANKS (2026-12-21): boards 22 cm wide that run north - south, toward the glass, in random lengths
    # with staggered butt joints. Each board is its top (3 mm over the shell's floor) and a 3 mm bevel round it, so
    # every joint catches the light as a fine dark line. Three close tones; the grain runs along the board. Boards are
    # cut at the sloping glass line and left out where the bathroom's tiles lie.
    rnd = random.Random(3304)
    rows = 56
    pitch = width / rows
    slope = (north1 - north0) / width
    bev, top = 0.003, 0.003
    up = Vector((0, 0, 1))
    def put(g, pts, nrm, s, t):
        for k in range(1, len(pts) - 1):
            for q in (0, k, k + 1):
                a, b, z = pts[q]
                G.setdefault(A + g, []).append((Vector(P(a, b, z)), nrm[q] if isinstance(nrm, list) else nrm, (b + s, -a + t)))
    for i in range(rows):
        x, u = i * pitch, (i + 1) * pitch
        end = north0 + slope * u + 0.05                               # (the far end of this row: the glass line)
        y = 2.9 if x >= 9.0 else 0.0                                  # (the bathroom's block: its own floor)
        first = True
        while y < end:
            v = y + (rnd.uniform(0.3, 2.2) if first else rnd.uniform(1.2, 2.4))
            first = False
            shade = rnd.choice(('g_a_plank', 'g_a_plank', 'g_a_plank2', 'g_a_plank3'))
            s, t = rnd.uniform(0.0, 7.0), rnd.uniform(0.0, 7.0)
            lim = min(north0 + slope * x, north0 + slope * u)         # (below this the board is a plain rectangle)
            if v <= lim:
                x0, x1, y0, y1 = x + bev, u - bev, y + bev, v - bev
                put(shade, [(x0, y0, top), (x1, y0, top), (x1, y1, top), (x0, y1, top)], up, s, t)
                for (p, q, n) in (((x0, y0), (x1, y0), (0, -1)), ((x1, y0), (x1, y1), (1, 0)), ((x1, y1), (x0, y1), (0, 1)), ((x0, y1), (x0, y0), (-1, 0))):
                    out = Vector((n[0], n[1], 1.0)).normalized()
                    put(shade, [(p[0] + n[0] * bev, p[1] + n[1] * bev, 0.0), (q[0] + n[0] * bev, q[1] + n[1] * bev, 0.0), (q[0], q[1], top), (p[0], p[1], top)], [out, out, up, up], s, t)
            else:                                                     # (cut by the glass line: its top only)
                edge = [(x + bev, y + bev), (u - bev, y + bev), (u - bev, v - bev), (x + bev, v - bev)]
                poly = []
                for (a, b), (c, d) in zip(edge, edge[1:] + edge[:1]):
                    h, k = north0 + slope * a - b, north0 + slope * c - d
                    if h >= 0: poly.append((a, b, top))
                    if h * k < 0:
                        f = h / (h - k)
                        poly.append((a + f * (c - a), b + f * (d - b), top))
                if len(poly) >= 3: put(shade, poly, up, s, t)
            y = v


def floor_mat(A, P, x0, y0, x1, y1, g='g_a_rug2', edge='g_black', h=0.006):
    """An entry mat lying in a slim black edge: flat, 6 mm, never a collider (the door's leaves sweep over it)."""
    e = 0.010
    for (g_, a, b, c, d, z) in ((edge, x0, y0, x1, y1, h - 0.001), (g, x0 + e, y0 + e, x1 - e, y1 - e, h)):
        quad(A + g_, P(a, b, z), P(c, b, z), P(c, d, z), P(a, d, z))
    for (a, b, c, d) in ((x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)):
        quad(A + edge, P(a, b, 0.0), P(c, d, 0.0), P(c, d, h - 0.001), P(a, b, h - 0.001))


def rug(A, P, x0, y0, x1, y1, g='g_a_rug', band='g_a_rug2', h=0.012):
    """A rug 12 mm thick: a flat field, an edge that rolls down to the floor, a bound border inside it. No fringes."""
    r = 0.012
    up = Vector((0, 0, 1))
    quad(A + g, P(x0 + r, y0 + r, h), P(x1 - r, y0 + r, h), P(x1 - r, y1 - r, h), P(x0 + r, y1 - r, h))
    for (p, q, n) in (((x0 + r, y0 + r), (x1 - r, y0 + r), (0, -1)), ((x1 - r, y0 + r), (x1 - r, y1 - r), (1, 0)),
                      ((x1 - r, y1 - r), (x0 + r, y1 - r), (0, 1)), ((x0 + r, y1 - r), (x0 + r, y0 + r), (-1, 0))):
        out = Vector((n[0], n[1], 0.35)).normalized()
        a, b = P(p[0] + n[0] * r, p[1] + n[1] * r, 0.0), P(q[0] + n[0] * r, q[1] + n[1] * r, 0.0)
        c, d = P(q[0], q[1], h), P(p[0], p[1], h)
        tri(A + band, a, b, c, (out, out, up)); tri(A + band, a, c, d, (out, up, up))
    i0, i1, z = 0.012, 0.055, h + 0.0008                              # (the binding: a band just inside the edge)
    for (a, b, c, d) in ((x0 + i0, y0 + i0, x1 - i0, y0 + i1), (x0 + i0, y1 - i1, x1 - i0, y1 - i0), (x0 + i0, y0 + i1, x0 + i1, y1 - i1), (x1 - i1, y0 + i1, x1 - i0, y1 - i1)):
        quad(A + band, P(a, b, z), P(c, b, z), P(c, d, z), P(a, d, z))


def furnish(A, P, fb, soft, desk, door, width):
    brass, oak, ink = 'g_t_brass', 'g_a_veneer', 'g_a_dark'
    iron = 'g_a_steel'                                                # (black steel: the kitchen's and the entry's metal - it was brass)
    cream, teal, clay = 'g_a_pot', 'g_glaze', 'g_a_art1'
    def rod(g, a, b, r, end=None, n=18):
        cyl(A+g, P(*a), P(*b), r, n, r1=end)
    def disc(g, x,y,z, r,h, end=None, n=32):
        rod(g, (x,y,z), (x,y,z+h), r,end,n)
    def arc(g, x,y,z, rx,ry, start,end,r, steps=10):
        def at(t): return (x+rx*math.cos(t), y+ry*math.sin(t), z)
        # Swept bentwood rails and stool footrests with continuous joins.
        for i in range(steps*3):
            u,v = (start+(end-start)*k/(steps*3) for k in (i,i+1))
            def section(t,j):
                a = TAU*j/10
                nx,ny = math.cos(a)*math.cos(t),math.cos(a)*math.sin(t)
                return P(x+rx*math.cos(t)+r*nx,y+ry*math.sin(t)+math.copysign(r,ry)*ny,z+r*math.sin(a))
            for j in range(10):
                pts = (section(u,j),section(v,j),section(v,j+1),section(u,j+1))
                quad(A+g,*(pts if ry>0 else pts[::-1]))
        if end-start < TAU:
            for t in (start,end):
                ball(A+g,P(*at(t)),r,seg=12,rings=6)
    def cup(x,y,z,g):
        disc(g,x,y,z,.035,.085,.044)
        disc('g_t_leather',x,y,z+.085,.038,.001)
        arc(g,x,y,z+.086,.042,.042,0,TAU,.0025,10)
        for i in range(14):
            def handle(j):
                t = j*math.pi/14
                return (x+.038+.03*math.sin(t),y,z+.045+.026*math.cos(t))
            rod(g,handle(i),handle(i+1),.005,n=10)

    # THE KITCHEN'S FRONTS (2026-12-21): flat and handle-less. Base units in the dark veneer under a black finger
    # groove that runs below the worktop; wall units in greige lacquer up to 2.50 m, opened from their lower edge.
    fb(iron,(.12,.12,.003),(3.43,.58,.1))
    fb(iron,(.12,.58,.003),(.58,2.55,.1))
    for a,b in ((.67,1.4),(2.2,2.62),(2.62,3.49)):
        levels = (.12,.37,.60,.84) if b <= 2.62 else (.12,.84)
        for lo,hi in zip(levels, levels[1:]):
            fb('g_a_veneer',(a+.003,.65,lo),(b-.003,.672,hi-.006))
    box(A+'g_black',P(.67,.65,.836),P(3.49,.664,.88))
    fb('g_a_veneer',(3.5,.05,.1),(3.522,.672,.88))                    # (the run's end panel)
    for i in range(6):
        x = .06+i*.573
        fb('g_a_lacq',(x,.4,1.505),(x+.569,.422,2.495))
    fb('g_a_lacq',(3.5,.05,1.5),(3.522,.422,2.5))
    # (the stone slab behind the worktop, z 0.92 .. 1.50, is the splashback: the teal mosaic that lay on it is gone)
    for a,b in ((.4,1.4),(2.2,3.48)):
        fb('g_h_cove',(a,.34,1.485),(b,.36,1.5))
        LAMPS_IN.append(P((a+b)/2,.33,1.45)+(.16,'spot 0 -1 0.25 42 74','wash'))
    for x in (1.5,2.1):
        rod('g_metal',(x,.66,.70),(x,.7,.70),.011)
        rod('g_metal',(x,.66,.76),(x,.683,.76),.027)
    for i in range(31):
        x = 1.815+i*.045
        fb(oak,(x,2.45,.09),(x+.026,2.462,.89))
    fb(iron,(1.8,2.45,.067),(3.2,2.466,.081))
    for x in (2.1,2.9):
        arc(iron,x,2.95,.23,.145,.145,0,TAU,.008,8)
        rod(iron,(x,2.95,.23),(x,2.805,.23),.008)
        disc(ink,x,2.95,.59,.04,.034,.165)
        soft('g_t_leather',(x-.19,2.76,.62),(x+.19,3.14,.705),puff=.008)
        for side in (-.15,.15):
            rod(iron,(x+side,3.08,.61),(x+side,3.14,.86),.010)
        soft('g_t_leather',(x-.19,3.10,.78),(x+.19,3.17,.92),lean=(0,.025))
    # Coffee station and open shelves on the return.
    fb(ink,(.1,1.72,.92),(.49,2.18,.97))
    fb('g_metal',(.1,1.72,.97),(.25,2.18,1.28))
    fb(ink,(.14,1.72,1.18),(.45,2.18,1.30))
    for y in (1.84,2.06):
        disc('g_metal',.35,y,1.13,.043,.05)
        rod('g_metal',(.45,y,1.24),(.473,y,1.24),.029)
        cup(.35,y,.97,cream)
    for z in (1.53,1.94):
        fb(oak,(.005,.68,z),(.287,2.54,z+.035))
        for y in (.78,2.43):
            fb(iron,(.005,y,z-.13),(.017,y+.026,z))
            rod(iron,(.015,y,z-.12),(.23,y,z),.007)
        for i,g in enumerate((cream,'g_a_planter',cream,'g_a_throw')):
            y = .88+i*.213
            h = (.17,.23,.19,.15)[i]
            disc(g,.145,y,z+.035,.079,h)
            disc(oak,.145,y,z+.035+h,.081,.017)
        for i in range(5): disc(cream,.145,2.09,z+.035+.022*i,.086,.02,.119)
    # (the dining chairs, the table and its pendant are apt_furniture.py's; the vase of flowers stands on the table)
    disc(teal,6.45,4.35,.74,.064,.172,.095)
    disc(teal,6.45,4.35,.912,.095,.071,.036)
    for i in range(7):
        a = i*2.4
        tip = (6.45+.124*math.cos(a),4.35+.123*math.sin(a),1.20+.066*math.sin(3*a))
        rod('g_plant_d',(6.45,4.35,.976),tip,.003,n=5)
        ball(A+'g_a_art3',P(*tip),.014,seg=8,rings=5)
        for j in range(8):
            t = a+j*TAU/8
            def petal(u,v):
                r = .009+.043*u
                w = .016*math.sin(math.pi*u)*v
                return P(tip[0]+r*math.cos(t)-w*math.sin(t),tip[1]+r*math.sin(t)+w*math.cos(t),
                         tip[2]+.021*u*u+.005*v*v+.006*u*math.cos(t*3))
            for k in range(5):
                for v in (-1,0):
                    quad2(A+('g_a_art3' if i%2 else clay),petal(k/5,v),petal((k+1)/5,v),
                          petal((k+1)/5,v+1),petal(k/5,v+1))

    # A walnut media wall and matching headboard surround. Leave the art
    # proud of the battens and keep the window corners open for curtains.
    for left, start, count in ((True,3.43,32),(False,4.0,48)):
        x = 0 if left else width
        sign = 1 if left else -1
        # (the slats stand on a black backing, as on an acoustic panel: the pale wall no longer shows between them)
        quad2(A+'g_a_steel',P(x+sign*.004,start,.015),P(x+sign*.004,start+count*.08-.019,.015),P(x+sign*.004,start+count*.08-.019,3.19),P(x+sign*.004,start,3.19))
        for i in range(count):
            y = start+i*.08
            # (a slat: its face and two cheeks, plain quads - they were rolled-edge solids of 190 triangles each)
            a, b = x, x+sign*.032
            quad2(A+'g_a_veneer',P(b,y,.015),P(b,y+.061,.015),P(b,y+.061,3.19),P(b,y,3.19))
            quad2(A+'g_a_veneer',P(a,y,.015),P(b,y,.015),P(b,y,3.19),P(a,y,3.19))
            quad2(A+'g_a_veneer',P(a,y+.061,.015),P(b,y+.061,.015),P(b,y+.061,3.19),P(a,y+.061,3.19))
        fb(iron,(x,start,3.19),(x+sign*.105,start+count*.08,3.22))
        fb('g_h_cove',(x+sign*.07,start,3.22),(x+sign*.095,start+count*.08,3.235))
        for y in (start+.62,start+count*.08-.62):
            LAMPS_IN.append(P(x+sign*.15,y,3.27)+(.23,f'spot {sign*.45} 0.9 0 55 80','wash'))
    # Study chair, five casters, laptop keys and the resident's sketchbooks.
    cy = desk-.41
    disc(ink,5.42,cy,.108,.043,.19)
    disc('g_metal',5.42,cy,.298,.029,.126)
    disc(ink,5.42,cy,.412,.082,.043,.14)
    for i in range(5):
        a = i*TAU/5
        x,y = 5.42+.26*math.cos(a),cy+.26*math.sin(a)
        rod('g_metal',(5.42,cy,.144),(x,y,.074),.021)
        rod(ink,(x-.025,y,.041),(x+.025,y,.041),.038)
    cup(5.83,desk+.186,.76,clay)
    for i,g in enumerate((teal,ink,clay)):
        z = .76+i*.038
        fb(g,(5.76,desk+.39,z),(6.03,desk+.68,z+.037))
        fb('g_a_canvas',(5.77,desk+.387,z+.004),(6.02,desk+.4,z+.032))
    # Entry casing, hat pegs and skirting. Keep both leaves' sweep free.
    for x in (door-.96,door+.875):
        fb('g_a_veneer',(x,0,.003),(x+.085,.054,2.28))
    fb('g_a_veneer',(door-.96,0,2.18),(door+.96,.054,2.28))
    # THE ENTRY WALL east of the door (2026-12-21): full-height flush panels of the slat walls' dark veneer in three
    # modules with 5 mm shadow gaps, up to the soffit; the hat pegs and their steel rail stand on them. (They were two
    # sheets of pale veneer: the texture's repeat showed and the tone was the old orange.) Each module takes the
    # veneer from another place of the sheet.
    pw = (6.90-(door+.96))/3
    for k in range(3):
        a = door+.96+k*pw
        xa, xb = a+.0025, a+pw-.0025
        quv(A+'g_a_veneer',[P(xb,.03,.02),P(xa,.03,.02),P(xa,.03,3.30),P(xb,.03,3.30)],[(.37*k+u,.53*k+v) for (u,v) in ((pw,.02),(0,.02),(0,3.30),(pw,3.30))],(0,1,0))
        for xx in (a+.0025,a+pw-.0025):
            quad2(A+'g_a_veneer',P(xx,.012,.02),P(xx,.03,.02),P(xx,.03,3.30),P(xx,.012,3.30))
    box(A+'g_black',P(door+.96,.0,.0),P(6.90,.012,3.30))
    for x in (5.91,6.14,6.37,6.60):
        rod(iron,(x,.03,1.637),(x,.145,1.69),.012,.022)
    # ONE SKIRTING PROFILE: 70 mm high, 12 mm proud, wherever a painted wall meets the floor.
    def skirt(a,b):
        box(A+'g_a_veneer',P(min(a[0],b[0]),min(a[1],b[1]),.003),P(max(a[0],b[0]),max(a[1],b[1]),.073))
    skirt((3.5,0),(door-.96,.012))
    skirt((9.02,0),(9.008,1.68)); skirt((9.02,2.72),(9.008,2.90))
    skirt((0,5.99),(.012,6.50))
    skirt((width,3.5),(width-.012,4.0)); skirt((width,7.84),(width-.012,10.50))
    # THE SOUTH SOFFIT: a dropped plaster band over the kitchen run and the entrance, its lip carrying a line of light
    # that washes the ceiling. It stops at the bathroom's block.
    box(A+'g_b_ceil',P(0,0,3.30),P(9.02,.50,3.58))
    box(A+'g_b_ceil',P(0,.50,3.30),P(9.02,.58,3.36))
    box(A+'g_h_cove',P(.02,.51,3.36),P(9.0,.53,3.375))
    for x in (1.6,4.6,7.6):
        LAMPS_IN.append(P(x,.60,3.34)+(.28,'spot 0 0.8 -0.6 58 84','wash'))


def portals(H, faces, wb, at, facing):
    # All detailing stays on the fixed surround, clear of the animated doors.
    for index,fc in enumerate(faces):
        if index not in (2,3,5): continue
        for i,(a,b) in enumerate(fc[-1]):
            home = index == 5
            number = 3304 if home else (3301 if index == 2 else 3305)+i
            def panel(g,u,v,z,h,d,e):
                wb(fc,H+g,u,v,FLZ+z,FLZ+h,d,e)
            for x in (a-.148,b+.098):
                panel('g_walnut',x,x+.05,.01,2.318,.002,.048)
                panel('g_t_brass',x+.019,x+.031,.01,2.318,.048,.053)
                panel('g_t_brass',x-.006,x+.056,.01,.163,.053,.063)
            panel('g_walnut',a-.098,b+.098,2.186 if home else 2.234,2.318,.001,.055)
            panel('g_t_brass',a-.175,b+.175,2.318,2.341,.002,.085)
            panel('g_h_cove',a-.096,b+.096,2.302,2.314,.055,.061)
            u = b+.33 if index != 3 else a-.36
            panel('g_t_brass',u-.159,u+.159,1.374,1.62,.001,.022)
            panel('g_a_dark',u-.15,u+.15,1.383,1.611,.022,.031)
            text(H+'g_t_brass',str(number),.104,at(fc,u,.037,FLZ+1.462),facing(fc),depth=.005)
            if home:
                panel('g_a_dark',u-.06,u+.06,1.08,1.32,.002,.032)
                for z,g,r in ((1.26,'g_metal',.023),(1.26,'g_black',.017),(1.15,'g_h_shade',.029),(1.15,'g_t_brass',.023)):
                    d = .04 if g in ('g_black','g_t_brass') else .032
                    cyl(H+g, at(fc,u,d,FLZ+z), at(fc,u,d+.008,FLZ+z),r,12)
                x = (a+b)/2
                LAMPS_IN.append(at(fc,x,.52,FLZ+2.42)+(.42,'spot 0 -0.85 -0.53 36 65'))
                for k in range(11):
                    p = x+(k-5)*.123
                    h = .07+.12*(1-abs(k-5)/5)
                    panel('g_t_brass',p-.012,p+.012,2.37,2.37+h,.001,.017)


def runner_weave(H,x0,y0,x1,y1):
    # Nested diamonds woven into the runner. Only top faces are needed.
    along = x1-x0 > y1-y0
    length = max(x1-x0,y1-y0)
    count = int(length/1.16)
    for i in range(count):
        def pt(u,v):
            u += length*(i+.5)/count
            x,y = (x0+u,(y0+y1)/2+v) if along else ((x0+x1)/2-v,y0+u)
            return (x,y,FLZ+.008)
        for r,w,g in ((.51,.031,'g_a_rug2'),(.405,.013,'g_h_runb'),(.12,.06,'g_h_runb')):
            corners = [(1,0),(0,1.6),(-1,0),(0,-1.6),(1,0)]
            for (a,b),(c,d) in zip(corners,corners[1:]):
                quad(H+g,pt(a*r,b*r),pt(c*r,d*r),pt(c*(r-w),d*(r-w)),pt(a*(r-w),b*(r-w)))

# Close furniture on floor 33. Dimensions in metres, Z up. These surfaces
# share the apartment visibility set, materials and existing collision hulls.
def suite_edges(A, P):
    def shell(g, a, b, radius, bevel, frame=P, corners=5):
        cx, cy = [(a[k]+b[k])*.5 for k in (0,1)]
        hx, hy = [(b[k]-a[k])*.5 for k in (0,1)]
        assert min(hx,hy) >= radius > bevel > 0 and b[2]-a[2] > 2*bevel
        # Flat caps, rolled edges, vertical band. Transform normals with the
        # same orthonormal basis as the points (also used on the laptop lid).
        origin = Vector(frame(0,0,0))
        axes = [Vector(frame(*d))-origin for d in ((1,0,0),(0,1,0),(0,0,1))]
        perimeter = []
        for i,(sx,sy) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
            for j in range(corners+1):
                t = (i+j/corners)*TAU/4
                perimeter.append((cx+sx*(hx-radius),cy+sy*(hy-radius),math.cos(t),math.sin(t)))
        last = None
        for sign,z in ((-1,a[2]+bevel),(1,b[2]-bevel)):
            for step in (range(-2,1) if sign < 0 else range(3)):
                c,s = math.cos(step*TAU/8),math.sin(step*TAU/8)
                r = radius-bevel+bevel*c
                ring = [(frame(x+r*u,y+r*v,z+bevel*s),axes[0]*(u*c)+axes[1]*(v*c)+axes[2]*s)
                        for x,y,u,v in perimeter]
                for i,(q,n) in enumerate(ring):
                    p,m = ring[i-1]
                    if last:
                        l,nl = last[i-1]
                        h,nh = last[i]
                        tri(A+g,l,h,q,(nl,nh,n))
                        tri(A+g,l,q,p,(nl,n,m))
                    if abs(step)==2:
                        tri(A+g,frame(cx,cy,z+bevel*s),*( (p,q) if sign>0 else (q,p) ))
                last = ring
    return shell


def workstation(A,P,fb,desk,shell):
    ink, alloy, black = 'g_a_dark','g_metal','g_black'
    def D(x,y,z):
        return P(5.40+x,desk+y,.76+z)
    def plate(g,a,b,r,e,n=5):
        shell(g,a,b,r,e,D,n)
    # Leather blotter, raised feet, separate base casting and palm rest.
    plate('g_t_leather',(-.32,.08,0),(.31,.60,.004),.025,.001)
    plate(black,(-.193,.218,.004),(.193,.51,.008),.015,.001)
    plate(alloy,(-.20,.21,.007),(.20,.52,.021),.015,.003,8)
    plate(ink,(-.176,.338,.020),(.176,.496,.022),.008,.0006)
    plate(ink,(-.076,.221,.020),(.076,.326,.022),.007,.0006)
    plate(alloy,(-.074,.223,.021),(.074,.324,.0226),.006,.0005)
    # Six rows of individual chiclet keys. The long keys span multiple pitches.
    rows = [
        [(1,'')]*14,
        [(1,k) for k in '1234567890-=']+[(2,'')],
        [(1.5,'')]+[(1,k) for k in 'QWERTYUIOP[]']+[(.5,'')],
        [(1.75,'')]+[(1,k) for k in 'ASDFGHJKL;']+[(2.25,'')],
        [(2.25,'')]+[(1,k) for k in 'ZXCVBNM,./']+[(1.75,'')],
        [(1.25,''),(1.25,''),(1.5,''),(5,''),(1.5,''),(1.5,''),(1,''),(1,'')]]
    for i,row in enumerate(rows):
        x,y = -.168,.478-i*.026
        for units,label in row:
            w = units*.024
            plate(black,(x+.001,y-.010,.021),(x+w-.001,y+.010,.025),.003,.0009,2)
            if label:
                text(A+'g_a_pot',label,.009,D(x+w/2,y-.003,.0254),'U',depth=0)
            x += w
    for s in (-1,1):
        for j in range(17):
            y = .35+j*.008
            x = .181 if s > 0 else -.191
            quad(A+ink,D(x,y,.0214),D(x+.010,y,.0214),D(x+.010,y+.003,.0214),D(x,y+.003,.0214))
        for lo,hi,g in ((.104,.156,ink),(.115,.145,alloy)):
            cyl(A+g,D(s*lo,.517,.024),D(s*hi,.517,.024),.009 if g==ink else .0095,24)
        for y in (.39,.43,.47):
            fb(black,(5.40+s*.2-.0006,desk+y,.771),(5.40+s*.2+.0006,desk+y+.021,.778))
    # A canted lid, camera lens and recessed luminous display. Screen-space
    # art is made from the same material batches as the rest of the room.
    tilt = math.radians(14)
    c,s = math.cos(tilt),math.sin(tilt)
    def L(x,y,z):
        return D(x,.518+y*s-z*c,.023+y*c+z*s)
    shell(alloy,(-.20,0,-.008),(.20,.253,.001),.012,.002,L,8)
    shell(black,(-.198,.002,0),(.198,.251,.003),.011,.001,L,7)
    def rect(g,x,y,w,h,d):
        quad(A+g,L(x,y,d),L(x+w,y,d),L(x+w,y+h,d),L(x,y+h,d))
    def dot(g,x,y,r,d,n=36):
        for j in range(n):
            def rim(k):
                return L(x+r*math.cos(TAU*k/n),y+r*math.sin(TAU*k/n),d)
            tri(A+g,L(x,y,d),rim(j),rim(j+1))
    rect('g_a_art2',-.19,.015,.38,.222,.0035)
    dot(alloy,0,.244,.003,.0036)
    dot('g_glaze',0,.244,.002,.004)
    dot('g_a_art3',.088,.163,.044,.0041,64)
    # Layered coastal ridges and a reflection on the bay.
    for layer,g in enumerate(('g_glaze',ink,black)):
        def ridge(i):
            x = i/80
            return .09 + (.042*math.cos(6*x+layer*.71)+.011*math.sin(21*x+layer)+
                          .003*math.sin(66*x)+.0015*math.cos(136*x))*(1-.18*layer)-layer*.015
        for i in range(80):
            x,d = -.19+i*.00475,.0047+layer*.0006
            quad(A+g,L(x,.015,d),L(x+.00475,.015,d),L(x+.00475,ridge(i+1),d),L(x,ridge(i),d))
    rect('g_glaze',-.19,.015,.38,.032,.0064)
    for i in range(7):
        rect('g_a_art3',.056+.009*math.sin(i*4),.021+i*.004,.029+i*.003,.001,.0069)
    rect(black,-.19,.224,.38,.013,.004)
    for i in range(4):
        rect('g_lcd',.163+i*.005,.227,.003,.002+i*.0017,.0046)
    for i,g in enumerate(('g_lcd','g_a_art3','g_a_art1','g_a_canvas','g_glaze','g_lcd','g_a_art3')):
        dot(g,-.06+i*.02,.028,.007,.0076,16)
    # Mouse, wheel, writing pen and shade trim.
    sculpt(A+alloy,[(D(0,0,z)[2],circ(r,12,r*1.7)) for z,r in
                    ((.004,.028),(.008,.037),(.029,.033),(.043,.024),(.046,.012))],
           at=D(.25,.275,0)[:2],level=2)
    cyl(A+ink,D(.246,.293,.040),D(.254,.293,.040),.007,16)
    cyl(A+ink,D(-.275,.15,.010),D(-.245,.36,.010),.006,16)
    cyl(A+'g_t_brass',D(-.245,.36,.010),D(-.243,.375,.010),.006,16,r1=.001)
    for z,r in ((1.10,.101),(1.255,.054)):
        cyl(A+'g_t_brass',P(4.85,desk+.55,z),P(4.85,desk+.55,z+.006),r,36)


def suite_details(A,P,fb,desk,shell,smx,smy,SB):
    oak,brass,metal,ink = 'g_walnut','g_t_brass','g_metal','g_a_dark'
    def rod(g,p,q,r,n=20,end=None):
        cyl(A+g,P(*p),P(*q),r,n,r1=end)
    def ring(g,x,y,z,r,h,t,n=36):
        rod(g,(x,y,z),(x,y,z+h),r,n,t)
    def sweep(g,curve,r,side,seg=10):
        # Continuous circular section around a planar bend. Share the
        # normals at every joint so the chrome reflects uninterrupted lines.
        pts = [Vector(P(*p)) for p in curve]
        prev = None
        for i,p in enumerate(pts):
            tangent = (pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized()
            u = Vector(side)
            v = tangent.cross(u)
            ns = [u*math.cos(TAU*k/seg)+v*math.sin(TAU*k/seg) for k in range(seg)]
            band = [(p+r*n,n) for n in ns]
            if prev:
                for j,(b,nb) in enumerate(band):
                    a,na = band[j-1]
                    l,nl = prev[j-1]
                    h,nh = prev[j]
                    tri(A+g,l,h,b,(nl,nh,nb))
                    tri(A+g,l,b,a,(nl,nb,na))
            prev = band
    # Swan neck mixer, spray head, drain strainer and lever.
    cy = (smy+.11)*.5
    R = cy-.11
    curve = [(smx,.11,.93)] + [(smx,cy-R*math.cos(t),1.166+R*math.sin(t))
                               for t in (math.pi*i/32 for i in range(33))]
    sweep(metal,curve,.012,(1,0,0),16)
    for y,z,h,r in ((.11,.935,.10,.022),(smy,1.116,.056,.019),(smy,1.112,.006,.016)):
        ring(metal,smx,y,z,r,h,r)
    ring(ink,smx,smy,1.111,.014,.002,.014)
    for i in range(10):
        t = i*TAU/10
        x,y = smx+.021*math.cos(t),smy+.021*math.sin(t)
        ring(metal,x,y,SB+.005,.002,.001,.002,8)
    # Countertop still life. Oiled board with a score at each end, lemons,
    # glass oil bottles with shoulders, labels and brass pouring caps.
    for y in (.186,.48):
        fb(oak,(2.305,y,.94),(2.615,y+.004,.941))
    for i in range(2):
        ball(A+'g_a_art3',P(2.40+i*.107,.29+i*.068,.979),.04,sx=1.18,seg=22,rings=12)
    for i,g in enumerate(('g_glaze','g_t_leather','g_glaze')):
        x,y = 3.39,.169+i*.16
        h = .22+.038*(i%2)
        sculpt(A+g,[(P(0,0,.92+z)[2],circ(r,12)) for z,r in
                    ((0,.048),(.01,.055),(h-.025,.055),(h,.053),(h+.023,.021),
                     (h+.035,.018),(h+.105,.018))],at=P(x,y)[:2],level=1)
        ring('g_a_canvas',x,y,.971,.056,.076,.056)
        ring(brass,x,y,1.015+h,.021,.036,.021)
    # Kettle handle and spout, oven rail, extractor baffles and island trim.
    sweep(ink,[(.35,1.25+.102*math.cos(t),1.044+.175*math.sin(t))
               for t in (math.pi*i/22 for i in range(23))],.012,(1,0,0))
    rod(metal,(.393,1.25,.98),(.497,1.25,1.107),.041,24,.023)
    rod(ink,(.497,1.25,1.107),(.499,1.25,1.11),.017)
    for x in (1.51,2.09):
        rod(metal,(x,.67,.626),(x,.728,.626),.012)
    rod(metal,(1.47,.728,.626),(2.13,.728,.626),.014)
    for i in range(19):
        x = 1.48+i*.035
        fb(ink,(x,.096,1.416),(x+.014,.433,1.42))
    for x in (1.46,2.14):
        ring('g_a_lampw',x,.46,1.415,.025,.005,.025)
    for x in (1.95,2.5,3.05):
        ring(brass,x,2.22,2.18,.042,.063,.029)
        ring(brass,x,2.22,2.046,.092,.008,.092)
        ring(ink,x,2.22,3.54,.065,.037,.065)
    # Glassware on the island with flared stems and a lip.
    for x in (2.86,3.08):
        for z,r,h,r2 in ((.96,.053,.006,.049),(.966,.009,.099,.005),
                         (1.065,.009,.036,.047),(1.101,.047,.061,.041)):
            ring('g_glaze',x,2.22,z,r,h,r2)
        ring(brass,x,2.22,1.162,.042,.003,.042)
    # Rounded work chair arms, brass pivots and a leather spine.
    for sign in (-1,1):
        x = 5.42+sign*.252
        rod(metal,(5.42+sign*.19,desk-.41,.445),(x,desk-.41,.46),.017)
        rod(metal,(x,desk-.41,.46),(x,desk-.41,.65),.014)
        shell('g_t_leather',(x-.026,desk-.55,.645),(x+.026,desk-.275,.682),.022,.009)
        rod(brass,(x-.021,desk-.41,.607),(x+.021,desk-.41,.607),.018)
    shell(ink,(5.378,desk-.722,.54),(5.465,desk-.67,.88),.021,.009)
    # Trim on the floor lamp and a reading switch under its shade.
    for z,r in ((.02,.148),(1.49,.172),(1.80,.112)):
        ring(brass,4.5,6.4,z,r,.008,r)
    rod(brass,(4.56,6.4,1.56),(4.56,6.4,1.35),.002,8)
    ball(A+brass,P(4.56,6.4,1.35),.012,seg=12,rings=8)
    # Matching floating nightstands and pleated silk shades.
    for y in (4.65,7.35):
        shell(oak,(11.79,y-.25,.154),(12.32,y+.25,.505),.029,.012)
        shell('g_t_marble',(11.765,y-.262,.505),(12.33,y+.262,.538),.035,.007)
        for z in (.17,.33):
            shell('g_a_wood',(11.77,y-.235,z),(11.799,y+.235,z+.149),.012,.004)
            rod(brass,(11.77,y,z+.08),(11.727,y,z+.08),.018)
        ring(brass,12.05,y,.538,.109,.024,.094)
        ring(brass,12.05,y,.562,.014,.444,.014)
        ring('g_a_lampw',12.05,y,.827,.103,.155,.077)
        for i in range(96):
            def shade(j,h):
                t = j*TAU/96
                r = .161-h*.043+(j%2)*.009
                return P(12.05+r*math.cos(t),y+r*math.sin(t),.787+h*.245)
            quad2(A+'g_a_linen',shade(i,0),shade(i+1,0),shade(i+1,1),shade(i,1))
        for z,r in ((.782,.17),(1.032,.128)):
            ring(brass,12.05,y,z,r,.007,r,48)
        LAMPS_IN.append(P(12.05,y,.751)+(.29,'spot 0 -1 0 42 74','wash'))
    # Channel stitching and covered buttons in the padded headboard.
    for j in range(13):
        y = 5.1+j*.15
        rod('g_t_leather',(12.16,y,.57),(12.16,y,1.09),.005,8)
        for z in (.76,.97):
            rod('g_a_head',(12.145,y,z),(12.177,y,z),.018,16)
    # Woven runner crossing the duvet with an undulating hem over both sides.
    def cloth(i,j):
        u,v = i/24,j/64
        theta = math.pi*.5*max(0,(abs(v-.5)-.38)/.12)
        sign = -1 if v<.5 else 1
        y = 6+sign*(min(abs(v-.5),.38)*2.34+.121*math.sin(theta))
        wave = .009*math.sin(24*u+5*v)+.004*math.sin(53*u-9*v)
        return P(10.24+.52*u+.012*math.sin(v*11),y+wave*math.sin(theta),
                 .642+wave-.23*(1-math.cos(theta)))
    for i in range(24):
        g = 'g_a_cushion' if i in (1,3,20,22) else 'g_a_throw'
        for j in range(64):
            quad(A+g,cloth(i,j),cloth(i+1,j),cloth(i+1,j+1),cloth(i,j+1))
        for j in (0,64):
            p = Vector(cloth(i,j))
            cyl(A+'g_a_throw',p,p+Vector((.004,0,-.061-.011*math.cos(i*3))),.003,6)
    # Two-tone drawer fronts, an inset handle and indicator on the receiver.
    fb('g_lcd',(.426,4.76,.532),(.427,4.82,.542))
    rod(metal,(.42,5.08,.531),(.432,5.08,.531),.021,32)
    # Upholstery welting on seat edges, speakers and a remote on the low table.
    for y in (3.85,4.81):
        sweep('g_a_head',[(3.33,y+.07,.485),(3.33,y+.86,.485)],.004,(0,0,1),8)
    shell(ink,(2.387,4.48,.37),(2.45,4.675,.39),.015,.005)
    for i in range(3):
        for j in range(5):
            ring('g_a_pot' if j==4 else 'g_black',2.4+i*.018,4.515+j*.027,.39,.006,.003,.006,12)
    for y in (3.93,5.67):
        for i in range(4):
            t = TAU*(i+.5)/4
            a,b = y+.079*math.cos(t),.602+.079*math.sin(t)
            rod(brass,(.35,a,b),(.354,a,b),.004,10)
    # A stack of records beneath the screen, with individually recessed doors.
    for i in range(3):
        y = 3.717+i*.73
        shell(oak,(.50,y,.145),(.526,y+.70,.47),.011,.005)
        rod(brass,(.529,y+.22,.41),(.529,y+.48,.41),.008)
    for i in range(7):
        z = .5+i*.013
        fb(('g_a_art2','g_a_wood','g_a_rug2')[i%3],(.131,4.1,z),(.445,4.42,z+.012))

def island_print(A,point,width,height,variant):
    # A set of original coastal prints, each with a separate palette and horizon.
    def uv(x,y,z):
        return point(width*x,height*y,z*.0014)
    def rect(g,x0,y0,x1,y1,z):
        quad(A+g,uv(x0,y0,z),uv(x1,y0,z),uv(x1,y1,z),uv(x0,y1,z))
    def sun(x,y,r,z):
        def rim(i):
            t = i*TAU/72
            return uv(x+r*math.cos(t)*height/width,y+r*math.sin(t),z)
        for i in range(72):
            tri(A+'g_a_art3',uv(x,y,z),rim(i),rim(i+1))
    sky,sea,ridge = [('g_a_art2','g_glaze','g_a_dark'),('g_a_art1','g_a_art2','g_glaze'),
                     ('g_glaze','g_a_dark','g_a_art2')][variant]
    rect(sky,0,0,1,1,0)
    x = [.68,.32,.5][variant]
    sun(x,.64,.20,1)
    rect(sea,0,0,1,.43,2)
    for i in range(17):
        w = .032+.08*i/17
        a = x+.034*math.sin(i*12.23)
        rect('g_a_art3',a-w,.41-i*.019,a+w,.415-i*.019,3)
    # Layered silhouettes cut into the sea at different depths.
    for j,g in enumerate((ridge,'g_a_dark','g_black')):
        def top(u):
            return (.49-.145*j+.18*math.cos(5.3*u+variant*2+j*.64)
                    +.048*math.sin(22*u+variant+j)+.016*math.cos(74*u)+.007*math.cos(197*u))
        def hill(u,t):
            base = .35-.161*j
            return uv(u,max(base+.002,top(u)) if t else base,j+4)
        for i in range(110):
            l,r = i/110,(i+1)/110
            if max(top(l),top(r)) < .35-.161*j: continue
            quad(A+g,hill(l,0),hill(r,0),hill(r,1),hill(l,1))
    # Flock in the upper third.
    for i in range(5):
        cx,cy = .82-x*.72+i*.046,.775+.06*math.sin(i*4)
        for d in (-1,1):
            quad2(A+'g_black',uv(cx,cy,8),uv(cx+d*.012,cy+.023,8),
                  uv(cx+d*.024,cy+.026,8),uv(cx+d*.012,cy+.016,8))


def foliage(A,tip,d,sd,length,width,k):
    # A tapered leaf with a central crease and rolled edges.
    def blade(i,j):
        u,v = i/12,j/3
        arc = math.sin(math.pi*u)
        half = width*.55*arc**.72
        fold = .061*arc-.082*u*u-.032*abs(v)*arc+.005*math.sin(17*u+k)*v
        return tip+d*(length*u)+sd*(v*half)+Vector((0,0,fold))
    for i in range(12):
        for j in range(-3,3):
            g = 'g_plant_d' if (k%3==0 or j<0) else 'g_plant'
            quad2(A+g,blade(i,j),blade(i+1,j),blade(i+1,j+1),blade(i,j+1))
        cyl(A+'g_plant',blade(i,0),blade(i+1,0),.002,5,caps=False)

"""Vibe Tower ground floor, built before the shaft by make_tower.py.

Blender X is east, Y is north. Looking in through the main doors +Y is
right. Keep both approaches to the lift bank and the Winter Garden clear.
"""

def build_lobby():
    bronze, gold, pearl = 'g_t_frame', 'g_lob_gold', 'g_lob_pearl'
    deep, jade, mist = 'g_lob_deep', 'g_lob_jade', 'g_lob_fog'
    copper, sun = 'g_lob_copper', 'g_lob_sun'
    wood, stone, marble = 'g_walnut', 'g_t_stone', 'g_t_marble'
    silk, linen, ink = 'g_lob_silk', 'g_a_canvas', 'g_black'
    lamps = []
    rng = random.Random(331)
    def light(x,y,z,strength,inner,outer,aim=(0,0,-1),wash=False):
        dx,dy,dz=aim
        lamps.append(f'lightin {x:.3f} {z:.3f} {-y:.3f} {strength:.2f} spot {dx} {dz} {-dy} {inner} {outer}'
                     + (' wash' if wash else ''))

    def lining(g,x,y,w,z,h,depth=.015):
        # Wall cladding, looking east. Single face on top of solid stone.
        quad(g,(x,y-w/2,z),(x,y+w/2,z),(x,y+w/2,z+h),(x,y-w/2,z+h))
        for s in (-1,1):
            yy=y+s*w/2
            a,b=(x,x-depth) if s>0 else (x-depth,x)
            quad(g,(a,yy,z),(b,yy,z),(b,yy,z+h),(a,yy,z+h))

    def ribbon(g,points,r,seg=6):
        for a,b in zip(points,points[1:]): cyl(g,a,b,r,seg,caps=False)

    def bruna():
        # A marquetry panorama in front of the onyx grid. Each ridge has a
        # return at its top edge so the relief holds up from the lift lobbies.
        base=CORE+.117
        collide((CORE,-6,1.04),(base+.225,6,11.12))
        lining('g_t_onyx',base,0,11.86,1.1,9.98,.034)
        def face(g,x,*points):
            tri(g,*[(x,y,z) for y,z in points])
        def ridge(g,dx,profile):
            x=base+dx
            for (a,h),(b,k) in zip(profile,profile[1:]):
                quad(g,(x,a,1.1),(x,b,1.1),(x,b,k),(x,a,h))
                quad(g,(x,a,h),(x,b,k),(x-.035,b,k),(x-.035,a,h))
                cyl(gold,(x,a,h),(x,b,k),.018,6,False)
        # A low copper sun, with hairline rings and tapered rays.
        cy,cz=-1.24,7.56
        def solar(a,r):
            return (cy+r*math.cos(a),cz+r*math.sin(a))
        for k in range(46):
            a=k*TAU/46
            r=min(4.5,3.38/max(.01,math.sin(a)))
            face(gold,base+.01,solar(a,1.93),solar(a-.008,r),solar(a+.008,r))
        for r in (1.76,1.91):
            ribbon(gold,[(base+.026,*solar(TAU*k/100,r)) for k in range(101)],.021)
        cyl(copper,(base+.015,cy,cz),(base+.038,cy,cz),1.63,96)
        cyl(sun,(base+.039,cy,cz),(base+.054,cy,cz),1.485,96)
        ridge(mist,.088,[(-5.93,6.99),(-5.28,7.28),(-4.3,6.54),(-3.2,6.68),(-1.3,5.75),
                         (.63,6.82),(2.2,6.3),(3.3,7.09),(4.5,6.42),(5.93,7.31)])
        # Bruna's broad broken rim, a second lip and facets of exposed rock.
        ridge(jade,.133,[(-5.93,5.36),(-4.12,5.67),(-2.87,6.31),(-2.03,6.39),(-.98,7.08),
                         (.39,8.52),(.93,8.4),(1.39,8.57),(1.83,8.31),(2.15,8.28),(2.76,7.34),
                         (3.4,6.83),(3.7,6.8),(4.48,6.12),(5.93,5.63)])
        for a,b,c in [((.39,8.52),(-.98,7.08),(-.04,7.72)),((1.39,8.57),(.54,6.92),(1.49,8.08)),
                      ((2.15,8.28),(1.68,6.27),(2.74,7.34)),((-2.03,6.39),(-3,5.38),(-.98,7.08))]:
            face(mist,base+.144,a,b,c)
        ridge(deep,.187,[(-5.93,6.24),(-4.82,5.86),(-4.46,5.36),(-2.34,4.92),(-1.82,4.79),
                         (.03,4.81),(1.46,5.32),(2.3,5.43),(4.2,6.23),(5.93,6.75)])
        # Narrow reflections on the channel. The lower band is left quiet for lettering.
        for j in range(10):
            z=4.72-j*.083
            w=1.6-.102*j
            lining(gold if j%3 else pearl,base+.20,cy+rng.uniform(-.17,.17),w,z,.028,.007)
            for s in (-1,1):
                lining(jade,base+.199,cy+s*rng.uniform(1.46,3.34),rng.uniform(.48,1.77),z,.019,.006)
        for y,z,r in ((-4.1,8.59,.48),(-3.56,8.94,.27),(2.39,9.41,.4),(3.46,8.93,.55),(4.5,8.59,.34)):
            for s in (-1,1):
                points=[(y,z),(y+s*r*.47,z+r*.39),(y+s*r,z+r*.43)]
                face(deep,base+.068,*(points if s<0 else points[::-1]))
        for y in (-6.0,6.0):
            box(gold,(CORE,y-.066,1.04),(base+.225,y+.066,11.12))
        for z in (1.09,11.05):
            box(gold,(CORE,-6,z-.04),(base+.23,6,z+.04))
        text(pearl,'V I B E    T O W E R',.94,(base+.237,0,2.77),'E',depth=.033)
        for y in (-2.44,2.44): lining(gold,base+.21,y,2.7,2.36,.018)
        text(gold,'H O T E L',.32,(base+.237,0,2.26),'E',depth=.016)

    def vase(x,y,z):
        cyl('g_glaze',(x,y,z),(x,y,z+.23),.10,16,r1=.161)
        cyl('g_glaze',(x,y,z+.23),(x,y,z+.36),.161,16,r1=.062)
        cyl(gold,(x,y,z+.36),(x,y,z+.39),.072,16)
        for j in range(9):
            a=j*2.4
            dx,dy=math.cos(a),math.sin(a)
            r=rng.uniform(.09,.29)
            c=(x+r*dx,y+r*dy,z+rng.uniform(.55,.88))
            cyl('g_plant_d',(x,y,z+.35),c,.006,6)
            t=(x+.365*dx,y+.365*dy,c[2]-.10)
            for s in (-1,1):
                tri('g_plant',(x,y,z+.37),t,(x+.19*dx+.056*s*dy,y+.19*dy-.056*s*dx,z+.568))
            for k in range(4):
                b=TAU*k/4
                ball(linen if j%3 else 'g_a_art1',(c[0]+.043*math.cos(b),c[1]+.043*math.sin(b),c[2]),
                     .047,sz=.71,seg=7,rings=4)
            ball(gold,(c[0],c[1],c[2]+.025),.029,seg=7,rings=4)

    def check_in():
        dx=CORE+3.2
        for j in range(100):
            y=(j-49.5)*.1
            lining(wood,dx+1.056,y,.065,.336,.756,.043)
        for h in (.34,1.057):
            box(gold,(dx+1.01,-5,h),(dx+1.075,5,h+.032))
        box(gold,(dx+1.057,-1.84,.456),(dx+1.087,1.84,1.003))
        box(deep,(dx+1.087,-1.81,.486),(dx+1.098,1.81,.973))
        text(pearl,'R E C E P T I O N',.295,(dx+1.11,0,.62),'E',depth=.01)
        # One worktop per monitor, clear at y = +/-3 where the two clerks stand.
        for y in (-3,0,3):
            x=dx+.726
            box('g_t_leather',(x-.197,y-.354,1.171),(x+.202,y+.337,1.189))
            box(linen,(x-.156,y-.1,1.19),(x+.146,y+.121,1.195))
            for j in range(6):
                box(ink,(x-.107+.034*j,y-.075,1.195),(x-.104+.034*j,y+.094,1.196))
            cyl(gold,(x-.102,y-.149,1.201),(x+.048,y-.189,1.201),.008,8)
            # Service bell and leather-bound room key stand.
            cyl(bronze,(x,y+.557,1.17),(x,y+.557,1.218),.121,20)
            ball('g_t_brass',(x,y+.557,1.22),.093,sz=.83,seg=20,rings=8)
            cyl(gold,(x,y+.557,1.29),(x,y+.557,1.332),.026,12)
            box(wood,(x-.159,y-.693,1.17),(x+.079,y-.443,1.255))
            for j in range(6):
                u=x-.137+j*.033
                box(linen if j%2 else deep,(u,y-.662,1.255),(u+.013,y-.47,1.33+.01*j))
        for s in (-1,1):
            vase(dx+.52,s*4.52,1.17)
            # A pair of bronze banker's lamps with a glazed green shade.
            x,y=dx+.408,s*1.52
            cyl(gold,(x,y,1.17),(x,y,1.208),.165,24,r1=.14)
            cyl(gold,(x,y,1.208),(x,y,1.668),.023)
            cyl(gold,(x,y-.283,1.67),(x,y+.283,1.67),.038)
            for j in range(16):
                def p(k,side):
                    a=math.pi*k/16
                    return (x+.14*math.cos(a),y+side*.263,1.633+.16*math.sin(a))
                quad2('g_glaze',p(j,-1),p(j,1),p(j+1,1),p(j+1,-1))
                for side in (-1,1):
                    tri(gold,(x,y+side*.263,1.633),p(j,side),p(j+1,side))
            cyl(pearl,(x,y-.239,1.631),(x,y+.239,1.631),.055,12)
            light(x,y,1.56,.078,43,70,wash=True)

    def lift_banks():
        # Leave the moving steel, live indicator and button faces in tower.mesh exposed.
        for k,y0 in enumerate(LIFT_Y):
            y=y0+1.1
            active=k in LIFT_ON
            lining(wood,CORE+.053,y,3.54,3.13,7.99,.05)
            for j in range(-7,8):
                x=CORE+.092
                a=y+j*.224
                lining(bronze,x,a,.061,4.35,6.76,.04)
            for s in (-1,1):
                a=y+s*1.275
                lining(gold if active else bronze,CORE+.136,a,.069,FL,4.16,.135)
                if active:
                    lining(pearl,CORE+.148,a,.038,.44,3.76)
            lining(gold if active else bronze,CORE+.136,y,2.63,4.35,.043,.125)
            lining(deep,CORE+.107,y,2.49,3.135,1.21,.074)
            if active:
                letter='A' if k==3 else 'B'
                text(pearl,'LIFT  '+letter,.485,(CORE+.137,y,3.76),'E',depth=.016)
                text('g_d_opal','FLOOR  33',.23,(CORE+.137,y,3.36),'E',depth=.011)
                light(CORE+1.28,y,4.72,.79,25,48,(-.29,0,-1))
            else:
                text(gold,'P R I V A T E',.245,(CORE+.129,y,3.59),'E',depth=.012)
        # Light the landings from above the door line, including the empty end of the bank.
        for y in (-14.6,16.8):
            light(CORE+2.4,y,5.6,1.06,29,60,(-.4,0,-1))
            light(CORE+1.88,y,4.3,.52,34,63,(-.4,0,1),wash=True)

    def arrival():
        # The ring above the entrance is centred on this compass rose. Flush
        # inlays keep the straight marble path and its collision surface intact.
        x=TX+11
        def polar(a,r,z):
            return (x+r*math.cos(a),r*math.sin(a),z)
        def band(g,r,w,h,n=96):
            for j in range(n):
                a,b=TAU*j/n,TAU*(j+1)/n
                quad(g,polar(a,r,h),polar(a,r+w,h),polar(b,r+w,h),polar(b,r,h))
        cyl(stone,(x,0,FL+.006),(x,0,FL+.012),2.52,96)
        for r,w,g in ((2.49,.045,gold),(2.28,.018,gold),(2.04,.201,marble),(.72,.045,gold),(.53,.012,gold)):
            band(g,r,w,FL+.016)
        for j in range(32):
            a=TAU*j/32
            r=1.94 if j%4==0 else (1.55 if j%2==0 else 1.18)
            h=FL+.017
            tri(gold,polar(a-.069,.825,h),polar(a,r,h),polar(a,.885,h))
            tri(marble,polar(a,.885,h),polar(a,r,h),polar(a+.069,.825,h))
        for s in (-1,1):
            p=((x+.32,0,FL+.017),(x-.29,s*.37,FL+.017),(x-.29,s*.24,FL+.017))
            tri(gold,*(p if s>0 else p[::-1]))
            for a,b in ((-55.4,x-2.53),(x+2.53,-29.3)):
                y=.265*s
                box('g_t_brass',(a,y-.014,FL+.001),(b,y+.014,FL+.008))
        # Opal drops hang just inside the brass ring, above the sightline to the mural.
        for j in range(48):
            a=TAU*j/48
            h=6.21+.215*math.cos(3*a)+.055*math.cos(9*a)
            p,q=polar(a,3.08,6.72),polar(a,3.08,h)
            cyl(gold,p,q,.017,7,False)
            cyl(gold,q,polar(a,3.08,h-.082),.058,10)
            ball(pearl,polar(a,3.08,h-.174),.071,sz=1.77,seg=10,rings=6)
        # Hide the mirrored backs of the exterior letters when leaving the lobby.
        box(wood,(LX1-.14,-4.04,4.48),(LX1-.026,4.04,6.95))
        for z in (4.59,6.8):
            box(gold,(LX1-.172,-4.04,z),(LX1-.14,4.04,z+.038))
        text(pearl,'M A I N    E X I T',.61,(LX1-.172,0,5.83),'W',depth=.021)
        text(gold,'T A X I     /     P A R K I N G',.279,(LX1-.168,0,5.12),'W',depth=.018)

    def planter(x,y):
        cyl(bronze,(x,y,FL),(x,y,.343),.396,24)
        cyl('g_glaze',(x,y,.338),(x,y,1.092),.335,32,r1=.524)
        cyl(gold,(x,y,1.09),(x,y,1.135),.535,32)
        cyl('g_soil',(x,y,1.135),(x,y,1.152),.484,24)
        collide((x-.421,y-.421,FL),(x+.421,y+.421,1.135))
        POTS.append(('ficus',x,y,1.152,.472,True))

    def bell_cart(x,y):
        # A porter has parked the cart against the pillar, off the through route.
        collide((x-.72,y-.39,FL),(x+.72,y+.39,2.095))
        rbox(gold,(x-.72,y-.39,.407),(x+.72,y+.39,.509),.045)
        rbox('g_h_runner',(x-.693,y-.357,.507),(x+.693,y+.357,.542),.017)
        for s in (-1,1):
            u=x+s*.603
            for v in (y-.273,y+.273):
                cyl(ink,(u,v-.043,.321),(u,v+.043,.321),.10,16)
                cyl(bronze,(u,v-.046,.321),(u,v+.046,.321),.071,16)
                cyl(gold,(u,v-.05,.321),(u,v+.05,.321),.028,10)
            cyl(gold,(u,y,.526),(u,y,1.645),.035)
            cyl(wood,(u,y,1.016),(u,y,1.335),.043)
        ribbon(gold,[(x+.603*math.cos(j*math.pi/24),y,1.645+.396*math.sin(j*math.pi/24))
                     for j in range(25)],.036,10)
        ball(gold,(x,y,2.103),.068,seg=14,rings=8)
        for dx,z,w,h,m in ((-.192,.542,.702,.337,'g_t_leather'),(-.211,.879,.586,.291,copper),
                            (.369,.542,.356,.716,silk)):
            u=x+dx
            rbox(m,(u-w/2,y-.244,z),(u+w/2,y+.244,z+h),.064)
            for s in (-1,1):
                a=u+s*(w/2-.091)
                box(bronze,(a-.02,y-.248,z),(a+.02,y+.248,z+h+.004))
                box(gold,(a-.032,y+.247,z+.47*h),(a+.032,y+.258,z+.47*h+.061))
            ribbon(gold,[(u+du,y,z+h+dh) for du,dh in ((-.082,0),(-.082,.054),(.082,.054),(.082,0))],.012,8)
            box(wood,(u-.076,y-.019,z+h+.033),(u+.076,y+.019,z+h+.071))

    def lounge():
        # Dress the existing leather seat shells in the south bay. Match the top
        # of the low table with a solid so a walker cannot walk through it.
        x,y=TX+13,-13.5
        for s in (-1,1):
            cx=x+s*2.6
            for j in (-1,0,1):
                cy=y+j*.876
                u=cx-.1*s
                rbox(silk,(u-.4,cy-.43,.646),(u+.4,cy+.43,.769),.056)
                u=cx+.204*s
                rbox(silk,(u-.126,cy-.43,.742),(u+.126,cy+.43,1.254),.087)
                if j:
                    u=cx-.072*s
                    rbox('g_a_cushion' if j*s==1 else linen,(u-.135,cy-.264,.761),(u+.135,cy+.264,1.204),.116)
            for i in (.0,.093):
                u=cx+s*(1.38-i)
                v=y+s*(3.01-i)
                box('g_d_trim',(u-.018,y-3.02+i,.233),(u+.018,y+3.02-i,.236))
                box('g_d_trim',(x-3.98+i,v-.018,.233),(x+3.98-i,v+.018,.237))
            # Reading lights are anchored just past the south arms.
            v=y-1.998
            cyl(bronze,(cx,v,.233),(cx,v,.291),.301,24)
            cyl(gold,(cx,v,.291),(cx,v,1.839),.027)
            cyl(pearl,(cx,v,1.476),(cx,v,1.917),.31,28,r1=.237)
            for z,r in ((1.47,.315),(1.916,.243)):
                cyl(gold,(cx,v,z),(cx,v,z+.021),r,28)
            collide((cx-.233,v-.233,FL),(cx+.233,v+.233,1.933))
            light(cx,v,1.442,.38,31,66,(0,.6,-1))
        collide((x-.80,y-.50,FL),(x+.80,y+.50,FL+.36))
        vase(x-.414,y,.581)
        for j,g in enumerate((silk,linen,'g_t_leather')):
            z=.58+j*.044
            u=x+.30+j*.029
            box(g,(u-.23,y-.166,z),(u+.23,y+.166,z+.042))
            box(linen,(u-.215,y-.169,z+.007),(u+.22,y+.159,z+.035))
        # Ribbed walnut sleeves and low wall lamps on the two south pillars.
        for u in (TX+6,TX+16):
            for j in range(11):
                a=u+.127*(j-5)
                box(wood,(a-.039,-10.301,.542),(a+.039,-10.231,8.615))
            box(bronze,(u-.198,-10.23,1.564),(u+.198,-10.144,3.078))
            box(pearl,(u-.072,-10.145,1.702),(u+.072,-10.086,2.94))
            collide((u-.7,-10.30,.53),(u+.7,-10.22,8.615))
            light(u,-9.984,2.37,.33,32,63,(0,1,-.28),wash=True)
        planter(-47.49,-10.98)
        planter(-30.62,-4.47)
        bell_cart(TX+6,-9.62)

    bruna()
    check_in()
    lift_banks()
    arrival()
    lounge()

    export_mesh('lobby.mesh')
    with open(os.path.join(OUT,'lobby.col'),'w',newline='\n') as f:
        for a,b in COL:
            f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' % (a[0],a[2],-b[1],b[0],b[2],-a[1]))
        for line in lamps: print(line,file=f)
        for kind,x,y,z,r,inside in POTS:
            f.write('pot %s %.3f %.3f %.3f %.3f in\n' % (kind,x,z,-y,r))
    print('LOBBY',sum(len(v)//3 for v in G.values()),'triangles,',len(COL),'colliders,',len(lamps),'lights')
    G.clear()
    COL.clear()
    POTS.clear()

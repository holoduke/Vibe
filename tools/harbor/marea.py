# Marea at berth 02. Executed by make_harbor.py after harbor_kit.py.
# Ship coordinates: x to starboard, y forward, z above the quay. Main
# geometry carries the silhouette. Fine zones all ride the same rigid body.

def shell_plating():
    # Finish each horizontal course at the raked stem, including underwater.
    # Station and elevation in metres feed ship_paint.glsl.
    def course(z):
        stem = 42 - 4.2 * (1 - min(1,max(0, (z+1.9)/4.1)))**1.4
        return ([-36 + .25*i for i in range(20)] +
                list(range(-31, 26)) + [26 + (stem-26)*i/48 for i in range(49)])

    def normal(s, y, z):
        dy = (half_beam(y+.025,z) - half_beam(y-.025,z))/.05
        dz = (half_beam(y,z+.025) - half_beam(y,z-.025))/.05
        return Vector((s,-dy,-dz)).normalized()

    levels = [-6, -4.18, -3.55, -3.35, -1.9] + [-1.9 + 4.1*i/12 for i in range(1,13)]
    for a,b in zip(levels, levels[1:]):
        g = 'bottom' if a < -3.55 else 'ivory' if a < -3.35 else 'shell'
        lo,hi = course(a),course(b)
        for s in (-1,1):
            for i in range(len(lo)-1):
                yz = [(lo[i],a), (lo[i+1],a), (hi[i+1],b), (hi[i],b)]
                if s < 0: yz.reverse()
                P = [(s*half_beam(y,z),y,z) for y,z in yz]
                N = [normal(s,y,z) for y,z in yz]
                for ids in ((0,1,2),(0,2,3)):
                    tri(g, *(P[k] for k in ids), [N[k] for k in ids], uv=[yz[k] for k in ids])
        A,B = half_beam(-36,a),half_beam(-36,b)
        quad(g,(-A,-36,a),(A,-36,a),(B,-36,b),(-B,-36,b),along=(1,0,0))
    ys = course(2.2)
    for a,b in zip(ys,ys[1:]):
        A,B = half_beam(a,2.2),half_beam(b,2.2)
        quad('nonslip',(-A,a,2.2),(A,a,2.2),(B,b,2.2),(-B,b,2.2))
    return ys


def hull_outfit(s):
    # Freeboard mark, draught scales and the bow thruster symbol.
    with at(s*7.385,0,-2.62,s*90):
        loop('ivory',(0,0,0),.24,.023,'y',24,5)
        beam('ivory',(-.42,0,0),(.42,0,0),.022,.045)
        beam('ivory',(.62,0,-.46),(.62,0,.54),.024,.04)
        for i in range(5):
            z = .46 - .21*i
            beam('ivory',(.62,0,z),(.91,0,z),.02,.04)
    with at(s*7.47,24.5,-1.69,90*s):
        loop('ivory',(0,0,0),.48,.03,'y',28,5)
        for i in range(3):
            a = i*TAU/3
            tube('ivory',(0,0,0),(.35*math.cos(a),0,.35*math.sin(a)),.03,.099,9)
    for y in (-30,26):
        for j in range(16):
            z = -3.28+j*.2
            with at(s*(half_beam(y,z)+.016),y,z,90*s):
                box('ivory',(-.11,-.011,0),(.04 if j%5 else .22,.009,.038))
                if j%5==0:
                    with fine('marea_gear',60):
                        letters(str(3+j//5),-.24,-.014,.045,.18)
    # Recessed scuppers with a rolled lip. Larger ports aft serve the crew deck.
    for y in (-30,-24,-17,-10,-4,3,10,14,23,26):
        with at(s*(half_beam(y,1.59)+.013),y,1.59,90*s):
            cbox('steel',(-.31,-.043,-.102),(.31,.04,.102),.036)
            cbox('black',(-.274,-.055,-.074),(.274,-.041,.074),.006)
            with fine('marea_gear',60):
                for x in (-.16,0,.16):
                    tube('grey',(x,-.06,-.07),(x,-.06,.07),.011,seg=6,caps=False)
    for y in (-30,-28.3,-26.6,-24.9):
        x = half_beam(y,1.13)
        tube('black',(s*x,y,1.13),(s*(x+.07),y,1.13),.245,seg=24)
        tube('window',(s*(x+.07),y,1.13),(s*(x+.078),y,1.13),.193,seg=24)
        loop('steel',(s*(x+.08),y,1.13),.211,.022,'x',22,6)
    # Paired stockless anchors. Shape the flukes into wedges against the bow.
    y,z = 33.5,1.24
    angle = math.degrees(math.atan2(half_beam(y-.1,z)-half_beam(y+.1,z),.2))
    with at(s*half_beam(y,z),y,z,s*(90+angle)):
        tube('iron',(0,.22,0),(0,-.17,0),.48,.42,24)
        loop('grey',(0,-.17,0),.4,.065,'y',28,8)
        tube('black',(0,-.17,0),(0,-.19,0),.33,seg=22)
        beam('iron',(0,-.18,.08),(0,-.61,-1.38),.21,.19)
        tube('black',(-.78,-.60,-1.35),(.78,-.60,-1.35),.166,seg=16)
        for sign in (-1,1):
            u,v = sign*.46,sign*.77
            tip = (sign*.86,-.18,-.34)
            root = [(u,-.43,-1.49),(v,-.43,-1.49),(v,-.81,-1.49),(u,-.81,-1.49)]
            for a,b in zip(root,root[1:]+root[:1]):
                tri2('iron',a,b,tip)
            tube('steel',(v,-.60,-1.35),(v*1.07,-.60,-1.35),.095,seg=12)
    # Recessed service manifolds below the sheer.
    for y in (-11,7):
        with at(s*(half_beam(y,1.24)+.02),y,1.24,s*90):
            cbox('iron',(-1,-.04,-.48),(1,.05,.48),.04)
            box('black',(-.94,-.056,-.41),(.94,-.04,.41))
            for x in (-.57,0,.57):
                tube('grey',(x,0,0),(x,-.12,0),.20,seg=16)
                tube('steel',(x,-.12,0),(x,-.16,0),.151,seg=16)
                tube('red' if x==0 else 'teal',(x,-.16,0),(x,-.17,0),.115,seg=16)
                with fine('marea_gear',60):
                    for j in range(6):
                        X,Z = x+.132*math.cos(j*TAU/6),.132*math.sin(j*TAU/6)
                        tube('iron',(X,-.16,Z),(X,-.18,Z),.018,seg=6)
            box('yellow',(-1,-.09,-.49),(1,-.055,-.43))

def rescue_boat(side):
    # Enclosed launch with a flared chine, continuous fender and faceted canopy.
    with at(6.5*side,-28,4.93):
        def loft(rows, skin):
            for (a,w,z),(b,v,h) in zip(rows,rows[1:]):
                for k,((x,u),(X,U)) in enumerate(zip(section,section[1:]+section[:1])):
                    m = skin(k,a)
                    quad(m,(x*w,a,z+u),(x*v,b,h+u),(X*v,b,h+U),(X*w,a,z+U))
            for y,w,z in (rows[0],rows[-1]):
                for (x,u),(X,U) in zip(section,section[1:]+section[:1]):
                    tri2('rescue',(0,y,z),(x*w,y,z+u),(X*w,y,z+U))
        section = [(-.98,.14),(-1,-.05),(-.83,-.43),(-.36,-.62),(.36,-.62),
                   (.83,-.43),(1,-.05),(.98,.14)]
        rows = [(-3,.5,.13),(-2.72,.73,.02),(-2,.83,0),(1.6,.83,0),(2.3,.68,.07),(2.85,.35,.2),(3.1,.04,.32)]
        loft(rows, lambda i,y:'iron' if i in (0,6) else 'rescue')
        section = [(-1,0),(1,0),(.96,.43),(.70,.87),(.53,.96),(-.53,.96),(-.70,.87),(-.96,.43)]
        cabin = [(-2.41,.48,.14),(-1.85,.69,.14),(-1.5,.69,.14),(-.9,.69,.14),
                 (-.79,.69,.14),(-.19,.69,.14),(-.08,.69,.14),(.52,.69,.14),
                 (.63,.69,.14),(1.23,.69,.14),(1.65,.65,.14),(2.16,.41,.14)]
        loft(cabin, lambda i,y:'window' if i in (2,6) and y in (-1.5,-.79,-.08,.63) else 'rescue')
        cbox('ivory',(-.34,-1.7,1.08),(.34,-1.02,1.16),.036)
        tube('black',(0,.8,1.09),(0,.8,1.21),.12,seg=14)
        tube('beacon',(0,.8,1.21),(0,.8,1.33),.09,seg=14)
        for s in (-1,1):
            path('ivory',[(s*w,y,z+.155) for y,w,z in rows],.03)
            with fine('marea_gear_aft',52):
                for i in range(6):
                    y=-2.1+i*.6
                    path('rope',[(s*.83,y,.1),(s*.88,y+.3,-.17),(s*.83,y+.6,.1)],.014,5)
                for y in (-1.79,1.45):
                    box('ivory',(s*.658-.023,y,.21),(s*.658+.023,y+.14,.51))
                with at(s*.69,0,.35,s*90):
                    letters('MAREA   0'+str(1 if side<0 else 2),0,-.013,0,.26)
        # Aft hatch, window surround, hinges and toe steps.
        with at(0,-2.42,.14):
            cbox('iron',(-.34,-.03,.02),(.34,0,.81),.014)
            cbox('rescue',(-.31,-.052,.04),(.31,-.029,.78),.011)
            tube('window',(0,-.052,.56),(0,-.064,.56),.146,seg=18)
            loop('ivory',(0,-.067,.56),.152,.017,'y',18,6)
            for z in (.17,.62):
                box('steel',(.24,-.078,z),(.39,-.051,z+.055))
            box('iron',(-.26,-.097,.26),(-.1,-.052,.3))
        for y in (-2.6,2.6):
            tube('grey',(0,y,.19),(0,y,.55),.074,seg=12)
            loop('iron',(0,y,.55),.085,.024,'x',14,6)
            tube('steel',(-.09,y,2.3),(.09,y,2.3),.15,seg=16)
            for s in (-1,1):
                tube('iron',(s*.08,y,.54),(s*.08,y,2.30),.017,seg=6)
            beam('ivory',(-side*1.35,y,.14),(-side*.91,y,1.99),.21,.18)
            beam('ivory',(-side*.91,y,1.99),(0,y,2.42),.21,.19)
            tube('grey',(-side*1.35,y-.15,.23),(-side*1.35,y+.15,.23),.18,seg=12)


def hose_reel(x,y,z,fire=False):
    with at(x,y,z):
        colour = 'red' if fire else 'teal'
        box('iron',(-.54,-.48,0),(.54,.48,.09))
        tube('iron',(-.62,0,.60),(.62,0,.60),.145,seg=18)
        tube('rubber' if fire else 'rope',(-.32,0,.60),(.32,0,.60),.356,seg=24)
        for s in (-1,1):
            tube(colour,(s*.32,0,.60),(s*.38,0,.60),.49,seg=24)
            for b in (-1,1):
                beam(colour,(s*.45,b*.36,.08),(s*.45,0,.62),.1,.1)
            tube('steel',(s*.42,0,.6),(s*.55,0,.6),.155,seg=14)
        with fine('marea_gear_fore',48):
            for j in range(10):
                loop('black' if fire else 'rope',(-.284+j*.063,0,.6),.36,.031,'x',18,5)
            loop('red',(.675,0,.6),.241,.022,'x',18,6)
            for i in range(4):
                a = i*TAU/4
                tube('red',(.61,0,.6),(.675,.24*math.sin(a),.6+.24*math.cos(a)),.016,seg=6)


def forecastle():
    # Brake drums, reduction gears, stud-link cable and chain stoppers.
    for s in (-1,1):
        for x in (.65,1.3,1.49):
            tube('teal',(s*x,34.2,2.75),(s*(x+.08),34.2,2.75),.47,seg=24)
        tube('grey',(s*1.7,34.2,2.75),(s*2.08,34.2,2.75),.23,.19,20)
        tube('teal',(s*2.08,34.2,2.75),(s*2.19,34.2,2.75),.29,seg=22)
        box('teal',(s*1.01,35.42,2.2),(s*1.71,35.9,2.46))
        tube('iron',(s*1.82,37.28,2.2),(s*1.82,37.28,2.39),.34,seg=22)
        loop('grey',(s*1.82,37.28,2.39),.33,.047,'z',22,7)
        a,b = Vector((s*.99,34.24,3.14)),Vector((s*1.82,37.28,2.35))
        tube('iron',a,b,.055,seg=8)
        with fine('marea_gear_fore',48):
            axis=(b-a).normalized()
            for i in range(21):
                c = a.lerp(b,i/20)
                v = axis.cross(Vector((0,0,1) if i%2 else (1,0,0))).normalized()
                pts=[c+axis*(.131*math.cos(k*TAU/12))+v*(.074*math.sin(k*TAU/12)) for k in range(13)]
                path('grey' if i<17 else 'rust',pts,.026,6)
                tube('iron',c-v*.073,c+v*.073,.018,seg=5)
            for i in range(10):
                u=34.2+.36*math.cos(i*TAU/10)
                z=2.75+.36*math.sin(i*TAU/10)
                tube('steel',(s*1.7,u,z),(s*1.735,u,z),.032,seg=6)
            for i in range(9):
                y=29.2+i*1.38
                x=s*(half_beam(y,2.2)-.08)
                beam('ivory',(x-s*.38,y,2.2),(x+s*.15,y,3.31),.057,.082)
        hose_reel(s*4.3,28.25,2.2,s<0)
        # Canvas-covered life raft canisters, lashings and cradles.
        for x in (2.24,3.25):
            with at(s*x,24.4,2.2):
                tube('ivory',(0,-.77,.57),(0,.77,.57),.435,seg=24)
                for v in (-1,1):
                    tube('grey',(0,v*.76,.57),(0,v*.82,.57),.385,.31,18)
                    loop('iron',(0,v*.45,.57),.444,.028,'y',22,6)
                    box('teal',(-.43,v*.45-.06,0),(.43,v*.45+.06,.26))
                box('orange',(-.12,-.26,.99),(.12,.26,1.01))
    # Flush access cover, dogs and markings.
    cbox('iron',(-1.26,23.2,2.2),(1.26,26.8,2.31),.05)
    cbox('teal',(-1.18,23.27,2.31),(1.18,26.73,2.36),.022)
    for s in (-1,1):
        for k in range(5):
            box('yellow',(s*1.12-.12,23.55+.72*k,2.34),(s*1.12+.12,23.64+.72*k,2.4))

def deck_services(s):
    # Keep the ship access opening free on the quay side.
    for a,b in ([(-32,-15.08),(-13.92,28.5)] if s<0 else [(-32,28.5)]):
        rail([(s*7.42,a,2.2),(s*7.42,b,2.2)],1.08,1.96,'ivory',.03,True,'teal')
        tube('ivory',(s*7.42,a,2.51),(s*7.42,b,2.51),.019,seg=6)
        with fine('marea_gear',60):
            for i in range(1,round((b-a)/1.96)):
                y=lerp(a,b,i/round((b-a)/1.96))
                box('steel',(s*7.42-.086,y-.086,2.2),(s*7.42+.086,y+.086,2.253))
                if i%3==0:
                    tube('ivory',(s*7.42,y,2.98),(s*7.14,y,2.22),.021,seg=6)
    if s<0:
        for y in (-15.08,-13.92):
            tube('yellow',(-7.42,y,2.2),(-7.42,y,3.35),.059,seg=12)
    # Oval chocks in the flared bow bulwark. The steel lip follows the upward rake.
    for y in (30.4,34.4,38.2):
        slope = (half_beam(y-.1,2.2) - half_beam(y+.1,2.2))/.2
        with at(s*(half_beam(y,2.2)+.133),y,2.82,s*(90+math.degrees(math.atan(slope)))):
            def rim(k):
                a = k*TAU/24
                return (.51*math.cos(a),-.069-.032*math.sin(a),.21*math.sin(a))
            for k in range(24):
                a,b = rim(k),rim(k+1)
                tri('black',(0,-.032,0),a,b)
                tube('steel',a,b,.052,seg=7,caps=False)
    # Fire main, drain and shore connections. Put the handwheels inboard of the walk.
    tube('red',(s*5.61,-22,2.61),(s*5.61,26.8,2.61),.065,seg=12)
    for i,y in enumerate((-20,-8,1,11,22)):
        with at(s*5.61,y,2.61,90*s):
            tube('red',(0,0,0),(0,0,.57),.085,seg=14)
            tube('red',(0,0,.42),(0,-.21,.42),.074,seg=12)
            tube('steel',(0,-.21,.42),(0,-.29,.42),.091,seg=14)
            tube('grey',(0,0,.57),(0,0,.694),.028,seg=10)
            loop('red',(0,0,.69),.148,.018,'z',16,6)
            for x in (-.146,.146):
                tube('red',(0,0,.69),(x,0,.69),.013,seg=5)
            if i%2==0:
                cbox('red',(.32,-.17,-.37),(1.15,.13,.67),.038)
                box('ivory',(.64,-.18,.15),(.82,-.17,.54))
                box('ivory',(.535,-.181,.27),(.926,-.179,.42))
                box('steel',(.41,-.2,-.18),(.51,-.17,.1))
            with fine('marea_gear',60):
                for v in (-.18,.18):
                    tube('iron',(v-.022,0,0),(v+.022,0,0),.105,seg=16)
                    for k in range(6):
                        Y,Z=.088*math.cos(k*TAU/6),.088*math.sin(k*TAU/6)
                        tube('steel',(v-.034,Y,Z),(v+.034,Y,Z),.012,seg=6)
    with fine('marea_gear',60):
        for j in range(22):
            y=-21+j*2.2
            box('iron',(s*5.7-.18,y-.03,2.21),(s*5.7+.18,y+.03,2.26))
            for z in (2.32,2.48):
                tube('steel',(s*5.75,y-.032,z),(s*5.75,y+.032,z),.078,seg=12)
            tube('grey',(s*5.73,y,2.25),(s*5.73,y,2.58),.028,seg=6)
            tube('grey',(s*5.73,y,2.58),(s*5.61,y,2.58),.028,seg=6)
        for y in (-18,-3,14,25):
            # Lifeline and four retaining clips around each ring.
            loop('rope',(s*7.30,y,2.95),.465,.012,'x',26,5)
            for k in range(4):
                a=(k+.5)*TAU/4
                tube('rope',(s*7.30,y+.39*math.cos(a),2.95+.39*math.sin(a)),
                     (s*7.30,y+.47*math.cos(a),2.95+.47*math.sin(a)),.016,seg=6)
        for y in (-22,21):
            for sign in (-1,1):
                for h in (2.31,2.38,2.45):
                    loop('rope',(s*6.70,y+.32*sign,h),.16,.034,'z',16,6)
    # Tie-down walk and numbered hold stations.
    for n,y in enumerate((-16,-3,10)):
        with at(s*6.92,y,2.2,90*s):
            for d in (-1,1):
                box('yellow',(-.48,d*.32-.023,.012),(.48,d*.32+.023,.019))
            with fine('marea_gear',60):
                for k,segments in enumerate(('abcdef','bc' if n==0 else 'abged' if n==1 else 'abgcd')):
                    for m,(x,z,X,Z) in zip('abcdefg',((0,2,1,2),(1,1,1,2),(1,0,1,1),(0,0,1,0),(0,0,0,1),(0,1,0,2),(0,1,1,1))):
                        if m in segments:
                            box('ivory',(-.31+k*.39+x*.22,-.23+.21*z,.009),(-.27+k*.39+X*.22,-.19+.21*Z,.014))


def wheelhouse():
    # Bridge visor, lower green band, glazing seals and wipers.
    for y,turn in ((-32,0),(-23,180)):
        with at(0,y,0,turn):
            box('teal',(-6.34,-.13,8.16),(6.34,0,8.48))
            box('iron',(-6.35,-.118,8.87),(6.35,.04,8.96))
            box('teal',(-6.75,-.60,10.22),(6.75,-.52,10.43))
            with fine('marea_gear_aft',52):
                for k in range(10):
                    x=-5.67+k*1.26
                    box('iron',(x-.56,-.356,10.12),(x+.56,-.27,10.21))
                    tube('black',(x-.26,-.37,10.17),(x+.1,-.145,9.37),.023,seg=7)
                    tube('black',(x+.04,-.102,9.12),(x+.24,-.31,9.95),.031,seg=7)
    for s in (-1,1):
        with at(s*6.35,-27.5,0,s*90):
            box('teal',(-4.6,-.024,8.16),(4.6,0,8.48))
            box('iron',(-4.45,-.03,8.87),(4.45,0,8.95))
            box('teal',(-4.98,-.544,10.22),(4.98,-.48,10.43))
            letters('M A R E A',-1.42*s,-.043,8.33,.293)
            for i in range(3):
                x=s*(.88+i*1.36)
                beam('ivory',(x,1.31,6.49),(x,-1.12,7.99),.155,.162)
        # Wing repeater compass, searchlight, and pilot's docking controls.
        x=s*7.07
        lathe('teal',(x,-24,8.07),[(.23,0),(.14,.08),(.10,.82),(.23,.94),(.23,1.04)],18)
        tube('black',(x,-24,9.10),(x,-24,9.15),.19,seg=18)
        flood(x,-26.91,9.25,s*90,27)
        tube('ivory',(x,-26.91,8.07),(x,-26.91,9.53),.046,seg=10)
        with at(s*5,-28.5,0,s*90):
            for v in (-1,1):
                x=v*2.6
                tube('grey',(x,-.084,2.2),(x,-.084,7.91),.067,seg=10)
                for z in (2.47,4.41,5.47,7.41):
                    tube('steel',(x,-.084,z),(x,-.084,z+.074),.095,seg=12)
            with fine('marea_gear_aft',52):
                for z in (3.4,5.9):
                    for k in (-1,0,1):
                        box('ivory',(k*1.7-.45,-.21,z+.79),(k*1.7+.45,0,z+.85))
        # Exhaust casings, heat shields and an access ladder to the compass deck.
        with at(s*3.86,-30.6,0,s*90):
            box('iron',(-.69,-.03,10.92),(.69,0,11.91))
            for i in range(8):
                box('grey',(-.66,-.13,10.96+i*.118),(.66,0,11.008+i*.118))
            for k in (-1,0,1):
                beam('orange',(-.25+k*.36,-.014,12.12),(.04+k*.36,-.014,12.54),.027,.125)
        for d in (-.4,.05,.45):
            tube('black',(s*3+d,-30.69,13.7),(s*3+d,-30.74,13.94),.167,seg=16)
        with fine('marea_gear_aft',52):
            ladder(4.85*s,-32.12,8.02,10.55,0,False,'ivory')
            for z in (3.1,3.52):
                path('ivory',[(s*4.77,-33.16,z),(s*4.77,-33.16,z+.58),
                              (s*4.54,-33.16,z+.79),(s*3.82,-33.16,z+.79)],.045,8)
        # Stern line handling.
        x=s*3
        lathe('teal',(x,-34.63,2.2),[(.64,0),(.62,.19),(.43,.32),(.39,.92),(.56,1.01),(.55,1.10)],24)
        for j in range(5):
            loop('rope',(x,-34.63,2.62+.093*j),.435,.047,'z',22,7)
        tube('steel',(x,-34.63,3.30),(x,-34.63,3.39),.265,seg=18)
    rail([(-7.42,-32,2.2),(-6.65,-35.7,2.2),(6.65,-35.7,2.2),(7.42,-32,2.2)],1.06,1.65,'ivory',.029)
    ladder(1.34,-33,2.2,7.9,0,True,'ivory')
    with at(-2.28,-33.04):
        box('teal',(-1.92,-.04,7.23),(1.92,.044,7.56))
        letters('S H O R E S I D E    /    0 2',0,-.059,7.4,.256)
    # Signal yard and two forward-facing horns on the wheelhouse roof.
    for s in (-1,1):
        x=s*.48
        tube('steel',(x,-23.95,10.58),(x,-23.95,11.14),.064,seg=10)
        tube('ivory',(x,-24.39,11.17),(x,-23.72,11.17),.111,.087,16)
        tube('ivory',(x,-23.72,11.17),(x,-23.16,11.17),.087,.278,18)
        tube('iron',(x,-23.16,11.17),(x,-23.14,11.17),.256,seg=18)
        tube('grey',(s*4.2,-27,10.58),(s*1.96,-27,15.2),.013,seg=6)
        tube('ivory',(s*4.7,-28.1,10.58),(s*4.91,-28.1,14.4),.037,.013,8)


def container_roof(m):
    # Only the exposed top tier. One strip per corrugation, no hidden undersides.
    with fine('marea_gear',60):
        for k in range(34):
            y=-5.75+.34*k
            for (a,z),(b,h) in zip(((0,2.58),(.04,2.619),(.18,2.619)),((.04,2.619),(.18,2.619),(.22,2.58))):
                quad(m,(-1.07,y+a,z),(1.07,y+a,z),(1.07,y+b,h),(-1.07,y+b,h))
        for x in (-1.16,1.16):
            for y in (-5.95,5.95):
                box('black',(x-.04,y-.058,2.579),(x+.04,y+.058,2.588))

# Blender procedures shared by the three Gannet Rock streams.
# See make_gannet.py for the export. Coordinates here are metres above the
# quay. Inside villa(), local -Y faces the harbour and X points south.
def hip(x,y,z,a,b,h):
    with at(x,y,z):
        ridge=max(.02,a-b)
        box('oak',(-a,-b,-.21),(a,b,-.09))
        box('ivory',(-a-.04,-b-.04,-.09),(a+.04,b+.04,.02))
        if not far:
            # Keep landings on the pitched roof above the concealed flat ceiling.
            for i in range(8):
                w=b*(1-(i+.55)/8)
                BOX((-ridge-w,-w,-.22),(ridge+w,w,h*(i+.48)/8))
        for s in (-1,1):
            quad2('roof',(-a,b*s,0),(a,b*s,0),(ridge,0,h),(-ridge,0,h))
            tri2('roof',(a*s,-b,0),(a*s,b,0),(ridge*s,0,h))
            if far: continue
            for t in (-1,1):
                tube('terracotta',(a*t,b*s,0),(ridge*t,0,h),.142,seg=9)
            # Raised courses wrap around the hips.
            n=max(4,int(b/.39))
            for i in range(1,n):
                u=i/n
                w=a-u*(a-ridge)
                v=b*(1-u)
                tube('terracotta',(-w,s*v,h*u),(w,s*v,h*u),.031,seg=5)
                tube('terracotta',(s*w,-v,h*u),(s*w,v,h*u),.031,seg=5)
        tube('terracotta',(-ridge,0,h),(ridge,0,h),.174,seg=10)

def capital(x,y,z,h):
    with at(x,y,z):
        box('travertine',(-.48,-.48,0),(.48,.48,.46))
        tube('chalk',(0,0,.4),(0,0,h-.45),.356,.278,10 if far else 20)
        box('ivory',(-.48,-.48,h-.21),(.48,.48,h))
        BOX((-.353,-.353,0),(.353,.353,h))
        if far: return
        lathe('ivory',(0,0,0),[(.46,.46),(.46,.51),(.36,.58),(.4,.62),(.36,.69)],18)
        lathe('travertine',(0,0,h),[(.284,-.67),(.346,-.61),(.33,-.55),(.326,-.51),(.49,-.27),(.49,-.21)],18)

def arcade(x,y,z):
    # The arch is a real opening. Each wedge has a curved reveal and
    # a stepped face towards the sea. The keystone stands proud.
    with at(x,y,z):
        n=8 if far else 20
        for i in range(n):
            key = abs(i+.5-n/2)<1
            r=1.69 if key else 1.77
            a=pi*i/n
            b=pi*(i+1)/n
            d=.41 if key else .32
            p,q=r*cos(a),r*cos(b)
            u,v=r*sin(a),r*sin(b)
            m='ivory' if key else 'travertine'
            quad(m,(p,-d,u),(q,-d,v),(q,d,v),(p,d,u))
            for t in (-1,1):
                pts=[(p,t*d,u),(q,t*d,v),(q,t*d,2.14),(p,t*d,2.14)]
                quad(m,*(pts if t==1 else pts[::-1]))
            if not far:
                beam('ivory',(p,-d-.03,u),(q,-d-.03,v),.112,.125)
                beam('ivory',(1.97*cos(a),-.346,1.97*sin(a)),(1.97*cos(b),-.346,1.97*sin(b)),.124,.13)
                if key:
                    for xx,zz in ((p,u),(q,v)): box(m,(xx-.01,-d,zz),(xx+.01,d,2.14))

def sash(x,y,z,w=1.72,h=2.46,shutters=True):
    # A recessed casement with limestone surround and operable-looking louvres.
    with at(x,y,z):
        a=w/2
        box('ivory',(-a-.135,-.11,-.13),(a+.135,.14,h+.16))
        box('panes',(-a,-.144,0),(a,-.103,h))
        if far: return
        cbox('travertine',(-a-.25,-.32,-.21),(a+.25,.13,-.09),.032)
        cbox('travertine',(-a-.22,-.24,h+.17),(a+.22,.11,h+.29),.032)
        for t in (-1,1):
            box('oak',(t*a-.04,-.19,0),(t*a+.04,-.14,h))
            if shutters:
                xx=t*(a+.46)
                cbox('shutter',(xx-.285,-.168,-.06),(xx+.285,.026,h+.05),.027)
                for k in range(12):
                    zz=(k+.5)*h/12
                    box('shutter',(xx-.246,-.202,zz),(xx+.246,-.166,zz+.05))
        box('ivory',(-.036,-.205,0),(.036,-.144,h))
        for k in (1,2):
            zz=h*k/3
            box('ivory',(-a,-.202,zz-.025),(a,-.146,zz+.025))

def villa():
    with zone('residence'), at(46,0,22,-90):
        # The salon is accessible from the court and the rear gallery.
        solid('travertine',(-17,-9,0),(17,9,.72))
        for k in range(4):
            solid('marble',(-4.4,-11.4+k*.6,0),(4.4,-10.8+k*.6,.18*(k+1)))
            solid('marble',(-3,10.8-k*.6,0),(3,11.4-k*.6,.18*(k+1)))
        for s in (-1,1):
            with at(12.5*s):
                solid('stucco',(-4.5,-8.6,.72),(4.5,8.6,9.82))
                with at(turn=90): hip(0,0,10.05,9.04,5.08,2.06)
                for z in (.82,5.12,9.53):
                    box('travertine',(-4.69,-8.82,z),(4.69,8.82,z+.21))
                for t in (-1,1):
                    box('ivory',(4.14*t-.235,-8.73,1),(4.14*t+.235,-8.54,9.75))
                    for z in (1.72,6.12):
                        sash(t*1.95,-8.6,z)
                        with at(turn=180): sash(t*1.95,-8.6,z)
                    with at(turn=t*90):
                        for xx in (-6,-2,2,6):
                            for z in (1.72,6.12): sash(xx,-4.5,z)
                # A pair of corbelled chimneys breaks up the roofline.
                box('ashlar',(-1,4,10),(1,5.44,13.07))
                box('ivory',(-1.16,3.83,13.07),(1.16,5.61,13.34))
                for t in (-1,1):
                    tube('terracotta',(.5*t,4.72,13.34),(.5*t,4.72,14),.28,.217,10)
            solid('stucco',(s*5.25-2.75,-5,.72),(s*5.25+2.75,-4.56,6.16))
            solid('stucco',(s*5.25-2.75,7.56,.72),(s*5.25+2.75,8,6.16))
            sash(5.47*s,-5,1.68,2.06,2.97)
            with at(turn=180): sash(5.47*s,-8,1.68,2.06,2.97)
            # Open oak doors with raised recessed panels, flush with the reveals.
            for yy in (-3.35,6.35):
                cbox('oak',(2.49*s-.087,yy-1.23,.74),(2.49*s+.087,yy+1.23,4.61),.043)
                BOX((2.49*s-.08,yy-1.23,.74),(2.49*s+.08,yy+1.23,4.61))
                for z in (1,2.85):
                    cbox('wood',(2.49*s-.126,yy-1.01,z),(2.49*s+.126,yy+1.01,z+1.48),.06)
        for y in (-4.78,7.78):
            solid('travertine',(-2.51,y-.22,4.61),(2.51,y+.22,6.17))
        # Colonnaded loggia, with a recessed upper storey and a roof terrace.
        for x in (-7.68,-3.84,0,3.84,7.68):
            if x!=0: capital(x,-8.25,.72,3.31)
        # Split the arch rhythm around a clear central entrance.
        for x in (-5.76,5.76): arcade(x,-8.25,4.03)
        for s in (-1,1):
            capital(s*2.63,-8.25,.72,3.31)
            box('travertine',(s*3.25-.64,-8.56,4.03),(s*3.25+.64,-7.94,6.17))
        solid('ivory',(-2.68,-8.58,5.58),(2.68,-7.92,6.17))
        solid('travertine',(-8.16,-9.04,6.16),(8.16,8.48,6.55))
        box('ivory',(-8.28,-9.13,6.48),(8.28,8.61,6.65))
        solid('stucco',(-8,-5.7,6.55),(8,8,11.02))
        for x in (-5.72,-1.96,1.96,5.72):
            sash(x,-5.7,7.08,1.87,2.99)
            with at(turn=180): sash(x,-8,7.08,1.87,2.99)
        hip(0,1.15,11.31,8.66,7.44,2.7)
        for x in (-7.68,-3.84,3.84,7.68):
            capital(x,-8.25,6.65,4.25)
        box('travertine',(-8.27,-9,10.9),(8.27,-5.58,11.33))
        # Harbour-facing pediment.
        for y in (-9.05,-5.75):
            tri2('stucco',(-8.26,y,11.33),(8.26,y,11.33),(0,y,14.18))
        for t in (-1,1):
            beam('ivory',(0,-9.14,14.18),(t*8.46,-9.14,11.26),.34,.26)
            quad2('roof',(0,-9.18,14.2),(t*8.44,-9.18,11.29),(t*8.44,-5.52,11.29),(0,-5.52,14.2))
        box('travertine',(-8.37,-9.28,11.23),(8.37,-9.03,11.46))
        tube('navy',(0,-9.01,12.58),(0,-9.27,12.58),.953,seg=28)
        star(0,-9.31,12.58,.81)
        if far: return
        for x in (-7.72,-3.83,0,3.83,7.72):
            cbox('chalk',(x-.21,-8.95,6.62),(x+.21,-8.48,7.75),.03)
        box('travertine',(-7.93,-8.97,7.66),(7.93,-8.45,7.81))
        for i in range(40):
            x=-7.55+i*.386
            lathe('chalk',(x,-8.72,6.64),[(.149,0),(.14,.14),(.083,.26),(.14,.5),(.076,.81),(.13,1.04)],8)
        # Signal mast and a pleated two-tone standard.
        tube('steel',(0,-1.6,13),(0,-1.6,18.75),.089,.046,10)
        ball('brass',(0,-1.6,18.76),.121)
        for k in range(16):
            def flagpoint(i,v):
                return (i*.204,-1.6+.26*sin(i*.68),18.6-v*.89-i*.027+.106*sin(i*.73))
            for j,m in enumerate(('navy','red')):
                quad2(m,flagpoint(k,j),flagpoint(k,j+1),flagpoint(k+1,j+1),flagpoint(k+1,j))

def star(x,y,z,r):
    pts=[]
    for i in range(10):
        a=i*pi/5
        w=r*(.45 if i%2 else 1)
        pts.append((x+w*sin(a),y,z+w*cos(a)))
    for i in range(10):
        tri('brass',(x,y-r*.27,z),pts[(i+1)%10],pts[i])

def wall(length):
    solid('ashlar',(0,-.38,-1.2),(length,.38,2.11))
    box('travertine',(0,-.47,2.11),(length,.47,2.33))
    BOX((0,-.096,2.33),(length,.096,3.55))
    n=round(length/4)
    for k in range(n+1):
        x=length*k/n
        box('wall',(x-.32,-.54,-.14),(x+.32,.54,3.52))
        box('chalk',(x-.4,-.62,3.52),(x+.4,.62,3.67))
    if far: return
    for z in (2.43,3.21,3.36):
        box('iron',(0,-.05,z),(length,.05,z+.074))
    for k in range(n*14):
        x=length*(k+.5)/(n*14)
        box('iron',(x-.024,-.027,2.3),(x+.024,.027,3.54))
        tube('iron',(x,0,3.51),(x,0,3.7),.059,.004,5)

def watchtower():
    solid('ashlar',(-2.01,-2.01,-2),(2.01,2.01,4.14))
    solid('wall',(-2.69,-2.69,4.14),(2.69,2.69,4.57))
    for a in range(0,360,90):
        with at(turn=a):
            box('drab',(-2.35,-2.31,4.55),(2.35,-2.12,5.57))
            box('glass',(-2.16,-2.26,5.57),(2.16,-2.16,7.12))
            box('drab',(-2.26,-2.33,7.12),(2.26,-2.1,7.46))
            for x in (-2.22,0,2.22):
                box('iron',(x-.092,-2.36,4.5),(x+.092,-2.16,7.44))
            if far: continue
            box('steel',(-2.41,-2.44,5.46),(2.41,-2.17,5.57))
            for x in (-1.12,1.12):
                box('iron',(x-.047,-2.32,5.49),(x+.047,-2.19,7.22))
            box('iron',(-2.15,-2.29,6.64),(2.15,-2.245,6.73))
            tube('iron',(0,-2.2,4.38),(0,-2.86,4.38),.06,seg=8)
            tube('iron',(0,-2.86,4.42),(0,-2.86,4.86),.059,seg=8)
            cbox('zinc',(-.4,-3.02,4.72),(.4,-2.68,5.15),.066)
            box('lamp',(-.324,-3.046,4.78),(.324,-3.02,5.09))
    BOX((-2.29,-2.29,4.54),(2.29,2.29,7.52))
    box('iron',(-2.66,-2.66,7.42),(2.66,2.66,7.76))
    tube('iron',(1,1,7.76),(1,1,10.45),.093,.025,seg=8)
    ball('port',(1,1,10.51),.111,8,4)
    if far: return
    for z in (8,8.75,9.5):
        tube('steel',(1,.39,z),(1,1.61,z),.022,seg=5)
    tube('zinc',(-1,-1,7.76),(-1,-1,8.35),.216)
    ball('ivory',(-1,-1,8.5),.52,14,9,sz=.71)

def entry():
    # The lower gate faces the quay and leaves the public north path open.
    for s in (-1,1):
        with at(-26.66,3.95*s):
            solid('ashlar',(-.59,-.57,-.27),(.59,.57,4.57))
            box('chalk',(-.72,-.72,4.57),(.72,.72,4.84))
            tube('iron',(0,0,4.84),(0,0,5.1),.29)
            ball('lamp',(0,0,5.27),.29,10,6)
            # Guard cabins set back into the cut on either side.
        with at(-26.57,6.57*s):
            solid('drab',(-1.51,-1.57,-.53),(1.51,1.57,1.18))
            solid('glass',(-1.44,-1.48,1.18),(1.44,1.48,2.52))
            box('iron',(-1.8,-1.87,2.52),(1.8,1.87,2.86))
            for t in (-1,1):
                for i in (-1,0,1):
                    box('drab',(1.44*t-.063,1.47*i-.064,1.16),(1.44*t+.063,1.47*i+.064,2.54))
                box('ivory',(-1.54,t*1.52-.071,1.04),(1.54,t*1.52+.071,1.17))
            box('amber',(-1.534,-1.56,.68),(-1.506,1.56,.87))
    box('navy',(-27.04,-3.97,3.61),(-26.27,3.97,4.71))
    for z in (3.61,4.68):
        box('brass',(-27.11,-4,z),(-27.03,4,z+.047))
    if far: return
    with at(-27.08,0,4.14,-90):
        letters('MILITARY  ZONE',0,0,0,.633)
        for t in (-1,1): star(2.98*t,0,0,.32)
    # Continuous ascent from the quay. The tops of the steps are 20 cm
    # or more above the sloping terrain but flush at each landing.
    n=128
    for i in range(n):
        x=-26+i*40/n
        z=(i+1)*22/n
        solid('travertine' if (i%8)==0 else 'paving',(x,-3.4,z-.81),(x+40/n,3.4,z))
    for s in (-1,1):
        y=s*3.47
        for i in range(32):
            x=-26+i*1.25
            z=(i+1)*.6875
            solid('ashlar',(x,y-.295,z-2.61),(x+1.25,y+.295,z+.12))
            box('travertine',(x,y-.34,z+.12),(x+1.25,y+.34,z+.23))
            tube('iron',(x+.66,y,z+.23),(x+.66,y,z+.94),.062,seg=7)
            if i%4==0:
                box('lamp',(x+.21,y-.36,z-.23),(x+.63,y+.36,z-.12))
        tube('iron',(-26,y,1.29),(14,y,23.29),.088,seg=9)
        tube('steel',(-26,y,1.03),(14,y,23.03),.033,seg=7)

def residence():
    with zone('defence'):
        entry()
        # The wall rests on a battered stone plinth with a flight cut into its west face.
        with at(z=22):
            solid('paving',(14,-25,-.68),(66,25,0))
            with at(65.42,-24.3,0,90): wall(48.6)
            for s in (-1,1):
                with at(14.55,s*4.87,0,s*90): wall(19.43)
                with at(14.55,s*24.3): wall(50.87)
                for x in (18,62):
                    with at(x,s*21): watchtower()
                with at(14.55,s*4.26):
                    solid('ashlar',(-.72,-.68,0),(.72,.68,5.02))
                    box('travertine',(-.89,-.83,4.91),(.89,.83,5.18))
                    ball('brass',(0,0,5.48),.324)
                    # Wrought iron gate leaves opened into the court.
                    with at(0,-s*.59,0,s*12):
                        for z in (.29,2.5,2.8):
                            box('iron',(0,-.057,z),(3.3,.057,z+.13))
                        if not far:
                            for i in range(16):
                                x=i*.213
                                box('iron',(x-.039,-.04,.18),(x+.039,.04,3.13))
                                tube('brass',(x,0,3.13),(x,0,3.34),.091,.001,6)
                        BOX((0,-.06,.12),(3.3,.06,3.15))
                for y in (5,13,21):
                    box('wall',(14.03,y*s-.033,0),(65.11,y*s+.033,.014))
            for x in range(18,65,4):
                box('wall',(x-.033,-24,0),(x+.033,24,.013))
            box('navy',(13.96,-4.21,4.27),(15.02,4.21,5.03))
            if not far:
                with at(13.932,0,4.66,-90): letters("GENERAL'S  RESIDENCE",0,0,0,.585)
    villa()

def sandbags(n):
    rng=random.Random(741+n)
    for k in range(4):
        for i in range(n-(k%2)):
            x=(i-(n-1-k%2)*.5)*.81
            with at(x,rng.uniform(-.041,.041),.14+k*.249,rng.uniform(-6,6)):
                cbox('sandbag',(-.423,-.304,-.14),(.423,.304,.14),.125)
                cbox('drab',(-.416,-.311,-.012),(.416,.311,.012),.008)
    BOX((-.4*n,-.29,0),(.4*n,.29,1.03))

def supply():
    cbox('drab',(-.68,-.46,0),(.68,.46,.74),.069)
    cbox('drab',(-.72,-.49,.74),(.72,.49,.87),.057)
    BOX((-.68,-.46,0),(.68,.46,.87))
    for s in (-1,1):
        for z in (.14,.33,.52):
            box('drab',(-.61,.456*s-.033,z),(.61,.456*s+.033,z+.081))
        cbox('iron',(.48*s-.059,-.51,0),(.48*s+.059,.51,.89),.024)
        cbox('steel',(.48*s-.079,-.53,.59),(.48*s+.079,-.51,.789),.017)
        tube('iron',(.697*s,-.22,.47),(.697*s,.22,.47),.033,seg=6)
    star(0,-.512,.43,.251)

def camera(x,y,z,turn):
    with at(x,y,z,turn):
        cbox('iron',(-.154,-.103,-.2),(.154,.092,.2))
        beam('iron',(0,0,0),(0,-.59,.094),.104,.097)
        tube('iron',(0,-.58,.08),(0,-.58,.302),.092)
        beam('ivory',(0,-.19,.464),(0,-1.03,.276),.34,.285,.051)
        beam('wall',(0,-.16,.625),(0,-1.177,.39),.405,.051)
        tube('iron',(0,-.98,.275),(0,-1.12,.245),.114,seg=14)
        tube('glass',(0,-1.12,.245),(0,-1.147,.238),.081,seg=14)
        ball('port',(.13,-1.059,.208),.014,7,4)

def lamp_post(x,y,h):
    with at(x,y):
        lathe('iron',(0,0,0),[(.212,0),(.22,.192),(.15,.43),(.127,.45),(.072,h-.47),(.27,h-.28)],10)
        tube('lamp',(0,0,h-.3),(0,0,h+.25),.169,.245,8)
        tube('iron',(0,0,h+.25),(0,0,h+.52),.337,.047,8)
        for t in range(4):
            with at(turn=t*90):
                tube('iron',(.17,0,h-.3),(.25,0,h+.25),.021,seg=5)
        ball('brass',(0,0,h+.54),.054)
        LIGHT((0,0,h))
        BOX((-.125,-.125,0),(.125,.125,h))

def cypress(x,y,h,seed):
    # Small stony planting beds at the corners, wind-clipped columnar crowns.
    with at(x,y):
        lathe('travertine',(0,0,0),[(.82,0),(.82,.12),(.72,.19),(.95,.8),(1,.81),(1,.94)],16)
        tube('oak',(0,0,.94),(0,0,1.91),.144,.09)
        BOX((-.72,-.72,0),(.72,.72,1.17))
        rng=random.Random(seed)
        # A continuous tapered canopy with offset sprays climbing its sides.
        blob('pine',(0,0,(1.1+h)/2),.59,.63,(h-1.1)/2,seed,14,12,.19,-.98)
        for i in range(29):
            u=i/29
            a=i*2.39996
            r=(.49-.34*u*u)*rng.uniform(.75,1.08)
            w=.35-.188*u
            z=1.76+u*(h-2.36)
            blob('pine',(r*cos(a),r*sin(a),z),w,w,.65+u*.16,seed*109+i,7,5,.25,-.9)

def sofa():
    cbox('oak',(-1.89,-.58,0),(1.89,.56,.248),.061)
    cbox('leather',(-1.88,.263,.19),(1.88,.6,1.06),.124)
    BOX((-1.86,-.57,0),(1.86,.57,.79))
    for s in (-1,1):
        cbox('leather',(s*1.72-.191,-.626,.19),(s*1.72+.191,.55,.876),.132)
    for i in (-1,0,1):
        x=i*1.027
        cbox('leather',(x-.511,-.63,.244),(x+.511,.339,.51),.112)
        cbox('leather',(x-.511,.177,.5),(x+.511,.411,1.11),.108)
        for k in range(3): ball('brass',(x-.286+k*.286,.174,.824),.019,7,4)

def salon():
    with zone('salon'), at(46,0,22.72,-90):
        # Gilded leaves along both sides of the officer's crest.
        for t in (-1,1):
            for i in range(11):
                x=t*(.84+i*.223)
                z=11.04+.012*i*i*.52
                beam('brass',(x,-9.097,z),(x+.36*t,-9.097,z+.12+i*.031),.067,.109,.032)
                beam('brass',(x,-9.097,z),(x+.33*t,-9.097,z-.09+i*.017),.067,.09,.026)
            for i in range(13):
                x=t*(.26+i*.605)
                cbox('travertine',(x-.144,-9.135,10.06),(x+.144,-8.92,10.29),.021)
        cbox('navy',(-2.39,-8.616,4.943),(2.39,-8.56,5.34),.043)
        letters('G A N N E T',0,-8.64,5.14,.323)
        for t in (-1,1): star(t*1.78,-8.657,5.14,.159)
        # A marble threshold, inset stone borders and a brass compass rose.
        box('marble',(-8,-8.99,0),(8,8.98,.025))
        for s in (-1,1):
            box('navy',(s*6.92-.09,-8.97,.024),(s*6.92+.09,8.86,.03))
            box('navy',(-6.92,s*4.97-.046,.024),(6.92,s*4.97+.046,.03))
            for z in (.13,3.54,5.17):
                cbox('oak',(7.957*s-.12,-4.59,z),(7.957*s+.12,7.6,z+.18),.036)
            for k in range(7):
                y=-4.44+k*1.99
                box('travertine',(7.91*s-.163,y-.14,.22),(7.91*s+.163,y+.14,5.37))
            with at(s*5,1.5,.025):
                cbox('rug',(-2.51,-3.87,0),(2.51,3.87,.032),.009)
                for t in (-1,1):
                    box('brass',(-2.43,t*3.71-.03,.032),(2.43,t*3.71+.03,.038))
                    with at(0,t*2.56,.032,0 if t==1 else 180): sofa()
                lathe('brass',(0,0,.03),[(.64,0),(.57,.062),(.24,.119),(.109,.43),(.36,.52)],16)
                tube('marble',(0,0,.55),(0,0,.65),1.122,seg=32)
                BOX((-.82,-.82,0),(.82,.82,.65))
                lathe('teal',(0,0,.65),[(.117,0),(.218,.18),(.197,.312),(.093,.422),(.134,.49)],16)
                for k in range(10):
                    th=k*TAU/10
                    p=(cos(th)*.262,sin(th)*.262,1.28+.18*sin(3*th))
                    tube('pine',(0,0,1.025),p,.014,seg=5)
                    ball('ivory' if k%2 else 'red',p,.077,8,4)
        ring('brass',0,1.5,.028,1.99,.022,40)
        for i in range(16):
            with at(0,1.5,0,i*22.5):
                h=1.97 if i%2==0 else .981
                tri('brass',(-.16,.37,.036),(0,0,.036),(0,h,.036))
                tri('navy',(0,h,.036),(0,0,.036),(.16,.37,.036))
        # Coffered ceiling and a pair of bronze chandeliers.
        for x in range(-6,7,3):
            for y in (-2.45,.29,3.03,5.77):
                cbox('wood',(x-1.42,y-1.27,5.28),(x+1.42,y+1.27,5.46),.065)
                cbox('oak',(x-1.28,y-1.14,5.245),(x+1.28,y+1.14,5.30),.041)
        for y in (-1.68,4.54):
            tube('brass',(0,y,3.72),(0,y,5.39),.057)
            ring('brass',0,y,3.73,1.17,.064)
            for i in range(12):
                with at(0,y,3.73,i*30):
                    tube('brass',(0,0,.48),(1.17,0,0),.026,seg=6)
                    tube('brass',(1.17,0,0),(1.17,0,.224),.076,seg=7)
                    ball('lamp',(1.17,0,.31),.103,9,6,sz=1.47)
                    ball('ivory',(1.17,0,-.159),.065,8,5,sz=1.82)
            LIGHT((0,y,3.51))

def estate_detail():
    salon()
    with zone('security'):
        for s in (-1,1):
            with at(-31.71,s*3.44,0,90): sandbags(4)
            with at(-28.5,s*6.57):
                camera(.38,0,2.52,-90)
            with at(-31.54,s*5.87,0,-90):
                for x in (-.98,.98):
                    box('iron',(x-.044,-.061,0),(x+.044,.06,2.34))
                cbox('ivory',(-1.24,-.08,1.13),(1.24,.104,2.33),.066)
                box('red',(-1.17,-.094,1.21),(1.17,-.08,2.25))
                letters('RESTRICTED',0,-.117,1.932,.345)
                letters('KEEP OUT',0,-.117,1.488,.279)
                BOX((-1.23,-.09,0),(1.23,.09,2.31))
            with at(-44.1,s*9.2,0,-90): supply()
            with at(-48.72,s*11.86,0,90): sandbags(4)
            with at(-26.6,s*3.94): LIGHT((0,0,5.25))
            for i in range(2):
                with at(-31.93,s*(1.64-i*.41)):
                    tube('iron',(0,0,0),(0,0,.78),.096)
                    tube('amber',(0,0,.58),(0,0,.71),.104)
                    BOX((-.1,-.1,0),(.1,.1,.78))
            # Keep the middle of the approach clear for the player.
            for k in range(10):
                x=-32.7-k*.97
                box('ivory',(x-.59,s*1.97,.007),(x,s*1.97+.077,.017))
            with at(z=22):
                camera(13.81,4.28*s,4.48,-90)
                camera(65.93,15.92*s,3.22,90)
                for x in (20.1,32.15):
                    lamp_post(x,s*4.81,3.6)
                lamp_post(58.5,s*9.54,3.34)
                with at(21.54,s*16.1,0,90): sandbags(5)
                for j in range(2):
                    with at(20+j*1.68,s*11,0,8*s): supply()
                for j in range(3):
                    cypress(24.5+j*3.61,s*12.7,5.5+j*.84,81+int(6*s)+j)
                    cypress(58.37,s*(3+j*4.34),6.3-j*.45,11+int(5*s)+j)
                for x in (25.5,31.1):
                    cypress(x,6.45*s,5.29,int(x*s))
                # Honour standards on either side of the main steps.
                with at(33,8.82*s):
                    tube('travertine',(0,0,0),(0,0,.74),.596,.422)
                    tube('brass',(0,0,.74),(0,0,9.78),.095,.055)
                    ball('brass',(0,0,9.91),.164)
                    beam('brass',(0,-1.13,9.47),(0,1.13,9.47),.074,.074)
                    box('navy',(-.081,-.97,5.36),(.056,.97,9.42))
                    box('red',(-.09,-.973,5.34),(.061,.973,5.74))
                    with at(-.1,0,7.8,-90): star(0,0,0,.746)
                    BOX((-.41,-.41,0),(.41,.41,1.12))
        for x in (-21,-11,-1,9):
            for s in (-1,1):
                LIGHT((x,3.19*s,.55*(x+26)+.53))

"""South lobby and business concierge. Built by make_tower.py."""
def atrium():
    gold, stone, wood, glass = 'g_t_brass','g_t_stone','g_walnut','g_glass'
    frame, velvet, linen, lamp = 'g_t_frame','g_d_velvet','g_a_canvas','g_d_opal'
    x0,x1,y0,y1=-60.28,-35.44,-41,-23
    mid=-32
    # Marble floor runs right through the opening, flush with the main lobby.
    box('g_t_marble',(x0,y0,DEEP),(x1,-22.7,FL))
    PADS.append((x0,y0,x1,-22.7,FL,FL))
    SHELTERS.append((x0,y0,x1,y1,9.3))
    box(stone,(x0,y0,FL),(x0+.38,y1,6.1),col=True)
    box(wood,(x0+.38,y0,FL),(x0+.52,y1,5.95))
    for k in range(90):
        y=y0+.1+.20*k
        box(frame,(x0+.52,y-.017,FL),(x0+.59,y+.017,5.95))
    # Three-storey podium steps down to the garden facade. A shallow barrel
    # vault spans the check-in hall, with two rows of roof lights.
    def arc(x,k,r=0):
        a=k*math.pi/32
        return (x,mid-9*math.cos(a),6+(3.3+r)*math.sin(a))
    for k in range(32):
        a,b,c,d=arc(x0,k),arc(x1,k),arc(x1,k+1),arc(x0,k+1)
        quad2(glass if k in (8,9,10,11,20,21,22,23) else linen,a,b,c,d)
        for x in (x0,x1):
            u,v=arc(x,k),arc(x,k+1)
            quad2(stone if x==x0 else glass,(x,u[1],5.98),(x,v[1],5.98),v,u)
        if k%2==0: cyl(frame,a,b,.052,10)
    for i in range(10):
        x=x0+2.76*i
        for k in range(32):
            cyl(frame,arc(x,k,-.09),arc(x,k+1,-.09),.14,12)
            cyl(gold,arc(x,k,-.23),arc(x,k+1,-.23),.033,10)
        box(frame,(x-.09,y0-.13,FL),(x+.09,y0+.13,6.1))
        box(gold,(x-.037,y0-.15,FL),(x+.037,y0+.15,6.1))
    for k in range(7):
        y=y0+3*k
        cyl(frame,(x1,y,FL),(x1,y,arc(x1,16)[2] if k==3 else 6+3.3*math.sqrt(max(0,1-((y-mid)/9)**2))),.092,16)
    for a,b in [((x0,y0),(x1,y0)),((x1,y0),(x1,y1))]:
        X,Y=a; U,V=b
        quad2(glass,(X,Y,.6),(U,V,.6),(U,V,6),(X,Y,6))
        box(stone,(X-.15,Y-.15,FL),(U+.15,V+.15,.6))
        collide((X-.1,Y-.1,FL),(U+.1,V+.1,6))
        for z in (.6,3.8,5.9): box(frame,(X-.08,Y-.08,z),(U+.08,V+.08,z+.095))
    box(frame,(-52.05,-23.28,3.28),(-43.67,-22.72,4))
    text(lamp,'THE   WINTER   GARDEN',.45,(-47.86,-22.68,3.50),'N',depth=.012)
    # Bronze and walnut check-in counter with fluting, daylight clocks and
    # a backlit reveal. Local labels match the faces below.
    box(wood,(-58,-36,.22),(-56.95,-28,1.26),col=True)
    rbox('g_t_marble',(-58.12,-36.13,1.26),(-56.79,-27.87,1.36),.04)
    box('g_t_onyx',(-56.95,-36,.26),(-56.91,-28,.39))
    for i in range(80):
        y=-35.95+i*.10
        cyl(gold,(-56.94,y,.4),(-56.94,y,1.25),.018,8)
    for i,city in enumerate(('LONDON','PARIS','TOKYO')):
        y=-34.7+i*2.7
        cyl(gold,(-59.65,y,3.76),(-59.55,y,3.76),.75,48)
        cyl(linen,(-59.55,y,3.76),(-59.53,y,3.76),.704,48)
        def face(a,r): return (-59.50,y+r*math.sin(a),3.76+r*math.cos(a))
        for j in range(12):
            a=TAU*j/12
            cyl(frame,face(a,.56),face(a,.67),.017,8)
        text(lamp,city,.265,(-59.6,y,2.52),'E',depth=.012)
        for z in (1.36,1.49): rbox(frame,(-57.66,y-.21,z),(-57.42,y+.21,z+.035),.012)
        cyl(frame,(-57.54,y,1.36),(-57.54,y,1.57),.028,16)
        rbox('g_black',(-57.61,y-.27,1.47),(-57.54,y+.27,1.82),.026)
        box('g_lcd',(-57.615,y-.25,1.49),(-57.61,y+.25,1.80))
        # Display clocks set to ten past ten in London.
        cyl('g_black',face(0,0),face((10+1/6+[0,1,9][i])*TAU/12,.37),.029,12)
        cyl('g_black',face(0,0),face(TAU/6,.53),.017,12)
    # Two seating islands. Upholstery, piping, brass shoes and marble tables.
    for cy in (-28.1,-36):
        cx=-41.9
        box('g_d_trim',(cx-3.85,cy-3.35,FL),(cx+3.85,cy+3.35,FL+.012))
        box('g_d_carpet',(cx-3.73,cy-3.23,FL+.012),(cx+3.73,cy+3.23,FL+.023))
        for s in (-1,1):
            x=cx+s*2.36
            rbox(velvet,(x-.62,cy-2,.35),(x+.62,cy+2,.59),.095)
            collide((x-.62,cy-2,FL),(x+.62,cy+2,1.08))
            for j in range(3):
                y=cy+(j-1)*1.21
                rbox(velvet,(x-.54,y-.60,.58),(x+.54,y+.60,.79),.09)
                X=x+s*.48
                rbox(velvet,(X-.15,y-.6,.70),(X+.15,y+.60,1.33),.105)
                if j!=1: ball(linen,(x+s*.21,y,.99),.33,.44,.88,20,12)
            for e in (-1,1):
                y=cy+e*1.92
                rbox(velvet,(x-.6,y-.115,.53),(x+.6,y+.115,1.04),.073)
                for u in (-.48,.48): cyl(gold,(x+u,y,.24),(x+u,y,.4),.045,12)
        for y in (cy-.84,cy+.84):
            cyl(frame,(cx,y,.24),(cx,y,.29),.43,36)
            cyl(gold,(cx,y,.29),(cx,y,.66),.095,24)
            cyl('g_t_marble',(cx,y,.65),(cx,y,.726),.72,48)
            collide((cx-.59,y-.59,.24),(cx+.59,y+.59,.73))
            for k,mat in enumerate((wood,linen,velvet)):
                rbox(mat,(cx-.25+k*.022,y-.19,.73+k*.04),(cx+.25,y+.19,.769+k*.04),.009)
        for x in (-37,-54):
            cyl(stone,(x,cy,FL),(x,cy,1.02),.38,32,r1=.53)
            cyl('g_soil',(x,cy,1.02),(x,cy,1.04),.49,32)
            POTS.append(('palm',x,cy,1.04,.47,True))
            collide((x-.38,cy-.38,FL),(x+.38,cy+.38,1.03))
    # Cascades of opal pendants along the main axis.
    for x in (-55,-49,-42):
        for j in range(32):
            a=TAU*j/32
            X,Y=x+1.57*math.cos(a),mid+1.57*math.sin(a)
            h=5.1+.68*math.sin(3*a)
            cyl(gold,(X,Y,h),(X,Y,9.30),.014,8)
            cyl(gold,(X,Y,h-.21),(X,Y,h),.091,16)
            ball(lamp,(X,Y,h-.39),.144,1,1.6,16,10)
        LIGHTS.append((x,mid,4.2))
    for y in (-37,-27): LIGHTS.append((-48,y,5.1))


"""Airside end of Operations. Built by make_airfield.py in the same mesh
and navigation export. Dimensions are local metres, +Y north, +Z up.
"""

OAK, INK, BRONZE = 'a_gate_oak', 'a_gate_ink', 'a_gate_bronze'
LINEN, AMBER, DIFFUSER = 'a_gate_linen', 'a_gate_amber', 'a_gate_light'


def gate_facade():
    # The upper panes already follow the wing in ops_roof. Continue that
    # curtain wall down to the sill, leaving the full centre bay clear.
    head = OH + 1.15
    for y in (OY0, OY1):
        box(GLASS, (OX0, y-.03, OF+.24), (HALL_END, y+.03, head))
        collide((OX0, y-.12, OF), (HALL_END, y+.12, head))
        box(STEEL, (OX0, y-.12, OF), (HALL_END, y+.12, OF+.24))
        for x in [OX0] + [WX0+2.3*i for i in range(3,13)] + [HALL_END]:
            box(STEEL, (x-.052, y-.12, OF), (x+.052, y+.12, head))
        for z in (OF+.24, 3.18, head):
            box(STEEL, (OX0, y-.1, z-.05), (HALL_END, y+.1, z+.05))
    for a,b,n in ((41,49.8,4), (53.2,63,5)):
        box(GLASS, (149.97,a,OF+.17), (150.03,b,head))
        box(STEEL, (149.88,a,OF), (150.12,b,OF+.17))
        collide((149.88,a,OF), (150.12,b,head))
        for k in range(n+1):
            y = a + k*(b-a)/n
            box(STEEL, (149.88,y-.05,OF), (150.12,y+.05,head))
        for z in (OF+.17, 3.18, head):
            box(STEEL, (149.89,a,z-.05), (150.11,b,z+.05))
    put_pair('slide_tall', 'l', AUTO | NPC, (150.18,51.5,OF), 90, 1.7, 2.85, 1.73, .8, 0, 'steel')
    box(INK, (149.72,47.9,3.05), (150.42,55.1,head+.04))
    for y in (49.67,53.33):
        box(INK, (149.66,y-.13,OF), (150.1,y+.13,3.05))
        box(AMBER, (149.65,y-.035,OF), (149.67,y+.035,3.05))
    text(LINEN, 'GATE', .83, (150.43,50.7,3.49), 'E', .012)
    text(AMBER, '01', 1.32, (150.43,53.05,3.32), 'E', .012)
    # A cantilevered timber canopy over the two passenger lanes. Its outer
    # lip stays behind the shuttle's turning path.
    box(INK, (146.65,46.6,3.44), (149.95,56.4,4.35))
    box(BRONZE, (146.62,46.58,4.31), (149.96,56.42,4.4))
    box(DIFFUSER, (146.63,46.6,3.44), (146.7,56.4,3.48))
    text(LINEN, 'I S L A N D   A I R', .72, (146.64,52.62,3.66), 'W', .012)
    text(AMBER, '01', .99, (146.64,47.83,3.56), 'W', .012)
    for k in range(33):
        y = 46.7+k*.3
        box(OAK, (146.76,y,3.33), (149.74,y+.18,3.45))
    for y in (48.5,51.5,54.5):
        cyl(DIFFUSER, (148.1,y,3.28), (148.1,y,3.36), .18, 18)
        LIGHTS_IN.append((148.1,y,3.17,.54))
    # A flush landing over the projecting foundation, with a shallower
    # intermediate tread for the rise from the apron.
    box('a_conc_f', (149.58,48.6,0), (150,54.4,OF+.005), col=True)
    box('a_conc_f', (148.82,48.6,0), (149.58,54.4,.12), col=True)
    for y in (48.75,54.25):
        box(BRONZE, (148.83,y-.04,.12), (149.58,y+.04,.126))
        box(AMBER, (149.57,y-.13,.14), (149.6,y+.13,.185))


def gate_ceiling():
    # A run of curved laminated ribs on either side of the open skylight.
    # Leave the structural cross beams exposed in the gap down the centre.
    for i in range(36):
        x = 150.5 + .6*i
        for start,end in ((41.1,50.32),(53.68,62.9)):
            def section(y):
                z = wing_soffit(x,y)
                fall = .47+.46*(1+math.cos(.43*x+.44*y))
                return [(x+dx,y,z-h) for dx,h in ((-.069,-.01),(.069,-.01),(.069,fall),(-.069,fall))]
            a = section(start)
            for k in range(1,11):
                b = section(start+(end-start)*k/10)
                for j in (1,2,3):
                    m = DIFFUSER if i%7 == 3 and j==2 else OAK
                    quad(m, a[j], a[(j+1)%4], b[(j+1)%4], b[j])
                if k==1: quad(OAK, *a[::-1])
                a = b
            quad(OAK, *a)
    # A pair of suspended, stepped light rings over each seating island.
    for x in (155.6,162.6,168.5):
        for y in (45.65,57.65):
            base = 4.65+.32*math.cos(.8*x) + (.44 if y<50 else 0)
            for r,z in ((1.38,base),(.88,base-.46)):
                def ring(k,offset,dz):
                    t = TAU*k/40
                    return (x+(r+offset)*math.cos(t),y+(r+offset)*math.sin(t),z+dz)
                for k in range(40):
                    for mat,s,t in ((BRONZE,(.065,.16),(-.065,.16)), (BRONZE,(.065,.035),(.065,.16)),
                                    (BRONZE,(-.065,.16),(-.065,.035)), (DIFFUSER,(-.065,.035),(.065,.035))):
                        quad(mat,ring(k,*s),ring(k+1,*s),ring(k+1,*t),ring(k,*t))
                for k in (0,10,20,30):
                    a,b,h = ring(k,0,.16)
                    cyl(STEEL,(a,b,h),(a,b,wing_soffit(a,b)),.012,5,False)
            LIGHTS_IN.append((x,y,base-.57,1.05))
    SHELTERS.append((OX0, OY0, HALL_END, OY1, wing_soffit(161,52)))



def gate_row(x,y,kind,mat,face=1):
    """Four upholstered seats on one pedestal beam. The +Y seats in the
    two reserved rows match Regional::pickup, down to the cushion height."""
    def piece(g,a,b,c,d,lo,hi):
        box(g, (x+a,y+face*b,OF+lo), (x+c,y+face*d,OF+hi))
    piece(STEEL,-.36,-.09,2.94,.09,.22,.33)
    for dx in (.03,2.55):
        piece(STEEL,dx-.055,-.075,dx+.055,.075,0,.29)
        piece(BRONZE,dx-.065,-.29,dx+.065,.29,.01,.055)
    for k in range(4):
        dx = k*.86
        piece(STEEL,dx-.27,-.23,dx+.27,.25,.32,.4)
        # A continuous bent shell with a rounded front lip and reclined
        # back. The collision seat surface remains at the actor's hip.
        profile = [(.31,.5),(.34,.48),(.34,.425),(.3,.4),(-.32,.4),
                   (-.4,.51),(-.51,1.08),(-.50,1.15),(-.45,1.18),
                   (-.37,1.18),(-.34,1.14),(-.23,.56),(-.19,.5)]
        def point(side,j):
            d,h = profile[j]
            return x+dx+side*.34, y+face*d, OF+h
        for j in range(len(profile)-1):
            # Cross-section runs clockwise on the right, reversed when
            # facing south. Cap the two sides from the bend at the seat.
            quad(mat, point(-face,j),point(face,j),point(face,j+1),point(-face,j+1))
            for s in (-face,face):
                order = (j+1,j) if s==face else (j,j+1)
                tri(mat,point(s,-1),point(s,order[0]),point(s,order[1]))
        quad(mat, point(-face,-1),point(face,-1),point(face,0),point(-face,0))
        if kind:
            SEATS.append((kind,x+dx,y,OF+.5,0,face))
    for k in range(5):
        d = -.43 + k*.86
        piece(BRONZE,d-.031,-.135,d+.031,-.07,.3,.675)
        piece(INK,d-.049,-.27,d+.049,.24,.665,.72)
    collide((x-.46,y-.33,OF), (x+3.04,y+.33,OF+.5))


def gate_planter(x,y):
    # Reuse the game's animated indoor plants, with a larger bronze rim.
    cyl(INK,(x,y,OF),(x,y,OF+.69),.38,20,r1=.50)
    cyl(BRONZE,(x,y,OF+.65),(x,y,OF+.71),.51,20)
    cyl(BLACK,(x,y,OF+.71),(x,y,OF+.72),.46,20)
    POTS.append(('any',x,y,OF+.72,.435,True))
    collide((x-.37,y-.37,OF),(x+.37,y+.37,OF+.7))


def gate_bag(x,y,mat,h):
    z = OF+.08
    for s in (-1,1):
        for t in (-1,1):
            a,b = x+s*.165,y+t*.085
            cyl(STEEL,(a-.026,b,z-.03),(a+.026,b,z-.03),.047,8)
        a = x+s*.09
        cyl(GALV,(a,y,z+h),(a,y,z+h+.33),.014,6)
    box(INK,(x-.11,y-.02,z+h+.32),(x+.11,y+.02,z+h+.36))
    box(mat,(x-.21,y-.13,z),(x+.21,y+.13,z+h))
    box(STEEL,(x-.216,y-.013,z-.003),(x+.216,y+.013,z+h+.003))
    for i in range(-2,3):
        a = x+i*.073
        box(mat,(a-.018,y-.142,z+.05),(a+.018,y+.142,z+h-.05))
    box('a_board',(x+.052,y-.148,z+h-.16),(x+.105,y-.142,z+h-.03))
    collide((x-.21,y-.13,OF),(x+.21,y+.13,z+h))


def gate_desk():
    # Oak tambour front facing the passengers coming from Operations.
    x,y = 154.6,46.6
    box(INK,(x-.49,y-2.1,OF),(x+.48,y+2.1,OF+1.03),col=True)
    for i in range(42):
        a = y-2.07+i*.1
        box(OAK,(x+.47,a,OF+.15),(x+.54,a+.066,OF+.98))
    box(DIFFUSER,(x+.48,y-2.08,OF+.10),(x+.5,y+2.08,OF+.14))
    box(BRONZE,(x-.53,y-2.15,OF+1.02),(x+.57,y+2.15,OF+1.07))
    box(WHITE,(x-.55,y-2.18,OF+1.07),(x+.60,y+2.18,OF+1.12))
    box(INK,(x+.53,y-.68,OF+.31),(x+.57,y+.68,OF+.84))
    text(LINEN,'G A T E   0 1',.26,(x+.58,y,OF+.47),'E',.005)
    for a in (y-1.13,y+1.13):
        box(STEEL,(x-.21,a-.15,OF+1.12),(x-.03,a+.15,OF+1.145))
        box(STEEL,(x-.17,a-.04,OF+1.14),(x-.1,a+.04,OF+1.47))
        box(INK,(x-.17,a-.33,OF+1.29),(x-.085,a+.33,OF+1.69))
        box('a_screen',(x-.175,a-.30,OF+1.315),(x-.17,a+.30,OF+1.66))
        box(BLACK,(x-.49,a-.20,OF+1.12),(x-.3,a+.20,OF+1.14))
        box(STEEL,(x+.26,a+.16,OF+1.12),(x+.45,a+.46,OF+1.26))
        box('a_exit',(x+.44,a+.21,OF+1.19),(x+.46,a+.41,OF+1.215))
    SPOTS.append(('group',153.45,y+1.1,OF,1,0))
    # A two-sided suspended sign with an amber gate number.
    for a in (y-1.76,y+1.76):
        cyl(STEEL,(x,a,3.98),(x,a,wing_soffit(x,a)),.024,6)
    box(INK,(x-.13,y-2.21,3.08),(x+.13,y+2.21,4.0))
    for s,face in ((1,'E'),(-1,'W')):
        text(AMBER,'01',1.0,(x+.14*s,y-s*1.52,3.19),face,.012)
        text(LINEN,'BOARDING',.46,(x+.14*s,y+s*.61,3.37),face,.009)
    box(DIFFUSER,(x-.08,y-2.14,3.04),(x+.08,y+2.14,3.08))
    LIGHTS_IN.append((x,y,2.91,.56))


def gate_portal():
    # Carry the end wall up to the arch. The passenger concourse stays
    # completely open at floor level where the old corridor starts.
    for j in range(22):
        y = 41+j
        a,b = wing_soffit(172,y), wing_soffit(172,y+1)
        quad2(INK, (171.8,y,3.55),(171.8,y+1,3.55),(171.8,y+1,b),(171.8,y,a))
    for lo,hi in ((41,50.15),(52.85,63)):
        box(INK,(171.79,lo,OF),(171.86,hi,3.56))
        for k in range(round((hi-lo)/.24)):
            y = lo+.11+.24*k
            box(OAK,(171.64,y-.065,OF),(171.82,y+.065,wing_soffit(172,y)))
        box(BRONZE,(171.6,lo,OF),(171.78,hi,OF+.21))
    box(INK,(171.37,49.57,3.22),(172.1,53.43,4.14))
    for y in (49.92,53.08):
        box(INK,(171.38,y-.22,OF),(171.8,y+.22,3.25))
        box(DIFFUSER,(171.37,y-.035,OF+.02),(171.39,y+.035,3.23))
    text(LINEN,'ARRIVALS',.51,(171.36,51.5,3.53),'W',.012)
    box(AMBER,(171.36,49.6,3.24),(171.39,53.4,3.31))
    LIGHTS_IN.append((171,51.5,3.12,.66))
    # Backlit airline logotype and a wall of route information.
    box(INK,(171.51,42.38,1.35),(171.78,48.68,4.94))
    text(LINEN,'I S L A N D',.83,(171.5,45.53,3.08),'W',.009)
    text(AMBER,'A I R',.46,(171.5,45.53,2.38),'W',.008)
    for y in (43.22,46.36):
        box(BRONZE,(171.48,y,2.54),(171.53,y+1.48,2.57))
    for i in range(3):
        y=46.49-i*.59
        quad2(AMBER,(171.49,y,3.94),(171.49,y-.38,3.94),
              (171.49,y-.91,4.52),(171.49,y-.54,4.52))
    box(BRONZE,(171.53,54.64,1.15),(171.79,61.34,4.3))
    box(INK,(171.45,54.69,1.20),(171.54,61.29,4.25))
    text(AMBER,'DEPARTURES',.54,(171.44,60.9,3.56),'W',.012,'LEFT')
    text(LINEN,'GATE',.32,(171.44,55.55,3.59),'W',.008)
    for i,(label,value) in enumerate((('GH 08    REGIONAL','01'),('SHUTTLE    APRON','01'),('CREW    OPERATIONS','EAST'))):
        z=3.24-.68*i
        box(BRONZE,(171.43,54.96,z),(171.46,61,z+.02))
        text(LINEN,label,.34,(171.44,60.9,z-.47),'W',.008,'LEFT')
        text(AMBER,value,.31,(171.44,55.55,z-.46),'W',.008)
    SPOTS.append(('wall',169.5,58.4,OF,1,0))


def departure_hall():
    gate_facade()
    gate_ceiling()
    gate_portal()
    gate_desk()
    flat('a_floor',150,41,172,63,OF+.004)
    # Continuous stone path from the interior to the apron, with bronze
    # inlays and a recessed mat inside the automatic doors.
    for y in (49.67,53.33):
        flat(INK,150.1,y-.14,171.61,y+.14,OF+.009)
        flat(BRONZE,150.1,y-.034,171.61,y+.034,OF+.014)
    flat('a_carpet',150.28,49.94,152.65,53.06,OF+.012)
    for k in range(13):
        x=150.38+.18*k
        flat(STEEL,x,49.94,x+.024,53.06,OF+.017)
    for x0,y0,x1,y1 in ((158.7,42.38,165.15,48.76),(153.6,54.1,165.5,61.78)):
        flat('a_carpet_b',x0,y0,x1,y1,OF+.009)
        for y in (y0+.09,y1-.12):
            flat(BRONZE,x0+.09,y,x1-.09,y+.03,OF+.014)
    for y in (44,47):
        gate_row(161.2,y,None,'a_gate_teal')
    for y in (55.3,58.4,60.9):
        gate_row(155.1,y,'brief','a_seat',-1)
        gate_row(161.2,y,'wait','a_gate_teal',-1)
    for x,y in ((151.4,42.3),(151.4,48.2),(151.4,54.7),(151.4,61.6),
                (159.5,43.9),(159.5,47.1),(159.5,55.25),(159.5,60.85),
                (170.27,42.42),(170.27,48.45),(170.27,54.73),(170.27,61.49)):
        gate_planter(x,y)
    gate_bag(164.8,43.94,'a_book_r',.61)
    gate_bag(160.25,47.12,INK,.52)
    gate_bag(164.72,58.42,'a_leather',.62)
    gate_bag(154.17,55.26,'a_book_b',.48)
    # High workbench with power strips facing the parked aircraft.
    box(OAK,(150.38,55.92,OF+1),(151.12,60.46,OF+1.09))
    for y in (56.1,58.2,60.28):
        box(INK,(150.46,y-.04,OF),(151.04,y+.04,OF+1.01))
        box(INK,(150.46,y-.11,OF+1.09),(150.58,y+.11,OF+1.17))
        box(AMBER,(150.58,y-.06,OF+1.11),(150.59,y+.06,OF+1.13))
    collide((150.38,55.92,OF),(151.12,60.46,OF+1.09))
    for y in (56.54,57.64,58.74,59.84):
        cyl(STEEL,(151.56,y,OF),(151.56,y,OF+.05),.29,16)
        cyl(BRONZE,(151.56,y,OF+.05),(151.56,y,OF+.66),.052,10)
        cyl('a_leather_l',(151.56,y,OF+.66),(151.56,y,OF+.75),.268,18)
        collide((151.34,y-.22,OF),(151.78,y+.22,OF+.75))
    for x in (155.6,162.6,168.5):
        cyl(DIFFUSER,(x,51.5,4.87),(x,51.5,4.97),.33,20)
        cyl(STEEL,(x,51.5,4.97),(x,51.5,wing_top(x,51.5)),.017,6)
        LIGHTS_IN.append((x,51.5,4.76,.75))
    SPOTS.append(('window',156.9,42.1,OF,0,-1))
    SPOTS.append(('window',152.76,62.12,OF,0,1))
    for name,x,y,via in (('gate_w',152.7,51.5,'o_wdoor'), ('gate_staff',152.7,46.6,'gate_w'),
                         ('gate_desk',158,46.6,'o_cw'), ('gate_aisle',153,57,'gate_w'),
                         ('gate_rows',166.6,57,'o_c170'), ('gate_board',169.4,57,'gate_rows'),
                         ('gate_lounge',166.6,45.5,'o_c170')):
        NODES.append((name,x,y,OF))
        LINKS.append((name,via))
    LINKS.append(('gate_aisle','gate_rows'))

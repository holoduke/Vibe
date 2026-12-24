"""Glulam basketball hall, west stand, and glazed club wing. Executed by make_club.py."""


def roof_z(x):
    return 9.0 + 5.85*(1-((x-15)/18)**2)


def roof(far=False):
    for i in range(-12,12):
        a,b = 15+i*1.5, 15+(i+1)*1.5
        u,v = roof_z(a),roof_z(b)
        skylight = -1 <= i < 1
        m = ('farpane' if far else 'glass') if skylight else 'copper'
        if far:
            quad(m,(a,-50,u),(b,-50,v),(b,-4,v),(a,-4,u))
            continue
        beam(m,(a,-27,u),(b,-27,v),46,.135,0)
        block('bronze' if skylight else 'iron',a,-27,u,.067,46,.115)
        # Exposed wood ceiling, with a continuous two-panel lantern along the ridge.
        if not skylight:
            beam('oak',(a,-27,u-.155),(b,-27,v-.155),45.95,.115,0)
        for y in (-50,-4):
            beam('bronze',(a,y,u-.18),(b,y,v-.18),.18,.56,0)
        # A stepped collision surface follows the curve over the court.
        BOX((a,-49,(u+v)/2-.34),(b,-5,(u+v)/2+.035))
    if far:
        return
    for j in range(9):
        y = -49+j*5.5
        for i in range(-9,9):
            a,b = 15+i*2,15+(i+1)*2
            beam('cedar',(a,y,roof_z(a)-.53),(b,y,roof_z(b)-.53),.36,.71,0)
            with close():
                beam('honey',(a,y,roof_z(a)-.894),(b,y,roof_z(b)-.894),.392,.102,0)
        for x in (-1.6,31.6):
            # Transfer the centre rib onto a lintel above each open passage.
            if j == 4:
                block('cedar',x,y,4.76,.62,6.8,.61)
                block('cedar',x,y,5.37,.62,.56,4.15)
            for yy in (y-3.13,y+3.13) if j==4 else (y,):
                block('cedar',x,yy,0,.62,.56,9.52,.04,True)
                block('bronze',x,yy,.18,.66,.6,.78,.024)
            for s in (-1,1):
                beam('oak',(x,y,5.75),(x+(2.6 if x<0 else -2.6),y+1.4*s,10.43),.22,.34,0)
        block('iron',15,y,14.87,3.15,.095,.08)
        if j in (0,8):
            for i in range(-12,12):
                a,b = 15+i*1.5,15+(i+1)*1.5
                d,e = roof_z(a),roof_z(b)
                quad2('glass',(a,y,8.32),(b,y,8.32),(b,y,e-.18),(a,y,d-.18))
                block('iron',a,y,8.32,.08,.115,d-8.32)
    # Suspended light rails with dark baffles, power feeds and warm light strips.
    for x in (8,22):
        for j in range(8):
            y = -46.25+5.5*j
            for s in (-1,1):
                post('iron',x,y+s*1.76,roof_z(x)-8.91,.013,8.65,8)
            block('iron',x,y,8.53,.39,4.52,.155,.03)
            for s in (-1,1):
                block('led',x+s*.094,y,8.493,.126,4.34,.04)
            if j%2==0:
                room(x,y+2.55,8.44,2.1)
    for y in (-38,-27,-16):
        for s in (-1,1):
            post('iron',15+s*.17,y,4.17,.018,9.85,8)
        lathe('iron',(15,y,9.42),[(.58,0),(.58,.095),(.21,.36),(.19,.57)],24)
        post('bronze',15,y,.063,.583,9.397,24)
        post('led',15,y,.034,.53,9.369,24)
        room(15,y,9.32,1.9)


def curtain(length,height,opening=0):
    # Local glass frontage faces south. Each opening is clear down to the finished floor.
    for s in (-1,1):
        a,b = opening/2,length/2
        n = math.ceil((b-a)/2.55)
        block('glass',s*(a+b)/2,0,.27,b-a,.04,height-.29)
        BOX((a if s==1 else -b,-.076,0),(b if s==1 else -a,.076,height))
        block('basalt',s*(a+b)/2,0,0,b-a,.27,.3)
        for i in range(n+1):
            block('iron',s*(a+(b-a)*i/n),0,.22,.102,.18,height-.22)
        block('bronze',s*(a+b)/2,0,1.02,b-a,.09,.05)
    if opening:
        block('glass',0,0,3.6,opening,.04,height-3.6)
        for s in (-1,1):
            block('bronze',s*opening/2,0,0,.19,.28,3.65)
    block('iron',0,0,3.56,length,.23,.115)
    block('iron',0,0,height-.15,length,.25,.16)


def shell():
    records.extend(['shelter -2 5 32 49 14.8','shelter 32 5 56 49 6.48','shelter 56 20 62 34 5.6'])
    roof()
    for x in (-2,32):
        with at(x,-27,0,90 if x>0 else -90):
            curtain(44,9.3,5.6)
        for i in range(8):
            if i in (3,4):
                continue
            block('green',x,-46.25+5.5*i,0,.42,5.22,2.66)
    for y in (-49,-5):
        with at(15,y,0,0 if y==-49 else 180):
            curtain(34,8.47,5.4)
            for i in range(-16,17):
                if abs(i)>3:
                    block('cedar',i,-.27,.14,.158,.51,8.38)
            block('honey',0,-.31,7.76,34,.5,.49)
    for y in (-49,-5):
        with at(44,y,0,0 if y==-49 else 180):
            curtain(24,5.94,3.6)
    with at(56,-27,0,90):
        curtain(44,5.94,6.6)
        for i in range(-21,22):
            if abs(i)>=7:
                with at(i,-.39,.15,-24):
                    block('honey',0,0,0,.108,.62,5.75,.014)
        for s in (-1,1):
            block('limestone',s*5.54,-.54,0,1.54,1.61,5.45,.045,True)
            block('bronze',s*5.54,-1.37,.38,.76,.045,4.5)
            block('led',s*5.54,-1.404,.59,.07,.012,4.0)
        block('cedar',0,-2.86,5.18,14.4,6.1,.37)
        block('iron',0,-5.95,4.63,14.4,.33,1.07,.03)
        block('bronze',0,-6.14,4.62,14.45,.09,.085)
        sign('W E S T    C O U R T',0,-6.14,5.15,.84)
        sign('A T H L E T I C    C L U B',0,-.18,4.14,.42)
        for s in (-1,1):
            beam('bronze',(s*5.73,-3.96,0),(s*6.84,-5.54,5.2),.255,.27)
            beam('bronze',(s*5.73,-3.96,0),(s*4.4,-3.36,5.2),.255,.27)
            block('basalt',s*5.73,-3.96,0,.63,.6,.45,.04,True)
        for i in range(-5,6):
            block('led',i,-2.88,5.126,.064,4.81,.06)
        room(0,-3.91,4.91,1.12)
    # The lower wing has a deep bronze fascia, timber soffit and standing seams above.
    block('oak',44.65,-27,5.9,25.44,45.55,.37,0,True)
    block('copper',44.65,-27,6.27,25.5,45.61,.21)
    for i in range(31):
        block('iron',32.25+i*.826,-27,6.475,.045,45.6,.06)
    block('bronze',57.43,-27,5.965,.15,45.72,.47)
    for y in (-49.8,-4.2):
        block('bronze',44.7,y,5.965,25.54,.15,.47)
    for y in (-33,-21):
        # Both training rooms open onto the reception hall.
        with at(44,y):
            curtain(24,5.92,4.8)
    for y in (-15,-27,-39):
        for x in (37.5,44,50.5):
            block('iron',x,y,5.74,.34,8.6,.155)
            block('led',x,y,5.724,.116,8.37,.027)
            room(x,y,5.57,1.17)


def basket():
    block('ink',0,-3.03,.026,1.53,1.49,.53,.069,True)
    block('blue',0,-2.82,.33,1.09,.92,1.68,.105,True)
    for s in (-1,1):
        beam('iron',(s*.38,-3.45,.53),(s*.38,-1.48,3.61),.155,.155)
        beam('steel',(s*.38,-2.48,2.0),(s*.38,.86,3.2),.09,.12)
        beam('iron',(s*.38,-1.48,3.61),(s*.38,1.15,3.61),.16,.19)
    block('glass',0,1.2,2.9,1.8,.044,1.05)
    for s in (-1,1):
        block('paint',s*.9,1.2,2.86,.049,.083,1.14)
        block('paint',0,1.2,3.425+s*.548,1.86,.084,.049)
        block('paint',s*.295,1.232,3.05,.038,.016,.45)
        block('paint',0,1.232,3.259+s*.214,.615,.016,.036)
    block('orange',0,1.3,3.03,.16,.22,.044)
    with close():
        for i in range(32):
            a,b = TAU*i/32,TAU*(i+1)/32
            tube('orange',(.228*cos(a),1.575+.228*sin(a),3.05),
                 (.228*cos(b),1.575+.228*sin(b),3.05),.012,seg=7,caps=False)
        # Rim brace, breakaway spring housing, and the shot clock over the glass.
        for s in (-1,1):
            tube('orange',(s*.06,1.3,2.93),(s*.15,1.42,3.04),.012,seg=7)
        block('ink',0,1.27,2.94,.16,.12,.09,.015)
        block('ink',0,1.02,4.06,.62,.2,.42,.03)
        sign('24',0,1.125,4.15,.31,'timer',180)
        for i in range(12):
            for s in (-1,1):
                a = i*pi/6
                rope('net',[(r*cos(a+s*k*.29),1.575+r*sin(a+s*k*.29),3.05-k*.095)
                            for k,r in enumerate((.225,.19,.154,.132,.137))],.0035,4)


def hardwood():
    flat('floor',0,0,33.55,43.6,.014,(4.8,2.24))
    border(0,0,15,28,.065,'lines',.032)
    stripe(-7.5,0,7.5,0,.065,'lines',.032)
    arc(0,0,1.8,.065,0,TAU,'lines',.033)
    arc(0,0,1.42,.12,0,TAU,'key',.031)
    # Two bronze chevrons inlaid at centre court.
    for k in (-.35,.35):
        for s in (-1,1):
            stripe(k, -.5,k+.31*s,.51,.119,'teal',.038)
    for s in (-1,1):
        with at(0,-14*s,0,0 if s==1 else 180):
            basket()
            flat('key',0,2.9,4.9,5.8,.021,(4.8,2.24))
            border(0,2.9,4.9,5.8,.063,'lines',.033)
            arc(0,5.8,1.8,.061,0,TAU,'lines',.034)
            arc(0,1.575,1.27,.063,0,pi,'lines',.034)
            a = math.acos(6.6/6.75)
            arc(0,1.575,6.75,.064,a,pi-a,'lines',.034)
            for side in (-1,1):
                stripe(side*6.6,0,side*6.6,1.575+6.75*sin(a),.064,'lines',.034)
                for j in range(4):
                    flat('lines',side*2.52,1.75+j*.88,.18,.056,.034)
            block('ink',0,-7.51,4.63,6.81,.29,2.9,.05)
            block('bronze',0,-7.33,4.72,6.52,.07,.063)
            sign('WEST COURT',0,-7.33,7.05,.41,turn=180)
            sign('08:00',0,-7.33,6.04,.84,'timer',180)
            for j,label in ((-1,'HOME'),(1,'AWAY')):
                sign(label,j*2.32,-7.33,6.53,.37,'screen',180)
                sign('00',j*2.32,-7.33,5.63,.88,'letters',180)
    # Officials and both teams sit between the stands, clear of the walk through the middle.
    with close():
        with at(-9.3,2.5,0,-90):
            officials()
        for j in (-1,1):
            with at(-9.3,7.2 if j>0 else -4.1,0,-90):
                team_row('blue' if j<0 else 'seat')
        for j,x in ((-1,-10),(-1,10),(1,-10),(1,10)):
            pennant(x,j*20.6,8.2,0 if j<0 else 180,'green' if x<0 else 'canvas2',('WEST','COURT'))
    for s in (-1,1):
        for j in (-1,1):
            with at(s*13.4,j*10.4,0,-90*s):
                for i in range(4):
                    z = .29*(i+1)
                    block('stone',0,-1.72+.88*i,0,12.25,.875,z,0,True)
                    block('bronze',0,-2.14+.88*i,z,12.25,.055,.036)
                    with close():
                        for k in range(18):
                            if k in (8,9):
                                continue
                            x,y = (k-8.5)*.665,-1.67+.88*i
                            m = 'blue' if (k//3+i)%4 else 'seat'
                            block('iron',x,y,z,.22,.29,.26)
                            shell_seat(m,x,y,z+.33,.56)

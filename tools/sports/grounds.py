"""Grounds and pedestrian connections to the tower. Executed by make_club.py."""


def sprints():
    flat('sprint',30,59.52,76,11.44,.015,(2.3,1.15))
    for k in range(9):
        stripe(-7.3,54.64+k*1.22,66.94,54.64+k*1.22,.058)
    for x in (-3,57):
        stripe(x,54.64,x,64.4,.09,'paint',.029)
    for i in range(1,6):
        for j in range(9):
            flat('paint',-3+10*i,54.64+j*1.22,.061,.46,.026)
    for i in range(8):
        sign(str(i+1),58.18,55.25+1.22*i,.032,1.23,'paint',-90,depth=.004,ground=True)
    with close():
        for i in range(8):
            y = 55.25+1.22*i
            block('steel',-3.66,y,.026,.87,.073,.039)
            for s in (-1,1):
                beam('ink',(-3.79+s*.12,y+s*.12,.147),(-3.61+s*.12,y+s*.12,.035),.218,.069)
    for y in (53.5,65.6):
        block('iron',57,y,.015,.19,.19,2.1,.017,True)
        block('timer',57,y,1.81,.235,.235,.116)


def court_yard():
    for k in range(3):
        x = 8+21*k
        with at(x,27), zone('court'+str(k)):
            tennis(k==2)
        sign('0'+str(k+1),x,8.85,2.89,.79)
        block('green',x,8.92,2.32,1.45,.07,1.16)
        with close():
            bench(x-4,6.99,0)
            bench(x+4,6.99,0)
        for y in (4.72,49.12):
            planter(x,y,13.4,1.86)
    for x in (-2.5,18.5,39.5,60.5):
        for y in (7.5,46.6):
            mast(x,y,7.47,(7 if x<0 else -7 if x>60 else 0,10 if y<27 else -10,30,1.2))
    sprints()
    for x in (4,21,38,55):
        planter(x,69,13.8,3.8)
    # A two-bay home dugout with a cantilevered sun screen.
    for y in (-7.5,32):
        with at(-10,y,0,-90):
            block('green',0,.66,0,9.24,.148,2.61,0,True)
            block('copper',0,-.29,2.58,9.63,2.54,.21)
            for x in (-4.47,0,4.47):
                beam('steel',(x,.46,1.49),(x,-1.34,2.59),.075,.127)
            with close():
                # Two rows of team seats on one rail, behind a clear side panel.
                for i in range(13):
                    x = (i-6)*.67
                    shell_seat('blue' if i%4 else 'seat',x,.16,.44,.54)
                    block('iron',x,.16,.30,.05,.16,.11)
                block('iron',0,.16,.26,8.7,.07,.06,.01)
                for x in (-3.4,-1.13,1.13,3.4):
                    block('iron',x,.16,0,.09,.42,.26,.014)
                for s in (-1,1):
                    block('glass',s*4.55,-.35,.3,.02,1.5,1.9)
                    for y in (-1.1,.4):
                        block('steel',s*4.55,y,.02,.04,.04,2.4,.008)
                towel('paint',-2.01,.40,.80)
                towel('orange',2.68,.40,.80)
            BOX((-4.4,-.12,0),(4.4,.42,.84))


def arrivals():
    # Bicycle stands, litter bins and drinking water on the way in.
    for y in (-50.2,-3.4):
        with at(72.2,y,0,90):
            bike_rack()
    for x,y in ((64.9,-22.2),(64.9,-31.8),(64.9,4.5),(-4.2,-4.5),(-4.2,20.4)):
        bin_(x,y)
    fountain(64.7,-20.8,90)
    fountain(-4.0,6.6,90)


def walk():
    arrivals()
    # A dark band of stone continues the hotel's walk. Garden beds sit between the paths.
    flat('stone',68,-27,23.91,8,.014)
    flat('stone',67,0,6.68,142,.012)
    for s in (-1,1):
        flat('bronze',68,-27+s*3.86,23.82,.083,.019)
        flat('basalt',67+s*3.34,0,.24,142,.018)
    flat('stone',-6,0,4.9,142,.013)
    # Set the floor guide above the crosswalk once, away from the pole feet.
    for y in (-61,-40,-12,9,29,49,66):
        planter(75.31,y,5.21,10.06)
        with close():
            bench(71.59,y,-90)
    for y in (-51,-36,-18,-3,19,37,59):
        post('iron',63.16,y,3.25,.076)
        block('iron',63.14,y,3.17,.64,.64,.125,.02)
        block('beacon',63.14,y,3.126,.52,.52,.05)
        BOX((63.06,y-.09,0),(63.26,y+.09,3.24))
        LIGHT((63.16,y,3.0))
    for k in range(4):
        x = 4+15*k
        planter(x,-67.6,13.7,5.14)
        planter(x,-55.04,11.35,2.83)
        with close():
            bench(x-2,-63.6,180)
            bench(x+2,-63.6,180)
        for j in (-1,1):
            block('honey',x+j*5.45,-64.83,0,.215,.23,3.72,0,True)
            beam('honey',(x+j*5.45,-64.83,2.74),(x+j*5.45,-62.2,3.65),.14,.186)
        for j in range(8):
            block('cedar',x,-65.1+.44*j,3.65,11.4,.125,.19)
    for x in (-2,25,53):
        mast(x,-69,5.4)
    for x,y,title,sub,turn in [(74,-34,'WEST COURT','ARENA   /   FITNESS',90),
                                (68,-61,'WEST COURT','SPORTS CENTRE    >',90),
                                (60,-1,'COURTS   01 - 03','TENNIS    /    SPRINT',0),
                                (-6,2,'PITCH   01','<    FOOTBALL',90)]:
        with at(x,y,0,turn):
            block('basalt',0,0,0,3.44,.68,2.31,.064,True)
            block('bronze',0,0,2.29,3.47,.72,.08)
            block('green',0,-.348,.44,3.26,.034,1.66)
            sign(title,0,-.389,1.54,.413,'letters',limit=3)
            sign(sub,0,-.389,.958,.211,'paint',limit=3)
    # Raised banner poles on the two approaches.
    for y in (-47,-42,-13,-8):
        post('steel',60.64,y,6.1,.067)
        tube('steel',(60.64,y,6.04),(60.64,y+1.63,6.04),.048)
        block('green',60.64,y+.82,2.33,.039,1.49,3.66)
        sign('W',60.69,y+.82,4.48,1.13,'paint',90)
        for i in range(3):
            block('orange',60.67,y+.82,3.33+i*.17,.023,.55+i*.21,.081)
        BOX((60.56,y-.08,0),(60.72,y+.08,6.05))


def far_view():
    block('pave',0,0,-.98,160,144,.98)
    block('farpane',15,-27,0,34,44,9.3)
    block('farpane',44,-27,0,24,44,6.1)
    block('copper',44.65,-27,6.1,25.5,45.61,.38)
    block('iron',59,-27,4.89,6,14.4,.72)
    roof(True)
    for y in (-49,-5):
        for i in range(-12,12):
            a,b = 15+i*1.5,15+(i+1)*1.5
            quad2('farpane',(a,y,8.4),(b,y,8.4),(b,y,roof_z(b)),(a,y,roof_z(a)))
    for i in range(16):
        flat('stripe' if i%2 else 'turf',-44,-33+i*6,60,6,.016,(3.4,3.4))
    flat('practice',-44,-55.5,52,27,.013,(3.4,3.4))
    for k in range(3):
        flat('aqua',8+21*k,27,18,36,.01,(2.3,1.15))
        flat('redclay' if k==2 else 'lagoon',8+21*k,27,11,24,.02,(2.3,1.15))
    flat('sprint',30,59.52,76,11.44,.015,(2.3,1.15))
    block('copper',-10,12,3.54,3.73,17.68,.22)
    block('green',-8.82,12,0,.24,16.9,3.54)
    block('ink',-77.42,12,3.44,.79,11.67,4.36)
    for y in (8.18,15.82):
        block('iron',-77.42,y,0,.42,.41,3.44)
    for x in (-75.55,-12.45):
        for y in (-33,-1.35,25.35,57):
            block('iron',x,y,0,.24,.24,13.6)
            block('lamp',x,y,13.49,2.1,.75,.22)

"""Cardio gallery, strength room, lockers and front desk."""


def treadmill():
    block('iron',0,0,.07,1.01,2.24,.19,.04,True)
    block('rubber',0,-.04,.264,.739,1.96,.041,.018)
    block('ink',0,.903,.265,.94,.33,.13,.04)
    for s in (-1,1):
        block('steel',s*.436,-.039,.26,.115,1.84,.069,.018)
        beam('iron',(s*.448,.64,.26),(s*.448,.82,1.33),.078,.11)
        tube('iron',(s*.448,.85,1.18),(s*.448,.17,1.07),.038)
        block('orange',s*.435,-1.03,.22,.115,.106,.069,.015)
    block('ink',0,.78,1.19,.95,.18,.32,.052)
    block('screen',0,.68,1.27,.52,.02,.162)
    for i in range(7):
        block('timer' if i==3 else 'steel',(i-3)*.075,.666,1.217,.047,.03,.021)
    for i in range(5):
        block('ink',-.173+i*.08,.664,1.28,.045,.009,.021+.015*i)
    BOX((-.47,.48,.25),(.47,.87,1.52))


def cycle():
    for s in (-1,1):
        block('iron',0,s*.49,.025,.69,.14,.083,.013)
        beam('steel',(s*.069,-.46,.12),(s*.069,.512,.12),.065,.09)
    beam('iron',(0,-.49,.12),(0,.31,.81),.14,.095)
    beam('iron',(0,.39,.09),(0,-.27,.91),.11,.095)
    tube('steel',(0,-.27,.90),(0,-.32,1.04),.037)
    block('ink',0,-.32,1.03,.24,.31,.081,.037)
    beam('iron',(0,.49,.11),(0,.308,1.23),.061,.08)
    tube('iron',(-.34,.31,1.22),(.34,.31,1.22),.026)
    tube('orange',(-.058,.35,.393),(.058,.35,.393),.285,seg=26)
    for s in (-1,1):
        tube('ink',(.062*s,.35,.393),(.081*s,.35,.393),.228,seg=22)
        tube('steel',(0,0,.42),(s*.14,0,.42),.038)
        beam('iron',(s*.135,0,.42),(s*.135,s*.17,.42),.032,.04)
        block('ink',s*.16,s*.17,.405,.129,.066,.03)
        tube('ink',(s*.29,.31,1.22),(s*.29,.048,1.17),.027)
    BOX((-.36,-.62,0),(.36,.65,1.18))


def rack():
    for s in (-1,1):
        for j in (-1,1):
            block('iron',s*.64,.21+j*.53,.01,.093,.092,2.36,.009,True)
            block('orange',s*.64,.21+j*.53,.05,.22,.23,.09,.014)
        for z in (.08,2.23):
            block('ink',s*.64,.21,z,.096,1.12,.084)
        block('steel',s*.64,-.42,1.34,.12,.17,.071)
        for i in range(15):
            block('steel',s*.64,-.37,.68+i*.081,.027,.014,.025)
    tube('steel',(-.64,-.32,2.29),(.64,-.32,2.29),.032)
    tube('steel',(-1.11,-.43,1.445),(1.11,-.43,1.445),.029,seg=16)
    for s in (-1,1):
        for i,m in enumerate(('ink','blue','ink','orange')):
            # Bumper plates: a raised rim, a dished web and a steel hub.
            d,r = s*(.784+.067*i),.239-i*.018
            tube(m,(d,-.43,1.445),(d+s*.063,-.43,1.445),r,seg=28)
            tube(m,(d+s*.063,-.43,1.445),(d+s*.067,-.43,1.445),r-.004,r-.012,seg=28)
            if i==3:
                tube('ink',(d+s*.066,-.43,1.445),(d+s*.0675,-.43,1.445),r*.74,seg=28)
                tube('steel',(d+s*.066,-.43,1.445),(d+s*.071,-.43,1.445),.052,seg=18)
        tube('steel',(s*1.056,-.43,1.445),(s*1.085,-.43,1.445),.056,seg=12)
        tube('steel',(1.044*s,-.43,1.445),(1.12*s,-.43,1.445),.048)
    for j in (-.88,.18):
        block('ink',0,j,.012,.55,.09,.083)
        block('iron',0,j,.087,.078,.073,.29)
    block('blue',0,-.41,.365,.4,1.51,.113,.038,True)
    BOX((-1.12,-.64,1.204),(1.12,-.22,1.69))


def weights():
    block('iron',0,0,.016,3.8,.74,.12,.014)
    BOX((-1.9,-.4,0),(1.9,.45,1.12))
    for j in (-1,1):
        beam('iron',(1.78*j,-.32,.1),(1.78*j,.25,1.11),.072,.075)
    for k in range(3):
        y,z = -.235+k*.212,.335+k*.33
        block('ink',0,y,z-.132,3.72,.252,.047)
        for i in range(9):
            x = (i-4)*.403
            tube('steel',(x-.15,y,z),(x+.15,y,z),.023,seg=7)
            for s in (-1,1):
                r = .11-.011*k
                tube('rubber',(x+s*.083,y,z),(x+s*.159,y,z),r,seg=8,caps=False)
                tube('rubber',(x+s*.159,y,z),(x+s*.169,y,z),r,r-.012,seg=8)
                tube('orange',(x+s*.17,y,z),(x+s*.178,y,z),.036,seg=8)


def wing():
    flat('basalt',44,-27,23.96,12,.013)
    for y,m in ((-13,'floor'),(-41,'rubber')):
        flat(m,44,y,23.88,15.92,.013,(4.8,2.24) if m=='floor' else None)
    for side in (-1,1):
        y = -27+side*5.96
        block('green',44,y,3.05,5.58,.27,.87)
        sign('CARDIO' if side>0 else 'STRENGTH',44,y-.16*side,3.43,.48,
             'letters',0 if side>0 else 180)
        flat('bronze',44,-27+side*2.38,23.8,.1,.019)
        for x in (34.17,40.5,47.73,54.44):
            post('basalt',x,y-side*.87,.73,.407)
            post('bronze',x,y-side*.87,.048,.419,.69)
            records.append(f'pot palm {x} .74 {-y+side*.87:.3f} .38 in')
            BOX((x-.4,y-side*.87-.4,0),(x+.4,y-side*.87+.4,.73))
    block('ink',32.08,-27,3.55,.33,6.05,1.09)
    sign('MAIN  ARENA',32.266,-27,4.07,.62,'letters',90)
    # A bronze-edged desk and wall of fluted oak. Keep the centre line open to the arena.
    with at(38,-30.6,0,90):
        block('basalt',0,0,0,3.44,1.12,1.11,.09,True)
        block('stone',0,0,1.1,3.56,1.2,.094,.035)
        block('bronze',0,-.58,.19,3.45,.055,.054)
        sign('RECEPTION',0,-.59,.69,.318)
        block('green',0,2.38,0,3.82,.35,4.8,.02,True)
        sign('W E S T',0,2.16,3.37,.62,'letters')
        sign('C O U R T',0,2.16,2.72,.62,'letters')
        block('bronze',0,2.17,2.24,2.72,.065,.044)
        room(0,0,5.31,.93)
        for s in (-1,1):
            block('iron',s*.99,0,1.18,.16,.17,.28)
            block('ink',s*.99,0,1.42,.66,.077,.395,.03)
            block('screen',s*.99,.044,1.46,.61,.018,.32)
        with close():
            for i in range(24):
                block('oak',-1.621+i*.142,-.568,.258,.081,.06,.192)
            for i in range(5):
                block('paint',0,.19,1.201+i*.011,.33,.26,.01)
    with close():
        for i in range(4):
            with at(35.6+4.83*i,-9.6):
                treadmill()
            with at(35.6+4.83*i,-15.86):
                cycle()
            with at(35.6+4.83*i,-43.27,0,180):
                rack()
        for i in range(3):
            with at(36.8+i*7.19,-38.9 if i==1 else -34.33,0,180 if i==1 else 0):
                weights()
        for y in (-40,-13):
            for i in range(9):
                block('green',54.77,y+i*.55-2.2,0,.81,.538,2.13,.027,True)
                block('bronze',54.349,y+i*.55-2.36,.97,.048,.05,.26,.011)
                for j in range(4):
                    block('ink',54.354,y+i*.55-2.2,1.73+.054*j,.03,.29,.018)
            bench(52.75,y,-90)
        bench(38,-23.32,0)
        bench(50,-30.8,180)
        for x in (39.0,48.6):
            with at(x,-47.6,0,180):
                cable_station()
        with at(33.0,-38.2,0,-90):
            bell_rack()
        for i in range(4):
            towel('paint' if i%2 else 'orange',35.6+4.83*i+.448,-9.6+.5,1.2,.24,90)
            bottle('teal',35.6+4.83*i-.3,-9.6+.76,1.51)
        bag('blue',52.7,-41.9,85)
        bag('ink',52.8,-11.0,95)
        # Workout mats, rolled towels and textured exercise balls along the glazing.
        for i in range(4):
            x = 35.6+i*4.83
            block('blue',x,-18.48,.022,2.12,.79,.028,.012)
            tube('plaster',(x-.85,-18.8,.12),(x-.85,-18.17,.12),.096,seg=16)
            ball('orange' if i%2 else 'teal',(x,-46.74,.382),.36,20,12)
        # Low slatted acoustic baffles pick up the warm light over the foyer.
        for j in range(32):
            block('honey',33.15+j*.706,-27,5.545,.098,10,.31,.006)

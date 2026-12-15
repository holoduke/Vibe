# Porte cochere and one-way forecourt. The plaza is a continuous walkable
# slab. The approach ramps bridge its 14 cm change of level to the car park.
def hotel():
    w = WALK + .012
    metal, stone, gold = 'g_t_frame','g_t_stone','g_t_brass'
    def slab(g,x,y,X,Y,z,h,solid=False):
        box(g,(x,y,z),(X,Y,z+h),col=solid)
    def strip(g,x,y,X,Y,z):
        quad(g,(x,y,z),(X,y,z),(X,Y,z),(x,Y,z))
    # Southbound kerb lane and passing lane. Keep the centre east-west
    # crossing and the intro's bus stop at x=6.25 unobstructed.
    strip('g_asphalt',-21.75,-19,-14.5,19,w)
    for s in (-1,1):
        a,b = sorted((s*12,s*19))
        strip('g_asphalt',-14.5,a,4,b,w)
        quad('g_asphalt',(4,a,w),(5.6,a,ASPH+.008),(5.6,b,ASPH+.008),(4,b,w))
        PADS.append((4,a,5.6,b,w,ASPH+.008))
        for y in (a+.24,b-.34):
            strip('g_line',-14.5,y,4,y+.1,w+.003)
        for x in (-9,-2):
            y=(a+b)*.5
            strip('g_line',x-1,y-.07,x+1,y+.07,w+.003)
            tri('g_line',(x-1.6*s,y,w+.003),(x-.8*s,y-.38*s,w+.003),(x-.8*s,y+.38*s,w+.003))
        for x in (-21.53,-14.78):
            strip('g_t_brass',x,min(0,a),x+.08,max(0,b),w+.004)
    for i in range(-5,6):
        strip('g_line',-18.2,i*2.35-.48,-18.12,i*2.35+.48,w+.003)
    for x in range(9): strip('g_paver',-21.69+.8*x,-1.36,-21.24+.8*x,1.36,w+.006)
    for y in (-7.7,7.7):
        text('g_line','TAXI',.7,(-20,y,w+.006),'U',depth=.002)
    # Bronze and onyx canopy, lit ribbed soffit and paired marble piers.
    slab(metal,-28.5,-6.25,-17.35,6.25,4.32,.36)
    for z in (4.34,4.635):
        slab(gold,-17.36,-6.26,-17.31,6.26,z,.032)
    slab('g_t_onyx',-17.35,-6.26,-17.32,6.26,4.425,.12)
    text(gold,'BUSINESS HOTEL',.51,(-28.26,0,6.18),'E',depth=.035)
    for i in range(21):
        x=-28.3+i*.53
        slab('g_walnut',x,-6.16,x+.385,6.16,4.257,.063)
    for y in (-5.85,-3.35,3.35,5.85):
        slab('g_h_cove',-28.28,y-.052,-17.45,y+.052,4.231,.025)
    for y in (-5.6,5.6):
        x=-22.36
        slab('g_t_marble',x-.28,y-.28,x+.28,y+.28,WALK,4.1,True)
        for z,h in ((WALK,.21),(.49,.046),(3.86,.05),(4.03,.22)):
            slab(gold,x-.315,y-.315,x+.315,y+.315,z,h)
        for delta in (-.17,0,.17):
            slab(metal,x+.28,y+delta-.032,x+.326,y+delta+.032,.54,3.32)
        LIGHTS.append((x+.45,y,3.78))
        for side in (-1,1):
            yy=y+side*2.65
            cyl(stone,(-23.1,yy,WALK),(-23.1,yy,.84),.32,16,r1=.48)
            cyl(gold,(-23.1,yy,.84),(-23.1,yy,.9),.49,16)
            POTS.append(('palm',-23.1,yy,.91,.45,False))
    strip('g_h_runner',-28.96,-1.32,-21.86,1.32,w+.008)
    for y in (-1.25,1.21): strip(gold,-28.96,y,-21.86,y+.04,w+.011)
    for x in (-26.5,-24.4,-22.4):
        for y in (-1.68,1.68):
            cyl(gold,(x,y,WALK),(x,y,.26),.165,14,r1=.112)
            cyl(gold,(x,y,.26),(x,y,1.02),.026,10)
            ball(gold,(x,y,1.04),.064,seg=10,rings=6)
            if x == -22.4: continue
            end=-24.4 if x == -26.5 else -22.4
            def rope(t): return (x+(end-x)*t,y,.97-.73*t*(1-t))
            for i in range(10): cyl('g_h_runner',rope(i/10),rope((i+1)/10),.022,6)
    # Bell carts with brass rails, wheels, leather cases and handles.
    for y in (-4.86,4.86):
        x=-24.6
        slab(gold,x-.66,y-.34,x+.66,y+.34,.39,.07,True)
        slab('g_h_runner',x-.64,y-.32,x+.64,y+.32,.46,.03)
        for u in (-.54,.54):
            for v in (-.24,.24):
                cyl('g_black',(x+u,y+v-.04,.307),(x+u,y+v+.04,.307),.098,12)
            cyl(gold,(x+u,y,.46),(x+u,y,1.87),.026)
            cyl(gold,(x+u,y,1.87),(x,y,2.1),.027)
        ball(gold,(x,y,2.12),.065,seg=10,rings=5)
        for a,b,h,g in ((-.48,.08,.54,'g_t_leather'),(.1,.45,.75,'g_glaze')):
            slab(g,x+a,y-.24,x+b,y+.24,.49,h)
            for u in (a+.064,b-.078): slab(gold,x+u,y-.245,x+u+.016,y+.245,.49,h+.006)
            slab(metal,x+(a+b)*.5-.08,y-.04,x+(a+b)*.5+.08,y+.04,.49+h,.045)

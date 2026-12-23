"""Build the island road cars with Blender 5.3 in background mode.
blender -b --python-exit-code 1 --python tools/roadcars/build.py [-- strada ...]
Set ROADCAR_BLEND=1 to keep editable scenes beside this file.
All geometry is in metres. X right, Y forward, Z up.
"""
import bpy
import json
import os
import sys
from math import cos, sin, sqrt, exp, pi, radians
from mathutils import Vector as V, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'racecars'))
import make_racecars as g
from make_racecars import (A, B, C, F, M, P, T, W, X, Y, Z, TAU, box, beam, cyl, grid,
                           mix, orb, part, patch, spline, tube, save_part)

# Bumper positions, half track, wheelbase, tyre radius and width, clearance,
# roof height, lower and upper glass stations (rear to front), driver hip,
# rim spoke count, and the half width and crown height at each body station.
cars = {
    'strada': (2.31, 2.26, .814, 2.69, .335, .265, .128, 1.218,
        (-1.84, -.73, .19, 1.17), (-.362, -.09, .356), 5, [
        (-2.26,.842,.773),(-2.04,.935,.814),(-1.37,.978,.842),(-.58,.919,.812),
        (.35,.892,.777),(1.32,.964,.780),(1.84,.93,.669),(2.31,.815,.532)]),
    'faro': (2.064, 1.898, .765, 2.505, .324, .218, .171, 1.479,
        (-1.821, -1.466, .443, 1.105), (-.367, .02, .497), 10, [
        (-1.898,.781,1.04),(-1.717,.871,1.048),(-1.26,.922,1.01),(-.2,.856,.959),
        (.54,.853,.926),(1.25,.912,.881),(1.84,.859,.791),(2.064,.76,.699)]),
    'quill': (2.36, 2.386, .803, 2.84, .344, .244, .145, 1.387,
        (-2.253, -1.665, .366, 1.217), (-.376, -.125, .46), 8, [
        (-2.386,.811,.98),(-2.219,.901,1.016),(-1.4,.953,1.012),(-.36,.898,.945),
        (.59,.901,.894),(1.404,.956,.851),(2.057,.92,.767),(2.36,.826,.653)]),
    'mesa': (2.298, 2.218, .831, 2.756, .399, .254, .26, 1.843,
        (-2.068, -1.965, .516, .928), (-.397, .012, .771), 6, [
        (-2.218,.853,1.177),(-2.082,.947,1.206),(-1.4,.966,1.212),(.016,.944,1.187),
        (.925,.958,1.16),(1.42,.967,1.134),(2.166,.93,1.09),(2.298,.834,1.027)]),
    'luma': (2.129, 2.073, .764, 2.448, .322, .231, .123, 1.127,
        (-.607, -.511, .162, .845), (-.343, -.225, .358), 7, [
        (-2.073,.717,.673),(-1.798,.89,.73),(-1.237,.937,.766),(-.56,.853,.723),
        (.125,.838,.694),(.82,.871,.744),(1.264,.919,.754),(1.854,.846,.64),(2.129,.689,.488)])
}
paints = {'strada':(.086,.112,.156), 'faro':(.024,.168,.63), 'quill':(.042,.35,.29),
          'mesa':(.83,.38,.07), 'luma':(.85,.055,.028)}
glass, red, drl, lamp = 'glass', 'light_red', 'light_drl', 'light'
g.palette.update(seat=(.41,.2,.092), light=(.93,.98,1), light_rev=(.87,.9,.95))


def samples(a,b,n):
    return [mix(a,b,i/n) for i in range(n+1)]


def section(y):
    return spline(profile,y)


def base(y):
    # Circular wheel wells with straight drops at each end. The outside
    # fender and its liner share the same stations, down to the sill.
    d = abs(abs(y)-axle)
    return radius + sqrt(max(0,arch*arch-d*d)) if d <= arch+.00001 else floor


def body_y(x,y):
    # Wrap the side panels and deck onto exactly the same corner as the fascia.
    return (y - .101*(x/profile[-1][1])**4*g.smooth((y-front+.32)/.32)
              + .101*(x/profile[0][1])**4*g.smooth((-y-rear+.32)/.32))


def panel(y,t,s=1,extra=0):
    w,h = section(y)
    lip = exp(-((abs(y)-axle)/(.58 if suv else .50))**4)
    shape = spline([(0,-.055),(.12,-.019),(.27,-.036),(.62,-.025),
                    (.81,.0),(.93,-.016),(1,-.068)],t)[0]
    x = s*(w+shape+lip*(1-t)*.061+extra)
    return V((x,body_y(x,y),mix(base(y),h-.025,t)))


def deck(y,u):
    w,h = section(y)
    bulge = (.068 if sport else .025)*exp(-((abs(y)-axle)/.46)**2)
    x = (w-.068)*u
    return V((x,body_y(x,y),h-.025*u*u+bulge*sin(pi*abs(u)**3)**2))


def side_line(s,stations,t,extra=.004):
    return [panel(y,t,s,extra) for y in stations]


def shell():
    part('Pressed body and flared quarters')
    stops = sorted(set([-rear,rear_base,front_base,front,0] +
        [a+delta for a in (-axle,axle) for delta in (-arch-.002,-arch,arch,arch+.002)]))
    ys = [y for a,b in zip(stops,stops[1:]) for y in samples(a,b,max(1,round((b-a)/.058)))[:-1]]+[front]
    ys = sorted(set(ys+[s*axle+arch*cos(pi*i/36) for s in A for i in range(37)]))
    for s in A:
        for i,j,mat in [(0,.106,C if suv or rally else P),(.106,.81,P),(.81,1,P)]:
            patch(mat,[[panel(y,t,s) for t in samples(i,j,7)] for y in ys],s*X)
        patch(B,[[panel(y,0,s),(s*(track-tyre*.6),y,base(y))] for y in ys],-Z)
        # Door shuts, brightwork and inset handles.
        div = -.51 if long_roof or suv else -.714 if rally else -.586
        edges = [front_base-.115,div]+([-axle+.29] if long_roof or suv else [])
        for i,y in enumerate(edges):
            line = [panel(y+(.09 if i else -.17)*(1-t)**2,t,s,.004) for t in samples(.08,1,16)]
            tube(B,line,.0045,6)
            if i:
                q = panel(y+.167,.716,s,.013)
                box(B,q,(.027,.192,.042),.012)
                box(M if suv else P,q+X*s*.013,(.024,.15,.025))
        tube(B,side_line(s,samples(-axle+arch+.01,axle-arch-.01,30),.107),.007,7)
        if suv or rally:
            for a in A:
                ridge = [a-arch-.002]+[a-arch*cos(pi*i/36) for i in range(37)]+[a+arch+.002]
                path = [panel(y,0,s,.008) for y in ridge]
                tube(B,path,.026 if suv else .014,8)
                tube(C if suv else P,[v+Z*.022 for v in path],.018,8)
        box(C,(s*(track+.05),0,floor+.015),(.11,2*(axle-arch),.067),.025)
    # The opening under the windows remains empty for the cockpit camera.
    for a,b in [(-rear,rear_base),(front_base,front)]:
        patch(P,[[deck(y,u) for u in samples(-1,1,42)] for y in samples(a,b,24)],Z)
        for s in A:
            tube(B,[deck(y,s*.794)+Z*.003 for y in samples(a,b,30)],.004,6)
    for s in A:
        strip = samples(rear_base,front_base,54)
        patch(P,[[deck(y,s*u) for u in samples(.84,1,4)] for y in strip],Z)
        patch('dash',[[deck(y,s*.84), (s*.635,y,floor+.03)] for y in strip],-X*s)
    part('Undertray and arch liners')
    box(C,(0,(front-rear)/2,floor+.036),(2*(track-tyre*.54),front+rear-.08,.072))
    for a in (-axle,axle):
        cyl(B,(-track,a,radius),(track,a,radius),.043)
        for s in A:
            cyl(T,(s*.56,a,floor+.08),(s*track,a,radius),.032)
            # The inner wheel well ends at the sill, clear of the ground.
            x = s*(track-tyre*.59)
            patch(B,[[(x,a+arch*cos(t),floor),(x,a+arch*cos(t),radius+arch*sin(t))]
                     for t in samples(0,pi,36)],s*X)
    for y in (rear_base,front_base):
        patch('dash',[[deck(y,u), (deck(y,u).x,deck(y,u).y,floor+.01)] for u in samples(-1,1,22)],
              Y if y<0 else -Y)


def cabin():
    part('Glazing and pillars')
    top_width = .795 if suv else .651 if sport else .693
    def roof(u,y):
        t = (y-rear_top)/(front_top-rear_top)
        return V((u*top_width*(1-.05*(2*t-1)**2),y,high-.047*u**4+.032*sin(t*pi)))
    def side(s,u,t):
        a = deck(mix(rear_base,front_base,u),s*.924)
        b = roof(s,mix(rear_top,front_top,u))
        return a.lerp(b,t)+X*s*.026*sin(t*pi)
    for sign,low,top in [(1,front_base,front_top),(-1,rear_base,rear_top)]:
        if speedster and sign<0: continue
        def screen(u,t):
            f = 2*u-1
            q = deck(low,.924*f).lerp(roof(f,top),t)
            return q+Y*(sign*.035*(1-f*f)*sin(t*pi))
        grid(glass,26,10,screen,(0,sign,.8))
        for t in (0,1):
            tube(C if t==0 else P,[screen(u,t) for u in samples(0,1,24)],.021,8)
        for s in A:
            tube(P,[screen(.5+s*.5,t) for t in samples(0,1,9)],.033,10)
        if sign>0:
            for x in (.12,.56):
                beam(B,screen(x,0)-Y*.005,screen(x+.16,.094)+Y*.007,.013)
                beam(B,screen(x+.026,.092)+Y*.007,screen(x+.367,.092)+Y*.007,.012)
        if wedge and sign<0:
            for t in samples(.09,.88,9):
                patch(C,[[screen(u,t)+Z*.016,screen(u,t+.05)+Z*.046] for u in samples(.026,.974,14)],Z)
    for s in A:
        anchor = deck(front_base-.173,s*.946)
        pod = V((s*(track+.21),anchor.y-.08,anchor.z+.086))
        beam(C,anchor,pod,.041,.045)
        orb(P if not rally else W,pod,(.124,.083,.061))
        orb(M,pod-Y*.064,(.091,.021,.043))
        if speedster: continue
        cuts = [0,.113,.52,.964,1] if long_roof or suv else [0,.13,.35,.967,1]
        for j,(a,b) in enumerate(zip(cuts,cuts[1:])):
            mat = P if j in (0,3) else glass
            grid(mat,14,9,lambda u,t:side(s,mix(a,b,u),t),s*X)
        for t in (0,1):
            tube(C,[side(s,u,t) for u in samples(0,1,36)],.018,8)
        for u in cuts[1:-1]:
            tube(C,[side(s,u,t) for t in samples(0,1,9)],.03,8)
        if long_roof or suv:
            tube(C,[side(s,.248,t) for t in samples(0,1,8)],.026,8)
    if speedster: return
    grid(C if rally else P,24,24,lambda u,t:roof(2*u-1,mix(rear_top,front_top,t)),Z)
    if long_roof or suv:
        for s in A:
            tube(M if long_roof else T,[roof(s*.87,y)+Z*.037 for y in samples(rear_top+.06,front_top-.17,22)],.019)
            for y in (rear_top+.06,front_top-.17):
                beam(T,roof(s*.87,y),roof(s*.87,y)+Z*.042,.049)
    if long_roof:
        grid(glass,18,16,lambda u,t:roof(1.48*u-.74,mix(-1.25,.162,t))+Z*.006,Z)
    if long_roof or rally:
        box(C,(0,rear_top-.079,high-.01),(1.423,.219,.039),.019)
        box('light_brake',(0,rear_top-.19,high-.008),(.548,.012,.017))


def trim():
    part('Dashboard, instruments and footwell')
    sx,hy,hz = hip
    dash = front_base-.15
    dz = hub.z+.041
    box('dash',(0,dash,dz-.11),(1.385,.37,.229),.066)
    box(T,(0,dash-.19,dz-.083),(1.315,.026,.018))
    box(C,(0,hy+.247,hz-.09),(.186,.912,.199),.036)
    box(B,(0,dash-.202,dz-.026),(.245,.035,.16))
    for i in range(6):
        box('gauge' if i%2 else F,(-.092+.021*(i%3),dash-.224,dz+.026-i*.019),(.046+.021*i,.009,.006))
    for i in range(3):
        x = sx+.103*(i-1)
        for mat,z,r in [(T,.205,.053),(B,.212,.049)]:
            cyl(mat,(x,dash-.183,dz),(x,dash-z,dz),r,24)
        for a in samples(-2.4,2.4,11):
            beam('gauge',(x+.036*sin(a),dash-.216,dz+.036*cos(a)),
                 (x+.044*sin(a),dash-.216,dz+.044*cos(a)),.004)
        beam(F,(x,dash-.217,dz),(x-.025,dash-.217,dz+.019),.005)
    cyl(B,hub,(sx,dash,dz-.095),.044)
    cyl(T,(0,hy+.377,hz),(0,hy+.337,hz+.126),.014)
    orb(C,(0,hy+.337,hz+.126),(.038,.042,.04))
    for x in (-.595,.595):
        for i in range(5): box(B,(x,dash-.202,dz+.025-i*.013),(.11,.027,.009))
    part('Seats with bolsters, stitching and headrests')
    for s in A:
        x = s*abs(sx)
        mat = 'seat' if speedster or long_roof else 'dash'
        box(mat,(x,hy+.099,hz-.132),(.476,.472,.119),.051)
        box(mat,(x,hy-.192,hz+.192),(.47,.116,.61),.051,Matrix.Rotation(.23,3,'X'))
        box(mat,(x,hy-.265,hz+.542),(.272,.142,.197),.06)
        for d in A:
            beam(T,(x+d*.081,hy-.25,hz+.404),(x+d*.081,hy-.27,hz+.535),.012)
            box(C,(x+d*.216,hy+.086,hz-.077),(.071,.455,.14),.03)
            beam(C,(x+d*.193,hy-.056,hz-.036),(x+d*.167,hy-.208,hz+.46),.065,.086)
            tube(F if rally else T,[(x+d*.156,hy-.045,hz),(x+d*.14,hy-.163,hz+.437)],.007,6)
        for h in range(5):
            beam(T,(x-.135,hy-.099-h*.016,hz+.064*h),(x+.135,hy-.099-h*.016,hz+.064*h),.007)
    if not sport:
        box('dash',(0,-.915,hz-.11),(1.245,.469,.137),.063)
        box('dash',(0,-1.126,hz+.123),(1.226,.145,.538),.07,Matrix.Rotation(.22,3,'X'))
        for x in (-.377,.377): box('dash',(x,-1.185,hz+.437),(.265,.112,.168),.051)

def faces():
    # Project each trim panel onto the same curved surface as the bumper.
    for sign,y in [(1,front),(-1,-rear)]:
        nose = sign>0
        w,h = section(y)
        part('Nose and intakes' if nose else 'Tail panel and exhaust')
        def fascia(x,z,off=0):
            return V((x,y+sign*(off-.101*(x/w)**4),z))
        def trim_panel(mat,x,z,dx,dz,off,slant=0):
            def point(u,v):
                return fascia(x+(u-.5)*dx,z+(v-.5)*dz+slant*(u-.5),off)
            grid(mat,max(3,int(dx*27)),1,point,Y*sign)
        heights = samples(0,.106,7)[:-1]+samples(.106,.81,7)[:-1]+samples(.81,1,7)
        patch(P,[[fascia(u*abs(panel(y,t).x),panel(y,t).z)
                 for u in samples(-1,1,42)] for t in heights],Y*sign)
        patch(P,[[fascia(u*(w-.068),h-.025),deck(y,u)] for u in samples(-1,1,42)],Y*sign)
        zlight = h - (.164 if suv else .122)
        lower = floor+.091
        trim_panel(C,0,lower,w*1.94,.165,.009)
        trim_panel(T,0,floor+.015,w*1.921,.022,.012)
        for s in A:
            x = s*w*.709
            if (suv and nose) or (not nose and (speedster or wedge)):
                count = 1 if suv else 2
                trim_panel(B,x,zlight,.383,.262 if suv else .158,.01)
                for i in range(count):
                    at = x+s*(i-.5*(count-1))*.158
                    r = .11 if suv else .068
                    for mat,off,size in [(C,.029,1.08),(M,.036,1),(lamp if nose else red,.04,.89),
                                         (B if nose else 'light_brake',.044,.68),(lamp if nose else red,.046,.44)]:
                        q = fascia(at,zlight,off)
                        cyl(mat,q-Y*sign*.018,q,r*size,32)
            else:
                sweep = s*(.015 if rally or suv else .06)
                trim_panel(C,x,zlight,.421,.139,.009,sweep)
                trim_panel(lamp if nose else red,x,zlight,.342,.045,.016,sweep)
                trim_panel(drl if nose else 'light_brake',x,zlight+.046,.392,.014,.017,sweep)
                trim_panel(drl if nose else red,x,zlight-.041,.338,.012,.017,sweep)
                for u in (-.105,0,.105):
                    trim_panel(B,x+u,zlight,.011,.078,.018)
            trim_panel('light_amber',s*w*.942,zlight-.01,.047,.09,.014)
            if nose:
                vent = .677*w*s
                trim_panel(B,vent,lower+.071,.328,.119,.016)
                for j in range(3):
                    trim_panel(T,vent,lower+.031+.04*j,.308,.011,.022)
                trim_panel(drl,vent,lower+.143,.248,.01,.014)
            else:
                trim_panel('light_rev',x,zlight-(.169 if suv else .106),.154,.025,.014)
                for offset in ((-.055,.055) if wedge or long_roof else (0,)):
                    q = fascia(s*.6+offset,lower-.003,.053)
                    cyl(M,q+Y*.23,q,.049,20)
                    cyl(B,q+Y*.002,q-Y*.002,.039,20)
        if nose:
            vh = zlight-lower+.056
            mid = lower+vh/2
            trim_panel(B,0,mid,.825,vh,.013)
            if suv or rally:
                for i in range(-8,9):
                    trim_panel(T,i*.047,mid,.018,vh-.015,.017)
            else:
                for hgt in samples(lower+.014,lower+vh-.014,7):
                    trim_panel(T,0,hgt,.795,.008,.016)
            if speedster:
                tube(M,[fascia(.41*cos(t),mid+.5*vh*sin(t),.02) for t in samples(0,TAU,41)[:-1]],.013,8,True)
            if rally:
                for x in (-.341,-.114,.114,.341):
                    q=fascia(x,zlight+.031,.108)
                    for mat,r,d in [(C,.108,0),(M,.097,.012),('light_lens',.088,.015)]:
                        cyl(mat,q-Y*.11,q+Y*d,r,28)
                    for i in (-1,0,1):
                        beam(T,q+V((.042*i,.017,-.071)),q+V((.042*i,.017,.071)),.006)
        else:
            if long_roof or rally or wedge:
                trim_panel(C,0,zlight,.942,.139,.012)
                trim_panel(red,0,zlight+.048,.931,.013,.017)
                trim_panel('light_brake',0,zlight-.04,.777,.013,.017)
            for x in samples(-.4,.4,6):
                box(C,(x,-rear+.081,floor+.045),(.021,.307,.106))
        # Flat licence plate plinth, measured in car_plate.h
        plate = (front_plate if nose else rear_plate)
        box(C,(0,y+sign*.021,plate),(.523,.036,.127),.013)
        if not (nose and rally):
            q=fascia(0,zlight,.034)
            for s in A:
                beam(M,q+X*s*.049+Z*.013,q-Z*.021,.014)


def special():
    if wedge:
        part('Retractable lamps and flank strakes')
        for s in A:
            for a,b in [(.458,.856)]:
                grid(C,7,5,lambda u,t:deck(1.84+.341*t,s*mix(a,b,u))+Z*.006,Z)
                grid(P,7,5,lambda u,t:deck(1.852+.317*t,s*mix(a+.014,b-.014,u))+Z*.009,Z)
            # Deep cooling intake with five horizontal fins
            patch(C,[[panel(y,t,s,.011) for y in samples(-1.04,-.254,16)]
                     for t in samples(.284,.778,8)],s*X)
            for t in samples(.302,.757,5):
                tube(P,side_line(s,samples(-1.04,-.255,14),t,.024),.014,7)
            beam(C,(s*.665,-1.943,.777),(s*.683,-2.059,.941),.054,.088)
        box(P,(0,-2.042,.942),(1.83,.24,.046),.022)
        for s in A:
            box(C,(s*.911,-2.042,.93),(.018,.256,.113))
    if rally:
        part('Rally graphics, roof scoop and mud flaps')
        for s in A:
            for i,mat in enumerate((F,W)):
                patch(mat,[[panel(y,t+.21*(y+.791),s,.012) for t in (.26+.07*i,.324+.07*i)]
                           for y in samples(-.791,.799,24)],s*X)
            for a in A:
                box('red',(s*track,a*axle-arch-.02,.222),(.244,.027,.29))
        box(W,(0,.098,high+.057),(.446,.422,.073),.033)
        box(B,(0,.313,high+.059),(.355,.018,.048))
        for x in (-.281,.281):
            for y in samples(1.218,1.501,6):
                v=deck(y,x/section(y)[0])
                box(C,v+Z*.016,(.188,.033,.019))
    if suv:
        part('Safari rack, step rails and brush guard')
        for s in A:
            for z in (high+.094,high+.214):
                beam(C,(s*.696,-1.742,z),(s*.696,.385,z),.035)
                beam(C,(-.696,s*1.064-.678,z),(.696,s*1.064-.678,z),.035)
            for y in samples(-1.742,.385,6):
                beam(T,(s*.696,y,high+.031),(s*.696,y,high+.216),.024)
            for x in (.191,.422,.642):
                q=V((s*x,.412,high+.135))
                box(B,q,(.211,.106,.091))
                box('light_lens',q+Y*.056,(.182,.016,.067))
            tube(M,[(s*.86,-.873,.292),(s*.989,-.692,.263),(s*.989,.676,.263),(s*.86,.881,.292)],.038)
            for y in (-.477,.326):
                box(B,(s*.947,y,.283),(.159,.512,.04))
            beam(T,(s*.413,front-.067,.318),(s*.413,front+.079,.772),.052)
        tube(C,[(-.836,front,.561),(-.447,front+.101,.599),(-.39,front+.086,.785),
                (.39,front+.086,.785),(.447,front+.101,.599),(.836,front,.561)],.039)
        for y in samples(-1.706,.351,11):
            beam(T,(-.693,y,high+.099),(.693,y,high+.099),.027)
        box(T,(0,-.789,high+.212),(1.116,.646,.211),.074)
        for x in (-.401,.401):
            box(B,(x,-.789,high+.321),(.043,.658,.014))
            for s in A:
                beam(B,(x,-.789+s*.324,high+.313),(x,-.789+s*.324,high+.092),.038)
        for s in A:
            box(C,(s*.576,-rear-.008,.717),(.21,.057,.118))
    if speedster:
        part('Twin speed fairings and roll hoops')
        for sign in A:
            x = sign*.35
            def fin(u,t):
                y = -.61-1.153*t
                angle = pi*u
                p = deck(y,(x+.264*cos(angle)*(1-.59*t))/(section(y)[0]-.068))
                return p+Z*(.264*sin(angle)*(1-t)**1.62)
            grid(P,18,18,fin,Z)
            patch(C,[[fin(u,0),V((fin(u,0).x,-.609,.658))] for u in samples(0,1,19)],Y)
            tube(M,[(x+.18*cos(t),-.572,.811+.221*sin(t)) for t in samples(-.45,pi+.45,28)],.027)
        for y in samples(-1.882,-1.438,8):
            box(C,deck(y,.0)+Z*.014,(.288,.031,.023))
        for s in A:
            grid(W,8,17,lambda u,t:deck(mix(front_base,front,t),s*(.026+.091*u))+Z*.005,Z)
    if long_roof:
        part('Sport rockers and side intakes')
        for s in A:
            for t in (.169,.202):
                tube(M,side_line(s,samples(-.986,.978,18),t,.008),.006)
            patch(C,[[panel(y,t,s,.008) for y in samples(.719,.994,9)]
                     for t in samples(.168,.66,6)],X*s)
            for j in range(4):
                tube(T,[panel(.778+.047*j-.063*t,t,s,.021) for t in samples(.202,.592,8)],.009,6)
    if rally or long_roof:
        beam(B,(0,-1.237,high+.025),(0,-1.419,high+.177),.017)

def running_gear(spokes):
    part('Tread, sidewall and bead')
    R,e = radius,tyre/2
    rim = R*(.596 if suv or rally else .718)
    def lathe(mat,sections):
        patch(mat,[[(x,r*cos(a),r*sin(a)) for a in samples(0,TAU,57)[:-1]]
                   for x,r in sections],wrap=True)
    shoulder=[(e-.032,R),(e-.013,R-.006),(e,R-.021),(e+.006,R-.048),(e,rim-.005)]
    profile=[(-x,r) for x,r in reversed(shoulder)]
    for x in (-e*.48,0,e*.48):
        profile.extend([(x-.005,R),(x-.003,R-.008),(x+.003,R-.008),(x+.005,R)])
    lathe('tyre',profile+shoulder)
    lathe(T,[(-e,rim-.023),(-e,rim),(e,rim),(e+.004,rim-.005),(e,rim-.019),(-e,rim-.023)])
    if suv:
        for i in range(44):
            a=TAU*i/44
            box(B,(0,(R-.002)*cos(a),(R-.002)*sin(a)),(tyre*.83,.012,.034),.003,Matrix.Rotation(a,3,'X'))
    part('Spokes and hub')
    face = W if rally else T if suv or long_roof else 'rim'
    cyl(T,(-e,0,0),(e,0,0),.067,26)
    for i in range(spokes):
        a=TAU*i/spokes
        for sign in (A if long_roof or speedster else (1,)):
            dx = .137*sign if long_roof or speedster else 0
            beam(face,(e-.021,.039*cos(a),.039*sin(a)),
                 (e-.01,(rim-.012)*cos(a+dx),(rim-.012)*sin(a+dx)),.036 if spokes>6 else .069,.026)
    lathe(face,[(e+.004,rim),(e+.004,rim-.009)])
    for i in range(5):
        a=TAU*i/5
        p=V((e,.048*cos(a),.048*sin(a)))
        cyl(M,p,p+X*.008,.009,6)
    cyl(B,(e,0,0),(e+.009,0,0),.031,24)
    cyl(F,(e+.009,0,0),(e+.011,0,0),.014,12)
    part('Brake assembly')
    cyl('brake',(e-.085,0,0),(e-.057,0,0),rim*.809,48)
    box('caliper',(e-.066,rim*.598,0),(.059,.064,.149),.015)
    for a in samples(0,TAU,26)[:-1]:
        p=V((e-.058,rim*.737*cos(a),rim*.737*sin(a)))
        cyl(B,p,p+X*.003,.005,7)
    save_part('wheel',(track,axle,R),opposite=(-track,axle,R))
    for front_wheel in list(bpy.data.collections['wheel'].objects):
        back_wheel = front_wheel.copy()
        back_wheel.location.y = -axle
        bpy.data.collections['wheel'].objects.link(back_wheel)
    part('Leather steering wheel and switches')
    tube(B,[(.165*cos(t),0,max(-.15,.165*sin(t))) for t in samples(0,TAU,49)[:-1]],.017,10,True)
    box(C,(0,0,0),(.154,.071,.103),.03)
    for s in A:
        beam(T,(.061*s,0,0),(.165*s,0,.026),.025,.045)
        beam(T,(.041*s,0,-.03),(.029*s,0,-.153),.016)
        for i in range(3): box('gauge',(s*.058,-.036,.025-.021*i),(.017,.006,.007))
    cyl(M,(0,-.035,0),(0,-.04,0),.02,16)
    save_part('steering',hub,(-radians(22),0,0))


def build(name, reset=True):
    global front,rear,track,axle,radius,tyre,floor,high,hip,hub,arch,profile
    global rear_base,rear_top,front_top,front_base,wedge,rally,long_roof,suv,speedster,sport
    global front_plate,rear_plate
    if reset:
        bpy.ops.wm.read_factory_settings(use_empty=True)
    g.parts,g.mats={},{}
    g.out=os.path.join(g.ROOT,'assets',name)
    os.makedirs(g.out,exist_ok=True)
    g.palette[P]=paints[name]
    front,rear,track,wb,radius,tyre,floor,high,window,hip,spokes,profile=cars[name]
    rear_base,rear_top,front_top,front_base=window
    wedge,rally,long_roof,suv,speedster=[name==k for k in cars]
    sport=wedge or speedster
    axle,arch=wb*.5,radius+(.086 if suv else .057)
    sx,hy,hz=hip
    hub=V((sx,hy+.431,hz+.344))
    front_plate,rear_plate={'strada':(.267,.477),'faro':(.336,.706),'quill':(.308,.648),
                            'mesa':(.461,.779),'luma':(.236,.416)}[name]
    print('Building',name,flush=True)
    shell()
    cabin()
    trim()
    faces()
    special()
    lo,hi=save_part('body')
    running_gear(spokes)
    def pair(values):
        x,y,z = values
        return [[-x,y,z],[x,y,z]]
    def vec(p):
        return [round(f,4) for f in (p[0],p[2],-p[1])]
    def hull(tag,a,b,bottom,top,w):
        return dict(name=tag,center=[0,round((bottom+top)/2,4),round(-(a+b)/2,4)],
                    half_extents=[round(w,4),round((top-bottom)/2,4),round((b-a)/2,4)])
    width=round(track+tyre/2,4)
    boxes=[hull('nose',front-.35,front+.029,floor+.045,section(front)[1]-.015,width-.066),
           hull('bonnet',front_base,front-.35,floor+.061,section(axle)[1],width),
           hull('cabin',rear_base,front_base,floor+.073,section(0)[1]-.012,width),
           hull('boot',-rear-.032,rear_base,floor+.059,section(-rear)[1]-.02,width-.031)]
    if not speedster:
        boxes.append(hull('roof',rear_top-.076,front_top+.083,section(0)[1]-.04,high,.744 if suv else .655))
        if suv: boxes.append(hull('rack',-1.742,.385,high,high+.311,.664))
    def lights(y):
        return pair([round(section(y)[0]*.709,4),round(section(y)[1]-(.164 if suv else .122),4),-y])
    info=dict(wheel_radius=radius,wheel_width=tyre,wheelbase=wb,track=2*track,
              wheels=dict(zip(['front_left','front_right','rear_left','rear_right'],
                              pair([track,radius,-axle])+pair([track,radius,axle]))),
              seat_driver=vec((sx,hy,hz+.52)),seat_passenger=vec((-sx,hy,hz+.52)),
              hip_driver=vec(hip),seat_back_deg=13,legs=.88 if sport else .46 if suv else .67,
              pedal_gas=vec((sx+.094,hy+.774,floor+.129)),floor_y=round(floor+.072,3),
              foot_rest=[round(sx-.119,3),round(-hy-.58,3)],steering_hub=vec(hub),steering_tilt_deg=22,
              headlights=lights(front),tail_lights=lights(-rear),
              exit_left=[-1.91,0,.13],exit_right=[1.91,0,.13],bounds_min=lo,bounds_max=hi,
              hull_width=round(2*width,4),bonnet_rear_z=-front_base,collision_boxes=boxes)
    if sport:
        # Keep the rear wing and roll hoops clear of the detachable deck.
        info['deck_lid_y']=round(max(deck(y,0).z for y in samples(-rear,min(-axle-.15,rear_base),24)),4)
    with open(os.path.join(g.out,'car.json'),'w',newline='\n') as f:
        json.dump(info,f,indent=2)
        f.write('\n')
    if os.getenv('ROADCAR_BLEND'):
        bpy.context.preferences.filepaths.save_version=0
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE,name+'.blend'),compress=True)


if __name__=='__main__':
    for model in (sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else cars):
        build(model)

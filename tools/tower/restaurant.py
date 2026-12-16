"""Solstice dining room. Facing west into the hotel, north is on the right.
Local x runs east from the service wall, y north from the entrance, z above marble.
"""
def restaurant():
    zone = 'dining.'
    brass,onyx,stone,oak = 'g_t_brass','g_t_onyx','g_t_stone','g_walnut'
    ink,glass,ivory,velvet = 'g_black','g_glaze','g_a_canvas','g_d_velvet'
    warm,marble = 'g_d_opal','g_t_marble'
    def P(x,y,z=0):
        return (-54+x,5.8+y,FL+z)
    def b(g,x,y,z,X,Y,Z,solid=False):
        box(zone+g,P(x,y,z),P(X,Y,Z),col=solid)
    def hull(x,y,z,X,Y,Z):
        collide(P(x,y,z),P(X,Y,Z))
    def rod(g,p,q,r,n=10,end=None):
        cyl(zone+g,P(*p),P(*q),r,n,r1=end)
    def drum(g,x,y,z,r,h,end=None,n=24):
        rod(g,(x,y,z),(x,y,z+h),r,n,end)
    def lamp(x,y,z,power,angle=58,aim='0 -1 0'):
        # Only ceiling bounce is diffuse. The downward beams must trace
        # through guests and furniture before they reach the floor.
        beam = P(x,y,z)+(power,f'spot {aim} {angle-25} {angle}')
        LAMPS_IN.append(beam+('wash',) if aim=='0 1 0' else beam)
    def label(g,word,h,x,y,z,face='S'):
        text(zone+g,word,h,P(x,y,z),face,depth=.009)
    def trim(x,y,z,r,t,h,g=brass,n=48):
        for i in range(n):
            def q(j,d,k):
                a = j*TAU/n
                return P(x+math.cos(a)*d,y+math.sin(a)*d,k)
            for (d,a),(e,c) in (((r,z),(r,z+h)),((r,z+h),(r-t,z+h)),((r-t,z+h),(r-t,z)),((r-t,z),(r,z))):
                quad(zone+g,q(i,d,a),q(i+1,d,a),q(i+1,e,c),q(i,e,c))
    def arcwall(cx,cy,z,r,t,h,a0,a1,g,n=16):
        # Curved chair backs, banquettes and brass welts.
        def q(i,d,s):
            a = a0+(a1-a0)*i/n
            return P(cx+d*math.cos(a),cy+d*math.sin(a),s)
        for i in range(n):
            for (d,a),(e,c) in (((r,z),(r,z+h)),((r,z+h),(r-t,z+h)),((r-t,z+h),(r-t,z)),((r-t,z),(r,z))):
                quad(zone+g,q(i,d,a),q(i+1,d,a),q(i+1,e,c),q(i,e,c))
        for i in (0,n):
            quad2(zone+g,q(i,r,z),q(i,r,z+h),q(i,r-t,z+h),q(i,r-t,z))
    def cushion(x,y,z,r,h,g):
        sculpt(zone+g,[(FL+z+h*k,circ(r*f,10)) for k,f in
                       ((0,.84),(.09,1),(.72,1.02),(.97,.92),(1,.67))],at=P(x,y)[:2],level=1)
    def sconce(x,y,z):
        b(brass,x-.084,y-.052,z-.12,x+.084,y+.052,z+.82)
        b(warm,x-.055,y-.074,z,x+.055,y+.074,z+.7)
    ZONES_IN.append(('dining',P(-.6,-3.6,-.2),P(25,17.1,10.85),105.))
    # A six metre opening on the north side of the lobby, directly visible
    # from the glass entrance. The broad western aisle to the lifts stays open.
    for a,c in ((0,17.2),(23.2,24.65)):
        b(stone,a,0,0,c,.36,6.3,True)
        b(brass,a,-.025,.12,c,.385,.17)
        b(brass,a,-.025,4.7,c,.385,4.78)
    b(stone,17.2,0,4.12,23.2,.36,6.3,True)
    b(oak,-.05,-.05,5.64,24.67,.42,6.36)
    for i in range(5):
        x = .46+i*3.23
        b(oak,x,-.062,.31,x+3.1,-.012,4.49)
        b(brass,x+.065,-.079,.41,x+.09,-.063,4.4)
        b(brass,x+3.01,-.079,.41,x+3.035,-.063,4.4)
        for k in range(11):
            a = x+.22+.26*k
            b('g_t_leather',a,-.096,.44,a+.04,-.061,4.36)
        sconce(x+1.55,-.15,1.71)
    for x in (17.08,23.32):
        b(ink,x-.18,-.21,0,x+.18,.53,4.17,True)
        for dx in (-.134,0,.134):
            drum(brass,x+dx,-.23,.02,.048,4.08,n=16)
        sconce(x,-.33,1.21)
    for i in range(3):
        a = 16.91-i*.105
        b(brass,a,-.27-i*.035,4.06+i*.095,40.4-a,.5,4.12+i*.095)
    b(warm,17.27,-.11,4.022,23.13,.36,4.056)
    label(onyx,'S O L S T I C E',.59,20.2,-.13,4.87)
    label(brass,'R E S T A U R A N T    /    L O U N G E',.158,20.2,-.14,4.53)
    # Smaller eye-level brass lettering at the host station.
    b(oak,16.72,-.9,.05,18.05,-.33,1.07,True)
    b(stone,16.65,-.95,1.07,18.12,-.27,1.13)
    for i in range(20):
        x = 16.73+.067*i
        b(brass,x,-.917,.12,x+.012,-.9,1.04)
    b(ink,16.82,-.94,.57,17.99,-.92,.88)
    label(warm,'SOLSTICE',.18,17.41,-.956,.659)
    b('g_t_leather',17.02,-.82,1.13,17.53,-.42,1.163)
    drum(brass,17.83,-.59,1.13,.086,.04)
    ball(zone+brass,P(17.83,-.59,1.17),.069,seg=20,rings=9)
    # Reception seating faces the lobby. Keep the centre line from the
    # entrance to the main desk and the west end of the lift hall clear.
    for x in (4.85,11.31):
        b('g_h_carpet',x-2.69,-3.24,.008,x+2.69,-.22,.024)
        for y in (-3.10,-.34):
            b(brass,x-2.56,y,.024,x+2.56,y+.017,.027)
        b(oak,x-1.865,-1.34,.101,x+1.865,-.341,.364,True)
        b(brass,x-1.86,-1.347,.142,x+1.86,-1.34,.173)
        for k in range(4):
            cx = x+(k-1.5)*.84
            for z,cy,depth,h in ((.344,-.921,.433,.212),(.474,-.486,.151,.621)):
                rings = []
                for t,d in ((0,.045),(.13,0),(.57,-.013),(.95,.01),(1,.039)):
                    points = rrect(.419-d,depth-d,.089)
                    rings.append((FL+z+h*t,points))
                sculpt(zone+'g_t_leather',rings,at=P(cx,cy)[:2],level=1)
        for sign in (-1,1):
            u = x+sign*1.77
            b(velvet,u-.087,-1.34,.337,u+.087,-.347,.73)
            b(brass,u-.091,-1.344,.72,u+.091,-.342,.741)
        for cx in (x-.83,x+.83):
            drum(brass,cx,-2.36,.034,.29,.041)
            drum(ink,cx,-2.36,.075,.111,.368,.067)
            drum(marble,cx,-2.36,.443,.526,.049,n=36)
            trim(cx,-2.36,.474,.532,.009,.018,n=36)
            hull(cx-.371,-2.731,.03,cx+.371,-1.989,.488)
            drum(glass,cx,-2.36,.492,.069,.17,.047)
            for k in range(5):
                t = k*TAU/5
                q = cx+.1*math.cos(t),-2.36+.1*math.sin(t),.824+.046*math.sin(3*t)
                rod('g_plant_d',(cx,-2.36,.646),q,.003,5)
                ball(zone+'g_a_art3',P(*q),.036,seg=10,rings=6)
        lamp(x,-1.03,3.98,.89,65)
    lamp(17.37,-.91,3.74,.83,54)
    lamp(20.3,-1.42,5.9,1.27,65,'0 -0.78 -0.62')
    # A low gallery on either side of a 10.5 m high elliptical barrel vault.
    b(oak,0,.36,0,.28,16.77,6.2,True)
    bays = [.42,3.54,6.76,9.98,13.2,16.62]
    for a,c in ((.28,6.8),(17.2,24.62)):
        b('g_ceiling',a,.36,6.17,c,16.78,6.42)
        for x in (a+.16,(a+c)/2,c-.16):
            b(oak,x-.13,.37,5.86,x+.13,16.78,6.19)
            b(brass,x-.087,.37,5.844,x+.087,16.78,5.864)
            b(warm,x-.16,.4,6.04,x+.16,16.73,6.088)
        for y in bays:
            b(oak,a,y-.12,5.83,c,y+.12,6.16)
            b(brass,a,y-.065,5.815,c,y+.065,5.838)
        for x in ((3*a+c)/4,(a+3*c)/4):
            for y,Y in zip(bays,bays[1:]):
                v = (y+Y)/2
                for r,z,g in ((1.24,6.12,oak),(1.18,6.102,brass),(.95,6.107,stone)):
                    drum(g,x,v,z,r,6.167-z,n=8)
                trim(x,v,6.066,.79,.028,.05,brass,32)
                drum(onyx,x,v,6.057,.132,.049,n=24)
                for k in range(12):
                    t = k*TAU/12
                    def petal(r,w):
                        return P(x+r*math.cos(t+w),v+r*math.sin(t+w),6.098)
                    quad2(zone+brass,petal(.15,0),petal(.42,.16),petal(.73,0),petal(.42,-.16))
    # Parametric plaster shell. Raised mouldings follow the same ellipse as
    # the coffers so the ornament meets the ribs even at the spring line.
    def vault(t,y,d=0):
        return P(12+(5.2-d)*math.sin(t),y,6.15+(4.35-d)*math.cos(t))
    def band(g,a,c,y,Y,d,n,depth=0):
        for i in range(n):
            t,u = a+(c-a)*i/n,a+(c-a)*(i+1)/n
            quad(zone+g,vault(t,y,d),vault(t,Y,d),vault(u,Y,d),vault(u,y,d))
            if depth:
                for v in (y,Y):
                    quad2(zone+g,vault(t,v,d),vault(u,v,d),vault(u,v,d-depth),vault(t,v,d-depth))
    half = TAU/4
    band(ivory,-half,half,.28,16.77,0,96)
    for y in bays:
        for g,w,d,h in ((oak,.165,.135,.135),(brass,.135,.178,.044),(stone,.097,.225,.05),(onyx,.026,.23,0)):
            band(g,-half,half,y-w,y+w,d,64,h)
    for i in range(9):
        t = (i-4)*math.pi/9
        for y,Y in zip(bays,bays[1:]):
            for g,w,h,d in ((brass,.159,.20,.024),(stone,.151,.245,.031),
                            (brass,.131,.35,.042),(velvet,.126,.38,.051)):
                band(g,t-w,t+w,y+h,Y-h,d,10)
            v = (y+Y)/2
            # A gilt, eight-pointed rosette in every recessed teal field.
            def star(k,r,d):
                a = k*TAU/16
                return vault(t+r*.095*math.cos(a),v+r*.86*math.sin(a),d)
            for k in range(16):
                tri(zone+brass,star(k,0,.113),star(k+1,1 if k%2 else .46,.071),
                    star(k,.46 if k%2 else 1,.071))
            ball(zone+onyx,vault(t,v,.134),.081,seg=12,rings=6)
    for x in (6.8,17.2):
        for g,w,z,h in ((oak,.27,5.72,.45),(brass,.31,5.77,.066),(stone,.34,5.89,.12),
                        (brass,.38,6.01,.047),(warm,.36,6.07,.062)):
            b(g,x-w,.31,z,x+w,16.76,z+h)
    # Amber fanlights with a double radial tracery and keystone.
    for y,side in ((.36,1),(16.6,-1)):
        def fan(t,r,d):
            return P(12+5.2*r*math.sin(t),y+side*d,6.14+4.35*r*math.cos(t))
        for k in range(64):
            t,u = (k-32)*math.pi/64,(k-31)*math.pi/64
            tri(zone+'g_d_amber',fan(t,0,0),fan(t,1,0),fan(u,1,0))
            tri(zone+'g_d_amber',fan(t,0,0),fan(u,1,0),fan(t,1,0))
            for r,w,g in ((.98,.065,oak),(.89,.014,brass),(.76,.029,brass),(.33,.018,warm),(.29,.048,brass)):
                quad2(zone+g,fan(t,r,.04),fan(u,r,.04),fan(u,r-w,.04),fan(t,r-w,.04))
        for k in range(33):
            t = (k-16)*math.pi/32
            quad2(zone+brass,fan(t-.02,.34,.06),fan(t+.02,.34,.06),
                  fan(t+.005,.92,.06),fan(t-.005,.92,.06))
        b(oak,6.68,y-.15,5.98,17.32,y+.15,6.18)
    # Crown medallion and stepped suspension above the central chandelier.
    for r,z,g in ((1.88,9.61,oak),(1.81,9.54,brass),(1.72,9.51,stone),(1.35,9.46,brass),
                  (1.29,9.424,velvet),(.56,9.38,onyx),(.39,9.32,brass)):
        drum(g,12,8.37,z,r,9.72-z,n=80)
    for k in range(48):
        t = k*TAU/48
        def ray(r,w):
            return P(12+r*math.cos(t+w),8.37+r*math.sin(t+w),9.416)
        quad2(zone+brass,ray(.58,0),ray(.84,.055),ray(1.24,0),ray(.84,-.055))
    drum(brass,12,8.37,9.69,.13,.8)
    # Fluted capitals on the existing structural piers.
    b(oak,6.42,4.35,5.81,8.94,6.05,6.14)
    b(brass,6.42,4.33,6.055,8.96,6.07,6.097)
    for x in (8,18):
        for k in range(10):
            for sign in (-1,1):
                u = -.59+k*.131
                for X,Y in ((x+u,5.2+sign*.702),(x+sign*.702,5.2+u)):
                    if abs(u)>.115:
                        drum(brass,X,Y,1.255,.022,3.285,n=8)
        for w,z,g in ((.75,5.25,stone),(.795,5.37,brass),(.85,5.44,oak),(.89,5.55,brass)):
            b(g,x-w,5.2-w,z,x+w,5.2+w,z+.125)
    # Three inlaid cityscapes on the dining side of the lobby partition.
    for x in (3.17,8.5,13.83):
        b(brass,x-2.37,.37,1.16,x+2.37,.41,4.79)
        b(oak,x-2.34,.41,1.19,x+2.34,.45,4.76)
        b(velvet,x-2.25,.45,1.28,x+2.25,.47,4.67)
        rod('g_d_amber',(x,.47,3.15),(x,.48,3.15),1.18,64)
        for k in range(35):
            t = math.pi*(k+1)/36
            rod(brass,(x+.92*math.cos(t),.492,3.15+.92*math.sin(t)),
                (x+1.41*math.cos(t),.492,3.15+1.41*math.sin(t)),.009,6)
        for j in range(19):
            u = x+(j-9)*.233
            h = 2.03+.81*math.sin(x+4*j)**2+1.06*math.exp(-.23*(j-9)**2)
            b(ink,u-.114,.483,1.31,u+.114,.512,h)
            b(brass,u-.114,.512,1.31,u-.094,.522,h)
            for k in range(3):
                b(brass,u-.08+.055*k,.512,h-.24,u-.057+.055*k,.523,h-.053)
        for z in (1.42,1.48,1.57):
            b(brass,x-2.21,.526,z,x+2.21,.533,z+.024)
    # Backbar crown, hanging stemware racks and marble cocktail trays.
    for z,w,g in ((4.76,.99,brass),(4.83,1.05,oak),(4.95,1.11,brass),(5.01,1.08,warm)):
        b(g,.29,2.17,z,w,13.55,z+.064)
    for i in range(5):
        y = 2.35+i*2.22
        for v in (y,y+1.86):
            drum(brass,1.24,v,2.49,.018,3.67)
        for x in (1.157,1.323):
            rod(brass,(x,y,2.49),(x,y+1.86,2.49),.012)
        for j in range(9):
            v = y+.16+j*.19
            drum(glass,1.24,v,2.492,.088,.012,.02,16)
            drum(glass,1.24,v,2.363,.007,.13,n=8)
            drum(glass,1.24,v,2.248,.064,.115,.014,16)
            trim(1.24,v,2.24,.065,.005,.009,brass,16)
        drum(marble,2.83,y+.92,1.2,.218,.019,n=32)
        trim(2.83,y+.92,1.217,.218,.009,.019)
        for j in (-1,1):
            drum(glass,2.83,y+.92+j*.081,1.219,.046,.128,.057,16)
            trim(2.83,y+.92+j*.081,1.342,.057,.004,.006,brass,16)
    # Kentia palms in ribbed glazed cachepots outside the main travel lanes.
    for x,y in ((5.5,.99),(15.77,1.04),(19.33,15.87),(23.93,5.32),(5.74,15.48)):
        hull(x-.29,y-.29,.02,x+.29,y+.29,.85)
        drum(glass,x,y,.026,.29,.774,.416,40)
        drum(ink,x,y,.79,.389,.036,n=32)
        for z,r in ((.04,.308),(.73,.418),(.79,.431)):
            trim(x,y,z,r,.038,.045)
        for k in range(24):
            t = k*TAU/24
            rod(brass,(x+.29*math.cos(t),y+.29*math.sin(t),.086),
                (x+.41*math.cos(t),y+.41*math.sin(t),.756),.007,6)
        for i in range(17):
            t = i*2.4
            reach = 1.14-.043*i
            def leaf(f,w=0):
                r = reach*(.09+.95*f*f)
                return (x+r*math.cos(t)-w*math.sin(t),y+r*math.sin(t)+w*math.cos(t),
                        .82+(1.46+.062*i)*f+(.61-.014*i)*math.sin(math.pi*f)-abs(w)*.66)
            for k in range(12):
                f = k/12
                rod('g_plant_d',leaf(f),leaf(f+1/12),.009,5)
                if k<3: continue
                for s in (-1,1):
                    w = s*.199*math.sin(math.pi*(f-.17)/.91)
                    quad2(zone+('g_plant' if i%3 else 'g_plant_d'),P(*leaf(f)),P(*leaf(f+.06)),
                          P(*leaf(f+.17,w*.83)),P(*leaf(f+.134,w)))
    # Dark parquet over the existing structural slab with metal inlays.
    # Claret wool with a woven double border. Leave the bandstand in hardwood.
    b('g_d_carpet',.28,.34,.007,24.57,16.8,.019)
    for inset,width in ((.24,.058),(.36,.019)):
        x,y,X,Y=.28+inset,.34+inset,24.57-inset,16.8-inset
        for a in (x,X-width):
            b('g_d_trim',a,y,.019,a+width,Y,.021)
        for a in (y,Y-width):
            b('g_d_trim',x+width,a,.019,X-width,a+width,.021)
    for x in (.6,4.54,18.86,23.98):
        b(brass,x,.48,.019,x+.036,16.52,.022)
    for y in (.51,12.83,16.4):
        b(brass,.51,y,.019,24.12,y+.03,.022)
    for x in (8,18):
        for z,h in ((.33,.092),(1.2,.042),(4.55,.09),(5.63,.18)):
            b(brass,x-.733,4.466,z,x+.733,5.934,z+h)
        for sign in (-1,1):
            sconce(x,5.2+sign*.748,1.75)
    # A tiered chandelier over the entry and one centred over the tables.
    for x,y,r in ((20.2,3.0,1.69),(12,8.37,2.42),(21.64,12.85,1.48)):
        for j in range(3):
            radius = r*(1-.23*j)
            z = (6.14 if x==12 else 4.56)-.34*j
            trim(x,y,z,radius,.062,.105)
            trim(x,y,z-.037,radius-.006,.045,.04,warm)
            for k in range(24-5*j):
                t = TAU*k/(24-5*j)
                u,v = x+(radius-.034)*math.cos(t),y+(radius-.034)*math.sin(t)
                drop = .24+.14*(k%2)
                drum(onyx,u,v,z-drop,.033,drop-.035,n=10)
                ball(zone+glass,P(u,v,z-drop-.044),.059,seg=10,rings=6)
                if x==12:
                    rod(brass,(u,v,z+.013),(x,y,z+.013),.009,6)
                if k%6==0: rod(brass,(u,v,z+.09),(x,y,9.34 if x==12 else 6.17),.013,8)
        if x==12:
            drum(brass,x,y,5.04,.048,4.32)
            ball(zone+warm,P(x,y,5.06),.226,seg=32,rings=16)
            for v in (3.4,8.37,13.3):
                lamp(x,v,6.3,1.65,76,'0 1 0')
            lamp(x,y,4.62,1.67,63)
        else:
            lamp(x,y,3.55,1.09,61)
    # Soft reflected light from the vault. Keep the floor legible in the
    # overlap of table and guest shadows without flattening the key lights.
    for x,y in ((4.8,5.0),(6.1,11.6),(15.5,6.0),(20.2,12.0)):
        LAMPS_IN.append(P(x,y,5.55)+(.13,'spot 0 -1 0 42 73','wash'))
    # Backlit bar. Leave a staff aisle and both ends of the bar open.
    b(stone,.3,2.23,.02,.96,13.43,1.12,True)
    for i in range(5):
        y = 2.3+i*2.22
        b('g_d_amber',.29,y,1.08,.35,y+2.12,3.75)
        b(brass,.35,y,1.08,.89,y+.054,3.79)
        for j in range(3):
            z = 1.21+j*.66
            b(oak,.35,y,z,.86,y+2.12,z+.06)
            b(warm,.81,y,z-.02,.85,y+2.12,z)
            for k in range(7):
                u = y+.21+.268*k
                g = (glass,'g_t_leather','g_a_art1',ink)[(i+j*2+k)%4]
                h = .217+.022*((i+j+k)%4)
                # Turned decanters with a punt, bevelled shoulder, collar and foil.
                r=.054+.005*((i+k*2+j)%4)
                drum(g,.62,u,z+.06,r*.84,.012,r,20)
                drum(g,.62,u,z+.072,r,h-.012,n=20)
                drum(g,.62,u,z+.06+h,r,.018,r*.86,20)
                drum(g,.62,u,z+.078+h,r*.86,.024,.026,20)
                drum(g,.62,u,z+.102+h,.025,.103,n=16)
                drum(brass,.62,u,z+.174+h,.026,.009,n=16)
                drum(brass,.62,u,z+.193+h,.029,.023,n=16)
                drum((ivory,onyx,velvet)[(i+j+k)%3],.62,u,z+.123,r+.001,.083,n=20)
                for band in (.126,.199):
                    drum(brass,.62,u,z+band,r+.002,.004,n=20)
                rod(brass,(.62+r,u,z+.165),(.625+r,u,z+.165),.019,16)
    b(ink,.3,2.24,3.7,.98,13.48,4.78)
    label(onyx,'T H E    L O N G    B A R',.64,1.0,7.87,4.02,'E')
    b(oak,2.57,2.21,.02,3.36,13.49,1.12,True)
    b(stone,2.45,2.11,1.12,3.57,13.59,1.2)
    b(warm,3.36,2.23,1.04,3.474,13.47,1.085)
    for i in range(93):
        y = 2.24+i*.121
        b('g_t_leather',3.36,y,.16,3.391,y+.045,1.04)
    # Waterfall edge, polished brass lip, panel caps and paired corbels.
    b(brass,3.567,2.12,1.138,3.578,13.58,1.156)
    for y in (2.12,13.51):
        b(marble,2.46,y,.025,3.555,y+.065,1.126)
    for j in range(10):
        y=2.31+j*1.225
        b(brass,3.39,y,.13,3.409,y+.013,1.032)
        rod(brass,(3.41,y,.82),(3.528,y,1.113),.012,12)
        rod(brass,(3.41,y,1.095),(3.528,y,1.095),.012,12)
    rod(brass,(3.56,2.4,.221),(3.56,13.31,.221),.032,16)
    for i in range(9):
        y = 2.89+i*1.24
        rod(brass,(3.36,y,.221),(3.56,y,.221),.022)
        drum(brass,4.02,y,.02,.235,.037)
        drum(ink,4.02,y,.057,.044,.69)
        trim(4.02,y,.298,.186,.018,.024,n=20)
        cushion(4.02,y,.73,.265,.123,velvet)
        arcwall(4.02,y,.82,.285,.054,.31,-1.23,1.23,velvet,32)
        arcwall(4.02,y,1.13,.286,.055,.012,-1.23,1.23,brass,32)
        trim(4.02,y,.744,.266,.009,.012,n=32)
        for t in range(-4,5):
            a=t*.25
            drum(brass,4.02+.285*math.cos(a),y+.285*math.sin(a),.91,.006,.136,n=8)
        hull(3.79,y-.217,0,4.25,y+.217,1.03)
        if i%2==0:
            drum(brass,3.13,y,3.12,.011,3.045,n=8)
            drum(brass,3.13,y,3.04,.082,.135)
            ball(zone+warm,P(3.13,y,2.91),.179,seg=18,rings=10)
            lamp(3.1,y,2.66,.62,48)

    # Round four-tops. Seats turn towards the centre; the chair backs wrap
    # around their upholstery. One hull per setting leaves both aisles clear.
    for index,(x,y) in enumerate(((6.75,2.77),(11.81,2.77),(15.21,2.77),
                                   (6.76,8.52),(16.66,9.12),
                                   (6.76,11.58),(9.68,11.58),(14.20,11.58),(17.12,11.98))):
        drum(brass,x,y,.022,.354,.037,n=32)
        drum(ink,x,y,.055,.121,.66,.068)
        drum(brass,x,y,.682,.074,.105,.36)
        drum(oak,x,y,.765,.753,.065,n=44)
        drum(brass,x,y,.815,.757,.018,n=44)
        drum(marble,x,y,.833,.746,.018,n=44)
        hull(x-.665,y-.665,.02,x+.665,y+.665,.85)
        for k in range(4):
            t = k*TAU/4+TAU/8
            dx,dy = math.cos(t),math.sin(t)
            cx,cy = x+dx*1.019,y+dy*1.019
            for sign in (-1,1):
                for v in (-1,1):
                    a,c = sign*.17*dx-v*.17*dy,sign*.17*dy+v*.17*dx
                    rod(brass,(cx+a*1.16,cy+c*1.16,.02),(cx+a,cy+c,.465),.014,7,.021)
            cushion(cx,cy,.437,.264,.102,velvet)
            arcwall(cx,cy,.49,.282,.064,.43,t-1.21,t+1.21,velvet,28)
            arcwall(cx,cy,.92,.283,.063,.013,t-1.21,t+1.21,brass,28)
            trim(cx,cy,.456,.265,.008,.009,n=32)
            for d in (-.9,-.45,0,.45,.9):
                a=t+d
                rod(brass,(cx+.282*math.cos(a),cy+.282*math.sin(a),.77),
                    (cx+.29*math.cos(a),cy+.29*math.sin(a),.77),.009,10)
            hull(cx-.228,cy-.228,.02,cx+.228,cy+.228,.93)
            px,py = x+.507*dx,y+.507*dy
            drum(ivory,px,py,.851,.122,.018,.158,22)
            drum('g_a_pot',px,py,.869,.117,.002,n=32)
            trim(px,py,.868,.155,.004,.003,n=36)
            trim(px,py,.870,.112,.003,.002,n=28)
            # Folded linen and ring set across the china.
            rod(ivory,(px-.086*dx,py-.086*dy,.89),(px+.086*dx,py+.086*dy,.89),.019,16,.028)
            rod(brass,(px-.012*dx,py-.012*dy,.89),(px+.012*dx,py+.012*dy,.89),.026,20)
            for s in (-1,1):
                rod(brass,(px+.11*dx+s*.19*dy,py+.11*dy-s*.19*dx,.858),
                    (px-.11*dx+s*.19*dy,py-.11*dy-s*.19*dx,.858),.007,6)
            u,v = px-.22*dx+.15*dy,py-.22*dy-.15*dx
            drum(brass,u,v,.852,.009,.087,n=6)
            drum(glass,u,v,.853,.045,.007,.039,24)
            drum(glass,u,v,.939,.014,.028,.043,24)
            drum(glass,u,v,.967,.043,.048,.036,24)
            trim(u,v,1.015,.036,.002,.003,n=24)
        drum(brass,x,y,.851,.079,.023)
        drum(brass,x,y,.874,.012,.235,n=10)
        drum(warm,x,y,1.08,.117,.126,.069,36)
        trim(x,y,1.078,.119,.006,.007,n=32)
        for a in range(12):
            dx,dy=math.cos(a*TAU/12),math.sin(a*TAU/12)
            rod(brass,(x+.117*dx,y+.117*dy,1.08),(x+.069*dx,y+.069*dy,1.206),.0025,6)
        drum(brass,x,y,1.206,.071,.008,n=20)
        lamp(x,y,3.8,.64,43)
    # Piano stage, walkable via two broad steps. A deep pleated velvet
    # curtain returns around both ends of a backlit radial brass fan.
    b(oak,7.44,13.62,.02,16.58,16.745,.45,True)
    b('g_d_floor',7.4,13.59,.45,16.62,16.745,.49,True)
    for i in range(2):
        y,z = 12.97+i*.32,.174+i*.156
        b(stone,10.43,y,.021,13.59,y+.33,z,True)
        b(warm,10.43,y-.006,z-.045,13.59,y+.015,z-.021)
    for x in (7.5,13.62):
        b(brass,x,13.601,.37,x+2.88,13.626,.4)
    for i in range(280):
        def fold(k,z):
            return P(6.7+10.6*k/280,16.37+.144*math.cos(TAU*k/10)+.02*math.sin(5*k+z),z)
        quad2(zone+'g_d_drape',fold(i,.035),fold(i+1,.035),fold(i+1,6.17),fold(i,6.17))
    for k in range(51):
        t = math.pi*k/50
        r = 3.78 if k%2 else 4.12
        rod(brass,(12+.93*math.cos(t),16.113,.62+.93*math.sin(t)),
            (12+r*math.cos(t),16.113,.62+r*math.sin(t)),.023,8)
    label(warm,'S O L S T I C E',.56,12,16.01,4.99)
    # A continuous rail bears on both gallery cornices under the vault.
    b(oak,6.65,13.91,5.91,17.35,14.11,6.12)
    for z in (5.9,6.065):
        b(brass,6.65,13.89,z,17.35,14.13,z+.037)
    for x in (8.5,10.75,13.25,15.5):
        drum(brass,x,14.01,5.77,.045,.15,n=16)
        drum(brass,x,14.01,5.76,.188,.041,n=24)
        drum(ink,x,14.01,5.25,.182,.55,n=20)
        drum(warm,x,14.01,5.24,.146,.014,n=20)
        lamp(x,14.01,5.09,.79,42,'0 -1 -0.19')
    # Baby grand, curved case, raised lid, gold prop, key bed and pedals.
    outline = [(0,0),(1.54,0),(1.54,.8),(1.39,1),(1.1,1.08),(.94,1.29),
               (.86,1.68),(.68,1.93),(.43,2.02),(.13,1.96),(0,1.75)]
    def piano(q,z):
        return P(9.11+q[0],14.01+q[1],z)
    for i,q in enumerate(outline):
        u = outline[i-1]
        quad(zone+ink,piano(u,1.21),piano(q,1.21),piano(q,1.54),piano(u,1.54))
        tri(zone+oak,piano((.55,.65),1.512),piano(u,1.512),piano(q,1.512))
        def lid(t):
            return piano(t,1.55+t[0]*.615)
        tri(zone+ink,lid((.55,.65)),lid(u),lid(q))
        tri(zone+ink,lid((.55,.65)),lid(q),lid(u))
    for x,y in ((9.24,14.22),(10.49,14.22),(9.5,15.74)):
        drum(ink,x,y,.49,.051,.73,.079,14)
        drum(brass,x,y,.49,.064,.081,n=12)
    rod(brass,(10.12,14.66,1.52),(10.47,14.5,2.39),.015)
    b(ink,9.1,13.732,1.167,10.65,14.13,1.215)
    for i in range(52):
        x = 9.18+i*.027
        b(ivory,x,13.741,1.215,x+.025,14.012,1.24)
        if i%7 not in (1,4) and i<51: b(ink,x+.018,13.877,1.24,x+.033,14.012,1.26)
    for x in (9.78,9.87,9.96): b(brass,x,13.94,.527,x+.05,14.31,.565)
    hull(9.1,13.73,.49,10.65,15.96,1.56)
    drum(ink,14,14.51,.49,.179,.032)
    drum(brass,14,14.51,.522,.016,1.43)
    rod(ink,(14,14.36,1.93),(14,14.63,2.04),.038,20)
    ball(zone+'g_metal',P(14,14.63,2.04),.055,seg=16,rings=9)
    for x in (7.57,15.92):
        b(ink,x,14.04,.49,x+.53,14.5,1.53,True)
        for z,r in ((.8,.196),(1.27,.117)):
            rod(stone,(x+.265,14.04,z),(x+.265,14.013,z),r,32)
            rod(ink,(x+.265,14.013,z),(x+.265,14.002,z),r*.73,24)
    # A semi-hollow electric on a locking performance stand. Local u follows
    # the neck, v crosses the body and w faces the audience.
    def guitar(u,v,w):
        return (12.05+u-.26*v,14.276-w,1.47+.26*u+v)
    def plate(g,u,v,w,U,V,W):
        pts=[guitar(a,c,d) for d in (w,W) for a,c in ((u,v),(U,v),(U,V),(u,V))]
        for face in ((3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)):
            quad(zone+g,*(P(*pts[j]) for j in face))
    # Bound double cutaway, arched top, pickguard and tailpiece.
    sun='g_d_drape'
    profile=[(-.344,0),(-.331,-.085),(-.292,-.143),(-.227,-.174),(-.161,-.166),
             (-.093,-.126),(-.042,-.109),(.011,-.132),(.075,-.108),(.098,-.066),
             (.043,-.055),(.026,-.019),(.04,.054),(.127,.083),(.103,.133),
             (.043,.15),(-.036,.117),(-.081,.122),(-.162,.166),(-.244,.175),(-.315,.12)]
    for _ in range(3):
        profile=[(a[0]*t+c[0]*(1-t),a[1]*t+c[1]*(1-t))
                 for a,c in zip(profile,profile[1:]+profile[:1]) for t in (.75,.25)]
    for i,q in enumerate(profile):
        u=profile[(i+1)%len(profile)]
        def Q(q,r,w):
            return P(*guitar(-.123+(q[0]+.123)*r,q[1]*r,w))
        for g,r,w,R,W in ((oak,.94,-.042,1,-.032),(sun,1,-.032,1,.022),
                          (ivory,1,.022,.983,.031),(sun,.983,.031,.88,.036),(sun,.88,.036,.52,.044)):
            quad(zone+g,Q(q,r,w),Q(u,r,w),Q(u,R,W),Q(q,R,W))
        tri(zone+sun,Q(q,.52,.044),Q(u,.52,.044),Q(q,0,.048))
        tri(zone+oak,Q(u,.94,-.042),Q(q,.94,-.042),Q(q,0,-.042))
    plate(oak,.014,-.028,-.021,.705,.028,.034)
    plate(ink,.001,-.026,.035,.568,.026,.046)
    plate(oak,.56,-.043,.005,.727,.043,.037)
    for k in range(23):
        u=.565-.641*(1-2**(-k/12))
        plate('g_metal',u,-.026,.046,u+.0018,.026,.049)
        if k in (3,5,7,9,12,15,17,19,21):
            rod(ivory,guitar(u+.009,0,.046),guitar(u+.009,0,.05),.004,12)
    for u in (-.194,-.132,-.069,-.01):
        plate(brass,u,-.042,.044,u+.024,.042,.054)
        plate(ink,u+.003,-.036,.054,u+.021,.036,.057)
    for k in range(6):
        v=(k-2.5)*.0076
        rod('g_metal',guitar(-.18,v*1.35,.059),guitar(.585,v,.055),.00086,6)
        side=1 if k>2 else -1
        u=.592+.052*(k%3)
        rod('g_metal',guitar(u,.027*side,.026),guitar(u,.055*side,.026),.004,8)
        ball(zone+ivory,P(*guitar(u,.059*side,.026)),.011,seg=12,rings=8)
    for u,v in ((-.222,-.112),(-.197,-.086),(-.246,-.076),(-.222,-.053)):
        rod(brass,guitar(u,v,.035),guitar(u,v,.058),.011,18)
    for s in (-1,1):
        for i in range(24):
            def slot(j):
                return guitar(-.192+j*.006,s*(.092+.011*math.sin(j*.26)),.041)
            rod(ink,slot(i),slot(i+1),.003,6)
    drum(ink,11.86,14.31,.49,.162,.024,n=32)
    drum('g_metal',11.86,14.31,.51,.014,.85)
    rod(ink,(11.86,14.31,1.31),(11.86,14.244,1.31),.019)
    # Piano bench and drum throne.
    for x,y,z in ((9.88,13.27,.982),(14.68,15.46,1.0)):
        drum(ink,x,y,.49,.236,.028,n=40)
        drum('g_metal',x,y,.51,.036,z-.59)
        cushion(x,y,z-.096,.232,.096,'g_t_leather')
    # Lacquered maple kit, chrome tension rods and spun brass cymbals.
    chrome='g_metal'
    drum(ink,14.68,15.08,.491,.89,.006,n=64)
    for x,y,z,r,h in ((14.794,14.94,1.175,.166,.146),(15.17,15.15,1.11,.212,.38),
                      (14.55,14.55,1.37,.142,.206),(14.89,14.55,1.33,.151,.22)):
        drum(chrome,x,y,.503,.014,z-h-.49,n=12)
        drum(sun,x,y,z-h,r,h,n=48)
        drum(ivory,x,y,z,r*.969,.006,n=48)
        for t in (z-h,z-.013):
            trim(x,y,t,r+.009,.016,.023,chrome)
        for j in range(10):
            a=j*TAU/10
            X,Y=x+(r+.008)*math.cos(a),y+(r+.008)*math.sin(a)
            drum(chrome,X,Y,z-h,.005,h,n=8)
            drum(chrome,X,Y,z-h*.71,.011,h*.42,n=8)
    rod(sun,(14.68,14.32,.805),(14.68,14.78,.805),.31,64)
    for y in (14.31,14.78):
        rod(chrome,(14.68,y,.805),(14.68,y+.027,.805),.319,64)
    rod(ink,(14.68,14.305,.805),(14.68,14.30,.805),.297,64)
    label(ivory,'SOLSTICE',.084,14.68,14.289,.84)
    for j in range(12):
        t=j*TAU/12
        x,z=14.68+.315*math.cos(t),.805+.315*math.sin(t)
        rod(chrome,(x,14.306,z),(x,14.804,z),.006,9)
    for x,y,z,r in ((14.304,14.884,1.357,.166),(14.14,14.46,1.68,.243),(15.35,14.74,1.61,.266)):
        drum(chrome,x,y,.51,.011,z-.454,n=12)
        for k in range(3):
            a=k*TAU/3
            rod(chrome,(x,y,.732),(x+.213*math.cos(a),y+.213*math.sin(a),.502),.009)
        for h in ([z,z-.029] if r<.2 else [z]):
            drum(brass,x,y,h,r,.018,r*.29,64)
            drum(brass,x,y,h+.018,r*.29,.032,.016,48)
            for k in range(3):
                trim(x,y,h+.002+k*.0015,r*(.96-.064*k),.003,.002,oak,48)
        drum(ink,x,y,z+.05,.021,.022)
    hull(14.03,14.32,.49,15.41,15.68,1.34)
    hull(11.71,14.21,.49,12.41,14.76,1.46)
    # Window lounge in the north-east corner. Keep a wide promenade from
    # the entrance to the stage and a second one across the room at y=6.7.
    for y in (7.84,14.04):
        x = 21.91
        drum('g_t_rug',x,y,.021,2.06,.013,n=56)
        trim(x,y,.035,1.916,.022,.004,n=56)
        for sign in (-1,1):
            t = 0 if sign>0 else math.pi
            arcwall(x,y,.06,1.84,.77,.392,t-.935,t+.935,'g_t_leather',36)
            arcwall(x,y,.45,1.79,.663,.119,t-.935,t+.935,velvet,36)
            arcwall(x,y,.462,1.847,.172,.618,t-.935,t+.935,velvet,36)
            arcwall(x,y,1.08,1.85,.178,.018,t-.935,t+.935,brass,36)
            for j in range(15):
                a = t-.88+j*.126
                drum('g_t_leather',x+1.668*math.cos(a),y+1.668*math.sin(a),.561,.014,.504,n=6)
            for j in range(5):
                a = t-.72+.36*j
                X,Y = x+1.48*math.cos(a),y+1.48*math.sin(a)
                hull(X-.348,Y-.342,.025,X+.348,Y+.342,.98)
        drum(brass,x,y,.036,.34,.41,.236,36)
        drum(stone,x,y,.446,.72,.061,n=48)
        drum(marble,x,y,.507,.718,.019,n=48)
        hull(x-.57,y-.57,.02,x+.57,y+.57,.524)
        for i in range(3):
            drum(brass,x+.16*i-.16,y,.526,.058,.022)
            drum(warm,x+.16*i-.16,y,.548,.051,.09+.041*i,n=14)
        lamp(x,y,3.25,.78,51)
    anchor('dining_entry',*P(20.24,1.2),0,1)
    anchor('dining_bar',*P(4.96,6.57),-1,0)
    anchor('dining_stage',*P(12,12.04),0,1)
    anchor('dining_lounge',*P(21.75,10.94),0,1)

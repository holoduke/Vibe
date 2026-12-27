# Gull's Eye, Blender 5.3. X east, Y toward arrivals, Z up. The firing line is Y=-1.
from pathlib import Path
import re
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/mesh/site_details.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
out = ROOT/'levels/city/places/gallery'
rng = random.Random(389)
lanes = [tuple(map(int, row.split(','))) for row in
         re.findall(r'{([\d, -]+)}', (ROOT/'src/engine/gallery_lanes.inc').read_text())]
assert len(lanes) == 6
beds, bays, shelters, seats = [], [], [], []


def block(mat, lo, hi, r=.015):
    cbox(mat, lo, hi, r)
    BOX(lo, hi)


def label(body, x, y, z, size, mat='ivory'):
    # Flat printed graphics. Cache the outlines so repeat labels cost one text conversion.
    if body not in fonts:
        font = bpy.data.curves.new('print', 'FONT')
        font.body = body
        font.align_x = font.align_y = 'CENTER'
        font.resolution_u = 4
        obj = bpy.data.objects.new('print', font)
        bpy.context.collection.objects.link(obj)
        bpy.context.view_layer.update()
        mesh = obj.to_mesh()
        mesh.calc_loop_triangles()
        fonts[body] = [[tuple(mesh.vertices[i].co) for i in t.vertices] for t in mesh.loop_triangles]
        obj.to_mesh_clear()
        bpy.data.objects.remove(obj, do_unlink=True)
        bpy.data.curves.remove(font)
    for t in fonts[body]:
        tri(mat, *((x+u*size, y, z+v*size) for u, v, _ in t))


fonts = {}
exec((ROOT/'tools/gallery/line_kit.py').read_text(encoding='utf8'))


def badge(name, x, y, z, w, h, size, mat='ink', lettering='ivory'):
    cbox(mat, (x-w/2, y, z-h/2), (x+w/2, y+.05, z+h/2), .012)
    label(name, x, y-.004, z, size, lettering)


def disk(mat, x, y, z, r, sides=24):
    for i in range(sides):
        a, b = TAU*i/sides, TAU*(i+1)/sides
        tri(mat, (x,y,z), (x+r*math.cos(a),y,z+r*math.sin(a)), (x+r*math.cos(b),y,z+r*math.sin(b)))


# Keep the rest boxes for baking and sightline checks. At runtime the
# projectile sweep tests these panels in their current pose.
target_boxes = set()


def stand(x, distance, steel, index):
    # The visible face and its physical box both start exactly at the posted distance.
    with at(x, -1-distance, 0, 180):
        half = .58 if steel else .35
        block('base', (-half-.24,-.39,-.64), (half+.24,.55,-.24), .038)
        for side in (-1, 1):
            u = side*half
            cbox('iron', (u-.082,-.36,-.24), (u+.082,.52,-.14), .008)
            post = 'iron' if steel else 'oak'
            cbox(post, (u-.042,.09,-.14), (u+.042,.18,2.13), .006, along=(0,0,1))
            BOX((u-.042,.09,-.14), (u+.042,.18,2.13))
            beam('steel', (u,.14,.42), (u,.49,-.13), .044,.048,.004)
            cbox('steel', (u-.053,.079,-.14), (u+.053,.19,.075), .008)
            for h in (-.08,.025):
                tube('chrome', (u,.08,h), (u,.064,h), .016, seg=6)
        # A bolted tie between the feet carries the range plate.
        box('iron',(-half-.026,-.026,.218),(half+.026,.106,.346))
        for side in (-1,1):
            tube('chrome',(.444*side,-.081,.31),(.444*side,-.026,.31),.019,seg=6)
        badge('%d M' % distance, 0, -.076, .28, .99, .42, .28)
        box('amber', (-.49,-.079,.066), (.49,-.075,.105))
        if steel:
            cbox('iron', (-.685,.035,2.035), (.685,.2,2.16), .012)
            BOX((-.685,.035,2.035), (.685,.2,2.16))
            with zone('sling_%d' % index):
                for u in (-.21,.21):
                    tube('chrome',(u,.04,1.56),(u,.04,2.045),.024)
                    for k in range(6):
                        with at(u,.04,1.706+k*.055,90*(k%2)):
                            rope('steel',[(.023*math.cos(TAU*i/16),0,.039*math.sin(TAU*i/16))
                                          for i in range(17)],.006,6)
            target_boxes.add(len(BOXES))
            with zone('face_%d' % index):
                block('steel', (-.29,0,.98),(.29,.06,1.68),.018)
                box('orange',(-.272,-.002,1),(.272,0,1.66))
                disk('ivory',0,-.004,1.32,.204,64)
                disk('ink',0,-.006,1.32,.116,48)
                for u in (-.21,.21):
                    tube('iron',(u,-.003,1.60),(u,-.03,1.60),.035,seg=6)
                # Thin scuffs along the paint edges leave the scoring circles clean.
                for j in range(19):
                    u = (-1 if j%2 else 1)*rng.uniform(.268,.272)
                    v = rng.uniform(1.02,1.63)
                    h = rng.uniform(.002,.013)
                    tri('steel',(u,-.003,v-h),(u+.004,-.003,v+h),(u-.006,-.003,v+h*.3))
        else:
            target_boxes.add(len(BOXES))
            with zone('face_%d' % index):
                block('oak', (-.42,0,.84), (.42,.09,2.06), .006)
                box('paper', (-.385,-.003,.872), (.385,0,2.025))
                # Printed octagonal scoring zones and a separate upper tab on a kraft-faced backer.
                octagon = [(-.285,-.28),(-.21,-.4),(.21,-.4),(.285,-.28),(.285,.205),(.124,.32),(-.124,.32),(-.285,.205)]
                for j, scale in enumerate((1,.81,.795,.52,.503,.26,.24)):
                    y = -.004-j*.0006
                    for a,b in zip(octagon,octagon[1:]+octagon[:1]):
                        tri('ink' if j%2==0 else 'paper', (0,y,1.43),
                            (a[0]*scale,y,1.43+a[1]*scale),(b[0]*scale,y,1.43+b[1]*scale))
                box('ink',(-.114,-.006,1.738),(.114,-.003,1.938))
                label('A',0,-.009,1.414,.08)
                label('GE   /   %03d' % distance,-.21,-.006,.946,.059,'ink')
            with zone('d45_card'):
                for u in (-.31,.31):
                    cbox('steel',(u-.04,-.028,1.97),(u+.04,.03,2.066),.006)
                    tube('chrome',(u,-.041,2),(u,-.02,2),.013,seg=8)
                # Preserve the sequence for the rest of the site after removing painted bullet holes.
                for _ in range(rng.randint(3,8)):
                    rng.random()
                    rng.random()


def sand_courses():
    # Irregular fabric courses against the retaining toe. Sagging corners and pinched seams.
    for j in range(3):
        length=31-j
        for i in range(length):
            x=-25.5+.45*j+i*.9
            y=-104.99+rng.uniform(-.041,.041)
            z=-.49+j*.266
            mat=rng.choice(('hessian','hessian','burlap'))
            phase=rng.random()*TAU
            rings=[]
            for height,scale in ((-.056,.79),(.012,.947),(.124,1),(.216,.954),(.271,.795)):
                ring=[]
                for k in range(16):
                    a=TAU*k/16
                    def corner(t): return math.copysign(abs(t)**.49,t)
                    u,v=corner(math.cos(a)),corner(math.sin(a))
                    ring.append((x+.459*scale*u,y+.308*scale*v,
                                 z+height+.021*math.cos(3*a+phase)-.026*abs(u*v)))
                rings.append(ring)
            for k in range(16):
                a=(k+1)%16
                for lo,hi in zip(rings,rings[1:]): quad(mat,lo[k],lo[a],hi[a],hi[k])
                tri(mat,rings[-1][k],rings[-1][a],(x,y,z+.314))
                tri(mat,rings[0][a],rings[0][k],(x,y,z-.076))
            with zone('d40_seams'):
                rope('tan',rings[2][8:]+[rings[2][0]],.009,5)
    BOX((-25.93,-105.34,-.6),(1.96,-104.69,.303))


def signage():
    # Enamel safety notices on the ends of the firing line and tall check-in marker.
    for u in (-25.1,.83):
        with at(u,3.98,0,180):
            cbox('ink',(-.46,-.08,.87),(.46,0,2.18),.018)
            box('orange',(-.438,-.085,1.94),(.438,-.08,2.16))
            label('RANGE',0,-.091,2.04,.148)
            label('EYE + EAR',0,-.086,1.79,.138)
            label('PROTECTION',0,-.086,1.62,.115)
            label('REQUIRED',0,-.086,1.46,.125)
            # Pictogram of hearing protection.
            rope('amber',[(.195*math.cos(k*math.pi/14),-.098,1.107+.204*math.sin(k*math.pi/14)) for k in range(15)],.019,7)
            for s in (-1,1):
                cbox('amber',(s*.17-.041,-.122,1.016),(s*.17+.041,-.089,1.192),.013)
    # Downpipes and slotted drains at each building.
    for x in (-24.96,1.04,4.43,25.61):
        y,h=(4.61,3.92) if x<2 else (7.68,4.245)
        tube('steel',(x,y,.11),(x,y,h),.081,seg=16)
        for z in (.22,1.35,2.69,h-.17):
            tube('iron',(x,y,z),(x,y,z+.065),.098,seg=16)
        BOX((x-.08,y-.08,.018),(x+.08,y+.08,h))
        box('steel',(x-.4,y-.18,.018),(x+.4,y+.19,.027))
        for i in range(14):
            a=x-.371+i*.055
            box('rubber',(a,y-.142,.027),(a+.03,y+.155,.03))
    for x,_,_ in lanes:
        # Underside of the canopy above the range. Cable tray, strip housing and two fixings.
        with zone('d55_wiring'):
            for s in (-1,1):
                tube('iron',(x+1.26*s,-1.06,3.41),(x+1.26*s,-1.06,3.56),.052)
            rope('rubber',[(x+1.5,-1.07,3.53),(x+1.58,-1.07,3.65),(x+1.87,-1.07,3.65)],.026)
    # Small framed club honours on the two end walls and a brass rail.
    for x,angle in ((4.52,90),(25.47,-90)):
        with at(x,1.31,0,angle):
            for i,year in enumerate((1984,1998,2012)):
                u=-2.18+i*2.18
                cbox('ink',(u-.846,-.039,1.24),(u+.846,.03,3.251),.035)
                box('paper',(u-.762,-.042,1.32),(u+.762,-.038,3.164))
                box('olive',(u-.72,-.045,1.36),(u+.72,-.042,3.12))
                label('GULL\'S EYE',u,-.049,2.86,.228)
                disk('brass',u,-.051,2.287,.346,32)
                disk('ink',u,-.053,2.287,.29,32)
                label('GE',u,-.057,2.28,.302,'amber')
                label(str(year),u,-.054,1.716,.329)
            tube('brass',(-4.39,-.15,.88),(4.39,-.15,.88),.045)
            for k in range(-4,5): tube('iron',(k,-.15,.88),(k,.05,.88),.028)


def field():
    for i,(x,card,steel) in enumerate(lanes):
        stand(x,card,False,2*i)
        stand(x+1.18,steel,True,2*i+1)
    # Weathered side walls run back into the real hillside. Recessed supports and timber facings.
    for side,x in ((1,-26),(-1,2)):
        solid('stone',(x-.21,-105,-.86),(x+.21,-3.65,2.68))
        box('base',(x-.24,-105,2.68),(x+.24,-3.65,2.80))
        for j in range(26):
            y = -4-j*4
            cbox('iron',(x-.29,y-.105,-.57),(x+.29,y+.105,2.93),.012)
            box('steel',(x-.32,y-.128,2.9),(x+.32,y+.128,2.98))
            for h in (-.1,.78,1.66,2.54):
                a = x+side*.225
                if j<25:
                    box('oak',(a-.022,y-3.89,h),(a+.022,y-.11,h+.16),along=(0,1,0))
        for distance in (10,15,25,40,50,75,100):
            # Blades perpendicular to the wall, readable from the bays.
            with at(x+side*.65,-1-distance,0,180):
                badge('%d' % distance,0,0,2.15,.84,.59,.395,'orange')
                box('ink',(-.43,.05,1.81),(.43,.11,2.5))
    for j in range(12):
        # A low retaining toe. The exposed ground itself rises ~16 m behind it.
        x = -26+j*2.35
        for k in range(4):
            box('oak',(x,-105.9,-.6+k*.225),(x+2.335,-105.5,-.385+k*.225),along=(1,0,0))
        box('iron',(x,-105.96,-.57),(x+.125,-105.44,.44))
    BOX((-26,-105.9,-.6),(2,-105.5,.30))
    # A gravel strip and timber edging under the lane fronts bridge the drop to bare ground.
    solid('base',(-25.9,-4.55,-.74),(1.9,-4,0))
    for j in range(7):
        x=-24+j*4
        box('stone',(x-.09,-103,-.58),(x+.09,-4.5,-.34))
        for d in (10,15,25,40,50,75,100):
            box('amber',(x-.105,-1.45-d,-.34),(x+.105,-.55-d,-.326))


def roof(x0, x1, y0, y1, h):
    # Low pitched standing seam roof, soffit, beams, gutters and end flashing.
    block('iron',(x0,y0,h),(x1,y1,h+.20),.025)
    mid = (y0+y1)/2
    for y,dy in ((y0,1),(y1,-1)):
        quad2('zinc',(x0,y,h+.2),(x1,y,h+.2),(x1,mid,h+.63),(x0,mid,h+.63))
        count = round((x1-x0)/.59)
        for i in range(count+1):
            x = x0+i*(x1-x0)/count
            beam('steel',(x,y,h+.213),(x,mid,h+.65),.038,.052,0)
        tube('iron',(x0,y,h+.16),(x1,y,h+.16),.084,seg=16)
        box('amber',(x0,y-.045,h-.03),(x1,y+.045,h+.033))
        for x in (x0,x1):
            tri2('iron',(x,y,h+.2),(x,mid,h+.2),(x,mid,h+.63))
    tube('iron',(x0,mid,h+.63),(x1,mid,h+.63),.099,seg=16)
    for i in range(int((y1-y0)/.24)):
        y = y0+i*.24
        box('oak',(x0,y,h-.05),(x1,y+.218,h),along=(1,0,0))
    shelters.append((x0,y0,x1,y1,h+.2))


def stanchion(x,y,h):
    block('iron',(x-.115,y-.115,0),(x+.115,y+.115,h))
    cbox('base',(x-.215,y-.215,0),(x+.215,y+.215,.26),.023)
    for z in (.27,h-.45):
        cbox('steel',(x-.138,y-.138,z),(x+.138,y+.138,z+.09),.008)
    for s in (-1,1):
        for t in (-1,1):
            tube('chrome',(x+.16*s,y+.16*t,.26),(x+.16*s,y+.16*t,.294),.025,seg=6)


def line_house():
    roof(-25.2,1.2,-4.23,4.78,3.8)
    for x in range(-24,1,4):
        for y in (-3.38,3.95):
            stanchion(x,y,3.8)
            beam('steel',(x,y,2.77),(x,y-math.copysign(.94,y),3.7),.135,.145)
        cbox('iron',(x-.1,-4.14,3.51),(x+.1,4.72,3.76),.008)
        # Recessed sound lining inside a metal channel frame. Clear centre aisle behind it.
        block('iron',(x-.092,-3.3,.04),(x+.092,.78,2.53))
        for s in (-1,1):
            u = x+s*.113
            for j in range(4):
                y = -3.2+j*.987
                cbox('lining',(u-.021,y,.265),(u+.021,y+.95,2.4),.012)
                for k in range(5):
                    a = y+.1+k*.18
                    box('rubber',(u-.024,a,.39),(u+.024,a+.035,2.28))
        box('orange',(x-.098,.782,.27),(x+.098,.806,2.42))
    solid('iron',(-24.6,3.94,2.66),(.6,4.09,3.82))
    for j,(x,card,steel) in enumerate(lanes):
        n = '%02d' % (6-j)
        with at(x,4.1,0,180):
            cbox('amber',(-1.83,-.045,2.756),(-.78,0,3.703),.024)
            label(n,-1.30,-.05,3.23,.67,'ink')
            label('LANE   /   %d M' % card,.31,-.03,3.38,.282,'sign')
            label('STEEL    %d M' % steel,.31,-.03,3.0,.205,'amber')
            for z,m in ((3.45,'red'),(3.045,'green')):
                tube('rubber',(1.58,-.026,z),(1.58,-.13,z),.139,seg=20)
                tube(m,(1.58,-.13,z),(1.58,-.175,z),.097,seg=20)
        with at(x,0,0,180):
            # Central open standing space, shelf ahead of the visitors, padded edges.
            block('oak',(-1.78,1.98,.93),(1.78,2.78,1.026),.019)
            block('iron',(-1.73,2.54,.08),(1.73,2.75,.93))
            box('rubber',(-1.73,1.98,1.026),(1.73,2.69,1.045))
            box('amber',(-1.77,1.966,.951),(1.77,1.98,.98))
            for u in (-1.43,1.43):
                box('steel',(u-.07,2.03,0),(u+.07,2.17,.958))
                beam('steel',(u,2.08,.46),(u,2.62,.92),.08,.08)
            cbox('rubber',(-1.33,-.43,.004),(1.33,1.93,.031),.009)
            for k in range(14):
                a = -.36+k*.163
                box('lining',(-1.24,a,.031),(1.24,a+.024,.035))
            box('amber',(-1.83,-.6,.005),(1.83,-.52,.012))
            box('iron',(-1.63,.98,3.43),(1.63,1.19,3.55))
            for u in (-1.52,1.52):
                box('steel',(u,.998,3.55),(u+.035,1.16,3.8))
            box('light',(-1.55,1.0,3.407),(1.55,1.158,3.431))
            # Cases with catches, ribbed lids, small kit boxes, and a set of ear defenders.
            with zone('d55_kit'):
                u = -1.13 if j%2 else 1.13
                cbox('rubber',(u-.37,2.1,1.046),(u+.37,2.55,1.228),.032)
                cbox('olive',(u-.38,2.09,1.21),(u+.38,2.56,1.283),.018)
                for v in (-.24,.24):
                    cbox('chrome',(u+v-.036,2.077,1.164),(u+v+.036,2.102,1.247),.004)
                for k in range(7):
                    q=u-.3+k*.094
                    cbox('olive',(q,2.123,1.282),(q+.033,2.53,1.303),.004)
                for k in range(3):
                    a=-u-.24+.168*k
                    box('paper',(a,2.43,1.046),(a+.15,2.53,1.137))
                    box('red',(a,2.427,1.094),(a+.15,2.43,1.132))
                for v in (-.087,.087):
                    tube('orange',(-u+v-.026,2.202,1.123),(-u+v+.026,2.202,1.123),.077,seg=16)
                    tube('rubber',(-u+v-.032,2.202,1.123),(-u+v+.032,2.202,1.123),.054,seg=16)
                rope('iron',[(-u+.111*math.cos(k*math.pi/10),2.202,1.123+.157*math.sin(k*math.pi/10)) for k in range(11)],.014)
            bay_details(u,card in (25,50,100))
        LIGHT((x,-1.2,3.21))
    # Sound barrier between the last bay and the terrace.
    solid('stone',(1.52,-4.36,-.71),(1.98,4.23,3.28))
    for j in range(30):
        y=-4+j*.276
        box('wood',(1.98,y,0),(2.063,y+.23,3.26),along=(0,0,1))
    box('iron',(1.44,-4.43,3.28),(2.13,4.30,3.39))
    # Back aisle cabinets and a warning panel facing arrivals.
    for x in (-25.1,.83):
        with at(x,3.92,0,180):
            block('olive',(-.48,0,0),(.48,.56,2.25),.027)
            for j in range(3):
                for v in (-.225,.225):
                    z=.15+j*.69
                    cbox('steel',(v-.21,-.022,z),(v+.21,.002,z+.65),.007)
                    box('ink',(v+.1,-.04,z+.26),(v+.16,-.022,z+.39))
                    for k in range(3): box('iron',(v-.13,-.028,z+.1+.04*k),(v+.13,-.023,z+.117+.04*k))


def cafe():
    # Open frontage toward the forecourt, masonry at the rear and toward the range.
    roof(3.65,26.67,-4.63,7.88,4.14)
    block('stone',(4,-4.34,-.6),(26,-4.02,4.15))
    block('stone',(4,-4.05,-.6),(4.32,6.65,4.13))
    block('stone',(25.72,-4.05,-.6),(26,6.65,4.13))
    box('deck',(4.3,-4,.001),(25.73,6.65,.018))
    for x in (4.28,10,20,25.72):
        stanchion(x,6.68,4.13)
    for x in (4.35,25.54):
        for j in range(34):
            y=-3.9+j*.31
            box('wood',(x,y,.04),(x+.10,y+.255,3.8),along=(0,0,1))
    with at(15,6.89,0,180):
        block('ink',(-11.12,-.14,3.04),(11.12,.15,4.15))
        label('THE  CLUBHOUSE',0,-.148,3.61,.94,'sign')
        for u in (-7.81,7.81):
            box('amber',(u-2.42,-.157,3.562),(u+2.42,-.14,3.627))
        for u in (-10.75,10.75):
            for j in range(3):
                box('oak',(u-.065+j*.155,-.34,.04),(u+.034+j*.155,-.12,3.04))
    # Counter, broad stone top and a recessed foot rail on brass stand-offs.
    block('wood',(8,-1.19,.02),(22,-.27,1.05),.036)
    block('quartz',(7.85,-1.32,1.05),(22.15,-.13,1.15),.026)
    for i in range(79):
        x=8.065+i*.177
        box('oak',(x,-.27,.13),(x+.08,-.213,1.05))
    tube('brass',(8,-.028,.23),(22,-.028,.23),.038,seg=14)
    for x in range(8,23,2): tube('brass',(x,-.27,.23),(x,-.028,.23),.027)
    box('light',(8,-.21,1.018),(22,-.19,1.05))
    # Drinks shelves, blackboard menu and service counter.
    block('oak',(6.2,-4,.018),(23.8,-3.35,1.04))
    with at(15,-3.97,0,180):
        cbox('ink',(-3.29,-.095,1.21),(3.29,0,3.69),.018)
        label('GULL\'S EYE    /    COFFEE BAR',0,-.1,3.29,.403,'amber')
        for col,items in ((-1.54,('ESPRESSO    2.50','FLAT WHITE    3.40','ICED TEA    3.00')),
                          (1.54,('CLUB TOAST    6.50','SOUP    4.00','APPLE PIE    4.50'))):
            for row,body in enumerate(items): label(body,col,-.102,2.77-row*.49,.248)
        for x in (-6.14,6.14):
            box('wood',(x-2.52,-.046,1.055),(x+2.52,.01,3.68))
            for u in (-2.47,0,2.47):
                box('iron',(x+u-.047,-.36,1.04),(x+u+.047,0,3.76))
            for j in range(3):
                z=1.5+j*.7
                box('oak',(x-2.52,-.427,z-.06),(x+2.52,0,z))
                box('light',(x-2.47,-.338,z-.081),(x+2.47,-.315,z-.059))
                with zone('d48_bar'):
                    for k in range(11):
                        u=x-2.12+.429*k
                        if k==5 or rng.random()<.14: continue
                        h=rng.uniform(.28,.398)
                        lathe(rng.choice(('green','brass','amber','ivory')), (u,-.207,z),
                              [(.074,0),(.077,.024),(.077,h*.63),(.033,h*.78),(.033,h),(.039,h+.018)],seg=10)
                        tube('paper',(u,-.207,z+.055),(u,-.207,z+.153),.079,seg=10)
    # Espresso machine and stocked service display.
    with zone('d55_counter'):
        cbox('steel',(18.5,-1.13,1.155),(19.95,-.37,1.79),.055)
        box('rubber',(18.57,-.38,1.225),(19.88,-.36,1.56))
        for k in range(3):
            x=18.8+k*.417
            tube('chrome',(x,-.34,1.47),(x,-.34,1.582),.068)
            tube('iron',(x,-.34,1.49),(x+.132,-.197,1.49),.022)
            tube('ivory',(x,-.32,1.224),(x,-.32,1.36),.065,.09,seg=16)
        for x in (9.1,13.2,21.14):
            cbox('iron',(x-.205,-.7,1.15),(x+.205,-.438,1.207),.013)
            cbox('ink',(x-.188,-.601,1.206),(x+.188,-.529,1.451),.014)
            box('glass',(x-.166,-.53,1.229),(x+.166,-.524,1.433))
    for x in (7.4,12.43,17.57,22.6):
        y=3.37
        tube('iron',(x,y,.018),(x,y,.091),.47,seg=24)
        tube('steel',(x,y,.091),(x,y,.744),.091,seg=18)
        tube('oak',(x,y,.744),(x,y,.82),.79,seg=36)
        BOX((x-.61,y-.61,.018),(x+.61,y+.61,.82))
        for s in (-1,1):
            u=x+s*1.14
            seats.append((u,y,-s*math.pi/2))
            with at(u,y,0,-90*s):
                cbox('olive',(-.327,-.295,.408),(.327,.295,.496),.038)
                for k in (-1,1):
                    for j in (-1,1):
                        beam('iron',(.287*k,.245*j,.018),(.25*k,.19*j,.426),.044,.044,.004)
                    beam('iron',(.246*k,.226,.414),(.246*k,.324,.942),.04,.04,.004)
                for k in range(3):
                    cbox('oak',(-.321,.27+.022*k,.64+k*.1),(.321,.311+.022*k,.725+k*.1),.012)
            with zone('d40_cups'):
                a=x+s*.48
                tube('ivory',(a,y,.82),(a,y,.841),.154,seg=20)
                tube('paper',(a,y,.842),(a,y,1.008),.076,.105,seg=20)
                tube('coffee',(a,y,1.008),(a,y,1.011),.095,seg=20)
                rope('ivory',[(a,y+.081+.058*math.sin(t*math.pi/8),.93+.055*math.cos(t*math.pi/8)) for t in range(9)],.012)
        for a,b in ((x,y),(x,-.7)):
            tube('iron',(a,b,3.04),(a,b,4.14),.018)
            tube('brass',(a,b,2.91),(a,b,3.16),.31,.102,seg=18)
            tube('light',(a,b,2.9),(a,b,2.912),.264,seg=18)
            LIGHT((a,b,2.73))
    for x in (5.0,9.94,20.06,25):
        bed(x,6.39,.66,.42)


def bed(x,y,w,d):
    block('base',(x-w,y-d,0),(x+w,y+d,.49),.044)
    cbox('soil',(x-w+.12,y-d+.12,.49),(x+w-.12,y+d-.12,.51),.008)
    for s in (-1,1):
        a=y+s*(d-.065)
        box('quartz',(x-w,a-.065,.49),(x+w,a+.065,.55))
    beds.append((x,y,w,d))


def arrivals():
    # Only the motor court and apron are paved. In the field the game's soil and its relief show through.
    box('pavement',(-28,-4.38,-.88),(28,26,0))
    box('tile',(-27.9,-4.34,0),(27.9,8.35,.007))
    for x in (-27.73,27.73):
        block('base',(x-.19,-4.37,0),(x+.19,25.95,.208))
    # Two banks across a central entry, with a full-width circulation aisle and a clear walk.
    for side in (-1,1):
        for j in range(8):
            x=side*(4.42+j*3.13)
            box('ivory',(x-.058,18.86,.003),(x+.058,24.94,.014))
            if j<7:
                u=x+side*1.565
                bays.append(u)
                block('base',(u-1.06,23.93,.01),(u+1.06,24.19,.143),.03)
                for t in (-1,1):
                    a=u+t*.715
                    box('amber',(a-.21,23.925,.063),(a+.21,23.943,.116))
        x=side*15.37
        box('ivory',(x-10.95,24.94,.003),(x+10.95,25.05,.014))
        block('stone',(x-11.45,25.52,0),(x+11.45,25.88,.21))
        for u in (side*4.04,side*26.61):
            tube('iron',(u,19.58,0),(u,19.58,.85),.116,seg=14)
            tube('amber',(u,19.58,.62),(u,19.58,.742),.12,seg=14)
            BOX((u-.11,19.47,0),(u+.11,19.69,.85))
        # Asphalt arrows along the circulation aisle.
        u=side*13
        box('ivory',(u-1,14.334,.004),(u+1,14.588,.013))
        tri2('ivory',(u+side,13.85,.013),(u+side,15.07,.013),(u+2.19*side,14.46,.013))
        for j in range(4):
            u=side*((5.24,10.06,20.06,24.76)[j] if side==1 else 5.2+5.73*j)
            bed(u,9.23,1.36 if side==1 else 1.76,.8)
        bed(side*26.59,14.1,.78,3.53)
    for i in range(13):
        y=8.31+.821*i
        box('ivory',(-1.7,y,.003),(1.7,y+.396,.018))
    for u in (-2.33,2.33):
        tube('steel',(u,9,0),(u,9,1.08),.112,seg=14)
        tube('amber',(u,9,.85),(u,9,.968),.119,seg=14)
        BOX((u-.11,8.89,0),(u+.11,9.11,1.08))
    # The roadside monument stands behind the wheel stops and outside the driveway.
    with at(-14.18,25.45,0,180):
        for u in (-7.22,7.22):
            block('stone',(u-.31,-.54,0),(u+.31,.54,4.79),.033)
        block('ink',(-7,-.29,1.26),(7,.29,4.54),.055)
        label("GULL'S  EYE",0,-.297,3.45,1.33,'sign')
        label('RIFLE  RANGE    /    09:00 - 18:00',0,-.298,2.14,.587,'amber')
        box('amber',(-7,-.325,1.29),(7,-.29,1.43))
    for x,y in ((-26.9,21.6),(26.9,21.6),(-25.73,9.16),(25.73,9.16)):
        tube('iron',(x,y,0),(x,y,5.84),.122,.086,seg=16)
        BOX((x-.115,y-.115,0),(x+.115,y+.115,5.84))
        cbox('steel',(x-.29,y-1.02,5.78),(x+.29,y+.56,5.94),.034)
        box('light',(x-.24,y-.95,5.743),(x+.24,y-.18,5.78))
        LIGHT((x,y-.55,5.61))


arrivals()
line_house()
issue_counter()
cafe()
field()
signage()
# At this distance the timber behind the bags already covers the strip.
with zone('d320_backstop'):
    sand_courses()
print('Gallery:',write_mesh(str(out/'gallery.mesh')), 'triangles',len(BOXES),'boxes')
with (out/'gallery.col').open('w',newline='\n') as f:
    f.write('nograss -28 -26 28 4.38\npad -28 -26 28 4.38 0 0\n')
    f.write('mown -26 4.38 2 105.5\n')
    for i,(x,y,z,a,b,c) in enumerate(BOXES):
        tag = ' target' if i in target_boxes else ''
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f%s\n'%(x,z,-b,a,c,-y,tag))
    for x,y,a,b,h in shelters:
        f.write('shelter %.3f %.3f %.3f %.3f %.3f\n'%(x,-b,a,-y,h))
    for x,y,z,_ in LIGHTS:
        if y>8:
            f.write('light %.2f %.2f %.2f\n'%(x,z,-y))
        else:
            f.write('lightin %.2f %.2f %.2f .44\n'%(x,z,-y))
    # Skylight entering the open storefront, plus indirect light under the two deep eaves.
    for x in (7.4,12.43,17.57,22.6):
        f.write('lightin %.2f 3.19 -6.99 .45 spot 0 -.49 1 43 79 sky\n'%x)
        f.write('lightin %.2f 3.36 1.31 .34 spot 0 -.5 1 34 71 wash\n'%x)
    for x,_,_ in lanes:
        f.write('lightin %d 2.95 -3.64 .43 spot 0 -.54 1 39 73 sky\n'%x)
    f.write('lightin -2 1.84 -3.27 .30 spot 0 -.94 -.34 49 76 wash\n')
    for x in bays: f.write('bay %.3f 0 -21.65 3.14159 0\n'%x)
    for x,y,w,d in beds:
        if w>1 and abs(x)>19:
            f.write('plant tree %.2f .51 %.2f 3.24 out\n'%(x,-y))
        for s in (-1,1):
            u,v = (x+s*(w-.42),y) if w>d else (x,y+s*(d-.48))
            f.write('pot boxball %.3f .51 %.3f %.3f out\n'%(u,-v,min(.447,w*.46)))
            for j in range(3):
                f.write('plant grass %.3f .51 %.3f .51 out\n'%(x+(j-1)*.52*w,-y+s*.52*d))
with (out/'gallery.nav').open('w',newline='\n') as f:
    # Front of the benches to behind the bank, with room outside both side walls.
    f.write('no_walk -27.1 1.9 3.1 107\n')
    for name,x,z in [('west',-18,-6),('centre',-10,-6),('east',-2,-6),('door',1,-7),
                     ('walk',7.4,-7.65),('cafe',15,-7.65),('aisle',15,-4.98),('bar',15,-1.3)]:
        f.write('node %s %g 0 %g\n'%(name,x,z))
    for a,b in zip('west centre east door walk cafe aisle'.split(),'centre east door walk cafe aisle bar'.split()):
        f.write('link %s %s\n'%(a,b))
    # Keep the 10, 25 and 100 metre lanes available to a visiting player.
    for x,card,_ in lanes:
        if card in (15,40,50):
            f.write('spot gallery %d 0 1 3.14159\n'%x)
    f.write('spot waiter 15 .018 2.26 0\n')
    for x,y,yaw in seats: f.write('seat chair %.3f .496 %.3f %.5f\n'%(x,-y,yaw))

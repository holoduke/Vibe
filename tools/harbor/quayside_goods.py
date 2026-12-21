# Loaded by make_quayside.py in the shop's frame. Customers look along +Y.
# Keep the large silhouettes in the main mesh, the contents in the close stream.
def valance(cloth,x):
    def edge(j):
        return (x+.1*j,-3.3,2.994-.108*math.sin(math.pi*j/6))
    for j in range(6):
        a,b=edge(j),edge(j+1)
        quad2(cloth,a,b,(b[0],b[1],3.18),(a[0],a[1],3.18))
        quad2('ivory',a,b,(b[0],b[1],b[2]-.022),(a[0],a[1],a[2]-.022))


def parasol(cloth):
    tube('walnut',(0,0,.855),(0,0,3.01),.044,.034)
    for h in (.86,2.1,2.93):
        tube('brass',(0,0,h),(0,0,h+.075),.066)
    ball('brass',(0,0,3.06),.078)
    def spoke(i,r,z):
        a=TAU*i/10
        return (r*math.cos(a),r*math.sin(a),z)
    for j in range(10):
        m=cloth if j%2 else 'ivory'
        a,b=[spoke(k,.79,2.62) for k in (j,j+1)]
        u,v=[spoke(k,1.8,2.38) for k in (j,j+1)]
        mid=tuple((p+q)/2 for p,q in zip(u,v))
        tri2(m,(0,0,2.99),a,b)
        quad2(m,a,u,v,b)
        for p,q,dp,dq in ((u,mid,.10,.19),(mid,v,.19,.10)):
            quad2(m,p,q,(q[0],q[1],q[2]-dq),(p[0],p[1],p[2]-dp))
        tube('walnut',(0,0,2.14),a,.017,seg=6,caps=False)
        tube('ivory',a,u,.013,seg=5,caps=False)


def inside_table(m,offset):
    tube('brass',(0,0,.02),(0,0,.8),.095,seg=16)
    tube('deck',(0,0,.76),(0,0,.84),.87,seg=32)
    BOX((-.65,-.65,0),(.65,.65,.84))
    tube('green',(0,0,.84),(0,0,1.14),.069,.032,seg=14)
    for s in (-1,1):
        a=offset*s
        tube('ivory',(.55*s,0,.84),(.55*s,0,.871),.22,seg=24)
        tube('brass',(.44*s,.3,.84),(.44*s,.3,.99),.064)
        cbox(m,(a-.32,-.33,.38),(a+.32,.33,.49))
        cbox(m,(a+.28*s-.06,-.33,.45),(a+.28*s+.06,.33,1.03))
        BOX((a-.26,-.28,0),(a+.26,.28,.83))
        for u in (-.24,.24):
            for v in (-.24,.24): tube('walnut',(a+u,v,0),(a+u,v,.4),.038)


def counter_face(m):
    for z in (.12,.93):
        box('brass',(-4.76,-2.841,z),(4.76,-2.8,z+.035))
    for j in range(9):
        x=(j-4)*1.045
        box(m,(x-.497,-2.828,.18),(x+.497,-2.8,.91))
        for k in range(6):
            a=x-.45+k*.159
            box('deck',(a,-2.847,.21),(a+.10,-2.828,.88))
    for x in (-4.65,-2.45,0,2.45,4.65):
        tube('brass',(x,-2.82,.20),(x,-2.987,.20),.025,seg=8)
    tube('brass',(-4.71,-2.985,.20),(4.71,-2.985,.20),.036)


def stand(cart):
    BOX((-1.79,-.67,0),(1.79,.67,1.1))
    box('walnut',(-1.75,-.53,.27),(1.75,.53,.78))
    for x in (-1.6,1.6):
        for y in (-.46,.46):
            box('walnut',(x-.053,y-.053,0),(x+.053,y+.053,.32))
    for s in (-1,1):
        for j in range(4):
            h=.28+.129*j
            box('deck',(-1.73,.576*s-.023,h),(1.73,.576*s+.023,h+.109))
        for x in (-1.68,0,1.68):
            box('green',(x-.07,.618*s-.02,.27),(x+.07,.618*s+.02,.78))
    if cart:
        # A lamp over the front lip lights the price cards as well as the fruit.
        # Its curved arm is fixed to the back of the cart, clear of the aisle.
        tube('iron',(0,.63,.38),(0,.63,2.25),.031)
        for z in (.72,1.31,2.18):
            tube('brass',(0,.63,z),(0,.63,z+.066),.048)
        arch=[(0,.63,2.22),(0,.61,2.36),(0,.51,2.46),(0,.35,2.49),
              (0,-.7,2.49),(0,-.81,2.46),(0,-.88,2.39),(0,-.88,2.31)]
        rope('brass',arch,.026,seg=9)
        tube('brass',(0,.63,1.83),(0,.05,2.49),.016,seg=8)
        lathe('green',(0,-.88,2.24),[(.195,0),(.128,.067),(.042,.109)],seg=20,cap0=False)
        tube('brass',(0,-.88,2.23),(0,-.88,2.25),.195,seg=20,caps=False)
        ball('light',(0,-.88,2.215),.078,seg=12)
        LIGHT((0,-.88,2.12),2)
        for x in (-1.28,1.28):
            for y in (-.655,.655):
                def rim(j):
                    a=j*TAU/14
                    return (x+.31*math.sin(a),y,.338+.31*math.cos(a))
                for j in range(14):
                    tube('iron',rim(j),rim(j+1),.029,seg=6,caps=False)
                    if j%2: tube('walnut',(x,y,.338),rim(j),.022,seg=5,caps=False)
                tube('brass',(x,y-.052,.338),(x,y+.052,.338),.082)
    else:
        box('green',(-1.71,-.51,0),(1.71,.51,.28))
    box('walnut',(-1.79,-.66,.77),(1.79,.66,.82))
    # Two terraces of shallow slatted bins.
    box('walnut',(-1.76,.01,.82),(1.76,.61,.99))
    for j in range(4):
        x=.886*(j-1.5)
        for row in (0,1):
            with at(x,.62*row-.31,.82+.17*row):
                crate(.424,.30,.15)


def crate(w,d,h):
    box('walnut',(-w,-d,.0),(w,d,.055))
    for y in (-d+.018,d-.018):
        box('deck',(-w,y-.018,h-.08),(w,y+.018,h))
    for s in (-1,1):
        box('deck',(s*(w-.016)-.016,-d,0),(s*(w-.016)+.016,d,h))
        for y in (-d+.056,d-.056):
            box('walnut',(s*(w-.06)-.031,y-.027,0),(s*(w-.06)+.031,y+.027,h+.013))


# Flat chalk lettering. Cache glyph triangles for matching price cards.
lettering={}
def chalk(text,x,y,z,size):
    if text not in lettering:
        data=bpy.data.curves.new('chalk','FONT')
        data.body=text
        data.align_x=data.align_y='CENTER'
        data.resolution_u=2
        obj=bpy.data.objects.new('card',data)
        bpy.context.collection.objects.link(obj)
        bpy.context.view_layer.update()
        mesh=obj.to_mesh()
        mesh.calc_loop_triangles()
        lettering[text]=[tuple(tuple(mesh.vertices[i].co) for i in t.vertices) for t in mesh.loop_triangles]
        obj.to_mesh_clear()
        bpy.data.objects.remove(obj,do_unlink=True)
        bpy.data.curves.remove(data)
    for t in lettering[text]:
        tri('ivory',*((x+u*size,y,z+v*size) for u,v,_ in t))


def placard(text,x,y,z,w,h,size):
    box('deck',(x-w/2,y,z-h/2),(x+w/2,y+.038,z+h/2))
    box('ink',(x-w/2+.022,y-.009,z-h/2+.022),(x+w/2-.022,y,z+h/2-.022))
    chalk(text,x,y-.014,z,size)


# Radius and height from the base to the stem. Share normals across the
# shoulders so even the small fruit can use only a few rings.
round_skin=((0,-1),(.72,-.71),(1,0),(.72,.71),(0,1))
skins={
    'red': ((0,-.8),(.65,-.74),(.94,-.22),(1,.32),(.68,.77),(.35,.85),(0,.68)),
    'pear': ((0,-.94),(.8,-.72),(.98,-.19),(.72,.42),(.48,1.08),(.30,1.27),(0,1.24)),
    'yellow': ((0,-1.16),(.51,-.89),(.86,-.48),(.94,.18),(.66,.79),(0,1.16)),
}
def rounded(m,c,size,profile=round_skin,seg=9,phase=0):
    rings=[]
    for j,(radius,z) in enumerate(profile):
        r0,z0=profile[max(0,j-1)]
        r1,z1=profile[min(len(profile)-1,j+1)]
        ring=[]
        for k in range(seg):
            a=TAU*k/seg+phase
            u,v=math.cos(a),math.sin(a)
            p=(c[0]+size[0]*radius*u,c[1]+size[1]*radius*v,c[2]+size[2]*z)
            n=((z1-z0)*u/size[0],(z1-z0)*v/size[1],(r0-r1)/size[2]) if radius else (0,0,z)
            ring.append((p,n))
        rings.append(ring)
    for lo,hi in zip(rings,rings[1:]):
        for k in range(seg):
            a,b,c1,d=lo[k-1],lo[k],hi[k],hi[k-1]
            quad(m,a[0],b[0],c1[0],d[0],n=(a[1],b[1],c1[1],d[1]))


def fruit(m,x,y,h,r,seed):
    profile=skins.get(m,round_skin)
    rounded(m,(x,y,h),(r,r,r),profile,phase=seed)
    if seed%3 and m not in ('red','pear'): return
    z=h+r*profile[-1][1]
    if m in ('red','pear'):
        tube('walnut',(x,y,z),(x+.09*r,y,z+.31*r),.006,.004,seg=4,caps=False)
    if seed%2: return
    u,v=math.cos(seed)*r,math.sin(seed)*r
    tip=(x+1.16*u,y+1.16*v,z+.37*r)
    for side in (-.26,.26):
        quad2('leaf',(x,y,z),(x+.58*u-side*v,y+.58*v+side*u,z+.42*r),tip,
              (x+.55*u,y+.55*v,z+.57*r))


def mound(m,h,seed):
    rng=random.Random(seed)
    for k in (0,1):
        for a in range(4-k):
            for b in range(3-k):
                x=(a-1.5+.5*k)*.18+rng.uniform(-.012,.012)
                y=(b-1+.5*k)*.164+rng.uniform(-.009,.009)
                fruit(m,x,y,h+.127*k+rng.uniform(-.012,.012),rng.uniform(.073,.092),rng.randrange(100))


def harvest(s,cart):
    kinds=[('apricot','Oranges  2.50'),('red','Apples  1.80'),('pear','Pears  2.20'),
           ('plum','Plums  3.40'),('yellow','Lemons  1.50'),('lime','Limes  2.75')]
    for j in range(4):
        x=.886*(j-1.5)
        n=j+(2 if s>0 else 0)+(3 if cart else 0)
        for row in (0,1):
            m,name=kinds[(n+row*2)%len(kinds)]
            with at(x,.62*row-.31,.82+.17*row):
                mound(m,.143,23*n+row)
            if not row: placard(name,x,-.695,.847,.75,.219,.102)


def bottle(m,x,y,h,k):
    a=.16+.016*(k%5)
    lathe(m,(x,y,h),[(.045,0),(.059,.017),(.059,a),(.026,a+.047),(.024,a+.15)],seg=12)
    tube('brass',(x,y,h+a+.13),(x,y,h+a+.162),.028,seg=8)
    # Match the bottle's radial tessellation and orientation to avoid seams in the label.
    lathe(('ivory','toast','red')[k%3],(x,y,h),[(.0605,.058),(.0605,.133)],12,False,False)
    tube('brass',(x,y-.061,h+.096),(x,y-.064,h+.096),.023,seg=10)
    tube('ink',(x,y-.064,h+.096),(x,y-.066,h+.096),.017,seg=10)


def bakery(k):
    crate(.49,.39,.163)
    for j in range(6):
        x=(j-2.5)*.136
        if k%2:
            for row in (-1,0,1):
                rounded('crust',(x,.21*row,.14),(.071,.098,.068))
                tube('toast',(x-.04,.21*row-.025,.194),(x+.04,.21*row+.025,.194),.011,seg=5)
        else:
            with at(x,.004,.237,4*math.sin(j+k)):
                XF.append(XF[-1] @ Matrix.Rotation(.31+.04*math.sin(k+j),4,'X'))
                rounded('crust',(0,0,0),(.072,.38,.081),
                        ((0,-1),(.71,-.86),(.93,-.5),(1,0),(.91,.55),(.68,.91),(0,1)),seg=16)
                for t in (-.21,-.07,.07,.21):
                    with at(0,t,.078*math.sqrt(1-(t/.38)**2),31):
                        rounded('toast',(0,0,0),(.046,.014,.008),seg=7)
                XF.pop()


def espresso():
    cbox('steel',(-.46,-.26,0),(.46,.22,.46),.04)
    cbox('red',(-.43,-.283,.04),(.43,-.259,.39),.02)
    chalk('M A R E',0,-.29,.21,.115)
    box('iron',(-.407,-.21,.46),(.407,.22,.488))
    for j in range(5):
        for k in range(2):
            x=(j-2)*.15
            lathe('ivory',(x,0,.488+.063*k),[(.043,0),(.064,.091),(.056,.091),(.038,.035)],seg=12)
            rope('ivory',[(x+dx,0,h+.063*k) for dx,h in ((.046,.508),(.088,.521),(.092,.551),(.052,.555))],.009)


def taps():
    cbox('steel',(-.43,-.21,0),(.43,.21,.04))
    for x in (-.32,.32):
        tube('brass',(x,0,.04),(x,0,.53),.046)
    tube('brass',(-.4,0,.5),(.4,0,.5),.055)
    for j,m in enumerate(('red','green','blue','red')):
        x=(j-1.5)*.178
        tube('steel',(x,0,.5),(x,.15,.4),.026)
        tube('walnut',(x,0,.54),(x,0,.68),.018,.032)
        tube(m,(x,0,.49),(x,-.073,.49),.068)
        tube('ivory',(x,-.074,.49),(x,-.076,.49),.049)


def catch_tray(k):
    box('steel',(-.515,-.38,0),(.515,.38,.12))
    box('ice',(-.5,-.36,.12),(.5,.36,.158))
    rng=random.Random(310+k)
    for j in range(45):
        p=(rng.uniform(-.48,.48),rng.uniform(-.33,.33),.153)
        ball('ice',p,rng.uniform(.025,.046),seg=5,rings=3)
    for j in range(4):
        with at((j-1.5)*.216,rng.uniform(-.041,.041),.199,(-19 if k%2 else 19)+rng.uniform(-4,4)):
            # Mackerel resting on one flank, with a bright belly and a forked tail.
            m='steel' if (j+k)%3 else 'blue'
            XF.append(XF[-1] @ Matrix.Rotation(-math.pi/2,4,'X'))
            rounded(m,(0,0,0),(.091,.069,.244),
                    ((0,-1),(.48,-.81),(.89,-.5),(1,-.28),(.78,.16),(.23,.71),(0,.89)),seg=12)
            XF.pop()
            rope('ivory',[(.028,-.197,.02),(.063,-.11,.041),(.074,-.068,.039),
                           (.051,.04,.034),(.018,.169,.009)],.014)
            for s in (-1,1):
                tri2('blue',(0,.154,0),(.079*s,.279,0),(0,.219,.014))
            tri2('blue',(-.071,-.081,.018),(-.109,.011,.016),(-.039,-.013,.048))
            rounded('brass',(0,-.169,.043),(.022,.022,.012))
            rounded('ink',(0,-.169,.054),(.013,.013,.008))
    for s in (-1,1):
        fruit('yellow',s*.384,-.282,.218,.069,k)


def scales():
    cbox('green',(-.2,-.18,0),(.2,.18,.086))
    tube('green',(0,0,.075),(0,0,.447),.108,.066)
    tube('brass',(0,0,.279),(0,-.172,.279),.197,seg=32)
    tube('ivory',(0,-.172,.279),(0,-.178,.279),.175,seg=32)
    for j in range(-5,6):
        u=math.sin(.495*j)
        v=math.cos(.495*j)
        tube('ink',(.146*u,-.18,.279+.146*v),(.167*u,-.18,.279+.167*v),.007,seg=4)
    tube('red',(0,-.19,.279),(.071,-.19,.39),.011,.004,seg=6)
    lathe('steel',(0,0,.457),[(.11,0),(.29,.089),(.292,.108),(.256,.108),(.119,.041)],seg=18)
    for j in range(4):
        fruit('apricot',.125*math.cos(1.57*j),.125*math.sin(1.57*j),.612,.084,j)


def counter_stock(i):
    # Keep the middle metre clear for the hand-off between shopper and clerk.
    specials=(('FRESH BREAD','COFFEE   2.50'),('TIDE  BAR','CITRUS   4.00'),
              ('DAY BOATS','FRESH FISH'),('LOCAL FRUIT','JUICE   3.50'))
    for side in (-1,1):
        placard(specials[i][int(side>0)],side*2.08,-2.889,.55,2.31,.539,.262)
    for k,x in enumerate((-3.64,-2.33,-1.02,1.02,2.33,3.64)):
        with at(x,-2.42,1.17):
            if i==0:
                if k==3: espresso()
                else: bakery(k)
            elif i==1 or (i==market and k==5):
                if k==2: taps()
                elif k==4:
                    crate(.442,.31,.16)
                    mound('lime',.16,18)
                else:
                    for j in range(6):
                        h=.15 if j%2 else 0
                        bx=(j-2.5)*.155
                        if h: box('walnut',(bx-.079,.078,0),(bx+.079,.24,h))
                        bottle(('green','plum','apricot','blue')[(k+j)%4],bx,.155 if h else -.13,h,j+k)
            elif i==2: catch_tray(k)
            elif k==2: scales()
            else:
                crate(.443,.322,.16)
                mound(('yellow','red','pear','apricot','pear')[k],.156,430+k)

# Built in the firing line's material library and local frames (make_gallery.py).
def issue_counter():
    # Facing arrivals. The two movable guns are rendered at these pad centres
    # by draw_weapon_stands. Only the furniture goes into the static mesh.
    with at(-2,3.48,0,180):
        BOX((-1.12,-.371,0),(1.12,.375,1.43))
        BOX((-1.08,.29,1.43),(1.08,.37,2.18))
        with zone('d110_issue'):
            cbox('rubber',(-1.01,-.28,.01),(1.01,.31,.16),.024)
            cbox('iron',(-1.08,-.315,.105),(1.08,.345,.96),.029)
            cbox('oak',(-1.12,-.371,.947),(1.12,.375,1.04),.019)
            cbox('steel',(-1.08,.291,.96),(1.08,.359,2.18),.018)
            cbox('lining',(-1.032,.265,1.052),(1.032,.294,2.14),.013)
            cbox('ink',(-1.102,.14,1.888),(1.102,.366,2.152),.026)
            box('light',(-1.01,.173,1.878),(1.01,.231,1.891))
            for u in (-1.044,1.044):
                cbox('orange',(u-.026,.258,1.044),(u+.026,.33,1.91),.009)
            for x in (-.7,0,.7):
                for i in range(3):
                    z=.15+i*.262
                    cbox('olive',(x-.334,-.343,z),(x+.334,-.311,z+.247),.011)
                    cbox('ink',(x-.279,-.352,z+.148),(x+.279,-.338,z+.212),.006)
                    cbox('zinc',(x-.278,-.38,z+.192),(x+.278,-.345,z+.214),.006)
        with zone('d38_sign'):
            label("GULL'S EYE",-.626,.136,2.022,.123,'amber')
            label('RANGE   /   ISSUE',.414,.136,2.022,.128,'sign')
            box('amber',(-.195,.132,1.941),(-.186,.142,2.095))
            for x,name in ((-.42,'01    /    MR-7    AUTO'),(.62,'02    /    PISTOL')):
                # Backlit lettering keeps its fine strokes down to the sign's distance cutoff.
                badge(name,x,.201,1.658,.76,.14,.062,lettering='sign')
                for side in (-1,1):
                    u=x+.344*side
                    tube('chrome',(u,.201,1.658),(u,.192,1.658),.009,seg=8)
            for x in (-.7,0,.7):
                for i in range(3):
                    z=.15+i*.262
                    tube('chrome',(x+.241,-.342,z+.073),(x+.241,-.354,z+.073),.023,seg=18)
                    box('ink',(x+.238,-.357,z+.064),(x+.244,-.352,z+.082))
                    for k in range(4):
                        u=x-.273+.046*k
                        box('iron',(u,-.345,z+.052),(u+.028,-.341,z+.07))
            for i in range(16):
                u=-.956+i*.127
                cbox('iron',(u-.026,.254,1.178),(u+.026,.27,1.515),.006)
                for v in range(5):
                    box('ink',(u-.011,.25,1.211+v*.063),(u+.011,.256,1.24+v*.063))
            for side in (-1,1):
                u=side*1.076
                cbox('iron',(u-.021,-.373,.947),(u+.021,.374,1.044),.006)
                for v in (-.31,.31):
                    tube('chrome',(u,v,1.041),(u,v,1.048),.011,seg=8)


def spotter(x):
    # Table-top tripod, rubber feet, ball head, scalloped focus collar,
    # recessed blue lens and a separate angled eyepiece aimed into the bay.
    with at(x,2.27,1.046):
        for i in range(3):
            u,v=.157*math.cos(TAU*i/3),.157*math.sin(TAU*i/3)
            lathe('rubber',(u,v,0),[(.023,0),(.022,.012),(.014,.028)],12)
            tube('chrome',(u,v,.019),(u*.42,v*.42,.198),.008,seg=12)
            tube('iron',(u*.63,v*.63,.132),(0,0,.32),.014,seg=16)
            tube('rubber',(u*.64,v*.64,.129),(u*.58,v*.58,.15),.017,seg=16)
        lathe('iron',(0,0,0),[(.033,.289),(.043,.3),(.043,.332),(.022,.34),(.019,.378)],20)
        ball('chrome',(0,0,.353),.023,16,10)
        tube('iron',(0,0,.317),(.126,-.13,.221),.006)
        tube('rubber',(.089,-.09,.251),(.129,-.134,.218),.013,seg=18)
        cbox('iron',(-.035,-.065,.36),(.035,.065,.411),.006)
        def ring(mat,a,b,r,r1=None):
            tube(mat,(0,a,.422),(0,b,.422),r,r1,seg=32)
        ring('olive',-.105,.036,.048)
        ring('iron',-.076,-.023,.053)
        for i in range(7):
            ring('rubber',-.075+i*.007,-.072+i*.007,.055)
        ring('olive',.036,.136,.048,.077)
        ring('brass',.122,.13,.076)
        ring('rubber',.134,.203,.079)
        ring('ink',.203,.206,.07)
        ring('glass',.206,.207,.061)
        tube('iron',(0,-.076,.423),(0,-.166,.471),.037,.025,seg=24)
        tube('rubber',(0,-.155,.465),(0,-.187,.482),.03,.035,seg=24)
        tube('glass',(0,-.187,.482),(0,-.19,.484),.021,seg=24)
        lathe('iron',(0,0,.464),[(.019,0),(.022,.012),(.022,.034),(.018,.036)],20)


def bay_details(u, optics):
    # Small hardware is confined to the close mesh. The clear centre is
    # reserved for the animated visitor and the player's sightline.
    with zone('d26_fittings'):
        for s in (-1,1):
            t=u+s*.32
            for y in (2.12,2.53):
                tube('zinc',(t,y,1.277),(t,y,1.288),.013,seg=8)
                tube('iron',(t,y,1.288),(t,y,1.29),.006,seg=6)
            a=u+s*.24
            tube('iron',(a-.043,2.072,1.21),(a+.043,2.072,1.21),.009,seg=12)
            cbox('rubber',(a-.02,2.064,1.171),(a+.02,2.084,1.204),.005)
            cbox('iron',(u+s*.123-.026,2.049,1.117),(u+s*.123+.026,2.11,1.184),.009)
        rope('rubber',[(u-.123,2.06,1.15),(u-.111,2.012,1.15),(u+.111,2.012,1.15),(u+.123,2.06,1.15)],.016,10)
        for s in (-1,1):
            # Twin spring headband, yokes, cushions and swivel pins.
            a=-u+s*.104
            tube('ink',(a,2.202,1.123),(a+s*.016,2.202,1.123),.054,.048,seg=24)
            tube('orange',(a+s*.016,2.202,1.123),(a+s*.021,2.202,1.123),.033,seg=20)
            rope('steel',[(a,2.13,1.122),(a,2.148,1.204),(a,2.256,1.204),(a,2.274,1.122)],.005,8)
            for v in (2.124,2.28):
                tube('chrome',(a-.012,v,1.123),(a+.012,v,1.123),.012,seg=8)
        for s in (-1,1):
            rope('rubber',[(-u+.106*math.cos(k*math.pi/20),2.202+s*.023,1.125+.154*math.sin(k*math.pi/20)) for k in range(2,19)],.009,8)
        for k in range(3):
            a=-u-.165+.168*k
            label('GE  24',a,2.426,1.113,.026,'sign')
            box('tan',(a-.068,2.43,1.137),(a+.068,2.441,1.14))
        if optics:
            spotter(math.copysign(.55,u))
        else:
            # Open brass tray, individual rims, shoulders and primers.
            a=math.copysign(.59,u)
            cbox('ink',(a-.118,2.12,1.046),(a+.118,2.28,1.078),.008)
            for j in range(2):
                for k in range(7):
                    lathe('brass',(a-.09+k*.03,2.178+.035*j,1.078),
                          [(.011,0),(.011,.026),(.008,.031),(.008,.039)],10)
                    lathe('coffee',(a-.09+k*.03,2.178+.035*j,1.117),
                          [(.007,0),(.006,.01),(.002,.016)],10)

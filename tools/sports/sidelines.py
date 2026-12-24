"""West stand, match clock, pitch equipment and basketball trolley."""
import bmesh


def match_ball():
    # Truncate the vertices of an icosahedron into twelve pentagons and twenty hexagons.
    # Round each stitched panel up to the surface of an 11 cm radius ball.
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1)
    bmesh.ops.bevel(bm, geom=list(bm.verts), offset_type='PERCENT', offset=33.333,
                    segments=1, affect='VERTICES')
    panels = []
    for face in bm.faces:
        ring = [v.co.normalized() for v in face.verts]
        center = face.calc_center_median().normalized()
        material = 'ink' if len(ring)==5 else 'paint'
        for i,a in enumerate(ring):
            b = ring[(i+1)%len(ring)]
            ab,ac,bc = [(p+q).normalized() for p,q in ((a,b),(a,center),(b,center))]
            for normals in ((a,ab,ac),(ab,b,bc),(ac,bc,center),(ac,ab,bc)):
                panels.append((material,[v*.11 for v in normals],normals))
    bm.free()
    return panels


def drills():
    panels = match_ball()
    with close():
        # Both pitches host live matches. Keep spare balls and drills beyond the touchlines.
        for x,y,turn in ((-13.62,1,25),(-13.65,1.32,88),(-50,-70.05,50),(-49.62,-70.12,72)):
            with at(x,y,.126,turn):
                for m,pts,normals in panels:
                    tri(m,*pts,n=normals)
        for i in range(5):
            for x,y in ((-25-3*i,-70.1+.26*(-1)**i),(-13.56,2+i*.155)):
                lathe('orange',(x,y,.017),[(.15,0),(.15,.021),(.106,.022),(.056,.076),(.034,.076)],16)
        for i in range(4):
            with at(-62+i*2.7,-70.1):
                for s in (-1,1):
                    tube('wire',(s*.33,-.29,.047),(s*.33,.18,.047),.021)
                    beam('orange',(s*.33,.16,.04),(s*.33,0,.38),.031,.04)
                block('lemon',0,0,.37,.7,.038,.045)
        # What a team leaves by the line: holdalls, bottles in a carrier, a net of spare balls.
        for x,y,turn,m in ((-12.2,-9.4,8,'blue'),(-12.05,-5.5,-20,'ink'),(-12.1,30.2,14,'orange'),(-12.25,34.1,0,'teal')):
            bag(m,x,y,turn+90,.78)
        for y in (-10.6,28.9):
            with at(-12.3,y,.02):
                block('ink',0,0,0,.44,.27,.05,.012)
                rope('steel',[(-.2,0,.04),(-.2,0,.33),(.2,0,.33),(.2,0,.04)],.009,6)
                for i in range(4):
                    for j in (-1,1):
                        bottle('teal' if j<0 else 'paint',-.15+i*.1,j*.07,.04)
            cooler(-12.3,y-.62)


def match_clock():
    for x in (-3.82,3.82):
        block('stone',x,0,0,.82,.83,.72,.066,True)
        block('iron',x,0,.72,.41,.42,6.42,0,True)
        beam('iron',(x,0,1.09),(x*.59,0,3.92),.16,.19)
        block('bronze',x,-.221,1.07,.116,.045,2.38)
    block('copper',0,0,3.44,11.67,.76,4.36,.1)
    block('ink',0,-.4,3.65,11.29,.14,3.92,.036)
    block('iron',0,-.23,7.77,12.05,1.58,.15)
    for s in (-1,1):
        block('bronze',0,-.5,5.57+1.94*s,11.22,.034,.059)
        block('teal',3.65*s,-.477,6.32,3.55,.085,.91)
        sign('HOME' if s<0 else 'AWAY',3.65*s,-.54,6.75,.65,'screen')
        sign('00',3.65*s,-.5,5.02,1.68)
    sign('WEST COURT',0,-.5,6.72,.43)
    sign('45:00',0,-.5,5.47,1.0,'timer')
    sign('PITCH    01',0,-.5,4.27,.41,'screen')


def stand():
    # Tilt the canopy up towards the pitch. The central steps stay free of seating.
    block('green',0,1.18,0,16.9,.16,2.39,0,True)
    beam('copper',(0,1.59,3.32),(0,-2.14,3.94),17.68,.17,0)
    block('bronze',0,-2.13,3.84,17.79,.16,.18)
    for x in (-6.24,-2.08,2.08,6.24):
        block('iron',x,-.35,3.41,3.46,.21,.177)
        block('lamp',x,-.35,3.388,3.31,.155,.03)
        room(x,-.35,3.33,.36,night=True)
    for x in (-8.32,-4.16,0,4.16,8.32):
        block('iron',x,1.22,0,.185,.27,3.4)
        beam('cedar',(x,1.54,3.19),(x,-2.08,3.79),.16,.226,0)
        beam('honey',(x,1.23,2.15),(x,.06,3.46),.13,.14,0)
    for row in range(3):
        y,z = -1.13+row*.88,.245*(row+1)
        block('stone',0,y,0,16.9,.88,z,0,True)
        block('bronze',0,y-.432,z,16.93,.06,.02)
        for s in (-1,1):
            BOX((s*4.54-3.72,y-.18,z),(s*4.54+3.72,y+.34,z+.73))
            for i in range(12):
                x = s*(1.15+.62*i)
                m = 'blue' if (row+i//3)%3 else 'seat'
                # The main mesh keeps a thin slab under the moulded shell for the views across the pitch.
                block(m,x,y-.02,z+.345,.40,.34,.03)
                block(m,x,y+.222,z+.46,.40,.012,.27)
                with close():
                    shell_seat(m,x,y,z+.415,.54)
                    block('iron',x,y,z,.10,.18,.345)
                    tube('iron',(x-.27,y+.04,z+.33),(x+.27,y+.04,z+.33),.018,seg=8)
                    tri2('paint',(x-.03,y+.17,z+.70),(x+.03,y+.17,z+.70),(x,y+.17,z+.73))
    for x in (-8.44,8.44):
        for j in range(4):
            post('iron',x,1.13-j*.88,1.02,.035,.732-j*.244)
        tube('iron',(x,1.13,1.75),(x,-1.51,1.02),.043)
    with close():
        for j in range(17):
            block('oak',0,1.42-.21*j,3.24+.035*j,17.41,.148,.053)


def sidelines():
    with at(-10,12,0,-90):
        stand()
    with at(-77.42,12,0,90):
        match_clock()
    for y in (-63,-49,-35,-21,-7,0,24,34,48,62):
        planter(-78.36,y,2.28,5.16 if y in (-7,0,24,34) else 12.06)
    for y in (-25,-10,5,20,35,50):
        with at(-76.28,y,0,90):
            for x in (-7.36,0,7.36):
                block('iron',x,0,0,.076,.098,1.08)
            block('green',0,0,.11,14.78,.094,.87,0,True)
            block('bronze',0,0,.98,14.79,.1,.047)
            with close():
                sign('W E S T    C O U R T',0,-.067,.55,.613,'paint',depth=.005)
                for s in (-1,1):
                    for i in range(3):
                        block('orange',s*(4.17+i*1.04),-.062,.24,.63,.03,.61)
    drills()


def trolley():
    BOX((-.81,-.29,.02),(.81,.29,1.1))
    for s in (-1,1):
        for j in (-1,1):
            x,y = s*.774,j*.215
            tube('rubber',(x-.032,y,.097),(x+.032,y,.097),.081,seg=13)
            post('steel',x,y,.955,.022,.12)
        for z in (.23,.61,1.055):
            tube('steel',(s*.77,-.23,z),(s*.77,.23,z),.026)
            if z<1:
                tube('iron',(-.78,s*.086,z),(.78,s*.086,z),.021)
    for i in range(5):
        with at((i-2)*.293,0,.712 if i%2 else .332,i*51):
            ball('orange',(0,0,0),.12,24,16)
            for k in range(32):
                a,b = k*TAU/32,(k+1)*TAU/32
                for j in range(4):
                    def seam(t):
                        u,v = .1209*cos(t),.1209*sin(t)
                        if j==0:
                            return (u,v,0)
                        f = 0 if j==1 else (1 if j==2 else -1)*(.46+.12*cos(2*t))
                        return (.1209*sin(f),u*cos(f),v*cos(f))
                    tube('ink',seam(a),seam(b),.0025,seg=4,caps=False)

# blender -b -t 4 --python tools/harbor/make_quayside.py
# East is X, north is Y, terrace level is zero. Each shop faces local -Y.
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
out=ROOT/'levels/city/places/quayside'
out.mkdir(parents=True,exist_ok=True)

exec((ROOT/'tools/mesh/site_details.py').read_text(encoding='utf8'))
exec((ROOT/'tools/harbor/quayside_goods.py').read_text(encoding='utf8'))

shops=('blue','red','iron','green')
market=3
island_x=3.45
island_depths=(9.4,20.7)
shop_centres=(-27,-9,9,27)
# Metres south of the car park, table centres across a shop and seat offset.
# Share the layout with the navigation writer so a moved chair takes its seat with it.
def dining(i):
    if i==market:
        return [(5.3,(-4.2,4.2),1.25)]
    return [(5.3,(-4.2,0,4.2),1.25),(9.4,(-4.2,0,4.2),1.25),(20.7,(-5.45,0,5.45),1.24)]

# The hotel car park ends at z 4166.3. Face north across its southern kerb.
box('paving',(-38,-26.7,-5),(38,0,0))
beds=(-37,-18,0,18,37)
for x in beds:
    BOX((x-.66,-12,0),(x+.66,-5,.65))
    box('slate',(x-.66,-12,0),(x+.66,-5,.53))
    for side in (-1,1):
        a=x+side*.60
        cbox('slate',(a-.06,-12,.51),(a+.06,-5,.65),.014)
    for y in (-12,-5.12):
        cbox('slate',(x-.54,y,.51),(x+.54,y+.12,.65),.014)
    box('soil',(x-.55,-11.89,.52),(x+.55,-5.11,.59))
    for y in (-12.6,-4.25):
        tube('iron',(x,y,0),(x,y,3.8),.085,.06,seg=12)
        tube('brass',(x,y,3.78),(x,y,3.94),.25,.2,seg=16)
        ball('bulb',(x,y,4.14),.226,seg=16,rings=9)
        if y < -10 and x != 0: LIGHT((x,y,4.35))
        BOX((x-.11,y-.11,0),(x+.11,y+.11,3.9))
for x,x1 in zip((-37,-18,0,18),(-18,0,18,37)):
    for p in sag((x,-4.25,3.74),(x1,-4.25,3.74),.7,22)[1:-1]:
        ball('bulb',p,.063,seg=10,rings=6)
    rope('iron',sag((x,-4.25,3.74),(x1,-4.25,3.74),.7,22))
def panel(mat,i,x,y,z,w,h,top,bottom):
    a,b=(i%2)*.5+.009,(i//2)*.5
    u,v=a+.482,b+.5*bottom
    b+=.5*top
    A,B,C,D=(x-w/2,y,z),(x+w/2,y,z),(x+w/2,y,z+h),(x-w/2,y,z+h)
    tri(mat,A,B,C,uv=[(a,v),(u,v),(u,b)])
    tri(mat,A,C,D,uv=[(a,v),(u,b),(a,b)])
for i,m in enumerate(shops):
    with at(shop_centres[i],-16,0,180):
        solid('stucco',(-8.98,9.36,0),(8.98,9.7,6.6))
        solid('stucco',(-8.98,0,3.8),(8.98,9.36,6.6))
        box('tile',(-8.84,0,.005),(8.84,9.36,.018))
        for side in (-1,1):
            a=side*8.83
            solid('stucco',(a-.15,0,0),(a+.15,9.36,3.8))
            box('walnut',(a-.19,0,0),(a+.19,9.36,1.19))
            for y in (1,3.6,6.2,8.8):
                box('brass',(a-.22,y-.056,0),(a+.22,y+.056,3.8))
        for j in range(7):
            x=-8.1+j*2.7
            box('walnut',(x-.09,0,3.61),(x+.09,9.35,3.8))
            box('brass',(x-.047,0,3.58),(x+.047,9.35,3.61))
        for y in (1.3,4.7,8.1):
            box('walnut',(-8.7,y-.09,3.49),(8.7,y+.09,3.61))
            for x in (-5.45,0,5.45):
                tube('brass',(x,y,2.79),(x,y,3.51),.027)
                tube(m,(x,y,2.68),(x,y,2.97),.52,.12,seg=28)
                ball('bulb',(x,y,2.65),.15,seg=16)
                if y==4.7: LIGHT((x,y,2.55))
        for depth,centres,offset in dining(i):
            if depth<16: continue
            for x in centres:
                with at(x,depth-16): inside_table(m,offset)

        for z,w in ((6.37,.32),(6.62,.65),(6.92,.47)):
            box('ivory',(-9,-w,z),(9,10,z+.17))
        box('brass',(-7.74,-.27,3.94),(7.74,0,6.21))
        box(m,(-7.65,-.3,4.03),(7.65,-.27,6.12))
        panel('art',i,0,-.32,4.08,7.44,1.98,.02,.29)
        for side in (-1,1):
            panel('art',i,side*5.77,-.32,4.15,2.28,1.89,.32,.978)
            for x in (side*8.14,side*4.66):
                tube('ivory',(x,-.32,.19),(x,-.32,6.46),.25,.186,seg=16)
                BOX((x-.24,-.56,0),(x+.24,-.08,6.46))
                for z in (.1,.28,3.7,6.24):
                    tube('brass',(x,-.32,z),(x,-.32,z+.107),.32,seg=16)
            for j in range(2):
                panel('stock',i,side*(1.73+3.45*j),9.32,.4,3.45,3.38,.014,.986)
        for j in range(9):
            x=-6.93+j*1.73
            box('walnut',(x-.043,9.17,.28),(x+.043,9.35,3.79))
        for z in (.34,1.46,2.53,3.73):
            box('walnut',(-7,9.13,z),(7,9.34,z+.079))
        for j in range(3):
            x=-3.3+j*3.3
            tube('brass',(x,-1.46,2.55),(x,-1.46,3.75),.03)
            tube(m,(x,-1.46,2.51),(x,-1.46,2.84),.39,.11,seg=24)
            ball('bulb',(x,-1.46,2.5),.126,seg=14)
            if j!=1: LIGHT((x,-2.14,2.39),1)
        LIGHT((0,-4.3,4.8))
        for j in range(24):
            x=-7.2+j*.6
            cloth=m if j%2 else 'ivory'
            quad2(cloth,(x,0,3.95),(x+.6,0,3.95),(x+.6,-3.3,3.18),(x,-3.3,3.18))
            valance(cloth,x)
        box('walnut',(-4.75,-2.8,0),(4.75,-1.98,1.08))
        BOX((-4.92,-2.93,0),(4.92,-1.9,1.17))
        cbox('ivory',(-4.92,-2.93,1.08),(4.92,-1.9,1.17))
        counter_face(m)
        for x in (-6.6,6.6):
            tube('iron',(x,-3.22,0),(x,-3.22,3.2),.08)
            BOX((x-.08,-3.30,0),(x+.08,-3.14,3.2))
            ball('bulb',(x,-2.8,2.74),.16,seg=14)

        if i==market:
            for x in (-island_x,island_x):
                for depth in island_depths:
                    with at(x,depth-16): stand(depth<16)

        for depth,centres,offset in dining(i):
            if depth>16: continue
            y=depth-16
            for x in centres:
                # Stagger the parasols along the promenade, leaving a view of the menus.
                sunny_side=1 if i%2==0 else -1
                shade_side=sunny_side if depth==5.3 else -sunny_side
                if i==market or x*shade_side>0:
                    with at(x,y): parasol(m)
                tube('iron',(x,y,0),(x,y,.78),.12)
                tube('deck',(x,y,.77),(x,y,.86),.83,seg=20)
                for side in (-1,1):
                    tube('ivory',(x+.44*side,y,.86),(x+.44*side,y,.878),.206,seg=20)
                    tube('brass',(x+.37*side,y+.32,.86),(x+.37*side,y+.32,1.02),.057,.072,seg=12)
                tube('green',(x,y+.41,.86),(x,y+.41,1.12),.071,.036,seg=14)
                BOX((x-.59,y-.59,0),(x+.59,y+.59,.86))
                for s in (-1,1):
                    a=x+s*offset
                    cbox(m,(a-.26,y-.27,.43),(a+.26,y+.27,.49))
                    BOX((a-.25,y-.25,0),(a+.25,y+.25,.79))
                    for u in (-.22,.22):
                        for v in (-.22,.22):
                            tube('iron',(a+u,y+v,0),(a+u,y+v,.46),.029,seg=6)
                    box(m,(a+s*.23-.04,y-.26,.49),(a+s*.23+.04,y+.26,.91))
# The rear walls. The shops stand 4 cm apart and one looked through between them: a strip a centimetre back closes the joint,
# a rainwater pipe runs down it. Every shop has its service door, a lamp over it, the kitchen's vent and a meter cabinet.
def rear_wall(i):
    y=9.7
    a=-5.3 if i%2 else 5.3
    for s in (-1,1): box('steel',(a+s*.55-.05,y,0),(a+s*.55+.05,y+.045,2.2))
    box('steel',(a-.6,y,2.2),(a+.6,y+.045,2.3))
    box('green',(a-.5,y,.03),(a+.5,y+.022,2.2))
    box('steel',(a-.44,y+.022,.08),(a+.44,y+.026,.34))
    box('slate',(a-.6,y,-.02),(a+.6,y+.3,.03))
    b=a+(.36 if i%2 else -.36)
    tube('brass',(b,y+.02,1.02),(b,y+.07,1.02),.014,seg=8)
    cbox('brass',(b-.02 if i%2 else b-.12,y+.06,1.0),(b+.12 if i%2 else b+.02,y+.085,1.04))
    box('iron',(a-.14,y,2.52),(a+.14,y+.17,2.58))
    box('light',(a-.11,y+.02,2.47),(a+.11,y+.14,2.52))
    v=-a*.5
    for lo,hi in (((v-.62,y,2.55),(v+.62,y+.05,2.6)),((v-.62,y,3.2),(v+.62,y+.05,3.25)),((v-.62,y,2.6),(v-.57,y+.05,3.2)),((v+.57,y,2.6),(v+.62,y+.05,3.2))):
        box('iron',lo,hi)
    box('rubber',(v-.57,y,2.6),(v+.57,y+.006,3.2))
    for j in range(7):
        z=2.64+j*.08
        quad2('iron',(v-.57,y+.045,z),(v+.57,y+.045,z),(v+.57,y+.008,z+.06),(v-.57,y+.008,z+.06))
    w=a*.55
    cbox('steel',(w-.28,y,1.0),(w+.28,y+.16,1.75))
    tube('steel',(w,y+.07,1.75),(w,y+.07,4.6),.024,seg=8)
for i,x in enumerate(shop_centres):
    with at(x,-16,0,180): rear_wall(i)
for x,x1 in zip(shop_centres,shop_centres[1:]):
    c=(x+x1)/2
    box('stucco',(c-.03,-25.69,0),(c+.03,-16.01,6.6))
    tube('iron',(c,-25.79,.12),(c,-25.79,6.3),.052,seg=12)
    tube('iron',(c,-25.79,.12),(c,-25.9,.03),.052,seg=12)
    for z in (.7,2.5,4.3,6.0): tube('iron',(c,-25.79,z),(c,-25.79,z+.05),.066,seg=12)
# Shelves, counters and island footprints remain visible beyond the goods stream.
print(write_mesh(str(out/'quayside.mesh')),'main triangles')
G.clear()
for i,x in enumerate(shop_centres):
    with at(x,-16,0,180):
        counter_stock(i)
        if i==market:
            for s in (-1,1):
                for depth in island_depths:
                    with at(s*island_x,depth-16): harvest(s,depth<16)
print(write_mesh(str(out/'stock.mesh')),'stock triangles')

# Explicit walkable deck and collision sidecar in game coordinates.
with (out/'quayside.col').open('w',newline='\n') as f:
    f.write('nograss -38 0 38 26.7\npad -38 0 38 26.7 0 0\n')
    for x in shop_centres:
        f.write(f'shelter {x-8.8} 16 {x+8.8} 25.36 3.8 1.5\n')
        f.write(f'shelter {x-7.2} 12.7 {x+7.2} 16 3.2 1.5\n')
    # Stagger the shrubs across the bed, weaving lower grasses through the gaps.
    for i,x in enumerate(beds):
        for j in range(7):
            side=1 if (i+j)%2 else -1
            z=5.61+j*.96
            r=.41+.055*math.sin(5*i+2*j)
            f.write('pot boxball %.3f .59 %.3f %.3f out\n'%(x+side*.105,z,r))
            h=.44+.10*math.sin(i+3.7*j)
            f.write('plant grass %.3f .59 %.3f %.3f out\n'%(x-side*.34,z+.23,h))
    for x,y,z,a,b,c in BOXES:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,kind in LIGHTS:
        if kind==2: f.write('lightin %.3f %.3f %.3f 0.42 spot 0 -1 .43 46 72 night\n'%(x,z,-y))
        elif kind==1: f.write('lightin %.3f %.3f %.3f 0.21 spot 0 -1 -.24 42 70\n'%(x,z,-y))
        elif y < -16: f.write('lightin %.3f %.3f %.3f 0.47\n'%(x,z,-y))
        elif z>4.5: f.write('lightin %.3f %.3f %.3f 0.37 spot 0 .11 1 43 73 night\n'%(x,z,-y))
        else: f.write('lightin %.3f %.3f %.3f 0.48 spot 0 -1 -.45 34 68 night\n'%(x,z,-y))


# Keep the till and customer focused on the same handover point.
with (out/'quayside.nav').open('w',newline='\n') as f:
    def emit(*args): print(*args,file=f)
    emit('shoppers',16)
    for i,x in enumerate(shop_centres):
        emit('node',f'walk{i}',x,0,2)
        if i: emit('link',f'walk{i-1}',f'walk{i}')
        emit('spot','clerk',x,0,14.7,0,x,1.17,13.55)
        emit('spot','queue',x,0,12.41,3.14159,x,1.17,13.55)
        emit('spot','waiter',x+3,0,15,0)
        for s in (-1,1):
            # Walk past the chair backs, jog in between columns, then out around the indoor tables.
            aisle=((7.1,2),(7.1,11.55),(5.65,11.55),(5.65,17.8),(7.58,17.8),(7.58,23.1))
            for j,(offset,z) in enumerate(aisle):
                name=f'aisle{i}_{s}_{j}'
                emit('node',name,round(x+offset*s,3),0,z)
                emit('link',f'aisle{i}_{s}_{j-1}' if j else f'walk{i}',name)
                if s==1 and (j in (3,5) or (j==2 and i!=market)): emit('link',f'aisle{i}_-1_{j}',name)
            for z in (12.27,23.9): emit('spot','browse',x+s*3,0,z,3.14159,x+s*3,1,z+1)
            emit('spot','window',x+s*5.8,0,15.2,3.14159)
            if i!=market: emit('spot','group',round(x+.81*s,3),0,7.3,-1.571*s)
            if i==market:
                for z in island_depths:
                    for dx in (-.87,.87):
                        bx=round(x+s*island_x+dx,3)
                        emit('spot','browse',bx,0,round(z-1.42,3),3.14159,bx,1.04,round(z-.45,3))
        if i==market:
            emit('node','till',x,0,11.55)
            emit('link',f'walk{i}','till')
            for s in (-1,1): emit('link','till',f'aisle{i}_{s}_2')
        for z,centres,offset in dining(i):
            for dx in centres:
                a=x+dx
                for s in (-1,1): emit('seat','chair',round(a+s*offset,3),.49,z,-1.571*s)
                emit('spot','serve',a,0,z+1.32,0,a,.87,z)

# blender -b -t 4 --python tools/harbor/make_quayside.py
# East is X, north is Y, quay top is zero. Keep the shipping channel between the two heads clear.
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
out=ROOT/'assets/places/quayside'
out.mkdir(parents=True,exist_ok=True)

exec((ROOT/'tools/mesh/site_details.py').read_text(encoding='utf8'))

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
for i,m in enumerate(('blue','red','iron','green')):
    with at(-27+18*i,-16,0,180):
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
        for x in (-5.45,0,5.45):
            tube('brass',(x,4.7,.02),(x,4.7,.8),.095,seg=16)
            tube('deck',(x,4.7,.76),(x,4.7,.84),.87,seg=32)
            BOX((x-.65,4.05,0),(x+.65,5.35,.84))
            tube('green',(x,4.7,.84),(x,4.7,1.14),.069,.032,seg=14)
            for s in (-1,1):
                a=x+1.24*s
                tube('ivory',(x+.55*s,4.7,.84),(x+.55*s,4.7,.871),.22,seg=24)
                tube('brass',(x+.44*s,5,.84),(x+.44*s,5,.99),.064,seg=12)
                cbox(m,(a-.32,4.37,.38),(a+.32,5.03,.49))
                cbox(m,(a+.28*s-.06,4.37,.45),(a+.28*s+.06,5.03,1.03))
                BOX((a-.26,4.42,0),(a+.26,4.98,.83))
                for u in (-.24,.24):
                    for v in (-.24,.24): tube('walnut',(a+u,4.7+v,0),(a+u,4.7+v,.4),.038)

        for z,w in ((6.37,.32),(6.62,.65),(6.92,.47)):
            box('ivory',(-9,-w,z),(9,10,z+.17))
        box('brass',(-7.74,-.27,3.94),(7.74,0,6.21))
        box(m,(-7.65,-.3,4.03),(7.65,-.27,6.12))
        panel('art',i,0,-.32,4.08,7.44,1.98,.02,.29)
        for side in (-1,1):
            panel('art',i,side*5.77,-.32,4.15,2.28,1.89,.32,.978)
            for x in (side*8.14,side*4.66):
                tube('ivory',(x,-.32,.19),(x,-.32,6.46),.25,.186,seg=16)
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
        LIGHT((0,-4.3,4.8))
        for j in range(24):
            x=-7.2+j*.6
            cloth=m if j%2 else 'ivory'
            quad2(cloth,(x,0,3.95),(x+.6,0,3.95),(x+.6,-3.3,3.18),(x,-3.3,3.18))
            box(cloth,(x,-3.36,2.95),(x+.6,-3.28,3.2))
        solid('walnut',(-4.75,-2.8,0),(4.75,-1.98,1.08))
        cbox('ivory',(-4.92,-2.93,1.08),(4.92,-1.9,1.17))
        for j in range(17):
            x=-4+j*.48
            tube(['green','brass','iron','red'][j%4],(x,-2.23,1.17),(x,-2.23,1.42),.052)
            tube(['green','brass','iron','red'][j%4],(x,-2.23,1.42),(x,-2.23,1.53),.025)
        for x in (-6.6,6.6):
            tube('iron',(x,-3.22,0),(x,-3.22,3.2),.08)
            ball('bulb',(x,-2.8,2.74),.16,seg=14)

        for x in (-4.2,0,4.2):
            for y in (-6.6,-10.7):
                tube('iron',(x,y,0),(x,y,.78),.12)
                tube('deck',(x,y,.77),(x,y,.86),.83,seg=20)
                for side in (-1,1):
                    tube('ivory',(x+.44*side,y,.86),(x+.44*side,y,.878),.206,seg=20)
                    tube('brass',(x+.37*side,y+.32,.86),(x+.37*side,y+.32,1.02),.057,.072,seg=12)
                tube('green',(x,y,.86),(x,y,1.12),.071,.036,seg=14)
                BOX((x-.59,y-.59,0),(x+.59,y+.59,.86))
                for s in (-1,1):
                    a=x+s*1.25
                    cbox(m,(a-.26,y-.27,.43),(a+.26,y+.27,.49))
                    BOX((a-.25,y-.25,0),(a+.25,y+.25,.79))
                    for u in (-.22,.22):
                        for v in (-.22,.22):
                            tube('iron',(a+u,y+v,0),(a+u,y+v,.46),.029,seg=6)
                    box(m,(a+s*.23-.04,y-.26,.49),(a+s*.23+.04,y+.26,.91))
# Explicit walkable deck and collision sidecar in game coordinates.
print(write_mesh(str(out/'quayside.mesh')),'triangles')
with (out/'quayside.col').open('w',newline='\n') as f:
    f.write('nograss -38 0 38 26.7\npad -38 0 38 26.7 0 0\n')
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
    for x,y,z,_ in LIGHTS:
        if y < -16: f.write('lightin %.3f %.3f %.3f 0.47\n'%(x,z,-y))
        elif z>4.5: f.write('lightin %.3f %.3f %.3f 0.68 night\n'%(x,z,-y))
        else: f.write('light %.3f %.3f %.3f\n'%(x,z,-y))


# Keep the till and customer focused on the same handover point.
with (out/'quayside.nav').open('w',newline='\n') as f:
    def emit(*args): print(*args,file=f)
    emit('shoppers',16)
    for i,x in enumerate((-27,-9,9,27)):
        emit('node',f'walk{i}',x,0,2)
        if i: emit('link',f'walk{i-1}',f'walk{i}')
        emit('spot','clerk',x,0,14.7,0,x,1.17,13.55)
        emit('spot','queue',x,0,12.41,3.14159,x,1.17,13.55)
        emit('spot','waiter',x+3,0,15,0)
        for s in (-1,1):
            a=x+5.8*s
            for j,z in enumerate((2,12,17.8,23.1)):
                name=f'aisle{i}_{s}_{j}'
                emit('node',name,a,0,z)
                emit('link',f'aisle{i}_{s}_{j-1}' if j else f'walk{i}',name)
            for z in (12.27,23.9): emit('spot','browse',x+s*3,0,z,3.14159,x+s*3,1,z+1)
            emit('spot','window',a,0,15.2,3.14159)
            emit('spot','group',x+.81*s,0,7.3,-1.571*s)
        for z,spacing in ((5.3,4.2),(9.4,4.2),(20.7,5.45)):
            for a in (x-spacing,x,x+spacing):
                for s in (-1,1): emit('seat','chair',round(a+s*1.25,3),.49,z,-1.571*s)
                emit('spot','serve',a,0,z+1.32,0,a,.87,z)

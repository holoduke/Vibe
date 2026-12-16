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
for x in (-37,-18,0,18,37):
    solid('slate',(x-.66,-12,0),(x+.66,-5,.65))
    for j in range(9):
        blob('leaf',(x,-11.6+.77*j,.87),.72,.75,.67,j+7,seg=14,rings=8)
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
        solid('stucco',(-8.98,0,0),(8.98,9.7,6.6))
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
                panel('stock',i,side*(1.73+3.45*j),-.035,.4,3.45,3.38,.014,.986)
        for j in range(9):
            x=-6.93+j*1.73
            box('walnut',(x-.043,-.19,.28),(x+.043,0,3.84))
        for z in (.34,1.46,2.53,3.73):
            box('walnut',(-7,-.216,z),(7,0,z+.079))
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
    for x,y,z,a,b,c in BOXES:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,_ in LIGHTS:
        f.write('light %.3f %.3f %.3f\n'%(x,z,-y))


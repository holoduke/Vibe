# Blender scene for the Gull's Eye outdoor arcade. East X, north Y, up Z.
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/mesh/site_details.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
out=ROOT/'assets/places/gallery'
out.mkdir(parents=True,exist_ok=True)

# Motor court, arrivals board, a ticket kiosk and picnic tables.
box('pavement',(-28,-26,-.95),(28,26,0))
for i in range(9):
    x=3.9+i*2.85
    box('ivory',(x,19,.003),(x+.11,25,.01))
    if i<8: solid('stone',(x+.41,24.3,0),(x+2.42,24.51,.15))
for i in range(7):
    box('ivory',(-6.3,9+i*.62,.003),(3,9.3+i*.62,.01))
for x in (-24,-7):
    solid('iron',(x-.15,23.3,0),(x+.15,23.6,4.35))
with at(-15.5,23.5,0,180):
    cbox('teal',(-8.8,-.25,1.3),(8.8,.25,4.6),.07)
    letters("GULL'S EYE",0,-.28,3.54,1.48)
    letters('OUTDOOR  RANGE     /     09 - 18',0,-.28,2.13,.73)
    BOX((-8.8,-.25,1.3),(8.8,.25,4.6))
solid('wood',(7,0,0),(18,6,3.4))
box('teal',(6.55,-.4,3.4),(18.45,7.36,3.7))
with at(12.5,6,0,180):
    box('glass',(-4.37,-.13,.98),(4.37,.01,2.6))
    box('teal',(-5,-.14,2.6),(5,0,3.36))
    letters('TICKETS    /    COLD DRINKS',0,-.16,2.99,.48)
    solid('wood',(-4.7,-.65,.91),(4.7,0,1.03))
    for j in range(16):
        x=-4+j*.48
        tube('red' if j%3 else 'teal',(x,-.33,1.04),(x,-.33,1.25),.063)
        tube('ivory',(x,-.33,1.25),(x,-.33,1.27),.062)
for x in (8,16,24):
    for y in (-7,-16):
        with at(x,y):
            for d in (-.7,.7):
                beam('iron',(d,-.61,0),(d,.3,.76),.08,.09)
                beam('iron',(d,.61,0),(d,-.3,.76),.08,.09)
                box('iron',(d-.04,-.9,.37),(d+.04,.9,.45))
                cbox('wood',(-1.3,d-.15,.45),(1.3,d+.15,.52))
            for j in range(4):
                cbox('wood',(-1.3,-.39+j*.2,.75),(1.3,-.21+j*.2,.83))
            BOX((-1.2,-.84,0),(1.2,.84,.83))
            tube('iron',(0,0,0),(0,0,2.81),.035)
            for i in range(16):
                def rim(j): return (1.84*math.cos(j*TAU/16),1.84*math.sin(j*TAU/16),2.19)
                tri2('red' if i%2 else 'ivory',(0,0,2.9),rim(i),rim(i+1))
# The animated club visitors stand at the striped pavilion. Festive tin stars on the boards.
for x in range(-24,1,4):
    solid('wood',(x-.12,-3,0),(x+.12,-2.76,3.48))
    solid('wood',(x-.12,3,0),(x+.12,3.24,3.48))
    if x<0:
        solid('teal',(x+.14,-2.93,0),(x+3.86,-2.55,.92))
        box('wood',(x+.05,-3.1,.92),(x+3.95,-2.39,1))
        with at(x+2,3.24,0,180): letters(str(7+x//4),0,-.15,2.92,.52)
solid('teal',(-24.4,3.23,2.56),(.4,3.37,3.35))
for j in range(40):
    x=-24.5+j*.625
    for s in (-1,1):
        quad2('ivory' if j%2 else 'teal',(x,0,4.61),(x+.625,0,4.61),(x+.625,s*4,3.38),(x,s*4,3.38))
solid('wood',(-25,-22,0),(1,-21.5,3.92))
for i in range(6):
    x=-22+i*4
    with at(x,-21.4,0,180):
        for j,m in enumerate(('ivory','red','ivory','teal','yellow')):
            tube(m,(0,-.05*j,1.94),(0,-.05*(j+1),1.94),1.42-.27*j,seg=36)
        for k in range(10):
            def star(t):
                r=.64 if t%2==0 else .28
                return (r*math.sin(t*TAU/10),-.27,1.94+r*math.cos(t*TAU/10))
            tri2('yellow',(0,-.27,1.94),star(k),star(k+1))
for y in (-24,18):
    for x in (-25,25):
        if y>0 and x>0: continue
        tube('iron',(x,y,0),(x,y,5),.09)
        tube('light',(x,y,5),(x,y,5.37),.29)
        LIGHT((x,y,4.8))
print(write_mesh(str(out/'gallery.mesh')),'triangles')
with (out/'gallery.col').open('w',newline='\n') as f:
    f.write('nograss -28 -26 28 26\npad -28 -26 28 26 0 0\n')
    for x,y,z,a,b,c in BOXES:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,_ in LIGHTS: f.write('light %.2f %.2f %.2f\n'%(x,z,-y))
    for i in range(8): f.write('bay %.3f 0 -21.7 3.14159 0\n'%(5.325+i*2.85))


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
box('pavement',(-28,-74,-.95),(28,26,0))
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
    letters('TICKETS     /     CLUB  ARCHIVE',0,-.16,2.99,.43)
    solid('wood',(-4.7,-.65,.91),(4.7,0,1.03))
    for j in range(7):
        x=-4.05+j*1.35
        cbox('iron',(x-.045,-.22,.96),(x+.045,-.14,2.62),.015)
        if j==6: break
        cbox('teal',(x+.23,-.27,1.22),(x+1.12,-.23,1.98),.016)
        letters(str(1975+8*j),x+.67,-.29,1.48,.21)
        tube('yellow',(x+.67,-.28,1.76),(x+.67,-.31,1.76),.124,seg=32)
    for j in range(41):
        x=-5+j*.25
        beam('ivory' if j%2 else 'teal',(x,-.1,3.37),(x,-1.31,2.91),.246,.065)
        cbox('ivory' if j%2 else 'teal',(x-.123,-1.34,2.75),(x+.123,-1.28,2.94),.02)
# A planted court replaces the beer garden. Keep the public route on the arrivals side.
court_rows=(-10,-28,-46,-64)
court_columns=(9,21)
for y in court_rows:
    for x in court_columns:
        cbox('stone',(x-3.5,y-1.6,0),(x+3.5,y+1.6,.47),.07)
        BOX((x-3.5,y-1.6,0),(x+3.5,y+1.6,.47))
        cbox('soil',(x-3.2,y-1.42,.47),(x+3.2,y+1.42,.49),.02)
        for s in (-1,1):
            cbox('ivory',(x-3.51,y+1.54*s-.105,.44),(x+3.51,y+1.54*s+.105,.56),.04)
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
# Layered boardwalk with a glazed club archive and a ribbed pavilion.
for x in range(-24,1,4):
    for y in (-2.88,3.12):
        cbox('iron',(x-.195,y-.195,.01),(x+.195,y+.195,.34),.025)
        for z in (.35,2.61,3.31):
            cbox('ivory',(x-.162,y-.162,z),(x+.162,y+.162,z+.07),.016)
        for d in (-1,1):
            if -24 <= x+d <= 0:
                beam('wood',(x,y,2.38),(x+d*.94,y,3.34),.10,.11)
    beam('iron',(x,-3.85,3.34),(x,0,4.55),.14,.135)
    beam('iron',(x,3.85,3.34),(x,0,4.55),.14,.135)
for y in (-3.82,3.82):
    tube('iron',(-24.6,y,3.36),(.55,y,3.36),.065,seg=20)
for j in range(6):
    x=-22+j*4
    for z in (.12,.81):
        cbox('ivory',(x-1.83,-2.57,z),(x+1.83,-2.49,z+.047),.012)
    for k in range(16):
        a=x-1.75+k*.226
        cbox('wood',(a,-2.56,.185),(a+.081,-2.495,.785),.016)
    tube('iron',(x,0,4.53),(x,0,3.38),.021)
    tube('teal',(x,0,3.4),(x,0,3.19),.08,.32,seg=24)
    tube('light',(x,0,3.19),(x,0,3.15),.246,seg=24)
for x in (-26,2):
    solid('stone',(x-.19,-71,0),(x+.19,-3.7,2.83))
    for j in range(23):
        y=-5-2.96*j
        cbox('wood',(x-.25,y-.16,0),(x+.25,y+.16,3.14),.036)
        cbox('iron',(x-.27,y-.18,3.1),(x+.27,y+.18,3.2),.04)
    cbox('ivory',(x-.235,-71,2.83),(x+.235,-3.7,2.94),.034)
solid('wood',(-25,-70,0),(1,-69.5,3.92))
for i in range(6):
    x=-22+i*4
    with at(x,-69.4,0,180):
        for j,m in enumerate(('ivory','red','ivory','teal','yellow')):
            tube(m,(0,-.05*j,1.94),(0,-.05*(j+1),1.94),1.42-.27*j,seg=36)
        for k in range(10):
            def star(t):
                r=.64 if t%2==0 else .28
                return (r*math.sin(t*TAU/10),-.27,1.94+r*math.cos(t*TAU/10))
            tri2('yellow',(0,-.27,1.94),star(k),star(k+1))
for y in (-72,-48,-24,18):
    for x in (-25,25):
        if y>0 and x>0: continue
        tube('iron',(x,y,0),(x,y,5),.09)
        tube('light',(x,y,5),(x,y,5.37),.29)
        LIGHT((x,y,4.8))
print(write_mesh(str(out/'gallery.mesh')),'triangles')
with (out/'gallery.col').open('w',newline='\n') as f:
    f.write('nograss -28 -26 28 74\npad -28 -26 28 74 0 0\n')
    # A small canopy over two loose groups of shrubs with grasses along the seat edges.
    for y in court_rows:
        for x in court_columns:
            f.write('plant tree %d .49 %d %.3f out\n'%(x,-y,3.35+.3*math.sin(x+y)))
            for side in (-1,1):
                for dx,dz,r in ((1.05,.26,.48),(1.72,-.51,.43),(2.47,.38,.55)):
                    f.write('pot boxball %.3f .49 %.3f %.3f out\n'%(x+side*dx,-y+side*dz,r))
                for j in range(6):
                    a=x-2.58+j*1.03
                    z=-y+side*(.91+.1*math.sin(a))
                    f.write('plant grass %.3f .49 %.3f %.3f out\n'%(a,z,.61+.15*math.sin(y+a)))
    for x,y,z,a,b,c in BOXES:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n'%(x,z,-b,a,c,-y))
    for x,y,z,_ in LIGHTS: f.write('light %.2f %.2f %.2f\n'%(x,z,-y))
    for i in range(8): f.write('bay %.3f 0 -21.7 3.14159 0\n'%(5.325+i*2.85))


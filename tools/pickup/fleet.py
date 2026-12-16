"""Blender -b -P tools/pickup/fleet.py. Export just the equipment in vehicle coordinates."""
from pathlib import Path
src = Path(__file__).with_name('make_pickup.py')
exec(src.read_text(encoding='utf8').split('# ================================================================== build, check, write')[0])
OUT = os.path.join(ROOT, 'assets', 'fleet')
os.makedirs(OUT, exist_ok=True)

def save(name):
    parts = take()
    assert parts
    write_mesh(name, parts)

def rod(a,b,r=.022,mat=METAL):
    cyl(mat,a,b,r,12)

def case(x,y,z,w,l,h,mat):
    cbox(mat,(x-w,y-l,z),(x+w,y+l,z+h),.034)
    cbox(RUBBER,(x-w-.002,y-l-.002,z+h-.09),(x+w+.002,y+l+.002,z+h-.066),.01)
    for s in (-1,1):
        a=x+s*w*.68
        cbox(METAL,(a-.034,y-l-.012,z+h-.125),(a+.034,y-l,z+h-.04),.006)

# Brush rescue. Twin hose reels, manifold, water tank and a warning bar.
case(0,-1.62,1.065,.735,.47,.74,PAINT)
for s in (-1,1):
    x=s*.375
    rod((x,-2.16,1.48),(x,-2.46,1.48),.275,RUBBER)
    for y in (-2.15,-2.46):
        rod((x,y,1.48),(x,y-.025,1.48),.313,'s_light_red')
        rod((x,y,1.48),(x,y-.043,1.48),.084)
    rod((x,-2.27,.91),(x,-2.27,1.48),.043)
    rod((s*.48,-1.43,1.8),(s*.48,-1.43,1.96))
    cbox('s_light_amber',(s*.68,-1.53,1.93),(s*.035,-1.33,2.035))
case(0,-2.32,.914,.48,.18,.222,DARK)
save('rescue')

# Trail camper with raised sleeping pod, side awning and rear ladder.
case(0,-1.84,1.07,.752,.72,.44,DARK)
cbox(PAINT,(-.938,-2.65,1.43),(.938,-1.06,2.27),.066)
cbox(DARK,(-.955,-2.67,2.25),(.955,.62,2.49),.084)
for s in (-1,1):
    cbox(RUBBER,(s*.936,-2.43,1.71),(s*.96,-1.29,2.11))
    cbox(GLASS,(s*.956,-2.39,1.75),(s*.967,-1.33,2.07))
rod((.949,-2.48,2.29),(.949,.55,2.29),.058)
for x in (-.77,-.34):
    rod((x,-2.68,1.46),(x,-2.68,2.44))
for i in range(5):
    rod((-.77,-2.69,1.51+i*.21),(-.34,-2.69,1.51+i*.21),.017)
save('camper')

# Mobile construction lighting with folded telescoping mast.
case(0,-1.85,1.08,.738,.69,.46,METAL)
for s in (-1,1):
    for i in range(7):
        cbox(DARK,(s*.739,-2.4+i*.12,1.19),(s*.754,-2.35+i*.12,1.43))
rod((0,-1.9,1.54),(0,-1.9,2.04),.11,DARK)
rod((0,-1.9,2.04),(0,-1.9,2.22),.078)
rod((-.74,-1.9,2.21),(.74,-1.9,2.21),.048)
for x in (-.6,-.2,.2,.6):
    cbox(DARK,(x-.176,-2.07,2.14),(x+.176,-1.91,2.41))
    cbox('s_light_lens',(x-.15,-2.08,2.163),(x+.15,-2.068,2.387))
save('lighttower')

def rack():
    for y in (-2.15,-.65,.67):
        for x in (-.71,.71):
            rod((x,y,2.14),(x,y,2.392),.041,RUBBER)
        rod((-.904,y,2.39),(.904,y,2.39),.035)

# Cable maintenance van with an extension ladder and conduit carriers.
rack()
for i in range(2):
    z=2.459+i*.078
    for x in (-.73,-.125):
        cbox(METAL,(x-.023,-2.54,z-.035),(x+.023,1.21,z+.035))
    for j in range(13):
        y=-2.43+j*.287
        rod((-.73,y,z),(-.125,y,z),.015)
for x in (.22,.44,.66):
    rod((x,-2.52,2.509),(x,1.15,2.509),.087,DARK)
    rod((x,-2.55,2.509),(x,-2.5,2.509),.096,'s_light_amber')
save('utility')

# Outside broadcast truck with a shallow parabolic dish and feed horn.
rack()
case(0,-.8,2.41,.77,1.43,.18,DARK)
rod((0,-1.39,2.58),(0,-1.39,2.79),.13)
for i in range(8):
    r=.091*i
    def rim(t):
        return (0,-1.39+t*t*.19,2.77+t*t*.4)
    cyl('s_rim',rim(r),rim(r+.091),max(.003,r),36,False,r+.091)
for a in (0,2.0944,4.1888):
    rod((.695*math.cos(a),-1.29+.298*math.sin(a),2.982-.627*math.sin(a)),(0,-1.109,3.36),.013)
rod((0,-1.14,3.28),(0,-1.075,3.43),.068,DARK)
save('broadcast')

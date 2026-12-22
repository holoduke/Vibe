"""Small unattended stop at the entrance to Bruna Pass.
Rebuild with blender -b --python tools/gasstation/make_bruna_fuel.py.
Blender coordinates are east, north, up. The package uses east, up, south.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_gasstation as g

OUT = Path(g.PKG).parent / 'bruna_fuel'
OUT.mkdir(exist_ok=True)
box, tube, text = g.box, g.cyl, g.text
used = set()
H = g.ASPH


def write(name):
    used.update(g.G)
    g.write_mesh(OUT / name)
    print(name, sum(len(v) // 3 for v in g.G.values()), 'triangles')
    g.G.clear()


def peak(x, y, z, face, scale):
    # A two-colour cut-out of the crater rim on the fascia and pylon.
    def p(a, b):
        a *= scale
        return {'N': (x-a,y), 'S': (x+a,y), 'E': (x,y+a), 'W': (x,y-a)}[face] + (z+b*scale,)
    g.tri('sand', p(-.59,0), p(-.15,0), p(-.12,.51))
    g.tri('ember', p(-.08,0), p(.58,0), p(.07,.55))
    g.tri('ember', p(.0,.11), p(.57,0), p(.37,.32))


def slab():
    # The west verge curves towards the southern exit. Follow it in short
    # spans, crossing the grass/asphalt transition just inside the edge line.
    box('g_asphalt', (-7,-12,-.30), (7,12,H))
    road = []
    for line in (OUT.parents[1] / 'world' / 'bruna.route').read_text().splitlines():
        x, h, z = map(float, line.split())
        road.append((x+1543, 1541-z, h-67.92))
        if z > 1565:
            break

    def verge(y):
        for (x0,y0,h0),(x1,y1,h1) in zip(road,road[1:]):
            if y1 <= y <= y0:
                t = (y-y0)/(y1-y0)
                c = math.hypot(x1-x0,y1-y0)/abs(y1-y0)
                return (x0+t*(x1-x0)-4.21*c, y, h0+t*(h1-h0)-.022)
        raise ValueError('Missing Bruna approach')

    for i in range(-12, 12):
        a, b = verge(i), verge(i+1)
        assert min(a[0], b[0]) > 7
        # The outer edge settles into the road. Keep the apron continuous
        # across the inner edge even where the verge dips below the terrace.
        g.quad('g_asphalt', (7,i,H), a, b, (7,i+1,H))
        # Finish with a shallow taper into the road's crown so that the
        # edge cannot stand proud of the interpolated terrain.
        lip_a = (a[0]+.48,a[1],a[2]-.125)
        lip_b = (b[0]+.48,b[1],b[2]-.125)
        g.quad('g_asphalt', a, lip_a, lip_b, b)
        g.PADS.append((7, i, (a[0]+b[0])*.5, i+1, H, (a[2]+b[2])*.5))
        if i in (-12, 11):
            x,y,h = a if i < 0 else b
            v = [(7,y,H), (x,y,h), (x,y,-.4), (7,y,-.4)]
            g.quad('g_kerb', *(v[::-1] if i < 0 else v))
    # Shallow edging at the back. Both approaches to the pumps stay open.
    box('g_kerb', (-7,-12,H), (-6.77,12,H+.17), True)
    for s in (-1,1):
        box('g_kerb', (-6.8,s*11.74,H), (6.95,s*12,H+.13), True)
    g.PADS.append((-7,-12,7,12,H,H))


def canopy():
    # Cantilevered fascia, steel spine, folded edge and recessed soffit.
    box('carbon', (-4.65,-3.92,4.35), (4.65,3.92,5.04), True)
    box('ember', (-4.68,-3.95,4.38), (4.68,3.95,4.49))
    box('cap', (-4.68,-3.95,5.04), (4.68,3.95,5.12))
    box('roof', (-4.54,-3.81,5.115), (4.54,3.81,5.15))
    box('g_white', (-4.52,-3.79,4.32), (4.52,3.79,4.36))
    for k in range(-7,8):
        box('cap', (k*.6-.012,-3.76,4.307), (k*.6+.012,3.76,4.326))
    for s in (-1,1):
        y = s*1.98
        box('carbon', (-4.35,y-.105,4.20), (4.35,y+.105,4.32))
        box('carbon', (-.145,y-.145,H+.16), (.145,y+.145,4.21), True)
        box('ember', (-.152,y-.152,.31), (.152,y+.152,1.12))
        box('cap', (-.22,y-.22,.21), (.22,y+.22,.32))
        for t in (-1,1):
            # Diagonal braces, and two rows of shielded task lights.
            tube('cap', (0,y,3.27), (t*1.78,y,4.25), .066)
            x = t * 2.67
            box('carbon', (x-.75,y-.52,4.25), (x+.75,y-.18,4.325))
            box('strip', (x-.67,y-.48,4.24), (x+.67,y-.22,4.26))
    for face, x, y, dx, dy in (('E',4.68,0,0,1), ('W',-4.68,0,0,-1),
                               ('N',0,3.95,-1,0), ('S',0,-3.95,1,0)):
        peak(x-2.14*dx,y-2.14*dy,4.575,face,.72)
        text('letter', 'BRUNA', .55, (x-.72*dx,y-.72*dy,4.56), face, .012)
        text('sand', 'FUEL', .55, (x+1.23*dx,y+1.23*dy,4.56), face, .012)


def island():
    box('g_kerb', (-.7,-2.62,H), (.7,2.62,H+.16), True)
    for s in (-1,1):
        tube('g_kerb',(0,s*2.62,H),(0,s*2.62,H+.16),.699,24)
        box('ochre', (s*.69,-2.6,H+.09), (s*.708,2.6,H+.16))
        y = s*2.76
        for x in (-.43,.43):
            tube('carbon',(x,y,H+.16),(x,y,.32),.112)
            tube('ochre',(x,y,.32),(x,y,1.01),.072)
            tube('carbon',(x,y,.67),(x,y,.79),.074)
            g.collide((x-.073,y-.073,H),(x+.073,y+.073,1.04))
        tube('ochre',(-.43,y,1.01),(.43,y,1.01),.071)
        # Recessed safety station on the outer face of each column.
        box('g_red', (-.173,s*2.13,.97), (.173,s*2.21,1.75))
        tube('g_p_red', (0,s*2.30,1.01), (0,s*2.30,1.59), .092)
        tube('g_steel', (0,s*2.30,1.59), (0,s*2.30,1.69), .035)
        box('carbon', (-.08,s*2.27,1.68), (.08,s*2.33,1.717))


def pylon():
    x,y = 7.72,2.2
    box('g_kerb',(x-1.11,y-.55,-.16),(x+1.11,y+.55,.22),True)
    box('carbon',(x-.85,y-.16,.19),(x+.85,y+.16,3.94),True)
    box('ember',(x-.88,y-.184,3.94),(x+.88,y+.184,4.04))
    for s,face in ((1,'N'),(-1,'S')):
        f = y+s*.18
        box('cap',(x-.76,f,.54),(x+.76,f+s*.016,.60))
        peak(x,f,3.12,face,1.18)
        text('letter','BRUNA',.394,(x,f,2.74),face,.012)
        for z,grade,value,mat in ((2.18,'95','1.879','letter'),(1.63,'98','1.989','sand'),(1.08,'D','1.679','diesel')):
            text(mat,grade,.284,(x+s*.526,f,z),face,.012)
            text(mat,value,.372,(x-s*.212,f,z),face,.012)
        text('letter','24 H',.271,(x,f,.73),face,.012)
    for s in (-1,1):
        tube('carbon',(x,s*.91+y,H),(x,s*.91+y,.8),.076)
        tube('ochre',(x,s*.91+y,.62),(x,s*.91+y,.74),.079)


slab()
canopy()
island()
pylon()
write('stop.mesh')
g.dispenser(0,0,1)
write('dispenser.mesh')

# Retain a recognisable covered pump while the detailed model is unloaded.
box('g_asphalt', (-7,-12,-.27), (7,12,H))
box('carbon', (-4.65,-3.92,4.35), (4.65,3.92,5.09))
box('ember', (-4.7,-3.96,4.37), (4.7,3.96,4.53))
for y in (-1.98,1.98):
    box('carbon', (-.16,y-.16,H), (.16,y+.16,4.35))
box('carbon', (6.87,2.04,H), (8.57,2.36,4.03))
box('g_white', (-.33,-.55,H+.16), (.33,.55,2.53))
write('distant.mesh')

with (OUT / 'stop.col').open('w', encoding='ascii', newline='\n') as f:
    for lo,hi in g.COL:
        f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' %
                (lo[0],lo[2],-hi[1],hi[0],hi[2],-lo[1]))
    for x0,y0,x1,y1,h0,h1 in g.PADS:
        f.write('pad %.3f %.3f %.3f %.3f %.3f %.3f\n' % (x0,-y1,x1,-y0,h0,h1))
    f.write('nograss -7.2 -12.2 7.3 12.2\n')
    for i in range(-12,12,4):
        f.write('nograss 7 %d %.3f %d\n' % (-i-4, g.PADS[i+15][2], -i))
    f.write('shelter -4.65 -3.92 4.65 3.92 5.15 2\n')
    for x in (-2.67,2.67):
        for y in (-1.98,1.98):
            f.write('light %.2f 4.04 %.2f\n' % (x,y))

with (OUT / 'stop.paint').open('w', encoding='ascii', newline='\n') as f:
    f.write('vibe-paint 1\nwear_seed 4129\n')
    for s in (-1,1):
        for x in (1.12*s,4.78*s):
            f.write('line %.2f .06 -3.8 %.2f .06 3.8 .10 white wear .19\n' % (x,x))
    # The central hatching is shared by the two pump lanes.
    for z in (-4.65,4.65):
        for x in (-.58,-.18,.22):
            f.write('line %.2f .06 %.2f %.2f .06 %.2f .14 white wear .22\n' %
                    (x,z-.43,x+.36,z+.43))

# Use the parent station's dispenser finishes, including the lit controls.
manifest = """vibe-place 2
id bruna_fuel
version 1
places fuel.places
box plot -7 -12 20 12 top 5.2
stream far distant.mesh read 1800 free 2100
stream base stop.mesh read 580 free 680
stream pump dispenser.mesh read 200 free 270
level near in 135 out 175 draw base:* pump:*
level middle in 440 out 510 draw base:*
level far draw far:*
col stop.col
paint stop.paint
material carbon -5 0.045 0.058 0.062
material roof -5 0.26 0.27 0.28
material cap -5 0.54 0.56 0.57
material ochre -1 0.96 0.59 0.035
material strip -1 1 0.96 0.88 glow 3 2.7 2.3
material ember -1 0.97 0.15 0.025 glow 0.90 0.095 0.008 night lamp 0 1
material sand -1 1 0.63 0.14 glow 1.24 0.68 0.12 day
material letter -1 1 0.94 0.86 glow 1.35 1.27 1.11 day
material diesel -1 0.25 0.83 0.46 glow 0.21 1 0.47 day
"""
for raw in (Path(g.PKG) / 'place.pkg').read_text(encoding='utf-8').splitlines():
    if raw.startswith('material ') and raw.split()[1] in used:
        manifest += raw+'\n'
missing = used - {line.split()[1] for line in manifest.splitlines() if line.startswith('material ')}
assert not missing, missing
# Follow this bake with tools/roadside_cafes/make_art.py to add Caldera.
(OUT / 'place.pkg').write_text(manifest, encoding='ascii', newline='\n')

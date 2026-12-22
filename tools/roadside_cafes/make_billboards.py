"""Blender -b --python tools/roadside_cafes/make_billboards.py

Double-sided island advertisements. The art shares the cafe print sheet.
Positions are metres in the home chart from vibe_roadbake --at.
"""
import math
import sys
from pathlib import Path
from math import cos, sin, tau

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'gasstation'))
import make_gasstation as g

# id, foundation centre, height to panel, two prints, type, colours
SITES = [
    ('poppy', (-1829, 53.33, 265), 3.25, (1, 0), 'POPPY', 'DONUTS',
     'FRESH   ALL   DAY', 'georgiab.ttf', (.34,.012,.033), (1,.31,.26)),
    ('ember', (1194, 57.91, -2130), 5.12, (3, 4), 'PINE &', 'EMBER',
     'GRILL   /   TAPROOM', 'georgiab.ttf', (.012,.066,.048), (1,.46,.075)),
    ('tide', (2023, 34.68, 4890), 5.50, (6, 15), 'TIDE', 'CLUB',
     'FRESH   JUICE   /   BAR', 'arialbi.ttf', (.009,.046,.086), (.062,.81,.76)),
]
W, H = 4.82, 3.88
LAMPS = (-3.7,-1.25,1.25,3.7)
MAT = {
    'print': '54 1 1 1 own .14 .13 .12 nolod clean',
    'ivory': '-1 1 .86 .55 glow 1 .81 .59 night lamp .16 1.15 nolod clean',
    'ink': '-1 .012 .016 .024 nolod clean',
    'metal': '-5 .075 .094 .11',
    'edge': '-2 .37 .42 .45',
    'concrete': '28 .73 .72 .67 tile 1.65',
    'lens': '-1 1 .84 .60 glow 2.4 1.74 1.02 night lamp 0 1',
}
g.STRUCT.update(MAT)
g.STRUCT.update(('field','accent'))
box, rod = g.box, g.cyl


def write(name, data):
    (folder / name).write_text(data.rstrip()+'\n', encoding='ascii', newline='\n')


def export(name):
    g.write_mesh(folder / name)
    print(folder.name, name, sum(len(verts)//3 for verts in g.G.values()), 'triangles')
    g.G.clear()


# The same design faces both directions. Rotate the reverse side through
# 180 degrees about the upright axis, including its type and texture UVs.
def pt(x, z, depth):
    return Vector((side*x, -side*depth, base+z))


def panel(key, x, z, w, h, depth):
    g.quad(key, pt(x-w/2,z-h/2,depth), pt(x+w/2,z-h/2,depth),
           pt(x+w/2,z+h/2,depth), pt(x-w/2,z+h/2,depth))


def picture(tile):
    # Leave the atlas padding and trim the irregular print border.
    for u,v in ((0,1),(1,1),(1,0),(0,1),(1,0),(0,0)):
        uv = ((512*(tile%4)+22+468*u)/2048, (512*(tile//4)+22+468*v)/2048)
        g.G.setdefault('print',[]).append((pt(-4.68+3.60*u,3.74-3.60*v,.253),
                                          Vector((0,-side,0)),uv))


def lettering(key, words, centre, width, height, face, depth):
    # Fit the outline, not the advance width. Flat triangles retain the
    # counters in the letters without modelling invisible backs and sides.
    cu = bpy.data.curves.new('type','FONT')
    font = Path('C:/Windows/Fonts') / face
    if font.exists():
        cu.font = bpy.data.fonts.load(str(font), check_existing=True)
    cu.body = words
    cu.resolution_u = 4
    cu.space_character = 1.08 if height>.5 else 1.21
    obj = bpy.data.objects.new('type',cu)
    bpy.context.scene.collection.objects.link(obj)
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    mesh.calc_loop_triangles()
    assert mesh.loop_triangles, words
    xlo,xhi = min(v.co.x for v in mesh.vertices), max(v.co.x for v in mesh.vertices)
    ylo,yhi = min(v.co.y for v in mesh.vertices), max(v.co.y for v in mesh.vertices)
    def point(i):
        p = mesh.vertices[i].co
        return pt(centre[0]+width*((p.x-xlo)/(xhi-xlo)-.5),
                  centre[1]+height*((p.y-ylo)/(yhi-ylo)-.5),depth)
    for tri in mesh.loop_triangles:
        a,b,c = (point(i) for i in tri.vertices)
        if (b-a).cross(c-a).y*side>0:
            b,c = c,b
        g.tri(key,a,b,c)
    bpy.data.meshes.remove(mesh)
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.curves.remove(cu)


def face(tile):
    panel('field',0,H/2,2*W-.12,H-.12,.224)
    panel('accent',-2.88,1.94,3.71,3.71,.238)
    picture(tile)
    cx = 1.86
    panel('accent',cx,3.57,5.08,.046,.245)
    panel('accent',cx,.33,5.08,.046,.245)
    # A knockout strip and a pair of flanking four-point stars.
    panel('accent',cx,.79,4.14,.55,.245)
    for x in (-.57,4.29):
        for j in range(8):
            def tip(k):
                r = .22 if k%2==0 else .058
                return pt(x+r*cos(tau*k/8),.79+r*sin(tau*k/8),.25)
            g.tri('ivory',pt(x,.79,.25),tip(j),tip(j+1))
    lettering('ivory',title,(cx,2.88),4.98, .93, font,.251)
    lettering('ivory',second,(cx,1.74),5.04, .94, font,.251)
    lettering('ink',tag,(cx,.79),3.64,.265,'arialbd.ttf',.265)


def emblem():
    # A silhouette visible above the rim from both approaches.
    z = base+H+.46
    if name=='poppy':
        # Ring of glazed pastry with a sugar stripe and scattered sprinkles.
        for j in range(40):
            a,b = tau*j/40,tau*(j+1)/40
            for key,lo,hi in [('accent', .33,.87), ('ivory',.76,.81)]:
                def p(angle,r):
                    return (r*cos(angle),-side*(.10 if key=='accent' else .116),z+r*sin(angle))
                g.quad2(key,p(a,lo),p(a,hi),p(b,hi),p(b,lo))
                if key=='accent' and side==1:
                    for r in (lo,hi):
                        x,y = p(a,r),p(b,r)
                        g.quad2('metal',x,y,(y[0],.10,y[2]),(x[0],.10,x[2]))
        for j in range(15):
            a = tau*j/15
            x,h = (.55+.06*cos(5*a))*cos(a),z+(.55+.06*cos(5*a))*sin(a)
            dx,dz = .077*cos(j*2.7),.077*sin(j*2.7)
            rod('ivory' if j%3 else 'ink',(x-dx,-side*.14,h-dz),(x+dx,-side*.14,h+dz),.028,6)
    elif name=='ember':
        for x,s in [(-1.04,.71),(0,1.),(1.04,.77)]:
            for j in range(3):
                w = (.68-.12*j)*s
                b = z-.54+j*.44*s
                g.tri('accent',pt(x-w,b-base,.08),pt(x+w,b-base,.08),pt(x,b-base+.93*s,.08))
    else:
        # A striped sunset over breaking waves.
        for i in range(7):
            h = i*.175
            w = math.sqrt(1.14**2-h*h)
            panel('sun',0,H+h+.08,2*w,.13,.06)
        for i in range(-2,3):
            x=i*.67
            g.quad('accent',pt(x-.4,H-.04,.10),pt(x+.10,H-.04,.10),
                   pt(x+.39,H+.29,.10),pt(x-.12,H+.18,.10))


def structure():
    box('concrete',(-.76,-.72,-2.),(.76,.72,.68))
    rod('metal',(0,0,.68),(0,0,base),.386,16,r1=.30)
    box('metal',(-4.18,-.21,base-.24),(4.18,.21,base+.02))
    for sign in (-1,1):
        rod('metal',(0,0,base-1.42),(3.25*sign,0,base-.11),.093,8)
    box('metal',(-W,-.21,base),(W,.21,base+H))
    for dz in (0,H):
        box('edge',(-W-.036,-.266,base+dz-.045),(W+.036,.266,base+dz+.045))
    for x in (-W,W):
        box('edge',(x-.044,-.265,base),(x+.044,.265,base+H))


def fittings():
    box('edge',(-.55,-.55,.68),(.55,.55,.75))
    for j in range(8):
        x,y = .47*cos(j*tau/8),.47*sin(j*tau/8)
        rod('metal',(x,y,.75),(x,y,.83),.06,6)
    for dz in (.78,base-1.41,base-.32):
        rod('edge',(0,0,dz),(0,0,dz+.075),.405,16)
    for sign in (-1,1):
        # Floodlight brackets and shaded lamps on both faces.
        for x in LAMPS:
            h = base+H
            rod('metal',(x,sign*.08,h),(x,sign*.71,h+.22),.042,8)
            box('metal',(x-.32,sign*.60,h+.12),(x+.32,sign*.86,h+.27))
            box('lens',(x-.27,sign*.625,h+.102),(x+.27,sign*.83,h+.124))
        for j in range(11):
            x = j*.93-4.65
            rod('metal',(x,sign*.25,base),(x,sign*.284,base),.027,6)


for name,(x,y,z),base,tiles,title,second,tag,font,field,accent in SITES:
    folder = Path(g.PKG).parent / ('billboard_'+name)
    folder.mkdir(exist_ok=True)
    MAT['field'] = '-1 %g %g %g own .006 .004 .004 nolod clean' % field
    MAT['accent'] = '-1 %g %g %g glow %.3f %.3f %.3f night lamp .18 1.12 nolod clean' % (*accent,*accent)
    if name=='tide':
        MAT['sun'] = '-1 1 .26 .064 glow 1 .28 .046 night lamp .16 1.1 nolod clean'
    structure()
    for side,tile in zip((1,-1),tiles):
        face(tile)
        emblem()
    export('board.mesh')
    fittings()
    export('fittings.mesh')
    write('board.col',f"""box -.76 -2 -.72 .76 .68 .72
box -.38 .68 -.38 .38 {base} .38
box -4.86 {base} -.27 4.86 {base+H:.3f} .27
box -4.18 {base-.24:.3f} -.21 4.18 {base} .21
nograss -.80 -.76 .80 .76
""" + '\n'.join(f'lightin {lx} {base+H+.075:.3f} {s*.74:.2f} .74 spot 0 -1 {-s*.27:.2f} 30 55 night'
                 for s in (-1,1) for lx in LAMPS))
    # Keep the existing slope. Only the footing needs a bare patch.
    write('board.places',f"""place {folder.name}
  shape rect {x-5} {z-1} {x+5} {z+1}
  at {x} {y} {z}
  clear trees 5
  clear rocks 1.5
  clear props 1.5""")
    write('place.pkg',f"""vibe-place 2
id {folder.name}
version 1
places board.places
box plot -5 -1 5 1 top {base+H+1.5:.2f}
stream board board.mesh read 850 free 980
stream hardware fittings.mesh read 175 free 205
level near in 125 out 150 draw board:* hardware:*
level far draw board:*
col board.col
roomlights 85 120
""" + '\n'.join('material '+k+' '+v for k,v in sorted(MAT.items())))

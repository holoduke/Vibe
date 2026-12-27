"""Westvale side-loader on the common steel truck chassis.
Run Blender -b --python tools/recycling/make_collection.py.
Authoring space uses +Y forward, Z up. Groups are joint.material.
"""
import sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
OUT=ROOT/'levels/city/places/recycling'


def part(m,x,y,z,w,d,h,r=0):
    a,b=(x-w/2,y-d/2,z-h/2),(x+w/2,y+d/2,z+h/2)
    if r: cbox(m,a,b,r)
    else: box(m,a,b)


def label(body,x,y,z,height,turn=0):
    font=bpy.data.curves.new('mark','FONT')
    font.body=body
    font.align_x=font.align_y='CENTER'
    font.resolution_u=3
    obj=bpy.data.objects.new('lettering',font)
    bpy.context.collection.objects.link(obj)
    mesh=obj.to_mesh()
    mesh.calc_loop_triangles()
    with at(x,y,z,turn):
        for f in mesh.loop_triangles:
            tri('white',*((mesh.vertices[i].co.x*height/.69,0,mesh.vertices[i].co.y*height/.69) for i in f.vertices))
    obj.to_mesh_clear()
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.curves.remove(font)


def body():
    with zone('body'):
        part('iron',0,-2.03,1.27,2.38,2.69,.32,.045)
        part('green',0,-2.06,1.49,2.46,2.73,.27,.055)
        part('iron',0,-1.51,1.81,1.98,1.34,.14)
        # Recessed open hopper and rolled sides, with the packing chamber behind.
        for s in (-1,1):
            x=s*1.12
            part('green',x,-2.06,2.24,.21,2.72,1.4,.046)
            part('white',x,-2.06,2.94,.26,2.73,.12,.029)
            part('green',x,-2.73,3.025,.18,1.24,.24,.046)
            part('yellow',s*1.232,-2.04,1.67,.028,2.65,.105)
            part('dark',s*.99,-2.11,1.98,.058,2.32,.81)
            for i in range(7):
                part('white',s*1.25,-.89-.38*i,1.67,.018,.22,.07)
            for i in range(4):
                part('green',s*1.23,-.83-i*.82,1.95,.067,.068,.38,.012)
            for i in range(3):
                part('metal',s*1.235,-3.22+i*.099,2.49,.044,.035,.68)
            if s<0:
                label('WESTVALE',-1.238,-1.98,2.59,.208,-90)
                label('RESOURCE   RECOVERY',-1.238,-1.98,2.313,.098,-90)
            else:
                # The lift travels over the forward half of the right side.
                label('WEST',1.239,-2.548,2.634,.161,90)
                label('VALE',1.239,-2.548,2.44,.161,90)
                for i in range(3):
                    beam('yellow',(1.24,-2.82+.208*i,2.09),(1.24,-2.68+.208*i,2.29),.076,.042,0)
            part('iron',s*1.10,-3.415,1.27,.256,.14,.49,.038)
            for z,c in [(1.19,'red'),(1.34,'orange')]:
                part(c,s*1.10,-3.49,z,.184,.042,.113,.015)
            tube('metal',(s*.94,-3.23,3.02),(s*.94,-3.23,3.32),.072,seg=12)
        part('green',0,-.806,2.21,2.19,.15,1.37,.038)
        part('green',0,-2.76,3.074,2.26,1.31,.174,.075)
        for i in range(5): part('metal',-.82+i*.41,-2.78,3.164,.036,1.16,.038)
        part('dark',0,-3.41,1.008,2.55,.18,.18,.026)
        part('yellow',0,-3.51,1.019,.58,.035,.141,.009)
        # Hydraulic lift rails, fixed pivots and protective cage.
        for y in (-2.03,-1.03):
            part('iron',1.307,y,2.04,.16,.13,2.21,.021)
            part('metal',1.379,y,2.01,.04,.06,2.02,.009)
            part('orange',1.312,y,1.10,.202,.165,.235,.023)
        part('orange',1.285,-1.53,3.092,.186,1.18,.15,.025)
        for j in range(4):
            part('iron',-1.271,-3.08,1.65+.307*j,.096,.46,.042)
        for j in (-3.29,-2.87):
            tube('metal',(-1.30,j,1.47),(-1.30,j,2.98),.029,seg=8)
        # Warning bar sits on the chassis cab.
        part('dark',0,.23,2.54,1.56,.225,.08,.019)
    for s,name in [(-1,'flashA'),(1,'flashB')]:
        with zone(name):
            part('amber',s*.58,.23,2.624,.416,.192,.13,.034)
            tube('amber',(s*.94,-3.23,3.32),(s*.94,-3.23,3.48),.116,seg=16)
            part('amber',s*1.10,-3.502,1.475,.15,.033,.062)
    with zone('hatch'):
        part('green',0,-3.394,2.29,2.124,.195,1.49,.074)
        part('dark',0,-3.507,2.32,1.88,.059,.76,.018)
        label('KEEP   CLEAR',0,-3.546,2.42,.185)
        label('FREQUENT   STOPS',0,-3.547,2.147,.099)
        for s in (-1,1):
            tube('metal',(.69*s,-3.418,3.032),(.99*s,-3.418,3.032),.112)
            for i in range(6):
                a=s*(.02+.164*i)
                beam('yellow' if i%2 else 'red',(a,-3.50,1.88),(a+.119*s,-3.50,1.668),.119,.045,0)
    with zone('press'):
        part('metal',0,-.956,2.205,1.925,.197,1.13,.044)
        for i in range(6): part('iron',-.79+.315*i,-1.063,2.17,.063,.078,.782)
    with zone('load'):
        rng=random.Random(741)
        for i in range(32):
            blob(rng.choice(('paper','dark','iron','green')), (rng.uniform(-.8,.8),rng.uniform(-3.11,-2.33),
                 rng.uniform(1.69,2.28)),.262,.273,.286,i,8,4)
        # A compressed layer of sacks supports the loose bags as they slide out.
        for i in range(7):
            for j in range(3):
                blob(rng.choice(('dark','dark','iron','paper')),
                     (-.795+.259*i+rng.uniform(-.041,.041),-3.09+.311*j+rng.uniform(-.031,.031),1.79),
                     .213,.236,.245,210+i*3+j,8,4,.18,-.9)


def lift():
    # The telescoping ram and reach beam have a unit stroke in their own frames.
    with zone('ram'):
        for y in (-.48,.48):
            tube('metal',(0,y,0),(0,y,1),.046,seg=12)
    with zone('carriage'):
        part('orange',0,0,0,.225,1.10,.31,.033)
        for y in (-.49,.49): part('dark',0,y,0,.247,.18,.364,.02)
    with zone('reach'):
        for y in (-.436,.436):
            part('orange',.26,y,0,.52,.111,.145)
            part('metal',.746,y,0,.51,.074,.091)
    with zone('wrist'):
        for y in (-.436,.436):
            tube('iron',(0,y-.071,0),(0,y+.071,0),.132,seg=18)
            tube('metal',(0,y-.084,0),(0,y+.084,0),.068,seg=16)
    for s,name in [(-1,'jawA'),(1,'jawB')]:
        with zone(name):
            part('orange',0,s*.351,0,.757,.096,.126,.017)
            part('dark',0,s*.302,0,.60,.025,.096,.009)
            for x in (-.337,.337):
                part('orange',x,s*.3,0,.084,.144,.123,.014)


def bin_parts():
    # The bin stays in the same frame throughout the pickup. Handle and wheels
    # are on the pavement side. Rubber wheels meet the ground at zero.
    with zone('bin'):
        for i in range(4):
            corners=[(-1,-1),(1,-1),(1,1),(-1,1)]
            def edge(j,z):
                a,b=corners[j%4]
                return (a*(.216+z*.063),b*(.218+z*.063),z)
            quad2('plastic',edge(i,.068),edge(i+1,.068),edge(i+1,.963),edge(i,.963))
        part('dark',0,0,.108,.438,.444,.079)
        for s in (-1,1):
            part('plastic',s*.273,0,.937,.045,.604,.086,.009)
            part('plastic',0,s*.274,.937,.545,.044,.088,.009)
            part('plastic',.269,s*.216,.93,.105,.061,.127,.013)
            part('plastic',-.281,s*.16,.84,.026,.057,.118,.008)
            tube('dark',(.195,s*.198,.104),(.195,s*.274,.104),.106,seg=20)
            tube('metal',(.195,s*.273,.104),(.195,s*.279,.104),.046,seg=16)
        tube('dark',(.309,-.286,.982),(.309,.286,.982),.025)
        part('paper',-.256,0,.637,.042,.171,.128,.004)
        for j in range(7): part('iron',-.279,-.062+j*.019,.64,.004,.006+.002*(j%3),.084)
    with zone('lid'):
        part('lid',0,0,.989,.62,.617,.059,.021)
        part('lid',.005,0,1.025,.513,.519,.056,.025)
        for j in (-.168,0,.168):
            part('lid',.051,j,1.054,.344,.03,.021,.008)
        part('dark',-.31,0,1.006,.052,.195,.037,.008)
    with zone('bag'):
        blob('dark',(0,0,0),.217,.221,.214,321,11,7,.116)
        tube('dark',(0,0,.123),(.019,.03,.234),.048,.072,seg=8)
        blob('paper',(.064,.066,-.139),.144,.137,.117,23,7,5)


body()
lift()
bin_parts()
print('Westvale collection:',write_mesh(str(OUT/'collection.mesh')),'triangles in',len(G),'groups')

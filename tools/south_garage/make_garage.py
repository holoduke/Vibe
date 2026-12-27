"""Southside Auto Repair. Blender 5.3, background mode.
Game coordinates in metres. +X runs from the highway through the service bay.
"""
from pathlib import Path
import sys
from math import sin, cos, pi

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/fire_station'))
from make_station import face, solid, box, tube, sign, groups, cols
OUT = ROOT/'levels/city/places/south_garage'


def arrow(x,z,y,dx,dz,size=1,mat='white'):
    def p(a,b):
        return (x+size*(a*dx-b*dz),y,z+size*(b*dx+a*dz))
    face(mat,[p(1,0),p(.05,-.8),p(.05,.8)])
    face(mat,[p(.05,.26),p(.05,-.26),p(-1,-.26),p(-1,.26)])


def wrench(x,y,z,r):
    # The white spanner on both signs matches the map.
    def p(a,b):
        return (x,y+a*r,z+b*r)
    tube('lit',p(-.48,-.48),p(.23,.23),r*.135)
    for a,rad in [(-.45,.19),(.24,.30)]:
        tube('lit',p(a,a),(x-.045,y+a*r,z+a*r),r*rad,24)
    tube('blue',(x-.046,y-.45*r,z-.45*r),(x-.055,y-.45*r,z-.45*r),r*.085)
    tube('blue',(x-.046,y+.43*r,z+.43*r),(x-.055,y+.43*r,z+.43*r),r*.227)


def forecourt(near):
    box('slab',0,-.4,0,52,.8,48,True)
    box('slab',0,-4.75,0,51.9,8,47.9,True)
    cols.extend(['pad -26 -24 26 24 0 0 open','nograss -26.4 -24.4 26.4 24.4','gate -26 0 0'])
    # Clear return lane on both sides. Retain the downhill edge of the pad.
    for z in (-23.75,23.75):
        box('wall',0,.26,z,51.86,.52,.45,True)
        box('blue',0,.55,z,51.85,.06,.47)
    box('wall',25.7,.48,0,.5,.96,47,True)
    for s in (-1,1):
        box('slab',-25.7,.21,14.55*s,.48,.42,18.1,True)
        box('yellow',-25.7,.44,14.55*s,.49,.04,18.1)
    # Pylon at the road end of the apron.
    box('ink',-23.6,3.55,7.2,.64,7.1,1.05,True)
    box('blue',-23.6,6.12,7.2,.87,3.55,3.65,True)
    box('strip',-23.6,7.93,7.2,.9,.09,3.68)
    box('yellow',-23.6,3.88,7.2,.86,.92,3.63)
    if not near:
        return
    wrench(-24.08,6.24,7.2,2.14)
    sign("REPAIRS",-24.055,3.91,7.2,.624,'ink')
    for s in (-1,1):
        for x in (-21,21):
            z=s*20.8
            tube('roof',(x,0,z),(x,6.9,z),.114)
            solid(x,3.45,z,.24,6.9,.24)
            box('ink',x,6.95,z,1.22,.19,.61)
            box('lamp',x,6.84,z,1.13,.06,.56)
            cols.append(f'light {x} 6.7 {z}')
        for i in range(7):
            box('white',-10+i*3.35,.007,s*20,.094,.012,5.1)
    # A loop leads back to the same road. No kerbs across the threshold.
    for x,z,dx,dz in [(-21,0,1,0),(-13,0,1,0),(13,0,1,0),(19,-7,0,-1),
                       (9,-13,-1,0),(-7,-13,-1,0),(-18,-9,0,1)]:
        arrow(x,z,.018,dx,dz,1.25)
    for x in (-10.9,10.9):
        box('ink',x,.006,0,.38,.012,8.2)
        for i in range(62):
            box('steel',x,.014,-4+i*.13,.36,.01,.042)
    for x in range(-23,25,6):
        box('roof',x,.004,-15,.016,.008,16)
    for i in range(15):
        z=-21+i*3
        box('yellow' if i%2 else 'ink',25.432,.61,z,.04,.45,2.95)


def metal_roof(near,x,z,width,depth,base,top,panels):
    # The fascia encloses a solid deck. Its top is the walkable surface.
    box('roof',x,top-.045,z,width,.09,depth)
    solid(x,(base+top)/2,z,width,top-base,depth)
    if not near:
        return
    # Folded metal edges and standing seams, all passive even at night.
    for s in (-1,1):
        box('steel',x,top,z+s*(depth/2-.046),width,.044,.092)
        box('steel',x+s*(width/2-.046),top,z,.092,.044,depth-.184)
    for i in range(1,panels):
        box('steel',x+width*(i/panels-.5),top+.015,z,.036,.054,depth-.184)


def shell(near):
    # Ribbed steel canopy and the lit transom above the open bay.
    for s in (-1,1):
        box('wall',0,2.95,s*5.45,18,5.9,.31,True)
        box('blue',0,.64,s*5.45,18.05,1.28,.39)
        box('ink',0,1.32,s*5.45,18.05,.08,.42)
        for x in (-8.82,8.82):
            box('roof',x,2.83,s*4.97,.64,5.66,.83,True)
            box('blue',x,1.87,s*4.97,.68,3.74,.87)
        box('roof',s*8.83,5.34,0,.42,1.08,9.28,True)
        box('strip',9.073*s,4.87,0,.08,.1,8.92)
    box('roof',0,6.02,0,19.5,.4,11.86)
    box('blue',0,6.51,0,19.52,1.34,11.93)
    metal_roof(near,0,0,19.63,12.01,5.82,7.23,32)
    box('yellow',0,5.837,0,19.59,.094,12.02)
    # The parts counter has a glazed front, an outside door and a lower roof.
    box('wall',.3,2.12,12.48,17.4,4.24,.27,True)
    box('wall',8.85,2.12,9,.31,4.24,7,True)
    box('roof',.3,4.34,9,18.1,.38,7.76)
    metal_roof(near,.3,9,18.26,7.9,4.15,4.94,30)
    box('blue',.3,4.61,9,18.18,.56,7.82)
    box('wall',-8.28,.49,9.88,.3,.98,5.12,True)
    box('glass',-8.28,2.26,9.88,.08,2.56,5.12,True)
    box('ink',-8.28,3.89,9,.36,.7,7,True)
    for z in (5.84,7.42,12.4):
        box('blue',-8.28,1.8,z,.41,3.6,.24,True)
    cols.extend(['shelter -9 -5.45 9 5.45 5.82 10','shelter -8.4 5.5 9 12.6 4.15 10',
                 'lightin -5 5.35 0 1.6','lightin 5 5.35 0 1.6','lightin -4 3.75 9 1.2'])
    if not near:
        return
    wrench(-9.813,6.54,-4.94,.81)
    sign("SOUTHSIDE",-9.8,6.56,-2.14,.774,'lit')
    sign("AUTO REPAIR",-9.8,6.56,2.69,.75,'lit')
    sign("DRIVE THROUGH",-9.065,5.372,0,.518,'yellow')
    sign("PARTS",-8.827,4.616,9.04,.454,'lit')
    for i in range(30):
        x=-8.68+i*.592
        box('blue',x,3.52,-5.64,.077,4,.09)
    for s in (-1,1):
        for x in (-8.82,8.82):
            z=s*4.97
            for i in range(5):
                box('yellow',x,.24+i*.32,z,.71,.156,.9)
            x*=1.104
            tube('yellow',(x,0,z),(x,1.13,z),.134)
            tube('ink',(x,.71,z),(x,.91,z),.141)
            solid(x,.57,z,.28,1.14,.28)
        for i in range(8):
            box('steel',-7.9+2.25*i,3,s*5.185,.18,5.68,.22)
    for x in (-7.92,-3.96,0,3.96,7.92):
        box('roof',x,5.657,0,.18,.31,10.6)
        for s in (-1,1):
            box('ink',x,5.45,s*2.35,.54,.11,3.65)
            box('lamp',x,5.367,s*2.35,.44,.066,3.52)
    # Office desk, window mullions, dispatch board and customer seating.
    for z in (8.7,9.92,11.14):
        box('roof',-8.28,2.26,z,.18,2.6,.072)
    box('blue',-3.1,.55,9,.78,1.1,5.1,True)
    box('wall',-3.1,1.14,9,.97,.12,5.3)
    box('ink',-3.18,1.56,9,.12,.58,.86)
    for z in (7.5,9,10.5):
        box('lamp',-4,4.094,z,4.2,.06,.31)
    for x in (-6.5,-5.6,-4.7):
        box('ink',x,.32,11.87,.76,.58,.78,True)
        box('red',x,.65,11.87,.75,.13,.78)
        box('red',x,1,12.17,.77,.71,.16,True)
    box('blue',3.3,1.47,9,.61,2.94,5.5,True)
    for i in range(6):
        box('ink',2.93,.36+i*.465,9,.14,.08,5.47)
    sign("SOUTHSIDE",2.84,2.67,9,.44,'lit')


def equipment():
    # The lift arms park entirely outside the floor markings.
    box('roof',0,.006,0,9,.012,5.25)
    for s in (-1,1):
        box('yellow',0,.018,s*2.6,9,.015,.11)
        box('slab',0,.02,s*.89,8.6,.02,.56)
        for i in range(-4,5):
            box('yellow',i,.024,s*2.37,.13,.024,.37)
        for end in (-4.44,4.44):
            box('yellow',end,.018,1.56*s,.122,.016,2.1)
        z=s*3.59
        box('ink',0,.12,z,1.44,.24,1.1,True)
        box('blue',0,2.23,z,.65,4.32,.56,True)
        box('steel',0,2.17,z-.285*s,.136,4.32,.072)
        box('strip',-.337,3.54,z,.062,1.39,.38)
        box('yellow',0,.56,z,.76,.62,.65)
        for a in (-1,1):
            tube('yellow',(a*.12,.34,z),(a*1.72,.34,z-.5*s),.125)
            tube('ink',(a*1.72,.24,z-.5*s),(a*1.72,.48,z-.5*s),.161)
        box('ink',-.386,1.44,z,.18,.51,.36)
        for i,m in enumerate(['red','strip']):
            tube(m,(-.47,1.35+.18*i,z),(-.49,1.35+.18*i,z),.055)
        # Workbench and wall-mounted toolboard.
        z=s*4.76
        box('red',-4.25,.515,z,3.6,.98,.79,True)
        box('steel',-4.25,1.036,z,3.78,.082,.97)
        for j in range(5):
            for x in (-5.1,-3.39):
                box('ink',x,.18+j*.172,z-s*.404,1.6,.019,.042)
                box('steel',x,.242+j*.172,z-s*.434,.823,.041,.069)
        box('ink',-4.25,1.904,z+.31*s,3.65,1.4,.15)
        for i in range(14):
            x=-5.74+.225*i
            tube('steel',(x,1.62+.04*(i%4),z+.16*s),(x,2.32,z+.16*s),.033,8)
            tube('yellow' if i%2 else 'red',(x,1.56+.04*(i%4),z+.16*s),
                 (x,1.86+.04*(i%4),z+.16*s),.069,8)
        box('lamp',-4.25,2.68,z,3.58,.08,.23)
        for i in range(3):
            x=3.63+i*.94
            solid(x,.57,z,.81,1.14,.81)
            for k in range(4+i%2):
                tube('tyre',(x,.014+k*.231,z),(x,.23+k*.231,z),.403,24)
            y=(4+i%2)*.231
            tube('steel',(x,y,z),(x,y+.01,z),.245,20)
            tube('ink',(x,y+.01,z),(x,y+.014,z),.16,20)
        box('blue',3.3,3.01,z+.37*s,5.19,.966,.14)
        box('strip',3.3,3.44,z+.294*s,5.21,.06,.021)
    box('blue',0,4.526,0,.65,.34,7.77,True)
    box('ink',-.347,4.526,0,.06,.48,6)
    sign("STOP IN YELLOW BAY",-.401,4.536,0,.338,'lit')
    for s in (-1,1):
        box('strip',-.391,4.51,s*2.57,.062,.28,.46)


def build(near):
    groups.clear()
    cols.clear()
    forecourt(near)
    shell(near)
    if near:
        equipment()
    filename='garage.mesh' if near else 'garage_far.mesh'
    with (OUT/filename).open('w',newline='\n') as f:
        for name,rows in groups.items():
            f.write('mesh sg_%s %d\n'%(name,len(rows)//3))
            f.writelines(rows)
    print(filename, sum(len(rows)//3 for rows in groups.values()),'triangles')


if __name__=='__main__':
    build(False)
    build(True)
    (OUT/'garage.col').write_text('\n'.join(cols)+'\n',newline='\n')

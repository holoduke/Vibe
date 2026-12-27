"""Westvale Auto Salvage. Run in Blender 5.3 background mode.
X points into the yard from the access road, Y up. Lengths in metres.
"""
from pathlib import Path
import sys
from math import cos, sin, pi

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/fire_station'))
from make_station import face, solid, box, tube, sign, groups, cols
OUT = ROOT/'levels/city/places/westvale_salvage'


def apron(near):
    box('slab',0,-.4,0,80,.8,60,True)
    box('slab',0,-5.35,0,79.9,10,59.9,True)
    cols.extend(['pad -40 -30 40 30 0 0 open','gate -40 0 0','nograss -40.5 -30.5 40.5 30.5',
                 'nograss -58 -8.5 -39 8.5'])
    # The road climbs north at 8%. Ease out its crossfall across the
    # entrance, with narrow X-sloping collision pads sharing the same surface.
    def height(z):
        return -.06-.08*z
    for i in range(-16,16):
        z=i*.5
        a,b=(-58,height(z),z),(-58,height(z+.5),z+.5)
        c,d=(-40,0,z+.5),(-40,0,z)
        face('slab',[a,b,c])
        face('slab',[c,d,a])
        cols.append(f'pad -58 {z} -40 {z+.5} {height(z+.25):.3f} 0')
        if i in (-16,15):
            f,g=(a,d) if i<0 else (c,b)
            face('slab',[f,g,(g[0],-2,g[2]),(f[0],-2,f[2])])
    for s in (-1,1):
        for x,z,w,d in [(0,s*29.84,80,.28),(-39.8,s*19.4,.28,20.8)]:
            box('slate',x,1.35,z,w,2.7,d,True)
            box('rust',x,2.7,z,w+.02,.14,d+.02)
            box('wall',x,.26,z,w+.04,.52,d+.04)
        if near:
            for x in range(-39,40,4):
                box('steel',x,1.45,s*29.82,.14,2.9,.45)
            for i in range(1,42):
                box('steel',-39.97,1.57,s*(9+i*.49),.07,2.14,.074)
        box('yellow',-39.5,2.15,s*9.1,.88,4.3,.88,True)
        box('ink',-39.5,4.32,s*9.1,.95,.16,.95)
        box('amber',-39.5,4.5,s*9.1,.56,.27,.56)
        cols.append(f'light -39.5 4.65 {s*9.1}')
        if near:
            for i in range(5):
                box('ink',-39.5,.57+i*.74,s*9.1,.89,.34,.89)
            for z in (s*6.8,s*7.1):
                box('yellow',-27,.009,z,25,.016,.115)
            for x in (-35,-30,-25):
                z=s*3.5
                face('white',[(x+1,.02,z),(x-.35,.02,z-1),(x-.35,.02,z+1)])
                box('white',x-.76,.01,z,.86,.018,.5)
    box('slate',39.85,1.35,0,.29,2.7,60,True)
    box('rust',39.85,2.7,0,.34,.15,60)


def stripe(x,y,z,w):
    box('yellow',x,y,z,.1,.76,w)
    for i in range(int(w)):
        a=z-w/2+.03+i
        face('ink',[(x-.056,y-.38,a),(x-.056,y-.38,a+.5),
                    (x-.056,y+.38,a+.94),(x-.056,y+.38,a+.44)])


def press(near):
    # No central pillar. Either lane can receive the car from the shared stand.
    box('slate',-16,6.42,0,17,2.84,16.9,True)
    box('yellow',-16,7.88,0,17.42,.24,17.4,True)
    box('ink',-8,2.5,0,.65,5,16.6,True)
    box('slate',-14,3.8,0,9,2.1,14.8,True)
    cols.append('shelter -24 -8 -8 8 5 10')
    for s in (-1,1):
        box('rust',-16,2.5,s*8,16,5,.65,True)
        for x in (-23.8,-18,-12,-8.2):
            box('yellow',x,2.5,s*8,.56,5,.98,True)
        box('ink',-16,8.52,s*4,5,1.2,5,True)
        for x in (-17.45,-14.55):
            tube('yellow',(x,9,s*4),(x,10.6,s*4),.84,12)
            tube('steel',(x,10.6,s*4),(x,11.3,s*4),.48,12)
        box('slate',-16,11.48,s*4,5,.44,2.6,True)
        if near:
            solid(-16,10.12,s*4,4.6,2.3,1.7)
            box('ink',-17.4,.012,s*3.5,12,.02,5.25)
            for j in range(22):
                box('steel',-22.9+j*.525,.026,s*3.5,.31,.023,4.77)
            for z in (-2.35,2.35):
                box('yellow',-17.4,.042,s*3.5+z,12,.024,.10)
            box('lit',-22.4,4.93,s*3.5,.34,.10,3.1)
            cols.append(f'lightin -22.4 4.7 {s*3.5} 1.2')
            sign('01' if s<0 else '02',-24.65,6.58,s*7.15,1.44,'amber')
            for j in range(5):
                box('ink',-23.8,.65+.82*j,s*8,.59,.35,1)
    if near:
        stripe(-24.57,5.32,0,17)
        stripe(-18.56,3.24,0,14)
        sign("WESTVALE",-24.65,7.26,0,1.33,'lit')
        sign("AUTO SALVAGE",-24.65,6.17,0,1.02,'amber')
        for z in (-5.85,5.85):
            box('steel',-24.55,6.70,z,.12,1.62,.055)
        for i in range(-8,9):
            box('rubber',-19.04,3.97,i*.85,.08,1.93,.84)


def wreck(x,y,z,seed,near):
    # Crumpled body in cross sections. Each end buckles independently.
    paint=('red','white','blue','rust','green','yellow','steel')[seed%7]
    h=.76 if seed%3 else .57
    roof=h+(.39,.54,.27,.68,.5)[seed%5]
    profile=[(-2.11,h-.22,.68),(-1.68,h+.06,.84),(-1.21,h,.88),
             (-.54,roof,.69),(.18,roof-.08*(seed%3),.73),
             (.81,roof+.04,.7),(1.33,h+.04,.87),(1.84,h-.096,.88),(2.09,h+.01,.69)]
    def shape(w,a,b):
        off=.072*sin(seed*4+3*a)
        return x+w+off,y+b,z+a
    for i,((a,u,w),(b,v,r)) in enumerate(zip(profile,profile[1:])):
        face('ink' if i in (2,5) else paint,[shape(-w,a,u),shape(-r,b,v),shape(r,b,v),shape(w,a,u)])
        for s in (-1,1):
            side=1 if s>0 else -1
            da=shape(.9*s,a,.23)
            db=shape(.9*s,b,.23)
            ea=shape(s*.92,a,min(u,h-.05))
            eb=shape(s*.92,b,min(v,h-.05))
            face('rust' if i==seed%8 else paint,[da,ea,eb,db][::side])
            top=[ea,shape(w*s,a,u),shape(r*s,b,v),eb]
            if i==2 or i==5:
                top=[ea,shape(r*s,b,v),eb] if i==2 else [ea,shape(w*s,a,u),eb]
            face('glass' if 2<=i<=5 else paint,top[::side])
            if near and i in (3,4,5):
                tube(paint,ea,shape(s*w,a,u),.035,5)
    box('ink',x,y+.37,z,1.66,.25,4.01)
    if not near:
        return
    for s in (-1,1):
        for k in (-1,1):
            a=z+s*1.35
            tube('ink',(x+.88*k,y+.35,a),(x+.99*k,y+.35,a),.377,10)
            if (seed+2*s+k)%4:
                tube('rubber',(x+.94*k,y+.325,a),(x+1.02*k,y+.325,a),.31,10)
                tube('steel',(x+1.02*k,y+.325,a),(x+1.045*k,y+.325,a),.19,9)
            else:
                tube('rust',(x+.99*k,y+.34,a),(x+1.04*k,y+.34,a),.12,8)
            box('red' if s>0 else 'white',x+k*.51,y+.52,z+2.03*s,.32,.11,.08)
        box('steel',x,y+.32,z+2.06*s,1.65,.105,.15)
        box('ink',x+s*.94,y+.54,z+.08,.042,.027,.24)


def racks(near):
    for row,(x,start,n) in enumerate([(-30,-25,3),(-30,14,3),(1,-25,4),(1,9,4),(33,-25,10)]):
        for i in range(n):
            z=start+i*5.22
            tiers=2+(i+row)%2
            h=tiers*1.84
            solid(x,h/2,z,2.77,h,5.1)
            for s in (-1,1):
                for k in (-1,1):
                    box('slate',x+s*1.26,h*.5,z+k*2.39,.18,h,.18)
                    if near:
                        box('yellow',x+s*1.26,.52,z+k*2.39,.2,.77,.2)
            for j in range(tiers):
                y=j*1.84
                box('rust',x,y+.12,z,2.73,.24,5.1)
                if near:
                    box('steel',x-1.37,y+.175,z,.04,.055,5.09)
                wreck(x,y+.24,z,13*row+5*i+2*j,near)


def crane(near):
    # Two crawler tracks, slew ring, glazed cab, boom and a lifting magnet.
    x,z=11,13
    for s in (-1,1):
        box('ink',x+s*1.93,.65,z,1.2,1.3,7,True)
        if near:
            for j in range(-5,6):
                box('steel',x+s*1.93,1.17,z+.62*j,1.22,.31,.52)
                tube('slate',(x+2.53*s,.59,z+.62*j),(x+2.62*s,.59,z+.62*j),.28,10)
    tube('slate',(x,1,z),(x,1.98,z),2.52,20)
    box('yellow',x,2.5,z,5.5,1.44,6.6,True)
    box('ink',x,3.98,z+1.31,5.4,1.55,3.75,True)
    box('yellow',x,4.33,z+1.55,5.56,1,3.69)
    box('glass',x-1.84,4.65,z-2.11,1.85,3.02,2.38,True)
    box('slate',x-1.84,6.2,z-2.1,2.07,.26,2.56,True)
    for k in (-1,1):
        box('yellow',x-2.76,4.54,z-2.11+k*1.12,.15,3,.14)
    for s in (-1,1):
        a,b,c=(x+s*.68,3,z-1.5),(x+s*.68,15.4,6),(x+s*.68,12,-4)
        tube('yellow',a,b,.54,8)
        tube('yellow',b,c,.47,8)
        tube('steel',(x+s*.68,4.23,z+2),b,.082,6)
        tube('ink',c,(x+s*.32,7,-4),.065,6)
        if near:
            tube('slate',(x+s*.68,3.2,z-3),(x+s*.68,8,7.63),.28,8)
            tube('steel',(x+s*.68,8,7.63),(x+s*.68,11,8),.16,8)
            for i in range(6):
                box('ink',x-2.81,4.35,z+.68+.35*i,.035,.72,.15)
    for y,t in ((15.4,6),(12,-4)):
        tube('slate',(x-1.28,y,t),(x+1.28,y,t),.54,10)
    solid(x,9.3,8.75,2.45,12.4,5.62)
    solid(x,13.7,.91,2.45,3.62,10.2)
    tube('ink',(x,5.98,-4),(x,6.44,-4),1.57,24)
    tube('yellow',(x,6.44,-4),(x,6.79,-4),1.43,24)
    tube('slate',(x,6.79,-4),(x,7.29,-4),.64,16)
    solid(x,6.64,-4,2.84,1.34,2.84)
    box('amber',x,16.14,6,.45,.55,.45)
    wreck(x,0,-4,1,near)
    solid(x,.69,-4,2,1.38,4.24)


def workshop(near):
    box('wall',-14,2.1,22.5,12,4.2,10,True)
    box('slate',-14,4.5,22.5,12.86,.66,10.96,True)
    box('red',-20.46,4.23,22.5,.1,.17,10.92)
    box('slate',-20.07,1.4,19.5,.16,2.8,1.55)
    box('glass',-20.07,2.1,24,.16,1.7,5)
    box('glass',-14,2.1,17.4,8,1.7,.21)
    box('red',-14,.56,17.42,12,1.1,.19)
    if near:
        sign("PARTS",-20.55,4.6,22.5,.7,'lit')
        for z in range(22,27):
            box('steel',-20.17,2.1,z,.082,1.84,.086)
        for x in range(-18,-9):
            box('slate',x,2.1,17.28,.082,1.84,.086)
        for i in range(7):
            x=-21+.023*(i%2)
            z=-14-i*1.03
            n=3+(3*i)%7
            solid(x,n*.122,z,.91,n*.244,.91)
            for j in range(n):
                tube('rubber',(x,j*.244,z),(x,j*.244+.213,z),.46,12)
                tube('ink',(x,j*.244+.213,z),(x,j*.244+.244,z),.28,12)
        for x in (-23,-22,-21,-20):
            for z in (-24,-23):
                tube('red',(x,0,z),(x,.98,z),.4,12)
                solid(x,.49,z,.79,.98,.79)
                for y in (.22,.73,.975):
                    tube('white',(x,y-.05,z),(x,y,z),.416,12)
    for i in range(4):
        z=-25+i*3.58
        mat=('rust','blue','red','rust')[i]
        box(mat,14,1.54,z,12,3.08,2.8,True)
        if near:
            for j in range(8):
                box('slate',7.95,1.54,z-1.21+j*.344,.13,2.98,.045)
            for j in range(36):
                box(mat,8.2+j*.326,1.54,z+1.4,.15,3.01,.14)


def build(near):
    groups.clear()
    cols.clear()
    apron(near)
    press(near)
    racks(near)
    workshop(near)
    crane(near)
    path=OUT/('yard.mesh' if near else 'yard_far.mesh')
    with path.open('w',newline='\n') as f:
        for name,rows in groups.items():
            f.write('mesh sv_%s %d\n'%(name,len(rows)//3))
            f.writelines(rows)
    print(path.name,sum(len(rows)//3 for rows in groups.values()),'triangles')


if __name__=='__main__':
    build(False)
    build(True)
    (OUT/'yard.col').write_text('\n'.join(cols)+'\n',newline='\n')

# Blender background export. All coordinates in metres, Blender Z is game Y.
import bpy, math, random, sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
rng=random.Random(61042)
def bed(cx,cy,rx,ry,z0,z1,angle):
    n=72
    phi=rng.random()*6.28
    outline=[]
    for i in range(n):
        a=i*math.tau/n
        def square(q): return math.copysign(abs(q)**.68,q)
        edge=1+.046*math.sin(5*a+phi)+.041*math.sin(8*a)+rng.uniform(-.041,.033)
        if i%19==2: edge-=.09
        outline.append((rx*edge*square(math.cos(a)),ry*edge*square(math.sin(a))))
    with at(cx,cy,0,angle):
        prev=None
        for shrink,z,noise in ((.93,z0,.01),(1,z0+.04,.01),(.982,z1-.066,.012),
                               (1,z1-.052,.009),(.984,z1-.033,.008),(.942,z1-.012,.009),
                               (.875,z1,.008),(.68,z1+.004,.006),(.4,z1+.005,.005),(.17,z1+.004,.004)):
            ring=[(x*shrink,y*shrink,z+.009*x+noise*rng.uniform(-1,1)) for x,y in outline]
            for i,b in enumerate(ring):
                a=ring[i-1]
                if prev:
                    quad('stone',prev[i-1],prev[i],b,a)
                else: tri('stone',(0,0,z0),b,a)
            prev=ring
        for i,b in enumerate(prev): tri('stone',(0,0,z1),prev[i-1],b)
for k in range(6):
    with zone('shelf%d'%k):
        length=1.48+.23*k
        width=.6+.12*(k%4)
        stacked=k%2==1
        bed(0,0,length,width,-.21,.145 if stacked else .21+.027*(k%3),0)
        if stacked:
            bed(length*.12,.02,length*.67,width*.67,.10,.291,rng.uniform(-9,9))
        bed(-.24*length,width*.88,length*.49,width*.48,-.17,.094,9)
print(write_mesh(str(ROOT/'assets/rocks/shelves.mesh')),'triangles')


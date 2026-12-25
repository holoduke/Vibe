# blender -b -t 4 --python tools/hiking/make_gear.py [-- <sheet.png>]
# WHAT A HIKER CARRIES (2026-12-25, the owner: "people walking in the forest should wear hiking clothing and gear"): a rucksack of
# thirty litres - its lid, its pockets, compression straps - a rolled mat under it or a pair of poles at its side, a bottle; and the
# two shoulder straps, laid over the clothes of everybody assets/people_mh/wear.txt has in a `hike` row (cast over his own body file,
# so that they lie on his shirt). In the people's own frame at rest: the game puts it on the upper spine (people/hiker_gear.cpp).
# -> assets/hiking/gear.mesh, groups pack.<material> mat.<..> poles.<..> bottle.<..> and <who>@<outfit>.<..> (the straps).
# WEARERS below are wear.txt's hike rows: a row added there wants this run again.
from pathlib import Path
import sys, struct
import numpy as np
ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'tools/mesh'),str(ROOT/'tools/shed')]
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/shed/cabin_kit.py').read_text(encoding='utf8'))
from mathutils.bvhtree import BVHTree
bpy.ops.wm.read_factory_settings(use_empty=True)
rng = random.Random(30)
WEARERS = sorted({(w[2],w[3]) for w in (l.split('#')[0].split() for l in (ROOT/'assets/people_mh/wear.txt').read_text(encoding='utf8').splitlines()) if w[:2] == ['wear','hike']})
VT = np.dtype([('p','<3f4'),('n','<3f4'),('uv','<2f4'),('b','4u1'),('w','4u1')])
B = lambda p: V(p[0],-p[2],p[1])          # the game's frame (faces -z, y up) -> Blender's (faces +y, z up)

# the mean walking pose of the hikers against their upper spine, from the game itself: VIBE_DUMP_HIKER_POSE=tools/hiking/walk_pose.txt
WALK = {l.split()[0]: np.array(l.split()[1:],float).reshape(3,4) for l in (ROOT/'tools/hiking/walk_pose.txt').read_text().splitlines() if l[:1] != '#'}
def torso(who, outfit):
    f = ROOT/'assets/people_mh'/('mh_'+who+'_body'+('' if outfit == 'own' else '_'+outfit)+'_lod0.qchar')
    d = f.read_bytes(); _,nb,nv,ni = struct.unpack_from('<4sIII',d,0); o = 16+60*nb
    names = [d[16+60*i:48+60*i].split(b'\0')[0].decode() for i in range(nb)]
    keep = {i for i,n in enumerate(names) if n in ('Hips','Spine','Spine1','Spine2','Neck','LeftShoulder','RightShoulder') or n.startswith(('spine_','_sway','_row'))}   # (with the bones a garment has of its own: without them there was a hole in the chest, and the strap sank into it)
    v = np.frombuffer(d,VT,nv,o); t = np.frombuffer(d,'<u4',ni,o+nv*40).reshape(-1,3)
    dom = v['b'][np.arange(nv),v['w'].argmax(1)]
    ok = np.isin(dom,list(keep)); t = t[ok[t].all(1)]
    # as he stands when he walks, not at rest: with the arms down the shoulders sink, and a strap fitted at rest hung in the air over them
    M = np.stack([WALK.get(n,np.eye(3,4)) for n in names]); w = v['w']/np.maximum(v['w'].sum(1,keepdims=True),1); h = np.c_[v['p'],np.ones(nv)]
    p = np.einsum('vk,vkij,vj->vi',w,M[v['b']],h)
    return BVHTree.FromPolygons([B(q) for q in p],[tuple(int(i) for i in q) for q in t])

def section(w, d, n=36, e=3.2):
    """A rounded rectangle, w wide and d deep, its flat back on y = 0, its front toward -y."""
    out = []
    for i in range(n+1):
        a = TAU*i/n; c,s = cos(a),sin(a); r = (abs(c)**e+abs(s)**e)**(-1/e); out.append((w/2*c*r,-d/2+d/2*s*r))
    return out
def loft(g, rows, uvk=True):
    """Rings from the foot up: (z, width, depth, forward, sag)."""
    R_ = []
    for z,w,d,f,k in rows:
        R_.append([(x,y+f,z+k*(1-(2*x/max(w,1e-3))**2)*(-y/max(d,1e-3))) for x,y in section(w,d)])
    grid(g,R_)
BACK = -.140                                  # where its back panel stands (Blender y): just clear of the thickest shirt
with zone('pack'):
    z0,z1 = 1.045,1.500
    with fr((0,BACK,0)):
        n = 15; rows = [(z0+.002,.02,.02,-.06,0),(z0,.21,.11,-.012,0),(z0+.010,.250,.140,-.004,0)]
        for i in range(n):                    # filled: it bellies out, and folds a little between its seams
            q = i/(n-1); rows.append((z0+.03+(z1-z0-.03)*q,.268+.022*sin(pi*q)+.004*sin(q*21),.158+.024*sin(pi*q**.8)+.004*sin(q*17+1),0,-.004*sin(q*26)))
        loft('cloth',rows)
        # the lid: a cap over the top with an edge, its zip and its two buckled straps
        lid = [(z1-.030,.300,.192,.006,0),(z1-.034,.306,.198,.008,0),(z1-.012,.310,.200,.009,.004),(z1+.022,.300,.192,.007,.010),(z1+.048,.262,.160,-.004,.012),(z1+.060,.200,.112,-.022,.012),(z1+.063,.02,.02,-.066,.0)]
        loft('cloth2',lid)
        hose('web',[(-.15+.30*i/10,-.196+.02*(abs(i-5)/5)**3,z1+.010) for i in range(11)],.0022,6)
        for x in (-.075,.075):
            grid('web',[[(x+s*.010,y,z) for s in (-1,1)] for y,z in ((-.199,z1-.02),(-.203,z1-.05),(-.198,z1-.12),(-.196,z1-.19),(-.193,z1-.24))],two=True)
            block('buckle',(x-.015,-.209,z1-.098),(x+.015,-.198,z1-.060),.002)
        # the front pocket, a shovel flap over it
        with fr((0,-.168,0)): loft('cloth2',[(1.085,.02,.01,-.02,0),(1.086,.165,.020,0,0),(1.10,.185,.036,0,0),(1.17,.196,.050,.002,0),(1.26,.192,.048,.004,0),(1.315,.180,.036,.004,0),(1.330,.165,.018,.004,0),(1.332,.02,.004,0,0)])
        hose('web',[(-.088+.176*i/8,-.206+.022*(abs(i-4)/4)**3,1.292) for i in range(9)],.0020,6)
        # side pockets with a drawn hem, compression straps across them
        for s in (-1,1):
            with fr((s*.142,-.086,0),rz=90*s): loft('mesh_',[(1.062,.02,.01,0,0),(1.063,.085,.020,0,0),(1.10,.104,.040,.006,0),(1.17,.106,.046,.010,0),(1.215,.100,.044,.012,0),(1.222,.096,.040,.012,0),(1.218,.090,.034,.009,0),(1.15,.088,.030,.006,0)])
            for z in (1.255,1.405):
                grid('web',[[(s*(.118+.0305*sin(pi*(.12+.76*j/8))),-.02-.150*j/8,z+k*.009+.010*j/8) for k in (-1,1)] for j in range(9)],two=True)
                block('buckle',(s*.146-.004,-.095,z-.012),(s*.146+.006,-.065,z+.016),.0015)
        # the back's padding, a grab loop
        for x in (-.062,.062):
            with fr((x,.0,0),rz=180): loft('mesh_',[(1.08,.02,.004,0,0),(1.082,.070,.006,0,0),(1.10,.082,.012,.0,0),(1.40,.082,.012,.0,0),(1.42,.070,.006,0,0),(1.422,.02,.004,0,0)])
        hose('web',[(-.035,-.012,z1+.010),(-.030,-.006,z1+.060),(0,-.004,z1+.076),(.030,-.006,z1+.060),(.035,-.012,z1+.010)],.0052,7)
with zone('mat'):                             # a foam mat rolled under it, two straps round it
    y,z = BACK-.092,.982
    prof = [(.058,-.215),(.061,-.210),(.061,.210),(.058,.215)]
    with fr((0,y,z),ry=90): turn('foam',prof,30,.8,caps=False)
    for s in (-1,1):
        spiral = [(s*.214,y+(.006+.050*i/56)*cos(TAU*i/14),z+(.006+.050*i/56)*sin(TAU*i/14)) for i in range(57)]; hose('foam',spiral,.0036,5)
        with fr((s*.100,y,z),ry=90): turn('web',[(.0625,-.011),(.0635,-.009),(.0635,.009),(.0625,.011)],30,-1,caps=False)
        grid('web',[[(s*.100+k*.010,yy,zz) for k in (-1,1)] for yy,zz in ((y+.045,z+.045),(y+.060,z+.085),(y+.050,z+.10))],two=True)
with zone('poles'):                           # two walking poles at its right side, the grips up
    for i in (0,1):
        a,b = V(.166+.013*i,BACK-.070-.020*i,.985),V(.158+.016*i,BACK-.076-.022*i,1.700)
        hose('pole',[a,a.lerp(b,.33)],.0052,10); hose('pole',[a.lerp(b,.33),a.lerp(b,.66)],.0062,10); hose('pole',[a.lerp(b,.66),b],.0072,10)
        for q in (.33,.66): hose('buckle',[a.lerp(b,q-.012),a.lerp(b,q+.016)],.0105,10)
        hose('foam_d',[b,b+V(0,0,.05),b+V(0,.004,.10),b+V(0,.010,.13)],[.0135,.0155,.0140,.0160],12); hose('pole',[a,a-V(0,0,.045)],[.0045,.0016],8)
        with fr(tuple(a+V(0,0,.035))): turn('buckle',[(.006,-.004),(.026,-.002),(.027,.001),(.006,.004)],18,.4)
        hose('web',[b+V(0,.008,.10),b+V(.012,.030,.05),b+V(.004,.030,.0),b+V(0,.010,.02)],.0024,5)
with zone('bottle'):
    with fr((-.166,BACK-.086,1.075),ry=-2): turn('steel',[(.030,0),(.0345,.003),(.0350,.010),(.0350,.165),(.0335,.180),(.0240,.197),(.0190,.203),(.0190,.212)],26,.6); turn('buckle',[(.0215,.212),(.0225,.214),(.0225,.236),(.0205,.240),(0,.240)],22,.6)

def straps(who, outfit):
    T = torso(who,outfit)
    with zone(who+'@'+outfit):
        for s in (-1,1):
            # the way of its middle: from the pack's top over the shoulder, down the chest, back under the arm to the pack's foot
            way = [(.066,-.150,1.475),(.070,-.135,1.530),(.076,-.085,1.572),(.082,-.030,1.585),(.087,.030,1.575),(.092,.090,1.530),(.097,.130,1.470),(.103,.160,1.400),(.112,.165,1.330),(.126,.155,1.262),(.146,.120,1.205),(.165,.060,1.165),(.168,-.010,1.140),(.158,-.075,1.120),(.128,-.140,1.095)]
            # (dense, laid on the cloth, smoothed as a taut band is, laid outside the cloth again)
            C = []
            for i in range(len(way)-1):
                for k in range(5): C.append(V(*way[i]).lerp(V(*way[i+1]),k/5))
            C.append(V(*way[-1])); C = [V(s*p.x,p.y,p.z) for p in C]; m = len(C)
            core = [V(s*.055,-.005,min(p.z,1.43)) for p in C]; D = [(p-c).normalized() for p,c in zip(C,core)]
            def out(c,d):                       # how far the cloth reaches that way, the thickest of a thumb's breadth round it
                side = d.cross(V(0,0,1)); side = side.normalized() if side.length > .1 else V(1,0,0); up = side.cross(d); r = 0
                for a,b in ((0,0),(.018,0),(-.018,0),(.034,0),(-.034,0),(0,.02),(0,-.02)):
                    h = T.ray_cast(c+side*a+up*b+d*.5,-d,.5)[0]
                    if h: r = max(r,(h-c).dot(d))
                return r
            hit = [out(c,d) for c,d in zip(core,D)]; hit = [h if h else hit[max(i-1,0)] for i,h in enumerate(hit)]; r = list(hit)
            # pulled taut over it: each point to the straight line between its neighbours, never into the cloth, and - it is padded, it gives - never
            # more than a finger's breadth off it (a mean of the distances from the middle, as it was, is an arc: it stood 3 cm off the chest)
            for _ in range(80):
                P = [c+d*q for c,d,q in zip(core,D,r)]
                r = [min(hit[i]+.007,max(hit[i],((P[max(i-1,0)]+P[min(i+1,m-1)])*.5-core[i]).dot(D[i]))) for i in range(m)]
            C = [c+d*(q+.004) for c,d,q in zip(core,D,r)]
            for _ in range(3): C = [C[0]]+[C[i]*.5+(C[i-1]+C[i+1])*.25 for i in range(1,m-1)]+[C[-1]]
            N = list(D)
            cut = int(m*.66); rows = []
            for i in range(m):
                t = (C[min(i+1,m-1)]-C[max(i-1,0)]).normalized(); n = (N[i]-t*N[i].dot(t)).normalized(); a = t.cross(n)
                pad = i <= cut; q = i/cut
                w = (.030 if q < .06 else .0315-.0075*max(0,q-.7)/.3) if pad else .0100; h = .0085*min(1,(cut-i)/3+.35,i/3+.5) if pad else .0012
                rows.append((pad,C[i],a,n,w,h))
            for pad,g in ((True,'cloth2'),(False,'web')):
                R_ = [[c-a*w-n*.004,c-a*w+n*h*.55,c-a*w*.72+n*h,c+n*h*1.08,c+a*w*.72+n*h,c+a*w+n*h*.55,c+a*w-n*.004] for p,c,a,n,w,h in (rows[:cut+1] if pad else rows[cut-1:])]
                grid(g,R_)
            p,c,a,n,w,h = rows[cut]; d = (rows[cut+1][1]-rows[cut-1][1]).normalized()
            with fr(m=Matrix.Translation(c+n*.004) @ Matrix((a,d,n)).transposed().to_4x4()): block('buckle',(-.014,-.012,0),(.014,.016,.0065),.0015)
            here = min((r for r in rows if r[0] and r[1].y > .05),key=lambda r: abs(r[1].z-1.435))
            if s < 0: left = [here]
            else: right = [here]
        a,b = left[0][1]+left[0][3]*.009,right[0][1]+right[0][3]*.009; S = []          # the chest strap between them
        for i in range(13):
            p = a.lerp(b,i/12); q = T.ray_cast(p+V(0,.12,0),V(0,-1,0),.4)[0]; S.append(V(p.x,max(p.y,(q.y if q else -9)+.007),p.z))
        for _ in range(3): S = [S[0]]+[V(S[i].x,max(S[i].y,(S[i-1].y+S[i+1].y)/2),S[i].z) for i in range(1,12)]+[S[-1]]
        grid('web',[[p+V(0,0,-.0085),p+V(0,.0012,0),p+V(0,0,.0085)] for p in S],two=True)
        with fr(tuple(S[6])): block('buckle',(-.018,-.002,-.012),(.018,.007,.012),.0015)
for w in WEARERS: straps(*w)
(ROOT/'assets/hiking').mkdir(exist_ok=True)
print(write_mesh(str(ROOT/'assets/hiking/gear.mesh')),'triangles',len(WEARERS),'wearers')
for z in ('pack','mat','poles','bottle')+tuple(f'{a}@{b}' for a,b in WEARERS): print('  ',z,sum(len(v)//3 for g,v in G.items() if g.startswith(z+'.')))

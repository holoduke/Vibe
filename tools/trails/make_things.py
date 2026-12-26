# blender -b -t 4 --python tools/trails/make_things.py      (after make_trails.py: it reads the posts' arms from home.trailthings)
# WHAT STANDS ON THE WALKING TRAILS (2026-12-24): a log across the path held by two pegs, in five leans; cairns; the signposts' pole and,
# for each post, its boards pointing their own way with cut lettering. Blender X east, Y north, Z up. Shapes: tools/shed/cabin_kit.py.
# -> assets/trails/things.mesh, groups <kind>.<material>[@<metres>] (src/engine/vk_engine/places/trail_things.cpp).
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'tools/mesh'),str(ROOT/'tools/shed')]
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
exec((ROOT/'tools/shed/cabin_kit.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
rng = random.Random(77)
OUT = {}
def done(kind):
    for g,v in G.items():
        if v: OUT[kind+'.'+g.split('.')[-1]] = v
    G.clear()

import bmesh
def slab(g, c, rx, ry, rz, r, tip=6):
    """A flat broken stone: the hull of points on a squashed block, its edges worn; each face lies flat, with uv of its own plane."""
    bm = bmesh.new(); a0 = r.uniform(0,TAU); m = Matrix.Translation(c) @ Matrix.Rotation(r.uniform(0,TAU),4,'Z') @ Matrix.Rotation(radians(r.uniform(-tip,tip)),4,'X') @ Matrix.Rotation(radians(r.uniform(-tip,tip)),4,'Y')
    k = r.choice((5,6,6,7))
    for q in range(k):
        a = a0+TAU*(q+r.uniform(-.28,.28))/k; e = r.uniform(.86,1.1)
        for s in (-1,1): f = e*r.uniform(.80,1.0); bm.verts.new((rx*cos(a)*f,ry*sin(a)*f,s*rz*r.uniform(.72,1.0)))
        if r.random() < .6: bm.verts.new((rx*cos(a+.2)*e*1.05,ry*sin(a+.2)*e*1.05,rz*r.uniform(-.4,.4)))
    h = bmesh.ops.convex_hull(bm,input=bm.verts); bmesh.ops.delete(bm,geom=[v for v in bm.verts if not v.link_faces],context='VERTS')
    bmesh.ops.dissolve_limit(bm,angle_limit=radians(9),verts=bm.verts,edges=bm.edges)
    bmesh.ops.bevel(bm,geom=list(bm.edges),offset=min(rx,rz)*.13,segments=1,affect='EDGES',clamp_overlap=True)
    bmesh.ops.triangulate(bm,faces=bm.faces); bm.normal_update(); mr = m.to_3x3(); uo = V(r.uniform(0,3),r.uniform(0,3),0)
    for t in bm.faces:
        n = (mr @ t.normal).normalized(); P = [m @ v.co for v in t.verts]; N = [(n*.7+(mr @ v.normal)*.3).normalized() for v in t.verts]; u,v_ = _frame(n)
        face(g,P,N,[(p.dot(u)+uo.x,p.dot(v_)+uo.y) for p in P])
    bm.free()

for i in range(5):                       # the log lies along X, uphill is Y+; it rises toward X+ by its lean
    t = (i-2)*.15; z = lambda x: x*t
    n = 8; P = [V(-.7+1.4*k/n,.010*sin(k*1.3+i),z(-.7+1.4*k/n)+.006*sin(k*2.1+i)) for k in range(n+1)]
    R = [.074-.010*k/n+.004*sin(k*1.9+i) for k in range(n+1)]; hose('bark',P,R,12,caps=False)
    for q,s in ((0,-1),(n,1)):               # (its sawn ends, grey by now)
        d = (P[1]-P[0] if s < 0 else P[n]-P[n-1]).normalized()*s; u,v_ = _frame(d)
        with own():
            for k in range(12): a0,a1 = TAU*k/12,TAU*(k+1)/12; face('split',(P[q],P[q]+(u*cos(a0)+v_*sin(a0))*R[q],P[q]+(u*cos(a1)+v_*sin(a1))*R[q]),(d,)*3,((0,0),(R[q]*cos(a0),R[q]*sin(a0)),(R[q]*cos(a1),R[q]*sin(a1))))
    for s in (-1,1):
        x = s*rng.uniform(.40,.50); hose('split',[(x,-.094,z(x)-.30),(x+.01,-.092,z(x)+.045+rng.uniform(0,.03))],.024,7)
    done('log_%d'%i)

for i in range(5):                       # the same step in stone: three or four slabs side by side, their fronts nearly in line
    r = random.Random(90+i); t = (i-2)*.15; x = -.66
    while x < .52:
        w = r.uniform(.17,.27); c_ = x+w
        slab('stone' if r.random() < .6 else 'stone2',V(c_,.045+r.uniform(-.02,.02),c_*t-.035+r.uniform(-.012,.012)),w*1.06,r.uniform(.15,.19),.115,r,4); x += 2*w*.93
    done('sill_%d'%i)

for i in range(3):                       # flat stones, each laid over the joints of those under it, the last ones small
    r = random.Random(40+i); zz = -.10; j = 0; top = r.uniform(.62,.74)
    while zz < top:
        q0 = max(0,zz)/top; rad = .27*(1-q0)**.8; h = r.uniform(.055,.095)*(1-.25*q0); k = 6 if rad > .22 else 5 if rad > .17 else 4 if rad > .12 else 2 if rad > .07 else 1
        a0 = r.uniform(0,TAU); w = .155-.045*q0
        for q in range(k):
            a = a0+TAU*q/k+r.uniform(-.2,.2); rr = 0 if k == 1 else rad*r.uniform(.88,1.08)
            slab('stone' if r.random() < .55 else 'stone2',V(rr*cos(a),rr*sin(a),zz+h*.5+r.uniform(-.012,.012)),w*r.uniform(.85,1.25),w*r.uniform(.65,.9),h*.60,r)
        if k > 3: slab('stone2',V(0,0,zz+h*.5),rad*.95,rad*.95,h*.55,r,2)
        zz += h*.96
    done('cairn_%d'%i)

timber((0,0,-.40),(0,0,2.16),.115,.115,'board2',seg=6)
with fr((0,0,2.16)):
    for a in range(4):                   # a weathered cap, sloped four ways so that the rain runs off
        p,q = TAU*(a+.5)/4,TAU*(a+1.5)/4; R = .060*2**.5; A,B,C = V(R*cos(p),R*sin(p),0),V(R*cos(q),R*sin(q),0),V(0,0,.045); m = (B-A).cross(C-A).normalized()
        with own(): face('board2',(A,B,C),(m,m,m),((0,0),(.1,0),(.05,.07)))
done('pole')

# A bench: half a log, flat side up, let into two short rounds. It looks toward Y- (so its yaw is a log's, uphill behind it).
n = 10; L = 1.75; r = .17; top = .45; arc = [pi+pi*k/8 for k in range(9)]; rows = []
for k in range(n+1): q = r*(1+.03*sin(k*1.7)); x = -L/2+L*k/n; rows.append([V(x,q*cos(a)+.006*sin(k*.9),top+q*.82*sin(a)) for a in arc])
with own():
    for k in range(n):
        for j in range(8): N = [V(0,cos(arc[i]),sin(arc[i])) for i in (j,j+1,j+1,j)]; u0,u1 = L*k/n,L*(k+1)/n; face('bark',(rows[k][j],rows[k][j+1],rows[k+1][j+1],rows[k+1][j]),N,((u0,r*arc[j]),(u0,r*arc[j+1]),(u1,r*arc[j+1]),(u1,r*arc[j])))
for row,s in ((rows[0],-1),(rows[-1],1)):
    c = V(row[0].x,0,top)
    with own():
        for j in range(8): face('split',(c,row[j],row[j+1]),(V(s,0,0),)*3,((0,0),(0,row[j].y),(0,row[j+1].y)))
for y in (-.083,.083): plank((-L/2,y,top-.004),(L/2,y,top-.004),.168,.016,(0,0,1),'split',seg=8,bow=.003,cup=.003,rough=.002)
for x in (-.56,.56):
    R = [.135,.128,.130,.137]; hose('bark',[(x,0,-.25),(x+.004,0,0),(x,.003,.15),(x-.003,0,.405)],R,14,caps=False)
done('bench')

for i in range(6):                       # roots laid bare: one or two thick ones from X-, forking, thinner to X+, half in the earth, up and down like a snake
    r = random.Random(140+i)
    def root(p, a, rad, L, deep):
        n = max(5,int(L/.09)); P,R = [],[]; ph = r.uniform(0,TAU); turn = r.uniform(-.9,.9); x,y = p
        for k in range(n+1):
            q = k/n; w = rad*(1-.80*q)+.004; z = -.25*w+.55*w*sin(ph+q*L*5.2)-(.05*max(0,.12-q)/.12 if not deep else 0)-.055*max(0,q-.82)/.18
            P.append(V(x,y,z)); R.append(w*(1+.10*sin(k*2.3+ph))); a += turn*L/n+r.uniform(-.16,.16); x += cos(a)*L/n; y += sin(a)*L/n
            if deep < 2 and 2 < k < n-3 and r.random() < (.17 if deep == 0 else .08): root((x,y),a+r.choice((-1,1))*r.uniform(.45,.95),w*.72,L*(1-q)*r.uniform(.55,.9),deep+1)
        hose('bark',P,R,9 if deep == 0 else 7,caps=False)
    for k in range(r.choice((1,1,2))): root((-1.05,r.uniform(-.25,.25)),r.uniform(-.25,.25),r.uniform(.036,.056),r.uniform(1.8,2.3),0)
    done('root_%d'%i)

for i in range(5):                       # half a metre of a plank bridge, its top at 0: three worn boards over two logs. One walks along Y
    r = random.Random(170+i); y = -.25
    for k in range(3):
        w = .5/3; plank((-.55+r.uniform(-.03,.03),y+w/2,-.045+r.uniform(-.004,.003)),(.55+r.uniform(-.03,.03),y+w/2+r.uniform(-.006,.006),-.045+r.uniform(-.004,.003)),w-.014,.042,(0,0,1),'split',seg=6,bow=.004,cup=.002,rough=.0025); y += w
        for x in (-.36,.36): nailhead(V(x+r.uniform(-.01,.01),y-w/2+.03,.0),V(0,0,1),.006)
    for x in (-.36,.36): hose('bark',[(x,-.255,-.16),(x+.004,0,-.163),(x,.255,-.16)],[.112,.115,.112],14,caps=False)
    done('deck_%d'%i)
for i in range(2):                       # its one hand rail, on X-: a peeled pole; on every fourth piece a post holds it
    hose('split',[(-.60,-.255,.93),(-.602,0,.932),(-.60,.255,.93)],[.036,.037,.036],10,caps=False)
    if i: hose('split',[(-.60,0,-.34),(-.603,0,.3),(-.60,0,.98)],[.046,.044,.042],10,caps=True)
    done('rail_%d'%i)

for i in range(5):                       # a stepping stone, its worn top at 0, standing deep in the brook's bed
    r = random.Random(200+i); slab('stone' if i%2 else 'stone2',V(0,0,-.40),r.uniform(.34,.42),r.uniform(.29,.36),.42,r,1.5)
    for k in range(r.choice((1,2))): a = r.uniform(0,TAU); slab('stone2',V(cos(a)*.40,sin(a)*.36,-.46),.17,.14,.22,r,10)
    done('ford_%d'%i)

def words(text, size, align):
    cu = bpy.data.curves.new('t','FONT'); cu.body = text; cu.size = size; cu.resolution_u = 2; cu.align_x = align; cu.align_y = 'CENTER'
    ob = bpy.data.objects.new('t',cu); bpy.context.scene.collection.objects.link(ob); bpy.context.view_layer.update()
    me = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); me.calc_loop_triangles()
    r_ = [[me.vertices[i].co.copy() for i in t.vertices] for t in me.loop_triangles]; bpy.data.objects.remove(ob); return r_

arms = {}
for l in open(ROOT/'assets/world/home.trailthings',encoding='utf8'):
    if l.startswith('arm '): h,dist = l[4:].strip().split(' | '); w = h.split(' ',2); arms.setdefault(w[0],[]).append((float(w[1]),w[2],dist))
for name,A in arms.items():
    for j,(yaw,text,dist) in enumerate(A):
        d = V(cos(yaw),-sin(yaw),0); up = V(0,0,1); n = up.cross(d); z = 2.00-.205*j; L = .98; H = .165; T = .028
        if n.y > 0: n = -n                # (every board of a post on its south side, or half of them would hang behind it)
        o = V(0,0,z)+n*.0585; a = o-d*.17
        plank(a,a+d*L,H,T,n,'board',seg=5,bow=.003,cup=.001,cut=(-.085,0,-.085),rough=.001)
        for x in (-.03,.03):
            for y in (-.045,.045): nailhead(o+d*x+up*y+n*(T+.0005),n,.006)
        for face_n,e in ((n,T+.0045),(-n,-.0045)):
            rt = up.cross(face_n); on = rt.dot(d) > 0
            for body,sz,al,x in ((text,.088,'LEFT' if on else 'RIGHT',-.13 if face_n == n else .085),(dist,.070,'RIGHT' if on else 'LEFT',.735)):
                tw = words(body,sz,al); wid = max(p.x for t in tw for p in t)-min(p.x for t in tw for p in t); lim = .56 if body == text else .20
                if face_n != n and body == text: lim = .42
                k = min(1,lim/wid)
                for t in tw:
                    P = [o+d*x+rt*(p.x*k)+up*(p.y*min(1,k*1.15)-.004)+face_n*(e if face_n == n else -e) for p in t]
                    face('letters@45',P,(face_n,)*3,((0,0),(1,0),(0,1)))
    done('arms_'+name)

G.update(OUT); (ROOT/'assets/trails').mkdir(exist_ok=True)
print('things.mesh',write_mesh(str(ROOT/'assets/trails/things.mesh')),'triangles')
for k in sorted({g.split('.')[0] for g in OUT}): print('  ',k,sum(len(v)//3 for g,v in OUT.items() if g.split('.')[0] == k))

# What the models of tools/outdoor share (exec'd by make_yacht.py, make_balloon.py, make_wing.py, make_kites.py after beach_lib.py).
# Blender space: x ahead, y to port, z up, metres; the game gets x, z, -y. A group is `<set>.<material>`: the set says how the game
# moves it, a set `d<metres>_<name>` is drawn within that many metres only, `f<metres>_<name>` only beyond (the stand-in of a real person).
import sys
from pathlib import Path
sys.path.insert(0, str(ROOT/'tools/mesh'))
from mesh_parts import MeshParts

def lerp(a, b, t): return a + (b - a)*t
def ease(a, b, x): t = max(0.0, min(1.0, (x - a)/(b - a))); return t*t*(3 - 2*t)
def path(g, pts, r, seg=8):
    for a, b in zip(pts, pts[1:]): tube(g, a, b, r, seg=seg, caps=False)
def loop(g, c, R, r, ax='z', n=24, seg=8):
    c = Vector(c)
    def P(i): a = TAU*i/n; u, v = R*math.cos(a), R*math.sin(a); return c + Vector({'z': (u, v, 0), 'x': (0, u, v), 'y': (u, 0, v)}[ax])
    for i in range(n): tube(g, P(i), P(i + 1), r, seg=seg, caps=False)

def skin(P, mat, out=1, closed=False, two=False, uv=None):
    """A surface through the grid P[j][i] with smooth normals (skipping what is degenerate). mat: a name or f(j, i). out: +1 or -1, the side it looks to."""
    nj, ni = len(P), len(P[0]); P = [[Vector(p) for p in r] for r in P]
    def N(j, i):
        if closed: a = P[j][(i + 1) % (ni - 1)] - P[j][(i - 1) % (ni - 1)]
        else: a = P[j][min(i + 1, ni - 1)] - P[j][max(i - 1, 0)]
        for w in (1, 2, 3):
            b = P[min(j + w, nj - 1)][i] - P[max(j - w, 0)][i]; aa = a
            if aa.length < 1e-5: jj = min(max(j + (w if j < nj/2 else -w), 0), nj - 1); aa = (P[jj][(i + 1) % (ni - 1)] - P[jj][(i - 1) % (ni - 1)]) if closed else P[jj][min(i + 1, ni - 1)] - P[jj][max(i - 1, 0)]
            n = aa.cross(b)*out
            if n.length > 1e-9: return n.normalized()
        return Vector((0, 0, 1))
    NN = [[N(j, i) for i in range(ni)] for j in range(nj)]
    for j in range(nj - 1):
        for i in range(ni - 1):
            g = mat(j, i) if callable(mat) else mat
            if g is None: continue
            K = [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
            if out < 0: K.reverse()
            for a, b, c in ((0, 1, 2), (0, 2, 3)):
                q = [K[a], K[b], K[c]]; p = [P[u][v] for u, v in q]
                if (p[1] - p[0]).cross(p[2] - p[0]).length < 1e-10: continue
                n = [NN[u][v] for u, v in q]; t = [uv(u, v) for u, v in q] if uv else None
                tri(g, *p, n, uv=t)
                if two: tri(g, p[2], p[1], p[0], [-n[2], -n[1], -n[0]], uv=[t[2], t[1], t[0]] if t else None)

# ---- somebody seen from afar: round limbs grown together (a voxel skin over capsules), coloured by the nearest bone
def figure(J, wear, detail=1400, tidy=True):
    """J: joints as points - hip, chest, neck, head and for l / r: shoulder, elbow, hand, thigh, knee, ankle, toe. wear: part -> material."""
    V = {k: Vector(v) for k, v in J.items()}; C = []
    def cap(part, a, b, r0, r1=None): C.append((part, V[a] if isinstance(a, str) else Vector(a), V[b] if isinstance(b, str) else Vector(b), r0, r0 if r1 is None else r1))
    side = (V['rshoulder'] - V['lshoulder']).normalized(); up = (V['chest'] - V['hip']).normalized()
    cap('trousers', V['hip'] - side*.075, V['hip'] + side*.075, .118); cap('shirt', 'hip', 'chest', .118, .138)
    for s in (-1, 1): cap('shirt', V['hip'] + side*s*.05 + up*.08, V['chest'] + side*s*.075 + up*.03, .105, .112)
    cap('shirt', V['lshoulder']*.8 + V['rshoulder']*.2, V['rshoulder']*.8 + V['lshoulder']*.2, .074); cap('skin', 'chest', 'head', .056, .052)
    f = Vector(J.get('face', (1, 0, 0))).normalized(); u = (V['head'] - V['neck']).normalized()
    cap('skin', V['head'] - u*.035 + f*.018, V['head'] + u*.045, .083, .098); cap('hair', V['head'] + u*.055 - f*.022, V['head'] + u*.075 + f*.014, .102, .098)
    for s in 'lr':
        cap('shirt', s + 'shoulder', s + 'elbow', .056, .044); cap(wear.get('_arm', 'skin'), s + 'elbow', s + 'hand', .042, .031)
        h = V[s + 'hand']; d = (h - V[s + 'elbow']).normalized(); cap('hand', h, h + d*.075, .038, .030)
        cap('trousers', s + 'thigh', s + 'knee', .086, .060); cap(wear.get('_shin', 'trousers'), s + 'knee', s + 'ankle', .060, .042); cap('shoe', V[s + 'ankle'] - Vector((0, 0, .015)), s + 'toe', .047, .038)
    me = bpy.data.meshes.new('f'); vs, fs = [], []
    for part, a, b, r0, r1 in C:
        ax = b - a; L = ax.length; ax = ax.normalized() if L > 1e-5 else Vector((0, 0, 1)); p, q = _frame(ax); base = len(vs); n = 14
        rows = [(a - ax*r0*math.cos(t), r0*math.sin(t)) for t in (.02, .4, .8, 1.2)] + [(a, r0), (b, r1)] + [(b + ax*r1*math.cos(t), r1*math.sin(t)) for t in (1.2, .8, .4, .02)]
        for c, r in rows: vs += [c + (p*math.cos(TAU*i/n) + q*math.sin(TAU*i/n))*r for i in range(n)]
        for j in range(len(rows) - 1): fs += [(base + j*n + i, base + j*n + (i + 1) % n, base + (j + 1)*n + (i + 1) % n, base + (j + 1)*n + i) for i in range(n)]
        fs.append(tuple(base + i for i in reversed(range(n)))); fs.append(tuple(base + (len(rows) - 1)*n + i for i in range(n)))
    me.from_pydata([tuple(v) for v in vs], [], fs); o = bpy.data.objects.new('f', me); bpy.context.collection.objects.link(o)
    m = o.modifiers.new('r', 'REMESH'); m.mode = 'VOXEL'; m.voxel_size = .016
    m = o.modifiers.new('s', 'SMOOTH'); m.factor = .6; m.iterations = 5
    dg = bpy.context.evaluated_depsgraph_get(); n = len(o.evaluated_get(dg).to_mesh().polygons)*2
    m = o.modifiers.new('d', 'DECIMATE'); m.ratio = min(1.0, detail/max(n, 1)); m.use_collapse_triangulate = True
    dg = bpy.context.evaluated_depsgraph_get(); e = o.evaluated_get(dg); t = e.to_mesh(); t.calc_loop_triangles()
    def part_of(p):
        best = None
        for part, a, b, r0, r1 in C:
            ab = b - a; k = max(0, min(1, (p - a).dot(ab)/max(ab.length_squared, 1e-9))); d = (p - a - ab*k).length - lerp(r0, r1, k)
            if best is None or d < best[0]: best = (d, part)
        return best[1]
    for l in t.loop_triangles:
        P = [t.vertices[i].co.copy() for i in l.vertices]; N_ = [t.vertices[i].normal.copy() for i in l.vertices]
        tri(wear.get(part_of((P[0] + P[1] + P[2])/3), 'skin'), *P, N_)
    bpy.data.objects.remove(o, do_unlink=True)

def seated(hip, face=0.0, hands=None, lean=.10, legs='down'):
    """Joints of somebody who sits at `hip` (the seat's top is .10 under it), looking `face` degrees from ahead (+ to port)."""
    a = math.radians(face); f = Vector((math.cos(a), math.sin(a), 0)); r = Vector((math.sin(a), -math.cos(a), 0)); u = Vector((0, 0, 1)); h = Vector(hip)
    c = h + u*.40 - f*lean*.3; J = dict(hip=h, chest=c, neck=c + u*.16, head=c + u*.29 + f*.03, face=f)
    for s, k in (('l', -1), ('r', 1)):
        J[s + 'shoulder'] = c + r*k*.185 + u*.07; J[s + 'thigh'] = h + r*k*.09
        kn = J[s + 'knee'] = h + r*k*(.13 if legs != 'hang' else .11) + f*.43 + u*(.03 if legs != 'hang' else -.04)
        J[s + 'ankle'] = kn - u*.40 + f*(.03 if legs != 'hang' else -.02); J[s + 'toe'] = J[s + 'ankle'] + f*.17 - u*(.03 if legs != 'hang' else .09)
        t = Vector(hands[0 if k < 0 else 1]) if hands else kn + u*.09 - f*.10
        sh = J[s + 'shoulder']; d = t - sh; L = min(d.length, .56); d.normalize(); t = sh + d*L
        drop = (r*k*.6 - u - f*.15); drop = (drop - d*drop.dot(d)).normalized(); J[s + 'elbow'] = sh + d*L*.52 + drop*math.sqrt(max(0, .29**2 - (L*.52)**2)); J[s + 'hand'] = t
    return J

def num(x, d): s = ('%.*f' % (d, x)).rstrip('0').rstrip('.'); return '0' if s in ('-0', '') else s
def write(name, fine=3):
    out = ROOT/('levels/city/outdoor/%s.mesh' % name); out.parent.mkdir(exist_ok=True); total = 0; per = {}
    with MeshParts(str(out)) as f:
        for g in sorted(G):
            v = G[g]; f.group(g, len(v)//3); total += len(v)//3; z = g.split('.')[0]; per[z] = per.get(z, 0) + len(v)//3
            f.write(''.join(' '.join([num(p.x, fine), num(p.z, fine), num(-p.y, fine), num(n.x, 2), num(n.z, 2), num(-n.y, 2), num(t[0], 3), num(t[1], 3)]) + '\n' for p, n, t in v))
    print('WROTE', name, total, 'triangles', len(G), 'groups', per); print('MATERIALS', ' '.join(sorted({g.split('.', 1)[1] for g in G})))

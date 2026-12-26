"""Blender 5.3 -b --factory-startup --python-exit-code 1 --python tools/wildlife/make_wildlife.py [-- deer hare crow dog]

The wild animals of the open land (npc/wildlife.h, people/wild_rig.h): a red deer, a hare, a crow; and the dog people walk. Writes
assets/character/wild_<kind>.bin, the street cats' CAT2 layout (people/cat_mesh.h: three levels of position, normal, two
joints and their blend, three coats); a preview picture of each in build/trshot/wild_<kind>.png.
Each animal is a set of rounded limbs fused into one skin (voxel remesh, smoothed, thinned), with ears, eyes, hooves, antlers
and feathers added as parts of their own. Coordinates: right, up, rear; in FILE UNITS - the deer is half its size (the layout holds
points within a metre; wild_rig.h kScale), hare and crow are life size. JOINTS below are wild_rig.h's landmarks: keep in step.
"""
import bpy, bmesh, math, random, struct, sys
import numpy as np
from mathutils import Vector, noise
from pathlib import Path
root = Path(__file__).resolve().parents[2]
(root / 'build/trshot').mkdir(parents=True, exist_ok=True)
V = Vector
TAU = 2 * math.pi
def clamp(x): return min(1., max(0., x))
def grad(a, b, x):
    t = clamp((x - a) / (b - a)); return t * t * (3 - 2 * t)
def mix(a, b, t): return a + (b - a) * clamp(t)

# ---- joints: 0 pelvis 1 chest 2 neck 3 upper neck 4 head 5 ear L 6 ear R; legs 7 + 4 k (fl fr hl hr): upper, lower, cannon, foot;
#      23 tail, 24 antlers. The crow: 0 body 1 neck 2 head, 3-5 / 6-8 the open wings, 9 tail, 10/11 thighs, 12/13 feet, 14 folded wings
def quad(p):
    s = {0: (p['hip'], p['mid']), 1: (p['mid'], p['shoulder']), 2: (p['neck0'], p['neck1']), 3: (p['neck1'], p['poll']), 4: (p['poll'], p['nose']),
         23: (p['tail0'], p['tail1'])}
    for k in range(4):
        x = p['fx'] if k < 2 else p['hx']; x = -x if k % 2 == 0 else x
        q = [V((x, *a)) for a in (p['front'] if k < 2 else p['hind'])]
        for j in range(3): s[7 + 4 * k + j] = (q[j], q[j + 1])
        s[10 + 4 * k] = (q[3], q[3] + V((0, -.001, -p['foot'])))
    return s
def H(*a): return V(a) * .5
DEER = dict(hip=H(0, .84, .33), mid=H(0, .83, 0), shoulder=H(0, .80, -.34), neck0=H(0, .84, -.38), neck1=H(0, 1.02, -.55), poll=H(0, 1.24, -.66),
            nose=H(0, 1.13, -.95), tail0=H(0, .93, .47), tail1=H(0, .80, .53), fx=.0475, hx=.050, foot=.035,
            front=[(.36, -.170), (.285, -.125), (.165, -.150), (.028, -.150)], hind=[(.42, .150), (.300, .085), (.215, .205), (.028, .180)])
HARE = dict(hip=V((0, .165, .095)), mid=V((0, .185, .0)), shoulder=V((0, .155, -.095)), neck0=V((0, .175, -.115)), neck1=V((0, .205, -.145)), poll=V((0, .240, -.165)),
            nose=V((0, .212, -.243)), tail0=V((0, .175, .165)), tail1=V((0, .195, .200)), fx=.028, hx=.044, foot=.022,
            front=[(.145, -.100), (.105, -.075), (.050, -.100), (.012, -.105)], hind=[(.165, .100), (.105, .030), (.045, .135), (.012, .070)])

verts, tris = [], []
lod = 0
def pack(c, r):
    q = [round(clamp(a) * 255) for a in c]
    return q[0] | q[1] << 8 | q[2] << 16 | round(100 * r) << 24
def blender(p): return p[0], -p[2], p[1]

def balls(obs, a, b, ra, rb, n=0, flat=1.):
    """A rounded limb from a to b: overlapping ellipsoids, closer than the eye can count after the remesh."""
    a, b = V(a), V(b); n = n or max(2, int((b - a).length / (min(ra, rb) * .45)))
    for i in range(n + 1): obs.append((a.lerp(b, i / n), ra + (rb - ra) * i / n, flat))

def trunk(obs, st, depth):
    """The trunk through its stations (z, y, half width, half height): laid close, so the ellipsoids' envelope is one smooth barrel."""
    A = np.array(st); n = int((A[-1, 0] - A[0, 0]) / (depth * .16)) + 1
    for z in np.linspace(A[0, 0], A[-1, 0], n):
        q = [float(np.interp(z, A[:, 0], A[:, k])) for k in (1, 2, 3)]; obs.append((V((0, q[0], z)), (q[1], q[2], depth), 1.))

def fuse(obs, voxel, smooth, faces):
    bm = bmesh.new()
    for c, r, flat in obs:
        rr = r if isinstance(r, tuple) else (r * flat, r, r)
        g = bmesh.ops.create_icosphere(bm, subdivisions=2 if lod == 0 else 1, radius=1.)
        for v in g['verts']: v.co = V((v.co.x * rr[0], v.co.y * rr[1], v.co.z * rr[2])) + c
    me = bpy.data.meshes.new('f'); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new('f', me); bpy.context.scene.collection.objects.link(ob); bpy.context.view_layer.objects.active = ob
    me.remesh_voxel_size = voxel; bpy.ops.object.voxel_remesh()
    m = ob.modifiers.new('s', 'SMOOTH'); m.factor = .5; m.iterations = smooth
    m = ob.modifiers.new('d', 'DECIMATE'); m.ratio = min(1., faces / max(1, 2 * len(me.polygons)))
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()); g = ev.to_mesh(); g.calc_loop_triangles()
    P = [v.co.copy() for v in g.vertices]; N = [v.normal.copy() for v in g.vertices]; T = [tuple(t.vertices) for t in g.loop_triangles]
    ev.to_mesh_clear(); bpy.data.objects.remove(ob, do_unlink=True)
    return P, N, T

def add(P, N, T, bind, colour, rough):
    s = len(verts)
    for p, n in zip(P, N):
        w = bind(p) if callable(bind) else (bind, bind, 0)
        verts.append((p, n, w, [colour(p, n, k) for k in range(3)] if callable(colour) else [colour] * 3, rough(p) if callable(rough) else rough))
    tris.extend((a + s, b + s, c + s) for a, b, c in T)

def loft(rings, bind, colour, rough=.8, m=10):
    """Rings of (centre, half axis u, half axis v): a closed shell, its ends rounded shut."""
    m = max(5, m >> lod); P = []; T = []
    for c, u, v in rings:
        for j in range(m):
            a = TAU * j / m; P.append(V(c) + V(u) * math.cos(a) + V(v) * math.sin(a))
    for i in range(len(rings) - 1):
        for j in range(m):
            a, b = i * m + j, i * m + (j + 1) % m; T += [(a, b, b + m), (a, b + m, a + m)]
    for r, flip in ((0, True), (len(rings) - 1, False)):
        q = len(P); P.append(V(rings[r][0])); o = r * m
        for j in range(m): T.append((o + (j + 1) % m, o + j, q) if flip else (o + j, o + (j + 1) % m, q))
    me = bpy.data.meshes.new('l'); me.from_pydata(P, [], T); bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces)); bm.to_mesh(me); bm.free(); me.update()
    add([v.co.copy() for v in me.vertices], [v.normal.copy() for v in me.vertices], [tuple(f.vertices) for f in me.polygons], bind, colour, rough)
    bpy.data.meshes.remove(me)

def eye(c, r, out, bone, iris):
    c, out = V(c), V(out).normalized(); t = out.orthogonal().normalized(); b = out.cross(t); rings = []
    n = (9, 6, 3)[lod]
    for i in range(1, n):
        a = math.pi * i / n; rings.append((c + out * (math.cos(a) * r), t * (math.sin(a) * r), b * (math.sin(a) * r)))
    loft(rings, bone, lambda p, nn, k: V(iris) * (.35 if (p - c).normalized().dot(out) > .80 else 1.), .08, 20)

def binder(seg, band, side_only=range(7, 23)):
    def f(p):
        d = []
        for b, (a, c) in seg.items():
            if b in side_only and (((b - 7) // 4) % 2 == 0) != (p.x < 0) and abs(p.x) > 1e-5: continue
            ac = c - a; t = clamp((p - a).dot(ac) / max(ac.length_squared, 1e-9)); q = (p - a - ac * t).length
            if 7 <= b < 23 and (b - 7) % 4 == 0: q *= 1. + .8 * grad(.55, 1.15, 1. - t)      # (the shoulder's and the haunch's top glide under the skin)
            d.append((q, b))
        d.sort(); (d0, b0), (d1, b1) = d[0], d[1]
        w = .5 * clamp(1. - (d1 - d0) / band)
        return b0, b1, round(255 * w)
    return f

def deer():
    J = DEER; seg = quad(J); bind = binder(seg, .034)
    o = []
    # trunk: a deep chest, a tucked belly, a level back
    trunk(o, ((-.215, .398, .044, .070), (-.185, .390, .062, .098), (-.14, .388, .074, .115), (-.09, .390, .083, .119), (-.03, .394, .087, .115),
              (.03, .400, .086, .107), (.09, .410, .080, .096), (.14, .420, .076, .090), (.185, .426, .070, .082), (.215, .430, .050, .062)), .040)
    balls(o, (0, .405, -.19), (0, .505, -.27), .078, .054, 9, .70); balls(o, (0, .505, -.27), (0, .612, -.325), .053, .037, 9, .78)
    balls(o, (0, .355, -.205), (0, .45, -.262), .045, .036, 5, .7)
    # the head: a wide brow, a long narrow muzzle
    balls(o, (0, .620, -.332), (0, .612, -.368), .036, .034, 4, .92); balls(o, (0, .608, -.368), (0, .578, -.448), .031, .0185, 9, .80)
    balls(o, (0, .592, -.355), (0, .566, -.440), .022, .0135, 8, .75); balls(o, (0, .574, -.448), (0, .569, -.462), .0185, .016, 3, .95)
    for s in (-1, 1):
        x = s * J['fx']; f = J['front']; h = J['hind']
        balls(o, (x * .95, .43, -.155), (x, *f[0]), .040, .043, 4, .6); balls(o, (x, *f[0]), (x, *f[1]), .042, .029, 5, .7)
        balls(o, (x, *f[1]), (x * .96, *f[2]), .0245, .0135, 0, .85); balls(o, (x * .96, f[2][0] + .006, f[2][1]), (x * .96, f[2][0] - .010, f[2][1]), .0148, .0135, 3)
        balls(o, (x * .96, *f[2]), (x * .96, .055, f[3][1]), .0100, .0092, 0, .85); balls(o, (x * .96, .055, f[3][1]), (x * .96, .024, f[3][1] - .012), .0118, .0118, 3)
        x = s * J['hx']
        balls(o, (x * .7, .445, .165), (x, *h[1]), .058, .047, 7, .62); balls(o, (x * .9, .40, .195), (x, .315, .13), .050, .040, 5, .55)
        balls(o, (x, *h[1]), (x * .98, *h[2]), .038, .0145, 0, .72); balls(o, (x * .98, h[2][0] + .010, h[2][1] + .004), (x * .98, h[2][0] - .012, h[2][1]), .0158, .0145, 3, .85)
        balls(o, (x * .98, *h[2]), (x * .98, .055, h[3][1]), .0118, .0098, 0, .85); balls(o, (x * .98, .055, h[3][1]), (x * .98, .024, h[3][1] - .012), .0122, .0120, 3)
        balls(o, (s * .018, .628, -.345), (s * .022, .622, -.372), .0135, .012, 2)      # (the brow over each eye)
    balls(o, J['tail0'] + V((0, 0, -.01)), J['tail1'], .017, .010, 5, .9)
    coats = [((.54, .385, .265), (.36, .245, .17), (.80, .73, .63)), ((.50, .42, .34), (.35, .285, .235), (.80, .75, .67)), ((.45, .315, .22), (.27, .19, .14), (.74, .67, .57))]
    def col(p, n, k):
        base, dark, pale = (V(c) for c in coats[k]); x, y, z = abs(p.x), p.y, p.z
        q = noise.noise(p * 34) * .5 + noise.noise(p * 95) * .3
        c = mix(base, dark, .85 * grad(.017, .004, x) * grad(.44, .47, y) * (z > -.24)); c = mix(c, dark, .55 * grad(.33, .10, y))
        c = mix(c, pale, .85 * grad(-.25, -.85, n.y) * grad(.22, .30, y) * (z > -.18)); c = mix(c, base * 1.14, .5 * grad(.43, .36, y) * grad(.27, .33, y))
        rump = math.hypot((y - .425) / .044, x / .036); c = mix(c, pale * 1.02, grad(1.08, .82, rump) * grad(.198, .216, z)); c = mix(c, dark * .8, .7 * grad(.12, 0, abs(rump - 1.1)) * grad(.198, .216, z))
        if z < -.31 and y > .53:
            c = mix(c, dark, .55 * grad(.012, .004, x) * grad(-.44, -.38, z)); c = mix(c, pale, .75 * grad(.583, .565, y + (z + .40) * -.35) * grad(-.33, -.40, z))
            c = mix(c, V((.075, .062, .058)), grad(-.4585, -.4665, z + (y - .575) * .35))
            e = math.hypot((z + .3815) / .016, (y - .613) / .013); c = mix(c, pale, .5 * grad(1.6, 1.05, e)); c = mix(c, V((.07, .05, .04)), grad(1.12, .95, e))
        return c * (1. + .22 * q)
    P, N, T = fuse(o, (.0062, .0095, .015)[lod], (9, 4, 1)[lod], (15000, 4200, 900)[lod])
    add(P, N, T, bind, col, lambda p: .86 if p.z > -.462 else .35)
    for s in (-1, 1):
        eye((s * .0238, .612, -.3805), .0084, (s, .10, -.35), 4, (.10, .055, .035))
        # ears: long cups turned out and forward, pale inside
        r0, tip = V((s * .022, .640, -.325)), V((s * .092, .694, -.312)); ax = (tip - r0); fw = V((s * .25, .15, -1)).normalized(); up = ax.normalized().cross(fw).normalized(); fw = up.cross(ax.normalized()).normalized()
        if fw.z > 0: fw = -fw
        rings = [(r0 + ax * t, up * w, fw * (w * .30 + .0012)) for t, w in ((-.04, .009), (.10, .0145), (.30, .0195), (.52, .0200), (.72, .0155), (.88, .0085), (.985, .0022))]
        loft(rings, 5 if s < 0 else 6, lambda p, n, k, fw=fw: mix(V(coats[k][0]) * .85, V((.80, .70, .62)), grad(.1, .6, n.dot(fw))), .88, 14)
        for (y, z), kx, b in ((J['front'][3], J['fx'] * .96, 10), (J['hind'][3], J['hx'] * .98, 18)):      # cloven hooves
            for q in (-1, 1):
                c = V((s * kx + q * .0072, 0, z - .012)); rings = [(c + V((0, h, dz)), V((.0062 * w, 0, 0)), V((0, 0, .0135 * w))) for h, w, dz in ((.0008, 1.12, -.007), (.010, 1.02, -.004), (.021, .82, .001), (.029, .55, .004))]
                loft(rings, b + (0 if s < 0 else 4), (.085, .072, .062), .45, 10)
        # the stag's antlers (joint 24: the hinds have none): one swept beam, four tines
        def horn(pts, r0h, r1h):
            R = []
            for i, p in enumerate(pts):
                d = (V(pts[min(i + 1, len(pts) - 1)]) - V(pts[max(i - 1, 0)])).normalized(); u = d.orthogonal().normalized(); r = r0h + (r1h - r0h) * i / (len(pts) - 1); R.append((V(p), u * r, d.cross(u) * r))
            loft(R, 24, lambda p, n, k: mix(V((.30, .22, .155)), V((.74, .66, .54)), grad(.84, .99, p.y)) * (1 + .3 * noise.noise(p * 160)), .55, 9)
        X = lambda *a: V((s * a[0], a[1], a[2]))
        horn([X(.015, .640, -.340), X(.022, .668, -.334), X(.050, .715, -.310), X(.092, .775, -.292), X(.121, .845, -.300), X(.124, .905, -.325), X(.112, .950, -.352)], .0074, .0018)
        horn([X(.022, .664, -.336), X(.026, .672, -.375), X(.034, .705, -.408), X(.037, .735, -.415)], .0048, .0011)
        horn([X(.066, .738, -.302), X(.076, .748, -.340), X(.084, .780, -.362)], .0045, .0011)
        horn([X(.119, .835, -.299), X(.144, .872, -.285), X(.154, .915, -.292)], .0040, .0010)
        horn([X(.123, .885, -.316), X(.102, .925, -.302), X(.094, .960, -.306)], .0036, .0010)

# The dog people walk (people/dogs.h; 2026-12-25): a labrador, 0.57 m at the shoulder, life size. Its table is wild_rig.h's too.
DOG = dict(hip=V((0, .495, .215)), mid=V((0, .490, 0)), shoulder=V((0, .470, -.215)), neck0=V((0, .520, -.265)), neck1=V((0, .592, -.335)), poll=V((0, .672, -.392)),
           nose=V((0, .618, -.590)), tail0=V((0, .512, .300)), tail1=V((0, .430, .560)), fx=.078, hx=.074, foot=.060,
           front=[(.405, -.205), (.305, -.160), (.118, -.192), (.030, -.196)], hind=[(.425, .200), (.292, .128), (.150, .278), (.030, .250)])
def dog():
    J = DOG; seg = quad(J); bind = binder(seg, .040); o = []
    # a barrel chest let down to the elbows, a short strong loin, a level back
    trunk(o, ((-.285, .478, .052, .070), (-.245, .465, .082, .112), (-.19, .452, .100, .138), (-.12, .446, .109, .146), (-.04, .452, .110, .138), (.04, .466, .104, .122),
              (.11, .478, .096, .108), (.18, .484, .094, .102), (.235, .486, .084, .094), (.285, .490, .060, .070)), .050)
    balls(o, (0, .478, -.245), (0, .615, -.368), .092, .070, 9, .84); balls(o, (0, .520, -.215), (0, .640, -.355), .070, .058, 7, .8)
    # the head: a broad skull, a clear stop, a deep blunt muzzle, the lips
    balls(o, (0, .672, -.392), (0, .670, -.432), .066, .062, 4, .96); balls(o, (0, .640, -.470), (0, .628, -.562), .040, .033, 8, .92); balls(o, (0, .616, -.455), (0, .604, -.548), .034, .025, 7, .95)
    for s in (-1, 1):
        balls(o, (s * .034, .645, -.420), (s * .024, .624, -.480), .034, .026, 4); balls(o, (s * .017, .610, -.485), (s * .016, .606, -.552), .021, .018, 5)      # (cheeks, lips)
        balls(o, (s * .030, .698, -.440), (s * .036, .690, -.452), .018, .015, 2)                                                                                   # (brows)
        x = s * J['fx']; f = J['front']; h = J['hind']
        balls(o, (x * .80, .505, -.225), (x * .95, .395, -.205), .056, .058, 6, .62); balls(o, (x * .95, .395, -.205), (x, *f[1]), .056, .042, 5, .75)
        balls(o, (x, *f[1]), (x * .97, *f[2]), .036, .0235, 0, .9); balls(o, (x * .97, *f[2]), (x * .96, .055, f[3][1]), .0235, .0220, 0, .95)
        for q in (-1.5, -.5, .5, 1.5): balls(o, (x * .96 + q * .011, .026, -.205), (x * .96 + q * .0145, .0165, -.234 + abs(q) * .007), .0150, .0140, 3)
        o.append((V((x * .96, .024, -.195)), (.026, .019, .026), 1.))
        x = s * J['hx']
        balls(o, (x * .72, .470, .185), (x * .98, .345, .150), .078, .066, 7, .62); balls(o, (x * .85, .430, .235), (x, .315, .165), .062, .052, 6, .60); balls(o, (x, .330, .140), (x, .235, .190), .052, .036, 5, .72)
        balls(o, (x, .250, .180), (x * .98, h[2][0] + .008, h[2][1] - .004), .036, .0215, 0, .78); balls(o, (x * .98, h[2][0] + .010, h[2][1] + .008), (x * .98, h[2][0] - .012, h[2][1]), .0205, .0215, 3, .8)
        balls(o, (x * .98, *h[2]), (x * .98, .052, .254), .0220, .0205, 0, .9)
        for q in (-1.5, -.5, .5, 1.5): balls(o, (x * .98 + q * .010, .025, .238), (x * .98 + q * .0135, .0160, .211 + abs(q) * .007), .0145, .0135, 3)
        o.append((V((x * .98, .023, .248)), (.024, .018, .026), 1.))
    # the tail: thick at its root, tapering, carried a little under the back
    balls(o, (0, .505, .275), (0, .492, .365), .036, .031, 0); balls(o, (0, .492, .365), (0, .458, .475), .031, .021, 0); balls(o, (0, .458, .475), J['tail1'], .021, .010, 0)
    coats = [((.86, .72, .50), (.72, .54, .32), (.94, .86, .70)), ((.115, .105, .10), (.075, .068, .066), (.17, .155, .145)), ((.185, .118, .080), (.125, .078, .052), (.25, .165, .115))]
    def col(p, n, k):
        base, dark, pale = (V(c) for c in coats[k]); x, y, z = abs(p.x), p.y, p.z
        q = noise.noise(p * 22) * .5 + noise.noise(p * 70) * .3; c = mix(base, dark, .55 * grad(.46, .60, y) * (z > -.30) + .10)
        c = mix(c, pale, .75 * grad(-.2, -.85, n.y) * grad(.14, .26, y)); c = mix(c, pale, .55 * grad(.30, .40, z) * grad(.2, -.7, n.y)); c = mix(c, pale, .4 * grad(.10, .04, y))
        if z < -.42:
            c = mix(c, dark, .35 * grad(-.46, -.56, z)); e = math.hypot((z + .4640) / .0165, (y - .672) / .0125); c = mix(c, V((.07, .05, .04)), .85 * grad(1.35, 1.0, e) * grad(.018, .028, x))
            c = mix(c, V((.06, .045, .042)), grad(.0040, .0015, abs(y - .6030 - .010 * grad(-.50, -.56, z))) * (z < -.468) * grad(.006, .012, x))      # (the mouth's line)
        return c * (1 + .12 * q)
    P, N, T = fuse(o, (.0066, .0100, .0170)[lod], (9, 4, 1)[lod], (15000, 4200, 900)[lod]); add(P, N, T, bind, col, .88)
    loft([(V((0, .6385, -.5700)), V((.012, 0, 0)), V((0, .009, 0))), (V((0, .6390, -.5830)), V((.0185, 0, 0)), V((0, .0135, 0))), (V((0, .6370, -.5950)), V((.0165, 0, 0)), V((0, .0120, 0))), (V((0, .6340, -.6015)), V((.0080, 0, 0)), V((0, .0060, 0)))], 4, (.045, .038, .037), .30, 14)
    for s in (-1, 1):
        eye((s * .0420, .672, -.4640), .0122, (s * .62, .10, -.80), 4, (.17, .085, .035))
        # the ear: a soft triangle hung from high on the skull, forward along the cheek
        r0, tip = V((s * .050, .716, -.388)), V((s * .083, .612, -.418)); ax = tip - r0; out = V((s, .30, -.10)).normalized(); w_ = ax.normalized().cross(out).normalized(); out = w_.cross(ax.normalized()).normalized()
        if out.x * s < 0: out = -out
        rings = [(r0 + ax * t + out * (.012 * math.sin(math.pi * min(1, t * 1.15))), w_ * w, out * .0052) for t, w in ((-.07, .014), (.06, .031), (.24, .040), (.45, .0385), (.66, .031), (.84, .0205), (.96, .0105), (1.0, .003))]
        loft(rings, 5 if s < 0 else 6, lambda p, n, k: V(coats[k][1]) * (.92 + .2 * noise.noise(p * 40)), .88, 14)
        for (y, z), kx, b in ((J['front'][3], J['fx'] * .96, 10), (J['hind'][3], J['hx'] * .98, 18)):      # claws
            for q in (-1.5, -.5, .5, 1.5):
                zz = (-.246 if b == 10 else .198) + abs(q) * .007; c = V((s * kx + q * (.0148 if b == 10 else .0138), .0135, zz)); loft([(c + V((0, 0, .004)), V((.0036, 0, 0)), V((0, .0042, 0))), (c + V((0, -.004, -.006)), V((.0026, 0, 0)), V((0, .0030, 0))), (c + V((0, -.0095, -.011)), V((.0008, 0, 0)), V((0, .0010, 0)))], b + (0 if s < 0 else 4), (.055, .045, .040), .4, 6)
    # the collar: a band of webbing with its ring (joint 2), always the same red
    d = (V((0, .592, -.335)) - V((0, .520, -.265))).normalized(); u = V((1, 0, 0)); v = d.cross(u); c = V((0, .585, -.318)); m = 26 >> lod; R = []
    for r, k in ((.0, -.0125), (.0035, -.012), (.0035, .012), (.0, .0125)): R.append((c + d * k, u * (.0685 + r), v * (.0815 + r)))
    loft(R, 2, (.52, .07, .05), .72, m)

def hare():
    J = HARE; seg = quad(J); bind = binder(seg, .026); o = []
    trunk(o, ((-.125, .160, .036, .044), (-.095, .156, .047, .056), (-.055, .158, .054, .063), (-.01, .162, .058, .067), (.035, .162, .063, .071), (.08, .156, .066, .073), (.12, .148, .060, .066), (.150, .144, .042, .048)), .030)
    balls(o, (0, .178, -.115), (0, .222, -.158), .039, .031, 5, .85); balls(o, (0, .234, -.168), (0, .222, -.215), .0315, .023, 6, .84)
    balls(o, (0, .222, -.215), (0, .214, -.236), .0215, .0155, 4, .95); balls(o, (0, .214, -.18), (0, .205, -.225), .020, .012, 5, .8)
    for s in (-1, 1):
        x = s * J['fx']; f = J['front']; h = J['hind']
        o.append((V((s * .0135, .216, -.222)), (.0115, .0115, .0135), 1.))
        balls(o, (x, *f[0]), (x, *f[1]), .026, .018, 5, .75); balls(o, (x, *f[1]), (x * .85, *f[2]), .0155, .0095); balls(o, (x * .85, *f[2]), (x * .85, *f[3]), .0088, .0088); balls(o, (x * .85, *f[3]), (x * .85, .009, f[3][1] - .022), .0095, .0085)
        x = s * J['hx']
        balls(o, (x * .7, .150, .095), (x, .108, .045), .058, .046, 9, .55); balls(o, (x, .112, .06), (x, *h[1]), .046, .036, 5, .6); balls(o, (x, *h[1]), (x, *h[2]), .031, .0125, 0, .7)
        balls(o, (x, *h[2]), (x, *h[3]), .0118, .0112, 0, .95); balls(o, (x, *h[3]), (x, .010, h[3][1] - .030), .0118, .0095)
    for i in range(5): o.append((J['tail0'].lerp(J['tail1'], i / 4), .021 - .002 * i, 1.))
    coats = [((.60, .47, .32), (.26, .19, .125), (.90, .87, .81)), ((.55, .48, .39), (.24, .20, .16), (.90, .88, .84)), ((.66, .50, .33), (.33, .23, .14), (.92, .88, .80))]
    def col(p, n, k):
        base, dark, pale = (V(c) for c in coats[k]); x, y, z = abs(p.x), p.y, p.z
        q = noise.noise(p * 210) * .6 + noise.noise(p * 90) * .5; c = mix(base, dark, clamp(.36 + .8 * q) * grad(.10, .19, y))
        c = mix(c, pale, grad(-.15, -.75, n.y) * grad(.035, .07, y)); c = mix(c, V((.70, .46, .28)), .45 * grad(-.08, -.12, z) * grad(.20, .15, y))
        if z > .168: c = mix(pale, V((.06, .05, .05)), grad(-.1, .3, n.y - .6 * n.z))
        if z < -.17:
            e = math.hypot((z + .196) / .0135, (y - .236) / .0115); c = mix(c, pale, .7 * grad(1.75, 1.2, e)); c = mix(c, V((.05, .04, .035)), grad(1.1, .95, e)); c = mix(c, pale, .7 * grad(.212, .204, y)); c = mix(c, V((.40, .24, .20)), grad(-.2485, -.2515, z) * grad(.216, .220, y))
        return c * (1 + .10 * q)
    P, N, T = fuse(o, (.0040, .0062, .0100)[lod], (8, 4, 1)[lod], (12000, 3200, 700)[lod]); add(P, N, T, bind, col, .90)
    # a coat of short hairs: the outline of a hare is soft
    rng = random.Random(5)
    if lod < 2:
        A = [(P[b] - P[a]).cross(P[c] - P[a]).length * .5 for a, b, c in T]
        for i in rng.choices(range(len(T)), A, k=(5200, 1300)[lod]):
            u, v = rng.random(), rng.random(); u, v = (1 - u, 1 - v) if u + v > 1 else (u, v); a, b, c = T[i]
            p = P[a] * (1 - u - v) + P[b] * u + P[c] * v; n = (N[a] * (1 - u - v) + N[b] * u + N[c] * v).normalized()
            if p.y < .03 or (p.z < -.17 and ((p.z + .196) / .017) ** 2 + ((p.y - .236) / .015) ** 2 < 1): continue
            fl = V((p.x * 2, -.5, 1)); t = (fl - n * n.dot(fl)); t = (t.normalized() if t.length > .05 else n.orthogonal()); L = (.010 if p.z > -.14 else .006) * rng.uniform(.6, 1.3); sd = t.cross(n) * L * (.05, .10)[lod]
            q = len(verts); w = bind(p); cc = [col(p, n, k) * rng.uniform(.8, 1.2) for k in range(3)]
            for pt in (p - n * .0004 - sd, p - n * .0004 + sd, p + (t + n * rng.uniform(.15, .32) + t.cross(n) * rng.uniform(-.2, .2)) * L): verts.append((pt, n, w, cc, .92))
            tris.append((q, q + 1, q + 2))
    for s in (-1, 1):
        eye((s * .0205, .235, -.194), .0082, (s, .12, -.12), 4, (.23, .13, .06))
        r0, tip = V((s * .012, .258, -.170)), V((s * .038, .378, -.122)); ax = tip - r0; fw = V((s * .55, 0, -.8)).normalized(); up = ax.normalized().cross(fw).normalized(); fw = up.cross(ax.normalized()).normalized()
        if fw.z > 0: fw = -fw
        rings = [(r0 + ax * t, up * w, fw * (w * .32 + .0009)) for t, w in ((-.05, .007), (.08, .0095), (.28, .0135), (.50, .0150), (.72, .0130), (.90, .0075), (.99, .0018))]
        loft(rings, 5 if s < 0 else 6, lambda p, n, k, fw=fw: mix(mix(V(coats[k][0]) * .8, V((.80, .62, .54)), grad(.2, .7, n.dot(fw))), V((.05, .045, .045)), grad(.340, .362, p.y)), .88, 14)

def crow():
    seg = {0: (V((0, .150, .09)), V((0, .175, -.07))), 1: (V((0, .185, -.095)), V((0, .222, -.128))), 2: (V((0, .235, -.135)), V((0, .232, -.19))), 9: (V((0, .140, .12)), V((0, .125, .26)))}
    o = []
    trunk(o, ((-.105, .180, .034, .037), (-.08, .170, .046, .050), (-.045, .163, .053, .058), (-.005, .158, .053, .058), (.035, .153, .048, .052), (.075, .147, .039, .042), (.11, .141, .028, .030), (.135, .137, .019, .020)), .026)
    balls(o, (0, .195, -.098), (0, .228, -.132), .037, .029, 5); balls(o, (0, .237, -.138), (0, .234, -.158), .0290, .0245, 4, .92)
    for s in (-1, 1): balls(o, (s * .024, .135, -.012), (s * .025, .088, -.010), .026, .010, 6)
    seg[10] = (V((-.024, .125, -.01)), V((-.025, .085, -.01))); seg[11] = (V((.024, .125, -.01)), V((.025, .085, -.01)))
    def b2(p):
        d = sorted(((p - a - (c - a) * clamp((p - a).dot(c - a) / (c - a).length_squared)).length, b) for b, (a, c) in seg.items() if not (b in (10, 11) and ((b == 10) != (p.x < 0))))
        return d[0][1], d[1][1], round(127 * clamp(1 - (d[1][0] - d[0][0]) / .018))
    def ink(p, n, k):
        q = noise.noise(p * 260) * .5 + noise.noise(p * 80) * .4; c = V((.125, .13, .15)) * (1 + .35 * q); c = mix(c, V((.14, .16, .25)), .5 * grad(.2, .9, n.y))
        if k == 1 and -.10 < p.z < .125 and p.y < .20 and p.y > .09: c = mix(c, V((.56, .55, .54)) * (1 + .12 * q), grad(-.10, -.08, p.z) * grad(.125, .10, p.z))
        if k == 2: c = mix(c, V((.23, .19, .16)), .6)
        return c
    P, N, T = fuse(o, (.0034, .0055, .0090)[lod], (6, 3, 1)[lod], (6500, 1800, 420)[lod]); add(P, N, T, b2, ink, .48)
    Z = V((0, 0, 1)); wing = lambda p, n, k: V((.105, .11, .135)) * (1 + .4 * noise.noise(V((p.x * 60, p.y * 60, p.z * 9))) + .25 * grad(.3, 1, n.y))
    # the bill: deep, arched, bristles over its root
    loft([(V((0, .234, -.150)), V((.0135, 0, 0)), V((0, .0140, 0))), (V((0, .234, -.168)), V((.0100, 0, 0)), V((0, .0115, 0))), (V((0, .232, -.190)), V((.0068, 0, 0)), V((0, .0090, 0))), (V((0, .228, -.208)), V((.0036, 0, 0)), V((0, .0055, 0))), (V((0, .2235, -.219)), V((.0010, 0, 0)), V((0, .0014, 0)))], 2, (.10, .10, .105), .34, 14)
    def blade(a, b, w, bone, lift=.0009, tipw=.35):      # a feather: long, flat, its end rounded
        a, b = V(a), V(b); d = (b - a).normalized(); u = V((d.z, 0, -d.x)).normalized(); n = u.cross(d)
        loft([(a + (b - a) * t, u * (w * f), n * lift) for t, f in ((0, .55), (.12, .85), (.45, 1.), (.78, .92), (.93, .62), (1., tipw * .4))], bone, wing, .42, 8)
    for i in range(-4, 5): blade((i * .0042, .138 - abs(i) * .0006, .105), (i * .0150, .126 - abs(i) * .0015, .262 - abs(i) * .006), .0135, 9)
    for s in (-1, 1):
        eye((s * .0200, .243, -.150), .0044, (s, .15, -.35), 2, (.05, .035, .03))
        # folded (joint 14): the wing laid along the flank, its long feathers over the rump
        loft([(V((s * x, y, z)), V((s * .0055, .001, 0)) * f, V((0, h, .006))) for x, y, z, h, f in ((.036, .186, -.082, .010, .8), (.0545, .176, -.055, .028, 1.3), (.0600, .166, -.010, .036, 1.4), (.0560, .160, .040, .032, 1.2), (.0430, .153, .090, .022, 1.), (.0290, .146, .150, .012, .8), (.0170, .139, .215, .0055, .5), (.0140, .137, .235, .0018, .3))], 14, ink if False else wing, .42, 16)
        # open (joints 3-5, 6-8): the arm, its coverts, secondaries, seven fingered primaries
        b = 3 if s < 0 else 6; y = .185
        def arm(p, b=b, s=s):
            x = abs(p.x); return (b, b + 1, round(255 * grad(.150, .200, x))) if x < .245 else (b + 1, b + 2, round(255 * grad(.275, .325, x)))
        loft([(V((s * x, y + dy, z)), V((0, th, 0)), V((0, 0, c))) for x, dy, z, c, th in ((.028, 0, -.040, .036, .010), (.070, .004, -.045, .044, .0095), (.130, .006, -.058, .043, .008), (.185, .005, -.070, .040, .0068), (.240, .004, -.066, .036, .0056), (.300, .002, -.060, .031, .0045), (.345, .001, -.052, .024, .0032), (.368, 0, -.046, .010, .0018))], arm, wing, .42, 14)
        for i in range(11):
            x = .045 + i * .0225; blade((s * x, y + .001, -.045), (s * (x + .006), y - .003, .098 - .0012 * (i - 4) ** 2 * .6), .0168, arm)
        for i in range(8):
            t = i / 7; a = math.radians(12 + 70 * t); r = V((s * (.285 + .065 * t), y, -.045 - .008 * t)); L = .165 + .045 * math.sin(math.pi * min(1, t * .85)); blade(r, r + V((s * math.sin(a), -.01, math.cos(a))) * L, .0135 - .003 * t, b + 2, .0008)
        # shanks and four toes
        x = s * .025; f = 12 if s < 0 else 13
        def rod(pts, r, bone=f):
            R = []
            for i, p in enumerate(pts):
                d = (V(pts[min(i + 1, len(pts) - 1)]) - V(pts[max(i - 1, 0)])).normalized(); u = d.orthogonal().normalized(); R.append((V(p), u * r[i], d.cross(u) * r[i]))
            loft(R, bone, (.09, .088, .09), .5, 8)
        rod([(x, .092, -.010), (x, .060, .004), (x, .012, -.004), (x, .006, -.006)], (.0052, .0036, .0034, .0040))
        for a, L in ((-24, .040), (2, .050), (28, .040), (180, .032)):
            d = V((s * math.sin(math.radians(a)), 0, -math.cos(math.radians(a)))); c = V((x, .0055, -.006)); rod([c, c + d * L * .5 + V((0, -.0005, 0)), c + d * L * .8 + V((0, -.001, 0)), c + d * L + V((0, -.0045, 0))], (.0036, .0030, .0025, .0006))

def picture(name, views):
    s = bpy.context.scene
    me = bpy.data.meshes.new(name); me.from_pydata([blender(v[0]) for v in verts], [], tris); c = me.color_attributes.new('c', 'FLOAT_COLOR', 'POINT')
    for d, v in zip(c.data, verts): d.color = (*[clamp(a) ** 2 for a in v[3][0]], 1)
    me.normals_split_custom_set_from_vertices([blender(v[1]) for v in verts]); ob = bpy.data.objects.new(name, me); s.collection.objects.link(ob)
    m = bpy.data.materials.new('m'); m.use_nodes = True; a = m.node_tree.nodes.new('ShaderNodeVertexColor'); a.layer_name = 'c'; b = m.node_tree.nodes['Principled BSDF']; b.inputs['Roughness'].default_value = .8; m.node_tree.links.new(a.outputs[0], b.inputs[0]); me.materials.append(m)
    return ob
if __name__ == '__main__':
    todo = [a for a in (sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []) if a in ('deer', 'hare', 'crow', 'dog')] or ['deer', 'hare', 'crow', 'dog']
    s = bpy.context.scene
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    sun = bpy.data.objects.new('s', bpy.data.lights.new('s', 'SUN')); sun.data.energy = 3.5; sun.rotation_euler = (.8, .2, .7); s.collection.objects.link(sun)
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.55, .62, .70, 1)
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(cam); s.camera = cam; cam.data.lens = 85; cam.data.clip_start = .01; s.render.resolution_x, s.render.resolution_y = 900, 700; s.render.engine = 'BLENDER_EEVEE'
    for name in todo:
        with (root / ('assets/character/wild_%s.bin' % name)).open('wb') as f:
            f.write(b'CAT2')
            for lod in range(3):
                verts.clear(); tris.clear(); globals()[name]()
                if name == 'deer': verts[:] = [(p * .96, *q) for p, *q in verts]      # (within a metre: wild_rig.h kScale 2 / 0.96)
                print(name, 'LOD', lod, len(verts), 'vertices', len(tris), 'triangles', 'reach %.2f' % max(v[0].length for v in verts), flush=True)
                f.write(struct.pack('<II', len(verts), 3 * len(tris)))
                f.write(b''.join(struct.pack('<6f4B3I', *p, *n, *w, 0, *(pack(c, r) for c in cs)) for p, n, w, cs, r in verts)); f.write(np.array(tris, np.uint32).tobytes())
                if lod == 0: ob = picture(name, None)
        size, mid = {'deer': (1.15, .42), 'hare': (.55, .19), 'crow': (.95, .17), 'dog': (1.12, .36)}[name]
        for i, d in enumerate(((1, -.35, .12), (.55, 1, .25), (.15, .5, 1.1))):
            d = V(d).normalized(); t = V((0, 0, mid)); cam.location = t + d * size * 2.7; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler(); s.render.filepath = str(root / ('build/trshot/wild_%s_%d.png' % (name, i))); bpy.ops.render.render(write_still=True)
        bpy.data.objects.remove(ob)

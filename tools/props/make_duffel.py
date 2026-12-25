# A DUFFEL BAG (2026-12-13; the story's intro: "he puts his bag down"): a prop of its own, small, not part of any place.
#   "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/props/make_duffel.py
# Output (assets/props/duffel/):
#   duffel.mesh    groups `<material>` (the place packages' mesh format: `mesh <group> <triangles>`, then corners
#                  `x y z nx ny nz u v` in game space - x right, y up, z back), about 7000 triangles
#   duffel.txt     what whoever carries it reads: its size, its materials' colours, and
#                    grip <x y z>  <dx dy dz>  <ux uy uz>   the HAND-CARRY point: the middle of the two handles where a
#                                  closed hand holds them, the way the fingers' axis runs (along the bag), the way up
#                                  (the bag hangs from the hand along -up)
#                    rest <y>                                 SET DOWN: its origin stands this high over the floor (its
#                                  bottom is its origin: 0)
#                    strap <x y z> <x y z>                    the shoulder strap's two rings (for a carry over the shoulder)
# THE BAG'S FRAME: the origin on the floor under its middle; X along its length (0.62 m), Y up, Z across (0.26 m).
# Preview: DUFFEL_PREVIEW=<folder>.
import bpy, math, os
from mathutils import Vector

bpy.ops.wm.read_factory_settings(use_empty=True)
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'assets', 'props', 'duffel')
os.makedirs(OUT, exist_ok=True)
exec(open(os.path.join(ROOT, 'tools', 'power', 'power_lib.py')).read())      # (tri, quad, cyl, beam, ball: script space X east, Y north, Z up)
zone('d')
L, W, H = 0.62, 0.26, 0.30          # length, width (2026-12-25: 0.30 before - it kept the hand far out from the hip), height
COLOURS = {'canvas': (0.085, 0.10, 0.075), 'canvas_d': (0.05, 0.06, 0.045), 'strap': (0.02, 0.02, 0.022), 'zip': (0.55, 0.50, 0.36), 'leather': (0.20, 0.11, 0.06)}



def skin(x, a):
    """The canvas: a soft roll that its own weight pulls out of round - flat and wide below, hanging in between the two bands
    the handles lift it by, puckered toward the ends and pressed in here and there by what is in it."""
    t = x / L + 0.5; e = abs(2.0 * t - 1.0)
    r = 1.0 - 0.10 * e ** 6 + 0.022 * math.sin(3.0 * a + 9.0 * t) * (1.0 - e * e) + 0.016 * math.sin(2.0 * a - 17.0 * t + 1.0)
    r += 0.030 * e ** 5 * math.sin(11.0 * a) + 0.010 * math.sin(7.0 * a + 31.0 * t) * (1.0 - e)
    r -= 0.030 * math.exp(-((abs(x) - 0.13) / 0.022) ** 2)      # the bands pull it in
    y, z = math.cos(a) * 0.5 * W * r, math.sin(a) * 0.5 * H * r
    if z < 0.0: y *= 1.0 + 0.10 * min(1.0, -z / (0.5 * H)); z *= 0.93
    else: z *= 1.0 - 0.10 * math.exp(-(x / 0.075) ** 2) - 0.13 * e ** 3      # it sags between the bands and at both ends
    return Vector((x, y, max(0.5 * H * 0.95 + z, 0.004)))


def body():
    n, m = 40, 34                                     # round the section, along the length
    def N(x, a):
        d = 1e-3; u, v = skin(x + d, a) - skin(x - d, a), skin(x, a + d) - skin(x, a - d)
        return v.cross(u).normalized() if v.cross(u).length > 1e-12 else Vector((0.0, 0.0, -1.0))
    X = [(j / m - 0.5) * L for j in range(m + 1)]
    for j in range(m):
        for i in range(n):
            a0, a1 = TAU * i / n, TAU * (i + 1) / n
            c = [(X[j], a0), (X[j], a1), (X[j + 1], a1), (X[j + 1], a0)]
            pts, nor = [skin(*q) for q in c], [N(*q) for q in c]
            out = sum(((q - Vector((q.x, 0.0, 0.5 * H))).normalized().dot(k) for q, k in zip(pts, nor)))
            if out < 0: nor = [-k for k in nor]
            f = (pts[1] - pts[0]).cross(pts[2] - pts[0])
            if f.dot(nor[0] + nor[1] + nor[2]) < 0: pts.reverse(); nor.reverse()
            quad('canvas', *pts, nor)
    for (x, sx) in ((X[0], -1.0), (X[-1], 1.0)):          # the end caps, full and round, the piping round their seam
        K = 5
        def C(k, i):
            r = k / K; p = skin(x, TAU * i / n); c = Vector((x, 0.0, 0.47 * H)); q = c + (p - c) * r
            return q + Vector((sx * (0.045 * (1.0 - r * r) + 0.004 * math.sin(5.0 * TAU * i / n) * r * (1 - r) * 4), 0.0, 0.0))
        for k in range(K):
            for i in range(n):
                q = [C(k, i), C(k, i + 1), C(k + 1, i + 1), C(k + 1, i)]
                nor = [(Vector((sx, 0.0, 0.0)) + (p - Vector((p.x, 0.0, 0.47 * H))) * 3.2).normalized() for p in q]
                if k == 0: t3, n3 = [q[0], q[2], q[3]], [nor[0], nor[2], nor[3]]
                f = (q[2] - q[0]).cross(q[3] - q[0])
                if f.x * sx < 0: q.reverse(); nor.reverse()
                if k == 0:
                    if (t3[1] - t3[0]).cross(t3[2] - t3[0]).x * sx < 0: t3.reverse(); n3.reverse()
                    tri('canvas_d', *t3, n3)
                else: quad('canvas_d', *q, nor)
        for i in range(n):
            p, q = skin(x, TAU * i / n), skin(x, TAU * (i + 1) / n)
            cyl('strap', p, q, 0.0045, 6, False)
        cx = x + sx * 0.043                               # a grab loop on the end
        for k in range(6):
            u0, u1 = k / 6.0, (k + 1) / 6.0
            f = lambda u: (cx + sx * 0.026 * math.sin(math.pi * u), -0.055 + 0.11 * u, 0.5 * H + 0.015)
            beam('strap', f(u0), f(u1), 0.005, 0.024, 0, False)
    def top(x): return skin(x, 0.25 * TAU).z
    for k in range(18):                                   # the zip along the top, its two pulls
        x0, x1 = -0.5 * L + 0.05 + (L - 0.10) * k / 18.0, -0.5 * L + 0.05 + (L - 0.10) * (k + 1) / 18.0
        beam('strap', (x0, 0.0, top(x0) + 0.0005), (x1, 0.0, top(x1) + 0.0005), 0.030, 0.003, 0, False)
        beam('zip', (x0, 0.0, top(x0) + 0.0025), (x1, 0.0, top(x1) + 0.0025), 0.008, 0.003, 0, False)
    for x in (-0.06, 0.07): beam('zip', (x, 0.0, top(x) + 0.004), (x + 0.03, 0.012, top(x) + 0.012), 0.008, 0.004)
    for x in (-0.13, 0.13):                               # the two webbing bands round it that the handles grow out of
        k = 40
        for i in range(k):
            a0, a1 = TAU * i / k, TAU * (i + 1) / k
            def Q(a, dx):
                p = skin(x + dx, a); c = Vector((x + dx, 0.0, 0.47 * H)); return p + (p - c).normalized() * 0.0035
            def M(a): return Vector((0.0, math.cos(a), math.sin(a)))
            q, nor = [Q(a0, -0.019), Q(a1, -0.019), Q(a1, 0.019), Q(a0, 0.019)], [M(a0), M(a1), M(a1), M(a0)]
            if (q[1] - q[0]).cross(q[2] - q[0]).dot(nor[0]) < 0: q.reverse(); nor.reverse()
            quad('strap', *q, nor)
    y = min(skin(0.0, 0.5 * TAU + d).y for d in (0.0, 0.1, -0.1)) - 0.003      # a leather patch on its side
    quad('leather', (-0.045, y, 0.115), (0.045, y, 0.115), (0.045, y + 0.004, 0.168), (-0.045, y + 0.004, 0.168))


GRIP = Vector((0.0, 0.0, H + 0.115))                  # where the hand closes round both handles


def handles():
    """Two handles of webbing, pulled taut by the weight: each goes straight from its two bands to the hand and lies flat
    along the fingers for the hand's width; there they are together, in a leather wrap."""
    for sy in (-1.0, 1.0):
        lo = [Vector((x, sy * 0.080, skin(x, 0.25 * TAU - sy * 0.72).z)) for x in (-0.13, 0.13)]
        pts = [lo[0]]
        for k in range(1, 4): pts.append(lo[0].lerp(Vector((-0.050, sy * 0.008, GRIP.z - 0.006)), k / 3.0))
        for x in (-0.03, 0.03): pts.append(Vector((x, sy * 0.007, GRIP.z)))
        for k in range(3, 0, -1): pts.append(lo[1].lerp(Vector((0.050, sy * 0.008, GRIP.z - 0.006)), k / 3.0))
        pts.append(lo[1])
        for a, b in zip(pts[:-1], pts[1:]): beam('strap', a, b, 0.006, 0.030, 0, False)
    cyl('leather', GRIP + Vector((-0.052, 0.0, 0.0)), GRIP + Vector((0.052, 0.0, 0.0)), 0.0165, 14)


RINGS = (Vector((-0.5 * L + 0.04, 0.0, H * 0.80)), Vector((0.5 * L - 0.04, 0.0, H * 0.80)))


def strap():
    """The shoulder strap, lying over the bag from ring to ring, a pad in its middle."""
    for r in RINGS: cyl('zip', r + Vector((0.0, -0.012, 0.0)), r + Vector((0.0, 0.012, 0.0)), 0.014, 8)
    pts = []
    for k in range(11):
        t = k / 10.0
        x = RINGS[0].x + (RINGS[1].x - RINGS[0].x) * t
        pts.append(Vector((x, 0.5 * W * 0.72 * math.sin(math.pi * t) + 0.02, H * 0.80 + 0.045 * math.sin(math.pi * t) + 0.02)))
    for a, b in zip(pts[:-1], pts[1:]): beam('strap', a, b, 0.032, 0.005, 0, False)
    beam('canvas_d', pts[4], pts[6], 0.05, 0.012)


body(); handles(); strap()
groups = {g.split('.', 1)[1]: v for g, v in G.items()}
tris = write_mesh(os.path.join(OUT, 'duffel.mesh'), groups)
with open(os.path.join(OUT, 'duffel.txt'), 'w', newline='\n') as f:
    f.write('# the duffel bag (tools/props/make_duffel.py): game space - x along the bag, y up, z across; its origin on the floor under its middle\n')
    f.write('size %.3f %.3f %.3f\n' % (L, H, W))
    for k, c in COLOURS.items(): f.write('colour %s %.3f %.3f %.3f\n' % (k, c[0], c[1], c[2]))
    f.write('grip %.3f %.3f %.3f  1 0 0  0 1 0\n' % (GRIP.x, GRIP.z, -GRIP.y))
    f.write('rest 0.000\n')
    f.write('strap %.3f %.3f %.3f  %.3f %.3f %.3f\n' % (RINGS[0].x, RINGS[0].z, -RINGS[0].y, RINGS[1].x, RINGS[1].z, -RINGS[1].y))
print('DUFFEL', tris, 'triangles in', len(groups), 'groups')
if os.environ.get('DUFFEL_PREVIEW'):
    G2 = {'d.' + k: v for k, v in groups.items()}
    preview(os.path.join(os.environ['DUFFEL_PREVIEW'], 'duffel_'), [('a', (0.9, -1.1, 0.7), (0.0, 0.0, 0.18), 50.0), ('b', (-0.2, -1.2, 0.3), (0.0, 0.0, 0.2), 50.0)], COLOURS, G2, 50.0)

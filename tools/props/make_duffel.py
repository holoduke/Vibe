# A DUFFEL BAG (2026-12-13; the story's intro: "he puts his bag down"): a prop of its own, small, not part of any place.
#   "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/props/make_duffel.py
# Output (assets/props/duffel/):
#   duffel.mesh    groups `<material>` (the place packages' mesh format: `mesh <group> <triangles>`, then corners
#                  `x y z nx ny nz u v` in game space - x right, y up, z back), 600 odd triangles
#   duffel.txt     what whoever carries it reads: its size, its materials' colours, and
#                    grip <x y z>  <dx dy dz>  <ux uy uz>   the HAND-CARRY point: the middle of the two handles where a
#                                  closed hand holds them, the way the fingers' axis runs (along the bag), the way up
#                                  (the bag hangs from the hand along -up)
#                    rest <y>                                 SET DOWN: its origin stands this high over the floor (its
#                                  bottom is its origin: 0)
#                    strap <x y z> <x y z>                    the shoulder strap's two rings (for a carry over the shoulder)
# THE BAG'S FRAME: the origin on the floor under its middle; X along its length (0.62 m), Y up, Z across (0.30 m).
# Preview: DUFFEL_PREVIEW=<folder>.
import bpy, math, os
from mathutils import Vector

bpy.ops.wm.read_factory_settings(use_empty=True)
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'assets', 'props', 'duffel')
os.makedirs(OUT, exist_ok=True)
exec(open(os.path.join(ROOT, 'tools', 'power', 'power_lib.py')).read())      # (tri, quad, cyl, beam, ball: script space X east, Y north, Z up)
zone('d')
L, W, H = 0.62, 0.30, 0.30          # length, width, height
COLOURS = {'canvas': (0.085, 0.10, 0.075), 'canvas_d': (0.05, 0.06, 0.045), 'strap': (0.02, 0.02, 0.022), 'zip': (0.55, 0.50, 0.36), 'leather': (0.20, 0.11, 0.06)}


def body():
    """A barrel flattened at the bottom, sagging a little in the middle; round end caps with a seam."""
    n, m = 14, 10                                     # round the section, along the length
    def P(i, j):
        t = j / m; x = (t - 0.5) * L
        sag = 1.0 - 0.06 * math.sin(math.pi * t)       # the middle hangs in
        bulge = 0.90 + 0.10 * math.sin(math.pi * t) ** 0.5 if 0 < j < m else 0.90
        a = TAU * i / n
        y = math.cos(a) * 0.5 * W * bulge
        z = 0.5 * H + math.sin(a) * 0.5 * H * bulge * sag
        z = max(z, 0.012)                              # it stands on its flat bottom
        return Vector((x, y, z))
    for j in range(m):
        for i in range(n):
            a, b, c, d = P(i, j), P(i, j + 1), P(i + 1, j + 1), P(i + 1, j)
            quad('canvas', a, d, c, b)
    for (j, sx) in ((0, -1.0), (m, 1.0)):               # the end caps, a little domed
        c0 = Vector(((j / m - 0.5) * L + sx * 0.035, 0.0, 0.5 * H))
        for i in range(n):
            a, b = P(i, j), P(i + 1, j)
            if sx < 0: tri('canvas_d', c0, b, a)
            else: tri('canvas_d', c0, a, b)
        # a grab loop on the end
        beam('strap', (c0.x + sx * 0.004, -0.05, 0.5 * H + 0.02), (c0.x + sx * 0.03, 0.0, 0.5 * H + 0.03), 0.022, 0.006)
        beam('strap', (c0.x + sx * 0.03, 0.0, 0.5 * H + 0.03), (c0.x + sx * 0.004, 0.05, 0.5 * H + 0.02), 0.022, 0.006)
    # the zip along the top, its two pulls
    beam('zip', (-0.5 * L + 0.05, 0.0, H * 0.985), (0.5 * L - 0.05, 0.0, H * 0.985), 0.014, 0.006)
    for x in (-0.06, 0.07): beam('zip', (x, 0.0, H * 0.99), (x + 0.03, 0.012, H * 0.99 + 0.012), 0.008, 0.004)
    # the two webbing bands round the body that the handles grow out of, a leather patch
    for x in (-0.13, 0.13):
        k = 12
        for i in range(k):
            a0, a1 = TAU * i / k, TAU * (i + 1) / k
            def Q(a, dx): return Vector((x + dx, math.cos(a) * (0.5 * W * 0.985 + 0.004), max(0.5 * H + math.sin(a) * (0.5 * H * 0.955 + 0.004), 0.010)))
            quad('strap', Q(a0, -0.018), Q(a1, -0.018), Q(a1, 0.018), Q(a0, 0.018))
    quad('leather', (-0.05, -0.5 * W * 0.99 - 0.003, 0.11), (0.05, -0.5 * W * 0.99 - 0.003, 0.11), (0.05, -0.5 * W * 0.99 - 0.003, 0.17), (-0.05, -0.5 * W * 0.99 - 0.003, 0.17))


GRIP = Vector((0.0, 0.0, H + 0.115))                  # where the hand closes round both handles


def handles():
    """Two handles: each an arch of webbing from one band to the other, standing up and meeting over the zip."""
    for sy in (-1.0, 1.0):
        pts = []
        for k in range(9):
            t = k / 8.0
            x = -0.13 + 0.26 * t
            lift = math.sin(math.pi * t)
            pts.append(Vector((x, sy * (0.085 - 0.075 * lift), H * 0.90 + (GRIP.z - H * 0.90) * lift)))
        for a, b in zip(pts[:-1], pts[1:]): beam('strap', a, b, 0.024, 0.006, 0, False)
    # the wrap that holds the two together at the grip
    cyl('leather', GRIP + Vector((-0.045, 0.0, 0.0)), GRIP + Vector((0.045, 0.0, 0.0)), 0.019, 8)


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

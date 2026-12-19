# The bus stop (2026-12-03): run in Blender -  blender -b --python tools/bus/make_stop.py
# Writes assets/bus/stop.mesh and stop.blend (it replaces the stop that make_bus.py's stop() wrote;
# the same footprint, so the NPC world's rules for where people wait hold: npc.cpp commuter_plan).
#
# A kerbed platform 9 m along the road and 3.4 m deep (its top 0.14 m over the ground at the kerb's
# middle) with a tactile strip at the kerb; a steel-and-glass shelter with a bench and a lit ceiling;
# the stop's pole at the kerb with its flag (a bus, the line's number - read from the road, both
# ways), under it the timetable, toward the platform; a lit route panel on the shelter's end;
# a bin; a lamp. All lettering is geometry (tools/signs/sign_lib.py).
# Origin: the middle of the kerb edge; the road toward -Y, the shelter behind (+Y); along X; Z up.
# Game coordinates: x = X, y = Z, z = -Y (as every model here).
import bpy, bmesh, math, os, sys

_here = os.path.dirname(os.path.abspath(__file__))
_src = open(os.path.join(_here, 'make_bus.py')).read()
exec(_src[:_src.index('\ndef stop():')])        # (the helpers: tri, quad, box, rbox, cyl, write, to_blend; the materials' names)
exec(open(os.path.join(os.path.dirname(_here), 'signs', 'sign_lib.py')).read())

RES = 1          # (small print: a few centimetres high)
GREY, SIGN_B, SIGN_W, INK, PANEL = 'g_conc', 'g_p_blue', 'g_white', 'g_black', 'g_lcd'


def lay(g, tris, O, U, V, lift=0.0):
    """Flat triangles ((u, v) each) onto the plane through O spanned by U and V; seen from U x V."""
    O, U, V = Vector(O), Vector(U), Vector(V)
    N = U.cross(V).normalized()
    for t in tris:
        p = [O + U * u + V * v + N * lift for u, v in t]
        tri(g, p[0], p[1], p[2], (N, N, N))


# Keep the material name before the suffix. Each suffix is one removable
# assembly, named in engine/stop_damage.h. The paving has no suffix.
class Assemblies(dict):
    part = ''
    def setdefault(self, name, default):
        return super().setdefault(name + ('__' + self.part if self.part else ''), default)


G = Assemblies()


def stop():
    # ---- the platform: pavers, a kerb all round (higher toward the road), the tactile strip at the kerb
    box(PAVER, (-4.5, 0.0, -0.4), (4.5, 3.4, 0.14))
    rbox('g_kerb', (-4.5, -0.16, -0.4), (4.5, 0.0, 0.16), 0.02)
    for x0, x1 in ((-4.62, -4.5), (4.5, 4.62)): box('g_kerb', (x0, -0.16, -0.4), (x1, 3.52, 0.15))
    box('g_kerb', (-4.5, 3.4, -0.4), (4.5, 3.52, 0.15))
    box(YELLOW, (-4.5, 0.0, 0.14), (4.5, 0.12, 0.145))
    for i in range(60):                                        # (tactile: a row of low domes' squares)
        x = -4.42 + 0.15 * i
        box('g_white', (x, 0.2, 0.14), (x + 0.07, 0.52, 0.146))
    # ---- the shelter: steel posts and rails, glass back and ends, a roof that reaches forward
    sx0, sx1, sy0, sy1, sh = -2.0, 2.0, 1.5, 2.9, 2.45
    for (x, y) in ((sx0, sy1), (sx1, sy1), (sx0, sy0), (sx1, sy0)):
        G.part = ('rear' if y == sy1 else 'front') + ('L' if x < 0 else 'R')
        rbox(BLACK, (x - 0.04, y - 0.04, 0.14), (x + 0.04, y + 0.04, sh), 0.012)
    for i, (a, b) in enumerate(((-1.95,-.69),(-.65,.65),(.69,1.95))):
        G.part = 'pane' + str(i)
        quad2(GLASS, (a, sy1, .34), (b, sy1, .34), (b, sy1, sh-.1), (a, sy1, sh-.1))
    for x in (sx0, sx1):
        G.part = 'endL' if x < 0 else 'endR'
        quad2(GLASS, (x, sy0 + 0.35, 0.34), (x, sy1 - 0.05, 0.34), (x, sy1 - 0.05, sh - 0.1), (x, sy0 + 0.35, sh - 0.1))
    for x in (-0.67, 0.67):
        G.part = 'rearL' if x < 0 else 'rearR'
        rbox(BLACK, (x - 0.02, sy1 - 0.02, 0.14), (x + 0.02, sy1 + 0.02, sh), 0.008)
    for z in (0.30, sh - 0.12):                                # (the rails the panes stand in)
        for x in (sx0, sx1):
            G.part = 'rearL' if x < 0 else 'rearR'
            box(BLACK, (min(0,x), sy1-.025,z), (max(0,x),sy1+.025,z+.05))
            G.part = 'frontL' if x < 0 else 'frontR'
            box(BLACK, (x - 0.025, sy0 + 0.33, z), (x + 0.025, sy1, z + 0.05))
    for k in range(9):                                         # (a row of dots on the glass at eye height: a pane is seen)
        G.part = 'pane' + str(k // 3)
        box('g_white', (sx0 + 0.3 + 0.42 * k, sy1 - 0.004, 1.48), (sx0 + 0.42 + 0.42 * k, sy1 + 0.004, 1.54))
    G.part = 'roof'
    rbox(BLACK, (sx0 - 0.25, sy0 - 0.7, sh), (sx1 + 0.25, sy1 + 0.2, sh + 0.10), 0.03)
    box(WHITE, (sx0 - 0.2, sy0 - 0.65, sh - 0.012), (sx1 + 0.2, sy1 + 0.15, sh))
    box(LIGHT, (-1.2, sy0 + 0.3, sh - 0.03), (1.2, sy0 + 0.5, sh - 0.012))
    # the stop's name band on the roof's front edge (read from the road)
    box(SIGN_B, (-1.5, sy0 - 0.715, sh + 0.005), (1.5, sy0 - 0.70, sh + 0.095))
    lay(SIGN_W, text('COAST ROAD SHUTTLE', 0.0, sh + 0.025, 0.05, 0.5), (0.0, sy0 - 0.716, 0.0), (1, 0, 0), (0, 0, 1))
    # Slim raised roof, rain channel and downpipe along the outside post.
    for x in (-2,2):
        for y in (sy0,sy1):
            G.part = ''
            box(STEEL,(x-.092,y-.092,.142),(x+.092,y+.092,.17))
            for side in (-1,1):
                cyl(STEEL,(x+side*.063,y-.059,.17),(x+side*.063,y-.059,.185),.014,6)
            G.part = 'roof'
            cyl(STEEL,(x,y,2.1),(x,y-.45,sh-.02),.023,8)
        box(STEEL,(x-.033,.86,sh-.056),(x+.033,3.04,sh-.012))
    for k in range(10):
        u = -2.13+.47*k
        box(STEEL,(u,.86,sh+.10),(u+.023,3.04,sh+.124))
    for y in (3.085,3.18):
        box(BLACK,(-2.2,y,2.475),(2.2,y+.015,2.57))
    box(STEEL,(-2.2,3.086,2.466),(2.2,3.19,2.48))
    G.part = 'rearL'
    cyl(STEEL,(-2,3.132,.20),(-2,3.132,2.47),.038,12)
    for z in (.35,1.51,2.23):
        box(BLACK,(-2.02,2.9,z),(-1.98,3.13,z+.036))
        cyl(BLACK,(-2,3.132,z),(-2,3.132,z+.036),.044,10)
    G.part = 'bench'
    # The bench bears on a pair of steel cradles. Its seat height and
    # footprint match the stop's seats and the existing passenger poses.
    for k in range(4):
        y = sy1-.62+.11*k
        rbox(WOOD,(-1.5,y,.58),(1.5,y+.09,.61),.008,2)
        for x in (-1.20,1.20):
            cyl(STEEL,(x,y+.045,.61),(x,y+.045,.613),.008,8)
    for x in (-1.20,1.20):
        rbox(STEEL,(x-.09,2.27,.14),(x+.09,2.795,.175),.012,2)
        cyl(STEEL,(x,2.52,.17),(x,2.52,.564),.052,12)
        box(BLACK,(x-.034,2.26,.526),(x+.034,2.81,.58))
        cyl(STEEL,(x,2.796,.56),(x,2.836,1.065),.026,10)
        for y in (2.31,2.75):
            cyl(STEEL,(x,y,.175),(x,y,.19),.015,6)
    for k in range(3):
        z=.755+.105*k
        y=2.765+.009*k
        rbox(WOOD,(-1.5,y,z),(1.5,y+.032,z+.09),.008,2)
        for x in (-1.20,1.20):
            cyl(STEEL,(x,y,z+.045),(x,y-.003,z+.045),.009,8)
    for x in (-1.44,1.44):
        cyl(BLACK,(x,2.37,.60),(x,2.37,.79),.017,10)
        cyl(BLACK,(x,2.7,.60),(x,2.7,.79),.017,10)
        rbox(STEEL,(x-.028,2.324,.772),(x+.028,2.765,.807),.015,2)
    # ---- the route panel on the east end: a lit case, the four stops along the line, read from inside the shelter
    G.part = 'map'
    rbox(BLACK, (sx1 - 0.06, sy0 + 0.4, 0.5), (sx1 + 0.02, sy1 - 0.1, 2.1), 0.015)
    box(PANEL, (sx1 - 0.065, sy0 + 0.5, 0.6), (sx1 - 0.06, sy1 - 0.2, 2.0))
    O, U, V = (sx1 - 0.066, sy1 - 0.2, 0.6), (0, -1, 0), (0, 0, 1)          # (u from the panel's left as read, 0 .. 0.7; v up, 0 .. 1.4)
    lay(INK, text('SHUTTLE 1', 0.35, 1.24, 0.075, 0.5) + text('Coast Road', 0.35, 1.14, 0.045, 0.5), O, U, V)
    lay(INK, stroke([(0.14, 0.34), (0.14, 0.98)], 0.022, False), O, U, V)
    for k, name in enumerate(('Airfield', 'Launch Site', 'Coast Mall', 'Mine Road')):
        y = 0.98 - (0.64 / 3) * k
        lay(INK, disc(0.14, y, 0.042, 20), O, U, V)
        lay('g_white', disc(0.14, y, 0.024, 16), O, U, V, 0.0015)
        lay(INK, text(name, 0.23, y - 0.026, 0.052), O, U, V)
    lay(INK, text('Both ways round the coast road', 0.35, 0.20, 0.026, 0.5) + text('Day and night, about every 5 minutes', 0.35, 0.14, 0.026, 0.5), O, U, V)
    # Slatted litter bin with a recessed liner and rain bonnet. The dark
    # inside remains visible through the gaps between the wood strips.
    G.part = 'bin'
    bx,by=-2.9,2.2
    for g,a,b,r in ((BLACK,.14,.238,.166),(BLACK,.224,.848,.181),
                    (STEEL,.226,.261,.209),(STEEL,.803,.843,.209)):
        cyl(g,(bx,by,a),(bx,by,b),r,24)
    for k in range(20):
        ang=TAU*k/20
        def slat(t,r,z):
            return (bx+r*math.cos(ang+t),by+r*math.sin(ang+t),z)
        a,b = -.121,.121
        for p,q in (((a,.197),(b,.197)),((a,.181),(a,.197)),((b,.197),(b,.181))):
            quad(WOOD,slat(*p,.26),slat(*q,.26),slat(*q,.805),slat(*p,.805))
    for x in (bx-.18,bx+.18):
        cyl(STEEL,(x,by,.84),(x,by,1),.019,10)
    cyl(BLACK,(bx,by,.991),(bx,by,1.014),.232,24)
    cyl(STEEL,(bx,by,1.014),(bx,by,1.044),.218,24)
    # ---- the pole at the kerb: the flag across the road's direction (read by who drives or walks up, both ways)
    G.part = 'sign'
    px, py = 3.2, 0.55
    cyl(STEEL, (px, py, 0.14), (px, py, 3.05), 0.04, 10)
    cyl(BLACK,(px,py,.14),(px,py,.19),.126,12)
    cyl(STEEL,(px,py,.19),(px,py,.49),.066,12)
    for z in (2.41,2.88):
        cyl(STEEL,(px,py,z),(px,py,z+.031),.055,12)
        box(STEEL,(px-.02,py,z),(px+.02,py+.079,z+.031))
    f0, f1, z0, z1 = py + 0.05, py + 0.75, 2.30, 3.00            # the flag: 0.7 x 0.7, out toward the platform
    box(STEEL, (px - 0.012, f0, z0), (px + 0.012, f1, z1))
    for face in (1.0, -1.0):
        O, U, V = (px + face * 0.013, 0.5 * (f0 + f1), z0), (0, face, 0), (0, 0, 1)
        lay(SIGN_B, rrect(-0.35, 0.0, 0.35, 0.70, 0.05), O, U, V)
        lay(SIGN_W, rrect(-0.30, 0.24, 0.30, 0.65, 0.04), O, U, V, 0.0015)
        lay(SIGN_B, xf(pic_bus(), 0.50, None, 0.0, 0.46), O, U, V, 0.003)
        lay(SIGN_W, xf(pic_bus_windows(), 0.50, None, 0.0, 0.46), O, U, V, 0.0045)
        lay(SIGN_W, text('BUS', -0.02, 0.05, 0.13, 1.0) + text('1', 0.20, 0.05, 0.13, 0.5), O, U, V, 0.0015)
    # ---- the timetable under it, toward the platform: a framed white sheet
    t0, t1, tz0, tz1 = px - 0.30, px + 0.30, 1.25, 2.15
    box(STEEL, (t0 - 0.02, py + 0.04, tz0 - 0.02), (t1 + 0.02, py + 0.07, tz1 + 0.02))
    box('g_white', (t0, py + 0.07, tz0), (t1, py + 0.075, tz1))
    O, U, V = (t1, py + 0.076, tz0), (-1, 0, 0), (0, 0, 1)                   # (read from the platform: u 0 .. 0.6 from its left, v up 0 .. 0.9)
    lay(SIGN_B, rect(0.0, 0.76, 0.60, 0.90), O, U, V)
    lay(SIGN_W, text('SHUTTLE 1', 0.03, 0.80, 0.06), O, U, V, 0.001)
    rows = (('Timetable', 0.034), ('Airfield - Launch Site - Coast Mall - Mine Road', 0.017), ('and back, both ways round the coast road', 0.021), ('', 0.0),
            ('Every day', 0.028), ('05:30 - 07:00    every 10 min', 0.024), ('07:00 - 19:00    every  5 min', 0.024), ('19:00 - 23:30    every 10 min', 0.024),
            ('Night', 0.028), ('23:30 - 05:30    every  5 min', 0.024), ('', 0.0), ('Signal the driver. Pay on board.', 0.021))
    y = 0.70
    for s, h in rows:
        if h > 0.0: lay(INK, text(s, 0.03, y - h, h), O, U, V)
        y -= (h if h > 0.0 else 0.012) + 0.022
    lay(INK, rect(0.03, 0.045, 0.57, 0.049), O, U, V)
    # ---- a lamp at the platform's west end: a post, an arm toward the road, a lit head
    G.part = 'lamp'
    lx, ly = -4.1, 3.0
    cyl(STEEL, (lx, ly, 0.14), (lx, ly, 4.6), 0.055, 10)
    cyl(STEEL, (lx, ly, 4.55), (lx, ly - 1.5, 4.75), 0.035, 8)
    rbox(BLACK, (lx - 0.14, ly - 2.1, 4.70), (lx + 0.14, ly - 1.4, 4.82), 0.03)
    box(LIGHT, (lx - 0.10, ly - 2.04, 4.685), (lx + 0.10, ly - 1.46, 4.70))


def write(name):
    with open(os.path.join(OUT, name), 'w') as f:
        materials = list(dict.fromkeys(k.split('__')[0] for k in G))
        for g, v in sorted(G.items(), key=lambda p: materials.index(p[0].split('__')[0])):
            f.write('mesh %s %d\n' % (g, len(v) // 3))
            for p, n, uv in v:
                f.write('%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f\n' % (p.x, p.z, -p.y, n.x, n.z, -n.y, uv[0], uv[1]))
    return sum(len(v) for v in G.values()) // 3


def to_blend(col_name):
    col = bpy.data.collections.new(col_name); bpy.context.scene.collection.children.link(col)
    for g, v in G.items():
        me = bpy.data.meshes.new(col_name + '_' + g)
        me.from_pydata([tuple(p) for p, _, _ in v], [], [(i, i + 1, i + 2) for i in range(0, len(v), 3)]); me.update()
        col.objects.link(bpy.data.objects.new(col_name + '_' + g, me))


stop()
n = write('stop.mesh')
print('stop.mesh %d triangles' % n)
for g, v in sorted(G.items(), key=lambda kv: -len(kv[1])): print('   %-10s %6d' % (g, len(v) // 3))
if '--mesh-only' not in sys.argv:
    to_blend('stop')
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'stop.blend'))

# The car park's gate and the stop line (2026-12-02): run in Blender -
#   blender -b --python tools/signal/make_gate.py
# Writes levels/city/signal/gate.mesh (the entrance of the tower's car park: kerbs, flank walls with hedges, a
# portal over the road, two booths with raised barriers, a parking sign, bollards, lamps), stopline.mesh (a
# white line 1 m wide: the engine widens it to the lane) and gate.blend.
# Origin: the end of the tower's road at the car park's kerb, on the road's middle. +X: back along the road,
# away from the car park. +Y: left of that (north when the road runs east). Z up. The lanes are 1.5 m either
# side of the middle; nothing here stands within 3.3 m of it.
# Game coordinates: x = X, y = Z, z = -Y (as every model here); the engine turns it to the road (signals.cpp).
import bpy, bmesh, math, os

_here = os.path.dirname(os.path.abspath(__file__))
_src = open(os.path.join(_here, 'make_signal.py')).read()
exec(_src[:_src.index('\ndef signal():')])       # (the helpers: tri, quad, box, rbox, cyl, write, to_blend)

CONC, CAP, KERB, HEDGE, DARK, METAL = 'o_concrete', 'g_steel', 'g_kerb', 'o_plant_d', 'g_steel', 'g_metal'
D = 0.35      # how deep everything is set into the ground (the ground is not quite level)


def gate(sign=True):
    for s in (1.0, -1.0):
        Y = lambda y: s * y
        # the kerb along the road's edge, and a rounded end at the car park's kerb
        rbox(KERB, (0.4, Y(3.3), -D), (15.5, Y(3.58), 0.16), 0.03)
        # the flank wall along the car park's edge, a dark cap, a hedge behind it
        rbox(CONC, (0.3, Y(4.3), -D), (0.85, Y(14.0), 1.0), 0.03)
        box(CAP, (0.24, Y(4.24), 1.0), (0.91, Y(14.06), 1.07))
        # (a strip of dark planting at its foot, low)
        rbox('o_soil', (0.95, Y(4.4), -D), (1.75, Y(13.9), 0.12), 0.03)
        for i in range(12):
            cx, cy = 1.35, 4.9 + 0.78 * i
            rbox(HEDGE, (cx - 0.33, Y(cy - 0.36), 0.05), (cx + 0.33, Y(cy + 0.36), 0.5 + 0.12 * ((i * 7) % 3)), 0.2, 4)
        rbox(CONC, (0.2, Y(13.9), -D), (1.0, Y(14.6), 1.25), 0.03)                    # the wall's end pier
        box(CAP, (0.14, Y(13.84), 1.25), (1.06, Y(14.66), 1.32))
        # the portal's column
        rbox(CONC, (8.7, Y(4.35), -D), (9.3, Y(4.95), 5.0), 0.04)
        # the booth: a plinth, a low wall, glass all round, a roof with a lit edge
        bx0, bx1, by0, by1 = 4.9, 7.3, 3.95, 5.65
        rbox(CONC, (bx0 - 0.25, Y(by0 - 0.2), -D), (bx1 + 0.25, Y(by1 + 0.2), 0.2), 0.03)
        box('g_white', (bx0, Y(by0), 0.2), (bx1, Y(by1), 1.1))
        box(DARK, (bx0 - 0.02, Y(by0 - 0.02), 1.1), (bx1 + 0.02, Y(by1 + 0.02), 1.16))
        for (x, y) in ((bx0, by0), (bx1 - 0.08, by0), (bx0, by1 - 0.08), (bx1 - 0.08, by1 - 0.08)):
            y0, y1 = sorted((Y(y), Y(y + 0.08)))
            box(DARK, (x, y0, 1.16), (x + 0.08, y1, 2.3))                              # the corner posts
        g0, g1 = sorted((Y(by0 + 0.03), Y(by1 - 0.03)))
        quad2('o_glass', (bx0 + 0.04, g0, 1.16), (bx1 - 0.04, g0, 1.16), (bx1 - 0.04, g0, 2.3), (bx0 + 0.04, g0, 2.3))
        quad2('o_glass', (bx0 + 0.04, g1, 1.16), (bx1 - 0.04, g1, 1.16), (bx1 - 0.04, g1, 2.3), (bx0 + 0.04, g1, 2.3))
        quad2('o_glass', (bx0 + 0.04, g0, 1.16), (bx0 + 0.04, g1, 1.16), (bx0 + 0.04, g1, 2.3), (bx0 + 0.04, g0, 2.3))
        quad2('o_glass', (bx1 - 0.04, g0, 1.16), (bx1 - 0.04, g1, 1.16), (bx1 - 0.04, g1, 2.3), (bx1 - 0.04, g0, 2.3))
        rbox('g_roof', (bx0 - 0.4, Y(by0 - 0.4), 2.3), (bx1 + 0.4, Y(by1 + 0.4), 2.5), 0.04)
        box('o_light', (bx0 - 0.3, Y(by0 - 0.34), 2.27), (bx1 + 0.3, Y(by0 - 0.24), 2.3))  # (the lit edge, road side)
        box('console', (bx0 + 0.3, Y(by0 + 0.25), 0.2), (bx1 - 0.3, Y(by0 + 0.75), 1.0))   # a desk inside
        # the barrier: its housing on the verge. The boom is a part of its own (boom(), below): the engine
        # hinges it at (hx, hy - 0.3, 0.95) and moves it (vk_engine/gates.cpp) - and a lamp on the housing.
        hx, hy = 3.9, 3.85
        rbox('g_yellow', (hx - 0.22, Y(hy - 0.22), -D), (hx + 0.22, Y(hy + 0.22), 1.1), 0.03)
        box(DARK, (hx - 0.24, Y(hy - 0.24), 1.1), (hx + 0.24, Y(hy + 0.24), 1.14))
        cyl(DARK, (hx, Y(hy - 0.3), 0.95), (hx, Y(hy), 0.95), 0.06, 8)
        # bollards down the verge
        for x in (10.8, 12.4, 14.0, 15.6):
            cyl('g_yellow', (x, Y(3.95), -D), (x, Y(3.95), 0.85), 0.07, 10)
            cyl(DARK, (x, Y(3.95), 0.55), (x, Y(3.95), 0.68), 0.074, 10)
        # a lamp at the end of the wall
        lx, ly = 0.6, 14.25
        cyl(METAL, (lx, Y(ly), 1.3), (lx, Y(ly), 6.2), 0.06, 10)
        cyl(METAL, (lx, Y(ly), 6.2), (lx + 1.3, Y(ly), 6.35), 0.04, 8)
        rbox(DARK, (lx + 0.8, Y(ly - 0.14), 6.3), (lx + 1.5, Y(ly + 0.14), 6.42), 0.03)
        box('o_light', (lx + 0.86, Y(ly - 0.1), 6.285), (lx + 1.44, Y(ly + 0.1), 6.3))
    # the portal's beam, a lit strip under it over each lane
    rbox(DARK, (8.6, -5.25, 5.0), (9.4, 5.25, 5.75), 0.05)
    box(METAL, (8.55, -5.3, 5.3), (9.45, 5.3, 5.36))
    for y in (-1.6, 1.6):
        box('o_light', (8.75, y - 1.0, 4.975), (9.25, y + 1.0, 5.0))
    # the sign on the beam, both faces: a blue square, a white P
    if not sign:
        # (the launch site's: no parking sign - a hazard band along the beam instead)
        for i in range(20):
            box('g_yellow' if i % 2 == 0 else 'g_black', (8.58, -5.0 + 0.5 * i, 5.08), (9.42, -4.5 + 0.5 * i, 5.24))
        return
    box(DARK, (8.92, -0.7, 5.75), (9.08, 0.7, 7.15))                                    # the sign's board
    for face in (1.0, -1.0):
        x0 = 9.0 + face * 0.08
        x1 = x0 + face * 0.015
        x2 = x1 + face * 0.012
        box('g_sign_b', (x0, -0.6, 5.85), (x1, 0.6, 7.05))
        m = face                                                                        # (the P reads the right way from each side)
        P = lambda ya, za, yb, zb: box('g_sign_w', (x1, m * ya, 5.85 + za), (x2, m * yb, 5.85 + zb))
        P(-0.30, 0.20, -0.12, 1.00)       # the stem
        P(-0.12, 0.84, 0.22, 1.00)        # the bowl: top
        P(-0.12, 0.50, 0.22, 0.66)        #           bottom
        P(0.14, 0.50, 0.32, 1.00)         #           side


def stopline():
    quad('g_line', (-0.5, 0.0, 0.0), (0.5, 0.0, 0.0), (0.5, 0.45, 0.0), (-0.5, 0.45, 0.0))


def post():
    """A marker post on the verge: white, a black band, a red reflector to the traffic (-Y)."""
    rbox('g_white', (-0.06, -0.045, -D), (0.06, 0.045, 1.0), 0.02)
    box('g_black', (-0.065, -0.05, 0.62), (0.065, 0.05, 0.86))
    box('lamp_red', (-0.035, -0.056, 0.67), (0.035, -0.05, 0.81))


def psign(side):
    """The parking sign before the junction: a blue board on two posts, a white P and an arrow to the side
    the road leaves (side: +1 right, -1 left). Origin: on the right-hand verge; it faces the traffic (-Y)."""
    for x in (-0.55, 0.55):
        cyl('g_metal', (x, 0.0, -D), (x, 0.0, 3.1), 0.045, 10)
    box('g_metal', (-0.95, 0.02, 1.75), (0.95, 0.06, 3.15))
    box('g_sign_b', (-0.9, 0.005, 1.8), (0.9, 0.02, 3.1))
    W = lambda x0, z0, x1, z1: box('g_sign_w', (x0, -0.008, 1.8 + z0), (x1, 0.005, 1.8 + z1))
    px = -0.62 if side > 0 else 0.1                     # (the P on the far side from the arrow)
    W(px, 0.25, px + 0.14, 1.05); W(px + 0.14, 0.91, px + 0.42, 1.05); W(px + 0.14, 0.62, px + 0.42, 0.76); W(px + 0.38, 0.62, px + 0.52, 1.05)
    # the arrow: a shaft and a head (stepped bars)
    ax = 0.05 if side > 0 else -0.05
    d = 1.0 if side > 0 else -1.0
    lo, hi = sorted((ax, ax + d * 0.45))
    W(lo, 0.58, hi, 0.72)
    for i in range(5):
        x0 = ax + d * (0.45 + 0.06 * i); h = 0.26 - 0.055 * i
        lo, hi = sorted((x0, x0 + d * 0.06))
        W(lo, 0.65 - h, hi, 0.65 + h)


def boom(L):
    """A barrier's boom, L metres: from its hinge (the origin) along -Y, white and red; a counterweight
    behind the hinge, a red reflector at its tip. The engine turns it about X (gates.cpp)."""
    # One continuous chamfered section with alternating reflective panels.
    # No hidden end faces between adjacent stripes.
    section = [(-.039,-.055),(.039,-.055),(.049,-.038),(.049,.038),
               (.039,.055),(-.039,.055),(-.049,.038),(-.049,-.038)]
    n = max(2, round(L/.45))
    for k in range(n):
        a,b = (.12+(L-.12)*i/n for i in (k,k+1))
        for i,(x,z) in enumerate(section):
            u,v = section[i-1]
            mat = DARK if i == 1 else ('g_red' if k%2 else 'g_white')
            quad(mat,(u,-a,v),(x,-a,z),(x,-b,z),(u,-b,v))
    box(DARK,(-.045,-L-.012,-.052),(.045,-L+.009,.052))
    box('lamp_red',(-.052,-L+.012,-.03),(.052,-L+.108,.03))
    # Tail weight, hinge discs and the bolted clamp about the spar.
    rbox(DARK,(-.07,-.15,-.09),(.07,.42,.09),.017,2)
    box('g_yellow',(-.072,.26,-.063),(.072,.35,.063))
    for s in (-1,1):
        cyl(METAL,(s*.068,0,0),(s*.084,0,0),.067,16)
        cyl(DARK,(s*.084,0,0),(s*.094,0,0),.03,6)
        for y in (-.11,.12):
            cyl(METAL,(s*.07,y,0),(s*.079,y,0),.013,6)


def gate_lamp(mat):
    """Weather-sealed beacon with a dark cap and a fluted lens."""
    cyl(DARK,(0,0,0),(0,0,.044),.091,16)
    cyl(METAL,(0,0,.044),(0,0,.055),.084,16)
    cyl(mat,(0,0,.055),(0,0,.17),.07,16,False)
    for z in (.077,.109,.141):
        for i in range(16):
            def ring(j,h,r):
                a=TAU*j/16
                return (r*math.cos(a),r*math.sin(a),z+h)
            for h0,r0,h1,r1 in ((0,.07,.005,.075),(.005,.075,.01,.07)):
                quad(mat,ring(i,h0,r0),ring(i+1,h0,r0),ring(i+1,h1,r1),ring(i,h1,r1))
    cyl(DARK,(0,0,.17),(0,0,.181),.082,16)


SCAN = 'g_scan'       # (rocket.cpp kMats: a lit cyan)


def lane_scanner():
    """A SCANNER OVER ONE LANE (2026-12-27, the airbase's gate plaza: a portal at each of its four ways in - until then one arch over
    the whole road). It stands over the middle of the car that waits at the boom, its legs on the islands either side. Origin: the
    lane's middle; +X back along the lane, +Y the lane's right. The inside is 3.6 m wide and 3.95 m high."""
    W, H = 2.05, 3.95
    for s in (1.0, -1.0):
        y0, y1 = sorted((s * (W - 0.15), s * (W + 0.15)))
        rbox(DARK, (-0.24, y0, -D), (0.24, y1, H), 0.04)
        rbox(METAL, (-0.31, y0 - 0.05, -D), (0.31, y1 + 0.05, 0.42), 0.03)
        yi = s * (W - 0.15)
        ya, yb = sorted((yi - s * 0.015, yi))
        box(SCAN, (-0.05, ya, 0.6), (0.05, yb, H - 0.2))                       # a lit strip down its inner face
        for z in (0.95, 1.6, 2.25, 2.9):                                       # the sensors either side of it
            for x in (-0.15, 0.15):
                lo, hi = sorted((yi - s * 0.02, yi))
                box('g_black', (x - 0.05, lo, z - 0.07), (x + 0.05, hi, z + 0.07))
        # a camera on an arm, down at the plate
        yo = s * (W - 0.05)
        cyl(DARK, (0.24, yo, H - 0.35), (0.62, yo - s * 0.12, H - 0.42), 0.025, 8)
        rbox(METAL, (0.55, yo - s * 0.12 - 0.07, H - 0.52), (0.85, yo - s * 0.12 + 0.07, H - 0.38), 0.02)
        box('g_black', (0.85, yo - s * 0.12 - 0.05, H - 0.50), (0.856, yo - s * 0.12 + 0.05, H - 0.40))
    rbox(DARK, (-0.28, -W - 0.15, H), (0.28, W + 0.15, H + 0.36), 0.05)        # the beam
    box(METAL, (-0.30, -W - 0.17, H + 0.15), (0.30, W + 0.17, H + 0.18))
    box(SCAN, (-0.06, -W + 0.35, H - 0.015), (0.06, W - 0.35, H))              # lit under it
    # the bay on the road: its outline lit where the car stands
    for y in (-1.42, 1.42): box(SCAN, (-2.4, y - 0.03, 0.010), (2.4, y + 0.03, 0.022))
    for x in (-2.4, 2.4): box(SCAN, (x - 0.03, -1.42, 0.010), (x + 0.03, 1.42, 0.022))


def lane_ring():
    """Its plane of light: a lit frame across the lane that the engine runs along the car."""
    y0, y1, z0, z1, t = -1.84, 1.84, 0.10, 3.6, 0.028
    box(SCAN, (-t, y0, z0), (t, y0 + 0.05, z1)); box(SCAN, (-t, y1 - 0.05, z0), (t, y1, z1))
    box(SCAN, (-t, y0, z1 - 0.05), (t, y1, z1)); box(SCAN, (-t, y0, z0), (t, y1, z0 + 0.05))


def lane_light(mat):
    """Its sign to who waits: a lit bar on both faces of the beam."""
    for x0, x1 in ((0.28, 0.30), (-0.30, -0.28)): box(mat, (x0, -1.2, 4.17), (x1, 1.2, 4.25))


def stats(name, n): print('%-16s %6d triangles' % (name, n))


for nm, L in (('boom', 3.3),):
    boom(L); stats(nm + '.mesh', write(nm + '.mesh')); to_blend(nm); G.clear()
for nm, m in (('gate_lamp_r', 'g_sig_r'), ('gate_lamp_g', 'g_sig_g')):
    gate_lamp(m); stats(nm + '.mesh', write(nm + '.mesh')); to_blend(nm); G.clear()
lane_scanner(); stats('lane_scanner.mesh', write('lane_scanner.mesh')); to_blend('lane_scanner'); G.clear()
lane_ring(); stats('lane_ring.mesh', write('lane_ring.mesh')); to_blend('lane_ring'); G.clear()
for nm, m in (('lane_red', 'g_sig_r'), ('lane_green', 'g_sig_g')):
    lane_light(m); stats(nm + '.mesh', write(nm + '.mesh')); to_blend(nm); G.clear()


# (the tower's own gate, gate(True), gave way to the plaza of tools/tower/make_gate_plaza.py on 2026-12-27)
stopline(); stats('stopline.mesh', write('stopline.mesh')); to_blend('stopline'); G.clear()
# (the launch site's gate: the model of the place package launch_gate since 2026-12-13 - levels/city/places/launch_gate/gate.mesh)
gate(False); stats('gate_site.mesh', write(os.path.join('..', 'places', 'launch_gate', 'gate.mesh'))); to_blend('gate_site'); G.clear()
post(); stats('post.mesh', write('post.mesh')); to_blend('post'); G.clear()
for nm, sd in (('psign_r', 1.0), ('psign_l', -1.0)):
    psign(sd); stats(nm + '.mesh', write(nm + '.mesh')); to_blend(nm); G.clear()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'gate.blend'))

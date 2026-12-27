# THE AIRBASE'S GATE PLAZA AND THE BUS STATION BEFORE IT (2026-12-27): run in Blender -
#   blender -b --python tools/airfield/make_air_gate.py
# Writes assets/places/airfield_gate/gate.mesh, gate.col, gate.paint and gate.blend. Then: vibe_placepack
# assets/places/airfield_gate --far 800, vibe_navbake assets/places/airfield_gate.
#   the plaza       between the end of the base's road (x 1466) and the forecourt (x 1424): four lanes in, each with a guard's booth
#                   and a scanner of its own (the scanners and the booms are the game's: vk_engine/places/gates.cpp), four out; one
#                   flat canopy over all of it. Paving, kerbs, islands and booths are the hotel's plaza's (tools/tower/
#                   make_gate_plaza.py, whose functions this script runs in other finishes): one set of measures, engine/gate_junction.h.
#   the bus station north of the road, outside the fence: a ring round a green, three bays and a platform on either side of it with a
#                   passing lane inside them, waiting halls under a long roof, the walk round the north end, the wall that holds the coast
#                   road's bank, and a way on through the fence for who comes on foot. Its measures: engine/bus_station.h.
# X east, Y north, Z up, from (1320, 66, -430) (engine/airfield.h kPlazaX, kGateZ).
import bpy, math, os, re

_here = os.path.dirname(os.path.abspath(__file__))
_root = os.path.dirname(os.path.dirname(_here))
_src = open(os.path.join(_root, 'tools', 'tower', 'make_gate_plaza.py'), encoding='utf-8').read()
exec(_src[:_src.index('\npaving(); rail_and_hedge(); gates(); roof()')].replace("'assets', 'places', 'tower_gate'", "'assets', 'places', 'airfield_gate'").replace(
    "os.path.abspath(__file__)", "os.path.join(%r, 'tools', 'tower', 'x.py')" % _root))
exec(open(os.path.join(_root, 'tools', 'paint', 'paint_lib.py'), encoding='utf-8').read())
OUT = os.path.join(_root, 'assets', 'places', 'airfield_gate')
_b = open(os.path.join(_root, 'src', 'engine', 'bus_station.h'), encoding='utf-8').read()
def bus(name):
    m = re.search(r'\b' + name + r' = ([-0-9.]+)f?[,;]', _b)
    if not m: raise SystemExit('bus_station.h: no ' + name)
    return float(m.group(1))

TOP = 0.04                          # (engine/airfield.h kPaveTop; the functions above read it when they run)
CONC, STEEL, GALV, WHITE, BLACK, YEL, NAVY, LIT = 'g_conc', 'g_steel', 'g_metal', 'g_white', 'g_black', 'g_yellow', 'g_navy', 'sign_lit'
STONE, FRAME, BRASS, WOOD = CONC, STEEL, YEL, 'g_desk'      # (the hotel's stone, bronze, brass and wood)
NOGRASS, SHELTER = [], []
FENCE_X = 131.0                     # the base's fence (tools/airfield/make_airfield.py: X 251 of the airfield's)


def flag(x, y, colours, h=9.5):
    """A flag on a tapering pole, blown out to the north-east, three bands."""
    cyl(CONC, (x, y, -0.3), (x, y, 0.32), 0.24, 14)
    cyl(GALV, (x, y, 0.32), (x, y, h), 0.055, 10); cyl(YEL, (x, y, h), (x, y, h + 0.1), 0.075, 10)
    n, W, Ht = 12, 2.4, 1.5
    P = lambda i, k: (x + 0.06 + 0.80 * W * i / n, y + 0.60 * W * i / n + 0.16 * math.sin(i * 0.95) * i / n, h - 0.15 - Ht * k / 3.0 - 0.22 * (i / n) ** 1.6 - 0.05 * math.sin(i * 0.95 + 0.6) * i / n)
    for k in range(3):
        for i in range(n): quad2(colours[k], P(i, k + 1), P(i + 1, k + 1), P(i + 1, k), P(i, k))
    col((x - 0.1, y - 0.1, 0.0), (x + 0.1, y + 0.1, 4.0))


def barrier(x0, x1, y, s):
    """Concrete safety barriers, one after another along X; their sloping face to the road (s: which side of y it lies on, -1 north of the road)."""
    x = x0
    while x < x1 - 1.0:
        b = min(x + 2.9, x1)
        prof = [(0.30, DEEP), (0.30, 0.10), (0.14, 0.36), (0.09, 0.86), (-0.09, 0.86), (-0.14, 0.36), (-0.30, 0.10), (-0.30, DEEP)]
        for (ya, za), (yb, zb) in zip(prof, prof[1:]):
            wall_quad4(CONC, (x, y + ya, za), (b, y + ya, za), (b, y + yb, zb), (x, y + yb, zb), (0.0, ya + yb, 0.6 if ya * yb < 0 or za != zb else 0.0))
        for xe, w in ((x, -1.0), (b, 1.0)):
            for i in range(3): wall_quad4(CONC, (xe, y - prof[i][0], prof[i][1]), (xe, y + prof[i][0], prof[i][1]), (xe, y + prof[i + 1][0], prof[i + 1][1]), (xe, y - prof[i + 1][0], prof[i + 1][1]), (w, 0.0, 0.0))
        box(YEL, (x + 0.35, y - 0.101, 0.70), (x + 0.75, y + 0.101, 0.80)); box(BLACK, (b - 0.75, y - 0.101, 0.70), (b - 0.35, y + 0.101, 0.80))
        col((x, y - 0.30, DEEP), (b, y + 0.30, 0.86))
        x = b + 0.12


def guard_booth(x0, x1, y0, y1, z, s, number):
    """A guard's booth beside a lane in: concrete to the sill, glass all round leaning out a little, a flat steel roof with a lit edge;
    a desk, a screen, a badge reader outside at the driver's window. s: +1 the lane is north of it."""
    rbox(CONC, (x0, y0, z - 0.02), (x1, y1, z + 0.94), 0.03)
    box(NAVY, (x0 - 0.008, y0 - 0.008, z + 0.52), (x1 + 0.008, y1 + 0.008, z + 0.70))
    box(STEEL, (x0 - 0.03, y0 - 0.03, z + 0.94), (x1 + 0.03, y1 + 0.03, z + 0.985))
    t, zt = 0.05, z + 2.36
    for px in (x0, 0.5 * (x0 + x1) - 0.5 * t, x1 - t):
        for py in (y0, y1 - t): box(STEEL, (px, py, z + 0.985), (px + t, py + t, zt))
    e = 0.5 * t
    for (a, b) in (((x0 + e, y0 + e), (x1 - e, y0 + e)), ((x1 - e, y0 + e), (x1 - e, y1 - e)), ((x1 - e, y1 - e), (x0 + e, y1 - e)), ((x0 + e, y1 - e), (x0 + e, y0 + e))):
        quad2('o_glass', (*a, z + 0.985), (*b, z + 0.985), (*b, zt), (*a, zt))
    rbox('g_roof', (x0 - 0.22, y0 - 0.10, zt), (x1 + 0.22, y1 + 0.10, zt + 0.16), 0.03)
    for f in (-1.0, 1.0):
        ye = (y1 + 0.10) if f > 0 else (y0 - 0.10)
        box(LAMP, (x0 - 0.1, min(ye, ye + f * 0.008), zt + 0.05), (x1 + 0.1, max(ye, ye + f * 0.008), zt + 0.10))
    ym = 0.5 * (y0 + y1); yl = y1 if s > 0 else y0
    box(WOOD, (x0 + 0.25, min(yl - s * 0.42, yl - s * 0.08), z + 0.94), (x1 - 0.25, max(yl - s * 0.42, yl - s * 0.08), z + 0.985))
    box(BLACK, (x0 + 0.55, yl - s * 0.32 - 0.02, z + 1.0), (x0 + 0.95, yl - s * 0.32 + 0.02, z + 1.27))
    box('screen', (x0 + 0.57, yl - s * 0.345 - 0.004, z + 1.02), (x0 + 0.93, yl - s * 0.345 + 0.004, z + 1.25))
    # the badge reader on its arm
    rx = x0 + 1.55
    box(BLACK, (rx - 0.10, min(yl, yl + s * 0.12), z + 0.98), (rx + 0.10, max(yl, yl + s * 0.12), z + 1.26))
    box('screen', (rx - 0.07, min(yl + s * 0.12, yl + s * 0.126), z + 1.06), (rx + 0.07, max(yl + s * 0.12, yl + s * 0.126), z + 1.22))
    cyl('g_sig_g', (rx, yl + s * 0.12, z + 1.02), (rx, yl + s * 0.135, z + 1.02), 0.018, 8)
    col((x0, y0, 0.0), (x1, y1, zt + 0.16))


# ---- the canopy: flat, on round concrete columns, a deep steel edge with a line of light in it
CAN_X = (min(GATE_IN, GATE_OUT) - 3.4, max(GATE_IN, GATE_OUT) + 4.4)
CAN_Y, CAN_Z, CAN_T = HALF + 2.6, 5.30, 0.72
def roof_z(y): return CAN_Z
ROOF_X = CAN_X


def canopy():
    x0, x1 = CAN_X; y0, y1 = -CAN_Y, CAN_Y; z0, z1 = CAN_Z, CAN_Z + CAN_T
    box('g_roof', (x0 + 0.05, y0 + 0.05, z1 - 0.06), (x1 - 0.05, y1 - 0.05, z1))
    wall_quad4('g_soffit', (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (0.0, 0.0, -1.0))
    # the edge: two bands, a slit of light between them
    for (a, b) in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
        w = (b[1] - a[1], a[0] - b[0]); l = math.hypot(*w); w = (w[0] / l, w[1] / l)
        off = lambda p, d: (p[0] + w[0] * d, p[1] + w[1] * d)
        wall_quad(NAVY, a, b, z0, z0 + 0.42, w); wall_quad(STEEL, a, b, z0 + 0.50, z1, w)
        wall_quad(LAMP, off(a, -0.04), off(b, -0.04), z0 + 0.42, z0 + 0.50, w)
    # ribs under it across the lanes, and a lit panel over the place where a car stands in every lane
    n = 14
    for i in range(1, n):
        y = y0 + (y1 - y0) * i / n
        box(STEEL, (x0 + 0.3, y - 0.05, z0 - 0.16), (x1 - 0.3, y + 0.05, z0))
    for s in (1.0, -1.0):
        for g in range(GATES):
            y = s * lane_y(g); xm = (GATE_IN + 2.6) if s > 0 else (GATE_OUT - 2.6)
            box(LAMP, (xm - 1.1, y - 0.16, z0 - 0.05), (xm + 1.1, y + 0.16, z0 - 0.02))
    for y in (lane_y(0) + 0.5 * PITCH, lane_y(2) + 0.5 * PITCH, -lane_y(0) - 0.5 * PITCH, -lane_y(2) - 0.5 * PITCH): LIGHTS.append((0.5 * (x0 + x1), y, z0 - 0.25))
    mid_y = 0.5 * (lane_y(1) + lane_y(2))
    for y in (0.0, mid_y, -mid_y, HALF + 1.25, -HALF - 1.25):
        for x in (x0 + 1.5, x1 - 1.5):
            cyl(CONC, (x, y, TOP), (x, y, z0), 0.21, 18, caps=False)
            cyl(YEL, (x, y, TOP + 0.55), (x, y, TOP + 0.75), 0.214, 18, caps=False); cyl(BLACK, (x, y, TOP + 0.75), (x, y, TOP + 0.95), 0.214, 18, caps=False)
            col((x - 0.21, y - 0.21, 0.0), (x + 0.21, y + 0.21, z0))
    col((x0, y0, z0), (x1, y1, z1))
    text(LIT, 'AIR BASE', 1.15, x1 - 0.7, 0.0, z1 + 0.10, True, 0.07)
    for y in (-3.2, -1.1, 1.1, 3.2): box(STEEL, (x1 - 0.78, y - 0.03, z1), (x1 - 0.70, y + 0.03, z1 + 0.14))
    SHELTER.append((x0, y0, x1, y1, z1))


def air_gates():
    I0 = SLAB_E + 4.6
    zc = island(I0 + 1.2, FAN_OUT_W + 0.6, -LANE0 + HALF_L, LANE0 - HALF_L)
    # (the point of the middle island: hatched concrete with a row of bollards)
    px0, px1 = FAN_OUT_W + 0.9, FAN_OUT_W + 8.4
    n, zp = 7, TOP + KERB + 0.04
    prof = [(px0 + (px1 - px0) * i / n, max(0.22, (LANE0 - HALF_L) * (1.0 - (i / n) ** 1.25) * 0.98)) for i in range(n + 1)]
    for (xa, wa), (xb, wb) in zip(prof, prof[1:]):
        for s in (1.0, -1.0): wall_quad('g_kerb', (xa, s * wa), (xb, s * wb), TOP - 0.02, zp, (0.0, s))
        up_quad(PAVE, (xa, -wa, zp), (xb, -wb, zp), (xb, wb, zp), (xa, wa, zp))
        col((xa, -wb, DEEP), (xb, wb, zp))
    wall_quad('g_kerb', (px0, -prof[0][1]), (px0, prof[0][1]), TOP - 0.02, zp, (-1.0, 0.0)); wall_quad('g_kerb', (px1, -prof[-1][1]), (px1, prof[-1][1]), TOP - 0.02, zp, (1.0, 0.0))
    for x in (px0 + 0.7, px0 + 2.4, px0 + 4.1, px0 + 5.8): bollard(x, 0.0, zp)
    for s in (1.0, -1.0):
        inward = s > 0.0
        gx, x1 = (GATE_IN, FAN_W) if inward else (GATE_OUT, FAN_OUT_W)
        for g in range(GATES):
            y = s * lane_y(g)
            yi = y - s * (HALF_L + 0.70)
            z = island(I0 + (1.2 if g == 1 else 0.4), x1 - 0.2, min(yi - 0.7, yi + 0.7), max(yi - 0.7, yi + 0.7)) if g else zc
            boom_post(gx, y - s * (HALF_L + HINGE), z, s)
            if g: bollard(x1 - 0.75 if not inward else x1 - 0.55, yi, z)
            if inward:
                # (the guard's window beside the driver's: a car stands with its nose at the boom, its scanner's legs 4.4 m back)
                yc = yi if g else 0.86 * s
                guard_booth(gx + 0.62, gx + 3.72, yc - 0.52, yc + 0.52, z, s, g + 1)
                arrow_sign(CAN_X[1] - 0.45, y, CAN_Z - 0.62, True, 'down')
            else:
                pillar(gx - 3.0, y - s * (HALF_L + 0.42), z, s, -s)
                arrow_sign(CAN_X[0] + 0.45, y, CAN_Z - 0.62, False, 'left' if g < 2 else 'right')
    # the last lane's far side: a rail along the footway, so that nobody walks past the booths
    for s in (1.0, -1.0):
        y = s * (half(GATE_IN) + 0.62)
        for x in range(int(SLAB_E) + 9, int(FENCE_X), 3):
            cyl(GALV, (x, y, 0.1), (x, y, TOP + KERB + 1.05), 0.03, 8)
        for h in (0.55, 1.05): cyl(GALV, (int(SLAB_E) + 9, y, TOP + KERB + h), (int(FENCE_X) - 2, y, TOP + KERB + h), 0.025, 8)
        lamp_mast(122.0, s * (half(122.0) + 1.9), s); lamp_mast(140.5, s * (half(140.5) + 1.9), s)
        barrier(133.0, 144.5, s * (HALF + 3.6), s)
    # the board beside the way in, and the flags on the other side
    bx, by = 137.5, HALF + 5.4
    rbox(CONC, (bx - 0.28, by - 3.0, DEEP), (bx + 0.28, by + 3.0, 0.55), 0.03)
    rbox(NAVY, (bx - 0.12, by - 2.8, 0.55), (bx + 0.12, by + 2.8, 2.35), 0.02)
    text(WHITE, 'AIR BASE', 0.62, bx + 0.125, by, 1.55, True, 0.012)
    text(WHITE, 'ALL VEHICLES ARE SCANNED', 0.215, bx + 0.125, by, 1.14, True, 0.008)
    text(WHITE, 'HAVE YOUR PASS READY', 0.215, bx + 0.125, by, 0.80, True, 0.008)
    col((bx - 0.28, by - 3.0, 0.0), (bx + 0.28, by + 3.0, 2.35))
    for k, c in enumerate(((NAVY, WHITE, NAVY), ('g_flag_g', WHITE, 'g_flag_g'), (YEL, NAVY, YEL))): flag(134.5 + 2.6 * k, -(HALF + 5.2), c)


# ================================================================== the bus station
# (engine/bus_station.h has the plan: a ring round a green, its bays and its platform on the outside)
IN_X, OUT_X, ASIDE, LOOP_Y, BAY0, BAY_PITCH = bus('kInX'), bus('kOutX'), bus('kAside'), bus('kLoopY'), bus('kBay0'), bus('kPitch')
W_LANE, INNER, P_EDGE, P_DEEP, PY0, PY1, FAR_DEEP, P_H, WALK_W, WALK_Y = bus('kLaneHalf'), bus('kInner'), bus('kPlatEdge'), bus('kPlatDeep'), bus('kPlatY0'), bus('kPlatY1'), bus('kFarDeep'), bus('kPlatH'), bus('kWalkW'), bus('kWalkY')
CX, R = 0.5 * (IN_X + OUT_X), 0.5 * (IN_X - OUT_X)
RO, RI = R + ASIDE + P_EDGE, R - INNER                # the ring's paving: from the green's kerb to the platform's edge
PX1 = CX - RO; PX0 = PX1 - P_DEEP                      # the platform along the fence
FX0 = CX + RO; FX1 = FX0 + FAR_DEEP                    # ... and the one opposite
PT = TOP + P_H
BAYS_Y = [BAY0 + BAY_PITCH * k for k in range(3)]
# the base's road beside it: its middle (X, Y, level over 66), from the road bake (vibe_roadbake --print, airfield/access)
ROAD = [(146.0, 0.0, 0.040), (149.0, -0.01, 0.040), (153.2, -0.04, 0.051), (157.9, -0.04, 0.103), (162.0, 0.0, 0.162), (165.2, 0.11, 0.215), (168.0, 0.27, 0.266), (170.8, 0.45, 0.319), (174.0, 0.60, 0.382), (177.7, 0.56, 0.456), (181.6, 0.40, 0.536), (185.7, 0.45, 0.617), (189.8, 1.06, 0.692), (193.2, 1.94, 0.752), (197.1, 2.91, 0.810)]
def road_at(x):
    for (xa, ya, za), (xb, yb, zb) in zip(ROAD, ROAD[1:]):
        if x <= xb: t = max(0.0, (x - xa) / (xb - xa)); return (ya + (yb - ya) * t, za + (zb - za) * t)
    return ROAD[-1][1:]
def edge_y(x): return road_at(x)[0] + ROAD_HALF
def yard_z(x, y):
    """The yard's level: its own, and over its first 13 m the road's edge's."""
    ye, zc = road_at(x)
    ye += ROAD_HALF
    return TOP + (zc - CAMBER * ROAD_HALF - TOP) * (1.0 - smooth((y - ye) / 13.0))


def yard():
    # stations along the ring from the way in to the way out: (the outer edge's point, the inner edge's point)
    def corner(d, r): return r - math.sqrt(max(0.0, r * r - (r - d) ** 2)) if d < r else 0.0
    ds = [0.0, 0.25, 0.6, 1.1, 1.8, 2.7, 3.8, 5.2, 6.6, 8.0, 9.4, 10.8, 12.2, 13.6, 15.0]
    S = []
    def leg(xm, side, r_out, r_in):
        """side: +1 the east leg (its outside is east), -1 the west one."""
        y0 = edge_y(xm); L = []
        for y in [y0 + d for d in ds] + [y0 + 15.0 + (LOOP_Y - y0 - 15.0) * i / 12.0 for i in range(1, 13)]:
            t = smooth((y - 14.0) / 6.5)
            o = xm + side * (W_LANE + (ASIDE + P_EDGE - W_LANE) * t + corner(y - y0, r_out)); i_ = xm - side * (W_LANE + (INNER - W_LANE) * t + corner(y - y0, r_in))
            L.append(((o, y), (i_, y)))
        return L
    S += leg(IN_X, 1.0, 11.0, 3.5)
    for i in range(1, 48):
        a = math.pi * i / 48.0
        S.append(((CX + RO * math.cos(a), LOOP_Y + RO * math.sin(a)), (CX + RI * math.cos(a), LOOP_Y + RI * math.sin(a))))
    S += leg(OUT_X, -1.0, 3.5, 5.0)[::-1]
    v3 = lambda q, dz=0.0: (q[0], q[1], yard_z(*q) + dz)
    mix = lambda p, q, t: (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
    for (o0, i0), (o1, i1) in zip(S, S[1:]):
        for n in range(4):
            t0, t1 = n / 4.0, (n + 1) / 4.0
            up_quad(ASPH, v3(mix(i0, o0, t0)), v3(mix(i1, o1, t0)), v3(mix(i1, o1, t1)), v3(mix(i0, o0, t1)))
        for (p, q, back, plat) in ((o0, o1, i0, True), (i0, i1, o0, False)):
            # the kerb: where the platform is it has its own
            if plat and min(p[1], q[1]) > PY0 - 0.2: continue
            l = math.hypot(q[0] - p[0], q[1] - p[1])
            if l < 0.02: continue
            nx, ny = (q[1] - p[1]) / l, -(q[0] - p[0]) / l
            if nx * (p[0] - back[0]) + ny * (p[1] - back[1]) < 0.0: nx, ny = -nx, -ny      # (away from the paving)
            mp, mq = (p[0] + nx * 0.28, p[1] + ny * 0.28), (q[0] + nx * 0.28, q[1] + ny * 0.28)
            zp, zq = yard_z(*p) + KERB, yard_z(*q) + KERB
            wall_quad4('g_kerb', (*p, zp - KERB - 0.03), (*q, zq - KERB - 0.03), (*q, zq), (*p, zp), (-nx, -ny, 0.0))
            up_quad('g_kerb', (*p, zp), (*q, zq), (*mq, zq), (*mp, zp))
            wall_quad4('g_kerb', (*mp, DEEP), (*mq, DEEP), (*mq, zq), (*mp, zp), (nx, ny, 0.0))
            lo = (min(p[0], q[0], mp[0], mq[0]), min(p[1], q[1], mp[1], mq[1]), DEEP); hi = (max(p[0], q[0], mp[0], mq[0]), max(p[1], q[1], mp[1], mq[1]), min(zp, zq))
            if hi[0] - lo[0] < 1.2 or hi[1] - lo[1] < 1.2: col(lo, hi)
    # its lap on to the road's asphalt: 3 cm under it, no slit
    for (o, i_) in (S[0], S[-1]):
        xa, xb = sorted((o[0], i_[0])); y = o[1]; n = 8
        for k in range(n):
            x0, x1 = xa + (xb - xa) * k / n, xa + (xb - xa) * (k + 1) / n
            up_quad(ASPH, (x0, y, yard_z(x0, y)), (x1, y, yard_z(x1, y)), (x1, min(y, edge_y(x1)) - 0.45, yard_z(x1, y) - 0.03), (x0, min(y, edge_y(x0)) - 0.45, yard_z(x0, y) - 0.03))
    # what is driven on, for the game: level tiles
    for xm, side in ((IN_X, 1.0), (OUT_X, -1.0)):
        y = edge_y(xm)
        while y < LOOP_Y - 0.01:
            b = min(y + (1.0 if y < 21.0 else 9.0), LOOP_Y); wide = y > 14.0
            z = yard_z(xm, 0.5 * (y + b)); x0, x1 = sorted((xm - side * W_LANE, xm + side * (ASIDE + P_EDGE if wide else W_LANE))); PADS.append((x0, y, x1, b, z, z)); y = b
    ring_strips(RI, RO, lambda x0, y0, x1, y1: PADS.append((x0, y0, x1, y1, TOP, TOP)), 1.0)
    ring_strips(RI - 0.4, RO + 0.2, lambda x0, y0, x1, y1: NOGRASS.append((x0, y0, x1, y1)), 1.0)
    NOGRASS.extend([(IN_X - W_LANE - 0.4, 6.0, FX0 + 0.3, LOOP_Y), (PX1 - 0.3, 6.0, OUT_X + W_LANE + 0.4, LOOP_Y), (IN_X - 6.0, 6.0, IN_X + 12.0, 10.5), (OUT_X - 5.0, 6.0, OUT_X + 8.0, 10.5)])


def ring_strips(ri, ro, put, step):
    """The half ring round (CX, LOOP_Y) between ri and ro, in strips `step` deep: put(x0, y0, x1, y1)."""
    y = 0.0
    while y < ro - 0.2:
        ym = y + 0.5 * step
        a = math.sqrt(max(0.0, ro * ro - ym * ym)); b = math.sqrt(max(0.0, ri * ri - ym * ym))
        for x0, x1 in (((CX - a, CX - b), (CX + b, CX + a)) if b > 0.3 else ((CX - a, CX + a),)): put(x0, LOOP_Y + y, x1, LOOP_Y + y + step)
        y += step


def slab(g, x0, y0, x1, y1, z, sides='NESW'):
    up_quad(g, (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z))
    for c, (a, b, w) in {'S': ((x0, y0), (x1, y0), (0, -1)), 'E': ((x1, y0), (x1, y1), (1, 0)), 'N': ((x1, y1), (x0, y1), (0, 1)), 'W': ((x0, y1), (x0, y0), (-1, 0))}.items():
        if c in sides: wall_quad(g, a, b, DEEP, z, w)


# ---- the platform: along the fence, round the north end, and along the coast road's bank
def bench(x, y0, y1, face):
    """A bench along Y whose sitters look along X (face +1: east)."""
    for k in range(4): rbox('g_wood', (x - 0.22 + 0.115 * k, y0, PT + 0.42), (x - 0.12 + 0.115 * k, y1, PT + 0.46), 0.008, 1)
    for y in (y0 + 0.25, y1 - 0.25): box(STEEL, (x - 0.20, y - 0.03, PT), (x + 0.20, y + 0.03, PT + 0.42))
    xb = x - face * 0.24
    for z in (0.62, 0.78): rbox('g_wood', (xb - 0.02, y0, PT + z), (xb + 0.02, y1, PT + z + 0.10), 0.006, 1)
    for y in (y0 + 0.25, y1 - 0.25): box(STEEL, (xb - 0.03, y - 0.025, PT + 0.40), (xb + 0.02, y + 0.025, PT + 0.90))
    col((x - 0.26, y0, 0.0), (x + 0.26, y1, PT + 0.5))


def bin_(x, y):
    cyl(STEEL, (x, y, PT), (x, y, PT + 0.86), 0.21, 16); cyl(BLACK, (x, y, PT + 0.86), (x, y, PT + 0.90), 0.225, 16); col((x - 0.21, y - 0.21, 0.0), (x + 0.21, y + 0.21, PT + 0.9))


# ---- THE STATION'S BOARDS (the owner, 2026-12-27: "make the schedule boards much more modern and nicer"): flat dark displays in a thin metal rim,
# one family from the departures to the plan of the line. What changes on them - times, bays, the clock - the game writes
# (vk_engine/places/bus_boards.cpp; its numbers for where a row and a column lie are these); a `mark board` in gate.col says where each face is.
CASE, RIM, FACE, HEAD, BAND, INK, DIM, C1, C2 = 'board_case', 'board_rim', 'board_face', 'board_head', 'board_band', 'board_ink', 'board_dim', 'board_c1', 'board_c2'
BOARDS = []
FONT, SMALL = {}, {}
for _l in open(os.path.join(_root, 'assets', 'signal', 'board.font'), encoding='ascii'):
    if _l[0] != '#':
        _v = _l.split(); _p = [float(q) for q in _v[3:]]; (FONT if _v[0] == 'glyph' else SMALL)[chr(int(_v[1]))] = (float(_v[2]), [(_p[i], _p[i + 1]) for i in range(0, len(_p), 2)])


class Screen:
    """A board's face: o its lower left corner as one sees it, f the way one looks to read it (X, Y)."""
    def __init__(s, o, f, w, h): s.o, s.f, s.r, s.w, s.h = o, f, (f[1], -f[0]), w, h
    def P(s, x, z, d=0.0): return (s.o[0] + s.r[0] * x - s.f[0] * d, s.o[1] + s.r[1] * x - s.f[1] * d, s.o[2] + z)
    def tri(s, g, a, b, c, d):
        q = [s.P(*p, d) for p in (a, b, c)]; m = (Vector(q[1]) - Vector(q[0])).cross(Vector(q[2]) - Vector(q[0]))
        tri(g, *(q if -(m.x * s.f[0] + m.y * s.f[1]) > 0.0 else q[::-1]))
    def rect(s, g, x0, z0, x1, z1, d=0.002): s.tri(g, (x0, z0), (x1, z0), (x1, z1), d); s.tri(g, (x0, z0), (x1, z1), (x0, z1), d)
    def poly(s, g, pts, d=0.002):
        for a, b in zip(pts[1:], pts[2:]): s.tri(g, pts[0], a, b, d)
    def pill(s, g, x0, z0, x1, z1, r, d=0.003, n=5):
        s.poly(g, [(cx + r * math.cos(TAU * (k + i / n) / 4), cz + r * math.sin(TAU * (k + i / n) / 4)) for k, (cx, cz) in enumerate(((x1 - r, z1 - r), (x0 + r, z1 - r), (x0 + r, z0 + r), (x1 - r, z0 + r))) for i in range(n + 1)], d)
    def dot(s, g, x, z, r, d=0.003, n=20): s.poly(g, [(x + r * math.cos(TAU * i / n), z + r * math.sin(TAU * i / n)) for i in range(n)], d)
    def text(s, g, body, x, z, cap, align=0.0, d=0.004):
        x -= align * cap * sum(FONT[c][0] for c in body)
        for c in body:
            a, t = (FONT if cap > 0.065 else SMALL)[c]
            for i in range(0, len(t), 3): s.tri(g, *[(x + cap * u, z + cap * v) for u, v in t[i:i + 3]], d)
            x += cap * a
    def line(s, g, pts, t, d=0.003):
        """A line through pts, t wide, its corners filled."""
        for (xa, za), (xb, zb) in zip(pts, pts[1:]):
            l = math.hypot(xb - xa, zb - za); u, v = -(zb - za) / l * t / 2, (xb - xa) / l * t / 2
            s.poly(g, [(xa + u, za + v), (xb + u, zb + v), (xb - u, zb - v), (xa - u, za - v)], d)
        for x, z in pts[1:-1]: s.dot(g, x, z, t / 2, d, 10)
    def badge(s, k, x, z, h): s.pill(C1 if k == 1 else C2, x, z, x + 1.75 * h, z + h, 0.28 * h); s.text(INK, 'C%d' % k, x + 0.875 * h, z + 0.27 * h, 0.50 * h, 0.5)
    def bus(s, g, x, z, h, ground):
        """A bus from the side, h high: body, windows and wheels cut out in the ground's finish."""
        w = 1.9 * h
        s.pill(g, x, z + 0.14 * h, x + w, z + h, 0.16 * h)
        for i in range(4): s.rect(ground, x + (0.14 + 0.43 * i) * h, z + 0.52 * h, x + (0.47 + 0.43 * i) * h, z + 0.84 * h, 0.004)
        for c in (0.45, 1.45): s.dot(ground, x + c * h, z + 0.15 * h, 0.21 * h, 0.004, 14); s.dot(g, x + c * h, z + 0.15 * h, 0.13 * h, 0.005, 12)
    def arrow(s, g, x, z, h, turn):
        """An arrow h high, its middle at (x, z): turn 0 up, 1 to the left, 2 down, 3 to the right."""
        c, q = math.cos(TAU * turn / 4), math.sin(TAU * turn / 4)
        for p in (((-0.075, -0.5), (0.075, -0.5), (0.075, 0.3), (-0.075, 0.3)), ((0.0, 0.5), (-0.40, 0.10), (-0.29, -0.01), (0.0, 0.28)), ((0.0, 0.5), (0.0, 0.28), (0.29, -0.01), (0.40, 0.10))):
            s.poly(g, [(x + h * (u * c - v * q), z + h * (u * q + v * c)) for u, v in p], 0.005)
    def live(s, name): p = s.P(0.0, 0.0, 0.005); BOARDS.append((p, math.atan2(s.f[0], s.f[1]), name))


def cased(x, y, z, w, h, along=(1.0, 0.0), t=0.09, faces=(1.0, -1.0)):
    """A flat case with its middle at (x, y), its foot at z, w wide along `along`: the faces it shows, each with a glowing dark ground."""
    a, b = along, (-along[1], along[0]); m = 0.025
    def ext(hw, ht, z0, z1): return ((x - abs(a[0]) * hw - abs(b[0]) * ht, y - abs(a[1]) * hw - abs(b[1]) * ht, z0), (x + abs(a[0]) * hw + abs(b[0]) * ht, y + abs(a[1]) * hw + abs(b[1]) * ht, z1))
    rbox(CASE, *ext(w / 2 + m, t / 2 - 0.004, z - m, z + h + m), 0.012); rbox(RIM, *ext(w / 2 + m + 0.008, t / 2 - 0.022, z - m - 0.008, z + h + m + 0.008), 0.006)
    out = []
    for s in faces:
        f = (b[0] * s, b[1] * s); r = (f[1], -f[0]); d = t / 2
        S = Screen((x - r[0] * w / 2 - f[0] * d, y - r[1] * w / 2 - f[1] * d, z), f, w, h); S.rect(FACE, 0.0, 0.0, w, h, 0.0); out.append(S)
    return out


DEP_W, DEP_H, ROW_TOP, ROW_H, PAD = 2.90, 1.22, 0.830, 0.148, 0.10       # (bus_boards.cpp: kW, kRowTop, kRowH, kPad)
def departures(x, y, z, top=None):
    """The next five buses, seen from the north and the south. top: the roof it hangs from (None: it stands on two posts)."""
    if top:
        for dx in (-1.05, 1.05): rbox(CASE, (x + dx - 0.05, y - 0.012, z + DEP_H), (x + dx + 0.05, y + 0.012, top(x + dx) + 0.03), 0.004)
    else:
        for dx in (-DEP_W / 2 - 0.09, DEP_W / 2 + 0.09): rbox(CASE, (x + dx - 0.05, y - 0.06, PT), (x + dx + 0.05, y + 0.06, z + DEP_H + 0.10), 0.01); col((x + dx - 0.05, y - 0.06, 0.0), (x + dx + 0.05, y + 0.06, z + DEP_H))
        for zz in (z + 0.25, z + DEP_H - 0.25): rbox(CASE, (x - DEP_W / 2 - 0.08, y - 0.02, zz - 0.02), (x + DEP_W / 2 + 0.08, y + 0.02, zz + 0.02), 0.004)
    for S in cased(x, y, z, DEP_W, DEP_H):
        S.rect(HEAD, 0.0, 0.94, DEP_W, DEP_H); S.bus(INK, PAD, 1.018, 0.125, HEAD); S.text(INK, 'Departures', PAD + 0.33, 1.035, 0.098)
        S.text(DIM, 'Coast Shuttle', DEP_W - 0.52, 1.049, 0.058, 1.0)
        for t, cx, al in (('Line', PAD, 0.0), ('Towards', 0.47, 0.0), ('Bay', 2.13, 0.5), ('Departs', DEP_W - PAD, 1.0)): S.text(DIM, t, cx, 0.866, 0.036, al)
        for k in range(0, 5, 2): S.rect(BAND, 0.0, ROW_TOP - ROW_H * (k + 1), DEP_W, ROW_TOP - ROW_H * k)
        S.live('departures')
    col((x - DEP_W / 2, y - 0.05, z), (x + DEP_W / 2, y + 0.05, z + DEP_H))


BAY_W, BAY_H = 1.90, 0.46
def bay_sign(x, y, no, top):
    """Hanging where a bus's door is: the bay's number, its line, and when the next one goes (that the game writes)."""
    z, k = 3.02, 1 if no < 4 else 2
    for dx in (-0.62, 0.62): rbox(CASE, (x + dx - 0.04, y - 0.010, z + BAY_H), (x + dx + 0.04, y + 0.010, top(x + dx) + 0.03), 0.004)
    for S in cased(x, y, z, BAY_W, BAY_H, t=0.08):
        S.rect(C1 if k == 1 else C2, 0.0, 0.0, BAY_H, BAY_H); S.text(INK, str(no), BAY_H / 2, 0.115, 0.235, 0.5)
        S.text(INK, 'Quarry, Kestrel Court' if k == 1 else 'Launch Site, Kestrel Court', BAY_H + 0.10, 0.285, 0.060 if k == 1 else 0.052); S.live('bay%d' % no)


STOPS = ('Airfield', 'Launch Site', 'Kestrel Court', 'Quarry')      # (the shuttle bus's places, the way C2 goes round: engine/bus_line.cpp)
def plan(S):
    """The plan of the line: round the coast and back, one colour a way; the stop it hangs at in a white field."""
    w, h = S.w, S.h
    S.rect(HEAD, 0.0, h - 0.20, w, h); S.bus(INK, 0.07, h - 0.148, 0.085, HEAD); S.text(INK, 'Coast Shuttle', 0.28, h - 0.128, 0.060)
    if w > 1.5: S.badge(1, w - 0.36, h - 0.135, 0.075); S.badge(2, w - 0.20, h - 0.135, 0.075)
    x, z1, z0, e, t = 0.33, h - 0.34, 0.24, 0.026, 0.026
    for g, o in ((C1, e), (C2, -e)):        # (two rounds, one in the other: down past the stops and back up at the left)
        l, r, a, b, q = 0.12 - o, x + o, z1 + 0.055 + o, z0 - 0.055 - o, 0.06 + max(o, 0.0)
        pts = []
        for cx, cz, k in ((r - q, a - q, 0), (l + q, a - q, 1), (l + q, b + q, 2), (r - q, b + q, 3)): pts += [(cx + q * math.cos(TAU * (k + i / 5) / 4), cz + q * math.sin(TAU * (k + i / 5) / 4)) for i in range(6)]
        S.line(g, pts + pts[:2], t)
        s = 1.0 if g == C1 else -1.0        # (which way it goes: arrowheads on the way back up)
        for zz in (0.40 * z0 + 0.60 * z1, 0.75 * z0 + 0.25 * z1): S.poly(FACE, [(l - 0.016, zz + s * 0.014), (l + 0.016, zz + s * 0.014), (l, zz - s * 0.020)], 0.005)
    for k, name in enumerate(STOPS):
        z = z1 - (z1 - z0) * k / 3.0
        S.pill(INK, x - e - 0.030, z - 0.026, x + e + 0.030, z + 0.026, 0.0259, 0.005); S.pill(FACE, x - e - 0.017, z - 0.013, x + e + 0.017, z + 0.013, 0.0129, 0.006)
        if k == 0:
            l = 0.058 * sum(FONT[c][0] for c in name); S.pill(DIM, x + 0.115, z - 0.052, x + 0.185 + l, z + 0.052, 0.022, 0.004); S.text(FACE, name, x + 0.15, z - 0.029, 0.058, d=0.006)
            S.text(DIM, 'You are here', x + 0.225 + l, z - 0.019, 0.038)
        else: S.text(INK, name, x + 0.15, z - 0.027, 0.054)
    S.rect(BAND, 0.0, 0.0, w, 0.115); S.text(DIM, 'All round the coast, day and night', 0.07, 0.040, 0.034)
def framed_plan(x, y, f, w):
    """... in its case on a wall: (x, y) the middle of its face, f the way one looks at it."""
    b = 0.05
    for S in cased(x + f[0] * b, y + f[1] * b, PT + 0.80, w, 1.18, (abs(f[1]), abs(f[0])), 0.10, (f[1] or -f[0],)): plan(S)


def edge_strip(x, w, y0, y1):
    """A platform's edge at x, the bays on its side w: granite, a yellow line, a strip of ribbed tiles behind it."""
    a, b = sorted((x, x - w * 0.32)); up_quad('g_kerb', (a, y0, PT), (b, y0, PT), (b, y1, PT), (a, y1, PT))
    wall_quad('g_kerb', (x, y0), (x, y1), TOP - 0.03, PT, (w, 0.0))
    for y, s in ((y0, -1.0), (y1, 1.0)): wall_quad('g_kerb', (a, y), (b, y), DEEP, PT, (0.0, s))
    a, b = sorted((x - w * 0.46, x - w * 0.36)); box(YEL, (a, y0 + 0.1, PT), (b, y1 - 0.1, PT + 0.004))
    a, b = sorted((x - w * 0.86, x - w * 0.56)); y = y0 + 0.3
    while y < y1 - 0.5: box(WHITE, (a, y, PT), (b, y + 0.05, PT + 0.006)); y += 0.11


def platform():
    slab(PAVE, PX0, PY0, PX1 - 0.32, PY1, PT, 'NSW'); edge_strip(PX1, 1.0, PY0, PY1)
    col((PX0, PY0, DEEP), (PX1, PY1, PT)); PADS.append((PX0, PY0, PX1, PY1, PT, PT)); NOGRASS.append((PX0 - 0.4, PY0 - 0.4, PX1, PY1 + 0.4))
    # the roof: a long shallow gull wing on a row of steel trees, timber under it, a line of light along either edge
    RX0, RX1, RY0, RY1 = PX0 + 0.5, PX1 - 0.75, PY0 + 1.0, PY1 - 1.0
    XC = PX1 - 6.6                                  # (the columns)
    prof = [(RX0, 4.35), (XC - 0.5, 3.72), (XC + 0.5, 3.72), (RX1, 4.55)]
    th = 0.16
    under = lambda x: 3.72 + max(0.0, x - XC - 0.5) * 0.83 / (RX1 - XC - 0.5)
    n = 4                                           # (in four lengths, a joint of light between them: a 48 m roof in one piece looks like a plank)
    for q in range(n):
        y0, y1 = RY0 + (RY1 - RY0) * q / n + (0.10 if q else 0.0), RY0 + (RY1 - RY0) * (q + 1) / n - (0.10 if q + 1 < n else 0.0)
        for (xa, za), (xb, zb) in zip(prof, prof[1:]):
            wall_quad4('g_wood', (xa, y0, za), (xb, y0, zb), (xb, y1, zb), (xa, y1, za), (0.0, 0.0, -1.0))
            up_quad('g_roof', (xa, y0, za + th), (xb, y0, zb + th), (xb, y1, zb + th), (xa, y1, za + th))
            for y, w in ((y0, -1.0), (y1, 1.0)): wall_quad4(STEEL, (xa, y, za), (xb, y, zb), (xb, y, zb + th), (xa, y, za + th), (0.0, w, 0.0))
            if q: wall_quad4('o_glass', (xa, y0 - 0.2, za + th), (xb, y0 - 0.2, zb + th), (xb, y0, zb + th), (xa, y0, za + th), (0.0, 0.0, 1.0))
        for x, z, w in ((RX0, 4.35, -1.0), (RX1, 4.55, 1.0)): wall_quad(STEEL, (x, y0), (x, y1), z - 0.02, z + th + 0.03, (w, 0.0))
        for x, z in ((RX1 - 0.5, under(RX1 - 0.5)), (RX0 + 0.5, 4.35 - 0.5 * 0.63 / (XC - 0.5 - RX0))): box(LAMP, (x - 0.05, y0 + 0.4, z - 0.035), (x + 0.05, y1 - 0.4, z - 0.02))
    trees = [WALK_Y + s * (4.0 + 6.4 * k) for s in (-1.0, 1.0) for k in range(6)]
    trees = sorted(y for y in trees if RY0 + 0.6 < y < RY1 - 0.6)      # (none before the way on through the fence)
    for k, y in enumerate(trees):
        cyl(STEEL, (XC, y, PT), (XC, y, 3.0), 0.12, 16, caps=False); cyl(YEL, (XC, y, PT + 0.02), (XC, y, PT + 0.10), 0.125, 16, caps=False)
        for dx, z in ((-2.9, 4.05), (-1.2, 3.84), (1.2, 3.84), (3.6, 4.16)): (cyl(STEEL, (XC, y, 2.92), (XC + dx, y, z + 0.03), 0.045, 10, caps=False), rbox(STEEL, (XC + dx - 0.13, y - 0.09, z - 0.025), (XC + dx + 0.09, y + 0.09, z + 0.02), 0.01, 1))
        col((XC - 0.12, y - 0.12, 0.0), (XC + 0.12, y + 0.12, 3.7)); LIGHTS.append((XC + 2.4, y, 3.7))
    col((RX0, RY0, 3.72), (RX1, RY1, 4.75)); SHELTER.append((RX0, RY0, RX1, RY1, 4.65))
    # two waiting halls, one either side of the way on: glass on three sides, open to the platform, benches along the back, the plan of the line
    hx0, hx1, hz = PX0 + 0.75, PX0 + 3.15, 2.75
    for hy0, hy1 in ((24.2, 34.2), (46.0, 58.0)):
        n = int(round((hy1 - hy0) / 2.0))
        for k in range(n + 1):
            y = hy0 + (hy1 - hy0) * k / n; dy = (hy1 - hy0) / n
            box(STEEL, (hx0 - 0.03, y - 0.03, PT), (hx0 + 0.03, y + 0.03, hz))
            if k < n: quad2('o_glass', (hx0, y + 0.03, PT + 0.10), (hx0, y + dy - 0.03, PT + 0.10), (hx0, y + dy - 0.03, hz - 0.06), (hx0, y + 0.03, hz - 0.06))
            if k in (0, n): box(STEEL, (hx1 - 0.03, y - 0.03, PT), (hx1 + 0.03, y + 0.03, hz)); quad2('o_glass', (hx0 + 0.03, y, PT + 0.10), (hx1 - 0.03, y, PT + 0.10), (hx1 - 0.03, y, hz - 0.06), (hx0 + 0.03, y, hz - 0.06)); col((hx0, y - 0.05, 0.0), (hx1, y + 0.05, hz))
        rbox('g_roof', (hx0 - 0.15, hy0 - 0.15, hz), (hx1 + 0.25, hy1 + 0.15, hz + 0.10), 0.03); box(LAMP, (hx0 + 1.2, hy0 + 0.5, hz - 0.02), (hx0 + 1.3, hy1 - 0.5, hz - 0.005))
        col((hx0 - 0.05, hy0, 0.0), (hx0 + 0.05, hy1, hz)); LIGHTS.append((hx0 + 1.3, 0.5 * (hy0 + hy1), hz - 0.3))
        bench(hx0 + 0.55, hy0 + 0.6, hy0 + 4.4, 1.0); bench(hx0 + 0.55, hy1 - 4.4, hy1 - 0.6, 1.0)
        framed_plan(0.5 * (hx0 + hx1) + 0.22, hy1 - 0.16, (0.0, 1.0), 1.36)
    for a, b in zip(trees, trees[1:]):              # (benches between the trees, their backs to the halls; none in the gap before the way on)
        if b - a < 7.0: bench(XC + 0.55, 0.5 * (a + b) - 1.3, 0.5 * (a + b) + 1.3, 1.0)
    for k, y in enumerate(BAYS_Y): bay_sign(PX1 - 1.75, y + 5.2, k + 1, under)
    # departures: a board either side of the way from the gate
    for y in (WALK_Y - 3.6, WALK_Y + 3.6): departures(PX1 - 3.72, y, 2.56, under)
    # two ticket machines beside the way on, bins, racks for bicycles at the south end
    for ty in (WALK_Y - 4.9, WALK_Y + 4.9):
        tx = PX0 + 1.0
        rbox(STEEL, (tx - 0.32, ty - 0.45, PT), (tx + 0.28, ty + 0.45, PT + 1.72), 0.03); box('screen', (tx + 0.281, ty - 0.24, PT + 1.05), (tx + 0.288, ty + 0.24, PT + 1.42)); box(YEL, (tx + 0.28, ty - 0.45, PT + 1.56), (tx + 0.29, ty + 0.45, PT + 1.70)); box(BLACK, (tx + 0.28, ty - 0.22, PT + 0.72), (tx + 0.29, ty + 0.22, PT + 0.86))
        col((tx - 0.32, ty - 0.45, 0.0), (tx + 0.29, ty + 0.45, PT + 1.72))
    for by in (trees[1] - 0.9, trees[-2] + 0.9): bin_(XC, by)
    for k in range(6):
        x = PX0 + 1.0 + 0.75 * k; y0, y1 = PY0 + 0.7, PY0 + 1.45
        cyl(GALV, (x, y0, PT), (x, y0, PT + 0.75), 0.022, 8, caps=False); cyl(GALV, (x, y1, PT), (x, y1, PT + 0.75), 0.022, 8, caps=False); cyl(GALV, (x, y0 - 0.02, PT + 0.75), (x, y1 + 0.02, PT + 0.75), 0.022, 8)
    col((PX0 + 0.9, PY0 + 0.7, 0.0), (PX0 + 4.85, PY0 + 1.45, PT + 0.75))
    rail([(PX0 + 5.6, PY0 + 0.12), (PX1 - 0.6, PY0 + 0.12)], PT)


def rail(P, z, h=1.05):
    """A handrail along the points P (X, Y[, its foot's level])."""
    P = [(p[0], p[1], p[2] if len(p) > 2 else z) for p in P]
    for a, b in zip(P, P[1:]):
        l = math.hypot(b[0] - a[0], b[1] - a[1]); n = max(1, int(round(l / 1.8)))
        for i in range(n + 1):
            t = i / n; q = tuple(a[j] + (b[j] - a[j]) * t for j in range(3)); cyl(GALV, q, (q[0], q[1], q[2] + h), 0.024, 8, caps=False)
        for u in (0.52, 1.0): cyl(GALV, (a[0], a[1], a[2] + h * u), (b[0], b[1], b[2] + h * u), 0.024, 8, caps=False)
        if min(abs(b[0] - a[0]), abs(b[1] - a[1])) < 1.3: col((min(a[0], b[0]) - 0.03, min(a[1], b[1]) - 0.03, min(a[2], b[2])), (max(a[0], b[0]) + 0.03, max(a[1], b[1]) + 0.03, max(a[2], b[2]) + h))


# THE COAST ROAD'S BANK comes down into the station's corner (its shelf is laid over the place's terrace: engine/highway.cpp), and a wall holds
# it. How high the land stands behind that wall is not worked out here a second time but asked of who knows: this script writes the points
# (air_gate_bank.ask), `vibe_roadbake --at` gives the ground there, and its answer is kept beside the script (air_gate_bank.txt):
#   blender -b --python tools/airfield/make_air_gate.py; vibe_roadbake --at tools/airfield/air_gate_bank.ask > tools/airfield/air_gate_bank.txt; and once more
WALL_T, LEDGE = 0.36, 2.0             # the wall's thickness; the paved ledge behind it, under which the ground goes down (airfield_gate.places: sink)
def back_line():
    """The back of the far platform and of the walk round the north end; the first `n` points are the wall's."""
    B = [(FX1, y) for y in (PY0, 28.0, 36.0, 44.0, 52.0, 58.0)]
    for i in range(1, 7): t = i / 6.0; B.append((FX1 - (FAR_DEEP - WALK_W) * smooth(t), 58.0 + (LOOP_Y - 58.0) * t))
    return B + [(CX + (RO + WALK_W) * math.cos(math.pi * i / ARC_N), LOOP_Y + (RO + WALK_W) * math.sin(math.pi * i / ARC_N)) for i in range(1, ARC_N + 1)]
ARC_N, WALL_N = 48, 6 + 6 + 27


def outward(W, i):
    a, b = W[max(0, i - 1)], W[min(len(W) - 1, i + 1)]; l = math.hypot(b[0] - a[0], b[1] - a[1])
    return ((b[1] - a[1]) / l, -(b[0] - a[0]) / l)


def bank():
    """The land's level (over 66) behind each of the wall's points, where the ledge ends."""
    W = back_line()[:WALL_N]; here = os.path.dirname(os.path.abspath(__file__)); ask = []
    for i, q in enumerate(W): n = outward(W, i); ask.append((1320.0 + q[0] + n[0] * (WALL_T + LEDGE + 0.05), -430.0 - q[1] - n[1] * (WALL_T + LEDGE + 0.05)))
    with open(os.path.join(here, 'air_gate_bank.ask'), 'w', newline='\n') as f: f.write(''.join('%.3f %.3f\n' % q for q in ask))
    got = []
    try:
        for ln in open(os.path.join(here, 'air_gate_bank.txt')):
            w = ln.split()
            if len(w) >= 4: got.append([float(v) for v in w[:4]])
    except (OSError, ValueError): got = []
    if len(got) != len(ask) or any(abs(g[0] - q[0]) + abs(g[1] - q[1]) > 0.01 for g, q in zip(got, ask)):
        print('AIR GATE: air_gate_bank.txt is not of these points - ask vibe_roadbake --at and run this again'); return [0.8] * len(ask)
    return [g[3] - 66.0 for g in got]


def curved(g, a, b, za, zb, na, nb, sa, sb):
    """A length of the wall's face from DEEP to za, zb: normals of the bend, texture by the metre along it."""
    V = lambda q, z, n, u: (Vector((q[0], q[1], z)), Vector((n[0], n[1], 0.0)).normalized(), (u, z))
    A, B, C, D = V(a, DEEP, na, sa), V(b, DEEP, nb, sb), V(b, zb, nb, sb), V(a, za, na, sa)
    f = (B[0] - A[0]).cross(C[0] - A[0])
    G.setdefault(g, []).extend([A, B, C, A, C, D] if f.x * na[0] + f.y * na[1] > 0.0 else [A, C, B, A, D, C])


def far_side():
    """The platform opposite, the walk round the north end, and the wall behind them."""
    N = ARC_N; rb = RO + WALK_W; B = back_line()
    arc = lambda r, i: (CX + r * math.cos(math.pi * i / N), LOOP_Y + r * math.sin(math.pi * i / N))
    front = [(FX0, p[1]) for p in B[:12]] + [arc(RO, i) for i in range(1, N + 1)]
    front.append((PX1, PY1)); B.append((PX1 - WALK_W, PY1))
    k_edge = 0.32
    for i in range(len(B) - 1):
        f0, f1, b0, b1 = front[i], front[i + 1], B[i], B[i + 1]
        inn = lambda f, b: (f[0] + (b[0] - f[0]) * k_edge / math.hypot(b[0] - f[0], b[1] - f[1]), f[1] + (b[1] - f[1]) * k_edge / math.hypot(b[0] - f[0], b[1] - f[1]))
        e0, e1 = inn(f0, b0), inn(f1, b1)
        up_quad(PAVE, (*e0, PT), (*e1, PT), (*b1, PT), (*b0, PT))
        if f0[1] >= LOOP_Y - 0.01 or f1[1] > LOOP_Y - 0.01:      # (the granite round the bend; along the bays: edge_strip)
            up_quad('g_kerb', (*f0, PT), (*f1, PT), (*e1, PT), (*e0, PT))
            m = (0.5 * (f0[0] + f1[0]), 0.5 * (f0[1] + f1[1])); wall_quad('g_kerb', f0, f1, TOP - 0.03, PT, (m[0] - 0.5 * (b0[0] + b1[0]), m[1] - 0.5 * (b0[1] + b1[1])))
        wall_quad(PAVE, b0, b1, DEEP, PT, (0.5 * (b0[0] + b1[0]) - 0.5 * (f0[0] + f1[0]), 0.5 * (b0[1] + b1[1]) - 0.5 * (f0[1] + f1[1])))
    edge_strip(FX0, -1.0, PY0, LOOP_Y)
    wall_quad(PAVE, (FX0, PY0), (FX1, PY0), DEEP, PT, (0.0, -1.0))
    col((FX0, PY0, DEEP), (FX1, LOOP_Y, PT)); PADS.append((FX0, PY0, FX1, LOOP_Y, PT, PT))
    ring_strips(RO, rb, lambda x0, y0, x1, y1: (PADS.append((x0, y0, x1, y1, PT, PT)), col((x0, y0, DEEP), (x1, y1, PT))), 0.5)
    ring_strips(RO, rb + WALL_T + LEDGE, lambda x0, y0, x1, y1: NOGRASS.append((x0, y0, x1, y1)), 1.0)
    NOGRASS.append((FX0, PY0 - 0.3, FX1 + WALL_T + LEDGE, LOOP_Y))
    # the wall: board-marked concrete, a coping, a rail on it where the bank stands high; behind it a sloping ledge of setts up to the grass
    T = WALL_T; W = back_line()[:WALL_N]; land = bank()
    out = lambda i: outward(W, i)
    tops = [max(PT + 0.62, h - 0.30) for h in land]
    run = [0.0]
    for a, b in zip(W, W[1:]): run.append(run[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    for i in range(len(W) - 1):
        a, b, na, nb, za, zb = W[i], W[i + 1], out(i), out(i + 1), tops[i], tops[i + 1]
        oa, ob = (a[0] + na[0] * T, a[1] + na[1] * T), (b[0] + nb[0] * T, b[1] + nb[1] * T)
        curved('g_board', a, b, za, zb, (-na[0], -na[1]), (-nb[0], -nb[1]), run[i], run[i + 1]); curved('g_board', oa, ob, za, zb, na, nb, run[i], run[i + 1])
        ca, cb, da, db = [(q[0] + n[0] * o, q[1] + n[1] * o) for q, n, o in ((a, na, -0.05), (b, nb, -0.05), (a, na, T + 0.05), (b, nb, T + 0.05))]
        up_quad(CONC, (*ca, za + 0.08), (*cb, zb + 0.08), (*db, zb + 0.08), (*da, za + 0.08))
        for (q, r, w) in ((ca, cb, (-na[0], -na[1], 0.0)), (da, db, (na[0], na[1], 0.0))): wall_quad4(CONC, (*q, za), (*r, zb), (*r, zb + 0.08), (*q, za + 0.08), w)
        wall_quad4(CONC, (*ca, za), (*cb, zb), (*db, zb), (*da, za), (0.0, 0.0, -1.0))
        ea, eb = (a[0] + na[0] * (T + LEDGE), a[1] + na[1] * (T + LEDGE)), (b[0] + nb[0] * (T + LEDGE), b[1] + nb[1] * (T + LEDGE))
        la_, lb_ = min(za - 0.04, land[i] + 0.05), min(zb - 0.04, land[i + 1] + 0.05)
        up_quad(PAVE, (*oa, la_), (*ob, lb_), (*eb, land[i + 1] + 0.05), (*ea, land[i] + 0.05))
        wall_quad4('g_kerb', (*ea, land[i] - 0.45), (*eb, land[i + 1] - 0.45), (*eb, land[i + 1] + 0.05), (*ea, land[i] + 0.05), (na[0], na[1], 0.0))
        # (a line of light under the coping)
        la, lb = (a[0] - na[0] * 0.012, a[1] - na[1] * 0.012), (b[0] - nb[0] * 0.012, b[1] - nb[1] * 0.012)
        if i > 0: wall_quad4(LAMP, (*la, za - 0.10), (*lb, zb - 0.10), (*lb, zb - 0.045), (*la, za - 0.045), (-na[0], -na[1], 0.0))
        n = max(1, int(math.ceil(min(abs(oa[0] - ob[0]), abs(oa[1] - ob[1])) / 0.9)))
        for q in range(n):
            t0, t1 = q / n, (q + 1) / n; L = [(p[0] + (r[0] - p[0]) * t, p[1] + (r[1] - p[1]) * t) for p, r in ((a, b), (oa, ob)) for t in (t0, t1)]
            col((min(p[0] for p in L), min(p[1] for p in L), DEEP), (max(p[0] for p in L), max(p[1] for p in L), min(za, zb) + 0.08))
        if i % 9 == 4: LIGHTS.append((a[0] - na[0] * 0.9, a[1] - na[1] * 0.9, za - 0.1))
    for k, w in ((0, (0.0, -1.0)), (len(W) - 1, (-out(len(W) - 1)[1], out(len(W) - 1)[0]))):      # (its two ends, and the ledge's)
        p, q, z = W[k], out(k), tops[k]; zl = min(z - 0.04, land[k] + 0.05)
        wall_quad4('g_kerb', (p[0] + q[0] * T, p[1] + q[1] * T, DEEP), (p[0] + q[0] * (T + LEDGE), p[1] + q[1] * (T + LEDGE), DEEP), (p[0] + q[0] * (T + LEDGE), p[1] + q[1] * (T + LEDGE), land[k] + 0.05), (p[0] + q[0] * T, p[1] + q[1] * T, zl), (w[0], w[1], 0.0))
        wall_quad('g_board', p, (p[0] + q[0] * T, p[1] + q[1] * T), DEEP, z + 0.08, w)
    high = [i for i in range(len(W)) if tops[i] > PT + 1.0]
    if high: rail([(W[i][0] + out(i)[0] * 0.5 * T, W[i][1] + out(i)[1] * 0.5 * T, tops[i] + 0.08) for i in range(high[0], high[-1] + 1)], 0.0, 0.95)
    # beyond the wall's end the walk has a rail and a hedge
    tail = [arc(rb - 0.12, i) for i in range(WALL_N - 12, N + 1, 3)]
    rail(tail, PT)
    # the roof opposite: one long wing out from a row of columns by the wall, rising to the bays; timber under it, a line of light at its edge
    XC, XE, RY0, RY1 = FX1 - 0.75, FX0 + 0.75, PY0 + 1.0, LOOP_Y - 6.0
    prof = [(FX1 - 0.15, 3.30), (XC, 3.36), (XE, 4.40)]; th = 0.16
    under = lambda x: 3.36 + (XC - x) * 1.04 / (XC - XE)
    n = 3
    for q in range(n):
        y0, y1 = RY0 + (RY1 - RY0) * q / n + (0.10 if q else 0.0), RY0 + (RY1 - RY0) * (q + 1) / n - (0.10 if q + 1 < n else 0.0)
        for (xa, za), (xb, zb) in zip(prof, prof[1:]):
            wall_quad4('g_wood', (xa, y0, za), (xb, y0, zb), (xb, y1, zb), (xa, y1, za), (0.0, 0.0, -1.0))
            up_quad('g_roof', (xa, y0, za + th), (xb, y0, zb + th), (xb, y1, zb + th), (xa, y1, za + th))
            for y, w in ((y0, -1.0), (y1, 1.0)): wall_quad4(STEEL, (xa, y, za), (xb, y, zb), (xb, y, zb + th), (xa, y, za + th), (0.0, w, 0.0))
            if q: wall_quad4('o_glass', (xa, y0 - 0.2, za + th), (xb, y0 - 0.2, zb + th), (xb, y0, zb + th), (xa, y0, za + th), (0.0, 0.0, 1.0))
        for (x, z), w in ((prof[0], 1.0), (prof[-1], -1.0)): wall_quad(STEEL, (x, y0), (x, y1), z - 0.02, z + th + 0.03, (w, 0.0))
        box(LAMP, (XE + 0.45, y0 + 0.4, under(XE + 0.5) - 0.035), (XE + 0.55, y1 - 0.4, under(XE + 0.5) - 0.02))
    y = RY0 + 1.6; posts = []
    while y < RY1 - 0.8:
        cyl(STEEL, (XC, y, PT), (XC, y, 3.36), 0.11, 16, caps=False); cyl(YEL, (XC, y, PT + 0.02), (XC, y, PT + 0.10), 0.115, 16, caps=False)
        cyl(STEEL, (XC, y, 2.55), (XC - 2.6, y, under(XC - 2.6)), 0.05, 10, caps=False)
        col((XC - 0.11, y - 0.11, 0.0), (XC + 0.11, y + 0.11, 3.36)); posts.append(y); LIGHTS.append((XC - 1.9, y, 3.55)); y += 6.0
    col((XE, RY0, 3.45), (FX1 - 0.15, RY1, 4.62)); SHELTER.append((XE, RY0, FX1 - 0.15, RY1, 4.5))
    for k, (a, b) in enumerate(zip(posts, posts[1:])):
        ym = 0.5 * (a + b)
        if k % 2 == 0: bench(XC + 0.05, ym - 1.5, ym + 1.5, -1.0)
        elif k == 3:
            framed_plan(FX1 - 0.12, ym, (1.0, 0.0), 1.90)
        else: bin_(XC, ym)
    for k, y in enumerate(reversed(BAYS_Y)): bay_sign(FX0 + 1.75, y - 5.2, k + 4, under)
    # and which way out: a sign over the walk's beginning, seen from the platform
    x, y = FX0 + 1.5, LOOP_Y + 0.4
    for dx in (-1.2, 1.2): cyl(STEEL, (x + dx, y, PT), (x + dx, y, 3.30), 0.045, 10, caps=False); col((x + dx - 0.05, y - 0.05, 0.0), (x + dx + 0.05, y + 0.05, 3.2))
    A, B = cased(x, y, 2.66, 2.30, 0.50, t=0.12)
    A.arrow(INK, 0.30, 0.25, 0.30, 1); A.text(INK, 'Airbase gate', 0.62, 0.175, 0.150)
    B.rect(C2, 0.0, 0.0, 0.50, 0.50); B.bus(INK, 0.10, 0.155, 0.16, C2); B.text(INK, 'Bays 4 - 6', 0.66, 0.175, 0.150)
    # the next buses, for who comes round the bend: on posts of its own beyond the roof
    departures(FX0 + 2.45, LOOP_Y - 4.2, PT + 1.20)


def text_ns(g, body, size, x, y, z, north, depth=0.02):
    """Upright letters that look north or south."""
    cu = bpy.data.curves.new('t', 'FONT')
    cu.body = body; cu.size = size; cu.extrude = depth; cu.align_x = 'CENTER'; cu.resolution_u = 3
    ob = bpy.data.objects.new('t', cu); bpy.context.scene.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get())); me.calc_loop_triangles()
    s = -1.0 if north else 1.0
    for t in me.loop_triangles: tri(g, *[(x + s * me.vertices[i].co.x, y - s * me.vertices[i].co.z, z + me.vertices[i].co.y) for i in t.vertices])
    bpy.data.objects.remove(ob)


def way_on():
    """The way on into the base: a path from the platform's north end through the fence, a portal and a guard's booth in it."""
    y0, y1 = WALK_Y - 1.5, WALK_Y + 1.5
    # (level with the forecourt at its far end, up to the platform's at this one: a ramp of 1 in 14 behind the frames)
    XR = FENCE_X + 0.4
    slab(PAVE, 119.6, y0, XR, y1, TOP + 0.01, 'NSW')
    up_quad(PAVE, (XR, y0, TOP + 0.01), (PX0, y0, PT), (PX0, y1, PT), (XR, y1, TOP + 0.01))
    for y, w in ((y0, -1.0), (y1, 1.0)): wall_quad4(PAVE, (XR, y, DEEP), (PX0, y, DEEP), (PX0, y, PT), (XR, y, TOP + 0.01), (0.0, w, 0.0))
    PADS.append((119.6, y0, XR, y1, TOP + 0.01, TOP + 0.01))
    n = 6
    for k in range(n):
        xa, xb = XR + (PX0 - XR) * k / n, XR + (PX0 - XR) * (k + 1) / n; z = TOP + 0.01 + (PT - TOP - 0.01) * (k + 0.5) / n
        PADS.append((xa, y0, xb, y1, z, z))
    NOGRASS.append((119.0, y0 - 0.3, PX0, y1 + 0.3))
    # the portal: two walk-through frames on the fence's line, a roof over them
    x = FENCE_X
    for yc in (WALK_Y - 0.72, WALK_Y + 0.72):
        for s in (-1.0, 1.0): rbox('g_scan', (x - 0.32, yc + s * 0.50 - 0.09, TOP), (x + 0.32, yc + s * 0.50 + 0.09, 2.22), 0.03); col((x - 0.32, yc + s * 0.50 - 0.09, 0.0), (x + 0.32, yc + s * 0.50 + 0.09, 2.22))
        rbox('g_scan', (x - 0.32, yc - 0.59, 2.22), (x + 0.32, yc + 0.59, 2.46), 0.03)
        box('g_sig_g', (x + 0.322, yc - 0.22, 2.31), (x + 0.328, yc + 0.22, 2.36))
    rbox('g_roof', (x - 2.2, y0 - 0.5, 2.95), (x + 2.2, y1 + 2.7, 3.11), 0.03); box(LAMP, (x - 1.6, WALK_Y - 0.05, 2.93), (x + 1.6, WALK_Y + 0.05, 2.945)); LIGHTS.append((x, WALK_Y, 2.7))
    for px, py in ((x - 1.9, y0 - 0.25), (x + 1.9, y0 - 0.25), (x - 1.9, y1 + 2.45), (x + 1.9, y1 + 2.45)): box(STEEL, (px - 0.06, py - 0.06, DEEP), (px + 0.06, py + 0.06, 2.95)); col((px - 0.06, py - 0.06, 0.0), (px + 0.06, py + 0.06, 2.95))
    col((x - 2.2, y0 - 0.5, 2.95), (x + 2.2, y1 + 2.7, 3.11)); SHELTER.append((x - 2.2, y0 - 0.5, x + 2.2, y1 + 2.7, 3.11))
    slab(CONC, x - 1.7, y1 + 0.25, x + 1.7, y1 + 2.3, TOP + 0.08); col((x - 1.7, y1 + 0.25, DEEP), (x + 1.7, y1 + 2.3, TOP + 0.08))
    guard_booth(x - 1.45, x + 1.45, y1 + 0.45, y1 + 1.95, TOP + 0.08, -1.0, 0)
    for s, yy in ((-1.0, y0), (1.0, y1)):      # (a rail along the path before it)
        cyl(GALV, (x + 0.9, yy - s * 0.1, 0.0), (x + 0.9, yy - s * 0.1, TOP + 1.0), 0.028, 8); cyl(GALV, (PX0 - 0.1, yy - s * 0.1, 0.0), (PX0 - 0.1, yy - s * 0.1, TOP + 1.0), 0.028, 8); cyl(GALV, (x + 0.9, yy - s * 0.1, TOP + 1.0), (PX0 - 0.1, yy - s * 0.1, TOP + 1.0), 0.028, 8)
    S, = cased(x + 2.12, WALK_Y, 3.16, 2.90, 0.46, (0.0, 1.0), 0.09, (1.0,))
    S.rect(HEAD, 0.0, 0.0, 2.90, 0.46); S.arrow(INK, 0.34, 0.23, 0.28, 0); S.text(INK, 'Pass control', 0.66, 0.155, 0.150)


def green():
    """The green in the middle: a strip of setts inside the kerb, trees, a clock on a pole."""
    x0, x1 = CX - RI + 0.28, CX + RI - 0.28
    y0, w = 21.6, 1.1
    z = TOP + KERB
    # (down to the road it narrows: lawn between the two ways' kerbs)
    up_quad(PAVE, (x0, y0, z), (x0 + w, y0, z), (x0 + w, LOOP_Y, z), (x0, LOOP_Y, z)); up_quad(PAVE, (x1 - w, y0, z), (x1, y0, z), (x1, LOOP_Y, z), (x1 - w, LOOP_Y, z))
    up_quad(PAVE, (x0 + w, y0, z), (x1 - w, y0, z), (x1 - w, y0 + w, z), (x0 + w, y0 + w, z)); wall_quad(PAVE, (x0, y0), (x1, y0), DEEP, z, (0.0, -1.0))
    ro, n = RI - 0.28, 32
    for i in range(n):
        a, b = math.pi * i / n, math.pi * (i + 1) / n
        P = lambda r, t: (CX + r * math.cos(t), LOOP_Y + r * math.sin(t), z)
        up_quad(PAVE, P(ro, a), P(ro, b), P(ro - w, b), P(ro - w, a))
    col((x0, y0, DEEP), (x0 + w, LOOP_Y, z)); col((x1 - w, y0, DEEP), (x1, LOOP_Y, z)); col((x0 + w, y0, DEEP), (x1 - w, y0 + w, z))
    NOGRASS.append((x0, y0, x1, y0 + w))
    for x, y, h in ((155.0, 27.0, 5.6), (161.6, 30.5, 6.2), (155.2, 51.0, 6.4), (161.8, 55.0, 5.8), (155.4, 63.0, 6.0), (160.4, 71.0, 6.3)): GREEN.append('plant tree %.3f %.3f %.3f %.2f out' % (x, 0.12, -y, h))
    x, y = CX, 41.0
    rbox(CONC, (x - 0.55, y - 0.55, -0.3), (x + 0.55, y + 0.55, 0.62), 0.05); cyl(STEEL, (x, y, 0.62), (x, y, 5.0), 0.085, 14)
    col((x - 0.55, y - 0.55, 0.0), (x + 0.55, y + 0.55, 0.62)); col((x - 0.1, y - 0.1, 0.6), (x + 0.1, y + 0.1, 5.0))
    rbox(BLACK, (x - 0.46, y - 0.46, 5.0), (x + 0.46, y + 0.46, 5.92), 0.06)
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        t = (-dy, dx); f = 0.462
        def D(u, v, o=0.0): return (x + dx * (f + o) + t[0] * u, y + dy * (f + o) + t[1] * u, 5.46 + v)
        cyl('clock', D(0, 0), D(0, 0, 0.006), 0.37, 28)
        for k in range(12):
            a = TAU * k / 12; c, s = math.cos(a), math.sin(a); q = 0.014 if k % 3 else 0.022
            P = [(0.29 * s - q * c, 0.29 * c + q * s), (0.29 * s + q * c, 0.29 * c - q * s), (0.345 * s + q * c, 0.345 * c - q * s), (0.345 * s - q * c, 0.345 * c + q * s)]
            quad2(BLACK, *[D(u, v, 0.009) for u, v in P])
        BOARDS.append((D(0, 0, 0.012), math.atan2(-dx, -dy), 'clock'))      # (its hands: the game's)
    # the station's name between the two ways, seen from the road; lamps in the green and round the bend
    bx, by = CX, 15.6
    rbox(CONC, (bx - 2.3, by - 0.24, DEEP), (bx + 2.3, by + 0.24, 0.50), 0.03); rbox(NAVY, (bx - 2.2, by - 0.09, 0.50), (bx + 2.2, by + 0.09, 1.75), 0.02)
    for f in (1.0, -1.0):
        S = Screen((bx - f * 2.2, by - f * 0.092, 0.50), (0.0, f), 4.4, 1.25)
        S.rect(C1, 0.0, 0.0, 2.2, 0.07); S.rect(C2, 2.2, 0.0, 4.4, 0.07); S.bus(LIT, 0.28, 0.42, 0.42, NAVY); S.text(LIT, 'Bus station', 1.36, 0.47, 0.335)
    col((bx - 2.3, by - 0.24, 0.0), (bx + 2.3, by + 0.24, 1.75))
    def lamp(x, y, arms):
        cyl(STEEL, (x, y, -0.3), (x, y, 7.4), 0.07, 12); col((x - 0.1, y - 0.1, 0.0), (x + 0.1, y + 0.1, 7.4))
        for sx, sy in arms:
            box(STEEL, (min(x, x + sx * 1.6) - 0.05, min(y, y + sy * 1.6) - 0.05, 7.30), (max(x, x + sx * 1.6) + 0.05, max(y, y + sy * 1.6) + 0.05, 7.37))
            lx, ly = x + sx * 1.15, y + sy * 1.15; box(LAMP, (lx - (0.45 if sx else 0.07), ly - (0.45 if sy else 0.07), 7.275), (lx + (0.45 if sx else 0.07), ly + (0.45 if sy else 0.07), 7.30)); LIGHTS.append((lx, ly, 7.1))
    for y in (24.0, 47.0, 67.5): lamp(CX, y, ((1, 0), (-1, 0)))
    lamp(CX + 1.5, LOOP_Y + RO + WALK_W + 0.6, ((0, -1),)); lamp(PX1 - WALK_W - 0.6, PY1 + 4.0, ((1, 0),))


def painted():
    """The yard's paint (engine/paint.h): which lanes are the buses', the bays with their numbers, the passing lane, the way out's line."""
    P = lambda x, y, z=None: (x, (yard_z(x, y) if z is None else z), -y)
    N, S, E = 0.0, math.pi, 0.5 * math.pi
    p_text(P(IN_X, 12.0), N, 2.0, 'yellow', 'BUS'); p_text(P(IN_X, 15.0), N, 2.0, 'yellow', 'ONLY')
    p_arrow(P(IN_X, 34.0), N, 'ahead', 3.6, 'white'); p_arrow(P(IN_X, 58.0), N, 'ahead', 3.6, 'white')
    p_arrow(P(OUT_X, 60.0), S, 'ahead', 3.6, 'white'); p_arrow(P(OUT_X, 36.0), S, 'ahead', 3.6, 'white')
    for side in (-1.0, 1.0):
        xm = (OUT_X if side < 0 else IN_X) + side * ASIDE      # (the middle of a bus in its bay)
        e, l = xm + side * (P_EDGE - 0.12), xm - side * (0.5 * ASIDE - 0.02)
        for k, y in enumerate(BAYS_Y):
            y0, y1 = y - 5.4, y + 5.4
            p_line(P(l, y0), P(l, y1), 0.12, 'yellow', dash=(1.0, 0.6))
            for yy in (y0, y1): p_line(P(e, yy), P(l, yy), 0.12, 'yellow')
            no = k + 1 if side < 0 else 6 - k; yaw = S if side < 0 else N
            p_text(P(xm, y - side * 3.4), yaw, 1.6, 'yellow', str(no)); p_text(P(xm, y + side * 0.6), yaw, 1.5, 'yellow', 'BUS')
        # nobody stands between two bays: that is where they swing in and out
        for a, b in zip(BAYS_Y, BAYS_Y[1:]): p_hatch([P(e, a + 5.9), P(l, a + 5.9), P(l, b - 5.9), P(e, b - 5.9)], 0.12, 1.1, 45.0 * side, 'yellow')
    ye = edge_y(OUT_X)
    p_line(P(OUT_X - 2.3, ye + 1.0), P(OUT_X + 2.9, ye + 1.0), 0.40, 'white', dash=(0.6, 0.35)); p_arrow(P(OUT_X, ye + 6.5), S, 'left', 3.2, 'white')


paving(); air_gates(); canopy()
yard(); platform(); far_side(); way_on(); green(); painted()
n = write('gate.mesh')
with open(os.path.join(OUT, 'gate.col'), 'w', newline='\n') as f:
    f.write('# gate.mesh: solids, lamps, paving - game space (x east, y up, z south) from (1320, 66, -430). Written by tools/airfield/make_air_gate.py.\n')
    for lo, hi in COL: f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' % (lo[0], lo[2], -hi[1], hi[0], hi[2], -lo[1]))
    for p in LIGHTS: f.write('light %.3f %.3f %.3f\n' % (p[0], p[2], -p[1]))
    for (x0, y0, x1, y1, h0, h1) in PADS: f.write('pad %.3f %.3f %.3f %.3f %.3f %.3f\n' % (x0, -y1, x1, -y0, h0, h1))
    for (x0, y0, x1, y1, t) in SHELTER: f.write('shelter %.3f %.3f %.3f %.3f %.3f 5\n' % (x0, -y1, x1, -y0, t))
    for g in GREEN: f.write(g + '\n')
    for (x, y, z), yaw, name in BOARDS: f.write('mark board %.3f %.3f %.3f %.4f %s\n' % (x, z, -y, yaw, name))
    f.write('nograss %.3f %.3f %.3f %.3f\n' % (SLAB_E, -(OPEN + 3.4), PLAZA_E + 1.0, OPEN + 3.4))
    for (x0, y0, x1, y1) in NOGRASS: f.write('nograss %.3f %.3f %.3f %.3f\n' % (x0, -y1, x1, -y0))
paint_write(os.path.join(OUT, 'gate.paint'), 7307, "the bus station's markings, in the place's frame (as gate.col). Written by tools/airfield/make_air_gate.py.\n(the gates' lanes and the junction's: src/engine/gate_paint.h)")
to_blend('airfield_gate')
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'gate.blend'))
print('AIR GATE', n, 'triangles', {g: len(v) // 3 for g, v in sorted(G.items(), key=lambda kv: -len(kv[1]))}, 'solids', len(COL), 'pads', len(PADS), 'lights', len(LIGHTS))

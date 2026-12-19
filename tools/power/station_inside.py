# THE POWER STATION'S INSIDES (2026-12-19, the owner: "much more high detailed ... buildings, interiors"): the turbine
# hall you can walk into (the turbine-generator set on its pedestal, the overhead crane, columns and roof trusses,
# gratings, handrails, pipes with valves and hand-wheels, cable trays, floor markings, safety signs, high-bay lamps)
# and the electrical annex along its west side (a corridor, the change room with lockers, the switchgear room, the
# MAIN CONTROL ROOM with its panel walls, mimic diagrams, operator desks and the shift supervisor's desk, the battery
# room). exec'd by make_station.py after power_lib.py: everything lives in its globals.
#
# THE RULES (docs/systems/places.md "The power station's insides"):
# - Every group made here is in a zone whose name starts with `i` (ih_* the hall, ia_* the annex): make_station.py
#   writes those to station_in.mesh, a stream of its own read only within 160 m of the hall's box and not from the air
#   (place.pkg `stream inside .. below 60 from hall`, `detail inside ..`). The shell's OPENINGS (doors through the
#   walls) are in the main model - from outside you see into a dark doorway until the inside is in.
# - The shells are NOT solid boxes any more: wall colliders with gaps at the doorways (hall_colliders / annex_colliders),
#   the annex's upper floor a solid block over the ceiling, the plant on the floor solid where you would walk into it.
# - The lamps are `lightin` lines (by day and night, `roomlights 60 90`): the engine lights from the nearest few; the
#   panels' and screens' own light is emissive material (`glow .. day`), so the rooms read lit without grain.
# - Script space: X east, Y north, Z up (power_lib.py). Signs use power_lib's stroke font (A-Z 0-9 - . /).

HALL = (-45.0, -35.0, -5.0, 125.0, 30.0)          # x0 y0 x1 y1 eaves (make_station.py turbine_hall)
ANNEX = (-57.0, -29.0, -45.0, 119.0, 11.0)        # the electrical annex
ANNEX_CEIL = 3.6                                  # its ground floor's ceiling; above: solid
HALL_DOOR_S = (-16.0, 1.6, 2.5)                   # the hall's south personnel door: x, width, height
HALL_DOOR_W = (50.0, 2.0, 2.5)                    # hall <-> annex corridor: y, width, height
ANNEX_DOOR = (-23.0, 1.4, 2.4)                    # the annex's west door into the change room: y, width, height
CORR_X = -47.4                                    # the corridor's west wall (the corridor: CORR_X .. -45)
# the annex's rooms along y (y0, y1, name, door y on the corridor)
ROOMS = [(-29.0, -6.0, 'change', -10.0), (-6.0, 30.0, 'switch', 0.0), (30.0, 70.0, 'control', 40.0), (70.0, 95.0, 'battery', 80.0), (95.0, 119.0, 'break', 99.0)]
UP_Y = 103.8                                     # (round 3) the upper lobby: y UP_Y .. the north wall, over 3.6 m; the stair in the corridor y STAIR_Y0 .. UP_STAIR_TOP
STAIR_Y0, UP_STAIR_TOP, UP_CEIL = 103.8, 113.9, 6.8
WALL_T = 0.3


# ------------------------------------------------------------------ walls with holes
def wall_holes(g, a, b, z0, z1, holes=(), show=0):
    """One face from a to b (the face looks to the RIGHT of a -> b), z0..z1, with rectangular holes
    [(s0, s1, h0, h1)] in metres along the wall from a. No triangles inside a hole."""
    (xa, ya), (xb, yb) = a, b
    L = math.hypot(xb - xa, yb - ya); ux, uy = (xb - xa) / L, (yb - ya) / L
    P = lambda s, z: (xa + ux * s, ya + uy * s, z)
    def q(s0, s1, h0, h1):
        if s1 - s0 > 1e-3 and h1 - h0 > 1e-3: quad(g, P(s0, h0), P(s1, h0), P(s1, h1), P(s0, h1), None, show)
    s = 0.0
    for (s0, s1, h0, h1) in sorted(holes):
        q(s, s0, z0, z1); q(s0, s1, z0, max(z0, h0)); q(s0, s1, min(z1, h1), z1); s = s1
    q(s, L, z0, z1)


def wall_in(g, a, b, z0, z1, holes=(), show=0):
    """The same face seen from the other side (holes measured from a as before)."""
    L = math.hypot(b[0] - a[0], b[1] - a[1])
    wall_holes(g, b, a, z0, z1, [(L - s1, L - s0, h0, h1) for (s0, s1, h0, h1) in holes], show)


def col_wall(a, b, z0, z1, gaps=(), t=WALL_T):
    """Colliders of an axis-aligned wall a -> b, t thick, with gaps [(s0, s1)] (full height: doorways)."""
    (xa, ya), (xb, yb) = a, b
    L = math.hypot(xb - xa, yb - ya); ux, uy = (xb - xa) / L, (yb - ya) / L
    s = 0.0
    for (s0, s1) in sorted(gaps) + [(L, L)]:
        if s0 - s > 0.05:
            p0 = (xa + ux * s, ya + uy * s); p1 = (xa + ux * s0, ya + uy * s0)
            collide((min(p0[0], p1[0]) - t / 2, min(p0[1], p1[1]) - t / 2, z0), (max(p0[0], p1[0]) + t / 2, max(p0[1], p1[1]) + t / 2, z1))
        s = s1


def shell_faces(g, x0, y0, x1, y1, z0, z1, holes_at, top=False, show=0):
    """The outside of a box's four walls (no floor), with holes. holes_at: [(side, centre, w, h0, h1)], side 's' 'e' 'n'
    'w', centre in world x (s / n) or y (e / w). Each face looks out (the loop runs counter-clockwise from above)."""
    sides = {'s': ((x0, y0), (x1, y0)), 'e': ((x1, y0), (x1, y1)), 'n': ((x1, y1), (x0, y1)), 'w': ((x0, y1), (x0, y0))}
    for k, (a, b) in sides.items():
        hs = []
        for (sd, c, w, h0, h1) in holes_at:
            if sd != k: continue
            s = (c - a[0]) if k == 's' else (a[0] - c) if k == 'n' else (c - a[1]) if k == 'e' else (a[1] - c)
            hs.append((s - w / 2, s + w / 2, h0, h1))
        wall_holes(g, a, b, z0, z1, hs, show)
    if top: quad(g, (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), None, show)


def doorway(x, y, face, w, h, g_frame='p_galv', show=200):
    """An open doorway's frame (jambs and head, 0.6 deep through the wall) and a lamp over it outside."""
    fx, fy = face; rx, ry = -fy, fx
    for side in (-1, 1):
        cx, cy = x + rx * side * (w / 2 + 0.05), y + ry * side * (w / 2 + 0.05)
        box(g_frame, (cx - 0.05 - abs(fx) * 0.3, cy - 0.05 - abs(fy) * 0.3, TOP), (cx + 0.05 + abs(fx) * 0.3, cy + 0.05 + abs(fy) * 0.3, TOP + h), show=show)
    box(g_frame, (x - abs(rx) * (w / 2 + 0.1) - abs(fx) * 0.3, y - abs(ry) * (w / 2 + 0.1) - abs(fy) * 0.3, TOP + h),
        (x + abs(rx) * (w / 2 + 0.1) + abs(fx) * 0.3, y + abs(ry) * (w / 2 + 0.1) + abs(fy) * 0.3, TOP + h + 0.1), bottom=True, show=show)


def sign(board, ink, s, c, face, h, w=None, show=80):
    """A sign board on a wall at c (its middle), facing `face` (fx, fy), letters h high."""
    fx, fy = face
    if w is None: w = len(s) * h * 0.9 + h * 1.2
    cx, cy, cz = c
    o = (cx + fx * 0.03, cy + fy * 0.03)
    Rt = Vector((-fy, fx, 0.0))          # the board's right, seen from in front of it
    A = Vector((o[0], o[1], cz)) - Rt * (w / 2); B = Vector((o[0], o[1], cz)) + Rt * (w / 2)
    hh = h * 1.0
    quad(board, A - Vector((0, 0, hh)), B - Vector((0, 0, hh)), B + Vector((0, 0, hh)), A + Vector((0, 0, hh)), None, show)
    text(ink, s, (cx + fx * 0.045, cy + fy * 0.045, cz - h * 0.5), tuple(Rt), (0, 0, 1), h, show=show, weight=0.15, out=(fx, fy, 0))


def handwheel(c, axis, r=0.35, g='p_paint_r', show=80):
    """A valve's hand-wheel: a rim of 10 bars and three spokes, in the plane normal to `axis`."""
    c = Vector(c); ax, u, v = frame(axis)
    pts = [c + (u * math.cos(TAU * i / 10) + v * math.sin(TAU * i / 10)) * r for i in range(10)]
    for i in range(10): beam(g, pts[i], pts[(i + 1) % 10], 0.045, show=show, ends=False)
    for k in range(3):
        a = TAU * k / 3
        beam(g, c, c + (u * math.cos(a) + v * math.sin(a)) * r, 0.03, show=show, ends=False)


def valve(c, pipe_axis, r_pipe, wheel_up=(0, 0, 1), g='p_paint_g', show=80):
    """A gate valve on a pipe: the body (a fat short cylinder with flanges), the bonnet, the stem, the hand-wheel."""
    c = Vector(c); pa = Vector(pipe_axis).normalized(); up = Vector(wheel_up).normalized()
    cyl(g, c - pa * r_pipe * 1.3, c + pa * r_pipe * 1.3, r_pipe * 1.5, 10, show=show)
    for s in (-1, 1): cyl('p_steel', c + pa * s * r_pipe * 1.3, c + pa * s * r_pipe * 1.6, r_pipe * 1.75, 12, show=show)
    cyl(g, c, c + up * (r_pipe * 2.6 + 0.2), r_pipe * 0.7, 8, show=show)
    cyl('p_galv', c + up * (r_pipe * 2.6 + 0.2), c + up * (r_pipe * 3.6 + 0.5), 0.03, 6, show=show)
    handwheel(c + up * (r_pipe * 2.6 + 0.35), up, max(0.18, r_pipe * 1.3), 'p_paint_r', show)


def rail(p0, p1, h=1.1, g='p_paint_y', post=1.5, show=80):
    """A handrail: top rail, knee rail, toe board, posts every `post` metres."""
    p0, p1 = Vector(p0), Vector(p1); L = (p1 - p0).length
    n = max(1, int(L / post))
    for z in (h, h * 0.5): beam(g, p0 + Vector((0, 0, z)), p1 + Vector((0, 0, z)), 0.045, show=show, ends=False)
    beam(g, p0 + Vector((0, 0, 0.06)), p1 + Vector((0, 0, 0.06)), 0.01, 0.12, show=show, ends=False)
    for i in range(n + 1):
        p = p0 + (p1 - p0) * (i / n)
        beam(g, p, p + Vector((0, 0, h)), 0.05, show=show)


def stripes(x0, y0, x1, y1, z, along_x=True, w=0.5, show=80):
    """Yellow / black hazard stripes on the floor (45 degrees)."""
    L = (x1 - x0) if along_x else (y1 - y0); d = (y1 - y0) if along_x else (x1 - x0)
    n = int(L / w)
    for i in range(n):
        g = 'p_paint_y' if i % 2 == 0 else 'p_paint_k'
        s0, s1 = i * w, (i + 1) * w
        if along_x: quad(g, (x0 + s0, y0, z), (x0 + s1, y0, z), (x0 + s1 + d * 0.0, y1, z), (x0 + s0, y1, z), None, show)
        else: quad(g, (x0, y0 + s0, z), (x1, y0 + s0, z), (x1, y0 + s1, z), (x0, y0 + s1, z), None, show)


# ================================================================== the turbine hall
def hall_inside():
    x0, y0, x1, y1, h = HALL
    zone('ih_shell')
    wi = 0.25                                      # the inner skin stands this far inside the cladding
    X0, X1, Y0, Y1 = x0 + wi, x1 - wi, y0 + wi, y1 - wi
    # the long walls: their window openings (make_station.py: 16 bays, a window in the middle 72 % of each, 9 .. 24 m)
    n = 16; bay = (y1 - y0 - 8.0) / n
    win = [(4.0 + i * bay + bay * 0.14 - wi, 4.0 + i * bay + bay * 0.86 - wi, 9.0, 24.0) for i in range(n)]
    door_w = [(HALL_DOOR_W[0] - HALL_DOOR_W[1] / 2 - Y0, HALL_DOOR_W[0] + HALL_DOOR_W[1] / 2 - Y0, TOP, TOP + HALL_DOOR_W[2])]
    # (a face looks to the right of a -> b: an inner skin runs clockwise seen from above)
    wall_holes('p_clad_i', (X0, Y0), (X0, Y1), 0.0, h, win + door_w)             # west, looks east
    wall_in('p_clad_i', (X1, Y0), (X1, Y1), 0.0, h, win)                         # east, looks west
    xm = (x0 + x1) / 2
    ds = [(HALL_DOOR_S[0] - HALL_DOOR_S[1] / 2 - X0, HALL_DOOR_S[0] + HALL_DOOR_S[1] / 2 - X0, TOP, TOP + HALL_DOOR_S[2]),
          (xm - 5.0 - X0, xm + 5.0 - X0, TOP, 10.0)]                   # (the rotor door: its leaf is drawn from inside below)
    wall_in('p_clad_i', (X0, Y0), (X1, Y0), 0.0, h, ds)                          # south, looks north
    wall_holes('p_clad_i', (X0, Y1), (X1, Y1), 0.0, h)                           # north, looks south
    # the rotor door's leaf, seen from inside (a ribbed steel roller door)
    quad('p_paint_g', (xm + 5.0, Y0 + 0.05, TOP), (xm - 5.0, Y0 + 0.05, TOP), (xm - 5.0, Y0 + 0.05, 10.0), (xm + 5.0, Y0 + 0.05, 10.0))
    for k in range(12): beam('p_steel', (xm - 5.0, Y0 + 0.09, 0.8 + k * 0.8), (xm + 5.0, Y0 + 0.09, 0.8 + k * 0.8), 0.05, show=80)
    # a painted dado on the walls (washable, dark grey-green to 2.4 m)
    wall_holes('p_dado', (X0 + 0.01, Y0), (X0 + 0.01, Y1), 0.0, 2.4, [(s0, s1, 0.0, 9.0) for (s0, s1, _, _) in door_w])
    wall_holes('p_dado', (X1 - 0.01, Y1), (X1 - 0.01, Y0), 0.0, 2.4)
    wall_holes('p_dado', (X0, Y1 - 0.01), (X1, Y1 - 0.01), 0.0, 2.4)
    # the ceiling under the roof (a lining, both slopes), the floor
    quad('p_roof_i', (x1 + 0.0, Y0, h - 0.05), (xm, Y0, h + 2.35), (xm, Y1, h + 2.35), (x1, Y1, h - 0.05))
    quad('p_roof_i', (xm, Y0, h + 2.35), (x0, Y0, h - 0.05), (x0, Y1, h - 0.05), (xm, Y1, h + 2.35))
    rect('p_floor', X0, Y0, X1, Y1, TOP + 0.04)
    # the floor's markings: walkways along both long walls and round the pedestal (yellow edge lines), hazard stripes at the rotor door
    for (xa, xb) in ((X0 + 1.2, X0 + 1.32), (X0 + 3.2, X0 + 3.32), (X1 - 3.32, X1 - 3.2), (X1 - 1.32, X1 - 1.2)):
        rect('p_paint_y', xa, Y0 + 0.5, xb, Y1 - 0.5, TOP + 0.05, 80)
    for (xa, xb) in ((-35.2, -35.0), (-15.0, -14.8)): rect('p_paint_y', xa, -4.0, xb, 100.0, TOP + 0.05, 80)
    for (ya, yb) in ((-4.0, -3.8), (99.8, 100.0)): rect('p_paint_y', -35.2, ya, -14.8, yb, TOP + 0.05, 80)
    stripes(xm - 5.5, Y0 + 0.3, xm + 5.5, Y0 + 2.6, TOP + 0.05, True, 0.6)
    stripes(-41.0, 104.0, -36.0, 120.0, TOP + 0.05, False, 0.6)                    # the laydown area
    rect('p_paint_w', -41.0, 103.9, -36.0, 104.0, TOP + 0.052, 80)
    # drains: grated channels across the floor
    for yy in (-8.0, 30.0, 64.0, 108.0):
        rect('p_grate', X0 + 4.0, yy - 0.15, -36.0, yy + 0.15, TOP + 0.045, 80); rect('p_grate', -14.0, yy - 0.15, X1 - 4.0, yy + 0.15, TOP + 0.045, 80)

    # THE FRAME: steel columns along both walls (the window piers), the crane's runway girders on brackets, roof trusses
    zone('ih_frame')
    cols_y = [y0 + 4.0 + i * bay for i in range(n + 1)]
    for yy in cols_y:
        for (xx, s) in ((X0 + 0.35, 1), (X1 - 0.35, -1)):
            box('p_steel_b', (xx - 0.3, yy - 0.2, 0.0), (xx + 0.3, yy + 0.2, h - 0.5))        # an H column (as a box)
            box('p_conc', (xx - 0.45, yy - 0.35, 0.0), (xx + 0.45, yy + 0.35, 0.35), show=200)  # its plinth
            box('p_steel_b', (xx - 0.3 if s > 0 else xx - 0.9, yy - 0.25, 21.6), (xx + 0.9 if s > 0 else xx + 0.3, yy + 0.25, 22.2), show=200)   # the bracket
            collide((xx - 0.45, yy - 0.35, 0.0), (xx + 0.45, yy + 0.35, 6.0))
            for zb in (0.9, 1.2): pass
    for (xx, s) in ((X0 + 1.0, 1), (X1 - 1.0, -1)):
        box('p_steel_b', (xx - 0.35, Y0, 22.2), (xx + 0.35, Y1, 23.6))                  # the runway girder
        box('p_steel', (xx - 0.05, Y0, 23.6), (xx + 0.05, Y1, 23.75), show=200)         # the rail
    for yy in cols_y[::2]:                                                            # roof trusses: bottom chord, rafters, struts
        a, b = (x0 + 0.3, yy, h - 1.2), (x1 - 0.3, yy, h - 1.2)
        beam('p_steel_b', a, b, 0.25, 0.35)
        beam('p_steel_b', (x0 + 0.3, yy, h - 0.3), (xm, yy, h + 2.0), 0.25, 0.35); beam('p_steel_b', (xm, yy, h + 2.0), (x1 - 0.3, yy, h - 0.3), 0.25, 0.35)
        for k in range(1, 8):
            xx = x0 + (x1 - x0) * k / 8
            ztop = h - 0.3 + 2.3 * (1.0 - abs(xx - xm) / (xm - x0))
            angle_bar('p_steel_b', (xx, yy, h - 1.05), (xx + (2.5 if xx < xm else -2.5), yy, ztop - 0.1), 0.18, 200)
    # the side rails between the columns and a cable tray along each wall at 5 m, another at 7.5 m
    for (xx, s) in ((X0, 1), (X1, -1)):
        for zt in (5.0, 7.5):
            box('p_galv', (xx + s * 0.4 - 0.02, Y0 + 1.0, zt), (xx + s * 1.0 + 0.02, Y1 - 1.0, zt + 0.02), bottom=True, show=200)
            for e in (0.4, 1.0): box('p_galv', (xx + s * e - 0.02, Y0 + 1.0, zt), (xx + s * e + 0.02, Y1 - 1.0, zt + 0.12), show=200)
            for k in range(6): box('p_cable', (xx + s * (0.45 + k * 0.09) - 0.03, Y0 + 1.0, zt + 0.02), (xx + s * (0.45 + k * 0.09) + 0.03, Y1 - 1.0, zt + 0.08), top=True, show=80)

    # THE OVERHEAD CRANE: two box girders across the span, end carriages on the rails, the crab with its hoist, the hook
    zone('ih_crane')
    yc = 61.0
    for dy in (-1.6, 1.6):
        box('p_paint_y', (X0 + 0.6, yc + dy - 0.5, 24.0), (X1 - 0.6, yc + dy + 0.5, 26.2), bottom=True)
        for k in range(14): box('p_paint_y', (X0 + 2.0 + k * 2.6, yc + dy - 0.52, 24.05), (X0 + 2.1 + k * 2.6, yc + dy + 0.52, 26.15), show=80)   # stiffeners
    for (xx, s) in ((X0 + 1.0, 1), (X1 - 1.0, -1)):
        box('p_paint_y', (xx - 0.5, yc - 3.4, 23.8), (xx + 0.5, yc + 3.4, 25.0), bottom=True)
        for dy in (-2.8, 2.8): cyl('p_paint_k', (xx - 0.4, yc + dy, 23.9), (xx + 0.4, yc + dy, 23.9), 0.35, 10, show=80)
        stripes(xx - 0.51, yc - 3.4, xx - 0.51, yc + 3.4, 0, False) if False else None
    for dy in (-3.41, 3.41):                                                           # the yellow / black ends
        for k in range(6):
            g = 'p_paint_k' if k % 2 else 'p_paint_y'
            quad(g, (X0 + 0.5 + k * 0.17, yc + dy, 23.8), (X0 + 0.67 + k * 0.17, yc + dy, 23.8), (X0 + 0.67 + k * 0.17, yc + dy, 25.0), (X0 + 0.5 + k * 0.17, yc + dy, 25.0), None, 80) if dy < 0 else None
    xc = -25.0
    box('p_paint_y', (xc - 2.2, yc - 2.6, 26.2), (xc + 2.2, yc + 2.6, 27.6), bottom=True)                # the crab
    cyl('p_paint_g', (xc - 1.8, yc, 27.0), (xc + 1.8, yc, 27.0), 0.7, 14)                               # the hoist drum
    box('p_paint_g', (xc + 1.0, yc - 2.2, 27.6), (xc + 2.0, yc - 0.8, 28.4))                             # the motor
    for dx in (-0.4, 0.4):
        for dy in (-0.3, 0.3): cyl('p_steel', (xc + dx, yc + dy, 26.2), (xc + dx * 0.4, yc + dy * 0.4, 14.5), 0.02, 4)      # the ropes
    box('p_paint_y', (xc - 0.6, yc - 0.45, 13.6), (xc + 0.6, yc + 0.45, 14.6), bottom=True)              # the hook block
    for k in range(6):
        a0, a1 = math.pi * (k / 6), math.pi * ((k + 1) / 6)
        beam('p_steel', (xc + 0.35 * math.cos(a0 + math.pi), yc, 12.9 + 0.35 * math.sin(a0 + math.pi)), (xc + 0.35 * math.cos(a1 + math.pi), yc, 12.9 + 0.35 * math.sin(a1 + math.pi)), 0.12)
    beam('p_steel', (xc + 0.35, yc, 12.9), (xc + 0.0, yc, 13.6), 0.14)
    sign('p_paint_y', 'p_paint_k', 'SWL 250 T', (X0 + 6.0, yc - 2.13, 25.1), (0, -1), 0.5, show=200)
    sign('p_paint_y', 'p_paint_k', 'SWL 250 T', (X1 - 6.0, yc + 2.13, 25.1), (0, 1), 0.5, show=200)

    # THE TURBINE-GENERATOR SET on its pedestal (a low table here: walkable round, its deck 1.4 m up, steps at both ends)
    zone('ih_tg')
    px0, px1, py0, py1, pz = -33.0, -17.0, -2.0, 98.0, 1.4
    box('p_conc', (px0, py0, 0.0), (px1, py1, pz))
    rect('p_floor', px0, py0, px1, py1, pz + 0.01)
    for (xa, xb) in ((px0 + 0.4, px0 + 0.5), (px1 - 0.5, px1 - 0.4)): rect('p_paint_y', xa, py0 + 0.4, xb, py1 - 0.4, pz + 0.02, 80)
    collide((px0, py0, 0.0), (px1, py1, pz))
    for (ya, yb, sgn) in ((py0 - 2.4, py0, 1), (py1, py1 + 2.4, -1)):                 # steps: 7 risers of 0.2
        for k in range(7):
            zz = 0.2 * (k + 1)
            if sgn > 0: lo, hi = (-27.0, ya + k * 0.34, 0.0), (-23.0, ya + (k + 1) * 0.34, zz)
            else: lo, hi = (-27.0, yb - (k + 1) * 0.34, 0.0), (-23.0, yb - k * 0.34, zz)
            box('p_grate', lo, hi); collide(lo, hi)
            if k == 0: pass
        for xx in (-27.0, -23.0): rail((xx, ya if sgn > 0 else yb, 0.2), (xx, yb if sgn > 0 else ya, pz), 1.0, 'p_paint_y', 1.2)
    # handrails round the deck's edge (not across the steps)
    rail((px0 + 0.15, py0 + 0.15, pz), (px0 + 0.15, py1 - 0.15, pz), 1.1)
    rail((px1 - 0.15, py0 + 0.15, pz), (px1 - 0.15, py1 - 0.15, pz), 1.1)
    for yy in (py0 + 0.15, py1 - 0.15):
        rail((px0 + 0.15, yy, pz), (-27.0, yy, pz), 1.1); rail((-23.0, yy, pz), (px1 - 0.15, yy, pz), 1.1)
    for yy in (py0 + 0.15, py1 - 0.15): collide((px0, yy - 0.05, pz), (-27.0, yy + 0.05, pz + 1.1)); collide((-23.0, yy - 0.05, pz), (px1, yy + 0.05, pz + 1.1))
    for xx in (px0 + 0.15, px1 - 0.15): collide((xx - 0.05, py0, pz), (xx + 0.05, py1, pz + 1.1))
    xc, zc = -25.0, pz + 2.9                     # the shaft's line
    cyl('p_steel', (xc, 0.5, zc), (xc, 95.5, zc), 0.32, 12, show=200)
    # bearing pedestals between the casings
    for yy in (1.0, 13.0, 30.5, 48.0, 65.5, 69.0, 87.0, 94.0):
        box('p_tg_d', (xc - 1.1, yy - 0.8, pz), (xc + 1.1, yy + 0.8, zc + 0.6))
        cyl('p_tg_d', (xc, yy - 0.8, zc + 0.6), (xc, yy + 0.8, zc + 0.6), 0.75, 12, show=200)
        cyl('p_pipe_y', (xc + 1.1, yy, pz + 0.3), (xc + 1.1, yy, zc + 0.6), 0.05, 6, show=80)     # the oil feed
    # the HP turbine: a double-shell casing with its horizontal joint flange and the bolts along it
    cyl('p_tg', (xc, 2.0, zc), (xc, 12.0, zc), 2.3, 28); cyl('p_tg', (xc, 1.6, zc), (xc, 2.0, zc), 1.6, 20); cyl('p_tg', (xc, 12.0, zc), (xc, 12.4, zc), 1.6, 20)
    for s in (-1, 1):
        box('p_tg_d', (xc + s * 2.25 - 0.18, 2.0, zc - 0.12), (xc + s * 2.25 + 0.18, 12.0, zc + 0.12))
        for k in range(16): cyl('p_steel', (xc + s * 2.3, 2.3 + k * 0.6, zc + 0.12), (xc + s * 2.3, 2.3 + k * 0.6, zc + 0.28), 0.06, 6, show=80)
    # three double-flow LP turbines: a box below the joint, a half drum above, the exhaust hoods
    for (ya, yb) in ((15.0, 29.0), (32.5, 46.5), (50.0, 64.0)):
        box('p_tg', (xc - 5.0, ya, pz), (xc + 5.0, yb, zc), top=False)
        lathe_y('p_tg', xc, zc, ya, yb, 5.0, 24)
        for s in (-1, 1):
            box('p_tg_d', (xc + s * 5.0 - 0.2, ya, zc - 0.15), (xc + s * 5.0 + 0.2, yb, zc + 0.15))
            for k in range(int((yb - ya) / 0.7)): cyl('p_steel', (xc + s * 5.05, ya + 0.4 + k * 0.7, zc + 0.15), (xc + s * 5.05, ya + 0.4 + k * 0.7, zc + 0.32), 0.07, 6, show=80)
        for k in range(1, 6):                                                          # stiffening ribs over the drum
            yy = ya + (yb - ya) * k / 6
            for i in range(12):
                a0, a1 = math.pi * i / 12, math.pi * (i + 1) / 12
                beam('p_tg_d', (xc + 5.08 * math.cos(a0), yy, zc + 5.08 * math.sin(a0)), (xc + 5.08 * math.cos(a1), yy, zc + 5.08 * math.sin(a1)), 0.12, 0.2, show=200, ends=False)
        collide((xc - 5.0, ya, pz), (xc + 5.0, yb, zc + 5.0))
        sign('p_paint_w', 'p_paint_k', 'LP %d' % (1 + int((ya - 15.0) / 17.5)), (xc, ya - 0.02, zc + 2.5), (0, -1), 0.45, show=80)
    collide((xc - 2.3, 2.0, pz), (xc + 2.3, 12.0, zc + 2.3))
    # the crossover pipes: from the HP's top up, along over the LPs, down into each
    zx = zc + 8.5
    cyl('p_alu', (xc, 7.0, zc + 2.2), (xc, 7.0, zx), 0.9, 16)
    ball('p_alu', (xc, 7.0, zx), 0.9, 14, 7)
    cyl('p_alu', (xc, 7.0, zx), (xc, 57.0, zx), 0.9, 16)
    for (ya, yb) in ((15.0, 29.0), (32.5, 46.5), (50.0, 64.0)):
        ym = (ya + yb) / 2
        cyl('p_alu', (xc, ym, zx), (xc, ym, zc + 4.9), 0.9, 16)
        for d in (-0.6, 0.6): cyl('p_steel', (xc, ym, zc + 5.6 + d * 2.0 + 1.0), (xc, ym, zc + 5.6 + d * 2.0 + 1.2), 1.05, 16, show=200)   # flanges
    for yy in (16.0, 34.0, 52.0):
        box('p_steel_b', (xc - 0.2, yy, zc + 5.0), (xc + 0.2, yy + 0.3, zx - 0.9), show=200)               # supports
    # the generator: the stator frame (a drum with ribs on a base), the hydrogen coolers on top, the terminal box below
    cyl('p_gen', (xc, 70.0, zc), (xc, 86.0, zc), 2.9, 32)
    for k in range(11): cyl('p_gen_d', (xc, 70.6 + k * 1.45, zc), (xc, 70.9 + k * 1.45, zc), 3.05, 32, show=200)
    box('p_gen_d', (xc - 3.2, 70.0, pz), (xc + 3.2, 86.0, zc - 1.4))
    for yy in (73.0, 83.0): box('p_gen', (xc - 1.6, yy - 1.4, zc + 2.6), (xc + 1.6, yy + 1.4, zc + 3.6))
    collide((xc - 3.2, 70.0, pz), (xc + 3.2, 86.0, zc + 3.6))
    sign('p_paint_w', 'p_paint_k', 'GENERATOR 1', (xc, 69.98, zc + 1.0), (0, -1), 0.5, show=200)
    # the exciter and its housing
    cyl('p_gen', (xc, 88.0, zc), (xc, 93.0, zc), 1.4, 20); box('p_gen_d', (xc - 1.6, 88.0, pz), (xc + 1.6, 93.0, zc - 0.6))
    collide((xc - 1.6, 88.0, pz), (xc + 1.6, 93.0, zc + 1.4))
    # the isolated phase busbars: three ducts from under the generator down through the floor toward the transformers (west)
    for k in range(3):
        yy = 76.0 + k * 1.6
        cyl('p_alu', (xc - 3.2, yy, pz + 0.6), (px0 - 0.5, yy, pz + 0.6), 0.45, 14)
        cyl('p_alu', (px0 - 0.5, yy, pz + 0.6), (px0 - 0.5, yy, -0.5), 0.45, 14)
    # the turbine's front standard (governor) and the main stop and control valves with the main steam lines from the east wall
    box('p_tg_d', (xc - 1.6, -1.8, pz), (xc + 1.6, 0.5, zc + 1.2)); collide((xc - 1.6, -1.8, pz), (xc + 1.6, 0.5, zc + 1.2))
    for k, sx in enumerate((-1, 1)):
        vx = xc + sx * 4.0
        for dy in (3.0, 8.0):
            cyl('p_tg_d', (vx, dy, pz), (vx, dy, pz + 3.2), 0.9, 16); ball('p_tg_d', (vx, dy, pz + 3.2), 0.9, 12, 6)
            cyl('p_paint_k', (vx, dy, pz + 3.8), (vx, dy, pz + 4.8), 0.35, 10)   # the actuator
            cyl('p_alu', (vx, dy, pz + 1.8), (xc + sx * 2.3, dy, zc - 0.5), 0.35, 10)
            collide((vx - 0.9, dy - 0.9, pz), (vx + 0.9, dy + 0.9, pz + 4.8))
    for (k, yy) in enumerate((2.0, 4.0, 7.0, 9.0)):              # the four main steam lines: in through the east wall at 9 m
        zz = 9.0
        sx = -1 if k < 2 else 1
        vx = xc + sx * 4.0
        cyl('p_alu', (X1, yy, zz), (vx + 2.0, yy, zz), 0.45, 14)
        cyl('p_alu', (vx + 2.0, yy, zz), (vx, 3.0 if k % 2 == 0 else 8.0, pz + 4.0), 0.45, 14)
        for xx in (-12.0, -8.5): box('p_steel_b', (xx - 0.15, yy - 0.15, 0.0), (xx + 0.15, yy + 0.15, zz - 0.45), show=200)
    for xx in (-12.0, -8.5): collide((xx - 0.2, 1.8, 0.0), (xx + 0.2, 9.2, 8.5))

    # PIPES ALONG THE WALLS with their valves: feedwater (green), cooling water (blue-green), fire main (red), condensate (steel)
    zone('ih_pipes')
    runs = [(X1 - 1.2, 3.2, 0.30, 'p_paint_g'), (X1 - 1.9, 3.2, 0.22, 'p_pipe'), (X1 - 1.2, 4.0, 0.12, 'p_paint_r'),
            (X0 + 1.2, 3.2, 0.35, 'p_paint_b'), (X0 + 1.9, 3.2, 0.18, 'p_pipe')]
    for (xx, zz, r, g) in runs:
        cyl(g, (xx, Y0 + 2.0, zz), (xx, Y1 - 2.0, zz), r, 12, caps=False)
        for yy in cols_y[1:-1]:
            box('p_steel_b', (xx - 0.25, yy - 0.08, 0.0), (xx + 0.25, yy + 0.08, zz - r), show=200)     # the pipe's stands
            box('p_steel_b', (xx - r - 0.1, yy - 0.08, zz - r - 0.12), (xx + r + 0.1, yy + 0.08, zz - r), show=200)
        for yy in (cols_y[2] + 3.0, cols_y[7] + 3.0, cols_y[12] + 3.0):
            valve((xx, yy, zz), (0, 1, 0), r, (0, 0, 1), 'p_paint_g' if g != 'p_paint_r' else 'p_paint_r')
            for d in (-1.8, 1.8): cyl('p_steel', (xx, yy + d, zz), (xx, yy + d + 0.12, zz), r * 1.6, 12, show=80)  # flanged joints
    for yy in cols_y[1:-1]:
        for xx in (X1 - 1.55, X0 + 1.55): collide((xx - 0.5, yy - 0.1, 0.0), (xx + 0.5, yy + 0.1, 3.0))
    # feedwater pumps on the floor east of the set (three motor-pump sets)
    for (k, yy) in enumerate((22.0, 36.0, 50.0)):
        box('p_conc', (-12.5, yy - 2.0, 0.0), (-8.5, yy + 2.0, 0.6))
        cyl('p_paint_b', (-10.5, yy - 1.6, 1.4), (-10.5, yy + 0.2, 1.4), 0.75, 18)          # the motor
        for i in range(10): beam('p_paint_b', (-10.5 + 0.78 * math.cos(TAU * i / 10), yy - 1.6, 1.4 + 0.78 * math.sin(TAU * i / 10)), (-10.5 + 0.78 * math.cos(TAU * i / 10), yy + 0.2, 1.4 + 0.78 * math.sin(TAU * i / 10)), 0.06, show=80)
        cyl('p_steel', (-10.5, yy + 0.2, 1.4), (-10.5, yy + 0.6, 1.4), 0.18, 10, show=80)  # the coupling
        box('p_paint_y', (-11.0, yy + 0.15, 0.6), (-10.0, yy + 0.65, 1.9), show=80)         # its guard
        cyl('p_paint_g', (-10.5, yy + 0.65, 1.4), (-10.5, yy + 1.8, 1.4), 0.6, 16)         # the pump casing
        cyl('p_paint_g', (-10.5, yy + 1.3, 2.0), (-10.5, yy + 1.3, 4.0), 0.25, 10); cyl('p_paint_g', (-10.5, yy + 1.3, 4.0), (X1 - 1.2, yy + 1.3, 4.0), 0.25, 10)
        valve((-10.5, yy + 1.3, 3.0), (0, 0, 1), 0.25, (1, 0, 0))
        collide((-12.5, yy - 2.0, 0.0), (-8.5, yy + 2.0, 2.2))
        sign('p_paint_w', 'p_paint_k', 'FW PUMP %s' % 'ABC'[k], (-12.52, yy, 1.4), (-1, 0), 0.22, show=80)
    # the gratings: a walkway along the east wall at 6 m (the valve gallery), on brackets, its rail, a caged ladder
    zone('ih_grate')
    gx0, gx1, gz = X1 - 2.2, X1 - 0.2, 6.0
    box('p_grate', (gx0, Y0 + 2.0, gz - 0.05), (gx1, Y1 - 2.0, gz), bottom=True)
    for yy in cols_y[1:-1]: beam('p_steel_b', (gx1, yy, gz - 0.1), (gx0, yy, gz - 0.1), 0.15, 0.25, show=200); angle_bar('p_steel_b', (gx1, yy, gz - 1.6), (gx0 + 0.3, yy, gz - 0.15), 0.12, 200)
    rail((gx0, Y0 + 2.0, gz), (gx0, Y1 - 2.0, gz), 1.1)
    for yy in (Y0 + 6.0, 96.0):
        for k in range(20): beam('p_paint_y', (gx0 - 0.25, yy - 0.25, 0.3 + k * 0.3), (gx0 - 0.25, yy + 0.25, 0.3 + k * 0.3), 0.03, show=80)
        for d in (-0.25, 0.25): beam('p_paint_y', (gx0 - 0.25, yy + d, 0.0), (gx0 - 0.25, yy + d, gz + 1.1), 0.05)
        for k in range(8):
            zz = 2.4 + k * 0.6
            for i in range(6):
                a0, a1 = math.pi * i / 6 + math.pi / 2, math.pi * (i + 1) / 6 + math.pi / 2
                beam('p_paint_y', (gx0 - 0.25 + 0.4 * math.cos(a0) - 0.0, yy + 0.4 * math.sin(a0), zz), (gx0 - 0.25 + 0.4 * math.cos(a1), yy + 0.4 * math.sin(a1), zz), 0.03, show=80, ends=False)
        collide((gx0 - 0.7, yy - 0.4, 0.0), (gx0 - 0.1, yy + 0.4, gz))
    # local panels and dressing on the floor: control cabinets on the west wall, fire points, hose reels, eye wash
    zone('ih_dress')
    for (k, yy) in enumerate(cols_y[1:-1:2]):
        cx0 = X0 + 3.6
        box('p_cab', (cx0, yy + 2.0, 0.1), (cx0 + 0.6, yy + 4.4, 2.2)); collide((cx0, yy + 2.0, 0.0), (cx0 + 0.6, yy + 4.4, 2.2))
        box('p_conc', (cx0 - 0.05, yy + 1.95, 0.0), (cx0 + 0.65, yy + 4.45, 0.1), show=80)
        for j in range(3):
            quad('p_paint_k', (cx0 + 0.605, yy + 2.1 + j * 0.8, 1.5), (cx0 + 0.605, yy + 2.8 + j * 0.8, 1.5), (cx0 + 0.605, yy + 2.8 + j * 0.8, 2.0), (cx0 + 0.605, yy + 2.1 + j * 0.8, 2.0), None, 80)     # vents
            box('p_steel', (cx0 + 0.6, yy + 2.65 + j * 0.8, 1.0), (cx0 + 0.64, yy + 2.7 + j * 0.8, 1.2), show=80)       # handles
            for i, g in enumerate(('p_led_g', 'p_led_r', 'p_led_w')):
                box(g, (cx0 + 0.6, yy + 2.2 + j * 0.8 + i * 0.1, 1.35), (cx0 + 0.62, yy + 2.25 + j * 0.8 + i * 0.1, 1.4), show=80)
        sign('p_paint_y', 'p_paint_k', 'DANGER 6.6 KV', (cx0 + 0.61, yy + 3.2, 0.7), (1, 0), 0.09, show=80)
    for yy in cols_y[1:-1:3]:
        for (xx, f) in ((X0 + 0.7, 1), (X1 - 0.7, -1)):
            cyl('p_paint_r', (xx + f * 0.1, yy + 0.5, 0.15), (xx + f * 0.1, yy + 0.5, 0.75), 0.09, 10, show=80)      # an extinguisher
            cyl('p_paint_k', (xx + f * 0.1, yy + 0.5, 0.75), (xx + f * 0.1, yy + 0.5, 0.85), 0.04, 6, show=80)
            disc('p_paint_r', xx + f * 0.2, yy - 0.6, 1.4, 0.0) if False else None
            cyl('p_paint_r', (xx + f * 0.05, yy - 0.7, 1.5), (xx + f * 0.3, yy - 0.7, 1.5), 0.33, 16, show=80)       # a hose reel
            quad('p_paint_r', (xx + f * 0.0, yy + 0.25, 1.2), (xx, yy + 0.75, 1.2), (xx, yy + 0.75, 1.6), (xx, yy + 0.25, 1.6), None, 80) if f < 0 else \
                quad('p_paint_r', (xx, yy + 0.75, 1.2), (xx, yy + 0.25, 1.2), (xx, yy + 0.25, 1.6), (xx, yy + 0.75, 1.6), None, 80)
    # the signs: what must be worn, what is dangerous, which way out
    for (yy, f, xx) in ((10.0, (1, 0), X0 + 0.02), (60.0, (1, 0), X0 + 0.02), (110.0, (1, 0), X0 + 0.02), (20.0, (-1, 0), X1 - 0.02), (75.0, (-1, 0), X1 - 0.02)):
        sign('p_paint_b', 'p_paint_w', 'HEARING PROTECTION', (xx, yy, 3.0), f, 0.18)
        sign('p_paint_b', 'p_paint_w', 'MUST BE WORN', (xx, yy, 2.58), f, 0.18)
        sign('p_paint_y', 'p_paint_k', 'HOT SURFACES', (xx, yy + 5.0, 2.8), f, 0.2)
    sign('p_exit', 'p_paint_w', 'EXIT', (HALL_DOOR_S[0], Y0 + 0.03, TOP + 3.0), (0, 1), 0.25)
    sign('p_exit', 'p_paint_w', 'EXIT', (X0 + 0.03, HALL_DOOR_W[0], TOP + 3.0), (1, 0), 0.25)
    sign('p_paint_w', 'p_paint_k', 'UNIT 1 TURBINE HALL', (-25.0, Y1 - 0.03, 14.0), (0, -1), 1.2, show=200)
    sign('p_paint_w', 'p_paint_k', 'SAFETY FIRST', (-25.0, Y0 + 0.03, 13.5), (0, 1), 0.9, show=200)
    for yy in (-3.6, 99.6): sign('p_paint_y', 'p_paint_k', 'AUTHORISED PERSONS ONLY', (-25.0, yy, 0.75), (0, -1 if yy < 0 else 1), 0.13, show=80)
    # high-bay lamps (two rows) and their light
    zone('ih_lamps')
    for yy in cols_y[:-1]:
        ym = yy + bay / 2
        for xx in (x0 + 10.0, x1 - 10.0):
            cyl('p_galv', (xx, ym, h - 2.6), (xx, ym, h - 3.3), 0.18, 10, r1=0.42)
            disc('p_lamp_in', xx, ym, h - 3.31, 0.4, 12, down=True)
            cyl('p_steel', (xx, ym, h - 1.2), (xx, ym, h - 2.6), 0.015, 4, show=200)
    # THE HALL'S LIGHT (2026-12-19 round 2). The ROOT CAUSE of the dark hall: a room lamp reaches 12 m (state/lights.h
    # kRoomSpotReach, "mount one no higher than ~10 m over what it lights") - the high-bays 25 m up lit nothing, at any
    # strength. So the light that reaches the floor comes from 9 - 10 m (place_package.h RoomLamp):
    #   - a WALL LUMINAIRE on every column at 9 m, a spot aimed in and down (shadowed, the lamp list's pick);
    #   - a WASH over each side aisle at 10 m (`spot .. wash`: unshadowed, summed exactly - no grain): the even fill;
    #   - a SKY PORTAL at the foot of every window (`spot .. sky`: the sky's light and hue, as strong as the day) aimed
    #     across the hall and down - the daylight the glazing gives.
    # The high-bays up in the roof stay as what is seen (their glow). Game axes in the extra words: x east, y up, z south.
    for yy in cols_y[::2]:            # (round 3: every other column, stronger - fewer shadowed lights, the frame budget)
        for (xc, s) in ((X0 + 0.7, 1), (X1 - 0.7, -1)):
            box('p_paint_k', (xc - 0.18 + s * 0.1, yy - 0.3, 9.0), (xc + 0.18 + s * 0.1, yy + 0.3, 9.25), bottom=True, show=200)
            box('p_lamp_in', (xc - 0.15 + s * 0.1, yy - 0.27, 8.98), (xc + 0.15 + s * 0.1, yy + 0.27, 9.0), bottom=True, show=200)
            LIGHTS_IN.append((xc + s * 0.3, yy, 8.9, 8.0, 'spot', s * 0.7, -1, 0, 50, 85))
    # (round 4: the south end's floor before the first bay read darker on the west - two washes more there)
    for xx in (-38.0, -30.0):
        LIGHTS_IN.append((xx, y0 + 13.0, 10.0, 10.0, 'spot', 0, -1, 0, 60, 88, 'wash'))
    for (k, yy) in enumerate(cols_y[:-1]):
        ym = yy + bay / 2
        for xx in (-38.0, -12.0):
            LIGHTS_IN.append((xx, ym, 10.0, 8.0, 'spot', 0, -1, 0, 60, 88, 'wash'))
        LIGHTS_IN.append((-25.0, ym, 15.5, 5.0, 'spot', 0, -1, 0, 60, 88, 'wash'))      # (over the set: its casings and the deck)
        for (xw, s) in ((x0 + 0.6, 1), (x1 - 0.6, -1)):
            LIGHTS_IN.append((xw, ym, 10.0, 1.5, 'spot', s, -0.6, 0, 45, 85, 'sky'))


def lathe_y(g, xc, zc, ya, yb, r, seg):
    """A half drum (the top half of a cylinder along Y) at (xc, ., zc), radius r, with its two end faces."""
    for i in range(seg):
        a0, a1 = math.pi * i / seg, math.pi * (i + 1) / seg
        A = (xc + r * math.cos(a0), ya, zc + r * math.sin(a0)); B = (xc + r * math.cos(a1), ya, zc + r * math.sin(a1))
        C = (xc + r * math.cos(a1), yb, zc + r * math.sin(a1)); D = (xc + r * math.cos(a0), yb, zc + r * math.sin(a0))
        n0 = (math.cos(a0), 0, math.sin(a0)); n1 = (math.cos(a1), 0, math.sin(a1))
        quad(g, A, D, C, B, (n0, n0, n1, n1))
        tri(g, (xc, ya, zc), A, B); tri(g, (xc, yb, zc), C, D)


# ================================================================== the electrical annex: corridor, change room, switchgear, control room, batteries
def annex_inside():
    ax0, ay0, ax1, ay1, ah = ANNEX
    zone('ia_shell')
    c = ANNEX_CEIL
    X0, X1, Y0, Y1 = ax0 + 0.2, ax1 - 0.25, ay0 + 0.2, ay1 - 0.2
    # the outer walls' inner faces: the west one with its window row (make_station.py: 28 windows 6.2 .. 8.2 m - above
    # this floor's ceiling) and the door; the east one with the doorway into the hall
    dw = (ANNEX_DOOR[0] - ANNEX_DOOR[1] / 2 - Y0, ANNEX_DOOR[0] + ANNEX_DOOR[1] / 2 - Y0, 0.0, TOP + ANNEX_DOOR[2])
    wall_holes('p_wall_i', (X0, Y0), (X0, Y1), 0.0, c, [dw])                     # west, looks east
    de = (HALL_DOOR_W[0] - HALL_DOOR_W[1] / 2 - Y0, HALL_DOOR_W[0] + HALL_DOOR_W[1] / 2 - Y0, 0.0, TOP + HALL_DOOR_W[2])
    wall_in('p_wall_i', (X1, Y0), (X1, Y1), 0.0, c, [de])                        # east, looks west
    wall_in('p_wall_i', (X0, Y0), (X1, Y0), 0.0, c)                              # south, looks north
    wall_holes('p_wall_i', (X0, Y1), (X1, Y1), 0.0, c)                           # north, looks south
    # the corridor's wall (both faces) with a doorway into each room; walls between the rooms
    cw = CORR_X
    holes = [(d - 0.6 - Y0, d + 0.6 - Y0, 0.0, TOP + 2.2) for (_, _, _, d) in ROOMS]
    wall_in('p_wall_i', (cw - 0.1, Y0), (cw - 0.1, Y1), 0.0, c, holes)          # the rooms' side, looks west
    wall_holes('p_wall_i', (cw + 0.1, Y0), (cw + 0.1, Y1), 0.0, c, holes)       # the corridor's side, looks east
    for (ya, yb, nm, d) in ROOMS[1:]:
        quad('p_wall_i', (X0, ya - 0.1, 0.0), (cw - 0.1, ya - 0.1, 0.0), (cw - 0.1, ya - 0.1, c), (X0, ya - 0.1, c))
        quad('p_wall_i', (cw - 0.1, ya + 0.1, 0.0), (X0, ya + 0.1, 0.0), (X0, ya + 0.1, c), (cw - 0.1, ya + 0.1, c))
    for (ya, yb, nm, d) in ROOMS:                                    # doors' frames and the rooms' names by them
        doorway(cw, d, (1, 0), 1.2, 2.2, 'p_steel', 80)
        sign('p_paint_w', 'p_paint_k', {'change': 'CHANGE ROOM', 'switch': 'SWITCHGEAR', 'control': 'MAIN CONTROL ROOM', 'battery': 'BATTERY ROOM', 'break': 'BREAK ROOM'}[nm],
             (cw + 0.12, d + 1.8, 2.25), (1, 0), 0.11, show=80)
    # floors and ceilings: vinyl in the corridor, carpet in the control room, sealed concrete elsewhere; tiles overhead
    rect('p_vinyl', cw, Y0, X1, Y1, TOP + 0.02)
    for (ya, yb, nm, d) in ROOMS:
        rect('p_carpet' if nm == 'control' else 'p_floor' if nm != 'change' else 'p_vinyl', X0, ya + 0.1, cw, yb - 0.1, TOP + 0.02)
    # (round 3: the ceiling has the stair's opening over the corridor, y STAIR_Y0 .. UP_STAIR_TOP)
    quad('p_ceil', (X0, Y0, c), (X0, STAIR_Y0, c), (X1, STAIR_Y0, c), (X1, Y0, c))
    quad('p_ceil', (X0, STAIR_Y0, c), (X0, Y1, c), (CORR_X - 0.1, Y1, c), (CORR_X - 0.1, STAIR_Y0, c))
    quad('p_ceil', (CORR_X - 0.1, UP_STAIR_TOP, c), (CORR_X - 0.1, Y1, c), (X1, Y1, c), (X1, UP_STAIR_TOP, c))
    # ceiling lights: a panel every 4 m in the corridor, a grid in the rooms (glowing panels; lamps below them)
    zone('ia_lamps')
    y = Y0 + 2.0
    while y < Y1 - 1.0:
        box('p_panel_lt', (cw + 0.6, y - 0.6, c - 0.03), (X1 - 0.6, y + 0.6, c), bottom=True, top=False)
        y += 4.0
    for yy in range(int(Y0) + 4, int(Y1), 12): LIGHTS_IN.append(((cw + X1) / 2, float(yy), c - 0.4, 0.9))
    for (ya, yb, nm, d) in ROOMS:
        y = ya + 2.0
        while y < yb - 1.0:
            for xx in (X0 + 2.5, X0 + 6.5):
                if nm == 'control': continue
                box('p_panel_lt', (xx - 0.6, y - 0.6, c - 0.03), (xx + 0.6, y + 0.6, c), bottom=True, top=False)
            y += 4.0
        if nm != 'control':
            for yy in [ya + (yb - ya) * (k + 0.5) / max(1, int((yb - ya) / 12)) for k in range(max(1, int((yb - ya) / 12)))]:
                LIGHTS_IN.append(((X0 + cw) / 2, yy, c - 0.4, 0.9))
    # the corridor's dressing: a handrail? no - notice boards, a fire point, emergency exit signs, a fire door half way
    zone('ia_dress')
    sign('p_exit', 'p_paint_w', 'EXIT', (cw + 0.12, ANNEX_DOOR[0] + 3.0, 2.6), (1, 0), 0.16) if False else None
    for yy in (8.0, 60.0, 100.0):
        box('p_cork', (X1 - 0.03, yy - 0.7, 1.2), (X1, yy + 0.7, 2.0), show=80)
        for k in range(5): box(('p_paint_w', 'p_paint_y', 'p_paint_w', 'p_paint_b', 'p_paint_w')[k], (X1 - 0.04, yy - 0.6 + k * 0.25, 1.35 + (k % 2) * 0.25), (X1 - 0.03, yy - 0.42 + k * 0.25, 1.6 + (k % 2) * 0.25), show=80)
    for yy in (20.0, 85.0):
        cyl('p_paint_r', (X1 - 0.15, yy, 0.15), (X1 - 0.15, yy, 0.75), 0.09, 10, show=80)
        sign('p_paint_r', 'p_paint_w', 'FIRE POINT', (X1 - 0.02, yy, 1.6), (-1, 0), 0.1, show=80)
    sign('p_exit', 'p_paint_w', 'EXIT', ((cw + X1) / 2, Y0 + 0.03, 2.9), (0, 1), 0.16)
    sign('p_exit', 'p_paint_w', 'TO TURBINE HALL', (X1 - 0.03, HALL_DOOR_W[0] + 2.4, 2.4), (-1, 0), 0.1)
    doorway(X1 + 0.1, HALL_DOOR_W[0], (1, 0), HALL_DOOR_W[1], HALL_DOOR_W[2], 'p_steel', 80)

    # THE CHANGE ROOM: lockers on three walls and a double row down the middle, benches, a mirror and basins
    zone('ia_lock')
    ya, yb = ROOMS[0][0], ROOMS[0][1]
    def lockers(xa, y0_, y1_, face, h_=1.9):
        n_ = int((y1_ - y0_) / 0.4)
        fx = face
        for i in range(n_):
            yy0, yy1 = y0_ + i * 0.4, y0_ + (i + 1) * 0.4
            g = 'p_locker' if i % 7 else 'p_locker_b'
            box(g, (xa, yy0 + 0.01, 0.15), (xa + fx * 0.5, yy1 - 0.01, h_), show=80)
            xf = xa + fx * 0.505
            for zz in (0.95, 1.85): box('p_paint_k', (min(xf, xf - fx * 0.006), yy0 + 0.08, zz - 0.08), (max(xf, xf - fx * 0.006), yy1 - 0.08, zz), show=80)   # vent slots
            box('p_steel', (xf - fx * 0.005, yy0 + 0.3, 1.0), (xf + fx * 0.02, yy0 + 0.34, 1.15), show=80)                                       # the handle
            box('p_paint_w', (xf - fx * 0.002, yy0 + 0.12, 1.65), (xf + fx * 0.004, yy0 + 0.28, 1.72), show=80)                                  # name card
        box('p_conc_b', (min(xa, xa + fx * 0.55), y0_, 0.0), (max(xa, xa + fx * 0.55), y1_, 0.15), show=80)
        collide((min(xa, xa + fx * 0.5), y0_, 0.0), (max(xa, xa + fx * 0.5), y1_, h_))
    lockers(X0, ya + 0.6, ANNEX_DOOR[0] - 1.2, 1)
    lockers(X0, ANNEX_DOOR[0] + 1.2, yb - 0.6, 1)
    lockers(-52.7, ya + 4.0, yb - 4.0, 1); lockers(-52.7, ya + 4.0, yb - 4.0, -1)
    for xx in (-55.1, -50.3):
        box('p_wood', (xx - 0.2, ya + 4.5, 0.42), (xx + 0.2, yb - 4.5, 0.48), bottom=True, show=80)
        for yy in (ya + 5.0, (ya + yb) / 2, yb - 5.0): box('p_steel', (xx - 0.15, yy - 0.03, 0.0), (xx + 0.15, yy + 0.03, 0.42), show=80)
        collide((xx - 0.2, ya + 4.5, 0.0), (xx + 0.2, yb - 4.5, 0.48))
    for k in range(4):                                                                 # basins and the mirror on the south wall
        xx = X0 + 1.5 + k * 1.4
        box('p_paint_w', (xx - 0.3, Y0, 0.8), (xx + 0.3, Y0 + 0.45, 0.9), bottom=True, show=80)
        cyl('p_alu', (xx, Y0 + 0.08, 0.95), (xx, Y0 + 0.25, 1.05), 0.02, 6, show=80)
    quad('p_mirror', (X0 + 0.8, Y0 + 0.02, 1.2), (X0 + 6.4, Y0 + 0.02, 1.2), (X0 + 6.4, Y0 + 0.02, 2.0), (X0 + 0.8, Y0 + 0.02, 2.0))
    collide((X0, Y0, 0.0), (X0 + 6.8, Y0 + 0.45, 0.9))
    sign('p_paint_b', 'p_paint_w', 'PPE REQUIRED BEYOND THIS POINT', (cw - 0.12, ROOMS[0][3] + 2.0, 2.2), (-1, 0), 0.09)
    for yy in (ya + 3.0, yb - 3.0):                                                    # hooks with hard hats and coveralls
        for k in range(5):
            xx = X0 + 0.3 + 0
            ball('p_paint_w' if k % 2 else 'p_paint_y', (cw - 0.35, yy + k * 0.35 - 0.7, 1.75), 0.14, 8, 4, 0.7, show=80)
            box('p_cover', (cw - 0.3, yy + k * 0.35 - 0.82, 0.7), (cw - 0.18, yy + k * 0.35 - 0.58, 1.6), show=80)

    # THE SWITCHGEAR ROOM: two rows of metal-clad cubicles with their indicators
    zone('ia_switch')
    ya, yb = ROOMS[1][0], ROOMS[1][1]
    for (xa, f) in ((X0 + 0.1, 1), (-51.3, 1), (-51.3, -1)):
        if (xa, f) == (-51.3, -1): xa = -51.25
        for i in range(int((yb - ya - 4.0) / 0.8)):
            yy = ya + 2.0 + i * 0.8
            box('p_cab', (xa, yy + 0.01, 0.05), (xa + f * 0.9, yy + 0.79, 2.3), show=80)
            xf = xa + f * 0.905
            for (zz, gg) in ((1.9, 'p_led_g'), (1.8, 'p_led_r'), (1.7, 'p_led_w')): box(gg, (min(xf, xf + f * 0.02), yy + 0.3, zz), (max(xf, xf + f * 0.02), yy + 0.36, zz + 0.05), show=80)
            quad('p_paint_k', *((xf, yy + 0.12, 1.4), (xf, yy + 0.68, 1.4), (xf, yy + 0.68, 1.6), (xf, yy + 0.12, 1.6))[:: (1 if f > 0 else -1)], None, 80)
            box('p_steel', (min(xf, xf + f * 0.04), yy + 0.62, 0.9), (max(xf, xf + f * 0.04), yy + 0.66, 1.2), show=80)
        collide((min(xa, xa + f * 0.9), ya + 2.0, 0.0), (max(xa, xa + f * 0.9), yb - 2.0, 2.3))
        stripes(min(xa + f * 0.9, xa + f * 1.7), ya + 2.0, max(xa + f * 0.9, xa + f * 1.7), yb - 2.0, TOP + 0.025, False, 0.5) if False else \
            rect('p_paint_y', min(xa + f * 1.6, xa + f * 1.7), ya + 2.0, max(xa + f * 1.6, xa + f * 1.7), yb - 2.0, TOP + 0.03, 80)
    sign('p_paint_y', 'p_paint_k', 'DANGER HIGH VOLTAGE', (X0 + 0.03, ya + 1.0, 2.8), (1, 0), 0.1)
    for k in range(4):
        box('p_galv', (X0 + 0.2, ya + 1.0 + k * 9.0, c - 0.4), (cw - 0.2, ya + 1.3 + k * 9.0, c - 0.35), show=80)       # cable trays overhead

    # THE MAIN CONTROL ROOM: panel walls round three sides (mimic diagrams, indicators, large displays above), a curved
    # row of operator desks with three screens each, the shift supervisor's desk behind on a step, lit ceiling coffers
    zone('ia_ctrl')
    ya, yb = ROOMS[2][0], ROOMS[2][1]
    cx0, cx1 = X0, cw - 0.1
    def panel_wall(a, b, face):
        """A run of panels along a wall: the lower desk-board sloping, the upright board with mimic lines and lamps,
        a large display over every third panel."""
        (xa, yy0), (xb, yy1) = a, b
        L = math.hypot(xb - xa, yy1 - yy0); ux, uy = (xb - xa) / L, (yy1 - yy0) / L; fx, fy = face
        n_ = int(L / 1.2)
        for i in range(n_):
            s0, s1 = i * 1.2 + 0.02, (i + 1) * 1.2 - 0.02
            P = lambda s, z, o: (xa + ux * s + fx * o, yy0 + uy * s + fy * o, z)
            # the upright (0.05 proud of the wall) and the sloping desk-board in front of it
            # (round 2: the upright is the mimic board of the screens' atlas, cell 6 - process lines, lamp windows, labels)
            cu = (0.5, 1.0, 0.75, 1.0, 0.75, 0.5, 0.5, 0.5)
            uvq = ((cu[0], cu[1]), (cu[2], cu[3]), (cu[4], cu[5]), (cu[6], cu[7]))
            quad_uv('p_board', P(s0, 0.9, 0.05), P(s1, 0.9, 0.05), P(s1, 2.3, 0.05), P(s0, 2.3, 0.05), uvq, 80) if (ux * -fy + uy * fx) > 0 else \
                quad_uv('p_board', P(s1, 0.9, 0.05), P(s0, 0.9, 0.05), P(s0, 2.3, 0.05), P(s1, 2.3, 0.05), uvq, 80)
            beam('p_panel', P(s0, 0.85, 0.76), P(s1, 0.85, 0.76), 0.05, show=80, ends=False)          # the desk-board's rounded lip
            beam('p_panel_d', P(s1 + 0.01, 0.9, 0.06), P(s1 + 0.01, 2.3, 0.06), 0.03, show=80, ends=False)   # the joint between panels
            A_, B_, C_, D_ = P(s0, 0.85, 0.75), P(s1, 0.85, 0.75), P(s1, 1.05, 0.08), P(s0, 1.05, 0.08)
            if (ux * -fy + uy * fx) > 0: quad('p_panel_d', A_, B_, C_, D_, None, 80)
            else: quad('p_panel_d', B_, A_, D_, C_, None, 80)
            box('p_panel_d', (min(P(s0, 0, 0)[0], P(s1, 0, 0.75)[0]), min(P(s0, 0, 0)[1], P(s1, 0, 0.75)[1]), 0.0),
                (max(P(s0, 0, 0)[0], P(s1, 0, 0.75)[0]), max(P(s0, 0, 0)[1], P(s1, 0, 0.75)[1]), 0.85), top=False, show=80)
            # the mimic: a white process line across, a coloured branch, a few lamps / switches on it
            def strip(g, sa, sb, za, zb, o=0.055):
                p = [P(sa, za, o), P(sb, za, o), P(sb, zb, o), P(sa, zb, o)]
                if (ux * -fy + uy * fx) <= 0: p = [p[1], p[0], p[3], p[2]]
                quad(g, p[0], p[1], p[2], p[3], None, 80)
            for k in range(6):
                g = ('p_led_g', 'p_led_r', 'p_led_w', 'p_led_g', 'p_led_a', 'p_led_g')[(i + k) % 6]
                strip(g, s0 + 0.1 + k * 0.18, s0 + 0.16 + k * 0.18, 1.95, 2.0, 0.06)
                strip('p_steel', s0 + 0.1 + k * 0.18, s0 + 0.16 + k * 0.18, 1.2, 1.28, 0.06)
            for k in range(3): strip('p_paint_k', s0 + 0.15 + k * 0.35, s0 + 0.4 + k * 0.35, 1.55, 1.7, 0.058)    # meters
            for k in range(3): strip('p_paint_w', s0 + 0.17 + k * 0.35, s0 + 0.38 + k * 0.35, 1.57, 1.68, 0.059)
            if i % 3 == 1:
                strip('p_paint_k', s0 - 1.1, s1 + 1.1, 2.4, 3.35, 0.06)
                cell = (i // 3) % 6
                screen_quad('p_screen_big', P(s0 - 1.05, 2.45, 0.065), P(s1 + 1.05, 2.45, 0.065), P(s1 + 1.05, 3.3, 0.065), P(s0 - 1.05, 3.3, 0.065), cell, (ux * -fy + uy * fx) > 0)
        collide((min(xa, xb, xa + fx * 0.8), min(yy0, yy1, yy0 + fy * 0.8), 0.0), (max(xa, xb, xa + fx * 0.8), max(yy0, yy1, yy0 + fy * 0.8), 1.05))
    panel_wall((cx0, yb - 0.2), (cx0, ya + 3.0), (1, 0))                  # the west wall (its panels look east)
    panel_wall((cx0 + 0.4, yb - 0.2), (cx1 - 0.4, yb - 0.2), (0, -1))     # the north wall (look south)
    # the operator desks: a shallow arc of six desks facing west, three screens and a keyboard at each, chairs
    for k in range(6):
        yy = ya + 9.0 + k * 3.2
        xd = cx0 + 4.2 + abs(k - 2.5) * 0.35
        box('p_desk', (xd, yy - 1.45, 0.72), (xd + 0.9, yy + 1.45, 0.76), bottom=True)
        box('p_panel_d', (xd + 0.6, yy - 1.4, 0.0), (xd + 0.85, yy + 1.4, 0.72), show=80)
        for j in (-1, 0, 1):
            sy = yy + j * 0.85
            box('p_paint_k', (xd + 0.15, sy - 0.4, 0.86), (xd + 0.19, sy + 0.4, 1.36), show=80)
            screen_quad('p_screen', (xd + 0.145, sy + 0.37, 0.89), (xd + 0.145, sy - 0.37, 0.89), (xd + 0.145, sy - 0.37, 1.33), (xd + 0.145, sy + 0.37, 1.33), (k * 3 + j + 1) % 6)
            box('p_paint_k', (xd + 0.2, sy - 0.04, 0.76), (xd + 0.24, sy + 0.04, 0.88), show=80)
        box('p_paint_k', (xd + 0.25, yy - 0.25, 0.76), (xd + 0.42, yy + 0.25, 0.78), show=80)                    # keyboard
        box('p_paint_k', (xd + 0.3, yy + 0.35, 0.76), (xd + 0.4, yy + 0.41, 0.79), show=80)                      # mouse
        cyl('p_desk', (xd + 0.9, yy - 1.45, 0.74), (xd + 0.9, yy + 1.45, 0.74), 0.025, 8, show=80)                # the desk's rounded front edge
        box('p_paint_w', (xd + 0.45, yy - 1.2, 0.76), (xd + 0.66, yy - 0.9, 0.765), show=80)                     # a log sheet
        for cyy in (yy - 0.9, yy + 0.9): cyl('p_cable', (xd + 0.3, cyy, 0.72), (xd + 0.35, cyy, 0.0), 0.03, 6, show=80)   # cable runs to the floor boxes
        box('p_phone', (xd + 0.3, yy + 0.9, 0.76), (xd + 0.5, yy + 1.15, 0.84), show=80)
        chair(xd + 1.3, yy, (-1, 0))
        collide((xd, yy - 1.45, 0.0), (xd + 0.9, yy + 1.45, 0.76))
    # the shift supervisor's desk: on a 0.3 m step at the back (east), an L-shaped desk with four screens
    sx0 = cx1 - 3.0
    box('p_carpet', (sx0, ya + 12.0, 0.0), (cx1, ya + 28.0, 0.3)); collide((sx0, ya + 12.0, 0.0), (cx1, ya + 28.0, 0.3))
    for k in range(2):
        box('p_carpet', (sx0 - 0.35 - k * 0.0, ya + 18.0, 0.0), (sx0, ya + 22.0, 0.15)) if k == 0 else None
    collide((sx0 - 0.35, ya + 18.0, 0.0), (sx0, ya + 22.0, 0.15))
    rail((sx0, ya + 12.0, 0.3), (sx0, ya + 18.0, 0.3), 0.9, 'p_alu', 1.5); rail((sx0, ya + 22.0, 0.3), (sx0, ya + 28.0, 0.3), 0.9, 'p_alu', 1.5)
    box('p_desk', (sx0 + 0.3, ya + 16.0, 1.02), (sx0 + 1.2, ya + 24.0, 1.06), bottom=True)
    box('p_panel_d', (sx0 + 0.9, ya + 16.0, 0.3), (sx0 + 1.15, ya + 24.0, 1.02), show=80)
    for j in range(4):
        sy = ya + 17.2 + j * 1.9
        box('p_paint_k', (sx0 + 0.42, sy - 0.45, 1.16), (sx0 + 0.46, sy + 0.45, 1.7), show=80)
        screen_quad('p_screen', (sx0 + 0.415, sy + 0.42, 1.19), (sx0 + 0.415, sy - 0.42, 1.19), (sx0 + 0.415, sy - 0.42, 1.67), (sx0 + 0.415, sy + 0.42, 1.67), (j + 2) % 8)
    chair(sx0 + 1.7, ya + 20.0, (-1, 0), 0.3)
    collide((sx0 + 0.3, ya + 16.0, 0.0), (sx0 + 1.2, ya + 24.0, 1.06))
    sign('p_paint_w', 'p_paint_k', 'SHIFT SUPERVISOR', (sx0 + 0.3, ya + 20.0, 0.75), (-1, 0), 0.07, show=80) if False else None
    # the ceiling: a lit coffer over the desks, downlights over the panels
    for k in range(6):
        yy = ya + 4.0 + k * 6.0
        box('p_panel_lt', (cx0 + 2.5, yy - 1.5, c - 0.03), (cx0 + 5.5, yy + 1.5, c), bottom=True, top=False)
        LIGHTS_IN.append((cx0 + 4.0, yy, c - 0.5, 1.1))
    for k in range(10): disc('p_lamp_in', cx0 + 1.0, ya + 3.0 + k * 3.8, c - 0.01, 0.12, 8, down=True, show=80)
    for k in range(3): box('p_panel_lt', (cx1 - 2.2, ya + 14.0 + k * 5.0, c - 0.03), (cx1 - 0.8, ya + 16.0 + k * 5.0, c), bottom=True, top=False)
    # a wall clock and the plant's state board by the door
    disc('p_paint_w', 0, 0, 0, 0) if False else None
    cyl('p_paint_w', (cx1 - 0.12, ya + 6.0, 3.0), (cx1 - 0.08, ya + 6.0, 3.0), 0.25, 20)
    cyl('p_paint_k', (cx1 - 0.125, ya + 6.0, 3.0), (cx1 - 0.075, ya + 6.0, 3.0), 0.265, 20, caps=False)      # the rim
    for k in range(12):                                                                                         # the hour marks, the hands
        a = TAU * k / 12
        box('p_paint_k', (cx1 - 0.128, ya + 6.0 + 0.2 * math.cos(a) - 0.008, 3.0 + 0.2 * math.sin(a) - 0.008), (cx1 - 0.122, ya + 6.0 + 0.2 * math.cos(a) + 0.008, 3.0 + 0.2 * math.sin(a) + 0.008), show=80)
    beam('p_paint_k', (cx1 - 0.13, ya + 6.0, 3.0), (cx1 - 0.13, ya + 6.0 - 0.12, 3.06), 0.012, show=80)
    beam('p_paint_k', (cx1 - 0.132, ya + 6.0, 3.0), (cx1 - 0.132, ya + 6.0 + 0.05, 3.18), 0.008, show=80)
    # THE RAISED ACCESS FLOOR: 600 mm tiles (their joints), perforated air tiles before the panels, a skirting
    for k in range(int((cx1 - cx0) / 0.6) + 1): box('p_tilejoint', (cx0 + k * 0.6 - 0.004, ya + 0.1, TOP + 0.021), (cx0 + k * 0.6 + 0.004, yb - 0.1, TOP + 0.024), show=80)
    for k in range(int((yb - ya) / 0.6) + 1): box('p_tilejoint', (cx0, ya + 0.1 + k * 0.6 - 0.004, TOP + 0.021), (cx1, ya + 0.1 + k * 0.6 + 0.004, TOP + 0.024), show=80)
    for k in range(0, int((yb - ya - 4.0) / 0.6), 4): box('p_grate', (cx0 + 0.9, ya + 3.1 + k * 0.6, TOP + 0.021), (cx0 + 1.5, ya + 3.7 + k * 0.6, TOP + 0.025), show=80)
    for (a2, b2) in (((cx0, ya + 0.1), (cx0, yb - 0.1)), ((cx1, ya + 0.1), (cx1, yb - 0.1)), ((cx0, ya + 0.12), (cx1, ya + 0.12)), ((cx0, yb - 0.12), (cx1, yb - 0.12))):
        box('p_panel_d', (min(a2[0], b2[0]) - 0.01, min(a2[1], b2[1]) - 0.01, 0.0), (max(a2[0], b2[0]) + 0.01, max(a2[1], b2[1]) + 0.01, 0.1), show=80)
    # cable trays over the panels' tops (behind a ceiling slot) and the ceiling's air grilles
    for k in range(5): box('p_grate', (cx0 + 6.8, ya + 3.0 + k * 7.5, c - 0.02), (cx0 + 7.4, ya + 3.6 + k * 7.5, c - 0.005), bottom=True, top=False, show=80)
    sign('p_screen', 'p_paint_k', 'UNIT 1  100 PCT', (cx1 - 0.13, ya + 2.6, 2.95), (-1, 0), 0.1)
    sign('p_paint_w', 'p_paint_k', 'MAIN CONTROL ROOM', (cw + 0.12, ROOMS[2][3] - 2.0, 2.25), (1, 0), 0.11, show=80) if False else None

    # THE BATTERY ROOM: racks of cells on two tiers, an eye wash, the hydrogen warning
    zone('ia_batt')
    ya, yb = ROOMS[3][0], ROOMS[3][1]
    for xa in (X0 + 0.3, -53.0, -50.2):
        box('p_steel_b', (xa, ya + 4.0, 0.0), (xa + 1.2, yb - 4.0, 0.08), show=80)
        for zz in (0.3, 1.1):
            box('p_steel_b', (xa, ya + 4.0, zz - 0.05), (xa + 1.2, yb - 4.0, zz), show=80)
            for i in range(int((yb - ya - 8.0) / 0.3)):
                yy = ya + 4.0 + i * 0.3
                box('p_cell', (xa + 0.05, yy + 0.02, zz), (xa + 1.15, yy + 0.27, zz + 0.45), bottom=False, show=80)      # a row of three cells            for j in range(3): beam('p_paint_r', (xa + 0.12 + j * 0.38, ya + 4.0, zz + 0.47), (xa + 0.12 + j * 0.38, yb - 4.0, zz + 0.47), 0.03, show=80)
        collide((xa, ya + 4.0, 0.0), (xa + 1.2, yb - 4.0, 1.6))
    sign('p_paint_y', 'p_paint_k', 'NO NAKED FLAMES', (X0 + 0.03, ya + 2.0, 2.4), (1, 0), 0.1)
    box('p_paint_g', (cw - 0.6, yb - 1.4, 0.9), (cw - 0.2, yb - 0.9, 1.1), show=80)


def screen_quad(g, a, b, c, d, cell, forward=True):
    """A screen showing a cell of the screens' atlas (tools/power/make_station_tex.py: 4 x 2 cells of 512^2): a -> b ->
    c -> d counter-clockwise seen from its front, a its lower left."""
    u0, v0 = (cell % 4) / 4.0, (cell // 4) / 2.0
    uv = ((u0, v0 + 0.5), (u0 + 0.25, v0 + 0.5), (u0 + 0.25, v0), (u0, v0))
    if forward: quad_uv(g, a, b, c, d, uv, 80)
    else: quad_uv(g, b, a, d, c, (uv[0], uv[1], uv[2], uv[3]), 80)


def chair(x, y, face, z=0.0):
    """An operator's chair: a five-star base on casters, a gas lift, the seat, the back with its headrest, armrests."""
    fx, fy = face
    for k in range(5):
        a = TAU * k / 5
        beam('p_paint_k', (x, y, z + 0.08), (x + 0.32 * math.cos(a), y + 0.32 * math.sin(a), z + 0.05), 0.04, show=80)
        ball('p_paint_k', (x + 0.32 * math.cos(a), y + 0.32 * math.sin(a), z + 0.03), 0.03, 6, 3, show=80)
    rx, ry = -fy, fx
    for s in (-1, 1):
        ax_, ay_ = x + rx * s * 0.27, y + ry * s * 0.27
        beam('p_paint_k', (ax_, ay_, z + 0.5), (ax_, ay_, z + 0.68), 0.03, show=80)
        box('p_paint_k', (ax_ - 0.03 - abs(fx) * 0.12, ay_ - 0.03 - abs(fy) * 0.12, z + 0.68), (ax_ + 0.03 + abs(fx) * 0.12, ay_ + 0.03 + abs(fy) * 0.12, z + 0.71), show=80)
    hx, hy = x - fx * 0.29, y - fy * 0.29
    box('p_fabric', (hx - 0.03 - abs(fy) * 0.12, hy - 0.03 - abs(fx) * 0.12, z + 1.2), (hx + 0.03 + abs(fy) * 0.12, hy + 0.03 + abs(fx) * 0.12, z + 1.36), show=80)
    cyl('p_steel', (x, y, z + 0.08), (x, y, z + 0.45), 0.03, 6, show=80)
    box('p_fabric', (x - 0.25, y - 0.25, z + 0.45), (x + 0.25, y + 0.25, z + 0.52), bottom=True, show=80)
    bx, by = x - fx * 0.24, y - fy * 0.24
    box('p_fabric', (bx - 0.04 - abs(fy) * 0.2, by - 0.04 - abs(fx) * 0.2, z + 0.55), (bx + 0.04 + abs(fy) * 0.2, by + 0.04 + abs(fx) * 0.2, z + 1.15), show=80)


# ================================================================== the shells' colliders (the hall and the annex are no longer solid boxes)
def hall_colliders():
    x0, y0, x1, y1, h = HALL
    ax0, ay0, ax1, ay1, ah = ANNEX
    ds = HALL_DOOR_S; dw = HALL_DOOR_W
    col_wall((x0, y0), (x1, y0), 0.0, h, [(ds[0] - ds[1] / 2 - x0, ds[0] + ds[1] / 2 - x0)])                  # south, with its door
    col_wall((x1, y0), (x1, y1), 0.0, h)
    col_wall((x1, y1), (x0, y1), 0.0, h)
    col_wall((x0, y0), (x0, y1), 0.0, h, [(dw[0] - dw[1] / 2 - y0, dw[0] + dw[1] / 2 - y0)])                  # west, the door to the annex
    collide((x0, y0, h - 0.3), (x1, y1, h + 2.4))                                                            # the roof
    for (yy) in (ds[0],): pass
    # the annex: outer walls (the west one with its door), the corridor's wall with the rooms' doors, the rooms' walls, the floor over
    col_wall((ax0, ay0), (ax1, ay0), 0.0, ah)
    col_wall((ax0, ay1), (ax1, ay1), 0.0, ah)
    col_wall((ax0, ay0), (ax0, ay1), 0.0, ah, [(ANNEX_DOOR[0] - ANNEX_DOOR[1] / 2 - ay0, ANNEX_DOOR[0] + ANNEX_DOOR[1] / 2 - ay0)])
    col_wall((CORR_X, ay0), (CORR_X, ay1), 0.0, ANNEX_CEIL, [(d - 0.6 - ay0, d + 0.6 - ay0) for (_, _, _, d) in ROOMS], 0.2)
    for (ya, yb, nm, d) in ROOMS[1:]: col_wall((ax0, ya), (CORR_X, ya), 0.0, ANNEX_CEIL, (), 0.2)
    # (round 3) the upper floor solid but for the upper lobby (y UP_Y .. north, 3.6 .. 6.8) and the stair's opening
    collide((ax0, ay0, ANNEX_CEIL), (ax1, UP_Y, ah))
    collide((ax0, UP_Y, UP_CEIL), (ax1, ay1, ah))
    collide((ax0, UP_Y, ANNEX_CEIL - 0.2), (CORR_X - 0.1, ay1, ANNEX_CEIL))
    collide((CORR_X - 0.1, UP_STAIR_TOP, ANNEX_CEIL - 0.2), (ax1, ay1, ANNEX_CEIL))


def build_insides():
    hall_inside()
    annex_inside()
    hall_colliders()

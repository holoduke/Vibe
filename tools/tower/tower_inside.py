# THE TOWER'S INSIDE (2026-12-13; run by make_tower.py - everything here lives in its globals): six real lift doors in
# the lobby (two working lifts, four locked), a mail wall, and ONE FLOOR up the shaft - floor 33, 132 m up: the lift
# landing, a corridor with apartment doors, and Ritler's apartment behind five bays of real glass on the north face.
#
# THE TWIST: floor 33 is turned 18 degrees, and colliders are boxes square to the world. So the floor's rooms are
# built SQUARE TO THE WORLD inside the turned plate (lift hall, corridor, the apartment's three inner walls); only the
# apartment's window wall is the facade itself - a slanted line, its collider a row of small boxes.
# THE LIFT: there is a car at the lobby and a car at the floor in each working shaft (same plan, 132.000 m apart);
# nothing moves under anybody - the game carries whoever stands in a shut car to the same spot of the other
# (engine/tower.h, vk_engine/places/tower.cpp). Doors: the kit's `lift` leaves, a landing pair and a car pair a stop.
# SETS: `hall.*` (the floor's hall, corridor and cars) and `apt.*` (the apartment's furniture) are drawn only near
# (tower.col `zone`); the apartment's SHELL (floor, ceiling, walls, sill) has no set - it is what the glass shows
# from outside at any distance, lit at night.
# Blender frame as make_tower.py: X east, Y north, Z up; the tower's axis at (TX, TY).
APT_F = 33                                   # the floor
Z0 = APT_F * FLOOR                           # 132.0: its slab's level, as the lobby's 0.0
FLZ = Z0 + FL                                # its finished floor
APT_BAYS = set(range(17, 22))                # the north face's bays 1..5 (posts 1..6): real glass
LIFT_Y = [-17.5, -13.9, -10.3, 10.3, 13.9, 17.5]     # the six fronts' south edges (each 2.2 m wide)
LIFT_ON = (2, 3)                             # the two working lifts (either side of the desk); 3 is the story's
CAR_D = 2.6                                  # the slab the fronts stand in / a car's depth
HALL_TOP = Z0 + 3.0
APT_TOP = Z0 + 3.8
ANCH = []                                    # (name, x, y, z, fx, fy)
ZONES_IN = []                                # (set, lo, hi, metres)
LIFTS = []                                   # (lift, stop, x, y, z): a car's middle on its floor
LAMPS_IN = []                                # (x, y, z, strength[, words]): the upper floor's and the cars' lamps; words: 'spot dx dy dz in out' (game axes), 'night' (off by day: the apartment's - its glass shows them from outside)
BEDS = []                                    # (mid, head, width)
SIGNS = []                                   # (shaft, stop, kind 0 landing 1 over the car's door 2 the car's panel, centre, outward normal (x, y), w, h): the floor indicators
BTNS = []                                    # (shaft, stop, kind 0 call 1 the car's panel, the floor it asks for (-1: not served), centre, outward normal (x, y))


def anchor(name, x, y, z, fx, fy): ANCH.append((name, x, y, z, fx, fy))


def _solid(g, pts):
    """A six-sided solid from its eight corners (0..3 one end, 4..7 the other, in the same order round): each face turned
    to face away from the solid's middle."""
    c = sum((Vector(p) for p in pts), Vector((0, 0, 0))) / 8.0
    for f in ((0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)):
        a, b, cc, d = [Vector(pts[k]) for k in f]
        n = (b - a).cross(cc - a)
        if n.dot((a + b + cc + d) / 4.0 - c) < 0.0: a, b, cc, d = d, cc, b, a
        quad(g, a, b, cc, d)


def apt_bay(a0, b0, b1, a1, last):
    """ONE BAY OF THE APARTMENT'S WINDOW ("aptfix" 2026-12-14; the owner: "one big window - can it be more like a frame?").
    a0, b0: the pane's foot at its two posts (the spandrel's top), b1, a1: its head (the slab above) - the facade's own
    quad, which leans with the tower's twist. The glass is THREE PANES, split where the facade's two sunshade blades
    cross the bay outside (z0 + 2.05 and + 3.05: the shader's windows of the neighbouring bays have that subdivision,
    one pane per bay between the fins), and on the room's side a bronze frame (g_t_frame, the fins' metal): a mullion
    7 cm wide and 8 cm deep at each post, transoms 7 cm high and 6 cm deep behind the blades, a head under the ceiling,
    a bottom rail on the sill, and in the top light an opening sash (a frame inside the frame, a handle). All of it 5 mm
    behind the glass's plane (never in it). Shell geometry (no set): the glass shows it from outside too."""
    a0, b0, b1, a1 = Vector(a0), Vector(b0), Vector(b1), Vector(a1)
    z0, zt = a0.z, a1.z
    zf = Z0 + 0.0                                           # (the storey's slab: the blades are at zf + 2.05 / 3.05)
    def L(foot, head, z): return foot + (head - foot) * ((z - z0) / (zt - z0))
    t = (b0 - a0); t.z = 0.0; t.normalize()
    nin = Vector((t.y, -t.x, 0.0))
    if nin.dot(Vector((TX, TY, 0.0)) - Vector((a0.x, a0.y, 0.0))) < 0.0: nin = -nin
    cuts = [z0, zf + 2.075, zf + 3.075, zt]
    for k in range(3):                                      # the panes
        quad2('g_t_glass', L(a0, a1, cuts[k]), L(b0, b1, cuts[k]), L(b0, b1, cuts[k + 1]), L(a0, a1, cuts[k + 1]))
    G_ = 'g_t_frame'
    def piece(u0, u1, za, zb, d0, d1):
        """A bar from u0 to u1 metres along the bay (from post a), za..zb high, d0..d1 in from the glass."""
        pts = []
        for z in (za, zb):
            for (u, d) in ((u0, d0), (u1, d0), (u1, d1), (u0, d1)):
                base = L(a0, a1, z) + (L(b0, b1, z) - L(a0, a1, z)) * (u / W)
                pts.append(base + nin * d)
        _solid(G_, [pts[0], pts[1], pts[2], pts[3], pts[4], pts[5], pts[6], pts[7]])
    W = (b0 - a0).length
    zlo, ztop = z0 - 0.01, APT_TOP + 0.02                  # (into the sill's ledge and through the ceiling: no face in theirs)
    piece(-0.035, 0.035, zlo, ztop, 0.005, 0.085)           # the mullion at post a
    if last: piece(W - 0.035, W + 0.035, zlo, ztop, 0.005, 0.085)
    piece(0.0, W, zlo, z0 + 0.06, 0.005, 0.065)             # the bottom rail
    for zc in (zf + 2.075, zf + 3.075):                     # the transoms
        piece(0.0, W, zc - 0.035, zc + 0.035, 0.005, 0.065)
    piece(0.0, W, APT_TOP - 0.07, ztop, 0.005, 0.07)        # the head
    # the top light's opening sash: its frame 4 cm, 2 cm proud of the frame's plane, a lever at its foot's middle
    s0, s1 = zf + 3.11, APT_TOP - 0.07
    m = 0.06
    piece(0.035 + m, W - 0.035 - m, s0, s0 + 0.04, 0.005, 0.045); piece(0.035 + m, W - 0.035 - m, s1 - 0.04, s1, 0.005, 0.045)
    piece(0.035 + m, 0.075 + m, s0, s1, 0.005, 0.045); piece(W - 0.075 - m, W - 0.035 - m, s0, s1, 0.005, 0.045)
    piece(0.5 * W - 0.06, 0.5 * W + 0.06, s0 + 0.005, s0 + 0.025, 0.045, 0.06)


def post(k, z): return plan(z)[16 + k][0]    # the north face's post k at height z


XA0, XA1 = post(6, Z0 + 2.0).x, post(1, Z0 + 2.0).x      # the apartment's west and east walls: at the posts


def fy(x, z):
    """The north facade's y at x, height z (the straight line through posts 6 and 1 there)."""
    a, b = post(6, z), post(1, z)
    return a.y + (x - a.x) * (b.y - a.y) / (b.x - a.x)


def lift_car(k, zb, st, stop):
    """A car in shaft k with its floor's slab at zb: 2.0 x 2.3 m inside, 2.4 m high. st: the set's prefix."""
    y0 = LIFT_Y[k]; xb, xf = CORE - CAR_D, CORE
    fz = zb + FL
    box(st + 'g_t_stone', (xb, y0, fz - 0.03), (xf, y0 + 2.2, fz))                                  # its floor
    box(st + 'g_l_panel', (xb, y0, fz), (xb + 0.04, y0 + 2.2, fz + 2.41))                           # back
    box(st + 'g_l_panel', (xb, y0, fz), (xf - 0.28, y0 + 0.04, fz + 2.41))                          # sides
    box(st + 'g_l_panel', (xb, y0 + 2.16, fz), (xf - 0.28, y0 + 2.2, fz + 2.41))
    # (on floor 33 the ceiling stops at the hall wall: its underside and the wall's lintel over the doorway were one plane
    #  - "aptfix" 2026-12-14, a flicker over the doors; the lobby's car has no lintel there, only the slab 18 cm higher)
    box(st + 'g_ceiling', (xb, y0, fz + 2.41), (xf - (0.2 if st else 0.0), y0 + 2.2, fz + 2.45))
    box(st + 'g_l_ceil', (xb + 0.6, y0 + 0.5, fz + 2.39), (xf - 0.8, y0 + 1.7, fz + 2.41))           # a lit ceiling panel (tower2: a soft diffuser, not a flare over his head in the scene)
    box(st + 'g_l_mirror', (xb + 0.04, y0 + 0.25, fz + 0.95), (xb + 0.05, y0 + 1.95, fz + 2.25))    # the mirror
    for (a, b) in (((xb + 0.10, y0 + 0.15), (xb + 0.10, y0 + 2.05)), ((xb + 0.3, y0 + 0.10), (xf - 0.6, y0 + 0.10)), ((xb + 0.3, y0 + 2.10), (xf - 0.6, y0 + 2.10))):
        cyl(st + 'g_t_brass', (a[0], a[1], fz + 0.9), (b[0], b[1], fz + 0.9), 0.02, 8)             # the handrail
    # a kick band along the back and the two side walls, 1.2 cm proud of them (2026-12-14, "liftfeet"; the owner: "in the scene where
    # Ritler walks out of the lift, he is standing with his feet inside the ground" - it was ONE box over the whole car's floor,
    # 10 cm high: the car's floor as drawn stood 10 cm over the floor he stands on, a brass plate up to his ankles)
    box(st + 'g_t_brass', (xb + 0.04, y0 + 0.04, fz), (xb + 0.052, y0 + 2.16, fz + 0.1))
    box(st + 'g_t_brass', (xb + 0.04, y0 + 0.04, fz), (xf - 0.3, y0 + 0.052, fz + 0.1))
    box(st + 'g_t_brass', (xb + 0.04, y0 + 2.148, fz), (xf - 0.3, y0 + 2.16, fz + 0.1))
    # the panel beside the door: a floor indicator, the floor's buttons
    box(st + 'g_black', (xf - 0.6, y0 + 0.04, fz + 0.95), (xf - 0.32, y0 + 0.06, fz + 1.75))
    box(st + 'g_lcd', (xf - 0.55, y0 + 0.06, fz + 1.55), (xf - 0.37, y0 + 0.065, fz + 1.7))
    SIGNS.append((k, stop, 2, (xf - 0.46, y0 + 0.066, fz + 1.625), (0.0, 1.0), 0.18, 0.15))
    for j in range(4): box(st + ('g_key' if j == (0 if stop == 0 else 3) else 'g_metal'), (xf - 0.5, y0 + 0.06, fz + 1.02 + j * 0.12), (xf - 0.42, y0 + 0.068, fz + 1.10 + j * 0.12))
    for j in range(4):      # (the buttons as the game knows them: the bottom one the lobby, the top one floor 33, the two between not served)
        BTNS.append((k, stop, 1, 0 if j == 0 else 1 if j == 3 else -1, (xf - 0.46, y0 + 0.069, fz + 1.06 + j * 0.12), (0.0, 1.0)))
    box(st + 'g_lcd', (xf - 0.24, y0 + 0.8, fz + 2.2), (xf - 0.235, y0 + 1.4, fz + 2.34))           # over the door, inside
    SIGNS.append((k, stop, 1, (xf - 0.241, y0 + 1.1, fz + 2.27), (-1.0, 0.0), 0.6, 0.14))
    LAMPS_IN.append((xb + 1.2, y0 + 1.1, fz + 2.2, 0.6))      # (tower2: 0.9 lit his head too hard in the scene)
    # the doors: a landing pair in the front's face, the car's pair 14 cm behind it
    for x in (xf - 0.05, xf - 0.19):
        put_pair('lift', 'l', 0, (x, y0 + 1.1, fz), 90.0, 1.1, 2.41, 1.07, 1.3, 5.0, 'steel')
    LIFTS.append((k, stop, xb + 1.25, y0 + 1.1, fz))


def lift_front(g, k, zb, working):
    """A front's dressing on the landing side: a brass frame, the indicator over it, the call plate."""
    y = LIFT_Y[k]; fz = zb + FL
    box(g + 'g_t_brass', (CORE, y - 0.12, fz), (CORE + 0.10, y, fz + 2.53))
    box(g + 'g_t_brass', (CORE, y + 2.2, fz), (CORE + 0.10, y + 2.32, fz + 2.53))
    box(g + 'g_t_brass', (CORE, y - 0.12, fz + 2.41), (CORE + 0.10, y + 2.32, fz + 2.53))
    box(g + 'g_lcd', (CORE + 0.02, y + 0.85, fz + 2.63), (CORE + 0.06, y + 1.35, fz + 2.78))
    if working: SIGNS.append((k, 0 if zb < 1.0 else 1, 0, (CORE + 0.061, y + 1.1, fz + 2.705), (1.0, 0.0), 0.5, 0.15))
    box(g + 'g_t_brass', (CORE + 0.02, y + 2.5, fz + 0.83), (CORE + 0.07, y + 2.62, fz + 1.08))
    box(g + ('g_key' if working else 'g_metal'), (CORE + 0.07, y + 2.53, fz + 0.93), (CORE + 0.078, y + 2.59, fz + 0.99))      # the call button (a steel key: tower.cpp lights it amber when pressed - 2026-12-14, "duffel4")
    if working: BTNS.append((k, 0 if zb < 1.0 else 1, 0, 0 if zb < 1.0 else 1, (CORE + 0.079, y + 2.56, fz + 0.96), (1.0, 0.0)))


def lobby_core():
    """The lobby's core: the solid block behind, and before it a slab 2.6 m deep that the six fronts are cut in -
    behind two of them a car, behind four a dark recess of half a metre and a locked pair of doors."""
    xb = CORE - CAR_D
    box('g_t_stone', (LX0 + 0.3, LY0 + 0.3, FL), (xb, LY1 - 0.3, CEIL), col=True)
    edges = [LY0 + 0.3]
    for y in LIFT_Y: edges += [y, y + 2.2]
    edges.append(LY1 - 0.3)
    for i in range(0, len(edges), 2):                      # the slab between the fronts
        box('g_t_stone', (xb, edges[i], FL), (CORE, edges[i + 1], CEIL), col=True)
    for k, y in enumerate(LIFT_Y):
        box('g_t_stone', (xb, y, 2.63), (CORE, y + 2.2, CEIL), col=True)                           # over the doorway
        lift_front('', k, 0.0, k in LIFT_ON)
        if k in LIFT_ON: lift_car(k, 0.0, '', 0)
        else:
            box('g_black', (xb, y, FL), (CORE - 0.5, y + 2.2, 2.63), col=True)                     # the recess's back
            box('g_black', (CORE - 0.5, y, FL - 0.02), (CORE, y + 2.2, FL))
            put_pair('lift', 'l', LOCKED, (CORE - 0.05, y + 1.1, FL), 90.0, 1.1, 2.41, 1.07, 1.3, 0.0, 'steel')
    # a brass inlay before the lifts, each side: the lift lobby
    for (a, b) in ((LIFT_Y[0] - 0.4, LIFT_Y[2] + 2.6), (LIFT_Y[3] - 0.4, LIFT_Y[5] + 2.6)):
        box('g_t_brass', (CORE + 2.6, a, FL), (CORE + 2.66, b, FL + 0.006))
    # THE MAIL WALL: a bank of brass boxes on the core's face north of the lifts, 5 wide and 8 high, a slot and a
    # number plate each, a parcel shelf under it
    my0, mz0 = 20.3, FL + 0.55
    box('g_t_stone', (CORE, my0 - 0.08, FL), (CORE + 0.34, my0 + 2.08, mz0))
    box('g_t_frame', (CORE, my0 - 0.06, mz0), (CORE + 0.30, my0 + 2.06, mz0 + 1.72))
    for i in range(5):
        for j in range(8):
            y = my0 + 0.02 + i * 0.40; z = mz0 + 0.04 + j * 0.205
            box('g_t_brass', (CORE + 0.30, y, z), (CORE + 0.315, y + 0.36, z + 0.185))
            box('g_black', (CORE + 0.315, y + 0.06, z + 0.12), (CORE + 0.318, y + 0.30, z + 0.135))
            box('g_metal', (CORE + 0.315, y + 0.14, z + 0.03), (CORE + 0.318, y + 0.22, z + 0.07))
    text('g_t_brass', 'MAIL', 0.22, (CORE + 0.31, my0 + 1.0, mz0 + 1.8), 'E', depth=0.02)
    collide((CORE, my0 - 0.08, FL), (CORE + 0.34, my0 + 2.08, mz0 + 1.72))


def room_door(st, design, flags, x, y, z, yaw, w, h, travel, paint='door_in'):
    put_door(design, 's', flags, (x, y, z), yaw, w, h, travel, 0.9, 0.0, paint, 1)


def corridor_detail(H, hx0, hx1, hy0, hy1, cx0, cx1, cy0, cy1):
    """FLOOR 33'S HALL AND CORRIDOR, IN DETAIL (2026-12-13, agent "tower3"; the owner: "make the corridor on floor 33 much
    more highly detailed, with better lighting and objects"). On every wall face the walker sees: a skirting, a wainscot
    of oak panels to 0.95 m with stiles and a chair rail; casings round the flats' doors, a peephole on each locked leaf,
    a bell push; a cove under the ceiling with a line of light; downlights down the middle with REAL spot lamps (their
    pools on the runner), brass sconces with lit shades (small lamps); a runner with a border; pictures; a bench and
    plants in the lift hall; a second console with a lamp; an extinguisher cabinet; the exit sign over the stair door.
    All in the set `hall` (drawn within 60 m: its zone). There is no window at the corridor's end: both ends are
    neighbours' flats (the floor's plan), so none is faked."""
    FL0, TOP = FLZ, HALL_TOP
    # the faces the walker sees: (axis of the plane, its coordinate, the walked side +1 / -1, from, to, openings)
    lifts = [(LIFT_Y[k] - 0.15, LIFT_Y[k] + 2.75) for k in LIFT_ON]
    stair = (hx0 + 1.2, hx0 + 2.2)
    doors_e = [(-9.5, -8.5), (-3.5, -2.5), (2.5, 3.5)]
    doors_s = [(TX - 0.5, TX + 0.5), (TX + 4.0, TX + 5.0)]
    service = (11.1, 12.1)
    ritler = (TX - 2.88, TX - 1.12)
    faces = [('x', hx0, 1, hy0, hy1, lifts), ('y', hy0, 1, hx0, hx1, [stair]), ('x', hx1, -1, hy0, cy0, doors_e),
             ('y', cy0, 1, hx1, cx1, doors_s), ('x', cx1, -1, cy0, cy1, [service]), ('y', hy1, -1, hx0, cx1, [ritler])]

    def wb(fc, g, a, b, z0, z1, d0, d1, col=False):
        """A box on face fc from a to b along it, z0..z1 high, d0..d1 out from the wall into the walked space."""
        ax, c, s = fc[0], fc[1], fc[2]
        if ax == 'x': box(g, (c + s * d0, a, z0), (c + s * d1, b, z1), col)
        else: box(g, (a, c + s * d0, z0), (b, c + s * d1, z1), col)

    def at(fc, a, d, z):
        ax, c, s = fc[0], fc[1], fc[2]
        return (c + s * d, a, z) if ax == 'x' else (a, c + s * d, z)

    def facing(fc):      # (the way letters on it look: text's `face`)
        return ('E' if fc[2] > 0 else 'W') if fc[0] == 'x' else ('N' if fc[2] > 0 else 'S')

    def runs(lo, hi, gaps, m):
        out, cur = [], lo
        for (a, b) in sorted(gaps):
            if a - m > cur + 0.05: out.append((cur, a - m))
            cur = max(cur, b + m)
        if hi > cur + 0.05: out.append((cur, hi))
        return out

    for fc in faces:
        ax, c, s, lo, hi, gaps = fc
        for (a, b) in runs(lo, hi, gaps, 0.10):
            wb(fc, H + 'g_h_trim', a, b, FL0, FL0 + 0.13, 0.0, 0.018)                      # the skirting
            wb(fc, H + 'g_h_wains', a, b, FL0 + 0.13, FL0 + 0.93, 0.0, 0.008)              # the wainscot's panels
            wb(fc, H + 'g_h_trim', a, b, FL0 + 0.93, FL0 + 0.99, 0.0, 0.03)                # the chair rail
            wb(fc, H + 'g_h_trim', a, b, FL0 + 0.99, FL0 + 1.005, 0.0, 0.018)
            n = max(1, int(round((b - a) / 1.15)))
            for i in range(n + 1):                                                          # stiles between the panels
                u = a + (b - a) * i / n
                wb(fc, H + 'g_h_trim', max(a, u - 0.03), min(b, u + 0.03), FL0 + 0.13, FL0 + 0.93, 0.0, 0.016)
            for i in range(n):                                                              # a moulding inside each panel
                u0, u1 = a + (b - a) * i / n + 0.12, a + (b - a) * (i + 1) / n - 0.12
                if u1 - u0 < 0.15: continue
                for (zz0, zz1) in ((FL0 + 0.25, FL0 + 0.265), (FL0 + 0.80, FL0 + 0.815)):
                    wb(fc, H + 'g_h_trim', u0, u1, zz0, zz1, 0.0, 0.013)
                for uu in (u0, u1 - 0.015):
                    wb(fc, H + 'g_h_trim', uu, uu + 0.015, FL0 + 0.25, FL0 + 0.815, 0.0, 0.013)
        # the cove: a ledge round the ceiling, a line of light along its lip (not over the lifts' indicators)
        for (a, b) in (runs(lo, hi, gaps, 0.0) if ax == 'x' and c == hx0 else [(lo, hi)]):
            wb(fc, H + 'g_ceiling', a, b, TOP - 0.30, TOP - 0.22, 0.0, 0.26)
            wb(fc, H + 'g_h_trim', a, b, TOP - 0.31, TOP - 0.21, 0.24, 0.27)
            wb(fc, H + 'g_h_cove', a, b, TOP - 0.215, TOP - 0.205, 0.05, 0.22)            # (the hidden strip: a glow seen past the lip)
            wb(fc, H + 'g_h_cove', a, b, TOP - 0.316, TOP - 0.31, 0.245, 0.265)           # (its line under the lip)
        # casings round the flats' doors, a peephole on the leaf, a bell push (not the lifts', not Ritler's pair: it has a frame)
        if gaps is lifts or gaps == [ritler]: continue
        for (a, b) in gaps:
            hh = 2.1
            wb(fc, H + 'g_h_trim', a - 0.09, a + 0.005, FL0, FL0 + hh + 0.09, 0.0, 0.028)
            wb(fc, H + 'g_h_trim', b - 0.005, b + 0.09, FL0, FL0 + hh + 0.09, 0.0, 0.028)
            wb(fc, H + 'g_h_trim', a - 0.11, b + 0.11, FL0 + hh + 0.09, FL0 + hh + 0.13, 0.0, 0.034)      # (the head, a cornice over it)
            p0, p1 = at(fc, 0.5 * (a + b), -0.082, FL0 + 1.52), at(fc, 0.5 * (a + b), -0.070, FL0 + 1.52)
            cyl(H + 'g_t_brass', p0, p1, 0.011, 10)                                          # the peephole
            wb(fc, H + 'g_t_brass', b + 0.18, b + 0.25, FL0 + 1.10, FL0 + 1.20, 0.0, 0.008)  # the bell push
            cyl(H + 'g_black', at(fc, b + 0.215, 0.008, FL0 + 1.15), at(fc, b + 0.215, 0.014, FL0 + 1.15), 0.012, 10)

    # THE RUNNER: a deep red carpet with a gold border down the hall and along the corridor
    def runner(x0, y0, x1, y1):
        box(H + 'g_h_runner', (x0, y0, FL0), (x1, y1, FL0 + 0.006))
        bw = 0.10
        for (a, b) in (((x0, y0), (x1, y0 + bw)), ((x0, y1 - bw), (x1, y1)), ((x0, y0), (x0 + bw, y1)), ((x1 - bw, y0), (x1, y1))):
            box(H + 'g_h_runb', (a[0], a[1], FL0 + 0.006), (b[0], b[1], FL0 + 0.008))
    runner(hx0 + 0.55, hy0 + 0.5, hx1 - 0.55, cy1 - 0.55)
    runner(hx1 - 0.55, cy0 + 0.55, cx1 - 0.5, cy1 - 0.55)

    # DOWNLIGHTS: a trim and a lens flush in the ceiling, each a REAL spot lamp straight down (its pool on the runner)
    spots = [(hx0 + 1.75, y) for y in (-12.0, -9.6, -7.2, -4.8, -2.4, 0.0, 2.4, 4.8, 7.2, 9.6, 12.0)]
    spots += [(x, 0.5 * (cy0 + cy1)) for x in (TX - 3.5, TX - 1.3, TX + 0.9, TX + 3.1, TX + 5.3)]
    # (tower3b: every other one is a real lamp, the rest are lenses - 9 lamps, not 16: the lamp list's cost and its grain
    #  grow with the lamps in reach; the cone is wide and soft so the pools overlap)
    real = set(range(0, 11, 2)) | {11, 13, 15}
    for i, (x, y) in enumerate(spots):
        cyl(H + 'g_metal', (x, y, TOP - 0.012), (x, y, TOP), 0.095, 16)
        cyl(H + 'g_light', (x, y, TOP - 0.016), (x, y, TOP - 0.012), 0.06, 16)
        if i in real: LAMPS_IN.append((x, y, TOP - 0.10, 0.9, 'spot 0 -1 0 34 72'))
    # THE COVE'S WASH ("towerlight" 2026-12-14; the ceiling read dark by day and night - the downlights shine down, the dark
    # carpet sends little back): along the long walls, under the cove, a `wash` lamp aimed up and in - a light sprite
    # (no shadow ray, summed exactly: no grain) that lights the ceiling and the walls' tops as the cove's strip would
    for x in (TX - 3.0, TX, TX + 3.0, TX + 5.7):
        LAMPS_IN.append((x, cy1 - 0.15, TOP - 0.20, 0.3, 'spot 0 0.6 0.8 60 85', 'wash'))
        LAMPS_IN.append((x, cy0 + 0.15, TOP - 0.20, 0.3, 'spot 0 0.6 -0.8 60 85', 'wash'))
    for y in (11.0, 5.0, -1.0, -7.0, -12.5):
        LAMPS_IN.append((hx0 + 0.15, y, TOP - 0.20, 0.3, 'spot 0.8 0.6 0 60 85', 'wash'))
        LAMPS_IN.append((hx1 - 0.15, y, TOP - 0.20, 0.3, 'spot -0.8 0.6 0 60 85', 'wash'))

    # SCONCES: a brass plate, an arm, a lit fabric shade (emissive only)
    def sconce(fc, a):
        z = FL0 + 1.78
        wb(fc, H + 'g_t_brass', a - 0.05, a + 0.05, z - 0.12, z + 0.08, 0.0, 0.015)
        cyl(H + 'g_t_brass', at(fc, a, 0.015, z - 0.02), at(fc, a, 0.10, z - 0.02), 0.009, 8)
        cyl(H + 'g_h_shade', at(fc, a, 0.11, z - 0.08), at(fc, a, 0.11, z + 0.10), 0.085, 16, r1=0.065)
        # (no lamp of its own since tower3b: a lit shade, the downlights light the walls)
    F = {k: fc for k, fc in zip(('w', 's', 'e', 'cs', 'ce', 'n'), faces)}
    for y in (-6.0, -0.1, 4.9, 8.1): sconce(F['e'], y)
    for y in (-2.75, 2.75): sconce(F['w'], y)
    for x in (TX - 2.5, TX + 6.0): sconce(F['cs'], x)
    for x in (TX - 3.4, TX - 0.6, TX + 4.6): sconce(F['n'], x)

    # PICTURES: a frame, a pale mount, the canvas with fields of colour
    def picture(fc, a, zc, w, h, cols):
        wb(fc, H + 'g_t_frame', a - w / 2, a + w / 2, zc - h / 2, zc + h / 2, 0.0, 0.035)
        wb(fc, H + 'g_a_canvas', a - w / 2 + 0.05, a + w / 2 - 0.05, zc - h / 2 + 0.05, zc + h / 2 - 0.05, 0.0, 0.037)
        rnd = random.Random(int(a * 100) + int(zc * 10))
        for k, g in enumerate(cols):
            u0 = a - w / 2 + 0.12 + rnd.uniform(0.0, 0.3) * (w - 0.24)
            u1 = min(a + w / 2 - 0.12, u0 + rnd.uniform(0.25, 0.6) * (w - 0.24))
            v0 = zc - h / 2 + 0.12 + rnd.uniform(0.0, 0.4) * (h - 0.24)
            v1 = min(zc + h / 2 - 0.12, v0 + rnd.uniform(0.2, 0.6) * (h - 0.24))
            wb(fc, H + g, u0, u1, v0, v1, 0.0, 0.039 + 0.001 * k)
    picture(F['w'], -5.6, FL0 + 1.65, 1.1, 0.8, ('g_a_art2', 'g_a_art3'))
    picture(F['w'], 0.0, FL0 + 1.65, 1.4, 0.9, ('g_a_art1', 'g_a_art2', 'g_a_art3'))
    picture(F['w'], 5.6, FL0 + 1.65, 1.1, 0.8, ('g_a_art3', 'g_a_art1'))
    picture(F['e'], -5.0, FL0 + 1.65, 0.7, 0.55, ('g_a_art2',))
    picture(F['cs'], TX + 2.25, FL0 + 1.6, 1.2, 0.8, ('g_a_art1', 'g_a_art3'))
    picture(F['n'], TX + 2.0, FL0 + 1.75, 1.3, 0.85, ('g_a_art2', 'g_a_art1'))

    # A CONSOLE on the corridor's north wall under the picture: a top, two legs, a lamp, a bowl
    cxm = TX + 2.0
    box(H + 'g_a_wood', (cxm - 0.8, hy1 - 0.38, FL0 + 0.74), (cxm + 0.8, hy1 - 0.02, FL0 + 0.79))
    for x in (cxm - 0.72, cxm + 0.72):
        box(H + 'g_t_brass', (x - 0.025, hy1 - 0.33, FL0), (x + 0.025, hy1 - 0.28, FL0 + 0.74))
        box(H + 'g_t_brass', (x - 0.025, hy1 - 0.10, FL0), (x + 0.025, hy1 - 0.05, FL0 + 0.74))
    box(H + 'g_t_brass', (cxm - 0.72, hy1 - 0.33, FL0 + 0.12), (cxm + 0.72, hy1 - 0.28, FL0 + 0.15))
    collide((cxm - 0.8, hy1 - 0.38, FL0), (cxm + 0.8, hy1, FL0 + 0.79))
    cyl(H + 'g_t_brass', (cxm - 0.5, hy1 - 0.2, FL0 + 0.79), (cxm - 0.5, hy1 - 0.2, FL0 + 0.82), 0.07, 16)
    cyl(H + 'g_t_brass', (cxm - 0.5, hy1 - 0.2, FL0 + 0.82), (cxm - 0.5, hy1 - 0.2, FL0 + 1.15), 0.012, 8)
    cyl(H + 'g_h_shade', (cxm - 0.5, hy1 - 0.2, FL0 + 1.10), (cxm - 0.5, hy1 - 0.2, FL0 + 1.32), 0.16, 20, r1=0.11)
    cyl(H + 'g_a_pot', (cxm + 0.35, hy1 - 0.2, FL0 + 0.79), (cxm + 0.35, hy1 - 0.2, FL0 + 0.88), 0.09, 16, r1=0.16)

    # THE LIFT HALL'S BENCH on the east wall facing the lifts: an oak frame, a leather seat, a brass foot rail
    by0, by1 = -7.0, -5.0
    box(H + 'g_t_leather', (hx1 - 0.50, by0, FL0 + 0.40), (hx1 - 0.04, by1, FL0 + 0.48))
    box(H + 'g_a_wood', (hx1 - 0.52, by0 - 0.04, FL0 + 0.34), (hx1 - 0.02, by1 + 0.04, FL0 + 0.40))
    for y in (by0 - 0.02, by1 - 0.02):
        for x in (hx1 - 0.48, hx1 - 0.08):
            box(H + 'g_a_wood', (x - 0.025, y - 0.02, FL0), (x + 0.025, y + 0.06, FL0 + 0.34))
    box(H + 'g_t_brass', (hx1 - 0.47, by0, FL0 + 0.08), (hx1 - 0.43, by1, FL0 + 0.11))
    collide((hx1 - 0.52, by0 - 0.04, FL0), (hx1, by1 + 0.04, FL0 + 0.48))

    # PLANTS in tall pots at the hall's and the corridor's corners (planted by the game: garden.h)
    for (px, py) in ((hx1 - 0.42, hy0 + 0.45), (hx0 + 0.42, hy1 - 0.45), (cx1 - 0.42, cy1 - 0.45), (cx1 - 0.42, cy0 + 0.45)):
        cyl(H + 'g_a_pot', (px, py, FL0), (px, py, FL0 + 0.55), 0.20, 20, r1=0.26)
        cyl(H + 'g_a_pot', (px, py, FL0 + 0.55), (px, py, FL0 + 0.58), 0.275, 20)
        cyl(H + 'g_soil', (px, py, FL0 + 0.52), (px, py, FL0 + 0.555), 0.25, 20)
        collide((px - 0.28, py - 0.28, FL0), (px + 0.28, py + 0.28, FL0 + 0.58))
        POTS.append(('any', px, py, FL0 + 0.555, 0.24, True))

    # THE EXTINGUISHER CABINET on the core's face south of the lifts, and the EXIT sign over the stair door
    ey = 0.5 * (hy0 + lifts[0][0])
    wb(F['w'], H + 'g_h_red', ey - 0.30, ey + 0.30, FL0 + 0.85, FL0 + 1.75, 0.0, 0.14)
    wb(F['w'], H + 'g_black', ey - 0.25, ey + 0.25, FL0 + 0.90, FL0 + 1.62, 0.0, 0.142)
    cyl(H + 'g_h_red', at(F['w'], ey, 0.075, FL0 + 0.93), at(F['w'], ey, 0.075, FL0 + 1.42), 0.075, 16)
    cyl(H + 'g_black', at(F['w'], ey, 0.075, FL0 + 1.42), at(F['w'], ey, 0.075, FL0 + 1.50), 0.03, 10)
    wb(F['w'], H + 'g_line', ey - 0.25, ey + 0.25, FL0 + 1.64, FL0 + 1.73, 0.0, 0.142)
    text(H + 'g_h_red', 'FIRE', 0.07, at(F['w'], ey, 0.143, FL0 + 1.655), 'E', depth=0.004)
    sx = 0.5 * (stair[0] + stair[1])
    wb(F['s'], H + 'g_h_exit', sx - 0.26, sx + 0.26, FL0 + 2.30, FL0 + 2.48, 0.0, 0.05)
    text(H + 'g_line', 'EXIT', 0.11, at(F['s'], sx, 0.051, FL0 + 2.34), 'N', depth=0.004)


def apartment_floor():
    H = 'hall.'; A = 'apt.'
    hx0, hx1, hy0, hy1 = CORE, CORE + 3.5, -13.2, 13.6                 # the lift hall, north - south before the lifts
    cx0, cx1, cy0, cy1 = hx1, TX + 6.4, 9.6, 13.6                      # the corridor east from its north end
    ay0 = 13.8                                                         # the apartment's south wall (inner face)
    T = 0.2
    # ---- the two cars at this floor, their shafts' walls
    for k in LIFT_ON:
        y = LIFT_Y[k]; xb = CORE - CAR_D
        lift_car(k, Z0, H, 1)
        lift_front(H, k, Z0, True)
        for (lo, hi) in (((xb - T, y - T, Z0 - 0.3), (xb, y + 2.2 + T, HALL_TOP)), ((xb, y - T, Z0 - 0.3), (CORE, y, HALL_TOP)), ((xb, y + 2.2, Z0 - 0.3), (CORE, y + 2.2 + T, HALL_TOP)),
                         ((xb, y, FLZ + 2.45), (CORE, y + 2.2, HALL_TOP)), ((xb, y, Z0 - 0.3), (CORE, y + 2.2, FLZ - 0.03))):
            collide(lo, hi)
    # ---- the hall and the corridor: carpet, panelled walls, a lit cove, a skirting
    for (x0, y0, x1, y1) in ((hx0, hy0, hx1, hy1), (cx0, cy0, cx1, cy1)):
        box(H + 'g_h_carpet', (x0, y0, Z0 - 0.3), (x1, y1, FLZ), col=True)
        box(H + 'g_ceiling', (x0, y0, HALL_TOP), (x1, y1, HALL_TOP + 0.05))
    # walls (each a box outside the walked rectangle; doorways are cut by building the wall in pieces)
    def wall(x0, y0, x1, y1, gaps=(), axis='y', z1=HALL_TOP):
        """A wall box from (x0, y0) to (x1, y1) (20 cm thick already); gaps: (a, b) doorways 2.1 m high along `axis`."""
        lo, hi = (y0, y1) if axis == 'y' else (x0, x1)
        cur = lo
        for gp in sorted(gaps):
            a, b = gp[0], gp[1]; gh = gp[2] if len(gp) > 2 else 2.1
            # THE THRESHOLD ("aptfix" 2026-12-14; the owner: "a small gap between the floor of the room and the corridor - you
            # can see through it"): the carpet ends at the wall's face, the room's floor at its other face, and under a
            # doorway nothing was built across the wall's 20 cm - a slot to the void below. An oak saddle spans the wall
            # and 3 cm of each floor, 4 mm proud (never in a floor's plane), down to the slab's foot. (Not under a lift's
            # doorway: the car's floor runs under the wall there.)
            if gh <= 2.2:
                if axis == 'y': box(H + 'g_a_wood', (x0 - 0.03, a, Z0 - 0.3), (x1 + 0.03, b, FLZ + 0.004))
                else: box(H + 'g_a_wood', (a, y0 - 0.03, Z0 - 0.3), (b, y1 + 0.03, FLZ + 0.004))
            if axis == 'y':
                box(H + 'g_h_wall', (x0, cur, FLZ), (x1, a, z1), col=True); box(H + 'g_h_wall', (x0, a, FLZ + gh), (x1, b, z1), col=True)
            else:
                box(H + 'g_h_wall', (cur, y0, FLZ), (a, y1, z1), col=True); box(H + 'g_h_wall', (a, y0, FLZ + gh), (b, y1, z1), col=True)
            cur = b
        if axis == 'y': box(H + 'g_h_wall', (x0, cur, FLZ), (x1, hi, z1), col=True)
        else: box(H + 'g_h_wall', (cur, y0, FLZ), (hi, y1, z1), col=True)
    # the hall's west wall: the core's face, between and beside the two shafts' doorways
    wall(hx0 - T, hy0, hx0, hy1, [(LIFT_Y[k], LIFT_Y[k] + 2.2, 2.41) for k in LIFT_ON])      # (a lift's doorway is 2.41 m high)
    wall(hx0 - T, hy0 - T, hx1 + T, hy0, [(hx0 + 1.2, hx0 + 2.2)], 'x')                              # its south end: the stair door (locked)
    wall(hx1, hy0, hx1 + T, cy0, [(-9.5, -8.5), (-3.5, -2.5), (2.5, 3.5)])                           # its east wall: three flats' doors (locked)
    wall(hx0 - T, hy1, cx1 + T, hy1 + T, [(TX - 2.88, TX - 1.12, 2.18)], 'x')                       # (the opening is the frame's outside since "aptfix": its jambs' and head's faces lay in the wall's ends and lintel - the flicker round the door)                                # the north wall: Ritler's door (1.6 m: a pair of leaves - through 1.2 m the navmesh's walker, 35 cm round on 20 cm cells, does not pass)
    wall(cx0 + T, cy0 - T, cx1 + T, cy0, [(TX - 0.5, TX + 0.5), (TX + 4.0, TX + 5.0)], 'x')          # the corridor's south wall: two more flats
    wall(cx1, cy0, cx1 + T, cy1, [(11.1, 12.1)])                                                     # its east end: a service door
    # the doors: frames of the kit; every one but Ritler's is locked (a neighbour's flat: nothing is built behind it)
    room_door(H, 'steel', LOCKED, hx0 + 1.2, hy0 - 0.1, FLZ, 0.0, 1.0, 2.1, 100.0, 'steel')
    for y in (-9.5, -3.5, 2.5): room_door(H, 'room', LOCKED, hx1 + 0.1, y, FLZ, 90.0, 1.0, 2.1, -100.0, '#3a2a1c')
    for x in (TX - 0.5, TX + 4.0): room_door(H, 'room', LOCKED, x, cy0 - 0.1, FLZ, 0.0, 1.0, 2.1, -100.0, '#3a2a1c')
    room_door(H, 'steel', LOCKED, cx1 + 0.1, 11.1, FLZ, 90.0, 1.0, 2.1, -100.0, 'steel')
    put_pair('room', 's', NPC, (TX - 2.0, hy1 + 0.1, FLZ), 0.0, 0.8, 2.1, 100.0, 0.9, 0.0, '#3a2a1c')              # RITLER'S: a pair that opens into the flat
    for (a, b, za, zb) in ((TX - 2.88, TX - 2.8, FLZ, FLZ + 2.18), (TX - 1.2, TX - 1.12, FLZ, FLZ + 2.18), (TX - 2.88, TX - 1.12, FLZ + 2.1, FLZ + 2.18)):
        box(H + 'g_a_wood', (a, hy1 - 0.03, za), (b, hy1 + T + 0.03, zb), col=(zb - za > 1.0))          # its frame (the jambs collide: the wall's boxes stop at them)
    # number plates, a brass strip at hand height, cove lights, a console table and a plant pot by the lifts
    for (n, x, y, f) in (('3301', hx1 - 0.01, -9.0 + 0.9, 'W'), ('3302', hx1 - 0.01, -3.0 + 0.9, 'W'), ('3303', hx1 - 0.01, 3.0 + 0.9, 'W')):
        text(H + 'g_t_brass', n, 0.11, (x, y, FLZ + 1.55), f, depth=0.01)
    text(H + 'g_t_brass', '3304', 0.11, (TX - 2.0 + 0.95, hy1 - 0.01, FLZ + 1.55), 'S', depth=0.01)
    text(H + 'g_t_brass', '3305', 0.11, (TX + 0.0 - 0.9, cy0 + 0.01, FLZ + 1.55), 'N', depth=0.01)
    text(H + 'g_t_brass', '3306', 0.11, (TX + 4.5 - 0.9, cy0 + 0.01, FLZ + 1.55), 'N', depth=0.01)
    text(H + 'g_t_brass', '33', 0.3, (hx1 - 0.01, 6.5, FLZ + 1.9), 'W', depth=0.015)
    # (the ceiling's lights: downlights with real spot lamps, a cove, sconces - corridor_detail below; 2026-12-13
    #  "tower3": they were seven lit panels flush with the ceiling)
    corridor_detail(H, hx0, hx1, hy0, hy1, cx0, cx1, cy0, cy1)
    box(H + 'g_wood', (hx1 - 0.42, 5.4, FLZ + 0.72), (hx1 - 0.02, 7.6, FLZ + 0.78))
    for y in (5.5, 7.5): box(H + 'g_t_brass', (hx1 - 0.4, y - 0.03, FLZ), (hx1 - 0.34, y + 0.03, FLZ + 0.72))
    collide((hx1 - 0.42, 5.4, FLZ), (hx1, 7.6, FLZ + 0.78))
    box(H + 'g_l_mirror', (hx1 - 0.015, 5.6, FLZ + 1.0), (hx1 - 0.005, 7.4, FLZ + 1.9))
    ZONES_IN.append(('hall', (CORE - CAR_D, hy0, Z0), (cx1, hy1, HALL_TOP), 60.0))

    # ---- RITLER'S APARTMENT: 12.4 m wide between the facade's posts 6 and 1, from the corridor's wall to the glass
    # (6.8 m deep at its west wall, 10.8 m at its east). The shell - no set: what the glass shows from outside
    x0, x1 = XA0, XA1
    f0, f1 = fy(x0, FLZ), fy(x1, FLZ)
    quad2('g_a_floor', (x0, ay0, FLZ), (x1, ay0, FLZ), (x1, f1, FLZ), (x0, f0, FLZ))
    quad2('g_a_wall', (x0, fy(x0, APT_TOP), APT_TOP), (x1, fy(x1, APT_TOP), APT_TOP), (x1, ay0, APT_TOP), (x0, ay0, APT_TOP))            # the ceiling
    quad2('g_a_wall', (x0, f0 + 0.15, FLZ), (x0, ay0, FLZ), (x0, ay0, APT_TOP), (x0, fy(x0, APT_TOP) + 0.15, APT_TOP))                   # west wall
    quad2('g_a_wall', (x1, ay0, FLZ), (x1, f1 + 0.15, FLZ), (x1, fy(x1, APT_TOP) + 0.15, APT_TOP), (x1, ay0, APT_TOP))                   # east wall
    dx0, dx1 = TX - 2.8, TX - 1.2                                                                    # the door's opening
    for (a, b, za) in ((x0, dx0, FLZ), (dx1, x1, FLZ), (dx0, dx1, FLZ + 2.1)):
        quad2('g_a_wall', (a, ay0, za), (b, ay0, za), (b, ay0, APT_TOP), (a, ay0, APT_TOP))
    # (the inner walls are the hall's boxes south of it; west and east the neighbours': colliders only)
    collide((x0 - T, ay0 - T, FLZ), (x0, f0 + 0.3, APT_TOP)); collide((x1, ay0 - T, FLZ), (x1 + T, f1 + 0.3, APT_TOP))
    collide((x0 - T, ay0 - T, APT_TOP), (x1 + T, f1 + 0.3, APT_TOP + 0.2))
    # the sill along the glass: a lining from the floor to the spandrel's top, a ledge of oak on it; the strip over the ceiling
    zs = Z0 + 0.97
    def inner(x, z, d): return (x, fy(x, z) - d, z)
    quad2('g_a_wall', inner(x1, FLZ, 0.30), inner(x0, FLZ, 0.30), inner(x0, zs, 0.30), inner(x1, zs, 0.30))
    quad2('g_a_wood', inner(x0, zs, 0.30), inner(x0, zs, -0.02), inner(x1, zs, -0.02), inner(x1, zs, 0.30))
    quad2('g_t_spandrel', inner(x1, APT_TOP, 0.03), inner(x0, APT_TOP, 0.03), inner(x0, Z0 + FLOOR, 0.03), inner(x1, Z0 + FLOOR, 0.03))
    # the floor and the glass as colliders: strips square to the world
    n = 16
    for i in range(n):
        xa, xb = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        yf = fy(0.5 * (xa + xb), Z0 + 2.0)
        collide((xa, ay0 - T, Z0 - 0.3), (xb, yf + 0.1, FLZ))
        collide((xa, yf - 0.32, FLZ), (xb, yf + 0.25, APT_TOP))
    # ---- its furniture (set `apt`, within 90 m). ax / ay: metres east of the west wall / north of the south wall
    def P(ax, ay, z=0.0): return (x0 + ax, ay0 + ay, FLZ + z)
    def fb(g, a, b, col=False): box(A + g, P(*a), P(*b), col)
    # the kitchen corner: an L of cabinets along the south and west walls, a stone top, a hob, a sink, wall cabinets,
    # a tall fridge, a breakfast bar with two stools
    # (the south run with its sink - "aptfix" 2026-12-14, the owner: "no sink hole and the tap is wrongly oriented": the sink
    #  was a steel slab on the top and the tap stood at the FRONT with its spout toward the wall. Now the top is cut round
    #  a recessed basin (22 cm deep, a drain, a rim), the cabinet under it is lower, the tap stands at the back edge)
    SX0, SX1, SY0, SY1, SB = 2.62, 3.18, 0.17, 0.55, 0.70                                               # the basin's hole, its bottom
    collide(P(0.05, 0.05, 0.1), P(3.5, 0.65, 0.88))
    fb('g_a_dark', (0.05, 0.05, 0.1), (SX0 - 0.02, 0.65, 0.88)); fb('g_a_dark', (SX1 + 0.02, 0.05, 0.1), (3.5, 0.65, 0.88))
    fb('g_a_dark', (SX0 - 0.02, 0.05, 0.1), (SX1 + 0.02, 0.65, SB - 0.04))
    fb('g_t_marble', (0.03, 0.03, 0.88), (SX0, 0.69, 0.92)); fb('g_t_marble', (SX1, 0.03, 0.88), (3.54, 0.69, 0.92))
    fb('g_t_marble', (SX0, 0.03, 0.88), (SX1, SY0, 0.92)); fb('g_t_marble', (SX0, SY1, 0.88), (SX1, 0.69, 0.92))
    fb('g_metal', (SX0, SY0, SB - 0.012), (SX1, SY1, SB))                                               # the basin: its bottom, four walls
    for (a, b) in (((SX0, SY0), (SX0 + 0.01, SY1)), ((SX1 - 0.01, SY0), (SX1, SY1)), ((SX0, SY0), (SX1, SY0 + 0.01)), ((SX0, SY1 - 0.01), (SX1, SY1))):
        fb('g_metal', (a[0], a[1], SB), (b[0], b[1], 0.92))
    for (a, b) in (((SX0 - 0.015, SY0 - 0.015), (SX1 + 0.015, SY0)), ((SX0 - 0.015, SY1), (SX1 + 0.015, SY1 + 0.015)),
                   ((SX0 - 0.015, SY0), (SX0, SY1)), ((SX1, SY0), (SX1 + 0.015, SY1))):
        fb('g_metal', (a[0], a[1], 0.92), (b[0], b[1], 0.926))                                          # the rim, a lip on the stone
    smx, smy = 0.5 * (SX0 + SX1), 0.5 * (SY0 + SY1)
    cyl(A + 'g_metal', P(smx, smy, SB), P(smx, smy, SB + 0.003), 0.045, 16); cyl(A + 'g_black', P(smx, smy, SB + 0.003), P(smx, smy, SB + 0.005), 0.03, 16)      # the drain
    # the tap at the back edge, its spout over the basin's middle: a base, a column, an arm forward, the outlet down, a lever
    cyl(A + 'g_metal', P(smx, 0.11, 0.92), P(smx, 0.11, 0.935), 0.03, 12)
    cyl(A + 'g_metal', P(smx, 0.11, 0.935), P(smx, 0.11, 1.22), 0.014, 10)
    cyl(A + 'g_metal', P(smx, 0.11, 1.21), P(smx, smy - 0.02, 1.21), 0.011, 8)
    cyl(A + 'g_metal', P(smx, smy - 0.02, 1.21), P(smx, smy - 0.02, 1.16), 0.011, 8)
    cyl(A + 'g_metal', P(smx, 0.11, 1.05), P(smx + 0.09, 0.11, 1.08), 0.006, 6)
    fb('g_a_dark', (0.05, 0.65, 0.1), (0.65, 2.6, 0.88), True); fb('g_t_marble', (0.03, 0.69, 0.88), (0.69, 2.62, 0.92))
    fb('g_black', (1.4, 0.12, 0.92), (2.2, 0.6, 0.93))
    fb('g_a_dark', (0.05, 0.05, 1.5), (3.5, 0.4, 2.2)); fb('g_metal', (1.4, 0.05, 1.42), (2.2, 0.5, 1.5))
    fb('g_metal', (0.05, 2.62, 0.02), (0.75, 3.34, 1.95), True); fb('g_black', (0.75, 2.7, 0.9), (0.77, 2.74, 1.5))
    fb('g_a_wood', (1.7, 1.9, 0.9), (3.3, 2.55, 0.96)); fb('g_a_dark', (1.8, 2.0, 0.02), (3.2, 2.45, 0.9), True)
    for sx in (2.1, 2.9):
        cyl(A + 'g_metal', P(sx, 2.95, 0.0), P(sx, 2.95, 0.62), 0.025, 8); fb('g_t_leather', (sx - 0.18, 2.77, 0.62), (sx + 0.18, 3.13, 0.68))
        cyl(A + 'g_metal', P(sx, 2.95, 0.0), P(sx, 2.95, 0.015), 0.17, 16)                                  # (the stool's foot)
    # (the kitchen's detail, 2026-12-13: doors and handles on the cabinets, a stone splashback, the oven under the hob,
    #  the hob's rings, a tap with a spout, the fridge's two doors and their handles, a kettle, a board, a bowl)
    for k in range(6):                                                                                   # the south run: doors 0.58 wide
        xa = 0.7 + k * 0.47
        if 1.4 <= xa <= 2.2: continue                                                                    # (the oven is there)
        fb('g_black', (xa, 0.65, 0.14), (xa + 0.004, 0.655, 0.84)); fb('g_metal', (xa + 0.06, 0.655, 0.74), (xa + 0.24, 0.67, 0.755))
    for k in range(3):                                                                                   # the west run
        ya = 0.75 + k * 0.62
        fb('g_black', (0.65, ya, 0.14), (0.655, ya + 0.004, 0.84)); fb('g_metal', (0.655, ya + 0.06, 0.74), (0.67, ya + 0.24, 0.755))
    for k in range(5): fb('g_black', (0.3 + k * 0.64, 0.40, 1.52), (0.304 + k * 0.64, 0.405, 2.18))      # the wall cabinets' doors
    fb('g_t_marble', (0.05, 0.02, 0.92), (3.5, 0.05, 1.5)); fb('g_t_marble', (0.02, 0.65, 0.92), (0.05, 2.62, 1.5))
    fb('g_black', (1.42, 0.65, 0.16), (2.18, 0.66, 0.80)); fb('g_a_oven', (1.48, 0.66, 0.26), (2.12, 0.664, 0.62))
    cyl(A + 'g_metal', P(1.5, 0.70, 0.70), P(2.1, 0.70, 0.70), 0.012, 8)
    for (hx_, hy_, hr) in ((1.6, 0.26, 0.09), (2.0, 0.26, 0.07), (1.6, 0.47, 0.07), (2.0, 0.47, 0.09)):
        cyl(A + 'g_metal', P(hx_, hy_, 0.93), P(hx_, hy_, 0.934), hr, 16); cyl(A + 'g_black', P(hx_, hy_, 0.934), P(hx_, hy_, 0.936), hr * 0.6, 12)
    fb('g_black', (0.75, 2.62, 1.24), (0.758, 3.34, 1.26))                                               # the fridge: two doors
    for (za, zb) in ((0.30, 1.15), (1.40, 1.82)):
        cyl(A + 'g_metal', P(0.80, 2.70, za), P(0.80, 2.70, zb), 0.012, 8)
        for z_ in (za + 0.03, zb - 0.03): cyl(A + 'g_metal', P(0.75, 2.70, z_), P(0.80, 2.70, z_), 0.008, 6)
    cyl(A + 'g_metal', P(0.35, 1.25, 0.92), P(0.35, 1.25, 1.12), 0.08, 14, r1=0.065)                      # a kettle
    cyl(A + 'g_black', P(0.35, 1.25, 1.12), P(0.35, 1.25, 1.14), 0.03, 8)
    fb('g_a_wood', (2.3, 0.15, 0.92), (2.62, 0.52, 0.94))                                                # a board
    cyl(A + 'g_a_pot', P(2.5, 2.22, 0.96), P(2.5, 2.22, 1.04), 0.07, 14, r1=0.13)                        # a bowl on the bar
    for (bx, by, g_) in ((2.46, 2.2, 'g_a_art3'), (2.54, 2.26, 'g_a_art1'), (2.52, 2.16, 'g_a_art3')): ball(A + g_, P(bx, by, 1.03), 0.04, seg=8, rings=5)
    for k in range(3):                                                                               # pendants over the bar
        cyl(A + 'g_black', P(1.95 + k * 0.55, 2.22, 2.2), P(1.95 + k * 0.55, 2.22, 3.58), 0.006, 6)
        cyl(A + 'g_a_lampw', P(1.95 + k * 0.55, 2.22, 2.05), P(1.95 + k * 0.55, 2.22, 2.2), 0.09, 10, r1=0.03)
    LAMPS_IN.append(P(2.5, 2.2, 1.9) + (0.9, "night"))
    # the bathroom: a closed room in the south-east corner, its door (locked) on its west side; a wardrobe on its north wall
    fb('g_a_wall', (9.0, 0.0, 0.0), (12.37, 2.9, 3.58), True)
    room_door(A, 'room', LOCKED, x0 + 8.95, ay0 + 1.0, FLZ, 90.0, 0.92, 2.05, 100.0, 'door_in')
    fb('g_a_wood', (9.0, 2.9, 0.02), (12.2, 3.5, 2.3), True)
    for k in range(1, 4): fb('g_black', (9.0 + k * 0.8, 3.5, 0.1), (9.01 + k * 0.8, 3.505, 2.25))
    # FURNISHED PROPERLY (2026-12-13, "tower2": the sofa and the chairs were stacks of boxes). Upholstery is SCULPTED -
    # a cage of rounded rings under a subdivision (make_gasstation.py `sculpt`): cushions that swell, seams that round
    # off, a back that leans; legs under everything; fabric on fabric. The colliders are the boxes they were.
    def soft(g, lo, hi, rc=0.05, puff=0.015, lean=(0.0, 0.0), level=1):
        """An upholstered block from lo to hi (apartment frame): rounded corners rc, its faces swelling by puff, its top
        shifted by lean (metres in x, y: a back cushion leaning on the backrest)."""
        a, b = P(*lo), P(*hi)
        cx, cy = 0.5 * (a[0] + b[0]), 0.5 * (a[1] + b[1]); hx, hy = 0.5 * abs(b[0] - a[0]), 0.5 * abs(b[1] - a[1])
        z0, z1 = min(a[2], b[2]), max(a[2], b[2]); h = z1 - z0
        e = min(rc, 0.45 * hx, 0.45 * hy)
        rings = []
        for (t, s) in ((0.0, puff), (0.2, 0.0), (0.5, -0.6 * puff), (0.8, 0.0), (1.0, puff)):
            sx, sy = lean[0] * t, lean[1] * t
            rings.append((z0 + h * t, [(cx + sx + px, cy + sy + py) for (px, py) in rrect(max(hx - s, 0.01), max(hy - s, 0.01), e)]))
        sculpt(A + g, rings, level=level)
    def leg(x, y, z1, r=0.022, g='g_a_wood'): cyl(A + g, P(x, y, 0.0), P(x, y, z1), r * 0.7, 8, r1=r)
    def rug(x0_, y0_, x1_, y1_, g0, g1):
        fb(g0, (x0_, y0_, 0.0), (x1_, y1_, 0.016))                                      # (16 mm: its edge is rounded)
        for (a, b) in (((x0_ + 0.14, y0_ + 0.14), (x1_ - 0.14, y0_ + 0.24)), ((x0_ + 0.14, y1_ - 0.24), (x1_ - 0.14, y1_ - 0.14)),
                       ((x0_ + 0.14, y0_ + 0.24), (x0_ + 0.24, y1_ - 0.24)), ((x1_ - 0.24, y0_ + 0.24), (x1_ - 0.14, y1_ - 0.24))):
            fb(g1, (a[0], a[1], 0.016), (b[0], b[1], 0.0175))                          # a border woven in
        for k in range(int((y1_ - y0_) / 0.05)):                                       # fringes at the two short ends
            yy = y0_ + 0.03 + k * 0.05
            for xx in (x0_ - 0.05, x1_ + 0.008):
                quad(A + 'g_a_linen', P(xx, yy, 0.004), P(xx + 0.042, yy, 0.004), P(xx + 0.042, yy + 0.012, 0.004), P(xx, yy + 0.012, 0.004))      # (a strand: its top only)
    # the bed by the east wall, its head to the wall: a frame on legs, an upholstered headboard, a mattress, a duvet that
    # hangs over the sides, a folded sheet, pillows, a throw; a night table with a drawer and a lamp
    collide(P(10.15, 5.1, 0.12), P(12.3, 6.9, 0.34))
    fb('g_a_wood', (10.12, 5.06, 0.12), (12.3, 6.94, 0.30))
    for (lx, ly) in ((10.2, 5.14), (12.22, 5.14), (10.2, 6.86), (12.22, 6.86)): leg(lx, ly, 0.12, 0.028)
    soft('g_a_head', (12.17, 4.98, 0.28), (12.34, 7.02, 1.12), rc=0.07, puff=0.012)
    soft('g_a_linen', (10.16, 5.10, 0.30), (12.2, 6.90, 0.52), rc=0.06, puff=0.01)
    soft('g_a_blanket', (10.08, 5.03, 0.34), (11.78, 6.97, 0.60), rc=0.09, puff=0.02)
    soft('g_a_linen', (11.62, 5.04, 0.50), (11.86, 6.96, 0.62), rc=0.06, puff=0.015)                    # the sheet folded back over it
    for py in (5.22, 6.08): soft('g_a_linen', (11.72, py, 0.52), (12.12, py + 0.7, 0.70), rc=0.09, puff=0.035, lean=(0.04, 0.0))
    soft('g_a_cushion', (11.62, 5.75, 0.56), (11.82, 6.25, 0.82), rc=0.08, puff=0.03, lean=(0.06, 0.0))
    soft('g_a_throw', (10.22, 5.0, 0.56), (10.72, 7.0, 0.63), rc=0.05, puff=0.01)                       # a throw across the foot
    fb('g_a_wood', (11.8, 7.1, 0.02), (12.3, 7.6, 0.5), True)
    fb('g_a_dark', (11.79, 7.15, 0.30), (11.8, 7.55, 0.44)); cyl(A + 'g_t_brass', P(11.8, 7.35, 0.37), P(11.76, 7.35, 0.37), 0.012, 8)
    cyl(A + 'g_t_brass', P(12.05, 7.35, 0.5), P(12.05, 7.35, 0.78), 0.012, 6); cyl(A + 'g_a_lampw', P(12.05, 7.35, 0.76), P(12.05, 7.35, 0.98), 0.11, 12, r1=0.07)
    LAMPS_IN.append(P(11.9, 7.3, 1.05) + (0.6, "night"))
    BEDS.append((P(11.2, 6.0, 0.56), P(12.1, 6.0, 0.56), 1.6))
    rug(8.6, 4.6, 10.0, 7.4, 'g_a_rug', 'g_a_rug2')
    # the living room: a television on a low board at the west wall, a sofa facing it, a low table, a rug, an armchair,
    # a floor lamp
    fb('g_a_dark', (0.05, 3.7, 0.12), (0.5, 5.9, 0.5), True); fb('g_black', (0.06, 4.05, 0.75), (0.1, 5.55, 1.62)); fb('g_lcd', (0.1, 4.08, 0.78), (0.105, 5.52, 1.59))
    for (lx, ly) in ((0.1, 3.75), (0.45, 3.75), (0.1, 5.85), (0.45, 5.85)): leg(lx, ly, 0.12, 0.02, 'g_black')
    for k in range(1, 3): fb('g_black', (0.5, 3.7 + k * 0.733, 0.14), (0.505, 3.704 + k * 0.733, 0.48))     # the board's doors
    rug(0.9, 3.5, 4.6, 6.2, 'g_a_rug', 'g_a_rug2')
    # THE SOFA (faces west, its back to the east): legs, a base, two arms, the backrest, two seat cushions and two back
    # cushions leaning on it, two scatter cushions
    collide(P(3.3, 3.6, 0.1), P(4.25, 6.0, 0.42))
    for (lx, ly) in ((3.38, 3.68), (4.22, 3.68), (3.38, 5.92), (4.22, 5.92)): leg(lx, ly, 0.12)
    soft('g_a_sofa', (3.3, 3.6, 0.12), (4.3, 6.0, 0.36), rc=0.06, puff=0.01)
    for (a, b) in ((3.6, 3.84), (5.76, 6.0)): soft('g_a_sofa', (3.32, a, 0.12), (4.3, b, 0.64), rc=0.08, puff=0.012)
    soft('g_a_sofa', (4.06, 3.80, 0.34), (4.3, 5.80, 0.86), rc=0.07, puff=0.012)
    for (a, b) in ((3.84, 4.80), (4.80, 5.76)):
        soft('g_a_sofa', (3.33, a + 0.005, 0.36), (4.07, b - 0.005, 0.53), rc=0.07, puff=0.02)
        soft('g_a_sofa', (3.87, a + 0.01, 0.52), (4.07, b - 0.01, 0.84), rc=0.08, puff=0.03, lean=(0.06, 0.0))
    for (a, cg) in ((3.95, 'g_a_cushion'), (5.25, 'g_a_cushion2')): soft(cg, (3.72, a, 0.52), (3.88, a + 0.46, 0.88), rc=0.10, puff=0.04, lean=(0.07, 0.0))
    # the low table: a wooden top on four tapered legs, a shelf under it, two books and a bowl on it
    fb('g_a_wood', (1.8, 4.3, 0.33), (2.6, 5.3, 0.37)); fb('g_a_wood', (1.86, 4.36, 0.1), (2.54, 5.24, 0.12))
    for (lx, ly) in ((1.86, 4.36), (2.54, 4.36), (1.86, 5.24), (2.54, 5.24)): leg(lx, ly, 0.33, 0.02)
    fb('g_a_art2', (2.0, 4.45, 0.37), (2.26, 4.8, 0.40)); fb('g_a_art1', (2.03, 4.48, 0.40), (2.24, 4.76, 0.42))
    cyl(A + 'g_a_pot', P(2.3, 5.05, 0.37), P(2.3, 5.05, 0.45), 0.06, 14, r1=0.11)
    collide(P(1.8, 4.3, 0.0), P(2.6, 5.3, 0.36))
    # THE ARMCHAIR (its back to the north)
    collide(P(1.6, 6.5, 0.1), P(2.5, 7.3, 0.42))
    for (lx, ly) in ((1.68, 6.58), (2.42, 6.58), (1.68, 7.24), (2.42, 7.24)): leg(lx, ly, 0.12)
    soft('g_a_sofa', (1.6, 6.5, 0.12), (2.5, 7.32, 0.36), rc=0.06, puff=0.01)
    for (a, b) in ((1.6, 1.8), (2.3, 2.5)): soft('g_a_sofa', (a, 6.5, 0.12), (b, 7.32, 0.62), rc=0.08, puff=0.012)
    soft('g_a_sofa', (1.78, 7.1, 0.34), (2.32, 7.32, 0.88), rc=0.07, puff=0.012)
    soft('g_a_sofa', (1.805, 6.52, 0.36), (2.295, 7.1, 0.53), rc=0.07, puff=0.02)
    soft('g_a_sofa', (1.82, 6.90, 0.52), (2.28, 7.10, 0.84), rc=0.08, puff=0.03, lean=(0.0, 0.06))
    soft('g_a_cushion2', (1.86, 6.78, 0.52), (2.2, 6.94, 0.82), rc=0.10, puff=0.04, lean=(0.0, 0.07))
    cyl(A + 'g_black', P(4.5, 6.4, 0.0), P(4.5, 6.4, 1.55), 0.015, 6); cyl(A + 'g_a_lampw', P(4.5, 6.4, 1.5), P(4.5, 6.4, 1.8), 0.17, 12, r1=0.11)
    cyl(A + 'g_black', P(4.5, 6.4, 0.0), P(4.5, 6.4, 0.02), 0.16, 16)                                      # its foot
    LAMPS_IN.append(P(4.4, 6.3, 1.9) + (0.9, "night"))
    # A PLANT in the corner by the window (a pot, earth, stems and broad leaves - its own, not the gardener's)
    def plant(px, py, rs=0.2, hs=1.5, n=26):
        cyl(A + 'g_a_pot', P(px, py, 0.0), P(px, py, 0.44), rs * 0.75, 16, r1=rs)
        cyl(A + 'g_a_pot', P(px, py, 0.44), P(px, py, 0.47), rs + 0.012, 16)
        cyl(A + 'g_soil', P(px, py, 0.40), P(px, py, 0.43), rs - 0.01, 16)
        collide(P(px - rs, py - rs, 0.0), P(px + rs, py + rs, 0.47))
        rnd = random.Random(7)
        for k in range(n):
            ang = TAU * k / n * 2.618 + rnd.uniform(-0.3, 0.3)
            top = 0.55 + hs * (0.25 + 0.75 * (k / n) ** 0.8) * rnd.uniform(0.8, 1.0)
            out = 0.05 + 0.35 * rnd.uniform(0.4, 1.0) * (1.0 - 0.4 * k / n)
            base = Vector(P(px, py, 0.42)); tip = Vector(P(px + out * math.cos(ang), py + out * math.sin(ang), top))
            cyl(A + 'g_plant_d', base, tip, 0.006, 4, caps=False)
            # the leaf: a fold along its rib, hanging a little off the stem's end
            L = 0.26 + 0.10 * rnd.uniform(0.0, 1.0); W = 0.42 * L
            d = Vector((math.cos(ang), math.sin(ang), -0.35 + 0.5 * rnd.uniform(0.0, 1.0))).normalized()
            sd = Vector((-math.sin(ang), math.cos(ang), 0.0))
            b0, t0 = tip, tip + d * L
            m0 = tip + d * (0.45 * L)
            l0, r0 = m0 + sd * (0.5 * W) + Vector((0, 0, -0.04)), m0 - sd * (0.5 * W) + Vector((0, 0, -0.04))
            gl = A + ('g_plant' if k % 3 else 'g_plant_d')
            for (pa, pb, pc) in ((b0, l0, t0), (b0, t0, r0)):
                tri(gl, pa, pb, pc); tri(gl, pa, pc, pb)
    plant(0.42, 6.28)
    # PICTURES on the walls: a frame, the canvas, a few fields of colour (one over the bed, one beside the television,
    # one on the south wall clear of the door)
    def picture(cx, cy, z0_, w, h, face, colours):
        """face: the way it looks - 'E' (on the west wall), 'W' (on the east wall), 'N' (on the south wall)."""
        def Q(u, v, d):
            if face == 'E': return P(cx + d, cy - u, z0_ + v)
            if face == 'W': return P(cx - d, cy + u, z0_ + v)
            return P(cx + u, cy + d, z0_ + v)
        def slab(g, u0, v0, u1, v1, d0, d1):
            a, b = Q(u0, v0, d0), Q(u1, v1, d1)
            box(A + g, (min(a[0], b[0]), min(a[1], b[1]), min(a[2], b[2])), (max(a[0], b[0]), max(a[1], b[1]), max(a[2], b[2])))
        hw = 0.5 * w; f = 0.035
        slab('g_a_canvas', -hw, 0.0, hw, h, 0.0, 0.025)
        for (u0, v0, u1, v1) in ((-hw - f, -f, hw + f, 0.0), (-hw - f, h, hw + f, h + f), (-hw - f, 0.0, -hw, h), (hw, 0.0, hw + f, h)):
            slab('g_black', u0, v0, u1, v1, 0.0, 0.04)
        for (g, u0, v0, u1, v1) in colours:
            slab(g, -hw + u0 * w, v0 * h, -hw + u1 * w, v1 * h, 0.025, 0.028)
    picture(12.37, 6.0, 1.30, 1.3, 0.7, 'W', [('g_a_art2', 0.08, 0.12, 0.46, 0.88), ('g_a_art3', 0.52, 0.12, 0.92, 0.55), ('g_a_art1', 0.52, 0.62, 0.92, 0.88)])
    picture(0.0, 4.8, 1.80, 0.9, 0.5, 'E', [('g_a_art1', 0.12, 0.10, 0.88, 0.42), ('g_a_art3', 0.12, 0.50, 0.88, 0.62), ('g_a_art2', 0.30, 0.70, 0.70, 0.90)])
    door_u = 0.5 * (dx0 + dx1) - x0
    pc_u = 4.4 if abs(4.4 - door_u) > 1.4 else 7.5
    picture(pc_u, 0.0, 1.35, 0.9, 0.6, 'N', [('g_a_art3', 0.06, 0.08, 0.94, 0.38), ('g_a_art2', 0.06, 0.46, 0.60, 0.92), ('g_a_art1', 0.66, 0.46, 0.94, 0.92)])
    # a dining table with two chairs between the sofa and the bed
    fb('g_a_wood', (6.0, 3.9, 0.7), (7.5, 4.8, 0.75)); collide(P(6.0, 3.9, 0.0), P(7.5, 4.8, 0.75))
    for (lx, ly) in ((6.08, 3.98), (7.42, 3.98), (6.08, 4.72), (7.42, 4.72)): leg(lx, ly, 0.7, 0.025, 'g_black')
    for (cxx, cyy, bk) in ((6.4, 3.45, -1), (7.1, 5.25, 1)):
        fb('g_a_dark', (cxx - 0.2, cyy - 0.2, 0.40), (cxx + 0.2, cyy + 0.2, 0.43)); fb('g_a_dark', (cxx - 0.2, cyy + bk * 0.2 - 0.02, 0.46), (cxx + 0.2, cyy + bk * 0.2 + 0.02, 0.9))
        soft('g_t_leather', (cxx - 0.19, cyy - 0.19, 0.42), (cxx + 0.19, cyy + 0.19, 0.48), rc=0.05, puff=0.01)
        for (lx, ly) in ((-0.17, -0.17), (0.17, -0.17), (-0.17, 0.17), (0.17, 0.17)): leg(cxx + lx, cyy + ly, 0.42, 0.016, 'g_black')
    # CURTAINS at the two ends of the glass (pleated, floor to ceiling, a rail along the whole window)
    def fx_in(x, z, d): return Vector((x, fy(x, z) - d, z))
    def curtain(xa, xb, n):
        za, zb = FLZ + 0.03, APT_TOP - 0.09
        steps = n * 4
        for i in range(steps):
            u0, u1 = i / steps, (i + 1) / steps
            def at(u, z):
                x = xa + (xb - xa) * u
                return fx_in(x, z, 0.44 + 0.045 * math.sin(TAU * n * u))
            def nrm(u):
                x = xa + (xb - xa) * u
                tng = (fx_in(x + 0.01, FLZ, 0.44) - fx_in(x, FLZ, 0.44)).normalized()
                inward = Vector((tng.y, -tng.x, 0.0))
                if inward.y > 0.0: inward = -inward                                     # (into the room: away from the glass)
                slope = 0.045 * TAU * n * math.cos(TAU * n * u) / max(abs(xb - xa), 1e-3)
                return (inward - tng * slope).normalized()
            a, b, c, d = at(u0, za), at(u1, za), at(u1, zb), at(u0, zb)
            na, nb = nrm(u0), nrm(u1)
            tri(A + 'g_a_curtain', a, b, c, (na, nb, nb)); tri(A + 'g_a_curtain', a, c, d, (na, nb, na))
            tri(A + 'g_a_curtain', a, c, b, (-na, -nb, -nb)); tri(A + 'g_a_curtain', a, d, c, (-na, -na, -nb))
    curtain(x0 + 0.06, x0 + 1.0, 7); curtain(x1 - 1.0, x1 - 0.06, 7)
    cyl(A + 'g_black', fx_in(x0 + 0.03, APT_TOP - 0.06, 0.44), fx_in(x1 - 0.03, APT_TOP - 0.06, 0.44), 0.014, 8)
    # THE DESK at the window, with its lamp, a chair, a laptop
    dyy = fy(x0 + 5.4, FLZ) - ay0 - 1.45
    fb('g_a_wood', (4.6, dyy, 0.72), (6.2, dyy + 0.75, 0.76)); collide(P(4.6, dyy, 0.0), P(6.2, dyy + 0.75, 0.76))
    for (lx, ly) in ((4.66, dyy + 0.06), (6.14, dyy + 0.06), (4.66, dyy + 0.69), (6.14, dyy + 0.69)): fb('g_black', (lx - 0.02, ly - 0.02, 0.0), (lx + 0.02, ly + 0.02, 0.72))
    fb('g_metal', (5.2, dyy + 0.25, 0.76), (5.6, dyy + 0.52, 0.775)); fb('g_lcd', (5.2, dyy + 0.52, 0.775), (5.6, dyy + 0.535, 1.03))
    cyl(A + 'g_t_brass', P(4.85, dyy + 0.55, 0.76), P(4.85, dyy + 0.55, 1.12), 0.012, 6); cyl(A + 'g_a_lampw', P(4.85, dyy + 0.55, 1.1), P(4.85, dyy + 0.55, 1.26), 0.1, 12, r1=0.05)
    LAMPS_IN.append(P(4.95, dyy + 0.45, 1.35) + (0.7, "night"))
    fb('g_a_dark', (5.2, dyy - 0.62, 0.42), (5.65, dyy - 0.2, 0.47)); fb('g_a_dark', (5.2, dyy - 0.66, 0.47), (5.65, dyy - 0.62, 0.92))
    cyl(A + 'g_black', P(5.42, dyy - 0.41, 0.0), P(5.42, dyy - 0.41, 0.42), 0.03, 8)
    # ceiling lamps (recessed, warm), a coat rack by the door
    for (lx, ly) in ((2.0, 4.8), (6.8, 4.4), (5.0, 1.6), (10.6, 6.0), (7.5, 7.4)):
        cyl(A + 'g_a_lampw', P(lx, ly, 3.55), P(lx, ly, 3.58), 0.12, 12)
        LAMPS_IN.append(P(lx, ly, 3.3) + (1.0,))      # ("towerlight" 2026-12-14: on by day too - the flat was a cave by day)
    # A WINDOW'S SKY LIGHT ("towerlight" 2026-12-14): a soft spot (`sky`: by day, the sky's hue, half a metre round) 40 cm
    # inside the middle of each of the five bays, aimed into the room and down - the sky seen through the glass
    for (gx, gz) in ((-57.39, -20.61), (-54.92, -21.42), (-52.45, -22.23), (-49.98, -23.04), (-47.51, -23.85)):      # (game axes)
        LAMPS_IN.append((gx, -gz, 135.2, 0.8, 'spot 0.25 -0.60 0.76 45 80', 'sky'))
    fb('g_a_wood', (5.6, 0.02, 1.6), (6.8, 0.06, 1.7))
    ZONES_IN.append(('apt', (x0, ay0, Z0), (x1, f1, APT_TOP), 90.0))
    # ---- the anchors of this floor
    anchor('floor_lift', CORE + 1.6, LIFT_Y[3] + 1.1, FLZ, -1.0, 0.0)
    anchor('floor_lift_b', CORE + 1.6, LIFT_Y[2] + 1.1, FLZ, -1.0, 0.0)
    anchor('corridor_1', CORE + 2.2, 11.6, FLZ, 1.0, 0.0)
    anchor('corridor_2', TX - 5.0, 11.6, FLZ, 1.0, 0.0)
    anchor('corridor_3', TX - 2.0, 11.6, FLZ, 0.0, 1.0)
    anchor('apartment_door', TX - 2.0, 12.6, FLZ, 0.0, 1.0)
    anchor('apartment_inside', TX - 2.0, ay0 + 1.4, FLZ, 0.0, 1.0)
    anchor('apartment_spawn', x0 + 5.2, ay0 + 3.0, FLZ, 0.0, 1.0)
    wx = x0 + 8.66     # (the middle of a bay, clear of the desk: at 7.6 a facade post stood before his nose)
    nrm = (post(1, FLZ) - post(6, FLZ)); nrm = Vector((-nrm.y, nrm.x, 0.0)).normalized()
    anchor('apartment_window', wx, fy(wx, FLZ) - 0.95, FLZ, nrm.x, nrm.y)
    anchor('apartment_bed', x0 + 9.7, ay0 + 6.0, FLZ, 1.0, 0.0)
    anchor('apartment_desk', x0 + 5.42, ay0 + dyy - 0.95, FLZ, 0.0, 1.0)
    anchor('apartment_sofa', x0 + 2.95, ay0 + 4.8, FLZ, -1.0, 0.0)


def tower_anchors():
    """The lobby's anchors (the floor's are apartment_floor's)."""
    anchor('lobby_door', LX1 + 2.2, 0.0, WALK, -1.0, 0.0)
    anchor('lobby_inside', LX1 - 3.0, 0.0, FL, -1.0, 0.0)
    anchor('lobby_desk', CORE + 3.2 + 1.0 + 1.1, 0.0, FL, -1.0, 0.0)
    anchor('lobby_mail', CORE + 1.5, 21.3, FL, -1.0, 0.0)
    anchor('lobby_lift', CORE + 1.6, LIFT_Y[3] + 1.1, FL, -1.0, 0.0)
    anchor('lobby_lift_b', CORE + 1.6, LIFT_Y[2] + 1.1, FL, -1.0, 0.0)
    for (k, stop, x, y, z) in LIFTS:
        anchor(('lift_car' if stop == 0 else 'floor_car') + ('' if k == 3 else '_b'), x, y, z, 1.0, 0.0)


def write_inside(f):
    """The sidecar's lines of the inside (game space: x east, y up, z south)."""
    for L in LAMPS_IN: f.write(('lightin %.3f %.3f %.3f %.2f' % (L[0], L[2], -L[1], L[3])) + ''.join(' ' + w for w in L[4:]) + '\n')      # (extra words: `spot ..`, `night`)
    for (st, lo, hi, m) in ZONES_IN:
        f.write('zone %s %.3f %.3f %.3f %.3f %.3f %.3f %.0f\n' % (st, min(lo[0], hi[0]), min(lo[2], hi[2]), -max(lo[1], hi[1]), max(lo[0], hi[0]), max(lo[2], hi[2]), -min(lo[1], hi[1]), m))
    for (mid, head, w) in BEDS: f.write('bed %.3f %.3f %.3f  %.3f %.3f %.3f  %.2f\n' % (mid[0], mid[2], -mid[1], head[0], head[2], -head[1], w))
    f.write('# THE LIFTS (engine/tower.h): `lift <shaft> <stop 0 lobby | 1 floor> x y z` a car\'s middle on its floor. A shaft\'s two cars\n')
    f.write('# stand in one plan, the floor\'s 132 m over the lobby\'s; its doors are the leaves of tower.doors within 1.6 m of the car\'s front.\n')
    for (k, stop, x, y, z) in LIFTS: f.write('lift %d %d %.3f %.3f %.3f\n' % (k, stop, x, z, -y))
    f.write('# THE LIFTS\' SIGNS AND BUTTONS (vk_engine/places/tower.cpp): `liftsign <shaft> <stop> <kind> x y z nx nz w h` a floor indicator\'s\n')
    f.write('# face (kind 0 over the landing doors, 1 over the car\'s doors inside, 2 the car\'s panel; n: the way it faces), and\n')
    f.write('# `liftbtn <shaft> <stop> <kind> <floor> x y z nx nz` a button (kind 0 the call on the landing, 1 the car\'s panel; floor: the\n')
    f.write('# stop it asks for, -1 a floor the lift does not serve).\n')
    for (k, stop, kind, c, n, w, h) in SIGNS: f.write('liftsign %d %d %d %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n' % (k, stop, kind, c[0], c[2], -c[1], n[0], -n[1], w, h))
    for (k, stop, kind, fl, c, n) in BTNS: f.write('liftbtn %d %d %d %d %.3f %.3f %.3f %.3f %.3f\n' % (k, stop, kind, fl, c[0], c[2], -c[1], n[0], -n[1]))
    # (the story lift's buttons as named anchors - agent "press" placed them by hand on these `liftbtn` faces; emitted here
    #  since 2026-12-14 so that a regenerate keeps them)
    f.write('# BUTTON ANCHORS (engine/tower.h): `button <name> x y z nx ny nz` - the story lift\'s (shaft 3) call plates and car panel.\n')
    names = {(0, 0, 0): 'lobby_call', (0, 1, 0): 'car_button_L', (0, 1, 1): 'car_button_33', (1, 0, 1): 'floor_call', (1, 1, 0): 'car33_button_L', (1, 1, 1): 'car33_button_33'}
    for key in ((0, 0, 0), (0, 1, 0), (0, 1, 1), (1, 0, 1), (1, 1, 0), (1, 1, 1)):
        for (k, stop, kind, fl, c, n) in BTNS:
            if k == 3 and (stop, kind, fl) == key:
                f.write('button %s %.3f %.3f %.3f %.3f %.3f %.3f\n' % (names[key], c[0], c[2], -c[1], n[0] + 0.0, 0.0, -n[1] + 0.0))
                break
    f.write('# ANCHORS (engine/tower.h): `anchor <name> x y z yaw` - yaw in radians, forward = (sin yaw, ., -cos yaw).\n')
    for (nm, x, y, z, fx, fy_) in ANCH: f.write('anchor %s %.3f %.3f %.3f %.4f\n' % (nm, x, z, -y, math.atan2(fx, fy_)))


def tower_preview(out_dir):
    """Pictures of the inside with Blender's workbench (TOWER_PREVIEW=<folder>), to look at before the game is run."""
    col = {'g_t_marble': (0.8, 0.78, 0.72), 'g_t_stone': (0.2, 0.2, 0.19), 'g_t_brass': (0.8, 0.6, 0.25), 'g_l_panel': (0.55, 0.56, 0.58), 'g_l_mirror': (0.75, 0.8, 0.85),
           'g_h_carpet': (0.1, 0.12, 0.2), 'g_h_wall': (0.8, 0.76, 0.68), 'g_a_floor': (0.6, 0.45, 0.3), 'g_a_wall': (0.9, 0.87, 0.8), 'g_a_wood': (0.5, 0.36, 0.22), 'g_a_dark': (0.06, 0.07, 0.08),
           'g_a_linen': (0.92, 0.91, 0.88), 'g_a_blanket': (0.2, 0.26, 0.36), 'g_a_rug': (0.42, 0.36, 0.3), 'g_a_sofa': (0.3, 0.33, 0.36), 'g_a_lampw': (1.0, 0.8, 0.5), 'g_light': (1, 1, 0.95), 'g_key': (0.52, 0.51, 0.49),
           'g_glass': (0.5, 0.65, 0.7), 'g_black': (0.03, 0.03, 0.03), 'g_metal': (0.5, 0.52, 0.54), 'g_lcd': (0.3, 0.6, 0.9), 'g_ceiling': (0.85, 0.85, 0.83), 'g_wood': (0.5, 0.36, 0.22),
           'g_t_onyx': (1.0, 0.7, 0.35), 'g_t_frame': (0.26, 0.21, 0.15), 'g_t_leather': (0.2, 0.12, 0.08), 'g_t_rug': (0.3, 0.07, 0.06), 'g_t_window': (0.12, 0.2, 0.28), 'g_t_spandrel': (0.08, 0.1, 0.12)}
    sc = bpy.context.scene
    for g, v in G.items():
        if not v or g in ('g_ceiling', 'hall.g_ceiling', 'g_glass'): continue           # (ceilings and glass off: the camera looks in)
        me = bpy.data.meshes.new(g)
        me.from_pydata([tuple(p) for p, n, uv in v], [], [(i, i + 1, i + 2) for i in range(0, len(v), 3)]); me.update()
        ob = bpy.data.objects.new(g, me); sc.collection.objects.link(ob)
        m = bpy.data.materials.new(g); c = col.get(g.split('.')[-1], (0.6, 0.6, 0.6)); m.diffuse_color = (c[0], c[1], c[2], 1.0); me.materials.append(m)
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading; sh.light = 'STUDIO'; sh.color_type = 'MATERIAL'; sh.show_cavity = True; sh.show_backface_culling = True
    sc.render.resolution_x, sc.render.resolution_y = 1280, 720
    sc.world = bpy.data.worlds.new('w'); sc.world.color = (0.55, 0.65, 0.78)
    cam = bpy.data.cameras.new('c'); co = bpy.data.objects.new('c', cam); sc.collection.objects.link(co); sc.camera = co
    cam.clip_start = 0.05; cam.clip_end = 2000.0
    ax, ay = XA0, 13.8
    shots = [('apt_top', (ax + 6.0, ay + 4.5, FLZ + 3.3), (ax + 6.0, ay + 4.6, FLZ), 9.0), ('apt_in', (ax + 5.6, ay + 0.6, FLZ + 1.7), (ax + 6.5, ay + 8.0, FLZ + 1.2), 14.0),
             ('apt_bed', (ax + 6.5, ay + 7.5, FLZ + 1.7), (ax + 11.5, ay + 5.0, FLZ + 0.6), 16.0), ('apt_kitchen', (ax + 6.5, ay + 4.0, FLZ + 1.7), (ax + 1.0, ay + 1.0, FLZ + 0.9), 16.0),
             ('hall', (CORE + 1.8, -12.0, FLZ + 1.7), (CORE + 1.6, 10.0, FLZ + 1.2), 16.0), ('corridor', (CORE + 1.0, 11.6, FLZ + 1.7), (TX + 6.0, 11.7, FLZ + 1.3), 16.0),
             ('lift_in', (CORE + 1.5, LIFT_Y[3] + 1.1, FL + 1.6), (CORE - 2.5, LIFT_Y[3] + 1.1, FL + 1.3), 14.0),
             ('lobby_lifts', (TX + 2.0, 4.0, 2.2), (CORE, 14.0, 2.0), 18.0), ('outside', (ax - 14.0, ay + 60.0, FLZ + 8.0), (ax + 6.0, ay + 7.0, FLZ + 1.5), 60.0)]
    for (nm, at, to, lens) in shots:
        co.location = at
        co.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()
        cam.lens = lens
        sc.render.filepath = os.path.join(out_dir, 'tower_' + nm + '.png')
        bpy.ops.render.render(write_still=True)

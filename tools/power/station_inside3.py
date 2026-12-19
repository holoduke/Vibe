# THE INSIDES, ROUND 3 (2026-12-19, agent "nuclear"): what the hall and the annex's rooms hold besides their plant -
# tools, spare parts, barriers, hoses, a lubrication skid, instrument racks, drip trays, valve tags, insulation jackets;
# a WALKABLE stair to the valve gallery (and the gallery itself solid); in the annex a stair to an upper lobby, the
# health-physics checkpoint (portal monitors, turnstiles) in the change room, the break room, the control room's
# binders, mugs, status board, whiteboard and kitchenette, the hall's workshop corner. exec'd by make_station.py after
# station_inside.py; zones ih_* / ia_* (the inside's stream).

def step_flight(x0, x1, y0, y1, z0, z1, g='p_grate', up_y=True):
    """A straight flight along y from (y0, z0) to (y1, z1): treads, risers' colliders, stringers. Walkable (0.2 m risers)."""
    n = max(1, int(round((z1 - z0) / 0.19))); run = (y1 - y0) / n
    for k in range(n):
        za = z0 + (k + 1) * (z1 - z0) / n
        ya, yb = y0 + k * run, y0 + (k + 1) * run
        box(g, (x0, min(ya, yb), za - 0.04), (x1, max(ya, yb), za), show=200)
        collide((x0, min(ya, yb), z0), (x1, max(ya, yb), za))
    for xx in (x0 - 0.04, x1 + 0.04): beam('p_steel', (xx, y0, z0), (xx, y1, z1), 0.06, 0.25)


def tool_cabinet(x, y, face=(1, 0)):
    fx, fy = face
    lo = (x - 0.35 - abs(fy) * 0.35, y - 0.35 - abs(fx) * 0.35); hi = (x + 0.35 + abs(fy) * 0.35, y + 0.35 + abs(fx) * 0.35)
    box('p_cab_r', (lo[0], lo[1], 0.12), (hi[0], hi[1], 1.05))
    for k in range(6):
        z = 0.2 + k * 0.14
        xf, yf = x + fx * 0.36, y + fy * 0.36
        box('p_steel', (xf - abs(fy) * 0.3 - 0.01, yf - abs(fx) * 0.3 - 0.01, z + 0.09), (xf + abs(fy) * 0.3 + 0.01, yf + abs(fx) * 0.3 + 0.01, z + 0.11), show=80)
    for (dx, dy) in ((-0.3, -0.3), (0.3, -0.3), (-0.3, 0.3), (0.3, 0.3)): ball('p_paint_k', (x + dx, y + dy, 0.06), 0.06, 6, 3, show=80)
    box('p_steel', (lo[0], lo[1], 1.05), (hi[0], hi[1], 1.08), show=80)
    collide((lo[0], lo[1], 0.0), (hi[0], hi[1], 1.08))


def crate(x, y, w, d, h, z=TOP):
    box('p_wood', (x - w / 2, y - d / 2, z), (x + w / 2, y + d / 2, z + h))
    for e in (-1, 1): box('p_wood_d', (x - w / 2 - 0.01, y + e * (d / 2 - 0.05) - 0.04, z), (x + w / 2 + 0.01, y + e * (d / 2 - 0.05) + 0.04, z + h + 0.01), show=80)
    collide((x - w / 2, y - d / 2, 0.0), (x + w / 2, y + d / 2, z + h))


def barrier_line(a, b):
    (xa, ya), (xb, yb) = a, b
    n = max(1, int(math.hypot(xb - xa, yb - ya) / 1.5))
    for i in range(n + 1):
        x, y = xa + (xb - xa) * i / n, ya + (yb - ya) * i / n
        cyl('p_paint_y', (x, y, TOP), (x, y, TOP + 0.95), 0.04, 6, show=80)
        cyl('p_paint_k', (x, y, TOP), (x, y, TOP + 0.05), 0.17, 8, show=80)
        if i < n:
            x2, y2 = xa + (xb - xa) * (i + 1) / n, ya + (yb - ya) * (i + 1) / n
            for k in range(6):
                t0, t1 = k / 6, (k + 1) / 6
                sag = lambda t: 0.85 - 0.18 * 4 * t * (1 - t)
                beam('p_paint_r' if k % 2 else 'p_paint_w', (x + (x2 - x) * t0, y + (y2 - y) * t0, TOP + sag(t0)), (x + (x2 - x) * t1, y + (y2 - y) * t1, TOP + sag(t1)), 0.03, show=80, ends=False)


def hose_reel_coil(x, y, z=TOP):
    for k in range(4): lathe('p_hose', x, y, [(0.28 + k * 0.03, z + 0.02 + k * 0.03), (0.28 + k * 0.03, z + 0.06 + k * 0.03)], 14, show=80)


def gauge_rack(x, y, face=(1, 0), n=4):
    fx, fy = face; rx, ry = -fy, fx
    for s in (-0.6, 0.6): beam('p_steel_b', (x + rx * s, y + ry * s, TOP), (x + rx * s, y + ry * s, TOP + 1.9), 0.06)
    box('p_panel', (x - abs(rx) * 0.65 - 0.01, y - abs(ry) * 0.65 - 0.01, 1.0), (x + abs(rx) * 0.65 + 0.01, y + abs(ry) * 0.65 + 0.01, 1.9))
    for k in range(n):
        s = -0.45 + k * 0.3
        c = (x + rx * s + fx * 0.03, y + ry * s + fy * 0.03, 1.55)
        cyl('p_paint_k', (c[0] - fx * 0.02, c[1] - fy * 0.02, c[2]), (c[0] + fx * 0.04, c[1] + fy * 0.04, c[2]), 0.1, 12, show=80)
        cyl('p_paint_w', (c[0] + fx * 0.04, c[1] + fy * 0.04, c[2]), (c[0] + fx * 0.045, c[1] + fy * 0.045, c[2]), 0.085, 12, show=80)
        beam('p_paint_r', (c[0] + fx * 0.05, c[1] + fy * 0.05, c[2]), (c[0] + fx * 0.05 + rx * 0.05, c[1] + fy * 0.05 + ry * 0.05, c[2] + 0.05), 0.008, show=80)
        cyl('p_steel', (c[0], c[1], c[2] - 0.1), (c[0], c[1], 1.0), 0.012, 4, show=80)
        box('p_paint_w', (c[0] - abs(rx) * 0.08 - 0.005, c[1] - abs(ry) * 0.08 - 0.005, 1.3), (c[0] + abs(rx) * 0.08 + 0.005, c[1] + abs(ry) * 0.08 + 0.005, 1.36), show=80)


def hall_round3():
    x0, y0, x1, y1, h = HALL
    X0, X1, Y0, Y1 = x0 + 0.25, x1 - 0.25, y0 + 0.25, y1 - 0.25
    n = 16; bay = (y1 - y0 - 8.0) / n
    cols_y = [y0 + 4.0 + i * bay for i in range(n + 1)]
    zone('ih_props')
    # THE VALVE GALLERY made solid (its grating, its rail) and a WALKABLE stair up to it along the east walkway
    gx0, gx1, gz = X1 - 2.2, X1 - 0.2, 6.0
    collide((gx0, Y0 + 2.0, gz - 0.12), (gx1, Y1 - 2.0, gz))
    collide((gx0 - 0.05, Y0 + 2.0, gz), (gx0 + 0.05, 92.0, gz + 1.1)); collide((gx0 - 0.05, 94.2, gz), (gx0 + 0.05, Y1 - 2.0, gz + 1.1))
    sx0, sx1 = gx0 - 1.1, gx0 - 0.05
    step_flight(sx0, sx1, 76.0, 93.9, TOP, gz)
    rail((sx0 - 0.02, 76.0, TOP + 0.2), (sx0 - 0.02, 93.9, gz), 1.0, 'p_paint_y', 1.4)
    collide((sx0 - 0.08, 76.0, 0.0), (sx0 + 0.02, 93.9, gz + 1.0))
    box('p_grate', (sx0, 93.9, gz - 0.05), (gx0, 95.2, gz)); collide((sx0, 93.9, gz - 0.12), (gx0, 95.2, gz))      # the landing onto the gallery
    sign('p_paint_y', 'p_paint_k', 'VALVE GALLERY', (sx0 - 0.06, 77.0, 1.6), (-1, 0), 0.09)
    # tool cabinets along the west walkway, the instrument racks with their gauges, hose coils by the hose reels
    for (k, yy) in enumerate(cols_y[2:-2:3]):
        tool_cabinet(X0 + 4.6, yy + 1.0, (1, 0))
        gauge_rack(-14.0, yy + 4.0, (-1, 0))
        collide((-14.1, yy + 3.3, 0.0), (-13.9, yy + 4.7, 1.9))
    for yy in cols_y[1:-1:3]:
        hose_reel_coil(X0 + 0.9, yy - 2.0)
    # THE LAYDOWN AREA (north-west, inside its stripes): crates of spare parts, a spare rotor's blades on a stand, barriers
    crate(-39.5, 108.0, 1.6, 1.2, 1.0); crate(-37.4, 108.0, 1.2, 1.2, 0.8); crate(-39.0, 110.2, 2.0, 1.4, 1.3)
    crate(-38.5, 110.2, 0.8, 0.8, 0.6, TOP + 1.3)
    for k in range(5): box('p_steel', (-41.0 + k * 0.05, 113.0, TOP + 0.5), (-40.98 + k * 0.05, 117.0, TOP + 0.62 + k * 0.02), show=80)
    box('p_steel_b', (-41.2, 112.8, TOP), (-36.8, 117.2, TOP + 0.5)); collide((-41.2, 112.8, 0.0), (-36.8, 117.2, 0.7))
    for k in range(8): box('p_tg', (-40.8 + k * 0.5, 113.2, TOP + 0.5), (-40.6 + k * 0.5, 116.8, TOP + 0.62 + 0.04 * k), show=80)    # LP blades, laid out
    barrier_line((-41.5, 103.5), (-35.5, 103.5)); barrier_line((-35.5, 103.5), (-35.5, 121.0))
    # THE WORKSHOP CORNER (north-east of the set): benches with vices, a pillar drill, a cabinet, a parts washer
    for (xx, yy) in ((-13.0, 112.0), (-13.0, 116.0)):
        box('p_wood', (xx - 1.0, yy - 0.4, 0.9), (xx + 1.0, yy + 0.4, 0.95), bottom=True)
        box('p_steel_b', (xx - 0.95, yy - 0.35, 0.0), (xx + 0.95, yy + 0.35, 0.9), top=False, show=200)
        box('p_steel', (xx + 0.6, yy - 0.1, 0.95), (xx + 0.8, yy + 0.1, 1.1), show=80)                               # a vice
        collide((xx - 1.0, yy - 0.4, 0.0), (xx + 1.0, yy + 0.4, 0.95))
    cyl('p_steel_b', (-9.0, 114.0, TOP), (-9.0, 114.0, 1.7), 0.07, 8); box('p_steel_b', (-9.3, 113.8, 1.4), (-8.6, 114.4, 1.85))
    box('p_steel_b', (-9.4, 113.6, TOP), (-8.6, 114.4, 0.12)); collide((-9.4, 113.6, 0.0), (-8.6, 114.4, 1.85))
    tool_cabinet(-9.0, 117.5, (-1, 0))
    sign('p_paint_b', 'p_paint_w', 'EYE PROTECTION', (-14.5, Y1 - 0.02, 2.2), (0, -1), 0.1)
    # THE LUBE OIL SKID beside the set (west of the generator end): the tank, its pumps, the coolers, a drip tray
    box('p_paint_g', (-36.5, 72.0, TOP), (-34.5, 80.0, TOP + 0.15))
    box('p_tg_d', (-36.3, 72.3, TOP + 0.15), (-34.7, 77.0, TOP + 1.6))
    for yy in (78.0, 79.3): cyl('p_paint_b', (-35.5, yy, TOP + 0.5), (-35.5, yy, TOP + 1.2), 0.22, 10)
    for zz in (1.8, 2.1): cyl('p_paint_y', (-35.5, 72.5, TOP + zz), (-35.5, 79.5, TOP + zz), 0.06, 8, show=200)
    collide((-36.5, 72.0, 0.0), (-34.5, 80.0, 1.7))
    sign('p_paint_w', 'p_paint_k', 'LUBE OIL', (-36.32, 75.0, 1.2), (-1, 0), 0.1, show=80)
    # drip trays under the feed pumps, tags on the wall pipes' valves, insulation jacket bands on the main steam lines
    for yy in (22.0, 36.0, 50.0):
        box('p_grate', (-12.8, yy - 2.3, TOP), (-8.2, yy + 2.3, TOP + 0.08), show=200)
    for (xx, zz) in ((X1 - 1.2, 3.2), (X1 - 1.9, 3.2), (X0 + 1.2, 3.2)):
        for yy in (cols_y[2] + 3.0, cols_y[7] + 3.0, cols_y[12] + 3.0):
            box('p_paint_y', (xx - 0.004, yy + 0.25, zz + 0.35), (xx + 0.004, yy + 0.33, zz + 0.47), show=80)
            text('p_paint_k', 'V%d' % int(yy), (xx + 0.006, yy + 0.29, zz + 0.38), (0, 1, 0), (0, 0, 1), 0.05, show=80, out=(1, 0, 0))
    for (k, yy) in enumerate((2.0, 4.0, 7.0, 9.0)):
        for xx in (-8.0, -6.5, -10.0):
            cyl('p_alu_d', (xx - 0.05, yy, 9.0), (xx + 0.05, yy, 9.0), 0.47, 14, caps=False, show=200)


def annex_round3():
    ax0, ay0, ax1, ay1, ah = ANNEX
    X0, X1, Y0, Y1 = ax0 + 0.2, ax1 - 0.25, ay0 + 0.2, ay1 - 0.2
    c, cw = ANNEX_CEIL, CORR_X
    zone('ia_up')
    # THE STAIR in the corridor to the upper lobby (walkable), its handrail on the wall; the upper lobby's floor, walls,
    # ceiling, its door to the offices, its lamp; a guard rail round the stair's opening
    step_flight(cw + 0.15, X1 - 0.05, STAIR_Y0, UP_STAIR_TOP, TOP, c, 'p_conc_b')
    rail((X1 - 0.08, STAIR_Y0, TOP + 0.2), (X1 - 0.08, UP_STAIR_TOP, c), 0.9, 'p_alu', 1.4)
    rect('p_vinyl', X0, UP_Y, cw - 0.1, Y1, c + 0.02); rect('p_vinyl', cw - 0.1, UP_STAIR_TOP, X1, Y1, c + 0.02)
    quad('p_ceil', (X0, UP_Y, UP_CEIL), (X0, Y1, UP_CEIL), (X1, Y1, UP_CEIL), (X1, UP_Y, UP_CEIL))
    wall_holes('p_wall_i', (X0, UP_Y), (X0, Y1), c, UP_CEIL)
    wall_in('p_wall_i', (X1, UP_Y), (X1, Y1), c, UP_CEIL)
    wall_holes('p_wall_i', (X0, Y1), (X1, Y1), c, UP_CEIL)
    wall_in('p_wall_i', (X0, UP_Y), (X1, UP_Y), c, UP_CEIL)
    quad('p_paint_g', (-51.4, UP_Y + 0.02, c + 0.02), (-52.6, UP_Y + 0.02, c + 0.02), (-52.6, UP_Y + 0.02, c + 2.2), (-51.4, UP_Y + 0.02, c + 2.2))
    sign('p_paint_w', 'p_paint_k', 'OFFICES', (-52.0, UP_Y + 0.03, c + 2.5), (0, 1), 0.1, show=80)
    rail((cw - 0.1, STAIR_Y0, c), (cw - 0.1, UP_STAIR_TOP, c), 1.0, 'p_alu', 1.2)
    collide((cw - 0.15, STAIR_Y0, c), (cw - 0.05, UP_STAIR_TOP, c + 1.0))
    box('p_panel_lt', (-52.0, 110.0, UP_CEIL - 0.03), (-50.8, 111.2, UP_CEIL), bottom=True, top=False)
    LIGHTS_IN.append((-51.0, 110.5, UP_CEIL - 0.4, 0.9))
    # THE HEALTH-PHYSICS CHECKPOINT in the change room by the corridor door: two whole-body portal monitors, turnstiles
    zone('ia_hp')
    for (k, yy) in enumerate((-17.0, -14.2)):
        for s in (-0.55, 0.55): box('p_panel', (-49.0 + s - 0.12, yy - 0.5, TOP), (-49.0 + s + 0.12, yy + 0.5, 2.25))
        box('p_panel', (-49.67, yy - 0.5, 2.25), (-48.33, yy + 0.5, 2.45))
        box('p_screen', (-48.43, yy - 0.2, 1.5), (-48.42, yy + 0.2, 1.8), show=80)
        box('p_led_g', (-49.1, yy - 0.05, 2.45), (-48.9, yy + 0.05, 2.5), show=80)
        for s in (-0.55, 0.55): collide((-49.0 + s - 0.12, yy - 0.5, 0.0), (-49.0 + s + 0.12, yy + 0.5, 2.45))
    for yy in (-11.8, -11.0):
        cyl('p_alu', (-49.0, yy, TOP), (-49.0, yy, 1.0), 0.12, 10, show=80)
        for k in range(3):
            a = TAU * k / 3
            beam('p_alu', (-49.0, yy, 0.95), (-49.0 + 0.45 * math.cos(a), yy, 0.95 + 0.2 * math.sin(a)), 0.03, show=80)
    sign('p_paint_y', 'p_paint_k', 'CONTROLLED AREA - MONITOR OUT', (-47.62, -15.5, 2.6), (-1, 0), 0.08)
    # THE BREAK ROOM: four tables with chairs, the counter with a sink and a coffee machine, a fridge, a vending machine,
    # a notice board, a clock
    zone('ia_break')
    ya, yb = ROOMS[4][0], ROOMS[4][1]
    for (tx, ty) in ((-54.0, 100.0), (-54.0, 106.0), (-50.5, 100.0), (-50.5, 106.0)):
        box('p_desk', (tx - 0.6, ty - 1.0, 0.72), (tx + 0.6, ty + 1.0, 0.76), bottom=True)
        cyl('p_steel', (tx, ty, TOP), (tx, ty, 0.72), 0.05, 6, show=80)
        for (dx, dy) in ((-0.9, -0.5), (-0.9, 0.5), (0.9, -0.5), (0.9, 0.5)):
            box('p_paint_r', (tx + dx - 0.2, ty + dy - 0.2, 0.44), (tx + dx + 0.2, ty + dy + 0.2, 0.48), show=80)
            box('p_paint_r', (tx + dx + (0.2 if dx > 0 else -0.24), ty + dy - 0.2, 0.48), (tx + dx + (0.24 if dx > 0 else -0.2), ty + dy + 0.2, 0.9), show=80)
            for (ex, ey) in ((-0.17, -0.17), (0.17, 0.17)): cyl('p_steel', (tx + dx + ex, ty + dy + ey, TOP), (tx + dx + ex, ty + dy + ey, 0.44), 0.012, 4, show=80)
        collide((tx - 0.6, ty - 1.0, 0.0), (tx + 0.6, ty + 1.0, 0.76))
    box('p_desk', (X0, 110.0, 0.0), (X0 + 0.65, 117.0, 0.92)); collide((X0, 110.0, 0.0), (X0 + 0.65, 117.0, 0.92))
    box('p_steel', (X0 + 0.1, 112.0, 0.86), (X0 + 0.5, 112.6, 0.93), show=80)                                       # the sink
    box('p_paint_k', (X0 + 0.1, 114.0, 0.92), (X0 + 0.5, 114.35, 1.35), show=80)                                    # the coffee machine
    box('p_paint_w', (X0 + 0.02, 117.3, 0.0), (X0 + 0.72, 118.0, 1.8)); collide((X0, 117.3, 0.0), (X0 + 0.72, 118.0, 1.8))   # the fridge
    box('p_paint_b', (cw - 1.0, 116.6, 0.0), (cw - 0.15, 117.6, 1.85)); box('p_screen', (cw - 1.01, 116.75, 0.9), (cw - 1.0, 117.45, 1.7), show=80)
    collide((cw - 1.0, 116.6, 0.0), (cw - 0.15, 117.6, 1.85))
    box('p_cork', (X0, 102.0, 1.2), (X0 + 0.03, 104.4, 2.0), show=80)
    cyl('p_paint_w', (X0 + 0.02, 108.0, 2.6), (X0 + 0.05, 108.0, 2.6), 0.18, 16, show=80)
    # THE CONTROL ROOM's things: binders on a shelf on the south wall, mugs and procedures on the desks, the status board
    # (alarm tiles) and a whiteboard on the east wall, a kitchenette corner
    zone('ia_ctrl')
    ya, yb = ROOMS[2][0], ROOMS[2][1]
    cx0, cx1 = X0, cw - 0.1
    for sh in (1.3, 1.75):
        box('p_steel_b', (cx0 + 5.0, ya + 0.1, sh - 0.02), (cx0 + 8.5, ya + 0.4, sh), show=80)
        for k in range(30):
            g = ('p_binder_b', 'p_binder_r', 'p_binder_y', 'p_binder_b', 'p_paint_w')[k % 5]
            box(g, (cx0 + 5.05 + k * 0.115, ya + 0.12, sh), (cx0 + 5.14 + k * 0.115, ya + 0.38, sh + 0.32 - 0.02 * (k % 3)), show=80)
    for k in range(6):
        yy = ya + 9.0 + k * 3.2
        xd = cx0 + 4.2 + abs(k - 2.5) * 0.35
        cyl('p_paint_w' if k % 2 else 'p_paint_r', (xd + 0.55, yy - 0.6, 0.76), (xd + 0.55, yy - 0.6, 0.86), 0.04, 8, show=80)
        box('p_paint_w', (xd + 0.5, yy + 0.2, 0.76), (xd + 0.72, yy + 0.5, 0.775), show=80)
        box('p_binder_b', (xd + 0.6, yy + 0.55, 0.76), (xd + 0.85, yy + 0.85, 0.8), show=80)
    # the status board: a grid of alarm tiles (some lit), its frame
    bx, by0, by1 = cx1 - 0.02, ya + 26.0, ya + 33.0
    box('p_paint_k', (bx - 0.04, by0, 1.6), (bx, by1, 3.2))
    for i in range(14):
        for j in range(5):
            g = 'p_led_r' if (i * 7 + j * 3) % 23 == 0 else 'p_led_a' if (i * 5 + j) % 17 == 0 else 'p_tile_off'
            box(g, (bx - 0.05, by0 + 0.15 + i * 0.48, 1.75 + j * 0.28), (bx - 0.04, by0 + 0.55 + i * 0.48, 1.97 + j * 0.28), show=80)
    box('p_paint_w', (bx - 0.03, ya + 34.5, 1.0), (bx, ya + 37.0, 2.2), show=80)                                     # whiteboard
    for k in range(5): box('p_paint_b', (bx - 0.035, ya + 34.8 + k * 0.3, 1.9 - k * 0.12), (bx - 0.03, ya + 35.6 + k * 0.25, 1.92 - k * 0.12), show=80)
    box('p_desk', (cx1 - 0.6, ya + 0.3, 0.0), (cx1, ya + 2.6, 0.92)); collide((cx1 - 0.6, ya + 0.3, 0.0), (cx1, ya + 2.6, 0.92))   # kitchenette
    box('p_paint_k', (cx1 - 0.5, ya + 0.5, 0.92), (cx1 - 0.2, ya + 0.8, 1.25), show=80)
    box('p_steel', (cx1 - 0.5, ya + 1.2, 0.88), (cx1 - 0.15, ya + 1.7, 0.93), show=80)
    cyl('p_paint_w', (cx1 - 0.35, ya + 2.2, 0.92), (cx1 - 0.35, ya + 2.2, 1.12), 0.08, 10, show=80)


def round3_insides():
    hall_round3()
    annex_round3()

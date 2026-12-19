# THE POWER STATION'S EXTERIOR DETAIL AND ITS INSTANCED FITTINGS (2026-12-19, agent "nuclear", round 2; the owner: "hyper
# realistic"). exec'd by make_station.py after its own definitions (it REDEFINES light_mast and cctv) and before BUILD.
#
# INSTANCING: the floodlight masts, the road lamps and the camera poles are DESIGNS ON PLOTS (engine/place_plots.h): one
# model each in its own frame (mast.mesh / lamp.mesh / cctv.mesh + .col), on the GPU once, and a `plot` line per copy in
# place.pkg (between the PLOTS markers: this script writes them). A plot turns by QUARTER TURNS only, so a mast's aim
# is the nearest of the four ways (they all aim along the fence or the road). Their sets: `s` the whole fitting (within
# 450 m), `p` its small parts - lens frames, brackets, cable glands (within 160 m), `l1` the bare pole (within 1 300 m),
# `l2` a thin stick (the box: beyond).
# EXTERIOR DETAIL (`detail_*`, small parts in the 80 / 200 / 500 m groups): the turbine hall's gutters, corner and plinth
# flashings, the panel laps, the roller doors; the cooling towers' rim platform; the reactors' personnel airlocks and
# pipe bridges; kerbs, gullies, containers and inner car parks on the ground.

DESIGN_PLOTS = []        # (design, turns, x, y): script space, the plot's origin on the ground
_DESIGNS = {}            # name -> (groups, col lines)


def _turns_for(dx, dy):
    """Quarter turns (place_plots.h: counter-clockwise from above, 0 = the front faces south = script -Y) whose front is
    nearest to the script-space way (dx, dy)."""
    gx, gz = dx, -dy                         # the way in game space
    if abs(gx) > abs(gz): return 1 if gx > 0 else 3
    return 0 if gz > 0 else 2


def _design(name, build):
    """Make a design's model once, in its own frame (script space: the origin on the ground, the FRONT toward -Y)."""
    if name in _DESIGNS: return
    saved_G = dict(G); G.clear()
    saved = (list(COL), list(LIGHTS), list(LIGHTS_IN), list(SHELTERS))
    COL[:] = []; LIGHTS[:] = []; LIGHTS_IN[:] = []
    build()
    groups = dict(G)
    col = []
    for (lo, hi) in COL: col.append('box %.3f %.3f %.3f %.3f %.3f %.3f' % (lo[0], lo[2], -hi[1], hi[0], hi[2], -lo[1]))
    for p in LIGHTS: col.append('light %.3f %.3f %.3f' % (p[0], p[2], -p[1]))
    _DESIGNS[name] = (groups, col)
    G.clear(); G.update(saved_G)
    COL[:], LIGHTS[:], LIGHTS_IN[:], SHELTERS[:] = [list(x) for x in saved]


def _mast_model(h, heads, lamp_only=False):
    def build():
        zone('s')
        cyl('p_galv', (0, 0, TOP), (0, 0, h), 0.2 if h > 10 else 0.09, 10, r1=0.1 if h > 10 else 0.06)
        box('p_conc', (-0.5, -0.5, TOP), (0.5, 0.5, 0.5))
        if h > 10:
            beam('p_galv', (-0.9, 0, h), (0.9, 0, h), 0.08); beam('p_galv', (0, -0.3, h), (0, 0.9, h), 0.08)
            box('p_paint_k', (-0.25, 0.18, 1.0), (0.25, 0.32, 1.7))                          # the switch box
        else:
            beam('p_galv', (0, 0, h), (0, -1.2, h + 0.15), 0.06)
        for s in heads:
            cx, cy = s, (-0.25 if h > 10 else -1.2)
            box('p_paint_k', (cx - 0.28, cy - 0.28, h - 0.05), (cx + 0.28, cy + 0.28, h + 0.30 if h > 10 else h + 0.2))
            box('p_lamp_w', (cx - 0.24, cy - 0.24, h - 0.09), (cx + 0.24, cy + 0.24, h - 0.05), bottom=True)
        zone('p')
        for s in heads:
            cx, cy = s, (-0.25 if h > 10 else -1.2)
            for e in (-0.29, 0.29): box('p_galv', (cx + e - 0.02, cy - 0.3, h - 0.1), (cx + e + 0.02, cy + 0.3, h - 0.04))   # lens frame
            cyl('p_paint_k', (cx, cy + 0.28, h + 0.1), (cx, cy + 0.45, h + 0.1), 0.03, 6)                                    # cable gland
        for k in range(4):                                                                                                   # base bolts
            a = TAU * (k + 0.5) / 4
            cyl('p_steel', (0.32 * math.cos(a), 0.32 * math.sin(a), 0.5), (0.32 * math.cos(a), 0.32 * math.sin(a), 0.6), 0.03, 6)
        if h > 10:
            for z in range(2, int(h) - 1, 1):                                                                                 # step bolts
                cyl('p_galv', (0.18, 0, float(z)), (0.32, 0, float(z)), 0.015, 4)
        zone('l1')
        cyl('p_galv', (0, 0, TOP), (0, 0, h), 0.2 if h > 10 else 0.09, 6, caps=False)
        for s in heads: box('p_paint_k', (s - 0.28, -0.53, h - 0.05), (s + 0.28, 0.03, h + 0.3))
        zone('l2')
        beam('p_galv', (0, 0, TOP), (0, 0, h), 0.3 if h > 10 else 0.15)
        collide((-0.25, -0.25, 0.0), (0.25, 0.25, h))
        LIGHTS.append((0.0, -5.0 if h > 10 else -3.0, h - 1.0))
    return build


def _cctv_model():
    zone('s')
    cyl('p_galv', (0, 0, TOP), (0, 0, 6.5), 0.09, 8)
    box('p_conc', (-0.3, -0.3, TOP), (0.3, 0.3, 0.3))
    for sg in (-1, 1):
        beam('p_galv', (0, 0, 6.3), (0, sg * 0.5, 6.3), 0.04)
        box('p_paint_w', (-0.09, sg * 0.5 - 0.25, 6.05), (0.09, sg * 0.5 + 0.25, 6.27), bottom=True)
        box('p_paint_k', (-0.07, sg * 0.75 - 0.01, 6.09), (0.07, sg * 0.75 + 0.01, 6.23))
    zone('p')
    for sg in (-1, 1):
        box('p_paint_w', (-0.11, sg * 0.5 - 0.27, 6.27), (0.11, sg * 0.5 + 0.30, 6.30))           # sun shield
        cyl('p_paint_k', (0, sg * 0.2, 6.3), (0, sg * 0.2, 5.9), 0.012, 4)                         # cable
    box('p_paint_w', (-0.15, 0.09, 2.6), (0.15, 0.25, 3.1))                                          # the junction box
    zone('l1')
    cyl('p_galv', (0, 0, TOP), (0, 0, 6.5), 0.09, 4, caps=False)
    zone('l2')
    beam('p_galv', (0, 0, TOP), (0, 0, 6.5), 0.1)
    collide((-0.12, -0.12, 0.0), (0.12, 0.12, 6.5))


def light_mast(x, y, aim, h=18.0, name='masts'):            # (replaces make_station.py's: a plot of the `mast` design)
    _design('mast', _mast_model(18.0, (-0.6, 0.6)))
    DESIGN_PLOTS.append(('mast', _turns_for(aim[0] - x, aim[1] - y), x, y))
    # (round 4) its pool of light on the ground at night: a night spot with its own reach, aimed out and down
    ax_, ay_ = aim[0] - x, aim[1] - y; L = math.hypot(ax_, ay_) or 1.0; ax_, ay_ = ax_ / L, ay_ / L
    LIGHTS_IN.append((x + ax_ * 0.4, y + ay_ * 0.4, h - 0.3, 7.0, 'spot', round(ax_ * 0.6, 3), -1, round(-ay_ * 0.6, 3), 30, 60, 'night', 'reach', 40))


def cctv(x, y, aim):                                        # (replaces make_station.py's: a plot of the `cctv` design; its cameras look both ways along `aim`)
    _design('cctv', _cctv_model)
    DESIGN_PLOTS.append(('cctv', _turns_for(-aim[1], aim[0]), x, y))     # (the design's cameras look along its x)


def road_lamp(x, y, toward):
    _design('lamp', _mast_model(8.0, (0.0,)))
    DESIGN_PLOTS.append(('lamp', _turns_for(toward[0], toward[1]), x, y))


def write_designs(out_dir, pkg_path):
    for nm, (groups, col) in _DESIGNS.items():
        write_mesh(os.path.join(out_dir, nm + '.mesh'), groups)
        with open(os.path.join(out_dir, nm + '.col'), 'w') as f:
            f.write('# the %s design (station_detail.py): game space, its own frame (the origin on the ground, the front south)\n' % nm)
            for ln in col: f.write(ln + '\n')
    # the manifest's plot section, between its markers
    txt = open(pkg_path, encoding='utf-8').read()
    a, b = '# PLOTS BEGIN', '# PLOTS END'
    i, j = txt.index(a), txt.index(b)
    lines = [a + ' (written by tools/power/station_detail.py - do not edit by hand)']
    for nm in _DESIGNS: lines.append('design %s model %s.mesh col %s.col' % (nm, nm, nm))
    lines.append('plots read 1500 free 1900 shell s 450 500 props p 160 190 plain l1 1300 1400 box l2')
    for k, (nm, t, x, y) in enumerate(DESIGN_PLOTS): lines.append('plot %s 0 0 %d %.3f %.3f %.3f %d' % (nm, t, x, TOP - 0.06, -y, k + 1))
    txt = txt[:i] + '\n'.join(lines) + '\n' + txt[j:]
    open(pkg_path, 'w', encoding='utf-8', newline='\n').write(txt)
    return len(DESIGN_PLOTS)


# ================================================================== exterior detail
def detail_hall():
    x0, y0, x1, y1, h = HALL
    xm = (x0 + x1) / 2
    zone('hall')
    # eaves gutters (a box channel on brackets) with their outlets into the downpipes
    for (xe, s) in ((x0 - 0.6, -1), (x1 + 0.6, 1)):
        box('p_galv', (xe - 0.18, y0 - 0.6, h - 0.32), (xe + 0.18, y1 + 0.6, h - 0.05), bottom=True)
        for yy in range(int(y0), int(y1), 3): box('p_galv', (xe - 0.2, yy - 0.02, h - 0.35), (xe + 0.2, yy + 0.02, h - 0.02), show=200)
    # corner flashings, the plinth's drip flashing, panel laps every 6 m on the gables
    for (cx, cy) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
        box('p_galv', (cx - 0.14, cy - 0.14, 6.0), (cx + 0.14, cy + 0.14, h), show=500)
    for (a, b) in (((x0 - 0.08, y0 - 0.08), (x1 + 0.08, y0 - 0.08)), ((x1 + 0.08, y0 - 0.08), (x1 + 0.08, y1 + 0.08)), ((x1 + 0.08, y1 + 0.08), (x0 - 0.08, y1 + 0.08)), ((x0 - 0.08, y1 + 0.08), (x0 - 0.08, y0 - 0.08))):
        box('p_galv', (min(a[0], b[0]) - 0.04, min(a[1], b[1]) - 0.04, 5.95), (max(a[0], b[0]) + 0.04, max(a[1], b[1]) + 0.04, 6.08), show=500)
    for z in (12.0, 18.0, 24.0):
        for (yy, sg) in ((y0, -1), (y1, 1)):
            box('p_clad_d', (x0 + 0.2, yy + sg * 0.01 - 0.015, z - 0.04), (x1 - 0.2, yy + sg * 0.01 + 0.015, z + 0.04), show=500)
    # THE ROLLER DOOR on the north gable (the laydown area inside): a curtain of slats, guides, the coil box, bollards
    dx0, dx1, dh = -41.0, -35.0, 7.0
    quad('p_door', (dx1, y1 + 0.06, TOP), (dx0, y1 + 0.06, TOP), (dx0, y1 + 0.06, dh), (dx1, y1 + 0.06, dh))
    for k in range(int(dh / 0.12)):
        z = TOP + 0.12 * k
        box('p_steel', (dx0, y1 + 0.06, z), (dx1, y1 + 0.085, z + 0.02), show=200)
    for xx in (dx0 - 0.12, dx1 + 0.12): box('p_galv', (xx - 0.1, y1, TOP), (xx + 0.1, y1 + 0.25, dh + 0.3))
    box('p_galv', (dx0 - 0.3, y1, dh + 0.1), (dx1 + 0.3, y1 + 0.7, dh + 0.9), bottom=True)
    box('p_paint_y', (dx0 - 0.02, y1 + 0.05, TOP), (dx1 + 0.02, y1 + 0.09, TOP + 0.3), show=200)
    for xx in (dx0 - 0.8, dx1 + 0.8): bollard(xx, y1 + 0.8)
    text('p_paint_k', 'KEEP CLEAR', ((dx0 + dx1) / 2, y1 + 0.1, dh + 1.3), (-1, 0, 0), (0, 0, 1), 0.35, show=200, out=(0, 1, 0))
    # the rotor door: guides and the coil box over it
    for xx in (xm - 5.15, xm + 5.15): box('p_galv', (xx - 0.12, y0 - 0.3, TOP), (xx + 0.12, y0, 10.3))
    box('p_galv', (xm - 5.4, y0 - 0.9, 10.0), (xm + 5.4, y0, 11.0), bottom=True)
    box('p_paint_y', (xm - 5.0, y0 - 0.12, TOP), (xm + 5.0, y0 - 0.08, TOP + 0.3), show=200)
    for xx in (xm - 6.0, xm + 6.0): bollard(xx, y0 - 0.9)


def detail_hall_glass():
    """The hall's windows from INSIDE (in the inside's stream): glass toward the hall in each opening of the inner skin."""
    x0, y0, x1, y1, h = HALL
    zone('ih_shell')
    n = 16; bay = (y1 - y0 - 8.0) / n
    for i in range(n):
        ya, yb = y0 + 4.0 + i * bay + bay * 0.14, y0 + 4.0 + i * bay + bay * 0.86
        quad('p_glass_in', (x0 + 0.02, ya, 9.0), (x0 + 0.02, yb, 9.0), (x0 + 0.02, yb, 24.0), (x0 + 0.02, ya, 24.0))       # west: looks east
        quad('p_glass_in', (x1 - 0.02, yb, 9.0), (x1 - 0.02, ya, 9.0), (x1 - 0.02, ya, 24.0), (x1 - 0.02, yb, 24.0))       # east: looks west
        for (xw, s) in ((x0 + 0.25, 1), (x1 - 0.25, -1)):                                                                  # the reveals
            for (za, zb) in ((9.0, 9.08), (23.92, 24.0)): box('p_galv', (min(xw, xw - s * 0.25), ya, za), (max(xw, xw - s * 0.25), yb, zb), show=200)
            for yy in (ya, yb): box('p_galv', (min(xw, xw - s * 0.25), yy - 0.04, 9.0), (max(xw, xw - s * 0.25), yy + 0.04, 24.0), show=200)
            for zz in (12.75, 16.5, 20.25): box('p_galv', (min(xw, xw - s * 0.25), ya, zz - 0.04), (max(xw, xw - s * 0.25), yb, zz + 0.04), show=200)


def detail_towers():
    for (cx, cy, nm) in ((-62.0, 215.0, 'ct1'), (62.0, 215.0, 'ct2')):
        zone(nm)
        H = 150.0; rtop = ct_radius(H, H)
        # the rim walkway: a grating ring outside the mouth, its handrail, the posts
        lathe('p_grate', cx, cy, [(rtop + 0.45, H + 0.12), (rtop + 1.6, H + 0.12)], 72)
        disc('p_grate', cx, cy, H + 0.05, rtop + 1.6, 72, r_in=rtop + 0.45, down=True)
        for zz in (H + 0.6, H + 1.15): lathe('p_paint_y', cx, cy, [(rtop + 1.58, zz - 0.03), (rtop + 1.58, zz + 0.03)], 72, show=500)
        for i in range(72):
            a = TAU * i / 72
            beam('p_galv', (cx + (rtop + 1.58) * math.cos(a), cy + (rtop + 1.58) * math.sin(a), H + 0.12), (cx + (rtop + 1.58) * math.cos(a), cy + (rtop + 1.58) * math.sin(a), H + 1.15), 0.05, show=500)
            if i % 6 == 0: beam('p_galv', (cx + (rtop + 0.5) * math.cos(a), cy + (rtop + 0.5) * math.sin(a), H - 0.9), (cx + (rtop + 1.55) * math.cos(a), cy + (rtop + 1.55) * math.sin(a), H + 0.1), 0.12, show=500)
        # soot at the mouth: a dark band inside and over the lip
        lathe('p_streak', cx, cy, [(rtop + 0.47, H - 1.0), (rtop + 0.47, H + 0.08)], 72, show=1200)
        # the inlet's shadowed inside: a dark ring of rain zone under the fill, the cold-water basin's sump and its screens
        rl = ct_radius(9.5, H)
        lathe('p_conc_in', cx, cy, [(rl - 0.5, 0.95), (rl - 0.5, 9.0)], 72, inward=True)
        for k in range(24):
            a = TAU * k / 24
            px, py = cx + (rl - 6.0) * math.cos(a), cy + (rl - 6.0) * math.sin(a)
            box('p_conc', (px - 0.3, py - 0.3, 0.9), (px + 0.3, py + 0.3, 9.0), show=500)       # the fill's columns


def detail_reactors():
    for (cx, cy, nm) in ((60.0, 85.0, 'unit1'), (60.0, 5.0, 'unit2')):
        zone(nm)
        R = 21.0
        # the personnel airlock on the south: a concrete box with a steel door, a lamp, the radiation sign
        ax, ay = cx + 8.0, cy - R - 3.2
        box('p_conc', (ax - 2.2, ay - 1.8, TOP), (ax + 2.2, cy - R + 1.0, 4.2), col=True)
        quad('p_paint_g', (ax - 0.6, ay - 1.83, TOP), (ax + 0.6, ay - 1.83, TOP), (ax + 0.6, ay - 1.83, 2.3), (ax - 0.6, ay - 1.83, 2.3))
        box('p_steel', (ax - 0.7, ay - 1.86, TOP), (ax + 0.7, ay - 1.8, 2.4), show=200) if False else None
        for e in (-0.66, 0.66): box('p_galv', (ax + e - 0.05, ay - 1.9, TOP), (ax + e + 0.05, ay - 1.8, 2.35), show=200)
        box('p_lamp_w', (ax - 0.15, ay - 2.1, 2.6), (ax + 0.15, ay - 1.8, 2.75), bottom=True, show=500)
        LIGHTS_IN.append((ax, ay - 3.0, 2.6, 0.6))
        trefoil('p_paint_y', 'p_paint_k', (ax + 1.4, ay - 1.83, 1.7), (1, 0, 0), (0, 0, 1), 0.3, show=200)
        text('p_paint_k', 'PERSONNEL AIRLOCK', (ax, ay - 1.84, 3.2), (1, 0, 0), (0, 0, 1), 0.2, show=200, out=(0, -1, 0))
        # the pipe bridge from the auxiliary building over to the drum (west), on two portals
        for k, yy in enumerate((cy - 6.0, cy + 6.0)):
            for xx in (cx - R - 2.0,):
                box('p_steel', (xx - 0.2, yy - 0.2, TOP), (xx + 0.2, yy + 0.2, 16.0)); collide((xx - 0.2, yy - 0.2, 0.0), (xx + 0.2, yy + 0.2, 16.0))
        for (off, r, g) in ((-1.2, 0.4, 'p_alu'), (0.0, 0.3, 'p_paint_g'), (1.2, 0.25, 'p_pipe')):
            cyl(g, (cx - R - 2.0, cy - 7.0, 16.3 + off * 0.3), (cx - R - 2.0, cy + 7.0, 16.3 + off * 0.3), r, 10, show=500) if False else None
        box('p_steel', (cx - R - 2.6, cy - 7.0, 15.9), (cx - R - 1.4, cy + 7.0, 16.1), show=500)
        # weathering: more streaks from the ring beam and from the hatch, moss low on the north
        for k in range(60):
            a = RNG.uniform(0, TAU); w = RNG.uniform(0.2, 0.9); ln = RNG.uniform(2.0, 14.0)
            zt = RNG.uniform(6.0, 40.0) if k % 3 else 41.6
            def P(z_, off): return (cx + (R + 0.04) * math.cos(a + off / R), cy + (R + 0.04) * math.sin(a + off / R), z_)
            quad('p_streak', P(zt - ln, -w * 0.12), P(zt - ln, w * 0.12), P(zt, w / 2), P(zt, -w / 2), None, 900)
        lathe('p_conc_d', cx, cy, [(R + 0.035, 0.0), (R + 0.035, 1.4)], 64, show=500)          # the splash band


def detail_ground():
    zone('kerbs')
    # kerbs along the spine road and the cross roads (the road's edge 0.35 inside its paint), gullies every 20 m
    for (xa, ya, xb, yb, w) in ((GATE_X, -209.9, GATE_X, -63.5, 7.0), (-118.0, -60.0, 118.0, -60.0, 7.0), (-118.0, 140.0, 118.0, 140.0, 7.0)):
        if abs(xb - xa) < 0.01:
            for s in (-1, 1):
                xx = xa + s * (w / 2 + 0.08)
                box('p_conc_b', (xx - 0.08, ya, TOP), (xx + 0.08, yb, TOP + 0.15), show=500)
                for yy in range(int(ya) + 10, int(yb), 20): box('p_grate', (xx - s * 0.55 - 0.25, yy - 0.4, TOP + 0.035), (xx - s * 0.55 + 0.25, yy + 0.4, TOP + 0.045), show=200)
        else:
            for s in (-1, 1):
                yy = ya + s * (w / 2 + 0.08)
                for (sa, sb) in ((-114.9, -91.0), (-85.0, 15.0), (21.0, 56.5), (63.5, 114.9)):
                    if sb - sa < 1.0: continue
                    box('p_conc_b', (sa, yy - 0.08, TOP), (sb, yy + 0.08, TOP + 0.15), show=500)
                for xx in range(int(xa) + 10, int(xb), 20): box('p_grate', (xx - 0.4, yy - s * 0.55 - 0.25, TOP + 0.035), (xx + 0.4, yy - s * 0.55 + 0.25, TOP + 0.045), show=200)
    # road lamps along the spine road (instanced: the `lamp` design), every 30 m on its east side
    for yy in range(-200, -60, 30): road_lamp(GATE_X + 4.6, float(yy), (-1.0, 0.0))
    for xx in (-100, -60, -20, 20, 100): road_lamp(float(xx), -64.6, (0.0, 1.0))
    # shipping containers and a skip by the workshops (store yard), corrugated steel in three colours
    zone('store')
    for (k, (x, y, rot, g)) in enumerate(((-112.0, -47.0, 0, 'p_cont_b'), (-112.0, -49.6, 0, 'p_cont_r'), (-112.0, -48.3, 1, 'p_cont_g'), (-104.0, -47.0, 0, 'p_cont_b'))):
        z0 = TOP + (2.59 if rot == 1 else 0.0)
        pass
        L, W, Hc = 6.06, 2.44, 2.59
        box(g, (x, y - W / 2, z0), (x + L, y + W / 2, z0 + Hc), bottom=True)
        for e in range(int(L / 0.3)):
            xx = x + 0.15 + e * 0.3
            for yy in (y - W / 2 - 0.03, y + W / 2):
                box(g, (xx - 0.06, yy, z0 + 0.1), (xx + 0.06, yy + 0.03, z0 + Hc - 0.1), show=200)
        for xx in (x, x + L):
            for yy in (y - W / 2, y + W / 2): box('p_steel', (xx - 0.08, yy - 0.08, z0), (xx + 0.08, yy + 0.08, z0 + Hc), show=200)
        for k2 in range(4): box('p_steel', (x + L - 0.01, y - 0.9 + k2 * 0.6, z0 + 0.2), (x + L + 0.04, y - 0.86 + k2 * 0.6, z0 + Hc - 0.2), show=80)
        collide((x, y - W / 2, z0), (x + L, y + W / 2, z0 + Hc))
    # bays inside the fence for the staff's cars: by the administration and by the workshops
    zone('kerbs')
    for k in range(10):
        x = 78.0 + k * 2.6
        PARK.append((x + 1.3, -176.0, yaw_of(0.0, -1.0), 0.6))
        for xx in (x, x + 2.6): box('p_paint_w', (xx - 0.06, -178.5, TOP + 0.035), (xx + 0.06, -173.5, TOP + 0.04), show=200)
    box('p_conc_b', (77.0, -173.4, TOP), (105.0, -173.2, TOP + 0.15), show=500)


def detail_all():
    detail_hall()
    detail_towers()
    detail_reactors()
    detail_ground()

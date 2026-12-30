# THE POWER STATION, ROUND 3 (2026-12-19, agent "nuclear"; the owner: "make it even nicer. really super realistic and
# rich in objects and details"). exec'd by make_station.py after station_detail.py. What a working plant has lying and
# standing about - in the yard, on and at its buildings, in the hall and the annex's rooms - and its night lighting.
# Every small thing is in a zone of its area and in the 80 / 200 m groups (dropped first with distance); the hall's and
# the rooms' things are `ih_*` / `ia_*` zones (the inside's stream, read only near the hall). Solid where a walker would
# run into it (pallets, cabins, the forklift, racks, tables), not for what is small.

# ================================================================== small kit
def drum(x, y, g='p_drum_b', z=TOP, show=200):
    cyl(g, (x, y, z), (x, y, z + 0.88), 0.29, 10, show=show)
    for zz in (0.3, 0.58): cyl(g, (x, y, z + zz), (x, y, z + zz + 0.03), 0.30, 10, caps=False, show=80)
    cyl('p_paint_k', (x + 0.15, y, z + 0.88), (x + 0.15, y, z + 0.9), 0.03, 6, show=80)


def pallet(x, y, z=TOP, load=None, show=200):
    for k in range(3): box('p_wood', (x - 0.6, y - 0.5 + k * 0.45, z), (x + 0.6, y - 0.4 + k * 0.45, z + 0.1), show=show)
    for k in range(5): box('p_wood', (x - 0.6 + k * 0.27, y - 0.5, z + 0.1), (x - 0.5 + k * 0.27, y + 0.5, z + 0.14), show=show)
    if load == 'box': box('p_cardboard', (x - 0.55, y - 0.45, z + 0.14), (x + 0.55, y + 0.45, z + 1.0), show=show)
    elif load == 'sacks':
        for k in range(2): box('p_sack', (x - 0.55, y - 0.45 + k * 0.45, z + 0.14), (x + 0.55, y - 0.02 + k * 0.45, z + 0.4), show=show)
    elif load == 'drums':
        for (dx, dy) in ((-0.3, -0.25), (0.3, -0.25), (-0.3, 0.25), (0.3, 0.25)): drum(x + dx, y + dy, 'p_drum_b', z + 0.14, show)


def forklift(x, y, face=(1, 0)):
    fx, fy = face; rx, ry = -fy, fx
    def P(a, b, z): return (x + fx * a + rx * b, y + fy * a + ry * b, z)
    box('p_paint_y', (min(P(-1.2, -0.55, 0)[0], P(0.6, 0.55, 0)[0]), min(P(-1.2, -0.55, 0)[1], P(0.6, 0.55, 0)[1]), TOP + 0.3), (max(P(-1.2, -0.55, 0)[0], P(0.6, 0.55, 0)[0]), max(P(-1.2, -0.55, 0)[1], P(0.6, 0.55, 0)[1]), TOP + 1.1), bottom=True)
    box('p_paint_k', (min(P(-1.4, -0.5, 0)[0], P(-1.0, 0.5, 0)[0]), min(P(-1.4, -0.5, 0)[1], P(-1.0, 0.5, 0)[1]), TOP + 0.3), (max(P(-1.4, -0.5, 0)[0], P(-1.0, 0.5, 0)[0]), max(P(-1.4, -0.5, 0)[1], P(-1.0, 0.5, 0)[1]), TOP + 1.0))   # counterweight
    for (a, b) in ((-0.9, -0.5), (-0.9, 0.5), (0.3, -0.5), (0.3, 0.5)):           # the overhead guard's posts
        beam('p_paint_k', P(a, b, TOP + 1.1), P(a * 0.9, b, TOP + 2.1), 0.05, show=200)
    box('p_paint_k', (min(P(-1.0, -0.55, 0)[0], P(0.4, 0.55, 0)[0]), min(P(-1.0, -0.55, 0)[1], P(0.4, 0.55, 0)[1]), TOP + 2.08), (max(P(-1.0, -0.55, 0)[0], P(0.4, 0.55, 0)[0]), max(P(-1.0, -0.55, 0)[1], P(0.4, 0.55, 0)[1]), TOP + 2.14), bottom=True, show=200)
    for b in (-0.4, 0.4): beam('p_steel', P(0.7, b, TOP + 0.1), P(0.7, b, TOP + 2.4), 0.08, show=200)      # the mast
    for b in (-0.25, 0.25): beam('p_steel', P(0.75, b, TOP + 0.08), P(1.8, b, TOP + 0.08), 0.1, 0.04, show=200)  # forks
    for (a, b) in ((-0.9, -0.55), (-0.9, 0.55), (0.35, -0.55), (0.35, 0.55)):
        p = P(a, b, TOP + 0.3); cyl('p_tyre', (p[0] - rx * 0.1, p[1] - ry * 0.1, p[2]), (p[0] + rx * 0.1, p[1] + ry * 0.1, p[2]), 0.3, 10)
    box('p_fabric', (min(P(-0.6, -0.25, 0)[0], P(-0.2, 0.25, 0)[0]), min(P(-0.6, -0.25, 0)[1], P(-0.2, 0.25, 0)[1]), TOP + 1.1), (max(P(-0.6, -0.25, 0)[0], P(-0.2, 0.25, 0)[0]), max(P(-0.6, -0.25, 0)[1], P(-0.2, 0.25, 0)[1]), TOP + 1.55), show=200)
    lo, hi = P(-1.4, -0.6, 0), P(1.8, 0.6, 0)
    collide((min(lo[0], hi[0]), min(lo[1], hi[1]), 0.0), (max(lo[0], hi[0]), max(lo[1], hi[1]), 2.2))


def gas_cage(x, y):
    box('p_conc', (x - 1.6, y - 0.8, TOP), (x + 1.6, y + 0.8, TOP + 0.1))
    for xx in (x - 1.5, x + 1.5):
        for yy in (y - 0.7, y + 0.7): beam('p_galv', (xx, yy, TOP), (xx, yy, TOP + 2.0), 0.05)
    for z in (0.3, 1.0, 1.7):
        for (a, b) in (((x - 1.5, y - 0.7), (x + 1.5, y - 0.7)), ((x - 1.5, y + 0.7), (x + 1.5, y + 0.7)), ((x - 1.5, y - 0.7), (x - 1.5, y + 0.7)), ((x + 1.5, y - 0.7), (x + 1.5, y + 0.7))):
            beam('p_galv', (a[0], a[1], TOP + z), (b[0], b[1], TOP + z), 0.03, show=200)
    box('p_roof', (x - 1.7, y - 0.9, TOP + 2.0), (x + 1.7, y + 0.9, TOP + 2.06), bottom=True)
    for k in range(9):
        cx_, cy_ = x - 1.2 + (k % 5) * 0.55 + (0.27 if k >= 5 else 0.0), y - 0.3 + (0.6 if k >= 5 else 0.0)
        g = ('p_gas_b', 'p_gas_g', 'p_gas_r', 'p_gas_b', 'p_gas_g')[k % 5]
        cyl(g, (cx_, cy_, TOP + 0.1), (cx_, cy_, TOP + 1.45), 0.11, 8, show=200)
        ball(g, (cx_, cy_, TOP + 1.45), 0.11, 6, 3, show=200)
        cyl('p_brass', (cx_, cy_, TOP + 1.55), (cx_, cy_, TOP + 1.63), 0.035, 6, show=80)
    sign('p_paint_y', 'p_paint_k', 'COMPRESSED GAS', (x, y - 0.72, 1.9), (0, -1), 0.08, show=80)
    collide((x - 1.6, y - 0.8, 0.0), (x + 1.6, y + 0.8, 2.06))


def cable_drum(x, y, r=0.9, w=0.7, along=(1, 0)):
    ax, ay = along
    cyl('p_wood', (x - ax * w / 2, y - ay * w / 2, TOP + r), (x - ax * (w / 2 - 0.06), y - ay * (w / 2 - 0.06), TOP + r), r, 14, show=200)
    cyl('p_wood', (x + ax * (w / 2 - 0.06), y + ay * (w / 2 - 0.06), TOP + r), (x + ax * w / 2, y + ay * w / 2, TOP + r), r, 14, show=200)
    cyl('p_cable', (x - ax * (w / 2 - 0.06), y - ay * (w / 2 - 0.06), TOP + r), (x + ax * (w / 2 - 0.06), y + ay * (w / 2 - 0.06), TOP + r), r * 0.75, 14, caps=False, show=200)
    collide((x - abs(ax) * w / 2 - abs(ay) * r, y - abs(ay) * w / 2 - abs(ax) * r, 0.0), (x + abs(ax) * w / 2 + abs(ay) * r, y + abs(ay) * w / 2 + abs(ax) * r, 2 * r))


def skip(x, y):
    p = [(x - 2.0, y - 0.9), (x + 2.0, y - 0.9), (x + 2.0, y + 0.9), (x - 2.0, y + 0.9)]
    q = [(x - 2.6, y - 1.0), (x + 2.6, y - 1.0), (x + 2.6, y + 1.0), (x - 2.6, y + 1.0)]
    for e in range(4):
        a, b, c2, d2 = p[e], p[(e + 1) % 4], q[(e + 1) % 4], q[e]
        quad2('p_skip', (a[0], a[1], TOP + 0.15), (b[0], b[1], TOP + 0.15), (c2[0], c2[1], TOP + 1.5), (d2[0], d2[1], TOP + 1.5))
    quad('p_skip', (x - 2.0, y - 0.9, TOP + 0.15), (x + 2.0, y - 0.9, TOP + 0.15), (x + 2.0, y + 0.9, TOP + 0.15), (x - 2.0, y + 0.9, TOP + 0.15))
    box('p_rubble', (x - 1.8, y - 0.8, TOP + 0.15), (x + 1.6, y + 0.8, TOP + 0.9), show=200)
    collide((x - 2.6, y - 1.0, 0.0), (x + 2.6, y + 1.0, 1.5))


def cabin(x, y, label, face=(0, -1), L=6.0, W=2.5):
    """A portable site cabin on blocks: ribbed sides, a door with steps, windows with grilles, a label."""
    zone('cabins')
    box('p_cabin', (x - L / 2, y - W / 2, TOP + 0.3), (x + L / 2, y + W / 2, TOP + 2.9), bottom=True)
    box('p_galv', (x - L / 2 - 0.05, y - W / 2 - 0.05, TOP + 2.85), (x + L / 2 + 0.05, y + W / 2 + 0.05, TOP + 2.98))
    for xx in (x - L / 2 + 0.5, x + L / 2 - 0.5):
        for yy in (y - W / 2 + 0.4, y + W / 2 - 0.4): box('p_conc', (xx - 0.2, yy - 0.2, TOP), (xx + 0.2, yy + 0.2, TOP + 0.3), show=200)
    fy = face[1]
    yf = y + fy * (W / 2 + 0.01)
    quad('p_paint_g', (x - L / 2 + 0.6, yf, TOP + 0.35), (x - L / 2 + 1.5, yf, TOP + 0.35), (x - L / 2 + 1.5, yf, TOP + 2.35), (x - L / 2 + 0.6, yf, TOP + 2.35)) if fy < 0 else \
        quad('p_paint_g', (x - L / 2 + 1.5, yf, TOP + 0.35), (x - L / 2 + 0.6, yf, TOP + 0.35), (x - L / 2 + 0.6, yf, TOP + 2.35), (x - L / 2 + 1.5, yf, TOP + 2.35))
    for k in range(2):
        box('p_grate', (x - L / 2 + 0.5, min(yf, yf + fy * 0.9) - 0.0 + (0 if fy < 0 else 0), TOP + 0.1 * (k + 1)), (x - L / 2 + 1.6, max(yf, yf + fy * (0.9 - k * 0.3)), TOP + 0.1 * (k + 1) + 0.04), show=200)
    for xx in (x - 0.2, x + 1.6):
        a, b = (xx - 0.6, yf + fy * 0.01), (xx + 0.6, yf + fy * 0.01)
        if fy < 0: quad('p_win', (a[0], a[1], TOP + 1.3), (b[0], b[1], TOP + 1.3), (b[0], b[1], TOP + 2.2), (a[0], a[1], TOP + 2.2))
        else: quad('p_win', (b[0], b[1], TOP + 1.3), (a[0], a[1], TOP + 1.3), (a[0], a[1], TOP + 2.2), (b[0], b[1], TOP + 2.2))
        for k in range(5): box('p_galv', (xx - 0.6 + k * 0.3 - 0.01, yf + fy * 0.03 - 0.01, TOP + 1.28), (xx - 0.6 + k * 0.3 + 0.01, yf + fy * 0.03 + 0.01, TOP + 2.22), show=80)
    sign('p_paint_w', 'p_paint_k', label, (x + L / 2 - 1.3, yf, TOP + 2.55), (0, fy), 0.12, show=200)
    box('p_alu', (x + L / 2 - 0.4, y - 0.3, TOP + 2.0), (x + L / 2 + 0.25, y + 0.3, TOP + 2.5), show=200)       # an air conditioner
    collide((x - L / 2, y - W / 2, 0.0), (x + L / 2, y + W / 2, TOP + 2.98))
    SHELTERS.append((x - L / 2, y - W / 2, x + L / 2, y + W / 2, TOP + 2.98))
    LIGHTS_IN.append((x - L / 2 + 1.0, yf + fy * 1.0, TOP + 2.6, 0.4))


def bench(x, y, along=(1, 0)):
    ax, ay = along
    for s in (-0.8, 0.8):
        box('p_steel', (x + ax * s - 0.04 - abs(ay) * 0.2, y + ay * s - 0.04 - abs(ax) * 0.2, TOP), (x + ax * s + 0.04 + abs(ay) * 0.2, y + ay * s + 0.04 + abs(ax) * 0.2, TOP + 0.44), show=200)
    for k in range(3):
        o = -0.15 + k * 0.15
        box('p_wood', (x - abs(ax) * 0.95 + abs(ay) * o - 0.05 * abs(ay), y - abs(ay) * 0.95 + abs(ax) * o - 0.05 * abs(ax), TOP + 0.44), (x + abs(ax) * 0.95 + abs(ay) * o + 0.05 * abs(ay), y + abs(ay) * 0.95 + abs(ax) * o + 0.05 * abs(ax), TOP + 0.48), show=200)


def bin_(x, y, g='p_paint_g'):
    cyl(g, (x, y, TOP), (x, y, TOP + 0.95), 0.28, 10, show=200)
    cyl('p_paint_k', (x, y, TOP + 0.95), (x, y, TOP + 1.0), 0.3, 10, show=200)


def hydrant(x, y):
    cyl('p_paint_r', (x, y, TOP), (x, y, TOP + 0.75), 0.11, 8, show=200)
    ball('p_paint_r', (x, y, TOP + 0.75), 0.11, 8, 4, show=200)
    for (dx, dy) in ((1, 0), (-1, 0)): cyl('p_paint_r', (x, y, TOP + 0.5), (x + dx * 0.2, y + dy * 0.2, TOP + 0.5), 0.05, 6, show=80)
    collide((x - 0.15, y - 0.15, 0.0), (x + 0.15, y + 0.15, 0.85))


def bicycle(x, y, paint):
    """A bicycle along y (its front at +y): tyres and rims as rings, spokes, a diamond frame, cranks, saddle and bar. Some 700 triangles, gone at 80 m."""
    P = lambda b, h, s=0.0: (x + s, y + b, TOP + h)
    R, n = 0.34, 18
    for c in (-0.52, 0.52):
        for e in range(n):
            a0, a1 = TAU * e / n, TAU * (e + 1) / n
            for g, r, w in (('p_tyre', R - 0.018, 0.018), ('p_galv', R - 0.042, 0.009)):
                cyl(g, P(c + r * math.cos(a0), R + r * math.sin(a0)), P(c + r * math.cos(a1), R + r * math.sin(a1)), w, 5, caps=False, show=80)
        for e in range(9):
            a = TAU * e / 9
            beam('p_galv', P(c, R, 0.02 if e % 2 else -0.02), P(c + (R - 0.04) * math.cos(a), R + (R - 0.04) * math.sin(a)), 0.004, show=40, ends=False)
        cyl('p_steel', P(c, R, -0.05), P(c, R, 0.05), 0.022, 7, show=80)
    seat, crank, head, low = (-0.20, 0.80), (-0.08, 0.30), (0.34, 0.84), (0.38, 0.70)
    for a, b, r in ((seat, crank, 0.016), (crank, low, 0.019), ((-0.18, 0.75), head, 0.016), (head, low, 0.02), (crank, (-0.52, R), 0.010), ((-0.185, 0.76), (-0.52, R), 0.009)):
        cyl(paint, P(*a), P(*b), r, 7, show=80)
    for s in (-0.045, 0.045): cyl(paint, P(*low, s * 0.6), P(0.52, R, s), 0.011, 6, show=80)                         # the fork
    cyl('p_galv', P(*seat), P(-0.225, 0.93), 0.012, 6, show=80); box('p_tyre', (x - 0.07, y - 0.36, TOP + 0.93), (x + 0.07, y - 0.11, TOP + 0.97), show=80)
    cyl('p_galv', P(*head), P(0.315, 0.97), 0.013, 6, show=80); cyl('p_galv', P(0.33, 0.98, -0.28), P(0.33, 0.98, 0.28), 0.011, 6, show=80)
    for s in (-0.25, 0.25): cyl('p_tyre', P(0.33, 0.98, s * 0.72), P(0.33, 0.98, s * 1.14), 0.017, 6, show=80)
    cyl('p_steel', P(*crank, 0.03), P(*crank, 0.04), 0.09, 12, show=80)
    for s, d in ((0.05, 1), (-0.05, -1)):
        beam('p_steel', P(*crank, s), P(-0.08 + 0.12 * d, 0.30 - 0.12 * d, s), 0.014, show=80); box('p_tyre', (x + s - 0.045 + 0.05 * d, y - 0.12 + 0.12 * d, TOP + 0.29 - 0.12 * d), (x + s + 0.045 + 0.05 * d, y - 0.04 + 0.12 * d, TOP + 0.31 - 0.12 * d), show=40)


def bike_rack(x, y, n=6):
    for k in range(n):
        xx = x + k * 0.8
        for e in range(8):            # (round 4: a hoop of 50 mm tube, round, on a ground rail - it read as a scribble)
            a0, a1 = math.pi * e / 8, math.pi * (e + 1) / 8
            cyl('p_galv', (xx, y - 0.4 * math.cos(a0), TOP + 0.8 * math.sin(a0)), (xx, y - 0.4 * math.cos(a1), TOP + 0.8 * math.sin(a1)), 0.025, 6, show=200)
    box('p_galv', (x - 0.1, y - 0.45, TOP), (x + (n - 1) * 0.8 + 0.1, y - 0.35, TOP + 0.05), show=200)
    box('p_galv', (x - 0.1, y + 0.35, TOP), (x + (n - 1) * 0.8 + 0.1, y + 0.45, TOP + 0.05), show=200)
    for k in (1, 3, 4): bicycle(x + k * 0.8 + 0.25, y, 'p_paint_r' if k != 3 else 'p_paint_b')      # (2026-12-30: they were two black discs and two sticks)


def smoking_shelter(x, y):
    zone('shelter')
    for xx in (x - 1.5, x + 1.5):
        for yy in (y - 1.0, y + 1.0): beam('p_galv', (xx, yy, TOP), (xx, yy, TOP + 2.4), 0.06)
    box('p_glass_out', (x - 1.5, y + 0.98, TOP + 0.2), (x + 1.5, y + 1.02, TOP + 2.3))
    box('p_glass_out', (x - 1.52, y - 1.0, TOP + 0.2), (x - 1.48, y + 1.0, TOP + 2.3))
    box('p_roof', (x - 1.7, y - 1.2, TOP + 2.4), (x + 1.7, y + 1.2, TOP + 2.5), bottom=True)
    bench(x, y + 0.6)
    cyl('p_steel', (x + 1.2, y - 0.7, TOP), (x + 1.2, y - 0.7, TOP + 1.0), 0.12, 8, show=200)
    sign('p_paint_w', 'p_paint_k', 'SMOKING AREA', (x, y + 0.96, 2.2), (0, -1), 0.1, show=200)
    SHELTERS.append((x - 1.7, y - 1.2, x + 1.7, y + 1.2, TOP + 2.4))
    collide((x - 1.55, y + 0.95, 0.0), (x + 1.55, y + 1.05, 2.3))


def scaffold(x0, x1, y, h, out=1):
    """A tube scaffold against a wall (the wall at y, standing out toward `out`): standards, ledgers, boards, braces."""
    zone('scaffold')
    n = int((x1 - x0) / 2.0)
    for i in range(n + 1):
        xx = x0 + i * (x1 - x0) / n
        for d in (0.3, 1.5):
            cyl('p_galv', (xx, y + out * d, TOP), (xx, y + out * d, h + 1.0), 0.024, 6, show=200)
            box('p_wood', (xx - 0.1, y + out * d - 0.1, TOP), (xx + 0.1, y + out * d + 0.1, TOP + 0.04), show=200)
    for z in [TOP + 2.0 * k for k in range(1, int(h / 2.0) + 1)]:
        for d in (0.3, 1.5): cyl('p_galv', (x0, y + out * d, z), (x1, y + out * d, z), 0.024, 6, caps=False, show=200)
        cyl('p_galv', (x0, y + out * 1.5, z + 1.0), (x1, y + out * 1.5, z + 1.0), 0.024, 6, caps=False, show=200)
        box('p_wood', (x0, min(y + out * 0.35, y + out * 1.45), z + 0.03), (x1, max(y + out * 0.35, y + out * 1.45), z + 0.07), show=200)
        box('p_paint_y', (x0, min(y + out * 1.45, y + out * 1.5), z + 0.07), (x1, max(y + out * 1.45, y + out * 1.5), z + 0.22), show=200)
    for i in range(n):
        xa, xb = x0 + i * (x1 - x0) / n, x0 + (i + 1) * (x1 - x0) / n
        cyl('p_galv', (xa, y + out * 1.55, TOP + 0.2), (xb, y + out * 1.55, h), 0.024, 6, caps=False, show=200)
    collide((x0, min(y + out * 0.25, y + out * 1.55), 0.0), (x1, max(y + out * 0.25, y + out * 1.55), h + 1.0))


def roof_plant(x0, y0, x1, y1, z, n_ahu=2):
    """Air handling units with their ducts, a cable ladder, an antenna mast, on a roof at z."""
    for k in range(n_ahu):
        ax0 = x0 + 1.5 + k * (x1 - x0 - 3.0) / max(1, n_ahu)
        box('p_alu', (ax0, y0 + 1.0, z), (ax0 + 3.2, y0 + 2.4, z + 1.6))
        for j in range(4): box('p_galv', (ax0 + 0.2 + j * 0.75, y0 + 0.98, z + 0.3), (ax0 + 0.8 + j * 0.75, y0 + 1.0, z + 1.3), show=200)
        cyl('p_paint_k', (ax0 + 2.6, y0 + 1.7, z + 1.6), (ax0 + 2.6, y0 + 1.7, z + 1.75), 0.45, 12, show=200)       # the fan's guard
        box('p_galv', (ax0 + 0.6, y0 + 2.4, z + 0.5), (ax0 + 1.4, y1 - 1.0, z + 1.1))                                # the duct
        for yy in range(int(y0 + 3), int(y1 - 1), 2): box('p_galv', (ax0 + 0.55, yy - 0.03, z + 0.45), (ax0 + 1.45, yy + 0.03, z + 1.15), show=80)
        box('p_steel', (ax0 + 0.5, y0 + 2.6, z), (ax0 + 1.5, y0 + 2.7, z + 0.5), show=200)
    box('p_galv', (x1 - 1.4, y0 + 0.5, z + 0.3), (x1 - 1.0, y1 - 0.5, z + 0.34), show=200)                    # cable ladder
    for yy in range(int(y0 + 1), int(y1), 3): box('p_galv', (x1 - 1.45, yy, z), (x1 - 0.95, yy + 0.05, z + 0.3), show=80)
    cyl('p_galv', (x0 + 1.0, y1 - 1.0, z), (x0 + 1.0, y1 - 1.0, z + 4.0), 0.05, 6, show=500)                     # antenna mast
    for (zz, L) in ((z + 3.5, 0.6), (z + 2.8, 0.9)): beam('p_galv', (x0 + 1.0 - L, y1 - 1.0, zz), (x0 + 1.0 + L, y1 - 1.0, zz), 0.025, show=200)
    box('p_paint_w', (x0 + 1.05, y1 - 1.2, z + 2.0), (x0 + 1.25, y1 - 0.8, z + 2.6), show=200)


def ext_stair(x, y0, y1, z_top, side=-1):
    """A steel stair along y up the outside of a wall (at x, on its `side`), a landing, a door canopy: walkable."""
    zone('extstair')
    n = int(round(z_top / 0.19)); run = (y1 - y0) / n
    xa, xb = (x + side * 1.3, x) if side < 0 else (x, x + side * 1.3)
    xa, xb = min(xa, xb), max(xa, xb)
    for k in range(n):
        za = (k + 1) * z_top / n
        box('p_grate', (xa, y0 + k * run, za - 0.04), (xb, y0 + (k + 1) * run, za))
        collide((xa, y0 + k * run, 0.0), (xb, y0 + (k + 1) * run, za))
    box('p_grate', (xa, y1, z_top - 0.05), (xb, y1 + 1.6, z_top))
    collide((xa, y1, 0.0), (xb, y1 + 1.6, z_top))
    for yy in (y0, (y0 + y1) / 2, y1 + 1.6): beam('p_paint_g', (xa + 0.1 if side < 0 else xb - 0.1, yy, TOP), (xa + 0.1 if side < 0 else xb - 0.1, yy, z_top), 0.1)
    xr = xa + 0.05 if side < 0 else xb - 0.05
    rail((xr, y0, 0.2), (xr, y1, z_top), 1.0, 'p_paint_y', 1.2)
    rail((xr, y1, z_top), (xr, y1 + 1.6, z_top), 1.0, 'p_paint_y', 0.8)
    collide((xr - 0.05, y0, 0.0), (xr + 0.05, y1 + 1.6, z_top + 1.0))
    door('p_paint_g', x, y1 + 0.8, (side, 0)) if False else None
    quad('p_paint_g', (x + side * 0.07, y1 + 0.25 if side < 0 else y1 + 1.35, z_top), (x + side * 0.07, y1 + 1.35 if side < 0 else y1 + 0.25, z_top), (x + side * 0.07, y1 + 1.35 if side < 0 else y1 + 0.25, z_top + 2.1), (x + side * 0.07, y1 + 0.25 if side < 0 else y1 + 1.35, z_top + 2.1))
    box('p_galv', (xa, y1 - 0.2, z_top + 2.4), (xb, y1 + 1.8, z_top + 2.5), bottom=True)
    box('p_lamp_w', (x + side * 0.15 - 0.1, y1 + 0.7, z_top + 2.25), (x + side * 0.15 + 0.1, y1 + 0.9, z_top + 2.35), bottom=True, show=500)
    LIGHTS.append((x + side * 1.0, y1 + 0.8, z_top + 2.0))


def met_mast(x, y, H=30.0):
    zone('metmast')
    for k in range(3):
        a = TAU * k / 3
        cyl('p_galv', (x + 0.35 * math.cos(a), y + 0.35 * math.sin(a), TOP), (x + 0.35 * math.cos(a), y + 0.35 * math.sin(a), H), 0.03, 6)
    for z in range(1, int(H), 1):
        for k in range(3):
            a0, a1 = TAU * k / 3, TAU * (k + 1) / 3
            beam('p_galv', (x + 0.35 * math.cos(a0), y + 0.35 * math.sin(a0), z - 1.0), (x + 0.35 * math.cos(a1), y + 0.35 * math.sin(a1), float(z)), 0.015, show=500)
    for z in (10.0, 20.0, H):
        beam('p_galv', (x, y, z), (x + 1.6, y, z), 0.03, show=500)
        for k in range(3):                                                                 # the anemometer's cups
            a = TAU * k / 3
            ball('p_paint_w', (x + 1.6 + 0.15 * math.cos(a), y + 0.15 * math.sin(a), z + 0.25), 0.05, 6, 3, show=200)
        box('p_paint_w', (x - 0.6, y - 0.05, z - 0.2), (x - 0.2, y + 0.05, z + 0.05), show=200)                 # a vane
    ball('p_lamp_r', (x, y, H + 0.3), 0.18, 8, 4); BEACONS.append((x, y, H + 0.3))
    box('p_paint_w', (x + 0.8, y - 0.5, TOP), (x + 1.6, y + 0.5, TOP + 1.4), show=200)                           # the logger's box
    for (dx, dy) in ((6.0, 0.0), (-3.0, 5.2), (-3.0, -5.2)): cyl('p_wire', (x, y, H * 0.7), (x + dx, y + dy, TOP), 0.01, 4, show=500)
    collide((x - 0.4, y - 0.4, 0.0), (x + 0.4, y + 0.4, H))


def siren_pole(x, y):
    zone('siren')
    cyl('p_conc', (x, y, TOP), (x, y, 12.0), 0.2, 10, r1=0.12)
    for k in range(4):
        a = TAU * k / 4
        cyl('p_paint_w', (x + 0.2 * math.cos(a), y + 0.2 * math.sin(a), 11.4), (x + 0.65 * math.cos(a), y + 0.65 * math.sin(a), 11.4), 0.12, 10, r1=0.22, show=500)
    box('p_paint_w', (x + 0.15, y - 0.25, 2.0), (x + 0.45, y + 0.25, 2.8), show=200)
    collide((x - 0.2, y - 0.2, 0.0), (x + 0.2, y + 0.2, 12.0))


def cask_transporter(x, y):
    """A heavy-haul trailer with a spent-fuel cask on it, on the fuel store's apron (a road vehicle, parked)."""
    zone('cask')
    # the tractor (round 4: a cab-over with a windscreen, grille, bumper, lamps, mirrors, an exhaust stack - was one red box)
    box('p_paint_k', (x - 2.1, y - 1.2, TOP + 0.45), (x + 2.4, y + 1.2, TOP + 1.15), bottom=True)                      # chassis
    box('p_paint_r', (x - 2.0, y - 1.25, TOP + 1.15), (x + 0.3, y + 1.25, TOP + 3.3), bottom=True)                     # the cab
    quad('p_win', (x - 2.02, y + 1.1, TOP + 2.2), (x - 2.02, y - 1.1, TOP + 2.2), (x - 2.02, y - 1.1, TOP + 3.1), (x - 2.02, y + 1.1, TOP + 3.1))
    for sg in (-1, 1):
        a_, b_ = (x - 1.8, y + sg * 1.26), (x - 0.6, y + sg * 1.26)
        if sg > 0: quad('p_win', (b_[0], b_[1], TOP + 2.3), (a_[0], a_[1], TOP + 2.3), (a_[0], a_[1], TOP + 3.0), (b_[0], b_[1], TOP + 3.0))
        else: quad('p_win', (a_[0], a_[1], TOP + 2.3), (b_[0], b_[1], TOP + 2.3), (b_[0], b_[1], TOP + 3.0), (a_[0], a_[1], TOP + 3.0))
        box('p_paint_k', (x - 2.2, y + sg * 1.35 - 0.05, TOP + 2.3), (x - 2.1, y + sg * 1.35 + 0.05, TOP + 2.8), show=200)          # mirror
        box('p_lamp_w', (x - 2.04, y + sg * 0.85 - 0.15, TOP + 0.75), (x - 2.0, y + sg * 0.85 + 0.15, TOP + 0.95), show=200)        # headlamp
    for k in range(6): box('p_steel', (x - 2.03, y - 0.7, TOP + 1.25 + k * 0.12), (x - 2.0, y + 0.7, TOP + 1.3 + k * 0.12), show=200)   # grille
    box('p_steel', (x - 2.3, y - 1.2, TOP + 0.4), (x - 2.05, y + 1.2, TOP + 0.7))                                       # bumper
    cyl('p_steel', (x + 0.45, y - 1.0, TOP + 1.2), (x + 0.45, y - 1.0, TOP + 3.9), 0.08, 8, show=200)                  # exhaust stack
    box('p_paint_k', (x + 0.5, y - 0.9, TOP + 1.15), (x + 2.3, y + 0.9, TOP + 1.25), show=200)                          # fifth wheel deck
    box('p_paint_k', (x - 2.0, y - 1.31, TOP + 1.9), (x + 1.0, y + 1.31, TOP + 2.7), show=200) if False else None
    quad('p_win', (x - 2.01, y + 1.1, TOP + 1.8), (x - 2.01, y - 1.1, TOP + 1.8), (x - 2.01, y - 1.1, TOP + 2.8), (x - 2.01, y + 1.1, TOP + 2.8))
    box('p_steel', (x + 2.4, y - 1.2, TOP + 0.9), (x + 16.0, y + 1.2, TOP + 1.2), bottom=True)                        # the bed
    for k in range(6):
        xx = x + 6.0 + k * 1.6
        for s in (-1, 1): cyl('p_tyre', (xx, y + s * 1.05, TOP + 0.45), (xx, y + s * 1.3, TOP + 0.45), 0.45, 12, show=200)
    for xx in (x - 1.0, x + 1.8):
        for s in (-1, 1): cyl('p_tyre', (xx, y + s * 1.0, TOP + 0.55), (xx, y + s * 1.32, TOP + 0.55), 0.55, 12, show=200)
    cyl('p_cask', (x + 6.0, y, TOP + 2.45), (x + 12.5, y, TOP + 2.45), 1.25, 24)                                         # the cask, lying
    for xx in (x + 6.2, x + 12.3): cyl('p_cask_d', (xx - 0.2, y, TOP + 2.45), (xx + 0.2, y, TOP + 2.45), 1.6, 24)        # impact limiters
    for k in range(10): cyl('p_cask_d', (x + 6.6 + k * 0.58, y, TOP + 2.45), (x + 6.65 + k * 0.58, y, TOP + 2.45), 1.32, 24, caps=False, show=200)
    trefoil('p_paint_y', 'p_paint_k', (x + 9.25, y - 1.33, TOP + 2.45), (1, 0, 0), (0, 0, 1), 0.4, show=200)
    for xx in (x + 7.0, x + 11.5): box('p_paint_y', (xx - 0.3, y - 1.25, TOP + 1.2), (xx + 0.3, y + 1.25, TOP + 1.5))   # the cradles
    collide((x - 2.0, y - 1.35, 0.0), (x + 16.0, y + 1.35, TOP + 3.7))


# ================================================================== the yard
def yard():
    # THE WORKSHOP'S YARD (east of the workshop, x -98 .. -91): forklift, pallets, drums, gas cage, cable drums, a skip
    zone('wsyard')
    forklift(-94.0, -36.0, (0, 1))
    for (k, (x, y, load)) in enumerate(((-95.5, -24.0, 'box'), (-95.5, -22.6, 'sacks'), (-95.5, -21.2, 'drums'), (-93.8, -24.0, None))):
        pallet(x, y, TOP, load)
        collide((x - 0.6, y - 0.5, 0.0), (x + 0.6, y + 0.5, 1.0))
    for k in range(6): drum(-96.6 + (k % 3) * 0.62, -10.0 + (k // 3) * 0.62, ('p_drum_b', 'p_drum_r', 'p_drum_b')[k % 3])
    collide((-97.0, -10.4, 0.0), (-95.0, -9.0, 0.9))
    gas_cage(-95.0, -4.0)
    cable_drum(-95.5, 4.5, 0.85, 0.7, (1, 0)); cable_drum(-93.0, 4.5, 0.6, 0.55, (1, 0))
    skip(-104.0, 14.0)
    scaffold(-121.0, -103.0, 10.0, 8.0, 1)
    # THE PEOPLE'S CORNER south of the hall (x -45 .. -5, y -56 .. -37): two site cabins, a bike rack, a smoking shelter,
    # benches, bins
    cabin(-38.0, -50.5, 'SITE OFFICE 1', (0, 1)); cabin(-30.0, -50.5, 'SITE OFFICE 2', (0, 1))
    zone('people')
    bike_rack(-22.0, -52.0, 7)
    smoking_shelter(-10.0, -52.5)
    for (x, y) in ((-20.0, -45.0), (-14.0, -45.0)): bench(x, y)
    for (x, y, g) in ((-17.0, -45.5, 'p_paint_g'), (-25.0, -46.0, 'p_paint_b'), (-6.0, -47.0, 'p_paint_g')): bin_(x, y, g)
    # hydrants along the roads; a fire-water tank west of the hall's south end
    zone('fire')
    for (x, y) in ((64.4, -180.0), (64.4, -120.0), (-50.0, -64.0), (30.0, -64.0), (64.6, 20.0), (-92.5, 60.0), (-114.0, -100.0), (114.0, 100.0)): hydrant(x, y)
    tank(-62.0, -108.0, 6.0, 11.0, 'firetank', 'p_paint_r')
    zone('firetank'); text('p_paint_w', 'FIRE WATER', (-62.0, -114.05, 8.0), (1, 0, 0), (0, 0, 1), 0.7, show=500, out=(0, -1, 0))
    # the met mast, the siren pole, the cask transporter by the fuel store
    met_mast(-106.0, 262.0)
    siren_pole(30.0, -120.0)
    cask_transporter(92.0, 98.0)
    # staff and service vehicles: more bays inside the fence (game cars) - by the workshop and the diesel houses
    zone('kerbs')
    for k in range(5):
        y = -60.0 + 16.0 + k * 2.6
    for k in range(6):
        x = 70.0 + k * 2.6
        PARK.append((x + 1.3, -40.0, yaw_of(0.0, 1.0), 0.6))
        for xx in (x, x + 2.6): box('p_paint_w', (xx - 0.06, -42.5, TOP + 0.035), (xx + 0.06, -37.5, TOP + 0.04), show=200)


def buildings_round3():
    # roof plant on the annex, the administration and the pump house
    zone('annex'); roof_plant(-56.0, -20.0, -46.0, 30.0, 11.0, 3)
    zone('admin'); roof_plant(78.0, -205.0, 124.0, -187.0, 11.15, 2)
    zone('pump'); roof_plant(101.0, 151.0, 131.0, 175.0, 11.75, 2)
    # an external stair to the administration's first floor (its west end), walkable
    ext_stair(76.0, -205.0, -196.0, 3.4, -1)
    # radiation-zone and hazard signs at the controlled area's doors
    zone('signs')
    for (x, y, f, t) in ((60.0 + 21.0 + 8.0, 5.0 - 21.0 - 5.04, (0, -1), 'CONTROLLED AREA'), (60.0 + 21.0 + 8.0, 85.0 - 21.0 - 5.04, (0, -1), 'CONTROLLED AREA')):
        sign('p_paint_y', 'p_paint_k', t, (x, y, 3.7), f, 0.14, show=200)
    for (x, y) in ((-57.06, -23.0),):
        sign('p_paint_b', 'p_paint_w', 'SAFETY HELMETS', (x, y + 2.2, 1.9), (-1, 0), 0.09, show=200)
        sign('p_paint_b', 'p_paint_w', 'AND BOOTS', (x, y + 2.2, 1.7), (-1, 0), 0.09, show=200)
    # building numbers, big, on the main blocks
    for (x, y, f, t) in ((-25.0, -35.3, (0, -1), '02'), (-51.0, -29.1, (0, -1), '03'), (101.0, -206.1, (0, -1), '11'), (112.0, -36.1, (0, -1), '21'), (112.0, -14.1, (0, -1), '22')):
        text('p_paint_k', t, (x - 12.5 if t == '02' else x, y, 4.5 if t != '02' else 12.9), (1, 0, 0), (0, 0, 1), 0.8, show=500, out=(0, -1, 0))


def surfaces():
    """Oil spots, tyre marks and patches on the asphalt; wear on the hall's floor (decals: quads a hair over the ground)."""
    zone('wear')
    R = random.Random(77)
    for k in range(40):                                                       # oil spots in the car parks and by the workshop
        x, y = R.choice(((R.uniform(20, 130), R.uniform(-292, -236)), (R.uniform(78, 104), R.uniform(-178, -173.5)), (R.uniform(-97, -92), R.uniform(-40, 10))))
        r = R.uniform(0.25, 0.7)
        disc('p_oil', x, y, TOP + 0.045, r, 10, show=200)
    for k in range(12):                                                       # patched asphalt on the forecourt
        x, y = R.uniform(25, 125), R.uniform(-290, -240); w, d = R.uniform(1.0, 3.0), R.uniform(0.8, 2.0)
        rect('p_patch', x, y, x + w, y + d, TOP + 0.042, 200)
    for (x0_, x1_) in ((GATE_X - 1.9, GATE_X - 1.3), (GATE_X + 1.3, GATE_X + 1.9)):  # tyre wear in the lanes through the gate
        rect('p_tyrewear', x0_, -296.0, x1_, -215.0, TOP + 0.041, 200)
    zone('ih_shell')
    x0, y0, x1, y1, h = HALL
    for (xa, xb) in ((x0 + 1.4, x0 + 3.1), (x1 - 3.1, x1 - 1.4)):          # the walkways worn paler and darker in patches
        rect('p_floor_w', xa, y0 + 1.0, xb, y1 - 1.0, TOP + 0.045, 200)
    for k in range(25):
        x, y = R.uniform(x0 + 4, x1 - 4), R.uniform(y0 + 3, y1 - 3)
        if -34 < x < -16 and -3 < y < 99: continue
        disc('p_oil', x, y, TOP + 0.047, R.uniform(0.15, 0.4), 10, show=80)


def night_lights():
    """Floodlit domes: four lamps round each at the ground, aimed up (night lamps), their housings."""
    zone('domelights')
    for (cx, cy) in ((60.0, 85.0), (60.0, 5.0)):
        for k in range(4):
            a = TAU * (k + 0.5) / 4
            x, y = cx + 27.0 * math.cos(a), cy + 27.0 * math.sin(a)
            box('p_conc', (x - 0.4, y - 0.4, TOP), (x + 0.4, y + 0.4, TOP + 0.3), show=200)
            box('p_paint_k', (x - 0.3, y - 0.3, TOP + 0.3), (x + 0.3, y + 0.3, TOP + 0.75), show=200)
            box('p_lamp_w', (x - 0.25, y - 0.25, TOP + 0.75), (x + 0.25, y + 0.25, TOP + 0.77), show=200)
            # (round 4: an all-round `light` 0.5 m off the wall lit a patch; the wall is floodlit by a NIGHT SPOT with its own
            #  reach - `lightin .. spot .. night reach 45`, place_package.h RoomLamp - aimed in and up at the drum)
            LIGHTS_IN.append((x, y, TOP + 0.9, 9.0, 'spot', -math.cos(a), 1.1, math.sin(a), 18, 40, 'night', 'reach', 45))
    # (round 4) the cooling towers' feet: four floods each, aimed up the shell's lower third
    for (cx, cy) in ((-62.0, 215.0), (62.0, 215.0)):
        for k in range(4):
            a = TAU * (k + 0.25) / 4
            rr = ct_radius(9.5) + 14.0
            x, y = cx + rr * math.cos(a), cy + rr * math.sin(a)
            box('p_paint_k', (x - 0.3, y - 0.3, TOP + 1.6), (x + 0.3, y + 0.3, TOP + 2.05), show=200)
            box('p_lamp_w', (x - 0.25, y - 0.25, TOP + 2.05), (x + 0.25, y + 0.25, TOP + 2.07), show=200)
            LIGHTS_IN.append((x, y, TOP + 2.2, 12.0, 'spot', -math.cos(a), 1.4, math.sin(a), 15, 35, 'night', 'reach', 70))
    # (round 4) the forecourt's name board lit from two lamps on short posts in front of it
    for xx in (76.0, 84.0):      # (the board: x 72 .. 88 at y -286, facing south - make_station.py gate_complex)
        box('p_paint_k', (xx - 0.15, -289.6, TOP), (xx + 0.15, -289.3, TOP + 0.7), show=200)
        LIGHTS_IN.append((xx, -289.4, TOP + 0.75, 3.0, 'spot', 0, 0.55, -1.0, 25, 55, 'night', 'reach', 12))


def props_all():
    yard()
    buildings_round3()
    surfaces()
    night_lights()

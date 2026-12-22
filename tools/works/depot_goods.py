# THE ROAD WORKS DEPOT's furniture, tools and stores (2026-12-22; the owner: "use blender to make tools and storage items,
# furniture much higher quality"). Run by make_depot.py after depot_detail.py, whose helpers it uses (cbox, prism, turned,
# hose, near). It replaces make_depot.py's plain chair / desk / shelf / lockers / drum / tyre / pallet / cone / barrier and
# gives the rooms their own functions (workshop, racking, reception ...). Colliders are as they were: a thing stands where
# its plain forerunner stood, so the baked ways hold.


def pillow(fr, g, c, lx, ly, h, seed=0, nx=8, ny=6):
    """A filled sack lying at c (its middle, on what it lies on): swollen in the middle, a flat seam round it."""
    R = random.Random(seed); ph = [R.uniform(0, TAU) for _ in range(4)]
    def P(i, j, top):
        u, v = 2.0 * i / nx - 1.0, 2.0 * j / ny - 1.0
        b = max(0.0, (1 - abs(u) ** 3.2) * (1 - abs(v) ** 3.2)) ** 0.5; b *= 1.0 + 0.10 * math.sin(3 * u + ph[0]) * math.sin(4 * v + ph[1])
        s = 1.0 - 0.05 * (1 - b); return Vector((c[0] + 0.5 * lx * u * s, c[1] + 0.5 * ly * v * s, c[2] + (0.42 * h + 0.58 * h * b if top else 0.42 * h * (1 - b ** 0.6))))
    for top in (True, False):
        def N(i, j):
            a = P(min(i + 1, nx), j, top) - P(max(i - 1, 0), j, top); b = P(i, min(j + 1, ny), top) - P(i, max(j - 1, 0), top); n = a.cross(b)
            n = n if top else -n; return n.normalized() if n.length > 1e-9 else Vector((0, 0, 1 if top else -1))
        for i in range(nx):
            for j in range(ny): pquad(fr, g, P(i, j, top), P(i + 1, j, top), P(i + 1, j + 1, top), P(i, j + 1, top), [N(i, j), N(i + 1, j), N(i + 1, j + 1), N(i, j + 1)])


def coil(fr, g, c, r, tube, turns, axis='z', seg=22):
    """A coil of hose or cable, lying (axis z) or hung."""
    for k in range(turns):
        P = []
        for i in range(seg + 1):
            a = TAU * i / seg; q = (r * (1 - 0.06 * (k % 3)) * math.cos(a), r * (1 - 0.06 * (k % 3)) * math.sin(a), tube * 1.7 * k)
            P.append((c[0] + q[0], c[1] + q[1], c[2] + q[2] + tube) if axis == 'z' else (c[0] + q[0], c[1] - q[2], c[2] + q[1]))
        hose(fr, g, P, tube, 6)


def mug(fr, x, y, z, g='q_paint_w'):
    turned(fr, g, (x, y, z), [(0.0, 0.0), (0.036, 0.0), (0.040, 0.008), (0.040, 0.092), (0.036, 0.092), (0.035, 0.02), (0.0, 0.02)], 16, 'z')
    hose(fr, g, [(x + 0.038, y, z + 0.076), (x + 0.066, y, z + 0.070), (x + 0.066, y, z + 0.030), (x + 0.038, y, z + 0.022)], 0.006, 6, 0.015)


def helmet(fr, x, y, z, g='q_paint_y'):
    turned(fr, g, (x, y, z), [(0.150, 0.0), (0.150, 0.008), (0.125, 0.018), (0.122, 0.06), (0.100, 0.108), (0.055, 0.138), (0.0, 0.146)], 20, 'z', 0.3)
    prism(fr, g, [(-0.10, 0.10), (0.10, 0.10), (0.06, 0.150), (-0.06, 0.150)], y - 0.012, y + 0.012, 0.004) if False else cbox(fr, g, (x - 0.09, y - 0.014, z + 0.11), (x + 0.09, y + 0.014, z + 0.152), 0.01)
    cbox(fr, g, (x + 0.10, y - 0.09, z), (x + 0.19, y + 0.09, z + 0.010), 0.004)


def boots(fr, x, y, z):
    for s in (-0.06, 0.06):
        prism(fr, 'q_black', [(x - 0.13, z), (x + 0.15, z), (x + 0.16, z + 0.05), (x + 0.10, z + 0.09), (x + 0.0, z + 0.12), (x - 0.01, z + 0.24), (x - 0.13, z + 0.25)], y + s - 0.045, y + s + 0.045, 0.014)
        prism(fr, 'q_wood', [(x - 0.135, z - 0.0), (x + 0.158, z - 0.0), (x + 0.158, z + 0.014), (x - 0.135, z + 0.014)], y + s - 0.047, y + s + 0.047, 0.0)


def jacket(fr, x, y, z, seed=0):
    """A high-vis jacket hung by its loop on a wall at local y = 0 (it hangs toward -y): shoulders, sleeves, bands."""
    R = random.Random(seed); n = 14
    def S(t, d): return 0.17 + 0.065 * min(1.0, d * 5.0) + 0.012 * math.sin(9 * d + seed)
    rows = [(0.0, 0.05), (0.05, 0.15), (0.12, 0.215), (0.30, 0.215), (0.34, 0.215), (0.50, 0.225), (0.54, 0.225), (0.72, 0.235)]
    def P(r, k):
        d, w = r; a = math.pi * k / n; fold = 1.0 + 0.10 * math.sin(5 * a + seed) * min(1.0, d * 2)
        return Vector((x - w * math.cos(a), y - 0.012 - 0.085 * fold * math.sin(a) ** 0.7, z - d))
    for i, (r0, r1) in enumerate(zip(rows[:-1], rows[1:])):
        for k in range(n):
            q = [P(r0, k), P(r0, k + 1), P(r1, k + 1), P(r1, k)]
            N = [Vector((-math.cos(math.pi * j / n), -math.sin(math.pi * j / n) - 0.15, 0.15 if i < 2 else 0.0)).normalized() for j in (k, k + 1, k + 1, k)]
            pquad(fr, 'w_refl' if i in (3, 5) else 'w_hivis', *q, N)
    for s in (-1, 1):
        hose(fr, 'w_hivis', [(x + s * 0.13, y - 0.05, z - 0.08), (x + s * 0.235, y - 0.055, z - 0.20), (x + s * 0.255, y - 0.05, z - 0.62)], 0.048, 10, 0.08); fr.cyl('w_refl', (x + s * 0.2525, y - 0.05, z - 0.50), (x + s * 0.2535, y - 0.05, z - 0.55), 0.0495, 10, False)
    hose(fr, 'q_chrome', [(x, y, z + 0.03), (x, y - 0.05, z + 0.02), (x, y - 0.06, z + 0.06)], 0.006, 6, 0.02)


# ------------------------------------------------------------------ furniture (make_depot.py's names and places)
def chair(x, y, face, z=FL, g='q_seat'):
    """A task chair: five feet on castors, the gas lift, a moulded seat and back, arms. The seat's top is z + 0.46."""
    fr = Frame(x, y, z, 0.5 * math.pi - face)
    with near(70):
        for k in range(5):
            a = TAU * k / 5 + 0.3; c, s = math.cos(a), math.sin(a)
            hose(fr, 'q_paint_k', [(0.02 * c, 0.02 * s, 0.115), (0.16 * c, 0.16 * s, 0.10), (0.29 * c, 0.29 * s, 0.075)], 0.018, 7)
            for d in (-0.016, 0.016): fr.cyl('q_black', (0.29 * c - s * (d - 0.008), 0.29 * s + c * (d - 0.008), 0.028), (0.29 * c - s * (d + 0.008), 0.29 * s + c * (d + 0.008), 0.028), 0.028, 12)
        turned(fr, 'q_paint_k', (0, 0, 0.08), [(0.036, 0.0), (0.036, 0.12), (0.026, 0.13)], 14, 'z'); fr.cyl('q_chrome', (0, 0, 0.2), (0, 0, 0.36), 0.017, 12)
        cbox(fr, 'q_paint_k', (-0.12, -0.08, 0.35), (0.10, 0.08, 0.385), 0.01); hose(fr, 'q_paint_k', [(0.02, -0.08, 0.37), (0.04, -0.25, 0.365)], 0.007, 6)
        hose(fr, 'q_paint_k', [(-0.10, 0, 0.37), (-0.27, 0, 0.37), (-0.30, 0, 0.62)], 0.018, 8, 0.08)
        for s in (-1, 1): hose(fr, 'q_paint_k', [(0.0, s * 0.14, 0.375), (0.0, s * 0.27, 0.375), (0.0, s * 0.27, 0.64)], 0.014, 8, 0.05); cbox(fr, 'q_black', (-0.12, s * 0.27 - 0.035, 0.64), (0.13, s * 0.27 + 0.035, 0.665), 0.012)
    seat = [(-0.23, 0.40), (0.20, 0.395), (0.25, 0.41), (0.255, 0.435), (0.23, 0.455), (0.10, 0.462), (-0.10, 0.455), (-0.22, 0.47), (-0.24, 0.44)]
    prism(fr, 'w_fabric' if g == 'q_seat' else g, seat, -0.235, 0.235, 0.028, 0.6)
    back = [(-0.255, 0.56), (-0.225, 0.62), (-0.205, 0.72), (-0.215, 0.86), (-0.255, 1.02), (-0.275, 1.03), (-0.285, 1.00), (-0.262, 0.86), (-0.255, 0.72), (-0.275, 0.62), (-0.285, 0.57)]
    prism(fr, 'w_fabric' if g == 'q_seat' else g, back, -0.215, 0.215, 0.022, 0.6)
    return fr


def plain_chair(x, y, face, z=FL, g='q_wood'):
    """A stacking chair: a bent steel tube frame, a pressed ply seat and back rest."""
    fr = Frame(x, y, z, 0.5 * math.pi - face)
    with near(70):
        for s in (-1, 1):
            hose(fr, 'q_chrome', [(0.21, s * 0.20, 0.0), (0.19, s * 0.195, 0.43), (-0.17, s * 0.19, 0.425), (-0.25, s * 0.19, 0.86)], 0.011, 8, 0.05); hose(fr, 'q_chrome', [(-0.12, s * 0.195, 0.425), (-0.24, s * 0.21, 0.0)], 0.011, 8)
            for xx, yy in ((0.21, 0.20), (-0.24, 0.21)): fr.cyl('q_black', (xx, s * yy, 0.0), (xx, s * yy, 0.025), 0.015, 8)
        hose(fr, 'q_chrome', [(0.19, -0.19, 0.42), (0.19, 0.19, 0.42)], 0.010, 6)
    lo = [(-0.20, 0.445), (0.0, 0.436), (0.15, 0.440), (0.215, 0.425), (0.235, 0.405)]
    prism(fr, g, band([(a, b + 0.012) for a, b in lo], lo), -0.205, 0.205, 0.003, 0.5)
    lo = [(-0.235, 0.64), (-0.222, 0.70), (-0.232, 0.80), (-0.258, 0.88)]
    prism(fr, g, band([(a + 0.011, b) for a, b in lo], lo), -0.20, 0.20, 0.003, 0.5)


def monitor(fr, x, y, z, s=1.0):
    """A screen seen from -y: a thin bezel, a neck, a plate foot."""
    cbox(fr, 'q_paint_k', (x - 0.13, y - 0.09, z), (x + 0.13, y + 0.09, z + 0.012), 0.004); prism(fr, 'q_paint_k', [(x - 0.03, z + 0.01), (x + 0.03, z + 0.01), (x + 0.022, z + 0.22), (x - 0.022, z + 0.22)], y + 0.03, y + 0.05, 0.004)
    cbox(fr, 'q_black', (x - 0.30 * s, y - 0.012, z + 0.11), (x + 0.30 * s, y + 0.028, z + 0.47), 0.008); fr.box('q_screen', (x - 0.288 * s, y - 0.0145, z + 0.128), (x + 0.288 * s, y - 0.012, z + 0.458))
    with near(25):                                      # what is on it: a list, a bar chart
        for k in range(7): fr.box('q_paint_w' if k else 'q_paint_b', (x - 0.27 * s, y - 0.016, z + 0.42 - 0.04 * k), (x - (0.02 + 0.05 * ((k * 5) % 3)) * s, y - 0.0145, z + 0.436 - 0.04 * k))
        for k in range(6): fr.box(('q_paint_g', 'q_paint_b')[k % 2], (x + (0.05 + 0.035 * k) * s, y - 0.016, z + 0.17), (x + (0.075 + 0.035 * k) * s, y - 0.0145, z + 0.22 + 0.03 * ((k * 7) % 5)))


def desk(x, y, face, z=FL, w=1.6, d=0.8, screen=True):
    fr = Frame(x, y, z, -face)
    cbox(fr, 'q_wood', (-w / 2, -d / 2, 0.722), (w / 2, d / 2, 0.75), 0.005)
    for s in (-1, 1):                                                                        # steel legs: a foot, a post, an arm
        u = s * (w / 2 - 0.08)
        cbox(fr, 'q_cabin_d', (u - 0.03, -d / 2 + 0.05, 0.0), (u + 0.03, d / 2 - 0.05, 0.035), 0.01); cbox(fr, 'q_cabin_d', (u - 0.022, 0.05, 0.035), (u + 0.022, 0.13, 0.69), 0.008); cbox(fr, 'q_cabin_d', (u - 0.025, -d / 2 + 0.08, 0.685), (u + 0.025, d / 2 - 0.08, 0.722), 0.006)
    cbox(fr, 'q_cabin_d', (-w / 2 + 0.11, 0.08, 0.34), (w / 2 - 0.11, 0.10, 0.69), 0.004)
    cbox(fr, 'w_enamel', (w / 2 - 0.53, -d / 2 + 0.06, 0.06), (w / 2 - 0.12, 0.06, 0.70), 0.008)
    with near(50):
        for k, (a, b) in enumerate(((0.075, 0.365), (0.375, 0.525), (0.535, 0.685))): cbox(fr, 'w_enamel', (w / 2 - 0.522, -d / 2 + 0.042, a), (w / 2 - 0.128, -d / 2 + 0.062, b), 0.004); hose(fr, 'q_chrome', [(w / 2 - 0.39, -d / 2 + 0.044, b - 0.04), (w / 2 - 0.39, -d / 2 + 0.018, b - 0.04), (w / 2 - 0.26, -d / 2 + 0.018, b - 0.04), (w / 2 - 0.26, -d / 2 + 0.044, b - 0.04)], 0.005, 6, 0.01)
    fr.collide((-w / 2, -d / 2, 0.0), (w / 2, d / 2, 0.75))
    if not screen: return fr
    with near(60):
        monitor(fr, 0.0, 0.18, 0.75)
        cbox(fr, 'q_paint_k', (-0.22, -0.20, 0.75), (0.22, -0.07, 0.768), 0.006); cbox(fr, 'q_black', (0.28, -0.17, 0.75), (0.34, -0.07, 0.775), 0.012)
        cbox(fr, 'q_paint_k', (-0.66, 0.10, 0.75), (-0.46, 0.30, 0.79), 0.012); hose(fr, 'q_paint_k', [(-0.64, 0.13, 0.80), (-0.64, 0.20, 0.83), (-0.64, 0.27, 0.80)], 0.016, 8, 0.03)      # the telephone
        mug(fr, 0.46, -0.08, 0.75, ('q_paint_r', 'q_paint_b', 'q_paint_w')[int(abs(x * 3)) % 3])
        turned(fr, 'q_paint_k', (0.60, 0.22, 0.75), [(0.0, 0.0), (0.036, 0.0), (0.036, 0.10), (0.033, 0.10), (0.033, 0.01), (0.0, 0.01)], 14, 'z')
        for k in range(5): a = TAU * k / 5; fr.cyl(('q_paint_b', 'q_paint_r', 'q_paint_y', 'q_paint_g', 'q_black')[k], (0.60 + 0.012 * math.cos(a), 0.22 + 0.012 * math.sin(a), 0.76), (0.60 + 0.032 * math.cos(a), 0.22 + 0.032 * math.sin(a), 0.90), 0.004, 6)
        for k in range(3): cbox(fr, 'q_paint_k', (0.40, 0.08, 0.75 + 0.06 * k) if False else (-0.42, 0.12, 0.75 + 0.055 * k), (-0.12 - 0.0, 0.34, 0.757 + 0.055 * k) if False else (-0.36, 0.13, 0.76 + 0.055 * k), 0.002)
        for k in range(4): cbox(fr, 'q_paint_w', (-0.62 + 0.012 * k, -0.24 + 0.007 * k, 0.75 + 0.004 * k), (-0.41 + 0.012 * k, 0.057 + 0.007 * k, 0.753 + 0.004 * k), 0.0)
        fr.cyl('q_paint_b', (-0.52, -0.16, 0.772), (-0.42, -0.06, 0.772), 0.0045, 6)
        # an angle-poise lamp
        turned(fr, 'q_paint_k', (0.70, 0.30, 0.75), [(0.075, 0.0), (0.075, 0.012), (0.02, 0.022), (0.0, 0.022)], 18, 'z'); hose(fr, 'q_paint_k', [(0.70, 0.30, 0.77), (0.76, 0.32, 1.02), (0.60, 0.22, 1.20)], 0.007, 6); fr.cyl('q_paint_k', (0.62, 0.23, 1.215), (0.55, 0.19, 1.12), 0.022, 14, True, 0.062)
    with near(18):
        for r in range(4):
            for k in range(13): fr.box('q_cabin_d', (-0.205 + 0.0316 * k, -0.19 + 0.028 * r, 0.768), (-0.180 + 0.0316 * k, -0.168 + 0.028 * r, 0.772))
    return fr


def binder(fr, g, u, d, z, w, h, lean=0.0):
    """A lever-arch file on a shelf: its back, the label, the finger hole's ring."""
    cbox(fr, g, (u, -d, z), (u + w, -0.03, z + h), 0.003)
    fr.box('q_paint_w', (u + 0.012, -d - 0.0012, z + h * 0.50), (u + w - 0.012, -d, z + h * 0.88)); turned(fr, 'q_chrome', (u + w / 2, -d - 0.001, z + h * 0.18), [(0.014, 0.0), (0.011, -0.003), (0.008, 0.0)] if False else [(0.008, -0.002), (0.014, -0.002), (0.014, 0.0)], 10)


def carton(fr, x0, y0, x1, y1, z, h, seed=0):
    """A cardboard box: its tape along the top and down the front (-x and -y faces), a label."""
    cbox(fr, 'w_card', (x0, y0, z), (x1, y1, z + h), 0.004); xm = 0.5 * (x0 + x1); ym = 0.5 * (y0 + y1)
    fr.box('w_tape', (x0 - 0.001, ym - 0.022, z + h - 0.07), (x1 + 0.001, ym + 0.022, z + h + 0.001)); fr.box('q_paint_w', (x0 - 0.0015, y0 + 0.03, z + 0.3 * h), (x0, y0 + 0.03 + min(0.12, 0.35 * (y1 - y0)), z + 0.3 * h + min(0.08, 0.35 * h)))


def shelf_unit(x, y, ang, w=1.0, d=0.35, h=2.0, z=FL, n=5, g='q_cabin_d', fill=True, seed=0):
    R = random.Random(seed + 7); fr = Frame(x, y, z, ang)
    for sx in (-w / 2, w / 2 - 0.03):
        for sy in (-d, -0.03): cbox(fr, g, (sx, sy, 0.0), (sx + 0.03, sy + 0.03, h), 0.004)
    for sx in (-w / 2 + 0.014, w / 2 - 0.016): fr.beam(g, (sx, -d + 0.02, 0.15), (sx, -0.02, h - 0.2), 0.004, 0.02); fr.beam(g, (sx, -0.02, 0.15), (sx, -d + 0.02, h - 0.2), 0.004, 0.02)
    for k in range(n + 1):
        zz = 0.06 + k * (h - 0.09) / n
        cbox(fr, g, (-w / 2 + 0.004, -d + 0.002, zz), (w / 2 - 0.004, -0.004, zz + 0.026), 0.003)
        if not fill or k >= n: continue
        with near(45):
            u = -w / 2 + 0.05; cols = ('q_paint_b', 'q_paint_r', 'q_paint_k', 'q_paint_g', 'q_paint_w', 'q_paint_y')
            if k == 0 or R.random() < 0.25:
                while u < w / 2 - 0.36: bw = R.uniform(0.26, 0.38); carton(fr, u, -d + 0.03, u + bw, -0.04, zz + 0.026, R.uniform(0.20, 0.28)); u += bw + 0.03
                continue
            c = R.choice(cols)
            while u < w / 2 - 0.12:
                if R.random() < 0.22: c = R.choice(cols)
                bw = R.choice((0.052, 0.075, 0.075))
                if R.random() < 0.90: binder(fr, c, u, d - 0.05, zz + 0.026, bw, min(0.318, (h - 0.09) / n - 0.04))
                u += bw + 0.003
    fr.collide((-w / 2, -d, 0.0), (w / 2, 0.0, h))


def lockers(x, y, ang, n=5, z=FL):
    fr = Frame(x, y, z, ang)
    cbox(fr, 'q_cabin_d', (0.0, -0.47, 0.0), (n * 0.4, -0.02, 0.09), 0.006)
    for k in range(n):
        u = 0.4 * k
        cbox(fr, 'w_enamel', (u + 0.001, -0.48, 0.09), (u + 0.399, 0.0, 1.86), 0.004); cbox(fr, 'q_paint_b', (u + 0.012, -0.502, 0.105), (u + 0.388, -0.478, 1.845), 0.006)
        with near(45):
            for zz in (0.28, 1.58):
                for j in range(5): prism(Frame(*fr((u + 0.10, 0, 0))[:2], z, ang), 'q_paint_b', [(0.0, zz + 0.03 * j), (0.20, zz + 0.03 * j), (0.20, zz + 0.012 + 0.03 * j), (0.0, zz + 0.012 + 0.03 * j)], -0.511, -0.50, 0.003)
            cbox(fr, 'q_chrome', (u + 0.325, -0.516, 0.96), (u + 0.36, -0.50, 1.10), 0.004); hose(fr, 'q_steel', [(u + 0.334, -0.52, 0.975), (u + 0.334, -0.528, 0.945), (u + 0.352, -0.528, 0.945), (u + 0.352, -0.52, 0.975)], 0.004, 5, 0.008); cbox(fr, 'q_galv', (u + 0.325, -0.538, 0.905), (u + 0.361, -0.520, 0.945), 0.004)
            fr.box('q_paint_w', (u + 0.17, -0.504, 1.44), (u + 0.23, -0.502, 1.48))
            for zz in (0.25, 1.70): fr.cyl('q_steel', (u + 0.012, -0.505, zz), (u + 0.012, -0.505, zz + 0.07), 0.006, 6)
    prism(fr, 'w_enamel', [(0.0, 1.86), (n * 0.4, 1.86), (n * 0.4, 1.875), (0.0, 1.875)], -0.48, 0.0, 0.0)
    for v in (-0.93, -0.83, -0.73): cbox(fr, 'q_wood', (0.0, v, 0.425), (n * 0.4, v + 0.085, 0.46), 0.008)
    for u in (0.12, n * 0.4 - 0.12): hose(fr, 'q_paint_k', [(u, -0.92, 0.0), (u, -0.92, 0.415), (u, -0.66, 0.415), (u, -0.66, 0.0)], 0.014, 8, 0.04)
    with near(45):
        for k, (u, g) in enumerate(((0.25, 'q_paint_y'), (0.62, 'q_paint_w'), (1.35, 'q_paint_y'), (1.75, 'w_hivis'))): helmet(Frame(*fr((u, -0.24, 0))[:2], z + 1.875, ang - 1.4 + 0.3 * k), 0, 0, 0, g)
        for u in (0.45, 1.15, 1.6): boots(Frame(*fr((u, -0.78, 0))[:2], z, ang + 1.5 * math.pi), 0, 0, 0)
    fr.collide((0.0, -0.95, 0.0), (n * 0.4, 0.0, 1.88))


# ------------------------------------------------------------------ stores: drums, tyres, pallets, cones, barriers
def drum(x, y, z=TOP, g='q_drum'):
    r = 0.288
    P = [(0.0, 0.012), (r - 0.012, 0.012), (r - 0.010, 0.0), (r + 0.004, 0.0), (r + 0.004, 0.018), (r, 0.026)]
    for zz in (0.29, 0.585): P += [(r, zz - 0.022), (r + 0.011, zz - 0.008), (r + 0.011, zz + 0.008), (r, zz + 0.022)]
    P += [(r, 0.854), (r + 0.004, 0.862), (r + 0.004, 0.880), (r - 0.010, 0.880), (r - 0.014, 0.862), (0.0, 0.862)]
    turned(W0, g, (x, y, z), P, 24, 'z', 0.6)
    with near(45):
        a = (x * 7.1) % TAU
        for (d, rr) in ((0.19, 0.036), (-0.19, 0.018)): turned(W0, 'q_galv', (x + d * math.cos(a), y + d * math.sin(a), z + 0.862), [(rr, 0.0), (rr, 0.014), (rr * 0.6, 0.014), (rr * 0.5, 0.006), (0.0, 0.006)], 12, 'z')
        for k in range(5):                              # the label, wrapped round the front
            t0, t1 = -0.5 * math.pi - 0.45 + 0.18 * k, -0.5 * math.pi - 0.27 + 0.18 * k; rr = r + 0.0015
            q = [(x + rr * math.cos(t), y + rr * math.sin(t)) for t in (t0, t1)]
            for (za, zb, gg) in ((0.36, 0.50, 'q_paint_w'), (0.50, 0.54, 'q_paint_y')): pquad(W0, gg, (*q[0], z + za), (*q[1], z + za), (*q[1], z + zb), (*q[0], z + zb), [(math.cos(t0), math.sin(t0), 0), (math.cos(t1), math.sin(t1), 0)] + [(math.cos(t1), math.sin(t1), 0), (math.cos(t0), math.sin(t0), 0)])


def tyre_flat(x, y, z, r=0.5, w=0.28, g='q_tyre', seg=26):
    """A lorry tyre lying flat: rounded shoulders, the bead, tread grooves and shoulder blocks."""
    h = w - 0.004; c = (x, y, z)
    P = [(r * 0.56, 0.05), (r * 0.60, 0.018), (r * 0.74, 0.0), (r * 0.88, 0.012), (r * 0.965, 0.045)]
    for k in range(4): a = 0.055 + (h - 0.11) * (k + 0.5) / 4; P += [(r, a - 0.022), (r, a + 0.013), (r - 0.013, a + 0.015), (r - 0.013, a + 0.020)]
    P += [(r, h - 0.05), (r * 0.965, h - 0.045), (r * 0.88, h - 0.012), (r * 0.74, h), (r * 0.60, h - 0.018), (r * 0.56, h - 0.05), (r * 0.60, h * 0.5), (r * 0.56, 0.05)]
    turned(W0, g, c, P, seg, 'z', 0.55)
    with near(40):
        for k in range(seg):
            a = TAU * (k + 0.5) / seg; fr = Frame(x, y, z, a)
            for (za, zb) in ((0.02, 0.055), (h - 0.055, h - 0.02)): fr.box(g, (r * 0.93, -0.035, za), (r + 0.004, 0.035, zb))


def pallet(x, y, ang, z=TOP):
    fr = Frame(x, y, z, ang); R = random.Random(int(abs(x * 37 + y * 11 + z * 99)))
    for k in range(7): v = -0.5 + 0.1433 * k; cbox(fr, 'q_wood', (-0.6 + R.uniform(-0.006, 0.006), v, 0.120), (0.6 + R.uniform(-0.006, 0.006), v + (0.12 if k in (0, 3, 6) else 0.098), 0.140), 0.003)
    for u in (-0.6, -0.05, 0.5): cbox(fr, 'q_wood', (u, -0.5, 0.100), (u + 0.1, 0.48, 0.120), 0.003)
    for u in (-0.6, -0.0725, 0.455):
        for v in (-0.5, -0.0725, 0.355): cbox(fr, 'q_wood', (u, v, 0.022), (u + 0.145, v + 0.13, 0.100), 0.004)
    for v in (-0.5, -0.05, 0.38): cbox(fr, 'q_wood', (-0.6, v, 0.0), (0.6, v + 0.1, 0.022), 0.003)
    return fr


def cone(x, y, z=TOP, n=1):
    """A road cone with its reflective sleeves, or a stack of n."""
    fr = Frame(x, y, z, random.Random(int(abs(x * 91 + y * 57))).uniform(-0.2, 0.2))
    for k in range(n):
        dz = 0.075 * k; top = k == n - 1
        prism(Frame(x, y, z + dz, fr_ang(fr)), 'q_paint_k' if k % 1 == 0 else 'w_cone', [(-0.18, 0.0), (0.18, 0.0), (0.18, 0.022), (0.165, 0.034), (-0.165, 0.034), (-0.18, 0.022)], -0.18, 0.18, 0.014)
        rr = lambda h: 0.128 + (0.030 - 0.128) * h / 0.64
        c = (x, y, z + dz + 0.034)
        if not top: turned(W0, 'w_cone', c, [(0.150, 0.0), (rr(0.02), 0.014), (rr(0.10), 0.10)], 14, 'z'); continue
        for (g, a, b) in (('w_cone', 0.014, 0.23), ('w_refl', 0.23, 0.36), ('w_cone', 0.36, 0.44), ('w_refl', 0.44, 0.51), ('w_cone', 0.51, 0.63)): turned(W0, g, c, [(rr(a), a), (rr(b), b)], 18, 'z')
        turned(W0, 'w_cone', c, [(0.150, 0.0), (rr(0.014), 0.014)], 18, 'z'); turned(W0, 'w_cone', c, [(rr(0.63), 0.63), (rr(0.63) - 0.006, 0.64), (0.014, 0.642), (0.012, 0.60)], 14, 'z')


def fr_ang(fr): return math.atan2(fr.s, fr.c)


def barrier(x, y, ang, z=TOP):
    """A works barrier: round posts in rubber feet, two boards in red and white sheeting, a lamp at one end."""
    fr = Frame(x, y, z, ang)
    for u in (-0.8, 0.8):
        prism(Frame(*fr((u, 0, 0))[:2], z, ang + 0.5 * math.pi), 'q_black', [(-0.32, 0.0), (0.32, 0.0), (0.32, 0.035), (0.10, 0.085), (-0.10, 0.085), (-0.32, 0.035)], -0.10, 0.10, 0.012)
        fr.cyl('q_galv', (u, 0, 0.05), (u, 0, 1.02), 0.021, 10); fr.cyl('q_black', (u, 0, 1.02), (u, 0, 1.03), 0.022, 10)
        with near(45):
            for zz in (0.375, 0.845): cbox(fr, 'q_galv', (u - 0.03, -0.045, zz - 0.025), (u + 0.03, 0.026, zz + 0.025), 0.006)
    for (z0, z1) in ((0.72, 0.97), (0.30, 0.45)):
        cbox(fr, 'q_paint_w', (-1.0, -0.040, z0), (1.0, -0.022, z1), 0.004); s = (z1 - z0) * 0.7
        for k in range(4):
            a = -0.98 + 0.5 * k
            for yy, sg in ((-0.0412, -1), (-0.0208, 1)): pquad(fr, 'q_paint_r', (a, yy, z0 + 0.004), (a + 0.25, yy, z0 + 0.004), (min(a + 0.25 + s, 0.996), yy, z1 - 0.004), (min(a + s, 0.996), yy, z1 - 0.004), [(0, sg, 0)] * 4)


def sandbag(fr, x, y, z, seed=0): pillow(fr, 'q_spoil', (x, y, z), 0.52, 0.32, 0.13, seed)


def goods_stand(fr, seed):
    """The folding frame of a road sign, in tube, with its sandbags."""
    for u in (-0.3, 0.3):
        hose(fr, 'q_galv', [(u, -0.30, 0.012), (u, 0.05, 1.70)], 0.014, 8); hose(fr, 'q_galv', [(u, 0.45, 0.012), (u, 0.0, 1.10)], 0.014, 8)
        for v in (-0.30, 0.45): fr.cyl('q_black', (u, v, 0.0), (u, v, 0.03), 0.022, 8)
        fr.beam('q_steel', (u * 1.04, -0.20, 0.48), (u * 1.04, 0.28, 0.48), 0.004, 0.02)
    for (v, zz) in ((-0.30, 0.03), (0.45, 0.03), (-0.10, 0.95)): hose(fr, 'q_galv', [(-0.3, v, zz), (0.3, v, zz)], 0.012, 7)
    sandbag(fr, 0.0, 0.42, 0.03, seed)


def bagged(fr, kind):
    """What stands on the pallets: bags of cold-lay asphalt in bond, kerb stones banded together."""
    R = random.Random(kind)
    if kind == 1:
        for lv in range(4):
            for i in range(2):
                for j in range(3):
                    c = (-0.30 + 0.60 * i + R.uniform(-0.012, 0.012), -0.325 + 0.325 * j + R.uniform(-0.01, 0.01), 0.14 + 0.15 * lv)
                    pillow(fr, ('q_cabin_d', 'q_paint_k')[lv % 2], c, 0.60, 0.33, 0.165, lv * 7 + i * 3 + j)
                    with near(35): fr.box('q_paint_y', (c[0] - 0.16, c[1] - 0.09, c[2] + 0.163), (c[0] + 0.16, c[1] + 0.09, c[2] + 0.1665))
    else:
        for lv in range(3):
            for j in range(4): prism(Frame(*fr((0, -0.355 + 0.24 * j, 0))[:2], TOP, fr_ang(fr) + 0.5 * math.pi), 'q_concrete', [(-0.108, 0.142 + 0.155 * lv), (0.108, 0.142 + 0.155 * lv), (0.108, 0.262 + 0.155 * lv), (0.080, 0.292 + 0.155 * lv), (-0.108, 0.292 + 0.155 * lv)], -0.5, 0.5, 0.006)
        for u in (-0.3, 0.3): hose(fr, 'q_steel', [(u, -0.475, 0.12), (u, -0.475, 0.606), (u, 0.478, 0.606), (u, 0.478, 0.12)], 0.004, 4)


def tin(fr, x, y, z, r=0.10, h=0.22, g='q_paint_w', lid=True):
    """A paint tin with its rims, lid and wire handle."""
    turned(fr, g, (x, y, z), [(0.0, 0.004), (r - 0.004, 0.004), (r + 0.003, 0.0), (r + 0.003, 0.010), (r, 0.014), (r, h - 0.014), (r + 0.003, h - 0.010), (r + 0.003, h), (r - 0.012, h), (r - 0.014, h - 0.008), (0.0, h - 0.006)], 18, 'z', 0.5)
    fr.cyl('q_galv', (x, y, z + h * 0.30), (x, y, z + h * 0.78), r + 0.0012, 18, False)
    with near(35): hose(fr, 'q_steel', [(x - r - 0.004, y, z + h * 0.8), (x - r * 0.9, y - r * 0.95, z + h * 0.45), (x + r * 0.9, y - r * 0.95, z + h * 0.45), (x + r + 0.004, y, z + h * 0.8)], 0.003, 5, 0.05)


def jerrycan(fr, x, y, z, g='q_paint_r'):
    """A steel can: pressed cross on its sides, three handles, the cap. 0.34 long (x), 0.16 wide (y), 0.45 high."""
    prism(fr, g, [(x - 0.17, z + 0.02), (x - 0.15, z), (x + 0.15, z), (x + 0.17, z + 0.02), (x + 0.17, z + 0.33), (x + 0.10, z + 0.40), (x - 0.15, z + 0.40), (x - 0.17, z + 0.38)], y - 0.08, y + 0.08, 0.02)
    for s in (-1, 1): fr.beam(g, (x - 0.12, y + s * 0.081, z + 0.06), (x + 0.12, y + s * 0.081, z + 0.31), 0.016, 0.02); fr.beam(g, (x + 0.12, y + s * 0.081, z + 0.06), (x - 0.12, y + s * 0.081, z + 0.31), 0.016, 0.02)
    for v in (-0.045, 0.0, 0.045): hose(fr, g, [(x - 0.12, y + v, z + 0.395), (x - 0.10, y + v, z + 0.44), (x + 0.03, y + v, z + 0.44), (x + 0.05, y + v, z + 0.395)], 0.010, 7, 0.02)
    fr.cyl('q_paint_k', (x + 0.125, y, z + 0.36), (x + 0.155, y, z + 0.405), 0.030, 12)


def pick_bin(fr, x, y, z, g, w=0.20, d=0.34, h=0.17, seed=0):
    """An open-fronted picking bin (its front toward -x) with something in it."""
    side = [(x, z), (x + d, z), (x + d, z + h), (x + 0.12, z + h), (x + 0.03, z + h * 0.55), (x, z + h * 0.5)]
    for v in (y, y + w - 0.006): prism(fr, g, side, v, v + 0.006, 0.0)
    fr.box(g, (x, y, z), (x + d, y + w, z + 0.006)); fr.box(g, (x + d - 0.006, y, z), (x + d, y + w, z + h)); fr.box(g, (x, y, z), (x + 0.006, y + w, z + h * 0.5)); fr.box('q_paint_w', (x - 0.0015, y + 0.04, z + 0.02), (x, y + w - 0.04, z + 0.06))
    R = random.Random(seed)
    with near(25):
        for k in range(9): fr.cyl(('q_chrome', 'q_steel', 'q_galv')[seed % 3], (x + 0.05 + R.uniform(0, 0.22), y + 0.03 + R.uniform(0, 0.12), z + 0.03), (x + 0.07 + R.uniform(0, 0.22), y + 0.03 + R.uniform(0, 0.12), z + 0.06 + R.uniform(0, 0.03)), 0.012, 6)


# ------------------------------------------------------------------ hand tools, hung on a board that faces -y
def tools_on_board(x0, x1, y, z0):
    """Real tools in rows on the perforated board: spanners by size, hammers, screwdrivers, pliers, saws, a level."""
    F = lambda x, z: Frame(x, y, z, 0.0)
    def flat(fr, g, P, t=0.008, c=0.002): prism(fr, g, P, -0.016 - t, -0.016, c)
    def peg(fr, u, w): fr.cyl('q_galv', (u, 0, w), (u, -0.05, w + 0.008), 0.0035, 5)
    def spanner(x, z, L):
        fr = F(x, z); r = L * 0.075; s = L * 0.032
        jaw = arc(0, 0, r, 128, 412, 12); jaw = [(a, b + L) for a, b in jaw] + [(r * 0.32, L + r * 0.05), (0, L - r * 0.25), (-r * 0.32, L + r * 0.05)]
        flat(fr, 'q_chrome', jaw, 0.010); flat(fr, 'q_chrome', [(-s, r * 0.6), (s, r * 0.6), (s * 0.9, L - r * 0.7), (-s * 0.9, L - r * 0.7)], 0.006)
        turned(fr, 'q_chrome', (0, -0.021, 0), [(r * 0.55, 0.005), (r * 0.55, -0.005), (r * 0.95, -0.005), (r * 0.95, 0.005)] if False else [(r * 0.95, 0.005), (r * 0.95, 0.0051)], 14); flat(fr, 'q_chrome', band(arc(0, 0, r * 0.95, 0, 360, 14), arc(0, 0, r * 0.55, 0, 360, 14)), 0.010, 0.0); peg(fr, 0, r * 0.45)
    def hammer(x, z, L=0.33, big=1.0):
        fr = F(x, z); fr.cyl('q_wood', (0, -0.035, 0), (0, -0.035, L), 0.015, 10, True, 0.011); fr.cyl('q_black', (0, -0.035, 0), (0, -0.035, L * 0.35), 0.018, 10)
        fr.cyl('q_steel', (-0.045 * big, -0.035, L), (0.03 * big, -0.035, L), 0.016 * big, 12); fr.cyl('q_chrome', (-0.060 * big, -0.035, L), (-0.045 * big, -0.035, L), 0.020 * big, 12); prism(fr, 'q_steel', [(0.03 * big, L - 0.014 * big), (0.03 * big, L + 0.014 * big), (0.085 * big, L - 0.004), (0.085 * big, L - 0.012)], -0.047, -0.023, 0.003)
        for s in (-0.03, 0.03): peg(fr, s, L - 0.03 * big)
    def driver(x, z, L, g):
        fr = F(x, z); turned(fr, g, (0, -0.03, L), [(0.0, 0.0), (0.009, 0.0), (0.015, 0.015), (0.013, 0.05), (0.016, 0.085), (0.010, 0.10), (0.0, 0.103)], 10, 'z'); fr.cyl('q_chrome', (0, -0.03, 0.0), (0, -0.03, L), 0.0035, 8); peg(fr, 0.014, L - 0.004)
    def pliers(x, z, g):
        fr = F(x, z)
        for s in (-1, 1): hose(fr, g, [(s * 0.030, -0.026, 0.0), (s * 0.034, -0.026, 0.06), (s * 0.008, -0.026, 0.125)], 0.008, 8, 0.04); flat(fr, 'q_steel', [(s * 0.002, 0.125), (s * 0.016, 0.13), (s * 0.014, 0.16), (s * 0.004, 0.20), (s * 0.0005, 0.20)], 0.012)
        fr.cyl('q_steel', (0, -0.034, 0.130), (0, -0.014, 0.130), 0.012, 12); peg(fr, 0, 0.10)
    def hacksaw(x, z):
        fr = F(x, z); hose(fr, 'q_paint_r', [(0.0, -0.03, 0.02), (0.0, -0.03, 0.13), (0.36, -0.03, 0.13), (0.36, -0.03, 0.02)], 0.007, 8, 0.03); fr.box('q_chrome', (0.0, -0.031, 0.014), (0.36, -0.029, 0.028)); prism(fr, 'q_black', [(-0.01, 0.0), (-0.05, -0.02), (-0.085, 0.10), (-0.05, 0.13), (0.0, 0.11)], -0.042, -0.018, 0.006); peg(fr, 0.18, 0.118)
    def handsaw(x, z):
        fr = F(x, z); flat(fr, 'q_chrome', [(0.0, 0.0), (0.50, 0.04), (0.50, 0.10), (0.0, 0.15)], 0.002, 0.0); prism(fr, 'q_wood', [(0.03, -0.01), (0.04, 0.16), (-0.03, 0.18), (-0.12, 0.13), (-0.10, 0.0), (-0.04, -0.02)], -0.030, -0.008, 0.007); prism(fr, 'q_black', [(-0.02, 0.05), (-0.03, 0.12), (-0.08, 0.10), (-0.07, 0.04)], -0.0305, -0.0075, 0.0); peg(fr, 0.42, 0.095)
    def level(x, z):
        fr = F(x, z); cbox(fr, 'q_paint_y', (0.0, -0.040, 0.0), (0.60, -0.016, 0.055), 0.003)
        for u in (0.06, 0.30, 0.54): fr.cyl('q_lamp_g' if False else 'q_paint_g', (u - 0.018, -0.0405, 0.03), (u + 0.018, -0.0405, 0.03), 0.007, 8); fr.box('q_black', (u - 0.025, -0.0405, 0.018), (u + 0.025, -0.040, 0.042))
        for u in (0.12, 0.48): peg(fr, u, -0.008)
    def square(x, z): fr = F(x, z); flat(fr, 'q_wood', [(0, 0), (0.035, 0), (0.035, 0.20), (0, 0.20)], 0.014, 0.003); flat(fr, 'q_chrome', [(0.035, 0.155), (0.30, 0.155), (0.30, 0.20), (0.035, 0.20)], 0.002, 0.0); peg(fr, 0.15, 0.147)
    def pipewrench(x, z):
        fr = F(x, z); flat(fr, 'q_paint_r', [(-0.02, 0.0), (0.02, 0.0), (0.016, 0.28), (0.035, 0.33), (0.028, 0.36), (-0.016, 0.33)], 0.018, 0.005); flat(fr, 'q_steel', [(-0.022, 0.30), (-0.004, 0.30), (0.004, 0.40), (0.045, 0.40), (0.045, 0.43), (-0.022, 0.43)], 0.014, 0.003); fr.cyl('q_steel', (-0.013, -0.036, 0.27), (-0.013, -0.036, 0.30), 0.014, 10); peg(fr, 0.03, 0.31)
    cbox(W0, 'w_enamel', (x0, y, z0), (x1, y + 0.02, z0 + 1.10), 0.004)
    with near(18):
        for i in range(int((x1 - x0 - 0.1) / 0.075)):
            for j in range(13): box('q_black', (x0 + 0.07 + 0.075 * i, y - 0.0006, z0 + 0.09 + 0.075 * j), (x0 + 0.078 + 0.075 * i, y, z0 + 0.098 + 0.075 * j), bottom=False)
    with near(60):
        for k in range(10): spanner(x0 + 0.16 + 0.095 * k, z0 + 0.66 - 0.0 * k, 0.32 - 0.018 * k)
        for k in range(8): spanner(x0 + 0.14 + 0.075 * k, z0 + 0.36, 0.20 - 0.011 * k)
        for k in range(3): hammer(x0 + 1.32 + 0.24 * k, z0 + 0.60, 0.34 - 0.03 * k, 1.35 - 0.2 * k)
        for k in range(8): driver(x0 + 0.86 + 0.062 * k, z0 + 0.38 + 0.010 * k, 0.17 - 0.012 * k, ('q_paint_r', 'q_paint_y', 'q_paint_b')[k % 3])
        for k in range(4): pliers(x0 + 1.50 + 0.13 * k, z0 + 0.31, ('q_paint_r', 'q_paint_b', 'q_paint_y', 'q_paint_g')[k])
        hacksaw(x0 + 2.20, z0 + 0.84); handsaw(x0 + 2.24, z0 + 0.56); level(x0 + 2.08, z0 + 0.36); square(x0 + 2.80, z0 + 0.32)
        for k in range(3): pipewrench(x0 + 2.98 + 0.15 * k, z0 + 0.60, )
        coil(F(x0 + 3.72, z0 + 0.80), 'q_paint_y', (0, -0.03, 0), 0.15, 0.011, 4, 'y'); coil(F(x0 + 4.10, z0 + 0.80), 'q_rubber', (0, -0.03, 0), 0.16, 0.013, 4, 'y'); coil(F(x0 + 3.90, z0 + 0.36), 'q_paint_r', (0, -0.03, 0), 0.15, 0.010, 4, 'y')
        for k in range(5): fr = F(x0 + 0.20 + 0.16 * k, z0 + 0.10); flat(fr, 'q_steel', [(-0.012, 0.0), (0.012, 0.0), (0.012, 0.16), (-0.012, 0.16)], 0.012); fr.cyl(('q_paint_r', 'q_paint_b')[k % 2], (0, -0.022, 0.15), (0, -0.022, 0.23), 0.014, 8)            # chisels
        for k in range(3): fr = F(x0 + 1.25 + 0.28 * k, z0 + 0.13); hose(fr, 'q_paint_b', [(0, -0.03, 0), (0, -0.03, 0.15), (0.16, -0.03, 0.15), (0.16, -0.03, 0.09)], 0.009, 8, 0.03); fr.cyl('q_steel', (0.06, -0.03, 0.0), (0.16, -0.03, 0.0), 0.006, 8) if False else fr.cyl('q_steel', (0.16, -0.03, 0.01), (0.16, -0.03, 0.09), 0.006, 8); fr.beam('q_paint_b', (0, -0.03, 0.0), (0.02, -0.03, 0.0), 0.03)     # clamps


def workshop():
    """Bay 4: the bench with its drawers, vice, grinder and lamp, the tool board, a drill press, a roller cabinet."""
    bx0, bx1, by = 12.5, 17.3, SY1 - 0.22
    for k in range(5): cbox(W0, 'q_wood', (bx0, by - 0.8 + 0.16 * k + 0.002, 0.895), (bx1, by - 0.8 + 0.16 * (k + 1) - 0.002, 0.96), 0.005)
    cbox(W0, 'q_steel', (bx0 - 0.004, by - 0.812, 0.90), (bx1 + 0.004, by - 0.798, 0.965), 0.003)
    for u in (bx0 + 0.05, 0.5 * (bx0 + bx1) - 0.03, bx1 - 0.13):
        for v in (by - 0.74, by - 0.12): cbox(W0, 'q_paint_g', (u, v, TOP), (u + 0.08, v + 0.08, 0.895), 0.008); cbox(W0, 'q_paint_g', (u - 0.03, v - 0.03, TOP), (u + 0.11, v + 0.11, TOP + 0.012), 0.003)
        cbox(W0, 'q_paint_g', (u + 0.01, by - 0.70, 0.80), (u + 0.07, by - 0.10, 0.88), 0.006)
    cbox(W0, 'q_paint_g', (bx0 + 0.05, by - 0.77, 0.24), (bx1 - 0.05, by - 0.03, 0.28), 0.006); collide((bx0, by - 0.8, 0.0), (bx1, by, 0.96))
    for (u, n) in ((14.05, 4), (15.35, 4)):                                       # two drawer units
        cbox(W0, 'q_paint_g', (u, by - 0.74, 0.30), (u + 0.56, by - 0.12, 0.89), 0.008)
        for j in range(n): z = 0.32 + 0.14 * j; cbox(W0, 'q_cabin_d', (u + 0.02, by - 0.758, z), (u + 0.54, by - 0.738, z + 0.128), 0.004); cbox(W0, 'q_chrome', (u + 0.14, by - 0.778, z + 0.088), (u + 0.42, by - 0.756, z + 0.106), 0.004)
    # the vice: base, body, the sliding jaw, screw and bar
    v = Frame(13.15, by - 0.66, 0.96, -0.5 * math.pi)
    turned(v, 'q_paint_b', (0, 0, 0), [(0.10, 0.0), (0.10, 0.02), (0.065, 0.035), (0.06, 0.07)], 18, 'z'); prism(v, 'q_paint_b', [(-0.12, 0.07), (0.09, 0.07), (0.09, 0.11), (0.03, 0.12), (0.03, 0.20), (-0.05, 0.20), (-0.12, 0.13)], -0.055, 0.055, 0.012)
    prism(v, 'q_paint_b', [(0.07, 0.20), (0.07, 0.12), (0.05, 0.075), (0.20, 0.075), (0.18, 0.14), (0.13, 0.20)], -0.055, 0.055, 0.012); cbox(v, 'q_steel', (0.03, -0.075, 0.165), (0.042, 0.075, 0.205), 0.002); cbox(v, 'q_steel', (0.058, -0.075, 0.165), (0.07, 0.075, 0.205), 0.002)
    v.cyl('q_chrome', (0.18, 0, 0.105), (0.27, 0, 0.105), 0.014, 12); v.cyl('q_steel', (0.24, 0, 0.105), (0.275, 0, 0.105), 0.024, 12); v.cyl('q_chrome', (0.258, -0.11, 0.135), (0.258, 0.11, 0.075), 0.007, 8)
    for s in (-1, 1): ball('q_chrome', v((0.258, s * 0.11, 0.105 - s * 0.03)), 0.012, 1, 1, 8, 6)
    with near(60):
        # a bench grinder, a cantilever tool box standing open, oil cans, a tray of parts, rags, a radio, a swing lamp
        g = Frame(16.75, by - 0.5, 0.96, -0.5 * math.pi); turned(g, 'q_paint_g', (0, 0, 0.17), [(0.05, -0.13), (0.075, -0.10), (0.08, 0.10), (0.05, 0.13)], 18); cbox(g, 'q_paint_g', (-0.07, -0.08, 0.0), (0.09, 0.08, 0.09), 0.012)
        for s in (-1, 1): turned(g, 'q_concrete', (0, s * 0.18, 0.17), [(0.02, -0.013), (0.095, -0.013), (0.095, 0.013), (0.02, 0.013)], 24); prism(g, 'q_paint_k', band(arc(0, 0.17, 0.112, 45, 285, 14), arc(0, 0.17, 0.100, 45, 285, 14)), s * 0.18 - 0.024, s * 0.18 + 0.024, 0.0); g.box('q_steel', (0.10, s * 0.18 - 0.03, 0.155), (0.15, s * 0.18 + 0.03, 0.163))
        t = Frame(15.05, by - 0.42, 0.96, 0.0); cbox(t, 'q_paint_r', (-0.22, -0.10, 0.0), (0.22, 0.10, 0.13), 0.008)
        for s in (-1, 1):
            for j in range(2): c = s * (0.13 + 0.08 * j); zz = 0.17 + 0.075 * j; cbox(t, 'q_paint_r', (-0.22, c - 0.055, zz), (0.22, c + 0.055, zz + 0.05), 0.004); t.box('q_black', (-0.21, c - 0.048, zz + 0.048), (0.21, c + 0.048, zz + 0.0515)); [t.beam('q_steel', (u, s * 0.08, 0.10), (u, c, zz + 0.02), 0.004, 0.018) for u in (-0.225, 0.225)]; [t.cyl(('q_chrome', 'q_paint_y', 'q_steel')[(k + j) % 3], (-0.18 + 0.085 * k, c - 0.03, zz + 0.056), (-0.12 + 0.085 * k, c + 0.03, zz + 0.056), 0.007, 7) for k in range(4)]
        hose(t, 'q_chrome', [(-0.12, 0, 0.13), (-0.12, 0, 0.25), (0.12, 0, 0.25), (0.12, 0, 0.13)], 0.008, 7, 0.03)
        for k in range(3): c = (15.62 + 0.16 * k, by - 0.24, 0.96); g_ = ('q_paint_y', 'q_paint_g', 'q_paint_k')[k]; turned(W0, g_, c, [(0.0, 0.0), (0.05, 0.0), (0.05, 0.14), (0.015, 0.19), (0.012, 0.21), (0.0, 0.212)], 14, 'z'); hose(W0, 'q_steel', [(c[0], c[1], c[2] + 0.20), (c[0], c[1] - 0.02, c[2] + 0.25), (c[0], c[1] - 0.10, c[2] + 0.30)], 0.004, 5, 0.02)
        cbox(W0, 'q_galv', (15.60, by - 0.66, 0.96), (16.05, by - 0.38, 0.968), 0.0); [box('q_galv', a, b) for a, b in (((15.60, by - 0.66, 0.96), (16.05, by - 0.652, 0.99)), ((15.60, by - 0.388, 0.96), (16.05, by - 0.38, 0.99)), ((15.60, by - 0.66, 0.96), (15.608, by - 0.38, 0.99)), ((16.042, by - 0.66, 0.96), (16.05, by - 0.38, 0.99)))]
        R = random.Random(8)
        for k in range(16): p = (R.uniform(15.64, 16.0), R.uniform(by - 0.62, by - 0.42)); r = R.uniform(0.010, 0.022); turned(W0, R.choice(('q_chrome', 'q_steel', 'q_galv')), (p[0], p[1], 0.968), [(r * 0.5, 0.0), (r, 0.0), (r, 0.012), (r * 0.5, 0.012)], 6, 'z')
        pillow(W0, 'q_paint_r', (13.65, by - 0.3, 0.96), 0.24, 0.17, 0.045, 5); hose(W0, 'q_paint_k', [(13.85, by - 0.08, 0.96), (13.85, by - 0.10, 1.32), (14.0, by - 0.42, 1.52)], 0.008, 6); W0.cyl('q_paint_g', (13.98, by - 0.38, 1.54), (14.05, by - 0.50, 1.44), 0.025, 14, True, 0.075)
        cbox(W0, 'q_paint_y', (12.62, by - 0.30, 0.96), (12.92, by - 0.16, 1.16), 0.02); [W0.cyl('q_black', (u, by - 0.305, 1.05), (u, by - 0.30, 1.05), 0.045, 14) for u in (12.70, 12.84)]; hose(W0, 'q_black', [(12.64, by - 0.23, 1.15), (12.64, by - 0.23, 1.22), (12.90, by - 0.23, 1.22), (12.90, by - 0.23, 1.15)], 0.009, 7, 0.02)
        for k in range(3):                                                        # crates under the bench
            u = bx0 + (0.25, 0.85, 3.75)[k]; g_ = ('q_paint_b', 'q_paint_r', 'q_paint_y')[k]
            cbox(W0, g_, (u, by - 0.62, 0.28), (u + 0.50, by - 0.24, 0.50), 0.01); cbox(W0, g_, (u - 0.015, by - 0.635, 0.48), (u + 0.515, by - 0.225, 0.51), 0.006); box('q_black', (u + 0.17, by - 0.6225, 0.42), (u + 0.33, by - 0.62, 0.455)); [box(g_, (u + 0.06 + 0.12 * j, by - 0.63, 0.29), (u + 0.075 + 0.12 * j, by - 0.62, 0.48)) for j in range(4)]
    tools_on_board(bx0 + 0.2, bx1 - 0.2, by - 0.02, 1.25)
    # the roller cabinet, at the bench's west end, and the drill press beside it
    c = Frame(12.15 - 0.10, by - 0.33, TOP, -0.5 * math.pi)
    cbox(c, 'q_paint_r', (-0.24, -0.34, 0.12), (0.24, 0.34, 0.92), 0.012); cbox(c, 'q_black', (-0.25, -0.35, 0.92), (0.26, 0.35, 0.945), 0.008)
    for j, (a, h) in enumerate(((0.14, 0.17), (0.32, 0.13), (0.46, 0.13), (0.60, 0.09), (0.70, 0.09), (0.80, 0.09))): cbox(c, 'q_paint_r', (0.24, -0.32, a), (0.256, 0.32, a + h - 0.008), 0.004); cbox(c, 'q_chrome', (0.254, -0.30, a + h - 0.032), (0.274, 0.30, a + h - 0.014), 0.004)
    for sx in (-0.18, 0.18):
        for sy in (-0.28, 0.28): c.cyl('q_black', (sx, sy - 0.02, 0.055), (sx, sy + 0.02, 0.055), 0.055, 16); cbox(c, 'q_galv', (sx - 0.03, sy - 0.03, 0.10), (sx + 0.03, sy + 0.03, 0.125), 0.004)
    hose(c, 'q_chrome', [(-0.15, 0.34, 0.80), (-0.15, 0.40, 0.80), (0.15, 0.40, 0.80), (0.15, 0.34, 0.80)], 0.012, 8, 0.03); collide((11.70, by - 0.60, 0.0), (12.45, by, 0.95))
    # the trolley jack, a creeper, a broom, the steel bin
    j = Frame(13.95, 21.15, TOP, math.pi)
    for s in (-1, 1): prism(j, 'q_paint_r', [(-0.45, 0.05), (0.42, 0.05), (0.42, 0.11), (0.20, 0.17), (-0.45, 0.14)], s * 0.13 - 0.008, s * 0.13 + 0.008, 0.002); j.cyl('q_steel', (-0.40, s * 0.15, 0.055), (-0.40, s * 0.19, 0.055), 0.055, 16); j.cyl('q_steel', (0.36, s * 0.14, 0.04), (0.36, s * 0.18, 0.04), 0.04, 14)
    prism(j, 'q_paint_k', [(0.30, 0.09), (-0.32, 0.13), (-0.36, 0.17), (-0.30, 0.19), (0.30, 0.14)], -0.05, 0.05, 0.008); turned(j, 'q_paint_k', (-0.34, 0, 0.18), [(0.03, 0.0), (0.06, 0.015), (0.06, 0.03), (0.045, 0.03), (0.045, 0.02), (0.0, 0.02)], 16, 'z'); hose(j, 'q_paint_r', [(0.40, 0, 0.13), (1.15, 0, 0.85)], 0.016, 10); hose(j, 'q_black', [(1.02, 0, 0.725), (1.17, 0, 0.87)], 0.022, 10)
    turned(W0, 'q_galv', (12.35, 22.75, TOP), [(0.0, 0.0), (0.22, 0.0), (0.23, 0.02), (0.27, 0.78), (0.285, 0.80), (0.27, 0.82), (0.26, 0.79), (0.22, 0.05), (0.0, 0.05)], 22, 'z'); [hose(W0, 'q_galv', [(12.35 + s * 0.27, 22.68, 0.72), (12.35 + s * 0.33, 22.68, 0.70), (12.35 + s * 0.33, 22.82, 0.70), (12.35 + s * 0.27, 22.82, 0.72)], 0.010, 6, 0.03) for s in (-1, 1)]
    b = Frame(11.55, by - 0.02, TOP, 0.0); b.cyl('q_wood', (0, -0.30, 0.09), (0, -0.03, 1.45), 0.013, 9); cbox(b, 'q_paint_r', (-0.20, -0.34, 0.06), (0.20, -0.27, 0.11), 0.012)
    with near(30): [b.beam('q_wood', (-0.18 + 0.03 * k, -0.305, 0.065), (-0.19 + 0.032 * k, -0.33, 0.0), 0.022, 0.05) for k in range(13)]


def racking():
    """The store rack along the east wall: punched uprights with their braces, box beams, decks; what lies on it."""
    x1 = SX1; rx0, rx1 = x1 - 0.22 - 0.75, x1 - 0.22; Y = (16.4, 18.6, 20.8, 23.0); Zs = (0.25, 1.1, 1.95, 2.8)
    for y in Y:
        for x in (rx0, rx1 - 0.07):
            cbox(W0, 'q_paint_b', (x, y - 0.035, TOP), (x + 0.07, y + 0.035, 3.05), 0.006); cbox(W0, 'q_steel', (x - 0.02, y - 0.06, TOP), (x + 0.09, y + 0.06, TOP + 0.008), 0.0)
            with near(25): [box('q_black', (x - 0.001, y + s - 0.006, 0.2 + 0.075 * k), (x, y + s + 0.006, 0.225 + 0.075 * k)) for k in range(37) for s in (-0.017, 0.017)]
        for k in range(5): a, b = 0.25 + 0.52 * k, 0.25 + 0.52 * (k + 1); beam('q_galv', (rx0 + 0.05, y, a if k % 2 else b), (rx1 - 0.05, y, b if k % 2 else a), 0.025)
    R = random.Random(12); F = W0
    for zi, zz in enumerate(Zs):
        for (ya, yb) in zip(Y[:-1], Y[1:]):
            for x in (rx0 + 0.005, rx1 - 0.055): cbox(W0, 'w_hivis', (x, ya + 0.035, zz - 0.11), (x + 0.05, yb - 0.035, zz), 0.006)
            for k in range(5): cbox(W0, 'q_wood', (rx0 + 0.01 + 0.147 * k, ya + 0.04, zz), (rx0 + 0.150 + 0.147 * k, yb - 0.04, zz + 0.022), 0.003)
            with near(40): cbox(W0, 'q_paint_w', (rx0 + 0.002, 0.5 * (ya + yb) - 0.08, zz - 0.085), (rx0 + 0.005, 0.5 * (ya + yb) + 0.08, zz - 0.03), 0.0)
        z = zz + 0.022
        with near(55):
            for b, (ya, yb) in enumerate(zip(Y[:-1], Y[1:])):
                y = ya + 0.10; kind = (zi * 3 + b * 2) % 6
                if kind == 0:
                    for r_ in range(2 if zi < 3 else 1):
                        for k in range(8): pick_bin(F, rx0 + 0.03, ya + 0.12 + 0.245 * k, z + 0.19 * r_, ('q_paint_b', 'q_paint_r', 'q_paint_y')[(k // 3 + r_) % 3], 0.23, 0.42, 0.18, k + 3 * r_)
                elif kind == 1:
                    while y < yb - 0.55: w = R.uniform(0.36, 0.55); h = R.uniform(0.26, 0.42); carton(F, rx0 + 0.06 + R.uniform(0, 0.05), y, rx1 - 0.10, y + w, z, h); (R.random() < 0.5 and h < 0.34) and carton(F, rx0 + 0.12, y + 0.04, rx1 - 0.2, y + w - 0.06, z + h, 0.22); y += w + R.uniform(0.03, 0.12)
                elif kind == 2:
                    for k in range(9): tin(F, rx0 + 0.16 + 0.24 * (k % 2), ya + 0.20 + 0.22 * k, z, 0.095, 0.21, ('q_paint_w', 'q_paint_y', 'q_paint_w', 'q_paint_r')[k % 4]); (k % 3 == 0) and tin(F, rx0 + 0.16 + 0.24 * (k % 2), ya + 0.20 + 0.22 * k, z + 0.21, 0.095, 0.21, 'q_paint_w')
                elif kind == 3:
                    for k in range(7): jerrycan(F, rx0 + 0.24, ya + 0.24 + 0.215 * k, z, ('q_paint_g', 'q_paint_r', 'q_paint_g', 'q_paint_k')[k % 4])
                    coil(F, 'q_rubber', (rx0 + 0.40, yb - 0.33, z), 0.22, 0.02, 4)
                elif kind == 4:
                    for k in range(3): coil(F, ('q_paint_y', 'q_rubber', 'w_hivis')[k], (rx0 + 0.36, ya + 0.40 + 0.62 * k, z), 0.25, 0.021, 4 + k)
                else:
                    for k in range(5): helmet(Frame(rx0 + 0.22, ya + 0.24 + 0.36 * k, z, math.pi), 0, 0, 0, ('q_paint_y', 'q_paint_w', 'w_hivis')[k % 3]); boots(Frame(rx0 + 0.52, ya + 0.24 + 0.36 * k, z, math.pi), 0, 0, 0)
    collide((rx0, 16.4, 0.0), (rx1, 23.0, 3.0))


def bottles_and_oil():
    """Bay 3's drums, pump and waste-oil tank, bay 1's gas bottles in their cage, a hand truck."""
    for (dx, dy, g) in ((7.0, 24.3, 'q_drum'), (7.65, 24.3, 'q_drum'), (8.3, 24.3, 'q_paint_r'), (7.3, 23.7, 'q_drum'), (7.95, 23.7, 'q_paint_g')): drum(dx, dy, TOP, g)
    pallet(9.6, 24.0, 0.0); drum(9.3, 24.0, TOP + 0.14); drum(9.92, 24.0, TOP + 0.14, 'q_paint_r'); z = TOP + 1.0
    turned(W0, 'q_paint_r', (9.3, 23.81, z), [(0.03, 0.0), (0.03, 0.10), (0.05, 0.12), (0.05, 0.26), (0.03, 0.28), (0.0, 0.29)], 16, 'z'); hose(W0, 'q_chrome', [(9.3, 23.81, z + 0.20), (9.3, 23.70, z + 0.20), (9.3, 23.60, z + 0.20), (9.3, 23.56, z + 0.12)], 0.016, 8, 0.05); hose(W0, 'q_paint_k', [(9.35, 23.81, z + 0.20), (9.42, 23.81, z + 0.20), (9.42, 23.72, z + 0.36)], 0.009, 7, 0.02)
    hose(W0, 'q_rubber', [(9.3, 23.56, z + 0.12), (9.28, 23.52, 0.7), (9.1, 23.35, 0.10), (8.8, 23.4, 0.08)], 0.016, 8, 0.2); collide((6.6, 23.3, 0.0), (10.4, 24.78, 1.1))
    cbox(W0, 'q_paint_k', (10.8, 23.9, TOP + 0.08), (11.8, 24.7, 1.0), 0.05); [cbox(W0, 'q_steel', (u, 23.95, TOP), (u + 0.1, 24.65, TOP + 0.09), 0.008) for u in (10.88, 11.62)]; cbox(W0, 'q_paint_y', (11.0, 23.885, 0.55), (11.6, 23.90, 0.80), 0.004); text('q_paint_k', 'WASTE OIL', 0.095, (11.3, 23.882, 0.645), 'S')
    turned(W0, 'q_galv', (11.1, 24.3, 1.0), [(0.03, 0.0), (0.03, 0.04), (0.16, 0.14), (0.15, 0.14), (0.02, 0.045), (0.0, 0.045)], 18, 'z'); collide((10.8, 23.9, 0.0), (11.8, 24.7, 1.0))
    cx, cy = SX0 + 0.22, 17.0
    for k in range(3):
        g = ('q_paint_r', 'q_paint_k', 'q_paint_r')[k]; c = (cx + 0.25, cy + 0.3 * k, TOP)
        turned(W0, g, c, [(0.0, 0.0), (0.108, 0.0), (0.115, 0.012), (0.115, 1.12), (0.106, 1.20), (0.080, 1.26), (0.045, 1.29), (0.045, 1.33)], 20, 'z', 0.5); turned(W0, 'q_steel', c, [(0.050, 1.31), (0.050, 1.44), (0.035, 1.47), (0.0, 1.47)], 14, 'z'); W0.cyl('q_paint_w', (c[0], c[1], 0.78), (c[0], c[1], 0.98), 0.1165, 20, False)
        with near(40): hose(W0, 'q_galv', [(c[0] + 0.118 * math.cos(TAU * i / 14), c[1] + 0.118 * math.sin(TAU * i / 14), 0.95 + 0.012 * (i % 2)) for i in range(15)], 0.005, 5)
    for (a, b) in (((cx, cy - 0.2), (cx + 0.5, cy - 0.2)), ((cx + 0.5, cy - 0.2), (cx + 0.5, cy + 0.8)), ((cx + 0.5, cy + 0.8), (cx, cy + 0.8))):
        for zz in (0.12, 0.9, 1.7): hose(W0, 'q_paint_y', [(a[0], a[1], zz), (b[0], b[1], zz)], 0.018, 8)
        hose(W0, 'q_paint_y', [(a[0], a[1], TOP), (a[0], a[1], 1.71)], 0.022, 8); L = math.hypot(b[0] - a[0], b[1] - a[1]); n = int(L / 0.1)
        with near(60): [hose(W0, 'q_paint_y', [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n, 0.12), (a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n, 1.7)], 0.005, 5) for k in range(1, n)]
    collide((cx, cy - 0.2, 0.0), (cx + 0.5, cy + 0.8, 1.7))
    h = Frame(cx + 0.30, 19.2, TOP, 0.0)                                        # the hand truck, tipped on the wall
    for s in (-1, 1): hose(h, 'q_paint_b', [(0.12, s * 0.17, 0.10), (-0.10, s * 0.17, 1.15), (-0.02, s * 0.17, 1.30)], 0.015, 9, 0.08); turned(h, 'q_tyre', (0.14, s * 0.24, 0.13), [(0.06, -0.03), (0.12, -0.04), (0.13, -0.02), (0.13, 0.02), (0.12, 0.04), (0.06, 0.03)], 20); h.cyl('q_paint_y', (0.14, s * 0.24 - 0.02, 0.13), (0.14, s * 0.24 + 0.02, 0.13), 0.065, 14)
    for zz, xx in ((0.35, 0.068), (0.65, 0.005), (0.95, -0.058)): hose(h, 'q_paint_b', [(xx, -0.17, zz), (xx, 0.17, zz)], 0.011, 7)
    h.cyl('q_steel', (0.14, -0.22, 0.13), (0.14, 0.22, 0.13), 0.012, 8); cbox(h, 'q_steel', (0.12, -0.20, 0.012), (0.34, 0.20, 0.022), 0.003); cbox(h, 'q_steel', (0.115, -0.20, 0.012), (0.125, 0.20, 0.20), 0.002)


# ------------------------------------------------------------------ the office's rooms
def pot_plant(x, y, z, h=1.1, seed=2):
    R = random.Random(seed)
    turned(W0, 'q_paint_w', (x, y, z), [(0.0, 0.0), (0.15, 0.0), (0.20, 0.34), (0.215, 0.35), (0.215, 0.38), (0.19, 0.38), (0.185, 0.33)], 22, 'z'); turned(W0, 'q_spoil', (x, y, z), [(0.186, 0.335), (0.0, 0.345)], 16, 'z')
    for k in range(15):                                 # broad arching leaves on their stalks
        a = TAU * k / 15 * 2.4 + R.uniform(-0.2, 0.2); L = h * R.uniform(0.55, 1.0); lean = R.uniform(0.18, 0.42); d = Vector((math.cos(a), math.sin(a), 0)); s = Vector((-d.y, d.x, 0)); base = Vector((x, y, z + 0.34))
        P = lambda t: base + d * (lean * t * t * 1.05) + Vector((0, 0, L * (t - 0.38 * t * t * t)))
        hose(W0, 'w_leaf', [P(0.0), P(0.25), P(0.5)], 0.006, 5); n = 7; W = lambda t: 0.075 * math.sin(math.pi * min(1.0, max(0.0, (t - 0.42) / 0.58)) ** 0.75) + 0.001
        for i in range(n):
            t0, t1 = 0.42 + 0.58 * i / n, 0.42 + 0.58 * (i + 1) / n; T = (P(t1) - P(t0)).normalized(); up = s.cross(T) if s.cross(T).z > 0 else T.cross(s)
            for sg in (-1, 1):
                q = [P(t0), P(t0) + s * (sg * W(t0)) + up * 0.35 * W(t0), P(t1) + s * (sg * W(t1)) + up * 0.35 * W(t1), P(t1)]; nn = (up - s * (sg * 0.35)).normalized()
                pquad(W0, 'w_leaf', *q, [nn] * 4); pquad(W0, 'w_leaf', *q, [-nn] * 4)


def reception(cx0, cx1, cy, mx):
    """The counter, clad in boards with a lit-edge top, and what lies on it; hooks with the gang's jackets; the cooler."""
    for k in range(20): a = cx0 + (cx1 - cx0) * k / 20; cbox(W0, 'q_wood', (a + 0.003, cy - 0.012, FL + 0.10), (a + (cx1 - cx0) / 20 - 0.003, cy + 0.012, FL + 1.08), 0.004)
    cbox(W0, 'q_cabin_d', (cx0 + 0.01, cy + 0.012, FL), (cx1 - 0.01, cy + 0.08, FL + 1.08), 0.004); cbox(W0, 'w_enamel', (cx0 - 0.04, cy - 0.14, FL + 1.08), (cx1 + 0.04, cy + 0.24, FL + 1.12), 0.008); cbox(W0, 'q_wood', (cx0, cy + 0.08, FL + 0.722), (cx1, cy + 0.72, FL + 0.75), 0.005)
    for u in (cx0, cx1 - 0.04, 0.5 * (cx0 + cx1)): cbox(W0, 'q_cabin_d', (u, cy + 0.08, FL), (u + 0.04, cy + 0.70, FL + 0.722), 0.004)
    collide((cx0 - 0.03, cy - 0.12, FL), (cx1 + 0.03, cy + 0.72, FL + 1.12)); z = FL + 0.75; zt = FL + 1.12
    with near(50):
        monitor(Frame(-27.4, cy + 0.36, 0, math.pi), 0, 0, z); cbox(W0, 'q_paint_k', (-27.62, cy + 0.50, z), (-27.18, cy + 0.63, z + 0.018), 0.006); cbox(W0, 'q_black', (-27.06, cy + 0.50, z), (-27.0, cy + 0.60, z + 0.024), 0.01)
        cbox(W0, 'q_paint_b', (-26.62, cy - 0.08, zt), (-26.18, cy + 0.17, zt + 0.006), 0.002); [prism(Frame(-26.4, cy + 0.045, zt, 0), 'q_paint_w', [(0, 0.008), (s * 0.02, 0.022), (s * 0.12, 0.016), (s * 0.205, 0.006), (s * 0.205, 0.004), (0, 0.004)], -0.115, 0.115, 0.0) for s in (-1, 1)]
        turned(W0, 'q_chrome', (-25.5, cy + 0.05, zt), [(0.045, 0.0), (0.045, 0.006), (0.040, 0.012), (0.034, 0.034), (0.015, 0.046), (0.006, 0.048), (0.006, 0.058), (0.0, 0.060)], 20, 'z')
        cbox(W0, 'q_paint_k', (-29.25, cy + 0.22, z), (-28.65, cy + 0.42, z + 0.05), 0.01)
        for k in range(5): u = -29.17 + 0.115 * k; cbox(W0, 'q_paint_y' if k % 2 else 'q_paint_k', (u, cy + 0.28, z + 0.03), (u + 0.062, cy + 0.32, z + 0.17), 0.008); W0.cyl('q_black', (u + 0.012, cy + 0.30, z + 0.17), (u + 0.012, cy + 0.30, z + 0.27), 0.006, 7); box('q_lamp_g', (u + 0.04, cy + 0.32, z + 0.14), (u + 0.05, cy + 0.321, z + 0.15)); [box('q_black', (u + 0.012, cy + 0.32, z + 0.06 + 0.012 * j), (u + 0.05, cy + 0.321, z + 0.066 + 0.012 * j)) for j in range(5)]
        # a printer, a leaflet stand, a pen on its chain, a spare helmet for visitors
        cbox(W0, 'w_enamel', (-25.45, cy + 0.20, z), (-24.95, cy + 0.62, z + 0.26), 0.02); cbox(W0, 'q_paint_k', (-25.41, cy + 0.60, z + 0.08), (-24.99, cy + 0.66, z + 0.12), 0.006); box('q_paint_w', (-25.33, cy + 0.50, z + 0.121), (-25.10, cy + 0.72, z + 0.125)); prism(Frame(-25.2, cy + 0.25, z, 0), 'q_paint_w', [(-0.11, 0.25), (0.11, 0.25), (0.11, 0.42), (-0.11, 0.42)], -0.012, -0.004, 0.0)
        for k in range(3): prism(Frame(-28.35 + 0.13 * k, cy + 0.06, zt, 0.5 * math.pi), ('q_paint_b', 'q_paint_y', 'q_paint_g')[k], [(-0.03, 0.0), (0.03, 0.0), (0.055, 0.20), (0.045, 0.20)], -0.05, 0.05, 0.001)
        for k in range(3): helmet(Frame(-24.95 + 0.0 * k, cy + 0.04, zt + 0.045 * k, -1.5), 0, 0, 0, 'q_paint_w')
        # the hooks on the south wall: a rail, three jackets, a helmet over each
        wy = OY0 + WT; f = Frame(-30.0, wy, 0.0, math.pi)
        cbox(f, 'q_wood', (-0.05, -0.025, FL + 1.62), (1.62, 0.0, FL + 1.72), 0.006)
        for k in range(3): jacket(f, 0.45 + 0.52 * k, -0.02, FL + 1.62, k + 1)
        # the water cooler by the partition
        wx, wy = -23.86, 19.55; cbox(W0, 'w_enamel', (wx - 0.16, wy - 0.17, FL), (wx + 0.16, wy + 0.17, FL + 0.98), 0.025); cbox(W0, 'q_paint_k', (wx - 0.12, wy - 0.176, FL + 0.62), (wx + 0.12, wy - 0.165, FL + 0.86), 0.01); [W0.cyl(('q_paint_r', 'q_paint_b')[k], (wx - 0.05 + 0.1 * k, wy - 0.21, FL + 0.80), (wx - 0.05 + 0.1 * k, wy - 0.17, FL + 0.80), 0.012, 8) for k in range(2)]
        turned(W0, 'w_water', (wx, wy, FL + 0.98), [(0.05, 0.0), (0.06, 0.04), (0.135, 0.08), (0.135, 0.18), (0.128, 0.19), (0.135, 0.20), (0.135, 0.34), (0.10, 0.38), (0.0, 0.385)], 22, 'z')
    collide((-24.05, 19.35, FL), (-23.68, 19.75, FL + 1.3)); pot_plant(-31.4, 15.0, FL, 1.15)


def mess():
    """The mess corner: fitted units with shaker doors, a sink, tap, kettle, microwave, mugs, wall cupboards, the fridge,
    a round table."""
    kx0, kx1, ky = -23.3, -20.6, OY0 + WT; z = FL + 0.92
    cbox(W0, 'q_paint_k', (kx0, ky, FL), (kx1, ky + 0.52, FL + 0.1), 0.004); cbox(W0, 'w_enamel', (kx0, ky, FL + 0.1), (kx1, ky + 0.57, FL + 0.88), 0.004)
    # the top, with the sink's cut-out left open
    for (a, b, c, d) in ((kx0 - 0.01, ky, -22.52, ky + 0.62), (-21.98, ky, kx1 + 0.01, ky + 0.62), (-22.52, ky, -21.98, ky + 0.12), (-22.52, ky + 0.50, -21.98, ky + 0.62)): cbox(W0, 'q_wood', (a, b, FL + 0.88), (c, d, z), 0.004)
    for (lo, hi) in (((-22.53, ky + 0.11, z - 0.17), (-21.97, ky + 0.12, z + 0.004)), ((-22.53, ky + 0.50, z - 0.17), (-21.97, ky + 0.51, z + 0.004)), ((-22.53, ky + 0.11, z - 0.17), (-22.52, ky + 0.51, z + 0.004)), ((-21.98, ky + 0.11, z - 0.17), (-21.97, ky + 0.51, z + 0.004)), ((-22.52, ky + 0.12, z - 0.17), (-21.98, ky + 0.50, z - 0.165))): box('q_galv', lo, hi)
    hose(W0, 'q_chrome', [(-22.25, ky + 0.06, z), (-22.25, ky + 0.06, z + 0.26), (-22.25, ky + 0.24, z + 0.26), (-22.25, ky + 0.24, z + 0.20)], 0.011, 10, 0.06); [W0.cyl('q_chrome', (-22.25 + s * 0.09, ky + 0.06, z), (-22.25 + s * 0.09, ky + 0.06, z + 0.06), 0.013, 10) for s in (-1, 1)]
    collide((kx0, ky, FL), (kx1, ky + 0.62, FL + 0.92))
    with near(50):
        def front(u, w, za, zb, y): cbox(W0, 'q_paint_b', (u, y, za), (u + w, y + 0.012, zb), 0.002); [cbox(W0, 'q_paint_b', a, b, 0.003) for a, b in (((u, y + 0.01, za), (u + 0.06, y + 0.024, zb)), ((u + w - 0.06, y + 0.01, za), (u + w, y + 0.024, zb)), ((u + 0.05, y + 0.01, za), (u + w - 0.05, y + 0.024, za + 0.06)), ((u + 0.05, y + 0.01, zb - 0.06), (u + w - 0.05, y + 0.024, zb)))]
        def grip(u, zz, y): hose(W0, 'q_chrome', [(u, y, zz), (u, y + 0.03, zz), (u + 0.13, y + 0.03, zz), (u + 0.13, y, zz)], 0.005, 6, 0.01)
        for k in range(4): u = kx0 + 0.675 * k; front(u + 0.004, 0.667, FL + 0.115, FL + 0.70, ky + 0.57); front(u + 0.004, 0.667, FL + 0.71, FL + 0.872, ky + 0.57); grip(u + 0.27, FL + 0.79, ky + 0.594); grip(u + 0.27, FL + 0.655, ky + 0.594)
        cbox(W0, 'w_enamel', (kx0, ky, FL + 1.50), (-22.63, ky + 0.31, FL + 2.15), 0.004); front(kx0 + 0.004, 0.66, FL + 1.505, FL + 2.145, ky + 0.31) if False else None
        # tiles behind, the kettle, the microwave, mugs on hooks, a roll of paper, washing-up
        for i in range(18):
            for j in range(3): cbox(W0, 'q_paint_w', (kx0 + 0.15 * i + 0.002, ky, z + 0.002 + 0.10 * j), (kx0 + 0.15 * (i + 1) - 0.002, ky + 0.008, z + 0.098 + 0.10 * j), 0.002)
        turned(W0, 'q_chrome', (-23.0, ky + 0.30, z), [(0.0, 0.0), (0.082, 0.0), (0.085, 0.02), (0.080, 0.12), (0.062, 0.19), (0.045, 0.205), (0.012, 0.21), (0.012, 0.225), (0.0, 0.228)], 20, 'z', 0.5); hose(W0, 'q_black', [(-23.075, ky + 0.30, z + 0.17), (-23.15, ky + 0.30, z + 0.17), (-23.15, ky + 0.30, z + 0.05), (-23.085, ky + 0.30, z + 0.05)], 0.011, 8, 0.03); prism(Frame(-22.94, ky + 0.30, z, 0), 'q_chrome', [(0.0, 0.12), (0.065, 0.175), (0.05, 0.18), (0.0, 0.165)], -0.014, 0.014, 0.003)
        cbox(W0, 'q_paint_k', (-21.52, ky + 0.08, z + 0.01), (-20.98, ky + 0.44, z + 0.31), 0.012); cbox(W0, 'q_black', (-21.50, ky + 0.44, z + 0.025), (-21.15, ky + 0.455, z + 0.295), 0.004); box('q_glass', (-21.46, ky + 0.455, z + 0.06), (-21.20, ky + 0.457, z + 0.26)); hose(W0, 'q_chrome', [(-21.165, ky + 0.455, z + 0.06), (-21.165, ky + 0.485, z + 0.06), (-21.165, ky + 0.485, z + 0.26), (-21.165, ky + 0.455, z + 0.26)], 0.006, 6, 0.01); box('q_lamp_g', (-21.10, ky + 0.44, z + 0.25), (-21.02, ky + 0.442, z + 0.28))
        for i in range(3):
            for j in range(3): W0.cyl('q_cabin_d', (-21.09 + 0.03 * i, ky + 0.44, z + 0.10 + 0.035 * j), (-21.09 + 0.03 * i, ky + 0.443, z + 0.10 + 0.035 * j), 0.010, 8)
        for k in range(4): mug(W0, -21.80 + 0.0 * k + 0.09 * (k % 2), ky + 0.16 + 0.10 * k, z, ('q_paint_r', 'q_paint_w', 'q_paint_y', 'q_paint_b')[k])
        turned(W0, 'q_paint_g', (-22.45, ky + 0.06, z), [(0.0, 0.0), (0.028, 0.0), (0.030, 0.13), (0.012, 0.16), (0.012, 0.18), (0.0, 0.18)], 12, 'z'); turned(W0, 'q_paint_w', (-20.78, ky + 0.2, z), [(0.02, 0.0), (0.055, 0.0), (0.055, 0.23), (0.02, 0.23)], 16, 'z')
    # the fridge
    cbox(W0, 'q_paint_w', (-20.84, 14.75, FL + 0.03), (-20.27, 15.38, FL + 1.75), 0.02); [cbox(W0, 'q_paint_w', (-20.885, 14.755, a), (-20.838, 15.375, b), 0.012) for a, b in ((FL + 0.06, FL + 1.12), (FL + 1.135, FL + 1.74))]; collide((-20.85, 14.75, FL), (-20.25, 15.4, FL + 1.75))
    with near(50):
        [hose(W0, 'q_chrome', [(-20.885, 14.83, a), (-20.925, 14.83, a), (-20.925, 14.83, b), (-20.885, 14.83, b)], 0.008, 7, 0.015) for a, b in ((FL + 0.75, FL + 1.05), (FL + 1.20, FL + 1.45))]
        for k, (y, zz, g) in enumerate(((15.0, 1.45, 'q_paint_y'), (15.18, 1.38, 'q_paint_w'), (15.05, 0.9, 'q_paint_b'))): box(g, (-20.888, y, FL + zz), (-20.885, y + 0.11, FL + zz + 0.12)); W0.cyl('q_paint_r', (-20.895, y + 0.055, FL + zz + 0.11), (-20.885, y + 0.055, FL + zz + 0.11), 0.012, 10)
    tx, ty = -22.35, 14.45
    turned(W0, 'q_wood', (tx, ty, FL), [(0.0, 0.722), (0.42, 0.722), (0.45, 0.728), (0.455, 0.738), (0.45, 0.75), (0.0, 0.75)], 36, 'z', 0.9); turned(W0, 'q_cabin_d', (tx, ty, FL), [(0.30, 0.0), (0.30, 0.012), (0.10, 0.03), (0.035, 0.07), (0.032, 0.66), (0.12, 0.722)], 24, 'z', 0.4); collide((tx - 0.45, ty - 0.45, FL), (tx + 0.45, ty + 0.45, FL + 0.75))
    plain_chair(tx - 0.8, ty, 0.5 * math.pi); plain_chair(tx, ty + 0.72, math.pi)
    with near(45):
        mug(W0, tx - 0.18, ty + 0.10, FL + 0.75); mug(W0, tx + 0.05, ty + 0.24, FL + 0.75, 'q_paint_r'); [cbox(W0, 'q_paint_w', (tx + 0.02 + 0.006 * k, ty - 0.27, FL + 0.75 + 0.002 * k), (tx + 0.31 + 0.006 * k, ty - 0.05, FL + 0.752 + 0.002 * k), 0.0) for k in range(3)]
        for k in range(5): box('q_paint_k', (tx + 0.05, ty - 0.25 + 0.035 * k, FL + 0.7565), (tx + (0.17 if k else 0.29), ty - 0.235 + 0.035 * k, FL + 0.757))
        turned(W0, 'q_paint_w', (tx - 0.05, ty - 0.12, FL + 0.75), [(0.0, 0.006), (0.05, 0.006), (0.09, 0.018), (0.092, 0.014), (0.055, 0.0), (0.0, 0.0)] if False else [(0.0, 0.0), (0.05, 0.0), (0.092, 0.016), (0.090, 0.019), (0.05, 0.006), (0.0, 0.006)], 24, 'z')
    # the pin board over the table: a cork field in its frame, notices pinned at odd angles
    cbox(W0, 'q_wood', (-23.32, 15.40, FL + 1.28), (-21.58, 15.45, FL + 2.02), 0.006); box('w_card', (-23.27, 15.397, FL + 1.33), (-21.63, 15.40, FL + 1.97)); R = random.Random(6)
    with near(45):
        for k in range(8):
            c = Vector((-23.12 + 0.19 * k, 15.395, FL + 1.65 + R.uniform(-0.14, 0.14))); a = R.uniform(-0.12, 0.12); w, h = R.choice(((0.075, 0.105), (0.105, 0.075), (0.05, 0.05))); q = [c + Vector((sx * w * math.cos(a) - sz * h * math.sin(a), 0, sx * w * math.sin(a) + sz * h * math.cos(a))) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            pquad(W0, ('q_paint_w', 'q_paint_w', 'q_paint_y')[k % 3], *q, [(0, -1, 0)] * 4); ball('q_paint_r', c + Vector((0, -0.006, h * 0.85)), 0.007, 1, 1, 6, 4); [box('q_paint_k', (c.x - w * 0.7, 15.3935, c.z + h * 0.5 - 0.022 * j), (c.x + w * (0.6 - 0.2 * (j % 2)), 15.3942, c.z + h * 0.5 - 0.022 * j + 0.006)) for j in range(4) if h > 0.06 and abs(a) < 0.07]


def washroom(x1):
    """The WC's fittings: the pan with its seat and cistern, the basin on its pedestal, tap, mirror, dryer."""
    c = (-19.1, 14.95, FL)
    turned(W0, 'q_paint_w', c, [(0.12, 0.0), (0.125, 0.02), (0.095, 0.10), (0.11, 0.24), (0.175, 0.36), (0.185, 0.395), (0.17, 0.40), (0.14, 0.36), (0.06, 0.22), (0.0, 0.20)], 26, 'z', 0.4); turned(W0, 'q_paint_k', c, [(0.13, 0.400), (0.19, 0.402), (0.192, 0.418), (0.13, 0.418), (0.13, 0.400)], 26, 'z')
    prism(Frame(-19.1, 15.12, FL, -0.5 * math.pi), 'q_paint_k', [(0.0, 0.42), (0.03, 0.42), (-0.02, 0.80), (-0.05, 0.80)], -0.18, 0.18, 0.01); cbox(W0, 'q_paint_w', (-19.32, 15.16, FL + 0.42), (-18.88, 15.33, FL + 0.82), 0.02); cbox(W0, 'q_paint_w', (-19.335, 15.145, FL + 0.815), (-18.865, 15.345, FL + 0.845), 0.008); W0.cyl('q_chrome', (-19.1, 15.24, FL + 0.845), (-19.1, 15.24, FL + 0.852), 0.025, 14); collide((-19.35, 14.7, FL), (-18.85, 15.31, FL + 0.82))
    bx, by = x1 - WT - 0.24, 13.07
    turned(W0, 'q_paint_w', (bx, by, FL), [(0.10, 0.0), (0.10, 0.02), (0.065, 0.08), (0.065, 0.62), (0.13, 0.74), (0.235, 0.82), (0.245, 0.875), (0.225, 0.88), (0.19, 0.83), (0.05, 0.77), (0.0, 0.765)], 26, 'z', 0.4); hose(W0, 'q_chrome', [(bx + 0.18, by, FL + 0.87), (bx + 0.18, by, FL + 1.00), (bx + 0.04, by, FL + 1.00), (bx + 0.04, by, FL + 0.97)], 0.011, 9, 0.03)
    w = x1 - WT; cbox(W0, 'q_galv', (w - 0.02, 12.80, FL + 1.18), (w, 13.35, FL + 1.85), 0.005); box('q_chrome', (w - 0.0215, 12.82, FL + 1.20), (w - 0.02, 13.33, FL + 1.83)); cbox(W0, 'q_paint_w', (w - 0.14, 13.62, FL + 1.08), (w, 13.90, FL + 1.38), 0.03); W0.cyl('q_paint_k', (w - 0.08, 13.76, FL + 1.06), (w - 0.08, 13.76, FL + 1.08), 0.03, 12)
    turned(W0, 'q_galv', (-19.85, 15.2, FL), [(0.0, 0.0), (0.10, 0.0), (0.12, 0.28), (0.11, 0.28), (0.09, 0.02), (0.0, 0.02)], 16, 'z'); W0.cyl('q_paint_w', (-19.44, 15.36, FL + 0.70), (-19.56, 15.36, FL + 0.70), 0.05, 16)


def filing():
    for k in range(3):
        u = -20.2 + 0.5 * k; cbox(W0, 'q_cabin_d', (u + 0.004, 15.55, FL), (u + 0.476, 16.14, FL + 1.32), 0.008)
        for j in range(4):
            z = FL + 0.05 + 0.315 * j; cbox(W0, 'w_enamel', (u + 0.018, 16.13, z), (u + 0.462, 16.162, z + 0.30), 0.006)
            with near(40): hose(W0, 'q_chrome', [(u + 0.17, 16.16, z + 0.20), (u + 0.17, 16.19, z + 0.20), (u + 0.31, 16.19, z + 0.20), (u + 0.31, 16.16, z + 0.20)], 0.006, 6, 0.01); box('q_paint_w', (u + 0.19, 16.162, z + 0.235), (u + 0.29, 16.1635, z + 0.27)); W0.cyl('q_chrome', (u + 0.42, 16.16, z + 0.26), (u + 0.42, 16.166, z + 0.26), 0.008, 8)
    collide((-20.2, 15.55, FL), (-18.7, 16.17, FL + 1.32))
    with near(40): pot_plant(-19.0, 15.85, FL + 1.32, 0.45, 5) if False else None; carton(W0, -20.1, 15.62, -19.75, 16.0, FL + 1.32, 0.24)
    pot_plant(-18.5, 19.5, FL, 1.0, 9)


def wall_things(px, y0):
    """The extinguisher by the door, the station clock, the visitors' chairs' table."""
    c = (-26.0, y0 + WT + 0.10, FL + 0.12)
    turned(W0, 'q_paint_r', c, [(0.0, 0.0), (0.074, 0.006), (0.080, 0.02), (0.080, 0.40), (0.066, 0.45), (0.025, 0.475), (0.025, 0.50), (0.0, 0.50)], 20, 'z', 0.5); W0.cyl('q_paint_w', (c[0], c[1], c[2] + 0.18), (c[0], c[1], c[2] + 0.34), 0.0812, 20, False)
    with near(40):
        cbox(W0, 'q_paint_k', (c[0] - 0.018, c[1] - 0.03, c[2] + 0.50), (c[0] + 0.018, c[1] + 0.10, c[2] + 0.53), 0.004); hose(W0, 'q_black', [(c[0] + 0.02, c[1], c[2] + 0.50), (c[0] + 0.10, c[1], c[2] + 0.46), (c[0] + 0.095, c[1], c[2] + 0.15)], 0.010, 8, 0.05); W0.cyl('q_black', (c[0] + 0.095, c[1], c[2] + 0.15), (c[0] + 0.095, c[1], c[2] + 0.05), 0.012, 10, True, 0.022)
    turned(W0, 'q_paint_k', (px, 15.95, FL + 2.2), [(0.150, -0.03), (0.165, -0.035), (0.170, -0.02), (0.170, 0.0)], 28, 'x'); W0.cyl('q_paint_w', (px - 0.029, 15.95, FL + 2.2), (px - 0.028, 15.95, FL + 2.2), 0.155, 28)
    with near(35):
        for k in range(12): a = TAU * k / 12; r0 = 0.115 if k % 3 == 0 else 0.128; W0.beam('q_paint_k', (px - 0.0295, 15.95 + r0 * math.sin(a), FL + 2.2 + r0 * math.cos(a)), (px - 0.0295, 15.95 + 0.143 * math.sin(a), FL + 2.2 + 0.143 * math.cos(a)), 0.002, 0.008)
        for a, r in ((-0.9, 0.08), (0.7, 0.12)): W0.beam('q_paint_k', (px - 0.031, 15.95, FL + 2.2), (px - 0.031, 15.95 + r * math.sin(a), FL + 2.2 + r * math.cos(a)), 0.002, 0.009)


def work_lights():
    """Tube fittings hung over the bench and along the rack: the workshop is lit by day too."""
    for (x, y, l, along) in ((14.9, 23.2, 1.5, 'x'), (15.7, 19.7, 1.5, 'y')):
        d = (l * 0.5, 0.09) if along == 'x' else (0.09, l * 0.5); z = 3.55
        cbox(W0, 'w_enamel', (x - d[0], y - d[1], z), (x + d[0], y + d[1], z + 0.07), 0.015); box('w_tube', (x - d[0] + 0.04, y - d[1] + 0.03, z - 0.012), (x + d[0] - 0.04, y + d[1] - 0.03, z + 0.001))
        for s in (-1, 1): p = (x + s * d[0] * 0.8, y) if along == 'x' else (x, y + s * d[1] * 0.8); hose(W0, 'q_steel', [(p[0], p[1], z + 0.07), (p[0], p[1], 5.2)], 0.005, 5)
        LIGHTS_IN.append((x, y, z - 0.35, 1.0))

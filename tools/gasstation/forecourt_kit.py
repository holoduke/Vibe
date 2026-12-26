# THE FORECOURT'S THINGS, made again (2026-12-22; the owner: "improve object quality of stuff at the fuelstation, way more
# richer. textures, polygons"): pumps, islands, canopy, bins, masts, pylon, air and vacuum posts, chargers, ice freezer, gas
# cage, newspaper boxes, benches, tables, parasols, skips, pallets, the worn ground.
#
# Run twice (exec), by make_gasstation.py with LAYER = 'main' and by make_station_detail.py with LAYER = 'fine'. Every function
# makes ONE thing for both: `if M` its body (gasstation.mesh, seen from 500 m), `if F` what one sees only close by
# (detail.mesh, drawn within 70 - 95 m of its zone). So the two cannot drift apart. Colliders are made in 'main' only and are
# the plain forerunners' own: the baked ways of the people hold (gasstation.col must not change).
#
# Shapes: the depot's helpers (tools/works/depot_detail.py: cbox chamfered box, prism, turned, hose, bolts). Printed things:
# cells of the sheet forecourt.png (make_forecourt_tex.ps1, forecourt_cells.txt) as material f_print. Paint: f_* (place.pkg,
# shaders/forecourt_finish.glsl).
import re as _re
M, F = LAYER == 'main', LAYER == 'fine'
_TW = os.path.join(HERE_KIT, '..', 'works')
def _cut(path, a, b):
    s = open(os.path.join(_TW, path)).read(); i = s.index(a); return s[i:s.index(b, i)]
_ns = {'Vector': Vector, 'math': math, 'random': random, 'os': os, 'TAU': TAU, 'KEY': {'near': 0}, 'tri': lambda *a: tri(*a), 'quad': quad, 'quad2': quad2, 'cyl': cyl, 'collide': collide}
exec(_cut('make_depot.py', 'def hexa', 'def collide'), _ns); exec(_cut('make_depot.py', 'def beam', '\n\n\n'), _ns)
exec(_cut('make_depot.py', 'class Frame', '\n\n\n'), _ns)
exec(_cut('depot_detail.py', 'from mathutils.geometry', '# ------------------------------------------------------------------ wheels and tracks'), _ns)
exec(_cut('depot_goods.py', 'def pillow', '\ndef mug'), _ns)
Frame, cbox, prism, turned, pipe, bolts, arc, pquad, ptri, coil, pillow, beam_ = (_ns[k] for k in ('Frame', 'cbox', 'prism', 'turned', 'hose', 'bolts', 'arc', 'pquad', 'ptri', 'coil', 'pillow', 'beam'))
_vt0 = _ns['_vt']; _ns['_vt'] = lambda fr, n: fr.vt(n) if hasattr(fr, 'vt') else _vt0(fr, n)

CELLS = {m[0]: tuple(int(v) for v in m[1:]) for m in _re.findall(r'^(\w+) (\d+) (\d+) (\d+) (\d+)$', open(os.path.join(HERE_KIT, 'forecourt_cells.txt')).read(), _re.M)}
UVQ = []
_plain_uv = planar_uv
def planar_uv(p, n): return UVQ.pop(0) if UVQ else _plain_uv(p, n)      # (tri() asks for its three corners in order)


class Lying:
    """A frame for prism() whose outline lies in (x, y) and is pushed out along z."""
    def __init__(self, fr): self.fr = fr
    def __call__(self, p): return self.fr((p[0], p[2], p[1]))
    def vt(self, n): return _vt0(self.fr, (n[0], n[2], n[1]))


def printed(fr, cell, bl, br, tr, tl, g='f_print', part=(0.0, 0.0, 1.0, 1.0)):
    """A cell of the sheet (or a part of it: u0, v0, u1, v1 from its top left) on a quad, corners as the reader sees them."""
    x, y, w, h = CELLS[cell]; e = 1.5
    U = [(x + e + (w - 2 * e) * part[0]) / 4096.0, (x + e + (w - 2 * e) * part[2]) / 4096.0]; V = [(y + e + (h - 2 * e) * part[1]) / 4096.0, (y + e + (h - 2 * e) * part[3]) / 4096.0]
    a, b, c, d = [fr(p) for p in (bl, br, tr, tl)]
    for P, Q in (((a, b, c), ((0, 1), (1, 1), (1, 0))), ((a, c, d), ((0, 1), (1, 0), (0, 0)))):
        UVQ[:] = [(U[q[0]], V[q[1]]) for q in Q]; tri(g, *P); UVQ.clear()


def px(fr, cell, x, y0, y1, z0, z1, s=1, g='f_print', part=(0, 0, 1, 1)):       # looks along s * x
    if s < 0: y0, y1 = y1, y0
    printed(fr, cell, (x, y0, z0), (x, y1, z0), (x, y1, z1), (x, y0, z1), g, part)


def py(fr, cell, y, x0, x1, z0, z1, s=-1, g='f_print', part=(0, 0, 1, 1)):       # looks along s * y
    if s > 0: x0, x1 = x1, x0
    printed(fr, cell, (x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1), g, part)


def spin(fr, g, x, y, prof, seg=20, sharp=0.75): turned(fr, g, (x, y, 0.0), prof, seg, 'z', sharp)      # (r, z) about an upright
def stadium(hx, hy, n=6):
    """An outline hx wide with round ends, hy its half length (along y)."""
    r = hx; return [(r * math.cos(math.pi * i / n), hy - r + r * math.sin(math.pi * i / n)) for i in range(n + 1)] + [(-r * math.cos(math.pi * i / n), -hy + r - r * math.sin(math.pi * i / n)) for i in range(n + 1)]
def rounded(hx, hy, r, n=4):
    out = []
    for (cx, cy, a0) in ((hx - r, hy - r, 0), (-hx + r, hy - r, 90), (-hx + r, -hy + r, 180), (hx - r, -hy + r, 270)): out += arc(cx, cy, r, a0, a0 + 90, n)
    return out
def slab(fr, g, outline, z0, z1, c=0.01): prism(Lying(fr), g, outline, z0, z1, c, 0.7)


# ------------------------------------------------------------------ small things
def bollard(x, y, z=ASPH, h=1.0, g=YELLOW):
    """A steel post filled with concrete: a flange with its bolts, two reflecting sleeves, a domed cap, scuffed at bumper height."""
    fr = Frame(x, y, z, 0.0); g = {YELLOW: 'f_yellow'}.get(g, g)
    if F and g == "g_metal": collide((x - 0.09, y - 0.09, z), (x + 0.09, y + 0.09, z + h))      # (the front walk's: made by the detail script alone)
    if M or g == "g_metal":
        spin(fr, g, 0, 0, [(0.085, 0.0), (0.085, h - 0.03), (0.078, h + 0.005), (0.055, h + 0.032), (0.0, h + 0.042)], 16)
        for a, b in ((0.60, 0.68), (0.76, 0.84)): spin(fr, 'f_white' if g == 'f_yellow' else 'f_yellow', 0, 0, [(0.0855, h * a), (0.0875, h * a), (0.0875, h * b), (0.0855, h * b)], 16)
    if F or g == 'g_metal':
        spin(fr, 'g_steel', 0, 0, [(0.15, 0.0), (0.15, 0.012), (0.10, 0.014), (0.092, 0.03), (0.086, 0.03)], 16)
        for k in range(4): a = TAU * (k + 0.5) / 4; fr.cyl('g_metal', (0.122 * math.cos(a), 0.122 * math.sin(a), 0.012), (0.122 * math.cos(a), 0.122 * math.sin(a), 0.03), 0.012, 6)
        fr.box('f_black', (-0.07, -0.090, 0.42 * h), (0.05, -0.084, 0.47 * h))
    if M: collide((x - 0.09, y - 0.09, z), (x + 0.09, y + 0.09, z + h))


def bin_(x, y, z=ASPH):
    """A litter bin: a slatted steel basket round a liner, a rolled rim, a hood on four posts with an ash tray, its label."""
    fr = Frame(x, y, z, 0.0)
    if M:
        spin(fr, 'f_black', 0, 0, [(0.0, 0.05), (0.215, 0.05), (0.225, 0.80), (0.20, 0.80), (0.19, 0.60), (0.0, 0.60)], 18)
        spin(fr, 'f_green', 0, 0, [(0.12, 1.02), (0.285, 1.02), (0.292, 1.035), (0.285, 1.05), (0.20, 1.10), (0.10, 1.125), (0.0, 1.13)], 22)
        for zz, r in ((0.05, 0.262), (0.42, 0.268), (0.81, 0.275)): spin(fr, 'f_green', 0, 0, [(r - 0.022, zz - 0.02), (r, zz - 0.02), (r + 0.004, zz), (r, zz + 0.02), (r - 0.022, zz + 0.02), (r - 0.022, zz - 0.02)], 22)
        for k in range(18):
            a = TAU * k / 18; c, s = math.cos(a), math.sin(a)
            fr.beam('f_green', (0.250 * c, 0.250 * s, 0.05), (0.258 * c, 0.258 * s, 0.81), 0.034, 0.010)
        collide((x - 0.28, y - 0.28, z), (x + 0.28, y + 0.28, z + 0.95))
    if F:
        for k in range(4): a = TAU * (k + 0.5) / 4; fr.cyl('g_brushed_u', (0.235 * math.cos(a), 0.235 * math.sin(a), 0.81), (0.235 * math.cos(a), 0.235 * math.sin(a), 1.03), 0.012, 8)
        spin(fr, 'g_brushed_c', 0, 0, [(0.0, 1.118), (0.055, 1.118), (0.075, 1.150), (0.085, 1.150), (0.085, 1.120)], 16)
        pillow(fr, 'g_white', (0.02, 0.0, 0.62), 0.34, 0.30, 0.16, 5, 6, 5)                       # what is in it
        cbox(fr, 'g_p_orange', (-0.10, -0.06, 0.76), (0.02, 0.05, 0.80), 0.008); spin(fr, 'g_p_red', 0.09, 0.06, [(0.0, 0.74), (0.030, 0.74), (0.036, 0.84), (0.0, 0.84)], 10)
        for s in (-1, 1): cbox(fr, 'f_white', (s * 0.262, -0.085, 0.48), (s * 0.278, 0.085, 0.65), 0.004); px(fr, 'rec3', s * 0.2795, -0.075, 0.075, 0.49, 0.64, s)


def tilted(x0, z0, x1, z1, s):
    """Points on a leaning face: t 0..1 up it, d metres out of it."""
    l = math.hypot(x1 - x0, z1 - z0); nx, nz = (z1 - z0) / l, -(x1 - x0) / l
    return lambda y, t, d=0.0: (s * (x0 + (x1 - x0) * t + nx * d), y, z0 + (z1 - z0) * t + nz * d)


def nozzle(fr, s, x, y, z, g):
    """A fuel nozzle hung in its boot on the face that looks along s * x: spout, splash guard, body, lever, guard, swivel."""
    P = lambda a, b, c: (s * (x + a), y + b, z + c)
    pipe(fr, 'g_brushed_u', [P(0.055, 0, 0.035), P(0.015, 0, 0.01), P(-0.02, 0, -0.08), P(-0.03, 0, -0.17)], 0.0115, 8, 0.03)
    a, b = Vector(P(0.05, 0, 0.032)), Vector(P(0.075, 0, 0.045))
    fr.cyl(g, a, b, 0.036, 14); fr.cyl('f_black', b, Vector(P(0.085, 0, 0.05)), 0.026, 12)
    body = [(0.08, 0.022), (0.20, 0.052), (0.212, 0.074), (0.205, 0.098), (0.15, 0.094), (0.08, 0.074)]
    prism(fr, g, [(s * (x + u), z + v) for u, v in body], y - 0.021, y + 0.021, 0.008)
    pipe(fr, 'f_black', [P(0.098, 0, 0.026), P(0.105, 0, -0.035), P(0.185, 0, -0.010), P(0.198, 0, 0.055)], 0.0055, 6, 0.03)      # the guard
    pipe(fr, 'g_metal', [P(0.11, 0, 0.030), P(0.15, 0, 0.004), P(0.19, 0, 0.012)], 0.005, 6, 0.02)                              # the lever
    fr.cyl('g_brushed_u', P(0.207, 0, 0.086), P(0.238, 0, 0.098), 0.017, 10); fr.cyl('f_black', P(0.236, 0, 0.097), P(0.262, 0, 0.104), 0.020, 10)
    for q in (0.10, 0.16): fr.cyl('g_metal', P(q, -0.024, 0.065), P(q, 0.024, 0.065), 0.006, 6)


NOZZ = ((-0.30, 'f_green', 'grade1'), (0.0, 'f_red', 'grade2'), (0.30, 'f_yellow', 'grade3'))
def dispenser(x, y, number):
    """A fuel dispenser on the island, its faces east and west. The body: a plinth, a lower cabinet with its printed doors
    between four brushed corner posts, a waist, a recessed nozzle bay, a head whose two faces lean back, a crown with a line
    of light. Close by: shaped nozzles in their boots, keys that stand out, louvres, hinges, stickers, hose swivels."""
    fr = Frame(x, y, ASPH + 0.16, 0.0)
    hd = {s: tilted(0.292, 1.50, 0.236, 2.03, s) for s in (-1, 1)}
    if M:
        slab(fr, 'g_steel', rounded(0.335, 0.565, 0.04), 0.0, 0.085, 0.012)
        cbox(fr, 'f_white', (-0.265, -0.485, 0.085), (0.265, 0.485, 0.965), 0.012)
        for sx in (-1, 1):
            for sy in (-1, 1): spin(fr, 'g_brushed_u', sx * 0.255, sy * 0.475, [(0.040, 0.085), (0.040, 1.48)], 12)
        slab(fr, 'g_steel', rounded(0.30, 0.52, 0.04), 0.955, 1.00, 0.008)
        cbox(fr, 'f_grey', (-0.165, -0.47, 1.0), (0.165, 0.47, 1.47), 0.006)
        for sy in (-1, 1): cbox(fr, 'f_white', (-0.27, sy * 0.455, 1.0), (0.27, sy * 0.50, 1.47), 0.008)
        prism(fr, 'f_white', [(-0.27, 1.455), (0.27, 1.455), (0.292, 1.50), (0.236, 2.03), (-0.236, 2.03), (-0.292, 1.50)], -0.51, 0.51, 0.018)
        fr.box('g_neon_w', (-0.255, -0.49, 2.03), (0.255, 0.49, 2.055))
        prism(fr, 'f_red', [(-0.28, 2.052), (0.28, 2.052), (0.318, 2.085)] + arc(0.258, 2.24, 0.06, 0, 90, 5) + arc(-0.258, 2.24, 0.06, 90, 180, 5) + [(-0.318, 2.085)], -0.545, 0.545, 0.025)
        for s in (-1, 1):
            px(fr, 'pump_door', s * 0.2665, -0.42, 0.42, 0.13, 0.93, s)
            T = hd[s]; o = [T(-s * 0.47, 0.05, 0.004), T(s * 0.47, 0.05, 0.004), T(s * 0.47, 0.95, 0.004), T(-s * 0.47, 0.95, 0.004)]
            printed(fr, 'pump_head', *o, g='f_printlit')
            px(fr, 'crown%d' % number, s * 0.3195, -0.095, 0.095, 2.09, 2.28, s)
            py(fr, 'crown%d' % number, s * 0.5465, -0.095, 0.095, 2.09, 2.28, s)
            py(fr, 'pump_steps' if s > 0 else 'pump_warn', s * 0.4865, -0.17, 0.17, 0.20, 0.88, s)
            for (ny, g, _) in NOZZ:                                     # the hoses: down in a loop, up to a swivel by the head
                pipe(fr, 'g_black', [(s * 0.43, ny, 1.255), (s * 0.50, ny + 0.01, 1.20), (s * 0.52, ny + 0.03, 0.80), (s * 0.44, ny + 0.06, 0.36), (s * 0.36, ny + 0.09, 0.30), (s * 0.325, ny + 0.10, 0.55), (s * 0.33, ny + 0.09, 1.10), (s * 0.31, ny + 0.08, 1.44)], 0.0145, 8, 0.11)
                fr.box(g, (s * 0.27, ny - 0.016, 1.19), (s * 0.36, ny + 0.016, 1.225))
        collide((x - 0.33, y - 0.56, ASPH + 0.16), (x + 0.33, y + 0.56, ASPH + 0.16 + 2.36))
    if F:
        for s in (-1, 1):
            T = hd[s]
            def bx(g, x0, x1, y0, y1, z0, z1, c=0.004): cbox(fr, g, (s * x0, y0, z0), (s * x1, y1, z1), c)
            bx('f_black', 0.266, 0.2705, -0.435, -0.425, 0.12, 0.94, 0.001); bx('f_black', 0.266, 0.2705, 0.425, 0.435, 0.12, 0.94, 0.001); bx('f_black', 0.266, 0.2705, -0.435, 0.435, 0.935, 0.942, 0.001)      # the doors' gaps
            fr.cyl('g_chrome', (s * 0.266, 0.36, 0.84), (s * 0.279, 0.36, 0.84), 0.016, 14); fr.box('f_black', (s * 0.279, 0.3575, 0.834), (s * 0.2795, 0.3625, 0.846))
            for zz in (0.24, 0.80): fr.cyl('g_metal', (s * 0.271, -0.44, zz - 0.035), (s * 0.271, -0.44, zz + 0.035), 0.007, 8)
            for k in range(7): prism(fr, 'g_brushed_u', [(s * 0.266, 0.155 + 0.018 * k), (s * 0.278, 0.150 + 0.018 * k), (s * 0.266, 0.166 + 0.018 * k)], 0.06, 0.38, 0.0)
            bolts(fr, 'g_metal', (s * 0.336, -0.5, 0.045), (s * 0.336, 0.5, 0.045), 5, (s, 0, 0), 0.009)
            # the head's bezel, its hood, a row of grade keys and the card block standing out of the print
            for t0, t1, y0, y1 in ((0.03, 0.05, -0.485, 0.485), (0.95, 0.985, -0.485, 0.485), (0.03, 0.985, -0.485, -0.47), (0.03, 0.985, 0.47, 0.485)):
                q = [T(y0, t0), T(y1, t0), T(y1, t1), T(y0, t1)]; w = [T(y0, t0, 0.012), T(y1, t0, 0.012), T(y1, t1, 0.012), T(y0, t1, 0.012)]
                nn = Vector(T(0, 0, 1)) - Vector(T(0, 0, 0)); pquad(fr, 'f_black', *w, [nn] * 4)
                for i in range(4): j = (i + 1) % 4; e = (Vector(q[i]) + Vector(q[j]) - Vector(T((y0 + y1) / 2, (t0 + t1) / 2)) * 2); pquad(fr, 'f_black', q[i], q[j], w[j], w[i], [e] * 4)
            prism(fr, 'f_black', [(s * 0.236, 2.0), (s * 0.31, 1.995), (s * 0.312, 2.005), (s * 0.236, 2.025)], -0.49, 0.49, 0.004)
            cbox(fr, 'f_grey', (s * 0.262, 0.0 if s > 0 else -0.19, 1.02), (s * 0.268, 0.19 if s > 0 else 0.0, 1.03), 0.001)
            # the waist: a hazard band; the bay: boots, the grades' plates, hose swivels with their breakaways
            px(fr, 'hazard', s * 0.3015, -0.48, 0.48, 0.960, 0.996, s)
            for (ny, g, cell) in NOZZ:
                prism(fr, 'g_steel', [(s * 0.165, 1.03), (s * 0.275, 1.05), (s * 0.290, 1.17), (s * 0.272, 1.17), (s * 0.260, 1.065), (s * 0.165, 1.045)], ny - 0.075, ny + 0.075, 0.004)
                for q in (-0.075, 0.069): fr.box('g_steel', (s * 0.166, ny + q, 1.035), (s * 0.272, ny + q + 0.006, 1.16))
                px(fr, cell, s * 0.1665, ny - 0.105, ny + 0.105, 1.345, 1.45, s)
                nozzle(fr, s, 0.195, ny, 1.19, g)
                fr.cyl('g_brushed_u', (s * 0.31, ny + 0.08, 1.42), (s * 0.31, ny + 0.08, 1.462), 0.022, 12); fr.cyl('g_metal', (s * 0.313, ny + 0.082, 1.36), (s * 0.31, ny + 0.08, 1.42), 0.019, 6)
                for zz in (0.62, 0.95): fr.cyl('g_metal', (s * 0.327, ny + 0.096, zz), (s * 0.328, ny + 0.095, zz + 0.018), 0.0165, 8)
            px(fr, 'seal', s * 0.267, 0.27, 0.35, 0.66, 0.74, s)
            fr.cyl('g_lamp', (s * 0.10, s * 0.547, 2.31), (s * 0.10, s * 0.556, 2.31), 0.012, 10)
        # the card terminal between the sides, on the north end: keys that stand out, a hood, a privacy shield
        cbox(fr, 'f_grey', (-0.13, 0.505, 1.50), (0.13, 0.545, 1.98), 0.010); py(fr, 'card', 0.5462, -0.115, 0.115, 1.62, 1.965, 1); py(fr, 'keypad', 0.5462, -0.05, 0.05, 1.515, 1.61, 1)
        for sx in (-1, 1): cbox(fr, 'f_black', (sx * 0.125, 0.53, 1.51), (sx * 0.135, 0.60, 1.95), 0.004)
        cbox(fr, 'f_black', (-0.135, 0.53, 1.965), (0.135, 0.62, 1.978), 0.004)


def bottle(fr, x, y, z, g, cell, w=0.105, d=0.065, h=0.235, out=1):
    """An oil bottle: a flat body with a shoulder, a handle's hole hinted by a grip, a screw cap, its label."""
    cbox(fr, g, (x - d / 2, y - w / 2, z), (x + d / 2, y + w / 2, z + h * 0.74), 0.010)
    prism(Frame(*fr((x, y, 0.0)), math.atan2(fr.s, fr.c) + 0.5 * math.pi), g, [(-w / 2 + 0.004, z + h * 0.73), (w / 2 - 0.004, z + h * 0.73), (w * 0.10, z + h * 0.90), (-w * 0.38, z + h * 0.90)], -d * 0.42, d * 0.42, 0.006)
    spin(fr, 'f_black', x, y - w * 0.14, [(0.017, z + h * 0.89), (0.019, z + h * 0.90), (0.019, z + h), (0.0, z + h)], 8)
    px(fr, cell, x + out * (d / 2 + 0.001), y - w * 0.42, y + w * 0.42, z + h * 0.06, z + h * 0.70, out)


def jug(fr, x, y, z, g='g_p_blue', s=1.0):
    """A five-litre can of screen wash with its handle."""
    cbox(fr, g, (x - 0.07 * s, y - 0.095 * s, z), (x + 0.07 * s, y + 0.095 * s, z + 0.21 * s), 0.016); cbox(fr, g, (x - 0.045 * s, y - 0.08 * s, z + 0.20 * s), (x + 0.045 * s, y + 0.0, z + 0.245 * s), 0.014)
    pipe(fr, g, [(x, y - 0.02 * s, z + 0.24 * s), (x, y + 0.02 * s, z + 0.285 * s), (x, y + 0.08 * s, z + 0.265 * s), (x, y + 0.085 * s, z + 0.205 * s)], 0.011 * s, 6, 0.02)
    spin(fr, 'f_white', x, y - 0.045 * s, [(0.022 * s, z + 0.243 * s), (0.022 * s, z + 0.275 * s), (0.0, z + 0.275 * s)], 10)
    for o in (-1, 1): px(fr, 'washer', x + o * 0.071 * s, y - 0.07 * s, y + 0.07 * s, z + 0.035 * s, z + 0.175 * s, o)


def extinguisher(fr, x, y, z, s=1):
    """A fire extinguisher on a bracket, its hose, gauge and pin."""
    spin(fr, 'f_red', x, y, [(0.0, z), (0.070, z), (0.078, z + 0.012), (0.078, z + 0.36), (0.066, z + 0.41), (0.030, z + 0.44), (0.022, z + 0.455)], 16)
    fr.cyl('g_brushed_u', (x, y, z + 0.45), (x, y, z + 0.49), 0.020, 10); cbox(fr, 'g_metal', (x - 0.012, y - 0.02, z + 0.49), (x + 0.012, y + 0.11, z + 0.502), 0.003); cbox(fr, 'g_metal', (x - 0.012, y - 0.02, z + 0.525), (x + 0.012, y + 0.11, z + 0.535), 0.003)
    pipe(fr, 'g_black', [(x, y - 0.02, z + 0.47), (x, y - 0.10, z + 0.46), (x, y - 0.112, z + 0.30), (x, y - 0.098, z + 0.10)], 0.010, 7, 0.04); fr.cyl('f_black', (x, y - 0.098, z + 0.12), (x, y - 0.096, z + 0.02), 0.013, 8, True, 0.022)


def island(x):
    """The pump island: a kerb of cast concrete with a steel nosing, two dispensers, the canopy's two clad columns behind crash
    hoops, and what stands between the pumps: bin, squeegee and towels, oil rack, screen wash, extinguishers, stops."""
    z = ASPH; y0, y1 = -5.6, 5.6; fr = Frame(x, 0.0, z, 0.0); T = z + 0.16; ft = Frame(x, 0.0, T, 0.0)
    if M:
        slab(fr, 'g_kerb', stadium(0.75, y1 + 0.75, 10), -0.30, 0.16, 0.018)
        slab(fr, 'f_yellow', stadium(0.762, y1 + 0.762, 10), 0.045, 0.125, 0.004)
        COL.append(((x - 0.75, y0, z - 0.3), (x + 0.75, y1, z + 0.16)))
    if F:
        for k in range(6): yy = -4.9 + 1.96 * k; ft.box('g_c_grey', (-0.745, yy, 0.0005), (0.745, yy + 0.010, 0.002))            # joints
        for (u, v, r) in ((0.42, -3.3, 0.10), (-0.40, 1.1, 0.07), (0.38, 3.2, 0.12)): spin(ft, 'g_steel', u, v, [(r, 0.0), (r, 0.006), (r * 0.82, 0.008), (0.0, 0.008)], 18)
    dispenser(x, -2.4, 1 if x < 12 else 3); dispenser(x, 2.4, 2 if x < 12 else 4)
    H = CAN_Z0 - T
    for yy in (-4.7, 4.7):
        s = 1.0 if yy < 0 else -1.0; fc = Frame(x, yy, T, 0.0)
        if M:
            slab(fc, 'f_white', rounded(0.215, 0.215, 0.06), 0.0, H, 0.004); slab(fc, 'f_red', rounded(0.228, 0.228, 0.065), 0.10, 1.04, 0.008)
            slab(fc, 'g_steel', rounded(0.30, 0.30, 0.03), 0.0, 0.03, 0.006); slab(fc, 'f_red', rounded(0.26, 0.26, 0.07), H - 0.30, H, 0.02)
            for h in (1.9, 3.1, 4.3): slab(fc, 'f_black', rounded(0.2165, 0.2165, 0.061), h, h + 0.010, 0.0)                         # the cladding's joints
            pipe(fc, 'f_white', [(-0.13, -s * 0.245, H), (-0.13, -s * 0.245, 0.16), (-0.13, -s * 0.33, 0.06)], 0.034, 10, 0.06)              # the roof's drain
            COL.append(((x - 0.22, yy - 0.22, T), (x + 0.22, yy + 0.22, CAN_Z0)))
            pipe(fc, 'f_yellow', [(-0.40, -s * 0.46, 0.0), (-0.40, -s * 0.46, 0.62), (0.40, -s * 0.46, 0.62), (0.40, -s * 0.46, 0.0)], 0.038, 12, 0.14)
        if F:
            bolts(fc, 'g_metal', (-0.26, 0.27, 0.03), (0.26, 0.27, 0.03), 3, (0, 0, 1), 0.016); bolts(fc, 'g_metal', (-0.26, -0.27, 0.03), (0.26, -0.27, 0.03), 3, (0, 0, 1), 0.016)
            for sx in (-1, 1):
                spin(fc, 'g_steel', sx * 0.40, -s * 0.46, [(0.085, 0.0), (0.085, 0.010), (0.045, 0.012), (0.045, 0.02)], 14)
                cbox(fc, 'f_black', (sx * 0.2145, -0.13, 1.40), (sx * 0.222, 0.13, 2.16), 0.002)
                px(fc, 'nosmoke', sx * 0.2228, -0.12, 0.12, 1.91, 2.15, sx); px(fc, 'pump_warn', sx * 0.2228, -0.12, 0.12, 1.41, 1.89, sx)
            for h in (0.6, 2.2, 3.6): cbox(fc, 'g_metal', (-0.175, -s * 0.215, h), (-0.085, -s * 0.284, h + 0.03), 0.004)
            # on the inner face: the extinguisher in its open cabinet, over it its sign; the emergency stop beside it
            cbox(fc, 'f_red', (-0.13, s * 0.215, 1.12), (0.13, s * 0.232, 1.76), 0.004)
            for q in (-0.13, 0.12): cbox(fc, 'f_red', (q, s * 0.23, 1.12), (q + 0.01, s * 0.40, 1.76), 0.002)
            cbox(fc, 'f_red', (-0.13, s * 0.23, 1.11), (0.13, s * 0.40, 1.125), 0.003); extinguisher(fc, 0.0, s * 0.315, 1.13)
            py(fc, 'ext', s * 0.219, -0.12, 0.12, 1.80, 2.04, s)
            cbox(fc, 'f_yellow', (0.232, -0.075, 1.12), (0.262, 0.075, 1.27), 0.006); px(fc, 'stop', 0.2625, -0.07, 0.07, 1.125, 1.265, 1)
            fc.cyl('g_steel', (0.262, 0.0, 1.176), (0.275, 0.0, 1.176), 0.030, 14); turned(fc, 'f_red', (0.275, 0.0, 1.176), [(0.026, 0.0), (0.030, 0.012), (0.026, 0.020), (0.0, 0.023)], 14, 'x')
            pipe(fc, 'g_metal', [(0.246, 0.0, 1.27), (0.232, 0.0, 1.36), (0.232, 0.0, H - 0.3)], 0.008, 6, 0.03)
    bin_(x, 0.0, T)
    if M: ft.box('g_c_navy', (-0.115, 0.46, 0.03), (0.115, 0.68, 0.30))
    if F:
        # squeegee: a caddy on a post with its bucket of blue water, a towel box over it, gloves
        cbox(ft, 'f_blue', (-0.13, 0.44, 0.02), (0.13, 0.70, 0.30), 0.018); ft.box('g_c_teal', (-0.105, 0.465, 0.30), (0.105, 0.675, 0.303)); py(ft, 'washer', 0.7012, -0.07, 0.07, 0.10, 0.24, 1)
        ft.cyl('g_brushed_u', (0.0, 0.78, 0.0), (0.0, 0.78, 1.42), 0.021, 12); spin(ft, 'g_steel', 0.0, 0.78, [(0.09, 0.0), (0.09, 0.012), (0.03, 0.02)], 16)
        pipe(ft, 'g_brushed_u', [(0.04, 0.55, 0.26), (0.075, 0.60, 0.72)], 0.0075, 8); prism(Frame(x + 0.078, 0.603, T, 0.4), 'f_black', [(-0.11, 0.72), (0.11, 0.72), (0.10, 0.75), (-0.10, 0.75)], -0.012, 0.012, 0.004); cbox(ft, 'g_p_yellow', (-0.03, 0.585, 0.75), (0.185, 0.62, 0.785), 0.008)
        cbox(ft, 'f_white', (-0.14, 0.72, 1.02), (0.14, 0.84, 1.30), 0.014); ft.box('f_black', (-0.10, 0.75, 1.016), (0.10, 0.80, 1.022))
        for k in range(3): ft.quad2('g_c_paper', (-0.09, 0.772 + 0.004 * k, 0.94 + 0.02 * k), (0.09, 0.772 + 0.004 * k, 0.95 + 0.012 * k), (0.09, 0.776, 1.02), (-0.09, 0.776, 1.02))
        cbox(ft, 'f_black', (-0.12, 0.73, 1.34), (0.12, 0.83, 1.42), 0.010); py(ft, 'select', 0.841, -0.10, 0.10, 1.12, 1.22, 1)
        # the oil rack: a wire stand of three shelves with shaped, labelled bottles, a printed header
        R = random.Random(int(x) * 7 + 1); ry = 3.75; fk = Frame(x, ry, T, 0.0)
        for sx in (-1, 1):
            for sy in (-1, 1): fk.cyl('g_metal', (sx * 0.24, sy * 0.24, 0.0), (sx * 0.24, sy * 0.24, 1.34), 0.009, 8); spin(fk, 'f_black', sx * 0.24, sy * 0.24, [(0.018, 0.0), (0.018, 0.02), (0.0, 0.02)], 8)
        for lv in range(3):
            zz = 0.13 + 0.41 * lv
            for q in range(7): fk.cyl('g_metal', (-0.24 + 0.08 * q, -0.24, zz), (-0.24 + 0.08 * q, 0.24, zz), 0.0035, 5, False)
            for sx in (-1, 1): fk.cyl('g_metal', (sx * 0.24, -0.24, zz), (sx * 0.24, 0.24, zz), 0.006, 6, False); fk.cyl('g_metal', (sx * 0.24, -0.24, zz + 0.09), (sx * 0.24, 0.24, zz + 0.09), 0.004, 5, False); fk.cyl('g_metal', (-0.24, sx * 0.24, zz), (0.24, sx * 0.24, zz), 0.006, 6, False)
            for sx in (-1, 1):
                for row in range(2):
                    for k in range(4):
                        if R.random() < 0.10 and row == 0: continue
                        n = 1 + (lv + (k // 2) + (1 if sx > 0 else 0)) % 4
                        bottle(fk, sx * (0.185 - 0.085 * row), -0.17 + 0.113 * k + R.uniform(-0.004, 0.004), zz + 0.005, ('g_c_navy', 'g_yellow', 'g_p_red', 'g_c_grey')[n - 1], 'oil%d' % n, out=sx)
        cbox(fk, 'f_yellow', (-0.02, -0.25, 1.32), (0.02, 0.25, 1.52), 0.006)
        for s in (-1, 1): px(fk, 'oil2', s * 0.0212, -0.235, 0.235, 1.33, 1.51, s, part=(0.0, 0.0, 1.0, 0.27))
        # screen wash by the case, two high; a sand bucket on its hook
        for k in range(6):
            for lv in range(2 if k < 4 else 1): jug(ft, -0.20 + 0.155 * (k % 3), -3.86 + 0.215 * (k // 3), 0.0 + 0.25 * lv, 'g_p_blue', 0.95)
        spin(ft, 'f_red', 0.40, -3.75, [(0.0, 0.0), (0.105, 0.0), (0.140, 0.27), (0.146, 0.28), (0.140, 0.285), (0.132, 0.27), (0.125, 0.22), (0.0, 0.235)], 18); pipe(ft, 'g_metal', [(0.40, -3.89, 0.27), (0.44, -3.87, 0.42), (0.44, -3.63, 0.42), (0.40, -3.61, 0.27)], 0.005, 6, 0.10)
        # the pump numbers' boxes under the canopy: a frame, a printed face, two rods
        for n, yy in ((1 if x < 12 else 3, -2.4), (2 if x < 12 else 4, 2.4)):
            fb = Frame(x, yy, 0.0, 0.0); cbox(fb, 'f_red', (-0.075, -0.36, 4.38), (0.075, 0.36, 5.08), 0.02)
            for s in (-1, 1): px(fb, 'crown%d' % n, s * 0.0765, -0.32, 0.32, 4.41, 5.05, s, 'f_printlit')
            for dy in (-0.26, 0.26): fb.cyl('g_brushed_u', (0, dy, 5.08), (0, dy, CAN_Z0), 0.012, 8, False)
    for (bx, by) in ((x - 0.55, y0 - 0.55), (x + 0.55, y0 - 0.55), (x - 0.55, y1 + 0.55), (x + 0.55, y1 + 0.55)): bollard(bx, by, z)


def canopy_dress():
    """What makes a roof of the canopy's slab: soffit panels with their joints, lamps in deep trims, the fascia's joints and
    rounded nosing, cameras, sprinklers, a loudspeaker, stains where the gutter leaks."""
    fr = Frame(0.0, 0.0, 0.0, 0.0); zs = CAN_Z0
    if M:
        k = 0
        while CAN_Y0 + 0.5 + 0.6 * k < CAN_Y1 - 0.3: yy = CAN_Y0 + 0.5 + 0.6 * k; fr.box('g_c_grey', (CAN_X0 + 0.26, yy, zs - 0.004), (CAN_X1 - 0.26, yy + 0.014, zs + 0.004)); k += 1
        for xx in (6.95, 11.0, 15.0, 19.05): fr.box('g_c_grey', (xx, CAN_Y0 + 0.26, zs - 0.005), (xx + 0.02, CAN_Y1 - 0.26, zs + 0.004))
        for sy in (CAN_Y0, CAN_Y1):
            s = -1 if sy < 0 else 1
            for q in range(1, 8): fr.box('g_c_grey', (CAN_X0 + 2.5 * q - 0.006, sy, CAN_Z0 - 0.04), (CAN_X0 + 2.5 * q + 0.006, sy + s * 0.0045, CAN_Z1))
        for sx in (CAN_X0, CAN_X1):
            s = -1 if sx < 10 else 1
            for q in range(1, 10): fr.box('g_c_grey', (sx, CAN_Y0 + 2.6 * q - 0.006, CAN_Z0 - 0.04), (sx + s * 0.0045, CAN_Y0 + 2.6 * q + 0.006, CAN_Z1))
        e = 0.05                                                                                   # the coping on top, folded
        for a, b in (((CAN_X0 - e, CAN_Y0 - e), (CAN_X1 + e, CAN_Y0 + 0.30)), ((CAN_X0 - e, CAN_Y1 - 0.30), (CAN_X1 + e, CAN_Y1 + e)), ((CAN_X0 - e, CAN_Y0 + 0.31), (CAN_X0 + 0.30, CAN_Y1 - 0.31)), ((CAN_X1 - 0.30, CAN_Y0 + 0.31), (CAN_X1 + e, CAN_Y1 - 0.31))):
            cbox(fr, 'f_white', (a[0], a[1], CAN_Z1 + 0.002), (b[0], b[1], CAN_Z1 + 0.05), 0.012)
    if F:
        for x in (5.5, 9.0, 13.0, 17.0, 20.5):
            for y in (-10.0, -5.0, 0.0, 5.0, 10.0):                                      # a trim of four mitred sides round each lamp, its lenses, a sensor
                f = Frame(x, y, zs, 0.0)
                for a in range(4):
                    ff = Frame(x, y, zs, a * 0.5 * math.pi); prism(ff, 'g_brushed_u', [(0.375, -0.004), (0.47, -0.006), (0.455, -0.040), (0.395, -0.052)], -0.44, 0.44, 0.0)
                for i in range(4):
                    for j in range(4): u, v = -0.27 + 0.18 * i, -0.27 + 0.18 * j; spin(f, 'g_lamp_can', u, v, [(0.062, -0.026), (0.055, -0.036), (0.030, -0.042), (0.0, -0.043)], 10)
        for (x, y) in ((CAN_X0 + 0.7, CAN_Y0 + 0.7), (CAN_X1 - 0.7, CAN_Y1 - 0.7), (CAN_X1 - 0.7, CAN_Y0 + 0.7), (CAN_X0 + 0.7, CAN_Y1 - 0.7)):       # cameras on arms, looking in
            f = Frame(x, y, zs, math.atan2(0.0 - y, 13.0 - x)); spin(f, 'f_white', 0, 0, [(0.07, 0.0), (0.07, -0.02), (0.02, -0.025), (0.02, -0.14), (0.0, -0.14)], 14)
            prism(f, 'f_white', [(-0.12, -0.15), (0.14, -0.21), (0.16, -0.13), (-0.10, -0.07)], -0.045, 0.045, 0.012); prism(f, 'f_white', [(-0.12, -0.075), (0.20, -0.145), (0.20, -0.135), (-0.12, -0.062)], -0.055, 0.055, 0.003)
            f.cyl('f_black', (0.145, 0, -0.17), (0.165, 0, -0.175), 0.034, 14)
        for x in (7.2, 13.0, 18.8):
            for y in (-7.5, 0.0, 7.5): f = Frame(x, y, zs, 0.0); spin(f, 'g_metal', 0, 0, [(0.045, 0.0), (0.045, -0.006), (0.012, -0.010), (0.012, -0.05), (0.03, -0.055), (0.03, -0.058), (0.0, -0.058)], 12)
        for y in (-6.2, 6.2): f = Frame(13.0, y, zs, 0.0); turned(f, 'f_white', (0, 0, -0.16), [(0.05, -0.12), (0.06, -0.02), (0.15, 0.12), (0.155, 0.13), (0.14, 0.12), (0.0, 0.0)], 18, 'x'); f.cyl('g_metal', (0, 0, 0), (0, 0, -0.10), 0.014, 8)
        fr2 = Frame(0, 0, 0, 0); py(fr2, 'clear', CAN_Y0 - 0.0245, 10.8, 13.3, CAN_Z0 - 0.30, CAN_Z0 - 0.12, -1)
        for (x, y) in ((8.86, -13.03), (17.14, -13.03)): pipe(fr2, 'g_metal', [(x, y, CAN_Z0 - 0.12), (x, y, CAN_Z0 + 0.10)], 0.006, 5)


# ------------------------------------------------------------------ the ground: what years of cars leave on it
def cover(x, y, r, g='g_steel', fill=False):
    """A cast cover in its frame: a raised grid of studs, two lifting holes; a tank fill has a coloured cap and a tag."""
    f = Frame(x, y, ASPH, 0.0)
    if M: spin(f, 'g_steel', 0, 0, [(r + 0.10, 0.0), (r + 0.095, 0.010), (r + 0.01, 0.014)], 28); spin(f, 'g_steel', 0, 0, [(r + 0.01, 0.014), (r - 0.012, 0.014), (r - 0.014, 0.010), (0.0, 0.010)], 28)
    if F:
        n = int(r / 0.075)
        for i in range(-n, n + 1):
            for j in range(-n, n + 1):
                u, v = 0.075 * i, 0.075 * j
                if math.hypot(u, v) < r - 0.06: o = 0.012 if (i + j) % 2 else 0.027; f.box('g_steel', (u - o, v - 0.039 + o, 0.010), (u + o, v + 0.039 - o, 0.016))
        if fill: spin(f, g, 0, 0, [(0.11, 0.012), (0.105, 0.026), (0.03, 0.030), (0.0, 0.030)], 18); f.box('g_steel', (-0.05, -0.008, 0.030), (0.05, 0.008, 0.038)); f.box(g, (r + 0.12, -0.06, 0.001), (r + 0.26, 0.06, 0.008))


def ground_dress():
    """The forecourt: concrete bays under the canopy with sealed joints and a channel drain round them, tank covers, cracks that were sealed, leaves in the kerb."""
    Z = ASPH; fr = Frame(0.0, 0.0, Z, 0.0); R = random.Random(71)
    X0, X1, Y0, Y1 = CAN_X0 + 0.4, CAN_X1 - 0.4, CAN_Y0 + 0.4, CAN_Y1 - 0.4
    if M:
        slab(fr, 'f_slab', [(X0, Y0), (X1, Y0), (X1, Y1), (X0, Y1)], -0.05, 0.012, 0.004)
        for (a, b) in (((X0 - 0.17, Y0 - 0.17), (X1 + 0.17, Y0 - 0.02)), ((X0 - 0.17, Y1 + 0.02), (X1 + 0.17, Y1 + 0.17)), ((X0 - 0.17, Y0 - 0.02), (X0 - 0.02, Y1 + 0.02)), ((X1 + 0.02, Y0 - 0.02), (X1 + 0.17, Y1 + 0.02))): fr.box('g_metal', (a[0], a[1], -0.05), (b[0], b[1], 0.010))
        nx, ny = 5, 6
        for i in range(1, nx): u = X0 + (X1 - X0) * i / nx; fr.box('g_black', (u - 0.008, Y0, 0.0), (u + 0.008, Y1, 0.0155))
        for j in range(1, ny): v = Y0 + (Y1 - Y0) * j / ny; fr.box('g_black', (X0, v - 0.008, 0.0), (X1, v + 0.008, 0.0160))
    for (x, y, g) in ((6.5, -22.0, 'f_yellow'), (13.0, 22.5, 'f_green'), (20.0, -24.0, 'f_red'), (2.0, 27.0, 'f_grey')): cover(x, y, 0.42, g, g != 'f_grey')
    if F:
        for (a, b, ax) in (((X0 - 0.15, Y0 - 0.15), (X1 + 0.15, Y0 - 0.04), 0), ((X0 - 0.15, Y1 + 0.04), (X1 + 0.15, Y1 + 0.15), 0), ((X0 - 0.15, Y0), (X0 - 0.04, Y1), 1), ((X1 + 0.04, Y0), (X1 + 0.15, Y1), 1)):      # the channel's slots
            L = b[ax] - a[ax]; n = int(L / 0.10)
            for k in range(n):
                q = a[ax] + (k + 0.35) * L / n
                if ax == 0: quad('g_black', (q, a[1], Z + 0.0115), (q + 0.035, a[1], Z + 0.0115), (q + 0.035, b[1], Z + 0.0115), (q, b[1], Z + 0.0115))
                else: quad('g_black', (a[0], q, Z + 0.0115), (b[0], q, Z + 0.0115), (b[0], q + 0.035, Z + 0.0115), (a[0], q + 0.035, Z + 0.0115))
        # (stains and tyre marks: in the finish, shaders/forecourt_finish.glsl - as flat shapes they were hard black patches)
        for k in range(7):                                                          # sealed cracks: a band of bitumen that wanders
            p = Vector((R.uniform(3.0, 24.0), R.choice((-1, 1)) * R.uniform(15.0, 33.0), Z + 0.007 + 0.0004 * k)); a = R.uniform(0, TAU)
            for i in range(16):
                a += R.uniform(-0.45, 0.45); q = p + Vector((math.cos(a), math.sin(a), 0)) * 0.42
                if not (-3.5 < q.x < 25.0 and -35.5 < q.y < 35.5 and abs(q.y) > 13.6): break
                n = Vector((-math.sin(a), math.cos(a), 0)) * R.uniform(0.022, 0.040); quad('g_black', p - n, q - n, q + n, p + n); p = q
        for k in range(120):                                                        # leaves and paper blown against the kerbs
            v = R.uniform(-35.0, 35.0); u = -3.93 + abs(R.gauss(0.0, 0.10)); f = Frame(u, v, Z, R.uniform(0, TAU)); s = R.uniform(0.018, 0.038)
            f.quad2(R.choice(('g_p_brown', 'f_leaf', 'f_leaf', 'g_c_paper')), (-s, 0, 0.006), (0, -s * 0.5, 0.010), (s, 0, 0.004 + R.uniform(0, 0.015)), (0, s * 0.5, 0.010))


# ------------------------------------------------------------------ round the site
def price_pylon(x, y):
    """The price sign: two steel legs through a cast foot, a boxed head with folded edges, its printed and lit face on both
    sides, bolted feet."""
    z = ASPH; fr = Frame(x, y, z, 0.0)
    if M:
        for dy in (-1.25, 1.25): slab(Frame(x, y + dy, z, 0.0), 'g_steel', rounded(0.17, 0.17, 0.04), 0.30, 9.0, 0.01); COL.append(((x - 0.2, y + dy - 0.2, z), (x + 0.2, y + dy + 0.2, z + 9.2)))
        slab(fr, 'g_conc', rounded(0.50, 1.80, 0.12), 0.0, 0.35, 0.03); COL.append(((x - 0.5, y - 1.8, z), (x + 0.5, y + 1.8, z + 0.35)))
        cbox(fr, 'f_red', (-0.27, -1.78, 2.30), (0.27, 1.78, 9.42), 0.05); cbox(fr, 'g_brushed_u', (-0.29, -1.72, 2.42), (0.29, 1.72, 9.30), 0.02)
        for s in (-1, 1):
            px(fr, 'pylon', s * 0.2915, -1.66, 1.66, 2.48, 9.24, s, 'f_printlit')
        LIGHTS.append((x + 1.5, y, z + 6.0))
    if F:
        for dy in (-1.25, 1.25): f = Frame(x, y + dy, z + 0.35, 0.0); slab(f, 'g_steel', rounded(0.29, 0.29, 0.03), 0.0, 0.025, 0.004); [f.cyl('g_metal', (sx * 0.235, sy * 0.235, 0.025), (sx * 0.235, sy * 0.235, 0.075), 0.016, 6) for sx in (-1, 1) for sy in (-1, 1)]
        for s in (-1, 1):
            for zz in (5.12, 6.62): fr.box('g_steel', (s * 0.2915, -1.70, zz), (s * 0.300, 1.70, zz + 0.03))
            bolts(fr, 'g_metal', (s * 0.291, -1.70, 9.28), (s * 0.291, 1.70, 9.28), 8, (s, 0, 0), 0.012)


def light_mast(x, y, arm=(-1.0, 0.0)):
    """A mast: a tapered pole on a bolted flange, its access door, a swept arm, a lamp head with cooling fins and a glass lens."""
    z = ASPH; ax, ay = arm; yaw = math.atan2(ay, ax); fr = Frame(x, y, z, yaw); L = math.hypot(ax, ay)
    if M:
        spin(fr, 'g_conc', 0, 0, [(0.0, 0.0), (0.33, 0.0), (0.33, 0.44), (0.30, 0.50), (0.0, 0.50)], 20); COL.append(((x - 0.3, y - 0.3, z), (x + 0.3, y + 0.3, z + 0.5)))
        spin(fr, 'g_metal', 0, 0, [(0.105, 0.50), (0.100, 1.4), (0.062, 7.9), (0.066, 7.92), (0.05, 8.0), (0.0, 8.01)], 14)
        pipe(fr, 'g_metal', [(0, 0, 7.55), (0.45 * L, 0, 7.98), (1.25 * L, 0, 8.08)], 0.034, 10, 0.4)
        prism(fr, 'f_black', [(1.10 * L, 8.02), (2.08 * L, 8.02), (2.10 * L, 8.06), (1.75 * L, 8.13), (1.15 * L, 8.15)], -0.20, 0.20, 0.015); fr.box('g_lamp', (1.24 * L, -0.155, 8.004), (2.02 * L, 0.155, 8.021))
        LIGHTS.append((x + ax * 1.6, y + ay * 1.6, z + 7.4))
    if F:
        spin(fr, 'g_steel', 0, 0, [(0.21, 0.50), (0.21, 0.525), (0.13, 0.53), (0.108, 0.56)], 18)
        for k in range(4): a = TAU * (k + 0.5) / 4; fr.cyl('g_metal', (0.17 * math.cos(a), 0.17 * math.sin(a), 0.525), (0.17 * math.cos(a), 0.17 * math.sin(a), 0.585), 0.016, 6)
        cbox(fr, 'g_metal', (0.080, -0.045, 0.85), (0.108, 0.045, 1.20), 0.008); fr.cyl('g_steel', (0.106, 0.0, 1.16), (0.112, 0.0, 1.16), 0.008, 6)
        for k in range(9): fr.box('f_black', (1.22 * L, -0.17 + 0.0415 * k, 8.10), (1.72 * L, -0.162 + 0.0415 * k, 8.175))
        cbox(fr, 'f_white', (0.075, -0.09, 1.55), (0.112, 0.09, 1.73), 0.003); px(fr, 'cctv', 0.1125, -0.085, 0.085, 1.555, 1.725, 1)


def plank(fr, g, x0, x1, y0, y1, z0, z1): cbox(fr, g, (x0, y0, z0), (x1, y1, z1), 0.006)
def picnic_table(x, y, ang=0.0, z=WALK):
    """A picnic table of planks with gaps on two trestles of bent tube, what somebody left on it."""
    fr = Frame(x, y, z, ang); R = random.Random(int(abs(x * 13 + y * 7)))
    if M:
        for k in range(5): plank(fr, 'g_wood', -0.92 + R.uniform(-0.006, 0.006), 0.92 + R.uniform(-0.006, 0.006), -0.385 + 0.156 * k, -0.241 + 0.156 * k, 0.730, 0.770)
        for s in (-1, 1):
            for k in range(2): plank(fr, 'g_wood', -0.92, 0.92, s * 0.62 - 0.142 + 0.146 * k, s * 0.62 - 0.004 + 0.146 * k, 0.420, 0.458)
        for ex in (-0.62, 0.62):
            pipe(fr, 'f_black', [(ex, -0.74, 0.405), (ex, 0.74, 0.405)], 0.024, 10)
            for s in (-1, 1): pipe(fr, 'f_black', [(ex, s * 0.62, 0.0), (ex, s * 0.20, 0.716), (ex, 0.0, 0.716)], 0.024, 10, 0.08); pipe(fr, 'f_black', [(ex, s * 0.72, 0.405), (ex, s * 0.60, 0.02)], 0.018, 8)
        c, s_ = abs(math.cos(ang)), abs(math.sin(ang))
        collide((x - 0.9 * c - 0.76 * s_, y - 0.9 * s_ - 0.76 * c, z), (x + 0.9 * c + 0.76 * s_, y + 0.9 * s_ + 0.76 * c, z + 0.77))
    if F:
        for ex in (-0.62, 0.62):
            for k in range(5): fr.cyl('g_metal', (ex, -0.313 + 0.156 * k, 0.770), (ex, -0.313 + 0.156 * k, 0.7735), 0.009, 8)
        for k in range(R.randrange(1, 4)):
            u, v = R.uniform(-0.7, 0.7), R.uniform(-0.25, 0.25)
            spin(fr, R.choice(('g_white', 'g_p_red', 'g_c_mint')), u, v, [(0.0, 0.770), (0.030, 0.770), (0.040, 0.875), (0.043, 0.878), (0.040, 0.881), (0.0, 0.881)], 12); fr.cyl('g_p_red', (u, v, 0.88), (u + 0.02, v + 0.01, 0.97), 0.0035, 5)
        fr.quad2('g_c_paper', (0.18, -0.12, 0.7725), (0.42, -0.08, 0.7725), (0.39, 0.10, 0.776), (0.15, 0.06, 0.774))


def parasol(x, y, g, z=WALK):
    """A parasol: a cast foot, a two-part pole with its crank, eight ribs, cloth that sags between them, a valance, a vent."""
    fr = Frame(x, y, z, 0.0); n = 8; g = {RED: 'f_cloth_r', 'g_p_blue': 'f_cloth_b'}.get(g, g); H, B, R0 = 2.56, 2.08, 1.55
    def P(i, t, sag):                                                     # i in eighths (may be a fraction), t from the top to the rim
        k = i - math.floor(i); a = TAU * i / n; r = R0 * t * (1.0 - (1.0 - math.cos(math.pi / n)) * 4.0 * k * (1.0 - k)); return Vector((r * math.cos(a), r * math.sin(a), H - (H - B) * (0.86 * t + 0.14 * t * t) - sag * 4.0 * k * (1.0 - k) * t))
    if M:
        spin(fr, 'g_conc', 0, 0, [(0.0, 0.0), (0.27, 0.0), (0.27, 0.05), (0.23, 0.09), (0.06, 0.12), (0.045, 0.30), (0.0, 0.30)], 18); spin(fr, 'g_brushed_u', 0, 0, [(0.026, 0.12), (0.026, 1.20), (0.020, 1.22), (0.020, H + 0.02), (0.03, H + 0.04), (0.018, H + 0.09), (0.0, H + 0.10)], 12)
        S = 4; T = 5
        for i in range(n):
            gg = g if i % 2 == 0 else 'f_cloth_w'
            for q in range(S):
                for t in range(T):
                    a, b, c, d = P(i + q / S, 0.05 + 0.95 * t / T, 0.10), P(i + q / S, 0.05 + 0.95 * (t + 1) / T, 0.10), P(i + (q + 1) / S, 0.05 + 0.95 * (t + 1) / T, 0.10), P(i + (q + 1) / S, 0.05 + 0.95 * t / T, 0.10)
                    nn = (b - a).cross(c - a); nn = nn if nn.z > 0 else -nn
                    pquad(fr, gg, a, b, c, d, [nn] * 4); pquad(fr, gg, a - Vector((0, 0, 0.003)), b - Vector((0, 0, 0.003)), c - Vector((0, 0, 0.003)), d - Vector((0, 0, 0.003)), [-nn] * 4)
                a, b = P(i + q / S, 1.0, 0.10), P(i + (q + 1) / S, 1.0, 0.10); dn = lambda u: Vector((0, 0, 0.13 + 0.035 * math.sin(math.pi * u)))
                fr.quad2(gg, a - dn(q / S), b - dn((q + 1) / S), b, a)
    if F:
        for i in range(n): fr.cyl('g_brushed_u', P(i, 0.05, 0) - Vector((0, 0, 0.015)), P(i, 1.0, 0) - Vector((0, 0, 0.015)), 0.007, 6); fr.cyl('g_brushed_u', (0, 0, 1.95), P(i, 0.52, 0) - Vector((0, 0, 0.02)), 0.006, 6)
        spin(fr, 'f_black', 0, 0, [(0.022, 1.90), (0.042, 1.92), (0.042, 1.99), (0.022, 2.01)], 12); spin(fr, 'f_black', 0, 0, [(0.027, 1.16), (0.040, 1.17), (0.040, 1.25), (0.022, 1.26)], 12); pipe(fr, 'g_metal', [(0.04, 0, 1.21), (0.10, 0, 1.21), (0.10, 0, 1.13), (0.14, 0, 1.13)], 0.007, 6, 0.015)


def air_corner(ax, ay):
    """Air and water, and the vacuum: two machines on a plinth, printed fronts, a gauge, hoses on their reels and hooks."""
    z = ASPH; fr = Frame(ax, ay, z, 0.0); P = 0.14
    if M:
        slab(fr, 'g_conc', rounded(1.6, 0.5, 0.10), 0.0, P, 0.02); COL.append(((ax - 1.6, ay - 0.5, z), (ax + 1.6, ay + 0.5, z + 0.14)))
        prism(Frame(ax - 0.85, ay, z, 0.5 * math.pi), 'f_blue', [(-0.24, P), (0.24, P), (0.24, 1.10), (0.15, 1.62), (-0.24, 1.66)], -0.33, 0.33, 0.03); COL.append(((ax - 1.2, ay - 0.25, z + 0.14), (ax - 0.5, ay + 0.25, z + 1.6)))
        py(fr, 'air', 0.2415, -1.10, -0.60, 0.22, 1.06, 1)
        spin(fr, 'f_yellow', 0.7, 0.0, [(0.30, P), (0.33, P + 0.02), (0.33, 1.30), (0.31, 1.33)], 26); spin(fr, 'g_brushed_c', 0.7, 0.0, [(0.345, 1.32), (0.355, 1.34), (0.345, 1.40), (0.24, 1.56), (0.10, 1.62), (0.0, 1.63)], 26)
        collide((ax + 0.36, ay - 0.34, z), (ax + 1.04, ay + 0.34, z + 1.62))
        pipe(fr, 'g_black', [(1.03, 0.0, 0.42), (1.26, 0.05, 0.40), (1.44, 0.16, 0.26), (1.46, 0.20, 0.80), (1.36, 0.12, 1.42), (1.16, 0.10, 1.44), (1.08, 0.14, 1.10), (1.14, 0.18, 0.62)], 0.028, 10, 0.12)
        fr.cyl('g_metal', (0.05, -0.42, P), (0.05, -0.42, 2.76), 0.036, 12); cbox(fr, 'f_blue', (-0.90, -0.45, 2.16), (1.00, -0.40, 2.76), 0.012)
        for u, c in ((-0.62, 'air'), (0.62, 'vac')): py(fr, c, -0.3985, u - 0.32, u + 0.32, 2.20, 2.72, 1, 'f_print', (0.0, 0.0, 1.0, 0.24 if c == 'air' else 0.22))
    if F:
        T = Frame(ax - 0.85, ay, z, 0.0)
        cbox(T, 'f_black', (-0.27, 0.196, 1.14), (0.27, 0.225, 1.54), 0.008); T.cyl('g_brushed_u', (-0.10, 0.215, 1.35), (-0.10, 0.240, 1.35), 0.115, 24); py(T, 'gauge', 0.2415, -0.19, -0.01, 1.26, 1.44, 1)
        cbox(T, 'g_brushed_u', (0.06, 0.215, 1.20), (0.23, 0.238, 1.48), 0.006); T.box('f_black', (0.135, 0.2375, 1.38), (0.155, 0.2395, 1.45))
        for k, g in enumerate(('f_green', 'f_red')): T.cyl(g, (0.10 + 0.09 * k, 0.236, 1.27), (0.10 + 0.09 * k, 0.250, 1.27), 0.022, 12)
        for (u, g) in ((-0.36, 'g_p_green'), (0.36, 'g_black')):                          # the two hoses, coiled on hooks at the sides
            s = 1 if u > 0 else -1
            for k in range(4):
                r = 0.19 - 0.008 * k; pts = [(u + s * (0.03 + 0.024 * k), 0.02 + r * math.cos(TAU * i / 22), 0.98 + r * 1.15 * math.sin(TAU * i / 22)) for i in range(23)]; pipe(T, g, pts, 0.0115, 7)
            pipe(T, 'g_metal', [(u - s * 0.03, 0.02, 1.20), (u + s * 0.13, 0.02, 1.19), (u + s * 0.14, 0.02, 1.24)], 0.010, 8, 0.02); pipe(T, g, [(u + s * 0.03, 0.21, 0.98), (u + s * 0.05, 0.26, 0.70), (u + s * 0.02, 0.20, 0.45)], 0.0115, 7, 0.08)
            pipe(T, 'g_brushed_u', [(u + s * 0.02, 0.20, 0.45), (u + s * 0.02, 0.19, 0.36)], 0.014, 8)
        for k in range(8): T.box('f_black', (-0.20, 0.2405, 0.155 + 0.008 * k), (0.20, 0.2412, 0.158 + 0.008 * k))
        V = Frame(ax + 0.7, ay, z, 0.0)                                                              # the vacuum's coin box, clamps and dust door
        cbox(V, 'g_brushed_u', (-0.17, 0.27, 0.62), (0.17, 0.37, 1.24), 0.012); py(V, 'vac', 0.3712, -0.15, 0.15, 0.64, 1.22, 1)
        for a in (0.9, 2.4, 3.9, 5.4): cbox(Frame(ax + 0.7, ay, z, a), 'g_metal', (0.325, -0.03, 1.24), (0.352, 0.03, 1.38), 0.004)
        for zz in (0.42, 1.10): spin(V, 'g_black', 0, 0, [(0.331, zz), (0.334, zz + 0.004), (0.334, zz + 0.020), (0.331, zz + 0.024)], 26)
        prism(V, 'f_black', [(0.40, 0.44), (0.47, 0.44), (0.50, 0.62), (0.43, 0.64)], 0.14, 0.22, 0.01)
        for k in range(20): t = k / 19.0; a = Vector((0.60, 0.05, 0.40)).lerp(Vector((0.74, 0.16, 0.28)), t); V.cyl('f_black', a - Vector((0.004, 0, 0)), a + Vector((0.004, 0.003, -0.003)), 0.0315, 10)
    for bx in (ax - 1.9, ax + 1.9): bollard(bx, ay + 0.9)


def charger(x, y):
    """A car charger: a slim cabinet with a sloped brow, its screen, a cable on a hook with a plug, a wheel stop's worth of base."""
    z = WALK; fr = Frame(x, y, z, 0.0)
    if M:
        slab(fr, 'g_conc', rounded(0.24, 0.36, 0.04), 0.0, 0.05, 0.01); prism(fr, 'f_white', [(-0.17, 0.05), (0.17, 0.05), (0.17, 1.52), (0.10, 1.80), (-0.17, 1.80)], -0.27, 0.27, 0.03)
        fr.box('g_neon_g', (0.05, -0.274, 0.12), (0.075, 0.274, 1.70)); px(fr, 'ev', 0.1715, -0.17, 0.17, 0.82, 1.50, 1, 'f_printlit'); COL.append(((x - 0.18, y - 0.28, WALK), (x + 0.18, y + 0.28, WALK + 1.75)))
        pipe(fr, 'g_black', [(0.17, 0.20, 0.66), (0.30, 0.21, 0.62), (0.42, 0.16, 0.22), (0.38, 0.0, 0.10), (0.30, -0.12, 0.36), (0.24, -0.20, 0.72), (0.22, -0.20, 0.94)], 0.0165, 9, 0.12)
    if F:
        cbox(fr, 'f_black', (0.17, -0.235, 0.88), (0.21, -0.165, 1.08), 0.008); prism(fr, 'f_black', [(0.195, 0.94), (0.245, 0.92), (0.262, 1.06), (0.215, 1.10)], -0.225, -0.175, 0.010); fr.cyl('f_black', (0.225, -0.20, 1.07), (0.20, -0.20, 1.15), 0.030, 12)
        fr.cyl('g_brushed_u', (0.165, 0.20, 0.66), (0.19, 0.20, 0.66), 0.028, 12)
        for k in range(10): fr.box('f_black', (-0.10, 0.2705, 0.30 + 0.03 * k), (0.02, 0.2715, 0.312 + 0.03 * k)); fr.box('f_black', (-0.10, -0.2715, 0.30 + 0.03 * k), (0.02, -0.2705, 0.312 + 0.03 * k))
        bolts(fr, 'g_metal', (0.205, -0.30, 0.05), (0.205, 0.30, 0.05), 3, (0, 0, 1), 0.010); px(fr, 'seal', 0.1712, 0.18, 0.25, 0.30, 0.37, 1)


def ice_freezer(x, y):
    """The ice freezer: a white cabinet with a printed, lit head, two doors with rubber seals and long handles, a kick grille."""
    z = WALK; fr = Frame(x, y, z, 0.0)
    if M:
        cbox(fr, 'f_white', (0.0, -1.0, 0.10), (0.80, 1.0, 1.95), 0.02); fr.box('f_black', (0.02, -0.97, 0.0), (0.76, 0.97, 0.10)); COL.append(((x, y - 1.0, z), (x + 0.85, y + 1.0, z + 1.9)))
        for s in (-1, 1): cbox(fr, 'f_white', (0.80, s * 0.02, 0.14), (0.855, s * 0.98, 1.40), 0.012); px(fr, 'ice', 0.8565, min(s * 0.05, s * 0.95), max(s * 0.05, s * 0.95), 0.20, 1.34, 1)
        px(fr, 'ice', 0.8025, -0.97, 0.97, 1.43, 1.92, 1, 'f_printlit', (0.0, 0.03, 1.0, 0.31))
        py(fr, 'ice', -1.0015, 0.04, 0.76, 0.30, 1.80, -1); py(fr, 'ice', 1.0015, 0.04, 0.76, 0.30, 1.80, 1)
    if F:
        for s in (-1, 1):
            fr.box('f_black', (0.796, s * 0.012, 0.13), (0.806, s * 0.99, 1.41))
            pipe(fr, 'g_chrome', [(0.855, s * 0.10, 0.62), (0.905, s * 0.10, 0.62), (0.905, s * 0.10, 1.05), (0.855, s * 0.10, 1.05)], 0.011, 8, 0.03)
            for zz in (0.26, 1.28): cbox(fr, 'g_brushed_u', (0.79, s * 0.965, zz - 0.05), (0.865, s * 1.0, zz + 0.05), 0.005)
            cbox(fr, 'g_brushed_u', (0.855, s * 0.06, 0.50), (0.868, s * 0.15, 0.58), 0.004)
        cbox(fr, 'g_brushed_u', (0.80, -1.0, 1.40), (0.812, 1.0, 1.425), 0.003); cbox(fr, 'g_brushed_u', (0.80, -1.0, 1.925), (0.812, 1.0, 1.95), 0.003)
        for k in range(24): fr.box('g_metal', (0.761, -0.93 + 0.0785 * k, 0.02), (0.766, -0.89 + 0.0785 * k, 0.085))
        prism(fr, 'f_grey', [(0.20, 1.95), (0.62, 1.95), (0.60, 2.13), (0.22, 2.13)], -0.35, 0.35, 0.012)
        for k in range(9): fr.box('f_black', (0.607, -0.30 + 0.07 * k, 1.99), (0.616, -0.27 + 0.07 * k, 2.10))


def gas_bottle(fr, x, y, z, g, s=1.0, near_=True):
    """A gas bottle: a welded body with its waist seam, a foot ring, a collar with hand holes, the valve."""
    spin(fr, g, x, y, [(0.0, z + 0.03 * s), (0.10 * s, z + 0.035 * s), (0.150 * s, z + 0.075 * s), (0.158 * s, z + 0.12 * s), (0.158 * s, z + 0.24 * s), (0.161 * s, z + 0.245 * s), (0.161 * s, z + 0.255 * s), (0.158 * s, z + 0.26 * s), (0.158 * s, z + 0.38 * s), (0.140 * s, z + 0.435 * s), (0.08 * s, z + 0.468 * s), (0.0, z + 0.475 * s)], 18 if near_ else 12)
    if near_:
        spin(fr, g, x, y, [(0.118 * s, z), (0.124 * s, z), (0.124 * s, z + 0.06 * s), (0.118 * s, z + 0.06 * s), (0.118 * s, z)], 16)
        for a0 in (0.3, 2.4, 4.5):
            pts = [(x + 0.098 * s * math.cos(a0 + 0.26 * i), y + 0.098 * s * math.sin(a0 + 0.26 * i)) for i in range(6)]
            for (u, v), (p, q) in zip(pts[:-1], pts[1:]): fr.quad2(g, (u, v, z + 0.44 * s), (p, q, z + 0.44 * s), (p, q, z + 0.56 * s), (u, v, z + 0.56 * s))
        spin(fr, 'g_brass', x, y, [(0.018, z + 0.47 * s), (0.018, z + 0.50 * s), (0.028, z + 0.51 * s), (0.028, z + 0.535 * s), (0.0, z + 0.54 * s)], 8); px(fr, 'gasbottle', x + 0.1595 * s, y - 0.055 * s, y + 0.055 * s, z + 0.27 * s, z + 0.33 * s, 1)


def gas_cage(px_, py_):
    """The gas bottles' cage: a welded frame, mesh doors with a hasp and padlock, two shelves of bottles, its printed board."""
    z = WALK; fr = Frame(px_, py_, z, 0.0)
    if M:
        for (a, b) in ((0.02, -0.88), (0.68, -0.88), (0.02, 0.88), (0.68, 0.88)): cbox(fr, 'g_metal', (a - 0.02, b - 0.02, 0.0), (a + 0.02, b + 0.02, 1.84), 0.004)
        for zz in (0.08, 0.95, 1.80): cbox(fr, 'g_metal', (0.0, -0.90, zz - 0.02), (0.70, 0.90, zz + 0.012), 0.004)
        prism(fr, 'g_metal', [(-0.02, 1.86), (0.78, 1.82), (0.78, 1.835), (-0.02, 1.875)], -0.94, 0.94, 0.0)
        cbox(fr, 'f_white', (0.715, -0.88, 1.86), (0.735, 0.88, 2.30), 0.004); px(fr, 'gas_sign', 0.7362, -0.86, 0.86, 1.865, 2.295, 1)
        for lvl in range(2):
            for k in range(4): gas_bottle(fr, 0.36, -0.66 + 0.44 * k, 0.095 + 0.87 * lvl, 'f_orange' if (k + lvl) % 3 else 'f_grey', 1.0, False)
        collide((px_, py_ - 0.9, z), (px_ + 0.72, py_ + 0.9, z + 1.82))
    if F:
        for lvl in range(2):
            for k in range(4): gas_bottle(fr, 0.36, -0.66 + 0.44 * k, 0.095 + 0.87 * lvl, 'f_orange' if (k + lvl) % 3 else 'f_grey', 1.004)
        for s in (-1, 1):
            a, b = (s * 0.012, s * 0.86); lo, hi = min(a, b), max(a, b)
            for q in (lo, hi): fr.cyl('g_metal', (0.705, q, 0.10), (0.705, q, 1.78), 0.011, 8)
            for zz in (0.10, 0.94, 1.78): fr.cyl('g_metal', (0.705, lo, zz), (0.705, hi, zz), 0.011, 8)
            for k in range(1, 17): fr.cyl('g_metal', (0.705, lo + 0.05 * k, 0.10), (0.705, lo + 0.05 * k, 1.78), 0.0024, 4, False)
            for k in range(1, 17): fr.cyl('g_metal', (0.7075, lo, 0.10 + 0.10 * k), (0.7075, hi, 0.10 + 0.10 * k), 0.0024, 4, False)
            cbox(fr, 'f_white', (0.712, s * 0.44 - 0.11, 1.20), (0.717, s * 0.44 + 0.11, 1.42), 0.001); px(fr, 'nosmoke', 0.7178, s * 0.44 - 0.105, s * 0.44 + 0.105, 1.205, 1.415, 1)
        cbox(fr, 'g_brushed_u', (0.712, -0.06, 0.93), (0.722, 0.06, 0.97), 0.003); cbox(fr, 'g_brass', (0.722, -0.024, 0.86), (0.742, 0.024, 0.91), 0.005); pipe(fr, 'g_chrome', [(0.732, -0.015, 0.91), (0.732, -0.015, 0.945), (0.732, 0.015, 0.945), (0.732, 0.015, 0.91)], 0.004, 6, 0.012)


def news_box(x, y, k):
    """A newspaper box: a sloped hood, a framed window with the front page behind it, a coin box, a pull bar, a pedestal."""
    z = WALK; g = ('f_blue', 'f_red', 'f_yellow')[k]; fr = Frame(x + 0.34, y, z, 0.0)
    if M:
        spin(fr, 'g_steel', 0, 0, [(0.17, 0.0), (0.17, 0.02), (0.05, 0.035), (0.045, 0.30)], 16); prism(fr, g, [(-0.23, 0.28), (0.23, 0.28), (0.23, 1.02), (0.10, 1.22), (-0.23, 1.22)], -0.25, 0.25, 0.018)
        COL.append(((x + 0.1, y - 0.26, WALK + 0.25), (x + 0.58, y + 0.26, WALK + 1.1))); px(fr, 'news%d' % (k + 1), 0.2315, -0.185, 0.185, 0.56, 1.00, 1, part=(0, 0, 1, 0.80))
    if F:
        for (y0, y1, z0, z1) in ((-0.215, 0.215, 0.53, 0.555), (-0.215, 0.215, 1.0, 1.02), (-0.215, -0.188, 0.53, 1.02), (0.188, 0.215, 0.53, 1.02)): cbox(fr, 'g_brushed_u', (0.23, y0, z0), (0.244, y1, z1), 0.003)
        quad('g_glass', *[fr(p) for p in ((0.240, -0.19, 0.555), (0.240, 0.19, 0.555), (0.240, 0.19, 1.0), (0.240, -0.19, 1.0))])
        pipe(fr, 'g_chrome', [(0.23, -0.13, 0.475), (0.275, -0.13, 0.475), (0.275, 0.13, 0.475), (0.23, 0.13, 0.475)], 0.009, 8, 0.025)
        cbox(fr, 'g_brushed_u', (-0.02, -0.09, 1.20), (0.10, 0.09, 1.34), 0.010); fr.box('f_black', (0.1005, -0.012, 1.26), (0.102, 0.012, 1.31)); fr.cyl('g_chrome', (0.10, 0.05, 1.25), (0.112, 0.05, 1.25), 0.014, 10)
        px(fr, 'seal', 0.2312, -0.04, 0.04, 0.33, 0.41, 1)


def bench(x, y):
    """A bench: slats on two cast frames with curled arms, its back leaning, a small plaque."""
    z = WALK; fr = Frame(x, y, z, 0.0)
    if M:
        for k in range(5): plank(fr, 'g_wood', 0.18 + 0.088 * k, 0.256 + 0.088 * k, -0.90, 0.90, 0.425 + 0.004 * abs(k - 1), 0.455 + 0.004 * abs(k - 1))
        for k in range(4): u, v = 0.155 - 0.024 * k, 0.545 + 0.098 * k; prism(Frame(x, y, z, 0.0), 'g_wood', [(u, v), (u + 0.026, v - 0.006), (u + 0.006, v + 0.078), (u - 0.020, v + 0.084)], -0.90, 0.90, 0.004)
        for v in (-0.74, 0.74):
            pipe(fr, 'f_black', [(0.16, v, 0.0), (0.19, v, 0.41), (0.60, v, 0.42), (0.62, v, 0.0)], 0.022, 9, 0.08); pipe(fr, 'f_black', [(0.19, v, 0.41), (0.16, v, 0.52), (0.065, v, 0.96)], 0.018, 9, 0.05)
        collide((x + 0.1, y - 0.9, z), (x + 0.6, y + 0.9, z + 0.9))
    if F:
        for v in (-0.74, 0.74):
            pipe(fr, 'f_black', [(0.12, v, 0.66), (0.30, v, 0.665), (0.54, v, 0.655), (0.60, v, 0.60), (0.56, v, 0.55), (0.585, v, 0.42)], 0.015, 8, 0.05)
            for k in range(5): fr.cyl('g_metal', (0.218 + 0.088 * k, v, 0.452), (0.218 + 0.088 * k, v, 0.465 + 0.004 * abs(k - 1)), 0.008, 6)
            slab(Frame(x + 0.39, y + v, z, 0.0), 'g_steel', rounded(0.27, 0.05, 0.02), 0.0, 0.010, 0.002)
        printed(fr, 'bench', (0.1525, -0.22, 0.750), (0.1525, 0.22, 0.750), (0.1345, 0.22, 0.822), (0.1345, -0.22, 0.822))


def store_rack(x, y):
    """By the shop's wall: screen wash stacked by the case and split logs in net bags on a rack under a printed board."""
    z = WALK; fr = Frame(x, y, z, 0.0); R = random.Random(17)
    if M:
        cbox(fr, 'g_metal', (0.08, -0.72, 0.03), (0.62, 0.72, 0.06), 0.006)
        for v in (-0.71, 0.0, 0.71): cbox(fr, 'g_metal', (0.08, v - 0.015, 0.0), (0.11, v + 0.015, 1.55), 0.004); cbox(fr, 'g_metal', (0.59, v - 0.015, 0.0), (0.62, v + 0.015, 0.40), 0.004)
        cbox(fr, 'g_wood', (0.095, -0.70, 1.10), (0.115, 0.70, 1.62), 0.006); px(fr, 'wood', 0.1165, -0.67, 0.02, 1.13, 1.59, 1); px(fr, 'washer', 0.1165, 0.22, 0.64, 1.15, 1.57, 1)
        fr.box('g_p_brown', (0.14, -0.66, 0.06), (0.52, -0.05, 0.60)); fr.box('g_p_blue', (0.24, 0.16, 0.06), (0.41, 0.56, 0.40))
        COL.append(((x + 0.1, y - 0.7, z), (x + 0.6, y + 0.7, z + 0.46)))
    if F:
        for r in range(5):
            for c in range(5):
                u, v, w = 0.12, -0.63 + 0.125 * c + 0.03 * (r % 2), 0.115 + 0.112 * r; rr = R.uniform(0.050, 0.062); a0 = R.uniform(0, TAU); n = R.choice((5, 6, 7))
                arcs = [(v + rr * math.cos(a0 + TAU * i / n), w + rr * math.sin(a0 + TAU * i / n)) for i in range(n)]
                prism(Frame(x + 0.35 + R.uniform(-0.01, 0.02), y, z, 0.5 * math.pi), 'f_bark', arcs, -0.235, 0.235, 0.0)
                e = Frame(x + 0.35, y, z, 0.0); cx = 0.262 + 0.0
                for i in range(n): p, q = arcs[i], arcs[(i + 1) % n]; e.tri('g_wood', (cx, v, w), (cx, v + (p[0] - v) * 0.88, w + (p[1] - w) * 0.88), (cx, v + (q[0] - v) * 0.88, w + (q[1] - w) * 0.88))
        for r in range(2):
            for c in range(3):
                for d in range(2):
                    if r == 1 and c == 2 and d == 1: continue
                    jug(fr, 0.24 + 0.17 * d, 0.16 + 0.20 * c, 0.062 + 0.27 * r, 'g_p_blue')


def container(x, y, g, cell):
    """A waste container on four castors: a ribbed body that narrows to its foot, two lids, pins for the lorry's arms."""
    z = WALK; fr = Frame(x, y, z, 0.0)
    if M:
        side = [(-0.86, 0.20), (0.86, 0.20), (1.00, 1.18), (-1.00, 1.18)]
        prism(fr, g, side, -0.66, 0.66, 0.03); cbox(fr, g, (-1.03, -0.72, 1.14), (1.03, 0.72, 1.21), 0.015)
        for s in (-1, 1):
            c0, c1 = min(s * 0.01, s * 1.03), max(s * 0.01, s * 1.03); prism(Frame(x + 0.5 * (c0 + c1), y, z, 0.5 * math.pi), 'f_plastic', [(-0.73, 1.215), (0.72, 1.215), (0.72, 1.25), (0.30, 1.33), (-0.73, 1.40)], -0.5 * (c1 - c0), 0.5 * (c1 - c0), 0.015)
            for t in (-0.55, 0.0, 0.55): prism(fr, g, [(t - 0.05, 0.26), (t + 0.05, 0.26), (t * 1.12 + 0.05, 1.12), (t * 1.12 - 0.05, 1.12)], s * 0.66, s * 0.695, 0.010)
        py(fr, cell, 0.6975, -0.46, 0.46, 0.62, 1.05, 1); py(fr, cell, -0.6975, -0.46, 0.46, 0.62, 1.05, -1)
        COL.append(((x - 1.0, y - 0.7, z + 0.15), (x + 1.0, y + 0.7, z + 1.25)))
    if F:
        for sx in (-1, 1):
            fr.cyl('g_steel', (sx * 0.94, 0.0, 0.95), (sx * 1.16, 0.0, 0.95), 0.030, 12); spin(Frame(x, y, z, 0), 'g_steel', 0, 0, [(0.0, 0.0)] * 2, 3) if False else None
            for sy in (-1, 1):
                f = Frame(x + sx * 0.70, y + sy * 0.50, z, R_ANG[(sx + 1) // 2][(sy + 1) // 2]); turned(f, 'g_black', (0.03, 0, 0.09), [(0.05, -0.025), (0.085, -0.022), (0.09, 0.0), (0.085, 0.022), (0.05, 0.025)], 16); f.cyl('g_metal', (0.03, -0.028, 0.09), (0.03, 0.028, 0.09), 0.045, 10)
                for q in (-0.034, 0.030): prism(f, 'g_metal', [(-0.03, 0.20), (0.05, 0.20), (0.045, 0.08), (0.015, 0.08)], q, q + 0.004, 0.0)
            pipe(fr, 'g_steel', [(sx * 0.55 - 0.12, 0.72, 1.08), (sx * 0.55 - 0.12, 0.78, 1.08), (sx * 0.55 + 0.12, 0.78, 1.08), (sx * 0.55 + 0.12, 0.72, 1.08)], 0.012, 8, 0.03)
R_ANG = ((0.4, 2.2), (-0.7, 1.1))


def crate(fr, x, y, z, g, seed=0):
    """A bottle crate: open slots in its sides, a rim, necks of bottles."""
    for s in (-1, 1):
        for (z0, z1) in ((0.0, 0.10), (0.205, 0.27)): cbox(fr, g, (x + s * 0.20, y - 0.15, z + z0), (x + s * 0.186, y + 0.15, z + z1), 0.003); cbox(fr, g, (x - 0.20, y + s * 0.15, z + z0), (x + 0.20, y + s * 0.136, z + z1), 0.003)
        for t in (-1, 1): cbox(fr, g, (x + s * 0.20, y + t * 0.15, z), (x + s * 0.17, y + t * 0.12, z + 0.27), 0.004)
    fr.box(g, (x - 0.19, y - 0.14, z + 0.005), (x + 0.19, y + 0.14, z + 0.015)); R = random.Random(seed)
    for i in range(5):
        for j in range(4):
            if R.random() < 0.8: spin(fr, 'g_p_brown' if seed % 2 else 'g_p_green', x - 0.144 + 0.072 * i, y - 0.10 + 0.067 * j, [(0.028, z + 0.015), (0.028, z + 0.15), (0.012, z + 0.20), (0.012, z + 0.235), (0.0, z + 0.235)], 7)


def pallet_(x, y, z, ang=0.0):
    fr = Frame(x, y, z, ang); R = random.Random(int(abs(x * 37 + y * 11 + z * 99)))
    for k in range(7): v = -0.5 + 0.1433 * k; cbox(fr, 'g_wood', (-0.6 + R.uniform(-0.006, 0.006), v, 0.120), (0.6, v + (0.12 if k in (0, 3, 6) else 0.098), 0.140), 0.003)
    for u in (-0.6, -0.0725, 0.455):
        cbox(fr, 'g_wood', (u, -0.5, 0.100), (u + 0.145, 0.48, 0.120), 0.003)
        for v in (-0.5, -0.0725, 0.355): cbox(fr, 'g_wood', (u, v, 0.022), (u + 0.145, v + 0.13, 0.100), 0.004)
    for v in (-0.5, -0.05, 0.38): cbox(fr, 'g_wood', (-0.6, v, 0.0), (0.6, v + 0.1, 0.022), 0.003)


def bin_store(sx0, sx1, sy0, sy1):
    container(sx0 + 1.4, sy0 + 1.3, 'f_green', 'skip'); container(sx0 + 4.0, sy0 + 1.3, 'f_blue', 'trade')
    cx, cy = sx1 - 1.6, sy0 + 3.75
    if M:
        for k in range(5): pallet_(cx, cy, WALK + 0.142 * k, 0.5 * math.pi + (0.03, -0.02, 0.05, 0.0, -0.04)[k])
        collide((sx1 - 2.2, sy0 + 3.2, WALK), (sx1 - 1.0, sy0 + 4.3, WALK + 0.75))
        for k in range(7): Frame(0, 0, 0, 0).box(PRODUCTS[k % 4 + 1], (sx0 + 0.53 + 0.5 * (k % 3), sy1 - 1.53, WALK + 0.28 * (k // 3) + 0.01), (sx0 + 0.87 + 0.5 * (k % 3), sy1 - 1.27, WALK + 0.24 + 0.28 * (k // 3)))
    if F:
        fr = Frame(0.0, 0.0, 0.0, 0.0)
        for k in range(7): crate(fr, sx0 + 0.70 + 0.5 * (k % 3), sy1 - 1.40, WALK + 0.28 * (k // 3), ('f_red', 'f_blue', 'f_yellow', 'f_green')[k % 4], k)
        R = random.Random(5)
        for k in range(6):                                                             # flattened cartons leaning on the containers, two sacks
            f = Frame(sx0 + 2.62 + 0.05 * k, sy0 + 2.10, WALK, 0.06 * k); f.quad2('g_p_brown' if k % 2 else 'f_card', (0, -0.6, 0.01), (0, 0.55 - 0.05 * k, 0.01), (0.12 - 0.02 * k, 0.5, 1.0 - 0.07 * k), (0.12 - 0.02 * k, -0.55, 1.0 - 0.07 * k))
        for (u, v, s) in ((sx0 + 5.4, sy0 + 1.0, 1.0), (sx0 + 5.75, sy0 + 1.55, 0.85)): pillow(fr, 'g_black', (u, v, WALK), 0.62 * s, 0.56 * s, 0.52 * s, int(u * 7), 10, 8); fr.cyl('g_black', (u, v, WALK + 0.48 * s), (u + 0.02, v, WALK + 0.62 * s), 0.03, 7, True, 0.075)


def way_sign(x, y, cell):
    fr = Frame(x, y, ASPH, 0.0)
    if M:
        spin(fr, 'g_metal', 0, 0, [(0.038, 0.0), (0.038, 2.44), (0.03, 2.46), (0.0, 2.465)], 12); slab(Frame(x, y, ASPH, 0.0), 'g_conc', rounded(0.16, 0.16, 0.03), 0.0, 0.06, 0.01)
        cbox(fr, 'g_metal', (-0.055, -0.62, 1.78), (0.055, 0.62, 2.42), 0.012)
        for s in (-1, 1): px(fr, cell, s * 0.0565, -0.60, 0.60, 1.80, 2.40, s, 'f_printlit')
        collide((x - 0.05, y - 0.05, ASPH), (x + 0.05, y + 0.05, ASPH + 2.4))


def back_wall():
    """On the back wall: the meters, the gas pipe with its valve, a caged ladder, the diner's gas bottles chained up."""
    X = BX0; fr = Frame(X, 0.0, 0.0, 0.0)
    if M:
        cbox(fr, 'f_grey', (-0.24, -2.0, 1.0), (0.0, -1.0, 2.2), 0.012); cbox(fr, 'f_grey', (-0.18, -0.6, 1.2), (0.0, 0.0, 1.9), 0.012)
        pipe(fr, 'f_yellow', [(-0.10, 2.0, WALK), (-0.10, 2.0, 3.0), (-0.10, 14.0, 3.0), (-0.10, 14.0, 4.0)], 0.028, 10, 0.12)
        for dy in (-0.25, 0.25): fr.cyl('g_metal', (-0.30, -16.0 + dy, WALK), (-0.30, -16.0 + dy, PARA + 0.9), 0.022, 8)
        for k in range(17): fr.cyl('g_metal', (-0.30, -16.25, WALK + 0.35 + 0.33 * k), (-0.30, -15.75, WALK + 0.35 + 0.33 * k), 0.014, 7)
        for dy in (0.0, 0.5): spin(fr, 'f_orange', -0.35, 4.0 + dy, [(0.0, WALK), (0.165, WALK), (0.17, WALK + 0.03), (0.17, WALK + 1.18), (0.14, WALK + 1.32), (0.06, WALK + 1.38), (0.0, WALK + 1.385)], 18)
        collide((BX0 - 0.55, 3.8, WALK), (BX0, 4.75, WALK + 1.4))
    if F:
        for (y0, y1, z0, z1, d) in ((-1.97, -1.52, 1.05, 2.15, 0.24), (-1.48, -1.03, 1.05, 2.15, 0.24), (-0.56, -0.04, 1.24, 1.86, 0.18)): cbox(fr, 'f_white', (-d - 0.012, y0, z0), (-d, y1, z1), 0.005); fr.cyl('g_chrome', (-d - 0.012, y0 + 0.05, (z0 + z1) / 2), (-d - 0.03, y0 + 0.05, (z0 + z1) / 2), 0.012, 8); fr.box('g_lcd', (-d - 0.0135, y0 + 0.14, z1 - 0.22), (-d - 0.012, y1 - 0.12, z1 - 0.12))
        px(fr, 'pump_warn', -0.2535, -1.90, -1.72, 1.20, 1.55, -1); px(fr, 'gasbottle', -0.521, 3.92, 4.08, 1.0, 1.10, -1); px(fr, 'gasbottle', -0.521, 4.42, 4.58, 1.0, 1.10, -1)
        for y in (3.0, 5.0, 7.0, 9.0, 11.0, 13.0): cbox(fr, 'g_metal', (-0.14, y - 0.02, 2.955), (0.0, y + 0.02, 2.968), 0.003)
        fr.cyl('f_yellow', (-0.10, 2.0, 1.45), (-0.10, 2.0, 1.60), 0.045, 12); cbox(fr, 'f_red', (-0.17, 1.985, 1.51), (-0.15, 2.18, 1.54), 0.004)
        for dy in (0.0, 0.5): spin(fr, 'g_brass', -0.35, 4.0 + dy, [(0.03, WALK + 1.38), (0.03, WALK + 1.43), (0.045, WALK + 1.44), (0.045, WALK + 1.47), (0.0, WALK + 1.475)], 10); pipe(fr, 'g_black', [(-0.33, 4.0 + dy, WALK + 1.42), (-0.20, 4.0 + dy, WALK + 1.50), (-0.10, 4.25, WALK + 1.75), (-0.10, 4.25, 2.98)], 0.010, 7, 0.10)
        for zz in (0.55, 1.05): pipe(fr, 'g_chrome', [(0.0, 3.76, WALK + zz), (-0.54, 3.80, WALK + zz - 0.03), (-0.55, 4.70, WALK + zz - 0.03), (0.0, 4.74, WALK + zz)], 0.007, 6, 0.12)
        for k in range(6):
            zz = 2.6 + 0.55 * k; pts = [(-0.30 - 0.36 * math.sin(math.pi * i / 10), -16.0 - 0.34 * math.cos(math.pi * i / 10), zz) for i in range(11)]; pipe(fr, 'g_metal', pts, 0.009, 6)
        for i in (2, 4, 6, 8): a = math.pi * i / 10; fr.cyl('g_metal', (-0.30 - 0.36 * math.sin(a), -16.0 - 0.34 * math.cos(a), 2.6), (-0.30 - 0.36 * math.sin(a), -16.0 - 0.34 * math.cos(a), 5.35), 0.007, 6)


def vending(y0, kind):
    """A vending machine: a printed door with rounded shoulders, a lit window (snacks on spirals) or a printed can, keypad,
    note reader, change cup, the hatch, feet. (All of it in the detail layer: its collider is detail.col's.)"""
    z = WALK; x1 = BX1 + 0.82; y1 = y0 + 0.92; fr = Frame(BX1 + 0.06, y0, z, 0.0); W, D, H = 0.92, 0.76, 1.88
    slab(Frame(BX1 + 0.06 + D / 2, y0 + W / 2, z, 0.0), 'f_grey', rounded(D / 2 - 0.02, W / 2, 0.03), 0.07, H, 0.012)
    for u in (0.08, D - 0.08):
        for v in (0.07, W - 0.07): spin(fr, 'g_black', u, v, [(0.03, 0.0), (0.03, 0.02), (0.012, 0.025), (0.012, 0.08)], 10)
    cbox(fr, 'f_red' if kind == 0 else 'f_orange', (D - 0.03, 0.01, 0.09), (D + 0.02, W - 0.01, H - 0.01), 0.02); X = D + 0.0212
    if kind == 0: px(fr, 'vend_a', X, 0.03, W - 0.23, 0.42, H - 0.04, 1, 'f_printlit')
    else:
        px(fr, 'vend_b', X, 0.03, W - 0.23, 1.52, H - 0.04, 1, 'f_printlit', (0.0, 0.06, 1.0, 0.36))
        fr.box('g_light_c', (D - 0.02, 0.04, 1.49), (D + 0.018, W - 0.24, 1.505)); fr.box('f_black', (D - 0.30, 0.05, 0.50), (D - 0.29, W - 0.25, 1.50)); R = random.Random(3)
        cbox(fr, 'f_black', (X - 0.006, 0.03, 0.47), (X + 0.006, 0.055, 1.52), 0.002); cbox(fr, 'f_black', (X - 0.006, W - 0.26, 0.47), (X + 0.006, W - 0.235, 1.52), 0.002)
        for t in range(5):
            zz = 0.50 + 0.20 * t; fr.box('f_white', (X + 0.001, 0.055, zz - 0.018), (X + 0.004, W - 0.26, zz + 0.004))
            for k in range(5):
                v = 0.115 + 0.115 * k; g = ('g_p_red', 'g_p_yellow', 'g_p_blue', 'g_p_green', 'g_p_orange', 'g_c_pink', 'g_p_purple', 'g_c_teal')[(t * 3 + k * 5) % 8]
                f = Frame(*fr((X + 0.010, v, zz + 0.006)), 0.5 * math.pi); bag = [(-0.043, 0.0), (0.043, 0.0), (0.047, 0.02), (0.045, 0.13), (-0.045, 0.13), (-0.047, 0.02)]; prism(f, g, bag, -0.006, 0.006, 0.005); f.box('g_c_paper', (-0.034, -0.0075, 0.045), (0.034, -0.0068, 0.085))
        quad('g_glass', *[fr(p) for p in ((X + 0.022, 0.05, 0.49), (X + 0.022, W - 0.255, 0.49), (X + 0.022, W - 0.255, 1.51), (X + 0.022, 0.05, 1.51))])
    cbox(fr, 'f_black', (X - 0.004, W - 0.21, 0.72), (X + 0.012, W - 0.03, 1.62), 0.006); px(fr, 'keypad', X + 0.0125, W - 0.185, W - 0.055, 1.10, 1.24, 1); px(fr, 'card', X + 0.0125, W - 0.19, W - 0.05, 1.28, 1.58, 1)
    cbox(fr, 'g_brushed_u', (X + 0.010, W - 0.19, 0.88), (X + 0.018, W - 0.05, 1.05), 0.003); fr.box('f_black', (X + 0.0175, W - 0.16, 0.99), (X + 0.019, W - 0.08, 1.0)); spin(fr, 'g_brushed_c', X + 0.02, W - 0.12, [(0.0, 0.78), (0.035, 0.78), (0.045, 0.82), (0.040, 0.82), (0.0, 0.79)], 12)
    cbox(fr, 'f_black', (X - 0.004, 0.08, 0.14), (X + 0.014, W - 0.28, 0.36), 0.008); prism(fr, 'g_steel', [(X + 0.012, 0.35), (X + 0.030, 0.17), (X + 0.034, 0.17), (X + 0.018, 0.355)], 0.11, W - 0.31, 0.0)
    collide((BX1 + 0.06, y0, z), (x1, y1, z + 1.86))


def tyre_stack(x, y, n=3):
    fr = Frame(x, y, ASPH, 0.0); R = random.Random(9)
    for k in range(n):
        c = (R.uniform(-0.02, 0.02), R.uniform(-0.02, 0.02), 0.105 + 0.205 * k); turned(fr, 'g_black', c, [(0.20, -0.085), (0.24, -0.100), (0.30, -0.098), (0.318, -0.075), (0.322, 0.0), (0.318, 0.075), (0.30, 0.098), (0.24, 0.100), (0.20, 0.085), (0.19, 0.0), (0.20, -0.085)], 28, 'z')
        for i in range(28): a = TAU * i / 28; f = Frame(*fr(c), a); f.box('f_plastic', (0.317, -0.020, -0.070), (0.328, 0.018, -0.012)); f.box('f_plastic', (0.317, -0.002, 0.012), (0.328, 0.034, 0.070))


def paper_boards():
    """The day's special on its easel, the road's map on two posts, the opening hours by the door."""
    fr = Frame(-5.35, 2.75, WALK, 0.0)
    for s in (-1, 1):
        prism(fr, 'g_wood', [(s * 0.02, 1.12), (s * 0.05, 1.12), (s * 0.26, 0.0), (s * 0.22, 0.0)], -0.34, -0.30, 0.004); prism(fr, 'g_wood', [(s * 0.02, 1.12), (s * 0.05, 1.12), (s * 0.26, 0.0), (s * 0.22, 0.0)], 0.30, 0.34, 0.004)
        t = lambda zz, d=0.0: s * (0.05 + 0.21 * (1.12 - zz) / 1.12 + d)
        a, b = (0.16, 1.10); q = [(t(a, 0.002), -s * 0.30, a), (t(a, 0.002), s * 0.30, a), (t(b, 0.002), s * 0.30, b), (t(b, 0.002), -s * 0.30, b)]; printed(fr, 'special', *q)
    f = Frame(-5.0, 23.2, WALK, 0.0)
    for v in (-0.46, 0.46): cbox(f, 'g_wood', (-0.05, v - 0.045, 0.0), (0.05, v + 0.045, 2.02), 0.008)
    cbox(f, 'f_green', (-0.03, -0.415, 0.78), (0.03, 0.415, 1.90), 0.008); px(f, 'map', 0.0315, -0.38, 0.38, 0.84, 1.79, 1); px(f, 'map', -0.0315, -0.38, 0.38, 0.84, 1.79, -1); prism(Frame(-5.0, 23.2, WALK, 0.0), 'g_wood', [(-0.20, 1.98), (0.0, 2.12), (0.20, 1.98), (0.0, 2.08)], -0.60, 0.60, 0.0)

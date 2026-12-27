# Builds the POLICE STATION and the PRISON beside it (the place package levels/city/places/police_station/):
#   "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/police_station/make_police_station.py
# then  vibe_navbake levels/city/places/police_station  and  vibe_roadbake  (docs/ARCHITECTURE.md "The police station and the prison").
# Output (place.pkg, police.places and police.roads are kept by hand):
#   police.mesh        everything, one block per "<zone>.<material>[@<show metres>]" (tools/power/power_lib.py)
#   police_far.mesh    the same place in a few hundred triangles (what stands there from kilometres away)
#   police.col         colliders, lamps, roofs, the paving's pad, the no-grass box, the two insides' zones, and the
#                      ANCHORS for whoever writes behaviour (`anchor <name> x y z yaw`; engine/police_station.h reads them)
#   parking.col        the visitors' bays (`bay`: the packages' loader stands parked cars on them)
#   police.paint       bays, lane lines, words, the yard's court (engine/paint.h)
#   preview_*.png      pictures of the model (Blender's workbench; POLICE_NO_PREVIEW=1: none)
#
# THE PLOT: 160 m by 110 m, level, the origin at its CENTRE, the paving's top at +0.06. The model is DESIGNED with its
# road coming in from the design's south (x = 0, y = -55) and TURNED by quarter turns (TURN below) to where the road
# really comes from: a box stays a box. Design frame: X east, Y north, Z up; after the turn game x = X, y = Z, z = -Y.
#   west half: the police station (lobby, booking desk, three holding cells, garage of three bays), its visitors' strip
#              before it, its fenced car park behind it (ten bays, a sliding gate, a barrier), mast and flagpole
#   round all of it: a steel palisade on a plinth, a vehicle gate and a walkers' gate where the road comes in (open);
#              police.col `pfence` / `pgate` say where (for the tests)
#   east half: the prison - a wall with a fence and a wire coil on it, a gatehouse with a vehicle lock, a cell block of
#              two storeys (eight cells inside on the ground floor), a service block, an exercise yard with a court,
#              two watch towers, four floodlight masts
# The gates, the barriers and the cell doors are MODELLED OPEN: opening and shutting them is behaviour (code by the
# place's id), not this model's.
import bpy, math, os, random, sys

bpy.ops.wm.read_factory_settings(use_empty=True)
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.environ.get('POLICE_OUT') or os.path.join(ROOT, 'levels', 'city', 'places', 'police_station')
os.makedirs(OUT, exist_ok=True)
exec(open(os.path.join(ROOT, 'tools', 'power', 'power_lib.py')).read())
exec(open(os.path.join(ROOT, 'tools', 'paint', 'paint_lib.py')).read())
RNG = random.Random(112)
PREVIEWS = os.environ.get('POLICE_NO_PREVIEW') is None

TURN = 3                  # quarter turns counter-clockwise seen from above: the design's south (the road) points WEST in the world
HX, HY = 80.0, 55.0       # the plot's half sizes (design frame)
TOP = 0.06                # the paving's top
AS = TOP + 0.03           # the asphalt's top
FLR = TOP + 0.015         # a floor indoors
ANCHORS = []              # (name, x, y, z, fx, fy)
PARK = []                 # (x, y, fx, fy, toward): the visitors' bays
ZONES = []                # (set, lo, hi, metres): a set drawn only within that distance of its box
ROOM = [0]


def furniture(floor, show, mat):
    """tools/office/office_kit.py (chairs, screens, tables, small things of a desk) on this model's floor, in its materials."""
    def opt(x, y, ang, px, py, pz):
        c_, s_ = math.cos(ang), math.sin(ang)
        return (x + px * c_ - py * s_, y + px * s_ + py * c_, pz)
    ns = dict(math=math, random=random, Vector=Vector, TAU=TAU, F=floor, opt=opt, CHAIRS=[], KEYBOARDS=[], RNG=random.Random(5), collide=collide,
              WOOD='o_wood', STEEL='o_steel', CONC='o_concrete')
    ns['tri'] = lambda g, a, b, c, n=None: tri(mat[g], a, b, c, n, show)
    ns['quad'] = lambda g, a, b, c, d: (tri(mat[g], a, b, c, None, show), tri(mat[g], a, c, d, None, show))
    ns['box'] = lambda g, lo, hi, col=False: box(mat[g], lo, hi, col, True, True, show)
    ns['cyl'] = lambda g, p0, p1, r, seg=12, caps=True: cyl(mat[g], p0, p1, r, seg, caps, None, show)
    ns['screen'] = lambda a, b, c, d: ns['quad']('o_screen', a, b, c, d)
    exec(open(os.path.join(ROOT, 'tools', 'office', 'office_kit.py')).read(), ns)
    return ns


def rot2(x, y):
    for _ in range(TURN % 4): x, y = -y, x
    return x, y


def ROT(p):
    x, y = rot2(p[0], p[1])
    return (x, y, p[2])


_tri_plain = tri


def tri(g, a, b, c, n=None, show=0):      # (every helper of power_lib ends here: the turn is applied once)
    _tri_plain(g, ROT(a), ROT(b), ROT(c), None if n is None else [ROT(x) for x in n], show)


_text_plain = text


def text(g, *a, **k):
    # (white letters are a material of their own, `k_text`, `nolod`: among the other white things of a zone the engine's
    #  coarser index levels folded the strokes - the gate's second line read as scribble from 25 m)
    _text_plain('k_text' if g == 'k_white' else g, *a, **k)


def quv(g, pts, uvs, show=0):
    """A quad with its own texture coordinates (counter-clockwise from outside)."""
    P = [Vector(ROT(p)) for p in pts]
    fn = (P[1] - P[0]).cross(P[2] - P[0]).normalized()
    L = G.setdefault(gname(g, show), [])
    for i in (0, 1, 2, 0, 2, 3): L.append((P[i], fn, uvs[i]))


def anchor(name, x, y, fx, fy, z=TOP): ANCHORS.append((name, x, y, z, fx, fy))


def pp(x, y, z=AS): return pnt_b(ROT((x, y, z)))
def pyaw(fx, fy): return yaw_of(*rot2(fx, fy))


def prect(x0, y0, x1, y1, colour, z=AS, **o):
    a, b = rot2(x0, y0), rot2(x1, y1)
    p_rect(a[0], -a[1], b[0], -b[1], z, colour, **o)


def pline(a, b, w, colour, z=AS, **o): p_line(pp(a[0], a[1], z), pp(b[0], b[1], z), w, colour, **o)


# ================================================================== pieces
def rect(g, x0, y0, x1, y1, z, show=0, down=False):
    if down: quad(g, (x0, y1, z), (x1, y1, z), (x1, y0, z), (x0, y0, z), None, show)
    else: quad(g, (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), None, show)


def mbox(lo, hi, g, nx=0, px=0, ny=0, py=0, top=0, bot=None, show=0):
    """A box with a material a face (0: g; None: no face)."""
    x0, y0, z0 = [min(a, b) for a, b in zip(lo, hi)]; x1, y1, z1 = [max(a, b) for a, b in zip(lo, hi)]
    m = lambda v: g if v == 0 else v
    if m(top): quad(m(top), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), None, show)
    if m(bot): quad(m(bot), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0), None, show)
    if m(ny): quad(m(ny), (x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), None, show)
    if m(py): quad(m(py), (x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1), None, show)
    if m(px): quad(m(px), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1), None, show)
    if m(nx): quad(m(nx), (x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1), None, show)


def cbox(g, lo, hi, r, show=0, col=False, top=True):
    """A box with its upright edges bevelled by r."""
    x0, y0, z0 = [min(a, b) for a, b in zip(lo, hi)]; x1, y1, z1 = [max(a, b) for a, b in zip(lo, hi)]
    r = min(r, 0.49 * (x1 - x0), 0.49 * (y1 - y0))
    P = [(x0 + r, y0), (x1 - r, y0), (x1, y0 + r), (x1, y1 - r), (x1 - r, y1), (x0 + r, y1), (x0, y1 - r), (x0, y0 + r)]
    for i in range(8):
        a, b = P[i], P[(i + 1) % 8]
        quad(g, (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1), None, show)
    if top:
        for i in range(1, 7): tri(g, (P[0][0], P[0][1], z1), (P[i][0], P[i][1], z1), (P[i + 1][0], P[i + 1][1], z1), None, show)
    if col: collide((x0, y0, z0), (x1, y1, z1))


def PT(axis, s, o, z): return (s, o, z) if axis == 'x' else (o, s, z)


def face(g, axis, s0, s1, za, zb, o, side, show=0, uv=None):
    """An upright quad at `o` across the axis, seen from the side `side` (-1 / +1)."""
    a, b = (s0, s1) if (axis == 'x') == (side < 0) else (s1, s0)
    pts = [PT(axis, a, o, za), PT(axis, b, o, za), PT(axis, b, o, zb), PT(axis, a, o, zb)]
    if uv: quv(g, pts, uv, show)
    else: quad(g, pts[0], pts[1], pts[2], pts[3], None, show)


def abox(g, axis, s0, s1, o0, o1, z0, z1, show=0, col=False, see=False):
    lo, hi = PT(axis, s0, o0, z0), PT(axis, s1, o1, z1)
    box(g, lo, hi, False, True, True, show)
    if col: collide(lo, hi, see)


def bars(g, axis, o, s0, s1, z0, z1, pitch=0.11, show=80, col=True, rails=3):
    """Round-looking bars (square in section) from s0 to s1, flats across."""
    n = max(1, int(round((s1 - s0) / pitch)))
    for i in range(n + 1):
        s = s0 + (s1 - s0) * i / n
        lo, hi = PT(axis, s - 0.011, o - 0.011, z0), PT(axis, s + 0.011, o + 0.011, z1)
        box(g, lo, hi, False, False, False, show)
    for k in range(rails):
        z = z0 + (z1 - z0) * (k / (rails - 1) if rails > 1 else 0.5)
        z = min(max(z, z0 + 0.03), z1 - 0.03)
        abox(g, axis, s0, s1, o - 0.007, o + 0.007, z - 0.025, z + 0.025, show)
    if col: collide(PT(axis, s0, o - 0.03, z0), PT(axis, s1, o + 0.03, z1), True)


def window(axis, c, t, out, s0, s1, za, zb, kind, frame='k_frame', sill='k_sill', show=0):
    """What stands in a wall's opening: the pane 12 cm back from the outer face, its frame, a sill, perhaps bars."""
    o_out = c + out * t * 0.5
    o = o_out - out * 0.12
    barred = kind.startswith('bars_')
    if barred: kind = kind[5:]
    if kind == 'room':
        r = ROOM[0]; ROOM[0] += 1
        f = int(za // 3.3)
        quv('k_window', [PT(axis, a, o, z) for (a, z) in (((s0, za), (s1, za), (s1, zb), (s0, zb)) if (axis == 'x') == (out < 0) else ((s1, za), (s0, za), (s0, zb), (s1, zb)))],
            [(r * 0.5 + 0.03, f + 0.25), (r * 0.5 + 0.47, f + 0.25), (r * 0.5 + 0.47, f + 0.75), (r * 0.5 + 0.03, f + 0.75)])
    elif kind == 'glass':
        face('k_glass', axis, s0, s1, za, zb, o, out); face('k_glass', axis, s0, s1, za, zb, o, -out)
    else: face('k_pane', axis, s0, s1, za, zb, o, out)
    # the frame, proud of the pane toward the outside
    fo0, fo1 = min(o, o + out * 0.05), max(o, o + out * 0.05)
    fw = 0.05
    abox(frame, axis, s0, s1, fo0, fo1, za, za + fw, 200 if show == 0 else show); abox(frame, axis, s0, s1, fo0, fo1, zb - fw, zb, 200)
    abox(frame, axis, s0, s0 + fw, fo0, fo1, za, zb, 200); abox(frame, axis, s1 - fw, s1, fo0, fo1, za, zb, 200)
    if s1 - s0 > 1.3: abox(frame, axis, 0.5 * (s0 + s1) - 0.025, 0.5 * (s0 + s1) + 0.025, fo0, fo1, za, zb, 200)
    if kind == 'glass':      # (a frame inside too)
        gi0, gi1 = min(o, o - out * 0.04), max(o, o - out * 0.04)
        abox(frame, axis, s0, s1, gi0, gi1, za, za + fw, 80); abox(frame, axis, s0, s1, gi0, gi1, zb - fw, zb, 80)
    # the sill: a ledge 4 cm proud of the wall
    if sill and za > 0.3:
        so0, so1 = min(o, o_out + out * 0.04), max(o, o_out + out * 0.04)
        abox(sill, axis, s0 - 0.04, s1 + 0.04, so0, so1, za - 0.05, za, 200)
    if barred: bars('k_bar', axis, o_out - out * 0.03, s0 + 0.02, s1 - 0.02, za + 0.01, zb - 0.01, 0.13, 80, False, 2)


def wall(axis, c, a0, a1, z0, z1, t, gn, gp, ops=(), out=0, col=True, grev=None, see=False, frame='k_frame'):
    """A wall along `axis` at the other coordinate c, a0..a1; gn / gp: the material of its face on the negative / positive
    side (None: no face - a room nobody sees). ops: openings (s0, s1, za, zb[, window kind]); out: the outside's side."""
    grev = grev or gn or gp
    pieces = []; cur = a0
    for op in sorted(ops):
        s0, s1, za, zb = op[:4]
        if s0 > cur + 1e-4: pieces.append((cur, s0, z0, z1))
        if za > z0 + 1e-4: pieces.append((s0, s1, z0, za))
        if zb < z1 - 1e-4: pieces.append((s0, s1, zb, z1))
        cur = s1
        if len(op) > 4 and op[4]: window(axis, c, t, out, s0, s1, za, zb, op[4], frame)
        # the reveals of the opening
        for (s, sd) in ((s0, 1), (s1, -1)):
            pts = [PT(axis, s, c - t * 0.5, za), PT(axis, s, c + t * 0.5, za), PT(axis, s, c + t * 0.5, zb), PT(axis, s, c - t * 0.5, zb)]
            if (axis == 'x') != (sd > 0): pts.reverse()
            quad(grev, pts[0], pts[1], pts[2], pts[3])
    if cur < a1 - 1e-4: pieces.append((cur, a1, z0, z1))
    for (s0, s1, za, zb) in pieces:
        lo, hi = PT(axis, s0, c - t * 0.5, za), PT(axis, s1, c + t * 0.5, zb)
        if axis == 'x': mbox(lo, hi, grev, ny=gn, py=gp, nx=0 if s0 == a0 else None, px=0 if s1 == a1 else None, top=0 if zb == z1 else grev, bot=grev if za > z0 else None)
        else: mbox(lo, hi, grev, nx=gn, px=gp, ny=0 if s0 == a0 else None, py=0 if s1 == a1 else None, top=0 if zb == z1 else grev, bot=grev if za > z0 else None)
        if col: collide(lo, hi, see)


def coping(x0, y0, x1, y1, z, g='k_coping', w=0.38, h=0.07):
    """A metal capping round a parapet's top."""
    for (a, b) in (((x0 - 0.04, y0 - 0.04), (x1 + 0.04, y0 - 0.04 + w)), ((x0 - 0.04, y1 + 0.04 - w), (x1 + 0.04, y1 + 0.04)), ((x0 - 0.04, y0), (x0 - 0.04 + w, y1)), ((x1 + 0.04 - w, y0), (x1 + 0.04, y1))):
        box(g, (a[0], a[1], z), (b[0], b[1], z + h), False, True)


def band(x0, y0, x1, y1, z0, z1, g, d=0.04):
    """A course standing d proud of the four faces of a block."""
    box(g, (x0 - d, y0 - d, z0), (x1 + d, y0, z1), False, True); box(g, (x0 - d, y1, z0), (x1 + d, y1 + d, z1), False, True)
    box(g, (x0 - d, y0, z0), (x0, y1, z1), False, True); box(g, (x1, y0, z0), (x1 + d, y1, z1), False, True)


def lamp_post(x, y, h, dx, dy, light=True, col=True):
    cbox('k_galv', (x - 0.16, y - 0.16, TOP), (x + 0.16, y + 0.16, TOP + 0.5), 0.05)
    cyl('k_galv', (x, y, TOP + 0.5), (x, y, h), 0.075, 10, False, 0.05)
    beam('k_galv', (x, y, h - 0.05), (x + dx * 1.3, y + dy * 1.3, h + 0.1), 0.07, 0.07, 500)
    hx, hy = x + dx * 1.45, y + dy * 1.45
    box('k_galv', (hx - 0.32, hy - 0.32, h + 0.02), (hx + 0.32, hy + 0.32, h + 0.16), False, False, True, 500)
    rect('k_lamp', hx - 0.26, hy - 0.26, hx + 0.26, hy + 0.26, h + 0.015, 0, True)
    if light: LIGHTS.append((hx, hy, h - 0.1))
    if col: collide((x - 0.12, y - 0.12, TOP), (x + 0.12, y + 0.12, h))


def wall_lamp(axis, c, out, s, z, light=False):
    """A bulkhead lamp on a wall's face."""
    o0, o1 = min(c, c + out * 0.12), max(c, c + out * 0.12)
    abox('k_frame', axis, s - 0.16, s + 0.16, o0, o1, z, z + 0.1, 200)
    abox('k_lamp', axis, s - 0.13, s + 0.13, min(c + out * 0.02, c + out * 0.10), max(c + out * 0.02, c + out * 0.10), z - 0.08, z, 500)
    if light: LIGHTS.append(PT(axis, s, c + out * 0.5, z - 0.2))


def ceiling_lamp(x, y, z, strength=1.0, w=0.3):
    box('k_lamp_in', (x - w, y - w, z - 0.04), (x + w, y + w, z), False, True, False)
    LIGHTS_IN.append((x, y, z - 0.25, strength))


def boom(a, b):
    """A barrier's arm from its pivot a to its tip b (raised): white with red bands."""
    a, b = Vector(a), Vector(b)
    beam('k_white', a, b, 0.1, 0.08)
    for k in range(4):
        t0, t1 = (k + 0.3) / 4.4, (k + 0.8) / 4.4
        beam('k_red', a + (b - a) * t0, a + (b - a) * t1, 0.104, 0.084, 200)


def bollard(x, y, h=0.95, g='k_steel'):
    cyl(g, (x, y, TOP), (x, y, TOP + h), 0.08, 10, True, None, 200)
    cyl('k_yellow', (x, y, TOP + h - 0.22), (x, y, TOP + h - 0.10), 0.083, 10, False, None, 80)
    collide((x - 0.08, y - 0.08, TOP), (x + 0.08, y + 0.08, TOP + h))


def bench(x, y, along_x=True, L=1.8):
    ax = 'x' if along_x else 'y'
    s, o = (x, y) if along_x else (y, x)
    for k in range(4): abox('k_wood', ax, s - L / 2, s + L / 2, o - 0.22 + k * 0.12, o - 0.22 + k * 0.12 + 0.09, TOP + 0.42, TOP + 0.46, 80)
    for e in (-L / 2 + 0.15, L / 2 - 0.15): abox('k_steel', ax, s + e - 0.03, s + e + 0.03, o - 0.2, o + 0.2, TOP, TOP + 0.42, 80)
    lo, hi = PT(ax, s - L / 2, o - 0.22, TOP), PT(ax, s + L / 2, o + 0.22, TOP + 0.46)
    collide(lo, hi)


def bin_(x, y):
    cbox('k_steel', (x - 0.22, y - 0.22, TOP), (x + 0.22, y + 0.22, TOP + 0.8), 0.06, 200, True)
    box('k_black', (x - 0.14, y - 0.225, TOP + 0.55), (x + 0.14, y - 0.22, TOP + 0.68), False, False, False, 80)


def roller_door(axis, c, out, s0, s1, z0, z1, g='k_door'):
    """A roller door shut: ribbed slats, guides, a box over it."""
    n = int((z1 - z0) / 0.14)
    o = c - out * 0.10
    for i in range(n):
        za, zb = z0 + (z1 - z0) * i / n, z0 + (z1 - z0) * (i + 1) / n
        zm = 0.5 * (za + zb)
        a, b = (s0, s1) if (axis == 'x') == (out < 0) else (s1, s0)
        quad(g, PT(axis, a, o, za), PT(axis, b, o, za), PT(axis, b, o + out * 0.025, zm), PT(axis, a, o + out * 0.025, zm), None, 0)
        quad(g, PT(axis, a, o + out * 0.025, zm), PT(axis, b, o + out * 0.025, zm), PT(axis, b, o, zb), PT(axis, a, o, zb), None, 0)
    for s in (s0, s1): abox('k_steel', axis, s - 0.06, s + 0.06, min(c - out * 0.12, c + out * 0.03), max(c - out * 0.12, c + out * 0.03), z0, z1, 200)
    abox('k_steel', axis, s0 - 0.06, s1 + 0.06, min(c - out * 0.12, c + out * 0.05), max(c - out * 0.12, c + out * 0.05), z1, z1 + 0.3, 200)
    abox('k_yellow', axis, s0, s1, min(o, o + out * 0.04), max(o, o + out * 0.04), z0, z0 + 0.12, 200)


def door_panel(axis, c, out, s0, s1, z0, z1, g='k_door', handle=True):
    """A shut door standing 3 cm proud of a wall's face, its frame and handle."""
    o0, o1 = min(c, c + out * 0.03), max(c, c + out * 0.03)
    abox(g, axis, s0, s1, o0, o1, z0, z1, 0)
    f0, f1 = min(c, c + out * 0.05), max(c, c + out * 0.05)
    abox('k_frame', axis, s0 - 0.07, s0, f0, f1, z0, z1 + 0.07, 200); abox('k_frame', axis, s1, s1 + 0.07, f0, f1, z0, z1 + 0.07, 200); abox('k_frame', axis, s0, s1, f0, f1, z1, z1 + 0.07, 200)
    if handle: abox('k_galv', axis, s1 - 0.16, s1 - 0.06, min(c + out * 0.03, c + out * 0.08), max(c + out * 0.03, c + out * 0.08), z0 + 1.0, z0 + 1.04, 80)


def ac_unit(x, y, z, w=1.8, d=1.1, h=1.0):
    for (ex, ey) in ((x - w / 2 + 0.1, y - d / 2 + 0.1), (x + w / 2 - 0.1, y - d / 2 + 0.1), (x - w / 2 + 0.1, y + d / 2 - 0.1), (x + w / 2 - 0.1, y + d / 2 - 0.1)):
        box('k_steel', (ex - 0.04, ey - 0.04, z), (ex + 0.04, ey + 0.04, z + 0.2), False, False, False, 200)
    cbox('k_unit', (x - w / 2, y - d / 2, z + 0.2), (x + w / 2, y + d / 2, z + 0.2 + h), 0.05)
    for k in (-0.45, 0.45):
        disc('k_black', x + k, y, z + 0.2 + h + 0.006, 0.36, 16, 0.0, False, 200)
        disc('k_steel', x + k, y, z + 0.2 + h + 0.012, 0.40, 16, 0.36, False, 200)
    for k in range(6): box('k_frame', (x - w / 2 + 0.1, y - d / 2 - 0.012, z + 0.35 + k * 0.13), (x + w / 2 - 0.1, y - d / 2, z + 0.41 + k * 0.13), False, False, False, 80)


def vent(x, y, z, r=0.16, h=0.7):
    cyl('k_galv', (x, y, z), (x, y, z + h), r, 10, False, None, 500)
    cyl('k_galv', (x, y, z + h), (x, y, z + h + 0.12), r * 1.7, 10, True, r * 0.6, 500)


def fence(a, b, H=2.4, zone_name=None, opening=None, barbed=True, coil=False):
    """A welded mesh fence from a to b (design frame, axis-aligned): posts, rails, mesh, three strands on top."""
    if zone_name: zone(zone_name)
    (xa, ya), (xb, yb) = a, b
    L = math.hypot(xb - xa, yb - ya); ux, uy = (xb - xa) / L, (yb - ya) / L
    runs = [(0.0, L)] if not opening else [(0.0, opening[0]), (opening[1], L)]
    z0 = TOP
    for (s0, s1) in runs:
        if s1 - s0 < 0.4: continue
        P = lambda s, z: (xa + ux * s, ya + uy * s, z)
        m = max(1, int(round((s1 - s0) / 3.0)))
        for i in range(m + 1):
            x, y, _ = P(s0 + (s1 - s0) * i / m, 0)
            box('k_galv', (x - 0.04, y - 0.04, z0), (x + 0.04, y + 0.04, z0 + H), False, False, True, 0)
            if barbed: beam('k_galv', (x, y, z0 + H), (x - uy * 0.3, y + ux * 0.3, z0 + H + 0.4), 0.03, None, 200)
        for h in (0.1, H - 0.05): beam('k_galv', P(s0, z0 + h), P(s1, z0 + h), 0.04, None, 500, False)
        nv = int((s1 - s0) / 0.4)
        for i in range(nv + 1):
            s = s0 + (s1 - s0) * i / max(nv, 1)
            quad2('k_wire', P(s - 0.007, z0 + 0.1), P(s + 0.007, z0 + 0.1), P(s + 0.007, z0 + H - 0.05), P(s - 0.007, z0 + H - 0.05), 150)
        for k in range(int(H / 0.3)):
            h = 0.25 + k * 0.3
            quad2('k_wire', P(s0, z0 + h), P(s1, z0 + h), P(s1, z0 + h + 0.012), P(s0, z0 + h + 0.012), 200)
        if barbed:
            for k in range(3):
                f = (k + 1) / 3.0
                a3 = (xa + ux * s0 - uy * 0.3 * f, ya + uy * s0 + ux * 0.3 * f, z0 + H + 0.4 * f); b3 = (xa + ux * s1 - uy * 0.3 * f, ya + uy * s1 + ux * 0.3 * f, z0 + H + 0.4 * f)
                quad2('k_wire', a3, b3, (b3[0], b3[1], b3[2] + 0.012), (a3[0], a3[1], a3[2] + 0.012), 200)
        k0, k1 = P(s0, 0), P(s1, 0)
        collide((min(k0[0], k1[0]) - 0.05, min(k0[1], k1[1]) - 0.05, z0), (max(k0[0], k1[0]) + 0.05, max(k0[1], k1[1]) + 0.05, z0 + H + (0.4 if barbed else 0.0)), True)


def coil_run(a, b, z, r=0.28, pitch=0.36):
    """A razor wire coil along a wall's top: rings of flat tape."""
    (xa, ya), (xb, yb) = a, b
    L = math.hypot(xb - xa, yb - ya); ux, uy = (xb - xa) / L, (yb - ya) / L
    n = int(L / pitch)
    for i in range(n):
        s = (i + 0.5) * L / n
        c = Vector((xa + ux * s, ya + uy * s, z + r))
        t = Vector((ux, uy, 0.0)); sd = Vector((-uy, ux, 0.0)); up = Vector((0, 0, 1))
        lean = t * (0.18 if i % 2 else -0.18)
        for k in range(8):
            a0, a1 = TAU * k / 8, TAU * (k + 1) / 8
            p0 = c + sd * (r * math.cos(a0)) + up * (r * math.sin(a0)) + lean * math.cos(a0)
            p1 = c + sd * (r * math.cos(a1)) + up * (r * math.sin(a1)) + lean * math.cos(a1)
            quad2('k_wire', p0 - t * 0.012, p0 + t * 0.012, p1 + t * 0.012, p1 - t * 0.012, 150)


def sign_board(axis, c, out, s0, s1, z0, z1, words, g_bg, g_fg, h, show=0, frame=True):
    """A board on a wall's face with letters on it (read from outside)."""
    o0, o1 = min(c, c + out * 0.08), max(c, c + out * 0.08)
    abox(g_bg, axis, s0, s1, o0, o1, z0, z1, show)
    right = PT(axis, 1.0, 0.0, 0.0) if (axis == 'x') == (out < 0) else PT(axis, -1.0, 0.0, 0.0)
    outv = PT(axis, 0.0, out, 0.0)
    org = PT(axis, 0.5 * (s0 + s1), c + out * 0.085, 0.5 * (z0 + z1) - 0.5 * h)
    text(g_fg, words, org, right, (0, 0, 1), h, 200 if show == 0 else show, 0.15, True, outv)


def cell_fit(x0, y0, x1, y1, bunk_side, back_side, double=False):
    """A cell's furniture: a bunk along one side wall, the steel toilet and basin in the far corner, a shelf.
    bunk_side: -1 west / +1 east; back_side: -1 the back wall is south / +1 north."""
    bx0, bx1 = (x0 + 0.08, x0 + 0.88) if bunk_side < 0 else (x1 - 0.88, x1 - 0.08)
    by0, by1 = (y1 - 2.1, y1 - 0.1) if back_side > 0 else (y0 + 0.1, y0 + 2.1)
    for lvl in ((0.42, 1.45) if double else (0.42,)):
        box('k_bunk', (bx0, by0, FLR + lvl - 0.05), (bx1, by1, FLR + lvl), False, True, True, 80)
        cbox('k_mattress', (bx0 + 0.04, by0 + 0.04, FLR + lvl), (bx1 - 0.04, by1 - 0.04, FLR + lvl + 0.11), 0.05, 80)
        py = by1 - 0.5 if back_side > 0 else by0 + 0.1
        cbox('k_pillow', (bx0 + 0.12, py, FLR + lvl + 0.11), (bx1 - 0.12, py + 0.4, FLR + lvl + 0.2), 0.08, 80)
    for (ex, ey) in ((bx0 + 0.03, by0 + 0.03), (bx1 - 0.03, by0 + 0.03), (bx0 + 0.03, by1 - 0.03), (bx1 - 0.03, by1 - 0.03)):
        box('k_bunk', (ex - 0.025, ey - 0.025, FLR), (ex + 0.025, ey + 0.025, FLR + (1.75 if double else 0.42)), False, False, True, 80)
    collide((bx0, by0, FLR), (bx1, by1, FLR + 0.53))
    # the toilet and basin unit: stainless steel, in the corner away from the bunk at the back wall
    tx = x1 - 0.55 if bunk_side < 0 else x0 + 0.55
    ty = y1 - 0.38 if back_side > 0 else y0 + 0.38
    cbox('k_galv', (tx - 0.2, ty - 0.28, FLR), (tx + 0.2, ty + 0.28, FLR + 0.4), 0.07, 80, True)
    disc('k_black', tx, ty, FLR + 0.405, 0.13, 12, 0.0, False, 80)
    cbox('k_galv', (tx - 0.2, ty + (0.1 if back_side > 0 else -0.28), FLR + 0.4), (tx + 0.2, ty + (0.28 if back_side > 0 else -0.1), FLR + 0.9), 0.04, 80)
    # a shelf on the wall opposite the bunk
    sx0, sx1 = (x1 - 0.32, x1 - 0.02) if bunk_side < 0 else (x0 + 0.02, x0 + 0.32)
    sy = 0.5 * (y0 + y1)
    box('k_bunk', (sx0, sy - 0.45, FLR + 0.74), (sx1, sy + 0.45, FLR + 0.78), False, True, True, 80)


# ================================================================== the ground
def ground():
    zone('ground')
    rect('k_slab', -HX, -HY, HX, HY, TOP)
    for (a, b) in (((-HX, -HY), (HX, -HY)), ((HX, -HY), (HX, HY)), ((HX, HY), (-HX, HY)), ((-HX, HY), (-HX, -HY))):
        quad('k_conc', (a[0], a[1], -0.9), (b[0], b[1], -0.9), (b[0], b[1], TOP), (a[0], a[1], TOP))
    z = AS
    for (x0, y0, x1, y1) in ((-3.5, -HY, 3.5, 44.0),              # the spine from the public road
                             (-66.0, -33.0, -3.5, -27.0),          # the forecourt's aisle
                             (-62.0, -27.0, -36.0, -21.6),         # the visitors' bays
                             (-75.6, 12.4, -8.4, 49.6),            # the police car park
                             (-45.6, 4.4, -8.4, 12.4),             # ... and behind the station's east half
                             (-8.4, 25.6, -3.5, 32.4),             # the gate's lane
                             (3.5, 1.0, 10.0, 8.0)):               # the prison's lane
        rect('k_asphalt', x0, y0, x1, y1, z)
    # the plaza before the station: pavers, a kerb round it
    rect('k_paver', -58.0, -21.6, -30.0, -12.0, TOP + 0.02)
    rect('k_paver', -8.4, -27.0, -3.5, 1.0, TOP + 0.02)             # a footway along the spine's west side ... to the gate
    rect('k_paver', 3.5, 8.0, 10.0, 14.0, TOP + 0.02)               # ... and before the gatehouse's door
    for (x0, y0, x1, y1) in ((-62.2, -21.75, -35.8, -21.6), (-66.0, -33.15, -3.5, -33.0), (3.5, 0.85, 10.0, 1.0), (3.5, 8.0, 10.0, 8.15)):
        box('k_kerb', (x0, y0, TOP), (x1, y1, TOP + 0.13), False, False, True, 200)
    # ---- paint
    w = 0.12
    pline((0.0, -HY + 1.0), (0.0, 0.0), w, 'white', dash=(3.0, 3.0))
    for s in (-1, 1): pline((s * 3.2, -HY), (s * 3.2, -33.0 if s < 0 else 1.0), w, 'white')
    pline((3.2, 8.0), (3.2, 44.0), w, 'white'); pline((-3.2, -27.0), (-3.2, 25.6), w, 'white'); pline((-3.2, 32.4), (-3.2, 44.0), w, 'white')
    # the way out onto the public road: a stop line on the leaving lane
    pline((-3.3, -HY + 1.2), (-0.1, -HY + 1.2), 0.4, 'white')
    p_text(pp(-1.75, -HY + 4.5), pyaw(0, -1), 1.6, 'white', 'STOP')
    p_arrow(pp(1.75, -46.0), pyaw(0, 1), 'ahead', 3.0, 'white')
    # the visitors' strip: nine bays of 2.8 m, nose north
    for i in range(10): pline((-61.6 + i * 2.8, -26.8), (-61.6 + i * 2.8, -21.9), w, 'white')
    for i in range(9): PARK.append((-60.2 + i * 2.8, -24.3, 0.0, 1.0, 1.0))
    p_text(pp(-49.0, -29.2), pyaw(0, 1), 1.1, 'white', 'VISITORS')
    pline((-66.0, -30.0), (-3.5, -30.0), w, 'white', dash=(2.0, 4.0))
    p_arrow(pp(-12.0, -28.5), pyaw(-1, 0), 'ahead', 2.4, 'white'); p_arrow(pp(-20.0, -31.5), pyaw(1, 0), 'ahead', 2.4, 'white')
    # the police car park: ten bays along the north fence, nose north; a yellow box before the garage; the gate
    for i in range(11): pline((-70.8 + i * 2.8, 43.6), (-70.8 + i * 2.8, 49.3), w, 'white')
    pline((-70.8, 43.6), (-42.8, 43.6), w, 'white', dash=(1.0, 1.0))
    for i in range(10):
        x = -69.4 + i * 2.8
        anchor('police_bay_%d' % i, x, 46.6, 0.0, 1.0, AS)
        p_text(pp(x, 44.6), pyaw(0, 1), 0.7, 'white', '%d' % (i + 1))
    p_text(pp(-56.8, 41.6), pyaw(0, 1), 1.0, 'white', 'POLICE VEHICLES ONLY')
    p_hatch([pp(-61.5, 12.3), pp(-46.5, 12.3), pp(-46.5, 17.5), pp(-61.5, 17.5)], 0.15, 1.0, 45.0, 'yellow')
    p_polyline([pp(-61.5, 12.3), pp(-46.5, 12.3), pp(-46.5, 17.5), pp(-61.5, 17.5), pp(-61.5, 12.3)], 0.12, 'yellow')
    pline((-11.0, 25.9), (-11.0, 28.9), 0.4, 'white')                 # the stop line before the gate, going out
    pline((-8.4, 29.0), (-3.5, 29.0), w, 'white')
    p_arrow(pp(-14.0, 30.5), pyaw(-1, 0), 'ahead', 2.2, 'white'); p_arrow(pp(-17.0, 27.4), pyaw(1, 0), 'ahead', 2.2, 'white')
    # the prison's lane
    pline((7.0, 1.3), (7.0, 4.5), 0.4, 'white')
    p_text(pp(5.6, 2.9), pyaw(1, 0), 0.9, 'white', 'STOP')
    pline((3.5, 4.5), (10.0, 4.5), w, 'white')


# ================================================================== the police station
SX0, SX1, SY0, SY1 = -62.0, -26.0, -12.0, 4.0
LBX0, LBX1 = -50.0, -38.0
F1, F2, PAR = 3.6, 7.2, 7.9
CELLS_S = [(-37.85, -34.1), (-34.1, -30.2), (-30.2, -26.3)]


def station():
    T = 0.3
    zone('station')
    W = lambda a, b: (a, b, 0.95, 2.65, 'room')
    U = lambda a, b: (a, b, 4.55, 6.35, 'room')
    # ---- the ground floor's outer walls (brick on a dark plinth), the upper floor's (cladding) with the parapet
    wall('x', SY0 + 0.15, SX0, LBX0, 0.0, F1, T, 'k_brick', None, [W(-60.5, -58.5), W(-57.0, -55.0), W(-53.5, -51.5)], -1)
    wall('x', SY0 + 0.15, LBX1, SX1, 0.0, F1, T, 'k_brick', 'k_wall', [(-36.3, -34.7, 1.3, 2.6, 'glass'), (-32.8, -31.2, 1.3, 2.6, 'glass'), (-29.3, -27.7, 1.3, 2.6, 'glass')], -1)
    wall('x', SY0 + 0.15, SX0, LBX0, F1, PAR, T, 'k_clad', None, [U(-60.5, -58.5), U(-57.0, -55.0), U(-53.5, -51.5)], -1)
    wall('x', SY0 + 0.15, LBX1, SX1, F1, PAR, T, 'k_clad', None, [U(-36.5, -34.5), U(-33.0, -31.0), U(-29.5, -27.5)], -1)
    wall('y', SX0 + 0.15, SY0, SY1, 0.0, F1, T, 'k_brick', None, [W(-10.0, -8.0), W(-5.0, -3.0), W(0.0, 2.0)], -1)
    wall('y', SX0 + 0.15, SY0, SY1, F1, PAR, T, 'k_clad', None, [U(-10.0, -8.0), U(-5.0, -3.0), U(0.0, 2.0)], -1)
    wall('y', SX1 - 0.15, SY0, SY1, 0.0, F1, T, 'k_wall', 'k_brick', [W(-3.5, -1.5), W(0.5, 2.5)], 1)
    wall('y', SX1 - 0.15, SY0, SY1, F1, PAR, T, None, 'k_clad', [U(-10.0, -8.0), U(-5.0, -3.0), U(0.0, 2.0)], 1)
    wall('x', SY1 - 0.15, SX0, SX1, 0.0, F1, T, None, 'k_brick', [W(-43.5, -41.5), W(-38.5, -36.5)], 1)
    wall('x', SY1 - 0.15, SX0, SX1, F1, PAR, T, None, 'k_clad', [U(-60.5, -58.5), U(-55.5, -53.5), U(-50.5, -48.5), U(-43.5, -41.5), U(-38.5, -36.5), U(-33.5, -31.5), U(-29.5, -27.5)], 1)
    band(SX0, SY0, SX1, SY1, 0.0, 0.5, 'k_plinth', 0.03)
    band(SX0, SY0, SX1, SY1, F1 - 0.12, F1 + 0.13, 'k_band', 0.05)
    coping(SX0, SY0, SX1, SY1, PAR)
    rect('k_roof', SX0 + T, SY0 + T, SX1 - T, SY1 - T, F2)
    SHELTERS.append((SX0, SY0, SX1, SY1, PAR))
    # the staff door at the back (shut), a lamp over it; downpipes
    door_panel('x', SY1, 1, -31.0, -30.0, TOP, TOP + 2.1, 'k_door')
    wall_lamp('x', SY1, 1, -30.5, 2.6, True)
    for (x, y) in ((SX0 - 0.07, SY0 + 0.6), (SX1 + 0.07, SY0 + 0.6), (SX1 + 0.07, SY1 - 0.6)): cyl('k_galv', (x, y, 0.1), (x, y, PAR - 0.2), 0.05, 8, False, None, 200)
    # ---- the entrance bay: a dark panelled front 60 cm proud, taller than the rest, glazed below, the sign on it
    wall('x', SY0 - 0.3, LBX0, LBX1, 0.0, 3.0, 0.6, 'k_panel', 'k_wall', [(-49.4, -38.6, 0.0, 3.0)], -1, False)
    wall('x', SY0 - 0.3, LBX0, LBX1, 3.0, PAR + 0.5, 0.6, 'k_panel', None, [(-48.5, -39.5, 4.6, 6.5)], -1, False)
    coping(LBX0, SY0 - 0.6, LBX1, SY0 + 0.3, PAR + 0.5)
    collide((LBX0, SY0 - 0.6, 0.0), (-49.4, SY0, PAR)); collide((-38.6, SY0 - 0.6, 0.0), (LBX1, SY0, PAR)); collide((LBX0, SY0 - 0.6, 3.0), (LBX1, SY0, PAR))
    for k in range(4):      # the upper window: four shader rooms between fins
        a = -48.5 + k * 2.25
        window('x', SY0 - 0.3, 0.6, -1, a + 0.04, a + 2.21, 4.6, 6.5, 'room', 'k_frame', None)
    sign_board('x', SY0 - 0.6, -1, -47.6, -40.4, 3.32, 4.3, 'POLICE', 'k_sign_b', 'k_letters', 0.62)
    # the glazing: mullions 1.55 m apart, a transom at 2.5 m; the two sliding leaves stand open behind the fixed panes
    gy = SY0 - 0.36
    xs = [-49.4, -47.85, -46.3, -45.2, -42.8, -41.7, -40.15, -38.6]
    for i, x in enumerate(xs): box('k_frame', (x - 0.03, gy - 0.04, TOP), (x + 0.03, gy + 0.04, 3.0), False, False, False, 0)
    box('k_frame', (-49.4, gy - 0.04, 2.5), (-38.6, gy + 0.04, 2.58)); box('k_frame', (-49.4, gy - 0.04, TOP), (-45.2, gy + 0.04, TOP + 0.1)); box('k_frame', (-42.8, gy - 0.04, TOP), (-38.6, gy + 0.04, TOP + 0.1))
    box('k_frame', (-45.2, gy - 0.1, 2.58), (-42.8, gy + 0.1, 2.8))      # the doors' gear
    for (a, b) in zip(xs[:-1], xs[1:]):
        quad2('k_glass', (a + 0.03, gy, 2.58), (b - 0.03, gy, 2.58), (b - 0.03, gy, 3.0), (a + 0.03, gy, 3.0))
        if (a, b) == (-45.2, -42.8): continue
        quad2('k_glass', (a + 0.03, gy, TOP + 0.1), (b - 0.03, gy, TOP + 0.1), (b - 0.03, gy, 2.5), (a + 0.03, gy, 2.5))
    collide((-49.4, gy - 0.04, TOP), (-45.2, gy + 0.04, 3.0), True); collide((-42.8, gy - 0.04, TOP), (-38.6, gy + 0.04, 3.0), True)
    for (a, b) in ((-46.38, -45.22), (-42.78, -41.62)):
        quad2('k_glass', (a, gy + 0.09, TOP + 0.03), (b, gy + 0.09, TOP + 0.03), (b, gy + 0.09, 2.5), (a, gy + 0.09, 2.5))
        for x in (a, b): box('k_frame', (x - 0.02, gy + 0.07, TOP + 0.03), (x + 0.02, gy + 0.11, 2.5), False, False, False, 80)
    # ---- the canopy: a slab on two steel posts, a blue fascia, lamps under it; the blue lamp by the door
    cx0, cx1, cy0, cy1 = -47.4, -40.6, -16.4, SY0 - 0.6
    cbox('k_panel', (cx0, cy0, 2.95), (cx1, cy1, 3.2), 0.12)
    rect('k_white', cx0 + 0.1, cy0 + 0.1, cx1 - 0.1, cy1, 2.95, 0, True)
    box('k_sign_b', (cx0 - 0.01, cy0 - 0.012, 3.0), (cx1 + 0.01, cy0 + 0.1, 3.15), False, False, False, 200)
    for x in (cx0 + 0.45, cx1 - 0.45):
        cyl('k_galv', (x, cy0 + 0.45, TOP), (x, cy0 + 0.45, 2.95), 0.07, 10, False)
        cbox('k_steel', (x - 0.14, cy0 + 0.31, TOP), (x + 0.14, cy0 + 0.59, TOP + 0.12), 0.04, 200)
        collide((x - 0.08, cy0 + 0.37, TOP), (x + 0.08, cy0 + 0.53, 2.95))
    for x in (-45.7, -44.0, -42.3):
        box('k_lamp_can', (x - 0.3, -14.9, 2.93), (x + 0.3, -14.3, 2.95), False, True, False, 200)
    LIGHTS.append((-44.0, -14.6, 2.7))
    SHELTERS.append((cx0, cy0, cx1, cy1, 3.2))
    beam('k_galv', (-49.0, SY0 - 0.6, 2.55), (-49.0, SY0 - 1.0, 2.55), 0.04, None, 200)
    ball('k_lamp_b', (-49.0, SY0 - 1.0, 2.38), 0.17, 10, 6, 1.15, 500)
    cyl('k_galv', (-49.0, SY0 - 1.0, 2.55), (-49.0, SY0 - 1.0, 2.6), 0.1, 10, True, None, 200)
    # ---- the roof: a plant room, three air handlers, ducts, vents, a dish and whips
    zone('station_roof')
    wall('x', -1.0, -36.0, -31.0, F2, F2 + 2.5, 0.2, 'k_clad_d', None, (), -1, False); wall('x', 2.0, -36.0, -31.0, F2, F2 + 2.5, 0.2, None, 'k_clad_d', (), 1, False)
    wall('y', -36.0, -1.1, 2.1, F2, F2 + 2.5, 0.2, 'k_clad_d', None, (), -1, False); wall('y', -31.0, -1.1, 2.1, F2, F2 + 2.5, 0.2, None, 'k_clad_d', (), 1, False)
    box('k_roof', (-36.2, -1.2, F2 + 2.5), (-30.8, 2.2, F2 + 2.62), False, False, True)
    door_panel('x', -1.1, -1, -34.6, -33.7, F2 + 0.05, F2 + 2.05, 'k_door')
    for k in range(7): box('k_frame', (-33.2, -1.115, F2 + 0.6 + k * 0.16), (-31.6, -1.1, F2 + 0.7 + k * 0.16), False, False, False, 200)
    for x in (-57.0, -53.0, -44.5): ac_unit(x, -4.0, F2)
    beam('k_galv', (-57.0, -3.2, F2 + 0.75), (-57.0, 1.0, F2 + 0.75), 0.5, 0.4, 500); beam('k_galv', (-57.0, 1.0, F2 + 0.75), (-36.1, 1.0, F2 + 0.75), 0.5, 0.4, 500)
    for x in (-52.0, -47.0, -42.0): box('k_steel', (x - 0.05, 0.9, F2), (x + 0.05, 1.1, F2 + 0.55), False, False, False, 200)
    for (x, y) in ((-48.0, -8.5), (-40.0, 1.9), (-29.0, -8.0), (-60.0, 2.0)): vent(x, y, F2)
    cyl('k_galv', (-33.5, 0.5, F2 + 2.62), (-33.5, 0.5, F2 + 4.4), 0.04, 8, False, None, 500)
    disc('k_white', -33.5, 0.42, F2 + 3.7, 0.5, 16, 0.0, False, 500)
    lathe('k_white', -33.5, 0.5, [(0.02, F2 + 3.2), (0.3, F2 + 3.3), (0.48, F2 + 3.5)], 14, False, 0.0, TAU, 500)
    for x in (-35.4, -31.6): cyl('k_steel', (x, 1.8, F2 + 2.62), (x, 1.8, F2 + 6.0), 0.02, 6, False, None, 500)
    # ---- the garage wing: three roller doors to the car park
    zone('garage')
    GX0, GX1, GY0, GY1, GH = SX0, -46.0, SY1, 12.0, 4.9
    wall('y', GX0 + 0.15, GY0, GY1, 0.0, GH, T, 'k_brick', None, (), -1)
    wall('y', GX1 - 0.15, GY0, GY1, 0.0, GH, T, None, 'k_brick', [(6.5, 8.5, 1.4, 2.6, 'room')], 1)
    wall('x', GY1 - 0.15, GX0, GX1, 0.0, GH, T, None, 'k_brick', [(-61.0, -57.0, 0.0, 3.5), (-56.0, -52.0, 0.0, 3.5), (-51.0, -47.0, 0.0, 3.5)], 1, False)
    collide((GX0, GY1 - 0.3, 0.0), (GX1, GY1, GH))
    band(GX0, GY0, GX1, GY1, 0.0, 0.5, 'k_plinth', 0.03)
    box('k_band', (GX0 - 0.05, GY1, 3.8), (GX1 + 0.05, GY1 + 0.05, 4.25), False, False, True)
    coping(GX0, GY0, GX1, GY1, GH)
    rect('k_roof', GX0 + T, GY0, GX1 - T, GY1 - T, GH - 0.6)
    SHELTERS.append((GX0, GY0, GX1, GY1, GH))
    for i, xc in enumerate((-59.0, -54.0, -49.0)):
        roller_door('x', GY1, 1, xc - 2.0, xc + 2.0, TOP, 3.5)
        text('k_white', '%d' % (i + 1), (xc, GY1 + 0.062, 3.9), (-1, 0, 0), (0, 0, 1), 0.3, 200, 0.16, True, (0, 1, 0))
        wall_lamp('x', GY1, 1, xc, 4.5, i == 1)
        anchor('garage_bay_%d' % i, xc, 16.0, 0.0, -1.0, AS)
    for x in (-61.5, -56.5, -51.5, -46.5): bollard(x, GY1 + 0.55)
    ac_unit(-58.0, 8.0, GH - 0.6, 1.4, 1.0, 0.8); vent(-50.0, 8.5, GH - 0.6)

    # ---- inside (drawn within 70 m): the lobby, the booking desk, the corridor, three holding cells
    zone('st_in')
    rect('k_floor', LBX0, SY0, LBX1, -4.0, FLR); rect('k_floor', LBX1, SY0 + T, SX1 - T, -5.9, FLR)
    rect('k_floor', -49.4, SY0 - 0.4, -38.6, SY0, FLR); rect('k_ceil', -49.4, SY0 - 0.4, -38.6, SY0, 3.0, 0, True)
    rect('k_floor', -45.2, SY0 - 0.6, -42.8, SY0 - 0.4, FLR)                 # the threshold
    rect('k_ceil', LBX0, SY0, LBX1, -4.0, 3.0, 0, True); rect('k_ceil', LBX1, SY0 + T, SX1 - T, -5.9, 3.0, 0, True)
    wall('y', LBX0 - 0.075, SY0, -4.0, 0.0, 3.0, 0.15, None, 'k_wall', (), 0)
    wall('x', -4.0 + 0.075, LBX0, LBX1, 0.0, 3.0, 0.15, 'k_wall', None, (), 0)
    wall('y', LBX1 - 0.075, SY0, -4.0, 0.0, 3.0, 0.15, 'k_wall', 'k_wall', [(-11.5, -9.9, 0.0, 2.3)], 0)
    wall('x', -5.9 + 0.075, LBX1, SX1 - T, 0.0, 3.0, 0.15, 'k_wall', None, (), 0)
    for x in (-34.1, -30.2): wall('y', x, -9.65, -5.9, 0.0, 3.0, 0.12, 'k_wall', 'k_wall', (), 0)
    # a dark skirting, a blue stripe at desk height on the lobby's walls
    for (ax, c, out, a, b) in (('y', LBX0, 1, SY0, -4.0), ('x', -4.0, -1, LBX0, LBX1)):
        abox('k_plinth', ax, a, b, min(c, c + out * 0.015), max(c, c + out * 0.015), FLR, FLR + 0.12, 80)
        abox('k_sign_m', ax, a, b, min(c, c + out * 0.012), max(c, c + out * 0.012), 1.05, 1.2, 80)
    # the booking desk: a counter across the lobby 2.6 m before its back wall, a glass screen on it, the way round at its east end
    dx0, dx1, dy0, dy1 = -49.9, -41.2, -7.3, -6.5
    cbox('k_desk', (dx0, dy0 + 0.06, FLR), (dx1, dy1, FLR + 1.06), 0.04)
    box('k_sign_m', (dx0, dy0 + 0.045, FLR + 0.62), (dx1 - 0.04, dy0 + 0.06, FLR + 0.82), False, False, False, 80)
    cbox('k_desk_top', (dx0, dy0 - 0.06, FLR + 1.06), (dx1 + 0.06, dy1 + 0.06, FLR + 1.11), 0.05)
    box('k_desk_top', (dx0, dy1 - 0.5, FLR + 0.72), (dx1, dy1 + 0.25, FLR + 0.75), False, True, True, 80)      # the officer's worktop
    collide((dx0, dy0, FLR), (dx1, dy1, FLR + 1.11))
    for x in (-49.6, -47.5, -45.4, -43.3, -41.3): box('k_galv', (x - 0.02, -6.92, FLR + 1.11), (x + 0.02, -6.88, FLR + 2.05), False, False, True, 80)
    box('k_galv', (-49.6, -6.92, FLR + 2.03), (-41.3, -6.88, FLR + 2.07), False, False, True, 80)
    for (a, b) in ((-49.58, -47.52), (-47.48, -45.42), (-43.28, -41.32)): quad2('k_glass', (a, -6.9, FLR + 1.11), (b, -6.9, FLR + 1.11), (b, -6.9, FLR + 2.03), (a, -6.9, FLR + 2.03))
    quad2('k_glass', (-45.38, -6.9, FLR + 1.45), (-43.32, -6.9, FLR + 1.45), (-43.32, -6.9, FLR + 2.03), (-45.38, -6.9, FLR + 2.03))      # (the hatch one speaks through is open below)
    collide((-49.6, -6.93, FLR + 1.11), (-41.3, -6.87, FLR + 2.07), True)
    sign_board('x', -4.0, -1, -47.2, -42.8, 2.25, 2.7, 'RECEPTION', 'k_sign_m', 'k_white', 0.24, 80)
    # two screens, keyboards, two chairs behind the desk; cabinets on the back wall
    kit = furniture(FLR, 60, {'o_black': 'k_black', 'o_metal': 'k_steel', 'o_steel': 'k_steel', 'o_fabric': 'k_seat_d', 'o_orange': 'k_sign_m', 'o_white': 'k_white',
                              'o_wall': 'k_white', 'o_rug': 'k_seat_d', 'o_wood': 'k_desk', 'o_screen': 'k_sign_b', 'o_seat': 'k_seat', 'o_unit': 'k_unit'})
    for x, turn in ((-47.6, 0.25), (-43.6, -0.2)):
        kit['monitor'](x, -6.33, 0.0, FLR + 0.75)
        kit['chair'](x + 0.1, -5.28, math.pi + turn)
    kit['mug'](-46.9, -6.2, FLR + 0.75); kit['mug'](-44.35, -6.12, FLR + 0.75, 'o_orange'); kit['laptop'](-45.75, -6.3, 0.1, FLR + 0.75)
    for k in range(4):                     # filing cabinets: a carcase, three drawers with a rail and a label holder each
        x0, x1 = -49.8 + k * 1.0, -48.85 + k * 1.0
        kit['rbox']('o_unit', (x0, -4.48, FLR), (x1, -4.02, FLR + 1.3), 0.008)
        for q in range(3):
            za = FLR + 0.06 + q * 0.41
            kit['rbox']('o_unit', (x0 + 0.02, -4.505, za), (x1 - 0.02, -4.478, za + 0.395), 0.006)
            kit['tube']('o_metal', [(x0 + 0.33, -4.505, za + 0.29), (x0 + 0.335, -4.53, za + 0.29), (x1 - 0.335, -4.53, za + 0.29), (x1 - 0.33, -4.505, za + 0.29)], 0.006, 6)
            kit['rbox']('o_white', (x0 + 0.41, -4.509, za + 0.335), (x1 - 0.41, -4.504, za + 0.37), 0.001)
    for x, w, h in ((-49.5, 0.07, 0.30), (-49.41, 0.07, 0.31), (-49.32, 0.07, 0.30), (-49.23, 0.05, 0.28)):       # ring binders on them
        kit['rbox']('o_orange' if w > 0.06 else 'o_white', (x, -4.36, FLR + 1.3), (x + w, -4.06, FLR + 1.3 + h), 0.004)
    collide((-49.8, -4.5, FLR), (-45.85, -4.0, FLR + 1.3))
    door_panel('x', -4.0, -1, -40.6, -39.7, FLR, FLR + 2.05, 'k_door_in')
    # the waiting area: a row of five seats on a beam along the west wall, a notice board, a clock, a low table
    for k in range(5):
        y = -11.2 + k * 0.62
        # (one moulded shell: the seat hollow, its front rolled over, the back curving out of it)
        hollow = lambda p: (p[0], p[1], p[2] - 0.022 * (1 - (p[0] / 0.25) ** 2) * (1 - (p[1] / 0.26) ** 2) - (0.9 * max(0.0, p[0] - 0.14) ** 1.6))
        bow = lambda p: (p[0] - 0.05 * ((p[2] + 0.23) / 0.46) ** 2 + 0.03 * (p[1] / 0.25) ** 2, p[1] * (1 - 0.10 * max(0.0, p[2]) / 0.23), p[2])
        kit['lump']('o_seat', (-49.50, y + 0.26, FLR + 0.442), (0.245, 0.25, 0.012), 0.011, seg=2, mid=6, shape=hollow)
        kit['lump']('o_seat', (-49.735, y + 0.26, FLR + 0.68), (0.012, 0.245, 0.23), 0.011, seg=2, mid=6, shape=bow)
        kit['tube']('o_metal', [(-49.50, y + 0.26, FLR + 0.36), (-49.70, y + 0.26, FLR + 0.37), (-49.774, y + 0.26, FLR + 0.43), (-49.774, y + 0.26, FLR + 0.62)], 0.014, 8)
    box('k_steel', (-49.55, -11.2, FLR + 0.32), (-49.45, -8.2, FLR + 0.4), False, False, False, 80)
    for y in (-11.0, -8.4): box('k_steel', (-49.55, y - 0.03, FLR), (-49.45, y + 0.03, FLR + 0.32), False, False, False, 80)
    collide((-49.9, -11.2, FLR), (-49.25, -8.1, FLR + 0.9))
    kit['rbox']('o_wood', (-48.6, -10.4, FLR + 0.385), (-47.9, -9.2, FLR + 0.42), 0.014, seg=3)
    for y in (-10.25, -9.35): kit['tube']('o_metal', [(-48.5, y, FLR + 0.385), (-48.54, y, FLR + 0.03), (-48.51, y, FLR + 0.012), (-47.99, y, FLR + 0.012), (-47.96, y, FLR + 0.03), (-48.0, y, FLR + 0.385)], 0.011, 8)
    for i, a in enumerate((0.3, 0.12, -0.2)): kit['lump']('o_white' if i != 1 else 'o_orange', (-48.25, -9.9, FLR + 0.4245 + 0.009 * i), (0.10, 0.14, 0.0042), 0.003, a, seg=1)
    abox('k_cork', 'y', -11.6, -9.9, -50.0, -49.97, 1.25, 2.15, 80); abox('k_frame', 'y', -11.65, -9.85, -50.0, -49.975, 1.2, 2.2, 80)
    for (a, b, z, g) in ((-11.5, -11.1, 1.7, 'k_white'), (-11.0, -10.55, 1.55, 'k_yellow'), (-10.45, -10.05, 1.75, 'k_white'), (-11.45, -11.0, 1.32, 'k_sign_b'), (-10.9, -10.4, 1.3, 'k_white')):
        abox(g, 'y', a, b, -49.97, -49.962, z, z + 0.32, 80)
    disc_y = -8.9
    for k in range(12):
        a0, a1 = TAU * k / 12, TAU * (k + 1) / 12
        tri('k_white', (-49.985, disc_y, 2.45), (-49.985, disc_y + 0.2 * math.cos(a0), 2.45 + 0.2 * math.sin(a0)), (-49.985, disc_y + 0.2 * math.cos(a1), 2.45 + 0.2 * math.sin(a1)), None, 80)
    # the cells: barred fronts on the corridor, the doors standing open into the cell, a bunk, a steel toilet
    for i, (a, b) in enumerate(CELLS_S):
        y = -9.65
        bars('k_bar', 'x', y, a + 0.06, a + 0.3, FLR, 2.96); bars('k_bar', 'x', y, a + 1.25, b - 0.06, FLR, 2.96)
        bars('k_bar', 'x', y, a + 0.3, a + 1.25, 2.12, 2.96, 0.11, 80, False, 2)
        box('k_steel', (a + 0.27, y - 0.035, FLR), (a + 0.33, y + 0.035, 2.96), False, False, False, 80); box('k_steel', (a + 1.22, y - 0.035, FLR), (a + 1.28, y + 0.035, 2.96), False, False, False, 80)
        bars('k_bar', 'y', a + 0.3, y + 0.03, y + 0.95, FLR + 0.03, 2.1, 0.11, 80, True, 3)      # the door, open
        box('k_steel', (a + 0.26, y + 0.42, FLR + 0.95), (a + 0.34, y + 0.62, FLR + 1.15), False, False, True, 80)      # its lock
        cell_fit(a + 0.06, -9.6, b - 0.06, -5.9, 1, 1)
        text('k_black', '%d' % (i + 1), (a + 0.78, -9.7, 2.42), (1, 0, 0), (0, 0, 1), 0.26, 80, 0.16, True, (0, -1, 0))
        box('k_white', (a + 0.5, -9.705, 2.36), (a + 1.06, -9.69, 2.76), False, False, False, 80)
        ceiling_lamp(0.5 * (a + b), -7.7, 3.0, 0.7, 0.22)
        anchor('station_cell_%d' % i, 0.5 * (a + b) - 0.3, -7.9, 0.0, -1.0, FLR)
    # the corridor: a height chart at its end, a bench, the custody sign
    for k in range(9):
        z = 1.2 + k * 0.1
        abox('k_black', 'y', -11.4, -10.2 if k % 2 == 0 else -10.6, SX1 - T - 0.012, SX1 - T, z, z + 0.012, 80)
    sign_board('y', LBX1 - 0.15, -1, -11.4, -10.0, 2.36, 2.66, 'CUSTODY', 'k_sign_m', 'k_white', 0.18, 80)
    for (x, y, s) in ((-46.5, -10.0, 1.0), (-41.5, -10.0, 1.0), (-46.5, -5.2, 0.8), (-41.5, -5.2, 0.8), (-44.0, -7.8, 0.8)): ceiling_lamp(x, y, 3.0, s)
    for x in (-35.0, -29.0): ceiling_lamp(x, -10.7, 3.0, 0.8, 0.25)
    ZONES.append(('st_in', (LBX0, SY0 - 0.6, 0.0), (SX1, -4.0, 3.0), 70.0))
    anchor('station_door', -44.0, -13.6, 0.0, 1.0)
    anchor('station_lobby', -44.0, -10.4, 0.0, 1.0, FLR)
    anchor('booking_desk', -44.35, -7.9, 0.0, 1.0, FLR)
    anchor('booking_officer', -44.35, -5.6, 0.0, -1.0, FLR)
    anchor('station_cells_door', -37.2, -10.7, 1.0, 0.0, FLR)
    anchor('station_release', -44.0, -17.5, 0.0, -1.0)


def station_yard():
    zone('yard')
    # the car park's fence: from the station's west corner round the north to the spine, the gate in its east side
    fence((SX0, SY1), (-76.0, SY1)); fence((-76.0, SY1), (-76.0, 50.0)); fence((-76.0, 50.0), (-8.0, 50.0), 2.4, 'yard_n')
    fence((-8.0, 50.0), (-8.0, SY1), 2.4, 'yard_e', (17.6, 24.4)); fence((-8.0, SY1), (SX1, SY1))
    zone('yard_gate')
    for y in (25.5, 32.5):
        cbox('k_steel', (-8.12, y - 0.12, TOP), (-7.88, y + 0.12, TOP + 2.7), 0.03, 0, True)
        box('k_lamp_a', (-8.08, y - 0.08, TOP + 2.7), (-7.92, y + 0.08, TOP + 2.86), False, False, True, 500)
    # the sliding gate, open: it stands along the fence north of the gateway, on its rail
    gx = -8.3
    box('k_steel', (gx - 0.03, 32.7, TOP + 0.12), (gx + 0.03, 39.5, TOP + 0.2), False, True); box('k_steel', (gx - 0.03, 32.7, TOP + 2.2), (gx + 0.03, 39.5, TOP + 2.28), False, True)
    for k in range(18): box('k_steel', (gx - 0.02, 32.7 + k * 0.4, TOP + 0.2), (gx + 0.02, 32.74 + k * 0.4, TOP + 2.2), False, False, False, 200)
    beam('k_steel', (gx, 32.7, TOP + 0.2), (gx, 39.5, TOP + 2.2), 0.04, None, 200)
    box('k_galv', (gx - 0.03, 25.4, TOP + 0.02), (gx + 0.03, 39.6, TOP + 0.05), False, False, True, 200)      # the rail
    collide((gx - 0.05, 32.7, TOP), (gx + 0.05, 39.5, TOP + 2.3), True)
    cbox('k_unit', (-9.0, 32.8, TOP), (-8.5, 33.4, TOP + 0.9), 0.04, 200, True)                                  # its motor
    # the barrier inside the gate, raised; the intercom post outside for the driver coming in
    cbox('k_yellow', (-11.3, 32.9, TOP), (-10.7, 33.5, TOP + 1.05), 0.05, 0, True)
    boom((-11.0, 33.2, TOP + 0.95), (-11.0, 32.4, TOP + 5.4))
    cyl('k_galv', (-5.6, 32.9, TOP), (-5.6, 32.9, TOP + 1.2), 0.04, 8, False, None, 200)
    cbox('k_unit', (-5.72, 32.82, TOP + 1.05), (-5.48, 32.98, TOP + 1.4), 0.03, 200)
    sign_board('y', -8.0, 1, 34.0, 37.4, TOP + 1.2, TOP + 1.9, 'POLICE VEHICLES ONLY', 'k_sign_b', 'k_white', 0.2, 200)
    anchor('yard_gate_in', -8.0, 30.6, -1.0, 0.0, AS)
    anchor('yard_gate_out', -8.0, 27.4, 1.0, 0.0, AS)
    anchor('yard_lane_in', -24.0, 30.6, -1.0, 0.0, AS)
    anchor('yard_lane_out', -24.0, 27.4, 1.0, 0.0, AS)
    # lamps: the car park, the forecourt, the spine
    zone('lamps')
    for (x, y, dx, dy) in ((-66.0, 49.2, 0, -1), (-46.0, 49.2, 0, -1), (-26.0, 49.2, 0, -1), (-74.8, 28.0, 1, 0), (-20.0, 13.2, 0, 1)): lamp_post(x, y, 7.0, dx, dy)
    for (x, y, dx, dy) in ((-60.0, -34.0, 0, 1), (-40.0, -34.0, 0, 1), (-20.0, -34.0, 0, 1), (-4.6, -44.0, 1, 0), (-4.6, -10.0, 1, 0), (-4.6, 16.0, 1, 0), (4.6, 30.0, -1, 0)): lamp_post(x, y, 7.0, dx, dy)
    # ---- the plaza: bollards before the entrance, benches, bins, the flagpole, the sign by the road
    zone('plaza')
    for k in range(9): bollard(-52.0 + k * 2.0, -21.2)
    bench(-54.0, -14.0); bench(-34.0, -14.0); bin_(-51.6, -13.4); bin_(-36.4, -13.4)
    fx, fy = -34.0, -18.0
    cbox('k_conc', (fx - 0.35, fy - 0.35, TOP), (fx + 0.35, fy + 0.35, TOP + 0.3), 0.08, 0, True)
    cyl('k_white', (fx, fy, TOP + 0.3), (fx, fy, 9.5), 0.06, 10, False, 0.035)
    ball('k_galv', (fx, fy, 9.58), 0.09, 8, 5)
    collide((fx - 0.07, fy - 0.07, TOP), (fx + 0.07, fy + 0.07, 9.5))
    # THE FLAG: blue with a white band. CLOTH (`sway_<material>`: the packages' loader gives it to cube.vert's wind, the
    # weight in uv.x - none at the pole, most at the fly - and a phase in uv.y), as the beach's flags are. (Until
    # 2026-12-13 it was plain quads of `k_flag`: drawn as two crossing slivers in the game.)
    n = 8
    for i in range(n):
        u0, u1 = i / n, (i + 1) / n
        w0, w1 = 0.07 * math.sin(u0 * 5.0), 0.07 * math.sin(u1 * 5.0)
        for k, (za, zb, g) in enumerate(((8.0, 8.42, 'sway_k_flag'), (8.42, 8.78, 'sway_k_flag_w'), (8.78, 9.2, 'sway_k_flag'))):
            pts = [(fx + 0.06 + u0 * 1.9, fy + w0, za), (fx + 0.06 + u1 * 1.9, fy + w1, za), (fx + 0.06 + u1 * 1.9, fy + w1, zb), (fx + 0.06 + u0 * 1.9, fy + w0, zb)]
            uvs = [(1.6 * u0, 0.3 * k), (1.6 * u1, 0.3 * k), (1.6 * u1, 0.3 * (k + 1)), (1.6 * u0, 0.3 * (k + 1))]
            quv(g, pts, uvs); quv(g, pts[::-1], uvs[::-1])
    # the totem by the spine: POLICE toward both ways of the road
    tx, ty = -6.2, -37.0
    cbox('k_sign_b', (tx - 1.1, ty - 0.2, TOP + 0.3), (tx + 1.1, ty + 0.2, TOP + 3.6), 0.05, 0, True)
    cbox('k_plinth', (tx - 1.16, ty - 0.26, TOP), (tx + 1.16, ty + 0.26, TOP + 0.3), 0.05)
    for (sy, rt) in ((-1, (1, 0, 0)), (1, (-1, 0, 0))):
        text('k_letters', 'POLICE', (tx, ty + sy * 0.212, TOP + 2.7), rt, (0, 0, 1), 0.36, 500, 0.16, True, (0, sy, 0))
        text('k_white', 'SHORESIDE', (tx, ty + sy * 0.212, TOP + 2.2), rt, (0, 0, 1), 0.2, 200, 0.14, True, (0, sy, 0))
        text('k_white', 'PRISON', (tx, ty + sy * 0.212, TOP + 1.2), rt, (0, 0, 1), 0.26, 200, 0.15, True, (0, sy, 0))
        box('k_white', (tx - 0.9, ty + sy * 0.205 - 0.003, TOP + 1.75), (tx + 0.9, ty + sy * 0.205 + 0.003, TOP + 1.78), False, False, False, 200)
    # a P sign for the visitors
    cyl('k_galv', (-63.2, -24.3, TOP), (-63.2, -24.3, TOP + 2.6), 0.035, 8, False, None, 200)
    box('k_sign_b', (-63.5, -24.33, TOP + 2.0), (-62.9, -24.27, TOP + 2.6), False, False, True, 200)
    text('k_white', 'P', (-63.2, -24.335, TOP + 2.1), (1, 0, 0), (0, 0, 1), 0.38, 200, 0.18, True, (0, -1, 0))
    # ---- the mast in the car park's south-west corner: a lattice of 24 m, dishes, panels, a red lamp
    zone('mast')
    mx, my, MH = -72.0, 9.0, 24.0
    cbox('k_conc', (mx - 1.2, my - 1.2, TOP), (mx + 1.2, my + 1.2, TOP + 0.4), 0.15, 0, True)
    hw = lambda z: 0.85 - 0.6 * (z / MH)
    levels = [0.4 + (MH - 0.4) * i / 12 for i in range(13)]
    for (sx, sy) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        beam('k_galv', (mx + sx * hw(0.4), my + sy * hw(0.4), 0.4), (mx + sx * hw(MH), my + sy * hw(MH), MH), 0.07, None, 0, False)
    for i in range(12):
        z0, z1 = levels[i], levels[i + 1]
        h0, h1 = hw(z0), hw(z1)
        C0 = [(mx - h0, my - h0), (mx + h0, my - h0), (mx + h0, my + h0), (mx - h0, my + h0)]
        C1 = [(mx - h1, my - h1), (mx + h1, my - h1), (mx + h1, my + h1), (mx - h1, my + h1)]
        for k in range(4):
            a, b = k, (k + 1) % 4
            angle_bar('k_galv', (C1[a][0], C1[a][1], z1), (C1[b][0], C1[b][1], z1), 0.045, 500)
            if i % 2 == 0: angle_bar('k_galv', (C0[a][0], C0[a][1], z0), (C1[b][0], C1[b][1], z1), 0.04, 200)
            else: angle_bar('k_galv', (C0[b][0], C0[b][1], z0), (C1[a][0], C1[a][1], z1), 0.04, 200)
    collide((mx - 0.85, my - 0.85, TOP), (mx + 0.85, my + 0.85, MH))
    for (z, ang, r) in ((19.0, 0.4, 0.6), (17.2, 2.6, 0.45)):
        dxn, dyn = math.cos(ang), math.sin(ang)
        c = Vector((mx + dxn * 0.75, my + dyn * 0.75, z))
        tt = Vector((-dyn, dxn, 0)); up = Vector((0, 0, 1)); nn = Vector((dxn, dyn, 0))
        for k in range(14):
            a0, a1 = TAU * k / 14, TAU * (k + 1) / 14
            p0 = c + (tt * math.cos(a0) + up * math.sin(a0)) * r; p1 = c + (tt * math.cos(a1) + up * math.sin(a1)) * r
            tri('k_white', c + nn * 0.2, p0, p1, None, 500); tri('k_white', c - nn * 0.02, p1, p0, None, 500)
        beam('k_galv', c - nn * 0.02, (mx + dxn * 0.3, my + dyn * 0.3, z), 0.05, None, 500)
    for k in range(3):
        ang = TAU * k / 3 + 0.5
        px, py = mx + math.cos(ang) * 0.55, my + math.sin(ang) * 0.55
        cbox('k_white', (px - 0.1, py - 0.1, 21.2), (px + 0.1, py + 0.1, 23.0), 0.04, 500)
    cyl('k_galv', (mx, my, MH), (mx, my, MH + 2.2), 0.025, 6, False, None, 500)
    ball('k_lamp_r', (mx, my, MH + 0.25), 0.16, 8, 5, 1.0)
    box('k_unit', (mx + 1.5, my - 0.8, TOP), (mx + 2.5, my + 0.8, TOP + 1.9), True, False, True, 200)          # its cabinet


# ================================================================== the prison
PX0, PX1, PY0, PY1 = 16.0, 76.0, -48.0, 48.0
PWH = 5.2                                   # the wall's height
SALLY = (2.0, 7.0)                          # the vehicle lock through the gatehouse (y)
GHX0, GHX1, GHY0, GHY1, GHH = 10.0, 24.0, -4.0, 13.0, 5.6
CBX0, CBX1, CBY0, CBY1 = 38.0, 72.0, 30.0, 42.0
PCELL = 4.25


def prison_wall():
    T = 0.4
    sides = [('x', PY0 + T / 2, PX0, PX1, ()), ('x', PY1 - T / 2, PX0, PX1, ()), ('y', PX1 - T / 2, PY0, PY1, ()),
             ('y', PX0 + T / 2, PY0, GHY0 + 0.3, ()), ('y', PX0 + T / 2, GHY1 - 0.3, PY1, ())]
    for i, (ax, c, a, b, ops) in enumerate(sides):
        zone('pwall%d' % i)
        wall(ax, c, a, b, 0.0, PWH, T, 'k_pwall', 'k_pwall', ops, 0, False, 'k_pwall')
        lo, hi = PT(ax, a, c - T / 2, 0.0), PT(ax, b, c + T / 2, PWH + 1.5)
        collide(lo, hi)
        # the coping: a slab wider than the wall, a darker band under it; buttresses every 8 m on both faces
        abox('k_conc_d', ax, a, b, c - T / 2 - 0.08, c + T / 2 + 0.08, PWH, PWH + 0.14, 0)
        abox('k_conc_d', ax, a, b, c - T / 2 - 0.02, c + T / 2 + 0.02, PWH - 0.5, PWH - 0.38, 500)
        n = max(1, int(round((b - a) / 8.0)))
        for k in range(n + 1):
            s = a + (b - a) * k / n
            abox('k_pwall', ax, s - 0.3, s + 0.3, c - T / 2 - 0.14, c + T / 2 + 0.14, 0.0, PWH - 0.5, 0)
            abox('k_conc_d', ax, s - 0.34, s + 0.34, c - T / 2 - 0.18, c + T / 2 + 0.18, 0.0, 0.5, 500)
        # on top: posts, a mesh of 1.1 m, the wire coil
        m = max(1, int(round((b - a) / 2.67)))
        for k in range(m + 1):
            s = a + (b - a) * k / m
            abox('k_galv', ax, s - 0.035, s + 0.035, c - 0.035, c + 0.035, PWH + 0.14, PWH + 1.25, 500)
        for h in (0.2, 0.45, 0.7, 0.95, 1.2):
            pa, pb = PT(ax, a, c, PWH + 0.14 + h - 0.1), PT(ax, b, c, PWH + 0.14 + h - 0.1)
            quad2('k_wire', pa, pb, (pb[0], pb[1], pb[2] + 0.014), (pa[0], pa[1], pa[2] + 0.014), 200)
        nv = int((b - a) / 0.5)
        for k in range(nv + 1):
            s = a + (b - a) * k / max(nv, 1)
            pa = PT(ax, s - 0.007, c, PWH + 0.14); pb = PT(ax, s + 0.007, c, PWH + 0.14)
            quad2('k_wire', pa, pb, (pb[0], pb[1], PWH + 1.25), (pa[0], pa[1], PWH + 1.25), 150)
        pa, pb = PT(ax, a, c, 0), PT(ax, b, c, 0)
        coil_run((pa[0], pa[1]), (pb[0], pb[1]), PWH + 1.2)
        # lamps on the outer face every 16 m or so (every second one a real lamp)
        outs = -1 if c < 0 or (ax == 'y' and c < 40) else 1
        nl = max(1, int(round((b - a) / 16.0)))
        for k in range(nl):
            s = a + (b - a) * (k + 0.5) / nl
            wall_lamp(ax, c + outs * T / 2, outs, s, PWH - 0.9, k % 2 == 0)


def gatehouse():
    zone('gatehouse')
    T = 0.3
    y0, y1 = SALLY
    # two blocks either side of the vehicle lock, one roof over all of it
    R = lambda a, b: (a, b, 1.0, 2.6, 'bars_room')
    # the control room (south): a wide tinted window to the lane and one into the lock
    wall('x', GHY0 + 0.15, GHX0, GHX1, 0.0, GHH, T, 'k_brick_d', None, [R(11.5, 13.5), R(15.0, 17.0)], -1)
    wall('y', GHX0 + 0.15, GHY0, y0, 0.0, GHH, T, 'k_brick_d', None, [(-3.0, 1.0, 1.0, 2.6, 'dark')], -1)
    wall('x', y0 - 0.15, GHX0, GHX1, 0.0, 4.4, T, None, 'k_pwall', [(11.0, 15.0, 1.1, 2.3, 'dark')], 1)
    wall('y', GHX1 - 0.15, GHY0, y0, 0.0, GHH, T, None, 'k_brick_d', [R(-2.5, -0.5)], 1)
    # the staff and visitors' block (north): its door on the west face under a small canopy
    wall('x', GHY1 - 0.15, GHX0, GHX1, 0.0, GHH, T, None, 'k_brick_d', [R(11.5, 13.5), R(15.0, 17.0)], 1)
    wall('y', GHX0 + 0.15, y1, GHY1, 0.0, GHH, T, 'k_brick_d', None, [R(8.0, 9.6)], -1)
    wall('x', y1 + 0.15, GHX0, GHX1, 0.0, 4.4, T, 'k_pwall', None, (), -1)
    wall('y', GHX1 - 0.15, y1, GHY1, 0.0, GHH, T, None, 'k_brick_d', [R(9.0, 11.0)], 1)
    door_panel('y', GHX0, -1, 10.6, 11.6, TOP, TOP + 2.1, 'k_door')
    cbox('k_panel', (GHX0 - 1.6, 10.0, 2.5), (GHX0, 12.2, 2.68), 0.08)
    SHELTERS.append((GHX0 - 1.6, 10.0, GHX0, 12.2, 2.68))
    sign_board('y', GHX0, -1, 10.2, 12.0, 2.75, 3.1, 'VISITORS', 'k_sign_m', 'k_white', 0.2)
    wall_lamp('y', GHX0, -1, 11.1, 2.35, True)
    # over the lock: the lintel slab and the fascia with the prison's name
    box('k_pwall', (GHX0, y0 - 0.3, 4.4), (GHX1, y1 + 0.3, GHH), True, True, False)
    rect('k_roof', GHX0 + T, GHY0 + T, GHX1 - T, GHY1 - T, GHH - 0.6)
    band(GHX0, GHY0, GHX1, GHY1, 0.0, 0.5, 'k_plinth', 0.03)
    coping(GHX0, GHY0, GHX1, GHY1, GHH)
    SHELTERS.append((GHX0, GHY0, GHX1, GHY1, GHH))
    sign_board('y', GHX0, -1, 0.6, 8.4, 4.55, 5.25, 'SHORESIDE PRISON', 'k_sign_m', 'k_white', 0.42)
    rect('k_asphalt', GHX0, y0, GHX1, y1, AS)
    # the lock's lamps (lit by day too: it is a tunnel), a yellow line each side, a mirror dome
    for x in (13.5, 20.5):
        box('k_lamp_in', (x - 0.6, 4.3, 4.36), (x + 0.6, 4.7, 4.4), False, True, False)
        LIGHTS_IN.append((x, 4.5, 4.0, 1.0))
    for y in (y0 + 0.02, y1 - 0.14): box('k_yellow', (GHX0, y, AS), (GHX1, y + 0.12, AS + 0.12), False, False, True, 200)
    # both steel gates span the lock, including the collision slab
    for (x, out) in ((GHX0 - 0.25, -1), (GHX1 + 0.25, 1)):
        ya, yb = y0 - 0.15, y1 + 0.15
        box('k_steel', (x - 0.04, ya, TOP + 0.15), (x + 0.04, yb, TOP + 0.3), False, True); box('k_steel', (x - 0.04, ya, TOP + 3.9), (x + 0.04, yb, TOP + 4.05), False, True)
        box('k_steel', (x - 0.04, ya, TOP + 2.0), (x + 0.04, yb, TOP + 2.1), False, True, True, 200)
        for k in range(int((yb - ya) / 0.16) + 1): box('k_steel', (x - 0.02, ya + k * 0.16, TOP + 0.3), (x + 0.02, ya + k * 0.16 + 0.04, TOP + 3.9), False, False, False, 200)
        box('k_galv', (x - 0.03, min(ya, y0) - 0.1, TOP + 0.03), (x + 0.03, max(yb, y1) + 0.1, TOP + 0.06), False, False, True, 200)
        collide((x - 0.06, ya, TOP), (x + 0.06, yb, TOP + 4.05), True)
        for y in (y0 - 0.3, y1 + 0.3): box('k_yellow', (x - 0.12 + out * 0.0, y - 0.1, TOP), (x + 0.12, y + 0.1, TOP + 4.2), False, False, True, 200)
    sign_board('y', GHX0 - 0.34, -1, 2.85, 6.15, 2.1, 2.76, 'STAFF ONLY', 'k_sign_m', 'k_white', 0.34)
    # stop bar at the visitor boundary
    rect('k_yellow', 6.2, 1.8, 6.45, 7.2, AS + 0.012)
    cbox('k_yellow', (6.7, 0.1, TOP), (7.3, 0.7, TOP + 1.05), 0.05, 0, True)
    boom((7.0, 0.4, TOP + 0.95), (7.0, 6.95, TOP + 0.95))
    cyl('k_galv', (9.4, 0.5, TOP), (9.4, 0.5, TOP + 2.6), 0.045, 8, False, None, 200)
    cbox('k_black', (9.25, 0.38, TOP + 2.6), (9.55, 0.62, TOP + 3.3), 0.04, 200)
    ball('k_black', (9.4, 0.36, TOP + 2.8), 0.07, 8, 5, 1.0, 200); ball('k_red', (9.4, 0.36, TOP + 3.1), 0.07, 8, 5, 1.0, 200)
    for (x, y) in ((GHX0 - 0.1, GHY0 + 0.4), (GHX0 - 0.1, GHY1 - 0.4), (GHX1 + 0.1, y0 - 0.6)):
        box('k_white', (x - 0.07, y - 0.16, 4.9), (x + 0.07, y + 0.16, 5.04), False, True, True, 200)
        cyl('k_galv', (x, y, 5.04), (x, y, 5.2), 0.02, 6, False, None, 80)
    anchor('prison_gate', 8.0, 3.25, 1.0, 0.0, AS)             # before the outer gate, the lane in
    anchor('prison_gate_out', 8.0, 5.75, -1.0, 0.0, AS)
    anchor('prison_sally', 17.0, 4.5, 1.0, 0.0, AS)            # inside the lock
    anchor('prison_gate_inner', 27.0, 4.5, 1.0, 0.0, AS)       # beyond the inner gate, in the compound
    anchor('release', 7.0, 11.1, -1.0, 0.0)                    # on the footway before the visitors' door: where a freed man stands
    anchor('prison_visitors_door', 9.3, 11.1, 1.0, 0.0)


def cell_block():
    zone('cellblock')
    T = 0.3
    FH = 3.3
    H = 7.3
    bays = [CBX0 + 2.0 + PCELL * (i + 0.5) for i in range(7)]
    def ops(z0, glass_n):
        return [(c - 0.45, c + 0.45, z0 + 1.9, z0 + 2.5, 'bars_glass' if i < glass_n else 'bars_dark') for i, c in enumerate(bays)]
    wall('x', CBY0 + 0.15, CBX0, CBX1, 0.0, FH, T, 'k_cb', 'k_wall', ops(0.0, 4), -1)
    wall('x', CBY1 - 0.15, CBX0, CBX1, 0.0, FH, T, 'k_wall', 'k_cb', ops(0.0, 4), 1)
    wall('x', CBY0 + 0.15, CBX0, CBX1, FH, H, T, 'k_cb_u', None, ops(FH, 0), -1)
    wall('x', CBY1 - 0.15, CBX0, CBX1, FH, H, T, None, 'k_cb_u', ops(FH, 0), 1)
    wall('y', CBX0 + 0.15, CBY0, CBY1, 0.0, FH, T, 'k_cb', 'k_wall', [(35.1, 36.9, 0.0, 2.4)], -1)
    wall('y', CBX0 + 0.15, CBY0, CBY1, FH, H, T, 'k_cb_u', None, [(35.2, 36.8, FH + 1.6, FH + 2.6, 'bars_dark')], -1)
    wall('y', CBX1 - 0.15, CBY0, CBY1, 0.0, H, T, None, 'k_cb', (), 1)
    band(CBX0, CBY0, CBX1, CBY1, 0.0, 0.5, 'k_plinth', 0.03)
    band(CBX0, CBY0, CBX1, CBY1, FH - 0.1, FH + 0.12, 'k_conc_d', 0.05)
    coping(CBX0, CBY0, CBX1, CBY1, H)
    rect('k_roof', CBX0 + T, CBY0 + T, CBX1 - T, CBY1 - T, H - 0.6)
    SHELTERS.append((CBX0, CBY0, CBX1, CBY1, H))
    # the door's surround and canopy, the block's letter, lamps
    cbox('k_panel', (CBX0 - 1.4, 34.6, 2.5), (CBX0, 37.4, 2.66), 0.08)
    SHELTERS.append((CBX0 - 1.4, 34.6, CBX0, 37.4, 2.66))
    sign_board('y', CBX0, -1, 35.0, 37.0, 2.75, 3.2, 'A WING', 'k_sign_m', 'k_white', 0.26)
    wall_lamp('y', CBX0, -1, 34.4, 2.9, True)
    for x in (46.0, 64.0): wall_lamp('x', CBY0, -1, x, 6.2, x < 50)
    # the stair tower at the east end, plant on the roof
    wall('x', 33.0, CBX1, CBX1 + 3.0, 0.0, 8.4, T, 'k_cb', None, (), -1); wall('x', 39.0, CBX1, CBX1 + 3.0, 0.0, 8.4, T, None, 'k_cb', (), 1)
    wall('y', CBX1 + 3.0 - 0.15, 32.85, 39.15, 0.0, 8.4, T, None, 'k_cb', [(35.5, 36.5, 1.5, 7.5, 'bars_dark')], 1)
    wall('y', CBX1, 32.85, 39.15, H, 8.4, T, 'k_cb', None, (), -1, False)
    box('k_roof', (CBX1 - 0.2, 32.7, 8.4), (CBX1 + 3.2, 39.3, 8.52), False, False, True)
    for x in (45.0, 60.0): ac_unit(x, 36.0, H - 0.6, 2.0, 1.2, 1.0)
    for (x, y) in ((50.0, 32.5), (55.0, 39.5), (66.0, 33.0)): vent(x, y, H - 0.6)
    lathe('k_galv', 67.0, 38.5, [(0.9, H - 0.6), (0.9, H + 0.9), (0.3, H + 1.25)], 14, False, 0.0, TAU, 500)

    # ---- inside (drawn within 70 m): the wing's ground floor - a lobby, the landing between two rows of four cells
    zone('pr_in')
    IX1 = 57.0
    C0 = CBX0 + 2.0
    rect('k_floor_p', CBX0 + T, CBY0 + T, IX1, CBY1 - T, FLR); rect('k_ceil', CBX0 + T, CBY0 + T, IX1, CBY1 - T, 3.0, 0, True)
    rect('k_floor_p', CBX0, 35.1, CBX0 + T, 36.9, FLR)
    wall('y', IX1 + 0.075, CBY0 + T, CBY1 - T, 0.0, 3.0, 0.15, 'k_wall', None, (), 0)
    door_panel('y', IX1, -1, 35.4, 36.6, FLR, FLR + 2.2, 'k_door_in')
    for (ya, yb) in ((CBY0 + T, 35.0), (37.0, CBY1 - T)):
        wall('y', C0, ya, yb, 0.0, 3.0, 0.15, 'k_wall', 'k_wall', (), 0)
        for k in (1, 2, 3): wall('y', C0 + PCELL * k, ya, yb, 0.0, 3.0, 0.12, 'k_wall', 'k_wall', (), 0)
    n = 0
    for (y, sgn, ya, yb) in ((35.0, -1, CBY0 + T, 35.0), (37.0, 1, 37.0, CBY1 - T)):
        for k in range(4):
            a, b = C0 + PCELL * k + 0.06, C0 + PCELL * (k + 1) - 0.06
            bars('k_bar', 'x', y, a, a + 0.3, FLR, 2.96); bars('k_bar', 'x', y, a + 1.25, b, FLR, 2.96)
            bars('k_bar', 'x', y, a + 0.3, a + 1.25, 2.12, 2.96, 0.11, 80, False, 2)
            box('k_steel', (a + 0.27, y - 0.035, FLR), (a + 0.33, y + 0.035, 2.96), False, False, False, 80); box('k_steel', (a + 1.22, y - 0.035, FLR), (a + 1.28, y + 0.035, 2.96), False, False, False, 80)
            d0, d1 = (y + 0.03, y + 0.95) if sgn > 0 else (y - 0.95, y - 0.03)
            bars('k_bar', 'y', a + 0.3, d0, d1, FLR + 0.03, 2.1, 0.11, 80, True, 3)
            cell_fit(a, ya + (0.05 if sgn > 0 else 0.0), b, yb - (0.05 if sgn < 0 else 0.0), 1, sgn, True)
            text('k_black', 'A%d' % (n + 1), (a + 0.78, y - sgn * 0.05, 2.42), (sgn, 0, 0), (0, 0, 1), 0.24, 80, 0.16, True, (0, -sgn, 0))
            box('k_white', (a + 0.42, y - sgn * 0.045 - 0.006, 2.36), (a + 1.14, y - sgn * 0.045 + 0.006, 2.76), False, False, False, 80)
            ceiling_lamp(0.5 * (a + b), 0.5 * (ya + yb), 3.0, 0.7, 0.22)
            anchor('prison_cell_%d' % n, 0.5 * (a + b) - 0.4, 0.5 * (ya + yb), 0.0, -float(sgn), FLR)
            n += 1
    for x in (39.0, 44.0, 49.0, 54.0): ceiling_lamp(x, 36.0, 3.0, 0.9, 0.25)
    # the officer's desk in the lobby, a board of keys, a yellow line along the landing
    cbox('k_desk', (38.5, 31.2, FLR), (39.4, 33.6, FLR + 0.95), 0.04, 80, True)
    cbox('k_desk_top', (38.45, 31.15, FLR + 0.95), (39.45, 33.65, FLR + 1.0), 0.05, 80)
    abox('k_cork', 'x', 38.5, 39.6, CBY1 - T - 0.02, CBY1 - T, 1.3, 2.0, 80)
    for k in range(5): box('k_yellow', (40.2 + k * 3.3, 35.95, FLR + 0.002), (42.6 + k * 3.3, 36.05, FLR + 0.004), False, False, True, 80)
    ZONES.append(('pr_in', (CBX0, CBY0, 0.0), (IX1, CBY1, 3.0), 70.0))
    anchor('prison_block_door', CBX0 - 1.0, 36.0, 1.0, 0.0)
    anchor('prison_block_lobby', 39.2, 36.0, 1.0, 0.0, FLR)


def service_block():
    zone('service')
    x0, x1, y0, y1, H, T = 46.0, 72.0, -44.0, -30.0, 4.6, 0.3
    R = lambda a, b: (a, b, 1.5, 2.5, 'bars_room')
    wall('x', y0 + 0.15, x0, x1, 0.0, H, T, 'k_cb', None, [R(49.0, 51.0), R(55.0, 57.0), R(61.0, 63.0), R(67.0, 69.0)], -1)
    wall('x', y1 - 0.15, x0, x1, 0.0, H, T, None, 'k_cb', [R(48.0, 50.0), R(54.0, 56.0), (60.0, 64.0, 0.0, 3.4)], 1)
    wall('y', x0 + 0.15, y0, y1, 0.0, H, T, 'k_cb', None, [R(-40.0, -38.0), R(-36.0, -34.0)], -1)
    wall('y', x1 - 0.15, y0, y1, 0.0, H, T, None, 'k_cb', (), 1)
    roller_door('x', y1, 1, 60.0, 64.0, TOP, 3.4, 'k_door')
    door_panel('x', y1, 1, 66.0, 67.0, TOP, TOP + 2.1, 'k_door')
    band(x0, y0, x1, y1, 0.0, 0.5, 'k_plinth', 0.03); coping(x0, y0, x1, y1, H)
    rect('k_roof', x0 + T, y0 + T, x1 - T, y1 - T, H - 0.6)
    SHELTERS.append((x0, y0, x1, y1, H))
    sign_board('x', y1, 1, 48.0, 57.0, 3.3, 3.8, 'KITCHEN  WORKSHOPS', 'k_sign_m', 'k_white', 0.26)
    for x in (52.0, 62.0): wall_lamp('x', y1, 1, x, 4.0, x > 60)
    ac_unit(52.0, -37.0, H - 0.6); ac_unit(58.0, -37.0, H - 0.6)
    cyl('k_galv', (67.0, -40.0, H - 0.6), (67.0, -40.0, H + 2.6), 0.22, 12, False, None, 0)
    cyl('k_galv', (67.0, -40.0, H + 2.6), (67.0, -40.0, H + 2.75), 0.34, 12, True, 0.2, 500)


def watch_tower(cx, cy, door):
    """door: (dx, dy) the side its door is on."""
    zone('tower_%d' % (0 if cx < 40 else 1))
    h, H = 1.6, 9.5
    for (ax, c, out, a, b) in (('x', cy - h + 0.125, -1, cx - h, cx + h), ('x', cy + h - 0.125, 1, cx - h, cx + h), ('y', cx - h + 0.125, -1, cy - h, cy + h), ('y', cx + h - 0.125, 1, cy - h, cy + h)):
        m = cx if ax == 'x' else cy
        for (za, zb, zw) in ((0.0, 4.8, 3.2), (4.8, H, 6.4)):
            wall(ax, c, a, b, za, zb, 0.25, 'k_pwall' if out < 0 else None, 'k_pwall' if out > 0 else None, [(m - 0.35, m + 0.35, zw, zw + 0.9, 'dark')], out, False)
    collide((cx - h, cy - h, 0.0), (cx + h, cy + h, H))
    if door[0]: door_panel('y', cx + door[0] * h, door[0], cy - 0.45, cy + 0.45, TOP, TOP + 2.05, 'k_door')
    else: door_panel('x', cy + door[1] * h, door[1], cx - 0.45, cx + 0.45, TOP, TOP + 2.05, 'k_door')
    # the deck with its railing, the glazed cabin, the roof with its overhang, two searchlights
    d = 3.1
    box('k_conc_d', (cx - d, cy - d, H), (cx + d, cy + d, H + 0.22), False, True, True)
    for (ax, c, a, b) in (('x', cy - d + 0.05, cx - d, cx + d), ('x', cy + d - 0.05, cx - d, cx + d), ('y', cx - d + 0.05, cy - d, cy + d), ('y', cx + d - 0.05, cy - d, cy + d)):
        for z in (H + 0.7, H + 1.25): abox('k_galv', ax, a, b, c - 0.025, c + 0.025, z - 0.025, z + 0.025, 500)
        for k in range(7):
            s = a + (b - a) * k / 6
            abox('k_galv', ax, s - 0.025, s + 0.025, c - 0.025, c + 0.025, H + 0.22, H + 1.25, 200)
    c2 = 2.1
    for (ax, c, out, a, b) in (('x', cy - c2, -1, cx - c2, cx + c2), ('x', cy + c2, 1, cx - c2, cx + c2), ('y', cx - c2, -1, cy - c2, cy + c2), ('y', cx + c2, 1, cy - c2, cy + c2)):
        abox('k_panel', ax, a, b, c - 0.06, c + 0.06, H + 0.22, H + 1.1, 0)
        face('k_pane', ax, a, b, H + 1.1, H + 2.5, c, out)
        for k in range(5):
            s = a + (b - a) * k / 4
            abox('k_frame', ax, s - 0.04, s + 0.04, c - 0.05, c + 0.05, H + 1.1, H + 2.5, 200)
        abox('k_panel', ax, a, b, c - 0.06, c + 0.06, H + 2.5, H + 2.8, 0)
    cbox('k_roof', (cx - c2 - 0.7, cy - c2 - 0.7, H + 2.8), (cx + c2 + 0.7, cy + c2 + 0.7, H + 3.0), 0.3)
    rect('k_white', cx - c2 - 0.6, cy - c2 - 0.6, cx + c2 + 0.6, cy + c2 + 0.6, H + 2.8, 0, True)
    for (sx, sy) in ((-1, 1), (1, -1)):
        px, py = cx + sx * (c2 + 0.45), cy + sy * (c2 + 0.45)
        cyl('k_black', (px, py, H + 3.0), (px, py, H + 3.25), 0.04, 6, False, None, 200)
        cbox('k_black', (px - 0.2, py - 0.2, H + 3.25), (px + 0.2, py + 0.2, H + 3.6), 0.06, 200)
        box('k_lamp', (px - 0.15, py - 0.15, H + 3.24), (px + 0.15, py + 0.15, H + 3.25), False, True, False, 500)
    cyl('k_galv', (cx, cy, H + 3.0), (cx, cy, H + 5.0), 0.025, 6, False, None, 500)
    LIGHTS.append((cx, cy, H + 2.4))
    SHELTERS.append((cx - c2 - 0.7, cy - c2 - 0.7, cx + c2 + 0.7, cy + c2 + 0.7, H + 3.0))


def flood_mast(x, y, H=14.0, aim=(0, 0)):
    cbox('k_conc', (x - 0.4, y - 0.4, TOP), (x + 0.4, y + 0.4, TOP + 0.35), 0.08, 0, True)
    cyl('k_galv', (x, y, TOP + 0.35), (x, y, H), 0.16, 10, False, 0.09)
    collide((x - 0.16, y - 0.16, TOP), (x + 0.16, y + 0.16, H))
    box('k_galv', (x - 1.1, y - 0.06, H - 0.1), (x + 1.1, y + 0.06, H + 0.05), False, True, True, 500)
    box('k_galv', (x - 0.06, y - 1.1, H - 0.1), (x + 0.06, y + 1.1, H + 0.05), False, True, True, 500)
    for (dx, dy) in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        hx, hy = x + dx * 0.95, y + dy * 0.95
        cbox('k_steel', (hx - 0.26, hy - 0.26, H - 0.42), (hx + 0.26, hy + 0.26, H - 0.1), 0.05, 500)
        rect('k_lamp', hx - 0.21, hy - 0.21, hx + 0.21, hy + 0.21, H - 0.425, 0, True)
    LIGHTS.append((x + aim[0], y + aim[1], H - 1.0))


def prison_yard():
    zone('pyard')
    # the compound's concrete, the lane from the lock, the court
    rect('k_yardc', PX0 + 0.4, PY0 + 0.4, PX1 - 0.4, PY1 - 0.4, TOP + 0.015)
    rect('k_asphalt', GHX1, 1.0, 46.0, 8.0, AS); rect('k_asphalt', 40.0, 8.0, 46.0, 30.0, AS); rect('k_asphalt', 40.0, -30.0, 46.0, 1.0, AS)
    cx0, cx1, cy0, cy1 = 20.0, 35.0, -41.0, -13.0
    rect('k_court', cx0 - 1.5, cy0 - 1.5, cx1 + 1.5, cy1 + 1.5, AS)
    w = 0.06
    z = AS
    p_polyline([pp(cx0, cy0, z), pp(cx1, cy0, z), pp(cx1, cy1, z), pp(cx0, cy1, z), pp(cx0, cy0, z)], w, 'white')
    my = 0.5 * (cy0 + cy1); mx = 0.5 * (cx0 + cx1)
    pline((cx0, my), (cx1, my), w, 'white', z)
    p_polyline([pp(mx + 1.8 * math.cos(TAU * k / 20), my + 1.8 * math.sin(TAU * k / 20), z) for k in range(21)], w, 'white')
    for (yb, sg) in ((cy0, 1), (cy1, -1)):
        p_polyline([pp(mx - 2.45, yb, z), pp(mx - 2.45, yb + sg * 5.8, z), pp(mx + 2.45, yb + sg * 5.8, z), pp(mx + 2.45, yb, z)], w, 'white')
        p_polyline([pp(mx + 1.8 * math.cos(math.pi * k / 10), yb + sg * (5.8 + 1.8 * math.sin(math.pi * k / 10)), z) for k in range(11)], w, 'white')
        p_polyline([pp(mx + 6.75 * math.cos(math.pi * k / 16), yb + sg * (1.575 + 6.75 * math.sin(math.pi * k / 16)), z) for k in range(17)], w, 'white')
        # the hoop: a post behind the line, an arm, the board, the ring
        py = yb - sg * 1.0
        cyl('k_steel', (mx, py, TOP), (mx, py, 3.3), 0.08, 10, False)
        collide((mx - 0.08, py - 0.08, TOP), (mx + 0.08, py + 0.08, 3.3))
        beam('k_steel', (mx, py, 3.25), (mx, yb + sg * 1.1, 3.25), 0.09, None, 200)
        box('k_white', (mx - 0.9, yb + sg * 1.1 - 0.02, 2.9), (mx + 0.9, yb + sg * 1.1 + 0.02, 3.95), False, True, True)
        box('k_black', (mx - 0.3, yb + sg * (1.1 + 0.022) - 0.003, 3.05), (mx + 0.3, yb + sg * (1.1 + 0.022) + 0.003, 3.5), False, False, False, 80)
        disc('k_red', mx, yb + sg * 1.4, 3.05, 0.25, 14, 0.22, False, 200); disc('k_red', mx, yb + sg * 1.4, 3.05, 0.25, 14, 0.22, True, 200)
    # the yard's own fence of 4 m round the court, its gate (open) in the east side
    fence((17.2, -43.6), (38.0, -43.6), 4.0, 'pyard_f', None, False); fence((38.0, -43.6), (38.0, -10.4), 4.0, None, (14.0, 16.4), False)
    fence((38.0, -10.4), (17.2, -10.4), 4.0, None, None, False)
    zone('pyard')
    for y in (-36.0, -27.0, -18.0): bench(18.4, y, False, 2.2)
    for x in (22.0, 23.6):      # a pull-up frame
        cyl('k_steel', (x, -11.6, TOP), (x, -11.6, 2.45), 0.04, 8, False, None, 200)
    cyl('k_steel', (22.0, -11.6, 2.4), (23.6, -11.6, 2.4), 0.03, 8, False, None, 200)
    # Outdoor gym beside the east sideline. The free exercise pads are
    # at x=33.95, clear of the racks and the gate at y=-28.4.
    for y in (-18,-22):
        rect('k_roof',33.15,y-.91,34.76,y+.91,AS+.008)
        for side in (-1,1):
            rect('k_white',33.21,y+side*.82,34.7,y+side*.82+.04,AS+.01)
        x=36.45
        rect('k_roof',35.38,y-1.6,37.64,y+1.6,AS+.009)
        # Captive bar bench with adjustable stops, plates and a padded back.
        for yy in (y-.58,y+.58):
            box('k_steel',(x-.55,yy-.06,AS),(x+.54,yy+.06,AS+.085),False,True,True,120)
            cyl('k_steel',(x,yy,AS),(x,yy,.48),.053,12,True,None,100)
        box('k_black',(x-.19,y-.85,.46),(x+.19,y+.82,.575),True,True,True,160)
        box('k_red',(x-.18,y+.56,.575),(x+.18,y+.81,.63),False,True,True,80)
        yy=y+.46
        for sign in (-1,1):
            xx=x+sign*.57
            cyl('k_galv',(xx,yy,.12),(xx,yy,1.56),.043,14,True,None,150)
            cyl('k_black',(xx,yy,1.54),(xx,yy,1.61),.051,12,True,None,90)
            for k in range(5):
                cyl('k_steel',(xx,yy,.91+k*.1),(xx,yy-.135,.91+k*.1),.018,8,True,None,60)
            for j in range(3):
                px=x+sign*(.70+.075*j)
                r=.22-.036*j
                cyl('k_black',(px-.034,yy-.08,1.348),(px+.034,yy-.08,1.348),r,24,True,None,120)
            collide((xx-.09,yy-.08,AS),(xx+.09,yy+.08,1.58))
        cyl('k_galv',(x-1,yy-.08,1.348),(x+1,yy-.08,1.348),.021,12,True,None,120)
    # A shaded rest area behind the western sideline.
    for y in (-36,-27,-18):
        for end in (-1.35,1.35):
            cyl('k_steel',(17.65,y+end,AS),(17.65,y+end,2.78),.065,12,True,None,180)
            beam('k_galv',(17.65,y+end,1.94),(18.71,y+end,2.65),.058,None,100)
        for k in range(11):
            x=17.43+k*.166
            z=2.78-.07*k/10
            box('k_wood',(x,y-1.56,z),(x+.13,y+1.56,z+.075),False,True,True,180)
        for end in (-1.35,1.35): beam('k_steel',(17.47,y+end,2.72),(19.20,y+end,2.65),.088,None,140)
    anchor('prison_yard', mx, my, 0.0, 1.0, AS)
    anchor('prison_yard_gate', 39.2, -28.4, -1.0, 0.0)
    zone('pmasts')
    flood_mast(39.0, -6.0, 14.0, (-2, -3)); flood_mast(39.0, 26.0, 14.0, (1, 2)); flood_mast(56.0, -24.0, 14.0, (-1, 2)); flood_mast(62.0, 14.0, 14.0, (-2, 2))
    flood_mast(18.4, -45.9 + 36.0, 12.0, (2, -2))


# ================================================================== the perimeter fence (2026-12-13, round 2)
# Round the WHOLE plot, a metre inside its edge: a dark steel palisade of 2.3 m on a low concrete plinth - posts every
# 2.75 m, two rails, pointed pales 15 cm apart (fine detail: drawn within 150 m; beyond, posts, rails and plinth).
# The prison's wall and the car park's fence stand inside it. Where the public road ends: a vehicle gate of 8.4 m
# between brick piers, its two leaves standing open into the plot, and a walkers' gate beside it (open), a name board.
# Notes for whoever reads the sidecar (tests/test_police_station.cpp): `pfence x0 z0 x1 z1 h` a run, `pgate <kind> x y z
# yaw width` a gateway's middle on the fence line, the way one goes in.
PFX, PFY, PFH = 79.0, 54.0, 2.3
PFENCE = []               # (xa, ya, xb, yb): the runs (design frame)
PGATES = []               # (kind, x, y, fx, fy, width)
GATE_V = (-4.2, 4.2)      # the vehicle gateway on the south run (x)
GATE_W = (-6.4, -4.8)     # the walkers' gateway


def pales(axis, o, s0, s1, z0, z1, show=500, pitch=0.15, w=0.07):      # (show 500: at 150 the cut-off drew arcs along the fence from 60 - 150 m)
    n = max(1, int(round((s1 - s0) / pitch)))
    for i in range(n):
        s = s0 + (s1 - s0) * (i + 0.5) / n
        for side in (-1, 1):
            face('k_pal', axis, s - w / 2, s + w / 2, z0, z1 - 0.07, o, side, show)
            a, b = (s - w / 2, s + w / 2) if (axis == 'x') == (side < 0) else (s + w / 2, s - w / 2)
            tri('k_pal', PT(axis, a, o, z1 - 0.07), PT(axis, b, o, z1 - 0.07), PT(axis, s, o, z1), None, show)


def palisade(a, b, zone_name):
    """A run of the palisade from a to b (axis-aligned, design frame)."""
    zone(zone_name)
    axis = 'x' if abs(b[0] - a[0]) > abs(b[1] - a[1]) else 'y'
    (s0, s1), o = (sorted((a[0], b[0])), a[1]) if axis == 'x' else (sorted((a[1], b[1])), a[0])
    z0 = TOP
    abox('k_conc', axis, s0, s1, o - 0.13, o + 0.13, z0, z0 + 0.25, 0)
    abox('k_conc_d', axis, s0, s1, o - 0.15, o + 0.15, z0 + 0.25, z0 + 0.29, 500)
    m = max(1, int(round((s1 - s0) / 2.75)))
    for i in range(m + 1):
        s = s0 + (s1 - s0) * i / m
        lo, hi = PT(axis, s - 0.04, o - 0.04, z0 + 0.25), PT(axis, s + 0.04, o + 0.04, z0 + PFH + 0.12)
        box('k_pal', lo, hi, False, False, True, 0)
    for z in (z0 + 0.52, z0 + 2.02): abox('k_pal', axis, s0, s1, o - 0.02, o + 0.02, z - 0.025, z + 0.025, 500)
    pales(axis, o + 0.025, s0 + 0.06, s1 - 0.06, z0 + 0.34, z0 + PFH)
    collide(PT(axis, s0, o - 0.08, z0), PT(axis, s1, o + 0.08, z0 + PFH), True)
    PFENCE.append((a[0], a[1], b[0], b[1]))


def gate_leaf(axis, o, s0, s1, show=0):
    """A gate's leaf of the same palisade in a frame (it stands open)."""
    z0, z1 = TOP + 0.08, TOP + PFH
    for (a, b, za, zb) in ((s0, s1, z0, z0 + 0.07), (s0, s1, z1 - 0.3, z1 - 0.23), (s0, s0 + 0.07, z0, z1 - 0.1), (s1 - 0.07, s1, z0, z1 - 0.1)):
        abox('k_pal', axis, a, b, o - 0.03, o + 0.03, za, zb, show)
    L = math.hypot(s1 - s0, z1 - z0 - 0.4)
    beam('k_pal', PT(axis, s0 + 0.05, o, z0 + 0.05), PT(axis, s1 - 0.05, o, z1 - 0.28), 0.04, None, 200)
    pales(axis, o + 0.035, s0 + 0.08, s1 - 0.08, z0 + 0.07, z1)
    collide(PT(axis, s0, o - 0.05, TOP), PT(axis, s1, o + 0.05, z1), True)


def gate_pier(x, y, lamp=False):
    cbox('k_brick', (x - 0.3, y - 0.3, TOP), (x + 0.3, y + 0.3, TOP + 2.75), 0.03, 0, True)
    cbox('k_plinth', (x - 0.33, y - 0.33, TOP), (x + 0.33, y + 0.33, TOP + 0.3), 0.03)
    cbox('k_conc_d', (x - 0.37, y - 0.37, TOP + 2.75), (x + 0.37, y + 0.37, TOP + 2.87), 0.04)
    if lamp:
        cbox('k_frame', (x - 0.12, y - 0.12, TOP + 2.87), (x + 0.12, y + 0.12, TOP + 2.93), 0.03, 200)
        ball('k_lamp', (x, y, TOP + 3.08), 0.16, 10, 6, 1.0, 500)
        LIGHTS.append((x, y + 0.5, TOP + 3.0))


def perimeter():
    X, Y = PFX, PFY
    # the south run (the road's side) with its two gateways, then east, north, west; long runs in stretches of ~53 m
    def runs(a, b, tag):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        k = max(1, int(round(L / 53.0)))
        for i in range(k):
            pa = (a[0] + (b[0] - a[0]) * i / k, a[1] + (b[1] - a[1]) * i / k); pb = (a[0] + (b[0] - a[0]) * (i + 1) / k, a[1] + (b[1] - a[1]) * (i + 1) / k)
            palisade(pa, pb, '%s%d' % (tag, i))
    runs((-X, -Y), (GATE_W[0] - 0.6, -Y), 'pf_sw')
    runs((GATE_V[1] + 0.6, -Y), (X, -Y), 'pf_se')
    runs((X, -Y), (X, Y), 'pf_e'); runs((X, Y), (-X, Y), 'pf_n'); runs((-X, Y), (-X, -Y), 'pf_w')
    zone('pf_gate')
    for (x, y) in ((-X, -Y), (X, -Y), (X, Y), (-X, Y)):      # the corner posts
        cbox('k_pal', (x - 0.07, y - 0.07, TOP), (x + 0.07, y + 0.07, TOP + PFH + 0.3), 0.02)
    # the gateways: brick piers with a stone cap, a lamp on the vehicle gate's two
    gate_pier(GATE_V[1] + 0.3, -Y, True); gate_pier(GATE_V[0] - 0.3, -Y, True); gate_pier(GATE_W[0] - 0.3, -Y)
    PFENCE.append((GATE_W[0] - 0.6, -Y, GATE_W[0], -Y)); PFENCE.append((GATE_W[1], -Y, GATE_V[0], -Y)); PFENCE.append((GATE_V[1], -Y, GATE_V[1] + 0.6, -Y))      # (the piers close the line)
    # the leaves, OPEN: each vehicle leaf (4.2 m) stands along the spine's edge into the plot, the walkers' leaf beside its pier
    gate_leaf('y', GATE_V[0], -Y + 0.1, -Y + 4.3); gate_leaf('y', GATE_V[1], -Y + 0.1, -Y + 4.3)
    gate_leaf('y', GATE_W[0], -Y + 0.1, -Y + 1.7)
    for x in (GATE_V[0], GATE_V[1]):      # a stop for each open leaf, a drop bolt's socket in the middle
        box('k_steel', (x - 0.05, -Y + 4.2, TOP), (x + 0.05, -Y + 4.3, TOP + 0.12), False, False, True, 80)
    box('k_steel', (-0.06, -Y - 0.06, TOP + 0.03), (0.06, -Y + 0.06, TOP + 0.045), False, False, True, 80)
    # the name board on the fence east of the gate, read from the road; a plate on the walkers' pier
    sign_board('x', -Y - 0.06, -1, 5.6, 10.8, TOP + 1.46, TOP + 2.06, 'POLICE STATION', 'k_sign_b', 'k_letters', 0.36)
    sign_board('x', -Y - 0.06, -1, 5.6, 10.8, TOP + 0.82, TOP + 1.42, 'SHORESIDE PRISON', 'k_sign_m', 'k_white', 0.34)      # (letters of 34 cm, strokes of 5: at 26 cm the line broke up into dashes from 25 m)
    for x in (5.6, 10.8): box('k_pal', (x - 0.04, -Y - 0.1, TOP + 0.25), (x + 0.04, -Y - 0.02, TOP + 2.1), False, False, True, 200)
    # the walkers' way in: pavers from their gate along the spine's west side to the forecourt
    zone('ground')
    rect('k_paver', -9.4, -HY, -4.3, -33.15, TOP + 0.02)
    PGATES.append(('vehicle', 0.0, -Y, 0.0, 1.0, GATE_V[1] - GATE_V[0]))
    PGATES.append(('walk', 0.5 * (GATE_W[0] + GATE_W[1]), -Y, 0.0, 1.0, GATE_W[1] - GATE_W[0]))


def far_model():
    """The same place for kilometres away: blocks."""
    zone('far')
    rect('k_slab', -HX, -HY, HX, HY, TOP)
    box('k_brick', (SX0, SY0, 0.0), (SX1, SY1, F1)); box('k_clad', (SX0, SY0, F1), (SX1, SY1, PAR)); box('k_panel', (LBX0, SY0 - 0.6, 0.0), (LBX1, SY0, PAR + 0.5))
    box('k_brick', (SX0, SY1, 0.0), (-46.0, 12.0, 4.9)); box('k_clad_d', (-36.0, -1.0, PAR), (-31.0, 2.0, PAR + 1.9))
    for (ax, c, a, b) in (('x', PY0 + 0.2, PX0, PX1), ('x', PY1 - 0.2, PX0, PX1), ('y', PX1 - 0.2, PY0, PY1), ('y', PX0 + 0.2, PY0, PY1)):
        abox('k_pwall', ax, a, b, c - 0.2, c + 0.2, 0.0, PWH + 0.6, 0)
    box('k_brick_d', (GHX0, GHY0, 0.0), (GHX1, GHY1, GHH)); box('k_cb', (CBX0, CBY0, 0.0), (CBX1, CBY1, 7.3)); box('k_cb', (CBX1, 33.0, 0.0), (CBX1 + 3.0, 39.0, 8.4))
    box('k_cb', (46.0, -44.0, 0.0), (72.0, -30.0, 4.6))
    for (cx, cy) in ((20.5, -45.5), (73.0, 45.0)):
        box('k_pwall', (cx - 1.6, cy - 1.6, 0.0), (cx + 1.6, cy + 1.6, 9.5)); box('k_pane', (cx - 2.1, cy - 2.1, 9.5), (cx + 2.1, cy + 2.1, 12.3)); box('k_roof', (cx - 2.8, cy - 2.8, 12.3), (cx + 2.8, cy + 2.8, 12.5))
    beam('k_galv', (-72.0, 9.0, 0.0), (-72.0, 9.0, 24.0), 0.9)
    for (ax, c, a, b) in (('x', -PFY, -PFX, PFX), ('x', PFY, -PFX, PFX), ('y', -PFX, -PFY, PFY), ('y', PFX, -PFY, PFY)):      # (the perimeter fence: its plinth)
        abox('k_conc', ax, a, b, c - 0.13, c + 0.13, TOP, TOP + 0.3, 0)


# ================================================================== BUILD
ground()
station()
station_yard()
prison_wall()
gatehouse()
cell_block()
service_block()
watch_tower(20.5, -45.5, (1, 0))
watch_tower(73.0, 45.0, (-1, 0))
prison_yard()
perimeter()
anchor('entry_in', 1.75, -HY + 3.0, 0.0, 1.0, AS)          # the public road's end: the lane in, the lane out
anchor('entry_out', -1.75, -HY + 3.0, 0.0, -1.0, AS)
anchor('spine_station', 1.75, -30.0, 0.0, 1.0, AS)         # on the spine abreast of the forecourt's aisle
anchor('spine_prison', 1.75, 2.0, 0.0, 1.0, AS)            # ... of the prison's lane
anchor('spine_yard', 1.75, 28.0, 0.0, 1.0, AS)             # ... of the car park's gate
anchor('visitor_strip', -30.0, -28.5, -1.0, 0.0, AS)

# ---- the turn: colliders, lamps, roofs, zones (the triangles were turned as they were made)
def rbox(lo, hi):
    a, b = ROT(lo), ROT(hi)
    return tuple(min(p, q) for p, q in zip(a, b)), tuple(max(p, q) for p, q in zip(a, b))
COL[:] = [rbox(lo, hi) for (lo, hi) in COL]
LIGHTS[:] = [ROT(p) for p in LIGHTS]
LIGHTS_IN[:] = [ROT(p) + (p[3],) for p in LIGHTS_IN]
def rrect(x0, y0, x1, y1):
    a, b = rot2(x0, y0), rot2(x1, y1)
    return min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])
SHELTERS[:] = [rrect(x0, y0, x1, y1) + (top,) for (x0, y0, x1, y1, top) in SHELTERS]

tris = write_mesh(os.path.join(OUT, 'police.mesh'))
paint_write(os.path.join(OUT, 'police.paint'), 1120, "the police station's and the prison's markings, in the place's frame (as police.col). Written by tools/police_station/make_police_station.py.")
PXR = rrect(-HX, -HY, HX, HY)
with open(os.path.join(OUT, 'police.col'), 'w', newline='\n') as f:
    f.write("# police.mesh's sidecar: colliders, lamps, roofs, the paving, the insides' zones, and the ANCHORS - game space (x east,\n")
    f.write("# y up, z south) from the place's `at` (the plot's centre on the ground). Written by tools/police_station/make_police_station.py.\n")
    col_lines(f)
    f.write('pad %.3f %.3f %.3f %.3f %.3f %.3f\n' % (PXR[0], -PXR[3], PXR[2], -PXR[1], TOP, TOP))
    f.write('nograss %.3f %.3f %.3f %.3f\n' % (PXR[0] - 0.4, -PXR[3] - 0.4, PXR[2] + 0.4, -PXR[1] + 0.4))
    for (st, lo, hi, m) in ZONES:
        a, b = rbox(lo, hi)
        f.write('zone %s %.3f %.3f %.3f %.3f %.3f %.3f %.0f\n' % (st, a[0], a[2], -b[1], b[0], b[2], -a[1], m))
    f.write('# THE PERIMETER FENCE: `pfence x0 z0 x1 z1 h` a run of it (a gate\'s piers too), `pgate <kind> x y z yaw width` a gateway\'s middle on its line, the way in.\n')
    for (xa, ya, xb, yb) in PFENCE:
        r = rrect(xa, ya, xb, yb)
        f.write('pfence %.3f %.3f %.3f %.3f %.3f\n' % (r[0], -r[3], r[2], -r[1], PFH))
    for (kind, x, y, fx, fy, w) in PGATES:
        rx, ry = rot2(x, y)
        f.write('pgate %s %.3f %.3f %.3f %.4f %.3f\n' % (kind, rx, TOP, -ry, pyaw(fx, fy), w))
    f.write('# ANCHORS (engine/police_station.h): `anchor <name> x y z yaw` - yaw in radians, forward = (sin yaw, ., -cos yaw).\n')
    f.write('#   police_bay_0..9 the police cars\' bays (the car\'s middle, nose in) | garage_bay_0..2 before the roller doors (nose to the door)\n')
    f.write('#   entry_in / entry_out the lanes at the public road\'s end | spine_* on the spine abreast of each turn | visitor_strip the aisle before the visitors\' bays\n')
    f.write('#   yard_gate_in / _out the car park\'s gateway (each lane, its way) | yard_lane_in / _out 16 m inside it\n')
    f.write('#   station_door outside the entrance, facing in | station_lobby | booking_desk before the desk, facing it | booking_officer behind it\n')
    f.write('#   station_cells_door the corridor\'s start | station_cell_0..2 inside each holding cell, facing its door | station_release on the plaza\n')
    f.write('#   prison_gate / prison_gate_out before the vehicle lock (in / out lane) | prison_sally inside it | prison_gate_inner in the compound\n')
    f.write('#   prison_block_door / prison_block_lobby the cell block | prison_cell_0..7 inside each cell, facing its door\n')
    f.write('#   prison_yard the court\'s middle | prison_yard_gate | prison_visitors_door | release where a freed prisoner stands, outside the wall\n')
    for (nm, x, y, z, fx, fy) in ANCHORS:
        rx, ry = rot2(x, y)
        f.write('anchor %s %.3f %.3f %.3f %.4f\n' % (nm, rx, z, -ry, pyaw(fx, fy)))
# (a roof's sixth number: metres of paving round it kept clear of snow)
_col = os.path.join(OUT, 'police.col')
_lines = [(ln.rstrip('\n') + ' 1.500\n') if ln.startswith('shelter ') and len(ln.split()) == 6 else ln for ln in open(_col)]
open(_col, 'w', newline='\n').writelines(_lines)
with open(os.path.join(OUT, 'parking.col'), 'w', newline='\n') as f:
    f.write("# the visitors' strip before the police station: the bays a parked car may stand in (place.pkg `parked`) -\n# `bay x y z yaw toward`, game space from the place's `at`\n")
    for (x, y, fx, fy, toward) in PARK:
        rx, ry = rot2(x, y)
        f.write('bay %.3f %.3f %.3f %.4f %.2f\n' % (rx, AS, -ry, pyaw(fx, fy), toward))
zones = {}
for g, v in G.items(): zones[g.split('.')[0]] = zones.get(g.split('.')[0], 0) + len(v) // 3
print('POLICE', tris, 'triangles in', len(G), 'groups,', len(zones), 'zones; colliders', len(COL), 'lights', len(LIGHTS), len(LIGHTS_IN), 'anchors', len(ANCHORS), 'bays', len(PARK))
print('ZONES', sorted(zones.items(), key=lambda kv: -kv[1]))
print('MATERIALS', sorted(set(g.split('.')[1].split('@')[0] for g in G)))

FULL = dict(G); G.clear()
far_model()
far_tris = write_mesh(os.path.join(OUT, 'police_far.mesh'))
print('FAR', far_tris, 'triangles')
G.clear(); G.update(FULL)

PREVIEW = {
    'k_slab': (0.55, 0.55, 0.53), 'k_conc': (0.6, 0.6, 0.58), 'k_conc_d': (0.38, 0.38, 0.37), 'k_asphalt': (0.14, 0.14, 0.15), 'k_paver': (0.62, 0.58, 0.52), 'k_kerb': (0.5, 0.5, 0.48),
    'k_brick': (0.55, 0.30, 0.22), 'k_brick_d': (0.40, 0.24, 0.19), 'k_clad': (0.82, 0.83, 0.82), 'k_clad_d': (0.42, 0.45, 0.48), 'k_panel': (0.10, 0.14, 0.22), 'k_plinth': (0.16, 0.16, 0.17),
    'k_band': (0.75, 0.75, 0.72), 'k_coping': (0.25, 0.26, 0.28), 'k_roof': (0.2, 0.2, 0.22), 'k_frame': (0.08, 0.09, 0.1), 'k_sill': (0.6, 0.6, 0.58), 'k_window': (0.12, 0.2, 0.28), 'k_pane': (0.1, 0.16, 0.2),
    'k_glass': (0.45, 0.6, 0.66), 'k_door': (0.12, 0.2, 0.36), 'k_door_in': (0.5, 0.52, 0.55), 'k_steel': (0.3, 0.31, 0.33), 'k_galv': (0.62, 0.63, 0.64), 'k_wire': (0.5, 0.51, 0.52), 'k_bar': (0.25, 0.26, 0.28),
    'k_white': (0.9, 0.9, 0.88), 'k_black': (0.03, 0.03, 0.03), 'k_yellow': (0.9, 0.7, 0.05), 'k_red': (0.7, 0.07, 0.05), 'k_sign_b': (0.05, 0.16, 0.6), 'k_sign_m': (0.06, 0.12, 0.3), 'k_letters': (1, 1, 1),
    'k_lamp': (1, 0.97, 0.9), 'k_lamp_in': (1, 0.97, 0.9), 'k_lamp_can': (1, 0.97, 0.9), 'k_lamp_b': (0.1, 0.3, 1.0), 'k_lamp_r': (1, 0.1, 0.05), 'k_lamp_a': (1, 0.55, 0.05), 'k_lamp_g': (0.1, 0.9, 0.2),
    'k_wall': (0.8, 0.8, 0.76), 'k_floor': (0.5, 0.5, 0.5), 'k_floor_p': (0.42, 0.44, 0.42), 'k_ceil': (0.9, 0.9, 0.88), 'k_desk': (0.3, 0.2, 0.12), 'k_desk_top': (0.75, 0.75, 0.72), 'k_seat': (0.1, 0.2, 0.5),
    'k_seat_d': (0.08, 0.08, 0.09), 'k_unit': (0.6, 0.62, 0.63), 'k_cork': (0.55, 0.4, 0.25), 'k_bunk': (0.35, 0.36, 0.38), 'k_mattress': (0.3, 0.4, 0.5), 'k_pillow': (0.85, 0.85, 0.82), 'k_flag': (0.05, 0.15, 0.55), 'k_flag_w': (0.9, 0.9, 0.88), 'k_pal': (0.06, 0.07, 0.08), 'k_text': (0.92, 0.92, 0.9),
    'k_wood': (0.5, 0.35, 0.2), 'k_pwall': (0.66, 0.65, 0.62), 'k_cb': (0.6, 0.56, 0.5), 'k_cb_u': (0.7, 0.68, 0.64), 'k_yardc': (0.5, 0.5, 0.49), 'k_court': (0.16, 0.3, 0.24),
}
if PREVIEWS:
    R3 = lambda p: ROT(p)
    shots = [('air', (-40.0, -190.0, 130.0), (0.0, 0.0, 0.0), 30.0), ('front', (-44.0, -40.0, 2.2), (-44.0, -12.0, 3.2), 22.0), ('yard', (-12.0, 48.0, 9.0), (-55.0, 14.0, 1.0), 22.0),
             ('gate', (-2.0, -14.0, 3.0), (14.0, 5.0, 2.6), 22.0), ('prison', (118.0, -70.0, 45.0), (46.0, 0.0, 0.0), 30.0), ('lobby', (-39.2, -11.6, 1.75), (-48.0, -6.0, 1.2), 14.0),
             ('cells', (-37.5, -10.7, 1.7), (-28.0, -9.2, 1.2), 14.0), ('wing', (38.6, 36.0, 1.75), (56.0, 36.0, 1.4), 14.0), ('court', (39.5, -8.0, 7.0), (27.0, -30.0, 1.0), 20.0)]
    try:
        preview(os.path.join(os.environ.get('POLICE_PREVIEW_DIR') or OUT, 'preview_'), [(nm, R3(a), R3(t), l) for (nm, a, t, l) in shots], PREVIEW)
    except Exception as e:
        import traceback; traceback.print_exc()

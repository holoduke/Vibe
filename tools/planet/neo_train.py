# NEO CITY'S TRAIN: one car of it (neo_line.py puts them on the rails; docs/systems/highmill.md "The train"). Its front to the east, its middle over the rails at (0, 0, 0), y up from them.
# A shell with real windows and doorways, and inside it a floor level with the platforms, benches along the walls, poles, lines of light and an open way from car to car. Beyond NEAR m the
# inside is not drawn: dark panes stand in the windows and doorways then.
# THE MEASURES are npc/train_ride.h's too - where the seats, the doorways and the floor are: keep in step.
# The four sets of door leaves are parts of their own, for sector_logic's `door`: <car>_lf <car>_lb <car>_rf <car>_rb - on the left or the right of the way, sliding to the front or the back.
import math
import kit_lib as K
from kit_lib import box, poly, tri, move, cyl, part
import highmill_street as street, highmill_air as air

NEAR = 150
FLOOR, SILL, HEAD, DOOR_TOP = 0.92, 1.62, 2.72, 2.80
OUT, IN = 1.28, 1.20                                        # the side: its skin, its lining
DOORS, HALF = (-3.1, 3.1), 0.62                              # the doorways' middles, half of one
SEAT_X, CUSHION = 0.90, FLOOR + 0.45
ROOF = [(1.28, 2.90), (1.277, 3.02), (1.255, 3.13), (1.20, 3.22), (1.10, 3.285), (0.92, 3.325), (0.55, 3.34), (0.0, 3.345)]
UNDER = [(0.0, 0.50), (0.75, 0.505), (1.02, 0.53), (1.17, 0.59), (1.25, 0.70), (1.278, 0.82), (1.28, 0.92)]
CEIL = [(1.20, 2.90), (1.165, 2.98), (1.06, 3.045), (0.80, 3.075), (0.0, 3.08)]
fine = lambda g: '%s@%d' % (g, NEAR)
far = lambda g: '%s@-%d' % (g, NEAR)


def extrude(g, prof, x0, x1, inward=False):
    """A profile (z, y), from one edge to the other, drawn along x; smooth across. Its front lies away from the car's middle (or toward it)."""
    n = len(prof); N = []
    for i in range(n):
        a, b = prof[max(i - 1, 0)], prof[min(i + 1, n - 1)]; q = (b[0] - a[0], b[1] - a[1]); v = (0.0, -q[0], q[1]); l = math.hypot(v[1], v[2]); v = (0.0, v[1] / l, v[2] / l)
        if (v[1] * (prof[i][1] - 1.9) + v[2] * prof[i][0] < 0) != inward: v = (0.0, -v[1], -v[2])
        N.append(v)
    for i in range(n - 1):
        P = [(x0, prof[i][1], prof[i][0]), (x1, prof[i][1], prof[i][0]), (x1, prof[i + 1][1], prof[i + 1][0]), (x0, prof[i + 1][1], prof[i + 1][0])]; M = [N[i], N[i], N[i + 1], N[i + 1]]
        for t in ((0, 1, 2), (0, 2, 3)):
            p, m = [P[k] for k in t], [M[k] for k in t]; a, b = [p[1][k] - p[0][k] for k in range(3)], [p[2][k] - p[0][k] for k in range(3)]
            f = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
            if sum(f[k] * (m[0][k] + m[1][k] + m[2][k]) for k in range(3)) < 0: p, m = [p[0], p[2], p[1]], [m[0], m[2], m[1]]
            tri(g, *p, tuple(m))


def both(prof): return [(-z, y) for z, y in prof] + [(z, y) for z, y in reversed(prof[:-1])] if prof[-1][0] == 0 else [(-z, y) for z, y in reversed(prof)] + prof[1:]


def side(s, holes, x0, x1, skin):
    """One side: the skin outside, the lining inside, the windows' and doorways' reveals between them. holes: x0, x1, y0, y1."""
    us = sorted({x0, x1} | {h[k] for h in holes for k in (0, 1)}); ys = sorted({FLOOR, 2.90} | {h[k] for h in holes for k in (2, 3)})
    for a, b in zip(us, us[1:]):
        for c, d in zip(ys, ys[1:]):
            if any(h[0] < b - 1e-4 and h[1] > a + 1e-4 and h[2] < d - 1e-4 and h[3] > c + 1e-4 for h in holes): continue
            poly(skin, [(a, c, s * OUT), (b, c, s * OUT), (b, d, s * OUT), (a, d, s * OUT)], (0, 0, s))
            poly(fine('car_in'), [(a, c, s * IN), (b, c, s * IN), (b, d, s * IN), (a, d, s * IN)], (0, 0, -s))
    for a, b, c, d in holes:
        for P, f in (([(a, c), (a, d)], (1, 0, 0)), ([(b, c), (b, d)], (-1, 0, 0)), ([(a, d), (b, d)], (0, -1, 0)), ([(a, c), (b, c)], (0, 1, 0))):
            (p, q), (u, v) = P; poly(fine('fly_k'), [(p, q, s * IN), (u, v, s * IN), (u, v, s * OUT), (p, q, s * OUT)], f)


def pane(s, a, b, c, d, z):
    for o in (1, -1): poly(fine('rail_glass'), [(a, c, s * z), (b, c, s * z), (b, d, s * z), (a, d, s * z)], (0, 0, o))
    poly(far('train_win'), [(a, c, s * z), (b, c, s * z), (b, d, s * z), (a, d, s * z)], (0, 0, s))


own = lambda line: fine('car_c' if line == 'fly_c' else 'car_m')      # (the car's colour, inside: a light of its own, no lamp - a lamp is never left out from afar)


def bench(x0, x1, n, s, line):
    """Seats along the wall, n of them; their fronts to the aisle."""
    z = lambda v: s * v
    box(fine('car_dark'), (x0, FLOOR, z(0.84)), (x1, CUSHION - 0.10, z(IN)))
    box(fine('metal_l'), (x0, CUSHION - 0.10, z(0.66)), (x1, CUSHION - 0.075, z(IN)))
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n + 0.014, x0 + (x1 - x0) * (i + 1) / n - 0.014
        box(fine('car_seat'), (a, CUSHION - 0.075, z(0.665)), (b, CUSHION, z(1.12)), batter=0.012)
        poly(fine('car_seat'), [(a, CUSHION, z(1.10)), (b, CUSHION, z(1.10)), (b, SILL - 0.03, z(1.165)), (a, SILL - 0.03, z(1.165))], (0, 0.2, -s))
        poly(fine('car_seat'), [(a, SILL - 0.03, z(1.165)), (b, SILL - 0.03, z(1.165)), (b, SILL - 0.02, z(IN)), (a, SILL - 0.02, z(IN))], (0, 1, 0))
    box(own(line), (x0, CUSHION - 0.125, z(0.845)), (x1, CUSHION - 0.110, z(0.835)))


def saloon(kind, line):
    """Everything inside; for the middle car, or one whose cab is at its front."""
    end = kind != 'middle'; x0, x1 = -5.56, 3.96 if end else 5.56
    poly(fine('car_floor'), [(x0, FLOOR, -IN), (x1, FLOOR, -IN), (x1, FLOOR, IN), (x0, FLOOR, IN)], (0, 1, 0))
    extrude(fine('car_in'), both(CEIL), x0, x1, inward=True)
    for s in (1, -1):
        box(fine('car_led'), (x0 + 0.15, 3.062, s * 0.62 - 0.05), (x1 - 0.15, 3.075, s * 0.62 + 0.05), skip='Y')
        box(own(line), (x0 + 0.15, 3.066, s * 0.72 - 0.008), (x1 - 0.15, 3.078, s * 0.72 + 0.008), skip='Y')
        # the rail overhead with its loops, and the poles where the benches end
        cyl(fine('metal_l'), (x0 + 0.5, 2.74, s * 0.50), (x1 - 0.4, 2.74, s * 0.50), 0.014, 6, caps=False)
        x = x0 + 0.75
        while x < x1 - 0.6:
            box(fine('car_dark'), (x - 0.016, 2.56, s * 0.50 - 0.004), (x + 0.016, 2.74, s * 0.50 + 0.004)); box(fine('car_seat'), (x - 0.055, 2.535, s * 0.50 - 0.010), (x + 0.055, 2.56, s * 0.50 + 0.010)); x += 0.58
        for x in (-3.86, -2.32, 2.32) + (() if end else (3.86,)): cyl(fine('metal_l'), (x, FLOOR, s * 0.66), (x, 3.06, s * 0.66), 0.017, 8, caps=False)
        bench(-2.25, 2.25, 8, s, line); bench(-5.04, -3.93, 2, s, line)
        if not end: bench(3.93, 5.04, 2, s, line)
        # a screen of glass at each bench's end, toward the doorway
        for x in (-3.89, -2.29, 2.29) + (() if end else (3.89,)):
            box(fine('car_in'), (x - 0.012, FLOOR + 0.12, s * 0.68), (x + 0.012, 1.66, s * IN))
            for o in (1, -1): poly(fine('rail_glass'), [(x, 1.66, s * 0.68), (x, 1.66, s * IN), (x, 2.34, s * IN), (x, 2.34, s * 0.68)], (o, 0, 0))
        # over each doorway: where it goes. Before it: a bright edge in the floor
        for d in DOORS:
            box('black@%d' % NEAR, (d - 0.60, 2.812, s * (IN - 0.012)), (d + 0.60, 2.89, s * IN)); w = s * (IN - 0.014)
            street.panel(fine('script_c' if line == 'fly_c' else 'script_m'), d - 0.58, d + 0.58, 2.822, 2.882, w, 60, 12.0, 1.0, -s)
            box(fine('metal_l'), (d - HALF, FLOOR - 0.03, s * IN), (d + HALF, FLOOR + 0.004, s * (OUT + 0.03))); box(fine('band_l'), (d - HALF, FLOOR, s * (IN - 0.10)), (d + HALF, FLOOR + 0.004, s * (IN - 0.02)))
        # the cupboards beside the way through
        for x in (x0,) + (() if end else (x1,)):
            a, b = (x, x + 0.46) if x < 0 else (x - 0.46, x); box(fine('car_dark'), (a, FLOOR, s * 0.62), (b, 2.90, s * IN)); w = b + 0.004 if x < 0 else a - 0.004
    # its ends: a wall with the way through in it, or the cab's, with a door
    for x in (x0, x1):
        cab = end and x > 0; f = -1 if x > 0 else 1; h = 2.86
        if cab:
            poly(fine('car_in'), [(x, FLOOR, -IN), (x, FLOOR, IN), (x, 2.90, IN), (x, 2.90, -IN)], (f, 0, 0)); poly(fine('car_in'), [(x, 2.90, -IN), (x, 2.90, IN), (x, 3.07, 0.9), (x, 3.07, -0.9)], (f, 0, 0))
            box(fine('car_dark'), (x - 0.015, FLOOR, -0.42), (x, 2.80, 0.42)); box(fine('black'), (x - 0.025, 1.85, -0.30), (x - 0.015, 2.62, 0.30)); box(fine('metal_l'), (x - 0.05, 1.70, 0.30), (x - 0.015, 1.74, 0.38))
            for s in (1, -1): box('black@%d' % NEAR, (x - 0.02, 1.95, s * 0.82 - 0.26), (x, 2.55, s * 0.82 + 0.26)); media_x(fine('script_a'), x - 0.022, s * 0.82 - 0.24, s * 0.82 + 0.24, 1.98, 2.52, 70 + s, 5.0, 5.0)
        else:
            for a, b, c, d in ((-IN, -0.47, FLOOR, 2.90), (0.47, IN, FLOOR, 2.90), (-0.47, 0.47, h, 2.90)): poly(fine('car_in'), [(x, c, a), (x, c, b), (x, d, b), (x, d, a)], (f, 0, 0))
            poly(fine('car_in'), [(x, 2.90, -IN), (x, 2.90, IN), (x, 3.07, 0.9), (x, 3.07, -0.9)], (f, 0, 0))


def media_x(g, x, z0, z1, y0, y1, number, w, h):
    """A picture in the plane x, looking to -x."""
    street.media(g, (x, y0, z0), (x, y0, z1), (x, y1, z1), (x, y1, z0), number, w, h)


def gangway(x, s, r):
    """The bellows at one end, half of the way to the next car (its other half is a hair wider: they fold into each other in a bend)."""
    a, b = sorted((x, x + s * 0.36)); Y = (0.78 - r, 3.08 + r); Z = 1.04 + r
    for z in (1, -1):
        for i in range(4):
            u, v = a + (b - a) * i / 4, a + (b - a) * (i + 1) / 4; m = 0.5 * (u + v)
            for p, q, k in ((u, m, -1), (m, v, 1)):
                e = (0.0, -0.05) if k < 0 else (-0.05, 0.0); poly('fly_k', [(p, Y[0], z * (Z + e[0])), (q, Y[0], z * (Z + e[1])), (q, Y[1], z * (Z + e[1])), (p, Y[1], z * (Z + e[0]))], (0, 0, z))
        poly(fine('car_dark'), [(a, FLOOR, z * 0.47), (b, FLOOR, z * 0.47), (b, 2.86, z * 0.47), (a, 2.86, z * 0.47)], (0, 0, -z))
        poly('fly_k', [(b if s > 0 else a, Y[0], z * 0.47), (b if s > 0 else a, Y[0], z * Z), (b if s > 0 else a, Y[1], z * Z), (b if s > 0 else a, Y[1], z * 0.47)], (s, 0, 0))
    poly('fly_k', [(a, Y[1], -Z), (b, Y[1], -Z), (b, Y[1], Z), (a, Y[1], Z)], (0, 1, 0)); poly('fly_k', [(a, Y[0], -Z), (b, Y[0], -Z), (b, Y[0], Z), (a, Y[0], Z)], (0, -1, 0))
    poly(fine('metal_d'), [(a, FLOOR, -0.47), (b, FLOOR, -0.47), (b, FLOOR, 0.47), (a, FLOOR, 0.47)], (0, 1, 0)); poly(fine('car_dark'), [(a, 2.86, -0.47), (b, 2.86, -0.47), (b, 2.86, 0.47), (a, 2.86, 0.47)], (0, -1, 0))
    poly(far('fly_k'), [(x, Y[0], -Z), (x, Y[0], Z), (x, Y[1], Z), (x, Y[1], -Z)], (s, 0, 0))


def car(kind, paint, line):
    """kind: head, middle, tail (a head turned round)."""
    end = kind != 'middle'; x1 = 4.4 if end else 5.6
    with move(0, 0, 0, 180.0 if kind == 'tail' else 0.0):
        extrude(paint, both(ROOF), -5.6, x1); extrude(paint, both(UNDER[::-1])[::-1], -5.6, x1)
        holes = [(d - HALF, d + HALF, FLOOR, DOOR_TOP) for d in DOORS] + [(a, a + 1.42, SILL, HEAD) for a in (-2.21, -0.71, 0.79)] + [(-5.30, -3.96, SILL, HEAD)] + ([] if end else [(3.96, 5.30, SILL, HEAD)])
        for s in (1, -1):
            side(s, holes, -5.6, x1, paint)
            for a, b, c, d in holes[2:]: pane(s, a, b, c, d, 1.262)
            Q = lambda g, a, b, c, d, e=0.0: poly(g, [(a, c, s * (OUT + 0.006 + e)), (b, c, s * (OUT + 0.006 + e)), (b, d, s * (OUT + 0.006 + e)), (a, d, s * (OUT + 0.006 + e))], (0, 0, s))
            # a line of light low on its side and a dark band with the windows in it, between the doorways
            X = [-5.6] + [v for d in DOORS for v in (d - HALF, d + HALF)] + [x1]
            for a, b in zip(X[::2], X[1::2]):
                Q(line, a + 0.02, b - 0.02, 1.02, 1.08); Q('fly_k', a, b, HEAD, 2.80); Q('fly_k', a, b, 1.52, SILL)
                w = [h for h in holes[2:] if a < h[0] < b]
                for u, v in zip([a] + [h[1] for h in w], [h[0] for h in w] + [b]): Q('fly_k', u, v, SILL, HEAD)
            for d in DOORS:                                  # (the doorway from far: its leaves, shut)
                Q(far('fly_k'), d - HALF, d + HALF, FLOOR, DOOR_TOP); Q(far('train_win'), d - 0.55, d - 0.05, 1.35, 2.66, 0.004); Q(far('train_win'), d + 0.05, d + 0.55, 1.35, 2.66, 0.004)
                box(fine('fly_k'), (d - 1.24, DOOR_TOP, s * OUT), (d + 1.24, 2.86, s * (OUT + 0.045)))      # (the rail they run on)
        saloon(kind, line)
        for d in (-3.6, 2.6): box('fly_k', (d - 0.9, 0.12, -0.95), (d + 0.9, 0.55, 0.95))      # the wheels' boxes, astride the guide rail
        for d in (-2.6, 0.4): box('fly_w', (d - 0.9, 3.30, -0.75), (d + 0.9, 3.52, 0.75))
        if not end: gangway(5.56, 1, 0.012)
        gangway(-5.56, -1, 0.0)
        if end:
            y0 = 1.92; air.loft(paint, [(4.4, y0, 1.28, 1.42, 9.0), (5.2, y0 - 0.02, 1.26, 1.38, 7.0), (5.9, y0 - 0.12, 1.20, 1.24, 5.0), (6.35, y0 - 0.34, 1.06, 0.92, 4.0), (6.5, y0 - 0.48, 0.90, 0.60, 3.4)], 40)
            for s in (1, -1): poly('train_win', [(4.55, 1.70, s * 1.290), (5.25, 1.70, s * 1.268), (5.12, 2.66, s * 1.262), (4.55, 2.66, s * 1.284)], (0, 0, s)); poly(line, [(4.42, 1.02, s * 1.287), (5.2, 1.02, s * 1.262), (5.2, 1.08, s * 1.262), (4.42, 1.08, s * 1.287)], (0, 0, s))
            poly('fly_glass', [(5.40, 3.02, -0.98), (5.40, 3.02, 0.98), (6.44, 1.86, 0.86), (6.44, 1.86, -0.86)], (1, 0.8, 0))
            for s in (1, -1): box('fly_head' if kind == 'head' else 'fly_tail', (6.30, 1.18, s * 0.62 - 0.22), (6.56, 1.30, s * 0.62 + 0.22))
            box(line, (6.42, 1.52, -0.75), (6.57, 1.56, 0.75))


def leaf(x0, x1, s, meet):
    """Half a door, on the outside of the car; `meet`: where the other half is (-1 behind it, 1 before it)."""
    a, b, z0, z1 = x0, x1, s * (OUT + 0.012), s * (OUT + 0.040); g0, g1, y0, y1 = a + 0.075, b - 0.075, 1.35, 2.66
    for z, f, g in ((z1, s, 'fly_k'), (z0, -s, 'car_in')):
        for p, q, c, d in ((a, b, FLOOR + 0.01, y0), (a, b, y1, DOOR_TOP - 0.005), (a, g0, y0, y1), (g1, b, y0, y1)): poly(fine(g), [(p, c, z), (q, c, z), (q, d, z), (p, d, z)], (0, 0, f))
    for o in (1, -1): poly(fine('rail_glass'), [(g0, y0, s * (OUT + 0.026)), (g1, y0, s * (OUT + 0.026)), (g1, y1, s * (OUT + 0.026)), (g0, y1, s * (OUT + 0.026))], (0, 0, o))
    for x, f in ((a, -1), (b, 1)): poly(fine('fly_k'), [(x, FLOOR + 0.01, z0), (x, FLOOR + 0.01, z1), (x, DOOR_TOP - 0.005, z1), (x, DOOR_TOP - 0.005, z0)], (f, 0, 0))
    h = (b - 0.05) if meet > 0 else (a + 0.05); box(fine('metal_l'), (h - 0.012, 1.55, s * (OUT + 0.040)), (h + 0.012, 2.05, s * (OUT + 0.055)))


def parts(name, kind, paint, line):
    with part(name): car(kind, paint, line)
    lamps(name, kind)
    for w, s in (('l', -1), ('r', 1)):
        for to, k in (('f', 1), ('b', -1)):
            with part('%s_%s%s' % (name, w, to)):
                for d in DOORS: leaf(*((d + 0.004, d + HALF) if k > 0 else (d - HALF, d - 0.004)), s, -k)


def props(name, on):
    """The logic's lines of one car: `on ..` as its own."""
    s = 'prop %s at 0 0 0 %s\n' % (name, on)
    for w, side_ in (('l', 'left'), ('r', 'right')):
        for to, k in (('f', 1), ('b', -1)): s += 'prop %s_%s%s at 0 0 0 %s door %s %.2f\n' % (name, w, to, on, side_, k * 0.60)
    return s


MATERIALS = {
    # (its lamps burn all day: these strips, and what they do to its walls and its people the lamps below)
    'car_in': '-1 0.66 0.67 0.68 untraced', 'car_floor': '-1 0.105 0.11 0.12 untraced', 'car_dark': '-1 0.055 0.058 0.066 untraced',
    'car_seat': '-1 0.045 0.25 0.31 untraced', 'car_led': '-1 0.95 0.94 0.90 glow 1.7 1.58 1.36 day',
    'car_c': '-1 0.02 0.30 0.42 own 0.08 0.9 1.4 untraced', 'car_m': '-1 0.42 0.03 0.26 own 1.4 0.06 0.62 untraced',
}


def lamps(name, kind):
    """Its ceiling lights who is inside, and a little of the platform through the doors: lamps that go with the car (`lightin .. prop`), without a shadow, a few metres each.
    (Written without its `spot` until 2026-12-30 the game could not read them: every car was dark but for its panels, and nothing said so.)"""
    for x in ((-3.4, 0.4) if kind == 'head' else (-0.4, 3.4) if kind == 'tail' else (-2.8, 2.8)):
        K.P.col.append('lightin %.3f %.3f %.3f 0.50 spot 0 -1 0 62 89 night reach 5.0 colour 1.0 1.05 1.14 glow prop %s' % (x, 2.62, 0.0, name))

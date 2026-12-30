"""WESTVALE AUTO SALVAGE: the yard, everything in it, and where it all stands (rebuilt 2026-12-30). Makes the whole place package:
    blender -b --factory-startup --python-exit-code 1 --python tools/salvage/make_salvage.py [-- yard | things | cars | plots ...]
(no word: all of it, a minute.) yard = the fence, the press, the workshop, the ground (yard.mesh, yard_far.mesh, yard.col); things = the designs
made here (racks, crane, containers, tyres, heaps of parts); cars = the wrecks (wrecks.py); plots = the lines between PLOTS BEGIN and END
in place.pkg. Every design is on the GPU once however many stand in the yard. X runs into the yard from the access road, y up, z south. Metres.
What must stay as it is (tests [salvage]): the two lanes under the press, z -6..6 from the gate to x -13, nothing solid in them below 4 m
(2.5 m under the press), and the drive.
"""
import math, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parent))
import bpy
import wrecks as W
from wrecks import bar, pipe, rod, turn, dice, noise, thin
from yard_kit import Model, Cars, beam, spin, cladding, text, tyre, rim, drum, pallet, chain, V

ROOT = Path(__file__).resolve().parents[2]; OUT = ROOT / 'levels/city/places/westvale_salvage'; PI = math.pi
CARS = Cars(); TINTS = ('paint', 'red', 'blue', 'white', 'green', 'silver')
TIER, RACK = 2.0, 5.90          # a rack's tiers, and from one rack to the next


# ------------------------------------------------------------------ the ground: how much oil and mud lies where
OIL = [(-17, -3.5, 5.5, 2.6, 1.0), (-17, 3.5, 5.5, 2.6, 1.0), (11, 13, 4.5, 4.5, .75), (11, -4, 4.6, 4.0, .8), (22, -5, 4.2, 3.6, .7), (-14, 15.2, 5, 2.2, .75), (21, -15, 6, 1.8, .7), (-15, -25, 3, 2, .8), (-10, -20.5, 5, 3, .55), (22, 21, 7, 4.6, .55), (22, 8, 6, 3, .35), (8.6, -20, 4, 5, .45)]
def ground(x, z):
    p = np.stack([x, 0 * x, z], -1); o = 0.17 + 0 * x
    for a, b, rx, rz, k in OIL: o = np.maximum(o, k * np.exp(-1.1 * (((x - a) / rx) ** 2 + ((z - b) / rz) ** 2)))
    for a in (-30, 1, 33): o = np.maximum(o, .50 * np.exp(-((x - a) / 1.7) ** 2))
    o = o * (0.35 + 1.15 * noise(p * .55, 3)); m = 0.16 + 0 * x
    for s in (-1, 1): m = np.maximum(m, .85 * np.exp(-((np.abs(z - s * 3.4) - .85) / .42) ** 2) * np.clip((-20 - x) / 14, 0, 1))      # (what the trucks' wheels bring in)
    m = np.maximum(m, .9 * np.exp(-(29.7 - np.abs(z)) / 1.1)); m = np.maximum(m, .9 * np.exp(-(39.7 - np.abs(x)) / 1.1) * (np.abs(z) > 8)); m = np.maximum(m, .55 * noise(p * .19, 8) ** 2 * 2)
    return np.clip(o, 0, 1), np.clip(m * (.6 + .8 * noise(p * .8, 5)), 0, 1)


def slab(M, step):
    xs, zs = np.linspace(-40, 40, round(80 / step) + 1), np.linspace(-30, 30, round(60 / step) + 1); X, Z = np.meshgrid(xs, zs, indexing='ij'); o, m = ground(X, Z)
    P = np.stack([X, 0 * X, Z, o, m], -1); a, b, c, d = P[:-1, :-1], P[:-1, 1:], P[1:, 1:], P[1:, :-1]; q = np.concatenate([np.stack([a, b, c], -2).reshape(-1, 3, 5), np.stack([a, c, d], -2).reshape(-1, 3, 5)])
    M.g.setdefault('m.conc', []).append((q[..., :3], q[..., 3:]))
    e = bar((-40, -10.35, -30), (40, 0, 30)); n = np.cross(e[:, 1] - e[:, 0], e[:, 2] - e[:, 0]); M.add('conc', e[np.abs(n[:, 1]) < 1e-6], .1, .6, s='m')
    # the drive: the road climbs north at 8 in the hundred; its crossfall is eased out over 18 m
    H = lambda z: -.06 - .08 * z; T = []
    for i in range(-16, 16):
        z0, z1 = i * .5, i * .5 + .5; M.cols.append('pad -58 %g -40 %g %.3f 0' % (z0, z1, H(z0 + .25)))
        for k in range(0, 18, 3):
            f0, f1 = k / 18, (k + 3) / 18; y = lambda z, f: H(z) * (1 - f); a, b, c, d = (-58 + k, y(z0, f0), z0), (-58 + k, y(z1, f0), z1), (-55 + k, y(z1, f1), z1), (-55 + k, y(z0, f1), z0); T += [(a, b, c), (a, c, d)]
    T = np.array(T); o, m = ground(np.maximum(T[..., 0], -39), T[..., 2]); M.g['m.conc'].append((T, np.stack([o, m], -1)))
    for z, sg in ((-8, 1), (8, -1)): q = [(-58, H(z), z), (-40, 0, z), (-40, -2, z), (-58, -2, z)][::sg]; M.add('conc', [(q[0], q[1], q[2]), (q[0], q[2], q[3])], .1, .7, s='m')


def fence(M, near):
    rng = np.random.default_rng(6); runs = [((-39.8, -29.84), (39.84, -29.84)), ((39.84, -29.84), (39.84, 29.84)), ((39.84, 29.84), (-39.8, 29.84)), ((-39.8, 29.84), (-39.8, 9.0)), ((-39.8, -9.0), (-39.8, -29.84))]
    for i, (a, b) in enumerate(runs):
        A, B = V(a[0], 0, a[1]), V(b[0], 0, b[1]); L = np.linalg.norm(B - A); d = (B - A) / L; n = V(-d[2], 0, d[0])          # n looks into the yard
        lo, hi = np.minimum(A, B) - .1, np.maximum(A, B) + .1; M.box('wall', (lo[0], -.05, lo[2]), (hi[0], .42, hi[2]), .02, s='m'); M.solid((lo[0], 0, lo[2]), (hi[0], 2.75, hi[2]))
        if not near: M.add('clad_a', bar((lo[0] + .06, .42, lo[2] + .06), (hi[0] - .06, 2.72, hi[2] - .06)), .30, .4, s='m'); continue
        k = max(1, int(L // 7.4))
        for j in range(k):          # (stretches of one colour: it was mended with what there was)
            p, q = A + d * L * j / k, A + d * L * (j + 1) / k; t, u, v = cladding((p[0], p[2]), (q[0], q[2]), .40, 2.72, .25, .036, rng)
            M.g.setdefault('m.' + ('clad_a', 'clad_a', 'clad_b', 'clad_a', 'clad_c')[rng.integers(5)], []).append((t, np.stack([u, v], -1)))
        for y in (.75, 1.6, 2.45): M.add('slate', beam(A + n * .085 + V(0, y, 0), B + n * .085 + V(0, y, 0), .07, .06, .008), .45, .4, s='m')
        for x in np.arange(1.2, L - .3, 3.0):
            p = A + d * x + n * .17; M.add('slate', beam(p, p + V(0, 2.95, 0), .10, .10, .01, up=n), .40, .4, s='m')
            M.add('slate', beam(p + V(0, 2.93, 0), p - n * .42 + V(0, 3.32, 0), .05, .05, .008, up=d), .45, .3, s='m'); M.add('slate', bar(p - .12, p + V(.12, .015, .12)), .5, .6, s='m')
        for r in (.15, .28, .40): M.add('steel', pipe([A + d * L * f + n * (.17 - r * 1.05) + V(0, 2.93 + r * .95 - .02 * (f % .1 > .04), 0) for f in np.linspace(0, 1, int(L / 3) + 1)], .006, 3, False), .6, .2, s='m', near=90)
    for s in (-1, 1):
        z = s * 9.1; M.box('yellow', (-39.94, 0, z - .44), (-39.06, 4.3, z + .44), .05, s='m', wear=.26); M.solid((-39.94, 0, z - .44), (-39.06, 4.3, z + .44))
        M.box('ink', (-40.0, 4.3, z - .5), (-39.0, 4.40, z + .5), .02, s='m'); M.add('amber', spin([(0, 0), (.17, 0), (.17, .16), (.10, .25), (0, .27)], 14), at=(-39.5, 4.40, z), s='m'); M.cols.append('light -39.5 4.65 %g' % z)
        for i in range(5): M.add('ink', bar((-39.95, .40 + i * .78, z - .45), (-39.05, .74 + i * .78, z + .45)), .30, .4, s='m')
        if near:          # the gate, slid open along the fence
            z0, z1 = s * 9.8, s * 18.6; F = lambda y, w=.07: M.add('slate', bar((-39.42, y, min(z0, z1)), (-39.36, y + w, max(z0, z1)), .006), .35, .4, s='m')
            for y in (.16, 1.25, 2.38): F(y)
            for z in np.linspace(z0, z1, 60): M.add('steel', rod((-39.39, .2, z), (-39.39, 2.42, z), .012, 5), .4, .3, s='m')


def lines(M):          # what is painted on the ground: lane edges, arrows, a stop bar. Worn off where the wheels go.
    Y = lambda x0, z0, x1, z1, m='lane_y', w=.30: M.add(m, dice(np.array([((x0, .006, z0), (x0, .006, z1), (x1, .006, z1)), ((x0, .006, z0), (x1, .006, z1), (x1, .006, z0))]), 1.5), w, .5, s='m')
    for s in (-1, 1):
        Y(-39.5, s * 6.8 - .06, -14.5, s * 6.8 + .06); Y(-39.5, s * 7.1 - .06, -14.5, s * 7.1 + .06); Y(-25.2, min(s * .6, s * 6.4), -24.9, max(s * .6, s * 6.4), 'lane_w')
        for x in (-35, -30): z = s * 3.5; M.add('lane_w', [((x + 1, .006, z), (x - .35, .006, z - .8), (x - .35, .006, z + .8))], .34, .5, s='m'); Y(x - 1.3, z - .2, x - .35, z + .2, 'lane_w', .34)
    for k in range(9): Y(17.0 + k * 1.6, 10.9, 17.10 + k * 1.6, 13.3, 'lane_w', .36)


def press(M, near):
    B = lambda m, lo, hi, b=.02, **k: M.box(m, lo, hi, b, s='m', **k)
    # the frame: three portals over both lanes, a roof with ribbed fascias
    for x in (-23.7, -16.0, -8.3):
        for z in (-8.1, 8.1): M.add('yellow', beam((x, 0, z), (x, 7.7, z), .50, .42, .03, up=(1, 0, 0)), .28, .45, s='m'); B('slate', (x - .36, 0, z - .34), (x + .36, .035, z + .34)); M.solid((x - .26, 0, z - .24), (x + .26, 7.7, z + .24))
        M.add('yellow', beam((x, 7.15, -8.3), (x, 7.15, 8.3), .62, .34, .03), .28, .2, s='m')
        if near:
            for z in (-8.1, 8.1):
                for a, b in ((-.27, -.26), (.27, -.26), (-.27, .26), (.27, .26)): M.add('steel', rod((x + a, .03, z + b), (x + a, .10, z + b), .025, 6), .5, .5, s='m', near=60)
                M.add('yellow', beam((x, 5.6, z), (x, 6.9, z - math.copysign(1.35, z)), .2, .2, .015, up=(1, 0, 0)), .3, .2, s='m')
    for z in (-5.4, 0, 5.4): M.add('slate', beam((-24.3, 7.62, z), (-7.7, 7.62, z), .30, .2, .015), .4, .2, s='m')
    rng = np.random.default_rng(9); B('slate', (-24.5, 7.78, -8.6), (-7.6, 7.90, 8.6)); M.solid((-24.5, 5.05, -8.6), (-7.6, 7.9, 8.6)); M.cols.append('shelter -24 -8 -8 8 5 10')
    for a, b in (((-24.55, 8.62), (-24.55, -8.62)), ((-7.5, -8.62), (-7.5, 8.62)), ((-24.55, -8.62), (-7.5, -8.62)), ((-7.5, 8.62), (-24.55, 8.62))):
        if near: t, u, v = cladding(b, a, 5.35, 8.15, .33, .045, rng, 1.0); M.g.setdefault('m.clad_a', []).append((t, np.stack([u, v], -1)))
        else: M.add('clad_a', bar((min(a[0], b[0]) - .04, 5.35, min(a[1], b[1]) - .04), (max(a[0], b[0]) + .04, 8.15, max(a[1], b[1]) + .04)), .28, .3, s='m')
        lo, hi = V(min(a[0], b[0]) - .09, 8.10, min(a[1], b[1]) - .09), V(max(a[0], b[0]) + .09, 8.24, max(a[1], b[1]) + .09); B('yellow', lo, hi); lo[1], hi[1] = 5.22, 5.38; B('yellow', lo, hi)
    # the back: a wall of sheet with a shutter to each lane, and the power units behind the pump house's louvres
    if near: t, u, v = cladding((-8.0, -8.0), (-8.0, 8.0), 0, 5.3, .25, .04, rng); M.g['m.clad_a'].append((t, np.stack([u, v], -1)))
    else: M.add('clad_a', bar((-8.05, 0, -8), (-7.95, 5.3, 8)), .3, .4, s='m')
    M.solid((-8.32, 0, -8.3), (-7.68, 5.05, 8.3))
    for s in (-1, 1):
        zc = s * 3.5; B('slate', (-8.28, 0, zc - 2.3), (-8.12, 4.2, zc + 2.3), .01)
        # the side walls below, of heavy plate with ribs: what is pressed pushes against them
        lo, hi = min(s * 7.75, s * 8.0), max(s * 7.75, s * 8.0); B('rust', (-23.4, 0, lo), (-8.3, 2.4, hi), .02, wear=.55); M.solid((-23.4, 0, min(s * 7.7, s * 8.3)), (-8.3, 5.05, max(s * 7.7, s * 8.3)))
        M.add('clad_a', bar((-23.4, 2.4, s * 8.05 - .02), (-8.3, 5.3, s * 8.05 + .02)), .3, .4, s='m')
        # the ram: a platen, four guide posts through the roof, two cylinders and their crosshead
        B('slate', (-18.6, 5.02, zc - 2.45), (-13.4, 5.34, zc + 2.45), .04, wear=.42); M.solid((-18.6, 5.02, zc - 2.45), (-13.4, 5.6, zc + 2.45))
        for i in range(6): B('slate', (-18.5 + i * 1.0, 5.34, zc - 2.3), (-18.4 + i * 1.0, 5.85, zc + 2.3), .01)
        for a in (-18.2, -13.8):
            for b in (-2.1, 2.1): M.add('chrome', rod((a, 5.3, zc + b), (a, 10.9, zc + b), .11, 14), s='m'); M.add('yellow', rod((a, 7.9, zc + b), (a, 8.7, zc + b), .24, 14), .3, .3, s='m')
        for a in (-17.2, -14.8):
            M.add('chrome', rod((a, 5.3, zc), (a, 8.6, zc), .22, 18), s='m'); M.add('yellow', rod((a, 8.4, zc), (a, 11.0, zc), .46, 22), .26, .3, s='m')
            for y in (8.4, 10.75): M.add('slate', rod((a, y, zc), (a, y + .22, zc), .56, 22), .4, .3, s='m')
            if near:
                M.add('hose', pipe([(a + .3, 8.7, zc), (a + .75, 8.8, zc), (a + .85, 8.3, zc), (a + .85, 7.9, zc)], .035, 7), s='m')
                for q in np.arange(8) * PI / 4: M.add('steel', rod((a + .5 * math.cos(q), 10.97, zc + .5 * math.sin(q)), (a + .5 * math.cos(q), 11.03, zc + .5 * math.sin(q)), .035, 6), .5, .2, s='m', near=90)
        B('slate', (-18.7, 10.9, zc - 2.5), (-13.3, 11.35, zc + 2.5), .06, wear=.32); M.solid((-18.7, 7.9, zc - 2.5), (-13.3, 11.35, zc + 2.5))
        B('lit', (-24.45, 5.12, zc - 1.6), (-24.05, 5.20, zc + 1.6), .01); M.cols.append('lightin -23.2 4.7 %g 1.2' % zc)
        M.add('amber', text('01' if s < 0 else '02', (-24.72, 6.0, s * 7.2), 1.25, right=(0, 0, 1)), s='m')
        if not near: continue
        # the floor under it: a pit with bars, a sill worn bright, chevrons before it
        B('slate', (-23.0, .002, zc - 2.55), (-11.6, .012, zc + 2.55), .002)
        for j in range(24): B('steel', (-22.9 + j * .47, .004, zc - 2.42), (-22.66 + j * .47, .034, zc + 2.42), .006, wear=.45)
        for b in (-2.62, 2.62): B('yellow', (-23.1, .0, zc + b - .06), (-11.5, .040, zc + b + .06), .012, wear=.5)
        # hydraulic power unit against the side wall: tank, motor, pump, valves, pipes up to the ram
        x, z = -11.0, s * 6.9; q = lambda m, lo, hi, b=.015, **k: B(m, (x + lo[0], lo[1], z + s * lo[2]) if s > 0 else (x + lo[0], lo[1], z - hi[2]), (x + hi[0], hi[1], z + s * hi[2]) if s > 0 else (x + hi[0], hi[1], z - lo[2]), b, **k)
        q('blue', (-1.1, .12, -.55), (1.0, .85, .55), .03); q('slate', (-1.0, 0, -.5), (.9, .12, .5)); M.add('blue', rod((x - .8, 1.12, z), (x - .05, 1.12, z), .23, 18), .3, .4, s='m')
        for i in range(12): a = i * PI / 6; M.add('blue', bar((x - .74, 1.12 + .22 * math.sin(a) - .01, z + .22 * math.cos(a) - .01), (x - .12, 1.12 + .27 * math.sin(a) + .01, z + .27 * math.cos(a) + .01)), .3, .5, s='m', near=60)
        M.add('steel', rod((x - .05, 1.12, z), (x + .30, 1.12, z), .12, 14), .4, .5, s='m'); q('steel', (.35, .85, -.25), (.75, 1.25, .25), .02, wear=.4)
        for i in range(4): M.add('red', rod((x + .42 + .09 * i, 1.25, z - .1), (x + .42 + .09 * i, 1.36, z - .1), .022, 8), .3, .3, s='m', near=60); M.add('steel', pipe([(x + .42 + .09 * i, 1.0, z + s * .25), (x + .42 + .09 * i, 1.0, z + s * .55), (x + .42 + .09 * i, 4.9, z + s * .55), (-13.6, 5.0 + .05 * i, zc + s * 2.6)], .022, 7), .4, .4, s='m')
        M.solid((x - 1.1, 0, z - .55), (x + 1.0, 1.4, z + .55)) if x - 1.1 > -13 else None
        B('slate', (-24.02, 1.2, s * 7.55 - .16), (-23.86, 1.75, s * 7.55 + .16), .015, wear=.3)
        for i, m in enumerate(('red', 'green', 'yellow')): M.add(m, rod((-24.05, 1.62 - .14 * i, s * 7.55), (-24.0, 1.62 - .14 * i, s * 7.55), .035, 12), .1, .2, s='m', near=60)
    if near:          # chevrons on the platens' and the roof's front edge
        for x, y0, y1, z0, z1 in ((-24.66, 5.24, 5.36, -8.6, 8.6), (-18.61, 5.04, 5.32, -5.9, -1.1), (-18.61, 5.04, 5.32, 1.1, 5.9)):
            for z in np.arange(z0, z1 - .3, .5): h = y1 - y0; M.add('ink', [((x, y0, z), (x, y0, z + .25), (x, y1, z + .25 + h)), ((x, y0, z), (x, y1, z + .25 + h), (x, y1, z + h))], .3, .4, s='m')
        M.add('lit', text('WESTVALE', (-24.74, 7.22, 0), 1.35, right=(0, 0, 1)), s='m'); M.add('amber', text('AUTO SALVAGE', (-24.74, 6.08, 0), 1.0, right=(0, 0, 1)), s='m')


def workshop(M, near):          # x -20..-8, z 17.5..27.5; its door to the yard (north) stands open: a lift with a car on it, a bench, shelves
    B = lambda m, lo, hi, b=.012, **k: M.box(m, lo, hi, b, s='m', **k); X0, X1, Z0, Z1, H, w = -20., -8., 17.5, 27.5, 4.3, .22; D0, D1, DH = -17.6, -12.6, 3.7
    walls = [((X0, 0, Z1 - w), (X1, H, Z1)), ((X0, 0, Z0), (X0 + w, 1.05, Z1)), ((X0, 3.0, Z0), (X0 + w, H, Z1)), ((X0, 1.05, Z0), (X0 + w, 3.0, 19.0)), ((X0, 1.05, 25.4), (X0 + w, 3.0, Z1)), ((X0, 1.05, 22.0), (X0 + w, 3.0, 22.4)), ((X1 - w, 0, Z0), (X1, H, Z1)),
             ((X0, 0, Z0), (D0, H, Z0 + w)), ((D0, DH, Z0), (D1, H, Z0 + w)), ((D1, 0, Z0), (-11.5, H, Z0 + w)), ((-11.5, 2.15, Z0), (-10.5, H, Z0 + w)), ((-10.5, 0, Z0), (X1, H, Z0 + w))]
    for lo, hi in walls: M.add('wall', dice(bar(lo, hi), 3.0), s='m'); M.solid(lo, hi)
    M.solid((X0 - .4, H, Z0 - .5), (X1 + .4, H + .5, Z1 + .4)); M.cols += ['shelter -20 17.5 -8 27.5 4.2 5.2']; M.solid((X0, 1.05, 19.0), (X0 + .1, 3.0, 25.4))
    rng = np.random.default_rng(4); B('slate', (X0 - .45, H + .02, Z0 - .5), (X1 + .45, H + .10, Z1 + .4)); lo, hi = (X0 - .45, Z0 - .5), (X1 + .45, Z1 + .4)
    for a, b in (((lo[0], hi[1]), lo), ((hi[0], lo[1]), hi), (lo, (hi[0], lo[1])), (hi, (lo[0], hi[1]))):
        t, u, v = cladding(b, a, H, H + .85, .33, .045, rng); M.g.setdefault('m.clad_a', []).append((t, np.stack([u, v], -1))); q0, q1 = V(min(a[0], b[0]) - .07, H + .83, min(a[1], b[1]) - .07), V(max(a[0], b[0]) + .07, H + .92, max(a[1], b[1]) + .07); B('red', q0, q1)
    M.add('lit', text('PARTS', (X0 - .56, H + .42, 22.5), .62), s='m'); M.add('lit', text('WORKSHOP', (-15.1, H + .42, Z0 - .62), .55, right=(-1, 0, 0)), s='m')
    for lo, hi in ((19.0, 22.0), (22.4, 25.4)):
        M.add('glass', bar((X0 + .10, 1.05, lo), (X0 + .13, 3.0, hi)), s='m')
        for z in np.linspace(lo, hi, 4): B('slate', (X0 + .06, 1.05, z - .03), (X0 + .17, 3.0, z + .03), .006)
        for y in (1.05, 2.2, 2.95): B('slate', (X0 + .06, y, lo), (X0 + .17, y + .05, hi), .006)
        B('steel', (X0 - .12, .98, lo - .08), (X0 + .05, 1.05, hi + .08))
    B('slate', (-11.5, .02, Z0 + .06), (-10.5, 2.13, Z0 + .12), .008); M.solid((-11.5, 0, Z0), (-10.5, 2.15, Z0 + w)); M.add('chrome', rod((-11.38, 1.05, Z0 + .02), (-11.26, 1.05, Z0 + .02), .014, 8), s='m')
    M.add('silver', spin([(0, 0), (.16, 0), (.27, .05), (.27, 5.0 - .05), (.16, 5.0), (0, 5.0)], 18, 'x'), at=(D0, DH + .02, Z0 + .42), s='m')          # the door's roll and its guides
    for x in (D0, D1): B('slate', (x - .07, 0, Z0 - .05), (x + .07, DH, Z0 + .02))
    for i in range(6): t = .40 if i % 2 else .28; B('ink' if i % 2 else 'yellow', (D0 - .16, i * .35, Z0 - .12), (D0 - .02, i * .35 + .35, Z0 - .02), 0); B('ink' if i % 2 else 'yellow', (D1 + .02, i * .35, Z0 - .12), (D1 + .16, i * .35 + .35, Z0 - .02), 0)
    if not near: return
    for x in (X0 + .02, X1 - .02): M.add('steel', pipe([(x, H, Z0 - .56), (x, H - .25, Z0 - .5), (x, H - .5, Z0 - .07), (x, .25, Z0 - .07), (x, .10, Z0 - .25)], .045, 10), .3, .3, s='m')
    for x in np.arange(-18.5, -8.5, 2.4): M.add('slate', beam((x, H - .16, Z0 + w), (x, H - .16, Z1 - w), .30, .15, .012), .3, .2, s='m')
    for x in (-17.3, -12.5): B('lit', (x - .06, H - .42, 19.5), (x + .06, H - .36, 25.5), .01); M.cols.append('lightin %g %g 22.5 0.55' % (x, H - 1.2))
    # the lift: two posts, arms, the pads under the car's sills (the car itself is a plot)
    for x in (-16.75, -13.45):
        s = 1 if x < -15 else -1; B('blue', (x - .17, 0, 21.6), (x + .17, 3.55, 22.0), .02, wear=.2); B('blue', (x - .45, 0, 21.3), (x + .45, .03, 22.3)); B('slate', (x + s * .17 - .06, 1.32, 21.55), (x + s * .17 + .06, 1.95, 22.05)); M.solid((x - .17, 0, 21.6), (x + .17, 3.55, 22.0))
        for z in (20.9, 22.7): M.add('blue', beam((x + s * .2, 1.46, 21.8), (x + s * .85, 1.46, z), .10, .10, .01), .25, .3, s='m'); M.add('hose', rod((x + s * .85, 1.46, z), (x + s * .85, 1.60, z), .07, 12), s='m')
    B('blue', (-16.9, 3.55, 21.65), (-13.3, 3.72, 21.95), .02, wear=.2)
    # the bench along the back, its vice and what lies on it; shelves of parts; a rack of tyres' rims on the wall
    B('wood', (-19.6, .86, 26.45), (-15.4, .94, 27.25), .006); M.solid((-19.6, 0, 26.45), (-15.4, .94, 27.25))
    for x in np.linspace(-19.5, -15.5, 4): B('slate', (x - .03, 0, 26.5), (x + .03, .86, 26.56), .004); B('slate', (x - .03, 0, 27.14), (x + .03, .86, 27.2), .004)
    B('red', (-19.4, .2, 26.6), (-18.6, .84, 27.2), .012, wear=.15); B('blue', (-16.4, .94, 26.5), (-16.1, 1.12, 26.8), .02); M.add('steel', rod((-16.25, 1.05, 26.28), (-16.25, 1.05, 26.6), .03, 8), .3, .3, s='m'); B('slate', (-19.5, 1.35, 27.2), (-15.6, 2.4, 27.27), .004, wear=.1)
    for i in range(26): x = -19.35 + .145 * i; L = .12 + .22 * ((i * 7) % 5) / 5; M.add(('steel', 'red', 'steel', 'yellow')[i % 4], bar((x, 2.25 - L, 27.17), (x + .025 + .02 * (i % 3), 2.25, 27.2), .004), .3, .2, s='m', near=60)
    M.join({k: t for k, t in W.engine().items()}, at=(-18.0, 1.26, 26.85), yaw=.4, s='m', rename={'dark': 'slate', 'metal': 'steel', 'rubber': 'hose', 'trim': 'hose'})
    for x0 in (-14.6, -12.2, -9.95):
        for a, b in ((x0, 26.55), (x0 + 2.0, 26.55), (x0, 27.2), (x0 + 2.0, 27.2)): B('slate', (a - .025, 0, b - .025), (a + .025, 2.6, b + .025), .003)
        M.solid((x0, 0, 26.5), (x0 + 2, 2.6, 27.25))
        for y in (.25, .95, 1.65, 2.35):
            B('steel', (x0, y, 26.5), (x0 + 2.0, y + .03, 27.25), .004); x = x0 + .08
            while x < x0 + 1.75:
                b, h, k = rng.uniform(.18, .42), rng.uniform(.12, .42), rng.integers(6); 
                if k < 3: B(('box', 'box', 'blue')[k], (x, y + .03, 26.62), (x + b, y + .03 + h, 27.1), .006, wear=.1)
                elif k == 3: M.add('steel', rod((x + .13, y + .03, 26.85), (x + .13, y + .20, 26.85), .12, 14), .5, .4, s='m')
                elif k == 4: M.add('silver', rim(.19, .16, 5 + i % 3), at=(x + .2, y + .12, 26.87), s='m'); b = .42
                else: M.add('steel', rod((x + .16, y + .17, 26.7), (x + .16, y + .17, 27.05), .14, 14), .5, .4, s='m'); b = .34
                x += b + rng.uniform(.03, .10)


def litter(M):          # small things on the ground, near the racks and heaps: lids, plates, pipes, bolts, shards
    rng = np.random.default_rng(12); lid = spin([(0, .035), (.08, .035), (.12, .022), (.185, .018), (.20, 0)], 16); spots = [(1, -18, 3, 10), (1, 18, 3, 10), (33, 0, 3, 24), (-30, -20, 2.6, 7), (-30, 20, 2.6, 7), (11, -4, 5, 4.4), (22, -5, 5, 4.2), (22, 21, 7, 5), (8.6, -20, 5, 5)]
    for i in range(230):
        a, b, rx, rz = spots[rng.integers(len(spots))]; x, z = a + rng.normal(0, rx * .6), b + rng.normal(0, rz * .6)
        if abs(x) > 39 or abs(z) > 29 or (x < -7 and abs(z) < 9): continue
        k, y = rng.integers(7), rng.uniform(0, 2 * PI)
        if k == 0: M.add('silver', lid, .4, .4, s='m', near=70, at=(x, 0, z), yaw=y)
        elif k == 1: M.box('white', (-.26, .0, -.06), (.26, .006, .06), 0, s='m', near=60, at=(x, .002, z), yaw=y)
        elif k == 2: M.add('steel', pipe([(-.5, .03, 0), (-.1, .03, .04), (.15, .03, .20), (.55, .03, .22)], .028, 8), .55, .4, s='m', near=80, at=(x, 0, z), yaw=y)
        elif k == 3:
            for _ in range(7): c = (x + rng.normal(0, .3), 0, z + rng.normal(0, .3)); M.add('steel', rod((0, .008, 0), (.05, .008, 0), .008, 6), .5, .4, s='m', near=30, at=c, yaw=rng.uniform(0, 6))
        elif k == 4:
            for _ in range(16): c = (x + rng.normal(0, .35), .004, z + rng.normal(0, .35)); q = rng.uniform(.02, .07); M.add('ice', [((0, 0, 0), (q * .3, .002, q), (q, 0, q * .2))], s='m', near=35, at=c, yaw=rng.uniform(0, 6))
        elif k == 5: M.add('hose', pipe([(.25 * math.cos(q), .02 + .004 * q, .25 * math.sin(q)) for q in np.linspace(0, 5, 14)], .016, 6), s='m', near=60, at=(x, 0, z), yaw=y)
        else: q = bar((-.25, 0, -.14), (.25, .012, .14)); q = dice(q, .12); q = q + V(0, 1, 0) * (.07 * noise(q * 5 + i, 3))[..., None]; M.add(TINTS[i % 6], q, .5, .4, s='m', near=80, at=(x, .0, z), yaw=y)


def yard():
    for near in (True, False):
        M = Model('yard' if near else 'yard_far'); M.cols += ['pad -40 -30 40 30 0 0 open', 'gate -40 0 0', 'nograss -40.5 -30.5 40.5 30.5', 'nograss -58 -8.5 -39 8.5']; M.solid((-39.95, -10.35, -29.95), (39.95, 0, 29.95))
        slab(M, 1.25 if near else 5.0); fence(M, near); press(M, near); workshop(M, near)
        if near: lines(M); litter(M)
        M.write(OUT / M.name, col=near)


# ------------------------------------------------------------------ the designs made here
def rack(n):
    M = Model('rack%d' % n); h = n * TIER
    for x in (-1.32, 1.32):
        for z in (-2.62, 2.62):
            M.add('rack', beam((x, 0, z), (x, h, z), .15, .14, .010, up=(1, 0, 0)), .30, .4); M.box('rack', (x - .17, 0, z - .17), (x + .17, .02, z + .17), .004, wear=.5); M.solid((x - .08, 0, z - .08), (x + .08, h, z + .08))
            M.add('yellow', beam((x, .0, z), (x, .85, z), .165, .155, .012, up=(1, 0, 0)), .42, .5)
            for a, b in ((-.12, -.12), (.12, .12), (-.12, .12), (.12, -.12)): M.add('steel', rod((x + a, .02, z + b), (x + a, .055, z + b), .014, 6), .5, .5, s='p')
    for t in range(n):
        y = .16 + t * TIER
        for x in (-1.32, 1.32): M.add('rack', beam((x, y - .02, -2.62), (x, y - .02, 2.62), .18, .10, .010), .34, .5)
        for z in (-2.62, -1.4, 0, 1.4, 2.62): M.add('rack', beam((-1.32, y, z), (1.32, y, z), .12, .09, .008), .42, .6)
        for x in (-.72, .72): M.add('slate', bar((x - .13, y + .06, -2.6), (x + .13, y + .068, 2.6)), .5, .6)
        M.solid((-1.38, y - .1, -2.7), (1.38, y + .07, 2.7))
        for z in (-2.62, 2.62):
            for s in (-1, 1): M.add('slate', bar((-.03, -1.52, -.005), (.03, 1.52, .005)) @ np.array([[math.cos(s * .88), math.sin(s * .88), 0], [-math.sin(s * .88), math.cos(s * .88), 0], [0, 0, 1]]) + V(0, y + .5 * TIER, z + .02 * s), .45, .3)
        for q in (-1, 1): M.box('white', (q * 1.385 - .004, y - .055, -.17), (q * 1.385 + .004, y + .045, .17), 0, s='p', wear=.15); [M.box('ink', (q * 1.391 - .001, y - .035, -.13 + .07 * i), (q * 1.391 + .001, y + .025, -.13 + .07 * i + (.045 if i != t else .02)), 0, s='p', wear=.1) for i in range(4)]
        for s, k in (('l1', 0), ('l2', 1)):
            for x in (-1.32, 1.32): M.far('rack', bar((x - .06, y - .11, -2.62), (x + .06, y + .07, 2.62)), s)
            if not k: M.far('rack', bar((-1.3, y - .06, -2.6), (1.3, y + .06, 2.6)), s, .5)
    for s in ('l1', 'l2'):
        for x in (-1.32, 1.32):
            for z in (-2.62, 2.62): M.far('rack', bar((x - .07, 0, z - .07), (x + .07, h, z + .07)), s)
    return M


def simple(M, boxes):          # its two plain models: boxes (material, lo, hi, both?)
    for m, lo, hi, *two in boxes:
        M.far(m, bar(lo, hi)); M.far(m, bar(lo, hi), 'l2') if two else None
    return M


def container(M=None):          # six metres of ribs, corner posts and castings, doors with their bars; 12.19 x 2.59 x 2.44, along x, its doors at -x
    M = Model('container'); L, H, B = 12.19, 2.59, 2.44; x0, x1, z = -L / 2, L / 2, B / 2
    for sx in (-1, 1):
        for sz in (-1, 1):
            M.box('paint', (sx * x1 - .08 * (1 + sx) , 0, sz * z - .08 * (1 + sz)), (sx * x1 + .08 * (1 - sx), H, sz * z + .08 * (1 - sz)), .015, wear=.30)
            for y in (0, H - .12): M.box('slate', (sx * x1 - .09 * (1 + sx) - .004, y - .004, sz * z - .085 * (1 + sz) - .004), (sx * x1 + .09 * (1 - sx) + .004, y + .124, sz * z + .085 * (1 - sz) + .004), .012, wear=.5)
    for sz in (-1, 1):
        for y in (.02, H - .12): M.box('paint', (x0 + .1, y, sz * z - .05 * (1 + sz)), (x1 - .1, y + .10, sz * z + .05 * (1 - sz)), .01, wear=.34)
        t = []; n = 42; p = (L - .3) / n
        for i in range(n):
            a = x0 + .15 + i * p; q = [(a, 0), (a + .25 * p, 0), (a + .50 * p, .036), (a + .75 * p, .036), (a + p, 0)]
            for (u, d), (v, e) in zip(q, q[1:]):
                c = [(u, .11, sz * (z - .02 - d)), (v, .11, sz * (z - .02 - e)), (v, H - .11, sz * (z - .02 - e)), (u, H - .11, sz * (z - .02 - d))][::sz]; t += [(c[0], c[1], c[2]), (c[0], c[2], c[3])]
        t = np.array(t); M.add('paint', t, .20 + .20 * np.clip(1 - t[..., 1] / .5, 0, 1) + .16 * np.clip((t[..., 1] - 2.0) / .5, 0, 1), .4)
    t = []
    for i in range(24): a = x0 + .1 + i * .4996; q = [(a, 0), (a + .12, 0), (a + .18, .02), (a + .42, .02), (a + .4996, 0)]; t += [w for (u, d), (v, e) in zip(q, q[1:]) for w in (((u, H - .03 + d, z - .05), (v, H - .03 + e, z - .05), (v, H - .03 + e, .05 - z)), ((u, H - .03 + d, z - .05), (v, H - .03 + e, .05 - z), (u, H - .03 + d, .05 - z)))]
    M.add('paint', t, .42, .6); M.add('paint', bar((x1 - .05, .1, -z + .1), (x1 - .02, H - .1, z - .1)), .3, .4)
    for s in (-1, 1):          # doors
        a, b = sorted((s * .015, s * (z - .10))); M.box('paint', (x0 + .02, .12, a), (x0 + .06, H - .12, b), .01, wear=.26)
        for k in (.30, .82): zz = s * k; M.add('steel', rod((x0 - .015, .06, zz), (x0 - .015, H - .05, zz), .018, 8), .4, .3); [M.box('steel', (x0 - .035, y, zz - .05), (x0 + .02, y + .07, zz + .05), .006, s='p', wear=.5) for y in (.14, .9, 1.7, H - .22)]; M.box('steel', (x0 - .05, 1.02, zz - .02), (x0 - .03, 1.06, zz + .40 * -s), .004, s='p', wear=.4)
        for y in (.3, 1.0, 1.7, 2.25): M.box('slate', (x0 - .01, y, s * (z - .12) - .05), (x0 + .03, y + .12, s * (z - .12) + .05), .006, s='p', wear=.4)
    M.box('white', (x0 + .012, 1.9, .2), (x0 + .02, 2.2, 1.0), 0, s='p'); M.box('slate', (x0 + .1, 0, -z + .1), (x1 - .1, .12, z - .1), 0, wear=.6); M.solid((x0, 0, -z), (x1, H, z)); return simple(M, [('paint', (x0, 0, -z), (x1, H, z), 1)])


def tyres():          # eight columns, thrown on rather than laid
    M = Model('tyres'); rng = np.random.default_rng(2); T = {r: thin(tyre(r, w, 18), 360) for r, w in ((.33, .22), (.36, .24), (.30, .19))}; top = 0
    for i in range(4):
        for j in range(2):
            y, n = 0, int(rng.integers(5, 11))
            for k in range(n):
                r = (.33, .36, .30)[rng.integers(3)]; w = {.33: .22, .36: .24, .30: .19}[r]; q = turn(T[r], rng.uniform(0, 6), rng.normal(0, .035), rng.normal(0, .035), (-1.17 + i * .78 + rng.normal(0, .035), y + w / 2, -.4 + j * .8 + rng.normal(0, .035))); M.add('rubber', q); y += w * .94
            top = max(top, y); M.solid((-1.5 + i * .78, 0, -.76 + j * .8), (-.84 + i * .78, y, -.04 + j * .8)); M.far('rubber', bar((-1.47 + i * .78, 0, -.7 + j * .8), (-.87 + i * .78, y, -.1 + j * .8)))
    M.far('rubber', bar((-1.5, 0, -.75), (1.5, .8 * top, .75)), 'l2'); return M


def mound(R, Q, h, seed): return lambda x, z: h * np.clip(1 - (x / R) ** 2 - (z / Q) ** 2, 0, 1) ** .75 * (.72 + .56 * noise(np.stack([x * .55, 0 * x, z * .55], -1), seed))
def lay(f, x, z, rng, tilt=.35):          # how a thing lies on the mound at (x, z): its height, pitch, roll
    e = .3; y = float(f(np.array(x), np.array(z))); gx, gz = float(f(np.array(x + e), np.array(z))) - y, float(f(np.array(x), np.array(z + e))) - y; return y, -math.atan(gz / e) + rng.normal(0, tilt), math.atan(gx / e) + rng.normal(0, tilt)
def core(M, f, R, Q, m, step=.38, **k):
    X, Z = np.meshgrid(np.arange(-R, R + step, step), np.arange(-Q, Q + step, step), indexing='ij'); Y = f(X, Z) - .05; P = np.stack([X, Y, Z], -1); a, b, c, d = P[:-1, :-1], P[:-1, 1:], P[1:, 1:], P[1:, :-1]
    t = np.concatenate([np.stack([a, b, c], -2).reshape(-1, 3, 3), np.stack([a, c, d], -2).reshape(-1, 3, 3)]); t = t[(t[..., 1] > -.04).any(1)]; M.add(m, t, **k); return t


def tyre_heap():
    M = Model('tyre_heap'); rng = np.random.default_rng(8); f = mound(2.7, 2.1, 1.7, 4); core(M, lambda x, z: f(x * 1.12, z * 1.12) - .12, 2.6, 2.0, 'rubber'); T = [thin(tyre(r, w, 16), 260) for r, w in ((.33, .22), (.36, .24), (.30, .19))]; n = 0
    while n < 128:
        x, z = rng.uniform(-2.9, 2.9), rng.uniform(-2.3, 2.3)
        if (x / 2.9) ** 2 + (z / 2.3) ** 2 > 1: continue
        y, p, r = lay(f, x, z, rng, .42); M.add('rubber', turn(T[n % 3], rng.uniform(0, 6), p, r, (x, y + .10 + .05 * (n % 3), z))); n += 1
    M.solid((-2.2, 0, -1.6), (2.2, .75, 1.6)); M.solid((-1.3, 0, -1.0), (1.3, 1.5, 1.0)); t = core(Model('x'), f, 2.8, 2.2, 'rubber', .7); M.far('rubber', t); M.far('rubber', t[::2], 'l2'); return M


BITS = [('saloon', 'door_l'), ('hatchback', 'door_r'), ('estate', 'bonnet'), ('saloon', 'bonnet'), ('suv', 'door_l'), ('pickup', 'door_r'), ('hatchback', 'bonnet'), ('muscle', 'wing_l'), ('estate', 'door_l'), ('saloon', 'bump_f'), ('hatchback', 'bump_r'), ('muscle', 'door_r'), ('pickup', 'bonnet')]
def recolour(p, tint): return {(tint if m == 'paint' else m): (t, np.stack([np.clip(.34 + .5 * (noise(t * 2.3, 3) - .4), 0, 1), np.full(t.shape[:2], .4)], -1)) for m, t in p.items() if m != 'glass'}


def heap(name, R, Q, h, seed, n=74):          # what came off cars: panels, bumpers, pipes, wheels, engines, thrown on one another
    M = Model(name); rng = np.random.default_rng(seed); f = mound(R, Q, h, seed); core(M, lambda x, z: f(x, z) + .34 * (noise(np.stack([x * 3.1, 0 * x, z * 3.1], -1), seed + 1) - .62), R, Q, 'rust', .24, wear=.8, dirt=.7)
    whl = [(thin(rim(.21, .17, k), 340), 'silver') for k in (5, 6, 9)]; ty = thin(tyre(.33, .22, 16), 260); eng = {m: thin(t, int(.45 * len(t))) for m, t in W.engine().items()}; i = 0
    for j in range(260):          # (the small stuff between: torn sheet, brackets, ends of pipe)
        a, q = rng.uniform(0, 2 * PI), 1.05 * rng.uniform(0, 1) ** .36; x, z = q * R * math.cos(a), q * Q * math.sin(a); y, p, r = lay(f, x, z, rng, .55); w = rng.uniform(0, 6.28); b, c = rng.uniform(.12, .42), rng.uniform(.06, .24); k = j % 5
        if k == 0: t = pipe([(-b, 0, 0), (0, .03, .02), (b, 0, .10)], rng.uniform(.012, .035), 6)
        elif k == 1: t = bar((-b, -.02, -.03), (b, .02, .03))
        else: t = dice(np.array([((-b, 0, -c), (-b, 0, c), (b, 0, .8 * c)), ((-b, 0, -c), (b, 0, .8 * c), (.7 * b, 0, -c))]), .18); t = t + V(0, 1, 0) * (.22 * (noise(t * 5 + j, 2) - .5))[..., None]; t = np.concatenate([t, (t - V(0, .004, 0))[:, ::-1]])
        M.add(('slate', 'rust', 'steel', TINTS[1 + j % 5], 'rust', 'hose', 'metal')[j % 7], turn(t, w, p, r, (x, y + .05, z)), rng.uniform(.3, .85), .5)
    while i < n:
        a, q = rng.uniform(0, 2 * PI), math.sqrt(rng.uniform(0, 1.06)); x, z = q * R * math.cos(a), q * Q * math.sin(a); y, p, r = lay(f, x, z, rng, .30); w = rng.uniform(0, 6.28); k = i % 9
        if k in (0, 1, 2, 4, 6):          # a panel, lying: doors and wings are upright in the car, so they are laid down first
            c, pc = BITS[(i * 5 + seed) % len(BITS)]; g = recolour(CARS.part(c, pc, 300, .16, 1 + i % 3, .26), TINTS[1 + (i * 7) % 5]); flat = 0 if pc in ('bonnet', 'boot') or 'bump' in pc else PI / 2 * (1 if rng.random() < .5 else -1)
            g = {m: (turn(t, 0, 0, flat), u) for m, (t, u) in g.items()}; M.join(g, (x, y + .12, z), w, p, r)
        elif k == 3: M.add('steel', turn(pipe([(-1.1, 0, 0), (-.4, .02, .05), (-.2, .05, .2), (.3, .05, .22), (.31, .05, .22), (.32, .05, .22), (.85, .04, .22), (.86, .04, .22), (1.3, .02, .25)], [.028, .028, .028, .028, .09, .10, .10, .03, .03], 10), w, p, r, (x, y + .16, z)), .6, .4)
        elif k == 5: t, m = whl[i % 3]; M.add(m, turn(t, w, p, r, (x, y + .14, z)), .3, .5); M.add('rubber', turn(ty, w, p, r, (x, y + .14, z))) if i % 2 else None
        elif k == 7: M.join(eng, (x, y + .28, z), w, p * .6, r * .6 + (.9 if i % 2 else 0), rename={'dark': 'rust', 'metal': 'steel', 'trim': 'hose', 'rubber': 'hose'})
        else: M.add(('slate', 'rust', 'steel')[i // 9 % 3], turn(beam((-.9, 0, 0), (.9, 0, .1), .12, .08, .01) if i % 2 else spin([(.0, 0), (.14, 0), (.14, .05), (.08, .06), (.08, .10), (0, .10)], 16), w, p, r, (x, y + .10, z)), .7, .4)
        i += 1
    M.solid((-.62 * R, 0, -.62 * Q), (.62 * R, .60 * h, .62 * Q)); M.solid((-.88 * R, 0, -.5 * Q), (.88 * R, .30 * h, .5 * Q)); t = core(Model('x'), f, R, Q, 'x', .62); M.far('rust', t, wear=.65); M.far('rust', t[::2], 'l2', .65); return M


def doors():          # a rack of doors, stood in a row like books, their colours those of the cars they came from
    M = Model('doors'); cars = ('saloon', 'hatchback', 'estate', 'suv', 'pickup', 'muscle')
    for z in (-.62, .62):
        for x in (-1.6, 0, 1.6): M.add('slate', beam((x, 0, z), (x, 1.55, z), .07, .07, .007), .4, .4)
        for y in (.16, 1.2): M.add('slate', beam((-1.62, y, z), (1.62, y, z), .06, .05, .006), .4, .4)
    for x in np.linspace(-1.5, 1.5, 11): M.add('slate', rod((x + .13, 1.2, -.62), (x + .13, 1.2, .62), .014, 6), .4, .3)
    for i, x in enumerate(np.linspace(-1.45, 1.35, 10)): p = CARS.part(cars[i % 6], 'door_l' if i % 2 else 'door_r', 640); lo = min(t[..., 1].min() for t in p.values()); M.join(recolour(p, TINTS[(i * 5 + 1) % 6]), (x, .20 - lo, .02 * (i % 3)), .03 * math.sin(i * 3), 0, .10 + .03 * math.sin(i * 5))
    M.solid((-1.65, 0, -.7), (1.65, 1.5, .7)); return simple(M, [('silver', (-1.5, .2, -.55), (1.45, 1.35, .55), 1)])


def wheels():          # two shelves of wheels with their tyres on, and a pile of bare rims before them
    M = Model('wheels'); w = thin(tyre(.33, .22, 18), 340); r = [rim(.205, .19, k) for k in (5, 6, 8)]; T = lambda t: t[..., [1, 0, 2]][:, ::-1]          # (stood up: its axle along x)
    for x in (-1.7, 0, 1.7):
        for z in (-.3, .3): M.add('slate', beam((x, 0, z), (x, 2.0, z), .06, .06, .006), .35, .4)
    for y in (.30, 1.15):
        for z in (-.22, .22): M.add('slate', rod((-1.72, y, z), (1.72, y, z), .024, 8), .4, .4)
        for i in range(12): x = -1.52 + i * .275; M.add('rubber', T(w) + V(x, y + .27, 0)); M.add('silver', T(r[i % 3]) + V(x, y + .27, 0), .25, .4)
    rng = np.random.default_rng(5)
    for i in range(9): M.add('silver', turn(r[i % 3], i, rng.normal(0, .12), rng.normal(0, .12), (-1.2 + .52 * (i % 5) + rng.normal(0, .05), .10 + .18 * (i // 5), -.85 + rng.normal(0, .06))), .45, .5)
    M.solid((-1.75, 0, -.35), (1.75, 1.85, .35)); return simple(M, [('rubber', (-1.7, .25, -.3), (1.7, .9, .3), 1), ('rubber', (-1.7, 1.1, -.3), (1.7, 1.75, .3), 1)])


def engines():          # three on pallets, one of them hanging in the hoist
    M = Model('engines'); E = W.engine(); N = {'dark': 'slate', 'metal': 'steel', 'rubber': 'hose', 'trim': 'hose'}; g = lambda x, z, y, w: M.add('steel', pipe([(x + a * math.sin(w), y, z + a * math.cos(w)) for a in (.30, .42, .55, .95)], [.26, .24, .15, .09], 14), .5, .5)
    for i, (x, w) in enumerate(((-1.6, .1), (0, -.12))): y = pallet(M, x, 0, 0, w); M.join(E, (x - .1, y + .31, 0), w + PI * i, rename=N); g(x - .1, 0, y + .22, w + PI * i); M.join(E, (x + .42, y + .30, .05), w + 1.6, roll=.35, size=.8, rename=N)
    x = 1.75; M.add('red', beam((x - .5, .10, -.7), (x - .15, .10, .6), .09, .07, .008), .3, .4); M.add('red', beam((x + .5, .10, -.7), (x + .15, .10, .6), .09, .07, .008), .3, .4); M.add('red', beam((x, .10, .6), (x, 1.75, .6), .12, .10, .01, up=(1, 0, 0)), .25, .3); M.add('red', beam((x, 1.72, .68), (x, 2.05, -.75), .11, .08, .008), .25, .3)
    M.add('chrome', rod((x, .75, .52), (x, 1.75, .10), .022, 10)); M.add('slate', rod((x, .55, .60), (x, 1.15, .35), .05, 12), .3, .3); M.add('steel', chain((x, 2.0, -.68), (x, 1.32, -.68)), .4, .3); M.join(E, (x, .98, -.68), 1.5, rename=N)
    for a in (-.5, .5): M.add('hose', rod((x + a - .03, .06, -.7), (x + a + .03, .06, -.7), .06, 12))
    M.solid((-2.3, 0, -.5), (.75, .85, .5)); M.solid((1.2, 0, -1.1), (2.3, 1.4, .7)); return simple(M, [('slate', (-2.2, 0, -.42), (.7, .8, .42), 1), ('red', (1.65, 0, .5), (1.85, 1.8, .7)), ('slate', (1.45, .7, -1.0), (2.05, 1.3, -.35))])


def drums():
    M = Model('drums'); D = drum(); y = pallet(M, 0, 0); k = 0
    for x in (-.3, .3):
        for z in (-.3, .3): M.add(('blue', 'red', 'rust', 'blue')[k], D, .30, .45, at=(x, y, z), yaw=k * 1.7); M.add('steel', rod((x + .17, y + .86, z), (x + .17, y + .885, z), .03, 8), .4, .3, s='p'); k += 1
    M.add('red', turn(D, .4, 0, PI / 2, (1.55, .30, .15)), .42, .5); M.add('rust', D, .75, .6, at=(1.25, 0, -.75)); M.add('blue', D, .36, .5, at=(-1.15, 0, .25))
    for i, (x, z) in enumerate(((-1.2, -.5), (-.95, -.72))): M.box(('red', 'green')[i], (x - .17, 0, z - .08), (x + .17, .40, z + .08), .03, wear=.3); M.add('slate', pipe([(x - .1, .40, z), (x - .08, .47, z), (x + .08, .47, z), (x + .1, .40, z)], .012, 6), .3, .3, s='p')
    M.solid((-.62, 0, -.62), (.62, 1.03, .62)); M.solid((.95, 0, -1.05), (1.55, .9, -.45)); M.solid((-1.45, 0, -.05), (-.85, .9, .55)); return simple(M, [('blue', (-.6, 0, -.6), (.6, 1.0, .6), 1), ('rust', (.98, 0, -1.03), (1.5, .88, -.48))])


def bottles():
    M = Model('bottles'); P = [(0, 0), (.105, 0), (.114, .02), (.114, 1.30), (.09, 1.42), (.04, 1.47), (.04, 1.53), (0, 1.53)]
    for i in range(10):
        x, z = -.95 + .30 * (i % 5) + (.42 if i % 5 > 2 else 0), -.16 + .32 * (i // 5); M.add(('slate', 'red', 'blue')[i % 5 // 2], spin(P, 16), .26, .35, at=(x, .08, z)); M.add('steel', rod((x, 1.60, z), (x, 1.70, z), .05, 10), .3, .2, s='p')
    for x in (-1.15, 0, 1.15):
        for z in (-.36, .36): M.box('slate', (x - .025, 0, z - .025), (x + .025, 2.0, z + .025), .004, wear=.35)
    M.box('slate', (-1.2, .03, -.4), (1.2, .07, .4), .004, wear=.5); M.box('clad_a', (-1.25, 2.0, -.45), (1.25, 2.03, .45), .004, wear=.35)
    for y in np.arange(.2, 2.0, .2): [M.add('steel', rod((-1.15, y, z), (1.15, y, z), .006, 4), .4, .2, s='p') for z in (-.36, .36)]
    for x in np.arange(-1.05, 1.1, .15): M.add('steel', rod((x, .05, .36), (x, 2, .36), .006, 4), .4, .2, s='p')
    M.box('white', (-.35, 1.35, -.40), (.35, 1.75, -.39), 0); M.box('red', (-.31, 1.40, -.405), (.31, 1.52, -.40), 0, s='p'); M.solid((-1.2, 0, -.42), (1.2, 2.03, .42)); return simple(M, [('slate', (-1.1, .05, -.3), (1.1, 1.6, .3), 1), ('clad_a', (-1.25, 2.0, -.45), (1.25, 2.03, .45))])


def skip():          # a roll-off bin, 5.6 m, ribbed, full of what does not burn
    M = Model('skip'); L, H, B = 2.8, 1.7, 1.2
    for s in (-1, 1): 
        q = [(-L, .25, s * B), (L, .25, s * B), (L, H, s * B), (-L, H, s * B)][::s]; M.add('paint', dice(np.array([(q[0], q[1], q[2]), (q[0], q[2], q[3])]), .8), .34, .5); q = q[::-1]; M.add('rust', dice(np.array([(q[0], q[1], q[2]), (q[0], q[2], q[3])]) - V(0, 0, s * .012), .8), .8, .6)
        for x in np.linspace(-L + .05, L - .05, 9): M.box('paint', (x - .05, .2, s * B + (0 if s > 0 else -.08)), (x + .05, H, s * B + (.08 if s > 0 else 0)), .012, wear=.36)
        M.box('paint', (-L - .05, H, s * B - .07), (L + .05, H + .12, s * B + .07), .02, wear=.5); M.add('slate', beam((-L, .12, s * .55), (L, .12, s * .55), .2, .12, .012), .6, .6)
    for x in (-L, L): M.box('paint', (x - .03, .25, -B), (x + .03, H + .1, B), .01, wear=.36); [M.box('paint', (x + (.0 if x > 0 else -.09), .25, z - .05), (x + (.09 if x > 0 else 0), H, z + .05), .01, wear=.4) for z in (-1.0, -.35, .35, 1.0)]
    f = mound(3.6, 1.75, 1.15, 6); g = lambda x, z: .95 + f(x, z); X = core(M, g, L - .06, B - .06, 'rust', .3, wear=.8, dirt=.6); rng = np.random.default_rng(3)
    for i in range(26):
        x, z = rng.uniform(-2.3, 2.3), rng.uniform(-.75, .75); c, pc = BITS[(i * 3) % len(BITS)]; y, p, r = lay(g, x, z, rng, .32); w = rng.uniform(0, 6)
        if i % 3: M.join({m: (turn(t, 0, 0, 0 if pc in ('bonnet',) or 'bump' in pc else PI / 2), u) for m, (t, u) in recolour(CARS.part(c, pc, 300, .16, 1 + i % 3, .26), TINTS[1 + i % 5]).items()}, (x, y + .1, z), w, p, r, .82)
        else: M.add('steel', turn(rod((-.8, 0, 0), (.8, 0, .1), .035, 8), w, p, r, (x, y + .15, z)), .6, .4)
    M.solid((-L, 0, -B), (L, H + .15, B)); return simple(M, [('paint', (-L, .2, -B), (L, H + .1, B), 1), ('rust', (-L + .3, H, -B + .2), (L - .3, H + .35, B - .2))])


def mast():
    M = Model('mast'); M.add('steel', pipe([(0, 0, 0), (0, 9.0, 0)], [.11, .065], 14), .25, .3); M.box('wall', (-.35, 0, -.35), (.35, .30, .35), .03); M.add('steel', bar((-.75, 8.72, -.05), (.75, 8.82, .05), .01), .3, .3)
    for x in (-.55, .55): M.add('slate', turn(bar((-.22, -.16, -.07), (.22, .16, .07), .02), 0, .75, 0, (x, 8.95, .14)), .2, .3); M.add('lamp', turn(bar((-.19, -.13, .07), (.19, .13, .076)), 0, .75, 0, (x, 8.95, .14)))
    M.box('slate', (-.09, 1.1, .08), (.09, 1.5, .18), .008, s='p'); M.solid((-.35, 0, -.35), (.35, .3, .35)); M.solid((-.1, 0, -.1), (.1, 9, .1)); M.cols.append('light 0 8.3 1.6'); return simple(M, [('steel', (-.08, 0, -.08), (.08, 9, .08), 1), ('slate', (-.75, 8.75, -.02), (.75, 9.1, .25), 1)])


def crane():          # a material handler on crawler tracks, its boom to the north (-z), a lifting magnet on three chains at z -17
    M = Model('crane'); B = lambda m, lo, hi, b=.02, **k: M.box(m, lo, hi, b, **k)
    for s in (-1, 1):
        x = s * 1.75; R, half = .50, 2.45; per = 4 * half + 2 * PI * R; n = 58
        for i in range(n):          # the shoes, round the two wheels
            d = per * i / n
            if d < 2 * half: y, z, a = 2 * R, -half + d, 0
            elif d < 2 * half + PI * R: q = (d - 2 * half) / R; y, z, a = R + R * math.cos(q), half + R * math.sin(q), q
            elif d < 4 * half + PI * R: y, z, a = 0, half - (d - 2 * half - PI * R), PI
            else: q = (d - 4 * half - PI * R) / R; y, z, a = R - R * math.cos(q), -half - R * math.sin(q), PI + q
            sh = np.concatenate([bar((-.36, -.02, -.115), (.36, .022, .115), .006), bar((-.36, .022, -.03), (.36, .065, .0)), bar((-.12, -.09, -.05), (.12, -.02, .05))]); M.add('steel', turn(sh, 0, a, 0, (x, y + .06, z)), .55, .8)
        for z in (-half, half): M.add('slate', rod((x - .13, R + .06, z), (x + .13, R + .06, z), .40, 22), .4, .7); M.add('slate', rod((x + s * .10, R + .06, z), (x + s * .32, R + .06, z), .20, 16), .4, .6)
        for z in np.linspace(-1.9, 1.9, 7): M.add('slate', rod((x - .16, .26, z), (x + .16, .26, z), .16, 14), .5, .8)
        B('slate', (x - .17, .36, -2.2), (x + .17, .86, 2.2), .05, wear=.35, dirt=.8); M.solid((x - .4, 0, -3.0), (x + .4, 1.15, 3.0))
    B('slate', (-1.6, .5, -1.1), (1.6, .95, 1.1), .08, wear=.35, dirt=.7); M.add('steel', spin([(0, .95), (1.0, .95), (1.02, 1.0), (1.02, 1.22), (0, 1.22)], 36), .45, .6)
    # the house: deck, engine hood with louvres, a rounded counterweight, rails, tank, steps
    B('yellow', (-1.45, 1.22, -2.0), (1.45, 1.50, 2.3), .03); B('yellow', (-1.45, 1.50, -.35), (1.45, 2.72, 2.1), .09, wear=.2); B('yellow', (.52, 1.50, -1.95), (1.45, 2.35, -.35), .07, wear=.22)
    B('ink', (-1.48, 1.26, 2.05), (1.48, 2.62, 2.92), .22, wear=.16); M.add('yellow', text('W 320', (0, 1.95, 2.935), .42, right=(1, 0, 0), lip=.004), .2, .3, s='p'); M.solid((-1.48, 1.22, -2.0), (1.48, 2.72, 2.92))
    for s in (-1, 1):
        for i in range(9): z = .35 + .15 * i; M.box('ink', (s * 1.455 - .012, 1.80, z), (s * 1.455 + .012, 2.48, z + .07), .004, s='s', wear=.1)
        M.add('slate', pipe([(s * 1.38, 2.72, -.2), (s * 1.38, 3.25, -.2), (s * 1.38, 3.25, 2.4), (s * 1.38, 2.66, 2.4)], .02, 8), .3, .2); M.add('slate', rod((s * 1.38, 3.0, -.2), (s * 1.38, 3.0, 2.4), .014, 6), .3, .2, s='p')
        for i in range(3): M.add('slate', bar((s * 1.62 - .16, .62 + .34 * i, -1.5), (s * 1.62 + .16, .65 + .34 * i, -1.0), .004), .5, .6, s='p')
    M.add('slate', pipe([(.95, 2.7, 1.5), (.95, 3.25, 1.5), (.95, 3.42, 1.62)], .07, 12), .6, .2); B('slate', (-.55, 2.72, .5), (.35, 2.86, 1.6), .03)
    # the cab, raised on a post: frame, panes on all sides, roof, seat, levers
    c0, c1 = V(-1.45, 2.15, -2.75), V(-.40, 3.95, -.95); B('slate', (-1.35, 1.50, -1.9), (-.55, 2.15, -1.1), .03); B('yellow', c0, (c1[0], 2.72, c1[2]), .04, wear=.2); B('yellow', (c0[0] - .05, 3.90, c0[2] - .10), (c1[0] + .05, 4.02, c1[2] + .05), .05, wear=.24)
    for x in (c0[0] + .04, c1[0] - .04):
        for z in (c0[2] + .04, c1[2] - .04, -1.75): B('ink', (x - .035, 2.70, z - .035), (x + .035, 3.92, z + .035), .008, wear=.12)
    for x in (c0[0] + .02, c1[0] - .02): M.add('glass', bar((x - .004, 2.74, c0[2] + .08), (x + .004, 3.88, c1[2] - .08)))
    for z in (c0[2] + .02, c1[2] - .02): M.add('glass', bar((c0[0] + .08, 2.74, z - .004), (c1[0] - .08, 3.88, z + .004)))
    M.box('hose', (-1.2, 2.72, -1.65), (-.66, 2.95, -1.2), .05, s='p'); M.box('hose', (-1.2, 2.95, -1.30), (-.66, 3.60, -1.18), .05, s='p'); [M.add('hose', rod((x, 2.72, -2.05), (x, 3.12, -2.0), .018, 8), s='p') for x in (-1.2, -.68)]
    for x in (c0[0] + .15, c1[0] - .15): M.box('lamp', (x - .09, 4.02, c0[2] - .06), (x + .09, 4.14, c0[2] + .02), .01)
    M.add('amber', spin([(0, 0), (.07, 0), (.07, .10), (0, .15)], 12), at=(-.6, 4.02, -1.2)); M.solid(c0, c1 + V(0, .1, 0))
    # boom and stick: box sections that taper, plates and pins at the joints, cylinders, hoses
    def arm(P, m='yellow'):          # [(y, z, depth, width)]
        r = []
        for i, (y, z, d, w) in enumerate(P):
            a, b = P[max(i - 1, 0)], P[min(i + 1, len(P) - 1)]; t = V(0, b[0] - a[0], b[1] - a[1]); t /= np.linalg.norm(t); u = V(0, -t[2], t[1]); u = u if u[1] > 0 else -u; r.append([V(.72, 0, 0) * 0 + V(x * w / 2, y, z) + u * v * d / 2 for x, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
        T = []
        for a, b in zip(r, r[1:]):
            for i in range(4): j = (i + 1) % 4; T += [(a[i], b[i], b[j]), (a[i], b[j], a[j])]
        for q, sg in ((r[0], 1), (r[-1], -1)): q = q[::sg]; T += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
        T = np.array(T); mid = T.reshape(-1, 3).mean(0); M.add(m, dice(T, 1.1), .24, .3)
        for a, b in zip(r, r[1:]):          # (seams of thicker plate along the edges)
            for i in range(4): M.add(m, rod(a[i], b[i], .022, 6), .45, .3)
    pin = lambda y, z, w=.62, r=.13: (M.add('steel', rod((-w / 2 - .06, y, z), (w / 2 + .06, y, z), r * .6, 14), .4, .4), [M.add('yellow', rod((s * w / 2 - .03, y, z), (s * w / 2 + .03, y, z), r * 1.7, 18), .3, .3) for s in (-1, 1)])
    def ram(a, b, r, x=0., f=.55): a, b = V(x, *a), V(x, *b); m = a + (b - a) * f; M.add('yellow', rod(a, m, r, 16), .2, .3); M.add('slate', rod(m - (b - a) * .02, m, r * 1.15, 16), .3, .3); M.add('chrome', rod(m, b, r * .52, 14)); [M.add('steel', rod(e - V(r * 1.1, 0, 0), e + V(r * 1.1, 0, 0), r * 1.1, 14), .4, .4) for e in (a, b)]
    arm([(1.95, -.9, .5, .5), (3.4, -1.7, .85, .56), (7.4, -4.1, .80, .54), (10.6, -6.0, .62, .50), (11.6, -6.6, .40, .46)]); arm([(12.05, -5.4, .32, .40), (11.55, -7.0, .72, .44), (10.6, -11.5, .52, .38), (9.35, -16.9, .30, .30)])
    for p in ((1.95, -.9), (11.55, -6.75), (9.40, -16.9)): pin(*p)
    for x in (-.46, .46): ram((1.7, -1.95), (6.4, -3.75), .115, x); pin(6.4, -3.62, .86, .10)
    ram((8.7, -4.15), (12.0, -5.5), .10, 0., .62); M.add('yellow', bar((-.14, 8.3, -4.5), (.14, 8.75, -4.1), .02), .3, .3)
    for x in (-.12, 0, .12): M.add('hose', pipe([(x, 2.6, -.75), (x, 3.9, -1.65), (x, 7.6, -3.75), (x, 10.8, -5.65), (x, 12.1, -6.2), (x, 12.1, -7.3), (x, 11.1, -11.4), (x, 9.75, -16.4), (x, 9.0, -16.95), (x, 7.6, -17.0)], .026, 7))
    # the magnet: a ribbed plate on three chains
    M.add('steel', pipe([(.13 * math.cos(q), 8.92 + .13 * math.sin(q), -16.95) for q in np.arange(13) * PI / 6], .03, 8, False), .4, .3); y = 6.62
    M.add('rust', spin([(0, 0), (1.15, 0), (1.22, .05), (1.22, .30), (1.12, .36), (.70, .40), (.66, .58), (0, .60)], 36), .52, .5, at=(0, y, -17)); M.add('slate', spin([(.62, -.012), (.70, -.012), (.70, .0), (.62, .0)], 36), .3, .3, at=(0, y, -17))
    for q in np.arange(3) * 2 * PI / 3 + .5: a = V(.98 * math.cos(q), y + .40, -17 + .98 * math.sin(q)); M.add('steel', chain(V(.05 * math.cos(q), 8.80, -16.97), a, .055, .015), .45, .3); M.box('steel', a - .05, a + V(.05, .02, .05), .01)
    for q in np.arange(12) * PI / 6: M.add('rust', turn(bar((.70, .38, -.02), (1.13, .47, .02), .006), q, at=(0, y, -17)), .55, .4)
    M.solid((-.35, 2.7, -3.2), (.35, 5.6, -1.0)); M.solid((-.35, 5.6, -5.4), (.35, 11.9, -3.0)); M.solid((-.3, 9.2, -17.2), (.3, 12.1, -5.4)); M.solid((-1.2, y, -18.2), (1.2, y + .6, -15.8))
    q = rod; M.far('yellow', bar((-1.45, 1.2, -2.0), (1.45, 2.7, 2.9))); M.far('ink', bar((-1.47, 1.3, 2.1), (1.47, 2.6, 2.94))); M.far('slate', bar(c0, c1)); M.far('rust', rod((0, y, -17), (0, y + .5, -17), 1.2, 14))
    for s in (-1, 1): M.far('slate', bar((s * 1.75 - .36, 0, -2.95), (s * 1.75 + .36, 1.1, 2.95)))
    for st, k in (('l1', 6), ('l2', 4)): M.far('yellow', pipe([(0, 1.95, -.9), (0, 7.4, -4.1), (0, 11.6, -6.6)], [.35, .42, .26], k), st); M.far('yellow', pipe([(0, 12.0, -5.6), (0, 11.5, -7), (0, 9.4, -16.9)], [.18, .36, .17], k), st)
    M.far('yellow', bar((-1.45, 0, -2.6), (1.45, 3.0, 2.9)), 'l2'); M.far('rust', bar((-1, y, -18), (1, y + .5, -16)), 'l2'); M.far('steel', rod((0, 7.1, -17), (0, 9.3, -16.95), .10, 5)); return M


def things():
    for M in (rack(2), rack(3), container(), tyres(), tyre_heap(), heap('heap_a', 3.6, 3.0, 2.1, 5), heap('heap_b', 4.0, 2.7, 1.8, 9, 80), doors(), wheels(), engines(), drums(), bottles(), skip(), mast(), crane()):
        M.write(OUT / M.name, '# %s (tools/salvage/make_salvage.py): its own frame, the origin on the ground under its middle\n' % M.name)


# ------------------------------------------------------------------ where it all stands
COLOURS = [(.46, .035, .025), (.62, .60, .55), (.030, .085, .24), (.34, .35, .35), (.050, .13, .075), (.50, .42, .28), (.030, .032, .036), (.66, .36, .035), (.20, .27, .31), (.24, .028, .040), (.13, .30, .36), (.40, .15, .040)]
def plots():
    P = []; rng = np.random.default_rng(31); put = lambda d, x, z, y=0., q=0, c=None: P.append((d, int(rng.integers(len(COLOURS))) if c is None else c, q % 4, x, y, z)); last = ['', '']
    def car(names):
        while True:
            n = names[rng.integers(len(names))]
            if n not in last: last.append(n); last.pop(0); return n
    on = ('w_saloon', 'w_hatch', 'w_estate', 'w_suv', 'w_muscle'); top = on + ('w_van', 'w_pickup', 'w_pickup')
    for x, z0, n in ((-30, -26.5, 3), (-30, 14.7, 3), (1, -26.5, 4), (1, 8.8, 4), (33, -26.5, 10)):
        for i in range(n):
            z = z0 + i * RACK
            if abs(z) > 27: continue
            t = 2 + int(rng.random() < .55); put('rack%d' % t, x, z)
            for k in range(t):
                if rng.random() < .07: continue
                put(car(top if k == t - 1 else on), x, z + rng.normal(0, .06), .16 + .07 + k * TIER, 2 * int(rng.integers(2)))
    for i in range(15):          # the wall of bales along the north fence
        for k in range((3, 4, 3, 2, 4, 3, 3, 4, 4, 2, 3, 3, 4, 2, 1)[i]): put(('b_red', 'b_two')[int(rng.integers(2))], 6.0 + 1.62 * i + rng.normal(0, .03), -28.4 + rng.normal(0, .05), .83 * k, 1 + 2 * int(rng.integers(2)))
    for x, z, n in ((6.6, -22.9, 6), (9.1, -22.7, 8), (11.6, -23.0, 5), (6.7, -17.2, 7), (9.2, -17.4, 4)):          # cars run flat, stacked like planks
        y = 0.
        for k in range(n): d = ('f_saloon', 'f_hatch', 'f_estate')[int(rng.integers(3))]; put(d, x + rng.normal(0, .07), z + rng.normal(0, .10), y, 2 * int(rng.integers(2))); y += {'f_saloon': .47, 'f_hatch': .50, 'f_estate': .45}[d]
    put('container', 23.6, -23.4, c=2); put('container', 23.6, -20.7, c=11, q=2); put('container', 23.0, -23.4, 2.59, c=8); put('skip', 15.4, -14.6, c=4, q=0)
    for d, x, z, q in (('engines', 21.6, -15.6, 0), ('drums', 26.0, -15.8, 0), ('bottles', 29.0, -15.6, 0), ('heap_a', 11, -4, 0), ('heap_b', 22.5, -5.2, 1), ('tyre_heap', 27.0, 2.6, 1), ('tyres', -20.5, -14.2, 0), ('tyres', -20.4, -16.4, 2), ('tyres', -5.9, 25.6, 1), ('tyres', 29.0, 14.5, 1), ('drums', -16.0, -26.6, 0), ('drums', -6.0, 18.6, 1),
                       ('doors', 18.6, 7.2, 0), ('doors', 22.6, 7.3, 2), ('wheels', 18.8, 10.0, 0), ('wheels', 23.0, 10.1, 0), ('engines', -10.4, 14.9, 2), ('crane', 11, 13, 0), ('mast', -38.2, -10.6, 3), ('mast', -38.2, 28.4, 3), ('mast', 17.0, 28.9, 2), ('mast', 5.0, -14.0, 1)): put(d, x, z, 0., q, 0)
    for d, x, z, q, c in (('w_van', -12.6, -23.0, 0, 1), ('w_pickup', -9.6, -22.6, 2, 7), ('w_suv', -6.7, -23.2, 0, 6), ('w_van', -11.0, -15.6, 1, 5), ('w_estate', 18.6, 18.4, 0, 9), ('w_hatch', 21.4, 18.7, 2, 0), ('w_saloon', 24.2, 18.2, 0, 3), ('w_pickup', 19.4, 24.6, 2, 2), ('w_muscle', 22.6, 25.0, 0, 7), ('w_suv', 25.6, 24.4, 0, 4), ('w_hatch', -5.4, 13.2, 1, 10)): put(d, x, z, 0., q, c)
    put('w_muscle', -15.1, 21.8, 1.60, 0, 0); put('w_hatch', 11.0, -4.0, 6.62 - 1.24, 1, 5)          # (on the lift; under the magnet)
    names = sorted({p[0] for p in P}); L = ['design %s model %s.mesh col %s.col' % (n, n, n) for n in names]
    L += ['plots read 630 free 790 shell s 75 90 props p 26 34 plain l1 260 300 box l2'] + ['colour %d paint -40 %.3f %.3f %.3f' % (i, *c) for i, c in enumerate(COLOURS)]
    L += ['plot %s 0 %d %d %.3f %.3f %.3f %d' % (d, c, q, x, y, z, i + 1) for i, (d, c, q, x, y, z) in enumerate(P)]
    f = OUT / 'place.pkg'; t = f.read_text(encoding='utf8').replace('\r', ''); a, b = t.index('# PLOTS BEGIN'), t.index('# PLOTS END'); a = t.index('\n', a) + 1; f.write_text(t[:a] + '\n'.join(L) + '\n' + t[b:], encoding='utf8', newline='\n'); print(len(P), 'plots of', len(names), 'designs')


if __name__ == '__main__':
    bpy.ops.wm.read_factory_settings(use_empty=True); what = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else ['yard', 'things', 'cars', 'plots']
    if 'yard' in what: yard()
    if 'things' in what: things()
    if 'cars' in what: W.build()
    if 'plots' in what: plots()

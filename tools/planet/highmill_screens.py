# HIGHMILL'S FILM SCREENS (make_highmill.py; docs/systems/highmill.md "Screens that play a film"): the large ones that hang on the towers, each a design
# of its own put on a plot in the air (plan.HANG), and `film`, by which another design has one in its wall. What is on them: place.pkg's `film` lines
# (tools/planet/screen_films.sh made the files), the materials film_<name>, slots -100 ..
import math
import kit_lib as K
from kit_lib import box, quad, poly, cyl, part, solid, add, sub, mul, norm, cross, dot
from highmill_lib import *
from highmill_neon import media

FILMS = ('dragon', 'oracle', 'ronin', 'skull', 'ramen', 'flight', 'whale', 'racer')      # (in the order of place.pkg's `film` lines)
SHAPE = {'dragon': 1088 / 1920, 'oracle': 1088 / 1920, 'ronin': 1088 / 1920, 'skull': 0.75, 'ramen': 4 / 3, 'flight': 1920 / 816, 'whale': 1920 / 1088, 'racer': 1920 / 1088}
TICK = {'dragon': 'a', 'oracle': 'c', 'ronin': 'm', 'skull': 'v', 'ramen': 'a', 'flight': 'c', 'whale': 'c', 'racer': 'm'}


def shine(name, p, d, k, reach, inner=34, outer=84):
    """The street before a screen in the colours of what it shows (a light sprite: place_package.h RoomLamp::film)."""
    if K.LOD == 0:
        q, r = K.xp(p), K.rot(d); K.P.col.append('lightin %.2f %.2f %.2f %.2f spot %.3f %.3f %.3f %g %g night reach %g colour 4 4 4 glow film %d' % (*q, k, *norm(r), inner, outer, reach, FILMS.index(name)))


def film(name, a, b, y0, y1, off=0.55, deep=0.45, lit=0.0):
    """One in a wall: from a to b (x, z; its front to the right of the way), between y0 and y1 - the picture as large as fits there, in the middle."""
    L = math.dist(a, b); h = min(y1 - y0, L / SHAPE[name]); w = h * SHAPE[name]; d = ((b[0] - a[0]) / L, (b[1] - a[1]) / L); o = (-d[1], d[0]); s0, c = 0.5 * (L - w), 0.5 * (y0 + y1); y0, y1 = c - h / 2, c + h / 2
    p = lambda s, q, y: (a[0] + d[0] * (s0 + s) + o[0] * q, y, a[1] + d[1] * (s0 + s) + o[1] * q)
    quv('film_' + name, p(0, off + deep, y0), p(w, off + deep, y0), p(w, off + deep, y1), p(0, off + deep, y1), 0.0, 1.0, 0.0, 1.0)
    e = 0.35; q = off + deep + 0.14
    for u0, u1, h0, h1 in ((-e, 0, y0 - e, y1 + e), (w, w + e, y0 - e, y1 + e), (0, w, y0 - e, y0), (0, w, y1, y1 + e)):
        poly('black', [p(u0, q, h0), p(u1, q, h0), p(u1, q, h1), p(u0, q, h1)], (o[0], 0, o[1]))
        for u, k in ((u0, -1), (u1, 1)): poly('black', [p(u, off - 0.4, h0), p(u, q, h0), p(u, q, h1), p(u, off - 0.4, h1)], (d[0] * k, 0, d[1] * k))
        for v, k in ((h0, -1), (h1, 1)): poly('black', [p(u0, off - 0.4, v), p(u1, off - 0.4, v), p(u1, q, v), p(u0, q, v)], (0, k, 0))
    if K.LOD == 0:
        for u in (-e - 0.02, w + e + 0.02): beam('neon_' + TICK[name], p(u, q - 0.2, y0 - e), p(u, q - 0.2, y1 + e), (o[0], 0, o[1]), 0.10, 0.10, back=True)
    if lit: shine(name, p(w / 2, q + 1.0, y0 + 0.35 * h), (o[0], -0.7, o[1]), lit, min(96, 1.6 * h + 22))


def hung(name, w):
    """A great one: its back against the tower (z = 0), its front to the south, its foot at y = 0."""
    h = w / SHAPE[name]; x = w / 2; c = TICK[name]; D = 1.7
    quv('film_' + name, (-x, 0, D), (x, 0, D), (x, h, D), (-x, h, D), 0.0, 1.0, 0.0, 1.0)
    e = 0.7; F = D + 0.22
    for x0, x1, y0, y1 in ((-x - e, -x, -e, h + e), (x, x + e, -e, h + e), (-x, x, -e, 0), (-x, x, h, h + e)): box('black', (x0, y0, 0.25), (x1, y1, F), skip='z')
    box('black', (-x, 0, 0.25), (x, h, 0.45), skip='zxXyY'); poly('black', [(-x - e, -e, 0.25), (x + e, -e, 0.25), (x + e, h + e, 0.25), (-x - e, h + e, 0.25)], (0, 0, -1))
    if K.LOD < 2:
        n = max(6, round(w / 1.45)); media('script_' + c, (-x, -2.6, D - 0.2), (x, -2.6, D - 0.2), (x, -0.95, D - 0.2), (-x, -0.95, D - 0.2), 230 + FILMS.index(name), float(n), 1.0)      # (the line that runs under it)
        box('black', (-x - e, -2.85, 0.25), (x + e, -0.7, D - 0.22), skip='z')
        for s in (1, -1):
            box('neon_' + c, (s * (x + e + 0.02) - 0.09, -e, F - 0.35), (s * (x + e + 0.02) + 0.09, h + e, F - 0.10))
            for y in (0.12, 0.5, 0.88): box('metal_d', (s * x * 0.7 - 0.3, y * h - 0.3, -0.6), (s * x * 0.7 + 0.3, y * h + 0.3, 0.3))      # (what it hangs on)
    if K.LOD == 0:
        with part('p'):
            # the walkway along its foot and its head, for who looks after it; a ladder; cables down the side; the lamps that light nothing by day
            for y in (-3.4, h + e + 0.05):
                box('metal_d', (-x - e, y, 0.2), (x + e, y + 0.07, 1.5))
                for q in range(round(w / 1.6) + 1): u = -x - e + 0.05 + (w + 2 * e - 0.1) * q / round(w / 1.6); cyl('metal_l', (u, y, 1.45), (u, y + 1.08, 1.45), 0.022, 5, caps=False)
                for r in (0.55, 1.08): cyl('metal_l', (-x - e, y + r, 1.45), (x + e, y + r, 1.45), 0.024, 5, caps=False)
            u = x + e + 0.45
            for k in (-0.22, 0.22): cyl('metal_l', (u + k, -3.4, 0.45), (u + k, h + e + 1.1, 0.45), 0.026, 5, caps=False)
            for q in range(int((h + 4.0) / 0.32)): cyl('metal_l', (u - 0.22, -3.2 + 0.32 * q, 0.45), (u + 0.22, -3.2 + 0.32 * q, 0.45), 0.014, 4, caps=False)
            for q in range(4): cyl('black', (-x - e - 0.2 - 0.11 * q, -3.0, 0.45), (-x - e - 0.2 - 0.11 * q, h * (0.55 + 0.12 * q), 0.45), 0.035, 5, caps=False)
            for q in range(3): y = h * (0.2 + 0.3 * q); box('metal_d', (-x - e - 0.75, y, 0.2), (-x - e - 0.05, y + 0.9, 0.62))
        solid((-x - e, -3.4, 0.0), (x + e, h + e, F))
        for s in (-0.5, 0.5): shine(name, (s * x, 0.25 * h, F + 1.4), (0.15 * s, -0.8, 1.0), 5.0, min(96, 1.3 * h + 34))


def scr_dragon(): hung('dragon', 23.0)
def scr_oracle(): hung('oracle', 16.6)
def scr_whale(): hung('whale', 31.0)
def scr_racer(): hung('racer', 22.0)
def scr_skull(): hung('skull', 24.0)

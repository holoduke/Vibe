# WHAT NEO CITY SOUNDS LIKE (`make_highmill.py sounds`): where its loops sound from - place.pkg's `sound` lines (engine/place_package.h Sound). The loops
# themselves: tools/sound/city_sounds.py. Few and soft: the music of the passage and that of the towers' halls never within hearing of each other.
import math, os
import highmill_plan as plan, highmill_arcade as arcade, highmill_shops as shops
from highmill_ground import POOL


# the lifts' block of each tower (highmill_lib.py lobby: half its width and depth): the hall's music goes round it, 2 m before its walls
CORE = {'twist': (7.5, 7.5), 'lattice': (9.0, 5.0), 'lantern': (9.5, 9.5), 'waves': (10.0, 3.2), 'needle': (4.4, 4.4), 'blade': (6.0, 5.0), 'stack': (6.0, 5.0), 'loop': (3.2, 7.0), 'capsule': (3.2, 3.2)}


def write():
    p3 = lambda x, y, z: '%.1f %.1f %.1f' % (x, y, z)
    line = lambda P, y: 'along ' + '  '.join(p3(x, y, z) for x, z in P)
    points = lambda Q: ' '.join('at ' + p3(*q) for q in Q)
    # (a shop is heard from its open door, a stall from before its counter: behind them it would be behind a wall)
    shop = lambda *kinds: [arcade.at((b + .5) * arcade.BAY, side * (arcade.HALF - 0.5), 2.2) for side in (1, -1) for b in range(1, arcade.BAYS) if shops.kind_of(side, b) in kinds]
    stood = lambda name, y, out: [(x + out * (0, 1, 0, -1)[t], y, z + out * (1, 0, -1, 0)[t]) for n, (x, z), t in plan.STREET if n == name]
    way = plan.spline(plan.PASSAGE, False, 0.5); way = way[::16] + way[-1:]
    ring = plan.spline(plan.LOOP, True, 2.0)[::22]; ring += ring[:1]
    x0, z0, x1, z1 = POOL; m = .5 * (x0 + x1)
    L = [('city', line(ring, 9), 'level 0.34 full 160 hear 520 tone 5000 round'),
         ('passage', line(way, 4.4), 'level 0.34 full 9 hear 32 tone 11000'),
         ('kitchen', points(stood('stall', 1.9, 1.9) + shop(shops.NOODLES)), 'level 0.60 full 2.2 hear 24 tone 11000 hours 8 3'),
         ('games', points(shop(shops.GAMES)), 'level 0.40 full 2.2 hear 18 tone 6000'),
         ('water', line([(m, z0 + 3), (m, z1 - 3)], .3), 'level 0.40 full 7 hear 48 tone 9000'),
         ('neon', points([(way[0][0], 5.0, way[0][1]), (way[-1][0], 5.0, way[-1][1])] + shop(shops.ROBOTS)), 'level 0.22 full 1.6 hear 13 tone 7000')]
    for n, (x, z), _, _, turns, _ in plan.PLOTS:
        if n not in CORE: continue
        a, b = CORE[n][::-1] if turns % 2 else CORE[n]; a += 2.0; b += 2.0
        hear = min(18.0, min(math.dist((x, z), e) for e in (way[0], way[-1])) - 6.0 - max(a, b) - 8.0)      # (the landmark's hall stands before the passage's mouth: its tune stays inside)
        L.append(('bar', line([(x + i * a, z + j * b) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1), (-1, -1))], 3.4), 'level 0.34 full 4 hear %.0f tone 7000' % hear))
    t = ''.join('sound sound/%s.ogg %s %s\n' % (n, how, w) for n, w, how in L)
    plan.between(os.path.join(plan.OUT, 'place.pkg'), '# --- the sounds', '# --- to here (sounds)', t)
    print('sounds     %d lines of %d loops' % (len(L), len({l[0] for l in L})))

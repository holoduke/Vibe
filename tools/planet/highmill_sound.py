# WHAT NEO CITY SOUNDS LIKE (`make_highmill.py sounds`): where its loops sound from - place.pkg's `sound` lines (engine/place_package.h Sound). The loops
# themselves: tools/sound/city_sounds.py. Few and soft: the music of the passage and that of the towers' halls never within hearing of each other.
import math, os
import highmill_plan as plan, highmill_arcade as arcade, highmill_shops as shops
from highmill_ground import POOL


# the lifts' block of each tower (highmill_lib.py lobby: half its width and depth): the hall's music goes round it, 2 m before its walls
CORE = {'bloom': (4.6, 4.6), 'sail': (7.0, 2.6), 'honey': (5.0, 5.0), 'halo': (3.6, 3.6), 'pagoda': (5.0, 5.0), 'cocoon': (4.8, 4.8),
        'twist': (7.5, 7.5), 'lattice': (9.0, 5.0), 'lantern': (9.5, 9.5), 'waves': (10.0, 3.2), 'needle': (4.4, 4.4), 'blade': (6.0, 5.0), 'stack': (6.0, 5.0), 'loop': (3.2, 7.0), 'capsule': (3.2, 3.2)}


def hall(n, x, z, turns, level=0.34, hear=18.0):
    a, b = CORE[n][::-1] if turns % 2 else CORE[n]; a += 2.0; b += 2.0
    return 'sound pkg:neo_kit/sound/bar.ogg level %.2f full 4 hear %.0f tone 7000 along %s\n' % (level, hear, '  '.join('%.1f 3.4 %.1f' % (x + i * a, z + j * b) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1), (-1, -1))))


def quarter(q):
    """One of the quarters on the hills (neo_plan.py): the hum of its streets, its stalls, its waters, the halls of its towers, the signs over its narrow streets."""
    out = lambda t, d: (d * (0, 1, 0, -1)[t % 4], d * (1, 0, -1, 0)[t % 4]); t = ''; s = 'sound pkg:neo_kit/sound/%s.ogg level %.2f full %g hear %g tone %d%s %s\n'
    along = lambda P, y: 'along ' + '  '.join('%.1f %.1f %.1f' % (x, y, z) for x, z in P); at = lambda Q, y: ' '.join('at %.1f %.1f %.1f' % (x, y, z) for x, z in Q)
    ring = plan.spline(q.streets[0].points, True, 2.0)[::22]; t += s % ('city', .24, 110, 380, 5000, ' round', along(ring + ring[:1], 9))
    stalls = [(x + out(u, 1.9)[0], z + out(u, 1.9)[1]) for n, (x, z), _, _, u, _ in q.street_furniture if n == 'stall']
    if stalls: t += s % ('kitchen', .60, 2.2, 24, 11000, ' hours 8 3', at(stalls, 1.9))
    if q.id == 'neo-lake':
        for h in q.holes: P = plan.spline(h, True, 2.0)[::9]; t += s % ('water', .30, 5, 34, 9000, '', along(P + P[:1], .2))
    rows = [(x, z, u) for n, (x, z), _, _, u, _ in q.plots if n.startswith('row')]      # (narrow houses with shops on either side: a sign that hums, a song from inside)
    if rows:
        t += s % ('neon', .20, 1.6, 12, 7000, '', at([(x + out(u, 8.8)[0] * k, z + out(u, 8.8)[1] * k) for x, z, u in rows for k in (1, -1)], 3.6))
        t += s % ('passage', .20, 5, 26, 9000, '', at([(x + out(u, 7.0)[0] * k, z + out(u, 7.0)[1] * k) for i, (x, z, u) in enumerate(rows) for k in (1, -1) if (i + k) % 3 == 0], 2.4))
    return t + ''.join(hall(n, x, z, u, .30, 16.0) for n, (x, z), _, _, u, _ in q.plots if n in CORE)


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
    H = []
    for n, (x, z), _, _, turns, _ in plan.PLOTS:
        if n not in CORE: continue
        a, b = CORE[n][::-1] if turns % 2 else CORE[n]
        hear = min(18.0, min(math.dist((x, z), e) for e in (way[0], way[-1])) - 6.0 - max(a, b) - 10.0)      # (the landmark's hall stands before the passage's mouth: its tune stays inside)
        H.append(hall(n, x, z, turns, .34, hear))
    t = ''.join('sound %ssound/%s.ogg %s %s\n' % ('' if n == 'games' else 'pkg:neo_kit/', n, how, w) for n, w, how in L) + ''.join(H)
    plan.between(os.path.join(plan.OUT, 'place.pkg'), '# --- the sounds', '# --- to here (sounds)', t)
    print('sounds     %d lines of %d loops' % (len(L) + len(H), len({l[0] for l in L}) + 1))

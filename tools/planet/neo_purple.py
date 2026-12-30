"""THE PURPLE ROUND NEO CITY'S AIRPORT (docs/systems/charter.md "The purple round it"): ribbons of heath that go round the forecourt and along the
wing over the tunnel's mouth, copses of violet trees in the meadow, an avenue to the gate, lavender in the raised beds.
The heath is place.pkg `heath` lines (engine/heath.h), the plants `plant` lines of ground.col with a colour behind them (engine/garden.h Tone).
Frame: the airport quarter's (neo_plan.py Airport). Used by make_neo.py: `neo-airport package ground`."""
import math, random

# Lines the heath follows: (half its width, how soft its rim, how much of the land, how frayed), points. 20 pieces at most in all (engine/heath.h kPlaceStands).
RIBBONS = (
    ((11.0, 5.0, 1.0, 5.0), ((44, -190), (67, -166), (119, -146), (150, -93), (155, -52))),                          # round the forecourt, a strip of short grass before it
    ((11.0, 5.0, 1.0, 5.0), ((156, -10), (165, 43), (148, 107), (106, 157), (40, 169), (-76, 173))),
    ((19.0, 9.0, 1.0, 9.0), ((206, 142), (132, 226), (20, 240), (-92, 218), (-159, 280), (-157, 430))),              # and a broad one through the south meadow
    ((24.0, 11.0, 0.95, 10.0), ((-346, -430), (-346, 430))),                                                         # along the runway's far side: what one sees first, landing
    ((8.0, 3.0, 1.0, 3.0), ((-226, 44), (-226, 200))), ((8.0, 3.0, 1.0, 3.0), ((-226, 460), (-226, 780))),           # between runway and taxiway, on either side of the city's name
    ((20.0, 10.0, 1.0, 7.0), ((-62, -235), (-54, -400))), ((17.0, 9.0, 1.0, 7.0), ((34, -226), (32, -400))))         # the banks beside the wing
# Copses: middle, how far round, how many trees.
COPSES = ((174, -98, 15, 8), (184, 74, 17, 9), (112, 200, 16, 8), (-18, 206, 14, 7), (-124, 214, 12, 5), (76, -214, 15, 7), (-62, -318, 13, 6), (46, -330, 12, 5))
AVENUE = [(x, z) for x in range(146, 206, 12) for z in (-43.0, -20.0)]      # both sides of the road to the gate
CLEAR = 6.5                                                                  # m between two trees


def heath():
    L = [(p, q, how) for how, P in RIBBONS for p, q in zip(P, P[1:])]
    assert len(L) <= 20, len(L)
    return ''.join('heath %g %g %g %g  %g %g %g %g\n' % (*p, *q, *how) for p, q, how in L)


def tone(x, z, kind):
    """The colour of a tree of the airport, by its place and kind: plum beeches, violet rowans, pale lilac birches; every fifth stays green, or the violet is no colour any more."""
    u = random.Random(int(x * 10) * 7919 + int(z * 10)).random()
    if u < 0.20: return ''
    return {'beech': ' plum' if u < 0.62 else ' violet', 'mountain_birch': ' lilac', 'aspen': ' violet' if u < 0.72 else ' lilac'}.get(kind, ' violet')


def shrub(R, x, z, rim, k, y):
    """What stands in the beds: lavender in drifts, plumes of violet grass and green box between; the clipped edge stays."""
    d = math.sin(x * 0.42 + 1.1) * math.cos(z * 0.36) + (R.random() - 0.5) * 0.35; h = R.random()
    if rim and k == 'grass': return 'plant boxwood %.2f %.2f %.2f 0.62 out' % (x, y, z)
    if d > -0.22 or rim: return 'plant lavender %.2f %.2f %.2f %.2f out' % (x, y, z, 0.62 + 0.26 * h)
    return 'plant grass %.2f %.2f %.2f %.2f out plum' % (x, y, z, 0.85 + 0.35 * h) if d < -0.50 else 'plant boxball %.2f %.2f %.2f %.2f out' % (x, y, z, 0.50 + 0.25 * h)


def copses():
    """The trees in the meadow, each on the land as it lies there (`land`: the game finds the ground); the boxes of their trunks go down to whatever it is."""
    R = random.Random(29); T = [(x, z, ('rowan', 'aspen')[i // 2 % 2], 7.5 + 1.5 * R.random(), ' violet' if i // 2 % 3 else ' lilac') for i, (x, z) in enumerate(AVENUE)]
    for cx, cz, r, n in COPSES:
        k = 0; tries = 0
        while k < n and tries < 400:
            tries += 1; a, q = R.random() * math.tau, r * math.sqrt(R.random()); x, z = cx + q * math.sin(a), cz + q * math.cos(a)
            if any(math.hypot(x - t[0], z - t[1]) < CLEAR * 0.75 for t in T): continue
            u = R.random(); T.append((x, z, ('mountain_birch', 'rowan', 'aspen', 'beech')[int(R.random() * 4)], 6.0 + 4.0 * R.random() * (1.2 - q / r), ' violet' if u < 0.55 else ' lilac' if u < 0.80 else ' plum')); k += 1
    out = ['# (the copses and the avenue: tools/planet/neo_purple.py)']
    for x, z, kind, h, c in T:
        out += ['plant %s %.2f -0.08 %.2f %.1f land%s' % (kind, x, z, h, c), 'box %.2f -16.0 %.2f %.2f 5.0 %.2f' % (x - 0.15, z - 0.15, x + 0.15, z + 0.15)]
    return out

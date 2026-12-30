# HIGHMILL: the city of towers beside the old mill (docs/systems/highmill.md). This makes its models.
#   python tools/planet/make_highmill.py [streets | plots | twist | needle | ground | nav | ..]     (Python 3, no Blender; nothing named: all of them)
# Output: assets/sectors/highmill/<design>.mesh + .col, ground.mesh + .col, highmill.nav. By hand there: place.pkg (what is drawn from how
# far, the materials) but its plots, and highmill.places (its ground) but its outline.
#   highmill_plan.py    the plan: streets, plots, the passage, the paving's edge
#   highmill_lib.py     what every tower is made with
#   highmill_first.py   twist, lattice, lantern, waves
#   highmill_neon.py    needle, blade, stack, gate, loop, capsule
#   highmill_arcade.py  the covered passage and its houses
#   highmill_shops.py   the thirty shops in it, ten kinds
#   highmill_street.py  what stands about: food stalls, terraces, shelters, cars on their chargers, bicycles, bins
#   highmill_fine.py    the small things of the passage, the fronts, the roofs and the asphalt
#   highmill_screens.py the screens that play a film, on the towers (their films: screen_films.sh)
#   highmill_air.py     the craft that fly between the towers, and their lanes (run by itself: how far each lane stays from the walls)
#   highmill_sound.py   where its sounds stand (the loops themselves: tools/sound/city_sounds.py)
#   highmill_ground.py  the paving, the pool, trees, lamps, light art, who walks there
# A new street: highmill_plan.py, `streets`, `vibe_sectors roads assets/sectors/highmill`, `ground nav` (the paving is cut round the streets as
# they were laid), and `vibe_sectors overview assets/sectors` for the card seen from far away.
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
import highmill_plan as plan
import neo_more as more, highmill_first as first, highmill_neon as neon, highmill_arcade as arcade_, highmill_shops as shops_, highmill_street as street_, highmill_screens as screens_, highmill_ground as ground_, highmill_air as air_, highmill_sound as sound_

OUT = plan.OUT
DESIGNS = {}
for m, names in ((first, 'twist lattice lantern waves'), (neon, 'needle blade stack gate loop capsule'), (arcade_, 'arcade'), (shops_, 'shops'), (more, 'weave bamboo fan deco forest'), (street_, 'stall terrace shelter pods bikes corner'), (screens_, 'scr_dragon scr_whale scr_oracle scr_skull scr_racer'), (ground_, 'ground'), (air_, 'air')):
    for n in names.split(): DESIGNS[n] = getattr(m, n)


# the towers and what stands about are a kit (assets/kits/neo, `pkg:neo_kit/..`) that all of Neo City's quarters are built from: make_neo.py
DESIGNS['bays'] = lambda: street_.bays(plan.PLOTS)
KIT = os.path.join(os.path.dirname(os.path.dirname(OUT)), 'kits', 'neo')
SHARED = 'twist lattice lantern waves needle blade stack gate loop capsule weave bamboo fan deco forest stall terrace shelter pods bikes corner'.split()


def make(name, f, OUT=OUT):
    K.begin(name); OUT = KIT if name in SHARED else OUT
    for lod in (0, 1, 2):
        K.LOD = lod; K.SET = 's'
        f()
    K.LOD = 0
    K.write_mesh(os.path.join(OUT, name + '.mesh'), sorted(K.P.G.items()))
    with open(os.path.join(OUT, name + '.col'), 'w', newline='\n') as h:
        h.write('# %s: in its own frame (tools/planet/make_highmill.py)\n' % name + '\n'.join(K.P.col) + '\n')
    n = {}
    for g, v in K.P.G.items(): n[g.split('.')[0]] = n.get(g.split('.')[0], 0) + len(v) // 3
    print('%-10s' % name, ' '.join('%s %d' % kv for kv in sorted(n.items())), '| %d lines of sidecar, %.1f MB' % (len(K.P.col), os.path.getsize(os.path.join(OUT, name + '.mesh')) / 1e6))


if __name__ == '__main__':
    steps = {'streets': plan.streets, 'plots': plan.write_plots, 'lanes': air_.write_logic, 'sounds': sound_.write, 'nav': lambda: ground_.nav(DESIGNS)}
    want = sys.argv[1:] or ['plots', 'lanes', 'sounds'] + list(DESIGNS) + ['nav']
    for w in want:
        if w in steps: steps[w]()
        elif w in DESIGNS: make(w, DESIGNS[w])
        else: sys.exit('make_highmill.py: no such part: ' + w)

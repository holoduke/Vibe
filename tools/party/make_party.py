# Builds AFTERGLOW - the party centre on the coast road: a car park, a plaza, and a building of three floors: twelve bowling
# lanes, an arcade and a pool room at the ground, a club in the cellar with a door of its own, a bar-restaurant with a roof
# terrace on top. In Blender, for the game:
#   "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/party/make_party.py [-- --quick]
# then: vibe_placepack levels/city/places/afterglow --far 700 ; vibe_navbake levels/city/places/afterglow
# Output (levels/city/places/afterglow; place.pkg, .places and .roads are written by hand):
#   afterglow.mesh      sets s (the shell), p (what stands outside), m (what the lit rooms look like from far)
#   afterglow_in.mesh   sets l (lobby, arcade, pool), b (bowling), t (top floor)       afterglow_club.mesh   set c
#   afterglow_balls.mesh  set v: the mirror balls under the ceiling of the club's way in (party_balls.py)
#   afterglow_dyn.mesh  what the game moves (levels/city/code/party_centre.cpp): pins, balls, the show's lamps, the lit floor
#   afterglow.col .doors .paint .rig    engine/party_centre.h explains the rig's lines
# THE PLOT: 140 (x) by 120 m, the origin in its middle on the ground. X east, Y north, Z up; the game: x = X, y = Z, z = -Y.
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
bpy.ops.wm.read_factory_settings(use_empty=True)
HERE = os.path.dirname(os.path.abspath(__file__))
for f in ('party_kit.py', 'party_props.py', 'party_shell.py', 'party_rooms.py', 'party_bowling.py', 'party_show.py', 'party_dj.py', 'party_club.py', 'party_top.py', 'party_balls.py'):
    exec(compile(open(os.path.join(HERE, f), encoding='utf-8').read(), f, 'exec'))
site(); shell(); ground_floor(); bowling(); club(); club_street(); top_floor(); moving(); moving_bar(); moving_dj(); river_of_balls(); who_comes()
write_mesh('afterglow.mesh', lambda g: g[:2] in ('s.', 'p.', 'm.'))
write_mesh('afterglow_in.mesh', lambda g: g[:2] in ('l.', 'b.', 't.'))
write_mesh('afterglow_club.mesh', lambda g: g[:2] == 'c.')
write_mesh('afterglow_balls.mesh', lambda g: g[:2] == 'v.')
write_mesh('afterglow_dyn.mesh', lambda g: g[:2] == 'd.')
write_sidecars()
write_doors(os.path.join(OUT, 'afterglow.doors'), "Afterglow's doors (tools/party/make_party.py)")
_d = os.path.join(OUT, 'afterglow.doors'); _t = open(_d, 'rb').read().replace(b'\r\n', b'\n'); open(_d, 'wb').write(_t)      # (as git keeps it: the package holds its checksum)
paint_write(os.path.join(OUT, 'afterglow.paint'), 611, "Afterglow's car park (tools/party/make_party.py)")
print('PARTY colliders %d lamps out %d in %d bays %d rig %d planting %d' % (len(COL), len(OUTL), len(INL), len(BAYS), len(RIG), len(TXT)))
import collections
use = collections.Counter()
for g, v in G.items(): use[g.split('.')[1].split('@')[0]] += len(v) // 3
have = set(l.split()[1].split('.')[-1] for l in open(os.path.join(OUT, 'place.pkg'), encoding='utf-8') if l.startswith('material '))
print('PARTY materials without a line in place.pkg:', ' '.join(sorted(set(use) - have)) or 'none')

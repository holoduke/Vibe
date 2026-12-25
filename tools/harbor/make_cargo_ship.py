"""THE MILITARY CARGO SHIP that calls at Port Shoreside, "Stannard" L 417 of nobody's navy: 96 m long, 16.4 m broad.
  blender -b -t 4 --python-exit-code 1 --python tools/harbor/make_cargo_ship.py
Output: assets/boats/cargo_ship.mesh (in parts) and assets/boats/cargo_ship.col - what the game walks on, lamps, pivots
(engine/cargo_ship.h). Own design; the pieces are in cargo_ship_kit / _hull / _deck / _house / _inside.py beside this file."""
import sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
HERE = ROOT/'tools/harbor'
def run(p): exec(compile(p.read_text(encoding='utf8'), str(p), 'exec'), globals())
run(ROOT/'tools/beach/beach_lib.py')
bpy.ops.wm.read_factory_settings(use_empty=True)
run(HERE/'harbor_kit.py')
PIVOTS = {}
for n in ('kit', 'hull', 'deck', 'house', 'inside'): run(HERE/('cargo_ship_%s.py' % n))
def BOX_none(*a): pass
only = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
ZONE[0] = 'hull'
shell(); marks(); shell_fittings(); door_frame(); stern_door(); _b = BOX; BOX = BOX_none; ramp(); BOX = _b
ZONE[0] = 'deck'
plates(); forecastle(); crane(-11.5, 0, 16.0); crane(25.0 - 1.6, 180, 16.0); cargo_deck(); flight_deck()
ZONE[0] = 'house'
house(); funnel(); masts(); boats()
hold(); living(); bridge()
# A set that is long is cut across the ship: each piece is culled and thinned out by itself.
def cut(limit=5000, bay=16.0):
    out = {}
    for g, v in G.items():
        s, m = g.split('.', 1)
        if len(v)//3 <= limit or s in ('ramp', 'scan1', 'scan2'): out.setdefault(g, []).extend(v); continue
        for i in range(0, len(v), 3):
            k = int((sum(v[i + j][0].x for j in range(3))/3 + 48)//bay); out.setdefault('%s~%d.%s' % (s, k, m), []).extend(v[i:i + 3])
    return out
G = cut()
def num(x, d): s = ('%.*f' % (d, x)).rstrip('0').rstrip('.'); return '0' if s in ('-0', '') else s
from mesh_parts import MeshParts
out = ROOT/'assets/boats/cargo_ship.mesh'; total = 0; per = {}
with MeshParts(str(out)) as f:
    for g in sorted(G):
        v = G[g]; f.group(g, len(v)//3); total += len(v)//3; z = g.split('.')[0].split('~')[0]; per[z] = per.get(z, 0) + len(v)//3
        f.write(''.join(' '.join([num(p.x, 3), num(p.z, 3), num(-p.y, 3), num(n.x, 2), num(n.z, 2), num(-n.y, 2), num(uv[0], 4), num(uv[1], 4)]) + '\n' for p, n, uv in v))
with (ROOT/'assets/boats/cargo_ship.col').open('w', newline='\n') as f:
    f.write('# tools/harbor/make_cargo_ship.py. Game axes: x to the bow, y up from the waterline, z to starboard.\n# box x0 y0 z0 x1 y1 z1 / lamp kind x y z reach colour power dx dy dz cone / pivot name x y z\n')
    for x, y, z, a, b, c in BOXES: f.write('box %.2f %.2f %.2f %.2f %.2f %.2f\n' % (x, z, -b, a, c, -y))
    for k, x, y, z, r, c, p, dx, dy, dz, cone in LAMPS: f.write('lamp %s %.2f %.2f %.2f %g %s %g %.2f %.2f %.2f %g\n' % (k, x, z, -y, r, c, p, dx, dz, -dy, cone))
    for n, (x, y, z) in PIVOTS.items(): f.write('pivot %s %.2f %.2f %.2f\n' % (n, x, z, -y))
print('SHIP', total, 'triangles', len(G), 'groups', len(BOXES), 'boxes', len(LAMPS), 'lamps')
for z, n in sorted(per.items(), key=lambda q: -q[1]): print('  ', z, n)
print('MATERIALS', ' '.join(sorted({g.split('.', 1)[1] for g in G})))

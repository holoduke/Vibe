# Checks AFTERGLOW's layout without building its meshes (seconds): things that stand in each other, a way through that is
# blocked, places and people nobody can walk to. make_party.py's solids and cast are the input.
#   blender -b --python tools/party/check_layout.py [-- plan.ppm]      (a plan of each floor beside the report; VIBE_PARTY_COMERS=<file>: who_comes's lines of the rig there)
import os, sys, inspect, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
bpy.ops.wm.read_factory_settings(use_empty=True)
HERE = os.path.dirname(os.path.abspath(__file__)); PARTS = ('party_kit.py', 'party_props.py', 'party_shell.py', 'party_rooms.py', 'party_bowling.py', 'party_show.py', 'party_dj.py', 'party_club.py', 'party_top.py')
exec(compile(open(os.path.join(HERE, PARTS[0]), encoding='utf-8').read(), PARTS[0], 'exec'))
NAMES, CAST = [], []
_solid, _who = Fr.solid, Fr.who
def _by():
    """Who asked: the innermost thing with a name of its own, and the line of the room that placed it."""
    fr = [(q.function, q.lineno) for q in inspect.stack()[2:] if q.filename in PARTS]; thing = next((f for f, _ in fr if f not in ('solid', '<listcomp>', 'seat_col')), '?')
    return thing, '%s:%d' % (fr[-1] if fr else ('?', 0))
def solid(self, *a): _solid(self, *a); NAMES.append(_by())
def who(self, role, *a, **k): _who(self, role, *a, **k); CAST.append((role, [float(v) for v in RIG[-1].split()[2:5]], _by()))
Fr.solid, Fr.who = solid, who
Fr.add = lambda self, g, m: None
for p in PARTS[1:]: exec(compile(open(os.path.join(HERE, p), encoding='utf-8').read(), p, 'exec'))
text = neon = lambda *a, **k: None
site(); shell(); ground_floor(); bowling(); club(); club_street(); top_floor(); n_ = len(RIG); who_comes()
CAST += [(t.split()[1] if t.startswith('cast') else 'stop', [float(v) for v in t.split()[2:5]] if t.startswith('cast') else [float(v) for v in t.split()[4:7]], ('who_comes', 'who_comes')) for t in RIG[n_:]]
B = np.array(COL); assert len(B) == len(NAMES)
BUILT = {'wall', 'floor_box', 'glazing', 'shell', 'site', 'stair', 'rail_glass', 'island'}
if os.environ.get('VIBE_PARTY_COMERS'): open(os.environ['VIBE_PARTY_COMERS'], 'w', newline='\n').write('\n'.join(RIG[n_:]) + '\n')
bad = 0
# ---- things in each other: more than 3 cm on every axis, both of them furniture or one of them a wall
seen = collections.Counter()
for i in range(len(B)):
    for j in range(i + 1, len(B)):
        a, b = NAMES[i], NAMES[j]
        if a[0] in BUILT and b[0] in BUILT: continue
        o = np.minimum(B[i][3:], B[j][3:]) - np.maximum(B[i][:3], B[j][:3])
        if o.min() < .03: continue
        if a == b and j - i <= (3 if a[0] in ('club', 'top_floor', 'dining', 'cubicles', 'toilets', 'bowling') else 1): continue      # (one thing of several boxes)
        if {a[0], b[0]} & {'site', 'island'} and o[2] <= .21: continue      # (its foot in the ground)
        if o[2] <= .06: continue                                 # (stands on a slab)
        if (a[0], b[0]) == ('top_floor', 'top_floor') and o[0] < .11 and o[1] < .11: continue      # (a post in its planter)
        c = (np.minimum(B[i][3:], B[j][3:]) + np.maximum(B[i][:3], B[j][:3])) / 2; k = (a, b)
        seen[k] += 1
        if seen[k] <= 2: print('OVERLAP %-28s %-28s at x %.2f y %.2f z %.2f by %.2f %.2f %.2f' % ('%s (%s)' % a, '%s (%s)' % b, *c, *o))
bad += len(seen)
# ---- the ways through: nothing may stand in these (x0 y0 x1 y1 on a floor)
WAYS = globals().get('WAYS_THROUGH', [])
for n, x0, y0, x1, y1, z in WAYS:
    for q, nm in zip(B, NAMES):
        if q[0] < x1 - .02 and q[3] > x0 + .02 and q[1] < y1 - .02 and q[4] > y0 + .02 and q[2] < z + 1.9 and q[5] > z + .25: bad += 1; print('BLOCKED %-34s by %s (%s) x %.2f..%.2f y %.2f..%.2f' % (n, *nm, q[0], q[3], q[1], q[4]))
# ---- who can walk where: 10 cm squares, a body .30 m to every side, from each floor's own way in
S = .1; X0, Y0, NX, NY = -39, 9, 740, 450; plans = []
for n, z, start in (('ground', FL, (-3.9, 16.0)), ('club stair', FL, (24.0, 16.0)), ('top', UP, (1.6, 29.0)), ('cellar', LOW, globals().get('LOW_START', (24.2, 30.5)))):
    g = np.zeros((NX, NY), bool); body = .30; raw = np.zeros((NX, NY), bool)
    for q in B:
        if q[2] < z + 1.8 and q[5] > z + .30:
            cl = lambda v, o, m: max(0, min(m, int(round((v - o) / S)))); g[cl(q[0] - body, X0, NX):cl(q[3] + body, X0, NX), cl(q[1] - body, Y0, NY):cl(q[4] + body, Y0, NY)] = True; raw[cl(q[0], X0, NX):cl(q[3], X0, NX), cl(q[1], Y0, NY):cl(q[4], Y0, NY)] = True
    r = np.zeros_like(g); r[int((start[0] - X0) / S), int((start[1] - Y0) / S)] = True
    if g[r].any(): print('START INSIDE A THING:', n); bad += 1
    while True:
        m = r.copy(); m[1:] |= r[:-1]; m[:-1] |= r[1:]; m[:, 1:] |= r[:, :-1]; m[:, :-1] |= r[:, 1:]; m &= ~g
        if (m == r).all(): break
        r = m
    plans.append((n, z, raw, g, r))
    for role, p, by in CAST:
        x, y = p[0], -p[2]
        if abs(p[1] - z) > .9 or p[1] - z > .45 or role in ('clerk', 'chef', 'shake', 'tap', 'dj', 'watch', 'dine', 'sit'): continue      # (over .45 up: on the club's stage, which is a thing to this floor)
        i, j = int((x - X0) / S), int((y - Y0) / S)
        if not (0 <= i < NX and 0 <= j < NY): continue
        if raw[i, j]: print('PERSON IN A THING %s at x %.2f y %.2f (%s, %s)' % (role, x, y, n, by[1])); bad += 1
        if n != 'club stair' and not r[max(0, i - 4):i + 5, max(0, j - 4):j + 5].any(): print('NOT REACHED %s at x %.2f y %.2f (%s, %s)' % (role, x, y, n, by[1])); bad += 1
print('LAYOUT %d things, %d people, %d findings' % (len(B), len(CAST), bad))
if '--' in sys.argv and len(sys.argv) > sys.argv.index('--') + 1:
    out = sys.argv[sys.argv.index('--') + 1]
    for n, z, raw, g, r in plans:
        im = np.full((NX, NY, 3), 255, np.uint8); im[g] = (225, 215, 205); im[r] = (200, 235, 200); im[raw] = (70, 70, 80)
        for role, p, by in CAST:
            if abs(p[1] - z) < .9:
                i, j = int((p[0] - X0) / S), int((-p[2] - Y0) / S)
                if 1 <= i < NX - 2 and 1 <= j < NY - 2: im[i - 1:i + 2, j - 1:j + 2] = (230, 40, 40)
        im = np.repeat(np.repeat(im.transpose(1, 0, 2)[::-1], 2, 0), 2, 1); open(out.replace('.ppm', '_%s.ppm' % n.split()[-1]), 'wb').write(b'P6 %d %d 255\n' % (NX * 2, NY * 2) + im.tobytes())

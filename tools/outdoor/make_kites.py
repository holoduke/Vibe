"""THE KITES on the beach: a delta, a diamond with a cross of spars and a small flat sled (engine/kites.h flies them; the line and the tails' waving are the game's).
  blender -b -t 4 --python-exit-code 1 --python tools/outdoor/make_kites.py        -> levels/city/outdoor/kites.mesh
Frame: x to the nose (up the line's side as it flies), y to port, z out of its back. The origin is the bridle's knot. Sets: k0 k1 k2 (a kite), tail (one piece, 0.42 m along -x, a hand broad)."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
def run(p): exec(compile(p.read_text(encoding='utf8'), str(p), 'exec'), globals())
run(ROOT/'tools/beach/beach_lib.py'); run(ROOT/'tools/outdoor/outdoor_kit.py')
bpy.ops.wm.read_factory_settings(use_empty=True)
def cloth(P, mat):                                    # (its underside, u0 u1 u2, shows the day through it)
    lower = (lambda j, i: 'u' + mat(j, i)[1]) if callable(mat) else 'u' + mat[1]
    m, n = len(P)//2, len(P[0])//2; up = 1 if (P[m][n + 1] - P[m][n - 1]).cross(P[m + 1][n] - P[m - 1][n]).z > 0 else -1
    skin([[p + Vector((0, 0, .004)) for p in r] for r in P], mat, out=up); skin(P, lower, out=-up)
def vv(x, y, z): return Vector((x, y, z))
O = .42                                              # the sail stands this far over the knot
with zone('k0'):                                     # the delta: 2.3 m across
    for s in (-1, 1):
        P = [[vv(lerp(.78, lerp(-.52, -.30, v), u) - (1.02*v*(1 - 0*u)), s*(1.15*v), O + .10*v + .11*math.sin(math.pi*v)*math.sin(math.pi*(.15 + .75*u))) for u in [k/8 for k in range(9)]] for v in [k/12 for k in range(13)]]
        cloth(P, lambda j, i: 'g2' if j >= 10 else 'g1' if 4 <= j < 7 else 'g0'); path('spar', [r[0] for r in P], .0042, 6)
        tube('spar', (-.16, 0, O + .02), (-.30, s*.86, O + .13), .0035, seg=6)
    tube('spar', (.78, 0, O), (-.52, 0, O), .0042, seg=6); quad2('g1', (.50, 0, O), (-.30, 0, O), (-.02, 0, .02), (.10, 0, .02))
with zone('k1'):                                     # the diamond: 1.35 high, bowed
    X = [.62, .28, -.85]
    def dia(u, v):                                   # u -1..1 across, v 0..1 down
        w = lerp(0, .52, v/.24) if v < .24 else lerp(.52, 0, (v - .24)/.76); y = u*w; return vv(lerp(.62, -.78, v), y, O + .20*y*y/.27 - .02 + .015*math.cos(u*math.pi)*w)
    P = [[dia(k/5 - 1, v) for k in range(11)] for v in [0, .06, .12, .18, .24, .34, .46, .58, .70, .82, .92, 1]]
    cloth(P, lambda j, i: ('g0', 'g1')[(j < 4) ^ (i < 5)]); tube('spar', dia(0, 0), dia(0, 1), .004, seg=6); path('spar', [dia(k/5 - 1, .24) for k in range(11)], .004, 6)
    for s in (-1, 1): path('g2', [dia(s*1, v) for v in (0, .12, .24, .5, .75, 1)], .006, 5)
    for p in (dia(0, .12), dia(0, .72)): tube('line', p, (0, 0, 0), .0014, seg=4, caps=False)
with zone('k2'):                                     # the sled: two longerons, a cloth that bellies between them, two keels
    P = [[vv(lerp(.48, -.50, v) , lerp(-.36, .36, u), O + .13*math.sin(math.pi*u)) for u in [k/10 for k in range(11)]] for v in [k/6 for k in range(7)]]
    cloth(P, lambda j, i: 'g1' if i in (4, 5) else 'g0')
    for s in (-1, 1):
        quad2('g2', (.48, s*.36, O), (-.50, s*.36, O), (.10, s*.60, O - .20), (.10, s*.60, O - .20)); tube('spar', (.48, s*.36, O), (-.50, s*.36, O), .004, seg=6); tube('line', (.10, s*.60, O - .20), (0, 0, 0), .0014, seg=4, caps=False)
with zone('tail'):
    n = 5; P = [[vv(-.42*k/n, y, 0) for y in (-.035, 0, .035)] for k in range(n + 1)]; cloth(P, 'g1')
with zone('reel'): tube('reel', (0, -.075, 0), (0, .075, 0), .034, seg=14); [tube('reel', (0, s*.075, 0), (0, s*.088, 0), .056, seg=16) for s in (-1, 1)]; [tube('spar', (0, s*.088, 0), (0, s*.17, 0), .013, seg=8) for s in (-1, 1)]
with zone('cord'): tube('line', (0, 0, 0), (1, 0, 0), 1.0, seg=5, caps=False)      # (a metre of line a metre thick: the game makes it a line)
write('kites')

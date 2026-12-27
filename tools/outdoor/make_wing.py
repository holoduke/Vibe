"""THE PARAGLIDER: a wing of 46 cells, 11 m across as it flies, its lines, and the pilot in the harness with the legs hanging.
  blender -b -t 4 --python-exit-code 1 --python tools/outdoor/make_wing.py        -> levels/city/outdoor/wing.mesh
Frame: x ahead, z up, the origin at the pilot's hips (engine/gliders.h kHang: the wing's middle 7.2 m over it). Sets: wing, d260_lines, pilot."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
def run(p): exec(compile(p.read_text(encoding='utf8'), str(p), 'exec'), globals())
run(ROOT/'tools/beach/beach_lib.py'); run(ROOT/'tools/outdoor/outdoor_kit.py')
bpy.ops.wm.read_factory_settings(use_empty=True)
CELLS, ARC, RAD, TOP_ = 46, math.radians(69), 5.35, 7.25
def chord(s): return 2.72*math.sqrt(max(.03, 1 - (abs(s)*.965)**2.6))
def section(u):
    """The profile (u 0 nose .. 1 tail and back): upper then lower height over the chord."""
    t = .17; return t/.2*(.2969*math.sqrt(u) - .126*u - .3516*u*u + .2843*u**3 - .1036*u**4)
US = [0, .012, .04, .09, .16, .26, .38, .52, .67, .83, 1.0]
def at_(s, x, h):
    """A point of the wing: s -1..1 along the span, x back from the nose, h over the chord."""
    a = s*ARC*(1 - .06*s*s); c = chord(s); ra = RAD + h
    return Vector((.95 - .10*abs(s)**2 - (2.72 - c)*.30 - x*c, -ra*math.sin(a)*1.06, TOP_ - RAD*1.0 + ra*math.cos(a) - .10*x*c))
def rib(s, puff): return [at_(s, u, section(u)*chord(s)*puff) for u in reversed(US)] + [at_(s, u, -section(u)*chord(s)*.52*puff) for u in US[1:]]
P = []
for k in range(CELLS*3 + 1):
    s = -1 + 2*k/(CELLS*3); P.append(rib(s, 1.0 if k % 3 == 0 else 1.13))      # (the cloth stands out between the ribs)
nu = len(US)
def mat(j, i):
    s = abs(-1 + 2*(j + .5)/(CELLS*3))
    if i >= 2*nu - 2 - (nu - 2) and nu - 1 <= i <= nu: return 'mouth' if s < .86 else 'g0'       # (the cells' mouths under the nose)
    if i < nu - 1: return 'g2' if s > .80 else 'g1' if (i <= 4) == (s > .42) else 'g0'
    return 'u1' if s > .55 else 'under'
ZONE[0] = 'wing'; skin(P, mat, out=-1)
for k in (0, -1): c = sum(P[k], Vector())/len(P[k]); [tri2('g2', c, a, b) for a, b in zip(P[k], P[k][1:])]
with zone('d220_ribs'):
    for k in range(1, CELLS): path('seam', [at_(-1 + 2*k/CELLS, u, section(u)*chord(-1 + 2*k/CELLS) + .006) for u in US[1:]], .006, 4)
# the lines: four rows, gathered in two steps down to the risers
RIS = {1: Vector((.05, .24, .52)), -1: Vector((.05, -.24, .52))}
with zone('d260_lines'):
    for sg in (-1, 1):
        for row, u in enumerate((.09, .34, .62)):
            pts = [at_(-sg*(.06 + .115*k), u, -section(u)*chord(.06 + .115*k)*.52) for k in range(8)]; r = RIS[sg] + Vector((-.03*row, 0, 0))
            for q in range(0, 8, 4):
                m = sum(pts[q:q + 4], Vector())/4; lo = r.lerp(m, .52); tube('line', r, lo, .0032, seg=4, caps=False)
                for w in (0, 2):
                    n = (pts[q + w] + pts[q + w + 1])/2; mid = lo.lerp(n, .55); tube('line', lo, mid, .0026, seg=4, caps=False)
                    for e in (0, 1): tube('line', mid, pts[q + w + e], .0022, seg=4, caps=False)
        h = Vector((.10, sg*.37, .80)); b = h.lerp(at_(-sg*.6, .98, 0), .70); tube('brake', h, b, .0028, seg=4, caps=False)
        for k in range(5): tube('brake', b, at_(-sg*(.24 + .17*k), .985, 0), .0022, seg=4, caps=False)
ZONE[0] = 'pilot'
J = seated((0, 0, 0), 0, hands=((.10, .37, .80), (.10, -.37, .80)), lean=-.55, legs='hang')
for k in ('chest', 'neck', 'head', 'lshoulder', 'rshoulder'): J[k] = J[k] + Vector((-.06, 0, 0))
figure(J, dict(skin='skin', hand='glove', hair='helmet', shirt='suit', trousers='suit2', shoe='boot', _arm='suit'), 2600)
H = J['head']; skin([[H + Vector((.128*math.sin(t)*math.cos(TAU*i/22) - .012, .122*math.sin(t)*math.sin(TAU*i/22), .035 + .142*math.cos(t))) for i in range(23)] for t in [.02 + 1.75*k/9 for k in range(10)]], lambda j, i: 'visor' if 5 <= j <= 7 and (i <= 4 or i >= 17) else 'helmet', out=-1, closed=True, two=True)
def blk(g, x0, x1, hw, z0, z1, r): cbox(g, (x0, -hw, z0), (x1, hw, z1), r)
blk('harness', -.20, .34, .225, -.21, -.085, .05); blk('harness', -.40, -.14, .20, -.19, .46, .09); blk('pod', -.50, -.36, .17, -.10, .36, .07)       # (seat board, back protector, the reserve's pocket)
for s in (-1, 1):
    path('strap', [Vector((-.16, s*.17, .44)), Vector((.0, s*.19, .52)), Vector((.10, s*.17, .26)), Vector((.06, s*.20, -.04)), Vector((-.10, s*.22, -.08))], .021, 7); path('strap', [Vector((.05, s*.235, .10)), RIS[s]], .015, 6)
    tube('steel', Vector((.05, s*.235, .07)), Vector((.05, s*.235, .15)), .022, seg=8); tube('strap', J['lknee' if s > 0 else 'rknee'] + Vector((-.24, 0, .0)), J['lknee' if s > 0 else 'rknee'] + Vector((-.17, 0, .0)), .100, seg=12)
    tube('brake', Vector((.10, s*.33, .81)), Vector((.10, s*.41, .81)), .013, seg=6)
tube('strap', (.115, -.17, .24), (.115, .17, .24), .017, seg=6); tube('strap', (.13, -.12, .02), (.13, .12, .02), .019, seg=6)
write('wing')

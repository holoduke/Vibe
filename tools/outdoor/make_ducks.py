"""MALLARDS (engine/ducks.h): 0 the drake, 1 the hen, 2 a duckling.
  blender -b -t 4 --python-exit-code 1 --python tools/outdoor/make_ducks.py        -> levels/city/outdoor/ducks.mesh
Frame: x ahead, y to port, z up, the origin amidships at the waterline. Sets b<k> body, h<k> neck and head (turns about NECK), f<k> the folded wings,
l<k> r<k> the spread ones, flat (they turn about the body's axis at their root, ROOT_Y off the middle and ROOT_Z up). Life size."""
from pathlib import Path
import random
ROOT = Path(__file__).resolve().parents[2]
def run(p): exec(compile(p.read_text(encoding='utf8'), str(p), 'exec'), globals())
run(ROOT/'tools/beach/beach_lib.py'); run(ROOT/'tools/outdoor/outdoor_kit.py')
bpy.ops.wm.read_factory_settings(use_empty=True)
NECK, ROOT_Y, ROOT_Z = (.125, 0, .045), .070, .078      # (keep in step: vk_engine/places/ducks.cpp)
rnd = random.Random(5)

def dense(rows, n):
    out = []
    for i in range(len(rows) - 1):
        p = [rows[max(0, min(len(rows) - 1, i + k))] for k in (-1, 0, 1, 2)]
        for k in range(n):
            t = k/n; out.append(tuple(.5*(2*b + (c - a)*t + (2*a - 5*b + 4*c - d)*t*t + (3*b - a - 3*c + d)*t**3) for a, b, c, d in zip(*p)))
    return out + [tuple(rows[-1])]
def loft(rows, col, seg=36):
    """rows: x, z, half width, half height; rings upright across x"""
    P = [[(x, max(w, 1e-4)*math.cos(TAU*i/seg), z + max(h, 1e-4)*math.sin(TAU*i/seg)) for i in range(seg + 1)] for x, z, w, h in rows]
    skin(P, lambda j, i: col(rows[j][0], TAU*(i + .5)/seg, j, i), closed=True)
def bend(rows, col, seg=16, k=1.0, low=1.0):
    """rows: x, z, half width, radius in the plane; rings square to the line. k: grown about the neck's root"""
    rows = [(NECK[0] + (x - NECK[0])*k, NECK[2] + (z - NECK[2])*k*low, w*k, r*k) for x, z, w, r in rows]; P = []
    for j, (x, z, w, r) in enumerate(rows):
        a, b = rows[max(j - 1, 0)], rows[min(j + 1, len(rows) - 1)]; d = Vector((b[0] - a[0], 0, b[1] - a[1])).normalized(); u = Vector((-d.z, 0, d.x))
        P.append([Vector((x, 0, z)) + Vector((0, 1, 0))*max(w, 1e-4)*math.cos(TAU*i/seg) + u*max(r, 1e-4)*math.sin(TAU*i/seg) for i in range(seg + 1)])
    skin(P, lambda j, i: col(j/(len(rows) - 1), TAU*(i + .5)/seg, j, i), closed=True)

BODY = dense([(-.305, .088, .010, .003), (-.265, .076, .040, .012), (-.215, .056, .066, .034), (-.15, .036, .084, .060), (-.07, .024, .096, .078), (.02, .020, .100, .084), (.095, .024, .092, .082), (.150, .036, .070, .066), (.185, .047, .042, .042), (.200, .052, .0, .0)], 8)
HEAD = dense([(.112, .025, .050, .050), (.136, .066, .041, .043), (.152, .098, .031, .033), (.160, .130, .026, .028), (.168, .160, .028, .030), (.182, .186, .031, .034), (.203, .194, .029, .031), (.224, .188, .019, .021), (.234, .183, .0, .0)], 4)
BILL = dense([(.216, .184, .014, .015), (.234, .181, .0135, .0105), (.256, .174, .0135, .0065), (.276, .169, .0155, .0042), (.289, .1665, .011, .0025), (.293, .166, .0, .0)], 3)
def hen(j=None, i=None):
    """a hen's feather: dark in the middle, a pale seam round its end; every other row half a feather on"""
    if j is None: return rnd.choice(('hen1', 'hen1', 'hen2'))
    row, a = divmod(j, 4); b = (i + 2*(row % 2)) % 4
    if a == 0 or (a == 1 and b in (0, 3)): return 'hen3' if rnd.random() < .7 else 'hen1'
    return 'hen2' if b in (1, 2) else 'hen1'
def body(k):
    def col(x, a, j, i):
        s = math.sin(a)
        if k == 2: return 'down2' if s > .15 else 'down1'
        if k == 1: return 'hen3' if s < -.62 else hen(j, i)
        if x < -.262: return 'white'
        if x < -.175: return 'black' if x > -.235 or s > -.2 else 'white'
        if x > .088: return 'breast'
        return 'back' if s > .72 else 'grey' if s > -.75 else 'pale'
    loft(BODY, col)
    if k < 2:                                               # the drake's curled tail feathers, everybody's feet laid back
        if k == 0: path('black', [(-.225, 0, .088), (-.250, 0, .104), (-.248, 0, .122), (-.232, 0, .122)], .006, seg=6)
        for s in (-1, 1): tube('foot', (-.09, s*.035, -.045), (-.135, s*.040, -.062), .0045, seg=6); tri2('foot', (-.130, s*.040, -.060), (-.185, s*.020, -.064), (-.185, s*.062, -.064))
def head(k):
    K, low = (1.30, .74) if k == 2 else (1.0, 1.0)
    def col(u, a, j, i):
        s = math.sin(a)
        if k == 0: return 'breast' if u < .235 else 'white' if u < .285 else 'green' if s < .5 or u > .6 else 'green2'
        if k == 1: return 'hen2' if s > .72 and u > .5 else ('hen2' if u > .62 and abs(s) < .16 else rnd.choice(('hen1', 'hen3')) if u > .3 else hen())
        return 'down2' if s > .35 and u > .2 else 'down1'
    bend(HEAD, col, k=K, low=low); bend(BILL, lambda u, a, j, i: 'bill' if k == 0 else ('bill2' if k == 1 and not (math.sin(a) > .3 and .2 < u < .8) else 'black'), seg=12, k=K, low=low)
    for s in (-1, 1):
        c = (NECK[0] + (.2045 - NECK[0])*K, s*.0262*K, NECK[2] + (.1985 - NECK[2])*K*low); ball('eye', c, .0052*K, seg=8, rings=5)
def folded(k):
    """a closed wing: a long shell over the side of the back, its points crossed over the tail"""
    for s in (-1, 1):
        rows = dense([(.105, .062, .030, .0), (.085, .064, .047, .026), (.03, .060, .055, .046), (-.05, .062, .053, .044), (-.13, .070, .040, .030), (-.20, .083, .022, .013), (-.262, .097, .006, .003), (-.268, .098, .0, .0)], 8)
        yc = lambda x: s*(.056 - .048*ease(-.04, -.25, x))
        P = [[(x, yc(x) + max(w, 1e-4)*math.cos(TAU*i/32), z + max(h, 1e-4)*math.sin(TAU*i/32)) for i in range(33)] for x, z, w, h in rows]
        def col(j, i):
            x = rows[j][0]; a = TAU*(i + .5)/32; side = math.cos(a)*s; v = math.sin(a)
            if side > .1 and -.35 < v < .35 and -.105 < x < -.02: return 'white' if x > -.032 or x < -.093 else 'blue'
            if k == 1: return hen(j, i) if x > -.17 else 'hen2'
            return 'wing' if x > -.12 or v > .3 else 'grey' if x > -.18 else 'back'
        skin(P, col, out=-1, closed=True)
def spread(k):
    N = 26
    for nm, s in (('l', 1), ('r', -1)):
        with zone(nm + str(k)):
            def edge(t): return .085 + .035*math.sin(math.pi*min(t*1.6, 1)) - .115*max(0, t - .45)**1.25/.473, -.085 - .035*ease(0, .35, t) + .055*ease(.45, 1.0, t)
            for i in range(N):
                t0, t1 = i/N, (i + 1)/N
                for m in range(6):
                    q = []
                    for t, v in ((t0, m/6), (t1, m/6), (t1, (m + 1)/6), (t0, (m + 1)/6)):
                        f, b = edge(t); f = max(f, b + .012); feather = .010*((t*N/1.0) % 1.0) if v == 1 else 0
                        q.append(Vector((lerp(f, b, v) - feather, s*.40*t, .012*math.sin(math.pi*v)*(1 - t) + .02*math.sin(math.pi*t))))
                    t, v = (t0 + t1)/2, (m + .5)/6
                    c = ('white' if v < .67 or t < .16 or t > .47 else 'blue') if v > .5 and .13 < t < .50 and v < .97 else 'back' if t > .6 and v > .3 else ('wing' if k == 0 else rnd.choice(('hen1', 'hen2')))
                    tri2(c, q[0], q[1], q[2]); tri2(c, q[0], q[2], q[3])
for k in range(3):
    with zone('b%d' % k): body(k)
    with zone('h%d' % k): head(k)
    if k < 2:
        with zone('f%d' % k): folded(k)
        spread(k)
write('ducks', 4)

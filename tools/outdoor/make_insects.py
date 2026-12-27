"""BUTTERFLIES AND THE BUMBLEBEE (engine/butterflies.h): 0 orange with black tips and white spots, 1 white with grey tips, 2 small blue, 3 the bee.
  blender -b -t 4 --python-exit-code 1 --python tools/outdoor/make_insects.py        -> levels/city/outdoor/insects.mesh
Frame: x ahead, y to port, z up. Sets b<k> (body), l<k> r<k> (the wings of a side, flat; they turn about the body's axis). Life size."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
def run(p): exec(compile(p.read_text(encoding='utf8'), str(p), 'exec'), globals())
run(ROOT/'tools/beach/beach_lib.py'); run(ROOT/'tools/outdoor/outdoor_kit.py')
bpy.ops.wm.read_factory_settings(use_empty=True)
FORE = [(.0, .0), (.10, .24), (.22, .52), (.33, .80), (.38, 1.0), (.30, 1.07), (.14, 1.02), (.0, .90), (-.10, .70), (-.14, .45), (-.12, .2), (-.06, .0)]      # (ahead, out), of a fore wing's length
HIND = [(-.03, .0), (-.04, .30), (-.08, .62), (-.20, .78), (-.36, .80), (-.52, .70), (-.62, .52), (-.64, .34), (-.55, .16), (-.36, .04), (-.18, .0)]
def inside(P, q):
    c = False
    for (x0, y0), (x1, y1) in zip(P, P[1:] + P[:1]):
        if (y0 > q[1]) != (y1 > q[1]) and q[0] < (x1 - x0)*(q[1] - y0)/(y1 - y0) + x0: c = not c
    return c
def wing(P, S, s, col, z, root):
    """The outline filled in rings toward its root, coloured by how near the edge it is; seen from both sides."""
    P = smooth_loop(P, 3); R = [1.0, .93, .84, .68, .45, .20, .0]; c = root
    for a, b in zip(R, R[1:]):
        for i in range(len(P)):
            q = [P[i], P[(i + 1) % len(P)]]; f = lambda p, k: Vector((S*(c[0] + (p[0] - c[0])*k), S*s*(c[1] + (p[1] - c[1])*k), z + .02*S*k))
            v = [f(q[0], a), f(q[1], a), f(q[1], b), f(q[0], b)]; m = ((q[0][0] + q[1][0])/2, (q[0][1] + q[1][1])/2); g = col(i/len(P), (a + b)/2, m)
            if b == 0: v = v[:3]
            for A in ([v[0], v[1], v[2]], [v[0], v[2], v[3]]) if len(v) == 4 else (v,):
                if (A[1] - A[0]).cross(A[2] - A[0]).length > 1e-12: tri2(g, *A)
def smooth_loop(P, n):
    out = []
    for i in range(len(P)):
        p0, p1, p2, p3 = (P[(i + k) % len(P)] for k in (-1, 0, 1, 2))
        for k in range(n): t = k/n; out.append(tuple(.5*(2*b + (c - a)*t + (2*a - 5*b + 4*c - d)*t*t + (3*b - a - 3*c + d)*t**3) for a, b, c, d in zip(p0, p1, p2, p3)))
    return out
def body(S, g, th):
    ax = [(-.62, .05), (-.40, .085), (-.12, .075), (.0, .10), (.16, .11), (.24, .06), (.30, .085), (.38, .06), (.41, .0)]
    skin([[(S*x, S*th*r*math.cos(TAU*i/8), S*th*r*math.sin(TAU*i/8)) for i in range(9)] for x, r in ax], g, out=-1, closed=True)
    for s in (-1, 1): tube(g, (S*.37, S*s*.02, S*.03), (S*.70, S*s*.17, S*.14), .00022, seg=3, caps=False)
SPEC = [(.030, lambda u, k, m: 'black' if k > .9 or (m[1] > .82 and k > .72) else 'dot' if m[1] > .84 and .60 < k < .72 and int(u*36) % 3 == 0 else 'vein' if int(u*36) % 6 == 0 and k > .3 else 'orange', 'black'),
        (.028, lambda u, k, m: 'grey' if m[1] > .92 and k > .7 else 'white', 'grey'),
        (.017, lambda u, k, m: 'edge' if k > .95 else 'navy' if k > .88 else 'blue', 'grey')]
for n, (S, col, b) in enumerate(SPEC):
    with zone('b%d' % n): body(S*1.0, b, 1.0)
    for nm, s in (('l', 1), ('r', -1)):
        with zone('%s%d' % (nm, n)): wing(FORE, S, s, col, .0006, (.02, .0)); wing(HIND, S, s, col, .0, (-.10, .0))
with zone('b3'):
    prof = [(-.0095, .0012, 'white'), (-.0080, .0046, 'white'), (-.0050, .0062, 'fur'), (-.0015, .0066, 'gold'), (.0010, .0056, 'fur'), (.0035, .0060, 'fur'), (.0060, .0050, 'gold'), (.0075, .0030, 'fur'), (.0092, .0034, 'fur'), (.0112, .0016, 'fur')]
    skin([[(x, r*math.cos(TAU*i/12), r*math.sin(TAU*i/12)) for i in range(13)] for x, r, _ in prof], lambda j, i: prof[j][2], out=-1, closed=True)
for nm, s in (('l', 1), ('r', -1)):
    with zone(nm + '3'): wing(FORE, .0125, s, lambda u, k, m: 'gauze', .0045, (.0, .0))
write('insects', 5)

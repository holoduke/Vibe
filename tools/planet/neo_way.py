# THE LAMPS ALONG THE ROAD FROM NEO CITY TO ITS AIRPORT (docs/systems/charter.md "The road there"; the owner, 2026-12-30: "make sure we have proper lighting from airport to neo city").
#   python tools/planet/neo_way.py            -> assets/sectors/neo-way
# Slender masts that bend over the road in one line, one every STEP metres, from the last lamp of the lakes' quarter over the hills and past the fork to the first of the airport's gate.
# They stand beside the roads as those lie (their `roads.ways`): made again when one of them is (`vibe_sectors link`).
# Each is a thin tall box with a light by it in the sidecar, so it falls when a car hits it, and its light goes out (src/engine/place_poles.h).
import math, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
from kit_lib import box, poly, cyl, light, solid, nograss
import highmill_plan as plan, make_highmill as mk, make_neo as mn, neo_plan as neo

ID = 'neo-way'
SECTORS = os.path.join(neo.ROOT, 'assets', 'sectors')
OUT = os.path.join(SECTORS, ID)
AT = (-22700.0, 50.0, -660.0)                               # home coordinates
STEP, HIGH, OFF, ARM = 27.0, 8.1, 1.55, 2.6                 # m from mast to mast; how high its light hangs; how far from the road's edge it stands; how far it reaches over
# the pieces of the way, from the city on: whose road, which, from where to where (None: from its beginning, to its end; else the point it is nearest to, home coordinates), whether it runs toward the city
WAY = [('highmill-brook-farm/1', 0, None, None, False), ('highmill-brook-farm/2', 0, None, (-22150.0, 82.0), False), ('neo-airport-road/1', 0, None, None, True)]
QUARTERS = ('neo-lake', 'neo-airport')                      # (their streets have lamps of their own, as far as their paving goes)


def ways(folder):
    """The roads of a place in home coordinates: a list of lines of (x, y, z, half)."""
    d = os.path.join(SECTORS, folder); f = next(f for f in os.listdir(d) if f.endswith('.places')); at = next(list(map(float, l.split()[1:4])) for l in open(os.path.join(d, f)) if l.split()[:1] == ['at']); out = []
    for l in open(os.path.join(d, 'roads.ways')):
        w = l.split()
        if w[:1] == ['road']: out.append([])
        elif w[:1] == ['p']: out[-1].append((float(w[1]) + at[0], float(w[2]) + at[1], float(w[3]) + at[2], float(w[4])))
    return out


def line():
    """The whole way as one line, from the city to the airport."""
    out = []
    for folder, k, a, b, back in WAY:
        P = ways(folder)[k]; near = lambda q: min(range(len(P)), key=lambda i: math.dist((P[i][0], P[i][2]), q)); P = P[near(a) if a else 0:(near(b) if b else len(P) - 1) + 1]
        ends = (P[0], P[-1]); P = P[::-1] if back else P
        if out and math.dist(out[-1][:3:2], P[0][:3:2]) > math.dist(out[-1][:3:2], P[-1][:3:2]): P = P[::-1]
        out += P
    return out


def masts():
    """Where they stand: the foot (home), the way over the road, how far along (0..1)."""
    L = line(); S = [0.0]
    for a, b in zip(L, L[1:]): S.append(S[-1] + math.dist(a[:3], b[:3]))
    all_ = [w for f in ('highmill-brook-farm/1', 'highmill-brook-farm/2', 'neo-airport-road/1', 'neo-fork', 'neo-lake', 'neo-airport') for w in ways(f)]; edges = []
    for q in QUARTERS: Q = neo.QUARTERS[q]; edges.append([(neo.CITY[0] + Q.at[0] + p[0], neo.CITY[2] + Q.at[2] + p[1]) for p in plan.spline(Q.edge, True, 4.0)])
    near = plan.Near([([(p[0], p[2]) for p in w], [p[3] for p in w]) for w in all_], 15.0, 8.0)
    out = []; s = 0.5 * STEP; i = 0
    while s < S[-1]:
        for d in (0, 3, -3, 6, -6, 9, -9, 12, -12):          # (not in the mouth of another road)
            t = min(max(s + d, 0.0), S[-1] - 0.01); i = next(k for k in range(len(S) - 1) if S[k + 1] > t); a, b = L[i], L[i + 1]; u = (t - S[i]) / (S[i + 1] - S[i]); j, k = max(i - 1, 0), min(i + 2, len(L) - 1)
            l = math.hypot(L[k][0] - L[j][0], L[k][2] - L[j][2]); dx, dz = (L[k][0] - L[j][0]) / l, (L[k][2] - L[j][2]) / l; r = (-dz, dx)
            p = [a[m] + (b[m] - a[m]) * u for m in range(4)]; f = (p[0] + r[0] * (p[3] + OFF), p[1], p[2] + r[1] * (p[3] + OFF))
            if near((f[0], f[2])) < OFF - 0.35: continue
            if any(plan.inside(E, (f[0], f[2])) for E in edges): break
            out.append((f, (-r[0], -r[1]), t / S[-1])); break
        s += STEP
    return out, S[-1]


def mast(x, y, z, o, k, warm):
    """One: a straight foot, then a bend that ends flat over the road; the light in a blade at its end. x z: its foot; o: toward the road."""
    seg = (12, 6, 4)[K.LOD]; h = HIGH; pts = [(0.0, 0.0), (0.0, 5.05), (0.05, 5.9), (0.22, 6.75), (0.58, 7.45), (1.15, 7.95), (1.85, 8.2), (ARM, 8.28)]; R = (0.112, 0.092, 0.087, 0.080, 0.073, 0.066, 0.058, 0.050)
    if K.LOD: pts, R = [pts[i] for i in (0, 1, 3, 5, 7)], [R[i] for i in (0, 1, 3, 5, 7)]
    Q = [(x + o[0] * a, y + b, z + o[1] * a) for a, b in pts]; s = (-o[1], o[0])
    for i in range(len(Q) - 1): cyl('mast' if i == 0 else 'mast_d', Q[i], Q[i + 1], R[i], seg, R[i + 1], caps=False)      # (its bend dark: so near the light white would burn)
    P = lambda a, b, c: (x + o[0] * a + s[0] * c, y + b, z + o[1] * a + s[1] * c)
    a0, a1, w = 1.75, 3.35, 0.17
    if K.LOD == 0:
        cyl('mast_d', (x, y - 2.4, z), (x, y + 0.10, z), 0.24, 14); cyl('mast_d', (x, y + 0.10, z), (x, y + 0.75, z), 0.155, 14, 0.120, caps=False)
        # the blade: thin toward its end, a pane of light under it
        T = [(a0, 0.6 * w), (a0 + 0.35, w), (a1 - 0.45, w), (a1, 0.45 * w)]
        for (p, u), (q, v) in zip(T, T[1:]):
            poly('mast', [P(p, 8.36, -u), P(q, 8.36, -v), P(q, 8.36, v), P(p, 8.36, u)], (0, 1, 0)); poly('mast_d', [P(p, 8.27, -u), P(q, 8.27, -v), P(q, 8.27, v), P(p, 8.27, u)], (0, -1, 0))
            for e in (1, -1): poly('mast', [P(p, 8.27, e * u), P(q, 8.27, e * v), P(q, 8.36, e * v), P(p, 8.36, e * u)], (s[0] * e, 0, s[1] * e))
        for p, u, e in ((T[0][0], T[0][1], -1), (T[-1][0], T[-1][1], 1)): poly('mast', [P(p, 8.27, -u), P(p, 8.27, u), P(p, 8.36, u), P(p, 8.36, -u)], (o[0] * e, 0, o[1] * e))
        poly('lamp', [P(a0 + 0.40, 8.262, -0.115), P(a1 - 0.42, 8.262, -0.115), P(a1 - 0.42, 8.262, 0.115), P(a0 + 0.40, 8.262, 0.115)], (0, -1, 0))
        # a line of the city's light up its back
        g = 'neon_v' if warm else 'neon_c'; e = 0.108; poly(g, [P(-e, 0.9, 0.028), P(-e, 0.9, -0.028), P(-e + 0.012, 4.7, -0.028), P(-e + 0.012, 4.7, 0.028)], (-o[0], 0, -o[1]))
        light(x + o[0] * ARM, y + HIGH, z + o[1] * ARM); solid((x - 0.13, y - 0.2, z - 0.13), (x + 0.13, y + 8.2, z + 0.13))
    else:                                                 # (from afar, from the air: a string of lights - a blade seen from the side is nothing)
        poly('lamp', [P(a0, 8.25, -0.16), P(a1, 8.25, -0.16), P(a1, 8.25, 0.16), P(a0, 8.25, 0.16)], (0, -1, 0)); t = (0, 0.30, 0.75)[K.LOD]
        for e in (1, -1): poly('lamp', [P(a0, 8.25, 0), P(a1, 8.25, 0), P(a1, 8.25 + t, 0), P(a0, 8.25 + t, 0)], (s[0] * e, 0, s[1] * e)); poly('lamp', [P(ARM, 8.25, -0.6), P(ARM, 8.25, 0.6), P(ARM, 8.25 + t, 0.6), P(ARM, 8.25 + t, -0.6)], (o[0] * e, 0, o[1] * e))


def make():
    M, length = masts(); os.makedirs(OUT, exist_ok=True); local = [((p[0] - AT[0], p[1] - AT[1], p[2] - AT[2]), o, t) for p, o, t in M]
    if len(M) > 250: sys.exit('neo_way.py: %d masts, more than one place may have (src/engine/place_poles.h)' % len(M))
    def model():
        for k, (p, o, t) in enumerate(local): mast(*p, o, k, t < 0.5)
    mk.make('lamps', model, OUT)
    x0, x1, z0, z1 = min(p[0][0] for p in local) - 6, max(p[0][0] for p in local) + 6, min(p[0][2] for p in local) - 6, max(p[0][2] for p in local) + 6
    s = '# The feet of the lamps along the road from Neo City to its airport (tools/planet/neo_way.py): no tree in them.\nplace %s\n' % ID
    s += ''.join('  shape disc %.1f %.1f 1\n' % (p[0], p[2]) for p, o, t in M) + '  at %.0f %.3f %.0f\n  clear rocks 1\n  clear props 1\n  clear trees 6\n' % AT
    open(os.path.join(OUT, ID + '.places'), 'w', newline='\n').write(s)
    f = os.path.join(OUT, 'place.pkg'); v = re.search(r'^version (\d+)', open(f).read(), re.M) if os.path.exists(f) else None
    have = {l.split()[1]: l.rstrip('\n') for l in open(os.path.join(plan.OUT, 'place.pkg')) if l.startswith('material ')}
    have['mast'] = 'material mast            -6 0.40 0.40 0.395'; have['mast_d'] = 'material mast_d          -6 0.065 0.067 0.070'
    t = '# THE LAMPS ALONG THE ROAD FROM NEO CITY TO ITS AIRPORT (tools/planet/neo_way.py; docs/systems/charter.md "The road there").\nvibe-place 2\nid %s\nversion %s\nplaces %s.places\nbox plot %.0f %.0f %.0f %.0f top 70\n' % (ID, v.group(1) if v else '1', ID, x0, z0, x1, z1)
    t += 'stream lamps lamps.mesh read 5400 free 6200\ncol lamps.col\nlevel near in 500 out 560 draw lamps:s\nlevel plain in 1600 out 1750 draw lamps:l1\nlevel far draw lamps:l2\n\n' + '\n'.join(have[g] for g in dict.fromkeys(mn.groups(os.path.join(OUT, 'lamps.mesh')))) + '\n'
    open(f, 'w', newline='\n').write(t); print('lamps      %d masts along %.0f m; box %.0f %.0f %.0f %.0f' % (len(M), length, x0, z0, x1, z1))


if __name__ == '__main__': make()

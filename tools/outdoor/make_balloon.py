"""THE HOT-AIR BALLOON: 24 gores, 17 m across, 26 m from the basket's floor to the crown (engine/balloons.h flies it, places/pastimes_air.cpp draws it).
  blender -b -t 4 --python-exit-code 1 --python tools/outdoor/make_balloon.py        -> levels/city/outdoor/balloon.mesh
Frame: z up from the basket's underside. Sets: bag (outside; g0 g1 g2 are the balloon's own colours), inside (the cloth seen from under, lit
by the burner), car (basket, frame, burner, cables), flame, f80_people."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
def run(p): exec(compile(p.read_text(encoding='utf8'), str(p), 'exec'), globals())
run(ROOT/'tools/beach/beach_lib.py'); run(ROOT/'tools/outdoor/outdoor_kit.py')
bpy.ops.wm.read_factory_settings(use_empty=True)
GORES, SUB, ROWS, R = 24, 4, 34, 8.5
Z0, Z1 = 5.0, 26.0                                  # the mouth, the crown
def prof(v):
    """The natural shape: a cone up from the mouth that rounds over into the crown."""
    a = v*math.pi
    P = [(.0, 1.55, 0.0), (.10, 2.85, .10), (.22, 4.75, .235), (.34, 6.45, .365), (.45, 7.65, .48), (.56, 8.35, .59), (.66, 8.48, .685), (.76, 7.95, .785), (.85, 6.65, .872), (.92, 4.75, .938), (.97, 2.4, .983), (1.0, 0.0, 1.0)]
    for k in range(len(P) - 1):
        if P[k][0] <= v <= P[k + 1][0]:
            p0, p1, p2, p3 = P[max(k - 1, 0)], P[k], P[k + 1], P[min(k + 2, len(P) - 1)]; t = (v - p1[0])/(p2[0] - p1[0])
            def h(i):
                m1, m2 = (p2[i] - p0[i])/(p2[0] - p0[0]), (p3[i] - p1[i])/(p3[0] - p1[0]); d = p2[0] - p1[0]
                return (2*t**3 - 3*t*t + 1)*p1[i] + (t**3 - 2*t*t + t)*d*m1 + (-2*t**3 + 3*t*t)*p2[i] + (t**3 - t*t)*d*m2
            return max(0.0, h(1)), h(2)
    return 0.0, 1.0
def bag(j, i, rows, off=0.0):
    r, z = prof(j/rows); a = TAU*i/(GORES*SUB); s = math.sin(math.pi*((i % SUB)/SUB)); puff = .030*r*s*(1 - .4*(j/rows))      # (each gore bulges out between its load tapes)
    q = r + puff + off; return (q*math.cos(a), q*math.sin(a), lerp(Z0, Z1, z) + .02*s)
N_ = GORES*SUB
def colour(j, i):
    g = i//SUB; b = j/ROWS
    if b > .93: return 'g2'
    if .45 < b < .62 and (g + (j - int(.45*ROWS))//2) % 3 == 0: return 'g2'        # (a band of steps round the widest part)
    return 'g0' if g % 2 == 0 else 'g1'
ZONE[0] = 'bag'
skin([[bag(j, i, ROWS) for i in range(N_ + 1)] for j in range(ROWS + 1)], colour, out=1, closed=True)
for g in range(GORES):                               # the load tapes
    path('tape', [Vector(bag(j, g*SUB, ROWS, .006)) for j in range(ROWS - 1)], .012, 4)
with zone('inside'):
    n = GORES*2; P = [[(prof(j/18)[0]*.992*math.cos(TAU*i/n), prof(j/18)[0]*.992*math.sin(TAU*i/n), lerp(Z0, Z1, prof(j/18)[1]) - .02) for i in range(n + 1)] for j in range(19)]
    skin(P, lambda j, i: 'in0' if (i//2) % 2 == 0 else 'in1', out=-1, closed=True)
# the scoop of fireproof cloth under the mouth
SC = [[(q*math.cos(TAU*i/48), q*math.sin(TAU*i/48), z) for i in range(49)] for q, z in ((1.32, 4.15), (1.42, 4.6), (1.56, 5.02))]
ZONE[0] = 'car'
skin(SC, 'nomex', out=1, closed=True, two=True)
# the basket: willow woven round posts, a suede rim, a leather foot
W_, D_, H_ = .80, .62, 1.14
def ring(k, z, grow=0.0):
    r = .16; hw, hd = W_ + grow - .05*(1 - z/H_), D_ + grow - .05*(1 - z/H_); P = []
    for cx, cy, a0 in ((hw - r, hd - r, 0), (-hw + r, hd - r, 90), (-hw + r, -hd + r, 180), (hw - r, -hd + r, 270)):
        for q in range(5): a = math.radians(a0 + 90*q/4); P.append((cx + r*math.cos(a), cy + r*math.sin(a), z))
    P.append(P[0]); return P
zs = [H_*k/19 for k in range(20)]
skin([ring(0, z, .012*(k % 2)) for k, z in enumerate(zs)], 'wicker', out=1, closed=True); skin([ring(0, z, -.03) for z in (0.04, H_)], 'wicker', out=-1, closed=True)
path('suede', ring(0, H_ + .01, -.012), .042, 9); path('suede', ring(0, .03, .0), .035, 7)
quad2('wood', (-W_ + .1, -D_ + .1, .05), (W_ - .1, -D_ + .1, .05), (W_ - .1, D_ - .1, .05), (-W_ + .1, D_ - .1, .05))
for y in (-.35, 0, .35): cbox('wood', (-W_ + .05, y - .035, -.06), (W_ - .05, y + .035, .0), .012)
with zone('d60_weave'):
    for k in range(1, 26): P = ring(0, H_*k/26, .016); path('willow', P, .0125, 5)
    for s in (-1, 1):
        for x in (-.45, .45): tube('suede', (x - .07, s*(D_ + .02), .55), (x + .07, s*(D_ + .02), .55), .017, seg=6)
for sx in (-1, 1):
    for sy in (-1, 1):
        a, b = Vector((sx*(W_ - .10), sy*(D_ - .10), H_)), Vector((sx*.40, sy*.34, 2.32)); tube('pad', a, b, .034, seg=10); tube('steel', b, b + Vector((0, 0, .06)), .03, seg=8)
        for d in (-1, 1): tube('wire', b, Vector(bag(0, (0 if sx > 0 else GORES//2)*SUB + (sy if sx > 0 else -sy)*SUB*(3 + 2*d if d > 0 else 2), ROWS)), .006, seg=5, caps=False)
for a, b in (((.40, .34), (.40, -.34)), ((.40, -.34), (-.40, -.34)), ((-.40, -.34), (-.40, .34)), ((-.40, .34), (.40, .34))): tube('steel', (*a, 2.36), (*b, 2.36), .022, seg=8)
for y in (-.16, .16):                                # two burners: coil, can, blast valve
    tube('steel', (0, y, 2.30), (0, y, 2.42), .10, .125, 16)
    for k in range(7): loop('coil', (0, y, 2.44 + .035*k), .105 + .008*math.sin(k), .012, 'z', 18, 6)
    tube('steel', (-.40, y, 2.36), (.40, y, 2.36), .015, seg=6); tube('red', (.03, y, 2.28), (.16, y, 2.20), .012, seg=6)
for sx in (-1, 1): tube('gas', (sx*.55, .38, .06), (sx*.55, .38, .80), .125, seg=16); lathe('steel', (sx*.55, .38, .80), [(.125, 0), (.09, .05), (.03, .08), (.03, .14), (0, .14)], 14, False, False); tube('hose', (sx*.55, .38, .92), (sx*.40, .30, 2.25), .012, seg=6)
with zone('flame'):                                  # its foot is the pivot; the game stretches it and lets it flicker
    for y in (-.16, .16):
        lathe('blue', (0, y, 0), [(.05, 0), (.11, .10), (.13, .30), (.08, .55), (0, .8)], 14, False, False)
        lathe('fire', (0, y, .10), [(.03, 0), (.12, .25), (.19, .75), (.17, 1.3), (.09, 1.9), (0, 2.5)], 14, False, False)
def stander(x, y, face, hands, wear, hair='hair', d=1000):
    a = math.radians(face); f = Vector((math.cos(a), math.sin(a), 0)); r = Vector((math.sin(a), -math.cos(a), 0)); u = Vector((0, 0, 1)); h = Vector((x, y, .97)); c = h + u*.42
    J = dict(hip=h, chest=c, neck=c + u*.15, head=c + u*.28 + f*.02, face=f)
    for s, k in (('l', -1), ('r', 1)):
        J[s + 'shoulder'] = c + r*k*.18 + u*.06; J[s + 'thigh'] = h + r*k*.09 - u*.05; J[s + 'knee'] = h + r*k*.10 - u*.46 + f*.03; J[s + 'ankle'] = h + r*k*.11 - u*.85; J[s + 'toe'] = J[s + 'ankle'] + f*.17 - u*.03
        sh = J[s + 'shoulder']; t = sh + (Vector(hands[0 if k < 0 else 1]) - Vector((0, 0, 0)) - sh); v = t - sh; L = min(v.length, .56); v.normalize(); dr = r*k*.5 - u; dr = (dr - v*dr.dot(v)).normalized()
        J[s + 'elbow'] = sh + v*L*.52 + dr*math.sqrt(max(0, .29**2 - (L*.52)**2)); J[s + 'hand'] = sh + v*L
    figure(J, dict(skin='skin', hand='skin', hair=hair, shoe='shoe', **wear), d)
with zone('f80_people'):
    stander(-.08, 0, 0, ((.05, .16, 2.12), (.42, -.22, 1.22)), dict(shirt='pilot', trousers='trousers', _arm='pilot'))
    stander(.42, .30, 45, ((.55, .58, 1.20), (.76, .30, 1.20)), dict(shirt='red', trousers='jeans', _arm='red'), 'blond')
    stander(-.50, -.26, -115, ((-.42, -.56, 1.20), (-.74, -.36, 1.20)), dict(shirt='shirt', trousers='trousers', _arm='shirt'))
write('balloon')

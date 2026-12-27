"""THE SAILING YACHT off the coast: a 12.2 m cruising sloop, own design (engine/sailing.h moves her, vk_engine/places/yachts.cpp draws her).
  blender -b -t 4 --python-exit-code 1 --python tools/outdoor/make_yacht.py        -> levels/city/outdoor/yacht.mesh
Frame: x to the bow, y to port, z up from the waterline. Sets: hull (all that is fixed), boom (boom and what turns with it), mainP / mainS (the
mainsail bellied to port / starboard), jibP / jibS, furl (sails stowed), chain (at anchor), wheel, light, f70_crew. The numbers of the rig are
in sailing.h too (kMast, kTack, kHead, kWheel): move both."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
def run(p): exec(compile(p.read_text(encoding='utf8'), str(p), 'exec'), globals())
run(ROOT/'tools/beach/beach_lib.py'); run(ROOT/'tools/outdoor/outdoor_kit.py')
bpy.ops.wm.read_factory_settings(use_empty=True)

L0, L1, B, DEEP = -6.1, 6.1, 1.92, .56
MAST, GOOSE, BOOM, TOP = .95, 2.62, 4.75, 17.6
TACK, HEAD = Vector((5.72, 0, 1.52)), Vector((1.02, 0, 15.9))
def f_(x): return (x - L0)/(L1 - L0)
def beam_(x):
    f = f_(x); return B*(1 - .20*((.42 - f)/.42)**2 if f < .42 else max(0.0, 1 - ((f - .42)/.58)**2.15)**.86)
def sheer(x): f = f_(x); return 1.13 + .20*max(0.0, f - .35)**1.6 + .02*(1 - f)
def deep(x): f = f_(x); return DEEP*max(0.0, math.sin(math.pi*min(1.0, .10 + .93*f)))**.8 - .02
def half(x, z):
    """The hull's half breadth at a height."""
    H, D = sheer(x), deep(x); t = max(0.0, min(1.0, (H - z)/(H + D)))
    s = t**(1/.62 if False else 1.35); return beam_(x)*max(0.0, 1 - s**2.3)**.5*(1 - .10*t)
xs = [L0 + (L1 - L0)*(1 - (1 - k/46)**1.25) for k in range(47)]
def stem(x, z): return x - .10*ease(.75, 1.0, f_(x))*max(0.0, sheer(x) - z)/1.3 + .16*(1 - ease(0, .06, f_(x)))*(sheer(x) - z)*0
zone_z = [1.0, .80, .55, .32, .17, .07, -.05, -.17, -.29, -.40, -.50, -.62]
def rows(x):
    H, D = sheer(x), deep(x); out = [H] + [min(H, max(-D, H - (1.13 - q)*1.0 if q > .3 else q)) for q in zone_z]; out[-1] = -D; return out
ZONE[0] = 'hull'
MATS = ['gel', 'paint', 'paint', 'paint', 'gel', 'accent', 'foul', 'foul', 'foul', 'foul', 'foul', 'foul']
for s in (-1, 1):
    P = [[(stem(x, z), s*half(x, z), z) for x in xs] for z in rows_] if False else [[(stem(x, rows(x)[k]), s*half(x, rows(x)[k]), rows(x)[k]) for x in xs] for k in range(13)]
    skin(P, lambda j, i: MATS[j], out=-s if False else s)
# the transom: a flat stern with a bathing step let into it
r0 = rows(L0)
for a, b in zip(r0, r0[1:]):
    if a - b > 1e-4: quad2('paint' if b > .16 else 'foul', (L0, half(L0, a), a), (L0, -half(L0, a), a), (L0, -half(L0, b), b), (L0, half(L0, b), b))
cbox('teak', (L0 - .42, -1.05, .30), (L0 + .02, 1.05, .345), .012, along=(0, 1, 0)); cbox('gel', (L0 - .44, -1.08, .22), (L0 + .02, 1.08, .30), .03)
# keel, bulb, rudder
def foil(g, pts, th, n=10):
    """A fin: pts = [(x_front, x_back, z)], th its thickness over its chord."""
    prof = [(k/n, .5*th*(2.97*math.sqrt(k/n) - 1.26*(k/n) - 3.52*(k/n)**2 + 2.84*(k/n)**3 - 1.02*(k/n)**4)*1.0) for k in range(n + 1)]
    for s in (-1, 1): skin([[(lerp(a, b, u), s*y*abs(a - b), z) for u, y in prof] for a, b, z in pts], g, out=s)
foil('foul', [(1.05, -1.15, -.35), (.80, -1.05, -1.75)], .14); foil('foul', [(-4.75, -5.45, -.10), (-4.85, -5.35, -1.65)], .16)
XF.append(Matrix.Translation((-.1, 0, -1.92)) @ Matrix.Rotation(math.pi/2, 4, 'Y')); lathe('foul', (0, 0, 0), [(.0, -1.35), (.12, -1.2), (.21, -.8), (.24, -.2), (.19, .5), (.08, 1.1), (0, 1.3)], 16, False, False); XF.pop()
# the deck round the cockpit and the cabin top
CX0, CX1, CW = -5.45, -1.75, 1.12                   # the cockpit: ends, half breadth
def deck_z(x, y): return sheer(x) - .012 + .035*(1 - (y/max(beam_(x), .05))**2)
for a, b in zip(xs, xs[1:]):
    for u, v in ((-1, 1),):
        ya, yb = beam_(a) - .02, beam_(b) - .02
        if ya < .03: continue
        S = [-1, -.72, -.62, -.3, 0, .3, .62, .72, 1]
        for q, w in zip(S, S[1:]):
            m = (a + b)/2; c = (q + w)/2*beam_(m); inside = CX0 < m < CX1 and abs(c) < CW
            if inside: continue
            g = 'teak' if abs(q + w)/2 < .95 else 'gel'
            quad(g, (a, q*ya, deck_z(a, q*ya)), (b, q*yb, deck_z(b, q*yb)), (b, w*yb, deck_z(b, w*yb)), (a, w*ya, deck_z(a, w*ya)), along=(1, 0, 0))
for s in (-1, 1): path('steel', [(x, s*(beam_(x) - .03), sheer(x) + .025) for x in xs if x < 5.95], .018, 6)
# the cockpit: benches with teak tops, floor, coamings
FL = .62
quad('teak', (CX0, -.42, FL), (CX1, -.42, FL), (CX1, .42, FL), (CX0, .42, FL), along=(1, 0, 0))
for s in (-1, 1):
    y0, y1 = s*.42, s*CW
    quad2('gel', (CX0, y0, FL), (CX1, y0, FL), (CX1, y0, 1.06), (CX0, y0, 1.06)); cbox('teak', (CX0 + .9, min(y0, y1), 1.045), (CX1, max(y0, y1), 1.075), .01, along=(1, 0, 0)); cbox('gel', (CX0, min(y0, y1), 1.03), (CX0 + .9, max(y0, y1), 1.075), .01)
    cbox('gel', (CX0 - .1, min(s*(CW - .02), s*(CW + .16)), .95), (CX1 + .15, max(s*(CW - .02), s*(CW + .16)), 1.43), .05)
quad2('gel', (CX0, -CW, FL), (CX0, CW, FL), (CX0, CW, 1.10), (CX0, -CW, 1.10)); quad2('gel', (CX1, -CW, FL), (CX1, CW, FL), (CX1, CW, 1.2), (CX1, -CW, 1.2))
cbox('gel', (CX0 - .16, -CW, 1.06), (CX0 + .02, CW, 1.20), .03)
# the cabin top: one smooth shape, its long dark windows let in
def roof(x):
    f = (x + 1.75)/5.3; w = lerp(1.18, .50, max(0, f)**1.5); h = .47*(1 - ease(.55, 1.0, f)*.93)*(.94 + .06*ease(0, .15, f)); return w, h
rx = [-1.75 + 5.3*k/26 for k in range(27)]
cross = [(-1.10, -.02), (-1.06, .25), (-1.0, .62), (-.93, .88), (-.80, 1.0), (-.4, 1.06), (0, 1.08), (.4, 1.06), (.80, 1.0), (.93, .88), (1.0, .62), (1.06, .25), (1.10, -.02)]
skin([[(x, -v*roof(x)[0], sheer(x) + .02 + z*roof(x)[1]) for v, z in cross] for x in rx], lambda j, i: 'window' if i in (1, 2, 9, 10) and 2 <= j <= 15 and j not in (8,) else 'gel', out=1)
quad('gel', *[(-1.75, y, z) for y, z in ((1.25, 1.1), (-1.25, 1.1), (-1.05, 1.62), (1.05, 1.62))]); skin([[(-1.755, v*1.18, sheer(-1.75) + .02 + z*roof(-1.75)[1]) for v, z in cross], [(-1.755, v*1.18, 1.1) for v, z in cross]], 'gel', out=-1)
cbox('window', (-1.80, -.32, .98), (-1.74, .32, 1.60), .012); cbox('gel', (-1.72, -.36, 1.60), (-.75, .36, 1.685), .03)     # (the companionway's doors and sliding hatch)
for x, w in ((1.75, .30), (3.35, .25)): z = sheer(x) + .02 + roof(x)[1]*1.08; cbox('steel', (x - w, -w, z - .02), (x + w, w, z + .035), .02); cbox('window', (x - w + .04, -w + .04, z), (x + w - .04, w - .04, z + .045), .012)
# sprayhood: a cloth bow over the companionway
hood = [[(x, math.cos(a)*w, 1.45 + math.sin(a)*h) for a in [math.pi*k/14 for k in range(15)]] for x, w, h in ((-.55, 1.02, .22), (-.95, 1.06, .62), (-1.45, 1.08, .74), (-1.95, 1.08, .70))]
skin(hood, lambda j, i: 'glass' if j == 0 and 3 <= i <= 10 else 'canvas', out=-1, two=True)
for k in (1, 3): path('steel', [Vector(p) for p in hood[k]], .012, 6)
# the mast with its spreaders, the standing rigging
zf = sheer(MAST) + .02 + roof(MAST)[1]*1.05
def oval(g, x, z0, z1, a, b, a1=None, n=16): a1 = a1 or a; skin([[(x + (a if z == z0 else a1)*math.cos(TAU*k/n), (b if z == z0 else b*a1/a)*math.sin(TAU*k/n), z) for k in range(n + 1)] for z in (z0, z1)], g, out=1, closed=True)
oval('spar', MAST, zf - .05, 13.0, .105, .070); oval('spar', MAST, 13.0, TOP, .105, .070, .060)
cbox('spar', (MAST - .09, -.06, TOP - .01), (MAST + .09, .06, TOP + .05), .015); tube('black', (MAST - .12, 0, TOP + .04), (MAST - .55, 0, TOP + .22), .008, seg=5); tube('black', (MAST, .04, TOP), (MAST, .04, TOP + .75), .004, seg=4)
def rig(a, b, r=.0055): tube('wire', a, b, r, seg=5, caps=False)
for s in (-1, 1):
    ch = (MAST - .35, s*(beam_(MAST - .35) - .06), sheer(MAST - .35)); t1, t2 = (MAST - .28, s*1.12, 7.1), (MAST - .20, s*.80, 11.8)
    for t, z in ((t1, 7.0), (t2, 11.7)): tube('spar', (MAST, 0, z), t, .036, .022, 8)
    rig(ch, t1); rig(t1, t2); rig(t2, (MAST, 0, 16.0)); rig((MAST - .30, s*(beam_(MAST) - .10), sheer(MAST)), (MAST, 0, 6.9)); rig(t1, (MAST, 0, 11.6))
    rig((L0 + .06, s*.95, 1.15), (L0 + .55, 0, 4.6))
rig((L0 + .55, 0, 4.6), (MAST - .05, 0, TOP - .02)); rig(TACK - Vector((0, 0, .1)), HEAD, .008)
# pulpit, pushpit, stanchions and guard wires
for s in (-1, 1):
    px = [-4.3, -2.6, -.9, .9, 2.7, 4.2]; E = lambda x, h: (x, s*(beam_(x) - .07), sheer(x) + h)
    for x in px: tube('steel', E(x, 0), E(x, .62), .0125, seg=6)
    for h in (.31, .60): path('wire', [E(x, h) for x in [L0 + .35] + px + [4.95]], .004, 5)
    path('steel', [E(4.95, 0), E(4.95, .62), (5.75, s*.24, sheer(5.7) + .68), (6.02, 0, sheer(5.9) + .68)], .0135, 7); tube('steel', (5.55, s*.30, sheer(5.5)), (5.75, s*.24, sheer(5.7) + .68), .0125, seg=6)
    path('steel', [E(L0 + .95, 0), E(L0 + .95, .62), E(L0 + .12, .62), (L0 + .08, s*.75, sheer(L0) + .62), (L0 + .08, s*.75, sheer(L0))], .0135, 7)
    tube('black', (5.52, s*.30, sheer(5.5) + .50), (5.60, s*.36, sheer(5.5) + .50), .045, seg=10)
lathe('ring', (L0 + .10, -.92, sheer(L0) + .10), [(.0, .0), (.20, .04), (.24, .14), (.20, .30), (0, .34)], 14)
with zone('wheel'):                                  # its middle is the pivot (sailing.h kWheel); it turns about x
    loop('steel', (0, 0, 0), .46, .013, 'x', 28, 7); tube('steel', (-.05, 0, 0), (.06, 0, 0), .045, seg=12)
    for k in range(5): a = TAU*k/5; tube('steel', (0, 0, 0), (0, .455*math.cos(a), .455*math.sin(a)), .008, seg=5)
cbox('gel', (-4.22, -.11, FL), (-4.04, .11, 1.46), .04); cbox('black', (-4.24, -.16, 1.44), (-4.02, .16, 1.62), .03)
with zone('d45_fit'):
    for s in (-1, 1):
        for x, y, r in ((-2.4, CW + .07, 1), (-3.4, CW + .07, 1), (-1.25, .62, .8)):
            z = 1.43 if y > 1 else 1.63; lathe('steel', (x, s*y, z), [(.075*r, 0), (.075*r, .03), (.052*r, .06), (.048*r, .12), (.066*r, .15), (.066*r, .17), (.03*r, .185), (0, .185)], 18, False, False)
        for x in (-5.3, .4, 5.0): y = beam_(x) - .12; tube('steel', (x - .10, s*y, sheer(x) + .05), (x + .10, s*y, sheer(x) + .05), .012, seg=6); tube('steel', (x, s*y, sheer(x)), (x, s*y, sheer(x) + .05), .016, seg=6)
        path('steel', [(-1.0, s*.62, 1.68), (.2, s*.60, 1.70), (1.2, s*.52, 1.68)], .013, 6)
        beam('black', (-1.6, s*(CW + .30), sheer(-1.5) + .02), (3.2, s*.95, sheer(3) + .02), .03, .022, .003)
        for k in range(3): path('rope', [(MAST - .25, s*(.10 + .035*k), 1.69), (-.70, s*(.40 + .04*k), 1.66)], .005, 5)
        cbox('cushion', (-3.6, s*.80 - .28, 1.075), (-1.95, s*.80 + .28, 1.135), .03)
    cbox('screen', (-4.245, -.13, 1.475), (-4.238, .13, 1.595), .002)
    for k in range(9): a = k*.7; tube('rope', (-1.98 + .10*math.cos(a), .95 + .10*math.sin(a), 1.10 + .008*k), (-1.98 + .10*math.cos(a + .7), .95 + .10*math.sin(a + .7), 1.108 + .008*k), .007, seg=5, caps=False)
    cbox('steel', (5.70, -.07, sheer(5.8) + .01), (6.22, .07, sheer(5.8) + .07), .015); path('chain', [(6.20, 0, 1.42), (6.24, 0, 1.18), (6.10, 0, .98)], .03, 7); beam('steel', (6.24, -.17, 1.02), (6.24, .17, 1.02), .10, .03)
# ---- the boom and the mainsail, modelled amidships; the game turns them about the mast (x MAST)
with zone('boom'):
    oval_z = GOOSE; skin([[(x, .058*math.cos(TAU*k/12), oval_z + .080*math.sin(TAU*k/12)) for k in range(13)] for x in (MAST - .12, MAST - BOOM)], 'spar', out=-1, closed=True)
    for x, s in ((MAST - .12, 1), (MAST - BOOM, -1)): cbox('black', (x - .03, -.062, oval_z - .085), (x + .03, .062, oval_z + .085), .02)
    tube('spar', (MAST - .15, 0, 1.85), (MAST - 1.35, 0, oval_z - .08), .028, seg=8)                               # (the vang)
def sail(kind, s, luff, foot, width, belly, twist, nu=14, nv=26, roach=0.0):
    """A cloth between its luff (a line up) and its leech: width(v) the chord at height v, bellied to side s."""
    rows_ = []
    for j in range(nv + 1):
        v = j/nv; a, w = luff(v), width(v); r = []
        for i in range(nu + 1):
            u = i/nu; c = belly*w*4*u*(1 - u)*(1 + .55*(1 - 2*u))*math.sin(math.pi*min(1, .10 + .9*(1 - v)**.8 + .0))**.5 if v < .999 else 0
            r.append(Vector((a.x - w*u*math.cos(twist*v), s*(c + w*u*math.sin(twist*v)), a.z + foot(u)*(1 - v)**3)))
        rows_.append(r)
    skin(rows_, kind, out=1, two=True, uv=lambda j, i: (rows_[j][i].x, rows_[j][i].z)); return rows_
HM = TOP - .25; Z0 = GOOSE + .16
def mw(v): return lerp(BOOM - .35, .22, v) + .62*math.sin(math.pi*v**.85)*(1 - .25*v)
def jw(v): return lerp(4.95, .06, v) - .16*math.sin(math.pi*v)
for name, s in (('P', 1), ('S', -1)):
    with zone('main' + name):
        M = sail('sail', s, lambda v: Vector((MAST - .11, 0, lerp(Z0, HM, v))), lambda u: -.05*math.sin(math.pi*u), mw, .105, .20)
        for v in (5, 10, 15, 20, 24):                       # the battens, the seams
            for o in (-.004, .004): path('batten', [p + Vector((0, o*1.6, 0)) for p in M[v]], .0065, 4)
        for o in (-.012, .012):
            words = [((6.9, 8.0), (.9, 1.7), 'mark')]
    with zone('jib' + name):
        ax = (HEAD - TACK); J = sail('sail', s, lambda v: TACK + ax*(.02 + .95*v), lambda u: -.10*math.sin(math.pi*u) + .28*u, jw, .115, .16, 12, 24)
        path('band', [r[-1] for r in J], .012, 4)
        path('rope', [J[0][-1], Vector((-1.2, s*1.30, 1.50))], .008, 5)
with zone('furl'):
    pts = [(x, .13 + .05*math.sin(x*5) + .10*ease(-2.6, .6, x), .16 + .16*ease(-3.6, .6, x)) for x in [MAST - .14 - 4.45*k/22 for k in range(23)]]
    skin([[(x, w*math.cos(a), GOOSE + .06 + h + h*1.0*math.sin(a)) for a in [TAU*k/14 for k in range(15)]] for x, w, h in pts], 'canvas', out=-1, closed=True)
    d = HEAD - TACK; tube('sail', TACK + d*.02, TACK + d*.45, .085, .070, 12); tube('sail', TACK + d*.45, TACK + d*.97, .070, .025, 12); tube('band', TACK + d*.02, TACK + d*.10, .088, .087, 12)
with zone('chain'): tube('chain', (6.24, 0, 1.24), (9.6, 0, -2.4), .016, seg=6, caps=False)
with zone('light'):
    tube('anchor', (MAST, 0, TOP + .05), (MAST, 0, TOP + .13), .032, seg=10)
with zone('nav'):
    tube('navred', (5.56, .345, sheer(5.5) + .50), (5.62, .372, sheer(5.5) + .50), .036, seg=10); tube('navgreen', (5.56, -.345, sheer(5.5) + .50), (5.62, -.372, sheer(5.5) + .50), .036, seg=10); tube('navwhite', (L0 + .06, 0, sheer(L0) + .60), (L0 + .02, 0, sheer(L0) + .60), .036, seg=10)
with zone('cabin'):
    for s in (-1, 1): quad2('cabin', (-1.25, s*1.262, 1.33), (1.25, s*1.135, 1.40), (1.25, s*1.118, 1.51), (-1.25, s*1.23, 1.50))
with zone('f70_crew'):
    figure(seated((-4.92, 0, 1.18), 0, hands=((-4.38, .30, 1.42), (-4.38, -.30, 1.42))), dict(skin='skin', hand='skin', hair='hair', shirt='jacket', trousers='trousers', shoe='white', _arm='jacket'), 1100)
    figure(seated((-2.75, .82, 1.18), -90), dict(skin='skin', hand='skin', hair='cap', shirt='shirt', trousers='shorts', shoe='white', _shin='skin'), 1100)
    cbox('gel', (-5.40, -.5, .98), (-4.75, .5, 1.075), .03)
cbox('gel', (-5.40, -.42, FL), (-4.72, .42, 1.06), .04); cbox('teak', (-5.38, -.42, 1.055), (-4.74, .42, 1.078), .008, along=(0, 1, 0))       # (the helmsman's seat)
write('yacht')

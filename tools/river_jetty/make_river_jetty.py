"""The river jetty: a small timber jetty with an open shelter where the station river meets the sea, a speedboat beside it.
Run headless in Blender from the root: blender -b --python-exit-code 1 --python tools/river_jetty/make_river_jetty.py
X east (out over the water), Y north (toward the river), Z up; the origin is the deck's top at the shore (home 1420, 21.55, -3066).
The boat's berth: src/engine/speedboat.h kRiver."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/mesh'))
exec((ROOT/'tools/beach/beach_lib.py').read_text(encoding='utf8'))
bpy.ops.wm.read_factory_settings(use_empty=True)
OUT = ROOT/'levels/city/places/river_jetty'
OUT.mkdir(exist_ok=True, parents=True)
random.seed(25)
rnd = random.uniform
LEN, HALF = 19.0, 1.10            # the walkway's length and half width
HX0, HX1, HY0, HY1 = 1.6, 5.4, -4.3, -HALF      # the shelter's floor, on the south side
BED = -11.0                       # the piles go down this far


def bed(x):                       # the ground under the deck (measured: vibe_roadbake --rivers --at)
    return max(BED, -.15-.62*max(0, x-1.0)) if x > 0 else 0.0


def boards(x0, x1, y0, y1, along_y=True, z=0.0):
    x, i = x0, 0
    while x < x1-.02:
        w = min(.145, x1-x)
        m = 'plank' if (i*7+int(y0*3)) % 5 else 'plank_b'
        j = rnd(-.018, .018)
        cbox(m, (x+.004, y0+j, z-.045+rnd(-.002, .002)), (x+w-.004, y1+j, z+rnd(-.003, .003)), .005)
        if FINE:
            for y in (y0+.18, y1-.18):
                for dx in (.04, .10): lathe('dark', (x+dx, y, z), [(.006, 0), (.006, .004)], 6)
        x += w; i += 1


def pile(x, y, top, r=.13):
    z0 = min(bed(x)-1.6, -1.2)
    lean = rnd(-.02, .02)
    tube('beamwood', (x+lean, y, z0), (x, y, top), r*1.08, r, seg=12)
    # dark with wet and weed round the tide's height
    if bed(x) < -1.2: tube('weed', (x+lean*.6, y, max(z0, -4.0)), (x+lean*.2, y, -1.15), r*1.13, r*1.11, seg=12, caps=False)
    BOX((x-r, y-r, z0), (x+r, y+r, top))


def deck():
    boards(-1.8, LEN, -HALF, HALF)
    BOX((-1.8, -HALF, -.3), (LEN, HALF, 0))
    boards(HX0, HX1, HY0, HY1-.01)
    BOX((HX0, HY0, -.3), (HX1, HY1, 0))
    for y in (-.86, 0, .86): beam('beamwood', (-1.8, y, -.15), (LEN-.05, y, -.15), .10, .20, .008)
    for y in (HY0+.12, -2.7, -1.35): beam('beamwood', (HX0, y, -.15), (HX1, y, -.15), .10, .20, .008)
    for k in range(7):
        x = .6+k*(LEN-1.0)/6
        for y in (-HALF-.10, HALF+.10): pile(x, y, .42 if y > 0 and k in (3, 5) or k == 6 else -.02)
        beam('beamwood', (x, -HALF-.32, -.34), (x, HALF+.32, -.34), .13, .19, .010)
        if FINE and k > 1:
            for s in (-1, 1): beam('beamwood', (x, s*(HALF+.05), -2.2), (x, -s*(HALF-.1), -.42), .05, .13, .006)
    for x in (HX0+.15, HX1-.15): pile(x, HY0+.12, -.02)
    # a kerb along the open side, the rubbing strake where the boat lies
    for a, b in ((HX1+.1, LEN-.1),): beam('beamwood', (a, -HALF+.07, .06), (b, -HALF+.07, .06), .11, .10, .012)
    beam('beamwood', (9.0, HALF+.03, -.42), (LEN-.2, HALF+.03, -.42), .07, .22, .012)


def cleats():
    for x in (10.2, 17.6):
        with at(x, HALF-.22, 0):
            for s in (-1, 1): lathe('steel', (s*.07, 0, 0), [(.022, 0), (.018, .06)], 10)
            tube('steel', (-.17, 0, .075), (.17, 0, .075), .018, seg=10)
            BOX((-.17, -.03, 0), (.17, .03, .1))
    # her lines, from the cleats down to the boat (its deck stands some 90 cm under this one)
    for a, b in (((10.2, HALF-.22, .07), (11.3, 1.62, -.78)), ((17.6, HALF-.22, .07), (16.6, 2.0, -.72))):
        rope('line', sag(a, b, .10, 10), .011, 7)
    # a coil on the boards
    p = [(8.5+(.20-.0016*i)*math.cos(i*.42), .55+(.20-.0016*i)*math.sin(i*.42), .014+.0004*i) for i in range(70)]
    rope('line', p, .011, 6)


def ladder():
    x = 7.6
    for s in (-1, 1): tube('steel', (x+s*.21, HALF+.12, -3.1), (x+s*.21, HALF+.12, .62), .022, seg=10); tube('steel', (x+s*.21, HALF+.12, .62), (x+s*.21, HALF-.30, .02), .022, seg=10)
    for k in range(10): tube('steel', (x-.21, HALF+.12, -2.95+k*.30), (x+.21, HALF+.12, -2.95+k*.30), .016, seg=8)


def shelter():
    # Four posts, a pitched shingle roof, boarded on the weather sides (south and west), a bench along the back wall.
    posts = [(HX0+.12, HY0+.12), (HX1-.12, HY0+.12), (HX0+.12, HY1-.14), (HX1-.12, HY1-.14)]
    for x, y in posts:
        cbox('beamwood', (x-.065, y-.065, -.02), (x+.065, y+.065, 2.36), .012); BOX((x-.07, y-.07, 0), (x+.07, y+.07, 2.4))
    for y in (HY0+.12, HY1-.14): beam('beamwood', (HX0-.25, y, 2.42), (HX1+.25, y, 2.42), .10, .16, .01)
    ym, top = (HY0+HY1)/2, 3.18
    for x in (HX0+.12, (HX0+HX1)/2, HX1-.12):
        for s in (-1, 1): beam('beamwood', (x, ym, top-.15), (x, ym+s*1.86, 2.36), .06, .12, .006)
        beam('beamwood', (x, HY0+.12, 2.44), (x, HY1-.14, 2.44), .06, .12, .006)
    beam('beamwood', (HX0-.28, ym, top-.04), (HX1+.28, ym, top-.04), .06, .14, .006)
    for s in (-1, 1):
        n = 13 if FINE else 7
        for r in range(n):
            a, b = r/n, (r+1.35)/n
            ya, yb = ym+s*1.98*a, ym+s*1.98*min(b, 1.02)
            za, zb = top+.03-.80*a, top+.012-.80*min(b, 1.02)
            x = HX0-.32
            while x < HX1+.31:
                w = rnd(.11, .21) if FINE else .5
                w = min(w, HX1+.32-x)
                g, e = rnd(-.004, .008), rnd(-.012, .012)
                q = [(x+.002, ya, za+g), (x+w-.002, ya, za+g), (x+w-.002, yb+s*e, zb+g+.012), (x+.002, yb+s*e, zb+g+.012)]
                if s > 0: q.reverse()
                m = 'shingle' if rnd(0, 1) < .7 else 'shingle_b'
                quad2(m, *q, along=(0, 1, 0))
                quad2(m, q[2] if s > 0 else q[3], q[3] if s > 0 else q[2], *[(p[0], p[1], p[2]-.014) for p in ((q[3], q[2]) if s > 0 else (q[2], q[3]))])
                x += w
    beam('beamwood', (HX0-.33, ym, top+.05), (HX1+.33, ym, top+.05), .16, .035, .006)
    def wall(p, q, h0, h1):
        p3, q3 = Vector((*p, 0)), Vector((*q, 0)); d = q3-p3; n = max(1, round(d.length/.15)); u = d.normalized()
        for i in range(n):
            a, b = p3+u*(d.length*i/n+.003), p3+u*(d.length*(i+1)/n-.003)
            v = Vector((-u.y, u.x, 0))*.011
            lo, hi = h0+rnd(0, .02), h1
            m = 'slat' if (i*5) % 7 else 'plank_b'
            c = [a-v, b-v, b+v, a+v]
            for k in range(4):
                e, f = c[k], c[(k+1) % 4]
                quad(m, (e.x, e.y, lo), (f.x, f.y, lo), (f.x, f.y, hi), (e.x, e.y, hi), along=(0, 0, 1))
            quad(m, *[(e.x, e.y, hi) for e in c])
        lo = (min(p[0], q[0])-.03, min(p[1], q[1])-.03, 0); BOX(lo, (max(p[0], q[0])+.03, max(p[1], q[1])+.03, h1))
    wall((HX0+.18, HY0+.06), (HX1-.18, HY0+.06), .06, 2.33)
    wall((HX0+.06, HY0+.2), (HX0+.06, HY1-.22), .06, 2.33)
    # the bench
    for k in range(3): cbox('slat', (HX0+.25, HY0+.22+k*.125, .43), (HX1-.45, HY0+.335+k*.125, .465), .006)
    for x in (HX0+.5, HX1-.8): cbox('beamwood', (x-.04, HY0+.22, 0), (x+.04, HY0+.56, .43), .008)
    BOX((HX0+.25, HY0+.2, 0), (HX1-.45, HY0+.6, .47))
    # shelf with a lantern, a paddle and two life vests on pegs, a fuel can and a crate
    with at((HX0+HX1)/2, ym, 2.02):
        tube('dark', (0, 0, .22), (0, 0, .32), .006, seg=6)
        lathe('dark', (0, 0, .15), [(.02, .08), (.085, .02), (.09, 0)], 14); lathe('lampglass', (0, 0, 0), [(.05, 0), (.062, .06), (.05, .15)], 14); lathe('dark', (0, 0, -.03), [(.065, 0), (.065, .03)], 14)
        LIGHT((0, 0, .05))
    if FINE:
        for x, m in ((2.5, 'red'), (3.1, 'orange')):
            y = HY0+.13
            for s in (-1, 1): cbox(m, (x+s*.13-.085, y-.03, 1.18), (x+s*.13+.085, y+.035, 1.72), .025)
            cbox(m, (x-.17, y-.035, 1.56), (x+.17, y-.012, 1.80), .01)
            for z in (1.28, 1.46): cbox('dark', (x-.22, y+.033, z), (x+.22, y+.040, z+.035), .002)
        tube('slat', (4.3, HY0+.13, .55), (4.3, HY0+.13, 1.9), .016, seg=10); cbox('slat', (4.215, HY0+.12, .16), (4.385, HY0+.14, .62), .008)
    cbox('red', (4.62, -1.95, 0), (4.98, -1.75, .34), .03); tube('dark', (4.70, -1.85, .39), (4.90, -1.85, .39), .013, seg=8); lathe('dark', (4.93, -1.85, .33), [(.025, 0), (.025, .05)], 10)
    BOX((4.6, -1.97, 0), (5.0, -1.73, .4))
    for k in range(4): cbox('slat', (1.85, -2.05+.0, .02+k*.095), (2.45, -2.03, .10+k*.095), .004); cbox('slat', (1.85, -1.61, .02+k*.095), (2.45, -1.59, .10+k*.095), .004); cbox('slat', (1.83, -2.05, .02+k*.095), (1.85, -1.59, .10+k*.095), .004); cbox('slat', (2.45, -2.05, .02+k*.095), (2.47, -1.59, .10+k*.095), .004)
    BOX((1.83, -2.05, 0), (2.47, -1.59, .4))


def ring_and_sign():
    x, y = 6.1, -HALF+.10
    cbox('beamwood', (x-.05, y-.05, 0), (x+.05, y+.05, 1.75), .01)
    n = 28
    for i in range(n):
        a, b = TAU*i/n, TAU*(i+1)/n
        f = lambda t: (x+.27*math.cos(t), y+.10, 1.25+.27*math.sin(t))
        tube('white' if i % 7 > 1 else 'red', f(a), f(b), .055, seg=10, caps=False)
    BOX((x-.33, y-.05, 0), (x+.33, y+.16, 1.75))


FINE = True
deck(); cleats(); ladder(); shelter(); ring_and_sign()


def save(name):
    print(name, write_mesh(str(OUT/(name+'.mesh'))), 'triangles in', len(G), 'parts', flush=True)


save('jetty')
near_boxes, near_lights = list(BOXES), list(LIGHTS)
G = {}
# From far off: the deck as a slab, the piles, the shelter's roof and walls.
box('plank', (-1.8, -HALF, -.3), (LEN, HALF, 0)); box('plank', (HX0, HY0, -.3), (HX1, HY1, 0))
for k in range(7):
    x = .6+k*(LEN-1.0)/6
    for y in (-HALF-.1, HALF+.1): tube('beamwood', (x, y, -6), (x, y, .2), .13, seg=5)
ym = (HY0+HY1)/2
for s in (-1, 1): quad2('shingle', (HX0-.3, ym, 3.2), (HX1+.3, ym, 3.2), (HX1+.3, ym+s*1.98, 2.4), (HX0-.3, ym+s*1.98, 2.4))
quad2('slat', (HX0, HY0, 0), (HX1, HY0, 0), (HX1, HY0, 2.4), (HX0, HY0, 2.4)); quad2('slat', (HX0, HY0, 0), (HX0, HY1, 0), (HX0, HY1, 2.4), (HX0, HY0, 2.4))
save('distant')
records = ['deck -1.8 0 %.3f 0 %.3f' % (LEN, 2*HALF), 'nograss -1.9 %.2f %.2f %.2f' % (-HALF-.2, HX1, -HY0+.2)]
for x, y, z, a, b, c in near_boxes: records.append('box %.3f %.3f %.3f %.3f %.3f %.3f' % (x, z, -b, a, c, -y))
for x, y, z, _ in near_lights: records.append('light %.3f %.3f %.3f' % (x, z, -y))
(OUT/'jetty.col').write_text('# the river jetty\'s sidecar (engine/place_package.h), from its `at`; written by tools/river_jetty/make_river_jetty.py\n'+'\n'.join(records)+'\n', newline='\n')
print(len(near_boxes), 'colliders,', len(near_lights), 'lights')

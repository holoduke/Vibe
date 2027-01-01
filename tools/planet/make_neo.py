# NEO CITY'S OTHER QUARTERS (neo_plan.py; docs/systems/highmill.md "The quarters on the hills"): their files.
#   python tools/planet/make_neo.py kit [<design> ..]                     the towers of neo_towers.py -> assets/kits/neo/<design>.mesh + .col
#   python tools/planet/make_neo.py <quarter> [streets | package | ground | nav ..]      (nothing named after it: all it can)
# A new quarter, or a street or an edge of one moved: `<quarter> streets package`, `vibe_sectors roads assets/sectors/<quarter>`, `<quarter> package ground nav`,
# `vibe_sectors overview assets/sectors`. What stands about in the streets is found anew each time from the streets as they lie (furnish).
import math, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit_lib as K
import highmill_lib as lib, highmill_plan as plan, highmill_ground as ground_, highmill_street as street_
import neo_plan as neo, neo_towers as towers, neo_more as more, neo_more2 as more2, neo_airhall as air
import highmill_sound as sound_
import make_highmill as mk

NEW = 'bloom sail honey terra arena spiral halo frame pagoda cocoon hive rowa rowb rowc'.split()
MORE = 'vase origami rack arches moongate shards drum ladder cubes'.split()      # (no house twice: neo_more.py; the valley's five of them are make_highmill.py's)
MORE2 = 'fold tulip canala canalb canalc shells trio thread harp flame plates coral wells book pearl helix drape'.split()
DESIGNS = dict(mk.DESIGNS); DESIGNS.update({n: getattr(towers, n) for n in NEW}); DESIGNS.update({n: getattr(more, n) for n in MORE}); DESIGNS.update({n: getattr(more2, n) for n in MORE2}); DESIGNS.update(airhall=air.airhall, airtower=air.airtower)      # (the airport's: neo_airhall.py)
ROADS = 'r_asphalt r_dirt r_verge r_paint r_rail r_post r_black r_red r_glint'.split()      # (the roads' materials: vibe_sectors writes them itself)
FRONT = {0: (0, 1), 1: (1, 0), 2: (0, -1), 3: (-1, 0)}


# ------------------------------------------------------------------------------------------------ its streets, and what the ground is levelled for
def streets(q):
    via = lambda P: '\n'.join('  via  ' + '  '.join('%.1f %.1f' % p for p in P[i:i + 6]) for i in range(0, len(P), 6))
    s = '# %s: ITS STREETS, metres from its middle (made by tools/planet/make_neo.py from neo_plan.py; what these lines are: docs/systems/hosting-a-sector.md "Its roads").\n\n' % q.title
    s += ''.join('meets %s\n' % m for m in q.meets)
    for r in q.streets: s += '\n# %s\nroad %s\n%s%s\n  width %g\n  %smarks both\n  wear none\n' % (r.why, r.name, '  loop\n' if r.loop else '', via(plan.spline(r.points, r.loop, r.step)), r.width, r.more)
    os.makedirs(q.folder, exist_ok=True); open(os.path.join(q.folder, q.id + '.roads'), 'w', newline='\n').write(s)
    print('streets    %s.roads: %d' % (q.id, len(q.streets)))


def kept(path, a, b):
    """The lines of a file from one mark to another, with them: what another tool wrote there."""
    if not os.path.exists(path): return ''
    s = open(path).read(); i = s.find(a)
    return s[i:s.index('\n', s.index(b, i)) + 1] if i >= 0 else ''


def places(q):
    """Its ground: level 45 cm under the paving within its edge and a few metres, over into the land round it within 40."""
    E = plan.spline(q.edge, True); z0 = min(p[1] for p in E); z1 = max(p[1] for p in E); m = 60; h = (z1 - z0) / m; rows = []
    for i in range(m):
        a, b = z0 + i * h, z0 + (i + 1) * h; X = [p[0] for p in E if a - 1.5 <= p[1] <= b + 1.5]; r = [a, b, min(X) - 2, max(X) + 2]
        if rows and abs(rows[-1][2] - r[2]) < 6 and abs(rows[-1][3] - r[3]) < 6: rows[-1][1] = b; rows[-1][2] = min(rows[-1][2], r[2]); rows[-1][3] = max(rows[-1][3], r[3])
        else: rows.append(r)
    f = os.path.join(q.folder, q.id + '.places'); roads = kept(f, '# --- the roads', '# --- to here'); X, Z = q.home(0, 0); y = neo.CITY[1] + q.at[1]
    s = "# %s: its ground (what these lines are: src/engine/world_places.h). Made by tools/planet/make_neo.py but its roads.\nplace %s\n" % (q.title, q.id)
    s += ''.join('  shape rect %.0f %.0f %.0f %.0f\n' % (X + r[2], Z + r[0], X + r[3], Z + r[1]) for r in rows)
    s += '  at %.0f %.3f %.0f\n  clear rocks 10\n  clear props 8\n  clear trees 6\n  ground flat %.3f blend %s\n  woods 6 36\n%s' % (X, y, Z, y - 0.45, q.blend, roads)
    open(f, 'w', newline='\n').write(s)


# ------------------------------------------------------------------------------------------------ what stands about
def furnish(q):
    """Finds a place for stalls, terraces, shelters, charging bays, bicycles, bins and pillars: beside a street or before a door, clear of everything else and of each other."""
    if q.street_furniture or not os.path.exists(os.path.join(q.folder, 'roads.ways')): return
    ground_.use(q); S = ground_.site(); known = {}; done = []
    def info(x, z):
        k = (round(x), round(z))
        if k not in known: known[k] = (S.street(k), S.edge(k), ground_.footprint(k, 1.6), ground_.taken(k, 1.4), ground_.near_crossing(k, 3.5))
        return known[k]
    def fits(x, z, hx, hz, least):
        nx, nz = math.ceil(hx / 1.5), math.ceil(hz / 1.5)
        for i, j in sorted(((i, j) for i in range(-nx, nx + 1) for j in range(-nz, nz + 1)), key=lambda p: -abs(p[0]) - abs(p[1])):
            s, e, f, t, c = info(x + hx * i / nx, z + hz * j / nz)
            if s < least or e < 1.5 or f or t or c: return False
        return not any(abs(X - x) < a + hx + 1.5 and abs(Z - z) < b + hz + 1.5 for X, Z, a, b in done)
    def pick(name, n, near, apart, least=1.6, kerb=None, face=False, most=60):
        hx, hz = plan.SIZE[name]; C = []; b = S.box
        for x in range(int(b[0]), int(b[2]), 2):
            for z in range(int(b[1]), int(b[3]), 2):
                a0 = min(near, key=lambda a: math.dist((x, z), a)); v = math.dist((x, z), a0)
                if v > most: continue
                for t in range(4):
                    a, b_ = (hz, hx) if t % 2 else (hx, hz); f = FRONT[t]; front = (x + f[0] * hz, z + f[1] * hz)
                    if kerb:                                  # (its front along the kerb)
                        s = info(*front)[0]
                        if not kerb[0] < s < kerb[1] or info(x, z)[0] < s + 0.6 * hz: continue
                        d = [info(front[0] + f[1] * k * hx * 0.9, front[1] - f[0] * k * hx * 0.9)[0] for k in (1, -1)]
                        if abs(d[0] - d[1]) > 1.2: continue
                    if not fits(x, z, a, b_, least): continue
                    C.append((v - (14 * ((a0[0] - x) * f[0] + (a0[1] - z) * f[1]) / max(v, 1.0) if face else 0.0), x, z, t))
        got = []
        for v, x, z, t in sorted(C):
            if len(got) == n: break
            a, b_ = (hz, hx) if t % 2 else (hx, hz)
            if any(math.dist((x, z), g[1]) < apart for g in got) or not fits(x, z, a, b_, least): continue
            got.append((name, (x, z), t)); done.append((x, z, a, b_))
        return got
    P_ = [p for p in q.plots if p[0] in neo.HALF]
    doors = []
    for n, (x, z), m, c, t, h in P_:
        a, b = h[::-1] if t % 2 else h; doors += [(x, z + b + 5), (x, z - b - 5), (x + a + 5, z), (x - a - 5, z)]
    ring = [(p[0], p[2]) for p in S.ways['ring'][0][::3]]; want = dict(q.want); out = pick('stall', want['stall'], doors, 40, 2.0, face=True, most=16)
    for n, (x, z), t in q.stands: out.append((n, (x, z), t)); a, b_ = plan.SIZE[n][::-1] if t % 2 else plan.SIZE[n]; done.append((x, z, a, b_))
    out += pick('terrace', want['terrace'], [(p[0] + 7 * FRONT[t][0], p[1] + 7 * FRONT[t][1]) for n, p, t in out] or doors, 20, 2.0, most=18)
    out += pick('shelter', want['shelter'], ring, 110, 0.5, kerb=(0.5, 1.6), most=9) + pick('pods', want['pods'], ring, 110, 0.5, kerb=(0.6, 3.0), most=12)
    out += pick('bikes', want['bikes'], doors, 45, most=14) + pick('corner', want['corner'], ring, 60, 1.4, most=14)
    q.street_furniture = [(n, (float(x), float(z)), i % 2 if n in ('terrace', 'bikes', 'pods') else 0, 0, t, plan.SIZE[n]) for i, (n, (x, z), t) in enumerate(out)]
    q.plots = q.towers + q.street_furniture
    print('           %d things in its streets: %s' % (len(out), ' '.join('%s %d' % (k, sum(o[0] == k for o in out)) for k in want)))


# ------------------------------------------------------------------------------------------------ its package
def groups(path):
    """The materials a model names, without the level of detail before them."""
    return {l.split()[1].split('.', 1)[1] for l in open(path) if l.startswith('mesh ')}


def package(q):
    places(q); furnish(q); ground_.use(q); S = ground_.site() if os.path.exists(os.path.join(q.folder, 'roads.ways')) else None
    f = os.path.join(q.folder, 'place.pkg'); E = plan.spline(q.edge, True); box = [min(p[0] for p in E), min(p[1] for p in E), max(p[0] for p in E), max(p[1] for p in E)]
    used = []
    for p in q.plots:
        if p[0] not in used: used.append(p[0])
    have = {}                                             # the valley's materials: a design's own (`twist.glass`) and everybody's
    for l in open(os.path.join(plan.OUT, 'place.pkg')):
        w = l.split(None, 2)
        if w and w[0] == 'material' and w[1] not in ROADS: have[w[1]] = l.rstrip('\n')
    have.update({l.split()[1]: l for l in q.materials + neo.MATERIALS})
    want = {}; lost = []
    for d in used:
        for g in groups(os.path.join(neo.KIT, d + '.mesh')):
            want[g] = 1; want['%s.%s' % (d, g)] = 1
            if g not in have and '%s.%s' % (d, g) not in have: lost.append('%s.%s' % (d, g))
    if os.path.exists(os.path.join(q.folder, 'ground.mesh')): g = groups(os.path.join(q.folder, 'ground.mesh')); want.update(dict.fromkeys(g, 1)); lost += [m for m in g if m not in have]
    mats = [l for n, l in have.items() if n in want]
    films = [n for n in have if n in want and n.startswith('film_')]      # (the same files as the valley's: a film is read once, however many walls show it; numbered from the first of this place's)
    mats = ['material %-13s %d 1.00 1.00 1.00' % (l.split()[1], -100 - films.index(l.split()[1])) if l.split()[1] in films else l for l in mats]
    for n in films:
        if not os.path.exists(os.path.join(neo.KIT, 'film', n[5:] + '.mp4')): sys.exit('make_neo.py: the film %s is not in the kit (assets/kits/neo/film)' % n[5:])
    if lost: sys.exit('make_neo.py: no material for ' + ' '.join(lost))
    old = open(f).read() if os.path.exists(f) else ''
    v = re.search(r'^version (\d+)', old, re.M); tiles = re.findall(r'^heights .*\n', old, re.M)
    roads = kept(f, '# --- the roads', '# --- to here') or ''
    r = ':s roads:s' if roads else ':s'
    s = '# %s (tools/planet/make_neo.py, neo_plan.py; docs/systems/highmill.md "The quarters on the hills"). Its towers are of the kit assets/kits/neo.\n' % q.title.upper()
    s += 'vibe-place 2\nid %s\nversion %s\ncity neo\nplaces %s.places\n%sbox plot %.0f %.0f %.0f %.0f top 60\nroads %s.roads\n' % (q.id, v.group(1) if v else '1', q.id, ''.join(tiles), box[0] - 4, box[1] - 4, box[2] + 4, box[3] + 4, q.id)
    if os.path.exists(os.path.join(q.folder, q.id + '.nav')): s += 'nav %s.nav\n' % q.id
    s += q.heath()
    s += ''.join('film pkg:neo_kit/film/%s.mp4\n' % n[5:] for n in films)
    s += '\n' + ''.join('design %-7s model pkg:neo_kit/%s.mesh col pkg:neo_kit/%s.col\n' % (d, d, d) for d in used)
    s += ''.join('plot %-8s %d %d %d  %g 0 %g %d\n' % (n, m, c, t, x, z, i + 1) for i, (n, (x, z), m, c, t, _) in enumerate(q.plots))
    s += 'plots read 5400 free 6200 shell s 430 480 props p 120 140 untraced plain l1 1500 1700 box l2\n'
    mk.make('bays', lambda: mk.street_.bays(q.plots), q.folder); g = sum(p[0] == 'pods' for p in q.plots)      # (the bays with a charger, and the game's own cars in them)
    s += '\nstream ground ground.mesh read 5400 free 6200\ncol ground.col\n' + mk.street_.PARKED % (mk.street_.TAKE, mk.street_.TAKE, mk.street_.bay_seed(g, 1000 * (1 + list(neo.QUARTERS).index(q.id)))) + roads
    s += 'level near in 300 out 340 plots cars draw ground%s bays:*\nlevel plain in 1100 out 1250 plots draw ground%s\nlevel far plots draw ground%s\n' % (r, r.replace(':s', ':l1', 1), r.replace(':s', ':l2'))
    s += sound_.quarter(q) + ''.join('air %s\n' % a for a in q.air) + 'roomlights %d %d\n\n' % q.rooms + '\n'.join(mats) + '\n' + '\n'.join(neo.COLOURS) + '\n'
    open(f, 'w', newline='\n').write(s)
    print('package    %s: %d towers of %d designs, %d materials' % (q.id, len(q.towers), len(used), len(mats)))


# ------------------------------------------------------------------------------------------------ its ground, and who walks there
def ground(q):
    furnish(q); ground_.use(q); mk.make('ground', ground_.ground, q.folder)


# where a police car (mp: the soldiers') stands by with its crew of two (src/npc/posts.h): metres from the quarter's middle, near its street
POSTS = {'neo-heights': ['post heights patrol 0 88 the Heights'], 'neo-lake': ['post lakes patrol 0 -44 the lakes'],
         'neo-north': ['post lanterns patrol 0 -92 the lantern quarter'],
         'neo-airport': ['post airport patrol 84 30 the airport', 'post airport-gate mp 46 107 the airport garden']}

def nav(q):
    """The ways are the paving's bands (every second crossing of them) and the crossings of its streets; the towers' doors are where they live."""
    furnish(q); ground_.use(q); S = ground_.site(); R = random.Random(q.id); f = ground_.fine
    out = ['# Who lives and walks here (made by tools/planet/make_neo.py; docs/systems/hosting-a-sector.md "Its people").']; N = {}; J = {}
    def free(x, z, e=0.6): p = (x, z); return S.street(p) >= 0.9 and S.edge(p) >= 1.2 and not ground_.footprint(p, e) and not ground_.taken(p, e) and not ground_.a_pier(p, e)
    def node(n, x, y, z): out.append('node %s %.2f %.2f %.2f' % (n, x, y, z)); N[n] = (x, z)
    def link(a, b): out.append('link %s %s' % (a, b)); J.setdefault(a, set()).add(b); J.setdefault(b, set()).add(a)
    clear = lambda a, b, e=0.5: all(free(*lib.lerp2(a, b, t / 24), e) for t in range(25))
    X, Z = ground_.bands(); here = [(i, j) for i, x in enumerate(X) for j, z in enumerate(Z) if (i + j) % 2 == 0 and free(x, z)]
    for i, j in here: node('g%d_%d' % (i, j), X[i], 0.0, Z[j])
    for i, j in here:
        for b in ((i + 1, j + 1), (i + 1, j - 1), (i + 2, j), (i, j + 2)):
            if 'g%d_%d' % b in N and clear((X[i], Z[j]), N['g%d_%d' % b]): link('g%d_%d' % (i, j), 'g%d_%d' % b)
    grid = dict(N)
    def tie(n, most=2, reach=40.0):
        k = 0
        for a in sorted(grid, key=lambda g: math.dist(grid[g], N[n])):
            if math.dist(grid[a], N[n]) > reach or k == most: break
            if clear(grid[a], N[n], 0.25) or math.dist(grid[a], N[n]) < 1.0: link(n, a); k += 1
    for k, (c, d, half) in enumerate(ground_.crossings()):
        r = (-d[1], d[0])
        for s, n in ((1, 'a'), (-1, 'b')): node('c%d%s' % (k, n), c[0] + r[0] * s * (half + 1.6), 0.0, c[2] + r[1] * s * (half + 1.6))
        link('c%da' % k, 'c%db' % k); tie('c%da' % k); tie('c%db' % k)
    p = 0
    for name, (sx, sz), mirror, col, turns, foot in q.plots:
        K.begin(name); K.LOD = 0; K.SET = 's'; lib.DOORS.clear(); DESIGNS[name](); t = math.radians(90.0 * turns)
        def turn(v): v = (-v[0] if mirror else v[0], v[1], v[2]); return (math.cos(t) * v[0] + math.sin(t) * v[2], v[1], -math.sin(t) * v[0] + math.cos(t) * v[2])
        hz = neo.HALF.get(name, (0, 0))[1]
        for c, o, h in list(lib.DOORS) or ([((0, 0, s * (hz - 1.0)), (0, 0, s), 3.0) for s in (1, -1)] if hz else []):      # (no lobby: shops along both its long sides)
            c, o = turn(c), turn(o); x, z = sx + c[0], sz + c[2]; k = 3.0
            while (ground_.footprint((x + o[0] * k, z + o[2] * k), 0.5) or not free(x + o[0] * k, z + o[2] * k, 0.3)) and k < q.reach: k += 0.5
            node('d%d' % p, x + o[0] * 1.6, 0.03, z + o[2] * 1.6); node('e%d' % p, x + o[0] * k, 0.0, z + o[2] * k); link('d%d' % p, 'e%d' % p); tie('e%d' % p)
            out.append('spot porch%d %.2f 0.03 %.2f %.2f' % (p, x + o[0] * 0.9, z + o[2] * 0.9, math.atan2(o[0], -o[2]))); p += 1
    q.people(node, link, out)
    def pieces():
        seen = {}; size = {}
        for n in N:
            if n in seen: continue
            seen[n] = n; todo = [n]
            while todo:
                for b in J.get(todo.pop(), ()):
                    if b not in seen: seen[b] = n; todo.append(b)
        for g in seen.values(): size[g] = size.get(g, 0) + 1
        return seen, max(size, key=size.get)
    # What the bands leave apart (narrow places, round corners) is joined by the shortest way over the paving, looked for in steps of STEP metres.
    STEP = 1.5; known = {}; ways = 0; cell = lambda p: (round(p[0] / STEP), round(p[1] / STEP))
    def open_(c):
        if c not in known: known[c] = free(c[0] * STEP, c[1] * STEP, 0.55)
        return known[c]
    while True:
        seen, main = pieces(); at = {}
        for n in N:
            if not n.startswith('d'): at.setdefault(cell(N[n]), []).append(n)
        start = [c for c, v in at.items() if any(seen[n] == main for n in v)]; back = {c: None for c in start}; todo = list(start); hit = None; i = 0
        while i < len(todo) and hit is None:
            c = todo[i]; i += 1
            for d in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
                b = (c[0] + d[0], c[1] + d[1])
                if b in back: continue
                if b in at and any(seen[n] != main for n in at[b]): back[b] = c; hit = b; break
                if open_(b) and (not d[0] or not d[1] or (open_((c[0] + d[0], c[1])) and open_((c[0], c[1] + d[1])))): back[b] = c; todo.append(b)
        if hit is None: break
        path = [hit]
        while back[path[-1]] is not None: path.append(back[path[-1]])
        P = [(c[0] * STEP, c[1] * STEP) for c in path]; keep = [0]
        while keep[-1] < len(P) - 1:                      # (as few corners as it can do with)
            j = len(P) - 1
            while j > keep[-1] + 1 and not clear(P[keep[-1]], P[j], 0.45): j -= 1
            keep.append(j)
        a = next(n for n in at[hit] if seen[n] != main); z = next(n for n in at[path[-1]] if seen[n] == main); last = a
        for k in keep[1:-1]: n = 'j%d' % ways; ways += 1; node(n, P[k][0], 0.0, P[k][1]); link(last, n); last = n
        link(last, z)
    off = {n for n in N if seen[n] != main}
    out = [l for l in out if not (l.startswith(('node', 'link')) and set(l.split()[1:3]) & off) and not (l.startswith('spot porch') and 'd' + l.split()[1][5:] in off)]
    walk = [n for n in grid if n not in off]
    out += ['villagers %d' % q.villagers, 'nightlife %.2f' % q.night]
    spots = sorted(walk, key=lambda n: (-min(20.0, S.street(grid[n])), R.random())); taken = []
    def some(k, apart):
        got = []
        for n in spots:
            if len(got) == k: break
            if all(math.dist(grid[n], g) > apart for g in taken + got): got.append(grid[n])
        taken.extend(got); return got
    for x, z in some(max(4, q.villagers // 8), 26.0):
        for a in (0.3, 2.4, 4.5): out.append('spot group %.2f 0 %.2f %.2f' % (x + 0.65 * math.sin(a), z - 0.65 * math.cos(a), a + math.pi))
    T = [(p[1], neo.HALF[p[0]]) for p in q.towers]
    for x, z in some(6, 20.0):
        c = min(T, key=lambda t: math.dist(t[0], (x, z)))[0]; out.append('spot terrace %.2f 0 %.2f %.2f  %.2f 14 %.2f' % (x, z, math.atan2(c[0] - x, -(c[1] - z)), c[0], c[1]))
    for x, z in some(2, 30.0): out.append('spot dogwalk %.2f 0 %.2f 0' % (x, z))
    for x, z in some(1, 30.0): out.append('spot sweep %.2f 0 %.2f 0' % (x, z))
    out += POSTS.get(q.id, [])
    open(os.path.join(q.folder, q.id + '.nav'), 'w', newline='\n').write('\n'.join(out) + '\n')
    off = {n for n in off if n[0] != 'g'}
    print('nav        %d nodes, %d doors, %d corners put in; left out: %d (%s)' % (len(N) - len(off), p, ways, len(off), ' '.join(sorted(off)[:8])))


if __name__ == '__main__':
    a = sys.argv[1:]
    if a and a[0] == 'kit':
        for n in a[1:] or NEW: mk.make(n, DESIGNS[n], neo.KIT)
    elif a and a[0] in neo.QUARTERS:
        q = neo.QUARTERS[a[0]]; steps = {'streets': streets, 'package': package, 'ground': ground, 'nav': nav}
        for s in a[1:] or (['package', 'ground', 'package', 'nav', 'package'] if os.path.exists(os.path.join(q.folder, 'roads.ways')) else ['streets', 'package']): steps[s](q)
    else: sys.exit('make_neo.py kit [<design> ..] | %s [streets | package | ground | nav ..]' % ' | '.join(neo.QUARTERS))

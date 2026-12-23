# The island's bedrock (2026-12-23). Loaded by make_gannet.py after geology.py (split joints, dress_block, bake_shelter).
#
# One body of rock, not boulders: tilted beds run through the whole island (BEDS, DIP) and vertical joints cut them
# into columns (the cells of a jittered grid). Where the ground is steep, at the waterline and in the crags listed
# below, a column stands out of the ground up to the top of one of its beds. Neighbours end at different beds, so the
# slope breaks into ledges and faces. Every column goes down below the lowest ground under it: nothing can float.
#
# The ground is the game's own (ground.txt, 2 m a step): `build/tests/vibe_tests.exe "[.gannet_ground]"` writes it again
# after a change to gannet.places.
GROUND = [[int(v)/100 for v in l.split()] for l in (ROOT/'tools/gannet/ground.txt').read_text().splitlines() if l[0] != '#']

def ground(x,y):
    u = min(max((x+160)/2,0),len(GROUND[0])-1.001)
    v = min(max((y+150)/2,0),len(GROUND)-1.001)
    i,j = int(u),int(v)
    u -= i; v -= j
    a,b = GROUND[j],GROUND[j+1]
    return (a[i]*(1-u)+a[i+1]*u)*(1-v) + (b[i]*(1-u)+b[i+1]*u)*v

def gradient(x,y,d=2.5):
    return Vector((ground(x+d,y)-ground(x-d,y),ground(x,y+d)-ground(x,y-d)))/(2*d)

DIP = Vector((.17,-.12))
_r = random.Random(1412)
BEDS = [-40.0]
while BEDS[-1] < 90: BEDS.append(BEDS[-1]+_r.choice((.55,.9,1.3,1.8,2.6))*_r.uniform(.85,1.2))
LEDGES = [k for k in range(2,len(BEDS)) if k%4 == 1]          # the thick partings: whole stretches of a slope end at one of these
HARD = [_r.uniform(0,1) for _ in BEDS]          # how far each bed stands out of the face

# Crags and sea stacks: x, y, top, half length, half width, turn. They lift the columns inside them.
CRAGS = [
    (60,40,61,13,8,-24),(50,43,56,8,6,14),(72,44,54,10,8,30),(84,30,42,11,8,40),(90,14,36,9,9,10),(88,-6,32,10,8,12),
    (32,42,36,9,6,9),(12,52,30,9,7,24),(-6,40,22,8,6,18),
    (98,40,30,11,9,25),(106,18,28,12,9,70),(112,-8,19,12,9,60),(106,-26,17,12,9,20),(120,12,14,8,7,0),
    (60,80,28,15,9,14),(38,92,21,13,8,18),(14,86,22,12,8,12),(-14,84,19,12,8,10),(-46,80,16,10,8,36),
    (-52,52,14,9,7,20),(-70,68,15,7,6,32),(-85,79,8,6,5,20),(-94,82,4,4,3,12),(-60,90,8,7,5,15),
    (2,-16,22,9,6,22),(-14,-34,15,9,7,26),(-42,-52,12,11,7,29),(-56,-62,9,9,7,17),(-71,-78,6,8,6,21),
    (-22,-72,17,12,9,23),(6,-72,26,14,9,27),(28,-56,29,11,7,21),(40,-80,23,14,9,29),(30,-97,11,11,7,28),
    (64,-66,17,11,9,20),(74,-84,7,8,6,25),(-40,-90,8,9,6,26),(86,-46,17,11,8,30)]

def crag_top(x,y):
    best = -99.0
    for cx,cy,top,a,b,turn in CRAGS:
        dx,dy = x-cx,y-cy
        if abs(dx) > a+b or abs(dy) > a+b: continue
        t = math.radians(turn)
        p,q = (dx*cos(t)+dy*sin(t))/a,(dy*cos(t)-dx*sin(t))/b
        d = math.sqrt(p*p+q*q) + .22*noise.noise(Vector((x*.16,y*.16,cx)))
        if d >= 1: continue
        base = min(ground(cx,cy),top-3)
        best = max(best,base+(top-base)*(1-d**3.2))
    return best

def kept_clear(x,y,top,r):
    # The two stairs, the lighthouse, the quay with its channel, the residence's terrace.
    if -28 < x+r and x-r < 14.5 and abs(y) < 4.9+r: return True
    if -33.5 < x+r and x-r < -22.5 and 17 < y+r and y-r < 58: return True
    if math.hypot(x+28,y-65) < 7.5+r: return True
    if x-r < -24.5 and abs(y) < 32+r: return True
    if 13 < x+r and x-r < 67 and abs(y) < 25.6+r: return True
    return False

def columns():
    # The joints: a grid turned 22 degrees with the bedding, jittered; each cell is what lies nearest its seed.
    rng = random.Random(77)
    sx,sy = 4.3,3.1
    ca,sa = cos(math.radians(22)),sin(math.radians(22))
    n,m = 52,64
    seeds = {}
    for i in range(-n,n+1):
        for j in range(-m,m+1):
            p = Vector(((i+rng.uniform(-.36,.36)+.5*(j&1))*sx,(j+rng.uniform(-.34,.34))*sy))
            # (four in ten are left out: what stands round them takes their ground, so slabs of 8 m lie between columns of 3)
            if rng.random() < .24+.5*max(0,noise.noise(Vector((i*.23,j*.17,5)))+.25): continue
            seeds[i,j] = Vector((p.x*ca-p.y*sa+10,p.x*sa+p.y*ca))
    for (i,j),p in seeds.items():
        if not (-130 < p.x < 150 and -128 < p.y < 128): continue
        poly = [p+Vector(q) for q in ((-8,-7),(7,-8),(8,7),(-7,8))]
        for a in range(-4,5):
            for b in range(-4,5):
                q = seeds.get((i+a,j+b))
                if q is None or q is p: continue
                axis = q-p
                lim = axis.dot((p+q)/2)
                cut = []
                for k,e in enumerate(poly):
                    c = poly[k-1]
                    dc,de = c.dot(axis)-lim,e.dot(axis)-lim
                    if (dc < 0) != (de < 0): cut.append(c.lerp(e,dc/(dc-de)))
                    if de < 0: cut.append(e)
                poly = cut
                if len(poly) < 3: break
            if len(poly) < 3: break
        if len(poly) > 2: yield p,poly,rng.random(),rng.random()

def smooth(a,b,x):
    t = min(max((x-a)/(b-a),0),1)
    return t*t*(3-2*t)

def ring_of(poly,step):
    # Straight joints, with the corners knocked off.
    out = []
    for k,p in enumerate(poly):
        a,b = poly[k-1],poly[(k+1)%len(poly)]
        la,lb = (a-p).length,(b-p).length
        if min(la,lb) < .5: out.append(p); continue
        out.append(p.lerp(a,min(.3,.28/la)))
        out.append(p.lerp(b,min(.3,.28/lb)))
        if step and lb > step*1.4:
            c = int(lb/step)
            for i in range(1,c+1): out.append(p.lerp(b,i/(c+1)))
    return out

def column(p,poly,top,low,seed,wild):
    c = sum(poly,Vector((0,0)))/len(poly)
    R = max((q-c).length for q in poly)
    rng = random.Random(seed)
    outline = ring_of(poly,0 if far else 2.5)
    lift = DIP.dot(c)
    k1 = min(range(len(BEDS)),key=lambda k: abs(BEDS[k]+lift-top))
    levels = []                                   # (height at the middle, scale)
    k = k1
    z = BEDS[k]+lift
    crown = min(.42,.3*(z-low))
    levels.append((z-.03,1-.62/max(R,1.2)))
    levels.append((z-crown*.36,1-.25/max(R,1.2)))
    levels.append((z-crown,.985))
    if not far:
        while k > 0 and BEDS[k-1]+lift > low+.4:
            k -= 1
            zz = BEDS[k]+lift
            out = 1-.10*HARD[k]-.05*rng.random()
            nxt = 1-.10*HARD[k-1]-.05*rng.random()
            if zz < levels[-1][0]-.3:
                levels.append((zz+.05,out))
                levels.append((zz-.06,min(out,nxt)-.05))
                if HARD[k] > .55: levels.append((zz-.2,nxt))
            if len(levels) > 13: break
    levels.append((low,1.06))
    rows = []
    for z,s in reversed(levels):
        row = []
        for q in outline:
            d = q-c
            wear = noise.noise(Vector((q.x*.55,q.y*.55,z*.42)))
            fine = noise.noise(Vector((q.x*1.7,q.y*1.7,z*1.3+9)))
            w = s + (0 if far else .085*wear+.035*fine)
            e = c+d*w
            row.append(Vector((e.x,e.y,z+DIP.dot(d)*(1 if z > low else 0)+(.05*fine if z > low else 0))))
        rows.append(row)
    dress_block(rows,.05+.10*wild)
    return R,BEDS[k1]+lift

def block(x,y,z,size,seed,sink=.32):
    # A fallen block: a piece of one bed between four or five joints, lying as it fell.
    rng = random.Random(seed)
    n = rng.choice((5,6,6,7))
    a = [(k+rng.uniform(-.28,.28))*TAU/n for k in range(n)]
    ex = rng.uniform(.62,.95)
    outline = [Vector((cos(t)*size,sin(t)*size*ex)) for t in a]
    h = size*rng.uniform(.7,1.25)
    M = Matrix.Translation((x,y,z+h*(.5-sink))) @ Matrix.Rotation(rng.uniform(0,TAU),4,'Z') @ Matrix.Rotation(rng.uniform(-.5,.5),4,'X') @ Matrix.Rotation(rng.uniform(-.35,.35),4,'Y')
    XF.append(XF[-1] @ M)
    lean = Vector((rng.uniform(-.2,.2),rng.uniform(-.2,.2)))*size
    rows = []
    for u,s in ((0,.80),(.13,.97),(.82,1.0),(.95,.90),(1,.70)):
        rows.append([Vector((q.x*s*rng.uniform(.96,1.04)+lean.x*u,q.y*s*rng.uniform(.96,1.04)+lean.y*u,(u-.5)*h)) for q in outline])
    dress_block(rows,size*.05)
    XF.pop()

FEET = []         # where rock has broken off: the foot of a face, for the fallen blocks

def bedrock():
    global FEET
    feet = []
    count = 0
    for i,(p,poly,u,wild) in enumerate(columns()):
        g = ground(p.x,p.y)
        around = [ground(q.x,q.y) for q in poly]
        low = min(around+[g])
        crag = crag_top(p.x,p.y)
        if max(g,crag) < -7: continue
        slope = gradient(p.x,p.y)
        steep = slope.length
        n = noise.fractal(Vector((p.x/21,p.y/21,3)),1.0,2.0,3)
        rock = smooth(.60,.95,steep+.42*n)
        shore = smooth(-9,-3,g)*(1-smooth(1.0,4.5,g))
        rock = max(rock,shore*smooth(-.25,.25,n+.15))
        top = -99
        if rock > .30+.35*u: top = g+.15+(.5+1.9*wild)*rock+.35*steep*rock
        if crag > g+.6: top = max(top,crag+(wild-.5)*1.6)
        # A cliff and a ledge rather than a flight of steps: most columns of a steep slope go up to the next thick parting.
        if top > g and (steep > .75 or crag > g+.6) and u < .86:
            lift = DIP.dot(p)
            up = [BEDS[k]+lift for k in LEDGES if BEDS[k]+lift > max(g+.3,top-2.2)]
            if up and up[0]-g < 8: top = up[0]
        if top < -6.5: continue
        r = max((q-p).length for q in poly)
        if kept_clear(p.x,p.y,top,r*.96): continue
        # Open joints between the columns, a few of them wide.
        gap = .035 if u < .7 else .13
        poly = [q+(p-q).normalized()*gap for q in poly]
        with zone('rock%d%d'%(p.x > 20,p.y > 0)):
            R,top = column(p,poly,top,low-1.3,31*i+7,wild)
        count += 1
        if top > low+1.6 and steep > .1:
            feet.append((p-slope.normalized()*(r+.5),min(3,(top-low)*.4),i))
        if not far and top > g+.3:
            w = r*.60
            BOX((p.x-w,p.y-w,low-1),(p.x+w,p.y+w,top-.06))
    FEET = feet
    print(count,'columns')

def fallen(near_set):
    # Large blocks belong to the island's own mesh, the small ones to its near set.
    rng = random.Random(909+near_set)
    for p,reach,i in FEET:
        if near_set: k = rng.choice((0,2,3,5))
        else: k = 1 if rng.random() < .22 else 0
        for q in range(k):
            s = rng.uniform(.14,.55)**1.0 if near_set else rng.uniform(.7,1.7)
            d = gradient(p.x,p.y)
            away = -d.normalized()*abs(rng.gauss(0,1+reach)) if d.length > .01 else Vector((0,0))
            x,y = p.x+away.x+rng.uniform(-1.8,1.8),p.y+away.y+rng.uniform(-1.8,1.8)
            z = ground(x,y)
            if z < -4 or kept_clear(x,y,z+s,s*1.3): continue
            with zone(('scree' if near_set else 'block')+'%d%d'%(x > 20,y > 0)):
                block(x,y,z,s,i*17+q+(5000 if near_set else 0))
            if not near_set: BOX((x-s*.7,y-s*.6,z-.5),(x+s*.7,y+s*.6,z+s*.62))

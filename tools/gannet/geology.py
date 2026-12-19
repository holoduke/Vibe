# Cleaved coastal schist. Loaded by make_gannet.py in the beach kit's local frame.
from mathutils.bvhtree import BVHTree


def bake_shelter():
    # All outcrops in one tree so a neighbouring slab also shades a joint.
    # The world-space scan leaves UV free for occlusion and edge wear.
    groups = [v for name,v in G.items() if name.endswith('.schist')]
    points, normals, faces, index = [], [], [], {}
    for group in groups:
        indices = []
        for p,n,_ in group:
            i = index.setdefault(tuple(p),len(points))
            if i == len(points):
                points.append(p)
                normals.append(Vector())
            normals[i] += n
            indices.append(i)
        faces.extend(zip(indices[::3],indices[1::3],indices[2::3]))
    tree = BVHTree.FromPolygons(points,faces,all_triangles=True)
    # Evenly spaced directions on a sphere. Weight the outward hemisphere
    # by its projected area and fade occlusion to zero over four metres.
    rays = []
    for i in range(32):
        z = (i+.5)/16-1
        r = math.sqrt(1-z*z)
        t = i*pi*(3-math.sqrt(5))
        rays.append(Vector((r*cos(t),r*sin(t),z)))
    shelter = []
    for p,n in zip(points,normals):
        n.normalize()
        start = p + .025*n
        blocked = total = 0
        for d in rays:
            w = d.dot(n)
            if w <= 0: continue
            total += w
            dist = tree.ray_cast(start,d,4)[3]
            if dist is not None:
                blocked += w*(1-dist/4)
        shelter.append(blocked/max(total,.001))
    for group in groups:
        for i,(p,n,uv) in enumerate(group):
            group[i] = p,n,(shelter[index[tuple(p)]],uv[1])


# Work in a unit footprint until the last step. A through joint splits the
# whole outcrop, so its neighbouring faces fit even on a steeply tilted bed.
def split_joint(outline, axis, offset):
    halves = [[], []]
    a = outline[-1]
    da = a.dot(axis) - offset
    for b in outline:
        db = b.dot(axis) - offset
        if (da < 0) != (db < 0):
            p = a.lerp(b, da / (da - db))
            for half in halves:
                half.append(p)
        halves[int(db < 0)].append(b)
        a, da = b, db
    # Ignore a cut that would leave a needle at a corner.
    if any(len(half) < 4 or sum(p.cross(half[i-1]) for i,p in enumerate(half)) > -.78 for half in halves):
        return [outline]
    if any((p - half[i-1]).length < .11 for half in halves for i,p in enumerate(half)):
        return [outline]
    return halves


def footprint(rng, large, loose):
    # Four independently broken corners and an oblique back slope.
    cut = lambda: rng.uniform(.14, .74)
    q = [(-1+cut(),-1), (1-cut(),-.96), (1,-1+cut()), (.94,1-cut()),
         (1-cut(),1), (-1+cut(),.93), (-1,1-cut()), (-.98,-1+cut())]
    outline = [Vector((x+rng.uniform(-.09,.09),y+rng.uniform(-.09,.09))) for x,y in q]
    if loose or (not large and rng.random() < .64):
        return [outline]
    t = rng.uniform(-.52,.52) + rng.choice((0,pi/2))
    parts = split_joint(outline, Vector((cos(t),sin(t))), rng.uniform(-.42,.42))
    if large:
        # A cross joint dies against the first instead of running through it.
        wide = max(parts, key=lambda a: len(a))
        parts.remove(wide)
        t += rng.uniform(1.0,2.1)
        parts.extend(split_joint(wide, Vector((cos(t),sin(t))), rng.uniform(-.34,.34)))
    return parts


def worn_edges(outline, seed):
    # Chip the corners to unequal depths. Long faces can carry another joint
    # that opens partway into the bed without breaking off a whole slab.
    rng = random.Random(seed)
    points = []
    for i,p in enumerate(outline):
        a,b = outline[i-1], outline[(i+1)%len(outline)]
        worn = rng.uniform(.06,.27)
        points.append(p.lerp(a, min(.31,worn/(a-p).length)))
        points.append(p.lerp(b, min(.31,worn*rng.uniform(.55,1.35)/(b-p).length)))
        if (p-b).length > 1.24:
            t = rng.uniform(.32,.68)
            points.append(p.lerp(b,t-.09))
            points.append(p.lerp(b,t))
            points.append(p.lerp(b,t+.09))
    return points


def dress_block(rows, lift):
    # Area-independent shading. Average on eroded faces, retain the change
    # of plane at a fresh break. Share vertices across each quad's diagonal.
    n = len(rows[0])
    verts = [p for row in rows for p in row]
    faces = []
    for j in range(len(rows)-1):
        for i in range(n):
            a, b = j*n+i, j*n+(i+1)%n
            if (verts[a]-verts[b+n]).length_squared < (verts[b]-verts[a+n]).length_squared:
                faces.extend(((a,b,b+n), (a,b+n,a+n)))
            else:
                faces.extend(((a,b,a+n), (b,b+n,a+n)))
    for row, start, step in ((rows[0],0,-1), (rows[-1],len(verts)-n,1)):
        centre = sum(row, Vector()) / n
        if step == 1:
            centre.z += lift
        k = len(verts)
        verts.append(centre)
        for i in range(n):
            faces.append((k,start+i,start+(i+step)%n))
    sums = [Vector() for p in verts]
    normals = []
    for ids in faces:
        a,b,c = (verts[i] for i in ids)
        fn = (b-a).cross(c-a).normalized()
        normals.append(fn)
        for i in ids:
            sums[i] += fn
    for v in sums:
        v.normalize()
    # A vertex standing proud of its neighbours catches the light on a
    # weathered edge. Give a recessed one a negative curvature instead.
    curvature = [0.0]*len(verts)
    count = [0]*len(verts)
    for ids in faces:
        for j,i in enumerate(ids):
            curvature[i] += sums[i].dot((verts[i]-verts[ids[j-1]]).normalized())
            count[i] += 1
    uv = [(0,curvature[i]/count[i]-.16) for i in range(len(verts))]
    for ids,fn in zip(faces,normals):
        ns = [fn.lerp(sums[i], .35 + .52*max(0,fn.dot(sums[i]))**2) for i in ids]
        tri('schist', *(verts[i] for i in ids), ns, [uv[i] for i in ids])


def crag(x,y,base,top,rx,ry,angle,seed,large=True,collide=True):
    # The stair and the perimeter of the residence must be clear in both streams.
    if large or top > 0:
        a = math.radians(angle)
        dx = rx*abs(cos(a)) + ry*abs(sin(a))
        dy = ry*abs(cos(a)) + rx*abs(sin(a))
        if x+dx*1.3 > -26 and x-dx*1.3 < 14 and abs(y) < 5+dy*1.25: return
        if top+rx*.48 > 21.7 and x+dx*1.25 > 14 and x-dx*1.25 < 66 and abs(y) < 25+dy*1.23: return
    rng = random.Random(seed)
    lean = rng.uniform(-.24,.17)
    slope = rng.uniform(.26,.68)
    cross = rng.uniform(-.19,.19)
    h = top-base
    loose = not large and max(rx,ry) < 5.7
    span = min(rx,ry,h)
    parts = footprint(rng,large,loose)
    with at(x,y,base,angle):
        for piece,outline in enumerate(parts):
            # Rain and frost have opened the joints at the crown. The foot
            # flares back into the hillside. Erode some beds into deep lips.
            centre = sum(outline, Vector((0,0))) / len(outline)
            rise = 1 if piece == 0 else rng.uniform(.81,1.02)
            shoulder = rng.uniform(.69,.85)
            lip = rng.uniform(.36,.60)
            taper = rng.uniform(.68,.92)
            phase = rng.uniform(0,6)
            # Tilt individual loose rocks away from the bed they broke off.
            dip = slope if not loose else rng.uniform(-.7,.76)
            crown = rng.uniform(.33,.63)
            profile = [(0,1.08),(lip,1.00),(shoulder,taper),(.96,crown)]
            if large and not far:
                profile = [(0,1.04),(.24,1.09),(lip-.045,.99),(lip,.84),
                           (lip+.035,.97),(shoulder,taper),(.90,.85*taper),(.98,crown*.92)]
            elif far:
                profile = [(0,1.09),(shoulder,taper),(.98,crown)]
            if not far and not loose:
                outline = worn_edges(outline,seed*13+piece)
            # Keep the weathering field tied to the stone, not to the
            # number of rings in the loaded level of detail.
            rows = []
            for u,scale in profile:
                row = []
                for p in outline:
                    d = p-centre
                    side = sin(3.2*p.x-1.6*p.y+phase)
                    wear = noise.fractal(Vector((p.x*1.6+seed,p.y*1.6,u*3)),1.0,2.1,3)
                    notch = max(0,cos(p.x*7.6+p.y*5.2+phase+.53*u))**8
                    w = scale + .18*wear + .084*side - .13*notch + .045*sin(6*u+phase+p.y*5)
                    q = centre*(1-.12*u) + d*w
                    dx = q.x+lean*(u-.5)
                    dy = q.y+cross*(u-.5)
                    z = u*h*rise + dip*dx*min(rx,h)*.83 + cross*dy*min(ry,h)
                    z += span*(.135*wear + .074*side + .045*sin(p.x*5+phase+u*3))
                    z -= span*.12*u**4*d.length_squared
                    row.append(Vector((rx*dx,ry*dy,z)))
                # Roll exposed points back into the crown. Leave recessed
                # joints sharp and preserve the low ledges under the lip.
                if u >= shoulder:
                    n = len(row)
                    row = [p*.72 + .14*(row[i-1]+row[(i+1)%n]) for i,p in enumerate(row)]
                rows.append(row)
            dress_block(rows,span*.095)
        if collide and not far:
            # Solid interior columns, beneath the sloping cap. The terrain
            # carries the inland parts of the formation.
            count = 3 if large else 1
            for i in range(count):
                u=(i+.5)/count*2-1
                cx=u*rx*.74
                ztop=h*(.96-.08*abs(u))+slope*cx*.83
                BOX((cx-rx*.63/count,-ry*.54,0),(cx+rx*.63/count,ry*.54,ztop))

# Read by make_mall.py. All distances on the public roads come from the road bake.
# Sign faces use the road kit's lettering and arrows. In the sign frame +x is the
# driver's right, +z is up and +depth points back towards approaching traffic.
def write_court_paint(section):
    paint_write(os.path.join(OUT, 'mall.paint'), 5211,
                "Kestrel Court, both gates and the highway interchange. Written by tools/mall/make_mall.py.",
                section=section)


def read_sign_kit():
    parts = {}
    with open(os.path.join(ROOT, 'levels', 'city', 'signs', 'kit.mesh')) as f:
        for line in f:
            if not line.startswith('mesh '): continue
            _, name, n = line.split()
            parts[name] = [tuple(map(float, next(f).split()[:2])) for _ in range(3 * int(n))]
    return parts


class RoadBoard:
    def __init__(self, base, direction, kit):
        self.base = Vector(base)
        tx, tz = direction
        self.x = Vector((-tz, -tx, 0))
        self.face = Vector((-tx, tz, 0))
        self.kit = kit

    def point(self, x, z, depth=0):
        return self.base + self.x * x + UP * z + self.face * depth

    def member(self, mat, x, z, depth, width, height, thickness):
        c = self.point(x, z, depth)
        obox(mat, c, self.x.xy, width / 2, thickness / 2, c.z - height / 2, c.z + height / 2)
        a = self.x * (width / 2)
        b = self.face * (thickness / 2)
        d = c - UP * (height / 2)
        face_to(mat, d-a-b, d+a-b, d+a+b, d-a+b, -UP)

    def symbol(self, name, x, z, size, angle=0, mat='ix_white'):
        co, si = size * math.cos(angle), size * math.sin(angle)
        ps = [self.point(x + co*u - si*v, z + si*u + co*v, .022) for u, v in self.kit[name]]
        for k in range(0, len(ps), 3):
            a, b, c = ps[k:k+3]
            if (b-a).cross(c-a).dot(self.face) < 0: b, c = c, b
            tri(mat, a, b, c)

    def label(self, body, x, z, size, width, mat='ix_white'):
        advances = [max(u for u, _ in self.kit['a.' + str(ord(ch))]) for ch in body]
        h = min(size, width / sum(advances))
        x -= .5 * sum(advances) * h
        for ch, step in zip(body, advances):
            if ch != ' ': self.symbol('c.' + str(ord(ch)), x, z - h/2, h, mat=mat)
            x += step * h

    def panel(self, mat, x, z, width, height, trim=.055):
        # Folded metal back, pressed rails and the white keyline on the face.
        self.member('metal_d', x, z, -.055, width, height, .10)
        for side in (-1, 1):
            self.member('steel', x, z + side * height * .32, -.13, width - .14, .065, .065)
        for border, colour, d in ((0, 'ix_white', 0), (trim, mat, .011)):
            a, b = width/2 - border, height/2 - border
            r = min(.14 - border, b/2)
            perimeter = []
            for i, (sx, sz) in enumerate(((1,1), (-1,1), (-1,-1), (1,-1))):
                for k in range(4):
                    angle = (i + k / 3) * math.pi/2
                    perimeter.append(self.point(x + sx*(a-r) + r*math.cos(angle),
                                                z + sz*(b-r) + r*math.sin(angle), d))
            for i, p in enumerate(perimeter):
                tri(colour, self.point(x, z, d), perimeter[i-1], p)

    def downlight(self, x, z, depth):
        self.member('metal_d', x, z, depth, 1.10, .15, .41)
        self.member('lamp', x, z-.085, depth, .95, .035, .31)
        light_out(*self.point(x, z-.25, depth))

    def support(self, x, top, radius):
        # Always seat the footing on the verge, even where a bank drops away.
        foot = self.point(x, 0, -.54)
        wx, wz = Wd(foot.x, foot.y)
        bottom = gh(wx, wz) - self.base.z
        P = lambda z: self.point(x, z, -.54)
        r = radius * 1.55
        cyl('conc', P(bottom-.55), P(bottom+.42), r, 10)
        cyl('steel', P(bottom+.42), P(top), radius, 10, True, radius*.76)
        for h in (.46, .71, 1.24):
            cyl('metal_d', P(bottom+h), P(bottom+h+.09), radius*1.14, 10)
        for h in (.80, 1.05):
            cyl('ix_amber', P(bottom+h), P(bottom+h+.12), radius*1.02, 10)
        collide(P(bottom-.40) - Vector((r,r,0)), P(bottom+.42) + Vector((r,r,0)))
        collide(P(bottom+.42) - Vector((radius,radius,0)), P(top) + Vector((radius,radius,0)))


def highway_gantry(road, station, way, ramp, through, branch, kit):
    (x, z), (tx, tz) = road.at(station)
    board = RoadBoard(S(x, z), (way*tx, way*tz), kit)
    # Outboard of the slip lane, wall and footway. No post in the median.
    mast = 11.45
    board.support(mast, 8.18, .24)
    P = board.point
    for height in (6.28, 7.65):
        board.member('steel', 5.57, height, -.54, 12.22, .17, .37)
    for k in range(10):
        a = -.41 + k*1.185
        low, high = (6.29, 7.65) if k % 2 == 0 else (7.65, 6.29)
        cyl('steel', P(a,low,-.54), P(a+1.185,high,-.54), .076, 6, False)
    cyl('steel', P(mast,4.55,-.54), P(9.1,6.29,-.54), .12, 8)
    for cx, names, exiting in ((1.65, through, False), (6.38, branch, True)):
        for side in (-1, 1):
            board.member('metal_d', cx + side*1.36, 7.02, -.25, .085, 1.86, .23)
        board.panel('ix_green' if exiting else 'ix_blue', cx, 7.04, 4.60, 2.26)
        board.label(names[0], cx, 7.74, .465, 4.04)
        board.label(names[1], cx, 7.17, .37, 4.04)
        board.symbol('p.arrow', cx, 6.48, .82, -math.pi/4 if exiting else 0)
        board.downlight(cx, 6.12, -.54)
        if exiting:
            board.panel('ix_amber', cx + 1.22, 8.47, 2.14, .62, .035)
            board.label('EXIT', cx + 1.22, 8.47, .39, 1.8, 'ix_ink')
    # Short boxes follow the cantilever. Keep the full clearance under the two boards.
    for i in range(12):
        a, b = P(i-.58, 5.91, -.29), P(i+.42, 8.17, -.29)
        collide((min(a.x,b.x)-.40, min(a.y,b.y)-.40, a.z), (max(a.x,b.x)+.40, max(a.y,b.y)+.40, b.z))

    # Follow the ramp itself once it peels away from the highway. Its points may
    # run against traffic, so orient its tangent from the approach heading.
    def exit_lane(ahead):
        target, _ = road.at(station + ahead*way, way*5.80)
        s, _ = ramp.project(*target)
        c, (ux, uz) = ppt(ramp, s, 0)
        sense = way if tx*ux + tz*uz > 0 else -way
        return c, yaw_of(sense*ux, sense*uz)

    for ahead in (-7.0, 22.0):
        c, (ux, uz) = ppt(road, station + ahead*way, way*1.90)
        p_arrow(c, yaw_of(way*ux, way*uz), 'ahead', 4.85, 'white', wear=.20)
        c, yaw = exit_lane(ahead)
        p_arrow(c, yaw + .31, 'ahead', 4.85, 'white', wear=.20)
    c, yaw = exit_lane(15.0)
    p_text(c, yaw, 1.10, 'white', 'EXIT', wear=.22)

def court_crossing(hw, kit):
    middle, _ = hw.project(*Road('mall/main').at(0)[0])
    # Clip each diagonal to the yellow box. Project its ends on the graded highway
    # so the crossing follows the surface even at its uphill edge.
    def surface(u, v):
        return ppt(hw, middle+v, u)[0]

    half = 4.95
    for side in (-1, 1):
        a = side * half
        p_line(surface(a,-half), surface(a,half), .16, 'yellow', wear=.24)
        p_line(surface(-half,a), surface(half,a), .16, 'yellow', wear=.24)
        for k in range(-3,4):
            d = k * 2.475
            x0, x1 = max(-half, d-half), min(half, d+half)
            p_line(surface(x0, side*(x0-d)), surface(x1, side*(x1-d)), .125, 'yellow', wear=.25)

    for way in (-1,1):
        # Angle the boards towards the approaching lane on the near corner.
        # Across the junction both sets of signal heads occlude the street names.
        (x,z), (tx,tz) = hw.at(middle - way*10.4, way*11.85)
        co, si = math.cos(.31)*way, math.sin(.31)*way
        b = RoadBoard(S(x,z), (tx*co-tz*si,tz*co+tx*si), kit)
        b.support(0, 9.40, .16)
        cyl('steel', b.point(0,9.3,-.54), b.point(-4.2,9.55,-.54), .074, 8)
        cyl('steel', b.point(0,8.5,-.54), b.point(-1.8,9.4,-.54), .043, 6)
        b.downlight(-4.1, 9.51, -.54)
        for n, (place, turn) in enumerate((('Kestrel Court',way), ('Works Depot',-way))):
            h = 4.88 - n*.91
            b.member('metal_d', 0, h, -.27, .16, .40, .40)
            b.panel('ix_green', 0, h, 4.90, .86, .04)
            b.symbol('p.arrow', turn*1.99, h, .60, -turn*math.pi/2)
            b.label(place, -turn*.36, h, .40, 3.60)

        # The stop lines and three crossing stripes already belong to mall_roads.
        # Mark both highway approaches ahead of them, leaving all turns available.
        c, (ux, uz) = ppt(hw, middle-way*34, way*2.15)
        p_text(c, yaw_of(way*ux, way*uz), 1.24, 'white', 'SLOW', wear=.26)
        for dist in (42, 44, 46):
            s = middle - way*dist
            p_line(ppt(hw,s,way*.50)[0], ppt(hw,s,way*3.90)[0], .22, 'white', wear=.28)
        # Lead the outer edge round the two radius corners on each side.
        for verge, width, radius in ((1,5.5,8),(-1,3,4)):
            arc = []
            for i in range(10):
                a = math.pi*i/18
                u = verge*(4.95 + radius*(1-math.cos(a)))
                v = way*(width-.40 + radius*(1-math.sin(a)))
                arc.append(surface(u,v))
            p_polyline(arc,.14,'white',dash=(1.15,.85),wear=.23)


def make_junction(kit):
    coast, south = Road('course'), Road('south')
    airfield = ('Airfield', 'Launch Site')
    coast_road = ('Coast Road', 'Mine')
    city = ('Shoreside', 'Vibe Tower')
    # Chainage from each slip lane's opening. R3 runs against its stored points.
    for road, arm, way, inset, straight, branch in (
        (coast, 'r1', -1, 90, airfield, city),
        (coast, 'r3',  1, 94, coast_road, city),
        (south, 'r2', -1, 45, coast_road, airfield)):
        ramp = Road('interchange/' + arm)
        origin, _ = road.project(*ramp.p[-1 if arm == 'r3' else 0])
        highway_gantry(road, origin + way*inset, way, ramp, straight, branch, kit)
    court_crossing(south, kit)


def write_junction():
    kit = read_sign_kit()
    with part('ix'):
        make_junction(kit)
        heights_read()
        clear_build()
        make_junction(kit)
    if _WANT: raise RuntimeError('Missing junction ground samples')
    tris = write_mesh('junction.mesh', lambda g: g.startswith('ix.'))
    with open(os.path.join(OUT, 'junction.col'), 'w', newline='\n') as f:
        for lo, hi in COL:
            f.write('box %.3f %.3f %.3f %.3f %.3f %.3f\n' % (lo[0],lo[2],-hi[1],hi[0],hi[2],-lo[1]))
        for p in L: f.write('light %.3f %.3f %.3f\n' % gp(p))
    write_court_paint('junction')
    print('JUNCTION %d triangles, %d solids, %d lamps' % (tris, len(COL), len(L)))

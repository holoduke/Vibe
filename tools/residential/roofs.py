"""What stands on Shoreside's roofs and along its streets close up. Executed by make_shoreside.py, in its frame."""


def on_slope(p, u, v, n):
    """A small frame on a roof plane: p a point of it, u along the eaves, v up the slope, n off it."""
    p, u, v, n = Vector(p), Vector(u).normalized(), Vector(v).normalized(), Vector(n).normalized()
    return lambda a, b, c=0.0: p + u*a + v*b + n*c


def slab_on(F, g, a0, b0, a1, b1, c0, c1):
    hexa(g, F(a0, b0, c0), F(a1, b0, c0)-F(a0, b0, c0), F(a0, b1, c0)-F(a0, b0, c0), F(a0, b0, c1)-F(a0, b0, c0))


def roof_window(F, w=.78, h=1.18):
    # A pivot window with its flashing: apron below, stepped lead at the sides.
    slab_on(F, 'metal_d', -w/2-.11, -.13, w/2+.11, h+.12, .0, .025)
    for a0, b0, a1, b1 in ((-w/2-.05, -.05, w/2+.05, .03), (-w/2-.05, h-.03, w/2+.05, h+.05), (-w/2-.05, 0, -w/2+.03, h), (w/2-.03, 0, w/2+.05, h)):
        slab_on(F, 'frame_d', a0, b0, a1, b1, .02, .085)
    slab_on(F, 'glass', -w/2+.03, .03, w/2-.03, h-.03, .045, .062)


def solar(F, cols, rows, w=1.02, h=1.68):
    # Panels on two rails, each with its frame, its cells and busbars.
    for j in range(rows):
        for b in (.38, 1.28):
            slab_on(F, 'chrome', -cols*w/2-.06, j*(h+.02)+b, cols*w/2+.06, j*(h+.02)+b+.04, .02, .075)
        for i in range(cols):
            a, b = (i-cols/2)*w+.01, j*(h+.02)
            slab_on(F, 'frame_d', a, b, a+w-.02, b+h, .075, .108)
            opoly('solar', [F(a+.02, b+.02, .1095), F(a+w-.04, b+.02, .1095), F(a+w-.04, b+h-.02, .1095), F(a+.02, b+h-.02, .1095)], F(0, 0, 1)-F(0, 0, 0))
            for k in range(1, 6):
                x = a+.02+(w-.06)*k/6
                opoly('solar_line', [F(x-.004, b+.02, .1105), F(x+.004, b+.02, .1105), F(x+.004, b+h-.02, .1105), F(x-.004, b+h-.02, .1105)], F(0, 0, 1)-F(0, 0, 0))
            for k in range(1, 10):
                y = b+.02+(h-.04)*k/10
                opoly('solar_line', [F(a+.02, y-.003, .1105), F(a+w-.04, y-.003, .1105), F(a+w-.04, y+.003, .1105), F(a+.02, y+.003, .1105)], F(0, 0, 1)-F(0, 0, 0))


def ridge_tiles(p, q, r=.115):
    # Half-round tiles bedded end to end, each lapping the next.
    p, q = Vector(p), Vector(q)
    d = q-p
    n = max(1, round(d.length/.42))
    t = d.normalized()
    side = t.cross(UP).normalized()
    up = side.cross(t).normalized()
    if up.z < 0: up = -up
    for i in range(n):
        a, b = p+d*i/n, p+d*(i+1)/n+t*.03
        for k in range(6):
            u, v = math.pi*k/6, math.pi*(k+1)/6
            f = lambda o, w, rr: o+side*(math.cos(w)*rr)+up*(math.sin(w)*rr-.045)
            m0, m1 = f(Vector((0, 0, 0)), u, 1.0), f(Vector((0, 0, 0)), v, 1.0)
            opoly('roof', [f(a, u, r), f(a, v, r), f(b, v, r*.93), f(b, u, r*.93)], m0+m1)
        for k in range(6):
            u, v = math.pi*k/6, math.pi*(k+1)/6
            tri('ridge', a-up*.03, a+side*(math.cos(v)*r)+up*(math.sin(v)*r-.045), a+side*(math.cos(u)*r)+up*(math.sin(u)*r-.045))


def dish(x, y, z, face):
    # A satellite dish on its bracket, tipped to the southern sky.
    c = Vector((x, y, z))
    d = Vector((face*.45, -.75, .48)).normalized()
    u = d.cross(UP).normalized(); v = u.cross(d)
    cyl('metal_d', c-Vector((0, 0, .45)), c, .022, 7)
    for j in range(3):
        for i in range(14):
            q = []
            for jj, ii in ((j, i), (j, i+1), (j+1, i+1), (j+1, i)):
                r = .31*jj/3
                w = TAU*ii/14
                q.append(c+d*(.08+.62*r*r)+u*(math.cos(w)*r)+v*(math.sin(w)*r*1.07))
            quad2('conc', *q) if j else (tri('conc', q[0], q[2], q[3]), tri('conc', q[0], q[3], q[2]))
    cyl('metal_d', c+d*.1-v*.3, c+d*.42-v*.05, .009, 6)
    cyl('frame_d', c+d*.37-v*.07, c+d*.47-v*.03, .028, 8)


def pitched_details(x0, y0, x1, y1, yc, zl, zr, tp, o):
    """On a gable's two planes, ridge along x: vents, windows, a run of panels, by the size of the roof."""
    L, D = x1-x0, (y1-y0)/2
    run = math.hypot(D, D*tp)
    c, s = D/run, D*tp/run
    with detail(0):
        ridge_tiles((x0-o, yc, zr+.01), (x1+o, yc, zr+.01))
        with part('p'):
            for side in (-1, 1):
                ye = y0 if side < 0 else y1
                F = on_slope((0.5*(x0+x1), ye, zr-D*tp), (1, 0, 0), (0, -side*c, s), (0, side*s, c))
                # snow guard along the eaves, brackets and two bars
                for h in (.07, .14): 
                    cyl('metal_d', F(-L/2+.2, .32, h), F(L/2-.2, .32, h), .012, 5)
                for i in range(max(2, round(L/1.1))+1):
                    a = -L/2+.25+(L-.5)*i/max(2, round(L/1.1))
                    slab_on(F, 'metal_d', a-.012, .24, a+.012, .36, 0, .16)
                if L > 6.5 and run > 3.6:
                    if side > 0:
                        for a in (-L*.27, L*.05):
                            G_ = on_slope(F(a, run*.42), (1, 0, 0), (0, -side*c, s), (0, side*s, c))
                            roof_window(G_)
                    else:
                        cols = min(5, int((L-2.2)/1.02))
                        if cols >= 3:
                            solar(on_slope(F(L*.08, run*.30), (1, 0, 0), (0, -side*c, s), (0, side*s, c)), cols, 1)
                for a, r, h in ((L*.36, .055, .42), (-L*.38, .04, .3)):
                    q = F(a, run*.70)
                    slab_on(on_slope(q, (1, 0, 0), (0, -side*c, s), (0, side*s, c)), 'metal_d', -.17, -.2, .17, .16, 0, .02)
                    cyl('gutter', q-UP*.05, q+UP*h, r, 9)
                    cyl('gutter', q+UP*(h+.03), q+UP*(h+.07), r*1.5, 9)
            if L > 6.5: dish(x1-.6, yc-.12, zr+.62, 1)


def flat_details(x0, y0, x1, y1, z, big):
    """On a flat roof: gravel inside an upstand, walkway slabs, vents, cooling units, panels on frames."""
    with detail(0):
        e = .26
        for (a, b, c, d) in ((x0, y0, x1, y0+e), (x0, y1-e, x1, y1), (x0, y0+e, x0+e, y1-e), (x1-e, y0+e, x1, y1-e)):
            box('conc', (a, b, z-.02), (c, d, z+(.34 if big else .14)))
            box('metal_d', (a-.03, b-.03, z+(.34 if big else .14)), (c+.03, d+.03, z+(.38 if big else .17)))
        with part('p'):
            for i in range(int((y1-y0-2)/.62)):
                box('conc_p', (x0+1.0, y0+1+i*.62, z+.0), (x0+1.58, y0+1.58+i*.62, z+.045))
            for i in range(int((x1-x0-3.4)/.62)):
                box('conc_p', (x0+1.62+i*.62, y0+1.0, z+.0), (x0+2.2+i*.62, y0+1.58, z+.045))
            for i, (u, v) in enumerate(((.42, .30), (.62, .82), (.88, .55), (.30, .62))):
                x, y = x0+(x1-x0)*u, y0+(y1-y0)*v
                box('metal_d', (x-.2, y-.2, z), (x+.2, y+.2, z+.10))
                cyl('gutter', (x, y, z+.1), (x, y, z+.52+.08*(i%2)), .07, 10)
                cyl('gutter', (x, y, z+.57+.08*(i%2)), (x, y, z+.63+.08*(i%2)), .12, 10)
            if not big: 
                F = on_slope((0.5*(x0+x1)+.6, y0+2.4, z+.16), (1, 0, 0), (0, .966, .259), (0, -.259, .966))
                solar(F, 4, 1)
                for a in (-1.9, 0, 1.9): box('metal_d', (0.5*(x0+x1)+.6+a-.02, y0+3.5, z), (0.5*(x0+x1)+.6+a+.02, y0+3.56, z+.52))
                return
            # The stair's head house, with a door and a lamp.
            xm = .5*(x0+x1)
            box('render', (xm-1.5, y0+5.6, z), (xm+1.5, y0+9.2, z+2.35)); box('roof_gravel', (xm-1.62, y0+5.48, z+2.35), (xm+1.62, y0+9.32, z+2.47)); box('metal_d', (xm-1.66, y0+5.44, z+2.33), (xm+1.66, y0+9.36, z+2.42))
            box('frame_d', (xm-.52, y0+5.55, z), (xm+.52, y0+5.6, z+2.1)); box('gdoor', (xm-.45, y0+5.53, z+.03), (xm+.45, y0+5.56, z+2.04)); box('chrome', (xm+.33, y0+5.49, z+1.0), (xm+.37, y0+5.53, z+1.16))
            # Two cooling units on sleepers, a duct between them.
            for y in (y0+7.0, y0+9.4):
                for b in (-.5, .45): box('wood_d', (x1-3.0, y+b, z), (x1-1.4, y+b+.08, z+.12))
                box('conc', (x1-2.9, y-.55, z+.12), (x1-1.5, y+.55, z+1.05))
                for k in range(9): box('frame_d', (x1-2.915, y-.48, z+.22+.085*k), (x1-2.9, y+.48, z+.262+.085*k))
                cyl('frame_d', (x1-2.2, y, z+1.05), (x1-2.2, y, z+1.09), .42, 22)
                cyl('metal_d', (x1-2.2, y, z+1.09), (x1-2.2, y, z+1.105), .12, 14)
                for k in range(8):
                    w = TAU*k/8
                    box('metal_d', (x1-2.2-.006+.27*math.cos(w)-.02, y+.27*math.sin(w)-.02, z+1.09), (x1-2.2+.27*math.cos(w)+.02, y+.27*math.sin(w)+.02, z+1.103))
            cyl('chrome', (x1-2.2, y0+7.55, z+.6), (x1-2.2, y0+8.85, z+.6), .13, 14)
            # Three rows of panels on tilted frames, looking south.
            for r in range(3):
                y = y0+5.2+r*2.7
                F = on_slope((x0+4.4, y, z+.20), (1, 0, 0), (0, .93, .37), (0, -.37, .93))
                solar(F, 3, 1)
                for a in (-1.4, 0, 1.4):
                    box('metal_d', (x0+4.4+a-.02, y+1.5, z), (x0+4.4+a+.02, y+1.55, z+.80)); box('conc_p', (x0+4.4+a-.2, y-.05, z), (x0+4.4+a+.2, y+1.6, z+.06))
            # An aerial mast with its guys.
            cyl('metal_d', (x0+2.2, y1-1.8, z), (x0+2.2, y1-1.8, z+3.6), .03, 8)
            for k in range(6): cyl('chrome', (x0+1.75, y1-1.8-.0, z+2.5+.17*k), (x0+2.65, y1-1.8, z+2.5+.17*k), .007, 5)
            for k in range(3):
                w = TAU*k/3
                cyl('metal_d', (x0+2.2, y1-1.8, z+2.3), (x0+2.2+1.1*math.cos(w), y1-1.8+1.1*math.sin(w), z), .005, 4)


# ------------------------------------------------------------------------------------------ the street close up
def ground_text(words, m, x, y, z, w, h, turn=0):
    """Flat lettering painted on the road, read from the south when turn = 0."""
    font = bpy.data.curves.new('paint', 'FONT'); font.body = words; font.resolution_u = 3
    obj = bpy.data.objects.new('paint', font); bpy.context.scene.collection.objects.link(obj)
    me = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get())); me.calc_loop_triangles()
    lo = [min(v.co[k] for v in me.vertices) for k in (0, 1)]; hi = [max(v.co[k] for v in me.vertices) for k in (0, 1)]
    k = (w/(hi[0]-lo[0]), h/(hi[1]-lo[1]))
    with at(x, y, turn):
        for t in me.loop_triangles:
            opoly(m, [((me.vertices[i].co.x-.5*(lo[0]+hi[0]))*k[0], (me.vertices[i].co.y-.5*(lo[1]+hi[1]))*k[1], z) for i in t.vertices], (0, 0, 1))
    bpy.data.objects.remove(obj, do_unlink=True); bpy.data.meshes.remove(me); bpy.data.curves.remove(font)


def arrow(x, y, turn):
    with at(x, y, turn):
        z = ZA+.006
        opoly('line', [(-.07, -1.1, z), (.07, -1.1, z), (.07, .35, z), (-.07, .35, z)], UP)
        opoly('line', [(-.30, .35, z), (.30, .35, z), (0, 1.15, z)], UP)


def manhole(x, y, z):
    # A cast cover in its frame, with a raised chequer and two keyways.
    cyl('frame_d', (x, y, z-.03), (x, y, z+.004), .36, 24)
    cyl('metal_d', (x, y, z+.0), (x, y, z+.007), .31, 24)
    for i in range(-3, 4):
        for j in range(-3, 4):
            if i*i+j*j < 11 and (i+j) % 2 == 0:
                box('metal_d', (x+i*.08-.028, y+j*.08-.012, z+.007), (x+i*.08+.028, y+j*.08+.012, z+.012))
    for s in (-1, 1): box('black', (x+s*.23-.03, y-.012, z+.0072), (x+s*.23+.03, y+.012, z+.0085))


def wheel_stop(x, y):
    # Across the head of a bay: a low rubber block with yellow bands, bolted down.
    hexa('black', (x-.075, y-.85, ZA), (.15, 0, 0), (0, 1.7, 0), (0, 0, .055))
    prof = [(-.075, .055), (-.04, .10), (.04, .10), (.075, .055)]
    for a, b in zip(prof[:-1], prof[1:]):
        for k in range(8):
            u, v = y-.85+1.7*k/8, y-.85+1.7*(k+1)/8
            opoly('citrus' if k in (1, 3, 4, 6) and False else ('lemon' if k % 3 == 1 else 'black'), [(x+a[0], u, ZA+a[1]), (x+b[0], u, ZA+b[1]), (x+b[0], v, ZA+b[1]), (x+a[0], v, ZA+a[1])], (a[0]+b[0], 0, .1))
    for s in (-1, 1): opoly('black', [(x+p, y+s*.85, ZA+q) for p, q in prof], (0, s, 0))


def charger(x, y, turn):
    # A charging post for two bays: screen, holsters and hanging leads.
    with at(x, y, turn):
        box('conc', (-.26, -.2, ZP-.1), (.26, .2, ZP+.09))
        box('trim', (-.19, -.12, ZP+.09), (.19, .12, ZP+1.55)); box('frame_d', (-.195, -.125, ZP+1.55), (.195, .125, ZP+1.62)); box('sea_green', (-.194, -.124, ZP+1.40), (.194, .124, ZP+1.47))
        box('screen', (-.11, -.126, ZP+1.12), (.11, -.12, ZP+1.32)); box('lamp', (-.05, -.127, ZP+1.36), (.05, -.12, ZP+1.38))
        for s in (-1, 1):
            box('frame_d', (s*.19, -.05, ZP+.86), (s*.25, .05, ZP+1.04)); cyl('black', (s*.25, 0, ZP+.95), (s*.31, -.06, ZP+.99), .028, 9)
            pts = [(s*.21, .02, ZP+.62)]+[(s*(.26+.10*math.sin(math.pi*k/9)), -.03*k/9, ZP+.62-.42*math.sin(math.pi*k/9)+.33*k/9) for k in range(1, 10)]
            for a, b in zip(pts[:-1], pts[1:]): cyl('black', a, b, .014, 7, False)
        addcol((-.26, -.2, ZP), (.26, .2, ZP+1.62))


def ticket_machine(x, y, turn):
    with at(x, y, turn):
        box('frame_d', (-.17, -.14, ZP), (.17, .14, ZP+.08)); box('metal_d', (-.15, -.12, ZP+.08), (.15, .12, ZP+1.42)); box('bin_b', (-.18, -.15, ZP+1.42), (.18, .15, ZP+1.72))
        box('screen', (-.09, -.126, ZP+1.16), (.09, -.12, ZP+1.30)); box('chrome', (-.09, -.127, ZP+1.02), (.09, -.12, ZP+1.11)); box('black', (-.06, -.13, ZP+.72), (.06, -.12, ZP+.80)); box('citrus', (.05, -.128, ZP+.92), (.09, -.12, ZP+.96))
        opoly('number', [(-.10, -.151, ZP+1.47), (.10, -.151, ZP+1.47), (.10, -.151, ZP+1.67), (-.10, -.151, ZP+1.67)], (0, -1, 0))
        for g, a, b, c, d in (('bin_b', -.045, 1.50, -.015, 1.645), ('bin_b', -.015, 1.62, .05, 1.645), ('bin_b', -.015, 1.56, .05, 1.585), ('bin_b', .025, 1.585, .05, 1.62)):
            opoly(g, [(a, -.152, ZP+b), (c, -.152, ZP+b), (c, -.152, ZP+d), (a, -.152, ZP+d)], (0, -1, 0))
        box('solar', (-.2, -.13, ZP+1.80), (.2, .13, ZP+1.83)); cyl('metal_d', (0, 0, ZP+1.72), (0, 0, ZP+1.8), .02, 6)
        addcol((-.18, -.15, ZP), (.18, .15, ZP+1.72))


def post_box(x, y):
    cyl('black', (x, y, ZP), (x, y, ZP+.12), .235, 20); cyl('door_post', (x, y, ZP+.12), (x, y, ZP+1.42), .215, 24)
    cyl('door_post', (x, y, ZP+1.42), (x, y, ZP+1.48), .25, 24); cyl('door_post', (x, y, ZP+1.48), (x, y, ZP+1.53), .19, 24); cyl('door_post', (x, y, ZP+1.53), (x, y, ZP+1.56), .10, 20)
    box('black', (x-.10, y-.222, ZP+1.22), (x+.10, y-.2, ZP+1.26)); box('number', (x-.075, y-.222, ZP+.98), (x+.075, y-.208, ZP+1.14)); box('chrome', (x+.06, y-.222, ZP+.75), (x+.08, y-.208, ZP+.79))
    addcol((x-.23, y-.23, ZP), (x+.23, y+.23, ZP+1.5))


def cabinet(x, y, turn, g='bin_g'):
    with at(x, y, turn):
        box('conc', (-.62, -.22, ZP-.1), (.62, .22, ZP+.10)); box(g, (-.58, -.18, ZP+.10), (.58, .18, ZP+1.16)); box(g, (-.61, -.21, ZP+1.16), (.61, .21, ZP+1.21))
        box('black', (-.004, -.184, ZP+.14), (.004, -.18, ZP+1.12))
        for s in (-1, 1):
            for k in range(6): box('black', (s*.3-.17, -.184, ZP+.86+.035*k), (s*.3+.17, -.18, ZP+.872+.035*k))
            box('chrome', (s*.06-.012, -.2, ZP+.58), (s*.06+.012, -.18, ZP+.70))
        addcol((-.6, -.2, ZP), (.6, .2, ZP+1.2))


def finger_post(x, y, arms):
    cyl('frame_d', (x, y, ZP), (x, y, ZP+.35), .06, 12); cyl('metal_d', (x, y, ZP+.35), (x, y, ZP+2.75), .04, 12); ball('metal_d', (x, y, ZP+2.8), .065, 1.0, 12, 8)
    for i, (words, turn) in enumerate(arms):
        z = ZP+2.52-.27*i
        with at(x, y, turn):
            hexa('sea_green', (.04, -.018, z-.10), (1.18, 0, 0), (0, .036, 0), (0, 0, .20))
            for s in (-1, 1): opoly('sea_green', [(1.22, s*.018, z-.10), (1.36, s*.018, z), (1.22, s*.018, z+.10)], (0, s, 0))
            stall_sign(words, .62, .0195, z, 1.0, .10)
            with xf(sx=-1, sy=-1): stall_sign(words, -.62, .0195, z, 1.0, .10)
    addcol((x-.06, y-.06, ZP), (x+.06, y+.06, ZP+2.8))


def street_details():
    # The car park: arrows, wheel stops, bays with chargers, the ticket machine and the way to the sea.
    with detail(0):
        for y, t in ((45, 0), (57, 0), (69, 0), (81, 0)): arrow(28.4, y, t)
        for y, t in ((48, 2), (60, 2), (72, 2)): arrow(25.6, y, t)
        for (bx0, by0, bx1, by1) in BAYS:
            n = int(round((by1-by0)/2.6))
            with part('p'):
                for k in range(n):
                    wheel_stop(bx1-.36 if bx0 > 26 else bx0+.36, by0+(by1-by0)*(k+.5)/n)
        for k, y in enumerate((74.4, 79.6)):
            with part('p'):
                charger(35.72, y, 3)
                for d in (-1.3, 1.3): ground_text('EV', 'sea_green', 33.9, y+d, ZA+.007, .62, 1.0, 1)
        with part('p'):
            ticket_machine(37.45, 48.4, 3)
            finger_post(38.75, 66.4, (('SEA LOOKOUT', 0), ('BEACH', 3), ('SHORESIDE', 2)))
            # The quarter's streets: covers over the services, cabinets, the post box.
            for (x, y) in ((-40, 33.1), (-8, 32.8), (15, 33.2), (-27.2, 12), (-26.8, -20), (27.1, 6), (26.9, -22), (0, -33.1), (-15, -32.8), (27, 52), (27.2, 91), (-20, 98), (-44, 97.8), (12, 98.2), (43, 122), (10, 152), (-32, 152)): manhole(x, y, ZA)
            for (x, y) in ((-37, 28.9), (4, 37.2), (-22.7, 20), (23.2, -12), (-12, 94.2), (38.1, 108), (20, 156.0)):
                box('frame_d', (x-.33, y-.24, ZP-.02), (x+.33, y+.24, ZP+.004)); box('metal_d', (x-.30, y-.21, ZP), (x+.30, y+.21, ZP+.007)); box('black', (x-.004, y-.21, ZP+.0072), (x+.004, y+.21, ZP+.0082))
            post_box(-26.5, 37.45); post_box(21.0, 102.6)
            for (x, y, t) in ((-49.3, 37.55, 2), (22.55, -20.5, 1), (4.5, 102.65, 2)): cabinet(x, y, t)

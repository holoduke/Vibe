# THE SUPERSTRUCTURE (run by make_cargo_ship.py): three floors aft of midships, the bridge with its wings, funnel, masts, boats.
D2, D3, D4, ROOF = DECK, 9.8, 12.6, 15.4
WELL = (-28.95, -24.45, -4.68, -3.42)        # the stair's hole through D3 and D4
def windows(xs, z, w=.72, h=.72): return [(x - w/2, x + w/2, z, z + h, 'win') for x in xs]
def dark_window(x, z, w=.72, h=.72, lit=False):
    """A window of a room nobody enters, in a wall that looks to -y."""
    box('winlit' if lit else 'window', (x - w/2, -.004, z), (x + w/2, .02, z + h))
    for a, b, c, d in ((x - w/2 - .05, x + w/2 + .05, z - .05, z), (x - w/2 - .05, x + w/2 + .05, z + h, z + h + .05), (x - w/2 - .05, x - w/2, z, z + h), (x + w/2, x + w/2 + .05, z, z + h)): cbox('grey', (a, -.028, c), (b, .0, d), .006)
def lamp_out(x, z):
    """A bulkhead lamp over a door, in a wall that looks to -y."""
    cbox('haze2', (x - .10, -.10, z), (x + .10, 0, z + .09), .02); cbox('tubeout', (x - .085, -.13, z - .07), (x + .085, -.02, z), .02); LAMP((x, -.35, z - .1), 7, 'warm', 6, 'deck', (0, -.3, -1), 80)
def house():
    top = D3 - .1
    # ---- D2: outside walls. Starboard: the stair hall's side door, the mess; port: a store's blind windows, the cabin
    wall((-34, -6.5), (-16, -6.5), D2, top, [(2.1, 2.95, D2, D2 + 2.05, 'door')] + windows((6.0, 8.6, 12.6, 14.4, 16.2), 8.35))
    wall((-16, 6.5), (-34, 6.5), D2, top, windows((2.2, 4.6), 8.35))
    wall((-16, -6.5), (-16, 6.5), D2, top, windows((2.0, 3.9, 9.2, 11.0), 8.35) + [(6.05, 6.95, D2, D2 + 2.05, 'door')])
    wall((-34, 6.5), (-34, -6.5), D2, top, [(6.05, 6.95, D2, D2 + 2.05, 'door')])
    with at(-16, 6.5, 0, 180):
        for x in (8.6, 11.2, 13.8, 16.0): dark_window(x, 8.35, lit=x in (11.2,))
        door_(9.9, D2, 0, label='WORKSHOP'); lamp_out(9.9, 9.35); lamp_out(1.0, 9.35)
    with at(-34, -6.5): door_(1.72, D2, 0, label='DECK', open_=150); lamp_out(2.5, 9.35); lamp_out(9.0, 9.35); lamp_out(15.3, 9.35)
    with at(-16, -6.5, 0, 90): door_(5.62, D2, 0, label='HOUSE', open_=155); lamp_out(6.5, 9.4); wirebox(8.0, 0, D2 + .8)
    with at(-34, 6.5, 0, -90):
        door_(5.62, D2, 0, label='HOUSE', open_=155); lamp_out(6.5, 9.4); wirebox(9.0, 0, D2 + .8)
        for x in (2.0, 3.8): dark_window(x, 8.35)
        for k in range(3): cbox('haze2', (10.6 + k*.75, -.35, D2), (11.2 + k*.75, 0, D2 + 1.35), .03); tube('black', (10.9 + k*.75, -.36, 7.95), (10.9 + k*.75, -.345, 7.95), .12, seg=14)
    # ---- D3: the boat deck and the officers' floor (its rooms are shut; the stair hall is not)
    slab('nonskid', 'white', -35.2, -7.7, -15.2, 7.7, D3, holes=[WELL]); a, b = -32.0, -17.2
    wall((a, -5.6), (b, -5.6), D3, D4 - .1, [(.5, 1.35, D3, D3 + 2.05, 'door')] + windows((4.2, 6.4), 11.1))
    wall((b, 5.6), (a, 5.6), D3, D4 - .1); wall((b, -5.6), (b, 5.6), D3, D4 - .1); wall((a, 5.6), (a, -5.6), D3, D4 - .1)
    with at(a, -5.6):
        door_(.12, D3, 0, label='DECK', open_=140); lamp_out(.92, 12.1)
        for x in (9.9, 11.7, 13.5): dark_window(x, 11.1, lit=x == 11.7)
    with at(b, 5.6, 0, 180):
        for x in (1.4, 3.2, 5.0, 8.2, 10.0, 11.8, 13.4): dark_window(x, 11.1, lit=x in (3.2, 10.0))
    with at(b, -5.6, 0, 90):
        for x in (1.3, 3.1, 4.9, 6.7, 8.5, 10.0): dark_window(x, 11.1, lit=x in (3.1, 8.5))
    with at(a, 5.6, 0, -90):
        for x in (1.4, 3.2, 5.6): dark_window(x, 11.1)
        door_(8.0, D3, 0, label='RADIO'); lamp_out(8.0, 12.1)
    # ---- D4: the bridge deck with its wings
    slab('nonskid', 'white', -34.2, -6.4, -15.9, 6.4, D4, holes=[WELL])
    for s in (-1, 1):
        slab('nonskid', 'haze', -21.6, min(s*6.4, s*8.55), -16.4, max(s*6.4, s*8.55), D4)
        for x in (-21.2, -16.9): beam('haze', (x, s*8.2, D4 - .1), (x, s*6.0, D4 - 1.5), .10, .22, .01)
        # the wing's bulwark with a repeater on its stand, a searchlight, a wind deflector along the front
        w0, w1 = (-21.6, s*8.5), (-16.45, s*8.5)
        A, C = (w0, w1) if s < 0 else (w1, w0); wall(A, C, D4, D4 + 1.12, t=.06, inn='haze')
        A, C = ((-16.45, -8.5), (-16.45, -6.4)) if s < 0 else ((-16.45, 6.4), (-16.45, 8.5)); wall(A, C, D4, D4 + 1.12, t=.06, inn='haze')
        A, C = ((-21.6, -6.4), (-21.6, -8.5)) if s < 0 else ((-21.6, 8.5), (-21.6, 6.4)); wall(A, C, D4, D4 + 1.12, t=.06, inn='haze')
        for p, q in (((-21.6, s*8.5), (-16.45, s*8.5)), ((-16.45, s*6.4), (-16.45, s*8.5)), ((-21.6, s*6.4), (-21.6, s*8.5))): beam('timber', (*p, D4 + 1.15), (*q, D4 + 1.15), .11, .05, .015)
        lathe('haze2', (-18.0, s*7.75, D4), [(.16, 0), (.11, .06), (.09, .95), (.17, 1.0), (.17, 1.14), (0, 1.15)], 20, False, False); lathe('brass', (-18.0, s*7.75, D4 + 1.14), [(.15, 0), (.15, .035), (.12, .04)], 24, False, False); BOX((-18.17, s*7.75 - .17, D4), (-17.83, s*7.75 + .17, D4 + 1.1))
        tube('haze2', (-16.75, s*8.2, D4 + 1.1), (-16.75, s*8.2, D4 + 1.75), .045, seg=10); tube('haze2', (-16.98, s*8.2, D4 + 1.98), (-16.6, s*8.2, D4 + 1.98), .22, .24, 24); tube('light', (-16.6, s*8.2, D4 + 1.98), (-16.585, s*8.2, D4 + 1.98), .215, seg=24)
        # the sidelights in their screens
        c = 'navgreen' if s < 0 else 'navred'; cbox('black', (-19.6, s*8.56 - .02, 13.0), (-18.4, s*8.56 + .02, 13.45), .01); cbox(c, (-19.1, s*8.62 - .09, 13.1), (-18.88, s*8.62 + .09, 13.36), .03); cbox('black', (-19.35, s*8.66 - .11, 12.98), (-18.4, s*8.66 + .11, 13.04), .01)
    f, r, W0 = -16.6, -29.6, 5.8
    sl, hd = 13.62, 14.78
    wall((f, -W0), (f, W0), D4, ROOF - .1, [(.30 + i*1.39, .30 + i*1.39 + 1.27, sl, hd, 'win') for i in range(8)], lean=.24, sill=sl, frame='haze2')
    for s in (-1, 1):
        L = f - r; wx = lambda x: x - r if s < 0 else f - x
        H = [(-18.0 + .1, -16.9), (-21.05, -19.95), (-22.4, -21.3), (-23.75, -22.65)]
        holes = [tuple(sorted((wx(p), wx(q)))) + (sl, hd, 'win') for p, q in H] + [tuple(sorted((wx(-19.4), wx(-18.4)))) + (D4, D4 + 2.05, 'door')]
        A, C = ((r, -W0), (f, -W0)) if s < 0 else ((f, W0), (r, W0)); wall(A, C, D4, ROOF - .1, holes, frame='haze2')
        with at(A[0], A[1], 0, 0 if s < 0 else 180):
            u = wx(-19.4) if s < 0 else wx(-18.4); door_(u - .5*0 - .42 if s < 0 else u - .42, D4, 0, open_=165, w=.84); lamp_out(wx(-19.9), 14.95)
    wall((r, W0), (r, -W0), D4, ROOF - .1, [(2.0, 3.1, sl, hd, 'win'), (3.4, 4.5, sl, hd, 'win')])
    with at(r, W0, 0, -90): door_(6.6, D4, 0, label='BRIDGE'); lamp_out(6.6, 14.9)
    slab('nonskid', 'panel', -30.0, -6.3, -15.95, 6.3, ROOF, t=.12); cbox('haze2', (-16.1, -6.3, ROOF - .28), (-15.9, 6.3, ROOF + .04), .02)
    with zone('d420_rails'):
        rails([(-35.1, -7.6), (-35.1, 7.6)], D3); rails([(-15.3, -7.6), (-15.3, 7.6)], D3)
        for s in (-1, 1): rails([(-35.1, s*7.6), (-15.3, s*7.6)], D3)
        rails([(-29.6, -6.3), (-34.1, -6.3), (-34.1, 6.3), (-29.6, 6.3)], D4); rails([(-21.6, -6.3), (-29.6, -6.3)], D4); rails([(-21.6, 6.3), (-29.6, 6.3)], D4)
        rails([(-16.2, -6.1), (-29.8, -6.1), (-29.8, 6.1), (-16.2, 6.1), (-16.2, -6.1)], ROOF, h=1.0)
    for s in (-1, 1):
        for x in (-34.8, -29.8, -24.8, -19.8, -15.6): tube('haze2', (x, s*7.5, D2), (x, s*7.5, D3 - .1), .07, seg=12); BOX((x - .07, s*7.5 - .07, D2), (x + .07, s*7.5 + .07, D3))
    # outside stairs aft: from the flight deck's end up to the boat deck and to the bridge deck
    with zone('d420_rails'): pass
    ladder(-32.9, -6.5, D3 + .1, D4, 180, False, 'haze2', .42)
def funnel():
    z0 = D4; P = [(-33.9, 1.5), (-33.2, 1.9), (-31.2, 1.75), (-30.5, 1.1)]
    ring = [(x, y) for x, y in P] + [(x, -y) for x, y in reversed(P)]
    def lvl(z): k = (z - z0)/6.2; return [(x*(1 - .0) - k*.55 + (x + 32.2)*(-.10*k), y*(1 - .10*k)) for x, y in ring]
    Z = [z0, 15.7, 16.55, 18.0, 18.5]; G = ['haze', 'navy', 'haze', 'black']
    for za, zb, g in zip(Z, Z[1:], G):
        A, C = lvl(za), lvl(zb); n = len(A)
        for i in range(n): j = (i + 1) % n; quad(g, (*A[j], za), (*A[i], za), (*C[i], zb), (*C[j], zb))
    T = lvl(18.5); [tri('black', (T[0][0], T[0][1], 18.42), (T[i + 1][0], T[i + 1][1], 18.42), (T[i][0], T[i][1], 18.42)) for i in range(1, len(T) - 1)]
    for x, y, h, q in ((-33.6, .5, 19.35, .24), (-33.6, -.5, 19.35, .24), (-32.8, .55, 19.0, .15), (-32.8, -.55, 19.0, .15), (-32.2, 0, 19.2, .11)): tube('dark2', (x, y, 18.4), (x - .16, y, h), q, seg=18); tube('black', (x - .16, y, h), (x - .162, y, h + .003), q*.86, seg=18)
    BOX((-34, -1.9, D4), (-30.4, 1.9, 18.5))
    for s in (-1, 1):
        for k in range(9): beam('haze2', (-33.0, s*1.86, 13.3 + k*.22), (-31.4, s*1.76, 13.3 + k*.22), .09, .03, .004)
        words('white', '417', (-32.45, s*1.79, 16.13), (-s, 0, 0), (0, 0, 1), .62, .02)
    with zone('d90_funnel'): ladder(-34.0, 0, D4 + .1, 18.2, -90, True, 'haze2', .4)
def masts():
    # the main mast on the wheelhouse: a plated pole mast with two platforms
    c = Vector((-26.4, 0, ROOF)); 
    Z = [(ROOF, .85, .62), (18.6, .60, .45), (22.4, .36, .28), (24.2, .22, .18)]
    for (za, a, b), (zb, d, e) in zip(Z, Z[1:]):
        A = [(-a, -b), (a, -b), (a, b), (-a, b)]; C = [(-d, -e), (d, -e), (d, e), (-d, e)]
        for i in range(4): j = (i + 1) % 4; quad('haze', (c.x + A[i][0], A[i][1], za), (c.x + A[j][0], A[j][1], za), (c.x + C[j][0], C[j][1], zb), (c.x + C[i][0], C[i][1], zb))
    BOX((-27.2, -.6, ROOF), (-25.6, .6, 24)); tube('haze2', (c.x, 0, 24.2), (c.x, 0, 27.0), .07, .035, 12); tube('navred', (c.x, 0, 27.0), (c.x, 0, 27.16), .06, seg=12)
    for z, x0, x1, w in ((18.4, -25.9, -23.6, .8), (21.4, -26.0, -24.4, .65)):
        slab('dark2', 'haze2', x0, -w, x1, w, z, t=.06, edge='haze2', solid_=False); beam('haze2', (x0, 0, z - .9), (x1 - .3, 0, z - .06), .08, .12)
        with zone('d260_mast'): rails([(x0, -w), (x1, -w), (x1, w), (x0, w)], z, .8, step=.8, solid_=False)
    PIVOTS['scan1'] = (-24.4, 0, 18.98); PIVOTS['scan2'] = (-25.0, 0, 21.92)
    lathe('white', (-24.4, 0, 18.4), [(.28, 0), (.28, .32), (.16, .40), (.12, .58)], 18, False, True); lathe('white', (-25.0, 0, 21.4), [(.22, 0), (.22, .30), (.13, .36), (.10, .52)], 18, False, True)
    with zone('scan1'):
        for k in range(9): beam('dark2', (-.05 - .20*(abs(k - 4)/4)**2*-1, -1.75 + k*.4375, -.02), (.02 + .20*(abs(k - 4)/4)**2, -1.75 + k*.4375, .95), .025, .04, .004)
        for q in range(7): z = .02 + q*.15; path('haze2', [(.20*(abs(k - 4)/4)**2 - .02 + .02*q, -1.75 + k*.4375, z) for k in range(9)], .016, 5)
        beam('haze2', (0, 0, 0), (.75, 0, .10), .06, .06); cbox('white', (.66, -.16, .02), (.84, .16, .34), .03); cbox('haze2', (-.35, -.4, -.02), (0, .4, .16), .03)
    with zone('scan2'): cbox('white', (-.09, -1.22, .02), (.09, 1.22, .20), .05); cbox('black', (.085, -1.15, .05), (.098, 1.15, .17), .01); tube('white', (0, 0, -.05), (0, 0, .05), .10, seg=14)
    for z, w in ((20.2, 2.7), (23.0, 1.9)):
        tube('haze2', (c.x, -w, z), (c.x, w, z), .055, .055, 10)
        for s in (-1, 1): tube('white', (c.x, s*w*.96, z), (c.x, s*w*.96, z + 2.6), .016, .008, 6); tube('white', (c.x, s*w*.6, z), (c.x, s*w*.6, z + .5), .05, seg=10); lathe('white', (c.x, s*w*.6, z + .5), [(.05, 0), (.11, .06), (.11, .16), (0, .22)], 14, False, False); beam('haze2', (c.x, s*w*.55, z), (c.x, .2*s, z - .6), .04, .04)
    for z, m in ((19.3, 'navwhite'), (23.7, 'navwhite')): tube(m, (c.x + .62 - (z - 19)*.05, 0, z), (c.x + .62 - (z - 19)*.05, 0, z + .22), .09, seg=14)
    for s in (-1, 1):                                          # the domes, whips, floodlights and life rings of the roof
        lathe('white', (-28.6, s*4.6, ROOF), [(.32, 0), (.32, .75), (.62, .85)], 24, False, False); ball('white', (-28.6, s*4.6, ROOF + 1.32), .72, 28, 16); BOX((-29.2, s*4.6 - .6, ROOF), (-28.0, s*4.6 + .6, ROOF + 2))
        tube('white', (-17.0, s*5.8, ROOF), (-17.0, s*5.8, ROOF + 6.2), .03, .008, 8); tube('white', (-29.6, s*2.8, ROOF), (-29.6, s*2.8, ROOF + 5.0), .03, .008, 8)
        flood(-16.1, s*3.2, ROOF + .55, 90, 34); flood(-16.1, s*5.2, ROOF + .55, 90, 34); LAMP((-15.8, s*4.2, ROOF + .5), 42, 'warm', 170, 'deck', (.80, 0, -.62), 62)
        for x in (-22.2, -20.6): tube('haze2', (x, s*4.6, ROOF), (x, s*4.6, ROOF + .35), .20, seg=16); tube('haze2', (x, s*4.6, ROOF + .35), (x, s*4.6, ROOF + .55), .32, .30, 18)
    H = [('sigred', -1.5), ('ivory', -1.9), ('navy', -2.3)]
    for i, (m, y) in enumerate(H): z = 19.9 - i*.75; sheet({'sigred': 'flagr', 'ivory': 'flagw', 'navy': 'flagb'}[m], [[(c.x - .1 - .13*u, 1.7 + .05*math.sin(u*1.3 + v*.7 + i), z - .11*v) for u in range(6)] for v in range(5)])
    tube('rope', (c.x, 1.7, 15.5), (c.x, 1.7, 20.2), .007, seg=4); tube('rope', (c.x, -1.7, 15.5), (c.x, -1.7, 20.2), .007, seg=4)
    with zone('d420_stays'):
        for s in (-1, 1): tube('wire', (c.x, s*.3, 23.4), (-16.4, s*5.9, ROOF + .1), .012, seg=5); tube('wire', (c.x, s*.2, 23.9), (-33.6, s*.7, 18.6), .010, seg=5)
        tube('wire', (c.x, 0, 24.1), (30.1, 0, 16.55), .011, seg=5)
def boats():
    for x in (-31.8, -30.0): raft(x, -6.95, D3)
    for x in (-33.2,): raft(x, 6.95, D3)
    # the rescue boat, orange, in its cradle under a slewing davit on the port side
    L = 5.6; c = Vector((-25.6, 6.62, D3 + .52))
    def P(i, j):
        t = i/20; w = .78*(1 - max(0, (t - .62)/.38)**2.2); up = .34*max(0, (t - .55)/.45)**2; a = math.pi*(1 + j/10); return c + Vector((-L/2 + L*t, w*math.cos(a), .60 + up + (.60 - .10*max(0, t - .6))*math.sin(a)*(1 if t < .7 else 1 - .5*(t - .7)/.3)))
    for i in range(20):
        for j in range(10): quad2('orange', P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1))
    for s in (-1, 1):
        T = [c + Vector((-L/2 + L*i/20, s*.80*(1 - max(0, (i/20 - .62)/.38)**2.2), .66 + .36*max(0, (i/20 - .55)/.45)**2)) for i in range(21)]
        for a, b in zip(T, T[1:]): tube('rubber', a, b, .20, seg=14)
        path('rope', [p + Vector((0, s*.2, -.03 - .07*(i % 2))) for i, p in enumerate(T)], .010, 5)
    box('grey', (c.x - 2.6, c.y - .6, c.z + .38), (c.x + 1.2, c.y + .6, c.z + .42)); cbox('grey', (c.x - .5, c.y - .32, c.z + .4), (c.x + .1, c.y + .32, c.z + 1.25), .06); cbox('window', (c.x + .06, c.y - .3, c.z + 1.2), (c.x + .1, c.y + .3, c.z + 1.5), .01); cbox('black', (c.x - 1.4, c.y - .28, c.z + .4), (c.x - .9, c.y + .28, c.z + .85), .06)
    cbox('black', (c.x - 3.05, c.y - .22, c.z + .5), (c.x - 2.75, c.y + .22, c.z + 1.35), .07); path('steel', [(c.x - 2.3, c.y - .6, c.z + .7), (c.x - 2.3, c.y - .5, c.z + 1.9), (c.x - 2.3, c.y + .5, c.z + 1.9), (c.x - 2.3, c.y + .6, c.z + .7)], .035, 8)
    for x in (-1.6, 1.1): beam('haze2', c + Vector((x, -.7, -.5)), c + Vector((x, -.35, .06)), .08, .10); beam('haze2', c + Vector((x, .7, -.5)), c + Vector((x, .35, .06)), .08, .10); beam('haze2', c + Vector((x, -.7, -.47)), c + Vector((x, .7, -.47)), .08, .08)
    BOX((c.x - 3, c.y - .95, D3), (c.x + 2.9, c.y + .95, D3 + 1.6))
    x = -21.6; lathe('haze', (x, 6.6, D3), [(.34, 0), (.34, .06), (.22, .1), (.20, 2.9), (0, 2.92)], 20, False, False); beam('haze', (x, 6.6, 12.55), (x - 4.0, 6.75, 12.75), .20, .30, .02); beam('haze2', (x, 6.6, 11.2), (x - 1.7, 6.66, 12.55), .10, .14); tube('wire', (x - 3.9, 6.75, 12.6), (x - 3.9, 6.62, 11.9), .012, seg=5); cbox('yellow', (x - 4.0, 6.5, 11.75), (x - 3.8, 6.75, 12.0), .03); BOX((x - .3, 6.3, D3), (x + .3, 6.9, 12.6))
    with zone('d110_boats'):
        for x, y, t in ((-19.6, -5.62, 0), (-28.0, 5.62, 180)): buoyring(x, y, D3 + .1, t, False)
        for s in (-1, 1): buoyring(-15.32, s*4.0, D3 - .1, 90, False)
        for x in (-34.0, -20.0): goose(x, 6.9, D3, .5)
def stern_door():
    """The stern ramp, shut: its panel proud of the transom with stiffeners, hinges at the sill, wires and locking cleats."""
    with at(-48, 0, 0, -90):
        cbox('haze', (-3.3, -.12, 2.35), (3.3, 0, 6.75), .03)
        for x in range(-3, 4): cbox('haze2', (x*1.05 - .05, -.24, 2.45), (x*1.05 + .05, -.12, 4.55), .02) if abs(x) < 4 else None
        for z in (2.5, 3.5, 4.5, 6.6): cbox('haze2', (-3.25, -.22, z - .05), (3.25, -.11, z + .05), .02)
        for s in (-1, 1):
            for z in (3.0, 4.2, 5.6, 6.4): cbox('dark2', (s*3.42 - .14, -.2, z - .1), (s*3.42 + .14, 0, z + .1), .03)
            tube('dark2', (s*3.1, -.3, 6.7), (s*3.1, -.02, 6.85), .10, seg=14); cbox('black', (s*5.2 - .5, -.10, 2.6), (s*5.2 + .5, 0, 5.4), .08)
        for k in range(9): tube('dark2', (-3.0 + k*.7, -.16, 2.30), (-2.65 + k*.7, -.16, 2.30), .09, seg=12)
        tube('navwhite', (4.6, -.12, 6.6), (4.6, -.02, 6.6), .09, seg=14)
        for s in (-1, 1): lamp_out(s*4.0, 6.8)

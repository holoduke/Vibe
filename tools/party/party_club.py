# UNDERTOW, the club in the cellar: the stair from the street, the cloakroom, the hall with its lit floor.
CX0, CX1, CY0, CY1, CH = -10.0, 18.0, 18.0, 49.4, -.62          # the hall and its ceiling
DF = (-1.0, 9.0, 28.6, 38.6)                                    # the dance floor
def club():
    with zone('c'):
        F = LOW
        for q in ring4(CX0, CY0, CX1, CY1, DF[0], DF[2], DF[1], DF[3]): floor_box('conc_p', *q, F, .3, False)
        W.solid(CX0 - .5, CY0 - .5, F - .4, 30.3, CY1 + .5, F); ceil_quad('ceil_k', CX0, CY0, 18.2, CY1, CH)
        floor_box('stone_k', 18.0, 18.4, 29.8, 45.0, F, .3, False); 
        for q in ring4(18.2, 18.4, 29.8, 45.0, CS[0], CS[2], CS[1], CS[3]): ceil_quad('ceil_k', *q, CH)
        # walls: raw concrete with piers; the passage from the cloakroom
        wall('conc_b', 'conc_b', CX0 - .3, CY1, CX0 - .3, CY0, F, CH, .3); wall('conc_b', 'conc_b', CX1, CY1 + .3, CX0, CY1 + .3, F, CH, .3); wall('conc_b', 'conc_b', CX0, CY0 - .3, 18.2, CY0 - .3, F, CH, .3)
        wall('conc_b', 'conc_b', 18.2, 18.0, 18.2, CY1, F, CH, .2, holes=((14.2, 17.8, F, F + 2.9),), g_rev='bronze'); wall('wall_v', 'wall_v', 30.1, 18.0, 30.1, 45.0, F, FL, .3); wall('wall_v', 'wall_v', 30.1, 45.3, 18.0, 45.3, F, CH, .3)
        # the stair well: violet walls, a line of light at each tread, a hand rail each side
        for x, a, b in ((CS[0] - .16, CS[2] - .3, CS[3]), (CS[1], CS[2] - .3, CS[3])): wall('wall_v', 'wall_v', x + .16, b, x + .16, a, F, FL if x < 23 else FL, .16)
        W.quad('wall_v', (CS[0], CS[2] - .02, F), (CS[1], CS[2] - .02, F), (CS[1], CS[2] - .02, FL), (CS[0], CS[2] - .02, FL)); W.solid(CS[0], CS[2] - .3, F, CS[1], CS[2] - .02, FL - .05)
        stair(CS[0], CS[1], CS[2], CS[3], FL, F, 'stone_k', 'bronze', (True, True), 'neon_v')
        for k in range(7):                                       # arches of light over the way down
            t = k / 6; y = CS[2] + 1.0 + t * (CS[3] - CS[2] - 1.2); z = FL - 5.7 * t; g = ('neon_v', 'neon_p', 'neon_b')[k % 3]; W.tube(g, [(CS[0] + .04, y, z + .3), (CS[0] + .04, y, z + 2.45), (CS[1] - .04, y, z + 2.45), (CS[1] - .04, y, z + .3)], .016, 8) if z + 2.45 < (CH - .02 if y > CS[2] + 3 else 9) or y < CS[2] + 5.5 else None
        # ---- the cloakroom
        f = Fr(21.6, 41.6, F, 0); f.r('velvet', -2.2, -.3, .1, 2.2, .3, 1.02, .03); f.r('stone_k', -2.3, -.38, 1.02, 2.3, .36, 1.08, .012); f.solid(-2.3, -.36, 0, 2.3, .34, 1.08); f.r('neon_p', -2.1, -.31, .06, 2.1, -.30, .08, .003); f.who('clerk', .4, .8, 0, 0, (.4, -.8, 1.5))
        neon(Fr(21.6, 44.9, 0), 'neon_p', 'cloakroom', .42, 0, 0, F + 2.9, .011)
        for r_ in (0, 1):
            y = 1.8 + r_ * .9; f.tube('chrome', [(-3.0, y, 1.75), (5.6, y, 1.75)], .016, 8); [f.cyl('chrome', (x, y, 0), (x, y, 1.75), .014, 8) for x in (-3.0, 1.3, 5.6)]
            for i in range(44):
                x = -2.85 + i * .19; 
                if (i * 5 + r_) % 7 == 0: continue
                g = ('coat_a', 'coat_b', 'coat_c', 'coat_d', 'coat_e')[(i * 3 + r_) % 5]; w = .045 + .012 * math.sin(i); f.add(g, M.lathe(M.Mesh(), [(w * .8, .55 + .2 * ((i * 7) % 3) / 3), (w * 1.05, .9), (w, 1.35), (w * .9, 1.50), (.02, 1.60)], 10, (x, y, 0), True, False, None, 4.6)); f.tube('steel', [(x, y - .17, 1.52), (x, y, 1.62), (x, y, 1.77)], .004, 4)
        booth(Fr(29.75, 34.0, F, -math.pi / 2), 4.6, 'velvet'); stamp(W, t_plant(5), 29.2, 30.6, F); stamp(W, t_plant(6), 29.2, 37.6, F)
        for i in range(3): W.r('neon_v', 18.4 + i * 3.8, 30.2, CH - .03, 18.44 + i * 3.8, 44.8, CH - .005, .003)
        f = Fr(18.42, 33.9, F, -math.pi / 2); [f.r('velvet_s', s * 2.05 - .28, -.02 - .10 * (k % 2), .02, s * 2.05 + .28 - .4 * (k > 2), .12, 2.9, .06, 3) for s in (-1, 1) for k in range(4)]
        # ---- the hall: beams, four columns with rings of light, ducts
        for x in (-5.8, -2.6, 10.6, 14.4): W.r('conc_b', x - .22, CY0, CH - .42, x + .22, CY1, CH, .012)
        for y in (24.2, 42.6): W.r('conc_b', CX0, y - .22, CH - .5, CX1, y + .22, CH, .012)
        for x in (-2.6, 10.6):
            for y in (27.0, 40.2):
                f = Fr(x, y, F); f.lathe('conc_b', [(.36, 0), (.36, CH - F)], seg=36); f.solid(-.33, -.33, 0, .33, .33, 4.7); f.lathe('stone_k', [(.42, 0), (.42, .1), (.36, .12)], seg=36); f.lathe('walnut', [(.62, 1.08), (.62, 1.12), (.36, 1.12)][::1], seg=36); f.lathe('walnut', [(.36, 1.08), (.62, 1.08)], seg=36); f.solid(-.5, -.5, 1.0, .5, .5, 1.12)
                for z in (2.4, 2.7, 3.0): f.ring('neon_a', 0, 0, z, .385, .014, 40, 6)
                for a in (.6, 2.9, 4.4): stamp(f, t_tumbler(int(a)), .5 * math.cos(a), .5 * math.sin(a), 1.12)
        for x in (-8.4, 16.4): W.cyl('duct', (x, CY0 + .2, CH - .5), (x, CY1 - .2, CH - .5), .27, 24); [W.ring('duct', x, 20 + i * 3.0, CH - .5, .275, .018, 24, 6, 'xz') for i in range(10)]
        # ---- the dance floor: panes of glass in a steel grid, lit from below by the beat (the dynamic model has the panes)
        W.r('steel_k', DF[0] - .14, DF[2] - .14, F - .02, DF[1] + .14, DF[3] + .14, F + .008, .006); 
        # ---- the booth of the DJ on its stage, the wall of light behind
        W.r('dark', -3.0, 44.2, F, 11.0, CY1, F + .55, .02); W.r('neon_v', -2.95, 44.185, F + .06, 10.95, 44.2, F + .09, .004); W.solid(-3, 44.2, F, 11, CY1, F + .55); [W.r('dark', 11.0, 45.6 + .0, F, 11.0 + .3 * (3 - i), 47.0, F + .183 * (i + 1) - .0, .01) or W.solid(11.0, 45.6, F, 11.0 + .3 * (3 - i), 47.0, F + .183 * (i + 1)) for i in range(2)]
        f = Fr(4.0, 45.9, F + .55); f.r('dark', -1.8, -.42, 0, 1.8, .42, 1.0, .03); f.r('dark', -1.9, -.5, 1.0, 1.9, .48, 1.05, .012); f.solid(-1.85, -.45, 0, 1.85, .45, 1.05)
        for k in range(9): f.r(('neon_v', 'neon_p', 'neon_b')[k % 3], -1.7 + k * .4, -.428, .12, -1.7 + k * .4 + .22, -.42, .9, .004)
        for s in (-1, 1):
            q = f.sub(s * .72, .02, 1.05); q.r('dark', -.23, -.2, 0, .23, .2, .09, .012); q.lathe('chrome', [(.155, .09), (.16, .1), (.15, .112), (0, .113)], 0, .02, 0, 36); q.lathe('dark', [(.146, .113), (0, .115)], 0, .02, 0, 36); q.lathe('neon_a', [(.045, .115), (0, .1155)], 0, .02, 0, 20); [q.r(('led_g', 'btn_y', 'btn_r')[i % 3], -.2 + i * .03, -.18, .09, -.18 + i * .03, -.165, .094, .001) for i in range(8)]
        q = f.sub(0, .02, 1.05); q.r('dark', -.24, -.2, 0, .24, .2, .1, .012); [q.lathe('chrome', [(.012, .1), (.010, .118), (0, .119)], -.18 + .12 * (i % 4), .15 - .06 * (i // 4), 0, 12) for i in range(12)]; [q.r('chrome', -.18 + .12 * i, -.17, .1, -.165 + .12 * i, -.05, .102, .001) or q.r('white', -.19 + .12 * i, -.12 + .02 * i, .1, -.155 + .12 * i, -.10 + .02 * i, .115, .003) for i in range(4)]
        f.r('dark', -1.6, -.1, 1.05, -1.18, .16, 1.07, .004); f.r('screen_g', -1.58, .15, 1.07, -1.2, .16, 1.32, .003); f.who('dj', 0, .78, 0, 0, (0, -.1, 1.15))
        for x in (-2.1, 10.1): speaker(W, x, 44.8, F + .55, 2.6, 1.0); [W.lathe('mesh_k', [(.0, 0), (.30, .0)], x, 44.8, F, 8) for _ in ()]; W.rig('speaker', x, 44.4, F + 2.0, 0)
        for x, y, a in ((-9.6, 20.4, .8), (17.4, 20.4, -.8), (-9.6, 43.4, 2.2), (17.4, 43.4, -2.2)): q = Fr(x, y, F + 3.0, a); speaker(q, 0, 0, 0, .75, .5)
        W.r('dark', -4.4, CY1 - .22, F + .75, 12.4, CY1 - .1, F + 4.6, .02)
        # ---- the bar on the west side: onyx lit from inside, shelves of bottles to the ceiling
        f = Fr(-7.2, 33.6, F, math.pi / 2); L = 15.0; f.r('onyx', -L / 2, -.30, .12, L / 2, -.02, 1.02, .02); f.r('dark', -L / 2, -.02, 0, L / 2, .32, 1.02, .01); f.r('dark', -L / 2, -.24, 0, L / 2, 0, .12, .005); f.r('stone_k', -L / 2 - .06, -.42, 1.02, L / 2 + .06, .36, 1.08, .014); f.tube('bronze', [(-L / 2, -.46, .22), (L / 2, -.46, .22)], .022, 10); f.solid(-L / 2, -.4, 0, L / 2, .34, 1.08)
        for i in range(16): f.r('bronze', -L / 2 + i * L / 15 - .012, -.312, .12, -L / 2 + i * L / 15 + .012, -.29, 1.02, .004)
        g = Fr(CX0 + .02, 33.6, F, math.pi / 2)
        for k in range(5):
            a0 = -7.5 + 3.0 * k; g.r('walnut', a0, -.42, 0, a0 + .12, 0, 3.7, .012); g.r('walnut', a0 + 2.88, -.42, 0, a0 + 3.0, 0, 3.7, .012); g.r('lamp_a', a0 + .14, -.03, 1.0, a0 + 2.86, -.015, 3.4, .004); g.r('walnut', a0 + .1, -.6, 0, a0 + 2.9, 0, .92, .012); g.r('stone_k', a0 + .1, -.62, .92, a0 + 2.9, 0, .96, .008)
            for r_ in range(5): z = 1.12 + r_ * .46; g.r('glass_s', a0 + .13, -.33, z - .018, a0 + 2.87, -.04, z, .003); bottles(g, a0 + .2, a0 + 2.8, -.12, z, k * 31 + r_ * 7); bottles(g, a0 + .24, a0 + 2.8, -.24, z, k * 17 + r_ * 5 + 3) if r_ < 4 else None
            g.add('walnut', M.tube(M.Mesh(), [(a0 + .06 + 1.44 - 1.44 * math.cos(math.pi * i / 16), -.2, 3.4 + .55 * math.sin(math.pi * i / 16)) for i in range(17)], .06, 8))
        g.solid(-7.6, -.62, 0, 7.6, 0, 3.8)
        for i in range(12): stamp(f, t_stool('velvet_s'), -6.6 + i * 1.2, -.92, 0, 0 if i % 3 else .3); f.solid(-6.7 + i * 1.2, -1.02, 0, -6.5 + i * 1.2, -.82, .7)
        for i in (0, 2, 3, 5, 8, 10): f.sub(-6.6 + i * 1.2, -.92, 0, math.pi).who('dine', 0, 0, .85, 0, (0, -.5, 1.18), i); stamp(f, t_tumbler(i), -6.6 + i * 1.2 + .14, -.30, 1.08)
        for i in (-4.4, 0.4, 5.0): f.who(('shake', 'tap', 'shake')[int(i > -1) + int(i > 3)], i, .82, 0, 0, (i, -.5, 1.4)); f.lathe('chrome', [(.04, 1.08), (.045, 1.2), (.03, 1.26), (0, 1.29)], i + .3, .05, 0, 16)
        for i in range(3): f.r('bronze', -2.6 + i * 2.4, -.02, 1.08, -2.5 + i * 2.4, .1, 1.45, .012); [f.cyl('walnut', (-2.55 + i * 2.4 + d, .0, 1.40), (-2.55 + i * 2.4 + d, -.05, 1.56), .012, 8) for d in (-.0,)]
        for i in range(8): pendant(f, -6.3 + i * 1.8, -.1, 2.2, CH - F, 1)
        # ---- booths: along the south wall under the painting, and along the east wall; tables, bottles on ice
        W.solid(CX0, CY0, F, CX0 + .01, CY0 + .01, F + .1)
        w = 11.2; pic(Fr(4.0, CY0 + .012, F), 'club_art', -w / 2, w / 2, .02, .02 + 4.72, 0, (0, 1755 / A4, 1, 3510 / A4), -1)
        spots = [Fr(-6.4 + i * 4.2, CY0 + .12, F, math.pi) for i in range(6)] + [Fr(17.9, 21.8 + i * 3.6, F, -math.pi / 2) for i in range(2)] + [Fr(17.9, 39.0 + i * 3.4, F, -math.pi / 2) for i in range(2)]
        for i, f in enumerate(spots):
            booth(f, 2.6, 'velvet', .66, 1.15); [booth(f.sub(s * 1.36, -.62, 0, s * math.pi / 2), 1.3, 'velvet', .6, 1.15, (False, False)) for s in (-1, 1)]
            stamp(f, t_table_stone(.44), 0, -1.15); f.solid(-.4, -1.55, 0, .4, -.75, .75); f.lathe('chrome', [(.09, .75), (.11, .93), (.115, .95), (.10, .95), (.08, .78)], .05, -1.1, 0, 24); stamp(f, t_bottle(0), .06, -1.1, .83, .4); [f.ball('ice', .05 + .06 * math.cos(a), -1.1 + .06 * math.sin(a), .93, .022, seg=6, rings=4) for a in range(7)]
            for a in (.4, 2.2, 3.9, 5.3): stamp(f, t_wine(int(a) % 2 == 0), .28 * math.cos(a), -1.15 + .28 * math.sin(a), .75)
            f.ball('globe_v', -.2, -1.3, .81, .055, seg=16, rings=12)
            if i not in (2, 7): f.who('dine', -.35, -.38, .54, 0, (-.2, -.9, .82), i); f.who('dine', .4, -.38, .54, .2, (.25, -.9, .82), i + 3)
            if i % 2 == 0: f.who('sit', -1.0, -.62, .54, math.pi / 2, (0, -.5, 1.1), i)
        # the crowd: round the floor's middle; each stands on a jittered ring place and looks at the booth or a neighbour
        rng = random.Random(12); put = []
        while len(put) < 34:
            x, y = rng.uniform(DF[0] + .5, DF[1] - .5), rng.uniform(DF[2] + .5, DF[3] - .4)
            if any((x - a) ** 2 + (y - b) ** 2 < 1.10 ** 2 for a, b in put): 
                if rng.random() < .9985: continue
                break
            put.append((x, y))
        for i, (x, y) in enumerate(put): Fr(x, y, F + .012, math.pi + rng.uniform(-.9, .9)).who('dance', 0, 0, 0, 0, None, i)
        for x, y, a in ((11.7, 31, 1.4), (11.9, 32.4, .2), (-3.6, 28.4, -1.8), (-3.4, 40.8, -1.2), (12.2, 36.4, 1.9), (-4.4, 24.6, 3.0), (6.5, 25.6, 3.4), (2.0, 24.9, 2.8)): Fr(x, y, F, a).who('sway', 0, 0, 0, 0, None, int(x))
        # show lamps: moving heads on two trusses, washes, the ball and its pin spot
        for y in (30.2, 37.0):
            for dx, dz in ((-.14, 0), (.14, 0), (0, .24)): W.tube('steel_k', [(-3.4, y + dx, CH - .75 + dz), (11.4, y + dx, CH - .75 + dz)], .022, 8)
            for i in range(25): x = -3.4 + i * .6; W.cyl('steel_k', (x, y - .14, CH - .75), (x + .3, y, CH - .51), .008, 6); W.cyl('steel_k', (x + .3, y, CH - .51), (x + .6, y + .14, CH - .75), .008, 6); W.cyl('steel_k', (x, y - .14, CH - .75), (x + .3, y + .14, CH - .75), .008, 6)
            for x in (-3.0, 11.0): W.cyl('steel_k', (x, y, CH - .5), (x, y, CH), .02, 8)
            for x in (-2.4, 1.8, 6.2, 10.4): W.rig('head', x, y, CH - 1.16); W.r('dark', x - .15, y - .1, CH - .92, x + .15, y + .1, CH - .78, .02); [W.r('dark', x + s * .16 - .02, y - .05, CH - 1.2, x + s * .16 + .02, y + .05, CH - .85, .012) for s in (-1, 1)]
        for x, y in ((-2.6, 27.0), (10.6, 27.0), (-2.6, 40.2), (10.6, 40.2)): W.rig('par', x + (.6 if x < 0 else -.6), y, F + 3.9, 4 - x, -.0 - 3.0, -(33.6 - y))
        W.cyl('dark', (4, 33.6, CH - .9), (4, 33.6, CH), .015, 8); W.rig('ball', 4.0, 33.6, CH - 1.48, .55); W.rig('haze', 4.0, 44.0, F + .6)
        club_show()
        SHEL.append((CX0, CY0, 30, CY1, CH))
    # what the beat moves, in the plot's frame
    with zone('d'):
        n = 10; s = (DF[1] - DF[0]) / n
        for i in range(n):
            for j in range(n):
                x, y = DF[0] + i * s, DF[2] + j * s; W.r('tile%d' % ((i * 3 + j * 5 + (i * j) // 3) % 8), x + .022, y + .022, LOW, x + s - .022, y + s - .022, LOW + .014, .006)
        for i in range(24): W.r('eq%d' % i, -4.1 + i * .675, CY1 - .26, LOW + .92, -4.1 + i * .675 + .56, CY1 - .22, LOW + .92 + 3.5, .004)
        rings = [(4, 33.6, .5, 3.4, 0), (4, 33.6, .72, 2.3, 1), (4, 33.6, .95, 1.3, 2), (-.6, 30.6, .55, 1.0, 1), (8.6, 30.6, .55, 1.0, 1), (-.6, 36.6, .55, 1.0, 1), (8.6, 36.6, .55, 1.0, 1), (4, 28.9, .6, 1.3, 2), (4, 38.6, .6, 1.3, 2), (-.4, 41.6, .5, .9, 0), (8.4, 41.6, .5, .9, 0), (-6, 22, .5, 1.1, 0), (14, 22, .5, 1.1, 0), (4, 22, .5, 1.4, 1)]
        for x, y, d, R, k in rings: W.ring('ring%d' % k, x, y, CH - d, R, .026, 72, 8)
    with zone('c'):
        for x, y, d, R, k in rings: W.ring('dark', x, y, CH - d + .035, R, .02, 60, 6); [W.cyl('dark', (x + R * math.cos(a), y + R * math.sin(a), CH - d + .03), (x + R * math.cos(a), y + R * math.sin(a), CH), .003, 4) for a in (.5, .5 + TAU / 3, .5 + 2 * TAU / 3)]
    # ---- at the street: the rope, the two at the door, the queue
    with zone('p', 90):
        P = [(21.2, 6.2), (21.2, 8.0), (21.2, 9.8), (23.0, 9.8), (23.0, 8.0), (23.0, 6.2)]
        for x, y in P: W.lathe('bronze', [(.17, 0), (.17, .02), (.04, .05), (.022, .1), (.022, .92), (.04, .95), (.03, .99), (0, 1.0)], x, y, .18, 20); W.solid(x - .06, y - .06, 0, x + .06, y + .06, 1.1)
        for a, b in ((0, 1), (1, 2), (3, 4), (4, 5)): W.tube('rope_r', [(P[a][0] + (P[b][0] - P[a][0]) * i / 12, P[a][1] + (P[b][1] - P[a][1]) * i / 12, 1.08 - .22 * math.sin(math.pi * i / 12)) for i in range(13)], .022, 10)
        W.r('carpet_r', 23.2, 6.0, .18, 24.8, 11.4, .196, .004); 
        Fr(22.6, 10.75, .18, 0).who('bouncer', 0, 0, 0, .15, None, 0); Fr(25.5, 10.75, .18, 0).who('bouncer', 0, 0, 0, -.2, None, 1)
        for i in range(7): Fr(22.1 + .12 * math.sin(i * 2.1), 9.3 - i * .78, .18, math.pi).who('queue', 0, 0, 0, (.0, .5, -.5, 2.6, .2, -.3, .4)[i], None, i)
        lect = Fr(26.6, 10.2, .18, .2); lect.r('dark', -.25, -.2, 0, .25, .2, 1.1, .02); lect.r('screen_g', -.18, -.05, 1.1, .18, .12, 1.115, .004); lect.solid(-.25, -.2, 0, .25, .2, 1.1)
        W.rig('speaker', 24, 14.6, 1.6, 3)

# The top floor: the bar-restaurant EMBERLINE, its open kitchen, and the roof terrace that looks at the volcano.
def dining(f, x, y, r_, seats, k, cloth, people=(), top='walnut', z=0.0):
    (stamp(f, t_table_round(r_), x, y, z) if top == 'walnut' else stamp(f, t_table_stone(r_), x, y, z)); f.solid(x - r_ * .8, y - r_ * .8, z, x + r_ * .8, y + r_ * .8, z + .75)
    laid(f, x, y, z + .75, [s for i, s in enumerate(seats)], k, r_)
    for i, a in enumerate(seats):
        q = f.sub(x, y, z, a); d = r_ + .36; stamp(q, t_chair(cloth), 0, d); q.solid(-.18, d - .18, 0, .18, d + .2, .46)
        if i in people: q.who('dine', 0, d + .02, .53, 0, (.13, .30, .85), k + i)
def top_floor():
    with zone('t'):
        f = Fr(0, 0, UP)
        # ---- the bar: an island with rounded ends round a tower of bottles
        bx, by, L, R = 14.6, 31.0, 5.0, 1.9; n = 14
        def oval(r_, m=n): return [(bx + L / 2 + r_ * math.cos(a), by + r_ * math.sin(a)) for a in [-math.pi / 2 + math.pi * i / m for i in range(m + 1)]] + [(bx - L / 2 + r_ * math.cos(a), by + r_ * math.sin(a)) for a in [math.pi / 2 + math.pi * i / m for i in range(m + 1)]]
        def band(g, r0, r1, z0, z1):
            A, B = oval(r0), oval(r1); m = M.Mesh(); k = len(A)
            for i in range(k):
                j = (i + 1) % k; a, b, c, d = A[i], A[j], B[j], B[i]; m.quad((d[0], d[1], z0), (c[0], c[1], z0), (c[0], c[1], z1), (d[0], d[1], z1)); m.quad((b[0], b[1], z0), (a[0], a[1], z0), (a[0], a[1], z1), (b[0], b[1], z1)); m.quad((d[0], d[1], z1), (c[0], c[1], z1), (b[0], b[1], z1), (a[0], a[1], z1)); m.quad((a[0], a[1], z0), (b[0], b[1], z0), (c[0], c[1], z0), (d[0], d[1], z0))
            f.add(g, m)
        band('tile', R - .32, R, .1, 1.04); band('dark', R - .30, R - .06, 0, .1); band('marble', R - .42, R + .22, 1.04, 1.09); band('lamp_c', R + .004, R + .018, 1.0, 1.02)
        P = oval(R + .06, 10); f.tube('bronze', [(a, b, .22) for a, b in P], .02, 8, True)
        gap = 1
        for x0, y0, x1, y1 in ((bx - L / 2 - R, by - R, bx + L / 2 + R, by - R + .6), (bx - L / 2 - R, by + R - .6, bx + L / 2 + R, by + R), (bx - L / 2 - R - .1, by - R + .5, bx - L / 2 - R + .6, by + R - .5), (bx + L / 2 + R - .6, by - R + .5, bx + L / 2 + R + .1, by + R - .5)): f.solid(x0, y0, 0, x1, y1, 1.09)
        q = Fr(bx, by, UP)                                       # the tower: shelves both sides, lit panels, a bronze crown
        q.r('walnut', -L / 2, -.30, 0, L / 2, .30, .92, .02); q.r('marble', -L / 2 - .04, -.36, .92, L / 2 + .04, .36, .96, .01); q.r('lamp_a', -L / 2 + .06, -.012, 1.0, L / 2 - .06, .012, 2.86, .003); q.solid(-L / 2, -.36, 0, L / 2, .36, 3)
        for i in range(6): q.r('bronze', -L / 2 + i * L / 5 - .016, -.24, .96, -L / 2 + i * L / 5 + .016, .24, 2.9, .005)
        for r_ in range(4):
            z = 1.05 + r_ * .46; q.r('glass_s', -L / 2, -.24, z - .016, L / 2, .24, z, .003)
            for s in (0, math.pi): bottles(q.sub(0, 0, 0, s), -L / 2 + .08, L / 2 - .05, -.12, z, r_ * 13 + int(s) * 5)
        q.r('bronze', -L / 2 - .1, -.30, 2.9, L / 2 + .1, .30, 2.98, .02); band('bronze', R + .1, R + .34, 2.72, 2.80); band('lamp_c', R + .13, R + .31, 2.705, 2.72); [f.cyl('bronze', (a, b, 2.8), (a, b, 3.6), .008, 6) for a, b in oval(R + .22, 3)]
        for i in range(3): z = 2.32; [q.lathe('glass_t', [(.03, .0), (.036, -.05), (.03, -.09), (.004, -.12), (.004, -.18), (.03, -.186)], -1.6 + i * 1.6 + d * .1, s * (R - .1), 2.7, 12) for d in range(8) for s in (-1, 1)]
        for i in range(5):
            for s in (-1, 1): stamp(f, t_stool('leather'), bx - 2.4 + i * 1.2, by + s * (R + .62), 0, 0 if s > 0 else math.pi); f.solid(bx - 2.5 + i * 1.2, by + s * (R + .62) - .1, 0, bx - 2.3 + i * 1.2, by + s * (R + .62) + .1, .7)
            for s in (-1, 1):
                if (i, s) != (3, -1): f.sub(bx - 2.4 + i * 1.2, by + s * (R + .62), 0, 0 if s > 0 else math.pi).who('dine', 0, 0, .85, 0, (.12, -.5, 1.17), i); stamp(f, t_tumbler(i) if i % 2 else t_wine(True), bx - 2.4 + i * 1.2 - s * .12, by + s * (R + .02), 1.09)
        for i, (x, s) in enumerate(((-1.3, 1), (1.3, 1), (-1.3, -1), (1.3, -1))): g = q.sub(x, -s * 1.06, 0, 0 if s > 0 else math.pi); barman(g, 0, 0, i); beer_tap(g, -.8, -.56, 1.09)
        [q.lathe('chrome', [(.04, 1.09), (.045, 1.21), (.03, 1.27), (0, 1.30)], x, y, 0, 16) for x, y in ((-.6, -1.75), (1.7, 1.75))]
        for i in range(4): pendant(f, bx - 2.7 + i * 1.8, by - R - .1, 2.05, 3.6, 0); pendant(f, bx - 2.7 + i * 1.8, by + R + .1, 2.05, 3.6, 0); 
        for x, y in ((bx - 2, by - 2.6), (bx + 2, by - 2.6), (bx, by + 2.6)): f.lamp(x, y, 2.6, .6)
        # ---- the open kitchen along the north: the pass, ovens, hoods, pans
        k = Fr(12.0, 46.0, UP); KL = 26.0
        k.r('tile', -KL / 2, -.36, 0, KL / 2, .0, 1.04, .015); k.r('marble', -KL / 2 - .05, -.46, 1.04, KL / 2 + .05, .3, 1.09, .012); k.solid(-KL / 2, -.42, 0, KL / 2, .28, 1.09); k.r('steel', -KL / 2, -.10, 1.62, KL / 2, .26, 1.65, .006); [k.cyl('steel', (x, .08, 1.09), (x, .08, 1.62), .014, 8) for x in [-13 + 2.6 * i for i in range(11)]]; k.r('lamp_c', -KL / 2 + .1, .04, 1.605, KL / 2 - .1, .10, 1.62, .003)
        for i in range(14): stamp(k, t_plate(i % 8), -11.6 + i * 1.75, -.16, 1.09, i); stamp(k, t_plate(-1), -11.0 + i * 1.75, .1, 1.65); [stamp(k, t_plate(-1), -11.0 + i * 1.75, .1, 1.65 + .012 * j) for j in range(1, 6)]
        q = k.sub(0, 3.27); wall('tile', 'tile', 29.1, 49.30, -1.0, 49.30, UP + .9, UP + 3.55, .02, False); q.r('steel', -12.8, -.72, 0, 12.8, -.02, .90, .01); q.r('steel', -12.8, -.74, .88, 12.8, 0, .92, .006); q.solid(-12.8, -.72, 0, 12.8, 0, .92)
        for i in range(4):
            x = -9.6 + i * 6.2; q.r('dark', x - .9, -.68, .92, x + .9, -.08, .95, .008); [q.ring('dark', x - .6 + (j % 3) * .6, -.52 + (j // 3) * .3, .955, .10, .008, 18, 6) for j in range(6)]; q.r('hole', x - .8, -.735, .2, x + .8, -.72, .7, .01); q.tube('steel', [(x - .7, -.77, .76), (x + .7, -.77, .76)], .012, 8)
            m = M.Mesh(); A, B = [(x - 1.2, -.9), (x + 1.2, -.9), (x + 1.2, 0), (x - 1.2, 0)], [(x - .5, -.45), (x + .5, -.45), (x + .5, 0), (x - .5, 0)]
            for j in range(4): a, b, c, d = A[j], A[(j + 1) % 4], B[(j + 1) % 4], B[j]; m.quad((a[0], a[1], 2.1), (b[0], b[1], 2.1), (c[0], c[1], 2.7), (d[0], d[1], 2.7))
            q.add('copper', m); q.b('copper', x - .5, -.45, 2.7, x + .5, 0, 3.58); q.quad('dark', (x - 1.2, 0, 2.1), (x + 1.2, 0, 2.1), (x + 1.2, -.9, 2.1), (x - 1.2, -.9, 2.1)); q.r('lamp_c', x - .4, -.5, 2.085, x + .4, -.4, 2.098, .003)
            for j, (dx, r_) in enumerate(((-.6, .13), (0, .15), (.6, .11))): q.lathe('copper' if j % 2 else 'steel', [(0, .965), (r_ * .85, .965), (r_, .975), (r_ * 1.03, 1.06), (r_ * .98, 1.06), (r_ * .9, .99)], x + dx, -.5 + .15 * (j % 2), 0, 24); q.cyl('dark', (x + dx + r_, -.5 + .15 * (j % 2), 1.05), (x + dx + r_ + .2, -.56, 1.09), .011, 8)
            for j in range(6): q.lathe('copper', [(0, 0), (.10, .005), (.115, .07)], x + 1.5 + j * .3, -.1, 1.7 - .02 * (j % 3), 20) if j < 8 and x < 9 else None
        q.r('dark', 1.6, -.9, .92, 3.4, -.02, 2.2, .06, 3)       # the wood oven
        q.r('hole', 2.0, -.915, 1.15, 3.0, -.895, 1.65, .12, 4); q.r('flame_o', 2.1, -.92, 1.18, 2.9, -.912, 1.32, .05, 3)
        for x, r_ in ((-9.4, 'tap'), (-3.2, 'chef'), (3.2, 'chef'), (9.2, 'chef')): q.sub(x, -1.25).who(r_, 0, 0, 0, math.pi, None)
        for x in (-7.0, 0.5, 8.0): k.sub(x, 1.0).who('chef', 0, 0, 0, 0, None)
        for i in range(5): f.lamp(1 + i * 5.6, 47.6, 3.2, .55)
        for i in range(13): pendant(f, 0 + i * 2.0, 45.8, 2.15, 3.6, 0)
        neon(Fr(12, 45.4, UP), 'neon_o', 'EMBERLINE', .55, 0, 0, 2.85, .013); f.r('dark', 8.9, 45.42, 2.8, 15.1, 45.45, 2.83, .004); [f.cyl('dark', (x, 45.44, 2.8), (x, 45.44, 3.6), .008, 6) for x in (9.2, 14.8)]
        # ---- tables: booths along the south glass, rounds between, a long table, lounge chairs in the west
        for i in range(7):
            x = -4.6 + i * 4.9 
            if x > 28: break
            if i == 1: continue                                  # (the stair comes up here)
            for s in (-1, 1): booth(f.sub(x + s * 1.18, 18.9, 0, -s * math.pi / 2), 1.9, 'velvet_g', .6, 1.2)
            f.r('walnut', x - .42, 18.05, .72, x + .42, 19.75, .765, .015); f.cyl('dark', (x, 18.9, 0), (x, 18.9, .72), .05, 14); f.lathe('dark', [(.3, 0), (.3, .015), (.05, .03)], x, 18.9, 0, 24); f.solid(x - .42, 18.05, 0, x + .42, 19.75, .765); pendant(f, x, 18.9, 1.85, 3.6, 2)
            for s in (-1, 1):
                for j, y in enumerate((18.5, 19.3)): q = f.sub(x + s * .22, y, .765, -s * math.pi / 2); stamp(q, t_plate((i * 3 + j + (s > 0) * 2) % 8)); stamp(q, t_cutlery()); stamp(q, t_wine((i + j) % 2 == 0), -.12, -.14)
                if (i + (s > 0)) % 3 != 2: f.sub(x + s * 1.18, 18.9, 0, -s * math.pi / 2).who('dine', .4 if i % 2 else -.4, -.36, .54, 0, ((.4 if i % 2 else -.4) + .12, -1.02, .87), i)
            stamp(f, t_candle(), x, 18.9, .765); f.lamp(x, 18.9, 1.8, .45) if i % 2 == 0 else None
        T = [(24.6, 23.6, 4), (24.95, 28.2, 4), (24.6, 32.8, 4), (24.6, 37.4, 4), (20.0, 23.4, 3), (15.2, 23.4, 4), (10.0, 23.4, 3), (6.2, 27.6, 4), (6.2, 32.4, 4), (6.2, 37.2, 4), (10.6, 39.6, 3), (15.4, 39.8, 4), (20.2, 39.6, 3),
             (21.8, 25.9, 3), (21.8, 30.4, 3), (21.8, 35.1, 4), (8.4, 35.0, 3), (17.8, 41.9, 4), (13.0, 41.8, 3), (2.6, 40.4, 4)]
        for i, (x, y, m) in enumerate(T): dining(f, x, y, .48, [.4 + i + TAU * j / m for j in range(m)], i, ('cloth_t', 'cloth_o', 'cloth_g')[i % 3], ((0, 2), (0, 1, 2), (), (1, 2), (0, 2))[i % 5]); pendant(f, x, y, 1.95, 3.6, 1); f.lamp(x, y, 1.9, .4) if i % 3 == 0 else None
        for x, y, c, a in [(px + 1.25 * math.sin(b), py - 1.25 * math.cos(b), c, b + math.pi) for px, py, b0 in ((-6.9, 25.3, .5), (-7.0, 38.9, 1.1)) for b, c in ((b0, 'leather'), (b0 + 2.1, 'cloth_t'), (b0 + 4.2, 'cloth_o'))]: stamp(f, t_lounge(c), x, y, 0, a); f.solid(x - .36, y - .36, 0, x + .36, y + .36, .46)
        for x, y in ((-6.9, 25.3), (-7.0, 38.9)): _lt(f, x, y); f.solid(x - .36, y - .36, 0, x + .36, y + .36, .43)
        f.add('rug', M.placed(M.rbox(M.Mesh(), (-2.2, -1.9, 0), (2.2, 1.9, .012), .005, 1), (-6.9, 25.2, 0))); f.add('rug', M.placed(M.rbox(M.Mesh(), (-2.2, -1.9, 0), (2.2, 1.9, .012), .005, 1), (-7.0, 39.0, 0)))
        for i, (x, y) in enumerate(((-10.2, 21), (-10.2, 28.6), (-10.2, 36.2), (-10.2, 43), (28.6, 21), (28.6, 30.5), (28.6, 40), (4.4, 24.2), (-1.0, 30.0))): stamp(f, t_plant(i), x, y, 0, i); f.solid(x - .2, y - .2, 0, x + .2, y + .2, 1)
        for x0, y0, x1, y1 in ((20.9, 22.2, 26.4, 38.8), (4.4, 26.2, 7.8, 38.8)): f.add('rug', M.rbox(M.Mesh(), (x0, y0, 0), (x1, y1, .010), .004, 1))
        for i, (x, y, a) in enumerate(((3.72, 26.2, 1), (3.72, 32.0, 1), (17.6, 24.6, 0), (12.6, 24.6, 0), (22.6, 40.6, 0))):      # low screens of timber with plants between the tables
            w, d = (.56, 2.6) if a else (2.6, .56); f.r('walnut', x - w / 2, y - d / 2, 0, x + w / 2, y + d / 2, .62, .012); f.r('soil', x - w / 2 + .03, y - d / 2 + .03, .6, x + w / 2 - .03, y + d / 2 - .03, .625, .004)
            f.solid(x - w / 2, y - d / 2, 0, x + w / 2, y + d / 2, 1.2); [stamp(f.sub(0, 0, .16), t_plant(i * 4 + j), x + (0 if a else -.95 + j * .63), y + (-.95 + j * .63 if a else 0), 0, i + j * 1.7) for j in range(4)]
        # a slatted timber ceiling over the rounds, a green wall by the stair
        for i in range(60): f.r('walnut', 3.4 + i * .42, 21.6, 3.40, 3.46 + i * .42, 42.6, 3.55, .008)
        for i, (x, y, z, r_) in enumerate(((20.2, 27.4, 0, 1), (12.4, 26.4, 0, 2), (3.6, 34.8, 0, 3))): Fr(x, y, UP, i * 1.9).who('waiter', 0, 0, 0, 0, None, i)
        # ---- THE ROOF TERRACE
        for x, y in ((-28.4, 21.0), (-20.0, 24.0), (-28.4, 33.0)): fire_pit(f, x, y)
        for i, (x, y) in enumerate(((-15.4, 18.2), (-15.4, 38.6), (-20.4, 41.0), (-15.4, 44.6), (-20.4, 46.4), (-25.6, 42.6), (-25.6, 47.0), (-31.0, 45.0))):
            stamp(f, t_table_round(.45), x, y); f.solid(x - .36, y - .36, 0, x + .36, y + .36, .75); S = [.7 + i + TAU * j / 3 for j in range(3)]; laid(f, x, y, .75, S, i)
            for j, a in enumerate(S):
                q = f.sub(x, y, 0, a); stamp(q, t_chair_out(), 0, .82); q.solid(-.16, .66, 0, .16, .98, .46)
                if j < (2, 0, 2, 1, 2, 0, 2, 1)[i]: q.who('dine', 0, .82, .53, 0, (.13, .28, .85), i + j)
        q = Fr(-20.6, 34.2, UP, 0)                              # the terrace's own bar under a timber roof
        q.r('tile', -2.6, -.3, 0, 2.6, .3, 1.04, .02); q.r('oak', -2.75, -.45, 1.04, 2.75, .4, 1.10, .015); q.solid(-2.7, -.42, 0, 2.7, .38, 1.1); [q.r('oak', sx * 2.8 - .06, y - .06, 0, sx * 2.8 + .06, y + .06, 2.7, .01) for sx in (-1, 1) for y in (-.6, 2.2)]; [q.r('oak', -3.2, -.95 + i * .32, 2.7, 3.2, -.85 + i * .32, 2.82, .01) for i in range(11)]; [q.r('oak', x - .05, -.9, 2.58, x + .05, 2.5, 2.7, .01) for x in (-2.8, 0, 2.8)]
        q.r('walnut', -2.5, 1.7, 0, 2.5, 2.1, 1.0, .015); [(q.r('oak', -2.5, 1.95, z - .03, 2.5, 2.15, z, .006), bottles(q, -2.4, 2.4, 2.05, z, int(z * 9))) for z in (1.3, 1.75, 2.15)]; q.solid(-2.5, 1.7, 0, 2.5, 2.15, 2.4); barman(q, -.5, .74, 1); beer_tap(q, -1.3, .2, 1.1); [pendant(q, x, -.1, 1.95, 2.6, 2) for x in (-1.8, 0, 1.8)]; f.lamp(-20.6, 34.0, 2.3, .6)
        for i in range(4): stamp(q, t_stool('leather'), -1.8 + 1.2 * i, -.98, 0, math.pi); q.sub(-1.8 + 1.2 * i, -.98, 0, math.pi).who('dine', 0, 0, .85, 0, (0, -.52, 1.18), i) 
        # strings of bulbs from posts to the building
        posts = [(-33.2, y) for y in (17, 27, 37, 47)] + [(-22.2, 14.4), (-22.2, 50.2)]
        for x, y in posts: f.cyl('dark', (x, y, 0), (x, y, 3.9), .035, 12); f.solid(x - .05, y - .05, 0, x + .05, y + .05, 3.9)
        runs = [((-33.2, y, 3.85), (UX0, y2, 3.5)) for y, y2 in ((17, 18), (17, 27), (27, 27), (27, 37), (37, 37), (37, 47), (47, 48))] + [((-22.2, 14.4, 3.85), (-22.2, 50.2, 3.85))]
        for i, (a, b) in enumerate(runs):
            n = 26; pts = [tuple(a[q] + (b[q] - a[q]) * j / n - (1.1 * math.sin(math.pi * j / n) if q == 2 else 0) for q in range(3)) for j in range(n + 1)]; f.tube('dark', pts, .006, 5)
            for p in pts[1:-1]: f.lathe('dark', [(.014, -.05), (.014, 0)], p[0], p[1], p[2], 8); f.ball('bulb', p[0], p[1], p[2] - .08, .032, seg=8, rings=5)
        for x, y in ((-29, 20), (-29, 32), (-18, 21), (-17, 42), (-27, 45)): f.lamp(x, y, 2.6, .35)
        for x0, y0, x1, y1 in ((-33.8, 15.2, -33.0, 26.0), (-33.8, 28.0, -33.0, 36.0), (-32, 49.0, -24, 49.8), (-20, 49.0, -12, 49.8), (-13.4, 24.6, -12.4, 30.6), (-13.4, 34.6, -12.4, 37.4)): f.r('render_d', x0, y0, 0, x1, y1, .55, .03, 3); f.r('soil', x0 + .06, y0 + .06, .4, x1 - .06, y1 - .06, .5, .01); f.solid(x0, y0, 0, x1, y1, .55); planter(x0 + .1, y0 + .1, x1 - .1, y1 - .1, UP + .5)
        for x, y, a in ((-31.6, 26.9, -1.2), (-24.8, 15.6, 0), (-12.2, 15.6, .2)): Fr(x, y, UP, a).who('view', 0, 0, 0, 0, None)
        W.rig('speaker', -20.6, 36.2, UP + 2.4, 2); W.rig('speaker', 14.6, 31, UP + 2.9, 2); W.rig('speaker', -22.4, 24.0, 4.6, 1); W.rig('speaker', 11, 26, 4.6, 1)


def _lt(f, x, y): stamp(f, t_table_stone(.42), x, y, -.32); stamp(f, t_wine(True), x + .1, y, .43); stamp(f, t_tumbler(2), x - .14, y + .08, .43); stamp(f, t_candle(), x, y - .15, .43)
def fire_pit(f, x, y):
    """Sofas round a bowl of fire in black stone."""
    q = f.sub(x, y); q.lathe('stone_k', [(.62, 0), (.68, .30), (.68, .40), (.46, .40), (.40, .30), (0, .28)], seg=40); rng = random.Random(int(x * 3)); [q.ball('lava', .36 * rng.random() ** .5 * math.cos(a), .36 * rng.random() ** .5 * math.sin(a), .32, .05, .045, .035, 8, 6) for a in [TAU * i / 26 for i in range(26)]]
    q.solid(-.6, -.6, 0, .6, .6, .4); RIG.append('fire %.3f %.3f %.3f' % (x, UP + .38, -y)); q.lamp(0, 0, .9, .7)
    for i, (a, L, c) in enumerate(((0, 2.2, 'boucle'), (math.pi / 2, 2.2, 'boucle'), (math.pi, 2.2, 'boucle'))):
        g = q.sub(0, 0, 0, a); stamp(g, t_sofa(c, L), 0, 1.75); g.solid(-L / 2, 1.33, 0, L / 2, 2.2, .46); g.solid(-L / 2, 1.97, 0, L / 2, 2.2, .78)
        for j, d in enumerate((-.45, .5)):
            if (i + j + int(-x)) % 3: g.who('dine' if j else 'sit', d, 1.52, .54, 0, (d * .5, .9, .6), i + j)
    stamp(q, t_table_round(.3), 1.15, .95, -.25); stamp(q, t_tumbler(0), 1.15, .95, .5)

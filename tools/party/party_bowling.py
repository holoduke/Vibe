# The ground floor: twelve lanes, the desk with the shoes, the arcade, the pool room.
FOUL, HEAD = 28.6, 28.6 + 18.288                                # the foul line; the head pin
PAIRS = [-31.25 + 3.5 * i for i in range(6)]                    # the middles of the lane pairs
LANES = [c + s * .868 for c in PAIRS for s in (-1, 1)]
LW = 1.066 / 2


def bowling():
    zlit = FL
    with zone('b'):
        woodv = lambda p, n: (p[0], -p[1] / 6.0)
        # the approach, one sheet of boards; the lanes, their gutters, the caps between
        W.r('lane', BX0 + .4, 24.0, FL - .04, -11.6, FOUL, FL + .004, .004, 1, woodv); 
        W.r('hole', BX0 + .4, FOUL - .012, FL, -11.6, FOUL + .012, FL + .0055, .001, 1)
        for i, x in enumerate(LANES):
            W.r('lane_l', x - LW, FOUL + .012, FL - .10, x + LW, HEAD + 1.0, FL + .004, .004, 1, woodv)
            for s in (-1, 1):                                    # a gutter: half round
                m = M.Mesh(); gx = x + s * (LW + .1175); n = 10
                for k in range(n):
                    a0, a1 = math.pi + math.pi * k / n, math.pi + math.pi * (k + 1) / n; P = lambda a, y: (gx + .1175 * math.cos(a), y, FL + .0 + .085 * math.sin(a)); N = lambda a: (-math.cos(a), 0, -math.sin(a))
                    m.quad(P(a0, HEAD + 1.0), P(a0, FOUL), P(a1, FOUL), P(a1, HEAD + 1.0), n=[N(a0), N(a0), N(a1), N(a1)])
                W.add('gutter', m); W.r('neon_b' if (i // 2) % 2 else 'neon_v', gx + s * .121 - .006, FOUL + .3, FL - .004, gx + s * .121 + .006, HEAD - .4, FL + .008, .002)
            for k, (dx, dy) in enumerate([(-.44, 3.7), (-.33, 3.95), (-.22, 4.2), (-.11, 4.45), (0, 4.7), (.11, 4.45), (.22, 4.2), (.33, 3.95), (.44, 3.7)]):      # the arrows
                y = FOUL + dy; m = M.Mesh(); m.tri((x + dx - .016, y, FL + .0052), (x + dx + .016, y, FL + .0052), (x + dx, y + .15, FL + .0052)); W.add('inlay', m)
            for k in range(10):
                if k in (4, 5): continue
                W.lathe('inlay', [(.0095, 0), (0, .0003)], x - .44 + k * .0978, FOUL + 2.0, FL + .0047, 12)
            for k in range(7):
                for y in (FOUL - .1, FOUL - 3.6): W.lathe('inlay', [(.012, 0), (0, .0003)], x - .39 + k * .13, y, FL + .0047, 12)
            # the pin deck's box: side walls, light from above, the pit's curtain
            for s in (-1, 1): W.r('white', x + s * .768 - .035, HEAD - .55, FL - .1, x + s * .768 + .035, HEAD + 1.0, FL + .62, .008)
            W.r('lamp_p', x - .6, HEAD - .50, FL + 1.42, x + .6, HEAD - .42, FL + 1.5, .01); W.r('curtain', x - .77, HEAD + 1.75, FL - .5, x + .77, HEAD + 1.8, FL + 1.1, .01); W.r('hole', x - .77, HEAD + 1.0, FL - .5, x + .77, HEAD + 1.8, FL - .45, .004)
            RIG.append('lane %.3f %.3f %.3f' % (x, FL + .005, -FOUL))
        for i in range(13):                                      # the caps: between a pair's lanes and between pairs
            x = PAIRS[0] - 1.75 + 1.75 * i; hw = .10 if i % 2 else .114
            W.r('cap', x - hw, FOUL, FL - .08, x + hw, HEAD + 1.0, FL + .035, .02, 3)
        W.r('dark', BX0 + .4, FOUL, FL - .2, PAIRS[0] - 1.75, 49.6, FL + .03, .01); W.r('dark', PAIRS[5] + 1.75, FOUL, FL - .2, -11.3, 49.6, FL + .03, .01)
        # the masking wall with the painting over the pins
        x0, x1 = BX0 + .4, -11.3
        W.r('dark', x0, HEAD - .62, FL + 1.1, x1, HEAD - .50, FL + 1.24, .02); W.r('neon_o', x0, HEAD - .66, FL + 1.12, x1, HEAD - .63, FL + 1.16, .006)
        mid = (x0 + x1) / 2; hh = 3.72; wide = hh * 2.33; pic(W, 'mural_lit', mid - wide / 2, mid + wide / 2, FL + 1.24, FL + 1.24 + hh, HEAD - .56, (0, 0, 1, 1755 / A4))
        for s in (-1, 1): a, b = sorted((mid + s * wide / 2, x0 if s < 0 else x1)); f_ = (b - a) / wide; pic(W, 'mural_lit', a, b, FL + 1.24, FL + 1.24 + hh, HEAD - .56, (f_, 0, 0, 1755 / A4) if s < 0 else (1, 0, 1 - f_, 1755 / A4))
        for s in (-1, 1): W.r('bronze', mid + s * wide / 2 - .03, HEAD - .60, FL + 1.24, mid + s * wide / 2 + .03, HEAD - .54, FL + 1.24 + hh, .008)
        W.solid(x0, HEAD - .65, FL + .75, x1, 49.6, 5.3); W.solid(x0, HEAD + 1.6, FL, x1, 49.6, 5.3)
        for x in [PAIRS[0] - 1.75 + 3.5 * i for i in range(7)]: W.solid(x - .1, FOUL + .2, FL, x + .1, HEAD, FL + .06)
        # side walls: slats of walnut with neon between
        for i in range(24):
            y = 20.0 + i * 1.12
            for xx, s in ((BX0 + .42, 1), (-11.32, -1)):
                if s < 0 and y < 25.2 or (s > 0 and y < 25.6): continue
                W.r('walnut', xx - .03, y, FL + .4, xx + .05, y + .5, 4.9, .012)
                if i % 3 == 0: W.r(('neon_v', 'neon_o', 'neon_b')[(i // 3) % 3], xx + s * .03, y + .78, FL + .6, xx + s * .055, y + .81, 4.6, .005)
        # the ceiling: baffles across, long lamps along each pair
        for i in range(14): W.r('wall_d', x0, 24.4 + i * 1.62, 4.72, x1, 24.52 + i * 1.62, 5.28, .01)
        for c in PAIRS: W.r('neon_v', c - .02, 29, 4.68, c + .02, HEAD - 1.2, 4.72, .006); W.r('neon_b', c + 1.73, 29, 4.68, c + 1.77, HEAD - 1.2, 4.72, .006)
        for i in range(3): W.lamp(-30.5 + i * 7.9, 26.4, 4.6, .55); W.lamp(-30.5 + i * 7.9, 18.4, 4.6, .55); W.lamp(-30.5 + i * 7.9, 45.2, 4.2, .75); W.lamp(-30.5 + i * 7.9, 36.4, 4.6, .35)
        # ball returns, monitors, the players' corners
        for k, c in enumerate(PAIRS):
            f = Fr(c, 24.6, FL); f.r('dark', -.28, -1.1, 0, .28, 1.05, .34, .10, 4); f.r('chrome', -.30, -1.12, .30, .30, 1.07, .36, .03, 3); f.r('dark', -.33, .70, .30, .33, 1.35, .74, .13, 5); f.r('neon_v', -.2, .695, .5, .2, .705, .52, .003); f.r('hole', -.13, .69, .40, .13, .72, .60, .03); f.solid(-.33, -1.1, 0, .33, 1.35, .72)
            for s in (-1, 1): f.tube('chrome', [(s * .22, -1.02, .44), (s * .22, .72, .44)], .013, 8)
            for i in range(7): s = -1 if i % 2 else 1; ball_with_holes(f, 'ball_' + 'abcdab'[(i + k) % 6], s * .115, -.93 + .235 * i, .47)
            f.rig('returns', 0, .4, .5)
            for s in (-1, 1):                                    # the screens over the approach
                q = Fr(c + s * .87, 25.2, 3.25); q.r('dark', -.80, -.04, 0, .80, .05, .92, .02); q.cyl('dark', (0, 0, .9), (0, 0, 2.03), .025, 10); q.quad('screen', (-.77, -.043, .03), (.77, -.043, .03), (.77, -.043, .89), (-.77, -.043, .89))
                text(q, 'scr_w', 'LANE %d' % (k * 2 + (1 if s < 0 else 2)), .12, 0, -.046, .74)
                for r_, nm in enumerate((('MIRA', 'JONAS', 'TESS'), ('OTTO', 'LENA', 'BRAM'), ('IVO', 'SOFIE', 'NOOR'), ('FINN', 'ADA', 'LUCA'))[(k * 2 + (s > 0)) % 4]):
                    z = .52 - r_ * .2; q.r('scr_b' if r_ else 'scr_o', -.74, -.0455, z - .04, .74, -.0445, z + .13, .001, 1); text(q, 'scr_w', nm, .085, -.55, -.047, z + .012)
                    for j in range(8): text(q, 'scr_w', '%d' % ((37 * (k + 1) * (j + 2) + r_ * 11 + (s > 0) * 7) % 9 + 1) if (j + r_ + k) % 5 else 'X', .075, -.27 + j * .10, -.047, z + .015)
                    text(q, 'scr_y', str(68 + (k * 31 + r_ * 23 + (s > 0) * 17) % 90), .09, .62, -.047, z + .012)
            g = Fr(c, 21.4, FL)                                  # two benches face each other over a table, open to the lanes
            for s in (-1, 1): booth(g.sub(s * 1.40, .1, 0, -s * math.pi / 2), 2.5, 'velvet', .62, .95)
            stamp(g, t_table_round(.42), 0, .1); g.solid(-.4, -.3, 0, .4, .5, .75); stamp(g, t_beer(), .16, .2, .75); stamp(g, t_beer(), -.2, .02, .75); stamp(g, t_plate(0 if k % 2 else 1), .05, -.15, .75); stamp(g, t_tumbler(k), -.12, .3, .75)
            pendant(g, 0, .1, 2.15, 4.99, 0)
            for s in (-1, 1):
                if (k + (s > 0)) % 4 != 3: g.sub(s * 1.40, .1, 0, -s * math.pi / 2).who('watch', .5 if k % 2 else -.45, -.36, .54, 0, (0, -1.0, .8), k)
        # racks of house balls along the concourse's glass and between the corners
        for x in (-32.4, -28.9, -25.4, -21.9, -18.4):
            f = Fr(x + .0, 15.0, FL, math.pi)
            for z in (.28, .62, .96):
                for y in (-.07, .07): f.tube('chrome', [(-1.15, y, z + .02), (1.15, y, z + .02)], .012, 8)
                for i in range(9): ball_with_holes(f, 'ball_' + 'abcd'[(i * 3 + int(z * 10)) % 4], -1.0 + i * .25, 0, z + .115)
            for sx in (-1.17, 1.17): f.r('walnut', sx - .02, -.15, 0, sx + .02, .15, 1.2, .01)
            f.solid(-1.2, -.16, 0, 1.2, .16, 1.2)
        neon(Fr(-22.4, 19.4, 0), 'neon_o', 'strike a light', .55, 0, 0, 4.0, .012); W.r('dark', -26.2, 19.42, 4.5, -18.6, 19.45, 4.53, .004)
        # the bowlers: a pair a lane on eight lanes; the throw is played by the lane's clock (engine/party_centre.h)
        for i, x in enumerate(LANES):
            if i in (4, 5, 9): continue                          # (free lanes: the player's)
            Fr(x - .22, FOUL - 1.0, FL, math.pi).who('bowl', 0, 0, .005, 0, None, i, 0)
            Fr(x + (.55 if i % 2 else -.55), 23.0, FL, math.pi).who('bowl', 0, 0, .0, .3 if i % 2 else -.3, None, i, 1)


def ground_floor():
    with zone('l'):
        # inner walls
        wall('wall_d', 'wall_d', -11.0, 25.0, -11.0, 49.6, FL, 5.3, .16); wall('render', 'render', -11.0, 28.4, 3.2, 28.4, FL, 5.3, .16); wall('wall_d', 'render', 3.2, 28.0, 3.2, 34.0, FL, 5.3, .16); wall('render', 'wall_d', -11.0, 34.0, 5.0, 34.0, FL, 5.3, .16) 
        wall('wall_d', 'wall_d', 18.0, 14.1, 18.0, 49.6, FL, 5.3, .2); wall('wall_d', 'wall_d', 5.0, 28.0, 3.2, 28.0, FL, 5.3, .16)
        # ---- the lobby: the desk, a wall of shoes behind it
        f = Fr(-6.0, 25.6, FL); L = 7.2
        f.r('walnut', -L / 2, -.35, .1, L / 2, .35, 1.02, .02); f.r('stone_k', -L / 2 - .06, -.45, 1.02, L / 2 + .06, .4, 1.08, .012); f.r('dark', -L / 2 + .05, -.30, 0, L / 2 - .05, .3, .1, .005); f.r('neon_o', -L / 2 + .02, -.358, .11, L / 2 - .02, -.348, .13, .003); f.solid(-L / 2, -.4, 0, L / 2, .38, 1.08)
        for i in range(36): f.r('walnut', -L / 2 + .04 + i * .2, -.385, .16, -L / 2 + .16 + i * .2, -.34, .98, .012)
        for x in (-2.2, 1.2): f.r('dark', x - .2, -.05, 1.24, x + .2, -.02, 1.5, .008); f.quad('screen_g', (x + .18, -.018, 1.26), (x - .18, -.018, 1.26), (x - .18, -.018, 1.48), (x + .18, -.018, 1.48)); f.r('dark', x - .03, -.06, 1.08, x + .03, 0, 1.26, .006); f.who('clerk', x, .75, 0, 0, (x, -.6, 1.5))
        g = Fr(-5.9, 28.36, FL)
        g.r('dark', -4.4, -.32, .3, 4.4, 0, .34, .004)
        for r_ in range(8):
            z = .3 + r_ * .34; g.r('oak', -4.4, -.32, z, 4.4, 0, z + .022, .004)
            for i in range(28): 
                if (i * 7 + r_ * 5) % 11: stamp(g, t_shoes((i + r_) % 3), -4.22 + i * .312, -.17, z + .022)
        for x in [-4.4 + .977 * i for i in range(10)]: g.r('oak', x - .011, -.32, .3, x + .011, 0, 3.05, .003)
        g.solid(-4.4, -.32, 0, 4.4, 0, 3.1); neon(g, 'neon_w', 'SHOES', .5, -2.6, -.1, 3.45, .014); neon(g, 'neon_o', 'LANES', .5, 2.4, -.1, 3.45, .014)
        for x in (-8.8, -6.0, -3.2): pendant(W, x, 25.4, 2.5, 5.29, 1); W.lamp(x, 24.8, 2.4, .5)
        for x, y in ((-7.5, 18), (-1.8, 16.2)): 
            f = Fr(x, y, 0)
            f.ring('lamp_c', 0, 0, 4.45, 1.0, .03, 56, 8); f.ring('bronze', 0, 0, 4.49, 1.0, .035, 56, 8); [f.cyl('dark', (math.cos(a), math.sin(a), 4.5), (0, 0, 5.29), .003, 5) for a in (0, TAU / 3, 2 * TAU / 3)]; W.lamp(x, y, 4.2, .8)
        stamp(W, t_sofa('boucle', 2.4), -7.2, 22.3, FL, 0); stamp(W, t_lounge('leather'), -5.4, 20.7, FL, -math.pi / 2); W.solid(-5.8, 20.3, FL, -5.0, 21.1, FL + .6); W.solid(-7.55, 20.25, FL, -6.85, 20.95, FL + .45); stamp(W, t_table_stone(.45), -7.2, 20.6, FL - .3); W.solid(-8.4, 21.85, FL, -6.0, 22.75, FL + .7)
        for x, y, k in ((-10.4, 15.0, 1), (4.3, 15.0, 2), (-10.3, 22.6, 3), (4.5, 27.4, 4)): stamp(W, t_plant(k), x, y, FL, k); W.solid(x - .2, y - .2, FL, x + .2, y + .2, FL + 1)
        # the stair, its light, what stands under it
        stair(ST[0], ST[1], ST[2], ST[3], FL, UP, 'oak_floor', 'bronze', (True, True), 'lamp_c'); wall('walnut', 'walnut', ST[0] - .02, 27.6, ST[0] - .02, 23.0, FL, 2.8, .05); wall('walnut', 'walnut', ST[1] + .02, 23.0, ST[1] + .02, 27.6, FL, 2.8, .05); wall('walnut', 'walnut', ST[0], 23.0, ST[1], 23.0, FL, 2.8, .05)
        for x, y, a, word, g_ in ((-10.96, 17.8, math.pi / 2, 'bowling', 'neon_o'), (5.0, 16.4, -math.pi / 2, 'arcade & pool', 'neon_v')):      # signs over the two ways out of the lobby
            q = Fr(x, y, 0, a); q.r('dark', -1.75, .02, 3.35, 1.75, .08, 4.05, .015); neon(q, g_, word, .42, 0, 0, 3.57, .012); [q.cyl('dark', (s * 1.5, .05, 4.04), (s * 1.5, .05, 5.29), .008, 8) for s in (-1, 1)]
        for i, k in enumerate((1, 2, 5)): f = Fr(-9.2 + i * 3.0, 34.17, FL, math.pi); f.r('bronze', -.66, -.04, 1.2, .66, 0, 2.52, .01); pic(f, 'cells', -.62, .62, 1.24, 2.48, -.044, cell_uv(k))
        # ---- the arcade
        games = (9, 10, 11, 13, 14, 16)
        for i in range(12): cabinet(Fr(17.45, 16.0 + i * 1.12, FL, -math.pi / 2), games[i % 6], i, i in (1, 4, 6))
        for i in range(4): cabinet(Fr(8.95, 20.4 + i * 1.1, FL, -math.pi / 2), games[(i + 2) % 6], 20 + i, i == 2); cabinet(Fr(9.65, 20.4 + i * 1.1, FL, math.pi / 2), games[(i + 4) % 6], 30 + i, i == 1)
        for i in range(4): pinball(Fr(3.95, 28.75 + i * 1.2, FL, math.pi / 2), i, i in (0, 2))
        claw(Fr(12.4, 33.42, FL)); hoops(Fr(14.6, 32.88, FL)); claw(Fr(16.6, 33.42, FL)); art(Fr(3.2, 30.55, FL, math.pi / 2), 8, 3.6, 2.35); air_hockey(Fr(13.4, 17.8, FL))
        for i in range(6):
            pts = [(6 + 11.4 * u, 16.5 + i * 2.9 + .9 * math.sin(u * 7 + i * 1.3), 4.9 + .15 * math.sin(u * 5 + i)) for u in [j / 48 for j in range(49)]]; W.tube(('neon_v', 'neon_b', 'neon_p')[i % 3], pts, .018, 8)
        for x, y in ((8, 18.5), (14.5, 22), (8, 27), (14.5, 28.5)): W.lamp(x, y, 4.5, .45)
        for x in (-9.0, -3.5, 3.5, 9.5):                          # (the pool room between its table lamps: soft, warm, low)
            for y in (35.4, 41.7, 48.0): W.lamp(x, y, 3.9, .16)
        # ---- the pool room
        wall('wall_d', 'wall_d', 5.0, 34.0, 18.0, 34.0, FL, 5.3, .16, holes=((1.5, 6.0, FL, 3.2),))
        for i in range(6):
            x, y = -6.4 + (i % 3) * 7.6, 38.6 + (i // 3) * 6.2; pool_table(x, y, i)
        for x in (-10.7,):
            for y in (36.5, 41.5, 46.5): cue_rack(Fr(-10.99, y, FL, math.pi / 2))
        for y, k in ((39.0, 6), (44.0, 4)): art(Fr(-10.99, y, FL, math.pi / 2), k, 1.2, 1.1)
        for y, k in ((35.4, 2), (46.4, 7)): art(Fr(17.8, y, FL, -math.pi / 2), k, 1.2, 1.1)
        for x in (-3.5, 3.5, 10.8): 
            f = Fr(x, 49.55, FL); booth(f, 3.4, 'velvet', .62, 1.1); stamp(f, t_table_round(.36), 0, -1.0); f.solid(-.3, -1.3, 0, .3, -.7, .75); stamp(f, t_beer(), .1, -1.0, .75); stamp(f, t_tumbler(1), -.12, -.92, .75); pic(f.sub(0, .12), 'cells', -.7, .7, 1.5, 2.9, -.05, cell_uv((7, 8, 0)[int(x > 0) + int(x > 5)])); f.r('bronze', -.74, .075, 1.46, .74, .1, 2.94, .01)
            f.who('watch', -.7, -.36, .54, 0, (0, -3, .9), 9)
        for i in range(3): dart_board(Fr(17.79, 37.6 + i * 3.0, FL, -math.pi / 2))
        neon(Fr(11.5, 33.98, 0, 0), 'neon_g', 'POOL', .7, -.0, -.05, 3.5, .016)


@tmpl
def t_shoes(t, k):
    for s in (-1, 1):
        x = s * .062; M.ellip(t.m(('shoe_r', 'shoe_b', 'shoe_g')[k]), (x, -.03, .035), .042, .10, .042, 8, 6); M.ellip(t.m('white'), (x, .055, .05), .038, .065, .055, 8, 6); M.rbox(t.m('sole'), (x - .042, -.13, 0), (x + .042, .12, .016), .008, 1); M.ellip(t.m('hole'), (x, .062, .092), .024, .04, .016, 6, 4)
def cabinet(f, cell, i, played):
    """An upright arcade machine: shaped sides, a lit marquee, a glowing screen, sticks and buttons."""
    c = ('cab_a', 'cab_b', 'cab_c', 'cab_d')[i % 4]; side = [(-.36, 0), (-.36, .82), (-.46, .92), (-.44, 1.02), (-.12, 1.10), (.02, 1.62), (-.26, 1.72), (-.26, 1.95), (.34, 1.95), (.34, 0)]
    for s in (-1, 1):
        m = M.Mesh(); x0, x1 = sorted((s * .34, s * .365)); P = side; mid = (.1, 1.0)
        for a, b in zip(P, P[1:] + P[:1]):
            for x in (x0, x1): m.tri((x, *mid), (x, *a), (x, *b)); m.tri((x, *mid), (x, *b), (x, *a))
            m.quad((x0, *a), (x1, *a), (x1, *b), (x0, *b)); m.quad((x0, *b), (x1, *b), (x1, *a), (x0, *a))
        f.add(c, m); f.tube(('neon_v', 'neon_b', 'neon_o', 'neon_p')[i % 4], [(s * .366, a, b) for a, b in P[:8]], .007, 6)
    f.b('dark', -.34, -.34, .02, .34, .33, .82); f.quad('dark', (-.34, -.46, .92), (.34, -.46, .92), (.34, -.12, 1.10), (-.34, -.12, 1.10)); f.quad('dark', (-.34, -.36, .82), (.34, -.36, .82), (.34, -.46, .92), (-.34, -.46, .92)); f.b('dark', -.34, .03, 1.1, .34, .33, 1.95)
    u0, v0, u1, v1 = cell_uv(cell, .02); f.quad('cells_lit', (-.30, -.10, 1.13), (.30, -.10, 1.13), (.30, .015, 1.58), (-.30, .015, 1.58), [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]); f.quad('dark', (-.34, .02, 1.62), (.34, .02, 1.62), (.34, -.26, 1.72), (-.34, -.26, 1.72))
    f.quad('cells_lit', (-.335, -.262, 1.735), (.335, -.262, 1.735), (.335, -.262, 1.94), (-.335, -.262, 1.94), [(u0, v0 + .06), (u1, v0 + .06), (u1, v0 + .02), (u0, v0 + .02)]); f.quad('dark', (-.34, -.26, 1.95), (.34, -.26, 1.95), (.34, .34, 1.95), (-.34, .34, 1.95))
    f.cyl('chrome', (-.17, -.33, .99), (-.17, -.35, 1.07), .007, 8); f.ball('btn_r', -.17, -.352, 1.085, .02, seg=14, rings=10)
    for k in range(6): x, y = .02 + (k % 3) * .06, -.37 + (k // 3) * .06; z = .97 + (y + .37) * .53; f.lathe(('btn_r', 'btn_y', 'btn_b')[k % 3], [(.019, 0), (.019, .008), (.012, .013), (0, .014)], x, y, z, 14)
    f.r('steel', -.12, -.352, .35, .12, -.338, .62, .006); [f.r('btn_r', x - .02, -.358, .52, x + .02, -.35, .56, .003) for x in (-.05, .05)]; f.solid(-.37, -.4, 0, .37, .34, 1.95)
    if played: f.who('arcade', 0, -.72, 0, math.pi, None, i)
def pinball(f, i, played):
    f.r(('cab_a', 'cab_c', 'cab_b', 'cab_d')[i], -.33, -.72, .62, .33, .62, .92, .03, 3); u0, v0, u1, v1 = cell_uv(17, .03); f.quad('cells_lit', (-.29, -.66, .945), (.29, -.66, .945), (.29, .56, 1.06), (-.29, .56, 1.06), [(u0, v1), (u1, v1), (u1, v0), (u0, v0)])
    f.quad('glass_t', (-.30, -.68, .965), (.30, -.68, .965), (.30, .58, 1.10), (-.30, .58, 1.10)); [f.r('chrome', s * .32 - .014, -.73, .915, s * .32 + .014, .6, .945, .006) for s in (-1, 1)]; f.r('dark', -.35, .50, .92, .35, .74, 1.78, .03); pic(f, 'cells_lit', -.31, .31, 1.16, 1.74, .497, cell_uv((13, 9, 14, 11)[i], .03))
    [f.cyl('chrome', (sx * .3, y, 0), (sx * .3, y, .64), .018, 10) for sx in (-1, 1) for y in (-.66, .56)]; f.cyl('chrome', (.26, -.72, .8), (.26, -.80, .8), .01, 8); f.ball('dark', .26, -.81, .8, .02, seg=12, rings=8); f.solid(-.35, -.75, 0, .35, .74, 1.75)
    if played: f.who('arcade', 0, -1.08, 0, math.pi, None, 40 + i)
def claw(f):
    f.r('cab_c', -.5, -.5, 0, .5, .5, .85, .03); [f.r('chrome', sx * .48 - .02, sy * .48 - .02, .85, sx * .48 + .02, sy * .48 + .02, 1.95, .006) for sx in (-1, 1) for sy in (-1, 1)]; f.r('cab_a', -.52, -.52, 1.95, .52, .52, 2.25, .03); text(f, 'sign_face', 'GRAB IT', .2, 0, -.525, 2.02, .004)
    for a in range(4): f.sub(0, 0, 0, a * math.pi / 2).quad('glass_t', (-.47, -.48, .85), (.47, -.48, .85), (.47, -.48, 1.95), (-.47, -.48, 1.95), both=True)
    rng = random.Random(4)
    for i in range(38):                                          # plush toys: a body, a head, two ears
        x, y, z = rng.uniform(-.38, .38), rng.uniform(-.38, .38), .92 + rng.random() * .18; g = ('plush_a', 'plush_b', 'plush_c', 'plush_d')[i % 4]; f.ball(g, x, y, z, .075, .07, .08, 12, 8); f.ball(g, x + .01, y - .02, z + .10, .058, seg=12, rings=8); [f.ball(g, x + s * .04, y - .01, z + .155, .02, seg=8, rings=6) for s in (-1, 1)]; [f.ball('dark', x + s * .02 + .01, y - .074, z + .11, .007, seg=6, rings=4) for s in (-1, 1)]
    f.cyl('chrome', (.1, .05, 1.55), (.1, .05, 1.95), .008, 8); f.lathe('chrome', [(.03, 1.5), (.05, 1.53), (.03, 1.57)], .1, .05, 0, 14); [f.tube('chrome', [(.1 + .04 * math.cos(a), .05 + .04 * math.sin(a), 1.52), (.1 + .13 * math.cos(a), .05 + .13 * math.sin(a), 1.44), (.1 + .06 * math.cos(a), .05 + .06 * math.sin(a), 1.33)], .007, 6) for a in (0, TAU / 3, 2 * TAU / 3)]; f.r('lamp_c', -.4, -.4, 1.93, .4, .4, 1.95, .004); f.solid(-.5, -.5, 0, .5, .5, 2.2)
def hoops(f):
    f.r('cab_b', -.65, .9, 0, .65, 1.1, 2.6, .03); f.r('white', -.45, .86, 1.9, .45, .9, 2.5, .01); f.r('neon_o', -.2, .85, 2.0, .2, .862, 2.02, .003); f.ring('btn_r', 0, .62, 2.02, .21, .011, 28, 8)
    for i in range(12): a, b = TAU * i / 12, TAU * (i + 1) / 12; f.tube('rope', [(.21 * math.cos(a), .62 + .21 * math.sin(a), 2.01), (.15 * math.cos(b), .62 + .15 * math.sin(b), 1.85), (.11 * math.cos(a), .62 + .11 * math.sin(a), 1.68)], .004, 4); f.tube('rope', [(.21 * math.cos(b), .62 + .21 * math.sin(b), 2.01), (.15 * math.cos(a), .62 + .15 * math.sin(a), 1.85), (.11 * math.cos(b), .62 + .11 * math.sin(b), 1.68)], .004, 4)
    f.quad('cab_a', (-.6, -.9, .62), (.6, -.9, .62), (.6, .9, .95), (-.6, .9, .95)); [f.r('cab_b', s * .63 - .03, -.95, 0, s * .63 + .03, 1.0, 1.1, .02) for s in (-1, 1)]; f.r('cab_b', -.6, -.95, 0, .6, -.88, .82, .02); [f.ball('orange', -.4 + .26 * i, -.72 + .04 * (i % 2), .78, .115, seg=20, rings=14) for i in range(4)]; f.solid(-.66, -.95, 0, .66, 1.1, 2.6)
def air_hockey(f):
    f.r('cab_d', -.62, -1.15, .55, .62, 1.15, .84, .05, 3); f.r('white', -.52, -1.05, .835, .52, 1.05, .846, .003); [f.r('chrome', s * .57 - .04, -1.12, .84, s * .57 + .04, 1.12, .885, .012) for s in (-1, 1)]; f.r('neon_b', -.5, -.006, .846, .5, .006, .848, .0005, 1); f.ring('neon_b', 0, 0, .847, .2, .004, 32, 4); [f.r('dark', sx * .42 - .06, sy * .9 - .06, 0, sx * .42 + .06, sy * .9 + .06, .56, .02) for sx in (-1, 1) for sy in (-1, 1)]
    for x, y in ((.12, -.82), (-.2, .86)): f.lathe('btn_r', [(.05, .848), (.05, .872), (.02, .878), (.016, .91), (0, .915)], x, y, 0, 20)
    f.lathe('btn_y', [(.03, .848), (.03, .856), (0, .857)], -.1, .2, 0, 20); f.solid(-.62, -1.15, 0, .62, 1.15, .88)
def pool_table(x, y, i):
    f = Fr(x, y, FL); L, D = 1.27, .635                         # the bed, half sizes
    f.r('walnut', -L - .16, -D - .16, .62, L + .16, D + .16, .79, .03, 3); f.r('felt' if i % 2 else 'felt_b', -L - .02, -D - .02, .77, L + .02, D + .02, .792, .003)
    for s in (-1, 1):
        f.r('walnut', -L - .17, s * (D + .10) - .06, .775, L + .17, s * (D + .10) + .06, .835, .015, 3); f.r('walnut', s * (L + .10) - .06, -D - .17, .775, s * (L + .10) + .06, D + .17, .835, .015, 3)
        for e in (-1, 1): f.r('felt' if i % 2 else 'felt_b', e * L / 2 - L / 2 + .09, s * (D + .01) - .03, .788, e * L / 2 + L / 2 - .09, s * (D + .01) + .03, .827, .012)
        f.r('felt' if i % 2 else 'felt_b', s * (L + .01) - .03, -D + .09, .788, s * (L + .01) + .03, D - .09, .827, .012)
        for e in (-1, 1): f.lathe('walnut', [(.05, 0), (.075, .06), (.06, .12), (.085, .35), (.065, .5), (.10, .64)], e * (L - .12), s * (D - .1), 0, 18)
    for px, py in [(e * (L + .045), s * (D + .045)) for e in (-1, 1) for s in (-1, 1)] + [(0, s * (D + .06)) for s in (-1, 1)]: f.lathe('hole', [(.062, .8365), (0, .8368)], px, py, 0, 20); f.ring('bronze', px, py, .836, .064, .006, 20, 6)
    rng = random.Random(i + 5); put = []
    while len(put) < (16 if i in (0, 4) else 9):
        q = (rng.uniform(-L + .1, L - .1), rng.uniform(-D + .1, D - .1))
        if i in (0, 4) and put: r_ = 0; n = len(put) - 1; 
        if i in (0, 4):
            n = len(put); 
            if n == 0: q = (-.6, 0)
            else:
                k = n - 1; r_ = 0
                while k > r_: k -= r_ + 1; r_ += 1
                q = (.62 + r_ * .0497, (k - r_ / 2) * .0575)
        elif any((q[0] - a) ** 2 + (q[1] - b) ** 2 < .01 for a, b in put): continue
        put.append(q); n = len(put) - 1; f.ball('white' if n == 0 else ('pb_y', 'pb_b', 'pb_r', 'pb_p', 'pb_o', 'pb_g', 'pb_m', 'dark')[(n - 1) % 8], q[0], q[1], .8205, .0286, seg=18, rings=12)
        if n > 8: f.ring('white', q[0], q[1], .8205, .0250, .0045, 18, 6)
    f.r('bronze', -.95, -.16, 1.98, .95, .16, 2.02, .008); f.r('felt', -.92, -.14, 1.88, .92, .14, 1.98, .03); f.r('lamp_c', -.88, -.11, 1.872, .88, .11, 1.882, .003); [f.cyl('bronze', (s * .7, 0, 2.0), (s * .7, 0, 4.99), .005, 6) for s in (-1, 1)]
    f.lamp(0, 0, 1.86, 1.0, spot=(0, 0, -1, 30, 62)); f.solid(-L - .16, -D - .16, 0, L + .16, D + .16, .83)
    if i in (0, 1, 3, 5): f.who('pool', -.3, -D - .48, 0, math.pi, (0, 0, .82), i); f.who('cue', 1.0 if i % 2 else -1.75, D + .75 if i % 2 else .2, 0, 0 if i % 2 else math.pi / 2, (0, 0, .85), i)
def cue_rack(f):
    f.r('walnut', -.6, -.05, .8, .6, 0, 1.9, .015); f.r('walnut', -.6, -.16, .3, .6, 0, .38, .012); f.r('walnut', -.6, -.12, 1.62, .6, 0, 1.68, .012)
    for i in range(7): f.cyl('oak', (-.48 + i * .16, -.09, .38), (-.48 + i * .16, -.085, 1.84), .013, 10, .006); f.cyl('dark', (-.48 + i * .16, -.09, .38), (-.48 + i * .16, -.089, .8), .0145, 10)
def dart_board(f):
    f.r('dark', -.5, -.02, 1.2, .5, 0, 2.3, .02); q = f.sub(0, -.03, 1.73)
    for a in range(20):
        for r0, r1, g in ((.016, .099, 0), (.099, .107, 1), (.107, .162, 0), (.162, .17, 1)):
            m = M.Mesh(); t0, t1 = TAU * (a - .5) / 20, TAU * (a + .5) / 20; m.quad(*[(r_ * math.cos(t), 0, r_ * math.sin(t)) for r_, t in ((r0, t0), (r1, t0), (r1, t1), (r0, t1))]); m.quad(*[(r_ * math.cos(t), 0, r_ * math.sin(t)) for r_, t in ((r0, t1), (r1, t1), (r1, t0), (r0, t0))]); q.add((('dark', 'cream'), ('btn_r', 'felt'))[g][a % 2], m)
    q.cyl('btn_r', (0, 0, 0), (0, -.004, 0), .016, 16); q.ring('steel', 0, .0, 0, .225, .012, 36, 8, 'xz'); f.lamp(0, -.9, 2.5, .3)

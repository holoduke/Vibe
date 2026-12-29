# HIGHMILL FROM CLOSE BY (make_highmill.py): the small things of the passage and of its houses' street side, what stands on the towers' roofs, and what
# lies in the streets. Nearly all of it is in the parts 'p' (drawn within 120 m of the plot); the large things are the other files' work.
import math, random
import kit_lib as K
from kit_lib import box, tri, quad, poly, cyl, part, light, solid, add, sub, mul, norm, cross, dot
from highmill_lib import *
from highmill_neon import media, sign, revolve
from kit_lib import move
import highmill_plan as plan

LANTERN = ((0.05, 0.0), (0.17, 0.07), (0.21, 0.21), (0.17, 0.35), (0.05, 0.42))


def lantern(g, p, k=1.0):
    """A paper lantern that hangs from p: its cord, two black rims."""
    with move(p[0], p[1] - 0.60 * k, p[2]): revolve(g, [(r * k, y * k) for r, y in LANTERN], 9)
    for y in (0.60, 0.17): cyl('black', (p[0], p[1] - y * k - 0.02, p[2]), (p[0], p[1] - y * k + 0.02, p[2]), 0.07 * k, 7)
    cyl('black', (p[0], p[1] - 0.17 * k, p[2]), p, 0.007, 4, caps=False)


def sag(a, b, h, n):
    """A cable from a to b that hangs h metres through."""
    return [add(add(a, mul(sub(b, a), i / n)), (0, -h * 4 * (i / n) * (1 - i / n), 0)) for i in range(n + 1)]


def cable(g, P, r=0.012):
    for a, b in zip(P, P[1:]): cyl(g, a, b, r, 4, caps=False)


def trail(p, y, out, seed):
    """Green that hangs down from a trough."""
    R = random.Random(seed); s = (-out[1], out[0])
    for i in range(12):
        u = (R.random() - 0.5) * 1.3; l = 0.35 + 0.75 * R.random(); w = 0.05 + 0.05 * R.random(); o = 0.10 + 0.10 * R.random()
        a = (p[0] + s[0] * u + out[0] * 0.04, y, p[1] + s[1] * u + out[1] * 0.04); b = (a[0] + out[0] * o, y - 0.35 * l, a[2] + out[1] * o); c = (a[0] + out[0] * o * 1.1 + s[0] * 0.06, y - l, a[2] + out[1] * o * 1.1 + s[1] * 0.06)
        t = (s[0] * w, 0, s[1] * w)
        poly('leaf', [sub(a, t), add(a, t), add(b, t), sub(b, t)], (out[0], 0.4, out[1])); tri('leaf', *([sub(b, t), add(b, t), c] if dot(cross(sub(add(b, t), sub(b, t)), sub(c, sub(b, t))), (out[0], 0, out[1])) > 0 else [add(b, t), sub(b, t), c]))


# ------------------------------------------------------------------------------------------------ the passage
def passage():
    import highmill_arcade as A
    at, bar, frame, HALF, GAL, SPRING, SHOP, BAY, BAYS, LENGTH = A.at, A.bar, A.frame, A.HALF, A.GAL, A.SPRING, A.SHOP, A.BAY, A.BAYS, A.LENGTH
    with part('p'):
        for side in (1, -1):
            W = lambda w: side * w; n = round(LENGTH / 0.42)
            # under the gallery: slats of wood, lamps let into them, two pipes and a tray of cables along the shops
            for i in range(n): s = (i + 0.5) * LENGTH / n; bar('desk', s - 0.07, s + 0.07, W(HALF - 1.62), W(HALF - 0.34), GAL - 0.42, GAL - 0.33, True, True, 1)
            for i in range(round(LENGTH / 2.4)):
                s = 1.2 + i * 2.4; p = at(s, W(HALF - 1.0), GAL - 0.46); cyl('metal_d', p, add(p, (0, 0.06, 0)), 0.12, 10); cyl('glow_in', add(p, (0, -0.005, 0)), add(p, (0, 0.01, 0)), 0.085, 10)
            for w, y, r, g in ((HALF - 0.16, GAL - 0.42, 0.045, 'bronze'), (HALF - 0.28, GAL - 0.40, 0.03, 'metal_l')): cable(g, [at(s * 1.5, W(w), y) for s in range(int(LENGTH / 1.5) + 1)], r)
            # troughs of green on the gallery's rail, small signs over its doors
            for b in range(BAYS):
                s = (b + 0.5) * BAY; r = frame(s)[2]; o = (-r[0] * side, -r[1] * side)
                if (b + (side > 0)) % 2 == 0:
                    bar('planter', s - 1.5, s + 1.5, W(HALF - 1.88), W(HALF - 1.66), GAL + 0.62, GAL + 0.88, True, True, 2)
                    for q in (-0.9, 0.0, 0.9): p = at(s + q, W(HALF - 1.86), 0); trail((p[0], p[2]), GAL + 0.86, o, b * 31 + int(q * 10) + side); leaves((p[0], p[2]), GAL + 0.86, b * 17 + int(q * 10) + side)
                else:                                     # (a cloth that hangs from the gallery, a round mark on it)
                    g = ('sofa_r', 'cloth_i', 'sofa')[(b // 2 + (side > 0)) % 3]; a_, b_ = at(s - 0.42, W(HALF - 1.80), 0), at(s + 0.42, W(HALF - 1.80), 0); bar('metal_l', s - 0.5, s + 0.5, W(HALF - 1.82), W(HALF - 1.78), GAL - 0.36, GAL - 0.33, True)
                    cloth(g, [(a_[0], 3.35, a_[2]), (b_[0], 3.35, b_[2]), (b_[0], GAL - 0.36, b_[2]), (a_[0], GAL - 0.36, a_[2])], (o[0], 0, o[1]))
                    c = (0.5 * (a_[0] + b_[0]), 4.15, 0.5 * (a_[2] + b_[2])); cyl('white' if g != 'sofa' else 'sofa_r', sub(c, (o[0] * 0.006, 0, o[1] * 0.006)), add(c, (o[0] * 0.006, 0, o[1] * 0.006)), 0.23, 18)
                sign_g = 'script_' + 'cvamgw'[(b * 5 + (side > 0) * 2) % 6]; p, q = at(s + 1.1 * side, W(HALF + 0.86), 0), at(s - 1.1 * side, W(HALF + 0.86), 0)
                Q = [at3((p[0], p[2]), GAL + 2.75), at3((q[0], q[2]), GAL + 2.75), at3((q[0], q[2]), GAL + 3.30), at3((p[0], p[2]), GAL + 3.30)]
                if dot(cross(sub(Q[1], Q[0]), sub(Q[2], Q[0])), (o[0], 0, o[1])) < 0: Q = [Q[1], Q[0], Q[3], Q[2]]
                media(sign_g, *Q, 60 + b * 2 + (side > 0), 4.0, 1.0)
        # lanterns on cables from side to side, some with a cloth between them
        for i in range(13):
            s = 4.0 + i * (LENGTH - 8.0) / 12; k = 1.8 if i % 2 else -1.8; C = sag(at(s - k * 0.5, -HALF - 0.05, SPRING - 1.35), at(s + k * 0.5, HALF + 0.05, SPRING - 1.35), 0.9, 12); cable('black', C)
            for j in range(1, 12, 2): lantern('lantern_w' if (i + j // 2) % 3 else 'lantern_r', C[j], 1.15 if j % 4 == 1 else 0.85)
        # down the middle of every second shop: a bed with a tree, or tables, or a long bench round a screen; the way itself (1.3 m either side of the middle) stays free
        for b in range(2, BAYS - 1, 2):
            for side in (1, -1):
                s0, s1 = b * BAY + 0.55, (b + 1) * BAY - 0.55; c = 0.5 * (s0 + s1); w0, w1 = side * 1.75, side * 2.85; what = (b // 2 + (side > 0)) % 3; r = frame(c)[2]
                if what == 0:
                    a, e = c - 1.9, c + 1.9
                    bar('black', a + 0.08, e - 0.08, side * 1.83, side * 2.77, 0.03, 0.14, False, True, 3); bar('white', a, e, w0, w1, 0.14, 0.52, False, True, 3); A.strip('moss', a + 0.10, e - 0.10, side * 1.85, side * 2.75, 0.53, True, 3)
                    bar('neon_v' if side > 0 else 'neon_c', a + 0.07, e - 0.07, side * 1.82, side * 2.78, 0.09, 0.125, True, True, 3); A.block_solid(a, e, w0, w1, 0, 0.52)
                    for i in range(7): p = at(a + 0.35 + i * 0.52, side * (2.08 + 0.42 * (i % 2)), 0); K.P.col.append('plant %s %.2f 0.52 %.2f %.2f out' % (('grass', 'boxball')[i % 3 == 0], p[0], p[2], 0.55 + 0.07 * (i % 4)))
                    p = at(c, side * 2.3, 0); K.P.col.append('plant mountain_birch %.2f 0.52 %.2f 4.6 out' % (p[0], p[2])); solid((p[0] - 0.1, 0, p[2] - 0.1), (p[0] + 0.1, 3, p[2] + 0.1))
                elif what == 1:
                    for q in (-1.35, 1.35):
                        p = at(c + q, side * 2.3, 0.03); cyl('metal_d', p, add(p, (0, 0.03, 0)), 0.27, 12); cyl('metal_d', p, add(p, (0, 0.70, 0)), 0.03, 7, caps=False); cyl('desk', add(p, (0, 0.70, 0)), add(p, (0, 0.74, 0)), 0.36, 18); cyl('glow_in', add(p, (0.05, 0.74, 0.03)), add(p, (0.05, 0.82, 0.03)), 0.035, 8); cyl('white', add(p, (-0.14, 0.74, -0.08)), add(p, (-0.14, 0.81, -0.08)), 0.05, 8, 0.085)
                        solid((p[0] - 0.3, 0, p[2] - 0.3), (p[0] + 0.3, 0.75, p[2] + 0.3))
                        for i in range(3):
                            t = TAU * i / 3 + q; x, z = p[0] + 0.66 * math.sin(t), p[2] + 0.66 * math.cos(t); cyl(('sofa_r', 'pod_t', 'desk')[i], (x, 0.36, z), (x, 0.44, z), 0.17, 12, 0.18); cyl('metal_d', (x, 0.03, z), (x, 0.36, z), 0.12, 8, 0.05, caps=False)
                else:
                    a, e = c - 1.8, c + 1.8; bar('desk', a, e, side * 1.95, side * 2.65, 0.40, 0.46, False, True, 3); bar('black', a + 0.2, e - 0.2, side * 2.1, side * 2.5, 0.03, 0.40, False, True, 3); bar('led', a + 0.2, e - 0.2, side * 2.08, side * 2.52, 0.34, 0.37, True, True, 3); A.block_solid(a, e, side * 1.95, side * 2.65, 0, 0.46)
                    bar('black', c - 0.62, c + 0.62, side * 2.24, side * 2.36, 0.46, 1.95)
                    for k in (1, -1):
                        o = (r[0] * k, 0, r[1] * k); p, q = at(c - 0.55, side * 2.3 + 0.075 * k, 0), at(c + 0.55, side * 2.3 + 0.075 * k, 0); Q = [(p[0], 0.62, p[2]), (q[0], 0.62, q[2]), (q[0], 1.88, q[2]), (p[0], 1.88, p[2])]
                        if dot(cross(sub(Q[1], Q[0]), sub(Q[2], Q[0])), o) < 0: Q = [Q[1], Q[0], Q[3], Q[2]]
                        media(('screen_koi', 'screen_flow', 'screen_lines')[(b // 2) % 3], *Q, 30 + b + (k > 0), 20.0, 24.0)
        # machines that sell drinks, against the piers between shops; a fire hose, a bin
        for b in range(1, BAYS, 3):
            for side in (1, -1):
                s = (b + (side > 0)) * BAY; r = frame(s)[2]; o = (-r[0] * side, 0, -r[1] * side); t = 'cmag'[(b + (side > 0)) % 4]
                bar(('sofa_r', 'pod_t', 'white', 'pod_o')[b % 4], s - 0.48, s + 0.48, side * (HALF - 0.80), side * (HALF - 0.06), 0.06, 1.95, True); A.block_solid(s - 0.48, s + 0.48, side * (HALF - 0.8), side * HALF, 0, 1.95)
                bar('shop_' + ('c' if t == 'g' else t), s - 0.40, s + 0.22, side * (HALF - 0.812), side * (HALF - 0.80), 0.75, 1.85, True); bar('black', s + 0.27, s + 0.42, side * (HALF - 0.812), side * (HALF - 0.80), 0.95, 1.5, True); bar('neon_' + t, s - 0.48, s + 0.48, side * (HALF - 0.815), side * (HALF - 0.80), 1.90, 1.94, True); bar('black', s - 0.38, s + 0.20, side * (HALF - 0.813), side * (HALF - 0.80), 0.25, 0.50, True)
                for i in range(3):
                    for k in range(5): p = at(s - 0.33 + 0.12 * k, side * (HALF - 0.83), 0.86 + 0.33 * i); cyl(('sofa_r', 'pod_o', 'pod_t', 'white', 'leaf')[(i * 2 + k) % 5], p, add(p, (0, 0.17, 0)), 0.035, 6)


# ------------------------------------------------------------------------------------------------ the houses' street side
def fronts():
    """At the street: an awning or a sign over every window of the ground floor, what hums on the walls, pipes, a line of cloth between two balconies."""
    import highmill_arcade as A
    at, bar, frame, SHOP, FL, BAY = A.at, A.bar, A.frame, A.SHOP, A.FL, A.BAY
    for hi, (side, b0, b1, floors, g, fr) in enumerate(A.HOUSES):
        b1 = min(b1, A.BAYS); top = A.SPRING + 1.2 + FL * floors
        for b in range(b0, b1):
            s0, s1 = b * BAY, (b + 1) * BAY; w1 = min(A.deep(side, b), A.deep(side, b + 1)); c = 0.5 * (s0 + s1); r = frame(c)[2]; o = (r[0] * side, 0, r[1] * side); W = lambda w: side * (w1 + w)
            if (b + hi) % 2 == 0:                         # an awning: stripes, a hanging edge
                n = 9; A0, A1 = s0 + 0.6, s1 - 0.6; h0, h1 = 3.75, 3.15; C = ('sofa_r', 'cloth_i', 'pod_t', 'pod_o')[hi % 4]
                for i in range(n):
                    a, e = A0 + (A1 - A0) * i / n, A0 + (A1 - A0) * (i + 1) / n; m = C if i % 2 == 0 else 'sofa'; q = [at(a, W(0.05), h0), at(e, W(0.05), h0), at(e, W(1.7), h1), at(a, W(1.7), h1)]
                    cloth(m, q, cross(sub(q[1], q[0]), sub(q[2], q[0])) if cross(sub(q[1], q[0]), sub(q[2], q[0]))[1] > 0 else mul(cross(sub(q[1], q[0]), sub(q[2], q[0])), -1)); q = [at(a, W(1.7), h1), at(e, W(1.7), h1), at(e, W(1.7), h1 - 0.24), at(a, W(1.7), h1 - 0.24)]; cloth(m, q, o)
                with part('p'):
                    for s in (A0, A1): cyl('metal_l', at(s, W(0.05), 2.75), at(s, W(1.66), h1 - 0.02), 0.018, 5, caps=False)
                    bar('metal_l', A0, A1, W(1.67), W(1.71), h1 - 0.02, h1 + 0.02, True, True, 2)
            else:                                         # a shop's name, in light
                n = 3 + (b * 3 + hi) % 4; w = 0.52 * n; p, q = at(c + w * side, W(0.60), 0), at(c - w * side, W(0.60), 0); Q = [at3((p[0], p[2]), SHOP + 0.26), at3((q[0], q[2]), SHOP + 0.26), at3((q[0], q[2]), SHOP + 1.26), at3((p[0], p[2]), SHOP + 1.26)]
                if dot(cross(sub(Q[1], Q[0]), sub(Q[2], Q[0])), o) < 0: Q = [Q[1], Q[0], Q[3], Q[2]]
                bar('black', c - w - 0.15, c + w + 0.15, W(0.50), W(0.59), SHOP + 0.14, SHOP + 1.38, True, True, 2); media('script_' + 'mcavg'[(b + hi * 2) % 5], *Q, 140 + hi * 8 + b, float(n), 1.0)
            with part('p'):
                for k in range(1, round((top - SHOP - 0.7) / FL)):      # (where there is no balcony: a cooler on its brackets)
                    if (b * 7 + k * 5 + hi * 3) % 4 == 0 or (b * 5 + k * 3 + hi) % 5 > 1: continue
                    y = SHOP + 0.7 + k * FL + 0.35; s = s0 + 1.2 + 0.7 * ((k * 3 + b) % 4); bar('white', s - 0.42, s + 0.42, W(0.12), W(0.48), y, y + 0.62, False, True, 1); p = at(s, W(0.485), y + 0.31); cyl('black', p, add(p, mul(o, 0.012)), 0.23, 14)
                    for j in range(3): t = TAU * j / 3; v = add(mul((frame(s)[1][0], 0, frame(s)[1][1]), math.sin(t)), (0, math.cos(t), 0)); beam('metal_l', add(p, mul(o, 0.02)), add(add(p, mul(o, 0.02)), mul(v, 0.21)), o, 0.05, 0.01)
                    cable('metal_l', [at(s + 0.3, W(0.2), y), at(s + 0.3, W(0.2), y - 0.9), at(s + 0.45, W(0.08), y - 1.0)], 0.02)
                for w, q in ((0.10, 0.22), (0.10, 0.36)): cable('metal_l' if q < 0.3 else 'bronze', [at(s0 + q + 0.35, W(w + 0.3), 0.3), at(s0 + q + 0.35, W(w + 0.3), top - 0.4)], 0.045)
                bar('metal_d', c - 0.25, c + 0.25, W(0.56), W(0.70), 2.2, 2.75, True) if b % 3 == 0 else None


# ------------------------------------------------------------------------------------------------ what stands on a roof
def roof_kit(P, y, hole, seed):
    """Coolers in rows, ducts, sun panels, dishes, a crane that carries the window cleaners' cradle; `hole`: half of what is taken in the middle."""
    if K.LOD: return
    R = random.Random(seed); I = offset(P, -2.6); inside = lambda x, z, e: all(plan.inside(I, (x + a * e, z + b * e)) for a in (1, -1) for b in (1, -1)); used = []
    def room(x, z, e): return inside(x, z, e) and (abs(x) > hole[0] + e + 0.6 or abs(z) > hole[1] + e + 0.6) and all(max(abs(x - a), abs(z - b)) > e + c + 0.35 for a, b, c in used)
    x0, x1, z0, z1 = min(p[0] for p in I), max(p[0] for p in I), min(p[1] for p in I), max(p[1] for p in I); C = [(x0 + (x1 - x0) * i / 14, z0 + (z1 - z0) * j / 10) for i in range(15) for j in range(11)]; R.shuffle(C); n = {'solar': 0, 'cool': 0, 'dish': 0, 'tank': 0}
    for x, z in C:
        if n['solar'] < 5 and room(x, z, 1.9):
            for q in (-0.95, 0.95): poly('solar', [(x - 1.8, y + 0.35, z + q + 0.8), (x + 1.8, y + 0.35, z + q + 0.8), (x + 1.8, y + 1.05, z + q - 0.8), (x - 1.8, y + 1.05, z + q - 0.8)], (0, 1, 0.4)); poly('metal_d', [(x - 1.8, y + 0.33, z + q + 0.8), (x + 1.8, y + 0.33, z + q + 0.8), (x + 1.8, y + 1.03, z + q - 0.8), (x - 1.8, y + 1.03, z + q - 0.8)], (0, -1, -0.4)); box('metal_l', (x - 1.8, y, z + q - 0.8), (x - 1.72, y + 1.0, z + q - 0.72)); box('metal_l', (x + 1.72, y, z + q - 0.8), (x + 1.8, y + 1.0, z + q - 0.72))
            used.append((x, z, 1.9)); n['solar'] += 1
        elif n['cool'] < 6 and room(x, z, 1.1):
            box('metal_l', (x - 1.0, y + 0.25, z - 0.8), (x + 1.0, y + 1.75, z + 0.8)); box('metal_d', (x - 1.0, y + 0.45, z - 0.81), (x + 1.0, y + 1.5, z + 0.81)); [cyl('black', (x + q, y + 1.75, z), (x + q, y + 1.82, z), 0.42, 12) for q in (-0.5, 0.5)]; box('metal_d', (x - 0.9, y, z - 0.7), (x + 0.9, y + 0.25, z + 0.7)); used.append((x, z, 1.1)); n['cool'] += 1
        elif n['dish'] < 2 and room(x, z, 0.9):
            cyl('metal_l', (x, y, z), (x, y + 1.5, z), 0.07, 7); d = norm((0.5, 0.7, 0.6)); c = (x, y + 1.7, z); cyl('white', add(c, mul(d, 0.02)), add(c, mul(d, 0.34)), 0.22, 16, 0.88, caps=False); cyl('white', add(c, mul(d, 0.34)), add(c, mul(d, 0.02)), 0.88, 16, 0.22, caps=False); cyl('metal_d', c, add(c, mul(d, 0.8)), 0.03, 5); used.append((x, z, 0.9)); n['dish'] += 1
        elif n['tank'] < 2 and room(x, z, 1.3):
            cyl('metal_l', (x, y + 0.4, z), (x, y + 2.6, z), 1.15, 18); cyl('metal_l', (x, y + 2.6, z), (x, y + 3.0, z), 1.15, 18, 0.2); [box('metal_d', (x + a * 0.8 - 0.08, y, z + b * 0.8 - 0.08), (x + a * 0.8 + 0.08, y + 0.4, z + b * 0.8 + 0.08)) for a in (1, -1) for b in (1, -1)]; used.append((x, z, 1.3)); n['tank'] += 1
    # the rail along the edge, and its crane: an arm out over the wall, two ropes, the cradle a few storeys down
    J = offset(P, -1.5)
    for a, b in zip(J, J[1:] + J[:1]): beam('metal_l', at3(a, y + 0.12), at3(b, y + 0.12), (0, 1, 0), 0.10, 0.10)
    k = seed % len(J); a, b = P[k], P[(k + 1) % len(P)]; o = nrm(P, k); m = mid(a, b); m = (m[0] - o[0] * 1.5, m[1] - o[2] * 1.5); t = (o[2], 0, -o[0]); at_ = lambda u, v, h: (m[0] + o[0] * u + t[0] * v, y + h, m[1] + o[2] * u + t[2] * v)
    beam('pod_o', at_(0, 0, 0.2), at_(0, 0, 3.6), t, 0.5, 0.5, back=True); beam('pod_o', at_(-2.2, 0, 3.4), at_(3.4, 0, 3.9), (0, 1, 0), 0.35, 0.4, back=True); beam('metal_d', at_(-2.4, 0, 2.9), at_(-1.5, 0, 3.0), (0, 1, 0), 0.9, 0.9, back=True)
    for v in (-1.3, 1.3): beam('metal_d', at_(3.3, 0, 3.85), at_(3.3, v, 3.5), (0, 1, 0), 0.10, 0.10, back=True); cyl('black', at_(3.3, v, 3.5), at_(3.3, v, -15.0), 0.02, 4, caps=False)
    for p, q in ((at_(2.9, -1.5, -16.0), at_(2.9, 1.5, -16.0)), (at_(3.6, -1.5, -16.0), at_(3.6, 1.5, -16.0))): beam('metal_l', p, q, (0, 1, 0), 0.06, 0.06, back=True); beam('metal_l', add(p, (0, 1.0, 0)), add(q, (0, 1.0, 0)), (0, 1, 0), 0.05, 0.05, back=True)
    beam('metal_d', at_(3.25, -1.5, -16.05), at_(3.25, 1.5, -16.05), (0, 1, 0), 0.75, 0.06, back=True)


# ------------------------------------------------------------------------------------------------ what lies in the streets
def in_the_street(S, crossings, near_crossing):
    """Gratings in the gutter, covers in the asphalt, a pale strip of studs before every crossing."""
    def spot(name, step, first):
        """Points along a street: the middle there, its way, its right, half its width."""
        P, H = S.ways[name]; s = first; l = 0.0
        for i in range(len(P) - 1):
            a, b = P[i], P[i + 1]; e = math.hypot(b[0] - a[0], b[2] - a[2])
            while l + e > s:
                t = (s - l) / e; d = ((b[0] - a[0]) / e, (b[2] - a[2]) / e); yield add(a, mul(sub(b, a), t)), d, (-d[1], d[0]), H[i]; s += step
            l += e
    top = lambda c, w, h: c[1] + 0.03 * (1 - min(1.0, abs(w) / h)) + 0.019
    n = 0
    for name, first in (('ring', 6.0), ('cross', 8.0)):
        for k, (c, d, r, h) in enumerate(spot(name, 13.0, first)):
            if near_crossing((c[0], c[2]), 2.5): continue
            for q in (1, -1):
                w = q * (h - 0.42); at_ = lambda u, v: (c[0] + d[0] * u + r[0] * (w + v), top(c, w, h), c[2] + d[1] * u + r[1] * (w + v))
                poly('iron', [at_(-0.45, -0.19), at_(0.45, -0.19), at_(0.45, 0.19), at_(-0.45, 0.19)], (0, 1, 0))
                for i in range(7): u = -0.36 + 0.12 * i; poly('black', [add(at_(u - 0.028, -0.14), (0, 0.004, 0)), add(at_(u + 0.028, -0.14), (0, 0.004, 0)), add(at_(u + 0.028, 0.14), (0, 0.004, 0)), add(at_(u - 0.028, 0.14), (0, 0.004, 0))], (0, 1, 0))
                n += 1
            if k % 2 == 0:
                w = (1.9, -1.7)[k // 2 % 2]; m = 16; y = top(c, w, h); p = (c[0] + r[0] * w + d[0] * 3.0, c[2] + r[1] * w + d[1] * 3.0)
                for g, e, z in (('iron', 0.36, 0.0), ('black', 0.31, 0.003), ('iron', 0.29, 0.006)): poly(g, [(p[0] + e * math.cos(TAU * i / m), y + z, p[1] + e * math.sin(TAU * i / m)) for i in range(m)], (0, 1, 0))
                for i in range(5): u = -0.18 + 0.09 * i; l = math.sqrt(0.25 ** 2 - u * u); poly('black', [(p[0] + u - 0.012, y + 0.009, p[1] - l), (p[0] + u + 0.012, y + 0.009, p[1] - l), (p[0] + u + 0.012, y + 0.009, p[1] + l), (p[0] + u - 0.012, y + 0.009, p[1] + l)], (0, 1, 0))
    for c, d, half in crossings():
        r = (-d[1], d[0])
        for q in (1, -1):
            for i in range(6): a = -1.85 + 0.62 * i; Q = [(c[0] + d[0] * (a + u) + r[0] * q * (half + v), 0.016, c[2] + d[1] * (a + u) + r[1] * q * (half + v)) for u, v in ((0.02, 0.75), (0.58, 0.75), (0.58, 1.35), (0.02, 1.35))]; poly('band_l', Q, (0, 1, 0))
    return n


def strings(posts):
    """Bulbs on a cable from lamp post to lamp post, over the street."""
    for a, b in zip(posts, posts[1:]):
        if math.dist(a, b) > 34: continue
        n = max(6, round(math.dist(a, b) / 1.3)); C = sag((a[0], 6.6, a[1]), (b[0], 6.6, b[1]), 1.0, n); cable('black', C, 0.014)
        for p in C[1:-1]: cyl('black', add(p, (0, -0.07, 0)), p, 0.02, 4, caps=False); cyl('lamp', add(p, (0, -0.17, 0)), add(p, (0, -0.07, 0)), 0.045, 6)

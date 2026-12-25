# THE MEGALODON (2026-12-25): run in Blender -
#   blender -b --python tools/shark/make_megalodon.py [-- --shots <folder>]
# Writes assets/shark/mega_lod0.qsk .. mega_lod2.qsk (vk_engine/people/sharks.cpp, kind 2). It is built with
# make_shark.py's surfaces (the same grids, file format and axes: read that file first) and in the same model
# units - a body 4.5 long that the engine draws 3.8 times as large (17 m, npc/shark.h kind 2).
#
# WHAT DIFFERS from the great white: a far heavier body, a blunt broad head with a brow over the eye and the jaw's
# muscle swelling behind it, a mouth half again as wide and as long with a deep gullet, three rows of broad blades
# above and below (the front ones 17 cm, the rows behind lying back), deep gill slits, broad pectorals, fins with
# old bites out of their trailing edges.
# MORE BONES (after the great white's): the pectorals' outer halves (they trail the beat), the eyes (they roll back
# in a bite), the gill flaps (they breathe), the dorsal's and the tail lobes' tips (they lag).
# MATERIAL: uv as make_shark.py; an eye's v runs 0 (its front) .. 1 (its back, pale), a tooth's 0 root .. 1 tip.
#   GILLS / MOUTH / EYE below are laid out again in shaders/shark_skin.glsl (mega_skin): keep in step.
# --shots <folder>: pictures of it (Blender's own), jaws shut and open, to judge the shape without the game.
import importlib.util, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('make_shark', os.path.join(HERE, 'make_shark.py'))
M = importlib.util.module_from_spec(spec)
spec.loader.exec_module(M)
import bpy

LB, LT, ZA = M.LB, M.LT, M.ZA
sstep, mix_w, spine_w, yc, body_pt = M.sstep, M.mix_w, M.spine_w, M.yc, M.body_pt

# ---------------------------------------------------------------- the body
M.TAB = np.array([(0.000, 0.000, 0.000, 0.000),
                  (0.004, 0.052, 0.034, 0.026),
                  (0.010, 0.100, 0.080, 0.056),
                  (0.020, 0.160, 0.128, 0.084),
                  (0.050, 0.240, 0.196, 0.126),
                  (0.100, 0.300, 0.250, 0.186),
                  (0.150, 0.356, 0.312, 0.268),
                  (0.220, 0.408, 0.378, 0.350),
                  (0.300, 0.440, 0.436, 0.416),
                  (0.400, 0.450, 0.462, 0.440),
                  (0.500, 0.425, 0.436, 0.414),
                  (0.600, 0.364, 0.376, 0.354),
                  (0.700, 0.280, 0.296, 0.274),
                  (0.800, 0.194, 0.212, 0.188),
                  (0.900, 0.124, 0.134, 0.116),
                  (0.960, 0.100, 0.096, 0.080),
                  (1.000, 0.094, 0.080, 0.068),
                  (1.080, 0.072, 0.058, 0.052)])
M.F_HW, M.F_TOP, M.F_BOT = (M.pchip(M.TAB[:, 0], M.TAB[:, k]) for k in (1, 2, 3))
M.MOUTH_ZF, M.MOUTH_ZC, M.MOUTH_XC = 0.165, 0.745, 0.325
M.mouth_x = lambda z: M.MOUTH_XC * min(max((z - M.MOUTH_ZF) / (M.MOUTH_ZC - M.MOUTH_ZF), 0.0), 1.0) ** 0.47
M.NA = (128, 56, 22)
M.RINGS = ([(0.0, 0.009), (0.10, 0.012), (0.80, 0.0085), (1.36, 0.020), (1.8, 0.030), (3.3, 0.024), (LB, 0.02)],
           [(0.0, 0.022), (0.12, 0.034), (0.75, 0.05), (1.3, 0.08), (3.2, 0.065), (LB, 0.06)],
           [(0.0, 0.06), (0.15, 0.11), (0.9, 0.18), (3.0, 0.14), (LB, 0.14)])
M.PALATE, M.FLOOR = (0.25, 0.055), (0.060, 0.034)
GILL_Z, GILL_SLANT, GILL_V = [0.93, 1.005, 1.08, 1.155, 1.23], 0.09, (0.20, 0.72)
EYE_T, EYE_TH, EYE_R = 0.094, 0.34, 0.030
NS = M.NS
B_PECL2, B_PECR2, B_EYEL, B_EYER, B_GILLL, B_GILLR, B_DORS, B_CAUDU, B_CAUDL = range(NS + 4, NS + 13)


def eye_at():
    c0 = body_pt(EYE_T, EYE_TH)
    ax = np.array([0.0, yc(EYE_T), EYE_T * LB])
    out = (c0 - ax) / np.linalg.norm(c0 - ax)
    return c0 - out * EYE_R * 0.52, out


EYE_C, EYE_OUT = eye_at()


def gill(z, v):
    if v < GILL_V[0] - 0.06 or v > GILL_V[1] + 0.06:
        return 0.0, 0.0
    win = sstep(GILL_V[0] - 0.05, GILL_V[0] + 0.06, v) * (1.0 - sstep(GILL_V[1] - 0.06, GILL_V[1] + 0.05, v))
    d, flap = 0.0, 0.0
    for g in GILL_Z:
        r = z - (g + GILL_SLANT * (v - 0.45))
        d += math.exp(-(r / 0.012) ** 2) * (1.0 + 0.6 * math.tanh(r / 0.006))
        flap = max(flap, sstep(-0.075, -0.012, r) * (1.0 if r < 0.0 else 0.0))        # the flap before each slit
    return 0.0125 * d * win, flap * win


def shape(lod, z, v, th, p):
    ax = np.array([0.0, yc(z / LB), z])
    r = p - ax
    n = r / max(np.linalg.norm(r), 1e-6)
    out = 0.0
    if lod < 2:
        s = math.sin(th)
        # the jaw's muscle swells behind and over the mouth's corner; a furrow runs from the corner to the first slit
        out += 0.030 * math.exp(-((z - 0.74) / 0.13) ** 2 - ((v - 0.40) / 0.17) ** 2)
        out -= 0.010 * math.exp(-((v - 0.27) / 0.030) ** 2) * sstep(0.70, 0.78, z) * (1.0 - sstep(0.84, 0.92, z))
        # the brow over the eye, the socket round it, the cheek's hollow under it
        c = np.array([EYE_C[0] if p[0] >= 0 else -EYE_C[0], EYE_C[1], EYE_C[2]])
        d = p - c
        rr = np.linalg.norm(d)
        up = d[1] / 0.05
        out += 0.017 * math.exp(-((up - 1.0) / 0.55) ** 2 - (d[2] / 0.085) ** 2) * (1.0 if s > -0.2 else 0.0)
        out -= 0.010 * math.exp(-(rr / (EYE_R * 1.25)) ** 4)
        # the skull's ridge down the snout, the shoulders' hump
        out += 0.010 * math.exp(-((th - math.pi / 2) / 0.20) ** 2) * sstep(0.10, 0.5, z) * (1.0 - sstep(0.7, 1.4, z))
        out += 0.012 * math.exp(-((z - 1.42) / 0.30) ** 2) * sstep(0.5, 0.9, s)
        # an old hollow in the left flank where something once bit, and the hide's own unevenness
        if p[0] < 0:
            out -= 0.022 * math.exp(-((z - 2.05) / 0.10) ** 2 - ((v - 0.60) / 0.10) ** 2)
        out += 0.0035 * math.sin(z * 7.3 + 2.0 * math.sin(th * 3.0)) * math.sin(th * 5.0 + z * 2.7) * sstep(0.5, 1.2, z) * (1.0 - sstep(2.8, 3.4, z))
        if lod == 0:
            out -= gill(z, v)[0]
    return p + n * out


M.SHAPE = shape


# ---------------------------------------------------------------- the teeth: broad blades, three rows a jaw
def teeth(S, lod, depth):
    U = M.u_curve()
    seg = np.sqrt(np.sum(np.diff(U, axis=0) ** 2, axis=1))
    arc = np.concatenate([[0.0], np.cumsum(seg)])
    total = arc[-1]
    # lower, inset, width, height, pitch, offset, how far it lies back
    rows = [(False, 0.016, 0.0375, 0.0480, 0.0385, 0.0, 0.10), (False, 0.040, 0.034, 0.041, 0.0385, 0.5, 0.75), (False, 0.062, 0.030, 0.034, 0.0385, 0.0, 1.30),
            (True, 0.013, 0.0280, 0.0440, 0.0330, 0.5, 0.06), (True, 0.032, 0.025, 0.037, 0.0330, 0.0, 0.70), (True, 0.050, 0.022, 0.030, 0.0330, 0.5, 1.25)]
    if lod == 1:
        rows = [rows[0], rows[1], rows[3], rows[4]]
    rng = np.random.RandomState(7)
    nh, nc = ((7, 10), (3, 6))[lod]
    for (lower, inset, wd, ht, pitch, off, back) in rows:
        n = int(total * 0.90 / pitch)
        for side in (1.0, -1.0):
            for k in range(n):
                a = (k + off + (0.5 if side < 0 else 0.0)) * pitch + rng.uniform(-0.002, 0.002)
                gone = rng.uniform() < 0.035                     # (one is missing here and there)
                jit, tilt, slant = rng.uniform(0.88, 1.08), rng.uniform(-0.10, 0.10), rng.uniform(-0.10, 0.10)
                if a > total * 0.90 or a < 0 or (gone and back < 0.5):
                    continue
                i = min(int(np.searchsorted(arc, a)), len(U) - 2)
                z, x = U[i]
                tz, tx = U[min(i + 6, len(U) - 1)] - U[max(i - 6, 0)]
                tl = math.hypot(tz, tx); tz /= tl; tx /= tl
                nz_, nx_ = -tx, tz
                if nz_ * (M.MOUTH_ZC - z) + nx_ * (0.0 - x) < 0:
                    nz_, nx_ = -nz_, -nx_
                bz, bx = z + nz_ * inset, (x + nx_ * inset) * side
                base = np.array([bx, M.belly_y(bz, bx), bz])
                D, rho = (M.FLOOR if lower else M.PALATE)
                base[1] += depth(base, D, rho)[0]
                tang = np.array([tx * side, 0.0, tz]); inw = np.array([nx_ * side, 0.0, nz_])
                upv = np.array([0.0, 1.0 if lower else -1.0, 0.0])
                axis = upv * math.cos(back) + inw * math.sin(back) + tang * (0.16 * (a / total) + tilt)      # (raked toward the corners)
                axis /= np.linalg.norm(axis)
                face = inw - axis * np.dot(inw, axis); face /= np.linalg.norm(face)
                face = face + tang * slant; face /= np.linalg.norm(face)
                wide = np.cross(axis, face); wide /= np.linalg.norm(wide)
                size = (1.0 - 0.50 * (a / total) ** 2.0) * jit
                w = mix_w(spine_w(bz), M.B_JAW, M.jaw_w(bz)) if lower else [(M.B_UJAW, 1.0)]
                rws = []
                for h in range(nh):
                    f = h / (nh - 1.0)
                    # a blade: nearly straight edges that draw in to the point, a little hollow near it; flat outside, round inside
                    hw = 0.5 * wd * size * (1.0 - f) ** (0.86 if lower else 0.80) * (1.0 + 0.10 * math.exp(-f / 0.10)) + 0.0004
                    tk = 0.0058 * size * (1.0 - f) ** 0.7 + 0.0003
                    c = base + axis * (ht * size * f - 0.006) + face * (0.006 * size * math.sin(math.pi * f) - 0.004 * f * f)
                    ring = []
                    for q in range(nc):
                        an = 2 * math.pi * q / nc
                        ca, sa = math.cos(an), math.sin(an)
                        p = c + wide * hw * ca + face * tk * sa * (1.25 if sa > 0 else 0.75) * (1.0 - abs(ca) ** 3 * 0.6)
                        ring.append(S.vert(p, 0.5 + 0.5 * ca + float(rng.randint(3)) * 0.0, 8.0 + min(f, 0.995), w, c))
                    rws.append((ring, c))
                for h in range(nh - 1):
                    for q in range(nc):
                        S.quad(rws[h][0][q], rws[h][0][(q + 1) % nc], rws[h + 1][0][(q + 1) % nc], rws[h + 1][0][q])


M.TEETH = teeth


# ---------------------------------------------------------------- fins
def notch(h, cuts):
    return sum(d * math.exp(-((h - at) / wd) ** 2) for (at, wd, d) in cuts)


def fins(S, lod):
    fin = M.fin
    grey = lambda h, up, cx: 0.92
    big, small = dict(n_span=(64, 16, 6), n_sec=(36, 14, 8)), dict(n_span=(16, 6, 3), n_sec=(16, 8, 6))
    def dors(h, p): return mix_w(spine_w(p[2]), B_DORS, 0.85 * sstep(0.35, 1.0, h))
    fin(S, lod, (0.0, yc(0.42) + M.F_TOP(0.42) - 0.045, 0.385 * LB), (0, 1, 0), (0, 0, 1), 0.60,
        lambda h: 0.42 * h ** 1.22,
        lambda h: 0.62 * (1.0 - h) ** 0.80 + 0.045 - 0.10 * math.exp(-h / 0.07) - notch(h, ((0.47, 0.020, 0.075), (0.53, 0.012, 0.045), (0.76, 0.022, 0.050), (0.90, 0.02, 0.022))),
        0.085, grey, bone=dors, flare=0.9, **big)
    fin(S, lod, (0.0, yc(0.80) + M.F_TOP(0.81) - 0.015, 0.79 * LB), (0, 1, 0.25), (0, 0, 1), 0.13,
        lambda h: 0.08 * h, lambda h: 0.15 * (1.0 - h) ** 0.7 + 0.014, 0.13, grey, **small)
    fin(S, lod, (0.0, yc(0.82) - M.F_BOT(0.83) + 0.015, 0.81 * LB), (0, -1, 0.25), (0, 0, 1), 0.12,
        lambda h: 0.08 * h, lambda h: 0.14 * (1.0 - h) ** 0.7 + 0.014, 0.13, lambda h, up, cx: 0.10, **small)
    for s in (1.0, -1.0):
        tp = 0.325
        pr = body_pt(tp, -0.70)
        root = np.array([s * (abs(pr[0]) - 0.08), pr[1] + 0.03, tp * LB])
        dn, sw = math.radians(20.0), math.radians(30.0)
        span = (s * math.cos(dn) * math.cos(sw), -math.sin(dn), math.cos(dn) * math.sin(sw))
        b0, b1 = (M.B_PECL, B_PECL2) if s < 0 else (M.B_PECR, B_PECR2)
        cuts = ((0.62, 0.018, 0.05), (0.80, 0.020, 0.035)) if s < 0 else ((0.38, 0.016, 0.06), (0.71, 0.014, 0.03))
        fin(S, lod, root, span, (0, 0.10, 1), 1.12,
            lambda h: 0.16 * h * h, lambda h, cuts=cuts: 0.58 * (1.0 - h) ** 0.66 + 0.04 - notch(h, cuts), 0.105,
            lambda h, up, cx: 0.92 if up else 0.10 + 0.8 * sstep(0.72, 0.93, h),
            bone=lambda h, p, b0=b0, b1=b1: mix_w([(b0, 1.0)], b1, sstep(0.25, 0.75, h)), flare=1.0, **big)
        tq = 0.655
        pq = body_pt(tq, -1.05)
        rootq = np.array([s * (abs(pq[0]) - 0.03), pq[1] + 0.03, tq * LB])
        fin(S, lod, rootq, (s * 0.55, -0.75, 0.35), (0, 0, 1), 0.24,
            lambda h: 0.09 * h, lambda h: 0.29 * (1.0 - h) ** 0.7 + 0.02, 0.12, lambda h, up, cx: 0.10, **small)
    for (ang, length, c0, tip, cuts) in ((63.0, 1.16, 0.42, B_CAUDU, ((0.42, 0.018, 0.05), (0.66, 0.022, 0.045))), (-57.0, 0.92, 0.37, B_CAUDL, ((0.55, 0.018, 0.045),))):
        a = math.radians(ang)
        span = np.array([0.0, math.sin(a), math.cos(a)])
        chord = np.array([0.0, -math.cos(a), math.sin(a)]) if ang > 0 else np.array([0.0, math.cos(a), -math.sin(a)])
        root = np.array([0.0, yc(1.0), LB - 0.02]) - chord * 0.14 - span * 0.03
        fin(S, lod, root, span, chord, length,
            lambda h: 0.19 * h * h, lambda h, c0=c0, cuts=cuts: c0 * (1.0 - h) ** 0.70 + 0.030 - notch(h, cuts), 0.10,
            (lambda h, up, cx: 0.92) if ang > 0 else (lambda h, up, cx: 0.75),
            bone=lambda h, p, tip=tip: mix_w(spine_w(p[2]), tip, 0.9 * sstep(0.25, 0.95, h)), flare=0.5, h0=0.0, **big)


def eyes(S, lod):
    if lod == 2:
        return
    nu, nv = ((28, 18), (10, 7))[lod]
    for s, bone in ((-1.0, B_EYEL), (1.0, B_EYER)):
        c = EYE_C * np.array([s, 1.0, 1.0])
        o = EYE_OUT * np.array([s, 1.0, 1.0])
        e1 = np.cross(o, (0.0, 1.0, 0.0)); e1 /= np.linalg.norm(e1)
        e2 = np.cross(e1, o)
        ids = {}
        for i in range(nv + 1):
            la = math.pi * i / nv                    # 0: the front of the eye
            for j in range(nu):
                lo = 2 * math.pi * j / nu
                d = o * math.cos(la) + (e1 * math.cos(lo) + e2 * math.sin(lo)) * math.sin(la)
                ids[(i, j)] = S.vert(c + EYE_R * d, c[2] / LT, 4.0 + min(i / nv, 0.995), [(bone, 1.0)], c)
        for i in range(nv):
            for j in range(nu):
                S.quad(ids[(i, j)], ids[(i, (j + 1) % nu)], ids[(i + 1, (j + 1) % nu)], ids[(i + 1, j)])


def gill_bones(S, lod):
    """the flaps before the slits hang on the gill bones"""
    if lod == 2:
        return
    for i in range(len(S.p)):
        if S.uv[i][1] >= 2.0 or not (0.80 < S.p[i][2] < 1.36):
            continue
        fl = gill(S.p[i][2], S.uv[i][1])[1]
        if fl > 0.01:
            S.w[i] = mix_w(S.w[i], B_GILLL if S.p[i][0] < 0 else B_GILLR, fl)


_bones = M.bones


def bones():
    out = _bones()
    # (the pectorals' roots stand elsewhere than the great white's)
    tips = []
    for idx, s in ((M.B_PECL, -1.0), (M.B_PECR, 1.0)):
        pr = body_pt(0.325, -0.70)
        root = (s * (abs(pr[0]) - 0.08), pr[1] + 0.03, 0.325 * LB + 0.20)
        dn, sw = math.radians(20.0), math.radians(30.0)
        sp = (s * math.cos(dn) * math.cos(sw), -math.sin(dn), math.cos(dn) * math.sin(sw))
        at = lambda k: tuple(root[i] + sp[i] * k for i in range(3))
        out[idx] = (out[idx][0], 2, root, at(1.05))
        tips.append(('pecL2' if s < 0 else 'pecR2', idx, at(0.42), at(1.05)))
    out += tips
    for nm, s in (('eyeL', -1.0), ('eyeR', 1.0)):
        c = EYE_C * np.array([s, 1, 1]); o = c + EYE_OUT * np.array([s, 1, 1]) * EYE_R
        out.append((nm, 0, tuple(c), tuple(o)))
    for nm, s in (('gillL', -1.0), ('gillR', 1.0)):
        out.append((nm, 1, (s * 0.30, 0.0, 0.90), (s * 0.40, 0.0, 1.20)))
    y0 = yc(0.42) + M.F_TOP(0.42)
    out.append(('dors', 4, (0.0, y0 + 0.18, 0.50 * LB), (0.0, y0 + 0.57, 0.58 * LB)))
    out.append(('caudU', NS - 1, (0.0, yc(1.0) + 0.28, 1.05 * LB), (0.0, yc(1.0) + 1.0, 1.18 * LB)))
    out.append(('caudL', NS - 1, (0.0, yc(1.0) - 0.22, 1.05 * LB), (0.0, yc(1.0) - 0.75, 1.16 * LB)))
    return out


M.bones = bones


# ---------------------------------------------------------------- pictures to judge it by
def shots(S, folder):
    def rot_x(p, at, a):
        y, z = p[1] - at[1], p[2] - at[2]
        return np.array([p[0], at[1] + y * math.cos(a) - z * math.sin(a), at[2] + y * math.sin(a) + z * math.cos(a)])
    bl = {b[0]: b for b in bones()}
    names = [b[0] for b in bones()]
    def posed(jaw):
        out = []
        for i in range(len(S.p)):
            p, acc, tot = S.p[i], np.zeros(3), 0.0
            for (b, w) in S.w[i]:
                q = p
                if names[b] == 'jaw': q = rot_x(p, bl['jaw'][2], -0.80 * jaw)
                elif names[b] == 'ujaw': q = p + np.array([0.0, -0.075, -0.030]) * jaw
                if names[b] in ('jaw', 'ujaw', 'spine00', 'eyeL', 'eyeR'): q = rot_x(q, bl['spine01'][2], 0.30 * jaw * jaw)
                acc += q * w; tot += w
            out.append(acc / tot)
        return out
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
    sc.render.resolution_x, sc.render.resolution_y = 900, 560
    w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[0].default_value = (0.35, 0.45, 0.55, 1)
    sun = bpy.data.objects.new('s', bpy.data.lights.new('s', 'SUN')); sun.data.energy = 3.5; sun.rotation_euler = (0.6, 0.5, 0.3); sc.collection.objects.link(sun)
    cols = [(0.22, 0.23, 0.25), (0.16, 0.17, 0.19), (0.01, 0.01, 0.01), (0.35, 0.06, 0.07), (0.85, 0.80, 0.68)]
    mats = []
    for i, c in enumerate(cols):
        m = bpy.data.materials.new('m%d' % i); m.use_nodes = True
        m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (*c, 1)
        m.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = 0.5
        mats.append(m)
    obs = []
    for jaw in (0.0, 1.0):
        T = M.Soup(); T.p, T.tris, T.uv = posed(jaw), S.tris, S.uv
        ob = M.to_blender(T, None, 'mega%d' % int(jaw), 0.0)
        for m in mats: ob.data.materials.append(m)
        for poly, t in zip(ob.data.polygons, ob.data.polygons):
            poly.material_index = min(int(S.uv[ob.data.loops[poly.loop_start].vertex_index][1] / 2.0 + 1e-4), 4)
        obs.append(ob)
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam
    from mathutils import Vector
    for nm, jaw, eye, at, lens in (('side', 0, (7.5, -0.4, 0.4), (0, -0.9, 0), 40), ('front', 1, (1.0, 3.3, -0.5), (0, 0.8, 0), 45), ('face', 1, (0.25, 2.6, -0.25), (0, 0.9, -0.1), 60),
                                   ('head', 0, (2.4, 2.2, 0.2), (0, 0.6, 0), 50), ('below', 0, (2.0, 2.2, -2.2), (0, 0.3, 0), 40), ('top', 0, (3.5, 2.5, 4.0), (0, -0.8, 0), 40)):
        for k, ob in enumerate(obs): ob.hide_render = k != jaw
        cam.location = eye; cam.data.lens = lens
        cam.rotation_euler = (Vector(at) - Vector(eye)).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = os.path.join(folder, 'mega_%s.png' % nm)
        bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    first = None
    for lod in range(3):
        S = M.Soup()
        M.body(S, lod); gill_bones(S, lod); fins(S, lod); eyes(S, lod)
        M.write(S, os.path.join(M.OUT, 'mega_lod%d.qsk' % lod))
        first = first or S
    if '--shots' in sys.argv:
        shots(first, os.path.abspath(sys.argv[sys.argv.index('--shots') + 1]))


main()

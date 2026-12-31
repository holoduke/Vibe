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
sstep, mix_w, yc, body_pt = M.sstep, M.mix_w, M.yc, M.body_pt
_spine_w = M.spine_w


def spine_w(z):
    """as the great white's, but the head's bone lets go over the whole neck: lifted snout, no fold behind it"""
    rest = [(b, w) for b, w in _spine_w(z) if b != 0]
    if z < 0.70 or not rest:
        return [(0, 1.0)] if z < 0.90 else _spine_w(z)
    t = sum(w for _, w in rest)
    return mix_w([(b, w / t) for b, w in rest], 0, 1.0 - sstep(0.72, 1.72, z))


M.spine_w = spine_w

# ---------------------------------------------------------------- the body
# (2026-12-31, third model; the owner: "looks like an eel's mouth". The head had been a ball with the mouth cut round its front. From
# photographs of great whites, jaws shut and open: a CONE of a snout, straight on top, that stands well out before the mouth; the mouth
# under it, half as wide as the trunk behind; the trunk far wider than the head, so head on the snout sits before a great round body)
M.TAB = np.array([(0.000, 0.000, 0.000, 0.000),
                  (0.004, 0.040, 0.036, 0.028),
                  (0.010, 0.068, 0.062, 0.048),
                  (0.020, 0.106, 0.098, 0.076),
                  (0.050, 0.182, 0.170, 0.134),
                  (0.100, 0.262, 0.252, 0.222),
                  (0.150, 0.328, 0.320, 0.306),
                  (0.220, 0.400, 0.400, 0.390),
                  (0.300, 0.450, 0.464, 0.452),
                  (0.400, 0.466, 0.505, 0.476),
                  (0.500, 0.434, 0.470, 0.438),
                  (0.600, 0.366, 0.392, 0.366),
                  (0.700, 0.280, 0.300, 0.278),
                  (0.800, 0.194, 0.212, 0.188),
                  (0.900, 0.124, 0.134, 0.116),
                  (0.960, 0.100, 0.096, 0.080),
                  (1.000, 0.094, 0.080, 0.068),
                  (1.080, 0.072, 0.058, 0.052)])
M.F_HW, M.F_TOP, M.F_BOT = (M.pchip(M.TAB[:, 0], M.TAB[:, k]) for k in (1, 2, 3))
# THE MOUTH: an arch in plan - broad across the front, its sides running straight back to corners under and behind the eye
M.MOUTH_ZF, M.MOUTH_ZC, MOUTH_W = 0.285, 0.790, 0.318


def mouth_x(z):
    a = min(max((z - M.MOUTH_ZF) / (M.MOUTH_ZC - M.MOUTH_ZF), 0.0), 1.0)
    x = MOUTH_W * (1.0 - (1.0 - a) ** 2.3) ** (1.0 / 2.1)
    lim = 0.900 * M.F_HW(z / LB)                                    # (never up the cheek)
    return lim - 0.022 * math.log1p(math.exp((lim - x) / 0.022)) if x > lim - 0.10 else x


M.mouth_x = mouth_x
M.MOUTH_XC = M.mouth_x(M.MOUTH_ZC)
HINGE_Y = M.belly_y(M.MOUTH_ZC, M.MOUTH_XC)


def lip_y(z):
    z = min(max(z, M.MOUTH_ZF), M.MOUTH_ZC)
    return M.belly_y(z, M.mouth_x(z))


def inner(p, zback, floor):
    """the mouth's inside over a point of the jaw's skin: a vaulted palate, a floor with a tongue; both end in the gullet"""
    z, x, d = M.u_nearest(p[2], p[0])
    lip = M.belly_y(z, x)
    q = p.copy()
    if floor:
        y = lip - 0.085 * (1.0 - math.exp(-d / 0.030)) - 0.02 * (1.0 - math.exp(-d / 0.10))
        y += 0.060 * math.exp(-(p[0] / 0.115) ** 4) * sstep(0.10, 0.20, p[2] - M.MOUTH_ZF)               # the tongue
        y = max(y, p[1] + min(0.030, 0.5 * d + 0.004))
        q[0] *= 0.955
    else:
        y = lip + 0.010 * (1.0 - math.exp(-d / 0.010)) + 0.23 * (1.0 - math.exp(-max(d - 0.030, 0.0) / 0.075))
        y += 0.006 * math.sin(p[2] * 95.0) * sstep(0.05, 0.10, d)                                       # (ridges across the palate)
        y = min(y, 0.72 * M.F_TOP(p[2] / LB))
        q[0] *= 0.965
    k = sstep(0.0, 0.15, zback - p[2])
    q[1] = (HINGE_Y - 0.03) * (1.0 - k) + y * k
    q[1] = max(q[1], p[1] + min(0.020, 0.4 * d + 0.003) + (0.0 if floor else 0.004))        # (never out through the cheek under the corner)
    return q, d


M.INNER = inner


def web(S, low):
    """THE SKIN AT THE MOUTH'S CORNERS: from the upper lip to the lower, stretched as the jaw drops, folded inward"""
    for s in (1.0, -1.0):
        up = sorted([v for v in low if S.p[v][0] * s > 0.02 and S.p[v][2] > M.MOUTH_ZC - 0.25], key=lambda v: S.p[v][2])
        if len(up) < 2:
            continue
        rows = 9
        grid = []
        for v in up:
            f = sstep(M.MOUTH_ZC - 0.25, M.MOUTH_ZC - 0.02, S.p[v][2])
            row = []
            for r in range(rows):
                a = r / (rows - 1.0)
                g = 4.0 * a * (1.0 - a)
                p = S.p[v] + np.array([-s * (0.006 + 0.045 * g), 0.0, (0.21 * (1.0 - f)) * g])            # (its free edge a hollow curve)
                p[2] = min(p[2], M.MOUTH_ZC - 0.012); p[0] = s * min(abs(p[0]), M.mouth_x(p[2]) - 0.012 - 0.03 * g)
                w = mix_w(S.w[v], M.B_JAW, a * M.jaw_w(p[2]))
                row.append(S.vert(p, S.p[v][2] / LT, 6.0 + 0.90 + 0.07 * math.sin(a * 22.0), w, p - np.array([s * 0.2, 0.0, 0.0])))
            grid.append(row)
        for i in range(len(grid) - 1):
            for r in range(rows - 1):
                S.quad(grid[i][r], grid[i][r + 1], grid[i + 1][r + 1], grid[i + 1][r])


M.WEB = web
M.NA = (128, 56, 22)
M.RINGS = ([(0.0, 0.009), (0.10, 0.012), (0.80, 0.0085), (1.42, 0.0095), (1.8, 0.028), (3.3, 0.024), (LB, 0.02)],
           [(0.0, 0.022), (0.12, 0.034), (0.75, 0.05), (1.3, 0.08), (3.2, 0.065), (LB, 0.06)],
           [(0.0, 0.06), (0.15, 0.11), (0.9, 0.18), (3.0, 0.14), (LB, 0.14)])
GILL_Z, GILL_SLANT, GILL_V = [0.98, 1.06, 1.14, 1.22, 1.30], 0.13, (0.14, 0.70)
EYE_T, EYE_TH, EYE_R = 0.112, 0.42, 0.029
NS = M.NS
B_PECL2, B_PECR2, B_EYEL, B_EYER, B_GILLL, B_GILLR, B_DORS, B_CAUDU, B_CAUDL = range(NS + 4, NS + 13)


def eye_at():
    c0 = body_pt(EYE_T, EYE_TH)
    ax = np.array([0.0, yc(EYE_T), EYE_T * LB])
    out = (c0 - ax) / np.linalg.norm(c0 - ax)
    return c0 - out * EYE_R * 0.68, out


EYE_C, EYE_OUT = eye_at()


def gill(z, v):
    if v < GILL_V[0] - 0.06 or v > GILL_V[1] + 0.06:
        return 0.0, 0.0
    win = sstep(GILL_V[0] - 0.05, GILL_V[0] + 0.06, v) * (1.0 - sstep(GILL_V[1] - 0.06, GILL_V[1] + 0.05, v))
    d, flap = 0.0, 0.0
    for g in GILL_Z:
        r = z - (g + GILL_SLANT * (v - 0.45))
        d += math.exp(-(r / 0.013) ** 2) * (1.0 + 0.7 * math.tanh(r / 0.006)) - 0.28 * math.exp(-((r + 0.030) / 0.022) ** 2)      # (a flap swells before its slit)
        flap = max(flap, sstep(-0.075, -0.012, r) * (1.0 if r < 0.0 else 0.0))        # the flap before each slit
    return 0.015 * d * win, flap * win


def shape(lod, z, v, th, p):
    ax = np.array([0.0, yc(z / LB), z])
    r = p - ax
    n = r / max(np.linalg.norm(r), 1e-6)
    out = 0.0
    if lod < 2:
        s = math.sin(th)
        # the jaw's muscle swells behind and over the mouth's corner, a second roll of it under the corner; a deep fold between
        out += 0.026 * math.exp(-((z - 0.90) / 0.13) ** 2 - ((v - 0.46) / 0.17) ** 2)
        out += 0.012 * math.exp(-((z - 0.88) / 0.10) ** 2 - ((v - 0.16) / 0.12) ** 2)
        out -= 0.007 * math.exp(-((v - 0.285 + 0.25 * (z - 0.80)) / 0.026) ** 2) * sstep(0.74, 0.79, z) * (1.0 - sstep(0.86, 0.95, z))
        # the lips: a roll along the upper with a furrow over it, a thinner one below; the chin
        if M.MOUTH_ZF - 0.05 < z < M.MOUTH_ZC + 0.03 and s < 0.35:
            dy = p[1] - lip_y(z)
            on = sstep(M.MOUTH_ZF - 0.05, M.MOUTH_ZF + 0.06, z) * (1.0 - sstep(M.MOUTH_ZC - 0.03, M.MOUTH_ZC + 0.03, z)) * sstep(0.10, 0.45, abs(p[0]) / max(M.mouth_x(z), 0.02))
            out += on * (0.016 * math.exp(-((dy - 0.040) / 0.036) ** 2) + 0.010 * math.exp(-((dy + 0.030) / 0.026) ** 2))
        out += 0.070 * math.exp(-((z - 0.50) / 0.20) ** 2) * sstep(-0.15, -0.90, s) * sstep(M.MOUTH_ZF - 0.01, M.MOUTH_ZF + 0.10, z) * sstep(1.0, 0.60, abs(p[0]) / max(M.mouth_x(z), 0.02))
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
    rows = [(False, 0.018, 0.0530, 0.0660, 0.0545, 0.0, 0.02), (False, 0.044, 0.044, 0.046, 0.0545, 0.5, 1.15),
            (True, 0.016, 0.0380, 0.0600, 0.0500, 0.5, -0.06), (True, 0.040, 0.032, 0.042, 0.0500, 0.0, 1.10)]
    if lod == 1:
        rows = [rows[0], rows[2]]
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
                base[1] = inner(base, M.MOUTH_ZC + 0.02, True)[0][1] if lower else M.belly_y(z, x) + (0.010 if back < 0.5 else 0.022)
                tang = np.array([tx * side, 0.0, tz]); inw = np.array([nx_ * side, 0.0, nz_])
                upv = np.array([0.0, 1.0 if lower else -1.0, 0.0])
                axis = upv * math.cos(back) + inw * math.sin(back) + tang * (0.16 * (a / total) + tilt)      # (raked toward the corners)
                axis /= np.linalg.norm(axis)
                face = inw - axis * np.dot(inw, axis); face /= np.linalg.norm(face)
                face = face + tang * slant; face /= np.linalg.norm(face)
                wide = np.cross(axis, face); wide /= np.linalg.norm(wide)
                size = (1.0 - 0.52 * (a / total) ** 1.6) * jit
                w = mix_w(spine_w(bz), M.B_JAW, M.jaw_w(bz)) if lower else mix_w(spine_w(bz), M.B_UJAW, ujaw_w(bz))
                rws = []
                for h in range(nh):
                    f = h / (nh - 1.0)
                    # a blade: nearly straight edges that draw in to the point, a little hollow near it; flat outside, round inside
                    hw = 0.5 * wd * size * (1.0 - f) ** (0.86 if lower else 0.80) * (1.0 + 0.10 * math.exp(-f / 0.10)) + 0.0004
                    tk = 0.0075 * size * (1.0 - f) ** 0.7 + 0.0003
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
    big, small = dict(n_span=(120, 20, 6), n_sec=(40, 14, 8)), dict(n_span=(16, 6, 3), n_sec=(16, 8, 6))
    def dors(h, p): return mix_w(spine_w(p[2]), B_DORS, 0.85 * sstep(0.35, 1.0, h))
    fin(S, lod, (0.0, yc(0.42) + M.F_TOP(0.42) - 0.045, 0.385 * LB), (0, 1, 0), (0, 0, 1), 0.60,
        lambda h: 0.42 * h ** 1.22,
        lambda h: 0.62 * (1.0 - h) ** 0.80 + 0.045 - 0.10 * math.exp(-h / 0.07) - notch(h, ((0.40, 0.013, 0.060), (0.425, 0.008, 0.030), (0.71, 0.010, 0.035))),
        0.105, grey, bone=dors, flare=1.3, whole=lambda h: 0.62 * (1.0 - h) ** 0.80 + 0.045, **big)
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
        cuts = ((0.62, 0.012, 0.04),) if s < 0 else ((0.38, 0.011, 0.045), (0.71, 0.009, 0.022))
        fin(S, lod, root, span, (0, 0.10, 1), 1.12,
            lambda h: 0.27 * h * h, lambda h, cuts=cuts: 0.58 * (1.0 - h) ** 0.72 + 0.035 - notch(h, cuts), 0.125,
            lambda h, up, cx: 0.92 if up else 0.10 + 0.8 * sstep(0.72, 0.93, h),
            bone=lambda h, p, b0=b0, b1=b1: mix_w([(b0, 1.0)], b1, sstep(0.25, 0.75, h)), flare=1.3, whole=lambda h: 0.58 * (1.0 - h) ** 0.72 + 0.035, **big)
        tq = 0.655
        pq = body_pt(tq, -1.05)
        rootq = np.array([s * (abs(pq[0]) - 0.03), pq[1] + 0.03, tq * LB])
        fin(S, lod, rootq, (s * 0.55, -0.75, 0.35), (0, 0, 1), 0.24,
            lambda h: 0.09 * h, lambda h: 0.29 * (1.0 - h) ** 0.7 + 0.02, 0.12, lambda h, up, cx: 0.10, **small)
    for (ang, length, c0, tip, cuts) in ((63.0, 1.16, 0.42, B_CAUDU, ((0.46, 0.010, 0.035),)), (-57.0, 0.92, 0.37, B_CAUDL, ((0.58, 0.009, 0.028),))):
        a = math.radians(ang)
        span = np.array([0.0, math.sin(a), math.cos(a)])
        chord = np.array([0.0, -math.cos(a), math.sin(a)]) if ang > 0 else np.array([0.0, math.cos(a), -math.sin(a)])
        root = np.array([0.0, yc(1.0), LB - 0.02]) - chord * 0.14 - span * 0.03
        fin(S, lod, root, span, chord, length,
            lambda h: 0.19 * h * h, lambda h, c0=c0, cuts=cuts: c0 * (1.0 - h) ** 0.70 + 0.030 - notch(h, cuts), 0.10,
            (lambda h, up, cx: 0.92) if ang > 0 else (lambda h, up, cx: 0.75),
            bone=lambda h, p, tip=tip: mix_w(spine_w(p[2]), tip, 0.9 * sstep(0.25, 0.95, h)), flare=0.7, h0=0.0, whole=lambda h, c0=c0: c0 * (1.0 - h) ** 0.70 + 0.030, **big)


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
        if S.uv[i][1] >= 2.0 or not (0.84 < S.p[i][2] < 1.44):
            continue
        fl = gill(S.p[i][2], S.uv[i][1])[1]
        if fl > 0.01:
            S.w[i] = mix_w(S.w[i], B_GILLL if S.p[i][0] < 0 else B_GILLR, 0.4 * fl)      # (0.4: the lifted head must not tear them off; sharks.cpp breathes the deeper)


def throat_w(z, y):
    """the jaw's swing at a point of the skin under the hinge: far down it reaches back behind the hinge, so the throat stretches"""
    b = min(max((HINGE_Y - y) / 0.24, 0.0), 1.0)
    return sstep(M.MOUTH_ZC + 0.02 + 0.40 * b, M.MOUTH_ZC - 0.13 - 0.10 * b, z)


def ujaw_w(z):
    """how much of the upper jaw's way down a point at z takes: all of it at the front, none at the corners"""
    return 1.0 - sstep(M.MOUTH_ZC - 0.30, M.MOUTH_ZC - 0.03, z)


def upper(S):
    """THE UPPER JAW is loose under the skull and is pushed out and down in a bite: the lip over it goes along (a thick white roll
    round the gape), the skin above it stretches; within, the gum goes with the lip and the palate stays"""
    for i in range(len(S.p)):
        z, part = S.p[i][2], int(S.uv[i][1] / 2.0 + 1e-6)
        if part not in (0, 3) or not (M.MOUTH_ZF - 0.16 < z < M.MOUTH_ZC) or any(b == M.B_JAW for b, _ in S.w[i]):
            continue
        q = min(max(z, M.MOUTH_ZF), M.MOUTH_ZC)
        zz, x, d = M.u_nearest(z, S.p[i][0])
        if part == 0:
            d = math.sqrt(d * d + (S.p[i][1] - M.belly_y(zz, abs(x))) ** 2)
        k = (1.0 - sstep(0.02, 0.17, d)) if part == 0 else (1.0 - sstep(0.05, 0.13, d))
        S.w[i] = mix_w([bw for bw in spine_w(z)], M.B_UJAW, k * ujaw_w(q))


def throat(S):
    for i in range(len(S.p)):
        z, y = S.p[i][2], S.p[i][1]
        if S.uv[i][1] >= 2.0 or not (0.45 < z < 1.25) or y > HINGE_Y:
            continue
        if z >= M.MOUTH_ZC or any(b == M.B_JAW for b, _ in S.w[i]):
            S.w[i] = mix_w([bw for bw in spine_w(z)], M.B_JAW, throat_w(z, y))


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
JAW_OPEN, UJAW_WAY, SNOUT_UP = 0.80, (0.0, -0.066, -0.050), 0.44      # (as people/sharks.cpp poses it)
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
                if names[b] == 'jaw': q = rot_x(p, bl['jaw'][2], -JAW_OPEN * jaw)
                elif names[b] == 'ujaw': q = p + np.array(UJAW_WAY) * jaw
                if names[b] in ('jaw', 'ujaw', 'spine00', 'eyeL', 'eyeR'): q = rot_x(q, bl['spine01'][2], SNOUT_UP * jaw * jaw)
                acc += q * w; tot += w
            out.append(acc / tot)
        return out
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
    sc.render.resolution_x, sc.render.resolution_y = 900, 560
    w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[0].default_value = (0.35, 0.45, 0.55, 1)
    sun = bpy.data.objects.new('s', bpy.data.lights.new('s', 'SUN')); sun.data.energy = 3.5; sun.rotation_euler = (0.6, 0.5, 0.3); sc.collection.objects.link(sun)
    cols = [(0.10, 0.11, 0.12), (0.10, 0.11, 0.12), (0.01, 0.01, 0.01), (0.25, 0.03, 0.04), (0.85, 0.80, 0.68), (0.62, 0.62, 0.61)]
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
            u = S.uv[ob.data.loops[poly.loop_start].vertex_index]; k = min(int(u[1] / 2.0 + 1e-4), 4)
            poly.material_index = 5 if (k == 0 and u[1] < 0.52) or (k == 1 and u[1] - 2.0 < 0.5) else k
        obs.append(ob)
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam
    from mathutils import Vector
    for nm, jaw, eye, at, lens in (('side', 0, (7.5, -0.4, 0.4), (0, -0.9, 0), 40), ('gape', 1, (2.9, 2.6, -0.5), (0, 0.72, 0.02), 55), ('front', 0, (0.9, 4.6, -0.2), (0, 0.8, 0), 60), ('face', 1, (0.45, 4.2, -0.45), (0, 0.9, 0.0), 60),
                                   ('head', 0, (2.6, 2.6, 0.0), (0, 0.55, 0), 50), ('bite', 1, (3.4, 1.2, -0.2), (0, 0.6, 0.0), 55)):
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
        M.body(S, lod); throat(S); upper(S); gill_bones(S, lod); fins(S, lod); eyes(S, lod)
        M.write(S, os.path.join(M.OUT, 'mega_lod%d.qsk' % lod))
        first = first or S
    if '--shots' in sys.argv:
        shots(first, os.path.abspath(sys.argv[sys.argv.index('--shots') + 1]))


main()

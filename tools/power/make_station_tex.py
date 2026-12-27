# The power station's own textures (texture slots kTexNuclear + 0 .. 3, world_textures.cpp; 2026-12-19, agent "nuclear"):
#   "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools/power/make_station_tex.py
# Output (levels/city/places/power_station/tex/ - inside the package's folder, so a release ships them with it), each painted
# in numpy from periodic noise (seamless by construction), sRGB, the relief as <name>_h.png (the engine makes the normal
# map from it, as the shopping centre's):
#   concrete.png  1024^2 = 4 m (material `tile 4`): cast-in-place concrete - aggregate speckle, cloudy cement tone, the
#                 climbing formwork's 1 m lifts (a fine sunk joint), 2 m panels with tie holes, rain streaks from the
#                 joints, white efflorescence runs below some of them.
#   steel.png     1024^2 = 2 m (`tile 2`): profiled cladding sheet - a trapezoidal rib every 0.2 m (the relief), the paint's
#                 faint roller marks, rows of fixings at the sheet ends, a lap joint, chips to primer and rust spots.
#   grating.png   1024^2 = 1 m (`tile 1`): galvanised open-mesh grating, bearing bars 30 mm apart, cross bars every
#                 100 mm; the holes are near-black (no alpha test on the model's parts: the dark reads as depth).
#   screens.png   2048 x 1024: eight 512^2 cells of what the control room's screens show (mimic diagrams of the plant,
#                 trends, an alarm list, a reactor overview) - lit by the material's glow (a self-lit textured part).
# The world-space weathering over all of it (large blotches, streaks down walls, rust bleed) is the shader's:
# shaders/nuke_finish.glsl.
import bpy, math, os
import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
OUT = os.path.join(ROOT, 'levels', 'city', 'places', 'power_station', 'tex')
os.makedirs(OUT, exist_ok=True)


def log(*a): print('[stationtex]', *a, flush=True)


def save(name, rgb, h=None, alpha=None):
    """rgb: (H, W, 3) 0..1 sRGB, row 0 the top; h: (H, W) or None."""
    H, W = rgb.shape[:2]
    for nm, data in ((name, rgb), (name + '_h', h)):
        if data is None: continue
        img = bpy.data.images.new(nm, W, H, alpha=True)
        px = np.ones((H, W, 4), np.float32)
        if alpha is not None and nm == name: px[:, :, 3] = alpha          # (the grating: its bars - cut by cube_main_surfaces.glsl)
        if data.ndim == 2: px[:, :, 0] = px[:, :, 1] = px[:, :, 2] = data
        else: px[:, :, :3] = data
        img.pixels.foreach_set(np.ascontiguousarray(np.clip(px[::-1], 0, 1)).ravel())
        img.filepath_raw = os.path.join(OUT, nm + '.png'); img.file_format = 'PNG'
        img.save()
        bpy.data.images.remove(img)
        log('wrote', nm + '.png', W, 'x', H)


def pnoise(n, scale_px, seed, sx=1.0, sy=1.0):
    """Band-limited noise of about `scale_px` features (stretched sx across, sy down), periodic over n."""
    r = np.random.RandomState(seed)
    f = np.fft.fftfreq(n)
    fx, fy = np.meshgrid(f, f)
    k = np.sqrt((fx * scale_px * sx) ** 2 + (fy * scale_px * sy) ** 2)
    x = np.real(np.fft.ifft2(np.fft.fft2(r.randn(n, n)) * np.exp(-k * k * 2.0)))
    x -= x.mean(); x /= x.std() + 1e-9
    return x.astype(np.float32)


def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# ------------------------------------------------------------------ concrete
def concrete():
    n = 1024; px_m = n / 4.0
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    tone = 0.66 + 0.035 * pnoise(n, 120.0, 1) + 0.02 * pnoise(n, 30.0, 2)
    speck = pnoise(n, 1.2, 3)
    tone += 0.035 * np.clip(speck, -2, 2) * 0.5
    pores = (pnoise(n, 1.6, 4) > 2.3).astype(np.float32)
    tone -= 0.12 * pores
    h = 0.55 + 0.05 * pnoise(n, 6.0, 5) - 0.25 * pores
    # the lifts: a joint every 1 m (4 per tile), the panel joints every 2 m, staggered by lift
    lift = (y % px_m)
    joint = sstep(3.0, 0.0, np.minimum(lift, px_m - lift))
    row = np.floor(y / px_m)
    xp = (x + (row % 2) * px_m) % (2 * px_m)
    pj = sstep(2.0, 0.0, np.minimum(xp, 2 * px_m - xp))
    tone -= 0.10 * joint + 0.06 * pj
    h -= 0.35 * joint + 0.2 * pj
    # tie holes: in each panel at a quarter and three quarters of its width, at the lift's middle
    for k in range(4):
        for j in range(4):
            cy = k * px_m + px_m * 0.5
            cx = j * px_m + px_m * 0.25 + (k % 2) * px_m * 0.5
            r2 = (x - cx) ** 2 + (y - cy) ** 2
            hole = sstep(36.0, 16.0, r2)
            tone -= 0.22 * hole; h -= 0.5 * hole
            ring = sstep(110.0, 60.0, r2) * (1 - hole)
            tone += 0.03 * ring
    # rain streaks: long vertical bands of darker cement, strongest just under a joint
    streak = np.clip(pnoise(n, 14.0, 6, sx=1.0, sy=15.0), 0, None)
    below = np.exp(-lift / (px_m * 0.55))
    tone -= 0.05 * streak * (0.5 + below)
    # efflorescence: pale runs starting at a joint, a few
    eff = np.clip(pnoise(n, 10.0, 7, sx=1.0, sy=6.0) - 1.2, 0, None) * np.exp(-lift / (px_m * 0.25))
    tone += 0.25 * np.clip(eff, 0, 1)
    rgb = np.stack([tone * 1.0, tone * 0.99, tone * 0.955], -1)
    save('concrete', np.clip(rgb, 0, 1), np.clip(h, 0, 1))


# ------------------------------------------------------------------ profiled steel cladding
def steel():
    n = 1024; px_m = n / 2.0; pitch = px_m * 0.2
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    u = (x % pitch) / pitch
    # trapezoid: crest 0.18 of the pitch, flanks 0.12 each, pan the rest
    prof = np.where(u < 0.18, 1.0, np.where(u < 0.30, 1.0 - (u - 0.18) / 0.12, np.where(u < 0.88, 0.0, (u - 0.88) / 0.12)))
    h = 0.25 + 0.55 * prof
    tone = 0.80 + 0.015 * pnoise(n, 60.0, 11) + 0.012 * pnoise(n, 3.0, 12, sx=1.0, sy=20.0)
    tone -= 0.07 * ((prof > 0.02) & (prof < 0.98))           # the flanks a shade darker (they face sideways)
    # the sheet ends: a lap joint across at the tile's top, rows of fixings in the pans 6 cm under and over it
    lap = sstep(3.0, 0.0, np.minimum(y, n - y))
    tone -= 0.12 * lap; h -= 0.1 * lap
    for yy in (30.0, n - 30.0, n * 0.5):
        for k in range(int(n / pitch)):
            cx = k * pitch + pitch * 0.59
            r2 = (x - cx) ** 2 + (y - yy) ** 2
            head = sstep(30.0, 12.0, r2)
            tone = tone * (1 - head) + 0.55 * head; h += 0.15 * head
    rgb = np.stack([tone, tone * 1.0, tone * 1.01], -1)
    # chips to the grey primer and rust spots (few: the shader's world mask adds the bleed and the grime)
    chip = (pnoise(n, 2.5, 13) > 3.0).astype(np.float32)
    rust = np.clip(pnoise(n, 4.0, 14) - 2.6, 0, 1)
    rgb = rgb * (1 - chip[..., None]) + np.array([0.48, 0.48, 0.47]) * chip[..., None]
    rgb = rgb * (1 - rust[..., None]) + np.array([0.45, 0.24, 0.12]) * rust[..., None]
    h -= 0.05 * chip
    save('steel', np.clip(rgb, 0, 1), np.clip(h, 0, 1))


# ------------------------------------------------------------------ grating
def grating():
    n = 1024; px_m = float(n)
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    bear = (x % (0.03 * px_m)) < 4.0                       # bearing bars, 30 mm apart, 4 mm thick
    cross = (y % (0.1 * px_m)) < 6.0                       # cross bars every 100 mm
    metal = (bear | cross).astype(np.float32)
    g = 0.70 + 0.04 * pnoise(n, 20.0, 21) + 0.03 * pnoise(n, 2.0, 22)
    g -= 0.10 * np.clip(pnoise(n, 40.0, 23) - 0.8, 0, 1)                # zinc dulled in patches
    tone = metal * g + (1 - metal) * 0.05
    h = metal * (0.8 + 0.2 * bear) + (1 - metal) * 0.0
    rgb = np.stack([tone, tone * 1.01, tone * 1.02], -1)
    save('grating', np.clip(rgb, 0, 1), np.clip(h, 0, 1), metal)


# ------------------------------------------------------------------ the screens' atlas
def screens():
    W, H, c = 2048, 1024, 512
    img = np.zeros((H, W, 3), np.float32)
    bg = np.array([0.05, 0.10, 0.16])
    img[:] = bg
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)

    def line(x0, y0, x1, y1, col, w=3.0):
        L = math.hypot(x1 - x0, y1 - y0) + 1e-6
        x0_, x1_ = int(max(0, min(x0, x1) - w - 1)), int(min(W, max(x0, x1) + w + 2))
        y0_, y1_ = int(max(0, min(y0, y1) - w - 1)), int(min(H, max(y0, y1) + w + 2))
        X, Y = xx[y0_:y1_, x0_:x1_], yy[y0_:y1_, x0_:x1_]
        t = np.clip(((X - x0) * (x1 - x0) + (Y - y0) * (y1 - y0)) / (L * L), 0, 1)
        d = np.hypot(X - (x0 + t * (x1 - x0)), Y - (y0 + t * (y1 - y0)))
        a = sstep(w * 0.5 + 0.8, w * 0.5 - 0.2, d)[..., None]
        img[y0_:y1_, x0_:x1_] = img[y0_:y1_, x0_:x1_] * (1 - a) + np.array(col) * a

    def box(x0, y0, x1, y1, col, fill=None, w=3.0):
        if fill is not None: img[int(y0):int(y1), int(x0):int(x1)] = fill
        for (a, b, cc, d) in ((x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)): line(a, b, cc, d, col, w)

    def circle(cx, cy, r, col, fill=None, w=3.0):
        d = np.hypot(xx - cx, yy - cy)
        if fill is not None: img[d < r] = fill
        a = sstep(w * 0.5 + 0.8, w * 0.5 - 0.2, np.abs(d - r))[..., None]
        img[:] = img * (1 - a) + np.array(col) * a

    SEG = {'0': 'abcdef', '1': 'bc', '2': 'abged', '3': 'abgcd', '4': 'fgbc', '5': 'afgcd', '6': 'afgedc', '7': 'abc', '8': 'abcdefg', '9': 'abcdfg', '.': ''}

    def digits(s, x, y, h, col):
        """Seven-segment figures, h px high, from (x, y) the top left."""
        w = h * 0.5
        for ch in s:
            sg = SEG.get(ch, '')
            P = {'a': ((0, 0), (1, 0)), 'b': ((1, 0), (1, 0.5)), 'c': ((1, 0.5), (1, 1)), 'd': ((0, 1), (1, 1)), 'e': ((0, 0.5), (0, 1)), 'f': ((0, 0), (0, 0.5)), 'g': ((0, 0.5), (1, 0.5))}
            for k in sg:
                (a0, b0), (a1, b1) = P[k]
                line(x + a0 * w, y + b0 * h, x + a1 * w, y + b1 * h, col, max(2.0, h * 0.12))
            if ch == '.': circle(x + w * 0.2, y + h, 2.5, col, col, 1.0)
            x += w * 1.6

    WHITE, GREEN, RED, AMBER, CYAN, GREY = (0.92, 0.94, 0.95), (0.25, 0.9, 0.35), (0.95, 0.25, 0.2), (1.0, 0.72, 0.15), (0.35, 0.8, 0.95), (0.45, 0.52, 0.6)
    rng = np.random.RandomState(31)

    def header(cx0, cy0):
        img[cy0:cy0 + 34, cx0:cx0 + c] = (0.12, 0.2, 0.3)
        for k in range(6): img[cy0 + 10:cy0 + 24, cx0 + 14 + k * 30:cx0 + 36 + k * 30] = GREY
        digits('1342', cx0 + c - 110, cy0 + 8, 18, WHITE)

    def valve(x, y, col, s=12):
        line(x - s, y - s * 0.7, x + s, y + s * 0.7, col, 3); line(x - s, y + s * 0.7, x + s, y - s * 0.7, col, 3)
        line(x - s, y - s * 0.7, x - s, y + s * 0.7, col, 3); line(x + s, y - s * 0.7, x + s, y + s * 0.7, col, 3)

    def pump(x, y, col):
        circle(x, y, 18, col, None, 3); line(x, y - 18, x + 22, y - 18, col, 3)

    # cell 0: the primary circuit - the reactor vessel, two steam generators, pumps, the pressuriser
    def cell_primary(cx0, cy0):
        header(cx0, cy0)
        box(cx0 + 216, cy0 + 150, cx0 + 296, cy0 + 380, WHITE, (0.1, 0.16, 0.24))
        for k in range(5): img[cy0 + 260 + k * 18:cy0 + 270 + k * 18, cx0 + 232:cx0 + 280] = AMBER
        for sx in (90, 422):
            box(cx0 + sx - 34, cy0 + 110, cx0 + sx + 34, cy0 + 330, WHITE, (0.1, 0.16, 0.24))
            line(cx0 + sx, cy0 + 330, cx0 + sx, cy0 + 420, RED, 5); line(cx0 + sx, cy0 + 420, cx0 + 256, cy0 + 420, RED, 5)
            line(cx0 + 256, cy0 + 380, cx0 + 256, cy0 + 420, RED, 5)
            line(cx0 + (sx + 34 if sx < 256 else sx - 34), cy0 + 200, cx0 + (216 if sx < 256 else 296), cy0 + 200, RED, 5)
            pump(cx0 + (sx + 70 if sx < 256 else sx - 70), cy0 + 420, GREEN)
            line(cx0 + sx, cy0 + 110, cx0 + sx, cy0 + 60, CYAN, 4)
            digits('%d' % (283 + sx % 7), cx0 + sx - 30, cy0 + 345, 16, GREEN)
        box(cx0 + 340, cy0 + 70, cx0 + 370, cy0 + 150, WHITE, (0.1, 0.16, 0.24)); line(cx0 + 355, cy0 + 150, cx0 + 355, cy0 + 200, RED, 3)
        digits('15.5', cx0 + 380, cy0 + 80, 18, AMBER)
        digits('100.0', cx0 + 200, cy0 + 455, 26, GREEN)

    # cell 1: the steam and feed water - turbine, condenser, feed pumps, heaters
    def cell_steam(cx0, cy0):
        header(cx0, cy0)
        pts = [(60, 120), (150, 160), (250, 160), (330, 140), (450, 120)]
        box(cx0 + 150, cy0 + 120, cx0 + 360, cy0 + 220, WHITE, (0.1, 0.16, 0.24))
        line(cx0 + 150, cy0 + 120, cx0 + 360, cy0 + 100, WHITE, 3); line(cx0 + 150, cy0 + 220, cx0 + 360, cy0 + 240, WHITE, 3)
        line(cx0 + 40, cy0 + 170, cx0 + 150, cy0 + 170, CYAN, 5); valve(cx0 + 100, cy0 + 170, GREEN)
        circle(cx0 + 430, cy0 + 170, 34, WHITE, (0.1, 0.16, 0.24)); line(cx0 + 360, cy0 + 170, cx0 + 396, cy0 + 170, WHITE, 4)
        box(cx0 + 170, cy0 + 270, cx0 + 340, cy0 + 330, WHITE, (0.1, 0.16, 0.24))
        line(cx0 + 255, cy0 + 240, cx0 + 255, cy0 + 270, CYAN, 4)
        for k, px in enumerate((150, 255, 360)):
            pump(cx0 + px, cy0 + 400, GREEN if k != 2 else GREY)
            line(cx0 + 255, cy0 + 330, cx0 + px, cy0 + 382, CYAN, 3)
            line(cx0 + px, cy0 + 418, cx0 + px, cy0 + 460, CYAN, 3)
        line(cx0 + 150, cy0 + 460, cx0 + 40, cy0 + 460, CYAN, 4); line(cx0 + 40, cy0 + 460, cx0 + 40, cy0 + 170, CYAN, 4)
        valve(cx0 + 40, cy0 + 300, AMBER)
        digits('6.9', cx0 + 60, cy0 + 125, 16, GREEN); digits('3000', cx0 + 200, cy0 + 150, 20, GREEN); digits('1301', cx0 + 400, cy0 + 220, 18, AMBER)

    # cell 2: trends - four traces on a grid
    def cell_trend(cx0, cy0):
        header(cx0, cy0)
        for k in range(9): line(cx0 + 40, cy0 + 60 + k * 50, cx0 + 490, cy0 + 60 + k * 50, (0.15, 0.24, 0.32), 1.5)
        for k in range(10): line(cx0 + 40 + k * 50, cy0 + 60, cx0 + 40 + k * 50, cy0 + 460, (0.15, 0.24, 0.32), 1.5)
        for (col, base, amp, seed) in ((GREEN, 150, 20, 1), (AMBER, 260, 35, 2), (CYAN, 330, 15, 3), (RED, 410, 8, 4)):
            r = np.random.RandomState(seed); v = base; prev = None
            for k in range(46):
                v += r.randn() * amp * 0.25; v += (base - v) * 0.15
                p = (cx0 + 40 + k * 10, cy0 + v)
                if prev: line(prev[0], prev[1], p[0], p[1], col, 2.5)
                prev = p

    # cell 3: the alarm list - rows of messages (bars), a few active in red / amber
    def cell_alarms(cx0, cy0):
        header(cx0, cy0)
        for k in range(18):
            yv = cy0 + 50 + k * 25
            col = RED if k in (2, 7) else AMBER if k in (3, 11, 12) else GREY
            img[yv:yv + 14, cx0 + 20:cx0 + 70] = col
            ln = 160 + rng.randint(0, 220)
            img[yv + 3:yv + 11, cx0 + 90:cx0 + 90 + ln] = WHITE if col is not GREY else (0.6, 0.65, 0.7)
            digits('%02d%02d' % (13, k * 3 % 60), cx0 + 440, yv, 12, (0.6, 0.65, 0.7))

    # cell 4: the core map - fuel assemblies coloured by power
    def cell_core(cx0, cy0):
        header(cx0, cy0)
        for i in range(15):
            for j in range(15):
                if math.hypot(i - 7, j - 7) > 7.4: continue
                v = 1.0 - math.hypot(i - 7, j - 7) / 9.0 + rng.rand() * 0.08
                col = (0.2 + 0.8 * v, 0.9 - 0.5 * abs(v - 0.6), 1.0 - v)
                x0, y0 = cx0 + 70 + i * 25, cy0 + 70 + j * 25
                img[y0:y0 + 22, x0:x0 + 22] = col
        digits('100.0', cx0 + 160, cy0 + 455, 24, GREEN)

    # cell 5: the electrical one-line - the generator, its transformer, the busbars, breakers
    def cell_elec(cx0, cy0):
        header(cx0, cy0)
        circle(cx0 + 256, cy0 + 420, 34, WHITE); digits('1', cx0 + 248, cy0 + 405, 26, WHITE)
        line(cx0 + 256, cy0 + 386, cx0 + 256, cy0 + 300, WHITE, 4)
        circle(cx0 + 256, cy0 + 280, 22, WHITE); circle(cx0 + 256, cy0 + 250, 22, WHITE)
        line(cx0 + 256, cy0 + 228, cx0 + 256, cy0 + 170, WHITE, 4)
        for yb in (170, 110):
            line(cx0 + 50, cy0 + yb, cx0 + 460, cy0 + yb, RED if yb == 110 else GREEN, 6)
        for k in range(5):
            xb = cx0 + 80 + k * 90
            box(xb - 12, cy0 + 125, xb + 12, cy0 + 155, GREEN if k != 3 else RED, GREEN if k != 3 else None)
            line(xb, cy0 + 110, xb, cy0 + 125, WHITE, 3); line(xb, cy0 + 155, xb, cy0 + 170, WHITE, 3)
            line(xb, cy0 + 110, xb, cy0 + 60, WHITE, 3)
        digits('1350', cx0 + 300, cy0 + 400, 22, GREEN); digits('400', cx0 + 380, cy0 + 70, 18, AMBER)

    # cells 6, 7: the panels' mimic board (light grey, coloured process lines, lamp windows) and a CCTV view
    def cell_board(cx0, cy0):
        img[cy0:cy0 + c, cx0:cx0 + c] = (0.70, 0.71, 0.69)
        for (y0, col) in ((120, (0.15, 0.55, 0.2)), (260, (0.8, 0.15, 0.1)), (400, (0.15, 0.35, 0.75))):
            line(cx0 + 20, cy0 + y0, cx0 + 492, cy0 + y0, col, 8)
            for k in range(4): line(cx0 + 80 + k * 110, cy0 + y0, cx0 + 80 + k * 110, cy0 + y0 - 60, col, 6)
            for k in range(4):
                x = cx0 + 80 + k * 110
                img[cy0 + y0 - 80:cy0 + y0 - 60, x - 12:x + 12] = (0.95, 0.95, 0.85) if (k + y0) % 3 else (0.2, 0.9, 0.3)
        for k in range(8):
            x = cx0 + 40 + k * 58
            img[cy0 + 460:cy0 + 490, x:x + 40] = (0.15, 0.15, 0.15)
            img[cy0 + 466:cy0 + 484, x + 6:x + 34] = (0.85, 0.85, 0.80)

    def cell_cctv(cx0, cy0):
        t = 0.25 + 0.15 * (yy[cy0:cy0 + c, cx0:cx0 + c] - cy0) / c
        img[cy0:cy0 + c, cx0:cx0 + c] = np.stack([t * 0.9, t, t * 0.95], -1)
        img[cy0 + 300:cy0 + c, cx0:cx0 + c] = (0.33, 0.34, 0.33)
        for k in range(8): line(cx0 + k * 70, cy0 + 300, cx0 + k * 70 + 30, cy0 + 120, (0.45, 0.47, 0.48), 3)
        line(cx0, cy0 + 120, cx0 + c, cy0 + 120, (0.45, 0.47, 0.48), 3)
        img[cy0 + 10:cy0 + 30, cx0 + 10:cx0 + 140] = (0.9, 0.9, 0.9)

    for k, f in enumerate((cell_primary, cell_steam, cell_trend, cell_alarms, cell_core, cell_elec, cell_board, cell_cctv)):
        f((k % 4) * c, (k // 4) * c)
        # a thin bezel line round each cell
        x0, y0 = (k % 4) * c, (k // 4) * c
        img[y0:y0 + 3, x0:x0 + c] = 0.0; img[y0 + c - 3:y0 + c, x0:x0 + c] = 0.0
        img[y0:y0 + c, x0:x0 + 3] = 0.0; img[y0:y0 + c, x0 + c - 3:x0 + c] = 0.0
    save('screens', np.clip(img, 0, 1))


concrete()
steel()
grating()
screens()

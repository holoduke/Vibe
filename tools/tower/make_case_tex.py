# The evidence wall of apartment 3304 and its pictures: ONE sheet, levels/city/places/tower/tex/case.jpg (texture slot kTexCase),
# and tools/tower/case_cells.json - where each picture lies on it: name: [u0, v0, u1, v1, pixels wide, pixels high].
# Every photograph is a picture of the game itself (tools/tower/case_src/*.jpg); papers, map and handwriting are drawn here.
# Run:  python tools/tower/make_case_tex.py [sheet.png]     (needs Pillow; then make_tower.py -- --salon-only)
import json, math, os, random, sys
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont, ImageChops, ImageOps
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); SRC = os.path.join(HERE, 'case_src')
N = 4096
rnd = random.Random(41)
FD = 'C:/Windows/Fonts/'
def font(n, s): return ImageFont.truetype(FD + n, s)
HAND, TYPE, TYPEB, SERIF, SERIFB = 'Inkfree.ttf', 'cour.ttf', 'courbd.ttf', 'georgia.ttf', 'georgiab.ttf'
RED, INK, BLUE = (176, 22, 18), (34, 32, 36), (30, 48, 110)
cells = {}


def src(n): return Image.open(os.path.join(SRC, n + '.jpg')).convert('RGB')


def paper(w, h, c=(236, 230, 214), stain=0.05):
    """A sheet of paper: fibres, a slightly darker edge."""
    n = Image.effect_noise((w // 2, h // 2), 26).resize((w, h)).filter(ImageFilter.GaussianBlur(0.7))
    im = Image.merge('RGB', [n.point(lambda v, k=k: int(min(255, k + (v - 128) * 0.10))) for k in c])
    e = Image.new('L', (w, h), 255); d = ImageDraw.Draw(e); d.rectangle((0, 0, w - 1, h - 1), outline=0, width=max(3, w // 60))
    e = e.filter(ImageFilter.GaussianBlur(w // 18)).point(lambda v: int(255 - (255 - v) * stain * 6))
    return ImageChops.multiply(im, Image.merge('RGB', [e, e, e.point(lambda v: int(v * 0.985))]))


def hand(im, xy, s, size, c=INK, turn=0.0, f=HAND, bold=1):
    """Handwriting: a line laid down with a little turn."""
    ft = font(f, size); b = ft.getbbox(s, stroke_width=bold)
    L = Image.new('L', (b[2] - b[0] + 8, b[3] - b[1] + 8), 0); ImageDraw.Draw(L).text((4 - b[0], 4 - b[1]), s, font=ft, fill=235, stroke_width=bold, stroke_fill=235)
    L = L.rotate(turn, expand=True, resample=Image.BICUBIC); im.paste(Image.new('RGB', L.size, c), (int(xy[0]), int(xy[1])), L)


def ring(im, box, c=RED, w=6, turns=1.12):
    """A circle drawn by hand: it does not quite close."""
    d = ImageDraw.Draw(im); x0, y0, x1, y1 = box; p = []
    for k in range(70):
        t = -1.9 + turns * math.tau * k / 69; r = 1.0 + 0.05 * math.sin(t * 1.7 + 0.8) + 0.04 * k / 69
        p.append((0.5 * (x0 + x1) + 0.5 * (x1 - x0) * r * math.cos(t), 0.5 * (y0 + y1) + 0.5 * (y1 - y0) * r * math.sin(t)))
    d.line(p, fill=c, width=w, joint='curve')


def arrow(im, a, b, c=RED, w=6):
    d = ImageDraw.Draw(im); d.line((a, b), fill=c, width=w); t = math.atan2(b[1] - a[1], b[0] - a[0])
    for s in (2.6, -2.6): d.line((b, (b[0] + 5 * w * math.cos(t + s), b[1] + 5 * w * math.sin(t + s))), fill=c, width=w)


def photo(name, crop, w, h, bright=1.0, sat=1.0, contrast=1.0, foot=0, mono=False, border=16):
    """A print: the picture cropped (fractions of it), graded, with a white border (foot: more below, for writing on)."""
    im = src(name); W, H = im.size
    im = im.crop((int(crop[0] * W), int(crop[1] * H), int(crop[2] * W), int(crop[3] * H)))
    im = ImageOps.fit(im, (w - 2 * border, h - 2 * border - foot), Image.LANCZOS)
    if bright != 1.0: im = im.point(lambda v: int(255 * (v / 255.0) ** (1.0 / bright)))
    im = ImageEnhance.Contrast(ImageEnhance.Color(im).enhance(sat)).enhance(contrast)
    if mono: im = ImageOps.colorize(ImageOps.grayscale(im), (16, 15, 17), (232, 228, 218))
    g = Image.effect_noise(im.size, 20); im = Image.blend(im, ImageChops.overlay(im, Image.merge('RGB', (g, g, g))), 0.35)
    out = Image.new('RGB', (w, h), (238, 236, 229)); out.paste(im, (border, border)); return out


def typed(im, x, y, lines, size, lead=1.35, c=INK, f=TYPE):
    d = ImageDraw.Draw(im)
    for s in lines:
        if s.startswith('#'):                                              # a line blacked out from its |
            a, b = s[1:].split('|'); d.text((x, y), a, font=font(f, size), fill=c); q = x + d.textlength(a, font=font(f, size)); d.rectangle((q, y + size * 0.08, q + int(b.split(' ')[0]) * size * 0.6, y + size * 1.02), fill=(14, 14, 15)); d.text((q + int(b.split(' ')[0]) * size * 0.6 + 6, y), ' '.join(b.split(' ')[1:]), font=font(f, size), fill=c)
        elif s.startswith('*'): d.text((x, y), s[1:], font=font(TYPEB, size), fill=c)
        else: d.text((x, y), s, font=font(f, size), fill=c)
        y += size * lead
    return y


def stamp(im, xy, s, size, turn, c=(170, 30, 26)):
    ft = font('impact.ttf', size); w = int(ft.getlength(s)); L = Image.new('L', (w + 50, size + 46), 0); d = ImageDraw.Draw(L)
    d.rectangle((4, 4, w + 45, size + 41), outline=210, width=7); d.text((25, 12), s, font=ft, fill=210)
    n = Image.effect_noise(L.size, 90).point(lambda v: 255 if v > 92 else 90); L = ImageChops.multiply(L, n).rotate(turn, expand=True, resample=Image.BICUBIC)
    im.paste(Image.new('RGB', L.size, c), xy, L)


S = {}
# ---- the island: the plan the game itself draws (VIBE_DUMP_MAP), printed on paper
WX0, WZ0, WX1, WZ1 = -1700.0, -1050.0, 2600.0, 4500.0                       # (what case_src/island.jpg shows, metres)
def island():
    w, h = 1300, int(1300 * (WZ1 - WZ0) / (WX1 - WX0))
    im = src('island').resize((w - 80, h - 80), Image.LANCZOS)
    im = Image.blend(ImageEnhance.Color(im).enhance(0.42), Image.new('RGB', im.size, (236, 222, 190)), 0.40); im = ImageEnhance.Contrast(im).enhance(1.12)
    d = ImageDraw.Draw(im); W, H = im.size
    def at(x, z): return ((x - WX0) / (WX1 - WX0) * W, (z - WZ0) / (WZ1 - WZ0) * H)
    for k in range(-1000, 2600, 500): d.line((at(k, WZ0), at(k, WZ1)), fill=(120, 116, 104), width=1)
    for k in range(-1000, 4500, 500): d.line((at(WX0, k), at(WX1, k)), fill=(120, 116, 104), width=1)
    out = paper(w, h, (232, 226, 208)); out.paste(im, (40, 40)); d = ImageDraw.Draw(out); d.rectangle((40, 40, w - 41, h - 41), outline=INK, width=3)
    M = {'castle': (113, 335), 'base': (1200, -450), 'power': (1705, -1000), 'port': (2200, 4430), 'quarry': (-420, 390), 'fuel': (1616, 545)}
    marks = {}
    def p(n): a = at(*M[n]); return (a[0] + 40, a[1] + 40)
    for n in M: a = p(n); marks[n] = (a[0] / w, a[1] / h)
    x, y = p('castle'); ring(out, (x - 62, y - 56, x + 62, y + 56), RED, 9, 1.9); hand(out, (x - 250, y + 58), 'LAURA', 74, RED, 4, bold=2); hand(out, (x - 250, y + 132), '22:40', 58, RED, 2)
    x, y = p('base'); ring(out, (x - 150, y - 46, x + 118, y + 50), RED, 7); hand(out, (x - 190, y - 122), 'UNIT 32', 62, RED, -3, bold=2)
    x, y = p('port'); ring(out, (x - 48, y - 44, x + 48, y + 44), RED, 7); hand(out, (x - 330, y - 60), 'the boat?', 56, BLUE, 5)
    x, y = p('quarry'); ring(out, (x - 50, y - 38, x + 50, y + 38), BLUE, 6); hand(out, (x - 230, y - 100), 'lights at night', 44, BLUE, 3)
    x, y = p('fuel'); ring(out, (x - 32, y - 30, x + 32, y + 30), BLUE, 6); hand(out, (x - 60, y + 34), '22:12', 48, BLUE, -4)
    x, y = p('power'); arrow(out, (x - 4, y + 90), (x, y + 10), BLUE); hand(out, (x + 22, y + 20), 'power', 44, BLUE, 2); hand(out, (x + 22, y + 66), 'station', 44, BLUE, 2)
    a, b = p('fuel'), p('castle'); 
    for k in range(0, 26, 2):
        t0, t1 = k / 26, (k + 1) / 26; f = lambda t: (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t + 46 * math.sin(math.pi * t)); d.line((f(t0), f(t1)), fill=RED, width=6)
    hand(out, (0.5 * (a[0] + b[0]) - 40, 0.5 * (a[1] + b[1]) + 56), '28 minutes', 46, RED, 1)
    for k in (1, 2): d.line((k * w // 3, 0, k * w // 3, h), fill=(196, 188, 168), width=3)       # its folds
    for k in (1, 2, 3): d.line((0, k * h // 4, w, k * h // 4), fill=(198, 190, 170), width=3)
    cells['_marks'] = marks
    return out
S['map'] = island()
# ---- the people
def face(n, crop, w, h, name='', **k):
    im = photo(n, crop, w, h, foot=62 if name else 0, **k)
    if name: hand(im, (26, h - 70), name, 44, INK, 1)
    return im
S['laura'] = face('laura', (0.33, 0.20, 0.72, 1.0), 520, 640, 'Laura', bright=1.12, sat=0.95)
S['general'] = face('officer', (0.33, 0.24, 0.80, 1.0), 400, 460, 'signed it', mono=True, bright=1.2)
S['man1'] = face('soldier', (0.28, 0.22, 0.78, 1.0), 380, 440, 'gate, 22:05', mono=True, bright=1.1)
S['man2'] = face('man2', (0.30, 0.20, 0.74, 1.0), 360, 420, 'pilot', mono=True, bright=1.3)
S['woman1'] = face('woman1', (0.30, 0.22, 0.72, 1.0), 380, 440, 'records', mono=True, bright=1.25)
im = photo('man', (0.24, 0.14, 0.70, 0.86), 400, 440, bright=1.7, sat=0.5, border=16); hand(im, (150, 60), '?', 300, RED, -6, bold=5); S['unknown'] = im
# ---- the night
def night(n, crop, w, h, mark=None, **k):
    im = photo(n, crop, w, h, **k)
    if mark: ring(im, mark, RED, 6)
    return im
S['night1'] = night('night1', (0.10, 0.14, 0.96, 0.86), 580, 400, (0.60 * 580, 90, 0.76 * 580, 320), bright=1.5, contrast=1.1)
S['night2'] = night('night2', (0.20, 0.14, 1.0, 0.86), 460, 320, bright=1.6)
S['night3'] = night('night3', (0.0, 0.14, 1.0, 0.86), 540, 340, bright=1.8)
S['shoes'] = night('shoes', (0.30, 0.14, 0.88, 0.86), 500, 380, (170, 60, 262, 250), bright=1.9, contrast=1.1)
S['tag'] = night('tag', (0.05, 0.16, 0.95, 0.88), 400, 290, bright=1.3)
# ---- places
def place(n, key, note='', w=560, h=400, crop=(0, 0, 1, 1), at=(30, 326), c=RED, mark=None, **k):
    im = photo(key, crop, w, h, **k)
    if mark: ring(im, mark, RED, 6)
    if note: hand(im, at, note, 46, c, 2, bold=2)
    S[n] = im
place('base', 'base', 'hangar 3', bright=1.15, c=RED); place('gate', 'gate', 'every 3rd night', bright=1.25, c=(238, 236, 228), w=520, h=370, at=(30, 296))
place('power', 'power', bright=1.2, w=540, h=380); place('port', 'port', 'no lights', bright=1.05, c=(238, 236, 228), w=540, h=380, at=(30, 306)); place('quarry', 'quarry', w=520, h=360, bright=1.1)
place('castle', 'castle', w=420, h=290, border=0, bright=1.1); place('sea', 'sea', w=420, h=290, border=0); place('harbour', 'port', w=420, h=290, border=0); place('cabin', 'cabin', w=420, h=290, border=0, bright=1.1)
place('volcano', 'mountain', w=1300, h=520, border=0, mono=True, crop=(0, 0.1, 1, 0.86), contrast=1.15); place('panorama', 'panorama', w=1400, h=875, border=0, bright=1.05, contrast=1.05)
strip = Image.new('RGB', (440, 150), (16, 15, 16)); d = ImageDraw.Draw(strip)
for k, n in enumerate(('port', 'gate', 'night1')): strip.paste(ImageOps.grayscale(ImageOps.fit(src(n), (130, 96))).convert('RGB').point(lambda v: min(255, int(v * 1.5))), (12 + k * 143, 27))
for k in range(28):
    for y in (7, 132): d.rectangle((6 + k * 16, y, 14 + k * 16, y + 9), fill=(214, 208, 192))
S['photo_strip'] = strip
# ---- papers
im = paper(600, 820); d = ImageDraw.Draw(im)
d.text((40, 36), 'ISLAND POLICE', font=font(SERIFB, 34), fill=INK); d.line((40, 82, 560, 82), fill=INK, width=3)
y = typed(im, 40, 100, ['*INCIDENT REPORT  No. 0417', '', 'PLACE   Castle car park, bay 4', 'TIME    22:40 (estimated)', 'VICTIM  Lt. Laura', '#        |11', 'UNIT    32, airbase', '', '*FINDINGS', 'Heavy rain. One vehicle, a dark', 'sedan, engine still warm.', 'Identity tags found 3 m from', '#the driver\'s door. |7', '#One shot, fired from |9', '#|27', 'No casing was recovered.', '#Witness: |14', '', '*CONCLUSION', 'Robbery. No further inquiry.', '', 'Signed'], 24, 1.24)
hand(im, (170, y - 44), 'R. Harrow', 46, BLUE, 4, 'segoesc.ttf', 0); d.line((365, 578, 548, 578), fill=RED, width=5); hand(im, (372, 585), 'nothing', 44, RED, 3); hand(im, (372, 625), 'was taken!', 44, RED, 3)
ring(im, (30, 476, 420, 520), RED, 5); stamp(im, (250, 690), 'CASE CLOSED', 56, 9); S['report'] = im
im = paper(560, 760, (226, 224, 214)); d = ImageDraw.Draw(im); d.text((40, 34), 'AIRBASE  -  UNIT 32', font=font(TYPEB, 28), fill=INK); d.line((40, 74, 520, 74), fill=INK, width=3)
typed(im, 40, 92, ['*TRANSFER ORDER', '', 'TO     Lt. Laura', 'FROM   Commanding officer', '', 'You are relieved of duty in', '#|18 with', 'immediate effect.', '', '#Hand over all |12', '#concerning |15', 'before 23:00 tonight.', '', '#Flight |6 will not be', 'mentioned in any log.', '', '*DESTROY AFTER READING'], 25, 1.32)
d.rectangle((36, 455, 420, 492), outline=RED, width=5); hand(im, (296, 560), 'same night!', 44, RED, 4, bold=2); stamp(im, (260, 640), 'SECRET', 60, -8); S['orders'] = im
im = paper(640, 520, (222, 216, 198), 0.07); d = ImageDraw.Draw(im); d.text((26, 14), 'The Island Courier', font=font(SERIFB, 54), fill=INK); d.line((26, 84, 614, 84), fill=INK, width=3)
d.text((26, 94), 'OFFICER FOUND DEAD', font=font(SERIFB, 46), fill=INK); d.text((26, 146), 'NEAR THE CASTLE', font=font(SERIFB, 46), fill=INK)
im.paste(ImageOps.colorize(ImageOps.grayscale(ImageOps.fit(src('night1'), (300, 200))).point(lambda v: min(255, int(v * 1.9))), (30, 28, 28), (222, 216, 198)), (26, 212))
def col(x, y, w, n, s=15):
    words = 'police said on friday that the case is closed and that no further inquiry will follow the unit declined to answer any question about the night of the storm a lamp was seen on the water and a car left the castle lane without lights nobody has come forward'.split(); q = 0
    for _ in range(n):
        line = ''
        while ImageDraw.Draw(im).textlength(line + words[q % len(words)] + ' ', font=font(SERIF, s)) < w: line += words[q % len(words)] + ' '; q += 1
        d.text((x, y), line, font=font(SERIF, s), fill=(60, 57, 54)); y += s * 1.3
col(346, 212, 262, 14); col(26, 424, 300, 4); col(346, 486, 262, 1); d.line((348, 252, 590, 252), fill=RED, width=4); S['news'] = im
im = paper(540, 720, (232, 232, 226)); d = ImageDraw.Draw(im); d.text((36, 30), 'CALLS  -  last 24 hours', font=font(TYPEB, 27), fill=INK); y = 82; r2 = random.Random(9)
for k in range(17):
    t = 8 * 60 + k * 51 + r2.randrange(12); hot = k in (13, 15, 16)
    if hot: d.rectangle((30, y - 3, 512, y + 26), fill=(240, 222, 96))
    d.text((36, y), '%02d:%02d   0%02d 555 0%03d   %2d:%02d' % (t // 60, t % 60, r2.randrange(10, 60), 132 if hot else r2.randrange(100, 199), r2.randrange(0, 9), r2.randrange(60)), font=font(TYPE, 25), fill=INK); y += 32
hand(im, (190, 640), 'who is 132 ?', 50, RED, 2, bold=2); S['phone'] = im
im = paper(560, 430, (240, 238, 230)); d = ImageDraw.Draw(im); d.text((24, 12), 'NOVEMBER', font=font(SERIFB, 40), fill=(150, 30, 26))
for k in range(30):
    x, y = 24 + (k % 7) * 74, 72 + (k // 7) * 70; d.rectangle((x, y, x + 74, y + 70), outline=(120, 116, 110), width=2); d.text((x + 6, y + 3), str(k + 1), font=font(SERIF, 24), fill=INK)
    if k % 3 == 1: d.line((x + 20, y + 32, x + 58, y + 62), fill=BLUE, width=5); d.line((x + 58, y + 32, x + 20, y + 62), fill=BLUE, width=5)
    if k == 22: ring(im, (x + 2, y + 2, x + 74, y + 70), RED, 7, 1.8)
hand(im, (236, 354), 'x = the boat', 42, BLUE, 2); S['calendar'] = im
im = paper(720, 540, (240, 236, 222)); d = ImageDraw.Draw(im)                                       # his plan of the car park
for k in range(0, 720, 24): d.line((k, 0, k, 540), fill=(214, 218, 216), width=1)
for k in range(0, 540, 24): d.line((0, k, 720, k), fill=(214, 218, 216), width=1)
for k in range(6): d.line((90 + k * 84, 70, 90 + k * 84, 210), fill=INK, width=4)
d.line((60, 70, 560, 70), fill=INK, width=5); d.rounded_rectangle((270, 84, 330, 204), 14, outline=INK, width=5); d.line((276, 118, 324, 118), fill=INK, width=4); hand(im, (258, 20), 'her car', 40, INK, 2)
d.line((386, 236, 414, 264), fill=RED, width=8); d.line((414, 236, 386, 264), fill=RED, width=8); hand(im, (424, 222), 'Laura', 46, RED, 3, bold=2)
d.ellipse((150, 424, 176, 450), outline=INK, width=6); hand(im, (60, 456), 'he stood HERE', 46, INK, 1, bold=2); arrow(im, (180, 424), (376, 266), RED, 6); hand(im, (300, 350), '11 m', 46, INK, 34)
d.rectangle((600, 60, 624, 84), fill=INK); hand(im, (560, 92), 'lamp: out', 36, INK, -2); hand(im, (396, 430), 'dry = 2nd car!', 44, BLUE, 3); d.rounded_rectangle((420, 320, 560, 390), 14, outline=BLUE, width=5); S['sketch'] = im
im = paper(210, 420, (244, 243, 238)); typed(im, 16, 18, ['*COAST FUEL', '', '22:12', 'pump 3', 'unleaded', '41.7 l', '', 'coffee  2x', '', 'PAID CASH'], 24, 1.35); ring(im, (8, 202, 176, 246), RED, 5); hand(im, (60, 372), 'TWO?', 40, RED, 3, bold=2); S['receipt'] = im
def note(n, lines, c=(246, 226, 110), ink=INK, size=56):
    im = paper(300, 300, c, 0.03); y = 34 + (3 - len(lines)) * 30
    for s in lines:
        z = size
        while font(HAND, z).getlength(s) > 262: z -= 2
        hand(im, (20 + rnd.randrange(8), y), s, z, ink, rnd.uniform(-1, 3), bold=2); y += int(z * 1.18) + 6
    S[n] = im
note('note_who', ['who knew', 'she was', 'there?'], ink=RED); note('note_22', ['22:40', 'last call'], (240, 196, 170)); note('note_casing', ['casing?', 'not in the', 'report'])
note('note_unit', ['UNIT 32', 'what do', 'they hide'], (170, 208, 222), RED); note('note_lied', ['HE LIED'], ink=RED, size=58); note('note_boat', ['boat, no', 'lights.', '3rd night'], (170, 208, 222))
note('note_car', ['engine', 'still', 'warm'], (240, 196, 170)); note('note_trust', ['trust', 'nobody'], ink=RED, size=66)
for k, s in enumerate(('LAURA', 'UNIT 32', 'HARBOUR')):
    im = paper(300, 130, (240, 236, 224)); ImageDraw.Draw(im).rectangle((8, 8, 291, 121), outline=RED, width=4); hand(im, (24, 34), s, 46, INK, 1, bold=2); S['label%d' % (k + 1)] = im
# ---- cork
w = 900; im = Image.new('RGB', (w, w), (158, 112, 66)); d = ImageDraw.Draw(im); r3 = random.Random(5)
for k in range(26000):
    x, y, r = r3.randrange(w), r3.randrange(w), r3.choice((2, 2, 3, 3, 4, 5, 7)); c = r3.choice(((176, 130, 80), (140, 96, 54), (188, 144, 94), (120, 80, 44), (166, 118, 70), (98, 64, 36) if r < 5 else (170, 124, 76)))
    d.polygon([(x + r * r3.uniform(.5, 1.2) * math.cos(a), y + r * r3.uniform(.5, 1.2) * math.sin(a)) for a in (0.2, 1.3, 2.5, 3.7, 5.1)], fill=c)
S['cork'] = ImageEnhance.Contrast(ImageEnhance.Color(im.filter(ImageFilter.GaussianBlur(0.8))).enhance(0.72)).enhance(0.72)

# ---- laid out, tallest first, each as high up as it fits (a skyline); a picture's edge is drawn on 10 pixels round it (small mips)
sheet = Image.new('RGB', (N, N), (120, 112, 98)); G = 12; sky = [0] * (N // 4)
for n in sorted(S, key=lambda n: -S[n].size[1]):
    im = S[n]; w, h = im.size; c = (w + 2 * G + 3) // 4
    best = min((max(sky[i:i + c]), i) for i in range(0, len(sky) - c + 1, 2))
    if best[0] + h + 2 * G > N: sys.exit('the sheet is full at ' + n)
    for i in range(best[1], best[1] + c): sky[i] = best[0] + h + 2 * G
    x, y = best[1] * 4 + G, best[0] + G
    sheet.paste(im.resize((w + 20, h + 20)), (x - 10, y - 10)); sheet.paste(im, (x, y))
    cells[n] = [round((x + 1) / N, 6), round((y + 1) / N, 6), round((x + w - 1) / N, 6), round((y + h - 1) / N, 6), w, h]
print('ends at', max(sky), 'of', N, len(S), 'pictures')
sheet.save(os.path.join(ROOT, 'levels', 'city', 'places', 'tower', 'tex', 'case.jpg'), quality=91, subsampling=0)
with open(os.path.join(HERE, 'case_cells.json'), 'w', newline='\n') as f: f.write('{\n' + ',\n'.join(' %s: %s' % (json.dumps(k), json.dumps(cells[k])) for k in sorted(cells)) + '\n}\n')
if len(sys.argv) > 1: sheet.resize((1600, 1600), Image.LANCZOS).save(sys.argv[1])

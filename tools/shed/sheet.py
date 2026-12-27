# python tools/shed/sheet.py   (numpy, PIL)
# THE CABIN'S PRINTED SHEET (2026-12-24): what no pattern can make - labels, a newspaper, a map, book spines, a fish chart, a wool
# blanket, sawn wood ends, a calendar, a photograph. 2048 x 1024, the pair of pictures the equipment binding takes (kit_atlas.cpp):
#   sheet.png    colour (sRGB) + roughness        sheet_n.png  normal x, y, metal, occlusion
# CELLS gives each picture's place; make_shed.py reads it from here. Every name on it is made up.
from pathlib import Path
W, H = 2048, 1024
CELLS = {f'label{i}': (0, 128*i, 512, 128) for i in range(8)}
CELLS.update(news=(512, 0, 448, 640), map=(960, 0, 512, 512), fish=(960, 512, 512, 512), wool=(1472, 0, 576, 512),
             end0=(1472, 512, 256, 256), end1=(1728, 512, 256, 256), calendar=(1472, 768, 192, 256), photo=(1664, 768, 256, 192),
             match=(1920, 768, 128, 96), card=(1920, 864, 128, 160), page=(1664, 960, 256, 64))
CELLS.update({f'spine{i}': (512+37*i, 640, 37, 384) for i in range(12)})

def paint():
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont, ImageFilter
    S = 2                                    # painted twice as large
    R = np.random.default_rng(1924)
    def font(n, s):
        for f in ({'serif':'georgia.ttf','bold':'georgiab.ttf','sans':'arialbd.ttf','hand':'segoepr.ttf','cond':'impact.ttf'}[n], 'DejaVuSans.ttf'):
            try: return ImageFont.truetype(f, int(s*S))
            except OSError: pass
        return ImageFont.load_default()
    def noise(h, w, cells, oct=5):
        out = np.zeros((h, w)); a = 1.; t = 0
        for o in range(oct):
            n = max(2, int(cells*2**o)); g = R.random((max(2, int(n*h/w))+1, n+1)).astype(np.float32)
            out += a*np.asarray(Image.fromarray(g).resize((w, h), Image.BICUBIC)); t += a; a *= .55
        return out/t
    col = np.zeros((H, W, 3)); hgt = np.zeros((H, W)); rough = np.full((H, W), .85); occ = np.ones((H, W))
    def put(name, img, age=.5, h=None, r=.85, warm=(.80, .66, .42)):
        x, y, w, hh = CELLS[name]
        a = np.asarray(img.convert('RGB').resize((w, hh), Image.LANCZOS)).astype(float)/255
        n = noise(hh, w, 3); f = noise(hh, w, 40, 3)
        a = a*(1-age*.35*n[..., None])+0
        a = a*(1-.30*age)+np.array(warm)*a.mean(-1, keepdims=True)*(.30*age)
        yy, xx = np.mgrid[0:hh, 0:w]; e = np.minimum(np.minimum(xx, w-1-xx), np.minimum(yy, hh-1-yy))/max(8, min(w, hh)*.12)
        a *= (1-age*.45*np.clip(1-e+.5*(n-.5), 0, 1))[..., None]                          # browned rims
        stain = np.clip((n-.60)*9, 0, 1); a = a*(1-.28*age*stain[..., None]*np.array([.6, 1., 1.5]))
        a *= (.95+.10*f)[..., None]
        col[y:y+hh, x:x+w] = np.clip(a, 0, 1); hgt[y:y+hh, x:x+w] = (h if h is not None else 0)+.25*f+.8*n; rough[y:y+hh, x:x+w] = r
    def new(name, c):
        x, y, w, h = CELLS[name]; im = Image.new('RGB', (w*S, h*S), c); return im, ImageDraw.Draw(im), w*S, h*S
    def mid(d, cx, y, t, f, c): b = d.textbbox((0, 0), t, font=f); d.text((cx-(b[2]-b[0])/2-b[0], y), t, font=f, fill=c)
    # --- the tins' labels: twice round
    L = [('BERGLUND', 'COFFEE', (120,28,20), (236,206,140)), ('NORTH STAR', 'TEA', (24,62,48), (226,196,120)), ('FINE CUT', 'TOBACCO', (150,96,24), (40,22,12)),
         ('HARALD & SONS', 'LAMP OIL', (28,44,88), (232,216,176)), ('COARSE', 'SALT', (214,204,176), (30,52,96)), ('EVERDRY', 'GUN GREASE', (54,58,40), (222,190,96)),
         ('IRONMONGER', 'NAILS 2 IN', (196,172,126), (60,26,16)), ('OLD VALLEY', 'SYRUP', (176,60,24), (246,226,176))]
    for i, (a, b, bg, fg) in enumerate(L):
        im, d, w, h = new(f'label{i}', bg)
        for k in range(2):
            x0 = k*w//2; cx = x0+w//4
            d.rectangle((x0+8*S, 9*S, x0+w//2-8*S, h-9*S), outline=fg, width=2*S); d.rectangle((x0+12*S, 13*S, x0+w//2-12*S, h-13*S), outline=fg, width=S)
            if i % 2: d.ellipse((cx-62*S, 34*S, cx+62*S, 98*S), fill=tuple(int(c*.72) for c in bg), outline=fg, width=S)
            else: d.polygon([(cx-100*S, 46*S), (cx+100*S, 46*S), (cx+90*S, 66*S), (cx+100*S, 86*S), (cx-100*S, 86*S), (cx-90*S, 66*S)], fill=tuple(int(c*.72) for c in bg), outline=fg)
            mid(d, cx, 19*S, a, font('serif', 13), fg); f = font('bold', 30 if len(b) < 8 else 24); mid(d, cx, (46 if len(b) < 8 else 51)*S, b, f, fg)
            mid(d, cx, 97*S, 'NET WT. 1 LB' if i not in (6,) else 'ONE HUNDRED', font('sans', 8), fg)
        put(f'label{i}', im, .75, r=.55)
    # --- a newspaper
    im, d, w, h = new('news', (214,204,178)); ink = (44,40,36)
    mid(d, w/2, 10*S, 'The Valley Courier', font('bold', 34), ink); d.line((14*S, 58*S, w-14*S, 58*S), fill=ink, width=2*S); mid(d, w/2, 61*S, 'THURSDAY MORNING      PRICE 5 CENTS      No. 4,117', font('serif', 9), ink)
    d.line((14*S, 76*S, w-14*S, 76*S), fill=ink, width=S); mid(d, w/2, 82*S, 'SNOW CLOSES THE PASS', font('cond', 40), ink); mid(d, w/2, 134*S, 'Mail held at the lower station; two parties safe', font('serif', 14), ink)
    words = 'the of snow road from valley and was said to men on night river lake wind for days station with that bridge over by timber more winter north'.split()
    for c in range(4):
        x0 = (14+c*106)*S; y = 164*S
        while y < h-16*S:
            if c in (1, 2) and 170*S < y < 340*S: y = 344*S
            if R.random() < .035: d.text((x0, y), ' '.join(R.choice(words, 2)).upper(), font=font('bold', 11), fill=ink); y += 16*S; continue
            t = ''
            while d.textlength(t, font=font('serif', 7.5)) < 90*S: t += R.choice(words)+' '
            d.text((x0, y), t.strip()[:30], font=font('serif', 7.5), fill=(70,64,56)); y += 9.6*S
        if c: d.line((x0-6*S, 164*S, x0-6*S, h-14*S), fill=(120,112,96), width=S)
    px = noise(160*S, 208*S, 3); ph = Image.new('L', (208*S, 160*S), 188); pd = ImageDraw.Draw(ph)
    for k, (b, g) in enumerate(((62, 140), (92, 100), (126, 54))): pd.polygon([(0, 160*S)]+[(x, int((b+(34-8*k)*(px[40*k+9, x]-.5)*2.4)*S)) for x in range(0, 208*S, 4)]+[(208*S, 160*S)], fill=g)
    im.paste(ph.convert('RGB'), (120*S, 172*S)); fold = np.zeros((640, 448)); fold[318:322] = -2.5; fold[:, 222:226] = -2.5
    put('news', im, .8, fold)
    # --- a map of the valley: contours, a lake, a river, paths, notes by hand
    x, y, w, h = CELLS['map']; n = noise(h*S, w*S, 2.6, 4); im = Image.new('RGB', (w*S, h*S), (222,212,178)); a = np.asarray(im).astype(float)
    a[n > .52] = (206,212,168); a[n > .62] = (226,214,186); a[n < .37] = (148,184,188); q = n*46; c = np.abs(q-np.round(q)); gy, gx = np.gradient(q); line = c/np.maximum(np.hypot(gx, gy), 1e-6)
    a[(line < 1.1) & (n >= .37)] = (164,116,72); a[(line < 2.0) & (np.round(q) % 5 == 0) & (n >= .37)] = (140,92,54)
    im = Image.fromarray(a.astype('uint8')); d = ImageDraw.Draw(im)
    for k in range(9): d.line((k*64*S, 0, k*64*S, h*S), fill=(150,150,140), width=1); d.line((0, k*64*S, w*S, k*64*S), fill=(150,150,140), width=1)
    pts = [(int((60+45*k)*S), int((300+70*np.sin(k*.9)+30*np.sin(k*2.3))*S)) for k in range(10)]
    for p, r in zip(pts, pts[1:]):
        for t in np.arange(0, 1, .12): d.line((p[0]+(r[0]-p[0])*t, p[1]+(r[1]-p[1])*t, p[0]+(r[0]-p[0])*(t+.07), p[1]+(r[1]-p[1])*(t+.07)), fill=(170,30,24), width=3*S)
    cx, cy = pts[6]; d.line((cx-9*S, cy-9*S, cx+9*S, cy+9*S), fill=(180,20,16), width=3*S); d.line((cx-9*S, cy+9*S, cx+9*S, cy-9*S), fill=(180,20,16), width=3*S)
    d.text((cx+14*S, cy-20*S), 'cabin', font=font('hand', 17), fill=(150,24,20)); d.text((70*S, 90*S), 'good fishing', font=font('hand', 15), fill=(40,50,110)); d.text((300*S, 420*S), 'bear - May', font=font('hand', 15), fill=(40,50,110))
    d.rectangle((6*S, 6*S, (w-6)*S, (h-6)*S), outline=(60,50,40), width=2*S); d.rectangle((16*S, 470*S, 190*S, 500*S), fill=(228,218,186), outline=(60,50,40)); d.text((24*S, 474*S), 'UPPER VALLEY  1 : 25 000', font=font('serif', 12), fill=(50,42,34))
    fold = np.zeros((h, w)); [fold.__setitem__((slice(k-2, k+2), slice(None)), -3) for k in (171, 342)]; [fold.__setitem__((slice(None), slice(k-2, k+2)), -3) for k in (128, 256, 384)]
    put('map', im, .7, fold)
    # --- fish of the lakes
    im, d, w, h = new('fish', (218,206,172)); mid(d, w/2, 14*S, 'FISH OF THE NORTHERN LAKES', font('bold', 22), (50,42,32)); d.line((40*S, 48*S, w-40*S, 48*S), fill=(50,42,32), width=S)
    for k, (nm, top, side, spots) in enumerate((('Lake trout', (74,84,62), (168,156,112), 60), ('Arctic char', (60,78,92), (206,116,70), 34), ('Pike', (70,84,44), (172,168,104), 46), ('Perch', (84,92,40), (196,176,88), 0), ('Grayling', (86,92,108), (176,180,184), 16), ('Whitefish', (96,108,112), (204,206,200), 0))):
        cx = (136+240*(k % 2))*S; cy = (116+140*(k//2))*S; l = (92, 86, 98, 68, 80, 84)[k]*S; t = (24, 23, 17, 27, 22, 23)[k]*S
        P = [(cx-l*np.cos(a), cy+t*np.sin(a)*(1-.45*(np.cos(a) < 0)*abs(np.cos(a))**1.5)) for a in np.linspace(0, 2*np.pi, 72)]
        d.polygon([(cx+l*.92, cy), (cx+l*1.24, cy-t), (cx+l*1.14, cy), (cx+l*1.24, cy+t)], fill=tuple(int(c*.8) for c in side), outline=(50,42,32))
        d.polygon([(cx-l*.12, cy-t*.85), (cx+l*.08, cy-t*1.6), (cx+l*.34, cy-t*.75)], fill=top, outline=(50,42,32)); d.polygon([(cx-l*.2, cy+t*.8), (cx-l*.06, cy+t*1.35), (cx+l*.06, cy+t*.8)], fill=side, outline=(50,42,32))
        d.polygon(P, fill=side, outline=(50,42,32))
        for j in range(14): f = j/14; d.line([(px_, cy-abs(py_-cy)*(1-f*.6)) for px_, py_ in P[36:]], fill=tuple(int(top[i]*(1-f)+side[i]*f) for i in range(3)), width=2*S)
        for _ in range(spots): u, v = R.uniform(-.65, .8), R.uniform(-.7, .3); d.ellipse((cx+u*l-2*S, cy+v*t*.8-2*S, cx+u*l+1*S, cy+v*t*.8+1*S), fill=(232,216,170) if k < 3 else (40,40,50))
        if k == 3: [d.line((cx+u*l, cy-t*.7, cx+u*l+3*S, cy+t*.35), fill=(52,56,28), width=6*S) for u in (-.45, -.2, .05, .3, .52)]
        d.arc((cx-l*.72, cy-t*.7, cx-l*.44, cy+t*.75), -70, 70, fill=(50,42,32), width=2*S); d.ellipse((cx-l*.84-3*S, cy-6*S, cx-l*.84+4*S, cy+1*S), fill=(24,20,14), outline=(220,190,90)); mid(d, cx, cy+46*S, nm, font('serif', 14), (50,42,32))
    put('fish', im, .8)
    # --- the blanket: a woven check, one repeat
    x, y, w, h = CELLS['wool']; yy, xx = np.mgrid[0:h, 0:w]; red, blk, crm = np.array((.42,.055,.045)), np.array((.055,.05,.055)), np.array((.66,.56,.40))
    def band(t): t = (t % 1); return np.where(t < .46, 0, np.where(t < .92, 1, 2))
    bx, by = band(xx/w*2), band(yy/h*2); pal = np.stack((red, blk, crm)); tw = ((xx+yy)//3) % 2 == 0; c = np.where(tw[..., None], pal[bx], pal[by])
    fz = noise(h, w, 90, 3); c = c*(.70+.6*fz[..., None]); thread = .5+.5*np.sin((xx+yy)*np.pi/3); col[y:y+h, x:x+w] = np.clip(c*(.78+.3*thread[..., None]), 0, 1); hgt[y:y+h, x:x+w] = 1.4*thread+3*fz; rough[y:y+h, x:x+w] = .97
    # --- sawn and split ends
    for k in (0, 1):
        x, y, w, h = CELLS[f'end{k}']; yy, xx = np.mgrid[0:h, 0:w]; n = noise(h, w, 3); f = noise(h, w, 70, 2); dx, dy = (xx-w*(.5+.05*k))/(w*.5), (yy-h*(.52-.06*k))/(h*.5); r = np.hypot(dx, dy)*(1+.16*(n-.5)); th = np.arctan2(dy, dx)
        g = .5+.5*np.sin((r*(20+7*k)+1.6*n)*2*np.pi); c = np.array((.60,.43,.25))*(.72+.34*g[..., None])*(.86+.28*f[..., None]); c = c*(1-.35*np.clip(1-r*2.4, 0, 1)[..., None]*np.array((.6,1,1.2))); crack = np.zeros((h, w))
        for a0, ln in zip(R.uniform(-np.pi, np.pi, 7), R.uniform(.35, .95, 7)): da = np.abs((th-a0-.10*(n-.5)*4+np.pi) % (2*np.pi)-np.pi)*r; crack = np.maximum(crack, np.clip(1-da/(.004+.022*r), 0, 1)*(r < ln)*(r > .05))
        c *= (1-.85*crack)[..., None]; c = c*(1-.45*np.clip((r-.86)*9, 0, 1)[..., None]); saw = .5+.5*np.sin((yy+.25*xx)*.9+5*n); col[y:y+h, x:x+w] = np.clip(c*(.94+.10*saw[..., None]), 0, 1); hgt[y:y+h, x:x+w] = 1.2*g+.8*saw-9*crack+1.5*f; occ[y:y+h, x:x+w] = 1-.6*crack; rough[y:y+h, x:x+w] = .92
    # --- calendar, photograph, matches, playing card, a book's page edges
    im, d, w, h = new('calendar', (226,216,188)); d.rectangle((0, 0, w, 104*S), fill=(92,124,140)); d.polygon([(0,104*S),(50*S,40*S),(84*S,74*S),(128*S,22*S),(w,104*S)], fill=(60,78,84)); d.polygon([(112*S,42*S),(128*S,22*S),(143*S,43*S),(130*S,38*S)], fill=(236,238,236))
    mid(d, w/2, 110*S, 'OCTOBER', font('bold', 18), (150,30,24))
    for k in range(31): X_, Y_ = (22+25*((k+3) % 7))*S, (138+19*((k+3)//7))*S; mid(d, X_, Y_, str(k+1), font('sans', 9), (150,30,24) if (k+3) % 7 == 6 else (50,44,38)); (k < 17) and d.line((X_-8*S, Y_+12*S, X_+8*S, Y_), fill=(40,50,120), width=S)
    put('calendar', im, .7)
    im, d, w, h = new('photo', (228,220,200)); d.rectangle((10*S,10*S,w-10*S,h-10*S), fill=(186,170,142)); q = noise(8, w, 4)[3]
    d.polygon([(10*S,120*S)]+[(X_, (92-70*(q[X_]-.35))*S) for X_ in range(10*S, w-10*S, 4)]+[(w-10*S,120*S)], fill=(128,112,92)); d.rectangle((10*S,118*S,w-10*S,h-10*S), fill=(96,82,64)); d.polygon([(90*S,96*S),(126*S,68*S),(164*S,96*S)], fill=(62,50,40)); d.rectangle((96*S,94*S,158*S,134*S), fill=(84,70,54)); d.rectangle((118*S,104*S,132*S,134*S), fill=(30,24,20))
    for X_ in (34, 52, 196, 214, 230): d.polygon([(X_*S,54*S),((X_-13)*S,130*S),((X_+13)*S,130*S)], fill=(48,42,34))
    put('photo', im, .7, r=.35)
    im, d, w, h = new('match', (156,34,24)); d.ellipse((34*S,12*S,94*S,72*S), fill=(230,196,90)); mid(d, w/2, 24*S, 'SWIFT', font('bold', 17), (120,20,16)); mid(d, w/2, 46*S, 'MATCHES', font('sans', 8), (120,20,16)); put('match', im, .6)
    im, d, w, h = new('card', (232,226,208)); d.text((8*S,4*S), 'A', font=font('bold', 28), fill=(160,24,22)); d.ellipse((38*S,52*S,66*S,84*S), fill=(160,24,22)); d.ellipse((62*S,52*S,90*S,84*S), fill=(160,24,22)); d.polygon([(39*S,74*S),(89*S,74*S),(64*S,112*S)], fill=(160,24,22)); put('card', im, .4, r=.5)
    x, y, w, h = CELLS['page']; col[y:y+h, x:x+w] = np.array((.66,.57,.40))*(.72+.4*R.random((h, 1, 1))); hgt[y:y+h, x:x+w] = R.random((h, 1))*3
    ttl = ['BIRDS OF THE FELLS','KNOTS','WINTER ROADS','THE LONG NORTH','PSALMS','TRAPLINE','ALMANAC','STARS','LETTERS I','LETTERS II','HOW TO MEND','ATLAS']; tone = [(74,30,24),(34,50,42),(40,44,70),(98,72,34),(24,22,24),(86,52,30),(120,96,58),(26,36,62),(104,36,30),(104,36,30),(60,66,48),(48,34,26)]
    for i in range(12):
        t = Image.new('RGB', (384*S, 37*S), tone[i]); d = ImageDraw.Draw(t); g = (206,170,92)
        for q in (22, 28, 340, 346): d.line((q*S, 0, q*S, 37*S), fill=g, width=S)
        for q in (70, 300): d.rectangle((q*S, 0, (q+5)*S, 37*S), fill=tuple(int(c*.6) for c in tone[i]))
        mid(d, 186*S, 8*S, ttl[i], font('serif', 14), g); hh = np.zeros((384, 37)); hh[:] = -6*np.abs(np.linspace(-1, 1, 37))**3; put(f'spine{i}', t.rotate(90, expand=True), .6, hh, .7)
    gy, gx = np.gradient(hgt); n = np.stack((-gx*.16, gy*.16), -1); l = np.sqrt(1+(n**2).sum(-1, keepdims=True)); n = n/l*.5+.5
    rough = np.clip(rough+.10*(noise(H, W, 60, 3)-.5), .05, 1); out = Path(__file__).resolve().parents[2]/'levels/city/places/old_shed'
    c8 = lambda a: (np.clip(a, 0, 1)*255+.5).astype('uint8')
    Image.fromarray(np.dstack((c8(col), c8(rough))), 'RGBA').save(out/'sheet.png', optimize=True); Image.fromarray(np.dstack((c8(n), c8(np.zeros((H, W))), c8(occ))), 'RGBA').save(out/'sheet_n.png', optimize=True)
    Image.fromarray(c8(col)).save(out.parents[2]/'build/shed_sheet.png')
if __name__ == '__main__': paint()

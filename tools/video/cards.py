# The trailer's still pictures: the closing card (tools/video/title.png) and the cover (docs/video/poster.png).
#   python tools/video/cards.py title
#   python tools/video/cards.py logo                            the wordmark alone on black (tools/video/logo.png)
#   python tools/video/cards.py poster <frame.png> <m:ss>       a picture of the film, the wordmark and the button with the film's length
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter
def font(n, s): return ImageFont.truetype(f'C:/Windows/Fonts/{n}.ttf', s)
def logo(w):
    l = Image.open('assets/loader/splash_logo.png').convert('RGBA'); l = l.crop(l.getchannel('A').getbbox())
    return l.resize((w, round(l.height * w / l.width)), Image.LANCZOS)
if sys.argv[1] == 'title':
    im = Image.new('RGB', (1920, 1080), (9, 9, 12)); l = logo(820); y = 480 - l.height // 2
    glow = Image.new('RGB', im.size); glow.paste((70, 34, 10), (560, y + 40, 1360, y + l.height - 40)); im = Image.blend(im, glow.filter(ImageFilter.GaussianBlur(170)), .55)
    im.paste(l, (960 - l.width // 2, y), l)
    ImageDraw.Draw(im).text((960, y + l.height + 90), 'github.com/holoduke/Vibe', font=font('segoeui', 40), fill=(214, 214, 220), anchor='mm')
    im.save('tools/video/title.png', optimize=True)
elif sys.argv[1] == 'logo':
    im = Image.new('RGB', (1920, 1080)); l = logo(980); im.paste(l, (960 - l.width // 2, 540 - l.height // 2), l); im.save('tools/video/logo.png', optimize=True)
else:
    S = 2; W, H = 1024 * S, 576 * S                             # drawn at twice the size: smooth edges
    im = Image.open(sys.argv[2]).convert('RGB').resize((W, H), Image.LANCZOS)
    g = Image.linear_gradient('L').resize((W, H // 3)).point(lambda v: int(v * .72)); im.paste((8, 9, 13), (0, H - H // 3), g)
    l = logo(236 * S); im.paste(l, (34 * S, H - 30 * S - l.height), l)
    d = ImageDraw.Draw(im); x0, y0, x1, y1 = [v * S for v in (760, 488, 992, 544)]
    d.rounded_rectangle((x0, y0, x1, y1), 28 * S, fill=(17, 19, 24), outline=(72, 74, 82), width=S)
    cx, cy = x0 + 27 * S, (y0 + y1) // 2; d.ellipse((cx - 16 * S, cy - 16 * S, cx + 16 * S, cy + 16 * S), fill=(255, 175, 69))
    d.polygon([(cx - 5 * S, cy - 8 * S), (cx - 5 * S, cy + 8 * S), (cx + 8 * S, cy)], fill=(17, 19, 24))
    d.text((cx + 28 * S, cy), 'Watch trailer', font=font('segoeuib', 17 * S), fill='white', anchor='lm')
    d.line((x1 - 62 * S, cy - 10 * S, x1 - 62 * S, cy + 10 * S), fill=(90, 92, 100), width=S)
    d.text((x1 - 48 * S, cy), sys.argv[3], font=font('segoeui', 15 * S), fill=(225, 225, 230), anchor='lm')
    im.resize((1024, 576), Image.LANCZOS).save('docs/video/poster.png', optimize=True)

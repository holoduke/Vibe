"""flicker.py <tag> [<tag> ...] [x0,y0,x1,y1 ...]: the numbers to tools/perf/flicker.sh's pictures, whole screen and per box.
std: the mean over the pixels of how much each one's brightness (0..255) varies over the last seven pictures; jumps: how many of
10000 pixels change by more than 20 from one picture to the next."""
import glob, re, sys
import numpy as np
from PIL import Image

boxes = [None] + [tuple(int(v) for v in a.split(',')) for a in sys.argv[1:] if ',' in a]
for box in boxes:
    print('whole screen' if box is None else f'box {box}')
    for tag in (a for a in sys.argv[1:] if ',' not in a):
        files = sorted(glob.glob(f'build/trshot/flicker_{tag}_*.png'), key=lambda f: int(re.findall(r'_(\d+)\.png$', f)[0]))[-7:]
        if len(files) < 2: print(f'  {tag}: no pictures'); continue
        a = np.stack([np.asarray(Image.open(f).convert('RGB').crop(box) if box else Image.open(f).convert('RGB'), dtype=np.float32) @ np.array([.2126, .7152, .0722], dtype=np.float32) for f in files])
        s = a.std(0)
        print(f'  {tag}: brightness {a.mean():.2f}  std {s.mean():.3f}  worst 1 % {np.percentile(s, 99):.2f}  jumps {(np.abs(np.diff(a, axis=0)) > 20).mean() * 1e4:.2f}')

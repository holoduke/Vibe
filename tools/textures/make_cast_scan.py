# make_cast_scan.py <Concrete046_1K-JPG.zip> - the grain of cast concrete (assets/terrain_pbr/Concrete046; slot kTexCast) from the
# scan "Concrete 046" of ambientcg.com (CC0). Only what is fine: pinholes, the marks of the boards, the skin of the cement.
# The scan's own stains and its green cast are divided out - they came back every tile; stains, runs and the tone of each pour
# are the shader's (shaders/bridge_finish.glsl), by the place in the world. The colour's mean is kMean (linear): keep in step there.
import io, os, sys, zipfile
import numpy as np
from PIL import Image

kMean = 0.35
name = 'Concrete046'

def blur(a, r):                      # a box blur three times over, the picture repeating at its edges
    for _ in range(3):
        for ax in (0, 1):
            n = 2 * r + 1
            p = np.concatenate([np.take(a, range(-r - 1, 0), ax), a, np.take(a, range(0, r), ax)], ax)
            c = np.cumsum(p, ax)
            a = (np.take(c, range(n, c.shape[ax]), ax) - np.take(c, range(0, c.shape[ax] - n), ax)) / n
    return a

z = zipfile.ZipFile(sys.argv[1])
pic = lambda k: Image.open(io.BytesIO(z.read(f'{name}_1K-JPG_{k}.jpg'))).convert('RGB')
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'terrain_pbr', name)
os.makedirs(out, exist_ok=True)
c = np.asarray(pic('Color'), np.float64) / 255.0
lin = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
r = lin / blur(lin, 22)
grey = r @ np.array([0.2126, 0.7152, 0.0722])
r = np.clip(grey[..., None] + 0.3 * (r - grey[..., None]), 0.35, 1.7)
r *= kMean / r.reshape(-1, 3).mean(0)
s = np.where(r <= 0.0031308, r * 12.92, 1.055 * np.clip(r, 0, 1) ** (1 / 2.4) - 0.055)
Image.fromarray((np.clip(s, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, f'{name}_1K-JPG_Color.jpg'), quality=93, subsampling=0)
pic('NormalGL').save(os.path.join(out, f'{name}_1K-JPG_NormalGL.jpg'), quality=93, subsampling=0)
n = np.asarray(pic('NormalGL'), np.float64) / 127.5 - 1.0
print('grain: deviation of the colour', (r / kMean).std().round(3), ', slope', np.abs(n[..., :2]).mean().round(3))

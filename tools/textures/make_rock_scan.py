# The landscape's rock (slot 7: steep ground, cliffs close by, boulders) from a photo-scanned rock face (2026-12-28):
#   python tools/textures/make_rock_scan.py <folder with rock_face_03_{diff,nor_gl,disp,ao}_4k.jpg> assets/terrain_pbr
# -> RockFace03/RockFace03_2K-JPG_*.jpg. The shaders give the rock its tone by place (rock_form.glsl, terrain_rm_main_ground.glsl), so
# the scan brings light and dark only: its brown is taken out, its wide clouds of light and dark evened (a tile that repeats must
# not show one), its mean brought to 0.15. Its fine relief is made as strong as that of the scan it replaces (the shaders'
# strengths are set for that).
import os, sys
import numpy as np
from PIL import Image

src, out = sys.argv[1:3]; n = "rock_face_03"; o = os.path.join(out, "RockFace03"); os.makedirs(o, exist_ok=True)
K = np.array([.2126, .7152, .0722])


def half(a): return a.reshape(2048, 2, 2048, 2, -1).mean((1, 3))
def load(k, mode="RGB"): return np.asarray(Image.open(f"{src}/{n}_{k}_4k.jpg").convert(mode)).astype(np.float32)
def save(a, k): Image.fromarray(a.clip(0, 255).astype(np.uint8)).save(f"{o}/RockFace03_2K-JPG_{k}.jpg", quality=95, subsampling=0)


c = load("diff") / 255.0
l = half(np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4))
m = l.mean((0, 1)); l = l / (m / (m @ K))
Y = l @ K; l = Y[..., None] + (l - Y[..., None]) * .75
f = np.fft.fftfreq(2048)[:, None] * 2048; g = np.fft.rfftfreq(2048)[None] * 2048
low = np.fft.irfft2(np.fft.rfft2(Y) * np.exp(-(f * f + g * g) / (2 * 2.2 ** 2)), s=Y.shape)
l *= (Y.mean() / low)[..., None] ** .8
l *= .15 / (l @ K).mean()
save(np.where(l <= .0031308, l * 12.92, 1.055 * np.maximum(l, 1e-9) ** (1 / 2.4) - .055) * 255 + .5, "Color")
N = load("nor_gl") / 127.5 - 1; N /= np.linalg.norm(N, axis=2, keepdims=True); N = half(N)
N[..., :2] *= 1.7; N /= np.linalg.norm(N, axis=2, keepdims=True)
save(N * 127.5 + 128, "NormalGL")
d = half(load("disp", "L"))[..., 0]; q = np.quantile(d, [.005, .995]); save((d - q[0]) / (q[1] - q[0]) * 255, "Displacement")
save(half(load("ao", "L"))[..., 0], "AmbientOcclusion")
print("mean slope", np.abs(N[..., :2]).mean(), "mean colour", (l @ K).mean(), "spread", (l @ K).std())

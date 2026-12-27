"""Bake the club's periodic surface maps with the modelling tool's bundled Python and NumPy."""
from pathlib import Path
import struct
import zlib
import numpy as np

OUT = Path(__file__).resolve().parents[2] / 'levels/city/places/sports'
OUT.mkdir(exist_ok=True, parents=True)
rng = np.random.default_rng(815)
colour = np.empty((1024, 2048, 4), dtype=np.uint8)
normal = np.empty_like(colour)


def save(name, pixels):
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))
    data = b''.join(b'\0' + row.tobytes() for row in pixels)
    header = struct.pack('>IIBBBBB', 2048, 1024, 8, 6, 0, 0, 0)
    (OUT/name).write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) +
                           chunk(b'IDAT', zlib.compress(data, 9)) + chunk(b'IEND', b''))


def noise(nx, ny, x, y):
    a = rng.standard_normal((ny, nx))
    u, v = (x % 1) * nx, (y % 1) * ny
    i, j = u.astype(int), v.astype(int)
    u, v = u-i, v-j
    u, v = u*u*(3-2*u), v*v*(3-2*v)
    i1, j1 = (i+1) % nx, (j+1) % ny
    return (a[j, i]*(1-u)+a[j, i1]*u)*(1-v)+(a[j1, i]*(1-u)+a[j1, i1]*u)*v


def layer(x0, y0, rgb, h, rough, ao):
    def pack(dst, channels):
        tile = np.stack(np.broadcast_arrays(*channels), axis=-1).clip(0,255).astype(np.uint8)
        p = np.pad(tile, ((32,32),(32,32),(0,0)), mode='wrap')
        dst[y0:y0+p.shape[0], x0:x0+p.shape[1]] = p
    pack(colour, [*rgb, rough])
    dx = np.roll(h,1,1)-np.roll(h,-1,1)
    dy = np.roll(h,1,0)-np.roll(h,-1,0)
    scale = 127 / np.sqrt(1 + dx*dx + dy*dy)
    pack(normal, [128+dx*scale, 128+dy*scale, 0, ao])


def turf():
    y,x = np.indices((960,960))/960
    mat = noise(54,48,x,y)
    grain = noise(425,124,x+.004*mat,y) + .62*noise(319,104,x-y*.999+.003*mat,y)
    fleck = rng.standard_normal(x.shape)
    wilt = np.maximum(0, noise(33,38,x,y)+grain-.85)
    lum = 9*mat+19*grain+8*fleck
    layer(0,0,[75+lum+18*wilt,125+lum+4*wilt,52+lum*.6], .21*grain+.074*fleck,
          224+fleck*14, 240+grain*21)


def hardcourt(x,y):
    grit = rng.standard_normal(x.shape)
    binder = noise(276,133,x,y)
    grit += .7*binder + .24*noise(18,9,x,y)
    lum = 209+11*grit-27*(grit < -2.2)
    layer(1024,0,[lum]*3,.105*grit, 197+10*grit, 250+4*grit)


def maple(x,y):
    # Stagger the maple lengths, with a different cut and tint on every board.
    row = np.floor(16*y).astype(int)
    u = (x*2 + rng.random(16)[row]) % 2
    board = row*2+u.astype(int)
    warp = noise(4,23,x,y)
    fine = noise(28,220,x,y+.002*warp)
    pore = noise(114,366,x,y)
    flake = np.sin(np.pi*2*(y*127+1.6*warp+fine*.22))
    tone = rng.normal(0,9,32)[board] + 4*warp + 6*fine + 3*flake + 2*pore
    seam = ((16*y%1 < .039) | (u%1 < .0022))
    tone -= 40*seam
    layer(1024,512,[209+tone,163+tone,104+tone*.84],
          .021*fine+.007*pore-.24*seam, 81+8*fine+41*seam, 255-44*seam)


if __name__ == '__main__':
    turf()
    y,x = np.indices((448,960))
    hardcourt(x/960,y/448)
    maple(x/960,y/448)
    save('surface.png',colour)
    save('surface_n.png',normal)

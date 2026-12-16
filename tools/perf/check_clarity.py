"""Validate image-quality shaders and atlas footprints without a Vulkan device."""
import math
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = """taa.frag taau.frag compose.frag terrain_rm_resolve.frag
grass_raymarch.frag veg_depth.frag veg_imp_depth.frag cube.frag skin_blur.frag
lamp_shadow_dn.comp svgf_moments.frag mblur.comp clouds.comp bloom_down.frag bloom_up.frag""".split()


def variants():
    for src in SOURCES:
        yield src, src, []
    for line in (ROOT / 'tools/cmake/shaders.cmake').read_text().splitlines():
        match = re.match(r'vibe_shader\((\S+) (\S+) STAGE \w+ DEFS (.+?) NOTE ', line)
        if match and match[2] in SOURCES:
            yield match[1], match[2], match[3].split()


def check_atlas():
    # The coarser of the two trilinear taps must fit entirely inside a tile.
    prev = 1.5
    for i in range(4001):
        lod = i / 1000
        t = min(1, max(0, (lod - 2.75) * 4))
        margin = .5 + 2**lod if lod <= 2 else 4.5 + 3.5 * t*t*(3-2*t)
        assert margin >= .5 * 2**math.ceil(lod)
        assert 0 <= margin - prev < .022
        prev = margin


def check_bloom():
    # A separable tent must match the original three bilinear samples
    # per axis for every basis vector, including a clamped boundary.
    for width in (1, 2, 5, 16):
        for dst in (2 * width, 2 * width + 1):
            for i in range(dst):
                x = (i + .5) * width / dst - .5
                f = x % 1
                for r in (1/32, .125, .375, .5, .75, .875, 1):
                    a, d = .25 * max(r-f, 0), .25 * max(r+f-1, 0)
                    right = f + a - d
                    lo = math.floor(x) - a / max(1-right, 1e-6)
                    hi = math.floor(x) + 1 + d / max(right, 1e-6)
                    for pixel in range(width):
                        def linear(pos):
                            return max(0, 1 - abs(min(max(pos, 0), width-1) - pixel))
                        old = (linear(x-r) + 2*linear(x) + linear(x+r)) * .25
                        new = (1-right)*linear(lo) + right*linear(hi)
                        assert abs(old-new) < 1e-10, (width, dst, i, r, pixel)


def main():
    check_atlas()
    check_bloom()
    count = 0
    with tempfile.TemporaryDirectory() as tmp:
        output = Path(tmp) / 'shader.spv'
        for name, src, flags in variants():
            for depth in ([], ['-DVIBE_REVZ=1']):
                subprocess.run(['glslc', '--target-env=vulkan1.3', '-O', '-Ishaders',
                                *flags, *depth, 'shaders/' + src, '-o', output],
                               cwd=ROOT, check=True)
                subprocess.run(['spirv-val', '--target-env', 'vulkan1.3', output], check=True)
                count += 1
            print(name, 'OK', flush=True)
    print(f'{count} validated modules')


if __name__ == '__main__':
    main()

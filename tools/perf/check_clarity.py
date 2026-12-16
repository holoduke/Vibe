"""Validate image-quality shaders and atlas footprints without a Vulkan device."""
import math
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = """taa.frag taau.frag compose.frag terrain_rm_resolve.frag
grass_raymarch.frag veg_depth.frag veg_imp_depth.frag cube.frag skin_blur.frag
lamp_shadow_dn.comp svgf_moments.frag mblur.comp clouds.comp""".split()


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


def main():
    check_atlas()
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

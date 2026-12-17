"""Validate image-quality shaders and atlas footprints without a Vulkan device."""
import math
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = """taa.frag taau.frag svgf_atrous.frag deferred_lighting.frag compose.frag terrain_rm_resolve.frag
grass_raymarch.frag veg_depth.frag veg_imp_depth.frag cube.frag skin_blur.frag
lamp_shadow_dn.comp refl_dn.comp svgf_moments.frag mblur.comp mblur_tile.comp clouds.comp bloom_down.frag bloom_up.frag
dof_pre.comp dof_gather.comp dof_comb.comp light_vis_tiles.comp light_vis.comp light_vis_join.comp light_vis_pick.comp
rr_guides.comp ltm_lum.comp ssdm_ground.frag mesh_part_cull.comp weather_shelter.comp veg.vert veg_cull.comp tree_shadow.comp cube_skin.vert face_morph.comp""".split()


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


def check_bindings(src, output, variant, reversed_z):
    if src not in ('svgf_moments.frag', 'svgf_atrous.frag', 'cube.frag', 'deferred_lighting.frag',
                   'lamp_shadow_dn.comp', 'refl_dn.comp', 'veg_imp_depth.frag'):
        return
    asm = subprocess.check_output(['spirv-dis', output], text=True)
    sets = dict(re.findall(r'OpDecorate (\S+) DescriptorSet (\d+)', asm))
    bindings = [int(n) for var, n in re.findall(r'OpDecorate (\S+) Binding (\d+)', asm)
                if sets.get(var) == '0']
    if variant in ('veg_flat_depth.frag', 'veg_flat_gbuf.frag', 'veg_imp_depth.frag', 'veg_card_gbuf.frag'):
        # The depth pre-pass needs late coverage to discard holes. Only
        # the flat colour pass may use early, read-only hardware EQUAL.
        flat = variant.startswith('veg_flat')
        assert ('EarlyFragmentTests' in asm) == (variant == 'veg_flat_gbuf.frag'), variant
        assert ('DepthReplacing' in asm) == (not flat), variant
        assert ('BuiltIn FragDepth' in asm) == (not flat), variant
        if not flat:
            assert ('DepthLess' if reversed_z else 'DepthGreater') in asm, variant
        assert 4 in bindings, variant  # baked colour and auxiliary atlas
    if src == 'veg_imp_depth.frag':
        return
    if src.startswith('svgf_'):
        assert sorted(bindings) == [0, 1, 2, 3], (src, bindings)
        assert 'PushConstant' in asm
        if src == 'svgf_moments.frag':
            assert asm.count('OpImageWrite') == 1
            assert not re.search(r'OpDecorate \S+ Location', asm)
        else:
            assert 'OpImageWrite' not in asm and 'OpImageFetch' in asm
    elif src == 'cube.frag':
        assert not {19, 22, 23}.intersection(bindings), bindings
    else:
        # The lighting draw and its indirect filters must agree on the
        # storage buffer for tile lists (8) and the motion texture (11).
        assert bindings.count(8) == 1 and bindings.count(11) == 1, (src, bindings)
        var = next(var for var, n in re.findall(r'OpDecorate (\S+) Binding (\d+)', asm)
                   if sets.get(var) == '0' and n == '8')
        assert re.search(re.escape(var) + r' = OpVariable \S+ StorageBuffer', asm), src
        if src == 'deferred_lighting.frag':
            assert {39, 40}.issubset(bindings), bindings  # saved visibility keys for moving-camera GI
            assert 'OpAtomicOr' in asm and 'OpAtomicIAdd' in asm, src


def check_shadow_filter():
    # A texel boundary moves the kernel one sample. Both the value and
    # slope should be continuous even for a single thin occluder.
    def sample(x, blocker):
        base = math.floor(x)
        f = x - base
        left = .5 * (1-f)**2
        right = .5 * f*f
        weights = (left, 1-left-right, right)
        return sum(w for i, w in enumerate(weights) if i+base-1 == blocker)

    for i in range(-400, 401):
        x = i / 100
        assert abs(sum(sample(x,b) for b in range(-6,7))-1) < 1e-10
    for b in range(-2,3):
        eps = 1e-5
        assert abs(sample(eps,b) - 2*sample(0,b) + sample(-eps,b)) < 3*eps**2


def check_tree_motion():
    # Project a stationary tree from a moving eye. Moving a sample along
    # the current ray must not add false motion for a stationary camera.
    for depth in (160, 240, 270, 300):
        for radius in (0, 3, 10):
            for relief in (0, .3, .7, 1):
                for shift in (-4, 0, 3):
                    for forward in (-5, 0, 1):
                        plane = depth - relief * radius
                        scale = max(1, depth / plane)
                        k = (1 / scale - 1) * relief
                        # Homogeneous previous position plus a multiple
                        # of the projection of the current camera.
                        x = .4 * plane - shift
                        z = plane - forward
                        got = (x - k * shift) / (z - k * forward)
                        at = 1 / ((1 - relief) / plane + relief / depth)
                        want = (.4 * at - shift) / (at - forward)
                        assert abs(got - want) < 1e-10


def main():
    check_tree_motion()
    check_shadow_filter()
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
                check_bindings(src, output, name, bool(depth))
                count += 1
            print(name, 'OK', flush=True)
    print(f'{count} validated modules')


if __name__ == '__main__':
    main()

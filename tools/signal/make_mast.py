# The masts over two lanes (2026-12-27, the hotel's junction): run in Blender -  blender -b --python tools/signal/make_mast.py
# Writes, in levels/city/signal:
#   mast2.mesh            the pole, a long braced arm and the cabinet - no heads
#   head1.mesh            ONE head with its hanger, its middle lens at x 0: placed along the arm over its lane
#   lamp1_<r|y|g>_<s|l|r>.mesh   that head's lit lens as an ARROW: straight on, left, right (signals.cpp draws the one that is on)
# Frame and helpers: make_signal.py (origin the pole's foot; the arm toward -X, the lenses look back along -Y).
import os
here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, 'make_signal.py')).read()
__file__ = os.path.join(here, 'make_signal.py')
exec(src[:src.index('\nsignal(); stats(')])      # (its helpers and `head`; nothing is written)

ARM = 8.9                   # metres from the pole to the arm's tip: the inner lane's middle lies up to 8.05 m from the pole
HEAD_Z = 5.45


def mast():
    cyl(STEEL, (0, 0, 0.0), (0, 0, 0.55), 0.17, 18)
    box(YELLOW, (-0.172, -0.172, 0.55), (0.172, 0.172, 0.61))
    cyl(STEEL, (0, 0, 0.55), (0, 0, 7.1), 0.11, 18)
    cyl(STEEL, (0, 0, 7.1), (0, 0, 7.16), 0.13, 18)
    # the arm: two tubes one over the other with ties - a truss, as an arm of nine metres is built
    top, low = 6.75, 6.30
    cyl(STEEL, (0, 0, low), (-ARM, 0, low + 0.10), 0.062, 14)
    cyl(STEEL, (0, 0, top), (-ARM + 0.15, 0, low + 0.24), 0.045, 12)
    n = 9
    for k in range(n):
        a, b = k / n, (k + 1) / n
        xa, xb = -a * (ARM - 0.3) - 0.12, -b * (ARM - 0.3)
        za = low + 0.10 * a
        zb = top + (low + 0.24 - top) * b
        cyl(STEEL, (xa, 0, za), (xb, 0, zb), 0.018, 6)
    cyl(STEEL, (-ARM, 0, low + 0.10), (-ARM - 0.03, 0, low + 0.10), 0.075, 14)      # its cap
    cyl(STEEL, (0, 0, 7.05), (-4.4, 0, low + 0.30), 0.016, 8)                        # the stay
    # flange, nuts, clamps, cabinet - as the short mast's
    cyl(STEEL, (0, 0, .002), (0, 0, .075), .25, 18)
    for k in range(8):
        a = TAU * k / 8
        cyl(STEEL, (.21 * math.cos(a), .21 * math.sin(a), .075), (.21 * math.cos(a), .21 * math.sin(a), .125), .022, 6)
    for z in (low, top):
        cyl(STEEL, (0, 0, z - .09), (0, 0, z + .09), .14, 14)
    box(BLACK, (.361, -.19, 0), (.839, .19, .102))
    rbox(STEEL, (.35, -.19, .088), (.85, .2, 1.121), .013, 2)
    box(BLACK, (.367, -.197, .141), (.833, -.189, 1.089))
    box(STEEL, (.376, -.207, .152), (.824, -.197, 1.079))
    box(STEEL, (.34, -.227, 1.115), (.86, .216, 1.15))


def head1():
    cyl(STEEL, (0, 0.05, HEAD_Z + 0.5), (0, 0.05, 6.36), 0.03, 10)
    box(STEEL, (-0.09, -0.02, 6.24), (0.09, 0.10, 6.46))
    head(0.0, HEAD_Z)


def arrow(mat, k, way):
    """The lit arrow on lens k (1 top, 0 middle, -1 bottom), a hair before the glass."""
    z0, y, s = HEAD_Z + k * STEP, -.262, LR * 0.80
    # straight on: up; a shaft and a head, turned for left and right (as the driver sees it: he looks along +Y, his right is +X)
    shape = [(-.17, -1), (.17, -1), (.17, .05), (.62, .05), (0, 1), (-.62, .05), (-.17, .05)]
    turn = {'s': lambda x, z: (x, z), 'r': lambda x, z: (z, -x), 'l': lambda x, z: (-z, x)}[way]
    P = [turn(x, z) for x, z in shape]
    V = [(x * s, y, z0 + z * s) for x, z in P]
    tri(mat, V[0], V[1], V[2]); tri(mat, V[0], V[2], V[6]); tri(mat, V[5], V[3], V[4])


def facing(g):      # (every triangle's normal toward the driver, -Y)
    out = []
    v = G[g]
    for i in range(0, len(v), 3):
        a, b, c = v[i:i + 3]
        if (b[0] - a[0]).cross(c[0] - a[0]).y > 0: a, b, c = a, c, b
        n = Vector((0, -1, 0))
        out += [(a[0], n, a[2]), (b[0], n, b[2]), (c[0], n, c[2])]
    G[g] = out


mast(); stats('mast2.mesh', write('mast2.mesh')); to_blend('mast2'); G.clear()
head1(); stats('head1.mesh', write('head1.mesh')); to_blend('head1'); G.clear()
for mat, k, nm in (('g_sig_r', 1, 'r'), ('g_sig_y', 0, 'y'), ('g_sig_g', -1, 'g')):
    for way in 'slr':
        arrow(mat, k, way); facing(mat)
        stats('lamp1_%s_%s.mesh' % (nm, way), write('lamp1_%s_%s.mesh' % (nm, way))); G.clear()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, 'mast.blend'))

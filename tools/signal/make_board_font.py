# THE LETTERING OF THE LIVE BOARDS (2026-12-27): blender -b --python tools/signal/make_board_font.py
# Writes levels/city/signal/board.font: `glyph <code> <advance> <x y> ...` (`small`: the same with fewer), three points a triangle, a capital 1 high, its foot at 0. The outlines are
# those of Inter (SIL Open Font License), which comes with Blender, drawn a little heavier. Read by vk_engine/places/bus_boards.cpp;
# tools/airfield/make_air_gate.py writes the boards' fixed words with the same letters (board_text).
import bpy, os

_here = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(os.path.dirname(_here)), 'levels', 'city', 'signal', 'board.font')
CHARS = [chr(c) for c in range(32, 127)]
WEIGHT, ROUND = 0.012, 2            # (of the letter's size; points on a curve)

font = bpy.data.fonts.load(os.path.join(bpy.utils.system_resource('DATAFILES'), 'fonts', 'Inter.woff2'))

def outline(body, weight=WEIGHT, fine=ROUND):
    cu = bpy.data.curves.new('t', 'FONT'); cu.font = font; cu.body = body; cu.size = 1.0; cu.resolution_u = fine; cu.offset = weight
    ob = bpy.data.objects.new('t', cu); bpy.context.scene.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get())); me.calc_loop_triangles()
    tri = []
    for t in me.loop_triangles:
        p = [(me.vertices[i].co.x, me.vertices[i].co.y) for i in t.vertices]
        a = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0])
        if abs(a) > 1e-9: tri += p if a > 0 else p[::-1]
    bpy.data.objects.remove(ob)
    return tri

cap = max(y for _, y in outline('H'))
left = lambda s: min(x for x, _ in outline(s)); right = lambda s: max(x for x, _ in outline(s))
# (how far on after a letter: from where the next H begins behind it)
hh = right('HH') - right('H')
lines = ['# ' + os.path.basename(__file__) + ': do not edit by hand']
n = 0
for c in CHARS:
    adv = (right('H' + c + 'H') - right('H')) - hh
    tri = outline(c) if c != ' ' else []
    n += len(tri) // 3
    small = outline(c, fine=1) if c != ' ' else []        # (for small words on a board: half the triangles)
    lines.append('small %d %.4f %s' % (ord(c), adv / cap, ' '.join('%.4f %.4f' % (x / cap, y / cap) for x, y in small)))
    lines.append('glyph %d %.4f %s' % (ord(c), adv / cap, ' '.join('%.4f %.4f' % (x / cap, y / cap) for x, y in tri)))
open(OUT, 'w', encoding='ascii', newline='\n').write('\n'.join(lines) + '\n')
print('board.font: %d letters, %d triangles, a capital %.3f of its size' % (len(CHARS), n, cap))

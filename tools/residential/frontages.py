"""Shoreside front gardens, apartment entrances and the north square.
Loaded by make_shoreside.py. Distances are in the plot's Blender frame.
"""


def planted_box(x, y, z, width, colour, seed, depth=.34):
    # A trough with a recessed bed and clusters of broad leaves.
    left, right = x - width / 2, x + width / 2
    a, b = y - depth / 2, y + depth / 2
    box('wood_d', (left, a, z), (right, b, z+.22))
    box('wood', (left-.018, a-.018, z+.185), (right+.018, b+.018, z+.235))
    box('soil', (left+.018, a+.018, z+.235), (right-.018, b-.018, z+.24))
    rng = random.Random(seed)
    n = max(3, round(width / .19))
    for j in range(n):
        cx = left + (j+.5) * width/n
        cy = y + rng.uniform(-.06, .06)
        h = z + rng.uniform(.34, .54)
        for k in range(5):
            angle = TAU*k/5 + j*1.7
            dx, dy = math.cos(angle), math.sin(angle)
            reach = rng.uniform(.12, .23)
            root = (cx, cy, z+.235)
            tip = (cx+dx*reach, cy+dy*reach, h-.025*k)
            side = (cx+.51*dx*reach, cy+.51*dy*reach, h-.018*k+.02)
            l = (side[0]-.054*dy, side[1]+.054*dx, side[2])
            r = (side[0]+.054*dy, side[1]-.054*dx, side[2])
            quad2('plant' if k%2 else 'bin_g', root, r, tip, l)
        if j%3 != 1:
            ball(colour, (cx+.035, cy, h), .066, .75, 5, 3)


def doorstep(d):
    # Use the actual top of each landing. C and E have only narrow
    # individual treads, so their mats belong on the path below.
    x, y, z, mat = {
        'a': (-.55, 5.52, F0-.02, 'rug_a'),
        'b': (1.95, 5.72, F0-.02, 'rug_b'),
        'c': (.4, 5.31, ZP-.06, 'rug_b'),
        'd': (-.45, 5.52, F0-.02, 'carpet'),
        'e': (-1.45, 4.93, ZP-.06, 'rug_a'),
        'f': (0, 5.67, ZP, 'carpet')
    }[d]
    width = 1.65 if d == 'f' else .94
    box(mat, (x-width/2, y-.285, z+.002), (x+width/2, y+.285, z+.016))
    for side in (-1, 1):
        for off in (.18, .226):
            v = y + off*side
            box('fab_c', (x-width/2, v, z+.016), (x+width/2, v+.021, z+.019))

    if d == 'f':
        # The ten flats share one sheltered entrance. Two columns of
        # five letterboxes and the door buzzer are on the timber piers.
        box('metal_d', (-2.32, 4.56, 2.92), (2.32, 6.28, 3.03))
        box('wood', (-2.24, 4.63, 2.855), (2.24, 6.22, 2.92))
        for x in (-1.68, 1.68):
            cyl('metal_d', (x, 4.72, 3.03), (x, 6.37, 3.77), .024)
            cyl('lamp', (x*.57, 5.27, 2.83), (x*.57, 5.27, 2.86), .088, 10)
        box('metal_d', (-2.03, 6.09, 1.01), (-1.33, 6.23, 1.9))
        for col in range(2):
            for row in range(5):
                x, z = -2.01+col*.334, 1.03+row*.173
                box('door', (x, 6.07, z), (x+.32, 6.09, z+.158))
                box('black', (x+.024, 6.062, z+.096), (x+.295, 6.07, z+.122))
                box('number', (x+.03, 6.06, z+.027), (x+.136, 6.07, z+.065))
                cyl('bronze', (x+.274, 6.055, z+.05), (x+.274, 6.07, z+.05), .017, 6)
        box('metal_d', (1.47, 6.125, 1.32), (1.73, 6.23, 1.85))
        box('screen', (1.49, 6.12, 1.65), (1.71, 6.125, 1.82))
        for i in range(5):
            box('chrome', (1.51, 6.11, 1.37+.05*i), (1.69, 6.125, 1.4+.05*i))
        rect_rec(M.SH, -2.32, 4.56, 2.32, 6.28, 3.03)
        addcol((-2.32, 4.56, 2.855), (2.32, 6.28, 3.03))



    # A border beside the path, or planted along the veranda rail at B.
    if d == 'b':
        for x in (-3.17, -.48):
            planted_box(x, 4.38, 1.03, 1.84, 'blooms' if x < -1 else 'white', round(x*13))
            for u in (x-.7, x+.7):
                box('metal_d', (u-.023, 4.37, 1.0), (u+.023, 4.62, 1.047))
                box('metal_d', (u-.023, 4.56, 1.0), (u+.023, 4.62, 1.256))
        return
    x, y, width, colour = {
        'a': (-2.84, 4.28, 2.45, 'blooms'),
        'c': (-2.98, 4.6, 3.2, 'citrus'),
        'd': (1.77, 4.85, 2.12, 'white'),
        'e': (1., 4.43, 2.64, 'blooms'),
        'f': (2.96, 4.88, 2.04, 'citrus')
    }[d]
    box('wood_d', (x-width/2, y-.285, -.28), (x+width/2, y+.285, .255))
    addcol((x-width/2, y-.29, -.28), (x+width/2, y+.29, .485))
    planted_box(x, y, .25, width, colour, ord(d), .58)
    rect_rec(M.NG, x-width/2-.06, y-.35, x+width/2+.06, y+.35)
    if d in ('a', 'c', 'e'):
        # The second set of flowers grows up an open trellis.
        for u in (x-.62, x+.62):
            box('wood_d', (u-.04, y+.18, .45), (u+.04, y+.26, 1.66))
        for i in range(5):
            box('wood', (x-.72, y+.135, .84+i*.18), (x+.72, y+.18, .88+i*.18))
        for j in range(3):
            u = x + (j-1)*.49
            for i in range(6-j):
                z = .57+i*.165
                dx = (.096 if i%2 else -.096)
                cyl('bin_g', (u-dx, y+.08, z), (u+dx, y+.08, z+.165), .014, 4, False)
                quad2('plant', (u, y+.08, z+.08), (u+dx, y-.08, z+.02),
                      (u+dx*2, y-.11, z+.16), (u+dx, y+.05, z+.2))
                if i%2:
                    ball(colour, (u+dx, y+.015, z+.16), .079, 1.1, 5, 3)


def balcony(x, z, level):
    # Return the open ends of the railing to the facade.
    for u in (x-2.25, x+2.25):
        box('metal_d', (u-.021, 5.46, z+.95), (u+.021, 6.4, z+1.02))
        for j in range(4):
            y = 5.63+j*.205
            box('metal_d', (u-.015, y, z), (u+.015, y+.034, z+.95))
    variant = (level + (2 if x < 0 else 0)) % 4
    if variant != 1:
        # Hooks straddle the rail so the load hangs outside the window.
        offset = (-1.12, 0, 1.14, -.34)[variant]
        for dx in (-.43, .43):
            u = x+offset+dx
            box('metal_d', (u-.023, 5.19, z+1.02), (u+.023, 5.52, z+1.054))
            box('metal_d', (u-.023, 5.21, z+.77), (u+.023, 5.25, z+1.03))
        planted_box(x+offset, 5.2, z+.72, 1.29,
                    ('blooms', 'white', 'citrus', 'white')[variant], level*21+variant, .29)
    if variant in (0, 1, 3):
        # A folded beach towel draped over the rail, rippled at its hem.
        u = x + (1.14 if variant != 1 else -.95)
        colour = ('fab_a', 'balcony_stripe', 'fab_c', 'sea_green')[variant]
        def edge(i, drop):
            a = math.sin(1.64*i)
            return (u+.105*i, 5.38-.043*drop*a, z+1.04-drop*(.65+.034*a))
        for i in range(8):
            quad2(colour, edge(i, 0), edge(i+1, 0), (u+.105*(i+1), 5.53, z+1.04), (u+.105*i, 5.53, z+1.04))
            for a, b, g in ((0, .74, colour), (.74, .82, 'linen'), (.82, 1, colour)):
                quad2(g, edge(i, a), edge(i, b), edge(i+1, b), edge(i+1, a))

def stall_sign(words, x, y, z, width, height, colour='number'):
    # +Y faces the queue. Fit Blender's font to the space between the posts.
    font = bpy.data.curves.new('sign', 'FONT')
    font.body = words
    font.resolution_u = 4
    obj = bpy.data.objects.new('sign', font)
    bpy.context.scene.collection.objects.link(obj)
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    mesh.calc_loop_triangles()
    left, low = (min(v.co[k] for v in mesh.vertices) for k in (0, 1))
    right, high = (max(v.co[k] for v in mesh.vertices) for k in (0, 1))
    scale = min(width/(right-left), height/(high-low))
    pts = [(x-(v.co.x-(left+right)*.5)*scale, y, z+(v.co.y-(low+high)*.5)*scale)
           for v in mesh.vertices]
    for t in mesh.loop_triangles:
        opoly(colour, [pts[i] for i in t.vertices], (0, 1, 0))
    bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.meshes.remove(mesh)
    bpy.data.curves.remove(font)


def fruit_crate(x, colour, price, seed):
    # Slatted boxes tip toward the shoppers, with a second layer of fruit.
    rng = random.Random(seed)
    with at(x, 140.5):
        def height(y): return 1.18-.23*y
        hexa('wood_d', (-.444, -.395, height(-.395)), (.888, 0, 0),
             (0, .79, -.23*.79), (0, 0, .035))
        for side in (-1, 1):
            u = side*.425
            hexa('wood', (u-.018, -.395, height(-.395)), (.036, 0, 0),
                 (0, .79, -.23*.79), (0, 0, .16))
            box('wood_d', (u-.018, -.39, 1.068), (u+.018, -.33, 1.31))
            for z in (.03, .112):
                y = .38*side
                box('wood', (-.438, y-.014, height(y)+z), (.438, y+.014, height(y)+z+.062))
        for tier in range(2):
            for i in range(5-tier):
                for j in range(4-tier):
                    if tier and rng.random()<.32:
                        continue
                    u = (i-2+tier*.5)*.165 + rng.uniform(-.011, .011)
                    v = (j-1.5+tier*.5)*.177 + rng.uniform(-.013, .013)
                    r = rng.uniform(.071, .086)
                    h = height(v)+.112+.123*tier
                    ball(colour, (u, v, h), r, 1.24 if colour=='pear' else .94, 6, 3)
                    if (i+j+seed)%3==0:
                        quad2('bin_g', (u, v, h+r*.8), (u+.04, v-.024, h+r),
                              (u+.087, v, h+r+.038), (u+.04, v+.026, h+r+.021))
    box('screen', (x-.169, 140.95, .857), (x+.169, 141.095, 1.046))
    stall_sign(price, x, 141.103, .954, .272, .117)


def north_square():
    if LOD: return
    bench(21, 141, 1, SQUARE_Z)
    bench(35, 141, 3, SQUARE_Z)
    for x in (21, 35):
        for y in (139.28, 142.72):
            box('wood_d', (x-.58, y-.303, SQUARE_Z), (x+.58, y+.303, .45))
            addcol((x-.58, y-.303, SQUARE_Z), (x+.58, y+.303, .683))
            planted_box(x, y, .448, 1.16, 'blooms' if y>141 else 'citrus', x, .6)
    for x in (25, 31):
        for y in (137, 141):
            box('wood_d', (x-.08, y-.08, SQUARE_Z), (x+.08, y+.08, 2.9), True)
            box('metal_d', (x-.09, y-.09, SQUARE_Z), (x+.09, y+.09, .43))
            for z in (.43, 2.25, 2.69):
                box('bronze', (x-.096, y-.096, z), (x+.096, y+.096, z+.062))
            cyl('wood', (x, y, 2.18), (x, y+(139-y)*.34, 2.86), .072, 6)
        for side in (-1, 1):
            cyl('wood_d', (x, 139, 3.64), (x, 139+side*2.7, 2.89), .075, 6)
        box('wood', (x-.072, 136.37, 2.75), (x+.072, 141.63, 2.88))
    for y in (137, 141):
        box('wood_d', (24.47, y-.081, 2.76), (31.53, y+.081, 2.9))
    # Striped canvas pitches down to a scalloped edge on both sides.
    for i in range(18):
        x = 24.4 + i*.4
        g = 'linen' if i%2 else 'sea_green'
        for side in (-1, 1):
            y = 139+side*2.77
            quad2(g, (x, 139, 3.77), (x+.4, 139, 3.77), (x+.4, y, 2.96), (x, y, 2.96))
            # A double hem keeps the two faces apart at grazing angles.
            inner = y - side*.026
            for j in range(4):
                a, b = x+.1*j, x+.1*(j+1)
                za = 2.72-.11*math.sin(math.pi*j/4)
                zb = 2.72-.11*math.sin(math.pi*(j+1)/4)
                for v, normal in ((y, side), (inner, -side)):
                    opoly(g, [(a, v, 2.96), (b, v, 2.96), (b, v, zb), (a, v, za)], (0, normal, 0))
                opoly('wood_d', [(a, y, za), (b, y, zb), (b, inner, zb), (a, inner, za)], (0, 0, -1))
    rect_rec(M.SH, 24.4, 136.23, 31.6, 141.77, 3.77)
    for x in (26.45, 29.55):
        box('metal_d', (x-.035, 141, 2.82), (x+.035, 141.9, 2.9))
    box('wood', (25.98, 141.816, 2.38), (30.02, 141.931, 3.24))
    box('sea_green', (26.037, 141.93, 2.433), (29.963, 141.953, 3.187))
    stall_sign('SHORESIDE', 28, 141.962, 2.929, 3.50, .385)
    stall_sign('FRUIT  &  VEG', 28, 141.962, 2.595, 2.22, .163, 'citrus')
    # One local light serves the counter. The other bulbs use the same
    # emissive material as the street lamps, without extra point lights.
    light_out(28, 140.37, 2.54)
    def anchor(k):
        return (25+.5*k, 141.16, 2.72-.31*math.sin(math.pi*k/12))
    for i in range(12):
        cyl('black', anchor(i), anchor(i+1), .011, 5, False)
        if i:
            x, y, z = anchor(i)
            cyl('bronze', (x, y, z-.075), (x, y, z), .039, 6)
            ball('festoon', (x, y, z-.112), .063, 1.18, 8, 4)

    box('wood_d', (25, 140, SQUARE_Z), (31, 141, 1.06), True)
    for i in range(30):
        x = 25.11+i*.193
        box('sea_green', (x, 141, .23), (x+.18, 141.028, .892))
    for z in (.19, .82):
        box('wood', (25.08, 141.029, z), (30.92, 141.082, z+.07))
    for x in (25.09, 27, 29, 30.91):
        box('wood', (x-.039, 141.03, .23), (x+.039, 141.082, .82))
    for i, g in enumerate(('pear', 'citrus', 'apple', 'aubergine', 'pear', 'apple')):
        fruit_crate(25.6+i*.96, g, ('2.40', '1.80', '3.50', '2.90', '1.60', '2.20')[i], i)

# Public parking behind Northbank's garages. Loaded by make_northbank.py in Blender.
# Lay out paint, parking spots and colliders in the same local east/south coordinates.
def visitor_parking():
    layout = (ROOT / "src/engine/northbank_parking.h").read_text()
    def setting(key):
        return float(re.search(rf"\b{key} = ([-.\d]+)f;", layout)[1])

    floor, fence = setting("parkingY"), setting("gateZ")
    west, east = setting("westGateX"), setting("eastGateX")
    bays, paint = [], ["vibe-paint 1", "wear_seed 7613"]
    north, south, left, right = 0, 3.14159, -1.5708, 1.5708

    def slab(m, x0, d0, x1, d1, h0, h1, solid=False, show=0, bottom=False):
        box(m, (x0,-d1,h0), (x1,-d0,h1), solid, bottom=bottom, show=show)

    def stripe(a,b,c,d,colour="white",w=.11):
        paint.append(f"line {a:g} {floor} {b:g} {c:g} {floor} {d:g} {w} {colour}")

    def area(kind, x0,d0,x1,d1):
        paint.append(f"{kind} n 4 {x0:g} {floor} {d0} {x1:g} {floor} {d0} {x1:g} {floor} {d1} {x0:g} {floor} {d1}")

    def arrow(x,d,yaw,kind="ahead"):
        paint.append(f"arrow {x:g} {floor} {d:g} {yaw} {kind} 3.4 white")

    def lamp(x,d):
        slab("concrete",x-.32,d-.32,x+.32,d+.32,0,.59,True)
        cyl("steel",(x,-d,.5),(x,-d,7.3),.119,12,r1=.061)
        collide((x-.1,-d-.1,.5),(x+.1,-d+.1,7.3))
        beam("silver",(x,-d-1.6,7.2),(x,-d+1.6,7.2),.12)
        for t in (d-1.55,d+1.55):
            slab("roof",x-.23,t-.55,x+.23,t+.55,7.06,7.28,bottom=True)
            slab("lamp",x-.18,t-.51,x+.18,t+.51,7.02,7.06,bottom=True)
        LIGHTS.append((x,-d,6.98))

    def bollard(x,d):
        cyl("steel",(x,-d,0),(x,-d,1.08),.094,12)
        cyl("yellow",(x,-d,.74),(x,-d,.93),.098,12,caps=False)
        collide((x-.09,-d-.09,0),(x+.09,-d+.09,1.08))

    def barrier(a,b):
        # Continuous physical plinth with see-through steel above. Long stretches
        # along the solid back wall of the garages need only the plinth.
        slab("concrete",a,fence-.24,b,fence+.24,-.1,.84,True)
        slab("navy",a,fence-.26,b,fence+.26,.74,.92)
        if a >= -108 and b <= 36:
            return
        collide((a,-fence-.08,.84),(b,-fence+.08,2.42),see=True)
        for h in (1,1.74,2.31):
            slab("steel",a,fence-.06,b,fence+.06,h,h+.08)
        count = math.ceil((b-a)/2.8)
        for i in range(count+1):
            x = a+(b-a)*i/count
            slab("silver",x-.05,fence-.08,x+.05,fence+.08,.89,2.46)
            if i<count:
                for j in range(1,10):
                    u = x+(b-a)*j/(10*count)
                    slab("steel",u-.016,fence-.018,u+.016,fence+.018,.91,2.34,show=92)

    def checkpoint(x,num):
        zone("check"+num)
        # 6.8 m carriageway with a separate 2.4 m pedestrian opening
        # beside the window. An island and posts keep cars off the walk.
        d = fence
        slab("concrete",x-7.8,d-3.1,x-3.4,d+3.1,0,.22)
        slab("shell",x-7.6,d-2.2,x-4.6,d+2.2,.2,1.22,True)
        slab("glass",x-7.57,d-2.16,x-4.63,d+2.16,1.22,2.61,True)
        for u in (x-7.55,x-4.65):
            for v in (d-2.14,d,d+2.14):
                slab("steel",u-.075,v-.075,u+.075,v+.075,1.17,2.74)
        slab("roof",x-7.82,d-2.45,x-4.35,d+2.45,2.6,2.85,bottom=True)
        slab("orange",x-7.83,d-2.46,x-4.34,d+2.46,2.73,2.82)
        # Desk, monitor and badge reader visible through the cabin glass.
        slab("dark",x-5.8,d-2.13,x-4.43,d+2.13,1.18,1.28)
        slab("black",x-5.2,d-.22,x-5.1,d+.22,1.28,1.52,show=92)
        slab("roof",x-5.27,d-.49,x-5.07,d+.49,1.51,2.06,show=92)
        slab("worklight",x-5.28,d-.43,x-5.27,d+.43,1.57,2,show=92)
        for t in (-1,1):
            u,v = x+3.68*t,d+1.23*t
            slab("navy",u-.16,v-.18,u+.16,v+.18,0,1.37,True)
            slab("turquoise",u-.17,v-.19,u+.17,v+.19,1.22,1.31)
        banner((x-6.1,-d-2.21,.43),X,"CONTROL",2.5,.62)
        banner((x-6.1,-d-2.21,1.48),X,num,1.16,.83,"navy","mint")
        for u in (x-10.2,x-8.98,x-7.76):
            bollard(u,d)
        banner((x-9,-d-.15,2.98),X,"WALK",2.5,.64,"turquoise","black")
        banner((x-9,-d+.15,2.98),-X,"WALK",2.5,.64,"turquoise","black")
        for u in (x-10.2,x-7.8):
            slab("steel",u-.06,d-.07,u+.06,d+.07,.98,3.62,True)
        for v in (59,79):
            paint.append(f"zebra {x-9:g} {floor} {v} {right} 2.4 7.6 0.32 0.28 white")
        for a,b in ((d-8,55),(63,75)):
            for u in (x-10.19,x-7.81):
                stripe(u,a,u,b,"yellow")
        area("hatch 0.13 0.88 45 yellow",x-7.45,d+3.4,x-3.62,54.95)
        # Refuge between the two crossings and a marked queue through the
        # middle row. Keep the junctions in both aisles unobstructed.
        for u in (x-10.69,x-7.31):
            slab("concrete",u-.42,63.26,u+.42,74.74,0,.2)
            for v in (63.8,74.2):
                bollard(u,v)
        stripe(x,63,x,75,"yellow",.15)
        arrow(x+1.85,69,north)
        arrow(x-1.85,69,south)
        for t in (-1,1):
            stripe(x+t*3.7,63,x+t*3.7,75)
        area("hatch 0.14 0.97 45 yellow",x-6.48,63,x-3.96,75)
        # Identical hinge geometry to gates.cpp pair(). Allow room above the
        # raised tips for both the canopy and the lane signs.
        slab("concrete",x+3.4,d-3.1,x+4.41,d+3.1,0,.22)
        for s in (-1,1):
            u = x+s*3.85
            slab("yellow",u-.22,d-.22,u+.22,d+.22,0,floor+1.1,True)
            slab("black",u-.24,d-.24,u+.24,d+.24,floor+1.1,floor+1.14)
            cyl("steel",(u,-d,floor+.95),(x+s*3.55,-d,floor+.95),.065)
            for v in (d-2.44,d+2.44):
                slab("steel",u-.13,v-.13,u+.13,v+.13,0,4.74,True)
                for h in (.33,.81,1.29):
                    slab("yellow",u-.14,v-.14,u+.14,v+.14,h,h+.23,show=110)
            slab("lamp",x+s*1.82-.1,d-2,x+s*1.82+.1,d+2,4.59,4.67,bottom=True)
        slab("roof",x-8.15,d-3,x+4.81,d+3,4.65,5.02,True,bottom=True)
        slab("turquoise",x-8.2,d-3.04,x+4.86,d+3.04,4.94,5.14)
        banner((x,-d-3.06,4.61),X,"PADDOCK  /  "+num,8.56,.98)
        banner((x,-d+3.06,4.61),-X,"PARKING  /  "+num,8.56,.98)
        LIGHTS.append((x,-d,4.38))
        stripe(x,d-8,x,d+8,"yellow",.16)
        for s,yaw in ((1,north),(-1,south)):
            stripe(x+.11*s,d+s*1.7,x+3.34*s,d+s*1.7,"white",.31)
            paint.append(f'text {x+1.72*s:g} {floor} {d+s*3} {yaw} 0.91 white "STOP"')
            arrow(x+1.7*s,d+s*6,yaw)

    def section(x,label,colour):
        zone("park"+label)
        # Each bank has two groups of eight 2.9 x 5.5 m spaces. Keep
        # the narrow strip between them clear for walking and the lights.
        slab("concrete",x-24,68.4,x+24,69.6,0,.19)
        slab("concrete",x-24,47.26,x+24,49.57,0,.17)
        for u in (x-23.63,x+23.63):
            bollard(u,69)
        for u in (x-11.9,x+11.9):
            lamp(u,69)
        for s in (-1,1):
            u = x+s*23.58
            slab("steel",u-.07,68.93,u+.07,69.07,0,3.83,True)
            for facing in (-1,1):
                banner((u+facing*.08,-69,2.38),Y*facing,label,1.35,1.5,colour,"white")
        for a,b in ((49.6,55.1),(62.9,68.4),(69.6,75.1)):
            front = a==49.6
            rev = a==62.9
            yaw = south if rev else north
            stop = b-.72 if rev else a+.72
            nose = b if rev else a
            for s in (-1,1):
                start = x+.8*s
                stripe(start,nose,x+s*24,nose)
                for k in range(9):
                    u = start+s*2.9*k
                    stripe(u,a,u,b)
                    if k==8:
                        break
                    q = u+s*1.45
                    bays.append(f"bay {q:.2f} {floor} {(a+b)*.5:.2f} {yaw} {1. if front else (.45 if rev else 0.)}\n")
                    slab("dark",q-.86,stop-.092,q+.86,stop+.092,floor,.187,show=95)
                    for dx in (-.58,.58):
                        slab("yellow",q+dx-.086,stop-.095,q+dx+.086,stop+.095,.123,.193,show=56)
                    if front and k==0:
                        area("fill blue",q-1.32,a+.08,q+1.32,b-.08)
                        paint.append(f"symbol {q:g} {floor} 53.35 0 1.94 wheelchair white order 2")
                    elif front and k==7 and label in ("B","C"):
                        area("fill green",q-1.32,a+.08,q+1.32,b-.08)
                        paint.append(f"symbol {q:g} {floor} 53.35 0 1.94 ev white order 2")
                        slab("navy",q-.23,49,q+.23,49.46,.16,1.6,True)
                        slab("mint",q-.17,49.46,q+.17,49.48,1.06,1.42)
                        for t in (q-.19,q+.19):
                            beam("black",(t,-49.49,1),(t,-49.54,.46),.046,show=60)
            area("hatch 0.12 0.83 45 yellow",x-.69,a+.1,x+.69,b-.1)
        for v in (59,79):
            stripe(x-24,v,x+24,v,"white dash 2.1 3",.105)
            for off in (-15,15):
                arrow(x+off,v-1.91,left)
                arrow(x+off,v+1.91,right)
            paint.append(f"text {x} {floor} {v-1.91:g} {left} 1.32 white \"{label}{1 if v==59 else 2}\"")
            paint.append(f"text {x} {floor} {v+1.91:g} {right} 1.32 white \"{label}{1 if v==59 else 2}\"")

    for x,num in ((west,"01"),(east,"02")):
        checkpoint(x,num)
    zone("perimeter")
    for a,b in ((-165,west-10.2),(west+4.1,-108),(-108,36),(36,east-10.2),(east+4.1,178)):
        barrier(a,b)
    # Close the ends of the pit divider and enclose the public loop.
    # Leave only the mouth of northbank/access open along the east side.
    for x in (-164.77,177.77):
        for a,b in ([(29,84)] if x<0 else [(29,47),(71,84)]):
            slab("concrete",x-.23,a,x+.23,b,-.22,.84,True)
            slab("navy",x-.25,a,x+.25,b,.72,.92)
    for x in range(-164,178,9):
        b = min(177.6,x+8.94)
        slab("concrete",x,83.37,b,83.88,-.14,.77,True)
        slab("steel",x,83.35,b,83.9,.65,.79)
        slab("yellow",x+.27,83.32,x+.64,83.36,.42,.64,show=125)
    stripe(-164,82.92,177,82.92,"yellow")
    stripe(-164,55.1,-155.5,55.1,"yellow")
    for x,label,colour in ((-96,"A","navy"),(-27,"B","turquoise"),(42,"C","red"),(125,"D","navy")):
        section(x,label,colour)
    # Keep both the road's flared end and the turning sweep free of posts.
    zone("arrival")
    for u in (153.5,163.5):
        slab("steel",u-.105,46.84,u+.105,47.19,.7,4.4,True)
    banner((158.5,-47.33,2.92),X,"NORTHBANK",11.4,1.54)
    banner((158.5,-47.33,1.61),X,"PARKING   /   A B C D",11.4,1.31,"turquoise","black")
    # Approach to the public forecourt. The access road bends across
    # the north-east corner. Leave room for cars to swing into either aisle.
    area("hatch 0.14 1.15 45 yellow",149.8,65,152.1,73)
    stripe(159.5,64,159.5,74,"yellow",.16)
    arrow(159,55.8,left)
    arrow(159,80.8,right,"left")
    arrow(155,69,south)
    arrow(164,69,north)
    for x in (-61.5,7.5):
        arrow(x-1.9,68,south)
        arrow(x+1.9,70,north)
    for x in (-96,-36,24):
        banner((x,-46.11,1.44),X,"NORTHBANK    /    MOTOR PARK",17.1,1.93)
    (DEST/"parking.paint").write_text("\n".join(paint)+"\n",encoding="ascii")
    return bays

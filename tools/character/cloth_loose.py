# cloth_loose.py     (2027-01-02; docs/systems/characters.md "Folds where cloth is pushed together")
#
# HOW LOOSE EACH GARMENT SITS, for the folds shaders/people.glsl draws in it (people_folds): leggings and a sports shirt have next to none, a shirt has
# them, linen trousers most. The middle distance to what is under it, from assets/people_mh/cloth.room (cloth_room.py), of the top above the waist and of
# the trousers or the skirt below it; 0 at 1 mm, 1 at 6. Writes assets/people_mh/cloth.loose: a line a body, "<name> <top> <bottom>"; -1: nothing worn there.
#   <python with numpy> tools/character/cloth_loose.py
import os, struct
import numpy as np
import loose_tops as L

def main():
    d = open(os.path.join(L.DIR, "cloth.room"), "rb").read(); n, = struct.unpack_from("<I", d, 4); lines = []
    for i in range(n):
        at = 8 + i * 48; name = d[at:at + 40].split(b"\0")[0].decode(); nv, where = struct.unpack_from("<II", d, at + 40)
        path = os.path.join(L.DIR, f"mh_{name}_lod0.qchar")
        if not os.path.exists(path): continue
        room = np.frombuffer(d, np.uint8, nv * 2, where).reshape(-1, 2)[:, 0]; v = L.read(path)[1]
        region = np.floor(v["uv"][:, 0] / 4).astype(int); y = v["p"][:, 1]; out = []
        for own, there in ((18, y > 1.0), (19, y < 0.95)):
            k = np.isin(region, (own, 26, 28)) & there & (room < 254)
            mm = float(np.median(room[k] & 127)) * 0.25 if k.sum() >= 20 else None
            out.append(-1.0 if mm is None else min(max((mm - 1.0) / 5.0, 0.0), 1.0))
        lines.append("%s %.2f %.2f\n" % (name, *out))
    open(os.path.join(L.DIR, "cloth.loose"), "w", newline="\n").writelines(sorted(lines)); print("[clothes] how loose: %d bodies" % len(lines))

main()

"""New skin tiles into the cast's skin atlas, and nothing else (2026-12-25; docs/systems/characters.md "Roots at the hairline").

    python tools/character/skin_patch.py <new tiles dir> <old tiles dir> [<people dir>] [--write]

An identity's tile goes in only where the atlas still holds the old tile, texel for texel: work done on the atlas itself after
the cook is never overwritten (it is said instead). The wardrobe is not opened: another work may be packing it."""
import os, sys
import numpy as np
from PIL import Image
Image.MAX_IMAGE_PIXELS = None
W, H, COLS = 2048, 1024, 4
args = [a for a in sys.argv[1:] if not a.startswith("--")]
new, old = args[:2]
people = args[2] if len(args) > 2 else "assets/people_mh"
who = {}
for l in open(os.path.join(people, "cast.txt")):
    f = l.split()
    if f and f[0] == "mh":
        who.setdefault(int(f[3]), f[2])          # (somebody off duty shares the tile of the first of the name)
names = [l.split()[1:4] for l in open(os.path.join(people, "cast.txt")) if l.startswith("mh ")]
for kind in "cn":
    path = os.path.join(people, f"mh_skin_{kind}.png")
    im = Image.open(path)
    a = np.array(im)
    done = 0
    for _, w, t in names:
        fn, fo = (os.path.join(d, f"skin_{w}_{kind}.npy") for d in (new, old))
        if not (os.path.exists(fn) and os.path.exists(fo)):
            continue
        x, y = int(t) % COLS * W, int(t) // COLS * H
        n, o, now = np.load(fn)[..., :a.shape[2]], np.load(fo)[..., :a.shape[2]], a[y:y + H, x:x + W]
        ch = (n != o).any(axis=2)
        other = ch & (now != o).any(axis=2) & (now != n).any(axis=2)
        put = ch & ~other
        now[put] = n[put]
        done += 1
        print(f"{kind} {w}: tile {t}, {int(put.sum())} texels new" + (f", {int(other.sum())} left: the atlas has other work there" if other.any() else ""))
    if "--write" in sys.argv:
        Image.fromarray(a).save(path)
    print(f"{path}: {done} tiles" + ("" if "--write" in sys.argv else " (not written)"))

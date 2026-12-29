# Joins formation files made apart (make_formations.py --only a,b --out part1.rockf ...) into one, in the order given:
#   python merge_formations.py OUT.rockf part1.rockf part2.rockf ...
# The bakes (<name>_bake.bin beside each) are joined the same way; the breaker pattern, the last two layers of every bake,
# is taken once. The layout of both files: make_formations.py, "FILE" and "BAKE FILE".
import os
import struct
import sys

out, parts = sys.argv[1], sys.argv[2:]
bake_of = lambda p: os.path.splitext(p)[0] + "_bake.bin"
n = 0; body = b""
for p in parts:
    b = open(p, "rb").read()
    assert b[:4] == b"RKF2", p
    n += struct.unpack_from("<I", b, 4)[0]; body += b[8:]
ranges = []; layers = []; tail = b""; head = None
for p in parts:
    b = open(bake_of(p), "rb").read()
    assert b[:4] == b"RKB1", p
    size, count, mips, pieces = struct.unpack_from("<4I", b, 4)
    assert head in (None, (size, mips)), "bakes of different sizes"
    head = (size, mips)
    at = 20 + 4 * pieces
    one = sum((max(size >> m, 4) // 4) ** 2 * 16 for m in range(mips))
    assert len(b) == at + one * count and count == 3 * pieces + 2, p
    ranges += struct.unpack_from("<%df" % pieces, b, 20)
    layers.append(b[at:at + one * 3 * pieces]); tail = b[at + one * 3 * pieces:]
open(out, "wb").write(b"RKF2" + struct.pack("<I", n) + body)
open(bake_of(out), "wb").write(b"RKB1" + struct.pack("<4I", head[0], 3 * n + 2, head[1], n) + struct.pack("<%df" % n, *ranges) + b"".join(layers) + tail)
print("%s: %d pieces, %.1f + %.1f MB" % (out, n, os.path.getsize(out) / 1e6, os.path.getsize(bake_of(out)) / 1e6))

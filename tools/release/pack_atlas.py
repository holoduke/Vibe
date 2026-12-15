"""Lossless release-only filter for the character cooker's unfiltered RGBA PNGs.
Run with Blender's bundled Python (NumPy). Leave other PNG layouts untouched.
"""
import struct
import sys
import zlib
from pathlib import Path

import numpy as np


def pack(src, dest):
    data = src.read_bytes()
    w, h = struct.unpack_from(">II", data, 16)
    if data[24:29] != bytes([8, 6, 0, 0, 0]) or data[37:41] != b"IDAT":
        return
    end = 41 + struct.unpack_from(">I", data, 33)[0]
    if data[end + 8:end + 12] != b"IEND" or end + 16 != len(data):
        return
    if zlib.crc32(data[37:end]) != struct.unpack_from(">I", data, end)[0]:
        raise ValueError(f"{src}: corrupt PNG")
    rows = np.frombuffer(zlib.decompress(data[41:end]), np.uint8).reshape(h, 1 + 4*w)
    if rows[:, 0].any():
        return
    # Choose None, Sub or Up per row by signed residual magnitude.
    enc = zlib.compressobj(6)
    parts = []
    for i in range(0, h, 64):
        block = rows[i:i+64]
        options = np.stack([block, block, block])
        options[1, :, 5:] -= block[:, 1:-4]
        j = max(i, 1)
        options[2, j-i:, 1:] -= rows[j-1:i+len(block)-1, 1:]
        costs = np.abs(options.view(np.int8).astype(np.int16)).sum(axis=2)
        options[:, :, 0] = np.arange(3)[:, None]
        parts.append(enc.compress(options[costs.argmin(axis=0), np.arange(len(block))]))
    payload = b"".join(parts + [enc.flush()])
    if len(payload) >= end - 41:
        return
    # Independently reverse all predictors and compare every channel.
    check = np.frombuffer(zlib.decompress(payload), np.uint8).reshape(rows.shape).copy()
    for i, row in enumerate(check):
        if row[0] == 1:
            pix = row[1:].reshape(-1, 4)
            np.cumsum(pix, axis=0, dtype=np.uint8, out=pix)
        elif row[0] == 2 and i:
            row[1:] += check[i-1, 1:]
    if not np.array_equal(check[:, 1:], rows[:, 1:]):
        raise ValueError(f"{src}: pixel mismatch")
    crc = zlib.crc32(payload, zlib.crc32(b"IDAT"))
    out = data[:33] + struct.pack(">I", len(payload)) + b"IDAT" + payload + struct.pack(">I", crc) + data[end+4:]
    tmp = dest.with_suffix(".png.tmp")
    tmp.write_bytes(out)
    tmp.replace(dest)
    print(src.name, len(data), "->", len(out), flush=True)


if __name__ == "__main__":
    for atlas in Path(sys.argv[1]).glob("mh_*.png"):
        pack(atlas, Path(sys.argv[2]) / atlas.name)

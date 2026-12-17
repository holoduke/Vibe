"""Index the staged cast by name. Each rig prefix is readable without its vertices."""
from pathlib import Path
import struct
import sys
import zlib


def pack(directory):
    files = sorted(p for p in directory.glob("*.qchar.vpk") if p.name.startswith(("mh_", "people_")))
    if not files:
        return
    if len(files) > 8192:
        raise ValueError(f"Too many character meshes in {directory}")
    target = directory / "cast.vsi"
    tmp = target.with_suffix(".vsi.tmp")
    if target.exists() or directory.is_symlink() or any(p.is_symlink() for p in files):
        raise ValueError(f"Expected a fresh stage in {directory}")
    with tmp.open("xb+") as f:
        try:
            write_archive(f, files)
        except BaseException:
            f.close()
            tmp.unlink(missing_ok=True)
            raise
    tmp.replace(target)
    for path in files:
        path.unlink()
    print(f"{target}: {len(files)} independent character meshes")


def write_archive(f, files):
    rows = bytearray()
    f.write(bytes(20))
    for path in files:
        raw = path.read_bytes()
        if (not 48 <= len(raw) <= 128 << 20 or raw[:4] != b"VPK1" or
                raw[16] != 0 or raw[32:36] != b"QCH1"):
            raise ValueError(f"Expected a packed rig in {path}")
        bones, vertices, indices = struct.unpack_from("<III", raw, 36)
        length = 16 + 60 * bones
        original, segments = struct.unpack_from("<QI", raw, 4)
        count, _, stored = struct.unpack_from("<III", raw, 20)
        name = path.stem.encode("ascii")
        if (not 0 < bones <= 255 or not 0 < vertices <= 2000000 or
                not 3 <= indices <= 12000000 or indices % 3 or
                length != count or length != stored or 32 + length > len(raw) or
                segments < 3 or length + 40 * vertices + 4 * indices > original or
                original > 128 << 20 or len(name) > 255):
            raise ValueError(f"Malformed skeleton in {path}")
        data = zlib.compress(raw, 4)
        if zlib.decompress(data) != raw:
            raise ValueError(f"Compression failed for {path}")
        rows += struct.pack("<HHQIII", len(name), length, f.tell(), len(data), len(raw), zlib.crc32(raw))
        rows += name + raw[32:32 + length]
        f.write(data)
    if len(rows) > 32 << 20:
        raise ValueError(f"Character index exceeds runtime limit in {files[0].parent}")
    offset = f.tell()
    f.write(rows)
    f.seek(0)
    f.write(struct.pack("<4sIQI", b"VSI1", len(files), offset, zlib.crc32(rows)))
    f.seek(offset)
    if f.read() != rows:
        raise OSError("Cast index verification failed")
    position = 0
    for path in files:
        name, header, start, size, _, _ = struct.unpack_from("<HHQIII", rows, position)
        f.seek(start)
        if zlib.decompress(f.read(size)) != path.read_bytes():
            raise OSError(f"Cast verification failed for {path}")
        position += 24 + name + header


if __name__ == "__main__":
    for folder in ("people_mh", "character"):
        pack(Path(sys.argv[1]) / "assets" / folder)

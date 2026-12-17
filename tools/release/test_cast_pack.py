"""Offline checks for the staged NPC mesh archives."""
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

import cast_pack


def rig(seed):
    header = struct.pack("<4sIII", b"QCH1", 1, 3, 3) + bytes([seed]) * 60
    raw = struct.pack("<4sQI", b"VPK1", len(header) + 132, 3)
    for segment in (header, bytes(120), struct.pack("<III", 0, 1, 2)):
        raw += struct.pack("<IIII", 0, len(segment), 0, len(segment)) + segment
    return raw


class CastPackTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.directory = Path(tmp.name)

    def test_seek_without_reading_other_meshes(self):
        files = {"people_body_tee.qchar": rig(3), "mh_one_head_lod1.qchar": rig(9)}
        for name, contents in files.items():
            (self.directory / (name + ".vpk")).write_bytes(contents)
        soldier = self.directory / "soldier_fp.qchar.vpk"
        soldier.write_bytes(rig(7))
        cast_pack.pack(self.directory)
        self.assertEqual(soldier.read_bytes(), rig(7))
        archive = (self.directory / "cast.vsi").read_bytes()
        magic, count, position, check = struct.unpack_from("<4sIQI", archive)
        self.assertEqual((magic, count), (b"VSI1", 2))
        self.assertEqual(zlib.crc32(archive[position:]), check)
        for expected in sorted(files):
            n, size, offset, length, original, crc = struct.unpack_from("<HHQIII", archive, position)
            position += 24
            self.assertEqual(expected, archive[position:position + n].decode("ascii"))
            position += n
            self.assertEqual(archive[position:position + size], files[expected][32:108])
            position += size
            data = zlib.decompress(archive[offset:offset + length])
            self.assertEqual(data, files[expected])
            self.assertEqual((len(data), zlib.crc32(data)), (original, crc))
            self.assertFalse((self.directory / (expected + ".vpk")).exists())
        self.assertEqual(position, len(archive))

    def test_invalid_rig_never_removes_inputs(self):
        good = self.directory / "mh_a.qchar.vpk"
        bad = self.directory / "mh_z.qchar.vpk"
        good.write_bytes(rig(1))
        bad.write_bytes(rig(2)[:48])
        with self.assertRaises(ValueError):
            cast_pack.pack(self.directory)
        self.assertTrue(good.exists() and bad.exists())
        self.assertFalse((self.directory / "cast.vsi").exists())
        self.assertFalse((self.directory / "cast.vsi.tmp").exists())

    def test_does_not_replace_an_existing_archive(self):
        existing = self.directory / "cast.vsi"
        existing.write_bytes(b"old")
        source = self.directory / "mh_a.qchar.vpk"
        source.write_bytes(rig(3))
        with self.assertRaises(ValueError):
            cast_pack.pack(self.directory)
        self.assertEqual(existing.read_bytes(), b"old")
        self.assertTrue(source.exists())

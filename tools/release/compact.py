"""Lossless final pass over a freshly staged Vibe directory only."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import wave
import zlib


def sound(path, raw):
    # Only ordinary PCM used by miniaudio. Engine impulse responses need RIFF.
    if b"smpl" in raw or b"cue " in raw or not shutil.which("ffmpeg"):
        return raw
    with wave.open(io.BytesIO(raw)) as wav:
        if wav.getsampwidth() != 2 or wav.getnchannels() > 2:
            return raw
        samples = wav.readframes(wav.getnframes())
        rate, channels = wav.getframerate(), wav.getnchannels()
    cmd = ["ffmpeg", "-nostdin", "-v", "error", "-i"]
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp)/"clip.flac"
        subprocess.run(cmd + [str(path), "-map_metadata", "-1", str(target)], check=True)
        flac = target.read_bytes()
    if len(flac) >= len(raw):
        return raw
    # STREAMINFO sample rate, channel count and sample width.
    info = int.from_bytes(flac[18:26], "big")
    if (info & ((1 << 36)-1))*channels*2 != len(samples):
        raise ValueError(f"Incorrect FLAC frame count in {path}")
    decoded = subprocess.check_output(cmd + ["pipe:0", "-f", "s16le", "pipe:1"], input=flac)
    if (info >> 44, ((info >> 41) & 7) + 1, ((info >> 36) & 31) + 1, decoded) != (rate, channels, 16, samples):
        raise ValueError(f"PCM mismatch in {path}")
    return flac


def tiles(raw):
    # Independent 256 KiB pages per mip. No cross-mip dependencies.
    magic, w, h, levels, fmt = struct.unpack_from("<4s4I", raw)
    if magic != b"VTX1" or fmt not in (1, 2, 3, 4, 5):
        return raw
    table, data = bytearray(), bytearray()
    at = 48
    for level in range(levels):
        x, y = max(w >> level, 1), max(h >> level, 1)
        size = x*y*4 if fmt == 2 else ((x+3)//4)*((y+3)//4)*(8 if fmt in (3, 4) else 16)
        end = at + size
        while at < end:
            n = min(262144, end-at)
            tile = raw[at:at+n]
            packed = zlib.compress(tile, 4)
            if len(tile) != n or zlib.decompress(packed) != tile:
                raise ValueError("Invalid texture tile")
            if len(packed) >= n:
                packed = tile
            table.extend(struct.pack("<II", len(packed), zlib.crc32(tile)))
            data.extend(packed)
            at += n
    if at != len(raw):
        raise ValueError("Invalid texture length")
    return b"VTX2" + raw[4:48] + table + data


def compact(root, verifier):
    root = root.resolve()
    assets = root / "assets"
    if root.name != "Vibe" or not (root/"build/vibe.exe").is_file() or (root/".git").exists() or assets.is_symlink():
        raise ValueError("Expected a staged Vibe install")
    if (root.parent/"asset-sizes.json").exists():
        raise ValueError("This stage has already been processed")
    seen, report = {}, []
    for path in sorted(root.rglob("*")):
        if "cache" in path.relative_to(root).parts or not path.is_file() or path.is_symlink() or root not in path.resolve().parents:
            continue
        rel = path.relative_to(root)
        group = rel.parts[:2]
        data = rel.parts[0] in ("assets", "levels")      # (the game's own files, and the city's: levels/city)
        size = path.stat().st_size
        action = "original"
        row = dict(file=rel.as_posix(), original=size, installed=size, method=action)
        report.append(row)
        if size < 512 or "places" in rel.parts:
            continue
        if path.suffix == ".spv" and group == ("build", "shaders"):
            raw = path.read_bytes()
            result = raw
            if shutil.which("spirv-opt") and shutil.which("spirv-val"):
                stripped = subprocess.check_output(["spirv-opt", "--strip-debug", str(path), "-o", "-"])
                if len(stripped) < size:
                    subprocess.run(["spirv-val", "--target-env", "vulkan1.3", "-"], input=stripped, check=True)
                    result, action = stripped, "strip-debug"
            key = path.parent, path.suffix, hashlib.sha256(result).digest()
            if key in seen:
                other, crc = seen[key]
                result = b"VRF1" + struct.pack("<I", crc) + other.encode("ascii")
                action = "shared"
            elif re.fullmatch(r"[a-zA-Z0-9_-][a-zA-Z0-9_.-]{0,254}", path.name):
                seen[key] = path.name, zlib.crc32(result)
        elif path.suffix == ".wav" and (group in (("assets","sounds"), ("assets","music")) or rel.parts[:3] == ("levels","city","story")):
            raw = path.read_bytes()
            result, action = sound(path, raw), "flac"
        elif path.suffix == ".vtex" and data:
            raw = path.read_bytes()
            result, action = tiles(raw), "paged"
        elif data and (path.suffix in (".qfm", ".vpk", ".pmesh") or
                path.name.endswith(("_bake.bin", "scans_photo.bin", "stones_photo.bin")) or rel.as_posix() == "assets/character/soldier.qanim"):
            raw = path.read_bytes()
            if len(raw) > 512 << 20:
                continue
            # Multipart lead files expose their part count via a direct 8-byte footer read.
            if path.suffix == ".pmesh" and raw[-8:-4] == b"PRT1":
                continue
            if raw[:4] in (b"VZ01", b"VRF1"):
                raise ValueError(f"Already packed {path}")
            key = path.parent, path.suffix, hashlib.sha256(raw).digest()
            if key in seen:
                other, crc = seen[key]
                result = b"VRF1" + struct.pack("<I", crc) + other.encode("ascii")
                action = "shared"
            else:
                result = b"VZ01" + struct.pack("<I", len(raw)) + zlib.compress(raw, 4)
                if zlib.decompress(result[8:]) != raw:
                    raise ValueError(f"Round trip failed for {path}")
                action = "deflate"
                if path.suffix == ".pmesh" and result[-8:-4] == b"PRT1":
                    continue
                if re.fullmatch(r"[a-zA-Z0-9_-][a-zA-Z0-9_.-]{0,254}", path.name):
                    seen[key] = path.name, zlib.crc32(result if len(result) < size else raw)
        else:
            continue
        if len(result) < size:
            tmp = path.with_name(path.name + ".compact-tmp")
            with tmp.open("xb") as f:
                f.write(result)
            if action in ("paged", "deflate", "shared") and path.suffix != ".spv":
                subprocess.run([str(verifier), "--verify-compact", str(path), str(tmp)], check=True)
            tmp.replace(path)
            row.update(installed=len(result), method=action)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("--verifier", required=True, type=Path)
    args = parser.parse_args()
    stage = args.stage
    rows = compact(stage, args.verifier.resolve(strict=True))
    (stage.parent/"asset-sizes.json").write_text(json.dumps(rows, indent=2), encoding="utf-8")
    for method in sorted({r["method"] for r in rows}):
        matches = [r for r in rows if r["method"] == method]
        saved = sum(r["original"] - r["installed"] for r in matches)
        print(f"{method}   {len(matches)} files   {saved/2**20:.2f} MiB saved")

"""Validate game SPIR-V and compare module sizes and binding slots against a baseline."""
import argparse
from pathlib import Path
import struct
import subprocess


def modules(folder):
    # Use the build manifest so stale binaries cannot mask missing variants.
    entries = (folder / 'hot_manifest.txt').read_text(encoding='utf-8').splitlines()
    paths = {line.split('\t', 1)[0]: folder / (line.split('\t', 1)[0] + '.spv')
             for line in entries if line}
    if not paths:
        raise ValueError(f'No shaders listed in {folder}')
    return paths


def slots(path):
    # OpDecorate target IDs change when optimized. Compare logical slots,
    # including descriptor sets, stage I/O locations and specialization IDs.
    data = path.read_bytes()
    words = struct.unpack(f'<{len(data)//4}I', data)
    if len(words) < 5 or words[0] != 0x07230203:
        raise ValueError(f'Invalid SPIR-V header in {path}')
    decorations = {}
    i = 5
    while i < len(words):
        length, opcode = words[i] >> 16, words[i] & 65535
        if not length or i + length > len(words):
            raise ValueError(f'Invalid SPIR-V instruction in {path}')
        if opcode == 71 and length == 4 and words[i+2] in (1, 30, 32, 33, 34):
            decorations.setdefault(words[i+1], []).append(words[i+2:i+4])
        i += length
    return sorted(sorted(d) for d in decorations.values())


def check_terrain_slots(shaders):
    if 'terrain_reduced.frag' not in shaders:
        return  # Allow older manifests as baselines.
    for name in ('terrain_reduced.frag', 'terrain_raymarch.frag',
                 'terrain_raymarch_summer.frag', 'terrain_vrs.frag'):
        bindings = {entry[1] for group in slots(shaders[name]) if (34, 0) in group
                    for entry in group if entry[0] == 33}
        reads_grid = name in ('terrain_raymarch.frag', 'terrain_raymarch_summer.frag')
        # A writer sampling either of its colour attachments is a feedback loop.
        if 64 not in bindings or bindings & {9, 10} != ({9, 10} if reads_grid else set()):
            raise ValueError(f'Unexpected terrain hit or grid bindings in {name}: {sorted(bindings)}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='Build output shaders directory')
    parser.add_argument('--baseline', type=Path, help='Previous build shaders directory')
    parser.add_argument('--validator', default='spirv-val')
    args = parser.parse_args()
    current = modules(args.folder)
    check_terrain_slots(current)
    baseline = modules(args.baseline) if args.baseline else {}
    if baseline and current.keys() != baseline.keys():
        parser.error(f'Variant names changed: {sorted(current.keys() ^ baseline.keys())}')
    total = previous = 0
    for name, path in sorted(current.items()):
        subprocess.run([args.validator, '--target-env', 'vulkan1.3', path], check=True)
        size = path.stat().st_size
        total += size
        if baseline:
            old = baseline[name]
            previous += old.stat().st_size
            if old.read_bytes() == path.read_bytes():
                continue
            if slots(old) != slots(path):
                parser.error(f'Binding or location change in {name}')
            print(f'{name:38} {size:10,d} bytes  {size/old.stat().st_size-1:+7.2%}')
    print(f'{len(current)} validated modules, {total:,} bytes')
    if baseline:
        print(f'Baseline {previous:,} bytes, change {total-previous:+,} ({total/previous-1:+.2%})')


if __name__ == '__main__':
    main()

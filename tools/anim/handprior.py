#!/usr/bin/env python3
"""Bake finger motion from the actual cooked takes. Requires a separate HandPrior checkout."""
import argparse
from fnmatch import fnmatchcase
import hashlib
import io
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time
import types

import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation as Rot

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / 'assets/character/soldier.qanim'
# Only gestures and free locomotion. Hand placements for props and explicit actions stay authored.
PACKS = ('soldier', 'live_motion', 'seat_motion', 'walk_motion')
DEFAULT = ('st_wave*', 'st_laugh*', 'st_shrug*', 'st_happy', 'st_still', 'stand_idle', 'bar_talk',
           'table_talk', 'walk_relaxed', 'walk_brisk', 'stroll', 'kimodo_live_*', 'kimodo_seat_*',
           'kimodo_walk_easy', 'kimodo_walk_light', 'kimodo_walk_brisk',
           'loco_run_normal_*', 'loco_walk_normal_*')
# The NPC controller wraps these clocks itself. The cooked takes aren't marked looped.
CYCLIC = ('kimodo_walk_*', 'kimodo_live_wait_?', 'kimodo_live_talk_?', 'kimodo_live_listen_?',
          'kimodo_seat_*', 'walk_relaxed', 'walk_brisk', 'stroll', 'stand_idle', 'st_still',
          'bar_talk', 'table_talk')


def model(path, threads):
    # The upstream loader uses pickle and TorchScript. Check the code AND data before importing.
    # AIGAnimation/HandPrior afa946a20f8a375bbc37692cf3085f0007aa9c6b
    addon = path.resolve() / 'blender_addon'
    files = ['generator.py', 'utils/__init__.py', 'utils/bvh_helper.py', 'utils/nn_transforms.py',
             'data/model_meta.json', 'data/model_torchscript.pt', 'data/persona_T_normalization_stats_150.pkl']
    files += ['data/persona_T' + suffix + '.bvh' for suffix in ('', '_body', '_lh', '_rh')]
    digest = hashlib.sha256(b''.join(hashlib.sha256((addon / f).read_bytes()).digest() for f in files))
    if digest.hexdigest() != '7fa9bb28f27d7f3dd0f1a05c182d2a711caff9367e975f74b5287d4ce22d9ba2':
        raise ValueError('Unrecognized HandPrior checkout. See docs/animation/hands.md for the pinned revision.')
    import torch
    torch.set_num_threads(threads)
    # The generator imports bpy but needs none of its API. Do not initialize the Blender UI.
    sys.modules.setdefault('bpy', types.ModuleType('bpy'))
    package = types.ModuleType('_vibe_handprior')
    package.__path__ = [str(addon)]
    sys.modules[package.__name__] = package
    from _vibe_handprior.generator import HandMotionGenerator
    g = HandMotionGenerator()
    g.initialize('cpu')
    return g


def clips(source, pack, names):
    text = subprocess.check_output([source, pack, 'body', *names], text=True)
    stream = io.StringIO(text)
    rig = int(stream.readline())
    rest = {}
    for _ in range(22):
        name, *xyz = stream.readline().split()
        rest[name] = np.asarray(xyz, dtype=float)
    for expected in names:
        name, duration, loop, n, take = stream.readline().split()
        if expected != name or not 2 <= int(n) <= 18001:
            raise ValueError(f'Bad take header for {expected}')
        body = np.loadtxt(stream, max_rows=int(n)).reshape(int(n), len(rest), 7)
        if not np.isfinite(body).all():
            raise ValueError(f'Non-finite pose in {expected}')
        yield rig, rest, name, float(duration), loop == '1', int(take), body


def retarget(template, rest, frames):
    """From Vibe model space (metres, forward -Z, bent arms) to Persona (cm, +Z, T-pose)."""
    axes = np.array([-1., 1., -1.])
    # Input rotations are world deltas from the game's bind pose. First rotate the rest
    # limbs into that bind pose. Copying their rotations alone would lift both elbows.
    basis = Rot.from_euler('y', np.pi)
    world = {name: basis * Rot.from_quat(frames[:, i, 3:]) * basis.inv()
             for i, name in enumerate(rest)}
    for side in ('Left', 'Right'):
        for chain in (('Shoulder', 'Arm', 'ForeArm', 'Hand'), ('UpLeg', 'Leg', 'Foot', 'ToeBase')):
            for first, last in zip(chain, chain[1:]):
                joint, child = side + first, side + last
                aim = axes * (rest[child] - rest[joint])
                ref = template.offsets[template.names.index(child)]
                swing, _ = Rot.align_vectors(aim, ref)
                world[joint] = world[joint] * swing
        world[side + 'Hand'] = world[side + 'ForeArm']  # HandPrior predicts its own wrist
        world[side + 'ToeBase'] = world[side + 'Foot']
    # Share local turns across Persona's extra spine and neck bones, keeping the chest and head.
    for a, b, extra in [('Spine1', 'Spine2', 'Spine3'), ('Spine3', 'Neck', 'Neck1')]:
        parent = world[a]
        world[extra] = world[b]
        world[b] = parent * Rot.from_rotvec(.5 * (parent.inv() * world[b]).as_rotvec())
    local = []
    for name, parent in zip(template.names, template.parents):
        q = world[name] if parent < 0 else world[template.names[parent]].inv() * world[name]
        local.append(q.as_quat()[:, [3, 0, 1, 2]])
    q = np.stack(local, axis=1)
    # Keep neighbouring frames in the same quaternion hemisphere, even on a full turn.
    flip = np.sum(q[1:] * q[:-1], axis=2) < 0
    q[1:] *= np.cumprod(np.where(flip, -1, 1), axis=0)[:, :, None]
    q *= np.where(q[0, :, :1] < 0, -1, 1)
    pos = np.broadcast_to(template.offsets, (len(frames), len(template.names), 3)).copy()
    pos[:, 0] = frames[:, list(rest).index('Hips'), :3] * axes * (template.offsets[0, 1] / rest['Hips'][1])
    return q, pos


def fingers(hand, template, left):
    """Keep local finger articulation. Project onto HandPose's anatomical axes, never the wrist."""
    if not np.isfinite(hand).all() or np.linalg.norm(hand, axis=2).min() < 1.e-5:
        raise ValueError('Invalid generated joint')
    v = Rot.from_quat(hand.reshape(-1, 4)[:, [1, 2, 3, 0]]).as_rotvec().reshape(*hand.shape[:2], 3)
    sign = 1 if left else -1
    prefix = 'LeftHand' if left else 'RightHand'

    def finger(name):
        return v[:, [template.names.index(prefix + name + str(i)) for i in range(1, 4)]]

    four = np.stack([finger(name) for name in ('Index', 'Middle', 'Ring', 'Pinky')], axis=1)
    # Each straight Persona ray maps to a finger already flexed in the Vibe bind pose.
    # Its base-to-tip vector projects 23-30 degrees into the palm. Distribute that rest
    # flexion across the first two joints, keeping the distal joint free for gestures.
    curl = -sign * four[:, :, :, 2]
    curl[:, :, 0] -= [.31, .31, .31, .38]
    curl[:, :, 1] -= .10
    curl = np.clip(curl, -.08, [1.12, 1.36, .86])
    spread = np.clip(sign * four[:, :, 0, 1] * [-1, -1, 1, 1], -.20, .14)
    thumb = finger('Thumb')
    opposition = .55 * thumb[:, 0, 0]
    base = -sign * (.45 * thumb[:, 0, 1] + .55 * thumb[:, 0, 2])
    tip = sign * (.6 * thumb[:, 1:, 1] - .8 * thumb[:, 1:, 2]).mean(axis=1)
    thumb = np.clip(np.stack([opposition, base, tip], axis=1), -.07, [.72, .52, .68])
    return np.concatenate([curl.reshape(len(v), 12), spread, thumb], axis=1)


def generate(g, rest, body, loop, seed):
    q, pos = retarget(g.body_template, rest, body)
    left, right = g.generate(q, pos, None, seed=seed)
    tracks = np.stack([fingers(left, g.lh_template, True), fingers(right, g.rh_template, False)], axis=1)
    if tracks.shape != (len(body), 2, 19):
        raise ValueError('Incomplete hand inference')
    # A hand hanging down should not clench a fist. Ease the limit out as the hand
    # rises above the hip. Preserve the differences between its three hinges.
    for i, side in enumerate(('Left', 'Right')):
        above = body[:, list(rest).index(side+'Hand'), 1] - body[:, list(rest).index('Hips'), 1]
        t = np.clip((above - .10) / .32, 0, 1)
        limit = (1.35 + 1.45 * t*t*(3 - 2*t))[:, None, None]
        curl = tracks[:, i, :12].reshape(-1, 4, 3)
        curl *= np.minimum(1, limit / np.maximum(curl.sum(axis=2, keepdims=True), .01))
    # The wrist stream is discarded. Limit isolated spikes and ease through the wrap.
    if loop:
        tracks[-1] = tracks[0] = .5 * (tracks[-1] + tracks[0])
        tracks[:-1] = gaussian_filter1d(tracks[:-1], 1.7, axis=0, mode='wrap')
        tracks[-1] = tracks[0]
    else:
        tracks = gaussian_filter1d(tracks, 1.6, axis=0, mode='nearest')
    return np.rint(48 + 128 * tracks).astype('u1')


def checksum(data):
    # FNV-1a, as in FingerTracks::take_id. Detect a damaged pose as well as a torn file.
    h = 14695981039346656037
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xffffffffffffffff
    return struct.pack('<Q', h)


def bake(args):
    packets = {}
    selected = []
    matches = set()
    for pack in args.packs:
        names = []
        for row in subprocess.check_output([args.source, pack, 'list'], text=True).splitlines():
            name = row.rsplit(' ', 3)[0]
            accepted = [p for p in (args.clips or DEFAULT) if fnmatchcase(name, p)]
            if accepted:
                names.append(name)
                matches.update(accepted)
        if names:
            selected.append((pack, names))
    if not selected or (args.clips and set(args.clips) - matches):
        raise ValueError('No matching clips for ' + str(sorted(set(args.clips or DEFAULT) - matches)))
    g = model(args.prior, args.threads)
    rig_id = None
    for pack, names in selected:
        # Keep peak RAM bounded when cooking several long motion-matching takes.
        for start in range(0, len(names), 8):
            for rig, rest, name, duration, loop, take, motion in clips(args.source, pack, names[start:start+8]):
                if (rig_id is not None and rig != rig_id) or name in packets or len(name.encode()) > 255:
                    raise ValueError(f'Duplicate, invalid or incompatible take {name}')
                rig_id = rig
                now = time.perf_counter()
                # Per-take seed keeps re-baking any one clip independent of the order or subset.
                repeat = loop or any(fnmatchcase(name, pattern) for pattern in CYCLIC)
                keys = generate(g, rest, motion, repeat, (args.seed ^ take) & 0xffffffff)
                tag = name.encode()
                packets[name] = (struct.pack('<I', len(tag)) + tag + struct.pack('<QfI', take, duration, len(keys))
                                 + keys.tobytes())
                print(f'{name}  {len(keys)} frames in {time.perf_counter()-now:.2f}s'
                      f'  peak step {np.abs(np.diff(keys.astype(int), axis=0)).max()/128:.3f} rad', flush=True)
    data = struct.pack('<4sQI', b'FNG1', rig_id, len(packets)) + b''.join(packets.values())
    data += checksum(data)
    if len(data) > 32*1024*1024 or len(packets) > 4096:
        raise ValueError('Tracks exceed the runtime budget')
    # Atomic replacement. A failed bake cannot leave a partial table.
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=args.out.parent, delete=False) as tmp:
        tmp.write(data)
    os.replace(tmp.name, args.out)
    print(f'{len(packets)} clips, {len(data)} bytes -> {args.out}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path, help='Path to vibe_hand_source')
    parser.add_argument('--prior', type=Path, default=ROOT/'build/hands/prior')
    parser.add_argument('--packs', nargs='+', type=Path, default=[BASE.with_name(n+'.qanim') for n in PACKS])
    parser.add_argument('--out', type=Path, help='Destination .hands file. Required for a subset.')
    parser.add_argument('--clips', nargs='+', help='Exact names or shell patterns. Writes a new table.')
    parser.add_argument('--threads', type=int, default=3)
    parser.add_argument('--seed', type=int, default=17)
    args = parser.parse_args()
    if not args.out:
        if args.clips or args.packs != [BASE.with_name(n+'.qanim') for n in PACKS]:
            parser.error('Use --out for a subset so it cannot silently replace the full table')
        args.out = Path(str(BASE)+'.hands')
    if args.out.suffix != '.hands' or args.threads < 1:
        parser.error('Choose an output ending in .hands and a positive CPU thread count')
    bake(args)


if __name__ == '__main__':
    main()

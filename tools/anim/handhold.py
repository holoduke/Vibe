#!/usr/bin/env python3
"""Feed a Vibe character and item to a local, pinned Handhold checkout. No editor or network."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'build/hands'
PLAYER = ROOT / 'assets/character/soldier_fp.qchar'
BASE = ROOT / 'assets/character/soldier.qanim'
REVISION = '3401ae6aff52ded1c08570676bfbb836872234c2'
# Bottom, top and radius (metres), in the local frame of carry::kCup in npc_world.cpp.
CUP = ((-.055, .055, .040), (-.027, .017, .042), (.053, .063, .043))


def character(path, scale, *, helpers=False):
    """Read QCH1, keeping the real hand bones and all four skin influences."""
    data = path.read_bytes()
    magic, count, nv, ni = struct.unpack_from('<4sIII', data)
    start = 16 + 60 * count
    if (magic != b'QCH1' or not 1 <= count <= 255 or not nv or not ni or ni % 3 or
            len(data) != start + 40 * nv + 4 * ni or not 0 < scale < 100):
        raise ValueError(f'Invalid QCH1 mesh or scale for {path}')
    names, parents, rest = [], [], []
    for i in range(count):
        raw, p, x, y, z = struct.unpack_from('<32si3f', data, 16 + i * 60)
        name = raw.partition(b'\0')[0].decode().split(':')[-1]
        # MH meshes may have disconnected helper rows after the 62 game joints.
        root = i == 0 or (helpers and i >= 62 and p == -1)
        if (p != -1 if root else not 0 <= p < i) or not name or name in names:
            raise ValueError(f'Invalid joint {i} of {path}')
        names.append(name)
        parents.append(p)
        rest.append((x, y, z))
    v = np.frombuffer(data, [('pos', '<3f4'), ('normal', '<3f4'), ('uv', '<2f4'),
                            ('joints', '4u1'), ('weights', '4u1')], nv, start)
    faces = np.frombuffer(data, '<u4', ni, start + 40 * nv)
    if (faces.max() >= nv or v['joints'].max() >= count or v['weights'].sum(axis=1).min() == 0
            or not np.isfinite(rest).all() or not np.isfinite(v['pos']).all()):
        raise ValueError(f'Invalid geometry or skin for {path}')
    return names, parents, np.asarray(rest) * scale, v, faces


def export_skin(path, scale, output):
    names, parents, rest, v, indices = character(path, scale)
    # QCH1 bind rotations are identity. glTF uses parent-relative heads and column-major inverse binds.
    bones = []
    for i, p in enumerate(parents):
        bones.append(dict(name=names[i], translation=(rest[i] - (rest[p] if p >= 0 else 0)).tolist()))
        if p >= 0:
            bones[p].setdefault('children', []).append(i)
    inverse = np.tile(np.eye(4, dtype='<f4'), (len(bones), 1, 1))
    inverse[:, 3, :3] = -rest
    binary, views, accessors = bytearray(), [], []

    def store(values, kind, component=5126, bounds=False):
        blob = values.tobytes()
        views.append(dict(buffer=0, byteLength=len(blob), byteOffset=len(binary)))
        binary.extend(blob)
        binary.extend(bytes(-len(blob) % 4))
        a = dict(bufferView=len(views)-1, componentType=component, type=kind, count=len(values))
        if bounds:
            a.update(min=values.min(axis=0).tolist(), max=values.max(axis=0).tolist())
        accessors.append(a)
        return len(accessors)-1

    weights = v['weights'].astype('<f4')
    weights /= weights.sum(axis=1, keepdims=True)
    attrs = dict(POSITION=store((v['pos'] * scale).astype('<f4'), 'VEC3', bounds=True),
                 NORMAL=store(v['normal'], 'VEC3'), JOINTS_0=store(v['joints'], 'VEC4', 5121),
                 WEIGHTS_0=store(weights, 'VEC4'))
    mesh = dict(primitives=[dict(attributes=attrs, indices=store(indices, 'SCALAR', 5125))])
    skin = dict(joints=list(range(len(bones))), skeleton=0, inverseBindMatrices=store(inverse, 'MAT4'))
    doc = dict(asset=dict(version='2.0'), scene=0, scenes=[dict(nodes=[0, len(bones)])],
               nodes=bones + [dict(mesh=0, skin=0)], meshes=[mesh], skins=[skin],
               buffers=[dict(byteLength=len(binary))], bufferViews=views, accessors=accessors)
    text = json.dumps(doc, separators=(',', ':')).encode()
    text += b' ' * (-len(text) % 4)
    output.write_bytes(struct.pack('<4sIIII', b'glTF', 2, 28 + len(text) + len(binary), len(text),
                                  0x4e4f534a) + text + struct.pack('<I4s', len(binary), b'BIN\0') + binary)


def weapon(name):
    """Same transform as load_gun in places/props.cpp. Object and the posed wrist are in metres."""
    import trimesh
    scene = trimesh.load_scene(ROOT / f'assets/{name}.glb', process=False)
    mesh = scene.to_geometry()
    if name == 'pistol':
        length = 0.2172
        place = np.array([0.165, -0.300, -0.120]) - [0.0004, -0.0236, 0.0667]
    else:
        length = 0.85
        place = [0.1617, -0.2798, -0.2809] if name == 'rifle' else [0.1615, -0.2270, -0.2782]
    pts = (mesh.vertices - mesh.bounds.mean(axis=0)) * (length / mesh.extents.max())
    mesh.vertices = pts[:, [2, 1, 0]] * [-1, 1, 1] + place
    if name == 'pistol':
        return mesh, ['pistol']
    fore = mesh.vertices[np.abs(mesh.vertices[:, 2] + .47) < .02]
    low = fore[:, 1].min()
    x = fore[fore[:, 1] < low + .03, 0]
    return mesh, ['rifle', str((x.max() + x.min()) / 2), str(low), '-0.47',
                  str(np.clip((x.max() - x.min()) / 2, .008, .05))]


def palm_frame(names, rest):
    """Right hand, in the same basis as AnimationSet::init."""
    wrist = rest[names.index('RightHand')]
    f = rest[names.index('RightHandMiddle1')] - wrist
    n = np.cross(f, rest[names.index('RightHandIndex1')] - rest[names.index('RightHandPinky1')])
    length = np.linalg.norm(f)
    if min(length, np.linalg.norm(n)) < 1.e-6:
        raise ValueError('Degenerate hand frame')
    f = f / length
    n = n / np.linalg.norm(n) * (-1 if n[1] > 0 else 1)
    return wrist, length, np.column_stack((f, n, np.cross(f, n)))


def cup(folder, scale):
    """Revolve one watertight outline. Internal faces where the sleeve overlaps confuse contact."""
    import trimesh
    (a, _, r), (b, c, sleeve), (d, e, lid) = CUP
    profile = [(0, a), (r, a), (r, b), (sleeve, b), (sleeve, c), (r, c),
               (r, d), (lid, d), (lid, e), (0, e)]
    mesh = trimesh.creation.revolve(profile, sections=64)
    mesh.apply_transform(trimesh.transformations.rotation_matrix(-np.pi/2, [1, 0, 0]))
    mesh.export(folder/'cup.obj')
    names, _, rest, _, _ = character(PLAYER, scale)
    wrist, length, basis = palm_frame(names, rest)
    # Start at the original carry target, without the generic fist closing through the cup.
    f = np.array([-.25, 0., -1.])
    f /= np.linalg.norm(f)
    n = np.cross([0, 1, 0], f)
    at = [.046, -.005, 0] - f * length * .8 - n * .028
    rotation = np.column_stack((f, n, np.cross(f, n))) @ basis.T
    points = [name + ':' + ','.join(map(str, at + rotation @ (xyz - wrist)))
              for name, xyz in zip(names, rest) if name.startswith('RightHand')]
    return dict(name='cup', pose='cup', frame=0, side='right', file='cup.obj', place=';'.join(points))


def prepare(source, folder, items):
    manifest = []
    scale = float(subprocess.check_output([source, BASE, 'scale'], text=True))
    for frame, name in enumerate(items):
        if name == 'cup':
            manifest.append(cup(folder, scale))
            continue
        mesh, args = weapon(name)
        mesh.export(folder / f'{name}.obj')
        rows = subprocess.check_output([source, BASE, 'grip', *args], text=True).splitlines()
        bone = {row.split()[0]: np.fromstring(row.partition(' ')[2], sep=' ') for row in rows[1:]}
        for side in ['Right', 'Left']:
            if name == 'pistol' and side == 'Left':
                continue  # the pistol's support hand holds the firing hand
            points = [f'{n}:{p[0]},{p[1]},{p[2]}' for n, p in bone.items() if n.startswith(side)]
            if len(points) != 16 or not points[0].startswith(side + 'Hand:'):
                raise ValueError(f'Incomplete {side} hand')
            manifest.append(dict(name=name, file=f'{name}.obj', side=side.lower(), pose='grip',
                                 frame=frame, place=';'.join(points)))
    export_skin(PLAYER, scale, folder/'player.glb')
    (folder/'manifest.json').write_text(json.dumps(dict(scale=scale, items=manifest), indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path, help='Path to vibe_hand_source')
    parser.add_argument('--handhold', type=Path, default=WORK/'hold')
    parser.add_argument('--out', type=Path, default=WORK/'grips')
    choices = ['cup', 'pistol', 'rifle', 'gun']
    parser.add_argument('--items', nargs='+', choices=choices, default=choices)
    parser.add_argument('--shots', action='store_true')
    args = parser.parse_args()
    if len(set(args.items)) != len(args.items):
        parser.error('Choose each item once')
    revision = subprocess.check_output(['git', '-C', args.handhold, 'rev-parse', 'HEAD'], text=True).strip()
    if revision != REVISION:
        parser.error('Expected Handhold ' + REVISION)
    folder = args.out.resolve() / 'input'
    folder.mkdir(exist_ok=True, parents=True)
    prepare(args.source.resolve(), folder, args.items)
    # No proposed wrist offsets. Handhold may still request a correction for embedded skin,
    # which the report calls out separately. Never silently change the IK targets.
    cmd = ['node', args.handhold/'scripts/game-holds.mjs', '--hand', folder/'player.glb', '--in', folder,
           '--out', folder.parent, '--move', '0', '--turn', '0', '--jobs', '2']
    if args.shots:
        cmd.append('--shots')
    env = os.environ.copy()
    env.setdefault('E2E_CHANNEL', 'chrome')
    return subprocess.run(cmd, env=env).returncode


if __name__ == '__main__':
    raise SystemExit(main())

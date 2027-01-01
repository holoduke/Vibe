#!/usr/bin/env python3
"""Bake a verified Handhold cup solution into the shared Vibe finger pose and five bends per body."""
import argparse
import json
from pathlib import Path
import struct

import numpy as np
from scipy.spatial.transform import Rotation as Rot

from handhold import CUP, PLAYER, ROOT, WORK, character, palm_frame

DIGITS = ('Index', 'Middle', 'Ring', 'Pinky', 'Thumb')
BONES = ['RightHand' + d + str(j) for d in DIGITS for j in (1, 2, 3)]
HINGES = [0, 3, 6, 9, 17]  # 4 knuckles, then the thumb's base bend


def solution(folder, basis, length):
    """Project the solved local turns onto HandPose, in the same palm frame as hand_wear.h."""
    solved = json.loads((folder/'summary.json').read_text())['holds']
    row, = [h for h in solved if h['name'] == 'cup' and h['side'] == 'right' and h['frame'] == 0]
    if not (row['stable'] and row['thumb'] and row['fingers'] == 5 and row['moved'] <= .005):
        raise ValueError('Unstable cup grip or wrist displaced more than 5 mm')
    pose = json.loads((folder/Path(row['poseFile']).name).read_text())
    if (pose['format'], pose['version'], pose['object'], pose['handBone']) != ('handhold-pose', 3, 'cup', 'RightHand'):
        raise ValueError('Unexpected Handhold pose')
    frame = Rot.from_quat(pose['objectAtRest']['quaternion']).inv().as_matrix() @ basis
    points = dict(field.split(':') for field in row['placeAfter'].split(';'))
    wrist = np.fromstring(points['RightHand'], sep=',')
    # Leave room for the largest palm and lift the grip so the pinky wraps around the base.
    grip = wrist + frame[:, 0] * length * .8 + frame[:, 1] * .028 + [.0035, .010, 0]
    local = {b['name']: b['quaternion'] for b in pose['bones']}
    rotations = Rot.from_quat([local[n] for n in BONES]).as_matrix()
    v = Rot.from_matrix(basis.T @ rotations @ basis).as_rotvec().reshape(5, 3, 3)
    # The projection loses the solver's off-axis flexion. Share the bend with the
    # middle joints and bring the spread of this rig's ring and little fingers in.
    curls = np.clip(v[:4, :, 2], [-.13, .01, -.04], [1.44, 1.49, 1.05])
    curls[:, 1] += [.23, .21, .25, .20]
    spread = v[:4, 0, 1] * [-1, -1, 1, 1] - [.075, .02, .125, .205]
    spread = np.clip(spread, -.35, .29)
    thumb = [-v[4, 0, 0], v[4, 0, 2], v[4, 1:, 2].mean()]
    if not np.isfinite(grip).all() or np.linalg.norm(grip) > .09 or np.max(np.abs(thumb)) > 1.35:
        raise ValueError('Invalid cup pose')
    return grip, frame, np.r_[curls.ravel(), spread, thumb]


def turns(p, splay):
    """Vibe's finger_turn and thumb_turn in palm coordinates. Radians, positive towards palm."""
    bend = np.zeros((5, 3, 3))
    bend[:4, :, 2] = p[:12].reshape(4, 3)
    bend[4, :, 2] = p[[17, 18, 18]]
    fan, align = np.zeros_like(bend), np.zeros_like(bend)
    fan[:4, 0, 1] = p[12:16] * [-1, -1, 1, 1]
    fan[4, 0, 0] = -p[16]
    t = np.clip((p[:12:3] - .45) / .55, 0, 1)
    align[:4, 0, 1] = t*t*(3 - 2*t) * [.9, .9, .9, 1.9] * splay

    def matrices(v):
        return Rot.from_rotvec(v.reshape(-1, 3)).as_matrix().reshape(5, 3, 3, 3)

    return matrices(fan) @ matrices(bend) @ matrices(align)


def clearance(points):
    """Signed distance to the union of the cup, sleeve and lid, in millimetres."""
    radius = np.linalg.norm(points[:, ::2], axis=1)
    y = points[:, 1]
    distances = []
    for low, high, r in CUP:
        side, cap = radius - r, np.maximum(low - y, y - high)
        distances.append(np.hypot(np.maximum(side, 0), np.maximum(cap, 0)) + np.minimum(np.maximum(side, cap), 0))
    return np.min(distances, axis=0) * 1000


def skin_test(path, scale, grip, frame, splay):
    names, _, rest, mesh, triangles = character(path, scale, helpers=True)
    origin, length, basis = palm_frame(names, rest)
    ids = np.array([names.index(n) for n in ['RightHand'] + BONES])
    joints = mesh['joints'].copy()
    if path != PLAYER:
        # Metacarpal helper rows follow the wrist rigidly in the drawn mesh.
        rig = path.with_name(path.name.removesuffix('_body_lod0.qchar') + '.rig')
        for line in rig.read_text().splitlines():
            fields = line.split()
            if fields[:1] == ['extra'] and fields[2:5] == ['rigid', str(ids[0]), str(ids[0])]:
                joints[joints == int(fields[1])] = ids[0]
    lookup = np.full(len(names), -1)
    lookup[ids] = np.arange(16)
    active = np.all((lookup[joints] >= 0) | (mesh['weights'] == 0), axis=1)
    faces = triangles.reshape(-1, 3)
    faces = (active.cumsum() - 1)[faces[np.all(active[faces], axis=1)]]
    joints = joints[active]
    idx = np.maximum(lookup[joints], 0)
    weights = mesh['weights'][active].astype(float) / 255.
    groups = (np.take_along_axis(idx, weights.argmax(1)[:, None], 1)[:, 0] + 2) // 3
    offsets = (mesh['pos'][active, None] * scale - rest[joints]) @ basis
    chain = ((rest[ids[1:]] - origin) @ basis).reshape(5, 3, 3)
    wrist = grip - frame[:, 0] * length * .8 - frame[:, 1] * .028

    def distances(pose, check_faces=False):
        q = turns(pose, splay)
        points = np.empty_like(chain)
        points[:, 0] = wrist + chain[:, 0] @ frame.T
        rotation = np.empty_like(q)
        rotation[:, 0] = frame @ q[:, 0]
        for j in (1, 2):
            rotation[:, j] = rotation[:, j-1] @ q[:, j]
            delta = chain[:, j] - chain[:, j-1]
            points[:, j] = points[:, j-1] + np.einsum('fij,fj->fi', rotation[:, j-1], delta)
        t = np.vstack([wrist, points.reshape(15, 3)])
        r = np.concatenate([frame[None], rotation.reshape(15, 3, 3)])
        skinned = (t[idx] * weights[..., None]).sum(1) + np.einsum('bkij,bkj,bk->bi', r[idx], offsets, weights)
        if check_faces:
            # A flat face between two clear vertices can still cut across a curved surface.
            tri = skinned[faces]
            edges = .5 * (tri + np.roll(tri, 1, axis=1))
            samples = np.vstack([edges.reshape(-1, 3), tri.mean(axis=1)])
            return clearance(samples).min()
        d = clearance(skinned)
        return np.array([d[groups == g].min() for g in range(6)])

    return distances


def fit(distances, seed):
    p = seed.copy()
    # Try all five independent bends at once. Check the actual blended skin after quantization.
    for _ in range(20):
        gap = distances(p)[1:]
        if np.max(np.abs(gap - .75)) < .05:
            break
        probe = p.copy()
        probe[HINGES] += .005
        slope = (distances(probe)[1:] - gap) / .005
        slope[:4] = np.minimum(-20, slope[:4])
        slope[4] = max(20, slope[4])
        p[HINGES] = np.clip(p[HINGES] - np.clip((gap - .75) / slope, -.09, .09),
                            [-.30]*4 + [-.6], [.98]*4 + [.95])
    bends = np.rint(p[HINGES] * 1000).astype(int)
    p[HINGES] = bends * .001
    gap = distances(p)
    if not np.isfinite(gap).all() or gap.min() < 0 or gap[1:].max() > 1.25:
        raise ValueError(f'Cup fit failed, nearest vertex per group in mm: {gap}')
    if not distances(p, check_faces=True) >= 0:
        raise ValueError('Cup intersects a sampled triangle')
    return bends, gap


def bake(folder):
    scale = json.loads((folder/'input/manifest.json').read_text())['scale']
    names, _, rest, _, _ = character(PLAYER, scale)
    _, length, basis = palm_frame(names, rest)
    grip, frame, seed = solution(folder, basis, length)
    # The canonical animator's splay is measured at the tail of each last phalanx.
    data = PLAYER.read_bytes()
    splay = []
    for f in DIGITS[:4]:
        b = names.index('RightHand' + f + '3')
        tail = np.array(struct.unpack_from('<3f', data, 16 + 60*b + 48)) * scale
        ray = (tail - rest[names.index('RightHand' + f + '1')]) @ basis
        splay.append(np.arctan2(ray[2], ray[0]))
    people = ROOT/'assets/people_mh'
    cast = {}
    for line in (people/'cast.txt').read_text().splitlines():
        if line.startswith('mh '):
            _, i, name, *_ = line.split()
            cast[int(i)] = name
    # Slot zero is the soldier. The others are indexed by the same cast ID as the skin.
    rows, gaps = [], []
    for name in [''] + [cast[i] for i in range(len(cast))]:
        path = people/f'mh_{name}_body_lod0.qchar' if name else PLAYER
        bends, gap = fit(skin_test(path, scale, grip, frame, splay), seed)
        gaps.append(gap)
        rows.append('    { "' + name + '", { ' + ', '.join(map(str, bends)) + ' } },')
    gaps = np.stack(gaps)
    print(f'{len(rows)} bodies, closest vertices per finger {gaps[:, 1:].min():.2f} .. '
          f'{gaps[:, 1:].max():.2f} mm, minimum palm clearance {gaps[:, 0].min():.2f} mm')

    def vec(x):
        return '{ ' + ', '.join(f'{v:.8f}f' for v in x) + ' }'

    curls = ', '.join(vec(f) for f in seed[:12].reshape(4, 3))
    return '\n'.join([
        '#pragma once',
        '// Generated by tools/anim/cup_grip.py from Handhold and the skinned bodies in cast.txt.',
        '#include "anim/hand_pose.h"',
        '#include <glm/glm.hpp>',
        '#include <cstdint>',
        '',
        'namespace vibe::anim::cup {',
        'inline constexpr glm::vec3 kGrip' + vec(grip) + ';',
        'inline constexpr glm::vec3 kForward' + vec(frame[:, 0]) + ';',
        'inline constexpr glm::vec3 kPalm' + vec(frame[:, 1]) + ';',
        'inline constexpr HandPose kPose{ { ' + curls + ' },',
        '    ' + vec(seed[12:16]) + ', ' + vec(seed[16:19]) + ' };',
        'struct Contact { const char* name; int16_t bend[5]; };  // milliradians',
        'inline constexpr Contact kContacts[] = {', *rows, '};',
        '}  // namespace vibe::anim::cup', ''])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--grips', type=Path, default=WORK/'grips')
    parser.add_argument('--out', type=Path, default=WORK/'cup_grip_data.h')
    args = parser.parse_args()
    args.out.write_text(bake(args.grips))

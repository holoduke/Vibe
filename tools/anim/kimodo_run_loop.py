"""Extract the three steady strides of the seed 23 Aim & run take."""
from pathlib import Path
import argparse
import numpy as np
from scipy.spatial.transform import Rotation


def run_loop(source, output):
    header, motion = source.read_text().split('Frames:', 1)
    if any(not line.endswith('Zrotation Yrotation Xrotation')
           for line in header.splitlines() if 'CHANNELS' in line):
        raise ValueError('Expected converted Kimodo ZYX channels')
    count, timing, *lines = motion.splitlines()
    frames = np.loadtxt(lines)
    if int(count) != len(frames) or len(frames) != 91 or not np.isclose(float(timing.split(':')[1]), 1/30):
        raise ValueError('Expected the original 91-frame, 30 Hz take')

    # The runner starts braking around frame 54. Overlap matching stride
    # phases before that point, retaining root travel across the wrap.
    period, fade = 42, 9
    loop = frames[fade:period+fade+1].copy()
    travel = (frames[period:period+fade+1, :3] - frames[:fade+1, :3]).mean(axis=0)
    travel[1] = 0
    for i in range(fade+1):
        a, b = frames[period+i], frames[i]
        t = i / fade
        w = t*t*(3-2*t)
        dst = loop[period-fade+i]
        dst[:3] = (1-w)*a[:3] + w*(b[:3]+travel)
        p, q = (Rotation.from_euler('ZYX', f[3:].reshape(-1, 3), degrees=True) for f in (a, b))
        blended = p * Rotation.from_rotvec(w * (p.inv()*q).as_rotvec())
        dst[3:] = blended.as_euler('ZYX', degrees=True).ravel()

    # Rotate the whole path and pelvis together, preserving lateral sway.
    turn = Rotation.from_euler('Y', -np.arctan2(travel[0], travel[2]))
    loop[:, :3] = turn.apply(loop[:, :3] - loop[0, :3]*[1, 0, 1])
    loop[:, 3:6] = (turn * Rotation.from_euler('ZYX', loop[:, 3:6], degrees=True)).as_euler('ZYX', degrees=True)
    output.parent.mkdir(exist_ok=True, parents=True)
    with output.open('w') as stream:
        stream.write(f'{header}Frames: {len(loop)}\n{timing}\n')
        np.savetxt(stream, loop, fmt='%.7f')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    run_loop(args.source, args.output)

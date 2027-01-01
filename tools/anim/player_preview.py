"""Package the game's skinned player and recorded animator poses for offline playback."""
import argparse
import base64
import csv
import json
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / 'assets' / 'character'
SCENES = {
    'walk': 'Walk', 'idle': 'Idle', 'run': 'Run', 'sprint': 'Sprint', 'start_stop': 'Start & stop',
    'pose_level': 'Raise & lower aim', 'pose_stand': 'Interrupted aim', 'pose_walk': 'Aim while walking',
    'lab_aim_sweep': 'Aim sweep', 'lab_aim_sweep_walk': 'Moving aim sweep',
    'rotate360': 'Rotate 360°', 'scene_turn_place': 'Turn in place', 'turn90': 'Turn 90°', 'turn180': 'Turn 180°',
    'strafe_run': 'Running reversal', 'lab_backpedal': 'Backpedal',
    'slope': 'Walk uphill', 'downhill20': 'Walk downhill', 'lab_stairs': 'Stairs',
}


GENERATED = {'kimodo_settle': 'Settle', 'kimodo_look': 'Look around', 'kimodo_dip': 'Dip & recover'}
POSES = {'pose_level', 'pose_stand', 'pose_walk', 'lab_aim_sweep', 'lab_aim_sweep_walk'}
EXTRA = {
    'walk': [('scene09_empty', 'Relaxed · 0.9 m/s'), ('scene14_empty', 'Natural · 1.4 m/s')],
    'run': [('run_start_stop', 'Run & stop')],
    'start_stop': [('run_start_stop', 'Running start')],
    'scene_turn_place': [('scene_step_turn', 'Step then turn'), ('scene_turn_step', 'Turn then step')],
    'strafe_run': [('strafe', 'Walking reversal')],
    'pose_walk': [('aim_walk', 'Forward & back')],
}
PROMPTS = {
    'kimodo_walk_stop': ('Kimodo · Walk & stop', ('walk', 'start_stop')),
    'kimodo_wave': ('Kimodo · Wave', ('idle',)),
    'kimodo_aim_walk': ('Kimodo · Aim & walk', ('pose_walk', 'walk')),
}


def encode(data):
    return base64.b64encode(data).decode('ascii')


def character(name, names, scale):
    data = (ASSETS / (name + '.qchar')).read_bytes()
    magic, count, vertices, indices = struct.unpack_from('<4sIII', data)
    bones = [struct.unpack_from('<32si3f12x', data, 16 + i * 60) for i in range(count)]
    if magic != b'QCH1' or names != [b[0].split(b'\0')[0].decode().split(':')[-1] for b in bones]:
        raise ValueError(f'{name} does not match the animation skeleton')
    start = 16 + 60 * count
    if len(data) != start + vertices * 40 + indices * 4:
        raise ValueError('Invalid mesh length')
    return dict(data=encode(data[start:]), vertices=vertices, indices=indices,
                bones=[[p, x*scale, y*scale, z*scale] for _, p, x, y, z in bones])


def prop():
    # The game's bundled static prop GLB uses identity nodes and tightly packed arrays.
    data = (ROOT / 'assets/rifle.glb').read_bytes()
    length, = struct.unpack_from('<I', data, 12)
    model = json.loads(data[20:20+length])
    binary = data[28+length:]

    def read(index, kind, component):
        a = model['accessors'][index]
        view = model['bufferViews'][a['bufferView']]
        if a['componentType'] != component or a['type'] != kind or 'byteStride' in view:
            raise ValueError('Unexpected prop layout')
        offset = view.get('byteOffset', 0) + a.get('byteOffset', 0)
        return encode(binary[offset:offset+a['count']*(12 if kind == 'VEC3' else 2)])

    parts, bounds = [], []
    for mesh in model['meshes']:
        for p in mesh['primitives']:
            a = p['attributes']
            bounds.append(model['accessors'][a['POSITION']])
            color = model['materials'][p['material']]['pbrMetallicRoughness']['baseColorFactor']
            parts.append(dict(pos=read(a['POSITION'], 'VEC3', 5126),
                              norm=read(a['NORMAL'], 'VEC3', 5126),
                              idx=read(p['indices'], 'SCALAR', 5123), color=color[:3]))
    lo = [min(a['min'][i] for a in bounds) for i in range(3)]
    hi = [max(a['max'][i] for a in bounds) for i in range(3)]
    return dict(parts=parts, center=[(a+b)/2 for a,b in zip(lo,hi)],
                scale=.85/max(b-a for a,b in zip(lo,hi)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--asset', type=Path, default=ASSETS/'soldier.qanim')
    parser.add_argument('--only', action='append', choices=SCENES)
    parser.add_argument('--kimodo', action='store_true', help='Include the three local Kimodo actions')
    parser.add_argument('--prompts', action='store_true', help='Include generated walk, wave and moving aim takes')
    parser.add_argument('--aim-run', action='store_true', help='Add the generated kimodo_aim_run take to Run')
    parser.add_argument('--library', type=Path, help='Run each movement with a second animation library')
    parser.add_argument('--performers', action='store_true', help='Compare four LaFAN1 performances from a v6 cook')
    parser.add_argument('--compare', type=Path, help='An earlier tester HTML with the same rig and scenarios')
    parser.add_argument('--baseline', action='store_true', help='Disable the new balance layer')
    parser.add_argument('--mbricks', nargs='?', const=ROOT/'assets'/'mbricks', type=Path, metavar='DIR',
                        help='Add MotionBricks takes of each movement (a report built with -DVIBE_GAIT_MBRICKS=ON; '
                             'weights from tools/anim/mbricks_weights.sh)')
    args = parser.parse_args()
    scenes, tracks = [], {}
    with tempfile.TemporaryDirectory() as tmp:
        trace, skin = Path(tmp)/'frames.csv', Path(tmp)/'skin.bin'
        def record(key, *options, asset=args.asset):
            if args.performers and key in POSES:
                options = (*options, '--tune=moving_aim:0')
            subprocess.run([args.report.resolve(), asset, '--only='+key,
                            '--frames='+str(trace), '--skin='+str(skin), *options] +
                           (['--tune=balance_walk:0'] if args.baseline else []),
                           check=True, stdout=subprocess.DEVNULL)
            with trace.open(newline='') as stream:
                frames = [[r['clip']] + [float(r[k]) for k in
                          'yaw x y z contact_l contact_r lock_l lock_r pop switch floor_l floor_r'.split()]
                          + [round(float(r.get('mbricks') or 0), 2)]
                          for r in csv.DictReader(stream)]
            with skin.open('rb') as stream:
                n, scale = stream.readline().split()
                names = [stream.readline().decode().strip() for _ in range(int(n))]
                poses = stream.read()
            if not frames or len(poses) != len(frames)*(len(names)+1)*48:
                raise ValueError('Incomplete skin export')
            return dict(frames=frames, skin=encode(poses)), names, scale

        def alternate(key, *options, asset=args.asset):
            result, joints, size = record(key, *options, asset=asset)
            if joints != names or size != scale:
                parser.error('Animation variant has a different rig: ' + key)
            return result

        if args.kimodo:
            for key, title in GENERATED.items():
                fitted, names, scale = record(key)
                raw = alternate(key, '--raw-action')
                scenes.append(dict(key=key, title=title, raw=raw, **fitted))
        for key in args.only or SCENES:
            track, names, scale = record(key)
            scene = dict(key=key, title=SCENES[key], choices={}, **track)
            choices = scene['choices']
            prompts = dict(PROMPTS) if args.prompts else {}
            if args.aim_run and key in ('run', 'pose_walk'):
                if 'moving_aim' not in tracks:
                    tracks['moving_aim'] = dict(**alternate('moving_aim'),
                                                before=alternate('moving_aim', '--tune=moving_aim:0'))
                choices['moving_aim'] = 'Game · Aim walk → run → stop'
            if args.aim_run:
                prompts['kimodo_aim_run'] = ('Kimodo · Aim & run', ('run',))
            for clip, (title, items) in prompts.items():
                if key not in items:
                    continue
                if clip not in tracks:
                    raw = alternate(clip, '--raw-action')
                    if clip in ('kimodo_aim_walk', 'kimodo_aim_run'):
                        tracks[clip] = dict(**alternate(clip), raw=raw, follow=True)
                    else:
                        tracks[clip] = dict(**raw, bodyOnly=True, follow=True)
                choices[clip] = title
            for clip, title in EXTRA.get(key, []):
                if clip not in tracks:
                    tracks[clip] = dict(**alternate(clip), bodyOnly=clip.endswith('_empty') or clip.startswith('scene_'))
                choices[clip] = title
            if args.performers and key in POSES:
                scene['capture'] = True
                for i in (1, 2, 4):
                    name = f'{key}_take{i}'
                    tracks[name] = alternate(key, '--tune=aim_performer:'+str(i))
                    choices[name] = f'LaFAN1 · Capture {i}'
            if args.mbricks:
                # The model as the game's player has it (selective: stairs, slopes, crouch) and on every move.
                for mode, label in ((1, 'MotionBricks · Selective (game default)'), (2, 'MotionBricks · Every move')):
                    take = alternate(key, '--mbricks='+str(args.mbricks.resolve()), f'--mbricks-mode={mode}')
                    if any(frame[-1] > 0 for frame in take['frames']):      # (never the model's: the same motion as above)
                        tracks[f'{key}_mbricks{mode}'] = take
                        choices[f'{key}_mbricks{mode}'] = label
            if args.library:
                other = alternate(key, asset=args.library)
                if other['skin'] != track['skin']:
                    tracks[key+'_base'] = other
                    choices[key+'_base'] = 'Original library'
            scenes.append(scene)
    scale = float(scale)
    payload = dict(scenes=scenes, tracks=tracks, scale=scale, names=names, prop=prop(),
                   meshes=[character('soldier_'+part, names, scale) for part in ('fp','head')],
                   atlas=encode((ASSETS/'soldier_atlas.jpg').read_bytes()),
                   alpha=encode((ASSETS/'soldier_atlas_alpha.png').read_bytes()))
    if args.compare:
        html = args.compare.read_text(encoding='utf-8')
        original, _ = json.JSONDecoder().raw_decode(html.split('const data=', 1)[1])
        if original['names'] != names or original['scale'] != scale:
            parser.error('Comparison needs the same player rig')
        old = {s['key']: s for s in original['scenes']}
        for key, track in tracks.items():
            earlier = original.get('tracks', {}).get(key)
            if earlier and (track.get('raw') or '_take' in key) and len(earlier['frames']) == len(track['frames']):
                source = earlier.get('before', earlier) if earlier['skin'] == track['skin'] else earlier
                track['before'] = dict(frames=source['frames'], skin=source['skin'], follow=track.get('follow', False))
        for scene in scenes:
            if scene['key'] in GENERATED:
                continue
            before = old.get(scene['key'])
            if not before or len(before['frames']) != len(scene['frames']):
                parser.error('Mismatched comparison trace for ' + scene['key'])
            if before['skin'] == scene['skin']:
                before = before.get('before', before)
            scene['before'] = dict(frames=before['frames'], skin=before['skin'])
    template = Path(__file__).with_name('player_preview.html').read_text(encoding='utf-8')
    data = json.dumps(payload, separators=(',', ':'), allow_nan=False).replace('<',r'\u003c')
    args.output.parent.mkdir(exist_ok=True, parents=True)
    args.output.write_text(template.replace('/*PLAYER_DATA*/', data), encoding='utf-8')
    print(args.output.resolve())


if __name__ == '__main__':
    main()

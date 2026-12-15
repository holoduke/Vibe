"""Generate offline SOMA test motions for the player. No network-based encoders."""
import argparse
import os
from pathlib import Path
import subprocess

os.environ.update(HF_HUB_OFFLINE='1', TRANSFORMERS_OFFLINE='1', TEXT_ENCODER_MODE='local',
                  TEXT_ENCODER_DEVICE='cpu', LOCAL_CACHE='true')

import torch
from scipy.spatial.transform import Rotation
from kimodo import load_model
from kimodo.constraints import FullBodyConstraintSet
from kimodo.exports.bvh import save_motion_bvh
from kimodo.tools import seed_everything

# Sparse whole-body keys, in seconds at 30 Hz. Kimodo supplies the intervening motion.
# Each value is (time, knee flexion, torso turn, side bend, forward bend), in degrees.
TAKES = {
    'settle': ('A game character in an aiming pose shifts weight and slowly settles.',
               [(0, 5, 0, 0, 0), (1, 21, 6, 2, 6), (2, 20, 6, 2, 5), (3, 5, 0, 0, 0)]),
    'look': ('A game character in an aiming pose looks from one side to the other.',
             [(0, 13, 0, 0, 3), (1, 16, 22, -3, 3), (2, 16, -18, 3, 3), (3, 13, 0, 0, 3)]),
    'dip': ('A game character in an aiming pose dips down and then rises slowly.',
            [(0, 12, 0, 0, 2), (1, 52, -6, 4, 10), (2, 48, -5, 3, 9), (3, 12, 0, 0, 2)]),
}


def no_text(texts):
    # Kimodo masks the empty text input in constraint-only sampling.
    if any(t.strip() for t in texts):
        raise ValueError('Free text requires the local LLM2Vec encoder')
    return torch.zeros(len(texts), 1, 4096), [0] * len(texts)


def keyframes(skeleton, keys):
    rotations = []
    for _, flex, turn, side, bend in keys:
        pose = torch.eye(3).repeat(skeleton.nbjoints, 1, 1)

        def joint(name, x=0, y=0, z=0):
            mat = Rotation.from_euler('xyz', [x, y, z], degrees=True).as_matrix()
            pose[skeleton.bone_order_names.index(name)] = torch.tensor(mat).float()

        for sign, limb in ((1, 'Left'), (-1, 'Right')):
            joint(limb+'Leg', -.52*flex, 0, sign*6)
            joint(limb+'Shin', flex)
            joint(limb+'Foot', -.48*flex, 0, -sign*6)
            joint(limb+'Arm', 0, -sign*(58 if sign>0 else 20), -sign*(22 if sign>0 else 64))
            joint(limb+'ForeArm', 0, -sign*(27 if sign>0 else 80))
        for bone in ('Spine1', 'Spine2', 'Chest'):
            joint(bone, bend/3, turn/3, side/3)
        joint('Neck1', -bend*.6, turn*.15, -side*.5)
        rotations.append(pose)
    pose = torch.stack(rotations)
    root = torch.zeros(len(keys), 3)
    _, positions, _ = skeleton.fk(pose, root)
    root[:, 1] = .035 - positions[:, :, 1].amin(1)
    global_rot, positions, _ = skeleton.fk(pose, root)
    indices = torch.tensor([round(k[0]*30) for k in keys])
    return FullBodyConstraintSet(skeleton, indices, positions, global_rot)


@torch.inference_mode()
def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--text', action='store_true', help='Use locally cached LLM2Vec + Llama in addition to keyframes')
    mode.add_argument('--prompt', help='Generate one three-second motion from text alone')
    parser.add_argument('--steps', type=int, default=30)
    parser.add_argument('--seed', type=int, default=23)
    args = parser.parse_args()
    if args.prompt is not None and not args.prompt.strip():
        parser.error('--prompt requires a motion description')
    if args.steps < 1:
        parser.error('--steps must be positive')
    takes = {'prompt': (args.prompt, None)} if args.prompt else TAKES
    use_text = args.text or bool(args.prompt)
    args.out.mkdir(exist_ok=True, parents=True)
    converted = args.out/'smplh'
    converted.mkdir(exist_ok=True)
    encoder = no_text
    if use_text:
        from kimodo_encoder import encode_prompts
        print('Encoding prompts locally with streamed Llama weights', flush=True)
        encoder = encode_prompts([prompt for prompt, _ in takes.values()])
    model = load_model('Kimodo-SOMA-RP-v1.2', device='cpu', default_family='Kimodo',
                       text_encoder=encoder)
    print('Local Kimodo', model.skeleton.name, model.fps, next(model.parameters()).device,
          'text only' if args.prompt else 'text and keyframes' if args.text else 'keyframes only')
    for index, (name, (prompt, keys)) in enumerate(takes.items()):
        seed_everything(args.seed + index)
        constraints = [keyframes(model.skeleton, keys)] if keys else []
        result = model(prompt if use_text else '', 91, args.steps, constraint_lst=constraints,
                       num_samples=1, cfg_weight=[2., 2.], post_processing=False)
        rot = result['local_rot_mats'][0]
        root = result['root_positions'][0]
        if not torch.isfinite(rot).all() or not torch.isfinite(root).all() or rot.shape[:2] != (91, 77):
            raise ValueError('Invalid generated motion')
        bvh = args.out / ('kimodo_'+name+'.bvh')
        save_motion_bvh(bvh, rot, root, skeleton=model.skeleton.somaskel77,
                        fps=model.fps, standard_tpose=True)
        subprocess.run(['perl', Path(__file__).with_name('soma_to_smplh.pl'), bvh, converted/bvh.name],
                       check=True)
        print(name, 'root range', (root.amax(0)-root.amin(0)).tolist())


if __name__ == '__main__':
    main()

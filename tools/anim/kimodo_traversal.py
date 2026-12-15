"""Generate constrained, in-place SOMA traversal motions with the offline Kimodo model."""
from pathlib import Path
import argparse
import subprocess
from kimodo_local import (torch, load_model, no_text, FullBodyConstraintSet,
                          seed_everything, save_motion_bvh, Rotation)
import numpy as np
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter1d

# Frame, spine flexion, twist, then left/right thigh lift, knee bend,
# arm reach, elbow bend and arm spread. Local forward is +Z.
STAND = (5, 0, 7, 7, 12, 12, -6, -6, 15, 15, 8, 8)
BRACE = (21, -6, 40, 27, 55, 39, 43, 26, 26, 34, 41, 47)
FALL = (12, -11, 34, 9, 50, 37, 76, 46, 26, 45, 54, 60)
REACH = (40, -12, 72, 20, 99, 34, 111, 54, 18, 54, 10, 14)
TAKES = {
    'fall': [(0,FALL), (13,(21,3,18,42,38,63,46,87,42,22,63,47)),
             (27,(15,12,8,36,32,55,61,72,48,29,53,60)),
             (43,(8,-3,31,15,59,43,86,52,22,38,49,65)), (60,FALL)],
    'recover': [(0,BRACE), (6,(61,8,106,94,128,119,63,51,13,28,12,20)),
                (13,(65,10,109,91,129,130,62,54,10,31,10,19)),
                (23,(52,4,91,78,115,107,56,62,22,24,15,18)),
                (36,(27,-4,52,43,71,62,21,32,27,19,21,14)), (49,STAND), (54,STAND)],
    'climb': [(0,REACH), (8,(44,0,45,33,68,61,84,86,41,38,12,12)),
              (16,(40,12,20,72,34,99,54,111,54,18,14,10)),
              (24,(44,0,33,45,61,68,86,84,38,41,12,12)), (32,REACH)],
    'step': [(0,STAND), (6,(23,-9,73,9,91,17,0,49,23,39,13,14)),
             (11,(31,-7,68,13,70,26,3,55,22,31,16,13)),
             (17,(20,3,27,28,36,68,26,20,36,21,14,14)), (24,STAND)],
    'slide': [(0,(20,-6,42,13,55,37,8,36,32,20,19,20)),
              (6,(-8,-15,75,92,38,122,-28,43,21,33,26,24)),
              (12,(-15,-19,84,98,19,130,-42,33,14,34,23,28)),
              (19,(-6,-14,81,101,28,125,-29,41,16,31,26,22)),
              (25,(30,-5,74,80,89,109,22,53,28,34,17,14)), (32,STAND)]
}


@torch.inference_mode()
def generate(model, name, keys, out):
    sk = model.skeleton
    times, values = zip(*keys)
    n = times[-1]+1
    curves = PchipInterpolator(times, values)(np.arange(n))
    pose = torch.eye(3).repeat(n, sk.nbjoints, 1, 1)

    def set_joint(bone, order, *angles):
        a = np.column_stack([np.broadcast_to(v, (n,)) for v in angles])
        pose[:, sk.bone_order_names.index(bone)] = torch.tensor(
            Rotation.from_euler(order, a, degrees=True).as_matrix()).float()

    for i, limb in enumerate(('Left', 'Right')):
        sign = 1-2*i
        hip, knee, swing, elbow, spread = curves[:, 2+i::2].T
        set_joint(limb+'Leg', 'xyz', -hip, 0, sign*6)
        set_joint(limb+'Shin', 'xyz', knee, 0, 0)
        set_joint(limb+'Foot', 'xyz', hip-knee, 0, -sign*6)
        set_joint(limb+'Arm', 'zxy', sign*(spread-90), -swing, 0)
        set_joint(limb+'ForeArm', 'xyz', 0, -sign*elbow, 0)
    for bone in ('Spine1','Spine2','Chest'):
        set_joint(bone, 'xyz', curves[:,0]/3, curves[:,1]/3, 0)
    set_joint('Neck1', 'xyz', -curves[:,0]*.5, 0, 0)
    root = torch.zeros(n, 3)
    _, xyz, _ = sk.fk(pose, root)
    root[:,1] = .035 - xyz[:,:,1].amin(1)
    rot, xyz, _ = sk.fk(pose, root)
    ids = torch.tensor(times)
    constraints = [FullBodyConstraintSet(sk, ids, xyz[ids], rot[ids])]
    result = model('', n, 24, constraint_lst=constraints, num_samples=1,
                   cfg_weight=[2., 2.], post_processing=False)
    # Bound generated deviations from the guide, preserving the exact loop seam.
    local = result['local_rot_mats'][0]
    guide = sk.to_SOMASkeleton77(pose)
    delta = (local @ guide.transpose(-1,-2)).numpy()
    rv = Rotation.from_matrix(delta.reshape(-1,3,3)).as_rotvec().reshape(n,-1,3)
    rv = gaussian_filter1d(rv, 1., axis=0)
    rv *= np.minimum(1., .18/np.maximum(np.linalg.norm(rv, axis=2, keepdims=True),1.e-6))
    rv *= np.minimum(1., np.minimum(np.arange(n),np.arange(n)[::-1])/4.)[:,None,None]
    residual = Rotation.from_rotvec(rv.reshape(-1,3)).as_matrix().reshape(delta.shape)
    local = torch.from_numpy(residual).float() @ guide
    assert torch.isfinite(local).all()
    bvh = out/('kimodo_'+name+'.bvh')
    save_motion_bvh(bvh, local, root, skeleton=sk.somaskel77, fps=model.fps, standard_tpose=True)
    subprocess.run(['perl', Path(__file__).with_name('soma_to_smplh.pl'), bvh,
                    out/'smplh'/bvh.name], check=True)
    print(name, n, 'frames', float(root[:,1].min()), float(root[:,1].max()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    args = parser.parse_args()
    (args.out/'smplh').mkdir(exist_ok=True, parents=True)
    model = load_model('Kimodo-SOMA-RP-v1.2', device='cpu', default_family='Kimodo', text_encoder=no_text)
    for index, (name, keys) in enumerate(TAKES.items()):
        seed_everything(70+index)
        generate(model, name, keys, args.out)

# bare_body.py --out=<dir> [--raw=<dir>] [--dump=<mh_body_dump.exe>] [--skin=<dir of older cooked files>] [<who> ...]
#                                                       (2027-01-02; docs/systems/characters.md "Cloth that is simulated")
# THE WHOLE BODY UNDER THE CLOTHES of everybody in assets/people_mh, in the rest pose and the metres of his cooked files: <out>/<who>.npz with
# P (places) and T (triangles). The cook takes away the skin nobody can see, and how much room a shirt has can only be measured against what it
# took away. Two steps:
#   1. the joints of the export, in Blender:   blender -b --python tools/character/bare_body.py -- --out=<dir> [--raw=<dir>]   -> <out>/<export>.json
#   2. the body itself (python with numpy and scipy): this file. It reads body.dna with the dump program, and lays every limb along the cooked
#      skeleton's. Of somebody's exports the one that lies closest to the skin his files still have is taken; the distance is printed.
# The output is derived from the exports: it never enters git. Then: cloth_room.py --bodies=<dir> --write.
import glob, json, os, struct, subprocess, sys

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OPT = dict(a[2:].split("=", 1) for a in ARGS if a.startswith("--") and "=" in a)
RAW = OPT.get("raw", "C:/Users/gillis/dev/mh_raw").rstrip("/") + "/"
DUMP = OPT.get("dump", "C:/Users/gillis/dev/mh_project/tools/mh_body_dump/mh_body_dump.exe")
if "out" not in OPT:
    sys.exit("bare_body.py --out=<dir> [--raw=<dir>] [--dump=<exe>] [--skin=<dir>] [<who> ...]")
OUT = OPT["out"].rstrip("/") + "/"


def joints():
    import bpy
    for w in sorted(x for x in os.listdir(RAW) if os.path.exists(f"{RAW}{x}/dcc/{x}/body.dna")):
        out = f"{OUT}{w}.json"
        if os.path.exists(out):
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=f"{RAW}{w}/fbx/build/{w}/{w}/Body/SKM_{w}_BodyMesh.fbx", use_anim=False)
        arm = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
        J = {b.name: tuple(arm.matrix_world @ b.head_local) for b in arm.data.bones}
        m = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.vertices))
        vs = m.data.vertices
        some = range(0, len(vs), max(1, len(vs) // 500))          # (to find which way the dump's axes run)
        json.dump({"J": J, "S": [tuple(m.matrix_world @ vs[i].co) for i in some]}, open(out, "w"))


try:
    import bpy  # noqa: F401
    joints()
    sys.exit(0)
except ImportError:
    pass

from concurrent.futures import ProcessPoolExecutor
import numpy as np
from scipy.spatial import cKDTree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import loose_tops as L

EXPORT = {"man": "mh0_man", "woman": "mh1_woman"}      # (the first two have names of their own)
AXES = [np.array(m, float) * 0.01 for m in (
    [[1, 0, 0], [0, 1, 0], [0, 0, 1]], [[-1, 0, 0], [0, 1, 0], [0, 0, 1]], [[1, 0, 0], [0, -1, 0], [0, 0, 1]], [[-1, 0, 0], [0, -1, 0], [0, 0, 1]],
    [[1, 0, 0], [0, 0, -1], [0, 1, 0]], [[-1, 0, 0], [0, 0, -1], [0, 1, 0]], [[1, 0, 0], [0, 0, 1], [0, 1, 0]], [[-1, 0, 0], [0, 0, 1], [0, 1, 0]])]
# a limb of ours, its joint in the export, the next joint along it
LIMBS = [("Shoulder", "clavicle", "Arm"), ("Arm", "upperarm", "ForeArm"), ("ForeArm", "lowerarm", "Hand"), ("Hand", "hand", "HandMiddle1"),
         ("UpLeg", "thigh", "Leg"), ("Leg", "calf", "Foot"), ("Foot", "foot", "ToeBase")]
THEIRS = {"Shoulder": "clavicle", "Arm": "upperarm", "ForeArm": "lowerarm", "Hand": "hand", "UpLeg": "thigh", "Leg": "calf", "Foot": "foot",
          "ToeBase": "ball", "HandMiddle1": "middle_01"}
PARENT = {"Arm": "Shoulder", "ForeArm": "Arm", "Hand": "ForeArm", "Leg": "UpLeg", "Foot": "Leg"}
WORDS = (("Hand", ("hand", "thumb", "index", "middle", "ring", "pinky", "wrist")), ("ForeArm", ("lowerarm",)), ("Arm", ("upperarm", "bicep", "tricep")),
         ("Foot", ("foot", "ball", "toe", "ankle")), ("Leg", ("calf", "knee")), ("UpLeg", ("thigh",)), ("Shoulder", ("clavicle",)))


def exports(who):
    b = who.replace("_off", "")
    names = [EXPORT[who]] if who in EXPORT else ["c_" + b + x for x in ("", "2", "3", "_u")]
    return [n for n in names if os.path.exists(f"{RAW}{n}/dcc/{n}/body.dna")]


def dumped(name):
    """joint names, places (cm), triangles, weights (vertex x joint)"""
    o = os.path.abspath(OUT + name + ".bin")
    if not os.path.exists(o):
        subprocess.run([DUMP, f"{RAW}{name}/dcc/{name}/body.dna", "0", o], capture_output=True, check=True)
    b = open(o, "rb").read()
    _, nj, nv, nl, nf = struct.unpack_from("<5I", b, 4)
    a = 24
    J = [b[a + 48 * j:a + 48 * j + 48].split(b"\0")[0].decode() for j in range(nj)]
    a += 48 * nj
    P = np.frombuffer(b, "<f4", nv * 3, a).reshape(-1, 3).astype(float)
    a += nv * 12
    at = np.frombuffer(b, "<u4", nl * 3, a).reshape(-1, 3)[:, 0]
    a += nl * 12
    T = []
    for _ in range(nf):
        n = struct.unpack_from("<I", b, a)[0]
        f = at[list(struct.unpack_from(f"<{n}I", b, a + 4))]
        a += 4 + 4 * n
        T += [[f[0], f[k], f[k + 1]] for k in range(1, n - 1)]
    W = np.zeros((nv, nj), np.float32)
    for v in range(nv):
        n = struct.unpack_from("<I", b, a)[0]
        a += 4
        for k in range(n):
            j, x = struct.unpack_from("<If", b, a + 8 * k)
            W[v, j] = x
        a += 8 * n
    return J, P, np.array(T), W


def turn(a, b):
    """the smallest turn from a to b"""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), a @ b
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K / (1 + c)


def limb_of(joint):
    side = "Left" if joint.endswith("_l") or "_l_" in joint else "Right" if joint.endswith("_r") or "_r_" in joint else ""
    return next((side + k for k, words in WORDS if side and any(x in joint for x in words)), None)


def one(who):
    head = L.read(f"{L.DIR}/mh_{who}_body_lod0.qchar")[0]
    bones = {head[16 + 60 * i:48 + 60 * i].split(b"\0")[0].decode().split(":")[-1]: np.frombuffer(head, "<f4", 3, 52 + 60 * i).astype(float)
             for i in range((len(head) - 16) // 60)}
    left = []                              # the skin his files still have
    for d in [OPT["skin"]] * ("skin" in OPT) + [L.DIR]:
        for q in glob.glob(f"{d}/mh_{who}_body*_lod0.qchar"):
            _, v, t, _ = L.read(q)
            left.append(v["p"][np.unique(t[np.floor(v["uv"][t[:, 0], 0] / 4).astype(int) == 17])])
    left = np.concatenate(left).astype(float)
    left = left[::max(1, len(left) // 4000)]
    best = None
    for name in exports(who):
        J, P, T, W = dumped(name)
        seen = json.load(open(OUT + name + ".json"))
        off = [np.median(cKDTree(P @ m.T).query(np.array(seen["S"]))[0]) for m in AXES]
        axes = AXES[int(np.argmin(off))]
        X = P @ axes.T
        game = lambda v: np.array([-v[0], v[2], v[1]])
        scale = bones["Hips"][1] / seen["J"]["pelvis"][2]
        X = np.c_[-X[:, 0], X[:, 2], X[:, 1]] * scale
        raw = {k: game(x) * scale for k, x in seen["J"].items()}
        R, at = {}, {}
        for s, l in (("Left", "_l"), ("Right", "_r")):
            for k, theirs, nxt in LIMBS:
                q = R[s + PARENT[k]] if k in PARENT else np.eye(3)
                want = bones[s + nxt] - bones[s + k]
                q = turn(q @ (raw[THEIRS[nxt] + l] - raw[theirs + l]), want) @ q
                if k == "Hand":            # (and the palm's own way round)
                    ax = want / np.linalg.norm(want)
                    a = q @ (raw["index_01" + l] - raw["pinky_01" + l])
                    b = bones[s + "HandIndex1"] - bones[s + "HandPinky1"]
                    q = turn(a - ax * (a @ ax), b - ax * (b @ ax)) @ q
                R[s + k], at[s + k] = q, (bones[s + k], raw[theirs + l])
        W = W / np.maximum(W.sum(1, keepdims=True), 1e-6)
        share = {}
        for n, j in enumerate(J):
            share[limb_of(j)] = share.get(limb_of(j), 0) + W[:, n]
        Y = np.zeros_like(X)
        for k, x in share.items():
            Y += (X if k is None else (X - at[k][1]) @ R[k].T + at[k][0]) * np.asarray(x)[:, None]
        d = cKDTree(Y).query(left)[0]
        if best is None or np.median(d) < best[0]:
            best = (np.median(d), np.percentile(d, 90), Y, T, name)
    if best is None:
        return who + ": no export"
    _, _, P, T, name = best
    face = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    mid = P[T].mean(1)
    if ((mid - np.array([0, 1.2, 0])) * face)[np.abs(mid[:, 0]) < 0.12].sum() < 0:      # (wound so that the trunk looks outward)
        T = T[:, ::-1]
    np.savez(OUT + who + ".npz", P=P, T=T)
    return "%-11s %-10s skin to body: median %.2f mm, 90 %% %.2f mm" % (who, name, best[0] * 1000, best[1] * 1000)


if __name__ == "__main__":
    want = [a for a in ARGS if not a.startswith("--")]
    who = sorted({os.path.basename(f)[3:].split("_body")[0] for f in glob.glob(f"{L.DIR}/mh_*_body*_lod0.qchar")})
    with ProcessPoolExecutor(8) as ex:
        for line in ex.map(one, [w for w in who if not want or w in want]):
            print(line, flush=True)

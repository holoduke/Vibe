"""Takes from a prompt file (text#frames#name), text only, feet cleaned: kimodo_live.py <prompts> --out <dir> --textenc <dir> --kimodo <dir> [--seeds 11,23,37]
Run with the generator's own python. The text model (8B) is never in memory as a whole: each layer is read once and put to all
prompts, so it needs about 2 GB instead of 16 and can run beside the game. The prompts' features are kept in <out>/text.pt."""
import argparse, os, sys, time
from pathlib import Path
import torch
ap = argparse.ArgumentParser()
ap.add_argument('prompts'); ap.add_argument('--out', required=True); ap.add_argument('--textenc', required=True)
ap.add_argument('--kimodo', required=True); ap.add_argument('--seeds', default='11,23,37')
ap.add_argument('--cpu', action='store_true', help='leave the graphics card alone (slower)'); ap.add_argument('--threads', type=int, default=6)
ap.add_argument('--steps', type=int, default=100)
ap.add_argument('--only', default='', help='names, comma separated')
a = ap.parse_args()
if a.cpu: os.environ['CUDA_VISIBLE_DEVICES'] = ''; torch.set_num_threads(a.threads)
sys.path[:0] = [a.kimodo, str(Path(__file__).parent)]
from kimodo.sanitize import sanitize_texts
from kimodo_text import features

takes = [l.strip().split('#') for l in open(a.prompts, encoding='utf-8') if l.strip() and not l.startswith('#')]
out = Path(a.out); out.mkdir(parents=True, exist_ok=True)
clean = {t: sanitize_texts([t])[0] for t, _, _ in takes}
F = features([clean[t] for t, _, _ in takes], out / 'text.pt', a.textenc)
dev = 'cpu' if a.cpu else 'cuda:0'
def lookup(ts):
    return torch.stack([F[t] for t in sanitize_texts(ts)]).to(dev), [1] * len(ts)
import vibe_cmp as V
from kimodo import load_model
from kimodo.tools import seed_everything
model = load_model('Kimodo-SOMA-RP-v1.2', device=dev, default_family='Kimodo', text_encoder=lookup)
only = set(filter(None, a.only.split(',')))
for seed in map(int, a.seeds.split(',')):      # (one of each first)
    for text, nf, name in takes:
        if only and name not in only: continue
        f = out / f'{name}_s{seed}.bvh'
        if f.exists(): continue
        seed_everything(seed); t0 = time.time()
        o = model(text, int(nf), num_denoising_steps=a.steps, constraint_lst=[], post_processing=True, return_numpy=True, num_samples=1)
        o = {k: (v[0] if hasattr(v, 'shape') and len(v.shape) > 0 and v.shape[0] == 1 else v) for k, v in o.items()}
        V.save_bvh(str(f), o, model.skeleton.somaskel77, model.fps); print(name, seed, f'{time.time() - t0:.1f}s', flush=True)
print('DONE')

"""Takes from a prompt file (text#frames#name), text only, feet cleaned: kimodo_live.py <prompts> --out <dir> --textenc <dir> --kimodo <dir> [--seeds 11,23,37]
Run with the generator's own python. The text model (8B) is never in memory as a whole: each layer is read once and put to all
prompts, so it needs about 2 GB instead of 16 and can run beside the game. The prompts' features are kept in <out>/text.pt."""
import argparse, os, sys, time
from pathlib import Path
from types import SimpleNamespace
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
import kimodo_encoder as E
from kimodo.model.llm2vec.llm2vec import LLM2Vec
from kimodo.sanitize import sanitize_texts
from transformers import AutoTokenizer
from transformers.models.llama.modeling_llama import LlamaRotaryEmbedding, LlamaRMSNorm

T = Path(a.textenc)
FOLDER = {E.BASE: T / 'llama3-8b-instruct', E.MNTP: T / 'mntp_adapter', E.MNTP + '-supervised': T / 'McGill-NLP/LLM2Vec-Meta-Llama-3-8B-Instruct-mntp-supervised'}


class Layered(torch.nn.Module):
    """First pass: notes the prompts' tokens. compute(): every layer once over all of them. Second pass: hands the states out."""
    def __init__(self):
        super().__init__()
        self.src = E.StreamedLlama.__new__(E.StreamedLlama); torch.nn.Module.__init__(self.src)
        s = self.src; s.root = FOLDER[E.BASE]
        import json
        s.index = json.loads((s.root / 'model.safetensors.index.json').read_text())['weight_map']
        s.config = E.LlamaConfig.from_pretrained(s.root, local_files_only=True)
        s.config._name_or_path = E.BASE; s.config._attn_implementation = 'eager'
        s.adapters = []
        for k in (E.MNTP, E.MNTP + '-supervised'):
            c = json.loads((FOLDER[k] / 'adapter_config.json').read_text())
            s.adapters.append((FOLDER[k] / 'adapter_model.safetensors', c['lora_alpha'] / c['r']))
        self.config = s.config; self.ids, self.done, kept = {}, {}, {}
        read = s.read
        def once(key, ids=None):
            if ids is not None or 'proj' not in key: return read(key, ids)
            if key not in kept: kept[key] = read(key)
            return kept[key]
        s.read = once; self.kept = kept

    def forward(self, input_ids, attention_mask, **kw):
        assert len(input_ids) == 1 and attention_mask.all()
        k = tuple(input_ids[0].tolist()); self.ids[k] = input_ids
        return SimpleNamespace(last_hidden_state=self.done.get(k, torch.zeros(1, len(k), self.config.hidden_size)))

    def compute(self):
        s = self.src
        xs = {k: s.read('model.embed_tokens.weight', i) for k, i in self.ids.items()}
        rot = {k: LlamaRotaryEmbedding(config=s.config)(x, torch.arange(x.shape[1])[None]) for k, x in xs.items()}
        for i in range(s.config.num_hidden_layers):
            L = s.layer(i)
            for k in xs: xs[k] = L(xs[k], position_embeddings=rot[k], attention_mask=None)
            self.kept.clear(); print('text layer', i, flush=True)
        n = LlamaRMSNorm(s.config.hidden_size, eps=s.config.rms_norm_eps); n.weight.copy_(s.read('model.norm.weight'))
        self.done = {k: n(x) for k, x in xs.items()}


@torch.inference_mode()
def features(texts, file):
    have = torch.load(file) if file.exists() else {}
    new = [t for t in dict.fromkeys(texts) if t not in have]
    if new:
        tok = AutoTokenizer.from_pretrained(T / 'McGill-NLP/LLM2Vec-Meta-Llama-3-8B-Instruct-mntp', local_files_only=True)
        tok.pad_token = tok.eos_token; tok.padding_side = 'left'
        m = Layered(); enc = LLM2Vec(m, tok)
        run = lambda t: enc.encode([t], batch_size=1, device='cpu', show_progress_bar=False).clone()
        for t in new: run(t)
        m.compute()
        for t in new: have[t] = run(t)
        torch.save(have, file)
    return have


takes = [l.strip().split('#') for l in open(a.prompts, encoding='utf-8') if l.strip() and not l.startswith('#')]
out = Path(a.out); out.mkdir(parents=True, exist_ok=True)
clean = {t: sanitize_texts([t])[0] for t, _, _ in takes}
F = features([clean[t] for t, _, _ in takes], out / 'text.pt')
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

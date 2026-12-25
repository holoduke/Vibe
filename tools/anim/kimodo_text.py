"""The generator's text features with little memory: the text model (8B) is never in memory as a whole. Each layer is read once and
put to all prompts (about 2 GB instead of 16). features(texts, file, textenc) keeps what it made in `file`. Used by kimodo_live.py, kimodo_tennis.py."""
from pathlib import Path
from types import SimpleNamespace
import torch
import kimodo_encoder as E
from kimodo.model.llm2vec.llm2vec import LLM2Vec
from transformers import AutoTokenizer
from transformers.models.llama.modeling_llama import LlamaRotaryEmbedding, LlamaRMSNorm

FOLDER = {}
def folders(T):
    FOLDER.update({E.BASE: T / 'llama3-8b-instruct', E.MNTP: T / 'mntp_adapter', E.MNTP + '-supervised': T / 'McGill-NLP/LLM2Vec-Meta-Llama-3-8B-Instruct-mntp-supervised'})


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
def features(texts, file, textenc):
    T = Path(textenc); folders(T)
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

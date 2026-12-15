"""CPU-only LLM2Vec for short prompts. Read one Llama projection at a time."""
from pathlib import Path
from types import SimpleNamespace
import json

import torch
from torch import nn
from torch.nn.functional import linear
from huggingface_hub import snapshot_download
from safetensors import safe_open
from transformers import AutoTokenizer, LlamaConfig
from transformers.models.llama.modeling_llama import LlamaRotaryEmbedding, LlamaRMSNorm

from kimodo.model.llm2vec.llm2vec import LLM2Vec
from kimodo.model.llm2vec.models.bidirectional_llama import ModifiedLlamaDecoderLayer
from kimodo.sanitize import sanitize_texts

BASE = 'meta-llama/Meta-Llama-3-8B-Instruct'
MNTP = 'McGill-NLP/LLM2Vec-Meta-Llama-3-8B-Instruct-mntp'


def cached(repo):
    return Path(snapshot_download(repo, local_files_only=True))


class Projection(nn.Module):
    """Apply both additive LoRA updates without materializing merged weights."""
    def __init__(self, weights, name):
        super().__init__()
        self.weights = weights
        self.name = name

    def forward(self, x):
        y = linear(x, self.weights.read('model.' + self.name + '.weight'))
        prefix = 'base_model.model.' + self.name
        for path, scale in self.weights.adapters:
            with safe_open(path, framework='pt') as f:
                a = f.get_tensor(prefix + '.lora_A.weight').float()
                b = f.get_tensor(prefix + '.lora_B.weight').float()
                y.add_(linear(linear(x, a), b), alpha=scale)
        return y


class StreamedLlama(nn.Module):
    def __init__(self):
        super().__init__()
        self.root = cached(BASE)
        self.index = json.loads((self.root / 'model.safetensors.index.json').read_text())['weight_map']
        self.config = LlamaConfig.from_pretrained(BASE, local_files_only=True)
        self.config._name_or_path = BASE
        self.config._attn_implementation = 'eager'
        self.adapters = []
        for repo in (MNTP, MNTP + '-supervised'):
            folder = cached(repo)
            cfg = json.loads((folder / 'adapter_config.json').read_text())
            if (cfg['base_model_name_or_path'] != BASE or cfg['peft_type'] != 'LORA'
                    or cfg.get('use_rslora') or cfg.get('use_dora')):
                raise ValueError(f'Unsupported adapter {repo}')
            self.adapters.append((folder / 'adapter_model.safetensors', cfg['lora_alpha'] / cfg['r']))

    def read(self, key, ids=None):
        with safe_open(self.root / self.index[key], framework='pt') as f:
            w = f.get_tensor(key)
            return (w if ids is None else w[ids]).float()

    def layer(self, i):
        # Build only the topology. Neither the 8B model nor its output head is allocated.
        with torch.device('meta'):
            block = ModifiedLlamaDecoderLayer(self.config, i)
        for group in ('self_attn', 'mlp'):
            module = getattr(block, group)
            for name, child in list(module.named_children()):
                if isinstance(child, nn.Linear):
                    setattr(module, name, Projection(self, f'layers.{i}.{group}.{name}'))
        for name in ('input_layernorm', 'post_attention_layernorm'):
            norm = getattr(block, name)
            norm.weight = nn.Parameter(self.read(f'model.layers.{i}.{name}.weight'), requires_grad=False)
        return block.eval()

    def forward(self, input_ids, attention_mask, **kwargs):
        if len(input_ids) != 1 or not attention_mask.all():
            raise ValueError('Streamed encoder expects one unpadded prompt')
        x = self.read('model.embed_tokens.weight', input_ids)
        positions = torch.arange(x.shape[1])[None]
        rotary = LlamaRotaryEmbedding(config=self.config)(x, positions)
        # LLM2Vec is bidirectional. No causal mask or generation cache.
        for i in range(self.config.num_hidden_layers):
            x = self.layer(i)(x, position_embeddings=rotary, attention_mask=None)
        norm = LlamaRMSNorm(self.config.hidden_size, eps=self.config.rms_norm_eps)
        norm.weight.copy_(self.read('model.norm.weight'))
        return SimpleNamespace(last_hidden_state=norm(x))


@torch.inference_mode()
def encode_prompts(prompts):
    tokenizer = AutoTokenizer.from_pretrained(MNTP, local_files_only=True)
    tokenizer.pad_token = tokenizer.eos_token
    tokenizer.padding_side = 'left'
    encoder = LLM2Vec(StreamedLlama(), tokenizer)
    features = {}
    for text in dict.fromkeys(sanitize_texts(prompts)):
        vec = encoder.encode([text], batch_size=1, device='cpu', show_progress_bar=False)
        if vec.shape != (1, 4096) or not torch.isfinite(vec).all() or not vec.norm():
            raise ValueError('Invalid LLM2Vec embedding')
        features[text] = vec

    def lookup(texts):
        return torch.stack([features[t] for t in texts]), [1] * len(texts)

    return lookup

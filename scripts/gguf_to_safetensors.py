#!/usr/bin/env python3
"""
Qwen3 GGUF (F16/F32) -> safetensors converter

既存の llm.asm export_weights.py を利用するため、
GGUFのテンソル名をHugging Face形式に変換する。

モデル全体をメモリに展開せず、
テンソルを分割してファイルに書き出す。
"""

import json
import struct
import shutil
import os
import time
from pathlib import Path

from gguf import GGUFReader


# ==========================================================
# 入出力設定
# ==========================================================

SOURCE = Path(
    "models/eliochat-1.7b/"
    "ElioChat-1.7B-Instruct-v3-F16.gguf"
)

BASE = Path("models/qwen3-1.7b-bf16")

DEST = Path("models/eliochat-1.7b-f16")

CHUNK_SIZE = 16 * 1024 * 1024


# ==========================================================
# GGUFモデルの読み込み
# ==========================================================

start_time = time.time()

reader = GGUFReader(str(SOURCE))

with open(BASE / "config.json", encoding="utf-8") as f:
    config = json.load(f)

dim = config["hidden_size"]
hidden_dim = config["intermediate_size"]
n_layers = config["num_hidden_layers"]
n_heads = config["num_attention_heads"]
n_kv_heads = config["num_key_value_heads"]
head_dim = config["head_dim"]
vocab_size = config["vocab_size"]

assert reader.fields["general.architecture"].contents() == "qwen3"

assert config["tie_word_embeddings"] is True


# ==========================================================
# GGUF名 -> Hugging Face名の対応定義
# ==========================================================

mapping = {
    "token_embd.weight": (
        "model.embed_tokens.weight",
        (vocab_size, dim)
    ),
    "output_norm.weight": (
        "model.norm.weight",
        (dim,)
    ),
}

layer_mapping = {
    "attn_norm.weight": (
        "input_layernorm.weight",
        (dim,)
    ),
    "ffn_norm.weight": (
        "post_attention_layernorm.weight",
        (dim,)
    ),
    "attn_q_norm.weight": (
        "self_attn.q_norm.weight",
        (head_dim,)
    ),
    "attn_k_norm.weight": (
        "self_attn.k_norm.weight",
        (head_dim,)
    ),
    "attn_q.weight": (
        "self_attn.q_proj.weight",
        (n_heads * head_dim, dim)
    ),
    "attn_k.weight": (
        "self_attn.k_proj.weight",
        (n_kv_heads * head_dim, dim)
    ),
    "attn_v.weight": (
        "self_attn.v_proj.weight",
        (n_kv_heads * head_dim, dim)
    ),
    "attn_output.weight": (
        "self_attn.o_proj.weight",
        (dim, n_heads * head_dim)
    ),
    "ffn_gate.weight": (
        "mlp.gate_proj.weight",
        (hidden_dim, dim)
    ),
    "ffn_up.weight": (
        "mlp.up_proj.weight",
        (hidden_dim, dim)
    ),
    "ffn_down.weight": (
        "mlp.down_proj.weight",
        (dim, hidden_dim)
    ),
}

for layer in range(n_layers):
    for gguf_name, (hf_name, shape) in layer_mapping.items():
        mapping[f"blk.{layer}.{gguf_name}"] = (
            f"model.layers.{layer}.{hf_name}",
            shape
        )


# ==========================================================
# テンソル構造の検証
# ==========================================================

print("=== Validating tensors ===")

tensors = {t.name: t for t in reader.tensors}

missing = set(mapping) - set(tensors)
unknown = set(tensors) - set(mapping)

if missing or unknown:
    raise RuntimeError(
        f"Missing tensors: {missing}\n"
        f"Unknown tensors: {unknown}"
    )

header = {
    "__metadata__": {"format": "pt"}
}

entries = []
offset = 0

for gguf_name, (hf_name, expected_shape) in mapping.items():

    tensor = tensors[gguf_name]
    data = tensor.data

    if tuple(data.shape) != expected_shape:
        raise ValueError(
            f"{gguf_name}: "
            f"{data.shape} != {expected_shape}"
        )

    if tensor.tensor_type.name == "F16":
        dtype = "F16"
    elif tensor.tensor_type.name == "F32":
        dtype = "F32"
    else:
        raise ValueError(
            f"Unsupported dtype: {tensor.tensor_type}"
        )

    if not data.flags.c_contiguous:
        raise ValueError(
            f"Non-contiguous tensor: {gguf_name}"
        )

    if data.dtype.str not in ("<f2", "<f4"):
        raise ValueError(
            f"Unexpected byte order: {data.dtype.str}"
        )

    size = data.nbytes

    header[hf_name] = {
        "dtype": dtype,
        "shape": list(data.shape),
        "data_offsets": [offset, offset + size]
    }

    entries.append((hf_name, tensor))
    offset += size

print(f"Validated tensors: {len(entries)}")
print(f"Weight size: {offset / 1024**3:.3f} GiB")


# ==========================================================
# safetensorsヘッダーの生成
# ==========================================================

header_bytes = json.dumps(
    header,
    ensure_ascii=False,
    separators=(",", ":")
).encode("utf-8")

header_bytes += b" " * ((-len(header_bytes)) % 8)

DEST.mkdir(parents=True, exist_ok=True)

output = DEST / "model.safetensors"
temporary = DEST / "model.safetensors.tmp"


# ==========================================================
# 重みを分割して書き出す
# ==========================================================

print("\n=== Converting tensors ===")

written = 0

with open(temporary, "wb") as f:

    f.write(struct.pack("<Q", len(header_bytes)))
    f.write(header_bytes)

    for i, (name, tensor) in enumerate(entries, 1):

        raw = memoryview(tensor.data).cast("B")

        for pos in range(0, len(raw), CHUNK_SIZE):
            f.write(raw[pos:pos + CHUNK_SIZE])

        written += len(raw)

        if i % 10 == 0 or i == len(entries):
            print(
                f"[{i:3d}/{len(entries)}] "
                f"{written / offset * 100:6.2f}% "
                f"{name}",
                flush=True
            )

        del raw

expected_size = 8 + len(header_bytes) + offset

if temporary.stat().st_size != expected_size:
    raise RuntimeError("Output file size mismatch")

os.replace(temporary, output)


# ==========================================================
# 設定ファイルとトークナイザーの準備
# ==========================================================

config["torch_dtype"] = "float16"

with open(DEST / "config.json", "w", encoding="utf-8") as f:
    json.dump(config, f, indent=2)

shutil.copy2(
    BASE / "tokenizer.json",
    DEST / "tokenizer.json"
)

print("\n=== Conversion complete ===")
print(f"Output: {output}")
print(f"Tensors: {len(entries)}")
print(f"Size: {output.stat().st_size / 1024**3:.3f} GiB")
print(f"Elapsed: {time.time() - start_time:.2f} sec")

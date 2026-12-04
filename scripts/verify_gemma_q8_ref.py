#!/usr/bin/env python3
"""Gemma ASMBIN v3 dequantized FP32 reference inference."""

import hashlib
import json
import struct
import time
from pathlib import Path

import numpy as np
import torch
from transformers import AutoTokenizer, AutoModelForCausalLM

from export_gemma_weights import HEADER, NORMS, PROJS

ROOT = Path("models/gemma-3-270m-it-bf16")
ASMBIN = Path("models/gemma-3-270m-it-q8_0.asmbin")
OUT = Path("validation/gemma-270m-q8-ref")

OUT.mkdir(parents=True, exist_ok=True)

torch.set_num_threads(4)
torch.manual_seed(0)

def align64(n):
    return (n + 63) & ~63

# Load the original architecture in FP32.
print("Loading Gemma architecture...", flush=True)

tokenizer = AutoTokenizer.from_pretrained(
    ROOT, local_files_only=True
)

model = AutoModelForCausalLM.from_pretrained(
    ROOT,
    torch_dtype=torch.float32,
    attn_implementation="eager",
    local_files_only=True
).eval()

params = dict(model.named_parameters())
loaded = set()

assert (
    model.get_input_embeddings().weight.data_ptr()
    == model.get_output_embeddings().weight.data_ptr()
), "Embedding weights are not tied"

with ASMBIN.open("rb") as f:

    digest = hashlib.file_digest(f, "sha256").hexdigest()
    f.seek(0)

    h = HEADER.unpack(f.read(128))

    assert h[0] == b"ASML"
    assert h[1] == 3
    assert h[2:10] == (
        640, 2048, 18, 4, 1, 256, 262144, 2048
    )
    assert h[22:] == (2, 512, 10000.0, 6)

    ot, oe, ol, stride, of, size = h[16:22]

    assert size == ASMBIN.stat().st_size
    assert of == ol + 18 * stride

    def read_at(offset, size):
        f.seek(offset)
        data = f.read(size)
        assert len(data) == size
        return data

    # Confirm the tokenizer matches the ASMBIN payload.
    tok_size = struct.unpack(
        "<Q", read_at(ot, 8)
    )[0]

    assert read_at(ot + 8, tok_size) == (
        ROOT / "tokenizer.json"
    ).read_bytes()

    def load_norm(name, offset):
        p = params[name]

        x = np.frombuffer(
            read_at(offset, p.numel() * 4),
            dtype="<f4"
        ).copy()

        assert np.isfinite(x).all()

        p.copy_(torch.from_numpy(x).reshape(p.shape))
        loaded.add(name)

        return offset + p.numel() * 4

    def load_matrix(name, offset):
        p = params[name]
        rows, cols = p.shape

        assert cols % 32 == 0

        row_bytes = cols + cols // 16
        blocks = cols // 32

        # Restore only 1024 rows at a time.
        for start in range(0, rows, 1024):

            count = min(1024, rows - start)

            packed = np.frombuffer(
                read_at(
                    offset + start * row_bytes,
                    count * row_bytes
                ),
                dtype=np.uint8
            ).reshape(count, row_bytes)

            q = packed[:, :cols].view(
                np.int8
            ).reshape(count, blocks, 32)

            scales = np.ascontiguousarray(
                packed[:, cols:]
            ).view("<f2").astype(np.float32)

            restored = (
                q.astype(np.float32)
                * scales[:, :, None]
            ).reshape(count, cols)

            assert np.isfinite(restored).all()

            p[start:start + count].copy_(
                torch.from_numpy(restored)
            )

        loaded.add(name)

        return offset + rows * row_bytes

    with torch.no_grad():

        end = load_matrix(
            "model.embed_tokens.weight", oe
        )

        assert align64(end) == ol
        print("[PASS] Embedding restored", flush=True)

        for i in range(18):

            start = ol + i * stride
            pos = start
            prefix = f"model.layers.{i}."

            for name in NORMS:
                pos = load_norm(
                    prefix + name + ".weight", pos
                )

            for name in PROJS:
                pos = load_matrix(
                    prefix + name + ".weight",
                    align64(pos)
                )

            assert align64(pos) == start + stride

            print(
                f"[PASS] Layer {i + 1}/18 restored",
                flush=True
            )

        end = load_norm("model.norm.weight", of)

        assert align64(end) == size

assert loaded == set(params)
assert len(loaded) == 236

print("[PASS] All 236 tensors restored")
print("ASMBIN SHA256:", digest)

# Capture intermediate outputs for later kernel validation.
captures = {}
handles = []

def capture(name):
    def hook(module, inputs, output):

        if isinstance(output, (tuple, list)):
            output = output[0]

        if torch.is_tensor(output):
            captures[name] = (
                output.detach()
                .float()
                .cpu()
                .numpy()
                .copy()
            )

    return hook

for name, module in model.named_modules():

    if (
        name == "model.embed_tokens"
        or name == "model.norm"
        or name.startswith("model.layers.")
    ):
        handles.append(
            module.register_forward_hook(capture(name))
        )

prompts = {
    "hello": "こんにちは",
    "chirashi": "ちらし寿司の作り方を教えてください。"
}

reference = {
    "model": "Gemma 3 270M IT",
    "asmbin_sha256": digest,
    "weight_format": "Q8_0 FP16 scales",
    "compute_dtype": "float32",
    "attention": "eager",
    "use_cache": False,
    "steps": 4,
    "cases": {}
}

try:
    with torch.inference_mode():

        for case, prompt in prompts.items():

            text = tokenizer.apply_chat_template(
                [{"role": "user", "content": prompt}],
                tokenize=False,
                add_generation_prompt=True
            )

            ids = tokenizer(
                text,
                add_special_tokens=False,
                return_tensors="pt"
            ).input_ids

            prompt_ids = ids[0].tolist()
            generated = []
            steps = []

            print("\n===", case, "===")
            print("PROMPT_TOKENS:", prompt_ids)

            for step in range(4):

                captures.clear()
                t0 = time.perf_counter()

                output = model(
                    input_ids=ids,
                    use_cache=False
                )

                logits = output.logits[0, -1].float()

                assert torch.isfinite(logits).all()

                values, indices = torch.topk(logits, 10)

                token = int(torch.argmax(logits))
                elapsed = time.perf_counter() - t0

                filename = f"{case}-step{step:02d}.npz"

                np.savez(
                    OUT / filename,
                    **captures,
                    logits=logits.cpu().numpy(),
                    input_ids=ids.cpu().numpy()
                )

                steps.append({
                    "step": step,
                    "next_token": token,
                    "top10_ids": indices.tolist(),
                    "top10_logits": values.tolist(),
                    "top1_margin": float(
                        values[0] - values[1]
                    ),
                    "trace_file": filename
                })

                generated.append(token)

                print(
                    f"STEP {step}: "
                    f"token={token} "
                    f"logit={float(logits[token]):.8f} "
                    f"margin={float(values[0]-values[1]):.8f} "
                    f"time={elapsed:.3f}s",
                    flush=True
                )

                ids = torch.cat(
                    [ids, torch.tensor([[token]])],
                    dim=1
                )

                if token in (1, 106):
                    break

            decoded = tokenizer.decode(
                generated,
                skip_special_tokens=False
            )

            reference["cases"][case] = {
                "prompt": prompt,
                "prompt_ids": prompt_ids,
                "generated_ids": generated,
                "decoded": decoded,
                "steps": steps
            }

            print("GEN_TOKENS:", generated)
            print("TEXT:", decoded)

finally:
    for handle in handles:
        handle.remove()

(OUT / "reference.json").write_text(
    json.dumps(
        reference,
        ensure_ascii=False,
        indent=2
    ),
    encoding="utf-8"
)

print("\n[PASS] Gemma Q8_0 reference completed")
print("Output:", OUT)

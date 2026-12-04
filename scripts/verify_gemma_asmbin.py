"""Validate Gemma ASMBIN v3 against original BF16 weights."""

import argparse
import json
import struct
import hashlib
from pathlib import Path

import numpy as np
from safetensors import safe_open

parser=argparse.ArgumentParser()
parser.add_argument('--model-dir',type=Path,default=Path('models/gemma-3-270m-it-bf16'))
parser.add_argument('--model',type=Path,default=Path('models/gemma-3-270m-it-q8_0.asmbin'))
args=parser.parse_args(); ROOT=args.model_dir; MODEL=args.model
cfg=json.loads((ROOT/'config.json').read_text()); d=cfg['hidden_size']; hdim=cfg['intermediate_size']; layers=cfg['num_hidden_layers']
assert (d,hdim,layers) in ((640,2048,18),(1152,6912,26))

HEADER = struct.Struct("<4s9I2f4I6Q2IfI")

NORMS = [
    ("input_layernorm", d),
    ("self_attn.q_norm", 256),
    ("self_attn.k_norm", 256),
    ("post_attention_layernorm", d),
    ("pre_feedforward_layernorm", d),
    ("post_feedforward_layernorm", d),
]

MATRICES = [
    ("self_attn.q_proj", 1024, d),
    ("self_attn.k_proj", 256, d),
    ("self_attn.v_proj", 256, d),
    ("self_attn.o_proj", d, 1024),
    ("mlp.gate_proj", hdim, d),
    ("mlp.up_proj", hdim, d),
    ("mlp.down_proj", d, hdim),
]

def align64(n):
    return (n + 63) & ~63

matrix_count = 0
norm_count = 0
max_error = 0.0
sum_squared_error = 0.0
sum_squared_weight = 0.0

with MODEL.open("rb") as f, safe_open(
    str(ROOT / "model.safetensors"),
    framework="pt",
    device="cpu"
) as src:

    def read_at(offset, size):
        f.seek(offset)
        data = f.read(size)
        assert len(data) == size, "Unexpected EOF"
        return data

    def check_padding(start, end):
        assert end >= start
        assert not any(read_at(start, end - start))

    def check_norm(name, offset, size):
        global norm_count

        actual = np.frombuffer(
            read_at(offset, size * 4),
            dtype="<f4"
        )

        expected = src.get_tensor(name).float().numpy()

        assert actual.shape == expected.shape
        assert np.isfinite(actual).all()
        assert np.array_equal(actual, expected), name

        norm_count += 1

        return offset + size * 4

    def check_matrix(name, offset, rows, cols):
        global matrix_count, max_error
        global sum_squared_error, sum_squared_weight

        row_bytes = cols + cols // 16
        blocks = cols // 32
        tensor = src.get_slice(name)

        assert tuple(tensor.get_shape()) == (rows, cols)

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

            scale = np.ascontiguousarray(
                packed[:, cols:]
            ).view("<f2").astype(np.float32)

            assert np.isfinite(scale).all(), name
            assert (scale >= 0).all(), name
            assert (q >= -127).all(), name

            expected = tensor[
                start:start + count
            ].float().numpy().reshape(
                count, blocks, 32
            )

            # Independently calculate expected FP16 scales.
            expected_scale = (
                np.max(np.abs(expected), axis=2) / 127.0
            ).astype(np.float16).astype(np.float32)

            assert np.array_equal(
                scale, expected_scale
            ), name + ": scale mismatch"

            inverse = np.divide(
                np.float32(1.0),
                scale,
                out=np.zeros_like(scale),
                where=scale > 0
            )

            expected_q = np.clip(
                np.rint(expected * inverse[:, :, None]),
                -127, 127
            ).astype(np.int8)

            assert np.array_equal(
                q, expected_q
            ), name + ": quantization mismatch"

            restored = q.astype(
                np.float32
            ) * scale[:, :, None]

            error = restored - expected

            max_error = max(
                max_error,
                float(np.max(np.abs(error)))
            )

            sum_squared_error += float(
                np.sum(error * error, dtype=np.float64)
            )

            sum_squared_weight += float(
                np.sum(
                    expected * expected,
                    dtype=np.float64
                )
            )

        matrix_count += 1

        return offset + rows * row_bytes

    # Header
    h = HEADER.unpack(read_at(0, 128))

    cfg = json.loads(
        (ROOT / "config.json").read_text()
    )

    assert h[0] == b"ASML"
    assert h[1] == 3
    assert h[2:10] == (
        d, hdim, layers, 4, 1, 256, 262144, 2048
    )

    assert h[10] == float(
        np.float32(cfg["rms_norm_eps"])
    )

    assert h[11] == cfg["rope_theta"]
    assert h[12:16] == (1, 106, 0, 7)
    assert h[22:] == (2, 512, 10000.0, 6)

    ot, oe, ol, stride, of, size = h[16:22]

    assert size == MODEL.stat().st_size
    assert ot == 128
    assert ot < oe < ol < of < size
    assert all(x % 64 == 0 for x in h[16:22])
    assert of == ol + stride * layers

    print("[PASS] Header and section layout")

    # Tokenizer
    length = struct.unpack(
        "<Q", read_at(ot, 8)
    )[0]

    original = (ROOT / "tokenizer.json").read_bytes()

    assert length == len(original)
    assert oe == align64(ot + 8 + length)
    assert read_at(ot + 8, length) == original

    check_padding(ot + 8 + length, oe)

    print("[PASS] Tokenizer exact match")

    # Embedding
    end = check_matrix(
        "model.embed_tokens.weight",
        oe, 262144, d
    )

    assert align64(end) == ol
    check_padding(end, ol)

    print("[PASS] Embedding")

    # Transformer layers
    for i in range(layers):

        start = ol + i * stride
        pos = start
        prefix = f"model.layers.{i}."

        for name, dim in NORMS:
            pos = check_norm(
                prefix + name + ".weight",
                pos, dim
            )

        for name, rows, cols in MATRICES:
            aligned = align64(pos)
            check_padding(pos, aligned)

            pos = check_matrix(
                prefix + name + ".weight",
                aligned, rows, cols
            )

        assert align64(pos) == start + stride
        check_padding(pos, start + stride)

        print(f"[PASS] Layer {i + 1}/{layers}")

    # Final normalization
    end = check_norm("model.norm.weight", of, d)

    assert align64(end) == size
    check_padding(end, size)

    print("[PASS] Final RMSNorm")

assert matrix_count == 1+7*layers
assert norm_count == 1+6*layers

relative_rmse = np.sqrt(
    sum_squared_error / sum_squared_weight
)

with MODEL.open("rb") as f:
    digest = hashlib.file_digest(f, "sha256").hexdigest()

print("\n=== Validation Summary ===")
print("Matrices      :", matrix_count)
print("Norms         :", norm_count)
print("Total tensors :", matrix_count + norm_count)
print("Max abs error :", max_error)
print("Relative RMSE :", relative_rmse)
print("SHA256        :", digest)
print("[PASS] ASMBIN v3 validation completed")

"""
Gemma 3 270M IT numerical reference trace.

Project: asm-llm OS Extended
Bears Education Lab.
"""

import json
import time
from pathlib import Path

import numpy as np
import torch
import transformers

from transformers import (
    AutoTokenizer,
    AutoModelForCausalLM
)

MODEL_PATH = "models/gemma-3-270m-it-bf16"
OUTPUT_DIR = Path("validation/gemma-270m-fp32")
GENERATE_TOKENS = 4

torch.set_num_threads(4)
torch.manual_seed(0)

OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

print("=== Gemma Numerical Reference ===")
print("PyTorch      :", torch.__version__)
print("Transformers :", transformers.__version__)

# モデルとトークナイザーの読み込み
tokenizer = AutoTokenizer.from_pretrained(
    MODEL_PATH,
    local_files_only=True
)

model = AutoModelForCausalLM.from_pretrained(
    MODEL_PATH,
    torch_dtype=torch.float32,
    attn_implementation="eager",
    local_files_only=True
)

model.eval()

print("Model loaded")
print("Model dtype:", next(model.parameters()).dtype)

# 中間計算結果の保存領域
trace = {}
hooks = []


def make_hook(name):
    """モジュールの出力をFP32で保存する。"""

    def hook(module, inputs, output):

        if isinstance(output, (tuple, list)):
            output = output[0]

        if isinstance(output, torch.Tensor):
            trace[name] = (
                output.detach()
                .float()
                .cpu()
                .numpy()
                .copy()
            )

    return hook


# 検証対象のモジュールにフックを登録
targets = [
    "input_layernorm",
    "post_attention_layernorm",
    "pre_feedforward_layernorm",
    "post_feedforward_layernorm",
    "q_proj",
    "k_proj",
    "v_proj",
    "q_norm",
    "k_norm",
    "o_proj",
    "self_attn",
    "gate_proj",
    "up_proj",
    "down_proj",
    "mlp"
]

for name, module in model.named_modules():

    parts = name.split(".")

    is_layer = (
        len(parts) == 3
        and parts[0] == "model"
        and parts[1] == "layers"
        and parts[2].isdigit()
    )

    if (
        name == "model.embed_tokens"
        or name == "model.norm"
        or is_layer
        or parts[-1] in targets
    ):
        hooks.append(
            module.register_forward_hook(
                make_hook(name)
            )
        )

print("Registered hooks:", len(hooks))

# 検証条件の記録
metadata = {
    "model": MODEL_PATH,
    "torch": torch.__version__,
    "transformers": transformers.__version__,
    "dtype": "float32",
    "attention": "eager",
    "sampling": "greedy",
    "use_cache": False,
    "tests": []
}


def run_test(name, prompt):
    """各生成ステップの計算結果を保存する。"""

    print("\n" + "=" * 60)
    print("TEST  :", name)
    print("PROMPT:", prompt)

    text = tokenizer.apply_chat_template(
        [{"role": "user", "content": prompt}],
        tokenize=False,
        add_generation_prompt=True
    )

    ids = tokenizer(
        text,
        add_special_tokens=False,
        return_tensors="pt"
    )["input_ids"]

    prompt_ids = ids[0].tolist()
    generated = []

    print("PROMPT_TOKENS:", prompt_ids)

    test_info = {
        "name": name,
        "prompt": prompt,
        "chat_template": text,
        "prompt_tokens": prompt_ids,
        "steps": []
    }

    for step in range(GENERATE_TOKENS):

        trace.clear()

        start = time.perf_counter()

        # KVキャッシュを使わず全入力を再計算
        with torch.inference_mode():
            result = model(
                input_ids=ids,
                use_cache=False
            )

        logits = result.logits[0, -1].float()

        # 上位10トークンの取得
        values, indices = torch.topk(logits, 10)

        next_token = int(torch.argmax(logits).item())

        trace["logits"] = logits.cpu().numpy().copy()
        trace["input_ids"] = ids.cpu().numpy().copy()

        filename = f"{name}_step{step:02d}.npz"

        # 全中間計算結果を保存
        np.savez(
            OUTPUT_DIR / filename,
            **trace
        )

        elapsed = time.perf_counter() - start

        print(f"\nSTEP {step}")
        print("Position :", ids.shape[1] - 1)
        print("Next ID  :", next_token)
        print("Token    :", repr(
            tokenizer.decode([next_token])
        ))
        print("Arrays   :", len(trace))
        print("Elapsed  :", round(elapsed, 3), "sec")
        print("Saved    :", filename)

        top10 = []

        for index, value in zip(
            indices.tolist(),
            values.tolist()
        ):
            token = tokenizer.decode([index])

            print(
                f"  {index:7d} "
                f"{value:12.6f} "
                f"{repr(token)}"
            )

            top10.append({
                "id": index,
                "token": token,
                "logit": value
            })

        test_info["steps"].append({
            "step": step,
            "position": ids.shape[1] - 1,
            "next_token": next_token,
            "top10": top10,
            "file": filename
        })

        generated.append(next_token)

        ids = torch.cat(
            [
                ids,
                torch.tensor(
                    [[next_token]],
                    dtype=torch.long
                )
            ],
            dim=1
        )

        if next_token in [1, 106]:
            break

    test_info["generated_tokens"] = generated

    metadata["tests"].append(test_info)

    print("\nGEN_TOKENS:", generated)
    print("TEXT:", repr(tokenizer.decode(generated)))


# テストケース
run_test("hello", "こんにちは")

run_test(
    "chirashi",
    "ちらし寿司の作り方を教えてください。"
)

# 検証条件と結果をJSONで保存
with open(
    OUTPUT_DIR / "reference.json",
    "w",
    encoding="utf-8"
) as f:
    json.dump(
        metadata,
        f,
        ensure_ascii=False,
        indent=2
    )

# フックの解除
for hook in hooks:
    hook.remove()

print("\n=== Reference Trace Completed ===")
print("Output:", OUTPUT_DIR)

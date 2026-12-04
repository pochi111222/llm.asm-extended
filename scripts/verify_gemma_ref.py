"""
Gemma 3 270M IT reference inference test.

Project: asm-llm OS Extended
Bears Education Lab.
"""

import time
import torch
import transformers

from transformers import AutoTokenizer, AutoModelForCausalLM

MODEL_PATH = "models/gemma-3-270m-it-bf16"
MAX_NEW_TOKENS = 1024

# CPU実行環境の設定
torch.set_num_threads(4)
torch.manual_seed(0)

print("=== Gemma Reference Inference ===")
print("PyTorch      :", torch.__version__)
print("Transformers :", transformers.__version__)
print("CPU threads  :", torch.get_num_threads())

# トークナイザーの読み込み
print("\nLoading tokenizer...", flush=True)

tokenizer = AutoTokenizer.from_pretrained(
    MODEL_PATH,
    local_files_only=True
)

# モデルの読み込み
# 量子化せずFP32で参照推論を行う
print("Loading model...", flush=True)

start = time.perf_counter()

model = AutoModelForCausalLM.from_pretrained(
    MODEL_PATH,
    torch_dtype=torch.float32,
    attn_implementation="eager",
    local_files_only=True
)

model.eval()

print(f"Model loaded: {time.perf_counter() - start:.3f} sec")
print("Model dtype :", next(model.parameters()).dtype)
print("Parameters  :", sum(p.numel() for p in model.parameters()))

# Embeddingと出力層の重み共有を確認
tied = (
    model.get_input_embeddings().weight.data_ptr()
    == model.get_output_embeddings().weight.data_ptr()
)

print("Tied weights:", tied)

# 特殊トークンの確認
print("\n=== Special Tokens ===")

for token in [
    "<pad>",
    "<bos>",
    "<eos>",
    "<start_of_turn>",
    "<end_of_turn>"
]:
    print(token, ":", tokenizer.convert_tokens_to_ids(token))


def run_test(prompt):
    """独立した会話として参照推論を実行する。"""

    print("\n" + "=" * 60)
    print("PROMPT:", prompt)
    print("=" * 60)

    messages = [
        {"role": "user", "content": prompt}
    ]

    # Gemma公式チャットテンプレートの適用
    text = tokenizer.apply_chat_template(
        messages,
        tokenize=False,
        add_generation_prompt=True
    )

    print("CHAT_TEMPLATE:", repr(text))

    inputs = tokenizer(
        text,
        add_special_tokens=False,
        return_tensors="pt"
    )

    input_ids = inputs["input_ids"]
    prompt_len = input_ids.shape[1]

    print("PROMPT_TOKENS:",
          ",".join(map(str, input_ids[0].tolist())))

    print("Prompt length:", prompt_len)

    # Greedyによる参照推論
    print("Generating...", flush=True)

    start = time.perf_counter()

    with torch.inference_mode():
        output = model.generate(
            **inputs,
            max_new_tokens=MAX_NEW_TOKENS,
            do_sample=False,
            top_k=None,
            top_p=None,
            use_cache=True,
            eos_token_id=[1, 106],
            pad_token_id=0
        )

    elapsed = time.perf_counter() - start

    generated = output[0, prompt_len:]
    count = generated.numel()

    print("\n=== Response ===")

    print(tokenizer.decode(
        generated,
        skip_special_tokens=True
    ))

    print("\nGEN_TOKENS:",
          ",".join(map(str, generated.tolist())))

    print("\n=== Statistics ===")
    print("Prompt tokens   :", prompt_len)
    print("Generated tokens:", count)
    print(f"Elapsed         : {elapsed:.3f} sec")
    print(f"Effective speed : {count / elapsed:.2f} tok/s")


# テスト1：日本語による挨拶
run_test("こんにちは")

# テスト2：Chirashi Sushi Benchmark
run_test("ちらし寿司の作り方を教えてください。")

print("\n=== Reference Test Completed ===")

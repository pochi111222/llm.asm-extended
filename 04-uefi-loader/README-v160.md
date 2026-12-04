# asm-llm OS Extended v1.6.0

Local release candidate (STEP202). Gemma3 270M IT and 1B IT Q8_0 share the shape-aware ASMBIN v3 runtime; Qwen3 retains its existing ASMBIN inference path. One model per boot, context 2048, generation limit 1024, selectable 1–4 cores, default 1. APs wake for inference and park afterward. GUI v0.2.3 unchanged. Normal boot skips extended selftests. STEP202 changes version strings and documentation only; build defaults were already zero.

See BUILD-v160.md and VALIDATION-v160.md. No weights distributed. Physical hardware, ARM64, other Gemma shapes and independent Hugging Face numerical equivalence remain unverified. The v1.3.0 numerical compatibility discussion remains applicable: FP32/FP64 rounding and activation quantization can change logits and selected token IDs; native reproducibility is not proof of response quality.

The inference engine has been tested. The recipe has not.

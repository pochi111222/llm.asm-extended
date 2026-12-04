# asm-llm OS Extended v1.5.0

Local release candidate (STEP195), based on validated STEP193/194. UEFI x86-64, Qwen3-1.7B Q8_0 and Gemma3-270M-IT Q8_0. One model per boot, context 2048, generation limit 1024. Both architectures support `/cores 1` through `/cores 4` (limited by online CPUs), default 1. Gemma parallelizes prequantized matrix rows, LM head and independent attention heads. Quantization is shared; attention workers use 8 KiB stack scratch, not additional heap allocations. APs wake once per inference turn and park afterward. BSP UART polling remains. Native host replay remains single-core. GUI v0.2.3 unchanged.

Normal boot skips extended tests; essential initialization and checks remain. GEMMA_SMP_TEST=1 enables the STEP193 regression. See BUILD-v150.md and VALIDATION-v150.md. No inference arithmetic changes in STEP195.

Only these model shapes and VMware configuration have been validated. Physical hardware, ARM64, larger models, full cached-versus-recomputed multi-turn equivalence and independent HF numerical equivalence remain unverified. See v1.3.0 validation for FP32/FP64 and quantization differences. No model weights included.

The inference engine has been tested. The recipe has not.

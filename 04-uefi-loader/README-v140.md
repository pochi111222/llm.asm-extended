# asm-llm OS Extended v1.4.0

Release candidate for local validation (STEP190). Qwen3-1.7B Q8_0 ASMBIN v2 and Gemma3-270M-IT Q8_0 ASMBIN v3 share the UEFI loader. Model architecture is selected from the header at boot; one model per boot. Gemma uses one core, Qwen supports 1–4 cores. Context 2048, generation limit 1024. No model weights included.

Gemma: BPE tokenizer with byte fallback, chat template, UTF-8 input, conversation history and common-prefix KV reuse. `/clear`, `/mem`, `/trace`, `/notrace`, `/cores`, `/halt`, `/help`. Qwen retains existing commands and SMP. Windows serial GUI v0.2.3 supports both architectures, persistent pipe settings and display log clearing.

APs are parked between inference sessions and only requested cores wake for Qwen inference. BSP UART polling remains. No change to the inference arithmetic in STEP190. Normal boot omits extended diagnostic vectors; essential initialization, bounds, checksums and CPU instruction checks remain. AP readiness is published after interrupt initialization to avoid racing the first park operation when mailbox tests are omitted.

Limitations: only the two specified model shapes validated; Gemma SMP, larger models, ARM64, physical hardware and full cached-versus-recomputed multi-turn numerical equivalence remain future work. Generated recipes are not reliable. The inference engine has been tested. The recipe has not.

# v0.6.1 — BIOS / UEFI token regression
Diagnostic-only update to v0.6.0. `/trace` enables decimal PROMPT_TOKENS and GEN_TOKENS CSV output matching the BIOS print_tokens=1 option. `/notrace` disables it (default off). `/clear` does not change trace or think mode. TRACE_START_POS and TRACE_THINK are hexadecimal; PREFILL_LOGITS_FNV1A64 hashes the raw FP32 logits after prefill. The existing generation algorithm and model are unchanged. The generation buffer is the existing CTX_BUF_GEN (8192 tokens, generation capped at 1024).

BIOS: make -B os FAST_Q8=1; make os-check; make os-iso FAST_Q8=1 MODEL=models/qwen3-1.7b-q8_0.asmbin CMDLINE='ctx=2048 max_tokens=1024 print_tokens=1'
UEFI: bash 04-uefi-loader/build.sh
On both: /nothink, /clear, こんにちは, /clear, ちらし寿司の作り方を教えてください。 Enable /trace on UEFI before testing. Compare prompt CSV first, then generation CSV. BIOS does not currently emit prefill logits hash; a further diagnostic patch may be needed if identical prompts diverge. Do not use these runs for performance comparisons.

Validation: C compilation, EFI link, shell syntax checked. NASM unavailable in build-check environment; final ELF link, ISO and VM execution untested.

# Extended v0.6.5
UEFI only. Existing NASM kernels unchanged. Default chat mode 1 core.
Boot runs four forward steps on BSP then repeats on two CPUs and compares all four logits FNV1a64 checksums. The AP must complete actual matrix jobs. Attention remains serial. The BSP quantizes once and publishes row ranges via release/acquire mailbox; no next quantization until AP completes. Timeout is fatal, never fall back while AP may still write. AP remains polling in single-core mode.

Build: bash 04-uefi-loader/build.sh
ISO: build/uefi/asm-llm-ext-v0.6.5.iso
Use existing model disk and two-vCPU UEFI VM. Send a. Expect [PASS] Dual-core forward logits bitwise checksum comparison. Chat commands: /cores, /cores 1, /cores 2. Run /trace, /nothink, /cores 1, /clear, こんにちは, /clear, ちらし寿司の作り方を教えてください。 then repeat with /cores 2. Compare prompt/generated tokens, prefill checksums, context and jobs (0 in mode 1, positive in mode 2). /mem after each. Expected 16 and 775 generated tokens, ctx 31 and 800. Timing is exploratory; repeat with /notrace for benchmarks. No AP means mode 2 unavailable. Only one AP supported.
Validation: C compilation, EFI link and shell syntax checked; NASM final link and VM not tested in author environment.

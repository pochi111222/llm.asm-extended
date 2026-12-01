# Extended v0.5.8
Apply after v0.5.7. Build with `bash 04-uefi-loader/build.sh`.
Uses the original shared/transformer.asm model_init (BARE_METAL=1, FAST_Q8=1), shared/math.asm and existing matmul.asm. Single-core dispatch follows the BIOS BSP path. No changes to shared sources. C context offsets generated from shared/constants.inc.
Diagnostic accepts the known Qwen3-1.7B v2 FP16-scale tied Q8 model shape only. Checks section bounds, initializes the original context zero-copy, allocates 471272192 bytes, verifies both 224 MiB KV caches are zero, verifies RoPE frequency ordering, and rechecks model FNV. No forward pass or tokenizer execution yet. Header checks are not a general untrusted-model validator. No individual free, SMP or XSAVE exception preservation. Keep existing model disk.
C compilation, EFI link and shell syntax checked; NASM unavailable in verification environment, final ELF link and VM boot not tested.

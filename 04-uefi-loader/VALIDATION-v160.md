# Validation v1.6.0

Development ISO evidence (STEP199–201), VMware 8 GiB, 4 vCPUs. Final STEP202 normal ISO smoke tests completed; see below.

- STEP199: Gemma 1B ASMBIN 1096157952 bytes, SHA256 2c734c0f56fdb409e47f316aa8e40db2ea63ea57448f8de29750363f73cdd05e. Export verification 340 tensors; tokenizer 335/335.
- STEP200-1: 1B eight SMP cases pass; 138/138 cross-core decisions match full-logit FNV1a64 and token IDs. Model FNV 7F963E8E6502EE2F. Arena 0x6915C80, KV 104 MiB. Greeting 10/13 input/output tokens, prefill hash 60763D5229A3A70C, decode 30.18 tok/s. Sushi 18/768, hash AC72090BA0FF7653, decode 26.60 tok/s, allocator free 0x1B209F93D unchanged.
- STEP200-2: same C/NASM engine on Linux and independent OS, 46/46 full-logit hashes, argmax and finite checks pass (14 greeting decisions including EOS, 32 sushi decisions; 12058624 logits hashed per environment). Hash equality is not direct bit comparison or independent HF equivalence.
- STEP201-1: 270M eight SMP cases pass, 138/138 cross-core decisions; prefill hashes 17C17D73833E5E3A and D0292F584204CC95; greeting 13 and sushi 957 generated tokens; allocator free 0x1E266393B unchanged. Four-core decode 107.96 and 74.74 tok/s.
- STEP201-2: Qwen 1.7B model FNV 9211CD97A9DF4B7C; greeting 13/16 and sushi 23/775 tokens, prefill hashes 7DE53DE1D7A94553 and 16B4B963A38ED86E. Sushi 90376 matmul and 22400 attention jobs, ctx 800. Four-core decode 22.66 and 19.72 tok/s. Allocator free 0x173C33500 unchanged. AP park and clear observed.

Performance is observational; host load and paging not controlled. Full old/new long-generation token and logit comparison, Qwen 0.6B regression in this release, physical hardware, independent HF numerical equivalence and extended stability remain unverified. Unchanged allocator free count is not proof of absence of all memory errors. No inference arithmetic changes in STEP202.

## Final release smoke tests

The final v1.6.0 ISO was tested in an 8 GiB, 4-vCPU
VMware UEFI guest with optional self-tests disabled.

| Model | Prefill logits FNV-1a64 | Prompt / generated tokens | Decode tok/s |
|---|---|---:|---:|
| Qwen3 1.7B | 7DE53DE1D7A94553 | 13 / 16 | 22.20 |
| Gemma 3 270M IT | 17C17D73833E5E3A | 10 / 13 | 122.15 |
| Gemma 3 1B IT | 60763D5229A3A70C | 10 / 13 | 22.18 |

All three models completed interactive four-core inference.
Model checksums and prefill hashes matched expected values.
Allocator free capacity remained unchanged during inference.
APs returned to the idle state after generation.

The final /clear operation was recorded for Qwen3 and Gemma 270M.
For Gemma 1B it was verified during development, but the final
release log does not include a post-generation /clear operation.

These are individual measurements, not controlled benchmarks.
Physical hardware and official Hugging Face numerical parity
remain unverified.

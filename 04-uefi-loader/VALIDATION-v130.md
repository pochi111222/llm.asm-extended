# v1.3.0 validation / 検証記録

2026-12-02 — VMware UEFI, 8 GiB, 4 vCPUs; Gemma inference uses one core.

| Step | Result |
|---|---|
| 153–165 | Gemma 3 270M IT reference, ASMBIN v3 export; 236 tensors checked |
| 166–172 | Loader, layout and runtime arena verified |
| 173–176 | 83 numerical comparisons passed: embedding, norm, QKV, RoPE, attention, MLP; synthetic sliding-window boundary tests |
| 177–177c | Two-token forward; scalar FP32 RMSNorm reference reduced error; 177c passed provisional 3% criterion |
| 178 | Fixed prompts; 45/46 argmax matches, 36/46 combined passes against NumPy |
| 178a | FP32 attention/GELU approximation: 44/46 argmax, 34/46 combined passes |
| 178b | Same C/NASM runtime on Linux: 46/46 full-logit hashes, sampled bits and argmax matched; sampled RMSE zero |
| 179 | Qwen3 regression: 62 PASS markers, no FAIL markers; startup hashes across 1–4 cores and both prefill hashes match prior baseline |

Gemma uses 262144 logits per generation position. The 46 positions cover 12,058,624 logits by FNV-1a64 hashes; direct bit comparison covers 257 samples per position (including selected logit). Hash equality is not a mathematical proof of full bit equality. Replay is teacher-forced using OS tokens, not independent autoregressive generation. Guard and replay checks passed. No claim of independent algorithm correctness or official model parity.

STEP 179: Qwen3 model FNV `9211CD97A9DF4B7C`; prefill hashes `7DE53DE1D7A94553` and `16B4B963A38ED86E`; 13/16 and 23/775 input/generated tokens; final context 800/2048; 4-core decode 15.39 tok/s (uncontrolled single run). Full historical generated-token list was not directly compared. See `validation/v1.3.0-qwen-step179.txt`.

Tests were performed on dev178, before release-label-only changes. Full Gemma long-context generation, interactive tokenizer, SMP, physical hardware, and >4 GiB model input remain unverified or unimplemented as applicable.

## Final release check and optional self-test

The user reported the release-label v1.3.0 Gemma native comparison: 46/46 full-logit hashes and sample bits matched, all argmax matched, sampled RMSE zero, guard marker PASS and replay rows identical. The subsequent build-option patch preserves the generation test under `GEMMA_SELFTEST=1`; default skips it. Both new ISO variants require VM smoke testing; prior results are not new-build results.

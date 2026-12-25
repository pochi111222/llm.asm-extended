# asm-llm OS Extended v2.0.0 — ARM64 & experimental Snapdragon NPU support

Christmas release — 2026-12-25

## Highlights
- Independent ARM64 UEFI bare-metal kernel on the tested Snapdragon X1E80100 Surface.
- Experimental native CDSP/HTP initialization, memory mapping and RPC transport for the tested configuration.
- HTP matrix-vector and matrix-matrix computation, validated on physical hardware.
- Real Gemma 270M inference with bounded CPU/NPU hybrid execution: first-layer Q projections during both prefill and decode.

## Hardware acceptance
BM1031 V200 RC PASS: 4 prefill and 6 decode Q projections committed, 80 NPU tiles, 20,480 partial results checked, zero outside the verification tolerance, 235 completed RPCs, and all 11 generated token IDs identical to the CPU baseline (including the termination token). The RC used the same model and prompt for both paths. 18 prior host checks/builds passed. No claim of bitwise equality for individual floating-point operations.
The recorded counter-based timings, including verification/reference work and display overhead, were approximately CPU 0.320 s / hybrid 0.829 s for prefill, CPU 0.907 s / hybrid 1.669 s for decode. This is **not** a speedup claim or a general benchmark.

## Scope and availability
Experimental, source-only release. The remaining projections run on CPU; full NPU acceleration, arbitrary model support, long-duration qualification, complete SMP2P readiness and ARM64 TCP/IP are not claimed. The tested hardware's SMMU FSR displayed 0x400, not zero. Pre-EBS USB evidence was recovered; persistent post-EBS logging remains deferred. The original EFI was restored after testing; Secure Boot and BitLocker remained enabled.

The signed test EFI embeds device-specific OEM firmware and CDSP service binaries and is not distributed. Model weights, firmware, DSP service binaries/SDK, certificates, signing keys, private logs and hardware photographs are not included in the published artifact. Exact local dependencies must be supplied separately and legally; public source availability does not imply a standalone bootable release.

Acknowledgements: original llm.asm and the upstream contributors to the ARM64/Gemma codebase; research references include Linux v6.18, llama.cpp/ggml, Qualcomm FastRPC and book4-edge-linux (separate Linux experiments). No endorsement or official affiliation is implied. Existing LICENSE and third-party terms remain applicable. See THIRD_PARTY_NOTICES.md for the source selection and research references.

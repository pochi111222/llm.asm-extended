# STEP266 — CPU capability diagnostics and FAST microbenchmark

## Changes
- Preserve the existing mandatory x86 execution smoke test on BSP and each AP. Separate CPUID advertised features from OS-enabled state (CR0, CR4, OSXSAVE, XCR0). Require TSC explicitly in the FAST policy. Do not attempt XGETBV without OSXSAVE. BSP records its own result; APs use local snapshots and cannot overwrite it.
- `/cpu` reports BSP guest capabilities (hardware/usable), XCR0, execution test, timer frequency, online and selected logical CPUs, and current FAST-only backend. Guest CPUID is not the Surface host's native CPU information.
- `/bench` in Gemma and Qwen: synthetic 128x1024 Q8 matrix, eight repetitions on one CPU and, if selected via `/cores`, the selected number of CPUs. Includes quantization and dispatch, excludes AP transitions, serial printing, initialization and output verification. Compare every iteration bitwise against a sequential reference; check finite values. Results are elapsed ticks and aggregate microseconds. No prediction of real model throughput.
- Inference lock protects shared NASM quantized-vector scratch. Benchmark uses model scale format (Gemma FP16 or Qwen context flag). On success restores selected cores and profiling flag, parks APs, releases inference lock. The scratch contents are transient; normal matmul re-quantizes. No model weights, KV, chat history or context changes. Failure of AP transitions, dispatch or numerical invariant is fatal, with no inference lock release into uncertain AP state. Busy/unavailable timer returns without executing. No new allocation; about 149 KiB static benchmark data plus alignment.
- No change to NASM FAST arithmetic, model formats, CONFIG.INI, network, context limit or CPU count policy. COMPAT backend not implemented yet. No x2APIC or ARM native runtime here.

## Validation
`bash scripts/test_step266_host.sh` runs pure policy and mocked benchmark tests under GCC/Clang with UBSan. On x86 hosts with the required hardware/OS state it also runs the existing actual user-mode vector instruction test. ARM64 skips that native x86 smoke. Run `bash scripts/test_step264_host.sh` for the relevant CPU/configuration regression.

Host test logs and x86 freestanding four-mode compilation / kernel-runtime relocatable link logs are included. NASM, xorriso and mkfs.vfat are not available in the authoring container, so complete ISO and boot testing are not claimed. On Surface:

```bash
cd ~/baremetal/src/llm.asm-extended-gemma
set -o pipefail
EVIDENCE="$HOME/baremetal/evidence/step266"
mkdir -p "$EVIDENCE"
bash scripts/test_step266_host.sh 2>&1 | tee "$EVIDENCE/host.log" && \
UEFI_OUT_DIR=build/step266 bash 04-uefi-loader/build.sh 2>&1 | tee "$EVIDENCE/build.log"
```

Final v1.8 acceptance (deferred by agreement): check `/cpu` and `/bench` with Gemma/Qwen, `/cores 1`, `/cores 2`, `/cores 4`, and higher counts only if resources permit. Compare model inference and trace before/after diagnostic, verify `/mem`, concurrent API behavior and AP park. Record QEMU vs VMware, timer source and repeated actual model prefill/decode measurements independently of synthetic benchmark. Surface physical RAM 16 GB: usual guest 4 GiB; 8 GiB only after free memory check. Larger RAM and CPU count tests are simulations unless suitable hardware is available. Do not overwrite P0 ISO or v1.7 frozen branch.

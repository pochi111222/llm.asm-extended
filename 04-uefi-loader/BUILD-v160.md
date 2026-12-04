# Build v1.6.0 (STEP202)

Apply over STEP199 and STEP200-2. Reuse existing model disks and GUI v0.2.3. Dependencies: clang, lld, nasm, dosfstools, mtools, xorriso.

```bash
BOOT_SELFTEST=0 GEMMA_SELFTEST=0 GEMMA_SMP_TEST=0 bash 04-uefi-loader/build.sh
GEMMA_SMP_TEST=1 bash 04-uefi-loader/build.sh
BOOT_SELFTEST=1 bash 04-uefi-loader/build.sh
GEMMA_SELFTEST=1 bash 04-uefi-loader/build.sh
```

Outputs in build/uefi/: asm-llm-ext-v1.6.0.iso, -smp-test.iso, -boot-test.iso, -selftest.iso respectively (same version prefix). Build sequentially. Legacy GEMMA_SELFTEST is 270M only; use GEMMA_SMP_TEST for 1B. Do not combine GEMMA_SELFTEST and GEMMA_SMP_TEST. Normal mode still supports SMP. The historical prepare_gemma_1b_step199.sh refers to development ISO names; do not rerun it for this release.

VMware UEFI, Secure Boot off, 8 GiB, 4 vCPUs, COM1 named pipe. Normal ISO smoke test on each of Gemma 1B, 270M and Qwen 1.7B: send a, /cores 4, /trace, /mem, こんにちは, /mem, /clear. For Qwen add /nothink before greeting. Expected prefill hashes respectively 60763D5229A3A70C, 17C17D73833E5E3A, 7DE53DE1D7A94553. Check version, normal mode, AP parking and unchanged allocator free bytes. Review diff before local commit/tag ext-v1.6.0; do not push development history publicly.

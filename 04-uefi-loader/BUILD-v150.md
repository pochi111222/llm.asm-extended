# Build v1.5.0 (STEP195)

Apply the STEP195 ZIP over the tested STEP193 tree. Reuse existing model disks and GUI v0.2.3. WSL dependencies: clang, lld, nasm, dosfstools, mtools, xorriso.

```bash
bash 04-uefi-loader/build.sh
GEMMA_SMP_TEST=1 bash 04-uefi-loader/build.sh
BOOT_SELFTEST=1 bash 04-uefi-loader/build.sh
GEMMA_SELFTEST=1 bash 04-uefi-loader/build.sh
```

Outputs in build/uefi/: asm-llm-ext-v1.5.0.iso (normal), asm-llm-ext-v1.5.0-smp-test.iso (SMP regression then chat), asm-llm-ext-v1.5.0-boot-test.iso (boot diagnostics), asm-llm-ext-v1.5.0-selftest.iso (Gemma fixed-token generation vectors then halt). BOOT_SELFTEST=1 with GEMMA_SMP_TEST=1 yields -boot-test-smp-test.iso. GEMMA_SELFTEST and GEMMA_SMP_TEST cannot both be enabled. Build sequentially; intermediate files are shared. GEMMA_SMP_TEST does not disable SMP inference when zero.

VMware UEFI, Secure Boot off, 8 GiB, 4 vCPUs, COM1 named pipe. Normal ISO: attach Gemma disk, send a, verify version and GEMMA_SMP_TEST=0, then /cores 4, /trace, /mem, こんにちは, /mem, /clear. Repeat with Qwen split disk, adding /nothink before greeting. Expected prefill hashes: Gemma 17C17D73833E5E3A, Qwen 7DE53DE1D7A94553. No long generation or repeated SMP regression needed for normal-mode smoke test. After successful review, local commit and tag ext-v1.5.0; no public push.

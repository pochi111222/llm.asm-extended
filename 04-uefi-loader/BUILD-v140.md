# Build v1.4.0

Apply STEP190 ZIP over the tested STEP187 tree (dev-gemma). Do not apply directly to v1.3.0. Existing model disks are reused. WSL Ubuntu with clang, lld, nasm, dosfstools, mtools, xorriso.

```bash
bash 04-uefi-loader/build.sh
BOOT_SELFTEST=1 bash 04-uefi-loader/build.sh
GEMMA_SELFTEST=1 bash 04-uefi-loader/build.sh
```

Outputs in build/uefi/: asm-llm-ext-v1.4.0.iso (normal), asm-llm-ext-v1.4.0-boot-test.iso (extended boot diagnostics then interactive chat), asm-llm-ext-v1.4.0-selftest.iso (extended diagnostics plus Gemma fixed-token generation vectors, then halt; Qwen remains interactive). GEMMA_SELFTEST=1 implies BOOT_SELFTEST=1 unless explicitly overridden; contradictory flags are rejected. Build sequentially because intermediate files are shared.

VMware UEFI, Secure Boot disabled, 8 GiB, 4 vCPUs, COM1 named pipe. Attach one existing model disk (Gemma or Qwen), boot ISO, send lowercase a. Normal boot should show BOOT_SELFTEST=0 and v1.4.0, then asm-llm>. Check both models, /mem before and after chat, /clear, Qwen /cores 4. Boot-test image should retain all prior diagnostic PASS markers. Gemma generation selftest output can be compared using scripts/compare_gemma_step178b.py and existing native host build as in v1.3.0.

GUI source in tools/windows/; run on Windows with pywin32 or package with PyInstaller. No GitHub push: local commit and tag only after final validation.

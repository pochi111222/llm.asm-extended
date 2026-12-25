# v2.0.0 — Surface ARM64 / experimental Snapdragon HTP

Source-only snapshot of the hardware-tested BM1031 candidate. The development candidate, not this exact public tree, passed the physical test. The code snapshot is byte-preserved from the local FIX tag; the Gemma shared core is stored separately under `shared-core/` to avoid overwriting the previous public release's runtime. The public tree's portable Gemma/NPU fixture test passed after relocating this core. No new physical boot has been performed.

## Build boundary
The build script is `04-uefi-loader/arm64-surface-v200/build-probe.sh`. It requires clang (AArch64 ELF and COFF), ld.lld, lld-link, readelf, Python 3 and standard shell utilities. Supply legally obtained local dependencies matching the size and digest checks in the script; no downloads are performed. The reference build uses:
- a local public DER certificate (for the owner's trusted boot configuration);
- matched OEM CDSP and DTB firmware;
- the corresponding CDSP unsigned PD shell and STEP588 HTP service module;
- model material separately, for runtime; not part of the source snapshot.

Example **build only**, from the repository root, with independently obtained dependency paths:
```bash
cd 04-uefi-loader/arm64-surface-v200
BM_GEMMA_CORE="$PWD/shared-core" BM_NATIVE_BOOT=1 \
  bash build-probe.sh /tmp/bm-v200-build \
  /path/to/owner-public.cer /path/to/cdsp-firmware \
  /path/to/dtb-firmware /path/to/cdsp-shell /path/to/htp-module
```
The build produces an unsigned EFI incorporating local device-specific binaries. Do not deploy it unsigned or redistribute it without appropriate permissions. This source release does not include any signing key, certificate, signed EFI, firmware, DSP module, model, or USB deployment script. Do not disable Secure Boot or BitLocker. Native hardware initialization is experimental and qualified only on the recorded test configuration; the code is not a generic Surface or Qualcomm driver. Hardware testing should use appropriate independent review, backups and recovery arrangements.

## Portable source-layout smoke test
```bash
cc -std=c11 -Wall -Wextra -Werror -O2 \
  -DARM64_PORTABLE_TEST -DBM_ARM_REAL_MODEL=1 \
  -I npu -I probe/src -I shared-core tests/gemma_npu_test.c \
  probe/src/gemma_npu.c shared-core/hal/aarch64/numeric.c -lm \
  -o /tmp/bm-v200-portable-test
/tmp/bm-v200-portable-test
```
This is a host fixture with mocked tiles, not independent evidence of physical accelerator execution. The physical acceptance is summarized in RELEASE_NOTES.md. Full build of the public layout was not repeated because its external device-specific inputs are not bundled.

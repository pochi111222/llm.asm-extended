# v1.3.0 build / 構築手順

Use the existing dev-gemma working tree with STEP 178b applied. For prerequisites and Qwen disk preparation see [BUILD-v100.md](BUILD-v100.md). Models are not distributed. Accept Google's model terms before downloading.

```bash
source .venv/bin/activate
hf download google/gemma-3-270m-it --local-dir models/gemma-3-270m-it-bf16
python scripts/export_gemma_weights.py --model-dir models/gemma-3-270m-it-bf16 --out models/gemma-3-270m-it-q8_0.asmbin --max-seq-len 2048
bash 04-uefi-loader/make-gemma-model-disk.sh
bash 04-uefi-loader/build.sh
```

ISO: `build/uefi/asm-llm-ext-v1.3.0.iso`. Gemma disk: `build/uefi/gemma-model-disk-v166.vmdk`. Use UEFI, Secure Boot off, 8 GiB RAM, 4 vCPUs, COM1 named pipe. Attach only the intended model disk. Send `a`; the default Gemma build initializes the runtime and waits for power off without generating tokens. Qwen retains interactive chat. Gemma does not yet support free text input.

Optional generation validation / 生成検証版:

```bash
GEMMA_SELFTEST=1 bash 04-uefi-loader/build.sh
```

ISO: `build/uefi/asm-llm-ext-v1.3.0-selftest.iso`. Send `a`, wait for `[DONE] Gemma STEP 178; power off VM.` and save the log. The default build (`GEMMA_SELFTEST=0`) instead ends with `[READY] Gemma runtime is ready`. Builds share intermediate files; run sequentially. Qwen startup checks remain enabled in both variants.

Native comparison with a saved STEP178 log:

```bash
bash scripts/build_gemma_step178b_host.sh
python -u scripts/compare_gemma_step178b.py /path/to/gemma-step178.txt native
```

Windows terminal: see `tools/windows/README-v022.md` in the separate terminal package. Do not push the unsanitized dev-gemma history to a public repository.

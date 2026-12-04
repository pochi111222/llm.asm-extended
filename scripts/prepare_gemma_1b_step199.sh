#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
model=models/gemma-3-1b-it-q8_0.asmbin
root=models/gemma-3-1b-it-bf16
python -u scripts/check_gemma_1b_tokenizer.py
if [[ ! -f "$model" ]]; then
 python -u scripts/export_gemma_weights.py --model-dir "$root" --out "$model" --max-seq-len 2048
fi
python -u scripts/verify_gemma_asmbin.py --model-dir "$root" --model "$model"
python -u scripts/verify_gemma_tokenizer.py "$model"
GEMMA_SMP_TEST=1 bash 04-uefi-loader/build.sh
bash 04-uefi-loader/make-gemma-model-disk.sh "$model" gemma-1b-model-disk-v199
# Optional export to an external directory.
if [ -n "${EXPORT_DIR:-}" ]; then
    mkdir -p "$EXPORT_DIR"
    cp build/uefi/asm-llm-ext-v1.6.0-dev199-smp-test.iso \
       build/uefi/gemma-1b-model-disk-v199.vmdk \
       "$EXPORT_DIR/"
    sync
    sha256sum build/uefi/gemma-1b-model-disk-v199.vmdk \
       "$EXPORT_DIR/gemma-1b-model-disk-v199.vmdk"
fi

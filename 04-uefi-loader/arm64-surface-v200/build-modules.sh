#!/usr/bin/env bash
set -Eeuo pipefail
cd "$(dirname "$0")"
out=${1:?output directory outside source tree}
mkdir -p "$out"; out=$(realpath "$out")
f=(--target=aarch64-none-elf -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -O2 -I npu -I probe/src)
objs=()
for s in control icc admission pipeline pas scm load rpmh smem; do
 clang "${f[@]}" -c "npu/$s.c" -o "$out/$s.o"
 objs+=("$out/$s.o")
done
clang "${f[@]}" -c npu/scm.S -o "$out/scm-asm.o"
objs+=("$out/scm-asm.o")
ld.lld -r -o "$out/npu-modules.o" "${objs[@]}"
readelf -h -Ws "$out/npu-modules.o"
echo 'PASS build only; no physical backend, no DSP/NPU execution'

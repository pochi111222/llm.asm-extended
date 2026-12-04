#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
for cmd in nasm clang; do command -v "$cmd" >/dev/null || { echo "Missing $cmd" >&2; exit 1; }; done
out=build/gemma-step178b-host
mkdir -p "$out"
nasm -f elf64 -DFAST_Q8=1 shared/matmul.asm -o "$out/matmul.o"
nasm -f elf64 shared/math.asm -o "$out/math.o"
clang -O2 -fPIC -fno-stack-protector -mno-red-zone -mno-avx -ffreestanding -c 04-uefi-loader/gemma_runtime.c -o "$out/runtime.o"
clang -O2 -fPIC -mno-avx -I04-uefi-loader -c scripts/gemma_step178b_host.c -o "$out/bridge.o"
clang -shared -Wl,-Bsymbolic,-z,defs,-z,noexecstack -o "$out/libgemma178b.so" "$out/bridge.o" "$out/runtime.o" "$out/matmul.o" "$out/math.o"
file "$out/libgemma178b.so"

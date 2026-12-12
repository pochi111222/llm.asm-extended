#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
for t in physical_memory mmu memory_manager; do bash "scripts/test_$t.sh"; done
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -DMMU_HOST_TEST=1 -O2 -Wall -Wextra -Werror scripts/test_vm_large.c 04-uefi-loader/{memory_manager,physical_memory}.c 04-uefi-loader/hal/x86_64/mmu.c -o "$t/large"
"$t/large"
awk '$1=="%define" && $2 ~ /^(CTX_|HDR_|TOKH_)/ && $3 ~ /^[0-9]+$/ {print "#define " $2 " " $3}' shared/constants.inc > "$t/ctx_offsets.h"
for mode in 0 1; do
 clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -I"$t" -DGEMMA_SMP_TEST="$mode" -DBOOT_SELFTEST="$mode" -DGEMMA_SELFTEST=0 -c 04-uefi-loader/kernel.c -o "$t/kernel.o"
 echo "PASS: kernel C compile mode=$mode"
done

#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
awk '$1=="%define" && $2 ~ /^(CTX_|HDR_|TOKH_)/ && $3 ~ /^[0-9]+$/ {print "#define " $2 " " $3}' shared/constants.inc > "$t/ctx_offsets.h"
flags=(--target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -I"$t")
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -c 04-uefi-loader/probe.c -o "$t/probe.obj"
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o "$t/handoff.obj"
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:"$t/BOOTX64.EFI" "$t/probe.obj" "$t/handoff.obj"
file "$t/BOOTX64.EFI"
for unit in gemma_runtime gemma_tokenizer gemma_chat gemma_tokenizer_json physical_memory memory_manager hal/x86_64/mmu freestanding; do
 clang "${flags[@]}" -DGEMMA_SMP=1 -c "04-uefi-loader/$unit.c" -o "$t/${unit##*/}.o"
done
for unit in kernel_entry cpu_test ap_trampoline; do clang --target=x86_64-unknown-none-elf -c "04-uefi-loader/$unit.S" -o "$t/$unit.o"; done
variants=('0 0 0' '1 0 0' '1 1 0' '1 0 1')
if [[ $# -gt 0 ]]; then variants=("$@"); fi
for variant in "${variants[@]}"; do
 read -r boot gemma smp <<< "$variant"
 clang "${flags[@]}" -fstack-usage -DBOOT_SELFTEST="$boot" -DGEMMA_SELFTEST="$gemma" -DGEMMA_SMP_TEST="$smp" -c 04-uefi-loader/kernel.c -o "$t/kernel.o"
 ld.lld -r -o "$t/combined.rel" "$t/"*.o
 echo "Compiled C/GAS and relocatable link: BOOT=$boot GEMMA=$gemma SMP=$smp"
 size "$t/combined.rel"
 # This is a lower-bound budget for the final link, not an ELF admission test.
 read -r text data bss _ < <(size "$t/combined.rel" | tail -1)
 echo "C/GAS memory estimate=$((text+data+bss)) / 2097152; NASM and alignment still excluded"
 if (( text+data+bss > 2097152 )); then exit 1; fi
 sort -k2,2nr "$t/kernel.su" | head -5 || true
 echo 'Unresolved (NASM and linker symbols expected):'; nm -u "$t/combined.rel"
 if nm -u "$t/combined.rel" | grep -Eq ' (memcpy|memset|memmove|__.*div.*|__atomic_.*)$'; then exit 1; fi
done

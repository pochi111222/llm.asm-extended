#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
GEMMA_SMP_TEST=${GEMMA_SMP_TEST:-0}
case "$GEMMA_SMP_TEST" in 0|1) ;; *) exit 2 ;; esac
GEMMA_SELFTEST=${GEMMA_SELFTEST:-0}
BOOT_SELFTEST=${BOOT_SELFTEST:-$GEMMA_SELFTEST}
case "$BOOT_SELFTEST:$GEMMA_SELFTEST" in
  0:0) iso=build/uefi/asm-llm-ext-v1.6.0.iso ;;
  1:0) iso=build/uefi/asm-llm-ext-v1.6.0-boot-test.iso ;;
  1:1) iso=build/uefi/asm-llm-ext-v1.6.0-selftest.iso ;;
  *) echo "Invalid selftest flags (Gemma selftest requires boot selftest)" >&2; exit 2 ;;
esac
if [[ "$GEMMA_SMP_TEST" == 1 ]]; then
  if [[ "$GEMMA_SELFTEST" == 1 ]]; then echo "SMP test and generation selftest are mutually exclusive" >&2; exit 2; fi
  iso="${iso%.iso}-smp-test.iso"
fi
mkdir -p build/uefi
awk '$1=="%define" && $2 ~ /^(CTX_|HDR_|TOKH_)/ && $3 ~ /^[0-9]+$/ {print "#define " $2 " " $3}' shared/constants.inc > build/uefi/ctx_offsets.h
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -c 04-uefi-loader/probe.c -o build/uefi/probe.obj
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o build/uefi/handoff.obj
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:build/uefi/BOOTX64.EFI build/uefi/probe.obj build/uefi/handoff.obj
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -Ibuild/uefi -DGEMMA_SMP_TEST="$GEMMA_SMP_TEST" -DBOOT_SELFTEST="$BOOT_SELFTEST" -DGEMMA_SELFTEST="$GEMMA_SELFTEST" -c 04-uefi-loader/kernel.c -o build/uefi/kernel.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -Ibuild/uefi -DGEMMA_SMP=1 -c 04-uefi-loader/gemma_runtime.c -o build/uefi/gemma_runtime.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -Ibuild/uefi -c 04-uefi-loader/gemma_tokenizer.c -o build/uefi/gemma_tokenizer.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -Ibuild/uefi -c 04-uefi-loader/gemma_chat.c -o build/uefi/gemma_chat.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -Ibuild/uefi -c 04-uefi-loader/gemma_tokenizer_json.c -o build/uefi/gemma_tokenizer_json.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/kernel_entry.S -o build/uefi/kernel_entry.o
nasm -f elf64 -DFAST_Q8=1 shared/matmul.asm -o build/uefi/matmul.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/cpu_test.S -o build/uefi/cpu_test.o
nasm -f elf64 -Ishared/ -DBARE_METAL=1 -DFAST_Q8=1 shared/transformer.asm -o build/uefi/transformer.o
nasm -f elf64 shared/math.asm -o build/uefi/math.o
nasm -f elf64 -Ishared/ shared/tokenizer.asm -o build/uefi/tokenizer.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/ap_trampoline.S -o build/uefi/ap_trampoline.o
ld.lld -T 04-uefi-loader/kernel.ld -o build/uefi/KERNEL.ELF build/uefi/kernel.o build/uefi/gemma_runtime.o build/uefi/gemma_tokenizer.o build/uefi/gemma_chat.o build/uefi/gemma_tokenizer_json.o build/uefi/kernel_entry.o build/uefi/matmul.o build/uefi/cpu_test.o build/uefi/transformer.o build/uefi/math.o build/uefi/tokenizer.o build/uefi/ap_trampoline.o
file build/uefi/BOOTX64.EFI build/uefi/KERNEL.ELF
# FAT EFI boot image, then El Torito UEFI ISO
rm -f build/uefi/efiboot.img
truncate -s 16M build/uefi/efiboot.img
mkfs.vfat -F 16 build/uefi/efiboot.img
mmd -i build/uefi/efiboot.img ::/EFI ::/EFI/BOOT
mcopy -i build/uefi/efiboot.img build/uefi/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
mcopy -i build/uefi/efiboot.img build/uefi/KERNEL.ELF ::/KERNEL.ELF
mkdir -p build/uefi/iso
cp build/uefi/efiboot.img build/uefi/iso/efiboot.img
xorriso -as mkisofs -R -e efiboot.img -no-emul-boot -o "$iso" build/uefi/iso
echo "Built $iso (BOOT_SELFTEST=$BOOT_SELFTEST GEMMA_SELFTEST=$GEMMA_SELFTEST GEMMA_SMP_TEST=$GEMMA_SMP_TEST)"

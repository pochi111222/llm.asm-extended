#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/uefi
awk '$1=="%define" && $2 ~ /^(CTX_|HDR_|TOKH_)/ && $3 ~ /^[0-9]+$/ {print "#define " $2 " " $3}' shared/constants.inc > build/uefi/ctx_offsets.h
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -c 04-uefi-loader/probe.c -o build/uefi/probe.obj
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o build/uefi/handoff.obj
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:build/uefi/BOOTX64.EFI build/uefi/probe.obj build/uefi/handoff.obj
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -Ibuild/uefi -c 04-uefi-loader/kernel.c -o build/uefi/kernel.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/kernel_entry.S -o build/uefi/kernel_entry.o
nasm -f elf64 -DFAST_Q8=1 shared/matmul.asm -o build/uefi/matmul.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/cpu_test.S -o build/uefi/cpu_test.o
nasm -f elf64 -Ishared/ -DBARE_METAL=1 -DFAST_Q8=1 shared/transformer.asm -o build/uefi/transformer.o
nasm -f elf64 shared/math.asm -o build/uefi/math.o
nasm -f elf64 -Ishared/ shared/tokenizer.asm -o build/uefi/tokenizer.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/ap_trampoline.S -o build/uefi/ap_trampoline.o
ld.lld -T 04-uefi-loader/kernel.ld -o build/uefi/KERNEL.ELF build/uefi/kernel.o build/uefi/kernel_entry.o build/uefi/matmul.o build/uefi/cpu_test.o build/uefi/transformer.o build/uefi/math.o build/uefi/tokenizer.o build/uefi/ap_trampoline.o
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
xorriso -as mkisofs -R -e efiboot.img -no-emul-boot -o build/uefi/asm-llm-ext-v0.6.7.iso build/uefi/iso

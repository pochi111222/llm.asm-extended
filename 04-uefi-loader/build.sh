#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/uefi
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -c 04-uefi-loader/probe.c -o build/uefi/probe.obj
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/kernel_entry.S -o build/uefi/kernel_entry.obj
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:build/uefi/BOOTX64.EFI build/uefi/probe.obj build/uefi/kernel_entry.obj
file build/uefi/BOOTX64.EFI
# FAT EFI boot image, then El Torito UEFI ISO
rm -f build/uefi/efiboot.img
truncate -s 16M build/uefi/efiboot.img
mkfs.vfat -F 16 build/uefi/efiboot.img
mmd -i build/uefi/efiboot.img ::/EFI ::/EFI/BOOT
mcopy -i build/uefi/efiboot.img build/uefi/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
mkdir -p build/uefi/iso
cp build/uefi/efiboot.img build/uefi/iso/efiboot.img
xorriso -as mkisofs -R -e efiboot.img -no-emul-boot -o build/uefi/asm-llm-ext-v0.5.4.iso build/uefi/iso

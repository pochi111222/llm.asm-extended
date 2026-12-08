#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step257_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
# Real UEFI PE; only the ELF and ISO/FAT layout in this test are fixtures.
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -c 04-uefi-loader/probe.c -o "$t/probe.obj"
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o "$t/handoff.obj"
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:"$t/BOOTX64.EFI" "$t/probe.obj" "$t/handoff.obj"
python3 scripts/test_step257b_iso.py "$t/BOOTX64.EFI"
echo 'PASS: STEP257b cumulative host suite (no actual final ELF/ISO or VM boot)'

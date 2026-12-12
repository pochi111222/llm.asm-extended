#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for unit in boot_config config_sources; do
 cc -O2 -Wall -Wextra -Werror "scripts/test_$unit.c" -o "$t/$unit"
 "$t/$unit"
done
cc -O2 -ffunction-sections -fdata-sections scripts/test_context_layout.c 04-uefi-loader/gemma_runtime.c -Wl,--gc-sections -o "$t/context" -lm
"$t/context"
bash scripts/test_step218_host.sh
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -c 04-uefi-loader/probe.c -o "$t/probe.obj"
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o "$t/handoff.obj"
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:"$t/BOOTX64.EFI" "$t/probe.obj" "$t/handoff.obj"
echo 'PASS: UEFI PE link'
echo 'PASS: STEP225 host suite complete'

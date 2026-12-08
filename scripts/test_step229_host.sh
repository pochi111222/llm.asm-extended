#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step225_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for unit in apic tables acpi; do
 cc -O2 -fno-pie -no-pie "scripts/test_hal_$unit.c" -o "$t/$unit"
 "$t/$unit"
done
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/ap_trampoline.S -o "$t/ap.o"
python3 scripts/check_ap_layout.py "$t/ap.o"
echo 'PASS: STEP229 host suite complete'

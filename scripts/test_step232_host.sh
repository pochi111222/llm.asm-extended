#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step229_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net232.c -o "$t/net"
"$t/net"
printf '#include "04-uefi-loader/hal/x86_64/pci.h"\nunsigned probe(void){return hal_pci_read(0,0,0,0,0);}\n' | clang --target=x86_64-unknown-none-elf -ffreestanding -I. -x c -c -o "$t/pci.o" -
echo 'PASS: STEP232 host suite complete'

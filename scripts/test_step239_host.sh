#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step238_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -DMMU_HOST_TEST=1 -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net239.c 04-uefi-loader/physical_memory.c 04-uefi-loader/hal/x86_64/mmu.c -o "$t/net"
"$t/net"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/e1000_device.h
echo 'PASS: STEP239 host suite complete'

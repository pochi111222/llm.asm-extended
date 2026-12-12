#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step237_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -DMMU_HOST_TEST=1 -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net238.c 04-uefi-loader/physical_memory.c 04-uefi-loader/hal/x86_64/mmu.c -o "$t/net"
"$t/net"
echo 'PASS: STEP238 host suite complete'

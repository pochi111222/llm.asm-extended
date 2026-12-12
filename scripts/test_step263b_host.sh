#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for cc in ${CC_LIST:-gcc clang}; do
 echo "=== $cc: identity plan / MMU host tests ==="
 for test in test_step263b test_mmu test_net238; do
  "$cc" -std=c11 -DMMU_HOST_TEST=1 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all "scripts/$test.c" 04-uefi-loader/physical_memory.c 04-uefi-loader/hal/x86_64/mmu.c -o "$t/test"
  "$t/test"
 done
 done
bash scripts/test_step263a_host.sh

#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for cc in ${CC_LIST:-gcc clang}; do
 echo "=== $cc: portable memory tests ==="
 "$cc" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all scripts/test_step263a.c 04-uefi-loader/physical_memory.c -o "$t/test"
 "$t/test"
 CC="$cc" bash scripts/test_physical_memory.sh
 done

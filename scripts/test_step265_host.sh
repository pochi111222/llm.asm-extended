#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for cc in ${CC_LIST:-gcc clang}; do
 echo "=== $cc: workspace planning ==="
 "$cc" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all scripts/test_step265.c -o "$t/plan"
 "$t/plan"
 "$cc" -O2 -ffp-contract=off -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I04-uefi-loader scripts/step260/test_runtime.c 04-uefi-loader/gemma_runtime.c -pthread -lm -o "$t/runtime"
 "$t/runtime"
 "$cc" -O2 -ffunction-sections -fdata-sections scripts/test_context_layout.c 04-uefi-loader/gemma_runtime.c -Wl,--gc-sections -lm -o "$t/context"
 "$t/context"
done

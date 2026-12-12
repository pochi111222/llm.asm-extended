#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d);trap 'rm -rf "$t"' EXIT
for cc in gcc clang; do
 echo "=== $cc ==="
 flags=(-O2 -ffp-contract=off -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=undefined -I04-uefi-loader)
 "$cc" "${flags[@]}" scripts/step260/test_policy.c 04-uefi-loader/gemma_tokenizer.c -o "$t/policy"
 "$t/policy"
 "$cc" "${flags[@]}" scripts/step260/test_runtime.c 04-uefi-loader/gemma_runtime.c -pthread -lm -o "$t/runtime"
 "$t/runtime"
done
PYTHONPATH=scripts python3 -B scripts/step260/test_model.py

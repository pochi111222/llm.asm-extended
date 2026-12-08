#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step258_host.sh
t=$(mktemp -d);trap 'rm -rf "$t"' EXIT
for compiler in cc clang; do
 "$compiler" -std=c11 -O2 -Wall -Wextra -Werror scripts/test_step259.c -o "$t/test"
 "$t/test"
done

python3 scripts/test_step259_trace.py

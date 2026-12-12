#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for cc in ${CC_LIST:-gcc clang}; do
 echo "=== $cc: numeric backend ==="
 "$cc" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all scripts/test_step267.c -lm -o "$t/num"
 "$t/num"
done
bash scripts/test_step266_host.sh
bash scripts/test_step264_host.sh
python3 scripts/test_step267_trace.py
bash scripts/test_step265_host.sh

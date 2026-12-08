#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step256_host.sh
t=$(mktemp -d);trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -Wno-misleading-indentation scripts/test_step257.c -o "$t/test"
"$t/test"
python3 scripts/test_step257_tools.py
echo 'PASS: STEP257 cumulative host suite (no VM/real model)'

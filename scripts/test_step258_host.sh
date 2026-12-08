#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step257c_host.sh
t=$(mktemp -d);trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_step258.c 04-uefi-loader/physical_memory.c -o "$t/test"
"$t/test"
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_cache258b.c -o "$t/cache258b"
"$t/cache258b"
python3 scripts/test_step258_evidence.py
printf '%s\n' 'PASS: STEP258 cumulative host suite (no firmware/VM boot)'

#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step255_host.sh
t=$(mktemp -d);trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -Wno-misleading-indentation scripts/test_step255e.c 04-uefi-loader/gemma_chat.c 04-uefi-loader/physical_memory.c -o "$t/test"
"$t/test"
echo 'PASS: STEP255e host suite complete (synthetic NIC and mock inference; no real-model boot)'

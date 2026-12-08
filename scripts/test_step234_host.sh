#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step233_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net234.c 04-uefi-loader/physical_memory.c -o "$t/net"
"$t/net"
echo 'PASS: STEP234 host suite complete'

#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step239_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net240.c 04-uefi-loader/physical_memory.c -o "$t/net"
"$t/net"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/lifecycle.h
echo 'PASS: STEP240 host suite complete'

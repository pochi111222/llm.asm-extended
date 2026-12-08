#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step245_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net246.c -o "$t/address"
"$t/address"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/address.h
echo 'PASS: STEP246 host suite complete'

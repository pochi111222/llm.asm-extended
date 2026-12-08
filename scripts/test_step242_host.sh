#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step241_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_cache242.c -o "$t/cache"
"$t/cache"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/hal/x86_64/cache_read.h
echo 'PASS: STEP242 host suite complete'

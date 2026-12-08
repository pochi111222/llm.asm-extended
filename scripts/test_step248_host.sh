#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step247_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net248.c -o "$t/session"
"$t/session"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/session.h
echo 'PASS: STEP248 host suite complete'

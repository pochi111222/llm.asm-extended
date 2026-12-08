#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -std=c11 -Wall -Wextra -Werror -O2 -I04-uefi-loader scripts/test_physical_memory.c 04-uefi-loader/physical_memory.c -o "$tmp/test"
"$tmp/test"

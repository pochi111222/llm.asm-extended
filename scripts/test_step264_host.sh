#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for cc in ${CC_LIST:-gcc clang}; do
 echo "=== $cc: CPU topology / configuration / dispatch plan ==="
 for test in test_step264 test_boot_config test_config_sources; do
  "$cc" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all "scripts/$test.c" -o "$t/test"
  "$t/test"
 done
done

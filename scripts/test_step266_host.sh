#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
for cc in ${CC_LIST:-gcc clang}; do
 echo "=== $cc: CPU capability policy ==="
 "$cc" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all scripts/test_step266.c -o "$t/cpu"
 "$t/cpu"
 "$cc" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all scripts/test_step266_bench.c -o "$t/bench"
 "$t/bench"
 if [[ $(uname -m) == x86_64 ]]; then
  "$cc" -std=c11 -O2 -Wall -Wextra -Werror scripts/test_step266_vector.c 04-uefi-loader/cpu_test.S -Wl,-z,noexecstack -o "$t/vector"
  "$t/vector"
 else
  echo 'SKIP native x86 vector instruction smoke (ARM host); VM test required'
 fi
done

#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step254_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net255.c -o "$t/web"
"$t/web"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/web_api.h
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_web255b.c -o "$t/sse"
"$t/sse"
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_history255c.c -o "$t/history"
"$t/history"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/chat_history.h
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_history255d.c -o "$t/history_api"
"$t/history_api"
echo 'PASS: STEP255 host suite complete'

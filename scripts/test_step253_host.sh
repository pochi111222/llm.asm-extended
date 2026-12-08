#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step252_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net253.c -o "$t/tcp"
"$t/tcp"
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net253_extra.c -o "$t/extra"
"$t/extra"
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net253_endpoint.c -o "$t/endpoint"
"$t/endpoint"
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net253_final.c -o "$t/final"
"$t/final"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/hal/x86_64/entropy.h
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/tcp_endpoint.h
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/tcp_server.h
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net253_arp.c -o "$t/arp"
"$t/arp"
clang -target x86_64-unknown-none -ffreestanding -fsyntax-only -x c 04-uefi-loader/net/arp_cache.h
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net253_integrated.c -o "$t/integrated"
"$t/integrated"
echo 'PASS: STEP253 host suite complete'

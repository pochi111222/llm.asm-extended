#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/test_step232_host.sh
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror scripts/test_net233.c -o "$t/net"
"$t/net"
printf '#include "04-uefi-loader/net/e1000_device.h"\nint probe(struct e1000_device *d,struct e1000_io i,void *m,struct net_nic *n){return e1000_start(d,i,m,0x100000,n);}\n' | clang --target=x86_64-unknown-none-elf -ffreestanding -I. -x c -c -o "$t/net.o" -
echo 'PASS: STEP233 host suite complete'

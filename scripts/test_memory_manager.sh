#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cc -DMMU_HOST_TEST=1 -std=c11 -Wall -Wextra -Werror -O2 scripts/test_memory_manager.c 04-uefi-loader/{memory_manager,physical_memory}.c 04-uefi-loader/hal/x86_64/mmu.c -o "$t/test"
"$t/test"
clang --target=x86_64-unknown-none-elf -std=c11 -Wall -Wextra -Werror -ffreestanding -mno-red-zone -c 04-uefi-loader/memory_manager.c -o "$t/vm.o"

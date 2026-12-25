#!/usr/bin/env bash
set -euo pipefail
out=$(realpath "${1:?output dir}")
flags=(--target=aarch64-none-elf -ffreestanding -fno-builtin -mgeneral-regs-only -fno-stack-protector -O2 -I probe/src)
clang "${flags[@]}" -c probe/src/guard.S -o "$out/publish-guard.o"
clang "${flags[@]}" -c tests/publish_guard_test.c -o "$out/publish-guard-test.o"
clang --target=aarch64-none-elf -c tests/publish_guard_start.S -o "$out/publish-start.o"
ld.lld -T tests/publish_guard.ld -o "$out/publish-guard.elf" "$out"/publish-{start,guard-test,guard}.o
: > "$out/publish-guard.log"
rc=0
timeout --kill-after=5s 45s qemu-system-aarch64 -M virt,virtualization=off -accel tcg,thread=single -cpu cortex-a57 -m 128M -smp 1 -display none -monitor none -serial "file:$out/publish-guard.log" -nic none -no-reboot -semihosting-config enable=on,target=native -kernel "$out/publish-guard.elf" </dev/null || rc=$?
cat "$out/publish-guard.log"
echo "QEMU_EXIT=$rc"
test "$rc" -eq 0
grep -q '^PASS GUARDED DESTINATION WRITE ABORT' "$out/publish-guard.log"

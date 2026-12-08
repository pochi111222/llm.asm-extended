#!/usr/bin/env bash
# Verify the real linker option using a tiny standalone ELF, NOT the OS kernel.
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
cat > "$t/sample.S" <<'ASM'
.text
.globl kernel_main
kernel_main:
  retq
.data
.quad kernel_main
.bss
.space 8192
ASM
clang --target=x86_64-unknown-none-elf -c "$t/sample.S" -o "$t/sample.o"
ld.lld -T 04-uefi-loader/kernel.ld -o "$t/plain.elf" "$t/sample.o"
ld.lld --strip-all --Map="$t/sample.map" -T 04-uefi-loader/kernel.ld -o "$t/strip.elf" "$t/sample.o"
PYTHONPATH=scripts python3 - "$t/plain.elf" "$t/strip.elf" "$t/sample.map" <<'PY'
from pathlib import Path
from verify_uefi_elf import validate
import struct, sys

def load(p):
    b=Path(p).read_bytes(); validate(b)
    phoff=struct.unpack_from('<Q',b,32)[0]
    kind,flags,offset,va,pa,fs,ms,align=struct.unpack_from('<IIQQQQQQ',b,phoff)
    entry=struct.unpack_from('<Q',b,24)[0]
    return (entry,flags,va,pa,fs,ms,b[offset:offset+fs]),len(b)
a,alen=load(sys.argv[1]); b,blen=load(sys.argv[2]); assert a==b and blen<alen
assert 'kernel_main' in Path(sys.argv[3]).read_text()
print(f'PASS: real LLD strip/map on standalone test ELF; identical load bytes and entry ({alen} -> {blen} bytes)')
PY

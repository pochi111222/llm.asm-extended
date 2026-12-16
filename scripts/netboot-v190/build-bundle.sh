#!/usr/bin/env bash
# Build an experimental network EFI from the same kernel/config as a local ISO.
# Usage: build-bundle.sh input.iso output-directory
set -Eeuo pipefail
[[ $# == 2 ]] || { echo "Usage: $0 input.iso output-directory"; exit 2; }
ISO=$(realpath "$1")
mkdir -p "$2"
OUT=$(realpath "$2")
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
stage=$(mktemp -d "$OUT/.bundle.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
cd "$ROOT"
xorriso -osirrox on -indev "$ISO" -extract /efiboot.img "$stage/efiboot.img"
mcopy -i "$stage/efiboot.img" ::/KERNEL.ELF "$stage/KERNEL.ELF"
mcopy -i "$stage/efiboot.img" ::/CONFIG.INI "$stage/CONFIG.INI"
python3 scripts/verify_uefi_elf.py "$stage/KERNEL.ELF"
python3 - "$stage" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1])
with (p/'netboot_payload.h').open('w') as f:
    f.write('/* Generated; do not commit. */\n')
    for name,path,limit in [('bm19_config','CONFIG.INI',4096),('bm19_kernel','KERNEL.ELF',262144)]:
        data=(p/path).read_bytes()
        if not 0<len(data)<=limit: raise ValueError(path)
        f.write(f'static const volatile unsigned char {name}[]={{\n')
        for i in range(0,len(data),24):
            f.write(','.join(f'0x{x:02x}' for x in data[i:i+24])+',\n')
        f.write('};\n')
PY
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o "$stage/handoff.obj"
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -DBM19_NETBOOT=1 -I"$stage" -c 04-uefi-loader/probe.c -o "$stage/probe.obj"
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:"$stage/netboot.efi" "$stage/probe.obj" "$stage/handoff.obj"
python3 - "$stage" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]); pe=(p/'netboot.efi').read_bytes()
for name in ['KERNEL.ELF','CONFIG.INI']:
    if (p/name).read_bytes() not in pe: raise ValueError(name)
print('EMBEDDED PAYLOAD BYTE CHECK: PASS')
PY
file "$stage/netboot.efi"
for f in KERNEL.ELF CONFIG.INI netboot.efi; do mv "$stage/$f" "$OUT/$f"; done
(cd "$OUT" && sha256sum KERNEL.ELF CONFIG.INI netboot.efi > bundle.sha256)
echo "BUNDLE BUILD: PASS"

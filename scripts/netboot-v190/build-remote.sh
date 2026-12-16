#!/usr/bin/env bash
# Build an explicit HTTP remote CONFIG/model EFI; kernel stays embedded.
# Usage: build-remote.sh input.iso output-directory HTTP-path expected-FNV16 [server-IPv4]
set -Eeuo pipefail
[[ $# == 4 || $# == 5 ]] || { echo "Usage: $0 input.iso output-directory HTTP-path expected-FNV16 [server-IPv4]"; exit 2; }
[[ "$3" =~ ^[A-Za-z0-9_-]+$ ]] || { echo "Invalid HTTP path"; exit 2; }
REMOTE_PATH=$3
[[ "$4" =~ ^[0-9A-Fa-f]{16}$ ]] || { echo "Invalid expected FNV"; exit 2; }
EXPECTED_FNV=$4
SERVER_IP=$(/usr/bin/python3 - "${5:-192.168.190.1}" <<'PY_IP'
import ipaddress,sys
ip=ipaddress.IPv4Address(sys.argv[1])
assert not (ip.is_multicast or ip.is_unspecified or ip.is_loopback)
print(ip)
PY_IP
)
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
cat > "$stage/netboot_remote.h" <<CFG
#define BM19_MODEL_EXPECTED_FNV 0x${EXPECTED_FNV}ULL
#define BM19_HTTP_HOST "$SERVER_IP:8080"
#define BM19_CONFIG_URL L"http://$SERVER_IP:8080/$REMOTE_PATH/CONFIG.INI"
#define BM19_MODEL_URL L"http://$SERVER_IP:8080/$REMOTE_PATH/MODEL.ASMBIN"
CFG
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o "$stage/handoff.obj"
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -DBM19_NETBOOT=1 -DBM19_REMOTE_MODEL=1 -I"$stage" -c 04-uefi-loader/probe.c -o "$stage/probe.obj"
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:"$stage/netboot.efi" "$stage/probe.obj" "$stage/handoff.obj"
python3 - "$stage" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]); pe=(p/'netboot.efi').read_bytes()
for name in ['KERNEL.ELF']:
    if (p/name).read_bytes() not in pe: raise ValueError(name)
print('EMBEDDED KERNEL BYTE CHECK: PASS')
PY
file "$stage/netboot.efi"
for f in KERNEL.ELF CONFIG.INI netboot.efi; do mv "$stage/$f" "$OUT/$f"; done
(cd "$OUT" && sha256sum KERNEL.ELF CONFIG.INI netboot.efi > bundle.sha256)
echo "BUNDLE BUILD: PASS"

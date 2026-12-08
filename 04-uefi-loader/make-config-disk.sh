#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
config=${1:-04-uefi-loader/CONFIG.INI.example}
[[ -f "$config" ]] && [[ $(stat -c%s "$config") -le 4096 ]]
mkdir -p build/uefi
raw=build/uefi/config-disk.raw
vmdk=build/uefi/config-disk.vmdk
[[ ! -e "$vmdk" ]] || { echo 'Remove or rename existing config-disk.vmdk first' >&2; exit 1; }
python3 - "$raw" <<'PY2'
import struct,sys
with open(sys.argv[1],'wb') as f:
    f.truncate(17*1024**2)
    m=bytearray(512)
    struct.pack_into('<B3sB3sII',m,446,0,b'\0\2\0',0x06,b'\xfe\xff\xff',2048,32768)
    m[510:]=b'\x55\xaa';f.seek(0);f.write(m)
PY2
mformat -i "$raw@@1048576" -T 32768 -h 16 -s 32 -H 2048 -v LLMCONFIG ::
mcopy -i "$raw@@1048576" "$config" ::/CONFIG.INI
mdir -i "$raw@@1048576" ::/
qemu-img convert -f raw -O vmdk -o subformat=monolithicSparse "$raw" "$vmdk"
qemu-img info "$vmdk"

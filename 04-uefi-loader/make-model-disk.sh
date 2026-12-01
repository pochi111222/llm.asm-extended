#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
model=${1:-models/qwen3-1.7b-q8_0.asmbin}
mkdir -p build/uefi
raw=build/uefi/model-disk.raw
vmdk=build/uefi/model-disk-v052.vmdk
# FAT32の単一ファイル上限は4GiB未満。今回は1.7Bモデル専用試験。
python3 - "$model" "$raw" <<'PY'
import os,sys,struct
n=os.path.getsize(sys.argv[1])
if not 128 <= n < 2**32: raise SystemExit('FAT32 file size limit: model must be below 4 GiB')
sectors=((n+256*1024**2+511)//512+2047)//2048*2048
with open(sys.argv[2],'wb') as f:
    f.truncate((2048+sectors)*512)
    m=bytearray(512)
    struct.pack_into('<B3sB3sII',m,446,0,b'\x00\x02\x00',0x0c,b'\xfe\xff\xff',2048,sectors)
    m[510:]=b'\x55\xaa';f.seek(0);f.write(m)
print(sectors)
PY
sectors=$(( $(stat -c%s "$raw") / 512 - 2048 ))
mformat -i "$raw@@1048576" -F -T "$sectors" -h 255 -s 63 -H 2048 -v LLMMODEL ::
mcopy -i "$raw@@1048576" "$model" ::/MODEL.ASMBIN
mdir -i "$raw@@1048576" ::/
rm -f "$vmdk"
qemu-img convert -f raw -O vmdk -o subformat=monolithicSparse "$raw" "$vmdk"
qemu-img info "$vmdk"

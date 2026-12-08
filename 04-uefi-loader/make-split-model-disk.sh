#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
model=${1:-models/qwen3-1.7b-q8_0.asmbin}
mkdir -p build/uefi
raw=build/uefi/model-split-v070.raw
vmdk=build/uefi/model-split-v070.vmdk
[[ ! -e "$raw" && ! -e "$vmdk" ]] || { echo 'Output already exists; move it before retrying'; exit 1; }
work=$(mktemp -d build/uefi/split.XXXXXX)
trap 'rm -rf "$work"' EXIT
python3 - "$model" "$raw" "$work" <<'PY'
import os,sys,struct,pathlib
model,raw,work=sys.argv[1:]; work=pathlib.Path(work)
n=os.path.getsize(model)
if not 128<=n<=12*2**30: raise SystemExit('Invalid model size')
with open(model,'rb') as f:
    h=f.read(128)
    if h[:4]!=b'ASML' or struct.unpack_from('<Q',h,104)[0]!=n: raise SystemExit('Invalid ASMBIN size/header')
(work/'MODEL.SPL').write_bytes(struct.pack('<Q',n))
sectors=((n+256*2**20+511)//512+2047)//2048*2048
with open(raw,'xb') as f:
    f.truncate((2048+sectors)*512)
    m=bytearray(512);struct.pack_into('<B3sB3sII',m,446,0,b'\x00\x02\x00',0x0c,b'\xfe\xff\xff',2048,sectors);m[510:]=b'\x55\xaa';f.write(m)
PY
sectors=$(( $(stat -c%s "$raw") / 512 - 2048 ))
mformat -i "$raw@@1048576" -F -T "$sectors" -h 255 -s 63 -H 2048 -v LLMSPLIT ::
mcopy -i "$raw@@1048576" "$work/MODEL.SPL" ::/MODEL.SPL
# One temporary part at a time, avoiding a second full copy of the model.
size=$(stat -c%s "$model")
for ((i=0; i<(size+1073741823)/1073741824; i++)); do
  printf -v name 'M%03d.BIN' "$i"
  dd if="$model" of="$work/$name" bs=1M skip=$((i*1024)) count=1024 status=progress
  mcopy -i "$raw@@1048576" "$work/$name" "::/$name"
  rm "$work/$name"
done
mdir -i "$raw@@1048576" ::/
qemu-img convert -f raw -O vmdk -o subformat=monolithicSparse "$raw" "$vmdk"
qemu-img compare -f raw -F vmdk "$raw" "$vmdk"
sha256sum "$vmdk"

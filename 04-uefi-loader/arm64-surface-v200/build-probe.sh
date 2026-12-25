#!/usr/bin/env bash
# STEP711–720 source layout adapter; no signing, USB update or execute.
set -Eeuo pipefail
cd "$(dirname "$0")"
out=${1:?output directory}; mkdir -p "$out"; out=$(realpath "$out")
cert=$(realpath "${2:?public DER certificate}")
s=probe/src
core=$(realpath "${BM_GEMMA_CORE:-..}")
[[ -f "$core/gemma_runtime.c" ]] || { echo "Gemma core missing"; exit 1; }
mkdir -p "$out/model-source/04-uefi-loader"
cp -a "$core/arm64-model" "$out/model-source/04-uefi-loader/"
# STEP761 DIFFERS_KEEP: retain the generic tracked loader; compile the
# original Surface-specific STEP623 loader in the isolated build tree.
adapter="$PWD/gemma/step623-model_uefi.c"
echo "547022bd503ad9b1527fc1443e0ec30be35b529d62fbe844b9a2fd31b56546b4  $adapter" | sha256sum -c -
cp "$adapter" "$out/model-source/04-uefi-loader/arm64-model/model_uefi.c"
cp -a "$core/arm64-kernel" "$out/model-source/04-uefi-loader/"
cp -a "$core/"{workspace_plan.h,gemma_tokenizer.h} "$out/model-source/04-uefi-loader/"
cp -a "$s" "$out/model-source/surface"
cdsp=$(realpath "${3:?local OEM CDSP firmware}")
dtb=$(realpath "${4:?local OEM DTB firmware}")
python3 - "$out" "$cdsp" "$dtb" <<'PYFW'
from pathlib import Path
import hashlib,json,sys
out=Path(sys.argv[1]); parts=[]
for name,path,length,digest in (
 ("cdsp",sys.argv[2],3195304,"4d2aa10aa60245177ca253d4a8f7ee15c0a0390e877efec29fa25c7d4b725568"),
 ("dtb",sys.argv[3],40760,"c1e3cdeee17e61ee5f9426fef78e5e35eaf9fdd49d3d39b9bd82dcad04c71647")):
 b=Path(path).read_bytes()
 if len(b)!=length or hashlib.sha256(b).hexdigest()!=digest:raise SystemExit("OEM identity mismatch: "+name)
 f=out/("firmware-"+name+".bin");f.write_bytes(b)
 parts.extend([".balign 16",f".global bm_fw_{name}_start",f".global bm_fw_{name}_end",
 f"bm_fw_{name}_start:",".incbin "+json.dumps(str(f)),f"bm_fw_{name}_end:"])
 print("OEM IDENTITY PASS",name,length,digest)
(out/"firmware.S").write_text('.section .rdata,"dr"\n'+"\n".join(parts)+"\n")
PYFW
python3 - "$out" "$cert" <<'PY'
from pathlib import Path
import sys
out=Path(sys.argv[1]); b=Path(sys.argv[2]).read_bytes()
assert 0<len(b)<4096
(out/"embedded_cert.h").write_text("static const unsigned char bm_cert_der[]={"+",".join(map(str,b))+"};\n")
PY
shell=$(realpath "${5:?local CDSP unsigned PD shell}")
htp=$(realpath "${6:?local STEP588 DSP HTP module}")
python3 - "$out" "$shell" "$htp" <<'PYSVC'
from pathlib import Path
import hashlib,json,sys
out=Path(sys.argv[1]); parts=['.section .rodata.bmservice,"a"']
for name,path,length,digest in (
 ("shell",sys.argv[2],1283364,"10bff0b964ea42315e9fb71b2aceb6fe24168269199920e3df56e895de231e26"),
 ("htp",sys.argv[3],2042536,"2a7c16fb3c4eb8f1acd9a1e13b3fa35e97d94800643226794a91c09ca3b82071")):
 b=Path(path).read_bytes()
 if len(b)!=length or hashlib.sha256(b).hexdigest()!=digest:raise SystemExit("CDSP service identity mismatch: "+name)
 f=out/("service-"+name+".bin");f.write_bytes(b)
 parts.extend([".balign 4096",f".global bm_{name}_start",f".global bm_{name}_end",f"bm_{name}_start:",".incbin "+json.dumps(str(f)),f"bm_{name}_end:"])
 print("SERVICE IDENTITY PASS",name,length,digest)
(out/"service.S").write_text("\n".join(parts)+"\n")
PYSVC
clang --target=aarch64-none-elf -c "$out/service.S" -o "$out/k-service.o"
native=${BM_NATIVE_BOOT:-0}
[[ "$native" == 0 || "$native" == 1 ]] || exit 2
kf=(-DBM_NATIVE_BOOT="$native" --target=aarch64-none-elf -ffreestanding -fno-pic -fno-pie -mcmodel=small -fno-jump-tables -fno-unwind-tables -fno-asynchronous-unwind-tables -fvisibility=hidden -fno-stack-protector -fno-builtin -mgeneral-regs-only -O2 -Wall -Wextra -Werror -I npu -I "$core" -DBM_ARM_REAL_MODEL=1)
for f in kernel freestanding publish device_io platform_hw native_owner; do clang "${kf[@]}" -c "$s/$f.c" -o "$out/k-$f.o"; done
for f in native_smmu ipcc_poll rpc_service htp_compute dma_pool rpc_process smem_setup smmu_table smmu_attach icc admission smem control firmware load cdsp_link fastrpc_wire cdsp_boot cdsp_run pas; do clang "${kf[@]}" -c "npu/$f.c" -o "$out/k-$f.o"; done
clang --target=aarch64-none-elf -c "$s/kernel_entry.S" -o "$out/k-entry.o"
clang --target=aarch64-none-elf -c "$s/guard.S" -o "$out/k-guard.o"
clang --target=aarch64-none-elf -c npu/scm.S -o "$out/k-scm.o"
gf=("${kf[@]}"); for j in "${!gf[@]}"; do [[ "${gf[j]}" != -mgeneral-regs-only ]] || gf[j]=-ffp-contract=off; done
gf+=(-DBM_MODEL_GEN=16)
gobjs=()
for f in gemma_runtime.c hal/aarch64/numeric.c hal/aarch64/gemma_bridge.c gemma_tokenizer.c gemma_tokenizer_json.c gemma_chat.c arm64-model/model_kernel.c; do
 o="$out/g-$(basename "$f").o"; clang "${gf[@]}" -c "$core/$f" -o "$o"; gobjs+=("$o")
done
clang "${gf[@]}" -c "$s/gemma_npu.c" -o "$out/g-npu.o"; gobjs+=("$out/g-npu.o")
clang --target=aarch64-none-elf -c "$core/hal/aarch64/numeric.S" -o "$out/g-numeric-asm.o"; gobjs+=("$out/g-numeric-asm.o")
readelf -Wr "${gobjs[@]}" "$out"/k-{kernel,freestanding,publish,device_io,platform_hw,native_owner,native_smmu,entry,guard,service,ipcc_poll,rpc_service,htp_compute,dma_pool,rpc_process,smem_setup,smmu_table,smmu_attach,icc,admission,smem,control,firmware,load,cdsp_link,fastrpc_wire,cdsp_boot,cdsp_run,pas,scm}.o > "$out/kernel-relocations.txt"
awk '$3 ~ /^R_AARCH64_/ {print $3}' "$out/kernel-relocations.txt" | sort -u > "$out/relocation-types.txt"
if grep -Ev '^R_AARCH64_(NONE|ADR_PREL_PG_HI21(_NC)?|ADD_ABS_LO12_NC|LDST(8|16|32|64|128)_ABS_LO12_NC|CALL26|JUMP26|CONDBR19|TSTBR14|PREL(16|32|64)|ADR_PREL_LO21|LD_PREL_LO19)$' "$out/relocation-types.txt"; then
 echo 'UNSUPPORTED RELOCATION DETAILS (absolute references are forbidden)'
 grep -n -E '^File:|R_AARCH64_ABS64|R_AARCH64_ADR_PREL_LO21' "$out/kernel-relocations.txt" || true
 exit 1
fi
ld.lld --wrap=matmul_q8_0_range --wrap=arm_gemma_ok --no-undefined --no-relax -z max-page-size=4096 -T "$s/kernel.ld" -o "$out/kernel.elf" "$out"/k-{kernel,freestanding,publish,device_io,platform_hw,native_owner,native_smmu,entry,guard,service,ipcc_poll,rpc_service,htp_compute,dma_pool,rpc_process,smem_setup,smmu_table,smmu_attach,icc,admission,smem,control,firmware,load,cdsp_link,fastrpc_wire,cdsp_boot,cdsp_run,pas,scm}.o "${gobjs[@]}"
python3 "$s/verify_elf.py" "$out/kernel.elf" "$out/embedded_kernel.h"
cf=(-DBM_NATIVE_BOOT="$native" --target=aarch64-pc-windows-msvc -ffreestanding -fno-stack-protector -fno-builtin -fno-jump-tables -fno-vectorize -fno-slp-vectorize -O2 -Wall -Wextra -Werror -fshort-wchar -mgeneral-regs-only -I npu -I "$s" -I "$out" -I "$core" -DBM_ARM_REAL_MODEL=1)
for f in "$s/main.c" npu/dma_pool.c npu/native_smmu.c npu/admission.c npu/rpmh.c npu/icc.c npu/platform_icc.c npu/platform_observe.c npu/smmu_table.c npu/firmware.c npu/load.c "$s/freestanding.c" "$s/sbat.c"; do
 clang "${cf[@]}" -c "$f" -o "$out/$(basename "$f" .c).obj"
done
clang "${cf[@]}" -c "$out/model-source/04-uefi-loader/arm64-model/model_uefi.c" -o "$out/model_uefi.obj"
clang --target=aarch64-pc-windows-msvc -c "$s/switch.S" -o "$out/switch.obj"
clang --target=aarch64-pc-windows-msvc -c "$s/guard.S" -o "$out/guard.obj"
clang --target=aarch64-pc-windows-msvc -c "$out/firmware.S" -o "$out/firmware-blob.obj"
lld-link /subsystem:efi_application /entry:efi_main /machine:arm64 /nodefaultlib /fixed:no /dynamicbase /include:bm_sbat /out:"$out/unsigned.efi" "$out"/{main,dma_pool,native_smmu,admission,rpmh,icc,platform_icc,platform_observe,smmu_table,firmware,load,firmware-blob,freestanding,sbat,switch,guard,model_uefi}.obj
python3 "$s/verify_pe.py" "$out/unsigned.efi"
python3 "$s/verify_sbat.py" "$out/unsigned.efi"
echo 'PASS BUILD ONLY - DO NOT BOOT UNSIGNED EFI'

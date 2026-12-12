#!/usr/bin/env bash
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
root=${BAREMETAL_ROOT:-$HOME/baremetal}
iso=${ISO_FILE:-$repo/build/step262/asm-llm-ext-v1.8.0-step260-lab.iso}
model=${MODEL_DISK:-$root/disks/gemma-model-disk-v166.vmdk}
config=${CONFIG_DISK:-$root/config/phase0-network.vmdk}
# Separate UEFI variables for the lab; no writes to the baseline variables.
vars=$root/firmware/x86_64-step262-vars.fd
code=/usr/share/OVMF/OVMF_CODE_4M.fd
for f in "$iso" "$model" "$config" "$code"; do [[ -f $f ]] || { echo "Missing: $f" >&2; exit 2; }; done
if pgrep -x qemu-system-x86 >/dev/null; then
 echo 'A QEMU x86-64 process may already be running. Stop it before the test.' >&2; exit 2
fi
[[ -f $vars ]] || cp /usr/share/OVMF/OVMF_VARS_4M.fd "$vars"
exec qemu-system-x86_64 -name asm-llm-step262 -machine q35,accel=tcg -cpu max \
 -smp "${VCPU:-1}" -m "${RAM_MB:-4096}" \
 -drive "if=pflash,unit=0,format=raw,readonly=on,file=$code" \
 -drive "if=pflash,unit=1,format=raw,file=$vars" \
 -cdrom "$iso" \
 -drive "file=$model,format=vmdk,if=ide,index=0,snapshot=on" \
 -drive "file=$config,format=vmdk,if=ide,index=1,snapshot=on" \
 -boot order=d -display "${DISPLAY_MODE:-none}" \
 -serial "tcp:127.0.0.1:${SERIAL_PORT:-4444},server=on,wait=on" \
 -nic "user,model=${NIC_MODEL:-e1000},hostfwd=tcp:127.0.0.1:${HTTP_PORT:-8080}-:8080" -no-reboot

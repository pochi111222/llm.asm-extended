#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
# All tools are build-host only. Fail before producing any partial boot media.
required=(clang lld-link ld.lld nasm python3 awk file truncate mkfs.vfat mmd mcopy xorriso)
missing=()
for tool in "${required[@]}"; do command -v "$tool" >/dev/null || missing+=("$tool"); done
if (( ${#missing[@]} )); then
  printf 'Missing build tools: %s\n' "${missing[*]}" >&2
  exit 127
fi
out=${UEFI_OUT_DIR:-build/uefi}
mkdir -p "$out"
# Unique staging for every build; no stale objects/ISO can satisfy a new build.
stage=$(mktemp -d "$out/.uefi-build.XXXXXX")
trap 'rm -rf "$stage"' EXIT
GEMMA_SMP_TEST=${GEMMA_SMP_TEST:-0}
case "$GEMMA_SMP_TEST" in 0|1) ;; *) exit 2 ;; esac
GEMMA_SELFTEST=${GEMMA_SELFTEST:-0}
BOOT_SELFTEST=${BOOT_SELFTEST:-$GEMMA_SELFTEST}
case "$BOOT_SELFTEST:$GEMMA_SELFTEST" in
  0:0) iso="$out"/asm-llm-ext-v1.7.0-step259-rc3.iso ;;
  1:0) iso="$out"/asm-llm-ext-v1.7.0-step259-rc3-boot-test.iso ;;
  1:1) iso="$out"/asm-llm-ext-v1.7.0-step259-rc3-selftest.iso ;;
  *) echo "Invalid selftest flags (Gemma selftest requires boot selftest)" >&2; exit 2 ;;
esac
if [[ "$GEMMA_SMP_TEST" == 1 ]]; then
  if [[ "$GEMMA_SELFTEST" == 1 ]]; then echo "SMP test and generation selftest are mutually exclusive" >&2; exit 2; fi
  iso="${iso%.iso}-smp-test.iso"
fi
awk '$1=="%define" && $2 ~ /^(CTX_|HDR_|TOKH_)/ && $3 ~ /^[0-9]+$/ {print "#define " $2 " " $3}' shared/constants.inc > "$stage"/ctx_offsets.h
clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -O2 -c 04-uefi-loader/probe.c -o "$stage"/probe.obj
clang --target=x86_64-pc-windows-msvc -c 04-uefi-loader/handoff.S -o "$stage"/handoff.obj
lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:"$stage"/BOOTX64.EFI "$stage"/probe.obj "$stage"/handoff.obj
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -I"$stage" -DGEMMA_SMP_TEST="$GEMMA_SMP_TEST" -DBOOT_SELFTEST="$BOOT_SELFTEST" -DGEMMA_SELFTEST="$GEMMA_SELFTEST" -c 04-uefi-loader/kernel.c -o "$stage"/kernel.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -I"$stage" -DGEMMA_SMP=1 -c 04-uefi-loader/gemma_runtime.c -o "$stage"/gemma_runtime.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -I"$stage" -c 04-uefi-loader/gemma_tokenizer.c -o "$stage"/gemma_tokenizer.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -I"$stage" -c 04-uefi-loader/gemma_chat.c -o "$stage"/gemma_chat.o
clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -I"$stage" -c 04-uefi-loader/gemma_tokenizer_json.c -o "$stage"/gemma_tokenizer_json.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/kernel_entry.S -o "$stage"/kernel_entry.o
nasm -f elf64 -DFAST_Q8=1 shared/matmul.asm -o "$stage"/matmul.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/cpu_test.S -o "$stage"/cpu_test.o
nasm -f elf64 -Ishared/ -DBARE_METAL=1 -DFAST_Q8=1 shared/transformer.asm -o "$stage"/transformer.o
nasm -f elf64 shared/math.asm -o "$stage"/math.o
nasm -f elf64 -Ishared/ shared/tokenizer.asm -o "$stage"/tokenizer.o
clang --target=x86_64-unknown-none-elf -c 04-uefi-loader/ap_trampoline.S -o "$stage"/ap_trampoline.o
for unit in freestanding physical_memory memory_manager hal/x86_64/mmu; do
 clang --target=x86_64-unknown-none-elf -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-avx -O2 -c "04-uefi-loader/$unit.c" -o "$stage/${unit##*/}.o"
done
ld.lld --strip-all --Map="$stage/KERNEL.map" -T 04-uefi-loader/kernel.ld -o "$stage"/KERNEL.ELF "$stage"/kernel.o "$stage"/freestanding.o "$stage"/physical_memory.o "$stage"/memory_manager.o "$stage"/mmu.o "$stage"/gemma_runtime.o "$stage"/gemma_tokenizer.o "$stage"/gemma_chat.o "$stage"/gemma_tokenizer_json.o "$stage"/kernel_entry.o "$stage"/matmul.o "$stage"/cpu_test.o "$stage"/transformer.o "$stage"/math.o "$stage"/tokenizer.o "$stage"/ap_trampoline.o
file "$stage"/BOOTX64.EFI "$stage"/KERNEL.ELF
# The UEFI loader rejects oversized ELF file / PT_LOAD before handoff.
python3 scripts/verify_uefi_elf.py "$stage"/KERNEL.ELF
# FAT EFI boot image, then El Torito UEFI ISO
rm -f "$stage"/efiboot.img
truncate -s 16M "$stage"/efiboot.img
mkfs.vfat -F 16 "$stage"/efiboot.img
mmd -i "$stage"/efiboot.img ::/EFI ::/EFI/BOOT
mcopy -i "$stage"/efiboot.img "$stage"/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$stage"/efiboot.img "$stage"/KERNEL.ELF ::/KERNEL.ELF
if [[ "${ISO_CONFIG:-}" != NONE ]]; then
  mcopy -i "$stage"/efiboot.img "${ISO_CONFIG:-04-uefi-loader/CONFIG.INI.example}" ::/CONFIG.INI
fi
if [[ "${ISO_CONFIG:-}" == NONE ]]; then iso="${iso%.iso}-no-config.iso";
elif [[ -n "${ISO_CONFIG:-}" ]]; then iso="${iso%.iso}-custom-config.iso"; fi
mkdir -p "$stage"/iso
cp "$stage"/efiboot.img "$stage"/iso/efiboot.img
# Explicit EFI platform, no BIOS emulation. Verify the actual catalog and FAT
# file contents before publishing anything; the ELF and PE are not substitutes
# for a boot test on real firmware.
xorriso -as mkisofs -R -e efiboot.img -no-emul-boot -o "$stage/output.iso" "$stage"/iso
verify_config=()
if [[ "${ISO_CONFIG:-}" != NONE ]]; then
  verify_config=(--config "${ISO_CONFIG:-04-uefi-loader/CONFIG.INI.example}")
fi
python3 scripts/verify_uefi_iso.py "$stage/output.iso" "$stage/efiboot.img" "$stage/BOOTX64.EFI" "$stage/KERNEL.ELF" "${verify_config[@]}" --report "$stage/verified.json"
# Publish matching diagnostics alongside each image; final ISO rename is last.
mv "$stage/KERNEL.map" "${iso%.iso}.map"
mv "$stage/verified.json" "${iso%.iso}.verified.json"
mv "$stage/output.iso" "$iso"
echo "Built $iso (BOOT_SELFTEST=$BOOT_SELFTEST GEMMA_SELFTEST=$GEMMA_SELFTEST GEMMA_SMP_TEST=$GEMMA_SMP_TEST)"

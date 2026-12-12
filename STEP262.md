# STEP262 — NIC platform compatibility lab (v1.8.0)

## Scope
- Permit attempting exclusive PCI I/O open after DisconnectController returns EFI_NOT_FOUND, not treating that status as ownership. All other nonzero statuses still fail closed. Exclusive-open, identity, reset, BAR restore, command and map checks remain required.
- Admit candidate BARs in 2–4 GiB, bounded to 128 KiB–32 MiB, with alignment and no overflow. This is not unconditional admission. The existing rounded firmware map test remains mandatory; descriptors of RAM or any type other than reserved/MMIO in the rounded range reject it. As in STEP258, unlisted PCI-hole addresses are accepted by that map check; assigned PCI BAR identity and subsequent checks remain mandatory.
- Verify allocator exclusion, UC identity mapping and effective cache type across the same rounded 2 MiB pages that firmware marks UC.
- Legacy pci_mmio_window is unchanged; it is not used by the runtime path. No model, API, or numerical code changes.
- Retain step260-lab ISO filename and banners for existing integration script compatibility; this is an experimental overlay, not a release. Build output is isolated in build/step262.

## Local evidence
GCC and Clang STEP258 with UBSan; STEP259 cumulative host suite; STEP260 host suite; actual UEFI PE compile/link; kernel object cross compile: PASS. See bundled logs. No full ISO or VM boot here (NASM, FAT/ISO tools and QEMU unavailable). Firmware exclusive-open outcomes and real QEMU memory map still require runtime validation.

## Surface validation
From dev-v180 repo after guarded apply:
```
set -o pipefail
bash scripts/test_step259_host.sh 2>&1 | tee ~/baremetal/evidence/phase0-network/step262-host259.log
bash scripts/test_step260_host.sh 2>&1 | tee ~/baremetal/evidence/phase0-network/step262-host260.log
UEFI_OUT_DIR=build/step262 bash 04-uefi-loader/build.sh 2>&1 | tee ~/baremetal/evidence/phase0-network/step262-build.log
bash scripts/step262/start_qemu_network.sh
```
Use Windows serial GUI TCP 127.0.0.1:4444, boot(a), /net. Save full boot log. Compare disconnect, exclusive, stage, final map, UC admission, IPv4. Only after admission and IPv4 run curl --max-time 15 -i http://127.0.0.1:8080/v1/models from WSL and Windows. If failure, save logs; do not disable safeguards. The frozen ISO and baseline worktree are not changed. Model/config disks are snapshot=on; separate firmware vars. VMware regression outstanding.

# asm-llm OS Extended v1.9.0

## Changes

- x86-64 UEFI HTTP boot: OS/kernel, configuration and model can be loaded without a guest disk.
- Conventional ISO/model disk and hybrid HTTP EFI/model disk boot remain available.
- After ExitBootServices, the independent kernel uses its supported native NIC, DHCP and Web/OpenAI-compatible API.
- A read-only RAM file table exposes the selected CONFIG.INI and MODEL.ASMBIN; weights are not duplicated.
- Runtime network replacement of Gemma3 270M and 1B, including model/workspace release and retry after download failure.
- Existing NASM FAST inference, COMPAT research backend and v1.8.0 foundation retained.

## Verification

WSL2 Ubuntu ARM64 host, x86-64 QEMU TCG/OVMF, isolated IPv4 LAN.
STEP202/301 verified three boot routes and network/serial inference. STEP302 verified
Gemma3 270M -> 1B -> 270M in one diskless session. Return token IDs and prefill logits
hash matched, and allocator free bytes returned to 3,796,942,848.
STEP401/401A: 29/29 PASS, including diskless 270M, hybrid 1B (6 GiB),
local 270M, local Qwen3 1.7B (6 GiB), API and missing manifest retention.
Hybrid 1B requires sufficient contiguous high memory; the 4 GiB test failed at
a 1 GiB contiguous extent and the 6 GiB test passed.
STEP402A verifies the final normal-config ISO shell and final network EFI including
an eight-token API inference. Full serial/numerical regression was performed
on RC1; the promotion changes version labels and deployment configuration,
not inference logic. The normal default is MaxTokens=1024, not the test value 8.
These tests do not establish performance or reliability on physical hardware.

## Distribution

- asm-llm-ext-v1.9.0.iso — normal x86-64 UEFI ISO, local model disk required.
  Network and Web default off, consistent with the earlier default.
- netboot/http/boot-v190.efi — diskless EFI built for 192.168.190.1:8080.
- netboot/http/hybrid-v190.efi — hybrid EFI, local model disk required.
- netboot/http/v190/CONFIG.INI — network configuration, DHCP and Web enabled.
- netboot/tools/make-model-meta.sh — creates runtime model manifests.
- SHA256SUMS — distribution integrity checks.

The network EFI is unsigned; use Secure Boot disabled on the isolated test
system. The boot artifact uses the matching model FNV-1a hash. Model weights
are not distributed with these files. Runtime HTTP is not authenticated;
restrict it to a trusted isolated LAN.
See [network boot guide](scripts/netboot-v190/README.md) to build EFI for a
different directly connected IPv4 GW. Raspberry Pi GW hardware deployment,
ARM64 guest support and dynamic replacement of other model families are not
verified in v1.9.0. Gemma3 4B remains a v1.8 experimental result, not a new
v1.9 acceptance case.

## Earlier release

v1.8.0 remains available at tag ext-v1.8.0. Its release notes and test
records are preserved. This project is an extension of
[llm.asm](https://github.com/alesha-pro/llm.asm).

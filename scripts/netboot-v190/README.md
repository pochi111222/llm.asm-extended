# Network boot and model replacement (v1.9.0)

## Supported boot routes

- Local disk: boot the x86-64 UEFI ISO with a model disk. CONFIG.INI
  can be supplied by the existing configuration-volume mechanism.
- Hybrid: boot an EFI application over UEFI HTTP Boot; it embeds the
  kernel and its default configuration, and loads weights from a model disk.
- Diskless: boot an EFI application over UEFI HTTP Boot, with no attached
  disk. The kernel is embedded, and CONFIG.INI and MODEL.ASMBIN are
  retrieved by UEFI HTTP before ExitBootServices.

After handoff the kernel uses its native supported NIC driver, DHCP,
  and optional Web/OpenAI-compatible API. The RAM file table exposes
  /CONFIG.INI and /MODEL.ASMBIN read-only, without a second weight copy.

## Development test environment

WSL2 Ubuntu on an ARM64 Windows host, x86-64 QEMU TCG/OVMF, isolated
namespace bm19 (192.168.190.0/24). The DHCP/HTTP server is at
192.168.190.1:8080, using dnsmasq and a Python HTTP server.
Do not run a competing DHCP service on a shared physical LAN.

Build the hybrid EFI from a local ISO:

    scripts/netboot-v190/build-bundle.sh input.iso output-directory

Build a diskless EFI for an exact model image:

    scripts/netboot-v190/build-remote.sh input.iso output-directory v190 C4C07230A15D2675 192.168.190.1

The last parameter is the directly connected server IPv4 address.
Serve the generated EFI and the chosen CONFIG.INI and MODEL.ASMBIN
in the corresponding HTTP directory. The example hash identifies the
verified Gemma3 270M image; do not use it for a different model.
Enable DHCP/network and Web in CONFIG.INI if native access is required.

## Runtime model replacement

On a network-enabled Gemma3 270M/1B boot with reclaimable weights:

    /model
    /model gemma3-1b
    /model gemma3-270m
    /ls
    /mem

The DHCP server's IPv4 address, TCP port 8080, is the runtime model source.
Serve /models/gemma3-270m.asmbin and /models/gemma3-1b.asmbin and their
matching 16-byte .meta files, generated as follows:

    scripts/netboot-v190/make-model-meta.sh gemma3-270m.asmbin gemma3-270m.meta
    scripts/netboot-v190/make-model-meta.sh gemma3-1b.asmbin gemma3-1b.meta

The manifest contains the byte length and FNV-1a 64-bit hash in
little-endian format. A missing manifest retains the active model.
If the replacement download fails after the old model was released,
the shell can retry with another supported model. This is not a
cryptographically authenticated transport; restrict the server and
clients to a trusted isolated network.

## Test results and scope

STEP202 and STEP301 verified the three boot routes, native networking
and serial/API inference. STEP302 verified diskless Gemma3 270M -> 1B
-> 270M, matching return token IDs/logit hash and physical free bytes
(3,796,942,848). STEP401/401A tested the same RC1 binaries with diskless
270M, hybrid 1B (6 GiB), local 270M and local Qwen3 1.7B (6 GiB).
A 4 GiB hybrid guest had insufficient contiguous high memory for 1B.
The runtime model replacement scope is Gemma3 270M/1B, not all model
families. Physical GW/Raspberry Pi deployment and ARM64 guest support
are not verified in this release. RC1 test CONFIG.INI used
MaxTokens=8 for bounded regression runs; distribution defaults to 1024. Model weights are not included
in release artifacts.

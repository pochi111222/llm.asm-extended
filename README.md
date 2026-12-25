> **v2.0.0 (2026-12-25): ARM64 / experimental Snapdragon NPU source-only release.** See [release notes](docs/v200/RELEASE_NOTES.md) and [build boundary](docs/v200/BUILD_AND_RUN.md).

# asm-llm OS Extended v1.9.0

A research project for running local language models on an independent x86-64 UEFI bare-metal OS,
extending [llm.asm](https://github.com/alesha-pro/llm.asm).

v1.9.0 adds diskless UEFI HTTP boot, read-only RAM file access to model/configuration,
native networking after firmware handoff, and network-based runtime replacement of
Gemma3 270M/1B. Conventional ISO/model disk and hybrid EFI/model disk boot remain available.

- [v1.9.0 release notes and verification](RELEASE_V190.md)
- [Network boot and deployment guide](scripts/netboot-v190/README.md)
- [Earlier v1.8.0 release notes](RELEASE_V180.md)

Build the normal x86-64 ISO using UEFI_OUT_DIR=build/v190 bash 04-uefi-loader/build.sh.
Use the checked release binaries for the verified distribution. Model weights are prepared separately.
The tested environment is x86-64 QEMU/OVMF on an ARM64 WSL2 host; ARM64 guest support is not part of this release.

<details>
<summary>v1.8.0 reference and project background</summary>

# asm-llm OS Extended

**v1.8.0 FINAL — 2026-12-12 — Bears Education Lab., Japan**

[日本語](README.ja.md) | [Release guide](00_README_FINAL.md) | [Release notes](RELEASE_V180.md) | [Acceptance](TEST_STATUS_V180.md) | [Upstream README](README_UPSTREAM.md)

Experimental x86-64 bare-metal LLM inference OS derived from [llm.asm](https://github.com/alesha-pro/llm.asm) by Alexey Fateev. Inference runs without a general-purpose guest OS. The default FAST backend retains the NASM inference engine.

## Release highlights

- Qwen3 1.7B and Gemma 3 270M, 1B, 4B text inference with model-aware tokenization and chat.
- UEFI boot, independent ELF kernel, physical memory allocation and dynamic identity mapping bounded by CPU capability and 128 GiB of physical address space.
- Runtime-sized xAPIC worker management (up to 32 CPUs by policy, including BSP); selectable online inference cores; disjoint row/head partitioning.
- Model/context-dependent workspace planning and per-head attention scratch; context 512–2048 in multiples of 16, generation up to 1024 tokens subject to context availability.
- Existing serial, Web UI, OpenAI-compatible chat API, SSE, shared inference exclusion and boot configuration/model selection; QEMU NIC compatibility fixes.
- `/cpu`, `/bench`, `/backend`, `/mem`, `/net` diagnostics; boot-selectable experimental COMPAT scalar FP32 projection backend.

## Validation

| Environment | Scope | Result |
|---|---|---|
| Intel Core / VMware x86-64 | 270M communication integration | 43/43 |
| Intel Core / VMware x86-64 | 270M FAST/COMPAT, 1B FAST | 24/24 |
| Snapdragon / QEMU TCG x86-64 | 270M, Qwen 1.7B, 4B FAST | 24/24 |
| Intel Core / WSL1 x86-64 | Cumulative host suites | 41/41 (34 initial + 7 retest) |
| Snapdragon / WSL2 ARM64 | New hosted suites | 7/7 (architecture-specific skips apply) |

These are test verdict counts, not independent feature counts. Runtime tests exercised 1/2/4 inference cores. Large memory and CPU limits are simulated host-test results, not physical hardware validation. QEMU on ARM runs an emulated x86-64 guest, not a native ARM OS. See [acceptance details](TEST_STATUS_V180.md).

## Build and use

On Ubuntu, install clang, lld, nasm, python3, binutils, file, dosfstools, mtools and xorriso. Run `UEFI_OUT_DIR=build/v180-rebuild bash 04-uefi-loader/build.sh`. This produces the earlier `asm-llm-ext-v1.8.0-step260-lab.iso` build name. A fresh build is not the accepted release binary; use the published release ISO and verify SHA-256:

`d626d87e2935e52d5cefc552fd308289acf986c75bfc554200b279908f240235`

Use UEFI, Secure Boot disabled, a compatible x86-64 CPU (SSE2, AVX, AVX2, FMA, F16C, XSAVE), a compatible model disk and serial console. Model weights/disks are not distributed with the ISO. Start with 270M and 4 GiB VM RAM; 1B/4B/Qwen tests may require 8 GiB because of contiguous high-memory requirements. See [release guide](00_README_FINAL.md). Network and Web default OFF; the research HTTP interface has no authentication/TLS. Use an isolated trusted network, never expose to the Internet.

## Numerical research and limits

STEP178b established 46/46 full-logit hash matches across Linux and bare metal for the same C/NASM runtime. STEP267 introduces COMPAT projection, not complete Hugging Face/PyTorch parity. FAST and COMPAT can differ in logits and token choices; reproducibility, generation quality, latency and precision are distinct. Gemma 4B is text-only; no arbitrary model support, native ARM/NPU port, live model swap or extended context is claimed. Physical PC and sustained maximum-load tests remain out of scope.

Earlier research and release material is preserved in tag `ext-v1.7.0` and [STEP documents](STEP268.md). See [release notes](RELEASE_V180.md) for limits.

## Attribution and license

Based on Alexey Fateev's [llm.asm](https://github.com/alesha-pro/llm.asm), upstream baseline `48feccbfd57cb669440f31ff64958d95bb8b848e`. Original copyright and MIT permission notice retained in [LICENSE](LICENSE). Model weights have separate licenses. Extended research and documentation: [Bears Education Lab.](https://www.bears-education-lab.com/).

Research software, not a production OS. Generated answers may be inaccurate.

</details>

# asm-llm OS Extended

**v1.7.0 FINAL — STEP259 RC3 frozen research release (2026-12-08)** · Bears Education Lab., Japan

[日本語](README.ja.md) | [Build and operation (日本語)](docs/v170/BUILD_AND_RUN.md) | [Design](docs/v170/DESIGN.md) | [Validation](docs/v170/ACCEPTANCE.md) | [Limitations](docs/v170/LIMITATIONS.md) | [Upstream README](README_UPSTREAM.md)

An experimental x86-64 bare-metal LLM inference OS derived from [llm.asm](https://github.com/alesha-pro/llm.asm) by Alexey Fateev. The independent guest kernel executes inference without a general-purpose guest OS or external TCP/IP stack. Linux/WSL and Windows are used for host-side building and testing; UEFI services are used before ExitBootServices.

## What's new in v1.7.0

- Dynamic virtual page mapping, release/reuse, multi-region physical memory allocation and AP TLB synchronization.
- Separation of x86-64 hardware-dependent components (HAL); not an architecture-independent port.
- Boot-time selection from multiple FAT model disks: Qwen3 1.7B, Gemma 3 270M and Gemma 3 1B, one model loaded per boot.
- External CONFIG.INI → boot ISO configuration → internal defaults, with invalid configuration fallback.
- Native e1000 IPv4 networking, ARP, DHCP/fixed IP, TCP, HTTP, JSON, Japanese browser chat and streaming SSE; a limited OpenAI-compatible API.
- Serial chat, selectable 1–4 inference cores, model-specific tokenizer/chat template, and automated host/build/live regression tools.

## Getting started

Use the normal ISO in the [GitHub release](https://github.com/pochi111222/llm.asm-extended/releases/tag/ext-v1.7.0) once published, or build from source:

```bash
bash 04-uefi-loader/build.sh
```

Tested with VMware x86-64 UEFI, Secure Boot off, 8 GiB VM RAM, 4 vCPUs and a host-only e1000 NIC. SSE2, AVX, AVX2, FMA, F16C and XSAVE support is required. Prepare compatible Q8_0 ASMBIN model disks separately; model weights and VMDKs are not distributed. See the [build and operation guide](docs/v170/BUILD_AND_RUN.md) and historical [v1.6.0 model preparation instructions](04-uefi-loader/BUILD-v160.md).

Network and Web are disabled by default. **Use only on an isolated host-only network. No authentication or TLS; do not expose to the Internet or bridge to a shared LAN.**

Endpoints: `GET /`, `GET /health`, `GET /v1/models`, `POST /v1/chat/completions` (limited non-stream/SSE compatibility).

## Validation summary

| Test | Result |
|---|---:|
| Build gates (reported WSL run) | 6/6 |
| Three-model integration | 84/84 |
| Boot regression token/hash pairs | 384/384 |
| Dedicated Gemma 270M numerical regression | 46/46 |
| Sampled FP32 bit comparisons | 11,822/11,822 |
| Web UI checks | 7/7 |
| Final acceptance scenarios | 4/4 |

The four release ISOs were hash-verified and frozen on the test host. Internal banners and filenames intentionally retain `v1.7.0-step259-rc3`. This is evidence of reproducibility against saved baselines, not a new independent PyTorch/Hugging Face comparison or a guarantee of answer quality. Physical machines, other NICs, long-duration reliability, and ARM remain unvalidated. The public repository contains a summarized acceptance report, not private raw evidence.

## Attribution and license

Based on Alexey Fateev's [llm.asm](https://github.com/alesha-pro/llm.asm), original extended-project baseline `48feccbfd57cb669440f31ff64958d95bb8b848e`. Original copyright and MIT permission notice remain in [LICENSE](LICENSE). Model weights have separate license terms. Extended research: [Bears Education Lab.](https://www.bears-education-lab.com/).

Research software, not a production OS. Earlier release-specific documents are historical; use the v1.7.0 guide for current operation.

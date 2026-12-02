# asm-llm OS Extended

**v1.0.0 — First research release** · Bears Education Lab., Japan

[日本語](README.ja.md) | [Build guide](04-uefi-loader/BUILD-v100.md) | [Validation](04-uefi-loader/VALIDATION-v100.md) | [Upstream README](README_UPSTREAM.md)

An experimental x86-64 bare-metal LLM inference OS derived from [llm.asm](https://github.com/alesha-pro/llm.asm) by Alexey Fateev. The guest runs inference without Linux or another general-purpose guest OS, reusing the upstream NASM inference engine. The development and validation environment uses VMware on Windows.

## Research contributions

- **Beyond the 4 GiB physical memory boundary:** 64-bit multi-region allocation, high-memory model and KV-cache placement, verified in an 8 GiB VM. The current identity map covers physical addresses from zero up to (but not including) 16 GiB, using 2 MiB pages. This is not a guarantee of 16 GiB usable RAM.
- **Native UEFI boot:** a separate ELF kernel, ExitBootServices handoff, independent page tables, stack, GDT and IDT.
- **Multicore inference:** selectable 1–4 cores, xAPIC/MADT discovery, mailbox dispatch, parallel Q8_0 matrix multiplication and attention.
- **Split FAT32 model loading:** 1 GiB chunks reassembled in contiguous high RAM; designed to bypass the FAT32 single-file limit.

## Validation and limits

| Feature | Status |
|---|---|
| VMware UEFI, 8 GiB RAM, 4 vCPUs | Verified |
| Model and KV cache above 4 GiB | Verified |
| First 16 GiB identity mapping | Implemented; full range and 16 GiB VM untested |
| Physical addresses at or above 16 GiB | Not supported in this release |
| Qwen3-1.7B Q8_0 FP16-scale ASMBIN v2 | Verified |
| Split model loading (1,838,448,832 bytes) | Verified |
| Model data larger than 4 GiB | Loading support implemented; actual >4 GiB input untested |
| Inference with models larger than 4 GiB | Not validated; fixed model shape and memory constraints remain |
| Physical x86-64 hardware | Implementation intended for compatible hardware; untested |
| ARM / Raspberry Pi | Future research |

The loader accepts sizes up to 12 GiB, but requires a single sufficiently large conventional RAM region between 4 and 16 GiB. This does not guarantee that a 12 GiB model can be loaded. The allocator does not support freeing, concurrent allocation or allocations spanning regions. The kernel uses polling, not a general-purpose scheduler. The current model shape is fixed; context is 2048 tokens and generation limit is 1024 tokens.

## Architecture

```text
UEFI ISO -> BOOTX64.EFI -> BootInfo / ExitBootServices
                |                    |
        FAT32 model disk       independent ELF kernel
                                     | NASM inference
                                     | BSP + up to 3 APs
                              COM1 serial <-> Windows GUI
```

## Build and run

See the [build guide](04-uefi-loader/BUILD-v100.md) (English and Japanese). Model weights and virtual disks are not distributed in this source repository. A compatible model must be prepared separately. CPU requirements include SSE2, AVX, AVX2, FMA, F16C and XSAVE. Secure Boot must be disabled in the tested VM configuration.

## Experimental results

The v1.0.0 four-core run generated 775 tokens at 19.15 tokens/s (23-token prefill at 25.40 tokens/s). Earlier BIOS/UEFI regression tests matched token sequences; startup forward checksums matched across 1–4 cores. These are single-run observations, not controlled benchmarks. See [validation details](04-uefi-loader/VALIDATION-v100.md).

## Attribution and license

Based on Alexey Fateev's [llm.asm](https://github.com/alesha-pro/llm.asm), upstream baseline `48feccbfd57cb669440f31ff64958d95bb8b848e`. Original copyright and MIT permission notice are retained in [LICENSE](LICENSE). Model weights have their own licensing terms. Extended research and documentation: [Bears Education Lab.](https://www.bears-education-lab.com/).

Research software, not a production OS. Generated answers may be inaccurate.

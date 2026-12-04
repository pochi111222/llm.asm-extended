# asm-llm OS Extended

**v1.6.0 — Multi-model research release** · Bears Education Lab., Japan

[日本語](README.ja.md) | [Build guide](04-uefi-loader/BUILD-v160.md) | [Validation](04-uefi-loader/VALIDATION-v160.md) | [Upstream README](README_UPSTREAM.md)

An experimental x86-64 bare-metal LLM inference OS derived from [llm.asm](https://github.com/alesha-pro/llm.asm) by Alexey Fateev. The guest runs inference without Linux or another general-purpose guest OS, reusing the upstream NASM inference engine. The development and validation environment uses VMware on Windows.

## Gemma 3 and multi-model inference (v1.6.0)

Gemma 3 270M IT and 1B IT are supported alongside Qwen3.
The Gemma runtime supports both validated model configurations
using ASMBIN v3 with Q8_0 weights and FP16 scales.

Features include:

- Interactive UTF-8 chat and Gemma BPE tokenization.
- Conversation history and KV-cache prefix reuse.
- Selectable 1–4 core inference.
- Parallel matrix multiplication, attention and output projection.
- AP activation during inference and idle suspension afterward.
- Optional boot, numerical and SMP self-tests.
- A common UEFI ISO for all three validated model configurations.

See the [build guide](04-uefi-loader/BUILD-v160.md),
[validation report](04-uefi-loader/VALIDATION-v160.md),
[ASMBIN v3 format](ASMBIN-v3-gemma.md) and
[Windows GUI v023](tools/windows/README-v023.md).

### v1.6.0 validation results

| Model | Parameters | Context | Status |
|---|---:|---:|---|
| Qwen3 1.7B | 1.7B | 2048 | Regression passed |
| Gemma 3 270M IT | 270M | 2048 | Regression passed |
| Gemma 3 1B IT | 1B | 2048 | Newly validated |

Gemma 3 1B validation:

- 340 model tensors passed ASMBIN conversion checks.
- 335/335 tokenizer checks passed.
- 138/138 cross-core generation decisions matched.
- 46/46 Linux/bare-metal generation decisions matched
  in full-logit FNV-1a64 hashes and selected token IDs.
- No non-finite logits were detected in those comparisons.
- Free allocator capacity remained unchanged during chat tests.

Each logit hash covers 262,144 values. Hash agreement is not
a direct bit-by-bit comparison or proof of official inference parity.

### Performance observations

Four-core decode measurements from the final v1.6.0 ISO:

| Model | Decode (tokens/s) |
|---|---:|
| Gemma 3 270M IT | 122.15 |
| Gemma 3 1B IT | 22.18 |
| Qwen3 1.7B | 22.20 |

Measured with the Japanese greeting prompt in an 8 GiB,
4-vCPU VMware guest on Windows. These are individual observations,
not controlled comparative benchmarks.

### Numerical reproducibility and reference compatibility

During Gemma porting, FP32 versus FP64 RMSNorm accumulation produced different floating-point values and changed Q8 activation quantization values at observed boundaries. Differences between the NumPy reference and C/NASM implementation (including rounding, operation order and approximations) also changed logits and sometimes the greedy-selected token ID. This is not a change to the tokenizer's vocabulary mapping. The individual contribution of every arithmetic difference has not been isolated.

For the prompt “ちらし寿司の作り方を教えてください。” (How do I make chirashi sushi?), at position 27 with the same preceding token IDs, native inference selected token 28737 (“があります”), while the NumPy reference selected 237051 (“を”). In STEP 178a the reference ranked the native token second, with a logit gap of 0.418692. The native competing logit was not recorded. This illustrates sensitivity to arithmetic implementation, not a demonstrated quality advantage of either implementation.

STEP 178b ran the same C/NASM runtime on Linux and the bare-metal guest: all 46 generation positions matched in full-logit FNV-1a64 hashes (262,144 logits per position), sampled float bits and selected token IDs; sampled relative RMSE was zero. Memory guards and replay checks passed. This is cross-environment reproducibility, not independent proof of algorithm correctness or official inference parity. The comparison uses the same token history at each position.

Numerical reproducibility does not necessarily imply superior generation quality. Since many models are trained, tuned and evaluated using frameworks such as PyTorch, future research will investigate closer compatibility with the model's official Hugging Face/PyTorch inference implementation, while retaining the native NASM performance advantages. Accuracy, generation quality, speed, memory and energy should be evaluated separately. Compatibility-oriented and precision-oriented modes are future research, not features of this release.

The inference engine has been tested. The recipe has not.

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

The loader accepts sizes up to 12 GiB, but requires a single sufficiently large conventional RAM region between 4 and 16 GiB. This does not guarantee that a 12 GiB model can be loaded. The allocator does not support freeing, concurrent allocation or allocations spanning regions. The kernel uses polling, not a general-purpose scheduler. Supported model configurations remain restricted; context is 2048 tokens and generation limit is 1024 tokens.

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

See the [v1.6.0 build guide](04-uefi-loader/BUILD-v160.md) and the [original UEFI setup guide](04-uefi-loader/BUILD-v100.md). Model weights and virtual disks are not distributed in this source repository. A compatible model must be prepared separately. CPU requirements include SSE2, AVX, AVX2, FMA, F16C and XSAVE. Secure Boot must be disabled in the tested VM configuration.

## Experimental results

The v1.0.0 four-core run generated 775 tokens at 19.15 tokens/s (23-token prefill at 25.40 tokens/s). Earlier BIOS/UEFI regression tests matched token sequences; startup forward checksums matched across 1–4 cores. These are single-run observations, not controlled benchmarks. See [validation details](04-uefi-loader/VALIDATION-v100.md).

## Attribution and license

Based on Alexey Fateev's [llm.asm](https://github.com/alesha-pro/llm.asm), upstream baseline `48feccbfd57cb669440f31ff64958d95bb8b848e`. Original copyright and MIT permission notice are retained in [LICENSE](LICENSE). Model weights have their own licensing terms. Extended research and documentation: [Bears Education Lab.](https://www.bears-education-lab.com/).

Research software, not a production OS. Generated answers may be inaccurate.

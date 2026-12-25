# v2.0.0 source snapshot and research references

The existing root MIT LICENSE and original copyright notice for Alexey Fateev (alesha-pro), llm.asm, are retained unchanged. Source files in this addition are from the project's local v2.0 FIX snapshot; no existing public files are rewritten except the README additions identifying the new source snapshot.

Research/reference projects (not separate distributions bundled by this release):
- llm.asm: https://github.com/alesha-pro/llm.asm
- Linux v6.18 Qualcomm remoteproc, SMEM, GLINK, FastRPC and SMMU interfaces: https://github.com/torvalds/linux/tree/v6.18
- Qualcomm FastRPC: https://github.com/qualcomm/fastrpc
- llama.cpp / ggml and Hexagon HTP backend: https://github.com/ggml-org/llama.cpp
- book4-edge-linux: https://github.com/n1c0la84/book4-edge-linux (separate Linux experiments / queue-monitor research).

The source snapshot contains code referring to publicly documented or observed ABIs and behavior. The separately tested Linux driver/patch, OEM firmware and device-specific CDSP/HTP binaries are not included. No external project license, firmware redistribution right, or endorsement is implied by a reference. External dependencies retain their respective terms and must be obtained separately.

The source selection was reviewed against its Git-origin hashes, text-only scope and visible provenance and credential markers. Such checks are not a formal independent license or secret audit. Preserve all applicable notices; report any suspected attribution omission to the project.

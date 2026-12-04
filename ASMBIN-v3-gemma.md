# Experimental ASMBIN v3 — Gemma 3 270M IT

Not bootable with v1.0.0. All integers and floats little-endian. Header retains v2 offsets 0–111, version=3, architecture=2 at 112 (u32), sliding window at 116 (u32), local RoPE theta at 120 (f32), full attention period at 124 (u32). HT mask=0, flags=7, EOS IDs=1,106. Global theta at 44. Only 270M configuration supported; query scale scalar=256, embedding multiplier=sqrt(640), GELU tanh, RMSNorm uses raw weights plus one at inference. Layers 5,11,17 (zero based) use full attention.

Tokenizer section: u64 JSON byte length followed by unchanged tokenizer.json bytes, then zero padding to 64-byte boundary. No Qwen hash table. Chat template is not embedded; later implementation required.

Embedding and projections: existing per-row split Q8_0, no padding between rows, K int8 values followed by K/32 little-endian FP16 scales. K=640 yields 680-byte rows. Section and projection starts aligned to 64 bytes. Embedding tied to output projection.

Each layer starts with six contiguous FP32 raw norm vectors: input, Q, K, post-attention, pre-feedforward, post-feedforward. Dimensions 640,256,256,640,640,640. Then seven matrices, each starting at a 64-byte boundary: Q,K,V,O,gate,up,down. Layer stride padded to 64 bytes. Final raw FP32 norm, then padding to 64 bytes. No independent output matrix.

Exporter writes a .partial file first and refuses existing output. A failed partial must be removed manually before retry. No model or tokenizer redistribution implied. Format is experimental until loader and numerical validation are complete.

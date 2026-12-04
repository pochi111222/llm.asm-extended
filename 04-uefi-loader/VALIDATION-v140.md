# Validation v1.4.0

Evidence from development builds, not yet final STEP190 ISO:

- STEP185b/c: Gemma tokenizer 325/325 checks on OS, arena guards and unchanged allocation; host 335/335 including rendered chat encoding.
- STEP186: chat template 10/10 exact rendered bytes and IDs.
- STEP187: Japanese greeting, multi-turn prefix reuse (22 tokens), repeated greeting hash, long generation, unchanged allocator free bytes across chat. Strict full recomputation equivalence remains untested.
- STEP188: GUI Japanese/English chat, /mem and /clear, reconnect; user confirmed all checklist items.
- STEP189: Qwen 1–4 core fixed forward checksums and greeting IDs identical; greeting prefill hash 7DE53DE1D7A94553. Chirashi prefill hash 16B4B963A38ED86E, 775 generated tokens, context 800. One malformed CSV token (7226129412) in long trace prevents claiming full sequence equality. Cause unknown.
- AP park/wake and mailbox regression passed. User observed host CPU usage around 20% after change versus previously reported 68–73%; not controlled power measurement. Transition acknowledgements vary from sub-ms to hundreds of ms in VMware (234.517 ms in repeat test); not a bound on real hardware or total latency.
- Qwen 1-core greeting prefill initially 0.51 tok/s, second run 9.27; decode 5.80 then 7.88. User observed disk activity during slowdown. Host memory pressure/page-out or VMware backing-file I/O is a plausible explanation, not established by counters. Distinguish cold and warm runs, record host memory/disk/CPU load, do not infer physical hardware performance from VM results.
- v1.3.0 native Linux/OS comparison: 46/46 full-logit hashes and sampled bits identical with same C/NASM runtime; not independent HF numerical equivalence. FP32 vs FP64 normalization can change Q8 rounding and token ranking. Other differences also remain.

STEP190: C compilation and shell syntax checked in packaging environment; full NASM/link/ISO/VM tests pending. Verify normal and boot-test modes on both models before tagging. No public release or privacy audit in this step.

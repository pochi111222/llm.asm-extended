# v1.7.0 FINAL — Release notes

Frozen on 2026-12-08 from STEP259 RC3. Previous stable v1.6.0 remains available.

New: dynamic virtual memory allocation/release and AP TLB synchronization; hardware abstraction boundaries; boot-time multi-model disk detection and selection; layered CONFIG.INI with safe fallback; native e1000 IPv4 networking and limited HTTP/JSON/SSE API; browser chat; automated regression and concurrency tests.

The tested binary names and banner retain `step259-rc3` to preserve identity. No runtime changes were made for public packaging. Executable bits on build/test shell scripts are restored for Git checkouts. Public documentation is adapted to remove local paths and private evidence references. Model weights and virtual disks are not included.

Validation: six build gates, 84 integration checks, 384 boot numerical pairs, 46 dedicated Gemma pairs plus replay, 11,822 sampled FP32 bits, 7 UI checks, 4 final acceptance scenarios. Results are scoped to the tested VMware environment. See [ACCEPTANCE.md](ACCEPTANCE.md), [DESIGN.md](DESIGN.md), and [LIMITATIONS.md](LIMITATIONS.md).

**Research only: no authentication or TLS; isolated host-only networking.**

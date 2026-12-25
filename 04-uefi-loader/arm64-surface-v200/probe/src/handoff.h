#ifndef BM711_HANDOFF_H
#define BM711_HANDOFF_H
#include "screen.h"
#include "mmu.h"
#include "platform_icc.h"
#include "firmware.h"
#include "smmu_table.h"
#include "dma_pool.h"
#include "native_smmu.h"
#include "arm64-kernel/bootinfo.h"
#define BM_MAGIC UINT64_C(0x424d3737314e5055)
#define STACK_PAGES 64u
#define MAP_PAGES 256u
struct handoff {
 uint64_t magic,oldroot;
 struct ak_mmu mmu;
 struct screen fb;
 struct bm_platform_snapshot power;
 struct bm_firmware firmware;
 struct bm_dma_candidate dma;
 struct bm_dma_pool pool;
 struct bm_native_plan native;
 struct ak_bootinfo model;
};
_Static_assert(sizeof(struct handoff)<=4096,"handoff page");
#endif

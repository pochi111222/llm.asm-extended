#include "platform_maps.h"
#include <assert.h>
#include <stdio.h>
static uint64_t tables[128*512] __attribute__((aligned(4096)));
int main(void){
 struct handoff h={0};uint64_t mair=0x44ff04;
 assert(ak_mmu_init(&h.mmu,(uintptr_t)tables,128,16,mair));
 h.firmware.cdsp.span=4096;h.firmware.dtb.span=4096;
 assert(bm_hw_map_missing(&h,mair,0)==511);
 assert(ak_map(&h.mmu,RSC_BASE,RSC_SPAN,AK_READ|AK_DEVICE));
 assert(bm_hw_map_missing(&h,mair,0)==511);
 assert(ak_map(&h.mmu,QMP_BASE,QMP_SPAN,AK_READ|AK_WRITE|AK_DEVICE));
 assert(ak_map(&h.mmu,0x00408000,4096,AK_READ|AK_WRITE|AK_DEVICE));
 assert(ak_map(&h.mmu,BM_SMEM_LOCK,4096,AK_READ|AK_WRITE|AK_DEVICE));
 assert(ak_map(&h.mmu,0x15000000,8192,AK_READ|AK_WRITE|AK_DEVICE));
 assert(ak_map(&h.mmu,0x15080000,4096,AK_READ|AK_WRITE|AK_DEVICE));
 h.mmu.normal=2;assert(ak_map(&h.mmu,BM_SMEM_BASE,BM_SMEM_SIZE,AK_READ|AK_WRITE));
 assert(ak_map(&h.mmu,BM_FW_CDSP_DEST,4096,AK_READ|AK_WRITE));
 assert(ak_map(&h.mmu,BM_FW_DTB_DEST,4096,AK_READ|AK_WRITE));
 assert(bm_hw_map_missing(&h,mair,0x15080000)==BM_MAP_RSC);
 assert(bm_hw_map_missing(&h,mair,0)==(BM_MAP_RSC|BM_MAP_SMMU_BANK));
 puts("PASS map preflight distinguishes absent, RO, RW, and missing bank; no MMIO");
}

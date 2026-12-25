#include "fwmap.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint64_t tables[AK_MMU_PAGES*512] __attribute__((aligned(4096)));
int main(void){
 struct ak_mmu m;uint64_t a=0x90000000ull,mair=0x44ff00ull;
 /* 48-bit TTBR0, existing 0x00 device, 0xff WB, 0x44 NC. */
 assert(ak_mmu_init(&m,(uintptr_t)tables,AK_MMU_PAGES,16,mair));
 assert(bm_fw_map(&m,a,mair)&&bm_fw_map_valid(&m,a,mair));
 assert(!bm_fw_map_valid(&m,a,0x00ff00ull));
 assert(m.normal==1);
 assert((ak_lookup(&m,a+BM_FW_CDSP_META_OFF)>>2&7)==2);
 assert((ak_lookup(&m,a+BM_FW_CDSP_META_OFF-4096)>>2&7)==1);
 assert(!ak_map(&m,a+BM_FW_CDSP_META_OFF,4096,AK_READ|AK_WRITE));
 assert(ak_mmu_init(&m,(uintptr_t)tables,AK_MMU_PAGES,16,0xff00ull));
 assert(!bm_fw_map(&m,a,0xff00ull));
 puts("PASS PAS metadata NC, firmware WB, RO/NX, existing MAIR requirement. Hosted page tables only.");
}
